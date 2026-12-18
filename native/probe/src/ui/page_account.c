// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// Options > Account: NPLN's Infinity Account page through the runtime's builder: see page_account.h.
#include "page_account.h"

#include "account_hero.h"
#include "account_text.h"     // mkwmp_account_ready
#include "canvas.h"
#include "discord_avatar.h"
#include "page_community.h"   // MKWMP_COMMUNITY_URL
#include "page_online.h"      // mkwmp_online_lines: the seat and the hacks lock
#include "ui.h"

#include "../mkw_plugin.h"
#include "../online/core.h"   // online_core_on_change
#include "../online/friendsvc.h"
#include "../online/voicedev.h"   // voicedev_mutes_forget: the players a deleted gamertag muted go with it
#include "../plat.h"
#include "infinity/inf.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const struct {
    const char *nav, *play, *setup_card, *setup_card_text, *policy;
} kAccountEn = {
    .nav = K("account.nav", "Account"),
    .play = K("account.play", "Go race!"),
    .setup_card = K("account.setup_card", "Set up online play"),
    .policy = K("inf.policy", "Privacy policy"),
    .setup_card_text = K("account.setup_card_text", "Pick a server and register a gamertag. Offline play works without it."),
};
MKWMP_STR_TABLE(kAccount, kAccountEn)
#define kAccount (*kAccount_get_())

static const MkwPluginApi *g_api;   // the game's process: menu_open

#define API_HAS_C(a, f) ((a) && (a)->size >= offsetof(MkwPluginApi, f) + sizeof((a)->f) && (a)->f)

// The clipboard, as page_lobby.c's: the runtime's (MkwUiApi.clipboard_set) when it has one, else the system's, which the
// mod reaches on Windows only.
#ifdef _WIN32
enum { OWN_CLIPBOARD = 1 };
#else
enum { OWN_CLIPBOARD = 0 };
#endif
enum { UI_CLIPBOARD_MAX = 4095 };
static int runtime_clipboard(void) {
    const MkwUiApi *ui = ui_api();
    return ui && MKW_UI_HAS(ui, MkwUiApi, clipboard_set) && ui->clipboard_set;
}
static int ui_can_copy(void) { return OWN_CLIPBOARD || runtime_clipboard(); }
static int ui_clipboard_set(const char *text) {
    const MkwUiApi *ui = ui_api();
    if (runtime_clipboard() && strlen(text) <= UI_CLIPBOARD_MAX && ui->clipboard_set(ui->ctx, text)) return 1;
    return plat_clipboard_set(text);
}

void mkwmp_account_set_api(const MkwPluginApi *api) { g_api = api; }

// ---- what inf.c asks of npln's online/friends.h: MKWRecompMP's own service (online/friendsvc.c) answers. That header
// is not included: its enums are friendsvc.h's too.
int friends_me(char *avatar, size_t cap);
void friends_wake(void);
int friends_me(char *avatar, size_t cap) { return friendsvc_my_avatar(avatar, cap); }
void friends_wake(void) { friendsvc_wake(); }

// ---- InfUi from MkwUiBuilder (ctx is the builder)
#define B ((const MkwUiBuilder *)ctx)

static void u_heading(void *ctx, const char *text) {
    if (MKW_UI_HAS(B, MkwUiBuilder, heading) && B->heading) B->heading(B, text);
    else B->section(B, text);
}
static void u_section(void *ctx, const char *title) { B->section(B, title); }
static void u_text(void *ctx, int tone, const char *text) { B->text(B, (uint32_t)tone, text); }
static void u_busy(void *ctx, const char *text) { B->busy(B, text); }
static void u_spacer(void *ctx, float height) { B->spacer(B, height); }
static void u_disabled(void *ctx, int on) { B->disabled(B, on); }
static int u_card(void *ctx, const char *id, const char *title, const char *text, int tone) {
    return B->card(B, id, title, text, NULL, (uint32_t)tone);
}
static int u_field(void *ctx, const char *id, const char *label, const char *hint, char *buf, int cap, int kind) {
    MkwUiTextRule rule = {.size = sizeof rule};
    if (kind == INF_FIELD_NAME) rule.flags = MKW_INPUT_NAME, rule.min_chars = 3, rule.max_chars = 16;
    else if (kind == INF_FIELD_PIN) rule.flags = MKW_INPUT_DIGITS | MKW_INPUT_PASSWORD, rule.min_chars = 6, rule.max_chars = 6;
    if (MKW_UI_HAS(B, MkwUiBuilder, row_text2) && B->row_text2) return B->row_text2(B, id, label, hint, buf, cap, &rule);
    return B->row_text(B, id, label, hint, buf, cap, rule.flags);
}
static int u_button(void *ctx, const char *id, const char *label, int style) {
    // DISCORD ("Sign in with Discord"): the runtime has no colour of its own for a button, so the primary one; QUIET (a
    // way aside): it has no smaller button, so a normal one
    if (style == INF_BUTTON_DISCORD) style = INF_BUTTON_PRIMARY;
    else if (style != INF_BUTTON_PRIMARY && style != INF_BUTTON_DANGER) style = INF_BUTTON_NORMAL;
    return B->button(B, id, label, (uint32_t)style);
}
static int u_row(void *ctx, const char *id, const char *label, const char *value) {
    return B->row_action(B, id, label, value, NULL);
}
static int u_ask(void *ctx, const char *id, const char *title, const char *text, const char *yes, int style) {
    const char *answers[1] = {yes};
    const int r = B->ask(B, id, title, text, answers, 1, (uint32_t)style);
    return r > 0 ? 1 : r;
}
static void u_list_begin(void *ctx, const char *id, const char *empty_text) { B->list_begin(B, id, empty_text); }
static int u_list_item_raw(void *ctx, const char *id, const char *title, const char *subtitle, const char *detail, int tone,
                           const char *const *actions, int n) {
    if (MKW_UI_HAS(B, MkwUiBuilder, list_item2) && B->list_item2) {
        // the tone is the state dot, which sits on an icon: the status list's items get theirs
        const char *name = !strcmp(id, "inf.st.server") ? "globe" : !strcmp(id, "inf.st.discord") ? "user"
                           : !strcmp(id, "mod.seat") ? "signal" : NULL;
        MkwUiListItem it = {.size = sizeof it, .id = id, .title = title, .detail = detail, .subtitle = subtitle,
                            .tone = (uint32_t)tone, .actions = n ? actions : NULL, .n_actions = n};
        if (name) it.icon = ui_icon(name);
        return B->list_item2(B, &it);
    }
    return B->list_item(B, id, title, detail, NULL, 0, n ? actions : NULL, n);
}
// A pressed item with an action opens the runtime's action menu, which offers only the actions: the item's own choice
// ("Choose") goes first in it, so InfUi's 1 (the item) and 2 (its action) both stay reachable.
static int u_list_item(void *ctx, const char *id, const char *title, const char *subtitle, const char *detail, int tone,
                       const char *action) {
    const char *actions[2] = {TR("account.choose", "Choose"), action};
    const int got = u_list_item_raw(ctx, id, title, subtitle, detail, tone, action ? actions : NULL, action ? 2 : 0);
    return action && got >= 2 ? got - 1 : got;   // 2: Choose = the item; 3: the action
}
static void u_list_end(void *ctx) { B->list_end(B); }
static void u_steps(void *ctx, int step, int total, const char *text) {
    if (!MKW_UI_HAS(B, MkwUiBuilder, progress) || !B->progress) {
        B->text(B, MKW_UI_TONE_DIM, text);
        return;
    }
    char of[32];
    snprintf(of, sizeof of, TR("account.step_of", "%d of %d"), step, total);
    B->progress(B, text, total > 0 ? (float)step / (float)total : 0.0f, of, MKW_UI_TONE_NORMAL);
}
static int g_opened;   // the build's b->opened, for the hero (UI thread)
static void u_hero(void *ctx, const InfHero *h) { (void)mkwmp_account_hero(B, h, h->detail, g_opened); }
static int u_toggle(void *ctx, const char *id, const char *label, const char *caption, int *on) {
    return B->row_toggle(B, id, label, caption, on);
}
// The privacy policy in the runtime's document area: handed over again when its rev changes (UI thread).
static uint32_t g_doc_rev;
static int g_doc_set;
static int has_documents(const MkwUiBuilder *b) {
    const MkwUiApi *ui = ui_api();
    return ui && MKW_UI_HAS(ui, MkwUiApi, document_set) && ui->document_set && MKW_UI_HAS(b, MkwUiBuilder, document) &&
           b->document;
}
static void u_document(void *ctx, const char *id, const char *text, unsigned len, uint32_t rev) {
    const MkwUiApi *ui = ui_api();
    if (!g_doc_set || rev != g_doc_rev) {
        g_doc_set = ui->document_set(ui->ctx, id, text, len);
        g_doc_rev = rev;
    }
    if (g_doc_set) B->document(B, id);
}
// InfUi.sidebar: the runtime's drawer (a panel from the right over the page) holding the text as a document. The page
// asks for it in each build while it wants it open; the drawer's own build marks it seen, and two of the page's builds
// in a row with no drawer build between them mean the player closed it (Back, a click beside it). UI thread.
static struct {
    int open, page_builds;   // asked for; the page's builds since the drawer last built
    uint32_t rev;
    int doc;                 // the document is set for this rev
} g_sb;
static const char kPolicyDoc[] = "acc-policy";
static void build_policy(const MkwUiBuilder *b, void *user) {
    (void)user;
    if (!ui_builder_ok(b)) return;
    g_sb.page_builds = 0;
    if (g_sb.doc && MKW_UI_HAS(b, MkwUiBuilder, document) && b->document) b->document(b, kPolicyDoc);
    else if (MKW_UI_HAS(b, MkwUiBuilder, busy) && b->busy) b->busy(b, TR("inf.policy_loading", "Reading the privacy policy..."));
    else b->text(b, MKW_UI_TONE_DIM, TR("inf.policy_loading", "Reading the privacy policy..."));
}
static int u_sidebar(void *ctx, const char *id, const char *title, const char *text, unsigned len, uint32_t rev) {
    (void)ctx, (void)id, (void)title;
    const MkwUiApi *ui = ui_api();
    if (text && (!g_sb.doc || rev != g_sb.rev)) {
        g_sb.doc = ui->document_set(ui->ctx, kPolicyDoc, text, len);
        g_sb.rev = rev;
    }
    if (!g_sb.open) {
        g_sb.open = 1, g_sb.page_builds = 0;
        ui->open(ui->ctx, "account-policy");
        return 0;
    }
    if (++g_sb.page_builds >= 3) {   // the drawer stopped building: closed
        g_sb.open = 0;
        return 1;
    }
    return 0;
}

// What MKWRecompMP keeps, and for whom: under the consent switch.
static void u_privacy_notes(const InfUi *ui) {
    ui->text(ui->ctx, INF_TONE_NORMAL, TR("privacy.p1", "MKWRecompMP's online play, friends and voice chat are for adults: you must be 18 or older."));
    ui->text(ui->ctx, INF_TONE_NORMAL, TR("privacy.p2", "The server keeps your gamertag, a hash of your PIN, your friends and any report you file. "
                                                       "Unused gamertags are deleted after a month; you can delete yours any time (Options > Account)."));
    ui->text(ui->ctx, INF_TONE_NORMAL, TR("privacy.p3", "Voice chat works only in private rooms, relayed live to the players in your room; a camera "
                                                       "you turn on is shown only to mutual friends there. Neither is ever recorded."));
    ui->text(ui->ctx, INF_TONE_DIM, TR("privacy.p4", "The mod keeps no history of your races on this device: who is in your lobby is known only while you "
                                                    "play."));
}
// The QR code of the sign-in page (for a phone): dark modules on white with a 4-module quiet zone, on a canvas. The
// modules are copied for the canvas's draw (UI thread); each row's runs of dark modules are one rectangle.
enum { QR_MAX = 177, QR_QUADS = 12000 };
static uint8_t g_qr[QR_MAX * QR_MAX];
static int g_qr_size;
static void draw_qr(const MkwUiCanvas *c, void *user) {
    (void)user;
    static MkwDrawVert vtx[QR_QUADS * 4];
    static uint16_t idx[QR_QUADS * 6];
    static MkwDrawCmd cmd[4];
    CanvasBatch b = {vtx, idx, cmd, QR_QUADS, 0, 0};
    const int n = g_qr_size;
    const float W = c->width, H = c->height, side = W < H ? W : H, clip[4] = {0, 0, W, H};
    if (n <= 0 || side <= 0) return;
    const uint32_t white = canvas_white();
    const float m = side / (float)(n + 8), x0 = (W - side) / 2 + 4 * m, y0 = (H - side) / 2 + 4 * m;
    canvas_quad(&b, white, (W - side) / 2, (H - side) / 2, (W + side) / 2, (H + side) / 2, 0, 0, 1, 1,
                CANVAS_RGBA(255, 255, 255, 255), clip);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n;) {
            if (!g_qr[y * n + x]) {
                x++;
                continue;
            }
            int e = x;
            while (e < n && g_qr[y * n + e]) e++;
            canvas_quad(&b, white, x0 + (float)x * m, y0 + (float)y * m, x0 + (float)e * m, y0 + (float)(y + 1) * m, 0, 0, 1,
                        1, CANVAS_RGBA(0, 0, 0, 255), clip);
            x = e;
        }
    canvas_flush(c, &b);
}
static void u_qr(void *ctx, const uint8_t *modules, int size, float width) {
    if (!modules || size <= 0 || size > QR_MAX) return;
    memcpy(g_qr, modules, (size_t)size * (size_t)size);
    g_qr_size = size;
    B->canvas(B, "acc.qr", width, width, draw_qr, NULL);
}
static void u_image(void *ctx, uint32_t texture, float width, float height) { B->image(B, texture, width, height); }
static void u_centered(void *ctx, int on) {
    if (!MKW_UI_HAS(B, MkwUiBuilder, column) || !B->column) return;
    if (!on) {
        B->columns_end(B);
        return;
    }
    B->column(B, &(MkwUiColumn){.size = sizeof(MkwUiColumn), .weight = 1});
    B->column(B, &(MkwUiColumn){.size = sizeof(MkwUiColumn), .weight = 4, .align = MKW_UI_ALIGN_CENTER});
    B->column(B, &(MkwUiColumn){.size = sizeof(MkwUiColumn), .weight = 1});
    B->column(B, &(MkwUiColumn){.size = sizeof(MkwUiColumn), .weight = 4, .align = MKW_UI_ALIGN_CENTER});
}
static uint32_t u_avatar(void *ctx, const char *url) {
    (void)ctx;
    return discord_avatar_texture(url);
}
static int u_copy(void *ctx, const char *text) {
    (void)ctx;
    return ui_clipboard_set(text);
}
static void u_play(void *ctx) {   // the game: the menu closes, the player picks Online Play in the game's own menu
    (void)ctx;
    if (API_HAS_C(g_api, menu_open)) g_api->menu_open(0);
}
static void u_alerts(const InfUi *ui) {
    char hacks[400], title[120], text[300];
    mkwmp_online_lines(((const MkwUiBuilder *)ui->ctx)->host == MKW_UI_HOST_GAME, hacks, sizeof hacks, title, sizeof title,
                       text, sizeof text);
    if (hacks[0]) ui->card(ui->ctx, "acc.hacks", TR("online.hacks", "Online play is off"), hacks, INF_TONE_ERROR);
}
// Inside the signed-in status list (after Server and Discord): the seat, its tone the dot (DIM: not in a room).
static void u_status(const InfUi *ui) {
    const MkwUiBuilder *b = ui->ctx;
    if (b->host != MKW_UI_HOST_GAME) return;   // the start screen has no seat
    char hacks[400], title[120], text[300];
    int tone = mkwmp_online_lines(1, hacks, sizeof hacks, title, sizeof title, text, sizeof text);
    // seated: "In a room with 6 players. 200 seats on this server."; else the state ("In line: place 3", "No seat yet")
    const char *line = tone == MKW_UI_TONE_OK ? text : title;
    if (tone == MKW_UI_TONE_NORMAL) tone = MKW_UI_TONE_DIM;
    ui->list_begin(ui->ctx, "mod.status", "");   // the page leaves the list to us (inf_ui.h status)
    ui->list_item(ui->ctx, "mod.seat", TR("account.seat", "Seat"), line, NULL, tone, NULL);
    ui->list_end(ui->ctx);
}
#undef B

static void open_url(const char *url) { ui_open_url(url); }

static int g_policy_page;   // the drawer page is registered
static void build_account(const MkwUiBuilder *b, void *user) {
    (void)user;
    if (!ui_builder_ok(b)) return;
    const int game = b->host == MKW_UI_HOST_GAME;
    g_opened = b->opened;
    InfUi ui = {
        .ctx = (void *)b, .opened = b->opened, .play_label = kAccount.play,
        .heading = u_heading, .section = u_section, .text = u_text, .busy = u_busy, .spacer = u_spacer,
        .disabled = u_disabled, .card = u_card, .field = u_field, .button = u_button, .row = u_row, .ask = u_ask,
        .list_begin = u_list_begin, .list_item = u_list_item, .list_end = u_list_end,
        .steps = u_steps, .image = u_image, .centered = NULL, .avatar = u_avatar, .copy = ui_can_copy() ? u_copy : NULL,
        .play = game && API_HAS_C(g_api, menu_open) ? u_play : NULL,   // the start screen has no Play
        .alerts = u_alerts, .status = u_status, .hero = u_hero, .toggle = u_toggle, .privacy_notes = u_privacy_notes,
        .document = has_documents(b) ? u_document : NULL, .qr = u_qr,
        .sidebar = has_documents(b) && g_policy_page ? u_sidebar : NULL,
    };
    (void)u_centered;   // a centred column is narrow in the runtime's side panel: off until it looks right there
    inf_page(&ui);
}

// ---- the start screen's welcome step and the home card, while the player is not set up (mkwmp_account_ready). Both
// open "options", which opens on Account (pages.c's start_entry), where the shared page shows its own welcome.
static PlatLock g_setup_lock = PLAT_LOCK_INIT;
static int g_setup_last = -1;   // what the step and the card were last set to; -1: not yet
static int g_setup_order;

void mkwmp_account_setup_refresh(void) {
    const MkwUiApi *ui = ui_api();
    if (!ui) return;
    const int ready = mkwmp_account_ready();
    plat_lock(&g_setup_lock);
    if (g_setup_last != ready) {
        g_setup_last = ready;
        if (MKW_UI_HAS(ui, MkwUiApi, welcome) && ui->welcome) {
            MkwUiWelcome w = {.size = sizeof w, .flags = ready ? MKW_UI_WELCOME_DONE : 0, .id = "online", .page = "options",
                              .order = 10};
            ui->welcome(ui->ctx, &w);
        }
        ui_home((MkwUiHomeItem){.kind = MKW_UI_HOME_CARD, .id = "online-setup", UI_TITLE(kAccountEn.setup_card),
                                UI_SUBTITLE(kAccountEn.setup_card_text), .icon = ui_icon("globe"), .order = g_setup_order,
                                .flags = ready ? MKW_UI_HIDDEN : 0, .tone = MKW_UI_TONE_WARN, .page = "options"});
        ui_invalidate();
    }
    plat_unlock(&g_setup_lock);
}

int mkwmp_account_register(int order, int home_order) {
    g_doc_set = 0, g_doc_rev = 0;   // a new UI: the runtime holds no document of ours
    memset(&g_sb, 0, sizeof g_sb);
    g_policy_page = ui_page((MkwUiPage){.layout = MKW_UI_LAYOUT_CONTENT, .id = "account-policy", UI_TITLE(kAccountEn.policy),
                                        .build = build_policy, .present = MKW_UI_PRESENT_DRAWER, .icon = ui_icon("user")});
    inf_start();
    inf_set_links(MKWMP_COMMUNITY_URL, NULL, open_url);
    inf_set_on_delete(voicedev_mutes_forget);   // posts a job that waits for the server's answer
    const int ok = ui_nav((MkwUiNavItem){.page = "options", .id = "account", UI_LABEL(kAccountEn.nav), .icon = ui_icon("user"),
                                         .order = order, .build = build_account});
    plat_lock(&g_setup_lock);
    g_setup_last = -1;   // the runtime dropped what was registered before
    g_setup_order = home_order;
    plat_unlock(&g_setup_lock);
    online_core_on_change(mkwmp_account_setup_refresh);
    mkwmp_account_setup_refresh();
    return ok;
}
