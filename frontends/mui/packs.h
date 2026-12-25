/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The sets of stickers and of custom emoji: the account's, those Telegram
 * recommends, the archived ones. Two pages of the settings' box, reached
 * from the chat settings and from the panel. No toolkit here.
 */

#ifndef PACKS_H
#define PACKS_H

#include "settings.h"

#define PACKS_PAGE 7850       /* the sets of stickers, */
#define PACKS_PAGE_EMOJI 7851 /* of custom emoji */
#define PACKS_TAB 7852        /* + which list */
#define PACKS_MORE 7855
#define PACKS_LARGE 7856 /* switches: an emoji alone is shown large, */
#define PACKS_LOOP 7857  /* stickers go on moving */
#define PACKS_ROW 7860   /* + PACKS_STEP times which row */
#define PACKS_ACT 7861   /* the same, what is at its right */
#define PACKS_LAST 7869
#define PACKS_STEP 10000
#define PACKS_MAX 130 /* rows */

/* What can be done with a set, beside opening it: packs_act's. */
#define PACKS_OPEN 0
#define PACKS_ADD 1
#define PACKS_REMOVE 2
#define PACKS_UP 3
#define PACKS_DOWN 4

/* What is left to the window after packs_do and packs_act. */
#define PACKS_SHOW 0  /* the rows are others, state->status may say why */
#define PACKS_READ 1  /* packs_read is to be called */
#define PACKS_SEE 2   /* the set packs_see() says, in the panel */
#define PACKS_LOOK 3  /* a switch: the look file and the chat */

int packs_is(int id);
int packs_is_page(int page);
const char *packs_title(int page);
/* Where the pages were reached from. */
int packs_back(void);
/* The rows in the chat settings: the way here, and the switches. */
void packs_doors(settings *set);
void packs_rows(settings *set);
/* The lists of the page, asked: 0, -1 = no answer. */
int packs_read(int page);
int packs_do(settings *set, tg_gui_state *state, int id);
int packs_act(settings *set, tg_gui_state *state, int id, int act);
/* What the menu of the row `id` has: PACKS_ADD... as bits, 0 = no row. */
int packs_can(const settings *set, int id);
/* Its tab for the panel, and 1 = its emoji are custom ones. */
int packs_see(int *emoji);
/* The picture of one of the sets between y and end of the rows that has
   none yet, one request: 1 = the rows have changed. */
int packs_step(settings *set, int y, int end);
/* The page is closed: what was read for it is let go. */
void packs_end(void);

/* The two switches, and their lines in the look file. */
int packs_large(void);
int packs_loop(void);
void packs_begin(void);
int packs_line(const char *line); /* 0 = it is another one */
#define PACKS_LINES 32
void packs_write(char *out);

#endif
