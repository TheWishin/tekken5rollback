# SPDX-License-Identifier: MIT
"""User-initiated problem reports. Only the shipped service receives reports."""
import os
import platform

import ps2core as core
from gameprofile import P
from ps2_i18n import i18n
import ps2_report
from lobbylink import report_upload, servers


def destination():
    address = os.environ.get("PS2G_LOBBY_SERVER", "")
    if address:
        # Test instances must never fall through to the public service.
        entry = servers.parse_address(address, "test")
        if entry.host != "127.0.0.1":
            raise ValueError("loopback only")
        return entry
    entries, _ = servers.load(None)
    entry = servers.default_entry(entries)
    if not entry or entry.tls != "pin" or not entry.fingerprint:
        raise ValueError("missing pinned report server")
    return entry


class Sender:
    """The server pin is taken from the release, never from a user-edited list."""
    def __init__(self, settings):
        self.settings = dict(settings)
        self.entry = destination()

    def probe(self):
        e = self.entry
        return report_upload.server_takes_reports(e.host, e.port, e.tls, e.fingerprint)

    def send(self, path, note, contact="", progress=None):
        e = self.entry
        info = core.version_info(self.settings)
        meta = dict(game=P.short_name, game_id=P.id, version=info.get("version"), build_id=info.get("build_id"),
                    language=i18n.language(), os=platform.platform(), launcher=P.name,
                    description=ps2_report.scrub_text(note).strip(), contact=contact.strip()[:80])
        return report_upload.upload(e.host, e.port, path, meta, e.tls, e.fingerprint,
                                    build=dict(id=meta["build_id"], release=meta["version"]), progress=progress)
