// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// Friends' Discord avatars: see discord_avatar.h.
#include "discord_avatar.h"

#include "../online/core.h"
#include "../plat.h"
#include "plat_http.h"
#include "ui.h"

#include "stb_image.h"

#include <stdlib.h>
#include <string.h>

// slots (the runtime holds 64 textures for every mod);
// the largest answer kept; a failed URL's wait; how long a picture that was shown stays put
enum { SLOTS = 40, BODY_MAX = 64 * 1024, SIDE_MAX = 256, RETRY_MS = 60 * 1000, KEEP_MS = 3000, TIMEOUT_MS = 8000 };
enum { S_FREE, S_WANTED, S_LOADING, S_READY, S_FAILED };
#define CDN "https://cdn.discordapp.com/"

typedef struct {
    int state;
    char url[160];
    uint32_t texture;
    uint64_t used_ms, failed_ms;
} Slot;

static PlatLock g_lock = PLAT_LOCK_INIT;
static Slot g_slot[SLOTS];
static unsigned g_gen;        // bumped when the core stops: a job of an older one keeps nothing
static int g_job_posted;      // a job is queued or runs (one picture at a time)
static int g_loads, g_hooked;

int discord_avatar_png_ok(const uint8_t *bytes, size_t n, int *w, int *h) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    int comp = 0;
    if (!bytes || n < 24 || n > BODY_MAX || memcmp(bytes, sig, 8)) return 0;
    if (!stbi_info_from_memory(bytes, (int)n, w, h, &comp)) return 0;
    return *w > 0 && *h > 0 && *w <= SIDE_MAX && *h <= SIDE_MAX;
}

static void drop(Slot *s, const MkwUiApi *ui) {
    if (s->texture && ui && ui->texture_destroy) ui->texture_destroy(ui->ctx, s->texture);
    memset(s, 0, sizeof *s);
}

static void release(void) {   // the core stops: the textures go before the table does
    const MkwUiApi *ui = ui_api();
    plat_lock(&g_lock);
    for (int i = 0; i < SLOTS; i++) drop(&g_slot[i], ui);
    g_gen++;
    g_job_posted = 0;
    plat_unlock(&g_lock);
}

static void job(void *arg);

// g_lock held. Posts the job when a picture is wanted and none runs.
static void kick(void) {
    if (g_job_posted) return;
    for (int i = 0; i < SLOTS; i++)
        if (g_slot[i].state == S_WANTED) {
            g_job_posted = 1;
            if (!online_core_post(job, (void *)(uintptr_t)g_gen)) g_job_posted = 0;
            return;
        }
}

// The core's worker: one picture, then the next job if more are wanted (account calls wait behind one picture at most).
static void job(void *arg) {
    unsigned gen = (unsigned)(uintptr_t)arg;
    char url[160] = "";
    plat_lock(&g_lock);
    if (gen != g_gen) {
        plat_unlock(&g_lock);
        return;
    }
    for (int i = 0; i < SLOTS && !url[0]; i++)
        if (g_slot[i].state == S_WANTED) g_slot[i].state = S_LOADING, memcpy(url, g_slot[i].url, sizeof url);
    if (!url[0]) g_job_posted = 0;
    plat_unlock(&g_lock);
    if (!url[0]) return;

    uint8_t *body = malloc(BODY_MAX + 1);
    uint32_t tex = 0;
    int status = 0;
    if (body) {
        PlatHttpRequest q = {.method = "GET", .url = url, .accept = "image/png", .timeout_ms = TIMEOUT_MS, .no_redirect = 1};
        PlatHttpResult r = plat_http_ex(&q, (char *)body, BODY_MAX + 1);
        status = r.status;
        int w = 0, h = 0, comp = 0;
        const MkwUiApi *ui = ui_api();
        if (r.status == 200 && r.length < BODY_MAX && discord_avatar_png_ok(body, r.length, &w, &h) && ui && ui->texture_create) {
            uint8_t *rgba = stbi_load_from_memory(body, (int)r.length, &w, &h, &comp, 4);
            if (rgba) {
                tex = ui->texture_create(ui->ctx, w, h, rgba, w * 4, 0);
                stbi_image_free(rgba);
            }
        }
        free(body);
    }
    if (!tex) online_core_log("avatars: a friend's picture did not load (%d)", status);   // never whose, never the URL

    const MkwUiApi *ui = ui_api();
    plat_lock(&g_lock);
    Slot *s = NULL;
    for (int i = 0; i < SLOTS && !s; i++)
        if (g_slot[i].state == S_LOADING && !strcmp(g_slot[i].url, url)) s = &g_slot[i];
    if (gen != g_gen || !s) {   // the core stopped, or the slot went to another picture meanwhile
        if (tex && ui && ui->texture_destroy) ui->texture_destroy(ui->ctx, tex);
    } else if (tex) {
        s->state = S_READY, s->texture = tex;
        g_loads++;
    } else {
        s->state = S_FAILED, s->failed_ms = plat_ms();
    }
    g_job_posted = 0;
    if (gen == g_gen) kick();
    plat_unlock(&g_lock);
    if (tex) ui_invalidate();
}

uint32_t discord_avatar_texture(const char *url) {
    if (!url || strncmp(url, CDN, sizeof CDN - 1) || strlen(url) >= sizeof g_slot[0].url) return 0;
    const MkwUiApi *ui = ui_api();
    if (!ui || !ui->texture_create) return 0;
    const uint64_t now = plat_ms();
    plat_lock(&g_lock);
    if (!g_hooked) g_hooked = online_core_on_stop(release);
    Slot *mine = NULL, *free_slot = NULL, *oldest = NULL;
    for (int i = 0; i < SLOTS; i++) {
        Slot *s = &g_slot[i];
        if (s->state != S_FREE && !strcmp(s->url, url)) mine = s;
        else if (s->state == S_FREE && !free_slot) free_slot = s;
        else if (s->state != S_LOADING && (!oldest || s->used_ms < oldest->used_ms)) oldest = s;
    }
    uint32_t tex = 0;
    if (mine) {
        mine->used_ms = now;
        if (mine->state == S_READY) tex = mine->texture;
        else if (mine->state == S_FAILED && now - mine->failed_ms >= RETRY_MS) mine->state = S_WANTED, kick();
        plat_unlock(&g_lock);
        return tex;
    }
    Slot *at = free_slot ? free_slot : oldest && now - oldest->used_ms >= KEEP_MS ? oldest : NULL;
    if (at) {   // a new picture: the least recently shown one makes room
        drop(at, ui);
        at->state = S_WANTED, at->used_ms = now;
        memcpy(at->url, url, strlen(url) + 1);
        kick();
    }
    plat_unlock(&g_lock);
    return 0;
}

int discord_avatar_loads(void) {
    plat_lock(&g_lock);
    int n = g_loads;
    plat_unlock(&g_lock);
    return n;
}
