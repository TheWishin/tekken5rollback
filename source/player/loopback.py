# SPDX-License-Identifier: GPL-3.0-or-later
"""Run a muted loopback pair from a two-game slot. Use a new directory per run."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import time


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", choices=("tag1", "t5ps2"))
    for arg in ("build", "out", "iso"):
        p.add_argument(arg, type=Path)
    p.add_argument("--fight", help="One round by default")
    p.add_argument("--rematch", action="store_true")
    p.add_argument("--game-dir", type=Path, help="Use an installed game directory containing game.dll and build_id.txt")
    p.add_argument("--scripted", action="store_true", help="Test transport only, end at frame 300")
    p.add_argument("--winner", type=int, choices=(1, 2), default=1, help="The side that attacks: host 1, join 2")
    a = p.parse_args()
    if a.scripted and a.rematch:
        p.error("Use --rematch with a direct fight")
    game = a.game
    root = a.out.resolve()
    root.mkdir(parents=True, exist_ok=False)
    exe = a.build.resolve() / "ps2play.exe"
    if a.game_dir:
        build = (a.game_dir / "build_id.txt").read_text(encoding="ascii").strip()
    else:
        build = hashlib.sha256(exe.read_bytes()).hexdigest()[:16]
    fight = a.fight or ("0+1,2+3,4,1,30" if game == "tag1" else "0,2,4,1,30")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    children = []
    folders = [root / name for name in ("host", "join")]
    try:
        for i, where in enumerate(folders):
            where.mkdir()
            if a.game_dir:
                (where / "game").mkdir()
                for file in ("game.dll", "build_id.txt"):
                    shutil.copyfile(a.game_dir / file, where / "game" / file)
            env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "T5_", "COREGS_"))}
            script = "t0 pad0 connect\n"
            if i == a.winner - 1:
                # A fighter who stands still guards high and middle attacks by himself: walk up and kick low.
                forward = "DLEFT" if i else "DRIGHT"
                script += "".join(f"f{n} pad0 press {forward} 10\nf{n + 12} pad0 press DDOWN+B 4\n"
                                  for n in range(100, 18000, 26))
            (where / "fake.txt").write_text(script, encoding="ascii")
            env.update(PS2G_NET=f"join:127.0.0.1:{port}" if i else f"host:{port}",
                       PS2G_NET_BIND="127.0.0.1", PS2G_NET_BUILD=build,
                       PS2G_NET_SEED="12345", PS2G_NET_DELAY="2", PS2G_NET_MATCH="first",
                       PS2G_NET_TIMEOUT="12", PS2G_NET_CONNECT_TIMEOUT="60",
                       PS2G_VSYNC="0",
                       PS2G_WINDOW_BACKGROUND="1", PS2G_WINDOW_POS="-12000,-12000", PS2G_WINDOW_SIZE="640x480",
                       PS2G_AUDIO_MUTE="1", PS2G_NO_DIALOGS="1", PS2G_ISO=str(a.iso.resolve()),
                       PS2G_PAD_FAKE=str(where / "fake.txt"), PS2G_RESULT_FILE=str(where / "first.json"),
                       COREGS_HW_SHADER_CACHE=str(where / "shaders"))
            if a.scripted:
                env.update(PS2G_NET_LIVE="100", PS2G_NET_END="300")
            else:
                env["PS2G_FIGHT"] = fight
                if a.rematch:
                    env["PS2G_CTL_DIR"] = str(where)
            with (where / "player.log").open("wb") as log:
                children.append(subprocess.Popen([exe, "--root", where, "--game", game], cwd=where,
                    env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                    creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW))

        def wait_for(condition, seconds):
            deadline = time.monotonic() + seconds
            while not condition():
                if all(child.poll() is not None for child in children) or time.monotonic() > deadline:
                    raise SystemExit(f"Incomplete session. Check both player.log files in {root}")
                time.sleep(.1)

        for seq, name in enumerate(("first", "second") if a.rematch else ("first",), 1):
            wait_for(lambda: all((w / f"{name}.json").exists() for w in folders), 240)
            results = [json.loads((w / f"{name}.json").read_bytes()) for w in folders]
            for side, r in enumerate(results):
                print(name, side, r.get("end"), r.get("frames"), r.get("winner"), r.get("rounds"), r.get("fps"))
                if r.get("match") != name or r.get("end") != "finished":
                    raise SystemExit(f"Unexpected match or termination on side {side}")
                if a.scripted and (r.get("frames") != 300 or r.get("live_frames") != 201 or
                                   not r.get("pad_frames", [0])[0]):
                    raise SystemExit(f"Scripted input did not complete on side {side}")
                if not a.scripted and not r.get("match_result_proven"):
                    raise SystemExit(f"No proven result on side {side}")
            for key in ("end", "frames", "hash", "winner", "rounds", "match"):
                if results[0].get(key) != results[1].get(key):
                    raise SystemExit(f"Peers disagree on {key}")
            if any(not r.get("hash_agreed") or r.get("hash_mismatches") for r in results):
                raise SystemExit("The final hash was not agreed")
            if not results[0].get("hash"):
                raise SystemExit("Missing hash")
            if not a.scripted and results[0].get("winner") != a.winner:
                raise SystemExit(f"Winner {results[0].get('winner')}, expected {a.winner}")
            if a.rematch:
                def idle():
                    try:
                        return all(json.loads((w / "status.json").read_bytes()).get("phase") == "idle" for w in folders)
                    except (FileNotFoundError, PermissionError):
                        return False
                wait_for(idle, 12)
                for where in folders:
                    cmd = dict(seq=seq, cmd="quit")
                    if name == "first":
                        cmd.update(cmd="fight", fight=fight, match="second", result_file=str(where / "second.json"))
                    tmp = where / "cmd.part"
                    tmp.write_text(json.dumps(cmd), encoding="utf-8")
                    tmp.replace(where / "cmd.json")
        codes = [child.wait(15) for child in children]
        print("exit codes", codes)
        if any(codes):
            raise SystemExit(1)
    finally:
        for child in children:
            if child.poll() is None:
                child.kill()
            child.wait()


if __name__ == "__main__":
    main()

