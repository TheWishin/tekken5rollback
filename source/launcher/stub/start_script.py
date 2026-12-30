# SPDX-License-Identifier: MIT
"""The start file of a package without a start program of its own: "Start <game>.cmd".

Microsoft's scanner calls nearly every new, small, unsigned start program a trojan, whatever it does (30 December
2026: seven differently built ones, each flagged by Microsoft alone; the released one too, three hours after it had
been clean). A .cmd is a text everybody can read. It is run by Windows' own cmd.exe and starts Python's own signed
pythonw.exe, exactly like ps2_stub.c.

A game uses it when exe.launcher in its games/<id>/profile.json ends in .cmd.
"""
from pathlib import Path
import re

TEMPLATE = Path(__file__).resolve().parent / "start.cmd"


def wanted(profile):
    return profile.launcher_exe.lower().endswith(".cmd")


def text(profile):
    """The file's bytes: ASCII with Windows line ends, whatever git made of the template."""
    if not re.fullmatch(r"[\w .()-]+", profile.name, re.ASCII) or not re.fullmatch(r"[a-z0-9]+", profile.id):
        raise ValueError(f"Invalid launcher profile: {profile.path}")
    lines = TEMPLATE.read_text(encoding="ascii").splitlines()
    body = "\r\n".join(lines).replace("@GAME_NAME@", profile.name).replace("@GAME_ID@", profile.id)
    return (body + "\r\n").encode("ascii")
