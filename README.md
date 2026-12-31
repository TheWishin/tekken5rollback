# Tekken 5 Rollback

**0.1.0-beta.4 · Windows x64, Linux (new)** · Open source by TheWishin.

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

Play the original PlayStation 2 version of Tekken 5 on PC.
The launcher builds your copy locally from your own original **Tekken 5 USA (SLUS-21059 v1.00)** disc saved as an ISO.
The download contains no game, disc image or BIOS.

On Linux or the Steam Deck: start with [Linux and Steam Deck](LINUX.md).

1. Extract all of `Tekken5-Rollback-v0.1.0-beta.4-Windows-x64.zip` to a new folder you can write to.
   No other launcher or tools needed: Python and the compiler are included.
2. Open **Start Tekken 5 Rollback.cmd**. Choose **Build → Browse…**, select the ISO and press **BUILD GAME**.
   Leave the ISO in place after the build.
3. Test **Play offline** first. For a match with a friend, open **Play online**, join the same lobby
   and use **Players online → Challenge**. Both players need the same version. The lobby
   checks that for you.

**This is a test release.** Online play needs an available lobby. Matches use rollback:
the game shows your button at once and corrects the picture when the opponent did something else.
If a match runs badly, choose **Settings → Online netcode → Input delay**.
Identical results across different processors are still being tested.
[Read the known issues](KNOWN_ISSUES.md) before arranging a set.

**Updates:** press **Check for updates** at the top of the launcher. Saves, settings and your ISO stay. If an update
fails, your version keeps working. If the launcher does not come back, open the program again.

## Get started

| Language | First match | Help |
|---|---|---|
| English | [Quick start](QUICKSTART.md) | [Troubleshooting](TROUBLESHOOTING.md) |
| [Deutsch](de/README.md) | [Schnellstart](de/QUICKSTART.md) | [Fehlerbehebung](de/TROUBLESHOOTING.md) |
| [Français](fr/README.md) | [Démarrage rapide](fr/QUICKSTART.md) | [Dépannage](fr/TROUBLESHOOTING.md) |
| [Español](es/README.md) | [Inicio rápido](es/QUICKSTART.md) | [Solución de problemas](es/TROUBLESHOOTING.md) |
| [Português (Brasil)](pt-BR/README.md) | [Início rápido](pt-BR/QUICKSTART.md) | [Solução de problemas](pt-BR/TROUBLESHOOTING.md) |
| [日本語](ja/README.md) | [クイックスタート](ja/QUICKSTART.md) | [トラブルシューティング](ja/TROUBLESHOOTING.md) |
| [한국어](ko/README.md) | [빠른 시작](ko/QUICKSTART.md) | [문제 해결](ko/TROUBLESHOOTING.md) |

[Controls](CONTROLS.md) · [Online play](ONLINE.md) · [Privacy](PRIVACY.md) · [FAQ](FAQ.md) · [Changelog](CHANGELOG.md)

## About the port

The ps2-web-recomp translators turn game instructions into code for your PC. This port builds on
Tekken5NativeRecomp and IronGS Core. Thanks to the CoreGS and GT4Recomp contributors for the earlier renderer work. The game program is distributed under version 3 of the GNU GPL.
The launcher, lobby client and other components retain their own licences. See [third-party notices](THIRD_PARTY_NOTICES.md).
Your disc and the code generated from it are outside those licences. Keep both private.

The source code of this version is in the [source](source/) folder and in the source zip of the release.

This is an unofficial project. Tekken is a trademark of Bandai Namco Entertainment.
Neither Bandai Namco nor Sony Interactive Entertainment sponsors or endorses this project.
