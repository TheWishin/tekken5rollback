# SPDX-License-Identifier: MIT
"""Game build identity for lobby pairing and the game handshake.

Installed games supply the same 16 hex digits on disk, on the wire and to the
runtime. The separate game id is checked in hello before a client can log in.
The expanded form is used by developer tools that generate synthetic builds.
"""
import hashlib
import json
import os
import re
from dataclasses import dataclass, field

from .profile import GAME, NAME, PROFILE

PREFIX = "ps2dr-build"
NETPLAY_VERSION = PROFILE["net_version"]
STAMP = "build_id.txt"


def _stamp(value):
    if not isinstance(value, str) or not re.fullmatch("[0-9a-fA-F]{16}", value) or not int(value, 16):
        raise ValueError("Expected a nonzero 16-digit hexadecimal build id")
    return value.lower()


def build_id(elf_sha1, code_id, net):
    return hashlib.sha1(f"{PREFIX}:{elf_sha1.lower()}:{code_id.lower()}:{net}".encode()).hexdigest()[:16]


@dataclass
class BuildInfo:
    elf_sha1: str
    code_id: str
    release: str = "dev"
    net: int = 1  # expanded developer builds retain their original protocol by default
    build_id: str = field(default="")
    game: str = GAME

    def __post_init__(self):
        if not self.build_id:
            self.build_id = build_id(self.elf_sha1, self.code_id, self.net)

    def as_wire(self):
        if not self.elf_sha1 and not self.code_id:
            return {"format": "installed", "id": self.build_id, "net": self.net,
                    "release": self.release, "game": self.game}
        return {"id": self.build_id, "elf": self.elf_sha1, "code": self.code_id,
                "net": self.net, "release": self.release, "game": self.game}

    @staticmethod
    def wire_id(build):
        """Validate an installed id or recompute a developer build from its components."""
        if build.get("format") == "installed":
            if (build.get("game") != GAME or type(build.get("net")) is not int
                    or build.get("net") != NETPLAY_VERSION):
                raise ValueError("Incorrect game or protocol version")
            return _stamp(build.get("id"))
        try:
            net = int(build.get("net", 0) or 0)
        except (TypeError, ValueError, OverflowError):
            net = 0
        return build_id(str(build.get("elf", "")), str(build.get("code", "")), net)

    @staticmethod
    def has_online(out):
        return os.path.isfile(os.path.join(out, "game", STAMP))

    @classmethod
    def from_build_id(cls, build, release="dev"):
        return cls("", "", release, net=NETPLAY_VERSION, build_id=_stamp(build))

    @classmethod
    def from_stamp(cls, path, release="dev"):
        with open(path, encoding="ascii") as f:
            if os.fstat(f.fileno()).st_size > 64:
                raise ValueError("Invalid build stamp")
            return cls.from_build_id(f.read().strip(), release)

    @staticmethod
    def game_title(out):
        return NAME

    @classmethod
    def from_out_dir(cls, out, release="dev"):
        return cls.from_stamp(os.path.join(out, "game", STAMP), release)

    def stamp_json(self):
        return json.dumps(self.as_wire())
