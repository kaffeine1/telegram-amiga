/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <stdio.h>
#include <string.h>

#include "account.h"
#include "column.h"
#include "secret.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

static int secret_has;
static int secret_recovery;
static long secret_wait = -1L;
static char secret_address[64];
static char secret_sent[64];
static int secret_asked; /* a code was sent, and nobody was told yet */

int secret_is(int id)
{
    return id == SECRET_FORGOT || id == SECRET_MAIL;
}

void secret_known(int has, int recovery, long wait, const char *mail)
{
    secret_has = has;
    secret_recovery = recovery;
    secret_wait = wait;
    strncpy(secret_address, mail, sizeof(secret_address) - 1U);
    secret_address[sizeof(secret_address) - 1U] = '\0';
}

void secret_read(void)
{
    const tg_mtproto_password_more *pm = tg_gui_session_password();

    if (pm == 0) {
        secret_known(0, 0, -1L, "");
        return;
    }
    secret_known(pm->has_password, pm->has_recovery,
                 tg_gui_session_password_wait(), pm->login_email);
}

/* "3 days": what is left, never less than there is. */
static void secret_left(char *out, unsigned long size, long wait)
{
    unsigned long unit = wait >= 86400L ? 86400UL : wait >= 3600L ? 3600UL
                                                                  : 60UL;
    char time[48];

    tg_mtproto_period_text(time, sizeof(time),
                           ((unsigned long)wait + unit - 1UL) / unit * unit);
    tg_gui_driver_text_from_utf8(out, size, time);
}

void secret_forgot_row(settings *set)
{
    dv_info_row *row;
    char left[48];

    if (!secret_has) {
        return;
    }
    row = settings_add(set, DV_INFO_LINE, SECRET_FORGOT, DV_ICON_TURN,
                       secret_wait < 0L ? TG_STR(MSG_M_FORGOT)
                                        : TG_STR(MSG_M_RESET));
    row->on = 1;
    if (secret_wait == 0L) {
        column_plain(row->value, sizeof(row->value),
                     TG_STR(MSG_M_RESET_READY));
    } else if (secret_wait > 0L) {
        secret_left(left, sizeof(left), secret_wait);
        tg_locale_format(row->value, sizeof(row->value),
                         TG_STR(MSG_M_RESET_IN_S), left);
    }
}

void secret_mail_row(settings *set)
{
    dv_info_row *row;

    if (secret_address[0] == '\0') { /* the codes do not come by email */
        return;
    }
    row = settings_add(set, DV_INFO_LINE, SECRET_MAIL, DV_ICON_NAMED,
                       TG_STR(MSG_M_LOGIN_MAIL));
    row->on = 1;
    tg_gui_driver_text_from_utf8(row->value, sizeof(row->value),
                                 secret_address);
}

int secret_do(settings *set, int id)
{
    set->id = id;
    if (id == SECRET_MAIL) {
        return SETTINGS_MAIL;
    }
    if (secret_wait == 0L) {
        SETTINGS_PUT(set->ask, TG_STR(MSG_M_RESET_NOW_Q));
        SETTINGS_PUT(set->answers, TG_STR(MSG_M_RESET_ANSWERS));
    } else if (secret_wait > 0L) {
        SETTINGS_PUT(set->ask, TG_STR(MSG_M_RESET_STOP_Q));
        SETTINGS_PUT(set->answers, TG_STR(MSG_M_RESET_STOP_ANSWERS));
    } else if (secret_recovery) {
        SETTINGS_PUT(set->ask, TG_STR(MSG_M_RECOVER_Q));
        SETTINGS_PUT(set->answers, TG_STR(MSG_M_RECOVER_ANSWERS));
    } else {
        SETTINGS_PUT(set->ask, TG_STR(MSG_M_RESET_Q));
        SETTINGS_PUT(set->answers, TG_STR(MSG_M_RESET_ANSWERS));
    }
    return SETTINGS_ASK;
}

void secret_choose(settings *set, tg_gui_state *state, int k)
{
    unsigned long wait = 0UL;
    char why[48];
    char left[48];
    int rc;

    (void)set;
    state->status[0] = why[0] = '\0';
    if (secret_wait < 0L && secret_recovery && k == 0) {
        rc = tg_gui_session_password_recover(0, secret_sent,
                                             sizeof(secret_sent), why,
                                             sizeof(why), stdout);
        secret_asked = rc == 0;
        account_told(state, rc, why, "");
        return;
    }
    rc = tg_gui_session_password_reset(secret_wait > 0L, &wait, why,
                                       sizeof(why), stdout);
    if (rc == 2) { /* one was given up a short time ago */
        secret_left(left, sizeof(left), (long)wait);
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_M_RESET_LATER_S), left);
    } else {
        account_told(state, rc == 1 ? 0 : rc, why,
                     rc == 0 && secret_wait <= 0L ? TG_STR(MSG_ST_2FA_REMOVED)
                                                  : "");
    }
    if (rc >= 0) {
        (void)tg_gui_session_password_read(why, sizeof(why), stdout);
        secret_read();
    }
}

const char *secret_mailed(void)
{
    int is = secret_asked;

    secret_asked = 0;
    return is ? secret_sent : 0;
}
