// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The retired race history's files: see races_cleanup.h.
#include "races_cleanup.h"

#include "../plat.h"
#include "datadir.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define SEP "\\"
static int remove_empty_folder(const char *dir) {
    wchar_t w[1024];
    return MultiByteToWideChar(CP_UTF8, 0, dir, -1, w, 1024) > 0 && RemoveDirectoryW(w);
}
#else
#include <unistd.h>
#define SEP "/"
static int remove_empty_folder(const char *dir) { return rmdir(dir) == 0; }
#endif

// <dir>'s races.json and races.json.tmp, then <dir> itself when it is empty. How many files went.
static int clean(const char *dir) {
    static const char *const kFiles[] = {"races.json", "races.json.tmp"};
    char path[1100];
    int n = 0;
    if (!dir || !dir[0]) return 0;
    for (size_t i = 0; i < sizeof kFiles / sizeof kFiles[0]; i++)
        if (snprintf(path, sizeof path, "%s" SEP "%s", dir, kFiles[i]) < (int)sizeof path && plat_file_stamp(path, NULL, NULL) &&
            plat_remove(path))
            n++;
    remove_empty_folder(dir);   // fails, as it should, when it is not there or holds anything else
    return n;
}

int races_cleanup_now(const char *runtime_dir) {
    char own[900] = "", runtime[900] = "";
    int n = 0;
    if (mkwmp_data_path(own, sizeof own, "races")) n = clean(own);
    else own[0] = 0;
    if (runtime_dir && runtime_dir[0] && snprintf(runtime, sizeof runtime, "%s" SEP "races", runtime_dir) < (int)sizeof runtime) {
#ifdef _WIN32
        for (char *p = runtime; *p; p++)
            if (*p == '/') *p = '\\';
#endif
        if (strcmp(runtime, own)) n += clean(runtime);
    }
    return n;
}
