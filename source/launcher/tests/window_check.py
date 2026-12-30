# SPDX-License-Identifier: MIT
"""Open every page and dialog of the launcher for real, check that no text is cut off and none overlaps, and
save pictures. No lobby server, no game, no network; nothing outside the folder given with --out is written.

    python -B launcher/tests/window_check.py --out DIR [--games t5ps2,tag1] [--langs en,de] [--scales 1,1.5]
                                             [--shots] [--jobs 2]

Each game / language / scale runs in a process of its own on a Windows desktop of its own (hidden_desktop.py):
the windows are never seen and never take the focus. Exit 1 when a text is cut off, two texts overlap or a page
raised an error. The lobby client comes from <root>/lobby, or from PS2L_LOBBY_PATH while that is not there.
"""
import argparse
import ctypes
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import sys
import traceback

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PAGES = ("build", "play", "settings", "online")
DIALOGS = (("controls", "open_controls"), ("check", "check_problem"), ("report", "report_problem"))
TEXT_CLASSES = ("TLabel", "TButton", "TCheckbutton", "TRadiobutton", "Button", "Label")
LANGS = ("en", "de", "es", "fr", "pt-BR", "ja", "ko")


# ---------------------------------------------------------------------------------------------- the child
def load():
    loader = importlib.machinery.SourceFileLoader("window", str(ROOT / "launcher/ps2_launcher.pyw"))
    spec = importlib.util.spec_from_loader(loader.name, loader)
    window = importlib.util.module_from_spec(spec)
    loader.exec_module(window)
    return window


def descendants(parent):
    import tkinter as tk
    for child in parent.winfo_children():
        if child.winfo_ismapped() and not isinstance(child, tk.Toplevel):
            yield child
            yield from descendants(child)


def texts(frame):
    for child in descendants(frame):
        if child.winfo_class() in TEXT_CLASSES:
            try:
                text = str(child.cget("text"))
            except Exception:
                continue
            if text.strip():
                yield child, text


def clipped(frame):
    """Texts that got less room than they ask for."""
    for child, text in texts(frame):
        if child.winfo_reqwidth() > child.winfo_width() + 2 or child.winfo_reqheight() > child.winfo_height() + 2:
            yield (text[:70], child.winfo_reqwidth(), child.winfo_width(), child.winfo_reqheight(),
                   child.winfo_height())


def visible_box(widget, top):
    """The widget's rectangle on screen, cut to every ancestor's (a scrolled page hides what is below the fold)."""
    x0, y0 = widget.winfo_rootx(), widget.winfo_rooty()
    x1, y1 = x0 + widget.winfo_width(), y0 + widget.winfo_height()
    parent = widget.master
    while parent is not None:
        px0, py0 = parent.winfo_rootx(), parent.winfo_rooty()
        x0, y0 = max(x0, px0), max(y0, py0)
        x1, y1 = min(x1, px0 + parent.winfo_width()), min(y1, py0 + parent.winfo_height())
        if parent is top:
            break
        parent = parent.master
    return x0, y0, x1, y1


def overlapping(frame, top):
    """Pairs of texts whose visible rectangles share more than a hair."""
    boxes = []
    for child, text in texts(frame):
        box = visible_box(child, top)
        if box[2] - box[0] > 2 and box[3] - box[1] > 2:
            boxes.append((box, text[:50], child))
    for i, (a, ta, wa) in enumerate(boxes):
        for b, tb, wb in boxes[i + 1:]:
            w = min(a[2], b[2]) - max(a[0], b[0])
            h = min(a[3], b[3]) - max(a[1], b[1])
            if w > 3 and h > 3 and not str(wb).startswith(str(wa) + ".") and not str(wa).startswith(str(wb) + "."):
                yield (ta, tb, w, h)


def outside(frame, top):
    """Texts that reach past the window's right or bottom edge (cut off by the window itself)."""
    right = top.winfo_rootx() + top.winfo_width()
    for child, text in texts(frame):
        if child.winfo_rootx() + child.winfo_width() > right + 2:
            yield (text[:70], child.winfo_rootx() + child.winfo_width() - right)


def child_main(game, lang, scale, out, shots):
    import tkinter as tk
    from unittest.mock import patch
    out = Path(out)
    scale = float(scale)
    tag = "%s-%s-%d" % (game, lang, round(scale * 100))
    errors, pictures = [], []
    win = load()
    core = win.core
    win.enable_dpi_awareness()
    settings = dict(core.DEFAULTS, language=lang, controls_hint_shown=True)
    parts = [dict(id=i, name=n, detail="included", ok=True, fix="") for i, n, _ in core.PARTS]
    state = {"problems": None}

    def problems(s):
        return real_problems(s) if state["problems"] is None else state["problems"]
    real_problems = core.play_problems

    def capture(top, name):
        if not shots:
            return
        path = out / "pictures" / ("%s-%s.png" % (tag, name))
        hwnd = ctypes.windll.user32.GetParent(top.winfo_id()) or top.winfo_id()
        core.capture_window(hwnd, str(path), flags=0)
        pictures.append(str(path))

    def settle(app, n=3):
        for _ in range(n):
            done = tk.BooleanVar(app)
            app.after(90, lambda: done.set(True))
            app.wait_variable(done)
            app.update()

    def check(frame, top, name):
        bad = list(clipped(frame))
        if bad:
            errors.append((name, "cut off", bad))
        bad = list(overlapping(frame, top))
        if bad:
            errors.append((name, "overlap", bad))
        bad = list(outside(frame, top))
        if bad:
            errors.append((name, "outside", bad))

    with patch.object(core, "load_settings", return_value=settings), \
            patch.object(core, "scan_isos", return_value=([], [])), \
            patch.object(core, "SETTINGS_PATH", str(out / "sandbox" / tag / "settings.json")), \
            patch.object(core, "SAVE_DIR", str(out / "sandbox" / tag / "save")), \
            patch.object(core, "CONTROLS_FILE", str(out / "sandbox" / tag / "save" / "controls.ini")), \
            patch.object(core, "LOG_DIR", str(out / "sandbox" / tag / "logs")), \
            patch.object(core, "BUILD_MARK", str(out / "sandbox" / tag / "logs" / "build_running.json")), \
            patch.object(core, "check_prereqs", return_value=parts), \
            patch.object(core, "play_problems", problems), \
            patch.object(win.updater, "enabled", return_value=True), \
            patch("socket.create_connection", side_effect=OSError("offline")), \
            patch.object(win.App, "report_callback_exception",
                         lambda _, *args: errors.append(("callback", "".join(traceback.format_exception(*args))))):
        os.makedirs(core.SAVE_DIR, exist_ok=True)
        app = win.App(scale=scale)
        try:
            app.update()
            size = "%dx%d" % (app.winfo_width(), app.winfo_height())
            names = [str(app.nb.tab(i, "text")).strip() for i in range(len(app.nb.tabs()))]
            if names != [win.t(s) for s in ("Build", "Play offline", "Settings", "Play online")]:
                errors.append(("tabs", names))
            for minimum in (False, True):
                if minimum:
                    app.geometry("%dx%d" % app.minsize())
                for i, name in enumerate(PAGES):
                    app.nb.select(i)
                    settle(app, 5 if name == "online" else 2)
                    if name == "online" and not app.online:
                        errors.append(("online", "the page did not open"))
                    check(app.nametowidget(app.nb.select()), app, name + ("-min" if minimum else ""))
                    if not minimum:
                        capture(app, name)
                        if name == "settings" and shots:
                            canvas = app.settings_scroll.canvas
                            canvas.yview_moveto(1)
                            settle(app, 1)
                            check(app.tab_set, app, "settings-bottom")
                            capture(app, "settings-bottom")
                            canvas.yview_moveto(0)
            # the update button in the header and the line above the pages, at the smallest window
            app.nb.select(1)
            head = app.updater.master
            words = max(head.bbox(item)[2] for item in head.find_all() if head.type(item) == "text")
            for reason in win.updater.HINTS:
                app.updater.hint(reason)
                settle(app)
                if words > app.updater.winfo_x():
                    errors.append(("header", "the button covers the version", words, app.updater.winfo_x()))
                check(app.updater, app, "header")
                check(app.updater.bar.frame, app, "update-" + reason)
                capture(app, "update-" + reason)
                app.updater.bar.hide()
            app.updater.bar.show("waiting", win.t(
                "Version {version} is ready. It is installed by itself after your game, match, room or build.",
                version="0.1.0-beta.2"), ("Cancel", app.updater.bar.hide))
            settle(app)
            check(app.updater.bar.frame, app, "update-waiting")
            capture(app, "update-waiting")
            app.updater.bar.hide()
            app.geometry(size)
            # the same pages in other states
            app.nb.select(0)
            app.build_busy = True
            app.build_progress = core.BuildProgress(clock=lambda: 200.0)
            app.build_progress.started = 0.0
            app.build_progress._marks = [(0.0, 0.0), (150.0, 30.0), (200.0, 42.0)]
            for line in ("[3/6] compile - Compiling the game", "PROGRESS 42 Compiling part 12 of 31"):
                app.ev_bline(line)
            app.btn_build.config(state="disabled")
            app.btn_cancel.config(state="normal")
            app.lbl_build.config(text=win.t("Building the game… You can keep using the PC; do not move the disc "
                                            "image."), foreground=win.COL["warn"])
            app.var_iso.set(r"D:\Games\%s.iso" % win.P.disc_title)
            app._iso_note(win.disc_message("ok", ""), "ok")
            settle(app)
            check(app.tab_build, app, "build-running")
            capture(app, "build-running")
            # an image of another disc: the sentence is all in the player's language
            text = win.disc_message("other", core.other_disc_text("SLES_508.78"))
            if "another disc" in text and lang != "en":
                errors.append(("disc-other", "English in the sentence", text))
            app._iso_note(text, "bad")
            settle(app)
            check(app.tab_build, app, "disc-other")
            capture(app, "disc-other")
            app.build_busy = False
            app.build_progress.feed("BUILD FAILED compile")
            with patch.object(win.messagebox, "showerror"), patch.object(win.messagebox, "showwarning"), \
                    patch.object(app, "save"):
                app.ev_bdone(1)
            settle(app)
            check(app.tab_build, app, "build-failed")
            capture(app, "build-failed")
            state["problems"] = []
            with patch.object(core, "build_id", return_value="3f9a1c0b7d2e4a55"):
                app.settings["last_run"] = {"time": "2026-01-02 20:15:00", "seconds": 1325.0, "exit": 0, "ok": True,
                                            "log": core.LAST_RUN_LOG, "note": "closed normally"}
                app.nb.select(1)
                app.refresh_play()
                settle(app)
                check(app.tab_play, app, "play-ready")
                capture(app, "play-ready")

                # what the page says about the last game, state by state
                class Game:
                    before_picture = True

                    def loading(self):
                        return self.before_picture

                def last(name, text):
                    app.refresh_play()
                    settle(app)
                    if text not in str(app.lbl_last.cget("text")):
                        errors.append((name, "missing: " + text, str(app.lbl_last.cget("text"))))
                    check(app.tab_play, app, name)
                    capture(app, name)
                    app.geometry("%dx%d" % app.minsize())
                    settle(app)
                    check(app.tab_play, app, name + "-min")
                    capture(app, name + "-min")
                    app.geometry(size)
                record = app.settings["last_run"]
                app.settings["last_run"] = None
                last("play-never", win.t("No offline games played yet."))
                app.game = Game()
                last("play-starting", win.t("The game is starting. This can take up to a minute."))
                app.game.before_picture = False
                settle(app, 8)                                   # (the page looks again by itself)
                last("play-running", win.t("The game is running."))
                app.game = None
                app.settings["last_run"] = record
                last("play-ended", win.t("closed normally"))
                app.settings["last_run"] = dict(record, exit=0xC0000005, ok=False)
                with patch.object(win.messagebox, "showerror"):
                    app.show_crash(app.settings["last_run"])
                last("play-crashed", win.t("stopped unexpectedly ({code})", code="0xC0000005"))
                app.game = Game()                                # a new start: the old crash is off the page
                last("play-again", win.t("The game is starting. This can take up to a minute."))
                if app.txt_crash.winfo_manager():
                    errors.append(("play-again", "the old crash text is still there"))
                app.game = None
                app.settings["last_run"] = None
                app.refresh_play()
            state["problems"] = None
            for name, method in DIALOGS:
                dialog = getattr(app, method)()
                top = getattr(dialog, "top", dialog)
                if not isinstance(top, tk.Toplevel):
                    errors.append((name, "no window"))
                    continue
                settle(app, 4)
                if name == "controls" and top.winfo_rooty() + top.winfo_height() > top.winfo_screenheight():
                    errors.append((name, "bottom of the dialog is off screen"))
                check(top, top, name)
                capture(top, name)
                top.destroy()
                app.update()
        finally:
            for timer in app.tk.splitlist(app.tk.call("after", "info")):
                app.tk.call("after", "cancel", timer)
            try:
                app.on_close()
            except Exception:
                errors.append(("close", traceback.format_exc()))
    result = {"tag": tag, "errors": errors, "pictures": len(pictures), "size": size,
              "lobby": win.lobbylink.NAME}
    (out / "results").mkdir(parents=True, exist_ok=True)
    (out / "results" / (tag + ".json")).write_text(json.dumps(result, ensure_ascii=False, indent=1), "utf-8")
    return 1 if errors else 0


# ---------------------------------------------------------------------------------------------- the parent
def sandbox_env(out, game):
    """Nothing of the real user profile: every per-user folder points below `out`."""
    box = Path(out) / "sandbox" / "profile"
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("PS2G_", "PS2L_", "TEKKEN4_", "T5_", "RECOMPLAUNCHER"))}
    for key in ("APPDATA", "LOCALAPPDATA", "HOME", "USERPROFILE", "TEMP", "TMP"):
        env[key] = str(box / key.lower())
        (box / key.lower()).mkdir(parents=True, exist_ok=True)
    env.update(PS2L_GAME=game, PS2G_LOBBY_SERVER="127.0.0.1:9", PS2G_FW_CHECK="0", PS2G_PAD_NAV="0",
               PS2G_NOTIFY="0", PS2G_PORTMAP="0", PS2G_NET_BIND="127.0.0.1", PS2L_FW_CHECK="0",
               PYTHONDONTWRITEBYTECODE="1", PYTHONUTF8="1",
               # the same switches under the names the Tekken 4 client reads while it stands in
               TEKKEN4_LOBBY_SERVER="127.0.0.1:9", T5_PORTMAP="0", T5_NET_BIND="127.0.0.1", T5_FW_CHECK="0",
               T5_PAD_NAV="0", T5_NOTIFY="0")
    lobby = os.environ.get("PS2L_LOBBY_PATH")
    if lobby and not (ROOT / "lobby" / "ps2lobby").is_dir():
        env["PS2L_LOBBY_PATH"] = lobby
    return env


def main():
    if sys.argv[1:2] == ["--child"]:
        try:
            return child_main(*sys.argv[2:6], sys.argv[6] == "1")
        except Exception:
            traceback.print_exc()
            return 3
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--games", default="t5ps2,tag1")
    ap.add_argument("--langs", default=",".join(LANGS))
    ap.add_argument("--scales", default="1")
    ap.add_argument("--shots", action="store_true")
    ap.add_argument("--jobs", type=int, default=2)
    a = ap.parse_args()
    sys.path.insert(0, str(HERE))
    import hidden_desktop
    from concurrent.futures import ThreadPoolExecutor
    out = a.out.resolve()
    runs = [(g, lang, s) for g in a.games.split(",") for lang in a.langs.split(",") for s in a.scales.split(",")]

    def one(run):
        game, lang, scale = run
        tag = "%s-%s-%d" % (game, lang, round(float(scale) * 100))
        log = out / "logs" / (tag + ".txt")
        result = out / "results" / (tag + ".json")
        result.unlink(missing_ok=True)
        code = hidden_desktop.run([sys.executable, "-B", str(Path(__file__).resolve()), "--child", game, lang, scale,
                                   str(out), "1" if a.shots else "0"], log=str(log),
                                  env=sandbox_env(out, game), cwd=str(ROOT), timeout=240,
                                  name="ps2l-%d-%s" % (os.getpid(), tag))
        try:
            data = json.loads(result.read_text("utf-8"))
        except (OSError, ValueError):
            data = {"tag": tag, "errors": [("no result", "exit %d, see %s" % (code, log))], "pictures": 0}
        return tag, code, data

    bad = 0
    with ThreadPoolExecutor(max(1, min(3, a.jobs))) as pool:
        for tag, code, data in pool.map(one, runs):
            errors = data.get("errors") or []
            bad += bool(errors or code)
            print("%-18s %s  pictures %d  window %s  lobby %s" % (
                tag, "ok" if not errors and not code else "PROBLEMS (exit %d)" % code, data.get("pictures", 0),
                data.get("size", "?"), data.get("lobby", "?")), flush=True)
            for error in errors[:6]:
                print("    ", json.dumps(error, ensure_ascii=False)[:600])
    print("window check: %d of %d runs ok" % (len(runs) - bad, len(runs)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
