# SPDX-License-Identifier: GPL-3.0-or-later
"""One player of an online test: this folder's real launcher, driven like a player would drive it.

    <player folder>\\python\\python.exe -B devtools/online/player.py <player folder> <control folder>

The launcher window (ps2_launcher.pyw: App) is created from the player's own folder and never shown; its Play online
page is opened and its own buttons are pressed (Guest, Quick match, Accept, Rematch, Next game, Leave). The lobby client,
the match driver and the start of the game are the launcher's own code. Only three things are test equipment:
the window stays hidden, the game gets a few extra variables through the launcher's `start_lobby_game` hook (scripted
pad, window off the screen, picture at a frame, the test's line proxy) and every step is written to events.jsonl.

The test (devtools/online/run.py) writes numbered commands into <control folder>/in and reads the answers from
<control folder>/out. Nothing but 127.0.0.1 is ever contacted: every other address raises.
"""
import importlib.machinery
import importlib.util
import json
import os
import subprocess
import sys
import threading
import time
import traceback

ROOT = os.path.abspath(sys.argv[1])
CTL = os.path.abspath(sys.argv[2])
EVENTS = os.path.join(CTL, "events.jsonl")
os.makedirs(os.path.join(CTL, "in"), exist_ok=True)
os.makedirs(os.path.join(CTL, "out"), exist_ok=True)
_lock = threading.Lock()


def log(kind, **kw):
    line = json.dumps(dict(t=round(time.time(), 3), kind=kind, **kw), default=str)
    with _lock, open(EVENTS, "a", encoding="utf-8") as f:
        f.write(line + "\n")


def audit(event, args):
    if event in ("socket.connect", "socket.sendto", "socket.getaddrinfo", "socket.gethostbyname"):
        address = args[1] if event in ("socket.connect", "socket.sendto") else args[0]
        host = address[0] if isinstance(address, tuple) else address
        if host not in ("127.0.0.1", "localhost", None, "", b"127.0.0.1"):
            log("blocked_address", event=event, host=str(host)[:60])
            raise OSError("online test: only 127.0.0.1 may be contacted")


sys.addaudithook(audit)
os.chdir(ROOT)
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(ROOT, "launcher"))
import tkinter as tk                                    # noqa: E402
from tkinter import messagebox                          # noqa: E402

# The window is never shown and never asks.
_tk_init, _top_init = tk.Tk.__init__, tk.Toplevel.__init__


def _hidden_tk(self, *a, **kw):
    _tk_init(self, *a, **kw)
    self.withdraw()


def _hidden_top(self, *a, **kw):
    _top_init(self, *a, **kw)
    self.withdraw()


tk.Tk.__init__, tk.Toplevel.__init__ = _hidden_tk, _hidden_top
tk.Wm.wm_deiconify = tk.Wm.deiconify = lambda self: None
for _name in ("showinfo", "showwarning", "showerror"):
    setattr(messagebox, _name, lambda *a, _n=_name, **kw: log("dialog", box=_n, text=[str(x)[:300] for x in a]))
for _name in ("askyesno", "askokcancel", "askretrycancel", "askquestion"):
    setattr(messagebox, _name, lambda *a, _n=_name, **kw: log("dialog", box=_n, text=[str(x)[:300] for x in a]) or False)

loader = importlib.machinery.SourceFileLoader("ps2_launcher", os.path.join(ROOT, "launcher", "ps2_launcher.pyw"))
L = importlib.util.module_from_spec(importlib.util.spec_from_loader("ps2_launcher", loader))
sys.modules["ps2_launcher"] = L
loader.exec_module(L)
core = L.core
import ps2_online                                       # noqa: E402

STATE = {"extra": {}, "shot": None, "games": [], "pad": None, "errors": []}

# The launcher removes a match's folder once its result is sent. The test keeps a copy: the result file, the status,
# both hash logs, the net log and the game's own output.
import shutil                                           # noqa: E402
import tempfile                                         # noqa: E402
_cleanup = tempfile.TemporaryDirectory.cleanup


def keep_then_cleanup(self):
    name = os.path.basename(self.name)
    if name.startswith("match-") and os.path.isdir(self.name):
        dest = os.path.join(CTL, "runs", name)
        try:
            shutil.copytree(self.name, dest, dirs_exist_ok=True)
            if os.path.isfile(core.LAST_RUN_LOG):
                shutil.copyfile(core.LAST_RUN_LOG, os.path.join(dest, "last_run.log"))
            with open(os.path.join(dest, "copied.txt"), "w") as f:
                f.write(str(time.time()))
            log("kept", run=dest)
        except OSError as error:
            log("keep_failed", run=dest, error=str(error))
    return _cleanup(self)


tempfile.TemporaryDirectory.cleanup = keep_then_cleanup


class TestGame(ps2_online.LobbyGame):
    """The launcher's own game start; the test adds a picture at one frame to the command line."""

    def command(self):
        cmd = super().command()
        shot = STATE.get("shot")
        if shot:
            cmd += ["--shot", shot["path"], "--shot-frame", str(int(shot["frame"]))]
        return cmd


def pad_script(role, style, path):
    """Scripted pad of this PC's own player (PS2G_PAD_FAKE). The game's frame decides, so a run repeats exactly.
    P1 stands on the left: `forward` is right for the host, left for the joiner."""
    forward, back = ("DRIGHT", "DLEFT") if role == "host" else ("DLEFT", "DRIGHT")
    out = ["t0 pad0 connect"]
    kind = style.get("kind", "attack")
    period = int(style.get("period", 26))
    first = int(style.get("first", 100))
    for n in range(first, 40000, period):
        if kind == "attack":            # walk up and kick low: a standing fighter guards high and middle by himself
            out.append(f"f{n} pad0 press {forward} 10")
            out.append(f"f{n + 12} pad0 press DDOWN+B 4")
        elif kind == "punch":           # jabs and a step: presses buttons, hits less
            out.append(f"f{n} pad0 press X 3")
            out.append(f"f{n + 8} pad0 press Y 3")
            out.append(f"f{n + 16} pad0 press {back if (n // period) % 4 == 3 else forward} 6")
        elif kind == "mixed":           # kicks, throws a low one in now and then
            out.append(f"f{n} pad0 press {forward} 8")
            out.append(f"f{n + 9} pad0 press {'DDOWN+B' if (n // period) % 3 else 'A'} 4")
            out.append(f"f{n + 16} pad0 press Y 3")
        elif kind == "idle":
            break
    with open(path, "w", encoding="ascii") as f:
        f.write("\n".join(out) + "\n")


def start_lobby_game(env):
    """app.start_lobby_game: what ps2_online._launch calls instead of LobbyGame(...).start_match(env)."""
    env = dict(env)
    extra = dict(STATE["extra"])
    role = "host" if env.get("PS2G_NET", "").startswith("host:") else "join"
    proxy = extra.pop("_proxy", None)
    if proxy:                           # the test's line: every game packet goes through the proxy of the host's side
        if role == "host":
            env["PS2G_NET_PEER"] = "127.0.0.1:%d" % proxy["back"]
        else:
            env["PS2G_NET"] = "join:127.0.0.1:%d" % proxy["peer_listen"]
    style = extra.pop("_pad", None) or STATE.get("pad") or {"kind": "attack"}
    run_dir = env.get("PS2G_CTL_DIR") or CTL
    pad = os.path.join(run_dir, "pad_script.txt")
    pad_script(role, style, pad)
    env.update(PS2G_PAD_FAKE=pad, PS2G_WINDOW_POS="-12000,-12000", PS2G_WINDOW_SIZE="640x480", PS2G_NO_DIALOGS="1",
               SDL_AUDIO_DRIVER="dummy")
    env.update({k: str(v) for k, v in extra.items()})
    shown = {k: v for k, v in env.items() if k != "PS2G_NET_KEY"}
    game = TestGame(app.settings).start_match(env)
    STATE["games"].append(dict(pid=game.proc.pid, run_dir=run_dir, role=role, match=env.get("PS2G_NET_MATCH"), env=shown,
                               started=time.time(), log=core.LAST_RUN_LOG))
    log("game_start", pid=game.proc.pid, role=role, env=shown, run_dir=run_dir)
    return game


app = L.App()
app.report_callback_exception = lambda kind, value, tb: (STATE["errors"].append(str(value)),
                                                         log("tk_error", error=str(value),
                                                             trace="".join(traceback.format_exception(kind, value, tb))[-1500:]))
app.start_lobby_game = start_lobby_game
app.first_start_hint = lambda: None
app._show_lobby(None)
tab = app.online
if not tab:
    log("fatal", text="the Play online page did not open")
    sys.exit(3)
tab.bring_forward = tab.bring_game_forward = lambda *a, **kw: None
tab.ask_string = lambda *a, **kw: None
tab.ask_yes_no = lambda *a, **kw: False

# every event of the lobby client, every note of the match driver and every line the player would read
_on_event, _on_driver, _status = tab.on_event, tab.on_driver, tab.status
_last = {"status": None, "bar": None}


def on_event(ev):
    brief = {k: v for k, v in ev.items() if k not in ("ticket", "players", "rooms", "key")}
    if ev.get("t") not in ("lobby_state", "chat", "pong", "lobby", "lobby_delta"):
        log("event", ev=brief)
    return _on_event(ev)


def on_driver(note):
    log("driver", note=note)
    return _on_driver(note)


def status(text, error=False):
    log("status", text=str(text), error=bool(error))
    return _status(text, error=error)


tab.on_event, tab.on_driver, tab.status = on_event, on_driver, status


def bar():
    try:
        return tab.bar_text.get() if tab.bar_spec else ""
    except tk.TclError:
        return ""


def buttons():
    return [label for _b, label, _pad in tab.bar_spec]


def snapshot():
    me = tab.client.me if tab.client else None
    game = app.game
    d = tab.driver
    return {"logged_in": bool(me), "me": {k: me.get(k) for k in ("name", "status", "guest", "rating")} if me else None,
            "status": tab.status_var.get(), "bar": bar(), "buttons": buttons(), "match": tab.match_var.get(),
            "game_running": bool(game and game.running()), "game_pid": game.proc.pid if game and game.proc else None,
            "ticket": bool(d and d.ticket), "driver_state": getattr(d, "game_state", None) if d else None,
            "result": tab.last_result, "queue_pending": tab._queue_pending, "games": len(STATE["games"]),
            "errors": STATE["errors"][-3:], "busy": tab.busy() if tab.client else False}


def press(label):
    for button, text, _pad in list(tab.bar_spec):
        if text.startswith(label):
            log("press", label=text, bar=bar())
            button.invoke()
            return text
    return None


def do(cmd):
    """One command of the test. Returns (answer, done): not done = try again at the next tick (until its timeout)."""
    what = cmd["do"]
    if what == "state":
        return snapshot(), True
    if what == "set":                       # launcher settings, as the Settings page stores them
        app.settings.update(cmd["values"])
        app.save()
        return {"settings": {k: app.settings.get(k) for k in cmd["values"]}}, True
    if what == "labels":                    # every text the window shows
        texts, todo = [], [app]
        while todo:
            w = todo.pop()
            todo += w.winfo_children()
            if w is not app and not w.winfo_manager():
                continue
            try:
                texts.append(str(w.cget("text")))
            except tk.TclError:
                pass
        return {"labels": [x for x in texts if x]}, True
    if what == "env":                       # extra variables for the games started from now on
        STATE["extra"] = dict(cmd.get("values") or {})
        STATE["shot"] = cmd.get("shot")
        STATE["pad"] = cmd.get("pad")
        return {}, True
    if what == "login":
        if tab.client and tab.client.me:
            return {"name": tab.client.me["name"]}, True
        if not cmd.get("_sent"):
            cmd["_sent"] = True
            tab.server_var.set(cmd["server"])
            tab.name_var.set(cmd["name"])
            press_named = getattr(tab, "b_guest", None)
            log("press", label="Guest", server=cmd["server"])
            if press_named is not None and str(press_named.cget("state")) != "disabled":
                press_named.invoke()
            else:
                tab.do_login("guest")
        return None, False
    if what == "pick":                      # what the fighter grid does when a tile is chosen
        key = cmd["fighter"]
        if not tab.table.valid_team(key):
            return {"error": "no such fighter " + key}, True
        tab.selection = key
        tab.cfg["costumes"] = [int(cmd.get("costume", tab.table.costume_choices(k)[0])) for k in key.split("+")]
        tab.char_var.set(" + ".join(tab.table.fighter_name(k) for k in key.split("+")))
        tab.on_char()
        return {"fighter": tab._char_key(), "name": tab.char_var.get()}, True
    if what == "queue":
        if not cmd.get("_sent"):
            mode = cmd.get("mode", "quick")
            button = tab.actions.get(mode)
            if button is None or str(button.cget("state")) == "disabled" or tab._queue_pending:
                return None, False
            cmd["_sent"] = True
            log("press", label="search " + mode)
            button.invoke()
            return None, False
        me = tab.client.me if tab.client else None
        return ({"status": me.get("status")}, True) if me and (me.get("status") in ("queue", "match", "playing")
                                                               or tab.match) else (None, False)
    if what == "press":                     # a button of the question bar, by the start of its English label
        text = press(cmd["label"])
        return ({"label": text}, True) if text else (None, False)
    if what == "wait":
        s = snapshot()
        kind = cmd["for"]
        if kind == "result":
            r = tab.last_result
            if r is not None and r.get("match") == cmd["match"]:
                return {"result": r, "status": s["status"], "bar": s["bar"], "buttons": s["buttons"]}, True
        elif kind == "button":
            if any(b.startswith(cmd["label"]) for b in s["buttons"]):
                return {"bar": s["bar"], "buttons": s["buttons"]}, True
        elif kind == "game":
            if len(STATE["games"]) > int(cmd.get("after", 0)) and s["game_running"]:
                return STATE["games"][-1], True
        elif kind == "no_game":
            if not s["game_running"]:
                return s, True
        elif kind == "idle":                # back in the lobby, free to search again
            me = s["me"] or {}
            if s["logged_in"] and me.get("status") == "idle" and not s["game_running"] and not s["ticket"] \
                    and not tab.match and not s["queue_pending"]:
                return s, True
        elif kind == "status":
            if cmd["text"].lower() in s["status"].lower():
                return s, True
        return None, False
    if what == "players":                   # the Players list as this player reads it (name, status column)
        tv = tab.tv_players
        rows = []
        for item in tv.get_children():
            values = tv.item(item, "values")
            rows.append([str(v) for v in values][:6])
        return rows, True
    if what == "stop_search":
        button = tab.actions.get("cancel")
        if button is not None and str(button.cget("state")) == "normal":
            log("press", label="Stop searching")
            button.invoke()
        return {}, True
    if what == "logout":
        tab.do_logout(prompt=False)
        return {}, True
    if what == "quit":
        return {}, True
    return {"error": "unknown command"}, True


pending = []
seen = set()
closing = {"at": None}


def tick():
    try:
        b, s = bar(), tab.status_var.get()
        if b != _last["bar"]:
            _last["bar"] = b
            log("bar", text=b, buttons=buttons())
        for name in sorted(os.listdir(os.path.join(CTL, "in"))):
            if name.endswith(".json") and name not in seen:
                seen.add(name)
                with open(os.path.join(CTL, "in", name), encoding="utf-8") as f:
                    cmd = json.load(f)
                cmd["_name"], cmd["_until"] = name, time.monotonic() + float(cmd.get("timeout", 30))
                log("command", cmd={k: v for k, v in cmd.items() if not k.startswith("_")})
                pending.append(cmd)
        for cmd in list(pending):
            try:
                answer, done = do(cmd)
            except Exception as error:      # the test must see it, not hang
                answer, done = {"error": "%s: %s" % (type(error).__name__, error),
                                "trace": traceback.format_exc()[-1500:]}, True
            if not done and time.monotonic() > cmd["_until"]:
                answer, done = {"timeout": True, "state": snapshot()}, True
            if done:
                pending.remove(cmd)
                tmp = os.path.join(CTL, "out", cmd["_name"] + ".part")
                with open(tmp, "w", encoding="utf-8") as f:
                    json.dump({"do": cmd["do"], "answer": answer, "t": time.time()}, f, default=str)
                os.replace(tmp, os.path.join(CTL, "out", cmd["_name"]))
                log("answer", name=cmd["_name"], do=cmd["do"], answer=answer)
                if cmd["do"] == "quit":
                    closing["at"] = time.monotonic()
    except Exception:
        log("tick_error", trace=traceback.format_exc()[-1500:])
    if closing["at"] is not None:
        try:
            app.on_close()
        except Exception:
            log("close_error", trace=traceback.format_exc()[-1500:])
        if app.game and app.game.running():
            app.game.stop()
        try:
            app.destroy()
        except tk.TclError:
            pass
        return
    app.after(50, tick)


log("ready", root=ROOT, game=L.P.id, build=core.build_id(), built=core.game_built(),
    problems=[k for k, _ in core.play_problems(app.settings)], pid=os.getpid())
app.after(50, tick)
app.mainloop()
log("closed")
