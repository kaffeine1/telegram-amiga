/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The parts of an MP4 file: which pieces of picture and of sound are where,
 * and when each is due. Nothing is decoded here. Times are milliseconds.
 */

#ifndef TG_MP4_H
#define TG_MP4_H

#define TG_MP4_VIDEO 0
#define TG_MP4_AUDIO 1
#define TG_MP4_TRACKS 2

#define TG_MP4_SETUP_MAX 4096UL

typedef struct tg_mp4_sample {
    unsigned long at; /* in the file */
    unsigned long len;
    unsigned long due; /* when it is shown or heard */
    int key;           /* it needs none before it */
} tg_mp4_sample;

typedef struct tg_mp4_track {
    unsigned long count; /* samples, 0 = there is no such track */
    char codec[5];       /* "avc1", "mp4a" and so on */
    unsigned char setup[TG_MP4_SETUP_MAX]; /* what its decoder begins with */
    unsigned long setup_len;
    int w; /* of a picture as it is coded */
    int h;
    int turn; /* degrees clockwise to show it: 0, 90, 180, 270 */
    unsigned long rate; /* of a sound */
    int channels;
    unsigned long length; /* how long it is */
    unsigned long max_len; /* the biggest sample */
    tg_mp4_sample *sample; /* in the order they are decoded */
    /* of a film in fragments, for tg_mp4_more alone */
    unsigned long id;
    unsigned long scale;  /* its own time, of a second */
    unsigned long begins; /* in that, where the film begins */
    unsigned long clock;  /* and where the next sample does */
    unsigned long usual[3]; /* a sample's time, length and flags, unsaid */
    unsigned long room;
} tg_mp4_track;

typedef struct tg_mp4 {
    tg_mp4_track track[TG_MP4_TRACKS];
    int more; /* a film in fragments: more samples may come */
    unsigned long next; /* where the box is that was not read yet */
    unsigned long size;
    unsigned long said; /* how long it says it is, 0 = it does not */
} tg_mp4;

/* `read` fills buf with len bytes from `at` on: 1 = all of them came. */
typedef int (*tg_mp4_read)(void *from, unsigned long at, unsigned char *buf,
                           unsigned long len);

/* 0 when there is no picture track to play, or the file is broken. */
tg_mp4 *tg_mp4_open(tg_mp4_read read, void *from, unsigned long size);
/* A film in fragments tells of its samples as it goes: those are added that
   can be read by now, `sample` may be another place then. f->more = 0 after
   the last of them. */
void tg_mp4_more(tg_mp4 *f, tg_mp4_read read, void *from);
/* The samples due before this are known. */
unsigned long tg_mp4_known(const tg_mp4 *f, int which);
void tg_mp4_close(tg_mp4 *f);

int tg_mp4_self_test(void); /* 0 = fine */

#endif
