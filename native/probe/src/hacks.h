// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// No online play with mkw-recomp's cheating hacks (the user's rule, 2026-11-28). Only what can be used to cheat counts:
// Turbo, Freeze keys, a fixed seed ("Same randomness every time"), an input script, a logic rate other than 60. Unlock
// everything, Skip movies, Straight to stay allowed. Classic GP and Classic VS are turned off online (below).
//
// Every runtime: the settings are read with the runtime's cfg_get (g_rt) when the player goes online, then about once a
// second while online. Plugin API 6 also has hacks_lock: locked while online, the runtime neutralises the live hacks
// itself and tells which ones it could not (the boot-only ones); only those count then. A hack that counts refuses
// going online (the probe stays dormant: the game sees no network) or ends the online session; the refusal is logged
// ("hacks: <keys> on: online refused") and shown as a toast where the in-game toasts are drawn.
#ifndef MKWMP_HACKS_H
#define MKWMP_HACKS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The bits of MkwPluginApi.hacks_lock's mask (mkw_plugin.h: MKW_HACK_*) the mod counts as cheating.
enum {
    HACK_TURBO = 1,
    HACK_FREEZE = 2,
    HACK_INPUT_SCRIPT = 4,
    HACK_SEED = 8,
    HACK_LOGIC_HZ = 32,
    HACKS_BLOCKING = HACK_TURBO | HACK_FREEZE | HACK_INPUT_SCRIPT | HACK_SEED | HACK_LOGIC_HZ,
    // Plugin API 7: a mod's exefs code (.ips, .pchtxt) was built into the game. Not blocking: logged once when going
    // online, for a report (a 30 FPS patch changes how the game paces itself).
    HACK_CODE_MODS = 512,
};

// ---- the parsing (pure)
// The runtime's cfg-bool: "0", "off", "false", "no" (any case) and empty are false; "1", "on", "true", "yes" true; another
// integer is true when it is not 0; anything else false.
int hacks_cfg_bool(const char *value);
// The cheating hacks that are on in these settings (get: an MKW_* key's value, NULL when unset).
unsigned hacks_scan(const char *(*get)(const char *key));
// "Turbo, Freeze keys" (plain words); "MKW_TURBO MKW_FREEZE_KEYS" when keys is set. The length written.
size_t hacks_describe(unsigned mask, int keys, char *out, size_t cap);
// Whether going online (or staying online) is refused. scanned: hacks_scan's mask; locked: 1 when hacks_lock answered,
// with its mask in lock_mask (then only what the runtime could not neutralise counts). The blocking mask (0: allowed).
unsigned hacks_decide(unsigned scanned, int locked, int lock_mask);

// ---- the runtime (backend_plugin.c sets what it has; the winmm build has neither: settings only, no toast)
// lock: MkwPluginApi.hacks_lock (plugin API 6), or NULL. toast: shows a warning toast in the game, or NULL.
void hacks_set_runtime(int (*lock)(int locked), void (*toast)(const char *title, const char *body));
// Native mode (the mod's pages drawn by the runtime, whose own overlay has Settings > Hacks; no launcher strips the
// settings): native 1 makes the refusal say where the player turns the hacks off. report (may be NULL) is told the
// blocking mask at every refusal that differs from the last one, and 0 when going online is allowed again: the Online
// tab's card. Both off by default.
void hacks_set_native(int native, void (*report)(unsigned mask));
// The refusal's words for a mask, as the toast says them ("Turbo is on: online play is off while..."): the launcher's
// way out, or with native the runtime's Settings > Hacks (and a new start of the game for the seed and the logic
// rate, which only apply then). The length written; 0 for no mask. Pure.
size_t hacks_refusal_text(unsigned mask, int native, char *out, size_t cap);
// What would refuse going online now, read from the settings without locking anything: every cheating hack that is
// on; with hacks_lock only the ones the runtime cannot make inert while the game runs (the seed, the logic rate).
unsigned hacks_preview(void);

// The player goes online: locks the runtime's hacks (API 6), then decides. 0: go online; else the blocking mask (the
// lock is released, the refusal logged and shown). Any thread.
unsigned hacks_going_online(void);
// While online, about once a second: the same decision again (nothing is logged while it stays allowed). Non-zero: the
// online session must end (logged and shown once per refusal).
unsigned hacks_watch(void);
// The player left online (or was made to): the runtime's hacks are unlocked.
void hacks_offline(void);

// ---- Classic Grand Prix and Classic VS (MKW_CLASSIC_GP, MKW_CLASSIC_VS). They change which course a race after the
// first is on (the course itself, not the road to it): two players who differ would load different races. Both were
// forced on from 2.0.8 to 2.0.14 (the user's rule, 2026-12-14) and off from 2.0.15 to 2.0.18 (2026-12-16): with only
// courses the game's rule against recent courses left too few of its 30, and lobbies repeated the same ones; with only
// roads nearly every race was an intermission.
// From 2.0.21 (the user's decision, 2026-12-23) both are off online again: the game's own intermissions, and the vote's
// Random a course of its own for 3 laps (coursevote.h). The mixed rule below stays for a test (MKWMP_MIXED_CLASSIC=1,
// npln.c), where every player of the lobby must set it.
// From 2.0.19 to 2.0.20 (the user's decision, 2026-12-19): Classic Grand Prix stays off online; Classic VS makes about 2
// races in 3 a course and 1 an intermission. The rule needs only what every player of a race has: when the game adds a race's
// course c to its list of raced courses (hacks_set_raced: the list's head or count moved, so the same course twice
// counts too), the next race is an intermission when hacks_road_after(c) (mix32(c) % 3 == 0), else a course, and
// MKW_CLASSIC_VS is set to match while race c is run (the runtime rewrites the game's roads live, in seconds, for later
// races). A player who joins at a race's start decides from that race, as the others do. The rule is a fixed split of
// the courses: 1 in 3 of them leads to an intermission, so the share is about 1 in 3 over many courses, not per lobby,
// and two intermissions in a row happen. The host's draw leaves out fewer recent races to keep options (coursevote.h).
// The raced list as it was when going online (the game's history from before this lobby) decides nothing: until the
// first race here the switch is off.
// NOT PROVEN LIVE (2026-12-19): that the runtime's live scan reaches the copies online VS reads its roads from (proven
// for Grand Prix only), when the game adds the raced course, and whether each game or only the host resolves the road
// (if each game does, a player whose switch is behind races a different course). The mod logs every decision
// ("race on ...") and the runtime its scans ("classic: ... vs on for future races: N places").
// Every player of a lobby must run this rule: older mods are refused by the servers' min_mod_version.
// Allowed going online (hacks_going_online 0), and in hacks_watch, a switch that differs from what is wanted is set in
// Settings > Hacks with MkwPluginApi.settings_set: at once for a new decision, again every 5 ticks while the value does
// not follow, with a warning in the log after 3 tries (a set that never lands, an environment that pins the value).
// Leaving online turns Classic VS off again if this mod asked for it on, also while that set is still queued, and nothing
// is set after it. Without a reader (no addresses for the game build, or without MKWMP_MIXED_CLASSIC=1 from 2.0.21)
// both stay off online, as in 2.0.18.
enum { HACKS_TAB = 6 };   // settings_tabs' order: the Hacks tab
#define HACKS_CLASSIC_GP MKWMP_CFG("CLASSIC_GP")
#define HACKS_CLASSIC_VS MKWMP_CFG("CLASSIC_VS")
// set: MkwPluginApi.settings_set (API 6), or NULL (nothing is changed). apply: makes a queued set happen (from
// another thread settings_set only queues it for the next frame the mod's overlay draws), or NULL.
void hacks_set_classic(int (*set)(int tab, const char *id, const char *value), void (*apply)(void));
// now: the game's raced list (coursevote_raced_now): its newest course and its head and count, 1 when read; NULL:
// Classic VS stays off.
void hacks_set_raced(int (*now)(uint32_t *newest, uint32_t *pushes));
// Pure: MurmurHash3's 32-bit finaliser; whether the race after one on `course` is an intermission (0 for course 0).
uint32_t hacks_mix32(uint32_t h);
int hacks_road_after(uint32_t course);

#ifdef __cplusplus
}
#endif

#endif
