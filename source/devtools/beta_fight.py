# SPDX-License-Identifier: GPL-3.0-or-later
"""One local direct fight in ps2play, muted and off the screen, decided by scripted pads.

beta_fight.py <game> <install> <iso> <out> [--winner 1|2] [--fight LINE] [--shot-frame N]

<install>: a folder made by tools/player/package_release.py (--dev) after build_game.py ran in it: it has
bin/runtime/ps2play.exe, game/game.dll and game/build_id.txt. <out>: a new folder; the run uses it as the game's
root (its own save and logs), so the install stays as it was. The side named by --winner attacks, the other side
stands still; the run passes when the game reports that side as the winner of the match.
Run it under a game slot."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", choices=("tag1", "t5ps2"))
    for name in ("install", "iso", "out"):
        p.add_argument(name, type=Path)
    p.add_argument("--winner", type=int, choices=(1, 2), default=1)
    p.add_argument("--fight", help="PS2G_FIGHT line; default: two rounds of 60 seconds")
    p.add_argument("--shot-frame", type=int, help="frame of the picture <out>/shot.png")
    p.add_argument("--mark", type=int, help="frame from which the threads' time is reported in player.log")
    p.add_argument("--timeout", type=int, default=420)
    a = p.parse_args()
    install, out = a.install.resolve(), a.out.resolve()
    exe = install / "bin/runtime/ps2play.exe"
    out.mkdir(parents=True, exist_ok=False)
    (out / "game").mkdir()
    for name in ("game.dll", "build_id.txt"):
        shutil.copyfile(install / "game" / name, out / "game" / name)
    fight = a.fight or ("0+1,2+3,4,2,60,0+1,1+0" if a.game == "tag1" else "0,2,4,2,60,0,1")
    # Both pads are there from the start; the winner's presses repeat for five minutes of game time.
    script = "t0 pad0 connect\nt0 pad1 connect\n"
    # A fighter who stands still guards high and middle attacks by himself: the winner walks up and kicks low.
    pad, forward = a.winner - 1, "DRIGHT" if a.winner == 1 else "DLEFT"
    script += "".join(f"f{n} pad{pad} press {forward} 10\nf{n + 12} pad{pad} press DDOWN+B 4\n"
                      for n in range(100, 18000, 26))
    (out / "fake.txt").write_text(script, encoding="ascii")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "T5_", "COREGS_"))}
    env.update(PS2G_FIGHT=fight, PS2G_ISO=str(a.iso.resolve()), PS2G_AUDIO_MUTE="1", PS2G_NO_DIALOGS="1",
               PS2G_WINDOW_BACKGROUND="1", PS2G_WINDOW_POS="-12000,-12000", PS2G_WINDOW_SIZE="640x480",
               PS2G_VSYNC="0", PS2G_PAD_FAKE=str(out / "fake.txt"), SDL_AUDIO_DRIVER="dummy",
               COREGS_HW_SHADER_CACHE=str(out / "shaders"))
    command = [exe, "--root", out, "--game", a.game]
    if a.shot_frame:
        command += ["--shot", out / "shot.png", "--shot-frame", str(a.shot_frame)]
    if a.mark:
        command += ["--mark", str(a.mark)]
    with (out / "player.log").open("wb") as log:
        try:
            code = subprocess.run(command, cwd=out, env=env, stdin=subprocess.DEVNULL, stdout=log,
                                  stderr=subprocess.STDOUT, timeout=a.timeout,
                                  creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW).returncode
        except subprocess.TimeoutExpired:
            raise SystemExit(f"The game did not end in {a.timeout} s, see {out / 'player.log'}")
    text = (out / "player.log").read_text(encoding="utf-8", errors="replace")
    phases = re.findall(r"^\[match\] (\w+) frame=(\d+) wins=(\d+),(\d+)", text, re.M)
    for name, frame, left, right in phases:
        print(f"{name:12} frame {frame:>6}  wins {left},{right}")
    if code:
        raise SystemExit(f"ps2play ended with {code}, see {out / 'player.log'}")
    if not phases or phases[-1][0] != "match_over":
        raise SystemExit("The match did not end")
    wins = [int(phases[-1][2]), int(phases[-1][3])]
    winner = 1 if wins[0] > wins[1] else 2 if wins[1] > wins[0] else 0
    print(f"winner {winner}, wanted {a.winner}, picture {'yes' if (out / 'shot.png').is_file() else 'no'}")
    if winner != a.winner:
        raise SystemExit("Wrong winner")
    if a.shot_frame and not (out / "shot.png").is_file():
        raise SystemExit("Missing picture")


if __name__ == "__main__":
    main()
