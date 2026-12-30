# SPDX-License-Identifier: MIT
"""Launcher adapter for an online fight, including ranked sets and rematches."""
import json
import shutil
import tempfile
import time
from pathlib import Path

from . import game
from .i18n import N_, t

NETCODE_TEXT = {"rollback": N_("Rollback"), "delay": N_("Input delay")}


def forget_attempts(folder, days=2.0):
    """The folders of matches that a crash, a power cut or a game that closed too slowly left behind."""
    for old in Path(folder).glob("match-*"):
        try:
            if old.is_dir() and not old.is_symlink() and time.time() - old.stat().st_mtime > days * 86400:
                shutil.rmtree(old, ignore_errors=True)
        except OSError:
            pass


def frames_text(delay):
    ms = f"{delay * 16.7:.0f}"
    if delay == 1:
        return t("{count} frame  ({ms} ms)", count=delay, ms=ms)
    return t("{count} frames  ({ms} ms)", count=delay, ms=ms)


def net_text(net):
    """One line for the player about what the game really uses (game.net_used), "" before it has said it."""
    if not net:
        return ""
    return t("Netcode: {netcode}", netcode=t(NETCODE_TEXT[net["netcode"]])) + "  \u00b7  " + \
        (t("Input delay: {frames}", frames=frames_text(net["delay"])) if net["netcode"] == "rollback"
         else frames_text(net["delay"]))


class DirectDriver:
    """The game writes "ping": -1 into its status until the opponent's game has answered it, then the round trip. It
    connects first and loads the fight afterwards: 20 to 30 s, and longer on a slow PC. So the ping decides whether
    the two games hear each other, never the time until the fight."""
    LINK_WAIT = 40.0        # s since the game's first status without an answer: ask for the relay (a first start took 20 s on a busy PC)
    LOAD_LIMIT = 90.0       # s to reach the fight while the games do not hear each other
    STALL_LIMIT = 270.0     # s without a new frame while they do (the game waits up to 240 s for a slower PC)
    PREPARE_LIMIT = 240.0   # s a game may say that it still compiles its shaders: its frames wait, the line does not count as dead
    mode = "process"
    last_fps = None
    ctl_failures = 0

    def __init__(self, tab, launch, save_dir):
        self.tab, self.client = tab, tab.client
        self.launch, self.folder = launch, Path(save_dir)
        forget_attempts(self.folder)
        self.game = self.ticket = self.session_ticket = None
        self.game_state = self.stop_at = self.pending = None
        self.history, self.notes = [], []
        self.closed = False
        self.attempt = None
        self.net = {}           # what the running or the last game really uses (game.net_used)

    def game_running(self):
        return self.game is not None and self.game.running()

    def stop_game(self):
        if self.game_running():
            self.game.stop()
        self.game = self.stop_at = None
        if self.attempt is not None:
            self.attempt.cleanup()
            self.attempt = None

    def close(self):
        self.closed = True
        self.ticket = self.pending = None
        self.stop_game()

    def note(self, kind, **kw):
        self.notes.append(dict(kind=kind, **kw))

    def on_event(self, ev):
        if self.closed:
            return
        kind = ev["t"]
        if kind == "match_start":
            if not ev.get("ticket"):  # reconnecting to an ongoing match
                return
            self.stop_game()
            self.ticket = self.session_ticket = ev["ticket"]
            self.pending = None
            try:
                self._start(ev)
            except (OSError, RuntimeError, ValueError):
                self.stop_game()
                self.note("status", text=t("The game could not start; leaving the match."))
                self.tab.call(self.client.leave_match, self.ticket.match_id)
                self.ticket = None
        elif kind in ("match_cancel", "disconnected"):
            self.ticket = self.pending = None
            self.stop_game()
        elif kind == "match_result":
            self.ticket = self.pending = None
            self.game_state = "over"
            self.stop_game()
            if (ev.get("set") or {}).get("next"):
                self.tab.call(self.client.set_next, ev["match"], False)
        elif kind == "notice" and ev.get("code") == "result_pending":
            # The opponent's game is over before it ever answered ours (closed while ours still loads):
            # nobody will come. Without this the loading game stood there until LOAD_LIMIT.
            if self.ticket and ev.get("match") == self.ticket.match_id and not self.linked and not self.sent:
                self._log_net("the opponent left before the games were connected")
                self._report(None, None, **game.end_report("peer_quit"))
        elif kind == "rematch" and ev.get("state") == "offered":
            opponent = self.session_ticket.opponent if self.session_ticket else None
            self.note("rematch_offer", opponent=(opponent or {}).get("name", "?"), match=ev["match"])

    def _start(self, ev):
        ticket = self.ticket
        if not ticket.fight:
            raise ValueError("Missing direct fight")
        self.folder.mkdir(parents=True, exist_ok=True)
        # A relay retry reuses the match id. Never read an earlier attempt's result.
        self.attempt = tempfile.TemporaryDirectory(prefix="match-", dir=self.folder, ignore_cleanup_errors=True)
        directory = Path(self.attempt.name).resolve()
        self.path = directory / game.RESULT_FILE
        env = game.game_env(ticket, delay=self.tab.app.settings.get("input_delay", "auto"), result_file=self.path)
        env.update(PS2G_CTL_DIR=str(directory), PS2G_NET_DIR=str(directory))
        # Read for every match: a change in the settings counts from the next one. The two games agree on one netcode.
        self.wanted = "delay" if self.tab.app.settings.get("netcode") == "delay" else "rollback"
        env["PS2G_NET_ROLLBACK"] = "0" if self.wanted == "delay" else "1"
        self.net = {}
        self._log_net("no answer from the game yet")
        self.game = self.launch(env)
        if self.game is None:
            raise RuntimeError("launch failed")
        self.t0 = self.moved = time.monotonic()
        self.seen = self.frame = None       # when the game wrote its first status, and the frame it named last
        self.game_state = "loading"
        self.linked = self.started = self.fallback = self.sent = False

    def _net_said(self, data):
        net = game.net_used(data)
        if not net or net == self.net:
            return False
        self.net = net
        self.note("net", net=net, match=self.ticket.match_id)
        return True

    def _log_net(self, end, data=None):
        """logs/net.log, the problem report's "Last online match": numbers only, no names and no addresses."""
        net, ticket, data = self.net, self.ticket, data if isinstance(data, dict) else {}
        delay = f"input delay {net['delay']} frames" if net else "input delay unknown"
        rollbacks = net.get("rollbacks", "unknown" if net.get("netcode") != "delay" else 0)
        fixed = "no" if ticket.input_delay is None else ticket.input_delay
        lines = [f"netcode {net.get('netcode', 'unknown')}, {delay}, rollbacks {rollbacks}",
                 f"setting: {self.wanted}, delay {self.tab.app.settings.get('input_delay', 'auto')}; "
                 f"fixed by the lobby: {fixed}; the lobby's estimate: {ticket.delay} frames",
                 f"ping {ticket.rtt_ms:.0f} ms at the start, connection {ticket.path}, end: {end}"]
        if "replayed" in net:
            lines.append(f"frames run again {net['replayed']}, longest rollback {net.get('deepest', '?')} frames, "
                         f"frames waited {net.get('stalls', '?')}")
        more = [f"{key} {data[key]}" for key in ("rtt_ms", "fps", "frames", "hashes_compared", "hash_mismatches")
                if type(data.get(key)) in (int, float)]
        if more:
            lines.append(", ".join(more))
        try:
            (self.folder / "net.log").write_text("\n".join(lines) + "\n", encoding="utf-8")
        except OSError:
            pass

    def poll(self):
        now = time.monotonic()
        if self.stop_at is not None and now >= self.stop_at:
            self.stop_game()
        if self.ticket is not None and not self.sent:
            self._poll_game(now)
        notes, self.notes = self.notes, []
        return notes

    def _poll_game(self, now):
        ticket = self.ticket
        mid = ticket.match_id
        running = self.game_running()
        result, end = game.read_session(self.path, mid)
        data = game.session_data(self.path, mid) if end else {}
        try:
            status = json.loads(self.path.with_name("status.json").read_text(encoding="utf-8"))
        except (OSError, ValueError, RecursionError):
            status = None
        if not isinstance(status, dict) or status.get("match") != mid:
            status = {}
        if self._net_said(data or status) or end:
            self._log_net(end or "running", data)
        if status and self.seen is None:
            self.seen = now
        if status.get("frame") != self.frame:
            self.frame, self.moved = status.get("frame"), now
        preparing = status.get("graphics") == "preparing" and now - self.t0 < self.PREPARE_LIMIT
        if preparing:
            self.moved = now
        if not self.started and self.game_state != (state := "graphics" if preparing else "loading"):
            self.game_state = state
            self.note("game_state", state=state, match=mid)
        playing = result or status.get("phase") in ("fight", "round_over", "match_over")
        if not self.linked and (playing or game.linked(status)):
            self.linked = True
            self.tab.call(self.client.game_started, mid)
        if not self.started and playing:
            self.started = True
            self.tab.call(self.client.game_playing, mid)
            self.game_state = "fight"
            self.note("game_state", state="fight", match=mid)
        if result:
            self._report(result["winner"], result["score"], **game.game_result_report(result))
            return
        if not self.linked and ticket.path != "relay" and not self.fallback and (
                end == "timeout" or (running and not end and not preparing and self.seen is not None
                                     and now - self.seen >= self.LINK_WAIT)):
            self.fallback = True
            self.retry_until = now + 8

            def decided(ok):
                if self.ticket is ticket and not ok:
                    self.retry_until = 0
            self.tab.call(self.client.nat_fallback, mid, then=decided)
            return
        if self.fallback and not self.started and now < self.retry_until:
            return
        if end:
            self._report(None, None, **game.end_report("invalid_result" if end == "finished" else end))
        elif not running:
            code = getattr(getattr(self.game, "proc", None), "returncode", None)
            quit_game = code == 7 or getattr(self.game, "stopped_by_user", False)
            self._log_net("closed" if quit_game else "stopped without a result")
            self._report(None, None, **game.end_report("quit" if quit_game else "no_result"))
        elif not self.started and (now - self.moved >= self.STALL_LIMIT if self.linked
                                   else not preparing and now - self.t0 >= self.LOAD_LIMIT):
            self._report(None, None, **game.end_report("timeout"))

    def _report(self, winner, score, **kw):
        ticket = self.ticket
        if ticket is None or self.sent:
            return
        self.sent = True
        self.game_state = "over"
        self.stop_at = time.monotonic() + 5  # the peer may still need the last confirmed inputs
        details = dict(kw, winner=winner, score=score, match_id=ticket.match_id)
        self.history.append((ticket.match_id, details))
        self.note("status", text=t("Result sent; waiting for your opponent's report..."))
        client = self.client
        self.tab.call(lambda: client.report_result(**details))

    def rematch(self, mid, accept, swap=False):
        if self.session_ticket:
            mid = mid or self.session_ticket.match_id
            failed = getattr(self.tab, "rematch_failed", None) if accept else None
            self.tab.call(self.client.rematch, mid, accept, False, swap, **({"fail": failed} if failed else {}))

