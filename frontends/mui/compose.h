/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The composer's text and what a key or the mouse does to it. The text, the
 * caret and the selection are the state's own (input, input_caret,
 * in_sel_*), so the drafts, the emoticons and the sending find them where
 * they always are. No toolkit here, and nothing drawn.
 */

#ifndef COMPOSE_H
#define COMPOSE_H

#include "tg_gui.h"

#define COMPOSE_UNDO 40

/* What an edit is: a run of the same small ones is undone together. */
#define COMPOSE_TYPED 1
#define COMPOSE_ERASED 2
#define COMPOSE_WHOLE 3 /* always one step of its own */

typedef struct compose {
    char *text[COMPOSE_UNDO];
    int caret[COMPOSE_UNDO];
    int count; /* the texts kept, oldest first */
    int at;    /* below it the undo's, over it the redo's */
    int kind;
} compose;

/* The text has become another one (a chat opened, a message sent): nothing
   to undo. */
void compose_forget(compose *u);

/* `mark` and `end` round what is chosen, which stays chosen, or round the
   caret; there already, they go. */
void compose_wrap(compose *u, tg_gui_state *s, const char *mark,
                  const char *end);
/* "> " before each line that is chosen, or that has the caret; there
   already before all of them, they go. */
void compose_quote(compose *u, tg_gui_state *s);
/* What is chosen, or all of it, without its marks. 1 = there were some. */
int compose_plain(compose *u, tg_gui_state *s);
/* Text at the caret, in the selection's place. How much of it went in. */
unsigned long compose_insert(compose *u, tg_gui_state *s, const char *text,
                             unsigned long len, int kind);
/* A character typed: a space or a line feed also turns ":)" before it into
   its emoji. */
void compose_type(compose *u, tg_gui_state *s, char typed);
/* Emoji `index` of the sheet. 0 = no room. */
int compose_emoji(compose *u, tg_gui_state *s, unsigned long index);
/* The selection, or what is before (dir -1) or after the caret: a
   character, or with `word` as far as the word goes. 1 = the text changed. */
int compose_erase(compose *u, tg_gui_state *s, int dir, int word);
int compose_undo(compose *u, tg_gui_state *s);
int compose_redo(compose *u, tg_gui_state *s);
int compose_can_undo(const compose *u);

/* 1 = something is selected: from..to. */
int compose_selected(const tg_gui_state *s, unsigned long *from,
                     unsigned long *to);
/* The caret to `to`; with `select` the selection grows that way. */
void compose_move(tg_gui_state *s, unsigned long to, int select);
/* Where a step from `at` leads. */
unsigned long compose_step(const tg_gui_state *s, unsigned long at, int dir,
                           int word);
void compose_select_word(tg_gui_state *s, unsigned long at);
void compose_select_all(tg_gui_state *s);
/* The selection's text into out (cap bytes); its length. */
unsigned long compose_copy(const tg_gui_state *s, char *out,
                           unsigned long cap);
/* A text from the clipboard made fit for the composer, in place: line feeds
   whatever ends its lines, no other control bytes. Its new length. */
unsigned long compose_clean(char *text, unsigned long len);

#endif
