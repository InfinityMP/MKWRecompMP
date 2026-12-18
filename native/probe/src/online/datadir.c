// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
// The mod's data folder and the removal of the retired Nextendo provider's files: see datadir.h.
#include "datadir.h"

#include "../plat.h"
#include "upd_crypto.h"
#include "core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif

static char g_dir_set[900];   // mkwmp_data_dir_set: set before any thread asks

void mkwmp_data_dir_set(const char *dir) { snprintf(g_dir_set, sizeof g_dir_set, "%s", dir ? dir : ""); }

int mkwmp_data_path(char *out, size_t cap, const char *name) {
    char dir[900];
    if (g_dir_set[0]) snprintf(dir, sizeof dir, "%s", g_dir_set);
    else if (!plat_getenv("MKWMP_DATA_DIR", dir, sizeof dir) || !dir[0]) {
        if (!plat_user_data_dir(dir, sizeof dir, "mkwmp")) return 0;
    }
    size_t n = strlen(dir);
    while (n > 1 && (dir[n - 1] == '/' || dir[n - 1] == '\\')) dir[--n] = 0;
    if (!plat_mkdirs(dir)) return 0;
    return snprintf(out, cap, "%s" SEP "%s", dir, name) < (int)cap;
}

// The name the Nextendo sign-in gave an account's protected file: "nextendo-" and the first 16 hex digits of the
// SHA-256 of "mkwmp nextendo vault <pid>" (no pid on disk).
static void vault_name(const char *pid, char *out, size_t cap) {
    static const char kHex[] = "0123456789abcdef";
    char key[64];
    int n = snprintf(key, sizeof key, "mkwmp nextendo vault %lld", strtoll(pid, NULL, 10));
    UpdSha256 s;
    uint8_t d[32];
    upd_sha256_init(&s);
    upd_sha256_update(&s, key, (size_t)n);
    upd_sha256_final(&s, d);
    char id[17];
    for (int i = 0; i < 16; i++) id[i] = kHex[(d[i / 2] >> (i % 2 ? 0 : 4)) & 15];
    id[16] = 0;
    snprintf(out, cap, "nextendo-%s.dat", id);
}

static int gone(const char *name) {
    char path[1100];
    if (!mkwmp_data_path(path, sizeof path, name) || !plat_file_stamp(path, NULL, NULL)) return 0;
    return plat_remove(path);
}

int mkwmp_forget_nextendo_now(void) {
    int n = 0;
    char pid[24] = "", play_on[16] = "";
    online_core_setting_get("nx_pid", pid, sizeof pid);
    if (strtoll(pid, NULL, 10) > 0) {
        char name[48];
        vault_name(pid, name, sizeof name);
        n += gone(name);
    }
    n += gone("nextendo.dat");
    // the pictures: each one the index names ("<id> <key> <content> ..." per line; content "-": no file), then the index
    char index[1100];
    if (mkwmp_data_path(index, sizeof index, "nextendo-avatars" SEP "index.txt") && plat_file_stamp(index, NULL, NULL)) {
        enum { INDEX_MAX = 64 * 1024 };
        char *text = malloc(INDEX_MAX);
        long got = text ? plat_read_file(index, text, INDEX_MAX - 1) : -1;
        if (got > 0) {
            text[got] = 0;
            for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
                char id[24], key[24], content[24], name[120];
                if (sscanf(line, "%23s %23s %23s", id, key, content) != 3 || !strcmp(content, "-")) continue;
                if (strchr(id, '/') || strchr(id, '\\') || strchr(key, '/') || strchr(key, '\\') || strchr(content, '/') ||
                    strchr(content, '\\') || strstr(id, "..") || strstr(key, "..") || strstr(content, ".."))
                    continue;   // never a path out of the folder
                snprintf(name, sizeof name, "nextendo-avatars" SEP "%s-%s-%s.img", id, key, content);
                n += gone(name);
            }
        }
        free(text);
        n += plat_remove(index);
    }
    static const char *const keys[] = {"nx_pid", "nx_username", "nx_friend_code", "nx_show_online"};
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        char v[8] = "";
        if (online_core_setting_get(keys[i], v, sizeof v) && v[0]) online_core_setting_set(keys[i], "");
    }
    if (online_core_setting_get("play_on", play_on, sizeof play_on) && !strcmp(play_on, "nextendo"))
        online_core_setting_set("play_on", "mkwmp");
    if (n) online_core_log("nextendo: %d file(s) the retired provider left were removed", n);
    return n;
}

static volatile int32_t g_done;
static void tick(void) {
    if (!plat_xchg(&g_done, 1)) mkwmp_forget_nextendo_now();
}
int mkwmp_forget_nextendo_register(void) { return online_core_on_tick(tick); }
