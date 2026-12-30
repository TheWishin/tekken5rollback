# SPDX-License-Identifier: MIT
"""The Play online page around a match, for real: a lobby server of its own on 127.0.0.1, the launcher's window and a
second player (a plain client). The match loads, the opponent leaves, a rematch is offered and runs out. Checks the
sentences, that no text is cut off at the default and at the smallest window size, and saves pictures.

    python -B launcher/tests/window_match.py --out DIR [--games t5ps2,tag1] [--langs en,de,...] [--jobs 2]
                                             [--screens 960x540,1280x720,1920x1080@1.5]

--screens: the window as it opens on a screen of that size and Windows scaling, up to the first result, plus the
Settings page.

No game is started. The windows are on a desktop of their own (hidden_desktop.py): never seen, never in the way.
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
class EnoughSeen(Exception):
    """The short run of --screens is through."""


WINDOW = 45.0        # s for a rematch on this test's server


def child_main(game, lang, out, screen=""):
    from unittest.mock import patch
    import window_check as wc
    win = wc.load()
    core = win.core
    win.enable_dpi_awareness()
    sys.path.insert(0, str(ROOT / "lobby" / "tests"))
    os.environ["PS2L_TEST_PROFILE"] = "1"           # (this game's fighters and stages, not the copied tests')
    from tkinter import font as tkfont, ttk
    from util import BUILD, Config, ServerThread, client, expect
    out, tag = Path(out), "-".join(filter(None, (game, lang, screen.replace("@", "-"))))
    box = out / "sandbox" / tag
    errors = []

    class Game:                                     # the player program: runs, says nothing
        stopped_by_user = False
        done = False
        proc = None

        def running(self):
            return not self.done

        def stop(self):
            self.done = True

    size, _, scale = screen.partition("@")
    settings = dict(core.DEFAULTS, language=lang, controls_hint_shown=True)
    # (a match left before min_match_seconds is void, 30 s on the public server; more here, for a slow PC)
    ps2 = Config()
    server = ServerThread(rematch_window=WINDOW, min_match_seconds=90.0, game_caps_off=ps2.game_caps_off,
                          stage_choice=ps2.stage_choice).start()
    other = None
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
    if size:
        width, height = map(int, size.split("x"))
        patches += [patch.object(win.App, "winfo_screenwidth", lambda *_: width),
                    patch.object(win.App, "winfo_screenheight", lambda *_: height)]
    os.makedirs(names["SAVE_DIR"], exist_ok=True)
    for p in patches:
        p.start()
    app = win.App(scale=float(scale or 1))
    try:
        t = win.t
        app.update()
        full = "%dx%d" % (app.winfo_width(), app.winfo_height())
        app.nb.select(3)

        def pump(cond, timeout=20.0, what="the page"):
            end = time.monotonic() + timeout
            while time.monotonic() < end:
                app.update()
                if cond():
                    return
                time.sleep(0.02)
            raise AssertionError("%s did not come; status: %r" % (what, app.online.status_var.get()))

        def rest(seconds=0.4):
            end = time.monotonic() + seconds
            while time.monotonic() < end:
                app.update()
                time.sleep(0.02)

        def look(name, minimum=True):
            """A picture at both sizes; nothing on the page may be cut off."""
            for geometry, suffix in ((full, ""), ("%dx%d" % app.minsize(), "-min"))[:2 if minimum and not size else 1]:
                app.geometry(geometry)
                rest(0.6)
                page = app.online.view.stage_card
                bad = list(wc.clipped(page))
                bad += wc.outside(page, app)
                right = page.winfo_rootx() + page.winfo_width()
                bottom = page.winfo_rooty() + page.winfo_height()
                bad += [(text[:70], "past the card") for w, text in wc.texts(page)
                        if w.winfo_rootx() + w.winfo_width() > right or w.winfo_rooty() + w.winfo_height() > bottom]
                nb = app.online.nb                      # the row of tabs under the card keeps its height
                line = tkfont.Font(root=nb, font=ttk.Style(nb).lookup("TNotebook.Tab", "font") or "TkDefaultFont")
                if nb.winfo_height() < line.metrics("linespace") + app.online.view.px(8):
                    bad.append(("the tabs", "%d px high" % nb.winfo_height()))
                if bad:
                    errors.append((name + suffix, "cut off", bad))
                (out / "pictures").mkdir(parents=True, exist_ok=True)
                core.capture_window(ctypes.windll.user32.GetParent(app.winfo_id()) or app.winfo_id(),
                                    str(out / "pictures" / ("%s-%s%s.png" % (tag, name, suffix))), flags=0)
            app.geometry(full)
            rest(0.2)

        def picture(name):
            (out / "pictures").mkdir(parents=True, exist_ok=True)
            core.capture_window(ctypes.windll.user32.GetParent(app.winfo_id()) or app.winfo_id(),
                                str(out / "pictures" / ("%s-%s.png" % (tag, name))), flags=0)

        def says(net):
            """The game's status.json, as the game writes it."""
            tab.driver.path.with_name("status.json").write_text(json.dumps(dict(
                net, match=tab.driver.ticket.match_id, phase="loading", ping=84, frame=1)), "utf-8")

        def shown():
            return [text for _w, text in wc.texts(app.online.view.stage_card)]

        def expect_text(text, name):
            if text not in shown():
                errors.append((name, "missing: " + text, shown()))

        def button(label):
            for w, text in wc.texts(app.online.view.stage_card):
                if text == label and w.winfo_class() == "TButton":
                    return w
            return None

        if size:                                        # the Settings page on this screen, scrolled through
            app.nb.select(2)
            app.update()
            group = app.online_group
            online = (group.winfo_rooty() - app.settings_scroll.inner.winfo_rooty()) / app.settings_scroll.inner.winfo_height()
            for name, where in (("settings", 0), ("settings-online", online), ("settings-end", 1)):
                rest()
                app.settings_scroll.canvas.yview_moveto(where)
                rest()
                errors += [(name, "cut off", bad) for bad in wc.clipped(app.tab_set)]
                picture(name)
            app.nb.select(3)
        tab = app.online
        tab.bring_forward = tab.bring_game_forward = lambda *a: None
        tab._build_info = lambda: (BUILD, None)
        tab._launch = lambda env: Game()
        tab.server_var.set(server.addr)
        tab.name_var.set("J\u00f6rn")                   # the lobby takes A to Z only: said here, before any connection
        tab.do_login("guest")
        rule = t("Name: 2 to 16 characters: A-Z, a-z, 0-9, single spaces or _-.[]()!?")
        if tab.client is not None or tab.status_var.get() != rule:
            errors.append(("name", "missing: " + rule, tab.status_var.get()))
        tab.name_var.set("Eins")
        tab.do_login("guest")
        pump(lambda: tab.client is not None and tab.client.me is not None, what="the login")
        other = client(server, "Spieler_Zwei", auto_ready=True)

        def match():
            """Challenge, accept, both games started."""
            pump(lambda: len(tab.tv_players.get_children()) >= 2, what="the player list")
            me = tab.client.me["id"]
            other.send_challenge(me)
            pump(lambda: tab.challenge is not None, what="the challenge")
            tab._answer(True)
            expect(other, "match_start", 20)
            pump(lambda: tab.driver is not None and tab.driver.ticket is not None and tab.driver.game_running(),
                 what="the match")

        look("lobby")
        entry = next(w for w in wc.descendants(tab.view.box) if w.winfo_class() == "TEntry"
                     and str(w.cget("textvariable")) == str(tab.chat_var)) if not size else None
        if entry and entry.winfo_width() < 150:
            errors.append(("lobby", "chat input %d px wide" % entry.winfo_width()))
        match()
        rest(1.5)
        expect_text(t("The match is loading. The game window shows it; keep it open."), "loading")
        expect_text(t("Estimated"), "loading")
        look("loading")
        frames = t("{count} frames  ({ms} ms)", count=2, ms="33")
        for netcode, name in (("Input delay", "delay"), ("Rollback", "rollback")):
            says(dict(netcode=name, delay=2))
            netcode = t("Netcode: {netcode}", netcode=t(netcode))
            pump(lambda: netcode in shown(), what="the netcode")
            expect_text(frames, "the game's delay")
        said = [tab.status_var.get()]                   # the status line follows the match
        tab.driver.note("game_state", state="fight", match=tab.driver.ticket.match_id)
        rest(1.5)
        said.append(tab.status_var.get())
        if said != [t("The match is loading. The game window shows it; keep it open."), t("The match is running.")]:
            errors.append(("status", "the status line during a match", said))
        look("fight")
        other.report_result(None, None, source="quit", reason="quit")
        pump(lambda: tab.rematch_bar is not None, what="the result")
        rest()
        line = t("Your opponent left the match.") + " " + t("The match does not count.")
        expect_text(line, "left")
        expect_text(netcode + "  ·  " + t("Input delay: {frames}", frames=frames), "left")
        if not any(text.startswith(t("Rematch possible for {seconds} s.", seconds="\0").split("\0")[0])
                   for text in shown()):
            errors.append(("left", "no seconds left for a rematch", shown()))
        look("left")
        if size:
            raise EnoughSeen
        if tab.rematch_until is None:
            raise AssertionError("this PC is too slow for the test: the time for a rematch is over already")
        tab._rematch(True)
        rest()
        look("offered", minimum=False)
        pump(lambda: tab.rematch_until is None, WINDOW + 5, "the end of the offer")
        rest()
        expect_text(t("{opp} did not answer in time. The rematch offer has run out.", opp="Spieler_Zwei"), "expired")
        if button(t("Rematch {name}", name="Spieler_Zwei")):
            errors.append(("expired", "the rematch button is still there"))
        look("expired")
        # nobody asks for a rematch: the buttons go by themselves
        tab.view.dismiss_result()
        match()
        other.report_result(None, None, source="quit", reason="quit")
        pump(lambda: tab.rematch_bar is not None, what="the second result")
        pump(lambda: tab.rematch_until is None, WINDOW + 5, "the end of the question")
        rest()
        expect_text(t("The time for a rematch has run out."), "unasked")
        if button(t("Rematch {name}", name="Spieler_Zwei")):
            errors.append(("unasked", "the rematch button is still there"))
        look("unasked", minimum=False)
        # the other ways a match ends early: the same card, the server's words
        for reason, blame, status, name in (("disconnect", "opponent", "void", "lost"), ("early_quit", "you", "void", "closed"),
                                            ("connection", None, "void", "broken"), ("quit", "opponent", "forfeit", "win")):
            slot = tab.driver.session_ticket.slot
            winner = (slot if blame == "opponent" else 1 - slot) if status == "forfeit" else None
            last = dict(tab.last_result, reason=reason, blame=blame, status=status, winner=winner, score=None)
            tab.on_event(last)
            tab.on_event({"t": "set_end", "reason": "decided", "by": None, "casual": True, "rated": False, "first_to": 1,
                          "wins_needed": 1, "status": "void", "outcome_reason": reason, "blame": blame, "result": None,
                          "wins": [0, 0], "games": 1, "best_of": 1, "rating": None})
            rest()
            look(name)
            tab._rematch_time(None)
    except EnoughSeen:
        pass
    except Exception:
        errors.append(("run", traceback.format_exc()))
    finally:
        for step in (lambda: other and other.close(), app.on_close, server.stop):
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
        return child_main(*sys.argv[2:6])
    from concurrent.futures import ThreadPoolExecutor
    import hidden_desktop
    import window_check as wc
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--games", default="t5ps2,tag1")
    ap.add_argument("--langs", default=",".join(wc.LANGS))
    ap.add_argument("--screens", default="")
    ap.add_argument("--jobs", type=int, default=2)
    a = ap.parse_args()
    out = a.out.resolve()

    def one(run):
        tag = "-".join(filter(None, run)).replace("@", "-")
        (out / "results" / (tag + ".json")).unlink(missing_ok=True)
        code = hidden_desktop.run([sys.executable, "-B", str(Path(__file__).resolve()), "--child", *run[:2], str(out), run[2]],
                                  log=str(out / "logs" / (tag + ".txt")), env=wc.sandbox_env(out / tag, run[0]),
                                  cwd=str(ROOT), timeout=420, name="ps2l-match-%d-%s" % (os.getpid(), tag))
        try:
            errors = json.loads((out / "results" / (tag + ".json")).read_text("utf-8"))
        except (OSError, ValueError):
            errors = [("no result", "exit %d, see logs/%s.txt" % (code, tag))]
        return tag, code, errors

    bad = 0
    runs = [(g, lang, s) for g in a.games.split(",") for lang in a.langs.split(",") for s in a.screens.split(",")]
    with ThreadPoolExecutor(max(1, min(3, a.jobs))) as pool:
        for tag, code, errors in pool.map(one, runs):
            bad += bool(code or errors)
            print("%-28s %s" % (tag, "ok" if not (code or errors) else "PROBLEMS (exit %d)" % code), flush=True)
            for error in errors[:8]:
                print("    ", json.dumps(error, ensure_ascii=False)[:900])
    print("match pages: %d of %d runs ok" % (len(runs) - bad, len(runs)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
