# SPDX-License-Identifier: MIT
"""Launcher/lobby integration. Set PS2L_LOBBY_PATH to the development lobby folder when testing a worktree."""
import json
import os
from pathlib import Path
import shutil
import socketserver
import subprocess
import sys
import threading
from types import SimpleNamespace
import unittest
from unittest.mock import AsyncMock, Mock, patch


HERE = Path(__file__).resolve()
LAUNCHER = HERE.parents[1]
sys.path.insert(0, str(HERE.parent))
import scratch

BUILD = "1234567890abcdef"
LOOPBACK = "127.0.0.1"


def installation(work, game, package):
    """One installed profile, client only. Use the build owner's profiles when testing separate worktrees."""
    dest = work / "lobby/ps2lobby"
    (dest / "data").mkdir(parents=True)
    (work / "launcher").mkdir()
    for source, target in ((package, dest), (LAUNCHER, work / "launcher")):
        for path in source.glob("*.py"):
            shutil.copyfile(path, target / path.name)
    for path in (package / "data").glob("*.json"):
        shutil.copyfile(path, dest / "data" / path.name)
    path = Path(os.environ.get("PS2L_TEST_PROFILES", LAUNCHER.parent / "games")) / game / "profile.json"
    profile = json.loads(path.read_text(encoding="utf-8-sig"))
    if not profile.get("stages") and "PS2L_TEST_PROFILES" not in os.environ:
        # An early launcher checkout has just the disc metadata.
        defaults = json.loads((dest / "data" / (game + ".json")).read_text(encoding="utf-8"))
        for key in ("fighters", "stages"):
            profile[key] = [dict(row, index=row["id"]) for row in defaults[key]]
    target = work / "games" / game / "profile.json"
    target.parent.mkdir(parents=True)
    target.write_text(json.dumps(profile), encoding="utf-8")
    (work / "game").mkdir()
    (work / "game/game.dll").write_bytes(b"test")
    (work / "game/build_id.txt").write_text(BUILD, encoding="ascii")
    (work / "disc.iso").touch()


class Reply(socketserver.StreamRequestHandler):
    """Minimal TCP peer for the actual lobby client. No accounts, server code or external services."""

    def handle(self):
        for line in self.rfile:
            msg = json.loads(line)
            self.server.received.append(msg)
            if "rid" not in msg:
                continue
            reply = dict(t="ok", re=msg["rid"])
            if msg["t"] == "hello":
                reply.update(t="welcome", game=self.server.game, features=[], caps=[])
            if msg["t"] == "login":
                reply.update(you=dict(name="Tester", guest=True, status="idle"), token="fixture")
            self.wfile.write((json.dumps(reply) + "\n").encode("ascii"))


class OnlineTests(unittest.TestCase):
    def test_games(self):
        package = Path(os.environ.get("PS2L_LOBBY_PATH", LAUNCHER.parent / "lobby")) / "ps2lobby"
        if not package.is_dir():
            self.skipTest("Set PS2L_LOBBY_PATH to the PS2 lobby checkout")
        # The lobby binds protocol constants on import. Use a new process per
        # game, just as the two launchers do, with a disposable user profile.
        for game in ("t5ps2", "tag1"):
            with self.subTest(game=game), scratch.TemporaryDirectory() as work:
                work = str(work)
                installation(Path(work), game, package)
                env = {k: v for k, v in os.environ.items()
                       if not k.startswith(("PS2G_", "T5_", "TEKKEN4_", "RECOMPLAUNCHER", "PS2L_"))}
                for key in ("HOME", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "TMPDIR"):
                    env[key] = work
                other = "tag1" if game == "t5ps2" else "t5ps2"
                env.update(PS2L_GAME=other, PS2G_LOBBY_GAME=other, PS2L_RUNTIME=sys.executable,
                           T5_FIGHTERS_FILE="wrong-profile", T5_PAD_NAV="0",
                           PS2G_NET_BIND="127.0.0.1", PS2G_WINDOW_BACKGROUND="1",
                           PS2G_FW_CHECK="0", PS2G_PAD_NAV="0", PS2G_PORTMAP="0", PS2G_NOTIFY="0",
                           T5_NET_BIND="127.0.0.1", T5_FW_CHECK="0", T5_PORTMAP="0", T5_NOTIFY="0")
                subprocess.run([sys.executable, "-B", str(HERE), "--check", game, work],
                               check=True, timeout=45, env=env, cwd=work)


def check(game, work):
    sys.path.insert(0, str(work / "launcher"))
    import ps2_online as online
    from lobbylink import proto, profile, MatchTicket
    core = online.core
    assert online.P.id == proto.GAME == game
    assert proto.DEFAULT_PORT == {"t5ps2": 7801, "tag1": 7811}[game]
    assert Path(online.online_dir()) == work / online.P.online_dir
    assert profile.PROFILE_PATH == Path(online.P.path)
    assert len(profile.PROFILE["fighters"]) == len(online.P.fighters)
    assert len(profile.PROFILE["stages"]) == len(online.P.stages)
    assert isinstance(online.OnlineTab.pad_controls().refresh(), online.LobbyControls)
    info = online.build_info()
    assert info.as_wire()["id"] == BUILD
    assert info.as_wire()["game"] == game
    with patch.object(core, "build_id", return_value=""), unittest.TestCase().assertRaises(ValueError):
        online.build_info()
    player = lambda n, build, release: dict(id=n, build=build, release=release)
    same = lambda p: p["build"] == "a"
    me, old, new = player(1, "a", "0.1.0-beta.1"), player(2, "b", "0.0.9"), player(3, "c", "0.1.0-beta.2")
    for others, expected in (((), False), ((old,), False), ((new,), True), ((old, new), True),
                             ((new, player(4, "a", "0.1.0-beta.1")), False), ((player(5, "d", None),), False)):
        assert online.only_newer_players(dict(players=[me, *others]), 1, same, "0.1.0-beta.1") is expected, others
    app = SimpleNamespace(settings=dict(core.DEFAULTS, iso=str(work / "disc.iso"), sound=False, language="en",
                                       input_delay="3", router_ports=False), game=None)
    tab = online.OnlineTab.__new__(online.OnlineTab)
    tab.app, tab.parent, tab._closed, tab.driver = app, Mock(), False, None
    tab.cfg, tab.server_list, tab.fp_var = {}, [], Mock()
    tab.fp_var.get.return_value = ""
    tab.spec, tab.casual = online.tk_tab.tk_spectate.Spectating(tab), Mock()
    tab.call = lambda fn, *args, fail=None: fn(*args)
    tab._features = Mock()
    assert tab.game_ready()
    original = online.LobbyGame.command

    # Ended by the lobby after a match: the renderer's note of the shaders in work goes, a crash's note stays.
    note = Path(core.GAME_DIR, "graphics", "compiling.bin")
    note.parent.mkdir(parents=True, exist_ok=True)
    for code, kept in (("import time; time.sleep(30)", False), ("raise SystemExit(5)", True)):
        note.write_bytes(b"x")
        run = online.LobbyGame(app.settings)
        run.proc = subprocess.Popen([sys.executable, "-I", "-c", code])
        if kept:
            run.proc.wait(timeout=20)
        run.stop()
        assert run.proc.poll() is not None and note.exists() is kept, code
    note.unlink()

    def command(player):
        return [sys.executable, "-B", str(HERE), "--player", *original(player)[1:]]

    with socketserver.TCPServer((LOOPBACK, 0), Reply) as server, \
            patch.object(online.LobbyGame, "command", command), \
            patch.object(online.lobbylink.direct_driver, "tempfile", scratch):
        server.game, server.received = game, []
        threading.Thread(target=server.serve_forever, daemon=True).start()
        address = "%s:%d" % server.server_address
        tab.server_var = Mock()
        tab.server_var.get.return_value = address
        client = tab.client = tab._new_client(address, info)
        client._measure_server = AsyncMock()  # no UDP probes or public endpoints
        try:
            client.connect()
            assert client.login_guest("Tester")["guest"]
            assert server.received[0]["build"] == info.as_wire()
            assert server.received[1]["mode"] == "guest"
            tab._save_cfg = Mock()
            tab._remember_session("Tester", "fixture")
            assert tab._saved_session()["token"] == "fixture"
            tab.fp_var.get.return_value = "ab" * 32
            assert tab._saved_session() is None
            tab._make_driver()
            driver = tab.driver
            for i, mid in enumerate(("first", "second", "draw", "unproven", "stale")):
                line = "0,1,0,3,60" if game == "t5ps2" else "0+1,2+3,0,3,60"
                ticket = MatchTicket(mid, "host", 0, 12345, (LOOPBACK, 12346), "direct", 2, 0, 0,
                                     build=BUILD, seed=34, fight=line, names="Tester|Peer",
                                     input_delay=1 if i else None)
                app.settings["netcode"] = NETCODE[mid]      # changed between two matches: counts for the next one
                driver.on_event(dict(t="match_start", ticket=ticket, match=mid))
                assert app.game is not None
                player = app.game
                assert driver.net == {}
                try:
                    assert player.proc.wait(timeout=8) == 0, Path(core.LAST_RUN_LOG).read_text(encoding="utf-8")
                    said = [n["net"] for n in driver.poll() if n["kind"] == "net"]
                    driver.poll()
                    assert driver.net.get("netcode") == SAID[mid], (mid, driver.net)
                    assert said == ([driver.net] if driver.net else []), (mid, said)
                    log = (Path(core.LOG_DIR) / "net.log").read_text(encoding="utf-8")
                    assert log.startswith(LOG[mid]) and "Tester" not in log and LOOPBACK not in log, log
                    results = [m for m in server.received if m["t"] == "result" and m["match"] == mid]
                    assert len(results) == 1, results
                    result = results[0]
                    if mid in ("unproven", "stale"):
                        assert result["winner"] is None and result["source"] != "game"
                    elif mid == "draw":
                        assert result["winner"] is None and result["score"] == [3, 3]
                        assert result["source"] == "game" and result["desync"] == 0
                    else:
                        assert result["winner"] == 1 and result["score"] == [1, 3]
                        assert result["source"] == "game" and result["hash"] == "1234"
                    driver.on_event(dict(t="match_result", match=mid))
                    if i == 0:
                        driver.rematch(None, True)
                        assert any(m["t"] == "rematch" and m["match"] == mid and m["accept"]
                                   for m in server.received)
                finally:
                    if player.running():
                        player.stop()
                    tab._refresh_game(player)
                assert app.game is None and not core.run_lock_holder()
        finally:
            if tab.driver:
                tab.driver.close()
            client.close()
            server.shutdown()


NETCODE = dict(first="rollback", second="delay", draw="rollback", unproven="nonsense", stale="rollback")
SAID = dict(first="rollback", second="delay", draw="delay", unproven="rollback", stale=None)
LOG = dict(first="netcode rollback, input delay 2 frames, rollbacks 7", second="netcode delay, input delay 4 frames, rollbacks 0",
           draw="netcode delay, input delay 3 frames, rollbacks 0", unproven="netcode rollback, input delay 1 frames, rollbacks 0",
           stale="netcode unknown, input delay unknown, rollbacks unknown")


def fake_player():
    env = os.environ
    game = env["PS2L_GAME"]
    mid = env["PS2G_NET_MATCH"]
    assert sys.argv[2:] == ["--root", str(Path.cwd()), "--game", game]
    assert env["PS2G_AUDIO_MUTE"] == env["PS2G_WINDOW_BACKGROUND"] == "1"
    assert env["PS2G_NET"] == "host:12345" and env["PS2G_NET_PEER"] == LOOPBACK + ":12346"
    assert env["PS2G_NET_BUILD"] == BUILD and env["PS2G_NET_NAMES"] == "Tester|Peer"
    assert env["PS2G_FIGHT"] == ("0,1,0,3,60" if game == "t5ps2" else "0+1,2+3,0,3,60")
    assert env["PS2G_LOADING_TEXT"].startswith("Loading the match...\n")
    assert env["PS2G_NET_DELAY"] == ("3" if mid == "first" else "1")
    assert env["PS2G_NET_ROLLBACK"] == ("0" if mid == "second" else "1")
    result = dict(game=game, match=mid, end="finished", winner=2, rounds=[1, 3], hash="1234")
    if mid == "draw":
        result.update(winner=0, rounds=[3, 3])
    counts = lambda n: dict(corrections=n, replayed=2 * n, deepest=3, stalls=0)
    result.update(dict(first=dict(netcode="rollback", delay=2, rollback=counts(7)), second=dict(netcode="delay", delay=4),
                       draw=dict(delay=3), unproven=dict(delay=1, rollback=counts(0)), stale=dict(delay=2))[mid])
    if mid != "unproven":
        result["match_result_proven"] = True
    if mid == "stale":
        result["match"] = "first"
    path = Path(env["PS2G_RESULT_FILE"])
    assert path.parent == Path(env["PS2G_CTL_DIR"]) and not path.exists()
    path.write_text(json.dumps(result), encoding="utf-8")


if __name__ == "__main__":
    if sys.argv[1:2] == ["--check"]:
        check(sys.argv[2], Path(sys.argv[3]))
    elif sys.argv[1:2] == ["--player"]:
        fake_player()
    else:
        unittest.main()
