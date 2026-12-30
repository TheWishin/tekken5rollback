# Tekken Tag Rollback · Changelog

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
