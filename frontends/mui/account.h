/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The settings that Telegram keeps, not this program: who sees what, who
 * is blocked, and the devices the account is open on.
 */
#ifndef ACCOUNT_H
#define ACCOUNT_H

#include "settings.h"

/* The pages (settings.page); below SETTINGS_PAGE. */
#define ACCOUNT_PRIVACY 801
#define ACCOUNT_DEVICES 802
#define ACCOUNT_BLOCKED 803 /* reached from ACCOUNT_PRIVACY */

/* What a row does. */
#define ACCOUNT_PROFILE 804 /* the window's: a form */
#define ACCOUNT_PHOTO 805   /* the window's: a file */
#define ACCOUNT_OTHERS 806  /* every other device out */
#define ACCOUNT_SITES 807   /* a page too, from ACCOUNT_PRIVACY */
#define ACCOUNT_SITES_OUT 808 /* out of them all */
#define ACCOUNT_FACELESS 809 /* no photo any more */
#define ACCOUNT_PASSWORD 822 /* the window's: a form */
#define ACCOUNT_PASSCODE 823 /* the same */
#define ACCOUNT_VANISH 824 /* after how long new chats' messages go */
#define ACCOUNT_OFTEN 825  /* the people written to most, suggested */
#define ACCOUNT_PAYMENT 826 /* the window's: a form */
#define ACCOUNT_NAMED 827  /* this device: the same */
#define ACCOUNT_KEY 810     /* + the privacy key */
#define ACCOUNT_TTL 829     /* how long before the account goes */
#define ACCOUNT_DEVICE 830  /* + which device */
#define ACCOUNT_PERSON 850  /* + which of the blocked */
#define ACCOUNT_SITE 900    /* + which website */

int account_is_page(int id);
const char *account_title(int page);
/* The page behind this one, 0 = the first. */
int account_back(int page);
/* The rows of a page, from what was read last. */
void account_rows(settings *set, int page);
/* One request of those a page needs, step from 0: 1 = there is another, 0
   = that was the last, -1 = no answer. */
int account_read(int page, int step);
/* A row was pressed: SETTINGS_CHOOSE, SETTINGS_ASK or SETTINGS_DONE. */
int account_do(settings *set, tg_gui_state *state, int id);
/* Choice k of set->id, or (k < 0) yes to what set->ask asked. */
void account_choose(settings *set, tg_gui_state *state, int k);
/* A birthday as it is typed, DD.MM.YYYY or DD.MM, no later than day `today`
   (since 1970): 1 = one, 0 = nothing there, -1 = no such date. year 0 = not
   given. */
int account_birthday(const char *text, unsigned long today, int *day,
                     int *month, int *year);
/* And as it is shown; out holds 16. */
void account_birthday_text(char *out, int day, int month, int year);
/* The name of a privacy key, and of who a rule is for. */
const char *account_key(int k);
const char *account_base(int base);
/* What came of a request, in state->status: refused (-2, why), no answer
   (-1), or done. */
void account_told(tg_gui_state *state, int rc, const char *why,
                  const char *done);

/* Another time than those offered was chosen for ACCOUNT_VANISH: the window
   asks for it (once told, no more). What was typed in: 0 = done, -1 = no
   number of days, -2 = Telegram's no, in state->status. */
int account_days_wanted(void);
int account_days_typed(tg_gui_state *state, const char *text);
/* "3 months", for so many days. */
void account_months(char *out, unsigned long size, long days);

#endif
