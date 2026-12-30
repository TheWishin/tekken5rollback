#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Puts VU1 programs back together from the player's own files: vu_cut.py <recipe> <folder with the named files> <out dir>

The recipe (tools/vu_recipe.py) names, per program, pieces of files (file, offset, length) and the SHA-256 of the
16384 bytes put back; what no piece covers stays zero. Every program is checked against its hash before it is
written as <key>_<entry>.bin, the form vurecomp reads. Exit 1 when a file is missing, too short or another version."""
import hashlib
import pathlib
import sys


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    recipe, folder, out = map(pathlib.Path, sys.argv[1:])
    files, programs, name = {}, [], None
    for line in recipe.read_text(encoding="ascii").splitlines():
        part = line.split()
        if not part or part[0].startswith("#"):
            continue
        if part[0] == "program":
            name = part[1]
            programs.append((name, part[2], []))
        elif part[0] == "run" and name:
            programs[-1][2].append((int(part[1]), part[2], int(part[3]), int(part[4])))
        else:
            sys.exit(f"{recipe}: line not understood: {line}")
    out.mkdir(parents=True, exist_ok=True)
    for name, sha, runs in programs:
        code = bytearray(16384)
        for dest, source, offset, length in runs:
            if source not in files:
                path = folder / source
                if not path.is_file():
                    sys.exit(f"{path}: missing")
                files[source] = path.read_bytes()
            piece = files[source][offset:offset + length]
            if len(piece) != length or dest + length > len(code):
                sys.exit(f"{name}: piece {source} {offset}+{length} does not fit")
            code[dest:dest + length] = piece
        if hashlib.sha256(code).hexdigest() != sha:
            sys.exit(f"{name}: not the program of the recipe (another version of {', '.join(sorted(files))}?)")
        (out / f"{name}.bin").write_bytes(code)
    print(f"{out}: {len(programs)} programs")


main()
