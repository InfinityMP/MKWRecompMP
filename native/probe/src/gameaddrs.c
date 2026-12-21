// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
#include "gameaddrs.h"

#include "guesthook.h"
#include "log.h"

#include "plat.h"
#include <string.h>

#define M(off) (0x7000000000ull + (uint64_t)(off))   // main-module offset -> guest address

static const struct game_addrs kRows[] = {
    {
        .build = GAME_100,
        // ---- functional
        .grpc_timedwait_lr = M(0x104a8bc), .grpc_timedwait_bl = 0x945f879a,
        .errsvc_post = M(0x222d78c), .errsvc_vtable = M(0x325bc30), .errsvc_words = {0xd503237f, 0xa9bd7bfd},
        .err_referee_timeout = 0x606314c9,
        .boot_signin = 1,
        // ---- diagnostic
        .pia_join_step = {
            M(0x156015c),   // WaitAutoConnect
            M(0x15602dc), M(0x1560414),
            M(0x1560c10),   // StartMeshStartup
            M(0x1560f28),   // DisconnectNetwork
            M(0x156102c),   // CreateMesh
            M(0x1561798),   // JoinMesh
        },
        .join_step = 0x38, .join_label = 0x48, .join_error = 0xd8,
        .trace_ranges = {
            {M(0x1200000), M(0x1440000)},   // NPLN matchmaking / gamesync
            {M(0x1500000), M(0x1700000)},   // Pia
            {M(0x1a00000), M(0x1b00000)},   // game matchmaking sequence (AIGlobalSeq*)
            {M(0x2230000), M(0x2240000)},   // game online-session manager (drives Pia)
            {M(0x2240000), M(0x2250000)},   // its request dispatcher (0x02248cf0)
            {M(0x0495000), M(0x04a0000)},   // game document writer (0x0049c9d8)
            {M(0x1e30000), M(0x1e42000)},   // online race controller (PlayerStatic/Companion)
            {M(0x0195000), M(0x0196000)},   // its caller (0x01e377c4 call site)
            {M(0x2120000), M(0x2130000)},   // race comm-error raisers (0x02126ad4/021271c8)
        },
        .watch = {
            M(0x2236714),   // 0x02236714: game start-P2P (dispatcher request kind 1)
            M(0x1285d20),   // 0x01285d20: P2P initial sequence (thread run method)
            M(0x126c3b8),   // 0x0126c3b8: Gamesync user-session job run (P2P start gate at +0x140)
            M(0x223d768),   // game callback invoked by Pia session layer at matchmaking start
            M(0x16279e4),   // NplnPlugin/session-layer entry (Pia -> plugin)
            M(0x1629020),   // NplnPlugin/session-layer entry (Pia -> plugin)
        },
        .us_job_dump = 0x130,
        // 0x01a9637c(mgr, -1): slots at +0x12c0 (0x148 bytes each), count +0x12b8, current index +0x12c8
        .mgr_count = 0x12b8, .mgr_slots = 0x12c0, .mgr_cur = 0x12c8, .mgr_slot_size = 0x148,
        .game_global = M(0x33d2548), .g_flags = 0x110, .g_flags2 = 0x114, .g_flags3 = 0x118,
        .room_sync = M(0x1a82d84), .room_main = M(0x1a5a444), .room_vote = M(0x1a60be8), .room_event = M(0x1a5b104),
        .room_start_event = 0x9d424b78,
        .g_handle = 200, .g_room = 0x188, .sess_states = 8 + 0x24,
        .room_play = 0x40, .room_vote_bits = 0x44, .room_has = 5,
        .sync_a = 0x28, .sync_b = 0x2c,
        .main_a = 0x144, .main_b = 0x28, .main_c = 0x38, .main_d = 0x131,
        .vote_ptr = 0x28, .room_node_size = 0x160,
        // 0x0035ce38: move counter ctrl+0x1e8, frames +0xb8, error id +0x1cc
        .kart_entry = {M(0x20d43dc), M(0x035a9a0)},
        .kart_info = 0x28, .kart_player = 0x3c, .kart_state = 0x40, .kart_frames = 0xb8, .kart_error = 0x1cc,
        .kart_strikes = 0x1d0, .kart_pos = 0x1d4, .kart_moves = 0x1e8, .kart_fe = 0x1fe, .kart_size = 0x200,
        .kart_idle_kick = 1,
        .bulkget_lr = M(0x1e463dc), .bulkget_fn = M(0x146a200),
        .ctl_event_sink = M(0x1e3f91c),
        .ctl_next_lr = M(0x261f894), .ctl_prepare_lr = M(0x261f044), .ctl_mode = 0x4a8, .ctl_phase = 0x4ac,
        .seq_wait = M(0x1a93138), .seq_start = M(0x1a79fa0), .seq_phase = 0x28,
    },
    {
        .build = GAME_180,
        // ---- functional (all "exact" in GAME-1.8.0-ADDRESSES.md §3)
        .grpc_timedwait_lr = M(0x111232c), .grpc_timedwait_bl = 0x946a740e,
        // sdk is at 0x7004400000: +0xe40020 is the source pointer `clock_gettime(1)` branches through (+0xaf3d0),
        // +0xaf300 the tick source both clocks start with (GetSystemTick -> ConvertToTimeSpan -> timespec)
        .sdk_mono_source_slot = 0x7004400000ull + 0xe40020, .sdk_tick_source = 0x7004400000ull + 0xaf300,
        .sdk_tick_source_words = {0xd503237f, 0xa9be7bfd, 0xf9000bf3, 0x910003fd, 0xaa0003f3, 0x941db677, 0x941db67a,
                                  0xd2929668},
        .errsvc_post = M(0x2564cd0), .errsvc_vtable = M(0x3636ad0), .errsvc_words = {0xd503237f, 0xa9be7bfd},
        .err_referee_timeout = 0x606314c9,
        // The error-post row is proven live (T2, 2026-11-18: 0x884b839c, 0x660ac5da and 0x9b928162 posted with the
        // right ids).
        .stock_lo = 0x7003800000ull, .stock_hi = 0x7003800000ull + 0xe0000,   // subsdk0 "movie"
        .boot_signin = 0,   // no boot sign-in in a whole offline session (mkwmp.log 2026-11-18, mkw-recomp 0.1.13)
        // The camera set-up (read 2026-11-19; not proven live yet). The node's update
        // main+0x1ca0390 is held by the slot main+0x3535718 alone; at +0x50 it loads its is_online input
        // (ldr x8, [x19, #0x28]; adrp; ldrb w8, [x8]; ldr x9, [x9, #0xc00]). main+0x25a680 asks the service at
        // [main+0x378ecb8] through slot 0xd8 (ldr x8, [x0]; ldr x8, [x8, #0xd8]; blr x8 at +0x2c). main+0x1c868a0
        // is "mov w0, wzr; ret", a virtual of the sequence nodes (in 491 vtables).
        .cam_check_slot = M(0x3535718), .cam_check_fn = M(0x1ca0390),
        .cam_check_words = {0xf9401668, 0xb000d169, 0x39400108, 0xf9460129},
        .cam_check_at = 0x50, .cam_check_online = 0x28, .cam_check_result = 0x18,
        .cam_service = M(0x378ecb8), .cam_query_at = M(0x25a6ac),
        .cam_query_words = {0xf9400008, 0xf9406d08, 0xd63f0100}, .cam_query_slot = 0xd8 / 8,
        .cam_ret0 = M(0x1c868a0), .cam_ret0_words = {0x2a1f03e0, 0xd65f03c0},
        .g_flags4 = 0x12c, .cam_setup_bit = 11,
        // The friend manager (static reading of 2026-11-27; not proven live yet). Its update main+0x5faef0 is slot 11
        // of the class table main+0x36364b8 and of both subclass tables. main+0x12f4c10 locks the friend client and
        // copies its friend users (40-byte elements); main+0x2560de0 is the destructor the game calls on that copy.
        .fr_vtables = {M(0x36364b8), M(0x35af9c8), M(0x3682f08)},
        .fr_slot_changed = 9, .fr_slot_tick = 11, .fr_slot_reload = 15, .fr_slot_remap = 19,
        .fr_changed = M(0x255f0e0), .fr_tick = M(0x5faef0), .fr_reload = M(0x5fb2e0), .fr_remap = M(0x255f8c0),
        .fr_reinit = M(0xd6d7a0), .fr_users_copy = M(0x12f4c10), .fr_users_free = M(0x2560de0),
        .fr_guard = {
            {M(0x5faf08), 0x91412014}, {M(0x5faf10), 0x396ce688},     // update: the "console list read" byte
            {M(0x5faf78), 0xb9408a68},                                 // ... and the state at +0x88
            {M(0x5fafd8), 0xf9401660}, {M(0x5fafe4), 0xf9401108},     // ... the start operation at +0x28, its "finished?"
            {M(0x255f0e0), 0x52916728}, {M(0x255f0e4), 0x72a00088}, {M(0x255f0e8), 0x38686808},   // "changed?"
            {M(0xd6d7a0), 0x900152e8}, {M(0xd6d7a4), 0x91394108}, {M(0xd6d7a8), 0xf9400108},      // start over
            {M(0x12f4c1c), 0xaa0003f3}, {M(0x12f4c20), 0x9101c000}, {M(0x12f4c24), 0xaa0803f4},   // copy: lock, x8
            {M(0x12f4c34), 0xa9490a61}, {M(0x12f4c38), 0xb202e7e9},                               // ... 40-byte range
            {M(0x2560df4), 0xf9400014}, {M(0x2560df8), 0xf9400295}, {M(0x2560e14), 0x385d8ec9},   // free
            {M(0x255f8f8), 0xf9400400},                                // attach: the client at +8,
            {M(0x255f958), 0x394f4288},                                // ... the "has a server user" byte at +0x3d0,
            {M(0x255f99c), 0xf94012a8},                                // ... the account id at element +0x20
        },
        .fr_client = 8, .fr_op = 0x28, .fr_op_done = 0x20, .fr_state = 0x88, .fr_count = 0x98, .fr_items = 0xa0,
        .fr_mapped = 0x3d0, .fr_user_size = 0x28, .fr_user_account = 0x20,
        // The lobby roster (LOBBY-ROSTER-1.8.0.md §3, §4: static reading of 2026-11-27; not proven live yet). The
        // controller's update main+0x6f6e70 is slot 38 of main+0x35afbd8 only and runs the context update
        // main+0x6f6f80, which fills the member tree; main+0x21084a0 is the game's getter of the current context.
        .ro_vtable = M(0x35afbd8), .ro_slot = 38, .ro_update = M(0x6f6e70),
        .ro_ctrl_g = M(0x37c9830), .ro_mgr_g = M(0x37be190),
        .ro_ctx = 0xa0, .ro_mgr = 0x80, .ro_cur = 0x12d0,
        .rl = {.root = 0x30, .count = 0x48, .left = 0, .right = 8, .key = 0x18, .local = 0x20, .ussid = 0x28,
               .uid = 0x50, .st = 0x874, .name = 0x878, .sid = 0x8c8, .lid = 0x8d0},
        .ro_match = {M(0x240e570), M(0x2415e00)}, .ro_match_key = 0xb8,
        .ro_match_slots = {{M(0x3608290), M(0x3608420), M(0x3608600), M(0x3608730), M(0x3608860), M(0x3608bb8)},
                           {M(0x3608a10)}},
        .ro_guard = {
            {M(0x6f6e70), 0xd503237f}, {M(0x6f6e74), 0xa9bd7bfd}, {M(0x6f6e78), 0xf9000bf5}, {M(0x6f6e7c), 0xa9024ff4},
            {M(0x6f6f80), 0xd503237f}, {M(0x6f6f84), 0xfc190fe8}, {M(0x6f6f88), 0xa9017bfd}, {M(0x6f6f8c), 0xa9026ffc},
            {M(0x6f7dc4), 0x94327417},                                 // bl: the "uid" key getter
            {M(0x6f7de0), 0xf9401afb},                                 // ldr x27, [x23, #0x30]: the uid buffer
            {M(0x6f7f9c), 0xf9442efc},                                 // ldr x28, [x23, #0x858]: the name buffer
            {M(0x6f7ad4), 0xf90456e0},                                 // str x0, [x23, #0x8a8]: p2p_sid
            {M(0x21084c8), 0x91028108},                                // context getter: add x8, x8, #0xa0
            {M(0x94cc50), 0xf9443ec8},                                 // player list: ldr x8, [x22, #0x878] (the name)
            {M(0x240e570), 0xd503237f}, {M(0x240e574), 0xd10183ff}, {M(0x240e578), 0xa9017bfd}, {M(0x240e57c), 0xa90267fa},
            {M(0x2415e00), 0xd503237f}, {M(0x2415e04), 0xd10203ff}, {M(0x2415e08), 0xa9027bfd}, {M(0x2415e0c), 0xa9036ffc},
        },
        // The cheat checks (ANTICHEAT-ITEMS-SPEED-1.8.0.md §1-§7: static reading of 2026-11-27/28; not proven live
        // yet). main+0x76b020(comp, event) is held by the slot main+0x362fbd0 alone: it runs the vehicle's handler
        // main+0x76b420([comp+0x48], event) first, which for Vehicle_ItemUse (0x23e1ee3f) sets kart+0x240 bit 14 and
        // stores the kind at kart+0x48c (0x76bf04..0x76bf14). The fields are the ones the game's Player replica writer
        // reads (0x122294 pos, 0x122310 vel, 0x122b3c action, 0x122c48 star, 0x253a680/0x253a690 dash frames / level,
        // 0x2537750 Bullet Bill bit 4), the top speed 0x654360 (glide bit 1 of vm+0x190, act+0x40 bits 0/1/4,
        // vm+0x3f8) and the cc index vm+0x1f0 (0xa63a28). Identity: 0x2107f80 (net index -> aid) and 0x20f57d0
        // (station sid / lid -> aid), as the pause menu's player list 0x94d8c0 joins them.
        .ac_use_slot = M(0x362fbd0), .ac_use_fn = M(0x76b020),
        .ac_owner_slot = M(0x35aa038), .ac_owner_fn = M(0xa7fb80),
        .ac_net_g = M(0x37c9830), .ac_st_g = M(0x37be190),
        .ac_ev_item_use = 0x23e1ee3f, .ac_ev_get_item = 0x76b26562, .ac_ev_slot_decide = 0x3859aa22,
        .ac_ev_use = 0x7bad8d20, .ac_ev_thunder_use = 0x409beac3,
        .al = {
            .ev_hash = 4, .c_kart = 0x48, .k_player = 0x10, .k_evflags = 0x240, .k_item = 0x48c, .k_vm = 0x88,
            .vm_pos = 0x50, .vm_vel = 0x58, .vm_flags = 0x190, .vm_action = 0x158, .vm_cc = 0x1f0, .vm_top = 0x3f8,
            .vm_top_mul = 0x220,
            .act_flags = 0x40, .act_star = 0x190, .act_dash = 0x38, .dash_frames = 0x24, .dash_level = 0x30,
            .t_net = 0x50, .net_tab = 0x98, .net_tab2 = 0x10, .net_count = 8, .net_items = 0x10, .net_size = 0x10,
            .st_a = 0x50, .st_list = 0xe8, .st_count = 0x58, .st_items = 0x60, .st_sid = 0x10, .st_lid = 0x20,
            .st_aid = 0x28,
            .own_actor = 0x38, .own_comp = 0x248, .own_info = 0xc8, .own_player = 0x3c,
        },
        .ac_guard = {
            {M(0x76b020), 0xd503237f}, {M(0x76b024), 0xd102c3ff}, {M(0x76b028), 0xa9087bfd}, {M(0x76b02c), 0xf9004bf5},
            {M(0x76b03c), 0xf9402400},                                 // ldr x0, [x0, #0x48]: the kart
            {M(0x76b044), 0x940000f7},                                 // bl 0x76b420: the vehicle's handler first
            {M(0x76b048), 0xb9400688},                                 // ldr w8, [x20, #4]: the event's hash
            {M(0x76bf04), 0xb9424268}, {M(0x76bf08), 0x32120108},     // kart+0x240 |= 0x4000
            {M(0x76bf14), 0xb9048e68},                                 // str w8, [x19, #0x48c]: the kind used
            {M(0x122294), 0xf9402ac1}, {M(0x122310), 0x910162c1},     // vm+0x50 position, vm+0x58 velocity
            {M(0x122b3c), 0xf940aec0}, {M(0x122c48), 0xb9419108},     // vm+0x158 action, act+0x190 star
            {M(0x253a680), 0xf9401c08}, {M(0x253a684), 0xb9402508},   // act+0x38 dash, dash+0x24 frames
            {M(0x253a694), 0xb9403100},                                // dash+0x30 level
            {M(0x2537750), 0xf940ac08}, {M(0x2537754), 0x39410108}, {M(0x2537758), 0x53041100},   // Bullet Bill
            {M(0x654360), 0x39464008}, {M(0x654364), 0x37080c28},     // vm+0x190 bit 1: gliding
            {M(0x654380), 0xb9404109}, {M(0x654434), 0xbd03f800},     // act+0x40, vm+0x3f8
            {M(0xa63a28), 0xb901f269},                                 // vm+0x1f0: the cc index
            {M(0x2107f94), 0xf9404d29}, {M(0x2107f98), 0xf9400929}, {M(0x2107f9c), 0xb940092a},
            {M(0x2107fa0), 0xf9400929}, {M(0x2107fb0), 0x8b285128}, {M(0x2107fb4), 0x39400109},   // net table
            {M(0x20f57dc), 0xf9402908}, {M(0x20f57e0), 0xf9407508}, {M(0x20f57e4), 0xb980590b},
            {M(0x20f57ec), 0xf9403108}, {M(0x20f5800), 0xf940098d}, {M(0x20f5804), 0x3940818e},
            {M(0x20f5828), 0x3940a180},                                // stations
            {M(0x5bb220), 0xd503237f}, {M(0x5bb244), 0xa9422401}, {M(0x5bb264), 0x100320e8},   // kart dispatch
            {M(0x5c1680), 0xd503237f}, {M(0x5c1684), 0xd10183ff},     // the racing update
        },
        .ac_owner_guard = {
            {M(0xa7fb80), 0xd503237f}, {M(0xa7fb84), 0xa9ba7bfd}, {M(0xa7fbc4), 0xb9400668},   // ldr w8, [x19, #4]
            {M(0xa7fd68), 0xf9401e88}, {M(0xa7fd6c), 0xf9412508}, {M(0xa7fd70), 0xf9406509}, {M(0xa7fd78), 0xb9403d29},
        },
        // the online-call log (grpchook.c; research GRPC-CALLS-1.8.0.md): gRPC 1.38's SSL tsi_frame_protector_vtable
        // {protect, protect_flush, unprotect, destroy}, its only reference at 0x1084858 (create_frame_protector), no
        // BL/B to any of them; reached by tsi_frame_protector_protect / _unprotect (0x1110420 / 0x11104b0) with br.
        // OpenSSL 1.1.1 (SSL_read 0x1139570, SSL_write 0x1139770, direct calls only, so not hookable themselves).
        .tsi_vtable = M(0x3480500), .tsi_protect = M(0x10848f0), .tsi_unprotect = M(0x1084ba0),
        .tsi_slot_protect = 0, .tsi_slot_unprotect = 2,
        .tsi_protect_words = {0xd503237f, 0xf81c0ffe, 0xa9015ff8, 0xa90257f6, 0xa9034ff4, 0xaa0003f4, 0xf9400800},
        .tsi_unprotect_words = {0xd503237f, 0xa9bc67fe, 0xa9015ff8, 0xa90257f6, 0xa9034ff4, 0xaa0003f6, 0xf9400400},
        // The race-end fallback (raceend.h), ported from 1.9.0 on 2026-12-15 (fmatch 1.9.0 -> 1.8.0, every function
        // L1/L2-identical; each word below read with nxre in this main; not proven live yet). The race classes
        // 0x36087c0 / 0x3608b18 (1.9.0 0x363af98 / 0x363b310) update through 0x508820 (b 0x508840 = 1.9.0 0x4f6ae0,
        // which calls the consumer 0x240dd00 = 0x243df40 every frame) and handle events with 0x99c6d0 (slot 13), which
        // on "finished" makes the racer eligible and arms the 70 s timer with vt+0xf8 = 0x99c6c0 (0xf6378925). The
        // rule, result, document, player array, race info and player table are laid out as in 1.9.0; the virtual
        // slots move by two (has-result vt+0xa8, result vt+0xb0, rank vt+0xf0).
        .re_vtables = {M(0x36087c0), M(0x3608b18)}, .re_slot = 3, .re_update = M(0x508820),
        .re_slots = {{13, M(0x99c6d0)}, {21, M(0x240e730)}, {22, M(0x240eed0)}, {31, M(0x99c6c0)}},
        .re_sess = M(0x21084a0), .re_lookup = M(0x20f5c90), .re_global = M(0x37b3858), .re_ptable = M(0x37b22f8),
        .re_timer_id = 0xf6378925, .re_timer_limit = 0x1068, .re_timer_new = 0x1770,
        .rel = {.online = 0xb0, .gave_up = 0x168, .result = 0xb8, .has_id = 0xa0, .final_ = 0xa1, .id = 0x90,
                .status = 0xa0, .d_list = 0xa4, .d_list_n = 24, .count = 0x18, .players = 0x20, .p_size = 8,
                .p_done = 4, .p_eligible = 5, .ri_a = 0xd8, .ri_b = 8, .ri_c = 8, .ri_race = 4, .ri_left = 8,
                .ri_out = 0xc, .ri_gone = 0x10, .t_limit = 0x17c, .t_count = 0x180, .t_id = 0x184,
                .rk_a = 8, .rk_b = 0x248, .rk_c = 0x18, .b18e = 0x18e, .b178 = 0x178, .b179 = 0x179, .r38 = 0x38,
                .r3c = 0x3c, .g_flags = 0x120, .p_present = 0x50, .g_mask = 1u << 14 | 1u << 17 | 1u << 26,
                .pt = {0xc0, 8, 0, 8, 0}},
        .re_guard = {
            {M(0x508820), 0x14000008},                                 // b 0x508840
            {M(0x508854), 0x3942c009},                                 // ldrb w9, [x0, #0xb0]: online
            {M(0x5088d0), 0x3945a268}, {M(0x5088d4), 0x37000648},     // ldrb w8, [x19, #0x168]; tbnz: gave up
            {M(0x5088e0), 0xf9405508}, {M(0x5088e4), 0xd63f0100},     // blr vt+0xa8: has a result
            {M(0x5088f4), 0xf9405908}, {M(0x5088f8), 0xd63f0100},     // blr vt+0xb0: the result
            {M(0x5088fc), 0xaa0003e1}, {M(0x508900), 0xaa1303e0}, {M(0x508904), 0x947c14ff},   // consumer(rule, result)
            {M(0x5089a4), 0xb9417e69}, {M(0x5089a8), 0xb9418668},     // timer: limit +0x17c, id +0x184
            {M(0x508a24), 0xb9418268}, {M(0x508a30), 0xb9417e69},     // count +0x180 vs limit
            {M(0x240dd00), 0x39428428}, {M(0x240dd04), 0x37000068},   // ldrb w8, [x1, #0xa1]: final
            {M(0x240dd08), 0x3945a008}, {M(0x240dd0c), 0x36000048},   // ldrb w8, [x0, #0x168]
            {M(0x240dd44), 0x97f3e9d7}, {M(0x240dd48), 0x910242a1}, {M(0x240dd4c), 0x97f39fd1},   // lookup(sess, +0x90)
            {M(0x240dd84), 0xb940a28a},                                // ldr w10, [x20, #0xa0]: status
            {M(0x240dd90), 0x8b160a8a}, {M(0x240dd94), 0xb940a54a},   // list[k] at doc + 0xa4 + 4k
            {M(0x240dd9c), 0x37f803aa},                                // list[k] < 0: none
            {M(0x240dda0), 0xb940192b}, {M(0x240dda4), 0xf940112c},   // rule +0x18 count, +0x20 players
            {M(0x240dda8), 0x6b0a017f}, {M(0x240ddac), 0x1a9f814a},   // players[v < count ? v : 0]
            {M(0x240ddb0), 0x8b2a4d97},                                // players + 8 * i
            {M(0x240ddb4), 0x394012ea}, {M(0x240ddbc), 0x394016ea},   // +4 done, +5 eligible
            {M(0x240de10), 0x910006d6}, {M(0x240de14), 0xf10062df},   // k < 24
            {M(0x240de1c), 0xb940a288}, {M(0x240de20), 0x7100051f},   // status == 1
            {M(0x240de34), 0x97a5c98b}, {M(0x240de38), 0xb9400409},   // RI = 0xd80460(g); RI+4: race players
            {M(0x240de74), 0x52800028}, {M(0x240de78), 0x390286a8},   // strb #1, [x21, #0xa1]: final
            {M(0x240d7ec), 0x39428268}, {M(0x240d7f0), 0x7100051f},   // result +0xa0 == 1: the id is known
            {M(0x240e730), 0x39456008},                                // ldrb w8, [x0, #0x158] (= result +0xa0)
            {M(0x240eed0), 0x9102e000}, {M(0x240eed4), 0xd65f03c0},   // the result: rule + 0xb8
            {M(0x21084a0), 0xb000b608}, {M(0x21084ac), 0x3100041f}, {M(0x21084d8), 0xf9400100},
            {M(0x20f5c90), 0xb9410808}, {M(0x20f5ca8), 0xa940382d}, {M(0x20f5cd8), 0xaa1f03e0},
            {M(0xd80460), 0xf9406c08}, {M(0xd80468), 0xf9400508}, {M(0xd8046c), 0x91002100},   // RI = [[g+0xd8]+8]+8
            {M(0xd3d20c), 0xb00153a9}, {M(0xd3d210), 0x910be129},   // player table: 0x37b22f8
            {M(0xd3d214), 0xf9400129}, {M(0xd3d218), 0xf9406129}, {M(0xd3d21c), 0xf9400529},   // [[[.]+0xc0]+8]
            {M(0xd3d220), 0xf9400129}, {M(0xd3d224), 0xf9400529}, {M(0xd3d22c), 0xf9400122},   // [[[.]]+8]]
            {M(0xd3d234), 0xb9400849}, {M(0xd3d238), 0xf940084a}, {M(0xd3d240), 0x52801b09},   // count +8, items +0x10, 0xd8
            {M(0x99c8d8), 0x52800029}, {M(0x99c8e4), 0x39001509},     // finished: players[i].eligible = 1
            {M(0x99c910), 0x9105f260}, {M(0x99c918), 0x52820d01}, {M(0x99c91c), 0x97ffff65},   // arm(+0x17c, 0x1068)
            {M(0x99c6b0), 0x29007c01}, {M(0x99c6b8), 0xb9000808},     // arm: limit +0, count +4, id +8
            {M(0x99c6c0), 0x529124a0}, {M(0x99c6c4), 0x72bec6e0},     // 0xf6378925
        },
        // The course vote (coursevote.h), read 2026-12-15 in 1.9.0 and matched to 1.8.0 (the same code and offsets; not
        // proven live yet): SendVoteElection's enter, the generator with its lists, and VoteCourse's update.
        .cv_vtable = M(0x35415b0), .cv_slot = 28, .cv_enter = M(0x1ce5820),
        .cv_gen = 0x28, .cv_options = 8, .cv_raced = 0x1f8, .cv_dests = 0x1e8,
        .cv_connected = M(0xd963b0), .cv_is_host = M(0x2980b70),
        .vc_vtable = M(0x3548ce0), .vc_slot = 29, .vc_update = M(0x1d06c20), .vc_made = 0x29, .vc_options = 0x50,
        .cv_guard = {
            {M(0x1ce583c), 0x97c2c2dd},   // bl: connected to the session?
            {M(0x1ce5840), 0x360000a0},   // no: nothing to draw
            {M(0x1ce584c), 0x94326cc9},   // bl: is this the mesh host?
            {M(0x1ce5850), 0x37000120},   // tbnz: the host draws
            {M(0x1ce5874), 0xf9401660},   // ldr x0, [x19, #0x28]: the generator
            {M(0x1ce59cc), 0x941d4155},   // bl: the generator draws
            {M(0x1ce5a10), 0x941d4140},   // bl: ... a rule's own way
            {M(0x1ce5984), 0x72b254a8},   // the message "the options" (0x92a5f285)
            {M(0x1ce5990), 0xa9409102},   // ldp x2, x4, [x8, #8]: options 0, 1
            {M(0x1ce5994), 0xa941a106},   // ldp x6, x8, [x8, #0x18]: options 2, 3
            {M(0x1ce599c), 0x91001043},   // add x3, x2, #4: the id
            {M(0x2435f8c), 0xf940f500},   // ldr x0, [g, #0x1e8]: the destinations
            {M(0x2435f90), 0xb9401008},   // ldr w8, [x0, #0x10]: count
            {M(0x2435f98), 0x2941240a},   // ldp w10, w9, [x0, #8]: capacity, head
            {M(0x2435fa0), 0xf9400009},   // ldr x9, [x0]: items
            {M(0x2435fa4), 0x51000508},   // newest: head + count - 1
            {M(0x2435fa8), 0x6b0a011f},   // ... wraps at the capacity
            {M(0x2436004), 0x9400058b},   // bl: what is left out
            {M(0x24376a8), 0x90009be8},   // the game state g
            {M(0x24376ac), 0x91216108},
            {M(0x24376b4), 0xf940fd14},   // ldr x20, [x8, #0x1f8]: the raced courses
            {M(0x24376bc), 0xb9401289},   // their count
            {M(0x24376ec), 0x2941268a},   // ldp w10, w9, [x20, #8]
            {M(0x2437740), 0x6b0a017f},   // wraps at the capacity
            {M(0x2437774), 0xf940f517},   // ldr x23, [x8, #0x1e8]
            {M(0x2437798), 0x294126ea},   // ldp w10, w9, [x23, #8]
            {M(0xbaedd8), 0xf940fd00},   // a raced course: pushed on g + 0x1f8
            {M(0xbaee04), 0xf940f514},   // ... its destination on g + 0x1e8
            {M(0xbaeec8), 0xb900100a},   // push: count + 1
            {M(0xbaeed4), 0x6b08013f},   // ... at (head + count) mod capacity
            {M(0xbaef38), 0x2901a809},   // full: stp head, count: the oldest goes
            {M(0x1d06cac), 0x3940a668},   // VoteCourse: ldrb w8, [x19, #0x29]: the options are taken
            {M(0x1d06d30), 0x97c23da0},   // bl: connected to the session?
            {M(0x1d06d34), 0x360000c0},
            {M(0x1d06d44), 0x9431e78b},   // bl: the mesh host?
            {M(0x1d06d48), 0x360022a0},   // a guest: checks that it has the options
            {M(0x1d06dd4), 0x3900a668},   // strb #1, [x19, #0x29]
            {M(0x1d071a0), 0x941cc6ec},   // bl: all four there?
            {M(0x1d071a4), 0x3707e160},   // no: waits, without end
            {M(0x1d06ca0), 0xf8450f08},   // node + 0x50: the option pointers
            {M(0x2438d50), 0xf9400408},   // ldr x8, [x0, #8]: option 0
            {M(0x2438d54), 0xb9400508},   // ldr w8, [x8, #4]: its course
            {M(0x2438d58), 0x34000188},   // 0: not there
        },
        // ---- diagnostic (§4; "high" or better only)
        .pia_join_step = {M(0x16a9230), M(0x16a9390), M(0x16a94b0), M(0x16a9cf0), M(0x16aa010), M(0x16aa0f0),
                          M(0x16aa800)},
        .join_step = 0x38, .join_label = 0x48, .join_error = 0xe0,
        .trace_ranges = {
            {M(0x12cd000), M(0x1570000)},   // NPLN matchmaking / gamesync
            {M(0x1635000), M(0x186a000)},   // Pia
            {M(0x1c70000), M(0x1d84000)},   // game matchmaking sequence
            {M(0x2567000), M(0x258a000)},   // online-session manager + dispatcher
            {M(0x20eb000), M(0x2103000)},   // online race controller (the document writer 0x20f6020 is inside)
            {M(0x2403000), M(0x2419800)},   // race comm-error raisers
            // unresolved: the caller of 0x01e377c4 (§5)
        },
        .watch = {M(0x256e900), M(0x1381530), M(0x1367790), M(0x2575d40), M(0x178fab0), M(0x1791710)},
        .us_job_dump = 0x128,
        .mgr_count = 0x12c0, .mgr_slots = 0x12c8, .mgr_cur = 0x12d0, .mgr_slot_size = 0x148,
        .game_global = M(0x37b3858), .g_flags = 0x120, .g_flags2 = 0x124, .g_flags3 = 0x128,
        // MKWMP_TRACE_ROOM: off. The functions are mapped (SyncState 0x1cfb670, PrivateRoomMain 0x1cc8a30,
        // ReadyVoteSetter 0x1cd0b50, event handler 0x1cc9da0) but the fields behind global+200 / +0x188 and the
        // PrivateRoomMain node are not (§4.3, §5).
        .room_start_event = 0x9d424b78,
        // MKWMP_TRACE_KART: the race-progress trace (kartrace.h), not the 1.0.0 kart_entry trace (kart_entry stays 0:
        // 0x5bb220's x0 is a state entry, not the controller). Read in the binary 2026-11-21 (GAME-1.8.0-PROTOCOL.md
        // §10.6): dispatcher 0x5bb220 inlines the racing update 0x5c1680 (`adr x8, 0x5c1680; cmp x1, x8`), state-9
        // enter 0x23acc60 posts ctrl+0x1e4 (`add x0, x0, #0x1e4; bl 0x2981170`); the state is the state machine's
        // current index (ctrl+0x38 +8, written by 0x584ac0). MKWMP_NO_IDLE_KICK writes guest memory and stays refused:
        // the 1.8.0 battle-end check 0xd74a60 was not re-read for it.
        .kart_idle_kick = 0,
        .kart_dispatch = M(0x5bb220), .kart_racing = M(0x5c1680), .kart_post = M(0x23acc60),
        .kart_path_g = M(0x37c9a30), .kart_ptable_g = M(0x37b22f8), .kart_pos_g = M(0x37c7030),
        .kl = {
            .c_obj = 0x20, .c_info = 0x28, .c_lap = 0x30, .c_state = 0x40, .c_frames = 0xc0, .c_size = 0x240,
            .i_player = 0x3c, .c_off = 0x222, .c_skip = 0x21f,
            .w_error = 0x1e4, .w_strikes = 0x1e8, .w_xy = 0x1ec, .w_nomove = 0x1f4, .w_target = 0x1f8, .w_slow = 0x1fc,
            .w_behind = 0x200, .w_grace = 0x204, .w_best = 0x208, .w_moves = 0x20c, .w_rescued = 0x210,
            .w_window = 0x214,
            .l_flags = 0x14, .l_p = 0x28, .l_best = 0x2c, .l_lap = 0x30, .l_cp = 0x32, .l_path = 0x307c,
            .g_paths = 0x70, .p_scale = 0x68,                                   // 0x298da00
            .t_count = 8, .t_items = 0x10, .t_mode = 0x1c, .t_size = 0xd8,      // 0xd92920, 0x5c1a00..0x5c1ad0
            .t_local = 0xc4, .t_a = 0x50, .t_b = 0x54, .t_flags = 0xd0,        // +0xc4 / +0x54: pad indices (-1 remote)
            .o_comp = 0x248, .o_map = 0xc8, .m_root = 0x200, .m_n1 = 0x210, .m_n2 = 0x218,   // 0x9d5ce0
            .n_key = 0x18, .n_handle = 0x20, .h_ptr = 8, .h_gen = 0x10,
            .a_actor = 0x80, .a_gen = 0x88, .a_state = 0x2c, .a_comp = 0x248, .a_comp2 = 0x100, .a_kart = 0x48,
            .k_obj = 0x88, .ko_flags = 0x191, .k_idle = 0x5b8, .k_posref = 0x70, .r_idx = 0x18, .k_flags = 0x110,
            .k_btn = 0x120, .k_stick = 0x128, .k_mode = 0x518,                    // 0x1227ac
            // the pad manager [main+0x37c7030]: 0x2528bc0 (rule 1's stick), 0x5c1804 (pad idle +0x110), 0x2940c20
            .q_count = 0x70, .q_items = 0x78, .q_default = 0xc0, .q_pos = 0x120,
            .d_idle = 0x110, .d_held = 0x114, .d_rstick = 0x128, .d_src = 0x158, .d_on = 0x170, .d_conn = 0x198,
            .d_size = 0x1a0,                                                       // pad update 0x2940de0
        },
        .bulkget_lr = M(0x2107d48), .bulkget_fn = M(0x1593c30),
        .ctl_event_sink = M(0x20ffa60),
        .ctl_next_lr = M(0x297bc60), .ctl_prepare_lr = M(0x297b1c0), .ctl_mode = 0x4c8, .ctl_phase = 0x4cc,
        .seq_wait = M(0x1d0f940), .seq_start = M(0x1ceea90), .seq_phase = 0x28,
    },
    {
        // 1.9.0: every 1.8.0 value ported by masked signatures and the function matcher, the moved ones read again in
        // the disassembly (2026-12-03, not proven live yet). Struct
        // offsets are 1.8.0's: every function they were read from is the same code in 1.9.0, but for the ones named.
        .build = GAME_190,
        // ---- functional
        .grpc_timedwait_lr = M(0x115382c), .grpc_timedwait_bl = 0x946a37d2,
        // the sdk module is byte-identical to 1.8.0's, but main grew past a 2 MiB step: sdk at 0x7004600000, subsdk0
        // at 0x7003a00000 (recomp layout.py on 1.9.0's exefs)
        .sdk_mono_source_slot = 0x7004600000ull + 0xe40020, .sdk_tick_source = 0x7004600000ull + 0xaf300,
        .sdk_tick_source_words = {0xd503237f, 0xa9be7bfd, 0xf9000bf3, 0x910003fd, 0xaa0003f3, 0x941db677, 0x941db67a,
                                  0xd2929668},
        .errsvc_post = M(0x2595cb0), .errsvc_vtable = M(0x36699c8), .errsvc_words = {0xd503237f, 0xa9be7bfd},
        .err_referee_timeout = 0x606314c9,
        .stock_lo = 0x7003a00000ull, .stock_hi = 0x7003a00000ull + 0xe0000,   // subsdk0 "movie"
        .boot_signin = 0,   // as 1.8.0 (the boot path is the same code)
        .cam_check_slot = M(0x3567740), .cam_check_fn = M(0x1cdfaa0),
        .cam_check_words = {0xf9401668, 0xb000d109, 0x39400108, 0xf945d129},
        .cam_check_at = 0x50, .cam_check_online = 0x28, .cam_check_result = 0x18,
        .cam_service = M(0x37becf8), .cam_query_at = M(0x22df7c),
        .cam_query_words = {0xf9400008, 0xf9406d08, 0xd63f0100}, .cam_query_slot = 0xd8 / 8,
        .cam_ret0 = M(0x1cc6070), .cam_ret0_words = {0x2a1f03e0, 0xd65f03c0},
        .g_flags4 = 0x12c, .cam_setup_bit = 11,   // 0x1cf5ca4: add x8, x8, #0x12c; ldset (as 1.8.0's 0x1cb64f4)
        .fr_vtables = {M(0x36693b0), M(0x35e1f80), M(0x36b5d90)},
        .fr_slot_changed = 9, .fr_slot_tick = 11, .fr_slot_reload = 15, .fr_slot_remap = 19,
        .fr_changed = M(0x25900c0), .fr_tick = M(0x616650), .fr_reload = M(0x616a40), .fr_remap = M(0x25908a0),
        .fr_reinit = M(0x95d2b0), .fr_users_copy = M(0x1336110), .fr_users_free = M(0x2591dc0),
        .fr_guard = {
            {M(0x616668), 0x91412014}, {M(0x616670), 0x396ce688},
            {M(0x6166d8), 0xb9408a68},
            {M(0x616738), 0xf9401660}, {M(0x616744), 0xf9401108},
            {M(0x25900c0), 0x52916728}, {M(0x25900c4), 0x72a00088}, {M(0x25900c8), 0x38686808},
            {M(0x95d2b0), 0xd00174e8}, {M(0x95d2b4), 0x9116c108}, {M(0x95d2b8), 0xf9400108},
            {M(0x133611c), 0xaa0003f3}, {M(0x1336120), 0x9101c000}, {M(0x1336124), 0xaa0803f4},
            {M(0x1336134), 0xa9490a61}, {M(0x1336138), 0xb202e7e9},
            {M(0x2591dd4), 0xf9400014}, {M(0x2591dd8), 0xf9400295}, {M(0x2591df4), 0x385d8ec9},
            {M(0x25908d8), 0xf9400400},
            {M(0x2590938), 0x394f4288},
            {M(0x259097c), 0xf94012a8},
        },
        .fr_client = 8, .fr_op = 0x28, .fr_op_done = 0x20, .fr_state = 0x88, .fr_count = 0x98, .fr_items = 0xa0,
        .fr_mapped = 0x3d0, .fr_user_size = 0x28, .fr_user_account = 0x20,
        // The context update 0x70cd40 differs from 1.8.0's only in register allocation; the node offsets are the same.
        .ro_vtable = M(0x35e2190), .ro_slot = 38, .ro_update = M(0x70cc30),
        .ro_ctrl_g = M(0x37faf90), .ro_mgr_g = M(0x37ef8f0),
        .ro_ctx = 0xa0, .ro_mgr = 0x80, .ro_cur = 0x12d0,
        .rl = {.root = 0x30, .count = 0x48, .left = 0, .right = 8, .key = 0x18, .local = 0x20, .ussid = 0x28,
               .uid = 0x50, .st = 0x874, .name = 0x878, .sid = 0x8c8, .lid = 0x8d0},
        .ro_match = {M(0x243e7b0), M(0x24463d0)}, .ro_match_key = 0xb8,
        .ro_match_slots = {{M(0x363aa38), M(0x363abd8), M(0x363adc8), M(0x363af08), M(0x363b048), M(0x363b3c0)},
                           {M(0x363b208)}},
        .ro_guard = {
            {M(0x70cc30), 0xd503237f}, {M(0x70cc34), 0xa9bd7bfd}, {M(0x70cc38), 0xf9000bf5}, {M(0x70cc3c), 0xa9024ff4},
            {M(0x70cd40), 0xd503237f}, {M(0x70cd44), 0xfc190fe8}, {M(0x70cd48), 0xa9017bfd}, {M(0x70cd4c), 0xa9026ffc},
            {M(0x70db84), 0x943321e7},                                 // bl: the "uid" key getter
            {M(0x70dba0), 0xf9401afb},                                 // ldr x27, [x23, #0x30]: the uid buffer
            {M(0x70dd5c), 0xf9442efc},                                 // ldr x28, [x23, #0x858]: the name buffer
            {M(0x70d894), 0xf90456e0},                                 // str x0, [x23, #0x8a8]: p2p_sid
            {M(0x2135f98), 0x91028108},                                // context getter: add x8, x8, #0xa0
            {M(0xcce194), 0xf9443ec8},                                 // player list: ldr x8, [x22, #0x878] (the name;
                                                                       // 1.9.0 kept one of 1.8.0's two such reads)
            {M(0x243e7b0), 0xd503237f}, {M(0x243e7b4), 0xd10183ff}, {M(0x243e7b8), 0xa9017bfd}, {M(0x243e7bc), 0xa90267fa},
            {M(0x24463d0), 0xd503237f}, {M(0x24463d4), 0xd10203ff}, {M(0x24463d8), 0xa9027bfd}, {M(0x24463dc), 0xa9036ffc},
        },
        // The item-use handler 0x9a9a80 keeps 1.8.0's shape (the kart at comp+0x48, the vehicle's handler 0x9aaa00
        // first, the hash at event+4) with another frame; the ItemUse store is the same code at 0x9ab484. The racing
        // update moved to 0x23da570 (part of it outlined) and the dispatcher compares the delegate with adrp + add.
        .ac_use_slot = M(0x3662ac8), .ac_use_fn = M(0x9a9a80),
        .ac_owner_slot = M(0x35dc7e8), .ac_owner_fn = M(0xaecd30),
        .ac_net_g = M(0x37faf90), .ac_st_g = M(0x37ef8f0),
        .ac_ev_item_use = 0x23e1ee3f, .ac_ev_get_item = 0x76b26562, .ac_ev_slot_decide = 0x3859aa22,
        .ac_ev_use = 0x7bad8d20, .ac_ev_thunder_use = 0x409beac3,
        .al = {
            .ev_hash = 4, .c_kart = 0x48, .k_player = 0x10, .k_evflags = 0x240, .k_item = 0x48c, .k_vm = 0x88,
            .vm_pos = 0x50, .vm_vel = 0x58, .vm_flags = 0x190, .vm_action = 0x158, .vm_cc = 0x1f0, .vm_top = 0x3f8,
            .vm_top_mul = 0x220,
            .act_flags = 0x40, .act_star = 0x190, .act_dash = 0x38, .dash_frames = 0x24, .dash_level = 0x30,
            .t_net = 0x50, .net_tab = 0x98, .net_tab2 = 0x10, .net_count = 8, .net_items = 0x10, .net_size = 0x10,
            .st_a = 0x50, .st_list = 0xe8, .st_count = 0x58, .st_items = 0x60, .st_sid = 0x10, .st_lid = 0x20,
            .st_aid = 0x28,
            .own_actor = 0x38, .own_comp = 0x248, .own_info = 0xc8, .own_player = 0x3c,
        },
        .ac_guard = {
            {M(0x9a9a80), 0xd503237f}, {M(0x9a9a84), 0xd10283ff}, {M(0x9a9a88), 0xa9077bfd}, {M(0x9a9a8c), 0xa90857f6},
            {M(0x9a9a9c), 0xf9402400},                                 // ldr x0, [x0, #0x48]: the kart
            {M(0x9a9aa4), 0x940003d7},                                 // bl 0x9aaa00: the vehicle's handler first
            {M(0x9a9aa8), 0xb94006a8},                                 // ldr w8, [x21, #4]: the event's hash
            {M(0x9ab484), 0xb9424268}, {M(0x9ab488), 0x32120108},     // kart+0x240 |= 0x4000
            {M(0x9ab494), 0xb9048e68},                                 // str w8, [x19, #0x48c]: the kind used
            {M(0xbda24), 0xf9402ac1}, {M(0xbdaa0), 0x910162c1},       // vm+0x50 position, vm+0x58 velocity
            {M(0xbe2cc), 0xf940aec0}, {M(0xbe3d8), 0xb9419108},       // vm+0x158 action, act+0x190 star
            {M(0x256cac0), 0xf9401c08}, {M(0x256cac4), 0xb9402508},   // act+0x38 dash, dash+0x24 frames
            {M(0x256cad4), 0xb9403100},                                // dash+0x30 level
            {M(0x2569e30), 0xf940ac08}, {M(0x2569e34), 0x39410108}, {M(0x2569e38), 0x53041100},   // Bullet Bill
            {M(0x639b60), 0x39464008}, {M(0x639b64), 0x37080b68},     // vm+0x190 bit 1: gliding
            {M(0x639b80), 0xb9404109}, {M(0x639c34), 0xbd03f800},     // act+0x40, vm+0x3f8
            {M(0xaaf5f8), 0xb901f269},                                 // vm+0x1f0: the cc index
            {M(0x2135a64), 0xf9404d29}, {M(0x2135a68), 0xf9400929}, {M(0x2135a6c), 0xb940092a},
            {M(0x2135a70), 0xf9400929}, {M(0x2135a80), 0x8b285128}, {M(0x2135a84), 0x39400109},   // net table
            {M(0x212322c), 0xf9402908}, {M(0x2123230), 0xf9407508}, {M(0x2123234), 0xb980590b},
            {M(0x212323c), 0xf9403108}, {M(0x2123250), 0xf940098d}, {M(0x2123254), 0x3940818e},
            {M(0x2123278), 0x3940a180},                                // stations
            {M(0x60c3e0), 0xd503237f}, {M(0x60c404), 0xa9422401},     // kart dispatch
            {M(0x60c420), 0xd000ee68}, {M(0x60c424), 0x9115c108},     // ... adrp + add 0x23da570: the racing update
            {M(0x23da570), 0xd503237f}, {M(0x23da574), 0xd10183ff},   // the racing update
        },
        .ac_owner_guard = {
            {M(0xaecd30), 0xd503237f}, {M(0xaecd34), 0xa9ba7bfd}, {M(0xaece8c), 0xb9400668},   // ldr w8, [x19, #4]
            {M(0xaed048), 0xf9401e88}, {M(0xaed04c), 0xf9412508}, {M(0xaed050), 0xf9406509}, {M(0xaed058), 0xb9403d29},
        },
        .tsi_vtable = M(0x34b2528), .tsi_protect = M(0x10c5df0), .tsi_unprotect = M(0x10c60a0),
        .tsi_slot_protect = 0, .tsi_slot_unprotect = 2,
        .tsi_protect_words = {0xd503237f, 0xf81c0ffe, 0xa9015ff8, 0xa90257f6, 0xa9034ff4, 0xaa0003f4, 0xf9400800},
        .tsi_unprotect_words = {0xd503237f, 0xa9bc67fe, 0xa9015ff8, 0xa90257f6, 0xa9034ff4, 0xaa0003f6, 0xf9400400},
        // The race-end fallback (raceend.h), read in 1.9.0's disassembly 2026-12-15 (not proven live yet). The rule
        // factory 0xf26850 makes 0x363af98 for race modes 1 and 3 and 0x363b310 (its subclass) for mode 4; both
        // update through 0x4f6ad0 (b 0x4f6ae0, the shared rule update that calls the consumer 0x243df40 every frame)
        // and handle events with 0xc3fe10, which on "finished" (0x47b1ddf2) makes the racer eligible and arms the 70 s
        // timer with vt+0x108 = 0xc3fe00 (0xf6378925). The battle classes (0x363ab28, 0x363ad18, 0x363ae58: timer id
        // 0xcd1bf9ca, forced finish 0x243fe60) and knockout (0x363b158, its own result code) are not hooked.
        .re_vtables = {M(0x363af98), M(0x363b310)}, .re_slot = 3, .re_update = M(0x4f6ad0),
        .re_slots = {{15, M(0xc3fe10)}, {23, M(0x243e970)}, {24, M(0x243f110)}, {33, M(0xc3fe00)}},
        .re_sess = M(0x2135f70), .re_lookup = M(0x2123710), .re_global = M(0x37e4f70), .re_ptable = M(0x37e24d0),
        .re_timer_id = 0xf6378925, .re_timer_limit = 0x1068, .re_timer_new = 0x1770,
        .rel = {.online = 0xb0, .gave_up = 0x168, .result = 0xb8, .has_id = 0xa0, .final_ = 0xa1, .id = 0x90,
                .status = 0xa0, .d_list = 0xa4, .d_list_n = 24, .count = 0x18, .players = 0x20, .p_size = 8,
                .p_done = 4, .p_eligible = 5, .ri_a = 0xd8, .ri_b = 8, .ri_c = 8, .ri_race = 4, .ri_left = 8,
                .ri_out = 0xc, .ri_gone = 0x10, .t_limit = 0x17c, .t_count = 0x180, .t_id = 0x184,
                .rk_a = 8, .rk_b = 0x248, .rk_c = 0x18, .b18e = 0x18e, .b178 = 0x178, .b179 = 0x179, .r38 = 0x38,
                .r3c = 0x3c, .g_flags = 0x120, .p_present = 0x50, .g_mask = 1u << 14 | 1u << 17 | 1u << 26,
                .pt = {0xc0, 8, 0, 8, 0}},
        .re_guard = {
            {M(0x4f6ad0), 0x14000004},                                 // b 0x4f6ae0
            {M(0x4f6af4), 0x3942c009},                                 // ldrb w9, [x0, #0xb0]: online
            {M(0x4f6b70), 0x3945a268}, {M(0x4f6b74), 0x37000648},     // ldrb w8, [x19, #0x168]; tbnz: gave up
            {M(0x4f6b80), 0xf9405d08}, {M(0x4f6b84), 0xd63f0100},     // blr vt+0xb8: has a result
            {M(0x4f6b94), 0xf9406108}, {M(0x4f6b98), 0xd63f0100},     // blr vt+0xc0: the result
            {M(0x4f6b9c), 0xaa0003e1}, {M(0x4f6ba0), 0xaa1303e0}, {M(0x4f6ba4), 0x947d1ce7},   // consumer(rule, result)
            {M(0x4f6c44), 0xb9417e69}, {M(0x4f6c48), 0xb9418668},     // timer: limit +0x17c, id +0x184
            {M(0x4f6cc4), 0xb9418268}, {M(0x4f6cd0), 0xb9417e69}, {M(0x4f6cd4), 0x6b09011f},   // count +0x180 vs limit
            {M(0x243df40), 0x39428428}, {M(0x243df44), 0x37000068},   // ldrb w8, [x1, #0xa1]: final
            {M(0x243df48), 0x3945a008}, {M(0x243df4c), 0x36000048},   // ldrb w8, [x0, #0x168]
            {M(0x243df84), 0x97f3dffb}, {M(0x243df88), 0x910242a1}, {M(0x243df8c), 0x97f395e1},   // lookup(sess, +0x90)
            {M(0x243dfc4), 0xb940a28a},                                // ldr w10, [x20, #0xa0]: status
            {M(0x243dfd0), 0x8b160a8a}, {M(0x243dfd4), 0xb940a54a},   // list[k] at doc + 0xa4 + 4k
            {M(0x243dfdc), 0x37f803aa},                                // list[k] < 0: none
            {M(0x243dfe8), 0x6b0a017f}, {M(0x243dfec), 0x1a9f814a},   // players[v < count ? v : 0]
            {M(0x243e050), 0x910006d6}, {M(0x243e054), 0xf10062df},   // k < 24
            {M(0x243dfe0), 0xb940192b}, {M(0x243dfe4), 0xf940112c},   // rule +0x18 count, +0x20 players
            {M(0x243dff0), 0x8b2a4d97},                                // players + 8 * i
            {M(0x243dff4), 0x394012ea}, {M(0x243dffc), 0x394016ea},   // +4 done, +5 eligible
            {M(0x243e05c), 0xb940a288}, {M(0x243e060), 0x7100051f},   // status == 1
            {M(0x243e074), 0x97a25a17}, {M(0x243e078), 0xb9400409},   // RI = 0xcd48d0(g); RI+4: race players
            {M(0x243e0b4), 0x52800028}, {M(0x243e0b8), 0x390286a8},   // strb #1, [x21, #0xa1]: final
            {M(0xb5e86c), 0x90016429}, {M(0xb5e870), 0x91134129},   // player table: 0x37e24d0
            {M(0xb5e874), 0xf9400129}, {M(0xb5e878), 0xf9406129}, {M(0xb5e87c), 0xf9400529},   // [[[.]+0xc0]+8]
            {M(0xb5e880), 0xf9400129}, {M(0xb5e884), 0xf9400529}, {M(0xb5e88c), 0xf9400122},   // [[[.]]+8]]
            {M(0xb5e894), 0xb9400849}, {M(0xb5e898), 0xf940084a}, {M(0xb5e8a0), 0x52801b09},   // count +8, items +0x10, 0xd8
            {M(0x243d9cc), 0x39428268}, {M(0x243d9d0), 0x7100051f},   // result +0xa0 == 1: the id is known
            {M(0x243e970), 0x39456008},                                // ldrb w8, [x0, #0x158] (= result +0xa0)
            {M(0x243f110), 0x9102e000}, {M(0x243f114), 0xd65f03c0},   // the result: rule + 0xb8
            {M(0x2135f70), 0xb000b628}, {M(0x2135f7c), 0x3100041f}, {M(0x2135fa8), 0xf9400100},
            {M(0x2123710), 0xb9410808}, {M(0x2123728), 0xa940382d}, {M(0x2123758), 0xaa1f03e0},
            {M(0xcd48d0), 0xf9406c08}, {M(0xcd48d8), 0xf9400508}, {M(0xcd48dc), 0x91002100},   // RI = [[g+0xd8]+8]+8
            {M(0xc40018), 0x52800029}, {M(0xc40024), 0x39001509},     // finished: players[i].eligible = 1
            {M(0xc40050), 0x9105f260}, {M(0xc40058), 0x52820d01}, {M(0xc4005c), 0x97ffff65},   // arm(+0x17c, 0x1068)
            {M(0xc3fdf0), 0x29007c01}, {M(0xc3fdf8), 0xb9000808},     // arm: limit +0, count +4, id +8
            {M(0xc3fe00), 0x529124a0}, {M(0xc3fe04), 0x72bec6e0},     // 0xf6378925
        },
        // The course vote (coursevote.h), read 2026-12-15 in 1.9.0 and matched to 1.8.0 (the same code and offsets; not
        // proven live yet): SendVoteElection's enter, the generator with its lists, and VoteCourse's update.
        .cv_vtable = M(0x3573760), .cv_slot = 28, .cv_enter = M(0x1d25850),
        .cv_gen = 0x28, .cv_options = 8, .cv_raced = 0x1f8, .cv_dests = 0x1e8,
        .cv_connected = M(0xcd0d30), .cv_is_host = M(0x29b2550),
        .vc_vtable = M(0x357ae90), .vc_slot = 29, .vc_update = M(0x1d46c10), .vc_made = 0x29, .vc_options = 0x50,
        .cv_guard = {
            {M(0x1d2586c), 0x97bead31},   // bl: connected to the session?
            {M(0x1d25870), 0x360000a0},   // no: nothing to draw
            {M(0x1d2587c), 0x94323335},   // bl: is this the mesh host?
            {M(0x1d25880), 0x37000120},   // tbnz: the host draws
            {M(0x1d258a4), 0xf9401660},   // ldr x0, [x19, #0x28]: the generator
            {M(0x1d259fc), 0x941d0621},   // bl: the generator draws
            {M(0x1d25a40), 0x941d060c},   // bl: ... a rule's own way
            {M(0x1d259b4), 0x72b254a8},   // the message "the options" (0x92a5f285)
            {M(0x1d259c0), 0xa9409102},   // ldp x2, x4, [x8, #8]: options 0, 1
            {M(0x1d259c4), 0xa941a106},   // ldp x6, x8, [x8, #0x18]: options 2, 3
            {M(0x1d259cc), 0x91001043},   // add x3, x2, #4: the id
            {M(0x24672ec), 0xf940f500},   // ldr x0, [g, #0x1e8]: the destinations
            {M(0x24672f0), 0xb9401008},   // ldr w8, [x0, #0x10]: count
            {M(0x24672f8), 0x2941240a},   // ldp w10, w9, [x0, #8]: capacity, head
            {M(0x2467300), 0xf9400009},   // ldr x9, [x0]: items
            {M(0x2467304), 0x51000508},   // newest: head + count - 1
            {M(0x2467308), 0x6b0a011f},   // ... wraps at the capacity
            {M(0x2467364), 0x9400058b},   // bl: what is left out
            {M(0x2468a08), 0x90009be8},   // the game state g
            {M(0x2468a0c), 0x913dc108},
            {M(0x2468a14), 0xf940fd14},   // ldr x20, [x8, #0x1f8]: the raced courses
            {M(0x2468a1c), 0xb9401289},   // their count
            {M(0x2468a4c), 0x2941268a},   // ldp w10, w9, [x20, #8]
            {M(0x2468aa0), 0x6b0a017f},   // wraps at the capacity
            {M(0x2468ad4), 0xf940f517},   // ldr x23, [x8, #0x1e8]
            {M(0x2468af8), 0x294126ea},   // ldp w10, w9, [x23, #8]
            {M(0xca4e48), 0xf940fd00},   // a raced course: pushed on g + 0x1f8
            {M(0xca4e74), 0xf940f514},   // ... its destination on g + 0x1e8
            {M(0xca4f38), 0xb900100a},   // push: count + 1
            {M(0xca4f44), 0x6b08013f},   // ... at (head + count) mod capacity
            {M(0xca4fa8), 0x2901a809},   // full: stp head, count: the oldest goes
            {M(0x1d46c9c), 0x3940a668},   // VoteCourse: ldrb w8, [x19, #0x29]: the options are taken
            {M(0x1d46d20), 0x97be2804},   // bl: connected to the session?
            {M(0x1d46d24), 0x360000c0},
            {M(0x1d46d34), 0x9431ae07},   // bl: the mesh host?
            {M(0x1d46d38), 0x360022a0},   // a guest: checks that it has the options
            {M(0x1d46dc4), 0x3900a668},   // strb #1, [x19, #0x29]
            {M(0x1d47190), 0x941c8bc8},   // bl: all four there?
            {M(0x1d47194), 0x3707e160},   // no: waits, without end
            {M(0x1d46c90), 0xf8450f08},   // node + 0x50: the option pointers
            {M(0x246a0b0), 0xf9400408},   // ldr x8, [x0, #8]: option 0
            {M(0x246a0b4), 0xb9400508},   // ldr w8, [x8, #4]: its course
            {M(0x246a0b8), 0x34000188},   // 0: not there
        },
        // ---- diagnostic
        .pia_join_step = {M(0x16ea730), M(0x16ea890), M(0x16ea9b0), M(0x16eb1f0), M(0x16eb510), M(0x16eb5f0),
                          M(0x16ebd00)},
        .join_step = 0x38, .join_label = 0x48, .join_error = 0xe0,
        .trace_ranges = {
            {M(0x130e500), M(0x15b1500)},   // NPLN matchmaking / gamesync
            {M(0x1676500), M(0x18ab500)},   // Pia
            {M(0x1cb0fe0), M(0x1dc53b0)},   // game matchmaking sequence
            {M(0x2597fe0), M(0x25bafe0)},   // online-session manager + dispatcher
            {M(0x2118a50), M(0x2130b10)},   // online race controller
            {M(0x24331b0), M(0x244a900)},   // race comm-error raisers
        },
        .watch = {M(0x259f8e0), M(0x13c2a30), M(0x13a8c90), M(0x25a6d20), M(0x17d0fb0), M(0x17d2c10)},
        .us_job_dump = 0x128,
        .mgr_count = 0x12c0, .mgr_slots = 0x12c8, .mgr_cur = 0x12d0, .mgr_slot_size = 0x148,
        .game_global = M(0x37e4f70), .g_flags = 0x120, .g_flags2 = 0x124, .g_flags3 = 0x128,
        .room_start_event = 0x9d424b78,
        .kart_idle_kick = 0,
        .kart_dispatch = M(0x60c3e0), .kart_racing = M(0x23da570), .kart_post = M(0x23dace0),
        .kart_path_g = M(0x37fb190), .kart_ptable_g = M(0x37e24d0), .kart_pos_g = M(0x37f8790),
        .kl = {
            .c_obj = 0x20, .c_info = 0x28, .c_lap = 0x30, .c_state = 0x40, .c_frames = 0xc0, .c_size = 0x240,
            .i_player = 0x3c, .c_off = 0x222, .c_skip = 0x21f,
            .w_error = 0x1e4, .w_strikes = 0x1e8, .w_xy = 0x1ec, .w_nomove = 0x1f4, .w_target = 0x1f8, .w_slow = 0x1fc,
            .w_behind = 0x200, .w_grace = 0x204, .w_best = 0x208, .w_moves = 0x20c, .w_rescued = 0x210,
            .w_window = 0x214,
            .l_flags = 0x14, .l_p = 0x28, .l_best = 0x2c, .l_lap = 0x30, .l_cp = 0x32, .l_path = 0x307c,
            .g_paths = 0x70, .p_scale = 0x68,
            .t_count = 8, .t_items = 0x10, .t_mode = 0x1c, .t_size = 0xd8,      // 0x23da6e0..0x23da794
            .t_local = 0xc4, .t_a = 0x50, .t_b = 0x54, .t_flags = 0xd0,
            .o_comp = 0x248, .o_map = 0xc8, .m_root = 0x200, .m_n1 = 0x210, .m_n2 = 0x218,
            .n_key = 0x18, .n_handle = 0x20, .h_ptr = 8, .h_gen = 0x10,
            .a_actor = 0x80, .a_gen = 0x88, .a_state = 0x2c, .a_comp = 0x248, .a_comp2 = 0x100, .a_kart = 0x48,
            .k_obj = 0x88, .ko_flags = 0x191, .k_idle = 0x5b8, .k_posref = 0x70, .r_idx = 0x18, .k_flags = 0x110,
            .k_btn = 0x120, .k_stick = 0x128, .k_mode = 0x518,
            .q_count = 0x70, .q_items = 0x78, .q_default = 0xc0, .q_pos = 0x120,
            .d_idle = 0x110, .d_held = 0x114, .d_rstick = 0x128, .d_src = 0x158, .d_on = 0x170, .d_conn = 0x198,
            .d_size = 0x1a0,
        },
        // The saved VR coefficients (vrsync.h), read in 1.9.0's disassembly 2026-12-21. The online menu shows
        // 3000 + floor(clamp(rating, 500..3500) * clamp(coef, 0..1) * 3) of the save (0x2456610 races, 0x24566c0
        // battle, 0x2456770 knockout; below 0: 3000). The profile reader (0x70aa00) keeps each mode's Rating (read as
        // a double, 0x70b390) at entry + 0, its time at + 8 and 1 at + 0x10; the scene update 0x1d41760 (slot
        // 0x3579f68, tail call into 0x1d41800) copies it into the save (0x1d41c38) and leaves the coefficient alone
        // unless it is below 0 (then 0.0). 0x2456820(mode, &pair) writes both, as after a race.
        .vs_update = M(0x1d41760), .vs_slot = M(0x3579f68), .vs_net = M(0x37faf90), .vs_write = M(0x2456820),
        .vs_profiles = 0xb0, .vs_entries = 0x67a0, .vs_entry_size = 0x18,
        .vs_guard = {
            {M(0x1d41760), 0xd503237f},                                // pacibsp: the update's start
            {M(0x1d417dc), 0x14000009},                                // b 0x1d41800: the copy's state machine
            {M(0x1d41c54), 0x940fd0d7}, {M(0x1d41c58), 0x91401815},   // bl 0x2135fb0; add x21, x0, #0x6000
            {M(0x1d41c5c), 0xb9479aa8},                                // ldr w8, [x21, #0x798]: the reader's state
            {M(0x1d41c78), 0x395ec2a8}, {M(0x1d41c84), 0xbd47a2a0},   // races: valid +0x7b0, rating +0x7a0
            {M(0x1d41cac), 0x395f22a8}, {M(0x1d41cb8), 0xbd47baa0},   // battle: +0x7c8, +0x7b8
            {M(0x1d41ce0), 0x395f82a8}, {M(0x1d41cec), 0xbd47d2a0},   // knockout: +0x7e0, +0x7d0
            {M(0x2135fb0), 0xb000b628}, {M(0x2135fb4), 0x913e4108},   // adrp/add 0x37faf90
            {M(0x2135fb8), 0xf9400108}, {M(0x2135fbc), 0xf9405900},   // ldr x8, [x8]; ldr x0, [x8, #0xb0]
            {M(0x70b39c), 0xbd0002a0}, {M(0x70b3a4), 0xf90006a0},     // the reader: str s0, [x21]; str x0, [x21, #8]
            {M(0x70b3a8), 0x390042bc},                                 // strb w28, [x21, #0x10]
            {M(0x245683c), 0xaa0103f4},                                // the write: mov x20, x1 (the pair)
            {M(0x245684c), 0x7100081f}, {M(0x2456854), 0x7100041f},   // cmp w0, #2; cmp w0, #1
            {M(0x245685c), 0x350002a0},                                // cbnz w0: mode 0 below
            {M(0x2456860), 0xbd400280}, {M(0x2456868), 0x97ff31be},   // races: ldr s0, [x20]; bl rating setter
            {M(0x245686c), 0xbd400680}, {M(0x2456874), 0x97ff31b7},   // ldr s0, [x20, #4]; bl coefficient setter
            {M(0x245687c), 0xbd400280}, {M(0x2456884), 0x97ff31a7},   // battle
            {M(0x2456888), 0xbd400680}, {M(0x2456890), 0x97ff3198},
            {M(0x2456898), 0xbd400280}, {M(0x24568a0), 0x97ff31c0},   // knockout
            {M(0x24568a4), 0xbd400680}, {M(0x24568ac), 0x97ff31b1},
        },
        .bulkget_lr = M(0x2135818), .bulkget_fn = M(0x15d5130),
        .ctl_event_sink = M(0x212d570),
        .ctl_next_lr = M(0x29ad640), .ctl_prepare_lr = M(0x29acba0), .ctl_mode = 0x4c8, .ctl_phase = 0x4cc,
        .seq_wait = M(0x1d4f970), .seq_start = M(0x1d2eac0), .seq_phase = 0x28,
    },
};

const struct game_addrs *game_addrs_for(int build) {
    for (size_t i = 0; i < sizeof kRows / sizeof kRows[0]; i++)
        if (kRows[i].build == build) return &kRows[i];
    return NULL;
}

const struct game_addrs *game_addrs(void) { return game_addrs_for(game_build()); }

static int readable(uint64_t addr, size_t n) { return plat_mem_readable((const void *)(uintptr_t)addr) >= n; }

int game_guard_words(const char *what, uint64_t addr, const uint32_t *words, int n) {
    if (!readable(addr, 4u * (size_t)n)) {
        mkwmp_log("guard: %s: %#llx is not readable", what, (unsigned long long)addr);
        return 0;
    }
    for (int i = 0; i < n; i++) {
        uint32_t got;
        memcpy(&got, (const void *)(uintptr_t)(addr + 4u * (unsigned)i), 4);
        if (got == words[i]) continue;
        mkwmp_log("guard: %s: word %d at %#llx is %08x, expected %08x", what, i, (unsigned long long)addr, got,
                  words[i]);
        return 0;
    }
    return 1;
}

int game_addrs_selfcheck(void) {
    int build = game_build();
    const struct game_addrs *a = game_addrs_for(build);
    if (!a) {
        mkwmp_log("game build %s: no address table row, version-specific hooks stay off (communication-error log "
                  "and skips, traces, gRPC clock fix)", game_build_name(build));
        return -1;
    }
    int bad = 0;
    bad += !game_guard_words("gRPC timed wait call", a->grpc_timedwait_lr - 4, &a->grpc_timedwait_bl, 1);
    bad += !game_guard_slot("error service post", a->errsvc_vtable, 6, a->errsvc_post);
    bad += !game_guard_words("error service post", a->errsvc_post, a->errsvc_words, 2);
    if (bad) mkwmp_log("game build %s: address table row found, %d of 3 guards FAILED (those hooks stay off)",
                       game_build_name(build), bad);
    else mkwmp_log("game build %s: address table row found, 3 of 3 guards ok (hooks go in when Online Play opens)",
                   game_build_name(build));
    return bad;
}

int game_guard_friends(const struct game_addrs *a) {
    if (!a || !a->fr_tick || !a->fr_vtables[0]) return 0;
    for (int i = 0; i < 3; i++) {
        uint64_t vt = a->fr_vtables[i];
        if (!vt) continue;
        if (!game_guard_slot("friend manager", vt, a->fr_slot_changed, a->fr_changed) ||
            !game_guard_slot("friend manager", vt, a->fr_slot_tick, a->fr_tick) ||
            !game_guard_slot("friend manager", vt, a->fr_slot_reload, a->fr_reload) ||
            !game_guard_slot("friend manager", vt, a->fr_slot_remap, a->fr_remap))
            return 0;
    }
    int n = 0;
    for (size_t i = 0; i < sizeof a->fr_guard / sizeof a->fr_guard[0] && a->fr_guard[i].at; i++, n++)
        if (!game_guard_words("friend manager", a->fr_guard[i].at, &a->fr_guard[i].word, 1)) return 0;
    return n > 0 && a->fr_user_size > a->fr_user_account;
}

int game_guard_roster(const struct game_addrs *a) {
    if (!a || !a->ro_update || !a->ro_vtable || !a->ro_ctrl_g || !a->ro_mgr_g) return 0;
    if (!game_guard_slot("lobby roster", a->ro_vtable, a->ro_slot, a->ro_update)) return 0;
    for (int f = 0; f < 2; f++)
        for (int i = 0; i < 6 && a->ro_match_slots[f][i]; i++)
            if (!game_guard_slot("lobby roster", a->ro_match_slots[f][i], 0, a->ro_match[f])) return 0;
    int n = 0;
    for (size_t i = 0; i < sizeof a->ro_guard / sizeof a->ro_guard[0] && a->ro_guard[i].at; i++, n++)
        if (!game_guard_words("lobby roster", a->ro_guard[i].at, &a->ro_guard[i].word, 1)) return 0;
    return n > 0;
}

int game_guard_anticheat(const struct game_addrs *a, int owner) {
    if (!a || !a->ac_use_slot || !a->ac_use_fn || !a->kart_dispatch || !a->kart_racing) return 0;
    const struct game_guard *g = owner ? a->ac_owner_guard : a->ac_guard;
    size_t cap = owner ? sizeof a->ac_owner_guard / sizeof a->ac_owner_guard[0]
                       : sizeof a->ac_guard / sizeof a->ac_guard[0];
    if (owner ? !a->ac_owner_slot || !game_guard_slot("cheat checks (item owner)", a->ac_owner_slot, 0, a->ac_owner_fn)
              : !game_guard_slot("cheat checks", a->ac_use_slot, 0, a->ac_use_fn))
        return 0;
    int n = 0;
    for (size_t i = 0; i < cap && g[i].at; i++, n++)
        if (!game_guard_words(owner ? "cheat checks (item owner)" : "cheat checks", g[i].at, &g[i].word, 1)) return 0;
    return n > 0;
}

int game_guard_grpc(const struct game_addrs *a) {
    if (!a || !a->tsi_vtable || !a->tsi_protect || !a->tsi_unprotect) return 0;
    return game_guard_slot("online-call log", a->tsi_vtable, a->tsi_slot_protect, a->tsi_protect) &&
           game_guard_slot("online-call log", a->tsi_vtable, a->tsi_slot_unprotect, a->tsi_unprotect) &&
           game_guard_words("online-call log (protect)", a->tsi_protect, a->tsi_protect_words, 7) &&
           game_guard_words("online-call log (unprotect)", a->tsi_unprotect, a->tsi_unprotect_words, 7);
}

int game_guard_raceend(const struct game_addrs *a) {
    if (!a || !a->re_update || !a->re_sess || !a->re_lookup || !a->re_global || !a->re_ptable || !a->re_timer_id ||
        !a->kl.t_size)
        return 0;
    int classes = 0;
    for (size_t v = 0; v < sizeof a->re_vtables / sizeof a->re_vtables[0]; v++) {
        if (!a->re_vtables[v]) continue;
        classes++;
        if (!game_guard_slot("race end", a->re_vtables[v], a->re_slot, a->re_update)) return 0;
        for (size_t i = 0; i < sizeof a->re_slots / sizeof a->re_slots[0] && a->re_slots[i].fn; i++)
            if (!game_guard_slot("race end", a->re_vtables[v], a->re_slots[i].slot, a->re_slots[i].fn)) return 0;
    }
    int n = 0;
    for (size_t i = 0; i < sizeof a->re_guard / sizeof a->re_guard[0] && a->re_guard[i].at; i++, n++)
        if (!game_guard_words("race end", a->re_guard[i].at, &a->re_guard[i].word, 1)) return 0;
    return classes > 0 && n > 0;
}

int game_guard_coursevote(const struct game_addrs *a) {
    if (!a || !a->cv_enter || !a->cv_vtable || !a->re_global) return 0;
    if (!a->cv_connected || !a->cv_is_host || !a->vc_vtable || !a->vc_update) return 0;
    if (!game_guard_slot("course vote", a->cv_vtable, a->cv_slot, a->cv_enter) ||
        !game_guard_slot("course vote", a->vc_vtable, a->vc_slot, a->vc_update))
        return 0;
    int n = 0;
    for (size_t i = 0; i < sizeof a->cv_guard / sizeof a->cv_guard[0] && a->cv_guard[i].at; i++, n++)
        if (!game_guard_words("course vote", a->cv_guard[i].at, &a->cv_guard[i].word, 1)) return 0;
    return n > 0;
}

int game_guard_vrsync(const struct game_addrs *a) {
    if (!a || !a->vs_update || !a->vs_slot || !a->vs_net || !a->vs_write || !a->vs_entry_size) return 0;
    if (!game_guard_slot("saved VR", a->vs_slot, 0, a->vs_update)) return 0;
    int n = 0;
    for (size_t i = 0; i < sizeof a->vs_guard / sizeof a->vs_guard[0] && a->vs_guard[i].at; i++, n++)
        if (!game_guard_words("saved VR", a->vs_guard[i].at, &a->vs_guard[i].word, 1)) return 0;
    return n > 0;
}

int game_guard_slot(const char *what, uint64_t vtable, int slot, uint64_t expect) {
    uint64_t at = vtable + 8ull * (uint64_t)slot, got;
    if (!readable(at, 8)) {
        mkwmp_log("guard: %s: vtable %#llx slot %d is not readable", what, (unsigned long long)vtable, slot);
        return 0;
    }
    memcpy(&got, (const void *)(uintptr_t)at, 8);
    if (got == expect) return 1;
    mkwmp_log("guard: %s: vtable %#llx slot %d holds %#llx, expected %#llx", what, (unsigned long long)vtable, slot,
              (unsigned long long)got, (unsigned long long)expect);
    return 0;
}
