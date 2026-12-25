/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What goes with the next message, over the composer: messages picked to be
 * forwarded to this chat, and the page of the first link being written.
 */
#ifndef AMIGRAM_MUI_CARRY_H
#define AMIGRAM_MUI_CARRY_H

#include "dv.h"

/* The menu of the messages: what each of its lines does. */
#define CARRY_NAMES 7350    /* with who wrote them, or without */
#define CARRY_CAPTIONS 7351 /* the same of the words of a picture */
#define CARRY_OTHER 7352    /* to another chat: the window asks which */
#define CARRY_NOT 7353

/* messages[] picked in the open chat, or the one numbered id: they are kept
   for the chat `to`. 1 = there are some. */
int carry_take(const tg_gui_state *state, unsigned long id, int picked,
               unsigned long to);
/* The same ones for another chat. */
void carry_to(unsigned long to);
void carry_drop(void);
/* How many wait for the open chat; 0 = none, or its topic is not chosen. */
int carry_here(const tg_gui_state *state);
/* What the strip says of them. */
void carry_says(char *title, unsigned long title_size, char *text,
                unsigned long text_size);
void carry_menu(dv_popup *p);
/* A line of the menu that is only about how they go. 1 = it was one. */
int carry_turn(int what);
/* They go to the open chat. 0 = done, and none waits any more. */
int carry_go(FILE *stream);

/* The text being written has changed (0 = none is): 1 = the strip has. */
int carry_typed(const char *input);
/* A quiet turn: asks for the page once the words stay as they are for a
   while. 1 = the strip has changed. */
int carry_beat(FILE *stream);
/* Whether there is a page to show, and what it says. */
int carry_page(char *title, unsigned long title_size, char *text,
               unsigned long text_size);
/* No page with this link. */
void carry_page_off(void);
/* The text goes without it: 1 = its page was taken off. */
int carry_plain(void);

int carry_self_test(void);

#endif
