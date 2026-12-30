# SPDX-License-Identifier: GPL-3.0-or-later
"""Compile the local translation for this PC's processor: AVX2 where it has it, SSE4.1 or plain x64 otherwise.

Every variant computes the same game state bit for bit (the PS2 number format is done on integers and on exact
binary64 steps, never on rounded host floats), so players with different variants meet in one match and the build
id does not name the variant. game.dll records it (PS2G_ISA) and the game program refuses one this PC cannot run."""
import concurrent.futures as futures
import ctypes
import hashlib
import os
from pathlib import Path
import time

import profile_guide


def _sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def _capacity():
    # MEMORYSTATUSEX holds two DWORDs followed by seven DWORDLONGs.
    status = (ctypes.c_ulonglong * 8)()
    status[0] = ctypes.sizeof(status)
    if not ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)):
        return 1
    # Keep room for Windows, the launcher, and the player's other applications.
    available = min(status[2], status[4]) // (1024 * 1024)
    return max(1, (available - 4096) // 640)


# (name, PS2G_ISA of engine/gamedll/ps2g_abi.h, compiler flags, IsProcessorFeaturePresent number)
VARIANTS = (("avx2", 2, ["-mavx2"], 40), ("sse41", 1, ["-msse4.1"], 37), ("sse2", 0, [], None))


def processor_has(feature):
    return bool(ctypes.windll.kernel32.IsProcessorFeaturePresent(feature))


def choose_isa(wish=None, has=processor_has):
    """The variant for this PC, or the one named by PS2G_BUILD_ISA (auto, avx2, sse41, sse2) when this PC can run it."""
    wish = (os.environ.get("PS2G_BUILD_ISA", "") if wish is None else wish).strip().lower() or "auto"
    for name, number, flags, feature in VARIANTS:
        usable = feature is None or has(feature)
        if wish == name and not usable:
            raise RuntimeError(f"This processor cannot run {name} code. Remove PS2G_BUILD_ISA and press Build again.")
        if (wish == "auto" and usable) or wish == name:
            return name, number, list(flags)
    raise RuntimeError(f"PS2G_BUILD_ISA={wish} is not understood. Use auto, avx2, sse41 or sse2.")


def _relative(path, work):
    return Path(os.path.relpath(path, work)).as_posix()


def _recipe(build, gen, flags, build_id):
    # A crash can leave a new .obj alongside an old stamp. Verify both the
    # recipe and the object bytes before accepting any cache hit.
    digest = hashlib.sha256(repr((build_id, flags, _sha(Path(__file__)))).encode())
    for item in sorted(gen.rglob("*")):
        if item.is_file() and item.suffix != ".cpp":
            digest.update(item.relative_to(gen).as_posix().encode() + b"\0")
            digest.update(bytes.fromhex(_sha(item)))
    return digest.digest()


def _guide(build, work):
    """The compiler flags for the profile of the training fights. Its name holds its hash: a changed profile compiles
    again. Without a usable one the game is the same, only slower."""
    path = build.root / "games" / build.args.game / "profile.proftext"
    if not path.is_file():
        return []
    data = path.read_bytes()
    try:
        binary = profile_guide.indexed(profile_guide.parse(data))
    except ValueError as exc:
        build.say(f"Building without the speed profile ({exc}).")
        return []
    name = f"guide-{hashlib.sha256(binary).hexdigest()[:12]}.profdata"
    for old in work.glob("guide-*"):
        old.unlink(missing_ok=True)
    (work / name).write_bytes(binary)
    return [f"-fprofile-instr-use={name}", "-Wno-profile-instr-unprofiled", "-Wno-profile-instr-out-of-date",
            "-Wno-profile-instr-missing"]


def compile_game(build, gen: Path, build_id: str) -> list[str]:
    work = build.work
    llvm = build.root / "toolchain/llvm"
    clang = llvm / "bin/clang-cl.exe"
    ee = sorted((gen / "ee").glob("*.cpp"))
    vu = sorted((gen / "vu1").glob("*.cpp"))
    if not ee or not vu:
        raise RuntimeError("Game translation is incomplete. Press Build to try again.")
    bridge = build.root / "engine/gamedll/game_dll.cpp"
    vu0 = sorted((gen / "vu0").glob("vu0_*.cpp"))
    if (build.root / "games" / build.args.game / "vu0_recipe.txt").exists() and not vu0:
        raise RuntimeError("VU0 translation is incomplete. Press Build to try again.")
    sources = ee + vu + vu0 + [bridge]
    flags = ["--driver-mode=g++", "--no-default-config", "-target", "x86_64-pc-windows-msvc",
             "-std=c++20", "-O2", "-ffp-contract=off", "-fno-exceptions", "-fno-rtti",
             "-fno-stack-protector", "-fno-threadsafe-statics", "-nostdinc", "-DNDEBUG",
             "-DPS2_GAME_DLL", "-I../engine/gamedll/include", "-I../engine/runtime/include",
             "-Igen/ee", "-Igen/vu1", "-c"]
    resources = list((llvm / "lib/clang").glob("*/include"))
    if len(resources) != 1:
        raise RuntimeError("Compiler headers are missing or mixed. Extract the full release again.")
    flags.extend(["-isystem", _relative(resources[0], work)])
    isa, isa_number, isa_flags = choose_isa()
    guide = _guide(build, work)
    recipe = _recipe(build, gen, flags + ["isa", isa, guide], build_id)
    (work / "obj").mkdir(exist_ok=True)
    objects = [f"obj/{i:04}.obj" for i in range(len(sources))]

    def compile_unit(index):
        build.check()
        source = _relative(sources[index], work)
        target = work / objects[index]
        stamp = target.with_suffix(".sha256")
        key = hashlib.sha256(recipe + source.encode() + bytes.fromhex(_sha(sources[index]))).hexdigest()
        if not build.args.force and stamp.is_file() and target.is_file():
            if stamp.read_bytes() == (key + _sha(target)).encode():
                return
        extra = isa_flags + guide
        if sources[index] == bridge:
            # The bridge stays plain x64: the game program reads the variant from it before it runs anything else.
            extra = [f'-DPS2G_GAME="{build.args.game}"', f'-DPS2G_BUILD_ID="{build_id}"', "-DPS2G_HAS_VU1",
                     f"-DPS2G_ISA={isa_number}"]
            if vu0:
                extra.append("-DPS2G_HAS_VU0")
        temp = objects[index] + ".tmp"
        build.run([clang, *flags, *extra, source, "-o", temp], work)
        (work / temp).replace(target)
        stamp.write_bytes((key + _sha(target)).encode())

    jobs = max(1, min(build.args.jobs or 8, os.cpu_count() or 1, 8, _capacity()))
    count = len(sources)
    build.say(f"Compiling {count} files with up to {jobs} workers for this processor ({isa}).")
    retry = []
    completed = 0

    def report():
        nonlocal completed
        completed += 1
        build.progress(25 + completed * 69 // count, f"Compiling game files ({completed}/{count})")

    # Limit in-flight jobs so cancellation does not wait for queued compiles.
    with futures.ThreadPoolExecutor(jobs) as pool:
        pending = {}
        index = 0
        while index < count or pending:
            build.check()
            limit = min(jobs, _capacity())
            while index < count and len(pending) < limit:
                pending[pool.submit(compile_unit, index)] = index
                index += 1
            finished, _ = futures.wait(pending, timeout=.25, return_when=futures.FIRST_COMPLETED)
            for future in finished:
                source_index = pending.pop(future)
                try:
                    future.result()
                except Exception as exc:
                    if getattr(exc, "code", 1) != 1 or len(retry) >= jobs:
                        raise
                    build.say(f"File {source_index + 1} will be retried. {exc}")
                    retry.append(source_index)
                else:
                    report()
    for source_index in retry:
        time.sleep(.25)
        compile_unit(source_index)
        report()
    return objects


def link_game(build, objects: list[str]) -> Path:
    target = build.work / "link/game.dll"
    target.parent.mkdir(exist_ok=True)
    linker = build.root / "toolchain/llvm/bin/lld-link.exe"
    build.run([linker, "/nologo", "/dll", "/noentry", "/nodefaultlib", "/machine:x64",
               "/Brepro", "/noimplib", "/opt:ref,icf", "/out:link/game.dll", *objects], build.work)
    return target
