# Play online with Tekken Tag Rollback

Both players need their own completed build of the same game and a working lobby. Test **Play offline** on each PC first, then close both game windows. Keep the launchers open. Use the same beta release on both PCs. [Quick start](QUICKSTART.md) covers setup.

## Play a friend

1. Both open **Play online**. The public beta lobby, **Tekken Tag Rollback**, is already selected under **Server**. If it cannot be reached, try again later. Offline play always works.
2. Each player enters a different nickname in **Name**. For a casual test, select **Guest** and press **Play as guest** if the server allows guests. For an account, choose **Create account**, enter the password twice and keep the recovery codes somewhere private. Returning players use **Log in**. See [Privacy](PRIVACY.md) before saving a login.
3. Under **Team**, choose two different fighters or leave both slots on **Random**. One player controls each team. Use **Auto** for the first test under **Settings** → **Online input delay**.
4. In **Lobby**, one player selects the other under **Players online** and presses **Challenge**. The other presses **Accept** on the challenge. Answer any further **Accept** prompt before its timer runs out. You can challenge someone without adding them as a friend.
5. Wait for the game to start on both PCs. Loading can take up to a minute; do not close the window. Leave the launcher running. Play to the end, then check the winner and round score on both sides. If offered, both choose **Rematch** within the time shown. The game window opens again by itself. Closing a window mid-match can count as quitting.

To find any opponent, use **Quick match**. Both players need to accept a queue match in time. **Ranked match** requires an account in this launcher and a server that enables ranked play. A ranked set can keep the same fighters for the whole set. A disputed or unverified result can be void. A manual answer alone cannot prove a ranked result under the default rules.

## What happens during a match

Each PC runs its own copy. The lobby pairs compatible builds and tells both PCs which fight to start. The games check that they agree at the start, then exchange button inputs and compare checksums of the game state. They use a separate online session card. You do not need to send a save or an ISO to the other player.

Matches use **rollback**: the game shows your button at once and corrects the picture when the opponent did something else. A delay of 1 or 2 frames stays, so that fewer corrections are needed; on a slower PC the game uses up to 4. The match page shows the netcode and the delay the game really uses. Tekken Tag needs a stronger PC for this than Tekken 5.

You can choose **Input delay** under **Settings** → **Online netcode**. The game then waits for both players' inputs: your buttons act later, and late input can pause the fight. It asks less of the PC. When one of the two players chose input delay, both play with input delay. A change counts from the next match.

Different processors may give different results. If the games disagree, a **desync** can stop the match.

## Network and firewall

These are the lobby's default **destination** ports. Operators can change them.

| Traffic | Default port | Purpose |
| --- | --- | --- |
| TCP | 7811 | Sign-in, chat, matchmaking and results |
| UDP | 7811 | Connection checks, ping and the lobby's own relay |
| UDP | 7812 | Second check of how your router maps a connection |

- Allow the launcher, its bundled Python process and `ps2play.exe` to communicate on your trusted network. Keep the firewall on. A working login only proves the control connection works.
- The two PCs try to reach each other over UDP using automatically chosen ports. Direct play needs traffic to the other player's port and replies. Leave port forwarding alone for normal play. Do not put the PC in a router's DMZ.
- If the direct attempt fails, a server with relay capacity can forward packets. A regional relay can use a different destination and port. A relay may add delay, still needs UDP and cannot guarantee a connection. Both sides can learn each other's network details during the direct attempt.
- If a match stalls, try Ethernet, pause large transfers and try another trusted network. On a managed network, ask whether UDP is allowed. If the lobby certificate check fails, verify the server with the operator before entering a password.

If the match fails, compare your game, release, server and build ID. Note the time, connection type and exact message on each PC. See [Troubleshooting](TROUBLESHOOTING.md) before sharing logs.
