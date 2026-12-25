/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Avatars and photos decoded to the size they show at, the last used ones
 * kept in memory: the canvas's two picture calls.
 */

#ifndef DV_PICTURES_H
#define DV_PICTURES_H

#include "dv.h"

const unsigned char *dv_pictures_avatar(dv_canvas *c, unsigned long id_hi,
                                        unsigned long id_lo, int size);
/* Asks the session for a photo that is not there yet. */
const unsigned char *dv_pictures_photo(dv_canvas *c, const tg_gui_message *m,
                                       int w, int h);
/* On a slow line: the chats without their pictures, the photos (and what a
   link leads to) only when they are asked for; both 1 at first. A photo of
   dv_pictures_want comes all the same. */
void dv_pictures_rules(int avatars, int photos);
int dv_pictures_loads(void);
void dv_pictures_want(unsigned long id_hi, unsigned long id_lo);
/* 1 = this photo is not here and comes only if it is wanted. */
int dv_pictures_waits(const tg_gui_message *m);
/* Another number after each change of the above. */
unsigned long dv_pictures_ruled(void);
/* A sticker's still, w x h, four bytes a pixel with the alpha first. */
const unsigned char *dv_pictures_sticker(dv_canvas *c,
                                         const tg_gui_message *m, int w,
                                         int h);
/* A custom emoji's still, once it is known and here. */
const unsigned char *dv_pictures_own(dv_canvas *c, int slot, int size,
                                     int *inked);
/* A picture file fitted into w x h, tight RGB for the caller to free; its
   size in *got_w, *got_h. 0 = it cannot be read. */
unsigned char *dv_picture_file(const char *path, int w, int h, int *got_w,
                               int *got_h);
/* What the album of these pictures will look like, `w` wide: more than ten
   make several, one under the other. For the caller to free; 0 = no memory,
   or it takes too long. */
#define DV_ALBUM_SECONDS 8
unsigned char *dv_picture_album(const char *const *path, int count, int w,
                                int *got_h);
/* A photo's file at the size it has. 0 = it cannot be read. */
unsigned char *dv_picture_whole(const char *path, int *w, int *h);
/* Turned by a quarter, to the left: another one, h x w, for the caller to
   free. 0 = no memory. */
unsigned char *dv_picture_quarter(const unsigned char *rgb, int w, int h);
/* All of a picture made smaller, each pixel the mean of those it stands
   for. 0 = done. */
int dv_picture_shrink(unsigned char *out, const unsigned char *rgb, int w,
                      int h, int to_w, int to_h);
/* The part of a picture shown at to_w x to_h that begins at (x, y), w x h:
   smooth, or quick. */
void dv_picture_part(unsigned char *out, int w, int h,
                     const unsigned char *rgb, int rgb_w, int rgb_h, int to_w,
                     int to_h, int x, int y, int smooth);
/* A picture of a film: three planes, brightness first, the two of colour
   half as wide and half as high. */
#define DV_YUV_709 1  /* else BT.601 */
#define DV_YUV_FULL 2 /* from 0 to 255, not from 16 to 235 */
typedef struct dv_yuv {
    const unsigned char *plane[3];
    long stride[3];
    int w;
    int h;
    int turn; /* clockwise, to show it: 0, 90, 180 or 270 */
    int kind;
} dv_yuv;
/* All of it as large as it is, four bytes a pixel with the first at 0, by an
   AltiVec processor: ask first whether there is one. 0 = not this one: it
   is turned, or its rows do not begin at 16 bytes. */
int dv_film_vec(unsigned char *out, long out_stride, const dv_yuv *f);
/* All of it, to_w x to_h, tight RGB. 0 = no memory. */
int dv_film(unsigned char *out, int to_w, int to_h, const dv_yuv *f);
/* The same with what shows through of it, a plane as large as the brightness
   (0 = nothing does), as argb takes it: each pixel the mean of those it
   stands for. */
void dv_film_through(unsigned char *argb, int to_w, int to_h,
                     const dv_yuv *f, const unsigned char *alpha,
                     long alpha_stride);
/* Something new on disk: look again for what was missing. */
void dv_pictures_arrived(void);
/* This one's avatar changed on disk: read it again. */
void dv_pictures_avatar_arrived(unsigned long id_hi, unsigned long id_lo);
void dv_pictures_free(void);
/* Whose picture is kept in memory, and was painted since then: `since` is 0
   for all of them, or what dv_pictures_now said. */
unsigned long dv_pictures_now(void);
int dv_pictures_held(int avatar, unsigned long id_hi, unsigned long id_lo,
                     unsigned long since);

#endif
