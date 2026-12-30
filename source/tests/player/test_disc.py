# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the player disc gate with tiny synthetic images, no disc files needed."""

import hashlib
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "player"))
from disc import DiscError, read_iso_file, verify_disc


def record(name, sector, size):
    data = bytearray(33 + len(name))
    data[0] = len(data)
    data[2:6] = sector.to_bytes(4, "little")
    data[10:14] = size.to_bytes(4, "little")
    data[32] = len(name)
    data[33:] = name
    return data


def synthetic_iso(boot="SLUS_210.59"):
    data = bytearray(21 * 2048)
    descriptor = memoryview(data)[16 * 2048:]
    descriptor[:6] = b"\x01CD001"
    descriptor[156:190] = record(b"\0", 17, 4096)
    cnf = f"BOOT2 = cdrom0:\\{boot};1\r\n".encode("ascii")
    # The first directory sector is padding. The next has two entries.
    entries = record(b"SYSTEM.CNF;1", 19, len(cnf)) + record(boot.encode("ascii"), 20, 4)
    data[18 * 2048:18 * 2048 + len(entries)] = entries
    data[19 * 2048:19 * 2048 + len(cnf)] = cnf
    data[20 * 2048:20 * 2048 + 4] = b"test"
    return data


class DiscTests(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.path = Path(folder.name) / "Prüfung 測試.ISO"
        self.data = synthetic_iso()
        self.path.write_bytes(self.data)
        self.digest = hashlib.sha256(self.data).hexdigest()
        self.profile = {"disc": {"title": "Test", "serial": "SLUS-21059",
                                 "size": len(self.data), "sha256": ["0" * 64, self.digest.upper()]}}

    def reject(self, reason, path=None):
        with self.assertRaises(DiscError) as caught:
            verify_disc(path or self.path, self.profile)
        self.assertEqual(caught.exception.reason, reason)
        self.assertTrue(str(caught.exception))

    def test_accept(self):
        progress = []
        self.assertEqual(verify_disc(self.path, self.profile, lambda *p: progress.append(p)), self.digest)
        self.assertEqual(progress[-1], (len(self.data), len(self.data)))
        self.assertEqual(read_iso_file(self.path, "slus_210.59"), b"test")
        with self.assertRaises(DiscError):
            read_iso_file(self.path, "slus_210.59", limit=3)

    def test_region_before_size(self):
        for boot, reason in [("SLES_123.45", "european"), ("SLPS_234.56", "japanese"),
                             ("SLUS_200.01", "wrong_disc")]:
            with self.subTest(boot=boot):
                self.path.write_bytes(synthetic_iso(boot) + b"extra")
                self.reject(reason)

    def test_damage(self):
        self.path.write_bytes(self.data[:-1])
        self.reject("wrong_size")
        self.data[-1] ^= 1
        self.path.write_bytes(self.data)
        self.reject("bad_dump")
        self.data[18 * 2048] = 1
        self.path.write_bytes(self.data)
        self.reject("bad_dump")
        self.path.write_bytes(b"")
        self.reject("bad_dump")

    def test_other_formats(self):
        self.reject("not_iso", self.path.parent)
        self.reject("missing_iso", self.path.with_name("missing.iso"))
        for suffix, reason in [(".BIN", "bin_cue"), (".cue", "bin_cue"),
                               (".chd", "packed"), (".7z", "packed"), (".txt", "not_iso")]:
            path = self.path.with_suffix(suffix)
            path.write_bytes(b"test")
            self.reject(reason, path)
        self.path.write_bytes(b"PK\x03\x04")
        self.reject("packed")
        self.path.write_bytes(b"\0" + b"\xff" * 10 + b"\0")
        self.reject("bin_cue")

    def test_cancel(self):
        def cancel(done, total):
            raise InterruptedError()

        with self.assertRaises(InterruptedError):
            verify_disc(self.path, self.profile, cancel)
        self.path.unlink()


if __name__ == "__main__":
    unittest.main()
