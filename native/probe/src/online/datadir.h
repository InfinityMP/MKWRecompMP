// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The mod's data folder (%LOCALAPPDATA%\mkwmp, $XDG_DATA_HOME/mkwmp or ~/.local/share/mkwmp; MKWMP_DATA_DIR wins, for
// tests), and the one-time removal of what the retired Nextendo provider (removed in 2.0.7) left there.
#ifndef MKWMP_DATADIR_H
#define MKWMP_DATADIR_H

#include <stddef.h>

// The path of name in the mod's data folder (made when it is not there). 1 on success. Reads no file.
int mkwmp_data_path(char *out, size_t cap, const char *name);
// Tests: the folder to use instead (NULL or "": the usual one again). Before the core starts.
void mkwmp_data_dir_set(const char *dir);

// Once per process, on the online core's worker (its first tick): the Nextendo sign-in's protected files
// (nextendo-<hash>.dat, the launcher's nextendo.dat), the cached pictures of nextendo-avatars/ with their index, and the
// nx_* settings. Nothing is read from those files. Before online_core_start; 1 registered.
int mkwmp_forget_nextendo_register(void);
// The work itself, for tests (the core's worker in the mod). Returns how many files went.
int mkwmp_forget_nextendo_now(void);

#endif
