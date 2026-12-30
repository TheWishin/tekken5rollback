# RecompLauncher

Each stand-alone Windows release uses one format 1 manifest. Copy the selected
game's manifest to the top of the install alongside its launcher executable.
Keep the matching profile in `games/<id>/profile.json`. Ship the portable Python
interpreter with Tk, both Python executables, the launcher, the lobby client,
the build tools and `bin/runtime/ps2play.exe`. Exclude personal settings, saves,
logs, build outputs, disc images and RecompLauncher's data from the archive.

| Game | Manifest in this checkout | Supported USA disc |
| --- | --- | --- |
| Tekken 5 Rollback | `games/t5ps2/recomplauncher.json` | SLUS-21059 v1.00 |
| Tekken Tag Rollback | `games/tag1/recomplauncher.json` | SLUS-20001 v2.00 |

## Setup and Play

Choose the image of your own disc and leave it in place after setup. The
manifest checks the disc serial and ISO 9660 boot filename. The launcher checks
the boot program against the profile. The shared builder checks the whole
image and handles retries and cached steps. If setup stops, run it again
with the same image. Build details go to `logs/build_game.log`.

Play opens the game launcher, including Online. In managed mode
`RECOMPLAUNCHER=1` and `PS2G_ISO` select the image even after it moves.
RecompLauncher manages updates. The settings editor uses the launcher's JSON
keys and stores boolean choices as strings. The launcher also accepts JSON
booleans. Back up `save/` (including controls) and `launcher/settings.json`.
The folder actions open saves and controls or logs.

For direct offline play, run these commands in the unpacked release folder.
Set `$iso` to your image path. With both profiles present, add
`--game t5ps2` or `--game tag1` before `prepare` or `play`.

```powershell
.\python\python.exe -I launcher\ps2_cli.py prepare "--iso=$iso"
.\python\python.exe -I launcher\ps2_cli.py play "--iso=$iso" --resolution=1080p --fullscreen
```

Setup prints `progress <fraction> <message>` and `wrong-input game <reason>`.
Exit codes 20 through 25 mean wrong image, build failure, incomplete install,
file error, busy and insufficient disk space respectively. Offline play
passes through the player's exit code. Command-line display and audio
overrides apply to that run only.

## Offline checks

From the checkout run
`python -I -B -m unittest discover -s launcher/tests -p test_cli.py -v`.
The tests use disposable installs, artificial images and stand-ins for the
builder and player. Before releasing, check each staged root manifest against
the format 1 schema, then try setup, cancellation and retry, Play, backup and
restore with the packaged interpreter and the supported disc. Confirm that a
release update preserves the settings and saves.
