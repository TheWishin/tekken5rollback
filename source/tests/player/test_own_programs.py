# SPDX-License-Identifier: GPL-3.0-or-later
"""A release takes no program of ours that tells Windows nothing about itself (Microsoft Defender guessed such ones to be a trojan)."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/player"))
import package_release  # noqa: E402

VERSION = "0.1.0-beta.4"


def program(version=VERSION, details=True, debug=True):
    data = bytearray(b"MZ" + bytes(0x3A) + struct.pack("<I", 0x80) + bytes(0x40) + b"PE\0\0" + bytes(24 + 112 + 128))
    struct.pack_into("<II", data, 0x80 + 24 + 112 + 6 * 8, 0x1000, 28 if debug else 0)
    if details:
        data += "VS_VERSION_INFO".encode("utf-16-le") + bytes(60) + "FileVersion".encode("utf-16-le") + bytes(4) + version.encode("utf-16-le") + bytes(4)
    return bytes(data)


class OwnPrograms(unittest.TestCase):
    def check(self, data):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "eerecomp.exe"
            p.write_bytes(data)
            package_release.own_program(p, VERSION)

    def test_taken(self):
        self.check(program())

    def test_refused(self):
        for data, why in ((program(details=False), "no version information"), (program(debug=False), "no debug entry"),
                          (program("0.1.0-beta.3"), "its version is not"), (program(VERSION + "1"), "its version is not"), (b"#!/bin/sh" + bytes(200), "not a Windows program")):
            with self.assertRaisesRegex(ValueError, why):
                self.check(data)

    def test_every_program_of_the_build_gets_them(self):
        text = (ROOT / "host/CMakeLists.txt").read_text("utf-8") + (ROOT / "player/CMakeLists.txt").read_text("utf-8")
        for name in ("eerecomp", "vurecomp", "t5disc", "ps2play"):
            self.assertIn(f"program_details({name} ", text)


if __name__ == "__main__":
    unittest.main()
