# Tekken 5 Rollback · Changelog

## 0.1.0-beta.5

Microsoft Defender no longer takes the build tools for a trojan, and online matches run smoother.

- **False virus alarm:** Microsoft Defender took small programs of the package for a trojan, only by guess (`Wacatac…!ml`): `eerecomp.exe` and `vurecomp.exe`, which translate the game on your PC. They were harmless, but had no name and no version for Windows. Now every program of ours says what it is and what it does, and we check each one on its own before a release.
- **Smoother online matches:** after a correction the game no longer draws a whole extra picture. In our test match at 100 ms ping, about a fifth fewer pictures came late.
- **Both players need 0.1.0-beta.5** for an online match. After the update, build the game once again: **Build → BUILD GAME**. Saves and settings stay.

## 0.1.0-beta.4

Tekken, Tekken 2 and Tekken 3 can be played online, Jinpachi joins, and slow PCs have less to do.

- **Tekken, Tekken 2 and Tekken 3 online:** the old games of the Arcade History now run between two PCs, with rollback. For a challenge or a room, both choose the same game in the list of stages, for example **Tekken 3 (Arcade History)**. In the game, START joins, and each of you picks a fighter there. To leave, both hold START and press SELECT. It counts neither as a win nor as a loss. If only one of you chose it, you get a normal match. Through a relay server, such a session ends after 20 minutes.
- **Jinpachi Mishima** can be played. In Practice and VS Battle he is on Heihachi's picture: Circle picks the old man, Triangle the demon. Online he is in the launcher's list for casual matches. Ranked matches don't allow him.
- **Eddy Gordo** is on Christie's picture: Triangle or Circle.
- **More costumes online:** Jin, Law, Anna, Xiaoyu, Yoshimitsu, Lee, Asuka, Raven, Bruce and Ganryu now have their extra costumes in the launcher's list, too.
- **Arcade History:** the thin lines through the pictures and texts of Tekken, Tekken 2 and Tekken 3 at higher resolutions are gone.
- **Less work for slow PCs:** while the old games wait for the next picture, they no longer keep the processor busy. Tekken and Tekken 2 need about a third of the time they needed before, Tekken 3 about 60 percent.
- **Weak and old graphics cards:** with **Internal resolution → Auto** the game now tries out your card for about half a second before it starts, and takes the largest picture the card can draw 60 times a second. On AMD cards **Renderer → Auto** uses Direct3D 11, which is much faster there. In our test a fight on the small graphics unit inside a Ryzen processor went from 14 to 60 frames per second, with a smaller picture. A fight also sends about a fifth of the drawing jobs it sent before.
- **Linux:** `play-on-linux.sh` can still be started after the launcher has updated itself.
- **Both players need 0.1.0-beta.4** for an online match. After the update, build the game once again: **Build → BUILD GAME**. Saves and settings stay.

## 0.1.0-beta.3

Fights show more, slow PCs get more help, and several faults are gone.

- A BIN/CUE copy works, too: choose the `.cue` or `.bin` file and the launcher makes the ISO itself.
- **Linux and Steam Deck (new):** the package now starts on Linux, too: run `play-on-linux.sh`. You can meet Windows players online. We have tested it on one Ubuntu system without a real graphics card, so please tell us how it runs for you: [Linux and Steam Deck](LINUX.md).
- **Both players need 0.1.0-beta.3** for an online match. After the update, build the game once again: **Build → BUILD GAME**. Saves and settings stay.
- **16:9 (wider view)** now shows more of the stage at both sides of a fight. In 0.1.0-beta.1, 16:9 only stretched the picture; that one is still there as **16:9 (stretched)**. **F9** switches between 4:3 and 16:9 in the game. 4:3 stays the default.
- For slow PCs, **Settings → Internal resolution** has two new choices, **Low** and **Lowest**. The FAQ names a minimum and a recommended PC.
- **Arcade History:** Tekken 3 runs at full speed. Before, it managed only a few pictures per second.
- You now start the launcher with **Start Tekken 5 Rollback.cmd**, a short text file that anybody can read. The start program `Tekken 5 Rollback.exe` is gone. Microsoft's virus scanner wrongly reported it as a threat and could block it.
- **AMD graphics cards:** the fault in the first fight is now repaired in the game itself.
- The game now says so when it is already open, and when a damaged memory card file was put aside.
- **If you have 0.1.0-beta.1:** its update button can't install this version and calls it “damaged or not genuine”, only because it expects the removed start program. Download the zip once and extract it to a new folder. To keep your saves and settings, copy the folder `save` and the file `launcher\settings.json` from the old folder into it. Then build the game again. Updates in OpenRecomp-FGC and RecompLauncher work as usual.
- **Launcher:** on some PCs it closed by itself when a controller was connected and you opened the online page. An old part of Windows crashed there; the launcher no longer uses it.

## 0.1.0-beta.2

A small update. The game itself has not changed.

- **AMD graphics cards:** the game could close in the first fight because of a fault in AMD's driver for Windows. The launcher now avoids it.
- Players with 0.1.0-beta.1 and 0.1.0-beta.2 can still meet in online matches.

## 0.1.0-beta.1

First public beta for Windows x64.

- Build the game locally from your own original Tekken 5 USA disc in ISO format (`SLUS-21059`, v1.00). Keep the ISO available for play.
- Play offline with keyboard or controller, adjust graphics and sound, and keep a local memory card.
- Test one-on-one fights through the lobby. Both PCs compare builds and check that the fight stays in sync. Matches use rollback: the game shows your button at once and corrects the picture when the opponent did something else. Input delay can be chosen in the settings.
- Create a local problem report from the launcher if a build or match fails.

See the [quick start](QUICKSTART.md) and [known issues](KNOWN_ISSUES.md) before testing.
