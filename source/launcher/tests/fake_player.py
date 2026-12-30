# SPDX-License-Identifier: MIT
"""Windowless, silent stand-in for the player program in test_lifecycle.py."""
import argparse
import os
from pathlib import Path
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True, type=Path)
    parser.add_argument("--game", required=True)
    args = parser.parse_args()
    root = Path(os.environ["TEST_INSTALL"])
    if args.root != root or Path.cwd() != root or args.game != os.environ["PS2L_GAME"]:
        raise ValueError("Unexpected player arguments or working directory")
    expected = {"AUDIO_MUTE": "1", "WINDOW_BACKGROUND": "1", "INTERNAL_RES": "1440p",
                "CONTROLS": str(root / "save/controls.ini"), "ISO": str(root / "Disc ü.iso")}
    for key, value in expected.items():
        if os.environ.get("PS2G_" + key) != value:
            raise ValueError("Missing or incorrect " + key)
    if any(key in os.environ for key in ("PS2G_NET", "PS2G_NET_KEY", "PS2G_FIGHT", "PS2G_CTL_DIR")):
        raise ValueError("Unexpected online or scripted settings")
    mode = os.environ["TEST_PLAYER"]
    print("fixture player", args.game, mode, flush=True)
    if mode == "wait":
        time.sleep(30)
        return 99
    if mode == "crash":
        os._exit(55)
    return int(mode)


if __name__ == "__main__":
    raise SystemExit(main())
