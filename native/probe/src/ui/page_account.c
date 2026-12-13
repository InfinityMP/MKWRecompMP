// Options > Account and the Infinity Account overlay's frames: see page_account.h.
#include "page_account.h"

#include "page_community.h"   // MKWMP_COMMUNITY_URL
#include "page_profile.h"
#include "ui.h"

#include "../mkw_plugin.h"
#include "../plat.h"
#include "infinity/inf.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

static const struct {
    const char *nav, *title, *text, *open, *start_screen;
} kAccountEn = {
    .nav = K("account.nav", "Account"),
    .title = K("account.title", "Account"),
    .text = K("account.text", "Your gamertag, Discord and the server you play on, in one place over the game."),
    .open = K("account.open", "Open Account"),
    .start_screen = K("account.start_screen", "The full Account screen opens in game. Your profile:"),
};
MKWMP_STR_TABLE(kAccount, kAccountEn)
#define kAccount (*kAccount_get_())

static const MkwPluginApi *g_api;
static uint32_t g_white;        // one white texel for the overlay's shapes
static int32_t g_installed;     // the game's process with an overlay drawing
static int (*g_show)(void);     // ingame_guest_show
static int32_t g_skip_open;     // the overlay just closed: the menu showing this entry again does not reopen it
// the present thread's
static int g_was_open;
static uint64_t g_pad_was;

#define OV_HAS(o, f) ((o)->size >= offsetof(MkwOverlay, f) + sizeof((o)->f))
#define API_HAS_C(a, f) ((a) && (a)->size >= offsetof(MkwPluginApi, f) + sizeof((a)->f) && (a)->f)

static uint32_t pad_edges(const MkwOverlay *o, int first) {
    uint64_t now = OV_HAS(o, pad) && o->pad ? o->pad->buttons : 0;
    uint64_t down = first ? 0 : now & ~g_pad_was;   // the press that opened the overlay is not its first OK
    g_pad_was = now;
    uint32_t out = 0;
    if (down & (1ull << MKW_PAD_UP)) out |= INF_PAD_UP;
    if (down & (1ull << MKW_PAD_DOWN)) out |= INF_PAD_DOWN;
    if (down & (1ull << MKW_PAD_LEFT)) out |= INF_PAD_LEFT;
    if (down & (1ull << MKW_PAD_RIGHT)) out |= INF_PAD_RIGHT;
    if (down & (1ull << MKW_PAD_A)) out |= INF_PAD_OK;
    if (down & (1ull << MKW_PAD_B)) out |= INF_PAD_BACK;
    return out;
}

// ingame.h's guest, on the present thread: -1 while the overlay is closed, else the capture it wants.
int mkwmp_account_draw(const MkwOverlay *o) {
    if (!inf_overlay_is_open()) {
        if (g_was_open) plat_store(&g_skip_open, 1);
        g_was_open = 0;
        return -1;
    }
    const int first = !g_was_open;
    g_was_open = 1;
    InfFrame f;
    memset(&f, 0, sizeof f);
    f.width = o->width, f.height = o->height, f.scale = o->scale, f.line_height = o->line_height;
    f.dt = OV_HAS(o, dt) && o->dt > 0 ? o->dt : 1.0f / 60;
    f.rect = o->rect, f.text = o->text, f.text_size = o->text_size;
    // InfDrawList has MkwDrawList's layout (overlay.h); through void (*)(void), the cast every compiler takes
    if (OV_HAS(o, triangles) && o->triangles)
        f.triangles = (void (*)(const InfDrawList *, int))(void (*)(void))o->triangles;
    f.white_texture = g_white;
    if (OV_HAS(o, event_size) && o->events) {   // InfInputEvent has MkwInputEvent's layout
        f.events = (const InfInputEvent *)(const void *)o->events;
        f.n_events = o->n_events, f.event_size = o->event_size;
    }
    f.pad = pad_edges(o, first);
    InfAccountView v;
    inf_view(&v);
    inf_overlay_draw(&f, &v, inf_actions());
    return MKW_CAPTURE_INPUT | (inf_overlay_wants_text() ? MKW_CAPTURE_TEXT : 0);
}

void mkwmp_account_install(const MkwPluginApi *api, int (*show)(void)) {
    g_api = api, g_show = show;
    if (API_HAS_C(api, texture_create)) {
        static const uint8_t white[4] = {255, 255, 255, 255};
        g_white = api->texture_create(1, 1, white, 4, 0);
    }
    plat_store(&g_installed, 1);
}

// ---- native mode: the runtime draws the mod's pages and ingame/ is not installed, so the overlay has a drawing of its
// own (overlay_set takes one per plugin, and this is the only one then)
static int32_t g_own_faulted;
static int g_own_captured = -1;   // the present thread's: the capture flags given (-1: none)

static void own_draw(const MkwOverlay *o, void *user) {
    (void)user;
    if (!o || plat_load(&g_own_faulted)) return;
    const int want = mkwmp_account_draw(o);
    if (want != g_own_captured && API_HAS_C(g_api, overlay_capture)) g_api->overlay_capture(own_draw, want < 0 ? 0 : want);
    g_own_captured = want;
    if (want < 0 && API_HAS_C(g_api, overlay_show)) g_api->overlay_show(own_draw, 0);   // closed: no frames until it opens
}
static void own_faulted(void *user) {
    (void)user;
    plat_store(&g_own_faulted, 1);
}
static int own_show(void) {
    if (plat_load(&g_own_faulted) || !API_HAS_C(g_api, overlay_show)) return 0;
    g_api->overlay_show(own_draw, 1);
    return 1;
}

int mkwmp_account_install_own(const MkwPluginApi *api) {
    if (!API_HAS_C(api, overlay_set) || !API_HAS_C(api, overlay_show) || !api->overlay_set(own_draw, NULL)) return 0;
    if (API_HAS_C(api, overlay_on_fault)) api->overlay_on_fault(own_draw, own_faulted, NULL);
    mkwmp_account_install(api, own_show);
    return 1;
}

int mkwmp_account_open(void) {
    if (!plat_load(&g_installed)) return 0;
    inf_open();
    if (!g_show || !g_show()) {
        inf_overlay_close();
        return 0;
    }
    if (API_HAS_C(g_api, menu_open)) g_api->menu_open(0);   // the runtime's menu would be drawn over it, with the input
    return 1;
}

static void open_url(const char *url) { ui_open_url(url); }

static void build_account(const MkwUiBuilder *b, void *user) {
    if (!ui_builder_ok(b)) return;
    if (!plat_load(&g_installed)) {   // the start screen: the profile, as before
        b->text(b, MKW_UI_TONE_DIM, kAccount.start_screen);
        page_profile_build(b, user);
        return;
    }
    b->section(b, kAccount.title);
    b->text(b, MKW_UI_TONE_DIM, kAccount.text);
    int open = b->button(b, "acc.open", kAccount.open, MKW_UI_BUTTON_PRIMARY);
    if (b->opened && !__atomic_exchange_n(&g_skip_open, 0, __ATOMIC_SEQ_CST)) open = 1;   // choosing the entry opens it
    if (open) mkwmp_account_open();
}

int mkwmp_account_register(int order) {
    inf_start();
    inf_set_links(MKWMP_COMMUNITY_URL, NULL, open_url);
    return ui_nav((MkwUiNavItem){.page = "options", .id = "account", UI_LABEL(kAccount.nav), .icon = ui_icon("user"),
                                 .order = order, .build = build_account});
}
