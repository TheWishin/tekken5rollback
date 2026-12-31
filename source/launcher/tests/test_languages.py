# SPDX-License-Identifier: MIT
"""Check the launcher texts and their fallback to the lobby's translations."""
import ast
import json
import os
from pathlib import Path
import string
import subprocess
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from scratch import TemporaryDirectory


HERE = Path(__file__).resolve()
LAUNCHER = HERE.parents[1]
LANGUAGES = {"en", "de", "es", "fr", "ja", "ko", "pt-BR"}


def source_texts():
    keys = set()
    for path in LAUNCHER.iterdir():
        if path.suffix not in (".py", ".pyw"):
            continue
        tree = ast.parse(path.read_text(encoding="utf-8-sig"), filename=str(path))
        for node in ast.walk(tree):
            if isinstance(node, ast.Call) and node.args:
                name = getattr(node.func, "id", None) or getattr(node.func, "attr", None)
                arg = node.args[0]
                if name in ("t", "N_") and isinstance(arg, ast.Constant) and isinstance(arg.value, str):
                    keys.add(arg.value)
            # These two lists are also used by the command line, without a lobby import.
            if path.name == "ps2core.py" and isinstance(node, ast.Assign):
                if getattr(node.targets[0], "id", None) in ("PARTS", "RENDERERS"):
                    keys.update(row[1] for row in ast.literal_eval(node.value))
    return keys


def fields(text):
    return sorted(key for _, key, _, _ in string.Formatter().parse(text) if key is not None)


class LanguageTests(unittest.TestCase):
    def test_privacy_pages_name_the_send_button(self):
        catalog = json.loads((LAUNCHER / "dialog_languages.json").read_text(encoding="utf-8-sig"))
        for game in ("t5ps2", "tag1"):
            for lang in LANGUAGES:
                page = LAUNCHER.parent / "docs" / game / ("" if lang == "en" else lang) / "PRIVACY.md"
                self.assertIn("**%s**" % catalog[lang]["Send to the developer"], page.read_text(encoding="utf-8"), page)

    def test_tag_known_issues_name_the_graphics_card(self):
        docs = LAUNCHER.parent / "docs/tag1"
        for lang in LANGUAGES:
            text = (docs / ("" if lang == "en" else lang) / "KNOWN_ISSUES.md").read_text(encoding="utf-8")
            for word in ("Direct3D 11", "Vulkan", "Direct3D 12", "NVIDIA", "60", "47"):
                self.assertIn(word, text, lang)

    def test_ps2_catalog(self):
        data = json.loads((LAUNCHER / "ps2_languages.json").read_text(encoding="utf-8-sig"))
        self.assertEqual(set(data), LANGUAGES)
        for lang, messages in data.items():
            self.assertEqual(messages.keys(), data["en"].keys(), lang)
            for key, text in messages.items():
                with self.subTest(lang=lang, key=key):
                    self.assertTrue(text.strip())
                    self.assertEqual(fields(text), fields(key))
                    if lang == "en":
                        self.assertEqual(text, key)

    def test_launcher_and_lobby(self):
        # The lobby caches its language and chooses a profile at import time.
        with TemporaryDirectory() as work:
            env = {k: v for k, v in os.environ.items()
                   if not k.startswith(("PS2G_", "T5_", "TEKKEN4_", "RECOMPLAUNCHER", "PS2L_"))}
            for key in ("HOME", "USERPROFILE", "APPDATA", "LOCALAPPDATA", "TEMP", "TMP", "TMPDIR"):
                env[key] = work
            if os.environ.get("PS2L_LOBBY_PATH"):
                env["PS2L_LOBBY_PATH"] = os.path.abspath(os.environ["PS2L_LOBBY_PATH"])
            env["PS2L_GAME"] = "t5ps2"
            subprocess.run([sys.executable, "-B", str(HERE), "--check"], env=env, check=True, timeout=45)


def check_coverage():
    sys.path.insert(0, str(LAUNCHER))
    import ps2_i18n as local
    keys = source_texts()
    test = unittest.TestCase()
    test.assertEqual(set(local.i18n.LANGUAGES), LANGUAGES)
    for lang in sorted(LANGUAGES - {"en"}):
        test.assertEqual(local.init(lang), lang)
        messages = dict(local.i18n.catalog(lang))
        for catalog in local.catalogs():
            messages.update(catalog[lang])
        test.assertFalse(keys - messages.keys(), lang)
        for key in keys:
            test.assertEqual(fields(local.t(key)), fields(key), (lang, key))


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        check_coverage()
    else:
        unittest.main()
