/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A picture as other Amiga programs take it from the clipboard: a FORM ILBM
 * of 24 planes. No toolkit here.
 */

#ifndef ILBM_H
#define ILBM_H

/* Tight RGB, w x h: the whole FORM, *size bytes, for the caller to free.
   0 = no memory, or no such size. */
unsigned char *ilbm_make(const unsigned char *rgb, int w, int h,
                         unsigned long *size);

#endif
