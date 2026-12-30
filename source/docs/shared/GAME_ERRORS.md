# Game messages

For Tekken 5 Rollback and Tekken Tag Rollback on Windows. Choose **Open newest game log** in the launcher. Look for the first error above the final `[player]` line. Search this page for a few words or the reason in parentheses. The tables omit changing details such as paths and Windows error numbers.

Before sharing a report, remove personal paths, addresses, account details, keys and session information. Keep your ISO, generated files, memory cards and raw diagnostic dumps private. A short description of the steps, both build IDs, CPU models, graphics hardware and the first error is usually enough to start.

## Messages in the game window

| Message begins with | What to do |
|---|---|
| The game could not open a window. | Turn off **Fullscreen** and try **Auto** or **Direct3D 11** under **Renderer**. Check the `[video]` lines below. |
| The game could not start. | Check the first `[boot]` line. Reconnect the drive with the ISO. On **Build**, select the right ISO and press **BUILD GAME**. A save error needs a different fix, below. |
| The match could not start. | Check both players can start offline. Return to the lobby and make a new match with the same release and rules. Look for `[net]` details. |
| The game stopped responding. | Restart from the launcher. If it repeats, note the last action, stage, fighters and the reason after `stopped after`. |
| Could not save your progress. | Close the game normally. Back up the entire `save` folder before any further attempts. Check free space and write access. |
| The game is already running. | Close the other game window and allow it to finish saving before opening another. |
| The launch settings are invalid. | Open the launcher from the extracted package, restore ordinary settings and start there. Remove custom launch options. |

If you only have an exit number, check which program printed it. The game's own codes are separate from the builder's codes.

| Game exit | Where to look |
|---|---|
| 0 | Normal exit. Check the launcher for any match result. |
| 1 | Disc, local build or launch settings. |
| 3 | Match setup or result error. Check the first `[net]` detail. |
| 6 | Game halt, match start or save failure. Check the last `[player]` message. |
| 7 | The game window was closed during a session. The network log may show 14 for the local quit. |
| 10 | Connection refused, no reply or a mismatch. Read the reason before rebuilding. |
| 11 | The other player left. |
| 12 | A timeout. Check both games and the connection. |
| 13 | At window startup, check `[video]`. During a match, check for `desync` or `peer_desync` before changing graphics settings. |
| 15 | Another network failure. Check for a lost or restarted peer. |

## Disc and local build

Use your own original USA disc. Tekken 5 needs **SLUS-21059 v1.00** (`SLUS_210.59`, ISO size 4,483,547,136 bytes). Tekken Tag Tournament needs **SLUS-20001 v2.00** (`SLUS_200.01`, ISO size 634,030,080 bytes). Those file names identify the program **inside** the ISO. Choose the ISO itself. Leave it available while playing.

| Message or fragment | What to do |
|---|---|
| Choose your disc image in the launcher. | The saved path is missing or unavailable. Reconnect the drive and select the ISO again. |
| Choose a complete USA disc image for | Check the exact size above. If necessary, make a fresh ISO from the correct disc. Renaming a different format won't work. |
| Cannot read the disc image. | Make sure the file is fully available locally and readable. Close tools that have locked it. |
| The disc does not contain the supported USA version of | The program inside the ISO could not be read or verified. Check the disc version and run the build check again. |
| Cannot start the program on this disc. | The verified program could not be loaded. Retry with a clean build and report the failure if it persists. |
| Unknown game. | Start the launcher for the intended game in its own folder. |
| This developer build was linked for a different game. | Extract the correct player package into a fresh folder. |
| Cannot find the game folder. | Extract everything together and open the launcher from that folder. |
| is missing: the game was not built yet | Create `game\game.dll` locally with **BUILD GAME**. Check for a failed or interrupted build. |
| cannot be loaded (Windows error | Note the number. Verify extraction, check Windows security history for blocked files, then rebuild locally. Never substitute a DLL from elsewhere. |
| was built for another version of the game program | Rebuild with the launcher and runtime from the same release. |
| The game build is incomplete. | Let **BUILD GAME** finish. The build ID file is absent or inconsistent. |
| The game files do not match. | Rebuild in this game's folder. Leave `game\build_id.txt` and `game\game.dll` together. Never edit the ID to match another player. |
| was built for a different processor | Rebuild on the PC you will use to play. |
| does not fit this game program (another version of the boundary) | The runtime and local DLL use different interfaces. Extract a fresh release and build again. |
| does not fit this game program (another layout of the processor state) | The two parts disagree on the console state format. Rebuild with the same release. |
| does not fit this game program (main memory at another place) | Restart and rebuild locally. If it repeats, include this exact reason in a report. |
| does not fit this game program (functions this game program does not have) | The DLL needs features missing in the runtime. Use one complete release and rebuild. |
| does not fit this game program (unknown reason) | Try one fresh extraction and build. Report a repeat with the release and CPU model. |
| game.dll is a Windows build | Use the Windows x64 player package. |
| The session requires another game build. | Both players should reopen their launchers, compare versions and rebuild if prompted. Start a fresh match. |
| `[boot]` … `game.dll, ISA` or `linked,` | The game code loaded. The number or name describes the processor instructions in use. Continue to the next log line. |

## Saving offline

Close the game before copying anything. Keep a separate backup of **all** of `save`, including the main card (`t5ps2.ps2` or `tag1.ps2`) and any files ending in `.part`, `.bak` or `.damaged.` followed by a number. Never delete a lock file to force two running copies to share a card.

| Message or fragment | What to do |
|---|---|
| Cannot create the save folder. | Extract the whole game into a folder you can write to. Keep your backup. |
| Cannot open the memory card for saving. | Close the other window. Check whether anything prevents creating or deleting files in `save`. |
| Cannot recover the memory card. | The game couldn't set a damaged card aside. Check for read-only files or another program using the card. |
| Cannot restore the last save. | Free space and check permissions, then reopen the game so it can retry recovery. |
| `[save] damaged card preserved separately` | The original is set aside. Check your progress before making a new save. |
| `[save] completed an interrupted save` | The game recovered a valid temporary card. Check that your latest progress is there. |
| `[save] recovered the backup card` | The game used the previous card. The newest changes may be missing. |
| `[save] committed` | Card writes completed. The number counts writes, not save slots. |
| `the image is not a card` | The game rejected invalid card data. Preserve the existing files and report what happened before saving. |
| `[mc]` or `[save]` … `cannot write` | Check disk space and permission to create the temporary card. |
| `cannot keep the previous card as` | The backup failed. Make sure the backup file can be replaced and isn't open in another program. |
| `cannot replace` | The new card couldn't replace the current one. Preserve both before closing other tools and retrying. |

## Window and picture

Search for the words before `failed` on a `[video]` line. The text after it comes from Windows, SDL or the graphics driver and varies by PC.

| Message or fragment | What to do |
|---|---|
| `SDL video failed` | Restart Windows, check that your display is working and update the graphics driver. |
| `window creation failed` | Close other graphics-heavy programs and try windowed mode. |
| `native window failed` | Restart from the complete Windows package on the local desktop. |
| `window placement failed` | Restore the main monitor and remove custom window placement. |
| `show window failed` | Restore the display and restart windowed. |
| `window size failed` | Start with a visible, non-minimized window and default size. |
| `software GS, native resolution` | The software renderer uses the original resolution. Try **Auto** for hardware rendering. |
| `[shaders]` | The renderer couldn't prepare its graphics programs. Check the full extraction and graphics driver. Keep the specific error text. |
| `[irongs] SetGsCrt mode` | The display mode wasn't recognized. The previous picture settings were kept. Report the mode number if the picture looks wrong. |
| `the state's video memory belongs to another build` | Restart normally with the current version. Avoid using a test state from another build. |
| `IronGS options failed` | Restore the launcher's display defaults and remove custom renderer overrides. |
| `IronGS initialization failed` | Update your graphics driver, try another renderer and lower the internal resolution. Include the next detail and GPU model in a report. |
| `IronGS surface failed` | The renderer couldn't draw to the window. Try a different renderer with fullscreen off. |
| `fullscreen failed` | Play windowed. Retry with F11 or Alt+Enter after the display is stable. |
| `background borderless window failed` | A background test couldn't resize its window. Try a normal launch. |
| `capture failed: no composed image` | There was no picture to capture at that moment. Wait for a visible frame and retry. |
| `capture surface failed` | The screenshot buffer couldn't be created. Close other applications and try again at a lower resolution. |
| `save PNG failed` | The image couldn't be written. Check the output folder and disk space. |
| `[video] mode=` … `failed=` | A shutdown summary. If the number is above zero and the picture froze or flickered, try another renderer and report the number. |
| `[video] minimized` | Drawing pauses while minimized. Restore the window to see the game. |
| `[video] restored` | Drawing can resume. Display, client size, scale, borderless, windowed and capture lines describe normal changes. |
| `[fight-perf]` | A speed sample. If play is slow offline, lower the internal resolution and close background applications before trying online. |

## Sound

| Message after `[audio]` | What to do |
|---|---|
| `muted` | Check mute and volume in the launcher. |
| `disabled` | Audio couldn't start. Check Windows sound output, restart the game and note the detail in parentheses if it persists. |
| `playback device lost, retrying` | Reconnect the headset or select another default output in Windows. The game retries. |
| `playback unavailable, continuing silently` | The game can keep running. Check the default device, including any disconnected HDMI or Bluetooth output. |
| `default output ready` | Playback opened. If silent, check the Windows volume mixer and the launcher's volume. |
| `output format changed` | Windows changed the output format. If sound is distorted, restart with one output connected. |
| `stopped,` … `underruns,` … `overruns` | Shutdown statistics. For repeated gaps or crackles, reduce background load and check offline speed. |
| `cannot open WAV capture` | A test recording couldn't start. Check the destination folder. |
| `WAV capture full or write failed` | Check free disk space and use shorter recordings. |
| `cannot finalize WAV capture` | The recording may be incomplete. Check storage before retrying. |

## Controls and settings

| Message or fragment | What to do |
|---|---|
| `[pad]` … `disconnected` | Reconnect the controller. Check the next `connected` and `player` lines for its assignment. |
| `XInput is not on this PC` | Xbox controllers fall back to DirectInput. Check button assignments before playing. |
| `reading it failed, left to DirectInput` | Reconnect the controller and check its buttons. Close any program taking exclusive control. |
| `cannot open it (error` | The game tries DirectInput instead. Close competing controller tools and keep the Windows number if the pad remains missing. |
| `controls: loaded` | The game read the controls file. Look for warnings with line numbers immediately below. |
| `controls: removed, fixed layout again` | The controls file disappeared. Save your mappings again in the launcher. |
| `unknown device` | Choose the connected controller or keyboard again and save. |
| `unknown section` | The file has an unrecognized heading. Recreate the mappings with this release's launcher. |
| `not 'name = value'` | The line couldn't be read. Save the controls again. |
| `unknown button` | The target PS2 button was unrecognized. Reassign it. |
| `unknown pad button` | Press the controller button again during setup and save. |
| `unknown key` | Assign a recognized keyboard key and save. |
| `[settings]` … `is not understood` | The game ignored the value or used the fallback shown. Choose the setting again. For `PS2G_WINDOW_SIZE` or `PS2G_WINDOW_POS`, remove custom sizing or placement. |
| `[settings]` … `is not a number` | A number such as the volume couldn't be read. Set it again in the launcher. |

## Preparing a match

These details can follow `[net] cannot start` or appear in the match status. Let the launcher fill in the connection and match details. A fresh match means both players leave the old session and accept a new one.

| Message or fragment | What to do |
|---|---|
| `Could not start the match.` | Check the preceding network or match detail, then start a new session from the launcher. |
| `This build has no direct fight or network module.` | Use the complete online package for the intended game. Report this if the beta package gives this message. |
| `PS2G_FIGHT requires a match driver in this build` | The runtime lacks support for jumping into a fight. Verify the package and report its version. |
| `invalid fight line for` | Reselect fighters and rules. Tekken 5 needs one fighter per side and Tag needs two. Start a fresh match. |
| `The game did not reach the fight.` | Automatic loading stalled. Check offline play, then retry and note the fighters, costumes, stage and whether it was a rematch. |
| `control folder` | The launcher and game need a writable location to exchange commands. Check permissions in the extracted game folder. |
| `cannot claim cmd.json` | Another process may have the command file open. Close duplicate windows and restart the launcher. |
| `cannot read cmd.json` | The game can't open the launcher's command. Check folder permissions and reopen the game from the launcher. |
| `invalid cmd.json` | The game couldn't read a valid command. Start a fresh match with the matching launcher. |
| `bad host port` | The host port is missing, zero or invalid. Restore the default and start again. |
| `bad local port` | Clear any custom local port and reconnect. |
| `expected host:<port>, join:<ip>:<port> or offline` | The game didn't receive a valid connection role. Start from the launcher and make a new match. |
| `bad live frame` | The start frame is invalid. Remove custom test settings and relaunch. |
| `bad round end` | The round boundary is invalid. Use the standard launch settings. |
| `bad seed` | The shared starting value is invalid. Both players should start a fresh session. |
| `bad timeout` | Remove any manual session timeout. The launcher expects whole seconds from 1 to 3600. |
| `bad handshake timeout` | Restore the default connection timeout. A custom value must be from 1 to 3600 whole seconds. |
| `bad input delay` | Use automatic delay or a whole number from 0 to 4 for a manual setting. |
| `session folder` | Free disk space and make sure the game can create folders inside its installation. |
| `cannot copy the card image` | A custom session card couldn't be copied. Start with the default session settings. Keep your offline card private. |
| `session card` | The temporary match card could not be prepared. Check folder access and free space. |
| `bad build id` | The supplied ID is invalid. Rebuild and reopen the launcher. Don't edit the ID. |
| `cannot fingerprint game and program` | The game couldn't identify the local files. Check that the ISO is accessible and rebuild from the full package. |
| `no role` | Neither side of the connection was selected. Start a new match from the launcher. |
| `WSAStartup failed` | Windows networking didn't start. Restart Windows and check your connection. |
| `cannot parse the peer address` | The opponent's connection information is invalid. Rejoin through the launcher. |
| `join needs the host's address` | The joiner has no destination. Request a fresh connection through the launcher. |
| `socket() failed` | Windows couldn't open a UDP connection. Close unused network applications, reconnect and note the error number if it repeats. |
| `cannot set nonblocking UDP` | Restart Windows and retry on a network that allows UDP. |
| `cannot set up nonblocking UDP` | The network socket couldn't be configured. Use the supported Windows build. |
| `bind` … `failed` | The local network adapter or port is unavailable. Close duplicate sessions and reconnect to the intended network. |
| `UDP receive failed` | Windows stopped receiving game traffic. Reconnect to the network and make a fresh match. |
| `recvfrom failed` | The game couldn't receive a packet. Note the error number and check the network adapter and firewall rules. |

## Connecting and playing

Look for a reason in `cannot connect`, `session over` or `result`. “Peer” means the other player's game. A successful lobby login alone doesn't test the game connection. For repeated timeouts, both players should check that their firewall allows UDP for the game on the current network. Leave the firewall on.

| Reason or message | What it means and what to do |
|---|---|
| `independent boot` | Each PC is loading the game. Wait for both to reach the fight. |
| `netplay host` / `netplay join` | The local connection opened. These lines can contain private network details. Wait for the peer. |
| `waiting for the opponent's game to answer` | Check the other player has started and has no startup error or firewall prompt. |
| `says hello` | A connection request arrived. Wait for `connected`. |
| `connected` | The games found each other. Wait for the first playable frame. |
| `live at frame` | The fight has started. The log shows the input delay in frames and the round-trip time in milliseconds. |
| `version_mismatch` / `speaks netplay protocol` | The network versions differ. Use the same release on both PCs. |
| `game_mismatch` / `runs another game` | Check both launchers show the same title. The two games have separate matches. |
| `build_mismatch` / `runs a different build` | Compare build IDs. If they differ, use the same release and rebuild from each player's own disc. If they agree, check the earlier connection reason. |
| `settings_mismatch` / `session settings differ` / `the two match settings differ` | Both PCs must join the same match with matching rules. Reset overrides and make a fresh match. |
| `rejected` / `is playing another session` | The other game is busy or has an old session. Both players should finish leaving it and reconnect. |
| `wrong authentication tag dropped` | The game ignored a packet it couldn't verify. If repeated, leave and make a new match. Never share a session key. |
| `the opponent's game was restarted before the match began` | The game tries to reconnect automatically. Wait before retrying. |
| `the peer's address changed` | The game is following a network change. If play continues, no action is needed. |
| `no_peer` / `no answer from the opponent's game` | The connection never opened. Check both games, firewall prompts and the network. Retry together using a relay if offered. |
| `no input delay from host` | The host didn't send a delay setting in time. Try automatic delay and reconnect together. |
| `peer ended before agreeing on input delay` | The other session ended during setup. Check for startup errors on the host. |
| `peer ended before agreement` | The other session ended before both games confirmed a checkpoint. Check the last phase on both sides. |
| `the opponent's game ended the session before this frame` | The other game stopped while yours was waiting for input. Check where each side stopped before playing again. |
| `no input for frame` | A controller update didn't arrive in time. Note the frame and check both connections. |
| `timeout` / `the opponent did not reach the same match boundary` | One game didn't reach the same point in time. Check whether either game froze or loaded slowly. Try a fresh match. |
| `peer_timeout` / `nothing from the opponent's game` | A working connection went silent. Check for a crash, Wi-Fi dropout or blocked UDP on either side. |
| `peer_restarted` / `the opponent's game restarted in the middle of the match` | The other game restarted. It cannot resume the current fight. Start a new one. |
| `the opponent's game no longer knows this session` | A previous connection is no longer valid. Both players should rejoin from the lobby. |
| `peer_quit` / `the opponent left` | The other player closed the game. Return to the lobby. |
| `peer_error` | The other game stopped with an error. Ask the other player to check the first error in their own log. |
| `peer_ended` / `the opponent's game reached the session's end` | The remote session ended. If you were still fighting, compare where each game stopped. |
| `peer_gone` | The opponent became unavailable. Check the preceding peer reason before trying again. |
| `quit` | Your window or session was closed. Rejoin through the launcher. |
| `desync` / `DESYNC at frame` / `DESYNC: the two machines differ at frame` | The two games no longer agree. Stop the set. Record the first differing frame, both CPU models, game version, fighters and stage. Rebuild if the IDs differ. Report a repeat even if the IDs match. |
| `local frame` … `peer frame` | The games reached a checkpoint on different frames. Record both numbers and whether it was a rematch. |
| `state hash of frame` … `differs` | The same frame gave different results on the two PCs. Note the frame and follow the desync steps above. |
| `parts of that frame no longer kept` | Some diagnostic details have expired. The first differing frame and both build IDs are still useful. |
| `peer_desync` | The other game detected the difference first. Both players should record the mismatch details. |
| `no live frame` | The match ended before either player could take control locally. Verify offline startup and retry. |
| `match driver did not reach a live frame` | Fight setup timed out before the players could act. Test offline, retry and report the fighters and stage if it repeats. |
| `match driver stopped before MatchOver` | The game didn't confirm the end of the match. Record the last visible screen and actions. Start a fresh session. |
| `missing confirmed input` | An expected controller input was missing. End the session and report this if it happens again. |
| `[net] cannot write` | The temporary result file couldn't be saved. Check free space and write access. |
| `[net] cannot rename` | The game couldn't finish replacing the result file. Close file viewers and duplicate sessions. |
| `cannot publish result` | The launcher may have no final score. Check the preceding file error and report the unconfirmed result. |
| `error` | Find the first specific detail in the log. If it is a game halt, see below. |
| `end` / `finished` | The session reached its end. Check the result in the launcher before accepting a rematch. |

## Game stops and test messages

If the same action always stops play, keep the short error line and report the steps. There's no need to send disc contents, game code or a memory dump.

| Message or fragment | What to do |
|---|---|
| `[player] stopped after` | Read the words in parentheses. `window closed`, `match ended` and a test's `frame limit reached` are expected stops. |
| `[ee] no translated code at` / `missing code at` | The beta reached code it couldn't run. Rebuild once and report the affected mode and last action if it repeats. |
| `the code in memory is not the translated code` | Check the ISO and rebuild from a fresh extraction. Report a repeat. |
| `bad entry into unit` / `bad entry` | The game entered code at an unexpected point. Report the steps and mode. |
| `[ee] stopped at` | Note the reason after the location and the last in-game action. Retry from a fresh launch. |
| `deadlock: every thread waits and no event is pending` | The console stopped advancing. Restart the game and report the last screen. |
| `PATH1 raised a GS event on the VU thread` | The graphics engine hit an unsupported event. Report the stage, action and renderer. |
| `PATH1 set up a GS transfer on the VU thread` | A graphics transfer stopped the game. Report the stage, action and renderer. |
| `Exit` | The disc program requested an exit. Reopen from the launcher. Report it if unexpected. |
| `program asked to run` … `which could not be started` | Check the ISO is still accessible. A secondary mode may be unsupported. Report which mode you selected. |
| `ExecPS2 of a program the game loaded itself` | This mode tried to start an unsupported program. Restart and avoid that mode for now. |
| `Quick load failed.` | Restart from the launcher before continuing. |
| `[test] window step` | A window test is running. Launch without test options for regular play. |
| `[test] invalid press at line` | A scripted controller entry is invalid. Launch normally without the test file. |
| `[test] could not read --press-file` | The test input is missing or unreadable. Start without test options. |
| `[test] --audit needs a writable output folder` | A diagnostic run lacks a valid output or local image. Use regular play. |
| `[pad] test pads from a file` | Real controllers and keys are ignored during this test. Remove the test input and relaunch. |
| `[pad-fake] cannot read` | The test pad file couldn't be read. Start without it to restore input. |
| `[pad-fake]` … `not understood` | A test line was rejected and input disabled. Return to normal play. |
| `[pad-fake] done` | Scripted input is complete. Restart normally to use real controllers. |

### If the build reports a rollback error

These messages concern online matches with rollback, the default. If one returns, choose **Settings → Online netcode → Input delay** and report it. Both players then use input delay.

| Message | What to do |
|---|---|
| `invalid fight setup` | Restore the default rules and prepare a fresh match. |
| `session lost or desynchronized` | Check the first network reason above. Record any mismatch before leaving. |
| `snapshot failed` | The game couldn't keep a copy of the match state. Close other programs and restart. Report a repeat. |
| `first fight frame differs or timed out` | Compare builds and confirm both players reached the fight. Report mismatches. |
| `missing remote input` | Check the other player is still connected. Retry on a stable connection. |
| `remote history expired` | The game can no longer recover the opponent's past inputs. Start a new match and report the delay and ping. |
| `rollback history expired` | The needed game state is too old to restore. Start a new match and note any stalls. |
| `final state differs or timed out` | The games couldn't agree on the end. Record both results and any mismatch. |
| `local history expired` | The game lost the local inputs it needed to replay. Restart and report a repeat. |
