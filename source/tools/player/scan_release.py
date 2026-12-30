# SPDX-License-Identifier: GPL-3.0-or-later
"""Developer check for the unpacked contents of one release ZIP.

In a 64-bit developer shell, build the helper outside the checkout:
  clang++ -std=c++17 -O3 tools/player/scan_runs.cpp -o <out>/scan_runs.exe
  python -B tools/player/scan_release.py <zip> --game tag1 --private <private>
      --scanner <out>/scan_runs.exe [--report <out>/scan.json]

For scanning large packages without pipe transfers, the same Windows helper can
also be built as a DLL. Pass its path via --scanner in place of the EXE.
  clang++ -std=c++17 -O3 -shared -DSCAN_LIBRARY tools/player/scan_runs.cpp -o <out>/scan_runs.dll

A release must not hold a piece of the game. This check compares every file of
the ZIP (nested ZIPs included) with the private references: the disc's boot
program, for Tekken 5 its unpacked image, and the code translated from them.
Every run of 16 identical bytes is a match. A match is decided by one of the
rules below, and whatever no rule decides fails the check:

  L  low information   At most eight of the window's sixteen bytes are content:
                       it is periodic (zero runs, fill bytes), or it has so few
                       different byte values that 64 bits describe it, and the
                       run it belongs to is at most 32 bytes (scan_runs.cpp).
  P  public origin     The same 16 bytes are in pinned material that third
                       parties published and that cannot hold the game: the
                       Python and LLVM distribution, Microsoft's C++ runtime.
  G  generated         The same 16 bytes are in a table that a published
                       formula gives, computed here (generated()): powers of
                       ten as IEEE-754 numbers, the MPEG zigzag scan order.
  T  translator text   The reference is code translated from the disc, and the
                       same 16 bytes are in the translator's own source or in
                       what it writes for the synthetic programs of tests/ee
                       and tests/vu. T never decides a match with the disc.
  H  hash              The run is a 64-bit hash written as 16 hex digits and
                       the reference is translated code, which names the same
                       program by the same hash. A hash holds no game data.
  N  function name     The file is games/<game>/profile.proftext, profile_guide.parse
                       found nothing in it but function names, hashes and counts,
                       and the run lies in the name of a function of the
                       translated code: an address, no game data.
  R  reviewed          The exact run is an entry of scan_reviewed.json: a
                       person named what it is. Only short runs can be
                       entries (16 to 48 bytes): words and names as text,
                       or a named number or format. For the source archive
                       also "code": our hand-written C++ against translated code
                       (scan_reviewed_source.json, a second --reviewed).

P and T read tools/player/scan_evidence.json: each entry names the material,
says why it is independent and pins a digest of its files. Material whose
digest differs is refused, so the release itself or a folder with game data
cannot become evidence. A real piece of game data is never added to R: it is
removed from the release.
This byte comparison cannot detect transformed or recompiled assets.
"""
import argparse
import re
import hashlib
from contextlib import contextmanager
import io
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from zipfile import BadZipFile, ZipFile, is_zipfile

import profile_guide


def sources(game, private):
    paths = [private / ("SLUS_200.01" if game == "tag1" else "SLUS_210.59")]
    if game == "t5ps2":
        image = private / "image"
        required = ["SLUS_210.59.elf", "main_image.elf", *(f"module{i}.bin" for i in range(7)),
                    *(f"programs/{name}.BIN" for name in ("TK5DATA4", "T1", "T2", "T3", "DW"))]
        if not all((image / name).is_file() for name in required):
            raise ValueError("Missing unpacked image or program")
        paths.extend(sorted(p for p in image.rglob("*") if p.is_file()))
    generated = private / "gen"
    for folder in ("ee", "vu1"):
        if not any((generated / folder).rglob("*.cpp")):
            raise ValueError(f"Missing {folder} translation")
    paths.extend(sorted(p for p in generated.rglob("*") if p.is_file()))
    if any(p.stat().st_size == 0 for p in paths):
        raise ValueError("Empty private reference")
    return paths


def send(stream, *numbers):
    stream.write(struct.pack("<" + "Q" * len(numbers), *numbers))


def index(executable, paths):
    helper = _library_index if executable.suffix.lower() == ".dll" else _pipe_index
    return helper(executable, paths)


@contextmanager
def _library_index(executable, paths):
    import ctypes as ct
    dll = ct.CDLL(str(executable.resolve()))
    address, size = ct.c_void_p, ct.c_size_t
    dll.scan_create.argtypes = [size]
    dll.scan_create.restype = address
    dll.scan_add.argtypes = [address, ct.c_char_p, size]
    dll.scan_seal.argtypes = [address]
    dll.scan_compare.argtypes = [address, ct.c_char_p, size, ct.c_int, ct.POINTER(ct.c_uint64)]
    dll.scan_destroy.argtypes = [address]
    dll.scan_destroy.restype = None
    handle = dll.scan_create(sum(p.stat().st_size for p in paths))
    if not handle:
        raise ValueError("Unable to allocate reference index")
    try:
        for p in paths:
            data = p.read_bytes()
            if not dll.scan_add(handle, data, len(data)):
                raise ValueError("Unable to add scan reference")
        if not dll.scan_seal(handle):
            raise ValueError("Unable to index references")

        dll.scan_list.argtypes = [address, ct.c_char_p, size, ct.POINTER(ct.c_uint64),
                                  ct.POINTER(ct.c_uint64), size]

        dll.scan_translated.argtypes = [address, size]
        first = next((i for i, p in enumerate(paths) if "gen" in p.parts), len(paths))
        if first < len(paths) and not dll.scan_translated(handle, first):
            raise ValueError("Invalid reference order")

        def compare(data, mark=0):
            result = (ct.c_uint64 * 8)()
            if not dll.scan_compare(handle, data, len(data), int(mark), result):
                raise ValueError("Invalid scan request")
            return list(result)

        def spans(data, cap=4096):
            """Unexplained runs: (offset, length in bytes, reference index, reference offset)."""
            result, found = (ct.c_uint64 * 8)(), (ct.c_uint64 * (3 * cap))()
            if not dll.scan_list(handle, data, len(data), result, found, cap):
                raise ValueError("Invalid scan request")
            return [(found[3 * i], found[3 * i + 1] + 15, found[3 * i + 2] >> 32, found[3 * i + 2] & 0xffffffff)
                    for i in range(result[7])]

        compare.spans = spans
        yield compare
    finally:
        dll.scan_destroy(handle)


@contextmanager
def _pipe_index(executable, paths):
    with subprocess.Popen([str(executable.resolve())], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as child:
        try:
            send(child.stdin, len(paths), sum(p.stat().st_size for p in paths))
            for p in paths:
                with p.open("rb") as src:
                    send(child.stdin, p.stat().st_size)
                    shutil.copyfileobj(src, child.stdin)
            child.stdin.flush()
            if child.stdout.readline().strip() != b"READY":
                raise ValueError("Could not index references")

            first = next((i for i, p in enumerate(paths) if "gen" in p.parts), len(paths))
            if first < len(paths):
                send(child.stdin, 4, first)

            def compare(data, mark=0):
                send(child.stdin, {0: 2, 1: 1, 2: 3}[int(mark)], len(data))
                child.stdin.write(data)
                child.stdin.flush()
                values = list(map(int, child.stdout.readline().split()))
                if len(values) != 8:
                    raise ValueError("Invalid scan result")
                return values

            yield compare
            send(child.stdin, 0)
            child.stdin.flush()
            if child.wait(timeout=10):
                raise ValueError("Scanner failed")
        finally:
            if child.poll() is None:
                child.kill()


def members(archive, prefix="", depth=0, budget=None):
    if depth > 3:
        raise ValueError("Excessive ZIP nesting")
    if budget is None:
        budget = [4 << 30]
    with ZipFile(archive) as z:
        for info in z.infolist():
            if info.is_dir() and not info.file_size:
                continue
            budget[0] -= info.file_size
            if budget[0] < 0 or info.file_size > 512 << 20:
                raise ValueError("Oversized ZIP input")
            data = z.read(info)  # CRC checked. Never extract to disk.
            name = prefix + info.filename
            yield name, data
            if info.filename.lower().endswith(".zip") or data.startswith(b"PK\x03\x04"):
                nested = io.BytesIO(data)
                if not is_zipfile(nested):
                    raise ValueError("Invalid nested ZIP")
                yield from members(nested, name + "!", depth + 1, budget)


def evidence(path, archive, private):
    def check(p):
        resolved = p.resolve()
        if resolved == archive or private in resolved.parents or resolved == private:
            raise ValueError("Common evidence must be independent")

    check(path)
    if path.is_file() and path.suffix.lower() == ".zip":
        # Read portable dependencies from their independent upstream bundle.
        # Never include the other game's launcher, runtime or generated data.
        with ZipFile(path) as z:
            roots = [n[:-len("python/python.exe")] for n in z.namelist() if n.endswith("python/python.exe")]
            if len(roots) != 1 or roots[0] + "toolchain/llvm/bin/clang-cl.exe" not in z.namelist():
                raise ValueError("Unknown portable toolchain archive")
            for info in z.infolist():
                if not info.is_dir() and info.filename.startswith((roots[0] + "python/", roots[0] + "toolchain/llvm/")):
                    if info.file_size > 512 << 20 or ".." in info.filename.split("/") or "\\" in info.filename:
                        raise ValueError("Invalid toolchain archive member")
                    yield info.filename, z.read(info)
        return
    files = sorted(p for p in path.rglob("*") if p.is_file()) if path.is_dir() else [path]
    for p in files:
        check(p)
        yield p.relative_to(path).as_posix(), p.read_bytes()


def pinned(manifest, archive, private):
    """Entries of scan_evidence.json as (entry, iterator of (name, data))."""
    listed = json.loads(manifest.read_text(encoding="utf-8"))
    if listed.get("format") != 1:
        raise ValueError("Unknown evidence list")
    for entry in listed["evidence"]:
        if entry["rule"] not in ("P", "T") or not entry.get("why") or not entry.get("what"):
            raise ValueError("Evidence needs a rule, what it is and why it is independent")
        if not __import__("re").fullmatch("[0-9a-f]{64}", entry.get("tree_sha256", "")):
            raise ValueError(f"Evidence {entry['id']} has no pinned digest")

        def files(entry=entry):
            for item in entry.get("git", []):
                # A library checkout at a named upstream commit: the files as git holds them.
                repo = Path(item["repo"])
                head = subprocess.run(["git", "-C", str(repo), "rev-parse", "HEAD"], capture_output=True, text=True)
                if head.returncode or head.stdout.strip() != item["commit"]:
                    raise ValueError(f"Evidence {entry['id']}: {repo} is not at commit {item['commit']}")
                import tarfile
                job = subprocess.Popen(["git", "-C", str(repo), "archive", "--format=tar", item["commit"]],
                                       stdout=subprocess.PIPE)
                with tarfile.open(fileobj=job.stdout, mode="r|") as tar:
                    for member in tar:
                        if member.isfile():
                            yield repo.name + "/" + member.name, tar.extractfile(member).read()
                if job.wait():
                    raise ValueError(f"Evidence {entry['id']}: git archive failed in {repo}")
            for item in entry.get("paths", []):
                path = Path(item) if Path(item).is_absolute() else manifest.resolve().parents[2] / item
                if not path.exists():
                    raise ValueError(f"Evidence {entry['id']} is not on this PC: {item}")
                if entry.get("suffixes") and path.is_dir():
                    for p in sorted(path.rglob("*")):
                        if p.is_file() and p.suffix.lower() in entry["suffixes"]:
                            for name, data in evidence(p, archive, private):
                                yield p.relative_to(path).as_posix(), data
                else:
                    yield from evidence(path, archive, private)
        yield entry, files()


def generated():
    """Rule G: tables that a published formula gives. Each is computed here, nothing is read."""
    tens = b"".join(struct.pack("<d", float(f"1e{k}")) for k in range(-323, 309))
    tens_single = b"".join(struct.pack("<f", float(f"1e{k}")) for k in range(-45, 39))
    # Zigzag scan order of an 8x8 block (ISO/IEC 13818-2, 7.3 and ITU-T T.81, Figure A.6).
    order = sorted(range(64), key=lambda i: (i // 8 + i % 8, (i // 8 if (i // 8 + i % 8) % 2 else i % 8)))
    zigzag = bytes(order)
    # Counting numbers: 8-, 16- and 32-bit little-endian numbers below 65,536 that count up by
    # one, two, four or eight (index lists, offsets of equal records, every second code point).
    counting = b"".join(struct.pack(f"<{n}{code}", *range(first, limit, step))
                        for code, limit in (("B", 1 << 8), ("H", 1 << 16), ("I", 1 << 16))
                        for step in (1, 2, 4, 8) for first in range(step)
                        for n in [len(range(first, limit, step))])
    return {"powers of ten, IEEE-754 double": tens, "powers of ten, IEEE-754 single": tens_single,
            "MPEG/JPEG zigzag scan order": bytes(8) + zigzag + bytes(8), "counting numbers": counting}


HASH = re.compile(rb"(?<![0-9A-Fa-f])[0-9A-Fa-f]{16}(?![0-9A-Fa-f])")
LIMITS = {"words": 48, "name": 48, "number": 48, "format": 48, "code": 48}


def _inside_hash(data, offset, length):
    """True when every window of the run [offset, offset+length) overlaps one 16-digit hash by at least 12 bytes
    and the bytes outside it are separators (space, quote, comma, line end, x, underscore)."""
    for m in HASH.finditer(data, max(0, offset - 16), offset + length + 16):
        if m.start() - 4 <= offset and offset + length <= m.end() + 4:
            outside = data[offset:max(offset, m.start())] + data[min(offset + length, m.end()):offset + length]
            return all(c in b" \t\r\n\"',:;=_x()[]{}" for c in outside)
    return False


def _profile(name, data):
    """True for an execution profile that holds only names, hashes and counts."""
    if not re.fullmatch(r"(?:.*/)?games/(?:t5ps2|tag1)/profile\.proftext", name):
        return False
    try:
        return bool(profile_guide.parse(data))
    except ValueError:
        return False


def _inside_name(data, offset, length):
    """True when the run lies in one line of a checked profile and that line is a function's name."""
    line = data[data.rfind(b"\n", 0, offset) + 1:offset + length]
    return b"\n" not in line and line[:1] not in b"#0123456789"


def reviewed_runs(path):
    """scan_reviewed.json as {bytes of the run: entry}. Entries hold the run itself, as text or hex."""
    runs = {}
    for entry in json.loads(path.read_text(encoding="utf-8"))["reviewed"]:
        kind, what = entry.get("kind"), entry.get("what", "")
        if kind not in LIMITS or len(what) < 8:
            raise ValueError("A reviewed entry needs its kind and what it is")
        if kind in ("words", "name"):
            # Plain text; a C string may carry its NUL padding at either end. A run that begins or ends
            # inside a UTF-8 letter is written as hex.
            data = bytes.fromhex(entry["hex"]) if "hex" in entry else entry["text"].encode("utf-8")
            core = data.strip(b"\0").lstrip(bytes(range(0x80, 0xc0)))
            while core and core[-1] >= 0xc0:
                core = core[:-1]
            if any(c < 32 and c not in b"\n\r\t" for c in core) or len(core.strip()) < 6 or not core.decode("utf-8", "ignore").encode() == core:
                raise ValueError("Words and names are plain text")
        else:
            data = bytes.fromhex(entry["hex"])
        if not 16 <= len(data) <= LIMITS[kind]:
            raise ValueError(f"A reviewed {kind} run has 16 to {LIMITS[kind]} bytes")
        runs[data] = entry
    return runs


def scan(args):
    paths = sources(args.game, args.private)
    report = {"game": args.game, "sources": len(paths), "files": 0, "bytes": 0,
              "raw_windows": 0, "low_information_windows": 0, "reviewed_windows": 0,
              "unexplained_windows": 0, "matches": [], "unexplained": [],
              "common": [str(p) for p in args.common]}
    with args.zip.open("rb") as archive:
        report["archive_sha256"] = hashlib.file_digest(archive, "sha256").hexdigest()
    report["evidence"] = []
    archive_path, private_root = args.zip.resolve(), args.private.resolve()
    manifest = getattr(args, "evidence", None)
    reviewed = {}
    for listed in getattr(args, "reviewed", None) or []:
        reviewed.update(reviewed_runs(listed))
    report.update(generated_windows=0, hash_windows=0, name_windows=0)
    with index(args.scanner, paths) as compare:
        sets = [({"id": str(path), "rule": "P"}, evidence(path, archive_path, private_root))
                for path in args.common]
        if manifest:
            sets.extend(pinned(manifest, archive_path, private_root))
        for entry, files in sets:
            digest = hashlib.sha256()
            matched = 0
            count = 0
            buffered = []
            for name, data in files:
                digest.update(name.encode() + b"\0")
                digest.update(hashlib.sha256(data).digest())
                buffered.append(data)
                count += 1
            # Nothing is marked before the whole set equals its pin.
            if "tree_sha256" in entry and digest.hexdigest() != entry["tree_sha256"]:
                raise ValueError(f"Evidence {entry['id']} differs from its pinned digest: {digest.hexdigest()}")
            for data in buffered:
                matched += compare(data, mark=2 if entry["rule"] == "T" else 1)[0]
            report["evidence"].append({"path": entry["id"], "rule": entry["rule"], "file_count": count,
                                       "tree_sha256": digest.hexdigest(), "raw_windows": matched})
        for name, table in generated().items():
            report["evidence"].append({"path": name, "rule": "G", "file_count": 0,
                                       "tree_sha256": hashlib.sha256(table).hexdigest(),
                                       "raw_windows": compare(table, mark=1)[0]})
        # Feed a non-padding 16-byte sample from this boot through the same
        # ZIP reader and index used for the release. No sample on disk.
        with paths[0].open("rb") as f:
            sample = f.read(1 << 20)
        for offset in range(4096, len(sample) - 15, 16):
            block = sample[offset:offset + 16]
            if len(set(block)) >= 8 and compare(block)[1]:
                break
        else:
            raise ValueError("No usable control sample")
        control = io.BytesIO()
        with ZipFile(control, "w") as z:
            z.writestr("probe", block)
        result = compare(next(members(control))[1])
        if result[:2] != [1, 1] or result[5] != 16:
            raise ValueError("Scanner missed planted 16-byte control")
        report["control"] = "found"
        used = set()
        for name, data in members(args.zip):
            raw, hits, pos, ref, start, width, low, _ = compare(data)
            report["files"] += 1
            report["bytes"] += len(data)
            report["raw_windows"] += raw
            report["low_information_windows"] += low
            if hits and hasattr(compare, "spans"):
                open_spans, profile = [], _profile(name, data)
                for offset, length, ref, start in compare.spans(data):
                    chunk = data[offset:offset + length]
                    source = paths[ref].relative_to(args.private).as_posix()
                    # rule R; an entry of kind "code" never decides a match with the disc
                    if chunk in reviewed and (reviewed[chunk]["kind"] != "code" or source.startswith("gen/")):
                        report["reviewed_windows"] += length - 15
                        hits -= length - 15
                        used.add(chunk)
                        continue
                    if source.startswith("gen/") and length <= 24 and _inside_hash(data, offset, length):
                        report["hash_windows"] += length - 15     # rule H
                        hits -= length - 15
                        continue
                    if source.startswith("gen/") and profile and _inside_name(data, offset, length):
                        report["name_windows"] += length - 15     # rule N
                        hits -= length - 15
                        continue
                    span = {"file": name, "offset": offset, "bytes": length,
                            "sha256": hashlib.sha256(chunk).hexdigest(), "source": source, "source_offset": start}
                    if getattr(args, "detail", False):   # local review only: the bytes are in the release file
                        span["hex"] = chunk[:64].hex()
                        span["text"] = chunk[:64].decode("latin-1").encode("unicode_escape").decode("ascii")
                    open_spans.append(span)
                report["unexplained"].extend(open_spans[:200])
                if open_spans:
                    pos, width = open_spans[0]["offset"], max(s["bytes"] for s in open_spans)
                    ref_name, start = open_spans[0]["source"], open_spans[0]["source_offset"]
                else:
                    hits = 0
            elif hits:
                ref_name = paths[ref].relative_to(args.private).as_posix()
            report["unexplained_windows"] += hits
            if raw:
                entry = {"file": name, "raw_windows": raw, "low_information_windows": low,
                         "unexplained_windows": hits}
                if hits:
                    entry.update(offset=pos, source=ref_name, source_offset=start, longest_covered_span=width)
                report["matches"].append(entry)
        report["reviewed_entries_used"] = len(used)
        report["reviewed_entries_unused"] = len(set(reviewed) - used)
        report["reviewed_used"] = sorted(hashlib.sha256(run).hexdigest() for run in used)
    if not report["bytes"]:
        raise ValueError("Empty ZIP")
    if args.report:
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("16-byte planted sample found. %(sources)d references, %(files)d members, "
          "%(bytes)d bytes, %(raw_windows)d matching windows: %(low_information_windows)d low information, "
          "%(hash_windows)d hashes, %(name_windows)d function names, %(reviewed_windows)d reviewed, %(unexplained_windows)d unexplained." % report)
    return int(bool(report["unexplained_windows"]))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("zip", type=Path)
    p.add_argument("--game", choices=["tag1", "t5ps2"], required=True)
    p.add_argument("--private", type=Path, required=True)
    p.add_argument("--scanner", type=Path, required=True)
    p.add_argument("--report", type=Path)
    p.add_argument("--common", type=Path, action="append", default=[], help=argparse.SUPPRESS)
    p.add_argument("--evidence", type=Path, help="scan_evidence.json: pinned public material (rules P and T)")
    p.add_argument("--reviewed", type=Path, action="append", help="scan_reviewed.json: runs a person explained (rule R)")
    p.add_argument("--detail", action="store_true", help="put the bytes of unexplained runs into the report")
    args = p.parse_args()
    try:
        return scan(args)
    except (BadZipFile, OSError, ValueError, RuntimeError, AttributeError, KeyError, subprocess.SubprocessError) as e:
        print(f"Scan failed ({type(e).__name__}: {e}). Check inputs and native helper.", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
