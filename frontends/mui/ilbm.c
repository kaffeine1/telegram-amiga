/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A picture for the clipboard: see ilbm.h.
 */

#include "ilbm.h"

#include <stdlib.h>
#include <string.h>

#define ILBM_HEAD 48UL /* FORM, size, ILBM, BMHD and its 20 bytes, BODY */
#define ILBM_MOST 8192

static void ilbm_word(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}

static void ilbm_long(unsigned char *p, unsigned long v)
{
    ilbm_word(p, v >> 16);
    ilbm_word(p + 2, v);
}

unsigned char *ilbm_make(const unsigned char *rgb, int w, int h,
                         unsigned long *size)
{
    unsigned long row = (unsigned long)(w + 15) / 16UL * 2UL;
    unsigned long body;
    unsigned char *out;
    unsigned char *p;
    int plane;
    int x;
    int y;

    if (rgb == 0 || w < 1 || h < 1 || w > ILBM_MOST || h > ILBM_MOST) {
        return 0;
    }
    body = row * 24UL * (unsigned long)h;
    out = (unsigned char *)calloc((size_t)(ILBM_HEAD + body), 1U);
    if (out == 0) {
        return 0;
    }
    *size = ILBM_HEAD + body;
    memcpy(out, "FORM", 4U);
    ilbm_long(out + 4, *size - 8UL);
    memcpy(out + 8, "ILBMBMHD", 8U);
    ilbm_long(out + 16, 20UL);
    ilbm_word(out + 20, (unsigned long)w);
    ilbm_word(out + 22, (unsigned long)h);
    out[28] = 24U; /* planes; no mask, not packed */
    out[34] = 1U;  /* square pixels */
    out[35] = 1U;
    ilbm_word(out + 36, (unsigned long)w);
    ilbm_word(out + 38, (unsigned long)h);
    memcpy(out + 40, "BODY", 4U);
    ilbm_long(out + 44, body);
    /* each row: the eight planes of red, the lowest first, then green's and
       blue's */
    p = out + ILBM_HEAD;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x, rgb += 3) {
            unsigned long at = (unsigned long)(x >> 3);
            unsigned char bit = (unsigned char)(0x80U >> (x & 7));

            for (plane = 0; plane < 24; ++plane) {
                if ((rgb[plane >> 3] >> (plane & 7)) & 1) {
                    p[(unsigned long)plane * row + at] |= bit;
                }
            }
        }
        p += row * 24UL;
    }
    return out;
}
