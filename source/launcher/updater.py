# SPDX-License-Identifier: MIT
"""Signed standalone releases. The swap worker also runs from a private recovery copy.

All network activity requires a player click: the launcher never looks for an update by itself. It only says so
when the lobby refuses this version or everybody there plays another one (hint()). An interrupted swap leaves plan.json
in place. Both entry points then use the untouched recovery Python, even if the
installed interpreter is between renames. The exe is replaced atomically.
Made from the Tekken 4 Online launcher's updater. Where releases are, which file to take and the keys that sign
them come from games/<id>/profile.json ("release"); updates stay off until that names an enabled repository with
its id and a public key.
"""
import errno
import hashlib
import http.client
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IS_WIN = os.name == "nt"


def _object(path):
    try:
        data = json.loads(Path(path).read_text("utf-8-sig"))
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError, RecursionError):
        return {}


def _profile(root=ROOT):
    """The game's profile, read here without any import: this file also runs as the recovery copy in WORK."""
    games = Path(root) / "games"
    wanted = os.environ.get("PS2L_GAME") or _object(Path(root) / "release.json").get("game")
    try:
        found = sorted(p.name for p in games.iterdir() if (p / "profile.json").is_file())
    except OSError:
        found = []
    if wanted not in found:
        wanted = found[0] if len(found) == 1 else ("t5ps2" if "t5ps2" in found else (found[0] if found else ""))
    return _object(games / wanted / "profile.json") if wanted else {}


def _text(value):
    return value if isinstance(value, str) else ""


_P = _profile()
_R = _P.get("release") if isinstance(_P.get("release"), dict) else {}
GAME_ID = _text(_P.get("id")) or "ps2"
GAME_NAME = _text(_P.get("name")) or "The game"
OWNER, REPO_NAME = _text(_R.get("owner")), _text(_R.get("repo"))
REPO_ID = _text(_R.get("repo_id"))
API = f"https://api.github.com/repos/{OWNER}/{REPO_NAME}/releases"
RELEASE_PUBLIC_KEYS = tuple(k for k in (_R.get("public_keys") or ()) if isinstance(k, str)
                            and re.fullmatch("[0-9a-f]{64}", k))
ASSET = _text(_R.get("asset"))
# Off until the profile names a release repository, its numeric id, the file to take and a key that signs it.
CONFIGURED = bool(_R.get("enabled") is True and re.fullmatch(r"[A-Za-z0-9-]{1,39}", OWNER)
                  and re.fullmatch(r"[A-Za-z0-9._-]{1,100}", REPO_NAME) and re.fullmatch(r"[0-9]{1,20}", REPO_ID)
                  and RELEASE_PUBLIC_KEYS and "{version}" in ASSET
                  and re.fullmatch(r"[A-Za-z0-9._{}-]{1,120}\.zip", ASSET))
TIMEOUT = 15
MAX_SIG = 4096
MAX_SUMS = 64 * 1024
MAX_ZIP = 1_500_000_000
MAX_UNPACKED = 5_000_000_000
SPACE_FACTOR = 5
DOWNLOAD_RETRY_DELAYS = (2, 5)
WORK = ".ps2-update"
CATALOG = "update_languages.json"
REQUIRED = ("python/pythonw.exe", "launcher/ps2_launcher.pyw", "launcher/updater.py",
            "launcher/release_sig.py", "launcher/gameprofile.py", "lobby/ps2lobby/__init__.py",
            f"games/{GAME_ID}/profile.json")
# What belongs to the player and is never replaced: the built game, saves and controls, logs, settings.
_PROTECTED = {"save", "game", "logs", "disc", "settings.json", WORK}
ASSET_HOSTS = ("objects.githubusercontent.com", "release-assets.githubusercontent.com")
RE_ASSET_PATH = re.compile(r"^/github-production-release-asset(?:-[0-9a-z]+)?/(\d+)/[^/]+$")

RE_BAD_CHARS = re.compile(r'[<>:"|?*\x00-\x1f\\]')
_WIN_DEVICES = frozenset(["CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"] + [f"COM{i}" for i in range(10)]
                         + [f"LPT{i}" for i in range(10)] + ["COM¹", "COM²", "COM³", "LPT¹", "LPT²", "LPT³"])


class UpdateError(Exception):
    """A plain sentence for the player; nothing was changed."""


class Cancelled(UpdateError):
    pass


class NotVerified(UpdateError):
    """The files are not what the release's signature says."""


class NoSpace(UpdateError):
    pass


def is_disk_full(error):
    return isinstance(error, OSError) and (error.errno == errno.ENOSPC or getattr(error, "winerror", 0) in (39, 112))


RE_VERSION = re.compile(r"^[vV]?(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z]+(?:\.[0-9A-Za-z]+)*))?(?:\+[0-9A-Za-z.-]+)?$")


def _natural(s):
    return tuple((0, int(p), "") if p.isdigit() else (1, 0, p.lower()) for p in re.findall(r"\d+|\D+", s))


def version_key(v):
    """Sort key of a version (SemVer order; 1.0.0-preview < 1.0.0-rc2 < 1.0.0-rc10 < 1.0.0), or None."""
    m = RE_VERSION.match(str(v or "").strip())
    if not m:
        return None
    core = tuple(int(x) for x in m.group(1, 2, 3))
    if m.group(4) is None:
        return core, (1,)                     # a release sorts after all its pre-releases
    ids = tuple((0, int(p), ()) if p.isdigit() else (1, 0, _natural(p)) for p in m.group(4).split("."))
    return core, (0, ids)


def is_newer(remote, local):
    """True when `remote` is a later version than `local`. A development checkout ("dev") or an
    unreadable version is never offered anything."""
    r, l_ = version_key(remote), version_key(local)
    return bool(r and l_ and r > l_)


def local_version(root=ROOT):
    try:
        with open(os.path.join(root, "release.json"), encoding="utf-8") as f:
            return str(json.load(f).get("version") or "dev")
    except (OSError, ValueError, AttributeError):
        return "dev"


def url_allowed(url, kind="download"):
    """kind 'api': GitHub's REST API for this repository. 'download': this repository's release
    files on github.com and GitHub's file storage for this repository's ID. 'page': this
    repository's pages on github.com (opened in the browser). https only, no user name, no port."""
    try:
        u = urllib.parse.urlsplit(str(url))
        port = u.port
    except ValueError:
        return False
    if u.scheme != "https" or u.username is not None or u.password is not None or port not in (None, 443):
        return False
    host = (u.hostname or "").lower().rstrip(".")
    path = urllib.parse.unquote(u.path)
    if "\\" in path or any(p in (".", "..") for p in path.split("/")):
        return False
    repo = f"/{OWNER}/{REPO_NAME}/".lower()
    if kind == "api":
        return host == "api.github.com" and path.lower().startswith("/repos" + repo)
    if kind == "page":
        return host == "github.com" and (path.lower() + "/").startswith(repo)
    if kind == "download":
        if host == "github.com":
            return path.lower().startswith(repo + "releases/download/")
        if host in ASSET_HOSTS:
            m = RE_ASSET_PATH.match(path)
            return bool(m and m.group(1) == REPO_ID)
    return False


def _host(url):
    try:
        return urllib.parse.urlsplit(url).hostname or url
    except ValueError:
        return url


class _CheckedRedirects(urllib.request.HTTPRedirectHandler):
    """Follow a redirect only to an allowed URL (https, this repository's files)."""
    max_redirections = 5

    def __init__(self, kind):
        super().__init__()
        self.kind = kind

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        newurl = urllib.parse.urljoin(req.full_url, newurl)
        if not url_allowed(newurl, self.kind):
            raise UpdateError(f"The download was sent to {_host(newurl)}, which is not GitHub's storage for "
                              "this project. Nothing was changed.")
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def user_agent():
    return f"{GAME_ID}-launcher/{local_version()}"


def open_url(url, headers=None, kind="download", timeout=TIMEOUT):
    """urlopen for allowed URLs only, redirects checked. Raises UpdateError, urllib errors, OSError."""
    if not url_allowed(url, kind):
        raise UpdateError(f"Refused to download from {_host(url)}: not this project's GitHub releases.")
    req = urllib.request.Request(url, headers={"User-Agent": user_agent(), **(headers or {})})
    r = urllib.request.build_opener(_CheckedRedirects(kind)).open(req, timeout=timeout)
    if not url_allowed(r.geturl(), kind):         # belt and braces: where the bytes really came from
        r.close()
        raise UpdateError(f"The download came from {_host(r.geturl())}. Nothing was changed.")
    return r


def is_transient_download_error(error):
    """Retry timeouts, resets, aborts and incomplete reads, including urllib's wrapper."""
    if isinstance(error, (urllib.error.HTTPError, UpdateError)):
        return False
    if isinstance(error, urllib.error.URLError):
        return is_transient_download_error(error.reason)
    return (isinstance(error, (TimeoutError, ConnectionResetError, ConnectionAbortedError,
                              http.client.IncompleteRead))
            or isinstance(error, OSError) and (
                getattr(error, "winerror", None) in (10060, 10054, 10053)
                or error.errno in (10060, 10054, 10053)))


def wait_download_retry(delay, cancel=None):
    """Replaceable retry wait, waking immediately when the player cancels."""
    if cancel is not None:
        if cancel.wait(delay):
            raise Cancelled("Cancelled.")
    else:
        time.sleep(delay)


def download(url, dest, opener=None, max_bytes=MAX_ZIP, expect_size=None, progress=None, cancel=None,
             retry=None):
    """Stream url to dest; return SHA-256, calling retry() before each transient retry wait."""
    opener = opener or open_url
    tmp = dest + ".part"
    reported = 0
    for attempt in range(len(DOWNLOAD_RETRY_DELAYS) + 1):
        h = hashlib.sha256()
        n = 0
        try:
            if cancel is not None and cancel.is_set():
                raise Cancelled("Cancelled.")
            with opener(url, {"Accept": "application/octet-stream"}, "download", timeout=60) as r, open(tmp, "wb") as f:
                total = expect_size or int(r.headers.get("Content-Length") or 0)
                if total > max_bytes:
                    raise UpdateError("The download is far bigger than a release should be. Nothing was changed.")
                while True:
                    if cancel is not None and cancel.is_set():
                        raise Cancelled("Cancelled.")
                    b = r.read(1 << 18)
                    if not b:
                        break
                    n += len(b)
                    if n > max_bytes:
                        raise UpdateError("The download is far bigger than a release should be. Nothing was changed.")
                    h.update(b)
                    f.write(b)
                    if progress:
                        # A restarted transfer must catch up before the bar moves again.
                        reported = max(reported, n)
                        progress(reported, total)
            if cancel is not None and cancel.is_set():
                raise Cancelled("Cancelled.")
            if total and n < total:
                # read(amt) can return clean EOF without raising IncompleteRead.
                raise http.client.IncompleteRead(b"", total - n)
            if total and n > total:
                raise UpdateError("The download is far bigger than a release should be. Nothing was changed.")
            os.replace(tmp, dest)
            return h.hexdigest()
        except BaseException as error:
            try:
                os.remove(tmp)
            except OSError:
                pass
            if cancel is not None and cancel.is_set():
                raise Cancelled("Cancelled.") from None
            if not is_transient_download_error(error):
                raise
            if attempt == len(DOWNLOAD_RETRY_DELAYS):
                raise UpdateError("Download interrupted.") from error
            if retry:
                retry()
            wait_download_retry(DOWNLOAD_RETRY_DELAYS[attempt], cancel)


def parse_sums(text, name):
    """SHA-256 for `name` from a SHA256SUMS text ('<hex>  <name>' or '<hex> *<name>'), or None."""
    for line in str(text).splitlines():
        m = re.match(r"^([0-9a-fA-F]{64})\s+\*?(.+?)\s*$", line)
        if m and m.group(2) == name:
            return m.group(1).lower()
    return None


def _member_problem(name, top):
    if not name or "\\" in name or name.startswith("/") or RE_BAD_CHARS.search(name.replace("/", "")):
        return "not a plain relative path"
    parts = name.rstrip("/").split("/")
    if any(p in ("", ".", "..") for p in parts):
        return "'.', '..' or an empty part"
    for p in parts:
        # Windows drops trailing dots and spaces ("native." is "native") and opens devices for these names
        if p != p.rstrip(". ") or p.split(".", 1)[0].rstrip(" ").upper() in _WIN_DEVICES:
            return "a name Windows does not keep as written"
    if parts[0] != top:
        return f"outside the folder {top}"
    if len(parts) > 1 and parts[1].lower() in _PROTECTED:
        return "named like the player's own files"
    return None


def _long(path):
    """The same path without Windows' limit of 260 characters: the work folder makes the longest names longer."""
    path = os.path.abspath(path)
    return "\\\\?\\" + path if IS_WIN and not path.startswith("\\\\") else path


def unpack(zip_path, dest, version, progress=None, cancel=None):
    """Unpack the release zip into dest after checking every path; returns the single package root."""
    dest = os.path.abspath(dest)
    try:
        zf = zipfile.ZipFile(zip_path)
    except (OSError, zipfile.BadZipFile) as e:
        raise NotVerified(f"The download is not a readable zip ({e}). Nothing was changed.")
    with zf:
        infos = zf.infolist()
        top = infos[0].filename.split("/")[0] if infos else ""
        total = 0
        for i in infos:
            why = _member_problem(i.filename, top)
            if i.filename.lower().startswith(top.lower()+"/launcher/settings.json"):
                why = "launcher settings"
            if why is None and (i.external_attr >> 16) & 0o170000 == 0o120000:
                why = "a symbolic link"
            if why:
                raise NotVerified(f"The download contains an unexpected path ({i.filename!r}: {why}). "
                                  "Nothing was changed.")
            total += i.file_size
        if total > MAX_UNPACKED:
            raise UpdateError("The download unpacks to far more than a release should. Nothing was changed.")
        done = 0
        for i in infos:
            if cancel is not None and cancel.is_set():
                raise Cancelled("Cancelled.")
            target = os.path.abspath(os.path.join(dest, *i.filename.rstrip("/").split("/")))
            if not target.startswith(dest + os.sep):
                raise UpdateError(f"The download contains an unexpected path ({i.filename!r}). Nothing was changed.")
            if i.is_dir():
                os.makedirs(_long(target), exist_ok=True)
                continue
            os.makedirs(_long(os.path.dirname(target)), exist_ok=True)
            try:
                with zf.open(i) as src, open(_long(target), "wb") as dst:
                    shutil.copyfileobj(src, dst, 1 << 20)
            except zipfile.BadZipFile as e:
                raise NotVerified(f"The download is damaged ({e}). Nothing was changed.")
            done += i.file_size
            if progress:
                progress(done, total)


    new = Path(dest) / top
    if not top or not complete(new, version):
        raise NotVerified("Incomplete or mismatched standalone release.")
    return new


def processes_under(dirs, exclude=()):
    """[(pid, exe path)] of the processes whose program lies in one of dirs (Windows; else [])."""
    if not IS_WIN:
        return []
    import ctypes
    from ctypes import wintypes
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)

    class PE(ctypes.Structure):
        _fields_ = [("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD), ("pid", wintypes.DWORD),
                    ("heap", ctypes.c_size_t), ("module", wintypes.DWORD), ("threads", wintypes.DWORD),
                    ("ppid", wintypes.DWORD), ("prio", ctypes.c_long), ("flags", wintypes.DWORD),
                    ("exe", ctypes.c_wchar * 260)]
    k32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
    k32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
    k32.Process32FirstW.argtypes = k32.Process32NextW.argtypes = [wintypes.HANDLE, ctypes.POINTER(PE)]
    k32.OpenProcess.restype = wintypes.HANDLE
    k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    k32.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR,
                                               ctypes.POINTER(wintypes.DWORD)]
    k32.CloseHandle.argtypes = [wintypes.HANDLE]
    prefixes = [os.path.normcase(os.path.abspath(d)).rstrip("\\/") + os.sep for d in dirs if d]
    snap = k32.CreateToolhelp32Snapshot(2, 0)              # TH32CS_SNAPPROCESS
    if not snap or snap == ctypes.c_void_p(-1).value:
        return []
    found = []
    try:
        pe = PE()
        pe.dwSize = ctypes.sizeof(PE)
        ok = k32.Process32FirstW(snap, ctypes.byref(pe))
        while ok:
            pid = pe.pid
            if pid and pid not in exclude:
                h = k32.OpenProcess(0x1000, False, pid)    # PROCESS_QUERY_LIMITED_INFORMATION
                if h:
                    buf = ctypes.create_unicode_buffer(32768)
                    n = wintypes.DWORD(32768)
                    if k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n)):
                        p = os.path.normcase(buf.value)
                        if any(p.startswith(x) for x in prefixes):
                            found.append((pid, buf.value))
                    k32.CloseHandle(h)
            ok = k32.Process32NextW(snap, ctypes.byref(pe))
    finally:
        k32.CloseHandle(snap)
    return found


def wait_for_exit(pid, timeout):
    """True once process pid has ended (or cannot be seen), False after timeout seconds."""
    if not pid:
        return True
    if IS_WIN:
        import ctypes
        from ctypes import wintypes
        k32 = ctypes.WinDLL("kernel32", use_last_error=True)
        k32.OpenProcess.restype = wintypes.HANDLE
        k32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
        k32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        k32.CloseHandle.argtypes = [wintypes.HANDLE]
        h = k32.OpenProcess(0x00100000, False, int(pid))        # SYNCHRONIZE
        if not h:
            return True
        try:
            return k32.WaitForSingleObject(h, int(timeout * 1000)) == 0
        finally:
            k32.CloseHandle(h)
    end = time.time() + timeout
    while time.time() < end:
        try:
            os.kill(int(pid), 0)
        except OSError:
            return True
        time.sleep(0.2)
    return False


def standalone(root=ROOT):
    try:
        info = json.loads((Path(root) / "release.json").read_text("utf-8"))
        return info.get("package") == "standalone" and version_key(info.get("version")) is not None
    except (OSError, ValueError, AttributeError):
        return False


def enabled(root=ROOT):
    return (CONFIGURED and os.environ.get("RECOMPLAUNCHER") != "1"
            and not (Path(root) / "openrecomp-release.json").exists() and standalone(root))


def start_file(root=ROOT):
    """The file a player double-clicks, as the package in root names it. Never taken from this version's profile: a
    later version may start in another way (0.1.0-beta.1 asked for its own .exe and refused such a package)."""
    exe = _object(Path(root) / "games" / GAME_ID / "profile.json").get("exe")
    name = _text(exe.get("launcher")) if isinstance(exe, dict) else ""
    return name if name and not RE_BAD_CHARS.search(name) and "/" not in name else GAME_NAME + ".exe"


def drop_old_start(root=ROOT):
    """Take away the start program of an older version (exe.removed in the profile: name -> SHA-256).

    An update by OpenRecomp-FGC or RecompLauncher leaves it in the folder, where a virus scanner may wrongly report it
    again. Only the very file we released goes; nothing else is touched."""
    exe = _object(Path(root) / "games" / GAME_ID / "profile.json").get("exe")
    removed = exe.get("removed") if isinstance(exe, dict) else None
    for name, digest in removed.items() if isinstance(removed, dict) else ():
        if RE_BAD_CHARS.search(name) or "/" in name or name == start_file(root):
            continue
        path = Path(root) / name
        try:
            if path.is_file() and hashlib.sha256(path.read_bytes()).hexdigest() == digest:
                path.unlink()
        except OSError:
            pass                        # held by a scanner: next time


def complete(root, version):
    root = Path(root)
    return (standalone(root) and local_version(root) == version
            and all((root / name).is_file() for name in (start_file(root),) + REQUIRED))


def asset_name(version):
    return ASSET.replace("{version}", version)


def parse_release(data):
    """A finished release or None. A pre-release is still being tested: it is offered once it is promoted.
    Only the tag determines the version."""
    tag = str(data.get("tag_name", ""))
    version = tag[1:] if tag.startswith("v") else tag
    if data.get("draft") or data.get("prerelease") or not version_key(version) or version[:1].lower() == "v":
        return None
    assets = {a.get("name"): a for a in data.get("assets", [])}
    if asset_name(version) not in assets:
        return None
    return dict(version=version, assets=assets)


def check_latest(root=ROOT, opener=None):
    if not enabled(root):
        return None
    with (opener or open_url)(API, kind="api") as response:
        data = json.loads(response.read(8 << 20))
    current = local_version(root)
    releases = [r for r in map(parse_release, data) if r and is_newer(r["version"], current)]
    return max(releases, key=lambda r: version_key(r["version"]), default=None)


_work_lock = threading.Lock()       # one thread at a time fills or removes WORK


def prepare_update(release, root=ROOT, opener=None, progress=None, cancel=None):
    """Download and verify before writing any file outside WORK."""
    with _work_lock:
        return _prepare(release, root, opener, progress, cancel)


def _prepare(release, root, opener, progress, cancel):
    import release_sig
    root = Path(root)
    work = root / WORK
    version = release["version"]
    if not enabled(root) or not is_newer(version, local_version(root)) or not re.fullmatch(
            r"[0-9][0-9A-Za-z.+-]*", version):
        raise UpdateError("Update disabled or version not newer.")
    if (work / "plan.json").exists():
        raise UpdateError("Another update is in progress.")
    if work.exists():
        if not _ours(work):
            raise UpdateError("Update folder busy.")
        _clear(work)
    size = release["assets"][asset_name(version)].get("size")
    if isinstance(size, int) and shutil.disk_usage(root).free < SPACE_FACTOR * size:
        raise NoSpace("The disk is too full.")      # the zip, its files and the previous version
    work.mkdir()
    (work / "owned").touch()

    def fetch(name, limit, report=None):
        asset = release["assets"].get(name, {})
        url = asset.get("browser_download_url", "")
        if not url_allowed(url):
            raise UpdateError("Missing or untrusted release asset.")
        digest = download(url, str(work / name), opener, limit, asset.get("size"), report, cancel)
        if asset.get("digest") and asset["digest"] != "sha256:" + digest:
            raise NotVerified("Release digest mismatch.")
        return digest

    fetch("SHA256SUMS", MAX_SUMS)
    fetch("SHA256SUMS.sig", MAX_SIG)
    sums = (work / "SHA256SUMS").read_bytes()
    try:
        release_sig.check_sig_file((work / "SHA256SUMS.sig").read_bytes(), version, sums, RELEASE_PUBLIC_KEYS)
    except ValueError as exc:
        raise NotVerified("Release signature failed.") from exc
    name = asset_name(version)
    expected = parse_sums(sums.decode("utf-8"), name)
    if not expected or fetch(name, MAX_ZIP, progress) != expected:
        raise NotVerified("Release checksum failed.")
    staged = unpack(work / name, work / "extract", version, cancel=cancel)
    (work / name).unlink()
    staged.rename(work / "new")
    shutil.copytree(root / "python", work / "python", ignore=shutil.ignore_patterns("__pycache__"))
    for name in ("updater.py", CATALOG):
        shutil.copyfile(root / "launcher" / name, work / name)
    return version


def _ours(work):
    """WORK with our marker. An empty one is ours too: the PC went off just before the marker was written or
    just after it was removed."""
    return (work / "owned").is_file() or (work.is_dir() and not any(work.iterdir()))


def _clear(work):
    """Remove WORK. Its marker goes last: a removal that is cut off is finished the next time."""
    for path in list(work.iterdir()):
        if path.name != "owned":
            shutil.rmtree(_long(path)) if path.is_dir() else path.unlink()
    (work / "owned").unlink(missing_ok=True)
    work.rmdir()


def tidy(root=ROOT):
    """Remove what a finished or abandoned update left (the previous version, a cut download)."""
    drop_old_start(root)
    work = Path(root) / WORK
    if not _work_lock.acquire(blocking=False):
        return
    try:
        if (_ours(work) and not (work / "plan.json").exists() and not _worker_runs(root)
                and not processes_under([work])):
            _clear(work)
    except OSError:
        pass                            # next time
    finally:
        _work_lock.release()


def _move(src, dst, seconds=8):
    """os.replace that waits for a virus scan or a program that is just closing."""
    end = time.monotonic() + seconds
    while True:
        try:
            return os.replace(src, dst)
        except PermissionError:
            if time.monotonic() > end:
                raise
            time.sleep(.2)


def begin(root, version):
    """Publish an immutable journal before the first rename. Keep launcher settings in place."""
    work = root / WORK
    new = work / "new"
    if not enabled(root) or not is_newer(version, local_version(root)) or not complete(new, version):
        raise UpdateError("Invalid staged version.")
    old = work / "old"
    (old / "launcher").mkdir(parents=True)
    names = [p.name for p in new.iterdir() if p.name != "launcher"]
    names += ["launcher/" + p.name for p in (new / "launcher").iterdir()]
    entries = []
    for name in sorted(names):
        dst = root / name
        if name.lower() in _PROTECTED or name.lower().startswith("launcher/settings.json"):
            raise UpdateError("Player files cannot be replaced.")
        if dst.is_symlink() or (dst.exists() and dst.is_dir() != (new / name).is_dir()):
            raise UpdateError("Unexpected program path.")
        if dst.is_file():
            # Neither a running stub nor a second start may find a missing exe or cmd.
            shutil.copy2(dst, old / name)
        entries.append([name, dst.exists()])
    tmp = work / "journal.tmp"
    with open(tmp, "w", encoding="utf-8") as stream:
        json.dump(entries, stream)
        stream.flush()
        os.fsync(stream.fileno())       # on the disk before the first move: a power cut must not leave it empty
    tmp.replace(work / "plan.json")
    return entries


def swap(root, version):
    work = root / WORK
    for name, existed in begin(root, version):
        if existed and (root / name).is_dir():
            _move(root / name, work / "old" / name)
        _move(work / "new" / name, root / name)
    if not complete(root, version):
        raise UpdateError("Incomplete new installation.")


def recover(root):
    """Idempotent, including an interruption during rollback itself. True when the previous version was put back."""
    work = root / WORK
    plan = work / "plan.json"
    if not plan.exists():
        return False
    undo = not (work / "started").exists()
    if undo:
        for name, existed in reversed(json.loads(plan.read_text("utf-8"))):
            if _member_problem("top/" + name, "top") or name.lower().startswith("launcher/settings.json"):
                raise UpdateError("Invalid journal entry.")
            dst, new, old = root / name, work / "new" / name, work / "old" / name
            if (old.is_dir() or not existed) and dst.exists():
                _move(dst, new)
            if old.exists():
                _move(old, dst)
    plan.unlink()
    return undo


def _key(root):
    return "PS2L-" + GAME_ID + "-" + hashlib.sha256(os.path.normcase(str(root.resolve())).encode()).hexdigest()


def _claim(key):
    """One instance per install and desktop session. Lifetime is this process."""
    if not IS_WIN:
        return True
    import ctypes
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.CreateMutexW.restype = ctypes.c_void_p
    handle = k.CreateMutexW(None, False, "Local\\" + key)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    if ctypes.get_last_error() == 183:
        k.CloseHandle(ctypes.c_void_p(handle))
        return False
    return True


def _worker_runs(root):
    """An update is being installed or undone in this folder right now."""
    if not IS_WIN:
        return False
    import ctypes
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.OpenMutexW.restype = ctypes.c_void_p
    handle = k.OpenMutexW(0x00100000, False, "Local\\" + _key(Path(root)) + "-worker")      # SYNCHRONIZE
    if handle:
        k.CloseHandle(ctypes.c_void_p(handle))
    return bool(handle)


def _raise_window(key, tries=50):
    import ctypes
    user = ctypes.windll.user32
    found = False

    @ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_ssize_t)
    def visit(hwnd, _):
        nonlocal found
        handle = ctypes.c_void_p(hwnd)
        if user.GetPropW(handle, key):
            if user.IsIconic(handle):
                user.ShowWindowAsync(handle, 9)  # SW_RESTORE
            user.SetForegroundWindow(handle)
            found = True
            return 0
        return 1

    for _ in range(tries):
        user.EnumWindows(visit, 0)
        if found:
            break
        time.sleep(.1)
    return found


def startup(root=ROOT, wait=15):
    if not IS_WIN or "--screenshot" in sys.argv or "--selftest" in sys.argv:
        return True
    if os.environ.pop("PS2L_FROM_UPDATE", "") != "1" and _worker_runs(root):
        return False                    # the player was faster than the update, which opens the launcher itself
    end = time.monotonic() + wait
    while not _claim(_key(root)):           # that launcher may still be opening, or just closing
        if _raise_window(_key(root), 1):
            return False
        if time.monotonic() > end:
            _message(NOT_ANSWERING, root)
            return False
    return True


def register_window(app, root=ROOT):
    if not IS_WIN or "--screenshot" in sys.argv or "--selftest" in sys.argv:
        return
    import ctypes
    user = ctypes.windll.user32
    user.GetParent.restype = ctypes.c_void_p
    app.update_idletasks()
    hwnd = user.GetParent(ctypes.c_void_p(app.winfo_id())) or app.winfo_id()
    user.SetPropW(ctypes.c_void_p(hwnd), _key(root), 1)
    if os.environ.pop("PS2L_UPDATE_CONFIRM", "") == "1" and (root / WORK / "plan.json").is_file():
        def confirmed():
            (root / WORK / "started").touch()
            app.set_status(app.updater.translate("Version {version} is installed.", version=local_version(root)))
        app.after_idle(confirmed)
    # Later, when the worker has ended: the previous version is not needed any more.
    app.after(20000, lambda: threading.Thread(target=tidy, args=(root,), daemon=True).start())


def start_swap(version, root=ROOT):
    if not enabled(root) or not is_newer(version, local_version(root)):
        raise UpdateError("Update disabled.")
    work = root / WORK
    worker = subprocess.Popen([work / "python/pythonw.exe", "-I", "-B", work / "updater.py", "--apply",
                               version, str(os.getpid())], cwd=root, close_fds=True)
    # Close this window only when the worker is there: a launcher started in between would be in its way.
    end = time.monotonic() + 15
    while IS_WIN and not _worker_runs(root):
        if worker.poll() is not None or time.monotonic() > end:
            worker.kill()
            raise UpdateError("The update could not be started.")
        time.sleep(.05)


def _launch(root, confirm=False):
    env = dict(os.environ, PS2L_FROM_UPDATE="1")
    if confirm:
        env["PS2L_UPDATE_CONFIRM"] = "1"
    return subprocess.Popen([root / "python/pythonw.exe", "-I", root / "launcher/ps2_launcher.pyw"],
                            cwd=root, env=env, close_fds=True)


UNPACK_AGAIN = ("The last update was interrupted and cannot be undone automatically.\n\nUnpack the newest {game} "
                "zip into a new folder and use that one. To keep your saves and settings, copy the folder save and "
                "the file launcher\\settings.json from this folder into it. Then build the game again.")
FOLDER_IN_USE = ("The last update was interrupted. The previous version cannot be put back yet because another program "
                 "is using this folder.\n\nClose programs that use it, such as File Explorer or a virus scan, then "
                 "start {game} again.")
NOT_ANSWERING = ("{game} is already open, but it does not answer.\n\nWait a minute and start it again. "
                 "If that does not help, restart your PC.")
NOT_INSTALLED = ("The update was not installed, because a program from this folder is still running.\n\nClose the "
                 "game and every other window of {game}, then press Check for updates again.")
_WINDOWS_LANGUAGES = {0x07: "de", 0x0A: "es", 0x0C: "fr", 0x16: "pt-BR", 0x11: "ja", 0x12: "ko"}


def _translated(text, root=ROOT):
    """One of the worker's messages in the player's language, from the catalog copied beside this file."""
    catalog = _object(Path(__file__).with_name(CATALOG))
    lang = _object(Path(root) / "launcher/settings.json").get("language")
    if not isinstance(lang, str) or lang not in catalog:
        import ctypes
        lang = _WINDOWS_LANGUAGES.get(ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3FF, "en")
    return catalog.get(lang, {}).get(text, text).format(game=GAME_NAME)


def _message(text, root=ROOT):
    """The worker has no window: without this a failure would look as if nothing had happened."""
    if IS_WIN:
        import ctypes
        ctypes.windll.user32.MessageBoxW(None, _translated(text, root), GAME_NAME, 0x30)


def finish_recovery(root, failed=False):
    """Undo an interrupted update and start the launcher, or say what the player can do."""
    work = root / WORK
    try:
        try:
            undone = recover(root)
        except (ValueError, TypeError, UpdateError):        # a damaged journal
            if not complete(root, local_version(root)):
                return _message(UNPACK_AGAIN)
            os.replace(work / "plan.json", work / "plan.bad")
            undone = False
        if undone or failed:
            (work / "rolled-back").touch()
    except OSError:
        return _message(FOLDER_IN_USE)
    try:
        _launch(root)
    except OSError:
        _message(UNPACK_AGAIN)


def _folder_free(root, seconds=10):
    """Nothing else runs from this folder. A program that is just closing gets a moment to end; with a launcher's
    window open there is nothing to wait for (and nothing to start once the player has closed it)."""
    end = time.monotonic() + seconds
    while processes_under([root], exclude=(os.getpid(),)):
        if time.monotonic() > end or IS_WIN and _raise_window(_key(root), 1):
            return False
        time.sleep(.2)
    return True


def _worker():
    # This copy lives at <root>/.ps2-update/updater.py. No imports from the moving install.
    root = ROOT
    work = root / WORK
    if not _claim(_key(root) + "-worker"):
        return
    applying = sys.argv[1] == "--apply"
    if not applying and (sys.argv[1] != "--recover" or not (work / "plan.json").exists()):
        return
    if applying and not wait_for_exit(int(sys.argv[3]), 60) or not _folder_free(root):
        # A window of this folder comes to the front. Without one the player would see nothing at all.
        if not _raise_window(_key(root)):
            _message(NOT_INSTALLED if applying else FOLDER_IN_USE)
            if applying:                                    # nothing was moved yet
                _launch(root)
        return
    failed = False
    if applying:
        try:
            swap(root, sys.argv[2])
            process = _launch(root, True)
            deadline = time.monotonic() + 120
            while process.poll() is None and not (work / "started").exists():
                if time.monotonic() > deadline:
                    return  # Never roll back under a live process. Retry at the next start.
                time.sleep(.2)
            if (work / "started").exists():
                recover(root)
                return
        except (OSError, ValueError, UpdateError):
            pass
        failed = True
    finish_recovery(root, failed)


# Why the launcher speaks about updates by itself, and what it says about the last one.
HINTS = {
    "refused": "The lobby needs a newer version of the game. You have {version}. Update to play online.",
    "others": "Everybody else in the lobby plays another version. You have {version}. Update to find opponents.",
    "newer": "A newer version is out. You have {version}. Update to play against people who have it.",
}
RESTORED = "The update could not be installed. Your previous version is back and works as before."


def problem_text(error):
    """The (English) sentence for the player."""
    if isinstance(error, NoSpace) or is_disk_full(error):
        return "Not enough free disk space for the update. Free about 1 GB and try again."
    if isinstance(error, NotVerified):
        return ("The downloaded update is damaged or not genuine. It was not installed, your version still works. "
                "Try again later.")
    return "Update failed. Check your connection and folder permissions."


class Bar:
    """One line above the pages, there only while it has something to say."""

    def __init__(self, app, t):
        self.app, self.t, self.frame, self.key = app, t, None, None

    def show(self, key, text, *buttons):
        from tkinter import ttk
        if self.key == key:
            return
        self.hide()
        self.key = key
        self.frame = frame = ttk.Frame(self.app, padding=(16, 8))
        for label, command in reversed(buttons):
            ttk.Button(frame, text=self.t(label), command=command).pack(side="right", padx=(8, 0))
        line = ttk.Label(frame, text=text, justify="left")
        line.pack(side="left", fill="x", expand=True)
        line.bind("<Configure>", lambda e: line.configure(wraplength=max(100, e.width)))
        frame.pack(fill="x", before=self.app.nb)

    def hide(self):
        if self.frame is not None:
            self.frame.destroy()
        self.frame = self.key = None


def attach(app, parent, t, busy=lambda: False):
    """The button in the header. All UI and launch decisions stay on Tk's thread.

    The frame offers hint(reason) to the lobby page: a line with the same button, once per reason and start.
    frame.managed says who else handles the updates of this installation ("" when the button does)."""
    from tkinter import messagebox, ttk
    frame = ttk.Frame(parent)
    frame.translate = t
    bar = frame.bar = Bar(app, t)
    said = set()

    def hint(reason):
        if reason in said or bar.key in ("ready", "waiting") or str(button["state"]) == "disabled":
            return
        said.add(reason)
        text = t(HINTS[reason], version=local_version())
        if not enabled():
            bar.show(reason, text + " " + managed, ("OK", bar.hide))
        else:
            bar.show(reason, text, ("Check for updates", lambda: run(None)), ("Later", bar.hide))
    frame.hint = hint
    managed = frame.managed = ""

    if not enabled():
        if os.environ.get("RECOMPLAUNCHER") == "1":
            managed = t("RecompLauncher handles updates.")
        elif (ROOT / "openrecomp-release.json").exists():
            managed = t("OpenRecomp-FGC handles updates.")
        elif not CONFIGURED:
            managed = t("There is no release to update from yet.")
        else:
            managed = t("Updates require a standalone release.")
        button = {"state": "normal"}
        frame.managed = managed
        return frame

    def status(text):
        app.set_status(text)
    events = queue.Queue()
    cancel = threading.Event()
    title = t("Check for updates")

    def run(action):
        cancel.clear()
        bar.hide()
        button.configure(state="disabled")
        status(t("Checking…") if action is None else t("Downloading and checking…"))
        if action:
            button.pack_forget()                # Cancel takes its place: the header has no room for both
            stop.pack(side="left")

        def job():
            try:
                if action is None:
                    events.put(("offer", check_latest()))
                else:
                    def progress(n, total):
                        if total:
                            events.put(("progress", n * 100 // total))
                    events.put(("ready", prepare_update(action, progress=progress, cancel=cancel)))
            except Cancelled:
                events.put(("cancel", None))
            except Exception as error:
                events.put(("error", problem_text(error)))
        threading.Thread(target=job, daemon=True).start()
        frame.after(100, poll)

    def idle():
        stop.pack_forget()
        button.pack(side="left")
        button.configure(state="normal")
        status("")

    def poll():
        percent = None
        while True:
            try:
                kind, value = events.get_nowait()
            except queue.Empty:
                if percent is not None:
                    status(t("Downloading and checking…") + f" {percent}%")
                frame.after(100, poll)
                return
            if kind != "progress":
                break
            percent = value
        if kind == "ready" and not cancel.is_set():
            install(value)
            return
        idle()
        if cancel.is_set():
            return
        if kind == "error":
            status(t(value))
        elif not value:
            status(t("No update available."))
        elif kind == "offer":
            question = t("Install {version} and restart?", version=value["version"])
            if busy():
                question += "\n\n" + t("A running search is stopped for it. During a game, match, room or build the "
                                       "update waits until that is over.")
            if messagebox.askyesno(title, question, parent=app):
                run(value)

    def install(version):
        """The checked files are here. Go on now, or by itself as soon as nothing is running any more."""
        if cancel.is_set():
            bar.hide()
            idle()
            return
        if busy():
            app.stop_search()
            if bar.key != "waiting":
                idle()                          # the line below has the Cancel button now
                button.configure(state="disabled")
            bar.show("waiting", t("Version {version} is ready. It is installed by itself after your game, match, room "
                                  "or build.", version=version), ("Cancel", cancel.set))
            frame.after(300, install, version)
            return
        idle()
        if app.confirm_controls() and not busy():
            try:
                start_swap(version)
            except (OSError, UpdateError):
                bar.hide()
                status(t("Update failed. Check your connection and folder permissions."))
                return
            app.on_close()
            return
        bar.show("ready", t("Version {version} is ready to install.", version=version),
                 ("Install and restart", lambda: install(version)), ("Later", bar.hide))

    button = ttk.Button(frame, text=title, command=lambda: run(None))
    stop = ttk.Button(frame, text=t("Cancel"), command=cancel.set)
    button.pack(side="left")
    if (ROOT / WORK / "rolled-back").exists():
        # attach() runs before the shell creates its pages.
        def restored():
            bar.show("restored", t(RESTORED), ("Check for updates", lambda: run(None)), ("OK", bar.hide))
            try:
                (ROOT / WORK / "rolled-back").unlink()
            except OSError:
                pass
        app.after_idle(restored)
    return frame


if __name__ == "__main__":
    _worker()
