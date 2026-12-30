# SPDX-License-Identifier: MIT
"""Lobby ticket, optional socket transfer and the dormant legacy driver adapter.

The active PS2 launcher and command-line client both use game.game_env.
"""
import json
import os
from dataclasses import dataclass, field

from .i18n import N_, t


def match_unlocks(msg):
    """The match kind's unlocks for both games (T5_NET_UNLOCKS), from the lobby's match_start event -- the same
    on both PCs, never one player's setting. Competitive matches (ranked, a tournament set's games) stay as a
    fresh save: "closed" -- change it here to offer Jinpachi and the random cell there too. Everything else
    (casual quick matches, rooms, friend invites, their rematches): "open"."""
    if not isinstance(msg, dict) or msg.get("ranked") or ((msg.get("set") or {}).get("tournament")):
        return "closed"
    return "open"


def match_casual(msg):
    """Is this a casual match, where "Always see me on the left" counts (T5_NET_CASUAL, docs/NETPLAY.md "Always
    left")? The matches the players chose each other for -- the server marks them with match_start "casual" (a
    challenge, a friend's invite, a room that is not ranked, and their rematches; server/casual.py _casual_match).
    Never ranked, the Quick queue or a tournament set's game: there the sides stay the server's coin and both
    players see the game's own picture (the owner's rule, 1.1.9)."""
    if not isinstance(msg, dict) or msg.get("ranked") or ((msg.get("set") or {}).get("tournament")):
        return False
    return bool(msg.get("casual"))


@dataclass
class MatchTicket:
    match_id: str
    role: str                 # host | join
    slot: int                 # 0 = P1, 1 = P2
    local_port: int
    peer: tuple               # (ip, port) the game sends to
    path: str                 # direct | lan | relay
    rtt_ms: float
    jitter_ms: float
    delay: int
    rounds: int = 3
    ranked: bool = False
    opponent: dict = field(default_factory=dict)
    build: str = ""
    seed: int = 0
    result_file: str = ""
    timeout: int = 20
    key: str = field(default="", repr=False)
    input_delay: object = None   # ranked: the server's fixed rollback input delay (frames); None = the player's setting
    relay_name: str = ""         # path relay through a regional relay node: its name (the lobby server's own relay: "")
    unlocks: str = "closed"      # T5_NET_UNLOCKS: match_unlocks() of the match_start event
    casual: bool = False         # T5_NET_CASUAL: match_casual() of the match_start event
    _dup_socket: object = field(default=None, repr=False)
    fight: str = ""            # PS2G_FIGHT, already resolved by the server in P1/P2 order
    chars: tuple = ()          # one stable fighter or main+partner key per side
    costumes: tuple = ()
    stage: str = ""
    names: str = ""

    def game_env(self, result_file=None):
        from .game import game_env
        return game_env(self, result_file=result_file or self.result_file)

    def legacy_env(self, result_file=None):
        """Compatibility for the dormant in-game select and replay driver."""
        env = {
            "T5_NET_MODE": "host" if self.role == "host" else "join",
            "T5_NET_PORT": str(self.local_port),
            "T5_NET_PEER": f"{self.peer[0]}:{self.peer[1]}",
            "T5_NET_DELAY": str(self.delay),
            "T5_NET_TIMEOUT": str(self.timeout),
            "T5_NET_MATCH": self.match_id,
            "T5_NET_ROUNDS": str(self.rounds),
            "T5_NET_PATH": self.path,
            "T5_NET_RTT_MS": f"{self.rtt_ms:.1f}",
            "T5_NET_SEED": str(self.seed),
            "T5_NET_BUILD": self.build,
            "T5_NET_UNLOCKS": "open" if self.unlocks == "open" else "closed",
            "T5_NET_CASUAL": "1" if self.casual else "0",
        }
        if self.key:
            env["T5_NET_KEY"] = self.key
        if self.input_delay is not None:
            env["T5_RB_NET_DELAY"] = str(int(self.input_delay))
        rf = result_file or self.result_file
        if rf:
            env["T5_NET_RESULT_FILE"] = rf
        if self._dup_socket is not None:
            env["T5_NET_SOCKET_FILE"] = self.socket_file_path()
        return env

    # ---------------------------------------------------------------- socket handover (optional)
    def socket_file_path(self):
        import tempfile
        from .proto import file_safe
        return os.path.join(tempfile.gettempdir(), f"t5net-{file_safe(self.match_id)}.sock")

    def share_socket(self, pid, path=None):
        """Duplicate the punched socket into process `pid` (Windows) and write the blob for the
        game to `path` (default socket_file_path()). Closes this process's copy."""
        s = self._dup_socket
        if s is None:
            raise RuntimeError("this ticket was made with handover='port'")
        path = path or self.socket_file_path()
        blob = s.share(pid)
        tmp = path + ".tmp"
        with open(tmp, "w") as f:
            f.write(blob.hex())
        os.replace(tmp, path)
        s.close()
        self._dup_socket = None
        return path

    def release_socket(self):
        if self._dup_socket is not None:
            self._dup_socket.close()
            self._dup_socket = None

    def summary(self):
        how = {"direct": N_("direct connection"), "lan": N_("local network"), "relay": N_("through the lobby server")}
        if self.path == "relay" and self.relay_name:
            way = t("through the relay server {name}", name=self.relay_name)
        else:
            way = t(how[self.path]) if self.path in how else self.path
        return t("{name} -- {how}, ping {ms} ms, input delay {delay}", name=self.opponent.get("name", "?"),
                 how=way, ms=f"{self.rtt_ms:.0f}", delay=self.delay)


def read_result_file(path):
    """The game's result file -> (winner, score) or None if it is not there / not valid."""
    try:
        with open(path, encoding="utf-8") as f:
            d = json.load(f)
    except (OSError, ValueError):
        return None
    w = d.get("winner")
    sc = d.get("score")
    if w not in (0, 1, None):
        return None
    if sc is not None and not (isinstance(sc, list) and len(sc) == 2 and all(isinstance(x, int) for x in sc)):
        sc = None
    return w, sc
