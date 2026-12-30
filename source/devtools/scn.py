# SPDX-License-Identifier: GPL-3.0-or-later
"""Press script from a short description: scn.py <in.scn> <out.txt>
Lines of <in.scn>:  '# text' (kept)  |  '<frame> <buttons> [hold]'  |  '+<frames after the last press> <buttons> [hold] [x<times>]'
                    |  'mash <first> <last> <step> <buttons> <buttons>...' (one after another, again and again)  |  'include <file>'
Player 2 lines start with 'p2' and go to <out>.p2.txt (t5run --press2-file)."""
import sys
from pathlib import Path
def read(path, out, out2, at):
    for raw in Path(path).read_text().splitlines():
        line = raw.strip()
        if not line: continue
        if line.startswith("#"): out.append(line); continue
        w = line.split(); to = out
        if w[0] == "p2": to = out2; w = w[1:]
        if w[0] == "include": at = read(Path(path).parent / w[1], out, out2, at); continue
        if w[0] == "mash":
            first, last, step = int(w[1]), int(w[2]), int(w[3]); keys = w[4:]
            for i, f in enumerate(range(first, last, step)): to.append(f"{f}:{keys[i % len(keys)]}")
            at = max(at, last); continue
        times = 1
        if w[-1][0] == "x" and w[-1][1:].isdigit(): times = int(w.pop()[1:])
        hold = f":{w[2]}" if len(w) > 2 else ""
        for _ in range(times):
            at = at + int(w[0][1:]) if w[0][0] == "+" else int(w[0])
            to.append(f"{at}:{w[1]}{hold}")
    return at
out, out2 = [], []; read(sys.argv[1], out, out2, 0)
Path(sys.argv[2]).write_text("\n".join(out) + "\n")
if out2: Path(sys.argv[2][:-4] + ".p2.txt").write_text("\n".join(out2) + "\n")
print(sys.argv[2], len(out), "lines", f"+ {len(out2)} for player 2" if out2 else "")
