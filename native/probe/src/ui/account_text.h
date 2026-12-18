// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The account's lines for the pages that speak of it (report): where the account is kept, and how an action of
// online/account.c ended; and whether the player is set up for online play. Options > Account (page_account.c, NPLN's
// shared page, with the first-run welcome and the consent) has its own texts.
#ifndef MKWMP_UI_ACCOUNT_TEXT_H
#define MKWMP_UI_ACCOUNT_TEXT_H

#include <stddef.h>

struct OnlineSnapshot;

// Where the account is kept, for a line of text: the Identity Provider the server names (its name, else its address),
// or the server itself.
void mkwmp_account_where(const struct OnlineSnapshot *s, char *out, size_t cap);
// The line for how an account action ended (AccountResult, AccountOp of online/account.h), in the menu language; ""
// for a result that says nothing. {name}, {server}, {n} (minutes to wait) and {detail} (the server's own words) are
// still in it. Pure.
const char *mkwmp_account_result_text(int result, int op);
// The same line filled in, into out. Pure.
void mkwmp_account_result_line(int result, int op, const char *name, const char *server, int retry_after,
                               const char *detail, char *out, size_t cap);

// 1 when the player is set up for online play, by the test NPLN's shared Account page makes (its welcome shows until
// then): a gamertag with its PIN or device key (seatapi_name_ok, seatapi_pin_ok) and the consent (consent18 = 1). Reads
// the mod's settings; any thread.
int mkwmp_account_ready(void);

#endif
