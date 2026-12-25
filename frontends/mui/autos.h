/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What Telegram Business sends by itself: the greeting and the answer of
 * who is away. Their pages, for business.h.
 */

#ifndef AUTOS_H
#define AUTOS_H

#include "business.h"

/* BUSINESS_HELLO, BUSINESS_AWAY and BUSINESS_WHO, the chats of either: as
   the calls of business.h. */
int autos_is_page(int page);
int autos_back(int page);
const char *autos_title(int page);
int autos_read(void);
/* Before its page is shown: the greeting, or who is away. */
void autos_begin(int away);
void autos_rows(settings *set, int page);
int autos_do(settings *set, tg_gui_state *state, int id);
int autos_changed(void);
int autos_save(tg_gui_state *state);
void autos_cancel(void);
/* The moment the calendar is for, by the clock on the screen. */
unsigned long autos_date(const char **title);
void autos_dated(unsigned long when);

#endif
