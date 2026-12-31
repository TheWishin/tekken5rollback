# SPDX-License-Identifier: GPL-3.0-or-later
"""Pictures and sounds of a match with forced corrections against the same match without any.

  python -B D:/tekken-ps2/slots/slot.py game --timeout 900 -- python -B tests/rollback_pictures.py
    --game t5 --exe <t5run.exe> --dll <game.dll> --out <folder> [--first 1990 --count 3000 --every 20 --depth 7]
    [--scale 3] [--api d3d11] [--paced] [--deinterlace] [--shots first:step:count]

Every --every frames both pads are wrong for 1 to --depth frames (in turn), then the machine goes back and runs them again on the
right ones. The frames run again are not drawn: the first picture after a correction is the last one drawn on wrong pads. From
the second on every picture must be the reference's, bit for bit, and every sound of the reference must be heard exactly once. The usual deinterlacer remembers the last pictures shown, wrong ones too; --deinterlace
leaves it on and counts the up to three pictures after a correction in which that can be seen.
"""
import argparse
from collections import Counter, defaultdict
import os
from pathlib import Path
import re
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent / "net"))
from lockstep_pair import GAMES

THROWS, PARTNER = ["square+cross", "triangle+circle"], ["l1", "r1", "l2", "r2"]
MOVES = (["right", "square", "right+triangle", "down+circle", "right+square", "cross", "triangle", "circle", "down+cross", "right:9", "right:14"],
         ["left", "circle", "left+square", "down+cross", "left+triangle", "square", "down+square", "triangle", "left:9", "left:14", "up+left"])


def presses(game, out, last):
    """The menus of a VS match, then moves on both pads, always the same ones."""
    menus_end, files = 1690 if game == "tag" else 1990, []
    for side in (0, 1):
        moves = MOVES[side] + THROWS + (PARTNER if game == "tag" else [])
        lines = [x.strip() for x in (GAMES[game]["scripts"] / f"vs_p{side + 1}.txt").read_text().splitlines()]
        lines = [x for x in lines if x and x[0] != "#" and int(x.split(":")[0]) < menus_end]
        n, k = menus_end + 7 * side, 11 + side
        while n < last:
            k = (k * 1103515245 + 12345) & 0x7FFFFFFF
            move = moves[(k >> 16) % len(moves)]
            hold = int(move.split(":")[1]) if ":" in move else 2 + (k >> 8) % 5
            lines.append(f"{n}:{move.split(':')[0]}:{hold}")
            n += hold + 2 + (k >> 20) % 9
        files.append(out / f"pad{side + 1}.txt")
        files[-1].write_text("\n".join(lines) + "\n")
    return files


def pictures(path):
    return {int(x[0]): x[1:3] for x in (line.split() for line in path.read_text().splitlines()) if len(x) == 4}


def sounds(path, first):
    found = re.findall(r"\[spu2\] kon ([\d.]+) (\d) (\d+) ssa (\w+) pitch (\w+) sounding \d (\w+)", path.read_text(errors="replace"))
    return [(x[:5], x[5]) for x in found if float(x[0]) >= first / 59.94]


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--game", required=True, choices=GAMES)
    a.add_argument("--exe", required=True, type=Path)
    a.add_argument("--dll", required=True, type=Path)
    a.add_argument("--disc")
    a.add_argument("--out", required=True, type=Path)
    a.add_argument("--first", type=int)
    a.add_argument("--count", type=int, default=3000)
    a.add_argument("--every", type=int, default=20)
    a.add_argument("--depth", type=int, default=7)
    a.add_argument("--scale", type=float, default=1)
    a.add_argument("--api", default="vulkan")
    a.add_argument("--paced", action="store_true")
    a.add_argument("--deinterlace", action="store_true")
    a.add_argument("--shots")
    a.add_argument("--spec", help="more of T5_ROLLBACK for both runs, @ is the run's folder: parts=@/parts.txt")
    a.add_argument("--timeout", type=int, default=600)
    o = a.parse_args()
    g, out = GAMES[o.game], o.out.resolve()
    first = o.first or (3000 if o.game == "tag" else 1990)
    fail = []
    for run in ("reference", "corrected"):
        d = out / run
        d.mkdir(parents=True, exist_ok=True)
        pads = presses(o.game, d, first + o.count + 100)
        env = {k: v for k, v in os.environ.items() if k == "PS2G_RB_SKIPS" or not k.startswith(("PS2G_", "T5_", "COREGS_"))}
        env.update(PS2G_GAME_DLL=str(o.dll.resolve()), PS2_SPU2_KEYON_LOG="1", T5_SHOT_HASH=f"{d / 'pictures.txt'}:{first}", COREGS_HW_API=o.api,
                   COREGS_HW_SCALE=f"{o.scale:g}", COREGS_HW_DUMP_SOURCE="upscaled" if o.scale > 1 else "scanout",
                   T5_ROLLBACK=f"first={first},count={o.count}," + (f"mode=record,hashes={out / 'state.txt'}" if run == "reference" else
                                                                      f"mode=shown,every={o.every},depth={o.depth},check={out / 'state.txt'}") + (f",{o.spec.replace('@', d.as_posix())}" if o.spec else ""))
        if not o.deinterlace:
            env["COREGS_HW_DEINTERLACE"] = "off"
        cmd = [str(o.exe.resolve()), str(g["boot"]), "--disc", o.disc or str(g["disc"]), "--rtc", "1735689600", "--gs", "irongs", "--threads", "ee-vu-gs",
               "--press-file", str(pads[0]), "--press-file2", str(pads[1]), "--frames", str(first + o.count + 3)]
        if o.paced:
            cmd += ["--pace", "59.94", "--mark", str(first)]
        if o.shots:
            (d / "shots").mkdir(exist_ok=True)
            cmd += ["--shots", o.shots, "--frames-dir", str(d / "shots")]
        with open(d / "log.txt", "wb") as log:
            code = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env, cwd=d, timeout=o.timeout,
                                  creationflags=0x4000 | 0x08000000).returncode
        text = (d / "log.txt").read_text(errors="replace")
        for line in re.findall(r"\[(?:show|rollback-test)\] .*", text):
            print(f"  {run}: {line[:300]}")
        if code or "[rollback-test] PASS" not in text:
            fail.append(f"{run}: exit code {code}, no PASS")

    ref, got = (pictures(out / r / "pictures.txt") for r in ("reference", "corrected"))
    guessed = compared = 0
    late, wrong = Counter(), []
    for f in sorted(ref):
        if f <= first or f not in got:
            continue
        # The picture of boundary f shows what was drawn up to frame f - 1.
        at, depth = (f - 1 - first) % o.every, 1 + (f - 1 - first) // o.every % o.depth
        if at <= depth:
            guessed += 1
            continue
        compared += 1
        if ref[f] != got[f]:
            late[at - depth] += 1
            wrong.append(f)
    print(f"pictures: {len(ref)} without and {len(got)} with corrections, {next(iter(ref.values()))[1]}; {guessed} shown on wrong pads; "
          f"{compared} after a correction, {len(wrong)} different {wrong[:8]}")
    if not compared or (wrong and not o.deinterlace) or any(n > 2 for n in late):
        fail.append("pictures differ")
    if len(got) != len(ref):
        fail.append(f"{len(ref) - len(got)} pictures were not shown")

    want, log = sounds(out / "reference/log.txt", first), sounds(out / "corrected/log.txt", first)
    heard, again = defaultdict(list), set()
    for key, how in log:
        again.add(key) if how == "again" else heard[key].append(how)
    count = Counter()
    for key, _ in want:
        n = len(heard[key])
        count["twice" if n > 1 else heard[key][0] if n else "a moment earlier" if key in again else "never"] += 1
    extra = sum(len(v) for k, v in heard.items() if k not in {x[0] for x in want})
    print(f"sounds: {len(want)} in the reference, heard {dict(count)}; {extra} more only on wrong pads")
    if count["twice"] or count["never"]:
        fail.append("sounds twice or never")
    print("FAIL " + "; ".join(fail) if fail else "PASS")
    return int(bool(fail))


if __name__ == "__main__":
    sys.exit(main())
