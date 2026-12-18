// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// Options > Account: the Infinity Account page (npln mod-core/src/infinity/: inf.h, inf_page.h), the one place the
// player picks a gamertag, links Discord and sees how they are connected. NPLN describes the page once with a neutral
// builder (inf_ui.h); this file fills that builder from the runtime's (mkw_ui.h), so the page is the runtime's own, in
// the start screen and in game alike.
#ifndef MKWMP_UI_PAGE_ACCOUNT_H
#define MKWMP_UI_PAGE_ACCOUNT_H

struct MkwPluginApi;

// The entry options/account, and inf_start (the core runs by now). Both processes. While the player is not set up
// (account_text.h's mkwmp_account_ready) also the start screen's welcome step "online" and the WARN home card
// "online-setup" at `home_order`, both opening "options" (on Account, whose shared page shows its own welcome then);
// the step is not required: the start screen opens it once per player profile and never holds Play. The core's
// changes keep the two in step; in the game the runtime keeps them and shows neither.
int mkwmp_account_register(int order, int home_order);
// Sets the step and the card after what changed (also called by the core on every change). Any thread.
void mkwmp_account_setup_refresh(void);
// The game's process (backend_plugin.c): the page's "Go race!" closes the in-game menu onto the game (menu_open).
void mkwmp_account_set_api(const struct MkwPluginApi *api);

#endif
