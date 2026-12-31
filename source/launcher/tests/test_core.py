# SPDX-License-Identifier: MIT
"""Launcher tests using only handmade ISO directory records and disposable files."""
import ctypes
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
from scratch import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import gameprofile
with patch.dict(os.environ, RECOMPLAUNCHER="0"):
    import ps2core as core


def disc_image(path, boot, raw, skip):
    """Write a small ISO 9660 directory in plain or raw CD sectors."""
    def record(name, sector, size):
        data = bytearray(33 + len(name))
        data[0] = len(data)
        struct.pack_into("<I", data, 2, sector)
        struct.pack_into("<I", data, 10, size)
        data[32] = len(name)
        data[33:] = name
        return data

    data = bytearray(raw * 21)

    def put(sector, contents, offset=0):
        pos = sector * raw + skip + offset
        data[pos:pos + len(contents)] = contents

    program = b"test fixture only"
    cnf = ("BOOT2 = cdrom0:\\" + boot + ";1\r\n").encode("ascii")
    put(16, b"\x01CD001\x01")
    put(16, record(b"\0", 18, 2048), 156)
    put(18, record(b"SYSTEM.CNF;1", 19, len(cnf)) + record((boot + ";1").encode("ascii"), 20, len(program)))
    put(19, cnf)
    put(20, program)
    path.write_bytes(data)
    return hashlib.sha256(program).hexdigest()


class CoreTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.settings = self.root / "settings.json"

    def test_wrong_game_wrong_pressing_and_matching_fixture(self):
        for game, other, raw, skip in (("t5ps2", "tag1", 2048, 0), ("tag1", "t5ps2", 2352, 24)):
            profile = gameprofile.load(game)
            with self.subTest(game=game), patch.object(core, "P", profile):
                path = self.root / (game + ".iso")
                self.assertEqual(core.accept_iso(path)[2], "missing")
                path.write_bytes(b"incomplete")
                self.assertFalse(core.accept_iso(path)[0])
                wrong = self.root / (game + "-wrong.iso")
                disc_image(wrong, gameprofile.load(other).boot, raw, skip)
                digest = disc_image(path, profile.boot, raw, skip)
                self.assertEqual(core.accept_iso(path)[2], "unreadable")  # mismatched size
                with patch.dict(profile.data["disc"], size=path.stat().st_size):
                    ok, explanation, kind = core.accept_iso(wrong)
                    self.assertFalse(ok)
                    self.assertEqual(kind, "other")
                    self.assertIn(profile.serial, explanation)
                    self.assertEqual(core.accept_iso(path)[2], "version")
                    with patch.dict(profile.data["disc"], boot_sha256=digest):
                        self.assertTrue(core.accept_iso(path)[0])
                        renamed = path.rename(path.with_suffix(".zip"))
                        self.assertEqual(core.accept_iso(renamed)[2], "unreadable")

    def test_cloud_placeholder_is_never_probed(self):
        with patch.object(core, "find_isos", return_value=["cloud.iso", "local.iso"]), \
                patch.object(core, "cloud_only", side_effect=[True, False]), \
                patch.object(core, "iso_disc_id", return_value=core.P.boot) as probe:
            self.assertEqual(core.scan_isos(), (["local.iso"], []))
            probe.assert_called_once_with("local.iso")

    def test_settings_types_ranges_and_preserved_external_keys(self):
        data = dict(volume=True, fullscreen="false", resolution="8k", filter="smooth", renderer="dx",
                    aspect="wide", input_delay="5", external={"keep": 42},
                    last_run={"ok": True, "time": "", "exit": False, "seconds": -1})
        self.settings.write_text(json.dumps(data), encoding="utf-8-sig")
        loaded = core.load_settings(self.settings)
        self.assertEqual(loaded, dict(core.DEFAULTS, filter="smooth"))
        loaded.update(volume=0, sound=False, language="de")
        core.save_settings(loaded, self.settings)
        self.assertEqual(core.load_settings(self.settings), loaded)
        self.assertEqual(core.read_json(self.settings)["external"], data["external"])
        self.assertFalse(self.settings.with_suffix(".json.tmp").exists())

    def test_interrupted_save_leaves_previous_settings_readable(self):
        core.save_settings(dict(core.DEFAULTS, volume=23), self.settings)
        with patch.object(os, "replace", side_effect=OSError("interrupted")):
            with self.assertRaises(OSError):
                core.save_settings(dict(core.DEFAULTS, volume=99), self.settings)
        self.assertEqual(core.load_settings(self.settings)["volume"], 23)

    def test_save_waits_for_a_scan_that_holds_the_file(self):
        real, calls = os.replace, []

        def busy(src, dst):
            calls.append(dst)
            if len(calls) < 3:
                raise PermissionError(13, "in use")
            real(src, dst)
        with patch.object(os, "replace", side_effect=busy):
            core.save_settings(dict(core.DEFAULTS, volume=41), self.settings)
        self.assertEqual(core.load_settings(self.settings)["volume"], 41)
        with patch.object(os, "replace", side_effect=PermissionError(13, "in use")), self.assertRaises(PermissionError):
            core.save_settings(dict(core.DEFAULTS, volume=42), self.settings)

    def test_damaged_settings_backed_up(self):
        for bad in (b"{", b"[]", b"\xff"):
            with self.subTest(bad=bad):
                self.settings.write_bytes(bad)
                loaded = core.load_settings(self.settings)
                self.assertTrue(loaded.pop("_warning"))
                self.assertEqual(loaded, core.DEFAULTS)
                self.assertEqual(self.settings.with_suffix(".json.bad").read_bytes(), bad)

    def test_first_start_and_recomplauncher_settings(self):
        with patch.object(core, "weak_pc", return_value=True):
            self.assertEqual(core.load_settings(self.settings)["resolution"], "native")
        self.settings.write_text('{"fullscreen":"true","sound":"false","iso":"old"}', encoding="ascii")
        with patch.object(core, "RECOMPLAUNCHER", True), patch.dict(os.environ, PS2G_ISO="new"):
            loaded = core.load_settings(self.settings)
            self.assertIs(loaded["fullscreen"], True)
            self.assertIs(loaded["sound"], False)
            self.assertEqual(loaded["iso"], "new")

    def test_player_settings_and_offline_environment(self):
        opts = dict(fullscreen=True, resolution="4k", filter="smooth", renderer="vulkan",
                    show_fps=True, aspect="16:9", vsync=False, volume=19, sound=False, aa=False, unlock_all=False)
        base = {"OTHER": "keep", "PS2G_NET": "unused", "PS2G_CTL_DIR": "unused", "PS2G_ISO": "stale"}
        with patch.dict(os.environ, PS2G_WINDOW_BACKGROUND="1"):
            env = core.game_env(opts, base=base)
        expected = dict(INTERNAL_RES="4k", FULLSCREEN="1", FILTER="smooth", RENDERER="vulkan", FPS="1",
                        ASPECT="16:9", VSYNC="0", VOLUME="19", AUDIO_MUTE="1", WINDOW_BACKGROUND="1", AA="off", UNLOCK_ALL="0",
                        CONTROLS=core.CONTROLS_FILE)
        self.assertEqual(env, {"OTHER": "keep", **{"PS2G_" + k: v for k, v in expected.items()}})
        self.assertEqual(core.game_env({"language": "de"}, base={})["PS2G_LANG"], "de")
        self.assertEqual([core.game_env({"aspect": a}, base={})["PS2G_ASPECT"] for a in core.ASPECTS],
                         ["4:3", "16:9", "stretched"])

    def test_loading_text_in_the_players_language(self):
        self.assertEqual(set(core.LOADING), {"en", "de", "es", "fr", "pt-BR", "ja", "ko"})
        for language, texts in core.LOADING.items():
            self.assertEqual(len(set(texts)), 3, language)
            for match in (True, False):
                big, small = core.loading_text({"language": language}, match).split("\n")
                self.assertEqual((big, small), (texts[0 if match else 1], texts[2]))
        self.assertIn(core.loading_text({"language": "auto"}, False).split("\n")[0], [x[1] for x in core.LOADING.values()])
        run = core.GameRun({})
        for extra, language, big in ((None, "de", "Spiel wird gestartet..."), ({"PS2G_NET": "host:1"}, "ja", "対戦を読み込んでいます..."),
                                     ({"PS2G_FIGHT": "0,1,0,3,60"}, "en", "Loading the match...")):
            run.s = dict(core.DEFAULTS, language=language)
            with patch.object(core, "active_build", return_value=None), patch.object(core, "run_lock_holder", return_value=None), \
                    patch.object(core, "take_run_lock"), patch.object(core, "open_run_log"), \
                    patch.object(run, "exe", "player.exe"), patch.object(core.subprocess, "Popen") as popen:
                run.start(extra)
            self.assertTrue(popen.call_args.kwargs["env"]["PS2G_LOADING_TEXT"].startswith(big + "\n"))

    def test_a_game_loads_until_its_first_picture(self):
        log = self.root / "last_run.log"
        with patch.object(core, "LAST_RUN_LOG", str(log)):
            run = core.GameRun({})
            run.started = core.time.time()
            self.assertTrue(run.loading())                     # no log yet
            log.write_bytes(b"launcher start\n[video] irongs\n")
            self.assertTrue(run.loading())
            log.write_bytes(b"launcher start\n[video] irongs\n[video] first picture\n")
            self.assertFalse(run.loading())
            log.unlink()
            self.assertFalse(run.loading())                    # it stays so
            run = core.GameRun({})
            run.started = core.time.time() - 121               # a log that never says it
            self.assertFalse(run.loading())
        video = (Path(__file__).parents[2] / "player" / "video.cpp").read_text("utf-8")
        self.assertIn(core.FIRST_PICTURE.decode(), video)      # the player program's own words

    def test_progress_eta_and_bad_lines(self):
        now = 0
        p = core.BuildProgress(clock=lambda: now)
        for bad in ("[2/1] link - invalid", "progress 23", "PROGRESS -5", "diagnostic: BUILD OK"):
            self.assertIsNone(p.feed(bad))
        self.assertEqual(p.feed("[1/2] check - Reading\r\n"), "step")
        self.assertEqual(p.step, (1, 2, "check", "Reading"))
        now = 2
        p.feed("PROGRESS 10")
        self.assertIsNone(p.eta())
        now = 5
        p.feed("PROGRESS 25 Checking")
        self.assertAlmostEqual(p.eta(), 15)
        p.feed("PROGRESS 3")
        self.assertEqual(p.percent, 25)
        p.feed("PROGRESS 110")
        self.assertEqual(p.percent, 100)
        self.assertIsNone(p.eta())
        self.assertEqual(p.feed("BUILD FAILED compile"), "result")
        self.assertEqual(core.build_outcome(0, p), ("failed", "compile"))
        self.assertEqual(core.build_outcome(0, p, cancelled=True), ("cancelled", "cancelled"))

    def test_partial_build_artifacts(self):
        dll, build_id = self.root / "game.dll", self.root / "build_id.txt"
        with patch.multiple(core, GAME_DLL=str(dll), BUILD_ID_FILE=str(build_id)):
            dll.touch()
            build_id.write_text("1234567890abcdef", encoding="ascii")
            self.assertFalse(core.game_built())
            dll.write_bytes(b"placeholder")
            for bad in ("", "short", "0" * 17, "g" * 16):
                build_id.write_text(bad, encoding="ascii")
                self.assertFalse(core.game_built())
            self.assertEqual(core.build_outcome(0), ("failed", "no_result"))

    def test_an_update_that_changes_the_programs_asks_for_a_new_build(self):
        root = self.root / "install"
        program, dll = root / "bin/runtime/ps2play.exe", root / "game/game.dll"
        for path, data in ((program, b"one"), (dll, b"dll"), (root / "game/build_id.txt", b"1234567890abcdef")):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        state = root / "state.json"

        def built():
            info = program.stat()
            state.write_text(json.dumps({"complete": True, "files": {"bin/runtime/ps2play.exe": [
                info.st_size, info.st_mtime_ns, hashlib.sha256(program.read_bytes()).hexdigest()]}}), "utf-8")
            core._outdated.clear()              # (a new start of the launcher)
        with patch.multiple(core, ROOT=str(root), GAME_DLL=str(dll), BUILD_STATE=str(state),
                            BUILD_ID_FILE=str(root / "game/build_id.txt")):
            built()
            self.assertTrue(core.game_built())
            os.utime(program, ns=(1, 1))        # the same program unpacked again
            core._outdated.clear()
            self.assertTrue(core.game_built())
            for change in (lambda: program.write_bytes(b"two"), lambda: program.write_bytes(b"three"), program.unlink):
                change()
                core._outdated.clear()
                self.assertFalse(core.game_built())
                self.assertIn("rebuild", [kind for kind, _ in core.play_problems(dict(core.DEFAULTS))])
            program.write_bytes(b"three")
            built()                             # BUILD GAME
            self.assertTrue(core.game_built())
            for text in ("", "[]", "{}", '{"complete": true, "files": {"x": 1}}'):
                state.write_text(text, "utf-8")
                self.assertTrue(core.game_built(), text)        # a state nobody can read: the build script decides

    def test_stale_lock_reused_pid_and_corrupt_markers(self):
        lock, mark = self.root / "run.lock", self.root / "build_running.json"
        pid = os.getpid() + 1
        with patch.multiple(core, RUN_LOCK=str(lock), BUILD_MARK=str(mark)), \
                patch.object(core, "process_start", return_value=900):
            for line in ("", "invalid", "-1 0", "%d 899 play" % pid, "9999999999 900 play"):
                lock.write_text(line, encoding="ascii")
                self.assertEqual(core.run_lock_holder(), "")
            lock.write_text("%d 900 play" % pid, encoding="ascii")
            self.assertTrue(core.run_lock_holder())
            mark.write_text(json.dumps({"pid": pid, "start": 899}), encoding="ascii")
            self.assertEqual(core.interrupted_build()["pid"], pid)
            self.assertFalse(mark.exists())
            for path in (mark, mark.with_suffix(".json.tmp")):
                path.write_text("{", encoding="ascii")
                self.assertIsNotNone(core.interrupted_build())
                self.assertFalse(path.exists())
                self.assertIsNone(core.interrupted_build())


class LinuxStart(unittest.TestCase):
    """Under Proton the launcher tells the start script that it came up (ps2core.linux_start)."""

    def start(self, root, wine="11.0", fonts=None):
        calls = []
        with patch.object(core, "wine_version", lambda: wine), \
                patch.object(core, "wine_fonts", side_effect=fonts):
            done = core.linux_start(root, run=lambda command, **kw: calls.append((command, kw["cwd"])))
        return done, calls

    def test_mark_and_execute_bit(self):
        self.assertIsInstance(core.ROOT, str)           # what the launcher hands over: not a Path
        with TemporaryDirectory() as root:
            self.assertEqual(self.start(root), (True, []))
            self.assertTrue(os.path.isfile(os.path.join(root, "logs", "launcher", "linux-opened")))
            with open(os.path.join(root, "play-on-linux.sh"), "w"):
                pass
            done, calls = self.start(root, fonts=OSError("registry"))
            self.assertEqual((done, len(calls), calls[0][1]), (True, 1, root))
            self.assertEqual(calls[0][0][-3:], ["/bin/chmod", "755", "play-on-linux.sh"])

    def test_the_linux_name_is_wines_answer(self):
        kept, asked = ctypes.create_string_buffer("/home/pläyer/x y.sh".encode()), []

        def ask(path):
            asked.append(path)
            return ctypes.addressof(kept) if path.endswith(".sh") else None
        kernel = Mock(wine_get_unix_file_name=Mock(side_effect=ask))
        self.assertEqual(core.linux_path(os.path.join("here", "x y.sh"), kernel), "/home/pläyer/x y.sh")
        self.assertEqual(asked, [os.path.abspath(os.path.join("here", "x y.sh"))])
        self.assertIsNone(core.linux_path("nothing", kernel))
        self.assertIsNone(core.linux_path("x.sh", object()), "Windows has no such function")

    def test_nothing_on_windows_and_no_stop_in_a_folder_that_cannot_be_written(self):
        with TemporaryDirectory() as root:
            self.assertEqual(self.start(root, wine=None), (False, []))
            self.assertEqual(os.listdir(root), [])
            with open(os.path.join(root, "logs"), "w"):  # no folder can be made there
                pass
            self.assertEqual(self.start(root), (True, []))


if __name__ == "__main__":
    unittest.main()
