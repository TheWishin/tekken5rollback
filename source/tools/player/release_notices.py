# SPDX-License-Identifier: GPL-3.0-or-later
"""Stage explicitly selected license texts from the build inputs."""

from pathlib import Path
from zipfile import ZipFile


def stage(root, dest, *, llvm=None, python=None, t4=None, references=None):
    """Report missing notices so production packaging can fail closed."""
    root, dest = Path(root), Path(dest)
    out = dest / "licenses"
    out.mkdir(parents=True, exist_ok=True)
    missing = []

    def copy(name, *choices):
        for path in choices:
            if path is not None and Path(path).is_file():
                data = Path(path).read_bytes()
                if data.strip():
                    (out / name).write_bytes(data)
                    return
        missing.append(name)

    copy("Apache-2.0.txt", root / "LICENSE")
    copy("Tekken5NativeRecomp-NOTICE.txt", root / "NOTICE")
    copy("ps2-web-recomp-MIT.txt", root / "engine/LICENSE")
    copy("Play-BSD-2-Clause.txt", root / "engine/runtime/src/ipu/NOTICE")
    copy("PROJECT.txt", root / "tools/player/licenses/PROJECT.txt")
    references = Path(references) if references else next(
        (p for p in root.resolve().parents if (p / "read/t4nr_030_source").is_dir()),
        root.parent,
    )
    archive = references / "read/t4nr_030_source"
    ext = references / "work/ext"
    copy("IronGS-Apache-2.0.txt", archive / "irongs/LICENSE")
    copy("IronGS-NOTICE.txt", archive / "irongs/NOTICE")
    copy("Engine-THIRD-PARTY.txt", archive / "licenses/Engine-THIRD-PARTY.txt")
    copy("SDL3-Zlib.txt", ext / "SDL3/LICENSE.txt")
    copy("DirectXShaderCompiler.txt", archive / "licenses/DirectXShaderCompiler.txt")
    copy("SPIRV-Cross.txt", ext / "SPIRV-Cross/LICENSE")
    copy("Vulkan-Headers.txt", ext / "Vulkan-Headers/LICENSE.md")

    # Use the notices that accompany the exact Python / LLVM distribution.
    t4 = Path(t4) if t4 else None
    bundled = {
        "GPL-3.0.md": "LICENSE",
        "LLVM.txt": "LICENSES/llvm.txt",
        "Python.txt": "python/LICENSE.txt",
        "Tk.txt": "python/tcl/tk8.6/license.terms",
        "Launcher-MIT.txt": "LICENSES/t4-launcher.txt",
        "Lobby-MIT.txt": "online/t4lobby/LICENSE",
    }
    if t4 and t4.is_file():
        with ZipFile(t4) as bundle:
            roots = {p[:-len("LICENSES/llvm.txt")] for p in bundle.namelist()
                     if p == "LICENSES/llvm.txt" or p.endswith("/LICENSES/llvm.txt")}
            if len(roots) != 1:
                raise ValueError("Expected one toolchain license directory in the T4 archive")
            prefix = roots.pop()
            for name, relative in bundled.items():
                try:
                    data = bundle.read(prefix + relative)
                except KeyError:
                    data = b""
                if data.strip():
                    (out / name).write_bytes(data)
                else:
                    missing.append(name)
    else:
        for name, relative in bundled.items():
            copy(name, t4 / relative if t4 else None)
    return missing
