# MKWRecompMP changelog

What changed in each release, newest first. Up to 2.0.2 the mod was called MKWMP.

## 2.0.21-rc.1 — 2026-12-23

- **Test version, Alpha channel only** (a GitHub prerelease, never Latest): servers keep their minimum, so test it in friend rooms where everyone has 2.0.21-rc.1; with a 2.0.19 or 2.0.20 player in the race the two may pick the next race differently.
- **Intermissions are back online; mixed Classic VS is off** (players' request in #mario-kart-world, the user's decision of 2026-12-23). Every race after a lobby's first is the game's own again: the road to the course voted for. Classic VS stays forced off online (also Classic Grand Prix). The 2.0.19 rule (2 races in 3 on a course) stays for a test with `MKWMP_MIXED_CLASSIC=1`, which replaces `MKWMP_NO_MIXED_CLASSIC`; every player of the lobby must set it.
- **Course vote: Random is a course of its own again, for 3 laps** (games 1.8.0 and 1.9.0, online, as the host). In 1.0.0 the fourth option, Random, is drawn without the pull towards the other three (0x2469800 with its third argument 1): a far course, raced for 3 laps. 1.8.0 and 1.9.0 then roll 0..3 and copy that option's 12 bytes over Random (1.9.0 0x2467ecc..0x2467f20, 1.8.0 0x2436b6c..0x2436bc0; read in the three builds), so 3 times in 4 Random was one of the three shown, mostly an intermission. The copy is a direct call, which the plugin API cannot hook; so the host, when its SendVoteElection draw has a Random whose 12 bytes equal another option's, clears the slots and draws and sends again (as for an empty option; SendVoteElection is several steps before the vote opens), up to 8 times (`COURSEVOTE_RANDOM_TRIES`): about 9 votes in 10 get the game's own Random. A new host that draws inside the vote itself (the guests already waiting) does not draw again. Only the host needs this version. Logged as "course vote: Random was option N's course ...". Not proven live yet: that guests keep the last of several full sets, and that a far Random gives 3 laps on 1.9.0.
- **Course vote: the host's first draw leaves out what the game leaves out** (the last 24 raced courses and the neighbours of the last 7 destinations), as before 2.0.19. A draw that left an option empty is still done again with the newest 8 races and the newest destination, then one.

## 2.0.20 — 2026-12-21

- **Mod: the online menu shows the server's VR** (game 1.9.0; `MKWMP_NO_VR_SYNC=1` turns it off). The menu shows 3000 + floor(rating × coefficient × 3) from the save. The game copies the server's ratings into the save on the way in but leaves the coefficient alone, and most saves held 0, so the menu read 3000 for everyone. After the online menu scene's update (slot 0x3579f68, 0x1d41760), once per server answer for each mode, the mod writes that mode's pair {server rating, 1.0} through the game's own writer 0x2456820, as after a race. Online only, 34 guard words. Proven on DIABLO: 7370 / 7500 / 7500 (rating 1456.669; battle and knockout with no vr.db row show 1500). Not a breaking change: older mods still play.
- **Server: lobbies show the server's VR, not each game's own** (93229004, npln b9cef4c). Each game writes its local rating into its PlayerStatic, and every game in the lobby reads the VR it shows from there. The lobby now replaces `rating_point_raw_value` and `rating_point_coefficient` of a member's own PlayerStatic with its vr.db rating for the lobby's scope and 1.0, in the float kind the game wrote.
- **Server: vr.db's `vr` column is the VR the game shows**, 3000 + floor(3 × rating) (`vr::shown`); opening an older file rewrites each row's `vr` once (the rating is unchanged). Each profile read is logged with no user name ("vr: profile read"). Profile answers keep their doubles (cea3da78's kind-4 floats made every menu read 4500 and were rolled back in f351c3b9).
- **Server (npln 4c62d9c, 887b69b, 1e9cb33)**: a name that is not the account's gamertag is kicked at once on single-player seats (`[lobby] spoof_kick`, default true; split-screen seats are only logged). The lobby and Nex watch for flooding players (`[lobby] flood = "watch"` by default: logs only; "enforce" kicks); a flood whose player quit ends at the 60 s sweep.

## 2.0.19 — 2026-12-19

The same mod as 2.0.19-rc.1 (Alpha), released as stable.

- **Mixed Classic VS online: about 2 races in 3 on a course, 1 in 3 an intermission** (games 1.8.0 and 1.9.0; `MKWMP_NO_MIXED_CLASSIC=1` turns it off). From 2.0.15 to 2.0.18 every race after a lobby's first was a road between two courses. When the game adds a race's course c to its list of raced courses (g + 0x1f8; a new entry is seen by the list's head and count, so the same course twice counts too), the next race is an intermission when MurmurHash3's fmix32(c) % 3 == 0, else a course, and the mod sets mkw-recomp's `MKW_CLASSIC_VS` to match while race c is run (the runtime rewrites the game's roads live for later races). Every player of a race decides from the same course, a joiner from the race it joined. The split is fixed per course (a course is always followed by the same kind), about 1 in 3 over many courses. The list as it was when going online decides nothing; the switch is off until the first race here. A set that does not take is asked again every 5 s, with a warning in the log after 3 tries; leaving online turns `MKW_CLASSIC_VS` off again if the mod asked for it on (also while that set is queued), and nothing is set after it. Classic Grand Prix stays off online. **Breaks older mods**: every player of a lobby must run the same rule, so servers should set `[seats] min_mod_version = "2.0.19"`. Not proven live yet: that the runtime's live scan reaches the copies online VS reads (it was proven for Grand Prix), when the game adds the raced course, and whether each game or only the host resolves the road. The mod logs each decision ("hacks: race on ..."), the runtime each scan ("classic: ... vs on for future races: N places").
- **Course vote**: every draw of the host leaves out only the newest 8 races (`COURSEVOTE_KEEP_RACED`), not 24: with 2 races in 3 on courses, 24 left too few of the 30 for four options (2.0.8 to 2.0.14). The four option slots' courses are cleared before the host's draw (and put back on a guest), so a slot the draw gives no course shows empty and is drawn again instead of keeping last vote's course.
- **No Discord invitation by itself**: the popup that asked players to join the Discord server the first time they went online is gone (signing in already needs Discord). The page stays in Options › Infinity and Online › Infinity; the `community_invite` setting is no longer read or written.

## 2.0.18 — 2026-12-19

- **Time-trial records and ghosts on our own servers (npln 6149aa8)**: each server keeps its own TimeAttack leaderboards and one ghost per player per course (`records.db` and `ghosts/`, beside `vr.db`). A time replaces a player's record, and a ghost the stored one, only when it is strictly faster. Players write only their own documents and commit only their own uploads. Classification (top, around the player, friends), GetScore, UpdateHolder, GetDocument, CommitDocuments (one WriteResult per write: an empty answer crashed the game), IssueUploadUri and IssueAttachmentUri are answered by the game's rules (`rust/rules/src/records.rs`).
- **The ghost port, TCP 8908** (HTTPS with the lobby's certificate, `rust/mkwmp/src/ghosts.rs`): the upload and download links; whole or resumable PUT (308 + Range), GET, 4 MiB per ghost, links expire after 30 (upload) and 15 (download) minutes. `MKWMP_UGC_PORT` moves it (0 = none), `MKWMP_UGC_HOST` names it in the links. `MKWMP_TRACE_UGC=1` logs every leaderboard and ugcstore call in full, for local tests only (the bodies hold player names). The deploy script, README and HOSTING.md open 8908.
- **No forced update with every release**: the server no longer calls `seat::modver::deny_mods_older_than_server` (Alex: updates are required only for breaking changes). The minimum is `[seats] min_mod_version` alone (the official server: 2.0.17), raised when a release breaks older mods; `latest_mod_url` still forces the newest release where it is set.
- **Mod**: unchanged apart from a comment; it already sends the game's HTTPS to the server's explicit port and checks the certificate against the server's CA.

## 2.0.17 — 2026-12-18

- **Server (npln 13b7890)**: `[identity] also_issuer` lists more names the Identity Provider may sign tokens under, so a seat takes tokens issued as https://id.infinitymp.dev while `[identity] url` stays https://id.anarqz.dev (the first step of moving the provider to id.infinitymp.dev). Nothing changes until it is set.
- **Mod**: unchanged from 2.0.16. The mod has no built-in Identity Provider: it uses the one the server names, and keeps accounts saved under https://id.anarqz.dev when that becomes https://id.infinitymp.dev (npln a566c7b, since 2.0.16).

## 2.0.16 — 2026-12-17

- **The official server is https://mkwrecompmp.infinitymp.dev** (Infinity moves to infinitymp.dev). A `server` setting, or a saved account's, that names one of its old addresses (http://216.238.102.237:7000, https://mkwrecompmp.anarqz.dev, the retired https://mkw.anarqz.dev) is moved to it once, at start; the gamertags and PINs kept for the official server stay under the same key, so nobody is signed out. The old addresses keep working for older versions: the seat takes identity tokens for all of them (`[identity] also_accept`). `NPLN_RETIRED_SERVER` is a list now, separated by ',', the oldest first (npln).
- **The default server directory is https://beholder.infinitymp.dev** (the same Beholder as beholder.anarqz.dev, which stays up). A directory the player typed in is kept. The deploy script, the Docker image and HOSTING.md list community servers there too.
- **The server list keeps the official server**: a Beholder listing that still announces an old address (the official server announces https://mkwrecompmp.anarqz.dev for now) is the server in use, and choosing it keeps the new address (npln servers.c).
- **License: GNU AGPL, version 3 or later** (`AGPL-3.0-or-later`; up to 2.0.15 GPL-3.0-or-later, which those releases keep). NobodyPlaysLonelyNow, the mod core and the server engine MKWRecompMP is built on, moved to the AGPL with additional terms (npln 5afdc87, `npln/ADDITIONAL-TERMS.md`). Options › About shows its attribution line ("Built on NobodyPlaysLonelyNow by anarqz, https://github.com/InfinityMP/NobodyPlaysLonelyNow", as it is in every language, the row opening its page), its license, and MKWRecompMP's own license and source link; the PS5 build shows the same page. The server prints the line at start and with `--version`. MKWRecompMP's sources carry an `SPDX-License-Identifier: AGPL-3.0-or-later` line; the Cargo workspace and the server image say `AGPL-3.0-or-later`.
- **Server (npln c58c153, from f743dc2)**: main's lobby commits a1b9f36 (rooms by list, message receipts), 7d6d3e6, 2ba9747 (live list kinds and words) and 9777634 (ranked groups, search timeouts, rounds); network-game-id's lobby hooks (off by default, not used by MKW); the official server's old addresses as a list (099e63d); the shared accounts file reads https://id.infinitymp.dev as https://id.anarqz.dev (a566c7b); the license (5afdc87, and the server's credit line at start and with `--version`); `server --version` names MKWRecompMP server and its version first (c58c153).
- **Unchanged**: the Identity Provider stays https://id.anarqz.dev, the issuer its tokens name and the address the mod keeps accounts under; the lobby address comes from the seat as before.

## 2.0.15 — 2026-12-16

- **Classic VS and Classic Grand Prix are off online** (the mod had them on for everyone since 2.0.8): on, they broke online play, with lobbies stuck on the same 3 tracks. The intermissions (the roads between the courses) move the lobby around the world map and bring new courses into the vote; Classic VS puts the course itself in each one's place. Only the 30 courses were left in the vote, and after about eight races the game's own rule against recent courses left 0 to 4 of them for four options. Going online now turns both off in mkw-recomp's Hacks tab, and off again when one is switched on while online. 2.0.14's change to the game's rule never ran (it compared a course's id with an area's) and is gone from the normal draw.
- **Course vote: frozen votes** (games 1.9.0 and 1.8.0; `MKWMP_NO_COURSE_VOTE=1` turns it off): the other games wait until all four options are there, the host does not. A game that became the host after its own `SendVoteElection` never sent any, so the lobby stood still. A host that finds itself in the vote without options, and did not draw for it, now waits 3 s, then draws and sends them; a draw that leaves an option empty is done again with fewer recent courses left out. Read in the code and in line with the server's log; not yet seen at work in a lobby. The mod logs it ("course vote: this game became the host of a vote without options").
- **Mod update with `game_dir`** (PilaScat, #42): when `mkw.ini`'s `game_dir` keeps the game's folder apart from `mkw(.exe)`, the updater finds both. Its backup names the runtime's folder, so a rollback or an interrupted update works too; an update that also replaces mkw-recomp is refused up front when the two folders are on different drives.

## 2.0.14 — 2026-12-15

- **Course vote: no repeats, now online** (games 1.9.0 and 1.8.0; `MKWMP_NO_COURSE_VOTE=1` turns it off): 2.0.13 cut the game's lists of recent races in the node `VoteCourse`, which draws the options only outside a session. Online the mesh host draws them in `SendVoteElection`; the cut (the last 16 races, the current place) now happens there.

## 2.0.13 — 2026-12-15

- **Course vote: no repeats** (games 1.9.0 and 1.8.0; off on 1.0.0, `MKWMP_NO_COURSE_VOTE=1` turns it off): the mesh host's game leaves out of the four options the last 24 raced courses and every neighbour of the last 7 destinations. With Classic VS (always on online since 2.0.8) that left 0 to 3 of the 30 courses, and lobbies repeated the same few. While the host draws, the mod now cuts the game's two lists to the last 16 races and the current place, then puts them back. Only the host's lists count, so it works in lobbies with mixed versions while the host has it. The options are logged (course ids) from a worker thread.
- **Server (npln 0565753)**: logins survive a server restart; a player whose seat ended leaves the lobby at once unless they hold another, and the log says why a seat ended; `GET /seat/v1/lobbies` lists the live lobbies with their kind and course for a status page.
## 2.0.12 — 2026-12-15

- **Lobby (npln 18f5a47, the server live since 2.0.11's hotfixes)**: nobody waits for a lobby that lost half its players since the verdict or sat 180 s between races; each player's connection quality (round trips, message gaps, TURN relay) is logged per lobby member at assignments, late joins and verdicts, and when the mesh host leaves; `[lobby.policy] host_by_connection` (default false) gives a new matchmade lobby's host place to its steadiest connection.

- **Previous Races removed**: the mod no longer keeps your last races; the stored history (`races/races.json`) is deleted on first start.
- **Race end fallback** (games 1.9.0 and 1.8.0; off on 1.0.0, `MKWMP_NO_RACE_END=1` turns it off): a device takes the server's final result only when it saw every listed racer finish. Once the server's result is final, the mod accepts the server's list for the listed racers this device missed (never the local player, never a racer the list leaves out), and the game ranks them at its next frame. The race timer gets 100 s online. Race masks, the result list and the rule's state are logged (counts and masks) from a worker thread, never from the game's, including once per race whose result the game takes.
- **Referee: every racer is listed, so every game can take the result**: a game takes the final result only once it has ranked every racer of its race (humans and CPUs: `total_player_count` is that count), but the referee listed only the racers of the first request's `ussid_map` (2-5 entries in races of up to 24), so every device stayed in the race until its 70 s error (0xf6378925). Now a racer a report names is listed where the votes put it (no seat: no vote, no rating), and every final lists every other slot of the game's 24 last, by index (a game skips one that is not its racer). A result waits for the seats of the first map and for every racer who wrote the match's request (as many listed, each reported; a lobby member who is not racing writes none), and a race's result is final at the latest 60 s after its first listed racer. A later request seats its writer, or another racer once two writers agree, for listing and rating only; a seat claimed for two racers is nobody's. One log line per opened match and per final result, counts only.
- **Privacy text**: the Account page's last paragraph says the mod keeps no history of your races on the device (Previous Races is gone), in every language.

## 2.0.11 — 2026-12-15

- **Referee: a result is published only when it changed** (ff003788). Every report republished its result to every member, about p² updates each (383 per member at 22 players); the games stalled after the race, the host's `__gs/m` never went out, and every older member dropped about 65 s later (0xf6378925). Now 14-20 per member, no drops in big lobbies.
- **Lobby: `[lobby.policy] intermission_joins`** (npln 752afa4, default true): false seats newcomers of a filling lobby at the next race's start, never at the verdict or between races; a newcomer seated at the verdict was not taken in by the others, who dropped a minute later. Rooms are not affected. Also `late_join_spacing_secs` (npln 350fb1c, default 0) and `RUST_LOG=info,session_out=debug` diagnostics (npln 6efc527).
## 2.0.10 — 2026-12-14

- **Lobby sign-in hardened** (npln 4956d35, 56fed1e). A player is known only through a seat ticket: the lobby's tokens carry the ticket's name and only such a token names a player where tickets are required; a Gamesync token is never proof for a new sign-in; a connection's user comes from its own token, never from what it asks for. A signed-in client that names another player is banned (profile and address). Connections without a player get nothing but sign-in; a ticket needs a visible name. Messages reach only the sender's own sessions, lobby mates and friends; Room IDs and room cancels are for members only.
- **Referee**: results are the server's alone, and a member's mesh entry its own; a match's players are lobby members (at most 24, at most 8 open matches per lobby); a rating moves only with two or more reports. Tests: `rust/rules/tests/security.rs`.

## 2.0.9 — 2026-12-14

- **Only mods at or above a minimum get a seat** (npln ef2241c). The mod sends `modVersion` when it joins (`seatapi_set_mod_version`). The seat server refuses an older mod, or one that sends none (every mod up to 2.0.8), with 403 `UPDATE_REQUIRED`, and names the minimum as `minModVersion` in `GET /seat/v1/status`. The minimum is the highest of: the server's own release (`seat::modver::deny_mods_older_than_server`, always on in this server), `[seats] min_mod_version`, and `[seats] latest_mod_url` (GitHub's latest release, read every 10 minutes). Semver order: `-rc.N` sits below its release. `[seats] allow_dev_mods` lets `dev` builds in on test hosts. Seated players keep their seat.
- **Update to play online**: when the seat is refused with `UPDATE_REQUIRED`, the mod opens the drawer `update-required` over the game (at most once a minute). It shows why, then the update card with its Update button, and checks for the newest release if it doesn't know it yet.

## 2.0.8 — 2026-12-14

- **Classic Grand Prix and Classic VS on online** (`MKW_CLASSIC_GP`, `MKW_CLASSIC_VS`): two players who differ load different courses for the same race. Going online, and once a second while online, the mod turns an off switch on with `settings_set` (Hacks tab) and draws one blank overlay frame so the queued change applies; one try per switch per going online, logged. They stay on afterwards.
- **Lobby: a race takes newcomers only in its first 5 s** (npln 2b0f395): mid-race joins raised races with a mid-race disconnection from 18% to 34% on 2026-12-13. A later search waits, its seat kept, and is seated when the race ends. `[lobby.policy] join_at_start_secs` (npln 4f0747f): unset 5, 0 none, 900 the whole race.
- **Referee**: only the race's own players count; a place is published once more than half of the active players' reports agree, and published places never move; a pair the reporters split on goes in race-player index order; a seat's `ussid_map` is kept by index, so a split-screen seat keeps both players.
- **Friends** (npln 03ba81b): the long poll answers only a change to the player's own list; polls at least 5 s apart; a refused sign-in backs off 1 to 30 min.
- **Server image**: `server host --beholder/--region/--privacy`, `server.local.toml` merged into `server.toml` on every start (#38, Filippo Scatigna). Unraid: an app in Community Applications (#40).

## 2.0.7 — 2026-12-13

- **Sign in with Discord** (npln ad85b42 to 56c0d88). Options › Account is NPLN's shared Account page: Join with Discord (OAuth through the Identity Provider: the browser's `/link` page, a short code and a QR code for another device), Choose a gamertag (the Discord handle, editable), Our rules (the privacy policy in the runtime's drawer, the 18+ consent). The PIN is a hidden key; each device gets its own device key (`d.<8hex>.<32hex>`, MKWMP_PIN_MAX 48). Where the Identity Provider has Discord sign-in it is the only way in: no gamertag + PIN sign-in, and a gamertag made with a PIN lands on Link Discord (the Identity Provider's link mode, npln 5cfdc95) with Sign out. A Discord account that has a gamertag already offers Sign in as that one. An Identity Provider without Discord keeps the gamertag + PIN flow.
- **One Account page**: Options › Profile, Servers and Privacy are removed into it. A transparent banner (avatar, gamertag, server, players and delay), Privacy, Advanced, Sign out. Advanced: Official servers and Community servers (the Beholder's `official` flag; name, address, seats, latency; a press connects), Direct connection, Directory listing. The mod connects to the best official server by itself. The mod's own welcome is removed: a fresh install lands on Options › Account.
- **Discord avatars**: the player's own on the banner (`myAvatarUrl`), each Infinity friend's in the friends list. DISCORD_REQUIRED shows a translated message and a popup to #my-account.
- **One Infinity account for every game** (npln b9284e6): the shared account store `%APPDATA%\Infinity\accounts.dat` (DPAPI) / `~/.config/infinity/accounts.dat`.
- **Nextendo removed**: Infinity is the only provider; what the Nextendo provider left in the mod's data folder is removed once.
- **Lobby: late joins during a race** (npln 81f081f): where the game fills its lobbies, a search during a match is seated at once (the game tells the newcomer a race is on and seats it in the next one); only the vote and the loading after the 15 s window wait, until the next race starts. A match past 15 minutes takes nobody. Room IDs resolve across builds (npln 112fb23).
- **VR per player on the server**: the referee rates public races (Elo, raw 500 to 3500, shown ×3) and keeps them in `vr.db` (SQLite) beside the lobby's `server.toml`, `/var/lib/mkwmp/vr.db` in the shipped unit; profiles are read from it. Each seat may write only its own referee request and report, and every pair of players is decided by the reporters' majority (a split pair is a tie), so one device can't move the order or its VR.
- **Server image** on ghcr.io, `ghcr.io/infinitymp/mkwrecompmp-server` (amd64 and arm64, build provenance attestation), and a Linux aarch64 server build (#35, #36, #37: Sven Dawitz, Filippo Scatigna). The mod zip carries LICENSE, NOTICE.md and licenses/.
- Tests never open the player's browser (`MKWMP_NO_BROWSER`, `NPLN_NO_BROWSER`).

## 2.0.6 — 2026-12-12

- **Linux: Update installs at once while the game runs** (`mkwmp-updater.sh --live`, npln c2f7903). Before, the updater waited in the background for the game to exit, and where Steam started the game its reaper killed the updater along with it, with no word to the player. Each step of the swap is a rename, which Linux allows under a running program. The updater writes `result.txt`, and Options › About shows progress, then "Close the game and start it again" or the error. The mod notices at once if the updater dies without an answer.
- Players on 2.0.5 or older on Linux install 2.0.6 by hand once. Windows is unchanged.

## 2.0.5 — 2026-12-12

- **The lobby refuses Gamesync values nested past 32 levels** instead of recursing into them: on 2026-12-11 an unauthenticated WriteDocuments of 2.4 MB, nested about 2 300 levels deep, overflowed a worker's stack and took the official lobby down three times. WriteDocuments without a signed-in user, or larger than any the lobby would keep (2 MiB), is refused before it is read (npln cd46160).
- **TURN relays only to game peers**: on a server that advertises a public address, to public addresses on ports from 1024 and to the server's own; CreatePermission and ChannelBind to any other answer 403. A server with a private address (LAN) relays within its network as before.
- **Identity Provider: `[token] audiences`**, the only servers its tokens are for (npln 12d4d43). Unset, as before.
- The mod is 2.0.4's but for its version.

## 2.0.4 — 2026-12-11

- **The privacy policies name no mod and no game**: Infinity's, the server's built-in one and the setup script's template. The server calls itself MKWRecompMP.
- **A new privacy policy is asked about again.** The mod checks at each start whether the server's policy is still the one accepted on this device, and after a seat refused for it; when it is not, the pages ask for the consent again. The consent can be given in a game that went online already.
- **Update in the start screen restarts it** (Windows): after the install, the mod closes mkw-recomp's start screen as its X does, and the updater (`--relaunch`) opens it again once the process has ended. Nothing is started when the window is already gone or does not close within 60 seconds.

## 2.0.3 — 2026-12-11

- **MKWMP is now MKWRecompMP**, the online mod for mkw-recomp: in mkw-recomp's Mods page, in the mod's pages in every language, in the updater and in the reports. The mod's id and folder stay `mkwmp`, and so do the settings, the accounts and the release files.
- **The repository is InfinityMP/MKWRecompMP.** The update check, the updater, the bug form, the server's setup script and the docs use it; InfinityMP/mkwmp redirects there.
- **Network id `mkwrecompmp`.** The mod and the servers use it at the server directory and at Infinity. Both take the old one, `mkwmp`, for the same game: the server list and the friends are shared with older versions.
- Server: a player who waits for a race to end keeps the place in that lobby when another one opens. Before, the next search could move the player into the new lobby.

## 2.0.2 — 2026-12-10

- Server: a public lobby never closes to newcomers before it is full. In 2.0.1, three players who could not connect after
  the lobby's first player had left closed it, and the next search opened another lobby.
- Server: the relay no longer pads the packets it sends to players (UDP does not need it). It may help players whose
  network needs the relay; not confirmed in the game yet.

## 2.0.1 — 2026-12-10

- **Public matchmaking fills one lobby.** Players of the same mode and game version now meet in one lobby until it has 24; only then does another open. Before, a lobby took nobody between its start and the end of its first race, and never again once its first player had left, so ten players could sit in six lobbies. Someone who searches during a race waits for it to end and then joins. This is how the server works, with no setting: `capacity`, `maxu`, `rejoin` and `join_window_secs` in `[lobby.policy]` are ignored.

## 2.0.0 — 2026-12-10

- **One gamertag for every Infinity game.** The official server no longer keeps accounts itself: the gamertag, PIN, friends and consent live at Infinity, an account service shared with StarFoxMP. The mod learns it from the server it plays on, when one is chosen and at every start, so an update from 1.9.x needs no new setup. A self-hosted server keeps its own accounts unless its `[identity]` section names such a service. Where the mod asks for a provider, MKWMP's is now called Infinity.
- **Accounts start fresh.** Nothing was copied from the old registry: friends have to be added again. The mod registers the saved gamertag and PIN again by itself the first time it signs in, unless someone else took the name.
- **Friends show their game.** The friends page and the notifications name the game a friend plays. Moving to another game is news once.
- **Shared engine.** The server and the mod's online core now come from [NobodyPlaysLonelyNow](https://github.com/InfinityMP/NobodyPlaysLonelyNow), a git submodule (`npln`). Clone with `--recurse-submodules`.
- **Network check in the log.** `mkwmp.log` says what the game's own NAT check sent and got back, and a toast says so when nothing came back at all. Issue #46.

## 1.9.3 — 2026-12-09

- **The mod's Update says at once why it did not install.** Before, "Updating to MKWMP …" could stay for ten minutes and then the old version came back, whenever the updater ended without writing its result. Now the mod checks the game (mkw.exe two folders above the mod) and a writable game folder before it starts the updater, watches the updater's process on Windows and tells at once when it ends without an answer (from its exit code; one that is gone from the mod's folder or stops at once points to Windows Security or an antivirus), and the updater writes its result into the mod's folder when it cannot use the game's. Every refusal or failure ends with the way by hand: the release's mkwmp-mod zip, imported in the Mods page.

## 1.9.2 — 2026-12-09

- **mkw-recomp 0.1.24: no crash going online.** From 0.1.24 the game's code may only write into the game's own memory (every store also sets a page mark, and the marks cover the game's memory alone). Online, the mod handed the game its own errno (the mod's memory), and the game's `clock_gettime` stored EAGAIN there at once, crashing the game (ACCESS_VIOLATION in mkwgame.dll). The mod now shares the game's own errno, and the buffers the game writes into (gRPC's timed waits, Nextendo's friend list copy) are on the game thread's own stack. Works on every mkw-recomp from 0.1.20 on; tested on 0.1.24.

## 1.9.1 — 2026-12-07

- **Both game versions.** MKWMP supports Mario Kart World 1.8.0 and 1.9.0; MKWMP servers keep each version in its own lobbies, friend rooms and Room IDs.
- **Nextendo's "game version mismatch".** When Nextendo Network refuses the game's version (grpc-status 9 on matchmaking or Room IDs; the game only shows 2321-3072), a toast says so once per run, naming the running version and pointing to MKWMP servers. Issues #36, #44.
- **Linux follows redirects.** The mod's HTTP on Linux (libcurl) now follows redirects like WinHTTP does on Windows: at most 10, never from https to http. The update check of older installs asks anarqz/mkwmp, which GitHub redirects to InfinityMP/mkwmp.
## 1.9.0 — 2026-12-07

- **The official MKWMP server is back** at http://216.238.102.237:7000 (no domain name). A player whose `server` setting, or a saved account's, still names the retired https://mkw.anarqz.dev is moved to the new address once, at start; the account keeps its key, so the PIN signed in there stays signed in.
- **MKWMP servers are the default provider.** A player who never chose plays on MKWMP servers; Nextendo Network only when chosen in Options › Servers.
- **The repository is InfinityMP/mkwmp.** The update check, the updater, the bug form and the docs use it; anarqz/mkwmp redirects there.
- **Beholder v2.** The mod lists servers from `GET /v2/mkwmp/listings` of InfinityMP/beholder and falls back to `/beholder/v1/servers` when a beholder answers 404; the seat server announces with `POST /v2/mkwmp/announce` and falls back to v1 the same way.

## 1.8.0 — 2026-12-03

- **Mario Kart World 1.9.0.** The mod runs on game 1.9.0 (mkw-recomp 0.1.22) as well as 1.8.0: every address the mod uses was ported to 1.9.0's code and is checked against the running game before anything is hooked. A matchmade race between two 1.9.0 games on an MKWMP server ran from matchmaking to the final result. Each version plays only with its own: 1.9.0 changed the courses' collision and layouts, so mixed races cannot work. On Nextendo Network the mod tells the server which version you run.
- **Any mkw-recomp from 0.1.20 on.** The mod no longer refuses a newer mkw-recomp release: what it uses is read from the runtime itself.
- **Servers keep game versions apart.** The server recognises each player's game version from the game's own matchmaking data (1.8.0 and 1.9.0 today; a newer one gets a pool of its own until it is named), for matchmaking, friend rooms and Room IDs. Self-hosted servers need this version for 1.9.0 players.
- **"Your PC can't keep up" in online races.** When a race runs slower than real time for 10 seconds, a toast says so (once per race, at most every 5 minutes) and `mkwmp.log` notes it. Needs mkw-recomp 0.1.22.
- **Options › Support**: Found a Bug? (a zip with everything a report needs, private details removed, and the bug form filled in), Debug Mode and the Performance log, as the old launcher had them.
- **Offline play is the game's alone.** Nothing of the mod runs in the game's code until you choose Online Play: crash records and every hook wait for it.

## 1.7.2 — 2026-12-02

- **No more freeze the first time a new area loads (Windows).** The mod's crash reporter looked at every memory fault of the game before mkw-recomp did, and mkw-recomp uses such faults to load the game's memory as it is first touched. For each one the reporter asked Windows about the memory, and those questions waited on the same lock mkw-recomp holds while it loads. A new area loading is thousands of faults at once: offline too, a freeze of up to a third of a second once per boot, at the first item boxes of a race among 20 karts. The reporter now answers these by itself; real crashes are still recorded.
- **What's New in the mod's options.** Mods › MKWMP › Options › What's New shows this changelog: a card per release, newest first, with its highlights and the version you run marked. Press a card for its full notes.

## 1.7.1 — 2026-12-02

- **No more freezes online.** The mod wrote `mkwmp.log`, and copied each line into mkw-recomp's log, on the thread that logged, and online many lines are logged on the game's own threads (a socket call, a new player's first packet). A write that waited on the drive held the game for 0.3 to 1.8 s: freezes when players joined, when a match was set up and at the start line, and sometimes a disconnect after them. Both are now written by a thread of the log's own; a game thread only copies its line.
- **Fewer connection errors.** A failed send or receive on the game's UDP sockets reached the game as a broken socket for every error but "nothing to read", so a short network hiccup could end the session with a communication error. Only a wrong call (not a socket, a bad buffer) is reported as broken now; anything else is "try again". Socket data also goes through memory of the mod's own before the game's buffer.
- **Better bug reports.** Online, `mkwmp.log` names every mod call that holds the game 50 ms or more (with how much of it was logging), every packet to and from Nextendo's matchmaking port, and each socket error with its own number.
## 1.7.0 — 2026-12-01

- **The mod and the server only.** The MKWMP launcher, retired in 1.6.5, is no longer built or released: a release is `mkwmp-mod-<version>.zip` (for mkw-recomp's `mods` folder) and `mkwmp-server-<version>.zip`, with the signed `SHA256SUMS`. The project's website is gone too; the guides are in the repository ([docs/MKW-RECOMP.md](https://github.com/anarqz/mkwmp/blob/main/docs/MKW-RECOMP.md), [docs/HOSTING.md](https://github.com/anarqz/mkwmp/blob/main/docs/HOSTING.md)). The server's one-line setup moved: `curl -fsSL https://raw.githubusercontent.com/anarqz/mkwmp/main/deploy/deploy-mkwmp-server.sh | sudo bash`.
- **Room IDs with letters on Nextendo Network.** mkw-recomp's new interface opened every Room ID as its number pad, which cannot type Nextendo's IDs ("Y5H0Q1"). On Nextendo the mod now opens its keyboard with letters, and sends the ID in capitals. MKWMP servers keep the number pad.
- **Updates with nothing to close.** Update in Options › About, pressed on mkw-recomp's start screen, waited for you to close the whole app. On Windows it now downloads, verifies and installs the new version at once, says so ("MKWMP 1.7.0 is installed"), and your next Play runs it. From the game it still closes and restarts the game by itself.
- **Paste.** mkw-recomp's keyboard has no paste: on Windows the friend code, server address and PIN fields have a Paste button.
- **Nextendo Network is the default network.** A player who has not chosen one plays on Nextendo Network (link your account in Options › Profile). A mod that already keeps an MKWMP PIN stays on MKWMP; Options › Servers switches at any time.

## 1.6.5 — 2026-12-01

- **MKWMP now lives inside mkw-recomp.** The launcher's interface was merged into mkw-recomp itself (0.1.21: the new controller-first start screen and in-game menu), so the MKWMP launcher is no longer needed. From this version it no longer starts the game: it opens on a card that explains the move, links the guide, mkw-recomp's download and the mod's download, and shows your gamertag and PIN (with the game folder it set up) so you can bring them along. It also stops starting with Windows.
- **The MKWMP mod is its own download.** Each release now has `mkwmp-mod-<version>.zip`: extract it into mkw-recomp's `mods` folder (or use Mods › Installed › Import zip), turn on the new interface (Settings › General › Interface › New), and sign in with your gamertag and PIN. Step by step: [docs/MKW-RECOMP.md](https://github.com/anarqz/mkwmp/blob/main/docs/MKW-RECOMP.md).
- **The mod runs on mkw-recomp 0.1.21**, the official release, as well as on 0.1.20.

## 1.6.5-rc.1 — 2026-12-01

- **Test version, Alpha channel only.**
- **MKWMP now lives inside mkw-recomp.** The launcher's interface was merged into mkw-recomp itself (0.1.21: the new controller-first start screen and in-game menu), so the MKWMP launcher is no longer needed. From this version it no longer starts the game: it opens on a card that explains the move, links the guide, mkw-recomp's download and the mod's download, and shows your gamertag and PIN (with the game folder it set up) so you can bring them along. It also stops starting with Windows.
- **The MKWMP mod is its own download.** Each release now has `mkwmp-mod-<version>.zip`: extract it into mkw-recomp's `mods` folder (or use Mods › Installed › Import zip), turn on the new interface (Settings › General › Interface › New), and sign in with your gamertag and PIN. Step by step: [docs/MKW-RECOMP.md](https://github.com/anarqz/mkwmp/blob/main/docs/MKW-RECOMP.md).
- **The mod runs on mkw-recomp 0.1.21**, the official release, as well as on 0.1.20.

## 1.6.4 — 2026-11-29

- **mkw-recomp 0.1.20-mkwmp.** MKWMP's build of mkw-recomp 0.1.20; the launcher updates your install in place (same game, nothing to set up again). With game 1.8.0 at 1440, Windows no longer runs out of memory after 10 to 40 minutes; 2-player split screen renders at the resolution you chose instead of 2.37 times its pixels; fewer black scenes under the HUD and frozen menus on graphics cards with little memory; DLSS fixes on 1.8.0 and on screens wider than 16:9.
- **Racing wheels.** mkw-recomp 0.1.20 steers with a racing wheel, its pedals and paddles, with force feedback. Its settings are in Settings › Controls: Steer with the wheel, Wheel rotation, Steering lock, dead zone and linearity, the accelerator and brake thresholds, Partial throttle, what the paddles and the clutch do, and force feedback with each effect's strength. The pedals, paddles and wheel buttons are calibrated in the game's own menu (Controls tab) with the wheel connected.
- **Report a bug on mkw-recomp's start screen opens MKWMP's bug form.** Its Report a bug buttons opened a missing page on MKWMP's build of mkw-recomp; a known problem's link opens mkw-recomp's issue.
- **Bug reports in Debug mode keep the start of the game's log.** Debug mode's packet and call dumps now go to mkwmp.log only, so logs/mkw.log keeps the controller and graphics card lines from the start of the session (#26).

## 1.6.3 — 2026-11-28

- **The launcher starts again on PCs where 1.6.2 closed at once.** On a PC with a Wine registry key or setting (often left by another program), 1.6.2 closed as soon as it started, and the updater put 1.6.1 back. 1.6.3 starts there, with 1.6.2's full frame rate fix.
- **No empty Wine registry key left behind.** On Windows, the launcher no longer leaves an empty key for mkw.exe under Wine's settings.

## 1.6.2 — 2026-11-28

- **Full frame rate on some Windows PCs.** A Windows PC with leftovers of Wine installed (a registry key or a setting left behind) was taken for Linux (Proton), and the launcher started the game with Proton's settings: about half its frame rate. Now only a real Wine or Proton counts.

## 1.6.1 — 2026-11-28

- **Nextendo private rooms.** Showing a private room's code on Nextendo closed the game at once; now the code shows.
- **Room codes on the in-game page.** When the game asks for a room code, MKWMP's page takes it: a centred number pad on MKWMP servers (their codes are digits), the launcher's keyboard with letters on Nextendo. On your controller, keyboard or mouse, in the dark and light themes.
- **mkw-recomp 0.1.19-mkwmp.** MKWMP's build of mkw-recomp 0.1.19; the launcher updates your install in place (same game, nothing to set up again). Its new settings are in Settings: Mute (Sound), Join left and right Joy-Con (Controls), Free textures between races (Advanced, for 8 GB graphics cards), and Vietnamese, Ukrainian, Indonesian, Arabic and Hindi as game and menu languages. The Logic rate setting is gone, as in mkw-recomp. Virtual core gate now says On when it is on: before, it said Off, and turning it "On" made the game crash at start.
- **60 FPS offline again.** With the mod, offline games could run at 40 FPS where mkw-recomp alone ran at 60; offline, the game now runs as it does without the mod.
- **The launcher comes back in front** when the game closes, instead of a flashing task bar button, and rests while its window is hidden behind the game.
- **Out of memory, said plainly.** When the game stops because Windows ran out of memory, the crash screen says so and how to turn on the page file. Bug reports always fit GitHub's 25 MB limit.
- **The right stick** always scrolls the pane in front on the in-game page.

## 1.6.1-rc.1 — 2026-11-28

- **Test version, Alpha channel only.**
- **Nextendo private rooms.** Showing a private room's code on Nextendo closed the game at once; now the code shows.
- **Room codes on the in-game page.** When the game asks for a room code, MKWMP's page takes it: a centred number pad on MKWMP servers (their codes are digits), the launcher's keyboard with letters on Nextendo. On your controller, keyboard or mouse, in the dark and light themes.
- **mkw-recomp 0.1.19-mkwmp.** MKWMP's build of mkw-recomp 0.1.19; the launcher updates your install in place (same game, nothing to set up again). Its new settings are in Settings: Mute (Sound), Join left and right Joy-Con (Controls), Free textures between races (Advanced, for 8 GB graphics cards), and Vietnamese, Ukrainian, Indonesian, Arabic and Hindi as game and menu languages. The Logic rate setting is gone, as in mkw-recomp. Virtual core gate now says On when it is on: before, it said Off, and turning it "On" made the game crash at start.
- **60 FPS offline again.** With the mod, offline games could run at 40 FPS where mkw-recomp alone ran at 60; offline, the game now runs as it does without the mod.
- **The launcher comes back in front** when the game closes, instead of a flashing task bar button, and rests while its window is hidden behind the game.
- **Out of memory, said plainly.** When the game stops because Windows ran out of memory, the crash screen says so and how to turn on the page file. Bug reports always fit GitHub's 25 MB limit.
- **The right stick** always scrolls the pane in front on the in-game page.

## 1.6.0 — 2026-11-28

- **Nextendo Network support is still experimental in MKWMP.**
- **The in-game page, in the launcher's look.** Shift+Tab, your pad shortcut, F1 or Esc opens MKWMP's page over the running game, which keeps running behind it: Game (the live picture, Back to the Game, Quit Game), Current Lobby, and mkw-recomp's settings (Screen, Graphics, Sound, Controls, General, Advanced) drawn like the launcher's Settings. A change does what mkw-recomp's own menu does. Notifications appear at the top right of the game.
- **Possible cheating, said at once.** During an online race MKWMP checks every player against the game's own limits: more Lightning than a race allows, a Lightning before it can appear, a speed far above the fastest legal one held for seconds. A clear case shows a notification in the game naming the player, marks them in Current Lobby and adds it to Copy Report, so you can report them on Discord. These checks are new: with Settings › Support › Debug mode on, your races help us confirm them.
- **Name changes, said at once.** A player who shows another name under the same Player ID during your online session is announced right away.
- **Current Lobby and Previous Races.** Current Lobby: the players in your lobby right now, every name each player ID used this session, and Report. Previous Races: only the last 5 races, each kept 48 hours on this PC, never sent anywhere.
- **Friends in the game.** The launcher's Friends panel opens over the game (Y): requests, presence, adding a friend with the on-screen keyboard, Current Lobby.
- **No cheating settings online.** Turbo, Freeze keys, Same randomness, input scripts and a logic rate other than 60 are turned off before you go online, and online play is refused if one comes on.
- **mkw-recomp 0.1.18-mkwmp.** MKWMP's build of mkw-recomp 0.1.18 adds what the in-game page needs; the launcher installs it (same game, nothing to set up again).
- **"Found a Bug?"** shows the steps first and opens the issue only from its Open an Issue button.
## 1.5.4 — 2026-11-27

- **Nextendo Network support is still experimental in MKWMP.**
- **Previous Races.** The friends panel and Settings › Profile list your online sessions: every race, every player, and each player's ID given by the server. A player who changed their name between races is flagged ("Used 3 names"), with every name and when it was used, and "Copy Report" prepares a report to send to Nextendo staff or your server's host. The history stays on this PC for 30 days and is never sent anywhere by itself.
- **Your Nextendo username everywhere.** On Nextendo, the launcher shows you by your Nextendo username and picture, the name other players see in races.

## 1.5.4-rc.1 — 2026-11-27

- **Test version, Alpha channel only.** Nextendo Network support is still experimental in MKWMP.
- **Previous Races.** The friends panel and Settings › Profile list your online sessions: every race, every player, and each player's ID given by the server. A player who changed their name between races is flagged ("Used 3 names"), with every name and when it was used, and "Copy Report" prepares a report to send to Nextendo staff or your server's host. The history stays on this PC for 30 days and is never sent anywhere by itself.
- **Your Nextendo username everywhere.** On Nextendo, the launcher shows you by your Nextendo username and picture, the name other players see in races.

## 1.5.3 — 2026-11-27

- **Nextendo Network support is still experimental in MKWMP.**
- **Players in lobbies on the Play card.** Home shows "In lobbies: N", the players racing right now on Nextendo (or seated on your MKWMP server).
- **Controllers in the overlay.** A Switch Pro Controller, Joy-Con or DualSense now drives the launcher over a running game too; the Home button goes back to the game, and the button hints show your controller's own buttons.
- **Debug mode** (Settings › Support). Records a detailed trace of the next games you start, for bug reports; PLAY asks each time whether to keep it on.

## 1.5.3-rc.1 — 2026-11-27

- **Test version, Alpha channel only.** Nextendo Network support is still experimental in MKWMP.
- **Players in lobbies on the Play card.** Home shows "In lobbies: N", the players racing right now on Nextendo (or seated on your MKWMP server).
- **Controllers in the overlay.** A Switch Pro Controller, Joy-Con or DualSense now drives the launcher over a running game too; the Home button goes back to the game like Xbox's Guide, and the button hints show your controller's own buttons (A/B/X/Y and +/− on Switch controllers, the shapes on PlayStation's).
- **Debug mode** (Settings › Support). Records a detailed trace of the next games you start, for bug reports; PLAY asks each time whether to keep it on.

## 1.5.2 — 2026-11-27

- **Nextendo Network support is still experimental in MKWMP.**
- **Real friend names inside the game on Nextendo**, instead of "Friend 1", "Friend 2"…
- **Nextendo profile pictures** for your friends and yourself in the friends panel, on Home and on your account card.
- **More controllers in the launcher.** A Switch Pro Controller, Joy-Con or DualSense that Windows does not show as an Xbox controller now works in the launcher too; the Checklist names the controller it found.

## 1.5.2-rc.1 — 2026-11-27

- **Test version, Alpha channel only.** Nextendo Network support is still experimental in MKWMP.
- **Real friend names inside the game on Nextendo.** Your Nextendo friends now show with their names in the game's friend list instead of "Friend 1", "Friend 2"…
- **Nextendo profile pictures.** Your friends' pictures and your own replace the letter circles in the friends panel, on Home and on your account card. Without a picture, the circle keeps the colour chosen on Nextendo.

## 1.5.1 — 2026-11-27

- **Nextendo Network support is still experimental in MKWMP.** Races work; friends inside the game, groups and ghosts are new and not fully tested yet. MKWMP servers remain available in Settings › Online.
- **Nextendo friends in the friends panel.** Your friend code with Copy, add a friend by their code, accept or decline requests, see who is online or playing, favorite, remove or block a friend, and add "Players you met" in recent races. Blocked players are in Settings › Nextendo.
- **Friend notifications on Nextendo.** "Is online", "is playing", "sent you a friend request", "accepted your request". Opening the launcher shows one summary instead of one per friend.
- **Your presence on Nextendo.** Friends see you online while the launcher is open and playing while the game runs (shown as an unofficial app). Settings › Nextendo › "Show Me Online to Friends" turns it off.
- **Friends inside the game on Nextendo.** Your Nextendo friends now appear in the game's friend list (as "Friend 1", "Friend 2"… for now), so their status, rooms and groups can work.
- **Ghosts on Nextendo.** Downloading and uploading time trial ghosts now has what it needs on PC.
- **Update channel.** Settings › Updates › Update Channel: Stable (finished versions) or Alpha (also test versions before they are released). Leaving Alpha offers "Return to Stable".

## 1.5.0 — 2026-11-27

- **Play online on Nextendo Network.** Sign in with your Nextendo account (or create one) and race online on Nextendo Network. You sign in on nextendo.network in your browser: your password never goes through MKWMP, and your Nextendo sign-in stays on this device, never sent to MKWMP servers.
- **Nextendo first.** The welcome now starts with "Play online with Nextendo Network": Sign in with Nextendo, Create a Nextendo Account, or Skip for Now. Home shows your Nextendo account, or a "Sign in with Nextendo to play online" button.
- **MKWMP servers are still there.** Settings › Online › "Use MKWMP Servers Instead" brings back the server list, seats, friends, voice and camera. If you already play on an MKWMP server, you stay on it, and Home invites you to try Nextendo.
- **On Nextendo**, voice, camera and MKWMP friends are not available: they are MKWMP-server features.

## 1.4.9 — 2026-11-25

- **Mods page, more of it is your mods.** Get Mods, From Link and From Zip share one line at the top, so the list starts right under them. "Installed" has chips to show All, On, Off, or the mods with an Update.
- **Update and Options on each mod's line.** A mod with a newer file on GameBanana has an Update button right on its line; a mod with options has an Options button. Turn All Off is Y in the bar at the bottom.
- **A mod opens beside the list.** Its switch, options and details slide in from the right over the list, which stays where you were; Y uninstalls it, B closes it. A mod you just installed opens there too.

## 1.4.8 — 2026-11-25

- **mkw-recomp's start screen is yours again.** Settings › General › "mkw-recomp start screen" is no longer locked on Skip. It is back to mkw-recomp's own default, Automatic, which shows the screen when you start mkw.exe yourself on a PC, and you can pick Always, Automatic or Skip. The launcher turns it back once (older launchers had kept it on Skip); after that it is your choice. Play from the launcher still goes straight into the game.
- **Home: four cards.** Play, Get Mods (the mod store, straight to GameBanana), Checklist (ready to play, or what is in the way, with the mkw-recomp download or the game's setup live on it) and What's New. The bar below has Mods again, your own mod list, with a dot when GameBanana has an update for one of your mods; the checklist moved from the bar to its card.
- **Mods page.** Get Mods, Install from a Link and Install from a File are now at the top, above your mods, and the page opens on Get Mods.
- **Get Mods page.** A Mods button takes you to your own mods (back to the list when you came from it), and the mature-pictures button is an eye: open when they are shown, crossed out when they are blurred.

## 1.4.7 — 2026-11-25

- **mkw-recomp 0.1.18 is required.** MKWMP now runs only on mkw-recomp 0.1.18: Play is refused on any earlier version, and the MKWMP mod turns itself off on one too, also when the game is started outside the launcher.
- **Your own mkw-recomp is updated too, where it is.** If you picked an mkw-recomp you installed yourself (0.1.15, 0.1.16 or 0.1.17), the launcher now updates it to 0.1.18 in that same folder, like the one it installs. Your game, its setup, saves, mods and settings stay, the game code does not need rebuilding, and the files it replaces are kept in .mkwmp-backup. Before, such an install stayed on 0.1.17 and said "your own build, one MKWMP supports".
- **The update is not optional.** When mkw-recomp is not 0.1.18, the launcher opens the update card by itself and runs it (only the download can wait). It asks again whenever the version goes wrong, also while it is open, and Play opens the update instead of the checklist. If mkw-recomp's own updater moves an install the launcher keeps to a release MKWMP does not know, the launcher puts 0.1.18 back in the same folder.
- **mkw-recomp's update check is on again.** Settings › General › "mkw-recomp update check" is no longer locked off. The launcher turns it back on once (older launchers had switched it off), and after that it is your choice.
- **Open mkw-recomp.** Settings › Game has a new row that opens mkw-recomp's own start screen instead of the game: its settings, game files, mods and tools.
- **Home: Play, Mods, What's New.** The cards are now Play, Mods (how many are on, and the updates GameBanana has for them) and What's New. Friends and the Game card are gone from the cards: Friends and the checklist are in the bar below, which no longer has Mods and Updates. While a new MKWMP is on its way, the What's New card says so with a pink badge (New, the download's percentage, Ready or Failed) and a progress bar, and opens the update.
## 1.4.6 — 2026-11-24

- **mkw-recomp 0.1.18.** The launcher now installs Adrià's mkw-recomp 0.1.18 and updates an install of 0.1.17 it made in place: your game, its setup, saves, mods and settings stay, and the game code does not need rebuilding. 0.1.18 fixes the game closing silently on some Windows 11 PCs right after it starts (error 0xC0000409). 0.1.17 still plays online.
- **DLSS, FSR 3.1 and RenHDrum download themselves.** Picking NVIDIA DLSS, AMD FSR 3.1 or their frame generation in Settings › Graphics, or HD vibration in Settings › Controls, now downloads the library it needs next to mkw.exe from NVIDIA's, AMD's or RenHDrum's official release, checked by mkw-recomp's own list. Settings shows the progress; it works at the game's next start. DLSS is downloaded only on a PC with an NVIDIA card. A library you already put there is kept.
- **New game settings from mkw-recomp 0.1.18.** Settings › Controls: HD vibration (RenHDrum), the game's own two-band vibration on player 1's DualSense, Pro Controller, Xbox One S or Steam Controller (off by default). Settings › Advanced: VRAM pressure eviction and Video memory log, the two mkw-recomp asks players to try if the game gets slower the longer they play (its issue #481). Both are off by default.
- **"off" and "no" in mkw.ini.** With mkw-recomp 0.1.18, a setting written by hand as off, false or no (or on, true, yes) shows as Off or On in Settings, as the game now reads it.

## 1.4.5 — 2026-11-22

- **After a failed update, play offline.** When an update can't be downloaded or installed, the card now offers Try Again, Continue Offline and Quit. Continue Offline lets you play offline until you close the launcher; going online (signing in, friends, reports, the server list, and the game asking for a seat) waits for the update and says "Update MKWMP to play online". Try the Update Again is on Home, in the friends panel and in Settings, and the launcher asks again at its next start. Your server, PIN and choices are kept.

## 1.4.4 — 2026-11-22

- **Updates install themselves.** A new MKWMP is no longer an offer. When the launcher finds one at start (or with Check Now) it downloads it at once and shows the update card, which stays until the update is in: Install and Restart, or the card does it by itself after ten seconds. Play waits for it. It never restarts under a running game: the update is then installed as soon as the game closes. Without a connection nothing changes and you play as before. If the download or the install fails, the card says why and offers Try Again, Continue Without Updating (for this time; the launcher asks again at its next start) and Quit. The "Update Automatically" switch is gone from Settings › Updates. This applies from 1.4.4 on: 1.4.3 and older still ask first.
- **Touch: a drag scrolls, a tap taps.** Buttons, list entries and everything else you can press now act when you lift your finger, and only if it did not move: a drag that starts on a button scrolls the list and no longer presses the button. Before, a drag that began on Settings' categories changed the category and stopped the scroll. The file picker's list can now be dragged on a Steam Deck too.
- **Smoother, faster scrolling.** A held direction, a spun wheel or the right stick now move a list in one even motion; before, each row or notch was a small push of its own. The wheel, a flick, the right stick and a held direction are all a bit faster.
- **Choose a Server in two columns.** The list of servers has the left side and scrolls by itself however long it is; the right side has the address (typed, or filled in when you pick a server), what the server answered, the Connect button and "Show Closest to Me". With a controller, A on a server and A again continues.
- **Settings › Online, reorganized.** The server is one row: its address, its status (online, players, queue) and a Disconnect button. Right below it: Privacy Policy, Report Abuse and Connect to Another Server, which used to be hidden behind pressing the server's address. Deleting your profile and uninstalling are shown in red.
- **Report Abuse.** "Report Voice Abuse" is now "Report Abuse", a page of its own opened from Settings › Online. Report beside a muted player (Settings › Voice & Camera) opens it with the name filled in.
- **One privacy page.** Settings › Online has one Privacy Policy row that shows whether you accepted the server's policy (a green check and "Accepted", or a warning and "Not accepted"). It opens the same page the first setup shows: what the server keeps, the server's own policy, and under them, always on screen, the switch "I'm 18 or older and I accept the privacy policy". Turning it off withdraws your consent at once.
- **Settings › Voice & Camera, reorganized.** Two parts built the same way. Voice: "Use voice in private rooms", then the microphone with its volume and test, then the output with its volume and test. Camera: a new "Use camera in private rooms", then "Show My Camera", the camera and its test. "See Friends' Cameras" is now part of the camera switch (your earlier choice is kept: the switch is on if either was on). "Mirror My Picture" moved to the Test Camera page (X), where you can see it.
- **What a switch turns off is hidden.** With voice off, the microphone, volumes, tests and output are not shown; with the camera off, neither are Show My Camera, the camera and its test. Your choices are kept and come back with the switch.
- **Text boxes.** The grey hint in an empty box is now exactly where your typing starts; before, the cursor stood further to the right.
- **Friends panel and file picker.** They no longer sit behind the bottom bar: each has its own button hints at its bottom, and the file picker's hints no longer run off its panel.

## 1.4.3 — 2026-11-21

- **mkw-recomp: the official 0.1.17.** The launcher now installs Adrià's own mkw-recomp release instead of MKWMP's build of it: what online play needed from that build is in 0.1.17. An install of 0.1.16-mkwmp.1 is updated in place; your game, its setup, saves, mods and settings stay, and the game code does not need rebuilding (the launcher may still ask for a quick Set Up Again). On Linux and the Steam Deck the launcher and the MKWMP mod keep the two Proton fixes of that build: shadow memory on (it stops a crash on NVIDIA cards) and the controller found at start.
- **New game settings from mkw-recomp 0.1.17.** Settings › Graphics: AI upscaling (NVIDIA DLSS on RTX cards, or AMD FSR 3.1), Upscaling quality, DLSS model, CAS sharpening and its strength, Frame generation by (mkw-recomp's own, DLSS or FSR 3.1), NVIDIA Reflex (NVIDIA cards only), and Shadow map (leave the shadows out in 3-4 player split screen, or everywhere). Settings › Controls: First controller to player 2, for local play with a keyboard and a controller (keep it off online). All off by default, as in the game. DLSS and FSR 3.1 need their libraries next to mkw.exe (nvngx_dlss.dll; amd_fidelityfx_*_vk.dll), which mkw-recomp does not ship.
- **One controller menu in the game.** The overlay shortcut and mkw-recomp's own menu shortcut no longer fight over the same press. The launcher now sets mkw-recomp's menu shortcut itself, to the button your overlay shortcut doesn't use (Select + Start when the overlay is on Guide, Guide otherwise), and the Menu Shortcut row is gone from Settings › Controls. mkw-recomp's menu still opens with F1 / Esc and from the overlay's mkw-recomp menu entry.
- **The launcher and the game agree on the button layout.** Settings › Controls › Button layout now does the same in both, on every controller: Switch confirms and accelerates with the right button, Xbox with the bottom one, and Automatic picks Switch for Switch controllers and Xbox for all others. Before, a Switch controller through Steam Input confirmed with the other button in the launcher when Switch or Xbox was chosen, and Automatic was always Xbox in the launcher. The setting's description says what each choice does.
- **The overlay comes to the front on a Linux desktop.** On KDE Plasma (and other Linux desktops) under Proton, the overlay could open behind the full-screen game, which then looked frozen until you Alt+Tabbed. The game's window now steps aside (minimised) while the overlay is up and comes back when you return. If your desktop still keeps the game in front, the launcher tells you how to allow it.
- **MKWMP no longer draws anything in the game.** The voice marks next to the players' names in the online pause menu, the mute toggle there (L / R and Y, PageUp / PageDown and M) and the mod's pop-up notices (connected, in line, friends online, set-up reminder) are gone, and so is the Room ID keypad of older mkw-recomp versions: the game and mkw-recomp show their own menus as they are. A friend whose camera shows no picture now gets nothing of MKWMP's in the game's camera spot (no more dark tile with their name), and the Test pattern camera has no text on it. The only button MKWMP still listens for in the game is your overlay shortcut. There is no muting for now: players you muted before stay muted, and you can unmute them in Settings › Voice & Camera. This also fixes the crash when a 4th player joined your room.
- **Everything is set in the launcher.** The MKWMP, Voice chat and Camera tabs in mkw-recomp's menu and MKWMP's Options page on mkw-recomp's start screen are gone. The launcher hands the game your account, voice and camera settings whenever the game is closed, so starting the game without the launcher (from mkw-recomp or Steam) still plays online with the account you signed in with in the launcher. Signed in over the game with the overlay? Restart the game once to go online.

## 1.4.2 — 2026-11-21

- **Ready to Play checklist.** A new page (Home's dock, Settings › Game, and Play when something is missing) lists what the game needs: mkw-recomp in the version MKWMP needs, your copy of the game, game version 1.8.0, the game set up on this device, MKWMP's files in the game, launcher updates and, online, server and sign-in. Each row has a button that fixes it. Play stays off until every row is ready.
- **Set the game up again.** Settings › Game and the checklist can rebuild the game from your copy (saves, mods and settings stay). The launcher also notices when your copy changed since it was set up, for example after you updated it somewhere else, and asks you to set it up again.
- **Smoother, faster scrolling.** About a third faster per wheel step, with a smooth glide; touchpads scroll in small steps; the right stick scrolls lists and speeds up when held.
- **Touch.** Drag any list with a finger and flick it; a drag never clicks the row under your finger. Swipe the Home tiles.
- **Switch button layout in the launcher too.** With the game's Switch layout, the right button confirms and the bottom one goes back in the launcher.
- **Contrast.** The dark theme stands out more from its background, and Settings › Appearance › Contrast sets it from Low to Higher.
- **Mods list.** One compact line per mod with its size on the right, a switch on each row, and Turn All Off / Turn All Back On (MKWMP itself always stays on).
- **Credits.** Settings › About links to mkw-recomp, its creator Adrià, its license and the source of MKWMP's build.
- **Choose the button that opens MKWMP in the game.** Settings › Game › Overlay Shortcut lists the combinations: Guide or Select + Start (as before), Guide, Select + Start, hold Select, hold Start, L3 + R3, LB + RB + Start, Select + LB and Select + RB. Each says what it may run into: Guide opens Steam's menu or Xbox Game Bar, and some Steam layouts take Select + Start. The game picks up a change within a few seconds, with no restart.

## 1.4.1 — 2026-11-21

- **No more "location in use".** Windows no longer shows the location icon for the launcher. The Wi-Fi bars no longer read the network's name; they use Windows' signal bars instead.
- **"Show closest to me".** A new switch over the server list, in Settings › Online and in the first setup. On, the launcher measures the delay to each listed server while the list is on screen and shows the nearest first. Off, no server is measured and the list keeps the directory's order. Your location is never used.
- **Microphone and camera only in friend rooms.** The game opens your microphone and camera only in a friend room with voice or camera on, and closes them when you leave. Before, the camera could open for the game's "Use the camera?" question in the menus. The launcher's microphone and camera tests stop when you leave the page or switch to another window.
- **The server line counts players.** Home now shows the players on the server out of its seats, "ONLINE · 0/50 PLAYERS", instead of the free seats.

## 1.4.0 — 2026-11-21

**A new launcher.** MKWMP 1.4.0 replaces the launcher with a full-screen app made to be used from the couch, and it sets the game up for you.

- **Full-screen, console-style launcher.** Home, Friends and Settings are made for a TV: play it with a controller (D-pad, A, B, the shoulder buttons), a keyboard or the mouse. It can also run in a window.
- **Offline first.** The launcher no longer needs a server to open: play offline right away, and connect to a server only when you want to play online.
- **A welcome for the first start.** A short first setup picks your language, your name and the game, and can connect you to a server.
- **It installs mkw-recomp for you.** The launcher downloads and sets up MKWMP's build of mkw-recomp (0.1.16-mkwmp) from your own copy of the game, installs the MKWMP mod into it, and keeps both up to date.
- **An in-game overlay.** Press the HOME (Guide) button during a race to open the launcher over the game, like a console's HOME menu: the game pauses, and you can go back to it or quit it from there.
- **Server list.** Pick a community server from a list with its region, players and latency, or type an address. Hide the servers you don't want to see.
- **Online profiles, with consent kept by the server.** Your gamertag and PIN live on the server you choose. That server shows its own privacy policy inside the launcher and keeps your 18+ consent with your profile.
- **Friends.** A friends panel you can open from anywhere: who's online or racing, and your friend requests.
- **Voice and camera settings.** Choose and test your microphone, speakers and camera in Settings › Voice & Camera.
- **15 languages.** English, Deutsch, Español, Français, Italiano, Nederlands, Polski, Português (Brasil), Português (Portugal), Русский, Türkçe, 日本語, 한국어, 简体中文 and 繁體中文.
- **Automatic updates.** The launcher downloads its new versions in the background, checks their signature, and installs them when you say so.
- **Crash reports.** If the game crashes, the launcher says so and helps you report it: Report saves the details and the logs as a zip on your Desktop and opens a GitHub issue. Nothing is sent by itself.
- **Use another copy of the game.** Settings › Game can switch the game to another copy of yours (a .nup or .nx file, or a folder), read where it is or copied in: only what depends on it is set up again, usually in seconds.
- **Game settings.** Change mkw-recomp's screen, graphics, sound and controls settings from the launcher, in Settings › Game.
- **Your game's real cover.** Home shows the cover art of your own copy of the game.
- **Steam Deck and Proton.** The launcher runs on the Steam Deck and other Linux PCs through Proton, in Game Mode and Desktop Mode.
- **Coming from 1.3: download 1.4.0 by hand.** The 1.3 launcher does not update itself to this one. On Windows, download `mkwmp-1.4.0-windows-x64.zip` and unzip it into the same place as your old one, so its `mkwmp` folder goes over the old folder: your settings (name, PIN, server, game folder) stay. Then delete the old `mkwmp-launcher.exe` and open `mkwmp.exe`. On SteamOS and Linux, run `curl -fsSL https://anarqz.github.io/mkwmp/install.sh | bash` once in Desktop Mode: it installs the new launcher under Proton and brings your name and PIN over from the old one. The old Linux launcher keeps working, but it gets no more updates.
- **New file names.** The launcher is `mkwmp.exe` and its update helper `updater.exe`; the server is `server` (Linux) and `server.exe` (Windows), in `mkwmp-server-1.4.0.zip`. A release is now two zips and their signed checksums, nothing else.

## 1.3.1 — 2026-11-21

- mkw-recomp 0.1.16-mkwmp.1 recommended (its -noavx2 build accepted); official 0.1.16 and 0.1.16-mkwmp supported; the mod runs on 0.1.15+.
- The Rust launcher passes the server's room (lobby, ussid, ussids, at) to the game for crash records.
- Server: GET /privacy and recorded consent ([privacy], enforce off by default), the beholder server directory (`mkwmp beholder`, [announce]), GET /ping, and the lobby's per-seat rooms and `room order` log.

## 1.3.0 — 2026-11-19

Camera and voice chat in friend rooms, the MKWMP mod for mkw-recomp, and mkw-recomp 0.1.15.

- **Voice chat now works only in friend rooms** (ONLINE → FRIENDS), for everyone in the room. Matchmade lobbies have no voice chat any more. This is a server change, so it applies to every launcher version, 1.2.0 included.
- **Camera in friend rooms.** With the MKWMP mod on game 1.8.0, turn your camera on and the mutual friends in your room (each of you on the other's friend list) see you above your kart, up to 4 faces each. It's off by default: turn it on under Mods → MKWMP → Options (or the in-game settings, Camera tab), then answer yes when the game asks at Online Play. Pictures are relayed live and never recorded. Muting a player hides their camera and stops yours going to them. Report camera abuse from the same Camera settings. On Linux (the mod's native build) the camera can only send a test pattern for now: webcam capture is Windows-only.
- **The MKWMP mod.** `mkwmp-mod.zip` is MKWMP as a mod for mkw-recomp 0.1.15 and 0.1.15-mkwmp: unzip it into the `mods/` folder of mkw-recomp's data folder (you get `mods/mkwmp/`), then on the start screen open Mods, tick MKWMP, and in its Options confirm you're 18+ and sign in or register. When the mod is enabled, the launcher takes its own game patch (`winmm.dll`) out of the game folder and says "MKWMP runs as a mod in this game": the mod wins. You can keep using the launcher for your gamertag, friends and PLAY.
- **mkw-recomp [0.1.15-mkwmp](https://github.com/anarqz/mkw-recomp/releases/tag/v0.1.15-mkwmp)** is the recommended version: MKWMP's build of mkw-recomp 0.1.15, which the camera needs. The official **0.1.15** is supported too, as well as 0.1.10, 0.1.12 and 0.1.13 (without the mod or the camera). Coming from the official 0.1.15, or moving to it, open mkw-recomp once and let it finish its setup: the launcher tells you when that's needed.
- Players on 1.2.0 and 1.3.0 play and talk together in friend rooms. Only players with the mod see cameras.
- The privacy policy now covers the camera.

For people hosting a server: update it to turn matchmade voice off and relay friend-room cameras (`[lobby] video = false` turns cameras off). `mkwmp admin reports` shows whether a report is about voice or camera.

## 1.2.0 — 2026-11-19

Privacy, 18+, voice-chat reports. No game change.

- **For adults (18+).** The launcher asks you to confirm you're 18 or older and accept the privacy policy before it registers a gamertag, signs in or plays. Until you do, it doesn't contact the server. The box stays in SETTINGS > PRIVACY.
- **Report voice-chat abuse.** SETTINGS > REPORT VOICE ABUSE (or REPORT next to a player you muted): pick what happened, add a few words, send. The server's host reviews it. You can have one report waiting at a time, and withdraw it while it waits.
- **DELETE MY ACCOUNT** in SETTINGS > PRIVACY deletes your gamertag, PIN, friends and the reports you filed from the server.
- **Unused gamertags are deleted after a month** (was 6 months), with their friends. If yours was and the name is still free, the launcher registers it again with your PIN the next time you open it.
- Ctrl+V pastes into the launcher's text fields (gamertag, PIN, server, friends). Thanks, Fraustiz (#12).
- The DONATE button is gone.

For people hosting a server: `mkwmp admin reports`, `close-report` and `delete-report` review voice-chat reports (see HOSTING in the repository). Update your server before your players update their launchers.

## 1.1.1 — 2026-11-18

Launcher fix. No game or lobby change.

- If another MKWMP launcher is still running (for example the old one right after an update), the new launcher waits for it to close instead of running beside it. Until the old one is gone, PLAY says "Another MKWMP launcher is running: close it". Before this fix, Online Play could bounce back to the menu until you restarted.

## 1.1.0 — 2026-11-18

Game 1.8.0 support, and mkw-recomp 0.1.13 (recommended).

- **Game 1.8.0.** MKWMP now plays game version 1.8.0 as well as 1.0.0. Players only meet others on the same game version: matchmaking, friend rooms and Room IDs keep 1.0.0 and 1.8.0 apart, because the two versions can't play together. To move to 1.8.0, apply the 1.8.0 update to your own game in mkw-recomp; MKWMP doesn't include any game data. The new 1.8.0 modes Clutch 24 and Clutch Survival 24 aren't available yet.
- **mkw-recomp 0.1.13** is the recommended version. 0.1.10 and 0.1.12 still work.
- The launcher refuses to start a game version MKWMP doesn't support, instead of letting the game patch run on it.
- SAVE LOGS FOR A BUG REPORT also collects `mkwmp-game.log`, which the game writes when mkw-recomp's start screen is open.

## 1.0.2 — 2026-11-17

mkw-recomp 0.1.12 support (new).

- **mkw-recomp 0.1.10 or 0.1.12.** The launcher now also accepts mkw-recomp 0.1.12. Support for it is new: online matches between two players on 0.1.12 work, but a match between 0.1.12 and 0.1.10 players hasn't been tested yet, so play with friends on the same version. If a match goes out of sync, tell us in an issue. 0.1.11 isn't supported.
- If you use mkw-recomp 0.1.12's "choose game folder", SAVE LOGS FOR A BUG REPORT finds the game's log in that folder.

## 1.0.1 — 2026-11-15

The launcher now checks your mkw-recomp version.

- **mkw-recomp 0.1.10 only.** The game patch is built for mkw-recomp 0.1.10, and newer releases (0.1.11, 0.1.12) change what it hooks. If the game folder has another version, the line under GAME FOLDER says so, PLAY stays off, and **GET 0.1.10** opens its download page. Support for 0.1.12 is being worked on.
- The game patch check's per-file lines say "verified" (1.0.0 showed empty boxes there), and the launcher's log records the check's result and the mkw-recomp version.
- The game patch and voice chat are the same as in 1.0.0.

## 1.0.0 — 2026-11-15

Online races, battles and friend rooms for MKW on community servers, with lobby voice chat.

- **Matchmade races and battles**, start to finish, with any number of lobbies: they open as players arrive and close when they empty. After a match you go back into your lobby.
- **Friend rooms.** Create a room and have friends join it from their friend card, or by its Room ID with the on-screen keypad (SEARCH GROUP ID).
- **Voice chat** with the players in your lobby, with echo cancelling and noise suppression. Pick your microphone and output in the launcher's SETTINGS. Mute players from their menu in the game's lobby.
- **Gamertags and friends.** Register a gamertag and get a 6-digit PIN, and use the PIN to play with the same gamertag on another device. Add friends by gamertag. The launcher shows each friend as playing, online or offline, and notifies you when they come online.
- **Game patch check.** The line under GAME FOLDER says whether the game patch is installed and is this version, checked by file content against signed checksums. PLAY waits until it is. SETTINGS > GAME PATCH has INSTALL and UNINSTALL. UNINSTALL removes every mkwmp file from the game folder.
- **Bug reports.** SETTINGS > SAVE LOGS FOR A BUG REPORT collects the launcher's and the game's logs, with no PIN or ticket in them, into a zip for a GitHub issue.
- **Host your own server.** `mkwmp-server` is the whole server in one program, for Windows or Linux.

### Since rc.3

- The connection error right before each race is fixed.
- Friends' rooms show on the friend card, even when your friend came online after you.
- You go back into your lobby after a match.
- The Room ID field in the launcher is gone; type the Room ID in the game.
- The Steam Deck runs smoothly: the game patch logs much less.

## 0.0.1-rc.3 — 2026-11-14

Developer preview. Online play works end to end on the official server.

- **Reserved gamertags can sign in.** Registering a reserved gamertag now asks for its PIN, the same as a gamertag that is already taken. In rc.2 it only said the name was reserved.
- **`launch_command`** in `client.toml`: an optional command the launcher runs to start the game (for example through Proton when the launcher is your Steam shortcut).
- The game patch is the same as in rc.2 and is not reinstalled.

### Known limits

- After pressing PLAY, your seat is held until you close the game or press STOP, even if you leave Online Play.
- Self-hosted servers have only been tested without the real game (sign-in, matchmaking, relay); the first real-game runs are coming.
- Over plain `http://`, PINs cross the network unencrypted. That's fine on a LAN; a public server should use HTTPS.

## 0.0.1-rc.2 — 2026-11-14

Developer preview. Online play works end to end on the official server.

- **Host your own server.** `mkwmp-server` is the whole server in one program, for Windows or Linux. Run it (on Windows, double-click it) and answer one question: the address your friends reach you at. It creates its keys, certificate, config and gamertag database by itself, then runs. Players set the launcher's SERVER to `http://<that address>:7000`. For a Linux server, Docker Compose is in the repository.
- **Each server's own certificate.** The launcher fetches the certificate of the server you play on, and the game patch trusts it. That's what lets your game join a self-hosted server. On the official server nothing changes.
- **Launcher:** the settings dialog no longer shows a star count of 0.

## 0.0.1-rc.1 — 2026-11-14

Developer preview, the first one. Online play works end to end between players on the official server; some parts are still being tested.

- **Gamertags.** Register a gamertag in the launcher and get a 6-digit PIN; use the PIN to play with the same gamertag on another device. Unused gamertags expire after 6 months.
- **Matchmaking with any number of lobbies.** Races and battles open new lobbies as players arrive and close them when empty. Full matches, from the vote to the results and back to the lobby, were verified on the previous lobby server; on the new server they are *being tested*.
- **Friends, kept on the server.** Add friends by gamertag; they accept or decline. The launcher shows each friend as playing, online or offline, and they are your friends in the game too.
- **Friend rooms** with a Room ID and password: *being tested*.
- **Background mode.** Closing the launcher keeps it in the system tray, with notifications when a friend comes online, starts playing, or sends you a request. Having the launcher open doesn't take a seat on the server.

### Known limits

- Launchers from before this release can't sign in: update, then register your gamertag.
- After pressing PLAY, your seat is held until you close the game or press STOP, even if you leave Online Play.
- After the launcher updates itself, the previous version is kept as `*.old` until the next start, and then deleted.
