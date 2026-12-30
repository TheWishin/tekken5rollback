# SPDX-License-Identifier: GPL-3.0-or-later
"""Online matches as two players have them, on one PC: a local lobby server, separate player folders with their own
launcher profiles, the launcher's own client code, the real game, results on the server and on both sides.

    python -B devtools/online/run.py --game t5ps2 --install <built player folder> --iso <disc image> --out <folder>
                                     --plan <plan.json> [--rounds N] [--keep]

<built player folder>: a staged install whose game is built (docs/BETA_TREE.md 2 and 3). Every player gets a copy of
it (without the compiler and the build's intermediate files), the launcher and lobby client of this checkout, a
settings.json with the disc image and its own user profile folders. The lobby server is this checkout's
(lobby/run.py server), on 127.0.0.1 with free ports and a fresh database.

The plan is a JSON list of steps; devtools/online/plans.py makes the ones of the acceptance run. Every match is checked:
both result files (same winner, score, frame count, final hash, zero mismatches), both hash logs line by line, the
server's database (confirmed, both reports from the games), and what each player was told. Times and frame pacing of
every match are written to <out>/report.json and report.txt.

Nothing but 127.0.0.1 is contacted. Games run muted, off the screen, below normal priority; everything this test
starts is closed at its end.
"""
import argparse
import json
import os
import re
import shutil
import socket
import sqlite3
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1]
sys.path[:0] = [str(HERE), str(SRC / "devtools")]      # (a portable Python does not add the script's folder)
sys.modules.setdefault("run", sys.modules[__name__])   # plans.py uses this module, not a second copy of it
from udp_proxy import Proxy     # noqa: E402

NO_WINDOW, BELOW = 0x08000000, 0x00004000
SKIP_COPY = {"toolchain", "gen", "obj", "link", "logs", "save", "__pycache__"}


def free_port(kind=socket.SOCK_STREAM):
    with socket.socket(socket.AF_INET, kind) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def say(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


class Failure(Exception):
    pass


# ------------------------------------------------------------------------------------------------ player folders
def source_stamp():
    """Changes whenever a file of the launcher or of the lobby client changes."""
    rows = []
    for base, skip in ((SRC / "launcher", ("tests", "stub")), (SRC / "lobby" / "ps2lobby", ("server",))):
        for folder, names, files in os.walk(base):
            names[:] = [n for n in names if n not in skip and n != "__pycache__"]
            for f in files:
                st = os.stat(os.path.join(folder, f))
                rows.append((os.path.relpath(os.path.join(folder, f), SRC), st.st_size, st.st_mtime_ns))
    return json.dumps(sorted(rows))


def make_player(install, root, game, iso, port, settings=None):
    """A player's own folder and user profile. The game folder is a copy of the built one."""
    home = root.with_name(root.name + "_home")
    marker = root / "online_test.json"
    build = (install / "game" / "build_id.txt").read_text(encoding="ascii").strip()
    if not marker.is_file() or json.loads(marker.read_text())["build"] != build:
        if root.exists():
            shutil.rmtree(root)
        shutil.copytree(install, root, ignore=lambda d, names: [n for n in names if n in SKIP_COPY | {"python"}])
        # the portable Python is only read: hard links (a virus scanner makes copying its 1,800 files take minutes)
        try:
            shutil.copytree(install / "python", root / "python", copy_function=os.link)
        except OSError:
            shutil.rmtree(root / "python", ignore_errors=True)
            shutil.copytree(install / "python", root / "python")
        marker.write_text(json.dumps({"build": build, "from": str(install)}))
    # always this checkout's launcher and lobby client (copied again only after a change: a loaded disc is slow)
    stamp = source_stamp()
    kept = root / "online_test_source.json"
    if not kept.is_file() or kept.read_text() != stamp:
        for name in ("launcher", "lobby"):
            if (root / name).exists():
                shutil.rmtree(root / name)
        shutil.copytree(SRC / "launcher", root / "launcher",
                        ignore=shutil.ignore_patterns("tests", "stub", "__pycache__", "settings.json*"))
        shutil.copytree(SRC / "lobby" / "ps2lobby", root / "lobby" / "ps2lobby",
                        ignore=shutil.ignore_patterns("server", "__pycache__"))
        kept.write_text(stamp)
    (root / "games" / game).mkdir(parents=True, exist_ok=True)
    shutil.copyfile(SRC / "games" / game / "profile.json", root / "games" / game / "profile.json")
    values = {"iso": str(iso), "sound": False, "controls_hint_shown": True, "language": "en"}
    values.update(settings or {})
    (root / "launcher" / "settings.json").write_text(json.dumps(values, indent=1), encoding="utf-8")
    for sub in ("AppData/Roaming", "AppData/Local", "Temp"):
        (home / sub).mkdir(parents=True, exist_ok=True)
    profile = json.loads((root / "games" / game / "profile.json").read_text(encoding="utf-8-sig"))
    online = home / "AppData/Roaming" / profile["lobby"]["online_dir"]
    online.mkdir(parents=True, exist_ok=True)
    # the game's port, as a player who forwards a port on the router sets it (online.json "game_port")
    (online / "online.json").write_text(json.dumps({"game_port": port, "pad": False}), encoding="utf-8")
    return home


class Player:
    def __init__(self, name, root, home, out, port, game):
        self.name, self.root, self.home, self.port, self.game = name, root, home, port, game
        self.ctl = out / "ctl" / name
        self.seq = 0
        self.proc = None
        self.pos = 0

    def start(self):
        if self.ctl.exists():
            shutil.rmtree(self.ctl)
        (self.ctl / "in").mkdir(parents=True)
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(("PS2G_", "PS2L_", "T5_", "T5L_", "TEKKEN", "COREGS_", "RECOMPLAUNCHER", "PYTHON"))}
        env.update(USERPROFILE=str(self.home), HOME=str(self.home), APPDATA=str(self.home / "AppData/Roaming"),
                   LOCALAPPDATA=str(self.home / "AppData/Local"), TEMP=str(self.home / "Temp"),
                   TMP=str(self.home / "Temp"), PS2L_GAME=self.game, PS2G_WINDOW_BACKGROUND="1",
                   PS2G_NET_BIND="127.0.0.1", T5_NET_BIND="127.0.0.1", T5_PORTMAP="0", PS2G_PORTMAP="0",
                   T5_FW_CHECK="0", PS2G_FW_CHECK="0", T5_NOTIFY="0", PS2G_NOTIFY="0", T5_PAD_NAV="0",
                   PS2G_PAD_NAV="0", PYTHONUNBUFFERED="1", PYTHONDONTWRITEBYTECODE="1")
        python = self.root / "python" / "python.exe"
        log = open(self.ctl / "launcher_stdout.txt", "wb")
        self.proc = subprocess.Popen([str(python), "-B", str(HERE / "player.py"), str(self.root), str(self.ctl)],
                                     cwd=self.root, env=env, stdin=subprocess.DEVNULL, stdout=log,
                                     stderr=subprocess.STDOUT, creationflags=NO_WINDOW | BELOW)
        log.close()
        end = time.time() + 300
        while not any(e["kind"] == "ready" for e in self.events()):
            if self.proc.poll() is not None or time.time() > end:
                raise Failure(f"{self.name}: the launcher did not start: "
                              + (self.ctl / "launcher_stdout.txt").read_text(errors="replace")[-800:])
            time.sleep(0.2)
        return [e for e in self.events() if e["kind"] == "ready"][0]

    def events(self):
        try:
            text = (self.ctl / "events.jsonl").read_text(encoding="utf-8")
        except OSError:
            return []
        out = []
        for line in text.splitlines():
            try:
                out.append(json.loads(line))
            except ValueError:
                pass
        return out

    def post(self, do, timeout=30, **kw):
        self.seq += 1
        name = "%04d.json" % self.seq
        tmp = self.ctl / "in" / (name + ".part")
        tmp.write_text(json.dumps(dict(do=do, timeout=timeout, **kw)), encoding="utf-8")
        tmp.replace(self.ctl / "in" / name)
        return name

    def answer(self, name, timeout=30):
        end = time.time() + timeout + 10
        path = self.ctl / "out" / name
        while time.time() < end:
            if path.is_file():
                try:
                    return json.loads(path.read_text(encoding="utf-8"))["answer"]
                except (OSError, ValueError):
                    pass
            if self.proc.poll() is not None:
                raise Failure(f"{self.name}: the launcher ended (exit {self.proc.returncode})")
            time.sleep(0.05)
        raise Failure(f"{self.name}: no answer to {name}")

    def ask(self, do, timeout=30, **kw):
        a = self.answer(self.post(do, timeout, **kw), timeout)
        if isinstance(a, dict) and (a.get("timeout") or a.get("error")):
            raise Failure(f"{self.name}: {do} {kw} -> {json.dumps(a)[:700]}")
        return a

    def stop(self):
        if self.proc and self.proc.poll() is None:
            try:
                self.post("quit")
                self.proc.wait(20)
            except (subprocess.TimeoutExpired, OSError):
                subprocess.run(["taskkill", "/T", "/F", "/PID", str(self.proc.pid)], capture_output=True)


def both(players, do, timeout=30, **kw):
    """The same command for several players at the same time."""
    names = [(p, p.post(do, timeout, **(kw if not callable(kw.get("each")) else kw["each"](p)))) for p in players]
    out = []
    for p, n in names:
        a = p.answer(n, timeout)
        if isinstance(a, dict) and (a.get("timeout") or a.get("error")):
            raise Failure(f"{p.name}: {do} -> {json.dumps(a)[:700]}")
        out.append(a)
    return out


# ------------------------------------------------------------------------------------------------ the test
class Test:
    def __init__(self, a):
        self.a = a
        self.out = a.out.resolve()
        self.out.mkdir(parents=True, exist_ok=True)
        self.players, self.proxies, self.matches, self.cases = {}, {}, [], []
        self.server = None
        self.link = {"rtt": 0.0, "loss": 0.0, "jitter": 0.0}

    # -- server
    def start_server(self):
        folder = self.out / "server"
        folder.mkdir(exist_ok=True)
        self.tcp, self.udp, self.udp2 = free_port(), free_port(socket.SOCK_DGRAM), free_port(socket.SOCK_DGRAM)
        self.db = folder / "lobby.db"
        for f in folder.glob("lobby.db*"):
            f.unlink()
        env = {k: v for k, v in os.environ.items() if not k.startswith(("PS2G_", "PS2L_", "T5_", "T5L_", "PYTHON"))}
        env.update(T5L_STATUS_PORT="0", T5L_LOG_FILE=str(folder / "server.log"), T5L_MAX_PER_IP="16",
                   PYTHONUNBUFFERED="1")
        if self.a.rounds:
            env["T5L_ROUNDS"] = str(self.a.rounds)
        for item in self.a.server_env or []:
            k, _, v = item.partition("=")
            env[k] = v
        log = open(folder / "stdout.txt", "wb")
        self.server = subprocess.Popen([sys.executable, "-I", "-B", str(SRC / "lobby" / "run.py"), "server", "--game",
                                        self.a.game, "--host", "127.0.0.1", "--port", str(self.tcp), "--udp-port",
                                        str(self.udp), "--udp-port2", str(self.udp2), "--db", str(self.db)],
                                       cwd=folder, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT,
                                       creationflags=NO_WINDOW | BELOW)
        log.close()
        end = time.time() + 240          # a loaded PC needs most of a minute to start Python
        while time.time() < end:
            if self.server.poll() is not None:
                raise Failure("the lobby server ended: " + (folder / "stdout.txt").read_text(errors="replace")[-800:])
            try:
                socket.create_connection(("127.0.0.1", self.tcp), 0.5).close()
                break
            except OSError:
                time.sleep(0.2)
        else:
            raise Failure("the lobby server does not listen")
        self.address = f"127.0.0.1:{self.tcp}"
        say(f"lobby server {self.a.game} on {self.address} (UDP {self.udp}/{self.udp2}), rounds {self.a.rounds or 'default'}")

    # -- players
    def player(self, name, old=False):
        """old: this player's folder is the older build (--old-install), kept in its own place."""
        if name in self.players:
            return self.players[name]
        index = len(self.players)
        port = self.a.game_port + index
        install = self.a.old_install if old else self.a.install
        root = (self.a.players.resolve().with_name(self.a.players.name + "-old") if old else self.a.players.resolve()) / name
        settings = {}
        for item in self.a.setting or []:
            k, _, v = item.partition("=")
            settings[k] = {"true": True, "false": False}.get(v, int(v) if v.isdigit() and k == "volume" else v)
        home = make_player(install.resolve(), root, self.a.game, self.a.iso.resolve(), port, settings)
        p = Player(name, root, home, self.out, port, self.a.game)
        ready = p.start()
        if not ready["built"] or ready["problems"]:
            raise Failure(f"{name}: the game folder is not ready: {ready}")
        # the line between the games: this player's proxy stands in front of this player's game when it hosts
        proxy = Proxy(0, port, self.link["loss"], self.link["rtt"], self.link["jitter"], seed=7 + index)
        self.proxies[name] = proxy
        self.players[name] = p
        say(f"player {name}: folder {root}, build {ready['build']}, game port {port}, launcher pid {ready['pid']}")
        return p

    def set_link(self, rtt=0.0, loss=0.0, jitter=0.0):
        self.link = {"rtt": rtt, "loss": loss, "jitter": jitter}
        for proxy in self.proxies.values():
            with proxy.ready:
                proxy.loss, proxy.one_way, proxy.jitter = loss / 100.0, rtt / 2000.0, jitter / 1000.0

    def cut_link(self, cut):
        for proxy in self.proxies.values():
            with proxy.ready:
                proxy.cut = cut

    def game_env(self, p, other, match_no, opts):
        proxy = {"back": self.proxies[p.name].back.getsockname()[1], "peer_listen": self.proxies[other.name].port}
        with self.proxies[p.name].ready:                 # a new session: the proxy learns its joiner again
            self.proxies[p.name].joiner = None
            self.proxies[p.name].queue.clear()
        values = {"_proxy": proxy}
        for item in self.a.game_env or []:
            k, _, v = item.partition("=")
            values[k] = v
        values.update(opts.get("env") or {})
        values.update((opts.get("env_" + p.name)) or {})
        folder = self.out / "matches" / ("%02d" % match_no)
        folder.mkdir(parents=True, exist_ok=True)
        shot = None
        if opts.get("shot_frame"):
            shot = {"path": str(folder / f"shot_{p.name}.png"), "frame": opts["shot_frame"]}
        return dict(values=values, shot=shot, pad=(opts.get("pads") or {}).get(p.name))

    # -- one match from "search" to the result on both sides and on the server
    def search(self, pair, opts, how="queue"):
        """how: "queue" = both search (Quick match), "next" = both press Next game after a match (search again),
        "rematch" = both press Rematch. Returns when both games run."""
        a, b = pair
        n = len(self.matches) + len(self.cases) + 1
        for p, q in ((a, b), (b, a)):
            p.ask("env", **self.game_env(p, q, n, opts))
        before = {p.name: p.ask("state")["games"] for p in pair}
        t = {"search": time.time()}
        bars = []
        if how == "rematch":
            waits = both(pair, "wait", 30, **{"for": "button", "label": "Rematch"})
            bars = [w["bar"] for w in waits]
            both(pair, "press", 10, label="Rematch")
        else:
            if how == "queue":
                picks = opts.get("fighters") or {}
                for p in pair:
                    if picks.get(p.name):
                        got = p.ask("pick", fighter=picks[p.name], costume=(opts.get("costumes") or {}).get(p.name, 0))
                        if got.get("error"):
                            raise Failure(f"{p.name}: {got}")
                both(pair, "queue", 30, mode=opts.get("mode", "quick"))
            else:
                both(pair, "press", 10, label="Next game")
            # the ready check: the ping first, the name after both accepted
            waits = both(pair, "wait", 90, **{"for": "button", "label": "Accept"})
            t["found"] = time.time()
            bars = [w["bar"] for w in waits]
            both(pair, "press", 10, label="Accept")
        t["accept"] = time.time()
        games = []
        for p in pair:
            games.append(p.ask("wait", 60, **{"for": "game", "after": before[p.name]}))
        t["games"] = time.time()
        return {"n": n, "how": how, "t": t, "ready_bars": bars, "games": games, "pair": [p.name for p in pair],
                "opts": opts}

    def watch(self, m, pair, timeout=None, on_fight=None):
        """Follow both games until both players have the lobby's result (or the time is up)."""
        timeout = timeout or self.a.match_timeout
        t0 = time.time()
        status = {p.name: {} for p in pair}
        first = {p.name: {} for p in pair}
        fired = False
        last = {p.name: None for p in pair}
        results = {}
        waits = {p.name: p.post("wait", timeout, **{"for": "result", "match": m["games"][0]["match"]}) for p in pair}
        while time.time() - t0 < timeout + 5:
            for p, g in zip(pair, m["games"]):
                try:
                    s = json.loads((Path(g["run_dir"]) / "status.json").read_text(encoding="utf-8"))
                except (OSError, ValueError):
                    s = None
                if isinstance(s, dict):
                    status[p.name] = s
                    phase = s.get("phase")
                    if phase and phase not in first[p.name]:
                        first[p.name][phase] = {"t": time.time(), "frame": s.get("frame")}
                    if phase != last[p.name]:
                        last[p.name] = phase
                if p.name not in results and (p.ctl / "out" / waits[p.name]).is_file():
                    results[p.name] = p.answer(waits[p.name], 5)
            if on_fight and not fired and all("fight" in first[p.name] for p in pair):
                fired = True
                on_fight(m, status)
            if len(results) == len(pair):
                break
            time.sleep(0.2)              # the games replace these files: do not sit on them
        m["phases"], m["wall_s"] = first, round(time.time() - t0, 1)
        m["lobby"] = results
        missing = [p.name for p in pair if p.name not in results]
        if missing:
            m["problems"] = [f"no result for {x} within {timeout} s: {status[x]}" for x in missing]
        return m

    def collect(self, m, pair):
        """What the games wrote (kept by player.py before the launcher removes the match folder)."""
        folder = self.out / "matches" / ("%02d" % m["n"])
        sides = {}
        time.sleep(1.0)
        for p, g in zip(pair, m["games"]):
            kept = p.ctl / "runs" / Path(g["run_dir"]).name
            end = time.time() + 25
            while not (kept / "copied.txt").is_file() and time.time() < end:
                time.sleep(0.2)
            dest = folder / p.name
            if kept.is_dir():
                if dest.exists():
                    shutil.rmtree(dest)
                shutil.copytree(kept, dest)
            side = {"player": p.name, "role": g["role"], "folder": str(dest), "pid": g["pid"]}
            try:
                side["result"] = json.loads((dest / "ps2_result.json").read_text(encoding="utf-8"))
            except (OSError, ValueError):
                side["result"] = None
            side["perf"] = perf_of(dest / "last_run.log")
            side["hashes"] = hash_lines(dest)
            sides[p.name] = side
        m["sides"] = sides
        return m

    def check(self, m, pair, expect="finished"):
        """The rules of a good match. Problems are collected, never thrown away."""
        problems = m.setdefault("problems", [])
        sides = [m["sides"][p.name] for p in pair]
        r = [s["result"] for s in sides]
        won = (r[0] or {}).get("winner")
        won = won - 1 if won else None       # the lobby counts from 0 and keeps no winner for a draw
        if expect == "finished":
            if not all(r):
                problems.append("a result file is missing")
            else:
                for key in ("end", "winner", "rounds", "hash", "frames", "live_frames", "stage", "chars", "match"):
                    if r[0].get(key) != r[1].get(key):
                        problems.append(f"the two games differ in {key}: {r[0].get(key)} / {r[1].get(key)}")
                for s, x in zip(sides, r):
                    if x.get("end") != "finished" or x.get("match_result_proven") is not True:
                        problems.append(f"{s['player']}: end {x.get('end')}, proven {x.get('match_result_proven')}")
                    if x.get("hash_mismatches") or not x.get("hash_agreed") or x.get("desync"):
                        problems.append(f"{s['player']}: DESYNC {x.get('desync')} mismatches {x.get('hash_mismatches')}")
                    if not x.get("hashes_compared"):
                        problems.append(f"{s['player']}: no hash was compared")
                    if min(x.get("pad_frames") or [0, 0]) == 0 and x.get("winner"):    # a draw needs idle players
                        problems.append(f"{s['player']}: a player pressed nothing ({x.get('pad_frames')})")
            a, b = sides[0]["hashes"], sides[1]["hashes"]
            m["hash_lines"] = [len(a), len(b)]
            diff = [f for f in sorted(set(a) & set(b)) if a[f] != b[f]]
            m["hash_frames_compared"] = len(set(a) & set(b))
            m["hash_frames_different"] = len(diff)
            if diff:
                problems.append(f"DESYNC: {len(diff)} of {len(set(a) & set(b))} hashed frames differ, first {diff[0]}")
            if not set(a) & set(b):
                problems.append("no hash lines to compare")
            for p in pair:
                lob = (m.get("lobby") or {}).get(p.name, {}).get("result") or {}
                if lob.get("status") != "confirmed":
                    problems.append(f"{p.name}: the lobby said {lob.get('status')} ({lob.get('reason')})")
                elif all(r) and lob.get("winner") != won:
                    problems.append(f"{p.name}: lobby winner {lob.get('winner')}, game {r[0]['winner']}")
        m["server"] = self.server_row(m["games"][0]["match"])
        row = m["server"]
        if expect == "finished":
            if not row:
                problems.append("the server has no row for the match")
            else:
                if row["status"] != "confirmed":
                    problems.append(f"server status {row['status']}")
                try:
                    score = json.loads(row.get("score") or "null")
                except ValueError:
                    score = None
                if all(r) and (row["winner"] != won or score != r[0]["rounds"]):
                    problems.append(f"server result {row['winner']} {score}, games {r[0]['winner']} {r[0]['rounds']}")
                if all(r) and any(x.get("hash") != r[0]["hash"] or x.get("frames") != r[0]["frames"]
                                  for x in row["reports"]):
                    problems.append("the hash or frame count the server got differs from the games'")
                if [x.get("source") for x in row["reports"]] != ["game", "game"]:
                    problems.append(f"server reports {[x.get('source') for x in row['reports']]}")
        return m

    def server_row(self, match_id):
        for _ in range(20):
            try:
                db = sqlite3.connect(self.db.as_uri() + "?mode=ro", uri=True, timeout=5)
                db.row_factory = sqlite3.Row
                try:
                    row = db.execute("SELECT * FROM matches WHERE id=?", (match_id,)).fetchone()
                finally:
                    db.close()
            except sqlite3.Error:
                row = None
            if row is not None:
                d = dict(row)
                try:
                    d["reports"] = json.loads(d.get("reports") or "[]")
                except ValueError:
                    d["reports"] = []
                return d
            time.sleep(0.5)
        return None

    def match(self, pair, opts, how="queue"):
        m = self.search(pair, opts, how)
        say(f"match {m['n']}: {pair[0].name} vs {pair[1].name}, games started "
            f"({m['games'][0]['role']}/{m['games'][1]['role']}), {m['games'][0]['env'].get('PS2G_FIGHT')}")
        self.watch(m, pair, opts.get("timeout"))
        self.collect(m, pair)
        self.check(m, pair)
        self.times(m, pair)
        self.matches.append(m)
        self.summary_line(m)
        self.save()
        return m

    def times(self, m, pair):
        """Seconds from this player's own Accept to the first FIGHT frame of this player's game."""
        out = {}
        for p in pair:
            presses = [e for e in p.events() if e["kind"] == "press" and e["t"] >= m["t"]["search"] - 1
                       and str(e.get("label", "")).startswith(("Accept", "Rematch"))]
            fight = (m["phases"].get(p.name) or {}).get("fight")
            if presses and fight:
                out[p.name] = {"accept_to_fight_s": round(fight["t"] - presses[-1]["t"], 2),
                               "first_fight_frame": fight["frame"]}
            start = [e for e in p.events() if e["kind"] == "game_start" and e["t"] >= m["t"]["search"] - 1]
            if start and fight and p.name in out:
                out[p.name]["game_start_to_fight_s"] = round(fight["t"] - start[-1]["t"], 2)
        m["times"] = out

    def summary_line(self, m):
        r = [s["result"] or {} for s in m["sides"].values()]
        perf = [s["perf"] for s in m["sides"].values()]
        text = (f"match {m['n']}: winner {r[0].get('winner')} rounds {r[0].get('rounds')} frames {r[0].get('frames')} "
                f"hash {r[0].get('hash')} delay {r[0].get('delay')} rtt {r[0].get('rtt_ms')} ms; hashes "
                f"{m.get('hash_frames_compared')} compared, {m.get('hash_frames_different')} different; "
                f"fps {[x.get('fps') for x in r]}; median/p99 ms "
                f"{[(q.get('median'), q.get('p99')) for q in perf]}; accept->fight "
                f"{[v.get('accept_to_fight_s') for v in m.get('times', {}).values()]} s; server "
                f"{(m.get('server') or {}).get('status')}")
        say(text)
        for p in m.get("problems") or []:
            say("   PROBLEM:", p)

    def save(self):
        data = {"game": self.a.game, "link": self.link, "matches": self.matches, "cases": self.cases}
        (self.out / "report.json").write_text(json.dumps(data, indent=1, default=str), encoding="utf-8")

    def close(self):
        for p in self.players.values():
            try:
                p.stop()
            except Exception:
                pass
        for proxy in self.proxies.values():
            try:
                proxy.close()
            except Exception:
                pass
        if self.server and self.server.poll() is None:
            self.server.terminate()
            try:
                self.server.wait(10)
            except subprocess.TimeoutExpired:
                self.server.kill()
        # nothing of ours may stay behind
        for p in self.players.values():
            if p.proc and p.proc.poll() is None:
                subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.proc.pid)], capture_output=True)
            for g in [e for e in p.events() if e["kind"] == "game_start"]:
                subprocess.run(["taskkill", "/F", "/PID", str(g["pid"])], capture_output=True)


def close_window(pid):
    """What the player's click on the window's X does: WM_CLOSE to the game's window. Never takes the focus."""
    import ctypes
    from ctypes import wintypes
    user32 = ctypes.windll.user32
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user32.EnumWindows(each, 0)
    for hwnd in found:
        user32.PostMessageW(hwnd, 0x0010, 0, 0)
    return len(found)


def kill_process(pid):
    return subprocess.run(["taskkill", "/F", "/PID", str(pid)], capture_output=True).returncode


RE_PERF = re.compile(r"\[fight-perf\] frame=(\d+) n=(\d+) fps=([\d.]+) speed=([\d.]+)% median=([\d.]+)ms p99=([\d.]+)ms")


def perf_of(log):
    """The game's own frame pacing lines: intervals between the fight's frames on the emulation thread."""
    try:
        text = log.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return {}
    rows = [dict(frame=int(m[1]), n=int(m[2]), fps=float(m[3]), speed=float(m[4]), median=float(m[5]), p99=float(m[6]))
            for m in RE_PERF.finditer(text)]
    if not rows:
        return {}
    n = sum(r["n"] for r in rows)
    return {"windows": len(rows), "n": n, "fps": round(sum(r["fps"] * r["n"] for r in rows) / n, 2),
            "median": round(sorted(r["median"] for r in rows)[len(rows) // 2], 3),
            "p99": round(max(r["p99"] for r in rows), 3), "rows": rows}


def hash_lines(folder):
    out = {}
    for f in folder.glob("net_hashes_*.log"):
        for line in f.read_text(encoding="utf-8", errors="replace").splitlines():
            m = re.match(r"NETHASH f=(\d+) h=([0-9a-f]+)", line)
            if m:
                out[int(m[1])] = m[2]
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default="t5ps2", choices=("t5ps2", "tag1"))
    ap.add_argument("--install", type=Path, required=True)
    ap.add_argument("--old-install", type=Path, help="plan oldbuild: a player folder with an older build of the game")
    ap.add_argument("--iso", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--players", type=Path, help="where the player folders are kept (default <out>/../players)")
    ap.add_argument("--plan", required=True, help="name of a plan in plans.py, or a JSON file")
    ap.add_argument("--rounds", type=int, default=0, help="T5L_ROUNDS of the test server (0 = its default)")
    ap.add_argument("--server-env", action="append", help="NAME=VALUE for the lobby server")
    ap.add_argument("--game-port", type=int, default=47900)
    ap.add_argument("--match-timeout", type=float, default=540,
                    help="seconds from the games' start to the lobby's result (a loaded PC loads for minutes)")
    ap.add_argument("--shot-frame", type=int, default=0, help="picture of both windows at this game frame")
    ap.add_argument("--rtts", type=float, nargs="*", help="plan line: round trips in ms")
    ap.add_argument("--loss", type=float, default=2.0, help="plan line: loss in percent")
    ap.add_argument("--only", nargs="*", help="plan cases: window kill dead")
    ap.add_argument("--count", type=int, default=0, help="plan ten: only the first N matches")
    ap.add_argument("--old-wait", type=float, default=25.0, help="plan oldbuild: seconds both search")
    ap.add_argument("--old-then-match", action="store_true", help="plan oldbuild: then a match with a third player")
    ap.add_argument("--setting", action="append", help="NAME=VALUE for every player's launcher settings.json")
    ap.add_argument("--game-env", action="append", help="NAME=VALUE for every game (test variables)")
    a = ap.parse_args()
    a.players = a.players or a.out.resolve().parent / "players"
    import plans
    test = Test(a)
    code = 1
    try:
        test.start_server()
        plans.run(test, a.plan)
        bad = [m for m in test.matches if m.get("problems")] + [c for c in test.cases if c.get("problems")]
        say(f"{len(test.matches)} matches, {len(test.cases)} cases, {len(bad)} with problems")
        code = 1 if bad else 0
    except Failure as error:
        say("FAILED:", error)
    finally:
        test.save()
        test.close()
    return code


if __name__ == "__main__":
    sys.exit(main())
