# SPDX-License-Identifier: GPL-3.0-or-later
"""Two games of different builds that are told to play each other (no lobby in between, as "play by address" would
do it): both must refuse at the handshake, say why, and end at once. No fight starts.

    python -B devtools/online/build_pair.py --host <player folder A> --join <player folder B> --iso <disc image>
                                            --out <folder> [--game t5ps2]

Exit 0: both result files say build_mismatch, both games ended with code 10 within the time limit.
"""
import argparse
import json
import os
import socket
import subprocess
import sys
import time
from pathlib import Path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", type=Path, required=True)
    ap.add_argument("--join", type=Path, required=True)
    ap.add_argument("--iso", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--game", default="t5ps2")
    ap.add_argument("--seconds", type=float, default=90)
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    children, folders = [], []
    try:
        for i, root in enumerate((a.host.resolve(), a.join.resolve())):
            where = a.out.resolve() / ("join" if i else "host")
            where.mkdir(exist_ok=True)
            folders.append(where)
            for f in where.glob("*.json"):
                f.unlink()
            (where / "pad.txt").write_text("t0 pad0 connect\n", encoding="ascii")
            env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "T5_", "COREGS_"))}
            env.update(PS2G_NET=f"join:127.0.0.1:{port}" if i else f"host:{port}", PS2G_NET_BIND="127.0.0.1",
                       PS2G_NET_SEED="77", PS2G_NET_MATCH="builds", PS2G_NET_TIMEOUT="12",
                       PS2G_NET_CONNECT_TIMEOUT="60", PS2G_FIGHT="0,1,0,1,30", PS2G_NET_DIR=str(where),
                       PS2G_RESULT_FILE=str(where / "result.json"), PS2G_ISO=str(a.iso.resolve()),
                       PS2G_PAD_FAKE=str(where / "pad.txt"), PS2G_VSYNC="0", PS2G_AUDIO_MUTE="1",
                       SDL_AUDIO_DRIVER="dummy", PS2G_NO_DIALOGS="1", PS2G_WINDOW_BACKGROUND="1",
                       PS2G_WINDOW_POS="-12000,-12000", PS2G_WINDOW_SIZE="640x480")
            with (where / "game.log").open("wb") as log:
                children.append(subprocess.Popen([str(root / "bin" / "runtime" / "ps2play.exe"), "--root", str(root),
                                                  "--game", a.game], cwd=root, env=env, stdin=subprocess.DEVNULL,
                                                 stdout=log, stderr=subprocess.STDOUT,
                                                 creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS
                                                 | subprocess.CREATE_NO_WINDOW))
        t0 = time.time()
        while any(c.poll() is None for c in children) and time.time() - t0 < a.seconds:
            time.sleep(0.2)
        took = time.time() - t0
        codes = [c.poll() for c in children]
        ok = True
        for where, code, root in zip(folders, codes, (a.host, a.join)):
            try:
                r = json.loads((where / "result.json").read_text(encoding="utf-8"))
            except (OSError, ValueError):
                r = {}
            build = (root / "game" / "build_id.txt").read_text(encoding="ascii").strip()
            log = (where / "game.log").read_text(encoding="utf-8", errors="replace")
            said = [line for line in log.splitlines() if "build" in line.lower() or "mismatch" in line.lower()][-3:]
            print(where.name, "build", build, "exit", code, "end", r.get("end"), "reason", r.get("reason"),
                  "detail", r.get("detail"), "| log:", " / ".join(said)[:300])
            ok = ok and code == 10 and r.get("end") == "build_mismatch"
        print("both ended after %.1f s" % took, "OK" if ok else "FAILED")
        return 0 if ok else 1
    finally:
        for c in children:
            if c.poll() is None:
                c.kill()
            c.wait()


if __name__ == "__main__":
    sys.exit(main())
