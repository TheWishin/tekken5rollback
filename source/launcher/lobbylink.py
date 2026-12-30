# SPDX-License-Identifier: MIT
"""The lobby client this launcher draws with and goes online with.

The launcher's look (theme), its language choice (i18n) and the Online page come from the lobby client package:
`ps2lobby` in <root>\\lobby (notes/INTERFACES.md). PS2L_LOBBY_PATH can point to the client in a development
checkout, or to Tekken 4's `t4lobby` for UI development only.

    from lobbylink import theme, i18n, tk_tab      # the package's modules, imported on first use
    lobbylink.NAME                                  # 'ps2lobby' or 't4lobby'

Before the first import the per-game folder for logins and the drawing cache is set, so two games never share
one and a stand-in never touches another product's folder.
"""
import importlib
import os
import sys

from gameprofile import P, ROOT

PACKAGES = ("ps2lobby", "t4lobby")
# The environment variable each package reads for its folder of logins, lists and the drawing cache.
ONLINE_DIR_ENV = {"ps2lobby": "PS2G_ONLINE_DIR", "t4lobby": "TEKKEN4_ONLINE_DIR"}


class Missing(ImportError):
    pass


def _find():
    folders = [os.path.join(ROOT, "lobby")]
    extra = os.environ.get("PS2L_LOBBY_PATH")
    if extra:
        folders.append(extra)
    for folder in folders:
        for name in PACKAGES if folder == extra else ("ps2lobby",):
            if os.path.isfile(os.path.join(folder, name, "__init__.py")):
                return folder, name
    raise Missing("The lobby client is missing from this folder (lobby\\ps2lobby).")


def online_dir():
    """This game's folder for logins and caches: %APPDATA%\\<name from the profile>, or the install's own data
    folder under RecompLauncher."""
    if os.environ.get("RECOMPLAUNCHER") == "1":
        data = os.environ.get("RECOMPLAUNCHER_DATA")
        return os.path.join(data if data and os.path.isabs(data) else ROOT, "online")
    base = os.environ.get("APPDATA") or os.path.join(os.path.expanduser("~"), ".config")
    return os.path.join(base, P.online_dir)


FOLDER, NAME = _find()
if FOLDER not in sys.path:
    sys.path.insert(0, FOLDER)
# The lobby reads these at import time. A shell inherited from a different
# launcher must never select that game's protocol, port or saved sessions.
os.environ[ONLINE_DIR_ENV[NAME]] = online_dir()
os.environ["PS2L_GAME"] = P.lobby_tag
if NAME == "ps2lobby":
    os.environ["PS2G_LOBBY_GAME"] = P.lobby_tag
    # A legacy lobby test override replaces the roster and enables unsupported game features.
    os.environ.pop("T5_FIGHTERS_FILE", None)
    # The shared Tk widgets still read this name for settings and artwork.
    os.environ["T5_ONLINE_DIR"] = online_dir()
package = importlib.import_module(NAME)
STAND_IN = NAME != "ps2lobby"


def __getattr__(name):
    if name.startswith("_"):
        raise AttributeError(name)
    try:
        return getattr(package, name)               # BuildInfo, LobbyClient, ...
    except AttributeError:
        pass
    try:
        return importlib.import_module(NAME + "." + name)
    except ImportError as error:
        raise AttributeError("%s has no part %r (%s)" % (NAME, name, error)) from None
