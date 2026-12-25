/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See loads.h.
 */

#include "loads.h"

#include "notices.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    int photos[LOADS_KINDS];
    int files[LOADS_KINDS]; /* megabytes */
    int from;
} loads = {{1, 1, 1}, {0, 0, 0}, 0};

/* A slow line and a small disk: no files, till they are asked for. */
static const int loads_sizes[] = {0, 1, 2, 5, 10, 20, 50, 100};
#define LOADS_SIZES ((int)(sizeof(loads_sizes) / sizeof(loads_sizes[0])))

void loads_begin(void)
{
    int k;

    for (k = 0; k < LOADS_KINDS; ++k) {
        loads.photos[k] = 1;
        loads.files[k] = 0;
    }
}

int loads_kind(const tg_gui_state *state)
{
    const tg_gui_chat *chat = &state->open_chat;

    if (!chat->is_group) {
        return LOADS_PEOPLE;
    }
    return chat->kind == TG_MTPROTO_PEER_KIND_BROADCAST ||
                   (state->channel & TG_GUI_CHANNEL_BROADCAST) != 0
               ? LOADS_CHANNELS
               : LOADS_GROUPS;
}

int loads_photos(int kind)
{
    return kind < 0 || kind >= LOADS_KINDS || loads.photos[kind];
}

int loads_files(int kind)
{
    return kind < 0 || kind >= LOADS_KINDS ? 0 : loads.files[kind];
}

int loads_wants(const tg_gui_state *state, const tg_gui_message *m)
{
    int most = loads_files(loads_kind(state));
    long mb;

    if (most == 0 || !m->has_document || m->resend_kind != 0 ||
        m->id == 0UL) {
        return 0;
    }
    mb = dv_file_mb(m);
    return mb >= 0L && mb < (long)most;
}

/* "on,off,on", or one for all of them. */
static void loads_read_photos(const char *at)
{
    int on = 1;
    int k;

    for (k = 0; k < LOADS_KINDS; ++k) {
        if (at != 0) {
            on = strncmp(at, "off", 3U) != 0;
            at = strchr(at, ',');
            at += at != 0;
        }
        loads.photos[k] = on;
    }
}

static void loads_read_files(const char *at)
{
    int size;
    int k;
    int n;

    for (k = 0; k < LOADS_KINDS && at != 0; ++k) {
        size = atoi(at);
        for (n = LOADS_SIZES - 1; n > 0 && loads_sizes[n] > size; --n) {
        }
        loads.files[k] = loads_sizes[n];
        at = strchr(at, ',');
        at += at != 0;
    }
}

int loads_read(const char *line)
{
    if (strncmp(line, "loads=", 6U) == 0) {
        loads_read_photos(line + 6);
        return 1;
    }
    if (strncmp(line, "files=", 6U) == 0) {
        loads_read_files(line + 6);
        return 1;
    }
    return 0;
}

void loads_write(char *out)
{
    const int *on = loads.photos;

    /* one word when it says all, as the versions before understand it */
    out += sprintf(out, "loads=%s", on[0] ? "on" : "off");
    if (on[1] != on[0] || on[2] != on[0]) {
        out += sprintf(out, ",%s,%s", on[1] ? "on" : "off",
                       on[2] ? "on" : "off");
    }
    sprintf(out, "\nfiles=%d,%d,%d\n", loads.files[0], loads.files[1],
            loads.files[2]);
}

const char *loads_title(void)
{
    return TG_STR(MSG_X_AUTO_LOADS);
}

int loads_back(void)
{
    return loads.from;
}

void loads_door(settings *set)
{
    (void)settings_add(set, DV_INFO_LINE, LOADS_PAGE, -1, loads_title());
}

static void loads_size(char *out, unsigned long size, int mb)
{
    if (mb == 0) {
        tg_locale_format(out, size, "%s", TG_STR(MSG_W_V_OFF));
    } else {
        tg_locale_format(out, size, TG_STR(MSG_X_UP_TO_MB), mb);
    }
}

void loads_rows(settings *set)
{
    int k;

    for (k = 0; k < LOADS_KINDS; ++k) {
        dv_info_row *row;

        if (k > 0) {
            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        }
        (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                           notices_title(NOTICES_PEOPLE + k));
        settings_add(set, DV_INFO_SWITCH, LOADS_PHOTOS + k, DV_ICON_PHOTO,
                     TG_STR(MSG_W_KIND_PHOTOS))
            ->on = loads.photos[k];
        row = settings_add(set, DV_INFO_LINE, LOADS_FILES + k, DV_ICON_FILE,
                           TG_STR(MSG_W_KIND_FILES));
        row->on = 1;
        loads_size(row->value, sizeof(row->value), loads.files[k]);
    }
}

int loads_is(const settings *set, int id)
{
    return id >= LOADS_PAGE && id <= LOADS_LAST &&
           !notices_is_page(set->page);
}

int loads_do(settings *set, int id)
{
    int k;

    if (id == LOADS_PAGE) {
        loads.from = set->page;
        set->page = id;
        return SETTINGS_DONE;
    }
    if (id < LOADS_FILES) {
        loads.photos[id - LOADS_PHOTOS] = !loads.photos[id - LOADS_PHOTOS];
        return SETTINGS_SHOWN;
    }
    set->id = id;
    set->now = 0;
    set->choices = LOADS_SIZES;
    for (k = 0; k < LOADS_SIZES; ++k) {
        loads_size(set->choice[k], sizeof(set->choice[0]), loads_sizes[k]);
        if (loads_sizes[k] == loads.files[id - LOADS_FILES]) {
            set->now = k;
        }
    }
    return SETTINGS_CHOOSE;
}

void loads_choose(settings *set, int k)
{
    if (k >= 0 && k < LOADS_SIZES && set->id >= LOADS_FILES &&
        set->id <= LOADS_LAST) {
        loads.files[set->id - LOADS_FILES] = loads_sizes[k];
    }
}
