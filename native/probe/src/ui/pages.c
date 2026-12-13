// What the mod registers with the runtime (ui.h's helpers over mkw_ui.h), in both hosts:
//   - the page "options": the runtime opens it from Mods > MKWMP > Options. [sidebar | content], one entry per
//     subject;
//   - the page "online" and the in-game overlay's tab "Online" that shows it;
//   - the page "friends" (a drawer) and the home screen's dock icon and Y shortcut that open it.
// Work package M0 (docs/native-ui/PHASE3-MOD-ONLINE.md, section 6.3): the wiring, with placeholder content. Each
// later package replaces one entry's build with its own file (ui/page_voice.c, ...). Texts: strings.h.
//
// A build callback runs on the runtime's UI thread, guarded: it only copies the core's snapshot and formats text. No
// request, no file, no wait.
#include "ui.h"

#include "../online/account.h"
#include "../online/core.h"
#include "../online/providers.h"
#include "../online/servers.h"
#include "page_account.h"
#include "page_about.h"
#include "page_anticheat.h"
#include "page_community.h"
#include "page_friends.h"
#include "page_lobby.h"
#include "page_online.h"
#include "page_privacy.h"
#include "page_welcome.h"
#include "page_whatsnew.h"
#include "page_support.h"
#include "page_voice.h"

#include <stdio.h>

#define COMING K("coming.text", "Not here yet: it comes with a later version of the mod. Until then the MKWRecompMP launcher sets this up.")

typedef struct Coming {
    const char *id, *label, *icon;   // label and text: K() constants (strings.h)
    const char *text;   // what the entry will hold
} Coming;
static void build_coming(const MkwUiBuilder *b, void *user) {
    const Coming *c = user;
    if (!ui_builder_ok(b) || !c) return;
    b->section(b, mkwmp_str(c->label));
    b->text(b, MKW_UI_TONE_NORMAL, mkwmp_str(c->text));
    b->text(b, MKW_UI_TONE_DIM, mkwmp_str(COMING));
}

static const Coming kOptions[] = {
    {"voice", K("coming.voice", "Voice & Camera"), "mic",
     K("coming.voice_text", "Microphone, output, volumes, the camera, and the players you muted.")},
    {"notifications", K("coming.notifications", "Notifications"), "bell",
     K("coming.notifications_text", "Which toasts about friends are shown: online, playing, requests.")},
};
static const Coming kOnlineStatus = {"status", K("coming.status", "Status"), "signal",
                                     K("coming.status_text", "The server you are on, your seat or your place in line, and the room.")};
static const Coming kFriends = {"friends", K("coming.friends", "Friends"), "friends",
                                K("coming.friends_text", "Your friends, who is online or playing, and the requests you got and sent.")};
static const char kOnlineTitle[] = K("pages.online", "Online");

static void *user_of(const Coming *c) { return (void *)(uintptr_t)c; }

// The providers of online play (online/providers.h): Infinity's community servers alone since 2.0.7. The choice is
// shown (in the welcome flow) only while there is more than one, so a provider added to this list brings its row back.
static const OnlineProvider kProviders[] = {{.id = "mkwmp", .name = "Infinity"}};

// The server list's setup (online/servers.c): its files in <mod folder>/data, the default directory, the providers.
// Its page is Options > Account's Advanced part (npln infinity/inf_page.c).
static void servers_setup(void) {
    const char *mod = mkwmp_ui_mod_dir();
    char dir[460] = "";
    if (mod[0]) snprintf(dir, sizeof dir, "%s/data", mod);
    servers_set_dir(dir);
    servers_set_default_beholder("https://beholder.anarqz.dev");
    providers_set(kProviders, (int)(sizeof kProviders / sizeof kProviders[0]));
}

int mkwmp_ui_pages_register(void) {
    // Mods > MKWMP > Options
    if (!ui_page((MkwUiPage){.layout = MKW_UI_LAYOUT_SIDEBAR_CONTENT, .id = "options", .title = "MKWRecompMP",
                             .build = mkwmp_community_options_build,
                             .start_entry = "account"}))   // Infinity is first, Account is where it opens
        return 0;
    int order = 0;
    for (size_t i = 0; i < sizeof kOptions / sizeof kOptions[0]; i++)
        ui_nav((MkwUiNavItem){.page = "options", .id = kOptions[i].id, UI_LABEL(kOptions[i].label),
                              .icon = ui_icon(kOptions[i].icon), .order = order += 10, .build = build_coming,
                              .user = user_of(&kOptions[i])});
    // the account's two seams with the server list: the PIN follows the server the player picks there, and the list
    // knows the servers the player has a profile on (the core runs by now: ui.c starts it before the pages)
    servers_on_selected = account_server_selected;
    account_sync();
    mkwmp_account_register(5);         // options/account: NPLN's shared Account page (npln infinity/inf_page.c)
    servers_setup();                   // the server list's files, default directory and providers (no page of its own)
    mkwmp_page_privacy_register(30);   // M3: adds the page "privacy" and the entry options/privacy while MKWMP is the provider
    mkwmp_page_anticheat_register(55); // options/anticheat: the real-time cheat checks' switch
    mkwmp_page_whatsnew_register(65);  // options/whatsnew: the changelog, a card per release, and "whatsnew-notes"
    mkwmp_page_support_register(67);   // options/support: Found a Bug?, Debug Mode, Performance log
    mkwmp_page_about_register(70);     // M11: options/about (the mod, its update check and updater, license, links)

    // the in-game overlay's tab
    ui_page((MkwUiPage){.layout = MKW_UI_LAYOUT_SIDEBAR_CONTENT, .id = "online", UI_TITLE(kOnlineTitle),
                        .build = mkwmp_community_online_build,
                        .start_entry = "status"});   // Infinity is first, Status is where it opens
    mkwmp_page_community_register();   // the Discord invitation ("community"), Options > Infinity and Online > Infinity
    ui_nav((MkwUiNavItem){.page = "online", .id = kOnlineStatus.id, UI_LABEL(kOnlineStatus.label),
                          .icon = ui_icon(kOnlineStatus.icon), .order = 10, .build = build_coming,
                          .user = user_of(&kOnlineStatus)});
    ui_tab((MkwUiTab){.where = MKW_UI_TAB_OVERLAY, .id = "online", UI_TITLE(kOnlineTitle), .icon = ui_icon("globe"),
                      .page = "online"});

    // the home screen's dock
    ui_page((MkwUiPage){.layout = MKW_UI_LAYOUT_CONTENT, .id = "friends", UI_TITLE(kFriends.label), .build = build_coming,
                        .user = user_of(&kFriends)});
    ui_home((MkwUiHomeItem){.kind = MKW_UI_HOME_DOCK, .id = "friends", UI_TITLE(kFriends.label), .icon = ui_icon("friends"),
                            .page = "friends"});
    mkwmp_page_friends_register(50, 20);   // M4: replaces "friends", its dock item and options/notifications; adds online/friends, the side entry
    mkwmp_page_online_register(10);        // M5: replaces online/status; adds online/lobby, races, voice (placeholders)
    mkwmp_page_lobby_register(30, 40);     // M6: replaces online/lobby and online/races (same ids); adds "player", "race", "report"
    mkwmp_page_welcome_register(-10);       // M3: the page "welcome", its welcome step and the WARN home card
    mkwmp_page_voice_register(40, 50);     // M7: replaces options/voice and online/voice (after M5's); adds "camera-test"
    return 1;
}
