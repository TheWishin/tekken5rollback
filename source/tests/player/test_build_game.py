# SPDX-License-Identifier: MIT
"""What a build clears away before it starts."""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/player"))
import build_game


class SweepTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root / "games/tag1").mkdir(parents=True)
        self.build = build_game.Build(argparse.Namespace(game="tag1", iso=self.root / "disc.iso", jobs=None, force=False,
                                                         until="publish", current=False), self.root)

    def profile(self, text):
        (self.root / "games/tag1/profile.json").write_text(text, "utf-8")

    def test_the_start_program_of_an_older_version_goes(self):
        released = b"the program we released"
        digest = hashlib.sha256(released).hexdigest()
        self.profile(json.dumps({"exe": {"launcher": "Start.cmd", "removed": {"Old.exe": digest, "Mine.exe": digest}}}))
        (self.root / "Old.exe").write_bytes(released)
        (self.root / "Mine.exe").write_bytes(b"something else")
        self.build.sweep()
        self.assertEqual([p.name for p in self.root.glob("*.exe")], ["Mine.exe"])

    def test_a_profile_without_it(self):
        (self.root / "Mine.exe").write_bytes(b"something else")
        for text in ("", "{}", "[]", '{"exe": {}}', '{"exe": {"removed": ["Mine.exe"]}}', '{"exe": {"removed": {"Mine.exe": 5}}}'):
            with self.subTest(text):
                self.profile(text)
                self.build.sweep()
        self.assertTrue((self.root / "Mine.exe").exists())


if __name__ == "__main__":
    unittest.main()
