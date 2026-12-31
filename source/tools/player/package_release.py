# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline single-game install from the portable Tekken 4 tools.

--dev accepts a DLL-host t5run.exe and omits the front end. Use this for
local builder tests only. Public archives also require corresponding source,
licence notices, a launcher, lobby client and a successful private-data scan.
"""
import argparse
import hashlib
import json
import re
import runpy
import struct
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import tempfile
from contextlib import contextmanager
import os
import uuid
import zipfile
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "player"))

import profile_guide  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "linux"))
import play_on_linux  # noqa: E402

T4 = Path("C:/T5DROnline/build/int115/work/next3/in/t4parts.zip")
WORK = Path("D:/tekken-ps2/work")
REFERENCES = Path("D:/tekken-ps2")          # read/t4nr_030_source and work/ext: the notices' original texts
VERSION = "0.1.0-beta.1"
# What the player's folder owns. The launcher's updater refuses a zip that has these names at its top.
PLAYERS_OWN = ("game", "save", "logs", "settings.json", ".ps2-update", "recompdata", "linux-tool.txt")
# DLLs of Windows itself. Every other import of a shipped program must lie beside it.
WINDOWS_DLLS = {"advapi32", "bcrypt", "dinput8", "gdi32", "hid", "imm32", "kernel32", "ole32", "oleaut32",
                "setupapi", "shell32", "user32", "version", "winmm", "ws2_32", "shlwapi", "comdlg32", "dbghelp",
                "d3d11", "d3d12", "dxgi", "d3dcompiler_47", "ntdll", "psapi", "crypt32", "iphlpapi", "userenv",
                "comctl32", "dwmapi", "uxtheme", "powrprof", "cfgmgr32", "wintrust", "secur32", "mswsock",
                "msvcrt", "pdh", "rpcrt4", "netapi32", "winhttp", "wldap32", "normaliz", "propsys", "xinput1_4"}


def sha256(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def imports(path):
    """Names of the DLLs a Windows x64 program loads at start."""
    data = Path(path).read_bytes()
    pe = struct.unpack_from("<I", data, 0x3c)[0]
    count, opt = struct.unpack_from("<H", data, pe + 6)[0], pe + 24
    table = opt + struct.unpack_from("<H", data, pe + 20)[0]
    sections = [struct.unpack_from("<IIII", data, table + 40 * i + 8) for i in range(count)]

    def offset(rva):
        for size, start, raw, where in sections:
            if start <= rva < start + max(size, raw):
                return rva - start + where
        raise ValueError(f"Unreadable program: {path}")

    start = struct.unpack_from("<I", data, opt + 112 + 8)[0]
    names = []
    if start:
        entry = offset(start)
        while (name := struct.unpack_from("<I", data, entry + 12)[0]):
            at = offset(name)
            names.append(data[at:data.index(b"\0", at)].decode("ascii"))
            entry += 20
    return names


@contextmanager
def staging(parent, prefix):
    # Keep the parent's ACL, including in managed Windows build directories.
    folder = parent.resolve() / (prefix + uuid.uuid4().hex)
    folder.mkdir()
    try:
        yield folder
    finally:
        if folder.resolve() == folder and folder.parent == parent.resolve():
            shutil.rmtree(folder)


def copy(src, dest):
    if src.is_symlink() or not src.is_file():
        raise ValueError(f"Missing or unsafe package input: {src}")
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)


def portable_zip(bundle, dest):
    # No launcher, machine state or game-specific file from T4.
    with zipfile.ZipFile(bundle) as archive:
        roots = [i[:-len("python/python.exe")] for i in archive.namelist()
                 if i.endswith("python/python.exe")]
        if len(roots) != 1:
            raise ValueError("Expected one portable Python in the Tekken 4 zip")
        for entry in archive.infolist():
            if entry.is_dir() or not entry.filename.startswith(roots[0]):
                continue
            rel = entry.filename[len(roots[0]):]
            if not (rel.startswith(("python/", "toolchain/llvm/lib/clang/")) or
                    rel in ("toolchain/llvm/bin/clang-cl.exe", "toolchain/llvm/bin/lld-link.exe")):
                continue
            if ".." in PurePosixPath(rel).parts or ":" in rel or "\\" in rel:
                raise ValueError("Unsafe member in portable toolchain")
            target = dest / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            with archive.open(entry) as inp, target.open("xb") as out:
                shutil.copyfileobj(inp, out)
    for rel in ("python/python.exe", "toolchain/llvm/bin/clang-cl.exe",
                "toolchain/llvm/bin/lld-link.exe"):
        if not (dest / rel).is_file():
            raise ValueError(f"Missing portable tool: {rel}")
    if not list((dest / "toolchain/llvm/lib/clang").glob("*/include/immintrin.h")):
        raise ValueError("Missing Clang resource headers")


def own_program(path, version):
    """Refuses a program of ours that tells Windows nothing about itself: virus scanners take such ones for a trojan by guess.
    cmake/program_details.cmake gives every program its name, its version (release/<game>/release.json) and a debug entry."""
    data = path.read_bytes()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[:2] != b"MZ" or data[pe:pe + 4] != b"PE\0\0":
        raise ValueError(f"{path.name}: not a Windows program")
    text = "FileVersion".encode("utf-16-le")
    at = data.find("VS_VERSION_INFO".encode("utf-16-le"))
    at = data.find(text, at) if at >= 0 else -1
    if at < 0:
        raise ValueError(f"{path.name}: no version information, see cmake/program_details.cmake")
    if version.encode("utf-16-le") + b"\0\0" not in data[at:at + len(text) + 2 * len(version) + 16]:
        raise ValueError(f"{path.name}: its version is not {version}, build it again after the change of release.json")
    if not struct.unpack_from("<I", data, pe + 24 + 112 + 6 * 8 + 4)[0]:
        raise ValueError(f"{path.name}: no debug entry, see cmake/program_details.cmake")


def stage_builder(args, dest):
    # The old prebuilt translators support only VU1 and the old reader
    # uses narrow paths. Only legacy development smoke tests may use them.
    if not args.tools and (not args.dev or (ROOT / "games" / args.game / "vu0_recipe.txt").is_file()):
        raise ValueError("Supply --tools with the matching rebuilt translators and wide-path disc reader")
    portable_zip(args.t4, dest)
    for exe in ("eerecomp.exe", "vurecomp.exe", "t5disc.exe"):
        folder = args.tools or WORK / ("b_t5" if exe == "t5disc.exe" else "b_ps2wr")
        src = args.t5disc if exe == "t5disc.exe" and args.t5disc else folder / exe
        copy(src, dest / "bin/tools" / exe)
    allowed = ("ps2play.exe", "t5run.exe") if args.dev else ("ps2play.exe",)
    if args.runtime.name not in allowed:
        raise ValueError(f"Expected a DLL host: {', '.join(allowed)}")
    # A static build of the player has the same basename. Reject it before
    # staging anything for distribution. The build log must also be reviewed.
    runtime = args.runtime.read_bytes()
    if not all(symbol in runtime for symbol in (b"ps2g_game_info\0", b"ps2g_game_register\0")):
        raise ValueError("Build the runtime with -DT5_GAME_DLL=ON before packaging")
    copy(args.runtime, dest / "bin/runtime" / args.runtime.name)
    if not args.dev:
        for program in sorted((dest / "bin").glob("*/*.exe")):
            own_program(program, args.version)
    # Microsoft's C++ runtime DLLs lie beside every program that loads them (app-local): a player's
    # PC needs no Visual Studio and no redistributable. Each folder gets what its programs import,
    # and what those DLLs import in turn.
    offered = {}
    for dep in args.dll:
        if dep.suffix.lower() != ".dll" or dep.name.lower() == "game.dll":
            raise ValueError(f"Invalid runtime dependency: {dep.name}")
        offered[dep.name.lower()] = dep
    for folder in (dest / "bin/runtime", dest / "bin/tools"):
        wanted = [name.lower() for exe in sorted(folder.glob("*.exe")) for name in imports(exe)]
        while wanted:
            name = wanted.pop()
            if name in offered and not (folder / offered[name].name).exists():
                copy(offered[name], folder / offered[name].name)
                wanted.extend(n.lower() for n in imports(offered[name]))
    files = ["engine/gamedll/" + name for name in
             ("game_dll.cpp", "host_api.inc", "ps2g_abi.h")]
    files += ["tools/player/" + name for name in
              ("build_game.py", "disc.py", "translate.py", "compiler.py", "profile_guide.py")]
    if args.game == "t5ps2":
        files += ["data/mode_entries.txt", "data/vu1_recipe.txt"]
    else:
        files += ["games/tag1/entries.txt", "games/tag1/vu1_recipe.txt"]
    files.append(f"games/{args.game}/profile.json")
    if (ROOT / f"games/{args.game}/hooks.txt").is_file():
        files.append(f"games/{args.game}/hooks.txt")
    vu0 = f"games/{args.game}/vu0_recipe.txt"
    if (ROOT / vu0).is_file():
        files.extend([vu0, "tools/vu0_extract.py", "engine/runtime/include/ps2/vu0_ops.hpp"])
    guide = f"games/{args.game}/profile.proftext"
    if (ROOT / guide).is_file():
        profile_guide.parse((ROOT / guide).read_bytes())  # names, hashes and counts only, or no release
        files.append(guide)
    for rel in files:
        copy(ROOT / rel, dest / rel)
    for folder in ("engine/gamedll/include", "engine/runtime/include/ps2"):
        for path in (ROOT / folder).rglob("*"):
            if path.is_file() and path.suffix in ("", ".h", ".hpp", ".inc", ".inl"):
                copy(path, dest / path.relative_to(ROOT))
    # A release zip never holds the player's own folders: the programs make them, and an update
    # that unpacks over the folder cannot touch them.
    for folder in ("game", "save", "logs", "docs", "licenses") if args.dev else ("docs", "licenses"):
        (dest / folder).mkdir(exist_ok=True)


def archive_tree(stage, out, top=""):
    with zipfile.ZipFile(out, "x", compression=zipfile.ZIP_DEFLATED) as z:
        for path in sorted(stage.rglob("*")):
            rel = top + path.relative_to(stage).as_posix()
            entry = zipfile.ZipInfo(rel + "/" if path.is_dir() else rel)
            if path.is_dir():
                z.writestr(entry, b"")
            else:
                entry.compress_type = zipfile.ZIP_DEFLATED
                if rel == top + play_on_linux.NAME:
                    play_on_linux.zip_entry(entry)
                entry.file_size = path.stat().st_size
                with path.open("rb") as inp, z.open(entry, "w") as dst:
                    shutil.copyfileobj(inp, dst)


def checked_stub(game):
    """The start program of a release: the one built file per game that is in the tree, never a new build.

    A new build is a new, unknown file to every virus scanner. The file is built once with
    launcher/stub/build_launcher_stub.py (the recipe scanners accepted for T5DR Online) and pinned in
    launcher/stub/checked.json together with a hash of everything it was built from.
    """
    sys.path.insert(0, str(ROOT / "launcher" / "stub"))
    sys.path.insert(0, str(ROOT / "launcher"))
    import build_launcher_stub as stub
    pin = json.loads((ROOT / "launcher/stub/checked.json").read_text(encoding="utf-8"))[game]
    profile = stub.load(game, ROOT)
    path = ROOT / "launcher" / "stub" / pin["file"]
    if pin["file"] != profile.launcher_exe or not path.is_file():
        raise ValueError(f"The checked start program of {game} is missing")
    if sha256(path) != pin["sha256"]:
        raise ValueError(f"{path.name} is not the checked file (another SHA-256)")
    if stub.source_hash(profile, pin["version"]) != pin["source"]:
        raise ValueError(f"The source, icon, name or recipe of {path.name} changed after the checked file was built. "
                         "Build it again, have it checked and pin it (launcher/stub/checked.json)")
    return path, pin


def start_program(game, dest):
    """Put the file a player double-clicks into the package; returns what release.json says about it.

    That is the checked program, or, when the profile names a .cmd, the readable script of launcher/stub/start_script.py
    with the window's icon as a file beside the launcher.
    """
    sys.path.insert(0, str(ROOT / "launcher" / "stub"))
    sys.path.insert(0, str(ROOT / "launcher"))
    import build_launcher_stub
    import start_script
    linux = dest / play_on_linux.NAME            # the same package on Linux and the Steam Deck
    linux.write_bytes(play_on_linux.text(game))
    known = {"linux_start_sha256": sha256(linux)}
    profile = build_launcher_stub.load(game, ROOT)
    if not start_script.wanted(profile):
        stub, pin = checked_stub(game)
        copy(stub, dest / stub.name)
        return {"stub_sha256": pin["sha256"], "stub_built": pin["built"], **known}
    script = dest / profile.launcher_exe
    script.write_bytes(start_script.text(profile))
    (dest / "launcher").mkdir(exist_ok=True)
    (dest / "launcher/launcher.ico").write_bytes(build_launcher_stub.icon(profile))
    return {"start_sha256": sha256(script), **known}


# Used by the lobby server and its relay nodes only, although it lies beside the client's modules: never in a package.
SERVER_ONLY = {"lobby/ps2lobby/relayctl.py"}


def stage_front_end(args, dest):
    profile = json.loads((dest / f"games/{args.game}/profile.json").read_text(encoding="utf-8"))
    start = start_program(args.game, dest)
    # Only launcher and lobby client code and data. No other lobby subtree, never the server.
    for directory in ("launcher", "lobby/ps2lobby"):
        for src in (ROOT / directory).rglob("*"):
            rel = src.relative_to(ROOT)
            blocked = {"server", "deploy", "admin", "tests", "tools", "stub", "__pycache__"}
            if blocked & {part.lower() for part in rel.parts} or rel.name == "settings.json" \
                    or rel.as_posix() in SERVER_ONLY:
                continue
            if src.is_file() and (src.suffix in {".py", ".pyw", ".txt", ".json"} or src.name == "LICENSE"):
                copy(src, dest / rel)
    for rel in ("launcher/ps2_launcher.pyw", "launcher/ps2_cli.py", "launcher/ps2core.py",
                "lobby/ps2lobby/game.py", "lobby/ps2lobby/direct_driver.py", "lobby/ps2lobby/profile.py",
                f"lobby/ps2lobby/data/{args.game}.json"):
        if not (dest / rel).is_file():
            raise ValueError(f"Missing player interface: {rel}")
    # The one public lobby of this game (notes/SERVERS.md).
    servers = json.loads((ROOT / "release" / args.game / "servers.json").read_text(encoding="utf-8"))
    lobby = profile["lobby"]
    entry, = servers["servers"]
    if (entry["name"], entry["port"], entry["udp_ports"], entry["tls"]) != (
            profile["name"], lobby["tcp"], lobby["udp"], "pin") or not re.fullmatch("[0-9a-f]{64}", entry["fingerprint"]):
        raise ValueError("The lobby entry does not belong to this game")
    copy(ROOT / "release" / args.game / "servers.json", dest / "lobby/servers.json")
    # Pages, manifests and the original licence texts (release/stage.py), then the files at the top.
    if (ROOT / "release" / args.game / "recomplauncher.json").read_bytes().replace(b"\r\n", b"\n") != (
            ROOT / "games" / args.game / "recomplauncher.json").read_bytes().replace(b"\r\n", b"\n"):
        raise ValueError("games/<id>/recomplauncher.json and release/<id>/recomplauncher.json differ")
    collect = runpy.run_path(str(ROOT / "release/stage.py"))["stage"]
    collect(args.game, dest, ROOT, args.references, args.t4)
    release = json.loads((dest / "release.json").read_text(encoding="utf-8"))
    if release != {"game": args.game, "version": args.version, "package": "standalone"}:
        raise ValueError("release/<id>/release.json does not name this version")
    copy(ROOT / "docs" / args.game / "CHANGELOG.md", dest / "CHANGELOG.md")
    copy(dest / "licenses/GPL-3.0.md", dest / "LICENSE")
    with ZipFile(args.t4) as bundle:      # the terms of Microsoft's C++ runtime files beside the programs
        name, = (n for n in bundle.namelist() if n.endswith("/LICENSES/microsoft-build-tools.txt"))
        (dest / "licenses/Microsoft-Visual-C++-Runtime.txt").write_bytes(bundle.read(name))
    asset = profile["release"]["asset"].format(version=args.version)
    (dest / "SOURCE.md").write_text(SOURCE_NOTE.format(name=profile["name"], version=args.version,
                                                      source=asset.replace("-Windows-x64.zip", "-source.zip")),
                                    encoding="utf-8", newline="\n")
    runtime = dest / "bin/runtime"
    release.update(start, runtime_sha256=sha256(runtime / "ps2play.exe"),
                   tools_sha256={exe: sha256(dest / "bin/tools" / exe)
                                 for exe in ("eerecomp.exe", "vurecomp.exe", "t5disc.exe")},
                   source_commit=args.commit)
    (dest / "release.json").write_text(json.dumps(release, indent=2) + "\n", encoding="utf-8", newline="\n")
    check_release(args, dest, profile)


SOURCE_NOTE = """# Source code of {name} {version}

The programs in this folder are free software. `LICENSE` is the GNU General Public License,
version 3, for the game program (`bin/runtime/ps2play.exe`), the translators and the disc reader
(`bin/tools/`) and the build tools (`tools/`, `engine/`). The launcher (`launcher/`) and the lobby
client (`lobby/`) are under the MIT licence. `licenses/` and `release/THIRD_PARTY_NOTICES.md` hold
the notices of every other part.

The complete corresponding source of this version is the file `{source}`.
It is offered at the same place as this download, at no charge, for as long as this version is
offered. It holds everything the programs were built from, the source of the libraries they are
linked with, and the scripts that build and package them. It holds no game: the game code is
made on your PC from your own disc.
"""


def check_release(args, dest, profile):
    """What must be true of every player folder before it is zipped."""
    names = {p.relative_to(dest).as_posix() for p in dest.rglob("*")}
    lower = {n.lower() for n in names}
    for own in PLAYERS_OWN:
        if own in lower or f"launcher/{own}" in lower:
            raise ValueError(f"The release holds a name of the player's own files: {own}")
    for name in names:
        parts = name.lower().split("/")
        if name in SERVER_ONLY or "server" in parts or "deploy" in parts or name.lower().endswith((".iso", ".elf", ".pyc", ".pdb", ".log")):
            raise ValueError(f"Not for a release: {name}")
    manifest = json.loads((dest / "recomplauncher.json").read_text(encoding="utf-8"))
    if next(iter(manifest)) != "$schema" or manifest["$schema"] != "https://recomplauncher.com/schema/recomplauncher.json":
        raise ValueError("recomplauncher.json must start with its $schema line")
    if manifest["name"] != profile["name"]:
        raise ValueError("recomplauncher.json names another game")
    for program in manifest["prepare"]["program"] + manifest["start"]["program"]:
        if not (dest / program).is_file():
            raise ValueError(f"recomplauncher.json starts a missing program: {program}")
    for arg in manifest["prepare"]["args"] + manifest["start"]["args"]:
        if arg.startswith("{install}/") and not (dest / arg[len("{install}/"):]).is_file():
            raise ValueError(f"recomplauncher.json names a missing file: {arg}")
    if not any(arg.startswith("--iso={input:game}") for arg in manifest["prepare"]["args"]):
        raise ValueError("The setup step must take the disc as one argument")
    # Every program finds its DLLs in Windows or beside itself: no Visual Studio, no redistributable to install.
    start = dest / profile["exe"]["launcher"]
    if start.suffix != ".exe" and sorted(dest.glob("*.exe")):
        raise ValueError("A package that starts with a script must not hold a start program as well")
    for exe in sorted(dest.glob("bin/*/*.exe")) + [start] * (start.suffix == ".exe"):
        for dll in imports(exe):
            base = dll.lower().removesuffix(".dll")
            if base in WINDOWS_DLLS or base.startswith(("api-ms-win-", "ext-ms-")):
                continue
            if not (exe.parent / dll).is_file() and not (exe.parent / dll.lower()).is_file():
                raise ValueError(f"{exe.name} needs {dll}, which is neither part of Windows nor beside it")
    for required in ("README.md", "CHANGELOG.md", "LICENSE", "SOURCE.md", "release.json", "recomplauncher.json",
                     "python/python.exe", "python/pythonw.exe", "toolchain/llvm/bin/clang-cl.exe",
                     "toolchain/llvm/bin/lld-link.exe", "bin/runtime/ps2play.exe", "lobby/servers.json",
                     "lobby/ps2lobby/LICENSE", "launcher/NOTICE.txt", "licenses/GPL-3.0.md",
                     "licenses/Launcher-MIT.txt", "licenses/Lobby-MIT.txt", "release/THIRD_PARTY_NOTICES.md",
                     f"docs/{args.game}/QUICKSTART.md", play_on_linux.NAME,
                     f"docs/{args.game}/LINUX.md", "tools/player/build_game.py", profile["exe"]["launcher"]):
        if not (dest / required).is_file():
            raise ValueError(f"Missing from the release: {required}")


# ------------------------------------------------------------------ the source archive
SOURCE_TOP = (".gitignore", "LICENSE", "LICENSE-Apache-2.0.txt", "NOTICE", "README.md", "UPSTREAM.md", "texts", "data", "devtools", "docs", "engine", "games", "host", "linux",
              "launcher", "match", "net", "player", "release", "src", "tests", "tools")
SOURCE_BLOCKED = {"server", "deploy", "admin", "private", "gen", "secrets", "keys", "__pycache__", ".git"}
SOURCE_SUFFIXES = {".bin", ".iso", ".elf", ".zip", ".7z", ".lib", ".obj", ".dll", ".key", ".pem", ".pfx",
                   ".sqlite", ".db", ".log", ".pyc", ".pdb", ".ilk", ".exp"}
THIRD_PARTY = {"irongs": "read/t4nr_030_source/irongs", "SDL3": "work/ext/SDL3", "SPIRV-Cross": "work/ext/SPIRV-Cross",
               "Vulkan-Headers": "work/ext/Vulkan-Headers", "glslang": "work/ext/glslang"}
# Test suites, reference outputs and samples of the libraries: not needed to build the programs.
THIRD_PARTY_SKIP = {"glslang/Test", "glslang/gtests", "SPIRV-Cross/reference", "SPIRV-Cross/shaders",
                    "SPIRV-Cross/shaders-hlsl", "SPIRV-Cross/shaders-msl", "SPIRV-Cross/shaders-reflection",
                    "SPIRV-Cross/shaders-ue4", "SPIRV-Cross/shaders-other", "SPIRV-Cross/shaders-no-opt",
                    "SPIRV-Cross/shaders-hlsl-no-opt", "SPIRV-Cross/shaders-msl-no-opt",
                    "SPIRV-Cross/shaders-ue4-no-opt", "SPIRV-Cross/tests-other", "SDL3/test", "SDL3/examples",
                    "SDL3/Xcode", "SDL3/android-project", "SDL3/docs", "SDL3/AGENTS.md",
                    "SDL3/CLAUDE.md", "Vulkan-Headers/registry",
                    "Vulkan-Headers/tests"}
SOURCE_README = """# Corresponding source of Tekken 5 Rollback and Tekken Tag Rollback {version}

This archive holds the complete corresponding source of the programs in the two player downloads
of version {version} (Windows x64): the game program `ps2play.exe`, the translators `eerecomp.exe`
and `vurecomp.exe`, the disc reader `t5disc.exe`, the build tools, and also the launcher, its start
program and the lobby client.

- Licence: GNU General Public License version 3 or later for the programs (`LICENSE`,
  `tools/player/licenses/PROJECT.txt`); parts under Apache-2.0 (`LICENSE-Apache-2.0.txt`, `NOTICE`); MIT for `launcher/` and `lobby/ps2lobby/`; the upstream
  licences in `UPSTREAM.md`, `release/THIRD_PARTY_NOTICES.md`, `release/legal/` and inside
  `third_party/`.
- Built from commit `{commit}` of the project's tree.
- `third_party/` holds the sources of what the game program is linked with: SDL3, SPIRV-Cross,
  Vulkan-Headers and glslang as they were built, and IronGS Core (the renderer, Apache-2.0) as its
  author published it with Tekken 4 Native Recomp 0.3.0, with our changes from
  `host/patches/irongs/` already in it. The renderer's four static libraries in the program are
  built from exactly these files. Its own CMake project makes them; `T5_IRONGS_PREBUILT` in
  `host/CMakeLists.txt` names the folder with them and with the public headers.
  The libraries' test suites, reference outputs, samples and platform projects for other systems
  are left out; they are not needed to build and are upstream at the commits in
  `third_party/VERSIONS.txt`.
- To build the programs: `docs/BETA_TREE.md` (Visual Studio 2022 Build Tools for the C++ runtime
  and Windows SDK, LLVM/Clang, CMake, Ninja; `devtools/build_player.cmd`). To make the player
  folders and zips: `tools/player/package_release.py` and `tools/player/README.md`. The player's
  own build of the game code: `tools/player/build_game.py`.
- Not in here, on purpose: any game, disc image, BIOS or code translated from a game (it is made on
  the player's PC from the player's own disc), and the lobby server, which is a separate program
  that is not distributed.
"""


def committed(repo):
    """(path, bytes) of every file of a checkout's commit, read from git's own store: exactly the commit, and
    not one file open per file (thousands of small files are slow on a busy disk)."""
    import tarfile
    job = subprocess.Popen(["git", "-C", str(repo), "archive", "--format=tar", "HEAD"], stdout=subprocess.PIPE)
    with tarfile.open(fileobj=job.stdout, mode="r|") as tar:
        for member in tar:
            if member.isfile():
                yield member.name, tar.extractfile(member).read()
    if job.wait():
        raise ValueError(f"git archive failed in {repo}")


def source_files(root):
    """Files of this checkout's commit that belong to the public source: (path in the archive, bytes)."""
    changed = subprocess.run(["git", "-C", str(root), "status", "--porcelain", "--untracked-files=no"],
                             check=True, capture_output=True, text=True).stdout.strip()
    if changed:
        raise ValueError("Commit the changes first: the source archive is the commit\n" + changed[:400])
    for rel, data in committed(root):
        parts = rel.split("/")
        if parts[0] not in SOURCE_TOP + ("lobby",):
            continue
        if rel in SERVER_ONLY or {part.lower() for part in parts} & SOURCE_BLOCKED or Path(rel).suffix.lower() in SOURCE_SUFFIXES:
            continue
        # Of lobby/ only the client, exactly as the player folders have it (MIT).
        if parts[0] == "lobby" and not (parts[1:2] == ["ps2lobby"] and (
                Path(rel).suffix in {".py", ".txt", ".json"} or parts[-1] == "LICENSE")):
            continue
        yield rel, data


def our_changes(name, folder):
    """{path: bytes} of the library files our build changes: host/patches/<name>/*.patch in name order on the files as
    their author published them."""
    changed = {}
    for patch in sorted((ROOT / "host" / "patches" / name).glob("*.patch")):
        text = patch.read_bytes().replace(b"\r\n", b"\n")
        with tempfile.TemporaryDirectory() as temp:
            tree = Path(temp, "tree")
            names = [rel.decode("utf-8") for rel in re.findall(rb"^\+\+\+ b/(.+)$", text, re.M)]
            for rel in names:
                (tree / rel).parent.mkdir(parents=True, exist_ok=True)
                (tree / rel).write_bytes(changed[rel] if rel in changed else (folder / rel).read_bytes())
            Path(temp, "one.patch").write_bytes(text)
            subprocess.run(["git", "-c", "core.autocrlf=false", "apply", "--whitespace=nowarn", "../one.patch"], cwd=tree,
                           env=dict(os.environ, GIT_CEILING_DIRECTORIES=temp), check=True)
            changed.update((rel, (tree / rel).read_bytes()) for rel in names)
    return changed


def third_party_files(references):
    """Library sources: the upstream commit as git holds it; a copy without history file by file."""
    for name, where in THIRD_PARTY.items():
        folder = references / where
        if not folder.is_dir():
            raise ValueError(f"Missing library source: {folder}")
        ours = our_changes(name, folder)

        def wanted(rel):
            parts = rel.split("/")
            return (not {part.lower() for part in parts[:-1]} & {".git", "build", "__pycache__", ".github"}
                    and not any(name + "/" + "/".join(parts[:k]) in THIRD_PARTY_SKIP for k in range(1, len(parts) + 1))
                    and Path(rel).suffix.lower() not in SOURCE_SUFFIXES | {".exe"})
        if (folder / ".git").exists():
            for rel, data in committed(folder):
                if wanted(rel):
                    yield f"third_party/{name}/{rel}", ours.get(rel, data)
            continue
        for base, dirs, files in os.walk(folder):
            dirs.sort()
            for file in sorted(files):
                path = Path(base) / file
                rel = path.relative_to(folder).as_posix()
                if wanted(rel) and not path.is_symlink():
                    yield f"third_party/{name}/{rel}", ours.get(rel) or path.read_bytes()


def source_archive(args):
    """The complete corresponding source as one zip beside the player zips."""
    top = f"Tekken-PS2-Rollback-v{args.version}-source"
    work = args.source_out.with_suffix(".tmp")
    work.unlink(missing_ok=True)
    count = 0
    with zipfile.ZipFile(work, "x", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        z.writestr(f"{top}/SOURCE.md", SOURCE_README.format(version=args.version, commit=args.commit))
        versions = []
        for name, where in THIRD_PARTY.items():
            head = subprocess.run(["git", "-C", str(args.references / where), "rev-parse", "HEAD"],
                                  capture_output=True, text=True)
            inside = (args.references / where / ".git").exists()
            versions.append(f"{name}: " + (f"upstream commit {head.stdout.strip()}, the files as git holds them"
                                           if inside and not head.returncode
                                           else "the copy inside the published Tekken4NativeRecomp v0.3.0 source")
                            + "".join(f"; changed by us: {rel}" for rel in sorted(our_changes(name, args.references / where))))
        z.writestr(f"{top}/third_party/VERSIONS.txt", "\n".join(versions) + "\n")
        seen = set()
        for files in (source_files(ROOT), third_party_files(args.references)):
            for rel, data in files:
                if rel in seen:
                    continue
                seen.add(rel)
                z.writestr(f"{top}/{rel}", data)
                count += 1
    work.replace(args.source_out)
    print("Source archive", args.source_out, args.source_out.stat().st_size, "bytes,", count, "files")


def package(args):
    if args.source_out and not args.stage:
        return source_archive(args)
    if not args.dev and not args.stage_only and not (args.out and args.scanner and args.private):
        raise ValueError("A release needs --out, --scanner and --private")
    if bool(args.scanner) != bool(args.private) or (args.scanner and not args.out):
        raise ValueError("Supply --scanner and --private together with --out")
    if args.stage.exists() or (args.out and args.out.exists()):
        raise ValueError("Choose a new staging folder and archive name")
    args.stage.parent.mkdir(parents=True, exist_ok=True)
    with staging(args.stage.parent, "ps2stage-") as tmp:
        dest = Path(tmp) / "install"
        dest.mkdir()
        stage_builder(args, dest)
        if args.dev:
            (dest / "DEVELOPMENT_ONLY.txt").write_text(
                "Local build test only. Do not distribute.\n", encoding="utf-8")
        else:
            stage_front_end(args, dest)
        if args.out:
            args.out.parent.mkdir(parents=True, exist_ok=True)
            top = "" if args.dev else args.out.name.removesuffix("-Windows-x64.zip").removesuffix(".zip") + "/"
            with staging(args.out.parent, "ps2zip-") as work:
                archive = Path(work) / args.out.name
                archive_tree(dest, archive, top)
                if args.scanner:
                    command = [sys.executable, "-B", Path(__file__).with_name("scan_release.py"),
                               archive, "--game", args.game, "--private", args.private,
                               "--scanner", args.scanner, "--evidence", args.evidence, "--reviewed", args.reviewed]
                    if args.scan_report:
                        command += ["--report", args.scan_report]
                    subprocess.run(command, check=True)
                archive.rename(args.out)
        dest.rename(args.stage)
    print("Developer test install" if args.dev else "Release", args.stage)
    if args.out:
        print("Archive", args.out, args.out.stat().st_size, "bytes", sha256(args.out))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game", choices=("t5ps2", "tag1"), required=True)
    p.add_argument("--runtime", type=Path, required=True, help="DLL-host executable")
    p.add_argument("--dll", type=Path, action="append", default=[], help="Runtime dependency (repeatable)")
    p.add_argument("--t4", type=Path, default=T4, help="Local Tekken 4 Windows release zip")
    p.add_argument("--tools", type=Path, help="Directory containing the three rebuilt translation tools")
    p.add_argument("--t5disc", type=Path, help="Rebuilt t5disc.exe override")
    p.add_argument("--stage", type=Path, help="New install folder")
    p.add_argument("--version", default=VERSION)
    p.add_argument("--commit", default="", help="Commit the programs were built from (release.json, source archive)")
    p.add_argument("--references", type=Path, default=REFERENCES,
                   help="Folder with read/t4nr_030_source and work/ext (original notices, library sources)")
    p.add_argument("--source-out", type=Path, help="Write the corresponding source archive (no --stage)")
    p.add_argument("--evidence", type=Path, default=Path(__file__).with_name("scan_evidence.json"))
    p.add_argument("--reviewed", type=Path, default=Path(__file__).with_name("scan_reviewed.json"))
    p.add_argument("--scan-report", type=Path)
    p.add_argument("--stage-only", action="store_true",
                   help="Only the folder, to look at it. Not a release: nothing is scanned or zipped")
    p.add_argument("--out", type=Path, help="New zip path")
    p.add_argument("--dev", action="store_true", help="Local builder-only test, never for distribution")
    p.add_argument("--scanner", type=Path, help="Compiled scan_runs.exe")
    p.add_argument("--private", type=Path, help="Reference private directory for scan only")
    args = p.parse_args()
    if not args.stage and not args.source_out:
        p.error("--stage or --source-out")
    try:
        package(args)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile, subprocess.CalledProcessError) as error:
        p.exit(1, f"Package failed: {error}\n")


if __name__ == "__main__":
    main()
