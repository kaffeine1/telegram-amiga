/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A chat with somebody not known: the strip with what may be answered, and
 * the card with what Telegram tells of them. stranger.c asks and words it,
 * dv_stranger.c draws. No toolkit here.
 */

#ifndef STRANGER_H
#define STRANGER_H

#include "column.h"
#include "dv.h"

/* What the buttons of the strip do. */
#define STRANGER_ADD 1
#define STRANGER_BLOCK 2
#define STRANGER_LEAVE 3 /* a group or a channel: spam, and out of it */
#define STRANGER_SHARE 4
#define STRANGER_NOT_SPAM 5
#define STRANGER_UNARCHIVE 6
#define STRANGER_CROSS 7

typedef struct dv_asks {
    char note[128]; /* over the buttons, "" = nothing */
    int count;
    int what[2]; /* STRANGER_... */
    char text[2][96];
} dv_asks;
int dv_asks_h(dv_canvas *c, const dv_asks *s, int w);
/* What is at (x, y) of it, 0 = nothing. */
int dv_asks_at(dv_canvas *c, const dv_asks *s, int w, int x, int y);
void dv_asks_paint(dv_canvas *c, const dv_asks *s, int x, int y, int w,
                    int over);

/* The card at the start of the chat. */
#define DV_STRANGER_ROWS 3
typedef struct dv_stranger {
    char name[TG_GUI_NAME_MAX];
    int rows;
    char label[DV_STRANGER_ROWS][48];
    char value[DV_STRANGER_ROWS][64];
    int groups;       /* the row that leads to the groups in common, -1 */
    int official;     /* Telegram has verified them */
    char news[2][96]; /* on pills of their own, "" = none */
} dv_stranger;
int dv_stranger_h(dv_canvas *c, const dv_stranger *s, int w);
void dv_stranger_paint(dv_canvas *c, const dv_stranger *s, int x, int y,
                       int w);
/* 1 = (x, y) of it is on the row of the groups in common. */
int dv_stranger_at(dv_canvas *c, const dv_stranger *s, int w, int x, int y);

/* Asks Telegram of the open chat, once: 1 = there is something new to show.
   What it needs of the chat's page is wanted of `about`. */
int stranger_step(const tg_gui_state *state, column *about);
/* The same out of an answer, for the preview. */
struct tg_mtproto_peer_settings;
void stranger_told(const tg_gui_state *state,
                   const struct tg_mtproto_peer_settings *is);
/* What there is for the open chat, 0 = nothing. */
const dv_asks *stranger_strip(const tg_gui_state *state);
const dv_stranger *stranger_card(const tg_gui_state *state,
                                 const column *about);
/* 1 = Telegram wants to know of spam from them too. */
int stranger_reports(void);
/* The strip was answered and goes; or the chat is asked about again; or
   nothing is known of any chat: another account. */
void stranger_answered(void);
void stranger_unarchived(const tg_gui_state *state);
void stranger_again(void);
void stranger_forget(void);
/* The country of a number by its two letters, "" = no such one; and how long
   ago something was, "3 days ago". */
const char *stranger_country(const char *code, char out[48]);
void stranger_ago(char out[64], unsigned long date, unsigned long now);

#endif
