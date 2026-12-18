// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The one-time removal of the retired "Previous Races" history (gone after 2.0.11): races/races.json (and a
// races.json.tmp a write left) in each folder the mod kept it in, then that races folder when nothing else is in it.
// Nothing is read from those files.
#ifndef MKWMP_ONLINE_RACES_CLEANUP_H
#define MKWMP_ONLINE_RACES_CLEANUP_H

#include <stddef.h>

// The folders: the mod's data folder (online/datadir.h: MKWMP_DATA_DIR when set, else the user's data folder) and
// runtime_dir, the runtime's folder for this mod's files (mkw_ui.h MkwUiApi.data_dir; NULL or "": none). File work:
// call it on the online core's worker, never on a game thread. Returns how many files went (the folders not counted).
int races_cleanup_now(const char *runtime_dir);

#endif
