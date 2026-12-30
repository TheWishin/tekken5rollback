# SPDX-License-Identifier: MIT
"""The preparation of the graphics before the first match, with a stand-in for the player program."""
import json
from pathlib import Path
import sys
import time
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_lifecycle


class Graphics(test_lifecycle.Lifecycle):
    def setUp(self):
        super().setUp()
        with patch.dict(sys.modules, ps2core=self.c):
            sys.modules.pop("graphics_ready", None)
            import graphics_ready
        sys.modules.pop("graphics_ready", None)
        self.g = graphics_ready
        self.game = Path(self.c.GAME_DIR)
        self.game.mkdir(exist_ok=True)
        (self.game / "game.dll").write_bytes(b"x")
        (self.game / "build_id.txt").write_text("0123456789abcdef", encoding="ascii")
        card = patch.object(self.g, "cards", lambda: self.cards)
        self.cards = [["A card", "1.0"]]
        card.start()
        self.addCleanup(card.stop)
        self.seen = []
        self.p = self.g.Preparation(lambda percent, code: self.seen.append((percent, code)))
        command = self.p.command
        self.p.command = lambda s: [sys.executable, "-I", "-B", str(test_lifecycle.TESTS / "fake_prepare.py"), *command(s)[1:]]
        self.addCleanup(self.p.stop)

    def run_one(self, mode, settings=None, again=False):
        (self.game / "mode").write_text(mode)
        self.seen.clear()
        started = self.p.start(settings or self.settings, again)
        until = time.monotonic() + 20
        while mode != "wait" and self.p.running() and time.monotonic() < until:
            time.sleep(0.01)
        return started

    def starts(self):
        path = self.game / "starts"
        return len(path.read_text()) if path.exists() else 0

    def test_once_and_again_when_it_cannot_fit_any_more(self):
        self.assertTrue(self.run_one("0"))
        self.assertEqual(self.seen, [(5, None), (60, None), (60, 0)])
        self.assertFalse(self.run_one("0"))
        for change in (dict(resolution="native"), dict(aa=not self.settings["aa"]), dict(renderer="d3d11")):
            self.assertTrue(self.run_one("0", dict(self.settings, **change)), change)
        self.assertFalse(self.run_one("0", dict(self.settings, renderer="d3d11", volume=3, fullscreen=True)))
        self.cards = [["A card", "2.0"]]
        self.assertTrue(self.run_one("0"))
        self.assertFalse(self.run_one("0", dict(self.settings, renderer="software")))
        self.assertEqual(self.starts(), 5)

    def test_a_failure_waits_for_the_next_search_or_start(self):
        for code in ("13", "15", "5"):
            self.p.failed.clear()
            self.assertTrue(self.run_one(code))
            self.assertEqual(self.seen[-1], (60, int(code)))
            self.assertFalse(self.run_one("0"))
            self.assertTrue(self.c.game_built())
            self.assertTrue(self.run_one(code, again=True))
        self.assertTrue(self.run_one("0", again=True))
        self.assertTrue(self.g.fits(self.settings))

    def test_a_game_that_started_is_no_failure(self):
        self.assertTrue(self.run_one("16"))
        self.assertFalse((self.game / "graphics" / "compiling.bin").exists())
        self.assertTrue(self.run_one("0"))

    def test_stopped_in_the_middle_starts_over(self):
        self.assertTrue(self.run_one("wait"))
        until = time.monotonic() + 20
        while not self.starts() and time.monotonic() < until:
            time.sleep(0.02)
        proc = self.p.proc
        self.assertTrue(self.p.start(self.settings))       # the same one goes on
        self.assertIs(self.p.proc, proc)
        self.p.stop()
        self.assertIsNotNone(proc.poll())
        self.assertFalse((self.game / "graphics" / "compiling.bin").exists())
        self.assertFalse(self.g.fits(self.settings))
        self.assertTrue(self.run_one("0"))

    def test_never_beside_a_game_or_a_build(self):
        with patch.object(self.c, "run_lock_holder", return_value=1234):
            self.assertFalse(self.run_one("0"))
        with patch.object(self.c, "active_build", return_value=True):
            self.assertFalse(self.run_one("0"))
        (self.game / "game.dll").unlink()
        self.assertFalse(self.run_one("0"))
        self.assertEqual(self.starts(), 0)

    def test_a_broken_note_is_no_note(self):
        self.assertTrue(self.run_one("0"))
        for text in ("{", "[]", json.dumps({"key": 3})):
            Path(self.g.READY).write_text(text)
            self.assertFalse(self.g.fits(self.settings))


for name in [n for n in dir(test_lifecycle.Lifecycle) if n.startswith("test_")]:
    setattr(Graphics, name, None)       # only its fixture
if __name__ == "__main__":
    unittest.main()
