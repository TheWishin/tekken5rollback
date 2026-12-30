# SPDX-License-Identifier: MIT
"""The launcher's side of the Tk lobby client (the Play online page).

The lobby client is one package for both games (`ps2lobby`, made from Tekken 4 Online's); this module tells it
where the built game is, which build both players must share, and starts the player program with the variables the
client makes from a match ticket. Made from the Tekken 4 Online launcher's adapter.
"""
import asyncio
import json
import os
import time

import ps2core as core
import lobbylink
import updater
from gameprofile import P
from lobbylink import BuildInfo, nat, padmap, servers, tk_tab
from ps2_i18n import t

online_dir = tk_tab.online_dir
NO_BUILD = "0" * 40
UPDATE_NOTICE = -1      # the lobby's own "a newer version is out" notice (server: UPDATE_NOTICE_ID)


def only_newer_players(lobby, me_id, compatible, version):
    """Nobody online can be matched with this version, and somebody there has a newer one."""
    others = [p for p in lobby.get("players", ()) if p.get("id") != me_id]
    return (not any(compatible(p) for p in others)
            and any(updater.is_newer(str(p.get("release") or ""), version) for p in others))


if not lobbylink.STAND_IN:
    class MatchDriver(lobbylink.direct_driver.DirectDriver):
        """Reject older results that lack the lockstep runtime's explicit proof."""

        def _report(self, winner, score, **kw):
            if kw.get("source") == "game":
                try:
                    data = json.loads(self.path.read_text(encoding="utf-8"))
                except (OSError, ValueError, RecursionError):
                    data = None
                if (not isinstance(data, dict) or data.get("match_result_proven") is not True
                        or data.get("match") != self.ticket.match_id or data.get("end") != "finished"
                        or data.get("game", P.id) != P.id or data.get("rounds") != score
                        or data.get("winner") != (0 if winner is None else winner + 1)):
                    return super()._report(None, None, **lobbylink.game.end_report("invalid_result"))
            return super()._report(winner, score, **kw)


def build_info(settings=None):
    """What the lobby compares between two players: the build id the build wrote (game\\build_id.txt) and the
    release's version. ValueError while the game is not built."""
    build = core.build_id()
    if not build or not core.game_built():
        raise ValueError("not built")
    version = core.version_info(settings)["version"]
    return BuildInfo.from_build_id(build, version)


class LobbyGame(core.GameRun):
    """The player program started for one lobby match."""

    def stop(self):
        # Wait for its files and socket to close before starting another game in the set.
        self.stopped_by_user = True
        if self.running():
            self.proc.kill()
            self.gone()

    def start_match(self, match):
        if not self.exe:                    # it was there at the login: a virus scanner can take it away
            raise RuntimeError(t("The game is not built."))
        extra = dict(match)
        if "PS2G_NET_DELAY" in extra and self.s.get("input_delay") in core.DELAYS[1:] \
                and extra["PS2G_NET_DELAY"] == "auto":
            extra["PS2G_NET_DELAY"] = self.s["input_delay"]        # the player's own choice where the lobby left it
        self.start(extra)
        return self


class LobbyControls(padmap.Controls):
    """Translate player one's controls.ini bindings back into the pad navigation's physical sources."""

    def __init__(self, path):
        from ps2_controls_ini import Controls
        super().__init__()
        try:
            self.own = Controls.load(path)
        except (OSError, UnicodeError, ValueError):
            self.own = Controls()

    def face_sources(self, kind, port=-1, vid=0, pid=0):
        sony = padmap.is_ps_pad(kind, vid, pid)
        if not sony and kind != padmap.XINPUT:
            return super().face_sources(kind, port, vid, pid)
        from ps2_pads import HID
        faces = {}
        for name, slot in (("cross", "3"), ("circle", "4"), ("triangle", "2")):
            buttons = self.own.plain_sources(0, "pad", slot)
            faces[name] = [b for b, source in HID.items() if source in buttons] if sony else list(buttons)
        return faces


class LobbyControlsFile(padmap.ControlsFile):
    def refresh(self):
        changed = self.changed
        super().refresh()
        if self.changed != changed:
            self.controls = LobbyControls(core.CONTROLS_FILE)
        return self.controls


class OnlineTab(tk_tab.OnlineTab):
    _queue_pending = False  # clients without the separate queue acknowledgement

    def __init__(self, parent, app):
        super().__init__(parent, app)
        direct = getattr(self, "b_direct", None)        # "Play by IP": this launcher has no such window
        if direct is not None:
            try:
                direct.master.grid_remove()
            except Exception:
                pass

    @staticmethod
    def pad_controls():
        return LobbyControlsFile(lambda: core.CONTROLS_FILE)

    def outside_busy(self):
        game = getattr(self.app, "game", None)
        return bool(getattr(self.app, "build_busy", False) or
                    (game is not None and game is not getattr(self, "_lobby_game", None)))

    def _session_endpoint(self):
        try:
            entry = servers.resolve(self.server_var.get(), getattr(self, "server_list", []))
        except ValueError:
            return None
        pin = entry.fingerprint if entry.tls == "pin" else servers.clean_fingerprint(self.fp_var.get())
        return [entry.host.lower(), entry.port, entry.tls == "ca" or bool(pin), pin]

    def _saved_session(self):
        saved = super()._saved_session()
        endpoint = self._session_endpoint()
        if saved and endpoint and saved.get("endpoint") == endpoint:
            return saved
        return None

    def _remember_session(self, name, token, server_key=None):
        # Bind the token to the endpoint that actually authenticated the player.
        # A server list edit or a case-only name collision must never redirect it.
        if not token:
            return super()._remember_session(name, token, server_key)
        client = getattr(self, "client", None)
        endpoint = ([client.host.lower(), client.port, bool(client.tls), client.tls_fingerprint or ""]
                    if client else self._session_endpoint())
        if endpoint:
            key = server_key or self._server_key()
            self.cfg.setdefault("sessions", {})[key] = dict(name=name, token=token, saved=time.time(),
                                                             endpoint=endpoint)
            self._save_cfg()

    def do_logout(self, *, prompt=True):
        if lobbylink.STAND_IN:
            return super().do_logout()
        super().do_logout(prompt=prompt)
        if not prompt:
            self._auto_tried = False

    def on_show(self):
        self._set_actions()
        if not self.outside_busy():
            super().on_show()

    def do_login(self, mode, session=None):
        if not lobbylink.STAND_IN and not self.outside_busy():
            super().do_login(mode, session)

    def _game_exe(self):
        return core.find_runtime(self.app.settings)[0] or ""

    def game_ready(self):
        return not lobbylink.STAND_IN and not core.play_problems(self.app.settings)

    def _build_info(self):
        if not self.game_ready():
            if core.game_outdated():
                return None, t("This version needs the game built once more. Open Build and press BUILD GAME.")
            return None, t("The game is not built.")
        try:
            return build_info(self.app.settings), None
        except (OSError, ValueError):
            return None, t("The game is not built.")

    def supports_watch(self):
        return callable(getattr(self.app, "start_watch_game", None))

    # Another game's saved login is never borrowed here.
    def refresh_shared_login(self, *_):
        button = getattr(self, "shared_button", None)
        if button is not None:
            button.grid_remove()

    def use_shared_login(self):
        return None

    def check_connection(self):
        server = self.server_var.get().strip()
        client = self._new_client(server, BuildInfo(NO_BUILD, NO_BUILD))
        self.status(t("Connecting to {server}...", server=server))

        def check():
            try:
                welcome = client.connect()
                return asyncio.run(nat.server_rtt((client.server_ip, int(welcome["udp_port"]))))
            finally:
                client.close()

        def done(ms):
            if ms is None:
                self.status(t("The server answered, but UDP is blocked."), error=True)
            else:
                self.status(t("Connection OK. Ping {ms} ms.", ms=round(ms)))

        self.call(check, then=done)

    def busy(self):
        me = self.client.me if self.client else None
        return bool(self._login_busy or self._queue_pending or self.match or self.set_bar or self.spec.active or
                    (me and me.get("status") in ("queue", "match", "playing", "room")) or
                    (self.driver and (self.driver.ticket or self.driver.game_running())))

    def do_queue(self, mode):
        self._prepare_graphics()
        super().do_queue(mode)

    def do_challenge(self):
        self._prepare_graphics()
        super().do_challenge()

    def _prepare_graphics(self):
        """Another try before a match, in the background: the search does not wait for it."""
        prepare = getattr(self.app, "prepare_graphics", None)
        if prepare:
            prepare(again=True)

    def stop_search(self):
        """The update is ready: leave the queue (called until busy() is over)."""
        client = self.client
        self._pending_search = None
        if client and client.me and client.me.get("status") == "queue" and not self._queue_pending \
                and getattr(self, "_stopping", None) is not client:
            self._stopping = client

            def settled(*_):
                self._stopping = None
            self.call(client.cancel_queue, then=settled, fail=settled)

    def version_refused(self):
        self._update_hint("refused")

    def _update_hint(self, reason):
        control = getattr(self.app, "updater", None)
        if control is not None:
            control.hint(reason)

    def _show_notice(self):
        super()._show_notice()
        if self.client and UPDATE_NOTICE in self.client.notices:
            self._update_hint("newer")

    def on_event(self, ev):
        super().on_event(ev)
        if ev["t"] == "challenged":
            self._prepare_graphics()
        if ev["t"] == "lobby_state" and self.client and only_newer_players(
                ev, (self.client.me or {}).get("id"), self.client.compatible, core.version_info()["version"]):
            self._update_hint("others")

    def _make_driver(self):
        if self.driver:
            self.driver.close()
        os.makedirs(core.LOG_DIR, exist_ok=True)
        self.driver = MatchDriver(self, self._launch, core.LOG_DIR)
        self._features()

    def _launch(self, env):
        active = getattr(self.app, "game", None)
        if self.outside_busy() or (active and active.running()):
            raise RuntimeError(t("Close the running game first (Stop game on the Play tab)."))
        if active:
            self._refresh_game(active)  # a relay retry can arrive before the scheduled cleanup
        if core.run_lock_holder():
            raise RuntimeError(t("Close the running game first (Stop game on the Play tab)."))
        hook = getattr(self.app, "start_lobby_game", None)
        game = hook(env) if hook else LobbyGame(self.app.settings).start_match(env)
        if game:
            self._lobby_game = self.app.game = game
            refresh = getattr(self.app, "refresh_play", None)
            if refresh:
                refresh()
            self._refresh_game(game)
        return game

    def _refresh_game(self, game):
        if self.app.game is not game:
            return
        if game.running():
            if not self._closed:
                self.parent.after(300, self._refresh_game, game)
        else:
            try:
                game.log.close()
            except (OSError, AttributeError):
                pass
            if not core.run_lock_holder():
                core.release_run_lock()
            self._lobby_game = self.app.game = None
            refresh = getattr(self.app, "refresh_play", None)
            if refresh and not self._closed:
                refresh()

    def on_close(self):
        try:
            super().on_close()
        finally:
            game = getattr(self, "_lobby_game", None)
            if game:
                self._refresh_game(game)

    @staticmethod
    def _shown(widget, on):
        if widget is None:
            return
        if not hasattr(widget, "_ps2l_layout"):
            method = widget.winfo_manager()
            if method not in ("pack", "grid"):
                return
            widget._ps2l_layout = method, getattr(widget, method + "_info")()
        method, layout = widget._ps2l_layout
        if on and not widget.winfo_manager():
            getattr(widget, method)(**layout)
        elif not on and widget.winfo_manager():
            getattr(widget, method + "_forget")()

    def _part(self, path):
        """self.a.b[c] by name, None when this lobby client has no such part."""
        found = self
        for name in path:
            try:
                found = found[name] if isinstance(found, dict) else getattr(found, name)
            except (AttributeError, KeyError, TypeError):
                return None
        return found

    def _features(self):
        c = self.client
        welcome = c.welcome or {}
        features, caps = set(welcome.get("features") or ()), set(welcome.get("caps") or ())
        ranked = bool(welcome.get("ranked_queue"))
        # Quick, rooms, challenge and public chat are baseline operations in protocol 1.
        for page, enabled in ((("friends_page",), c.has_friends()),
                              (("tours_page",), "tournaments" in features and "tournaments" in caps),
                              (("stats_page",), "stats" in features), (("prof_page",), "profile" in features),
                              (("board_page",), "ranks" in features)):
            page = self._part(page)
            if page is None:
                continue
            if enabled:
                self.nb.add(page)
            else:
                self.nb.hide(page)
        private = self._part(("private_chat",))
        if private is not None:
            for widget in private.buttons:
                self._shown(widget, private.available())
        watch = self.spec.ok()
        for path, enabled in ((("actions", "ranked"), ranked), (("view", "ranked_sub"), ranked),
                              (("view", "profile_button"), "profile" in features),
                              (("view", "search_options_button"), "mm_filters" in features),
                              (("view", "search_opts_label"), "mm_filters" in features),
                              (("strict_check",), ranked and "strict" in features),
                              (("b_passwd",), "passwd" in features), (("b_codes",), "recovery" in features),
                              (("b_blocked",), "blocks" in features), (("b_myprofile",), "profile" in features),
                              (("actions", "watch_room"), watch), (("friend_actions", "watch"), watch),
                              (("tours", "page", "watch"), watch)):
            self._shown(self._part(path), enabled)
        quick = self._part(("actions", "quick"))
        if quick is not None and quick.winfo_manager() == "grid":
            quick.grid_configure(column=1 if ranked else 0, columnspan=1 if ranked else 2)

    def _set_actions(self):
        super()._set_actions()
        blocked = lobbylink.STAND_IN or self.outside_busy() or self._login_busy or self.client is not None
        for name in ("b_guest", "b_login", "b_register"):
            button = getattr(self, name, None)
            if button is not None:
                button.configure(state="disabled" if blocked else "normal")
        if self._queue_pending or self.outside_busy():
            for action in ("quick", "ranked", "room", "join", "challenge"):
                if action in self.actions:
                    self.actions[action].configure(state="disabled")
        if self.client and not self.client.has_feature("mm_filters"):
            label = self._part(("view", "search_opts_label"))
            if label is not None:
                label.grid_remove()
        if self.client and not (self.client.welcome or {}).get("ranked_queue"):
            if "ranked" in self.actions:
                self.actions["ranked"].configure(state="disabled")
            sub = self._part(("view", "ranked_sub"))
            if sub is not None:
                sub.grid_remove()
