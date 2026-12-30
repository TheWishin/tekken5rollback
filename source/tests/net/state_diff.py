# SPDX-License-Identifier: GPL-3.0-or-later
"""state_diff.py <host/state.bin.N> <join/state.bin.N>: which bytes of two states differ (PS2G_NET_STATE_DUMP), by section; then
the memory (<file>.ram, kept for the last compared frames), by offset.
state_diff.py <host/state.bin> <join/state.bin>, without a frame: the frames whose states differ, and in which parts."""
import bisect
import sys
from pathlib import Path


def runs(x, y):
    """[first, last] of every differing stretch; stretches at most 4 bytes apart count as one."""
    out = []
    for page in range(0, min(len(x), len(y)), 4096):
        if x[page:page + 4096] == y[page:page + 4096]:
            continue
        for n in range(page, min(page + 4096, len(x), len(y))):
            if x[n] != y[n]:
                if out and n <= out[-1][1] + 4:
                    out[-1][1] = n
                else:
                    out.append([n, n])
    return out


def show(found, x, y, name):
    for lo, hi in found[:40]:
        print(f"{name(lo)} ({hi - lo + 1} bytes): {x[lo:hi + 1][:16].hex()} / {y[lo:hi + 1][:16].hex()}")
    if len(found) > 40:
        print(f"... {len(found) - 40} more")


def frames(a, b):
    both = [sorted(int(p.name[len(Path(x).name) + 1:-4]) for p in Path(x).parent.glob(Path(x).name + ".*.txt")) for x in (a, b)]
    bad = 0
    for n in sorted(set(both[0]) & set(both[1])):
        x, y = Path(f"{a}.{n}").read_bytes(), Path(f"{b}.{n}").read_bytes()
        p, q = Path(f"{a}.{n}.pages").read_bytes(), Path(f"{b}.{n}.pages").read_bytes()
        pages = [i // 8 for i in range(0, min(len(p), len(q)), 8) if p[i:i + 8] != q[i:i + 8]] if p != q else []
        if x == y and not pages:
            continue
        bad += 1
        rows = [(int(l.split()[0]), l.split()[1]) for l in Path(f"{a}.{n}.txt").read_text().splitlines()]
        ends = [r[0] for r in rows[1:]] + [len(x)]
        names = [name for (at, name), end in zip(rows, ends) if x[at:end] != y[at:end]]
        if bad <= 40:
            print(f"frame {n}: {' '.join(names)} pages {' '.join(f'{i << 12:#x}' for i in pages[:12])}{' ...' if len(pages) > 12 else ''}")
    print(f"{len(set(both[0]) & set(both[1]))} frames, {bad} differ (the last few of a match that ended early were predicted)")
    return int(bool(bad))


def main(a, b):
    if not Path(a).is_file():
        return frames(a, b)
    x, y = Path(a).read_bytes(), Path(b).read_bytes()
    rows = [(int(l.split()[0]), l.split()[1]) for l in Path(a + ".txt").read_text().splitlines()]
    print(f"{len(x)} and {len(y)} bytes")

    def section(at):
        start, name = rows[bisect.bisect_right([r[0] for r in rows], at) - 1]
        return f"{name}+{at - start}"

    state = runs(x, y)
    show(state, x, y, section)
    memory = []
    if Path(a + ".ram").is_file() and Path(b + ".ram").is_file():
        m, n = Path(a + ".ram").read_bytes(), Path(b + ".ram").read_bytes()
        memory = runs(m, n)
        print(f"memory: {len(m) >> 20} MB, {len({lo >> 12 for lo, _ in memory})} pages differ")
        show(memory, m, n, lambda at: f"{at:#010x}")
    return int(len(x) != len(y) or bool(state) or bool(memory))


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:3]))
