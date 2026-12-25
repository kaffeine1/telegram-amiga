/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What is being written put into another language before it is sent, by
 * Telegram, for a Premium account. No toolkit here.
 */

#ifndef ABROAD_H
#define ABROAD_H

#include "compose.h"

/* The languages in the order they are offered: language number k of
   tongue.h, -1 = no more. The first is the one the others write in here,
   or the last one chosen, when *likely says so. */
int abroad_order(const tg_gui_state *state, int k, int *likely);
/* What is in the composer in language `to`; the original is a step of the
   undo behind it. tg_gui_session_translate_text's answers. */
int abroad_go(compose *u, tg_gui_state *state, int to, char *why,
              unsigned long size);
/* The same, rewritten: tg_gui_session_rewrite's `how` and answers. */
int abroad_rewrite(compose *u, tg_gui_state *state, int how, char *why,
                   unsigned long size);
/* 1 = the composer holds a translation, as it came. */
int abroad_there(const compose *u, const tg_gui_state *state);
/* What was written, again. 1 = it is there. */
int abroad_back(compose *u, tg_gui_state *state);
/* The composer has another text. */
void abroad_forget(void);

#endif
