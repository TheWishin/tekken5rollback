# SPDX-License-Identifier: GPL-3.0-or-later
"""One scripted offline run from power-on with pictures, sound and a short summary: offline_play.py <t5|tag> <name> <frames> [options]
  --scn "<line>;<line>;..."   the presses, in the language of scn.py ('boot' and 'card' stand for tests/scenarios_usa/<word>.scn)
  --play SPEC                 T5_PLAY (t5) or TAG_BOT (tag), see host/lab.cpp           --env NAME=VALUE   more of them, may repeat
  --card FILE                 memory card file (made when missing)                    --every N          a picture every N VBlanks (default 300)
  --from N                    pictures only from VBlank N on in the sheets            --sheet N          pictures per sheet (default 24)
  --bin FOLDER                t5run.exe and game.dll        --runs FOLDER             everything goes to <runs>/<name>/
Prints: the end of the run, halts and missing code, unmapped accesses by address, the bot's lines, loud and silent stretches of the sound."""
import array, collections, os, re, subprocess, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT.parent
GAMES = {"t5": ("D:/tekken-ps2/work/t5usa/private/image/SLUS_210.59.elf", "C:/T5DROnline/build/int115/ps2/discs/tekken5_usa.iso", "T5_PLAY", "bin-t5",
                "3A885C:4:scene,3A8868:4:step,3A83C0:4:mode"),
         "tag": ("D:/tekken-ps2/work/tag1usa/private/SLUS_200.01", "C:/T5DROnline/build/int115/ps2/discs/tag1_usa.iso", "TAG_BOT", "bin-tag",
                 "5F5C20:2:mode,5F5C22:2:sub,43B7F8:1:type")}


def sound(path):
    """Silent stretches of 2 s and more, the loudest second and how many samples hit the limit."""
    raw = path.read_bytes()[44:]
    a = array.array("h"); a.frombytes(raw[:len(raw) // 4 * 4])
    step, quiet, runs, top, full = 48000, 0, [], 0, 0          # half a second of both channels
    for i in range(0, len(a), step):
        part = a[i:i + step]; peak = max(max(part), -min(part)); top = max(top, peak); full += sum(1 for v in part[::7] if abs(v) >= 32767) if peak >= 32767 else 0
        if peak < 40: quiet += 1
        else:
            if quiet >= 4: runs.append((i // step - quiet, quiet))
            quiet = 0
    if quiet >= 4: runs.append((len(a) // step - quiet, quiet))
    return f"sound {len(a) / 96000:.0f} s, loudest {top}, at the limit {full * 7 / max(1, len(a)):.3%}, silent (from VBlank+length) " + (" ".join(f"{int(s * 30)}+{q * 30}" for s, q in runs[:14]) or "never 2 s")


def main():
    a = sys.argv[1:]
    if len(a) < 3 or a[0] not in GAMES: sys.exit(__doc__)
    boot, disc, play, binary, trace = GAMES[a[0]]; name, frames = a[1], a[2]
    opt = {"every": "300", "sheet": "24", "from": "0", "bin": str(WORK / binary), "runs": str(WORK / "runs"), "scn": "", "gs": "irongs"}; env = dict(os.environ)
    for k, v in zip(a[3::2], a[4::2]):
        if k == "--env": n, _, x = v.partition("="); env[n] = x
        else: opt[k.lstrip("-")] = v
    out = Path(opt["runs"]) / f"{a[0]}_{name}"; shots = out / "shots"; shots.mkdir(parents=True, exist_ok=True); (out / "vurec").mkdir(exist_ok=True)
    for old in [*shots.glob("*.ppm"), *out.glob("sheet*.png"), *(out / "vurec").glob("*")]: old.unlink()
    lines = [l.strip() for l in opt["scn"].split(";")]
    text = "\n".join("include " + (ROOT / f"tests/scenarios_usa/{l}.scn").as_posix() if l in ("boot", "card") else l for l in lines)
    (out / "keys.scn").write_text(text + "\n"); (out / "keys.p2.txt").unlink(missing_ok=True)
    subprocess.run([sys.executable, "-B", str(ROOT / "devtools/scn.py"), str(out / "keys.scn"), str(out / "keys.txt")], check=True, stdout=subprocess.DEVNULL)
    if "play" in opt: env[play] = opt["play"]
    env["T5_TRACE"] = ",".join(filter(None, [trace, env.get("T5_TRACE", "")])); env["PS2_VU_RECORD"] = str(out / "vurec"); env["PS2_DUMP_AUDIO"] = str(out / "sound.wav")
    cmd = [str(Path(opt["bin"]) / "t5run.exe"), boot, "--disc", disc, "--gs", opt["gs"], "--rtc", "1735689600", "--threads", opt.get("threads", "ee-vu-gs"), "--frames", frames,
           "--frames-dir", str(shots), "--frame-every", opt["every"], "--press-file", str(out / "keys.txt")]
    if (out / "keys.p2.txt").exists(): cmd += ["--press2-file", str(out / "keys.p2.txt")]
    if "card" in opt: cmd += ["--memcard", opt["card"]]
    if "load" in opt: cmd += ["--load-state", opt["load"]]
    if "save" in opt: cmd += ["--save-state", opt["save"]]
    t = time.time()
    with open(out / "log.txt", "wb") as log:
        p = subprocess.Popen(cmd, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env, creationflags=0x4000 | 0x08000000)
        limit = t + float(opt.get("limit", "1200")); code = None
        while code is None:
            try: code = p.wait(1)
            except subprocess.TimeoutExpired:
                if time.time() > limit or log.tell() > 64 << 20: p.kill(); p.wait(); code = "stopped (time or log limit)"
    lines, bad, path, last = [f"== {name}: exit {code}, {time.time() - t:.0f} s"], collections.Counter(), [], None
    for l in (out / "log.txt").open(errors="replace"):
        l = l.rstrip(); m = re.match(r"\[trace\] frame (\d+) (scene|mode|sub|type) \w+ -> (\w+)", l)
        if m: path.append(f"{m[1]}:{m[2][:2]}{m[3]}")
        elif l.startswith("[mem]"): bad[re.sub(r"\(pc.*", "", l)] += 1
        elif l.startswith(("[bot]", "[play]", "[modes]", "[vs]", "[match]", "[ee] stopped")) or re.search(r"missing code|halted|unhandled|not implemented|fault at|berror", l, re.I): lines.append(l[:200])
    show = int(opt.get("lines", "40"))
    if len(lines) > show: lines = lines[:show // 2] + [f"... {len(lines) - show} more"] + lines[-show // 2:]
    lines += [f"{n} x {k}" for k, n in bad.most_common(5)] + ["path " + " ".join(path)[-700:]]
    rec = sorted(p.name for p in (out / "vurec").glob("*")); lines.append(f"VU1 programs without translation: {len(rec)} {' '.join(rec)[:200]}")
    if (out / "sound.wav").exists(): lines.append(sound(out / "sound.wav")); (out / "sound.wav").unlink() if opt.get("keep") != "wav" else None
    pictures = [p for p in sorted(shots.glob("*.ppm")) if int(re.sub(r"\D", "", p.stem) or 0) >= int(opt["from"])]
    subprocess.run([sys.executable, "-B", str(ROOT / "devtools/offline_sheet.py"), str(out / "sheet"), opt["sheet"], *map(str, pictures)], check=False)
    for p in shots.glob("*.ppm"): p.unlink()
    (out / "summary.txt").write_text("\n".join(lines) + "\n", encoding="utf-8"); print("\n".join(lines), flush=True)
    return 0 if code == 0 else 1


if __name__ == "__main__": sys.exit(main())
