# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise an actual release in a fresh directory. Run under the build slot."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import zipfile


def size(root):
    return sum(p.stat().st_size for p in root.rglob("*") if p.is_file())


def exercise(archive, root, game, iso, jobs, resume):
    with zipfile.ZipFile(archive) as z:
        initial = sum(i.file_size for i in z.infolist())
        if resume:
            # Only resume a previous test install. Never run a locally modified builder.
            for name in z.namelist():
                if name.startswith("tools/player/") and name.endswith(".py"):
                    if (root / name).read_bytes() != z.read(name):
                        raise ValueError(f"Changed test input: {name}")
        else:
            root.mkdir(parents=True)  # never reuse output in a clean-install test
            z.extractall(root)
    if not (root / "python/python.exe").is_file():
        root, = root.iterdir()
    if not resume and (root / "game/game.dll").exists():
        raise ValueError("Archive contained a game DLL")
    windows = Path(os.environ["SystemRoot"])
    env = {k: os.environ[k] for k in ("SystemRoot", "WINDIR", "ComSpec", "PATHEXT", "NUMBER_OF_PROCESSORS")
           if k in os.environ}
    tmp = root / "temp"
    tmp.mkdir(exist_ok=True)
    env.update(PATH=os.pathsep.join(map(str, (windows / "System32", windows))),
               TEMP=str(tmp), TMP=str(tmp), USERPROFILE=str(tmp), APPDATA=str(tmp),
               LOCALAPPDATA=str(tmp))
    argv = [root / "python/python.exe", "-I", "tools/player/build_game.py", "--game", game,
            "--iso", iso, "--jobs", str(jobs)]
    start = time.monotonic()
    result = subprocess.run(argv, cwd=root, env=env, creationflags=subprocess.CREATE_NO_WINDOW)
    elapsed = time.monotonic() - start
    if result.returncode:
        sys.exit(result.returncode)
    state = json.loads((root / "logs/build_game_state.json").read_text("utf-8"))
    dll_hash = hashlib.sha256((root / "game/game.dll").read_bytes()).hexdigest()
    build_id = (root / "game/build_id.txt").read_text("ascii").strip()
    assert state["complete"] and state["dll_sha256"] == dll_hash and state["build_id"] == build_id
    print(json.dumps(dict(root=str(root), resume=resume, archive=archive.stat().st_size, installed=initial,
                          built=size(root), elapsed=round(elapsed, 2), peak_job_mib=state["peak_job_mib"],
                          dll_sha256=dll_hash, build_id=build_id)), flush=True)
    return dll_hash, build_id


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("zip", type=Path)
    ap.add_argument("dest", type=Path)
    ap.add_argument("--game", choices=("tag1", "t5ps2"), required=True)
    ap.add_argument("--iso", type=Path, required=True)
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--repeat", action="store_true")
    ap.add_argument("--resume", action="store_true", help="Continue an interrupted build in an extracted install")
    a = ap.parse_args()
    hashes = []
    for suffix in ((" A", " B \u00e4\u65e5") if a.repeat else (" A",)):
        hashes.append(exercise(a.zip.resolve(), a.dest.resolve() / (a.game + suffix),
                               a.game, a.iso.resolve(), a.jobs, a.resume))
    if len(set(hashes)) != 1:
        sys.exit("Builds differ")


if __name__ == "__main__":
    main()
