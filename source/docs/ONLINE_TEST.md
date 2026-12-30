# Online matches as two players have them, on one PC

`devtools/online/run.py` plays whole online matches on this PC the way two players get them: a local lobby
server, a folder per player with its own launcher profile and its own game folder, the launcher's own lobby client
and match driver, the real game. Nothing but `127.0.0.1` is contacted (the player processes refuse every other
address), games are muted and off the screen, and everything the test starts is closed at its end.

## What is real and what is test equipment

Real: the lobby server of this checkout (`lobby/run.py server --game <id>`, loopback, free ports, a fresh database),
the launcher (`launcher/ps2_launcher.pyw`: `App`, its Play online page, `ps2_online.MatchDriver`, `LobbyGame`), the
lobby client (`lobby/ps2lobby`), the built game (`bin\runtime\ps2play.exe` with the player's `game\game.dll`), the
result files and the reports to the server.

Test equipment (`devtools/online/player.py`, run with the player folder's own `python\python.exe`):

- the launcher window is never shown; its buttons are pressed by their labels (Play as guest, Quick match, Accept,
  Rematch, Next game, Leave, Stop searching);
- the launcher's `start_lobby_game` hook adds to the game's variables: `PS2G_PAD_FAKE` (a scripted pad for this
  PC's own player: both players press buttons the whole match), the window off the screen, no dialogs, the dummy
  sound driver, and the line proxy's address; the game's command line gets `--shot/--shot-frame` for a picture of
  both windows at the same game frame;
- the match's folder (result file, status, hash log, net log, the game's own output) is copied before the launcher
  removes it;
- every lobby event, every line the player would read and every press goes to `ctl/<player>/events.jsonl`.

The line between the two games is `devtools/udp_proxy.py` (delay, loss, a dead line). Each player's game port is
fixed in that player's `online.json` (`game_port`, as a player with a forwarded port has it), so the proxy of the
hosting side can stand in front of it. The launchers' own hole punching stays on plain loopback: the lobby sees a
1 ms ping, the games measure the proxy's round trip themselves and pick the input delay from it.

## Run it

```
python -B D:/tekken-ps2/slots/slot.py game --count 2 --timeout 2400 -- <install>\python\python.exe -B
    devtools/online/run.py --game t5ps2 --install <built player folder> --iso <disc image>
    --out <run folder> --players <folder for the player folders> --plan flow [--rounds 1] [--shot-frame 2200]
```

`<built player folder>`: docs/BETA_TREE.md 2 and 3 (staged, game built). Plans (`devtools/online/plans.py`):

| plan | what happens |
| --- | --- |
| `smoke` | guest login, quick match, ready check, fight, result, leave |
| `flow` | quick match, rematch, leave, next opponent (a third player), Next game, and the first two again |
| `line` | a match each at 50, 100 and 150 ms round trip with 2 % loss (`--rtts`, `--loss`) |
| `cases` | window closed in the fight, game process killed, line dead for 30 s; a full match after each (`--only`) |
| `oldbuild` | one player has an older build (`--old-install`): no match, both are told, both free again |
| `ten` | ten matches with changing fighters, winners, lines, rematches |

The launcher's setting decides the netcode: rollback without a setting, `--setting netcode=delay` for input delay. When only one of the two
wants rollback, both use input delay; `netcode` and `delay` in `status.json` and `netcode` in the result file say
what was used.
`--setting NAME=VALUE` (also `input_delay=2`) writes a launcher setting for every player; `--server-env NAME=VALUE` sets a `T5L_*` variable of the test server.

`devtools/online/build_pair.py` starts two games of different builds against each other without a lobby: both
must end at the handshake with `build_mismatch`.

## What a finished match must show

Checked for every match, problems are listed in `report.json` and make the run fail:

- both result files: `end` finished, proven result, the same winner, score, frame count, final hash, stage and
  fighters; `hash_mismatches` 0 and at least one compared hash; both players pressed buttons;
- both hash logs (`net_hashes_*.log`, every 30th live frame): every frame both logged has the same hash;
- the server's database row: confirmed, the games' winner and score, two reports from the games with the games'
  hash and frame count;
- both players got the lobby's confirmed result with the same winner.

Measured: seconds from a player's own Accept (or Rematch) to the first FIGHT frame of that player's game; the
game's own `[fight-perf]` lines (frame interval median and p99 over 30 s windows of the fight); the result file's
`fps`, input delay, round trip and the time the game waited for the opponent's inputs.

## Input delay of the delay-based netcode

`net/delay.hpp`: the line decides (`ceil((round trip / 2 + 12 ms) / frame) + 1` frames: 2 on a LAN, 4 at 50 ms,
5 at 100 ms, 7 at 150 ms). A number from the launcher's setting or from a lobby only raises it. Before, such a
number was taken as it is, and with fewer frames than the line needs every frame waits for the line: the unit
test (`tests/net/net_test.cpp`, `test_lockstep_delay`) measures 30.7 ms a frame at 150 ms with 2 frames, and
16.68 ms a frame with the rule at every round trip from 0 to 300 ms, with and without 2 % loss.

## Rollback

Input delay (`net/delay.hpp`, `rollback_delay`): 1 frame up to 60 ms round trip, 2 above. Both games run eight frames of the
fight and go back before the first live frame; when a frame run again takes so long on one of the two PCs that a usual
correction would cost more than two pictures, the delay goes up, to 4 at most. A number from the settings replaces the
automatic one on that side, the higher side counts.

Time sync (`net/pace.hpp`): the session itself decides when a frame begins. The side ahead gives way, the side behind never
waits, and nobody runs faster than the slower PC. A frame that waits for its time runs corrections in that time.

`tests/net/rollback_match.py` plays the headless pair through the proxy (`--case rematch|normal|quit|kill|draw`, `--rtt`,
`--jitter`, `--loss`, `--slow N`: the joiner on N processors, `--dll` and `--dll-join` for two builds of the game) and prints
corrections, frames run again, waits and fps of both sides. `PS2G_NET_TRACE=<file>` writes one line per live frame. With
`--dump` both sides keep the state of every frame, and `tests/net/state_diff.py <host/state.bin> <join/state.bin>` names the
first frame and the parts that differ.
