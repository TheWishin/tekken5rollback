# Tekken 5 Rollback · Frequently asked questions

### What do I need?

Use Windows x64, a writable folder, and an ISO made from your own original PlayStation 2
**Tekken 5 USA (SLUS-21059 v1.00)** disc. Extract the player zip, including its tools. The source archive is for developers.
**Minimum:** a processor with 2 cores and 4 threads, and graphics with Vulkan 1.2 or Direct3D 12 (feature level 12_0). A card that only has Direct3D 11 (feature level 11_0) also starts the game. Leave **Internal resolution** on **Auto**: it finds the size your card can draw.

**Recommended:** 4 cores and 8 threads, and a separate graphics card for 1080p or more.

These values were measured on stand-ins: parts of a Ryzen 9 7950X, not real old PCs. With 4 threads, offline fights at native resolution ran at 60 frames per second; with 2 threads at 60. The small graphics unit inside that processor also managed 60 at native resolution with 8 threads, but only 20 at 1080p. **Auto** therefore takes a smaller picture there. Older processors are slower per core, so try [offline play](QUICKSTART.md) first.

### Does my disc image match?

This is the USA PS2 release of Tekken 5. Other editions and Dark Resurrection are different games.
The file must contain exactly **4,483,547,136 bytes**. To check it without changing it,
open PowerShell in the folder with the image. Substitute its actual file name in this command.

A BIN/CUE copy works, too: choose the `.cue` or `.bin` file and the launcher makes the ISO itself.

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\disc.iso'
```

Compare the Hash column with `a4bf7db314137b8238578a544fe960221da3040f3f4fd4f493de4bb7ef24d7fc` (capitalization doesn't matter).
A matching file name or serial alone is insufficient.

### Why does the launcher build the game? Can I remove the ISO?

The included tools translate code from your own disc and compile it into `game/game.dll`.
The rest of the game still comes from your ISO. Keep it in place.
After moving it, select it again in **Build** and rebuild if prompted.
Each player builds locally. Never distribute the generated folder.

### Is a login required? Can I play with a particular friend?

You can play offline without a lobby. Guests can play casual matches where allowed.
Ranked play requires an account. To meet a friend, use **Challenge** in the same lobby.
**Quick match** can pair you with someone else. See [Online](ONLINE.md) and [Privacy](PRIVACY.md).

### What does “Rollback” mean here?

The game shows your button at once and corrects the picture when the opponent did something else.
Online matches use it unless you choose **Settings → Online netcode → Input delay**. The game then waits
for both players' inputs. When one of the two players chose input delay, both play with input delay.
A matching build ID helps keep the two games in sync, but identical results on every x64 CPU
are unproven. [Report differences](TROUBLESHOOTING.md), including the first round where you disagreed.

### How do updates arrive?

Press **Check for updates** at the top of the launcher. It only looks when you press it. The update is downloaded,
checked and installed, then the launcher opens again. Saves, controls, settings, login and ISO stay. Sometimes you
have to press **BUILD GAME** once more. If an update fails, your version keeps working: try again later. If the
launcher does not come back, open the program again. It finishes the update or puts the previous version back.

### Can I use RecompLauncher?

Yes, with the stand-alone package. Select your ISO in setup. **Play** opens this game's launcher.
Keep both the install folder and the ISO. A managed install may handle updates separately.

### What should I back up?

Close the game and launcher. Keep a private copy of `save/` including `controls.ini` if present,
and `launcher/settings.json` for a stand-alone install. Settings can contain local paths.
Keep the original folder until the new copy works. Use a separate folder for each game and beta.
Never move a built DLL between versions. See the [changelog](CHANGELOG.md) before rebuilding.
