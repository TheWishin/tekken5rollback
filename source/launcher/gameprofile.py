# SPDX-License-Identifier: MIT
"""The game this launcher belongs to: games/<id>/profile.json (name, disc, colours, fighters, stages, release).

One launcher code base serves Tekken 5 Rollback (t5ps2) and Tekken Tag Rollback (tag1). Which game:
PS2L_GAME, else `--game <id>` on the command line, else release.json ("game"), else the only profile in games/,
else t5ps2. Standard library only; no window.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FALLBACK_GAME = "t5ps2"
DEFAULT_COLOURS = {"icon_bg": "#16181f", "icon_fg": "#f4f4f6", "icon_bar": "#3d8bff"}


def _json(path):
    try:
        with open(path, "r", encoding="utf-8-sig") as f:
            data = json.load(f)
        return data if isinstance(data, dict) else None
    except (OSError, ValueError, RecursionError):
        return None


def available(root=ROOT):
    """Ids of the games that have a profile in this folder, sorted."""
    try:
        names = sorted(os.listdir(os.path.join(root, "games")))
    except OSError:
        return []
    return [n for n in names if os.path.isfile(os.path.join(root, "games", n, "profile.json"))]


def game_id(root=ROOT, argv=None, env=None):
    env = os.environ if env is None else env
    argv = sys.argv if argv is None else argv
    found = available(root)
    wanted = env.get("PS2L_GAME") or ""
    for i, arg in enumerate(argv):
        if arg == "--game" and i + 1 < len(argv):
            wanted = wanted or argv[i + 1]
        elif arg.startswith("--game="):
            wanted = wanted or arg[len("--game="):]
    if not wanted:
        release = _json(os.path.join(root, "release.json")) or {}
        wanted = release.get("game") if isinstance(release.get("game"), str) else ""
    if wanted in found:
        return wanted
    if len(found) == 1:
        return found[0]
    return FALLBACK_GAME if FALLBACK_GAME in found or not found else found[0]


class Profile:
    """Read-only view of one profile.json. Missing fields give plain defaults, never an exception."""

    def __init__(self, data, path=""):
        self.data = data if isinstance(data, dict) else {}
        self.path = path

    def get(self, key, default=None):
        node = self.data
        for part in key.split("."):
            if not isinstance(node, dict) or part not in node:
                return default
            node = node[part]
        return node

    def _text(self, key, default=""):
        value = self.get(key)
        return value if isinstance(value, str) and value else default

    @property
    def ok(self):
        return bool(self._text("id") and self._text("name") and self._text("disc.boot"))

    id = property(lambda self: self._text("id", FALLBACK_GAME))
    name = property(lambda self: self._text("name", "PS2 game"))                 # "Tekken 5 Rollback"
    short_name = property(lambda self: self._text("short_name", self.name))      # "Tekken 5"
    disc_title = property(lambda self: self._text("disc.title", self.short_name))  # "Tekken 5 (USA)"
    serial = property(lambda self: self._text("disc.serial"))                    # "SLUS-21059"
    boot = property(lambda self: self._text("disc.boot").upper())                # "SLUS_210.59"
    window_title = property(lambda self: self._text("window_title", self.short_name.upper()))
    launcher_exe = property(lambda self: self._text("exe.launcher", self.name + ".exe"))
    player_exe = property(lambda self: self._text("exe.player", "ps2play.exe"))
    lobby_tag = property(lambda self: self._text("lobby.tag", self.id))
    online_dir = property(lambda self: self._text("lobby.online_dir", "".join(c for c in self.name if c.isalnum())))

    @property
    def disc(self):
        """'Tekken 5 (USA), SLUS-21059': how every text names the supported disc."""
        return "%s, %s" % (self.disc_title, self.serial) if self.serial else self.disc_title

    @property
    def extensions(self):
        value = self.get("disc.extensions")
        if isinstance(value, list) and value and all(isinstance(v, str) and v.isalnum() for v in value):
            return [v.lower() for v in value]
        return ["iso"]

    @property
    def other_discs(self):
        value = self.get("disc.other")
        return {str(k).upper(): str(v) for k, v in value.items()} if isinstance(value, dict) else {}

    @property
    def iso_size(self):
        value = self.get("disc.size")
        return value if isinstance(value, int) and not isinstance(value, bool) and value > 0 else 0

    @property
    def colours(self):
        value = self.get("colours")
        out = dict(DEFAULT_COLOURS)
        if isinstance(value, dict):
            out.update({k: v for k, v in value.items() if isinstance(k, str) and isinstance(v, str)
                        and len(v) == 7 and v.startswith("#")})
        return out

    @property
    def rounds(self):
        value = self.get("rounds")
        if isinstance(value, list) and value and all(isinstance(v, int) and 1 <= v <= 9 for v in value):
            return list(value)
        return [1, 2, 3, 4, 5]

    @property
    def fighters(self):
        value = self.get("fighters")
        return [f for f in value if isinstance(f, dict) and f.get("name")] if isinstance(value, list) else []

    @property
    def stages(self):
        value = self.get("stages")
        return [s for s in value if isinstance(s, dict) and s.get("name")] if isinstance(value, list) else []

    @property
    def release(self):
        """{'enabled', 'owner', 'repo', 'repo_id', 'asset', 'public_keys', 'discord'}: where updates come from."""
        value = self.get("release")
        value = value if isinstance(value, dict) else {}
        keys = value.get("public_keys")
        return {"enabled": value.get("enabled") is True,
                "owner": str(value.get("owner") or ""), "repo": str(value.get("repo") or ""),
                "repo_id": str(value.get("repo_id") or ""), "asset": str(value.get("asset") or ""),
                "public_keys": tuple(k for k in keys if isinstance(k, str)) if isinstance(keys, list) else (),
                "discord": str(value.get("discord") or "")}


def load(game=None, root=ROOT):
    game = game or game_id(root)
    path = os.path.join(root, "games", game, "profile.json")
    return Profile(_json(path), path)


P = load()
