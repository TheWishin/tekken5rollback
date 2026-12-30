# SPDX-License-Identifier: MIT
"""The Play online page with players in every state, and the fighter tiles: at the default and at the smallest
window size no heading, no cell and no tile may be cut off, and the chat keeps its width.

    python -B launcher/tests/window_lobby.py --out DIR [--games t5ps2,tag1] [--langs en,de,...] [--jobs 2]

A lobby server of its own on 127.0.0.1, no game. The windows are on a desktop of their own
(hidden_desktop.py): never seen, never in the way. Saves pictures below DIR/pictures.
"""
import argparse
import ctypes
import json
import os
from pathlib import Path
import sys
import time
import traceback

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CHAT_MIN = 180               # px at 100 %: the chat field and the chat text


def cut_cells(tv, font, bold, heading_font):
    """Headings and cells of a list that are wider than their column, and a list wider than its frame."""
    bad, total = [], int(tv.column("#0", "width"))
    for col in tv["displaycolumns"]:                # (a narrow window leaves some out)
        col = str(col)
        width = int(tv.column(col, "width"))
        total += width
        head = str(tv.heading(col, "text"))
        if heading_font.measure(head) + 4 > width:
            bad.append((col, head, "needs %d, has %d" % (heading_font.measure(head) + 4, width)))
        for row in tv.get_children():
            text = str(tv.set(row, col))
            need = (bold if "me" in tv.item(row, "tags") else font).measure(text) + 4
            if need > width:
                bad.append((col, text, "needs %d, has %d" % (need, width)))
    if total > tv.winfo_width() + 2:
        bad.append(("list", "columns %d px, list %d px" % (total, tv.winfo_width())))
    return bad


def child_main(game, lang, out):
    from tkinter import font as tkfont
    from unittest.mock import patch
    import window_check as wc
    win = wc.load()
    core = win.core
    win.enable_dpi_awareness()
    sys.path.insert(0, str(ROOT / "lobby" / "tests"))
    os.environ["PS2L_TEST_PROFILE"] = "1"
    from util import BUILD, Config, ServerThread
    out, tag = Path(out), "%s-%s" % (game, lang)
    box = out / "sandbox" / tag
    errors = []
    settings = dict(core.DEFAULTS, language=lang, controls_hint_shown=True)
    ps2 = Config()
    server = ServerThread(game_caps_off=ps2.game_caps_off, stage_choice=ps2.stage_choice).start()
    names = dict(SETTINGS_PATH=box / "settings.json", SAVE_DIR=box / "save", LOG_DIR=box / "logs",
                 CONTROLS_FILE=box / "save" / "controls.ini", BUILD_MARK=box / "logs" / "build_running.json")
    patches = [patch.object(core, k, str(v)) for k, v in names.items()] + [
        patch.object(core, "load_settings", return_value=settings),
        patch.object(core, "scan_isos", return_value=([], [])),
        patch.object(core, "check_prereqs", return_value=[]),
        patch.object(core, "play_problems", lambda s: []),
        patch.object(core, "build_id", return_value="3f9a1c0b7d2e4a55"),
        patch.object(win.App, "report_callback_exception",
                     lambda _, *a: errors.append(("callback", "".join(traceback.format_exception(*a)))))]
    os.makedirs(names["SAVE_DIR"], exist_ok=True)
    for p in patches:
        p.start()
    app = win.App(scale=1.0)
    try:
        t = win.t
        app.update()
        full = "%dx%d" % (app.winfo_width(), app.winfo_height())
        app.nb.select(3)

        def rest(seconds=0.4):
            end = time.monotonic() + seconds
            while time.monotonic() < end:
                app.update()
                time.sleep(0.02)

        tab = app.online
        tab.bring_forward = tab.bring_game_forward = lambda *a: None
        tab._build_info = lambda: (BUILD, None)
        tab.server_var.set(server.addr)
        tab.name_var.set("Spieler_mit_16_Z")
        tab.do_login("guest")
        end = time.monotonic() + 30
        while not (tab.client and tab.client.me and tab._last_lobby):
            if time.monotonic() > end:
                raise AssertionError("no login: %r" % tab.status_var.get())
            rest(0.05)
        rest()
        lobby = tab._last_lobby
        me = next(p for p in lobby["players"] if p["id"] == tab.client.me["id"])
        keys = [f["key"] for f in tab.table.selectable()]
        longest = max(keys, key=lambda k: len(tab.table.fighter_name(k)))
        players = [me]
        for i, status in enumerate(("idle", "room", "queue", "match", "playing", "idle")):
            players.append(dict(me, id="x%d" % i, name=("Gegner_%d" % i).ljust(16, "x"), status=status, guest=i == 1,
                                rating=1500, record=[12, 3, 0], main=longest if i % 2 else keys[0],
                                build="other" if i == 5 else me["build"],
                                placement=[4, 5] if i == 0 else None))
        tab.toggle_mute("Gegner_2".ljust(16, "x"))
        rest()
        crowded = dict(lobby, players=players)
        fill, view = tab._fill_lists, tab.view
        tab._fill_lists = lambda ev: fill(crowded)
        tab.relist()
        view.after_event(dict(crowded, t="lobby_state"))
        style = win.ttk.Style(app)

        def font(name):
            return tkfont.Font(root=app, font=style.lookup(name, "font") or "TkDefaultFont")

        body, bold = font("Lobby.Treeview"), tkfont.Font(root=app, font=view.th.fonts["bold"])
        heading = font("Lobby.Treeview.Heading")

        def shot(name):
            (out / "pictures").mkdir(parents=True, exist_ok=True)
            core.capture_window(ctypes.windll.user32.GetParent(app.winfo_id()) or app.winfo_id(),
                                str(out / "pictures" / ("%s-%s.png" % (tag, name))), flags=0)

        for area, suffix in ((full, ""), ("%dx%d" % app.minsize(), "-min")):
            app.geometry(area)
            rest(0.8)
            page = view.stage_card
            bad = list(wc.clipped(tab.parent)) + list(wc.outside(tab.parent, app)) + list(wc.overlapping(page, app))
            for w in wc.descendants(tab.parent):
                if w.winfo_class() == "TCombobox" and body.measure(w.get()) + 44 > w.winfo_width():     # (frame, arrow)
                    bad.append(("list box", w.get(), "needs %d, has %d" % (body.measure(w.get()) + 44, w.winfo_width())))
            for tv in (tab.tv_players, tab.tv_rooms):
                bad += cut_cells(tv, body, bold, heading)
            entry = next(w for w in wc.descendants(view.box) if w.winfo_class() == "TEntry"
                         and str(w.cget("textvariable")) == str(tab.chat_var))
            for w in (entry, tab.chat_log):
                if w.winfo_width() < CHAT_MIN:
                    bad.append(("chat", w.winfo_class(), "%d px wide" % w.winfo_width()))
            if bad:
                errors.append(("lobby" + suffix, "cut off", bad))
            shot("players" + suffix)
            tab.charsel.open()
            rest(0.5)
            panel = tab.charsel.panel
            bad = list(wc.clipped(panel)) + list(wc.outside(panel, app))
            if panel.winfo_rooty() + panel.winfo_height() > app.winfo_rooty() + app.winfo_height():
                bad.append(("tiles", "below the window"))
            if bad:
                errors.append(("tiles" + suffix, "cut off", bad))
            shot("tiles" + suffix)
            tab.charsel.close()
            # two long names on the fighter button
            before = tab.char_var.get()
            tab.char_var.set(" + ".join([tab.table.fighter_name(longest)] * tab.table.team))
            rest(0.5)
            bad = list(wc.clipped(page)) + list(wc.outside(page, app)) + list(wc.overlapping(page, app))
            if bad:
                errors.append(("team" + suffix, "cut off", bad))
            shot("team" + suffix)
            tab.char_var.set(before)
    except Exception:
        errors.append(("run", traceback.format_exc()))
    finally:
        for step in (app.on_close, server.stop):
            try:
                step()
            except Exception:
                pass
        for p in patches:
            p.stop()
    (out / "results").mkdir(parents=True, exist_ok=True)
    (out / "results" / (tag + ".json")).write_text(json.dumps(errors, ensure_ascii=False, indent=1), "utf-8")
    return 1 if errors else 0


def main():
    sys.path.insert(0, str(HERE))
    if sys.argv[1:2] == ["--child"]:
        return child_main(*sys.argv[2:5])
    from concurrent.futures import ThreadPoolExecutor
    import hidden_desktop
    import window_check as wc
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--games", default="t5ps2,tag1")
    ap.add_argument("--langs", default=",".join(wc.LANGS))
    ap.add_argument("--jobs", type=int, default=2)
    a = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    out = a.out.resolve()

    def one(run):
        tag = "%s-%s" % run
        (out / "results" / (tag + ".json")).unlink(missing_ok=True)
        code = hidden_desktop.run([sys.executable, "-B", str(Path(__file__).resolve()), "--child", *run, str(out)],
                                  log=str(out / "logs" / (tag + ".txt")), env=wc.sandbox_env(out / tag, run[0]),
                                  cwd=str(ROOT), timeout=240, name="ps2l-lobby-%d-%s" % (os.getpid(), tag))
        try:
            errors = json.loads((out / "results" / (tag + ".json")).read_text("utf-8"))
        except (OSError, ValueError):
            errors = [("no result", "exit %d, see logs/%s.txt" % (code, tag))]
        return tag, code, errors

    bad = 0
    runs = [(g, lang) for g in a.games.split(",") for lang in a.langs.split(",")]
    with ThreadPoolExecutor(max(1, min(3, a.jobs))) as pool:
        for tag, code, errors in pool.map(one, runs):
            bad += bool(code or errors)
            print("%-14s %s" % (tag, "ok" if not (code or errors) else "PROBLEMS (exit %d)" % code), flush=True)
            for name, what, *more in errors:
                print("    ", name, what)
                for line in (more[0] if more and isinstance(more[0], list) else [])[:20]:
                    print("        ", json.dumps(line, ensure_ascii=False)[:200])
    print("lobby pages: %d of %d runs ok" % (len(runs) - bad, len(runs)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
