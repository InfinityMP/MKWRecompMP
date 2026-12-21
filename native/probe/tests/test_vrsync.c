// The saved VR coefficients (vrsync.h): when a mode's pair is due, the guards, then the hook against a fake game (a
// fake runtime: g_rt.call runs a C stand-in of the scene update and records the save writer's calls with the pair it
// read) and the deferred log lines. Run twice: once with the runtime's table of host functions (host_fn_at, the slot
// points at the hook), once with the plugin API (override_address + call_original, what the released mod uses).
//
//   $zig = "C:\Users\alcmo\tools\zig-x86_64-windows-0.15.2\zig.exe"; $s = "native\probe\src"; $n = "npln\mod-core\src"
//   & $zig cc -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror -I$n -I$n\online -o scratch\test_vrsync.exe `
//       native\probe\tests\test_vrsync.c native\probe\tests\stub_coff.c $s\vrsync.c $s\guesthook.c $s\gameaddrs.c `
//       $s\log.c $n\plat_win.c
//   scratch\test_vrsync.exe host <folder for its mkwmp.log>
//   scratch\test_vrsync.exe plugin <another folder>
#undef NDEBUG
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../src/gameaddrs.h"
#include "../src/guesthook.h"
#include "../src/log.h"
#include "../src/plat.h"
#include "../src/vrsync.h"

RtApi g_rt;

static uint64_t host(const void *p) { return (uint64_t)(uintptr_t)p; }
static void w64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

// ---- pure logic ----------------------------------------------------------------------------------------------------
static void test_due(void) {
    struct vrsync_mode m = {.rating = 1471.5f, .time = 7, .valid = 1};
    assert(vrsync_due(&m));                       // an answer, never written
    m.written = 1, m.written_at = 7;
    assert(!vrsync_due(&m));                      // that one is written
    m.time = 8;
    assert(vrsync_due(&m));                       // a new answer (the next visit of the online menu)
    m.valid = 0;
    assert(!vrsync_due(&m));                      // no answer
    m.valid = 1, m.rating = 0.0f;
    assert(!vrsync_due(&m));                      // a misread answer: the game's own copy stands
    m.rating = 1500.0f, m.written = 0, m.time = 0;
    assert(vrsync_due(&m));                       // time 0 is a time too
}

// ---- a fake game ---------------------------------------------------------------------------------------------------
enum { FN_UPDATE = 0x7100001000ull, FN_WRITE = 0x7100002000ull };
static struct game_addrs A;
static uint64_t g_slot[1];                 // the vtable slot (vs_slot is its address)
static uint64_t g_net_ptr;                 // [vs_net]: the online manager
static uint8_t g_net[0x100];
static uint8_t g_reader[0x6800];
static int g_updates, g_writes, g_originals;
static struct { int mode; float rating, coef; } g_written[16];

static uint8_t *entry(int i) { return g_reader + A.vs_entries + (size_t)i * A.vs_entry_size; }
static void answer(int i, float rating, uint64_t time) {
    memcpy(entry(i), &rating, 4);
    w64(entry(i) + 8, time);
    entry(i)[0x10] = 1;
}

static void game_update(Cpu *c) { g_updates++; c->x[0] = 0x7777; }

static uint64_t fake_call(Cpu *c, uint64_t fn, int n, ...) {
    va_list ap;
    va_start(ap, n);
    uint64_t a0 = n > 0 ? va_arg(ap, uint64_t) : 0, a1 = n > 1 ? va_arg(ap, uint64_t) : 0;
    va_end(ap);
    if (fn == FN_UPDATE) {
        assert(n == 0);
        game_update(c);
        return c->x[0];
    }
    assert(fn == FN_WRITE && n == 2 && a0 < 3 && g_writes < 16);
    const float *pair = (const float *)(uintptr_t)a1;   // what the game's writer reads: [x1], [x1 + 4]
    g_written[g_writes].mode = (int)a0, g_written[g_writes].rating = pair[0], g_written[g_writes].coef = pair[1];
    g_writes++;
    c->x[0] = 0;
    return 0;
}

static GuestFn g_hook;
static int g_hook_count, g_plugin;
static int fake_host_fn_at(uint64_t addr, GuestFn fn) {
    assert(!g_plugin && g_hook_count == 0);
    g_hook = fn, g_hook_count++;
    (void)addr;
    return 1;
}
static int fake_override(uint64_t addr, GuestFn fn) {
    assert(g_plugin && g_hook_count == 0 && addr == FN_UPDATE);
    g_hook = fn, g_hook_count++;
    return 1;
}
static uint64_t fake_call_original(Cpu *c) {
    assert(g_plugin && c->pc == FN_UPDATE);   // as it came: the hook calls the original before anything else
    g_originals++;
    game_update(c);
    return c->x[0];
}

// One frame of the scene's update, reached as the game would: an indirect call through the slot
static void update(void) {
    Cpu c;
    memset(&c, 0, sizeof c);
    c.x[0] = 0x1234, c.pc = FN_UPDATE;
    if (g_hook) {
        g_hook(&c);
        assert(c.x[0] == 0x7777);   // the update's return, whatever the hook called after it
    } else {
        fake_call(&c, FN_UPDATE, 0);
    }
}

static char g_log[65536];
static int logged(const char *text) {
    char path[512];
    for (int i = 0; i < 60; i++) {   // the logging thread looks every second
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
    const struct game_addrs *row = game_addrs_for(GAME_190);
    assert(row && row->vs_update && row->vs_slot && row->vs_net && row->vs_write && row->vs_guard[0].at);
    assert(row->vs_profiles == 0xb0 && row->vs_entries == 0x67a0 && row->vs_entry_size == 0x18);
    assert(!game_addrs_for(GAME_180)->vs_update && !game_addrs_for(GAME_100)->vs_update);   // 1.9.0 only
    A.vs_profiles = row->vs_profiles, A.vs_entries = row->vs_entries, A.vs_entry_size = row->vs_entry_size;
    assert(sizeof g_reader >= (size_t)A.vs_entries + 3u * A.vs_entry_size);
    A.vs_update = FN_UPDATE, A.vs_slot = host(g_slot), A.vs_net = host(&g_net_ptr), A.vs_write = FN_WRITE;
    static uint32_t words[2] = {0x11111111, 0x22222222};
    A.vs_guard[0].at = host(&words[0]), A.vs_guard[0].word = 0x11111111;
    A.vs_guard[1].at = host(&words[1]), A.vs_guard[1].word = 0x22222222;
    g_slot[0] = FN_UPDATE;
    g_rt.call = fake_call;
    if (g_plugin) g_rt.override_address = fake_override, g_rt.call_original = fake_call_original;
    else g_rt.host_fn_at = fake_host_fn_at;

    // guards: each kind that does not hold keeps the hook out
    static struct game_addrs bad;
    assert(game_guard_vrsync(&A));
    bad = A, bad.vs_guard[1].word = 0x22222223;
    assert(!game_guard_vrsync(&bad));
    bad = A, bad.vs_update = FN_UPDATE + 4;   // the slot holds another function
    assert(!game_guard_vrsync(&bad));
    bad = A, bad.vs_write = 0;
    assert(!game_guard_vrsync(&bad) && !game_guard_vrsync(NULL));
    bad = A, memset(bad.vs_guard, 0, sizeof bad.vs_guard);
    assert(!game_guard_vrsync(&bad));
    assert(g_hook_count == 0);

    assert(vrsync_install(&A) == 1);
    assert(g_hook_count == 1 && logged("saved VR: on:"));
    if (!g_plugin) assert(g_slot[0] != FN_UPDATE);   // host functions: the slot points at the hook
    assert(vrsync_install(&A) == 1 && g_hook_count == 1);   // once
}

static void test_hook(void) {
    // offline: the game's update alone, even with an answer there
    w64((uint8_t *)&g_net_ptr, host(g_net));
    w64(g_net + A.vs_profiles, host(g_reader));
    answer(0, 1471.508f, 100);
    update();
    assert(g_updates == 1 && g_writes == 0);
    probe_set_online();

    // no online manager, no reader yet: nothing
    g_net_ptr = 0;
    update();
    w64((uint8_t *)&g_net_ptr, host(g_net));
    w64(g_net + A.vs_profiles, 0);
    update();
    assert(g_updates == 3 && g_writes == 0);
    w64(g_net + A.vs_profiles, host(g_reader));

    // the races' answer: its pair, once (the scene updates every frame)
    update();
    assert(g_writes == 1 && g_written[0].mode == 0 && g_written[0].rating == 1471.508f && g_written[0].coef == 1.0f);
    for (int i = 0; i < 10; i++) update();
    assert(g_writes == 1);
    assert(logged("saved VR: races: the server's rating 1471.508 saved with coefficient 1.0 (VR 7414 in the menu; 1 time(s))"));

    // battle and knockout answer too (1500: no rating of theirs on the server): one each, in mode order
    answer(1, 1500.0f, 101);
    answer(2, 1500.0f, 101);
    update();
    assert(g_writes == 3 && g_written[1].mode == 1 && g_written[2].mode == 2);
    assert(g_written[1].rating == 1500.0f && g_written[1].coef == 1.0f && g_written[2].coef == 1.0f);
    assert(logged("saved VR: knockout: the server's rating 1500.000 saved with coefficient 1.0 (VR 7500 in the menu"));

    // the next visit of the online menu: new answers, written again
    answer(0, 1480.0f, 200);
    update();
    assert(g_writes == 4 && g_written[3].mode == 0 && g_written[3].rating == 1480.0f);
    assert(logged("saved VR: races: the server's rating 1480.000 saved with coefficient 1.0 (VR 7440 in the menu; 2 time(s))"));

    // a misread answer (0, as kind-4 floats read on 2026-12-21): left alone
    answer(1, 0.0f, 300);
    update();
    assert(g_writes == 4);
    if (g_plugin) assert(g_originals == g_updates);
}

int main(int argc, char **argv) {
    assert(argc > 2 && (!strcmp(argv[1], "host") || !strcmp(argv[1], "plugin")));
    g_plugin = !strcmp(argv[1], "plugin");
    test_due();
    plat_set_home(argv[2]);   // where this run's mkwmp.log goes
    log_init();
    install();
    test_hook();
    printf("saved VR (%s): when a pair is due, the guards, the hook and its log passed\n", argv[1]);
    return 0;
}
