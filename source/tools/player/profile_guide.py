# SPDX-License-Identifier: GPL-3.0-or-later
"""The execution profile game.dll is compiled with (games/<game>/profile.proftext): how often each part of the
translated code ran in the training fights (tools/pgo/train.py). It only guides the compiler (what to inline, where
to put a block); the results of the code are the same with, without and with a wrong profile.

The file is LLVM's text form and may hold function names (addresses), structure hashes and counts, nothing else;
parse() refuses anything more. The compiler reads the binary form only, indexed() writes that: no extra program in
the release."""
import hashlib
from pathlib import Path
import re
import struct
import sys

MAX_BYTES = 8 << 20
NAME = re.compile(
    r"\?[A-Za-z0-9_@?$<>]{1,400}"                             # C++ function
    r"|[a-z][a-z0-9_]{0,20}(?:_[0-9A-F]{4,16}){0,2}\.cpp"
    r"[:;][A-Za-z0-9_@?$<>]{1,400}"                           # static helper: <file>;<name>
    r"|[A-Za-z_][A-Za-z0-9_]{0,60}")                        # extern "C"
INT = re.compile(r"0|[1-9][0-9]{0,19}")
CUTOFFS = (10000, 100000, 200000, 300000, 400000, 500000, 600000, 700000, 800000, 900000, 950000, 990000, 999000,
           999900, 999990, 999999)


def parse(data):
    """[(name, hash, [counts])]; ValueError when the file holds anything but that."""
    if len(data) > MAX_BYTES:
        raise ValueError("the profile is too large")
    lines = data.decode("ascii").replace("\r\n", "\n").split("\n")
    out, seen, i = [], set(), 1 if lines[:1] == [":fe"] else 0
    while i < len(lines):
        if not lines[i]:
            i += 1
            continue
        head = lines[i:i + 6]
        if len(head) < 6 or not NAME.fullmatch(head[0]) or head[1] != "# Func Hash:" \
                or head[3] != "# Num Counters:" or head[5] != "# Counter Values:" \
                or not INT.fullmatch(head[2]) or not INT.fullmatch(head[4]):
            raise ValueError(f"line {i + 1}: not a function with its hash and counts")
        n = int(head[4])
        counts, after = lines[i + 6:i + 6 + n], lines[i + 6 + n:i + 7 + n]
        if not 0 < n <= 65536 or len(counts) != n or not all(map(INT.fullmatch, counts)) or after not in ([""], []):
            raise ValueError(f"line {i + 6}: not {n} plain counts")
        if (head[0], head[2]) in seen:
            raise ValueError(f"line {i + 1}: function listed twice")
        seen.add((head[0], head[2]))
        out.append((head[0], int(head[2]), [int(c) for c in counts]))
        i += 7 + n
    if not out:
        raise ValueError("the profile is empty")
    return out


def _summary(records):
    counts, inner = {}, 0
    for _, _, values in records:
        for v in values:
            counts[v] = counts.get(v, 0) + 1
        inner = max([inner, *values[1:]])
    total = sum(v * n for v, n in counts.items())
    fields = (len(records), sum(counts.values()), max(r[2][0] for r in records), max(counts), inner, total)
    order, entries, at, passed, blocks, value = sorted(counts, reverse=True), [], 0, 0, 0, 0
    for cut in CUTOFFS:
        want = total * cut // 1000000
        while passed < want and at < len(order):
            value = order[at]
            passed += value * counts[value]
            blocks += counts[value]
            at += 1
        entries.append((cut, value, blocks))
    return struct.pack("<8Q", len(fields), len(entries), *fields) + b"".join(struct.pack("<3Q", *e) for e in entries)


def indexed(records):
    """LLVM's indexed profile, version 13 (the first with today's structure hashes): the header, the summary and one
    hash table keyed by function name."""
    names = {}
    for name, digest, counts in records:
        names.setdefault(name, []).append(struct.pack(f"<QQ{len(counts)}QQII", digest, len(counts), *counts, 0, 8, 0))
    size = 1
    while size * 3 < len(names) * 4:
        size *= 2
    buckets = [[] for _ in range(size)]
    for name in sorted(names):
        key, body = name.encode("ascii"), b"".join(names[name])
        h = int.from_bytes(hashlib.md5(key, usedforsecurity=False).digest()[:8], "little")
        buckets[h & (size - 1)].append(struct.pack("<QQQ", h, len(key), len(body)) + key + body)
    out, offsets = bytearray(72) + _summary(records), []
    for items in buckets:
        offsets.append(len(out) if items else 0)
        if items:
            out += struct.pack("<H", len(items)) + b"".join(items)
    out += bytes(-len(out) % 8)
    table = len(out)
    out += struct.pack(f"<QQ{size}Q", size, len(names), *offsets)
    out[:72] = struct.pack("<9Q", 0x8169666F72706CFF, 13, 0, 0, table, 0, len(out), 0, len(out) + 8)
    out += bytes(16)  # no binary ids, no virtual tables
    return bytes(out)


if __name__ == "__main__":
    try:
        found = parse(Path(sys.argv[1]).read_bytes())
    except ValueError as exc:
        sys.exit(str(exc))
    print(f"ok: {len(found)} functions, only names, hashes and counts")
