/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Ogg Vorbis and FLAC files looked at while they arrive: which bytes make
 * one packet for the decoder, and which sample of the song it begins with.
 */

#ifndef SONG_H
#define SONG_H

#define SONG_NONE 0
#define SONG_OGG 1
#define SONG_FLAC 2

#define SONG_NOT_SAID (~0UL)

typedef struct song_point {
    unsigned long place; /* an Ogg page, or a FLAC frame */
    unsigned long begin; /* the samples before it */
} song_point;

typedef struct song {
    int kind;
    int bad;             /* not to be played here, or there is no memory */
    unsigned long at;    /* where the next one is looked for */
    unsigned long scan;  /* FLAC: and its end */
    song_point *point;
    unsigned long count;
    unsigned long room;
    unsigned long have;  /* samples that are here */
    unsigned long told;  /* all there will be, 0 = it does not say */
    unsigned long rate;  /* 0 = not known yet */
    int channels;
    unsigned char *head; /* what the decoder wants to know first */
    unsigned long head_len;
    unsigned long serial; /* of the Ogg stream */
    unsigned long block;  /* FLAC: samples of a frame, */
    unsigned long least;  /* and its bytes at the least */
    unsigned long lost;
} song;

/* Where it is read. */
typedef struct song_read {
    unsigned long k; /* the point */
    int seg;         /* Ogg: the piece of the page */
    int fresh;       /* the end of a packet that began before is no use */
} song_read;

/* What a file is that begins so; four bytes are enough. */
int song_kind(const unsigned char *data, unsigned long len);
/* What is whole within the first `len` bytes; `all`: nothing more comes. */
void song_more(song *s, const unsigned char *data, unsigned long len,
               int all);
void song_free(song *s);
/* To be read from where sample `at` is decoded right, or a little before.
   1 = from the very beginning. */
int song_from(const song *s, const unsigned char *data, unsigned long at,
              song_read *r);
/* The next packet, into *buf that grows (free it at the end) with `spare`
   zeros behind; its length, 0 = it is not here. *end = the samples up to its
   end, when the file says so. */
unsigned long song_next(const song *s, const unsigned char *data,
                        song_read *r, unsigned char **buf,
                        unsigned long *room, unsigned long spare,
                        unsigned long *end);

#endif
