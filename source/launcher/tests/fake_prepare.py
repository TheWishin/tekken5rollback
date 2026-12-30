# SPDX-License-Identifier: MIT
"""Stands in for `ps2play --prepare` in test_graphics.py: game/mode holds its exit code or "wait"."""
import os
from pathlib import Path
import sys
import time

assert sys.argv[-1] == "--prepare" and "PS2G_NET" not in os.environ and os.environ["PS2G_AUDIO_MUTE"] == "1"
keep = Path(sys.argv[sys.argv.index("--root") + 1]) / "game" / "graphics"
keep.mkdir(parents=True, exist_ok=True)
(keep / "compiling.bin").touch()
for line in ("5", "60", "drawing programs after 1 s"):
    print("[prepare]", line, flush=True)
mode = (keep.parent / "mode").read_text()
with open(keep.parent / "starts", "a") as f:
    f.write("x")
if mode == "wait":
    time.sleep(60)
sys.exit(int(mode))
