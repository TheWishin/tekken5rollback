# SPDX-License-Identifier: GPL-3.0-or-later
"""How long after a button is read its picture is there: offline, with input delay and with rollback.

  python -B D:/tekken-ps2/slots/slot.py game --count 2 --timeout 900 -- python -B tests/net/latency.py
    --game t5 --exe <t5run.exe> --dll <game.dll> --out <folder> [--rtt 0 60 100 150] [--modes offline rollback lockstep]

The same fight twice, without and with one punch of the first player; the opponent does nothing. The first picture that differs
is the answer. Its number gives the frames; the times from every pad read to the picture as many frames later give the median
and the 95 % value. The times end when the picture is composed: the display adds its own, the same in every mode.
"""
import argparse
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rollback_match
from lockstep_pair import GAMES

PUNCH = {"t5": 2420, "tag": 1048}  # about 260 frames into the direct fight
POPEN = subprocess.Popen


def offline(o, d, env, frame, press):
    """The direct fight on one PC, without a session."""
    pads = [d / "pad1.txt", d / "pad2.txt"]
    pads[0].write_text("1:left:1\n" + (f"{frame}:square:4\n" if press else ""))
    pads[1].write_text("1:left:1\n")
    g = GAMES[o.game]
    with open(d / "log.txt", "wb") as log:
        subprocess.run([str(o.exe.resolve()), str(g["boot"]), "--disc", o.disc or str(g["disc"]), "--gs", "irongs", "--threads", "ee-vu-gs",
                        "--press-file", str(pads[0]), "--press-file2", str(pads[1]), "--pace", "59.94", "--frames", str(frame + 260)],
                       stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd=d, timeout=300, creationflags=0x4000 | 0x08000000,
                       env=dict(os.environ, PS2G_GAME_DLL=str(o.dll.resolve()), PS2G_NET="offline", PS2G_NET_DIR=str(d), PS2G_NET_SEED="0x20250101",
                                PS2G_FIGHT=rollback_match.FIGHTS[o.game], **env))
    return d


def online(o, d, env, frame, press, mode, rtt):
    def presses(path, side, frames, idle, _seed=0):
        path.write_text("1:left:1\n" + (f"{frame}:square:4\n" if press and not side else ""))
        return path

    rollback_match.presses = presses
    # The player's program paces a match with input delay; here t5run has to be told.
    rollback_match.subprocess.Popen = lambda c, **k: POPEN(c + (["--pace", "59.94"] if mode == "lockstep" else []), **k)
    sys.argv = ["rollback_match.py", "--game", o.game, "--exe", str(o.exe), "--dll", str(o.dll), "--out", str(d), "--case", "quit", "--at", "500",
                "--rtt", str(rtt)] + (["--disc", o.disc] if o.disc else []) + (["--lockstep"] if mode == "lockstep" else [])
    for k, v in env.items():
        for side in ("host", "join"):
            sys.argv += ["--env", f"{side}:{k}={v.replace(str(d), str(d / side))}"]
    if rollback_match.main():
        raise SystemExit("the match failed")
    return d / "host"


def times(d):
    shots = {int(x[0]): (x[1], int(x[3])) for x in (s.split() for s in (d / "pictures.txt").read_text().splitlines()) if len(x) == 4}
    pads = {}
    for line in (d / "pads.txt").read_text().splitlines():
        frame, at = line.split()
        pads.setdefault(int(frame), int(at))
    return shots, pads


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--game", required=True, choices=GAMES)
    a.add_argument("--exe", required=True, type=Path)
    a.add_argument("--dll", required=True, type=Path)
    a.add_argument("--disc")
    a.add_argument("--out", required=True, type=Path)
    a.add_argument("--rtt", type=int, nargs="+", default=[0, 60, 100, 150])
    a.add_argument("--modes", nargs="+", default=["offline", "rollback", "lockstep"], choices=("offline", "rollback", "lockstep"))
    o = a.parse_args()
    rows = []
    for mode in o.modes:
        frame = PUNCH[o.game]
        for rtt in [0] if mode == "offline" else o.rtt:
            runs = []
            for press in (False, True):
                d = o.out.resolve() / f"{mode}_{rtt}_{'press' if press else 'still'}"
                d.mkdir(parents=True, exist_ok=True)
                env = dict(T5_SHOT_HASH=f"{d / 'pictures.txt'}:{frame - 200}", T5_SHOT_HASH_ONLY=f"{frame - 3}:20", PS2G_NET_PAD_LOG=str(d / "pads.txt"),
                           COREGS_HW_DEINTERLACE="off")
                runs.append(offline(o, d, env, frame, press) if mode == "offline" else online(o, d, env, frame, press, mode, rtt))
            still, pressed = times(runs[0]), times(runs[1])
            differs = [n for n in sorted(still[0]) if n in pressed[0] and still[0][n][0] != pressed[0][n][0]]
            if not differs or differs[0] < frame:
                raise SystemExit(f"{mode} {rtt}: no picture shows the punch alone")
            live = re.search(r"live at frame (\d+), delay (\d+)", (runs[1] / "log.txt").read_text(errors="replace"))
            delay, later = int(live[2]) if live else 0, differs[0] - frame
            all_ms = sorted((shots[n + later][1] - at) / 1000 for shots, pads in (still, pressed) for n, at in pads.items()
                            if frame - 170 <= n < frame + 230 and n + later in shots)
            rows.append(f"{o.game:4} {mode:8} {rtt:4} ms round trip: input delay {delay}, picture {delay + later:2} frames after the read, "
                        f"{(pressed[0][differs[0]][1] - pressed[1][frame]) / 1000:6.1f} ms (every frame: median {statistics.median(all_ms):.1f}, 95 % {all_ms[int(len(all_ms) * .95)]:.1f})")
            print(rows[-1], flush=True)
    print("\n".join(["", *rows]))


if __name__ == "__main__":
    main()
