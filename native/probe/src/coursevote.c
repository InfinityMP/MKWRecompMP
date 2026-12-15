#include "coursevote.h"

#include "guesthook.h"
#include "log.h"
#include "plat.h"

#include <stdio.h>
#include <string.h>

enum { L_ITEMS = 0, L_CAP = 8, L_HEAD = 0xc, L_COUNT = 0x10, MAX_CAP = 64, OPTIONS = 4 };

static const struct game_addrs *g_a;
static uint64_t g_orig;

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

// ---- what the game's thread saw, for the logging thread (as raceend.c: no file, no log on the game's thread)
enum { RING = 8 };
typedef struct {
    volatile int32_t ready;
    int32_t raced, kept, dests;
    uint32_t last, opt[OPTIONS];
} Event;
static Event g_ring[RING];
static volatile int32_t g_ticket, g_lost;

static void logger(void *arg) {
    (void)arg;
    int32_t next = 0, lost_said = 0;
    for (;;) {
        plat_sleep_ms(500);
        for (int i = 0; i < RING; i++, next++) {
            Event *e = &g_ring[(uint32_t)next % RING];
            if (!plat_load(&e->ready)) continue;
            mkwmp_log("course vote: options %08x %08x %08x %08x after %08x (last %d of %d races left out, %d of %d "
                      "places)", e->opt[0], e->opt[1], e->opt[2], e->opt[3], e->last, e->kept, e->raced,
                      e->dests ? 1 : 0, e->dests);
            plat_store(&e->ready, 0);
        }
        int32_t lost = plat_load(&g_lost);
        if (lost != lost_said) mkwmp_log("course vote: %d vote(s) not logged", lost - lost_said), lost_said = lost;
    }
}

static void hook(Cpu *c) {
    const struct game_addrs *a = g_a;
    uint64_t node = c->x[0];
    uint64_t g = 0;
    // the frames in which the options are not made yet, of the vote's own node (plugin API: the override sees every
    // indirect caller of the function)
    if (a && node && probe_online() && rd64(at(node)) == a->cv_vtable && !at(node)[a->cv_made]) g = rd64(at(a->re_global));
    if (!g) { guesthook_original(c, g_orig); return; }
    uint8_t *raced = at(rd64(at(g + a->cv_raced))), *dests = at(rd64(at(g + a->cv_dests)));
    uint32_t last = coursevote_newest(raced);
    // a race on a course itself is the same id in both lists, a race on a road to it is not
    if (!last || last != coursevote_newest(dests)) { guesthook_original(c, g_orig); return; }
    int32_t n_raced = rds32(raced + L_COUNT), n_dests = rds32(dests + L_COUNT);
    struct coursevote_cut r, d;
    coursevote_cut(raced, COURSEVOTE_KEEP, &r);
    coursevote_cut(dests, 1, &d);
    guesthook_original(c, g_orig);
    coursevote_uncut(raced, &r);
    coursevote_uncut(dests, &d);
    if (!at(node)[a->cv_made]) return;
    uint32_t opt[OPTIONS], any = 0;
    for (int i = 0; i < OPTIONS; i++) {
        uint64_t o = rd64(at(node + a->cv_options + 8 * (unsigned)i));
        any |= opt[i] = o ? rd32(at(o + 4)) : 0;
    }
    if (!any) return;   // not the host: its options come from the host later
    Event *e = &g_ring[(uint32_t)plat_inc(&g_ticket) % RING];
    if (plat_load(&e->ready)) { plat_inc(&g_lost); return; }
    e->raced = n_raced, e->kept = n_raced < COURSEVOTE_KEEP ? n_raced : COURSEVOTE_KEEP, e->dests = n_dests;
    e->last = last;
    memcpy(e->opt, opt, sizeof opt);
    plat_store(&e->ready, 1);
}

int coursevote_install(const struct game_addrs *a) {
    static int tried;
    if (tried) return g_a != NULL;
    tried = 1;
    char v[8] = "";
    if (plat_getenv("MKWMP_NO_COURSE_VOTE", v, sizeof v) && !strcmp(v, "1")) {
        mkwmp_log("course vote: off (MKWMP_NO_COURSE_VOTE=1): the game's own lists of recent races");
        return 0;
    }
    if (!a || !a->cv_update) {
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
    g_a = a;   // before the hook goes in: it may run at once
    if (!guesthook_vtable(a->cv_vtable, a->cv_slot, hook, &g_orig)) {
        g_a = NULL;
        return 0;
    }
    mkwmp_log("course vote: on: as the host, the options leave out the last %d raced courses and no neighbours",
              COURSEVOTE_KEEP);
    return 1;
}
