# SPDX-License-Identifier: GPL-3.0-or-later
"""Batch the variable number of translator outputs into fixed CMake inputs."""
from pathlib import Path
from subprocess import run
from shutil import rmtree
from uuid import uuid4
import sys

root, images, vu1, vu0, last = sys.argv[1:]
root = Path(root)
batches = [[] for _ in range(int(last) + 1)]
# Inherit the build directory ACL for the translator subprocesses.
work = root / uuid4().hex
work.mkdir()
try:
    run([images, work], check=True)
    run([vu1, work / "in1", work / "out"], check=True)
    if vu0 != "-":
        run([vu0, "--vu0", work / "in0", work / "out"], check=True)
    for i, path in enumerate(sorted((work / "out").glob("vu*.cpp"))):
        batches[i % len(batches)].append(path.read_text())
    for i, batch in enumerate(batches):
        path = root / f"batch{i}.cpp"
        text = "\n".join(batch)
        if not path.exists() or path.read_text() != text:
            path.write_text(text)
finally:
    rmtree(work)
