/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * How a chat with this account begins: the links that open one, and the
 * intro that is read before the first message. Their pages, for business.h.
 */

#ifndef LINKS_H
#define LINKS_H

#include "business.h"

/* BUSINESS_LINKS, BUSINESS_LINK and BUSINESS_INTRO: as the calls of
   business.h. */
int links_is_page(int page);
const char *links_title(int page);
int links_read(int page);
void links_rows(settings *set, int page);
int links_do(settings *set, tg_gui_state *state, int id);
int links_yes(settings *set, tg_gui_state *state);
const char *links_typed(settings *set, tg_gui_state *state,
                        const char *const *text);
/* The address of the link that is open. */
const char *links_which(void);

/* The intro, as it is set now, to be changed; and saving that. */
void links_intro_begin(void);
int links_changed(void);
int links_save(tg_gui_state *state);

#endif
