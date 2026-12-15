// The race-end fallback (raceend.h): the mask logic, the work on a rule and its race info laid out with the 1.9.0 row's
// offsets, the guards, then the hook against a fake game (a fake runtime: g_rt.call runs C stand-ins of the rule
// update, the result lookup and the result consumer; g_rt.host_fn_at takes the hooks) and the deferred log lines.
//
//   $zig = "C:\Users\alcmo\tools\zig-x86_64-windows-0.15.2\zig.exe"; $s = "native\probe\src"; $n = "npln\mod-core\src"
//   & $zig cc -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror -I$n -I$n\online -o scratch\test_raceend.exe `
//       native\probe\tests\test_raceend.c native\probe\tests\stub_coff.c $s\raceend.c $s\guesthook.c $s\gameaddrs.c `
//       $s\log.c $n\plat_win.c
//   scratch\test_raceend.exe [folder for its mkwmp.log; default %TEMP%]
#undef NDEBUG
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "../src/gameaddrs.h"
#include "../src/guesthook.h"
#include "../src/log.h"
#include "../src/plat.h"
#include "../src/raceend.h"

RtApi g_rt;

static uint64_t host(const void *p) { return (uint64_t)(uintptr_t)p; }
static void w64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }
static void w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static uint32_t r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

// ---- pure logic ----------------------------------------------------------------------------------------------------
static void test_to_mark(void) {
    // before the final: only the disconnected race players not out yet
    assert(raceend_to_mark(0x0f, 0x03, 0x04, 0) == 0x04);
    assert(raceend_to_mark(0x0f, 0x03, 0x00, 0) == 0);
    assert(raceend_to_mark(0x0f, 0x07, 0x04, 0) == 0);        // already out
    assert(raceend_to_mark(0x0b, 0x03, 0x04, 0) == 0);        // disconnected, but not a race player (a mask hole)
    assert(raceend_to_mark(0x0f, 0x00, 0x30, 0) == 0);        // disconnected bits outside the race: never
    // with the final: every race player not out yet, disconnected or not
    assert(raceend_to_mark(0x0f, 0x03, 0x00, 1) == 0x0c);
    assert(raceend_to_mark(0x75, 0x05, 0x80, 1) == 0x70);     // holes stay holes; the 0x80 seat is no race player
    assert(raceend_to_mark(0x0f, 0x0f, 0x00, 1) == 0);
    assert(raceend_to_mark(0x80000001u, 0, 0, 1) == 0x80000001u);
}

// The 1.9.0 row's layout (gameaddrs.c)
static const struct raceend_layout L = {
    .online = 0xb0, .gave_up = 0x168, .result = 0xb8, .has_id = 0xa0, .final_ = 0xa1, .id = 0x90, .status = 0xa0,
    .retired = 0x3c, .count = 0x18, .players = 0x20, .p_size = 8, .p_done = 4, .p_eligible = 5,
    .ri_a = 0xd8, .ri_b = 8, .ri_c = 8, .ri_race = 4, .ri_out = 0xc, .ri_gone = 0x10, .t_limit = 0x17c, .t_id = 0x184,
};

enum { PLAYERS = 24 };
static _Alignas(16) uint8_t g_rule[0x1b0], g_players[8 * PLAYERS], g_g[0x100], g_p[0x40], g_q[0x40], g_doc[0x200],
    g_sess[0x200];
static uint8_t *const g_ri = g_q + 8;

// A race of `count` players at race-player indices `race`; `done`: ranked; `eligible`: may be ranked.
static void lay_out(uint32_t count, uint32_t race, uint32_t out, uint32_t gone, uint32_t done, uint32_t eligible) {
    memset(g_players, 0, sizeof g_players);
    w32(g_rule + L.count, count);
    w64(g_rule + L.players, host(g_players));
    for (int i = 0; i < PLAYERS; i++) {
        g_players[8 * i + L.p_done] = (uint8_t)(done >> i & 1);
        g_players[8 * i + L.p_eligible] = (uint8_t)(eligible >> i & 1);
    }
    w32(g_ri + L.ri_race, race), w32(g_ri + L.ri_out, out), w32(g_ri + L.ri_gone, gone);
    w32(g_rule + L.retired, 0);
}

static void test_apply(void) {
    int n = -1;
    // before the final: the disconnected one is out, nothing else changes
    lay_out(4, 0x0f, 0x03, 0x04, 0x01, 0x03);
    assert(raceend_apply(&L, g_rule, g_ri, 0, &n) == 0x04 && n == 0);
    assert(r32(g_ri + L.ri_out) == 0x07 && r32(g_rule + L.retired) == 0);
    assert(g_players[8 * 2 + L.p_eligible] == 0 && g_players[8 * 3 + L.p_eligible] == 0);
    // with the final: the rest is out and retired; every race player without a rank becomes eligible (player 2 was
    // out already, retired by the game without being seen finishing)
    assert(raceend_apply(&L, g_rule, g_ri, 1, &n) == 0x08 && n == 2);
    assert(r32(g_ri + L.ri_out) == 0x0f && r32(g_rule + L.retired) == 0x08);
    assert(g_players[8 * 1 + L.p_eligible] == 1 && g_players[8 * 2 + L.p_eligible] == 1 && g_players[8 * 3 + L.p_eligible] == 1);
    assert(g_players[8 * 0 + L.p_eligible] == 1 && g_players[8 * 0 + L.p_done] == 1);   // ranked already: untouched
    // a ranked player that was never eligible (cannot happen in the game) is not made eligible either
    lay_out(4, 0x0f, 0x0f, 0x00, 0x01, 0x00);
    assert(raceend_apply(&L, g_rule, g_ri, 1, &n) == 0 && n == 3 && g_players[8 * 0 + L.p_eligible] == 0);
    // nothing left: nothing done, twice
    assert(raceend_apply(&L, g_rule, g_ri, 1, &n) == 0 && n == 0);
    // holes, and a race-player index past the rule's player count: marked out, but no entry is written out of bounds
    lay_out(3, 0x25, 0x00, 0x00, 0x00, 0x00);
    g_players[8 * 5 + L.p_eligible] = 7;
    assert(raceend_apply(&L, g_rule, g_ri, 1, &n) == 0x25 && n == 2);
    assert(g_players[8 * 0 + L.p_eligible] == 1 && g_players[8 * 1 + L.p_eligible] == 0 && g_players[8 * 2 + L.p_eligible] == 1);
    assert(g_players[8 * 5 + L.p_eligible] == 7);
    // no player array: masks only
    lay_out(4, 0x0f, 0x00, 0x00, 0x00, 0x00);
    w64(g_rule + L.players, 0);
    assert(raceend_apply(&L, g_rule, g_ri, 1, &n) == 0x0f && n == 0 && r32(g_rule + L.retired) == 0x0f);
    assert(raceend_apply(&L, g_rule, g_ri, 1, NULL) == 0);
}

// ---- the hook against a fake game ------------------------------------------------------------------------------------
enum { FN_UPDATE = 0x1000, FN_SESS = 0x2000, FN_LOOKUP = 0x3000, FN_CONSUMER = 0x4000, FN_OTHER = 0x5000 };
static uint64_t g_vt_race[40], g_vt_sub[40], g_vt_battle[40], g_global;
static struct { uint64_t addr; GuestFn fn; } g_hooks[4];
static int g_hook_count, g_updates, g_lookups, g_consumes;
static int32_t g_result[PLAYERS];   // the server's result list (-1: none)
static uint32_t g_words[2] = {0x11111111, 0x22222222};

// 0x243df40 in C: the parts the fallback relies on
static void consumer(uint8_t *rule, uint8_t *result) {
    if ((result[L.final_] & 1) || (rule[L.gave_up] & 1)) return;
    if (r32(g_doc + L.status) >= 2) return;
    for (int k = 0; k < PLAYERS; k++) {
        int32_t v = g_result[k];
        if (v < 0) continue;
        uint8_t *p = g_players + 8 * (uint32_t)((uint32_t)v < r32(rule + L.count) ? v : 0);
        if ((p[L.p_done] & 1) || p[L.p_eligible] != 1) continue;
        p[L.p_done] = 1;
    }
    if (r32(g_doc + L.status) != 1) return;
    uint32_t race = r32(g_ri + L.ri_race);
    for (uint32_t i = 0; i < 32; i++)
        if ((race >> i & 1) && g_players[8 * (i < r32(rule + L.count) ? i : 0) + L.p_done] != 1) return;
    result[L.final_] = 1;
}

static int g_doc_found = 1;
static uint64_t fake_call(Cpu *c, uint64_t fn, int n, ...) {
    va_list ap;
    va_start(ap, n);
    uint64_t a0 = n > 0 ? va_arg(ap, uint64_t) : 0, a1 = n > 1 ? va_arg(ap, uint64_t) : 0;
    va_end(ap);
    uint64_t ret = 0;
    if (fn == FN_UPDATE) {
        assert(n == 0 && c->x[0] == host(g_rule) && c->x[1] == 0x1111);
        g_updates++;
        // the game's own update: the consumer with the result as the game sees it
        if (g_rule[L.online] == 1 && g_rule[L.result + L.has_id] == 1) consumer(g_rule, g_rule + L.result);
        ret = 0x7777;
    } else if (fn == FN_SESS) {
        assert(n == 1 && (uint32_t)a0 == 0xffffffffu);
        ret = host(g_sess);
    } else if (fn == FN_LOOKUP) {
        assert(n == 2 && a0 == host(g_sess) && a1 == host(g_rule) + L.result + L.id);
        g_lookups++;
        ret = g_doc_found ? host(g_doc) : 0;
    } else if (fn == FN_CONSUMER) {
        assert(n == 2 && a0 == host(g_rule) && a1 == host(g_rule) + L.result);
        g_consumes++;
        consumer(g_rule, g_rule + L.result);
    } else {
        assert(!"unexpected guest call");
    }
    c->x[0] = ret;
    return ret;
}

static int fake_host_fn_at(uint64_t addr, GuestFn fn) {
    assert(g_hook_count < 4);
    g_hooks[g_hook_count].addr = addr, g_hooks[g_hook_count].fn = fn;
    g_hook_count++;
    return 1;
}

// One frame of the rule's update, reached through the slot of class `slot_vt` (the hook there) with the rule's own
// vtable `rule_vt` (with the plugin API one override sees every class whose slot holds the function).
static void update_from(const uint64_t *slot_vt, const uint64_t *rule_vt) {
    Cpu c;
    memset(&c, 0, sizeof c);
    c.x[0] = host(g_rule), c.x[1] = 0x1111;
    w64(g_rule, host(rule_vt));
    for (int i = 0; i < g_hook_count; i++)
        if (g_hooks[i].addr == slot_vt[3]) {
            g_hooks[i].fn(&c);
            return;
        }
    assert(!"no hook at the slot's address");
}
static void update(void) { update_from(g_vt_race, g_vt_race); }
static char g_log[32768];
static int logged(const char *text) {
    char path[512];
    for (int i = 0; i < 40; i++) {   // the fallback's own thread logs every 500 ms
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

static void test_hook(void) {
    static struct game_addrs a;
    a.re_vtables[0] = host(g_vt_race), a.re_vtables[1] = host(g_vt_sub), a.re_slot = 3, a.re_update = FN_UPDATE;
    a.re_slots[0].slot = 24, a.re_slots[0].fn = FN_OTHER;
    a.re_consumer = FN_CONSUMER, a.re_sess = FN_SESS, a.re_lookup = FN_LOOKUP, a.re_global = host(&g_global);
    a.re_timer_id = 0xf6378925, a.re_timer_limit = 0x1068, a.re_timer_new = 0x2328;
    a.rel = L;
    a.re_guard[0].at = host(&g_words[0]), a.re_guard[0].word = 0x11111111;
    a.re_guard[1].at = host(&g_words[1]), a.re_guard[1].word = 0x22222222;
    g_vt_race[3] = g_vt_sub[3] = FN_UPDATE, g_vt_race[24] = g_vt_sub[24] = FN_OTHER;
    g_vt_battle[3] = FN_UPDATE;   // a class not hooked (battle), whose rule the plugin API's override would also see
    // the game: g -> +0xd8 -> +8 -> RI = +8
    g_global = host(g_g);
    w64(g_g + L.ri_a, host(g_p));
    w64(g_p + L.ri_b, host(g_q));
    g_rt.call = fake_call;
    g_rt.host_fn_at = fake_host_fn_at;

    // guards: each kind that does not hold keeps the hooks out
    static struct game_addrs bad;
    assert(game_guard_raceend(&a));
    bad = a, bad.re_guard[1].word = 0x22222223;
    assert(!game_guard_raceend(&bad));
    bad = a, bad.re_update = FN_UPDATE + 4;
    assert(!game_guard_raceend(&bad));
    bad = a, bad.re_slots[0].fn = FN_OTHER + 4;
    assert(!game_guard_raceend(&bad));
    bad = a, bad.re_vtables[1] = host(g_vt_battle);   // a class without the race's other slots
    assert(!game_guard_raceend(&bad));
    bad = a, bad.re_guard[0].at = 0;
    assert(!game_guard_raceend(&bad) && !game_guard_raceend(NULL));
    bad = a, bad.re_update = 0;   // a build without the row's fields (1.0.0, 1.8.0)
    assert(!game_guard_raceend(&bad));
    assert(g_hook_count == 0 && g_vt_race[3] == FN_UPDATE && g_vt_sub[3] == FN_UPDATE);
    // the real rows: 1.9.0 only
    assert(game_addrs_for(GAME_190)->re_update && game_addrs_for(GAME_190)->re_vtables[1]);
    assert(!game_addrs_for(GAME_180)->re_update && !game_addrs_for(GAME_100)->re_update);
    assert(raceend_install(&a) == 1 && g_hook_count == 2);
    assert(g_vt_race[3] != FN_UPDATE && g_vt_sub[3] != FN_UPDATE);   // both classes' slots point at the hooks
    assert(logged("race end: on:") && strstr(g_log, "(2 of 2 hooks)"));

    // an online race of four: indices 0..3; 0 and 1 finished and are ranked; 2 disconnected; 3 still racing
    memset(g_rule, 0, sizeof g_rule);
    memset(g_doc, 0, sizeof g_doc);
    g_rule[L.online] = 1;
    g_rule[L.result + L.has_id] = 1;
    lay_out(4, 0x0f, 0x03, 0x04, 0x03, 0x03);
    for (int k = 0; k < PLAYERS; k++) g_result[k] = -1;
    g_result[0] = 0, g_result[1] = 1;
    w32(g_rule + L.t_id, 0xf6378925), w32(g_rule + L.t_limit, 0x1068);

    // offline: the game's update alone
    update();
    assert(g_updates == 1 && g_lookups == 0 && r32(g_ri + L.ri_out) == 0x03 && r32(g_rule + L.t_limit) == 0x1068);

    probe_set_online();
    // a rule of another class (battle): the update runs, nothing else
    update_from(g_vt_race, g_vt_battle);
    assert(g_updates == 2 && g_lookups == 0 && r32(g_ri + L.ri_out) == 0x03);
    // a local race (the referee does not decide): nothing
    g_rule[L.online] = 0;
    update();
    assert(g_updates == 3 && g_lookups == 0 && r32(g_ri + L.ri_out) == 0x03);
    g_rule[L.online] = 1;

    // online, result still open: the disconnected racer counts as out, the timer gets 150 s; nothing is retired
    update();
    assert(g_updates == 4 && g_lookups == 1 && g_consumes == 0);
    assert(r32(g_ri + L.ri_out) == 0x07 && r32(g_rule + L.retired) == 0);
    assert(r32(g_rule + L.t_limit) == 0x2328);
    assert(logged("race end: watching an online race (race players 0xf, out 0x3, disconnected 0x4)"));
    assert(logged("race end: the race-never-ended timer (0xf6378925) was armed: its limit raised from 4200 to 9000 frames"));
    assert(logged("race end: 1 disconnected racer(s) now count as out (race players 0xf, out 0x3 -> 0x7, disconnected 0x4)"));
    // again, through the subclass's slot: nothing more (the timer is not raised twice, another timer is never touched)
    w32(g_rule + L.t_id, 0xcd1bf9ca), w32(g_rule + L.t_limit, 0x1068);
    update_from(g_vt_sub, g_vt_sub);
    assert(g_lookups == 2 && g_consumes == 0 && r32(g_ri + L.ri_out) == 0x07 && r32(g_rule + L.t_limit) == 0x1068);

    // no result document found: nothing
    g_doc_found = 0;
    w32(g_doc + L.status, 1);
    update();
    assert(g_lookups == 3 && g_consumes == 0 && r32(g_ri + L.ri_out) == 0x07);
    g_doc_found = 1;

    // the server's final lists everyone, but the game cannot take it: 2 (out by disconnection) and 3 were never seen
    // finishing, so they are not eligible. The fallback marks 3 out, makes 2 and 3 eligible, and runs the consumer
    // again: every rank taken, the result final.
    g_result[2] = 3, g_result[3] = 2;
    update();
    assert(g_lookups == 4 && g_consumes == 1);
    assert(r32(g_ri + L.ri_out) == 0x0f && r32(g_rule + L.retired) == 0x08);
    assert(g_players[8 * 2 + L.p_done] == 1 && g_players[8 * 3 + L.p_done] == 1);
    assert(g_rule[L.result + L.final_] == 1);
    assert(logged("race end: the referee's result is final, the game had not taken it: 1 racer(s) marked out (race "
                  "players 0xf, out 0x7 -> 0xf, disconnected 0x4), 2 made eligible for a rank; the game took it as final "
                  "now: yes"));
    // final: no lookup, no consumer any more
    update();
    assert(g_lookups == 4 && g_consumes == 1);

    // a final that lists a racer the game cannot place (index 3 missing): out anyway, the consumer runs once, and not
    // again every frame
    g_rule[L.result + L.final_] = 0;
    lay_out(4, 0x0f, 0x03, 0x00, 0x03, 0x03);
    g_result[2] = 2, g_result[3] = -1;
    update();
    assert(g_consumes == 2 && r32(g_ri + L.ri_out) == 0x0f && g_rule[L.result + L.final_] == 0);
    assert(logged("2 made eligible for a rank; the game took it as final now: no"));
    update();
    assert(g_consumes == 2 && g_lookups == 6);

    // a rule that gave up on its result: no lookup
    g_rule[L.gave_up] = 1;
    update();
    assert(g_lookups == 6);
    g_rule[L.gave_up] = 0;

    // no race info (between races): nothing, no crash
    w64(g_p + L.ri_b, 0);
    update();
    assert(g_lookups == 6);
    w64(g_p + L.ri_b, host(g_q));

    assert(!strstr(g_log, "not logged"));
}

int main(int argc, char **argv) {
    test_to_mark();
    test_apply();
    char dir[512];
    assert(argc > 1 || plat_getenv("TEMP", dir, sizeof dir));
    plat_set_home(argc > 1 ? argv[1] : dir);   // where this run's mkwmp.log goes
    log_init();
    test_hook();
    puts("race end: the masks, the rule's work, the guards, the hook and its log passed");
    return 0;
}
