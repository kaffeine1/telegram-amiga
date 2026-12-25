/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What goes with the account's own name: the emoji beside it, and its
 * colour. Telegram gives both to who has Premium.
 */

#ifndef SELF_H
#define SELF_H

#include "settings.h"

/* The pages, from the first of the settings. */
#define SELF_STATUS 7700
#define SELF_COLOR 7701

#define SELF_EMOJI 7710 /* 0 = none, else + 1 + which of Telegram's */
#define SELF_HUE 7760   /* + which of the colours */
#define SELF_LAST 7799

int self_is_page(int page);
const char *self_title(int page);
/* The rows that lead to them. */
void self_doors(settings *set);
/* What the page needs: 0, or -1 = no answer. */
int self_read(int page);
void self_rows(settings *set, int page);
/* 1 = that row is one of these, the doors too. */
int self_is(int id);
int self_do(settings *set, tg_gui_state *state, int id);
/* For how long: choice k. */
void self_choose(settings *set, tg_gui_state *state, int k);

#endif
