// The course vote (coursevote.h): the cut of the game's lists and its undoing against a plain model, at every capacity,
// head and count and with entries the game adds meanwhile; the guards; then the hook against a fake vote node whose
// update leaves out what the lists name, as the game's does. Run twice: "host" (the runtime's table of host functions)
// and "plugin" (override_address + call_original, what the released mod uses).
//
//   $zig = "C:\Users\alcmo\tools\zig-x86_64-windows-0.15.2\zig.exe"; $s = "native\probe\src"; $n = "npln\mod-core\src"
//   & $zig cc -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror -I$n -I$n\online -o scratch\test_coursevote.exe `
//       native\probe\tests\test_coursevote.c native\probe\tests\stub_coff.c $s\coursevote.c $s\guesthook.c `
//       $s\gameaddrs.c $s\log.c $n\plat_win.c
//   scratch\test_coursevote.exe host <folder for its mkwmp.log>
//   scratch\test_coursevote.exe plugin <another folder>
#undef NDEBUG
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../src/coursevote.h"
#include "../src/gameaddrs.h"
#include "../src/guesthook.h"
#include "../src/log.h"
#include "../src/plat.h"

RtApi g_rt;

static uint64_t host(const void *p) { return (uint64_t)(uintptr_t)p; }
static void w64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static void w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static int32_t r32(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }

// ---- a list of the game's
typedef struct { _Alignas(8) uint8_t h[0x18]; uint32_t items[64]; } List;
static void list_set(List *l, int cap, int head, const uint32_t *v, int n) {
    memset(l, 0, sizeof *l);
    w64(l->h, host(l->items)), w32(l->h + 8, (uint32_t)cap), w32(l->h + 0xc, (uint32_t)head), w32(l->h + 0x10, (uint32_t)n);
    for (int i = 0; i < n; i++) l->items[(head + i) % cap] = v[i];
}
static int list_get(const List *l, uint32_t *v) {
    int cap = r32(l->h + 8), head = r32(l->h + 0xc), n = r32(l->h + 0x10);
    assert(head >= 0 && head < cap && n >= 0 && n <= cap);
    for (int i = 0; i < n; i++) v[i] = l->items[(head + i) % cap];
    return n;
}
// 0xca4f10
static void game_push(List *l, uint32_t id) {
    int cap = r32(l->h + 8), head = r32(l->h + 0xc), n = r32(l->h + 0x10);
    if (!id || (n && l->items[(head + n - 1) % cap] == id)) return;
    if (n >= cap) head = head + 1 >= cap ? 0 : head + 1, n--;
    l->items[(head + n) % cap] = id;
    w32(l->h + 0xc, (uint32_t)head), w32(l->h + 0x10, (uint32_t)(n + 1));
}

static void test_lists(void) {
    uint32_t v[64], got[64];
    for (int i = 0; i < 64; i++) v[i] = 100u + (uint32_t)i;
    for (int cap = 1; cap <= 32; cap++)
        for (int head = 0; head < cap; head++)
            for (int n = 0; n <= cap; n++)
                for (int keep = 1; keep <= 17; keep += keep == 1 ? 1 : 5)
                    for (int added = 0; added <= 2; added++) {
                        List l, ref;
                        struct coursevote_cut u;
                        list_set(&l, cap, head, v, n), ref = l;
                        w64(ref.h, host(ref.items));
                        assert(coursevote_newest(l.h) == (n ? v[n - 1] : 0));
                        coursevote_cut(l.h, keep, &u);
                        int k = n < keep ? n : keep;
                        assert(list_get(&l, got) == k && !memcmp(got, v + n - k, 4u * (size_t)k));
                        assert(u.on == (n > keep) && !memcmp(l.items, ref.items, sizeof l.items));   // no course moved
                        // what the game adds during the cut: the undone list is the one it would have had
                        if (k + added <= cap)
                            for (int i = 0; i < added; i++) game_push(&l, 900u + (uint32_t)i), game_push(&ref, 900u + (uint32_t)i);
                        coursevote_uncut(l.h, &u);
                        uint32_t want[64];
                        int m = list_get(&ref, want);
                        assert(list_get(&l, got) == m && !memcmp(got, want, 4u * (size_t)m));
                    }
    // cleared while cut: stays cleared
    List l;
    struct coursevote_cut u;
    list_set(&l, 24, 5, v, 24);
    coursevote_cut(l.h, 16, &u);
    w32(l.h + 0xc, 0), w32(l.h + 0x10, 0);
    coursevote_uncut(l.h, &u);
    assert(r32(l.h + 0x10) == 0 && r32(l.h + 0xc) == 0);
    // not lists: left alone
    static const int bad[][3] = {{0, 0, 0}, {65, 0, 20}, {24, 24, 20}, {24, -1, 20}, {24, 0, 25}, {24, 0, -1}};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        list_set(&l, 24, 0, v, 24);
        w32(l.h + 8, (uint32_t)bad[i][0]), w32(l.h + 0xc, (uint32_t)bad[i][1]), w32(l.h + 0x10, (uint32_t)bad[i][2]);
        List before = l;
        coursevote_cut(l.h, 1, &u);
        assert(!u.on && !memcmp(&l, &before, sizeof l) && coursevote_newest(l.h) == 0);
    }
    list_set(&l, 24, 0, v, 24), w64(l.h, 0);
    coursevote_cut(l.h, 1, &u);
    assert(!u.on && !coursevote_newest(l.h) && !coursevote_newest(NULL));
}

// ---- a fake vote
enum { FN_UPDATE = 0x1000, FN_OTHER = 0x2000, COURSES = 30 };
static struct game_addrs A;
static uint64_t g_vt[32], g_vt2[32], g_global;
static _Alignas(16) uint8_t g_node[0x100], g_g[0x300], g_opt[4][12];
static List g_raced, g_dests;
static int g_updates, g_draws, g_is_host = 1, g_wait, g_saw_raced, g_saw_dests;

// The vote's update: while there are no options the host draws them (here: the first four courses not left out: the
// raced list, and the two neighbours, id +- 1, of every destination but the newest)
static void game_update(Cpu *c) {
    g_updates++;
    if (!g_node[0x29] && g_wait) g_wait--;
    else if (!g_node[0x29]) {
        uint32_t v[64], out[128];
        int n = g_saw_raced = list_get(&g_raced, v), m = 0;
        for (int i = 0; i < n; i++) out[m++] = v[i];
        n = g_saw_dests = list_get(&g_dests, v);
        for (int i = 0; i < n - 1; i++) out[m++] = v[i] - 1, out[m++] = v[i] + 1;
        for (uint32_t id = 1, k = 0; g_is_host && id <= COURSES && k < 4; id++) {
            int left_out = 0;
            for (int i = 0; i < m; i++) left_out |= out[i] == id;
            if (!left_out) w32(g_opt[k++] + 4, id);
        }
        g_draws += g_is_host;
        g_node[0x29] = 1;
    }
    c->x[0] = 0x7777;
}
static uint64_t fake_call(Cpu *c, uint64_t fn, int n, ...) {
    assert(fn == FN_UPDATE && n == 0);
    game_update(c);
    return c->x[0];
}
static uint64_t g_addr;
static GuestFn g_fn;
static int g_hooks, g_plugin;
static int fake_host_fn_at(uint64_t addr, GuestFn fn) { g_addr = addr, g_fn = fn, g_hooks++; return 1; }
static int fake_override(uint64_t addr, GuestFn fn) { assert(addr == FN_UPDATE); return fake_host_fn_at(addr, fn); }
static uint64_t fake_call_original(Cpu *c) { assert(c->pc == FN_UPDATE); game_update(c); return c->x[0]; }

static void frame(const uint64_t *vt) {
    Cpu c;
    memset(&c, 0, sizeof c);
    w64(g_node, host(vt));
    c.x[0] = host(g_node), c.pc = vt[A.cv_slot];
    int before = g_updates;
    if (vt[A.cv_slot] == g_addr) g_fn(&c);
    else game_update(&c);
    assert(c.x[0] == 0x7777 && g_updates == before + 1);   // once, its return as it came
}
static void new_vote(void) { g_node[0x29] = 0, memset(g_opt, 0, sizeof g_opt); }
static int32_t option(int i) { return r32(g_opt[i] + 4); }

static char g_log[65536];
static int logged(const char *text) {
    char path[512];
    for (int i = 0; i < 40; i++) {
        log_flush();
        assert(plat_home_path(path, sizeof path, "mkwmp.log"));
        FILE *f = fopen(path, "rb");
        if (f) {
            size_t n = fread(g_log, 1, sizeof g_log - 1, f);
            fclose(f);
            g_log[n] = 0;
            if (strstr(g_log, text)) return 1;
        }
        plat_sleep_ms(50);
    }
    return 0;
}

static void install(void) {
    const struct game_addrs *r190 = game_addrs_for(GAME_190), *r180 = game_addrs_for(GAME_180);
    assert(r190->cv_update && r180->cv_update && !game_addrs_for(GAME_100)->cv_update);
    assert(r190->cv_slot == r180->cv_slot && r190->cv_made == r180->cv_made && r190->cv_options == r180->cv_options);
    A = *r190;
    A.cv_vtable = host(g_vt), A.cv_update = FN_UPDATE, A.re_global = host(&g_global);
    static uint32_t word = 0x11111111;
    memset(A.cv_guard, 0, sizeof A.cv_guard);
    A.cv_guard[0].at = host(&word), A.cv_guard[0].word = word;
    g_vt[A.cv_slot] = g_vt2[A.cv_slot] = FN_UPDATE;
    g_global = host(g_g);
    w64(g_g + A.cv_raced, host(g_raced.h)), w64(g_g + A.cv_dests, host(g_dests.h));
    for (int i = 0; i < 4; i++) w64(g_node + A.cv_options + 8 * i, host(g_opt[i]));
    g_rt.call = fake_call;
    if (g_plugin) g_rt.override_address = fake_override, g_rt.call_original = fake_call_original;
    else g_rt.host_fn_at = fake_host_fn_at;
    struct game_addrs bad = A;
    assert(game_guard_coursevote(&A));
    bad.cv_guard[0].word++;
    assert(!game_guard_coursevote(&bad));
    bad = A, bad.cv_update = FN_OTHER;
    assert(!game_guard_coursevote(&bad) && !game_guard_coursevote(NULL) && !g_hooks);
    assert(coursevote_install(&A) == 1 && coursevote_install(&A) == 1 && g_hooks == 1);
    assert(logged("course vote: on:"));
}

// 24 races on courses 1..24 (the newest 24), the last 7 destinations among them
static void lay_out(void) {
    uint32_t v[24];
    for (int i = 0; i < 24; i++) v[i] = 1u + (uint32_t)i;
    list_set(&g_raced, 24, 9, v, 24);
    list_set(&g_dests, 7, 3, v + 17, 7);
}

static void test_hook(void) {
    List r, d;
    lay_out(), r = g_raced, d = g_dests;
    // offline: the game's own lists
    new_vote(), frame(g_vt);
    assert(g_saw_raced == 24 && g_saw_dests == 7 && !memcmp(&r, &g_raced, sizeof r));
    probe_set_online();
    // online, as the host: the last 16 left out and one place; the lists are back after the frame. A frame that only
    // waits changes nothing either.
    new_vote(), g_wait = 1, frame(g_vt);
    assert(!g_node[0x29] && !memcmp(&r, &g_raced, sizeof r) && !memcmp(&d, &g_dests, sizeof d));
    frame(g_vt);
    assert(g_saw_raced == 16 && g_saw_dests == 1);
    for (int i = 0; i < 4; i++) assert(option(i) == i + 1);   // the oldest ones are back in the draw
    assert(!memcmp(&r, &g_raced, sizeof r) && !memcmp(&d, &g_dests, sizeof d));
    assert(logged("course vote: options 00000001 00000002 00000003 00000004 after 00000018 (last 16 of 24 races left "
                  "out, 1 of 7 places)"));
    // the options are there: the update runs as it is
    frame(g_vt);
    assert(g_draws == 2);
    // another node class with the same update: nothing is cut
    new_vote(), frame(g_vt2);
    assert(g_saw_raced == 24 && g_saw_dests == 7);
    // the last race was on a road (its id is not its destination's): the game's own rule
    g_raced.items[(9 + 23) % 24] = 777;
    new_vote(), frame(g_vt);
    assert(g_saw_raced == 24 && g_saw_dests == 7);
    // no races yet
    list_set(&g_raced, 24, 0, NULL, 0), list_set(&g_dests, 7, 0, NULL, 0);
    new_vote(), frame(g_vt);
    assert(g_saw_raced == 0 && g_saw_dests == 0);
    // a guest (no options drawn here): no line
    lay_out(), g_is_host = 0;
    new_vote(), frame(g_vt);
    g_is_host = 1;
    // 200 races: the game's push, then a vote won by any option; no course comes back within 16 races, four options always
    uint32_t hist[400];
    int n = 0;
    list_set(&g_raced, 24, 0, NULL, 0), list_set(&g_dests, 7, 0, NULL, 0);
    for (int race = 0; race < 200; race++) {
        uint32_t id = race ? (uint32_t)option((race * 7) % 4) : 12;
        for (int k = 1; k <= 16 && k <= n; k++) assert(hist[n - k] != id);
        hist[n++] = id;
        game_push(&g_raced, id), game_push(&g_dests, id);
        new_vote(), frame(g_vt);
        for (int i = 0; i < 4; i++) assert(option(i));
    }
}

int main(int argc, char **argv) {
    assert(argc > 2 && (!strcmp(argv[1], "host") || !strcmp(argv[1], "plugin")));
    g_plugin = !strcmp(argv[1], "plugin");
    char set[600];
    (void)set;
    test_lists();
    plat_set_home(argv[2]);   // where this run's mkwmp.log goes
    log_init();
    install();
    test_hook();
    printf("course vote (%s): the lists, the guards, the hook and its log passed\n", argv[1]);
    return 0;
}
