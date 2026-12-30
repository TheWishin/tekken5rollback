<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Tag Tournament USA v2.00 VS selection

These are guest IDs for the match driver and `tests/scenarios_tag/vs_matrix.txt`.
The launcher needs to send both the ID and the costume for named variants.
Use the profile's numeric fields only when they agree with these IDs.

| ID | Costume 0 | Other names by costume |
|---:|---|---|
| 0 | Paul | |
| 1 | Forest Law | |
| 2 | Lei | |
| 3 | King | |
| 4 | Yoshimitsu | |
| 5 | Nina | |
| 6 | Hwoarang | |
| 7 | Xiaoyu | |
| 8 | Eddy | 4 Tiger |
| 9 | Jin | |
| 10 | Julia | |
| 11 | Kuma | 1 or 3 Panda |
| 12 | Bryan | |
| 13 | Heihachi | |
| 14 | Ogre | |
| 15 | Tetsujin | 1, 2 or 3 Mokujin |
| 16 | Gun Jack | |
| 17 | Roger | 1 Alex |
| 18 | Anna | |
| 19 | Kazuya | |
| 20 | True Ogre | |
| 21 | Jack-2 | |
| 22 | Prototype Jack | |
| 23 | Michelle | |
| 24 | Wang | |
| 25 | Lee | |
| 26 | Armor King | |
| 27 | Ganryu | |
| 28 | Kunimitsu | |
| 29 | Devil | 4 Angel |
| 30 | Jun | |
| 31 | Bruce | |
| 32 | Baek | |
| 33 | Unknown | |

## Evidence

All addresses are EE virtual addresses on SLUS-20001 v2.00. To inspect the
tables in the owner's boot executable, subtract 0x33F000 for the file offset.

* The 36 selector cells at 0x520460 contain IDs 0 through 33 once each and
  two random picks (55). The guest resolves a name by following two 32-bit
  pointers from 0x415840 + 32 × ID + 4 × costume. The two-pad probe at
  VBlank 550 showed 20 unlocked fighters in the 36 halfwords at
  0x440A68 + 12 × cell + 6. IDs 0–10, 12, 13, 16, 18, 23, 26, 27, 30 and 32
  were selectable on that fresh boot. Locked slots contained 54.
* In the signed halfword table at 0x4FF690 + 16 × ID + 2 × costume, −1
  means no corresponding entry. Every ID has costumes 0 and 1. IDs 0–16,
  18 and 20 also have 2 and 3. IDs 1, 7, 8, 9, 23 and 25–30 have 4.
  This checks table entries only. Unlock rules and pair restrictions still
  apply to the normal menu.
* The VS random stage pool has **19 stages**, IDs **0–13 and 15–19**.
  The setup call at 0x359340 leads to 0x3C12D0, which chooses using the
  second 23-word row starting at 0x51F34C. The scan at 0x3C0FF0 accepts
  entries equal to 1. The row matches EE RAM at 0x1FAC81C in
  `probe_ram_550.bin`. At frame 750 stage 19 had been picked and removed
  from the active pool. The snow scene is visible in the probe contact sheet.
  IDs 14 and 20–22 are disabled in this pool. 23 and 24 are outside it.

The matrix covers the 34 base slots and all five named variants on these
19 stages. Its last row requests stage 14 separately, with two wins needed.
The driver accepts costumes 0 and 1 for all fighters, plus 4 for Tiger
and Angel. Use distinct fighter IDs within a team, even for variants.
See [the match observations](facts.md) for the checks performed in game.
