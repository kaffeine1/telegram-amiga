/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A sticker that stands still, a WebP picture, decoded by libavcodec.
 */

#ifndef WEBP_H
#define WEBP_H

int webp_is(const unsigned char *file, unsigned long len);
/* The picture as lottie_draw gives one. 0 = it cannot be read. */
int webp_draw(const unsigned char *file, unsigned long len, int w, int h,
              unsigned char *argb);

#endif
