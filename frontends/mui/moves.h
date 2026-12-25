/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Animated stickers, custom emoji and small GIFs that move where they are:
 * which picture
 * each has now, kept packed for its next round, and what is under and over
 * it, so that a new one costs no more than laying it between the two. The
 * window gives the clock, what a part of itself looks like, and puts what
 * comes out on the screen.
 */

#ifndef MOVES_H
#define MOVES_H

#include "dv.h"

/* Whose turn comes first when there is no time for all. */
#define MOVES_PANEL 0   /* the one under the mouse, in the panel */
#define MOVES_STICKER 1
#define MOVES_FACE 2    /* an emoji alone in a message: it moves once, each
                           time it comes in sight */
#define MOVES_EMOJI 3

/* What the stickers of a painting are to be, to find out what is under them
   and what over. */
#define MOVES_AS_NONE 0
#define MOVES_AS_BLACK 1
#define MOVES_AS_WHITE 2

typedef struct moves_way {
    /* milliseconds; it may wrap */
    unsigned long (*clock)(void);
    /* The file of a document that moves: 2 = `path` has it, 1 = it is on its
       way, 0 = it stands still, or that is not known yet. */
    int (*file)(unsigned long id_hi, unsigned long id_lo, char *path,
                unsigned long size);
    /* Its file cannot be played. */
    void (*bad)(unsigned long id_hi, unsigned long id_lo);
    /* The part `at` of the view as it is, with the stickers as said: tight
       RGB. 0 = not possible now. */
    int (*look)(const dv_cell *at, int panel, int as, unsigned char *rgb);
    /* On the screen with it: four bytes a pixel, nothing shows through. */
    void (*show)(const dv_cell *at, int panel, const unsigned char *argb,
                 int stride);
} moves_way;

/* What a gzip file has inside, up to 2 MB, to be freed. 0 = it is not
   one. */
unsigned char *moves_gunzip(const unsigned char *p, unsigned long len,
                            unsigned long *got);

/* `room` bytes for the pictures kept. */
void moves_begin(const moves_way *way, unsigned long room);
void moves_end(void);

/* The view is painted anew: whatever moved is out of sight until the canvas
   says where it is (dv_canvas's `spot`). */
void moves_paint(void);
void moves_spot(const dv_canvas *c, int what, unsigned long id_hi,
                unsigned long id_lo, int x, int y, int w, int h, long ink);
/* The picture that one has now, four bytes a pixel, 0 = none yet: its still
   is shown. */
const unsigned char *moves_picture(unsigned long id_hi, unsigned long id_lo,
                                   int w, int h);
/* 1 = it moved once and is done, or cannot be played; and from its start
   again the next time. */
int moves_ended(unsigned long id_hi, unsigned long id_lo);
/* 0 = a sticker, too, moves once each time it comes in sight. */
void moves_loop(int on);
void moves_again(unsigned long id_hi, unsigned long id_lo);
/* 1 = it has a place in the view as it was painted last. */
int moves_seen(unsigned long id_hi, unsigned long id_lo);
/* The same size in one colour, or with nothing: MOVES_AS_... */
const unsigned char *moves_plain(int as, int w, int h);

/* A few times a second: files are asked for, those out of sight end. */
void moves_beat(void);
/* 1 = something in sight moves. */
int moves_any(void);
/* The pictures that are due, as many as there is time for. Returns the
   milliseconds until it wants to be called again. */
unsigned long moves_turn(void);

/* How fast they are allowed to be now, for the log: pictures a second. */
int moves_pace(void);
/* What the pictures kept take. */
unsigned long moves_kept(void);

/* The part of `r` outside of `hole`: up to four, how many. */
int moves_outside(const dv_cell *r, const dv_cell *hole, dv_cell *out);

/* A picture packed, for whoever frees it, 0 = no memory; and laid out
   again. */
unsigned char *moves_pack(const unsigned char *argb, unsigned long pixels,
                          unsigned long *len);
void moves_unpack(const unsigned char *packed, unsigned long len,
                  unsigned char *argb, unsigned long pixels);

#endif
