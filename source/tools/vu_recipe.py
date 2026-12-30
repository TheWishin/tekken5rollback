#!/usr/bin/env python3
# Modified by the Rollback project on 2026-12-30. Based on Tekken 5 Native Recomp v0.2.0 (Apache-2.0).
# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026 Tekken 5 Native Recomp contributors
"""Describes recorded VU1 programs as pieces of the disc: vu_recipe.py <recorded dir> <extracted image dir> <recipe> [--sources <file>[,<file>...]] [--title <text>]

Maintainer tool. The recipe holds only where each piece of a recorded program lies in the files `t5disc extract`
writes (file, offset, length) and the SHA-256 of every program put back together: no byte of the game. On the
player's PC `t5disc vu <iso> <recipe> <dir>` puts the programs back together from that player's own disc and
`vurecomp` translates them. A piece that is not on the disc is left as zeros; that is accepted only when
`vurecomp` still gives the same output (checked by the maintainer: tools/vu_recipe.py --check).

--sources: the files of the image dir to search instead of Tekken 5's (Tekken Tag Tournament 1: its boot file alone;
tools/vu_cut.py then puts the programs back together from that file)."""
import hashlib
import pathlib
import sys

SOURCES = ("main_image.elf",) + tuple(f"module{i}.bin" for i in range(7))
TITLE = "Tekken 5 Native Recomp VU1 recipe 1"


def runs_for(code, src):
    pos, runs, zeroed = 0, [], 0
    while pos < len(code):
        if code[pos:pos + 8] == b"\0" * 8:
            pos += 8
            continue
        best = None
        for name in SOURCES:
            data = src[name]
            key = code[pos:pos + 8]
            i = data.find(key)
            while i != -1:
                n = 8
                while pos + n < len(code) and i + n < len(data) and data[i + n] == code[pos + n]:
                    n += 1
                n -= n % 8
                if n and (not best or n > best[2]):
                    best = (name, i, n)
                if best and best[2] >= 4096:
                    break
                i = data.find(key, i + 1)
        if best:
            runs.append((pos, best[0], best[1], best[2]))
            pos += best[2]
        else:
            zeroed += 8
            pos += 8
    return runs, zeroed


def main():
    global SOURCES, TITLE
    args = sys.argv[1:]
    for flag in ("--sources", "--title"):  # ours: other games than Tekken 5
        if flag in args:
            i = args.index(flag)
            if flag == "--sources":
                SOURCES = tuple(args[i + 1].split(","))
            else:
                TITLE = args[i + 1]
            del args[i:i + 2]
    if len(args) != 3:
        sys.exit(__doc__)
    recorded, image, out = map(pathlib.Path, args)
    src = {name: (image / name).read_bytes() for name in SOURCES}
    lines = [f"# {TITLE}: program <key>_<entry> <sha256 of the 16384 bytes put back>,",
             "# then run <offset in VU1 code memory> <file written by t5disc extract> <offset> <length>. No game data."
             if SOURCES[0] == "main_image.elf" else "# then run <offset in VU1 code memory> <file> <offset> <length>. No game data."]
    total = 0
    for f in sorted(recorded.glob("*.bin")):
        code = f.read_bytes()
        runs, zeroed = runs_for(code, src)
        rebuilt = bytearray(len(code))
        for dest, name, off, n in runs:
            rebuilt[dest:dest + n] = src[name][off:off + n]
        total += zeroed
        lines.append(f"program {f.stem} {hashlib.sha256(rebuilt).hexdigest()}")
        lines += [f"run {dest} {name} {off} {n}" for dest, name, off, n in runs]
        if zeroed:
            print(f"{f.name}: {zeroed} bytes not on the disc, left as zeros")
    out.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    print(f"{out}: {sum(1 for l in lines if l.startswith('program'))} programs, {total} bytes left as zeros")


main()
