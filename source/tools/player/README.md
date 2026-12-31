<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Building a player package

The launcher invokes the installed interpreter with `-I tools/player/build_game.py --game ID --iso PATH`.
The build writes to `game/` and `logs/`. The launcher passes the original image as `PS2G_ISO` when starting
the game. Keep the image available after building. The game reads it while running.

## Integration

Build one Windows x64 DLL host per title. With the player module merged, use
`-DT5_GAME_DLL=ON -DPS2PLAY=ON -DT5_PLAY=OFF -DPS2PLAY_GAME=tag1` or change the last value to `t5ps2`.
Build the `ps2play` target. Check its link inputs for `host_loader.cpp` and the absence of `ps2game` and generated units.
The same DLL option builds a headless `t5run` target for validation. See [the ABI](../../engine/gamedll/README.md).

Build the three programs of BUILD GAME with Microsoft's compiler: `python tools/player/build_translators.py --game <tag1|t5ps2> --out <folder>`,
and give that folder to `package_release.py --tools`. The versions the CMake build makes write the same files, but Microsoft
Defender takes them for a trojan by guess. Look up every program of the package on VirusTotal by itself before a release:
a clean ZIP says nothing about the programs inside it.

Rebuild the developer tools from the same tree and place `eerecomp.exe`, `vurecomp.exe` and `t5disc.exe`
in one developer output directory. Use the wide-path version of t5disc. For VU0, merge the recipes,
`tools/vu0_extract.py`, the runtime and the translator together. Confirm the EE and VU1 tree digests
against reviewed local reference outputs before changing `EE_VU1_TREES` in translate.py.

Run from the merged checkout. Use the common slot wrapper for builds and tests on shared machines.

```powershell
python -B tools/player/package_release.py --game tag1 --runtime <ps2play.exe> --tools <tools> --stub <launcher.exe> --source <reviewed-source> --scanner <scan_runs.exe> --private <reference> --stage <new-folder> --out <new-zip>
```

Repeat `--dll FILE` for runtime dependencies. Use `--t4 PATH` to select the local T4 Windows package that
supplies Python, Tcl/Tk, LLVM and their notices. Review the corresponding source tree before packaging,
including the modified engine, host, player, tools, build scripts and published IronGS source.
Keep private servers, personal settings, game files and translations out of that tree.
Supply the per-game private reference directory for comparison only.
A scan failure prevents publication of the archive. `--common PATH` accepts independently audited material
for common 16-byte sequences. Review raw matches and the independent evidence, including executable provenance.
An exact byte scanner cannot detect transformed data or prove how a binary was linked.

`--dev` produces a builder-only test archive. It accepts a DLL-host t5run and omits the launcher, lobby,
source and release gates. Never distribute this archive.

## Recovery and testing

The CLI returns 0 on success, 1 for a build error or busy install, 2 for a rejected disc, 3 for insufficient
space and 4 for cancellation. Touch `logs/build_game.cancel` to cancel. The next run clears a stale marker.
Windows releases the file lock on exit. A completed install requires matching build IDs in game.dll and
build_id.txt. The builder publishes that text file last.

Use `--jobs N` to limit compilation or `--force` to regenerate and recompile. For diagnosis, `--steps` runs
prerequisites through the last named stage in verify, extract, translate, compile, link, publish order.
Only publish installs a new DLL. The launcher always runs the full pipeline.

Run `devtools/test_player_zip.py ZIP DEST --game ID --iso PATH --repeat` under a build slot to compare
two clean installations with Windows-only PATH. Use `--resume` for an interrupted test.
`devtools/test_player_restart.py ZIP DEST --game ID --iso PATH` exercises interruption and fault handling.
For frame comparisons, use `devtools/compare_player.py` on two audit directories made with the same runtime,
arguments, boot image, RTC and scenario. Only the registration method should differ.
