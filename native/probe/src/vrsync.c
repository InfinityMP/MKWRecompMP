// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
#include "vrsync.h"

#include "guesthook.h"
#include "log.h"
#include "plat.h"

#include <string.h>

static const struct game_addrs *g_a;
static uint64_t g_orig;

static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static uint8_t *at(uint64_t addr) { return (uint8_t *)(uintptr_t)addr; }

// The game's thread only: each mode's answer as last read, and what was written.
static struct vrsync_mode g_modes[VRSYNC_MODES];

// For the logging thread: per mode, how many pairs were written and the last rating's bits.
static volatile int32_t g_writes[VRSYNC_MODES], g_rating_bits[VRSYNC_MODES];

// The pair the save writer reads (two floats; guest memory is host memory, 1:1). The game's thread only.
static float g_pair[2];

static void logger(void *arg) {
    (void)arg;
    int32_t said[VRSYNC_MODES] = {0};
    static const char *const kMode[VRSYNC_MODES] = {"races", "battle", "knockout"};
    for (;;) {
        plat_sleep_ms(1000);
        for (int i = 0; i < VRSYNC_MODES; i++) {
            int32_t n = plat_load(&g_writes[i]);
            if (n == said[i]) continue;
            said[i] = n;
            int32_t bits = plat_load(&g_rating_bits[i]);
            float r;
            memcpy(&r, &bits, sizeof r);
            mkwmp_log("saved VR: %s: the server's rating %.3f saved with coefficient 1.0 (VR %d in the menu; %d time(s))",
                      kMode[i], (double)r, 3000 + (int)(3.0f * (r < 500.0f ? 500.0f : r > 3500.0f ? 3500.0f : r)), n);
        }
    }
}

void vrsync_after_update(Cpu *c) {
    const struct game_addrs *a = g_a;
    if (!a || !probe_online()) return;   // offline: the game's update alone
    uint64_t net = rd64(at(a->vs_net));
    uint64_t reader = net ? rd64(at(net + a->vs_profiles)) : 0;
    if (!reader) return;
    for (int i = 0; i < VRSYNC_MODES; i++) {
        const uint8_t *e = at(reader + a->vs_entries + (uint64_t)i * a->vs_entry_size);
        struct vrsync_mode *m = &g_modes[i];
        memcpy(&m->rating, e, sizeof m->rating);
        m->time = rd64(e + 8);
        m->valid = e[0x10] == 1;
        if (!vrsync_due(m)) continue;
        g_pair[0] = m->rating, g_pair[1] = 1.0f;
        guest_call(c, a->vs_write, 2, (uint64_t)i, (uint64_t)(uintptr_t)g_pair, 0, 0);
        m->written = 1, m->written_at = m->time;
        int32_t bits;
        memcpy(&bits, &m->rating, sizeof bits);
        plat_store(&g_rating_bits[i], bits);
        plat_inc(&g_writes[i]);
    }
}

static void hook(Cpu *c) {
    guesthook_original(c, g_orig);   // first: the plugin API's call_original needs c->pc as it came
    uint64_t ret = c->x[0];          // the update's return: the guest_call below changes x0
    vrsync_after_update(c);
    c->x[0] = ret;
}

int vrsync_install(const struct game_addrs *a) {
    static int tried;
    if (tried) return g_a != NULL;
    tried = 1;
    char v[8] = "";
    if (plat_getenv("MKWMP_NO_VR_SYNC", v, sizeof v) && !strcmp(v, "1")) {
        mkwmp_log("saved VR: off (MKWMP_NO_VR_SYNC=1): the online menu shows the save's own coefficient");
        return 0;
    }
    if (!a || !a->vs_update) {
        mkwmp_log("saved VR: no addresses for this game build: off");
        return 0;
    }
    if (!g_rt.call || (!g_rt.host_fn_at && !g_rt.call_original) || !game_guard_vrsync(a)) {
        mkwmp_log("saved VR: guard mismatch: off");
        return 0;
    }
    if (!plat_thread_start(logger, NULL)) {
        mkwmp_log("saved VR: no thread for its log: off");
        return 0;
    }
    g_a = a;   // before the hook goes in: it may run at once
    if (!guesthook_vtable(a->vs_slot, 0, hook, &g_orig)) {
        mkwmp_log("saved VR: the online menu's update could not be hooked: off");
        g_a = NULL;
        return 0;
    }
    mkwmp_log("saved VR: on: each answer of the server's ratings is saved with coefficient 1.0, so the online menu "
              "shows the server's VR");
    return 1;
}
