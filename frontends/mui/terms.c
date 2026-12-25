/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See terms.h.
 */

#include "terms.h"

#include "account.h"
#include "column.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <string.h>

static struct {
    tg_mtproto_global_privacy all;
    int known; /* that was read */
    int may;   /* TERMS_NEW is for this account: 1, 0, -1 = not read */
    long joined; /* 1, 0, -1 = not read */
    long adult;  /* TG_MTPROTO_SETTING_ADULT, the same */
} terms = {{0UL, 0UL, 0UL, 0UL}, 0, -1, -1L, -1L};

/* A week, 1, 3 and 6 months, a year. */
#define TERMS_SPANS 5
static const long terms_days[TERMS_SPANS] = {7L, 30L, 90L, 180L, 365L};

static void terms_span(char *out, unsigned long size, long days)
{
    if (days == 7L) {
        column_plain(out, size, TG_STR(MSG_W_V_ONE_WEEK));
    } else {
        account_months(out, size, days);
    }
}

unsigned long terms_days_typed(const char *text)
{
    unsigned long n = 0UL;

    while (*text == ' ') {
        ++text;
    }
    while (*text >= '0' && *text <= '9' && n <= 365UL) {
        n = n * 10UL + (unsigned long)(*text++ - '0');
    }
    while (*text == ' ') {
        ++text;
    }
    return *text != '\0' || n > 365UL ? 0UL : n * 86400UL;
}

void terms_take(const tg_mtproto_global_privacy *all, int may)
{
    terms.known = all != 0;
    if (all != 0) {
        terms.all = *all;
    }
    terms.may = may;
}

int terms_read(int step)
{
    tg_mtproto_global_privacy all;
    char why[48];
    int rc;

    if (step == 0) {
        rc = tg_gui_session_global_privacy(0, &all, why, sizeof(why),
                                           stdout);
        if (rc == 0) {
            terms_take(&all, terms.may);
        }
        return rc == -1 ? -1 : 0;
    }
    if (step == 1 && terms.may < 0) { /* once; it may be left unsaid */
        terms.may = tg_gui_session_app_config_on(
            "autoarchive_setting_available", stdout);
    }
    if (step == 2) {
        terms.adult = tg_gui_session_account_setting(
            TG_MTPROTO_SETTING_ADULT, -1L, why, sizeof(why), stdout);
    }
    return 0;
}

int terms_joined_read(void)
{
    char why[48];

    terms.joined = tg_gui_session_account_setting(
        TG_MTPROTO_SETTING_JOINED, -1L, why, sizeof(why), stdout);
    if (terms.joined < 0L) {
        terms.joined = -1L;
        return -1;
    }
    return 0;
}

int terms_joined_known(void)
{
    return terms.joined >= 0L;
}

void terms_joined_row(settings *set)
{
    settings_add(set, DV_INFO_SWITCH, terms.joined >= 0L ? TERMS_JOINED : 0,
                 -1, TG_STR(MSG_X_JOINED))
        ->on = terms.joined == 1L;
}

void terms_session_rows(settings *set)
{
    long days = tg_gui_session_account_setting(TG_MTPROTO_SETTING_SESSIONS,
                                               -1L, 0, 0UL, stdout);
    dv_info_row *row;

    if (days <= 0L) {
        return;
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, -1, TG_STR(MSG_X_OLD_SESSIONS));
    row = settings_add(set, DV_INFO_LINE, TERMS_SESSIONS, -1,
                       TG_STR(MSG_M_IF_AWAY));
    row->on = 1;
    terms_span(row->value, sizeof(row->value), days);
}

/* A switch of terms.all, or its row before it was read. */
static void terms_switch(settings *set, int id, unsigned long bit,
                         const char *text)
{
    settings_add(set, DV_INFO_SWITCH, terms.known ? id : 0, -1, text)->on =
        terms.known && (terms.all.flags & bit) != 0UL;
}

void terms_key_rows(settings *set)
{
    dv_info_row *row =
        settings_add(set, DV_INFO_LINE, terms.known ? TERMS_WRITE : 0, -1,
                     TG_STR(MSG_X_WHO_WRITES));

    row->on = 1;
    if (!terms.known) {
        ;
    } else if ((terms.all.flags & TG_MTPROTO_GLOBAL_STARS) != 0UL) {
        tg_locale_format(row->value, sizeof(row->value),
                         TG_STR(MSG_SV_STARS), terms.all.stars_lo);
    } else {
        SETTINGS_PUT(row->value,
                     (terms.all.flags & TG_MTPROTO_GLOBAL_PREMIUM) != 0UL
                         ? TG_STR(MSG_X_PV_PREMIUM)
                         : TG_STR(MSG_W_PV_ALL));
    }
    terms_switch(set, TERMS_READ, TG_MTPROTO_GLOBAL_HIDE_READ,
                 TG_STR(MSG_X_HIDE_READ));
}

void terms_adult_row(settings *set, long adult)
{
    if (adult < 0L || (adult & 2L) == 0L) {
        return; /* it is not the user's to say */
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, -1, TG_STR(MSG_X_SENSITIVE));
    settings_add(set, DV_INFO_SWITCH, TERMS_ADULT, -1,
                 TG_STR(MSG_X_SHOW_ADULT))
        ->on = (adult & 1L) != 0L;
}

void terms_archive_rows(settings *set)
{
    if (terms.may > 0 || (terms.known && (terms.all.flags &
                                          TG_MTPROTO_GLOBAL_ARCHIVE) != 0UL)) {
        (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                           TG_STR(MSG_X_NEW_UNKNOWN));
        terms_switch(set, TERMS_NEW, TG_MTPROTO_GLOBAL_ARCHIVE,
                     TG_STR(MSG_X_ARCHIVE_NEW));
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    }
    (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                       TG_STR(MSG_X_KEEP_ARCHIVED));
    terms_switch(set, TERMS_KEEP, TG_MTPROTO_GLOBAL_KEEP_UNMUTED,
                 TG_STR(MSG_X_KEEP_UNMUTED));
    if (terms.known &&
        (terms.all.flags & TG_MTPROTO_GLOBAL_KEEP_UNMUTED) == 0UL) {
        terms_switch(set, TERMS_KEEP_FOLDERS, TG_MTPROTO_GLOBAL_KEEP_FOLDERS,
                     TG_STR(MSG_X_KEEP_FOLDERS));
    }
    terms_adult_row(set, terms.adult);
}

int terms_is(int id)
{
    return id >= TERMS_WRITE && id <= TERMS_LAST;
}

/* All of them go to Telegram again, some changed. */
static void terms_send(tg_gui_state *state,
                       const tg_mtproto_global_privacy *all)
{
    char why[48];
    int rc = tg_gui_session_global_privacy(all, &terms.all, why, sizeof(why),
                                           stdout);

    account_told(state, rc, why, "");
}

/* What `what` is now, or `was` if Telegram did not take it. */
static long terms_put(tg_gui_state *state, int what, long value, long was)
{
    char why[48];
    long got = tg_gui_session_account_setting(what, value, why, sizeof(why),
                                              stdout);

    account_told(state, got < 0L ? (int)got : 0, why, "");
    return got < 0L ? was : got;
}

int terms_do(settings *set, tg_gui_state *state, int id)
{
    tg_mtproto_global_privacy all = terms.all;
    long days;
    int k;

    set->id = id;
    set->choices = 0;
    set->now = -1;
    switch (id) {
    case TERMS_WRITE:
        SETTINGS_PUT(set->choice[0], TG_STR(MSG_W_PV_ALL));
        SETTINGS_PUT(set->choice[1], TG_STR(MSG_X_PV_PREMIUM));
        set->choices = 2;
        if ((all.flags & TG_MTPROTO_GLOBAL_STARS) == 0UL) {
            set->now = (all.flags & TG_MTPROTO_GLOBAL_PREMIUM) != 0UL;
        }
        return SETTINGS_CHOOSE;
    case TERMS_SESSIONS:
        days = tg_gui_session_account_setting(TG_MTPROTO_SETTING_SESSIONS,
                                              -1L, 0, 0UL, stdout);
        for (k = 0; k < TERMS_SPANS; ++k) {
            terms_span(set->choice[k], sizeof(set->choice[0]),
                       terms_days[k]);
            if (days == terms_days[k]) {
                set->now = k;
            }
        }
        set->choices = TERMS_SPANS;
        return SETTINGS_CHOOSE;
    case TERMS_JOINED:
        terms.joined = terms_put(state, TG_MTPROTO_SETTING_JOINED,
                                 terms.joined == 0L, terms.joined);
        return SETTINGS_DONE;
    case TERMS_ADULT:
        terms.adult = terms_put(state, TG_MTPROTO_SETTING_ADULT,
                                terms.adult ^ 1L, terms.adult);
        return SETTINGS_DONE;
    case TERMS_READ:
        all.flags ^= TG_MTPROTO_GLOBAL_HIDE_READ;
        break;
    case TERMS_NEW:
        all.flags ^= TG_MTPROTO_GLOBAL_ARCHIVE;
        break;
    case TERMS_KEEP: /* those of the folders are among them */
        all.flags ^= TG_MTPROTO_GLOBAL_KEEP_UNMUTED;
        all.flags |= TG_MTPROTO_GLOBAL_KEEP_FOLDERS;
        break;
    case TERMS_KEEP_FOLDERS:
        all.flags ^= TG_MTPROTO_GLOBAL_KEEP_FOLDERS;
        break;
    default:
        return SETTINGS_DONE;
    }
    if (terms.known) {
        terms_send(state, &all);
    }
    return SETTINGS_DONE;
}

void terms_choose(settings *set, tg_gui_state *state, int k)
{
    tg_mtproto_global_privacy all = terms.all;

    if (set->id == TERMS_WRITE && terms.known && k >= 0 && k != set->now) {
        all.flags &= ~(TG_MTPROTO_GLOBAL_STARS | TG_MTPROTO_GLOBAL_PREMIUM);
        all.flags |= k == 1 ? TG_MTPROTO_GLOBAL_PREMIUM : 0UL;
        all.stars_hi = all.stars_lo = 0UL;
        terms_send(state, &all);
    } else if (set->id == TERMS_SESSIONS && k >= 0 && k < TERMS_SPANS &&
               k != set->now) {
        (void)terms_put(state, TG_MTPROTO_SETTING_SESSIONS, terms_days[k],
                        0L);
    }
}
