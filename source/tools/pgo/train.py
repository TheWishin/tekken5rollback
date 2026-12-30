# SPDX-License-Identifier: GPL-3.0-or-later
"""Developer's PC only: the profile a player's game.dll is compiled with (docs/PROFILE.md).

    python -B tools/pgo/train.py <t5ps2|tag1> --t5run <t5run.exe> --dll <training game.dll> --boot <boot file>
        --disc <iso> --out <folder> [--frames 1500] [--wrap <command before every run>]

Plays fights of several fighters and stages with random pads and a forced correction of 8 frames every 9 frames, so
played and repeated frames count as they do online, then merges the counters into <out>/profile.proftext."""
import argparse
from pathlib import Path
import shlex
import shutil
import subprocess
import os
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "player"))
import profile_guide  # noqa: E402

# fighters, stage, rounds, seconds, costumes (match/match.cpp); not the fights the speed is measured with
FIGHTS = {
    "tag1": ("4+5,6+7,2,5,0", "8+9,10+11,7,5,0", "18+19,20+21,10,5,0", "12+13,1+3,0,5,0", "22+23,24+25,14,5,0"),
    "t5ps2": ("1,3,2,5,0", "6,7,7,5,0", "10,12,11,5,0", "17,20,0,5,0", "24,28,13,5,0"),
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("game", choices=sorted(FIGHTS))
    for name in ("--t5run", "--dll", "--boot", "--disc", "--out"):
        ap.add_argument(name, type=Path, required=True)
    ap.add_argument("--frames", type=int, default=1500)
    ap.add_argument("--wrap", default="")
    ap.add_argument("--profdata", default=shutil.which("llvm-profdata") or "C:/Program Files/LLVM/bin/llvm-profdata.exe")
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    raws = []
    for n, fight in enumerate(FIGHTS[a.game]):
        raw = a.out / f"{a.game}-{n}.profraw"
        raw.unlink(missing_ok=True)
        env = dict(os.environ, PS2G_FIGHT=fight, PS2G_GAME_DLL=str(a.dll), LLVM_PROFILE_FILE=str(raw),
                   T5_ROLLBACK=f"fight={21 + n},mode=force,depth=8,every=9,count={a.frames}")
        with (a.out / f"{a.game}-{n}.log").open("wb") as log:
            code = subprocess.run([*shlex.split(a.wrap), str(a.t5run), str(a.boot), "--disc", str(a.disc), "--gs", "none",
                                   "--rtc", "1735689600", "--threads", "ee-vu-gs", "--frames", str(a.frames + 6000)],
                                  env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT).returncode
        print(fight, "exit", code, raw.stat().st_size if raw.exists() else "no counters", flush=True)
        if raw.exists():
            raws.append(str(raw))
    text = a.out / "profile.proftext"
    subprocess.run([a.profdata, "merge", "--text", "-o", str(text), *raws], check=True)
    # Functions that never ran say nothing the compiler does not assume for a function the file does not name.
    data = text.read_bytes().replace(b"\r\n", b"\n")
    if not data.startswith(b"# IR"):
        records = profile_guide.parse(data)
        with text.open("w", encoding="ascii", newline="\n") as out:
            for name, digest, counts in sorted(records):
                out.write("\n".join([name, "# Func Hash:", str(digest), "# Num Counters:", str(len(counts)),
                                     "# Counter Values:", *map(str, counts), "", ""]))
        print(f"{text}: {len(records)} functions, {text.stat().st_size} bytes")


if __name__ == "__main__":
    main()
