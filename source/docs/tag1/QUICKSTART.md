# Tekken Tag Rollback · First match

**0.1.0-beta.4 · Windows x64** · [Help if you get stuck](TROUBLESHOOTING.md)

Both players follow these steps on their own PCs. Allow time for the first build.
You need your own original **Tekken Tag Tournament USA (SLUS-20001 v2.00)** disc as an uncompressed `.iso` file.
Use a data image with 2,048 bytes per sector. Renaming a raw track will not convert it.

A BIN/CUE copy works, too: choose the `.cue` or `.bin` file and the launcher makes the ISO itself.

## 1. Open the launcher

1. In File Explorer, right-click `TekkenTag-Rollback-v0.1.0-beta.4-Windows-x64.zip` and choose **Extract All**.
   Choose a new, empty folder where you can save files. Keep the whole folder together.
2. Open the extracted folder and double-click **Start Tekken Tag Rollback.cmd**. Windows may ask first, because the file comes from the internet: choose **Run**, or **More info → Run anyway**.
   The zip includes Python and the compiler. You don't need a separate development kit.
3. To change the launcher language, choose **Settings → Language**, then close and reopen the launcher.

## 2. Build once

1. Open **Build**. Click **Browse…**, choose your ISO and check the disc shown.
2. Leave at least 1 GiB free on the drive with the extracted folder, plus room for saves and logs.
   Press **BUILD GAME**. The PC checks the whole image and translates the game locally.
3. When the build succeeds, the launcher switches to **Play offline**.
   The **Build** page will say **Build finished. You can play now.**
   If interrupted, press **BUILD GAME** again.
   Keep the ISO in the same place. The game reads it during play.

## 3. Try your controls

In **Play offline**, open **Set up controllers…**. Set up player 1, even if you expect to fight on the right.
Save the settings. Press **PLAY OFFLINE** and try moving. On the default keyboard, press Enter for Start
and use W, A, S and D to move. [See all controls](CONTROLS.md).
Close the game window and leave the launcher open.

## 4. Meet in the lobby

1. Use the same version on both PCs. The lobby only pairs equal versions and says so when one of you must update.
2. Open **Play online** and choose the same trusted lobby. If the list is empty, use the server details
   supplied for this beta. Without a running lobby, you can still play offline.
3. Use different names. For casual play try **Guest → Play as guest** if enabled.
   Otherwise use **Create account** or **Log in**. [Read about privacy](PRIVACY.md) before connecting.
4. Under **Team**, pick two different fighters or leave **Random**. One player selects the other under **Players online**
   and clicks **Challenge**. The other clicks **Accept**. Both accept any ready prompt.
   To find any opponent instead, use **Quick match**.
5. Let the game open automatically. Keep the launcher running. After the match compare
   the winner and round score on both PCs. If they differ, stop and [report the problem](TROUBLESHOOTING.md).

[Connection help and firewall settings](ONLINE.md) · [What the beta still needs to prove](KNOWN_ISSUES.md)
