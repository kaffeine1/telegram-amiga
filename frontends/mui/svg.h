/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The patterns of Telegram's wallpapers: still vector drawings in SVG, of
 * which only the shapes count, not their colours. No toolkit here.
 */

#ifndef SVG_H
#define SVG_H

/* The drawing `h` pixels high, a byte for each: 0 where there is nothing,
   255 where it covers all. For the caller to free, its width in *w; 0 = it
   cannot be read, or there is no memory. */
unsigned char *svg_mask(const char *text, unsigned long len, int h, int *w);

#endif
