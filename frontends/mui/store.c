/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See store.h.
 */

#include "store.h"

#include "tg_gui_frontend.h"

#include <string.h>

/* The number that n hexadecimal digits are, 0 = there are others. */
static int store_hex(const char *text, int n, unsigned long *value)
{
    static const char digits[] = "0123456789abcdef";
    int i;

    *value = 0UL;
    for (i = 0; i < n; ++i) {
        const char *at = text[i] != '\0' ? strchr(digits, text[i]) : 0;

        if (at == 0) {
            return 0;
        }
        *value = *value << 4 | (unsigned long)(at - digits);
    }
    return 1;
}

int store_kind(const char *name, unsigned long *id_hi, unsigned long *id_lo)
{
    static const struct {
        const char *end;
        int kind;
    } ends[] = {{".jpg", STORE_SMALL},  {"-t.jpg", STORE_SMALL},
                {".pgc", STORE_SMALL},  {"-l.jpg", STORE_LARGE},
                {"-f.jpg", STORE_LARGE}, {"-o.jpg", STORE_LARGE},
                {"-c.jpg", STORE_LARGE}, {"-d.jpg", STORE_LARGE},
                {"-x.jpg", STORE_LARGE}, {"-y.jpg", STORE_LARGE},
                {"-w.jpg", STORE_LARGE},
                {"-l.pgc", STORE_LARGE}, {"-f.pgc", STORE_LARGE},
                {"-m.dat", STORE_MOVES}, {"-m.part", STORE_MOVES}};
    size_t len = strlen(name);
    unsigned long skip;
    int k;

    *id_hi = *id_lo = 0UL;
    if (len < 18U || strncmp(name, "tg", 2U) != 0) {
        return STORE_NOT;
    }
    if (strcmp(name + len - 4U, ".mp4") == 0) { /* files_shown_name's */
        for (k = 2; k < (int)len - 4; ++k) {
            if (!store_hex(name + k, 1, &skip)) {
                return STORE_NOT;
            }
        }
        return len <= 31U ? STORE_FILM : STORE_NOT;
    }
    if (len < 24U || !store_hex(name + 4, 8, id_hi) ||
        !store_hex(name + 12, 8, id_lo)) {
        return STORE_NOT;
    }
    if (strncmp(name, "tgav", 4U) == 0) { /* .pid goes with its .jpg */
        return strcmp(name + 20, ".jpg") == 0 ||
                       strcmp(name + 20, ".rgb") == 0
                   ? STORE_FACE
                   : STORE_NOT;
    }
    for (k = 0; strncmp(name, "tgph", 4U) == 0 &&
                k < (int)(sizeof(ends) / sizeof(ends[0])); ++k) {
        size_t n = strlen(ends[k].end);

        if (strncmp(name + 20, ends[k].end, n) == 0 &&
            (name[20U + n] == '\0' ||
             strcmp(name + 20U + n, ".part") == 0)) {
            return ends[k].kind;
        }
    }
    return STORE_NOT;
}

const char *tg_gui_window_picture_drawer(const char *name)
{
    unsigned long hi;
    unsigned long lo;
    int kind = store_kind(name, &hi, &lo);

    return kind == STORE_NOT ? 0 : kind == STORE_FACE ? "avatars" : "photos";
}
