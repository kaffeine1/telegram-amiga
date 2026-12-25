/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The chats opened from a search, the last one first: their ids, in a file,
 * and their rows in the list while the search field is empty. No toolkit
 * here.
 */
#ifndef RECENT_H
#define RECENT_H

#include "dv.h"

#define RECENT_MAX 20

void recent_load(const char *path);
/* A chat was opened from a search. */
void recent_add(unsigned long id_hi, unsigned long id_lo);
/* None of them any more, nor the file. */
void recent_clear(void);
int recent_count(void);
/* Of the chats listed those are left, in their order; how many there are. */
int recent_rows(tg_gui_state *state);

/* The people written to most, over those: _ask asks Telegram, once a session
   (1 = it did, now), _tell takes who they are from all the chats listed.
   _forget: they are asked for again. */
#define OFTEN_MAX 20
int often_ask(void);
void often_tell(const tg_gui_state *state);
int often_known(void); /* how many Telegram told of */
void often_forget(void);
dv_strip *often_strip(void);
unsigned long often_index(int k); /* the chat of the k-th, 0 = none */

#endif
