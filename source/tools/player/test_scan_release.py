# SPDX-License-Identifier: GPL-3.0-or-later
"""python -B tools/player/test_scan_release.py <path/to/scan_runs.exe>"""
import io
import json
from pathlib import Path
from random import Random
import sys
from contextlib import contextmanager
import shutil
from uuid import uuid4
from types import SimpleNamespace
from zipfile import ZipFile, ZIP_DEFLATED

from scan_release import index, scan


@contextmanager
def scratch(directory):
    # Inherit the build folder's permissions. The sandbox cannot read
    # Windows owner-only directories created by tempfile.mkdtemp().
    root = directory.resolve() / ("scan-test-" + uuid4().hex)
    root.mkdir()
    try:
        yield root
    finally:
        if root.resolve().parent == directory.resolve():
            shutil.rmtree(root)


def main(scanner):
    rng = Random(1937)
    with scratch(scanner.parent) as root:
        private = root / "private"
        paths = [private / "SLUS_200.01", private / "gen/ee/test.cpp",
                 private / "gen/vu1/test.cpp"]
        data = [rng.randbytes(8000) for _ in paths]
        for path, block in zip(paths, data):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(block)
        windows = {block[i:i + 16] for block in data for i in range(len(block) - 15)}
        with index(scanner, paths) as check:
            for payload in [b"", data[0][:15], data[0][-8:] + data[1][:8],
                            *[rng.randbytes(i) + block[i:i + 16 + i] + rng.randbytes(7)
                              for i in range(64) for block in data]]:
                expected = sum(payload[i:i + 16] in windows for i in range(len(payload) - 15))
                assert check(payload)[:2] == [expected, expected]
            check(data[0][31:47], mark=True)
            assert check(data[0][31:48])[:2] == [2, 1]

        args = SimpleNamespace(zip=root / "archive.zip", game="tag1", private=private,
                               scanner=scanner, report=root / "report.json", common=[])
        def pack(block):
            nested = io.BytesIO()
            with ZipFile(nested, "w", ZIP_DEFLATED) as z:
                z.writestr("sample", block)
            with ZipFile(args.zip, "w", ZIP_DEFLATED) as z:
                z.writestr("python.zip", nested.getvalue())
                z.writestr("extra", b"")

        pack(data[1][-15:])
        assert scan(args) == 0
        pack(data[2][-16:])
        assert scan(args) == 1
        report = json.loads(args.report.read_text())
        assert report["control"] == "found"
        assert report["matches"][-1]["file"] == "python.zip!sample"
        assert report["matches"][-1]["source"] == "gen/vu1/test.cpp"
        assert report["matches"][-1]["source_offset"] == len(data[2]) - 16
        # Evidence from an upstream toolchain archive is restricted to
        # Python and LLVM. Other subtrees cannot mask a planted sample.
        bundle = root / "upstream.zip"
        with ZipFile(bundle, "w") as z:
            z.writestr("other/python/python.exe", data[1][:16])
            z.writestr("other/toolchain/llvm/bin/clang-cl.exe", data[0][:16])
            z.writestr("other/bin/something", data[2][-16:])
        args.common = [bundle]
        assert scan(args) == 1
        pack(data[1][:16])
        assert scan(args) == 0
        report = json.loads(args.report.read_text())
        assert report["raw_windows"] == 1 and report["unexplained_windows"] == 0
        assert report["evidence"][0]["file_count"] == 2
        args.common = [args.zip]
        try:
            scan(args)
        except ValueError as e:
            assert "independent" in str(e)
        else:
            raise AssertionError("The candidate archive was accepted as evidence")
        rules(scanner, root, rng)
        print("Scanner checks passed")


def rules(scanner, root, rng):
    """Rules L, G, T, H and R decide what they say they decide, and nothing more."""
    import hashlib
    import struct
    from scan_release import generated, reviewed_runs
    private = root / "rules"
    words = "Press the button to select another fighter and continue".encode()
    table = b"".join(struct.pack("<f", v) for v in (0, 0, 1, 1, 0, 0, 0, -1, 0, 1, 255, 255, 1, 0, 0, 1)) * 2
    picture = bytes(rng.choice(b"\x00\x11\x10\x01") for _ in range(400))      # two colours, four byte values
    tens = b"".join(struct.pack("<d", float(f"1e{k}")) for k in range(18, 26))
    disc = (rng.randbytes(500) + bytes(300) + b"\x00\x00\x04\x00" * 3 + b"\xff" * 4 + bytes(40) + rng.randbytes(64)
            + words + rng.randbytes(64) + picture + rng.randbytes(64) + tens + rng.randbytes(64) + table[:40]
            + rng.randbytes(6000))
    code = (b"void unit_0001(Cpu &c, std::uint32_t pc) { if (depth < kMaxDepth) step(c); }\n"
            b"// program 11C4016D7C80A620 at 0x00123450\n" + rng.randbytes(40).hex().encode())
    for name, block in (("SLUS_200.01", disc), ("gen/ee/unit.cpp", code), ("gen/vu1/vu.cpp", rng.randbytes(64))):
        (private / name).parent.mkdir(parents=True, exist_ok=True)
        (private / name).write_bytes(block)
    paths = [private / "SLUS_200.01", private / "gen/ee/unit.cpp", private / "gen/vu1/vu.cpp"]
    with index(scanner, paths) as check:
        def verdict(block):
            raw, hits, *_, low, _ = check(block)
            return raw, hits, low
        # L1: a zero run of any length. L2: padding around a small number, in a short run.
        assert verdict(bytes(300)) == (285, 0, 285)
        small = b"\x00\x00\x04\x00" * 3 + b"\xff" * 4 + bytes(2)
        assert verdict(small)[1] == 0 and verdict(small)[2] == verdict(small)[0] > 0
        # L2 never decides a long run: a two-colour picture stays a match, as do ten simple floats in a row.
        assert verdict(picture)[1] > 300
        assert verdict(table[:40])[1] == 25
        # Words are a match (rule R may name them, at most 48 bytes).
        assert verdict(words)[1] == len(words) - 15
        # T decides only matches with translated code: the same mark does nothing for the disc.
        template = b"{ if (depth < kMaxDepth) step(c); }"
        assert verdict(template)[1] == len(template) - 15
        check(template, mark=2)
        assert verdict(template)[1] == 0
        check(words, mark=2)
        assert verdict(words)[1] == len(words) - 15
        # G: powers of ten are computed, not read.
        assert verdict(tens)[1] == len(tens) - 15
        for block in generated().values():
            check(block, mark=1)
        assert verdict(tens)[1] == 0
    order = generated()["MPEG/JPEG zigzag scan order"][8:72]
    assert sorted(order) == list(range(64)) and order[:10] == bytes([0, 1, 8, 16, 9, 2, 3, 10, 17, 24])
    # R: only short named runs; H: a hash of translated code.
    listing = root / "reviewed.json"
    def reviewed(*entries):
        listing.write_text(json.dumps({"format": 1, "reviewed": list(entries)}), encoding="utf-8")
        return reviewed_runs(listing)
    assert words[:40] in reviewed({"kind": "words", "text": words[:40].decode(), "what": "common words of a menu"})
    for bad in ({"kind": "words", "text": words.decode() * 2, "what": "too long to be reviewed"},
                {"kind": "words", "text": "short", "what": "too short to be a run"},
                {"kind": "number", "hex": picture[:64].hex(), "what": "a picture is not a number"},
                {"kind": "words", "text": words[:40].decode()},
                {"kind": "data", "hex": tens[:16].hex(), "what": "no such kind of entry"}):
        try:
            reviewed(bad)
        except (ValueError, KeyError):
            continue
        raise AssertionError("A reviewed entry outside the rule was accepted")
    args = SimpleNamespace(zip=root / "rules.zip", game="tag1", private=private, scanner=scanner,
                           report=root / "rules.json", common=[], reviewed=[listing], evidence=None)
    def pack(**files):
        with ZipFile(args.zip, "w", ZIP_DEFLATED) as z:
            for name, block in files.items():
                z.writestr(name, block)
    reviewed({"kind": "words", "text": words[:40].decode(), "what": "common words of a menu"})
    if str(scanner).lower().endswith(".dll"):
        pack(text=b"xx" + words[:40] + b"yy", recipe=b"vu1 11C4016D7C80A620 ok\n", numbers=tens)
        assert scan(args) == 0
        report = json.loads(args.report.read_text())
        assert report["reviewed_windows"] == 25 and report["hash_windows"] == 3 and report["unexplained_windows"] == 0
        pack(text=words)                       # one byte more than the reviewed run: no longer that run
        assert scan(args) == 1
        pack(picture=picture[:200])
        assert scan(args) == 1


if __name__ == "__main__":
    main(Path(sys.argv[1]))
