/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "room.h"

#include "business.h"
#include "store.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

static struct {
    int from;
    int which;
    char size[ROOM_KINDS + 1][24]; /* the last: all of them */
} room = {0, -1, {"", "", "", "", ""}};

int room_kind(const char *name)
{
    unsigned long hi;
    unsigned long lo;

    switch (store_kind(name, &hi, &lo)) {
    case STORE_FACE:
        return ROOM_FACES;
    case STORE_SMALL:
    case STORE_LARGE:
        return ROOM_PHOTOS;
    case STORE_MOVES:
        return ROOM_MOVES;
    case STORE_FILM:
        return ROOM_FILMS;
    default:
        return -1;
    }
}

int room_told(const unsigned long *kb, int known)
{
    unsigned long all = 0UL;
    int other = 0;
    int k;

    for (k = 0; k <= ROOM_KINDS; ++k) {
        unsigned long n = k < ROOM_KINDS ? kb[k] : all;
        char now[24];

        all += k < ROOM_KINDS ? n : 0UL;
        if (known) {
            sprintf(now, "%lu.%lu MB", n / 1024UL % 1000000UL,
                    n % 1024UL * 10UL / 1024UL);
        } else {
            strcpy(now, "...");
        }
        if (strcmp(now, room.size[k]) != 0) {
            strcpy(room.size[k], now);
            other = 1;
        }
    }
    return other;
}

const char *room_title(void)
{
    return TG_STR(MSG_X_ROOM);
}

int room_back(void)
{
    return room.from;
}

int room_which(void)
{
    return room.which;
}

const char *room_name(int kind)
{
    switch (kind) {
    case ROOM_FACES:
        return TG_STR(MSG_X_ROOM_FACES);
    case ROOM_PHOTOS:
        return TG_STR(MSG_W_KIND_PHOTOS);
    case ROOM_MOVES:
        return TG_STR(MSG_X_ROOM_MOVES);
    case ROOM_FILMS:
        return TG_STR(MSG_W_KIND_GIFS);
    default:
        return TG_STR(MSG_X_ROOM_ALL);
    }
}

void room_rows(settings *set)
{
    static const int icon[ROOM_KINDS] = {DV_ICON_PERSON, DV_ICON_PHOTO,
                                         DV_ICON_SMILE, DV_ICON_GIF};
    dv_info_row *row;
    int k;

    for (k = 0; k < ROOM_KINDS; ++k) {
        row = settings_add(set, DV_INFO_LINE, ROOM_KIND + k, icon[k],
                           room_name(k));
        row->on = 1;
        SETTINGS_PUT(row->value, room.size[k]);
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    row = settings_add(set, DV_INFO_LINE, ROOM_ALL, DV_ICON_DELETE,
                       room_name(-1));
    SETTINGS_PUT(row->value, room.size[ROOM_KINDS]);
    business_note(set, TG_STR(MSG_X_ROOM_NOTE));
}

int room_do(settings *set, int id)
{
    if (id == ROOM_PAGE) {
        room.from = set->page;
        set->page = id;
        return SETTINGS_DONE;
    }
    room.which = id == ROOM_ALL ? -1 : id - ROOM_KIND;
    return SETTINGS_CLEAR;
}
