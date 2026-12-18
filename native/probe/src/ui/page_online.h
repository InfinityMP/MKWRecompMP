// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The page "online": what the in-game overlay's tab Online shows (docs/native-ui/PHASE3-MOD-ONLINE.md, work package
// M5). [sidebar | content]: Status (the network PLAY goes to, the server and the account, the seat or the place in
// line, the hacks that keep the game offline), Friends (ui/page_friends.c registers that entry), Current Lobby and
// Voice (placeholders until M6 and M7 register entries with the same ids).
//
// The seat is taken when the game asks for the network (Online Play), never before (section 8, D4). What the page
// shows of it is told to it: this file links nothing of the game (it also runs in the start screen's process).
#ifndef MKWMP_UI_PAGE_ONLINE_H
#define MKWMP_UI_PAGE_ONLINE_H

#include <stddef.h>

#include "../seatd.h"   // SeatdSeat: the type only; nothing of seatd.c is called here

// Registers the entries Status, Current Lobby and Voice of the page "online" (ui/pages.c made the
// page and its tab). order: Status's; the others follow in steps of 10, leaving the next step to Friends. 1 done.
int mkwmp_page_online_register(int order);

// The seat now (backend_plugin.c: seatd_on_seat's sink in native mode). Any thread, returns at once. A change of the
// state or of the place in line shows a toast with the fixed id "seat", replaced in place while the player waits.
// NULL: no seat (the game ended).
void mkwmp_online_seat(const SeatdSeat *seat);
// The hacks that keep the game offline, in words (hacks.h hacks_refusal_text), for the Status entry's card. NULL or
// "": none. Any thread.
void mkwmp_online_hacks(const char *text);
// For the Account page (ui/page_account.c): the hacks lock's text into hacks ("": none), and the seat's line (title,
// text); its MKW_UI_TONE_*. game: the game's process (the start screen has no seat). Any thread.
int mkwmp_online_lines(int game, char *hacks, size_t hcap, char *title, size_t tcap, char *text, size_t xcap);
// The player picked Online Play in the game (backend_plugin.c, npln_on_online_click; the game's thread, returns at
// once). online: the game is online now, as name (the gamertag): a toast "Playing as {name} on Infinity", and the
// setup is fixed for this run (online/core.h). Not online and the player not set up (account_text.h
// mkwmp_account_ready): a toast that says so, and the overlay opens on the tab Online with the page "options" over it
// (on Account: sign-in, gamertag, consent). Not online but set up (the server or the seat did not answer): nothing more.
void mkwmp_online_play_clicked(int online, const char *name);

#endif
