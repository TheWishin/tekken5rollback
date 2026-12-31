# SPDX-License-Identifier: MIT
"""Logic of the stand-alone launcher for Tekken 5 Rollback and Tekken Tag Rollback: paths, settings, the disc check,
the build on the player's PC and starting the game.

No window in here (ps2_launcher.pyw is the window), so everything can be tested from a script. Python 3.8+
standard library only. Made from the Tekken 4 Online launcher's t4core.py; the folder layout, the build script's
output and the player program's switches are the contract in notes/INTERFACES.md:

    <root>\\bin\\runtime\\ps2play.exe --root <root> --game <id>      settings only through PS2G_* variables
    python -I tools\\player\\build_game.py --game <id> --iso <path>  lines "[k/n] step - text", "PROGRESS <0..100>
                                                                  <text>", last line "BUILD OK" / "BUILD FAILED <word>"
"""
import ctypes
import hashlib
import json
import os
import re
import subprocess
import sys
import threading
import time
import zlib

import disc_image
import disc_probe
from gameprofile import P


def read_json(path):
    try:
        with open(path, "r", encoding="utf-8-sig") as f:
            return json.load(f)
    except (OSError, ValueError, RecursionError):
        return None


HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)                       # repository root, or the folder of the release zip
RECOMPLAUNCHER = os.environ.get("RECOMPLAUNCHER") == "1"
_manifest = read_json(os.path.join(ROOT, "release.json"))
IS_RELEASE = isinstance(_manifest, dict)           # an unpacked release zip
# OpenRecomp-FGC exchanges launcher\ as a unit: its bundle keeps the settings one level up.
BUNDLE = IS_RELEASE and _manifest.get("package") == "bundle" and not RECOMPLAUNCHER
SETTINGS_PATH = os.path.join(ROOT if BUNDLE else HERE, "settings.json")
LOG_DIR = os.path.join(ROOT, "logs")
LAUNCHER_LOG_DIR = os.path.join(LOG_DIR, "launcher")
LAST_RUN_LOG = os.path.join(LAUNCHER_LOG_DIR, "last_run.log")
PREVIOUS_RUN_LOG = os.path.join(LAUNCHER_LOG_DIR, "previous_run.log")
BUILD_LOG = os.path.join(LOG_DIR, "build_game.log")
BUILD_STATE = os.path.join(LOG_DIR, "build_game_state.json")
RUN_LOCK = os.path.join(LOG_DIR, "run.lock")
GAME_DIR = os.path.join(ROOT, "game")
GAME_DLL = os.path.join(GAME_DIR, "game.dll")
BUILD_ID_FILE = os.path.join(GAME_DIR, "build_id.txt")
SAVE_DIR = os.path.join(ROOT, "save")              # saves, controls.ini
CONTROLS_FILE = os.path.join(SAVE_DIR, "controls.ini")
RUNTIME_DIR = os.path.join(ROOT, "bin", "runtime")
NO_WINDOW = 0x08000000 if os.name == "nt" else 0
BELOW_NORMAL = 0x00004000 if os.name == "nt" else 0

# ------------------------------------------------------------------ settings
# key = PS2G_INTERNAL_RES value (notes/INTERFACES.md), English label
# lowest = half, lower = three quarters of the PS2's size, for the 3D part of the picture only
RESOLUTIONS = [
    ("auto", "Auto"),
    ("lowest", "Lowest"),
    ("lower", "Low"),
    ("native", "Native"),
    ("1080p", "1080p"),
    ("1440p", "1440p"),
    ("4k", "4K"),
]
RES_LABEL = dict(RESOLUTIONS)
RENDERERS = [("auto", "Auto"), ("vulkan", "Vulkan"), ("d3d12", "Direct3D 12"), ("d3d11", "Direct3D 11"),
             ("software", "Software (slow)")]
RENDERER_LABEL = dict(RENDERERS)
ASPECTS = ("4:3", "16:9", "stretched")
FILTERS = ("sharp", "smooth")
NETCODES = ("rollback", "delay")
DELAYS = ("auto", "0", "1", "2", "3", "4")

DEFAULTS = {
    "language": "auto",
    "controls_hint_shown": False,
    "iso": "",                 # path of the player's disc image
    "resolution": "auto",      # PS2G_INTERNAL_RES
    "fullscreen": False,       # PS2G_FULLSCREEN
    "aspect": "4:3",           # PS2G_ASPECT
    "vsync": True,             # PS2G_VSYNC
    "filter": "sharp",         # PS2G_FILTER
    "aa": True,                # PS2G_AA: on = fxaa, like Tekken 4 Online
    "renderer": "auto",        # PS2G_RENDERER
    "show_fps": False,         # PS2G_FPS
    "unlock_all": True,        # PS2G_UNLOCK_ALL: every fighter selectable offline, the save stays as it is
    "sound": True,             # off = PS2G_AUDIO_MUTE=1
    "volume": 100,             # PS2G_VOLUME
    "netcode": "rollback",     # PS2G_NET_ROLLBACK for lobby matches
    "input_delay": "auto",     # PS2G_NET_DELAY for lobby matches
    "last_run": None,          # {"time":..., "seconds":..., "exit":..., "ok":bool, "log":path, "note":...}
    "last_build": None,        # {"time":..., "ok":bool, "code":int, "reason":str, "log":path}
}
_CHOICES = {"resolution": RES_LABEL, "aspect": ASPECTS, "filter": FILTERS, "renderer": RENDERER_LABEL,
            "netcode": NETCODES, "input_delay": DELAYS}


def clean_settings(s):
    """Put every choice back into its allowed range (a hand-edited or older file never reaches the game)."""
    for key, allowed in _CHOICES.items():
        if s.get(key) not in allowed:
            s[key] = DEFAULTS[key]
    volume = s.get("volume")
    if isinstance(volume, bool) or not isinstance(volume, int) or not 0 <= volume <= 100:
        s["volume"] = DEFAULTS["volume"]
    return s


def load_settings(path=None):
    path = os.fspath(path or SETTINGS_PATH)
    s = dict(DEFAULTS)
    try:
        with open(path, "r", encoding="utf-8-sig") as f:
            data = json.load(f)
        if not isinstance(data, dict):
            raise ValueError("settings.json is not an object")
        for k, v in data.items():
            # RecompLauncher's settings editor writes its manifest's strings verbatim.
            if RECOMPLAUNCHER and isinstance(DEFAULTS.get(k), bool) and v in ("true", "false"):
                v = v == "true"
            if k in ("last_run", "last_build"):
                if isinstance(v, dict) and isinstance(v.get("time"), str) and isinstance(v.get("ok"), bool):
                    if k == "last_run" and (type(v.get("exit")) is not int or
                                            type(v.get("seconds")) not in (int, float) or
                                            not 0 <= v["seconds"] < 10**12):
                        continue
                    s[k] = v
            elif k in DEFAULTS and type(v) is type(DEFAULTS[k]):
                s[k] = v

    except FileNotFoundError:
        if weak_pc():
            s["resolution"] = "native"
    except (OSError, ValueError, RecursionError) as e:  # keep damaged settings for the player
        try:
            os.replace(path, path + ".bad")
        except OSError:
            pass
        s["_warning"] = "settings.json was damaged (%s); defaults are used, the old file is settings.json.bad" % e
    if RECOMPLAUNCHER and os.environ.get("PS2G_ISO"):
        s["iso"] = made_iso(os.environ["PS2G_ISO"])       # RecompLauncher's Play hands over the image it holds
    return clean_settings(s)


def save_settings(s, path=None):
    """Atomic: a crash or power cut leaves the old file or the new one, never half of one. Keys of other launchers
    stay in the file."""
    path = os.fspath(path or SETTINGS_PATH)
    previous = read_json(path)
    data = {k: s.get(k, v) for k, v in DEFAULTS.items()}
    if isinstance(previous, dict):
        data = {**previous, **data}
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2, sort_keys=True)
        f.flush()
        os.fsync(f.fileno())
    for wait in (.05, .1, .2, .4, 0):       # a virus scan or OneDrive may hold the file for a moment
        try:
            return os.replace(tmp, path)
        except PermissionError:
            if not wait:
                raise
            time.sleep(wait)


def weak_pc():
    """True on a PC with at most 4 logical processors: the first start then renders at the PS2's own size."""
    try:
        return (os.cpu_count() or 8) <= 4
    except Exception:
        return False


# ------------------------------------------------------------------ finding things
def find_python():
    """Interpreter for the helper scripts: the release's own python\\, else the one running the launcher."""
    own = os.path.join(ROOT, "python", "python.exe")
    if os.path.isfile(own):
        return own
    exe = sys.executable
    if exe.lower().endswith("pythonw.exe"):
        alt = exe[:-len("pythonw.exe")] + "python.exe"
        if os.path.isfile(alt):
            return alt
    return exe


def inside_root(path):
    """True when `path` is in this game folder (case-insensitive, after resolving links and ..)."""
    try:
        here = os.path.normcase(os.path.realpath(ROOT))
        there = os.path.normcase(os.path.realpath(path))
        return os.path.commonpath((here, there)) == here
    except ValueError:          # another drive
        return False


def find_runtime(s=None):
    """(path of the player program, where it came from), or (None, why)."""
    env = os.environ.get("PS2L_RUNTIME")            # test hook: a stand-in player program
    if env and os.path.isfile(env):
        return os.path.abspath(env), "PS2L_RUNTIME"
    path = os.path.join(RUNTIME_DIR, P.player_exe)
    if os.path.isfile(path):
        return path, "bin folder"
    return None, "the game program is missing from this folder"


def build_id():
    """The 16 hex digits both players must share (game\\build_id.txt), or ''."""
    try:
        with open(BUILD_ID_FILE, "r", encoding="ascii", errors="replace") as f:
            text = f.read(64).strip().lower()
    except OSError:
        return ""
    return text if re.fullmatch(r"[0-9a-f]{16}", text) else ""


def game_built():
    """The build's two results are there: the translated game code and its build id, made by this version."""
    try:
        return os.path.getsize(GAME_DLL) > 0 and bool(build_id()) and not game_outdated()
    except OSError:
        return False


_outdated = {}


def game_outdated():
    """There is a finished build, but an update changed the programs it was made with: it must be made once more.
    The build remembers each program's size, time and SHA-256 (build_game.py); only a changed one is read."""
    try:
        info = os.stat(BUILD_STATE)
        key = BUILD_STATE, info.st_mtime_ns, info.st_size
        if key not in _outdated:
            with open(BUILD_STATE, "r", encoding="utf-8") as f:
                state = json.load(f)
            files = state.get("files") if state.get("complete") is True else None
            answer = any(_changed(os.path.join(ROOT, rel), *known) for rel, known in (files or {}).items())
            _outdated.clear()
            _outdated[key] = answer
        return _outdated[key]
    except (OSError, ValueError, TypeError, AttributeError):
        return False                        # no state: the build script decides


def _changed(path, size, mtime, digest):
    try:
        info = os.stat(path)
        if info.st_size != size:
            return True
        if info.st_mtime_ns == mtime:
            return False
        with open(path, "rb") as f:
            return hashlib.file_digest(f, "sha256").hexdigest() != digest
    except FileNotFoundError:
        return True


# ------------------------------------------------------------------ the disc image
def find_isos():
    """Disc images worth offering: this folder, Downloads, Desktop, Documents (top level only)."""
    home = os.path.expanduser("~")
    ends = tuple("." + e for e in P.extensions)
    out = []
    for d in (ROOT, os.path.join(ROOT, "disc"), os.path.join(home, "Downloads"), os.path.join(home, "Desktop"), os.path.join(home, "Documents")):
        try:
            for n in sorted(os.listdir(d)):
                if n.lower().endswith(ends + (".bin",)) and os.path.isfile(os.path.join(d, n)):
                    out.append(os.path.join(d, n))
        except OSError:
            pass
    return out


def iso_disc_id(path):
    """BOOT2 name from the image's SYSTEM.CNF, e.g. 'SLUS_210.59'; None when it cannot be read."""
    return disc_probe.probe(path)[0]


CLOUD_ONLY_ATTRIBUTES = 0x1000 | 0x40000 | 0x400000   # OFFLINE, RECALL_ON_OPEN, RECALL_ON_DATA_ACCESS


def cloud_only(path):
    """True for a file whose data is not on this PC (a OneDrive 'online only' placeholder): reading it would
    download it. Browse still reads a file the player chose."""
    try:
        return bool(getattr(os.stat(path), "st_file_attributes", 0) & CLOUD_ONLY_ATTRIBUTES)
    except OSError:
        return False


def scan_isos():
    """(right_images, other_images) of find_isos(): only an image proven to boot the profile's disc counts.
    A cloud-only file is not opened and not listed."""
    right, others, copies = [], [], []
    for path in find_isos():
        if cloud_only(path):
            continue
        if path.lower().endswith(".bin"):       # offered only when it is this disc; made into an ISO at the click
            try:
                if disc_image.probe(path) == (P.boot, P.iso_size):
                    copies.append(path)
            except disc_image.DiscImageError:
                pass
            continue
        (right if iso_disc_id(path) == P.boot else others).append(path)
    return right + copies, others


def other_disc_text(found):
    """The sentence for an image whose BOOT2 is `found`, not the supported disc."""
    name = P.other_discs.get(found)
    what = "%s (%s)" % (name, disc_probe.serial(found)) if name else "another disc (%s)" % disc_probe.serial(found)
    return "This image is %s. Only %s is supported." % (what, P.disc)


def usable_iso(path, progress=None, cancelled=None):
    """The ISO of the file the player chose: a .cue or .bin becomes one in this folder's "disc" (an update keeps it).
    disc_image.DiscImageError when that is not possible."""
    if not disc_image.convertible(path):
        return path
    return disc_image.to_iso(path, os.path.join(ROOT, "disc"), P.iso_size, progress, cancelled)


def made_iso(path):
    """The ISO already made from this .cue or .bin, else the path itself. Never converts."""
    try:
        return usable_iso(path, cancelled=lambda: True)
    except disc_image.DiscImageError:
        return path


def accept_iso(path):
    """(ok, message, kind) for an image the player chose. kind: 'ok', 'missing', 'other' (a proven other disc),
    'version' (right serial, another pressing) or 'unreadable'. Quick: reads the directory and the boot file only;
    the build's first step checks the whole image."""
    if not path or not os.path.isfile(path):
        return False, "File not found: %s" % (path or "(no file chosen)"), "missing"
    if not os.fspath(path).lower().endswith(".iso"):
        return False, "Choose the uncompressed ISO image of your USA disc.", "unreadable"
    found, reason = disc_probe.probe(path)
    if found is None:
        return False, "This file is %s. Choose the image of your %s disc." % (reason, P.disc), "unreadable"
    if found != P.boot:
        return False, other_disc_text(found), "other"
    try:
        if P.iso_size and os.path.getsize(path) != P.iso_size:
            return False, "The disc image is the wrong size.", "unreadable"
    except OSError:
        return False, "The disc image could not be opened.", "unreadable"
    want = P.get("disc.boot_sha256")
    if isinstance(want, str) and want:
        import hashlib
        try:
            got = hashlib.sha256(disc_probe.read_file(path, P.boot)).hexdigest()
        except (disc_probe.DiscError, OSError):
            return False, "The image is damaged: its game program cannot be read.", "unreadable"
        if got != want.lower():
            version = P.get("disc.version")
            return False, ("This is %s, but not the supported pressing%s. Its game program differs."
                           % (P.disc, " (version %s)" % version if version else "")), "version"
    return True, "This is %s." % P.disc, "ok"


def effective_iso(s):
    """The image the game will read: the saved one when its file exists, else ''. Never raises."""
    try:
        iso = s.get("iso") or ""
        return iso if iso and os.path.isfile(iso) else ""
    except Exception:
        return ""


# ------------------------------------------------------------------ Wine / Proton (Linux, Steam Deck)
_WINE = []


def wine_version(nt=None):
    """'Wine 10.0' when this process runs under Wine / Proton (ntdll exports wine_get_version only there), else
    None. `nt`: a stand-in ntdll (tests)."""
    if nt is None:
        if _WINE:
            return _WINE[0]
        if os.name != "nt":
            _WINE.append(None)
            return None
    try:
        get = (nt or ctypes.WinDLL("ntdll")).wine_get_version
        get.restype = ctypes.c_char_p
        found = "Wine " + (get() or b"?").decode("ascii", "replace")
    except (AttributeError, OSError, ValueError):
        found = None
    if nt is None:
        _WINE.append(found)
    return found


def wine_fonts():
    """Under Proton "Segoe UI" is drawn as Times New Roman. Arial is as wide; the game's loading page and the message
    boxes use it from the next program start on (the launcher's own pages: theme.py)."""
    import winreg
    names = ("Segoe UI", "Segoe UI Semibold", "Segoe UI Light", "Segoe UI Semilight")
    with winreg.CreateKeyEx(winreg.HKEY_CURRENT_USER, r"Software\Wine\Fonts\Replacements", 0, winreg.KEY_ALL_ACCESS) as key:
        for name in names:
            try:
                now = winreg.QueryValueEx(key, name)[0]
            except OSError:
                now = ""
            if now in ("", "Times New Roman"):
                winreg.SetValueEx(key, name, 0, winreg.REG_SZ, "Arial")


def linux_path(path, kernel=None):
    """The Linux name of a file: Wine's own answer, because its drive letters can lead anywhere. None without one."""
    ask = getattr(kernel or ctypes.WinDLL("kernel32"), "wine_get_unix_file_name", None)
    if ask is None:
        return None
    ask.argtypes, ask.restype = [ctypes.c_wchar_p], ctypes.c_void_p
    name = ask(os.path.abspath(path))
    return ctypes.string_at(name).decode("utf-8", "surrogateescape") if name else None


def linux_start(root=ROOT, run=subprocess.Popen):
    """Under Wine / Proton: tell play-on-linux.sh that the launcher came up (a file in its log folder), and give the
    script its execute bit again, which a file written by an update lacks. Under Windows: nothing. Nothing in here may
    keep the launcher from opening."""
    if not wine_version():
        return False
    logs = os.path.join(root, "logs", "launcher")
    try:
        wine_fonts()
    except OSError:
        pass                                    # only the look of a few texts
    try:
        os.makedirs(logs, exist_ok=True)
        with open(os.path.join(logs, "linux-opened"), "w"):
            pass
    except OSError:
        pass                                    # a read-only folder: the launcher says so itself
    script = os.path.join(root, "play-on-linux.sh")
    if os.path.isfile(script):
        try:                                    # its Linux name: a Linux program does not get the folder of its caller
            run(["start.exe", "/unix", "/bin/chmod", "755", linux_path(script) or "play-on-linux.sh"], cwd=root,
                stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except OSError:
            pass
    return True


# ------------------------------------------------------------------ the folder's parts (Build page)
PARTS = (  # (id, English name, path below the root)
    ("python", "Python (included)", r"python\python.exe"),
    ("clang", "Compiler (included)", r"toolchain\llvm\bin\clang-cl.exe"),
    ("lld", "Linker (included)", r"toolchain\llvm\bin\lld-link.exe"),
    ("program", "Game program (included)", None),
    ("translator", "Translator (included)", r"bin\tools\eerecomp.exe"),
    ("vu", "vurecomp.exe", r"bin\tools\vurecomp.exe"),
    ("script", "Build script (included)", r"tools\player\build_game.py"),
)


def check_prereqs():
    """List of dicts {id, name, ok, detail, fix}: the parts of the release folder the build needs. Nothing is
    ever installed or downloaded: a missing part means the zip was not extracted completely."""
    items = []
    parts = list(PARTS)
    if P.id == "t5ps2":
        parts.append(("disc", "t5disc.exe", r"bin\tools\t5disc.exe"))
    for id_, name, rel in parts:
        if id_ == "python" and not IS_RELEASE:
            path = find_python()
        elif id_ == "program":
            path = find_runtime()[0] or os.path.join(RUNTIME_DIR, P.player_exe)
        elif id_ == "script":
            path = build_script()
        else:
            path = os.path.join(ROOT, rel)
        ok = os.path.isfile(path)
        items.append({"id": id_, "name": name, "ok": ok, "detail": path if ok else "missing: " + path,
                      "fix": "" if ok else "Extract the whole release zip again into a new folder."})
    return items


def free_space(path=None):
    """Free bytes on the drive of this folder, or None."""
    import shutil
    try:
        return shutil.disk_usage(path or ROOT).free
    except OSError:
        return None


# ------------------------------------------------------------------ build script
BUILD_EXIT = {0: "ok", 1: "failed", 2: "wrong_disc", 3: "no_space", 4: "cancelled"}
RE_STEP = re.compile(r"^\[(\d+)/(\d+)\]\s+(\S+)\s+-\s+(.*)$")
RE_PROGRESS = re.compile(r"^PROGRESS\s+(\d{1,3})(?:\s+(.*))?$")
RE_RESULT = re.compile(r"^BUILD (OK|FAILED)(?:\s+(\S+))?\s*$")


def build_script():
    return os.environ.get("PS2L_BUILD_SCRIPT") or os.path.join(ROOT, "tools", "player", "build_game.py")


def player_python():
    """Use the bundled interpreter when present, even when invoked externally."""
    return find_python()


def build_command(iso, jobs=None, force=False):
    cmd = [player_python(), "-I", "-X", "utf8", "-u", build_script(), "--game", P.id, "--iso", iso]
    if jobs:
        cmd += ["--jobs", str(int(jobs))]
    if force:
        cmd.append("--force")
    return cmd


class BuildProgress:
    """Reads the build script's lines. feed(line) -> kind: 'step', 'progress', 'result' or None.

    percent: 0..100 over the whole build; step: (k, n, name, text) of the running step; result: None while
    running, then 'ok' or the failure's reason word. eta(): seconds left, or None while it cannot be told."""

    def __init__(self, clock=time.monotonic):
        self.clock = clock
        self.started = clock()
        self.percent = 0
        self.text = ""
        self.step = None
        self.result = None
        self.reason = ""
        self._marks = [(self.started, 0.0)]     # (time, percent) samples for the remaining-time estimate

    def feed(self, line):
        line = line.rstrip("\r\n")
        m = RE_STEP.match(line)
        if m:
            k, n = int(m.group(1)), int(m.group(2))
            if 1 <= k <= n <= 99:
                self.step = (k, n, m.group(3), m.group(4).strip())
                self.text = m.group(4).strip()
                return "step"
            return None
        m = RE_PROGRESS.match(line)
        if m:
            value = min(100, int(m.group(1)))
            if value >= self.percent:           # the bar never runs backwards
                if value > self.percent:
                    self._marks.append((self.clock(), float(value)))
                    del self._marks[:-12]
                self.percent = value
            if m.group(2):
                self.text = m.group(2).strip()
            return "progress"
        m = RE_RESULT.match(line)
        if m:
            self.result = "ok" if m.group(1) == "OK" else "failed"
            self.reason = "" if m.group(1) == "OK" else (m.group(2) or "failed")
            return "result"
        return None

    def elapsed(self):
        return self.clock() - self.started

    def eta(self):
        """Seconds left from the speed of the last samples; None before 3 % or 5 s, and when it stands still."""
        if self.percent >= 100 or self.percent < 3 or self.elapsed() < 5 or len(self._marks) < 2:
            return None
        t0, p0 = self._marks[0]
        t1, p1 = self._marks[-1]
        if p1 <= p0 or t1 <= t0:
            return None
        recent = (t1 - t0) / (p1 - p0)                          # seconds per percent, recent
        overall = (t1 - self.started) / p1                      # seconds per percent, whole build
        left = (100 - self.percent) * (0.6 * recent + 0.4 * overall) - (self.clock() - t1)
        return max(0.0, left)


def build_outcome(code, progress=None, cancelled=False):
    """(kind, reason word) of a finished build: kind is 'ok', 'cancelled', 'wrong_disc', 'no_space' or 'failed'.
    The exit code decides; 'ok' also needs the build's two results on disk."""
    if cancelled:
        return "cancelled", "cancelled"
    kind = BUILD_EXIT.get(code, "failed")
    reason = (progress.reason if progress else "") or kind
    if kind == "ok" and progress and progress.result == "failed":
        return "failed", progress.reason or "failed"
    if kind == "ok" and not game_built():
        return "failed", "no_result"
    return kind, ("" if kind == "ok" else reason)


# ------------------------------------------------------------------ running the build
BUILD_MARK = os.path.join(LAUNCHER_LOG_DIR, "build_running.json")


def _kill_with_launcher(proc):
    """Put the build into a Windows job that ends with this process: a launcher that is killed, crashes or loses
    power mid-build never leaves a compiler running behind. Best effort; returns the job handle (kept open)."""
    if os.name != "nt":
        return None
    try:
        from ctypes import wintypes
        k = ctypes.WinDLL("kernel32", use_last_error=True)
        k.CreateJobObjectW.restype = wintypes.HANDLE
        k.CreateJobObjectW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR]
        k.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
        k.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
        job = k.CreateJobObjectW(None, None)
        if not job:
            return None
        info = (ctypes.c_ulonglong * 18)()          # JOBOBJECT_EXTENDED_LIMIT_INFORMATION, 144 bytes on x64
        ctypes.cast(info, ctypes.POINTER(ctypes.c_uint32))[4] = 0x2000      # LimitFlags = KILL_ON_JOB_CLOSE
        if not k.SetInformationJobObject(job, 9, info, ctypes.sizeof(info)) or \
                not k.AssignProcessToJobObject(job, wintypes.HANDLE(int(proc._handle))):
            k.CloseHandle(wintypes.HANDLE(job))
            return None
        return job
    except Exception:
        return None


def start_build(cmd):
    """Start the build script: output through a pipe, below normal priority (the PC stays usable), no window.
    A mark file names the process until build_ended(), so the next start can tell a build that was cut off."""
    os.makedirs(LAUNCHER_LOG_DIR, exist_ok=True)
    if active_build() or run_lock_holder():
        raise BlockingIOError("This folder is already in use.")
    env = dict(os.environ, PYTHONUTF8="1", PYTHONIOENCODING="utf-8")
    proc = subprocess.Popen(cmd, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, creationflags=NO_WINDOW | BELOW_NORMAL, env=env)
    proc._ps2l_job = _kill_with_launcher(proc)
    try:
        tmp = BUILD_MARK + ".tmp"
        with open(tmp, "w", encoding="ascii") as f:
            json.dump({"pid": proc.pid, "start": process_start(proc.pid) or 0, "launcher": os.getpid(),
                       "time": time.strftime("%Y-%m-%d %H:%M:%S")}, f)
        os.replace(tmp, BUILD_MARK)
    except OSError:
        pass
    return proc


def build_ended():
    for path in (BUILD_MARK, BUILD_MARK + ".tmp"):
        try:
            os.remove(path)
        except OSError:
            pass


def active_build():
    mark = read_json(BUILD_MARK)
    if not isinstance(mark, dict):
        return False
    pid, start = mark.get("pid"), mark.get("start")
    return (type(pid) is int and 0 < pid <= 0xffffffff and type(start) is int
            and start > 0 and process_start(pid) == start)


def interrupted_build():
    """Forget a stale marker. Only our job handle owns a build, never a PID from disk."""
    if active_build() or not (os.path.exists(BUILD_MARK) or os.path.exists(BUILD_MARK + ".tmp")):
        return None
    mark = read_json(BUILD_MARK)
    build_ended()
    return mark if isinstance(mark, dict) and mark else {"pid": 0}



def kill_tree(proc):
    if proc is None or proc.poll() is not None:
        return
    if getattr(proc, "_ps2l_job", None):
        from ctypes import wintypes
        if ctypes.windll.kernel32.TerminateJobObject(wintypes.HANDLE(proc._ps2l_job), 4):
            return
    try:
        subprocess.run(["taskkill", "/PID", str(proc.pid), "/T", "/F"], capture_output=True, creationflags=NO_WINDOW,
                       timeout=30, check=True)
    except (OSError, subprocess.SubprocessError):
        try:
            proc.kill()
        except OSError:
            pass


def forget_compiling():
    """For a game this launcher ended from outside, maybe in the middle of a compile. The renderer keeps the shaders it is
    working on in compiling.bin and takes a file left over for a crash of the graphics driver: the next start compiles
    one shader at a time, and a shader that was there twice is never used again."""
    try:
        os.remove(os.path.join(GAME_DIR, "graphics", "compiling.bin"))
    except OSError:
        pass


def close_build(proc):
    """Release the compiler job and pipe after the build thread has finished reading."""
    if proc is not None:
        if proc.stdout:
            proc.stdout.close()
        job = getattr(proc, "_ps2l_job", None)
        if job:
            from ctypes import wintypes
            proc._ps2l_job = None
            ctypes.windll.kernel32.CloseHandle(wintypes.HANDLE(job))
        build_ended()


# ------------------------------------------------------------------ one game at a time
def process_start(pid):
    """Creation time of a live process (100 ns ticks), or None when there is no such process."""
    if os.name != "nt":
        try:
            os.kill(int(pid), 0)
            return 0
        except (OSError, ValueError):
            return None
    try:
        k = ctypes.windll.kernel32
        h = k.OpenProcess(0x1000, False, int(pid))              # PROCESS_QUERY_LIMITED_INFORMATION
        if not h:
            return None
        try:
            code = ctypes.c_ulong()
            if not k.GetExitCodeProcess(h, ctypes.byref(code)) or code.value != 259:      # STILL_ACTIVE
                return None
            times = [ctypes.c_ulonglong() for _ in range(4)]
            if not k.GetProcessTimes(h, *[ctypes.byref(x) for x in times]):
                return 0
            return times[0].value
        finally:
            k.CloseHandle(h)
    except Exception:
        return None


def pid_alive(pid):
    return process_start(pid) is not None


def run_lock_holder():
    """Text of logs\\run.lock when the process that wrote it still runs, else ''. The lock names the process id
    and its start time, so a lock left by a crash or a power cut never blocks, even when Windows gave the same id
    to another program meanwhile."""
    try:
        with open(RUN_LOCK, "r", encoding="utf-8", errors="replace") as f:
            first = f.readline(256).strip()
    except OSError:
        return ""
    parts = first.split(" ")
    if len(parts) < 2 or not re.fullmatch(r"[0-9]{1,10}", parts[0]) or not re.fullmatch(r"[0-9]{1,20}", parts[1]):
        return ""
    if not 0 < int(parts[0]) <= 0xffffffff:
        return ""
    if int(parts[0]) == os.getpid():
        return ""
    started = process_start(int(parts[0]))
    if started is None or (started and int(parts[1]) and started != int(parts[1])):
        return ""
    return first


def take_run_lock(pid=None, what="play"):
    """Written for the game process `pid` (default: this process)."""
    pid = pid or os.getpid()
    try:
        os.makedirs(LOG_DIR, exist_ok=True)
        with open(RUN_LOCK, "w", encoding="ascii") as f:
            f.write("%d %d %s\n" % (pid, process_start(pid) or 0, what))
        return True
    except OSError:
        return False


def release_run_lock():
    try:
        os.remove(RUN_LOCK)
    except OSError:
        pass


# ------------------------------------------------------------------ the game
def game_env(s, base=None):
    """Environment for the player program with the player's options (notes/INTERFACES.md, prefix PS2G_)."""
    env = dict(os.environ if base is None else base)
    # A shell used for an online test must not turn offline play into a network session or a scripted match.
    for name in list(env):
        if name.startswith("PS2G_"):
            env.pop(name)
    s = clean_settings(dict(DEFAULTS, **{k: v for k, v in s.items() if k in DEFAULTS}))
    env["PS2G_INTERNAL_RES"] = s["resolution"]
    env["PS2G_FULLSCREEN"] = "1" if s["fullscreen"] else "0"
    env["PS2G_ASPECT"] = s["aspect"]
    env["PS2G_VSYNC"] = "1" if s["vsync"] else "0"
    env["PS2G_FILTER"] = s["filter"]
    env["PS2G_AA"] = "fxaa" if s["aa"] else "off"
    env["PS2G_RENDERER"] = s["renderer"]
    env["PS2G_VOLUME"] = str(s["volume"])
    env["PS2G_AUDIO_MUTE"] = "0" if s["sound"] else "1"
    env["PS2G_FPS"] = "1" if s["show_fps"] else "0"
    env["PS2G_UNLOCK_ALL"] = "1" if s["unlock_all"] else "0"
    env["PS2G_CONTROLS"] = CONTROLS_FILE
    if s["language"] in ("en", "de", "es", "fr", "pt-BR", "ja", "ko"):
        env["PS2G_LANG"] = s["language"]
    iso = effective_iso(s)
    if iso:
        env["PS2G_ISO"] = iso
    for name in ("PS2G_WINDOW_BACKGROUND",):            # tests: the game window never takes the focus
        if os.environ.get(name):
            env[name] = os.environ[name]
    return env


# What the game window says until its first picture (PS2G_LOADING_TEXT): before a match, at an offline start, and the
# small line below both. Here and not in the catalogs: the command line starts the game without the lobby's language.
LOADING = {
    "en": ("Loading the match...", "Starting the game...",
           "This can take up to a minute. Please keep this window open."),
    "de": ("Match wird geladen...", "Spiel wird gestartet...",
           "Das kann bis zu einer Minute dauern. Bitte lass dieses Fenster offen."),
    "es": ("Cargando el combate...", "Iniciando el juego...",
           "Puede tardar hasta un minuto. No cierres esta ventana."),
    "fr": ("Chargement du combat...", "Démarrage du jeu...",
           "Cela peut prendre jusqu’à une minute. Gardez cette fenêtre ouverte."),
    "pt-BR": ("Carregando a luta...", "Iniciando o jogo...",
              "Isso pode levar até um minuto. Mantenha esta janela aberta."),
    "ja": ("対戦を読み込んでいます...", "ゲームを起動しています...",
           "最大1分ほどかかることがあります。このウィンドウを閉じないでください。"),
    "ko": ("대전을 불러오는 중...", "게임을 시작하는 중...",
           "최대 1분 정도 걸릴 수 있습니다. 이 창을 닫지 마세요."),
}
# Windows' primary language ids -> ours (as the lobby client's i18n.system_language)
WINDOWS_LANGUAGES = {0x07: "de", 0x0A: "es", 0x0C: "fr", 0x16: "pt-BR", 0x11: "ja", 0x12: "ko"}


def player_language(s):
    if s.get("language") in LOADING:
        return s["language"]
    try:
        return WINDOWS_LANGUAGES.get(ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3FF, "en")
    except (AttributeError, OSError):
        return "en"


def loading_text(s, match):
    big_match, big_start, small = LOADING[player_language(s)]
    return (big_match if match else big_start) + "\n" + small


def play_problems(s):
    """List of (kind, sentence) that stop Play (empty = ready); the first one is the main reason.
    kinds: 'folder' (the release folder is incomplete), 'build', 'rebuild' (after an update), 'disc'."""
    out = []
    if not find_runtime(s)[0]:
        out.append(("folder", "The game program is missing from this folder. Extract the whole release zip again."))
    if not game_built():
        if game_outdated():
            out.append(("rebuild", "This version needs the game built once more. Press BUILD GAME."))
        else:
            out.append(("build", "The game is not built yet. Choose your disc image and press BUILD GAME."))
    if not effective_iso(s):
        saved = s.get("iso") or ""
        out.append(("disc", "Your disc image is needed while you play"
                    + (" (not found any more: %s)." % saved if saved else ".")))
    return out


def tail_lines(path, n=25):
    try:
        with open(path, "rb") as f:
            f.seek(0, os.SEEK_END)
            size = f.tell()
            f.seek(max(0, size - 64 * 1024))
            data = f.read().decode("utf-8", "replace")
        return [line.rstrip() for line in data.splitlines() if line.strip()][-n:]
    except OSError:
        return []


def open_run_log():
    """Keep one previous run, for a report made after trying again."""
    os.makedirs(LAUNCHER_LOG_DIR, exist_ok=True)
    if os.path.isfile(LAST_RUN_LOG):
        try:
            os.replace(LAST_RUN_LOG, PREVIOUS_RUN_LOG)
        except OSError:
            pass
    return open(LAST_RUN_LOG, "wb")


# The player program's own exit codes (notes/INTERFACES.md) and what the launcher says about them.
EXIT_NOTES = {0: "closed normally", 6: "the game stopped responding and was closed",
              7: "the game window was closed during an online match", 13: "no usable graphics were found"}


def exit_note(code32, stopped=False):
    if stopped:
        return "stopped from the launcher"
    return EXIT_NOTES.get(code32, "ended with error code 0x%08X" % code32)


FIRST_PICTURE = b"[video] first picture"           # player/video.cpp


class GameRun:
    """One start of the game: process, log file, exit handling. wait() runs in a thread of the caller."""

    def __init__(self, s):
        self.s = s
        self.proc = None
        self.log = None
        self.started = 0.0
        self.stopped_by_user = False
        self._loading = True
        self.exe, self.exe_why = find_runtime(s)

    def command(self):
        return [self.exe, "--root", ROOT, "--game", P.id]

    def environment(self):
        return game_env(self.s)

    def start(self, extra_env=None, flags=0):
        if active_build() or run_lock_holder():
            raise BlockingIOError("This folder is already in use.")
        os.makedirs(SAVE_DIR, exist_ok=True)
        env = self.environment()
        if extra_env:
            env.update(extra_env)
        env.setdefault("PS2G_LOADING_TEXT",
                       loading_text(self.s, any(env.get(k) for k in ("PS2G_NET", "PS2G_FIGHT", "PS2G_CTL_DIR"))))
        self.log = open_run_log()
        head = ("%s launcher start %s\nexe: %s (%s)\nres %s renderer %s aspect %s fullscreen %s mute %s\n----\n"
                % (P.name, time.strftime("%Y-%m-%d %H:%M:%S"), self.exe, self.exe_why, env["PS2G_INTERNAL_RES"],
                   env["PS2G_RENDERER"], env["PS2G_ASPECT"], env["PS2G_FULLSCREEN"], env["PS2G_AUDIO_MUTE"]))
        self.log.write(head.encode("utf-8", "replace"))
        self.log.flush()
        self.started = time.time()
        if os.environ.get("PS2G_WINDOW_BACKGROUND") == "1":
            flags |= BELOW_NORMAL
        try:
            self.proc = subprocess.Popen(self.command(), cwd=ROOT, env=env, stdout=self.log,
                                         stderr=subprocess.STDOUT, creationflags=NO_WINDOW | flags)
        except OSError:
            self.log.close()
            raise
        take_run_lock(self.proc.pid)
        return self

    def running(self):
        return self.proc is not None and self.proc.poll() is None

    def loading(self):
        """True until the game shows its first picture: the player program writes a line about it into the log.
        After two minutes the answer is no, whatever the log says."""
        if self._loading:
            try:
                with open(LAST_RUN_LOG, "rb") as f:
                    self._loading = FIRST_PICTURE not in f.read(4 << 20)
            except OSError:
                pass
            if time.time() - self.started > 120:
                self._loading = False
        return self._loading

    def stop(self):
        self.stopped_by_user = True
        if self.running():
            kill_tree(self.proc)
            self.gone()

    def gone(self):
        """After this launcher ended it: its files are closed only once the process is really gone."""
        try:
            self.proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            return
        forget_compiling()

    def wait(self):
        """Blocks until the game ends; returns the record stored in settings['last_run']."""
        code = self.proc.wait()
        secs = time.time() - self.started
        try:
            self.log.close()
        except OSError:
            pass
        release_run_lock()
        code32 = code & 0xFFFFFFFF
        crashed = (not self.stopped_by_user) and code32 not in (0, 7)
        return {"time": time.strftime("%Y-%m-%d %H:%M:%S"), "seconds": round(secs, 1), "exit": code32,
                "ok": not crashed, "log": LAST_RUN_LOG, "note": exit_note(code32, self.stopped_by_user)}


def version_info(s=None):
    """{'version': the release's version or 'dev', 'build_id': the online build id of the built game, or ''}.
    Both players need the same two."""
    version = _manifest.get("version") if IS_RELEASE else None
    return {"version": version if isinstance(version, str) and version else "dev", "build_id": build_id()}


# ------------------------------------------------------------------ window picture (PrintWindow -> PNG)
def capture_window(hwnd, path, flags=2):
    """Saves the window (also when covered) as PNG with PrintWindow. Returns (w, h). flags 2 = with the parts the
    desktop compositor draws; 0 on a desktop without one (the window tests' hidden desktop)."""
    check_output_path(path)
    user32, gdi32 = ctypes.windll.user32, ctypes.windll.gdi32

    class RECT(ctypes.Structure):
        _fields_ = [("l", ctypes.c_long), ("t", ctypes.c_long), ("r", ctypes.c_long), ("b", ctypes.c_long)]

    class BIH(ctypes.Structure):
        _fields_ = [("biSize", ctypes.c_uint32), ("biWidth", ctypes.c_int32), ("biHeight", ctypes.c_int32),
                    ("biPlanes", ctypes.c_uint16), ("biBitCount", ctypes.c_uint16), ("biCompression", ctypes.c_uint32),
                    ("biSizeImage", ctypes.c_uint32), ("biXPelsPerMeter", ctypes.c_int32),
                    ("biYPelsPerMeter", ctypes.c_int32), ("biClrUsed", ctypes.c_uint32),
                    ("biClrImportant", ctypes.c_uint32)]

    for fn in (user32.GetWindowDC, gdi32.CreateCompatibleDC, gdi32.CreateCompatibleBitmap):
        fn.restype = ctypes.c_void_p
    hwnd = ctypes.c_void_p(hwnd)
    rc = RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rc))
    w, h = rc.r - rc.l, rc.b - rc.t
    hdc = ctypes.c_void_p(user32.GetWindowDC(hwnd))
    mdc = ctypes.c_void_p(gdi32.CreateCompatibleDC(hdc))
    bmp = ctypes.c_void_p(gdi32.CreateCompatibleBitmap(hdc, w, h))
    gdi32.SelectObject(mdc, bmp)
    user32.PrintWindow(hwnd, mdc, flags)
    bih = BIH(ctypes.sizeof(BIH), w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mdc, bmp, 0, h, buf, ctypes.byref(bih), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mdc)
    user32.ReleaseDC(hwnd, hdc)
    raw = bytearray()
    row = w * 4
    data = buf.raw
    for y in range(h):
        raw.append(0)
        line = data[y * row:(y + 1) * row]
        rgb = bytearray(w * 3)               # BGRA -> RGB
        rgb[0::3], rgb[1::3], rgb[2::3] = line[2::4], line[1::4], line[0::4]
        raw += rgb

    def chunk(tag, body):
        c = tag + body
        return len(body).to_bytes(4, "big") + c + (zlib.crc32(c) & 0xFFFFFFFF).to_bytes(4, "big")

    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", w.to_bytes(4, "big") + h.to_bytes(4, "big") + b"\x08\x02\x00\x00\x00")
           + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)
    return w, h


def check_output_path(path):
    """Under RecompLauncher every export (a picture, a saved problem report) stays in this install or its data
    folder."""
    if not RECOMPLAUNCHER or inside_root(path):
        return
    data = os.path.normcase(os.path.realpath(os.environ.get("RECOMPLAUNCHER_DATA") or ROOT))
    try:
        if os.path.commonpath((data, os.path.normcase(os.path.realpath(path)))) == data:
            return
    except ValueError:   # another drive
        pass
    raise ValueError("Choose a file inside the game's folder or its RecompLauncher data folder.")


def configure_recomplauncher():
    """Keep both launcher entry points and the tools they start in this install or its data folder."""
    data = os.path.abspath(os.environ.get("RECOMPLAUNCHER_DATA") or ROOT)
    cache = os.path.join(data, "cache")
    temp = os.environ.get("TEMP")
    if not temp or not inside_root(temp):
        temp = os.path.join(cache, "tmp")
    profile = os.path.join(cache, "profile")
    paths = dict(APPDATA=os.path.join(profile, "Roaming"), LOCALAPPDATA=os.path.join(profile, "Local"),
                 HOME=profile, USERPROFILE=profile, TEMP=temp, TMP=temp, TMPDIR=temp)
    for path in set(paths.values()):
        os.makedirs(path, exist_ok=True)
    os.environ.update(paths)
    if os.name == "nt":
        os.environ["HOMEDRIVE"], os.environ["HOMEPATH"] = os.path.splitdrive(profile)
    # A development shell must not send the build or the game to another tree.
    for name in ("PS2L_RUNTIME", "PS2L_BUILD_SCRIPT", "PS2L_LOBBY_PATH"):
        os.environ.pop(name, None)


if RECOMPLAUNCHER:
    configure_recomplauncher()
