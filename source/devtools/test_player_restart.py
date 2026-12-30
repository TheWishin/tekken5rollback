# SPDX-License-Identifier: GPL-3.0-or-later
"""Interrupt progressively later builds, then finish in the same install.

Run through slot.py build. Give a clean release zip or staging folder,
a new output folder, --game and --iso. Only the output copy is modified
unless --in-place explicitly selects a disposable development install.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import time
import zipfile


def check(ok, detail):
    if not ok:
        raise RuntimeError(detail)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("package", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--game", choices=("tag1", "t5ps2"), required=True)
    parser.add_argument("--iso", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=6)
    parser.add_argument("--in-place", action="store_true",
                        help="Use a clean, disposable, pre-extracted development stage directly")
    parser.add_argument("--start-at", choices=("hash", "extract", "translate", "compile", "link", "recover"),
                        help="Continue a timed-out in-place run from this interruption in a new trace folder")
    parser.add_argument("--reference", type=Path, help="compare with an independent game.dll")
    args = parser.parse_args()
    check(os.environ.get("PS2G_SLOT") == "1", "Run through slot.py build.")
    check(not args.start_at or args.in_place, "--start-at requires --in-place")
    out = args.output.resolve()
    check(not out.is_relative_to(args.package.resolve()), "Output must be outside the package")
    out.mkdir(parents=True, exist_ok=False)
    root = out / "Player test – 東京"
    if args.in_place:
        root = args.package.resolve()
        check((root / "DEVELOPMENT_ONLY.txt").is_file(), "Expected a development staging folder")
        for sub in ("logs", "game"):
            folder = root / sub
            check(folder.is_dir() and folder.resolve() == folder, f"Expected a real {sub} directory")
            check(args.start_at or not any(folder.iterdir()),
                  f"An in-place test requires an empty {sub} directory")
        if args.start_at:
            previous = json.loads((root / "logs/build_game_state.json").read_bytes())
            check(previous.get("game") == args.game and not previous.get("complete"),
                  "Continuation needs an incomplete build of this game")
    elif args.package.is_dir():
        shutil.copytree(args.package, root)
    else:
        with zipfile.ZipFile(args.package) as package:
            package.extractall(root)
    check(not (root / "game/game.dll").exists(), "Start with a clean release")
    python = root / "python/python.exe"
    builder = root / "tools/player/build_game.py"
    check(python.is_file() and builder.is_file(), "Missing portable Python or builder")
    args_build = ["--game", args.game, "--iso", str(args.iso.resolve()), "--jobs", str(args.jobs)]
    env = {k: os.environ[k] for k in ("SystemRoot", "WINDIR", "COMSPEC", "TEMP", "TMP",
                                     "NUMBER_OF_PROCESSORS", "PROCESSOR_ARCHITECTURE")
           if k in os.environ}
    win = Path(os.environ["SystemRoot"])
    env["PATH"] = os.pathsep.join(map(str, [win / "System32", win]))
    logs = root / "logs"
    logs.mkdir(exist_ok=True)
    progress = re.compile(rb"^PROGRESS (\d+)\b")

    def run(name, expect=0, interrupt=None, cancel=False, inject=None):
        command = [python, "-I", "-B"]
        if inject:
            command.extend(["-c", inject + "\nimport runpy,sys\nsys.argv.pop(0)\n"
                            "runpy.run_path(sys.argv[0], run_name='__main__')"])
        command.extend([builder, *args_build])
        start = time.monotonic()
        trace = out / (name + ".log")
        killed = False
        last = b""
        with trace.open("wb") as output, subprocess.Popen(
                command, cwd=root, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT, creationflags=subprocess.CREATE_NO_WINDOW |
                subprocess.BELOW_NORMAL_PRIORITY_CLASS) as child:
            try:
                for line in child.stdout:
                    output.write(line)
                    output.flush()
                    last = line.strip()
                    match = progress.match(line)
                    if not match:
                        continue
                    number = int(match[1])
                    if cancel and number >= 1:
                        run("contender", expect=1)
                        (logs / "build_game.cancel").touch()
                        cancel = False
                    if interrupt is not None and number >= interrupt:
                        check(number < 100, f"Missed interruption {name}")
                        child.kill()  # abrupt parent death, no cooperative cleanup
                        killed = True
                        break
                child.wait(timeout=5)
            finally:
                if child.poll() is None:
                    child.kill()
                    child.wait()
        print(f"{name}: exit {child.returncode}, {time.monotonic() - start:.2f}s, "
              f"{last.decode('ascii', 'replace')[:90]}", flush=True)
        if interrupt is not None:
            check(killed and child.returncode != 0, f"Missed interruption, see {trace}")
        else:
            check(child.returncode == expect, f"Expected exit {expect}, see {trace}")
            check(last == b"BUILD OK" if not expect else re.fullmatch(rb"BUILD FAILED \S+", last),
                  f"Missing final status, see {trace}")
            if name == "contender":
                check(last == b"BUILD FAILED busy", f"Lock not respected, see {trace}")

    if not args.start_at:
        # Faults affect the disposable copy only. No ACL changes or filling a drive.
        log = logs / "build_game.log"
        log.write_bytes(b"old partial log")
        log.chmod(stat.S_IREAD)
        try:
            run("read-only-log", expect=1)
        finally:
            log.chmod(stat.S_IREAD | stat.S_IWRITE)
        run("no-space", expect=3, inject="import shutil\n"
            "shutil.disk_usage = lambda path: shutil._ntuple_diskusage(1000, 1000, 0)")
        (logs / "build_game_state.json").write_bytes(b'{"interrupted":')
        run("cancel", expect=4, cancel=True)
    points = {"hash": 2, "extract": 15, "translate": 20, "compile": 45, "link": 95}
    names = [*points, "recover"]
    for name in names[names.index(args.start_at or "hash"):-1]:
        run("kill-" + name, interrupt=points[name])
    run("recovered")
    build_id = (root / "game/build_id.txt").read_text(encoding="ascii").strip()
    check(re.fullmatch("[0-9a-fA-F]{16}", build_id), "Malformed build ID")
    json.loads((logs / "build_game_state.json").read_bytes())
    dll = (root / "game/game.dll").read_bytes()
    check(dll.startswith(b"MZ"), "Missing PE header")
    if args.reference:
        check(dll == args.reference.read_bytes(), "Recovered DLL differs from reference")
    print(f"Recovered {len(dll)} bytes, SHA-256 {hashlib.sha256(dll).hexdigest()}")


if __name__ == "__main__":
    main()
