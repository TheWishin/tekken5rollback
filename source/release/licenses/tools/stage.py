# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the portable tools and collect original notices without running them."""

import argparse
from hashlib import sha256
from html import unescape
from pathlib import Path
from zipfile import BadZipFile, ZipFile


TREES = {
    "python/": (1769, "961a95f46b02f7ac846cda2582ba70acaeb295c96df3080215ce949f1128a9cf"),
    "toolchain/llvm/": (324, "3341567829070340215115bea9c963ac2278c7db0ec6983e96f2751fada943fe"),
}
TEXTS = {
    "LLVM.txt": ("LICENSES/llvm.txt", "8d85c1057d742e597985c7d4e6320b015a9139385cff4cbae06ffc0ebe89afee"),
    "Python.txt": ("python/LICENSE.txt", "e502c6b880ff58d614901495a9009c136539cd0b1e2a2abb8fc00b934c203419"),
    "Tk.txt": ("python/tcl/tk8.6/license.terms", "0d1e4405f6273f091732764ed89b57066be63ce64869be6c71ea337dc4f2f9b5"),
    "Launcher-MIT.txt": ("LICENSES/t4-launcher.txt", "b9618df7c05e77aba2b6eb1d2078078be78a248f5568489fcdfaaed894da3757"),
    "Lobby-MIT.txt": ("online/t4lobby/LICENSE", "6ba2681ce47a952999f2989adc08a3eba19517e31e286771584cf10d47a0f1c4"),
    "Python-zlib.txt": ("LICENSES/zlib.txt", "3ca0e13efbe2268e573dac84f0e847e82b07636463ead586c40149f01a5fc896"),
}
TIX = b"Copyright (c) 1993-1999 Ioi Kim Lam."       # where the terms of Tix start in python/LICENSE.txt
# The notice of the libmpdec inside python/DLLs/_decimal.pyd: from the licence page of the Python 3.12.10 documentation.
MPDEC = ("libmpdec-BSD-2-Clause.txt", "669512af7219f58be03a398766d7c9da11a3b3df9d3f05cb74c5ceca25c8da3b")
# Optional local reference copies. Confirm version applicability before inclusion.
EXTRA = {
    "Expat.txt": ("expat/COPYING", "31b15de82aa19a845156169a17a5488bf597e561b2c318d159ed583139b25e87"),
    "LLVM-zlib.txt": ("zlib/LICENSE", "e32ff4e00d9d94930537635291da39e7e612703334bf6fde8c7f1686fe8a45a2"),
    "Zstandard.txt": ("zstd/LICENSE", "7055266497633c9025b777c78eb7235af13922117480ed5c674677adc381c9d8"),
    "liblzma-0BSD.txt": ("xz/COPYING.0BSD", "0b01625d853911cd0e2e088dcfb743261034a091bb379246cb25a14cc4c74bf1"),
    "tzdata.txt": ("tzdata/LICENSE", "0613408568889f5739e5ae252b722a2659c02002839ad970a63dc5e9174b27cf"),
}


def verify_tree(prefix, paths, read):
    digest = sha256()
    names = sorted(p for p in paths if p.startswith(prefix) and not p.endswith("/"))
    for name in names:
        digest.update(name.encode("utf-8") + b"\0" + sha256(read(name)).digest())
    if (len(names), digest.hexdigest()) != TREES[prefix]:
        raise ValueError(f"Review changed tools and notices under {prefix}")


def collect(t4, extra=None, chromium=None):
    result = {}
    with ZipFile(t4) as archive:
        anchor = "python/python.exe"
        roots = [n[:-len(anchor)] for n in archive.namelist() if n == anchor or n.endswith("/" + anchor)]
        if len(roots) != 1:
            raise ValueError("Expected one portable Python folder")
        root = roots[0]
        paths = [n[len(root):] for n in archive.namelist() if n.startswith(root)]
        for prefix in TREES:
            verify_tree(prefix, paths, lambda name: archive.read(root + name))
        for name, (relative, digest) in TEXTS.items():
            if paths.count(relative) != 1:
                raise ValueError(f"Expected one copy of {relative}")
            data = archive.read(root + relative)
            if sha256(data).hexdigest() != digest:
                raise ValueError(f"Review changed notice {name}")
            if name == "Python-zlib.txt":
                # Preserve the full upstream zlib.h notice, omit the other bundle's preface.
                data = data[data.index(b"zlib.h -- interface"):]
            result[name] = data
            if name == "Python.txt":
                if data.count(TIX) != 1:
                    raise ValueError("Expected the terms of Tix in Python.txt")
                result["Tix.txt"] = data[data.index(TIX):]
    data = (Path(__file__).resolve().parent / MPDEC[0]).read_bytes().replace(b"\r\n", b"\n")
    if sha256(data).hexdigest() != MPDEC[1]:
        raise ValueError(f"Review changed notice {MPDEC[0]}")
    result[MPDEC[0]] = data
    if extra:
        for name, (relative, digest) in EXTRA.items():
            data = (Path(extra) / relative).read_bytes()
            if sha256(data).hexdigest() != digest:
                raise ValueError(f"Review changed supplemental notice {name}")
            result[name] = data
    if chromium:
        section = Path(chromium).read_text(encoding="utf-8").partition('<span class="title">libxml</span>')[2]
        data = unescape(section.partition("<pre>")[2].partition("</pre>")[0]).encode()
        if sha256(data).hexdigest() != "5d4873884a890122a4b9b20ad56ac6f7da1d796a5bfcf04a427970ac96217626":
            raise ValueError("Review changed libxml notice")
        result["libxml2.txt"] = data
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--t4", type=Path, required=True)
    parser.add_argument("--extra", type=Path, help="Optional reviewed supplemental licence directory")
    parser.add_argument("--chromium", type=Path, help="Optional local Chromium credits HTML for libxml2")
    parser.add_argument("--source", help="Accepted for the common staging interface")
    parser.add_argument("--references", help="Accepted for the common staging interface")
    parser.add_argument("--dest", type=Path, help="Package root")
    parser.add_argument("--check-only", action="store_true")
    parser.add_argument("--verify-tools", action="store_true", help="Also compare installed tool trees")
    args = parser.parse_args()
    if args.dest is None and (not args.check_only or args.verify_tools):
        parser.error("Supply --dest for staging or for verifying installed files")
    try:
        files = collect(args.t4, args.extra, args.chromium)
        if args.verify_tools:
            for prefix in TREES:
                paths = (p.relative_to(args.dest).as_posix()
                         for p in (args.dest / prefix).rglob("*") if p.is_file())
                verify_tree(prefix, paths, lambda name: (args.dest / name).read_bytes())
        if args.dest:
            out = args.dest / "licenses"
            for name, data in files.items():
                target = out / name
                if (args.check_only or target.exists()) and target.read_bytes() != data:
                    raise ValueError(f"Conflicting copy of {name}")
            if not args.check_only:
                out.mkdir(parents=True, exist_ok=True)
                for name, data in files.items():
                    if not (out / name).exists():
                        with (out / name).open("xb") as stream:
                            stream.write(data)
    except (OSError, ValueError, BadZipFile, KeyError) as error:
        parser.exit(1, f"Tool notice audit failed: {error}\n")
    print(f"Verified input trees ({sum(n for n, _ in TREES.values())} files) and {len(files)} notices.")


if __name__ == "__main__":
    main()
