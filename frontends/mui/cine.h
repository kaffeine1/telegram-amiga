/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The one video that plays alone, with its sound: its pictures follow what
 * is heard, or the clock when it is silent. No toolkit here.
 */

#ifndef CINE_H
#define CINE_H

#include "film.h"

/* 1 = it begins; 0 = it is not one that is played here. */
int cine_open(const char *path, unsigned long message_id);
/* The same for one that is open, which is its own from here on, begun or
   not; its file may still arrive (film_open_early). */
int cine_take(film *f, unsigned long message_id);
/* There is enough of it to begin. */
int cine_enough(const film *f);
/* 1 = it stands where it is until more of its file is here. It goes on by
   itself, and is not `held`. */
int cine_waits(void);
void cine_close(void);
unsigned long cine_message(void); /* 0 = none */
film *cine_film(void);
void cine_hold(int on);
int cine_held(void);
/* Where it is and how long it is, in milliseconds. */
unsigned long cine_now(void);
unsigned long cine_length(void);
void cine_seek(unsigned long at);
/* Call it often. 1 = there is another picture to show. At its end it stands
   still, and goes on from the beginning. */
int cine_step(void);
/* How loud, of 100; -1 = it has no sound. The next one is as loud. */
int cine_volume(void);
void cine_volume_set(int percent);
/* A clock for the films, in milliseconds. */
unsigned long cine_clock(void);

#endif
