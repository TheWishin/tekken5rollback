# The beta tree: one checkout, both games

Branch `beta` holds every part of both PC versions (Tekken 5, id `t5ps2`, and Tekken Tag Tournament 1, id `tag1`):
engine, renderer link, VU0 and VU1 translators, match drivers, lockstep and rollback sessions, the window program
`ps2play`, the player's build tools, lobby client and launcher, documents and the test suites.

No game data is in this tree and none may be added: the game code is translated on the player's PC from the player's
own disc image. Examples below write only into folders outside the checkout.

Names used below: `<src>` this checkout, `<build>` a build folder per game, `<install>` a staged player folder per
game, `<iso>` the player's disc image, `<out>` a new empty folder for one run.

## 1. Build the programs (developer PC: Visual Studio Build Tools, LLVM, CMake, Ninja)

```
devtools\build_player.cmd <src> tag1  <build-tag1> 12
devtools\build_player.cmd <src> t5ps2 <build-t5>   12
```

Each call builds `ps2play.exe` (window program), `t5run.exe` (headless test program), `eerecomp.exe`,
`vurecomp.exe` and `t5disc.exe` (the player's build tools) as hosts of a separately built `game.dll`. Logs:
`<build>\configure.log`, `<build>\build.log`.

## 2. Stage a player folder (what a release unpacks to; `--dev` leaves out the launcher stub and the scan)

```
python -B tools/player/package_release.py --dev --game tag1  --runtime <build-tag1>/ps2play.exe --tools <build-tag1> --stage <install-tag1>
python -B tools/player/package_release.py --dev --game t5ps2 --runtime <build-t5>/ps2play.exe   --tools <build-t5>   --stage <install-t5>
copy <build-…>\t5run.exe <install-…>\bin\runtime\      (only for the headless tests)
```

## 3. Build game.dll from the disc (the player's one button does exactly this)

```
cd <install-tag1>
python\python.exe -I tools\player\build_game.py --game tag1  --iso <iso> --jobs 8
cd <install-t5>
python\python.exe -I tools\player\build_game.py --game t5ps2 --iso <iso> --jobs 8
```

Ends with `BUILD OK` and writes `<install>\game\game.dll` and `game\build_id.txt`. The build id covers the disc,
`ps2play.exe`, the tools, the compiler and the recipes: after any change of `ps2play.exe` stage again and build
again, and both players of a match need the same id. Tag takes about half a minute, Tekken 5 four to five minutes.

## 4. A fight straight from the start

```
python -B devtools/beta_fight.py tag1  <install-tag1> <iso> <out> --winner 1 --shot-frame 3000
python -B devtools/beta_fight.py t5ps2 <install-t5>   <iso> <out> --winner 2 --shot-frame 4100
```

Starts `ps2play.exe` muted, in the background, with `PS2G_FIGHT` (Tag `0+1,2+3,4,2,60,0+1,1+0`, Tekken 5
`0,2,4,2,60,0,1`) and a scripted pad for the side that shall win, prints the match phases and fails unless the match
ends with that winner. `<out>\shot.png` is the picture at the asked frame, `<out>\player.log` the program's log.

By hand: set `PS2G_FIGHT`, `PS2G_ISO=<iso>` and run `<install>\bin\runtime\ps2play.exe --root <install> --game <id>`.

## 5. Two players on one PC (lockstep, result files, rematch in the same processes)

```
python -B player/loopback.py tag1  <install-tag1>/bin/runtime <out> <iso> --game-dir <install-tag1>/game --rematch
python -B player/loopback.py t5ps2 <install-t5>/bin/runtime   <out> <iso> --game-dir <install-t5>/game   --rematch
```

Host and join on 127.0.0.1 as in notes/INTERFACES.md (`PS2G_NET=host:<port>` / `join:127.0.0.1:<port>`,
`PS2G_CTL_DIR`, `PS2G_RESULT_FILE`). Passes when both result files of each match agree: same winner, same hash,
`end` finished, result proven. `--winner 2` lets the joining side win.

Headless, with a lossy link or a killed peer:

```
python -B tests/net/lockstep_pair.py --game tag --exe <install-tag1>/bin/runtime/t5run.exe --out <out> --fight "0+1,2+3,4,2,60,0+1,1+0" --case normal --frames 12000
python -B tests/net/lockstep_pair.py --game t5  --exe <install-t5>/bin/runtime/t5run.exe   --out <out> --fight "0,2,4,2,60,0,1" --case normal --loss 3 --rtt 60 --frames 12000
python -B tests/net/lockstep_pair.py --game tag --exe <install-tag1>/bin/runtime/t5run.exe --out <out> --case kill --net-timeout 8
```

## 6. Test suites

| Part | Command | Result on 30 Dec |
|---|---|---|
| Launcher | `<install>\python\python.exe -B -m unittest discover -s launcher/tests -p "test_*.py"` with `PS2L_LOBBY_PATH=<src>/lobby` and USERPROFILE, APPDATA, LOCALAPPDATA, TEMP pointing into a scratch folder | 34 tests, OK, 2 skipped (need built stubs) |
| Lobby | `python -I -B lobby/tools/run_suite.py --game t5ps2 --game tag1 --out <out> --jobs 6` | 167 modules and 1,860 tests per game; see below |
| Player tools | `python -B -m unittest discover -s tests/player -p "test_*.py"`; `python -B tools/player/test_scan_release.py <scan_runs.exe>` | 5 tests OK; scanner checks passed |
| Net, match drivers, video mode, pads, bindings, HID reports | `devtools\beta_unit.cmd <src> <out>` | 7 of 7 passed (net: 989,217 checks) |
| EE | `cmake -S tests/ee`, `ctest` | 3 of 3 |
| VU | `cmake -S tests/vu -DVU_ISA=sse41` and `avx2`, `python -B tests/vu/compare.py <sse>/vutests.exe <avx>/vutests.exe` | same digest on both; 41 of 1,372,663 checks fail (tests/vu/README.md) |
| IOP, kernel, SPU2 | `cmake -S tests/iop`, `ctest` | 7 of 15 (tests/iop/README.md) |
| Engine | `cmake -S engine -DPS2_BUILD_TESTS=ON`, `ctest` | 8 of 10; `gt3_state` expects an old state version, `gt3_core` needs a Unix shell |

Lobby modules that failed here: `test_ps2_deploy` (3 of 19: the PC-side deploy script and its document belong to the
private server tree and are not in this branch), `test_relays` (1 of 33 for tag1: the relay-only install test needs
its staging shell), `test_tournaments` (1 of 64: a 0.3 s sign-up window, load dependent: passed alone for Tekken 5),
`test_resume_idle` (1 of 8 once for Tekken 5, passed alone).

## 7. Things to know

- `ps2play` runs the EE, VU1 and the renderer on three threads. `PS2G_THREADS=ee-gs` selects the older two-thread
  layout. The machine state per frame does not depend on the layout.
- The EE instruction corrections of the EE tests are in: the per-frame fingerprint column `ee_registers` differs
  from older reference runs from the first fight frames on; the other eleven columns (RAM, scratchpad, VU and IOP
  memory, SPU2, events) are equal on every frame.
- Speed on the development PC: Tekken 5 fights hold 59.9 pictures a second. Tag fights need about 17.5 ms of EE
  time a frame, so they run at 85 to 92 % speed (50 to 55 pictures a second).
