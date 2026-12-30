# SPDX-License-Identifier: GPL-3.0-or-later
"""Two players, two player folders, one local lobby: an online match the way players have it.

    python -B tests/online/launcher_pair.py --game tag1 --a <player folder A> --b <player folder B> --iso <disc image>
        --out <new folder> --plan <step>[,<step>...] [--old <player folder with an older build>] [--rollback]

Starts the lobby server of this checkout on 127.0.0.1 (own ports, own database file in --out) and one
tests/online/launcher_player.py per player: the launcher's real Play online page from the player's own folder, with
the folder's own Python. The steps press what players press (Quick match, Accept, Rematch, Leave) and wait for what
players see. Every match's two result files, the two lobby results and the server's row are compared.

Steps (the plan runs them in order, the players stay logged in):
    match           one quick match played to its end, then Leave
    rematch         one quick match, Rematch, a second match, then Leave
    next            the second player logs out, a third one logs in (same folder, other user) and plays the first
    line:RTT:LOSS   the following matches run over a line with this round trip (ms) and loss (percent); line:off
    delay:N         both players set the launcher's Input delay to N frames (auto = the game measures the line)
    rollback:on     both players set the launcher's Online netcode to Rollback, for the following matches
    rollback:off    both players set it to Input delay
    rollback:mixed  only the second player sets it to Input delay: both games must use input delay
    close           a quick match; in the fight the first player closes the game's window
    kill            a quick match; in the fight the second player's game is killed
    cut             a quick match over the line; in the fight the line is dead for 30 s
    old             a player with an older build comes online and searches at the same time
Run it under two game places of slots/slot.py. Nothing leaves 127.0.0.1.
"""
import argparse
import json
import os
import random
import socket
import sqlite3
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "devtools"))
from udp_proxy import Proxy  # noqa: E402

TEAMS = [("paul", "lei"), ("jin", "heihachi"), ("nina", "anna"), ("king", "armor_king"), ("xiaoyu", "hwoarang"),
         ("law", "yoshimitsu"), ("julia", "eddy"), ("kazuya", "jun"), ("bryan", "lee"), ("michelle", "ganryu"),
         ("kuma", "wang"), ("baek", "bruce"), ("kunimitsu", "gun_jack"), ("roger", "p_jack")]
SOLO = [("jin",), ("kazuya",), ("heihachi",), ("nina",), ("paul",), ("law",), ("king",), ("xiaoyu",)]


def free_port():
    while True:
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
        s.close()
        try:
            for n in (port, port + 1):
                u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                u.bind(("127.0.0.1", n))
                u.close()
            return port
        except OSError:
            continue


class Problem(AssertionError):
    pass


def job():
    """Everything this test starts ends with it, however it ends (a job object that kills on close)."""
    import ctypes
    from ctypes import wintypes
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.CreateJobObjectW.restype = k32.OpenProcess.restype = wintypes.HANDLE
    k32.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    k32.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    handle = k32.CreateJobObjectW(None, None)
    info = (ctypes.c_uint64 * 18)()               # JOBOBJECT_EXTENDED_LIMIT_INFORMATION, 144 bytes
    ctypes.cast(info, ctypes.POINTER(ctypes.c_uint32))[4] = 0x2000      # LimitFlags: KILL_ON_JOB_CLOSE
    k32.SetInformationJobObject(handle, 9, info, ctypes.sizeof(info))

    def add(proc):
        h = k32.OpenProcess(0x0101, False, proc.pid)       # PROCESS_SET_QUOTA | PROCESS_TERMINATE
        if h:
            k32.AssignProcessToJobObject(handle, h)
            k32.CloseHandle(wintypes.HANDLE(h))
        return proc
    return add


JOB = job()


class Load:
    """How busy the whole PC was meanwhile (other work runs next to these tests): percent of all processors."""

    def __init__(self):
        import ctypes
        self.k32 = ctypes.WinDLL("kernel32")
        self.c = ctypes
        self.t0 = self.times()

    def times(self):
        a = [self.c.c_uint64() for _ in range(3)]
        self.k32.GetSystemTimes(*map(self.c.byref, a))
        return [x.value for x in a]

    def busy(self):
        t1 = self.times()
        total = (t1[1] - self.t0[1]) + (t1[2] - self.t0[2])
        return round(100 * (1 - (t1[0] - self.t0[0]) / total), 1) if total else None


class Line:
    """The line between the two games: each game asks here where its opponent is (launcher_player.py --proxy)."""

    def __init__(self):
        self.setting = None                     # None: the games talk directly; else {"rtt", "loss", "jitter"}
        self.proxies = {}
        self.listener = socket.socket()
        self.listener.bind(("127.0.0.1", 0))
        self.listener.listen(8)
        self.port = self.listener.getsockname()[1]
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            try:
                c, _ = self.listener.accept()
            except OSError:
                return
            with c:
                try:
                    ask = json.loads(c.makefile().readline())
                    reply = {}
                    s = self.setting
                    if s is not None:
                        key = (ask["match"], int(ask["host_port"]))
                        if key not in self.proxies:
                            self.proxies[key] = Proxy(0, key[1], s["loss"], s["rtt"], s.get("jitter", 0), seed=len(self.proxies) + 1)
                        p = self.proxies[key]
                        p.deaf = s.get("deaf")
                        port = p.back.getsockname()[1] if ask["role"] == "host" else p.port
                        reply = {"peer": f"127.0.0.1:{port}"}
                    c.sendall((json.dumps(reply) + "\n").encode())
                except (OSError, ValueError, KeyError):
                    pass

    def current(self, match):
        return next((p for (m, _), p in reversed(list(self.proxies.items())) if m == match), None)

    def close(self):
        self.listener.close()
        for p in self.proxies.values():
            p.close()


class Player:
    def __init__(self, tag, name, root, home, out, server, iso, game, line_port, python=None):
        self.tag, self.name, self.root, self.out = tag, name, Path(root), Path(out)
        self.out.mkdir(parents=True, exist_ok=True)
        self.events, self.cv = [], threading.Condition()
        python = python or self.root / "python" / "python.exe"
        cmd = [str(python), "-I", "-B", str(HERE / "launcher_player.py"), "--root", str(root), "--home", str(home),
               "--server", server, "--name", name, "--out", str(out), "--iso", str(iso), "--game", game,
               "--proxy", f"127.0.0.1:{line_port}"]
        self.err = open(self.out / "stderr.txt", "wb")
        self.proc = JOB(subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=self.err,
                                         creationflags=0x4000 | 0x08000000))
        self.log = open(self.out / "events.jsonl", "w", encoding="utf-8")
        threading.Thread(target=self.read, daemon=True).start()
        self.wait(lambda e: e["ev"] == "ready", 600, what="the launcher page")

    def read(self):
        for raw in self.proc.stdout:
            try:
                e = json.loads(raw)
            except ValueError:
                continue
            self.log.write(raw.decode("utf-8", "replace").strip() + "\n")
            self.log.flush()
            with self.cv:
                self.events.append(e)
                self.cv.notify_all()

    def send(self, **cmd):
        self.proc.stdin.write((json.dumps(cmd) + "\n").encode())
        self.proc.stdin.flush()

    def mark(self):
        with self.cv:
            return len(self.events)

    def wait(self, test, timeout, since=0, what="an event"):
        end = time.monotonic() + timeout
        with self.cv:
            at = since
            while True:
                while at < len(self.events):
                    e = self.events[at]
                    at += 1
                    if test(e):
                        return e
                left = end - time.monotonic()
                if left <= 0 or self.proc.poll() is not None and at >= len(self.events):
                    tail = [x for x in self.events[since:] if x["ev"] in ("status", "bar", "problem", "tk_error", "lobby", "game_phase", "game_exit")][-8:]
                    raise Problem(f"{self.tag}: {what} did not come within {timeout:.0f} s; the last things: "
                                  + json.dumps(tail)[:1500])
                self.cv.wait(min(left, 1.0))

    def seen(self, since, *kinds):
        with self.cv:
            return [e for e in self.events[since:] if e["ev"] in kinds]

    def state(self, tag=None):
        at = self.mark()
        self.send(do="state", tag=tag)
        return self.wait(lambda e: e["ev"] == "state", 15, at, "the page's state")

    def close(self):
        try:
            self.send(do="quit")
            self.proc.wait(25)
        except (OSError, subprocess.TimeoutExpired):
            subprocess.run(["taskkill", "/T", "/F", "/PID", str(self.proc.pid)], capture_output=True)
        self.err.close()
        self.log.close()


def pad_script(path, seed, strong):
    """Both of this PC's pads do the same: the lobby decides the side, the game reads the PC's own first pad.
    strong: walks at the opponent and kicks low (a fighter who stands still blocks high and mid attacks).
    The other one: steps, jabs, kicks and tags, but less of it."""
    rng = random.Random(seed)
    lines = ["t0 pad0 connect", "t0 pad1 connect"]
    n = 100
    while n < 30000:
        walk = ("DRIGHT", "DLEFT")[(n // 320) % 2]
        if strong:
            moves = [(walk, 10), ("DDOWN+B", 4)]
            if rng.random() < 0.1:
                moves.append(("X", 3))
        else:
            moves = [(rng.choice(("X", "Y", "A", "RB", "X+Y")), 3)]
            if rng.random() < 0.3:
                moves.insert(0, (walk, rng.randint(3, 8)))
            n += rng.randint(25, 70)
        for names, frames in moves:
            for pad in (0, 1):
                lines.append(f"f{n} pad{pad} press {names} {frames}")
            n += frames + rng.randint(1, 3)
        n += rng.randint(2, 8)
    Path(path).write_text("\n".join(lines) + "\n", encoding="ascii")


def stand_still(pid, seconds):
    import ctypes
    kernel, nt = ctypes.WinDLL("kernel32"), ctypes.WinDLL("ntdll")
    kernel.OpenProcess.restype = ctypes.c_void_p
    h = ctypes.c_void_p(kernel.OpenProcess(0x0800, False, pid))
    nt.NtSuspendProcess(h)
    time.sleep(seconds)
    nt.NtResumeProcess(h)
    kernel.CloseHandle(h)


def window_act(what, pid, other):
    """What a player does to the game's window, without the mouse of this PC. slowN: the other game gets N processors."""
    import ctypes
    from ctypes import wintypes
    user, kernel = ctypes.WinDLL("user32"), ctypes.WinDLL("kernel32")
    user.PostMessageW.argtypes = (wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)
    kernel.OpenProcess.restype = kernel.OpenThread.restype = ctypes.c_void_p
    if what.startswith("slow"):
        h = kernel.OpenProcess(0x1FFFFF, False, other)
        ok = kernel.SetProcessAffinityMask(ctypes.c_void_p(h), ctypes.c_size_t((1 << int(what[4:])) - 1))
        kernel.CloseHandle(ctypes.c_void_p(h))
        return f"set {ok}"
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner, kind = wintypes.DWORD(), ctypes.create_unicode_buffer(100)
        user.GetWindowThreadProcessId(wintypes.HWND(hwnd), ctypes.byref(owner))
        user.GetClassNameW(wintypes.HWND(hwnd), kind, 100)
        if owner.value == pid and kind.value == "SDL_app" and user.IsWindowVisible(wintypes.HWND(hwnd)):
            found.append(hwnd)
        return True
    user.EnumWindows(each, 0)
    if not found:
        return "no window"
    w, r = wintypes.HWND(found[0]), wintypes.RECT()
    thread = user.GetWindowThreadProcessId(w, None)
    if what == "drag":                             # the title bar held for 8 s: Windows runs its own message loop
        info = (ctypes.c_byte * 72)()
        ctypes.c_uint32.from_buffer(info).value = 72
        user.PostMessageW(w, 0x0112, 0xF012, 0)
        time.sleep(1)
        user.GetGUIThreadInfo(thread, ctypes.byref(info))
        held = bool(ctypes.c_uint32.from_buffer(info, 4).value & 2)
        time.sleep(7)
        user.PostMessageW(w, 0x0202, 0, 0)
        user.PostMessageW(w, 0x0100, 0x1B, 0)
        return f"8 s, in the move loop: {held}"
    if what == "freeze":                           # its message thread stands still for 4 s
        t = kernel.OpenThread(0x0002, False, thread)
        kernel.SuspendThread(ctypes.c_void_p(t))
        time.sleep(4)
        kernel.ResumeThread(ctypes.c_void_p(t))
        kernel.CloseHandle(ctypes.c_void_p(t))
        return "4 s"
    if what == "min":
        user.ShowWindow(w, 7)
        time.sleep(5)
        small = bool(user.IsIconic(w))
        user.ShowWindow(w, 4)
        time.sleep(1)
        return f"5 s, minimised {small}, now {bool(user.IsIconic(w))}"
    if what == "size":
        for size in ((1000, 700), (500, 300)):
            user.SetWindowPos(w, None, 0, 0, *size, 0x0016)
            time.sleep(1)
        return "two sizes"
    if what == "full":                             # Alt+Enter, and again
        sizes = []
        for _ in range(2):
            user.PostMessageW(w, 0x0104, 0x0D, 0x201C0001)
            user.PostMessageW(w, 0x0105, 0x0D, 0xE01C0001)
            time.sleep(2)
            user.GetWindowRect(w, ctypes.byref(r))
            sizes.append((r.right - r.left, r.bottom - r.top))
        return f"sizes {sizes}"
    return "unknown"


class Run:
    def __init__(self, a):
        self.a, self.out = a, a.out.resolve()
        self.out.mkdir(parents=True)
        self.port = free_port()
        self.server_addr = f"127.0.0.1:{self.port}"
        env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "PS2L_", "T5_", "T5L_"))}
        env.update(T5L_STATUS_PORT="0", T5L_LOG_LEVEL="INFO", T5L_PAIR_COOLDOWN="0", PYTHONDONTWRITEBYTECODE="1",
                   T5L_MIN_MATCH_SECONDS=str(a.min_match_seconds))
        if a.rounds:
            env["T5L_ROUNDS"] = str(a.rounds)
        self.db = self.out / "lobby.sqlite"
        self.server_log = open(self.out / "server.log", "wb")
        self.server = JOB(subprocess.Popen([sys.executable, "-I", "-B", str(ROOT / "lobby" / "run.py"), "server", "--game", a.game,
                                        "--host", "127.0.0.1", "--port", str(self.port), "--udp-port", str(self.port),
                                        "--udp-port2", str(self.port + 1), "--db", str(self.db)],
                                       env=env, stdout=self.server_log, stderr=subprocess.STDOUT, creationflags=0x4000 | 0x08000000))
        self.wait_server()
        self.line = Line()
        self.players, self.matches, self.notes, self.count, self.failed_steps = {}, [], [], 0, []
        self.rollback, self.mixed = a.rollback, False
        self.seed = a.seed
        self.extra = {}                         # tag: environment of this player's games (step env)

    def wait_server(self):
        end = time.monotonic() + 180
        while time.monotonic() < end:
            if self.server.poll() is not None:
                raise Problem("the lobby server ended at once: see server.log")
            try:
                socket.create_connection(("127.0.0.1", self.port), timeout=1).close()
                return
            except OSError:
                time.sleep(0.3)
        raise Problem("the lobby server does not listen")

    def join(self, tag, name, root, python=None):
        p = Player(tag, name, root, (self.a.homes or self.out / "home") / tag, self.out / tag, self.server_addr, self.a.iso,
                   self.a.game, self.line.port, python)
        self.players[tag] = p
        at = p.mark()
        p.send(do="login")
        p.wait(lambda e: e["ev"] == "lobby" and e.get("kind") in ("welcome", "login", "logged_in") or e["ev"] == "status", 30, at, "the login")
        end = time.monotonic() + 30
        while time.monotonic() < end:
            st = p.state()
            if st["me"]:
                self.note(f"{tag} is online as {st['me']['name']} (build {st['build']}, python {p.events[0].get('python')})")
                return p
            time.sleep(0.5)
        raise Problem(f"{tag} could not log in: {st['status']}")

    def note(self, text):
        print(text, flush=True)
        self.notes.append(text)

    # -------------------------------------------------------------------------------------------- one match
    def start(self, x, y, teams=None, queue=True, label=""):
        """Both search, both accept, both games reach the fight. -> the match record."""
        self.count += 1
        n = self.count
        teams = teams or (TEAMS[(2 * n) % len(TEAMS)], TEAMS[(2 * n + 1) % len(TEAMS)])
        if self.a.game != "tag1":
            teams = (SOLO[(2 * n) % len(SOLO)], SOLO[(2 * n + 1) % len(SOLO)])
        m = {"n": n, "label": label, "players": [x.tag, y.tag], "line": self.line.setting, "rollback": self.rollback,
             "teams": teams, "sides": {}}
        marks = {}
        for i, p in enumerate((x, y)):
            marks[p.tag] = p.mark()
            pad = self.out / p.tag / f"pads{n}.txt"
            pad_script(pad, self.seed * 1000 + n * 2 + i, strong=(n + i) % 2 == 0)
            env = {"PS2G_PAD_FAKE": str(pad), "PS2G_TEST_SHOT_FRAMES": self.a.shots}
            env.update(self.extra.get(p.tag, {}))
            p.send(do="env", set=env)
            p.send(do="setting", key="netcode",
                   value="rollback" if self.rollback or (self.mixed and i == 0) else "delay")
            if queue:
                p.send(do="pick", team=list(teams[i]))
                p.wait(lambda e: e["ev"] == "picked", 15, marks[p.tag], "the fighter choice")
        if queue:
            for p in (x, y):
                p.send(do="queue", mode="quick")
        m["marks"] = marks
        self.matches.append(m)
        self.accept(m, x, y, ready=queue)
        return m

    def accept(self, m, x, y, ready=True):
        marks = m["marks"]
        for p in (x, y):
            side = m["sides"].setdefault(p.tag, {})
            if ready:
                found = p.wait(lambda e: e["ev"] == "bar" and "Accept" in e.get("buttons", []), 60, marks[p.tag], "the found match")
                side["found_bar"] = found["text"]
        for p in (x, y):
            if ready:
                p.send(do="press", label="Accept")
                pressed = p.wait(lambda e: e["ev"] == "pressed", 10, marks[p.tag], "the Accept press")
                m["sides"][p.tag]["t_accept"] = pressed["t"]
        for p in (x, y):
            side = m["sides"][p.tag]
            start = p.wait(lambda e: e["ev"] == "lobby" and e.get("kind") in ("match_start", "match_cancel"), 60, marks[p.tag], "the match start")
            if start["kind"] != "match_start":
                raise Problem(f"{p.tag}: the match was cancelled: {start.get('reason')}")
            side["t_start"] = start["t"]
            side["ticket"] = start.get("ticket")
            m["match"] = start.get("match")
            side["t_accept"] = side.get("t_accept", start["t"])
            g = p.wait(lambda e: e["ev"] == "game_start", 30, marks[p.tag], "the game")
            side["game"], side["env"] = g["n"], g["env"]
        return m

    def path_of(self, p, m):
        return [e["path"] for e in p.seen(m["marks"][p.tag], "lobby") if e.get("kind") == "match_start"][-1:]

    def to_fight(self, m, x, y, timeout=240):
        timeout *= self.a.slow
        for p in (x, y):
            side = m["sides"][p.tag]
            while True:
                f = p.wait(lambda e: e["ev"] in ("game_exit",) and e["n"] == side["game"] or e["ev"] == "game_phase" and e["n"] == side["game"]
                           and e["phase"] in ("fight", "round_over", "match_over"), timeout, m["marks"][p.tag], "the fight")
                again = [e for e in p.seen(m["marks"][p.tag], "game_start") if e["n"] > side["game"]]
                if f["ev"] != "game_exit" or not f.get("stopped_by_launcher") or not again:
                    break
                self.note(f"   {p.tag}: started again after {again[0]['t'] - side['t_start']:.1f} s, now by the {self.path_of(p, m)}")
                side["game"] = again[0]["n"]
            if f["ev"] == "game_exit":
                raise Problem(f"{p.tag}: the game ended before the fight (code {f['code']}): {json.dumps(f.get('result'))[:400]}")
            side["t_fight"], side["fight_frame"] = f["t"], f["frame"]
            side["accept_to_fight_s"] = round(f["t"] - side["t_accept"], 2)
            side["start_to_fight_s"] = round(f["t"] - side["t_start"], 2)

    def finish(self, m, x, y, timeout=600):
        """Wait for both lobby results and both games' ends; -> what each side has."""
        timeout *= self.a.slow
        load = Load()
        for p in (x, y):
            side = m["sides"][p.tag]
            r = p.wait(lambda e: e["ev"] == "lobby" and e.get("kind") == "match_result" and e.get("match") == m["match"], timeout,
                       m["marks"][p.tag], "the lobby's result")
            side["lobby"] = {k: r.get(k) for k in ("status", "winner", "score", "reason", "rematch_window", "origin") if k in r}
            side["t_result"] = r["t"]
        m["pc_busy_percent"] = load.busy()
        for p in (x, y):
            side = m["sides"][p.tag]
            g = p.wait(lambda e: e["ev"] == "game_exit" and e["n"] == side["game"], 40, m["marks"][p.tag], "the game's end")
            side["exit"], side["result"], side["perf"] = g["code"], g.get("result"), g.get("perf")
            side["stopped_by_launcher"] = g.get("stopped_by_launcher")
            side["read"] = [e["text"] for e in p.seen(m["marks"][p.tag], "status")][-6:]
            bars = [e for e in p.seen(m["marks"][p.tag], "bar") if e["text"]]
            side["bar"] = bars[-1] if bars else None
        return m

    def check(self, m, expect="finished"):
        """The match must be the same on both PCs and on the server."""
        sides = [m["sides"][t] for t in m["players"]]
        problems = []
        res = [s.get("result") or {} for s in sides]
        if expect == "finished":
            for t, r in zip(m["players"], res):
                if r.get("end") != "finished" or r.get("match_result_proven") is not True:
                    problems.append(f"{t}: the game's result is {r.get('end')} / proven {r.get('match_result_proven')} ({r.get('detail')})")
                if r.get("hash_mismatches"):
                    problems.append(f"{t}: {r.get('hash_mismatches')} hash mismatches")
                if not r.get("hashes_compared"):
                    problems.append(f"{t}: no state hash was compared")
            for key in ("winner", "rounds", "hash", "frames", "chars", "costumes", "stage", "live_frames", "delay"):
                if res[0].get(key) != res[1].get(key):
                    problems.append(f"the two games differ in {key}: {res[0].get(key)} / {res[1].get(key)}")
            lob = [s.get("lobby") or {} for s in sides]
            if any(l.get("status") != "confirmed" for l in lob):
                problems.append(f"the lobby did not confirm: {[l.get('status') for l in lob]} {[l.get('reason') for l in lob]}")
            if lob[0].get("winner") != lob[1].get("winner") or lob[0].get("score") != lob[1].get("score"):
                problems.append(f"the two launchers got different results: {lob}")
            w = res[0].get("winner")
            if lob[0].get("winner") != (None if not w else w - 1) or lob[0].get("score") != res[0].get("rounds"):
                problems.append(f"lobby result {lob[0]} is not the games' result (winner {w}, rounds {res[0].get('rounds')})")
            for r in res:
                if r.get("netcode") != ("rollback" if m["rollback"] else "delay"):
                    problems.append(f"the game used {r.get('netcode')}, the launcher's setting asks for "
                                    f"{'rollback' if m['rollback'] else 'input delay'}")
            rtt, delay = res[0].get("rtt_ms"), res[0].get("delay")
            if not m["rollback"] and isinstance(rtt, (int, float)) and isinstance(delay, int):
                # delay-based: an input must be at the other PC before its frame is due, or every frame waits
                one_way = -(-rtt / 2 // 16.683)
                m["delay_fit"] = {"rtt_ms": rtt, "delay_frames": delay, "one_way_frames": one_way}
                if delay < one_way:
                    problems.append(f"input delay {delay} frames is shorter than the line's one way ({rtt} ms round trip)")
                if delay > one_way + 3:
                    problems.append(f"input delay {delay} frames is much longer than the line needs ({rtt} ms round trip)")
            fight = (sides[0].get("ticket") or {}).get("fight")
            if fight != (sides[1].get("ticket") or {}).get("fight"):
                problems.append("the two tickets name different fights")
        m["server"] = self.server_row(m.get("match"))
        if expect == "finished" and m["server"]:
            row = m["server"]
            w = res[0].get("winner")
            if row.get("status") != "confirmed" or row.get("winner") != (None if not w else w - 1) or json.loads(row.get("score") or "null") != res[0].get("rounds"):
                problems.append(f"the server's row differs: {row}")
        elif expect == "finished":
            problems.append("the server has no row for this match")
        m["problems"] = problems
        m.pop("marks", None)
        return problems

    def server_row(self, match):
        if not match:
            return None
        for _ in range(20):
            try:
                con = sqlite3.connect(f"file:{self.db.as_posix()}?mode=ro", uri=True, timeout=5)
                con.row_factory = sqlite3.Row
                row = con.execute("select * from matches where id = ?", (match,)).fetchone()
                con.close()
                if row is not None:
                    return {k: row[k] for k in row.keys() if k in ("id", "status", "winner", "score", "reports", "path", "rtt_ms", "delay", "origin", "ranked")}
            except sqlite3.Error:
                pass
            time.sleep(0.5)
        return None

    def report(self, m):
        sides = m["sides"]
        first = sides[m["players"][0]]
        r = first.get("result") or {}
        t = first.get("ticket") or {}
        self.note(f"match {m['n']} {m.get('label', '')} [{m.get('match')}] {'ROLLBACK' if m['rollback'] else 'delay-based'}, line {m['line'] or 'direct'}, "
                  f"PC {m.get('pc_busy_percent')} % busy: "
                  f"{t.get('names')} fight {t.get('fight')} -> end {r.get('end')}, winner {r.get('winner')}, rounds {r.get('rounds')}, "
                  f"frames {r.get('frames')}, live {r.get('live_frames')}, hash {r.get('hash')}, delay {r.get('delay')}, rtt {r.get('rtt_ms')} ms, "
                  f"hashes compared {r.get('hashes_compared')}, mismatches {r.get('hash_mismatches')}, pad frames {r.get('pad_frames')}")
        for tag in m["players"]:
            s = sides[tag]
            rr = s.get("result") or {}
            self.note(f"   {tag}: accept->fight {s.get('accept_to_fight_s')} s (start->fight {s.get('start_to_fight_s')} s), fight frame {s.get('fight_frame')}, "
                      f"game fps {rr.get('fps')}, waited {((rr.get('net') or {}).get('waited_ms'))} ms, lobby {s.get('lobby')}, exit {s.get('exit')}")
            for line in s.get("perf") or []:
                self.note(f"      {line}")
            if s.get("read"):
                self.note(f"      reads: {s['read'][-2:]}" + (f" | bar: {s['bar']['text']} {s['bar']['buttons']}" if s.get("bar") else ""))
        for p in m.get("problems") or []:
            self.note(f"   PROBLEM: {p}")

    # -------------------------------------------------------------------------------------------- steps
    def press(self, p, label, since=None):
        at = p.mark() if since is None else since
        p.send(do="press", label=label)
        e = p.wait(lambda e: e["ev"] in ("pressed", "problem"), 10, at, f"the {label} button")
        if e["ev"] == "problem":
            raise Problem(f"{p.tag}: {e['text']} (bar: {e.get('bar')} {e.get('buttons')})")

    def leave(self, x, y):
        """Both leave. The question goes from a page by itself when the other player has left (or the time ran out), also
        between the look at the page and the press: right when the page asks nothing any more and nobody else is asked
        either. idle() then wants both pages ready for the next search."""
        for p, other in ((x, y), (y, x)):
            if not self.may_leave(p):
                continue
            try:
                self.press(p, "Leave")
            except Problem:
                if p.state()["buttons"] or self.may_leave(other):
                    raise
                self.note(f"   {p.tag}: the question was gone already, the other player had left")
        self.idle(x, y)

    @staticmethod
    def may_leave(p):
        return any(b.startswith("Leave") for b in p.state()["buttons"])

    def idle(self, *players, timeout=40):
        """Everybody can search again: logged in, no match, no game, the Quick match button is live."""
        end = time.monotonic() + timeout
        while True:
            states = [p.state() for p in players]
            bad = [f"{p.tag}: status {s['me'] and s['me']['status']}, game {s['game_running']}, quick {s['actions'].get('quick')}, reads {s['status']!r}"
                   for p, s in zip(players, states)
                   if not s["me"] or s["me"]["status"] not in ("lobby", "idle", "online") or s["game_running"] or s["actions"].get("quick") != "normal"]
            if not bad:
                return states
            if time.monotonic() > end:
                raise Problem("not able to search again: " + "; ".join(bad))
            time.sleep(1)

    def step_match(self, x, y, label="match", then_leave=True):
        m = self.start(x, y, label=label)
        self.to_fight(m, x, y)
        self.finish(m, x, y)
        self.check(m)
        self.report(m)
        if then_leave:
            self.leave(x, y)
        return m

    def step_rematch(self, x, y):
        first = self.step_match(x, y, "first", then_leave=False)
        marks = {p.tag: p.mark() for p in (x, y)}
        self.press(x, "Rematch")
        offer = y.wait(lambda e: e["ev"] == "bar" and "wants a rematch" in e["text"], 20, marks[y.tag], "the rematch offer")
        self.note(f"   {y.tag} reads: {offer['text']} {offer['buttons']}")
        self.count += 1
        m = {"n": self.count, "label": "rematch", "players": [x.tag, y.tag], "line": self.line.setting, "rollback": self.rollback,
             "teams": first["teams"], "sides": {}, "marks": marks}
        self.matches.append(m)
        self.press(y, "Rematch", marks[y.tag])
        self.accept(m, x, y, ready=False)
        self.to_fight(m, x, y)
        self.finish(m, x, y)
        self.check(m)
        self.report(m)
        self.leave(x, y)

    def broken(self, x, y, label, act, expect_end, after=None, late=0):
        """A match that one side breaks in the fight (after: seconds after both games started, also before the fight);
        what the other side reads; both can search again."""
        m = self.start(x, y, label=label)
        if late:
            pid = [e for e in y.events if e["ev"] == "game_start"][-1]["pid"]
            threading.Thread(target=stand_still, args=(pid, late), daemon=True).start()
        if after is None:
            self.to_fight(m, x, y)
            time.sleep(6)
        else:
            time.sleep(after)
        m["broken_at"] = time.time()
        act(m)
        for p in (x, y):
            side = m["sides"][p.tag]
            g = p.wait(lambda e: e["ev"] == "game_exit" and e["n"] == side["game"], 90, m["marks"][p.tag], "the game's end")
            side["exit"], side["result"], side["perf"] = g["code"], g.get("result"), g.get("perf")
            side["t_exit"] = round(g["t"] - m["broken_at"], 1)
        for p in (x, y):
            side = m["sides"][p.tag]
            try:
                r = p.wait(lambda e: e["ev"] == "lobby" and e.get("kind") == "match_result" and e.get("match") == m["match"], 60,
                           m["marks"][p.tag], "the lobby's result")
                side["lobby"] = {k: r.get(k) for k in ("status", "winner", "score", "reason", "rematch_window") if k in r}
            except Problem as e:
                side["lobby"] = None
                m.setdefault("problems", []).append(str(e)[:300])
            time.sleep(1)
            side["read"] = [e["text"] for e in p.seen(m["marks"][p.tag], "status")][-5:]
            bars = [e for e in p.seen(m["marks"][p.tag], "bar") if e["text"]]
            side["bar"] = bars[-1] if bars else None
        m["server"] = self.server_row(m.get("match"))
        problems = m.setdefault("problems", [])
        for tag, want in zip(m["players"], expect_end):
            got = (m["sides"][tag].get("result") or {}).get("end")
            if want is not None and got not in want:
                problems.append(f"{tag}: the game's end is {got!r}, expected one of {want}")
            if not any(m["sides"][tag]["read"]):
                problems.append(f"{tag}: no message for the player")
        m.pop("marks", None)
        self.note(f"match {m['n']} {label} [{m.get('match')}]: server row {m['server']}")
        for tag in m["players"]:
            s = m["sides"][tag]
            r = s.get("result") or {}
            self.note(f"   {tag}: game end {r.get('end')!r} ({r.get('reason')}: {r.get('detail')}), exit code {s.get('exit')} after {s.get('t_exit')} s, lobby {s.get('lobby')}")
            self.note(f"      reads: {s['read'][-3:]}" + (f" | bar: {s['bar']['text']} {s['bar']['buttons']}" if s.get("bar") else ""))
        for p in problems:
            self.note(f"   PROBLEM: {p}")
        try:
            self.leave(x, y)
            self.note("   both can search again")
        except Problem as e:
            problems.append(str(e))
            self.note(f"   PROBLEM: {e}")
        return m

    def step_old(self, x, y):
        if not self.a.old:
            raise Problem("--old <folder> is needed for the step old")
        marks = {p.tag: p.mark() for p in (x, y)}
        o = self.join("OLD", "OldBuild", self.a.old, python=x.root / "python" / "python.exe")
        time.sleep(3)
        sx, so = x.state(), o.state()
        self.note(f"old build: {x.tag} sees {[(p['name'], p['status']) for p in sx['players']]}")
        self.note(f"old build: OLD (build {so['build']}) sees {[(p['name'], p['status']) for p in so['players']]}")
        record = {"n": None, "label": "old", "players": [x.tag, "OLD"], "sides": {}, "problems": [], "line": None, "rollback": False}
        if not any("other version" in p["status"] for p in sx["players"] if p["name"].startswith("OldBuild")):
            record["problems"].append(f"{x.tag} is not told that OldBuild has another version")
        at_x, at_o = x.mark(), o.mark()
        o.send(do="pick", team=list(TEAMS[0] if self.a.game == "tag1" else SOLO[0]))
        x.send(do="pick", team=list(TEAMS[1] if self.a.game == "tag1" else SOLO[1]))
        o.send(do="queue", mode="quick")
        x.send(do="queue", mode="quick")
        time.sleep(25)
        found = [e for p, at in ((x, at_x), (o, at_o)) for e in p.seen(at, "lobby") if e.get("kind") == "match_found"]
        if found:
            record["problems"].append("two different builds were matched")
        sx, so = x.state(), o.state()
        record["sides"] = {x.tag: {"read": sx["status"]}, "OLD": {"read": so["status"], "all": [e["text"] for e in o.seen(at_o, "status")][-5:]}}
        self.note(f"old build: after 25 s of searching together: matched {bool(found)}; {x.tag} reads {sx['status']!r}; OLD reads {so['status']!r}")
        # the old one leaves; the two with the same build still find each other
        o.close()
        del self.players["OLD"]
        self.count += 1
        m = {"n": self.count, "label": "after-old", "players": [x.tag, y.tag], "line": self.line.setting, "rollback": self.rollback,
             "teams": (TEAMS[1], TEAMS[2]), "sides": {}, "marks": {x.tag: at_x, y.tag: y.mark()}}
        pad = self.out / y.tag / f"pads{m['n']}.txt"
        pad_script(pad, self.seed * 1000 + m["n"], strong=True)
        y.send(do="env", set={"PS2G_PAD_FAKE": str(pad)})
        y.send(do="pick", team=list(TEAMS[2] if self.a.game == "tag1" else SOLO[2]))
        y.send(do="queue", mode="quick")
        self.matches.append(m)
        self.accept(m, x, y)
        self.to_fight(m, x, y)
        self.finish(m, x, y)
        self.check(m)
        self.report(m)
        self.leave(x, y)
        self.matches.append(record)
        for p in record["problems"]:
            self.note(f"   PROBLEM: {p}")

    def run(self, plan):
        a = self.a
        self.x = self.join("A", "TagTestA", a.a)
        self.y = self.join("B", "TagTestB", a.b)
        for step in plan:
            self.note(f"== step {step}")
            try:
                self.step(step)
            except Problem as e:                      # this step failed: say so, bring both back to the lobby, go on
                self.note(f"   PROBLEM (step {step}): {e}")
                self.failed_steps.append(f"{step}: {e}")
                self.recover()
            self.save(None)

    def recover(self):
        for p in (self.x, self.y):
            p.send(do="kill_game")
        time.sleep(8)
        for p in (self.x, self.y):
            st = p.state()
            for label in ("Leave", "No thanks", "Decline"):
                if any(b.startswith(label) for b in st["buttons"]):
                    self.press(p, label)
                    break
        self.idle(self.x, self.y, timeout=90)

    def step(self, step):
        a, x, y = self.a, self.x, self.y
        if step.startswith("line:"):
            parts = step.split(":")
            self.line.setting = None if parts[1] == "off" else {"rtt": float(parts[1]), "loss": float(parts[2]), "jitter": float(parts[3]) if len(parts) > 3 else 3.0}
        elif step.startswith("delay:"):           # the launcher's own setting "Input delay" (auto, 0..4) of both players
            for q in (x, y):
                q.send(do="setting", key="input_delay", value=step.split(":")[1])
        elif step == "rollback:on":
            self.rollback, self.mixed = True, False
        elif step == "rollback:off":
            self.rollback, self.mixed = False, False
        elif step == "rollback:mixed":
            self.rollback, self.mixed = False, True
        elif step == "match":
            self.step_match(x, y)
        elif step == "rematch":
            self.step_rematch(x, y)
        elif step == "next":
            y.send(do="logout")
            y.close()
            self.y = y = self.join("C", "TagTestC", a.b)
            self.step_match(x, y, "next opponent")
        elif step == "close":
            def close(m):
                x.send(do="close_window")
                got = x.wait(lambda e: e["ev"] == "window_closed", 20, m["marks"][x.tag], "the click on the X")
                if not got["windows"]:          # nothing was closed: the step has tested nothing
                    raise Problem(f"no game window found to close (game {got['n']}, its windows: {got['seen']})")
            self.broken(x, y, "window closed", close, (("quit",), ("peer_quit",)))
        elif step.startswith("closeat:"):
            def close(m):
                phases = {q.tag: ([e["phase"] for e in q.seen(m["marks"][q.tag], "game_phase")] or [None])[-1] for q in (x, y)}
                x.send(do="close_window")
                got = x.wait(lambda e: e["ev"] == "window_closed", 20, m["marks"][x.tag], "the click on the X")
                self.note(f"   closed {got['windows']} window(s) in the phases {phases}")
            after, _, late = step[8:].partition(":")      # closeat:3:20: and the other game stands still for its first 20 s
            self.broken(x, y, f"window closed after {after} s", close, (None, None), after=float(after), late=float(late or 0))
        elif step.startswith("env:"):             # env:<A|B>:NAME=VALUE for the games that follow, no value: taken away
            _, tag, rest = step.split(":", 2)
            k, _, v = rest.partition("=")
            self.extra.setdefault((x if tag == "A" else y).tag, {})[k] = v or None
        elif step.startswith("delayof:"):         # delayof:<A|B>:<auto|0..4>
            _, tag, n = step.split(":")
            (x if tag == "A" else y).send(do="setting", key="input_delay", value=n)
        elif step.startswith("deaf:"):            # deaf:host, deaf:join: that game receives nothing on the direct path; deaf:off
            who = step[5:]
            self.line.setting = None if who == "off" else dict(self.line.setting or {"rtt": 40.0, "loss": 0.0, "jitter": 1.0}, deaf=who)
        elif step.startswith("late:"):            # late:<seconds>: B's game stands still that long right after its start (a slow PC)
            m = self.start(x, y, label=step)
            pid = [e for e in y.events if e["ev"] == "game_start"][-1]["pid"]
            stand_still(pid, float(step[5:]))
            self.to_fight(m, x, y)
            self.finish(m, x, y)
            self.check(m)
            self.report(m)
            self.leave(x, y)
        elif step.startswith("window:"):          # window:<what>[+<what>]: done to A's window in the fight
            m = self.start(x, y, label=step)
            self.to_fight(m, x, y)
            time.sleep(4)
            pid, other = ([e for e in q.events if e["ev"] == "game_start"][-1]["pid"] for q in (x, y))
            for what in step[7:].split("+"):
                self.note(f"   {what}: {window_act(what, pid, other)}")
                time.sleep(3)
            self.finish(m, x, y)
            self.check(m)
            self.report(m)
            self.leave(x, y)
        elif step == "kill":
            self.broken(x, y, "game killed", lambda m: y.send(do="kill_game"), (("peer_gone", "timeout", "peer_timeout"), (None,)))
        elif step == "cut":
            def cut(m):
                proxy = self.line.current(m["match"])
                if proxy is None:
                    raise Problem("the step cut needs a line (line:RTT:LOSS before it)")
                proxy.cut = True
                threading.Timer(30, lambda: setattr(proxy, "cut", False)).start()
            self.broken(x, y, "line dead for 30 s", cut, (("peer_gone", "timeout", "peer_timeout"), ("peer_gone", "timeout", "peer_timeout")))
        elif step == "old":
            self.step_old(x, y)
        else:
            raise Problem(f"unknown step {step}")

    def save(self, failed):
        """summary.json after every step: a run that is stopped keeps what it has."""
        problems = [f"match {m.get('n')}: {x}" for m in self.matches for x in (m.get("problems") or [])] + self.failed_steps
        clean = [{k: v for k, v in m.items() if k != "marks"} for m in self.matches]
        summary = {"plan": self.a.plan, "failed": failed, "problems": problems, "matches": clean, "notes": self.notes}
        (self.out / "summary.json").write_text(json.dumps(summary, indent=1, default=str), encoding="utf-8")
        return problems

    def close(self):
        for p in list(self.players.values()):
            p.close()
        self.line.close()
        self.server.terminate()
        try:
            self.server.wait(10)
        except subprocess.TimeoutExpired:
            self.server.kill()
        self.server_log.close()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--game", default="tag1", choices=("tag1", "t5ps2"))
    p.add_argument("--a", type=Path, required=True)
    p.add_argument("--b", type=Path, required=True)
    p.add_argument("--old", type=Path)
    p.add_argument("--iso", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--plan", required=True)
    p.add_argument("--rollback", action="store_true", help="start with Online netcode = Rollback for both")
    p.add_argument("--shots", default="1500,2400,3300", help="frames at which both games save a picture")
    p.add_argument("--seed", type=int, default=1)
    p.add_argument("--min-match-seconds", type=float, default=30.0)
    p.add_argument("--rounds", type=int, help="round wins of a casual match (T5L_ROUNDS of the test's server); default: the game's")
    p.add_argument("--homes", type=Path, help="user folders of the players, kept between runs (shader cache, guest login)")
    p.add_argument("--slow", type=float, default=1.0, help="stretch the waits on a busy PC")
    a = p.parse_args()
    run = Run(a)
    failed = None
    try:
        run.run([s for s in a.plan.split(",") if s])
    except Problem as e:
        failed = str(e)
        run.note(f"STOPPED: {failed}")
    finally:
        run.close()
    problems = run.save(failed)
    played = [m for m in run.matches if m.get("n") and (m["sides"].get(m["players"][0]) or {}).get("result")]
    print(f"{'FAILED' if failed or problems else 'PASSED'}: {len(played)} matches, {len(problems)} problems" + (f"; stopped: {failed}" if failed else ""))
    return 1 if failed or problems else 0


if __name__ == "__main__":
    sys.exit(main())
