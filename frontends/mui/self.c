/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See self.h.
 */

#include "self.h"

#include "account.h"
#include "column.h"
#include "look.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <string.h>

static int self_statuses; /* how many were read */
static int self_colors;

/* For how long a status stays; 0 = until it is changed. */
#define SELF_SPANS 6
static const unsigned long self_span[SELF_SPANS] = {
    0UL, 3600UL, 7200UL, 28800UL, 172800UL, 604800UL};

int self_is_page(int page)
{
    return page == SELF_STATUS || page == SELF_COLOR;
}

const char *self_title(int page)
{
    return look_title(page == SELF_COLOR ? LOOK_NAME : LOOK_STATUS);
}

/* What is known of it, 0 = nothing. */
static const tg_mtproto_name_look *self_look(void)
{
    unsigned long hi;
    unsigned long lo;

    return tg_mtproto_self_id(&hi, &lo) ? tg_mtproto_name_look_of(1, hi, lo)
                                        : 0;
}

/* Which of Telegram's the status is, -1 = none of them or none at all. */
static int self_status_at(const tg_mtproto_name_look *look)
{
    return look == 0 || (look->status_hi | look->status_lo) == 0UL
               ? -1
               : tg_gui_session_look_emoji_find(TG_GUI_LOOK_LIST_MINE,
                                                look->status_hi,
                                                look->status_lo);
}

void self_doors(settings *set)
{
    const tg_mtproto_name_look *look = self_look();
    dv_info_row *row;
    char name[32];
    char when[24];
    int k = self_status_at(look);

    row = settings_add(set, DV_INFO_LINE, SELF_STATUS, DV_ICON_SMILE,
                       self_title(SELF_STATUS));
    row->on = 1;
    if (look == 0 || (look->status_hi | look->status_lo) == 0UL) {
        SETTINGS_PUT(row->value, TG_STR(MSG_W_V_LOOK_NONE));
    } else {
        if (k >= 0) {
            look_emoji_name(name, sizeof(name), TG_GUI_LOOK_LIST_MINE, k);
        } else {
            SETTINGS_PUT(name, TG_STR(MSG_W_V_AN_EMOJI));
        }
        when[0] = '\0';
        if (look->until != 0UL) {
            tg_gui_session_when_text(look->until, when);
        }
        sprintf(row->value, "%.31s%s%.23s", name, when[0] != '\0' ? ", " : "",
                when);
    }
    row = settings_add(set, DV_INFO_LINE, SELF_COLOR, DV_ICON_EDIT,
                       self_title(SELF_COLOR));
    row->on = 1;
    if (look == 0 || !look->has_color) {
        SETTINGS_PUT(row->value, TG_STR(MSG_W_V_DEFAULT));
        return;
    }
    for (k = 0; k < self_colors; ++k) {
        const tg_mtproto_look_color *c = tg_gui_session_look_color(0, k);

        if (c->id == look->color) {
            look_color_name(row->value, sizeof(row->value), c);
        }
    }
}

int self_read(int page)
{
    int n = page == SELF_COLOR
                ? tg_gui_session_look_colors(0, stdout)
                : tg_gui_session_look_emoji(TG_GUI_LOOK_LIST_MINE, stdout);

    if (page == SELF_COLOR) {
        self_colors = n < 0 ? 0 : n;
    } else {
        self_statuses = n < 0 ? 0 : n;
    }
    return n < 0 ? -1 : 0;
}

void self_rows(settings *set, int page)
{
    const tg_mtproto_name_look *look = self_look();
    dv_info_row *row;
    unsigned long rgb[3];
    char text[64];
    int now = self_status_at(look);
    int k;

    if (page == SELF_COLOR) {
        for (k = 0; k < self_colors && k <= SELF_LAST - SELF_HUE; ++k) {
            const tg_mtproto_look_color *c = tg_gui_session_look_color(0, k);

            look_color_name(text, sizeof(text), c);
            row = settings_add(set, DV_INFO_PERSON, SELF_HUE + k, -1, text);
            row->on = look != 0 && look->has_color && look->color == c->id;
            row->rgbs = look_rgb(c, rgb);
            memcpy(row->rgb, rgb, (size_t)row->rgbs * sizeof(rgb[0]));
        }
        return;
    }
    (void)settings_add(
        set, DV_INFO_LINE, SELF_EMOJI,
        look == 0 || (look->status_hi | look->status_lo) == 0UL
            ? DV_ICON_CHECK
            : DV_INFO_NO_ICON,
        TG_STR(MSG_W_V_NONE));
    for (k = 0; k < self_statuses && k < SELF_HUE - SELF_EMOJI - 1; ++k) {
        look_emoji_name(text, sizeof(text), TG_GUI_LOOK_LIST_MINE, k);
        row = settings_add(set, DV_INFO_LINE, SELF_EMOJI + 1 + k,
                           k == now ? DV_ICON_CHECK : DV_INFO_NO_ICON, text);
        tg_gui_driver_text_from_utf8(
            row->value, sizeof(row->value),
            tg_gui_session_look_emoji_alt(TG_GUI_LOOK_LIST_MINE, k));
    }
}

int self_is(int id)
{
    return id >= SELF_STATUS && id <= SELF_LAST;
}

/* The status `at` of the list, -1 none, for so many seconds. */
static void self_status(tg_gui_state *state, int at, unsigned long span)
{
    char why[48];

    account_told(state,
                 tg_gui_session_own_status(at, span, why, sizeof(why),
                                           stdout),
                 why, "");
}

int self_do(settings *set, tg_gui_state *state, int id)
{
    const tg_mtproto_look_color *c;
    char why[48];
    int k;

    if (self_is_page(id)) {
        set->page = id;
        return SETTINGS_READ;
    }
    if (id >= SELF_HUE) {
        c = tg_gui_session_look_color(0, id - SELF_HUE);
        if (c != 0) {
            account_told(state,
                         tg_gui_session_own_color(c->id, why, sizeof(why),
                                                  stdout),
                         why, "");
        }
        return SETTINGS_DONE;
    }
    if (id == SELF_EMOJI) {
        self_status(state, -1, 0UL);
        return SETTINGS_DONE;
    }
    set->id = id;
    set->now = -1;
    SETTINGS_PUT(set->choice[0], TG_STR(MSG_X_UNTIL_CHANGED));
    for (k = 1; k < SELF_SPANS; ++k) {
        tg_gui_frontend_seconds(set->choice[k], sizeof(set->choice[0]),
                                self_span[k]);
    }
    set->choices = SELF_SPANS;
    return SETTINGS_CHOOSE;
}

void self_choose(settings *set, tg_gui_state *state, int k)
{
    if (k >= 0 && k < SELF_SPANS) {
        self_status(state, set->id - SELF_EMOJI - 1, self_span[k]);
    }
}
