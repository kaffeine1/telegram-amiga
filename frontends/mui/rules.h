/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Who sees one of the things of the privacy page: everybody, the contacts
 * or nobody, and those for whom it is not so.
 */
#ifndef RULES_H
#define RULES_H

#include "settings.h"

/* The pages (settings.page). */
#define RULES_PAGE 5000
#define RULES_ALLOW 5001 /* the contacts, to choose who always sees it */
#define RULES_DENY 5002  /* or never */

/* What a row does. */
#define RULES_BASE 5010 /* + TG_MTPROTO_PRIVACY_... */
#define RULES_NONE 5020 /* every exception away */
#define RULES_IN 5100   /* + which of those let in, to take away */
#define RULES_OUT 5200  /* + which of those kept out */
#define RULES_WHO 5300  /* + which contact */
#define RULES_LAST 5999

int rules_is_page(int page);
/* The page of privacy key k; to be read next. */
void rules_begin(settings *set, int k);
const char *rules_title(int page);
int rules_back(int page);
void rules_rows(settings *set, int page);
/* As account_read, account_do and account_choose. */
int rules_read(int page, int step);
int rules_do(settings *set, tg_gui_state *state, int id);
void rules_choose(settings *set, tg_gui_state *state);

#endif
