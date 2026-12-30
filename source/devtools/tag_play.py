# SPDX-License-Identifier: GPL-3.0-or-later
"""One scripted Tekken Tag Tournament 1 run from the main menu, for coverage: tag_play.py <name> <frames> [options]

Boots, skips the opening with START at VBlank 400 (main menu from 430), walks the menu, lets host/lab.cpp's bot play
(TAG_BOT), writes pictures and a contact sheet, records VU1 programs the build lacks and prints what happened:
modes visited, fights, halts, missing code. Everything goes to <runs>/<name>/.
  --down N / --up N     menu steps before START (0 = Arcade)
  --bot SPEC            TAG_BOT value (sel1=..,sel2=..,ko=..,lose=..,fight=..,fight2=..,skip=..)
  --press SPEC          extra presses ("p2 <press>" for pad 2), may repeat
  --poke F:ADDR:VALUE   T5_POKE_AT entries, may repeat      --hold ADDR:VALUE  T5_HOLD entries
  --every N             picture every N VBlanks (default 150)   --state FILE  start from a saved state instead (menu presses from 640;
                        IronGS then lacks the textures loaded before the save)        --card FILE  memory card file
  --nostart 1           no START after the menu steps
  --trace SPEC          more T5_TRACE entries                --save F:FILE  save a state at VBlank F
  --pad2                plug pad 2 in without presses        --vs SPEC  PS2G_FIGHT value (direct VS start; no other presses)
  --threads MODE        1 or ee-vu-gs    --gs irongs|discard (TAG_MATCH coverage without drawing)
  --raw                 no START at 400 and no menu presses
"""
import os, re, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUNS = Path(os.environ.get("TAG_RUNS", "D:/tekken-ps2/runs/covtag"))
EXE = os.environ.get("TAG_EXE", "D:/tekken-ps2/build/covtag-tag1/t5run.exe")
BOOT = "D:/tekken-ps2/work/tag1usa/private/SLUS_200.01"
DISC = "D:/tekken-ps2/discs/tag1/tag1_usa.iso"
TRACE = "5F5C20:2:mode,5F5C22:2:sub,43B7F8:1:type,5F5CB6:2:stage"


def main():
    a = sys.argv[1:]
    if len(a) < 2:
        sys.exit(__doc__)
    name, frames = a[0], a[1]
    opt = {"down": 0, "up": 0, "every": 150}
    presses, pokes, holds, traces, flags = [], [], [], [], set()
    i = 2
    while i < len(a):
        k = a[i].lstrip("-")
        if k in ("pad2", "raw"):
            flags.add(k); i += 1; continue
        v = a[i + 1]; i += 2
        if k == "press": presses.append(v)
        elif k == "poke": pokes.append(v)
        elif k == "hold": holds.append(v)
        elif k == "trace": traces.append(v)
        else: opt[k] = v
    out = RUNS / name
    (out / "shots").mkdir(parents=True, exist_ok=True)
    (out / "vurec").mkdir(exist_ok=True)
    for old in (out / "shots").glob("*.ppm"):
        old.unlink()
    boot = "state" not in opt
    lines = ["400:start"] if boot else []
    if "vs" in opt or "raw" in flags:
        lines, opt["nostart"], opt["down"], opt["up"] = [], 1, 0, 0
    f = 450 if boot else 640
    for _ in range(int(opt["down"])):
        lines.append(f"{f}:down"); f += 16
    for _ in range(int(opt["up"])):
        lines.append(f"{f}:up"); f += 16
    if "nostart" not in opt:
        lines.append(f"{f + 14}:start")
    lines += presses
    (out / "presses.txt").write_text("\n".join(lines) + "\n")
    env = dict(os.environ, T5_TRACE=",".join([TRACE] + traces), PS2_VU_RECORD=str(out / "vurec"))
    if "bot" in opt: env["TAG_BOT"] = opt["bot"]
    if "vs" in opt: env["PS2G_FIGHT"] = opt["vs"]
    if pokes: env["T5_POKE_AT"] = ",".join(pokes)
    if holds: env["T5_HOLD"] = ",".join(holds)
    if "pad2" in flags: env["T5_PAD2"] = "1"
    cmd = [EXE, BOOT, "--disc", DISC, "--gs", opt.get("gs", "irongs"), "--rtc", "1735689600", "--press-file", str(out / "presses.txt"),
           "--frames-dir", str(out / "shots"), "--frame-every", str(opt["every"]), "--frames", frames]
    if "threads" in opt: cmd += ["--threads", opt["threads"]]
    if not boot: cmd += ["--load-state", opt["state"]]
    if "card" in opt: cmd += ["--memcard", opt["card"]]
    if "save" in opt: cmd += ["--save-state", opt["save"]]
    own = out / "t5run.exe"  # a copy, so the build folder can be rebuilt while runs go on
    __import__("shutil").copyfile(EXE, own)
    cmd[0] = str(own)
    with open(out / "log.txt", "wb") as log:
        p = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env, creationflags=0x4000 | 0x08000000)
        deadline = time.monotonic() + float(os.environ.get("RUN_TIMEOUT", "510"))
        while True:
            try:
                code = p.wait(timeout=0.5)
                break
            except subprocess.TimeoutExpired:
                # A bad guest load can flood stderr with unmapped accesses.
                if log.tell() > 16 * 1024 * 1024 or time.monotonic() >= deadline:
                    p.kill()
                    p.wait()
                    code = "stopped after the log or time limit"
                    break
    own.unlink(missing_ok=True)
    summary = [f"{name}: exit {code}"]
    mode = sub = typ = "?"; path = []
    for l in (out / "log.txt").open(errors="replace"):
        l = l.rstrip()
        m = re.match(r"\[trace\] frame (\d+) (\w+) \w+ -> (\w+)", l)
        if m:
            fr, what, v = m.groups()
            if what == "mode": mode = v; path.append(f"{fr}:m{v}")
            elif what == "sub" and mode in ("4",): path.append(f"{fr}:s{v}")
            elif what == "type": path.append(f"{fr}:type{v}")
            elif what == "stage": path.append(f"{fr}:stage{v}")
        elif l.startswith(("[bot]", "[vs]", "[match]")) or re.search(r"missing code|halt|unhandled|unknown|not implemented|fault|\[t5\] \d+ frames", l, re.I):
            summary.append(l[:230])
    summary.append("path " + " ".join(path))
    rec = sorted(p.name for p in (out / "vurec").glob("*.bin"))
    summary.append(f"new VU1 images {len(rec)}: {' '.join(rec)}")
    if list((out / "shots").glob("*.ppm")):
        subprocess.run([sys.executable, "-B", str(ROOT / "devtools/ppm2png.py"), str(out / "shots"), str(out / "sheet.png"), opt.get("cols", "6"), opt.get("div", "2")], stdout=subprocess.DEVNULL)
    (out / "summary.txt").write_text("\n".join(summary) + "\n")
    print("\n".join(summary))
    return 1 if code else 0


if __name__ == "__main__":
    sys.exit(main())
