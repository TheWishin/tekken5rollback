# SPDX-License-Identifier: GPL-3.0-or-later
"""Collect one game's public pages, manifests and notices before archive creation."""
import argparse
import json
from pathlib import Path
import posixpath
import re
import runpy

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
PAGES = "README QUICKSTART TROUBLESHOOTING KNOWN_ISSUES CONTROLS ONLINE FAQ PRIVACY CHANGELOG LINUX".split()
LANGUAGES = ("en", "de", "fr", "es", "pt-BR", "ja", "ko")
GAMES = ("t5ps2", "tag1")
LINK = re.compile(r"\]\(([^)]+)\)")


def pages(game):
    if game not in GAMES:
        raise ValueError("Choose a supported game")
    files = {}
    for language in LANGUAGES:
        folder = Path("docs", game)
        if language != "en":
            folder /= language
        for name in PAGES:
            path = folder / (name + ".md")
            files[path] = (ROOT / path).read_bytes()
    for topic in ("BUILD", "LAUNCHER", "GAME", "LOBBY"):
        path = Path("docs", "shared", topic + "_ERRORS.md")
        files[path] = (ROOT / path).read_bytes()
    for filename in ("release.json", "recomplauncher.json"):
        files[Path(filename)] = (HERE / game / filename).read_bytes()
    # The same root README works as the public repository landing page.
    source = files[Path("docs", game, "README.md")].decode("utf-8")

    def from_root(match):
        path = match[1]
        if path.startswith("../../release/"):
            return "](" + path[6:] + ")"
        return f"](docs/{game}/{path})"

    files[Path("README.md")] = LINK.sub(from_root, source).encode()
    for name in ("THIRD_PARTY_NOTICES.md", "APACHE_CHANGES.md", "legal/ENGINE.md",
                 "legal/GRAPHICS.md", "legal/TOOLS.md", "licenses/engine/t5nr.json",
                 "licenses/engine/patched.json"):
        files[Path("release", name)] = (HERE / name).read_bytes()
    return files


def collect_notices(source, references, t4, extra=None, chromium=None):
    def collector(section):
        return runpy.run_path(str(HERE / "licenses" / section / "stage.py"))["collect"]

    texts = collector("engine")(source, references, t4)
    for group in (collector("graphics")(references), collector("tools")(t4, extra, chromium)):
        if texts.keys() & group.keys():
            raise ValueError("Duplicate licence output")
        texts.update(group)
    return {Path("licenses", name): data for name, data in texts.items()}


def validate(files):
    members = {p.as_posix() for p in files}
    for path, data in files.items():
        if not data.strip():
            raise ValueError(f"Empty file {path}")
        if path.suffix != ".md" or path.parts[0] == "licenses":
            continue
        for link in LINK.findall(data.decode("utf-8")):
            target, _, anchor = link.partition("#")
            if not target:
                if not any(re.sub(r"[^\w -]", "", header.lower()).replace(" ", "-") == anchor
                           for header in re.findall(r"^#+ (.+)$", data.decode(), re.M)):
                    raise ValueError(f"Missing heading {link} in {path}")
                continue
            resolved = posixpath.normpath(posixpath.join(path.parent.as_posix(), target))
            if resolved not in members:
                raise ValueError(f"Broken link {link} in {path}")


def stage(game, dest, source, references, t4, *, check=False, extra=None, chromium=None):
    files = pages(game)
    files.update(collect_notices(source, references, t4, extra, chromium))
    validate(files)
    profile = json.loads((source / "games" / game / "profile.json").read_bytes())
    if profile["id"] != game or profile["name"] != json.loads(files[Path("recomplauncher.json")])["name"]:
        raise ValueError("Profile and manifest disagree")
    if dest is not None:
        dest = dest.resolve()
        if (dest / ".git").exists() or dest == ROOT:
            raise ValueError("Supply a separate distribution folder")
        for path, data in files.items():
            target = dest / path
            if not target.resolve().is_relative_to(dest) or target.is_symlink():
                raise ValueError(f"Unsafe destination for {path}")
            if check or target.exists():
                if not target.is_file() or target.read_bytes() != data:
                    raise ValueError(f"Missing or conflicting release file {path}")
        if not check:
            for path, data in files.items():
                target = dest / path
                if not target.exists():
                    target.parent.mkdir(parents=True, exist_ok=True)
                    with target.open("xb") as stream:
                        stream.write(data)
    return len(files)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", required=True, choices=GAMES)
    parser.add_argument("--source", type=Path, default=ROOT)
    for key in ("references", "t4"):
        parser.add_argument("--" + key, type=Path, required=True)
    for key in ("dest", "extra", "chromium"):
        parser.add_argument("--" + key, type=Path)
    parser.add_argument("--check", action="store_true", help="Compare against an assembled folder")
    args = parser.parse_args()
    if args.check and not args.dest:
        parser.error("--check needs --dest")
    count = stage(**vars(args))
    print(f"{args.game}: {count} files " + ("staged" if args.dest and not args.check else "verified"))
