# SPDX-License-Identifier: MIT
"""Build one x64 Windows launcher with MSVC and the Windows SDK.

python -I launcher/stub/build_launcher_stub.py --game tag1 --version 0.1.0 --output-dir build
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import uuid
from xml.sax.saxutils import escape

STUB = Path(__file__).resolve().parent
sys.path.insert(0, str(STUB.parent))
from gameprofile import ROOT, load


def _mark(game, x, y):
    """Original slanted 5 or twin T shapes. Return a palette index."""
    x += (y - 0.5) * 0.17
    if game == "tag1":
        for start, colour in ((0.115, 1), (0.52, 2)):
            u = x - start
            if (0 <= u < 0.36 and 0.21 <= y < 0.35 or
                    0.105 <= u < 0.255 and 0.35 <= y < 0.79):
                return colour
    else:
        if 0.24 <= x < 0.77 and 0.16 <= y < 0.30:
            return 2
        if 0.24 <= x < 0.39 and 0.30 <= y < 0.55:
            return 1
        r2 = (x - 0.55)**2 + (y - 0.625)**2
        if (x >= 0.55 and 0.075**2 <= r2 < 0.215**2 or
                0.39 <= x < 0.55 and 0.41 <= y < 0.55 or
                0.23 <= x < 0.55 and 0.70 <= y < 0.84):
            return 1
    return 0


def icon(profile):
    """Draw the profile's multi-resolution Windows icon without external assets."""
    colours = profile.colours
    palette = [bytes.fromhex(colours[key][1:])[::-1] + b"\xff"
               for key in ("icon_bg", "icon_fg", "icon_bar")]
    sizes = (16, 24, 32, 48, 64, 128, 256)
    directory = bytearray(struct.pack("<HHH", 0, 1, len(sizes)))
    data = bytearray()
    for n in sizes:
        offset = 6 + 16 * len(sizes) + len(data)
        image = bytearray(struct.pack("<IiiHH6I", 40, n, 2*n, 1, 32, 0, 4*n*n, 0, 0, 0, 0))
        stride = ((n + 31) // 32) * 4
        mask = bytearray(stride * n)
        for row in range(n):
            y = 1 - (row + 0.5) / n
            for col in range(n):
                x = (col + 0.5) / n
                dx = max(abs(x - 0.5) - 0.31, 0)
                dy = max(abs(y - 0.5) - 0.31, 0)
                if dx*dx + dy*dy > 0.17**2:
                    image.extend(bytes(4))
                    mask[row * stride + col // 8] |= 0x80 >> (col % 8)
                else:
                    image.extend(palette[_mark(profile.id, x, y)])
        image.extend(mask)
        directory.extend(struct.pack("<4BHHII", n % 256, n % 256, 0, 0, 1, 32, len(image), offset))
        data.extend(image)
    return directory + data


def _setup():
    if shutil.which("cl.exe") and shutil.which("rc.exe") and os.getenv("VSCMD_ARG_TGT_ARCH") == "x64":
        return ""
    installer = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio" / "Installer"
    install = subprocess.check_output([installer / "vswhere.exe", "-latest", "-products", "*", "-requires",
                                       "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
                                       "-property", "installationPath", "-utf8"]).decode("utf8").strip()
    if not install:
        raise RuntimeError("MSVC x64 build tools not found")
    vcvars = Path(install) / "VC" / "Auxiliary" / "Build" / "vcvars64.bat"
    return f'call "{vcvars}" >nul && '


def build(profile, version, output):
    version = version.removeprefix("v")
    parts = re.fullmatch(r"([0-9]+)\.([0-9]+)\.([0-9]+)(?:-[a-zA-Z0-9.-]+)?", version)
    if not parts or any(int(v) > 65535 for v in parts.groups()):
        raise ValueError("Expected a version such as 0.1.7")
    numeric = ",".join(str(int(v)) for v in parts.groups()) + ",0"
    if (not profile.ok or profile.id not in ("t5ps2", "tag1") or
            not re.fullmatch(r"[\w .()-]+", profile.name) or
            not re.fullmatch(r"[\w .()-]+\.exe", profile.launcher_exe)):
        raise ValueError(f"Invalid launcher profile: {profile.path}")
    output = Path(output).resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    # Inherit the build folder's permissions so the SDK and compiler can
    # access the temporary files under a restricted Windows account.
    work = output.parent / ("stub-" + uuid.uuid4().hex)
    work.mkdir()
    try:
        shutil.copyfile(STUB / "ps2_stub.c", work / "ps2_stub.c")
        (work / "profile.h").write_text(
            f'#define GAME_NAME L"{profile.name}"\n#define GAME_ID L"{profile.id}"\n', encoding="utf-8")
        manifest = (STUB / "ps2_stub.manifest").read_text(encoding="utf-8")
        (work / "ps2_stub.manifest").write_text(
            manifest.replace("@GAME_NAME@", escape(profile.name)).replace("@GAME_ID@", profile.id),
            encoding="utf-8")
        (work / "launcher.ico").write_bytes(icon(profile))
        (work / "launcher.rc").write_text(f'''#include <windows.h>
1 ICON "launcher.ico"
1 RT_MANIFEST "ps2_stub.manifest"
1 VERSIONINFO
 FILEVERSION {numeric}
 PRODUCTVERSION {numeric}
 FILEFLAGSMASK 0x3fL
 FILEFLAGS 0x0L
 FILEOS VOS_NT_WINDOWS32
 FILETYPE VFT_APP
 FILESUBTYPE 0x0L
BEGIN
 BLOCK "StringFileInfo"
 BEGIN
  BLOCK "040904b0"
  BEGIN
   VALUE "CompanyName", "{profile.name}"
   VALUE "FileDescription", "{profile.name} launcher"
   VALUE "FileVersion", "{version}"
   VALUE "InternalName", "{profile.name}"
   VALUE "LegalCopyright", "MIT License - {profile.name} contributors"
   VALUE "OriginalFilename", "{profile.launcher_exe}"
   VALUE "ProductName", "{profile.name}"
   VALUE "ProductVersion", "{version}"
  END
 END
 BLOCK "VarFileInfo"
 BEGIN
  VALUE "Translation", 0x409, 1200
 END
END
''', encoding="utf-16")
        # The options and properties of T5DR Online's starter, which no scanner of VirusTotal flags (30 December 2026,
        # 0 of 70): full version information, plain bitmaps in the icon, a PE checksum (/RELEASE).
        subprocess.run(_setup() + "rc.exe /nologo launcher.rc && "
                       "cl.exe /nologo /c /utf-8 /O2 /MT /GS /guard:cf /W4 ps2_stub.c && "
                       "link.exe /nologo /OUT:ps2_stub.exe /MACHINE:X64 /SUBSYSTEM:WINDOWS /MANIFEST:NO /INCREMENTAL:NO "
                       "/DYNAMICBASE /NXCOMPAT /GUARD:CF /RELEASE ps2_stub.obj launcher.res kernel32.lib user32.lib",
                       shell=True, cwd=work, check=True, env=dict(os.environ, TEMP=str(work), TMP=str(work)))
        shutil.copyfile(work / "ps2_stub.exe", output)
    finally:
        shutil.rmtree(work)
    return output


def source_hash(profile, version):
    """What one starter is made from: source, manifest, this recipe, icon, name, id and version."""
    import hashlib
    h = hashlib.sha256()
    for name in ("ps2_stub.c", "ps2_stub.manifest", "build_launcher_stub.py"):
        h.update((STUB / name).read_bytes().replace(b"\r\n", b"\n"))
    h.update(icon(profile))
    h.update("\0".join((profile.id, profile.name, profile.launcher_exe, version.removeprefix("v"))).encode("utf-8"))
    return h.hexdigest()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", choices=("t5ps2", "tag1"), required=True)
    parser.add_argument("--root", type=Path, default=Path(ROOT), help="folder containing games/")
    parser.add_argument("--version", required=True)
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--output", type=Path)
    target.add_argument("--output-dir", type=Path)
    args = parser.parse_args()
    game = load(args.game, args.root)
    if game.id != args.game:
        parser.error(f"Wrong profile id in {game.path}")
    print(build(game, args.version, args.output or args.output_dir / game.launcher_exe))
