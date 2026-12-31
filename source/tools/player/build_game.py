# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the translated game locally with only the installed files."""
import argparse
import contextlib
import ctypes
import errno
import hashlib
import json
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))  # python -I and embedded Python
sys.path.append(str(ROOT / "launcher"))
import compiler
import disc
import disc_image
import translate

STEPS = ("verify", "extract", "translate", "compile", "link", "publish")
MIB = 1024**2


class BuildFailure(Exception):
    def __init__(self, reason, message, code=1):
        super().__init__(message)
        self.reason, self.code = reason, code


def sha(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def retry_io(operation):
    for delay in (.1, .25, .5, 1, None):
        try:
            return operation()
        except PermissionError:
            if delay is None:
                raise
            time.sleep(delay)


def write(path, text):
    temp = path.with_suffix(path.suffix + ".tmp")
    with temp.open("w", encoding="utf-8", newline="\n") as f:
        f.write(text)
        f.flush()
        os.fsync(f.fileno())
    retry_io(lambda: temp.replace(path))


@contextlib.contextmanager
def exclusive(path):
    import msvcrt
    with path.open("a+b") as f:
        f.seek(0)
        try:
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError as error:
            raise BuildFailure("busy", "Another build is running. Wait for it to finish.") from error
        yield  # Windows releases the byte lock even if the process is killed.


class Children:
    """Kill child tools when the builder is closed."""
    def __init__(self):
        self.lib = lib = ctypes.WinDLL("kernel32", use_last_error=True)
        lib.CreateJobObjectW.restype = ctypes.c_void_p
        self.handle = ctypes.c_void_p(lib.CreateJobObjectW(None, None))
        limits = (ctypes.c_uint64 * 18)()  # JOBOBJECT_EXTENDED_LIMIT_INFORMATION, Win64
        limits[2] = 0x2000  # JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
        if not self.handle or not lib.SetInformationJobObject(self.handle, 9, limits, ctypes.sizeof(limits)):
            raise ctypes.WinError(ctypes.get_last_error())

    def attach(self, proc):
        if not self.lib.AssignProcessToJobObject(self.handle, ctypes.c_void_p(int(proc._handle))):
            error = ctypes.get_last_error()
            if proc.poll() is None:
                proc.kill()
                proc.wait()
                raise ctypes.WinError(error)

    def peak(self):
        info = (ctypes.c_uint64 * 18)()
        self.lib.QueryInformationJobObject(self.handle, 9, info, ctypes.sizeof(info), None)
        return info[17] // MIB

    def close(self):
        self.lib.CloseHandle(self.handle)


class Build:
    def __init__(self, args, root):
        self.args, self.root = args, root
        self.work, self.logs = root / "game", root / "logs"
        self.cancel_file = self.logs / "build_game.cancel"
        self.stopped = threading.Event()
        self.last = -1
        self.log = None
        self.state = {"game": args.game, "iso": str(args.iso), "complete": False}
        self.known, self.files = {}, {}
        self.env = {k: v for k, v in os.environ.items() if k.upper() not in {
            "CL", "_CL_", "INCLUDE", "LIB", "LIBPATH", "LINK", "_LINK_", "CCC_OVERRIDE_OPTIONS",
            "CPATH", "CPLUS_INCLUDE_PATH", "C_INCLUDE_PATH", "CLANG_CONFIG_FILE_SYSTEM_DIR",
            "CLANG_CONFIG_FILE_USER_DIR"}}
        self.env.update(TMP=str(self.work), TEMP=str(self.work))

    def say(self, text):
        print(text, flush=True)
        if self.log:
            print(text, file=self.log, flush=True)

    def check(self):
        if self.stopped.is_set() or self.cancel_file.exists():
            self.stopped.set()
            raise BuildFailure("cancelled", "Build cancelled. Press Build to continue.", 4)

    def progress(self, value, message):
        self.check()
        if value > self.last:
            self.say(f"PROGRESS {value} {message}")
            self.last = value

    def save(self):
        write(self.logs / "build_game_state.json", json.dumps(self.state, indent=2) + "\n")

    def step(self, number, percent, message):
        key = STEPS[number - 1]
        self.state["step"] = key
        self.save()
        self.say(f"[{number}/{len(STEPS)}] {key} - {message}")
        self.progress(percent, message)

    def run(self, argv, cwd):
        self.check()
        with retry_io(lambda: subprocess.Popen(argv, cwd=cwd, env=self.env, stdin=subprocess.DEVNULL,
                                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                              creationflags=subprocess.CREATE_NO_WINDOW)) as proc:
            self.children.attach(proc)
            try:
                while True:
                    try:
                        output = proc.communicate(timeout=.25)[0].decode("utf-8", "replace")
                        break
                    except subprocess.TimeoutExpired:
                        self.check()
            except BaseException:
                proc.kill()
                proc.wait()
                raise
        if proc.returncode:
            if shutil.disk_usage(self.work).free < 64 * MIB or "no space left" in output.lower():
                raise BuildFailure("space", "The drive is full. Free some space and press Build again.", 3)
            raise BuildFailure(self.state["step"], f"{Path(argv[0]).name} stopped ({proc.returncode}). "
                               f"Press Build to retry.\n{output[-3000:]}")
        return output

    def identity(self):
        runtime = self.root / "bin/runtime/ps2play.exe"
        if not runtime.is_file():
            runtime = runtime.with_name("t5run.exe")
        llvm = self.root / "toolchain/llvm/bin"
        paths = [runtime, self.root / "bin/tools/eerecomp.exe", self.root / "bin/tools/vurecomp.exe",
                 llvm / "clang-cl.exe", llvm / "lld-link.exe"]
        if self.args.game == "t5ps2":
            paths.append(self.root / "bin/tools/t5disc.exe")
        for folder in ("engine/gamedll/include", "engine/runtime/include/ps2"):
            paths.extend(p for p in (self.root / folder).rglob("*") if p.is_file())
        paths.extend(self.root / "engine/gamedll" / name for name in ("game_dll.cpp", "host_api.inc", "ps2g_abi.h"))
        recipes = ("data/mode_entries.txt", "data/vu1_recipe.txt") if self.args.game == "t5ps2" else (
            "games/tag1/entries.txt", "games/tag1/vu1_recipe.txt")
        paths.extend(self.root / name for name in recipes)
        hooks = self.root / "games" / self.args.game / "hooks.txt"
        if hooks.exists():
            paths.append(hooks)
        vu0 = self.root / "games" / self.args.game / "vu0_recipe.txt"
        if vu0.exists():
            paths.extend([vu0, self.root / "tools/vu0_extract.py"])
        guide = vu0.with_name("profile.proftext")
        if guide.exists():
            paths.extend([guide, self.root / "tools/player/profile_guide.py"])
        digest = hashlib.sha256(("ps2g-v1:" + self.args.game + ":" + self.state["sha256"]).encode())
        for p in sorted(paths):
            self.check()
            digest.update(p.relative_to(self.root).as_posix().encode() + b"\0" + bytes.fromhex(self.file_sha(p)))
        return digest.hexdigest()[:16]

    def file_sha(self, path):
        """SHA-256 of a program or recipe. The finished build remembers each file's size, time and hash, and
        the 'is it current' question reuses the hash of a file whose size and time are the same: it then
        reads nothing big. A build always hashes anew."""
        rel, info = path.relative_to(self.root).as_posix(), path.stat()
        known = self.known.get(rel)
        if known and known[:2] == [info.st_size, info.st_mtime_ns]:
            value = known[2]
        else:
            value = sha(path)
        self.files[rel] = [info.st_size, info.st_mtime_ns, value]
        return value

    def finish_step(self, name):
        if self.args.until != name:
            return False
        self.state["completed_through"] = name
        self.progress(100, f"Finished {name}")
        return True

    def build(self):
        self.step(1, 0, "Checking your disc")
        profile = json.loads((self.root / "games" / self.args.game / "profile.json").read_text("utf-8"))
        self.make_iso(profile)
        self.state["sha256"] = disc.verify_disc(self.args.iso, profile,
            lambda n, total: self.progress(n * 14 // total, "Checking your disc"))
        if self.finish_step("verify"):
            return
        if shutil.disk_usage(self.root).free < 1024 * MIB:
            raise BuildFailure("space", "Free at least 1 GB on the game drive and press Build again.", 3)
        self.work.mkdir(exist_ok=True)
        self.step(2, 15, "Reading game files from your disc")
        boot = translate.extract(self.root, self.args.game, self.args.iso, self.work, self.run)
        self.state["boot"] = boot.relative_to(self.root).as_posix()
        if self.finish_step("extract"):
            return
        self.step(3, 20, "Translating game files")
        gen = translate.generate(self.root, self.args.game, self.work, self.run,
                                 force=self.args.force or "translate" in (self.args.steps or "").split(","))
        if self.finish_step("translate"):
            return
        self.step(4, 25, "Compiling game files")
        build_id = self.identity()
        objects = compiler.compile_game(self, gen, build_id)
        if self.finish_step("compile"):
            return
        self.step(5, 95, "Linking the game")
        dll = compiler.link_game(self, objects)
        if self.finish_step("link"):
            return
        self.step(6, 99, "Finishing the installation")
        image = self.args.iso.stat()
        self.state.update(build_id=build_id, dll_sha256=sha(dll), iso_size=image.st_size,
                          iso_mtime_ns=image.st_mtime_ns, files=self.files,
                          dll_stat=[dll.stat().st_size, dll.stat().st_mtime_ns])
        retry_io(lambda: (self.work / "build_id.txt").unlink(missing_ok=True))
        retry_io(lambda: dll.replace(self.work / "game.dll"))
        write(self.work / "disc.txt", str(self.args.iso) + "\n")
        write(self.work / "build_id.txt", build_id + "\n")
        self.state["complete"] = True
        self.progress(100, "Ready to play")

    def make_iso(self, profile, only_made=False):
        """A .cue or .bin becomes an ISO in "disc"; from here on the build and what it writes down name the ISO."""
        if not disc_image.convertible(self.args.iso):
            return
        try:
            iso = disc_image.to_iso(self.args.iso, self.root / "disc", profile["disc"]["size"],
                                    cancelled=lambda: only_made or self.stopped.is_set() or self.cancel_file.exists())
        except disc_image.DiscImageError as exc:
            if exc.kind == "no_space":
                raise BuildFailure("space", f"Free {exc.needed // MIB + 1} MB on the game drive and press Build again.", 3) from None
            if exc.kind == "cancelled":
                raise BuildFailure("cancelled", "Build cancelled. Press Build to continue.", 4) from None
            if exc.kind == "no_write":
                raise BuildFailure("access", f"Check that you can write to the game folder. {exc}") from None
            raise disc.DiscError("not_iso", f"This disc image cannot be used ({exc.kind}). {exc}") from None
        self.args.iso = Path(iso)
        self.state["iso"] = iso

    def current(self):
        """True when the finished build in game/ was made from this image by these programs.

        The image is not read again: its path, size and time must be the ones of the finished build,
        whose state holds the image's hash. Everything else the build id covers is hashed anew.
        """
        try:
            state = json.loads((self.logs / "build_game_state.json").read_text("utf-8"))
            self.make_iso({"disc": {"size": 0}}, only_made=True)
            image = self.args.iso.stat()
            if not (state.get("complete") is True and state.get("game") == self.args.game
                    and state.get("iso") == str(self.args.iso) and state.get("iso_size") == image.st_size
                    and state.get("iso_mtime_ns") == image.st_mtime_ns):
                return False
            self.state["sha256"] = state["sha256"]
            self.known = state.get("files") or {}
            build_id = self.identity()
            dll = (self.work / "game.dll").stat()
            return (build_id == state.get("build_id")
                    and (self.work / "build_id.txt").read_text("ascii").strip() == build_id
                    and (state.get("dll_stat") == [dll.st_size, dll.st_mtime_ns]
                         or sha(self.work / "game.dll") == state.get("dll_sha256")))
        except (OSError, ValueError, KeyError, TypeError, BuildFailure, disc.DiscError):
            return False

    def sweep(self):
        """Remove what a build that was cut off left half written (a cancel ends the whole process tree)."""
        for pattern in ("*.tmp", "obj/*.tmp", "link/*.tmp", "gen/**/*.tmp"):
            for path in self.work.glob(pattern):
                with contextlib.suppress(OSError):
                    path.unlink()
        for path in self.logs.glob("*.tmp"):
            with contextlib.suppress(OSError):
                path.unlink()
        # The start program of an older version, left by an update in place: a scanner may wrongly report it again.
        # launcher/updater.py does the same when the window opens; OpenRecomp-FGC only builds.
        with contextlib.suppress(OSError, ValueError, LookupError, TypeError, AttributeError):
            profile = json.loads((self.root / "games" / self.args.game / "profile.json").read_text("utf-8"))
            for name, digest in profile["exe"].get("removed", {}).items():
                path = self.root / Path(name).name
                if path.is_file() and sha(path) == digest:
                    path.unlink()

    def execute(self):
        start = time.monotonic()
        self.logs.mkdir(exist_ok=True)
        if self.args.current:
            # No lock and no log: nothing is written.
            if self.current():
                print("ALREADY BUILT", flush=True)
                return 0
            print("NOT CURRENT", flush=True)
            return 5
        with exclusive(self.logs / "build_game.lock"), (self.logs / "build_game.log").open("w", encoding="utf-8") as log:
            self.log = log
            self.cancel_file.unlink(missing_ok=True)
            self.sweep()
            self.children = Children()
            try:
                self.build()
            except BaseException as exc:
                self.state["error"] = str(exc)
                raise
            finally:
                self.state.update(seconds=round(time.monotonic() - start, 2), peak_job_mib=self.children.peak())
                self.children.close()
                self.save()
                self.say(f"Elapsed {self.state['seconds']} s. Peak tools memory {self.state['peak_job_mib']} MiB.")
                self.log = None
            print("BUILD OK", file=log)
        print("BUILD OK", flush=True)
        return 0


def main(argv=None, root=ROOT):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", choices=("t5ps2", "tag1"), required=True)
    parser.add_argument("--iso", type=Path, required=True)
    parser.add_argument("--jobs", type=int)
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--steps", help="Run through the last selected step, including prerequisites")
    parser.add_argument("--current", action="store_true",
                        help="Only say whether the finished build is current for this image (exit 0) or not (5)")
    args = parser.parse_args(argv)
    args.iso = args.iso.resolve()
    args.until = "publish"
    if args.steps:
        unknown = set(args.steps.split(",")) - set(STEPS)
        if unknown:
            parser.error("Unknown step. Choose from " + ", ".join(STEPS))
        args.until = max(args.steps.split(","), key=STEPS.index)
        args.force |= "compile" in args.steps.split(",")
    build = Build(args, root)
    signal.signal(signal.SIGINT, lambda *_: build.stopped.set())
    try:
        return build.execute()
    except disc.DiscError as exc:
        failure = BuildFailure(exc.reason, str(exc), 2)
    except BuildFailure as exc:
        failure = exc
    except OSError as exc:
        if exc.errno == errno.ENOSPC or getattr(exc, "winerror", 0) in (39, 112):
            failure = BuildFailure("space", "The drive is full. Free some space and press Build again.", 3)
        elif isinstance(exc, PermissionError):
            failure = BuildFailure("access", f"Close the game and check that you can write to the game folder. {exc}")
        else:
            failure = BuildFailure("files", f"Check your game files and extract the full release again. {exc}")
    except Exception as exc:
        failure = BuildFailure("build", f"Build stopped. Check the game files and try again. {exc}")
    message = f"{failure}\nBUILD FAILED {failure.reason}"
    if failure.reason != "busy" and build.logs.is_dir():
        with contextlib.suppress(OSError):
            with (build.logs / "build_game.log").open("a", encoding="utf-8") as log:
                print(message, file=log)
    print(message, flush=True)
    return failure.code


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    sys.exit(main())
