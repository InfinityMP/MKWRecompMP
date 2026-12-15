// The course vote of online races (games 1.9.0 and 1.8.0; read in both builds' disassembly 2026-12-15, not proven live
// yet).
//
// The four courses offered are never one of the last COURSEVOTE_KEEP raced.
// Online, the mesh host's game draws the options in one call (the enter 0x1d25850 of the node
// AIGlobalSeqSendVoteElection, through the generator 0x2467280) and sends them to everyone. (2.0.13 hooked the other
// caller, AIGlobalSeqVoteCourse, which draws only when the game is not in a session: no effect online.) It leaves out
// (0x2468990) what its lists of recent races name: the last 24 raced courses (g + 0x1f8), and every neighbour on the map
// of the last 7 destinations (g + 0x1e8). With the roads between the courses (202) that leaves plenty. With Classic VS,
// always on online, every race is on one of the 30 courses themselves: 0 to 3 are left for 4 options, a slot that gets
// none keeps what it held, and a lobby races the same few courses over and over.
//
// So during that call, and only then, the lists are cut: the raced courses to the newest KEEP, the destinations to the
// newest one (the game takes it as where the lobby is now; its neighbours are never left out). Only a list's head and
// count change, never a course in it, and they are put back after it, for the game's other readers. Emptying the lists
// instead would be worse: the game prefers courses at a certain distance from the current one and would go back and
// forth between a few (simulated with its own rule). KEEP must leave the generator enough: it skips up to 5 courses per
// option at random, so fewer than 9 can leave a slot empty. Only when the last race was on a course itself, not a road.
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
    COURSEVOTE_KEEP = 16,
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
