// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The course vote of online races (games 1.9.0 and 1.8.0; read in both builds' disassembly 2026-12-15/16, not proven
// live yet).
//
// Online, the mesh host's game draws the four options in one call (the enter 0x1d25850 of the node
// AIGlobalSeqSendVoteElection, through the generator 0x2467280) and sends them to everyone. (The other caller,
// AIGlobalSeqVoteCourse, draws only when the game is not in a session.) It leaves out (0x2468990) what its lists of
// recent races name: the last 24 raced courses (g + 0x1f8), and every neighbour on the map of the last 7 destinations
// (g + 0x1e8). With the roads between the courses (202) that leaves plenty. With Classic VS (on online from 2.0.8 to
// 2.0.14) every race is on one of the 30 courses themselves: after some eight races 0 to 4 are left for 4 options, a slot
// that gets none keeps what it held, and a lobby races the same few over and over. So Classic VS is off online since
// 2.0.15 (hacks.h), and a normal draw is the game's alone.
//
// What 2.0.13 and 2.0.14 did about it, for who tries again with Classic VS on: during the call, cut the raced list to the
// newest 16 and the destinations to the newest one (where the lobby is now). 2.0.13 did it in VoteCourse (no effect
// online), 2.0.14 only when the newest entries of both lists were equal, which never is: the raced list holds courses
// (Race_AirshipFortress_A_00), the other the areas they are in (AirshipFortress_00, 0xca4e20). Emptying the lists is
// worse (the game prefers courses at a certain distance and goes back and forth between a few), and at least 9 courses
// must be left: the game skips up to 5 per option at random.
// The cut is now only for a draw that left an option empty (below). Only a list's head and count change, never a course
// in it, and they are put back after it, for the game's other readers.
//
// The vote never stands still without options (the frozen track vote of 2026-12-15: "I cannot choose", "racing in the
// void"). A guest waits in AIGlobalSeqVoteCourse's update until it has all four options (0x246a0b0), without end. The
// host does not: it votes on what is there, then waits in the roulette for votes nobody can cast, gives up after about a
// minute and leaves, and the next host does the same. Options are missing when
//   - a host draws for the first time with fewer than four courses left: a slot that gets none keeps what it held, which
//     is nothing yet (a lobby's host of many votes has the last vote's there). The draw is done again with less left out;
//   - the host is gone before its options arrived (its connection was failing). A host that finds itself in the vote
//     without options, and did not draw for it, runs SendVoteElection's enter again: the game draws, and sends to
//     everyone. That is also the next host after that one, and a game that became the host just before the vote.
// In the room's script (PrivateRoom.module) SendVoteElection comes several steps before the vote, on every game, and
// VoteCourse keeps a message that comes before it runs: in a normal vote the options are there when it opens, and a game
// that becomes the host after its own SendVoteElection never sends any.
// Read in the code and fits the server's log of four frozen votes; not seen in a running game yet.
//
// A lobby has it while its host has this version. Only online. Nothing is written to a file or the log on the game's
// thread.
#ifndef MKWMP_COURSEVOTE_H
#define MKWMP_COURSEVOTE_H

#include "gameaddrs.h"
#include "recomp.h"

#include <stdint.h>

enum {
    COURSEVOTE_GRACE_MS = 3000,    // a host without options waits this long for its own draw or a late message
    COURSEVOTE_DREW_MS = 60000,    // a draw this recent is this vote's
};

// Hook both nodes (1: at least the draw). Call once the game's code is loaded, while hooks can still go in.
int coursevote_install(const struct game_addrs *a);

// ---- pure logic (tests/test_coursevote.c) --------------------------------------------------------------------------
// A list of the game: u32 *items +0, s32 capacity +8, s32 head +0xc, s32 count +0x10; entry i (0 the oldest) is at
// (head + i) mod capacity. A full list drops its oldest entry for a new one (0xca4f10).
struct coursevote_cut {
    int on;                      // the list was cut
    int32_t head, count;         // before
    int32_t cut_head, cut_count; // after the cut
};
// The newest entry; 0 when the list is empty or not one this code understands.
uint32_t coursevote_newest(const uint8_t *list);
// Keep the newest `keep` entries. Does nothing (on = 0) with no more than that, or with a list that makes no sense.
void coursevote_cut(uint8_t *list, int keep, struct coursevote_cut *u);
// Undo it, with what the game added meanwhile kept as the newest entries. A list that was cleared meanwhile stays.
void coursevote_uncut(uint8_t *list, const struct coursevote_cut *u);

#endif
