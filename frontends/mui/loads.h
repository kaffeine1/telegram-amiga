/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What comes down by itself, in private chats, in groups and in channels:
 * the photos, and the files up to a size. A page of the settings' box. No
 * toolkit here.
 */

#ifndef LOADS_H
#define LOADS_H

#include "settings.h"

/* The page (settings.page) and its rows. Some of the exceptions of notices.h
   have the same numbers: they are on pages of their own. */
#define LOADS_PAGE 7320
#define LOADS_PHOTOS 7321 /* + the kind of chat */
#define LOADS_FILES 7324  /* the same */
#define LOADS_LAST 7326

#define LOADS_PEOPLE 0
#define LOADS_GROUPS 1
#define LOADS_CHANNELS 2
#define LOADS_KINDS 3

/* What the open chat is. */
int loads_kind(const tg_gui_state *state);
/* 1 = the photos of such a chat come by themselves. */
int loads_photos(int kind);
/* The files below so many megabytes do, 0 = none. */
int loads_files(int kind);
/* Message m's file is to come down by itself. The GIFs go with the
   photos. */
int loads_wants(const tg_gui_state *state, const tg_gui_message *m);

/* A line of the look file, "loads=" or "files=" and what follows; 0 = it is
   another one. "loads=off" is all there was once. */
int loads_read(const char *line);
/* Both lines, for that file. */
#define LOADS_LINES 64
void loads_write(char *out);
void loads_begin(void); /* as it is before anything was chosen */

const char *loads_title(void);
/* The page it was reached from. */
int loads_back(void);
/* The row that leads to it. */
void loads_door(settings *set);
void loads_rows(settings *set);
/* 1 = that row is one of these, on the page that is open. */
int loads_is(const settings *set, int id);
int loads_do(settings *set, int id);
void loads_choose(settings *set, int k);

#endif
