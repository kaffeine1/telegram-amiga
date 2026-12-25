/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What people show on their page: the gifts they got, and their music.
 * No toolkit here.
 */

#ifndef GIFTS_H
#define GIFTS_H

#include "dv.h"
#include "tg_gui_session.h"
#include "tg_mtproto_login.h"

#define GIFTS_MAX 240 /* no more are read, */
#define GIFTS_PAGE 24 /* so many at a time */

typedef struct gifts {
    tg_mtproto_gift *of;
    dv_gift *cell; /* the same, as they are drawn */
    int count;
    unsigned long total;
    char next[512]; /* where Telegram goes on from, "" = that is all */
    tg_mtproto_song *song;
    int songs;
    unsigned long song_total;
    unsigned long moving[2]; /* the song that is on its way, by its id, */
    int percent;             /* and how much of it is here */
} gifts;

void gifts_forget(gifts *g);
/* The first of them, or the next ones: 0 = read, else no answer. */
int gifts_read(gifts *g, unsigned long peer, FILE *stream);
int gifts_read_songs(gifts *g, unsigned long peer, FILE *stream);
/* 1 = there are more to be read. */
int gifts_more(const gifts *g);
int gifts_more_songs(const gifts *g);
/* Some that came, put after those there are; 0 = no memory. */
int gifts_put(gifts *g, const tg_mtproto_gift *of, int n);
int gifts_put_songs(gifts *g, const tg_mtproto_song *of, int n);
/* Gift k in words: what it is called, and a line for each thing known. */
void gifts_tell(const gifts *g, int k, char *title, unsigned long title_size,
                char *text, unsigned long size);
/* A song's title and who plays it ("" = not said). */
void gifts_song_name(const tg_mtproto_song *song, char *title, char *who,
                     unsigned long size);
/* The number of the song with that id, -1 = it is none of these. */
int gifts_song_find(const gifts *g, unsigned long id_hi,
                    unsigned long id_lo);
/* Where its file is kept: 1 = all of it is there. */
int gifts_song_path(const tg_mtproto_song *song, char out[64]);

#endif
