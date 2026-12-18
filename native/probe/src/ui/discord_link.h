// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// DISCORD_REQUIRED: an Identity Provider with [discord] required plays only gamertags tied to a Discord account, which
// the player does in the Infinity Discord server's #my-account channel. The texts that say so: the page "discord-link"
// (page_community.c) and one line for a toast or a page's error line (the account's lines, Online, Friends). Apart from the page
// so that every test of those pages has them. "Infinity", "Discord" and "#my-account" are never translated.
#ifndef MKWMP_DISCORD_LINK_H
#define MKWMP_DISCORD_LINK_H

typedef struct {
    const char *title, *heading, *text, *expiry, *short_text;
} MkwmpDiscordLinkTexts;

extern const MkwmpDiscordLinkTexts mkwmp_discord_link_en;   // the K() texts (a page's UI_TITLE)
const MkwmpDiscordLinkTexts *mkwmp_discord_link_texts(void);   // in the menu language
const char *mkwmp_discord_link_text(void);                     // its short_text: any thread

#endif
