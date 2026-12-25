/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The pictures someone has had: see portraits.h.
 */

#include "portraits.h"

#include "tg_locale.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

portraits *portraits_new(unsigned long peer, const char *name)
{
    portraits *p = (portraits *)malloc(sizeof(*p));

    if (p != 0) {
        memset(p, 0, sizeof(*p));
        p->peer = peer;
        sprintf(p->name, "%.*s", (int)sizeof(p->name) - 1, name);
    }
    return p;
}

void portraits_free(portraits *p)
{
    if (p != 0) {
        free(p->of);
        free(p);
    }
}

tg_mtproto_portrait *portraits_room(portraits *p)
{
    tg_mtproto_portrait *of;

    if (p->count + PORTRAITS_PAGE > PORTRAITS_MAX) {
        return 0;
    }
    of = (tg_mtproto_portrait *)realloc(
        p->of, (size_t)(p->count + PORTRAITS_PAGE) * sizeof(*of));
    if (of == 0) {
        return 0;
    }
    p->of = of;
    return of + p->count;
}

int portraits_took(portraits *p, int n, unsigned long total)
{
    int was = p->count;
    int k;

    if (n < 0) {
        p->ended = 1;
        return -1;
    }
    for (k = 0; k < n; ++k) {
        const tg_mtproto_portrait *one = &p->of[was + k];
        int i = 0;

        while (i < p->count && (p->of[i].photo.id_hi != one->photo.id_hi ||
                                p->of[i].photo.id_lo != one->photo.id_lo)) {
            ++i;
        }
        if (i == p->count) {
            if (i != was + k) {
                p->of[i] = *one;
            }
            ++p->count;
        }
    }
    if (total > p->total) {
        p->total = total;
    }
    p->ended = p->count == was || (unsigned long)p->count >= p->total;
    if (p->ended || p->total < (unsigned long)p->count) {
        p->total = (unsigned long)p->count;
    }
    return p->count - was;
}

int portraits_read(portraits *p)
{
    tg_mtproto_portrait *room = p->ended ? 0 : portraits_room(p);
    unsigned long total = 0UL;
    int n;

    if (room == 0) {
        p->ended = 1;
        return 0;
    }
    /* one again: the first may not be among the ones Telegram counts */
    n = tg_gui_session_portraits(
        p->peer, p->count > 0 ? (unsigned long)p->count - 1UL : 0UL, room,
        PORTRAITS_PAGE, &total, stdout);
    return portraits_took(p, n, total);
}

int portraits_beside(const portraits *p, int way)
{
    int k = p->at + way;

    return k >= 0 && k < p->count ? k : -1;
}

void portraits_look(const portraits *p, const tg_gui_state *state,
                    dv_view *look)
{
    const tg_mtproto_portrait *one;
    unsigned long at;
    char day[TG_GUI_NAME_MAX];
    char which[40];

    look->plain = 1;
    look->prev = portraits_beside(p, -1) >= 0;
    look->next = portraits_beside(p, 1) >= 0;
    look->caption[0] = '\0';
    look->when[0] = '\0';
    strcpy(look->name, p->name);
    if (p->at >= p->count) {
        return;
    }
    one = &p->of[p->at];
    which[0] = '\0';
    if (p->total > 1UL) {
        tg_locale_format(which, sizeof(which), TG_STR(MSG_X_PHOTO_OF),
                         (unsigned long)p->at + 1UL, p->total);
    }
    if (one->date == 0UL) {
        strcpy(look->when, which);
        return;
    }
    at = tg_gui_session_display_time(one->date);
    day[0] = '\0';
    tg_gui_day_label(state, at / TG_GUI_DAY_SECONDS + 1UL, day, sizeof(day));
    sprintf(look->when, "%.25s, %02lu:%02lu%s%.29s", day, at / 3600UL % 24UL,
            at / 60UL % 60UL, which[0] != '\0' ? ", " : "", which);
}
