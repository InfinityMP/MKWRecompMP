// The Account page's hero (InfHero, npln infinity/inf_ui.h) in the runtime's builder: see account_hero.h.
#include "account_hero.h"

#include "canvas.h"
#include "page_community.h"   // the Infinity art
#include "ui.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

// The banner is one row of the runtime's list (mkw-recomp's kit: a row is 104 units tall, its art 60 units round, 20
// units in from the row's left), in a dark column: the ring and the glow are drawn round that art, where the kit puts it.
enum {
    HERO_INSET = 22,     // units: the column's inset (its row is that far inside the banner)
    ROW_H = 104,         // units: the kit's row
    ROW_PAD = 20,        // units: the art's place from the row's left
    ART = 60,            // units: the kit's round art
    SEGMENTS = 48,       // a circle's wedges
    QUADS = 4 * SEGMENTS + 40,
};
static const float kPi = 3.14159265f;

// What the drawing needs, written by the build and read by the background's draw, both on the UI thread.
static struct {
    int kind;
    uint32_t avatar;
    int tone;
    float time;   // the banner's clock
    float pop;    // seconds since the circle's content changed (the pop-in)
} H = {.kind = -1};

static uint32_t tone_rgb(int tone, float a) {
    int r = 132, g = 112, b = 255;   // NORMAL: Infinity's violet
    switch (tone) {
    case INF_TONE_OK: r = 64, g = 226, b = 150; break;
    case INF_TONE_WARN: r = 255, g = 188, b = 64; break;
    case INF_TONE_ERROR: r = 255, g = 86, b = 98; break;
    case INF_TONE_DIM: r = 150, g = 150, b = 170; break;
    case INF_TONE_INFO: r = 72, g = 196, b = 255; break;
    default: break;
    }
    if (a < 0) a = 0;
    if (a > 1) a = 1;
    return CANVAS_RGBA(r, g, b, (int)(a * 255.0f + 0.5f));
}

// A ring between radii r0 and r1 round (cx, cy), from colour c0 inside to c1 outside.
static void ring(CanvasBatch *b, uint32_t white, float cx, float cy, float r0, float r1, uint32_t c0, uint32_t c1,
                 const float clip[4]) {
    static const float uv[8] = {0};
    for (int i = 0; i < SEGMENTS; i++) {
        float a0 = 2 * kPi * (float)i / SEGMENTS, a1 = 2 * kPi * (float)(i + 1) / SEGMENTS;
        float xy[8] = {cx + r0 * cosf(a0), cy + r0 * sinf(a0), cx + r1 * cosf(a0), cy + r1 * sinf(a0),
                       cx + r1 * cosf(a1), cy + r1 * sinf(a1), cx + r0 * cosf(a1), cy + r0 * sinf(a1)};
        const uint32_t col[4] = {c0, c1, c1, c0};
        canvas_quad4(b, white, xy, uv, col, clip);
    }
}

static float ease_out_back(float t) {   // 0 to 1, a little past 1 on the way
    if (t >= 1) return 1;
    const float k = 1.70158f;
    t -= 1;
    return 1 + (k + 1) * t * t * t + k * t * t;
}

static void draw_hero(const MkwUiCanvas *c, void *user) {
    (void)user;
    static MkwDrawVert vtx[QUADS * 4];
    static uint16_t idx[QUADS * 6];
    static MkwDrawCmd cmd[QUADS];
    CanvasBatch b = {vtx, idx, cmd, QUADS, 0, 0};
    const float W = c->width, Hh = c->height, s = c->scale > 0 ? c->scale : 1, clip[4] = {0, 0, W, Hh};
    if (W <= 0 || Hh <= 0) return;
    const uint32_t white = canvas_white();
    int32_t bw = 1280, bh = 720;
    const uint32_t bg = mkwmp_community_art(NULL, &bw, &bh);
    H.time += c->dt, H.pop += c->dt;
    const float t = H.time;

    // the art, a band of it drifting slowly, cut to the banner
    if (bg && bw > 0 && bh > 0) {
        float box = W / Hh, pic = (float)bw / (float)bh, uw = 1, vh = 1;
        if (box > pic) vh = pic / box;
        else uw = box / pic;
        float u0 = (1 - uw) / 2, v0 = (1 - vh) / 2 + (1 - vh) / 2 * 0.7f * sinf(t * 0.06f);
        canvas_quad(&b, bg, 0, 0, W, Hh, u0, v0, u0 + uw, v0 + vh, CANVAS_RGBA(255, 255, 255, 255), clip);
    } else {
        canvas_quad(&b, white, 0, 0, W, Hh, 0, 0, 1, 1, CANVAS_RGBA(10, 8, 30, 255), clip);
    }
    {   // darker on the left, under the avatar and the texts; the art shows on the right
        static const float uv[8] = {0};
        const float xy[8] = {0, 0, W, 0, W, Hh, 0, Hh};
        const uint32_t left = CANVAS_RGBA(6, 4, 22, 200), right = CANVAS_RGBA(6, 4, 22, 70);
        const uint32_t col[4] = {left, right, right, left};
        canvas_quad4(&b, white, xy, uv, col, clip);
    }
    // a thin line in the state's colour along the bottom, brighter where the avatar is
    const int tone = H.kind == INF_HERO_WELCOME ? INF_TONE_INFO
                     : H.kind == INF_HERO_READY && H.tone == INF_TONE_NORMAL ? INF_TONE_OK : H.tone;
    {
        static const float uv[8] = {0};
        const float y0 = Hh - 3 * s, xy[8] = {0, y0, W, y0, W, Hh, 0, Hh};
        const uint32_t a = tone_rgb(tone, 0.95f), z = tone_rgb(tone, 0.15f);
        const uint32_t col[4] = {a, z, z, a};
        canvas_quad4(&b, white, xy, uv, col, clip);
    }

    // round the kit's art: glow, ring, sparks
    const float cx = (HERO_INSET + ROW_PAD + ART / 2.0f) * s, cy = (HERO_INSET + ROW_H / 2.0f) * s;
    const float pop = ease_out_back(H.pop / 0.5f), pulse = 0.5f + 0.5f * sinf(t * 2.2f);
    const float r = (ART / 2.0f + 2) * s * (0.7f + 0.3f * pop);
    ring(&b, white, cx, cy, r, r * (1.55f + 0.1f * pulse), tone_rgb(tone, 0.5f + 0.25f * pulse), tone_rgb(tone, 0), clip);
    ring(&b, white, cx, cy, r, r + 3.5f * s, tone_rgb(tone, 1), tone_rgb(tone, 1), clip);
    const int sparks = H.kind == INF_HERO_READY ? 10 : 5;
    for (int i = 0; i < sparks; i++) {
        float a = 2 * kPi * (float)i / (float)sparks + t * (0.4f + 0.06f * (float)(i % 3));
        float orbit = r * (1.38f + 0.06f * sinf(t * 1.3f + (float)i));
        if (H.kind == INF_HERO_READY && H.pop < 1.2f) orbit *= 1 + 0.5f * (1.2f - H.pop);
        float d = (1.6f + 1.2f * (0.5f + 0.5f * sinf(t * 3.1f + 1.7f * (float)i))) * s;
        float x = cx + orbit * cosf(a), y = cy + orbit * sinf(a);
        uint32_t col = (i & 1) ? CANVAS_RGBA(110, 220, 255, 220) : CANVAS_RGBA(235, 120, 255, 220);
        canvas_quad(&b, white, x - d, y - d, x + d, y + d, 0, 0, 1, 1, col, clip);
    }
    canvas_flush(c, &b);
}

int mkwmp_account_hero(const MkwUiBuilder *b, const InfHero *h, const char *detail, int opened) {
    if (!b || !h) return 0;
    if (opened) mkwmp_community_art_load();
    if (h->kind != H.kind || (h->avatar != 0) != (H.avatar != 0) || opened) H.pop = 0;   // a new face: it pops in
    H.kind = h->kind, H.avatar = h->avatar, H.tone = h->tone;
    uint32_t logo = 0;
    mkwmp_community_art(&logo, NULL, NULL);
    // the avatar; the welcome (no player yet): the Infinity logo; no picture yet: the runtime's person
    MkwUiIcon icon = h->avatar ? (MkwUiIcon){.kind = MKW_UI_ICON_AVATAR, .texture = h->avatar, .name = h->title}
                     : h->kind == INF_HERO_WELCOME && logo ? (MkwUiIcon){.kind = MKW_UI_ICON_TEXTURE, .texture = logo}
                     : (MkwUiIcon){.kind = MKW_UI_ICON_AVATAR, .name = h->title ? h->title : ""};
    const int columns = MKW_UI_HAS(b, MkwUiBuilder, column) && b->column;
    const int row = MKW_UI_HAS(b, MkwUiBuilder, list_item2) && b->list_item2;
    if (!columns || !row) {   // an older runtime: the avatar in a card
        return b->card(b, "acc.hero", h->title ? h->title : "", h->subtitle, &icon, (uint32_t)h->tone);
    }
    b->column(b, &(MkwUiColumn){.size = sizeof(MkwUiColumn), .weight = 1, .align = MKW_UI_ALIGN_START,
                                .inset = HERO_INSET, .background = draw_hero, .flags = MKW_UI_COLUMN_DARK});
    b->list_begin(b, "acc.hero", "");
    MkwUiListItem it = {.size = sizeof it, .id = "acc.hero.me", .title = h->title ? h->title : "", .subtitle = h->subtitle,
                        .detail = detail, .icon = icon, .tone = (uint32_t)(h->tone == INF_TONE_NORMAL ? INF_TONE_DIM : h->tone)};
    const int pressed = b->list_item2(b, &it) == 1;
    b->list_end(b);
    b->columns_end(b);
    b->spacer(b, 10);
    return pressed;
}
