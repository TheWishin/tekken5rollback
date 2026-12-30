# Tekken 5 Rollback · Frequently asked questions

### What do I need?

Use Windows x64, a writable folder, and an ISO made from your own original PlayStation 2
**Tekken 5 USA (SLUS-21059 v1.00)** disc. Extract the player zip, including its tools. The source archive is for developers.
The beta has no measured minimum CPU or graphics card. Try [offline play](QUICKSTART.md) first.

### Does my disc image match?

This is the USA PS2 release of Tekken 5. Other editions and Dark Resurrection are different games.
The file must contain exactly **4,483,547,136 bytes**. To check it without changing it,
open PowerShell in the folder with the image. Substitute its actual file name in this command.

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

Rollback lets a game predict a late input and replay a few frames when it arrives.
The current online match path waits for both players' inputs. Delay or a pause can be normal.
A matching build ID helps keep the two games in sync, but identical results on every x64 CPU
are unproven. [Report differences](TROUBLESHOOTING.md), including the first round where you disagreed.

### Can I use RecompLauncher?

Yes, with the stand-alone package. Select your ISO in setup. **Play** opens this game's launcher.
Keep both the install folder and the ISO. A managed install may handle updates separately.

### What should I back up?

Close the game and launcher. Keep a private copy of `save/` including `controls.ini` if present,
and `launcher/settings.json` for a stand-alone install. Settings can contain local paths.
Keep the original folder until the new copy works. Use a separate folder for each game and beta.
Never move a built DLL between versions. See the [changelog](CHANGELOG.md) before rebuilding.
