// The course vote (coursevote.h): the cut of the game's lists and its undoing against a plain model, at every capacity,
// head and count and with entries the game adds meanwhile; the guards; the host's draw against a fake node that leaves
// out what the lists name, as the game's does, and a slot that gets no course keeps what it held; the vote node of a
// guest that becomes the host before any options arrived; a copied Random, drawn again. Run twice: "host" (the runtime's table of host functions)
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

// ---- the fake nodes
enum { FN_DRAW = 0x1000, FN_VOTE = 0x2000, FN_HOST = 0x3000, FN_CONN = 0x4000, FN_OTHER = 0x5000, COURSES = 30 };
enum { AREA = 1000 };   // the list of destinations holds areas, never the id of a course (0xca4e20, 0x6d5230)
static struct game_addrs A;
static uint64_t g_vt[32], g_vt2[32], g_vtv[32], g_vtv2[32], g_global;
static _Alignas(16) uint8_t g_node[0x100], g_gen[0x40], g_vote[0x100], g_got[4][12], g_g[0x300], g_opt[4][12];
static List g_raced, g_dests;
static int g_draws, g_votes, g_sent, g_connected = 1, g_courses = COURSES, g_is_host = 1, g_saw_raced, g_saw_dests;
static int g_copies, g_copy_from;   // the host's next g_copies draws copy option g_copy_from over Random, as 1.9.0's

// The host's draw (here: the first four courses not left out: the raced list, and the two neighbours, id +- 1, of every
// destination but the newest; the course at +4 and +8, the type at +0 left as it is). Nothing on anyone else.
static void game_draw(Cpu *c) {
    g_draws++;
    c->x[0] = 0x7777;
    if (!g_connected || !g_is_host) return;
    g_sent++;
    uint32_t v[64], out[128];
    int n = g_saw_raced = list_get(&g_raced, v), m = 0;
    for (int i = 0; i < n; i++) out[m++] = v[i];
    n = g_saw_dests = list_get(&g_dests, v);
    for (int i = 0; i < n - 1; i++) assert(v[i] > AREA), out[m++] = v[i] - AREA - 1, out[m++] = v[i] - AREA + 1;
    for (uint32_t id = 1, k = 0; id <= (uint32_t)g_courses && k < 4; id++) {
        int left_out = 0;
        for (int i = 0; i < m; i++) left_out |= out[i] == id;
        if (!left_out) w32(g_opt[k] + 4, id), w32(g_opt[k++] + 8, id);
    }
    if (g_copies > 0 && r32(g_opt[3] + 4)) g_copies--, memcpy(g_opt[3], g_opt[g_copy_from], 12);
}
// VoteCourse's update (0x1d46d1c): in a session a guest waits for all four options, the host goes on
static int got_all(void) { return r32(g_got[0] + 4) && r32(g_got[1] + 4) && r32(g_got[2] + 4) && r32(g_got[3] + 4); }
static void game_vote(Cpu *c) {
    assert(c->pc == FN_VOTE && c->sp == 0x5555 && c->x[1] == 0x1234 && c->x[19] == 0x1919);   // as they came
    g_votes++;
    if (!g_vote[A.vc_made] && (g_is_host || got_all())) g_vote[A.vc_made] = 1;
    c->x[0] = 0x8888;
}
static int game_run(Cpu *c, uint64_t fn) {
    if (fn == FN_DRAW) game_draw(c);
    else if (fn == FN_VOTE) game_vote(c);
    else if (fn == FN_HOST) assert(g_connected), c->x[0] = 0xabc00 | (uint64_t)g_is_host;   // only w0's bit 0 counts
    else if (fn == FN_CONN) c->x[0] = 0xabc00 | (uint64_t)g_connected;
    else return 0;
    return 1;
}
static struct { uint64_t at; GuestFn fn; } g_hook[4];
static int g_hooks, g_plugin;
static uint64_t fake_call(Cpu *c, uint64_t fn, int n, ...) {
    if (n) {
        va_list ap;
        va_start(ap, n);
        for (int i = 0; i < n; i++) c->x[i] = va_arg(ap, uint64_t);
        va_end(ap);
    }
    uint64_t pc = c->pc, x0;
    c->pc = fn;
    int hooked = 0;
    for (int i = 0; g_plugin && i < g_hooks; i++)   // an address override sees the mod's own calls too
        if (g_hook[i].at == fn) g_hook[i].fn(c), hooked = 1;
    if (!hooked) assert(game_run(c, fn));
    x0 = c->x[0];
    if (fn == FN_DRAW || fn == FN_HOST || fn == FN_CONN) {   // a guest call leaves nothing of the caller-saved
        for (int i = 1; i < 18; i++) c->x[i] = 0xdead;
        c->pc = 0xdead;
    } else c->pc = pc;
    return x0;
}
static int fake_host_fn_at(uint64_t at, GuestFn fn) { g_hook[g_hooks].at = at, g_hook[g_hooks++].fn = fn; return 1; }
static int fake_override(uint64_t at, GuestFn fn) { assert(at == FN_DRAW || at == FN_VOTE); return fake_host_fn_at(at, fn); }
static uint64_t fake_call_original(Cpu *c) { assert(game_run(c, c->pc)); return c->x[0]; }

static void run(uint8_t *node, const uint64_t *vt, int slot, uint64_t want) {
    Cpu c;
    memset(&c, 0, sizeof c);
    w64(node, host(vt));
    c.x[0] = host(node), c.pc = vt[slot], c.sp = 0x5555, c.x[1] = 0x1234, c.x[19] = 0x1919;
    int before = g_votes, hooked = 0;
    for (int i = 0; i < g_hooks; i++)
        if (g_hook[i].at == vt[slot]) {
            if (!g_plugin) c.pc = slot == A.vc_slot ? FN_VOTE : FN_DRAW;
            g_hook[i].fn(&c), hooked = 1;
        }
    if (!hooked) game_run(&c, vt[slot]);
    assert(c.x[0] == want && g_votes == before + (slot == A.vc_slot));   // its return as it came
}
static void draw(const uint64_t *vt) { memset(g_opt, 0, sizeof g_opt), run(g_node, vt, A.cv_slot, 0x7777); }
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
    assert(r190->cv_enter && r180->cv_enter && !game_addrs_for(GAME_100)->cv_enter);
    assert(r190->cv_slot == r180->cv_slot && r190->cv_gen == r180->cv_gen);
    assert(r190->cv_guard[sizeof A.cv_guard / sizeof A.cv_guard[0] - 1].at == 0);   // the list has its end
    A = *r190;
    A.cv_vtable = host(g_vt), A.cv_enter = FN_DRAW, A.re_global = host(&g_global);
    A.cv_connected = FN_CONN, A.cv_is_host = FN_HOST, A.vc_vtable = host(g_vtv), A.vc_update = FN_VOTE;
    static uint32_t word = 0x11111111;
    memset(A.cv_guard, 0, sizeof A.cv_guard);
    A.cv_guard[0].at = host(&word), A.cv_guard[0].word = word;
    g_vt[A.cv_slot] = g_vt2[A.cv_slot] = FN_DRAW;
    g_vtv[A.vc_slot] = g_vtv2[A.vc_slot] = FN_VOTE;
    g_global = host(g_g);
    w64(g_g + A.cv_raced, host(g_raced.h)), w64(g_g + A.cv_dests, host(g_dests.h));
    w64(g_node + A.cv_gen, host(g_gen));
    for (int i = 0; i < 4; i++) w64(g_gen + A.cv_options + 8 * i, host(g_opt[i])), w64(g_vote + A.vc_options + 8 * i, host(g_got[i]));
    g_rt.call = fake_call;
    if (g_plugin) g_rt.override_address = fake_override, g_rt.call_original = fake_call_original;
    else g_rt.host_fn_at = fake_host_fn_at;
    struct game_addrs bad = A;
    assert(game_guard_coursevote(&A));
    bad.cv_guard[0].word++;
    assert(!game_guard_coursevote(&bad));
    bad = A, bad.cv_enter = FN_OTHER;
    assert(!game_guard_coursevote(&bad) && !game_guard_coursevote(NULL));
    bad = A, bad.vc_update = FN_OTHER;
    assert(!game_guard_coursevote(&bad) && !g_hooks);
    assert(coursevote_install(&A) == 1 && coursevote_install(&A) == 1 && g_hooks == 2);
    assert(logged("a new host sends options when there are none (on)"));
}

// 24 races on courses 1..24 (the newest 24), the last 7 destinations among them
static void dests_of(const uint32_t *raced) {   // the areas of 7 races
    uint32_t v[7];
    for (int i = 0; i < 7; i++) v[i] = AREA + raced[i];
    list_set(&g_dests, 7, 3, v, 7);
}
static void lay_out(void) {
    uint32_t v[24];
    for (int i = 0; i < 24; i++) v[i] = 1u + (uint32_t)i;
    list_set(&g_raced, 24, 9, v, 24);
    dests_of(v + 17);
}

static void test_draw(void) {
    List r, d;
    lay_out(), r = g_raced, d = g_dests;
    // the raced list for mixed Classic VS (hacks.h): its newest course, and head and count, which every course added moves
    uint32_t newest = 0, pushes = 0, pushes2 = 0;
    assert(coursevote_raced_now(&newest, &pushes) && newest == 24 && pushes == (9u << 8 | 24u));
    uint32_t again[24];
    for (int i = 0; i < 24; i++) again[i] = 2u + (uint32_t)i;   // a full list adds 25 (its head moves) ...
    list_set(&g_raced, 24, 10, again, 24);
    assert(coursevote_raced_now(&newest, &pushes2) && newest == 25 && pushes2 != pushes);
    again[23] = 25, list_set(&g_raced, 24, 11, again, 24);   // ... and 25 again: the same newest, another push
    assert(coursevote_raced_now(&newest, &pushes) && newest == 25 && pushes != pushes2);
    w32(g_raced.h + 8, 0);   // a list that makes no sense (capacity 0): not read
    assert(!coursevote_raced_now(&newest, &pushes));
    g_raced = r;
    draw(g_vt);   // offline: the game's own lists
    assert(g_saw_raced == 24 && g_saw_dests == 7 && !memcmp(&r, &g_raced, sizeof r));
    probe_set_online();
    draw(g_vt);   // a normal draw online: the game's own lists (2.0.21; 2.0.19 and 2.0.20 cut the raced list to 8)
    assert(g_saw_raced == 24 && g_saw_dests == 7);
    for (int i = 0; i < 4; i++) assert(option(i) == 25 + i);   // 1..24 raced
    assert(!memcmp(&r, &g_raced, sizeof r) && !memcmp(&d, &g_dests, sizeof d));
    assert(logged("course vote: this game is the host: options 00000019 0000001a 0000001b 0000001c after 00000018 "
                  "(24 races listed)"));
    draw(g_vt2);   // another node class with the same function: the game's own lists
    assert(g_saw_raced == 24 && g_saw_dests == 7);
    list_set(&g_raced, 24, 0, NULL, 0), list_set(&g_dests, 7, 0, NULL, 0);
    draw(g_vt);
    assert(g_saw_raced == 0 && g_saw_dests == 0);
    lay_out(), g_is_host = 0, draw(g_vt), g_is_host = 1;   // a guest draws nothing
    for (int i = 0; i < 4; i++) assert(!option(i));
}

// ---- empty options
static void vote_frame(void) { run(g_vote, g_vtv, A.vc_slot, 0x8888); }
static void new_vote(int is_host) {
    memset(g_got, 0, sizeof g_got), g_vote[A.vc_made] = 0, g_is_host = is_host, g_connected = 1, g_sent = 0;
}
static void enter_send(void) { run(g_node, g_vt, A.cv_slot, 0x7777); }   // without clearing what the slots hold

static void test_first_draw(void) {
    // 8 courses in the game: the game's own lists leave none of them; the newest 8 races and the newest destination
    // leave 2; the newest race and destination all four
    uint32_t v[24];
    for (int i = 0; i < 24; i++) v[i] = 1u + (uint32_t)(i % 18);
    List r, d;
    list_set(&g_raced, 24, 5, v, 24), dests_of(v + 17), r = g_raced, d = g_dests;
    g_courses = 8, new_vote(1), memset(g_opt, 0, sizeof g_opt);
    enter_send();
    assert(g_sent == 3 && option(0) && option(1) && option(2) && option(3));
    assert(g_saw_raced == 1 && g_saw_dests == 1 && !memcmp(&r, &g_raced, sizeof r) && !memcmp(&d, &g_dests, sizeof d));
    assert(logged("the draw left an option empty (") && logged("drawn again, all four are there"));
    // a host of an earlier vote: last vote's courses still in the slots, which a slot the draw gives none would keep (and
    // look full): cleared first, so it is drawn again; a guest's slots are left as they were
    for (int i = 0; i < 4; i++) w32(g_opt[i] + 4, 99);
    g_sent = 0, enter_send();
    assert(g_sent == 3 && option(2) && option(2) != 99 && option(3) && option(3) != 99);
    for (int i = 0; i < 4; i++) w32(g_opt[i] + 4, 99);
    g_is_host = 0, g_sent = 0, enter_send(), g_is_host = 1;
    assert(!g_sent && option(0) == 99 && option(3) == 99);
    // also when the last race was on a road
    g_raced.items[(5 + 23) % 24] = 777;
    memset(g_opt, 0, sizeof g_opt), g_sent = 0, enter_send();
    assert(g_sent >= 2 && option(3));
    // three courses in all: it gives up after two more draws, the lists as they were
    list_set(&g_raced, 24, 5, v, 24), r = g_raced;
    g_courses = 3, memset(g_opt, 0, sizeof g_opt), g_sent = 0, enter_send();
    assert(g_sent == 3 && !option(3) && !memcmp(&r, &g_raced, sizeof r) && !memcmp(&d, &g_dests, sizeof d));
    assert(logged("drawn again, still not all four"));
    // a guest, or no session: the empty slots are nothing to mend
    g_is_host = 0, g_sent = 0, enter_send();
    g_is_host = 1, g_connected = 0, enter_send();
    assert(!g_sent);
    g_courses = COURSES, g_connected = 1;
}

static void slow(void) { plat_sleep_ms(COURSEVOTE_GRACE_MS + 100); }
static void held_frame(void) {   // the game's update is left out, the registers are as they came
    Cpu c;
    memset(&c, 0, sizeof c);
    w64(g_vote, host(g_vtv));
    c.x[0] = host(g_vote), c.sp = 0x5555, c.x[1] = 0x1234, c.pc = g_plugin ? FN_VOTE : g_vtv[A.vc_slot];
    uint64_t pc = c.pc;
    int before = g_votes;
    for (int i = 0; i < g_hooks; i++)
        if (g_hook[i].at == g_vtv[A.vc_slot]) g_hook[i].fn(&c);
    assert(g_votes == before && c.x[0] == host(g_vote) && c.x[1] == 0x1234 && c.sp == 0x5555 && c.pc == pc && !g_vote[A.vc_made]);
}

static void test_new_host(void) {
    lay_out();
    // the host from the start: nothing of the mod's, even in frames before its options arrive
    new_vote(1), memset(g_opt, 0, sizeof g_opt), enter_send();
    assert(g_sent == 1);
    vote_frame();
    assert(g_sent == 1 && g_vote[A.vc_made] == 1 && !got_all());
    // a guest whose options arrive: untouched, also when it is the host later
    new_vote(0), enter_send(), vote_frame(), vote_frame();
    for (int i = 0; i < 4; i++) w32(g_got[i] + 4, 20u + (uint32_t)i);
    g_is_host = 1, vote_frame();
    assert(!g_sent && g_vote[A.vc_made] == 1 && r32(g_got[0] + 4) == 20);
    // a guest that waited without options becomes the host: it draws, sends, and votes on them
    new_vote(0), memset(g_opt, 0, sizeof g_opt), enter_send(), vote_frame();
    for (int i = 0; i < 4; i++) plat_sleep_ms(COURSEVOTE_GRACE_MS / 4 + 25), vote_frame();
    assert(!g_sent && !g_vote[A.vc_made]);
    for (int i = 0; i < 4; i++) w32(g_opt[i], 7), w32(g_got[i] + 8, 99);
    g_is_host = 1, vote_frame();
    assert(g_sent == 1 && g_vote[A.vc_made] == 1 && got_all());
    for (int i = 0; i < 4; i++)
        assert(r32(g_got[i] + 4) == option(i) && r32(g_got[i]) == 7 && r32(g_got[i] + 8) == 99);   // 8 bytes of the 12
    assert(g_saw_raced == 24 && g_saw_dests == 7);   // as a normal draw of the host: the game's own lists
    assert(logged("became the host of a vote without options for 3 s: drew and sent 00000019"));
    vote_frame();
    assert(g_sent == 1);   // once
    // the host just before its first frame in the vote (its enter ran as a guest's): held for a moment, then the same.
    // One option missing is as good as none.
    new_vote(0), enter_send(), g_is_host = 1, w32(g_got[0] + 4, 20), w32(g_got[1] + 4, 21), w32(g_got[2] + 4, 22);
    held_frame();
    for (int i = 0; i < 3; i++) plat_sleep_ms(COURSEVOTE_GRACE_MS / 4), held_frame();
    assert(!g_sent);
    plat_sleep_ms(COURSEVOTE_GRACE_MS / 4 + 100), vote_frame();
    assert(g_sent == 1 && got_all() && g_vote[A.vc_made] == 1);
    // ... and when the old host's options arrive in that moment, or this game's own draw comes, they are taken
    new_vote(0), enter_send(), g_is_host = 1, held_frame();
    for (int i = 0; i < 4; i++) w32(g_got[i] + 4, 20u + (uint32_t)i);
    vote_frame();
    assert(!g_sent && g_vote[A.vc_made] == 1);
    new_vote(0), enter_send(), g_is_host = 1, held_frame(), enter_send(), vote_frame();
    assert(g_sent == 1 && g_vote[A.vc_made] == 1);
    // a vote that ended without options leaves nothing behind for the next one, where this game is the host
    new_vote(0), enter_send(), vote_frame(), slow(), new_vote(1), enter_send(), vote_frame();
    assert(g_sent == 1 && g_vote[A.vc_made] == 1);
    // a pause in the frames starts the moment again
    new_vote(0), enter_send(), vote_frame(), slow(), g_is_host = 1, held_frame();
    assert(!g_sent);
    // few courses left: more draws, as above
    uint32_t v[24];
    for (int i = 0; i < 24; i++) v[i] = 1u + (uint32_t)(i % 18);
    list_set(&g_raced, 24, 5, v, 24), dests_of(v + 17);
    new_vote(0), g_courses = 8, memset(g_opt, 0, sizeof g_opt), enter_send(), g_is_host = 1, held_frame();
    for (int i = 0; i < 3; i++) plat_sleep_ms(COURSEVOTE_GRACE_MS / 4), held_frame();
    plat_sleep_ms(COURSEVOTE_GRACE_MS / 4 + 100), vote_frame();
    assert(g_sent == 3 && got_all() && g_saw_raced == 1 && g_saw_dests == 1);
    g_courses = COURSES, lay_out();
    // out of the session, another class, a node that is gone: left alone
    new_vote(0), enter_send(), g_connected = 0, vote_frame();
    g_connected = 1, g_is_host = 1, run(g_vote, g_vtv2, A.vc_slot, 0x8888);
    assert(!g_sent);
    new_vote(0), enter_send(), w64(g_node, host(g_vt2)), g_is_host = 1, held_frame();
    for (int i = 0; i < 3; i++) plat_sleep_ms(COURSEVOTE_GRACE_MS / 4), held_frame();
    plat_sleep_ms(COURSEVOTE_GRACE_MS / 4 + 100), vote_frame();
    assert(!g_sent && logged("has no node to draw with"));
}

// ---- Random: while it is a copy of another option (1.8.0, 1.9.0) the host draws and sends again in SendVoteElection,
// up to COURSEVOTE_RANDOM_TRIES times; a guest does nothing, nor a new host in the vote itself
static void test_random(void) {
    uint8_t o[4][12];
    const uint8_t *opt[4] = {o[0], o[1], o[2], o[3]};
    memset(o, 0, sizeof o);
    for (int i = 0; i < 4; i++) w32(o[i] + 4, 10u + (uint32_t)i), w32(o[i] + 8, 10u + (uint32_t)i);
    assert(coursevote_random_copy(opt) == -1);   // a course of its own
    for (int i = 0; i < 3; i++) memcpy(o[3], o[i], 12), assert(coursevote_random_copy(opt) == i);
    w32(o[3] + 8, 99);   // the same course at +4, not the same 12 bytes: no copy
    assert(coursevote_random_copy(opt) == -1);
    memcpy(o[3], o[1], 12), w32(o[3], 1);   // another type
    assert(coursevote_random_copy(opt) == -1);
    memset(o[0], 0, 12), memset(o[3], 0, 12);   // empty: nothing to draw again for
    assert(coursevote_random_copy(opt) == -1);
    memcpy(o[3], o[1], 12), opt[0] = NULL;
    assert(coursevote_random_copy(opt) == 1);
    opt[3] = NULL;
    assert(coursevote_random_copy(opt) == -1 && coursevote_random_copy(NULL) == -1);

    lay_out();
    // three copies: drawn and sent again three times, the fourth draw has a Random of its own
    new_vote(1), g_copies = 3, g_copy_from = 1, draw(g_vt);
    assert(g_sent == 4 && !g_copies && option(1) == 26 && option(3) == 28 && g_saw_raced == 24);
    assert(logged("Random was option 2's course 0000001a: drawn again 3 time(s), Random of its own: 00000019 0000001a "
                  "0000001b 0000001c"));
    // a copy every time: it stops after COURSEVOTE_RANDOM_TRIES more
    new_vote(1), g_copies = 100, g_copy_from = 0, draw(g_vt);
    assert(g_sent == 1 + COURSEVOTE_RANDOM_TRIES && option(3) == option(0));
    assert(logged("drawn again 8 time(s), Random still a copy: 00000019"));
    // a guest: nothing drawn, nothing sent
    new_vote(0), g_copies = 5, draw(g_vt);
    assert(!g_sent && g_copies == 5);
    // a guest that waited without options becomes the host: the guests are in the vote already, so one draw, sent once,
    // and its Random as it is
    new_vote(0), g_copies = 2, g_copy_from = 2, memset(g_opt, 0, sizeof g_opt), enter_send(), vote_frame();
    for (int i = 0; i < 4; i++) plat_sleep_ms(COURSEVOTE_GRACE_MS / 4 + 25), vote_frame();
    g_is_host = 1, vote_frame();
    assert(g_sent == 1 && g_copies == 1 && got_all() && r32(g_got[3] + 4) == 27 && g_vote[A.vc_made] == 1);
    g_copies = 0;
}

int main(int argc, char **argv) {
    assert(argc > 2 && (!strcmp(argv[1], "host") || !strcmp(argv[1], "plugin")));
    g_plugin = !strcmp(argv[1], "plugin");
    test_lists();
    plat_set_home(argv[2]);   // where this run's mkwmp.log goes
    log_init();
    install();
    test_draw();
    test_first_draw();
    test_new_host();
    test_random();
    printf("course vote (%s): the lists, the guards, the draw, the empty options, the new host, Random and their log "
           "passed\n", argv[1]);
    return 0;
}
