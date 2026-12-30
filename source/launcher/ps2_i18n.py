# SPDX-License-Identifier: MIT
"""One language for the launcher, its dialogs and the lobby page.

    from ps2_i18n import t, N_, init
    t("Choose your {disc} disc image.", disc=P.disc)

The English text is the key. The launcher's own texts are in the *languages.json files of this folder (seven
languages); a text they do not have goes to the lobby client's catalog, and a text nobody has stays English.
"""
import json
from pathlib import Path

from lobbylink import i18n
N_ = i18n.N_

_here = Path(__file__).resolve().parent
_catalog = {}
FILES = ("dialog_languages.json", "languages.json", "control_languages.json", "update_languages.json",
         "ps2_languages.json")


def catalogs():
    for filename in FILES:
        try:
            yield json.loads((_here / filename).read_text(encoding="utf-8-sig"))
        except OSError:
            continue


def init(choice):
    lang = i18n.init(choice)
    _catalog.clear()
    for catalog in catalogs():
        _catalog.update(catalog.get(lang, {}))
    return lang


def t(text, /, **values):
    if text in _catalog:
        result = _catalog[text]
        try:
            return result.format(**values) if values else result
        except (KeyError, IndexError, ValueError):
            return text.format(**values) if values else text      # a damaged translation never breaks a screen
    return i18n.t(text, **values)
