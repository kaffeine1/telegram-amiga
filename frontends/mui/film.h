/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A GIF or a video (an MP4 file with H.264 pictures), decoded by libavcodec
 * a picture at a time. The caller keeps the clock, in milliseconds.
 */

#ifndef FILM_H
#define FILM_H

typedef struct film film;

/* libavcodec is told what the processor can do: before any decoder. */
void film_processor(void);

/* 0 = it is not one that is played here. */
film *film_open(const char *path);
void film_close(film *f);

/* A film whose file still arrives, `size` bytes of it in the end: `read`
   gives those that are here, 1 = all of them. */
typedef int (*film_reader)(void *from, unsigned long at, unsigned char *buf,
                         unsigned long len);
film *film_open_early(film_reader read, void *from, unsigned long size);
/* How long it is, in ms, by who sent it: one in fragments may not say. */
void film_said(film *f, unsigned long length);
/* So much of it is here now, from the beginning on. */
void film_here(film *f, unsigned long here);
/* All of it is, there. 0 = it cannot be read, and nothing more is. */
int film_whole(film *f, const char *path);
/* 1 = it still arrives. */
int film_early(const film *f);
/* What is due before this is here, its sound too. */
unsigned long film_until(const film *f);
/* 1 = its sound stopped for want of what is not here. */
int film_sound_dry(const film *f);
/* As it is shown, turned if it has to be. */
void film_size(const film *f, int *w, int *h);
unsigned long film_length(const film *f);
/* Decodes up to the picture due at `now`. 1 = there is another one to show,
   0 = the one there stays, for want of the next one too, -1 = it is past its
   last one. A film that is far behind leaves out the pictures that no other
   needs. */
int film_step(film *f, unsigned long now);
/* 1 = it has a picture to show. */
int film_shows(const film *f);
/* The place of the picture it shows, and when the next one is due. */
unsigned long film_at(const film *f);
unsigned long film_next(const film *f);
/* From the last picture before `at` that needs none before it, on to it. */
void film_seek(film *f, unsigned long at);
/* The sound that goes with it: 0 = it has none, or none that is decoded
   here. `channels` is 1 or 2. */
int film_sound(film *f, unsigned long *rate, int *channels);
/* The next samples, 16 bits, the channels side by side: how many of each, 0
   = the end. */
long film_sound_read(film *f, short *pcm, long most);
/* The next read begins about there; returns where. */
unsigned long film_sound_seek(film *f, unsigned long at);
/* The picture it shows, w x h, tight RGB; 0 = none yet. */
const unsigned char *film_picture(film *f, int w, int h);

/* The same as large as it is, four bytes a pixel with the first at 0, for a
   fast processor; 0 = film_picture() then. */
const unsigned char *film_pixels(film *f, long *stride);

/* The small picture a video is sent with, into `jpeg`, and how large the
   video is as it is shown. 0 = none. */
int film_thumb(const char *video, const char *jpeg, unsigned long *w,
               unsigned long *h);

#endif
