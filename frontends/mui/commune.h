/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Communities: what the menu of a row of the list offers about them, and
 * the doing of it. No toolkit here: the questions go through the ui.
 */
#ifndef COMMUNE_H
#define COMMUNE_H

#include "tg_gui.h"
#include "tg_gui_frontend.h"

/* What a line of the menu does; beside the other lines of a row's menu. */
#define COMMUNE_FIRST 40
#define COMMUNE_APART 40  /* the community's row: its chats one by one */
#define COMMUNE_GATHER 41 /* and back into one row */
#define COMMUNE_ADD 42    /* the chat into a community */
#define COMMUNE_MAKE 43   /* a community around it: asks for a name */
#define COMMUNE_SHOWN 44  /* shown to every member, or hidden from them */
#define COMMUNE_REMOVE 45
#define COMMUNE_ASKING 46 /* the chats that ask to join */
#define COMMUNE_JOIN 47   /* a chat of it this account is not in */
#define COMMUNE_READ 48
#define COMMUNE_BAN 49    /* a member out of all its chats... */
#define COMMUNE_UNBAN 50  /* ...or back */
#define COMMUNE_RENAME 51 /* the community itself: asks for a name */
#define COMMUNE_WHO 52    /* who can add chats to it */
#define COMMUNE_ERASE 53
#define COMMUNE_LAST 53

#define COMMUNE_LINES 7
#define COMMUNE_NAME 127 /* the longest name, Latin-1 */

typedef struct commune_line {
    int id;
    int icon; /* DV_ICON_... */
    char text[96];
} commune_line;

/* The lines for `row`, at most COMMUNE_LINES; row 0 = the way back over a
   community's chats. Returns how many. */
int commune_menu(const tg_gui_state *state, const tg_gui_chat *row,
                 commune_line *out);
/* The line for a member of the group whose people are listed, who may be
   done `can` to (TG_GUI_MEMBER_...); 0 or 1. */
int commune_member(int can, commune_line *out);

/* Does COMMUNE_APART to COMMUNE_ASKING but COMMUNE_MAKE, and COMMUNE_RENAME
   to COMMUNE_ERASE; the first of these only notes what to rename. `said`
   tells how it went, "" = nothing to tell. */
void commune_do(tg_gui_state *state, const tg_gui_chat *row, int what,
                tg_gui_frontend_ui *ui, char *said, unsigned long size);
/* A chat of the community this account is not in: what = COMMUNE_JOIN,
   COMMUNE_READ or 0 to ask. 1 = it was opened. */
int commune_open(const tg_gui_chat *row, int what, tg_gui_frontend_ui *ui,
                 char *said, unsigned long size);
/* The name COMMUNE_RENAME was chosen for, 0 when it was COMMUNE_MAKE; then
   the new one: 1 = done. */
const char *commune_renaming(void);
int commune_rename(const char *name, char *said, unsigned long size);
/* A community with that name around the row's chat; 1 = made. */
int commune_make(const tg_gui_chat *row, const char *name, char *said,
                 unsigned long size);
/* Whether member `name` is to be kept out: 1 = go on. Then k, the member's
   place in the session's list; 1 = done. */
int commune_ban_ask(const char *name, tg_gui_frontend_ui *ui);
int commune_ban(int k, int unban, const char *name, char *said,
                unsigned long size);

#endif
