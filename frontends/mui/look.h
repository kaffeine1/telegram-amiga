/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What a group or a channel looks like, pages of those of manage.h: its
 * colours, emoji status, wallpaper and packs. No toolkit here.
 */
#ifndef LOOK_H
#define LOOK_H

#include "settings.h"

/* The pages, of the numbers manage.h leaves. */
#define LOOK_MAIN 4700
#define LOOK_NAME 4701    /* a channel's name's colour */
#define LOOK_PROFILE 4702 /* the profile's */
#define LOOK_PATTERN 4703 /* and what is drawn over it */
#define LOOK_STATUS 4704
#define LOOK_WALL 4705
#define LOOK_EMOJI 4706
#define LOOK_STICKERS 4707
#define LOOK_PAGES 4707

/* What a row does. */
#define LOOK_LINK 4710 /* a pack, by its name or link */
#define LOOK_FILE 4711 /* a picture as the wallpaper */
#define LOOK_PICK 4800 /* 0 = none, else + 1 + which of the page's */
#define LOOK_LAST 4999

int look_is_page(int page);
const char *look_title(int page);
int look_back(int page);
void look_begin(unsigned long peer);
/* As manage_read, manage_rows and manage_do; look_do's answers are the
   same MANAGE_* too. */
int look_read(tg_gui_state *state, int page, int step);
void look_rows(settings *set, int page);
int look_do(settings *set, tg_gui_state *state, int id);
/* The pack typed; a JPEG for the wallpaper. */
int look_typed(settings *set, tg_gui_state *state, const char *text);
const char *look_pack(void);
const char *look_hue(unsigned long rgb); /* what a colour is called */
/* The rgb of one of Telegram's (at most three), how many; what it is
   called. The k-th emoji of a TG_GUI_LOOK_LIST_*. */
struct tg_mtproto_look_color;
int look_rgb(const struct tg_mtproto_look_color *c, unsigned long *rgb);
void look_color_name(char *out, unsigned long size,
                     const struct tg_mtproto_look_color *c);
void look_emoji_name(char *out, unsigned long size, int list, int k);
int look_picture(settings *set, tg_gui_state *state, const char *path);

#endif
