/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * How this program behaves on this machine, for whoever uses it: when it
 * locks itself, and the like. Kept in the look file; rows of the settings'
 * box. No toolkit here.
 */

#ifndef HABITS_H
#define HABITS_H

#include "settings.h"

#define HABITS_LOCK 7501 /* after how long the window locks itself */
#define HABITS_SEND 7502 /* the key that sends */
#define HABITS_TWICE 7503 /* what a double click beside a message does */
#define HABITS_QUICK 7504 /* the reaction it gives */
#define HABITS_SUGGEST 7505 /* stickers for the emoji that was written */
#define HABITS_PAGE 7510  /* what moves: a page */
#define HABITS_MOVE 7511  /* + HABITS_STICKERS...: its switches */
#define HABITS_MUTED 7520 /* the folders' numbers have the muted chats in */
#define HABITS_LAST 7599

void habits_begin(void); /* as it is before anything was chosen */
/* A line of the look file; 0 = it is another one. */
int habits_read(const char *line);
/* All of them, for that file. */
#define HABITS_LINES 160
void habits_write(char *out);

/* The passcode is wanted again: nobody has touched the window since
   `touched`. A clock put back does not lock. */
int habits_away(unsigned long touched, unsigned long now);

/* RETURN sends what is written, or (0) starts a line. */
int habits_sends(int shift, int ctrl);
/* A double click beside a message reacts to it, or (0) replies. */
int habits_twice(void);
int habits_suggest(void); /* stickers are offered for an emoji */
/* With which reaction, 0 = it was not asked for yet. _ask does, one request:
   0, or -1 = no answer. _set changes it for a plain emoji. */
const tg_reaction *habits_quick(void);
int habits_quick_ask(void);
void habits_quick_set(tg_gui_state *state, unsigned long cp);

/* What moves by itself; the rest stands still on its first picture. */
#define HABITS_STICKERS 0
#define HABITS_EMOJI 1
#define HABITS_EFFECTS 2
#define HABITS_GIFS 3
#define HABITS_MOVES 4
int habits_moves(int what);

int habits_muted(void); /* they do */
void habits_count_row(settings *set);

/* The page of that, the row that leads to it, and the page it was reached
   from. */
const char *habits_title(void);
void habits_door(settings *set);
void habits_rows(settings *set);
int habits_back(void);
/* The row under the passcode, and those about writing. */
void habits_lock_row(settings *set);
void habits_writing_rows(settings *set);
/* 1 = that row is one of these. */
int habits_is(int id);
int habits_do(settings *set, int id);
void habits_choose(settings *set, tg_gui_state *state, int k);

#endif
