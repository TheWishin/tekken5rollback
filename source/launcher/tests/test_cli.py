# SPDX-License-Identifier: MIT
"""Run the CLI from a disposable release with a tiny artificial image and silent subprocesses."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from scratch import TemporaryDirectory

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from test_core import core, disc_image, gameprofile

# Keep the real game argument list and environment, substituting a script for the executable.
PLAY = """
import sys
sys.path.insert(0, sys.argv.pop(1))
import ps2_cli
original = ps2_cli.core.GameRun.command
ps2_cli.core.GameRun.command = lambda run: [sys.executable, '-I', '-B', 'fake_player.py', *original(run)[1:]]
sys.exit(ps2_cli.main())
"""


class CliTests(unittest.TestCase):
    def install(self, game):
        tmp = TemporaryDirectory(prefix="CLI ü ")
        self.addCleanup(tmp.cleanup)
        self.root = root = Path(tmp.name).resolve()
        self.iso = root / "Disc ü.iso"
        self.mark = root / "logs/launcher/build_running.json"
        self.lock = root / "logs/run.lock"
        self.settings = root / "launcher/settings.json"
        self.runtime = root / "bin/runtime/ps2play.exe"
        directory = root / "games" / game
        for folder in (directory, self.settings.parent, self.runtime.parent, self.mark.parent, root / "tools/player"):
            folder.mkdir(parents=True)
        for name in ("gameprofile.py", "disc_image.py", "disc_probe.py", "ps2core.py", "ps2_cli.py"):
            shutil.copyfile(HERE.parent / name, self.settings.parent / name)
        shutil.copyfile(HERE / "fake_build.py", root / "tools/player/build_game.py")
        shutil.copyfile(HERE / "fake_player.py", root / "fake_player.py")
        self.runtime.write_bytes(b"placeholder")
        profile = gameprofile.load(game)
        manifest = Path(profile.path).with_name("recomplauncher.json")
        self.manifest = json.loads(manifest.read_text(encoding="utf-8"))
        self.assertEqual(self.manifest["name"], profile.name)
        self.assertEqual(self.manifest["inputs"][0]["check"], {"iso9660": profile.boot, "ids": [profile.serial]})
        self.assertEqual(self.manifest["start"]["env"], {"PS2L_GAME": game, "PS2G_ISO": "{input:game}"})
        digest = disc_image(self.iso, profile.boot, 2048, 0)
        profile.data["disc"].update(boot_sha256=digest, size=self.iso.stat().st_size)
        (directory / "profile.json").write_text(json.dumps(profile.data), encoding="utf-8")
        self.env = {k: os.environ[k] for k in ("SystemRoot", "WINDIR", "PATH") if k in os.environ}
        for key in ("HOME", "APPDATA", "LOCALAPPDATA", "USERPROFILE", "TMP", "TEMP", "TMPDIR", "TEST_INSTALL"):
            self.env[key] = str(root)
        self.env.update(PS2L_GAME=game, PS2G_AUDIO_MUTE="1", PS2G_WINDOW_BACKGROUND="1",
                        RECOMPLAUNCHER="1", TEST_BUILD="ok", TEST_PLAYER="0")

    def invoke(self, expected, *options, **environment):
        if options:
            args = ["-I", "-B", "-c", PLAY, str(self.settings.parent), "play", "--iso", str(self.iso), *options]
        else:
            args = [part.replace("{install}", str(self.root)).replace("{input:game}", str(self.iso))
                    for part in self.manifest["prepare"]["args"]]
        result = subprocess.run([sys.executable, *args], cwd=self.root.parent, env=dict(self.env, **environment),
                                capture_output=True, encoding="utf-8", errors="replace", timeout=20,
                                creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.assertEqual(result.returncode, expected, result.stdout + result.stderr)
        return result.stdout

    def test_setup_and_play_both_games(self):
        for game in ("t5ps2", "tag1"):
            with self.subTest(game=game):
                self.install(game)
                self.invoke(22, "--no-sound")
                self.settings.write_text('{"fullscreen":"true","resolution":"native","external":42}', encoding="utf-8")
                output = self.invoke(0)
                self.assertIn("progress 0.25 Image checked", output)
                self.assertEqual(output.splitlines()[-1], "progress 1 Ready to play")
                for path in self.manifest["prepare"]["done"]:
                    self.assertTrue(Path(path.replace("{install}", str(self.root))).is_file())
                saved = json.loads(self.settings.read_text(encoding="utf-8"))
                self.assertEqual(saved["iso"], str(self.iso))
                self.assertIs(saved["fullscreen"], True)
                self.assertEqual(saved["external"], 42)
                self.lock.write_text("0 0 play\n", encoding="ascii")
                self.invoke(13, "--resolution=1440p", "--no-sound", "--no-fullscreen", "--renderer=vulkan",
                            TEST_PLAYER="13", PS2G_NET="unused", PS2G_FIGHT="unused")
                log = (self.mark.parent / "last_run.log").read_text(encoding="utf-8")
                self.assertIn("renderer vulkan aspect 4:3 fullscreen 0 mute 1", log)
                self.assertIn("fixture player " + game + " 13", log)
                self.assertFalse(self.lock.exists())
                self.assertEqual(json.loads(self.settings.read_text(encoding="utf-8")), saved)

    def test_build_errors_and_stale_marks_then_retry(self):
        self.install("tag1")
        for mode, code in (("wrong_disc", 20), ("compile", 21), ("missing", 21), ("no_space", 25), ("crash", 21)):
            with self.subTest(mode=mode):
                output = self.invoke(code, TEST_BUILD=mode)
                if code == 20:
                    self.assertIn("wrong-input game ", output)
                self.assertNotIn("progress 1 ", output)
                self.assertFalse(self.settings.exists())
                self.assertFalse(self.mark.exists())
        partial = self.mark.with_suffix(".json.tmp")
        partial.write_text("{", encoding="ascii")
        self.mark.write_text(json.dumps({"pid": os.getpid(), "start": 1}), encoding="ascii")
        self.invoke(0)
        self.assertFalse(self.mark.exists())
        self.assertFalse(partial.exists())

    def test_busy_install_and_invalid_inputs(self):
        self.install("t5ps2")
        self.invoke(0)
        self.lock.write_text("%d %d play\n" % (os.getpid(), core.process_start(os.getpid())), encoding="ascii")
        self.invoke(24)
        self.invoke(24, "--no-sound")
        self.assertTrue(self.lock.exists())
        self.lock.unlink()
        self.runtime.unlink()
        self.invoke(22)
        self.iso.write_bytes(b"not a disc")
        self.assertTrue(self.invoke(20).startswith("wrong-input game "))


if __name__ == "__main__":
    unittest.main()
