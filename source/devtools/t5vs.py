# SPDX-License-Identifier: GPL-3.0-or-later
"""One t5run coverage pass. Run through slot.py game. Requires -DT5_MATCH=ON."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys

MODELS = [25, 36, 34, 0, 2, 12, 51, 16, 14, 5, 9, 7, 43, 32, 28, 21,
          23, 41, 38, 30, 31, 47, 59, 73, 70, 49, 66, 63, 54, 56, 45, 68]
STAGES = [5, 1, 0, 3, 13, 9, 2, 4, 10, 8, 6, 7, 11, 12, 15, 16]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("exe", "boot", "iso", "out"):
        p.add_argument(name, type=Path)
    p.add_argument("--first", type=int, default=0)
    p.add_argument("--count", type=int, default=8)
    p.add_argument("--frames", type=int)
    p.add_argument("--compare", type=Path, help="require the same first-live frames and hashes as this run folder")
    p.add_argument("--quick", action="store_true", help="cap each round clock at two seconds in RAM")
    p.add_argument("--pictures", type=int, default=0, help="use IronGS, capture every N frames")
    p.add_argument("--reverse", action="store_true", help="swap costumes and make P2 attack")
    args = p.parse_args()
    if not 0 <= args.first < args.first + args.count <= 16:
        p.error("select a non-empty range of the 16 fights")
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    for sub in ("vu", "shots"):
        (out / sub).mkdir()
    lines, wanted = [], []
    for i in range(args.first, args.first + args.count):
        a, b = 2 * i, 2 * i + 1
        ca = (i + int(args.reverse)) % 2
        cb = 1 - ca
        if a == 20:
            ca = 0
        if b == 19:
            cb = 0
        seconds = (30, 40, 60, 80, 99)[i % 5]
        lines.append(f"{a},{b},{i},1,{seconds},{ca},{cb}")
        model_a = MODELS[a] + (0 if a == 20 else ca)
        model_b = MODELS[b] + (0 if b == 19 else cb)
        wanted.append((model_a, model_b, STAGES[i], 1, 120 if args.quick else 60 * seconds))
    # A full round can last until timeout if the scripted attacks miss.
    frames = args.frames or 1600 + 1300 * args.count
    if not args.frames and not args.quick:
        frames += sum(row[-1] for row in wanted)
    direction = "left" if args.reverse else "right"
    attacks = [direction + "+square", direction + "+triangle", "down+circle", direction + "+cross"]
    with (out / "pad.txt").open("w") as pad:
        # Leave enough time to walk into range between attack strings.
        for f in range(1600, frames, 96):
            print(f"{f}:{direction}:45", file=pad)
            for i, attack in enumerate(attacks):
                print(f"{f + 45 + i * 12}:{attack}:5", file=pad)
    env = dict(os.environ, PS2G_FIGHT=lines[0], T5_NEXT_FIGHTS=";".join(lines[1:]),
               PS2_VU_RECORD=str(out / "vu"), T5_HOLD="3a916f:1" if args.reverse else "3a9a3f:1",
               RUN_TIMEOUT="525", RUN_TAIL="1")
    if args.quick:
        env["T5_HOLD"] += ",151f99:78"
    cmd = [sys.executable, "-B", Path(__file__).with_name("run.py"), args.exe, out, str(frames),
           "--", args.boot, "--disc", args.iso, "--rtc", "1735689600", "--threads", "ee-vu-gs",
           "--press2-file" if args.reverse else "--press-file", out / "pad.txt", "--gs"]
    if args.pictures:
        cmd += ["irongs", "--frames-dir", out / "shots", "--frame-every", str(args.pictures)]
    else:
        cmd += ["discard"]
    run = subprocess.run(cmd, env=env, check=True, stdout=subprocess.PIPE, text=True)
    print(run.stdout, end="")
    # run.py prints the guest exit status and can itself exit normally on timeout.
    if not run.stdout.startswith("exit 0 "):
        return 1
    log = (out / "log.txt").read_text(errors="replace")
    if args.compare:
        def fingerprints(text):
            return [line for line in text.splitlines() if line.startswith("[match] live ")]
        reference = fingerprints((args.compare / "log.txt").read_text(errors="replace"))
        observed = fingerprints(log)
        if len(reference) != args.count or reference != observed:
            print("first-live frame or fingerprint mismatch", file=sys.stderr)
            for index, (a, b) in enumerate(zip(reference, observed)):
                if a != b:
                    print("match", index, "expected", a, "observed", b)
            print("reference and observed counts", len(reference), len(observed))
            return 1
        print("matching first-live fingerprints", len(observed))
    results, live = [], []
    for row in log.splitlines():
        if row.startswith("[match] n="):
            print(row)
            values = list(map(int, re.findall(r"\d+", row)))
            if values[2] == 3:
                live.append(tuple(values[-5:]))
            if values[2] == 5:
                results.append(tuple(values[3:6]))
    unknown = [x.stem for x in (out / "vu").glob("*.bin")]
    if unknown:
        print("VU1 interpreter", unknown)
    print(f"live {len(live)}, results {len(results)}, unknown VU1 {len(unknown)}")
    win = (0, 1, 2) if args.reverse else (1, 0, 1)
    if live != wanted:
        print("expected", wanted, "observed", live)
    if results != [win] * args.count:
        print("expected wins", [win] * args.count, "observed", results)
    return int(live != wanted or results != [win] * args.count or bool(unknown)
               or "[ee] halted: frame limit reached" not in log)


if __name__ == "__main__":
    sys.exit(main())
