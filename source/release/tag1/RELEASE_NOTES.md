# Tekken Tag Rollback 0.1.0-beta.4

**New in this version:** Microsoft Defender took small programs of the package for a trojan, only by guess (`Wacatac…!ml`). They were harmless, but had no name and no version for Windows. Now every program of ours says what it is and what it does, and each one was checked on its own before this release. **Online matches run smoother:** after a correction the game no longer draws a whole extra picture, so fewer pictures come late. **Auto** under **Internal resolution** now takes the largest size your graphics card can draw 60 times a second, and AMD cards draw with Direct3D 11, which is faster there.

**Both players need 0.1.0-beta.4.** It can't meet older versions online. After the update, build the game once again: **Build → BUILD GAME**. Your saves and settings stay.

**If you chose 16:9 in 0.1.0-beta.1:** back then the picture was only stretched. You now get the wider view. The stretched picture is still there as **16:9 (stretched)** under **Settings**. 4:3 stays the default.

**If you have 0.1.0-beta.1:** its update button can't install this version. It says that the update is “damaged or not genuine”, only because the old launcher expects a start program that is gone. Your copy stays as it is. Download the ZIP once and extract it to a new folder. To keep your saves and settings, copy the folder `save` and the file `launcher\settings.json` from the old folder into it. Then build the game again. The update button of 0.1.0-beta.2 works.

This public beta is an open-source Windows x64 project by TheWishin. The launcher builds the PS2 game on your PC from your own disc. We'd like two players on separate PCs to try a casual online match and compare what they see.

**Each player needs a copy of their own original Tekken Tag Tournament disc (USA, SLUS-20001 v2.00):** an ISO (2,048 bytes per sector, 634,030,080 bytes in all) or a BIN/CUE. With a BIN/CUE, choose the `.cue` or `.bin` file; the launcher makes the ISO itself. The ZIP contains no game data or translated game code. Keep the ISO in place after building.

## What is in this beta

- **Online matches through a lobby.** Pick an opponent, and both games start right in the fight. Loading can take up to a minute, and the window says so. The score goes back to the lobby. For a rematch you both click **Rematch** in the launcher; the game window opens again by itself.
- **Rollback online.** The game shows your button at once and corrects the picture when the opponent did something else. Tekken Tag needs a stronger PC for this than Tekken 5. You can switch to **Input delay** under **Settings → Online netcode**. When one of the two players chose input delay, both play with input delay. The match page shows what the game really uses.
- **Sharper picture.** **Internal resolution** draws the 3D picture at 1080p, 1440p or 4K. **Auto** matches your screen and stays at 1080p on integrated graphics. **Native** looks like the console. **Anti-aliasing** smooths edges and can be switched off.
- **All fighters, also as your partner, from the start** when you play offline. Your save stays as it is, and the switch is in the settings.
- **4:3 as on the console**, or 16:9 with more of the stage at both sides (**F9** in the game).
- **A launcher in seven languages**: English, German, French, Spanish, Brazilian Portuguese, Japanese and Korean.

## Get ready on both PCs

You need a graphics card with Vulkan or Direct3D 12. Tekken Tag also works with Direct3D 11, but it can be slower there.

1. Use the Windows player ZIP for this release on both PCs. Extract the whole ZIP into a new folder you can write to. No other launcher or tools needed: Python and the compiler are included.
2. Double-click `Start Tekken Tag Rollback.cmd` in that folder. On **Build**, click **Browse…**, choose your ISO or CUE and press **BUILD GAME**. Wait for “Build finished. You can play now.”
3. Open **Play offline** and click **PLAY OFFLINE**. Check movement, attacks and sound. Close the game window and leave the launcher open.

## Linux and the Steam Deck (new)

Take the file that ends in `Linux-x64.tar.gz`, extract it to a folder in your home folder and start `play-on-linux.sh` (right-click, "Run as a program", or `bash play-on-linux.sh` in a terminal). It finds Proton by itself, which Steam installs for free, and opens the same launcher as on Windows. You can meet Windows players online: it is the same game.

We tested it on Ubuntu 24.04 with GE-Proton and proton-cachyos in a virtual machine: the launcher, building the game, fights and an online match against a Windows PC. **Real graphics cards, sound, controllers and the Steam Deck are not tested yet.** Please tell us how it goes, also when it works. More in [Linux and Steam Deck](docs/tag1/LINUX.md) inside the download.

## Try one match together

1. Open **Play online** and choose the same lobby. Use different nicknames in **Name**. If the lobby allows guests, select **Guest** and click **Play as guest**. Otherwise use **Log in** or **Create account**.
2. Click the button beside **Team**. Pick your first fighter, then a different partner. Your opponent does the same.
3. One player selects the other under **Players online** and clicks **Challenge**. The other clicks **Accept**. Accept any further ready prompt. Keep both launchers open while the game starts.
4. Check both teams and their starting order. Each player should tag out, land a hit with the partner and finish the match. Compare the round scores and winner on both PCs. If you both see **Rematch**, try it once and check the result again.

## What to report

Online play is experimental. Rollback has been tested with two games on one PC, not yet on two PCs at home. Identical results across all x64 processors are still unproven. On a poor connection or a slow PC you can see small jumps, slow motion or short pauses. If that happens, try **Input delay** and tell us which setting ran better. Lobby availability can vary. If no lobby is available, you can still test offline.

If the two games disagree, stop and note the first difference on each screen. Tell us the version, both CPU and graphics models, fighters, stage, round, last move and exact error text. **Report a problem…** in the launcher saves the netcode, the delay and the number of corrections of your last online match. For a stall, say whether one or both PCs froze and whether sound continued. Remove personal details and network addresses before sharing anything. Keep passwords, recovery codes, your ISO and all locally built game files private.

This is an unofficial project. Bandai Namco and Sony do not sponsor or endorse it.
