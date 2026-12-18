// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// Current Lobby, a player and Report Abuse in the native UI (docs/native-ui/PHASE3-MOD-ONLINE.md, section 4.7, work
// package M6), over online/lobby.h and online/report.h:
//
//   online/lobby   Online > Current Lobby: the players of the game's lobby right now (this console's first), each
//                  with what is known of them ("You", "Suspicious behavior", "Used 3 names"); a player opens "player"
//   player         one player of the lobby, by their Player ID: the names seen under it, what the cheat checks
//                  flagged, Report to the Server's Host (an MKWMP server), Copy Report (the clipboard)
//   report         Report Abuse: the reason (six), details (500 characters), Send; the report that waits, Withdraw
//
// The hooks' side: in native mode rosterhook.c and achook.c hand their rosters and flags to mkwmp_lobby_roster and
// mkwmp_lobby_flag (roster_set_sink, ac_set_sink) instead of posting them to a launcher. A rename and a flag are said
// at once by a toast of the runtime's. The log gets counts, never an id or a name. Nothing of a lobby is kept once
// the online session ends (the race history of 2.0.11 and older is deleted at start: online/races_cleanup.h).
//
// Of mkw_ui.h's additions within version 1 these pages use, each behind MKW_UI_HAS: data_dir (only to find the old
// race history to delete) and clipboard_set (Copy Report; without it the mod asks the system, Windows only). The
// details are two text rows of 255 bytes (no row_text2).
#ifndef MKWMP_UI_PAGE_LOBBY_H
#define MKWMP_UI_PAGE_LOBBY_H

#include "../achook.h"
#include "../online/lobby.h"
#include "../rosterhook.h"
#include "ui.h"

// Registers the entry "lobby" of the page "online" (in the placeholder's place: the same id) and the pages "player"
// and "report", and queues the start's removal of the old race history on the core's worker. 1 when the runtime took
// them all.
int mkwmp_page_lobby_register(int lobby_order);

// rosterhook.c's and achook.c's sinks in native mode (their worker threads; also what the tests call).
void mkwmp_lobby_roster(int event, const char *key, const Roster *r);
void mkwmp_lobby_flag(const AcFlagOut *flag);

// ---- between the two files (the runtime's UI thread unless said)
int mkwmp_page_report_register(void);                             // ui/page_report.c
void mkwmp_page_player_open_member(const char *handle);           // a member of the current lobby ("p3")
// Report Abuse with the name and the details filled in (NULL: empty): the player reads it, chooses the reason, and
// sends it or not.
void mkwmp_page_report_open(const char *name, const char *details);
// Report Abuse of the MKWMP server in use can name this player: someone else, met on that very server, by a player
// who may report there, under a name that server can know (a gamertag).
int mkwmp_can_report_to_host(const char *server, const char *name, int local);
// 1: Report Abuse can be shown at all (PLAY goes to an MKWMP server).
int mkwmp_report_offered(void);
// The cheat checks' LOW flags are shown too (MKWMP_TRACE_EDGES=1, the launcher's Debug mode).
int mkwmp_lobby_debug(void);
// What a flag means, in plain words.
void mkwmp_cheat_line(const LobbyFlag *flag, char *out, size_t cap);

#endif
