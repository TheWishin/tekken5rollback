# SPDX-License-Identifier: MIT
"""Prepare the graphics before the first match.

A PC compiles the renderer's shaders once, which takes half a minute on a fast one. `ps2play --prepare` does that in a
hidden window and keeps the result in game/graphics (player/graphics.cpp). The launcher starts it after BUILD GAME
and again when the result cannot fit any more: another graphics driver or card, another graphics setting, a new
version. Nothing here can spoil anything: a game that finds nothing prepared does it itself.
"""
import json
import os
import subprocess
import threading
import time

import ps2core as core

KEEP = os.path.join(core.GAME_DIR, "graphics")
READY = os.path.join(KEEP, "ready.json")
LOG = os.path.join(core.LAUNCHER_LOG_DIR, "graphics.log")
LIMIT = 200         # s; the program itself gives up after 180
NO_GRAPHICS, TOO_LONG, GAME_RUNS = 13, 15, 16       # its exit codes besides 0


def cards():
    """The graphics cards and their driver versions, as Windows lists them."""
    found = []
    if os.name != "nt":
        return found
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SYSTEM\CurrentControlSet\Control\Class"
                            r"\{4d36e968-e325-11ce-bfc1-08002be10318}") as adapters:
            for i in range(32):
                try:
                    with winreg.OpenKey(adapters, "%04d" % i) as card:
                        found.append([str(winreg.QueryValueEx(card, name)[0]) for name in ("DriverDesc", "DriverVersion")])
                except OSError:
                    continue
    except OSError:
        pass
    return found


def key(settings):
    """All that decides whether an earlier preparation still fits, None when there is no program."""
    exe = core.find_runtime(settings)[0]
    try:
        stat = os.stat(exe)
    except (OSError, TypeError):
        return None
    s = core.clean_settings(dict(core.DEFAULTS, **{k: v for k, v in settings.items() if k in core.DEFAULTS}))
    wanted = [core.P.id, stat.st_size, stat.st_mtime_ns, s["renderer"], s["resolution"], bool(s["aa"]), s["filter"], cards()]
    return wanted + ["general"] if core.amd_draws() else wanted     # other shaders than an earlier version prepared


def fits(settings):
    saved = core.read_json(READY)
    wanted = key(settings)
    return wanted is None or settings.get("renderer") == "software" or \
        (isinstance(saved, dict) and saved.get("key") == wanted)


class Preparation:
    """One at a time, in the background. `changed(percent, code)` is called from another thread: code is None while
    the program runs."""

    def __init__(self, changed=lambda percent, code: None):
        self.changed = changed
        self.proc = self.key = None
        self.percent = 0
        self.failed = []            # keys that did not work: not again before the next search or the next launcher
        self.stopping = False

    def running(self):
        return self.proc is not None

    @staticmethod
    def command(settings):
        return [core.find_runtime(settings)[0], "--root", core.ROOT, "--game", core.P.id, "--prepare"]

    def start(self, settings, again=False):
        """True when a preparation runs after this call. Never while a game or a build runs."""
        wanted = key(settings)
        if self.proc:
            if wanted == self.key:
                return True
            self.stop()
        if fits(settings) or (wanted in self.failed and not again) or not core.game_built() \
                or core.active_build() or core.run_lock_holder():
            return False
        env = core.game_env(settings)
        env.update(PS2G_AUDIO_MUTE="1", PS2G_NO_DIALOGS="1")
        try:
            os.makedirs(core.LAUNCHER_LOG_DIR, exist_ok=True)
            proc = subprocess.Popen(self.command(settings), cwd=core.ROOT, env=env, stdin=subprocess.DEVNULL,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    creationflags=core.NO_WINDOW | core.BELOW_NORMAL)
        except OSError:
            self.failed.append(wanted)
            return False
        proc._ps2l_job = core._kill_with_launcher(proc)
        self.proc, self.key, self.percent, self.stopping = proc, wanted, 0, False
        threading.Thread(target=self._follow, args=(proc, wanted), daemon=True).start()
        return True

    def _follow(self, proc, wanted):
        began = time.monotonic()
        watch = threading.Timer(LIMIT, core.kill_tree, (proc,))
        watch.daemon = True
        watch.start()
        try:
            with open(LOG, "w", encoding="utf-8") as log:
                for raw in iter(proc.stdout.readline, b""):
                    line = raw.decode("utf-8", "replace").rstrip()
                    log.write("%6.1f %s\n" % (time.monotonic() - began, line))
                    word = line[len("[prepare] "):] if line.startswith("[prepare] ") else ""
                    if word.isdigit() and self.proc is proc:
                        self.percent = min(100, int(word))
                        self.changed(self.percent, None)
        except (OSError, ValueError):
            core.kill_tree(proc)            # nobody would empty its pipe any more
        code = proc.wait()
        watch.cancel()
        self._over(proc, wanted, code, time.monotonic() - began)

    def _over(self, proc, wanted, code, seconds):
        if self.stopping or code in (TOO_LONG, GAME_RUNS):
            core.forget_compiling()
        if code == 0:
            try:
                os.makedirs(KEEP, exist_ok=True)
                with open(READY + ".tmp", "w", encoding="utf-8") as f:
                    json.dump({"key": wanted, "seconds": round(seconds, 1)}, f)
                os.replace(READY + ".tmp", READY)
            except OSError:
                self.failed.append(wanted)
        elif code != GAME_RUNS and not self.stopping:
            self.failed.append(wanted)
        job, proc._ps2l_job = proc._ps2l_job, None
        if job:
            import ctypes
            from ctypes import wintypes
            ctypes.windll.kernel32.CloseHandle(wintypes.HANDLE(job))
        proc.stdout.close()
        if self.proc is proc:
            self.proc = None
        self.changed(self.percent, code)

    def stop(self):
        """Ends it at once: another setting, a build, the launcher closes. What it had compiled so far may be lost."""
        proc = self.proc
        if proc is None:
            return
        self.stopping = True
        core.kill_tree(proc)
        until = time.monotonic() + 5
        while self.proc is proc and time.monotonic() < until:
            time.sleep(0.02)
        self.proc = None
