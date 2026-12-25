/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See account.h.
 */

#include "account.h"

#include "column.h"
#include "habits.h"
#include "recent.h"
#include "rules.h"
#include "secret.h"
#include "terms.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <string.h>

#define ACCOUNT_KEY_FIND 1 /* who finds the number: it has no exceptions */

#define ACCOUNT_TEXT_DEVICE_END TG_STR(MSG_M_DEVICE_END)
#define ACCOUNT_TEXT_END_CANCEL TG_STR(MSG_M_END_CANCEL)
#define ACCOUNT_TEXT_OTHERS TG_STR(MSG_M_END_OTHERS)
#define ACCOUNT_TEXT_ENDED TG_STR(MSG_ST_M_SESSION_ENDED)
#define ACCOUNT_TEXT_TTL TG_STR(MSG_M_IF_AWAY)
#define ACCOUNT_TEXT_UNBLOCK TG_STR(MSG_M_UNBLOCK_S)
#define ACCOUNT_TEXT_SITE_OUT TG_STR(MSG_M_SITE_OUT_S)
#define ACCOUNT_TEXT_SITES_OUT TG_STR(MSG_M_SITES_OUT)
#define ACCOUNT_TEXT_OUT_CANCEL TG_STR(MSG_LOGOUT_BUTTONS)
#define ACCOUNT_TEXT_WAITS TG_STR(MSG_M_EMAIL_CODE)

static const unsigned long account_days[] = {30UL,  90UL,  180UL,
                                             365UL, 548UL, 730UL};
#define ACCOUNT_DAYS ((int)(sizeof(account_days) / sizeof(account_days[0])))

static const long account_vanish_for[] = {0L, 86400L, 604800L, 2678400L};
#define ACCOUNT_VANISHES 4

static long account_ttl;       /* 0 = not read */
static int account_other;      /* a time of one's own is to be asked */
static long account_vanish = -1L; /* seconds; -1 = not read */
static int account_often = -1; /* 1, 0, -1 = not read */
static int account_devices;    /* how many were read */
static int account_blocked;    /* how many are named, -1 = not read */
static int account_sites;      /* the same */

int account_is_page(int id)
{
    return id == ACCOUNT_PRIVACY || id == ACCOUNT_DEVICES ||
           id == ACCOUNT_BLOCKED || id == ACCOUNT_SITES;
}

const char *account_title(int page)
{
    return page == ACCOUNT_PRIVACY   ? TG_STR(MSG_RQ_PRIVACY)
           : page == ACCOUNT_BLOCKED ? TG_STR(MSG_RQ_BLOCKED)
           : page == ACCOUNT_SITES   ? TG_STR(MSG_RQ_WEBSITES)
                                     : TG_STR(MSG_RQ_DEVICES);
}

int account_back(int page)
{
    return page == ACCOUNT_BLOCKED || page == ACCOUNT_SITES ? ACCOUNT_PRIVACY
                                                            : 0;
}

const char *account_key(int k)
{
    switch (k) {
    case 0: return TG_STR(MSG_W_PK_PHONE);
    case 1: return TG_STR(MSG_W_PK_FIND);
    case 2: return TG_STR(MSG_W_PK_SEEN);
    case 3: return TG_STR(MSG_W_PK_PHOTO);
    case 4: return TG_STR(MSG_W_PK_BIO);
    case 5: return TG_STR(MSG_W_PK_BIRTHDAY);
    case 6: return TG_STR(MSG_W_PK_FORWARDS);
    case 7: return TG_STR(MSG_W_PK_CALLS);
    case 8: return TG_STR(MSG_W_PK_P2P);
    case 9: return TG_STR(MSG_W_PK_INVITES);
    default: return TG_STR(MSG_W_PK_VOICE);
    }
}

const char *account_base(int base)
{
    switch (base) {
    case TG_MTPROTO_PRIVACY_ALL: return TG_STR(MSG_W_PV_ALL);
    case TG_MTPROTO_PRIVACY_CONTACTS: return TG_STR(MSG_W_PV_CONTACTS);
    case TG_MTPROTO_PRIVACY_NOBODY: return TG_STR(MSG_W_PV_NOBODY);
    default: return TG_STR(MSG_W_PV_CLOSE);
    }
}

/* Days as the months the apps offer (30 a month, 365 a year). */
void account_months(char *out, unsigned long size, long days)
{
    unsigned long months = ((unsigned long)days * 10UL + 152UL) / 304UL;

    if (months <= 1UL) {
        column_plain(out, size, TG_STR(MSG_W_V_ONE_MONTH));
    } else {
        tg_locale_format(out, size, TG_STR(MSG_W_V_LU_MONTHS), months);
    }
}

/* "Nobody (+8)", "Everybody (-1)", as the apps write it. */
static void account_who(char *out, unsigned long size,
                        const tg_mtproto_privacy *p)
{
    int plus = p->allow_count + p->allow_chat_count;
    int minus = p->deny_count + p->deny_chat_count;
    char more[32];

    more[0] = '\0';
    if (plus > 0 && minus > 0) {
        tg_locale_format(more, sizeof(more), TG_STR(MSG_W_PV_EXC_D_D), minus,
                         plus);
    } else if (plus > 0) {
        sprintf(more, " (+%d)", plus);
    } else if (minus > 0) {
        sprintf(more, " (-%d)", minus);
    }
    column_plain(out, size - (unsigned long)strlen(more),
                 account_base(p->base));
    strcat(out, more);
}

/* A device's name, and where and when it was used. */
#define ACCOUNT_WHERE 160
static void account_device(int k, char *name, unsigned long name_size,
                           char *where, unsigned long where_size)
{
    const tg_mtproto_device *d = tg_gui_session_device(k);
    char utf8[192];
    char when[40];

    name[0] = where[0] = '\0';
    if (d == 0) {
        return;
    }
    sprintf(utf8, "%.39s%s%.39s", d->app[0] != '\0' ? d->app : "?",
            d->device[0] != '\0' ? ", " : "", d->device);
    tg_gui_driver_text_from_utf8(name, name_size, utf8);
    if (d->current) {
        strcpy(when, "");
    } else {
        tg_gui_session_when_text(d->date_active, when);
    }
    /* the system last: it is what may find no room */
    sprintf(utf8, "%.39s%s%.31s%s%.39s%s%.31s", d->ip,
            d->ip[0] != '\0' && d->country[0] != '\0' ? ", " : "",
            d->country, when[0] != '\0' ? ", " : "", when,
            d->system[0] != '\0' ? ", " : "", d->system);
    tg_gui_driver_text_from_utf8(where, where_size, utf8);
}

int account_birthday(const char *text, unsigned long today, int *day,
                     int *month, int *year)
{
    int part[3];
    int y;
    int m;
    int d;
    int n = 0;

    part[0] = part[1] = part[2] = 0;
    while (*text == ' ') {
        ++text;
    }
    if (*text == '\0') {
        *day = *month = *year = 0;
        return 0;
    }
    for (;;) {
        int digits = 0;

        while (*text >= '0' && *text <= '9' && digits < 5) {
            part[n] = part[n] * 10 + *text++ - '0';
            ++digits;
        }
        if (digits == 0 || digits > (n == 2 ? 4 : 2)) {
            return -1;
        }
        ++n;
        if (n < 3 && (*text == '.' || *text == '/' || *text == '-') &&
            text[1] != '\0') {
            ++text;
            continue;
        }
        break;
    }
    while (*text == ' ') {
        ++text;
    }
    dv_date_of(today, &y, &m, &d);
    if (*text != '\0' || n < 2 || part[1] < 1 || part[1] > 12 ||
        part[0] < 1 ||
        /* a day of a year not said may be the 29th of February */
        part[0] > tg_gui_month_days(n == 3 ? part[2] : 2000, part[1]) ||
        (n == 3 && (part[2] < 1900 || part[2] > y ||
                    (part[2] == y &&
                     (part[1] > m || (part[1] == m && part[0] > d)))))) {
        return -1;
    }
    *day = part[0];
    *month = part[1];
    *year = part[2];
    return 1;
}

void account_birthday_text(char *out, int day, int month, int year)
{
    out[0] = '\0';
    if (day < 1 || day > 31 || month < 1 || month > 12) {
        return;
    }
    if (year > 0 && year <= 9999) {
        sprintf(out, "%02d.%02d.%04d", day, month, year);
    } else {
        sprintf(out, "%02d.%02d", day, month);
    }
}

static void account_person(int k, char *out, unsigned long size)
{
    const char *name = tg_gui_session_blocked_name(k);

    tg_gui_driver_text_from_utf8(out, size, name[0] != '\0' ? name : "?");
}

static void account_device_rows(settings *set)
{
    static char where[TG_MTPROTO_DEVICES_MAX][ACCOUNT_WHERE];
    char name[96];
    int k;

    for (k = 0; k < account_devices && k < TG_MTPROTO_DEVICES_MAX; ++k) {
        const tg_mtproto_device *d = tg_gui_session_device(k);
        dv_info_row *row;

        account_device(k, name, sizeof(name), where[k], sizeof(where[k]));
        row = settings_add(set, DV_INFO_FIELD,
                           d != 0 && d->current ? ACCOUNT_NAMED
                                                : ACCOUNT_DEVICE + k,
                           DV_ICON_DEVICES, name);
        row->sub = where[k];
        if (d != 0 && d->current && account_devices > 1) {
            (void)settings_add(set, DV_INFO_DANGER, ACCOUNT_OTHERS,
                               DV_ICON_LEAVE, ACCOUNT_TEXT_OTHERS);
            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        }
    }
    if (account_devices > 0) {
        terms_session_rows(set);
    }
}

/* The password and the passcode, and whether they are set. */
static void account_lock_rows(settings *set)
{
    const tg_mtproto_password_more *pm = tg_gui_session_password();
    dv_info_row *row;

    row = settings_add(set, DV_INFO_LINE, pm != 0 ? ACCOUNT_PASSWORD : 0,
                       DV_ICON_LOCK, TG_STR(MSG_RQ_PASSWORD));
    row->on = 1;
    if (pm != 0) {
        column_plain(row->value, sizeof(row->value),
                     pm->email_pattern[0] != '\0' ? ACCOUNT_TEXT_WAITS
                     : pm->has_password           ? TG_STR(MSG_W_V_ON)
                                                  : TG_STR(MSG_W_V_OFF));
    }
    secret_forgot_row(set);
    secret_mail_row(set);
    row = settings_add(set, DV_INFO_LINE, ACCOUNT_PASSCODE, DV_ICON_LOCK,
                       TG_STR(MSG_RQ_PASSCODE));
    row->on = 1;
    column_plain(row->value, sizeof(row->value),
                 tg_gui_passcode_is_set() ? TG_STR(MSG_W_V_ON)
                                          : TG_STR(MSG_W_V_OFF));
    if (tg_gui_passcode_is_set()) {
        habits_lock_row(set);
    }
}

static void account_site_rows(settings *set)
{
    static char where[TG_GUI_WEBSITES_MAX][96];
    char name[72];
    char utf8[160];
    char when[40];
    int k;

    for (k = 0; k < account_sites && k < TG_GUI_WEBSITES_MAX; ++k) {
        const tg_mtproto_web_site *s = tg_gui_session_website(k);
        dv_info_row *row;

        if (s == 0) {
            break;
        }
        tg_gui_driver_text_from_utf8(name, sizeof(name), s->domain);
        tg_gui_session_when_text(s->date_active, when);
        sprintf(utf8, "%.39s, %.39s%s%.39s, %.30s", s->browser, s->platform,
                s->region[0] != '\0' ? ", " : "", s->region, when);
        tg_gui_driver_text_from_utf8(where[k], sizeof(where[k]), utf8);
        row = settings_add(set, DV_INFO_FIELD, ACCOUNT_SITE + k, DV_ICON_LINK,
                           name);
        row->sub = where[k];
    }
    if (account_sites > 0) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        (void)settings_add(set, DV_INFO_DANGER, ACCOUNT_SITES_OUT,
                           DV_ICON_LEAVE, ACCOUNT_TEXT_SITES_OUT);
    } else if (account_sites == 0) {
        (void)settings_add(set, DV_INFO_FIELD, 0, -1,
                           TG_STR(MSG_W_WEBSITES_NONE));
    }
}

void account_rows(settings *set, int page)
{
    const tg_mtproto_privacy *p;
    dv_info_row *row;
    char name[96];
    int k;

    if (page == ACCOUNT_DEVICES) {
        account_device_rows(set);
        return;
    }
    if (page == ACCOUNT_SITES) {
        account_site_rows(set);
        return;
    }
    if (page == ACCOUNT_BLOCKED) {
        for (k = 0; k < account_blocked; ++k) {
            account_person(k, name, sizeof(name));
            row = settings_add(set, DV_INFO_LINE, ACCOUNT_PERSON + k,
                               DV_ICON_PERSON, name);
            row->on = 1;
            column_plain(row->value, sizeof(row->value),
                         TG_STR(MSG_G_UNBLOCK));
        }
        if (account_blocked == 0) {
            (void)settings_add(set, DV_INFO_FIELD, 0, -1,
                               TG_STR(MSG_W_BLOCKED_NONE));
        }
        return;
    }
    (void)settings_add(set, DV_INFO_LINE, ACCOUNT_BLOCKED, DV_ICON_BLOCK,
                       TG_STR(MSG_RQ_BLOCKED));
    (void)settings_add(set, DV_INFO_LINE, ACCOUNT_SITES, DV_ICON_LINK,
                       TG_STR(MSG_RQ_WEBSITES));
    account_lock_rows(set);
    row = settings_add(set, DV_INFO_LINE,
                       account_vanish >= 0L ? ACCOUNT_VANISH : 0,
                       DV_ICON_DELETE, TG_STR(MSG_X_AUTO_DELETE));
    row->on = 1;
    if (account_vanish >= 0L) {
        tg_gui_frontend_seconds(row->value, sizeof(row->value),
                                (unsigned long)account_vanish);
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; k < TG_GUI_PRIVACY_KEYS; ++k) {
        row = settings_add(set, DV_INFO_LINE, ACCOUNT_KEY + k, -1,
                           account_key(k));
        p = tg_gui_session_privacy(k);
        row->on = 1;
        if (p != 0) {
            account_who(row->value, sizeof(row->value), p);
        } else {
            row->id = 0;
        }
    }
    terms_key_rows(set);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    terms_archive_rows(set);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    settings_add(set, DV_INFO_SWITCH, account_often >= 0 ? ACCOUNT_OFTEN : 0,
                 -1, TG_STR(MSG_X_TOP_PEERS))
        ->on = account_often > 0;
    (void)settings_add(set, DV_INFO_LINE, ACCOUNT_PAYMENT, -1,
                       TG_STR(MSG_X_PAYMENT));
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, -1, TG_STR(MSG_W_PK_TTL));
    row = settings_add(set, DV_INFO_LINE, account_ttl > 0L ? ACCOUNT_TTL : 0,
                       -1, ACCOUNT_TEXT_TTL);
    row->on = 1;
    if (account_ttl > 0L) {
        account_months(row->value, sizeof(row->value), account_ttl);
    }
}

int account_read(int page, int step)
{
    static char text[2400];
    char why[48];
    int rc;

    if (!tg_gui_session_is_open()) {
        return -1;
    }
    if (page == ACCOUNT_DEVICES) {
        rc = tg_gui_session_devices(text, sizeof(text), stdout);
        account_devices = rc > 0 ? rc : 0;
        return rc > 0 ? 0 : -1;
    }
    if (page == ACCOUNT_SITES) {
        account_sites = tg_gui_session_websites(0, 0, why, sizeof(why),
                                                stdout);
        return account_sites < 0 ? -1 : 0;
    }
    if (page == ACCOUNT_BLOCKED) {
        account_blocked =
            tg_gui_session_blocked_run(why, sizeof(why), stdout);
        return account_blocked < 0 ? -1 : 0;
    }
    if (step < TG_GUI_PRIVACY_KEYS) {
        rc = tg_gui_session_privacy_read(step, why, sizeof(why), stdout);
        return rc == -1 ? -1 : 1; /* refused: the others may be read */
    }
    if (step == TG_GUI_PRIVACY_KEYS) {
        rc = tg_gui_session_password_read(why, sizeof(why), stdout);
        secret_read();
        return rc == -1 ? -1 : 1;
    }
    if (step == TG_GUI_PRIVACY_KEYS + 1) {
        account_vanish = tg_gui_session_default_ttl(-1L, why, sizeof(why),
                                                    stdout);
        return account_vanish == -1L ? -1 : 1;
    }
    if (step == TG_GUI_PRIVACY_KEYS + 2) {
        account_often = tg_gui_session_top_peers(-1, why, sizeof(why),
                                                 stdout);
        return account_often == -1 ? -1 : 1;
    }
    step -= TG_GUI_PRIVACY_KEYS + 3;
    if (step < TERMS_STEPS) {
        return terms_read(step) != 0 ? -1 : 1;
    }
    account_ttl = tg_gui_session_account_ttl(0UL, why, sizeof(why), stdout);
    return account_ttl > 0L ? 0 : -1;
}

static int account_choices(settings *set, tg_gui_state *state, int id)
{
    const tg_mtproto_privacy *p;
    int k;

    set->id = id;
    set->choices = 0;
    set->now = -1;
    if (id == ACCOUNT_TTL) {
        for (k = 0; k < ACCOUNT_DAYS; ++k) {
            account_months(set->choice[k], sizeof(set->choice[0]),
                           (long)account_days[k]);
            if (account_ttl == (long)account_days[k]) {
                set->now = k;
            }
        }
        set->choices = ACCOUNT_DAYS;
        return SETTINGS_CHOOSE;
    }
    if (id == ACCOUNT_VANISH) {
        for (k = 0; k < ACCOUNT_VANISHES; ++k) {
            tg_gui_frontend_seconds(set->choice[k], sizeof(set->choice[0]),
                                    (unsigned long)account_vanish_for[k]);
            if (account_vanish == account_vanish_for[k]) {
                set->now = k;
            }
        }
        SETTINGS_PUT(set->choice[k], TG_STR(MSG_X_OTHER_TIME));
        set->choices = ACCOUNT_VANISHES + 1;
        set->now = set->now < 0 ? ACCOUNT_VANISHES : set->now;
        return SETTINGS_CHOOSE;
    }
    p = tg_gui_session_privacy(id - ACCOUNT_KEY);
    if (p == 0) {
        return SETTINGS_DONE;
    }
    if (p->partial) {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_PRIVACY_TOO_MANY));
        return SETTINGS_DONE;
    }
    /* who finds the number: everybody or the contacts, not nobody */
    set->choices = id - ACCOUNT_KEY == ACCOUNT_KEY_FIND ? 2 : 3;
    for (k = 0; k < set->choices; ++k) {
        column_plain(set->choice[k], sizeof(set->choice[0]), account_base(k));
    }
    set->now = p->base;
    return SETTINGS_CHOOSE;
}

/* The people suggested, or no more. */
static void account_often_set(tg_gui_state *state, int on)
{
    char why[48];
    int rc = tg_gui_session_top_peers(on, why, sizeof(why), stdout);

    if (rc >= 0) {
        account_often = rc;
        often_forget();
    } else {
        account_told(state, rc, why, "");
    }
}

int account_do(settings *set, tg_gui_state *state, int id)
{
    char name[96];
    char where[ACCOUNT_WHERE];

    set->id = id;
    if (id == ACCOUNT_PASSWORD || id == ACCOUNT_PASSCODE) {
        return id == ACCOUNT_PASSCODE ? SETTINGS_CODE : SETTINGS_SECRET;
    }
    if (id == ACCOUNT_PAYMENT || id == ACCOUNT_NAMED) {
        return id == ACCOUNT_NAMED ? SETTINGS_DEVICE : SETTINGS_PAYMENT;
    }
    if (id == ACCOUNT_OFTEN && account_often > 0) { /* it forgets them */
        SETTINGS_PUT(set->ask, TG_STR(MSG_X_TOP_PEERS_Q));
        SETTINGS_PUT(set->answers, TG_STR(MSG_X_TURN_OFF_CANCEL));
        return SETTINGS_ASK;
    }
    if (id == ACCOUNT_OFTEN) {
        account_often_set(state, 1);
        return SETTINGS_DONE;
    }
    if (id == ACCOUNT_FACELESS) {
        SETTINGS_PUT(set->ask, TG_STR(MSG_X_FACE_DELETE_Q));
        SETTINGS_PUT(set->answers, TG_STR(MSG_RQ_DELETE_CANCEL));
        return SETTINGS_ASK;
    }
    if (id == ACCOUNT_OTHERS) {
        column_plain(set->ask, sizeof(set->ask),
                     TG_STR(MSG_W_END_EVERY_OTHER_SESSION));
        column_plain(set->answers, sizeof(set->answers),
                     TG_STR(MSG_RQ_END_THEM_CANCEL));
        return SETTINGS_ASK;
    }
    if (id == ACCOUNT_SITES_OUT) {
        column_plain(set->ask, sizeof(set->ask),
                     TG_STR(MSG_W_WEBSITES_ALL_Q));
        column_plain(set->answers, sizeof(set->answers),
                     TG_STR(MSG_RQ_LOG_OUT_ALL_CANCEL));
        return SETTINGS_ASK;
    }
    if (id >= ACCOUNT_SITE) {
        const tg_mtproto_web_site *s = tg_gui_session_website(id -
                                                              ACCOUNT_SITE);

        tg_gui_driver_text_from_utf8(name, sizeof(name),
                                     s != 0 ? s->domain : "?");
        tg_locale_format(set->ask, sizeof(set->ask), ACCOUNT_TEXT_SITE_OUT,
                         name);
        SETTINGS_PUT(set->answers, ACCOUNT_TEXT_OUT_CANCEL);
        return SETTINGS_ASK;
    }
    if (id >= ACCOUNT_PERSON) {
        account_person(id - ACCOUNT_PERSON, name, sizeof(name));
        tg_locale_format(set->ask, sizeof(set->ask), ACCOUNT_TEXT_UNBLOCK,
                         name);
        column_plain(set->answers, sizeof(set->answers),
                     TG_STR(MSG_RQ_UNBLOCK_CANCEL));
        return SETTINGS_ASK;
    }
    if (id >= ACCOUNT_DEVICE) {
        account_device(id - ACCOUNT_DEVICE, name, sizeof(name), where,
                       sizeof(where));
        tg_locale_format(set->ask, sizeof(set->ask), ACCOUNT_TEXT_DEVICE_END,
                         name);
        if (where[0] != '\0' &&
            strlen(set->ask) + strlen(where) + 2U < sizeof(set->ask)) {
            strcat(set->ask, "\n");
            strcat(set->ask, where);
        }
        SETTINGS_PUT(set->answers, ACCOUNT_TEXT_END_CANCEL);
        return SETTINGS_ASK;
    }
    if (id >= ACCOUNT_KEY && id < ACCOUNT_KEY + TG_GUI_PRIVACY_KEYS &&
        id != ACCOUNT_KEY + ACCOUNT_KEY_FIND) {
        rules_begin(set, id - ACCOUNT_KEY);
        return SETTINGS_READ;
    }
    return account_choices(set, state, id);
}

int account_days_wanted(void)
{
    int is = account_other;

    account_other = 0;
    return is;
}

/* The messages of new chats go after so many seconds. */
static int account_vanish_set(tg_gui_state *state, long seconds)
{
    char why[48];
    long got = tg_gui_session_default_ttl(seconds, why, sizeof(why), stdout);

    if (got < 0L) {
        account_told(state, (int)got, why, "");
        return -2;
    }
    account_vanish = got;
    return 0;
}

int account_days_typed(tg_gui_state *state, const char *text)
{
    unsigned long seconds = terms_days_typed(text);

    state->status[0] = '\0';
    return seconds == 0UL ? -1 : account_vanish_set(state, (long)seconds);
}

/* What came of it, for the requester; nothing when a row shows it. */
void account_told(tg_gui_state *state, int rc, const char *why,
                  const char *done)
{
    if (rc == -2 && strncmp(why, "PREMIUM", 7U) == 0) {
        done = TG_STR(MSG_ST_PRIVACY_PREMIUM);
    } else if (rc == -2) {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        return;
    } else if (rc != 0) {
        done = TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM);
    }
    column_plain(state->status, sizeof(state->status), done);
}

void account_choose(settings *set, tg_gui_state *state, int k)
{
    int id = set->id;
    char why[48];
    int rc;

    state->status[0] = why[0] = '\0';
    if (k >= set->choices) {
        return;
    }
    if (id == ACCOUNT_OFTEN) {
        account_often_set(state, 0);
    } else if (id == ACCOUNT_FACELESS) {
        rc = tg_gui_session_own_photo_delete(why, sizeof(why), stdout);
        account_told(state, rc > 0 ? 0 : rc, why,
                     rc > 0 ? TG_STR(MSG_ST_X_NO_FACE)
                            : TG_STR(MSG_ST_PICTURE_TAKEN_AWAY));
    } else if (id == ACCOUNT_OTHERS) {
        rc = tg_gui_session_devices_end_others(stdout);
        account_told(state, rc == 0 ? 0 : -1, why,
                     TG_STR(MSG_ST_OTHER_SESSIONS_ENDED));
        (void)account_read(ACCOUNT_DEVICES, 0);
    } else if (id == ACCOUNT_SITES_OUT || id >= ACCOUNT_SITE) {
        rc = tg_gui_session_websites(id == ACCOUNT_SITES_OUT ? 2 : 1,
                                     id == ACCOUNT_SITES_OUT
                                         ? 0
                                         : id - ACCOUNT_SITE,
                                     why, sizeof(why), stdout);
        account_told(state, rc, why,
                     id == ACCOUNT_SITES_OUT ? TG_STR(MSG_ST_WEBSITES_ENDED)
                                             : TG_STR(MSG_ST_WEBSITE_ENDED));
        (void)account_read(ACCOUNT_SITES, 0);
    } else if (id >= ACCOUNT_PERSON) {
        rc = tg_gui_session_unblock(id - ACCOUNT_PERSON, why, sizeof(why),
                                    stdout);
        account_told(state, rc, why, "");
        (void)account_read(ACCOUNT_BLOCKED, 0);
    } else if (id >= ACCOUNT_DEVICE) {
        rc = tg_gui_session_device_end(id - ACCOUNT_DEVICE, why, sizeof(why),
                                       stdout);
        account_told(state, rc, why, ACCOUNT_TEXT_ENDED);
        (void)account_read(ACCOUNT_DEVICES, 0);
    } else if (id == ACCOUNT_VANISH && k == ACCOUNT_VANISHES) {
        account_other = 1;
    } else if (k < 0 || k == set->now) {
        return;
    } else if (id == ACCOUNT_VANISH) {
        (void)account_vanish_set(state, account_vanish_for[k]);
    } else if (id == ACCOUNT_TTL) {
        if (tg_gui_session_account_ttl(account_days[k], why, sizeof(why),
                                       stdout) > 0L) {
            account_ttl = (long)account_days[k];
        } else {
            account_told(state, why[0] != '\0' ? -2 : -1, why, "");
        }
    } else {
        rc = tg_gui_session_privacy_set(id - ACCOUNT_KEY, k, 0, why,
                                        sizeof(why), stdout);
        account_told(state, rc, why, "");
    }
}
