# Tekken 5 Rollback 0.1.0-beta.4

**New in this version:** **Tekken, Tekken 2 and Tekken 3** of the Arcade History can now be played **online with rollback**. For a challenge or a room, both choose the same game in the list of stages. In the game, START joins; to leave, both hold START and press SELECT. **Jinpachi Mishima** can be played in Practice, VS Battle and casual matches, and ten fighters have their extra costumes online. The thin lines in the old games' pictures at higher resolutions are gone, and the old games need much less processor time. **Weak and old graphics cards:** **Auto** tries out your card before the game starts and picks a size it can draw 60 times a second; on AMD cards it uses Direct3D 11, which is much faster there. All changes: `docs\CHANGELOG.md` in the download.

**Both players need 0.1.0-beta.4.** It can't meet older versions online. After the update, build the game once again: **Build → BUILD GAME**. Your saves and settings stay.

**If you have 0.1.0-beta.1:** its update button can't install this version. It says that the update is “damaged or not genuine”, only because the old launcher expects a start program that is gone. Download the ZIP once and extract it to a new folder. To keep your saves and settings, copy the folder `save` and the file `launcher\settings.json` from the old folder into the new one before you start it.

This public beta is an open-source Windows x64 project by TheWishin. The launcher builds the PS2 game on your PC from your own disc. We'd like two players on separate PCs to try a casual online match and compare what they see.

**Each player needs a copy of their own original Tekken 5 disc (USA, SLUS-21059 v1.00):** an ISO, or a BIN/CUE from which the launcher makes the ISO itself. This beta is for the original PS2 game. Dark Resurrection is a separate title. The ZIP contains no game data or translated game code. Keep the ISO in place after building.

## What is in this beta

- **Online matches through a lobby.** Pick an opponent, and both games start right in the fight. Loading can take up to a minute, and the window says so. The score goes back to the lobby. For a rematch you both click **Rematch** in the launcher; the game window opens again by itself.
- **Rollback online.** The game shows your button at once and corrects the picture when the opponent did something else. You can switch to **Input delay** under **Settings → Online netcode**. When one of the two players chose input delay, both play with input delay. The match page shows what the game really uses.
- **Sharper picture.** **Internal resolution** draws the 3D picture at 1080p, 1440p or 4K. **Auto** matches your screen, or takes the largest size your graphics card can draw 60 times a second. **Native** looks like the console. **Anti-aliasing** smooths edges and can be switched off.
- **All fighters from the start** when you play offline. Your save stays as it is, and the switch is in the settings.
- **4:3 as on the console**, or 16:9 with more of the stage at both sides (**F9** in the game).
- **A launcher in seven languages**: English, German, French, Spanish, Brazilian Portuguese, Japanese and Korean.

## Get ready on both PCs

1. Use the Windows player ZIP for this release on both PCs. Extract the whole ZIP into a new folder you can write to. No other launcher or tools needed: Python and the compiler are included.
2. Run `Start Tekken 5 Rollback.cmd` from that folder. On **Build**, click **Browse…**, choose your ISO or CUE and press **BUILD GAME**. Wait for “Build finished. You can play now.”
3. Open **Play offline** and click **PLAY OFFLINE**. Check movement, attacks and sound. Close the game window and leave the launcher open.

## Linux and the Steam Deck (new)

Take the file that ends in `Linux-x64.tar.gz`, extract it to a folder in your home folder and start `play-on-linux.sh` (right-click, "Run as a program", or `bash play-on-linux.sh` in a terminal). It finds Proton by itself, which Steam installs for free, and opens the same launcher as on Windows. You can meet Windows players online: it is the same game.

We tested it on Ubuntu 24.04 with GE-Proton and proton-cachyos in a virtual machine: the launcher, building the game, fights and an online match against a Windows PC. **Real graphics cards, sound, controllers and the Steam Deck are not tested yet.** Please tell us how it goes, also when it works. More in [Linux and Steam Deck](docs/t5ps2/LINUX.md) inside the download.

## Try one match together

1. Open **Play online** and choose the same lobby. Use different nicknames in **Name**. If the lobby allows guests, select **Guest** and click **Play as guest**. Otherwise use **Log in** or **Create account**.
2. Click the button beside **Character** and pick one fighter each.
3. One player selects the other under **Players online** and clicks **Challenge**. The other clicks **Accept**. Accept any further ready prompt. Keep both launchers open while the game starts.
4. Have one player block while the other attacks. Swap roles, then finish the match. Compare the round scores and winner on both PCs. If you both see **Rematch**, try it once and check the result again.

## What to report

Online play is experimental. Rollback has been tested with two games on one PC, not yet on two PCs at home. Identical results across all x64 processors are still unproven. On a poor connection or a slow PC you can see small jumps, slow motion or short pauses. If that happens, try **Input delay** and tell us which setting ran better. Lobby availability can vary. If no lobby is available, you can still test offline.

If the two games disagree, stop and note the first difference on each screen. Tell us the version, both CPU and graphics models, fighters, stage, round, last move and exact error text. **Report a problem…** in the launcher saves the netcode, the delay and the number of corrections of your last online match. For a stall, say whether one or both PCs froze and whether sound continued. Remove personal details and network addresses before sharing anything. Keep passwords, recovery codes, your ISO and all locally built game files private.

This is an unofficial project. Bandai Namco and Sony do not sponsor or endorse it.
