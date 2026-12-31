# SPDX-License-Identifier: MIT
"""release/sign_release.py with a throw-away key and a stand-in release."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
VERSION = "0.1.0-beta.2"


class Signing(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.tree = self.base / "checkout"
        for name in ("launcher/updater.py", "launcher/release_sig.py", "release/sign_release.py",
                     "games/t5ps2/profile.json", "games/tag1/profile.json", "linux/linux_archive.py",
                     "linux/play_on_linux.py", "linux/play-on-linux.sh"):
            (self.tree / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / name, self.tree / name)
        sys.path.insert(0, str(ROOT / "launcher"))
        self.addCleanup(sys.path.remove, str(ROOT / "launcher"))
        import release_sig
        self.sig = release_sig
        seed = os.urandom(32)
        self.key = self.base / "key.txt"
        self.key.write_text(seed.hex() + "\n")
        self.public = release_sig.public_key(seed).hex()
        for game in ("t5ps2", "tag1"):
            path = self.tree / "games" / game / "profile.json"
            data = json.loads(path.read_text("utf-8"))
            data["release"]["public_keys"] = [self.public]
            path.write_text(json.dumps(data), "utf-8")
        self.release = self.base / "release"
        self.release.mkdir()
        self.names = ["TekkenTag-Rollback-v%s-%s.zip" % (VERSION, kind) for kind in ("Windows-x64", "source")]
        self.package()

    def package(self, game="tag1", version=VERSION):
        info = json.dumps({"game": game, "version": version, "package": "standalone"})
        for name in self.names:
            with zipfile.ZipFile(self.release / name, "w") as zf:
                zf.writestr(name.replace("-Windows-x64.zip", "") + "/release.json", info)

    def sign(self, game="tag1", version=VERSION, key=None):
        done = subprocess.run([sys.executable, "-B", str(self.tree / "release/sign_release.py"), "--game", game,
                               "--version", version, "--key", str(key or self.key), str(self.release)],
                              capture_output=True, text=True, creationflags=0x08000000 if os.name == "nt" else 0)
        text = done.stdout + done.stderr
        self.assertNotIn(self.key.read_text().strip(), text)
        self.assertNotIn("Traceback", text)
        return done.returncode, text

    def refused(self, reason, **kw):
        code, text = self.sign(**kw)
        self.assertEqual(code, 1, text)
        self.assertIn(reason, text)
        self.assertFalse((self.release / "SHA256SUMS").exists())
        self.assertFalse((self.release / "SHA256SUMS.sig").exists())

    def test_the_linux_download_is_signed_too(self):
        sys.path.insert(0, str(ROOT / "linux"))
        import linux_archive
        package = self.release / self.names[0]
        with zipfile.ZipFile(package, "a") as zf:
            zf.writestr(self.names[0].replace("-Windows-x64.zip", "") + "/play-on-linux.sh", "#!/usr/bin/env bash\n")
        linux = self.release / linux_archive.name_for(package.name)
        linux_archive.make(package, linux)
        code, text = self.sign()
        self.assertEqual(code, 0, text)
        sums = (self.release / "SHA256SUMS").read_text("ascii")
        self.assertEqual([line[66:] for line in sums.splitlines()], sorted(self.names + [linux.name]))
        for name in ("SHA256SUMS", "SHA256SUMS.sig"):
            (self.release / name).unlink()
        with zipfile.ZipFile(package, "a") as zf:
            zf.writestr(self.names[0].replace("-Windows-x64.zip", "") + "/new.txt", "changed after the archive")
        self.refused("is not the Windows package")

    def test_signed(self):
        code, text = self.sign()
        self.assertEqual(code, 0, text)
        self.assertIn(self.public, text)
        sums = (self.release / "SHA256SUMS").read_bytes()
        self.assertEqual([line[64:] for line in sums.decode().splitlines()], ["  " + n for n in sorted(self.names)])
        signature = (self.release / "SHA256SUMS.sig").read_bytes()
        self.sig.check_sig_file(signature, VERSION, sums, [self.public])
        for version, data in ((VERSION, sums + b" "), ("0.1.0-beta.3", sums)):
            with self.assertRaises(self.sig.SignatureError):
                self.sig.check_sig_file(signature, version, data, [self.public])

    def test_refused(self):
        other = self.base / "other.txt"
        other.write_text(os.urandom(32).hex())
        self.refused("does not belong to the public key", key=other)
        for text in ("", "zz" * 32, "ab" * 31):
            other.write_text(text)
            self.refused("64-digit hexadecimal", key=other)
        inside = self.tree / "key.txt"
        shutil.copyfile(self.key, inside)
        self.refused("outside this checkout", key=inside)
        self.refused("is missing", version="0.1.0-beta.3")
        self.refused("is missing", game="t5ps2")
        self.refused("without its leading v", version="v" + VERSION)
        self.package(version="0.1.0-beta.1")
        self.refused("is not the standalone release")
        self.package(game="t5ps2")
        self.refused("is not the standalone release")
        (self.release / self.names[1]).write_bytes(b"no zip")
        self.refused("is damaged")


if __name__ == "__main__":
    unittest.main()
