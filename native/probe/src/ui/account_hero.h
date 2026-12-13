// The Account page's hero (npln inf_ui.h's InfHero) in the runtime's builder: a full-width banner drawn on a canvas
// under a dark column: the Infinity art drifting slowly, then either the logo breathing in its halo (the welcome) or
// the player's round avatar with a glowing ring in the state's colour and sparks circling it (popping in when it
// appears), and the name and the line under it as the runtime's own text. A runtime without columns: a card with the
// avatar. UI thread only.
#ifndef MKWMP_UI_ACCOUNT_HERO_H
#define MKWMP_UI_ACCOUNT_HERO_H

#include "../mkw_ui.h"
#include "infinity/inf_ui.h"

// One build's hero. opened: the page just came on screen (the art is read, the face pops in again).
void mkwmp_account_hero(const MkwUiBuilder *b, const InfHero *h, int opened);

#endif
