// Options > Account: the Infinity Account page (npln mod-core/src/infinity/: inf.h, inf_page.h), the one place the
// player picks a gamertag, links Discord and sees how they are connected. NPLN describes the page once with a neutral
// builder (inf_ui.h); this file fills that builder from the runtime's (mkw_ui.h), so the page is the runtime's own, in
// the start screen and in game alike.
#ifndef MKWMP_UI_PAGE_ACCOUNT_H
#define MKWMP_UI_PAGE_ACCOUNT_H

struct MkwPluginApi;

// The entry options/account, and inf_start (the core runs by now). Both processes.
int mkwmp_account_register(int order);
// The game's process (backend_plugin.c): the page's "Go race!" closes the in-game menu onto the game (menu_open).
void mkwmp_account_set_api(const struct MkwPluginApi *api);

#endif
