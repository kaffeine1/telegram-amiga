/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See saves.h.
 */

#include "saves.h"

#include "column.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

static tg_gui_saved saves_file[SAVES_MAX];
static int saves_count;

const char *saves_title(void)
{
    return TG_STR(MSG_X_DOWNLOADS);
}

const char *saves_name(const char *path)
{
    const char *name = path;

    for (; *path != '\0'; ++path) {
        name = *path == '/' || *path == ':' ? path + 1 : name;
    }
    return name;
}

void saves_list(settings *set, const tg_gui_saved *file, int count)
{
    static char subs[SAVES_MAX][96];
    int k;

    if (count == 0) {
        settings_add(set, DV_INFO_FIELD, 0, -1, TG_STR(MSG_X_NO_DOWNLOADS))
            ->sub = "";
    }
    for (k = 0; k < count && k < SAVES_MAX; ++k) {
        const char *name = saves_name(file[k].path);
        dv_info_row *row =
            settings_add(set, DV_INFO_TILE, SAVES_FILE + k, -1, name);
        char size[32];

        dv_send_size(size, file[k].size);
        sprintf(subs[k], "%.31s%s%.60s", size,
                file[k].chat[0] != '\0' ? ", " : "", file[k].chat);
        row->sub = subs[k];
        column_suffix(row, name);
    }
}

void saves_rows(settings *set)
{
    saves_count = tg_gui_session_saved_list(saves_file, SAVES_MAX);
    saves_list(set, saves_file, saves_count);
}

const tg_gui_saved *saves_at(const settings *set, int id)
{
    return set->page == SAVES_PAGE && id >= SAVES_FILE &&
                   id < SAVES_FILE + saves_count
               ? &saves_file[id - SAVES_FILE]
               : 0;
}
