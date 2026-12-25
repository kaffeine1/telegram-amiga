/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What is behind the chats: Telegram's wallpapers and pictures of one's
 * own, for all of them or for the open one alone, and the look a chat has
 * by its emoji. Pages of the settings' box, and what the look file has of
 * it. No toolkit here.
 */

#ifndef WALLS_H
#define WALLS_H

#include "settings.h"

#define WALLS_PAGE 7880      /* the gallery, for all chats, */
#define WALLS_PAGE_CHAT 7881 /* for the open one */
#define WALLS_PAGE_SEE 7882  /* one of them, before it is taken */
#define WALLS_FILE 7883
#define WALLS_NONE 7884
#define WALLS_BLUR 7885
#define WALLS_APPLY 7886
#define WALLS_BOTH 7887 /* for the other person too */
#define WALLS_CELL 7890 /* + WALLS_STEP times which of the gallery */
#define WALLS_PAGE_THEMES 7900 /* the looks the open chat may have */
#define WALLS_THEME 7901 /* + WALLS_STEP times which, 0 = none */
#define WALLS_LAST 7901
#define WALLS_THEMES 48
#define WALLS_STEP 10000
#define WALLS_MAX 200
#define WALLS_PATH 256

/* What is left to the window after walls_do, walls_pick, walls_step. */
#define WALLS_SHOW 0 /* the rows are others, state->status may say why */
#define WALLS_READ 1 /* walls_read is to be called */
#define WALLS_ASK 2  /* a picture's file, for walls_pick */
#define WALLS_SET 3  /* all chats have another: the look file, the chat */
#define WALLS_SENT 4 /* the open chat has another, Telegram has taken it */
#define WALLS_IDLE 5 /* nothing: walls_step's */

int walls_is(int id);
int walls_is_page(int page);
const char *walls_title(int page);
int walls_back(int page); /* -1 = the box is closed */
/* The row in the chat settings. */
void walls_door(settings *set);
void walls_rows(settings *set, const tg_gui_state *state);
/* The gallery, asked: 0, -1 = no answer. */
int walls_read(int page);
int walls_do(settings *set, tg_gui_state *state, int id);
int walls_pick(settings *set, tg_gui_state *state, const char *path);
/* For the beat: more of the one looked at is here. */
int walls_step(const settings *set);
/* The pages are closed: what was read for them is let go. */
void walls_end(void);

/* What is behind all chats: the lines of the look file, and then it is
   read. walls_file: the picture's path, "" = there is none. */
void walls_begin(void);
int walls_line(const char *line); /* 0 = it is another one */
#define WALLS_LINES (WALLS_PATH + 200)
void walls_write(char *out);
void walls_start(void);
const char *walls_file(void);

/* The open chat's own, and its look, for the beat and when another chat is
   opened: 1 = it is to be drawn anew. */
int walls_chat(void);

#endif
