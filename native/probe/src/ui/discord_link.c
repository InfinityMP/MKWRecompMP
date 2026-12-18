// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The texts of DISCORD_REQUIRED: see discord_link.h.
#include "discord_link.h"

#include "strings.h"

const MkwmpDiscordLinkTexts mkwmp_discord_link_en = {
    .title = K("discord_link.title", "Link your Discord account"),
    .heading = K("discord_link.heading", "Your gamertag needs a Discord account"),
    .text = K("discord_link.text", "To play online, link your gamertag to your Discord account. Join the Infinity Discord server, "
                                   "open the #my-account channel and link your gamertag there with its PIN. Then go online again."),
    .expiry = K("discord_link.expiry", "A gamertag that stays unlinked for 24 hours is deleted."),
    .short_text = K("discord_link.short", "Link your gamertag to your Discord account first: in the Infinity Discord server, open the "
                                          "#my-account channel."),
};
MKWMP_STR_TABLE(kLink, mkwmp_discord_link_en)

const MkwmpDiscordLinkTexts *mkwmp_discord_link_texts(void) { return kLink_get_(); }
const char *mkwmp_discord_link_text(void) { return kLink_get_()->short_text; }
