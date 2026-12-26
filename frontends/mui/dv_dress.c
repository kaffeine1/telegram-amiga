/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The colours one chat alone has. There is one table of colours for the
 * whole window: those of the messages are changed while a message is drawn,
 * and put back before anything else is.
 */

#include "dv.h"

#include <string.h>

static dv_dress dv_worn;
static unsigned long dv_kept[DV_COLORS];
static int dv_dressed;

/* How bright one is, 0 to 255. */
static int dv_bright(unsigned long rgb)
{
    return (int)((299UL * ((rgb >> 16) & 255UL) +
                  587UL * ((rgb >> 8) & 255UL) + 114UL * (rgb & 255UL)) /
                 1000UL);
}

/* `part` of 256 of a, the rest of b. */
static unsigned long dv_mixed(unsigned long a, unsigned long b, long part)
{
    unsigned long out = 0UL;
    int k;

    for (k = 16; k >= 0; k -= 8) {
        long v = (long)((a >> k) & 255UL) * part +
                 (long)((b >> k) & 255UL) * (256L - part);

        out |= (unsigned long)(v >> 8) << k;
    }
    return out;
}

/* A colour that can be told from the ground it is written on, or `else_`. */
static unsigned long dv_told_from(unsigned long rgb, unsigned long ground,
                                  unsigned long else_)
{
    int far = dv_bright(rgb) - dv_bright(ground);

    return far > 55 || far < -55 ? rgb : else_;
}

int dv_dark_is(unsigned long rgb)
{
    return dv_bright(rgb) < 128;
}

int dv_dark(void)
{
    return dv_dark_is(DV_C_BG);
}

void dv_dress_wear(const dv_dress *d)
{
    if (d != 0) {
        dv_worn = *d;
    } else {
        memset(&dv_worn, 0, sizeof(dv_worn));
    }
}

const dv_dress *dv_dress_worn(void)
{
    return &dv_worn;
}

/* Colour at `at` of `of` of those that melt from the top down. */
static unsigned long dv_dress_at(const dv_dress *d, int at, int of)
{
    long where;
    int k;

    at = at < 0 ? 0 : at > of ? of : at;
    if (d->colors < 2 || of < 1) {
        return d->color[0];
    }
    where = (long)at * 256L / of * (d->colors - 1);
    k = (int)(where >> 8);
    return k + 1 >= d->colors
               ? d->color[d->colors - 1]
               : dv_mixed(d->color[k + 1], d->color[k], where & 255L);
}

void dv_dress_begin(const dv_dress *d, int own, int at, int of)
{
    unsigned long accent;

    if (!d->is || dv_dressed) {
        return;
    }
    memcpy(dv_kept, dv_color, sizeof(dv_kept));
    dv_dressed = 1;
    accent = dv_told_from(d->accent, DV_C_IN,
                          dv_mixed(d->accent, DV_C_FG, 128L));
    DV_C_ACTIVE = DV_C_ACTIVE_TEXT = DV_C_IN_REPLY = DV_C_IN_MONO = accent;
    DV_C_ON = dv_bright(accent) > 190 ? 0x000000UL : 0xffffffUL;
    if (own) {
        unsigned long under = d->colors > 0 ? dv_dress_at(d, at, of)
                                            : DV_C_OUT;
        unsigned long text = dv_bright(under) < 150 ? 0xffffffUL
                                                    : 0x000000UL;

        accent = dv_told_from(d->own, under, text);
        DV_C_FG = text;
        DV_C_OUT = under;
        DV_C_OUT_SHADOW = dv_mixed(0x000000UL, under, 40L);
        DV_C_OUT_DATE = dv_mixed(text, under, 150L);
        DV_C_OUT_SERVICE = DV_C_OUT_LINK = DV_C_OUT_REPLY = accent;
        DV_C_OUT_MONO = DV_C_OUT_FILE = DV_C_SENT = accent;
        DV_C_OUT_WAVE = dv_mixed(accent, under, 110L);
        DV_C_ON = dv_bright(accent) > 190 ? under : 0xffffffUL;
        if (dv_told_from(DV_C_ON, accent, accent) == accent) {
            DV_C_ON = dv_bright(accent) > 128 ? 0x000000UL : 0xffffffUL;
        }
    }
}

void dv_dress_end(void)
{
    if (dv_dressed) {
        memcpy(dv_color, dv_kept, sizeof(dv_kept));
        dv_dressed = 0;
    }
}
