// The current lobby and Report Abuse in the native UI (work package M6 of docs/native-ui/PHASE3-MOD-ONLINE.md):
// online/lobby.c, online/report.c and their pages (ui/page_lobby.c, ui/page_report.c) against the fake "ui" extension
// (fake_ui.h) and a fake seat server on 127.0.0.1 (tests/fake_seat.py: its address is the first argument, an empty
// folder the second).
//
//   python native/probe/build_plugin.py --test-ui        (also part of --test on Linux)
//
//   - the lobby: a port of the launcher's CurrentLobby tests (who is in it now, a rename within the session, "left",
//     another server, the caps of a roster, the cheat checks' flags once per rule and race, the report's text);
//   - the race history of 2.0.11 and older (online/races_cleanup.c): its files and empty folders go at start;
//   - the pages: Online > Current Lobby, a player, Report Abuse (send, the one that waits, withdraw, the server's
//     refusals), fed as rosterhook.c and achook.c feed them in native mode.
// Nothing here talks to a real server, and every file is under the folder given.
#undef NDEBUG
#include "../src/plat_http.h"
#include "fake_ui.h"

#include "../src/online/core.h"
#include "../src/online/friendsvc.h"
#include "../src/online/lobby.h"
#include "../src/online/datadir.h"
#include "../src/online/races_cleanup.h"
#include "../src/online/report.h"
#include "../src/plat.h"
#include "../src/ui/page_lobby.h"
#include "../src/ui/ui.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif
#define MIN 60000ll
#define HOUR (60 * MIN)
#define DOT " \xC2\xB7 "

static const char Ana[] = "0a1b2c3d-1111-5222-8333-444455556666";
static const char Cheat[] = "9f8e7d6c-aaaa-5bbb-8ccc-ddddeeeeffff";
static const char Rin[] = "77777777-2222-5333-8444-555566667777";

static char g_text[65536], g_root[600];
static const char *g_server;
static int64_t g_now;
static int64_t test_clock(void) { return g_now; }

static LobbyView LV;
static LobbyMember M;

#define HAS(needle)                                                                                    \
    do {                                                                                               \
        if (!strstr(g_text, (needle))) {                                                               \
            fprintf(stderr, "%s:%d: no\n%s\nin\n%s\n", __FILE__, __LINE__, (needle), g_text);           \
            assert(!"the text is not there");                                                          \
        }                                                                                              \
    } while (0)
#define EXPECT_TEXT(got, want)                                                                 \
    do {                                                                                       \
        if (strcmp((got), (want))) {                                                           \
            fprintf(stderr, "%s:%d: got\n%s\nwanted\n%s\n", __FILE__, __LINE__, (got), (want)); \
            assert(!"the text differs");                                                       \
        }                                                                                      \
    } while (0)
#define WAIT(cond)                                                                                       \
    do {                                                                                                 \
        uint64_t until_ = plat_ms() + 20000;                                                             \
        while (!(cond)) {                                                                                \
            if (plat_ms() > until_) {                                                                    \
                fprintf(stderr, "%s:%d: waited for %s\n%s\n", __FILE__, __LINE__, #cond, g_text);        \
                assert(!"waited too long");                                                              \
            }                                                                                            \
            plat_sleep_ms(2);                                                                            \
        }                                                                                                \
    } while (0)

#define APPLY(event, net, ...) \
    apply_((event), net, (LobbyRow[]){__VA_ARGS__}, (int)(sizeof((LobbyRow[]){__VA_ARGS__}) / sizeof(LobbyRow)))
static LobbyOutcome apply_(int event, const char *server, const LobbyRow *rows, int n) {
    LobbyOutcome o;
    lobby_apply(event, rows, n, server, &o);
    return o;
}
#define NX "other.example.net"
#define MK "mkw.example.net"
#define MK_CASE "MKW.example.NET"
static LobbyOutcome left(const char *server) { return apply_(LOBBY_EV_LEFT, server, NULL, 0); }
static const LobbyMember *member(const char *id) { return lobby_member(id, &M) ? &M : NULL; }

// ---- text, ids, times
static void test_text(void) {
    char out[80];
    int64_t t;
    assert(lobby_shown("  Ana \t", out, sizeof out) == 3 && !strcmp(out, "Ana"));
    assert(lobby_shown("A\xE2\x80\xAE" "B\nC\x7f", out, sizeof out) == 3 && !strcmp(out, "ABC"));   // U+202E, a line break, DEL
    assert(lobby_shown("a\xff" "b", out, sizeof out) == 3 && !strcmp(out, "a?b"));               // not UTF-8
    assert(lobby_shown("\xC3\xA9\xC3\xA9\xC3\xA9", out, 6) == 4 && !strcmp(out, "\xC3\xA9\xC3\xA9"));   // cut between characters
    assert(lobby_shown(NULL, out, sizeof out) == 0 && !out[0]);
    assert(lobby_uid_ok(Ana) && !lobby_uid_ok("") && !lobby_uid_ok("   ") && !lobby_uid_ok("a\nb") && !lobby_uid_ok("a\xff"));
    static char big[1100];
    memset(big, 'x', 1024);
    assert(lobby_uid_ok(big));
    big[1024] = 'x';
    assert(!lobby_uid_ok(big));
    assert(lobby_ci_equal("MKW.Example.net", "mkw.example.NET") && !lobby_ci_equal("a", "ab"));

    assert(lobby_time_parse("2026-11-27T12:00:00Z", &t) && t == 1795780800000ll);
    lobby_time_text(t, out);
    assert(!strcmp(out, "2026-11-27 12:00:00 UTC"));
    lobby_time_iso(t + 7, out);
    assert(!strcmp(out, "2026-11-27T12:00:00.007Z"));
    int64_t u;
    assert(lobby_time_parse("2026-11-27T12:00:00.0070000+00:00", &u) && u == t + 7);   // as the launcher's tests stamp
    assert(lobby_time_parse("2026-11-27T14:30:00+02:30", &u) && u == t);
    assert(lobby_time_parse("2026-11-27 12:00", &u) && u == t);
    assert(lobby_time_parse("2024-02-29T00:00:00Z", &u) && !lobby_time_parse("2026-02-29T00:00:00Z", &u));
    assert(!lobby_time_parse("x", &u) && !lobby_time_parse("", &u) && !lobby_time_parse("2026-13-01T00:00:00Z", &u) &&
           !lobby_time_parse("2026-11-27T12:00:00Zjunk", &u));
    snprintf(out, sizeof out, "a\xC3\xA9" "b");
    assert(lobby_cut_chars(out, 2) == 3 && !strcmp(out, "a\xC3\xA9"));
    printf("text: what is shown of a name, an id's rule, times in UTC\n");
}

// ---- the lobby (the launcher's LobbyAndInGameTests)
static void test_lobby(void) {
    lobby_end();
    assert(!left(NX).changed);                          // nothing to leave
    assert(!apply_(LOBBY_EV_CHANGE, NX, NULL, 0).changed);   // nobody with an id: no lobby yet
    lobby_view(&LV);
    assert(!LV.in_lobby && LV.n == 0);

    int64_t started = g_now;
    LobbyOutcome first = APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Cheat, "Turbo", 0});
    assert(first.changed && first.started && !first.ended && !first.match && first.members == 2);
    lobby_view(&LV);
    assert(LV.in_lobby && !strcmp(LV.server, "other.example.net") && LV.n == 2);
    assert(!strcmp(LV.members[0].id, "p1") && !strcmp(LV.members[0].uid, Ana) && !strcmp(LV.members[0].name, "Ana") &&
           LV.members[0].local && !lobby_renamed(&LV.members[0]));
    assert(!strcmp(LV.members[1].id, "p2") && !strcmp(LV.members[1].uid, Cheat) && !strcmp(LV.members[1].name, "Turbo") &&
           !LV.members[1].local && !lobby_renamed(&LV.members[1]));

    // the same roster again changes nothing; a match is said, and Rin joins
    uint32_t rev = lobby_rev();
    assert(!APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Cheat, "Turbo", 0}).changed && lobby_rev() == rev);
    g_now += 3 * MIN;
    LobbyOutcome match = APPLY(LOBBY_EV_MATCH, NX, {Ana, "Ana", 1}, {Cheat, "Turbo", 0}, {Rin, "Rin", 0});
    assert(match.changed && !match.started && match.match && match.members == 3 && match.n_renames == 0 && lobby_rev() == rev + 1);

    // the same Player ID under another name: flagged, with both names, oldest first, and when each was first seen
    g_now += 5 * MIN;
    LobbyOutcome renamed = APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Cheat, "xX_Drift_Xx", 0}, {Rin, "Rin", 0});
    assert(renamed.changed && renamed.n_renames == 1 && !strcmp(renamed.renames[0].before, "Turbo") &&
           !strcmp(renamed.renames[0].now, "xX_Drift_Xx"));
    const LobbyMember *cheat = member("p2");
    assert(cheat && !strcmp(cheat->uid, Cheat) && !strcmp(cheat->name, "xX_Drift_Xx") && lobby_renamed(cheat) && cheat->n_names == 2);
    assert(!strcmp(cheat->names[0].name, "Turbo") && cheat->names[0].first == started &&
           !strcmp(cheat->names[1].name, "xX_Drift_Xx") && cheat->names[1].first == started + 8 * MIN);
    assert(!lobby_renamed(member("p1")) && !lobby_renamed(member("p3")));

    // they leave the lobby: gone from it. They come back under a third name: the same handle, still flagged
    APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Rin, "Rin", 0});
    assert(!member("p2"));
    lobby_view(&LV);
    assert(LV.n == 2);
    LobbyOutcome back = APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Rin, "Rin", 0}, {Cheat, "NotTurbo", 0});
    assert(back.n_renames == 1 && !strcmp(back.renames[0].before, "xX_Drift_Xx") && !strcmp(back.renames[0].now, "NotTurbo"));
    cheat = member("p2");
    assert(cheat && cheat->n_names == 3 && !strcmp(cheat->names[2].name, "NotTurbo"));
    // back to a name already seen: no new name, still flagged
    assert(APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Rin, "Rin", 0}, {Cheat, "Turbo", 0}).n_renames == 0);
    cheat = member("p2");
    assert(!strcmp(cheat->name, "Turbo") && cheat->n_names == 3);

    // a game that shows no name: listed, not a rename; said twice in one roster: once; this console's player first
    APPLY(LOBBY_EV_CHANGE, NX, {Rin, "", 0}, {Rin, "Rin", 0}, {Ana, "Ana", 1});
    lobby_view(&LV);
    assert(LV.n == 2 && !strcmp(LV.members[0].uid, Ana) && LV.members[0].local && !strcmp(LV.members[1].uid, Rin) &&
           !LV.members[1].name[0] && !lobby_renamed(&LV.members[1]));
    assert(lobby_known() == 3);

    // ---- "left" clears the lobby and every name of the session
    lobby_end();
    APPLY(LOBBY_EV_CHANGE, MK, {Ana, "Ana", 1}, {Cheat, "Turbo", 0});
    APPLY(LOBBY_EV_CHANGE, MK, {Ana, "Ana", 1}, {Cheat, "xX_Drift_Xx", 0});
    assert(lobby_renamed(member("p2")));
    LobbyOutcome gone = left(MK);
    assert(gone.changed && gone.ended && gone.members == 0);
    lobby_view(&LV);
    assert(!LV.in_lobby && LV.n == 0 && !LV.server[0] && lobby_known() == 0);
    assert(!left(MK).changed);   // already out
    // the next online session starts clean: the old names are forgotten, the handles start again
    assert(APPLY(LOBBY_EV_CHANGE, MK, {Ana, "Ana", 1}, {Cheat, "xX_Drift_Xx", 0}).started);
    const LobbyMember *again = member("p2");
    assert(again && !strcmp(again->uid, Cheat) && !lobby_renamed(again) && again->n_names == 1);
    // another network is another session too; a server spelled in another case is not; the end clears as "left" does
    assert(!APPLY(LOBBY_EV_CHANGE, MK_CASE, {Ana, "Ana", 1}, {Cheat, "xX_Drift_Xx", 0}).changed);
    LobbyOutcome moved = APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Cheat, "Other", 0});
    lobby_view(&LV);
    assert(moved.started && moved.ended && moved.n_renames == 0 && !strcmp(LV.server, NX) && !lobby_renamed(member("p2")));
    assert(lobby_end() && !lobby_end());
    lobby_view(&LV);
    assert(LV.n == 0 && !LV.in_lobby);

    // ---- a roster's caps: 32 members, an id of 1024 bytes, a name of 64; rows without an id are dropped
    static char uids[40][8], long_uid[1100], long_name[200];
    LobbyRow rows[40];
    for (int i = 0; i < 40; i++) {
        snprintf(uids[i], sizeof uids[i], "u%02d", i);
        rows[i] = (LobbyRow){uids[i], "N", i == 39};
    }
    LobbyOutcome many;
    lobby_apply(LOBBY_EV_CHANGE, rows, 40, NX, &many);
    lobby_view(&LV);
    assert(many.members == 32 && LV.n == 32 && !LV.members[0].local && !strcmp(LV.members[31].id, "p32"));   // the 40th was not read
    lobby_end();
    memset(long_uid, 'u', 1025);
    memset(long_name, 'n', 100);
    LobbyOutcome odd = APPLY(LOBBY_EV_CHANGE, NX, {long_uid, "TooLong", 0}, {"", "NoId", 0}, {NULL, "NoId", 0}, {"a\tb", "Tab", 0},
                             {"ok", long_name, 0}, {"\xff\xfe", "Bytes", 0});
    lobby_view(&LV);
    assert(odd.dropped == 4 && odd.members == 2 && LV.n == 2 && strlen(LV.members[0].name) == 64 && !strcmp(LV.members[1].uid, "??"));
    lobby_end();
    printf("lobby: who is in it now, a rename within the session, left, another network, the caps of a roster\n");
}

static void test_flags(void) {
    lobby_end();
    assert(lobby_time_parse("2026-11-27T12:00:00Z", &g_now));
    APPLY(LOBBY_EV_CHANGE, MK, {Ana, "Ana", 1}, {Cheat, "Turbo", 0});
    LobbyFlagIn f = {.uid = Cheat, .rule = "I3", .detail = "4 Lightning within 90 s; the game allows 3", .race = "7_1_0_12_ab",
                     .high = 1, .item = LOBBY_ITEM_LIGHTNING, .count = 4, .limit = 3, .seconds = 90};
    uint32_t rev = lobby_rev();
    assert(lobby_flag(&f, &M) && M.n_flags == 1 && lobby_flagged(&M) && !strcmp(M.flags[0].rule, "I3") && M.flags[0].at == g_now &&
           M.flags[0].count == 4 && lobby_rev() == rev + 1);
    assert(!lobby_flag(&f, &M));                       // once per rule, level and race
    f.race = "7_2_0_12_ab";
    assert(lobby_flag(&f, NULL));                      // the next race: again
    f.high = 0, f.rule = "S2", f.detail = "fast\n";
    assert(lobby_flag(&f, &M) && M.n_flags == 3 && !M.flags[2].high && !strcmp(M.flags[2].detail, "fast"));
    assert(lobby_flags_shown(&M, 0) == 2 && lobby_flags_shown(&M, 1) == 3);
    f.uid = Ana;
    assert(!lobby_flag(&f, NULL));                     // this console's player
    f.uid = Rin;
    assert(!lobby_flag(&f, NULL));                     // nobody of the lobby
    f.uid = Cheat, f.rule = "X1";
    assert(!lobby_flag(&f, NULL));                     // no rule of the checks
    f.rule = "I33";
    assert(!lobby_flag(&f, NULL));
    // the flags stay with the id while the session lasts, and are in the report a player copies
    APPLY(LOBBY_EV_CHANGE, MK, {Ana, "Ana", 1});
    APPLY(LOBBY_EV_CHANGE, MK, {Ana, "Ana", 1}, {Cheat, "Turbo", 0});
    assert(member("p2") && M.n_flags == 3);
    lobby_view(&LV);
    lobby_report_text(&LV, &M, "1.7.0", g_now, g_text, sizeof g_text);
    HAS("Flagged by the MKWRecompMP mod's cheat checks in this online session (2):\n- 2026-11-27 12:00:00 UTC: 4 Lightning within 90 s; "
        "the game allows 3 (rule I3)\n");
    assert(!strstr(g_text, "fast"));                   // a LOW flag is not in it
    lobby_report_brief(&M, 500, g_text, sizeof g_text);
    HAS(". Cheat checks: 4 Lightning within 90 s; the game allows 3; 4 Lightning within 90 s; the game allows 3");
    lobby_end();
    printf("flags: once per rule, level and race, never this console's player, kept for the session, in the report\n");
}

static void test_lobby_report(void) {
    lobby_end();
    assert(lobby_time_parse("2026-11-27T12:00:00Z", &g_now));
    APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Cheat, "Turbo", 0});
    g_now += 2 * MIN;
    APPLY(LOBBY_EV_CHANGE, NX, {Ana, "Ana", 1}, {Cheat, "xX_Drift_Xx", 0});
    lobby_view(&LV);
    assert(member("p2"));
    char want[600];
    lobby_report_text(&LV, &M, "1.7.0", g_now, g_text, sizeof g_text);
    snprintf(want, sizeof want, "Player ID: %s\n", Cheat);
    HAS(want);
    HAS("Name shown now: \"xX_Drift_Xx\"\n");
    HAS("Network: MKWRecompMP server other.example.net\n");
    HAS("Mod: MKWRecompMP 1.7.0\n");
    HAS("in this online session (2):\n- \"Turbo\": first seen 2026-11-27 12:00:00 UTC\n- \"xX_Drift_Xx\": first seen 2026-11-27 12:02:00 UTC\n");
    assert(!strstr(g_text, Ana));   // nobody else is in it
    snprintf(want, sizeof want, "Player ID %s. Names used: Turbo, xX_Drift_Xx", Cheat);
    lobby_report_brief(&M, 500, g_text, sizeof g_text);
    EXPECT_TEXT(g_text, want);
    assert(lobby_report_brief(&M, 20, g_text, sizeof g_text) == 20);
    char network[300];
    lobby_network_text("mkw.example.net", network, sizeof network);
    assert(!strcmp(network, "MKWRecompMP server mkw.example.net"));
    lobby_end();
    g_now -= 2 * MIN;
    printf("report (lobby): the id, the names of this session and the network\n");
}

// ---- the race history of 2.0.11 and older: deleted at start (online/races_cleanup.h)
static int file_there(const char *path) {
    char byte[1];
    return plat_read_file(path, byte, 0) >= 0;
}
static int folder_there(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}
static void put_file(const char *dir, const char *name) {
    char path[1000];
    snprintf(path, sizeof path, "%s" SEP "%s", dir, name);
    assert(plat_mkdirs(dir) && plat_write_private(path, "{\"v\":2,\"races\":[]}", 19));
}

static void test_cleanup(void) {
    char data[700], runtime[700], own[800], other[800], path[900];
    snprintf(data, sizeof data, "%s" SEP "cleanup-data", g_root);
    snprintf(runtime, sizeof runtime, "%s" SEP "cleanup-runtime", g_root);
    snprintf(own, sizeof own, "%s" SEP "races", data);
    snprintf(other, sizeof other, "%s" SEP "races", runtime);
    mkwmp_data_dir_set(data);
    assert(races_cleanup_now(NULL) == 0 && races_cleanup_now(runtime) == 0);   // nothing there: nothing done
    // the mod's data folder (with what a write left) and the runtime's folder for the mod's files
    put_file(own, "races.json");
    put_file(own, "races.json.tmp");
    put_file(other, "races.json");
    assert(races_cleanup_now(runtime) == 3 && !folder_there(own) && !folder_there(other));
    assert(folder_there(data) && races_cleanup_now(runtime) == 0);
    // a races folder that holds anything else stays, with that file; the runtime's folder named as the data folder
    // is cleaned once
    put_file(own, "races.json");
    put_file(own, "notes.txt");
    assert(races_cleanup_now(data) == 1 && folder_there(own));
    snprintf(path, sizeof path, "%s" SEP "notes.txt", own);
    assert(file_there(path));
    snprintf(path, sizeof path, "%s" SEP "races.json", own);
    assert(!file_there(path));
    mkwmp_data_dir_set(g_root);
    printf("cleanup: the old race history's files and empty folders go, nothing else\n");
}

// ---- the pages
static int build(uint32_t kind, const char *id, int opened) { return fake_ui_build(kind, id, opened, g_text, sizeof g_text); }
#define LOBBY(opened) build(MKW_UI_NAV_ITEM, "online/lobby", (opened))
#define PAGE(id, opened) build(MKW_UI_PAGE, (id), (opened))
static int account_read(void) {
    OnlineSnapshot s;
    online_core_snapshot(&s);
    return s.account_read;
}
static int has_toast(const char *line) {
    static char text[32768];
    fake_ui_dump(text, sizeof text);
    return strstr(text, line) != NULL;
}
static const ReportView *report(void) {
    static ReportView v;
    report_view(&v);
    return &v;
}

static Roster R;
static void roster(int event, const char *key, const LobbyRow *rows, int n) {
    R.count = n;
    for (int i = 0; i < n; i++) {
        memset(&R.rows[i], 0, sizeof R.rows[i]);
        R.rows[i].ussid = (uint32_t)(i + 1), R.rows[i].local = (uint8_t)rows[i].local;
        snprintf(R.rows[i].uid, sizeof R.rows[i].uid, "%s", rows[i].uid);
        snprintf(R.rows[i].name, sizeof R.rows[i].name, "%s", rows[i].name);
    }
    mkwmp_lobby_roster(event, key, &R);
}
#define ROSTER(event, key, ...) roster((event), (key), (LobbyRow[]){__VA_ARGS__}, (int)(sizeof((LobbyRow[]){__VA_ARGS__}) / sizeof(LobbyRow)))

static void test_pages(void) {
    char want[4096], host[64];
    snprintf(host, sizeof host, "%s", g_server + 7);
    lobby_end();
    lobby_set_clock(NULL);   // the pages run on the system's clock
    // a race history an older version left in the mod's data folder: gone at start, on the core's worker
    char races_dir[700], races_file[800];
    snprintf(races_dir, sizeof races_dir, "%s" SEP "races", g_root);
    snprintf(races_file, sizeof races_file, "%s" SEP "races.json", races_dir);
    put_file(races_dir, "races.json");

    // ---- the default server, no gamertag: the lobby's entry names the server, nothing to report to
    fake_ui_reset(MKW_UI_HOST_GAME, NULL);
    assert(mkwmp_ui_start(fake_ui_api(), "1.7.0-test"));
    assert(fake_ui_has(MKW_UI_NAV_ITEM, "online/lobby") && !fake_ui_has(MKW_UI_NAV_ITEM, "online/races") && fake_ui_has(MKW_UI_PAGE, "player") &&
           !fake_ui_has(MKW_UI_PAGE, "race") && fake_ui_has(MKW_UI_PAGE, "report") && fake_ui_refusals() == 0);
    WAIT(!file_there(races_file) && !folder_there(races_dir));
    WAIT(account_read());
    assert(LOBBY(1) == 2);
    EXPECT_TEXT(g_text, "section \"Current Lobby\"\n"
                        "text dim \"You're not in an online lobby. While you play online, the players in your lobby are listed here.\"\n");
    PAGE("report", 1);
    HAS("text warn \"Register your gamertag and accept the server's privacy policy to report a player");
    PAGE("player", 1);
    HAS("section \"Player\"\n");
    // a lobby there: named as the server's, and nobody can be reported to its host without a gamertag
    ROSTER(ROSTER_EV_CHANGE, "", {Ana, "Ana", 1}, {Cheat, "Turbo", 0});
    LOBBY(0);
    HAS("text dim \"MKWRecompMP server" DOT);
    HAS("\"\nsection \"PLAYERS" DOT "2\"\n");
    assert(!strstr(g_text, "lb.report"));
    lobby_view(&LV);
    assert(LV.server[0] && !mkwmp_can_report_to_host(LV.server, "Turbo", 0));
    fake_ui_press("lb.p2");
    LOBBY(0);
    assert(!strcmp(fake_ui_opened(), "player"));
    PAGE("player", 1);
    HAS("section \"Turbo\"\n");
    assert(!strstr(g_text, "pl.report"));
    // Copy Report where there is a clipboard (the runtime's, or Windows' own); it is never pressed here: a test must
    // not write the clipboard of whoever runs it
    const MkwUiApi *table = fake_ui_api();
    if (strstr(g_text, "row_action pl.copy \"Copy Report\"\n")) {
#ifndef _WIN32
        assert(MKW_UI_HAS(table, MkwUiApi, clipboard_set) && table->clipboard_set);
#endif
    } else {
        HAS("text dim \"A report to copy needs the clipboard");
        assert(!(MKW_UI_HAS(table, MkwUiApi, clipboard_set) && table->clipboard_set));
    }
    ROSTER(ROSTER_EV_LEFT, "", {Ana, "", 0});
    PAGE("player", 0);
    HAS("section \"Turbo\"\ntext warn \"This player is no longer in your lobby.\"\n");
    assert(fake_ui_close() == 1 && online_core_threads() == 0);

    // ---- an MKWMP server, signed up: Luz, on the fake server
    fake_ui_reset(MKW_UI_HOST_GAME, NULL);
    fake_ui_setting("play_on", "mkwmp");
    fake_ui_setting("server", g_server);
    fake_ui_setting("pin_name", "Luz");
    fake_ui_setting("pin", "333333");
    fake_ui_setting("consent18", "1");
    {   // as the server has it
        char url[160], out[64];
        snprintf(url, sizeof url, "%s/test/v1/config", g_server);
        assert(plat_http("POST", url, NULL, "{\"accept\":[\"Luz\"]}", out, sizeof out, 5000).status == 204);
    }
    assert(mkwmp_ui_start(fake_ui_api(), "1.7.0-test"));
    WAIT(account_read());
    char base[256], token[160];
    WAIT(friendsvc_presence(base, sizeof base, token, sizeof token));
    assert(LOBBY(1) == 3);
    HAS("row_action lb.report \"Report Abuse\"\n");

    // the game tells its lobby (rosterhook.c's sink): this console's player first
    uint32_t inv = fake_ui_invalidations();
    ROSTER(ROSTER_EV_CHANGE, "", {Cheat, "Rafa", 0}, {Ana, "Luz", 1}, {Rin, "", 0});
    assert(fake_ui_invalidations() > inv);
    snprintf(want, sizeof want,
             "section \"Current Lobby\"\ntext dim \"MKWRecompMP server" DOT "%s\"\nsection \"PLAYERS" DOT "3\"\nlist_begin lb.list\n"
             "list_item lb.p2 \"Luz\" \"You\" icon=avatar\nlist_item lb.p1 \"Rafa\" \"\" icon=avatar\nlist_item lb.p3 \"(no name)\" \"\" icon=avatar\n"
             "list_end\nrow_action lb.report \"Report Abuse\"\n", host);
    LOBBY(0);
    EXPECT_TEXT(g_text, want);
    assert(fake_ui_count(MKW_UI_TOAST) == 0);
    // a rename is said at once, and the row says it
    ROSTER(ROSTER_EV_CHANGE, "", {Cheat, "Turbo", 0}, {Ana, "Luz", 1}, {Rin, "", 0});
    assert(has_toast("warn \"Rafa changed their name\" \"Now Turbo, with the same Player ID. Open Current Lobby to report it.\"\n"));
    LOBBY(0);
    HAS("list_item lb.p1 \"Turbo\" \"Used 2 names" DOT "Rafa" DOT "Turbo\" icon=avatar\n");
    // the cheat checks flag them (achook.c's sink): a toast with the player and the reason, the row, the page
    AcFlagOut flag = {.uid = Cheat, .name = "Turbo", .rule = "I3", .high = 1, .item = LOBBY_ITEM_LIGHTNING, .item_name = "Lightning",
                      .count = 4, .limit = 3, .seconds = 90, .detail = "4 Lightning within 90 s; the game allows 3", .race = "7_1_0_12_ab"};
    mkwmp_lobby_flag(&flag);
    assert(has_toast("warn \"Turbo\" \"Suspicious behavior: Used 4 Lightning within 90 seconds; the game allows 3.\"\n"));
    int toasts = fake_ui_count(MKW_UI_TOAST);
    mkwmp_lobby_flag(&flag);                           // said already in that race
    flag.uid = Ana;
    mkwmp_lobby_flag(&flag);                           // this console's player
    flag.uid = Cheat, flag.rule = "S2", flag.high = 0, flag.seconds = 0, flag.count = 180;
    mkwmp_lobby_flag(&flag);                           // LOW: kept, not said (no Debug mode)
    assert(fake_ui_count(MKW_UI_TOAST) == toasts);
    LOBBY(0);
    HAS("list_item lb.p1 \"Turbo\" \"Suspicious behavior\" icon=avatar\n");
    assert(!strstr(fake_ui_last_log(), Cheat) && !strstr(fake_ui_last_log(), "Turbo"));   // the log: rules and counts

    // ---- a player of the lobby
    fake_ui_press("lb.p1");
    LOBBY(0);
    assert(!strcmp(fake_ui_opened(), "player"));
    PAGE("player", 1);
    HAS("section \"Turbo\"\ntext warn \"The cheat checks flagged this player in this online session:\"\n"
        "text warn \"Used 4 Lightning within 90 seconds; the game allows 3.\"\n"
        "text warn \"This player used 2 different names with the same Player ID.\"\n");
    snprintf(want, sizeof want, "row_action pl.id \"Player ID\" \"%s\"\nsection \"NAMES" DOT "2\"\nlist_begin pl.names \"(no name)\"\n"
             "list_item pl.n0 \"Rafa\" \"First seen ", Cheat);
    HAS(want);
    HAS("list_item pl.n1 \"Turbo\" \"First seen ");
    // Report to the Server's Host: a name the server can know, someone else, met on this very server
    HAS("button pl.report \"Report to the Server's Host\" primary\n");
    lobby_view(&LV);
    assert(!strcmp(LV.server, host));
    assert(mkwmp_can_report_to_host(host, "Rafa", 0) && !mkwmp_can_report_to_host(host, "Rafa", 1) &&
           !mkwmp_can_report_to_host("other.example", "Rafa", 0) && !mkwmp_can_report_to_host(host, "luz", 0) &&
           !mkwmp_can_report_to_host(host, "no name", 0) && !mkwmp_can_report_to_host(host, "", 0));
    // this console's own player: no report of any kind
    fake_ui_press("lb.p2");
    LOBBY(0);
    PAGE("player", 1);
    HAS("section \"Luz\"\ntext dim \"You\"\n");
    assert(!strstr(g_text, "pl.report") && !strstr(g_text, "pl.copy"));
    printf("pages: the lobby as the game tells it, a rename and a flag said at once, a player\n");

    // ---- Report Abuse, opened from the player: the name and, as the details, the id and the names
    fake_ui_press("lb.p1");
    LOBBY(0);
    PAGE("player", 1);
    fake_ui_press("pl.report");
    PAGE("player", 0);
    assert(!strcmp(fake_ui_opened(), "report"));
    PAGE("report", 1);
    WAIT((PAGE("report", 0), report()->loaded == 1 && !report()->busy));
    PAGE("report", 0);
    snprintf(want, sizeof want, "section \"Report Abuse\"\ntext dim \"The report goes to the host of %s.\"\n"
             "row_text rp.name \"Player\" \"Turbo\" cap=17 flags=0 hint=\"Their gamertag\"\n"
             "row_choice rp.reason \"What Happened\" 0 [Harassment or bullying|Hate speech or slurs|Sexual content|Threats or doxxing|"
             "Loud noise, music or spam|Something else]\n"
             "row_text rp.details \"Details\" \"Player ID %s. Names used: Rafa, Turbo. Cheat checks: 4 Lightning within 90 s; the game allows 3\" "
             "cap=256 flags=0 hint=\"Optional: when, in which lobby, what was said\"\n"
             "row_text rp.more \"More Details\" \"\" cap=256 flags=0 hint=\"Optional: up to 500 characters in all\"\n"
             "button rp.send \"Send Report\" primary\n"
             "text dim \"The server's host reviews reports. Filing false reports can get you blocked.\"\n", host, Cheat);
    EXPECT_TEXT(g_text, want);
    // nobody has that name on the server: its refusal in the page's words, the form as it was left
    fake_ui_press("rp.send");
    PAGE("report", 0);
    WAIT((PAGE("report", 0), !report()->busy && report()->note));
    PAGE("report", 0);
    HAS("text error \"Nobody has that gamertag on this server.\"\n");
    assert(report()->note == REPORT_E_UNKNOWN && !report()->has_open);
    // the page's own rules: a gamertag, and not one's own
    fake_ui_value_text("rp.name", "l u z");
    fake_ui_press("rp.send");
    PAGE("report", 0);
    PAGE("report", 0);
    HAS("row_text rp.name \"Player\" \"luz\"");
    HAS("text error \"That is your own gamertag.\"\n");
    fake_ui_value_text("rp.name", "x");
    fake_ui_press("rp.send");
    PAGE("report", 0);
    PAGE("report", 0);
    HAS("text error \"A gamertag is 3-16 letters, digits, - or _ (no spaces).\"\n");
    // sent: the one report that waits, shown with its reason
    fake_ui_value_text("rp.name", "Rafa");
    fake_ui_value_int("rp.reason", 1);
    fake_ui_value_text("rp.details", "said things");
    fake_ui_value_text("rp.more", "in the lobby");
    fake_ui_press("rp.send");
    PAGE("report", 0);
    WAIT((PAGE("report", 0), report()->has_open && !report()->busy));
    PAGE("report", 0);
    EXPECT_TEXT(g_text, "section \"Report Abuse\"\n"
                        "card rp.open \"A report is waiting\" \"Your report about Rafa (Hate speech or slurs) is waiting for the host's review.\" icon=shield info\n"
                        "text dim \"You can have one report waiting at a time.\"\nbutton rp.withdraw \"Withdraw\" danger\n"
                        "text ok \"Report about Rafa sent. The server's host will review it.\"\n");
    assert(!strcmp(report()->open.reported, "Rafa") && !strcmp(report()->open.reason, "hate"));
    LOBBY(0);
    HAS("row_action lb.report \"Report Abuse\" \"1 waiting\"\n");
    // the page again, later: asked of the server again, still there; a second report is the server's to refuse
    fake_ui_press("lb.report");
    LOBBY(0);
    assert(!strcmp(fake_ui_opened(), "report"));
    PAGE("report", 1);
    WAIT((PAGE("report", 0), !report()->busy));
    HAS("card rp.open ");
    assert(!strstr(g_text, "text ok"));
    WAIT(report_send("Rafa", "other", "", NULL));
    WAIT(!report()->busy);
    assert(report()->note == REPORT_E_ACTIVE && report()->has_open);
    assert(!report_send("Rafa", "rude", "", NULL) && !report_send("R a", "other", "", NULL));
    // withdrawn: the form again
    fake_ui_press("rp.withdraw");
    PAGE("report", 0);
    WAIT((PAGE("report", 0), !report()->has_open && !report()->busy));
    PAGE("report", 0);
    HAS("row_text rp.name \"Player\" \"\" cap=17");
    HAS("text ok \"Report withdrawn.\"\n");
    LOBBY(0);
    HAS("row_action lb.report \"Report Abuse\"\n");
    printf("pages: Report Abuse filled in from a player, the server's refusals, the report that waits, withdrawn\n");

    // ---- a match starts: the lobby says who races, and nothing of it is written anywhere
    ROSTER(ROSTER_EV_MATCH, "7_1_0_12_ab", {Cheat, "Turbo", 0}, {Ana, "Luz", 1}, {Rin, "", 0});
    LOBBY(0);
    HAS("section \"PLAYERS" DOT "3\"\n");
    HAS("list_item lb.p1 \"Turbo\" \"Suspicious behavior\" icon=avatar\n");
    assert(!folder_there(races_dir));
    assert(!strstr(fake_ui_last_log(), "Turbo") && !strstr(fake_ui_last_log(), Cheat));
    // the player leaves online: the lobby is forgotten
    ROSTER(ROSTER_EV_LEFT, "", {Ana, "", 0});
    LOBBY(0);
    HAS("text dim \"You're not in an online lobby.");
    assert(lobby_known() == 0);
    assert(fake_ui_close() == 1 && friendsvc_threads() == 0 && online_core_threads() == 0);
    mkwmp_lobby_roster(ROSTER_EV_LEFT, "", NULL);   // told after the close: nothing breaks
    printf("pages: a match changes only the lobby, nothing is kept\n");
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc != 3 || strncmp(argv[1], "http://127.0.0.1:", 17)) {
        fprintf(stderr, "usage: test_lobby http://127.0.0.1:<port of tests/fake_seat.py> <an empty folder>\n");
        return 2;
    }
    g_server = argv[1];
    snprintf(g_root, sizeof g_root, "%s", argv[2]);
    mkwmp_data_dir_set(argv[2]);   // never the user's own files
    friendsvc_set_pace(20, 100);
    assert(lobby_time_parse("2026-11-27T12:00:00Z", &g_now));
    lobby_set_clock(test_clock);
    test_text();
    test_lobby();
    test_flags();
    test_lobby_report();
    test_cleanup();
    test_pages();
    printf("test_lobby: OK\n");
    return 0;
}
