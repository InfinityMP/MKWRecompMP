// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// Friends' Discord avatars on Infinity (SeatApiFriend.avatar_url: a 64-pixel PNG on Discord's CDN), as textures for
// ui_person_item. Loaded live from Discord the first time a build shows one, on the core's worker, one picture per job:
// no Infinity token goes with it, a redirect is never followed, only a PNG of at most 256 pixels a side is kept. Held
// for the session by URL (a changed avatar has a new URL). A failed one is asked again only after a minute.
#ifndef MKWMP_DISCORD_AVATAR_H
#define MKWMP_DISCORD_AVATAR_H

#include <stddef.h>
#include <stdint.h>

// The texture of url, or 0 (the letter disc) while it loads, failed, or url is "" / not Discord's CDN. UI thread.
uint32_t discord_avatar_texture(const char *url);
// Pure: 1 when bytes are a PNG of at most 256 x 256 pixels (w, h set).
int discord_avatar_png_ok(const uint8_t *bytes, size_t n, int *w, int *h);
int discord_avatar_loads(void);   // pictures loaded since the process started (tests)

#endif
