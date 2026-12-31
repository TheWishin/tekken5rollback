# SPDX-License-Identifier: GPL-3.0-or-later
"""PPM pictures -> numbered contact sheets: offline_sheet.py <out without .png> <pictures per sheet> <picture.ppm>...  (<out>1.png, <out>2.png, ...)"""
import re, struct, sys, zlib
from pathlib import Path

FONT = {"0": "75557", "1": "26227", "2": "71747", "3": "71717", "4": "55711", "5": "74717", "6": "74757", "7": "71122", "8": "75757", "9": "75717"}
W, H, COLS = 300, 210, 5


def ppm(p):
    b = p.read_bytes(); m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", b)
    return int(m[1]), int(m[2]), b[m.end():]


def tile(p):
    w, h, d = ppm(p); xs = [x * w // W * 3 for x in range(W)]; rows = []
    for y in range(H):
        r = y * h // H * w * 3; row = d[r:r + w * 3]; out = bytearray(W * 3)
        for c in range(3): out[c::3] = bytes(row[x + c] for x in xs)
        rows.append(out)
    text = str(int(re.sub(r"\D", "", p.stem) or 0))
    for y in range(14): rows[y][:(len(text) * 8 + 2) * 3] = bytes((len(text) * 8 + 2) * 3)
    for i, ch in enumerate(text):
        for y in range(10):
            bits = int(FONT[ch][y // 2], 16)
            for x in range(6):
                if bits >> (2 - x // 2) & 1: q = (2 + i * 8 + x) * 3; rows[y + 2][q:q + 3] = b"\xff\xff\x40"
    return rows


def save(name, pictures):
    tiles = [tile(p) for p in pictures]; lines = []
    for r in range(0, len(tiles), COLS):
        part = tiles[r:r + COLS]
        for y in range(H): lines.append(b"".join(bytes(t[y]) + b"\x30" * 6 for t in part) + b"\x30" * ((W + 2) * 3 * (COLS - len(part))))
        lines += [b"\x30" * ((W + 2) * 3 * COLS)] * 2
    chunk = lambda n, d: struct.pack(">I", len(d)) + n + d + struct.pack(">I", zlib.crc32(n + d))
    Path(name).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", (W + 2) * COLS, len(lines), 8, 2, 0, 0, 0)) +
                           chunk(b"IDAT", zlib.compress(b"".join(b"\0" + l for l in lines), 6)) + chunk(b"IEND", b""))


per = int(sys.argv[2]); files = [Path(p) for p in sys.argv[3:]]
for n in range(0, len(files), per): save(f"{sys.argv[1]}{n // per + 1}.png", files[n:n + per])
