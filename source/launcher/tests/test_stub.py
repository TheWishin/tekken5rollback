# SPDX-License-Identifier: MIT
"""Check the icons and the start files and, on Windows, exercise them with private Python.

A game starts with a built program (ps2_stub.c) or with a readable script (start.cmd), as its profile says.
Set PS2L_PORTABLE_PYTHON to the portable python/ directory for integration tests, and PS2L_STUB_DIR to the
build output folder for the built program. Set TEMP to the test workspace.
"""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "stub"))
import build_launcher_stub as stub
import start_script

GAMES = ("t5ps2", "tag1")
PROGRAMS = [game for game in GAMES if not start_script.wanted(stub.load(game))]
SCRIPTS = [game for game in GAMES if start_script.wanted(stub.load(game))]


class Icons(unittest.TestCase):
    @unittest.skipUnless(os.getenv("PS2L_STUB_DIR"), "requires built stubs")
    def test_embedded_icons(self):
        for game in PROGRAMS:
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


class Script(unittest.TestCase):
    def test_text(self):
        for game in SCRIPTS:
            with self.subTest(game=game):
                profile = stub.load(game)
                self.assertRegex(profile.launcher_exe, r"^Start [\w ]+\.cmd$")
                data = start_script.text(profile)
                text = data.decode("ascii")
                self.assertNotIn("@GAME", text)
                self.assertEqual(text.count("\n"), text.count("\r\n"))
                self.assertTrue(text.startswith("@echo off\r\n") and text.endswith("\r\n"))
                self.assertIn(f'set "PS2L_GAME={game}"\r\n', text)
                self.assertNotRegex(text.lower(), "powershell|http|reg |del |copy ")      # it starts one program, nothing else

    def test_only_plain_names(self):
        for name, game in (("A & B", "tag1"), ("Caf\u00e9", "tag1"), ("Game", "a b"), ("100%", "tag1")):
            with self.subTest(name=name, game=game), self.assertRaises(ValueError):
                start_script.text(type("P", (), dict(name=name, id=game, path="profile.json")))


PROBE = """
import json, os, sys
from pathlib import Path
data = dict(pid=os.getpid(), game=os.getenv("PS2L_GAME"), args=sys.argv, cwd=os.getcwd(), exe=sys.executable,
            isolated=sys.flags.isolated, no_cache=sys.flags.dont_write_bytecode)
Path("result.tmp").write_text(json.dumps(data), encoding="utf-8")
Path("result.tmp").replace("result.json")
"""


@unittest.skipUnless(sys.platform == "win32" and os.getenv("PS2L_PORTABLE_PYTHON"), "requires portable Python")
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

    @unittest.skipUnless(os.getenv("PS2L_STUB_DIR"), "requires built stubs")
    def test_program_starts_and_recovers(self):
        def put(root, game):
            exe = root / stub.load(game).launcher_exe
            shutil.copyfile(Path(os.environ["PS2L_STUB_DIR"]) / exe.name, exe)
            return [exe]
        self.start_and_recover(PROGRAMS, put, ["--screenshot", 'a \u00e9 "b" c.png', "--tab", "2"])

    def test_script_starts_and_recovers(self):
        """As the Explorer runs a double-clicked .cmd, in a folder whose name is hard for a batch file."""
        def put(root, game):
            script = root / stub.load(game).launcher_exe
            script.write_bytes(start_script.text(stub.load(game)))
            return f'"{os.environ["COMSPEC"]}" /d /c ""{script}" {{}}"'
        self.start_and_recover(SCRIPTS, put, ["--screenshot", "a \u00e9 & b.png", "--tab", "2"])

    def test_script_in_a_cut_off_folder(self):
        """Started from inside the zip, or with a file missing: a message, no Python from somewhere else."""
        sys.path.insert(0, str(HERE))
        from scratch import TemporaryDirectory
        for game in SCRIPTS:
            with self.subTest(game=game), TemporaryDirectory(prefix="cut off ") as tmp:
                script = Path(tmp) / stub.load(game).launcher_exe
                script.write_bytes(start_script.text(stub.load(game)))
                run = subprocess.run(f'"{os.environ["COMSPEC"]}" /d /c ""{script}""', stdin=subprocess.DEVNULL,
                                     capture_output=True, encoding="cp437", timeout=30, creationflags=0x08000000)
                self.assertEqual(run.returncode, 1, run.stdout + run.stderr)
                self.assertIn("Could not start " + stub.load(game).name, run.stdout)
                self.assertIn("Extract the complete zip again", run.stdout)

    def start_and_recover(self, games, put, args):
        sys.path.insert(0, str(HERE))
        import hidden_desktop
        from scratch import TemporaryDirectory
        with TemporaryDirectory(prefix="portable \u00e9 (1) & 100% ^ !PATH! ") as tmp:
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
                for game in games:
                    with self.subTest(game=game, recovering=recovering):
                        command = put(root, game)
                        command = command + args if isinstance(command, list) else command.format(
                            subprocess.list2cmdline(args))
                        env = dict(os.environ, APPDATA=tmp, LOCALAPPDATA=tmp, TEMP=tmp, TMP=tmp,
                                   PS2L_GAME="tag1" if game == "t5ps2" else "t5ps2",
                                   PYTHONHOME="missing", PYTHONPATH="missing")
                        self.assertEqual(hidden_desktop.run(command, env=env,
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
