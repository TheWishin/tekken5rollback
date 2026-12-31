#!/usr/bin/env python3
"""Which loops the translator takes for a wait (Generator::poll_loop): those that only read and test, and no other.

Every loop below stands alone in a small program. A wait ends with a call of hw::spin_poll in front of its way back;
a loop that counts, stores, follows a pointer, uses what the round before left behind, calls, or can be entered in the
middle must stay as it is. No game data is used by this fixture.
"""
from pathlib import Path
import argparse
import struct
import subprocess
import tempfile

V0, V1, A0, T0, SP, RA = 2, 3, 4, 8, 29, 31
nop = 0


def i(op, rs, rt, imm):
    return op << 26 | rs << 21 | rt << 16 | (imm & 0xFFFF)


def lw(rt, imm, rs): return i(0x23, rs, rt, imm)
def sw(rt, imm, rs): return i(0x2B, rs, rt, imm)
def andi(rt, rs, imm): return i(0x0C, rs, rt, imm)
def addiu(rt, rs, imm): return i(0x09, rs, rt, imm)
def beq(rs, rt, words): return i(0x04, rs, rt, words)
def bne(rs, rt, words): return i(0x05, rs, rt, words)
def beql(rs, rt, words): return i(0x14, rs, rt, words)
def addu(rd, rs, rt): return rs << 21 | rt << 16 | rd << 11 | 0x21
def jal(address): return 3 << 26 | address >> 2


# name: (words, the address registers of the words it polls, or None)
LOOPS = {
    "status": ([lw(V0, 0, V1), nop, andi(V0, V0, 4), nop, beq(V0, 0, -5), nop], ["c.r[3]"]),
    "status or a flag": ([lw(V0, 0, V1), andi(V0, V0, 4), bne(V0, 0, 5), nop, lw(V0, 8, SP), nop, beq(V0, 0, -7), nop], ["c.r[3]", "c.r[29]"]),
    "work in the delay slot": ([lw(V0, 0, V1), nop, bne(V0, 0, -3), addiu(T0, V0, 1)], ["c.r[3]"]),
    "branch likely": ([lw(V0, 0, V1), nop, beql(V0, 0, -3), nop], ["c.r[3]"]),
    "counts": ([addiu(T0, T0, 1), lw(V0, 0, V1), nop, beq(V0, 0, -4), nop], None),
    "adds up": ([lw(V0, 0, V1), nop, addu(T0, T0, V0), beq(V0, 0, -4), nop], None),
    "stores": ([lw(V0, 0, V1), sw(0, 4, V1), nop, beq(V0, 0, -4), nop], None),
    "follows a pointer": ([lw(V1, 0, V1), nop, bne(V1, 0, -3), nop], None),
    "address made after the load": ([lw(V0, 0, V1), nop, addiu(V1, A0, 4), beq(V0, 0, -4), nop], None),
    "tests what the round before read": ([beq(V0, 0, -1), lw(V0, 0, V1)], None),
    "no word at all": ([addiu(V0, A0, 1), beq(V0, 0, -2), nop], None),
    "three words": ([lw(V0, 0, V1), lw(T0, 4, V1), lw(A0, 8, V1), nop, beq(V0, T0, -5), nop], None),
}


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--recompiler", type=Path, default=root / "build/tools/eerecomp")
    args = parser.parse_args()
    base, code, heads, entries = 0x100000, [], {}, []
    for name, (words, polled) in LOOPS.items():
        entries.append(base + 4 * len(code))
        code += [addiu(SP, SP, -16)]
        heads[name] = base + 4 * len(code)
        code += words + [0x03E00008, addiu(SP, SP, 16)]  # jr ra
    # one that calls, and one that other code jumps into the middle of
    entries.append(base + 4 * len(code))
    heads["calls"] = base + 4 * len(code) + 4
    code += [addiu(SP, SP, -16), jal(base), nop, lw(V0, 0, V1), nop, beq(V0, 0, -5), nop, 0x03E00008, nop]
    entries.append(base + 4 * len(code))
    heads["entered in the middle"] = base + 4 * len(code) + 8
    code += [beq(A0, 0, 3), nop, lw(V0, 0, V1), nop, andi(V0, V0, 4), nop, beq(V0, 0, -5), nop, 0x03E00008, nop]
    with tempfile.TemporaryDirectory(prefix="ps2-poll-test-") as temp:
        work, size = Path(temp), 4 * len(code)
        data = bytearray(0x100 + size)
        data[:7] = b"\x7fELF\x01\x01\x01"
        struct.pack_into("<HHIIIIIHHHHHH", data, 16, 2, 8, 1, base, 52, 0, 0, 52, 32, 1, 40, 0, 0)
        struct.pack_into("<8I", data, 52, 1, 0x100, base, 0, size, size, 5, 4)
        struct.pack_into(f"<{len(code)}I", data, 0x100, *code)
        (work / "input.elf").write_bytes(data)
        (work / "entries.txt").write_text("".join(f"{e:x}\n" for e in entries))
        subprocess.run([str(args.recompiler.resolve()), str(work / "input.elf"), "--entries", str(work / "entries.txt"),
                        "--out", str(work / "generated")], check=True, capture_output=True)
        text = "".join(p.read_text() for p in sorted((work / "generated").glob("*unit_*.cpp")))
    bad = 0
    for name, head in heads.items():
        lines = [l for l in text.splitlines() if f"goto L_{head:08X}; }}" in l and "preempt" in l]
        assert lines, f"{name}: no way back to {head:08X}"
        want = LOOPS.get(name, (None, None))[1]
        polls = [l for l in lines if "spin_poll" in l]
        ok = bool(polls) == bool(want) and all(all(w in l.split("spin_poll")[1].split(";")[0] for w in want or []) for l in polls)
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {'a wait' if polls else 'left alone'}")
        bad += not ok
    if bad:
        raise SystemExit(f"{bad} loops were taken wrongly")
    print("Waiting loops passed")


main()
