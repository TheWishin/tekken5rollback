# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise a contiguous range of Tag VS matches. Run under slot.py game.
Example: python -B devtools/tag_matrix.py roster1 0 5
Set TAG_EXE and TAG_RUNS as for tag_play.py, use a new output name each time.
"""
from pathlib import Path
import argparse
import os
import re
import subprocess
import sys

from tag_play import ROOT, RUNS


def check(log, cases):
    passed = 0
    if re.search(r"missing code|unmapped|unhandled|not implemented", log, re.I):
        print("Unexpected guest diagnostic. Inspect log.txt")
        return False
    for i, case in enumerate(cases, 1):
        rows = [s for s in log.splitlines() if s.startswith(f"[vs] match {i} ")]
        a, b, stage, wins, seconds, ca, cb = case.split(",")
        ids = [int(n) for n in (a + "+" + b).split("+")]
        costumes = [int(n) for n in (ca + "+" + cb).split("+")]
        target = (f"picks {bytes(ids[::-1]).hex().upper()} costumes {bytes(costumes[::-1]).hex().upper()} "
                  f"stage {stage} rounds {wins} time-index {[30, 40, 60, 80, 99, 0].index(int(seconds))}")
        live = any(" Fight live 1 " in s and s.endswith(target) for s in rows)
        leads = any(s.endswith(f"active 0/0 fighters {ids[0]}/{ids[2]}") for s in rows)
        tags = any(s.endswith(f"active 1/1 fighters {ids[1]}/{ids[3]}") for s in rows)
        score = f"{wins}-0 winner 1" if i % 2 else f"0-{wins} winner 2"
        result = any(" MatchOver " in s and f" wins {score} " in s for s in rows)
        print(f"{case} live={live} leads={leads} tagged={tags} scored={result}")
        passed += live and leads and tags and result
    print(f"Passed {passed}/{len(cases)}")
    return passed == len(cases)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name")
    parser.add_argument("start", type=int, help="zero-based first row")
    parser.add_argument("count", type=int)
    parser.add_argument("--frames", type=int)
    parser.add_argument("--gs", choices=("irongs", "discard"), default="irongs")
    parser.add_argument("--check-only", action="store_true")
    args = parser.parse_args()
    lines = (ROOT / "tests/scenarios_tag/vs_matrix.txt").read_text().splitlines()
    cases = [s for s in lines if s and not s.startswith("#")][args.start:args.start + args.count]
    if args.start < 0 or not cases or len(cases) != args.count:
        parser.error("invalid matrix range")
    folder = RUNS / args.name
    if not args.check_only:
        if folder.exists():
            parser.error("use a new run name")
        env = dict(os.environ, TAG_QUICK="140")
        frames = args.frames or (550 + 1350 * len(cases))
        command = [sys.executable, "-B", str(ROOT / "devtools/tag_play.py"), args.name, str(frames),
                   "--threads", "1", "--gs", args.gs, "--vs", ";".join(cases), "--every", "100", "--div", "4"]
        subprocess.run(command, env=env, check=True)
    if any((folder / "vurec").glob("*.bin")):
        sys.exit("New VU1 recordings, check the recipe")
    if not check((folder / "log.txt").read_text(errors="replace"), cases):
        sys.exit(1)


if __name__ == "__main__":
    main()
