/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "notices.h"

#include "account.h"
#include "column.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

/* What the choices are, in their order. */
#define NOTICES_ON 0
#define NOTICES_HOUR 1
#define NOTICES_HOURS 2
#define NOTICES_EVER 3
#define NOTICES_FOLLOW 4

static int notices_from;
static int notices_known; /* Telegram has answered for the page */
static char notices_sub[TG_GUI_NOTICE_EXCEPTIONS_MAX][64];

int notices_is_page(int page)
{
    return page >= NOTICES_PEOPLE && page <= NOTICES_CHANNELS;
}

const char *notices_title(int page)
{
    return page == NOTICES_PEOPLE   ? TG_STR(MSG_X_PRIVATE_CHATS)
           : page == NOTICES_GROUPS ? TG_STR(MSG_M_KIND_GROUPS)
                                    : TG_STR(MSG_M_KIND_CHANNELS);
}

int notices_back(void)
{
    return notices_from;
}

void notices_doors(settings *set)
{
    static const int icon[3] = {DV_ICON_PERSON, DV_ICON_PEOPLE,
                                DV_ICON_CHANNEL};
    int k;

    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, DV_ICON_BELL,
                       TG_STR(MSG_RQ_EXCEPTIONS));
    for (k = 0; k < 3; ++k) {
        (void)settings_add(set, DV_INFO_LINE, NOTICES_PEOPLE + k, icon[k],
                           notices_title(NOTICES_PEOPLE + k));
    }
}

void notices_rows(settings *set, int page)
{
    tg_gui_notice_exception x;
    dv_info_row *row;
    column_peer one;
    char text[64];
    int all;
    int n = tg_gui_session_exceptions(&all);
    int k;

    if (!notices_known) {
        return; /* the session still has another kind's */
    }
    if (n > 0) {
        (void)settings_add(set, DV_INFO_MORE, NOTICES_NONE, DV_ICON_DELETE,
                           TG_STR(MSG_M_NO_EXCEPTIONS));
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    } else if (all == 0) {
        (void)settings_add(set, DV_INFO_FIELD, 0, -1,
                           TG_STR(MSG_X_EXCEPT_NONE));
    }
    for (k = 0; k < n && set->info.count < DV_INFO_ROWS - 1; ++k) {
        tg_gui_session_exception(k, &x);
        column_named(&one, x.name, k);
        if (!x.muted) {
            SETTINGS_PUT(notices_sub[k], TG_STR(MSG_X_ALWAYS_ON));
        } else if (x.until[0] == '\0') {
            SETTINGS_PUT(notices_sub[k], TG_STR(MSG_ST_MUTED));
        } else {
            tg_locale_format(notices_sub[k], sizeof(notices_sub[0]),
                             TG_STR(MSG_X_MUTED_UNTIL_S), x.until);
        }
        row = settings_add(set, DV_INFO_PERSON, NOTICES_CHAT + k, -1,
                           one.name);
        strcpy(row->initials, one.initials);
        row->color = one.color;
        row->id_hi = x.id_hi;
        row->id_lo = x.id_lo;
        row->who = x.person ? DV_WHO_PERSON : DV_WHO_CHANNEL;
        row->sub = notices_sub[k];
    }
    if (all > n) {
        tg_locale_format(text, sizeof(text), TG_STR(MSG_S_READ_AND_MORE),
                         (unsigned long)(all - n));
        (void)settings_add(set, DV_INFO_LINE, 0, DV_INFO_NO_ICON, text);
    }
    (void)page;
}

int notices_read(int page)
{
    char why[48];

    notices_known =
        tg_gui_session_is_open() &&
        tg_gui_session_exceptions_read(page - NOTICES_PEOPLE + 1, why,
                                       sizeof(why), stdout) >= 0;
    return notices_known ? 0 : -1;
}

int notices_do(settings *set, int id)
{
    tg_gui_notice_exception x;

    set->id = id;
    if (notices_is_page(id)) {
        notices_from = set->page;
        notices_known = 0;
        set->page = id;
        return SETTINGS_READ;
    }
    if (id == NOTICES_NONE) {
        SETTINGS_PUT(set->ask, TG_STR(MSG_M_NO_EXCEPTIONS_ASK));
        SETTINGS_PUT(set->answers, TG_STR(MSG_RQ_YES_NO));
        return SETTINGS_ASK;
    }
    tg_gui_session_exception(id - NOTICES_CHAT, &x);
    SETTINGS_PUT(set->choice[NOTICES_ON], TG_STR(MSG_X_ALWAYS_ON));
    SETTINGS_PUT(set->choice[NOTICES_HOUR], TG_STR(MSG_X_MUTE_1H));
    SETTINGS_PUT(set->choice[NOTICES_HOURS], TG_STR(MSG_X_MUTE_8H));
    SETTINGS_PUT(set->choice[NOTICES_EVER], TG_STR(MSG_X_MUTE_EVER));
    SETTINGS_PUT(set->choice[NOTICES_FOLLOW], TG_STR(MSG_X_EXCEPT_REMOVE));
    set->choices = NOTICES_FOLLOW + 1;
    set->now = !x.muted             ? NOTICES_ON
               : x.until[0] == '\0' ? NOTICES_EVER
                                    : -1;
    return SETTINGS_CHOOSE;
}

void notices_choose(settings *set, tg_gui_state *state, int k)
{
    static const long how[NOTICES_FOLLOW + 1] = {0L, 3600L, 28800L, -1L, -2L};
    char why[48];
    int turn;
    int all;
    int n;
    int rc = 0;

    why[0] = '\0';
    if (set->id == NOTICES_NONE) {
        /* those that found no room the first time come after them */
        for (turn = 0; turn < 8 && rc == 0; ++turn) {
            while (rc == 0 && (n = tg_gui_session_exceptions(&all)) > 0) {
                rc = tg_gui_session_exception_set(n - 1, -2L, why,
                                                  sizeof(why), stdout);
            }
            if (rc != 0 || all == 0 || notices_read(set->page) != 0) {
                break;
            }
        }
    } else if (k >= 0 && k <= NOTICES_FOLLOW && k != set->now) {
        rc = tg_gui_session_exception_set(set->id - NOTICES_CHAT, how[k], why,
                                          sizeof(why), stdout);
    }
    account_told(state, rc, why, "");
}

/* 0 = it is no number, or a long one. */
static int notices_number(const char *text, unsigned long *n)
{
    int digits = 0;

    *n = 0UL;
    for (; *text != '\0'; ++text) {
        if (*text == ' ') {
            continue;
        }
        if (*text < '0' || *text > '9' || ++digits > 6) {
            return 0;
        }
        *n = *n * 10UL + (unsigned long)(*text - '0');
    }
    return 1;
}

unsigned long notices_span(const char *days, const char *hours,
                           const char *minutes)
{
    unsigned long d;
    unsigned long h;
    unsigned long m;

    if (!notices_number(days, &d) || !notices_number(hours, &h) ||
        !notices_number(minutes, &m) || d > 365UL) {
        return 0UL;
    }
    if (h > 365UL * 24UL || m > 365UL * 1440UL) {
        return 0UL; /* and the sum fits 32 bits */
    }
    m += h * 60UL + d * 1440UL;
    return m > 365UL * 1440UL ? 0UL : m * 60UL;
}

void notices_answers(char out[NOTICES_ANSWERS])
{
    const char *said = TG_STR(MSG_RQ_FOR_1_HOUR_FOR_8);
    const char *at = strchr(said, '|');

    at = at != 0 ? strchr(at + 1, '|') : 0;
    if (at == 0 || strlen(said) + strlen(TG_STR(MSG_X_MUTE_ANOTHER)) + 2U >
                       (size_t)NOTICES_ANSWERS) {
        sprintf(out, "%.199s", said);
        return;
    }
    sprintf(out, "%.*s|%s%s", (int)(at - said), said,
            TG_STR(MSG_X_MUTE_ANOTHER), at);
}
