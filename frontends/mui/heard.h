/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * How what is heard goes on: how fast, voices and music apart, and what
 * comes after a song. No toolkit here.
 */

#ifndef HEARD_H
#define HEARD_H

#include "tg_gui.h"

/* Of 100: a voice message's, or (1) music's. */
int heard_pace(int song);
void heard_pace_next(int song); /* 100, 150, 200, and 100 again */
const char *heard_pace_text(int percent); /* "1.5x" */

/* What comes after a song: 0 = the rest of the chat's, 1 = and the first of
   them again, 2 = the same one. */
int heard_repeat(void);
void heard_repeat_next(void);
int heard_shuffle(void);
void heard_shuffle_turn(void);
/* Song `id` begins: a shuffle does not take it again before the others. */
void heard_begins(unsigned long id);
/* The song of the open chat that comes after `id`, or (`way` < 0) before
   it: its message, -1 = there is none. `ended`: that one has come to its
   end, else a button was pressed. */
int heard_beside(const tg_gui_state *state, unsigned long id, int way,
                 int ended);

/* A line of the file the looks are kept in, and that line read: 1 = it was
   this one. */
#define HEARD_LINE 64
void heard_write(char *line);
int heard_read(const char *line);

#endif
