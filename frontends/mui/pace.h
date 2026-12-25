/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Samples heard faster or slower and as high as they were: pieces of the
 * sound laid one over the end of the other, each where it goes on best. No
 * toolkit here.
 */

#ifndef PACE_H
#define PACE_H

#include "sound.h"

#define PACE_LEAST 50 /* of 100 */
#define PACE_MOST 200

typedef struct pace pace;

/* 0 = no memory. */
pace *pace_new(unsigned long rate, int channels, int percent);
void pace_free(pace *p);
/* What comes next is from another place. */
void pace_again(pace *p);
/* Up to n samples of each channel, made of what `pull` gives; how many, 0 =
   there are no more. */
long pace_pull(pace *p, sound_pull pull, void *from, short *pcm, long n);

#endif
