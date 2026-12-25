/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The tags of Saved Messages (tags.h).
 */

#include "tags.h"

#include "tg_gui.h"
#include "tg_gui_driver.h"

#include <stdio.h>
#include <string.h>

#define TAGS_POINT 9 /* how far the end goes out */
#define TAGS_HOLE 5
#define TAGS_PAD 10
#define TAGS_GAP 6

static tg_mtproto_saved_tag tags_list[TG_MTPROTO_SAVED_TAGS_MAX];
static char tags_names[TG_MTPROTO_SAVED_TAGS_MAX][64];
static int tags_n;
static tg_reaction tags_one;
static int tags_on;

int tags_take(const tg_mtproto_saved_tag *list, int n)
{
    int k;

    n = n < 0 ? 0 : n > TG_MTPROTO_SAVED_TAGS_MAX ? TG_MTPROTO_SAVED_TAGS_MAX
                                                  : n;
    if (n == tags_n &&
        memcmp(tags_list, list, (size_t)n * sizeof(*list)) == 0) {
        return 0;
    }
    memcpy(tags_list, list, (size_t)n * sizeof(*list));
    tags_n = n;
    for (k = 0; k < n; ++k) {
        tg_gui_driver_text_from_utf8(tags_names[k], sizeof(tags_names[k]),
                                     list[k].title);
    }
    return 1;
}

int tags_count(void)
{
    return tags_n;
}

const tg_reaction *tags_at(int k)
{
    return k >= 0 && k < tags_n ? &tags_list[k].what : 0;
}

const char *tags_name(const tg_reaction *what)
{
    int k;

    for (k = 0; k < tags_n; ++k) {
        if (tg_reaction_same(&tags_list[k].what, what)) {
            return tags_names[k];
        }
    }
    return "";
}

void tags_choose(const tg_reaction *what)
{
    tags_on = what != 0;
    if (what != 0) {
        tags_one = *what;
    }
}

const tg_reaction *tags_chosen(void)
{
    return tags_on ? &tags_one : 0;
}

/* The end of a tag, line by line: the last dot of each is as faint as the
   slope leaves it. */
static void tags_point(dv_canvas *c, int x, int y, unsigned long tint,
                       int alpha)
{
    int k;

    for (k = 0; k < TAGS_CHIP_H; ++k) {
        int from = 2 * k < TAGS_CHIP_H ? k : TAGS_CHIP_H - 1 - k;
        int out = (2 * from + 1) * 16 * TAGS_POINT / TAGS_CHIP_H;

        if (out >= 16) {
            dv_round(c, x, y + k, out >> 4, 1, 0, 0, 0, 0, tint, alpha);
        }
        if ((out & 15) != 0) {
            dv_round(c, x + (out >> 4), y + k, 1, 1, 0, 0, 0, 0, tint,
                     alpha * (out & 15) / 16);
        }
    }
}

int tags_chip(dv_canvas *c, const tg_reaction *what, unsigned long times,
              int x, int y, unsigned long tint, int alpha, unsigned long ink,
              int draw)
{
    char text[96];
    const char *name = tags_name(what);
    int n = dv_reaction_pair(what, text);
    int w;

    text[n] = '\0';
    if (name[0] != '\0') {
        text[n++] = ' ';
        strcpy(text + n, name); /* 63 at the most */
        n += (int)strlen(name);
    }
    if (times != 0UL) {
        sprintf(text + n, " %lu", times);
        n = (int)strlen(text);
    }
    w = 8 + dv_text_width(c, DV_FONT_BOLD, text, (unsigned long)n) + 9;
    if (draw) {
        dv_round(c, x, y, w, TAGS_CHIP_H, 6, 0, 0, 6, tint, alpha);
        tags_point(c, x + w, y, tint, alpha);
        dv_round(c, x + w - 1, y + (TAGS_CHIP_H - TAGS_HOLE) / 2, TAGS_HOLE,
                 TAGS_HOLE, 2, 2, 2, 2, alpha == 255 ? DV_C_ON : ink,
                 alpha == 255 ? 200 : 110);
        (void)dv_text(c, DV_FONT_BOLD, ink, x + 8,
                      y + (TAGS_CHIP_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      text, (unsigned long)n);
    }
    return w + TAGS_POINT;
}

/* Every tag in its place: drawn, or the one at (px, py) looked for. */
static int tags_lay(dv_canvas *c, int x, int y, int w, int over, int draw,
                    int px, int py, int *hit)
{
    int cx = TAGS_PAD;
    int at = 8;
    int k;

    for (k = 0; k < tags_n; ++k) {
        const tg_reaction *what = &tags_list[k].what;
        int on = tags_on && tg_reaction_same(what, &tags_one);
        int chip = tags_chip(c, what, tg_reaction_count(what), 0, 0, 0UL, 0,
                             0UL, 0);

        if (cx > TAGS_PAD && cx + chip > w - TAGS_PAD) {
            cx = TAGS_PAD;
            at += TAGS_CHIP_H + TAGS_GAP;
        }
        if (draw) {
            (void)tags_chip(c, what, tg_reaction_count(what), x + cx, y + at,
                            on          ? DV_C_ACTIVE
                            : k == over ? DV_C_ACTIVE
                                        : DV_C_ICON,
                            on ? 255 : k == over ? 60 : 40,
                            on ? DV_C_ON : DV_C_ACTIVE_TEXT, 1);
        }
        if (hit != 0 && px >= cx && px < cx + chip && py >= at &&
            py < at + TAGS_CHIP_H) {
            *hit = k;
        }
        cx += chip + TAGS_GAP;
    }
    return at + TAGS_CHIP_H + 9;
}

int tags_strip(dv_canvas *c, int x, int y, int w, int over, int draw)
{
    int h = tags_lay(c, x, y, w, over, 0, 0, 0, 0);

    if (draw) {
        c->fill(c, x, y, w, h, DV_C_BG);
        (void)tags_lay(c, x, y, w, over, 1, 0, 0, 0);
        c->fill(c, x, y + h - 1, w, 1, DV_C_LINE);
    }
    return h;
}

int tags_strip_at(dv_canvas *c, int w, int x, int y)
{
    int hit = -1;

    (void)tags_lay(c, 0, 0, w, -1, 0, x, y, &hit);
    return hit;
}
