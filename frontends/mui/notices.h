/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The chats with notice settings of their own: a page of the settings' box
 * for each kind, reached from that of the notices.
 */
#ifndef NOTICES_H
#define NOTICES_H

#include "settings.h"

/* The pages (settings.page): people, groups, channels. */
#define NOTICES_PEOPLE 7310
#define NOTICES_GROUPS 7311
#define NOTICES_CHANNELS 7312

#define NOTICES_NONE 7319 /* every one of them goes */
#define NOTICES_CHAT 7320 /* + which: a row to press */
#define NOTICES_LAST 7399 /* TG_GUI_NOTICE_EXCEPTIONS_MAX of them */

int notices_is_page(int page);
const char *notices_title(int page);
/* The page they were reached from. */
int notices_back(void);
/* The rows that lead to them, at the foot of `from`. */
void notices_doors(settings *set);
void notices_rows(settings *set, int page);
/* As those of account.h. */
int notices_read(int page);
int notices_do(settings *set, int id);
void notices_choose(settings *set, tg_gui_state *state, int k);

/* How many seconds these make, as they were typed: "" is none. 0 = they are
   no numbers, or it is less than a minute or more than 365 days. */
unsigned long notices_span(const char *days, const char *hours,
                           const char *minutes);
/* The answers to "for how long", with one more for another time before
   "until I unmute"; NOTICES_ANOTHER is its number. */
#define NOTICES_ANOTHER 3
#define NOTICES_ANSWERS 200
void notices_answers(char out[NOTICES_ANSWERS]);

#endif
