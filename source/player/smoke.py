# SPDX-License-Identifier: GPL-3.0-or-later
"""Run from a game slot with private inputs and a fresh folder outside the checkout."""
import argparse
import array
import itertools
import os
from pathlib import Path
import subprocess
import wave


def launch(name, command, where, env):
    log = where / (name + ".log")
    print(f"{name} -> {log}", flush=True)
    with log.open("wb") as stream:
        code = subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT, cwd=where,
                              stdin=subprocess.DEVNULL, env=env, timeout=420,
                              creationflags=subprocess.BELOW_NORMAL_PRIORITY_CLASS | subprocess.CREATE_NO_WINDOW).returncode
    output = log.read_text(encoding="utf-8", errors="replace")
    for line in output.splitlines():
        if line.startswith(("[fight-perf]", "[player]", "[audio]", "[video]", "[test]", "[boot]", "[save]", "[perf] drawn")):
            print(line[:300])
    if code:
        raise SystemExit(f"{name} exited with {code}, see {log}")
    return output


def check_audit(where, frames):
    rows = [(where / name / "frames.txt").read_bytes().splitlines() for name in ("window", "reference")]
    for i, (left, right) in enumerate(itertools.zip_longest(*rows, fillvalue=b"")):
        diff = [n for n, (a, b) in enumerate(itertools.zip_longest(left.split(), right.split()), 1) if a != b]
        if diff:
            raise SystemExit(f"Audit frame {i} differs in columns {diff}")
    if len(rows[0]) != frames + 1:
        raise SystemExit(f"Expected {frames} audit frames, got {len(rows[0]) - 1}")
    print(f"Audit identical, {frames} frames, {len(rows[0][0].split())} columns")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("game", choices=("tag1", "t5ps2"))
    for name in ("build", "out", "iso", "elf", "image"):
        p.add_argument(name, type=Path)
    p.add_argument("--frames", type=int)
    p.add_argument("--exercise", action="store_true")
    p.add_argument("--recovery", choices=("part", "bak"), help="Exercise recovery in a fresh save directory")
    p.add_argument("--no-audit", action="store_true")
    p.add_argument("--renderer", default="auto")
    p.add_argument("--vsync", choices=("0", "1"), default="1")
    args = p.parse_args()
    tag = args.game == "tag1"
    fight = 1550 if tag else 1920
    frames = args.frames if args.frames is not None else fight + 300
    if frames < 1 or (args.exercise and frames < 200):
        p.error("Use a positive frame count and at least 200 frames for window exercises")
    if args.recovery and not args.exercise:
        p.error("Use --exercise to check a recovered card after closing the window")
    where = args.out.resolve()
    where.mkdir(parents=True, exist_ok=False)
    build = args.build.resolve()
    scenario = Path(__file__).resolve().parents[1] / "tests" / (
        "scenarios_tag/arcade_fight.txt" if tag else "scenarios/story_fight.txt")
    elf, iso, image = [str(path.resolve()) for path in (args.elf, args.iso, args.image)]
    env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "T5_", "COREGS_"))}
    env.update(PS2G_WINDOW_BACKGROUND="1", PS2G_WINDOW_POS="-12000,-12000", PS2G_WINDOW_SIZE="960x720",
               PS2G_AUDIO_MUTE="1", PS2G_RTC="1735689600", PS2G_NO_CARD="1", PS2G_BOOT_ARGV=elf,
               PS2G_ISO=iso, PS2G_WAV=str(where / "audio.wav"), SDL_AUDIO_DRIVER="dummy",
               PS2G_RENDERER=args.renderer, PS2G_VSYNC=args.vsync, PS2G_NO_DIALOGS="1",
               COREGS_HW_SHADER_CACHE=str(where / "shaders"))
    if args.recovery:
        del env["PS2G_NO_CARD"]
        card = where / "save" / (args.game + ".ps2")
        card.parent.mkdir()
        clean = b"\xff" * (528 * 0x4000)
        card.with_suffix(".ps2.lock").write_bytes(b"stale")
        card.with_suffix(".ps2." + args.recovery).write_bytes(clean)
        if args.recovery == "bak":
            card.write_bytes(b"interrupted")
            card.with_suffix(".ps2.part").write_bytes(b"incomplete")
    base = ["--frames", str(frames), "--press-file", scenario]
    window = [build / "ps2play.exe", "--root", where, "--game", args.game, *base,
              "--shot", where / "shot.png", "--shot-frame", str(max(1, frames - 10))]
    if frames > fight:
        window += ["--mark", str(fight)]
    if args.exercise:
        # The close request ends the run asynchronously. Do not compare it to a fixed frame limit.
        window += ["--exercise-frame", "30", "--close-frame", str(frames - 5)]
    elif not args.no_audit:
        for name in ("window", "reference"):
            (where / name).mkdir()
        window += ["--audit", where / "window", "--image", image]
    log = launch("player", window, where, env)
    if args.exercise and ("window closed" not in log or "[test] window step=5" not in log):
        raise SystemExit("Window exercises or close event did not finish")
    if args.recovery:
        if card.read_bytes() != clean or card.with_suffix(".ps2.lock").exists():
            raise SystemExit("Card contents changed or lock remains after close")
        if args.recovery == "bak" and not any(f.read_bytes() == b"interrupted" for f in card.parent.glob("*.damaged.*")):
            raise SystemExit("Damaged card was not preserved")
        print(f"Recovered {len(clean)} bytes from .{args.recovery}, lock released")
    if not (where / "shot.png").is_file():
        raise SystemExit("Missing screenshot")
    with wave.open(str(where / "audio.wav"), "rb") as wav:
        peak = 0
        while chunk := wav.readframes(48000):
            peak = max(peak, max(map(abs, array.array("h", chunk)), default=0))
        print(f"WAV {wav.getframerate()} Hz {wav.getnchannels()} ch, {wav.getnframes()} frames, peak {peak}")
        if frames > fight and not peak:
            raise SystemExit("No audio")
    if not args.no_audit and not args.exercise:
        launch("reference", [build / "t5run.exe", elf, "--disc", iso, "--gs", "irongs", "--rtc", "1735689600",
                             *base, "--audit", where / "reference", "--image", image], where, env)
        check_audit(where, frames)


if __name__ == "__main__":
    main()
