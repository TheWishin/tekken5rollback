# SPDX-License-Identifier: MIT
"""Offline tests of standalone update selection, verification, install, kill recovery and the button.
Made from the Tekken 4 Online launcher's test."""
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import types
import unittest
from unittest.mock import Mock, patch
import zipfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "launcher"))
sys.path.insert(0, str(Path(__file__).parent))
import release_sig
import updater as u
import scratch

OLD, NEW = "0.1.0-beta.1", "0.1.0-beta.2"
DATA = ("game/image/test", "game/game.dll", "save/controls.ini", "launcher/settings.json", "logs/session",
        "custom/login")

KEY_ID = "6c690283a70408ad"


START = u.start_file(ROOT)      # what a player double-clicks in this version


def payload(version, start=START):
    return {**dict.fromkeys(u.REQUIRED, version.encode()),
            start: version.encode(),
            f"games/{u.GAME_ID}/profile.json": json.dumps({"exe": {"launcher": start}, "of": version}).encode(),
            "launcher/" + u.CATALOG: (ROOT / "launcher" / u.CATALOG).read_bytes(),
            "release.json": json.dumps({"package": "standalone", "version": version}).encode()}


def write(root, files):
    for name, contents in files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(contents)


def meta(version=NEW, name=None, prerelease=False):
    names = (name or u.asset_name(version), "SHA256SUMS", "SHA256SUMS.sig")
    return dict(tag_name="v" + version, prerelease=prerelease, assets=[
        dict(name=n, browser_download_url=f"https://github.com/{u.OWNER}/{u.REPO_NAME}/releases/download/v{version}/{n}")
        for n in names])


def zip_bytes(files, version=NEW):
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, "w") as z:
        for name, data in files.items():
            z.writestr(u.asset_name(version)[:-len("-Windows-x64.zip")] + "/" + name, data)
    return stream.getvalue()


class MockResponse(io.BytesIO):
    headers = {}


class Tests(unittest.TestCase):
    def setUp(self):
        tmp = scratch.TemporaryDirectory("Ü 東京 ")
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.work = self.root / u.WORK
        write(self.root, {**payload(OLD), **dict.fromkeys(DATA, b"keep")})
        env = patch.dict(os.environ, {"RECOMPLAUNCHER": ""})
        env.start()
        self.addCleanup(env.stop)

    def assert_player_data(self):
        for name in DATA:
            self.assertEqual((self.root / name).read_bytes(), b"keep")

    def test_version_order(self):
        self.assertTrue(u.is_newer("0.1.10-beta", "0.1.9"))
        self.assertTrue(u.is_newer(NEW, OLD))
        self.assertTrue(u.is_newer("0.1.0-beta.10", NEW))
        self.assertTrue(u.is_newer("0.1.0", "0.1.0-beta.10"))
        self.assertFalse(u.is_newer(OLD, OLD))
        self.assertFalse(u.is_newer("dev", OLD))
        self.assertFalse(u.is_newer(NEW, "0.1.0"))

    def latest(self, *entries):
        def fake(url, kind):
            self.assertEqual(url, f"https://api.github.com/repos/{u.OWNER}/{u.REPO_NAME}/releases")
            self.assertEqual(kind, "api")
            return MockResponse(json.dumps(entries).encode())
        return u.check_latest(self.root, fake)

    def test_select_standalone(self):
        bundle = meta(name="Another-v0.1.0-beta.2.zip")
        self.assertIsNone(self.latest(bundle))
        self.assertIsNone(self.latest(meta(OLD), meta("0.1.0-alpha.5"), dict(meta(), draft=True)))
        self.assertEqual(self.latest(meta(), meta("0.1.9-beta"))["version"], "0.1.9-beta")
        self.assertEqual(self.latest(meta("0.1.9"), meta("0.1.10"))["version"], "0.1.10")

    def test_a_prerelease_waits_until_it_is_promoted(self):
        self.assertIsNone(u.parse_release(meta(prerelease=True)))
        self.assertIsNone(self.latest(meta(prerelease=True)))
        self.assertEqual(self.latest(meta("0.1.9", prerelease=True), meta())["version"], NEW)
        self.assertEqual(self.latest(meta("0.1.9"), meta())["version"], "0.1.9")

    def test_promoting_same_tag_never_installs(self):
        for flag in (True, False):
            with self.subTest(prerelease=flag):
                self.assertIsNone(self.latest(meta(OLD, prerelease=flag)))
        with patch.object(u, "open_url", side_effect=AssertionError):
            release = u.parse_release(meta(OLD))
            self.assertEqual(release["version"], OLD)
            with self.assertRaises(u.UpdateError):
                u.prepare_update(release, self.root)
        self.assertFalse(self.work.exists())
        self.assertTrue(u.complete(self.root, OLD))
        self.assert_player_data()

    def test_disabled_before_io(self):
        with patch.object(u, "open_url", side_effect=AssertionError):
            os.environ["RECOMPLAUNCHER"] = "1"
            self.assertIsNone(u.check_latest(self.root))
            with self.assertRaises(u.UpdateError):
                u.prepare_update(u.parse_release(meta()), self.root)
            os.environ.pop("RECOMPLAUNCHER")
            marker = self.root / "openrecomp-release.json"
            marker.touch()
            self.assertFalse(u.enabled(self.root))
            self.assertIsNone(u.check_latest(self.root))
            marker.unlink()
            for version in ("{}", '{"package":"bundle","version":"0.1.0"}', "bad"):
                (self.root / "release.json").write_text(version)
                self.assertFalse(u.enabled(self.root))
                self.assertIsNone(u.check_latest(self.root))
            self.assertFalse(self.work.exists())

    def test_asset_host(self):
        self.assertFalse(u.url_allowed("https://example.invalid/download"))
        other = "TekkenTagRollback" if u.GAME_ID == "t5ps2" else "tekken5rollback"
        self.assertFalse(u.url_allowed(f"https://github.com/TheWishin/{other}/releases/download/v0.1.9/a"))
        self.assertFalse(u.url_allowed(f"https://github.com/TheWishin/{u.REPO_NAME}/releases/download/../other"))
        host = "https://release-assets.githubusercontent.com/github-production-release-asset/"
        self.assertTrue(u.url_allowed(host + u.REPO_ID + "/a"))
        self.assertFalse(u.url_allowed(host + "1435747302/a"))

    def test_both_profiles_are_switched_on(self):
        for game, repo, number in (("t5ps2", "tekken5rollback", "1517115431"),
                                   ("tag1", "TekkenTagRollback", "1517115078")):
            r = json.loads((ROOT / "games" / game / "profile.json").read_text("utf-8"))["release"]
            self.assertEqual((r["enabled"], r["owner"], r["repo"], r["repo_id"]), (True, "TheWishin", repo, number))
            self.assertEqual([release_sig.key_id(bytes.fromhex(key)) for key in r["public_keys"]], [KEY_ID])
        self.assertTrue(u.CONFIGURED)

    def prepare(self, error="", version=NEW):
        seed = os.urandom(32)
        key = release_sig.public_key(seed)
        name = u.asset_name(version)
        archive = zip_bytes(payload(version + "-beta" if error == "manifest" else version), version)
        sums = (hashlib.sha256(archive).hexdigest() + "  " + name + "\n").encode()
        sig = release_sig.make_sig_file(seed, OLD if error == "version" else version, sums).encode()
        assets = {name: archive, "SHA256SUMS": sums, "SHA256SUMS.sig": sig}
        if error == "key":
            key = release_sig.public_key(os.urandom(32))
        if error == "sums":
            assets["SHA256SUMS"] += b"\n"
        if error == "zip":
            assets[name] += b"x"
        offer = self.latest(meta(version))
        self.assertIsNotNone(offer)
        self.assertEqual(offer["version"], version)
        if error == "unsigned":
            del offer["assets"]["SHA256SUMS.sig"]
        def fake(url, *args, **kwargs):
            return MockResponse(assets[url.rsplit("/", 1)[1]])
        with patch.object(u, "RELEASE_PUBLIC_KEYS", (key,)):
            return u.prepare_update(offer, self.root, fake)

    def test_signature_required(self):
        for mode in ("key", "version", "sums", "zip", "unsigned", "manifest"):
            with self.subTest(mode=mode), self.assertRaises(u.UpdateError):
                self.prepare(mode)
            self.assertEqual(u.local_version(self.root), OLD)
            self.assert_player_data()

    def test_update_and_commit(self):
        for source, target in (("0.1.0-alpha.6", OLD), (OLD, NEW), (OLD, "0.1.0")):
            with self.subTest(source=source, target=target):
                write(self.root, payload(source))
                self.assertEqual(self.prepare(version=target), target)
                u.swap(self.root, target)
                (self.work / "started").touch()
                u.recover(self.root)
                self.assertFalse((self.work / "plan.json").exists())
                self.assertTrue(u.complete(self.root, target))
                for name, data in payload(target).items():
                    self.assertEqual((self.root / name).read_bytes(), data)
                self.assert_player_data()
                self.assertIsNone(self.latest(meta(target)))
                with self.assertRaises(u.UpdateError):
                    u.prepare_update(u.parse_release(meta(source)), self.root)

    def test_invalid_archive(self):
        for name in ("game/data", "save/x", "launcher/settings.json", "../x", "AUX.txt", "dir./bad", "a:b"):
            with self.subTest(name=name), self.assertRaises(u.UpdateError):
                u.unpack(io.BytesIO(zip_bytes({**payload(NEW), name: b""})), self.work, NEW)

    def test_interruption_after_every_move(self):
        class Killed(BaseException):
            pass
        replace = os.replace
        for stop in range(1, 40):
            count = 0
            def kill_after_move(src, dst):
                nonlocal count
                replace(src, dst)
                count += 1
                if count == stop:
                    raise Killed()
            write(self.work / "new", {**payload(NEW), "new-file": b"", "directory/test": b""})
            with patch.object(os, "replace", kill_after_move):
                try:
                    u.swap(self.root, NEW)
                except Killed:
                    self.assertTrue((self.root / START).is_file())
            u.recover(self.root)
            u.recover(self.root)
            self.assert_player_data()
            self.assertFalse((self.root / "new-file").exists())
            self.assertFalse((self.root / "directory").exists())
            for name, data in payload(OLD).items():
                self.assertEqual((self.root / name).read_bytes(), data)
            shutil.rmtree(self.work)
            if count < stop:
                break
        self.assertGreater(count, 10)

    def interrupted(self):
        """An update stopped after its first moves."""
        write(self.work / "new", payload(NEW))
        with patch.object(u, "complete", side_effect=[True, KeyboardInterrupt]), self.assertRaises(KeyboardInterrupt):
            u.swap(self.root, NEW)
        self.assertEqual(u.local_version(self.root), NEW)

    def finish(self):
        with patch.object(u, "_launch") as launch, patch.object(u, "_message") as message:
            u.finish_recovery(self.root)
        return launch.call_count, [call.args[0] for call in message.call_args_list]

    def test_recovery_restores_and_starts(self):
        self.interrupted()
        self.assertEqual(self.finish(), (1, []))
        self.assertEqual(u.local_version(self.root), OLD)
        self.assertTrue((self.work / "rolled-back").exists())

    def test_late_confirmation_is_not_called_a_rollback(self):
        self.interrupted()
        (self.work / "started").touch()
        self.assertEqual(self.finish(), (1, []))
        self.assertEqual(u.local_version(self.root), NEW)
        self.assertFalse((self.work / "rolled-back").exists())

    def test_damaged_journal_does_not_block_the_launcher(self):
        for text in ("", "null", "[1]", "{"):
            with self.subTest(text=text):
                self.work.mkdir(exist_ok=True)
                (self.work / "plan.json").write_text(text)
                self.assertEqual(self.finish(), (1, []))
                self.assertFalse((self.work / "plan.json").exists())
                self.assertFalse((self.work / "rolled-back").exists())
        (self.work / "plan.json").write_text("")
        (self.root / "launcher/updater.py").unlink()
        self.assertEqual(self.finish(), (0, [u.UNPACK_AGAIN]))
        # The zip has a top folder of its own: unpacking "over this folder" never repaired anything.
        self.assertNotIn("over this folder", u.UNPACK_AGAIN)
        self.assertIn("into a new folder", u.UNPACK_AGAIN)
        for keep in ("save", "launcher\\settings.json"):
            self.assertIn(keep, u.UNPACK_AGAIN)
        self.assertTrue((self.work / "plan.json").exists())

    def test_busy_folder_is_said_and_the_next_start_goes_on(self):
        self.interrupted()
        with patch.object(os, "replace", side_effect=PermissionError):
            self.assertEqual(self.finish(), (0, [u.FOLDER_IN_USE]))
        self.assertEqual(self.finish(), (1, []))
        self.assertEqual(u.local_version(self.root), OLD)
        self.assert_player_data()

    def worker(self, *args, busy=(), exited=True, window=False):
        """One run of the update helper: (what it said, how often it started the launcher, how often it swapped)."""
        clock = [0.0]
        with patch.object(u, "ROOT", self.root), patch.object(sys, "argv", ["updater.py", *args]), \
                patch.object(u, "_claim", return_value=True), \
                patch.object(u, "wait_for_exit", return_value=exited), \
                patch.object(u, "processes_under", side_effect=busy or (lambda *a, **k: [])), \
                patch.object(u, "_raise_window", return_value=window), \
                patch.object(u.time, "monotonic", side_effect=lambda: clock[0]), \
                patch.object(u.time, "sleep", side_effect=lambda s: clock.__setitem__(0, clock[0] + s)), \
                patch.object(u, "swap", side_effect=u.UpdateError) as swap, \
                patch.object(u, "_launch") as launch, patch.object(u, "_message") as message:
            u._worker()
        self.waited = clock[0]
        return [call.args[0] for call in message.call_args_list], launch.call_count, swap.call_count

    def test_an_update_that_cannot_start_says_so_and_brings_the_launcher_back(self):
        self.work.mkdir()
        running = lambda *a, **k: [(1, "game")]
        self.assertEqual(self.worker("--apply", NEW, "1", busy=running), ([u.NOT_INSTALLED], 1, 0))
        self.assertEqual(self.worker("--apply", NEW, "1", exited=False), ([u.NOT_INSTALLED], 1, 0))
        # The player opened the launcher again meanwhile: its window comes to the front, no second one.
        self.assertEqual(self.worker("--apply", NEW, "1", busy=running, window=True), ([], 0, 0))
        self.assertEqual(self.waited, 0)
        self.assertEqual(u.local_version(self.root), OLD)
        self.assert_player_data()

    def test_a_program_that_is_just_closing_does_not_stop_the_update(self):
        self.work.mkdir()
        self.assertEqual(self.worker("--apply", NEW, "1", busy=[[(1, "starter")], [(1, "starter")], []])[2], 1)

    def test_recovery_in_a_folder_in_use_says_so(self):
        self.interrupted()
        running = lambda *a, **k: [(1, "game")]
        self.assertEqual(self.worker("--recover", busy=running), ([u.FOLDER_IN_USE], 0, 0))
        self.assertEqual(self.worker("--recover", busy=running, window=True), ([], 0, 0))
        self.assertEqual(self.waited, 0)        # else it would open a launcher the player closed in the meantime
        self.assertTrue((self.work / "plan.json").exists())
        self.assertEqual(self.worker("--recover"), ([], 1, 0))
        self.assertEqual(u.local_version(self.root), OLD)
        self.assertEqual(self.worker("--recover"), ([], 0, 0))      # nothing left to undo
        self.assertEqual(self.worker("--other"), ([], 0, 0))

    def test_journal_is_on_disk_before_the_first_move(self):
        order = []
        sync, replace = os.fsync, os.replace
        write(self.work / "new", payload(NEW))
        with patch.object(os, "fsync", side_effect=lambda fd: (order.append("sync"), sync(fd))), \
                patch.object(os, "replace", side_effect=lambda a, b: (order.append("move"), replace(a, b))):
            u.swap(self.root, NEW)
        self.assertEqual(order[0], "sync")
        self.assertGreater(len(order), 2)

    @unittest.skipUnless(os.name == "nt", "Win32 window activation")
    def test_second_start(self):
        import tkinter as tk
        app = tk.Tk()
        self.addCleanup(app.destroy)
        app.withdraw()
        self.assertTrue(u.startup(self.root))
        u.register_window(app, self.root)
        self.assertFalse(u.startup(self.root))
        with patch.object(sys, "argv", ["launcher", "--screenshot", "x.png"]):
            self.assertTrue(u.startup(self.root))

    @unittest.skipUnless(os.name == "nt", "Win32 mutex")
    def test_second_start_while_the_first_closes_or_hangs(self):
        with patch.object(u, "_raise_window", return_value=False), patch.object(u, "_message") as said:
            with patch.object(u, "_claim", side_effect=[False, False, True]):
                self.assertTrue(u.startup(self.root))       # the first one was just closing
            said.assert_not_called()
            with patch.object(u, "_claim", return_value=False):
                self.assertFalse(u.startup(self.root, wait=0))
            said.assert_called_once_with(u.NOT_ANSWERING, self.root)

    @unittest.skipUnless(os.name == "nt", "Win32 mutex")
    def test_a_start_during_the_swap_leaves_it_alone(self):
        self.assertFalse(u._worker_runs(self.root))
        code = ("import sys, time; sys.path.insert(0, sys.argv[1]); import updater as u; from pathlib import Path; "
                "u._claim(u._key(Path(sys.argv[2])) + '-worker'); print('held', flush=True); time.sleep(60)")
        worker = subprocess.Popen([sys.executable, "-B", "-c", code, str(ROOT / "launcher"), str(self.root)],
                                  stdout=subprocess.PIPE, creationflags=0x08000000)
        try:
            self.assertEqual(worker.stdout.readline().strip(), b"held")
            self.assertTrue(u._worker_runs(self.root))
            with patch.object(u, "_claim", return_value=True), patch.object(u, "_raise_window") as front:
                self.assertFalse(u.startup(self.root))
                with patch.dict(os.environ, PS2L_FROM_UPDATE="1"):      # the one the worker itself opens
                    self.assertTrue(u.startup(self.root))
                front.assert_not_called()
            u.tidy(self.root)
        finally:
            worker.kill()
            worker.communicate()
        self.assertFalse(u._worker_runs(self.root))

    def test_the_start_program_of_an_older_version_goes(self):
        # OpenRecomp-FGC and RecompLauncher add the new files and leave this one behind.
        released, changed = b"the program we released", b"something of the player's"
        write(self.root, {
            f"games/{u.GAME_ID}/profile.json": json.dumps({"exe": {"launcher": "Start here.cmd", "removed": {
                name: hashlib.sha256(released).hexdigest()
                for name in ("Old.exe", "Mine.exe", "../Outside.exe", "sub/Deep.exe", "Start here.cmd", "Gone.exe")}}}).encode(),
            "Old.exe": released, "Mine.exe": changed, "sub/Deep.exe": released, "Start here.cmd": released})
        outside = self.root.parent / "Outside.exe"
        outside.write_bytes(released)
        self.addCleanup(outside.unlink, missing_ok=True)
        with patch.object(Path, "unlink", side_effect=PermissionError):     # a scanner holds it
            u.tidy(self.root)
        self.assertTrue((self.root / "Old.exe").exists())
        u.tidy(self.root)
        self.assertFalse((self.root / "Old.exe").exists())
        for path in (self.root / "Mine.exe", self.root / "sub/Deep.exe", self.root / "Start here.cmd", outside):
            self.assertTrue(path.exists(), path.name)
        for profile in (b"", b"[]", b'{"exe": {"removed": ["Mine.exe"]}}', b'{"exe": {"removed": {"Mine.exe": 5}}}'):
            write(self.root, {f"games/{u.GAME_ID}/profile.json": profile})
            u.tidy(self.root)
            self.assertTrue((self.root / "Mine.exe").exists())

    def test_leftovers_go_even_after_a_cut_removal(self):
        write(self.work, {"owned": b"", "old/game.exe": b"", "python/python.exe": b""})
        (self.work / "plan.json").touch()
        u.tidy(self.root)
        self.assertTrue((self.work / "old/game.exe").exists())      # an update that is not finished keeps everything
        (self.work / "plan.json").unlink()
        with patch.object(shutil, "rmtree", side_effect=PermissionError):
            u.tidy(self.root)
        self.assertTrue((self.work / "owned").exists())
        u.tidy(self.root)
        self.assertFalse(self.work.exists())

    def test_long_names_in_a_deep_folder(self):
        name = "toolchain/llvm/lib/clang/23/include/openmp_wrappers/__clang_openmp_device_functions.h"
        root = self.root / ("a" * 60) / ("b" * (150 - len(str(self.root)) - 62))
        work = root / u.WORK
        write(work, {"owned": b""})
        data = zip_bytes({**payload(NEW), name: b"long"})
        with patch.object(os, "makedirs", wraps=os.makedirs) as made:
            staged = u.unpack(io.BytesIO(data), work / "extract", NEW)
        if u.IS_WIN:                        # (this PC may have the limit switched off: look at the names too)
            self.assertEqual({call.args[0][:4] for call in made.call_args_list}, {"\\\\?\\"})
        self.assertGreater(len(str(staged / name)), 260)
        staged.rename(work / "new")
        self.assertEqual((work / "new" / name).read_bytes(), b"long")
        u.unpack(io.BytesIO(data), work / "extract", NEW)       # what a download that was cut off leaves
        u.tidy(root)
        self.assertFalse(work.exists())

    def test_an_empty_work_folder_never_blocks_the_next_update(self):
        release = u.parse_release(meta())
        self.work.mkdir()                   # the power went off between the folder and its marker
        with patch.object(u, "download", side_effect=OSError("offline")), self.assertRaisesRegex(OSError, "offline"):
            u.prepare_update(release, self.root)
        (self.work / "owned").unlink()
        u.tidy(self.root)
        self.assertFalse(self.work.exists())
        write(self.work, {"note.txt": b"not ours"})
        with self.assertRaisesRegex(u.UpdateError, "busy"):
            u.prepare_update(release, self.root)
        u.tidy(self.root)
        self.assertTrue((self.work / "note.txt").exists())

    def test_disk_space(self):
        release = u.parse_release(meta())
        release["assets"][u.asset_name(NEW)]["size"] = 100_000_000
        with patch.object(shutil, "disk_usage", return_value=types.SimpleNamespace(free=200_000_000)), \
                self.assertRaises(u.NoSpace) as caught:
            u.prepare_update(release, self.root)
        self.assertFalse(self.work.exists())
        self.assertIn("disk space", u.problem_text(caught.exception))
        self.assertIn("disk space", u.problem_text(OSError(28, "full")))
        self.assertIn("not genuine", u.problem_text(u.NotVerified("x")))
        self.assertIn("connection", u.problem_text(PermissionError()))

    def test_messages_of_the_helper_in_the_players_language(self):
        write(self.root, {"launcher/settings.json": b'{"language": "de"}'})
        text = u._translated(u.NOT_INSTALLED, self.root)
        self.assertIn("Das Update wurde nicht installiert", text)
        self.assertIn(u.GAME_NAME, text)
        catalog = json.loads((ROOT / "launcher" / u.CATALOG).read_text("utf-8"))
        texts = [u.UNPACK_AGAIN, u.FOLDER_IN_USE, u.NOT_INSTALLED, u.NOT_ANSWERING, u.RESTORED, *u.HINTS.values()]
        for lang, known in catalog.items():
            self.assertEqual([k for k in texts if k not in known], [], lang)


@unittest.skipUnless(os.name == "nt", "the launcher's window")
class ButtonTests(unittest.TestCase):
    """The button and the line above the pages, in a window that is never shown."""

    def setUp(self):
        import tkinter as tk
        from tkinter import ttk
        tmp = scratch.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        write(self.root, payload(OLD))
        self.app = app = tk.Tk()
        app.withdraw()
        self.addCleanup(lambda: self.closed or app.destroy())
        self.closed, self.busy, self.stops, self.said, self.asked = [], False, 0, [], []
        app.nb = ttk.Frame(app)
        app.nb.pack()
        app.set_status = self.said.append
        app.confirm_controls = lambda: True
        app.on_close = lambda: (self.closed.append(True), app.destroy())
        app.stop_search = lambda: setattr(self, "stops", self.stops + 1)
        self.release = u.parse_release(meta())
        self.swap = Mock()
        for p in (patch.object(u, "ROOT", self.root), patch.object(u, "enabled", return_value=True),
                  patch.object(u, "local_version", return_value=OLD),
                  patch.object(u, "check_latest", side_effect=lambda: self.release),
                  patch.object(u, "prepare_update", side_effect=lambda r, **_: r["version"]),
                  patch.object(u, "start_swap", self.swap),
                  patch("tkinter.messagebox.askyesno", side_effect=lambda t, q, **_: self.asked.append(q) or True)):
            p.start()
            self.addCleanup(p.stop)

    def attach(self):
        self.control = u.attach(self.app, self.app, lambda text, **v: text.format(**v) if v else text,
                                busy=lambda: self.busy)

    def until(self, ready, seconds=5):
        end = time.monotonic() + seconds
        while not ready():
            self.assertLess(time.monotonic(), end, self.said)
            self.app.update()
            time.sleep(.01)

    def press(self, label, parent=None):
        def find(widget):
            for child in widget.winfo_children():
                if child.winfo_class() == "TButton" and child.cget("text") == label:
                    return child
                if found := find(child):
                    return found
        find(parent or self.app).invoke()

    def test_one_click(self):
        self.attach()
        self.press("Check for updates")
        self.until(lambda: self.closed)
        self.swap.assert_called_once_with(NEW)
        self.assertEqual(self.asked, [f"Install {NEW} and restart?"])

    def test_nothing_new_and_no_connection(self):
        self.attach()
        self.release = None
        self.press("Check for updates")
        self.until(lambda: "No update available." in self.said)
        u.check_latest.side_effect = OSError("no connection")
        self.press("Check for updates")
        self.until(lambda: u.problem_text(OSError()) in self.said)
        self.assertFalse(self.closed)

    def test_waits_for_the_game_and_goes_on_by_itself(self):
        self.attach()
        self.busy = True
        self.press("Check for updates")
        self.until(lambda: self.control.bar.key == "waiting")
        self.assertIn("update waits", self.asked[0])
        self.assertTrue(self.stops)
        self.swap.assert_not_called()
        self.busy = False
        self.until(lambda: self.closed)
        self.swap.assert_called_once_with(NEW)

    def test_waiting_can_be_cancelled(self):
        self.attach()
        self.busy = True
        self.press("Check for updates")
        self.until(lambda: self.control.bar.key == "waiting")
        self.press("Cancel", self.control.bar.frame)
        self.until(lambda: self.control.bar.key is None)
        self.busy = False
        self.press("Check for updates")             # and it can be asked for again
        self.until(lambda: self.closed)

    def test_unsaved_controls_keep_the_update_ready(self):
        self.attach()
        self.app.confirm_controls = lambda: False
        self.press("Check for updates")
        self.until(lambda: self.control.bar.key == "ready")
        self.assertFalse(self.closed)
        self.app.confirm_controls = lambda: True
        self.press("Install and restart")
        self.until(lambda: self.closed)

    def test_a_helper_that_does_not_start_is_said(self):
        self.attach()
        self.swap.side_effect = u.UpdateError("x")
        self.press("Check for updates")
        self.until(lambda: u.problem_text(OSError()) in self.said)
        self.assertFalse(self.closed)

    def test_the_lobbys_hint_once_with_the_button(self):
        self.attach()
        self.control.hint("others")
        self.assertEqual(self.control.bar.key, "others")
        self.press("Later")
        self.control.hint("others")
        self.assertIsNone(self.control.bar.key)
        self.control.hint("refused")
        self.press("Check for updates", self.control.bar.frame)
        self.until(lambda: self.closed)

    def test_managed_elsewhere(self):
        u.enabled.return_value = False
        with patch.dict(os.environ, RECOMPLAUNCHER="1"):
            self.attach()
        self.assertEqual(self.control.managed, "RecompLauncher handles updates.")
        self.assertEqual(self.control.winfo_children(), [])
        self.control.hint("refused")
        self.assertEqual(self.control.bar.key, "refused")
        self.press("OK")

    def test_a_failed_update_is_said_once(self):
        self.root.joinpath(u.WORK).mkdir()
        notice = self.root / u.WORK / "rolled-back"
        notice.touch()
        self.attach()
        self.until(lambda: self.control.bar.key == "restored")
        self.assertFalse(notice.exists())


if __name__ == "__main__":
    unittest.main(verbosity=2)
