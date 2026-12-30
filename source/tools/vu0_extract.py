# SPDX-License-Identifier: GPL-3.0-or-later
"""Rebuild VU0 recordings from the player's extracted disc image.

python -I tools/vu0_extract.py games/tag1/vu0_recipe.txt SLUS_200.01 out
python -I tools/vu0_extract.py games/t5ps2/vu0_recipe.txt main_image.elf out

Use a separate output directory per game as the input to vurecomp --vu0.
"""
import hashlib
import re
import sys
from pathlib import Path


def extract(recipe, source, out):
    """Verify every 4 KiB image before writing the recorder's .bin and .txt pairs."""
    data = Path(source).read_bytes()
    images = {}
    for line, raw in enumerate(Path(recipe).read_text(encoding="ascii").splitlines(), 1):
        row = raw.partition("#")[0].split()
        if not row:
            continue
        if row[0] == "image" and len(row) >= 4:
            _, name, digest, *entries = row
            if (not re.fullmatch("[0-9A-F]{16}", name) or name in images
                    or any(not re.fullmatch("0[0-9A-F]{2}[08]", e) for e in entries)):
                raise ValueError(f"{recipe}:{line}: invalid VU0 image or entry")
            image = bytearray(4096)
            images[name] = image, digest, entries
        elif row[0] == "run" and len(row) == 4 and images:
            pos, offset, size = map(int, row[1:])
            if not (0 <= pos < pos + size <= 4096 and 0 <= offset <= len(data) - size):
                raise ValueError(f"{recipe}:{line}: VU0 slice out of range")
            image[pos:pos + size] = data[offset:offset + size]
        else:
            raise ValueError(f"{recipe}:{line}: invalid VU0 recipe")
    if not images:
        raise ValueError(f"{recipe}: no VU0 images")
    for name, (image, digest, _) in images.items():
        if hashlib.sha256(image).hexdigest() != digest:
            raise ValueError(f"{source}: SHA-256 mismatch for VU0 image {name}")

    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    for name, (image, _, entries) in images.items():
        (out / (name + ".bin")).write_bytes(image)
        (out / (name + ".txt")).write_bytes("".join(e + "\n" for e in entries).encode("ascii"))


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    try:
        extract(*sys.argv[1:])
    except (OSError, ValueError) as error:
        sys.exit(str(error))
