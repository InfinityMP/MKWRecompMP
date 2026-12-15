#include "raceend.h"

#include "guesthook.h"
#include "log.h"
#include "plat.h"

#include <string.h>

static const struct game_addrs *g_a;
static uint64_t g_orig[2];

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static void wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static uint8_t *at(uint64_t addr) { return (uint8_t *)(uintptr_t)addr; }

// ---- what the game's thread did, for the logging thread: a ring of slots, each taken by an atomic ticket and handed
// over by its `ready` flag (no lock, no wait; a full ring drops the event and counts it)
enum { EV_SEEN = 1, EV_TIMER, EV_GONE, EV_FINAL, RING = 16 };
typedef struct {
    volatile int32_t ready;
    int32_t seq, kind, eligible, final_after;
    uint32_t race, before, after, gone, a, b;
} Event;
static Event g_ring[RING];
static volatile int32_t g_ticket, g_lost;

static void record(int kind, uint32_t race, uint32_t before, uint32_t after, uint32_t gone, int eligible,
                   int final_after, uint32_t a, uint32_t b) {
    int32_t seq = plat_inc(&g_ticket);
    Event *e = &g_ring[(uint32_t)seq % RING];
    if (plat_load(&e->ready)) { plat_inc(&g_lost); return; }   // the logger is behind: dropped, counted
    e->seq = seq, e->kind = kind, e->eligible = eligible, e->final_after = final_after;
    e->race = race, e->before = before, e->after = after, e->gone = gone, e->a = a, e->b = b;
    plat_store(&e->ready, 1);
}

static int popcount(uint32_t v) { int n = 0; for (; v; v &= v - 1) n++; return n; }

static void log_event(const Event *e) {
    switch (e->kind) {
    case EV_SEEN:
        mkwmp_log("race end: watching an online race (race players %#x, out %#x, disconnected %#x)", e->race, e->before,
                  e->gone);
        break;
    case EV_TIMER:
        mkwmp_log("race end: the race-never-ended timer (%#x) was armed: its limit raised from %u to %u frames", e->a,
                  e->b >> 16, e->b & 0xffff);
        break;
    case EV_GONE:
        mkwmp_log("race end: %d disconnected racer(s) now count as out (race players %#x, out %#x -> %#x, "
                  "disconnected %#x)", popcount(e->after & ~e->before), e->race, e->before, e->after, e->gone);
        break;
    case EV_FINAL:
        mkwmp_log("race end: the referee's result is final, the game had not taken it: %d racer(s) marked out (race "
                  "players %#x, out %#x -> %#x, disconnected %#x), %d made eligible for a rank; the game took it as "
                  "final now: %s", popcount(e->after & ~e->before), e->race, e->before, e->after, e->gone, e->eligible,
                  e->final_after > 0 ? "yes" : e->final_after == 0 ? "no" : "not asked");
        break;
    }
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
uint32_t raceend_apply(const struct raceend_layout *L, uint8_t *rule, uint8_t *ri, int final_in, int *eligible) {
    uint32_t race = rd32(ri + L->ri_race), out = rd32(ri + L->ri_out), gone = rd32(ri + L->ri_gone);
    uint32_t mark = raceend_to_mark(race, out, gone, final_in);
    if (mark) wr32(ri + L->ri_out, out | mark);   // as the game's RetireRace does (0x2431160)
    int n = 0;
    if (final_in) {
        if (mark) wr32(rule + L->retired, rd32(rule + L->retired) | mark);   // ... and its rule (0x243cd80)
        // every race player still without a rank may take the one the server gave (the consumer ranks only eligible
        // players; the game makes a racer eligible only when it saw it finish, 0xc40024)
        uint32_t count = rd32(rule + L->count);
        uint8_t *players = at(rd64(rule + L->players));
        for (uint32_t i = 0; players && i < 32 && i < count; i++) {
            if (!(race >> i & 1)) continue;
            uint8_t *p = players + (size_t)L->p_size * i;
            if ((p[L->p_done] & 1) || p[L->p_eligible] == 1) continue;
            p[L->p_eligible] = 1;
            n++;
        }
    }
    if (eligible) *eligible = n;
    return mark;
}

// RI = [[g + ri_a] + ri_b] + ri_c (0xcd48d0); NULL while there is none
static uint8_t *race_info(const struct game_addrs *a) {
    const struct raceend_layout *L = &a->rel;
    uint64_t g = rd64(at(a->re_global));
    uint64_t p = g ? rd64(at(g + L->ri_a)) : 0;
    uint64_t q = p ? rd64(at(p + L->ri_b)) : 0;
    return q ? at(q + L->ri_c) : NULL;
}

void raceend_after_update(Cpu *c, uint64_t rule) {
    const struct game_addrs *a = g_a;
    if (!a || !rule || !probe_online()) return;   // offline: the game's update alone
    const struct raceend_layout *L = &a->rel;
    uint8_t *r = at(rule);
    uint64_t vt = rd64(r);
    if (!vt || (vt != a->re_vtables[0] && vt != a->re_vtables[1])) return;   // not a race's rule (plugin API: the
                                                                             // override sees every indirect caller)
    if (r[L->online] != 1) return;   // the server's referee does not decide this one (a local race)
    uint8_t *ri = race_info(a);
    if (!ri) return;
    uint32_t race = rd32(ri + L->ri_race), out = rd32(ri + L->ri_out), gone = rd32(ri + L->ri_gone);
    static uint64_t seen;   // only this thread runs the races' updates
    if (seen != rule) seen = rule, record(EV_SEEN, race, out, out, gone, 0, -1, 0, 0);
    // the error timer, once armed by the first finish: a final that comes late still ends the race before it fires
    uint32_t limit = rd32(r + L->t_limit);
    if (rd32(r + L->t_id) == a->re_timer_id && limit == a->re_timer_limit && a->re_timer_new > limit) {
        wr32(r + L->t_limit, a->re_timer_new);
        record(EV_TIMER, race, out, out, gone, 0, -1, a->re_timer_id, limit << 16 | (a->re_timer_new & 0xffff));
    }
    // the server's result final, and not taken as final by the game: the consumer's own lookup (0x243df84)
    uint8_t *res = r + L->result;
    int final_in = 0;
    if (!(r[L->gave_up] & 1) && res[L->has_id] == 1 && !(res[L->final_] & 1)) {
        uint64_t sess = guest_call(c, a->re_sess, 1, 0xffffffffull, 0, 0, 0);
        uint64_t doc = sess ? guest_call(c, a->re_lookup, 2, sess, rule + L->result + L->id, 0, 0) : 0;
        final_in = doc && rd32(at(doc + L->status)) == 1;
    }
    if (!final_in && !raceend_to_mark(race, out, gone, 0)) return;
    int eligible = 0;
    uint32_t marked = raceend_apply(L, r, ri, final_in, &eligible);
    if (!marked && !eligible) return;
    int final_after = -1;
    if (final_in) {   // the game's consumer once more: it ranks the eligible and, all ranked, takes the result as final
        guest_call(c, a->re_consumer, 2, rule, rule + L->result, 0, 0);
        final_after = res[L->final_] & 1;
    }
    record(final_in ? EV_FINAL : EV_GONE, race, out, out | marked, gone, eligible, final_after, 0, 0);
}

static void hook(Cpu *c, int which) {
    uint64_t rule = c->x[0];
    guesthook_original(c, g_orig[which]);   // first: the plugin API's call_original needs c->pc as it came
    raceend_after_update(c, rule);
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
    mkwmp_log("race end: on: an online race ends once the referee's result is final (racers marked out, ranks taken), "
              "disconnected racers count as out, and the race-never-ended timer gets %u s (%d of %d hooks)",
              a->re_timer_new / 60, ok, want);
    return 1;
}
