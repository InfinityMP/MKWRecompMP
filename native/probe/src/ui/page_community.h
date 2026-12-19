// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The page "community": the invitation to the official Discord server, a drawer with a banner (the mod's
// assets/community-bg.jpg with assets/community-logo.png over it, drawn in a canvas), the message, Join and Not now.
// It is Mods > MKWMP > Options > Infinity and the overlay's Online > Infinity, each sidebar's first entry. Up to 2.0.18
// it also showed by itself the first time a player went online; signing in needs Discord (the page "discord-link"),
// so from 2.0.19 it never shows by itself (the user's decision, 2026-12-19).
#ifndef MKWMP_PAGE_COMMUNITY_H
#define MKWMP_PAGE_COMMUNITY_H

#include "ui.h"

#define MKWMP_COMMUNITY_URL "https://discord.gg/8G8DEZ9Ukr"

// Registers the page and reads its pictures (on the core's worker). 1 done.
int mkwmp_page_community_register(void);
// The Infinity art (assets/community-bg.jpg, community-logo.png) for other pages' canvases: read on the core's worker
// once (mkwmp_community_art_load, any thread), 0 while it is not there. UI thread.
void mkwmp_community_art_load(void);
uint32_t mkwmp_community_art(uint32_t *logo, int32_t *bg_w, int32_t *bg_h);
// DISCORD_REQUIRED: the page "discord-link" (why, the Infinity server's #my-account channel, Join and Not now) shows
// by itself when the core says so (online_core_on_discord_required, registered by
// mkwmp_page_community_register), at most every 5 minutes. Its texts: discord_link.h.
int mkwmp_discord_link_shown(void);   // the page was asked for at least once (tests)
// Any page of the mod's shown by itself as "discord-link" is: a popup, else a drawer (over the runtime's menu, opened
// for it, in the game). page_id must stay valid (a literal). Any thread, returns at once.
void mkwmp_community_show_page(const char *page_id);
// In the game: the runtime's menu_open (plugin API 4). The overlay drops a page a mod asks for while the game has the
// screen, so the invitation first opens the runtime's menu with it, and asks for its pages once the menu is up.
void mkwmp_community_set_menu_open(void (*menu_open)(int open));
// The page "options"'s own build (it adds nothing): Options > Infinity shows once the page is on screen, so the page
// opens on Account with Infinity above it. UI thread.
void mkwmp_community_options_build(const MkwUiBuilder *b, void *user);
// The same for the page "online" (the overlay's tab): it opens on Status with Infinity above it. UI thread.
void mkwmp_community_online_build(const MkwUiBuilder *b, void *user);

#endif
