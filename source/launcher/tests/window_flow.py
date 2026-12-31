# SPDX-License-Identifier: MIT
"""Exercise Build, Cancel, retry, Play, and close during startup on an isolated desktop.

Run with a portable interpreter. Give --t5ps2 and --tag1 the two original ISO paths
and --out a writable test folder. Only the directory and boot file are read.
The builder and player are child processes of this script, never the real programs.
"""
import argparse
import os
from pathlib import Path
import shutil
import sys
import uuid
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))


def simulate():
    if "--iso" in sys.argv:
        print("[1/2] verify - Checking")
        print("PROGRESS 35 Testing", flush=True)
        mode = os.environ["DRILL_MODE"]
        if mode == "wait":
            time.sleep(90)
        if mode == "error":
            print("BUILD FAILED compile")
            return 1
        Path("game").mkdir(exist_ok=True)
        Path("game/game.dll").write_bytes(b"test")
        Path("game/build_id.txt").write_text("0123456789abcdef", encoding="ascii")
        print("PROGRESS 100 Done\nBUILD OK")
        return 0
    assert os.environ["PS2G_AUDIO_MUTE"] == "1"
    assert os.environ["PS2G_WINDOW_BACKGROUND"] == "1"
    assert os.environ["PS2G_ISO"] == os.environ["DRILL_DISC"]
    assert "--root" in sys.argv and Path(sys.argv[sys.argv.index("--root") + 1]) == Path.cwd()
    assert sys.argv[-1] == os.environ["PS2L_GAME"]
    Path("started").touch()
    return 0


def exercise():
    from unittest.mock import patch
    import window_check as wc

    win = wc.load()
    c = win.core
    assert Path(c.ROOT) == Path.cwd() and Path("drill.flag").exists()
    win.enable_dpi_awareness()
    os.environ.update(PS2L_BUILD_SCRIPT=str(Path(__file__).resolve()), PS2L_RUNTIME=sys.executable,
                      PS2G_WINDOW_BACKGROUND="1")
    failures = []
    win.App.report_callback_exception = lambda _, *exc: failures.append(exc)
    win.messagebox.askyesno = lambda *a, **k: True
    for method in ("showwarning", "showinfo", "showerror"):
        setattr(win.messagebox, method, lambda *a, **k: None)
    c.scan_isos = lambda: ([], [])
    original = c.GameRun.command

    def until(condition, timeout=40):
        deadline = time.monotonic() + timeout
        while not condition():
            if failures:
                raise failures[0][1]
            if time.monotonic() >= deadline:
                raise TimeoutError("UI did not finish")
            app.update()
            time.sleep(0.025)
        if failures:
            raise failures[0][1]

    disc = os.environ["DRILL_DISC"]
    wrong = os.environ["DRILL_WRONG"]
    assert c.accept_iso(wrong)[2] == "other" and c.accept_iso(disc)[0]
    Path(c.LAUNCHER_LOG_DIR).mkdir(parents=True, exist_ok=True)
    Path(c.BUILD_MARK).write_text("{", encoding="ascii")
    app = win.App(scale=1)
    app.update()
    assert not Path(c.BUILD_MARK).exists()
    app.settings.update(sound=False, controls_hint_shown=True)
    app.var_iso.set(wrong)
    app.btn_build.invoke()
    assert not app.build_busy and not app.settings["iso"]
    app.var_iso.set(disc)
    os.environ["DRILL_MODE"] = "wait"
    app.btn_build.invoke()
    until(lambda: app.build_progress.percent == 35)
    app.btn_cancel.invoke()
    until(lambda: not app.build_busy)
    assert app.settings["last_build"]["reason"] == "cancelled"
    os.environ["DRILL_MODE"] = "error"
    app.btn_build.invoke()
    until(lambda: not app.build_busy)
    assert app.settings["last_build"]["reason"] == "compile"
    os.environ["DRILL_MODE"] = "ok"
    app.btn_build.invoke()
    until(lambda: not app.build_busy)
    assert app.settings["last_build"]["ok"]
    until(lambda: app.nb.select() == str(app.tab_play))         # the graphics step after the build ends first
    with patch.object(c.GameRun, "command",
                      lambda run: [sys.executable, "-I", "-B", str(Path(__file__).resolve()), *original(run)[1:]]):
        app.btn_play.invoke()
        until(lambda: app.settings["last_run"] is not None)
    assert Path("started").exists() and app.settings["last_run"]["exit"] == 0
    assert not c.run_lock_holder()
    app.nb.select(app.tab_build)
    os.environ["DRILL_MODE"] = "wait"
    app.btn_build.invoke()
    app.on_close()  # Race the worker creating its subprocess.
    until(lambda: app._closing)
    assert not Path(c.BUILD_MARK).exists() and not app.build_busy
    assert c.load_settings()["last_build"]["reason"] == "cancelled"
    print(win.P.id, "wrong disc, recovery, progress, cancel, failure, retry, Play, early close OK")
    return 0


def main():
    if "--iso" in sys.argv or "--root" in sys.argv:
        return simulate()
    if "--exercise" in sys.argv:
        return exercise()
    import hidden_desktop
    import window_check as wc
    ap = argparse.ArgumentParser(description=__doc__)
    for key in ("t5ps2", "tag1", "out"):
        ap.add_argument("--" + key, type=Path, required=True)
    args = ap.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    failed = 0
    for game, other in (("t5ps2", "tag1"), ("tag1", "t5ps2")):
        base = args.out.resolve() / (game + "-UI " + uuid.uuid4().hex)
        base.mkdir()
        shutil.copytree(wc.ROOT / "launcher", base / "launcher",
                        ignore=shutil.ignore_patterns("__pycache__", "settings.json*", "*.log"))
        shutil.copytree(wc.ROOT / "games" / game, base / "games" / game,
                        ignore=shutil.ignore_patterns("*.txt"))
        (base / "drill.flag").touch()
        env = wc.sandbox_env(base, game)
        env.update(DRILL_DISC=str(getattr(args, game).resolve()), DRILL_WRONG=str(getattr(args, other).resolve()))
        if (wc.ROOT / "lobby/ps2lobby").exists():
            env["PS2L_LOBBY_PATH"] = str(wc.ROOT / "lobby")
        log = base / "exercise.log"
        code = hidden_desktop.run([sys.executable, "-B", str(base / "launcher/tests/window_flow.py"), "--exercise"],
                                  log=str(log), env=env, cwd=str(base), timeout=150)
        print(game, code, log, flush=True)
        failed += bool(code)
    return int(bool(failed))


if __name__ == "__main__":
    sys.exit(main())
