# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare two full scripted audits from devtools/run.py, with aud/ under each run."""
import argparse
from pathlib import Path
import re


def read_frames(root, expected):
    audit = root / "aud"
    lines = (audit / "frames.txt").read_text("ascii").splitlines()
    if len(lines) != expected + 1:
        raise ValueError(f"{root}: expected {expected} frames, found {len(lines) - 1}")
    names = lines[0].split()
    if names[:2] != ["frame", "cycles"] or len(names) < 12:
        raise ValueError(f"{root}: incomplete audit header")
    rows = []
    for number, line in enumerate(lines[1:], 1):
        fields = line.split()
        if len(fields) != len(names) or fields[0] != str(number):
            raise ValueError(f"{root}: invalid audit row for frame {number}")
        rows.append(fields)
    end = (audit / "audit.txt").read_text("ascii").splitlines()[-1]
    if not end.startswith(f"end: frame limit reached, frame {expected},"):
        raise ValueError(f"{root}: {end}")
    return names, rows


def ee_time(root):
    log = (root / "log.txt").read_text(encoding="utf-8", errors="replace")
    times = re.findall(r"\[perf\] thread EE: CPU ([\d.]+) ms/frame", log)
    spans = re.findall(r"\[perf\] frames (\d+\.\.\d+):", log)
    if not times or not spans:
        raise ValueError(f"{root}: missing performance data")
    return spans[-1], float(times[-1])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("static", type=Path)
    parser.add_argument("dll", type=Path)
    parser.add_argument("--frames", type=int, required=True)
    args = parser.parse_args()
    names, baseline = read_frames(args.static, args.frames)
    other, candidate = read_frames(args.dll, args.frames)
    if names != other:
        raise ValueError("Different audit columns")
    for number, (left, right) in enumerate(zip(baseline, candidate), 1):
        if left != right:
            columns = [key for key, a, b in zip(names, left, right) if a != b]
            raise ValueError(f"Frame {number} differs in {', '.join(columns)}")
    print(f"{args.frames} frames equal across {len(names)} columns")
    span, before = ee_time(args.static)
    other, after = ee_time(args.dll)
    if span != other:
        raise ValueError("Different performance windows")
    print(f"EE CPU {span}: static {before:.3f}, DLL {after:.3f} ms/frame (includes audit)")


if __name__ == "__main__":
    main()
