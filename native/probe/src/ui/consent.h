// The consent to the server's privacy policy as the mod's own first-run welcome shows it (ui/page_welcome.c, its last
// step). Options > Account (page_account.c, NPLN's shared page) has the consent, the policy and the notes in its Privacy
// part; the mod has no Privacy page of its own.
#ifndef MKWMP_UI_CONSENT_H
#define MKWMP_UI_CONSENT_H

#include "../online/core.h"
#include "ui.h"

// 1 when the consent holds on the server in use as far as this device knows: consent18 is set, and a server that keeps
// consent and said at the last sign-in that it has none from this player (or for the policy it has now) wins over the
// local flag (Launcher.Privacy.cs). Pure over the snapshot.
int mkwmp_consent_accepted(const OnlineSnapshot *s);

// The consent's rows: the paragraphs the player consents to and the line about the saved races (privacy.p1..p4, as
// Options > Account shows them), a row that opens the server's policy in the browser, the switch and how the last
// consent action ended. prefix makes the ids ("wl": wl.read, wl.consent, wl.withdraw). The switch is disabled until
// there is a profile on the server to keep the consent with. Withdrawing asks first (MkwUiBuilder.ask) where the
// runtime has it. The UI thread only.
void mkwmp_consent_rows(const MkwUiBuilder *b, const OnlineSnapshot *s, const char *prefix);

// Forgets a question left up (a new UI: called when the welcome registers).
void mkwmp_consent_reset(void);

#endif
