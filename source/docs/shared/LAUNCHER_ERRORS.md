# Launcher messages

For Tekken 5 Rollback and Tekken Tag Rollback. Find the first few words of the message here. The English text is shortened where the launcher adds a name, a path or details from Windows.

**Keep your saves.** Before replacing a standalone installation, close the game and launcher. Back up `save/` and `launcher/settings.json`. Extract the full player zip into a new, empty folder where you can create files. Keep each game in its own folder. Restore your saves and any healthy settings, then build from your own ISO again. Leave the old folder intact until you have checked the new one.

## Opening the launcher

| Message | What to do |
| --- | --- |
| `Could not start` … `Extract the complete zip to a folder you can write to.` | Start the launcher from the extracted folder. Keep its `python/` and `launcher/` folders beside it. If an update stopped halfway and the launcher will not open, use the recovery steps above. |
| `could not start: a part of this folder is missing.` | Extract a fresh copy. A required launcher or lobby module failed to load. Save the last line of the message if it happens again. |
| `The lobby client is missing from this folder` | Check for `lobby/ps2lobby/` in the extracted folder. Extract the full player zip again. Even the launcher window uses parts of this client. |
| `has no part` | Files may come from different releases. Extract the same version of the launcher and lobby together. |
| `Extract the whole zip to a folder you can write to, then start the launcher there.` | Windows blocked a test write in the game folder or its launcher subfolder. Use an ordinary local folder with write access. |
| `Settings were damaged. Defaults are active.` | Choose the ISO and your preferences again. The launcher tries to keep the old settings as `settings.json.bad`. Leave that file aside. |
| `Could not save settings.json.` | Close other editors, check free space and make sure the launcher can write to its folder. Set your choices again. |
| `Nothing there yet.` | The requested log does not exist. Try building or starting the game first. |
| `Could not open the file or folder.` | Check the path in Windows. Open text logs with a text editor. If the folder is inaccessible, use a writable installation. |
| `Restart to change language.` | Close and reopen the launcher after changing **Settings → Language**. |

## Finding the ISO

Use the ISO of your own original USA disc. Tekken 5 requires SLUS-21059 v1.00. Tekken Tag Tournament requires SLUS-20001 v2.00. Keep the file on a connected drive while playing.

| Message | What to do |
| --- | --- |
| `Choose your disc image first.` | Open **Build → Browse…** and select the ISO file. |
| `Choose the image of your` … `disc with Browse.` | Select a file in **Browse…**. A blank field or a folder cannot be checked. |
| `Found` … `disc image(s), none is` … | The automatic search found no matching boot file. Use **Browse…** to select your local ISO yourself. |
| `Your saved image is not there any more` | Check the suggested replacement path. Select your ISO with **Browse…** if the path is wrong. |
| `This file is not there any more.` | Reconnect the drive or select the ISO in its current location. |
| `Your disc image is not where it was.` | Open **Build**, choose the ISO again and wait for the disc check to finish. |
| `This is another disc` | Match the serial to the selected game. Check that you started the right launcher. |
| `but another pressing: its game program differs from the supported one.` | Check the version as well as the serial. If both match, make a fresh unmodified ISO from your disc. |
| `This file is not a readable PS2 disc image.` | Select the complete, locally readable ISO. Renaming an archive or another format will not convert it. |
| `Disc checked` | The quick check passed. **BUILD GAME** still checks the whole file and may reject damaged data elsewhere in it. |

## Build and installation checks

Open **Build → Details**. A cross or `missing:` shows the file the launcher could not find. Extract the entire release again and choose **Check again**. Keep Windows security enabled. Review any security alert before trying to run a blocked file.

| Message or missing part | What to do |
| --- | --- |
| `Complete: everything the build needs is in this folder.` | The required tools are present. Select your ISO and start the build. |
| `Building the game… You can keep using the PC; do not move the disc image.` | Leave the drive connected and wait for the build to finish. |
| `Checking your disc image` | The builder is reading the whole ISO. Let the check finish. |
| `Unpacking the game files` | The builder is extracting the files it needs locally. Keep the folder writable. |
| `Translating the game code` | The tools are preparing source files on your PC. Keep these files private. |
| `Checking the translated code` | Wait while the builder checks the translation against the expected version. |
| `Compiling the game (the long step)` | Let the file counter advance. Close other heavy applications if the PC runs low on memory. |
| `Putting the game together` | Keep the game closed so that the linker can write the new library. |
| `Finishing` | Let the builder save the build ID and finish the installation. |
| `Done` | Check the final message and try an offline game. |
| `Build finished. You can play now.` | The launcher switches to **Play offline**. Leave the ISO in place. |
| `This folder is incomplete.` | Check the list below. Use the full player package in a fresh folder. |
| `This folder is incomplete. Missing file` | The launcher cannot find the build script at the path shown. Extract again with all subfolders. |
| `Python (included)` | Check for `python/python.exe`. The launcher also uses `python/pythonw.exe`. Restore the bundled copy. |
| `Compiler (included)` | Check for `toolchain/llvm/bin/clang-cl.exe`. Restore the whole toolchain from the release. |
| `Linker (included)` | Check for `toolchain/llvm/bin/lld-link.exe`. Restore the whole toolchain. |
| `Game program (included)` | Check for `bin/runtime/ps2play.exe`. Extract the matching runtime with its libraries. |
| `Translator (included)` | Check for `bin/tools/eerecomp.exe`. Restore all bundled tools together. |
| `Build script (included)` | Check for `tools/player/build_game.py`. Restore the complete release folder. |
| `Close the game or stop the online session before building.` | Finish the match, leave the queue or room and close the game. Retry **BUILD GAME**. |
| `Could not start Python.` | Read the Windows error beside it. Close other builds, check write access and restore the bundled Python folder if incomplete. |
| `Stop the build? You can resume it later.` | Decline to keep building. Confirm to stop and restart later with the same ISO. |
| `Stop the build and close the launcher?` | Confirm only if you want to pause setup and exit. |
| `Cancelled. Press BUILD GAME again` | Choose **BUILD GAME** to resume. Keep the work already in the game folder. |
| `The last build was interrupted.` | Reopen **Build**, confirm the same ISO and press **BUILD GAME**. |
| `This is not the supported disc.` | The full check failed. Verify the serial, version and unmodified ISO. |
| `The build refused the disc image.` | If the version matches, make a fresh ISO from the original disc. |
| `Not enough free disk space.` | Free space on the drive holding the extracted folder and retry **BUILD GAME**. |
| `The disk is full.` | Check that drive even if the ISO is on another drive. Free space and try again. |
| `Another program blocked the build.` | Check Windows security history and folder permissions. If a threat is reported, stop and verify the release before continuing. |
| `The build stopped.` | Use **Open build log**. Find the first error in `logs/build_game.log`, correct it and retry. See [build errors](BUILD_ERRORS.md). If it stops at the same step, save a report. |
| `no_result` | The builder finished without a usable `game/game.dll` and 16-digit hexadecimal ID in `game/build_id.txt`. Check for blocked writes and rebuild. Never edit the ID. |

## Starting or closing a game

| Message | What to do |
| --- | --- |
| `Open Build, choose your` … `disc image and press BUILD GAME.` | Finish building in this installation before using **PLAY OFFLINE**. |
| `The game is already running in this folder. Close it first.` | Return to the existing game and close its window. Wait for it to exit. |
| `The game could not be started.` | Read the Windows error and the path shown. Check that the runtime is present and the logs folder is writable. |
| `stopped from the launcher` | **Stop game** ended the program. Start it again when ready. |
| `The game stopped responding` or exit 6 | Open **Play offline → Check my problem...**. Retry once and note the exact point where it freezes. |
| `the game window was closed during an online match` or exit 7 | The session ended early. Return to the lobby and arrange another match. |
| `The game found no usable graphics.` or exit 13 | If this happened mid-match, check the game log for a desync first. For graphics failures, update the graphics driver. In **Settings → Picture → Renderer**, try another option and test offline. |
| `The game stopped unexpectedly` | Note the time and code. Choose **Open newest game log** before retrying. Look up the last error in [game errors](GAME_ERRORS.md). |
| `ended with error code 0x` … | Keep the entire hexadecimal code and the last lines of `logs/launcher/last_run.log` for a report. |
| `The log is empty.` | The player exited before writing useful output. Record the exit code and any Windows dialog. |
| `Running under Wine or Proton` | This is a compatibility hint. Try **Vulkan** under **Settings → Picture → Renderer** if the image is wrong. |

## Play online

| Message | What to do |
| --- | --- |
| `Connecting to {server}...` | Wait for the connection test. Check the selected lobby if it times out. |
| `Connection OK. Ping {ms} ms.` | The lobby responded. The delay to your opponent may be different. |
| `report not sent:` | Save a local copy and check the connection before retrying. |
| `report failed:` | Check available space and access to the selected logs. Try a smaller report. |
| `could not open the folder:` | Use File Explorer to open the selected report folder and check permissions. |
| `The online page could not be opened.` | Extract the full release into a new folder. If it recurs, include the exception shown below the message in a report. |
| `The game is not built.` | Check that **Play offline** is ready, the ISO remains accessible and both build outputs exist. Rebuild if needed. |
| `(build the game first)` | The launcher could not read a valid build ID. Use **BUILD GAME**. Compare the resulting ID and version with your opponent's. |
| `The server answered, but UDP is blocked.` | The lobby replied but the UDP check timed out. Check the firewall rules for this launcher and player on your trusted network. Retry on another network if possible. See your game's online guide for ports. |
| `Close the running game first (Stop game on the Play tab).` | The tab is labelled **Play offline**. Close the existing game or choose **Stop game** there after finishing play. |
| `Closing the launcher ends your online game now. Close it?` | Decline to keep playing. Leave the launcher open through the result. |

## Controllers and keyboard

Open **Settings → Set up controllers…**. Select the device, make changes and press **Save** before starting the game.

| Message | What to do |
| --- | --- |
| `Launcher button bindings and macros take priority` | Set the bindings in the launcher. In-game changes may be overridden. |
| `Online, only player 1 plays` | Set and test **P1** for your local inputs, even if the lobby puts you on the right. |
| `No pad` | Connect a controller and press a button in the controls window. Check **Pressed now** and the player assignment. |
| `Cannot read controls.ini. Check file permissions.` | Close other editors and check read access to `save/controls.ini`. Keep a backup before replacing damaged settings. |
| `Close the game to change controls.` | Finish playing, searching or building before editing and saving. |
| `Controls changed. Try again.` | Another change was detected. Note unsaved edits, use **Revert** to reload and apply your changes again. |
| `Could not save controls.ini. Check file permissions.` | Check free space and write access to `save/`. Close other editors and retry **Save**. |
| `Both players use the same keys. Change one layout.` | Give each player separate keys or turn off the unused keyboard. |
| `Cannot use this setup. Disconnect other pads or choose another player.` | Disconnect unused controllers, reselect the device and check **Plays as**. |
| `Choose another key.` | The key is reserved or unrecognised. Try an ordinary letter key. |
| `Press one button at a time.` | Release all buttons, centre the sticks and press one button for the selected action. |
| `Nothing changed.` | Capture was cancelled or timed out. Keep the window active and try **Set selected** again. |
| `Save the changes to controls.ini?` | Save to keep the changes, decline to discard them or cancel to continue editing. |

## Checking a problem and saving a report

**Check my problem...** reads local information. **Report a problem...** lets you select logs. Save locally and inspect the zip before sharing it. Keep passwords, recovery codes, private paths, contact details and disc files out of public reports.

| Message | What to do |
| --- | --- |
| `No known problem found.` | The checks cover common failures only. Note the steps that reproduce the issue and save a report. |
| `Could not look at the files` | Check read access to `logs/` and the path named in the error. Close any program locking a log. |
| `Nothing found yet: no game log, no build log.` | Run the affected step once from this installation, then reopen the report dialog. |
| `The report could not be made` | Check space and write access to `logs/reports/`. Try again with only the relevant logs selected. |
| `Links/reparse points are not report sources.` | Use a local installation and log folders without links or junctions. |
| `Choose a file inside the game's folder or its RecompLauncher data folder.` | Save to a new zip within one of the permitted folders. |
| `Could not save the problem report` | Use a new file name for the command-line report. Existing files are protected from replacement. |
| `not found.` in `report.txt` | A selected log did not exist. Reproduce the problem if you need that log. |
| `omitted (over 64 MiB).` | The report skipped a large log. Describe the failure and include only a short, reviewed excerpt if needed. |
| `[diagnostic record omitted: private content]` | The privacy filter removed a line. Leave it out. Review the remaining material before sharing. |
| `The server cannot take reports yet.` | Use **Save report**. Keep the zip until a trusted support channel is available. |
| `Enough reports from this PC for today.` | Save the zip locally and wait before submitting another report. |
| `The report is too big to send.` | Deselect unrelated logs. Save a local copy if the report still exceeds the limit. |
| `The server could not be reached.` | Save locally. Check connectivity and retry later. Keep server identity checks enabled. |
| `The report could not be sent` | Record the reason, save the report locally and retry only after correcting the problem. |

## Updates and recovery

**Check for updates** is at the top of the launcher. It looks for a new version only when you press it. Saves, controls,
settings, login and ISO stay. If an update fails, your version keeps working.

| Message | What to do |
| --- | --- |
| `RecompLauncher handles updates.` | Use RecompLauncher to manage this installation. |
| `OpenRecomp-FGC handles updates.` | Use OpenRecomp-FGC to manage this installation. |
| `There is no release to update from yet.` | This copy has no configured release channel. Keep your current installation. |
| `Updates require a standalone release.` | Use the package manager that installed the game, or use a separate standalone folder. |
| `No update available.` | No newer matching release was offered. Compare versions with your opponent before playing. |
| `Version {…} is ready. It is installed by itself after your game, match, room or build.` | Finish playing. The update then goes on alone. **Cancel** keeps your version. |
| `Version {…} is ready to install.` | Save or discard your control changes, then press **Install and restart**. |
| `The lobby needs a newer version of the game.` … | Press **Check for updates**. Playing offline still works. |
| `Everybody else in the lobby plays another version.` … | Press **Check for updates**, or meet a friend who has your version. |
| `A newer version is out.` … | Press **Check for updates** to play against people who have it. |
| `This version needs the game built once more.` … | Open **Build** and press **BUILD GAME**. Your saves stay. |
| `Install` … `and restart?` | Save control changes and back up saves before accepting. Decline to keep the current version. |
| `Update failed. Check your connection and folder permissions.` | Check your connection and whether you can write to the folder, then try again. Your version still works. |
| `Not enough free disk space for the update.` … | Free about 1 GB on this drive and try again. |
| `The downloaded update is damaged or not genuine.` … | Nothing was installed. Try again later and report it if it repeats. |
| `The update was not installed, because a program from this folder is still running.` | Close all copies of the game and launcher. Reopen one and retry **Check for updates** if available. |
| `The last update was interrupted. The previous version cannot be put back yet` | Close windows using that folder, let any file scan finish and reopen the launcher. |
| `The last update was interrupted and cannot be undone automatically.` | Use the fresh-folder recovery steps at the top of this page. Rebuild from your own ISO. |
| `The update could not be installed. Your previous version is back and works as before.` | Restart the PC, then press **Check for updates** again. Report it if it repeats. |

### Technical update details

The window may show only the general update failure above. If diagnostics include one of these details, keep the existing installation and leave all verification checks enabled.

| Detail | What to do |
| --- | --- |
| `Update disabled.` | Check which application manages this installation. |
| `Update disabled or version not newer.` | Check the installed version and wait for a newer compatible release. |
| `Another update is in progress.` | Let the existing operation finish. Restart normally if it was interrupted. |
| `Update folder busy.` | Leave the update folder intact. Close other programs using it and retry. |
| `Cancelled.` | Restart the update check when ready. |
| `Download interrupted.` | Retry on a stable connection. |
| `The download was sent to` … | An unexpected redirect was blocked. Stop and report the redirect. |
| `Refused to download from` … | The source is outside the approved release location. Stop the update. |
| `The download came from` … | The final location failed verification. Discard the attempted update. |
| `Missing or untrusted release asset.` | Wait for a corrected release with all required files. |
| `The download is far bigger than a release should be.` | The size limit was exceeded. Report the package version. |
| `Release digest mismatch.` | The received file differs from the release metadata. Stop and report it. |
| `Release signature failed.` | The release checksums could not be authenticated. Wait for a verified release. |
| `no release public key to check the signature with` | The launcher lacks a verification key. Report the launcher version. |
| `the release has no usable signature file` | Wait for the publisher to supply a valid signature file. |
| `the signature file is not readable` | Retry once. If it repeats, report the damaged signature file. |
| `the signature file has an unknown format` | Check launcher compatibility with that release. |
| `the signature is for version` … | The signature belongs to another version. Wait for matching files. |
| `the release is signed by a key this launcher does not know` | Stop. Report the version and wait for confirmation from the publisher. |
| `the signature file holds no signature` | The signature file is incomplete. Wait for a corrected one. |
| `the signature does not match this release's SHA256SUMS` | The checksum list failed authentication. Stop and report it. |
| `Release checksum failed.` | The zip is missing from the signed list or differs from it. Stop and report it. |
| `The download is not a readable zip` | Retry the update. If the same package fails again, report it. |
| `The download contains an unexpected path` | The archive layout could overwrite protected files or place files outside the package. Leave it unopened and report the message. |
| `The download unpacks to far more than a release should.` | The expanded size exceeds the limit. Stop and report the package. |
| `The download is damaged` | The archive failed while unpacking. Retry once on a stable connection. |
| `Incomplete or mismatched standalone release.` | Confirm the correct game and package. Wait for a matching release. |
| `Invalid staged version.` | The prepared copy failed its version check. Restart the launcher to allow recovery. |
| `Player files cannot be replaced.` | An update tried to replace protected files. Back up your saves and report it. |
| `Unexpected program path.` | The update layout was rejected. Report the package version. |
| `Incomplete new installation.` | Reopen the launcher to allow recovery. Use a fresh folder if recovery fails. |
| `Invalid journal entry.` | The update recovery record is damaged. Follow the recovery prompt and keep your old folder. |

## RecompLauncher setup and command-line messages

These codes belong to `launcher/ps2_cli.py`. Direct offline play can also return the player's own exit code. A line starting with `progress` reports normal setup progress.

| Message or code | What to do |
| --- | --- |
| `error:` after `usage:` (2) | Check the command's help. Use `prepare` or `play` with `--iso` and quote paths that contain spaces. |
| `wrong-input game` (20) | Read the reason after the prefix and reselect the ISO using the checks below. |
| `Choose the uncompressed ISO image of your USA disc.` | Select the actual .iso file. Renaming a raw or compressed file does not convert it. |
| `The disc image is the wrong size.` | Compare the byte count with your troubleshooting guide. Make a fresh image of the supported disc. |
| `The disc image could not be opened.` | Check the drive and read permission, then reselect the ISO. |
| `The game program is missing. Extract the whole release zip again.` | Restore the entire installation including `bin/runtime/ps2play.exe` (code 22). |
| `File not found` | Check the ISO path and drive. Supply a file, including its extension. |
| `This file is file not found` | The image became inaccessible during the check. Reconnect the drive and retry. |
| `This file is not a readable PS2 disc image` | Check read access and make a complete ISO from your own supported disc. |
| `no SYSTEM.CNF` | The image lacks a usable PS2 startup file. Check that it is the complete disc image. |
| `no BOOT2 line` | The startup file does not identify a PS2 game. Make a fresh, unmodified ISO. |
| `This image is` … `Only` … `is supported.` | Choose the correct title and serial for this installation. |
| `The image is damaged: its game program cannot be read.` | Recreate the ISO from your original disc and check the storage drive. |
| `but not the supported pressing` | The serial matches but the program differs. Check the disc version. |
| `The build refused this image.` | The full check failed. Verify the original disc version and make an unmodified ISO. |
| `Could not build` … (21) | Read the reason in parentheses and check `logs/build_game.log`. Run setup again after fixing the cause. |
| `The game program is missing from this folder.` (22) | Restore the complete release including `bin/runtime/ps2play.exe`. |
| `The game is not built yet.` (22) | Run setup for this game and wait for `progress 1 Ready to play`. |
| `Your disc image is needed while you play` (22) | Keep the ISO on an accessible drive. Select the current file if it moved. |
| `The game profile is missing or does not match this installation.` (23) | Use the correct game's package and its own `profile.json`. Check any explicit `--game` choice. |
| `Could not run` … (23) | Read the operating system error. Check file permissions and the bundled program files. |
| `Close the other` … `game before starting another.` (24) | Close the running game in this folder and wait for it to exit. |
| `This folder is already in use.` (24) | Let the other build or session finish. Start one operation at a time. |
| `Not enough free disk space. Free up space and run setup again.` (25) | Free space on the installation drive and rerun setup. |
| `MISSING` in launcher self-test | Match the part to the installation checks above and restore the complete package. |
| `check(s) WRONG` in launcher self-test | Note which check failed and the release version. Report that detail privately. The full output may contain personal paths. |
