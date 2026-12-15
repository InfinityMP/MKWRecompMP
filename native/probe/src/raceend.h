// The race-end fallback of online races (game 1.9.0; research FINDINGS "Round 2", 2026-12-15).
//
// A device ends a race only when every racer of its session list is "out" in its race info (RI + 0xc). A racer who
// departed, or whose RetireRace never reached this device, is never out there, so the race never ends, and the first
// finisher's "race never ended" timer (70 s, error 0xf6378925) drops every device of the lobby together. The referee's
// result is not part of that gate. After the update of an online race's rule:
//
//   - once the server's result is final (the result document's status 1) and the game has not taken it as final
//     (some racer still unranked), every race player not yet out is marked out as the game's own RetireRace does
//     (RI + 0xc and the rule's retired mask), every race player without a rank is made eligible for one, and the
//     game's result consumer runs once more: the ranks are taken, and the game's own chain ends the race;
//   - before that, a race player in the disconnect mask (RI + 0x10) counts as out (RI + 0xc);
//   - the "race never ended" timer, once armed, gets 150 s instead of 70 s, so a final that comes late still ends the
//     race before it fires.
//
// Online only (probe_online, and the rule's own "the server decides" byte), race modes only (the rule classes whose
// timer posts 0xf6378925: not battle, not knockout), game 1.9.0 only (gameaddrs.h re_*; every offset guarded). The
// hook runs on the game's thread: no file, no log there. What it did is counted into a ring that a thread of its own
// logs from (counts and masks only).
#ifndef MKWMP_RACEEND_H
#define MKWMP_RACEEND_H

#include "gameaddrs.h"
#include "recomp.h"

#include <stdint.h>

// Hook the race rules' update (1 installed). Call once the game's code is loaded, while hooks can still go in.
int raceend_install(const struct game_addrs *a);

// ---- pure logic (tests/test_raceend.c) ----------------------------------------------------------------------------
// The racers to mark out: with the final result in, every race player not out yet; before it, the race players the
// game has as disconnected and not out.
static inline uint32_t raceend_to_mark(uint32_t race, uint32_t out, uint32_t gone, int final_in) {
    return (final_in ? race : race & gone) & ~out;
}

// One update's work on a race rule at `rule` (its race info at `ri`), with the final result in or not: marks the
// racers of raceend_to_mark out (RI out mask; with the final also the rule's retired mask), and with the final makes
// every race player below the rule's player count without a rank eligible. Returns the bits marked out; *eligible
// (may be NULL) gets the count of players made eligible. Reads and writes the given memory only.
uint32_t raceend_apply(const struct raceend_layout *L, uint8_t *rule, uint8_t *ri, int final_in, int *eligible);

// The hook's work after the game's update of `rule` (tests call it with a fake runtime; c is the guest thread's CPU).
void raceend_after_update(Cpu *c, uint64_t rule);

#endif
