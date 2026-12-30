# SPDX-License-Identifier: MIT
"""Read the selected game's lobby defaults and installed fight roster once per process."""
import json
import os
from pathlib import Path
import re


PACKAGE = Path(__file__).resolve().parent
ROOT = PACKAGE.parent.parent
GAMES = ("t5ps2", "tag1")


def read_json(path):
    with open(path, encoding="utf-8-sig") as stream:
        return json.load(stream)


def _entries(rows, fighters, defaults):
    """Keep lobby keys separate from the numeric indexes used for direct fights."""
    result = []
    keys = set()
    indexes = set()
    # Protocol IDs are kept short and stable when an installed profile changes indexes.
    aliases = {entry["profile_id"]: entry["key"] for entry in defaults if "profile_id" in entry}
    for row in rows:
        index = row["index"]
        if type(index) is not int or not 0 <= index <= 255 or index in indexes:
            raise ValueError("Invalid or duplicate fight index")
        indexes.add(index)
        key = row.get("key") or aliases.get(row.get("id")) or row.get("id")
        if not isinstance(key, str):
            key = row["name"] if fighters else f"s{index:02d}"
            if not fighters:
                key = next((s["key"] for s in defaults if s.get("name") == row.get("name") and s.get("name")), key)
        key = re.sub(r"[^a-z0-9_]+", "_", key.lower()).strip("_")
        if not key or key == "random" or key in keys:
            raise ValueError("Invalid or duplicate lobby key")
        keys.add(key)
        result.append(dict(row, id=index, key=key))
    if not result:
        raise ValueError("Empty fight roster")
    return result


def load(game, root=ROOT):
    if game not in GAMES:
        raise ValueError("PS2L_GAME must be t5ps2 or tag1")
    defaults = PACKAGE / "data" / (game + ".json")
    data = read_json(defaults)
    path = Path(root) / "games" / game / "profile.json"
    if not path.is_file():
        # Standalone lobby tools and source checkouts without an installed game.
        return data, defaults
    installed = read_json(path)
    if installed["id"] != game:
        raise ValueError("The installed profile belongs to another game")
    if installed.get("players_per_side", data["team"]) != data["team"]:
        raise ValueError("Invalid number of fighters per side")
    data.update(name=installed["name"], short_name=installed.get("short_name", data["short_name"]),
                fighters=_entries(installed["fighters"], True, data["fighters"]), status="installed")
    if installed.get("stages"):
        data["stages"] = _entries(installed["stages"], False, data["stages"])
    if game == "tag1":
        # The current direct-fight driver only accepts model slots 0..33.
        for fighter in data["fighters"]:
            if fighter["id"] > 33:
                fighter["selectable"] = False
    for setting in ("rounds", "seconds"):
        value = installed.get(setting)
        if isinstance(value, list):
            data[setting]["choices"] = value
        elif isinstance(value, dict):
            data[setting].update(value)
    return data, path


GAME = os.environ.get("PS2L_GAME") or os.environ.get("PS2G_LOBBY_GAME") or "t5ps2"
PROFILE, PROFILE_PATH = load(GAME)
TEAM = PROFILE["team"]
NAME = PROFILE["name"]
PORT = PROFILE["port"]
