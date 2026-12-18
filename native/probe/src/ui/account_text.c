// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The account's lines for the pages that speak of it: see account_text.h. They were Options > Profile's, which
// Options > Account (page_account.c) replaced; the keys keep their "profile." names so the catalogs keep their texts.
//
// Every string is in kEn below, by id; T() gives the text in the menu language (strings.h).
#include "account_text.h"

#include "../online/account.h"
#include "../online/core.h"
#include "../mkwmp_pin.h"
#include "discord_link.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

// ---- strings
enum {
    S_NONE,
    // how an action ended
    S_REGISTERED, S_SIGNED_IN, S_RESTORED, S_PIN_KEPT, S_DELETED, S_SIGNED_OUT, S_CONSENT_STORED, S_CONSENT_HERE,
    S_CONSENT_WITHDRAWN,
    S_E_NAME_RULE, S_E_PIN_RULE, S_E_NO_SERVER, S_E_NO_ACCOUNT, S_E_IN_GAME, S_E_BUSY, S_E_NAME_TAKEN,
    S_E_NAME_RESERVED, S_E_EXPIRED_TAKEN, S_E_PIN_WRONG, S_E_NOT_REGISTERED, S_E_BANNED, S_E_RATE_LIMITED,
    S_E_NAME_IN_USE, S_E_PRIVACY_REQUIRED, S_E_PRIVACY_VERSION, S_E_DISCORD_REQUIRED, S_E_SIGNED_OUT, S_E_UNREACHABLE, S_E_BAD_ANSWER,
    S_E_SERVER, S_E_REFUSED, S_E_NOT_SAVED, S_E_PIN_NOT_SAVED, S_E_CONSENT_NOT_STORED,
    S_COUNT
};

static const char *const kEn[S_COUNT] = {
    [S_NONE] = "",
    [S_REGISTERED] = K("profile.registered", "{name} is registered on {server}. This is its PIN."),
    [S_SIGNED_IN] = K("profile.signed_in", "Signed in as {name}."),
    [S_RESTORED] = K("profile.restored", "{name} had expired on the server: it is registered again with your PIN."),
    [S_PIN_KEPT] = K("profile.pin_kept", "The server could not be asked right now. The PIN is kept and tried the next time you go online."),
    [S_DELETED] = K("profile.deleted", "Profile deleted. Pick a gamertag to create a new one."),
    [S_SIGNED_OUT] = K("profile.signed_out", "Signed out on this device. The profile is still on the server."),
    [S_CONSENT_STORED] = K("profile.consent_stored", "Your consent is stored on the server."),
    [S_CONSENT_HERE] = K("profile.consent_here", "Your consent is kept on this device."),
    [S_CONSENT_WITHDRAWN] = K("profile.consent_withdrawn", "Your consent is withdrawn."),
    [S_E_NAME_RULE] = K("profile.e_name_rule", "3-16 letters, digits, - or _ (no spaces)"),
    [S_E_PIN_RULE] = K("profile.e_pin_rule", "A PIN has 6 digits."),
    [S_E_NO_SERVER] = K("profile.e_no_server", "Choose a server first (Options > Account)."),
    [S_E_NO_ACCOUNT] = K("profile.e_no_account", "Register your gamertag, or enter its 6-digit PIN"),
    [S_E_IN_GAME] = K("profile.e_in_game", "Close the game to change your profile."),
    [S_E_BUSY] = K("profile.e_busy", "Wait for the server's answer."),
    [S_E_NAME_TAKEN] = K("profile.e_name_taken", "That gamertag is registered. If it's yours, enter its PIN."),
    [S_E_NAME_RESERVED] = K("profile.e_name_reserved", "That gamertag is set aside on this server. If it is yours, enter its PIN."),
    [S_E_EXPIRED_TAKEN] = K("profile.e_expired_taken", "{name} expired on the server and someone else registered it: pick another gamertag"),
    [S_E_PIN_WRONG] = K("profile.e_pin_wrong", "Wrong PIN for this gamertag"),
    [S_E_NOT_REGISTERED] = K("profile.e_not_registered", "Register this gamertag first"),
    [S_E_BANNED] = K("profile.e_banned", "This server does not let this gamertag or this connection in (banned)."),
    [S_E_RATE_LIMITED] = K("profile.e_rate_limited", "Too many tries. Wait {n} min, then try again."),
    [S_E_NAME_IN_USE] = K("profile.e_name_in_use", "This gamertag is online from somewhere else right now."),
    [S_E_PRIVACY_REQUIRED] = K("profile.e_privacy_required", "Confirm you're 18 or older and accept the privacy policy (Options > Account)"),
    [S_E_PRIVACY_VERSION] = K("profile.e_privacy_version", "The privacy policy changed: read it again before you accept."),
    [S_E_SIGNED_OUT] = K("profile.e_signed_out", "The sign-in lapsed: try again."),
    [S_E_UNREACHABLE] = K("profile.e_unreachable", "Server unreachable: retry"),
    [S_E_BAD_ANSWER] = K("profile.e_bad_answer", "The answer was not an MKWRecompMP server's: check the server (Options > Account)."),
    [S_E_SERVER] = K("profile.e_server", "The server is in trouble right now: try again later."),
    [S_E_REFUSED] = K("profile.e_refused", "The server refused: {detail}"),
    [S_E_NOT_SAVED] = K("profile.e_not_saved", "The settings could not be written: nothing was saved."),
    [S_E_PIN_NOT_SAVED] = K("profile.e_pin_not_saved", "{name} is registered, but the settings could not be written: write this PIN down now."),
    [S_E_CONSENT_NOT_STORED] = K("profile.e_consent_not_stored", "The server could not store your answer: try again."),
};

static const char *T(int id) {
    if (id == S_E_DISCORD_REQUIRED) return mkwmp_discord_link_text();   // the page "discord-link"'s line (page_community.c)
    return id > 0 && id < S_COUNT && kEn[id] ? mkwmp_str(kEn[id]) : "";
}

static int result_string(int result, int op) {
    switch (result) {
    case ACCOUNT_REGISTERED: return S_REGISTERED;
    case ACCOUNT_SIGNED_IN: return S_SIGNED_IN;
    case ACCOUNT_RESTORED: return S_RESTORED;
    case ACCOUNT_PIN_KEPT: return S_PIN_KEPT;
    case ACCOUNT_DELETED: return S_DELETED;
    case ACCOUNT_SIGNED_OUT: return S_SIGNED_OUT;
    case ACCOUNT_CONSENT_STORED: return S_CONSENT_STORED;
    case ACCOUNT_CONSENT_HERE: return S_CONSENT_HERE;
    case ACCOUNT_CONSENT_WITHDRAWN: return S_CONSENT_WITHDRAWN;
    case ACCOUNT_E_NAME_INVALID: return S_E_NAME_RULE;
    case ACCOUNT_E_PIN_INVALID: return S_E_PIN_RULE;
    case ACCOUNT_E_NO_SERVER: return S_E_NO_SERVER;
    case ACCOUNT_E_NO_ACCOUNT: return S_E_NO_ACCOUNT;
    case ACCOUNT_E_IN_GAME: return S_E_IN_GAME;
    case ACCOUNT_E_BUSY: return S_E_BUSY;
    case ACCOUNT_E_NAME_TAKEN: return S_E_NAME_TAKEN;
    case ACCOUNT_E_NAME_RESERVED: return S_E_NAME_RESERVED;
    case ACCOUNT_E_EXPIRED_TAKEN: return S_E_EXPIRED_TAKEN;
    case ACCOUNT_E_PIN_WRONG: return S_E_PIN_WRONG;
    case ACCOUNT_E_NOT_REGISTERED: return S_E_NOT_REGISTERED;
    case ACCOUNT_E_BANNED: return S_E_BANNED;
    case ACCOUNT_E_RATE_LIMITED: return S_E_RATE_LIMITED;
    case ACCOUNT_E_NAME_IN_USE: return S_E_NAME_IN_USE;
    case ACCOUNT_E_PRIVACY_REQUIRED: return S_E_PRIVACY_REQUIRED;
    case ACCOUNT_E_PRIVACY_VERSION: return S_E_PRIVACY_VERSION;
    case ACCOUNT_E_DISCORD_REQUIRED: return S_E_DISCORD_REQUIRED;
    case ACCOUNT_E_SIGNED_OUT: return S_E_SIGNED_OUT;
    case ACCOUNT_E_UNREACHABLE: return S_E_UNREACHABLE;
    case ACCOUNT_E_BAD_ANSWER: return S_E_BAD_ANSWER;
    case ACCOUNT_E_SERVER: return S_E_SERVER;
    case ACCOUNT_E_REFUSED: return S_E_REFUSED;
    case ACCOUNT_E_NOT_SAVED: return op == ACCOUNT_OP_REGISTER ? S_E_PIN_NOT_SAVED : S_E_NOT_SAVED;
    case ACCOUNT_E_CONSENT_NOT_STORED: return S_E_CONSENT_NOT_STORED;
    default: return S_NONE;   // ACCOUNT_NONE, ACCOUNT_SERVER_SET: nothing to say
    }
}

const char *mkwmp_account_result_text(int result, int op) { return T(result_string(result, op)); }

// tmpl with {name}, {server}, {n} and {detail} filled in (the launcher's catalogs use the same braces).
static void fill(char *out, size_t cap, const char *tmpl, const char *name, const char *server, int n, const char *detail) {
    size_t k = 0;
    if (!cap) return;
    while (*tmpl && k + 1 < cap) {
        const char *with = NULL;
        char num[16];
        size_t skip = 0;
        if (!strncmp(tmpl, "{name}", 6)) with = name ? name : "", skip = 6;
        else if (!strncmp(tmpl, "{server}", 8)) with = server ? server : "", skip = 8;
        else if (!strncmp(tmpl, "{detail}", 8)) with = detail ? detail : "", skip = 8;
        else if (!strncmp(tmpl, "{n}", 3)) snprintf(num, sizeof num, "%d", n), with = num, skip = 3;
        if (!with) {
            out[k++] = *tmpl++;
            continue;
        }
        for (; *with && k + 1 < cap; with++)
            out[k++] = (unsigned char)*with >= 0x20 ? *with : ' ';   // one line: a server's words may hold anything
        tmpl += skip;
    }
    out[k] = 0;
}

void mkwmp_account_result_line(int result, int op, const char *name, const char *server, int retry_after,
                               const char *detail, char *out, size_t cap) {
    int minutes = retry_after > 0 ? (retry_after + 59) / 60 : 1;
    fill(out, cap, mkwmp_account_result_text(result, op), name, server, minutes, detail && *detail ? detail : "-");
}

void mkwmp_account_where(const struct OnlineSnapshot *s, char *out, size_t cap) {
    char base[300];
    seatapi_untag(s->accounts, base, sizeof base);
    if (s->identity_name[0]) snprintf(out, cap, "%s", s->identity_name);
    else account_server_host(base[0] ? base : s->server, out, cap);
}

int mkwmp_account_ready(void) {
    char pin[MKWMP_PIN_MAX], name[64], consent[8];   // a PIN or a device key
    if (!online_core_setting_get("pin", pin, sizeof pin)) pin[0] = 0;
    if (!online_core_setting_get("pin_name", name, sizeof name)) name[0] = 0;
    if (!online_core_setting_get("consent18", consent, sizeof consent)) consent[0] = 0;
    return seatapi_name_ok(name) && seatapi_pin_ok(pin) && !strcmp(consent, "1");
}
