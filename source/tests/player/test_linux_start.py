# SPDX-License-Identifier: MIT
"""play-on-linux.sh in a made-up home with made-up Steam, Proton, umu and Wine (needs a bash; no Linux)."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "linux"))
import play_on_linux as linux  # noqa: E402

GIT_BASH = Path(r"C:\Program Files\Git\bin\bash.exe")
BASH = str(GIT_BASH) if GIT_BASH.is_file() else shutil.which("bash")
FAKE = '''#!/bin/bash
if [ "$1" = --version ]; then echo wine-10.0; exit; fi
{ echo "PROGRAM=${0##*/}"; printf 'ARG=%s\\n' "$@"; env | grep -E '^(STEAM_|Steam|PS2L|WINE|GAMEID|PLAY_ON)'; } >>"$HOME/calls.txt"
[ "${0##*/}" = _v2-entry-point ] && { shift 2; exec "$@"; }
[ -z "$FAKE_SILENT" ] && [ -d logs/launcher ] && : >logs/launcher/linux-opened
[ -n "$FAKE_SLEEP" ] && { sleep "$FAKE_SLEEP"; echo END >>"$HOME/calls.txt"; }
exit ${FAKE_CODE:-0}
'''


def posix(path):
    path = str(path).replace("\\", "/")
    return "/" + path[0].lower() + path[2:] if path[1:2] == ":" else path


class LinuxStart(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.home = Path(self.temp.name) / "home"
        self.steam = self.home / ".local/share/Steam"
        self.home.mkdir()
        self.folder = self.game("tag1", "game")

    def write(self, path, text=FAKE):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode())
        return path

    def game(self, program, name):
        folder, values = self.home / name, linux.PROGRAMS[program]
        self.write(folder / linux.NAME, linux.text(program).decode())
        for file in (values["PROGRAM"], *(a[2:] for a in values["ARGUMENTS"] if a.startswith("@/"))):
            self.write(folder / file, "")
        return folder

    def proton(self, name, root=None, version=None, runtime=None, custom=False):
        root = root or self.steam
        (root / "steamapps").mkdir(parents=True, exist_ok=True)
        place = root / ("compatibilitytools.d" if custom else "steamapps/common") / name
        self.write(place / "proton")
        (place / "files").mkdir()
        self.write(place / "version", f"1 {version or name}\n")
        if runtime:
            self.write(place / "toolmanifest.vdf", f'"manifest"\n{{\n  "require_tool_appid" "{runtime}"\n}}\n')
        return place

    def run_script(self, *args, folder=None, lang="en_US.UTF-8", **more):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("STEAM", "Steam", "LC_", "XDG_", "WINE"))}
        env.update(HOME=posix(self.home), LANG=lang, PLAY_ON_LINUX_SYSTEM="", USER="somebody", **more)
        env.pop("DISPLAY", None)
        return subprocess.run([BASH, posix((folder or self.folder) / linux.NAME), *args], env=env, timeout=120,
                              capture_output=True, encoding="utf-8")

    def calls(self):
        path = self.home / "calls.txt"
        return path.read_text(encoding="utf-8").splitlines() if path.is_file() else []

    def used(self, *args, **more):
        out = self.run_script("--list", *args, **more).stdout
        return next((line[3:].split("  (")[0] for line in out.splitlines() if line.startswith("->")), None)

    def test_the_order_and_the_own_choice(self):
        self.assertIsNone(self.used())
        for name, custom in (("GE-Proton10-4", True), ("proton-cachyos-10.0", True), ("Proton - Experimental", False),
                             ("Proton 9.0 (Beta)", False), ("Proton 10.0", False), ("Proton 8.0", False)):
            self.proton(name, custom=custom)
            self.assertEqual(self.used(), "Proton 10.0" if name == "Proton 8.0" else name)
        self.assertEqual(self.used("--use", "GE-Proton"), "GE-Proton10-4")
        self.assertEqual(self.used(), "GE-Proton10-4")
        shutil.rmtree(self.steam / "compatibilitytools.d/GE-Proton10-4")
        self.assertEqual(self.used(), "Proton 10.0")
        self.assertEqual(self.run_script("--use", "nothing").returncode, 2)

    def test_the_places_and_a_broken_library_list(self):
        flat = self.home / ".var/app/com.valvesoftware.Steam/.local/share/Steam"
        for root in (flat, self.home / "snap/steam/common/.local/share/Steam"):
            self.proton("Proton 9.0", root=root)
            self.assertEqual(self.used(), "Proton 9.0")
            shutil.rmtree(root)
        other = self.home / "my games"
        self.proton("Proton 10.0", root=other)
        self.write(self.steam / "steamapps/libraryfolders.vdf", f'"x"\n{{ "0"\n "path"  "{posix(other)}"\n "path" "/bro')
        self.assertEqual(self.used(), "Proton 10.0")

    def test_the_start_through_the_runtime(self):
        self.proton("Proton 10.0", runtime=1628350)
        self.assertEqual(self.run_script().returncode, 0)
        self.assertIn("1628350 is not installed", self.log())
        self.assertEqual(self.calls()[0], "PROGRAM=proton")
        (self.home / "calls.txt").unlink()
        self.write(self.steam / "steamapps/appmanifest_1628350.acf", '"installdir"  "Sniper"\n')
        self.write(self.steam / "steamapps/common/Sniper/_v2-entry-point")
        self.assertEqual(self.run_script().returncode, 0)
        calls = self.calls()
        self.assertEqual(calls[:3], ["PROGRAM=_v2-entry-point", "ARG=--verb=waitforexitandrun", "ARG=--"])
        home = posix(self.home)
        self.assertIn(f"STEAM_COMPAT_DATA_PATH={home}/.local/share/tekken-tag-rollback/proton", calls)
        self.assertIn(f"STEAM_COMPAT_CLIENT_INSTALL_PATH={home}/.local/share/Steam", calls)
        self.assertIn(f"STEAM_COMPAT_INSTALL_PATH={home}/game", calls)
        self.assertIn("PS2L_GAME=tag1", calls)
        self.assertTrue(any(c.startswith("ARG=Z:\\") and c.endswith("\\launcher\\ps2_launcher.pyw") for c in calls))
        self.assertNotIn(home, self.log())
        self.assertIn("end: code 0", self.log())

    def log(self):
        return (self.folder / "logs/launcher/linux-start.log").read_text(encoding="utf-8")

    def test_names_of_folders(self):
        self.proton("Proton 10.0")
        for name in ("with space", "Spä߆e's $HOME", "鉄拳 `x`"):
            folder = self.game("tag1", name)
            self.assertEqual(self.run_script(folder=folder).returncode, 0, name)
            self.assertIn("ARG=" + posix(folder) + "/python/pythonw.exe", self.calls())

    def test_nothing_there_and_failures(self):
        self.assertEqual(self.run_script().returncode, 3)
        self.assertIn("Steam installiert Proton kostenlos", self.run_script(lang="de_DE.UTF-8").stderr)
        self.proton("Proton 10.0")
        result = self.run_script(FAKE_CODE="7")
        self.assertEqual(result.returncode, 7)
        self.assertIn("linux-start.log", result.stderr)
        self.assertEqual(self.run_script(FAKE_SILENT="1").returncode, 1)
        (self.folder / "python/pythonw.exe").unlink()
        self.assertEqual(self.run_script().returncode, 4)

    def test_a_second_start_ends_by_itself(self):
        self.proton("Proton 10.0")
        script = f'"{BASH}" "{posix(self.folder)}/{linux.NAME}"'.replace("\\", "/")
        env = {**os.environ, "HOME": posix(self.home), "LANG": "en_US.UTF-8", "PLAY_ON_LINUX_SYSTEM": "", "FAKE_SLEEP": "6"}
        env.pop("DISPLAY", None)
        out = subprocess.run([BASH, "-c", f'''{script} & first=$!
            for i in $(seq 100); do [ -f "$HOME/calls.txt" ] && break; sleep 0.1; done
            from=$SECONDS; {script}; echo "second $? $((SECONDS - from))"
            {script} --use auto; echo "use $?"
            {script} --reset; echo "reset $?"
            wait $first; echo "first $?"
            {script} & first=$!; sleep 2; {script} --stop; wait $first; echo "stopped $?"
            {script} --stop'''], env=env, capture_output=True, encoding="utf-8", timeout=120)
        end = time.monotonic() + 30             # the second start's Proton is still there: it waits for the first one
        while self.calls().count("END") < 2 and time.monotonic() < end:
            time.sleep(0.1)
        lines = out.stdout.splitlines()
        second, code, seconds = next(line for line in lines if line.startswith("second")).split()
        self.assertEqual(code, "0")
        self.assertLess(int(seconds), 5, "the second start waited for the first one")
        self.assertEqual([line for line in self.calls() if line in ("ARG=waitforexitandrun", "ARG=run")][:2],
                         ["ARG=waitforexitandrun", "ARG=run"])
        for line in ("use 1", "reset 1", "first 0", "Tekken Tag Rollback is closed now.", "Tekken Tag Rollback is not running."):
            self.assertIn(line, lines)
        self.assertNotIn("stopped 0", lines)
        self.assertIn("--stop", out.stderr)     # the way out stands in the message
        self.assertNotIn("could not", out.stderr)

    def test_menu_entry_and_reset(self):
        entry = self.home / ".local/share/applications/tekken-tag-rollback.desktop"
        self.assertEqual(self.run_script("--shortcut").returncode, 0)
        self.assertIn(f'Exec=bash "{posix(self.folder)}/play-on-linux.sh"\n', entry.read_text(encoding="utf-8"))
        self.run_script("--remove-shortcut")
        self.assertFalse(entry.exists())
        data = self.home / ".local/share/tekken-tag-rollback"
        self.write(data / "proton/keep.txt", "x")
        self.run_script("--reset")
        self.assertEqual(len(list(data.glob("old-*/proton/keep.txt"))), 1)

    def test_every_program_and_language(self):
        for program in linux.PROGRAMS:
            data = linux.text(program)
            self.assertNotIn(b"\r", data)
            self.assertTrue(data.endswith(b'main "$@"; exit\n'))
            path = self.write(self.home / (program + ".sh"), data.decode())
            self.assertEqual(subprocess.run([BASH, "-n", posix(path)]).returncode, 0)
        helps = {self.run_script("--help", lang=x + ".UTF-8").stdout for x in
                 "en_US de_DE es_ES fr_FR pt_BR ja_JP ko_KR".split()}
        self.assertEqual(len(helps), 7)


if __name__ == "__main__":
    unittest.main()
