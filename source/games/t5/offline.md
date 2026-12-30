<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Tekken 5 USA v1.00 offline probes

The numbered probes are from before the restart. I checked the
contact sheets and logs again. Each numbered probe ran to its 3,600-frame
limit. Story ran to 2,400 frames and VS2 to 3,500. The logs end at the requested
limit, with no missing-code halt. These picture checks do not measure PC
speed or establish VU1 coverage.

Seconds are approximate active play from the round clock or the sampled
frame range at 60 Hz. A zero means the script did not reach gameplay.
A dash means untested or untimed. Picture paths are relative to the local
`D:/tekken-ps2/runs/covt5/` folder. Each run folder also contains `log.txt`.
No captures ship with the source.

| Mode | Reached | Seconds | Problem or limit | Pictures |
|---|---|---:|---|---|
| Story Battle | Raven vs Hwoarang, stage 1, hits | 8 | Stopped at 52 on the clock. The scenario comment names Jin. | `story1/sheet.png`, `offline/story.png` |
| Arcade Battle | Raven vs Nina, KO and replay | 22 | First round only | `probe1/a.png` |
| Time Attack | Raven vs Bryan, KO and replay | 18 | First round only | `probe2/a.png` |
| VS Battle, two pads | King vs Feng, KO and replay | 15 | First round in this run | `vs2/a.png` |
| Team Battle | Team size 4, three portraits filled | 0 | Repeated confirmation on the same fighter did not complete the team | `probe3/a.png`, `probe3/b.png` |
| Survival | Raven vs Christie, KO and replay | 19 | First opponent only | `probe4/a.png` |
| Practice | Raven mirror, hits and two-hit combos on ice | ≥23 | Frames 1820 to 3240 | `offline/practice.png`, `probe5/sheet.png` |
| Devil Within | Title and New Game menu | 0 | Cleared three card prompts, still at New Game at 4575 | `devil3sum.png` |
| Arcade History, Tekken 1 | Kazuya vs Michelle, Kyoto | 17 | Repeated unmapped writes to 1F802041 at PC 100914. Fight continues. | `arc0sum.png`, `arc0/shots` |
| Arcade History, Tekken 2 | Jun vs Lei, stage 1 | 30 | Repeated unmapped writes to 1F802041, including PC 100A60. Round continued to the frame limit. | `arc1menu.png`, `arc1sum.png` |
| Arcade History, Tekken 3 | Xiaoyu select | 0 | Gameplay pending | `arc2menu.png` |
| Arcade History, StarBlade | Unavailable | — | The standalone entry is explicitly excluded by `host/modes.cpp`. | — |
| StarBlade at boot | Flight sequence and Start prompt | 8 | Frames 200 to 700, then skipped into the main game | `story1/sheet.png` |
| Customize | Name editor, typed characters, returned to menu | — | Character edits and persistence untested | `probe8/a.png` |
| Options | Game Options, highlighted Rounds, returned to menu | — | Defaults 2 rounds and 60 seconds. Persistence untested | `probe9/a.png` |
| Memory card | No-card prompt at boot | 0 | No save or reload tested | `story1/sheet.png` |
| Attract mode and movies | Unverified | — | No dedicated run | — |

The numbered probes used `scn/probeN.txt` under the run root, generated from
the corresponding `.scn` with `devtools/scn.py`. The shared boot sequence is
in `tests/scenarios_usa/boot.scn`. For VS2 the second pad used
`--press2-file scn/vs2.p2.txt`. The common runner settings were
`--gs irongs --rtc 1735689600 --threads ee-vu-gs --frame-every 20`.
The story script is `tests/scenarios/story_fight.txt`, sampled every 100 frames.

Arcade History used `scn/arc0.txt` and variants `arc1.txt` and `arc2.txt`.
The latter two pressed Right at 1420, then again at 1470 for Tekken 3.
Both used a 4400-frame budget and sampled every 100 frames. See
`arc1.cmdline` and `arc2.cmdline` for the local runner arguments.
