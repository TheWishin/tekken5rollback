# SPDX-License-Identifier: GPL-3.0-or-later
"""online_stage.py <t5ps2|tag1> <build folder> <new player folder> [--t5run]

A player folder for the online tests (tests/online/): what a release unpacks to, without the start stub, the
source copy and the notices. tools/player/package_release.py --dev stages the build tools and the runtime; this
adds the launcher and the lobby CLIENT exactly as the release tool copies them (never server, deploy, tests, tools).
The folder is for tests on this PC only: DEVELOPMENT_ONLY.txt stays in it.
"""
import argparse
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BLOCKED = {"server", "deploy", "admin", "tests", "tools", "stub", "__pycache__"}
KINDS = {".py", ".pyw", ".txt", ".json", ".ico", ".png"}


def front_end(game, dest):
    """The same file choice as package_release.stage_front_end."""
    count = 0
    for directory in ("launcher", "lobby/ps2lobby"):
        for src in (ROOT / directory).rglob("*"):
            rel = src.relative_to(ROOT)
            if BLOCKED & {part.lower() for part in rel.parts}:
                continue
            if src.is_file() and src.suffix in KINDS:
                (dest / rel).parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(src, dest / rel)
                count += 1
    shutil.copyfile(ROOT / "games" / game / "recomplauncher.json", dest / "recomplauncher.json")
    for rel in ("launcher/ps2_launcher.pyw", "launcher/ps2core.py", "lobby/ps2lobby/game.py",
                "lobby/ps2lobby/direct_driver.py", f"lobby/ps2lobby/data/{game}.json"):
        if not (dest / rel).is_file():
            raise SystemExit(f"missing player interface: {rel}")
    if (dest / "lobby/ps2lobby/server").exists():
        raise SystemExit("the private server code must never be in a player folder")
    return count


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", choices=("t5ps2", "tag1"))
    p.add_argument("build", type=Path)
    p.add_argument("stage", type=Path)
    p.add_argument("--t5run", action="store_true", help="also copy the headless program (tests only)")
    p.add_argument("--refresh", action="store_true", help="the folder exists: copy the programs, launcher and client again")
    a = p.parse_args()
    if a.refresh:
        if not (a.stage / "DEVELOPMENT_ONLY.txt").is_file():
            raise SystemExit("not a test player folder")
        for exe, where in (("ps2play.exe", "bin/runtime"), ("eerecomp.exe", "bin/tools"), ("vurecomp.exe", "bin/tools"),
                           ("t5disc.exe", "bin/tools")):
            shutil.copyfile(a.build / exe, a.stage / where / exe)
    else:
        r = subprocess.run([sys.executable, "-B", str(ROOT / "tools/player/package_release.py"), "--dev", "--game", a.game,
                            "--runtime", str(a.build / "ps2play.exe"), "--tools", str(a.build), "--stage", str(a.stage)])
        if r.returncode:
            return r.returncode
    if a.t5run:
        shutil.copyfile(a.build / "t5run.exe", a.stage / "bin/runtime/t5run.exe")
    n = front_end(a.game, a.stage)
    print(f"player folder {a.stage}: launcher and lobby client, {n} files")
    return 0


if __name__ == "__main__":
    sys.exit(main())
