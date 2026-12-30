"""The four mode programs of the USA disc as host/modes.cpp names them: entry and FNV-1a over the first 4096 64-bit words from the entry.
Reads the locally extracted programs (private\image\programs), prints only entry, hash and size: no game code."""
import struct
from pathlib import Path
P = Path(r"D:\tekken-ps2\work\t5usa\private\image\programs"); M = (1 << 64) - 1
for name in ("T1.BIN", "T2.BIN", "T3.BIN", "DW.BIN", "TK5DATA4.BIN"):
    b = (P / name).read_bytes(); assert b[:4] == b"\x7fELF", name
    entry, ph = struct.unpack_from("<II", b, 24); n = struct.unpack_from("<H", b, 44)[0]; ram = {}
    mem = bytearray(0x02000000)
    for i in range(n):
        t, off, va, _pa, fs, ms = struct.unpack_from("<6I", b, ph + 32 * i)
        if t == 1 and va + fs <= len(mem): mem[va:va + fs] = b[off:off + fs]
    h = 1469598103934665603
    for (w,) in struct.iter_unpack("<Q", bytes(mem[entry:entry + 8 * 4096])): h = ((h ^ w) * 1099511628211) & M
    print(f"{name:14} entry 0x{entry:08X} code 0x{h:016X} size {len(b)}")
