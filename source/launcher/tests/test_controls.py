# SPDX-License-Identifier: MIT
"""Player input and launcher startup checks without a window."""
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
from scratch import TemporaryDirectory
from ps2_controls import bind, keyboard_overlap
from ps2_controls_ini import Controls, presets_for
import updater


class ControlsTests(unittest.TestCase):
    def test_presets_round_trip_for_each_player(self):
        with TemporaryDirectory() as work:
            path = Path(work) / "controls.ini"
            for kind in ("keys", "pad"):
                for name, _ in presets_for(kind):
                    for player in range(2):
                        with self.subTest(player=player, kind=kind, name=name):
                            model = Controls()
                            other = model.effective(1 - player, kind)
                            model.apply_preset(player, kind, name)
                            model.save(path)
                            restored = Controls.load(path)
                            self.assertEqual(model.effective(player, kind), restored.effective(player, kind))
                            self.assertEqual(other, restored.effective(1 - player, kind))

    def test_key_and_button_reassignment(self):
        model = Controls()
        model.set_local_setup("two_keyboards")
        self.assertFalse(keyboard_overlap(model))
        bind(model, 1, "keys", "1", "F6")
        self.assertEqual(model.plain_sources(1, "keys", "1"), ["F6"])
        bind(model, 0, "keys", "2", "F6")
        self.assertTrue(keyboard_overlap(model))
        model.apply_preset(0, "pad", "t4_combos")
        self.assertIn("RB", model.combo_sources(0, "pad", "1+2"))
        bind(model, 0, "pad", "3", "RB")
        self.assertNotIn("RB", model.combo_sources(0, "pad", "1+2"))
        self.assertEqual(model.plain_sources(0, "pad", "3"), ["RB"])

    def test_interrupted_controls_save(self):
        with TemporaryDirectory() as work:
            path = Path(work) / "controls.ini"
            path.write_text("; saved settings", encoding="utf-8")
            with patch("ps2_controls_ini.os.replace", side_effect=PermissionError), self.assertRaises(OSError):
                Controls().save(path)
            self.assertEqual(path.read_text(encoding="utf-8"), "; saved settings")
            self.assertEqual(list(path.parent.iterdir()), [path])

    @unittest.skipUnless(os.name == "nt", "Windows instance mutex")
    def test_one_launcher_per_install(self):
        with TemporaryDirectory() as work:
            path = Path(work)
            self.assertTrue(updater._claim(updater._key(path)))
            self.assertFalse(updater._claim(updater._key(path)))
            self.assertTrue(updater._claim(updater._key(path / "another")))
            self.assertFalse(updater.enabled(path))


if __name__ == "__main__":
    unittest.main()
