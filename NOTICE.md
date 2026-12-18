# NOTICE

mkwmp (MKWRecompMP) is free software under the **GNU Affero General Public License, version 3 or later**
(`LICENSE`, SPDX `AGPL-3.0-or-later`), from 2.0.16 on. Copyright (C) 2026 Alexandre (anarqz) and contributors.
Releases up to 2.0.15 were under the GNU General Public License, version 3 or later, and keep it. Its contributors
agreed to the move to the AGPL.

Every release zip ships this file and `LICENSE` next to the binaries, and the server image has them in
`/usr/share/doc/mkwmp/`. The source of every release is at https://github.com/InfinityMP/MKWRecompMP.

## NobodyPlaysLonelyNow

Built on NobodyPlaysLonelyNow by anarqz, https://github.com/InfinityMP/NobodyPlaysLonelyNow

The mod core (`npln/mod-core`, compiled into `mkwmp.dll` / `mkwmp.so` and the PS5 build) and the server (`npln/rust`,
linked into the `server` binary) come from NobodyPlaysLonelyNow, a git submodule (`npln/`), under the GNU AGPL,
version 3 or later, with the additional terms in `npln/ADDITIONAL-TERMS.md`: the attribution line above, shown on the
mod's About page (Options › About) with the license and where the source is, and the mod core's permission to link a
game program (its section 3). The server prints the line at start and with `--version`.

## Code from ForzaInfinity

`native/voice/src/` (`voice_audio.cpp`, `voice_audio*.h`, `voice_echo.*`, `voice_spatial.h`,
`voice_volume.h`) is ForzaInfinity's voice engine (`apps/infinity-horizon/native/overlay/src/`),
by the same author, GPL-3.0. The changes are: the log goes to the probe instead of the overlay,
there are 24 seats, and the mix has a per-talker leveler and a limiter (`voice_loudness.h`).
`voice_wire.h`, `mkwmp_voice.*` and `voice_loudness.h` are mkwmp's own code.

`native/probe/src/ingame/` (the launcher's toasts and its overlay page drawn in the game's own frames) is ported
from Infinity's overlay (`overlay/src/v4/`: `toasts_v4.cpp`, `overlay_v4.cpp`, `kit_v4.*`, `toast_model.h`,
`overlay_model.h`), by the same author, GPL-3.0. The changes are: it draws through mkw-recomp's plugin API instead of a
DXGI hook, talks to the (now retired) MKWMP launcher with the mod's own HTTP, and its page has MKWRecompMP's panes (Game, Current Lobby).

## Third-party components

| Component | Where | License |
| --- | --- | --- |
| libopus 1.5.2 (Xiph.Org, Skype, Microsoft, Amazon and others) | compiled into `mkwmp-voice.dll` / `libmkwmp-voice.so` | BSD-3-Clause |
| RNNoise 0.2 (Xiph.Org, Mozilla, Jean-Marc Valin) | compiled into `mkwmp-voice.dll` / `libmkwmp-voice.so` | BSD-3-Clause |
| WebRTC AudioProcessing 2.1, AEC3 (The WebRTC project authors; freedesktop's standalone release) | compiled into `mkwmp-voice.dll` / `libmkwmp-voice.so` | BSD-3-Clause, plus Google's additional IP rights grant (patents) |
| Abseil 20240722.0 (headers only) | compiled into `mkwmp-voice.dll` / `libmkwmp-voice.so` | Apache-2.0 |
| Dear ImGui 1.91.8 (Omar Cornut and contributors) | compiled into `mkwmp.dll` / `mkwmp.so` (`native/probe/third_party/imgui`, unmodified) | MIT (`native/probe/third_party/imgui/LICENSE.txt`) |
| Nunito font (The Nunito Project Authors) | embedded in `mkwmp.dll` / `mkwmp.so` (`native/probe/third_party/fonts`, unmodified) | SIL Open Font License 1.1 (`native/probe/third_party/fonts/Nunito-LICENSE.txt`) |
| Mbed TLS 3.6.8 (Trusted Firmware / Arm and contributors) | compiled into the PS5 build only (fetched by `native/probe/build_builtin.py`, pinned by SHA-256) | Apache-2.0 |
| Mozilla's CA root certificates (curl's extract, 2026-11-05) | compiled into the PS5 build only (fetched by `native/probe/build_builtin.py`, pinned by SHA-256) | MPL-2.0 |
| Rust crates (tokio, axum, reqwest, rustls, ed25519-dalek, serde and others) | the server | MIT and/or Apache-2.0 (each crate's own license; `cargo about` / `Cargo.lock` lists them) |

The third-party sources are fetched by `native/voice/fetch.ps1` (or `fetch.py`) from their official release
tarballs, pinned by SHA-256. Each tarball's own `COPYING`/`LICENSE` carries the full license text.
The release zip includes those texts under `licenses/`.

## MKWMP-PS5 and PortWorld-PS5

On the PS5 the MKWRecompMP mod runs inside MKWMP-PS5, a native PS5 port of the game built on
PortWorld-PS5 by elmonomalvad0 (github.com/elmonomalvad0/PortWorld-PS5), released under the GNU General Public
License, version 3 or later. MKWMP-PS5 carries this repository as a git submodule and links the mod into its own title
as a built-in plugin, from `native/probe/builtin-plugin.json` (written by `native/probe/build_builtin.py`). This
repository contains no PortWorld code, and the mod's releases do not ship it. A title built from both combines
PortWorld's code (GPL, version 3 or later) with the mod (AGPL, version 3 or later, and the mod core's additional
terms); GPLv3 and AGPLv3 section 13 allow it, and each part keeps its own license. Whoever distributes such a title
must offer the complete corresponding source of both, and the title shows the mod's About page with the attribution
line, the license and the source link.
MKWRecompMP is not affiliated with or endorsed by PortWorld's author or by the game's publisher.

The PS5 build reads the console's random numbers (`kern.arandom`) and looks names up through the console's own
resolver, as PS5SX2's HTTPS client does (Swordpdf/PS5SX2, GPL-3.0-or-later). Only the approach was followed; none of
its code was copied.

## mkw-recomp

Built on mkw-recomp by Adrià (github.com/adriadam10/mkw-recomp), MIT.

The MKWRecompMP mod is a plugin that mkw-recomp loads from its `mods` folder; MKWRecompMP does not ship
mkw-recomp, which players install themselves. mkw-recomp is under the MIT License; its notice is
below. mkw-recomp contains no game code or assets. MKWRecompMP is not affiliated with or endorsed by mkw-recomp's author or by the
game's publisher.

```
MIT License

Copyright (c) 2026 Adrià

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

MKW belongs to its owner. mkwmp ships none of the game's code or assets, and it is not
affiliated with or endorsed by the game's publisher.
