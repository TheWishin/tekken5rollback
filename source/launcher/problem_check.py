# SPDX-License-Identifier: MIT
"""Local, read-only checks for a failed build or play session ("Check my problem")."""
import os
from pathlib import Path
import re

import ps2core as core
from gameprofile import P
from ps2_i18n import N_, t


class Finding:
    """One known problem: `title` and `fix` are English templates (N_) filled with `values`; `found` says what
    was seen and where (a template too); `help` a local help file; `kind` 'problem' or 'hint'."""

    def __init__(self, key, title, fix, found="", values=None, help=None, kind="problem"):
        self.key, self.title, self.fix, self.found = key, title, fix, found
        self.values = dict(values or {})
        self.help = help
        self.kind = kind

    def text(self, translate=None):
        """(title, found, fix) filled in, through the translation function when given."""
        tr = translate or (lambda s, **v: s.format(**v) if v else s)
        return tuple(tr(s, **self.values) if s else "" for s in (self.title, self.found, self.fix))

    def __repr__(self):
        return f"Finding({self.key!r})"


SPACE = re.compile(r"not enough space|No space left|WinError 112|BUILD FAILED (?:no_)?space", re.I)
GRAPHICS = re.compile(r"no usable graphics|VK_ERROR_|D3D1[12]\w* (?:failed|error)|DXGI_ERROR_", re.I)
BLOCKED = re.compile(r"WinError (?:5|225|1260)\b|Errno 13\b|Permission denied|Access is denied|Operation did not complete successfully because "
                     r"the file contains a virus", re.I)


def check(out_dir, facts=None, fw=None):
    """Findings for the folder `out_dir`. facts: {'iso': the saved image path, 'last_run': record,
    'last_build': record, 'parts': core.check_prereqs()} (each optional)."""
    root = Path(out_dir)
    facts = facts or {}
    build = core.tail_lines(root / "logs/build_game.log", 120)
    play = core.tail_lines(root / "logs/launcher/last_run.log", 400)
    results = []
    missing = [t(item["name"]) for item in facts.get("parts") or () if not item.get("ok")]
    if missing:
        results.append(Finding("folder", N_("This folder is incomplete."),
                               N_("Extract the whole release zip again into a new folder, then build there."),
                               N_("Missing: {parts}"), values={"parts": ", ".join(missing)}))
    if facts.get("iso") and not Path(facts["iso"]).is_file():
        results.append(Finding("disc", N_("Your disc image is not where it was."),
                               N_("Open Build and choose your {disc} disc image again."), values={"disc": P.disc}))
    last_build = facts.get("last_build") if isinstance(facts.get("last_build"), dict) else {}
    # Earlier attempts and stale logs must not override a newer result.
    terminal = [i for i, line in enumerate(build) if line.startswith(("BUILD OK", "BUILD FAILED"))]
    if len(terminal) > 1:
        build = build[terminal[-2] + 1:]
    status = next((line for line in reversed(build) if line.startswith(("BUILD OK", "BUILD FAILED"))), "")
    reason = last_build.get("reason") or status.removeprefix("BUILD FAILED").strip()
    failed = last_build.get("ok", not status.startswith("BUILD FAILED")) is False
    if failed and last_build.get("code") != 4 and reason != "cancelled":
        if reason == "wrong_disc" or last_build.get("code") == 2:
            results.append(Finding("wrong_disc", N_("The build refused the disc image."),
                                   N_("Only {disc} is supported. Make a new image of your own disc and choose it."),
                                   values={"disc": P.disc}))
        elif reason == "no_space" or last_build.get("code") == 3 or any(SPACE.search(row) for row in build):
            results.append(Finding("space", N_("The disk is full."), N_("Free up space and try again.")))
        elif reason == "access" or any(BLOCKED.search(row) for row in build):
            results.append(Finding("blocked", N_("Another program blocked the build."),
                                   N_("Allow this folder in your virus scanner, or extract the zip to another "
                                      "folder (not Program Files), then press BUILD GAME again.")))
        else:
            results.append(Finding("build", N_("The build stopped."),
                                   N_("Press BUILD GAME again: it continues where it stopped. If it stops at the "
                                      "same place, send us a report.")))
    last_run = facts.get("last_run") if isinstance(facts.get("last_run"), dict) else {}
    code = (last_run.get("exit") or 0) & 0xFFFFFFFF
    if last_run and (last_run.get("ok") or code in (0, 7)):
        pass
    elif code == 13 or (code != 6 and any(GRAPHICS.search(row) for row in play)):
        results.append(Finding("graphics", N_("The game found no usable graphics."),
                               N_("Update your graphics driver. If that does not help, choose another renderer "
                                  "under Settings > Picture.")))
    elif code == 6:
        results.append(Finding("stuck", N_("The game stopped responding."),
                               N_("Start it again. If it happens at the same place, send us a report.")))
    elif last_run and not last_run.get("ok"):
        results.append(Finding("crash", N_("The game stopped unexpectedly."),
                               N_("Start it again. If it happens again, send us a report with the log.")))
    if core.wine_version():
        results.append(Finding("wine", N_("Running under {tool}"),
                               N_("If something does not work, try another Proton: play-on-linux.sh --list shows what is there, --use NAME takes it."),
                               values={"tool": os.environ.get("PLAY_ON_LINUX_TOOL") or core.wine_version()}, kind="hint"))
    return results
