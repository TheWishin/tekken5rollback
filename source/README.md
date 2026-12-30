# Tekken 5 (PS2) and Tekken Tag Tournament 1 (PS2) for Windows: development

Both games run from the player's own disc, translated on the player's PC (static recompilation).
The players' own page of each game is `docs/<game>/README.md`.

| Game | Disc |
|---|---|
| Tekken 5 | USA, SLUS-21059, v1.00 |
| Tekken Tag Tournament | USA, SLUS-20001, v2.00 |

- `engine/`: the machine (EE, VU, IOP, GS, DMA) and the translators
- `host/`: the test program `t5run` (no window, repeatable runs, checks)
- `games/`: per game: entry points and facts (addresses and hashes only)
- `devtools/`: build and run scripts
- `UPSTREAM.md`: where the code comes from, and its licences

No game data and no translated game code belongs in this repository, ever.
