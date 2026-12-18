// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The race-end fallback of online races (game 1.9.0; read in 1.9.0's disassembly 2026-12-15, not proven live yet).
//
// A device takes the server's final result (the referee's document, status 1) only when it saw every listed racer
// finish: its result consumer (0x243df40, run by the rule's update every frame) ranks a listed race player only when
// that player is "eligible" (players[i] + 5, set by the "finished" event, 0xc40024), and marks the result final only
// once every race player (RI + 4) is ranked. A racer whose finish never reached this device keeps the result open
// until the first finisher's "race never ended" timer (70 s, error 0xf6378925) drops every device of the lobby.
// After the update of an online race's rule:
//
//   - once the server's result is final and the game has not taken it (result + 0xa1 still 0), the mod accepts the
//     server's list for the racers it missed: every race player the document lists (in range of the rule's player
//     array) that is neither ranked nor eligible is made eligible. Never the local player (a pad index in its
//     player-table entry): the game ranks it at its own finish. The game's next update ranks them and takes the
//     result as final; the mod calls nothing itself.
//   - the "race never ended" timer, once armed, gets 100 s instead of 70 s.
//   - diagnostics (masks and counts only) at the timer's arming, the first frame the server's result is final, every
//     5 s while the game has not taken it, when it takes it, and when the rule is left without having taken it.
//
// Online only (probe_online, and the rule's own "the server decides" byte), race modes only (the rule classes whose
// timer posts 0xf6378925: not battle, not knockout), game 1.9.0 only (gameaddrs.h re_*; every offset used for a write
// is guarded). The hook runs on the game's thread: no file, no log there. What it saw is put into a ring that a thread
// of its own logs from.
#ifndef MKWMP_RACEEND_H
#define MKWMP_RACEEND_H

#include "gameaddrs.h"
#include "recomp.h"

#include <stdint.h>

// Hook the race rules' update (1 installed). Call once the game's code is loaded, while hooks can still go in.
int raceend_install(const struct game_addrs *a);

// ---- pure logic (tests/test_raceend.c) ----------------------------------------------------------------------------
// The race players to make eligible once the server's result is final: in the race, listed by the document (in range
// of the player array), not ranked yet, not eligible yet, not local. `stray`: the document lists an index at or past
// the player array's count before player 0's own entry; the consumer ranks such an entry as player 0
// (players[v < count ? v : 0]), so player 0 is then left alone and never given that entry's rank. A stray entry after
// player 0's own one is harmless: player 0 is ranked at its own entry first, or not at all while not eligible.
static inline uint32_t raceend_to_accept(uint32_t race, uint32_t listed, uint32_t done, uint32_t eligible,
                                         uint32_t local, int stray) {
    uint32_t m = race & listed & ~done & ~eligible & ~local;
    return stray ? m & ~1u : m;
}

// What one update saw (the masks are bit i = race player i, i < 32).
struct raceend_snap {
    uint32_t race, left, out, gone;     // RI + 4, + 8, + 0xc, + 0x10
    uint32_t done, eligible, local;     // players[i] + 4 bit 0, players[i] + 5 == 1, the local players
    uint32_t ranked;                    // players[i] + 0 (s32 rank) >= 0
    uint32_t listed;                    // indices the result document lists (in range of the player array)
    uint32_t count;                     // the player array's count (rule + 0x18)
    uint32_t present;                   // player-table entries with + 0x50 >= 0
    uint32_t t_limit, t_count;          // the error timer: limit, frames counted
    uint32_t r38, r3c, gbits;           // rule + 0x38, + 0x3c; g + 0x120 & (bits 14, 17, 26)
    uint8_t taken, b18e, b178, b179, has_id, gave_up, online, doc, status, n_listed, stray, ranker;
};

// Read what the masks above need. ri: the race info; doc: the result document (NULL: none looked up, the list empty);
// table: the player table's header (NULL: unknown, every player counts as local); g: the game state (NULL: gflag 0).
void raceend_read(const struct game_addrs *a, const uint8_t *rule, const uint8_t *ri, const uint8_t *doc,
                  const uint8_t *table, const uint8_t *g, struct raceend_snap *s);

// Make the players of `mask` eligible (i below the player count). Returns how many.
int raceend_accept(const struct raceend_layout *L, uint8_t *rule, uint32_t mask);

// The hook's work after the game's update of `rule` (tests call it with a fake runtime; c is the guest thread's CPU).
void raceend_after_update(Cpu *c, uint64_t rule);

#endif
