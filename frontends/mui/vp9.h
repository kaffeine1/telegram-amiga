/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The pictures of a video sticker (webm.h), decoded by libavcodec.
 */

#ifndef VP9_H
#define VP9_H

#include "webm.h"

typedef struct vp9 vp9;

/* Both the file and what webm_open says of it stay until vp9_close. 0 =
   there is no decoder, or no memory. */
vp9 *vp9_open(const unsigned char *file, const webm *film);
void vp9_close(vp9 *v);
/* Picture `frame` as lottie_draw gives one. Those before it are needed to
   make it: asked for in order they cost one each, and one that is behind
   the last costs all from the first. 0 = there is none to show. */
int vp9_draw(vp9 *v, unsigned long frame, int w, int h, unsigned char *argb);

#endif
