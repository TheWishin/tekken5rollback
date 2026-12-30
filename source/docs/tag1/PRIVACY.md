# Privacy in Tekken Tag Rollback

**Guest play still leaves records.** Use a nickname you are comfortable showing to other people. The information below describes the beta software and its defaults. The operator of the lobby you choose controls its configuration, backups and logs.

## Who sees what?

- **Other players** can see your lobby name, presence and public profile details such as rank, fighters and recent results. Lobby chat goes to other people in the lobby. Tournament entries, brackets and scores can also be public.
- **The lobby** receives your network address, game and build details, name, login information, match requests and results. It also uses connection tests and timing data to arrange games. The client can send local network addresses and ports to help two players on the same network connect.
- **Your opponent** can learn your public IP address and port during connection setup, even when the match ends up using a relay. Players behind the same public address may also get local addresses. A relay sees the network traffic it forwards. Never count on a relay for anonymity.
- **Your PC** runs the game. Online play exchanges inputs and checksums. It does not require uploading the ISO, translated game files or offline save.

Use a trusted lobby with a verified TLS certificate for an account. Stop if the certificate changes unexpectedly. Plain connections are possible, including on a local network. TLS on the lobby connection does not make game packets or private messages end-to-end encrypted. The server can read chat and handles your password when you sign in. Use a unique password.

## Records the lobby can keep

| Record | What it contains |
| --- | --- |
| Account | Name, account ID, creation and last-seen times, salted password hash (scrypt), password-change time, hashed login tokens and recovery codes, and their use or expiry times. |
| Profile and social features | Ratings and ranks, win/loss/draw totals, badges, friends and requests, blocks and mutes. |
| Matches and sets, including guest games | Player names and account IDs where available, times, game build, mode, fighters, stage, score and winner, connection route, ping, delay, lag checks, result reports, rating changes, disconnects and disputes. Reports can include frame counts, checksums and performance data. |
| Tournaments | Hosts, entrants, rules, pairings, progress and results. |
| Security and moderation | Server logs can include login time, name, build and IP address. The server uses connection and rate-limit records, filter counts, mutes and bans, including address or network bans and reasons. |

Where shared sign-in is enabled, the identity service used by T5DR Online can also hold your login, recovery details and account bans. A password change can affect other games using that account. This game's ranks, history, friendships, blocks and chat preferences belong to this lobby.

The lobby filters and forwards chat. Its normal database does not keep a chat transcript. A recipient can report up to five private message lines at a time. The server then stores the selected lines, names, reporter account if available, time and reason for moderators. Other players can also save what they see.

## Your choices on this PC

`online.json` stores local preferences such as the server, name and fighter choice. **Remember me** adds a login token to that file. Keep the file private. Anyone with the token could use the login. On a shared PC, leave the box clear. To remove an existing login, choose **Log out** and agree to forget it on this PC. Closing the launcher can leave it saved. Logging out leaves account and match records in place.

**Report a problem...** lets you choose logs. **Save report** creates a local ZIP you can inspect. **Send to the developer**, when available, uploads the ZIP and details to the release's configured report server. These include your note, optional contact, language, Windows version, launcher, game version, build ID and selected build, game and network logs. The tool tries to remove sensitive details, but check before sharing. Omit passwords, recovery codes, tokens, personal paths and private chat. The server also keeps report metadata such as time, file list, size and checksum. Operators can configure forwarding to Discord, including the ZIP when it fits.

Two connections start without another click. With **Remember me**, opening **Play online** signs you in to the lobby. Opening **Report a problem...** asks the report server whether it takes reports; the report itself is only sent when you press **Send to the developer**.

Pressing **Check for updates** contacts GitHub, which receives normal connection details such as your IP address. If a Discord status integration is enabled, it can share lobby or match activity with the Discord app on your PC.

## How long?

By default, a remembered login expires after 30 days of inactivity. Unanswered friend requests expire after 14 days. By default, moderators can keep up to 1,000 private-message reports for 30 days. Problem report cleanup defaults to 120 days and 2 GiB total, with older reports removed first. Cleanup runs periodically or when new reports arrive. These defaults can change.

There is no single automatic deletion deadline for accounts, match history, tournament records, server logs, backups or copies forwarded elsewhere. Ask the lobby operator about their retention settings or to request access, correction or removal of a record. Give only the minimum needed to find it, such as the match time or report ID.
