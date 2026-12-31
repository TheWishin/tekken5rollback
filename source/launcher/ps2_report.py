# SPDX-License-Identifier: MIT
"""Small, local problem report: selected text logs only, with common privacy scrubbing.

No game files, saves, screenshots, environment dump or network access. Can also be
used from a shell: python launcher/ps2_report.py --output <report.zip>.
"""
import argparse
from pathlib import Path
import re
import stat
import zipfile


ROOT = Path(__file__).resolve().parent.parent
# The game's own output of the last two starts, the build's log and state, and the online logs of the last match.
# Treat even these logs as untrusted. A failed launch may have echoed its environment.
LOG_FILES = ("logs/launcher/last_run.log", "logs/launcher/previous_run.log", "logs/build_game.log",
             "logs/build_game_state.json", "logs/net.log", "logs/net_frames.log",
             "logs/launcher/linux-start.log")       # written by play-on-linux.sh
MAX_LOG_BYTES = 64 * 1024 * 1024
_PRIVATE = re.compile(
    r"private key|\bbearer\s+\S|PS2G_NET_(?:KEY|NAMES|PEER|BIND)\b|"
    r"(?<![a-z0-9])(?:password|passwd|secret|token|api[_-]?key|access[_-]?token|"
    r"authorization|cookie|session[_-]?(?:id|key)|player[_-]?names?|username)"
    r"\b[\"']?\s*(?:[:=]|\s+\S)", re.I)
_OMITTED = "[diagnostic record omitted: private content]"
_EMAIL = re.compile(r"(?<![\w.%+-])[\w.%+-]+@[\w.-]+\.[a-z]{2,}\b", re.I)
_ADDRESS = re.compile(
    r"(?<![\w:])(?:[0-9a-f]{0,4}:){2,}[0-9a-f:.]+(?:%[\w.-]+)?|"
    r"(?<![\d.])(?:\d{1,3}\.){3}\d{1,3}(?::\d+)?(?!\d)", re.I)
_ENDPOINT = re.compile(r"\b(?:https?|wss?|udp|tcp|join)://?[^\s\"<>]*|\bjoin:[^\s\"<>]+", re.I)
_PATH = re.compile(r"(?:[a-z]:[\\/]|\\\\|(?<![\w:])/(?!\s))[^\"<>|]*", re.I)


def scrub_text(text):
    """The same rules apply to every included text log and the report summary."""
    safe = []
    in_key = False
    for line in text.splitlines():
        if in_key or re.search(r"BEGIN [^-\r\n]*PRIVATE KEY", line, re.I):
            if not in_key:
                safe.append(_OMITTED)
            in_key = not re.search(r"END [^-\r\n]*PRIVATE KEY", line, re.I)
            continue
        if len(line) > 16384 or re.search(r"[\x00-\x08\x0b\x0c\x0e-\x1f]", line):
            continue
        if _PRIVATE.search(line):
            safe.append(_OMITTED)
            continue
        line = _ENDPOINT.sub("[endpoint]", line)
        line = _PATH.sub("[path]", line)
        line = _ADDRESS.sub("[address]", line)
        line = _EMAIL.sub("[email]", line)
        safe.append(line)
    return "\n".join(safe) + ("\n" if safe else "")


def source_path(root, name):
    """Where the log `name` is on disk."""
    return Path(root) / name


def _is_link(info):
    """A symbolic link or a junction: its reparse tag has the "name surrogate" bit. The folders and files of
    OneDrive (often the Desktop and Documents) are reparse points too, but they are the player's own."""
    return stat.S_ISLNK(info.st_mode) or bool(getattr(info, "st_reparse_tag", 0) & 0x20000000)


def _no_links(path):
    for item in (path, *path.parents):
        if item.exists() and _is_link(item.lstat()):
            raise ValueError("Links/reparse points are not report sources.")


def create_report(output, root=None, *, selected=None, note="", include_index=False):
    """Write a new zip; return its path. A missing log is stated, never invented."""
    root = Path(root or ROOT).absolute()
    output = Path(output).absolute()
    _no_links(root)
    _no_links(output.parent)
    entries = {}
    notes = []
    if note.strip():
        entries["note.txt"] = scrub_text(note)[:2000]
    for name in LOG_FILES:
        if selected is not None and not selected.get(name, False):
            continue
        path = source_path(root, name)
        _no_links(path)
        if not path.is_file():
            if not name.endswith("linux-start.log"):        # it exists on Linux only
                notes.append(name + ": not found.")
            continue
        if path.stat().st_size > MAX_LOG_BYTES:
            notes.append(name + ": omitted (over 64 MiB).")
            continue
        entries[name] = scrub_text(path.read_text(encoding="utf-8", errors="replace"))
    # Import by file location as well as ordinary import: another launcher can load this module under a generated
    # name without adding this folder to sys.path.
    import importlib.util
    import sys
    here = str(Path(__file__).resolve().parent)
    if here not in sys.path:
        sys.path.insert(0, here)
    spec = importlib.util.spec_from_file_location("_ps2_report_core", Path(__file__).with_name("ps2core.py"))
    core = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(core)
    core.check_output_path(output)
    info = core.version_info()
    try:            # the launcher's own lines about the last online match: netcode, delay, rollbacks
        path = source_path(root, "logs/net.log")
        _no_links(path)
        online = path.read_text(encoding="utf-8").splitlines()[0][:200]
    except (OSError, ValueError, IndexError):
        online = "none"
    notes.insert(0, "Last online match: " + online + ".")
    head = "%s problem report\ngame %s, version %s, build id %s\n" % (
        core.P.name, core.P.id, info["version"], info["build_id"] or "-")
    entries["report.txt"] = scrub_text(head + "Selected text logs only; paths and addresses are redacted.\n"
                                       + "\n".join(notes))
    # Exclusive creation prevents silently overwriting another report or a log.
    with zipfile.ZipFile(output, "x", compression=zipfile.ZIP_DEFLATED) as archive:
        # The shared upload format includes an index of the cleaned members.
        # Only the fixed archive names go here, never the source paths.
        if include_index:
            archive.writestr("contents.txt", core.P.name + " problem report\n\n" + "\n".join(entries) + "\n")
        for name, text in entries.items():
            archive.writestr(name, text.encode("utf-8"))
    return str(output)


def main(argv=None):
    parser = argparse.ArgumentParser(description="Save a local problem report with private paths removed.")
    parser.add_argument("--output", required=True)
    args = parser.parse_args(argv)
    try:
        print(create_report(args.output))
    except (OSError, ValueError) as error:
        parser.exit(1, "Could not save the problem report: %s\n" % error)


if __name__ == "__main__":
    main()
