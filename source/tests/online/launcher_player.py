# SPDX-License-Identifier: GPL-3.0-or-later
"""One player of an online test: the launcher's real Play online page in a window that is never shown.

    <player folder>\\python\\python.exe -I -B launcher_player.py --root <player folder> --home <scratch folder>
        --server 127.0.0.1:<port> --name <guest name> --out <folder> --iso <disc image> [--proxy 127.0.0.1:<port>]

What runs is the player's own copy of the launcher (<root>\\launcher: ps2_online.OnlineTab, its MatchDriver and
LobbyGame) and of the lobby client (<root>\\lobby\\ps2lobby), with the player's own settings.json and a user folder of
its own (--home). The test presses what a player presses: commands arrive as JSON lines on stdin, everything the
player would read (status line, question bar, lobby events, what the game does) leaves as JSON lines on stdout.

Only three things are not the player's: the game gets a scripted pad (PS2G_PAD_FAKE), a window off the screen and
pictures at given frames (PS2G_TEST_SHOTS); with --proxy the two games talk through the test's bad line.
Nothing leaves 127.0.0.1: every other address is refused before a socket sees it.
"""
import argparse
import json
import os
import queue
import shutil
import socket
import sys
import threading
import time
from pathlib import Path
from types import SimpleNamespace


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--root", required=True)
    p.add_argument("--home", required=True)
    p.add_argument("--server", required=True)
    p.add_argument("--name", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--iso", required=True)
    p.add_argument("--game", default="tag1")
    p.add_argument("--proxy", help="the test's line service (tests/online/launcher_pair.py)")
    a = p.parse_args()
    import faulthandler
    faulthandler.dump_traceback_later(45, repeat=True)      # a page that does not come up says where it waits (stderr)
    root, home, out = (Path(x).resolve() for x in (a.root, a.home, a.out))
    for folder in (home, out):
        folder.mkdir(parents=True, exist_ok=True)
    (home / "appdata" / "local").mkdir(parents=True, exist_ok=True)      # the graphics driver keeps its compiled shaders here only if it exists
    for var in ("APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "HOME", "USERPROFILE", "XDG_CONFIG_HOME", "XDG_DATA_HOME"):
        os.environ[var] = str(home)
    for name in list(os.environ):
        if name.startswith(("PS2G_", "PS2L_", "T5_", "T5L_", "COREGS_", "RECOMPLAUNCHER")):
            del os.environ[name]
    os.environ.update(PS2L_GAME=a.game, T5_NET_BIND="127.0.0.1", PS2G_NET_BIND="127.0.0.1", PS2G_WINDOW_BACKGROUND="1",
                      T5_FW_CHECK="0", T5_PAD_NAV="0", T5_NOTIFY="0", T5_PORTMAP="0", PYTHONDONTWRITEBYTECODE="1")
    sys.path[:0] = [str(root / "launcher")]
    lock = threading.Lock()

    def emit(_ev, **kw):
        line = json.dumps(dict(kw, ev=_ev, t=round(time.time(), 3)), default=str, ensure_ascii=True)
        with lock:
            sys.stdout.write(line + "\n")
            sys.stdout.flush()

    def audit(event, args):
        if event in ("socket.connect", "socket.sendto", "socket.getaddrinfo", "socket.gethostbyname"):
            addr = args[1] if event in ("socket.connect", "socket.sendto") else args[0]
            host = addr[0] if isinstance(addr, tuple) else addr
            if host not in ("127.0.0.1", "localhost", None, "", b"127.0.0.1"):
                raise OSError("this test stays on 127.0.0.1")
    sys.addaudithook(audit)

    import tkinter as tk
    from tkinter import ttk
    tk.Wm.wm_deiconify = tk.Wm.deiconify = lambda self: None
    import ps2_online as ui
    core = ui.core
    assert Path(core.ROOT).resolve() == root and ui.P.id == a.game and ui.lobbylink.NAME == "ps2lobby", "wrong folder"
    assert Path(ui.lobbylink.FOLDER).resolve() == root / "lobby", "the lobby client is not the folder's own"

    settings = core.load_settings()
    settings.update(iso=a.iso, sound=False, vsync=False, resolution="native")
    core.save_settings(settings)
    import graphics_ready
    graphics = graphics_ready.Preparation(lambda percent, code: code is not None and emit("prepared", code=code))
    app = SimpleNamespace(settings=settings, game=None,
                          prepare_graphics=lambda again=False: graphics.start(settings, again))
    game_env = {"PS2G_NO_DIALOGS": "1", "PS2G_WINDOW_POS": "-12000,-12000", "PS2G_WINDOW_SIZE": "640x480",
                "SDL_AUDIO_DRIVER": "dummy"}
    games = []          # one entry per start of the game: {"n", "game", "dir", "match", "phase", ...}

    def line(env):
        """With --proxy: the opponent's game is reached through the test's line (delay, loss, a pulled cable)."""
        if not a.proxy or env.get("PS2G_NET_PATH") == "relay":
            return {}
        host = env["PS2G_NET"].startswith("host:")
        host_port = int(env["PS2G_NET"].split(":")[-1])
        ask = {"match": env.get("PS2G_NET_MATCH"), "role": "host" if host else "join", "host_port": host_port}
        with socket.create_connection(("127.0.0.1", int(a.proxy.split(":")[1])), timeout=5) as s:
            s.sendall((json.dumps(ask) + "\n").encode())
            reply = json.loads(s.makefile().readline() or "{}")
        if not reply.get("peer"):
            return {}
        return {"PS2G_NET_PEER": reply["peer"]} if host else {"PS2G_NET": "join:" + reply["peer"]}

    def start_lobby_game(env):
        n = len(games) + 1
        shots = out / f"shots{n}"
        shots.mkdir(exist_ok=True)
        extra = dict(env)
        extra.update(game_env)
        extra.update(line(env))
        extra["PS2G_TEST_SHOTS"] = str(shots)
        game = ui.LobbyGame(app.settings).start_match(extra)
        shown = {k: v for k, v in sorted(extra.items()) if k.startswith("PS2G_") and k != "PS2G_NET_KEY"}
        games.append({"n": n, "game": game, "match": env.get("PS2G_NET_MATCH"), "dir": env.get("PS2G_CTL_DIR"),
                      "phase": None, "over": False})
        emit("game_start", n=n, pid=game.proc.pid, env=shown)
        return game
    app.start_lobby_game = start_lobby_game

    rootw = tk.Tk()
    rootw.withdraw()
    errors = []

    def tk_error(kind, value, tb):
        import traceback
        errors.append(str(value))
        emit("tk_error", text="".join(traceback.format_exception(kind, value, tb))[-1500:])
    rootw.report_callback_exception = tk_error
    nb = ttk.Notebook(rootw)
    panel = ttk.Frame(nb)
    nb.add(panel, text="Online")
    tab = ui.OnlineTab(panel, app)
    tab.bring_forward = tab.bring_game_forward = lambda *_: None
    tab.ask_string = lambda *x, **kw: None
    tab.ask_yes_no = lambda *x, **kw: True
    tab.server_var.set(a.server)
    tab.name_var.set(a.name)

    # everything the player reads
    status0, bar0, hide0, event0, driver0 = tab.status, tab.show_bar, tab.hide_bar, tab.on_event, tab.on_driver

    def status(text, error=False):
        status0(text, error)
        emit("status", text=tab.status_var.get(), error=bool(error))

    def show_bar(text, buttons):
        bar0(text, buttons)
        emit("bar", text=text, buttons=[b[0] for b in buttons])

    def hide_bar():
        if tab.bar_spec:
            emit("bar", text="", buttons=[])
        hide0()

    def brief(ev):
        d = {}
        for k, v in ev.items():
            if k == "ticket" and v is not None:
                d["ticket"] = {n: getattr(v, n, None) for n in ("role", "slot", "fight", "names", "chars", "costumes",
                               "stage", "rounds", "path", "rtt_ms", "delay", "input_delay", "build", "timeout")}
            elif k not in ("key", "token", "candidates", "players", "rooms", "relay_token", "bind"):
                d[k] = v
        return d

    def on_event(ev):
        if ev.get("t") not in ("lobby_state", "pong", "chat_history"):
            emit("lobby", **{{"t": "kind", "ev": "event"}.get(k, k): v for k, v in brief(ev).items()})
        event0(ev)

    def on_driver(n):
        emit("driver", **{{"kind": "note", "t": "time", "ev": "event"}.get(k, k): v for k, v in n.items()})
        driver0(n)
    tab.status, tab.show_bar, tab.hide_bar, tab.on_event, tab.on_driver = status, show_bar, hide_bar, on_event, on_driver

    def keep_files(g):
        """The match's own files (result, hashes, net log): the launcher removes its folder when the game is over."""
        keep = out / f"game{g['n']}"
        keep.mkdir(exist_ok=True)
        try:
            for f in Path(g["dir"]).iterdir():
                if f.is_file() and f.stat().st_size < 8 << 20:
                    shutil.copyfile(f, keep / f.name)
        except OSError:
            pass
        return keep

    def watch_games():
        for g in games:
            if g["over"]:
                continue
            try:
                st = json.loads((Path(g["dir"]) / "status.json").read_text(encoding="utf-8"))
            except (OSError, ValueError, TypeError):
                st = None
            if isinstance(st, dict) and st.get("phase") != g["phase"]:
                g["phase"] = st.get("phase")
                emit("game_phase", n=g["n"], phase=st.get("phase"), frame=st.get("frame"), wins=st.get("wins"),
                     ping=st.get("ping"), error=st.get("error"))
            if g.get("kept", 0) < 3 and time.monotonic() >= g.get("keep_at", 0) and (Path(g["dir"]) / "ps2_result.json").exists():
                keep_files(g)                 # at once, and again a little later: the logs are closed after the result
                g["kept"] = g.get("kept", 0) + 1
                g["keep_at"] = time.monotonic() + 1.5
            if not g["game"].running():
                g["over"] = True
                keep = keep_files(g)
                result = None
                try:
                    result = json.loads((keep / "ps2_result.json").read_text(encoding="utf-8"))
                except (OSError, ValueError):
                    pass
                try:
                    shutil.copyfile(core.LAST_RUN_LOG, keep / "game.log")
                    perf = [x for x in (keep / "game.log").read_text(encoding="utf-8", errors="replace").splitlines()
                            if x.startswith("[fight-perf]")]
                except OSError:
                    perf = []
                code = g["game"].proc.returncode
                emit("game_exit", n=g["n"], code=None if code is None else code & 0xFFFFFFFF,
                     stopped_by_launcher=bool(g["game"].stopped_by_user), result=result, perf=perf)

    def game_window(pid):
        """(user32, the game's windows, every top-level window of the process as (handle, class, title, visible))"""
        import ctypes
        from ctypes import wintypes
        user = ctypes.WinDLL("user32", use_last_error=True)
        found, every = [], []

        @ctypes.WINFUNCTYPE(wintypes.BOOL, ctypes.c_void_p, ctypes.c_void_p)
        def each(hwnd, _):
            owner = wintypes.DWORD()
            user.GetWindowThreadProcessId(ctypes.c_void_p(hwnd), ctypes.byref(owner))
            if owner.value == pid:
                title, kind = ctypes.create_unicode_buffer(200), ctypes.create_unicode_buffer(200)
                user.GetWindowTextW(ctypes.c_void_p(hwnd), title, 200)
                user.GetClassNameW(ctypes.c_void_p(hwnd), kind, 200)
                shown = bool(user.IsWindowVisible(ctypes.c_void_p(hwnd)))
                every.append((hwnd, kind.value, title.value, shown))
                if shown and kind.value == "SDL_app":       # (it has an owner: SDL's own hidden window)
                    found.append(hwnd)
            return True
        user.EnumWindows(each, None)
        return user, found, every

    def players():
        rows = []
        for item in tab.tv_players.get_children():
            v = tab.tv_players.item(item, "values")
            rows.append({"name": v[0], "status": v[5]})
        return rows

    def do(cmd):
        what = cmd.get("do")
        if what == "login":
            tab.do_login("guest")
        elif what == "pick":
            for key in cmd["team"]:
                if not tab.charsel.is_open():
                    tab.charsel.open()
                tile = next(((k, n) for k, n, _b in tab.charsel.tiles if k == key), None)
                if tile is None:
                    return emit("problem", text=f"no tile for {key}")
                tab.charsel.pick(*tile)
            emit("picked", team=tab._char_key(), shown=tab.char_var.get())
        elif what == "queue":
            tab.do_queue(cmd.get("mode", "quick"))
        elif what == "press":
            want = cmd["label"]
            for button, label, _pad in tab.bar_spec:
                if label == want or label.startswith(want):
                    emit("pressed", label=label)
                    button.invoke()
                    return
            emit("problem", text=f"no button {want!r}", bar=tab.bar_text.get(), buttons=[b[1] for b in tab.bar_spec])
        elif what == "action":                   # a button of the lobby page itself (quick, ranked, ...)
            tab.actions[cmd["name"]].invoke()
        elif what == "env":
            for k, v in cmd["set"].items():
                if v is None:
                    game_env.pop(k, None)
                else:
                    game_env[k] = str(v)
        elif what == "setting":
            app.settings[cmd["key"]] = cmd["value"]
            core.save_settings(app.settings)
        elif what == "close_window":             # the player clicks the X of the game's window
            import ctypes
            g = games[-1] if games else None
            windows, every = [], []
            if g and g["game"].running():
                user, windows, every = game_window(g["game"].proc.pid)
                for hwnd in windows:
                    user.PostMessageW(ctypes.c_void_p(hwnd), 0x0010, 0, 0)
            emit("window_closed", n=g and g["n"], windows=len(windows), seen=[w[1:] for w in every])
        elif what == "kill_game":                # the game dies (crash, task manager, power)
            g = games[-1] if games else None
            if g and g["game"].running():
                g["game"].proc.kill()
                emit("game_killed", n=g["n"])
        elif what == "state":
            me = tab.client.me if tab.client else None
            emit("state", tag=cmd.get("tag"), status=tab.status_var.get(), bar=tab.bar_text.get() if tab.bar_spec else "",
                 buttons=[b[1] for b in tab.bar_spec], me=me and {k: me.get(k) for k in ("name", "status", "guest")},
                 match=tab.match_var.get(), busy=bool(tab.busy()), players=players(),
                 game_running=bool(app.game and app.game.running()), build=core.build_id(),
                 actions={k: str(b.cget("state")) for k, b in tab.actions.items()}, errors=errors[-3:])
        elif what == "logout":
            tab.do_logout(prompt=False)
        elif what == "quit":
            return True
        else:
            emit("problem", text=f"unknown command {what!r}")

    commands = queue.Queue()

    def read():
        for raw in sys.stdin:
            raw = raw.strip()
            if raw:
                try:
                    commands.put(json.loads(raw))
                except ValueError:
                    emit("problem", text="bad command line")
        commands.put({"do": "quit"})
    threading.Thread(target=read, daemon=True).start()
    emit("ready", name=a.name, build=core.build_id(), root=str(root), problems=core.play_problems(settings),
         python=sys.executable)
    faulthandler.cancel_dump_traceback_later()
    try:
        done = False
        while not done:
            rootw.update()
            watch_games()
            try:
                while True:
                    if do(commands.get_nowait()):
                        done = True
                        break
            except queue.Empty:
                pass
            time.sleep(0.02)
    finally:
        try:
            tab.on_close()
        except Exception as e:            # noqa: BLE001
            emit("problem", text=f"on_close: {e}")
        for g in games:
            if g["game"].running():
                g["game"].stop()
        watch_games()
        try:
            rootw.destroy()
        except tk.TclError:
            pass
        emit("closed")


if __name__ == "__main__":
    main()
