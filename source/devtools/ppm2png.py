"""PPM/RGB frame dumps -> small PNG contact sheet (stdlib only): ppm2png.py <folder> <out.png> [columns] [scale divisor]"""
import struct, sys, zlib
from pathlib import Path
def ppm(p):
    b = p.read_bytes(); f, i = [], 0
    while len(f) < 4:
        while b[i:i+1].isspace(): i += 1
        if b[i:i+1] == b"#": i = b.index(b"\n", i); continue
        j = i
        while not b[j:j+1].isspace(): j += 1
        f.append(b[i:j]); i = j
    return int(f[1]), int(f[2]), b[i+1:]
src, out = Path(sys.argv[1]), Path(sys.argv[2]); cols = int(sys.argv[3]) if len(sys.argv) > 3 else 4; div = int(sys.argv[4]) if len(sys.argv) > 4 else 2
files = sorted(src.glob("*.ppm")); assert files, "no pictures"
if len(files) > 24: files = files[::max(1, len(files) // 24)][:24]
tiles = []
for p in files:
    w, h, d = ppm(p); W, H = w // div, h // div; t = bytearray(W * H * 3)
    for y in range(H):
        row = d[y * div * w * 3:(y * div + 1) * w * 3]
        for c in range(3): t[y * W * 3 + c:(y + 1) * W * 3:3] = row[c::3 * div][:W]
    tiles.append((W, H, bytes(t)))
TW, TH = max(t[0] for t in tiles), max(t[1] for t in tiles); R = (len(tiles) + cols - 1) // cols
img = bytearray(b"\x30" * (cols * (TW + 4) * R * (TH + 4) * 3)); S = cols * (TW + 4) * 3
for i, (W, H, d) in enumerate(tiles):
    x, y = (i % cols) * (TW + 4), (i // cols) * (TH + 4)
    for k in range(H): img[(y + k) * S + x * 3:(y + k) * S + (x + W) * 3] = d[k * W * 3:(k + 1) * W * 3]
raw = b"".join(b"\0" + bytes(img[k * S:(k + 1) * S]) for k in range(R * (TH + 4)))
ch = lambda n, d: struct.pack(">I", len(d)) + n + d + struct.pack(">I", zlib.crc32(n + d))
out.write_bytes(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", cols * (TW + 4), R * (TH + 4), 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw, 6)) + ch(b"IEND", b""))
print(len(files), "pictures ->", out, ":", ", ".join(p.stem for p in files))
