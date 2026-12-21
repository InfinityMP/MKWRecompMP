// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The saved VR coefficients (game 1.9.0; read in 1.9.0's disassembly 2026-12-21, not proven live yet).
//
// The online menu shows each mode's VR from the save: 3000 + floor(rating * coefficient * 3) (rating clamped to
// 500..3500, coefficient to 0..1; a coefficient below 0 shows 3000). On the way into the online menu the game reads the
// server's ratings (the profile documents) and copies each into the save, but it leaves the save's coefficient alone
// (a negative one becomes 0.0). The coefficient is a newcomer's ramp the server doesn't use (it is 1.0 everywhere on
// our servers), and most saves hold 0: their menu shows 3000 whatever the server's VR (2026-12-21, every player).
//
// After the online menu scene's update, once for each answer of the server (each mode's entry in the profile reader,
// when its time changes), the mod writes that mode's pair in the save the way the game does after a race (vs_write):
// the server's rating, and the coefficient 1.0. The menu then shows the server's VR, 3000 + floor(3 * rating).
//
// Online only (probe_online: an answer only ever comes from our server), game 1.9.0 only (gameaddrs.h vs_*, every
// address guarded). `MKWMP_NO_VR_SYNC=1` turns it off. The hook runs on the game's thread: no file, no log there; a
// thread of its own logs what it did.
#ifndef MKWMP_VRSYNC_H
#define MKWMP_VRSYNC_H

#include "gameaddrs.h"
#include "recomp.h"

#include <stdint.h>

enum { VRSYNC_MODES = 3 };   // 0 races, 1 battle, 2 knockout

// Hook the online menu scene's update (1 installed). Call once the game's code is loaded, while hooks can still go in.
int vrsync_install(const struct game_addrs *a);

// ---- pure logic (tests/test_vrsync.c) -------------------------------------------------------------------------------
// One mode's answer as the profile reader keeps it, and what the mod last wrote for it.
struct vrsync_mode {
    float rating;        // the server's (entry + 0)
    uint64_t time;       // when it came (entry + 8)
    uint8_t valid;       // entry + 0x10 == 1
    uint8_t written;     // the mod wrote one answer of this mode ...
    uint64_t written_at; // ... the one of this time
};

// Whether to write this mode's pair now: an answer came, and it is not the one written last. A rating below 1 is no
// server's (a misread answer): left alone, the game's own copy stands.
static inline int vrsync_due(const struct vrsync_mode *m) {
    return m->valid && !(m->written && m->written_at == m->time) && m->rating >= 1.0f;
}

// The hook's work after the scene's update (tests call it with a fake runtime; c is the guest thread's CPU).
void vrsync_after_update(Cpu *c);

#endif
