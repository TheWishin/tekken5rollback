# SPDX-License-Identifier: GPL-3.0-or-later
"""Read a GIF dump (t5run with T5_DUMP_GIF=<vblank>:<count>:<file>) and list what is drawn.

  gifscan.py <dump> [--area x,y,w,h] [--blend 1] [--limit n] [--verts 1] [--summary 1]

One line per run of primitives that share their drawing state: primitive kind and count, frame buffer, texture
(base, width, format, size, function, CLUT), TEX1 filter fields, ALPHA, TEST, and the screen box of the run.
--area keeps runs that touch the box (frame buffer pixels), --blend 1 keeps runs with alpha blending on,
--verts 1 prints the first primitives' vertices (x, y, z, colour, texture coordinates).
Only packed and reglist data are decoded; image data is counted. Addresses and register values only: no game data.
"""
import struct
import sys

PRIMS = ["point", "line", "linestrip", "tri", "tristrip", "trifan", "sprite", "?"]
NEED = [1, 2, 2, 3, 3, 3, 2, 1]
PSM = {0: "CT32", 1: "CT24", 2: "CT16", 10: "CT16S", 0x13: "T8", 0x14: "T4", 0x1B: "T8H", 0x24: "T4HL", 0x2C: "T4HH", 0x30: "Z32", 0x31: "Z24", 0x32: "Z16", 0x3A: "Z16S"}


class Gs:
    def __init__(self):
        self.r = {}
        self.ctx = [dict(), dict()]
        self.prim = 0
        self.rgbaq = (0, 0, 0, 0, 1.0)
        self.st = (0.0, 0.0)
        self.uv = (0, 0)
        self.queue = []
        self.runs = []
        self.images = 0
        self.kicks = 0

    def state_key(self):
        c = self.ctx[self.prim >> 9 & 1]
        return (self.prim, c.get("frame", 0), c.get("zbuf", 0), c.get("tex0", 0), c.get("tex1", 0), c.get("alpha", 0), c.get("test", 0), c.get("clamp", 0),
                c.get("xyoffset", 0), c.get("scissor", 0), self.r.get("texa", 0), self.r.get("fba", 0), c.get("miptbp1", 0))

    def vertex(self, x, y, z, kick):
        self.queue.append((x, y, z, self.rgbaq, self.st, self.uv))
        kind = self.prim & 7
        need = NEED[kind]
        if len(self.queue) < need:
            return
        verts = self.queue[-need:]
        if kind in (0, 1, 3, 6):
            self.queue = []
        elif kind == 5:
            self.queue = [self.queue[0], self.queue[-1]] if len(self.queue) >= 3 else self.queue
            if len(self.queue) == 2 and need == 3:
                verts = verts
        else:
            self.queue = self.queue[-(need - 1):]
        if not kick:
            return
        self.kicks += 1
        key = self.state_key()
        if not self.runs or self.runs[-1][0] != key:
            self.runs.append((key, []))
        self.runs[-1][1].append(verts)

    def write(self, reg, v):
        c = self.ctx
        if reg == 0x00:
            self.prim = v & 0x7FF
            self.queue = []
        elif reg == 0x01:
            self.rgbaq = (v & 255, v >> 8 & 255, v >> 16 & 255, v >> 24 & 255, struct.unpack("<f", struct.pack("<I", v >> 32))[0])
        elif reg == 0x02:
            self.st = struct.unpack("<ff", struct.pack("<Q", v))
        elif reg == 0x03:
            self.uv = (v & 0x3FFF, v >> 16 & 0x3FFF)
        elif reg in (0x04, 0x0C):
            self.vertex(v & 0xFFFF, v >> 16 & 0xFFFF, v >> 32 & 0xFFFFFF, reg == 0x04)
        elif reg in (0x05, 0x0D):
            self.vertex(v & 0xFFFF, v >> 16 & 0xFFFF, v >> 32, reg == 0x05)
        elif reg in (0x06, 0x07):
            c[reg - 6]["tex0"] = v
        elif reg in (0x08, 0x09):
            c[reg - 8]["clamp"] = v
        elif reg in (0x14, 0x15):
            c[reg - 0x14]["tex1"] = v
        elif reg in (0x16, 0x17):  # TEX2: format and CLUT fields of TEX0
            mask = (0x3F << 20) | (0x1FFFFFFF << 37)
            c[reg - 0x16]["tex0"] = (c[reg - 0x16].get("tex0", 0) & ~mask) | (v & mask)
        elif reg in (0x18, 0x19):
            c[reg - 0x18]["xyoffset"] = v
        elif reg in (0x34, 0x35):
            c[reg - 0x34]["miptbp1"] = v
        elif reg in (0x40, 0x41):
            c[reg - 0x40]["scissor"] = v
        elif reg in (0x42, 0x43):
            c[reg - 0x42]["alpha"] = v
        elif reg in (0x47, 0x48):
            c[reg - 0x47]["test"] = v
        elif reg in (0x4C, 0x4D):
            c[reg - 0x4C]["frame"] = v
        elif reg in (0x4E, 0x4F):
            c[reg - 0x4E]["zbuf"] = v
        elif reg == 0x3B:
            self.r["texa"] = v
        elif reg == 0x4A:
            self.r["fba"] = v
        elif reg == 0x1A:
            self.r["prmodecont"] = v
        elif reg == 0x1B and not (self.r.get("prmodecont", 1) & 1):
            self.prim = (self.prim & 7) | (v & 0x7F8)

    def packed(self, reg, lo, hi):
        if reg == 0x00:
            self.write(0, lo & 0x7FF)
        elif reg == 0x01:
            q = self.rgbaq[4]
            self.rgbaq = (lo & 255, lo >> 32 & 255, hi & 255, hi >> 32 & 255, q)
        elif reg == 0x02:
            s, t, q = struct.unpack("<fff", struct.pack("<QI", lo, hi & 0xFFFFFFFF))
            self.st = (s, t)
            self.rgbaq = self.rgbaq[:4] + (q,)
        elif reg == 0x03:
            self.uv = (lo & 0x3FFF, lo >> 32 & 0x3FFF)
        elif reg == 0x04:
            self.vertex(lo & 0xFFFF, lo >> 32 & 0xFFFF, hi >> 4 & 0xFFFFFF, not (hi >> 47 & 1))
        elif reg == 0x05:
            self.vertex(lo & 0xFFFF, lo >> 32 & 0xFFFF, hi & 0xFFFFFFFF, not (hi >> 47 & 1))
        elif reg == 0x0E:
            self.write(hi & 0xFF, lo)
        elif reg != 0x0F:
            self.write(reg, lo)


def parse(path_data, gs):
    """path_data: bytes of one path, tags and data in order. Returns how many bytes were whole packets."""
    pos, n = 0, len(path_data)
    while pos + 16 <= n:
        lo, hi = struct.unpack_from("<QQ", path_data, pos)
        size = ((lo & 0x7FFF) * (lo >> 60 or 16) * (16 if (lo >> 58 & 3) == 0 else 8) + 15) // 16 * 16 if (lo >> 58 & 3) < 2 else (lo & 0x7FFF) * 16
        if pos + 16 + size > n:
            return pos  # the rest of this packet comes with the path's next call
        pos += 16
        nloop, eop, pre, prim, flg, nreg = lo & 0x7FFF, lo >> 15 & 1, lo >> 46 & 1, lo >> 47 & 0x7FF, lo >> 58 & 3, lo >> 60 & 15
        nreg = nreg or 16
        regs = [hi >> (4 * i) & 15 for i in range(nreg)]
        if flg == 0:
            if pre:
                gs.write(0, prim)
            for _ in range(nloop):
                for reg in regs:
                    a, b = struct.unpack_from("<QQ", path_data, pos)
                    pos += 16
                    gs.packed(reg, a, b)
        elif flg == 1:
            total = nloop * nreg
            for i in range(total):
                (a,) = struct.unpack_from("<Q", path_data, pos)
                pos += 8
                if regs[i % nreg] not in (0x0E, 0x0F):
                    gs.write(regs[i % nreg], a)
            if total & 1:
                pos += 8
        else:
            gs.images += nloop
            pos += nloop * 16
    return pos


def describe(key):
    prim, frame, zbuf, tex0, tex1, alpha, test, clamp, xyoffset, scissor, texa, fba, miptbp1 = key
    out = f"{PRIMS[prim & 7]} iip={prim >> 3 & 1} tme={prim >> 4 & 1} fge={prim >> 5 & 1} abe={prim >> 6 & 1} aa1={prim >> 7 & 1} fst={prim >> 8 & 1} ctx={prim >> 9 & 1}"
    out += f" | fb bp={(frame & 0x1FF) * 32} bw={frame >> 16 & 63} {PSM.get(frame >> 24 & 63, '?')} msk={frame >> 32:08x} | z bp={(zbuf & 0x1FF) * 32} {PSM.get((zbuf >> 24 & 15) | 0x30, '?')} zmsk={zbuf >> 32 & 1}"
    if prim >> 4 & 1:
        out += (f" | tex bp={tex0 & 0x3FFF} bw={tex0 >> 14 & 63} {PSM.get(tex0 >> 20 & 63, '?')} {1 << (tex0 >> 26 & 15)}x{1 << (tex0 >> 30 & 15)} tcc={tex0 >> 34 & 1} tfx={tex0 >> 35 & 3}"
                f" cbp={tex0 >> 37 & 0x3FFF} cpsm={PSM.get(tex0 >> 51 & 15, '?')} csm={tex0 >> 55 & 1} csa={tex0 >> 56 & 31}"
                f" | tex1 lcm={tex1 & 1} mxl={tex1 >> 2 & 7} mmag={tex1 >> 5 & 1} mmin={tex1 >> 6 & 7} l={tex1 >> 19 & 3} k={tex1 >> 32 & 0xFFF}"
                f" | clamp wms={clamp & 3} wmt={clamp >> 2 & 3} | texa ta0={texa & 255} aem={texa >> 15 & 1} ta1={texa >> 32 & 255}")
    if prim >> 6 & 1:
        out += f" | alpha a={alpha & 3} b={alpha >> 2 & 3} c={alpha >> 4 & 3} d={alpha >> 6 & 3} fix={alpha >> 32 & 255}"
    out += (f" | test ate={test & 1} atst={test >> 1 & 7} aref={test >> 4 & 255} afail={test >> 12 & 3} date={test >> 14 & 1} datm={test >> 15 & 1} zte={test >> 16 & 1} ztst={test >> 17 & 3}"
            f" | fba={fba & 1}")
    return out


def main():
    data = open(sys.argv[1], "rb").read()
    opt = dict(zip(sys.argv[2::2], sys.argv[3::2]))
    area = [int(v) for v in opt["--area"].split(",")] if "--area" in opt else None
    gs = Gs()
    pending = {1: b"", 2: b"", 3: b""}
    pos = 0
    # Calls arrive in guest order; a path's packet may continue in its next call, so each path is parsed as far as it is whole.
    chunks = []
    while pos + 8 <= len(data):
        path, size = struct.unpack_from("<II", data, pos)
        chunks.append((path, data[pos + 8:pos + 8 + size]))
        pos += 8 + size
    for path, body in chunks:
        body = pending[path] + body
        pending[path] = body[parse(body, gs):]
    shown = 0
    limit = int(opt.get("--limit", 100000))
    print(f"{len(chunks)} calls, {gs.kicks} primitives, {len(gs.runs)} runs, {gs.images} image qwords")
    for index, (key, prims) in enumerate(gs.runs):
        prim, xyoffset = key[0], key[8]
        ox, oy = xyoffset & 0xFFFF, xyoffset >> 32 & 0xFFFF
        xs = [(v[0] - ox) / 16 for p in prims for v in p]
        ys = [(v[1] - oy) / 16 for p in prims for v in p]
        box = (min(xs), min(ys), max(xs), max(ys))
        if area and (box[2] < area[0] or box[0] > area[0] + area[2] or box[3] < area[1] or box[1] > area[1] + area[3]):
            continue
        if opt.get("--blend") == "1" and not prim >> 6 & 1:
            continue
        if shown >= limit:
            break
        shown += 1
        print(f"#{index} x{len(prims)} box={box[0]:.1f},{box[1]:.1f}..{box[2]:.1f},{box[3]:.1f} {describe(key)}")
        if opt.get("--verts") == "1":
            for p in prims[:int(opt.get("--prims", 2))]:
                for x, y, z, rgbaq, st, uv in p:
                    q = rgbaq[4] or 1.0
                    print(f"      xy={(x - ox) / 16:.2f},{(y - oy) / 16:.2f} z={z:#x} rgba={rgbaq[:4]} st={st[0]:.4f},{st[1]:.4f} q={rgbaq[4]:.4f} (s/q={st[0] / q:.4f} t/q={st[1] / q:.4f}) uv={uv[0] / 16:.2f},{uv[1] / 16:.2f}")


if __name__ == "__main__":
    main()
