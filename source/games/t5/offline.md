<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Tekken 5 USA v1.00: what was played offline

Played with scripted pads in the lab runner (`devtools/offline_play.py`, `devtools/t5vs.py`), each run from power-on, with
pictures and sound looked at. "Knock-out hook" means that the lab emptied the other side's life; the game did the rest.

| Mode | Reached | Limits of the check |
|---|---|---|
| Story Battle | One fighter through all 9 stages, Jinpachi, dialogue and ending, then a second story | Knock-out hook. Other fighters' endings not seen |
| Arcade Battle | More than 17 opponents in a row, promotions | Knock-out hook. The mode has no end by design |
| Time Attack | 9 stages with Jinpachi, results, a second run | Knock-out hook |
| VS Battle | 16 fights: all 32 fighters, all 16 stages | One costume each |
| Team Battle, Survival | To the end | Knock-out hook |
| Practice | Free play, its menu, the command list | |
| Devil Within | About 13,000 frames of the first level, pause, Restart, back to the title, back to the mode menu | Later levels, its save data |
| Arcade History, Tekken 1, 2 and 3 | Fights, leaving to the old title and to Tekken 5 | Not played to the end |
| Arcade History, StarBlade | Not in this version. `host/modes.cpp` recognises the choice and says so | Message seen in the log, not in the player's window |
| Customize, Options, Controller Setup | Every page opened and left | Buying items |
| Memory card | New card, format, save, load at the next start, full card, missing card, damaged card, window closed or process killed while saving, second window | Read-only card file |
| Attract mode | Movies and demo fights | Two VU1 programs had no translation (59596D58DE0D43F5_2500, 931A07E720CEDA22_2800); the effect on the picture is unchecked |

Leaving a game of Arcade History: hold START, then press SELECT. The first time leads to that game's title, the
second time back to Tekken 5. START has to be down first.

Tekken 3 needs `host/patches/irongs/0003-csm2-palette-range.patch`. Without it every palette load reads the whole graphics memory
back and the game runs at one to three pictures a second.
