# SPDX-License-Identifier: GPL-3.0-or-later
"""Collect unedited notices for the game runtime and the translation tools."""

import argparse
import hashlib
from pathlib import Path
from zipfile import ZipFile


# Paths below --source, except for the published archive and the GPL copy.
# CRLF/LF differences in the checkout are ignored for verification only.
INPUTS = {
    "Apache-2.0.txt": ("LICENSE-Apache-2.0.txt", "8ada45cd9f843acf64e4722ae262c622a2b3b3007c7310ef36ac1061a30f6adb"),
    "Tekken5NativeRecomp-NOTICE.txt": ("NOTICE", "54a178786120e264507e99144368b73e0f0ef80942a77fdf0e6dd1db48056936"),
    "ps2-web-recomp-MIT.txt": ("engine/LICENSE", "6c0e3d033ae273f580b39b57486c532aee12ed2d1cf69a6e7279b399f40c14eb"),
    "Play-BSD-2-Clause.txt": ("engine/runtime/src/ipu/NOTICE", "c28fe8a0d0b9a3d55339e793129ec1dce9f912454afdbd9420f5d692e0c7d22b"),
    "PROJECT.txt": ("tools/player/licenses/PROJECT.txt", "f2effc2b171fc35a20795cb9a837c37e553c7bd3afe9f5b6bebdf4d028156972"),
    "LICENSE-MIT-tekken4_net.txt": ("net/LICENSE-MIT-tekken4_net.txt", "d231fb5e2326508b648a5521427855b71eae9f6ac90b1726860fc23bfda1c80e"),
    "Tekken4NativeRecomp-NOTICE.txt": ("read/t4nr_030_source/NOTICE", "984450d8d308f4a6bb2759f6b55a252141ef190be8d9dba2b5982826e7835d02"),
    "GPL-3.0.md": ("LICENSE", "831e92808eb553250066261a1387a9323cbf300d4559a41f2c71fd3712bdb44a"),
}


def read_gpl(t4):
    if t4.is_dir():
        return (t4 / "LICENSE").read_bytes()
    with ZipFile(t4) as archive:
        anchor = "LICENSES/llvm.txt"
        roots = [name[:-len(anchor)] for name in archive.namelist()
                 if name == anchor or name.endswith("/" + anchor)]
        if len(roots) != 1:
            raise ValueError("Expected one portable toolchain directory in the archive")
        return archive.read(roots[0] + "LICENSE")


def collect(source, references, t4):
    contents = {}
    for name, (relative, digest) in INPUTS.items():
        if name == "GPL-3.0.md":
            data = read_gpl(t4)
        else:
            root = references if relative.startswith("read/") else source
            data = (root / relative).read_bytes()
        if hashlib.sha256(data.replace(b"\r\n", b"\n")).hexdigest() != digest:
            raise ValueError(f"Review changed licence input for {name}")
        contents[name] = data
    return contents


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("source", "references", "t4"):
        parser.add_argument("--" + option, type=Path, required=True)
    parser.add_argument("--dest", type=Path, help="Archive root containing licenses/")
    parser.add_argument("--check-inputs", action="store_true", help="Only verify the original texts")
    parser.add_argument("--check", action="store_true", help="Only verify the staged copies")
    args = parser.parse_args()
    if not args.check_inputs and args.dest is None:
        parser.error("--dest is required unless checking the inputs")
    if args.check_inputs and args.check:
        parser.error("Choose one check mode")
    contents = collect(args.source, args.references, args.t4)
    if not args.check_inputs:
        out = args.dest / "licenses"
        if not args.check:
            out.mkdir(parents=True, exist_ok=True)
        for name, data in contents.items():
            target = out / name
            if not args.check and not target.exists():
                with target.open("xb") as fp:
                    fp.write(data)
            if target.read_bytes() != data:
                raise ValueError(f"Conflicting licence copy in licenses/{name}")
    print(f"Verified {len(contents)} engine licence texts")


if __name__ == "__main__":
    main()
