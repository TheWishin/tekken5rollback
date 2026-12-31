# SPDX-License-Identifier: GPL-3.0-or-later
"""Translate the verified local disc. Only offsets and digests ship."""
import hashlib
import re
import shutil
import sys
from pathlib import Path

from disc import read_iso_file

# SHA-256 over ordered relative names and content digests, never machine paths.
# Refresh together with the reference audits when EE or VU1 output changes.
EE_VU1_TREES = {
    "tag1": "19d075a7d41d20ac53917bc61c493881a6e7e24c33bff543ee44dbb925f0dedd",
    "t5ps2": "c0ee0af346f2f7ca80238004039d033b33054d8c5a7c1696dbf289007b365776",
}


def extract(root: Path, game: str, iso: Path, work: Path, run) -> Path:
    image = work / "image"
    image.mkdir(parents=True, exist_ok=True)
    if game == "tag1":
        boot = image / "SLUS_200.01"
        boot.write_bytes(read_iso_file(iso, boot.name))
        return boot
    if game != "t5ps2":
        raise ValueError("Unknown game")
    run([str(root / "bin/tools/t5disc.exe"), "extract", str(iso.resolve()), "image"], work)
    return image / "SLUS_210.59.elf"


def _rebuild_vu(recipe: Path, image: Path, out: Path):
    # Reuse the unpacked files. Check every 16 KiB program before vurecomp.
    sources = {}
    name = None

    def save():
        if name is not None:
            if hashlib.sha256(code).hexdigest() != digest:
                raise ValueError(f"Disc data does not match the VU1 recipe for {name}.")
            (out / (name + ".bin")).write_bytes(code)

    for line in recipe.read_text(encoding="ascii").splitlines():
        words = line.split()
        if not words or words[0].startswith("#"):
            continue
        if words[0] == "program":
            save()
            _, name, digest = words
            if not re.fullmatch(r"[0-9A-Fa-f]{16}_[0-9A-Fa-f]{4}", name):
                raise ValueError("Bad VU1 program name.")
            code = bytearray(16384)
        elif words[0] == "run" and name is not None:
            _, dest, filename, offset, length = words
            if not re.fullmatch(r"main_image\.elf|module[0-6]\.bin|SLUS_200\.01", filename):
                raise ValueError("Bad VU1 program source.")
            if filename not in sources:
                sources[filename] = (image / filename).read_bytes()
            data = sources[filename]
            d, i, n = map(int, (dest, offset, length))
            if min(d, i, n) < 0 or d + n > len(code) or i + n > len(data):
                raise ValueError("Invalid VU1 program offsets.")
            code[d:d+n] = data[i:i+n]
        else:
            raise ValueError("Invalid VU1 recipe.")
    if not name:
        raise ValueError("Missing VU1 programs.")
    save()


def tree_hash(gen: Path) -> str:
    h = hashlib.sha256()
    files = sorted(p.relative_to(gen).as_posix() for p in gen.rglob("*") if p.is_file())
    for f in files:
        h.update(f.encode() + b"\0" + hashlib.sha256((gen / f).read_bytes()).digest())
    return h.hexdigest()


def generate(root: Path, game: str, work: Path, run, *, force=False) -> Path:
    tools = root / "bin/tools"
    gen, vu = work / "gen", work / "vurec"
    recipe = root / "games" / game / "vu0_recipe.txt"
    # A killed compile can resume from a verified translation. Never trust
    # timestamps or an old state file. VU0 has its own recipe and validation.
    if not force and not recipe.is_file() and gen.is_dir() and tree_hash(gen) == EE_VU1_TREES[game]:
        return gen
    for directory in (gen, vu):
        if directory.exists():
            shutil.rmtree(directory)
        directory.mkdir()
    # Both translators take narrow arguments. The working directory and exe
    # are passed via CreateProcessW. Keep all other arguments relative.
    if game == "tag1":
        data = root / "games/tag1"
        entries = data / "entries.txt"
        args = ["image/SLUS_200.01", "--entries", "entries.txt"]
    elif game == "t5ps2":
        data = root / "data"
        entries = data / "mode_entries.txt"
        args = ["image/main_image.elf", "--entries", "entries.txt"]
        for p in ("TK5DATA4.BIN", "T1.BIN", "T2.BIN", "T3.BIN", "DW.BIN"):
            args.extend(["--program", "image/programs/" + p])
    else:
        raise ValueError("Unknown game")
    shutil.copyfile(entries, work / "entries.txt")
    hooks = root / "games" / game / "hooks.txt"
    if hooks.is_file():
        shutil.copyfile(hooks, work / "hooks.txt")
        args.extend(["--hooks", "hooks.txt"])
    _rebuild_vu(data / "vu1_recipe.txt", work / "image", vu)
    run([str(tools / "eerecomp.exe"), *args, "--out", "gen/ee"], work)
    run([str(tools / "vurecomp.exe"), "vurec", "gen/vu1"], work)
    tree = tree_hash(gen)
    if tree != EE_VU1_TREES[game]:
        print(f"translated tree {tree}", flush=True)  # the new digest, for whoever changed a translator
        raise ValueError("Translation does not match this game version. Extract the full release again.")
    if recipe.is_file():
        vu0 = work / "vu0rec"
        if vu0.exists():
            shutil.rmtree(vu0)
        run([sys.executable, "-I", "-B", str(root / "tools/vu0_extract.py"),
             str(recipe), args[0], "vu0rec"], work)
        run([str(tools / "vurecomp.exe"), "--vu0", "vu0rec", "gen/vu0"], work)
        if not any((gen / "vu0").glob("vu0_*.cpp")):
            raise ValueError("The vector program translation is incomplete. Press Build to try again.")
    return gen
