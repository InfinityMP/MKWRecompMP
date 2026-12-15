#include "coursevote.h"

#include "guesthook.h"
#include "log.h"
#include "plat.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { L_ITEMS = 0, L_CAP = 8, L_HEAD = 0xc, L_COUNT = 0x10, MAX_CAP = 64, OPTIONS = 4 };

static const struct game_addrs *g_a;
static uint64_t g_orig_draw;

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

// The courses of the four options (0: none)
static void options(const struct game_addrs *a, uint64_t node, uint32_t out[OPTIONS]) {
    uint64_t gen = rd64(at(node + a->cv_gen));
    for (int i = 0; i < OPTIONS; i++) {
        uint64_t o = gen ? rd64(at(gen + a->cv_options + 8 * (unsigned)i)) : 0;
        out[i] = o ? rd32(at(o + 4)) : 0;
    }
}

// ---- the options: the host draws them in this one call; on everyone else it does nothing
static void hook_draw(Cpu *c) {
    const struct game_addrs *a = g_a;
    uint64_t node = c->x[0], g = a && ours(node, a->cv_vtable) ? rd64(at(a->re_global)) : 0;
    if (!g) { guesthook_original(c, g_orig_draw); return; }
    uint8_t *raced = at(rd64(at(g + a->cv_raced))), *dests = at(rd64(at(g + a->cv_dests)));
    uint32_t last = coursevote_newest(raced);
    int32_t n_raced = last ? rds32(raced + L_COUNT) : 0;
    // a race on a course itself is the same id in both lists, a race on a road to it is not
    int cut = last && last == coursevote_newest(dests);
    struct coursevote_cut r = {0}, d = {0};
    uint32_t was[OPTIONS], opt[OPTIONS];
    options(a, node, was);
    if (cut) coursevote_cut(raced, COURSEVOTE_KEEP, &r), coursevote_cut(dests, 1, &d);
    guesthook_original(c, g_orig_draw);
    if (cut) coursevote_uncut(raced, &r), coursevote_uncut(dests, &d);
    options(a, node, opt);
    if (memcmp(was, opt, sizeof was))   // drawn here: this game is the host
        say("this game is the host: options %08x %08x %08x %08x after %08x (%s, %d races listed)", opt[0], opt[1],
            opt[2], opt[3], last, r.on ? "the last 16 left out" : cut ? "every race left out" : "the game's own rule",
            n_raced);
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
    g_a = a;   // before the hook goes in: it may run at once
    if (!guesthook_vtable(a->cv_vtable, a->cv_slot, hook_draw, &g_orig_draw)) {
        g_a = NULL;
        mkwmp_log("course vote: the hook did not go in: off");
        return 0;
    }
    mkwmp_log("course vote: on: online, as the host, the options leave out the last %d raced courses", COURSEVOTE_KEEP);
    return 1;
}
