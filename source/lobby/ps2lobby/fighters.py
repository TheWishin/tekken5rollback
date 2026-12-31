# SPDX-License-Identifier: MIT
"""Lobby fighter/team keys and profile indexes for PS2G_FIGHT."""
import os
import random

from . import profile
from .i18n import t

RANDOM = "random"


class Table:
    def __init__(self, path=None):
        path = path or os.environ.get("T5_FIGHTERS_FILE")
        if path and os.path.abspath(path) == str(profile.PROFILE_PATH):
            path = None
        d = profile.read_json(path) if path else profile.PROFILE
        self.path = str(path or profile.PROFILE_PATH)
        self.status = d.get("status", "")
        self.game = d.get("game", d.get("id", profile.GAME))
        self.team = d.get("team", 1)
        self.legacy = self.game == "t5" or os.path.basename(self.path) == "fighters_t5.json"
        self.rounds = d.get("rounds", profile.PROFILE["rounds"])["choices"]
        self.seconds = d.get("seconds", profile.PROFILE["seconds"])["choices"]
        self.fighter_ids_from_game = self.stage_ids_from_game = True
        self.fighters = [dict(x) for x in d["fighters"]]
        self.stages = [dict(x) for x in d["stages"]]
        self._f = {x["key"]: x for x in self.fighters}
        self._s = {x["key"]: x for x in self.stages}

    @property
    def placeholder(self):
        return self.status == "placeholder"

    def fighter(self, key):
        return self._f.get(key)

    def stage(self, key):
        return self._s.get(key)

    def fighter_by_id(self, fid):
        """The fighter with the game's character id (the in-game select reports ids), or None."""
        for x in self.fighters:
            if x["id"] == fid:
                return x
        return None

    def stage_by_id(self, sid):
        """The stage with the game's stage id, or None."""
        for x in self.stages:
            if x["id"] == sid:
                return x
        return None

    def fighter_name(self, key):
        def member(k):
            x = self._f.get(k)
            return x["name"] if x else (t("Random") if k == RANDOM else (k or "?"))
        return " + ".join(map(member, (key or "").split("+")))

    def stage_name(self, key):
        x = self._s.get(key)
        if x is None:
            return t("Random") if key == RANDOM else (key or "?")
        return x.get("name") or t("Stage {number}", number=x["id"] + 1)

    # Fighters for casual matches only (Jinpachi) and the third costumes: a launcher switches them off while its
    # server does not know them (feature "more_fighters").
    extras = True

    def selectable(self, casual=False):
        """The fighters of every match, also of a random draw; casual=True adds those for casual matches only."""
        return [x for x in self.fighters if not x.get("boss") and not x.get("unverified")
                and x.get("selectable", True) and (casual and self.extras or not x.get("casual"))]

    def casual_only(self, key):
        """The name of the pick's first fighter that ranked matches and tournaments do not take, or None."""
        return next((self._f[k]["name"] for k in str(key or "").split("+") if self._f.get(k, {}).get("casual")), None)

    def valid_fighter(self, key):
        """Accept an individual pick or a team, including random slots."""
        if not isinstance(key, str):
            return False
        members = key.split("+")
        picks = [m for m in members if m != RANDOM]
        return (len(members) <= self.team and len(picks) == len(set(picks))
                and set(picks).issubset({x["key"] for x in self.selectable(casual=True)}))

    def valid_team(self, key):
        return self.valid_fighter(key) and (key == RANDOM or len(key.split("+")) == self.team)

    def valid_stage(self, key):
        return isinstance(key, str) and (key == RANDOM or key in self._s)

    def stage_pool(self, old_stages=False):
        return [x["key"] for x in self.stages if not x.get("arcade") and (old_stages or not x.get("t5"))]

    def arcade_games(self):
        """The old games of Tekken 5's Arcade History, in the list of stages: casual matches only, when both players
        chose the same one, and never drawn."""
        return [x["key"] for x in self.stages if x.get("arcade")]

    def resolve_team(self, key, rng=None):
        """Fill random slots without replacing a chosen partner or drawing duplicates."""
        if not self.valid_fighter(key):
            raise ValueError("Invalid fighter selection")
        rng = rng or random
        members = key.split("+")
        members += [RANDOM] * (self.team - len(members))
        pool = [x["key"] for x in self.selectable() if x["key"] not in members]
        for i, member in enumerate(members):
            if member == RANDOM:
                members[i] = rng.choice(pool)
                pool.remove(members[i])
        return "+".join(members)

    def resolve(self, p1, p2, stage, seed, old_stages=False):
        """Resolve both sides and the stage once in a reproducible order."""
        rng = random.Random(int(seed) & 0xFFFFFFFF)
        p1, p2 = self.resolve_team(p1, rng), self.resolve_team(p2, rng)
        if not self.valid_stage(stage):
            raise ValueError("Invalid stage")
        if stage == RANDOM:
            stage = rng.choice(self.stage_pool(old_stages))
        return p1, p2, stage

    def team_ids(self, key):
        if not self.valid_team(key) or RANDOM in key.split("+"):
            raise ValueError("Expected a resolved team")
        return tuple(self._f[k]["id"] for k in key.split("+"))

    def costume_choices(self, key):
        choices = self._f[key].get("costumes", 1)
        if isinstance(choices, int):
            return tuple(range(choices + (self._f[key].get("extra_costumes", 0) if self.extras else 0)))
        return tuple(c.get("index", i) if isinstance(c, dict) else c if type(c) is int else i
                     for i, c in enumerate(choices))

    def fight_env(self, p1, p2, stage, rounds=3, seconds=60, costumes=None):
        """PS2G_FIGHT value for concrete lobby keys, with optional costumes in player order."""
        if self.legacy:
            return f"{self._f[p1]['id']},{self._f[p2]['id']},{self._s[stage]['id']},{int(rounds)}"
        if type(rounds) is not int or rounds not in self.rounds:
            raise ValueError("Invalid round count")
        if type(seconds) is not int or seconds not in self.seconds:
            raise ValueError("Invalid time limit")
        sides = ["+".join(map(str, self.team_ids(side))) for side in (p1, p2)]
        line = f"{sides[0]},{sides[1]},{self._s[stage]['id']},{rounds},{seconds}"
        if costumes is not None:
            members = p1.split("+") + p2.split("+")
            if len(costumes) != len(members) or any(type(c) is not int or c not in self.costume_choices(k)
                                                    for k, c in zip(members, costumes)):
                raise ValueError("Invalid costume selection")
            line += "," + ",".join("+".join(map(str, costumes[i:i + self.team]))
                                   for i in range(0, len(costumes), self.team))
        return line


_table = None


def table():
    global _table
    if _table is None:
        _table = Table()
    return _table


# Stage names keyed by the selected profile’s protocol identifiers.
STAGE_NAMES = {s["key"]: s["name"] for s in table().stages if s.get("name")}
