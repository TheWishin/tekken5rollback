# SPDX-License-Identifier: MIT
"""Offline build subprocess for test_lifecycle.py. Writes only in its temporary installation."""
import argparse
import os
from pathlib import Path
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--game", required=True)
    parser.add_argument("--iso", required=True, type=Path)
    parser.add_argument("--jobs", type=int)
    parser.add_argument("--force", action="store_true")
    args = parser.parse_args()
    if (Path.cwd() != Path(os.environ["TEST_INSTALL"]) or args.game != os.environ["PS2L_GAME"]
            or args.iso != Path.cwd() / "Disc ü.iso" or not args.iso.is_file()):
        raise ValueError("Unexpected build arguments or working directory")
    mode = os.environ["TEST_BUILD"]
    print("[1/2] verify - Checking image")
    print("PROGRESS 25 Image checked", flush=True)
    if mode == "wait":
        time.sleep(30)
        return 99
    if mode == "crash":
        os._exit(55)
    failures = {"compile": 1, "wrong_disc": 2, "no_space": 3, "cancelled": 4}
    if mode in failures:
        print("BUILD FAILED", mode)
        return failures[mode]
    print("[2/2] link - Linking")
    if mode == "ok":
        Path("game").mkdir(exist_ok=True)
        Path("game/game.dll").write_bytes(b"fixture")
        Path("game/build_id.txt").write_text("0123456789ABCDEF\n", encoding="ascii")
    print("PROGRESS 100 Done")
    print("BUILD OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
