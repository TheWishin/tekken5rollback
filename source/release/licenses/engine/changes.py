# SPDX-License-Identifier: GPL-3.0-or-later
"""Check or add notices to a release copy before building from it."""

import argparse
from datetime import date
import hashlib
import json
from pathlib import Path


HERE = Path(__file__).resolve().parent


def load(name):
    return json.loads((HERE / name).read_text(encoding="ascii"))


def add_notice(path, data, text):
    if path.suffix in {".cpp", ".hpp", ".h", ".inl", ".cs"}:
        comment = "// " + text
    elif path.suffix in {".py", ".txt"}:
        comment = "# " + text
    elif path.suffix in {".manifest", ".md"}:
        comment = "<!-- " + text + " -->"
    else:
        raise ValueError(f"Use a format-specific change notice for {path.name}")
    bom = b"\xef\xbb\xbf" if data.startswith(b"\xef\xbb\xbf") else b""
    lines = data[len(bom):].splitlines(keepends=True)
    newline = b"\r\n" if b"\r\n" in data else b"\n"
    pos = int(bool(lines and lines[0].startswith((b"#!", b"<?xml"))))
    lines.insert(pos, comment.encode("ascii") + newline)
    return bom + b"".join(lines)


def updates(root, when):
    originals = load("t5nr.json")
    patches = load("patched.json")
    seen = 0
    pending = {}
    for rel, entry in {**originals, **patches}.items():
        path = root / rel
        if not path.exists():
            continue  # The public source subset can omit unused files.
        if not path.resolve().is_relative_to(root) or path.stat().st_nlink > 1:
            raise ValueError(f"Expected an independent copy of {rel}")
        seen += 1
        data = path.read_bytes()
        expected = entry if rel in originals else entry["sha256"]
        prefix = b"Modified by the Rollback project on "
        if any(prefix in line for line in data.splitlines()[:3]):
            continue
        if hashlib.sha256(data.replace(b"\r\n", b"\n")).hexdigest() == expected:
            continue
        origin = "Tekken 5 Native Recomp v0.2.0"
        if rel in patches:
            origin += " patches " + entry["patches"] + " to ps2-web-recomp"
        notice = f"{prefix.decode()}{when.isoformat()}. Based on {origin} (Apache-2.0)."
        pending[rel] = add_notice(path, data, notice)
    if not seen:
        raise ValueError("No inherited source files in this directory")
    return seen, pending


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--staged-source", type=Path, required=True)
    parser.add_argument("--date", type=date.fromisoformat, default=date(2026, 12, 29))
    parser.add_argument("--apply", action="store_true", help="Mark changed files in the export")
    args = parser.parse_args()
    root = args.staged_source.resolve(strict=True)
    if args.apply and any((p / ".git").exists() for p in (root, *root.parents)):
        parser.error("Mark a separate source export outside version control")
    seen, pending = updates(root, args.date)
    for rel, data in pending.items():
        print(rel)
        if args.apply:
            (root / rel).write_bytes(data)
    print(f"Checked {seen} inherited files, {len(pending)} {'marked' if args.apply else 'unmarked'}")
    if pending and not args.apply:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
