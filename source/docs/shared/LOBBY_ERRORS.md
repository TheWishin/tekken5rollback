# Connecting and playing online

Use **Ctrl+F** and search for a few words from the message. These are the English originals for both games. The launcher may translate them, add `Lobby:` or show a short code. Braces stand for a value such as a count or a reason. Some messages come from optional features of the shared lobby. Seeing one here does not mean that feature is switched on for this beta.

**Start here if both players can play offline.** Use the same game and release. Build it separately on each PC. Keep both launchers open. Try a casual match. For a connection failure, check the firewall on **both** PCs. Allow this game's launcher and `bin\runtime\ps2play.exe` on your trusted network. Keep the firewall on. Check the ports in your game's ONLINE guide. A successful lobby login tests TCP, but a match also needs UDP.

**If a problem repeats**, note the exact words, the step where play stopped, the release and whether a relay was used. Remove names, file paths, connection details and codes before sharing. Keep passwords, recovery codes, session files and the contents of your game folder private.


Jump to [login](#connection-and-login), [accounts](#accounts-and-recovery), [firewall and lag](#build-connection-quality-and-firewall), [finding a match](#matching-and-choosing-fighters), [rooms](#rooms-and-match-options), [friends and chat](#friends-chat-and-invitations), [watching](#viewing-matches-and-records), [tournaments](#tournaments), [stopped games](#stopped-matches-and-rematches), [results](#result-messages), [uploads](#problem-report-uploads), [optional features](#optional-components-and-diagnostic-messages) or [short codes](#more-connection-and-result-details).

## Connection and login

| Message or code | What to do |
|---|---|
| `the lobby server did not answer` | The lobby timed out. Check your connection and retry once after a minute. |
| `cannot reach {…}:{…} ({…})` | Check the selected lobby, TCP access and internet connection. The service may be offline. |
| `the server's certificate does not match the pinned one` | Stop. Do not accept another certificate or turn off verification. Check for an official service change with the project. |
| `this server is not a {…} lobby server` | Open the launcher for the game this lobby serves. |
| `not connected to the lobby` | Sign in before searching or sending messages. |
| `no answer to {…}` | The server missed a request. Check the current state before repeating it. |
| `the server sent a malformed match id` | Reconnect. If it happens twice, tell the project which release you used. |
| `this server has no encryption (TLS): a password would cross the internet readable. Play as a guest, or ask the server's host to set up TLS and give you its fingerprint.` | Do not enter credentials here. Use a verified secure lobby. |
| `slow down` | Pause before your next action. Repeated requests may disconnect you. |
| `unknown message {…}` | Reopen the matching launcher. Report the message type if it recurs. |
| `log in first` | Complete sign-in first. |
| `already logged in` | Use the connected session. Close any duplicate launcher. |
| `this server speaks lobby protocol {…}; update the launcher` | Both sides need compatible lobby software. Use the release intended for this lobby. |
| `this is a {…} lobby server; a '{…}' launcher cannot play here` | Select this game's own lobby. The two games cannot meet. |
| `build {…} is not accepted by this server; update the launcher and rebuild the game` | Both players should install the supported release separately and repeat the local build. |
| `hello first` | Reconnect from the launcher to repeat the initial handshake. |
| `a report connection cannot log in` | Sign in from the online screen. The upload connection is separate. |
| `this server has no accounts` | Use guest play if offered. Account features are unavailable here. |
| `too many failed logins; wait a few minutes` | Stop retrying until the delay passes. Check the name and password privately. |
| `the saved login has expired; log in with your password` | Enter the account password again on a secure connection. |
| `this server has no guest logins` | Sign in or register on a trusted secure lobby. |
| `too many new accounts from this address` | Stop registering new accounts. Sign in to an existing one or try later. |
| `mode is guest, account, register, session or resume` | Restart sign-in and use one of the options offered. |
| `finish your running match with the same game build first` | Return using the original installation. Update only after the match. |
| `the server is busy; try again in a few seconds` | Wait briefly and refresh the view before retrying. |
| `session expired; log in again` | Sign in again with the account password. |
| `bad request` | Reopen the online screen and retry with default options. Report a repeat. |
| `login timeout` | Sign in again when your connection is stable. |
| `idle timeout` | Reconnect after inactivity. |
| `line too long` | Shorten the message. If you sent none, check for a launcher update. |
| `banned from this server` | Respect the restriction. Contact the operator privately if there was a mistake. |
| `too many connections` | Close duplicate connections and wait before signing in. |
| `server full` | Wait for a free place. |
| `server busy, try again in a moment` | Give the service a moment to catch up. |
| `flooding: disconnected` | Stop repeated requests. Reconnect later with one launcher. |
| `malformed message` | Restart the matching release and report a repeat. |
| `this account's PS2 profile needs a check by the server's admin; try again later` | The profile needs server-side attention. Keep your existing account and contact support privately. |
| `bad field: {…}` | Reset the named option using the launcher. |
| `logged in from another place` | Close duplicate sessions. If you did not sign in elsewhere, change your password from a trusted PC. |
| `Lobby error: {error}` | Note the specific error after this heading. Try signing in again once. |
| `Not connected.` | Sign in before searching. |
| `Lost the lobby connection -- reconnecting (your match goes on)...` | Leave the game and launcher open. Reconnection is automatic. |
| `Reconnected to the lobby.` | Continue your match. |
| `Lost the lobby connection: {reason}` | Check the reason, restore internet access and reconnect. |
| `Removed from the lobby: {reason}` | Check the stated reason before trying again. Respect login and moderation limits. |
| `Lost the connection to the lobby server.` | Check your connection and allow the launcher time to reconnect. |
| `connection closed` | Check that the server is available and sign in again. |
| `closed` | Start a new connection from the launcher if you still want to play. |
| `message too long` | Shorten your text or reconnect if this appears while receiving a lobby update. |
| `the server restarts for an update in a moment; running matches finish first. Try again in a minute` | Finish the current game and wait for service to resume. |

## Accounts and recovery

| Message or code | What to do |
|---|---|
| `names are 2-16 letters, digits, spaces or _-.[]()!?` | Use a short nickname with the characters shown. Letters are only A to Z and a to z, without accents or umlauts; use one space at a time. Avoid personal details. |
| `that name is reserved` | Pick a different nickname. |
| `that name is not allowed here` | Choose a different, neutral nickname. |
| `that name belongs to an account` | Sign in as the owner or choose a different guest name. |
| `someone with that name is online` | Close your other session and wait. Guests can choose another name. |
| `that name is taken` | Sign in if this is your account. Otherwise choose another name. |
| `wrong name or password` | Check spelling, Caps Lock and keyboard layout. Use an unused recovery code if needed. |
| `that name looks too much like the account {…}` | Choose a more distinct nickname. |
| `that name looks too much like {…}, who is online` | Choose a name that is clearly different from the other player's. |
| `passwords are 6-128 characters` | Use a unique password within this length. Save it privately. |
| `guests have no password` | Sign in to an account to change a password. |
| `too many failed attempts; wait a few minutes` | Pause attempts and verify your details privately. |
| `too many password changes; wait a minute` | Wait a minute and enter your latest password. |
| `the current password is wrong` | Use the current password in the first field. Use recovery if forgotten. |
| `wrong name or recovery code (each code works once)` | Check the spelling and use an unused code from the latest set. |
| `guests have no account` | Sign in with an account to use this feature. |
| `too many requests for new codes; wait a minute` | Wait. Keep the newest set of recovery codes securely. |
| `wrong password` | Recheck the current password and Caps Lock before retrying. |
| `this account is banned for good` | Contact the operator privately to appeal. A reason may follow. |
| `this account is banned until {time}` | Wait until the stated time. A reason may follow. |
| `this account is banned for good: {reason}` | Read the reason and contact the operator privately if you need to appeal. |
| `this account is banned until {time}: {reason}` | Check the UTC deadline and respect the stated restriction. |
| `This name is not allowed.` | Use a neutral nickname. |
| `Enter a password (6 characters or more), or play as a guest.` | Use at least six characters for an account. Guests can play casual games where allowed. |
| `Your saved login has expired; log in with your password.` | Sign in again. Saved logins can expire. |
| `The two passwords differ.` | Retype both fields with the same password. |
| `The two new passwords differ.` | Retype the new password twice. Check Caps Lock. |
| `Password changed. Saved logins on other PCs have ended.` | Sign in again on other PCs only if you trust them. |
| `Password reset. {count} recovery code(s) left. Log in with the new password.` | Keep the remaining codes private and sign in with the new password. |

## Build, connection quality and firewall

| Message or code | What to do |
|---|---|
| `that player runs a different build of the game` | Both players need the same game release. Rebuild separately from your own discs. |
| `opponent runs a different build` | Compare releases, install the matching one and rebuild on each PC. |
| `This game is the European version` | This warning comes from older lobby software. Use the required USA disc and rebuild for Windows. |
| `This Mac build has no online play` | This message belongs to an older launcher. Rebuild with the Windows release and your supported USA disc. |
| `Log in to start the search.` | Sign in to the selected game lobby before searching. |
| `The game is not built.` | Finish the local build before signing in. |
| `Cannot read the build's identity: {error}` | Rebuild from this game's launcher. Do not edit the build ID. |
| `Build the game first (Build tab); then the search starts by itself next time.` | Finish the local build and return to online play. |
| `invalid game build id` | Rebuild locally with the matching game release. |
| `The fight does not match the ticket` | Reconnect and start a fresh challenge. Do not reuse a previous match. |
| `Unknown role` | Start a new match from the launcher. |
| `Missing direct fight` | Reconnect and issue a new challenge. |
| `Invalid number of fighters per side` | Select one fighter for Tekken 5 or two for Tag. |
| `Choose two different fighters.` | Pick a different team member for the second Tag fighter. |
| `launch failed` | Test play offline before starting another match. |
| `Expected a nonzero 16-digit hexadecimal build id` | Rebuild to recreate the game's identity. |
| `Incorrect game or protocol version` | Check the game and launcher belong to the same release, then rebuild. |
| `Invalid build stamp` | Rebuild from a fresh extraction of the same release. |
| `tcp_fallback_port must be a port from 0 to 65535` | Restore the original lobby configuration. |
| `compatibility groups must be a JSON object` | Restore the matching release files. Leave compatibility settings unchanged. |
| `invalid compatibility group` | Restore the matching release files. Leave compatibility settings unchanged. |
| `compatibility groups need a positive net and nonempty builds list` | Restore the matching release files. Leave compatibility settings unchanged. |
| `invalid or repeated compatibility build id` | Restore the matching release files. Leave compatibility settings unchanged. |
| `Invalid or duplicate fight index` | Restore the game profile from this release and rebuild. |
| `Invalid or duplicate lobby key` | Restore the game profile from this release and rebuild. |
| `Empty fight roster` | Restore the game profile from this release and rebuild. |
| `PS2L_GAME must be t5ps2 or tag1` | Launch from this game's own executable in a clean folder. |
| `The installed profile belongs to another game` | Extract each game to its own folder. Rebuild with the right disc. |
| `nested too deeply` | Reconnect and report a repeat with the launcher version. |
| `not a message` | Reconnect and report a repeat with the launcher version. |
| `The lobby and game require distinct four-byte packet identifiers` | Restore the original game profile. Do not mix files from the two games. |
| `{…}: "tls": "pin" needs a 64-digit SHA-256 fingerprint` | Restore the lobby settings supplied with this release. Do not disable certificate checks. |
| `{…}: tls is one of {…}` | Restore the lobby settings supplied with this release. Do not disable certificate checks. |
| `{…}: bad port {…}` | Restore the lobby settings supplied with this release. Do not disable certificate checks. |
| `{…}: bad host {…}` | Restore the lobby settings supplied with this release. Do not disable certificate checks. |
| `server entries are objects` | Restore the lobby settings supplied with this release. Do not disable certificate checks. |
| `your PC's UDP packets did not reach the lobby server; check the firewall` | Check UDP access for the launcher on both networks. |
| `UDP to the lobby server is blocked (firewall?)` | Allow the launcher on your trusted network. Check whether that network permits UDP. |
| `Direct connection not possible; using the relay server {name}...` | The game is using a relay. Let it connect. A relay can add delay. |
| `Direct connection not possible; using the lobby server's relay...` | The game is using a relay. Let it connect. A relay can add delay. |
| `Direct connection found: the match no longer goes through the relay server {name}.` | Play can continue directly between the two PCs. |
| `Direct connection found: the match no longer goes through the lobby server.` | Play can continue directly between the two PCs. |
| `The direct connection was lost; back on the relay server {name}.` | The relay took over. If delay rises, check both connections after the match. |
| `The direct connection was lost; back on the lobby server's relay.` | The relay took over. If delay rises, check both connections after the match. |
| `udp_unreachable` · `No UDP connection to the lobby server (firewall?).` | Check the launcher's UDP access. A relay still needs working UDP. |
| `no_connection` · `Could not connect the two PCs, not even through the relay.` | Both players should check internet access and UDP filtering. Retry after the relay is available. |
| `relay_full` · `The lobby server's relay is full; try again in a moment.` | Wait for relay capacity. Retrying rapidly will not help. |
| `Windows Firewall blocks {program} on this network. Matches still connect, but some only through a relay, with more lag.` | Check the named program's firewall rule for the network in use. |
| `A firewall seems to block the game’s network traffic on this PC.` | Check the rules for this game on both PCs. |
| `Allow the game through` | Windows Firewall, then search again. Confirm the program path before allowing it on your trusted network. |
| `nat_error` | Check router connectivity and allow UDP. A relay may still work. |
| `NAT-PMP error {…}` | The router did not set up an automatic port mapping. Try a normal match and allow a relay if offered. |
| `no answer from the router (NAT-PMP)` | The router did not set up an automatic port mapping. Try a normal match and allow a relay if offered. |
| `the router speaks NAT-PMP, not PCP` | The router did not set up an automatic port mapping. Try a normal match and allow a relay if offered. |
| `PCP error {…}` | The router did not set up an automatic port mapping. Try a normal match and allow a relay if offered. |
| `no answer from the router (PCP)` | The router did not set up an automatic port mapping. Try a normal match and allow a relay if offered. |
| `PCP answer for another request` | The router did not set up an automatic port mapping. Try a normal match and allow a relay if offered. |
| `reply too large` | The router response was rejected. Avoid manual overrides. Try the relay if available. |
| `ignoring description URL {…} announced by {…}` | The router response was rejected. Avoid manual overrides. Try the relay if available. |
| `control URL {…} points elsewhere` | The router response was rejected. Avoid manual overrides. Try the relay if available. |
| `{…}: HTTP {…}` | The router response was rejected. Avoid manual overrides. Try the relay if available. |
| `no router to talk to` | Reconnect to your network and try a normal match. |
| `fps is a number` | Play one complete casual match for a fresh speed reading. |
| `fps out of range` | Play one complete casual match for a fresh speed reading. |
| `this PC ran its last match at {…} fps; ranked needs at least {…} (both games run at the slower PC's speed). Close other programs or lower the resolution scale, then play a casual match to measure again` | Lower rendering resolution, close heavy programs and test a full casual match. |
| `{…} -- this match runs at the slower PC's speed` | The slower PC should reduce graphics load and try another casual match. |
| `This match lagged: the games waited {secs} s for each other's inputs.` | Use a wired connection where possible and pause large transfers at both ends. |
| `A wired connection and no uploads during matches help.` | Use a wired connection where possible and pause large transfers at both ends. |
| `Ping {ping} ms should mean about {frames} frames behind.` | Distance adds delay. Try an opponent with a lower ping. |
| `That is what the ping explains.` | Distance adds delay. Try an opponent with a lower ping. |
| `The games did not report how it went, so there is nothing to compare.` | Keep both launchers open until results arrive. |
| `That is more than the ping explains.` | Check for wireless interference, packet loss and background traffic. |
| `Both PCs kept up, so the connection stalled now and then (jitter or lost packets).` | Check for wireless interference, packet loss and background traffic. |
| `Your PC was the slow one ({fps} fps).` | Lower your rendering resolution and close heavy applications. |
| `Your PC was the slow one.` | Lower your rendering resolution and close heavy applications. |
| `Your opponent's PC was the slow one ({fps} fps).` | Ask your opponent to reduce graphics load before another casual test. |
| `Your opponent's PC was the slow one.` | Ask your opponent to reduce graphics load before another casual test. |
| `Laggy connection` | Try a lower-ping opponent after checking both links. |
| `Ping not known yet` | Wait for a measurement. An unknown ping is not zero. |
| `ping not known yet` | Wait for a measurement. An unknown ping is not zero. |
| `Lag check: {text}` | Read the accompanying speed and network advice. |

## Matching and choosing fighters

| Message or code | What to do |
|---|---|
| `mode is quick or ranked` | Choose a queue offered by this server. |
| `ranked needs an account` | Sign in to an account for ranked play where enabled. Guests can play casual matches. |
| `Not connected. Ranked needs an account; guests play casual matches.` | Sign in to an account for ranked play where enabled. Guests can play casual matches. |
| `Ranked matches need an account: log in with your name and password.` | Sign in to an account for ranked play where enabled. Guests can play casual matches. |
| `ranked is not open on this server yet: play Quick match, a challenge or a room` | Use a casual option. Signing in will not enable ranked here. |
| `you are {…}` | Finish your current activity or stop searching before starting another. |
| `unknown character {…}` | Pick an available fighter from this game's roster. |
| `choose two different fighters` | For Tag, pick two different team members. |
| `invalid costume for this fighter` | Use the default outfit or another available choice. |
| `your character is locked until this ranked set ends` | Finish the ranked set before changing your pick. |
| `no such player` | Refresh the player list and select someone online. |
| `history is kept for accounts only` | Use an account for future match history. |
| `that match is over; find a new opponent` | Start a new search. |
| `your opponent is no longer available` | Choose another available player or wait for your opponent to return. |
| `that player is not available` | Choose another available player or wait for your opponent to return. |
| `busy` | Finish the current activity before retrying. |
| `you challenged that player already` | Wait for a reply or cancel your existing challenge. |
| `too many challenges at once` | Wait for existing challenges to end. |
| `that player has challenges pending` | Give that player time to finish answering other challenges. |
| `your last challenge to that player ended a moment ago; try again in {…} s` | Wait for the timer to expire before asking again. |
| `no such challenge` | Refresh the lobby and challenge only an available player. |
| `challenge no longer possible` | Refresh the lobby and challenge only an available player. |
| `no such match` | Check the lobby for a new match. The old one is no longer active. |
| `match is {…}` | Wait for the current match step to finish. |
| `you are not in a set` | Check whether the set has already ended. |
| `finish or leave the running match first` | Finish the game first. Leaving can cost a match or set. |
| `no such finished match` | Wait for the result or check that the match is still listed. |
| `lag report: frames (at least {…}) and waited_ms are numbers` | Complete a longer casual match before comparing connection quality. |
| `you are in a ranked set ({…}-{…}); leave it first (that counts as a loss)` | Finish the set before starting another activity. |
| `that player is in a ranked set` | Wait for them to finish. |
| `you two play from the same internet address; ranked matches between you do not count` | Play casually together on a shared connection. |
| `you two played {…} ranked matches in the last 24 hours; this one is unranked (limit {…})` | This pairing reached the server's daily limit. Try other opponents for rated games. |
| `the casual set goes on by itself` | Wait for the next game to start. |
| `the ranked set goes on by itself` | Stay connected between games. |
| `declined` · `Match declined.` | Return to matchmaking when ready. |
| `Nobody accepted in time.` | Both players should respond while the prompt is visible. |
| `Your opponent left.` | Return to the lobby and try another player. |
| `Challenge declined.` | Give the other player space and choose another opponent. |
| `{name} declined your challenge.` | Give the other player space and choose another opponent. |
| `Challenge cancelled.` | The challenge was withdrawn. Start a new one if both players agree. |
| `Challenge expired.` | Try again when both players are ready. |
| `Your challenge to {name} was not answered in time.` | Try again when both players are ready. |
| `Challenge withdrawn: a match started.` | Wait for the running game to finish. |
| `Match cancelled ({reason}).` | Look up the reason in this guide before trying again. |
| `No controller found.` | Connect your controller, check the mapping and reopen the launcher if needed. |
| `Invalid fighter selection` | Select fighters and a stage from this game's profile. Tag needs a full team on each side. |
| `Invalid stage` | Select fighters and a stage from this game's profile. Tag needs a full team on each side. |
| `Expected a resolved team` | Select fighters and a stage from this game's profile. Tag needs a full team on each side. |
| `Invalid round count` | Use a round count and time offered in this game. |
| `Invalid time limit` | Use a round count and time offered in this game. |
| `PS2 rounds to win must be an integer from 1 to 5` | Use a round count and time offered in this game. |
| `Invalid costume selection` | Choose a supported outfit or the default. |

## Rooms and match options

| Message or code | What to do |
|---|---|
| `this server has no in-game rematch` | Use the lobby after each match. |
| `this server has no automatic round skips` | Turn off automatic skips. |
| `this server has no simultaneous room tables` | Use a room with a single line of players. |
| `this server has no training rooms` | Use a regular casual room. |
| `this server has no private rooms` | Use a public room only if you are comfortable with others joining. |
| `this server has no health handicap` | Keep health at its default. |
| `bad field: rounds` | Choose a supported round count from the menu. |
| `bad field: rounds (1 to 5)` | Choose a supported round count from the menu. |
| `this server has no PS2 round choices` | Keep the default round count. |
| `bad field: delay` | Use automatic delay or a value offered by the launcher. |
| `input delays above 2 frames need a newer launcher and server` | Choose automatic delay or up to two frames if offered. |
| `first_to: 1, 2, 3, 5 or 10` | Choose one of the listed win targets. |
| `mode is line or tables` | Use a line for one match at a time or tables for simultaneous matches where available. |
| `table is 1 to {…}` | Select one of the listed table numbers. |
| `side: 0 (P1), 1 (P2) or null (any)` | Choose an available side or allow either. |
| `unknown stage {…}` | Pick a stage from this game's list. |
| `auto_skip_after_round must be boolean` | Keep round skipping off unless both players support it. |
| `round skips require an updated launcher` | Keep round skipping off unless both players support it. |
| `no opponent in the room` | Wait for another player to join and become available. |
| `the room picks the next match by itself` | Wait for your turn. |
| `create a room first, then invite` | Create and enter a room before inviting a friend. |
| `room is full` | Wait for a seat or choose another room. |
| `the room's host removed that player from this room` | Invite a different player and respect the host's decision. |
| `the health handicap needs a newer launcher; update it` | Leave health at its default or use one of the percentages offered. |
| `life is 30 to {…} in steps of 10` | Leave health at its default or use one of the percentages offered. |
| `training rooms need a newer launcher; update it` | Choose a regular casual room if training is unavailable. |
| `training rooms are casual (unranked)` | Choose a regular casual room if training is unavailable. |
| `invalid rematch policy` | Restore the standard rematch setting. |
| `rematch rules require an updated launcher` | Restore the standard rematch setting. |
| `rematch rules require a classic casual room` | Use an ordinary casual room with a single line of players. |
| `finish the match first` | Finish the running match before changing options. |
| `private rooms need a newer launcher; update it` | Use the same supported launcher at both ends or use an ordinary room. |
| `simultaneous room tables need a newer launcher; update it` | Use the same supported launcher at both ends or use an ordinary room. |
| `not in a room` | Join the room first. |
| `only the room's host can do that` | Ask the host to make this change. |
| `too many wrong room passwords; try again in {…} s` | Pause before retrying. Check the room password with the host privately. |
| `the room's host turned away password guesses from your network; ask the host for an invite` | Ask the host for an invitation. Stop guessing passwords. |
| `the room's password changed; try again` | Get the current password privately from the host. |
| `wrong room password` | Enter the room password, which is separate from your account password. |
| `no room has that invite code` | Ask the host for the current code. Check the lobby and spelling. |
| `rooms hold 2 to {…} players` | Choose a capacity within the displayed range. |
| `rotation is winner or queue` | Choose whether the winner stays or players take turns in order. |
| `private is password or code` | Choose the offered password or code option for a private room. |
| `room passwords are 4-64 characters, no space at either end` | Use a unique room password with no leading or trailing spaces. |
| `private and community rooms are casual (unranked)` | Select casual play for this room. |
| `simultaneous room tables are casual and cannot be training rooms` | Use casual games without training for simultaneous tables. |
| `ranked matches come from the ranked queue on this server` | Use the ranked queue if available. |
| `no such room` | Refresh the list. The room may have closed. |
| `you are in that room` | Return to the room you already joined. |
| `the room's host removed you from this room` | Respect the host's removal and choose another room. |
| `you cannot join this room` | Check the room's access rules. Try a different room if access is denied. |
| `lock is password, code or none` | Choose one of the available privacy settings. |
| `that player is not in your room` | Refresh the room list and pick a current member. |
| `you cannot remove yourself; leave the room instead` | Use the leave action after finishing your match. |
| `you can remove that player after their match` | Wait for the match to finish. |
| `only a room with a password counts wrong guesses` | This control applies only to a password-protected room. |
| `only rooms for 3 or more players take turns` | Set capacity to at least three for rotation. |
| `this room does not have simultaneous tables` | Join a room that uses multiple tables. |
| `choose two different players for the table` | Choose two distinct players who are available. |
| `Select two different available players.` | Choose two distinct players who are available. |
| `choose available players and an idle table` | Wait for an empty table and two free players. |
| `you cannot pair these players` | Select a different pair. Respect player restrictions. |
| `you sit out in the room; press Back in line to play again` | Rejoin the line when ready. |
| `Your opponent wanted another stage: a coin flip chose {stage}.` | The players picked different stages and the lobby chose one. No action is needed. |
| `Room passwords are 4-64 characters, with no space at the start or end.` | Remove leading and trailing spaces and check the length. |
| `Your room's matches are no longer shown automatically.` | Choose a match manually if watching is available. |
| `Wrong passwords in the last 10 minutes: {count} (networks: {networks})` | Check who should be joining. Share access details privately. |
| `No room selected. Join a room with its invite code (XXXX-XXXX-XXXX):` | Pick a room or use a current code from its host. |
| `Networks turned away: {count}. They cannot try passwords on this room any more.` | Use direct invitations for authorized players who cannot enter a password. |
| `This room name is not allowed.` | Choose a neutral room name. |

## Friends, chat and invitations

| Message or code | What to do |
|---|---|
| `Private chat is unavailable on this server.` | Private chat is disabled. Keep sensitive messages out of public chat. |
| `private messages are unavailable` | Private chat is disabled. Keep sensitive messages out of public chat. |
| `bad field: name` | Check the nickname and choose the player again. |
| `the private mute list is full` | Review the private mute list before adding another person. |
| `Personal mute is unavailable on this server.` | Personal mute is unavailable here. Leave the conversation if needed. |
| `Chat is muted for this account.` | Respect the mute and wait until any time shown has passed. |
| `Chat is muted until {until}.` | Respect the mute and wait until any time shown has passed. |
| `chat: slow down` | Wait before posting again. Avoid sending duplicate messages. |
| `the chat is busy; try again in a moment` | Wait before posting again. Avoid sending duplicate messages. |
| `Message blocked: hate terms are not allowed.` | Rewrite the message respectfully. |
| `muted is a boolean` | Use the launcher's mute control again. |
| `you cannot block yourself` | Select the other player to block. |
| `the block list is full ({…})` | Review your block list. Only unblock someone if you want contact again. |
| `that player is not on your block list` | Refresh the list. This person is already unblocked. |
| `guests cannot have friends; create an account (free)` | Sign in to an account before adding friends. |
| `Friends need an account. Log in with one to add friends and invite them.` | Sign in to an account before adding friends. |
| `there is no account with that name` | Check the exact account name with your friend. |
| `you cannot add yourself` | Select a different player's account. |
| `you blocked that player; unblock them first` | Only unblock this person if you want to reconnect with them. |
| `your friends list is full ({…})` | Review existing friendships before adding more. |
| `you can send {…} friend requests a day; try again tomorrow` | Wait until the daily limit resets. |
| `too many friend requests from this internet address today; try again tomorrow` | Wait until the daily limit resets. |
| `{…} of your friend requests are waiting for an answer; cancel some first` | Cancel old unanswered requests or wait for replies. |
| `{…} declined your last request; you can ask again in {…} day(s)` | Respect the response and wait for the stated interval. |
| `that player has too many friend requests waiting` | Wait for them to clear their requests. |
| `that player's friends list is full` | Your friend would need space on their list. |
| `no friend request from that player` | Refresh the pending list. The request is no longer active. |
| `no friend request to that player` | Refresh the pending list. The request is no longer active. |
| `that player is not on your friends list` | Check your current list before inviting. |
| `kind is casual or room` | Choose a casual game or create a room first. |
| `Select a friend in the list first.` | Choose a friend who is online and available. |
| `The invite from {name} ran out.` | Ask for a fresh invitation when both players are ready. |
| `that friend is not online` | Wait for your friend to sign in to this lobby. |
| `that friend's launcher is too old for invites (it needs 1.1.2 or newer)` | Both players should use matching releases. Older version numbers in this warning refer to the shared lobby. |
| `older launcher: no invites` | Both players should use matching releases. Older version numbers in this warning refer to the shared lobby. |
| `that friend is busy right now` | Wait for your friend to finish the current activity. |
| `one invite at a time` | Wait for your current invite to end. |
| `your last invite to that friend ended a moment ago; try again in {…} s` | Wait before sending another invitation. |
| `wait a moment before inviting again` | Wait before sending another invitation. |
| `that player has invites pending` | Let the other player answer existing invitations. |
| `that invite is over` | Start a new invitation only if both players are available. |
| `the invite is no longer possible` | Start a new invitation only if both players are available. |
| `The invite from {name} ended.` | Start a new invitation only if both players are available. |
| `The invite to {name} ended.` | Start a new invitation only if both players are available. |
| `private messages: slow down` | Wait between messages. |
| `write a private message first` | Enter text before sending. |
| `private reports: slow down` | Wait before sending another private report. |
| `choose between 1 and 5 private message lines` | Select only the relevant lines within the displayed limit. |
| `these private message lines cannot be verified; reconnect and try new lines` | Reconnect. Only verifiable new messages can be selected for this feature. |
| `This lobby server has no friends list (it needs version 1.1.2 or newer).` | This server lacks the friends feature. Try an agreed casual challenge if available. |
| `Request from {name} declined.` | Respect the refusal. Do not send repeated requests. |
| `{name} declined your invite.` | Respect the refusal. Do not send repeated requests. |
| `{name} declined your friend request.` | Respect the refusal. Do not send repeated requests. |
| `{name} is no longer your friend.` | A new friendship requires both people to agree again. |
| `{name} did not answer your invite.` | Wait until your friend is available. |

## Viewing matches and records

| Message or code | What to do |
|---|---|
| `too many matches are watched from your network; stop watching one first` | Stop another viewing session on your network or try later. |
| `this launcher cannot watch matches; update it` | Use a compatible launcher if the feature is available for this game. |
| `that match is not being played right now` | Pick a live match. |
| `you are playing in that match` | Finish playing before watching another match. |
| `you are in a match yourself` | Finish playing before watching another match. |
| `only the room's players can watch its match` | Join the room first if invited. |
| `only friends of a player can watch this match` | Choose a match you are allowed to watch. |
| `the players do not allow spectators` | Respect the players' privacy and choose another match. |
| `neither player can send the match right now` | Wait for another watchable match. |
| `this match cannot be watched any more` | Wait for another watchable match. |
| `this match has {…} spectators already` | Wait for a spectator place or choose another game. |
| `the places for guests at this match are taken; log in with an account to watch` | Sign in if you have an account or wait for a guest place. |
| `the server cannot show guests more matches right now; log in with an account to watch` | Sign in if you have an account or wait for a guest place. |
| `the server cannot show more matches right now` | Try again when capacity becomes available. |
| `damaged` | Stop watching and try the next live match. |
| `The match data stopped coming.` | Stop watching and try the next live match. |
| `None of these matches has a replay on this PC (replays are saved on the PC that played, while "Save online matches as replays" is on).` | A history entry does not guarantee a replay. Check the PC that played. |
| `No replay of this match on this PC.` | A history entry does not guarantee a replay. Check the PC that played. |
| `No ranked games played.` | Ranked statistics need completed ranked games. |
| `This session is too long to watch from its start.` | Try a session that started more recently. |
| `You stopped watching.` | Return to the lobby to watch again if available. |
| `Not while the game is being built.` | Wait for the local build to finish. |
| `Not while your own game is open: it stays ready so your next match starts quickly.` | Finish your own game before trying to watch. |
| `No numbers yet.` | Wait for results to be recorded. |
| `This lobby server has no stats page yet (it comes with server 1.1.5).` | Server statistics are unavailable. The number in this message belongs to the shared lobby. |
| `string past the record` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `short match record` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `fighters or stage out of range` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `short costume blocks` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `short or extended match rules` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `match-rules guard without session upgrade` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `short session record` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `unsupported live session version` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `match-rules session downgrade` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `session upgrade without match-rules guard` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `player side or input delay out of range` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `inputs out of order` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `match before session` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `match out of order` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |
| `a state hash far out of order` | Stop watching this stream. Check release compatibility and report the wording if other streams also fail. |

## Tournaments

| Message or code | What to do |
|---|---|
| `no such tournament` | Refresh the list. The event may have ended. |
| `tournaments need an account` | Use an account to enter if tournaments are enabled. |
| `only the server's organizers can create tournaments here` | Ask the event organizer for help. |
| `only the organizer can do that` | Ask the event organizer for help. |
| `a tournament name is 3-40 characters` | Use a name with 3 to 40 characters. |
| `The name needs 3 characters or more.` | Use a name with 3 to 40 characters. |
| `that tournament name is not allowed here` | Choose a neutral title. |
| `the format is single or double elimination` | Select an available elimination format. |
| `set length, player limit, check-in and start time are numbers` | Restore default numeric options and use a valid start time. |
| `a set is first to 2 or first to 3 games` | Use a target of two or three wins. |
| `the player limit is 8, 16, 32 or 64` | Choose one of the listed bracket sizes. |
| `the check-in window is 0, 5, 10, 15, 30 or 60 minutes` | Use an offered check-in interval. |
| `seeding is random or by rating` | Choose random or rating-based seeding. |
| `that start time has passed` | Choose a future time and check your clock. |
| `a tournament starts within {…} days` | Choose an earlier date within the stated window. |
| `this server has as many tournaments as it takes; try again later` | Wait until another tournament ends. |
| `you already run {…} tournaments; finish or cancel one first` | Complete an existing event before starting another. |
| `this internet address runs as many tournaments as one organizer may; finish or cancel one first` | Complete an existing event before starting another. |
| `update the launcher to play in tournaments` | Use the release supported by this lobby. |
| `sign-up for that tournament is closed` | Choose an event still accepting entries. |
| `that tournament is played with another build of the game` | Ask which release the event uses. Rebuild before joining if necessary. |
| `This tournament is for another build of the game.` | Ask which release the event uses. Rebuild before joining if necessary. |
| `that tournament is full` | Wait for a place or enter another event. |
| `you are not in that tournament` | Check the registered players and sign up if entry is still open. |
| `the organizer took you off this tournament` | Ask the organizer privately about removal. |
| `that tournament is over` | Check the final bracket or enter another event. |
| `check-in is not open` | Check the announced time and return during the check-in window. |
| `that tournament is not running` | Wait for the organizer to start the event or check whether it ended. |
| `that set is not yours to play` | Wait for your next set to be called. |
| `that set is not waiting for you` | Wait for your next set to be called. |
| `op is start, cancel, report, override, reset or dq` | Use the organizer controls offered by this release. |
| `that tournament has started already` | Refresh the bracket before making changes. |
| `a tournament needs at least 2 players` | Wait for at least two eligible players. |
| `no such player in that tournament` | Check the current list of active players. |
| `that player is out already` | Check the current list of active players. |
| `you play in that set yourself: a server tournament admin decides it (or cancel the tournament)` | Ask a neutral tournament administrator to decide. |
| `no such set` | Select a current set in the bracket. |
| `Click a set in the bracket.` | Select a current set in the bracket. |
| `the winner is side 0 or 1` | Select the winning side. |
| `the score is [games side 0, games side 1]` | Enter games won on each side in bracket order. |
| `that set is decided; override it instead` | Confirm the recorded result before using an override. |
| `only a played set can be overridden` | Wait for play to end before correcting a result. |
| `that set has not been played` | Wait for play to end before correcting a result. |
| `that set was a walkover` | A player advanced without playing. Consult the organizer before changing the bracket. |
| `set {…} was already played from this result; reset it first` | Review dependent results first. Resetting an earlier result can affect later rounds. |
| `finish your match first, then accept the tournament set` | Finish the current match or set, then accept the tournament prompt. |
| `finish your set first, then accept the tournament set` | Finish the current match or set, then accept the tournament prompt. |
| `you are in a tournament set; finish it first` | Complete it before starting another activity. |
| `that player is playing a tournament set` | Wait until that set ends. |
| `your tournament set is ready; accept it first` | Respond to the tournament prompt. |
| `that player has a tournament set to play` | Choose another opponent. |
| `opponent_out` | Check the bracket for your next opponent. |
| `Your opponent did not show up: you win the set.` | Check the bracket for your next opponent. |
| `no_show` | A player missed the call. Confirm the bracket with the organizer. |
| `did not show up` | A player missed the call. Confirm the bracket with the organizer. |
| `The set has no result; the tournament calls it again or its organizer decides` | Wait for the organizer or the next call. |
| `NEEDS THE ORGANIZER` | Wait for the organizer or the next call. |
| `Your tournament set has no result; the organizer decides how it goes on.` | Wait for the organizer or the next call. |
| `No tournament selected` | Choose an event in the list. |
| `Pick a tournament to see its bracket.` | Choose an event in the list. |
| `You are signed up. Check in now, or you are not in the bracket.` | Check in before the event starts. |
| `Check-in for {name} is open: check in on the Tournaments page, or you are not in the bracket.` | Check in before the event starts. |
| `This tournament had no bracket.` | The event ended without a bracket. Check with the organizer. |
| `The set is called again.` | Respond to the new set call. |
| `The organizer reset your tournament set; it is called again.` | Respond to the new set call. |
| `{name} is not online yet.` | Wait for your opponent or the organizer's decision. |
| `You did not check in for {name}; the tournament started without you.` | Check in during the announced window next time. |
| `The tournament {name} was cancelled: not enough players.` | Choose another event with enough participants. |
| `The tournament {name} was cancelled by its organizer.` | Check with the organizer for future plans. |
| `The tournament was cancelled.` | Check with the organizer for future plans. |
| `Tournament {name}: set {set} needs you ({why}). Report the result or reset it.` | Verify the result with both players before deciding or resetting it. |

## Stopped matches and rematches

| Message or code | What to do |
|---|---|
| `{…} is back in the lobby` | Stay connected for the next game. |
| `{…} is back; the set goes on` | Stay connected for the next game. |
| `you are back in the ranked set ({…}-{…}); the next game starts soon` | Stay connected for the next game. |
| `{…} lost the lobby connection; waiting {…} s for them to return` | Wait through the reconnect countdown. Keep the launcher open. |
| `{…} is reconnecting -- {…} s left` | Wait through the reconnect countdown. Keep the launcher open. |
| `peer_quit` · `Your opponent closed the game.` | The other player exited. Check the result in the lobby. |
| `peer_timeout / peer_lost` · `The connection to your opponent's game was lost.` | Check UDP access at both ends and retry with a casual match. |
| `peer_stalled` · `Your opponent's game stopped responding.` | Ask the other player to check for a frozen game and test offline. |
| `start_timeout` · `Your opponent's game did not get to the fight.` | Ask your opponent to test offline and close heavy programs. |
| `peer_load_timeout` · `Loading the fight took too long on your opponent's PC; the match was stopped.` | Ask your opponent to test offline and close heavy programs. |
| `peer_restarted` · `Your opponent's game was restarted; the match cannot go on.` | Wait for both players to return to the lobby before retrying. |
| `load_timeout` · `Loading the fight took too long on this PC (slow disk or a busy PC?); the match was stopped.` | Close heavy programs and check storage space. Test offline. |
| `no_peer` · `Your opponent's game could not be reached (firewall or router?).` | Both players should check game firewall rules and UDP access. Retry a casual match. |
| `build_mismatch` · `Your opponent's game is a different build.` | Both players should rebuild from their own discs with the same release. |
| `rejected` · `Your opponent's game is in another match.` | Wait for the other session to end. Start a fresh match together. |
| `bind_failed` · `The game could not open its network port (another program uses it?).` | Close duplicate game windows you opened. Retry from one launcher. |
| `quit` · `You closed the game during the match: it counts as a loss.` | Finish the match before closing the game next time. |
| `game_stuck` · `The game could not get back to character select and closed itself; it starts again for your next match.` | Let the launcher restart the game. Report repeated failures after a rematch. |
| `Your opponent does not want a rematch.` | Return to matchmaking when ready. |
| `{name} does not want a rematch.` | Return to matchmaking when ready. |
| `No rematch. Back to the lobby.` | Return to matchmaking when ready. |
| `The game is not running any more; leaving the rematch.` | Start another match from the lobby. |
| `The game could not start; leaving the match.` | Check that offline play starts. Rebuild if the local installation is incomplete. |
| `The game did not answer its control channel; it is restarted for every opponent from now on.` | The launcher will restart the game between opponents. Report if the next game also fails. |
| `The match could not be finished ({reason}).` | Check the reason in brackets against the list below. |
| `The match could not be played ({reason}).` | Check the reason in brackets against the list below. |
| `The game stopped unexpectedly; the match does not count (repeated crashes do).` | Check offline play and collect the error before trying ranked again. |
| `Ignored a result the game wrote for an earlier match.` | Wait for the current result. Never copy result files between sessions. |
| `The organizer decided the set.` | Check the tournament bracket. |
| `A player was away; the set's game starts again.` | Stay connected for the restart. |

## Result messages

| Message or code | What to do |
|---|---|
| `invalid fighters in the match result` | The reported outfits do not match the fighters. Both players should use the same release, choose default outfits and let the launcher send the result. |
| `winner is 0 (P1), 1 (P2) or null (draw)` | The reported outfits do not match the fighters. Both players should use the same release, choose default outfits and let the launcher send the result. |
| `score is [P1 rounds, P2 rounds]` | The reported outfits do not match the fighters. Both players should use the same release, choose default outfits and let the launcher send the result. |
| `source is {…}` | The reported outfits do not match the fighters. Both players should use the same release, choose default outfits and let the launcher send the result. |
| `invalid costume list` | The reported outfits do not match the fighters. Both players should use the same release, choose default outfits and let the launcher send the result. |
| `your opponent reported the result; please report yours` | Wait for the game to report. If asked, give the actual outcome. |
| `onesided` · `Result recorded (your opponent did not report)` | The lobby recorded one side's result. Keep the launcher open until both sides finish next time. |
| `disputed` · `You and your opponent reported different results -- not counted` | Stop rated play and report what each screen showed without player names. |
| `void` · `No result` | No winner was recorded. Look for an accompanying reason. |
| `NO CONTEST` | No winner was recorded. Look for an accompanying reason. |
| `too_short` · `too short to count` | Play a complete match before leaving. |
| `a game was too short to count` | Play a complete match before leaving. |
| `early_quit` · `left right away` | A player exited immediately. Repeated early exits can cost games. |
| `a player left right away` | A player exited immediately. Repeated early exits can cost games. |
| `disconnect` · `a player lost the connection` | Reconnect promptly using the same account and game. |
| `a player lost the lobby connection` | Reconnect promptly using the same account and game. |
| `you lost the connection` | Reconnect promptly using the same account and game. |
| `your opponent lost the connection` | Reconnect promptly using the same account and game. |
| `crash_repeat` · `repeated crashes count as losses` | Test offline until stable before playing for ratings again. |
| `crash` · `a game crashed` | Test offline until stable before playing for ratings again. |
| `no_report_repeat` · `repeated missing reports` | Keep the launcher open to send results. Repeated missing reports can cost games. |
| `no_report` · `a player did not report` | Keep the launcher open to send results. Repeated missing reports can cost games. |
| `score_mismatch` · `scores differed` | The players' round totals differed. Note both scores and check the recorded result. |
| `no_result` · `the fight ended without a winner` | A winner could not be established. Wait for a replay or a new match. |
| `a fight ended without a winner` | A winner could not be established. Wait for a replay or a new match. |
| `draw` · `too many games without a winner` | Too many attempts ended without a winner. Check both games offline. |
| `connection` · `the connection between the games failed` | Check UDP access on both PCs and try a casual game. |
| `your side could not connect` | Check UDP access on both PCs and try a casual game. |
| `your opponent's side could not connect` | Check UDP access on both PCs and try a casual game. |
| `no result in time` | Leave both launchers open and check the connection. |
| `left after the lag check` | Check connection quality before starting another set. |
| `You left after the lag check. No penalty, no rating change.` | Check connection quality before starting another set. |
| `Your opponent left after the lag check. No penalty for anyone.` | Check connection quality before starting another set. |
| `the next game could not start` | Check that both installations start offline. |
| `a player left before a game counted` | Review the set result before joining another match. |
| `you left the set` | Review the set result before joining another match. |
| `your opponent left the set` | Review the set result before joining another match. |
| `Your opponent left. The set is over.` | Review the set result before joining another match. |
| `no_return` · `a player did not come back in time` | The reconnect window elapsed. Check the set result after reconnecting. |
| `you did not come back within {seconds} s` | The reconnect window elapsed. Check the set result after reconnecting. |
| `your opponent did not come back within {seconds} s` | The reconnect window elapsed. Check the set result after reconnecting. |
| `game {number} of {best} again (no winner)` | Wait for the replacement game to start. |
| `Game {number} of {best} again (no winner), starts in` | Wait for the replacement game to start. |
| `The casual set ended {mine}-{theirs}. Completed games keep their results; no rating change.` | Finished games remain recorded. A casual set does not change ratings. |
| `The set does not count ({why}); no rating change` | Check the reason if shown. The set did not change ratings. |
| `The set does not count; no rating change` | Check the reason if shown. The set did not change ratings. |
| `The game closed. How did the match against {opponent} end?` | Only answer with the outcome you actually saw. An answer alone cannot prove a ranked win. |
| `Leave set (counts as a loss)` | Finish a ranked set if you want to avoid losing by leaving. |
| `Leave this ranked set? Leaving a ranked set counts as losing it.` | Finish a ranked set if you want to avoid losing by leaving. |
| `Leave this casual set? Completed games keep their results. No set penalty or rating change.` | Leave only if you intend to end this casual set. |
| `Result sent; waiting for your opponent's report...` | Leave the launcher connected until the other report arrives or the lobby ends the wait. |
| `Result sent (the games went out of sync on {frames} frames); waiting for the lobby...` | Wait for the decision and record the mismatch count. |
| `the two games went out of sync` | Stop rated play. Compare builds and report the stage, fighters and both CPU models. |
| `the reports disagreed` | Check the final lobby decision. Report a repeat with the two outcomes. |
| `both players left` | Reconnect before starting another game. |
| `a player left` | Wait for the lobby to apply the result. |
| `repeated early quits` | Finish the next match. Repeated exits can be forfeits. |
| `played again: a player was away` | Stay connected for the restart. |
| `the lobby server restarted` | Sign in again and check whether the set still exists. |
| `Match decided by forfeit` | Check the reason. Leaving or repeated failures can award a match to the other side. |
| `Result decided by the games' state` | The lobby compared evidence from both games. Check the recorded winner. |
| `Training fight over -- nothing is counted` | Use a regular casual match for a recorded result. |

## Problem report uploads

| Message or code | What to do |
|---|---|
| `unsupported` | Use local saving if reports are unavailable. |
| `reports_off` | Keep a local copy until the service is ready. |
| `report_bad` | Create a fresh report with the launcher and keep it unmodified. |
| `report_full` | Keep the report privately and try another day. |
| `this server takes no problem reports` | Save the report privately. The service is unavailable here. |
| `one report at a time` | Wait for the current upload to end before starting another. |
| `sha256: 64 lowercase hex digits` | Make a new report with this launcher. Keep the original archive format. |
| `report_begin first` | Make a new report with this launcher. Keep the original archive format. |
| `cannot reach the server ({…})` | Check connectivity and try later. |
| `secure connection failed ({…})` | Check the system clock and official lobby settings. Do not bypass security. |
| `the server did not answer` | Save the report locally and try later. |
| `the connection broke ({…})` | Check network stability and retry once. |
| `the server closed the connection` | Keep a local copy and wait before retrying. |
| `this server does not take problem reports` | Save the report privately. |
| `the report is {…} bytes, the server takes {…}` | Create a smaller report or save it locally. |
| `the server did not start the report` | Keep your local copy. Check the service before retrying. |
| `the connection broke while sending ({…})` | Wait for a stable connection and try once more. |
| `the server did not confirm the report` | Delivery is uncertain. Avoid duplicate uploads. |
| `a report is at most {…} MB` | Keep a local copy if a smaller report is unavailable. |
| `the server is taking other reports; try again in a minute` | Wait for a free upload slot. |
| `enough reports from this PC for today; save it instead and send it later` | Keep your copy private until the limit resets. |
| `the server has taken all reports it can today; save it instead` | Wait until the daily limit resets. |
| `the report arrived damaged; try again` | Regenerate the report and retry over a stable link. |
| `this is not a report zip of the expected layout` | Use the launcher's own report feature. Avoid repacking it. |
| `the server could not store the report; save it instead` | Keep your copy private. Retry when storage is available. |

## Optional components and diagnostic messages

| Message or code | What to do |
|---|---|
| `Cannot start the lobby server: {error}` | Local hosting may be unavailable in a player package. Use the configured online service when available. |
| `Hosting failed: {message}` | Local hosting may be unavailable in a player package. Use the configured online service when available. |
| `Cannot load the chat filter. Check T5L_CHAT_FILTER_PATH.` | This concerns the server operator. Use the configured lobby and report the warning privately. |
| `This release has no chat filter list` | The optional host lacks a word filter. Mute or block abusive players and report abuse privately. |
| `The lobby server stopped (exit code {code}); see its log in {folder}.` | Local hosting may be unavailable in a player package. Use the configured online service when available. |
| `not the announcer's sound bank` | These optional audio files were not recognized. Restore the release files without mixing games. |
| `the sound bank is cut off` | These optional audio files were not recognized. Restore the release files without mixing games. |
| `the sample has no record` | These optional audio files were not recognized. Restore the release files without mixing games. |
| `the sample is cut off` | These optional audio files were not recognized. Restore the release files without mixing games. |
| `not the line this launcher knows (another release of the game?)` | These optional audio files were not recognized. Restore the release files without mixing games. |
| `the pipe is closed (error {…})` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `the pipe is closed` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `no answer from Discord` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `the socket is closed` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `frame too large` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `not JSON` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `Discord closed the connection: {…}` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `Discord refused the handshake: {…}` | Discord status failed. Restart Discord if you want status sharing. Online play does not require this integration. |
| `a packed picture is cut off` | Optional artwork could not be read. Check your local build. Do not import another game's assets. |
| `no such fighter` | Optional artwork could not be read. Check your local build. Do not import another game's assets. |
| `the render is not a picture` | Optional artwork could not be read. Check your local build. Do not import another game's assets. |
| `the render has another size or format (another version of the game?)` | Optional artwork could not be read. Check your local build. Do not import another game's assets. |
| `the game is not unpacked yet (BUILD GAME)` | Optional artwork could not be read. Check your local build. Do not import another game's assets. |
| `this ticket was made with handover='port'` | Reopen the matching launcher and game together. Report repeated handover errors. |
| `duplicate UI field` | Reopen the matching launcher and game together. Report repeated handover errors. |
| `nonfinite UI value` | Reopen the matching launcher and game together. Report repeated handover errors. |
| `not the game's program` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the game's data table is not in its program` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the layout's entry is not one` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the game's data file is too short` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the layout does not match its checksum` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the layout does not inflate` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the layout has the wrong size` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `a pack is cut off` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `a pack has no table` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `a pack's part is cut off` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the layout has no textures` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `not the online lobby's layout` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `the layout has too few textures` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `texture {…} is not one` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `texture {…} is not a rank plate` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `not a PNG` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `not an RGBA PNG` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |
| `a filtered PNG` | A legacy artwork reader could not handle this data. Report the warning if visible. Do not add files from another game. |

## More connection and result details

| Message or code | What to do |
|---|---|
| `the lobby server closed the connection` | Wait a minute before signing in again. |
| `the connection to the lobby server was cut` | Check the network, then sign in again. |
| `peer_gone` | The game lost contact with the other PC. Check both connections. |
| `finished` | Check the winner and final result in the lobby. |
| `desync` | The two PCs disagreed on game state. Record the stage, fighters, builds and CPU models before another casual test. |
| `unproven` | The lobby lacked matching game evidence. Keep both launchers open until results arrive. |
| `dispute_repeat` | Repeated result disagreements may cost a match. Stop rated play and report the different outcomes. |
| `server_restart` | Reconnect after the restart and check set history. |
| `lag` | Check for slow PCs, high ping or unstable network traffic before retrying. |
| `no_connection` | Check UDP on both networks and try again later. |
| `early_quit_repeat` | Repeated early exits can cost games. Remain until the game ends. |
| `no_report_repeat` | Wait for result confirmation before closing the launcher. |
| `crash_repeat` | Diagnose crashes offline before resuming online play. |
| `disconnected` | Allow the launcher time to reconnect. Check the internet connection if it fails. |
| `timeout` | Wait for the service to respond or reconnect. Do not repeat account requests rapidly. |
| `connect_failed` | Check lobby availability and firewall settings. |
| `tls_mismatch` | Stop and verify the lobby with the project. Keep certificate checks enabled. |
| `not_connected` | Connect to this game's lobby first. |
| `bad_reply` | The server response was unexpected. Check for a compatible release. |
| `bad_request` | Reset the affected setting and retry with matching software. |
| `proto_mismatch` | Use a launcher supported by the lobby. |
| `version_mismatch` | Check the game and release, then rebuild locally. |
| `auth_failed` | Recheck your credentials privately. Avoid repeated guesses. |
| `name_taken` | Sign in as the account owner or choose another guest name. |
| `bad_name` | Choose a distinct nickname within the displayed limits. |
| `not_allowed` | Check whether your account or this server supports the action. |
| `not_found` | Refresh the list. The item may no longer exist. |
| `rate_limited` | Wait through the stated delay before trying again. |
| `server_full` | Wait until there is room. |
| `bad_state` | Finish your current activity before trying again. |
| `insecure` | Do not send a password. Use a verified secure lobby. |
| `private_unavailable` | Private messaging is disabled here. |
| `private_limit` | Review your private mute list. |
| `private_empty` | Enter the text of your private message. |
| `private_report_limit` | Choose one to five relevant lines for this report. |
| `private_receipt` | Reconnect and select only new, verifiable lines. |
| `report_size` | Save locally if the report exceeds the size limit. |
| `error` | Check the preceding message and test the game offline before retrying. |
| `invalid_result` | The game ended without a usable result. Leave the result files untouched and report repeated failures. |
| `no PS2 netplay build` | Complete the local build in this game's launcher. |
| `{name} is not online` | Ask your opponent to sign into the same game lobby. |
| `match cancelled: {…}` | Look up the reason above before starting another search. |
| `lobby connection lost: {…}` | Check internet access and sign in again. |
| `never connected` | Check UDP access for both game installations. |
| `ready_timeout` | Respond before the match prompt expires. |
| `opponent_left` | The other player left. Try a new match. |
| `organizer` | The tournament organizer decided this set. Check the bracket. |
| `set_restart` | Stay connected for the game to restart. |
| `expired` | The prompt timed out. Try when both players are ready. |
| `cancelled` | Return to the lobby. Check whether you can start a new search. |
| `withdrawn` | The challenge ended because a match started. |
| `nothing from the opponent's game; relay fallback granted` | Wait while the game tries the relay. |
| `nothing from the opponent's game; relay fallback refused` | Check UDP on both PCs. Start another casual match after the current one ends. |
| `your PC ran its last match at {…} fps` | Close heavy programs and try another full casual match. |
| `your opponent's PC ran its last match at {…} fps` | Ask the other player to check their frame rate offline. |
| `{…}'s PC ran its last match at {…} fps` | The slower PC should try a lower rendering resolution. |
