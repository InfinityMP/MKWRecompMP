// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The saved account secret (the "pin" setting and the account store's entry): a 6-digit PIN, or since Discord
// sign-in a device key "d.<8 hex>.<32 hex>" (43 characters today, up to 47 allowed). The servers take either wherever
// a PIN goes (presence, tokens, seat join, profile delete), so the mod's own code only carries it: every buffer that
// holds it is MKWMP_PIN_MAX bytes, and nothing here truncates or rejects a device key. The one exception is a
// register/restore call (POST /profiles with a pin): only a 6-digit PIN may re-create a purged profile, so a device
// key never goes there (mkwmp_pin_is_six_digits).
#ifndef MKWMP_PIN_H
#define MKWMP_PIN_H

enum { MKWMP_PIN_MAX = 48 };   // a PIN or a device key d.<8hex>.<32hex>, with room (and the NUL)

// 1 when pin is exactly six digits: the only form a restore of a purged profile may send.
static inline int mkwmp_pin_is_six_digits(const char *pin) {
    if (!pin) return 0;
    for (int i = 0; i < 6; i++)
        if (pin[i] < '0' || pin[i] > '9') return 0;
    return pin[6] == 0;
}

#endif
