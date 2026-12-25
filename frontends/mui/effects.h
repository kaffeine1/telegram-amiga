/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The effects of the messages of a private chat: the strip they are chosen
 * from, the small emoji by the time of a message that has one, and the
 * drawing that plays once over the chat when it arrives or that emoji is
 * clicked. The drawing itself is moves.c's.
 */

#ifndef EFFECTS_H
#define EFFECTS_H

#include "dv.h"

/* Those there are into the strip of the menu: some and an arrow, or `all`;
   the one with this id is the chosen one, a lock is on those this account
   may not send. How many. */
int effects_strip(dv_popup *p, int all, unsigned long id_hi,
                  unsigned long id_lo);
#define EFFECTS_NONE 0
#define EFFECTS_ONE 1  /* *id_hi, *id_lo */
#define EFFECTS_SHUT 2 /* not without Premium */
#define EFFECTS_ALL 3  /* the arrow */
int effects_at(int k, unsigned long *id_hi, unsigned long *id_lo);

/* The emoji of a message's effect, for dv_chat_effects(). */
unsigned long effects_face(const tg_gui_message *m);

/* The messages are others now: the newest that arrived in the open chat
   with an effect plays it, if it `may`. `now` is moves.c's clock. */
void effects_look(const tg_gui_state *s, unsigned long now, int may);
void effects_play(const tg_gui_message *m, unsigned long now);
/* 1 = one played, or could not be had, and the chat is to be painted
   without it. */
int effects_beat(unsigned long now);
int effects_on(void);
/* That document is the one that plays. */
int effects_is(unsigned long id_hi, unsigned long id_lo);
/* The chat at (x, y) is about to be painted: this is where it plays. */
void effects_place(const dv_chat *v, const tg_gui_state *s, int x, int y,
                   int w, int h, int scroll);
/* 1 = that document's place lies under it as it was placed: what moves
   there stands still meanwhile. */
int effects_over(unsigned long id_hi, unsigned long id_lo, int x, int y,
                 int w, int h);
/* Over the chat, with the picture that `picture` gives, and a `spot` for the
   next ones. */
void effects_paint(dv_canvas *c, const dv_chat *v, const tg_gui_state *s,
                   int x, int y, int w, int h, int scroll,
                   const unsigned char *(*picture)(unsigned long id_hi,
                                                   unsigned long id_lo,
                                                   int w, int h));

#endif
