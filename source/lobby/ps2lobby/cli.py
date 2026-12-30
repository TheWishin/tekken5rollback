# SPDX-License-Identifier: MIT
"""Command-line client for a local lobby.

    python lobby/run.py cli --game tag1 --server 127.0.0.1:7811 --name NAME --quick

The game directory is the installation root containing game/build_id.txt.
Account passwords are read from the named environment variable.
"""
import argparse
import os
import sys

from . import proto, game
from .buildid import BuildInfo
from .client import LobbyClient

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))     # the ps2g-recomp checkout


def main(argv=None):
    ap = argparse.ArgumentParser(prog="python -m ps2lobby.cli", description=__doc__.split("\n\n")[0])
    ap.add_argument("--server", required=True)
    ap.add_argument("--name", required=True)
    ap.add_argument("--password-env", metavar="VAR", help="log in to an account; password in env VAR")
    ap.add_argument("--register-env", metavar="VAR", help="create an account; password in env VAR")
    ap.add_argument("--game-dir", default=ROOT, help="installation root with game/build_id.txt")
    ap.add_argument("--run-root", default=os.path.join(ROOT, "logs", "online"), help="one run dir per match below it")
    ap.add_argument("--delay", default="auto", help="rollback input delay: auto or 0..4 (the host's counts)")
    ap.add_argument("--pad", type=int, help="PS2G_NET_PAD: this player's device (-1 keyboard, 1.. gamepad)")
    ap.add_argument("--no-sound", action="store_true")
    ap.add_argument("--print-env", action="store_true", help="show connection settings without secrets and do not start the game")
    ap.add_argument("--stub", action="store_true", help="start tools/ps2_stub_game.py instead of the game (tests)")
    ap.add_argument("--elf-sha1", help="build identity without a game build (tests): with --code-id")
    ap.add_argument("--code-id", default="dev")
    ap.add_argument("--game-port", type=int, default=0)
    ap.add_argument("--tls-fingerprint", help="SHA-256 of the server's self-signed certificate (enables TLS)")
    ap.add_argument("--tls", action="store_true", help="TLS with a CA-signed server certificate")
    act = ap.add_mutually_exclusive_group(required=True)
    act.add_argument("--quick", action="store_true", help="quick match")
    act.add_argument("--ranked", action="store_true", help="ranked queue (accounts)")
    act.add_argument("--room", nargs="?", const="", metavar="NAME", help="open a room and wait")
    act.add_argument("--join", metavar="ROOM", help="join a room by id or name")
    act.add_argument("--challenge", metavar="PLAYER", help="challenge a player by name")
    act.add_argument("--wait", action="store_true", help="wait for (and accept) a challenge")
    act.add_argument("--list", action="store_true", help="print the lobby and exit")
    ap.add_argument("--winner", choices=("1", "2", "draw"), help="result to report if the game wrote none")
    ap.add_argument("--score", help="rounds, e.g. 3-1 (P1-P2)")
    ap.add_argument("--max-seconds", type=float, help="stop the game after this long (tests)")
    ap.add_argument("--env", default="", help="K=V;K=V more environment for the game (tests: scripted pads, "
                                              "PS2G_NET_END, PS2G_NET_SIM)")
    ap.add_argument("--sets", action="store_true", help="play ranked sets (best of 3, rated once): every game of the "
                    "set is played, the next one starts by itself")
    ap.add_argument("--game-envs", metavar="FILE", help="tests: one K=V;K=V line per game of a set (game N uses line "
                    "N, the last one after that), added to --env")
    ap.add_argument("--no-plates", action="store_true", help="no name plates in the game (PS2G_HUD_PLATES=0)")
    a = ap.parse_args(argv)

    try:
        build = BuildInfo(a.elf_sha1, a.code_id) if a.elf_sha1 else BuildInfo.from_out_dir(a.game_dir)
    except (OSError, ValueError) as e:
        print(f"Cannot read the game build: {e}")
        return 1
    c = LobbyClient(a.server, build, auto_ready=True, game_port=a.game_port,
                    tls=a.tls, tls_fingerprint=a.tls_fingerprint, blind_ready=True, sets=a.sets)
    a.game_no = 0
    try:
        w = c.connect()
        print(f"connected to {w['server']} (build {build.build_id}){': ' + w['motd'] if w.get('motd') else ''}")
        if a.register_env:
            c.register(a.name, os.environ[a.register_env])
        elif a.password_env:
            c.login(a.name, os.environ[a.password_env])
        else:
            c.login_guest(a.name)
        print(f"logged in as {c.me['name']} ({'guest' if c.me['guest'] else 'rating %d' % c.me['rating']}), "
              f"server ping {c.server_rtt or 0:.0f} ms")
        c.refresh()
        snap = c.next_event(5, ("lobby_state",)) or {}
        if a.list:
            for p in snap.get("players", []):
                same = "" if c.compatible(p) else "  [other build]"
                region = p.get("region", "?")
                print(f"  {p['name']:<16} [{region}] {p['status']:<8} {p['rating']:>5}  {p['rtt'] or '-':>6} ms{same}")
            for r in snap.get("rooms", []):
                print(f"  room {r['id']}  {r['name']!r} by {r['owner']['name']}  {r['status']}")
            return 0
        if a.quick:
            c.quick_match()
        elif a.ranked:
            c.ranked_match()
        elif a.room is not None:
            r = c.create_room(a.room or None)
            print(f"room {r['id']} open; waiting for an opponent")
        elif a.join:
            rid = next((r["id"] for r in snap.get("rooms", []) if a.join in (r["id"], r["name"])), a.join)
            c.join_room(rid)
        elif a.challenge:
            target = next((p for p in snap.get("players", []) if p["name"].lower() == a.challenge.lower()), None)
            if target is None:
                print(f"{a.challenge} is not online")
                return 1
            c.challenge(target["id"])
            print(f"challenged {target['name']}")
        else:
            print("waiting for a challenge")

        while True:
            ev = c.next_event(None)
            t = ev["t"]
            if t == "challenged" and a.wait:
                print(f"{ev['from']['name']} challenges you -- accepting")
                c.answer_challenge(ev["challenge"], True)
            elif t == "challenge_update" and ev["state"] in ("declined", "expired"):
                print(f"challenge {ev['state']}")
                return 1
            elif t == "match_found" and ev.get("blind"):
                ping = ev.get("ping") or {}
                print(f"opponent found -- ping about {ping['ms']} ms (through the server), accepting"
                      if ping.get("known") else "opponent found -- accepting")
            elif t == "match_reveal":
                print(f"opponent: {ev['opponent']['name']} ({ev['opponent']['rating']}) -- you are "
                      f"P{ev['slot'] + 1} ({ev['role']})")
            elif t == "match_found":
                print(f"opponent found: {ev['opponent']['name']} ({ev['opponent']['rating']}) -- you are "
                      f"P{ev['slot'] + 1} ({ev['role']})")
            elif t == "lag_check":
                print("lag check: " + ev["text"])
            elif t == "server_notice" and not ev.get("cleared"):
                print("server notice: " + ev["text"])
            elif t == "nat_status":
                print("  " + ev["text"])
            elif t == "match_cancel":
                print(f"match cancelled: {proto.scrub_addresses(str(ev['reason']))}")
                if not (a.quick or a.ranked or a.room is not None):
                    return 1
            elif t == "match_start":
                rc, r = play(c, ev, a)
                info = (r or {}).get("set") or {}
                if not (a.sets and info.get("rated") and info.get("state") == "active"):
                    return rc
                nxt = info.get("next") or {}
                print(f"set {info.get('wins', [0, 0])[0]}-{info.get('wins', [0, 0])[1]} -- game {nxt.get('number')} "
                      f"of {info.get('best_of')} starts by itself")
            elif t == "set_end":
                print(f"set over ({ev.get('reason')}): {ev.get('result')} {ev.get('wins')}")
                return 0
            elif t in ("disconnected", "kicked"):
                print(f"lobby connection lost: {proto.scrub_addresses(str(ev.get('reason')))}")
                return 1
            elif t in ("notice", "error"):
                print(f"[{ev.get('code')}] {proto.scrub_addresses(str(ev.get('msg')))}")
    except proto.LobbyError as e:
        print(f"lobby: {proto.scrub_addresses(str(e))}")       # (never an address in an error message)
        return 1
    except KeyboardInterrupt:
        return 130
    finally:
        c.close()


def _result(a):
    """(winner, score) from --winner/--score, else the player's answer; None = no result."""
    w = a.winner
    if not w and sys.stdin is not None and sys.stdin.isatty():
        try:
            w = input("Who won? 1 = P1 (host), 2 = P2 (join), draw, Enter = no result: ").strip().lower()
        except EOFError:
            w = ""
    if w not in ("1", "2", "draw"):
        return None
    sc = [int(x) for x in a.score.split("-")] if a.score else None
    return (None if w == "draw" else int(w) - 1), sc


def _game_env(a):
    """--env plus this game's line of --game-envs (a set's game N: line N)."""
    text = a.env
    if a.game_envs:
        with open(a.game_envs, encoding="utf-8") as f:
            lines = [ln.strip() for ln in f if ln.strip() and not ln.startswith("#")]
        if lines:
            text = ";".join(x for x in (text, lines[min(a.game_no, len(lines) - 1)]) if x)
    return dict(kv.split("=", 1) for kv in text.split(";") if "=" in kv)


def play(c, ev, a):
    """One game -> (exit code, the lobby's match_result or None)."""
    ticket = ev["ticket"]
    if a.print_env:
        print(f"match {ticket.match_id}: {ticket.summary()}; you are P{ticket.slot + 1} ({ticket.role})")
        for k, v in game.game_env(ticket, a.delay).items():
            if k != "PS2G_NET_KEY":
                print(f"{k}={v}")
        try:
            input("Press Enter to finish the connection test... ")
        except EOFError:
            pass
        res = _result(a)
        c.report_result(res[0] if res else None, res[1] if res else None, match_id=ticket.match_id, source="manual")
        r = c.next_event(120, ("match_result",))
    else:
        cmd = [sys.executable, "-I", os.path.join(ROOT, "lobby", "tools", "ps2_stub_game.py")] if a.stub else None
        extra = _game_env(a)
        a.game_no += 1
        setup = game.GameSetup(root=a.game_dir, run_root=a.run_root, delay=a.delay, sound=not a.no_sound, pad=a.pad,
                                 command=cmd, extra_env=extra, plates=not a.no_plates)
        out = game.PS2Match(c, setup, result_of=lambda watch, rc: _result(a), max_seconds=a.max_seconds).play(ev)
        s = out.get("summary") or {}
        print(f"game over (exit {out['rc']}): {'connected' if out['connected'] else 'never connected'}"
              f"{', ' + out['reason'] if out.get('reason') else ''}; frames {s.get('live', '-')}, hashes compared "
              f"{s.get('hashes', '-')}, mismatches {s.get('mismatches', '-')}; run dir {out['run_dir']}")
        g = out.get("game_result")
        if g:
            print(f"game result: {'draw' if g['winner'] is None else 'P%d won' % (g['winner'] + 1)} "
                  f"{g['score'][0]}-{g['score'][1]}, fighters {g['chars']}, stage {g['stage']}, frame {g['frames']}, "
                  f"hash {g['hash']} agreed {g['hash_agreed']}, desync {g['desync']}")
        r = out.get("lobby_result")
    if r:
        chg = r.get("rating") or {}
        me = r.get("you") or {}
        print(f"result {r['status']}{' (' + r['reason'] + ')' if r.get('reason') else ''}: winner "
              f"{'draw / none' if r['winner'] is None else 'P%d' % (r['winner'] + 1)}"
              f"{', rating %+.1f' % chg['delta'] if chg else ''}"
              f"{', rank %s -> %s' % ((chg.get('rank_before') or {}).get('rank'), (chg.get('rank_after') or {}).get('rank')) if chg else ''}"
              f"; you: rating {me.get('rating')} rank {me.get('rank')} tier {me.get('tier')}")
    return 0, r


if __name__ == "__main__":
    sys.exit(main())
