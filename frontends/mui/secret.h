/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The two-step password that was forgotten, and the address the sign-in
 * codes are mailed to. Rows of the pages of account.h.
 */

#ifndef SECRET_H
#define SECRET_H

#include "settings.h"

#define SECRET_FORGOT 7950 /* the password: a code by email, or 7 days */
#define SECRET_MAIL 7951   /* another address for the sign-in codes */

int secret_is(int id);
/* What the account has: a password, an address to recover it, the seconds
   until it goes away (0 = it may go now, -1 = nobody asked for that), and
   the address of the sign-in codes as Telegram shows it, "" = none. */
void secret_known(int has, int recovery, long wait, const char *mail);
/* The same, from what the session read last. */
void secret_read(void);
void secret_forgot_row(settings *set);
void secret_mail_row(settings *set);
/* SETTINGS_ASK, or SETTINGS_MAIL for the address. */
int secret_do(settings *set, int id);
/* Answer k (0 = the first) to what was asked. */
void secret_choose(settings *set, tg_gui_state *state, int k);
/* Where the code went: the window asks for it (once told, no more), 0 = no
   code is awaited. */
const char *secret_mailed(void);

#endif
