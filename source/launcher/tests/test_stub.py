# SPDX-License-Identifier: MIT
"""Check the icons and, on Windows, exercise built launchers with private Python.

Set PS2L_STUB_DIR to the build output folder and PS2L_PORTABLE_PYTHON to the
portable python/ directory for integration tests. Set TEMP to the test workspace.
"""
import json
import os
from pathlib import Path
import shutil
import struct
import sys
import time
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "stub"))
import build_launcher_stub as stub


class Icons(unittest.TestCase):
    @unittest.skipUnless(os.getenv("PS2L_STUB_DIR"), "requires built stubs")
    def test_embedded_icons(self):
        for game in ("t5ps2", "tag1"):
            with self.subTest(game=game):
                profile = stub.load(game)
                exe = (Path(os.environ["PS2L_STUB_DIR"]) / profile.launcher_exe).read_bytes()
                pe = struct.unpack_from("<I", exe, 0x3c)[0]
                self.assertEqual(struct.unpack_from("<4sH", exe, pe), (b"PE\0\0", 0x8664))
                self.assertEqual(struct.unpack_from("<H", exe, pe + 24 + 68)[0], 2)  # Windows GUI
                # RC stores each ICO bitmap as an individual RT_ICON resource.
                raw = stub.icon(profile)
                for i in range(7):
                    size, pos = struct.unpack_from("<II", raw, 6 + i * 16 + 8)
                    self.assertGreaterEqual(exe.find(raw[pos:pos + size]), 0, f"missing icon {i}")

    def test_icons(self):
        images = []
        for game in ("t5ps2", "tag1"):
            profile = stub.load(game)
            self.assertEqual(profile.id, game)
            raw = stub.icon(profile)
            images.append(raw)
            self.assertEqual(struct.unpack_from("<HHH", raw), (0, 1, 7))
            pos = 6 + 16 * 7
            for i, n in enumerate((16, 24, 32, 48, 64, 128, 256)):
                entry = struct.unpack_from("<4BHHII", raw, 6 + i * 16)
                self.assertEqual(entry[:6], (n % 256, n % 256, 0, 0, 1, 32))
                self.assertEqual(entry[7], pos)
                self.assertEqual(struct.unpack_from("<IiiHH", raw, pos), (40, n, 2*n, 1, 32))
                rgba = raw[pos + 40:pos + 40 + 4*n*n]
                for key in ("icon_bg", "icon_fg", "icon_bar"):
                    self.assertIn(bytes.fromhex(profile.colours[key][1:])[::-1] + b"\xff", rgba)
                self.assertEqual(rgba[:4], bytes(4))
                pos += entry[6]
            self.assertEqual(pos, len(raw))
        self.assertNotEqual(*images)


PROBE = """
import json, os, sys
from pathlib import Path
data = dict(pid=os.getpid(), game=os.getenv("PS2L_GAME"), args=sys.argv, cwd=os.getcwd(), exe=sys.executable,
            isolated=sys.flags.isolated, no_cache=sys.flags.dont_write_bytecode)
Path("result.tmp").write_text(json.dumps(data), encoding="utf-8")
Path("result.tmp").replace("result.json")
"""


@unittest.skipUnless(sys.platform == "win32" and os.getenv("PS2L_STUB_DIR") and
                     os.getenv("PS2L_PORTABLE_PYTHON"), "requires built stubs and portable Python")
class PortableLaunch(unittest.TestCase):
    @staticmethod
    def install_probe_runtime(source, dest):
        # Copy the actual Windows interpreter and its DLLs. Refer to the same
        # read-only portable standard library from both installation paths,
        # avoiding thousands of file copies (including the unused Tcl runtime).
        dest.mkdir()
        for file in source.iterdir():
            if file.suffix.lower() in (".exe", ".dll", ".zip"):
                shutil.copyfile(file, dest / file.name)
        paths = [".", str(source / "Lib"), str(source / "DLLs")]
        paths += [file.name for file in dest.glob("python*.zip")]
        (dest / "pythonw._pth").write_text("\n".join(paths) + "\n", encoding="utf-8")

    def wait_for_probe(self, pid):
        # The stub exits immediately. Allow the interpreter to release its DLLs
        # before moving the portable runtime or cleaning up the test folder.
        import _winapi
        try:
            handle = _winapi.OpenProcess(0x100000, False, pid)  # SYNCHRONIZE
        except OSError as exc:
            if exc.winerror == 87:  # The process already exited.
                return
            raise
        try:
            self.assertEqual(_winapi.WaitForSingleObject(handle, 10000), _winapi.WAIT_OBJECT_0)
        finally:
            _winapi.CloseHandle(handle)

    def test_start_and_recover(self):
        sys.path.insert(0, str(HERE))
        import hidden_desktop
        from scratch import TemporaryDirectory
        with TemporaryDirectory(prefix="portable \u00e9 ") as tmp:
            root = Path(tmp).resolve()
            recovery = root / ".ps2-update"
            recovery.mkdir()
            launcher = root / "launcher"
            launcher.mkdir()
            script = launcher / "ps2_launcher.pyw"
            worker = recovery / "updater.py"
            for path in (script, worker):
                path.write_text(PROBE, encoding="utf-8")
            self.install_probe_runtime(Path(os.environ["PS2L_PORTABLE_PYTHON"]).resolve(),
                                       root / "python")
            for recovering in (False, True):
                if recovering:
                    # During a swap the normal runtime may be missing altogether.
                    (root / "python").rename(recovery / "python")
                    (recovery / "plan.json").write_text("{}", encoding="ascii")
                for game in ("t5ps2", "tag1"):
                    with self.subTest(game=game, recovering=recovering):
                        exe = root / stub.load(game).launcher_exe
                        shutil.copyfile(Path(os.environ["PS2L_STUB_DIR"]) / exe.name, exe)
                        args = ["--screenshot", 'a \u00e9 "b" c.png', "--tab", "2"]
                        env = dict(os.environ, APPDATA=tmp, LOCALAPPDATA=tmp, TEMP=tmp, TMP=tmp,
                                   PS2L_GAME="tag1" if game == "t5ps2" else "t5ps2",
                                   PYTHONHOME="missing", PYTHONPATH="missing")
                        self.assertEqual(hidden_desktop.run([exe, *args], env=env,
                                                            cwd=str(launcher), timeout=30), 0)
                        result = root / "result.json"
                        until = time.monotonic() + 30
                        while not result.exists() and time.monotonic() < until:
                            time.sleep(0.05)
                        self.assertTrue(result.exists(), "the private interpreter did not start")
                        data = json.loads(result.read_text(encoding="utf-8"))
                        self.wait_for_probe(data["pid"])
                        result.unlink()
                        self.assertEqual(data["game"], game)
                        self.assertEqual(data["isolated"], 1)
                        self.assertEqual(data["no_cache"], 1)
                        self.assertEqual(Path(data["cwd"]), root)
                        self.assertEqual(Path(data["exe"]), (recovery if recovering else root)
                                         / "python" / "pythonw.exe")
                        self.assertEqual(data["args"], [str(worker), "--recover"] if recovering else
                                         [str(script), *args])


if __name__ == "__main__":
    unittest.main()
