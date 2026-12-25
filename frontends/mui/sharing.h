/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A folder's links, and the folder someone else's link leads to: pages of
 * the settings' box. No toolkit here.
 */
#ifndef SHARING_H
#define SHARING_H

#include "settings.h"

/* The pages (settings.page). */
#define SHARING_LINKS 6600
#define SHARING_NEW 6601  /* the chats of a new link */
#define SHARING_QR 6602
#define SHARING_JOIN 6603 /* someone else's folder */

/* What a row does. */
#define SHARING_COPIED 6610 /* the link of SHARING_QR */
#define SHARING_LINK 6620   /* + which link */
#define SHARING_CHAT 6700   /* + which chat */
#define SHARING_LAST 7099

/* What is left to the window after one of the calls below. */
#define SHARING_DONE 0
#define SHARING_PAGE 1   /* another page: from its top */
#define SHARING_CHOOSE 2 /* one of choice[], then sharing_choose */
#define SHARING_ASK 3    /* ask[] and answers[], then sharing_yes */
#define SHARING_COPY 4   /* sharing_text() to the clipboard */
#define SHARING_OUT 5    /* the box closes: the folder is there */

int sharing_is_page(int page);
const char *sharing_title(int page);
/* The page behind this one, 0 = none: the box closes. */
int sharing_back(int page);
const char *sharing_go(int page);
const char *sharing_text(void);
/* The links of the k-th folder, or the folder of a link, are read: 1 = its
   page may open, 0 = state->status says why not. */
int sharing_begin(settings *set, tg_gui_state *state, int k);
int sharing_open(settings *set, tg_gui_state *state, const char *slug);
/* The end of a link to a folder; 0 = the link is to something else. */
/* The word of a t.me/giftcode link. 1 = it is one. */
int sharing_gift(const char *url, char *slug, unsigned long size);
int sharing_slug(const char *url, char *slug, unsigned long size);
void sharing_rows(settings *set, int page);
int sharing_do(settings *set, tg_gui_state *state, int id);
int sharing_choose(settings *set, tg_gui_state *state, int k);
int sharing_yes(settings *set, tg_gui_state *state);
/* The button under the page. */
int sharing_save(settings *set, tg_gui_state *state);

#endif
