// The Account page's hero (InfHero, npln infinity/inf_ui.h) in the runtime's builder: see account_hero.h.
#include "account_hero.h"

#include "canvas.h"
#include "page_community.h"   // the Infinity art
#include "ui.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

enum {
    HERO_INSET = 30,     // units: the column's inset (its descriptors are that far inside the banner)
    HERO_DISC = 132,     // units: the avatar's (or the logo's) circle
    HERO_GAP = 26,       // units: below the circle, before the name
    SEGMENTS = 56,       // a circle's wedges
    QUADS = 6 * SEGMENTS + 40,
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

// A disc of radius r round (cx, cy) showing the texture's middle square (an avatar), or plain colour col.
static void disc(CanvasBatch *b, uint32_t texture, float cx, float cy, float r, uint32_t col, const float clip[4]) {
    for (int i = 0; i < SEGMENTS; i++) {
        float a0 = 2 * kPi * (float)i / SEGMENTS, a1 = 2 * kPi * (float)(i + 1) / SEGMENTS;
        float c0 = cosf(a0), s0 = sinf(a0), c1 = cosf(a1), s1 = sinf(a1);
        float xy[8] = {cx, cy, cx + r * c0, cy + r * s0, cx + r * c1, cy + r * s1, cx, cy};
        float uv[8] = {0.5f, 0.5f, 0.5f + 0.5f * c0, 0.5f + 0.5f * s0, 0.5f + 0.5f * c1, 0.5f + 0.5f * s1, 0.5f, 0.5f};
        const uint32_t cols[4] = {col, col, col, col};
        canvas_quad4(b, texture, xy, uv, cols, clip);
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
    uint32_t logo = 0;
    int32_t bw = 1280, bh = 720;
    const uint32_t bg = mkwmp_community_art(&logo, &bw, &bh);
    H.time += c->dt, H.pop += c->dt;
    const float t = H.time;

    // the art, slightly zoomed and drifting, cut to the box
    if (bg && bw > 0 && bh > 0) {
        float box = W / Hh, pic = (float)bw / (float)bh, zoom = 1.12f;
        float uw = 1 / zoom, vh = 1 / zoom;
        if (box > pic) vh *= pic / box;
        else uw *= box / pic;
        float u0 = (1 - uw) / 2 + (1 - uw) / 2 * 0.8f * sinf(t * 0.07f), v0 = (1 - vh) / 2 + (1 - vh) / 2 * 0.6f * cosf(t * 0.05f);
        canvas_quad(&b, bg, 0, 0, W, Hh, u0, v0, u0 + uw, v0 + vh, CANVAS_RGBA(255, 255, 255, 255), clip);
    } else {
        canvas_quad(&b, white, 0, 0, W, Hh, 0, 0, 1, 1, CANVAS_RGBA(10, 8, 30, 255), clip);
    }
    {   // darker towards the bottom, where the name and the line under it are
        static const float uv[8] = {0};
        const float xy[8] = {0, 0, W, 0, W, Hh, 0, Hh};
        const uint32_t top = CANVAS_RGBA(6, 4, 20, 40), bottom = CANVAS_RGBA(6, 4, 20, 190);
        const uint32_t col[4] = {top, top, bottom, bottom};
        canvas_quad4(&b, white, xy, uv, col, clip);
    }

    const float cx = W / 2, cy = (HERO_INSET + HERO_DISC / 2.0f) * s;
    const float pop = ease_out_back(H.pop / 0.5f);
    const float r = HERO_DISC / 2.0f * s * (0.55f + 0.45f * pop);
    const float pulse = 0.5f + 0.5f * sinf(t * 2.2f);

    if (H.kind == INF_HERO_WELCOME || (!H.avatar && !logo && H.kind != INF_HERO_ACCOUNT)) {
        // the network's welcome: the logo, breathing, in a cyan and magenta halo
        ring(&b, white, cx, cy, r * 0.55f, r * 1.75f, CANVAS_RGBA(70, 200, 255, (int)(60 + 50 * pulse)), CANVAS_RGBA(220, 70, 255, 0), clip);
        if (logo) {
            float side = 2.3f * r * (1.0f + 0.03f * sinf(t * 1.8f));
            canvas_quad(&b, logo, cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2, 0, 0, 1, 1,
                        CANVAS_RGBA(255, 255, 255, 255), clip);
        }
    } else {
        const int tone = H.kind == INF_HERO_READY && H.tone == INF_TONE_NORMAL ? INF_TONE_OK : H.tone;
        // the glow, the state's colour, then the ring and the player inside it
        ring(&b, white, cx, cy, r * 1.02f, r * (1.45f + 0.08f * pulse), tone_rgb(tone, 0.55f + 0.2f * pulse), tone_rgb(tone, 0), clip);
        ring(&b, white, cx, cy, r, r + 5 * s, tone_rgb(tone, 1), tone_rgb(tone, 1), clip);
        if (H.avatar) {
            disc(&b, H.avatar, cx, cy, r, CANVAS_RGBA(255, 255, 255, 255), clip);
        } else {
            disc(&b, white, cx, cy, r, CANVAS_RGBA(70, 52, 150, 255), clip);
            if (logo) {
                float side = 1.5f * r;
                canvas_quad(&b, logo, cx - side / 2, cy - side / 2, cx + side / 2, cy + side / 2, 0, 0, 1, 1,
                            CANVAS_RGBA(255, 255, 255, 230), clip);
            }
        }
        // a few sparks circling the ring; a burst of them as the player pops in on the welcome's last step
        const int sparks = H.kind == INF_HERO_READY ? 12 : 6;
        for (int i = 0; i < sparks; i++) {
            float a = 2 * kPi * (float)i / (float)sparks + t * (0.35f + 0.05f * (float)(i % 3));
            float orbit = r * (1.32f + 0.06f * sinf(t * 1.3f + (float)i));
            if (H.kind == INF_HERO_READY && H.pop < 1.2f) orbit *= 1 + 0.6f * (1.2f - H.pop);
            float d = (2.2f + 1.6f * (0.5f + 0.5f * sinf(t * 3.1f + 1.7f * (float)i))) * s;
            float x = cx + orbit * cosf(a), y = cy + orbit * sinf(a);
            uint32_t col = (i & 1) ? CANVAS_RGBA(110, 220, 255, 220) : CANVAS_RGBA(235, 120, 255, 220);
            canvas_quad(&b, white, x - d, y - d, x + d, y + d, 0, 0, 1, 1, col, clip);
        }
    }
    canvas_flush(c, &b);
}

void mkwmp_account_hero(const MkwUiBuilder *b, const InfHero *h, int opened) {
    if (!b || !h) return;
    if (opened) mkwmp_community_art_load();
    if (h->kind != H.kind || (h->avatar != 0) != (H.avatar != 0) || opened) H.pop = 0;   // a new face: it pops in
    H.kind = h->kind, H.avatar = h->avatar, H.tone = h->tone;
    if (!MKW_UI_HAS(b, MkwUiBuilder, column) || !b->column) {   // no columns: the avatar in a card
        MkwUiIcon icon = h->avatar ? (MkwUiIcon){.kind = MKW_UI_ICON_AVATAR, .texture = h->avatar, .name = h->title}
                                   : ui_icon("user");
        b->card(b, "acc.hero", h->title ? h->title : "", h->subtitle, &icon, (uint32_t)h->tone);
        return;
    }
    b->column(b, &(MkwUiColumn){.size = sizeof(MkwUiColumn), .weight = 1, .align = MKW_UI_ALIGN_CENTER,
                                .inset = HERO_INSET, .background = draw_hero, .flags = MKW_UI_COLUMN_DARK});
    b->spacer(b, HERO_DISC + HERO_GAP);
    if (h->title && h->title[0]) {
        if (MKW_UI_HAS(b, MkwUiBuilder, heading) && b->heading) b->heading(b, h->title);
        else b->section(b, h->title);
    }
    if (h->subtitle && h->subtitle[0]) b->text(b, MKW_UI_TONE_NORMAL, h->subtitle);
    b->spacer(b, 8);
    b->columns_end(b);
    b->spacer(b, 14);
}
