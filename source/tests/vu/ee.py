# SPDX-License-Identifier: GPL-3.0-or-later
"""Feed synthetic, separately callable COP2 instructions to the real EE translator."""
from pathlib import Path
import struct
import subprocess
import sys


def cases():
    # Normal and special encodings, including all four broadcast selectors.
    for op in (*range(0x33), 0x34, 0x35):
        fd = 29 if op == 0x32 else 3  # VIADDI -3
        mask = 0xE if op == 0x2E else 0xB
        yield 0x4A020800 | mask << 21 | fd << 6 | op
    yield 0x4A000038 | 3 << 6  # VCALLMS 3
    yield 0x4A000039           # VCALLMSR
    for index in range(0x44):
        if index in (0x2B, 0x32, 0x33):
            continue
        mask = {0x2E: 0xE, 0x3E: 2}.get(index, 9)
        yield 0x4A02083C | mask << 21 | (index >> 2) << 6 | (index & 3)
    for rs in (1, 5):  # QMFC2 / QMTC2 with and without interlock
        for wait in (0, 1):
            yield 0x48040800 | rs << 21 | wait
    # VILWR with no selected component and VI0 as the qword base.
    yield 0x4A0203FE
    for rs in (2, 6):  # CFC2 / CTC2, including VI0 and masked control fields
        for reg in (0, 1, 16, 17, 18, 20, 21, 22, 27, *((26, 29) if rs == 2 else (28,))):
            yield 0x48040000 | rs << 21 | reg << 11
    yield 0xD8010207  # LQC2 vf1, 0x207(zero), aligned down
    yield 0xF8010207  # SQC2
    for cond in range(4):
        yield 0x49000002 | cond << 16  # BC2F/T/FL/TL


def elf(code):
    # One loadable RX segment, one executable section. The image stays in the build tree.
    base = 0x100000
    header = struct.pack("<16sHHIIIIIHHHHHH", b"\x7fELF\x01\x01\x01", 2, 8, 1,
                         base, 52, 84, 0, 52, 32, 1, 40, 3, 2)
    segment = struct.pack("<8I", 1, 224, base, base, len(code), len(code), 5, 16)
    text = struct.pack("<10I", 1, 1, 6, base, 224, len(code), 0, 0, 4, 0)
    names = b"\0.text\0.shstrtab\0"
    strings = struct.pack("<10I", 7, 3, 0, 0, 204, len(names), 0, 0, 1, 0)
    return (header + segment + bytes(40) + text + strings + names).ljust(224, b"\0") + code


def main(translator, out):
    out.mkdir(parents=True, exist_ok=True)
    entries, words = [], []
    for word in cases():
        entries.append(len(words))
        words.append(word)
        if word >> 21 == 0x248:
            # Delay slot and fall-through leave independent markers.
            words.extend((0x24060001, 0x24070001))
        words.extend((0x03E00008, 0))  # jr ra / nop
    image = out / "cop2.elf"
    image.write_bytes(elf(struct.pack(f"<{len(words)}I", *words)))
    seeds = out / "entries.txt"
    seeds.write_text("".join(f"{0x100000 + 4*i:x}\n" for i in entries), encoding="ascii")
    subprocess.run([translator, image, "--entries", seeds, "--out", out], check=True)
    with (out / "ee_cases.hpp").open("w", encoding="ascii") as f:
        f.write('#include "unit_0000.cpp"\n')
        for name, values in (("ee_entries", entries), ("ee_words", words)):
            f.write(f"constexpr unsigned {name}[] = {{\n")
            f.writelines(f"    0x{x:08x}u,\n" for x in values)
            f.write("};\n")
    print(f"{len(entries)} synthetic EE COP2 entry points")


if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]))
