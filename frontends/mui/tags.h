/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The tags of Saved Messages: what an account with Telegram Premium puts on
 * its own messages in the reactions' place. Their names, how one is drawn
 * (the end of it is a point, with the hole for the string), and the rows of
 * them over the list while Saved Messages are searched.
 */

#ifndef AMIGRAM_MUI_TAGS_H
#define AMIGRAM_MUI_TAGS_H

#include "dv.h"
#include "tg_reaction.h"

#define TAGS_CHIP_H 26

/* The tags as the session has them. 1 = something changed. */
int tags_take(const tg_mtproto_saved_tag *list, int n);
int tags_count(void);
const tg_reaction *tags_at(int k); /* 0 past the end */
/* The name of one, in the window's text: "" when it has none. */
const char *tags_name(const tg_reaction *what);

/* The one the search is for: 0 = none. */
void tags_choose(const tg_reaction *what);
const tg_reaction *tags_chosen(void);

/* One tag, `times` after its name when it is not 0. Its width. */
int tags_chip(dv_canvas *c, const tg_reaction *what, unsigned long times,
              int x, int y, unsigned long tint, int alpha, unsigned long ink,
              int draw);
/* The rows of all in a strip as wide as w; their height. */
int tags_strip(dv_canvas *c, int x, int y, int w, int over, int draw);
/* The tag at a place of the strip, or -1. */
int tags_strip_at(dv_canvas *c, int w, int x, int y);

#endif
