#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Names every listed start of one VU1 code image: vu_entries.py <image.bin> <entries file> <vu_key program> <out dir>

For games whose VU1 code memory never changes (Tekken Tag Tournament 1): copies the 16384-byte image once per entry of
the entries file (first word of a line: the start in hexadecimal) as <key>_<entry>.bin, the names a recorded run gives.
The folder then goes through tools/vu_recipe.py like a recorded one. Maintainer tool; the copies are game data."""
import pathlib
import shutil
import subprocess
import sys


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    image, entries, key, out = map(pathlib.Path, sys.argv[1:])
    starts = [l.split()[0] for l in entries.read_text().splitlines() if l.strip() and not l.startswith("#")]
    names = subprocess.run([str(key), str(image)] + starts, check=True, capture_output=True, text=True).stdout.split("\n")
    out.mkdir(parents=True, exist_ok=True)
    for name in filter(None, (n.strip() for n in names)):
        if " " in name:
            print(f"left out: {name}")
            continue
        shutil.copyfile(image, out / f"{name}.bin")
    print(f"{out}: {len(list(out.glob('*.bin')))} programs")


main()
