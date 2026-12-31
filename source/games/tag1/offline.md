<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Tekken Tag Tournament USA: what was played offline

Played with scripted pads in the lab runner (`devtools/offline_play.py`, `devtools/tag_matrix.py`), each run from power-on,
with pictures and sound looked at. "Knock-out hook" means that the lab emptied the other side's life; the game did the rest.
No run met a VU1 program without a translation.

| Mode | Reached | Limits of the check |
|---|---|---|
| Arcade | All stages, Unknown, ending movie, credits, title; Theater is then in the menu | Knock-out hook. Other fighters' endings not seen |
| VS Battle | 20 fights of `tests/scenarios_tag/vs_matrix.txt`: every fighter it lists leads or is tagged in, every stage | |
| Team Battle, Survival, 1 on 1, Time Attack | To the end or the result list | Knock-out hook for Time Attack |
| 1 on 1 VS, two pads | A match over two rounds and back to the selection with 1-0 | |
| Practice | Free play | |
| Tekken Bowl | Two fighters, several frames, strike with replay | Opened by the hook below; last frame and leaving not checked |
| Theater | After a real Arcade clear: list, opening movie, back to the list | One movie |
| Gallery | Opens with the game's note about screen capture, and leaves | Opened by the hook below; no saved picture was shown |
| Options | Every page | |
| Memory card | New card, format, save, load in a new process, full card, missing card, damaged card with and without a backup, window closed or process killed while saving, second window, read-only file | |

The three locked menu items ask 439C82 (Tekken Bowl), 439C70, 64 bits (Theater) and 439C83 (Gallery). The lab opens them with
`T5_HOLD=439c82:0101,439c70:ffff`. A state loaded with `--load` right before the Theater shows its page
without text: the lab's states do not hold all of the graphics memory. From power-on the page is right.
