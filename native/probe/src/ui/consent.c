// The welcome's consent rows: see consent.h. The consent itself is account_set_consent's (online/account.c): the
// server's answer wins over the local flag.
//
// Every string here is in kEn below, by id; T() gives the text in the menu language (strings.h).
#include "consent.h"

#include "../online/account.h"
#include "account_text.h"

#include <stdio.h>
#include <string.h>

enum {
    S_NONE,
    S_P1, S_P2, S_P3, S_P4, S_READ, S_READ_DESC, S_SWITCH, S_CAPTION_ON, S_CAPTION_OFF, S_NO_PROFILE, S_WITHDRAW_TITLE,
    S_WITHDRAW_BODY, S_WITHDRAW_YES, S_BUSY,
    S_COUNT
};

static const char *const kEn[S_COUNT] = {
    [S_NONE] = "",
    // (page_account.c's u_privacy_notes says the same four under Options > Account's consent switch)
    [S_P1] = K("privacy.p1", "MKWRecompMP's online play, friends and voice chat are for adults: you must be 18 or older."),
    [S_P2] = K("privacy.p2", "The server keeps your gamertag, a hash of your PIN, your friends and any report you file. Unused gamertags "
             "are deleted after a month; you can delete yours any time (Options > Account)."),
    [S_P3] = K("privacy.p3", "Voice chat works only in private rooms, relayed live to the players in your room; a camera you turn on is "
             "shown only to mutual friends there. Neither is ever recorded."),
    [S_P4] = K("privacy.p4", "On this device the mod keeps your last 5 races for 48 hours: the players you raced with. They are never sent "
             "to any server."),
    [S_READ] = K("privacy.read", "Read the Privacy Policy"),
    [S_READ_DESC] = K("privacy.read_desc", "The policy of your server, in full."),
    [S_SWITCH] = K("privacy.switch", "I'm 18 or older and I accept the privacy policy"),
    [S_CAPTION_ON] = K("privacy.caption_on", "Kept by this server with your profile. Turn it off to withdraw: friends, voice and seats then stop "
                     "until you accept again."),
    [S_CAPTION_OFF] = K("privacy.caption_off", "This server has no consent from you for its current privacy policy. Friends, voice and a seat wait "
                      "for it."),
    [S_NO_PROFILE] = K("privacy.no_profile", "Register a gamertag first: the server keeps your consent with your profile."),
    [S_WITHDRAW_TITLE] = K("privacy.withdraw_title", "Withdraw your consent?"),
    [S_WITHDRAW_BODY] = K("privacy.withdraw_body", "Friends, voice chat and seats on {host} stop until you accept the privacy policy again. Your "
                        "profile stays."),
    [S_WITHDRAW_YES] = K("privacy.withdraw_yes", "Withdraw"),
    [S_BUSY] = K("privacy.busy", "Asking the server..."),
};

static const char *T(int id) { return id > 0 && id < S_COUNT && kEn[id] ? mkwmp_str(kEn[id]) : ""; }

// tmpl with {host} filled in.
static void fill(char *out, size_t cap, const char *tmpl, const char *host) {
    size_t k = 0;
    if (!cap) return;
    while (*tmpl && k + 1 < cap) {
        if (strncmp(tmpl, "{host}", 6)) {
            out[k++] = *tmpl++;
            continue;
        }
        for (const char *with = host ? host : ""; *with && k + 1 < cap; with++)
            out[k++] = (unsigned char)*with >= 0x20 ? *with : ' ';
        tmpl += 6;
    }
    out[k] = 0;
}

int mkwmp_consent_accepted(const OnlineSnapshot *s) {
    if (!s->consent) return 0;
    return !(s->acct.privacy_known && s->acct.privacy_enforced && !s->acct.privacy_accepted);
}

static int g_withdraw;   // the question is up (the UI thread's)

void mkwmp_consent_reset(void) { g_withdraw = 0; }

void mkwmp_consent_rows(const MkwUiBuilder *b, const OnlineSnapshot *s, const char *prefix) {
    char id[80], host[200], text[400];
    const OnlineAccount *a = &s->acct;
    mkwmp_account_where(s, host, sizeof host);
    b->text(b, MKW_UI_TONE_NORMAL, T(S_P1));
    b->text(b, MKW_UI_TONE_NORMAL, T(S_P2));
    b->text(b, MKW_UI_TONE_NORMAL, T(S_P3));
    b->text(b, MKW_UI_TONE_NORMAL, T(S_P4));
    // the policy is the one of whoever keeps the account, read in the browser (Options > Account shows it in the menu)
    snprintf(id, sizeof id, "%s.read", prefix);
    if (b->row_action(b, id, T(S_READ), NULL, T(S_READ_DESC)) && s->accounts[0]) {
        char at[300], url[320];
        seatapi_untag(s->accounts, at, sizeof at);
        snprintf(url, sizeof url, "%s/privacy", at);
        ui_open_url(url);
    }
    int has_account = seatapi_name_ok(s->name) && s->has_pin && s->server[0];
    int busy = a->busy != 0;
    int accepted = mkwmp_consent_accepted(s);
    int in_game = mkwmp_setup_locked(b);   // the game went online with it: fixed this run

    // how the last consent action ended (exactly one line under the switch)
    if (busy) b->busy(b, T(S_BUSY));
    else if (a->op == ACCOUNT_OP_CONSENT && a->seq) {
        mkwmp_account_result_line(a->result, a->op, a->about, host, a->retry_after, a->detail, text, sizeof text);
        if (text[0]) b->text(b, account_failed(a->result) ? MKW_UI_TONE_ERROR : MKW_UI_TONE_OK, text);
    }
    if (!has_account) b->text(b, MKW_UI_TONE_WARN, T(S_NO_PROFILE));

    // (in a game that went online it can still be given: a new policy, or a seat refused for it, waits for that)
    b->disabled(b, busy || !has_account || (in_game && accepted));
    int on = accepted;
    snprintf(id, sizeof id, "%s.consent", prefix);
    if (b->row_toggle(b, id, T(S_SWITCH), T(accepted ? S_CAPTION_ON : S_CAPTION_OFF), &on)) {
        if (on) account_set_consent(1, NULL);   // the server's current policy
        else if (MKW_UI_HAS(b, MkwUiBuilder, ask) && b->ask) g_withdraw = 1;
        else account_set_consent(0, NULL);   // no question on this runtime: the switch is the answer
    }
    b->disabled(b, 0);

    if (g_withdraw) {
        const char *answers[] = {T(S_WITHDRAW_YES)};
        fill(text, sizeof text, T(S_WITHDRAW_BODY), host);
        snprintf(id, sizeof id, "%s.withdraw", prefix);
        int r = MKW_UI_HAS(b, MkwUiBuilder, ask) && b->ask
                    ? b->ask(b, id, T(S_WITHDRAW_TITLE), text, answers, 1, MKW_UI_BUTTON_DANGER)
                    : -1;
        if (r) {
            g_withdraw = 0;
            if (r == 1) account_set_consent(0, NULL);
        }
    }
}
