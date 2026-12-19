// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
#include "coursevote.h"

#include "guesthook.h"
#include "log.h"
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { L_ITEMS = 0, L_CAP = 8, L_HEAD = 0xc, L_COUNT = 0x10, MAX_CAP = 64, OPTIONS = 4 };

static const struct game_addrs *g_a;
static uint64_t g_orig_draw, g_orig_vote;

static int32_t rds32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static void wr32(uint8_t *p, int32_t v) { memcpy(p, &v, 4); }
static uint8_t *at(uint64_t addr) { return (uint8_t *)(uintptr_t)addr; }

static int sane(const uint8_t *list) {
    if (!list || !rd64(list + L_ITEMS)) return 0;
    int32_t cap = rds32(list + L_CAP), head = rds32(list + L_HEAD), count = rds32(list + L_COUNT);
    return cap > 0 && cap <= MAX_CAP && head >= 0 && head < cap && count >= 0 && count <= cap;
}

uint32_t coursevote_newest(const uint8_t *list) {
    if (!sane(list) || !rds32(list + L_COUNT)) return 0;
    int32_t i = (rds32(list + L_HEAD) + rds32(list + L_COUNT) - 1) % rds32(list + L_CAP);
    return rd32(at(rd64(list + L_ITEMS)) + 4 * (size_t)i);
}

uint32_t coursevote_pushes(const uint8_t *list) {
    if (!sane(list)) return 0;
    return (uint32_t)rds32(list + L_HEAD) << 8 | (uint32_t)rds32(list + L_COUNT);
}

void coursevote_cut(uint8_t *list, int keep, struct coursevote_cut *u) {
    memset(u, 0, sizeof *u);
    if (keep < 1 || !sane(list)) return;
    u->head = rds32(list + L_HEAD), u->count = rds32(list + L_COUNT);
    if (u->count <= keep) return;
    u->cut_head = (u->head + u->count - keep) % rds32(list + L_CAP), u->cut_count = keep;
    wr32(list + L_HEAD, u->cut_head), wr32(list + L_COUNT, u->cut_count);
    u->on = 1;
}

void coursevote_uncut(uint8_t *list, const struct coursevote_cut *u) {
    if (!u->on || !sane(list)) return;
    int32_t cap = rds32(list + L_CAP), added = rds32(list + L_COUNT) - u->cut_count;
    if (rds32(list + L_HEAD) != u->cut_head || added < 0) return;   // cleared or rewritten by the game: its own now
    int32_t head = u->head, count = u->count + added;
    if (count > cap) head = (head + count - cap) % cap, count = cap;   // the added ones took the oldest ones' places
    wr32(list + L_HEAD, head), wr32(list + L_COUNT, count);
}

// ---- what the game's thread saw, for the logging thread (no file and no log on the game's thread): lines, each slot
// taken by an atomic ticket and handed over by its `ready` flag; a full ring drops the line and counts it
enum { RING = 16 };
typedef struct {
    volatile int32_t ready;
    int32_t seq;
    char text[220];
} Line;
static Line g_ring[RING];
static volatile int32_t g_ticket, g_lost;

__attribute__((format(printf, 1, 2))) static void say(const char *fmt, ...) {
    int32_t seq = plat_inc(&g_ticket);
    Line *e = &g_ring[(uint32_t)seq % RING];
    if (plat_load(&e->ready)) { plat_inc(&g_lost); return; }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->text, sizeof e->text, fmt, ap);
    va_end(ap);
    e->seq = seq;
    plat_store(&e->ready, 1);
}

static void logger(void *arg) {
    (void)arg;
    int32_t lost_said = 0;
    for (;;) {
        plat_sleep_ms(500);
        for (;;) {
            Line *next = NULL;
            for (int i = 0; i < RING; i++)
                if (plat_load(&g_ring[i].ready) && (!next || g_ring[i].seq < next->seq)) next = &g_ring[i];
            if (!next) break;
            mkwmp_log("course vote: %s", next->text);
            plat_store(&next->ready, 0);
        }
        int32_t lost = plat_load(&g_lost);
        if (lost != lost_said) mkwmp_log("course vote: %d line(s) not logged", lost - lost_said), lost_said = lost;
    }
}

// The node's own class (plugin API: an override sees every indirect caller of the function), while online
static int ours(uint64_t node, uint64_t vtable) { return g_a && node && probe_online() && rd64(at(node)) == vtable; }

static int online_host(Cpu *c, const struct game_addrs *a) {   // guest calls
    return (guest_call(c, a->cv_connected, 0, 0, 0, 0, 0) & 1) && (guest_call(c, a->cv_is_host, 0, 0, 0, 0, 0) & 1);
}

// Four option pointers at `at_` (8 bytes each): the courses (0: none). 1 when all four are there (the game's own test)
static int options(uint64_t at_, uint32_t out[OPTIONS]) {
    int all = 1;
    for (int i = 0; i < OPTIONS; i++) {
        uint64_t o = rd64(at(at_ + 8 * (unsigned)i));
        out[i] = o ? rd32(at(o + 4)) : 0;
        if (!out[i]) all = 0;
    }
    return all;
}

// ---- the draw. The node of this game's last SendVoteElection, when it was entered, and whether this game drew there
static struct { uint64_t node, ms; int drew; } g_send;
// The vote node in which this game has no options, since when, and its last such frame
static struct { uint64_t node, since, last; } g_wait;
static int g_again;   // inside a draw of ours: the hook only passes it on
static volatile int32_t g_drawing;   // the host's lists are cut (draw): not this game's history for other threads

// Run the node's enter with the host's raced list cut to `keep` races and its destinations to `keep_dests` (0: as they
// are). first: it is the game's own call (the original, with the registers as they came); else a call of ours.
static void draw(Cpu *c, const struct game_addrs *a, uint64_t node, int keep, int keep_dests, int first) {
    uint64_t g = rd64(at(a->re_global));
    uint8_t *raced = g ? at(rd64(at(g + a->cv_raced))) : NULL, *dests = g ? at(rd64(at(g + a->cv_dests))) : NULL;
    struct coursevote_cut r = {0}, d = {0};
    plat_store(&g_drawing, 1);   // coursevote_raced_now reads nothing while a list is cut
    if (keep && raced) coursevote_cut(raced, keep, &r);
    if (keep_dests && dests) coursevote_cut(dests, keep_dests, &d);
    if (first) guesthook_original(c, g_orig_draw);
    else {
        g_again = 1;
        guest_call(c, a->cv_enter, 1, node, 0, 0, 0);
        g_again = 0;
    }
    if (d.on) coursevote_uncut(dests, &d);
    if (r.on) coursevote_uncut(raced, &r);
    plat_store(&g_drawing, 0);
}

// Draw (and send) again until all four options have a course; the options after it
// (keep[i] races and keep_dests[i] destinations at try i)
static int draw_full(Cpu *c, const struct game_addrs *a, uint64_t node, const int *keep, const int *keep_dests, int n,
                     uint32_t opt[OPTIONS]) {
    uint64_t gen = rd64(at(node + a->cv_gen));
    for (int i = 0; gen && i < n; i++) {
        draw(c, a, node, keep[i], keep_dests[i], 0);
        if (options(gen + a->cv_options, opt)) return 1;
    }
    return 0;
}

// SendVoteElection's enter: the host draws the options in this one call; on everyone else it does nothing
static void hook_draw(Cpu *c) {
    const struct game_addrs *a = g_a;
    uint64_t node = c->x[0], g = !g_again && a && ours(node, a->cv_vtable) ? rd64(at(a->re_global)) : 0;
    if (!g) { guesthook_original(c, g_orig_draw); return; }
    g_send.node = node, g_send.ms = plat_ms(), g_send.drew = 0;
    g_wait.node = 0;   // a new vote
    const uint8_t *raced = at(rd64(at(g + a->cv_raced)));
    uint32_t last = coursevote_newest(raced);
    int32_t n_raced = last ? rds32(raced + L_COUNT) : 0;
    // the game's own call first (the plugin API needs c->pc as it came), with only the newest COURSEVOTE_KEEP_RACED races
    // left out: 2 races in 3 are on the courses themselves (hacks.h), and 24 of them would leave too few for 4 options
    // A slot the draw gives no course keeps what it held: last vote's course on a game that was the host before, which
    // looks like a full draw. Its course is cleared first, so the empty slot shows and is drawn again; put back on a
    // game that is not the host (whose enter draws nothing).
    uint64_t gen0 = rd64(at(node + a->cv_gen)), slot[OPTIONS] = {0};
    uint32_t held[OPTIONS] = {0};
    for (int i = 0; gen0 && i < OPTIONS; i++) {
        slot[i] = rd64(at(gen0 + a->cv_options + 8 * (unsigned)i));
        if (slot[i] && plat_mem_readable(at(slot[i])) >= 8) held[i] = rd32(at(slot[i] + 4)), wr32(at(slot[i] + 4), 0);
        else slot[i] = 0;
    }
    draw(c, a, node, COURSEVOTE_KEEP_RACED, 0, 1);
    uint64_t ret = c->x[0], gen = rd64(at(node + a->cv_gen));
    int host = gen && online_host(c, a);
    for (int i = 0; !host && i < OPTIONS; i++)
        if (slot[i] && !rd32(at(slot[i] + 4))) wr32(at(slot[i] + 4), (int32_t)held[i]);
    if (host) {
        g_send.drew = 1;
        static const int fewer[] = {COURSEVOTE_KEEP_RACED, 1}, fewer_dests[] = {1, 1};
        uint32_t opt[OPTIONS], was[OPTIONS];
        int full = options(gen + a->cv_options, opt);
        if (!full) {
            memcpy(was, opt, sizeof was);
            full = draw_full(c, a, node, fewer, fewer_dests, 2, opt);
            say("the draw left an option empty (%08x %08x %08x %08x): drawn again, %s", was[0], was[1], was[2], was[3],
                full ? "all four are there" : "still not all four");
        }
        say("this game is the host: options %08x %08x %08x %08x after %08x (%d races listed)", opt[0], opt[1],
            opt[2], opt[3], last, n_raced);
    }
    c->x[0] = ret;
}

// ---- the vote. A guest waits in VoteCourse's update until it has all four options; a game that is the host goes on
// without them. So when the host is gone before its options arrived, nobody sends any: the next host votes on four empty
// options, the others cannot vote, and the lobby stands still.
enum { PASS, HOLD };

// Before the game's own update. HOLD: leave the update out this frame (a moment, for options that may still come).
static int before_vote(Cpu *c, const struct game_addrs *a, uint64_t node, uint64_t now) {
    uint32_t opt[OPTIONS];
    if (at(node)[a->vc_made] || options(node + a->vc_options, opt)) { g_wait.node = 0; return PASS; }
    if (g_wait.node != node || now - g_wait.last > 1000) g_wait.node = node, g_wait.since = now;
    g_wait.last = now;
    if (!online_host(c, a)) return PASS;   // a guest: the game waits by itself
    if (g_send.drew && now - g_send.ms < COURSEVOTE_DREW_MS) return PASS;   // this vote's host all along: as the game does
    if (now - g_wait.since < COURSEVOTE_GRACE_MS) return HOLD;
    unsigned waited = (unsigned)((now - g_wait.since) / 1000);
    uint64_t send = g_send.node;
    g_wait.node = 0;
    if (!send || plat_mem_readable(at(send)) < 0x60 || !ours(send, a->cv_vtable)) {
        say("this game is the host of a vote without options for %u s, and has no node to draw with", waited);
        return PASS;
    }
    static const int keep[] = {COURSEVOTE_KEEP_RACED, COURSEVOTE_KEEP_RACED, 1}, keep_dests[] = {0, 1, 1};
    int full = draw_full(c, a, send, keep, keep_dests, 3, opt);
    g_send.drew = 1, g_send.ms = now;
    uint64_t gen = rd64(at(send + a->cv_gen));
    for (int i = 0; full && i < OPTIONS; i++) {   // what the message does on every other game (type and course)
        uint64_t from = rd64(at(gen + a->cv_options + 8 * (unsigned)i)), to = rd64(at(node + a->vc_options + 8 * (unsigned)i));
        if (to) memcpy(at(to), at(from), 8);
    }
    say("this game became the host of a vote without options for %u s: %s %08x %08x %08x %08x", waited,
        full ? "drew and sent" : "could not draw all four:", opt[0], opt[1], opt[2], opt[3]);
    return PASS;
}

static void hook_vote(Cpu *c) {
    const struct game_addrs *a = g_a;
    uint64_t node = c->x[0];
    if (a && ours(node, a->vc_vtable)) {
        Cpu was = *c;
        int hold = before_vote(c, a, node, plat_ms()) == HOLD;
        // the original needs the registers and c->pc as they came
        memcpy(c->x, was.x, sizeof c->x), c->sp = was.sp, c->pc = was.pc;
        if (hold) return;
    }
    guesthook_original(c, g_orig_vote);
}

// One read of the raced list: its newest course and where its head and count stand (0: unreadable)
static int raced_once(const struct game_addrs *a, uint32_t *newest, uint32_t *pushes) {
    if (plat_mem_readable(at(a->re_global)) < 8) return 0;
    uint64_t g = rd64(at(a->re_global));
    if (!g || plat_mem_readable(at(g + a->cv_raced)) < 8) return 0;
    const uint8_t *raced = at(rd64(at(g + a->cv_raced)));
    if (!raced || plat_mem_readable(raced) < L_COUNT + 4 || !sane(raced)) return 0;
    if (plat_mem_readable(at(rd64(raced + L_ITEMS))) < 4 * (size_t)rds32(raced + L_CAP)) return 0;
    *newest = coursevote_newest(raced);
    *pushes = coursevote_pushes(raced);
    return 1;
}

int coursevote_raced_now(uint32_t *newest, uint32_t *pushes) {
    const struct game_addrs *a = g_a;
    uint32_t n1, p1, n2, p2;
    if (!a || plat_load(&g_drawing) || !raced_once(a, &n1, &p1)) return 0;
    if (!raced_once(a, &n2, &p2) || plat_load(&g_drawing) || n1 != n2 || p1 != p2) return 0;   // torn or cut meanwhile
    *newest = n1, *pushes = p1;
    return 1;
}

int coursevote_install(const struct game_addrs *a) {
    static int tried;
    if (tried) return g_a != NULL;
    tried = 1;
    char off[8] = "";
    if (plat_getenv("MKWMP_NO_COURSE_VOTE", off, sizeof off) && !strcmp(off, "1")) {
        mkwmp_log("course vote: off (MKWMP_NO_COURSE_VOTE=1)");
        return 0;
    }
    if (!a || !a->cv_enter) {
        mkwmp_log("course vote: no addresses for this game build: off");
        return 0;
    }
    if (!g_rt.call || (!g_rt.host_fn_at && !g_rt.call_original) || !game_guard_coursevote(a)) {
        mkwmp_log("course vote: guard mismatch: off");
        return 0;
    }
    if (!plat_thread_start(logger, NULL)) {
        mkwmp_log("course vote: no thread for its log: off");
        return 0;
    }
    g_a = a;   // before the hooks go in: they may run at once
    if (!guesthook_vtable(a->cv_vtable, a->cv_slot, hook_draw, &g_orig_draw)) {
        g_a = NULL;
        mkwmp_log("course vote: the hook did not go in: off");
        return 0;
    }
    int vote = guesthook_vtable(a->vc_vtable, a->vc_slot, hook_vote, &g_orig_vote);
    mkwmp_log("course vote: on: online, as the host, the options are never empty; "
              "a new host sends options when there are none (%s)", vote ? "on" : "off");
    return 1;
}
