# SPDX-License-Identifier: MIT
"""Which PS2 disc is this file? Reads only the directory and SYSTEM.CNF of a disc image (a few kB, no hashing).

    found, reason = probe(path)        # ('SLUS_210.59', '') or (None, 'not a readable PS2 disc image')
    data = read_file(path, "SLUS_210.59")

Understands a plain image (2048 bytes per sector, .iso) and a raw CD image (2352 bytes per sector, .bin /.img,
mode 1 and mode 2). Standard library only, never raises for a wrong or damaged file. Written for this launcher.
"""
import os
import re
import struct

SECTOR = 2048
_LAYOUTS = ((2048, 0), (2352, 24), (2352, 16), (2336, 8))     # (bytes per sector, offset of the user data)
MAX_DIR = 1 << 20
_cache = {}


class DiscError(Exception):
    pass


class Image:
    """An ISO 9660 image opened read-only. Use as a context manager."""

    def __init__(self, path):
        self.f = open(path, "rb")
        try:
            self.size = os.fstat(self.f.fileno()).st_size
            self.raw, self.skip = self._layout()
            pvd = self.sectors(16, 1)
            if pvd[0:1] != b"\x01" or pvd[1:6] != b"CD001":
                raise DiscError("no ISO 9660 volume")
            self.root = struct.unpack_from("<II", pvd, 156 + 2)[0], struct.unpack_from("<I", pvd, 156 + 10)[0]
            if not 0 < self.root[1] <= MAX_DIR:
                raise DiscError("the root directory is damaged")
        except BaseException:
            self.f.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.f.close()

    def _layout(self):
        for raw, skip in _LAYOUTS:
            self.f.seek(16 * raw + skip)
            if self.f.read(6)[1:6] == b"CD001":
                return raw, skip
        raise DiscError("no ISO 9660 volume")

    def sectors(self, lba, count):
        out = bytearray()
        for i in range(count):
            self.f.seek((lba + i) * self.raw + self.skip)
            block = self.f.read(SECTOR)
            if len(block) != SECTOR:
                raise DiscError("the image ends too early")
            out += block
        return bytes(out)

    def entries(self, lba, size):
        """(name, lba, size, is_dir) of a directory."""
        data = self.sectors(lba, (size + SECTOR - 1) // SECTOR)
        pos = 0
        while pos < size:
            length = data[pos]
            if length == 0:                       # the rest of this sector is padding
                pos = (pos // SECTOR + 1) * SECTOR
                continue
            if length < 34 or pos + length > len(data):
                raise DiscError("a directory is damaged")
            ext, dsize = struct.unpack_from("<I", data, pos + 2)[0], struct.unpack_from("<I", data, pos + 10)[0]
            flags, nlen = data[pos + 25], data[pos + 32]
            name = data[pos + 33:pos + 33 + nlen]
            pos += length
            if name in (b"\x00", b"\x01"):
                continue
            yield name.decode("ascii", "replace").split(";")[0].upper(), ext, dsize, bool(flags & 2)

    def find(self, name):
        """(lba, size) of a file by its path ('SYSTEM.CNF', 'DIR/FILE.BIN'), or None."""
        lba, size = self.root
        parts = [p for p in name.upper().replace("\\", "/").split("/") if p]
        for depth, part in enumerate(parts):
            last = depth == len(parts) - 1
            for entry, ext, dsize, is_dir in self.entries(lba, size):
                if entry == part and is_dir != last:
                    lba, size = ext, dsize
                    break
            else:
                return None
            if not last and not 0 < size <= MAX_DIR:
                raise DiscError("a directory is damaged")
        return lba, size

    def read(self, lba, size):
        return self.sectors(lba, (size + SECTOR - 1) // SECTOR)[:size]


def probe(path):
    """(BOOT2 name or None, reason). Cached by path, size and time."""
    try:
        st = os.stat(path)
        key = (os.path.normcase(os.path.abspath(path)), st.st_size, st.st_mtime_ns)
    except (OSError, TypeError, ValueError):
        return None, "file not found"
    if key in _cache:
        return _cache[key]
    found, reason = None, "not a readable PS2 disc image"
    try:
        with Image(path) as image:
            entry = image.find("SYSTEM.CNF")
            if entry is None or not 0 < entry[1] <= 64 * 1024:
                reason = "a disc image without a PS2 game on it (no SYSTEM.CNF)"
            else:
                cnf = image.read(*entry).decode("ascii", "replace")
                m = re.search(r"BOOT2\s*=\s*cdrom0:\\?([^;\s\r\n]+)", cnf, re.I)
                if m:
                    found, reason = m.group(1).upper(), ""
                else:
                    reason = "a disc image without a PS2 game on it (no BOOT2 line)"
    except (DiscError, OSError, struct.error, ValueError, IndexError):
        pass
    _cache[key] = (found, reason)
    return found, reason


def read_file(path, name, limit=64 << 20):
    """The bytes of one file of the image; DiscError when it is not there or larger than `limit`."""
    with Image(path) as image:
        entry = image.find(name)
        if entry is None:
            raise DiscError("%s is not on this disc" % name)
        if entry[1] > limit:
            raise DiscError("%s is too large" % name)
        return image.read(*entry)


def serial(disc_id):
    """'SLUS_210.59' -> 'SLUS-21059' (the serial printed on the disc)."""
    return (disc_id or "").replace("_", "-").replace(".", "")
