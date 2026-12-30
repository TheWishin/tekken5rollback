# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate a player's ISO before any extraction or translation."""

import hashlib
import os
from pathlib import Path
import re
import stat


class DiscError(ValueError):
    """A player-correctable image error (build exit code 2)."""

    def __init__(self, reason, message):
        super().__init__(message)
        self.reason = reason


_SECTOR = 2048
_PACKED = {".zip", ".rar", ".7z", ".gz", ".bz2", ".xz", ".zst", ".chd", ".cso",
           ".zso", ".dax", ".isz", ".rvz", ".tar", ".tgz", ".001"}
_MAGIC = (b"PK\x03\x04", b"7z\xbc\xaf\x27\x1c", b"Rar!\x1a\x07", b"\x1f\x8b", b"BZh",
          b"\xfd7zXZ\0", b"\x28\xb5\x2f\xfd", b"MComprHD", b"CISO", b"ZISO")


def _damaged():
    return DiscError("bad_dump", "The ISO is incomplete, damaged or missing its PS2 boot files. "
                     "Make a fresh ISO from your USA disc.")


def _extent(src, record, limit):
    offset = int.from_bytes(record[2:6], "little") * _SECTOR
    size = int.from_bytes(record[10:14], "little")
    if not 0 < size <= limit:
        raise _damaged()
    src.seek(offset)
    data = src.read(size)
    if len(data) != size:
        raise _damaged()
    return data


def _read_root(src, name, limit):
    # Both discs have a primary ISO 9660 descriptor at sector 16.
    src.seek(16 * _SECTOR)
    descriptor = src.read(_SECTOR)
    if len(descriptor) != _SECTOR or descriptor[:6] != b"\x01CD001":
        raise _damaged()
    directory = _extent(src, descriptor[156:190], 1 << 20)
    wanted = name.encode("ascii").upper()
    pos = 0
    while pos < len(directory):
        size = directory[pos]
        if not size:  # padding up to the next sector
            pos += _SECTOR - pos % _SECTOR
            continue
        entry = directory[pos:pos + size]
        if len(entry) != size or size < 34 or 33 + entry[32] > size:
            raise _damaged()
        filename = entry[33:33 + entry[32]].split(b";", 1)[0].upper()
        if filename == wanted and not entry[25] & 2:
            return _extent(src, entry, limit)
        pos += size
    raise _damaged()


def read_iso_file(path, name, limit=64 << 20):
    """Read a regular file in the root of a verified ISO."""
    with open(path, "rb") as src:
        return _read_root(src, name, limit)


def _check_format(src, suffix):
    head = src.read(512)
    if suffix in _PACKED or head.startswith(_MAGIC):
        raise DiscError("packed", "This is an archive or compressed image. Extract it first, "
                        "then choose the uncompressed .iso file.")
    if (suffix in {".bin", ".cue", ".img", ".mdf", ".mds", ".ccd"}
            or head.startswith(b"\x00" + b"\xff" * 10 + b"\x00")
            or re.search(rb'(?im)^\s*FILE\s+.+\s+BINARY\s*$', head)):
        raise DiscError("bin_cue", "This is a raw disc image or track list (.bin/.cue). "
                        "Save the data track as a 2048-byte-per-sector .iso and select that file.")
    if suffix != ".iso":
        raise DiscError("not_iso", "Choose the uncompressed .iso file from your USA PS2 disc.")


def _check_serial(src, disc):
    cnf = _read_root(src, "SYSTEM.CNF", 64 << 10)
    match = re.search(rb"(?im)^\s*BOOT2\s*=\s*cdrom0:[\\/]*([A-Z]{4})[_-](\d{3})\.?(\d{2})(?=[;\s]|$)", cnf)
    if not match:
        raise _damaged()
    prefix, first, last = (part.decode("ascii").upper() for part in match.groups())
    serial = f"{prefix}-{first}{last}"
    if serial == disc["serial"]:
        return
    if prefix in {"SLES", "SCES", "SCED", "SLED"}:
        reason, which = "european", "a European disc"
    elif prefix in {"SLPS", "SLPM", "SCPS", "SCPM", "PAPX", "PBPX"}:
        reason, which = "japanese", "a Japanese disc"
    else:
        reason, which = "wrong_disc", "a different disc"
    raise DiscError(reason, f"This is {which} ({serial}). Choose the USA disc for "
                    f"{disc['title']} ({disc['serial']}).")


def verify_disc(path, profile, progress=None):
    """Return the approved SHA-256. progress(bytes_read, total) may cancel by raising."""
    path = Path(path)
    disc = profile["disc"]
    try:
        if not stat.S_ISREG(path.stat().st_mode):
            raise DiscError("not_iso", "Select an .iso file, not a folder or drive.")
        src = path.open("rb")
    except (FileNotFoundError, NotADirectoryError) as exc:
        raise DiscError("missing_iso", "The ISO could not be found. Choose the file again.") from exc
    with src:
        _check_format(src, path.suffix.lower())
        # Report the region or wrong title even when the image size differs.
        _check_serial(src, disc)
        total = os.fstat(src.fileno()).st_size
        if total != disc["size"]:
            raise DiscError("wrong_size", f"The ISO has {total:,} bytes. This disc needs "
                            f"{disc['size']:,} bytes. Make a fresh ISO from your USA disc.")
        src.seek(0)
        digest = hashlib.sha256()
        done, last = 0, -1
        while done < total:
            block = src.read(min(4 << 20, total - done))
            if not block:
                raise _damaged()
            digest.update(block)
            done += len(block)
            percent = 100 * done // total
            if progress and percent != last:
                progress(done, total)
                last = percent
        if src.read(1):
            raise _damaged()
    result = digest.hexdigest()
    if result not in (value.lower() for value in disc["sha256"]):
        raise DiscError("bad_dump", f"The ISO checksum does not match {disc['serial']}. "
                        "The image may be modified, damaged or a different revision. "
                        "Make a fresh, unmodified ISO from your USA disc.")
    return result
