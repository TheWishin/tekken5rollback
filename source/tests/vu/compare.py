# SPDX-License-Identifier: GPL-3.0-or-later
"""Run two ISA builds and compare the complete result streams byte by byte."""
from pathlib import Path
import subprocess
import sys
import tempfile
from uuid import uuid4


def main(sse41, avx2):
    work = Path(tempfile.gettempdir()) / uuid4().hex
    work.mkdir()
    paths = [work / f"{isa}.bin" for isa in ("sse41", "avx2")]
    try:
        failed = False
        for exe, path in zip((sse41, avx2), paths):
            print(path.stem, flush=True)
            result = subprocess.run([exe, path], stdout=subprocess.PIPE, text=True)
            print(result.stdout, end="", flush=True)
            if f"ISA={path.stem}" not in result.stdout.splitlines():
                raise SystemExit(f"expected a {path.stem} executable")
            failed |= result.returncode != 0
        if not all(p.is_file() for p in paths):
            raise SystemExit("missing result stream")
        count = 0
        with paths[0].open("rb") as a, paths[1].open("rb") as b:
            while True:
                x, y = a.read(1 << 20), b.read(1 << 20)
                if x != y:
                    i = next((i for i, (s, t) in enumerate(zip(x, y)) if s != t), min(len(x), len(y)))
                    raise SystemExit(f"ISA mismatch at byte {count + i}")
                if not x:
                    break
                count += len(x)
        if not count or failed:
            raise SystemExit("one or both test runs failed")
        print(f"ISA comparison passed, {count} identical bytes")
    finally:
        for path in paths:
            path.unlink(missing_ok=True)
        work.rmdir()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: compare.py <SSE4.1 vutests> <AVX2 vutests>")
    main(*sys.argv[1:])
