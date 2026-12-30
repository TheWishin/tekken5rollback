# SPDX-License-Identifier: GPL-3.0-or-later
"""launcher_pair.py's step "Leave" without games: python -B tests/online/test_launcher_pair.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import launcher_pair as pair  # noqa: E402


class Page:
    """A player's page: what its bar asks when looked at, one entry per look (the last one stays)."""

    def __init__(self, tag, *looks):
        self.tag, self.looks, self.pressed = tag, list(looks), 0

    def state(self):
        buttons = self.looks.pop(0) if len(self.looks) > 1 else self.looks[0]
        return {"buttons": buttons, "me": {"status": "lobby"}, "game_running": False, "status": "",
                "actions": {"quick": "normal"}}


class Drill(pair.Run):
    def __init__(self):
        self.notes = []

    def note(self, text):
        self.notes.append(text)

    def press(self, p, label, since=None):
        if not any(b.startswith(label) for b in p.looks[0]):
            raise pair.Problem(f"{p.tag}: no button {label!r}")
        p.pressed += 1
        p.looks = [[]]


ASKED = ["Rematch Two", "Leave"]


class LeaveTest(unittest.TestCase):
    def test_both_press(self):
        x, y = Page("A", ASKED), Page("B", ASKED)
        Drill().leave(x, y)
        self.assertEqual((x.pressed, y.pressed), (1, 1))

    def test_the_question_went_with_the_other_player(self):
        x, y = Page("A", ASKED), Page("B", ASKED, [])           # seen, then gone before the press
        drill = Drill()
        drill.leave(x, y)
        self.assertEqual((x.pressed, y.pressed), (1, 0))
        self.assertIn("gone already", drill.notes[0])
        y = Page("B", [])                                       # gone before the first look
        Drill().leave(Page("A", ASKED), y)
        self.assertEqual(y.pressed, 0)

    def test_a_wrong_page_still_fails(self):
        for x, y in ((Page("A", ASKED), Page("B", ASKED, ["Decline"])),        # another question instead
                     (Page("A", ASKED, []), Page("B", ASKED))):                 # nobody has left, yet A's is gone
            with self.assertRaises(pair.Problem):
                Drill().leave(x, y)


if __name__ == "__main__":
    unittest.main()
