/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the pictures kept on the disk take, by what they are, and one kind
 * of them taken away: a page of the settings. No toolkit here.
 */

#ifndef ROOM_H
#define ROOM_H

#include "settings.h"

#define ROOM_PAGE 7960
#define ROOM_KIND 7961 /* + the kind */
#define ROOM_ALL 7965
#define ROOM_LAST 7965

#define ROOM_FACES 0  /* people and chats */
#define ROOM_PHOTOS 1 /* as the chat and the viewer show them */
#define ROOM_MOVES 2  /* stickers and emoji that move */
#define ROOM_FILMS 3  /* GIFs, and the songs of a profile */
#define ROOM_KINDS 4

/* Which a file of photos/ or avatars/ is, -1 = none. */
int room_kind(const char *name);
/* What each takes: `known` when they are all counted. 1 = the page says
   other than before. */
int room_told(const unsigned long *kb, int known);

const char *room_title(void);
int room_back(void); /* the page it was reached from */
void room_rows(settings *set);
/* settings_do's: SETTINGS_CLEAR is for room_which(), -1 = all of them. */
int room_do(settings *set, int id);
int room_which(void);
const char *room_name(int kind); /* -1 = all of them */

#endif
