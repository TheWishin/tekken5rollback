# SPDX-License-Identifier: MIT
"""Offline checks for the report and problem checker. Run once per PS2L_GAME."""
import os
from pathlib import Path
import sys
from types import SimpleNamespace
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from scratch import TemporaryDirectory

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import problem_check
import problem_report_ui
import ps2_help
import ps2_report as report
from gameprofile import P


class Reports(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        (self.root / "logs/launcher").mkdir(parents=True)

    def test_selected_logs_only(self):
        for name in report.LOG_FILES:
            (self.root / name).write_text("safe line\n", encoding="utf-8")
        (self.root / "logs/other.log").write_text("outside selection")
        self.assertEqual([g.key for g in problem_report_ui.discover(self.root)], list(report.LOG_FILES))
        log = report.LOG_FILES[0]
        result = problem_report_ui.make_zip(self.root, self.root, "a note", {log: True, "logs/other.log": True})
        with zipfile.ZipFile(result.path) as z:
            self.assertEqual(set(z.namelist()), {"contents.txt", "report.txt", "note.txt", log})
            self.assertIn(P.name, z.read("report.txt").decode())
            self.assertIn("game " + P.id, z.read("report.txt").decode())
            self.assertEqual(z.read(log), b"safe line\n")
            self.assertEqual(z.read("note.txt"), b"a note\n")
            self.assertNotIn(str(self.root), z.read("contents.txt").decode())
        with self.assertRaises(FileExistsError):
            report.create_report(result.path, self.root)

    def test_private_records_and_note(self):
        text = "\n".join((
            r"exe: C:\Users\PRIVATE\test.exe", r"\\PRIVATE\share", "/mnt/d/PRIVATE/path",
            "https://PRIVATE.example/report", "PS2G_NET=join:PRIVATE.example:1234",
            "PS2G_NET_PEER=PRIVATE", "PS2G_NET_NAMES=PRIVATE,PRIVATE",
            '  "PS2G_NET_KEY": "PRIVATE"', "access_token=PRIVATE", "--password PRIVATE",
            "Authorization: Bearer PRIVATE", "refresh_token=PRIVATE", "PRIVATE@example.org",
            "-----BEGIN TEST PRIVATE KEY-----", "PRIVATE", "-----END TEST PRIVATE KEY-----",
            "peer 192.0.2.42:7801 [2001:db8::2]:7801 fe80::1%PRIVATE",
            "bad\x00PRIVATE", "PRIVATE" + "x" * 16500, "renderer d3d12",
        ))
        (self.root / report.LOG_FILES[0]).write_text(text, encoding="utf-8")
        path = report.create_report(self.root / "test.zip", self.root, note=text, include_index=True)
        with zipfile.ZipFile(path) as z:
            for name in z.namelist():
                content = z.read(name).decode()
                for value in ("PRIVATE", "192.0.2.42", "2001:db8", "fe80::1"):
                    self.assertNotIn(value, content, name)
            self.assertIn(b"renderer d3d12", z.read(report.LOG_FILES[0]))

    def test_last_online_match(self):
        """Netcode, delay and rollbacks of the last online match stand in the summary."""
        for first in (None, "netcode rollback, input delay 2 frames, rollbacks 7"):
            if first:
                (self.root / "logs/net.log").write_text(first + chr(10) + "setting: rollback", encoding="utf-8")
            path = report.create_report(self.root / ("test-%s.zip" % bool(first)), self.root)
            with zipfile.ZipFile(path) as z:
                self.assertIn("Last online match: %s." % (first or "none"), z.read("report.txt").decode())

    def test_oversize_and_missing(self):
        (self.root / report.LOG_FILES[0]).write_bytes(b"too large")
        with patch.object(report, "MAX_LOG_BYTES", 3):
            self.assertEqual(problem_report_ui.discover(self.root), [])
            path = report.create_report(self.root / "test.zip", self.root)
        with zipfile.ZipFile(path) as z:
            self.assertEqual(z.namelist(), ["report.txt"])
            self.assertIn(b"omitted", z.read("report.txt"))
            self.assertIn(b"not found", z.read("report.txt"))

    def test_a_onedrive_folder_is_no_link(self):
        cloud = SimpleNamespace(st_mode=0o040777, st_file_attributes=0x410, st_reparse_tag=0x9000701A)
        (self.root / report.LOG_FILES[0]).write_text("frame 1\n")
        with patch.object(Path, "lstat", return_value=cloud):
            with zipfile.ZipFile(report.create_report(self.root / "one.zip", self.root)) as archive:
                self.assertTrue([name for name in archive.namelist() if name.endswith(Path(report.LOG_FILES[0]).name)])

    @unittest.skipUnless(os.name == "nt", "junctions")
    def test_a_junction_is_still_refused(self):
        import _winapi
        link = self.root / "link"
        _winapi.CreateJunction(str(self.root / "logs"), str(link))
        self.addCleanup(os.rmdir, link)
        with self.assertRaises(ValueError):
            report._no_links(link / "launcher")

    def test_report_destination_never_falls_back_from_override(self):
        with patch.dict(os.environ, PS2G_LOBBY_SERVER="192.0.2.42:7801"):
            with self.assertRaises(ValueError):
                ps2_help.destination()

    def findings(self, **facts):
        with patch.object(problem_check.core, "wine_version", return_value=""):
            return {item.key: item for item in problem_check.check(self.root, facts)}

    def test_player_exit_codes_and_renderer_fallback(self):
        (self.root / report.LOG_FILES[0]).write_text("VK_ERROR_INITIALIZATION_FAILED\n")
        for code, expected in ((0, []), (7, []), (6, ["stuck"]), (13, ["graphics"])):
            with self.subTest(code=code):
                self.assertEqual(list(self.findings(last_run={"ok": code == 0, "exit": code})), expected)
        self.assertFalse(self.findings(last_run={"ok": True, "exit": 1}))
        (self.root / report.LOG_FILES[0]).unlink()
        self.assertIn("crash", self.findings(last_run={"ok": False, "exit": -1}))

    def test_build_results(self):
        log = self.root / "logs/build_game.log"
        log.write_text("No space left\nBUILD FAILED no_space\nBUILD OK\n")
        self.assertFalse(self.findings())
        log.write_text("BUILD FAILED no_space\nAccess is denied\nBUILD FAILED compile\n")
        self.assertIn("blocked", self.findings())
        log.write_text("[Errno 13] Permission denied: 'game/game.dll'\nBUILD FAILED compile\n")
        self.assertIn("blocked", self.findings())
        log.write_text("BUILD FAILED access\n")
        self.assertIn("blocked", self.findings())
        log.write_text("BUILD FAILED wrong_disc\n")
        self.assertIn(P.disc, self.findings()["wrong_disc"].text()[2])
        self.assertFalse(self.findings(last_build={"ok": True, "code": 0}))
        self.assertFalse(self.findings(last_build={"ok": False, "code": 4}))
        log.write_text("BUILD FAILED cancelled\n")
        self.assertFalse(self.findings())
        log.unlink()
        for code, expected in ((1, "build"), (2, "wrong_disc"), (3, "space")):
            self.assertIn(expected, self.findings(last_build={"ok": False, "code": code}))


if __name__ == "__main__":
    unittest.main()
