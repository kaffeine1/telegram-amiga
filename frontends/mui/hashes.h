/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Where a hashtag is looked for: the open chat, all of one's own, or what
 * the public channels write. The strip over the list that offers them.
 */
#ifndef HASHES_H
#define HASHES_H

#include "dv.h"

#define HASHES_CHAT 0
#define HASHES_MINE 1
#define HASHES_POSTS 2

/* Whether what is looked for begins with a hashtag, and, when it is one
   and nothing else, its word without the sign (else ""). */
int hashes_word(const char *words, char *tag, unsigned long size);

/* The hashtags written here, the last one first, kept in a file. */
#define HASHES_KEPT 40
void hashes_load(const char *path);
void hashes_note(const char *text); /* those of a text that was sent */
/* The one at the caret, being written: how long it is without its sign, and
   where that stands; -1 = there is none. */
int hashes_typed(const char *text, int caret, int *start);
/* The rows for those that begin so and go on; how many. _drop: no more. */
int hashes_rows(dv_people *p, const char *begin);
void hashes_drop(const char *tag);

/* The strip, as wide as w, from the place `first` on; `now` is the one in
   use. Its height. */
int hashes_strip(dv_canvas *c, int x, int y, int w, int first, int now,
                 int over, int draw);
/* The one at a place of the strip, or -1. */
int hashes_strip_at(dv_canvas *c, int w, int first, int x, int y);

#endif
