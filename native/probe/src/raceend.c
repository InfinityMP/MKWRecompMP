// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
#include "raceend.h"

#include "guesthook.h"
#include "log.h"
#include "plat.h"

#include <stdio.h>
#include <string.h>

static const struct game_addrs *g_a;
static uint64_t g_orig[2];

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static int32_t rds32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }
static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static void wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static uint8_t *at(uint64_t addr) { return (uint8_t *)(uintptr_t)addr; }

// ---- what the game's thread saw, for the logging thread: a ring of slots, each taken by an atomic ticket and handed
// over by its `ready` flag (no lock, no wait; a full ring drops the event and counts it)
enum { EV_SEEN = 1, EV_TIMER, EV_FINAL, EV_WAIT, EV_ACCEPT, EV_TAKEN, EV_LEFT, RING = 16 };
typedef struct {
    volatile int32_t ready;
    int32_t seq, kind, n;
    uint32_t a, b;
    struct raceend_snap s;
} Event;
static Event g_ring[RING];
static volatile int32_t g_ticket, g_lost;

static void record(int kind, const struct raceend_snap *s, uint32_t a, uint32_t b, int n) {
    int32_t seq = plat_inc(&g_ticket);
    Event *e = &g_ring[(uint32_t)seq % RING];
    if (plat_load(&e->ready)) { plat_inc(&g_lost); return; }   // the logger is behind: dropped, counted
    e->seq = seq, e->kind = kind, e->n = n, e->a = a, e->b = b, e->s = *s;
    plat_store(&e->ready, 1);
}

static int popcount(uint32_t v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

static void log_event(const Event *e) {
    char what[96];
    switch (e->kind) {
    case EV_SEEN: snprintf(what, sizeof what, "an online race"); break;
    case EV_TIMER:
        snprintf(what, sizeof what, "timer %#x armed, limit %u -> %u frames", e->a, e->b >> 16, e->b & 0xffff);
        break;
    case EV_FINAL: snprintf(what, sizeof what, "the server's result is final"); break;
    case EV_WAIT: snprintf(what, sizeof what, "the server's result final %d s ago, not taken", e->n); break;
    case EV_ACCEPT:
        snprintf(what, sizeof what, "the server's list accepted for %#x (%d made eligible)", e->a, e->n);
        break;
    case EV_TAKEN: snprintf(what, sizeof what, "the game took the result as final"); break;
    case EV_LEFT: snprintf(what, sizeof what, "the race was left without taking the result"); break;
    default: return;
    }
    const struct raceend_snap *s = &e->s;
    mkwmp_log("race end: %s | race %#x (%d) left %#x out %#x gone %#x | present %u count %u | done %#x ranked %#x "
              "eligible %#x local %#x | listed %#x (%u entries, stray %u, doc %u status %u) | taken %u has_id %u "
              "online %u gave_up %#x ranker %u r38 %#x r3c %#x b178 %#x b179 %#x b18e %#x g120 %#x | timer %u/%u",
              what, s->race, popcount(s->race), s->left, s->out, s->gone, s->present, s->count, s->done, s->ranked,
              s->eligible, s->local, s->listed, s->n_listed, s->stray, s->doc, s->status, s->taken, s->has_id,
              s->online, s->gave_up, s->ranker, s->r38, s->r3c, s->b178, s->b179, s->b18e, s->gbits, s->t_count,
              s->t_limit);
}

static void logger(void *arg) {
    (void)arg;
    int32_t lost_said = 0;
    for (;;) {
        plat_sleep_ms(500);
        // every ready slot, oldest first (a slot is never ready twice before it is read)
        for (;;) {
            Event *next = NULL;
            for (int i = 0; i < RING; i++)
                if (plat_load(&g_ring[i].ready) && (!next || g_ring[i].seq < next->seq)) next = &g_ring[i];
            if (!next) break;
            Event e = *next;
            plat_store(&next->ready, 0);
            log_event(&e);
        }
        int32_t lost = plat_load(&g_lost);
        if (lost != lost_said) {
            mkwmp_log("race end: %d event(s) not logged (the log fell behind)", lost - lost_said);
            lost_said = lost;
        }
    }
}

// ---- the game's side ------------------------------------------------------------------------------------------------
void raceend_read(const struct game_addrs *a, const uint8_t *rule, const uint8_t *ri, const uint8_t *doc,
                  const uint8_t *table, const uint8_t *g, struct raceend_snap *s) {
    const struct raceend_layout *L = &a->rel;
    memset(s, 0, sizeof *s);
    s->race = rd32(ri + L->ri_race), s->left = rd32(ri + L->ri_left);
    s->out = rd32(ri + L->ri_out), s->gone = rd32(ri + L->ri_gone);
    s->count = rd32(rule + L->count);
    const uint8_t *players = at(rd64(rule + L->players));
    for (uint32_t i = 0; players && i < 32 && i < s->count; i++) {
        const uint8_t *p = players + (size_t)L->p_size * i;
        if (p[L->p_done] & 1) s->done |= 1u << i;
        if (p[L->p_eligible] == 1) s->eligible |= 1u << i;
        if (rds32(p) >= 0) s->ranked |= 1u << i;
    }
    // local players: a pad index in their player-table entry (0xb5e860 maps an index past the table to entry 0: such
    // an index, or no table at all, counts as local, so it is never touched)
    s->local = 0xffffffffu;
    uint32_t tcount = table ? rd32(table + a->kl.t_count) : 0;
    const uint8_t *items = table ? at(rd64(table + a->kl.t_items)) : NULL;
    if (items) {
        s->local = 0;
        for (uint32_t i = 0; i < 32; i++) {
            if (i >= tcount) { s->local |= 1u << i; continue; }
            const uint8_t *e = items + (size_t)a->kl.t_size * i;
            if (rds32(e + a->kl.t_local) >= 0 || rds32(e + a->kl.t_b) >= 0) s->local |= 1u << i;
        }
        for (uint32_t i = 0; i < tcount && i < 64; i++)
            if (rds32(items + (size_t)a->kl.t_size * i + L->p_present) >= 0) s->present++;
    }
    if (doc) {
        s->doc = 1;
        s->status = (uint8_t)rd32(doc + L->status);
        int seen0 = 0;
        for (uint32_t k = 0; k < L->d_list_n; k++) {
            int32_t v = rds32(doc + L->d_list + 4 * k);
            if (v < 0) continue;
            s->n_listed++;
            if ((uint32_t)v < s->count && v < 32) {
                s->listed |= 1u << v;
                seen0 |= v == 0;
            } else if (!seen0) {
                s->stray = 1;   // before player 0's own entry: the consumer would give player 0 this entry's rank
            }
        }
    }
    s->taken = rule[L->result + L->final_] & 1;
    s->b18e = rule[L->b18e], s->b178 = rule[L->b178], s->b179 = rule[L->b179];
    s->has_id = rule[L->result + L->has_id], s->gave_up = rule[L->gave_up], s->online = rule[L->online];
    s->r38 = rd32(rule + L->r38), s->r3c = rd32(rule + L->r3c);
    s->gbits = g ? rd32(g + L->g_flags) & L->g_mask : 0;
    uint64_t p = rd64(rule + L->rk_a), q = p ? rd64(at(p + L->rk_b)) : 0;
    s->ranker = q && rd64(at(q + L->rk_c)) != 0;
    s->t_limit = rd32(rule + L->t_limit), s->t_count = rd32(rule + L->t_count);
}

int raceend_accept(const struct raceend_layout *L, uint8_t *rule, uint32_t mask) {
    uint32_t count = rd32(rule + L->count);
    uint8_t *players = at(rd64(rule + L->players));
    int n = 0;
    for (uint32_t i = 0; players && i < 32 && i < count; i++) {
        if (!(mask >> i & 1)) continue;
        players[(size_t)L->p_size * i + L->p_eligible] = 1;   // as the game's "finished" handler does (0xc40024)
        n++;
    }
    return n;
}

// RI = [[g + ri_a] + ri_b] + ri_c (0xcd48d0); NULL while there is none
static uint8_t *race_info(const struct raceend_layout *L, uint64_t g) {
    uint64_t p = g ? rd64(at(g + L->ri_a)) : 0;
    uint64_t q = p ? rd64(at(p + L->ri_b)) : 0;
    return q ? at(q + L->ri_c) : NULL;
}

// the player table's header (0xb5e860); NULL while there is none
static uint8_t *player_table(const struct game_addrs *a) {
    uint64_t x = rd64(at(a->re_ptable));
    for (int i = 0; x && i < 5; i++) x = rd64(at(x + a->rel.pt[i]));
    return x ? at(x) : NULL;
}

enum { WAIT_FRAMES = 300 };   // about 5 s of updates
// The game's thread only (the races' updates): what the hook keeps between frames.
static struct {
    uint64_t rule;
    int final_seen, frames, taken_seen, have_last;
    struct raceend_snap last;
} g_st;

void raceend_after_update(Cpu *c, uint64_t rule) {
    const struct game_addrs *a = g_a;
    if (!a || !rule || !probe_online()) return;   // offline: the game's update alone
    const struct raceend_layout *L = &a->rel;
    uint8_t *r = at(rule);
    uint64_t vt = rd64(r);
    if (!vt || (vt != a->re_vtables[0] && vt != a->re_vtables[1])) return;   // not a race's rule (plugin API: the
                                                                             // override sees every indirect caller)
    if (r[L->online] != 1) return;   // the server's referee does not decide this one (a local race)
    uint64_t g = rd64(at(a->re_global));
    uint8_t *ri = race_info(L, g);
    if (!ri) return;
    if (rule != g_st.rule) {
        if (g_st.rule && g_st.have_last && !g_st.taken_seen) record(EV_LEFT, &g_st.last, 0, 0, 0);
        memset(&g_st, 0, sizeof g_st);
        g_st.rule = rule;
    }
    // the server's result: the consumer's own lookup (0x243df84), while the game has not taken it
    uint8_t *res = r + L->result;
    uint8_t *doc = NULL;
    if (!(r[L->gave_up] & 1) && res[L->has_id] == 1 && !(res[L->final_] & 1)) {
        uint64_t sess = guest_call(c, a->re_sess, 1, 0xffffffffull, 0, 0, 0);
        uint64_t d = sess ? guest_call(c, a->re_lookup, 2, sess, rule + L->result + L->id, 0, 0) : 0;
        doc = d ? at(d) : NULL;
    }
    struct raceend_snap s;
    raceend_read(a, r, ri, doc, player_table(a), g ? at(g) : NULL, &s);
    if (!g_st.have_last) record(EV_SEEN, &s, 0, 0, 0);
    g_st.have_last = 1;
    // the error timer, once armed by the first finish: a final that comes late still ends the race before it fires
    if (rd32(r + L->t_id) == a->re_timer_id && s.t_limit == a->re_timer_limit && a->re_timer_new > s.t_limit) {
        wr32(r + L->t_limit, a->re_timer_new);
        record(EV_TIMER, &s, a->re_timer_id, s.t_limit << 16 | (a->re_timer_new & 0xffff), 0);
        s.t_limit = a->re_timer_new;
    }
    if (s.taken) {
        if (!g_st.taken_seen && !s.doc && g_st.have_last) {
            // taken by this frame's update, before the hook looks: the list as the last frame read it
            s.doc = g_st.last.doc, s.status = g_st.last.status, s.listed = g_st.last.listed;
            s.n_listed = g_st.last.n_listed, s.stray = g_st.last.stray;
        }
        if (!g_st.taken_seen) record(EV_TAKEN, &s, 0, 0, 0);
        g_st.taken_seen = 1;
    } else if (s.doc && s.status == 1) {
        if (!g_st.final_seen) record(EV_FINAL, &s, 0, 0, 0), g_st.final_seen = 1;
        else if (++g_st.frames % WAIT_FRAMES == 0) record(EV_WAIT, &s, 0, 0, g_st.frames / 60);
        uint32_t mask = raceend_to_accept(s.race, s.listed, s.done, s.eligible, s.local, s.stray);
        if (mask) {
            int n = raceend_accept(L, r, mask);
            s.eligible |= mask;
            record(EV_ACCEPT, &s, mask, 0, n);   // the game's next update ranks them
        }
    }
    g_st.last = s;
}

static void hook(Cpu *c, int which) {
    uint64_t rule = c->x[0];
    guesthook_original(c, g_orig[which]);   // first: the plugin API's call_original needs c->pc as it came
    uint64_t ret = c->x[0];                 // the update's return: the guest_calls below change x0
    raceend_after_update(c, rule);
    c->x[0] = ret;
}
static void hook_0(Cpu *c) { hook(c, 0); }
static void hook_1(Cpu *c) { hook(c, 1); }

int raceend_install(const struct game_addrs *a) {
    static int tried;
    if (tried) return g_a != NULL;
    tried = 1;
    char v[8] = "";
    if (plat_getenv("MKWMP_NO_RACE_END", v, sizeof v) && !strcmp(v, "1")) {
        mkwmp_log("race end: off (MKWMP_NO_RACE_END=1): an online race ends only by the game's own rule");
        return 0;
    }
    if (!a || !a->re_update) {
        mkwmp_log("race end: no addresses for this game build: the fallback is off (an online race ends only by the "
                  "game's own rule)");
        return 0;
    }
    if (!g_rt.call || (!g_rt.host_fn_at && !g_rt.call_original) || !game_guard_raceend(a)) {
        mkwmp_log("race end: guard mismatch: the fallback is off");
        return 0;
    }
    if (!plat_thread_start(logger, NULL)) {
        mkwmp_log("race end: no thread for its log: the fallback is off");
        return 0;
    }
    g_a = a;   // before the hooks go in: they may run at once
    static const GuestFn kHook[2] = {hook_0, hook_1};
    int ok = 0, want = 0;
    for (int v = 0; v < 2 && a->re_vtables[v]; v++) {
        if (v && !g_rt.host_fn_at) break;   // an override by address covers every class whose slot holds it
        want++;
        ok += guesthook_vtable(a->re_vtables[v], a->re_slot, kHook[v], &g_orig[v]);
    }
    if (!ok || (g_rt.host_fn_at && ok != want)) {
        // with a table of host functions a class left out would end its races by the game's rule alone: say so
        mkwmp_log("race end: %d of %d race rule classes hooked%s", ok, want, ok ? "" : ": the fallback is off");
        if (!ok) { g_a = NULL; return 0; }
    }
    mkwmp_log("race end: on: once the server's result is final, the racers this device did not see finish take the "
              "server's ranks (never the local player); the race-never-ended timer gets %u s (%d of %d hooks)",
              a->re_timer_new / 60, ok, want);
    return 1;
}
