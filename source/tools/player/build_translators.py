#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the three small programs of BUILD GAME with Microsoft's compiler and linker: build_translators.py --game <tag1|t5ps2> --out <folder>

eerecomp.exe and vurecomp.exe translate the player's own disc, t5disc.exe reads it. The same sources built with clang++ and
lld-link were taken for a trojan by Microsoft Defender again and again, by guess (\"Wacatac...!ml\"). What they write is the
same, byte for byte. Needs Visual Studio 2022 Build Tools (x64). Name and version come from cmake/ and release/<game>/."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
VCVARS = Path(r"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat")
PRODUCT = {"tag1": "Tekken Tag Rollback", "t5ps2": "Tekken 5 Rollback"}
PROGRAMS = {
    "eerecomp": ([f"engine/recomp/{n}.cpp" for n in ("main", "r5900", "elf", "analysis", "codegen", "snr2")], []),
    "vurecomp": (["engine/recomp/vurecomp.cpp"], ["engine/runtime/include"]),
    "t5disc": (["tools/t5disc.cpp", "src/disc/disc.cpp"], ["src"]),
}


def details(name, game):
    """The resource file of a program, from the same template and the same line of host/CMakeLists.txt as the CMake build."""
    version = json.loads((ROOT / f"release/{game}/release.json").read_text("utf-8"))["version"]
    line = re.search(rf'program_details\({name} "([^"]*)" "([^"]*)"\)', (ROOT / "host/CMakeLists.txt").read_text("utf-8"))
    values = {"VERSION": version, "NUMBERS": ",".join((re.findall("[0-9]+", version) + ["0"] * 4)[:4]), "PRODUCT": PRODUCT[game],
              "NAME": name, "LICENSE": line[1], "TEXT": line[2]}
    text = (ROOT / "cmake/program_details.rc.in").read_text("utf-8")
    return re.sub("@DETAILS_([A-Z]+)@", lambda m: values[m[1]], text)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("--game", choices=PRODUCT, required=True)
    a.add_argument("--out", type=Path, required=True)
    a.add_argument("--vcvars", type=Path, default=VCVARS)
    o = a.parse_args()
    out = o.out.resolve()
    lines = ["@echo off", f'call "{o.vcvars}" >nul 2>nul || exit /b 1']
    for name, (sources, includes) in PROGRAMS.items():
        work = out / "obj" / name
        work.mkdir(parents=True, exist_ok=True)
        (work / f"{name}.rc").write_text(details(name, o.game), "utf-8")
        inc = " ".join(f'/I "{ROOT / i}"' for i in includes)
        src = " ".join(f'"{ROOT / s}"' for s in sources)
        lines += [f'rc /nologo /fo "{work}\\{name}.res" "{work}\\{name}.rc" || exit /b 1',
                  f'cl /nologo /MP /std:c++20 /O2 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /EHsc /MD /Zi /guard:cf /utf-8 /permissive- {inc} /Fd"{work}\\cl.pdb" /Fo"{work}\\\\" '
                  f'/Fe"{out}\\{name}.exe" {src} "{work}\\{name}.res" /link /SUBSYSTEM:CONSOLE /MANIFEST:EMBED "/MANIFESTINPUT:{ROOT / "cmake/tool.manifest"}" '
                  f'/DEBUG:FULL /OPT:REF /OPT:ICF /guard:cf /CETCOMPAT "/PDB:{work}\\{name}.pdb" /PDBALTPATH:{name}.pdb /RELEASE || exit /b 1']
    script = out / "obj/build.cmd"
    script.write_text("\r\n".join(lines) + "\r\n", "utf-8", newline="")
    r = subprocess.run(["cmd.exe", "/d", "/c", str(script)], capture_output=True, text=True, errors="replace")
    (out / "obj/build.log").write_text(r.stdout + r.stderr, "utf-8")
    if r.returncode:
        print("\n".join([x for x in r.stdout.splitlines() if "error" in x][:12]) or r.stdout[-800:])
        return 1
    for name in PROGRAMS:
        print(hashlib.sha256((out / f"{name}.exe").read_bytes()).hexdigest(), f"{name}.exe")
    return 0


if __name__ == "__main__":
    sys.exit(main())
