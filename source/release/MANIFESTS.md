# RecompLauncher packaging for the 0.1.0 betas

Use **one manifest per Windows x64 player ZIP**. These format 1 files are for
the stand-alone releases. The two titles need separate installations.

| Release file in this tree | Packager input | Expected player archive |
| --- | --- | --- |
| [Tekken 5 Rollback](t5ps2/recomplauncher.json) | `games/t5ps2/recomplauncher.json` | `Tekken5-Rollback-v0.1.0-beta.5-Windows-x64.zip` |
| [Tekken Tag Rollback](tag1/recomplauncher.json) | `games/tag1/recomplauncher.json` | `TekkenTag-Rollback-v0.1.0-beta.4-Windows-x64.zip` |

Before packaging, sync each release file to its packager input in the integrated
tree. Compare with the launcher branch first so later interface changes are
preserved. `tools/player/package_release.py` copies the input to
`recomplauncher.json` at the installation root, beside the game launcher.
Compare the staged bytes with the release file. A manifest in the source
archive alone does not enable Easy Setup.

## What the manifest does

- Ask for one ISO. Check the USA disc serial and ISO 9660 boot filename. Both
  profiles accept only ISO. In particular, a raw Tag CD track has a different
  sector size. The launcher probes the boot program and the builder checks
  the entire image against the profile's SHA-256. No CRC32 badge is claimed.
- Run `launcher/ps2_cli.py` with the bundled console Python for setup.
  `game/game.dll`, `game/build_id.txt` and `bin/runtime/ps2play.exe` must
  exist when setup finishes. The builder writes the build ID last. The ISO
  is still required on every start, so leave `keeps_copy` unset.
- Play opens `launcher/ps2_launcher.pyw` with the bundled windowed Python.
  Players choose offline or online there. `PS2L_GAME` selects the profile and
  `PS2G_ISO` supplies the current image path in managed mode.
- Expose the launcher language and eight display and sound settings. The
  renderer currently maps the two lowest resolution choices to native size.
  The software renderer always uses native resolution.
- Include only `save/` in save backups and cloud sync. It contains memory
  cards and controls. Edit `launcher/settings.json` in place through the
  config entry. Keep it out of cloud backups because it can include local
  paths and details of the last run. Keep logs, sessions and builds local.

## Release checks

1. Validate both JSON files against the local draft-07
   `recomplauncher.schema.json`. Match each name, serial, boot filename,
   extension and selected ID with the packaged profile. Check for both
   Python executables, Tk, both scripts and the lobby client in the archive.
2. In an isolated test installation, verify that the wrong image reopens
   the game input. Cancel setup and retry. Confirm progress reaches 1 and
   all three completion files exist. Repeat with an ISO path containing
   spaces and non-ASCII characters.
3. Check that Play opens the right launcher. Change a display setting and
   the language. Reopen it and check the selected values. Test an offline
   save, backup, restore and update. Check the other game stays untouched.
   Confirm the two folder actions open this installation's logs and saves.

The offline checks cover the schema, profiles, setup arguments, settings
and interpreter archive contents. A packaged Easy Setup run, restore and
update still need testing before release.
