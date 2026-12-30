# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare what two renderers left in GS memory at the same frames of the same scripted run.

  gsdiff.py <run A> <run B> [--out <dir>] [--frames a,b,...] [--buffer bp:bw:psm:w:h] [--crop x,y,w,h] [--alpha]

A run folder holds vram_NNNNN.bin (4 MiB of GS memory) and regs.txt, written by t5run --shots ... --vram-dir.
By default the buffer compared is the one the display registers show (frame pointer, width and format of circuit 2,
else 1; height from DISPLAY). Per frame: largest channel difference, share of pixels that differ at all, by more than
8 and by more than 32. With --out, one PNG per frame that differs: A | B | difference (x8), and the worst 96x96 area
enlarged four times. Needs numpy and Pillow.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

BLOCK32 = np.array([[0, 1, 4, 5, 16, 17, 20, 21], [2, 3, 6, 7, 18, 19, 22, 23], [8, 9, 12, 13, 24, 25, 28, 29], [10, 11, 14, 15, 26, 27, 30, 31]])
BLOCK16 = np.array([[0, 2, 8, 10], [1, 3, 9, 11], [4, 6, 12, 14], [5, 7, 13, 15], [16, 18, 24, 26], [17, 19, 25, 27], [20, 22, 28, 30], [21, 23, 29, 31]])
BLOCK16S = np.array([[0, 2, 16, 18], [1, 3, 17, 19], [8, 10, 24, 26], [9, 11, 25, 27], [4, 6, 20, 22], [5, 7, 21, 23], [12, 14, 28, 30], [13, 15, 29, 31]])
BLOCKZ32 = np.array([[24, 25, 28, 29, 8, 9, 12, 13], [26, 27, 30, 31, 10, 11, 14, 15], [16, 17, 20, 21, 0, 1, 4, 5], [18, 19, 22, 23, 2, 3, 6, 7]])
BLOCKZ16 = np.array([[24, 26, 16, 18], [25, 27, 17, 19], [28, 30, 20, 22], [29, 31, 21, 23], [8, 10, 0, 2], [9, 11, 1, 3], [12, 14, 4, 6], [13, 15, 5, 7]])
BLOCKZ16S = np.array([[24, 26, 8, 10], [25, 27, 9, 11], [16, 18, 0, 2], [17, 19, 1, 3], [28, 30, 12, 14], [29, 31, 13, 15], [20, 22, 4, 6], [21, 23, 5, 7]])
COLUMN32 = np.array([[0, 1, 4, 5, 8, 9, 12, 13], [2, 3, 6, 7, 10, 11, 14, 15]])
COLUMN16 = np.array([[0, 2, 8, 10, 16, 18, 24, 26, 1, 3, 9, 11, 17, 19, 25, 27], [4, 6, 12, 14, 20, 22, 28, 30, 5, 7, 13, 15, 21, 23, 29, 31]])


def read_buffer(mem, bp, bw, psm, w, h):
    """The buffer's pixels as stored words: uint32 (32/24 bit formats) or uint16, shape (h, w)."""
    y, x = np.mgrid[0:h, 0:w]
    bw = max(bw, 1)
    if psm in (0x00, 0x01, 0x30, 0x31):
        table = BLOCKZ32 if psm & 0x30 == 0x30 else BLOCK32
        page = (y // 32) * bw + x // 64
        block = table[(y // 8) % 4, (x // 8) % 8]
        word = ((y % 8) // 2) * 16 + COLUMN32[y % 2, x % 8]
        addr = (bp * 64 + page * 2048 + block * 64 + word) % (1 << 20)
        v = mem.view("<u4")[addr]
        return v & 0xFFFFFF if psm & 1 else v
    table = {0x02: BLOCK16, 0x0A: BLOCK16S, 0x32: BLOCKZ16, 0x3A: BLOCKZ16S}[psm]
    page = (y // 64) * bw + x // 64
    block = table[(y // 8) % 8, (x // 16) % 4]
    word = ((y % 8) // 2) * 32 + COLUMN16[y % 2, x % 16]
    addr = (bp * 128 + page * 4096 + block * 128 + word) % (1 << 21)
    return mem.view("<u2")[addr]


def to_rgba(words, psm):
    if words.dtype == np.uint16:
        if psm & 0x30 == 0x30:  # depth: high byte, low byte
            return np.stack([words >> 8, words & 255, np.zeros_like(words), np.zeros_like(words)], -1).astype(np.uint8)
        c = words.astype(np.uint32)
        return np.stack([(c & 31) << 3, (c >> 5 & 31) << 3, (c >> 10 & 31) << 3, (c >> 15) * 128], -1).astype(np.uint8)
    if psm & 0x30 == 0x30:  # depth: the three high bytes
        return np.stack([words >> 24 & 255, words >> 16 & 255, words >> 8 & 255, words & 255], -1).astype(np.uint8)
    return np.stack([words & 255, words >> 8 & 255, words >> 16 & 255, words >> 24 & 255], -1).astype(np.uint8)


def regs(folder):
    out = {}
    for line in (folder / "regs.txt").read_text().split("\n"):
        f = line.split()
        if len(f) == 7:
            out[int(f[0])] = [int(v, 16) for v in f[1:]]
    return out


def shown(r):
    pmode, smode2, fb1, fb2, d1, d2 = r
    fb, d = (fb2, d2) if pmode & 2 else (fb1, d1)
    magv = (d >> 27 & 3) + 1
    h = ((d >> 44 & 0x7FF) + 1) // magv
    if smode2 & 3 == 3:
        h //= 2  # interlaced, frame mode: both fields show the same lines of a buffer of half the height
    w = ((d >> 32 & 0xFFF) + 1) // ((d >> 23 & 15) + 1)
    return (fb & 0x1FF) * 32, fb >> 9 & 0x3F, fb >> 15 & 0x1F, w, h, fb >> 32 & 0x7FF, fb >> 43 & 0x7FF


def main():
    a, b = Path(sys.argv[1]), Path(sys.argv[2])
    opt = dict(zip(sys.argv[3::2], sys.argv[4::2]))
    out = Path(opt["--out"]) if "--out" in opt else None
    if out:
        out.mkdir(parents=True, exist_ok=True)
    ra, rb = regs(a), regs(b)
    frames = [int(f) for f in opt["--frames"].split(",")] if "--frames" in opt else sorted(set(ra) & set(rb))
    use_alpha = opt.get("--alpha") == "1"
    crop = [int(v) for v in opt["--crop"].split(",")] if "--crop" in opt else None
    tag = opt.get("--tag", "")
    print("frame  buffer(bp:bw:psm wxh)        max  differ    >8     >32   worst area")
    worst_all, share_all, n = 0, 0.0, 0
    for f in frames:
        if "--buffer" in opt:
            bp, bw, psm, w, h = [int(v, 0) for v in opt["--buffer"].split(":")]
            dx = dy = 0
        else:
            if ra[f] != rb[f]:
                print(f"{f:5d}  display registers differ: {[hex(v) for v in ra[f]]} / {[hex(v) for v in rb[f]]}")
            bp, bw, psm, w, h, dx, dy = shown(ra[f])
        ma = np.fromfile(a / f"vram_{f:05d}.bin", dtype=np.uint8)
        mb = np.fromfile(b / f"vram_{f:05d}.bin", dtype=np.uint8)
        pa = to_rgba(read_buffer(ma, bp, bw, psm, w + dx, h + dy), psm)[dy:, dx:]
        pb = to_rgba(read_buffer(mb, bp, bw, psm, w + dx, h + dy), psm)[dy:, dx:]
        if crop:
            x, y, cw, ch = crop
            pa, pb = pa[y:y + ch, x:x + cw], pb[y:y + ch, x:x + cw]
        channels = 4 if use_alpha and psm not in (1, 0x31) else 3
        d = np.abs(pa[..., :channels].astype(int) - pb[..., :channels].astype(int)).max(-1)
        H, W = d.shape
        # the 96x96 area with the largest summed difference
        s = np.cumsum(np.cumsum(np.pad(d.astype(np.int64), ((1, 0), (1, 0))), 0), 1)
        k = min(96, H, W)
        box = s[k:, k:] - s[:-k, k:] - s[k:, :-k] + s[:-k, :-k]
        by, bx = np.unravel_index(box.argmax(), box.shape)
        print(f"{f:5d}  {bp}:{bw}:{psm:#04x} {W}x{H}".ljust(34) + f"{d.max():4d}  {100 * (d > 0).mean():6.2f}% {100 * (d > 8).mean():6.2f}% {100 * (d > 32).mean():6.2f}%  x{bx} y{by}")
        worst_all, share_all, n = max(worst_all, int(d.max())), share_all + (d > 8).mean(), n + 1
        if out and d.max() > 0:
            dd = np.clip(d * 8, 0, 255).astype(np.uint8)
            strip = np.concatenate([pa[..., :3], pb[..., :3], np.stack([dd] * 3, -1)], 1)
            Image.fromarray(strip).save(out / f"{tag}full_{f:05d}.png")
            z = np.concatenate([pa[by:by + k, bx:bx + k, :3], pb[by:by + k, bx:bx + k, :3], np.stack([dd[by:by + k, bx:bx + k]] * 3, -1)], 1)
            Image.fromarray(z).resize((z.shape[1] * 4, z.shape[0] * 4), Image.NEAREST).save(out / f"{tag}worst_{f:05d}.png")
    if n:
        print(f"{n} frames: largest difference {worst_all}, mean share over 8: {100 * share_all / n:.2f}%")


if __name__ == "__main__":
    main()
