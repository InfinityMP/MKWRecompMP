// The account's lines for the pages that speak of it (welcome and its consent rows, report): where the account is kept,
// and how an action of online/account.c ended. Options > Account (page_account.c, NPLN's shared page) has its own texts.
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

#endif
