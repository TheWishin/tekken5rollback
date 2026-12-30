# SPDX-License-Identifier: MIT
r"""Windowless setup and direct offline play for an unpacked release (RecompLauncher's prepare and play, scripts).

    python -I launcher\ps2_cli.py prepare --iso <image>      builds the game; lines "progress <0..1> <text>"
    python -I launcher\ps2_cli.py play --iso <image> [--resolution 1080p] [--fullscreen] [--no-sound] ...

Made from the Tekken 4 Online launcher's t4_cli.py. Exit codes: 20 wrong disc, 21 build failed, 22 not built,
23 file error, 24 the game runs already, 25 not enough disk space; else the game's own.
"""
import argparse
from pathlib import Path
import subprocess
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))  # bundled Python runs with -I
import ps2core as core  # noqa: E402
from gameprofile import P  # noqa: E402

WRONG_DISC, BUILD_FAILED, NOT_READY, FILE_ERROR, RUNNING, NO_SPACE = 20, 21, 22, 23, 24, 25


def wrong_disc(reason):
    print("wrong-input game", " ".join(reason.split()), flush=True)
    return WRONG_DISC


def run_build(iso):
    """The build script, its percent as 'progress <fraction> <text>'. The script itself skips what is done."""
    progress = core.BuildProgress()
    build = core.start_build(core.build_command(str(iso)))
    try:
        for raw in iter(build.stdout.readline, b""):
            kind = progress.feed(raw.decode("utf-8", "replace"))
            if kind in ("step", "progress"):
                print("progress %g %s" % (min(progress.percent, 99) / 100.0, progress.text or "Building"), flush=True)
        code = build.wait()
    finally:
        if build.poll() is None:
            core.kill_tree(build)
        core.close_build(build)
    kind, reason = core.build_outcome(code, progress)
    if kind == "ok":
        return 0
    if kind == "wrong_disc":
        return wrong_disc("The build refused this image. Choose a clean image of your %s disc." % P.disc)
    if kind == "no_space":
        print("Not enough free disk space. Free up space and run setup again.", flush=True)
        return NO_SPACE
    print("Could not build %s (%s). See logs/build_game.log." % (P.short_name, reason), flush=True)
    return BUILD_FAILED


def already_built(iso):
    """The finished build was made from this image by this release: nothing to do (RecompLauncher runs the
    setup step again after every update). The build script decides; it reads no disc for that."""
    if not core.game_built():
        return False
    try:
        check = subprocess.run(core.build_command(str(iso)) + ["--current"], stdin=subprocess.DEVNULL,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900,
                               creationflags=core.NO_WINDOW)
    except (OSError, subprocess.SubprocessError):
        return False
    return check.returncode == 0


def prepare(iso):
    core.interrupted_build()      # a setup that was cancelled or cut off: forget its marker, then go on
    if not core.find_runtime()[0]:
        print("The game program is missing. Extract the whole release zip again.", flush=True)
        return NOT_READY
    ready = already_built(iso)
    if not ready:
        result = run_build(iso)
        if result:
            return result
    settings = core.load_settings()
    settings.pop("_warning", None)
    settings["iso"] = str(iso)
    core.save_settings(settings)
    print("progress 1 Already built" if ready else "progress 1 Ready to play", flush=True)
    return 0


def play(iso, overrides):
    settings = core.load_settings()
    settings.pop("_warning", None)
    settings["iso"] = str(iso)
    settings.update(overrides)
    core.clean_settings(settings)
    problems = core.play_problems(settings)
    if problems:
        print(problems[0][1])
        return NOT_READY
    if core.run_lock_holder():
        print("Close the other %s game before starting another." % P.short_name)
        return RUNNING
    game = core.GameRun(settings)
    game.start()
    code = game.wait()["exit"]
    # GameRun records an unsigned DWORD. sys.exit takes a signed C int on Windows.
    return code if code < 2**31 else code - 2**32


def main(argv=None):
    for stream in (sys.stdout, sys.stderr):
        stream.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--game", help=argparse.SUPPRESS)       # read by gameprofile
    parser.add_argument("--version", action="version", version=core.version_info()["version"])
    commands = parser.add_subparsers(dest="command", required=True)
    setup = commands.add_parser("prepare")
    offline = commands.add_parser("play", argument_default=argparse.SUPPRESS)
    for command in (setup, offline):
        command.add_argument("--iso", required=True, type=Path)
    offline.add_argument("--resolution", choices=list(core.RES_LABEL))
    offline.add_argument("--aspect", choices=core.ASPECTS)
    offline.add_argument("--renderer", choices=list(core.RENDERER_LABEL))
    offline.add_argument("--filter", choices=core.FILTERS)
    offline.add_argument("--volume", type=int, choices=range(101), metavar="0..100")
    for key in ("fullscreen", "sound", "vsync", "show_fps", "aa", "unlock_all"):
        offline.add_argument("--" + key.replace("_", "-"), action=argparse.BooleanOptionalAction)
    args = vars(parser.parse_args(argv))
    requested = args.pop("game", None)
    if not P.ok or (requested and requested != P.id):
        print("The game profile is missing or does not match this installation.", file=sys.stderr)
        return FILE_ERROR
    try:
        iso = args.pop("iso").resolve()
        ok, reason, _kind = core.accept_iso(str(iso))
        if not ok:
            return wrong_disc(reason)
        return prepare(iso) if args.pop("command") == "prepare" else play(iso, args)
    except BlockingIOError as error:
        print(str(error), file=sys.stderr)
        return RUNNING
    except (OSError, subprocess.SubprocessError) as error:
        print("Could not run %s. %s" % (P.short_name, error), file=sys.stderr)
        return FILE_ERROR


if __name__ == "__main__":
    sys.exit(main())
