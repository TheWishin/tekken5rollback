"""collage.py <out.png> <columns> <a.ppm> <b.ppm> ... : full-size pictures side by side (stdlib only)"""
import struct, sys, zlib
from pathlib import Path
def ppm(p):
    b = Path(p).read_bytes(); f, i = [], 0
    while len(f) < 4:
        while b[i:i+1].isspace(): i += 1
        j = i
        while not b[j:j+1].isspace(): j += 1
        f.append(b[i:j]); i = j
    return int(f[1]), int(f[2]), b[i+1:]
out, cols, t = Path(sys.argv[1]), int(sys.argv[2]), [ppm(p) for p in sys.argv[3:]]
W, H = max(x[0] for x in t), max(x[1] for x in t); R = (len(t) + cols - 1) // cols; G = 6; S = (cols * (W + G) - G) * 3; img = bytearray(S * (R * (H + G) - G))
for n, (w, h, d) in enumerate(t):
    x, y = (n % cols) * (W + G), (n // cols) * (H + G)
    for k in range(h): img[(y + k) * S + x * 3:(y + k) * S + (x + w) * 3] = d[k * w * 3:(k + 1) * w * 3]
ch = lambda n, d: struct.pack(">I", len(d)) + n + d + struct.pack(">I", zlib.crc32(n + d))
hh = len(img) // S
out.write_bytes(b"\x89PNG\r\n\x1a\n" + ch(b"IHDR", struct.pack(">IIBBBBB", S // 3, hh, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(b"".join(b"\0" + bytes(img[k * S:(k + 1) * S]) for k in range(hh)), 6)) + ch(b"IEND", b"")); print(S // 3, hh)
