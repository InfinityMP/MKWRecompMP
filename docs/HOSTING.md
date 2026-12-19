# Hosting mkwmp

An MKWRecompMP server runs the online services that MKW (under mkw-recomp) connects to, in place of the official ones. It is one program, `server`, with two parts, published with every release in `mkwmp-server-<version>.zip` (signed, like the mod) and as the Docker image `ghcr.io/infinitymp/mkwrecompmp-server`. The simplest way to run one is that image on any Linux machine: a small cloud VM, a home server, a NAS (section 1); without Docker, the setup script installs it on a Linux VM under systemd (section 3.1). `server host` runs both parts in one process (section 2); `server seat` and `server lobby` run them separately (sections 1 and 3):

| Part | What it does | Reached by | Ports |
| --- | --- | --- | --- |
| `server seat` | gamertags + PINs, friends, seats, queue, signed seat tickets | the MKWRecompMP mod, over HTTP(S) | TCP 7000 |
| `server lobby` | the game's online services: matchmaking, sessions, Gamesync, TURN relay, NAT check, voice chat and camera relay (friend rooms only) | the game, directly | TCP 8905, 8906, 8908; UDP 3478, 8907, 10025, 49152–49407 |

Gamertags, hashed PINs and friendships are kept in one SQLite file. Seats and queues live in memory: after a restart, players' mods rejoin on their own.

Two other services can be involved, and neither is needed to play:

- **A beholder** is a public directory of servers: the mod's server list (Options › Account › Advanced) comes from one. A server that isn't listed works the same; players type its address.
- **An Identity Provider** keeps the accounts (gamertag, PIN, friends) for several servers and games. Your server keeps its own accounts unless you tell it to use a provider's (section 4).

## 1. Docker on a Linux machine

Any Linux machine with Docker runs the server, x86-64 or 64-bit ARM: about US$5 a month of cloud VM runs one for dozens of players. Host networking is required, so the lobby sees each player's real address: Docker Desktop on Windows and macOS can't provide that (section 2).

### 1.1 A cloud VM (Vultr)

Skip this if you already have a Linux machine. You need a [Vultr](https://www.vultr.com) account, an SSH key, and five minutes.

**An SSH key.** You log in to the VM with a key, not a password. If you don't have one yet, on your own computer (Windows: PowerShell; macOS/Linux: a terminal):

    ssh-keygen -t ed25519 -C "mkwmp server"

Press Enter at each question to accept the defaults. Your public key is now in `~/.ssh/id_ed25519.pub` (Windows: `C:\Users\<you>\.ssh\id_ed25519.pub`). Add it at Vultr: Account → SSH Keys → Add SSH Key, and paste the contents of `id_ed25519.pub`. Never share `id_ed25519` (without `.pub`): it is the private half.

**The VM.** Pick a region close to most of your players: lag between players depends on their distance to each other, but the relay and the voice/camera relay run on this VM.

| | |
| --- | --- |
| Where | Deploy → Cloud Compute, **Shared CPU** (Regular) |
| Size | 1 vCPU, 1 GB RAM (about US$5/month) |
| Image | Ubuntu 24.04 LTS x64 |
| Login | your SSH key |
| Extras | IPv6 and automatic backups are optional |

When it's running, note its **public IPv4** address.

**The cloud firewall.** Vultr can filter traffic before it reaches the VM. Create a firewall with these **inbound** rules and attach it to the VM:

| Protocol | Port(s) | From | What |
| --- | --- | --- | --- |
| TCP | 22 | your IP (or anywhere) | SSH |
| TCP | 7000 | anywhere | the seat API: the mod signs in, takes seats (use 80 and 443 instead with a domain, 1.4) |
| TCP | 8905 | anywhere | the game's online services (NPLN, TLS) |
| TCP | 8906 | anywhere | Gamesync (the game's match data) |
| TCP | 8908 | anywhere | time-trial ghosts (HTTPS; `MKWMP_UGC_PORT`, 0 = none) |
| UDP | 3478 | anywhere | TURN relay, for players who can't connect to each other directly |
| UDP | 49152–49407 | anywhere | the TURN relay's sockets |
| UDP | 8907 | anywhere | voice chat and camera relay (friend rooms) |
| UDP | 10025 | anywhere | NAT check |

In Vultr: Network → Firewall → Add Firewall Group, add the rules (IPv4, and IPv6 if you enabled it), then on the group's **Linked Instances** tab add your VM. If the VM's own firewall (ufw) is on, open the same ports there too:

    ufw allow 7000,8905,8906,8908/tcp && ufw allow 3478,8907,10025/udp && ufw allow 49152:49407/udp

Outbound traffic must stay open: the VM downloads the image, and a public server announces itself to the directory over HTTPS. Log in with `ssh root@<public IPv4>` and go on with 1.2.

### 1.2 Start it

Install Docker with its Compose plugin ([Docker's guide](https://docs.docker.com/engine/install/); on a fresh VM, `curl -fsSL https://get.docker.com | sh` does it), then:

    mkdir mkwmp && cd mkwmp
    curl -fsSLO https://raw.githubusercontent.com/InfinityMP/MKWRecompMP/main/compose.yaml
    curl -fsSL -o .env https://raw.githubusercontent.com/InfinityMP/MKWRecompMP/main/.env.example
    nano .env                         # MKWMP_PUBLIC_IP, the name, the seat count; public or private (1.3)
    docker compose up -d

On Unraid, install it from Apps instead: search for MKWRecompMP. The template has the settings of `.env`, and the volume is the folder `/mnt/user/appdata/mkwrecompmp`: `privacy.md` goes there, and the backup is that folder. Updates come from the Docker tab. In this section's commands, `docker exec mkwrecompmp-server` takes the place of `docker compose exec server`, and `docker logs -f mkwrecompmp-server` of `docker compose logs -f server`. For HTTPS, see the reverse proxy paragraph of 1.4.

- `MKWMP_PUBLIC_IP` is the IPv4 address players reach the machine at: your public IP (a VM's public IPv4), or the LAN address for a LAN party. The game takes an address, not a host name.
- The first start creates, in the `mkwmp-data` volume:
  - `keys/`: the ticket signing key, the lobby's tokens, and the lobby's TLS certificate (self-signed, for the host names the game asks for);
  - `host.toml`: your settings;
  - `server.toml`: the config written from them;
  - `registry.db`: gamertags, PIN hashes, friends and voice-chat and camera reports;
  - `vr.db`: every player's VR, per gamertag and mode (written by the lobby; the shipped `mkwmp-lobby-rs.service` sets `MKWMP_VR_DB=/var/lib/mkwmp/vr.db`, its only writable place under `ProtectSystem=strict`; without it, `server lobby <config>` keeps it next to its config. If the file cannot be opened the lobby logs `ERROR vr store: memory only` and the VR is lost at the next restart).

  Later starts keep them, and write `server.toml` again from `.env`: what you add to it by hand is lost. Settings of your own (the `[table] key` ones in 1.6) go in `server.local.toml` in the volume, which every start merges into `server.toml`, its values first; copy it into the volume the same way as `privacy.md` (1.3).
- Open these ports in the firewall, and on a home router forward them to the machine: TCP 7000, 8905, 8906, 8908 and UDP 3478, 8907, 10025, 49152–49407.
- Players add `http://<MKWMP_PUBLIC_IP>:7000` in the mod (Options › Account › Advanced: the address of a server that is not listed), register a gamertag on your server, and press PLAY.
- Plain `http://` is fine on a LAN. On the internet, PINs and the lobby certificate would travel unencrypted, so use HTTPS (1.4).

**Check that it's up:** `curl http://<ip>:7000/seat/v1/status`. Logs: `docker compose logs -f server`.

A change to `.env` applies with `docker compose up -d`.

### 1.3 Private or public

| Server | In `.env` | Players |
| --- | --- | --- |
| **Private** (the default) | `MKWMP_ANNOUNCE=false` | add your address in the mod themselves |
| **Public** | `MKWMP_ANNOUNCE=true`, and `MKWMP_REGION` (a short tag such as `sa-east`, `us-east`, `eu-west`; may be empty); `MKWMP_PUBLIC_IP` must be a public address | see your server in the mod's server list (Options › Account › Advanced) |

A public server announces itself to the public directory, `https://beholder.infinitymp.dev` (`MKWMP_BEHOLDER` for another), with its name, address, region and how many seats are taken: no player data. Its name, `MKWMP_NAME`, is up to 32 letters, digits, spaces and `_ . -`. When the address, the name or the region can't be listed, the server stops at start and says which.

**Your privacy policy.** Players see it in the mod and accept it. Without your own they see the server's [default](https://github.com/InfinityMP/NobodyPlaysLonelyNow/blob/main/rust/identity/src/privacy-default.md). Write yours in Markdown so it's true for your server (who you are, how to reach you, how long you keep logs), then put it in the volume as `privacy.md`:

    docker compose cp privacy.md server:/data/privacy.md
    docker compose restart server

Every edit is a new version, and players are asked to accept it again.

### 1.4 A domain and HTTPS (optional, recommended)

Over plain `http://`, PINs travel unencrypted. With a domain:

1. Create a DNS **A** record, e.g. `mkw.example.net` → the machine's public IPv4. If your DNS is at Cloudflare, make it **DNS only** (grey cloud) at first, so the certificate can be issued.
2. Open TCP 80 and 443 (and you can close 7000).
3. Set `MKWMP_DOMAIN=mkw.example.net` in `.env` and run `docker compose --profile https up -d`. Caddy gets and renews a Let's Encrypt certificate, the seat API listens on the machine only, and a public server lists `https://mkw.example.net`.

Players then use `https://mkw.example.net`. The game's own ports (8905, 8906 and the UDP ones) keep going straight to the machine's IP: they don't use the domain.

Behind a reverse proxy of your own instead, leave `MKWMP_DOMAIN` empty and set `MKWMP_ENDPOINT` to the address players use, e.g. `https://mkw.example.net`. The seat server takes the player's address from the proxy's `Cf-Connecting-Ip` header (Caddy's block in `compose.yaml` sets it) only when the proxy connects from the same machine.

### 1.5 Updates, backups, logs

- **Update:** `docker compose pull && docker compose up -d`. It keeps gamertags, friends and keys. Restarting the lobby doesn't end running games. To stay on a given release, set `MKWMP_VERSION` (e.g. `2.0.7`) in `.env`.
- **Check an image** (optional): each one carries a signed record of the workflow run that built it from this repository. With the GitHub CLI: `gh attestation verify oci://ghcr.io/infinitymp/mkwrecompmp-server:latest -R InfinityMP/MKWRecompMP`.
- **Backup:** the `mkwmp-data` volume is everything. `registry.db` holds gamertags, PIN hashes and friends; `vr.db` (the lobby's) every player's VR; `keys/` is your server's identity (the ticket key, the lobby's certificate, the directory key). For a consistent copy, stop the server first:

      docker compose stop server
      docker run --rm -v mkwmp_mkwmp-data:/data -v "$PWD":/out debian tar czf /out/mkwmp-data.tgz -C /data .
      docker compose start server

  Keep backups private, and delete old ones: they hold your players' data. Vultr also offers automatic VM backups.
- **Logs:** `docker compose logs -f server`; Docker keeps the last 30 MB.

### 1.6 Admin

A setting named here as `[table] key` goes in `server.local.toml` (1.2) with the image or `server host`, and in `server.toml` itself in section 3.

**Gamertags** (from the machine running the server; for section 2 use `--config mkwmp-data/server.toml`; for section 3, `sudo -u mkwmp /opt/mkwmp/bin/server admin <...> --config /opt/mkwmp/config/server.toml`) can be listed, reserved, released and their PINs reset:

    docker compose exec server server admin list --config /data/server.toml
    docker compose exec server server admin register <name> --config /data/server.toml   # reserve + new PIN
    docker compose exec server server admin reset-pin <name> --config /data/server.toml
    docker compose exec server server admin release <name> --config /data/server.toml

**Voice-chat and camera reports.** Players report abuse from the MKWRecompMP mod's options (voice or camera); each player has at most one waiting, and `admin reports` shows which kind. Review them from the same machine:

    docker compose exec server server admin reports --config /data/server.toml          # open ones (or: closed, all)
    docker compose exec server server admin close-report <id> warned in DM --config /data/server.toml
    docker compose exec server server admin delete-report <id> --config /data/server.toml

**Bans.** A player whose game claims another name than its profile's (a modified client) is caught by the lobby. By default (`[lobby] ban_enforce = false`) it only logs `name spoofing (would ban)` (user, ussid, the two names' lengths, whether the claim is "Local", the seat's player count) and others still see the profile's name. With `ban_enforce = true` the lobby bans at once: the profile name for good, and for 14 days the address it played from and the address its seat was taken from. The banned player's mod only shows "This profile is banned from MKWMP servers." The lobby logs one `name spoofing` line (lobby, user, ussid, registered and claimed name, address); the seat server logs `seat: banned <name>`. Watch the `would ban` lines on real races before turning it on. Bans are kept in `registry.db`. To see them, lift one made by mistake, or ban by hand:

    docker compose exec server server admin bans --config /data/server.toml                 # name bans (permanent) and address bans (with their end)
    docker compose exec server server admin unban <name> --config /data/server.toml         # the name and every address banned with it
    docker compose exec server server admin unban <ip> --config /data/server.toml           # one address only
    docker compose exec server server admin ban <name|ip> [reason...] --config /data/server.toml

An unban reaches the lobby within `roster_secs` (10 s); the profile and its PIN are as they were. If the lobby and the seat server run apart (section 3), set `[lobby] ban_queue_file` (e.g. `lobby-bans-pending.json` next to the config) so a ban made while the seat server is unreachable survives a lobby restart; `server host` sets it, and so does the image.

To lock an abusive player out, `reset-pin` their gamertag (their PIN stops working; don't hand out the new one) and add it to `[registry] reserved_names` (then restart the server), so it never expires and nobody registers it. Don't `release` it: a free gamertag is registered again by the mod that still has its PIN. They can still register a new gamertag. Reports are deleted 90 days after they were filed.

**Mod versions.** Since 2.0.18 a server no longer refuses mods older than its own release: updating is required only
when a release breaks older mods, and its notes then say which minimum to set. `[seats] min_mod_version = "X.Y.Z"` is
that minimum: an older mod gets no seat, and mods from 2.0.8 or before (they don't send their version) are refused too.
The player's mod opens a page that says to update, with the Update button. Offline play still works. Players who
already have a seat keep it until they leave. `[seats] latest_mod_url =
"https://api.github.com/repos/InfinityMP/MKWRecompMP/releases/latest"` makes the server read the newest release every
10 minutes and require it (a forced update with every release); the higher of the two applies, and a test version
(`-rc.N`) above it is let in. `[seats] allow_dev_mods = true` seats
development builds of the mod (version `dev`): use it on test servers only.

**Voice and camera.** Voice chat and camera pictures are relayed only inside friend rooms; matchmade lobbies get none. A camera picture goes only to mutual friends in the room who asked for it (at most 4 each). The relay forwards both without decoding or storing them. `[lobby] video = false` turns cameras off on your server; `voice_port = 0` turns off both.

**Your players' data.** As the host you hold their gamertags, PIN hashes, friends and reports, and your logs can hold their IP addresses. The server's default [privacy policy](https://github.com/InfinityMP/NobodyPlaysLonelyNow/blob/main/rust/identity/src/privacy-default.md) is a starting point for your own: tell your players what you keep and for how long. Unused gamertags are deleted after `[registry] expire_days` (30). Backups you make hold the same data.

### 1.7 From the setup script

A VM set up with `deploy-mkwmp-server.sh` (3.1) has the program in `/opt/mkwmp` and everything else in `/var/lib/mkwmp`. The script keeps working; to move that server to the image instead, with its gamertags, keys and place in the server list:

1. Stop the old services: `systemctl disable --now mkwmp-seat mkwmp-lobby`, and `systemctl disable --now caddy` if you used `--domain`.
2. Install Docker and get `compose.yaml` and `.env` as in 1.2. Fill `.env` from `/var/lib/mkwmp/deploy.env`: `LAST_PUBLIC_IP` → `MKWMP_PUBLIC_IP`, `LAST_NAME` → `MKWMP_NAME`, `LAST_CAPACITY` → `MKWMP_CAPACITY`, `LAST_REGION` → `MKWMP_REGION`, `LAST_DOMAIN` → `MKWMP_DOMAIN`, `LAST_BEHOLDER` → `MKWMP_BEHOLDER`, `LAST_ANNOUNCE=yes` → `MKWMP_ANNOUNCE=true`.
3. Copy the data into the volume, then start (with `--profile https` if you set `MKWMP_DOMAIN`):

       docker compose create server
       docker run --rm -v mkwmp_mkwmp-data:/data -v /var/lib/mkwmp:/old:ro debian cp -a /old/. /data/
       docker compose up -d

4. The policy the script wrote in `privacy.md` says logs are deleted after 7 days; Docker keeps the last 30 MB instead (1.5). Correct it and copy it in again (1.3).
5. When players are back, remove the old program: `rm -rf /opt/mkwmp /etc/systemd/system/mkwmp-seat.service /etc/systemd/system/mkwmp-lobby.service /etc/systemd/journald.conf.d/mkwmp-retention.conf && systemctl daemon-reload`. Keep `/var/lib/mkwmp` as a backup for a while; the ufw rules the script made are the ones the image needs.

### 1.8 Troubleshooting

| Symptom | Check |
| --- | --- |
| The server stops right after starting | `docker compose logs server`: its last line names the setting to fix (`MKWMP_PUBLIC_IP`, the name, the region, a line of `server.local.toml`); `is not a public address` means `MKWMP_PUBLIC_IP` must be your public IP, or `MKWMP_ANNOUNCE=false` |
| `/seat/v1/status` doesn't answer from outside | the firewall (TCP 7000, or 80/443 with a domain) lacks the rule or isn't attached; with a domain, the A record doesn't point at the machine yet |
| Not listed in the directory | `docker compose logs server \| grep announce`: `HTTP 400 ... endpoint` means a private address (`MKWMP_PUBLIC_IP`), `connect` means outbound HTTPS is blocked |
| The mod signs in, but the game stays offline or "can't connect" | TCP 8905/8906 closed in the firewall |
| Players can't race or talk together | the UDP ports (3478, 49152–49407, 8907, 10025) closed in the firewall |
| Anything else | `docker compose logs server --tail 200`, and open an issue with it (without PINs) |

## 2. On your PC, without Docker: `server host`

Docker Desktop on Windows and macOS can't run the server: even with host networking on, every connection reaches the container from `127.0.0.1` (measured on Windows, TCP and UDP), so the lobby can't tell players apart. On a PC, run the program itself: download `mkwmp-server-<version>.zip` from the [latest release](https://github.com/InfinityMP/MKWRecompMP/releases/latest), which holds `server.exe` (Windows), `server` (Linux x86-64) and `server-aarch64` (Linux aarch64), or build it as in the README's "Build it yourself". Put it in a folder of its own and run it with no arguments; on Windows you can double-click `server.exe`. It runs the same as `server host`:

1. **First run:** it asks for the IPv4 address players reach this machine at.
   - **Friends over the internet:** your public IP. Also forward the ports below on your router to this PC.
   - **LAN party:** this PC's LAN address. It suggests it; press Enter.
2. It creates the folder `mkwmp-data` next to itself, with the same files as the image's volume (1.2).
3. It runs the seat server and the lobby together until you close it. Later runs reuse `host.toml`; flags change it:

       server.exe host --public-ip 203.0.113.7 --name "Friday kart" --capacity 12     (Linux: ./server host ...)
       server.exe host --help        # --turn-port, --seat-bind, --endpoint, --identity, --beholder, --region, --privacy, --data, --init-only

When Windows asks whether to let it through the firewall, allow it. Players add `http://<that IP>:7000` in the mod (Options › Account › Advanced: the address of a server that is not listed).

Ports: TCP 7000, 8905, 8906, 8908 and UDP 3478, 8907, 10025, 49152–49407.

A server run this way is not in the public server list unless you add `--beholder https://beholder.infinitymp.dev` and `--region <tag>` (1.3); the address must then be your public IP, and `--beholder none` takes it off the list. `--privacy privacy.md` makes `mkwmp-data/privacy.md` your privacy policy (1.3). Settings of your own go in `mkwmp-data/server.local.toml` (1.2): `server host` writes `server.toml` again on every start.

## 3. A Linux VM with systemd

### 3.1 In one command: the setup script

On Ubuntu 22.04+ or Debian 12+ (x86-64 or aarch64), with the ports from 1.1 open in the cloud firewall (1.1 also shows how to make a VM), the script installs the release's server under systemd, without Docker. Log in and run it as root:

    ssh root@<public IPv4>
    curl -fsSL https://raw.githubusercontent.com/InfinityMP/MKWRecompMP/main/deploy/deploy-mkwmp-server.sh | sudo bash

It asks for the server name and region, then:

1. downloads the server (`mkwmp-server-<version>.zip`, which holds `server` for Linux x86-64, `server-aarch64` for Linux aarch64, and `server.exe` for Windows) from the latest release and checks it against the release's `SHA256SUMS`, whose Ed25519 signature must verify with the MKWRecompMP release key pinned in the script (it stops otherwise);
2. creates the `mkwmp` user and `/var/lib/mkwmp` (keys, `registry.db`, `server.toml`, `privacy.md`);
3. installs two services, `mkwmp-seat` (the mod) and `mkwmp-lobby` (the game), and keeps their logs 7 days;
4. opens the ports from 1.1 in ufw (SSH stays open);
5. lists your server in the public server directory (`https://beholder.infinitymp.dev`), so it shows in the mod's server list (Options › Account › Advanced);
6. checks that `/ping` answers from outside and that the directory lists it.

At the end it prints the address players use: `http://<public IPv4>:7000`.

Without questions (all optional):

    curl -fsSL https://raw.githubusercontent.com/InfinityMP/MKWRecompMP/main/deploy/deploy-mkwmp-server.sh | sudo bash -s -- \
      --name "Friday kart" --region eu-west --capacity 24 --yes

| Option | |
| --- | --- |
| `--name` | the name in the mod's server list: up to 32 letters, digits, spaces and `_ . -` |
| `--region` | a short tag for the server list, e.g. `sa-east`, `us-east`, `eu-west` |
| `--capacity` | players seated at once (default 50); the rest wait in a queue |
| `--public-ip` | the address players reach the VM at, if it isn't the VM's own (behind NAT) |
| `--domain` | HTTPS with Caddy (below) |
| `--privacy-file` | your own privacy policy (Markdown) |
| `--no-announce` | stay out of the public server list (players type your address) |
| `--version` | a given release, e.g. `v1.3.1` |
| `--no-firewall` | leave ufw alone |
| `--uninstall` | remove the services, the program and the ufw rules; keeps `/var/lib/mkwmp` (`--purge` deletes it too) |

**Your privacy policy.** Players see `/var/lib/mkwmp/privacy.md` in the mod and accept it. The script writes a template the first time: edit it so it's true for your server (who you are, how to reach you, how long you keep logs), then `systemctl restart mkwmp-seat`. Every edit is a new version, and players are asked to accept it again.

**A domain and HTTPS** (optional, recommended).

Over plain `http://`, PINs travel unencrypted. With a domain:

1. Create a DNS **A** record, e.g. `mkw.example.net` → the VM's public IPv4. If your DNS is at Cloudflare, make it **DNS only** (grey cloud) at first, so the certificate can be issued.
2. In the cloud firewall, open TCP 80 and 443 (and you can close 7000).
3. Run the script again with `--domain mkw.example.net`. It installs Caddy, which gets and renews a Let's Encrypt certificate, binds the seat API to the VM only, and lists `https://mkw.example.net` in the directory.

Players then use `https://mkw.example.net`. The game's own ports (8905, 8906 and the UDP ones) keep going straight to the VM's IP: they don't use the domain.

**Updates, backups, logs.**

- **Update:** run the script again (no options needed: it remembers them in `/var/lib/mkwmp/deploy.env`). It installs the latest release and keeps gamertags, friends and keys. Restarting the lobby doesn't end running games.
- **Backup:** `/var/lib/mkwmp` is everything. `registry.db` holds gamertags, PIN hashes and friends; `vr.db` (the lobby's) every player's VR; `keys/` is your server's identity (the ticket key, the lobby's certificate, the directory key). For a consistent copy: `systemctl stop mkwmp-seat && tar czf mkwmp-backup.tgz -C /var/lib mkwmp && systemctl start mkwmp-seat`. Keep backups private, and delete old ones: they hold your players' data. Your cloud provider may also offer automatic VM backups.
- **Logs:** `journalctl -u mkwmp-seat -u mkwmp-lobby -f` (kept 7 days).
- **Admin** (gamertags, reports): `sudo -u mkwmp /opt/mkwmp/bin/server admin list --config /var/lib/mkwmp/server.toml`, and the other `admin` commands in 1.6.

**Troubleshooting.**

| Symptom | Check |
| --- | --- |
| The script stops at "signature does NOT verify" | the download was altered or incomplete: run it again; don't install by hand |
| `/ping did not answer from this VM` | the cloud firewall (TCP 7000, or 80/443 with a domain) isn't attached or lacks the rule; with `--domain`, the A record doesn't point at the VM yet |
| Not listed in the directory | `journalctl -u mkwmp-seat \| grep announce`: `HTTP 400 ... endpoint` means a private address (use `--public-ip`), `connect` means outbound HTTPS is blocked |
| The mod signs in, but the game stays offline or "can't connect" | TCP 8905/8906 closed in the cloud firewall; `systemctl status mkwmp-lobby` |
| Players can't race or talk together | the UDP ports (3478, 49152–49407, 8907, 10025) closed in the cloud firewall |
| Anything else | `journalctl -u mkwmp-seat -u mkwmp-lobby -n 200`, and open an issue with it (without PINs) |

To move a server the script installed to the image later, see 1.7.

### 3.2 By hand

1. **Open the ports** listed above. Keep 7000 closed if a tunnel or proxy fronts it (step 7).
2. **Create the user and folders:**

       useradd --system --home-dir /opt/mkwmp --shell /usr/sbin/nologin mkwmp
       install -d -o mkwmp -g mkwmp /opt/mkwmp/{bin,config,keys}

3. **Build and install the binary.** Fetch the engine (`git submodule update --init`), then build a static Linux binary, for example with `cargo zigbuild --release --manifest-path rust/Cargo.toml -p mkwmp --target x86_64-unknown-linux-musl` (or `--target aarch64-unknown-linux-musl` for ARM64, or `cargo build --release --manifest-path rust/Cargo.toml -p mkwmp` directly on an aarch64 host), and copy the resulting `server` binary to `/opt/mkwmp/bin/server`.
4. **Create the keys.** The simplest way is `server host --init-only --data /opt/mkwmp/data --public-ip <IPv4>`. It writes the keys and a complete `server.toml` there, so you can skip to step 6 and point the units at that file. To create them by hand instead:
   - **Ticket signing key:** run `/opt/mkwmp/bin/server keygen k1`. Save line 2 as `/opt/mkwmp/keys/seat-ed25519.key`. Line 4 is the `public_keys` entry.
   - **Lobby token:** `openssl rand -hex 32 > /opt/mkwmp/keys/lobby-tokens.txt`.
   - **Token secret:** `openssl rand 32 > /opt/mkwmp/keys/lobby-token-secret`.
   - **Lobby certificate:** a self-signed RSA 2048 certificate with `basicConstraints=critical,CA:TRUE` and the names `*.lp1.t.npln.srv.nintendo.net`, `gamesync.npln.nintendo.net` and `localhost`, saved as `lobby-cert.pem` and `lobby-key.pem`.
   - `chmod 600` every key and `chown` them to `mkwmp`.
5. **Write the config.** Copy `config/server.toml` to `/opt/mkwmp/config/` and fill it in the way `server host` writes it:
   - `[seats] lobby_endpoint = "<public IPv4>:8905"`;
   - `[seats] bind`: keep `127.0.0.1:7000` behind a tunnel or proxy (step 7); use `0.0.0.0:7000` only if players reach it directly;
   - `[lobby] host = "0.0.0.0"` (the example's `127.0.0.1` is for development), `public_host`, `require_ticket = true`, `roster_url` + `roster_token_file`;
   - `[lobby] relay_ports = "49152:49407"`: it is commented out in the example, and the relay then uses random ports that your firewall blocks;
   - `[ticket]` key and `public_keys`;
   - `[registry] file = "/var/lib/mkwmp/registry.db"`;
   - `[tls]` = the lobby pair.
6. **Start the services:**

       cp deploy/systemd/mkwmp-seat.service deploy/systemd/mkwmp-lobby-rs.service /etc/systemd/system/
       systemctl daemon-reload
       systemctl enable --now mkwmp-seat mkwmp-lobby-rs

7. **Put HTTPS in front of the seat API** (`127.0.0.1:7000`):
   - **Cloudflare tunnel:** route `https://<your host>` to `http://127.0.0.1:7000`, put `TUNNEL_TOKEN=...` in `/etc/mkwmp/tunnel.env` (mode 600), install `cloudflared`, then `systemctl enable --now mkwmp-cloudflared`.
   - **Reverse proxy:** use, for example, Caddy with the Caddyfile in `compose.yaml` (`configs`). It passes the player's address to the seat server's rate limits.

8. **Optional: your privacy policy and the server list.**
   - `[privacy] file = "/opt/mkwmp/config/privacy.md"`: the policy your players accept in the mod (`GET /privacy`). Without it they see a generic default. `enforce = true` refuses seats, friends and reports to players who haven't accepted the current text.
   - `[announce] beholder_url` + `endpoint` (your public `https://` seat API URL) lists your server in a beholder's server browser. Set `key_file = "/var/lib/mkwmp/beholder-ed25519.key"`: the unit's `/opt/mkwmp/keys` is read-only and the key is made on first start. The public beholder is `https://beholder.infinitymp.dev`; its API is in [InfinityMP/beholder](https://github.com/InfinityMP/beholder/blob/main/docs/API.md).
   - To run a beholder yourself, use [InfinityMP/beholder](https://github.com/InfinityMP/beholder), the one behind the public list. The server announces itself over its v2 API, and over v1 only if the beholder answers 404 to v2. `server beholder` (`config/beholder.toml`) is the older directory built into this program: it only knows v1.
   - `[identity]` uses an Identity Provider's accounts: section 4.

## 4. Accounts from an Identity Provider (optional)

By default your server keeps its own accounts: players register a gamertag and a PIN on it, and nothing here is needed. With an Identity Provider, players use the account they already have there, with the same friends on every server and game that trusts it.

**Infinity's provider, `https://id.anarqz.dev`, is open to community servers.** It is the one the official MKWRecompMP and SpaceAnimalsMP servers use, so your players keep the gamertag, PIN and friends they have there. This is your choice: your own accounts stay the default. Use any other provider only with its operator's agreement.

- **Section 1:** set `MKWMP_IDENTITY=https://id.anarqz.dev` in `.env`, then `docker compose up -d`.
- **Section 2:** `server host --identity https://id.anarqz.dev` (remembered in `host.toml`; `--identity none` goes back to your own accounts).
- **Section 3:** add this to `server.toml`; your own copy of `config/server.toml` is never rewritten, unless you run `server host` on it again.

      [announce]
      endpoint = "https://mkw.example.net"     # your server's public address, exactly as players reach it

      [identity]
      url = "https://id.anarqz.dev"            # the provider's public address, without a path
      # also_issuer = ["https://id.infinitymp.dev"]  # optional: its new address too (server 2.0.17 or newer)
      # internal_url = "http://127.0.0.1:7999" # only if the provider runs on this same machine

**The endpoint is required**, listed or not: the provider signs each player's sign-in for that address alone, so it must be exactly the one players use (`http` or `https`, host, and port if there is one). The server refuses to start without it. In sections 1 and 2 it is `http://<public IP>:7000` unless `MKWMP_DOMAIN` (section 1) or `MKWMP_ENDPOINT` (`--endpoint`) says otherwise. If `server.toml` already has an `[announce]` section, keep it and only check its `endpoint`. Being listed still depends on `beholder_url`.

To check it, `curl <your address>/seat/v1/status` must show the provider's address in `identity`.

| The provider keeps | Your server keeps |
| --- | --- |
| gamertags, PINs and friends | seats, the queue and the game's lobby |
| voice-chat and camera reports, and bans from its whole network | its own bans, in `[registry]` |
| the privacy policy players accept (your `[privacy] file` is not used) | its own logs, which can hold players' IP addresses |

Gamertags already registered on your server stay in `registry.db` but are not used while `[identity]` is set, and they are not copied to the provider. `admin` commands on your server only reach what your server keeps.

**PINs of older mods.** MKWRecompMP 2.0.0 and newer send the PIN only to the provider. A 1.9.x mod sends it to your server, which passes it on. That means a server's host could see the PINs of those players, and for a shared account that PIN works on every server that uses it: ask your players to update, and use HTTPS (1.4). If the provider runs on another machine, it sees all those players at your server's address, so together they share the limits for one address: 5 new gamertags an hour, 10 wrong PINs in 15 minutes, and 120 reads a minute. On a busy server some of them will be refused for a while (HTTP 429). Players on 2.0.0 and newer are counted one by one.

If the provider is down, players already seated keep playing; new sign-ins and friends wait. How it works, and how to run one: [The Identity Provider](https://github.com/InfinityMP/NobodyPlaysLonelyNow/blob/main/docs/identity-provider.md).

## 5. For development

    tools/host/run_seat_local.sh          # seat server on 127.0.0.1:7000, config/server.toml
    rust/target/release/server lobby config/server.toml

The local config uses the development certificate pair in `scratch/certs/` (not in the repo).

## Keep these private

- the ticket signing key (`seat-ed25519.key`);
- the lobby tokens and token secret;
- the admin token;
- the lobby's private key (`lobby-key.pem`);
- the tunnel token;
- the beholder announce key (`beholder-ed25519.key`): whoever holds it can replace your server list entry.

The lobby **certificate** is public: the seat server publishes it (`lobbyCa` in `/seat/v1/status`) so that players' game patches trust it.
