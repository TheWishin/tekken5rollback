<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Tekken 5 USA v1.00 VS memory

SLUS-21059 only. Addresses are hexadecimal offsets in little-endian EE RAM.
Frame numbers are decimal VBlanks in the named run, with RTC 1735689600.
The launch fields below are guest IDs. Translate launcher profile indices
in `match/match_t5ps2.cpp` before writing them.

## Reproducing the observations

Local evidence lives under `runs/covt5`. The `base` run used two pads,
`scn/vs1.txt` and `scn/vs1.p2.txt`, `T5_DUMP_RAM=240:480:<prefix>`
and a save at frame 1290. Its usable trace ends at 2158 after a timeout.
The `swap` and `quick` runs reloaded that save. Their local `.cmdline`
files contain the full pokes and trace ranges. The trace records the frame
and selected RAM bytes before the pokes at that VBlank. For example,
`T5_POKE_AT=1549:3a8880:2,1549:3a8894:0` sets Waterfall and 30 seconds.
The frame is decimal and both following fields are hexadecimal. This
diagnostic writes **four bytes** per poke. Use byte writes for byte fields.

## From menus to the fight

| Address | Type | Meaning and evidence |
|---|---|---|
| 3A83C0 | u32 | Mode. Menu dispatch at 2ED730 calls setup at 2133F8. VS sets 3 at frame 1275 in `base`. |
| 3A88A8 | u32 | Human side mask. Setup at 21361C sets the side bits, both set in VS. |
| 3A885C, 3A8868 | u32 each | Scene and step. In `swap`, scene 7 (select) reached step 3 at 1504 and step 4 at 1549. Scene 4 (load and fight) began at 1550 and reached step 16 at 1811. |
| 3A8880 | u32 | Stage. The selector at 24BC78 resolves a menu index through the u32 list at 155A8C. In `base`, 3 (Urban Jungle) appeared at 1502, then at 1561BC and 1561C4 at 1567 and 1561C0 at 1668. The `swap` poke changed 3 to 2 and the picture showed Waterfall. |
| 3A83EF | u8 | Rounds to win. Setup at 2136C0 adds one to the option byte at 3E4531. At 1F1E28 the game reads this target and derives u32 target and maximum rounds at 3A8898 and 3A889C. Default 2 and 3 in both reloaded runs. 3A888C is difficulty, changing it to zero left the target at 2. |
| 3A8894 | u32 | Round time index copied from byte 3E4532. Routine 213AB0 indexes the frame table at 3AB6F0. Indices 0–4 give 30, 40, 60, 80, 99 seconds. Index 5 uses 99 with the infinite flag at 151FB4. In `swap`, changing 2 to 0 produced 1800 frames and a 30-second HUD. |

The USA stage selector accepts 0–7 and 9–13 initially. The predicates
at 466ACC + 12 × stage also allow 8, 15 and 16 when the unlock flag at
1553C0 is set. Menu entry 30 means random. These are selector facts,
not a claim that every stage was tested in an online game.

## Characters and costumes

At scene 7 step 4 the choice records are at 1559A0 and 155A10. Each
has the select ID at +0 and model numbers at +4, +8 and +40, all u32.
In `swap`, replacing those four fields per side at frame 1549 produced
model words 7 and 73 at 155198 and 15519C at 1550. The game copied them
to the fighter records at 1552. The loading and fight pictures showed
King and Feng in their first costumes. The unmodified run used Raven
and Asuka in their second costumes.

The USA model table starts at 465B68 with 36 decimal bytes per model.
The u16 fields at offsets 0, 2, 8 and 16 decimal give select ID, costume
index, combat ID and roster ID. Accessors at 218C58, 218E90 and 218EC8
distinguish these fields. Mokujin uses a copied style, so read the current
combat ID from the live fighter. Models 30 and 31 are Kuma and Panda.
Eddy uses models 23 and 24. A mirror may change model during setup at
215750 when both players ask for the same costume.

| Run | P1 / P2 | Combat IDs | Select IDs | Models |
|---|---|---|---|---|
| base, RAM 1680 | Raven / Asuka | 27 / 23 | 28 / 24 | 71 / 60 |
| swap, trace 1552 | King / Feng | 3 / 28 | 3 / 29 | 7 / 73 |
| quick, trace 1552 | Jin / Kazuya | 9 / 14 | 9 / 14 | 25 / 37 |

The u32 pointers at 3A88D0 and 3A88D4 in the frame 1680 dump point to
3A8AD0 and 3A93A0, a stride of 8D0 hex. The three IDs above are u16
fields at +3E, +40 and +42 hex. At frame 1801 in `swap`, the game also
filled u16 pairs at 1706A4, 1706A8 and 1706B4 with those values.

### Hidden choices of the select screen

A fighter's costumes are a list of models at 3ABF88 + 8 * select ID: u32
address, u16 count, u16 how many can be chosen. The confirm button picks the
entry: Cross 0, Square 1, Triangle 2, Circle 3, modulo that number. Christie
(select ID 8) has models 21 to 24. 23 and 24 are Eddy, so Circle and Triangle
give Eddy. Jinpachi (models 75 to 78, select ID 30) has no cell and no player
costume. `player/unlock.cpp` lends him Circle (77, the man) and Triangle (75,
the demon) of Heihachi's cell while VS select (scene 7, mode 3) or Practice
select (scene 6, mode 7) is open. Online he is fighter 32 of
`match/match_t5ps2.cpp`; the models go into the choice records above.

### The old games of the Arcade History

Tekken 1, 2 and 3 are programs of their own at the same addresses as the main
one. One instruction tells them apart: Tekken 1 has 8C620000 at 141770,
Tekken 2 has 0C0487D8 at 120000, Tekken 3 has 0C0654BA at 19D330. Online they
are "stages" 101, 102 and 103 of a fight line. The two games start counting
60 frames after the program appears. FREE PLAY is on, and each player joins
with START. Leaving is START held, then SELECT twice: once to the old title,
once back to Tekken 5. Online the game sees SELECT only while both players
hold START and SELECT, so nobody can end the game alone.

Tekken 3 waits for the next picture in a loop at 19D330. `hooks.txt` lets the
host skip the rest of that wait; the game state stays the same.

## Gameplay and results

| P1 | P2 | Type | Meaning and evidence |
|---|---|---|---|
| 3A916C | 3A9A3C | Q16.16 | Life at fighter +69C. The KO test at 20A248 reads full words. In `tr/vs1.bin`, P1 fell from 145 to 123 at 2448. With P2 held weak, P2 fell from 1 to 0 at 2538 and 3464. In `quick`, P1 reached zero at 3410. |
| 3A8B60 | 3A9430 | s16 | Round wins at +90. In `tr/vs1.bin`, P1 advanced to 1 and 2 at 2539 and 3465, then reset at 4519. In `quick`, P2 advanced to 1 at 3411. The adjacent s16 at +92 held +1 and −1 for the winner and loser in the P1 run. |

* **Round state** is u32 at 15512C. In `swap` it became 1, 2, 4 and 5
  at 1809, 1967, 2171 and 2351. State 5 is playable. The first tick of
  the u32 remaining and elapsed clocks at 151F98 and 3A8400 came at 2352.
  The flag at 3A8878 already rose at 2172 during the countdown.
* In `quick`, skipping introductions led to state 5 at 2032. State 6
  and the end flag at 151FA8 appeared at 3411, then states 8 and 9 at
  3412 and 3531. The u32 round number at 151FAC was 1.
* **Match result** is a byte at 3A83F0. The finish check at 208F54
  compares wins with the target and the round number with the maximum.
  The result routine at 208A90 assigns 1 for P1, 2 for P2 and 3 for a
  draw. The P1 trace showed 1 on the second victory. In `quick`, a
  single P2 victory left it at 0. Check the finish condition before
  consuming a result on rematch. Draw handling here is from code inspection.

## Frame and random state

* The u32 game counter at 3A8858 increments at 1F044C. It rose from
  484 at frame 1200 to 958 at 1680. It can pause during loading.
* The active RNG is a u64 at the address in u32[134728] plus A8 hex,
  observed at 1344E0. Routine 1287C0 advances it by multiplication by
  6364136223846793005 and addition of one modulo 2^64. The seed at
  3A88C0 was 5886975 in both dumps. The state matched zero draws at 1200
  and exactly 30 at 1680. The guest reseeds it during loading.
* A second u32 at 3A88BC follows 5x + 3 modulo 2^32 at 21A5F4.
  The trace showed 12345, 308643 and 1543218 at 1150, 1276 and 1453.
  Local check `python -B D:/tekken-ps2/runs/covt5/rng/verify_rng.py`
  reads the dumps and prints both states and the mode transitions.

## Direct VS checks

The profile-to-guest stage order is 5, 1, 0, 3, 13, 9, 2, 4, 10, 8, 6, 7,
11, 12, 15, 16. The frame-1320 poke at 1553C0 in the fresh `stage` run
enabled the stage selector. In guest ID order (skipping 14), the stage
labels in `slotsheet.png` came from frames 1550, 1650, 1460, 1560, 1610,
1470, 1520, 1620, 1480, 1530, 1580, 1680, 1490, 1590, 1640 and 1500.
Profile index 7 is guest stage 4, City at Sunset.

With no saved card, the driver reached select step 4 at VBlank 1420.
The `north` and `atlasA` cold boots reached state 5 at 2058 for profile
0/1 on stage 0. The `south` and `atlasB` pair reached it at 2010 for
16/17 on stage 8. The first-live state lines matched within each pair.
The byte write of 1 to 3A83EF produced target 1 at 3A8898. The guest
reported result 1 and wins 1/0 on the first victory.

`devtools/t5vs.py --quick` caps the clock at 120 ticks and the defending
fighter at one life point in the test host. These caps are absent from
the driver. In `blitzA` and `blitzB`, all 16 matches entered state 5
with the requested model pair at 3A8B12 and 3A93E2 and the translated
stage ID at 3A8880. Each process handled eight matches in sequence.
