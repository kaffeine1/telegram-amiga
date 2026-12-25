/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * An article read inside the program, as Telegram keeps it: Instant View.
 */

#ifndef ARTICLE_H
#define ARTICLE_H

#include "dv.h"
#include "tg_mtproto_login.h"

#include <stdio.h>

#define ARTICLE_WAITS 0
#define ARTICLE_HERE 1
#define ARTICLE_REFUSED 2

#define ARTICLE_PICTURE 20 /* beside the core's TG_MTPROTO_ARTICLE_* */

typedef struct article_piece {
    int kind;
    int film;                     /* a picture that is a video's */
    char *text;                   /* as the messages have it, 0 = none */
    unsigned long id_hi;          /* a picture's */
    unsigned long id_lo;
    tg_mtproto_photo_meta *photo; /* 0 = not told */
    int x;
    int y; /* on the page */
    int w;
    int h;
} article_piece;

typedef struct article_page {
    int on;
    int state;
    unsigned long peer; /* the chat it was opened from */
    char title[96];
    char url[DV_URL_MAX];
    article_piece *piece;
    int count;
    int room;
    int total; /* how high it is, 0 = to be measured */
    int wide;  /* at this width */
} article_page;

void article_open(article_page *p, unsigned long peer, const char *url,
                  const char *title);
void article_close(article_page *p);
/* Asks Telegram, once: 1 = something else shows now, -1 = there is no
   article, the page itself is the one to open. */
int article_step(article_page *p, FILE *stream);
/* What Telegram tells about it comes in here. */
void article_sink(article_page *p, tg_mtproto_article_sink *sink);
int article_layout(dv_canvas *c, article_page *p, int w);
void article_paint(dv_canvas *c, article_page *p, int x, int y, int w, int h,
                   int scroll);
/* The link at (x, y) of the page, or of a video there: 0 = none. */
int article_at(dv_canvas *c, article_page *p, int w, int x, int y,
               char url[DV_URL_MAX]);

#endif
