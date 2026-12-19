// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// No online play with mkw-recomp's cheating hacks (hacks.h).
#include "hacks.h"

#include "log.h"
#include "rtapi.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int same(const char *a, const char *b) {
    for (; *a && *b; ++a, ++b)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return !*a && !*b;
}

// the value without the blanks around it, in buf
static const char *trimmed(const char *v, char *buf, size_t cap) {
    if (!v) return "";
    while (*v == ' ' || *v == '\t') ++v;
    size_t n = strlen(v);
    while (n > 0 && (v[n - 1] == ' ' || v[n - 1] == '\t' || v[n - 1] == '\r' || v[n - 1] == '\n')) --n;
    if (n >= cap) n = cap - 1;
    memcpy(buf, v, n);
    buf[n] = 0;
    return buf;
}

int hacks_cfg_bool(const char *value) {
    char buf[64];
    const char *v = trimmed(value, buf, sizeof buf);
    if (!*v || same(v, "0") || same(v, "off") || same(v, "false") || same(v, "no")) return 0;
    if (same(v, "1") || same(v, "on") || same(v, "true") || same(v, "yes")) return 1;
    char *end = NULL;
    const long n = strtol(v, &end, 10);
    return end && end != v && !*end && n != 0;
}

// set: there is a value (not empty after the blanks)
static int set(const char *value) {
    char buf[64];
    return *trimmed(value, buf, sizeof buf) != 0;
}

unsigned hacks_scan(const char *(*get)(const char *key)) {
    if (!get) return 0;
    unsigned mask = 0;
    char buf[64];
    // Turbo: on unless empty or "off" (its values are speeds; "0", "false", "no" read as off too)
    const char *t = trimmed(get(MKWMP_CFG("TURBO")), buf, sizeof buf);
    if (*t && !same(t, "off") && !same(t, "0") && !same(t, "false") && !same(t, "no")) mask |= HACK_TURBO;
    if (hacks_cfg_bool(get(MKWMP_CFG("FREEZE_KEYS")))) mask |= HACK_FREEZE;
    if (set(get(MKWMP_CFG("SEED")))) mask |= HACK_SEED;
    if (set(get(MKWMP_CFG("INPUT_SCRIPT")))) mask |= HACK_INPUT_SCRIPT;
    const char *hz = trimmed(get(MKWMP_CFG("LOGIC_HZ")), buf, sizeof buf);
    if (*hz && strcmp(hz, "60") != 0) mask |= HACK_LOGIC_HZ;
    return mask;
}

static const struct {
    unsigned bit;
    const char *key, *words;
} kHacks[] = {
    {HACK_TURBO, MKWMP_CFG("TURBO"), "Turbo"},
    {HACK_FREEZE, MKWMP_CFG("FREEZE_KEYS"), "Freeze keys"},
    {HACK_SEED, MKWMP_CFG("SEED"), "Same randomness every time"},
    {HACK_INPUT_SCRIPT, MKWMP_CFG("INPUT_SCRIPT"), "An input script"},
    {HACK_LOGIC_HZ, MKWMP_CFG("LOGIC_HZ"), "A logic rate other than 60"},
};

size_t hacks_describe(unsigned mask, int keys, char *out, size_t cap) {
    if (!out || !cap) return 0;
    out[0] = 0;
    size_t n = 0;
    for (size_t i = 0; i < sizeof kHacks / sizeof kHacks[0]; ++i) {
        if (!(mask & kHacks[i].bit)) continue;
        const int w = snprintf(out + n, cap - n, "%s%s", n ? (keys ? " " : ", ") : "", keys ? kHacks[i].key : kHacks[i].words);
        if (w < 0 || (size_t)w >= cap - n) {
            n = strlen(out);
            break;
        }
        n += (size_t)w;
    }
    return n;
}

unsigned hacks_decide(unsigned scanned, int locked, int lock_mask) {
    // locked: the runtime neutralised the live ones; what it could not (and is on) is in its mask
    if (locked) return (unsigned)lock_mask & HACKS_BLOCKING;
    return scanned & HACKS_BLOCKING;
}

// ---- the runtime
static int (*g_lock)(int);
static void (*g_toast)(const char *, const char *);
static volatile int g_locked;     // hacks_lock(1) was called and not released
static volatile unsigned g_shown; // the mask last refused (shown once per change)

static int g_native;              // the runtime's own overlay has Settings > Hacks (hacks_set_native)
static void (*g_report)(unsigned);

void hacks_set_runtime(int (*lock)(int), void (*toast)(const char *, const char *)) {
    g_lock = lock;
    g_toast = toast;
}

void hacks_set_native(int native, void (*report)(unsigned mask)) {
    g_native = native;
    g_report = report;
}

size_t hacks_refusal_text(unsigned mask, int native, char *out, size_t cap) {
    char words[200];
    if (!out || !cap) return 0;
    out[0] = 0;
    if (!hacks_describe(mask, 0, words, sizeof words)) return 0;
    const int many = strchr(words, ',') != NULL;
    int w;
    if (!native)   // the runtime's menu is closed to players (menu_redirect): the launcher takes them out at its next online start
        w = snprintf(out, cap, "%s %s on: online play is off while " MKWMP_RUNTIME_NAME "'s hacks are on. Close the game and press PLAY in MKWRecompMP: it turns %s off.",
                     words, many ? "are" : "is", many ? "them" : "it");
    else   // what only applies when the game starts needs the game started again
        w = snprintf(out, cap, "%s %s on: online play is off while " MKWMP_RUNTIME_NAME "'s hacks are on. Turn %s off in Settings > Hacks%s.", words,
                     many ? "are" : "is", many ? "them" : "it",
                     mask & (HACK_SEED | HACK_LOGIC_HZ) ? ", then start the game again" : ", then choose Online Play again");
    return w < 0 ? 0 : (size_t)w < cap ? (size_t)w : cap - 1;
}

unsigned hacks_preview(void) {
    const unsigned scanned = hacks_scan(g_rt.cfg_get) & HACKS_BLOCKING;
    // with hacks_lock the runtime makes the live ones inert while online: only what applies at the game's start is
    // sure to refuse
    return g_lock ? scanned & (HACK_SEED | HACK_LOGIC_HZ) : scanned;
}

static unsigned decide_now(void) {
    const unsigned scanned = hacks_scan(g_rt.cfg_get);
    if (g_lock) {
        const int mask = g_lock(1);
        g_locked = 1;
        static volatile int code_said;
        if ((mask & HACK_CODE_MODS) && !code_said) {
            code_said = 1;
            mkwmp_log("hacks: the game runs with a mod's exefs code built in (allowed online; it may change the game's pacing)");
        }
        return hacks_decide(scanned, 1, mask);
    }
    return hacks_decide(scanned, 0, 0);
}

static void refused(unsigned mask, const char *what) {
    char keys[160];
    hacks_describe(mask, 1, keys, sizeof keys);
    mkwmp_log("hacks: %s on: %s", keys, what);
    if (g_shown == mask) return;
    g_shown = mask;
    if (g_report) g_report(mask);
    if (g_toast) {
        char body[360];
        hacks_refusal_text(mask, g_native, body, sizeof body);
        g_toast("Online play is off", body);
    }
}

static void classic_release(void);

void hacks_offline(void) {
    if (g_locked && g_lock) g_lock(0);
    g_locked = 0;
    classic_release();
}

// ---- Classic Grand Prix: off for everyone online. Classic VS: off, or with a reader of the raced course on for 2 races
// in 3 (hacks.h)
enum { RETRY_TICKS = 5, LOUD_AFTER = 3 };   // hacks_watch ticks (about 1 s each) between tries; tries before a warning
static int (*g_set)(int, const char *, const char *);
static void (*g_apply)(void);
static int (*g_raced)(uint32_t *, uint32_t *);   // hacks_set_raced
static volatile int32_t g_lock_classic;    // enforce and release one at a time (the online thread, the watch, a leave)
static int g_live;                         // between going online and leaving: nothing is set outside it
static unsigned g_tick;                    // classic_enforce calls
static unsigned g_tried_at[2], g_tries[2]; // the tick of the last try per switch and the tries for what is wanted now
static int g_want_seen[2];                 // the value those tries were for
static int g_have_base;                    // the raced list was read once since going online
static uint32_t g_pushes;                  // its head and count then, or at the last decision
static uint32_t g_decided;                 // the raced course of the last decision (0: none yet)
static int g_vs_want;                      // what that decision wants of MKW_CLASSIC_VS
static int g_vs_ours;                      // this mod asked for MKW_CLASSIC_VS on (off again when leaving online)

static void classic_lock(void) {
    while (__atomic_exchange_n(&g_lock_classic, 1, __ATOMIC_ACQUIRE)) {}
}
static void classic_unlock(void) { __atomic_store_n(&g_lock_classic, 0, __ATOMIC_RELEASE); }

void hacks_set_classic(int (*set)(int, const char *, const char *), void (*apply)(void)) {
    classic_lock();
    g_set = set;
    g_apply = apply;
    g_tries[0] = g_tries[1] = 0, g_tried_at[0] = g_tried_at[1] = 0, g_want_seen[0] = g_want_seen[1] = -1;
    classic_unlock();
}

void hacks_set_raced(int (*now)(uint32_t *newest, uint32_t *pushes)) {
    classic_lock();
    g_raced = now;
    g_have_base = 0, g_decided = 0, g_vs_want = 0;
    classic_unlock();
}

uint32_t hacks_mix32(uint32_t h) {   // MurmurHash3's finaliser
    h ^= h >> 16, h *= 0x85ebca6bu, h ^= h >> 13, h *= 0xc2b2ae35u, h ^= h >> 16;
    return h;
}

int hacks_road_after(uint32_t course) { return course && hacks_mix32(course) % 3 == 0; }

// MKW_CLASSIC_VS as the rule wants it now (1: on). A course the game adds to its raced list (its head or count moved,
// also for the same course again) decides; the list as it was when going online is history and decides nothing.
static int vs_wanted(void) {
    uint32_t last = 0, pushes = 0;
    if (!g_raced || !g_raced(&last, &pushes)) return g_decided ? g_vs_want : 0;
    if (!g_have_base) {
        g_have_base = 1, g_pushes = pushes;
    } else if (pushes != g_pushes) {
        g_pushes = pushes;
        if (last) {
            g_decided = last;
            g_vs_want = !hacks_road_after(last);
            mkwmp_log("hacks: race on %08x: the next race is %s (MKW_CLASSIC_VS %s)", last,
                      g_vs_want ? "on a course" : "an intermission", g_vs_want ? "on" : "off");
        }
    }
    return g_decided ? g_vs_want : 0;
}

// The switches it asked the runtime to change (bit 1 Grand Prix, 2 VS). Called with the lock held.
static unsigned classic_enforce_locked(int fresh) {
    static const char *const keys[2] = {HACKS_CLASSIC_GP, HACKS_CLASSIC_VS};
    if (!g_set || !g_rt.cfg_get) return 0;
    if (fresh) {   // each going online tries again, and decides again from the next race on
        g_live = 1;
        g_tries[0] = g_tries[1] = 0, g_want_seen[0] = g_want_seen[1] = -1;
        g_have_base = 0, g_decided = 0, g_vs_want = 0;
    }
    if (!g_live) return 0;   // left online meanwhile
    ++g_tick;
    const int want[2] = {0, vs_wanted()};
    unsigned changed = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (hacks_cfg_bool(g_rt.cfg_get(keys[i])) == want[i]) {
            if (g_tries[i] >= LOUD_AFTER) mkwmp_log("hacks: %s is %s at last", keys[i], want[i] ? "on" : "off");
            g_tries[i] = 0, g_want_seen[i] = want[i];
            g_tried_at[i] = g_tick - RETRY_TICKS;   // as wanted: a change after it (the player's) is set at once
            continue;
        }
        if (g_want_seen[i] != want[i]) g_tries[i] = 0, g_want_seen[i] = want[i];   // a new decision: at once
        else if (g_tick - g_tried_at[i] < RETRY_TICKS) continue;                  // asked: give it a moment
        g_tried_at[i] = g_tick;
        const int r = g_set(HACKS_TAB, keys[i], want[i] ? "1" : "0");
        if (++g_tries[i] == LOUD_AFTER)   // a queued set that never lands, or a value the environment pins
            mkwmp_log("hacks: %s is still not %s after %u tries%s: this game may race a different course than the others",
                      keys[i], want[i] ? "on" : "off", g_tries[i], r ? " (refused by the runtime)" : "");
        else if (g_tries[i] < LOUD_AFTER)
            mkwmp_log("hacks: %s turned %s for online play%s", keys[i], want[i] ? "on" : "off",
                      r ? " (refused by the runtime)" : "");
        if (!r) {
            changed |= 1u << i;
            if (i == 1 && want[i]) g_vs_ours = 1;
        }
    }
    if (changed && g_apply) g_apply();
    return changed;
}

static unsigned classic_enforce(int fresh) {
    classic_lock();
    const unsigned changed = classic_enforce_locked(fresh);
    classic_unlock();
    return changed;
}

// Leaving online: nothing is set any more, and Classic VS goes back off if this mod asked for it on (offline it would make
// every VS race a course), also when that set is still queued
static void classic_release(void) {
    classic_lock();
    g_live = 0;
    g_have_base = 0, g_decided = 0, g_vs_want = 0;
    if (g_vs_ours && g_set) {
        g_vs_ours = 0;
        const int r = g_set(HACKS_TAB, HACKS_CLASSIC_VS, "0");
        mkwmp_log("hacks: %s turned off: offline%s", HACKS_CLASSIC_VS, r ? " (refused by the runtime)" : "");
        if (!r && g_apply) g_apply();
    }
    classic_unlock();
}

unsigned hacks_going_online(void) {
    const unsigned mask = decide_now();
    if (!mask) {
        if (g_shown && g_report) g_report(0);   // what was refused is allowed again
        g_shown = 0;
        classic_enforce(1);
        return 0;
    }
    hacks_offline();
    refused(mask, "online refused");
    return mask;
}

unsigned hacks_watch(void) {
    const unsigned mask = decide_now();
    if (!mask) {
        classic_enforce(0);   // the player switched one on while online
        return 0;
    }
    hacks_offline();
    refused(mask, "online refused (the online session ends)");
    return mask;
}
