"""PS2 matchmaking service and client library.

Everything here is standard-library Python (3.10+), so the launcher and a
self-hosted server need nothing installed. See docs/ONLINE.md.

    ps2lobby.proto      wire format shared by client and server
    ps2lobby.client     LobbyClient -- what the launcher uses
    ps2lobby.handover   MatchTicket -> environment for ps2play.exe (netplay)
    ps2lobby.buildid    the build identity both players must share
    ps2lobby.rating     Glicko-2
    ps2lobby.server     the lobby server (python -m ps2lobby.server)
"""
__version__ = "0.1.0"

def __getattr__(name):
    # python -m ps2lobby.server must parse --game before any profile-bound imports.
    if name in ("PROTO_VERSION", "DEFAULT_PORT", "LobbyError"):
        from . import proto
        return getattr(proto, name)
    if name == "BuildInfo":
        from .buildid import BuildInfo
        return BuildInfo
    if name == "LobbyClient":
        from .client import LobbyClient
        return LobbyClient
    if name == "MatchTicket":
        from .handover import MatchTicket
        return MatchTicket
    raise AttributeError(name)
