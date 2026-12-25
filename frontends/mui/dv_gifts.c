/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A gift in the third column: a card with its sticker and its price, or,
 * for a unique one, with its title and its number on its own colours.
 */

#include "dv.h"

#include <string.h>

#define DV_GIFT_R 10
#define DV_GIFT_STARS 0xffb727UL /* the ground of a price */
#define DV_GIFT_PRICE 0xd67e00UL /* and what is written on it */
#define DV_GIFT_FACE 20
#define DV_GIFT_STEPS 8

int dv_gift_h(int edge)
{
    return edge * 124 / 100;
}

static unsigned long dv_gift_mix(unsigned long a, unsigned long b, int part,
                                 int of)
{
    unsigned long out = 0UL;
    int shift;

    for (shift = 0; shift <= 16; shift += 8) {
        long from = (long)(a >> shift & 255UL);
        long to = (long)(b >> shift & 255UL);

        out |= (unsigned long)(from + (to - from) * part / of) << shift;
    }
    return out;
}

/* A line in the middle of the card. */
static void dv_gift_line(dv_canvas *c, int font, unsigned long rgb, int x,
                         int top, int w, const char *text)
{
    int tw = dv_text_width(c, font, text, (unsigned long)strlen(text));

    tw = tw > w - 8 ? w - 8 : tw;
    (void)dv_text_cut(c, font, rgb, x + (w - tw) / 2, top + c->ascent[font],
                      text, tw);
}

void dv_gift_paint(dv_canvas *c, const dv_gift *g, int x, int y, int w,
                   int over)
{
    int h = dv_gift_h(w);
    int size = w * 58 / 100;
    int line = c->height[DV_FONT_TEXT];
    dv_tray_cell still;
    int k;

    dv_round(c, x, y, w, h, DV_GIFT_R, DV_GIFT_R, DV_GIFT_R, DV_GIFT_R,
             g->unique ? g->edge : DV_C_OVER, 255);
    for (k = 0; g->unique && k < DV_GIFT_STEPS; ++k) {
        int r = (w / 2 - 2) * (DV_GIFT_STEPS - k) / DV_GIFT_STEPS;

        dv_round(c, x + w / 2 - r, y + 6 + size / 2 - r < y
                                       ? y
                                       : y + 6 + size / 2 - r,
                 2 * r, y + 6 + size / 2 - r < y ? r + 6 + size / 2 : 2 * r,
                 r, r, r, r,
                 dv_gift_mix(g->edge, g->center, k + 1, DV_GIFT_STEPS), 255);
    }
    memset(&still, 0, sizeof(still));
    still.id_hi = g->id_hi;
    still.id_lo = g->id_lo;
    still.w = g->w;
    still.h = g->h;
    dv_tray_still(c, &still, x + (w - size) / 2,
                  y + (g->unique ? 8 : 14), size);
    if (g->unique) {
        dv_gift_line(c, DV_FONT_BOLD, 0xffffffUL, x,
                     y + h - 2 * line - 7, w, g->title);
        dv_gift_line(c, DV_FONT_TEXT, 0xffffffUL, x, y + h - line - 5, w,
                     g->line);
    } else {
        int star = dv_icon_size(DV_ICON_STAR);
        int tw = dv_text_width(c, DV_FONT_BOLD, g->line,
                               (unsigned long)strlen(g->line));
        int pw = star + 3 + tw + 16;
        int ph = c->height[DV_FONT_BOLD] + 8;
        int px = x + (w - pw) / 2;
        int py = y + h - ph - 7;

        dv_round(c, px, py, pw, ph, ph / 2, ph / 2, ph / 2, ph / 2,
                 DV_GIFT_STARS, 56);
        dv_icon(c, DV_ICON_STAR, px + 8, py + (ph - star) / 2,
                DV_GIFT_PRICE);
        (void)dv_text(c, DV_FONT_BOLD, DV_GIFT_PRICE, px + 11 + star,
                      py + 4 + c->ascent[DV_FONT_BOLD], g->line,
                      (unsigned long)strlen(g->line));
    }
    if (g->from) {
        dv_userpic(c, x + 5, y + 5, DV_GIFT_FACE, g->color, g->initials,
                   g->from_hi, g->from_lo);
    }
    if (g->badge[0] != '\0') {
        unsigned long n = (unsigned long)strlen(g->badge);
        int tw = dv_text_width(c, DV_FONT_SMALL, g->badge, n);
        int bh = c->height[DV_FONT_SMALL] + 4;

        dv_round(c, x + w - tw - 12, y, tw + 12, bh, 0, DV_GIFT_R, 0, 6,
                 DV_C_ACTIVE, 255);
        (void)dv_text(c, DV_FONT_SMALL, DV_C_ON, x + w - tw - 6,
                      y + 2 + c->ascent[DV_FONT_SMALL], g->badge, n);
    }
    if (over) {
        dv_round(c, x, y, w, h, DV_GIFT_R, DV_GIFT_R, DV_GIFT_R, DV_GIFT_R,
                 0x000000UL, 20);
    }
}
