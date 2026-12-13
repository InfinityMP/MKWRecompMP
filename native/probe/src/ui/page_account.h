// Options > Account: the Infinity Account overlay (npln mod-core/src/infinity/: inf.h, overlay.h), one modal over the
// game where the player picks a gamertag, links Discord, chooses the server and starts playing. The mod only opens it
// and hands it each frame of its overlay drawing (through ingame.h's guest: one drawing per plugin).
//
// In the game's process the entry opens the overlay (the runtime's menu closes so it is on top); in the start screen,
// which has no overlay drawing, the entry shows the Profile page instead.
#ifndef MKWMP_UI_PAGE_ACCOUNT_H
#define MKWMP_UI_PAGE_ACCOUNT_H

struct MkwPluginApi;
struct MkwOverlay;

// From mkw_plugin_init (overlay.c), once ingame_install has an overlay drawing: the white texture, and how to turn the
// drawing on (ingame_guest_show). overlay.c also gives ingame mkwmp_account_draw as its guest.
void mkwmp_account_install(const struct MkwPluginApi *api, int (*show)(void));
// Native mode (no ingame/): the overlay's own drawing, from mkw_plugin_init. 1 installed; 0 this runtime has no
// overlay drawing (plugin API below 5), and the entry shows the Profile page instead.
int mkwmp_account_install_own(const struct MkwPluginApi *api);
// ingame.h's guest, on the present thread: -1 while the overlay is closed, else the overlay_capture flags it wants.
int mkwmp_account_draw(const struct MkwOverlay *o);
// The entry options/account, and inf_start (the core runs by now). Both processes.
int mkwmp_account_register(int order);
// Opens the overlay; 0 when this process has none (the start screen, a runtime without plugin API 5).
int mkwmp_account_open(void);

#endif
