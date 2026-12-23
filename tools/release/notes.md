**MKWRecompMP 2.0.21-rc.1** (Alpha test version): intermissions are back, and Random should pick a full course for 3 laps.

This is a test version for the Alpha channel (Options › About › Update channel). To go back, choose Stable: you get the next stable release when it's newer than this one.

**Playing online**

- **Intermissions are back.** Races after a lobby's first are the game's own again, on the road to the course you voted for. The mix of 2 full-course races in 3 from 2.0.19 is off.
- **Random should pick a full course for 3 laps.** Since game 1.8.0, Random usually copied one of the three courses on screen, so it was mostly an intermission too. When the host's Random is a copy, the mod now draws the vote again before the vote screen opens, so Random is a course of its own, far from where you are, as in game 1.0.0. That works about 9 votes in 10, and only the host needs this version. This test is to confirm it really gives 3 laps.

**Testing it**

- **Play it in a friend room where everyone has 2.0.21-rc.1.** Players on 2.0.19 or 2.0.20 still mix in full-course races, so they may load a different race than you.
- **Pick Random a few times.** Tell us whether it gives a full course for 3 laps or an intermission, and send us `mods/mkwmp/mkwmp.log` from the room's host (look for lines starting with "course vote: Random").

**Hosting a server?**

- **Nothing to change for this test version.** The stable 2.0.21 will ask servers to set `[seats] min_mod_version = "2.0.21"`.

---
**MKWRecompMP 2.0.20**: your VR on the online menu is now the one the server keeps.

**Playing online**

- **The online menu shows your real VR.** Until now, Race, Knockout and Battle showed 3000 (or an old local number) whatever your VR on the server was. When you go online, the mod now saves the server's VR for each mode, so the menu shows it. A mode you haven't played online yet starts at 7500.
- **Lobbies show everyone's server VR too**, not the old number each game kept locally.

**Updating**

- **This update is optional.** Older versions still play online with this one; they just keep showing the wrong VR on the menu.
- **Tell us how it goes.** If the menu still shows 3000, send us `mods/mkwmp/mkwmp.log` (look for lines starting with "saved VR").

**Hosting a server?**

- **`vr.db` is updated once when the server starts**: its `vr` column now holds the VR the game shows (3000 + 3 × rating). Ratings don't change.
- **New `[lobby]` settings**: `spoof_kick` (on by default) kicks a player whose name isn't their account's gamertag, and `flood` (`"watch"` by default, logging only) watches for players flooding the server.

---
**MKWRecompMP 2.0.19**: more races on the courses themselves online, and no more Discord popup.

**Playing online**

- **About 2 races in 3 are now on a full course, and 1 in 3 is an intermission.** Until now almost every race after a lobby's first was a road between two courses. The mod now switches Classic VS on or off before each race, the same way for every player in the race. Each course always leads to the same kind of next race, so the mix evens out over many courses rather than in every lobby, and two intermissions in a row can still happen.
- **More courses to vote for.** The vote now skips fewer recently raced courses, so lobbies don't get stuck offering the same few.
- **No more Discord popup.** The invitation that opened the first time you went online is gone: signing in already uses Discord. The Discord page is still in Options › Infinity.

**Updating**

- **This update is required to play online.** Everyone in a race must pick the next race the same way, so older versions can't race with this one.
- **Tell us how it goes.** If a race loads a different course for you than for the others, or every race is still an intermission, send us `mods/mkwmp/mkwmp.log` and `logs/mkw.log`.

**Hosting a server?**

- **Set `[seats] min_mod_version = "2.0.19"`** so older mods aren't seated with this one.

---
**MKWRecompMP 2.0.18**: Time Trials records and ghosts are back online.

**Time Trials**

- **Send your ghosts and see the classification again.** After a time trial, send your ghost to the server. Each course's classification shows the fastest times, the times around yours and your friends' times, and you can race other players' ghosts.
- **Only your best counts.** Each player keeps one time and one ghost per course. A slower run never replaces it, only a faster one.
- **Each server keeps its own records**, like VR.

**Updating**

- **Updates are no longer required with every release.** From now on the mod asks you to update only when a release changes something older versions can't work with, and the notes will say so. Updating is still recommended: ghosts need this version.

**Hosting a server?**

- **Open TCP 8908** for ghosts, in your firewall and your cloud provider's. Running the deploy script again does it for the server's own firewall. HOSTING.md has the details.
- **Your server no longer refuses mods older than itself.** Set `[seats] min_mod_version = "2.0.17"` to keep refusing older ones, and raise it when a release's notes say so. HOSTING.md has the details.

---
**MKWRecompMP 2.0.17**: a server update for Infinity's move to infinitymp.dev.

- **Nothing changes for players.** The mod is the same as in 2.0.16. Update to keep playing online.
- **Hosting a server?** Update it. Servers on Infinity accounts keep working through the account service's move to id.infinitymp.dev, with nothing to set up.

---
**MKWRecompMP 2.0.16**: the official server has a new address, infinitymp.dev.

**Playing online**

- **The official server is now at mkwrecompmp.infinitymp.dev.** Infinity is moving to its own domain. If your Servers page still has an old address, the mod moves you to the new one by itself: same gamertag, same PIN, nothing to do. Older versions keep working on the old addresses.
- **The server list comes from beholder.infinitymp.dev.** Same list as before. If you typed in a different directory, the mod keeps it.
- **Update to keep playing online.** As with every release, online play needs this version; the mod opens **Update to play online** if yours is older.

**License**

- **The license changed to the GNU AGPL, version 3 or later.**

---
**MKWRecompMP 2.0.15**: no more being stuck on the same 3 tracks online, and a fix for votes that freeze.

**Playing online**

- **Classic VS and Classic Grand Prix are now off online, because having them on broke online play.** The mod used to turn both on for everyone, and lobbies got stuck on the same 3 tracks. The intermissions, the drives from one course to the next, are what move players around the world map and give them new courses to vote for. Classic mode removes them, so lobbies stayed in the same place with the same options. Intermissions are now back online. The mod turns both options off when you go online, and off again if you switch one on while online. They stay off afterwards; you can switch them back on in mkw-recomp's Settings › Hacks when you play offline.
- **Course votes that freeze.** When the host left at the wrong moment, the next host had no courses to offer, nobody could choose, and the lobby stood still. The new host's game now draws four courses and sends them to everyone (games 1.8.0 and 1.9.0). The new host needs this version for it to work. We could not reproduce the freeze ourselves: if a vote still freezes, please send us the host's `mkwmp.log`.
- **Update to keep playing online.** As with every release, online play needs this version; the mod opens **Update to play online** if yours is older.

**Updating the mod**

- **Updates work when the game is in its own folder.** If `game_dir` in `mkw.ini` keeps the game apart from mkw-recomp, the updater now finds both folders. Thanks to PilaScat!

---
**MKWRecompMP 2.0.14**: the course vote offers fresh courses online.

**Playing online**

- **No more racing the same few courses online.** The four courses in the vote leave out the last 16 raced (games 1.8.0 and 1.9.0). 2.0.13 was meant to do this, but its fix had no effect in online races. The player hosting the lobby needs this version for it to work.
- **Update to keep playing online.** As with every release, online play needs this version; the mod opens **Update to play online** if yours is older.

---
**MKWRecompMP 2.0.13**: no more racing the same few courses over and over.

**Playing online**

- **The course vote offers fresh courses.** With Classic VS, the game left out so many courses after a while that only a few were left, and lobbies kept racing the same three or four. Now every vote offers four courses that weren't among the last 16 raced (games 1.8.0 and 1.9.0). The player hosting the lobby needs this version for it to work.
- **Update to keep playing online.** As with every release, online play needs this version; the mod opens **Update to play online** if yours is older.

**Hosting a server?**

- **Players keep their login when the server restarts.**
- **A player whose connection to the server has ended leaves the lobby at once**, so the others don't wait for them.

---
**MKWRecompMP 2.0.12**: races end for everyone, CPUs and friend rooms included.

**Playing online**

- **No more whole lobbies dropping about a minute after a race.** A game leaves the race only once every racer has a place, but the server's result often left racers out (CPUs and players it had not matched to a seat), so every game waited until it gave up. The result now lists every racer.
- **Friend rooms with CPUs race again after the first race.** Same cause: the CPUs never got a place.
- **The mod helps a game that missed someone's finish** take the server's result anyway (games 1.8.0 and 1.9.0).
- **Previous Races is gone.** The mod keeps no history of your races any more, and deletes the old one when it starts.
- **Update to keep playing online.** As with every release, online play needs this version; the mod opens **Update to play online** if yours is older.

**Hosting a server?**

- **Update your server**: the race results fix is in the server.

---

**MKWRecompMP 2.0.11**: no more everyone dropping after a race.

**Playing online**

- **Big lobbies no longer drop together after a race.** After the results, the server sent each player hundreds of copies of the same race result; in big lobbies the games stalled and everyone who was already there dropped about a minute later. Each player now gets a result only when it changes.
- **Newcomers join at the start of the next race**, not right after the results, when they could make everyone else drop.
- **Update to keep playing online.** As with every release, online play needs this version; the mod opens **Update to play online** if yours is older.

**Hosting a server?**

- **Update your server**, and set `[lobby.policy] intermission_joins = false` in `server.toml` so newcomers wait for the next race's start.

---

**MKWRecompMP 2.0.10**: a safer online: every player is who their account says.

**Playing online**

- **Only real, signed-in players race.** The server now accepts a player only through their own account's sign-in, so nobody can join under someone else's name or with no name at all.
- **Pretending to be another player gets you banned** on the spot, account and address.
- **Fairer races and VR.** One player alone can no longer change race results or anyone's VR, or touch other players' race data.
- **Update to keep playing online.** As with every release, online play needs this version; the mod opens **Update to play online** if yours is older. After updating, you sign in once more.

**Hosting a server?**

- **Update your server.** This release closes holes in the lobby's sign-in; servers on 2.0.9 or older should update now.

---
**MKWRecompMP 2.0.9**: online play now needs the newest version of the mod.

**Playing online**

- **Only the newest MKWRecompMP plays online.** A server now gives no seat to a mod older than its own version. If your mod is out of date when you go online, the mod opens **Update to play online**: it says why, with the **Update** button right there. Update, start the game again and you're back online. Offline play always works.
- **Everyone online plays the same version,** so a fix in a new version reaches every race at once.

**Hosting a server?**

- **Your server only takes mods of its own version or newer.** Update the server with each release. To follow the newest release without redeploying, set `[seats] latest_mod_url = "https://api.github.com/repos/InfinityMP/MKWRecompMP/releases/latest"`; `[seats] min_mod_version` adds a fixed minimum. Test servers can let development builds in with `[seats] allow_dev_mods = true`. See docs/HOSTING.md.

---
**MKWRecompMP 2.0.8**: everyone online races on the same courses, fewer broken races, and results the players agree on.

**Races and lobbies**

- **Classic Grand Prix and Classic VS are always on online.** These switches in mkw-recomp's Settings › Hacks decide whether a race after the first is on the next course or on the road to it. Two players with different settings could end up loading different races. The mod now turns both on when you go online, and turns them back on if you switch one off while online. They stay on afterwards; you can switch them off again offline.
- **No more joining in the middle of a race.** Players who joined a race already underway made it break for everyone else. Now you join a race only in its first seconds. Later, the game keeps your place and you race as soon as the current race ends.
- **Places and VR the players agree on.** A place is shown once most of the players still racing agree on it, so one slow or wrong report no longer fixes the order for everyone. Two players on one PC (split screen) both keep their result.
- **Friends list asks the server less often,** and a wrong sign-in is no longer retried every minute.

**Hosting a server?**

- **Choose whether newcomers can join mid-race.** `join_at_start_secs` in `[lobby.policy]`: unset is 5 seconds, 0 is never, 900 is the whole race. See `config/server.toml`.
- **Your own settings in `server.local.toml`.** The Docker image merges it into `server.toml` on every start, lists your server in the public directory (`MKWMP_ANNOUNCE`) and serves your privacy policy. Thanks to Filippo Scatigna.
- **On Unraid** the server is an app in Community Applications.

---

**MKWRecompMP 2.0.7**: sign in with Discord, a new Account page, join lobbies mid-race, and VR the server keeps.

**Your account**

- **Join with Discord.** Setting up is now three steps in Options › Account: press **Join with Discord** and confirm in your browser (or scan the QR code with your phone), choose your gamertag (your Discord name is filled in, change it if you like), and accept our rules and the privacy policy. There's no PIN to remember.
- **Every PC stays signed in.** Each PC gets its own sign-in, so signing in on a second PC no longer signs out the first.
- **Already have a gamertag?** Use **Join with Discord** if it's linked to your Discord. If it isn't linked yet, press **Link Discord** in Options › Account, confirm in your browser, and keep your gamertag.
- **One Account page.** Profile, Servers and Privacy are now in Options › Account, under a banner with your Discord avatar, your gamertag, the server you're on, its players and your ping. Your friends' Discord avatars show in the friends list.
- **The best server is picked for you.** The mod connects to the official server on its own. **Advanced** lists the official and community servers with their address, players and ping (press one to connect), and lets you type a server's address or another server list.
- **Accept the privacy policy again.** It now says that your Discord account is linked to your gamertag. You accept it in the last step of signing in.
- **One Infinity account for every game.** Your sign-in is kept in one place that every Infinity game reads, so you sign in once.

**Races and lobbies**

- **Join a lobby while it's racing.** You go straight into the lobby, the game tells you a race is in progress, and you race in the next one. Before, you could wait for minutes, and many players gave up. Only during the track vote and the loading of the next race do you still wait for the race to start, at most about two minutes.
- **VR you can trust.** Your VR is now worked out and kept by the server after every race, and every player in the race sees the same numbers. It comes from the finish order most players' games report, so no one can raise their own VR or move other players' places. Two players knocked out at almost the same moment count as a tie.
- **Nextendo is gone.** Infinity is the only online service. Files the old Nextendo option left behind are removed once.

**Hosting a server?**

- **Docker image and Linux on ARM.** The server comes as a Docker image (`ghcr.io/infinitymp/mkwrecompmp-server`, amd64 and arm64, with a build provenance attestation) and as a Linux aarch64 build next to the others. Thanks to Sven Dawitz and Filippo Scatigna.
- **VR is kept in `vr.db`,** beside the lobby's `server.toml` (`/var/lib/mkwmp/vr.db` in the shipped unit). Back it up with your other server files.
- **Discord sign-in is optional.** An Identity Provider with Discord makes it the only way in. Without it, players use a gamertag and PIN as before.
- **Update for the lobby and the referee.** Newcomers join during a race, and the referee keeps each player to their own report. There is nothing to set up.

---

**MKWRecompMP 2.0.6**: updates on Linux work again.

- **Update on Linux installs right away.** Options › About › Update now downloads and installs the new version while the game stays open, and tells you when it's done or what went wrong. Close the game and start it again to use the new version. Before, it asked you to close the game and then nothing happened, most often on the Steam Deck.
- **On Linux, install this one by hand.** The fix is in the version that runs the update, so 2.0.5 or older can't install 2.0.6 by itself. Download `mkwmp-mod-2.0.6.zip` below and import it in mkw-recomp's Mods page. Later updates install by themselves.
- **Nothing changes on Windows.**

---

**MKWRecompMP 2.0.5**: a security fix for servers.

- **Hosting a server? Update it now.** A message built to look harmless could crash the lobby and drop everyone in it. Someone used it against the official server on December 11. The server now refuses such messages, and turns away anyone who tries to write game data without signing in first. There is nothing to set up.
- **The relay passes along game traffic only.** The part of the server that relays traffic for players who can't connect to each other directly now refuses to send anywhere else. Racing through it works as before.
- **Nothing changes for players.** The mod is the same as in 2.0.4.

---

**MKWRecompMP 2.0.4**: a new privacy policy is asked about again, and updates restart mkw-recomp by themselves.

- **New privacy policy.** It no longer names any mod or game. Nothing about your data changed, but you'll be asked to accept it again in Options › Privacy.
- **Asked whenever it changes.** From now on the mod checks at every start whether the server's privacy policy is still the one you accepted, and asks again when it isn't. You can also accept it while the game is already online.
- **Updating from the start screen restarts it** (Windows). Update and restart in Options › About now closes mkw-recomp's start screen and opens it again with the new version. Before, it kept showing the old version until you restarted it yourself. This works for updates after this one.
- **Hosting a server?** The server's built-in privacy policy and the template of the setup script name no mod any more. A policy file you already have stays as it is.

---

**MKWRecompMP 2.0.3**: MKWMP is now MKWRecompMP, the online mod for mkw-recomp.

- **A new name, the same mod.** It shows as **MKWRecompMP** in mkw-recomp's Mods page, in its own pages and in its messages. Your gamertag, PIN, friends and settings stay as they are.
- **A new address.** The project is now at [InfinityMP/MKWRecompMP](https://github.com/InfinityMP/MKWRecompMP), and updates come from there. The old address still leads to it.
- **Waiting for a race to end? You keep your place.** On servers with this version, if another lobby opens while you wait, you still join the one you were waiting for. Before, you could end up in the new, nearly empty one.
- **Hosting a server?** Update it for the lobby fix. There is nothing to set up, and servers on older versions stay in the same list.

---

**mkwmp 2.0.2**: public lobbies stay open until they are full.

- **Lobbies no longer split early.** In 2.0.1, a lobby could stop taking players after a few of them failed to connect, and the next search opened a second one. Now a lobby takes players until it has 24.
- **A change for players who can't connect directly to others.** Some networks need the server to pass the game's traffic along. We changed how the server does that, which may help if you keep getting sent back to the menu right after joining. Please tell us if it still happens.
- **Hosting a server?** Both changes are in the server, so update yours. There is nothing to set up.

---

**mkwmp 2.0.1**: public lobbies fill up.

- **Everyone meets in the same lobby.** On MKWMP servers, players looking for the same mode on the same game version now join one lobby until it has 24 players. Only then does another one open. Before, ten players could end up in six lobbies.
- **A race is running? You wait for it to end.** The game keeps searching and puts you in when the race is over. That can take a few minutes, and longer in Knockout Tour.
- **Lobbies stay open when the first player leaves.** Before, nobody new could join after that.
- **Hosting a server?** The change is in the server, so update yours. There is nothing to set up.

---

**mkwmp 2.0.0**: one gamertag for every Infinity game.

- **Your gamertag now works in StarFoxMP too.** On the official server, your gamertag, PIN and friends are kept by Infinity, an account service shared by both games. Servers run by other people can still keep their own accounts. In Options, the provider "MKWMP" is now called "Infinity".
- **Accounts start fresh, so add your friends again.** Your gamertag and PIN are registered again by themselves the first time the mod signs in. If someone else took your gamertag first, choose another one in Options › Profile.
- **See what your friends play.** Your friends list and notifications now name the game a friend is in.
- **A message when your network blocks online play.** If the game's network check gets no reply at all, the mod tells you instead of leaving you with an error code.

---

**mkwmp 1.9.3**: clearer updates.

- **Update tells you what went wrong.** If the mod can't update itself (for example when Windows Security or an antivirus blocks the updater, or the game's folder can't be written to), Options › Info now says so right away, instead of showing "Updating to MKWMP…" for ten minutes. It also tells you how to install the update by hand.
- **Installing by hand:** download **mkwmp-mod-1.9.3.zip** below and import it in mkw-recomp's Mods page. If your Update button didn't work for 1.9.2, do this once; later updates use the improved updater.

---

**mkwmp 1.9.2**: works with mkw-recomp 0.1.24.

- **No more crash when going online on mkw-recomp 0.1.24.** The game closed with an error as soon as you opened Online Play. Fixed: update the mod and play on 0.1.24 (older mkw-recomp releases from 0.1.20 on keep working).

---

**mkwmp 1.9.1**: a clear message when Nextendo refuses your game, and updates that work again on Linux.

- **MKWMP supports both Mario Kart World 1.8.0 and 1.9.0.** On MKWMP servers each version plays in its own lobbies and friend rooms: you only meet players on the same version.
- **"Nextendo doesn't accept this game version"**: Nextendo Network is currently refusing some game versions ("game version mismatch"), which the game only shows as error 2321-3072. The mod now says so with a toast naming your version. Until Nextendo accepts it again, play on MKWMP servers (Options › Servers).
- **Updates on Linux and Steam Deck**: the mod's update check now follows redirects, as it already did on Windows. If you are on 1.8.0 or older on Linux, install this version by hand once; later updates find it by themselves.

---
**mkwmp 1.9.0**: the official MKWMP server is back, with one server list for every Infinity game.

- **The official MKWMP server is back** at a new address. If your Servers page still has the old one (mkw.anarqz.dev), the mod moves you to the new one by itself: same account, same PIN.
- **MKWMP servers are the default network again.** If you chose Nextendo Network, you stay on it; switch any time in Options › Servers.
- **MKWMP has moved to [InfinityMP/mkwmp](https://github.com/InfinityMP/mkwmp)**: updates now come from there. The old address still leads to it.
- **One server list for every Infinity game**: the mod reads it from Infinity's directory (and the old one if that is not there); servers announce themselves to it.

---

**mkwmp 1.8.0**: Mario Kart World 1.9.0, alongside 1.8.0.

- **Mario Kart World 1.9.0** (mkw-recomp 0.1.22) plays online, on MKWMP servers and on Nextendo Network. 1.8.0 keeps working. Players meet only players on the same version: 1.9.0 changed the courses, so mixed races cannot work.
- **Any mkw-recomp from 0.1.20 on**: a newer mkw-recomp release no longer needs a new mod.
- **Hosting a server?** Update it to this version so 1.9.0 players are kept apart from 1.8.0 ones.
- **"Your PC can't keep up"**: online, a toast tells you when the race runs slower than real time on your PC (mkw-recomp 0.1.22).
- **Options › Support**: Found a Bug? makes a zip with everything a report needs (private details removed) and opens the bug form; Debug Mode and the Performance log are here too.
- **Offline play is untouched**: nothing of the mod runs in the game until you choose Online Play.

---
**mkwmp 1.7.2**: no freeze the first time a new area loads, and What's New in the mod's options.

- **No more freeze the first time a new area loads** (Windows). With the mod on, even offline, the game could freeze for a moment once per boot when a new area loaded, typically at the first item boxes of a race with many karts around. The mod's crash reporter slowed down the way mkw-recomp loads the game's memory. It no longer does; real crashes are still recorded.
- **What's New**: Mods › MKWMP › Options › What's New shows what changed in each version, a card per release, newest first. Press a card for its full notes.

---
**mkwmp 1.7.1**: smoother online play. No more freezes when players join or a race starts, and fewer connection errors.

- **No more freezes online.** The game could freeze for up to a second or two when a player joined, a match was being set up or a race started, and sometimes other players then dropped you. The mod was writing its log on the game's own threads, and a slow drive (or an antivirus scan, a synced folder, an SD card) held the game while it wrote. The log is now written in the background.
- **Fewer connection errors.** A short network hiccup on your side made the game think its connection was broken, and it could end the session with a communication error. The mod now tells the game to try again instead.
- **Better bug reports.** `mkwmp.log` now names any call that holds the game for 50 ms or more, and the exact network error when one happens.

---
**mkwmp 1.7.0**: the mod alone. Nextendo Room IDs with letters, updates with nothing to close, Paste, and Nextendo Network by default.

- **Releases are now the mod and the server only.** Install `mkwmp-mod-1.7.0.zip` below into mkw-recomp's `mods` folder (mkw-recomp 0.1.21 or newer). Step by step: [Play MKWMP on mkw-recomp](https://github.com/anarqz/mkwmp/blob/main/docs/MKW-RECOMP.md).
- **Room IDs on Nextendo Network have letters, and now you can type them**: the game's Room ID entry opens the keyboard with letters instead of the number pad. On MKWMP servers it stays the number pad.
- **Updating from mkw-recomp's start screen needs nothing closed** (Windows): Options › About › Update downloads, checks and installs the new version at once, and your next Play runs it. Updating from the game still restarts it by itself.
- **Paste** (Windows): a Paste button under the friend code, server address and PIN fields.
- **Nextendo Network is the default network** for new players. If you already signed in on an MKWMP server with your PIN, you stay there; switch any time in Options › Servers.

---
**mkwmp 1.6.5**: MKWMP now lives inside mkw-recomp. Play with mkw-recomp 0.1.21 and the MKWMP mod; the launcher is no longer needed.

- **The launcher's interface was merged into [mkw-recomp](https://github.com/adriadam10/mkw-recomp)** (0.1.21: the new start screen and in-game menu). From this version the MKWMP launcher no longer starts the game: it shows how to move over, and your gamertag and PIN to bring along.
- **The mod is its own download: `mkwmp-mod-1.6.5.zip`** below. Extract it into mkw-recomp's `mods` folder, turn on the new interface (Settings › General › Interface › New), and sign in with your gamertag and PIN.
- **Step by step: [Play MKWMP on mkw-recomp](https://github.com/anarqz/mkwmp/blob/main/docs/MKW-RECOMP.md).**

---
**mkwmp 1.6.5-rc.1** (Alpha test version): MKWMP now lives inside mkw-recomp. Play with mkw-recomp 0.1.21 and the MKWMP mod; the launcher is no longer needed.

This is a test version for the Alpha channel (Settings › Updates › Update Channel). To go back, choose Stable: the launcher offers "Return to Stable".

- **The launcher's interface was merged into [mkw-recomp](https://github.com/adriadam10/mkw-recomp)** (0.1.21: the new start screen and in-game menu). From this version the MKWMP launcher no longer starts the game: it shows how to move over, and your gamertag and PIN to bring along.
- **The mod is its own download: `mkwmp-mod-1.6.5-rc.1.zip`** below. Extract it into mkw-recomp's `mods` folder, turn on the new interface (Settings › General › Interface › New), and sign in with your gamertag and PIN.
- **Step by step: [Play MKWMP on mkw-recomp](https://github.com/anarqz/mkwmp/blob/main/docs/MKW-RECOMP.md).**

---
**mkwmp 1.6.4**: mkw-recomp 0.1.20-mkwmp, with its memory leak fix and racing wheels.

- **mkw-recomp 0.1.20-mkwmp**, MKWMP's build of 0.1.20, installed by the launcher (same game, nothing to set up again): game 1.8.0 at 1440 no longer runs Windows out of memory after 10 to 40 minutes, 2-player split screen renders at the resolution you chose, and fewer black scenes and frozen menus on graphics cards with little memory.
- **Racing wheels**, new in Settings › Controls: steering with the wheel, its rotation and lock, the pedals and paddles, and force feedback. Calibrate the pedals in the game's own menu with the wheel connected.
- **Report a bug on mkw-recomp's start screen** opens MKWMP's bug form, instead of a missing page.
- **Bug reports in Debug mode** keep the start of the game's log.

---
**mkwmp 1.6.3**: 1.6.2 closed at start on some Windows PCs; fixed.

- **The launcher starts again on PCs where 1.6.2 closed at once** (PCs with a Wine registry key or setting, often left by another program): 1.6.2 closed at start there and went back to 1.6.1. With 1.6.3 they also get the full frame rate fix of 1.6.2.
- **No empty Wine registry key left behind** on Windows.

---
**mkwmp 1.6.2**: full frame rate on Windows PCs the launcher took for Linux.

- **Full frame rate on some Windows PCs**: a Windows PC with leftovers of Wine installed was taken for Linux (Proton), and the game ran at half its frame rate there. Now only a real Wine or Proton counts.

---
**mkwmp 1.6.1**: Nextendo room codes, mkw-recomp 0.1.19-mkwmp, 60 FPS offline again.

- **Nextendo private rooms**: showing a room's code no longer closes the game.
- **Room codes on the in-game page**: a centred number pad on MKWMP servers, the keyboard with letters on Nextendo.
- **mkw-recomp 0.1.19-mkwmp**, MKWMP's build of 0.1.19, installed by the launcher (same game, nothing to set up again). New in Settings: Mute, Join left and right Joy-Con, Free textures between races, and Vietnamese, Ukrainian, Indonesian, Arabic and Hindi. Virtual core gate now shows its real state.
- **60 FPS offline again**: offline, the game runs as it does without the mod.
- **The launcher comes back in front** when the game closes, and rests while it is hidden behind the game.
- **Crash screen** says when Windows ran out of memory and how to fix it; bug reports always fit GitHub's 25 MB limit.

---
**mkwmp 1.6.1-rc.1** (Alpha test version): Nextendo room codes, mkw-recomp 0.1.19-mkwmp, 60 FPS offline again.

This is a test version for the Alpha channel (Settings › Updates › Update Channel). To go back, choose Stable: the launcher offers "Return to Stable".

- **Nextendo private rooms**: showing a room's code no longer closes the game.
- **Room codes on the in-game page**: a centred number pad on MKWMP servers, the keyboard with letters on Nextendo.
- **mkw-recomp 0.1.19-mkwmp**, MKWMP's build of 0.1.19, installed by the launcher (same game, nothing to set up again). New in Settings: Mute, Join left and right Joy-Con, Free textures between races, and Vietnamese, Ukrainian, Indonesian, Arabic and Hindi. Virtual core gate now shows its real state.
- **60 FPS offline again**: offline, the game runs as it does without the mod.
- **The launcher comes back in front** when the game closes, and rests while it is hidden behind the game.
- **Crash screen** says when Windows ran out of memory and how to fix it; bug reports always fit GitHub's 25 MB limit.

---
**mkwmp 1.6.0**: real-time cheat checks, the in-game page in the launcher's look with mkw-recomp's settings and Friends, Previous Races (last 5, 48 h), no cheating settings online.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it. **Nextendo Network support in MKWMP is still experimental.**

- **In-game page** (Shift+Tab, your pad shortcut, F1 or Esc) over the running game: Game, Current Lobby, and mkw-recomp's Screen, Graphics, Sound, Controls, General and Advanced settings, drawn like the launcher. Notifications at the top right.
- **Real-time cheat checks** in online races: too many Lightning, a Lightning too early, a speed far above the legal one held for seconds. A clear case is announced in the game, marked in Current Lobby and added to Copy Report. New checks: play with Debug mode on (Settings › Support) to help confirm them.
- **Name changes announced at once** (the same Player ID under another name).
- **Current Lobby** and **Previous Races** (only the last 5 races, each kept 48 hours on this PC, never sent anywhere).
- **Friends in the game** (Y): requests, presence, add a friend with the on-screen keyboard.
- **No cheating settings online**: Turbo, Freeze keys, Same randomness, input scripts and a logic rate other than 60 are turned off before going online; online play is refused if one comes on.
- **mkw-recomp 0.1.18-mkwmp**, MKWMP's build of 0.1.18, installed by the launcher (same game, nothing to set up again).
- **"Found a Bug?"** opens the issue only from its button.

---
**mkwmp 1.5.4**: Previous Races, and your Nextendo username everywhere.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it. **Nextendo Network support in MKWMP is still experimental.**

- **Previous Races** (friends panel, Settings › Profile): your online sessions, every player with the ID the server gave them, every name each one used, and "Copy Report". A player who renames between races is flagged. Kept on this PC for 30 days, never sent anywhere by itself.
- **Your Nextendo username everywhere** in the launcher, with your Nextendo picture: the name other players see in races.

---
**mkwmp 1.5.4-rc.1** (Alpha test version): Previous Races, and your Nextendo username everywhere.

This is a test version for the Alpha channel (Settings › Updates › Update Channel). **Nextendo Network support in MKWMP is still experimental.** To go back, choose Stable: the launcher offers "Return to Stable".

- **Previous Races** (friends panel, Settings › Profile): your online sessions, every player with the ID the server gave them, every name each one used, and "Copy Report". A player who renames between races is flagged. Kept on this PC for 30 days, never sent anywhere by itself.
- **Your Nextendo username everywhere** in the launcher, with your Nextendo picture: the name other players see in races.

---
**mkwmp 1.5.3**: players in lobbies on Home, controllers in the overlay, Debug mode.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it. **Nextendo Network support in MKWMP is still experimental.**

- **"In lobbies: N"** on the Play card: the players racing right now on Nextendo (or seated on your MKWMP server).
- **Switch Pro Controller, Joy-Con and DualSense in the overlay** over a running game, Home button back to the game, and button hints that match your controller.
- **Debug mode** in Settings › Support: a detailed trace of the next games for bug reports; PLAY asks each time.

---
**mkwmp 1.5.3-rc.1** (Alpha test version): players in lobbies on Home, controllers in the overlay, Debug mode.

This is a test version for the Alpha channel (Settings › Updates › Update Channel). **Nextendo Network support in MKWMP is still experimental.** To go back, choose Stable: the launcher offers "Return to Stable".

- **"In lobbies: N"** on the Play card: the players racing right now on Nextendo (or seated on your MKWMP server).
- **Switch Pro Controller, Joy-Con and DualSense in the overlay** over a running game, Home button back to the game, and button hints that match your controller.
- **Debug mode** in Settings › Support: a detailed trace of the next games for bug reports; PLAY asks each time.

---
**mkwmp 1.5.2**: real friend names in game, Nextendo profile pictures, and more controllers in the launcher.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it. **Nextendo Network support in MKWMP is still experimental.**

- **Real friend names inside the game on Nextendo**, instead of "Friend 1", "Friend 2"…
- **Nextendo profile pictures** for your friends and yourself in the friends panel, on Home and on your account card.
- **Switch Pro Controller, Joy-Con and DualSense** now work in the launcher even when Windows does not see them as an Xbox controller.

---
**mkwmp 1.5.2-rc.1** (Alpha test version): real friend names in game and profile pictures on Nextendo.

This is a test version for the Alpha channel (Settings › Updates › Update Channel). **Nextendo Network support in MKWMP is still experimental.** To go back, choose Stable: the launcher offers "Return to Stable".

- **Real friend names inside the game on Nextendo**, instead of "Friend 1", "Friend 2"…
- **Nextendo profile pictures** for your friends and yourself in the friends panel, on Home and on your account card.

---
**mkwmp 1.5.1**: Nextendo friends, ghosts, and an Alpha update channel.

**Nextendo Network support in MKWMP is still experimental**: races work, while friends inside the game, groups and ghosts are new and not fully tested yet. If something goes wrong, MKWMP servers remain available in Settings › Online.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it.

- **Nextendo friends in the friends panel**: add by friend code, accept or decline requests, see who is online or playing, favorite, remove or block, and add players you met in recent races.
- **Friend notifications and presence on Nextendo**, with a "Show Me Online to Friends" switch in Settings › Nextendo.
- **Friends inside the game on Nextendo**: they appear in the game's friend list (as "Friend 1", "Friend 2"… for now).
- **Ghosts on Nextendo**: time trial ghost downloads and uploads.
- **Update channel**: Settings › Updates › Stable or Alpha (test versions). Leaving Alpha offers "Return to Stable".

---
**mkwmp 1.5.0**: play online on Nextendo Network.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it.

- **Sign in with Nextendo** (or create an account) and race online on Nextendo Network. You sign in on nextendo.network in your browser; the sign-in stays on your device and is never sent to MKWMP servers.
- **Nextendo first**: the welcome and Home lead with Nextendo. Your Nextendo account and friend code are on Home and in Settings › Nextendo.
- **MKWMP servers remain an alternative**: Settings › Online › "Use MKWMP Servers Instead". Players already on an MKWMP server stay on it, with an invitation to try Nextendo.
- On Nextendo, voice, camera and MKWMP friends are not available (MKWMP-server features).

---
**mkwmp 1.4.9**: a roomier Mods page, with filters and a mod panel beside the list.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it.

- **Get Mods, From Link and From Zip in one line** at the top of Mods, so your list starts right under them.
- **Filters**: "Installed" has chips for All, On, Off, and Updates while one of your mods has one.
- **Update and Options on each mod's line**, where they apply. Turn All Off is Y in the bottom bar.
- **A mod opens beside the list**: its switch, options and details slide in from the right; Y uninstalls it, B closes it. A mod you just installed opens there too.

---
**mkwmp 1.4.8**: mkw-recomp's start screen is yours again, and Home has four cards.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it.

- **mkw-recomp's start screen is no longer locked on Skip** (Settings › General). It is back to mkw-recomp's default, Automatic: starting mkw.exe yourself on a PC shows it again, and you can pick Always, Automatic or Skip. Play from the launcher still goes straight into the game.
- **Home: four cards.** Play, Get Mods (the mod store), Checklist (ready to play, or what is in the way) and What's New. The bar has Mods again, your own mod list, with a dot when one of your mods has an update; the checklist moved to its card.
- **Mods page.** The ways to get a mod are at the top, above your mods.
- **Get Mods page.** A Mods button goes to your own mods, and the mature-pictures button is an eye (crossed out while they are blurred).

---
**mkwmp 1.4.7**: mkw-recomp 0.1.18 is required, the launcher now updates an mkw-recomp you installed yourself, and Home is tidier.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it.

- **mkw-recomp 0.1.18 is required.** MKWMP runs only on mkw-recomp 0.1.18. Play is refused on an earlier version, and the MKWMP mod turns itself off on one, also when the game is started outside the launcher.
- **Your own mkw-recomp is updated too, where it is.** If you picked an mkw-recomp you installed yourself (0.1.15, 0.1.16 or 0.1.17), the launcher now brings it to 0.1.18 in that same folder. Your game, its setup, saves, mods and settings stay, and the game code is not rebuilt. Before, such an install stayed on 0.1.17.
- **The update is not optional.** When mkw-recomp is not 0.1.18, the launcher opens the update card by itself and runs it; Play opens it too. It asks again whenever the version goes wrong, also when mkw-recomp's own updater moved it.
- **mkw-recomp's update check is on again** (Settings › General). The launcher turns it back on once; after that it is your choice.
- **Open mkw-recomp.** A new row in Settings › Game opens mkw-recomp's own start screen instead of the game: its settings, game files, mods and tools.
- **Home: Play, Mods, What's New.** The cards are Play, Mods and What's New; Friends and the checklist stay in the bar below, which no longer has Mods and Updates. A new MKWMP shows on the What's New card with a pink badge (New, the download's percentage, Ready or Failed) and a progress bar, and the card opens the update.

---
**mkwmp 1.4.6**: mkw-recomp 0.1.18, which fixes the game closing silently on some Windows 11 PCs, and DLSS, FSR 3.1 and HD vibration that download themselves.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it. It then updates mkw-recomp 0.1.17 to 0.1.18 in place: the game code is not rebuilt.

- **mkw-recomp 0.1.18** by Adrià. It fixes the game closing silently on some Windows 11 PCs right after it starts (error 0xC0000409). Your game, its setup, saves, mods and settings stay. 0.1.17 still plays online.
- **DLSS, FSR 3.1 and HD vibration download themselves.** Picking NVIDIA DLSS, AMD FSR 3.1 or their frame generation in Settings › Graphics, or HD vibration in Settings › Controls, downloads the library it needs next to mkw.exe from its official source (NVIDIA, AMD or RenHDrum), checked against mkw-recomp's own list. It works at the game's next start. DLSS is downloaded only on a PC with an NVIDIA card. A library you already put there is kept.
- **New game settings from 0.1.18.** Settings › Controls: HD vibration (RenHDrum), the game's two-band vibration on player 1's DualSense, Pro Controller, Xbox One S or Steam Controller. Settings › Advanced: VRAM pressure eviction and Video memory log, the two settings mkw-recomp asks players to try if the game gets slower the longer they play (its issue #481). All three are off by default.

---

**mkwmp 1.4.5**: after a failed update you can still play, offline.

The launcher installs this update by itself from 1.4.4. From 1.4.3, accept the update when it offers it.

- **After a failed update, play offline.** If an update can't be downloaded or installed, the card offers Try Again, Continue Offline and Quit. Continue Offline lets you play offline until you close the launcher; online play waits for the update ("Update MKWMP to play online"), and Try the Update Again is on Home, in the friends panel and in Settings. The launcher asks again the next time it opens. Your server, PIN and choices are kept.

---

**mkwmp 1.4.4**: touch that works, smoother scrolling, tidier Online and Voice & Camera settings, and updates that install themselves.

The launcher updates itself from 1.4.x: accept the update when it offers it. From this version on you won't be asked again: a new version is downloaded and installed by itself.

- **Updates install themselves.** When a new MKWMP is out, the launcher downloads it at once and installs it before you play: Install and Restart, or it does it by itself after a few seconds. It never restarts under a running game (it installs when the game closes), and without a connection you play as before. If an install fails you can try again or carry on for now. "Update Automatically" is gone from Settings.
- **Touch: a drag scrolls, a tap taps.** Buttons and list entries act when you lift your finger, and only if you didn't drag: starting a drag on a button now scrolls the list instead of pressing it. The file picker's list can be dragged on a Steam Deck too.
- **Smoother, faster scrolling.** Holding a direction, spinning the wheel or using the right stick moves a list in one even motion instead of small jumps, and everything scrolls a bit faster.
- **Choose a Server in two columns.** The server list scrolls on its own at the left; the address, the server's answer and Connect are at the right. With a controller: A on a server, A again to go on.
- **Settings › Online, reorganized.** The server is one row with its status and Disconnect; right below it are Privacy Policy, Report Abuse and a new Connect to Another Server.
- **Report Abuse** (it was "Report Voice Abuse" under Voice & Camera) is now a page of its own under Settings › Online.
- **One privacy page.** The Privacy Policy row shows whether you accepted it (a mark and "Accepted" or "Not accepted") and opens the same page as the first setup: what the server keeps, its policy, and under them the switch to accept or withdraw.
- **Settings › Voice & Camera, reorganized.** Voice and camera each start with one switch ("Use voice in private rooms", "Use camera in private rooms") with the device and its test under it. "See Friends' Cameras" is part of the camera switch; "Show My Camera" stays for seeing friends without being seen; mirroring your picture is on the Test Camera page.
- **What a switch turns off is hidden**, not greyed out: with voice or camera off, their devices and tests are not shown.
- **Text boxes**: the grey hint is exactly where your typing starts.
- **Friends panel and file picker** no longer sit behind the bottom bar; each shows its own button hints.

---
**mkwmp 1.4.3**: the official mkw-recomp 0.1.17, new graphics options, and the fix for the crash when a 4th player joins.

The launcher updates itself from 1.4.x: accept the update when it offers it, then accept the mkw-recomp update and the quick Set Up Again (the game code is not rebuilt).

- **Fixed: the crash when a 4th player joins a room.** MKWMP's own pause-menu voice marks read the game's player list wrongly from the 4th player on; they are gone.
- **MKWMP no longer draws anything in the game**: no voice marks or mute keys in the pause menu, no pop-ups, no tabs in mkw-recomp's menu, no camera name tiles. Everything is set in the launcher. There is no muting for now (players muted before stay muted; unmute them in Settings › Voice & Camera).
- **mkw-recomp: the official 0.1.17** by Adrià, in place of MKWMP's build: what online play needed is now in it. Your game, saves, mods and settings stay.
- **New game settings from 0.1.17**: AI upscaling (NVIDIA DLSS on RTX cards or AMD FSR 3.1), upscaling quality, frame generation, NVIDIA Reflex, shadow map, and "first controller to player 2". All off by default. DLSS and FSR 3.1 need their libraries next to mkw.exe, which mkw-recomp does not ship.
- **Steam Deck and Linux**: the controller is found at start and NVIDIA cards no longer crash at loading under Proton (both handled by the launcher and the mod now); the overlay comes to the front on KDE Plasma.
- **Controls**: the launcher and the game agree on the button layout (Switch, Xbox, Automatic), and mkw-recomp's own menu shortcut never takes your overlay shortcut's buttons.

---

**mkwmp 1.4.2**: a Ready to Play checklist, your own overlay button, smoother scrolling and touch, and a tidier Mods list.

The launcher updates itself from 1.4.0 and 1.4.1: accept the update when it offers it. Coming from 1.3, follow the 1.4.0 instructions further below.

- **Ready to Play checklist.** Home's dock, Settings › Game, and Play when something is missing open a page listing what the game needs: mkw-recomp in the version MKWMP needs, your copy of the game, game version 1.8.0, the game set up on this device, MKWMP's files in the game, launcher updates and, online, server and sign-in. Each row has a button that fixes it. Play stays off until every row is ready.
- **Set the game up again.** Rebuild the game from your copy from Settings › Game or the checklist (saves, mods and settings stay). The launcher also notices when your copy changed since it was set up and asks you to set it up again.
- **Choose the button that opens MKWMP in the game.** Settings › Game › Overlay Shortcut: Guide or Select + Start (as before), Guide, Select + Start, hold Select, hold Start, L3 + R3, LB + RB + Start, Select + LB, Select + RB. Each choice says what it may clash with (Guide opens Steam's menu or Xbox Game Bar). On a Steam Deck, hold Select is a good pick.
- **Smoother, faster scrolling, and touch.** About a third faster per wheel step with a smooth glide, touchpads in small steps, the right stick scrolls; drag and flick lists with a finger.
- **Switch button layout in the launcher too**: with the game's Switch layout, the right button confirms.
- **Contrast**: the dark theme stands out more, and Settings › Appearance › Contrast sets it.
- **Mods list**: one compact line per mod with its size, a switch on each row, and Turn All Off / Turn All Back On.
- **Credits**: Settings › About links to mkw-recomp, its creator Adrià, its license and the source of MKWMP's build.
- **Server**: the crash some players saw about an hour into a session (often noticed when a 4th player joined) was fixed on the official server on 2026-11-21; servers you host get the same fix with this release's server.

---

**mkwmp 1.4.1**: privacy fixes for the new launcher and the mod.

The 1.4.0 launcher updates itself to 1.4.1: accept the update when it offers it. Coming from 1.3, follow the 1.4.0 instructions below.

- **No more "location in use".** Windows no longer shows the location icon for the launcher. The Wi-Fi bars in the top bar used to read the network's name, which Windows counts as location; they now use Windows' signal bars.
- **"Show closest to me"** over the server list (Settings › Online and the first setup). On, the launcher measures the delay to each listed server while the list is on screen and shows the nearest first. Off, no server is measured and the list keeps the directory's order. Your location is never used.
- **Microphone and camera only during friend-room races.** The mod opens your microphone and camera only in a friend room with voice or camera on, and closes them when you leave the room or the game. Before, the camera could open for the game's "Use the camera?" question in the menus. The launcher's own microphone and camera tests stop when you leave the page or switch to another window.
- **The server line counts players.** Home shows the players out of the seats, 0/50, not the free seats.

---

**From 1.4.0**

**mkwmp 1.4.0**: a new launcher. It sets the game up for you, plays offline first, and has a server browser, mods and an in-game overlay.

**Coming from 1.3: download this one by hand.** 1.3 can't update itself to the new launcher. Unzip `mkwmp-1.4.0-windows-x64.zip` into the same folder as your 1.3: it keeps your gamertag, PIN, server and choices. Then delete the old `mkwmp-launcher.exe`. On a Steam Deck, run `curl -fsSL https://anarqz.github.io/mkwmp/install.sh | bash` in Desktop Mode (Konsole) with Steam closed: it does all of this and keeps your 1.3 settings.

- **Game setup built in.** Point the launcher at your own copy of the game (1.8.0: a .nup, an .nx or a folder). It downloads mkw-recomp 0.1.16-mkwmp.1 (checked by its hash; the no-AVX2 build on CPUs that need it), builds the game (about 4 minutes of compiling, then shaders), installs the MKWMP mod and keeps everything next to itself (portable: nothing in AppData). Settings › Game can switch to another copy of yours later, usually in seconds.
- **Offline first.** Once it's set up, the game plays without an account. Online is one choice away.
- **Server browser.** Public servers list themselves in the server directory; the launcher shows them nearest first, with latency and free seats. Or type the address a host gave you.
- **Friends, voice and camera** in private friend rooms only, as in 1.3.
- **In-game overlay** (mkw-recomp 0.1.16-mkwmp with the mod): Guide (Home) or Select + Start pauses the game and opens the launcher over it: friends, settings, Quit game.
- **Mods:** browse and install from GameBanana, or from a .zip, .7z or .rar; switch mods on and off; mods with options get their own page. Plugin mods ask before they run code; mods that change the game's code stay on mkw-recomp's own Mods page. Every player's save is backed up before you play with a new set of mods.
- **Privacy on the server.** After you sign in, the launcher shows the server's own privacy policy, and the server records which version you accepted. You're asked again when it changes.
- **Made for a controller**, a keyboard or a mouse, in 15 languages, light or dark, full screen or in a window. The launcher (`mkwmp.exe`) updates itself with `updater.exe`.
- **Crash reports.** After a crash the launcher offers a report: a zip on your Desktop (no PIN or keys) and a prefilled GitHub issue.

**This release has two downloads:** `mkwmp-1.4.0-windows-x64.zip` (the launcher, also for the Steam Deck through Proton) and the server, `mkwmp-server-1.4.0.zip` (`server` for Linux, `server.exe` for Windows). `SHA256SUMS` and `SHA256SUMS.sig` sign both.

For people hosting a server:
- The program is now called `server` (`server.exe`): `server host`, `server seat` (the seat API, was `mkwmp server`; `server server` still works), `server lobby`, `server beholder`, `server admin`.
- **One command sets up a Vultr VM:** `curl -fsSL https://anarqz.github.io/mkwmp/deploy-mkwmp-server.sh | sudo bash` installs the signed server, the services, the firewall and your privacy policy, and lists the server in the directory. Re-run it to update. Guide: https://anarqz.github.io/mkwmp/host.html
- `[privacy] enforce = true` now makes sense: 1.4.0 launchers accept the policy on the server. Leave it off until your players have 1.4.0.

---

**From 1.3.1** (**mkwmp 1.3.1**: mkw-recomp 0.1.16, and the server side of what's coming next.)

- **mkw-recomp [0.1.16-mkwmp.1](https://github.com/anarqz/mkw-recomp/releases/tag/v0.1.16-mkwmp.1)** is the recommended version: MKWMP's build of mkw-recomp 0.1.16, with the camera. Its setup now also runs under Wine/Proton. If your CPU has no AVX2, take the `-noavx2` zip. The official **0.1.16** is supported too, as well as 0.1.15-mkwmp, 0.1.15, 0.1.13, 0.1.12 and 0.1.10. The MKWMP mod works with 0.1.15 and newer. Coming from 0.1.15-mkwmp, open mkw-recomp once and let it finish its setup: the launcher tells you when that's needed.
- The launcher passes the server's room details (which lobby, who's in it) to the game, so crash reports can say which room a crash happened in.

For people hosting a server:
- `GET /privacy` serves your privacy policy (`[privacy] file`; a generic default otherwise), and the server records which version each player accepted. The next launcher (1.4.0) asks players to accept it; `[privacy] enforce = true` then refuses seats to players who haven't. Leave it off while your players are on 1.3.x.
- `[announce]` lists your server in a server directory (a "beholder"), which the next launcher shows as a server browser. `mkwmp beholder` runs a directory yourself. See [HOSTING](https://github.com/anarqz/mkwmp/blob/main/docs/HOSTING.md).
- `GET /ping` for the launcher's latency check.
---

**From 1.3.0** (**mkwmp 1.3.0**: camera and voice chat in friend rooms, the MKWMP mod for mkw-recomp, and mkw-recomp 0.1.15.)

- **Voice chat now works only in friend rooms** (ONLINE → FRIENDS), for everyone in the room. Matchmade lobbies have no voice chat any more. This is a server change, so it applies to every launcher version, 1.2.0 included.
- **Camera in friend rooms.** With the MKWMP mod on game 1.8.0, turn your camera on and the mutual friends in your room (each of you on the other's friend list) see you above your kart, up to 4 faces each. It's off by default: turn it on under Mods → MKWMP → Options (or the in-game settings, Camera tab), then answer yes when the game asks at Online Play. Pictures are relayed live and never recorded. Muting a player hides their camera and stops yours going to them. Report camera abuse from the same Camera settings. On Linux (the mod's native build) the camera can only send a test pattern for now: webcam capture is Windows-only.
- **The MKWMP mod.** `mkwmp-mod.zip` is MKWMP as a mod for mkw-recomp 0.1.15 and 0.1.15-mkwmp: unzip it into the `mods/` folder of mkw-recomp's data folder (you get `mods/mkwmp/`), then on the start screen open Mods, tick MKWMP, and in its Options confirm you're 18+ and sign in or register. When the mod is enabled, the launcher takes its own game patch (`winmm.dll`) out of the game folder and says "MKWMP runs as a mod in this game": the mod wins. You can keep using the launcher for your gamertag, friends and PLAY.
- **mkw-recomp [0.1.15-mkwmp](https://github.com/anarqz/mkw-recomp/releases/tag/v0.1.15-mkwmp)** is the recommended version: MKWMP's build of mkw-recomp 0.1.15, which the camera needs. The official **0.1.15** is supported too, as well as 0.1.10, 0.1.12 and 0.1.13 (without the mod or the camera). Coming from the official 0.1.15, or moving to it, open mkw-recomp once and let it finish its setup: the launcher tells you when that's needed.
- Players on 1.2.0 and 1.3.0 play and talk together in friend rooms. Only players with the mod see cameras.
- The [privacy policy](https://anarqz.github.io/mkwmp/#privacy) now covers the camera.

For people hosting a server: update it to turn matchmade voice off and relay friend-room cameras (`[lobby] video = false` turns cameras off). `mkwmp admin reports` shows whether a report is about voice or camera.

---

**From 1.2.0** (**mkwmp 1.2.0**: privacy, 18+, voice-chat reports. No game change.)

- **For adults (18+).** The launcher asks you to confirm you're 18 or older and accept the [privacy policy](https://anarqz.github.io/mkwmp/#privacy) before it registers a gamertag, signs in or plays. Until you do, it doesn't contact the server. The box stays in SETTINGS > PRIVACY.
- **Report voice-chat abuse.** SETTINGS > REPORT VOICE ABUSE (or REPORT next to a player you muted): pick what happened, add a few words, send. The server's host reviews it. You can have one report waiting at a time, and withdraw it while it waits.
- **DELETE MY ACCOUNT** in SETTINGS > PRIVACY deletes your gamertag, PIN, friends and the reports you filed from the server.
- **Unused gamertags are deleted after a month** (was 6 months), with their friends. If yours was and the name is still free, the launcher registers it again with your PIN the next time you open it.
- Ctrl+V pastes into the launcher's text fields (gamertag, PIN, server, friends). Thanks, Fraustiz (#12).
- The DONATE button is gone.

For people hosting a server: `mkwmp admin reports`, `close-report` and `delete-report` review voice-chat reports ([HOSTING](https://github.com/anarqz/mkwmp/blob/main/docs/HOSTING.md)). Update your server before your players update their launchers.

---

**From 1.1.1** (**mkwmp 1.1.1**: launcher fix.)

- If another MKWMP launcher is still running (for example the old one right after an update), the new launcher waits for it to close instead of running beside it. Until the old one is gone, PLAY says "Another MKWMP launcher is running: close it". Before this fix, Online Play could bounce back to the menu until you restarted.

---

**From 1.1.0** (**mkwmp 1.1.0**: game 1.8.0 support, and mkw-recomp 0.1.13 (recommended).)

- **Game 1.8.0.** MKWMP now plays game version 1.8.0 as well as 1.0.0. Players only meet others on the same game version: matchmaking, friend rooms and Room IDs keep 1.0.0 and 1.8.0 apart, because the two versions can't play together. To move to 1.8.0, apply the 1.8.0 update to your own game in mkw-recomp; MKWMP doesn't include any game data. The new 1.8.0 modes Clutch 24 and Clutch Survival 24 aren't available yet.
- **mkw-recomp 0.1.13** is the recommended version. 0.1.10 and 0.1.12 still work.
- The launcher refuses to start a game version MKWMP doesn't support, instead of letting the game patch run on it.
- SAVE LOGS FOR A BUG REPORT also collects `mkwmp-game.log`, which the game writes when mkw-recomp's start screen is open.

---

**From 1.0.2** (**mkwmp 1.0.2**: mkw-recomp 0.1.12 support.)

- **mkw-recomp 0.1.10 or 0.1.12.** The launcher now also accepts mkw-recomp 0.1.12. Support for it is new: online matches between two players on 0.1.12 work, but a match between 0.1.12 and 0.1.10 players hasn't been tested yet, so play with friends on the same version. If a match goes out of sync, tell us in an issue. 0.1.11 isn't supported.
- If you use mkw-recomp 0.1.12's "choose game folder", SAVE LOGS FOR A BUG REPORT finds the game's log in that folder.

---

**From 1.0.0** (**mkwmp 1.0.0**: online races, battles and friend rooms for MKW on community servers, with lobby voice chat.)

Download one zip and unzip it anywhere:

- **Windows:** `mkwmp-1.3.0-windows-x64.zip`. Open `mkwmp/mkwmp-launcher.exe`.
- **Steam Deck / SteamOS / Linux:** `mkwmp-1.3.0-linux-x64.zip`. On a Steam Deck, one command in Desktop Mode installs it and adds it to Steam: `curl -fsSL https://anarqz.github.io/mkwmp/install.sh | bash`.

`README.txt` inside each zip has the steps.

What's in it:

- **Matchmade races and battles**, start to finish, with any number of lobbies: they open as players arrive and close when they empty. After a match you go back into your lobby.
- **Friend rooms.** Create a room and have friends join it from their friend card, or by its Room ID with the on-screen keypad (SEARCH GROUP ID).
- **Voice chat** with the players in your lobby, with echo cancelling and noise suppression. Pick your microphone and output in the launcher's SETTINGS. Mute players from their menu in the game's lobby.
- **Gamertags and friends.** Register a gamertag and get a 6-digit PIN, and use the PIN to play with the same gamertag on another device. Add friends by gamertag. The launcher shows each friend as playing, online or offline, and notifies you when they come online.
- **Game patch check.** The line under GAME FOLDER says whether the game patch is installed and is this version, checked by file content against signed checksums. PLAY waits until it is. SETTINGS > GAME PATCH has INSTALL and UNINSTALL. UNINSTALL removes every mkwmp file from the game folder.
- **Bug reports.** SETTINGS > SAVE LOGS FOR A BUG REPORT collects the launcher's and the game's logs, with no PIN or ticket in them, into a zip for a GitHub issue.
- **Host your own server.** `mkwmp-server` is the whole server in one program, for Windows or Linux ([README](https://github.com/anarqz/mkwmp#host-your-own-server)).

Since rc.3:

- The connection error right before each race is fixed.
- Friends' rooms show on the friend card, even when your friend came online after you.
- You go back into your lobby after a match.
- The Room ID field in the launcher is gone; type the Room ID in the game.
- The Steam Deck runs smoothly: the game patch logs much less.

Files:

- `mkwmp-1.3.0-windows-x64.zip` / `mkwmp-1.3.0-linux-x64.zip`: the launcher, the game patch, licenses and a README.
- `mkwmp-launcher-x86_64-*`, `winmm.dll`, `mkwmp-voice.dll`: the same files loose, for launchers that update themselves.
- `mkwmp-mod.zip`: MKWMP as a mod for mkw-recomp 0.1.15 / 0.1.15-mkwmp (`mkwmp/`, for the game's `mods/` folder).
- `mkwmp-server-x86_64-windows.exe` / `mkwmp-server-x86_64-linux`: the server, for hosting your own (`mkwmp-server host --help`).
- `SHA256SUMS` + `SHA256SUMS.sig`: checksums signed with the release key. The launcher verifies them before installing anything.

mkwmp is free software under the GNU GPL, version 3 or later. Setup guides: https://anarqz.github.io/mkwmp/
