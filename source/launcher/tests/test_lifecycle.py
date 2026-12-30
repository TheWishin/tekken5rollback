# SPDX-License-Identifier: MIT
"""Real subprocess tests in disposable installations. No player, compiler, GUI or game data required."""
import importlib.machinery
import importlib.util
import os
from pathlib import Path
import queue
import shutil
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
from scratch import TemporaryDirectory

TESTS = Path(__file__).resolve().parent
sys.path.insert(0, str(TESTS.parent))
import gameprofile


class Pump(unittest.TestCase):
    def test_an_error_in_one_message_does_not_stop_the_launcher(self):
        launcher = Path(__file__).resolve().parents[1] / "ps2_launcher.pyw"
        loader = importlib.machinery.SourceFileLoader("launcher_window", str(launcher))
        spec = importlib.util.spec_from_loader(loader.name, loader)
        window = importlib.util.module_from_spec(spec)
        loader.exec_module(window)
        app = SimpleNamespace(q=queue.Queue(), _closing=False, pump="pump", after=Mock(return_value="timer"),
                              ev_bad=Mock(side_effect=KeyError("x")), ev_good=Mock())
        app.q.put(("bad", ()))
        app.q.put(("good", (1,)))
        with self.assertRaises(KeyError):
            window.App.pump(app)
        app.after.assert_called_once_with(100, "pump")
        window.App.pump(app)
        app.ev_good.assert_called_once_with(1)


class Lifecycle(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory(prefix="Launcher ü ")
        self.addCleanup(work.cleanup)
        self.root = root = Path(work.name).resolve()
        self.iso = root / "Disc ü.iso"
        self.iso.touch()
        env = {key: str(root) for key in ("HOME", "USERPROFILE", "TEMP", "TMP", "TMPDIR", "APPDATA", "LOCALAPPDATA")}
        env.update(TEST_INSTALL=str(root), RECOMPLAUNCHER="0", PS2L_RUNTIME=sys.executable,
                   PS2L_BUILD_SCRIPT=str(TESTS / "fake_build.py"), PS2L_GAME="t5ps2",
                   PS2G_WINDOW_BACKGROUND="1", PS2G_AUDIO_MUTE="1", PS2G_NET="unused",
                   PS2G_NET_KEY="unused", PS2G_FIGHT="unused", PS2G_CTL_DIR="unused")
        context = patch.dict(os.environ, env)
        context.start()
        self.addCleanup(context.stop)
        # Import a private copy so all derived paths, including lock files, point at the test installation.
        (root / "launcher").mkdir()
        path = shutil.copyfile(TESTS.parent / "ps2core.py", root / "launcher/ps2core.py")
        spec = importlib.util.spec_from_file_location("fixture_core", path)
        self.c = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.c)
        self.profile("t5ps2")
        self.settings = dict(self.c.DEFAULTS, iso=str(self.iso), sound=False, resolution="1440p")

    def profile(self, game):
        self.c.P = gameprofile.load(game)
        self.assertTrue(self.c.P.ok)
        os.environ["PS2L_GAME"] = game

    def player(self, mode):
        os.environ["TEST_PLAYER"] = mode
        run = self.c.GameRun(self.settings)
        command = run.command()
        self.assertEqual(command[0], sys.executable)
        run.command = lambda: [sys.executable, "-I", "-B", str(TESTS / "fake_player.py"), *command[1:]]
        return run

    def build(self, mode):
        c = self.c
        os.environ["TEST_BUILD"] = mode
        cmd = c.build_command(str(self.iso), jobs=2, force=True)
        self.assertEqual(cmd[-3:], ["--jobs", "2", "--force"])
        proc = c.start_build(cmd)
        progress = c.BuildProgress()
        try:
            if mode == "wait":
                progress.feed(proc.stdout.readline().decode())
                progress.feed(proc.stdout.readline().decode())
                self.assertEqual(progress.percent, 25)
                if os.name == "nt":
                    self.assertTrue(c.active_build())
                    self.assertIsNone(c.interrupted_build())
                    with self.assertRaises(BlockingIOError):
                        c.start_build(cmd)
                    with self.assertRaises(BlockingIOError):
                        self.player("0").start()
                c.kill_tree(proc)
            raw, _ = proc.communicate(timeout=15)
            for line in raw.decode().splitlines():
                progress.feed(line)
            if mode == "crash":
                self.assertEqual(proc.returncode, 55)
                self.assertIsNone(progress.result)
                self.assertEqual(c.interrupted_build()["pid"], proc.pid)
            if mode == "ok":
                self.assertEqual((progress.percent, progress.result), (100, "ok"))
                self.assertEqual(progress.step, (2, 2, "link", "Linking"))
            if mode == "wait":
                self.assertNotIn(proc.returncode, (0, 99))
            return c.build_outcome(proc.returncode, progress, cancelled=mode == "wait")
        finally:
            if proc.poll() is None:
                c.kill_tree(proc)
                proc.wait(timeout=10)
            c.close_build(proc)
            self.assertFalse(Path(c.BUILD_MARK).exists())

    def test_build_failure_codes_and_crash_then_retry(self):
        for mode, kind, reason in (("wrong_disc", "wrong_disc", "wrong_disc"), ("compile", "failed", "compile"),
                                   ("no_space", "no_space", "no_space"), ("cancelled", "cancelled", "cancelled"),
                                   ("crash", "failed", "failed"), ("missing", "failed", "no_result")):
            with self.subTest(mode=mode):
                self.assertEqual(self.build(mode), (kind, reason))
                self.assertFalse(self.c.game_built())
        self.assertEqual(self.build("ok"), ("ok", ""))

    def test_cancel_active_build_then_retry(self):
        self.assertEqual(self.build("wait"), ("cancelled", "cancelled"))
        self.assertEqual(self.build("ok"), ("ok", ""))

    def test_both_profiles_build_play_and_missing_disc(self):
        for game in ("t5ps2", "tag1"):
            with self.subTest(game=game):
                self.profile(game)
                self.assertEqual(self.build("ok"), ("ok", ""))
                self.assertEqual(self.c.build_id(), "0123456789abcdef")
                self.assertEqual(self.c.play_problems(self.settings), [])
                record = self.player("0").start().wait()
                self.assertEqual((record["ok"], record["exit"]), (True, 0))
                self.assertIn("fixture player " + game + " 0", self.c.tail_lines(record["log"]))
                self.assertFalse(Path(self.c.RUN_LOCK).exists())
                self.iso.unlink()
                self.assertEqual([k for k, _ in self.c.play_problems(self.settings)], ["disc"])
                self.iso.touch()
                Path(self.c.GAME_DLL).unlink()

    def test_crash_exit_notes_log_rotation_and_settings(self):
        c = self.c
        for mode, code, ok, note in (("6", 6, False, "responding"), ("7", 7, True, "closed"),
                                     ("13", 13, False, "graphics"), ("crash", 55, False, "0x00000037")):
            with self.subTest(mode=mode):
                record = self.player(mode).start().wait()
                self.assertEqual((record["exit"], record["ok"]), (code, ok))
                self.assertIn(note, record["note"])
                self.assertFalse(Path(c.RUN_LOCK).exists())
                c.save_settings(dict(self.settings, last_run=record))
                self.assertEqual(c.load_settings()["last_run"], record)
        self.assertIn("fixture player t5ps2 13", c.tail_lines(c.PREVIOUS_RUN_LOG))
        self.assertIn("fixture player t5ps2 crash", c.tail_lines(c.LAST_RUN_LOG))

    def test_only_a_crash_leaves_the_mark_of_one(self):
        # The renderer's note of the shaders in work: after a stop by the launcher it must not count against the driver.
        note = Path(self.c.GAME_DIR, "graphics", "compiling.bin")
        note.parent.mkdir(parents=True)
        for mode, kept in (("wait", False), ("crash", True)):
            with self.subTest(mode=mode):
                note.write_bytes(b"x")
                run = self.player(mode).start()
                if mode == "wait":
                    run.stop()
                    self.assertIsNotNone(run.proc.poll())
                    self.assertFalse(note.exists())
                run.wait()
                run.stop()
                self.assertEqual(note.exists(), kept)

    def test_second_instance_blocked_stop_and_recover(self):
        c = self.c
        run = self.player("wait").start()
        try:
            self.assertTrue(c.run_lock_holder().startswith(str(run.proc.pid) + " "))
            with self.assertRaises(BlockingIOError):
                self.player("0").start()
            with self.assertRaises(BlockingIOError):
                c.start_build(c.build_command(str(self.iso)))
            self.assertTrue(run.running())
        finally:
            run.stop()
            record = run.wait()
        self.assertTrue(record["ok"])
        self.assertIn("stopped", record["note"])
        self.assertFalse(Path(c.RUN_LOCK).exists())
        self.assertEqual(self.player("0").start().wait()["exit"], 0)


if __name__ == "__main__":
    unittest.main()
