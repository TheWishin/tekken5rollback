# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Tag's boot-file recipe against private recordings and vurecomp output."""
import argparse
import hashlib
import pathlib
import shutil
import subprocess
import sys

Path = pathlib.Path
TOOLS = Path(__file__).resolve().parent
GAME = TOOLS.parent / "games/tag1"


def compare_files(left, right, pattern):
    files = {p.name for p in left.glob(pattern)}
    if not files or files != {p.name for p in right.glob(pattern)}:
        sys.exit(f"{left} and {right} have different or empty file lists")
    for name in sorted(files):
        if (left / name).read_bytes() != (right / name).read_bytes():
            sys.exit(f"{name} differs between {left} and {right}")
    print(f"{left.name} == {right.name} ({len(files)} files)", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("boot_dir", type=Path, help="directory containing SLUS_200.01")
    parser.add_argument("vurecomp", type=Path)
    parser.add_argument("vu_key", type=Path)
    parser.add_argument("out", type=Path, help="new directory for private files")
    parser.add_argument("recordings", type=Path, nargs="+")
    args = parser.parse_args()
    out = args.out
    out.mkdir(parents=True, exist_ok=False)
    recorded = out / "recordings"
    recorded.mkdir()
    sources = {}
    for folder in args.recordings:
        if not folder.is_dir():
            sys.exit(f"Missing recording directory {folder}")
        for path in folder.glob("*.bin"):
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            if sources.setdefault(path.name, digest) != digest:
                sys.exit(f"Inconsistent recordings for {path.name}")
            shutil.copyfile(path, recorded / path.name)
    if len(set(sources.values())) != 1:
        sys.exit("Expected exactly one VU1 image across all recorded starts")
    print(f"{len(sources)} distinct recorded starts, image SHA-256 {next(iter(sources.values()))}", flush=True)

    cut = out / "cut"
    subset = out / "cut_recorded"
    subset.mkdir()
    subprocess.run([sys.executable, "-B", TOOLS / "vu_cut.py", GAME / "vu1_recipe.txt",
                    args.boot_dir, cut], check=True)
    for name in sources:
        if not (cut / name).exists():
            sys.exit(f"Recording missing from recipe: {name}")
        shutil.copyfile(cut / name, subset / name)
    compare_files(recorded, subset, "*.bin")
    expanded = out / "expanded"
    subprocess.run([sys.executable, "-B", TOOLS / "vu_entries.py", recorded / next(iter(sources)),
                    GAME / "vu1_entries.txt", args.vu_key, expanded], check=True)
    compare_files(expanded, cut, "*.bin")
    for folder, target in ((recorded, "gen_recorded"), (subset, "gen_subset"),
                           (expanded, "gen_expanded"), (cut, "gen_full")):
        result = subprocess.run([args.vurecomp, folder, out / target], check=True, capture_output=True, text=True)
        if result.stderr:
            sys.exit(result.stderr)
        print(f"{target}: {result.stdout.strip()}", flush=True)
        table = (out / target / "vu1_table.cpp").read_text()
        for path in folder.glob("*.bin"):
            if "vu1_" + path.stem.split("_")[0] not in table:
                sys.exit(f"{target} is missing {path.name}")
    compare_files(out / "gen_recorded", out / "gen_subset", "*.cpp")
    compare_files(out / "gen_expanded", out / "gen_full", "*.cpp")


if __name__ == "__main__":
    main()
