# SPDX-License-Identifier: MIT
"""Launch a PS2 match and turn a completed engine result into a lobby report.

Both launcher and CLI use game_env. The server has already resolved the stage,
teams, costumes and rounds in player order before the clients start the game.
"""
import json
import os
import re
import subprocess
import tempfile
import time

from . import proto
from .profile import GAME, TEAM, PROFILE

GAME_EXE = "ps2play.exe"


def game_env(ticket, delay="auto", bind=None, result_file=None):
    """The PS2G_* environment for one side of a lobby match (ticket: handover.MatchTicket). result_file: where
    the game writes its result (PS2G_RESULT_FILE; read it with read_game_result)."""
    peer = f"{ticket.peer[0]}:{int(ticket.peer[1])}"
    env = {}
    if ticket.role not in ("host", "join"):
        raise ValueError("Unknown role")
    if ticket.fight:
        parts = ticket.fight.split(",")
        side = r"[0-9]+[+][0-9]+" if TEAM == 2 else r"[0-9]+"
        if (len(parts) not in (5, 7) or parts[3] != str(ticket.rounds)
                or not all(re.fullmatch(side, s) for s in parts[:2] + parts[5:])
                or not all(re.fullmatch("[0-9]+", n) for n in parts[2:5])):
            raise ValueError("The fight does not match the ticket")
        env["PS2G_FIGHT"] = ticket.fight
    if ticket.names:
        env["PS2G_NET_NAMES"] = ticket.names
    if ticket.role == "host":
        env["PS2G_NET"] = f"host:{int(ticket.local_port)}"
        env["PS2G_NET_PEER"] = peer
    else:
        env["PS2G_NET"] = f"join:{peer}"
        env["PS2G_NET_PORT"] = str(int(ticket.local_port))
    if ticket.build:
        env["PS2G_NET_BUILD"] = ticket.build
    if ticket.key:
        env["PS2G_NET_KEY"] = ticket.key
    env["PS2G_NET_CARD"] = "none"  # fixed guest boot on both PCs, leave offline saves alone
    env["PS2G_NET_SEED"] = str(int(ticket.seed) & 0xFFFFFFFF)
    env["PS2G_NET_TIMEOUT"] = str(int(ticket.timeout))
    rounds = ticket.rounds
    if isinstance(rounds, bool) or not isinstance(rounds, int) or not 1 <= rounds <= 5:
        raise ValueError("PS2 rounds to win must be an integer from 1 to 5")
    env["PS2G_NET_ROUNDS"] = str(rounds)
    d = ticket.input_delay if ticket.input_delay is not None else delay
    env["PS2G_NET_DELAY"] = "auto" if d in (None, "", "auto") else str(max(0, min(4, int(d))))
    if bind is None:
        b = (os.environ.get("PS2G_NET_BIND") or os.environ.get("T5_NET_BIND", "")).strip()
        bind = b or None
    if bind:
        env["PS2G_NET_BIND"] = bind
    env["PS2G_NET_MATCH"] = ticket.match_id
    env["PS2G_NET_PATH"] = ticket.path
    env["PS2G_NET_RTT_MS"] = f"{ticket.rtt_ms:.1f}"
    result_file = result_file or ticket.result_file
    if result_file:
        env["PS2G_RESULT_FILE"] = str(result_file)
    return env


def hud_env(slot, you, opponent, plates=True):
    """The game's name plates (docs/PS2_RANKED.md): who is P1 and P2 with their lobby names and PS2 rank tiers, the same
    on both PCs (slot: this PC's side, 0 = P1 = host; you / opponent: the lobby's player briefs, match_start "you" /
    "opponent"). A guest has no rank (-1). plates False: PS2G_HUD_PLATES=0 (off)."""
    if not plates:
        return {"PS2G_HUD_PLATES": "0"}

    def name(p):
        text = "".join(ch for ch in str((p or {}).get("name") or "") if ch.isprintable() and ch != "|")
        return text.strip()[:16] or "?"

    def tier(p):
        t = (p or {}).get("tier")
        if (p or {}).get("guest") or isinstance(t, bool) or not isinstance(t, int) or not 0 <= t < 64:
            return -1
        return t
    sides = [you, opponent] if slot == 0 else [opponent, you]
    return {"PS2G_NET_NAMES": "|".join(name(p) for p in sides),
            "PS2G_HUD_RANKS": ",".join(str(tier(p)) for p in sides)}


# ------------------------------------------------------------------------------------------------ the game's result
RESULT_FILE = "ps2_result.json"
_ENDS = {"finished", "quit", "peer_quit", "peer_gone", "desync", "timeout", "build_mismatch", "error"}


def session_data(path, match_id):
    """The game's result file as it stands, {} while it is incomplete, stale or from another game."""
    try:
        with open(path, encoding="utf-8") as f:
            d = json.load(f)
    except (OSError, ValueError, RecursionError):
        return {}
    if (not isinstance(d, dict) or d.get("game", GAME) != GAME
            or (match_id is not None and d.get("match") != match_id)):
        return {}
    return d


def read_game_end(path, match_id=None):
    """Empty while the file is incomplete, stale or from another game."""
    return _end(session_data(path, match_id))


def _end(data):
    end = data.get("end")
    return end if isinstance(end, str) and end in _ENDS else ""


def end_report(end):
    """Keyword arguments for a report without a completed fight."""
    if end == "quit":
        return dict(source="quit", reason="quit")
    if end == "desync":
        return dict(source="manual", reason="desync", desync=1)
    if end in ("peer_quit", "peer_gone", "timeout"):
        return dict(source="disconnect", reason=end)
    return dict(source="crash", reason=end or "no_result")


def read_game_result(path, match_id=None):
    """Return a completed fight in lobby numbering, or None if it cannot count."""
    return _game_result(session_data(path, match_id))


def read_session(path, match_id):
    """Read result and end together, even if the runtime replaces the file during this poll."""
    data = session_data(path, match_id)
    return _game_result(data), _end(data)


def _game_result(d):
    if d.get("end") != "finished" or d.get("match_result_proven") is not True:
        return None
    raw, score = d.get("winner"), d.get("rounds")
    if type(raw) is not int or raw not in (0, 1, 2):
        return None
    if not (isinstance(score, list) and len(score) == 2 and all(type(x) is int and 0 <= x <= 5 for x in score)):
        return None
    if raw != (1 if score[0] > score[1] else 2 if score[0] < score[1] else 0):
        return None
    winner = raw - 1 if raw else None

    def lineup(name, valid):
        values = d.get(name)
        if isinstance(values, list) and len(values) == 2 * TEAM and all(type(x) is int and x in valid for x in values):
            return values
        return None

    chars = lineup("chars", {entry["id"] for entry in PROFILE["fighters"]})
    costumes = lineup("costumes", range(5))
    stage = d.get("stage")
    if type(stage) is not int or not any(x["id"] == stage for x in PROFILE["stages"]):
        stage = None
    desync = d.get("hash_mismatches", d.get("desync", 0))
    desync = desync if type(desync) is int and desync >= 0 else 0
    agreed = d.get("hash_agreed")
    h = d.get("hash")
    h = h.lower() if isinstance(h, str) and re.fullmatch("[0-9a-fA-F]{1,32}", h) else None
    frames = d.get("frames")
    frames = frames if type(frames) is int and frames >= 0 else None
    if agreed is False:
        desync = max(desync, 1)
    return {"winner": winner, "score": score, "chars": chars, "costumes": costumes, "stage": stage,
            "desync": desync, "hash": h, "hash_agreed": agreed if type(agreed) is bool else None, "frames": frames}


def game_result_report(res):
    """read_game_result's result -> the keyword arguments of client.report_result (source "game")."""
    kw = {"source": "game", "desync": res["desync"]}
    for k in ("hash", "frames", "chars", "costumes", "stage"):
        if res.get(k) is not None:
            kw[k] = res[k]
    return kw


def net_used(data):
    """What the game says it plays with (status.json, or its result file): {"netcode": "rollback" or "delay",
    "delay": frames}, from a result also "rollbacks" and the like. {} while it has not said it."""
    if not isinstance(data, dict):
        return {}

    def count(d, key):
        n = d.get(key)
        return n if type(n) is int and 0 <= n < 1 << 31 else None
    netcode, delay, runs = data.get("netcode"), count(data, "delay"), data.get("rollback")
    if netcode is None and "end" in data and delay is not None:     # a result: the counts are there with rollback only
        netcode = "rollback" if isinstance(runs, dict) else "delay"
    if netcode not in ("rollback", "delay") or delay is None or delay > 60:
        return {}
    out = {"netcode": netcode, "delay": delay}
    if netcode == "rollback" and isinstance(runs, dict):
        for name, key in (("rollbacks", "corrections"), ("replayed", "replayed"), ("deepest", "deepest"),
                          ("stalls", "stalls")):
            if count(runs, key) is not None:
                out[name] = count(runs, key)
    return out


def linked(status):
    """The game's status.json says that the opponent's game answered (its ping is -1 before that)."""
    ping = status.get("ping")
    return isinstance(ping, int) and not isinstance(ping, bool) and ping >= 0


# ------------------------------------------------------------------------------------------------ the game's logs
RE_CONNECTED = re.compile(r"connected \((host|join), P([12])\)")
RE_FAIL = re.compile(r"cannot connect \((\w+)\)")
RE_LOST = re.compile(r"peer lost \((\w+)\)")
RE_SUMMARY = re.compile(r"^NETSUMMARY( final)? live (\d+) logical (\d+): fps window ([\d.]+) run ([\d.]+);.*?"
                        r"rtt (-?\d+) ms \(\d+\) delay (-?\d+); hashes compared (\d+) mismatches (\d+); "
                        r"packets out (\d+) in (\d+)")
RE_DESYNC = re.compile(r"^NETDESYNC")
RE_END = re.compile(r"^NETEND f=(\d+)")


def parse_summary(line):
    m = RE_SUMMARY.search(line)
    if not m:
        return None
    return {"final": bool(m.group(1)), "live": int(m.group(2)), "logical": int(m.group(3)),
            "fps_window": float(m.group(4)), "fps_run": float(m.group(5)), "rtt_ms": int(m.group(6)),
            "delay": int(m.group(7)), "hashes": int(m.group(8)), "mismatches": int(m.group(9)),
            "packets_out": int(m.group(10)), "packets_in": int(m.group(11))}


class _Tail:
    def __init__(self, path):
        self.path = path
        self.pos = 0
        self.buf = b""

    def lines(self):
        try:
            with open(self.path, "rb") as f:
                f.seek(self.pos)
                data = f.read()
        except OSError:
            return []
        self.pos += len(data)
        data = self.buf + data
        parts = data.split(b"\n")
        self.buf = parts.pop()
        return [p.decode("utf-8", "replace").rstrip("\r") for p in parts]


class GameWatch:
    """What one PS2 game's run dir says about its netplay session."""

    def __init__(self, run_dir, match_id=None):
        self.match_id = match_id
        self.status = os.path.join(run_dir, "status.json")
        self.seen = None          # when the game wrote its first status (time.monotonic)
        self.playing = False
        self.net = [_Tail(os.path.join(run_dir, n)) for n in ("net_host.log", "net_join.log", "net.log")]
        self.frames = _Tail(os.path.join(run_dir, "rb_frames.log"))
        self.connected = False
        self.fail = None          # cannot connect (reason)
        self.lost = None          # peer lost (reason)
        self.summary = None       # the latest NETSUMMARY (dict)
        self.summaries = 0
        self.desync_lines = 0
        self.ended = None         # NETEND frame

    def poll(self):
        status = session_data(self.status, self.match_id)
        if status and self.seen is None:
            self.seen = time.monotonic()
        if linked(status):
            self.connected = True           # (the fight still loads: 20 to 30 s, longer on a slow PC)
        if status.get("phase") in ("fight", "round_over", "match_over"):
            self.connected = self.playing = True
        for ln in (ln for log in self.net for ln in log.lines()):
            if RE_CONNECTED.search(ln):
                self.connected = True
            m = RE_FAIL.search(ln)
            if m and self.fail is None:
                self.fail = m.group(1)
            m = RE_LOST.search(ln)
            if m and self.lost is None:
                self.lost = m.group(1)
        for ln in self.frames.lines():
            if ln.startswith("NETSUMMARY"):
                s = parse_summary(ln)
                if s:
                    self.summary = s
                    self.summaries += 1
            elif RE_DESYNC.match(ln):
                self.desync_lines += 1
            else:
                m = RE_END.match(ln)
                if m:
                    self.ended = int(m.group(1))
        return self

    @property
    def reason(self):
        return self.fail or self.lost


# ------------------------------------------------------------------------------------------------ starting the game
class GameSetup:
    """Launch the installed runtime or a test double in a fresh session directory."""

    def __init__(self, root=None, run_root=None, delay="auto", sound=True, pad=None, extra_env=None,
                 command=None, plates=True):
        self.root = os.path.abspath(root or os.getcwd())
        self.run_root = os.path.abspath(run_root or os.path.join(self.root, "logs", "online"))
        self.delay = delay
        self.sound = sound
        self.pad = pad
        self.extra_env = dict(extra_env or {})
        self.command = list(command) if command else None
        self.plates = plates

    def argv(self):
        if self.command:
            return list(self.command)
        return [os.path.join(self.root, "bin", "runtime", GAME_EXE), "--root", self.root, "--game", GAME]

    def start(self, ticket, attempt=0, hud=None):
        """Each attempt gets its own files. A previous crash cannot supply a result or control command."""
        if not ticket.fight:
            raise ValueError("Missing direct fight")
        name = f"{proto.file_safe(ticket.match_id)}_{ticket.role}_{attempt}_"
        os.makedirs(self.run_root, exist_ok=True)
        run_dir = tempfile.mkdtemp(prefix=name, dir=self.run_root)
        env = dict(self.extra_env)
        env.update(hud or {})
        env.update(game_env(ticket, self.delay, result_file=os.path.join(run_dir, RESULT_FILE)))
        if not self.sound or os.environ.get("PS2G_AUDIO_MUTE") == "1":
            env["PS2G_AUDIO_MUTE"] = "1"
        env["PS2G_NET_DIR"] = run_dir
        env["PS2G_CTL_DIR"] = run_dir
        if self.pad is not None:
            env["PS2G_NET_PAD"] = str(self.pad)
        full = {k: v for k, v in os.environ.items() if not k.startswith("PS2G_NET") and k != "PS2G_FIGHT"}
        full.update(env)
        with open(os.path.join(run_dir, "stdout.txt"), "wb") as out, open(os.path.join(run_dir, "stderr.txt"), "wb") as err:
            process = subprocess.Popen(self.argv(), cwd=run_dir, env=full, stdout=out, stderr=err,
                                       stdin=subprocess.DEVNULL, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        return process, run_dir, env


def stop(p, wait=10.0, root=None):
    """End the game. `root` = its folder: a compile this cuts off must not look like a crash of the graphics driver to the
    next start (the renderer's compiling.bin)."""
    if p is None or p.poll() is not None:
        return
    p.terminate()
    try:
        p.wait(wait)
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait(5)
    if root:
        try:
            os.remove(os.path.join(root, "game", "graphics", "compiling.bin"))
        except OSError:
            pass


# ------------------------------------------------------------------------------------------------ one match
class PS2Match:
    """Plays one lobby match with the PS2 game: start it from match_start, tell the server when the games hear each
    other, ask for the relay when the direct path stays silent (nat_fallback, a second match_start for the same match
    restarts the game), stop at NETEND or when the game exits, report the result.

    The game alone supplies scored results. A local quit, interrupted connection or crash is reported separately.
    Otherwise result_of(watch, rc) -> (winner, score) or None: who won (the player's answer, a test's fixed value);
    None = no result (reported as winner null)."""

    FALLBACK_AFTER = 40.0       # s since the game's first status without an answer from the other one -> ask for the relay
    POLL = 0.2

    def __init__(self, client, setup, result_of=None, log=print, stop_at_end=True, max_seconds=None):
        self.c = client
        self.setup = setup
        self.result_of = result_of
        self.log = log
        self.stop_at_end = stop_at_end
        self.max_seconds = max_seconds

    def _stop(self, p):
        stop(p, root=getattr(self.setup, "root", None))

    def play(self, ev):
        ticket = ev["ticket"]
        mid = ticket.match_id
        way = {"direct": "direct connection", "lan": "local network", "relay": "through the relay"}.get(ticket.path,
                                                                                                        ticket.path)
        self.log(f"match {mid}: {ticket.opponent.get('name', '?')} -- {way}, ping {ticket.rtt_ms:.0f} ms; "
                 f"you are P{ticket.slot + 1} ({ticket.role})")
        attempt = 0
        you = ev.get("you") or {"name": getattr(self.c, "name", None) or "", "guest": True}
        hud = hud_env(ticket.slot, you, ticket.opponent, getattr(self.setup, "plates", True))
        p, run_dir, env = self.setup.start(ticket, attempt, hud)
        self.log(f"  game started (run dir {run_dir})")
        watch = GameWatch(run_dir, mid)
        t0 = time.monotonic()
        told_started = told_playing = asked_fallback = False
        game_res = self.early_result = None
        try:
            while True:
                watch.poll()
                result_path = os.path.join(run_dir, RESULT_FILE)
                result, end = read_session(result_path, mid)
                game_res = result or game_res
                if game_res is not None:
                    watch.connected = watch.playing = True
                if watch.connected and not told_started:
                    told_started = True
                    self.log("  the two games are connected")
                    self._quiet(self.c.game_started, mid)
                if (watch.playing or watch.summaries) and not told_playing:
                    told_playing = True
                    self._quiet(self.c.game_playing, mid)
                if game_res is not None and self.stop_at_end:
                    w = game_res["winner"]
                    self.log(f"  the game says: {'draw' if w is None else 'P%d won' % (w + 1)} "
                             f"{game_res['score'][0]}-{game_res['score'][1]}")
                    try:
                        p.wait(timeout=1.0)
                    except subprocess.TimeoutExpired:
                        pass
                    watch.poll()
                    self._stop(p)
                    rc = p.poll()
                    break
                if (not watch.connected and not asked_fallback and ticket.path != "relay"
                        and (end == "timeout" or not end and watch.seen is not None
                             and time.monotonic() - watch.seen > self.FALLBACK_AFTER)):
                    asked_fallback = True
                    ok = self._quiet(self.c.nat_fallback, mid)
                    self.log(f"  nothing from the opponent's game; relay fallback {'granted' if ok else 'refused'}")
                # Either side can ask: the server then starts the match again for both of them.
                again = self._started_again(mid, 15 if asked_fallback and not watch.connected else 0) \
                    if ticket.path != "relay" and not watch.playing else None
                if again is not None:
                    self._stop(p)
                    ticket = again
                    attempt += 1
                    p, run_dir, env = self.setup.start(ticket, attempt, hud)
                    watch = GameWatch(run_dir, mid)
                    told_started = False
                    self.log("  game restarted on the relay")
                    continue
                if end and not game_res:
                    self._stop(p)
                    rc = p.poll()
                    break
                rc = p.poll()
                if rc is not None:
                    watch.poll()
                    break
                if watch.ended is not None and self.stop_at_end:
                    try:
                        p.wait(timeout=1.0)
                    except subprocess.TimeoutExpired:
                        pass
                    watch.poll()
                    self._stop(p)
                    rc = p.poll()
                    break
                if watch.reason in ("build_mismatch", "no_peer", "rejected"):
                    self._stop(p)
                    rc = p.poll()
                    break
                if self.max_seconds and time.monotonic() - t0 > self.max_seconds:
                    self._stop(p)
                    rc = p.poll()
                    break
                time.sleep(self.POLL)
        except BaseException:
            self._stop(p)
            raise
        # The process may publish the file between the last poll and exit.
        game_res = game_res or read_game_result(os.path.join(run_dir, RESULT_FILE), mid)
        return self._report(ticket, watch, rc, run_dir, game_res)

    def _started_again(self, mid, wait):
        """The new ticket when the server moved this match onto the relay."""
        ev = self.c.next_event(wait, ("match_start", "match_result"))
        if ev and ev["t"] == "match_result":
            self.early_result = ev
        elif ev and ev.get("ticket") is not None and ev["ticket"].match_id == mid:
            return ev["ticket"]
        return None

    def _lobby_result(self):
        return self.early_result or self.c.next_event(30, ("match_result",))

    def _quiet(self, fn, *args):
        try:
            return fn(*args)
        except proto.LobbyError:
            return None

    def _report(self, ticket, watch, rc, run_dir, game_res=None):
        s = watch.summary or {}
        out = {"match": ticket.match_id, "role": ticket.role, "rc": rc, "run_dir": run_dir,
               "connected": watch.connected, "reason": watch.reason, "summary": s, "ended": watch.ended,
               "desync_lines": watch.desync_lines, "game_result": game_res}
        if game_res is not None:
            kw = dict(game_result_report(game_res), match_id=ticket.match_id)
            if s:
                kw["desync"] = max(kw["desync"], s.get("mismatches", 0))
            try:
                self.c.report_result(game_res["winner"], game_res["score"], **kw)
                out["lobby_result"] = self._lobby_result()
            except proto.LobbyError as e:
                out["lobby_error"] = str(e)
            return out
        end = read_game_end(os.path.join(run_dir, RESULT_FILE), ticket.match_id)
        if end == "finished":
            end = "invalid_result"
        if not end and rc:
            end = "quit" if rc == 7 else "error"
        if end:
            out["reason"] = end
            try:
                self.c.report_result(None, None, match_id=ticket.match_id, **end_report(end))
                out["lobby_result"] = self._lobby_result()
            except proto.LobbyError as e:
                out["lobby_error"] = str(e)
            return out
        res = self.result_of(watch, rc) if self.result_of else None
        winner, score = (res if res else (None, None))
        reason = watch.reason or ("" if watch.connected else "no_peer")
        # disconnect: this game lost the opponent; manual: the player's answer, or no result (winner null)
        source = "disconnect" if watch.lost in ("peer_timeout", "peer_quit") and not res else "manual"
        kw = {"match_id": ticket.match_id, "source": source}
        if s:
            kw["desync"] = s.get("mismatches", 0)
            kw["frames"] = s.get("live", 0)
        if reason:
            kw["reason"] = reason
        try:
            self.c.report_result(winner, score, **kw)
            out["lobby_result"] = self._lobby_result()
        except proto.LobbyError as e:
            out["lobby_error"] = str(e)
        return out
