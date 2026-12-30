<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Tekken Tag Tournament USA v2.00 match observations

These observations apply to SLUS-20001 v2.00. Numbers with a leading `0x`
are little-endian EE addresses or hex values. Frame numbers refer to the
host VBlank callback. Memory is sampled before the game acts on that frame's
pad values. The notes in TekkenTagDecomp's docs supplied candidate addresses.
Evidence below comes from t5run with the local disc and RTC 1735689600.

## Reproducing the two-pad control run

The `probe` run used normal menu selection. Only the bot's `ko=100` option
changed fighter life after the round started. To repeat the RAM sampling
from the project root in PowerShell, use a fresh output name and prefix.
The relevant traces are included here. The host also logs mode, submode,
game type and stage automatically.

```powershell
$env:T5_DUMP_RAM = '350:200:D:/tekken-ps2/runs/covtag/recheck_ram_'
$trace = '5F5C18:2:counter,5F6B34:4:spin,5F6C08:4:cpu,5F5CF4:4:lcg,8BCC80:36:pad1,8BCCA4:36:pad2,5F5C98:16:picks,5F5CAC:4:result,5F5E88:4:round,879A34:4:life1,8852D4:4:life2,890B74:4:life3,89C414:4:life4,43B7F8:32:setup,5F5C30:4:timer,8796F4:4:win1,884F94:4:win2,5F5EF4:4:over,440940:64:team,440980:64:teamb'
python -B D:/tekken-ps2/slots/slot.py game --timeout 550 -- python -B devtools/tag_play.py recheck 2300 --down 1 --bot 'sel1=wwxwrwx,sel2=Swwxwlwx,ko=100,scan=1' --every 100 --trace $trace
Remove-Item Env:T5_DUMP_RAM
```

Each `probe_ram_<frame>.bin` contains 32 MiB. The byte offset equals the
EE address. Dumps precede the bot's writes. The change log follows them.
The halfword at `0x5F5C18` counts game updates. It read 468 at VBlank 750,
582 at 950, 782 at 1150 and 1782 at 2150. During the round it advanced
once per VBlank, but loading introduced gaps. Use the host frame for inputs.

## Pads

The two 36-byte records at `0x8BCC80` and `0x8BCCA4` contain a pressed
mask at offset `+0x10`. The two button bytes are swapped relative to
the host's active-high mask. P1 START at 400 appeared as the little-endian
halfword `0x0800` at 402, down at 450 as `0x4000` at 451. P2 START
appeared in its own record at 528. Cross was `0x0040` on P1 at 548 and
P2 at 558. P1 right at 568 and P2 left at 578 gave `0x2000` and `0x8000`.
Inject pads through the runtime so that the guest handles polling.

## Route into VS

The guest mode and submode are adjacent halfwords at `0x5F5C20` and
`0x5F5C22`. In the original two-pad `vs2` trace, mode 2 appeared at frame
174, mode 3 at 256, mode 4 at 285 and mode 5 at 308. The menu inputs
were START at the title, then down and START. With both players confirmed,
5/5 at 592 became 4/1 at 593 and 4/3 at 594.

The character bytes start at `0x5F5C98` and costume bytes at `0x5F5CA0`.
The addresses are easy to transpose. The first two selects in `vs2` were
character/costume 4/1 and 5/1 at frames 389 and 429. Immediately before
the host override at 593 the first array began 4,5 and the second 1,1.
Writing the stage halfword at `0x5F5CB6` on 4/1 alone was too early.
The game replaced 5 with 14 on 4/3. This experimental run then hit
unmapped guest memory during loading and does not prove a playable match.

In `probe`, the game type byte at `0x43B7F8` became 1 at frame 483.
Selection began at 485. Mode/submode 5/5 at 728 became 4/1 at 729,
then 4/3 at 730. The stage became 19 at 730. The four records in the
frame 750 dump distinguish the selection list from the committed picks.

| Slot | Selection at `0x440C28 + side*0x60 + member*12` | Character byte | Costume byte |
|---|---|---|---|
| P1 first | 7, 1, 57 | 7 | 1 |
| P1 partner | 4, 1, 33 | 4 | 1 |
| P2 first | 9, 4, 76 | 9 | 4 |
| P2 partner | 2, 1, 17 | 2 | 1 |

Both indices start at zero. Each triple consists of three 32-bit fields.
In these samples the third equals eight times the character plus the costume.
At frame 550 only the first member of each side had been chosen and both
committed byte arrays were still zero. At 729 the arrays matched the table.
The team list at `0x440940 + 0x30*(side*2 + member)` also contained these
IDs at offsets 0 and 4. Its third word changed from 0 to 1 at 730.

## Round state

In `probe` the setup bytes at offsets `+0x0B` and `+0x1E` were 2 and 1.
The timer word at `0x5F5C30` loaded 4260 at 852, the screen showed
60 seconds and the halfwords at `0x5F5C70` and `0x5F5C72` read 2 and
3 at 950 (two wins, best of three). Submode 8 began at 882. Wait for
the word at `0x5F5E88` to become 1, which happened at 1033. The first
timer decrement followed at 1034.

Fighter slot `i` starts at `0x879640 + 0xB8A0*i`. At 950 the halfwords
at `+0x2A` read 7, 9, 4, 2 in slot order. The first two slots had
member indices 0 and 1 at offsets 0 and 2. Their life words at `+0x3F4`
were `0x8C000` and `0x97333`. The other two life words were zero.
Use the team records' `+0x0C` for all four life values. At 1133 the bot
cut P2's active life at `0x8852D4` to `0x1000`. The team copy at
`0x4409AC` followed at 1134. Both still read `0x1000` at 1150.

The arcade run `f1` entered battle submode 8 on frame 1400, but the word
at `0x5F5E88` first reached 1 at 1551. P2 life dropped from `0x97333`
to `0x8D333` at 1634. P1 life went from `0x8C000` to `0x80000` at 1842.
P2's red life followed a different path at the next word. The first hit
removed ten units at 4096 ticks per unit.

The control run ended with the round still live. Static inspection of
the local boot at `0x36F6B8` and `0x36F860` suggests checking the two
active slot halfwords at `+0x5A` for wins and the byte at `0x43B817`
for match outcome (0 pending, 1 P1, 2 P2, 3 draw). Compare these at
round state 2 and later. The control run alone cannot validate that mapping.

## Random state

At VBlank 620 in the menu snapshot the pointer at `0x4F5A8C` held
`0x4F57A0`. The newlib random state at offset `+0x58` (`0x4F57F8`)
and the separate word at `0x5F5CF4` both held `0x83BE`. The spin state
at `0x5F6B34` held `0x1D57DE00` and the auxiliary seed at `0x5F6C08`
held zero. Preserve all of them in snapshots.

The frame 350 and 1150 dumps in `probe` both contained the same pointer.
The pointed-to random word changed from `0x83BE` to `0xE02B`, while
`0x5F5CF4` stayed at `0x83BE`. The spin word changed on consecutive
frames 1032, 1033 and 1034. The auxiliary seed became `0x35488223` at
730 and `0x1605B947` at 852. These observations confirm locations and
activity. They do not establish which random calls affect a particular hit.

## Direct VS selection and scoring

The old late write in the `try1` trace changed portraits and HUD names,
but the models were still those of the original cursor choices. Replacing
the completed selection is too late. Models begin loading when a choice
is confirmed, well before the game enters 4/1.

The new driver steers both selectors while mode/submode is 5/4. The
record at `0x440D08 + side * 0x1C` has state 1 while picking. Write the
grid index at +4 and the highlighted ID at +0x10. Read the cell order
from the running game's bytes at 0x520460 and expose the requested ID
at `0x440A68 + 12 * cell + 6` for the session. This also works on a
fresh boot without saving unlocks. The selector word at +8 changed at
311, before any pick. Use the first unfilled record at 0x440C28 instead.
Square selects costume 0, cross 1 and START requests the extra costume.
See [the roster](roster.md) for names and variants.

The `cursor2` run used a no-card boot, both pads, TAG_QUICK=140, and
PS2G_FIGHT=`0+1,2+3,0,1,30,0+1,0+1;4+5,6+7,1,1,40,1+0,1+0`.
The lab sent R1 to both pads on live ticks 10 through 14. After 140
live ticks it reduced one fighter's life and the time remaining for a
fast decision. The match driver never writes life, wins or the result.

| Host VBlank | Observation |
| --- | --- |
| 342, 349, 362, 369 | Native selection recorded Lei, Paul, King and Law in that order. |
| 510, 511 | Handed over picks, then set stage, wins needed and clock preset. |
| 770, 803 | Paul and Lei on screen, then first live input with state 1. |
| 831, 910 | Active member indices changed to 1 on both sides, Law and King visible. |
| 945, 946 | State 2, P1 +0x5A incremented, 0x43B817 became 1. MatchOver 1-0 then Idle. |
| 947, 1109 | Called next, then returned to character select. |
| 1313, 1314 | New picks, stage 1 and 40 seconds. |
| 1586, 1615 | Yoshimitsu and Hwoarang live, then Nina and Xiaoyu tagged in. |
| 1728, 1729 | State 2, P2 +0x5A incremented, 0x43B817 became 2. MatchOver 0-1 then Idle. |

The two active slots report wins even after changing partners. The
30 and 40 second choices loaded 2160 and 2820 ticks. MatchOver lasts
one call. Hold emulation at Idle while waiting for the next shared line.
These are observations on one PC. Both players must use the same boot
arguments, RTC and card policy. Do not use the observed frame numbers
as deadlines.
