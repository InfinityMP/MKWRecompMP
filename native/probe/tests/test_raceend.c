// The race-end fallback (raceend.h): the mask logic, the reads and the write on a rule, its race info, its result
// document and the player table laid out with the 1.9.0 row's offsets, the guards, then the hook against a fake game
// (a fake runtime: g_rt.call runs C stand-ins of the rule update with the result consumer in it, and of the result
// lookup) and the deferred log lines. Run twice: once with the runtime's table of host functions (host_fn_at, the
// vtable slots point at the hooks), once with the plugin API (override_address + call_original, what the released mod
// uses: one override by address, every class whose slot holds the update reaches it).
//
//   $zig = "C:\Users\alcmo\tools\zig-x86_64-windows-0.15.2\zig.exe"; $s = "native\probe\src"; $n = "npln\mod-core\src"
//   & $zig cc -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror -I$n -I$n\online -o scratch\test_raceend.exe `
//       native\probe\tests\test_raceend.c native\probe\tests\stub_coff.c $s\raceend.c $s\guesthook.c $s\gameaddrs.c `
//       $s\log.c $n\plat_win.c
//   scratch\test_raceend.exe host <folder for its mkwmp.log>
//   scratch\test_raceend.exe plugin <another folder>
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
static void test_to_accept(void) {
    // race 0..3; the document lists all; 2 ranked; 1 local
    assert(raceend_to_accept(0x0f, 0x0f, 0x04, 0x04, 0x02, 0) == 0x09);
    assert(raceend_to_accept(0x0f, 0x0f, 0x00, 0x09, 0x02, 0) == 0x04);   // eligible already: the game ranks them
    assert(raceend_to_accept(0x0f, 0x05, 0x00, 0x00, 0x00, 0) == 0x05);   // only the listed
    assert(raceend_to_accept(0x05, 0x0f, 0x00, 0x00, 0x00, 0) == 0x05);   // only race players (holes stay holes)
    assert(raceend_to_accept(0x0f, 0x0f, 0x00, 0x00, 0xffffffffu, 0) == 0);   // no player table: nobody
    assert(raceend_to_accept(0x0f, 0x0f, 0x00, 0x00, 0x00, 1) == 0x0e);   // a stray index: player 0 left alone
    assert(raceend_to_accept(0x0f, 0x0f, 0x0f, 0x0f, 0x00, 0) == 0);
}

// ---- a fake game ----------------------------------------------------------------------------------------------------
enum { FN_UPDATE = 0x1000, FN_SESS = 0x2000, FN_LOOKUP = 0x3000, FN_OTHER = 0x5000, PLAYERS = 24 };
static struct game_addrs A;
static const struct raceend_layout *L = &A.rel;
static uint64_t g_vt_race[40], g_vt_sub[40], g_vt_battle[40], g_global, g_ptroot;
static _Alignas(16) uint8_t g_rule[0x200], g_rule2[0x200], g_players[8 * PLAYERS], g_g[0x200], g_p[0x40], g_q[0x40],
    g_doc[0x200], g_sess[0x40], g_rk[0x300], g_rk2[0x40], g_pt[5][0x100], g_hdr[0x40], g_items[0xd8 * PLAYERS];
static uint8_t *const g_ri = g_q + 8;
static uint8_t *g_cur = g_rule;   // the rule the fake update runs
static int g_updates, g_lookups, g_doc_found = 1;

static void lay_out_world(void) {
    g_global = host(g_g);
    w64(g_g + L->ri_a, host(g_p));
    w64(g_p + L->ri_b, host(g_q));
    // player table: [root] -> +0xc0 -> +8 -> +0 -> +8 -> +0 = header (count +8, items +0x10)
    g_ptroot = host(g_pt[0]);
    for (int i = 0; i < 4; i++) w64(g_pt[i] + L->pt[i], host(g_pt[i + 1]));
    w64(g_pt[4] + L->pt[4], host(g_hdr));
    w32(g_hdr + A.kl.t_count, PLAYERS);
    w64(g_hdr + A.kl.t_items, host(g_items));
    for (int i = 0; i < PLAYERS; i++) {
        w32(g_items + A.kl.t_size * i + A.kl.t_local, 0xffffffffu);
        w32(g_items + A.kl.t_size * i + A.kl.t_b, 0xffffffffu);
        w32(g_items + A.kl.t_size * i + L->p_present, i < 4 ? 0 : 0xffffffffu);
    }
}
static void set_local(int i) { w32(g_items + A.kl.t_size * i + A.kl.t_local, 0); }

// A rule of `count` players, race mask `race`; `done` / `eligible` per player
static void lay_out_rule(uint8_t *rule, uint32_t count, uint32_t race, uint32_t done, uint32_t eligible) {
    memset(rule, 0, 0x200);
    memset(g_players, 0, sizeof g_players);
    w64(rule, host(g_vt_race));
    rule[L->online] = 1;
    rule[L->result + L->has_id] = 1;
    w32(rule + L->count, count);
    w64(rule + L->players, host(g_players));
    for (int i = 0; i < PLAYERS; i++) {
        g_players[8 * i + L->p_done] = (uint8_t)(done >> i & 1);
        g_players[8 * i + L->p_eligible] = (uint8_t)(eligible >> i & 1);
        w32(g_players + 8 * i, (done >> i & 1) ? (uint32_t)i : 0xffffffffu);   // rank: -1 until ranked
    }
    w64(rule + L->rk_a, host(g_rk));
    w64(g_rk + L->rk_b, host(g_rk2));
    w64(g_rk2 + L->rk_c, 0x77);
    w32(g_ri + L->ri_race, race);
    w32(g_ri + L->ri_out, 0), w32(g_ri + L->ri_left, 0), w32(g_ri + L->ri_gone, 0);
}
static void set_doc(uint32_t status, const int32_t *list, int n) {
    memset(g_doc, 0, sizeof g_doc);
    w32(g_doc + L->status, status);
    for (int k = 0; k < (int)L->d_list_n; k++) w32(g_doc + L->d_list + 4 * k, k < n ? (uint32_t)list[k] : 0xffffffffu);
}
static int32_t rank_of(int i) { return (int32_t)r32(g_players + 8 * i); }
static int done(int i) { return g_players[8 * i + L->p_done]; }
static int eligible(int i) { return g_players[8 * i + L->p_eligible]; }

// 0x243df40 in C: the parts the fallback relies on (players[v < count ? v : 0], eligible required, final once every
// race player is ranked)
static void consumer(uint8_t *rule) {
    uint8_t *res = rule + L->result;
    if ((res[L->final_] & 1) || (rule[L->gave_up] & 1) || res[L->has_id] != 1 || !g_doc_found) return;
    uint32_t count = r32(rule + L->count);
    uint8_t *players = (uint8_t *)(uintptr_t)(*(uint64_t *)(rule + L->players));
    if (r32(g_doc + L->status) >= 2) return;
    for (uint32_t k = 0; k < L->d_list_n; k++) {
        int32_t v = (int32_t)r32(g_doc + L->d_list + 4 * k);
        if (v < 0) continue;
        uint8_t *p = players + 8 * ((uint32_t)v < count ? (uint32_t)v : 0);
        if ((p[L->p_done] & 1) || p[L->p_eligible] != 1) continue;
        w32(p, k);
        p[L->p_done] = 1;
    }
    if (r32(g_doc + L->status) != 1) return;
    uint32_t race = r32(g_ri + L->ri_race);
    for (uint32_t i = 0; i < 32; i++)
        if ((race >> i & 1) && players[8 * (i < count ? i : 0) + L->p_done] != 1) return;
    res[L->final_] = 1;
}
static void game_update(Cpu *c) {
    assert(c->x[0] == host(g_cur) && c->x[1] == 0x1111);
    g_updates++;
    if (g_cur[L->online] == 1) consumer(g_cur);
    c->x[0] = 0x7777;
}

static uint64_t fake_call(Cpu *c, uint64_t fn, int n, ...) {
    va_list ap;
    va_start(ap, n);
    uint64_t a0 = n > 0 ? va_arg(ap, uint64_t) : 0, a1 = n > 1 ? va_arg(ap, uint64_t) : 0;
    va_end(ap);
    uint64_t ret = 0;
    if (fn == FN_UPDATE) {
        assert(n == 0);
        game_update(c);
        return c->x[0];
    } else if (fn == FN_SESS) {
        assert(n == 1 && (uint32_t)a0 == 0xffffffffu);
        ret = host(g_sess);
    } else if (fn == FN_LOOKUP) {
        assert(n == 2 && a0 == host(g_sess) && a1 == host(g_cur) + L->result + L->id);
        g_lookups++;
        ret = g_doc_found ? host(g_doc) : 0;
    } else {
        assert(!"unexpected guest call");
    }
    c->x[0] = ret;
    return ret;
}

// the two ways in: a table of host functions (by fake address), or one override by address (plugin API)
static struct { uint64_t addr; GuestFn fn; } g_hooks[4];
static int g_hook_count, g_plugin, g_originals;
static int fake_host_fn_at(uint64_t addr, GuestFn fn) {
    assert(!g_plugin && g_hook_count < 4);
    g_hooks[g_hook_count].addr = addr, g_hooks[g_hook_count].fn = fn;
    g_hook_count++;
    return 1;
}
static int fake_override(uint64_t addr, GuestFn fn) {
    assert(g_plugin && g_hook_count < 4 && addr == FN_UPDATE);
    g_hooks[g_hook_count].addr = addr, g_hooks[g_hook_count].fn = fn;
    g_hook_count++;
    return 1;
}
static uint64_t fake_call_original(Cpu *c) {
    assert(g_plugin && c->pc == FN_UPDATE);   // as it came: the hook calls the original before anything else
    g_originals++;
    game_update(c);
    return c->x[0];
}

// One frame of `rule`'s update with `rule_vt`, reached as the game would: an indirect call through the class's slot
static void update_as(uint8_t *rule, const uint64_t *rule_vt) {
    g_cur = rule;
    w64(rule, host(rule_vt));
    Cpu c;
    memset(&c, 0, sizeof c);
    c.x[0] = host(rule), c.x[1] = 0x1111, c.pc = rule_vt[3];
    for (int i = 0; i < g_hook_count; i++)
        if (g_hooks[i].addr == rule_vt[3]) {
            g_hooks[i].fn(&c);
            assert(c.x[0] == 0x7777);   // the update's return, whatever the hook called after it
            return;
        }
    fake_call(&c, rule_vt[3], 0);   // not hooked (host functions: a class left alone)
}
static void update(void) { update_as(g_rule, g_vt_race); }

static char g_log[65536];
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

static void test_read(void) {
    struct raceend_snap s;
    // four racers: 2 ranked, 1 eligible not ranked; local 1; the document lists 2, 0, 3 and a stray 9; RI masks
    lay_out_rule(g_rule, 4, 0x0f, 0x04, 0x06);
    w32(g_ri + L->ri_left, 0x8), w32(g_ri + L->ri_out, 0x4), w32(g_ri + L->ri_gone, 0x10);
    set_local(1);
    const int32_t list[] = {2, 9, 0, 3};   // 9: past the count, before player 0's own entry
    set_doc(1, list, 4);
    w32(g_g + L->g_flags, 0xffffffffu);
    g_rule[L->b18e] = 0x5a;
    w32(g_rule + L->t_limit, 0x1068), w32(g_rule + L->t_count, 33);
    raceend_read(&A, g_rule, g_ri, g_doc, g_hdr, g_g, &s);
    assert(s.race == 0x0f && s.left == 0x8 && s.out == 0x4 && s.gone == 0x10);
    assert(s.done == 0x04 && s.eligible == 0x06 && s.local == (0x02 | 0xff000000u));   // past the table's 24: local
    assert(s.listed == 0x0d && s.n_listed == 4 && s.stray == 1 && s.doc == 1 && s.status == 1 && s.count == 4);
    assert(s.taken == 0 && s.ranker == 1 && s.b18e == 0x5a && s.gbits == (1u << 14 | 1u << 17 | 1u << 26));
    assert(s.t_limit == 0x1068 && s.t_count == 33 && s.ranked == 0x04 && s.present == 4 && s.has_id == 1 && s.online == 1);
    // a stray entry after player 0's own: harmless
    const int32_t after[] = {0, 2, 9};
    set_doc(1, after, 3);
    raceend_read(&A, g_rule, g_ri, g_doc, g_hdr, g_g, &s);
    assert(s.listed == 0x05 && s.n_listed == 3 && s.stray == 0);
    // no table, no document, no game state, no ranker
    w64(g_rk + L->rk_b, 0);
    raceend_read(&A, g_rule, g_ri, NULL, NULL, NULL, &s);
    assert(s.local == 0xffffffffu && s.listed == 0 && s.n_listed == 0 && s.doc == 0 && s.gbits == 0 && s.ranker == 0);
    assert(s.present == 0);
    // accept: only below the player count, only the eligible byte
    assert(raceend_accept(L, g_rule, 0x31) == 1 && eligible(0) == 1 && eligible(4) == 0 && eligible(5) == 0);
    assert(done(0) == 0 && rank_of(0) == -1);
    w32(g_items + A.kl.t_local, 0xffffffffu);
    w32(g_items + A.kl.t_size + A.kl.t_local, 0xffffffffu);
}

static void install(void) {
    // the 1.9.0 row's offsets, fake addresses
    const struct game_addrs *row = game_addrs_for(GAME_190);
    assert(row && row->re_update && row->re_ptable && row->rel.d_list_n == 24 && row->re_timer_new == 0x1770);
    const struct game_addrs *r180 = game_addrs_for(GAME_180);
    assert(r180->re_update && r180->re_ptable && r180->re_timer_new == 0x1770 && r180->re_guard[0].at);
    assert(!memcmp(&r180->rel, &row->rel, sizeof row->rel));   // 1.8.0: the same layout
    assert(!game_addrs_for(GAME_100)->re_update);
    A.rel = row->rel;
    A.kl = row->kl;
    A.re_vtables[0] = host(g_vt_race), A.re_vtables[1] = host(g_vt_sub), A.re_slot = 3, A.re_update = FN_UPDATE;
    A.re_slots[0].slot = 24, A.re_slots[0].fn = FN_OTHER;
    A.re_sess = FN_SESS, A.re_lookup = FN_LOOKUP, A.re_global = host(&g_global), A.re_ptable = host(&g_ptroot);
    A.re_timer_id = row->re_timer_id, A.re_timer_limit = row->re_timer_limit, A.re_timer_new = row->re_timer_new;
    static uint32_t words[2] = {0x11111111, 0x22222222};
    A.re_guard[0].at = host(&words[0]), A.re_guard[0].word = 0x11111111;
    A.re_guard[1].at = host(&words[1]), A.re_guard[1].word = 0x22222222;
    g_vt_race[3] = g_vt_sub[3] = g_vt_battle[3] = FN_UPDATE;   // battle: its own class, the same update function
    g_vt_race[24] = g_vt_sub[24] = FN_OTHER;
    lay_out_world();
    g_rt.call = fake_call;
    if (g_plugin) g_rt.override_address = fake_override, g_rt.call_original = fake_call_original;
    else g_rt.host_fn_at = fake_host_fn_at;

    // guards: each kind that does not hold keeps the hooks out
    static struct game_addrs bad;
    assert(game_guard_raceend(&A));
    bad = A, bad.re_guard[1].word = 0x22222223;
    assert(!game_guard_raceend(&bad));
    bad = A, bad.re_update = FN_UPDATE + 4;
    assert(!game_guard_raceend(&bad));
    bad = A, bad.re_slots[0].fn = FN_OTHER + 4;
    assert(!game_guard_raceend(&bad));
    bad = A, bad.re_vtables[1] = host(g_vt_battle);   // a class without the race's other slots
    assert(!game_guard_raceend(&bad));
    bad = A, bad.re_ptable = 0;
    assert(!game_guard_raceend(&bad) && !game_guard_raceend(NULL));
    assert(g_hook_count == 0);

    assert(raceend_install(&A) == 1);
    if (g_plugin) {
        assert(g_hook_count == 1 && g_vt_race[3] == FN_UPDATE && g_vt_sub[3] == FN_UPDATE);   // the slots stay
        assert(logged("race end: on:") && strstr(g_log, "(1 of 1 hooks)") && strstr(g_log, "gets 100 s"));
    } else {
        assert(g_hook_count == 2 && g_vt_race[3] != FN_UPDATE && g_vt_sub[3] != FN_UPDATE);
        assert(logged("race end: on:") && strstr(g_log, "(2 of 2 hooks)"));
    }
    assert(raceend_install(&A) == 1 && g_hook_count == (g_plugin ? 1 : 2));   // once
}

static void test_hook(void) {
    // an online race of four: 2 finished (seen here); 1 is this console's player, still driving; 0 and 3 finished
    // elsewhere, their finish never reached this device
    lay_out_rule(g_rule, 4, 0x0f, 0x00, 0x04);
    set_local(1);
    const int32_t open[] = {2};
    set_doc(0, open, 1);

    // offline: the game's update alone
    update();
    assert(g_updates == 1 && g_lookups == 0 && done(2) == 1);
    probe_set_online();
    // a rule of another class (battle) through the same update: the update runs, nothing else (with host functions
    // its slot is not hooked at all; with the plugin API the override filters it)
    update_as(g_rule, g_vt_battle);
    assert(g_updates == 2 && g_lookups == 0);
    // a local race (the referee does not decide): nothing
    g_rule[L->online] = 0;
    update();
    assert(g_updates == 3 && g_lookups == 0);
    g_rule[L->online] = 1;

    // online, result open; then the first finish arms the timer: 100 s
    update();
    assert(g_updates == 4 && g_lookups == 1);
    assert(logged("race end: an online race | race 0xf (4) left 0 out 0 gone 0 | present 4 count 4 | done 0x4 ranked 0x4 "
                  "eligible 0x4 local 0xff000002 | listed 0x4 (1 entries, stray 0, doc 1 status 0) | taken 0 has_id 1 "
                  "online 1 gave_up 0 ranker 1 r38 0 r3c 0 b178 0 b179 0 b18e 0 g120 0x4024000 | timer 0/0"));
    w32(g_rule + L->t_id, A.re_timer_id), w32(g_rule + L->t_limit, A.re_timer_limit);
    update();
    assert(r32(g_rule + L->t_limit) == 0x1770);
    assert(logged("race end: timer 0xf6378925 armed, limit 4200 -> 6000 frames"));
    update();   // raised once only
    assert(r32(g_rule + L->t_limit) == 0x1770);
    // another timer is never touched
    w32(g_rule + L->t_id, 0xcd1bf9ca), w32(g_rule + L->t_limit, 0x1068);
    update_as(g_rule, g_vt_sub);   // the subclass's rule: the same work
    assert(r32(g_rule + L->t_limit) == 0x1068);

    // no document: nothing
    g_doc_found = 0;
    const int32_t all[] = {2, 0, 3, 1};
    set_doc(1, all, 4);
    update();
    assert(eligible(0) == 0 && eligible(3) == 0);
    g_doc_found = 1;

    // the server's final lists everyone: 0 and 3 are accepted (eligible); the local 1 is not touched. The game ranks
    // them at its next update, by the server's order; the result stays open until 1 finishes here.
    int before = g_updates;
    update();
    assert(eligible(0) == 1 && eligible(3) == 1 && eligible(1) == 0 && done(0) == 0);   // the mod ranks nobody itself
    assert(g_updates == before + 1);
    assert(logged("race end: the server's result is final | race 0xf"));
    assert(logged("race end: the server's list accepted for 0x9 (2 made eligible)"));
    update();
    assert(done(0) == 1 && rank_of(0) == 1 && done(3) == 1 && rank_of(3) == 2 && done(1) == 0);
    assert(!(g_rule[L->result + L->final_] & 1));
    for (int i = 0; i < 300; i++) update();
    assert(logged("race end: the server's result final 5 s ago, not taken"));
    assert(eligible(1) == 0);
    // the local player finishes: the game takes the result
    g_players[8 * 1 + L->p_eligible] = 1;
    update();
    assert(g_rule[L->result + L->final_] & 1 && rank_of(1) == 3);
    assert(logged("race end: the game took the result as final | race 0xf (4)") &&
           strstr(g_log, "done 0xf ranked 0xf eligible 0xf local 0xff000002 | listed 0xf (4 entries, stray 0, doc 1 status 1) | taken 1"));
    int lookups = g_lookups;
    update();
    assert(g_lookups == lookups);   // taken: no lookup any more

    // the next race (another rule): three players, the server lists a stray index 5 first. Player 0 is left alone
    // (the consumer would give it the stray entry's rank); 2 is accepted.
    lay_out_rule(g_rule2, 3, 0x07, 0x00, 0x00);
    const int32_t stray[] = {5, 0, 1, 2};
    set_doc(1, stray, 4);
    update_as(g_rule2, g_vt_race);
    assert(eligible(0) == 0 && eligible(1) == 0 && eligible(2) == 1);
    assert(logged("race end: the server's list accepted for 0x4 (1 made eligible)"));
    assert(strstr(g_log, "(4 entries, stray 1, doc 1 status 1)"));
    // ... and is left without taking the result (a new race's rule): said, with what it last saw
    lay_out_rule(g_rule, 4, 0x0f, 0x00, 0x00);
    set_doc(0, open, 0);
    update();
    assert(logged("race end: the race was left without taking the result | race 0x7"));
    // a rule that gave up on its result: no lookup
    g_rule[L->gave_up] = 1;
    lookups = g_lookups;
    update();
    assert(g_lookups == lookups);
    // no race info (between races): nothing, no crash
    w64(g_p + L->ri_b, 0);
    update();
    w64(g_p + L->ri_b, host(g_q));
    assert(!strstr(g_log, "not logged"));
    if (g_plugin) assert(g_originals == g_updates && g_originals > 300);
}

int main(int argc, char **argv) {
    assert(argc > 2 && (!strcmp(argv[1], "host") || !strcmp(argv[1], "plugin")));
    g_plugin = !strcmp(argv[1], "plugin");
    test_to_accept();
    plat_set_home(argv[2]);   // where this run's mkwmp.log goes
    log_init();
    install();
    test_read();
    test_hook();
    printf("race end (%s): the masks, the reads, the guards, the hook and its log passed\n", argv[1]);
    return 0;
}
