/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The quick replies of Telegram Business: messages kept under a short name.
 * Their two pages, for business.h, and the list a "/" typed in a private
 * chat gives.
 */

#ifndef REPLIES_H
#define REPLIES_H

#include "business.h"
#include "dv.h"

/* The page of the reply with that name, which need not be there yet, opened
   from the page `from`; and what is behind it, and over it. */
int replies_open(settings *set, const char *name, int from);
int replies_from(void);
const char *replies_title(void);
/* BUSINESS_REPLIES and BUSINESS_REPLY: as the calls of business.h. */
int replies_read(int page);
void replies_rows(settings *set, int page);
int replies_do(settings *set, tg_gui_state *state, int id);
int replies_yes(settings *set, tg_gui_state *state);
const char *replies_typed(settings *set, tg_gui_state *state,
                          const char *const *text);

/* Those whose names start with `typed`, in the list over the text field:
   how many; which[] is their place in the session's. */
int replies_list(dv_people *p, const char *typed, int *which);

#endif
