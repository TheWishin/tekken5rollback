# Tekken Tag Rollback · Changelog

## 0.1.0-beta.4

Microsoft Defender no longer takes the build tools for a trojan, and online matches run smoother.

- **False virus alarm:** Microsoft Defender took small programs of the package for a trojan, only by guess (`Wacatac…!ml`): `eerecomp.exe` and `vurecomp.exe`, which translate the game on your PC. They were harmless, but had no name and no version for Windows. Now every program of ours says what it is and what it does, and we check each one on its own before a release.
- **Smoother online matches:** after a correction the game no longer draws a whole extra picture. In our test match at 100 ms ping, late pictures fell from about 4 percent to about 1 percent.
- **Right picture settings by themselves:** **Auto** under **Internal resolution** now takes the largest size your graphics card can draw 60 times a second. On AMD cards the game draws with Direct3D 11, which is faster there.
- **Linux:** `play-on-linux.sh` can still be started after the launcher has updated itself.
- **Both players need 0.1.0-beta.4** for an online match. After the update, build the game once again: **Build → BUILD GAME**. Saves and settings stay.

## 0.1.0-beta.3

Fights show more, slow PCs get more help, and several faults are gone.

- A BIN/CUE copy works, too: choose the `.cue` or `.bin` file and the launcher makes the ISO itself.
- **Linux and Steam Deck (new):** the package now starts on Linux, too: run `play-on-linux.sh`. You can meet Windows players online. We have tested it on one Ubuntu system without a real graphics card, so please tell us how it runs for you: [Linux and Steam Deck](LINUX.md).
- **Both players need 0.1.0-beta.3** for an online match. After the update, build the game once again: **Build → BUILD GAME**. Saves and settings stay.
- **16:9 (wider view)** now shows more of the stage at both sides of a fight. In 0.1.0-beta.1, 16:9 only stretched the picture; that one is still there as **16:9 (stretched)**. **F9** switches between 4:3 and 16:9 in the game. 4:3 stays the default.
- For slow PCs, **Settings → Internal resolution** has two new choices, **Low** and **Lowest**. The FAQ names a minimum and a recommended PC.
- Fights need less work from the graphics card. With Direct3D 11 the game is much faster now, but Vulkan or Direct3D 12 remain the better choice.
- **Practice:** the open command list no longer slows the game down.
- **AMD graphics cards:** the fault in the first fight is now repaired in the game itself.
- The game now says so when it is already open, and when a damaged memory card file was put aside.
- **Launcher:** on some PCs it closed by itself when a controller was connected and you opened the online page. An old part of Windows crashed there; the launcher no longer uses it.

## 0.1.0-beta.2

A small update. The game itself has not changed.

- You now start the launcher with **Start Tekken Tag Rollback.cmd**, a short text file that anybody can read. The start program `Tekken Tag Rollback.exe` is gone. Microsoft's virus scanner wrongly reported it as a threat and could block it.
- **AMD graphics cards:** the game could close in the first fight because of a fault in AMD's driver for Windows. The launcher now avoids it.
- Players with 0.1.0-beta.1 and 0.1.0-beta.2 can still meet in online matches.
- **If you have 0.1.0-beta.1:** its update button can't install this version and calls it “damaged or not genuine”, only because it expects the removed start program. Download the zip once and extract it to a new folder. To keep your saves and settings, copy the folder `save` and the file `launcher\settings.json` from the old folder into it. Then build the game again. Updates in OpenRecomp-FGC and RecompLauncher work as usual.

## 0.1.0-beta.1

First public beta for Windows x64.

- Build the game locally from your own original Tekken Tag Tournament USA disc in ISO format (`SLUS-20001`, v2.00). Keep the ISO available for play.
- Play offline with keyboard or controller, adjust graphics and sound, and keep a local memory card.
- Test tag-team fights through the lobby. Each player controls a team of two. Both PCs compare builds and check that the fight stays in sync. Matches use rollback: the game shows your button at once and corrects the picture when the opponent did something else. Input delay can be chosen in the settings.
- Create a local problem report from the launcher if a build or match fails.

See the [quick start](QUICKSTART.md) and [known issues](KNOWN_ISSUES.md) before testing.
