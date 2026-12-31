# SPDX-License-Identifier: GPL-3.0-or-later
"""What tools/player/package_release.py keeps out of the player folder and the source archive."""
from pathlib import Path
import os
import sys
import tempfile
import types
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "player"))
import package_release as p  # noqa: E402

RELAY = "lobby/ps2lobby/relayctl.py"


class ServerOnly(unittest.TestCase):
    def test_source_archive(self):
        files = [(RELAY, b""), ("lobby/ps2lobby/server/lobby.py", b""), ("lobby/deploy/x.py", b""),
                 ("lobby/ps2lobby/client.py", b"ok"), ("net/net.cpp", b"ok")]
        with mock.patch.object(p.subprocess, "run", return_value=types.SimpleNamespace(stdout="")), \
                mock.patch.object(p, "committed", return_value=files):
            self.assertEqual([rel for rel, _data in p.source_files(ROOT)], ["lobby/ps2lobby/client.py", "net/net.cpp"])

    def test_player_folder_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            bad = Path(folder, RELAY)
            bad.parent.mkdir(parents=True)
            bad.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "Not for a release: " + RELAY):
                p.check_release(None, Path(folder), None)

    def test_only_the_server_uses_it(self):
        if not (ROOT / RELAY).is_file():
            self.skipTest("the public source has no lobby server")
        users = [path.relative_to(ROOT).as_posix() for top in ("lobby/ps2lobby", "launcher", "tools")
                 for path in (ROOT / top).rglob("*.py*") if path.suffix in (".py", ".pyw")
                 and path.name not in ("relayctl.py", "package_release.py")
                 and "relayctl" in path.read_text(encoding="utf-8")]
        self.assertTrue(users)
        self.assertEqual([u for u in users if not u.startswith("lobby/ps2lobby/server/")], [])


class LibraryChanges(unittest.TestCase):
    """The source archive holds a library's files as our build uses them: with host/patches/<name>/ applied."""

    def test_patches_in_name_order(self):
        def patch(words, old, new):
            return ("Why\n---\ndiff --git a/src/x.cpp b/src/x.cpp\n--- a/src/x.cpp\n+++ b/src/x.cpp\n@@ -1,3 +1,3 @@\n"
                    + "".join(f"-{w}\n+{new}\n" if w == old else f" {w}\n" for w in words))
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            patches = root / "host/patches/lib"
            patches.mkdir(parents=True)
            (root / "lib/src").mkdir(parents=True)
            (root / "lib/src/x.cpp").write_bytes(b"one\ntwo\nthree\n")
            (root / "lib/other.txt").write_bytes(b"as it was\n")
            (patches / "0002-b.patch").write_bytes(patch(("one", "TWO", "three"), "three", "THREE").encode())
            first = patch(("one", "two", "three"), "two", "TWO").replace("\n", "\r\n")     # checked out with autocrlf
            (patches / "0001-a.patch").write_bytes(first.encode())
            with mock.patch.object(p, "ROOT", root), mock.patch.object(p, "THIRD_PARTY", {"lib": "lib"}):
                files = dict(p.third_party_files(root))
        self.assertEqual(files, {"third_party/lib/src/x.cpp": b"one\nTWO\nTHREE\n",
                                 "third_party/lib/other.txt": b"as it was\n"})

    def test_the_renderer(self):
        folder = Path(os.environ.get("PS2_REFERENCES", p.REFERENCES), p.THIRD_PARTY["irongs"])
        if not folder.is_dir():
            self.skipTest("the renderer's published source is not on this PC")
        ours = p.our_changes("irongs", folder)
        self.assertEqual(sorted(ours), [
            "src/clut/hw_clut.hpp", "src/config/irongs_switches.def", "src/core2/core2_gpu.cpp", "src/core2/core2_gpu_dx11.cpp",
            "src/core2/core2_gpu_dx12.cpp", "src/core2/core2_renderer.cpp", "src/core2/core2_scale.hpp",
            "src/frontend/hw_front_end.cpp", "src/frontend/hw_front_end.hpp", "src/hw_gs_backend.cpp",
            "src/hw_gs_options.cpp", "src/hw_options_fixture.cpp", "src/shaders/CMakeLists.txt"])
        for name, text in ours.items():
            self.assertIn(b" Changed on 2026-12-30 for Tekken 5 Rollback and Tekken Tag Rollback", text[:6000], name)
            self.assertNotIn(b"\r", text, name)


if __name__ == "__main__":
    unittest.main()
