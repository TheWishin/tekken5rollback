# SPDX-License-Identifier: GPL-3.0-or-later
"""Speed of a direct fight in the window program ps2play: one run, one line of numbers.

speed_bench.py <game> <install> <iso> <out> [--exe FILE] [--dll FILE] [--lps N] [--res native|1080p|...]
               [--mark N] [--frames N] [--label TEXT] [--env NAME=VALUE ...]

<install>: a staged player folder with bin/runtime/ps2play.exe and game/game.dll (docs/BETA_TREE.md). --exe and --dll
take another program or another translation (copied to <out>/game) for old/new comparisons. The fight starts by PS2G_FIGHT,
player 1 attacks by a scripted pad, the window is muted, in the background and off the screen, the picture is not
synchronised to the display. --lps N keeps the process on the first N logical processors.
Reported from frame --mark to --frames: pictures a second, the time between VBlanks (median, p99), the processor
time of the EE, VU1 and GS threads per frame (mean; median and p99 as well when the program writes PS2G_FRAME_LOG),
and the time from process start to the first fight frame. The last line is JSON; <out>/bench.json holds the same.
Run it under a game slot, one at a time."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import time

FIGHT = {"tag1": ("0+1,2+3,4,2,60,0+1,1+0", 900, 3300), "t5ps2": ("0,2,4,2,60,0,1", 2200, 4400)}


def load():
    """share of all processors busy over half a second, seen from outside our own run"""
    k = ctypes.windll.kernel32
    def times():
        a, b, c = (ctypes.c_uint64() for _ in range(3))
        k.GetSystemTimes(ctypes.byref(a), ctypes.byref(b), ctypes.byref(c))
        return a.value, b.value + c.value
    i0, t0 = times(); time.sleep(0.5); i1, t1 = times()
    return 1.0 - (i1 - i0) / max(1, t1 - t0)


def quantile(v, q):
    v = sorted(v)
    return v[min(len(v) - 1, int(q * (len(v) - 1) + 0.5))] if v else 0.0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("game", choices=tuple(FIGHT))
    for name in ("install", "iso", "out"):
        p.add_argument(name, type=Path)
    p.add_argument("--exe", type=Path)
    p.add_argument("--dll", type=Path)
    p.add_argument("--lps", type=int, default=0)
    p.add_argument("--first-lp", type=int, default=0)
    p.add_argument("--res", default="native")
    p.add_argument("--mark", type=int)
    p.add_argument("--frames", type=int)
    p.add_argument("--label", default="")
    p.add_argument("--env", action="append", default=[])
    p.add_argument("--timeout", type=int, default=300)
    p.add_argument("--priority", choices=("below", "normal"), default="below")
    a = p.parse_args()
    fight, mark, frames = FIGHT[a.game]
    mark, frames = a.mark or mark, a.frames or frames
    install, out = a.install.resolve(), a.out.resolve()
    exe = (a.exe or install / "bin/runtime/ps2play.exe").resolve()
    out.mkdir(parents=True, exist_ok=False)
    (out / "game").mkdir()
    shutil.copyfile(install / "game/build_id.txt", out / "game/build_id.txt")
    shutil.copyfile(a.dll.resolve() if a.dll else install / "game/game.dll", out / "game/game.dll")
    script = "t0 pad0 connect\nt0 pad1 connect\n"
    script += "".join(f"f{n} pad0 press DRIGHT 10\nf{n + 12} pad0 press DDOWN+B 4\n" for n in range(100, 18000, 26))
    (out / "fake.txt").write_text(script, encoding="ascii")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "T5_", "COREGS_", "PS2_"))}
    env.update(PS2G_FIGHT=fight, PS2G_ISO=str(a.iso.resolve()), PS2G_AUDIO_MUTE="1", PS2G_NO_DIALOGS="1",
               PS2G_WINDOW_BACKGROUND="1", PS2G_WINDOW_POS="-12000,-12000", PS2G_WINDOW_SIZE="640x480",
               PS2G_VSYNC="0", PS2G_PAD_FAKE=str(out / "fake.txt"), SDL_AUDIO_DRIVER="dummy",
               PS2G_INTERNAL_RES=a.res, PS2G_FRAME_LOG=str(out / "frames.csv"),
               COREGS_HW_SHADER_CACHE=str(out.parent / f"shaders-{a.game}"))
    for item in a.env:
        name, _, value = item.partition("=")
        env[name] = value
    command = [str(exe), "--root", str(out), "--game", a.game, "--mark", str(mark), "--frames", str(frames)]
    before = load()
    began = time.perf_counter()
    with (out / "player.log").open("wb") as log:
        proc = subprocess.Popen(command, cwd=out, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                creationflags=subprocess.CREATE_NO_WINDOW | (subprocess.NORMAL_PRIORITY_CLASS if a.priority == "normal"
                                                                             else subprocess.BELOW_NORMAL_PRIORITY_CLASS))
        if a.lps:
            mask = ((1 << a.lps) - 1) << a.first_lp
            if not ctypes.windll.kernel32.SetProcessAffinityMask(ctypes.c_void_p(int(proc._handle)), ctypes.c_size_t(mask)):
                proc.kill()
                raise SystemExit("The processors could not be chosen")
        # The time to the fight is read from the log while the game runs.
        to_fight, steps = None, {}
        marks = {"window": b"[video] display", "renderer": b"[core2] ready", "game.dll": b"[boot] ", "boot": b"[match] boot ",
                 "menus": b"[match] menus ", "loading": b"[match] loading ", "fight": b"[match] fight "}
        try:
            while proc.poll() is None:
                if to_fight is None:
                    seen = (out / "player.log").read_bytes()
                    for name, text in marks.items():
                        if name not in steps and text in seen:
                            steps[name] = round(time.perf_counter() - began, 2)
                    to_fight = steps.get("fight")
                if time.perf_counter() - began > a.timeout:
                    proc.kill()
                    raise SystemExit(f"The game did not end in {a.timeout} s, see {out / 'player.log'}")
                time.sleep(0.02 if to_fight is None else 0.5)
        finally:
            if proc.poll() is None:
                proc.kill()
    after = load()
    text = (out / "player.log").read_text(encoding="utf-8", errors="replace")
    r = {"label": a.label, "game": a.game, "lps": a.lps or os.cpu_count(), "res": a.res, "exit": proc.returncode,
         "frames": [mark, frames], "to_fight_s": to_fight, "start_s": steps,
         "load_before": round(before, 2), "load_after": round(after, 2)}
    m = re.search(r"\[boot\] \w+ game.dll, ISA (\d)", text)
    r["dll_isa"] = int(m.group(1)) if m else None
    m = re.search(r"\[match\] fight frame=(\d+)", text)
    r["fight_frame"] = int(m.group(1)) if m else None
    m = re.search(r"\[perf\] frames (\d+)\.\.(\d+): ([\d.]+) ms/frame wall, process CPU ([\d.]+)", text)
    if m:
        r["wall_ms"], r["process_cpu_ms"] = float(m.group(3)), float(m.group(4))
        r["fps"] = round(1000.0 / float(m.group(3)), 2)
    for name, cpu, waits in re.findall(r"\[perf\] thread (\w+): CPU ([\d.]+) ms/frame \(\d+%\), queue waits ([\d.]+)", text):
        r[name.lower() + "_cpu_ms"], r[name.lower() + "_wait_ms"] = float(cpu), float(waits)
    m = re.search(r"\[perf\] inside, ms/frame: IOP ([\d.]+) \(SPU2 ([\d.]+)\)", text)
    if m:
        r["iop_ms"], r["spu2_ms"] = float(m.group(1)), float(m.group(2))
    spans = re.findall(r"\[fight-perf\] frame=\d+ n=(\d+) fps=[\d.]+ speed=[\d.]+% median=([\d.]+)ms p99=([\d.]+)ms", text)
    if spans:  # the old program: the windows of its own report
        r["interval_median_ms"] = round(statistics.median(float(s[1]) for s in spans), 3)
        r["interval_p99_ms"] = max(float(s[2]) for s in spans)
    rows = out / "frames.csv"
    if rows.is_file():  # the new program: every frame
        cols = {}
        lines = rows.read_text().split("\n")
        names = lines[0].split(",")
        for line in lines[1:]:
            cell = line.split(",")
            if len(cell) != len(names) or int(cell[0]) <= mark:
                continue
            for name, value in zip(names[1:], cell[1:]):
                cols.setdefault(name, []).append(float(value))
        for name, v in cols.items():
            r[name + "_median"], r[name + "_p99"] = round(quantile(v, .5), 3), round(quantile(v, .99), 3)
        if "interval_ms" in cols:
            r["interval_median_ms"], r["interval_p99_ms"] = r.pop("interval_ms_median"), r.pop("interval_ms_p99")
            r["frames_over_20ms"] = sum(1 for x in cols["interval_ms"] if x > 20.0)
    (out / "bench.json").write_text(json.dumps(r, indent=1), encoding="ascii")
    print(json.dumps(r))
    if proc.returncode or "wall_ms" not in r:
        raise SystemExit(f"ps2play ended with {proc.returncode}, see {out / 'player.log'}")


if __name__ == "__main__":
    main()
