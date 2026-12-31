# SPDX-License-Identifier: MIT
"""The stand-alone online launcher of Tekken 5 Rollback and Tekken Tag Rollback (one code base, the game's name,
colours and disc come from games/<id>/profile.json).

    pythonw launcher\\ps2_launcher.pyw [--game t5ps2|tag1]
    python  launcher\\ps2_launcher.pyw --screenshot PNG [--tab N]   (save a picture of the window, then exit)
    python  launcher\\ps2_launcher.pyw --selftest                   (no window, nothing written: settings, paths,
                                                                    the game's switches; exit 1 when one is wrong)

Pages: Build, Play offline, Settings, Play online. Python 3 standard library only (tkinter). Logic is in
ps2core.py. Made from the Tekken 4 Online launcher.
"""
import argparse
import ctypes
import os
import queue
import subprocess
import sys
import threading
import time
import tkinter as tk
import tkinter.font as tkfont
from tkinter import filedialog, messagebox, ttk
from tkinter.scrolledtext import ScrolledText

sys.dont_write_bytecode = True      # never write __pycache__ into the game folder (--selftest stays read-only)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ["PYTHONUTF8"] = "1"
import ps2core as core  # noqa: E402
from gameprofile import P  # noqa: E402

TITLE = P.name
COL = {"ok": "#1a7f37", "warn": "#9a6700", "bad": "#cf222e", "muted": "#57606a", "accent": "#3d8bff",
       "accent_hover": "#2c6fd6", "log_bg": "#0d1117", "log_fg": "#c9d1d9"}


def _fatal(text):
    """A plain message box before any window exists (a folder that was not extracted completely)."""
    try:
        ctypes.windll.user32.MessageBoxW(None, text, TITLE, 0x10)
    except Exception:
        print(text, file=sys.stderr)


try:
    import lobbylink  # noqa: E402
    from lobbylink import theme  # noqa: E402
    from ps2_i18n import N_, t, init, i18n  # noqa: E402
except ImportError as _error:
    if __name__ == "__main__":
        _fatal("%s could not start: a part of this folder is missing.\n\nExtract the whole zip again into a new "
               "folder you can write to.\n\n(%s)" % (TITLE, _error))
        sys.exit(1)
    raise
from scroll_area import VScroll  # noqa: E402
import updater  # noqa: E402
import first_start  # noqa: E402
import graphics_ready  # noqa: E402
import tab_look  # noqa: E402

theme.C.update({k: v for k, v in P.colours.items() if k in theme.C})    # the game's own colours, before any drawing

# Texts for the ways a build can end (core.build_outcome). {disc} is the supported disc.
BUILD_TEXT = {
    "ok": (N_("Build finished. You can play now."), "ok"),
    "cancelled": (N_("Cancelled. Press BUILD GAME again to continue where it stopped."), "warn"),
    "wrong_disc": (N_("This is not the supported disc. Choose the image of your {disc} disc."), "bad"),
    "no_space": (N_("Not enough free disk space. Free up space and press BUILD GAME again."), "bad"),
    "failed": (N_("The build stopped. Press BUILD GAME to try again, or use 'Check my problem'."), "bad"),
    "interrupted": (N_("The last build was interrupted. Press BUILD GAME to continue where it stopped."), "warn"),
}
REBUILD = N_("This version needs the game built once more. Open Build and press BUILD GAME.")
# The steps the build script names; any other step shows the script's own (English) text.
STEP_TEXT = {
    "verify": N_("Checking your disc image"),
    "extract": N_("Unpacking the game files"),
    "translate": N_("Translating the game code"),
    "check": N_("Checking the translated code"),
    "compile": N_("Compiling the game (the long step)"),
    "link": N_("Putting the game together"),
    "publish": N_("Finishing"),
    "finish": N_("Finishing"),
    "graphics": N_("Preparing the graphics, once, up to a minute"),
}


def step_text(name, text):
    return t(STEP_TEXT[name]) if name in STEP_TEXT else text


def fmt_secs(x):
    x = int(x)
    return "%d:%02d" % (x // 60, x % 60) if x < 3600 else "%d:%02d:%02d" % (x // 3600, x % 3600 // 60, x % 60)


def eta_text(seconds):
    """'' while unknown, else 'less than a minute left' / 'about N min left'."""
    if seconds is None:
        return ""
    if seconds < 50:
        return t("less than a minute left")
    return t("about {minutes} min left", minutes=int(round(seconds / 60.0)) or 1)


def disc_message(kind, message):
    """The sentence under the image field for core.accept_iso's (ok, message, kind), in the player's language."""
    if kind == "ok":
        return t("Disc checked: {disc}.", disc=P.disc)
    if kind == "missing":
        return t("This file is not there any more. Choose your {disc} disc image with Browse.", disc=P.disc)
    if kind == "other":
        what = message[len("This image is "):].split(". Only ")[0] if message.startswith("This image is ") else ""
        if what.startswith("another disc (") and what.endswith(")"):
            what = what[len("another disc ("):-1]              # (the sentence below says that, in every language)
        return t("This is another disc: {found}. Only {disc} is supported.", found=what or "?", disc=P.disc)
    if kind == "version":
        return t("This is {disc}, but another pressing: its game program differs from the supported one.",
                 disc=P.disc)
    return t("This file is not a readable PS2 disc image. Choose the image of your {disc} disc.", disc=P.disc)


DISC_COPY = {
    "not_disc": "This file is not a PlayStation 2 disc image.", "bin_missing": "{file} is missing. Put it in the same folder as the .cue file.",
    "no_space": "Not enough space for the ISO. Free {mb} MB on the game’s drive and choose the file again.", "unreadable": "The disc image is damaged or incomplete. Make a fresh copy of your disc.",
    "changed": "The disc image changed while it was read. Choose it again.", "cancelled": "Stopped. Choose your disc image again.",
    "no_write": "The launcher cannot write the ISO to the game folder. Check that you may write there."}


def copy_message(error):
    """The sentence for a .cue or .bin that could not become an ISO (disc_image.DiscImageError)."""
    if error.kind == "not_disc" and error.boot and error.boot != P.boot:
        return disc_message("other", core.other_disc_text(error.boot))
    return t(DISC_COPY[error.kind], file=str(error), mb=error.needed // 1_000_000 + 1)


def auto_iso_choice(right, others):
    """(path to fill in or '', message, colour name) for the Build page's own image search: only a proven image of
    the supported disc is ever filled in."""
    if right:
        return right[0], t("Found {disc} at {path}.", disc=P.disc_title, path=right[0]), "ok"
    if others:
        return ("", t("Found {count} disc image(s), none is {disc}. Choose yours with Browse.",
                      count=len(others), disc=P.disc), "warn")
    return "", t("Choose the image of your {disc} disc with Browse.", disc=P.disc), "muted"


def iso_scan_fill(current, saved, right, others, isfile=os.path.isfile):
    """What the start-up search does with the image field: None = leave it (the player's own choice), else
    (path to fill in or '', message, colour name). A saved path whose file is gone counts as empty."""
    current = (current or "").strip().strip('"')
    stale = bool(current) and current == (saved or "") and not isfile(current)
    if current and not stale:
        return None
    path, msg, colour = auto_iso_choice(right, others)
    if stale:
        msg = t("Your saved image is not there any more: {path}. {hint}", path=current, hint=msg)
        colour = colour if path else "warn"
    return path, msg, colour


def version_line(info):
    """'Both players need: Tekken 5 Rollback <version>, build id <id>.' from core.version_info()."""
    return t("Both players need: {game} {version}, build id {build}.", game=P.name,
             version=info.get("version") or "dev", build=info.get("build_id") or t("(build the game first)"))


def window_title(info):
    version = info.get("version")
    return "%s %s" % (TITLE, version) if version and version != "dev" else TITLE


def enable_dpi_awareness():
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except Exception:
        try:
            ctypes.windll.user32.SetProcessDPIAware()
        except Exception:
            pass


class Slider(tk.Canvas):
    """A 0..100 slider in the launcher's look (ttk's Scale has no dark style): track, filled part, round knob.
    Mouse and arrow keys; `changed(value)` while it moves, `released()` when the player lets go."""

    def __init__(self, parent, px, value=100, changed=None, released=None, ground=None):
        self.px = px
        ground = ground or theme.C["surface"]
        super().__init__(parent, height=px(22), width=px(200), background=ground, highlightthickness=0,
                         takefocus=1, cursor="hand2")
        self.value = max(0, min(100, int(value)))
        self.changed, self.released = changed, released
        self.bind("<Configure>", lambda _e: self.draw())
        self.bind("<Button-1>", self._drag)
        self.bind("<B1-Motion>", self._drag)
        self.bind("<ButtonRelease-1>", lambda _e: self.released and self.released())
        for key, step in (("<Left>", -5), ("<Right>", 5), ("<Down>", -5), ("<Up>", 5), ("<Home>", -100),
                          ("<End>", 100)):
            self.bind(key, lambda _e, d=step: self._step(d))
        self.bind("<FocusIn>", lambda _e: self.draw())
        self.bind("<FocusOut>", lambda _e: self.draw())

    def _span(self):
        r = self.px(8)
        return r, max(r + 1, self.winfo_width() - r)

    def _drag(self, event):
        self.focus_set()
        x0, x1 = self._span()
        self.set(round(100.0 * (min(max(event.x, x0), x1) - x0) / (x1 - x0)))

    def _step(self, delta):
        self.set(self.value + delta)
        if self.released:
            self.released()

    def set(self, value):
        value = max(0, min(100, int(value)))
        if value != self.value:
            self.value = value
            self.draw()
            if self.changed:
                self.changed(value)

    def get(self):
        return self.value

    def draw(self):
        self.delete("all")
        x0, x1 = self._span()
        y = self.winfo_height() / 2.0
        x = x0 + (x1 - x0) * self.value / 100.0
        w = self.px(4)
        self.create_line(x0, y, x1, y, fill=theme.C["raised"], width=w, capstyle="round")
        if x > x0:
            self.create_line(x0, y, x, y, fill=theme.C["accent"], width=w, capstyle="round")
        r = self.px(7)
        ring = theme.C["accent_hi"] if self.focus_get() is self else theme.C["line_hi"]
        self.create_oval(x - r, y - r, x + r, y + r, fill=theme.C["text"], outline=ring, width=max(1, self.px(2)))


class App(tk.Tk):
    def __init__(self, scale=None):
        super().__init__()
        self.settings = core.load_settings()
        init(self.settings.get("language", "auto"))
        info = core.version_info(self.settings)
        self.title(window_title(info))
        # Native releases use the same icon on the window and on the start program. A package that starts with a
        # .cmd has no program to take it from and brings the icon as a file.
        icons = (P.launcher_exe, os.path.join("launcher", "launcher.ico"))
        icon = next((f for f in (os.path.join(core.ROOT, name) for name in icons)
                     if f.lower().endswith((".exe", ".ico")) and os.path.isfile(f)), None)
        try:
            if icon:
                self.iconbitmap(default=icon)
            else:
                self._source_icon()
        except tk.TclError:
            self._source_icon()
        scale = scale or max(1.0, float(self.tk.call("tk", "scaling")) * 72 / 96)
        # Keep a usable logical viewport on small high-DPI displays.
        available = max(800, self.winfo_screenwidth() - 40)
        scale = min(scale, available / 900)
        self.tk.call("tk", "scaling", scale * 96 / 72)
        self.theme = theme
        self.th = theme.apply(self)
        theme.bind_return_on_buttons(self)
        self.px = px = self.th.px
        self.geometry("%dx%d" % (min(px(1080), available), min(px(840), self.winfo_screenheight() - 80)))
        self.minsize(min(px(900), available), min(px(720), self.winfo_screenheight() - 80))
        self.wrap = px(795)
        self.configure(background=theme.C["bg"])
        for key in ("ok", "warn", "bad", "muted", "accent"):
            COL[key] = theme.C[key]
        COL["accent_hover"] = theme.C["accent_hi"]
        self.q = queue.Queue()
        self.game = None              # core.GameRun while the game runs
        self.build_proc = None
        self.build_busy = False
        self.build_progress = None
        self._cancelled = False
        self.build_timer = None
        self._closing = False
        self._loading_timer = None
        self._close_after_build = False
        self.prereq_ok = True
        self.graphics = graphics_ready.Preparation(lambda percent, code: self.post("graphics", percent, code))
        self._graphics_step = False         # it is the last step of a build that just finished
        self._graphics_timer = None
        self.style = ttk.Style(self)
        self.option_add("*Text.Font", self.th.fonts["mono"])
        self._header(info)
        self.nb = ttk.Notebook(self, style="Main.TNotebook")
        self.nb.pack(fill="both", expand=True, padx=12, pady=(4, 0))
        self.tabs = {}
        for key, label in (("build", t("Build")), ("play", t("Play offline")), ("settings", t("Settings")),
                           ("online", t("Play online"))):
            f = ttk.Frame(self.nb)
            self.nb.add(f, text=f"  {label}  ")
            self.tabs[key] = f
        self.tab_build, self.tab_play, self.tab_set, self.tab_online = self.tabs.values()
        self.tab_lobby = self.tab_online
        self.online = None
        self.scrolls = {}
        self._build_build()
        self._build_play()
        self._build_settings()
        tab_look.apply(self)
        self.tab_lobby.bind("<Map>", self._show_lobby, add="+")
        self.nb.bind("<<NotebookTabChanged>>", self._tab_changed, add="+")
        bar = ttk.Frame(self, padding=(16, 4))
        bar.pack(fill="x", side="bottom", before=self.nb)
        self.version_shown = tk.StringVar()
        ttk.Label(bar, style="Muted.TLabel", textvariable=self.version_shown).pack(side="right", padx=(12, 0))
        self.status_shown = tk.StringVar(value=self.status.get())
        self.status_label = ttk.Label(bar, textvariable=self.status_shown, style="Muted.TLabel")
        self.status_label.pack(side="left", fill="x", expand=True)
        self.status.trace_add("write", lambda *_: self._fit_status())
        self.status_label.bind("<Configure>", lambda _e: self._fit_status(), add="+")

        import controls_ui
        controls_ui.install(self)
        self.protocol("WM_DELETE_WINDOW", self.on_close)
        warn = self.settings.pop("_warning", None)
        if warn:
            self.after(300, lambda: messagebox.showwarning(
                TITLE, t("Settings were damaged. Defaults are active. The old file is settings.json.bad.")))
        self._rebuild_hint()
        self._interrupted_build()
        self.refresh_play()
        self.pump_timer = self.after(100, self.pump)
        # first start: no game yet -> show the Build page
        self.nb.select(self.tab_build if core.play_problems(self.settings) else self.tab_play)
        threading.Thread(target=self._auto_iso, daemon=True).start()
        threading.Thread(target=self._prereq_check, daemon=True).start()

    def _source_icon(self):
        image = tk.PhotoImage(master=self, width=32, height=32)
        image.put(P.colours["icon_bg"], to=(0, 0, 32, 32))
        for y in range(6, 26):
            x = 11 - (y - 6) // 3
            for dx, colour in ((0, "icon_bar"), (9, "icon_fg")):
                image.put(P.colours[colour], to=(x + dx, y, x + dx + 6, y + 1))
        self.iconphoto(True, image)

    def _header(self, info):
        px, th = self.px, self.th
        version = info.get("version")
        sub = t("native Windows build  ·  launcher {version}", version=version if core.IS_RELEASE else "dev")
        head = theme.Band(self, height=52)
        head.pack(fill="x")
        head.pack_propagate(False)
        first, _, last = P.name.rpartition(" ")
        h, x, m = px(52), px(18), px(26)
        theme.draw_mark(head, x, (h - m) / 2.0, m)
        x += m + px(10)
        for text, font, col in ((first + " ", th.fonts["brand"], theme.C["text"]),
                                (last, th.fonts["brand"], theme.C["accent_hi"]),
                                (sub.upper(), th.fonts["caps"], theme.C["muted"])):
            if font is th.fonts["caps"]:
                x += px(16)
            head.create_text(x, h / 2.0 + (px(2) if font is th.fonts["caps"] else 0), text=text, anchor="w",
                             fill=col, font=font)
            x += font.measure(text)
        head.configure(width=x + px(24))
        self.status = tk.StringVar(value="")
        self.updater = updater.attach(self, head, t, busy=self.busy)
        self.updater.pack(side="right", padx=(0, px(16)))
        self.discord_btn = None
        if P.release["discord"].startswith("https://discord.gg/"):
            self.discord_btn = ttk.Button(head, text=t("Discord"), command=self.open_discord, cursor="hand2")
            self.discord_btn.pack(side="right", padx=(0, px(16)))

    # ------------------------------------------------------------ small parts
    def _show_lobby(self, event):
        if self.online is None:
            try:
                from ps2_online import OnlineTab
                self.online = OnlineTab(self.tab_lobby, self)
                # The client also runs in wider standalone windows. Wrap long
                # introductory text to our smallest supported viewport.
                pending = [self.tab_lobby]
                while pending:
                    widget = pending.pop()
                    if isinstance(widget, ttk.Label) and str(widget.cget("wraplength")) in ("", "0") \
                            and widget.winfo_reqwidth() > self.wrap:
                        widget.configure(wraplength=self.wrap)
                    pending.extend(widget.winfo_children())
            except Exception as error:      # a damaged lobby folder must not take Build and Play with it
                self.online = False
                ttk.Label(self.tab_lobby, wraplength=self.wrap, justify="left", style="Muted.TLabel",
                          text=t("The online page could not be opened. Extract the whole release zip again.")
                          + "\n\n%s: %s" % (type(error).__name__, error)).pack(anchor="w", padx=24, pady=24)
                return
        if self.online:
            self.online.on_show()

    def _tab_changed(self, event):
        if event.widget == self.nb and self.nb.select() == str(self.tab_set):
            self.update_settings_notes()
        elif event.widget == self.nb and self.nb.select() == str(self.tab_play):
            self.refresh_play()

    def set_status(self, text):
        self.status.set(text)

    def _fit_status(self):
        text = self.status.get()
        try:
            avail = self.status_label.winfo_width()
            if avail <= 1:
                self.status_shown.set(text)
                return
            name = ttk.Style(self).lookup("Muted.TLabel", "font") or "TkDefaultFont"
            font = tkfont.Font(root=self, font=name)
            if font.measure(text) <= avail:
                self.status_shown.set(text)
                return
            lo, hi = 0, len(text)
            while lo < hi:                         # the longest start that fits with the "..."
                mid = (lo + hi + 1) // 2
                if font.measure(text[:mid].rstrip() + "…") <= avail:
                    lo = mid
                else:
                    hi = mid - 1
            self.status_shown.set(text[:lo].rstrip() + "…")
        except tk.TclError:
            pass

    def open_discord(self):
        import webbrowser
        webbrowser.open(P.release["discord"])

    def open_ip(self):
        """The lobby page's 'Play by IP' has no window here yet."""
        return None

    def open_controls(self):
        import controls_ui
        return controls_ui.open_controls(self)

    def check_problem(self):
        import problem_check_ui
        return problem_check_ui.check_problem(self)

    def report_problem(self):
        import problem_report_ui
        return problem_report_ui.report_problem(self)

    report = report_problem

    def first_start_hint(self):
        first_start.show_controls_hint(self.settings, lambda text: messagebox.showinfo(TITLE, text, parent=self),
                                       self.save)

    def busy(self):
        online = getattr(self, "online", None)
        return bool(self.game or self.build_busy or (online and online.busy()))

    def stop_search(self):
        if self.online:
            self.online.stop_search()

    def _leave_idle_lobby(self):
        if self.online and self.online.client:
            self.online.do_logout(prompt=False)

    def post(self, kind, *a):
        self.q.put((kind, a))

    def save(self):
        try:
            core.save_settings(self.settings)
        except OSError as e:
            messagebox.showerror(TITLE, t("Could not save settings.json.") + "\n" + str(e))

    def pump(self):
        try:
            while True:
                kind, a = self.q.get_nowait()
                getattr(self, "ev_" + kind)(*a)
        except queue.Empty:
            pass
        finally:                    # an error in one message must not leave a window that no longer answers
            if not self._closing:
                self.pump_timer = self.after(100, self.pump)

    def open_path(self, path, folder=False):
        try:
            if folder:
                os.makedirs(path, exist_ok=True)
            if not os.path.exists(path):
                messagebox.showinfo(TITLE, t("Nothing there yet.") + "\n" + path)
                return
            os.startfile(path)
        except OSError as e:
            messagebox.showerror(TITLE, t("Could not open the file or folder.") + "\n" + str(e))

    # ============================================================ Play page
    def _build_play(self):
        tab = self.tab_play
        box = ttk.Frame(tab, padding=24)
        box.pack(fill="both", expand=True)
        ttk.Label(box, text=t("Play offline"), style="H1.TLabel").pack(anchor="w")
        ttk.Label(box, style="Muted.TLabel", wraplength=self.wrap, justify="left",
                  text=t("Arcade, Versus, Practice and the other modes on this PC.")).pack(anchor="w", pady=(2, 0))
        self.to_online_btn = ttk.Button(box, text=t("Play online against other people"), style="Link.TButton",
                                        cursor="hand2", command=lambda: self.nb.select(self.tabs["online"]))
        self.to_online_btn.pack(anchor="w")
        self.lbl_ready = ttk.Label(box, wraplength=self.wrap, justify="left")
        self.lbl_ready.pack(anchor="w", pady=(6, 14))
        row = ttk.Frame(box)
        row.pack(anchor="w")
        self.btn_play = ttk.Button(row, style="Hero.TButton", command=self.on_play)
        self.btn_play.pack(side="left")
        self.btn_stop = ttk.Button(row, text=t("Stop game"), command=self.on_stop)
        self.btn_stop.pack(side="left", padx=10)
        self.btn_set = ttk.Button(row, text=t("Settings"), command=lambda: self.nb.select(self.tab_set))
        self.btn_set.pack(side="left")
        ttk.Button(row, text=t("Set up controllers…"), command=self.open_controls).pack(side="left", padx=8)
        self.lbl_last = ttk.Label(box, wraplength=self.wrap, justify="left", style="H2.TLabel")
        self.lbl_last.pack(anchor="w", pady=(14, 4))
        self.lbl_summary = ttk.Label(box, style="Muted.TLabel", wraplength=self.wrap)
        self.lbl_summary.pack(anchor="w", pady=(0, 4))
        links = ttk.Frame(box)
        links.pack(anchor="w", pady=(4, 0))
        self.btn_log = ttk.Button(links, text=t("Open newest game log"),
                                  command=lambda: self.open_path(core.LAST_RUN_LOG))
        self.btn_log.pack(side="left")
        self.btn_save = ttk.Button(links, text=t("Open saves folder"),
                                   command=lambda: self.open_path(core.SAVE_DIR, folder=True))
        self.btn_save.pack(side="left", padx=8)
        self.btn_report = ttk.Button(links, text=t("Report a problem..."), command=self.report_problem)
        self.btn_report.pack(side="left")
        ttk.Button(links, text=t("Check my problem..."), command=self.check_problem).pack(side="left", padx=8)
        self.txt_crash = tk.Text(box, height=7, wrap="char", bg=COL["log_bg"], fg=COL["log_fg"],
                                 font=("Consolas", 9), relief="flat")

    def _resolution(self, key):
        return {"auto": t("Auto"), "lowest": t("Lowest"), "lower": t("Low"), "native": t("Native")}.get(key, core.RES_LABEL.get(key, key))

    def refresh_play(self):
        if self._graphics_timer is None and not self._closing:      # the start, another setting, a game that ended
            self._graphics_timer = self.after(1500, self.prepare_graphics)
        s = self.settings
        problems = core.play_problems(s)
        if getattr(self, "online", None):
            self.online._set_actions()
        running = self.game is not None
        loading = running and self._game_loading()
        ok = not problems and not self.busy()
        self.btn_play.config(state="normal" if ok else "disabled",
                             text=t("Starting…") if loading else t("Running…") if running else t("PLAY OFFLINE"))
        self.btn_stop.config(state="normal" if running else "disabled")
        if running:
            self.lbl_ready.config(text=t("Close the game window to quit."), foreground=COL["muted"])
        elif self.build_busy:
            self.lbl_ready.config(text=t("Building the game…"), foreground=COL["warn"])
        elif problems:
            kind = problems[0][0]
            text = {"folder": t("This folder is incomplete. Extract the whole release zip again into a new folder."),
                    "build": t("Open Build, choose your {disc} disc image and press BUILD GAME.", disc=P.disc_title),
                    "rebuild": t(REBUILD),
                    "disc": t("Your disc image is not where it was. Open Build and choose it again.")}[kind]
            self.lbl_ready.config(text=text, foreground=COL["bad"])
        else:
            self.lbl_ready.config(text=t("Ready to play"), foreground=COL["ok"])
        info = core.version_info(s)
        self.version_shown.set(t("Build id {build}", build=info["build_id"]) if info["build_id"] else "")
        self.lbl_summary.config(text=t("Resolution {res}   •   Sound {sound}   •   {aspect}",
                                       res=self._resolution(s["resolution"]),
                                       sound=t("on") if s["sound"] else t("off"), aspect=t("16:9 (stretched)") if s["aspect"] == "stretched" else s["aspect"])
                                + ("   •   " + t("Fullscreen") if s["fullscreen"] else ""))
        lr = s.get("last_run")
        if running:
            self.lbl_last.config(text=t("The game is starting. This can take up to a minute.") if loading
                                 else t("The game is running."), foreground=COL["muted"] if loading else COL["ok"])
        elif isinstance(lr, dict):
            note = lr.get("note", "")
            code = lr.get("exit", 0) & 0xFFFFFFFF
            if note == "stopped from the launcher":
                note = t("stopped from the launcher")
            elif code == 0:
                note = t("closed normally")
            elif code == 6:
                note = t("the game stopped responding and was closed")
            elif code == 7:
                note = t("the game window was closed during an online match")
            elif code == 13:
                note = t("no usable graphics were found")
            else:
                note = t("stopped unexpectedly ({code})", code="0x%08X" % code)
            status = t("{time} · {duration} · {note} (exit code {code})", time=lr.get("time", "?"),
                       duration=fmt_secs(lr.get("seconds", 0)), note=note, code=lr.get("exit", 0))
            self.lbl_last.config(text="\n".join((status, t("Log") + " · " + str(lr.get("log", core.LAST_RUN_LOG)))),
                                 foreground=COL["ok"] if lr.get("ok") else COL["bad"])
        else:
            self.lbl_last.config(text=t("No offline games played yet."), foreground=COL["muted"])
        if running or not (isinstance(lr, dict) and not lr.get("ok")):
            self.txt_crash.pack_forget()

    def _game_loading(self):
        """Is the running game (offline or online) still before its first picture? While it is, the page looks again."""
        if not getattr(self.game, "loading", bool)():
            return False
        if not self._loading_timer:
            self._loading_timer = self.after(500, self._look_again)
        return True

    def _look_again(self):
        self._loading_timer = None
        if not self._closing:
            self.refresh_play()

    def on_play(self):
        s = self.settings
        if core.play_problems(s) or self.busy():
            self.refresh_play()
            return
        holder = core.run_lock_holder()
        if holder:
            messagebox.showwarning(TITLE, t("The game is already running in this folder. Close it first."))
            return
        self._leave_idle_lobby()
        self.first_start_hint()
        run = core.GameRun(s)
        try:
            run.start()
        except OSError as e:
            messagebox.showerror(TITLE, t("The game could not be started.") + "\n%s\n\n%s" % (e, run.exe))
            return
        self.game = run
        self.refresh_play()
        threading.Thread(target=lambda: self.post("game_done", run, run.wait()), daemon=True).start()

    def on_stop(self):
        if self.game:
            self.game.stop()

    def ev_game_done(self, run, rec):
        if self.game is run:
            self.game = None
        self.settings["last_run"] = rec
        self.save()
        self.refresh_play()
        if not rec["ok"]:
            self.show_crash(rec)

    def show_crash(self, rec):
        lines = core.tail_lines(rec["log"], 14)
        self.txt_crash.config(state="normal")
        self.txt_crash.delete("1.0", "end")
        self.txt_crash.insert("end", "\n".join(lines) if lines else t("The log is empty."))
        self.txt_crash.config(state="disabled")
        self.txt_crash.pack(fill="both", expand=True, pady=(4, 0))
        self.nb.select(self.tab_play)
        code = rec["exit"] & 0xFFFFFFFF
        if code == 13:
            text = t("The game found no usable graphics. Update your graphics driver, or choose another renderer "
                     "under Settings.")
        elif code == 6:
            text = t("The game stopped responding and was closed. Use 'Check my problem' on this page.")
        else:
            text = t("The game stopped unexpectedly after {duration} ({code}). "
                     "Include the log when reporting the problem.",
                     duration=fmt_secs(rec["seconds"]), code="0x%08X" % code)
        messagebox.showerror(TITLE, text + "\n\n" + rec["log"])

    # ============================================================ Build page
    def _build_build(self):
        tab = self.tab_build
        tab.columnconfigure(0, weight=1)
        files = ttk.LabelFrame(tab, text="  " + t("Your game") + "  ", padding=(12, 6))
        files.grid(row=0, column=0, sticky="we", padx=8, pady=(8, 4))
        files.columnconfigure(1, weight=1)
        self.var_iso = tk.StringVar(value=self.settings.get("iso", ""))
        ttk.Label(files, text=t("Disc image") + " (ISO, BIN/CUE)").grid(row=0, column=0, sticky="w", padx=(0, 8))
        self.ent_iso = ttk.Entry(files, textvariable=self.var_iso)
        self.ent_iso.grid(row=0, column=1, sticky="we")
        ttk.Button(files, text=t("Browse…"), command=self.on_browse).grid(row=0, column=2, padx=(8, 0))
        self.btn_verify = ttk.Button(files, text=t("Check disc"), command=self.on_verify)
        self.btn_verify.grid(row=0, column=3, padx=(8, 0))
        self.lbl_iso = ttk.Label(files, style="Muted.TLabel", justify="left", wraplength=self.px(610),
                                 text=t("You need your own {disc} disc as an image file. It stays where it is: "
                                        "the game reads it while you play.", disc=P.disc))
        self.lbl_iso.grid(row=1, column=1, columnspan=3, sticky="we", pady=(2, 4))
        # the folder's parts
        tools = ttk.LabelFrame(tab, text="  " + t("This folder") + "  ", padding=(12, 6))
        tools.grid(row=1, column=0, sticky="we", padx=8, pady=4)
        tools.columnconfigure(0, weight=1)
        self.tools_tv = ttk.Treeview(tools, columns=("state", "detail"), show="tree headings", height=6,
                                     selectmode="none")
        self.tools_tv.heading("#0", text=t("Needed"))
        self.tools_tv.heading("state", text="")
        self.tools_tv.heading("detail", text=t("Found"))
        self.tools_tv.column("#0", width=self.px(310), stretch=False)
        self.tools_tv.column("state", width=self.px(110), stretch=False, anchor="center")
        self.tools_tv.column("detail", width=self.px(300))
        self.tools_tv.tag_configure("bad", foreground=COL["bad"])
        self.tools_tv.tag_configure("good", foreground=theme.C["text"])
        self.tools_sum = tk.StringVar(value=t("Checking…"))
        self.tools_sum_lbl = ttk.Label(tools, textvariable=self.tools_sum, wraplength=self.px(560), justify="left")
        self.tools_sum_lbl.grid(row=0, column=0, sticky="w")
        btns = ttk.Frame(tools)
        btns.grid(row=0, column=1, sticky="e")
        self.details_btn = ttk.Button(btns, text=t("Details"), command=self.toggle_tools)
        self.details_btn.pack(side="left")
        ttk.Button(btns, text=t("Check again"), command=self.refresh_prereqs).pack(side="left", padx=(8, 0))
        self.tools_shown = False
        # build
        b = ttk.LabelFrame(tab, text="  " + t("Build") + "  ", padding=(12, 6))
        b.grid(row=2, column=0, sticky="we", padx=8, pady=4)
        b.columnconfigure(0, weight=1)
        self.lbl_step = ttk.Label(b, text="", style="H3.TLabel", wraplength=self.px(760), justify="left")
        self.lbl_step.grid(row=0, column=0, columnspan=2, sticky="w")
        self.bar = ttk.Progressbar(b, maximum=1000)
        self.bar.grid(row=1, column=0, columnspan=2, sticky="we", pady=(6, 2))
        self.lbl_build = ttk.Label(b, style="Muted.TLabel", wraplength=self.px(520), justify="left", text=t(
            "Press BUILD GAME once. It makes the game from your disc on this PC and takes a few minutes; "
            "nothing is downloaded."))
        self.lbl_build.grid(row=2, column=0, sticky="w")
        self.lbl_prog = ttk.Label(b, style="Muted.TLabel")
        self.lbl_prog.grid(row=2, column=1, sticky="ne")
        row = ttk.Frame(b)
        row.grid(row=3, column=0, columnspan=2, sticky="we", pady=(8, 2))
        self.btn_build = ttk.Button(row, text=t("BUILD GAME"), style="Hero.TButton", command=self.on_build)
        self.btn_build.pack(side="left")
        self.btn_cancel = ttk.Button(row, text=t("Cancel"), command=self.on_cancel, state="disabled")
        self.btn_cancel.pack(side="left", padx=8)
        ttk.Button(row, text=t("Open build log"), command=lambda: self.open_path(core.BUILD_LOG)).pack(side="right")
        ttk.Button(row, text=t("Report a problem..."), command=self.report_problem).pack(side="right", padx=8)
        self.check_btn = ttk.Button(row, text=t("Check my problem..."), command=self.check_problem)
        # log
        tab.rowconfigure(3, weight=1)
        self.log = ScrolledText(tab, height=6, font=("Consolas", 9), bg=theme.C["surface"], fg=theme.C["muted"],
                                insertbackground=theme.C["muted"], relief="flat", state="disabled", wrap="none")
        self.log.grid(row=3, column=0, sticky="nsew", padx=8, pady=(4, 8))
        self.log.tag_configure("step", foreground=theme.C["info"])
        self.log.tag_configure("err", foreground="#ff7b72")
        self.log.tag_config("ok", foreground=COL["ok"])
        # the dark theme's thin scroll bar instead of the light Windows one
        self.log.configure(padx=8, pady=6, highlightthickness=0)
        self.log.vbar.pack_forget()
        sb = ttk.Scrollbar(self.log.frame, orient="vertical", command=self.log.yview)
        sb.pack(side="right", fill="y", before=self.log._w)
        self.log.configure(yscrollcommand=sb.set)
        self.log.frame.configure(bg=theme.C["surface"], highlightthickness=1,
                                 highlightbackground=theme.C["line"], highlightcolor=theme.C["line"])

    def _auto_iso(self):
        """Background thread. A saved image is kept (a proven other disc gets a hint); otherwise only a proven
        image of the supported disc from Downloads / Desktop / Documents / this folder is filled in."""
        saved = self.settings.get("iso")
        if saved and os.path.isfile(saved):
            ok, msg, kind = core.accept_iso(saved)
            self.post("iso_saved", saved, ok, msg, kind)
            return
        right, others = core.scan_isos()
        self.post("iso_scan", right, others)

    def ev_iso_saved(self, path, ok, msg, kind):
        if self.var_iso.get().strip().strip('"') == path and not self.build_busy:
            self._iso_note(disc_message(kind, msg), "ok" if ok else "bad")
            if not ok and self.settings.get("iso") == path:
                self.settings["iso"] = ""
                self.refresh_play()
                self.nb.select(self.tab_build)

    def ev_iso_scan(self, right, others):
        # The player chose or typed one meanwhile: never overwrite it. A saved path whose file is gone is no choice.
        fill = iso_scan_fill(self.var_iso.get(), self.settings.get("iso"), right, others)
        if fill is None:
            return
        path, msg, colour = fill
        if path:
            self.var_iso.set(path)
        self._iso_note(msg, colour)

    def _iso_note(self, text, colour):
        self.lbl_iso.config(text=text, foreground=COL[colour])

    def on_browse(self):
        if self.build_busy:
            return
        patterns = " ".join("*." + e for e in P.extensions + ["cue", "bin"])
        p = filedialog.askopenfilename(title=t("Choose your {disc} disc image", disc=P.disc_title),
                                       filetypes=[(t("Disc image") + " (ISO, BIN/CUE)", patterns), (t("All files"), "*.*")])
        if p:
            self.var_iso.set(os.path.normpath(p))
            self.on_verify()            # saves the path only when it is the supported disc

    def on_verify(self):
        path = self.var_iso.get().strip().strip('"')
        if not path:
            self._iso_note(t("Choose your disc image first."), "bad")
            return
        self._iso_note(t("Checking the disc image..."), "muted")
        self.btn_verify.config(state="disabled")
        threading.Thread(target=self._verify, args=(path,), daemon=True).start()

    def _verify(self, path):
        """Background thread: a .cue or .bin becomes an ISO first; the field and the settings then name the ISO."""
        shown = [-1]

        def progress(done, total):
            percent = done * 100 // total
            if percent != shown[0]:
                shown[0] = percent
                self.post("iso_making", path, percent)
        try:
            iso = core.usable_iso(path, progress)
        except core.disc_image.DiscImageError as error:
            self.post("iso_refused", path, copy_message(error))
            return
        except Exception as error:  # noqa: BLE001 -- the button must come back
            self.post("iso_refused", path, str(error))
            return
        if iso != path:
            self.post("iso_made", path, iso)
        self.post("verified", iso, *core.accept_iso(iso))

    def ev_iso_making(self, path, percent):
        if self.var_iso.get().strip().strip('"') == path:
            self._iso_note(t("Making an ISO from your disc image: {percent}%. Your files stay as they are.", percent=percent), "muted")

    def ev_iso_made(self, path, iso):
        if self.var_iso.get().strip().strip('"') == path:
            self.var_iso.set(iso)

    def ev_iso_refused(self, path, text):
        self.btn_verify.config(state="normal")
        self._build_next = False
        if self.var_iso.get().strip().strip('"') == path:
            self._iso_note(text, "bad")

    def ev_verified(self, path, ok, msg, kind):
        self.btn_verify.config(state="normal")
        build, self._build_next = getattr(self, "_build_next", False), False
        if self.build_busy or self.var_iso.get().strip().strip('"') != path:
            return
        self._iso_note(disc_message(kind, msg), "ok" if ok else "bad")
        if ok:
            self.settings["iso"] = path
            self.save()
            self.refresh_play()
            if build:
                self.on_build()

    def _prereq_check(self):
        self.post("prereqs", core.check_prereqs())

    def refresh_prereqs(self):
        threading.Thread(target=self._prereq_check, daemon=True).start()

    def toggle_tools(self):
        self.tools_shown = not self.tools_shown
        if self.tools_shown:
            self.tools_tv.grid(row=1, column=0, columnspan=2, sticky="we", pady=4)
        else:
            self.tools_tv.grid_remove()

    def ev_prereqs(self, items):
        self.prereq_ok = all(i["ok"] for i in items)
        self.tools_tv.delete(*self.tools_tv.get_children())
        for item in items:
            ok = item["ok"]
            self.tools_tv.insert("", "end", text=t(item["name"]), values=("✔" if ok else "✖", item["detail"]),
                                 tags=("good" if ok else "bad",))
        self.tools_sum.set(t("Complete: everything the build needs is in this folder.") if self.prereq_ok else
                           t("This folder is incomplete. Extract the whole release zip again into a new folder."))
        self.tools_sum_lbl.configure(foreground=COL["ok"] if self.prereq_ok else COL["bad"])
        if not self.prereq_ok and not self.tools_shown:
            self.toggle_tools()

    def log_add(self, text, tag=None):
        self.log.config(state="normal")
        self.log.insert("end", text + "\n", tag)
        n = int(self.log.index("end-1c").split(".")[0])
        if n > 4000:
            self.log.delete("1.0", "%d.0" % (n - 4000))
        self.log.see("end")
        self.log.config(state="disabled")

    def update_bar(self):
        p = self.build_progress
        if not p:
            return
        self.bar.config(value=10 * p.percent)
        parts = ["%d %%" % p.percent, fmt_secs(p.elapsed())]
        left = eta_text(p.eta()) if self.build_busy else ""
        if left:
            parts.append(left)
        self.lbl_prog.config(text="   ".join(parts))
        if p.step:
            k, n, name, text = p.step
            self.lbl_step.config(text=t("Step {k} of {n}", k=k, n=n) + " · " + step_text(name, p.text or text))
        elif p.text:
            self.lbl_step.config(text=p.text)

    def _interrupted_build(self):
        """Let the player resume after a crash or power cut."""
        left = core.interrupted_build()
        if left is None:
            return
        last = self.settings.get("last_build")
        if not (isinstance(last, dict) and last.get("ok")) or not core.game_built():
            text, colour = BUILD_TEXT["interrupted"]
            self.lbl_build.config(text=t(text), foreground=COL[colour])

    def _rebuild_hint(self):
        if core.game_outdated():
            self.lbl_build.config(text=t(REBUILD), foreground=COL["warn"])

    def on_build(self):
        if self.build_busy:
            return
        if self.busy() or core.active_build() or core.run_lock_holder():
            messagebox.showinfo(TITLE, t("Close the game or stop the online session before building."))
            return
        iso = self.var_iso.get().strip().strip('"')
        if not iso or not os.path.isfile(iso):
            text = t("Choose the image of your {disc} disc with Browse.", disc=P.disc)
            self._iso_note(text, "bad")
            messagebox.showinfo(TITLE, text)
            return
        if core.disc_image.convertible(iso):      # the build goes on by itself when the ISO is there
            if str(self.btn_verify["state"]) != "disabled":
                self.on_verify()
            self._build_next = True
            return
        ok, msg, kind = core.accept_iso(iso)      # saved only when it is the supported disc
        if not ok:
            text = disc_message(kind, msg)
            self._iso_note(text, "bad")
            messagebox.showinfo(TITLE, text)
            return
        self._iso_note(disc_message(kind, msg), "ok")
        self.settings["iso"] = iso
        self.save()
        script = core.build_script()
        if not os.path.isfile(script):
            messagebox.showerror(TITLE, t("This folder is incomplete. Missing file") + "\n" + script)
            return
        self._leave_idle_lobby()
        self._graphics_step = False
        self.graphics.stop()
        self.build_proc = None
        self.build_busy, self._cancelled = True, False
        self.build_progress = core.BuildProgress()
        self.btn_build.config(state="disabled")
        self.btn_cancel.config(state="normal")
        self.check_btn.pack_forget()
        self.lbl_build.config(text=t("Building the game… You can keep using the PC; do not move the disc image."),
                              foreground=COL["warn"])
        self.lbl_step.config(text=t("Starting…"))
        self.bar.config(value=0)
        self.log.config(state="normal")
        self.log.delete("1.0", "end")
        self.log.config(state="disabled")
        self.refresh_play()
        cmd = core.build_command(iso)
        self.log_add("> " + " ".join('"%s"' % c if " " in c else c for c in cmd), "step")
        threading.Thread(target=self._build_thread, args=(cmd,), daemon=True).start()
        self.build_timer = self.after(1000, self._tick)

    def _tick(self):
        if self.build_busy:
            self.update_bar()
            self.build_timer = self.after(1000, self._tick)

    def _build_thread(self, cmd):
        proc = None
        code = 1
        try:
            self.build_proc = proc = core.start_build(cmd)
            if self._cancelled:
                core.kill_tree(proc)
            for raw in iter(proc.stdout.readline, b""):
                self.post("bline", raw.decode("utf-8", "replace").rstrip("\r\n"))
            code = proc.wait()
        except (OSError, ValueError, subprocess.SubprocessError) as e:
            core.kill_tree(proc)
            self.post("bline", "ERROR " + t("Could not start Python.") + " " + str(e))
        finally:
            core.close_build(proc)
            self.post("bdone", code)

    def ev_bline(self, line):
        kind = self.build_progress.feed(line) if self.build_progress else None
        tag = {"step": "step", "result": "ok" if line.startswith("BUILD OK") else "err"}.get(kind)
        if kind is None and line.startswith(("ERROR", "FAILED", "Traceback")):
            tag = "err"
        if kind != "progress":                 # the bar shows those; the log would only fill up with them
            self.log_add(line, tag)
        self.update_bar()

    def ev_bdone(self, code):
        if self.build_timer is not None:
            self.after_cancel(self.build_timer)
            self.build_timer = None
        self.build_busy = False
        self.build_proc = None
        self.btn_build.config(state="normal")
        self.btn_cancel.config(state="disabled")
        kind, reason = core.build_outcome(code, self.build_progress, self._cancelled)
        self._cancelled = False
        if kind == "ok":
            self.build_progress.percent = 100
        self.update_bar()
        text, colour = BUILD_TEXT[kind]
        msg = t(text, disc=P.disc) if "{disc}" in text else t(text)
        if kind == "failed":
            msg += "\n" + t("Log") + " · " + core.BUILD_LOG
        self.lbl_build.config(text=msg, foreground=COL[colour])
        if kind in ("failed", "no_space"):
            self.check_btn.pack(side="left")
        if kind == "wrong_disc":
            self._iso_note(msg, "bad")
        self.settings["last_build"] = {"time": time.strftime("%Y-%m-%d %H:%M:%S"), "ok": kind == "ok", "code": code,
                                       "reason": reason, "log": core.BUILD_LOG}
        self.save()
        if self._close_after_build:
            self.on_close()
            return
        self.refresh_play()
        self.update_settings_notes()
        threading.Thread(target=self._prereq_check, daemon=True).start()
        if self._closing:
            return
        if kind == "ok":
            # The build counts already. What follows only saves the first match a wait.
            self._graphics_step = self.prepare_graphics(again=True)
            if self._graphics_step:
                self.lbl_step.config(text=step_text("graphics", ""))
                self.ev_graphics(0, None)
            else:
                self._build_done()
        elif kind == "failed":
            messagebox.showerror(TITLE, t("The build stopped.") + "\n\n" + self.last_error_hint() + "\n\n"
                                 + t("Log") + "\n" + core.BUILD_LOG)
        elif kind != "cancelled":
            messagebox.showwarning(TITLE, msg)

    def _build_done(self):
        self.update_bar()
        self.lbl_step.config(text=t("Done"))
        if self.nb.select() == str(self.tab_build):
            self.nb.select(self.tab_play)

    def prepare_graphics(self, again=False):
        """In the background, when the last preparation does not fit any more (graphics_ready.py). `again`: also after
        one that failed. True while one runs."""
        self._graphics_timer = None
        if self._closing or self.build_busy or self.game or core.play_problems(self.settings):
            return False
        return self.graphics.start(self.settings, again)

    def ev_graphics(self, percent, code):
        if not self._graphics_step:
            return
        if code is None:
            self.bar.config(value=10 * percent)
            self.lbl_prog.config(text="%d %%" % percent)
        else:                               # whatever it says: the build is finished
            self._graphics_step = False
            self._build_done()

    def last_error_hint(self):
        txt = [x for x in self.log.get("1.0", "end").splitlines() if x.strip()]
        for i, line in enumerate(txt):
            if line.startswith(("ERROR", "FAILED")):
                return "\n".join(txt[i:i + 4])
        return "\n".join(txt[-5:])

    def on_cancel(self):
        if self.build_busy and not self._cancelled:
            if messagebox.askyesno(TITLE, t("Stop the build? You can resume it later.")):
                if not self.build_busy:
                    return
                self._cancelled = True
                self.btn_cancel.config(state="disabled")
                core.kill_tree(self.build_proc)

    # ============================================================ Settings page
    def _build_settings(self):
        tab = self.tab_set
        self.settings_scroll = VScroll(tab, self.px)
        box = ttk.Frame(self.settings_scroll.inner, padding=(24, 16))
        box.pack(fill="both", expand=True)
        left = ttk.Frame(box)
        left.grid(row=0, column=0, sticky="nwe", padx=(0, 12))
        box.columnconfigure((0, 1), weight=1, uniform="sides")
        right = ttk.Frame(box)
        right.grid(row=0, column=1, sticky="nwe")

        def group(parent, title):
            frame = ttk.LabelFrame(parent, text="  " + title + "  ", padding=(12, 6))
            frame.pack(fill="x", pady=(0, 6))
            return frame

        s = self.settings
        self.options = {}

        def toggle(parent, key, label):
            value = self.options[key] = tk.BooleanVar(value=bool(s[key]))
            button = ttk.Checkbutton(parent, text=label, variable=value, style=self.wrap_style("TCheckbutton", 330),
                                     command=self.on_setting)
            button.pack(anchor="w", pady=2)
            return button

        def radios(parent, key, choices, per_row=3):
            var = self.options[key] = tk.StringVar(value=s[key])
            row = None
            for i, (value, label) in enumerate(choices):
                if i % per_row == 0:
                    row = ttk.Frame(parent)
                    row.pack(anchor="w")
                ttk.Radiobutton(row, text=label, value=value, variable=var,
                                command=self.on_setting).pack(side="left", padx=(0, 14))
            return var

        def note(parent, text):
            label = ttk.Label(parent, text=text, style="Muted.TLabel", wraplength=self.px(360), justify="left")
            label.pack(anchor="w", pady=(4, 0))
            return label

        display = group(left, t("Display"))
        toggle(display, "fullscreen", t("Fullscreen"))
        toggle(display, "vsync", t("VSync (no tearing)"))
        toggle(display, "show_fps", t("Show the frame rate"))
        ttk.Label(display, text=t("Picture format")).pack(anchor="w", pady=(6, 0))
        radios(display, "aspect", (("4:3", t("4:3 (original)")), ("16:9", t("16:9 (wider view)")),
                                   ("stretched", t("16:9 (stretched)"))), per_row=2)
        gfx = group(left, t("Internal resolution"))
        radios(gfx, "resolution", [(k, self._resolution(k)) for k in core.RES_LABEL], per_row=2)
        self.lbl_res = note(gfx, t("Auto picks the step that fits your screen. Lower steps help slow graphics."))
        picture = group(left, t("Picture"))
        ttk.Label(picture, text=t("Scaling to the window")).pack(anchor="w")
        radios(picture, "filter", (("sharp", t("Sharp")), ("smooth", t("Smooth"))))
        toggle(picture, "aa", t("Anti-aliasing"))
        ttk.Label(picture, text=t("Renderer")).pack(anchor="w", pady=(6, 0))
        self.renderer_box = ttk.Combobox(picture, state="readonly", width=24,
                                         values=[t(label) for _, label in core.RENDERERS])
        keys = [k for k, _ in core.RENDERERS]
        self.renderer_box.current(keys.index(s["renderer"]) if s["renderer"] in keys else 0)
        self.renderer_box.pack(anchor="w")
        self.renderer_box.bind("<<ComboboxSelected>>", lambda _e: self.on_setting())
        note(picture, t("Leave Auto unless the picture is wrong or the game does not start."))

        play = group(right, t("Game"))
        toggle(play, "unlock_all", t("All fighters unlocked (your save stays as it is)"))
        sound = group(right, t("Sound"))
        toggle(sound, "sound", t("Sound"))
        row = ttk.Frame(sound)
        row.pack(anchor="w", fill="x", pady=(2, 0))
        ttk.Label(row, text=t("Volume")).pack(side="left")
        self.lbl_volume = ttk.Label(row, text="%d %%" % s["volume"], width=6, anchor="e")
        self.lbl_volume.pack(side="right")
        self.scale_volume = Slider(row, self.px, s["volume"], changed=self.on_volume, released=self.on_setting)
        self.scale_volume.pack(side="left", fill="x", expand=True, padx=8)
        ctl = group(right, t("Controls"))
        self.controls_btn = ttk.Button(ctl, text=t("Set up controllers…"), command=self.open_controls)
        self.controls_btn.pack(anchor="w")
        note(ctl, t("Buttons, sticks and keyboard for player 1 and player 2, with presets."))
        net = self.online_group = group(right, t("Online"))
        ttk.Label(net, text=t("Online netcode")).pack(anchor="w")
        radios(net, "netcode", (("rollback", t("Rollback (recommended)")), ("delay", t("Input delay"))), per_row=2)
        note(net, t("When one of the two players chose input delay, both play with input delay."))
        ttk.Label(net, text=t("Online input delay")).pack(anchor="w", pady=(6, 0))
        radios(net, "input_delay", [(k, t("Auto") if k == "auto" else k) for k in core.DELAYS], per_row=6)
        note(net, t("Frames your own buttons wait online. Auto fits most connections. The higher number of the two "
                    "players counts. Without rollback the game adds frames when the connection needs them."))
        panel = group(right, t("Language"))
        languages = (t("Auto"), *i18n.LANGUAGES.values())
        self.language_box = language = ttk.Combobox(panel, state="readonly", values=languages, width=24)
        choice = self.settings.get("language")
        language.current(i18n.CHOICES.index(choice) if choice in i18n.CHOICES else 0)
        language.pack(anchor="w")

        def save_language(event):
            s["language"] = i18n.CHOICES[language.current()]
            self.save()
        language.bind("<<ComboboxSelected>>", save_language)
        note(panel, t("Restart to change language."))
        if self.updater.managed:
            note(group(right, t("Updates")), self.updater.managed)
        paths = group(right, t("Folders"))
        row = ttk.Frame(paths)
        row.pack(anchor="w")
        ttk.Button(row, text=t("Open saves folder"),
                   command=lambda: self.open_path(core.SAVE_DIR, folder=True)).pack(side="left")
        ttk.Button(row, text=t("Open logs folder"),
                   command=lambda: self.open_path(core.LOG_DIR, folder=True)).pack(side="left", padx=8)
        self.lbl_exe = note(paths, "")
        self.settings_scroll.adopt()
        self.update_settings_notes()

    def update_settings_notes(self):
        info = core.version_info(self.settings)
        self.lbl_exe.config(text=t("Game folder: {folder}", folder=core.ROOT) + "\n" + version_line(info))

    def on_volume(self, _value=None):
        self.lbl_volume.config(text="%d %%" % self.scale_volume.get())

    def on_setting(self):
        self.settings.update({name: var.get() for name, var in self.options.items()})
        self.settings["volume"] = self.scale_volume.get()
        self.settings["renderer"] = core.RENDERERS[max(0, self.renderer_box.current())][0]
        core.clean_settings(self.settings)
        self.on_volume()
        self.save()
        self.update_settings_notes()
        self.refresh_play()

    def wrap_style(self, cls, width):
        """A ttk style for check / radio buttons whose text wraps at `width` (pixels at 100 %): a long label in
        another language takes two lines instead of pushing the window wider."""
        name = f"W{width}.{cls}"
        ttk.Style(self).configure(name, wraplength=self.px(width))
        return name

    # ============================================================ closing
    def confirm_controls(self):
        controls = getattr(self, "_controls_dlg", None)
        if controls and controls.dirty:
            controls.close()
            return not controls.dirty
        return True

    def on_close(self):
        if not App.confirm_controls(self):
            return
        if self.build_busy:
            if self._close_after_build:
                return
            if not messagebox.askyesno(TITLE, t("Stop the build and close the launcher? You can resume the build "
                                                "later.")):
                return
            if self.build_busy:
                self._cancelled = self._close_after_build = True
                self.btn_cancel.config(state="disabled")
                core.kill_tree(self.build_proc)
                return
        if self.game:
            lobby = getattr(getattr(self, "online", None), "_lobby_game", None)
            if self.game is lobby and not messagebox.askyesno(
                    TITLE, t("Closing the launcher ends your online game now. Close it?")):
                return
            self.game.stop()
        self._closing = True
        self.graphics.stop()
        if getattr(self, "online", None):
            self.online.on_close()
        for timer in (getattr(self, "pump_timer", None), self._loading_timer, self._graphics_timer):
            if timer:
                self.after_cancel(timer)
        self.destroy()


# ---------------------------------------------------------------- command line helpers
def read_settings_readonly(c=None):
    """The saved settings without any write: core.load_settings() renames a damaged settings.json to .bad, so a file
    that does not parse as a JSON object is left alone here and the defaults are used."""
    c = c or core
    import json
    try:
        with open(c.SETTINGS_PATH, "r", encoding="utf-8") as f:
            data = json.load(f)
    except FileNotFoundError:
        return c.load_settings()            # no file: nothing to rename, no write
    except (OSError, ValueError):
        return dict(c.DEFAULTS)
    return c.load_settings() if isinstance(data, dict) else dict(c.DEFAULTS)


def selftest_checks(c=None, s=None):
    """Read-only checks of what the window relies on: [(name, ok, detail)]. Nothing is written, nothing started."""
    c = c or core
    s = dict(c.DEFAULTS) if s is None else s
    out = []

    def check(name, fn):
        try:
            ok, detail = fn()
        except Exception as e:      # a check that raises is a wrong check, never a crash of the self-test
            ok, detail = False, "%s: %s" % (type(e).__name__, e)
        out.append((name, bool(ok), detail))

    check("profile", lambda: (P.ok and P.boot and P.serial, "%s / %s / %s" % (P.id, P.name, P.disc)))

    def environment():
        env = c.game_env(dict(c.DEFAULTS), {"PS2G_NET": "host:1", "PS2G_FIGHT": "x", "KEEP": "1"})
        wrong = [k for k in ("PS2G_NET", "PS2G_FIGHT") if k in env]
        need = ("PS2G_INTERNAL_RES", "PS2G_FULLSCREEN", "PS2G_ASPECT", "PS2G_VSYNC", "PS2G_FILTER", "PS2G_AA", "PS2G_RENDERER",
                "PS2G_VOLUME", "PS2G_AUDIO_MUTE", "PS2G_CONTROLS", "PS2G_FPS", "PS2G_UNLOCK_ALL")
        missing = [k for k in need if k not in env]
        ok = not wrong and not missing and env.get("KEEP") == "1" and env["PS2G_AUDIO_MUTE"] == "0"
        return ok, "left over %s, missing %s" % (wrong, missing) if not ok else "defaults ok"
    check("game switches", environment)

    def progress():
        p = c.BuildProgress()
        kinds = [p.feed(x) for x in ("[1/5] verify - Checking the disc", "PROGRESS 40 compiling", "noise",
                                     "BUILD FAILED compile")]
        return (kinds == ["step", "progress", None, "result"] and p.percent == 40 and p.reason == "compile",
                "%s %s %s" % (kinds, p.percent, p.reason))
    check("build output", progress)
    check("every build end has a text", lambda: (
        set(c.BUILD_EXIT.values()) <= set(BUILD_TEXT), "missing %s" % (set(c.BUILD_EXIT.values()) - set(BUILD_TEXT))))

    def version():
        info = c.version_info(s)
        ok = isinstance(info.get("version"), str) and info["version"] and isinstance(info.get("build_id"), str)
        return ok, version_line(info) if ok else repr(info)
    check("version info", version)
    return out


def selftest(c=None):
    """No window, nothing written: prints what the launcher sees, then the checks. 1 when a check is wrong."""
    c = c or core
    s = read_settings_readonly(c)
    exe, why = c.find_runtime(s)
    print("game", P.id, "|", P.name, "|", P.disc)
    print("root", c.ROOT, "release" if c.IS_RELEASE else "checkout")
    print("lobby client", lobbylink.NAME, lobbylink.FOLDER)
    print("settings", {k: v for k, v in s.items() if k not in ("last_run", "last_build")})
    print("runtime", exe, "|", why)
    print("built", c.game_built(), "build id", c.build_id() or "-")
    print("play problems", c.play_problems(s))
    for it in c.check_prereqs():
        print(" part", "ok " if it["ok"] else "MISSING", it["name"], "-", it["detail"])
    print("build command", c.build_command(s.get("iso", "")))
    wrong = 0
    for name, ok, detail in selftest_checks(c, s):
        print(" check %-5s %s - %s" % ("ok" if ok else "WRONG", name, detail))
        wrong += not ok
    print("selftest: %s" % ("all checks ok" if not wrong else "%d check(s) WRONG" % wrong))
    return 1 if wrong else 0


def writable_install(root):
    # Windows access checks do not reliably reflect ACLs. Use the same directories as Build and Save.
    try:
        for folder in (root, os.path.join(root, "launcher")):
            path = os.path.join(folder, ".ps2l-write-" + os.urandom(16).hex())
            delete_on_close = getattr(os, "O_TEMPORARY", 0)
            fd = os.open(path, os.O_CREAT | os.O_EXCL | os.O_WRONLY | delete_on_close, 0o600)
            os.close(fd)
            if not delete_on_close:
                os.unlink(path)
    except OSError:
        return False
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", help="t5ps2 or tag1 (a release folder knows its game)")
    ap.add_argument("--version", action="store_true", help="show the installed version and exit")
    ap.add_argument("--screenshot", metavar="PNG")
    ap.add_argument("--tab", type=int, default=None)
    ap.add_argument("--selftest", action="store_true")
    ap.add_argument("--auto-build", action="store_true", help="test: press BUILD GAME after start")
    ap.add_argument("--auto-play", type=float, metavar="SECONDS", help="test: press PLAY, stop the game after SECONDS")
    a = ap.parse_args()
    if a.version:
        print(core.version_info()["version"])
        return 0
    if a.selftest:
        return selftest()
    first = a.screenshot or updater.startup()
    if not a.screenshot:
        core.linux_start()
    if not first:
        return 0                              # this folder's launcher is open already: its window came forward
    enable_dpi_awareness()
    if core.IS_RELEASE and not a.screenshot and not writable_install(core.ROOT):
        init(read_settings_readonly(core).get("language", "auto"))
        _fatal(t("Extract the whole zip to a folder you can write to, then start the launcher there."))
        return 1
    app = App()
    if not a.screenshot:
        updater.register_window(app)
        if not a.auto_play and not a.auto_build and core.game_built():
            app.after(800, app.first_start_hint)
    if a.tab is not None:
        app.nb.select(a.tab)
    if a.auto_build:
        app.nb.select(app.tab_build)
        app.after(1500, app.on_build)
    if a.auto_play:
        app.after(1500, app.on_play)
        app.after(int(a.auto_play * 1000) + 1500, app.on_stop)
    if a.screenshot:
        def shot():
            app.update_idletasks()
            hwnd = ctypes.windll.user32.GetParent(app.winfo_id()) or app.winfo_id()
            print("screenshot", a.screenshot, core.capture_window(hwnd, a.screenshot))
            app.on_close()
        app.after(2500, shot)
    app.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
