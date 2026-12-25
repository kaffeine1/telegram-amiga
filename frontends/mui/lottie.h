/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The animated stickers: vector drawings that move, described in JSON (the
 * Lottie format). They are drawn here at the size they are shown at.
 */

#ifndef LOTTIE_H
#define LOTTIE_H

typedef struct lottie lottie;

/* The JSON of an animated sticker, already unpacked; the buffer may go away
   afterwards. 0 = cannot be read. */
lottie *lottie_open(const unsigned char *json, unsigned long length);
void lottie_close(lottie *l);
/* As it is meant to be shown, 512 x 512 as a rule. */
void lottie_size(const lottie *l, int *w, int *h);
unsigned long lottie_frames(const lottie *l); /* how many pictures it has */
unsigned long lottie_rate(const lottie *l); /* how many a second, 30 or 60 */
/* Picture `frame` as w x h pixels of four bytes: A, R, G, B in this order in
   memory, the colours NOT multiplied by alpha (0,0,0,0 where nothing is).
   0 = no memory, or a side that is not from 1 to 2048. */
int lottie_draw(lottie *l, unsigned long frame, int w, int h,
                unsigned char *argb);
/* The memory it holds, in bytes: more once it was drawn. */
unsigned long lottie_memory(const lottie *l);

#endif
