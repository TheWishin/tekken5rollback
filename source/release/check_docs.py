# SPDX-License-Identifier: GPL-3.0-or-later
"""Static checks against a merged checkout or the parallel worktrees. No launcher imports."""
import argparse
import ast
import json
from pathlib import Path
import re

import stage


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def assignment(path, name):
    for statement in ast.parse(path.read_text(encoding="utf-8-sig")).body:
        if isinstance(statement, ast.Assign) and getattr(statement.targets[0], "id", "") == name:
            return ast.literal_eval(statement.value)
    raise ValueError(f"No {name} in {path.name}")


def catalogues(ui, lobby):
    mapping = assignment(lobby / "i18n.py", "CATALOGS")
    require(set(mapping) == set(stage.LANGUAGES) - {"en"}, "Language list changed")
    result = {"en": {}}
    for lang, module in mapping.items():
        result[lang] = assignment(lobby / (module + ".py"), "MESSAGES")
    for name in assignment(ui / "ps2_i18n.py", "FILES"):
        by_lang = json.loads((ui / name).read_bytes())
        for lang, translations in by_lang.items():
            result[lang].update(translations)
    return result


def source_text(folder, recursive=False):
    files = folder.rglob("*") if recursive else folder.glob("*")
    return "\n".join(p.read_text(encoding="utf-8-sig") for p in files
                     if p.suffix in (".py", ".pyw", ".cpp", ".hpp", ".c", ".h")
                     and "tests" not in p.parts and not p.name.startswith(("test_", "i18n_")))


def check(args):
    def tree(name):
        return args.worktrees / name if args.worktrees else args.source

    builder = tree("playerbuild")
    ui = tree("launcher") / "launcher"
    lobby = tree("lobby") / "lobby/ps2lobby"
    player = tree("player") / "player"
    net = tree("lockstep") / "net"
    catalogs = catalogues(ui, lobby)
    dialogues = (player / "messages.hpp").read_text(encoding="utf-8").split("text[][ko + 1] = {")[1]
    languages = ("en", "de", "es", "fr", "pt-BR", "ja", "ko")
    prompts = re.findall(r'(?m)^\s*"([^"\n]+)"', dialogues)
    require(len(prompts) == 7 * len(languages), "Review changed runtime dialogs")
    ui_text = source_text(ui, True) + source_text(lobby)
    code = (ui_text + source_text(player, True) + source_text(net)
            + source_text(builder / "tools/player") + source_text(lobby / "server"))
    require("lockstep::vblank()" in (player / "match.cpp").read_text(encoding="utf-8"),
            "Review the active online path")
    labels = ("Build", "Browse…", "BUILD GAME", "Play offline", "PLAY OFFLINE", "Set up controllers…",
              "Play online", "Settings", "Folders", "Guest", "Play as guest", "Players online",
              "Challenge", "Accept", "Quick match", "Log in", "Create account")
    for label in labels:
        require(label in ui_text, f"Missing launcher label {label}")
    links = checks = 0
    file_names = set()
    for game in stage.GAMES:
        files = stage.pages(game)
        stage.validate(files)
        read = lambda path: files[Path(path)].decode("utf-8")
        links += sum(len(stage.LINK.findall(data.decode())) for path, data in files.items()
                     if path.suffix == ".md")
        manifest = json.loads(read("recomplauncher.json"))
        release = json.loads(read("release.json"))
        if args.schema:
            from jsonschema import Draft7Validator
            Draft7Validator(json.loads(args.schema.read_bytes())).validate(manifest)
        profile = json.loads((builder / "games" / game / "profile.json").read_bytes())
        server = json.loads((lobby / "data" / (game + ".json")).read_bytes())
        disc, ports = profile["disc"], profile["lobby"]
        require(profile["id"] == server["id"] == release["game"] == manifest["start"]["env"]["PS2L_GAME"] == game,
                "Wrong game ID")
        require(profile["save"]["file"] == profile["save_file"] == game + ".ps2", "Save name changed")
        name = profile["name"]
        require(name == manifest["name"] == server["name"], name)
        require(ports["tcp"] == server["port"] and ports["udp"] == server["udp_ports"], "Port mismatch")
        item = manifest["inputs"][0]
        require(item["check"] == {"iso9660": disc["boot"], "ids": [disc["serial"]]}
                and item["formats"][0]["extensions"] == disc["extensions"], "Disc requirements changed")
        require(server["disc"] == disc["serial"] and server["boot_file"] == disc["boot"], "Lobby disc")
        version = release["version"]
        asset = profile["release"]["asset"].format(version=version)
        exe = profile["exe"]["launcher"]
        for lang, catalog in catalogs.items():
            folder = Path("docs", game) if lang == "en" else Path("docs", game, lang)
            quick = read(folder / "QUICKSTART.md")
            online = read(folder / "ONLINE.md")
            faq = read(folder / "FAQ.md")
            help_text = read(folder / "TROUBLESHOOTING.md")
            for prompt in prompts[languages.index(lang)::len(languages)]:
                require(prompt in help_text, f"{folder} missing dialog {prompt}")
            all_text = "\n".join(read(folder / (topic + ".md")) for topic in stage.PAGES)
            for value in (name, exe, asset, disc["serial"], disc["version"], version):
                require(value in quick, f"{folder} lacks {value}")
            require(version in read(folder / "CHANGELOG.md"), f"{folder} changelog")
            require(disc["sha256"][0] in faq, f"{folder} hash")
            require(str(disc["size"]) in re.sub(r"[.,\s]", "", all_text), f"{folder} byte count")
            found = set(re.findall(r"(?<!\d)78[01]\d(?!\d)", all_text))
            require(found == set(map(str, ports["udp"])) and all(str(x) in online for x in ports["udp"]),
                    f"{folder} ports {found}")
            for label in labels:
                translation = catalog.get(label, label)
                require(translation in all_text, f"{folder} missing {translation}")
                checks += 1
            require(set(re.findall(r"SLUS-\d+", all_text)) == {disc["serial"]}, f"{folder} serial")
            require(set(re.findall(r"Tekken(?:5|Tag)-Rollback-v[^\s`]+\.zip", all_text)) == {asset},
                    f"{folder} ZIP name")
            # The change log also names older versions and their start file.
            guides = "\n".join(read(folder / (topic + ".md")) for topic in stage.PAGES if topic != "CHANGELOG")
            require(set(re.findall(r"(?:Start )?Tekken (?:5|Tag) Rollback\.(?:exe|cmd)\b", guides)) == {exe},
                    f"{folder} start file name")
            require(set(re.findall(r"\d+\.\d+\.\d+-beta\.?\d+", guides)) == {version}, f"{folder} version")
            newest = re.search(r"(?m)^## (\S+)$", read(folder / "CHANGELOG.md"))
            require(newest and newest[1] == version, f"{folder} changelog starts with another version")
        posts = (stage.ROOT / "texts" / game / "ANNOUNCEMENTS.md").read_text(encoding="utf-8")
        notes = (stage.HERE / game / "RELEASE_NOTES.md").read_text(encoding="utf-8")
        tweet = posts.split("## Tweet\n")[1].strip()
        require(len(tweet) <= 280, "Tweet too long")
        for text in [posts, tweet, notes]:
            for value in (name, disc["serial"], "v" + disc["version"], version, "TheWishin"):
                require(value in text, f"{game} release copy missing {value}")
        for path, data in files.items():
            if path.parts[0] == "docs":
                file_names.update(re.findall(r"(?<![\w.-])[\w.-]+\.(?:json|log|exe|dll|ini|txt|pyw?|ps2)\b",
                                             data.decode(), re.ASCII))
        print(f"{game}: {len(files)} staged page and metadata files, {len(tweet)} tweet characters")
    for file in sorted(file_names):
        if file in ("t5ps2.ps2", "tag1.ps2"):
            require('game + ".ps2"' in code, "Check memory card path")
        else:
            require(file in code or file in {p.name for p in ui.glob("*.py*")}
                    or file == "Rollback.exe", f"Review filename {file}")
    messages = (stage.ROOT / "docs/shared/GAME_ERRORS.md").read_text(encoding="utf-8")
    for marker in re.findall(r'fail_start\("([^"]+)"\)', (net / "lockstep.cpp").read_text(encoding="utf-8")):
        require(marker in messages, "Missing lockstep error " + marker)
    print(f"{links} staged links, {checks} core menu references, {len(file_names)} file names, "
          f"{len(prompts) * len(stage.GAMES)} translated dialogs")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--worktrees", type=Path, help="Parent of playerbuild, launcher, lobby, player and lockstep")
    group.add_argument("--source", type=Path, default=stage.ROOT)
    parser.add_argument("--schema", type=Path, help="Local RecompLauncher draft-07 schema (requires jsonschema)")
    check(parser.parse_args())
