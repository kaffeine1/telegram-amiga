/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Where the frames of an MP3 are, while the file is still arriving: what is
 * whole can be decoded, and a place in the song is a frame.
 */

#ifndef MP3_H
#define MP3_H

#define MP3_FRAME_MAX 1730UL /* bytes, of the longest one */

typedef struct mp3_index {
    unsigned long at;     /* where the next frame is looked for */
    unsigned long *place; /* where each one begins */
    unsigned long count;
    unsigned long room;
    unsigned long told;   /* how many the file says it has, 0 = it does not */
    unsigned long rate;   /* of the first; 0 = none is known yet */
    int samples;          /* of each channel, in one frame */
    int channels;
    unsigned long kind;   /* what every header of the file says alike */
    int tag_done;         /* the words before the music are behind */
    unsigned long lost;   /* bytes passed over before the first frame */
    int bad;              /* this is no MP3, or there is no memory */
} mp3_index;

/* How long the frame is that begins with these four bytes, 0 = none does. */
unsigned long mp3_frame_len(const unsigned char *p);
/* The frames that are whole within the first `len` bytes; `all`: nothing
   more comes. */
void mp3_more(mp3_index *x, const unsigned char *data, unsigned long len,
              int all);
void mp3_free(mp3_index *x);

#endif
