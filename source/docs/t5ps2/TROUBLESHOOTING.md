# Tekken 5 Rollback · Troubleshooting

Start with the symptom below. For a specific message, open the matching list and use Ctrl+F
on its first few words or error code. File names and numbers can change.

[Launcher and setup](../shared/LAUNCHER_ERRORS.md) · [Build tools](../shared/BUILD_ERRORS.md) ·
[Game and network session](../shared/GAME_ERRORS.md) · [Lobby and accounts](../shared/LOBBY_ERRORS.md)

## Nothing opens, or a file is missing

Close any other copy. Extract the entire Windows x64 zip again into a new writable folder.
Run **Start Tekken 5 Rollback.cmd** from there. Check Windows Security protection history if a file disappeared.
Keep protection enabled. Verify the package before trusting a blocked file.

## Disc rejected, or the game can't find the ISO

Choose your own original **Tekken 5 USA (SLUS-21059 v1.00)** disc image again under **Build → Browse…**.
The matching ISO has 4,483,547,136 bytes. Other regions, revisions and modified images fail the check.
The quick disc check can pass even when the full build detects damaged or changed data.
[Compare the SHA-256](FAQ.md) and make a fresh image of the same original disc if necessary.
Keep the image accessible after the build.

A BIN/CUE copy works, too: choose the `.cue` or `.bin` file and the launcher makes the ISO itself.

## Build stopped, cancelled or out of space

Free at least 1 GiB on the installation drive and allow extra room. Close the running game and
let any other build finish. Press **BUILD GAME** again in the same folder. If it still fails,
use **Open build log** and look for the first error above `BUILD FAILED` in `logs/build_game.log`.

## Black window, slow play or no picture

A match can take up to a minute to load. The window says that it is loading: do not close it, or the match
counts as left. Only a window that is still black after a minute is a fault.

If that happens, close the game. In **Settings**, turn fullscreen off and set **Renderer** to **Auto**.
If that fails, try Direct3D 11 if offered. Lower the resolution to native and test offline.
If the game still stops, check `logs/launcher/last_run.log` before launching again.

## My controller does nothing

Connect it before launch. Open **Play offline → Set up controllers…**. Test and save
player 1's inputs. Both players use their own player 1 settings online.
Try the keyboard to isolate a controller problem. [Check defaults](CONTROLS.md).

## We can't meet or start a match

- **Different build** — Compare **Settings → Folders**. Use the same release of Tekken 5 Rollback
  and rebuild on both PCs. Never copy the other player's `game.dll`.
- **Empty list or failed login** — Choose the same trusted server and different names.
  Confirm the lobby is running. If guests are disabled, use an account. Avoid repeated password guesses.
- **We can chat but the game times out** — Close the offline game. Allow the launcher and game
  on your trusted network. Check [ports and relay options](ONLINE.md). Never disable the firewall.
- **Desync or different scores** — Stop the set. Compare version and build ID and note the round,
  fighters, stage and what both players saw. A mismatch can be a beta bug even with identical builds.

## Messages in the game window

- The game could not open a window. Try another renderer or turn off fullscreen in the launcher.
- The game could not start. Check the disc image in the launcher and rebuild the game.
- The match could not start. Check the match settings and try again.
- The game stopped responding. Restart it from the launcher.
- Could not save your progress. Check free disk space and make sure you can write to the save folder.
- The game is already running. Close its window before starting it again.
- The launch settings are invalid. Check them in the launcher and try again.
- StarBlade from Arcade History does not work in this version yet. Your saves are safe. Start the game again from the launcher.
- Your memory card file was damaged. The game uses the last backup; the damaged file is still in the “save” folder.
- Your memory card file was damaged and there was no backup. The game starts with an empty card; the damaged file is still in the “save” folder.

## Report a problem safely

Under **Play offline**, try **Check my problem...** first. In **Report a problem...**, save and
inspect the report before sending anything. Include the beta version, build ID, exact message,
steps, and whether it happened offline or online. Remove names, private paths, network details,
passwords, tokens and recovery codes. Never attach the ISO, `game/`, saves or login files.

[Start again](QUICKSTART.md) · [Known issues](KNOWN_ISSUES.md) · [Privacy](PRIVACY.md)

Linux and Steam Deck: see [LINUX.md](LINUX.md).
