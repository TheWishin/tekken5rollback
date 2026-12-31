"""The Linux download (linux/linux_archive.py): the Windows package's files, with a start script that can be run."""
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "linux"))
import linux_archive as la  # noqa: E402
import play_on_linux  # noqa: E402

TOP = "TekkenTag-Rollback-v0.1.0-beta.3/"
FILES = {"README.md": b"read\n", "bin/ps2play.exe": bytes(range(256)) * 40, "docs/ja/ü.md": "日本語".encode(),
         "data/" + "long" * 40 + ".bin": b"x", play_on_linux.NAME: b"#!/usr/bin/env bash\n"}


class LinuxArchiveTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dir = Path(tmp.name)
        self.zip = self.package(FILES)

    def package(self, files, name="TekkenTag-Rollback-v0.1.0-beta.3-Windows-x64.zip"):
        path = self.dir / name
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr(TOP + "logs/", b"")
            for rel, data in files.items():
                z.writestr(TOP + rel, data)
        return path

    def test_same_files_and_a_script_that_runs(self):
        out = self.dir / la.name_for(self.zip.name)
        self.assertEqual(out.name, "TekkenTag-Rollback-v0.1.0-beta.3-Linux-x64.tar.gz")
        la.make(self.zip, out)
        la.check(self.zip, out)
        with tarfile.open(out) as tar:
            got = {e.name: (e.mode, tar.extractfile(e).read()) for e in tar if e.isfile()}
            self.assertTrue(tar.getmember(TOP + "logs").isdir())
        self.assertEqual({n: d for n, (_, d) in got.items()}, {TOP + n: d for n, d in FILES.items()})
        self.assertEqual({n for n, (mode, _) in got.items() if mode & 0o111}, {TOP + play_on_linux.NAME})
        again = self.dir / "again.tar.gz"
        la.make(self.zip, again)
        self.assertEqual(out.read_bytes(), again.read_bytes())

    def test_another_package_is_refused(self):
        out = self.dir / "a.tar.gz"
        la.make(self.zip, out)
        for change in ({"README.md": b"other\n"}, {"more.txt": b""}):
            other = self.package({**FILES, **change}, "other.zip")
            with self.assertRaisesRegex(ValueError, "is not the Windows package: .*" + next(iter(change))):
                la.check(other, out)
        out.write_bytes(out.read_bytes()[:-400])
        with self.assertRaisesRegex(ValueError, "is damaged|is not the Windows package"):
            la.check(self.zip, out)

    def test_a_package_without_the_script(self):
        plain = self.package({"README.md": b""}, "plain-Windows-x64.zip")
        with self.assertRaisesRegex(ValueError, play_on_linux.NAME):
            la.make(plain, self.dir / "plain.tar.gz")
        with self.assertRaises(ValueError):
            la.name_for("source.zip")


if __name__ == "__main__":
    unittest.main()
