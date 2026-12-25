/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A video alone on the whole screen: its place, and what it is played with.
 */

#include "dv.h"

#include <stdio.h>
#include <string.h>

#define DV_CINE_BG 0x222222UL
#define DV_CINE_BAR_W 560 /* what it is played with, under it */
#define DV_CINE_BAR_H 52
#define DV_CINE_AWAY 14
#define DV_CINE_CELL 46 /* the cross */
#define DV_CINE_HOLD_W 48
#define DV_CINE_SOUND_W 40 /* the speaker, and its line after it */
#define DV_CINE_LOUD_W 60
#define DV_CINE_LOUD_ALL (DV_CINE_SOUND_W + DV_CINE_LOUD_W + 18)

void dv_cine_place(dv_cine *v, int w, int h)
{
    int room = h - DV_CINE_BAR_H - 2 * DV_CINE_AWAY;
    int most = w - 20;

    v->at.w = v->film_w;
    v->at.h = v->film_h;
    if (v->at.w > most) {
        v->at.h = (int)((long)v->film_h * most / v->film_w);
        v->at.w = most;
    }
    if (v->at.h > room) {
        v->at.w = (int)((long)v->film_w * room / v->film_h);
        v->at.h = room;
    }
    v->at.w = v->at.w < 1 ? 1 : v->at.w;
    v->at.h = v->at.h < 1 ? 1 : v->at.h;
    v->at.x = (w - v->at.w) / 2;
    v->at.y = (room - v->at.h) / 2;
    v->bar.w = w - 20 < DV_CINE_BAR_W ? w - 20 : DV_CINE_BAR_W;
    v->bar.h = DV_CINE_BAR_H;
    v->bar.x = (w - v->bar.w) / 2;
    v->bar.y = h - DV_CINE_BAR_H - DV_CINE_AWAY;
}

static void dv_cine_time(char *out, unsigned long ms)
{
    unsigned long s = ms / 1000UL;

    if (s >= 3600UL) {
        sprintf(out, "%lu:%02lu:%02lu", s / 3600UL, s / 60UL % 60UL,
                s % 60UL);
    } else {
        sprintf(out, "%lu:%02lu", s / 60UL, s % 60UL);
    }
}

/* The line of the time, from the left of the bar's box. */
static void dv_cine_line(const dv_cine *v, int *x, int *w)
{
    *x = DV_CINE_HOLD_W + (v->length >= 3600000UL ? 62 : 46);
    *w = v->bar.w - *x - (v->length >= 3600000UL ? 70 : 54) -
         (v->volume >= 0 ? DV_CINE_LOUD_ALL : 0);
    *w = *w < 1 ? 1 : *w;
}

int dv_cine_part(const dv_cine *v)
{
    int x;
    int w;

    dv_cine_line(v, &x, &w);
    return v->length < 100UL
               ? 0
               : (int)((double)w * (double)(v->now > v->length ? v->length
                                                               : v->now) /
                       (double)v->length);
}

void dv_cine_paint(dv_canvas *c, const dv_cine *v, int x, int y, int w,
                   int h, int over)
{
    int icon = v->held ? DV_ICON_PLAY : DV_ICON_PAUSE;
    int size = dv_icon_size(icon);
    int cross = dv_icon_size(DV_ICON_CLOSE);
    int bx = x + v->bar.x;
    int by = y + v->bar.y;
    int base = by + (v->bar.h - c->height[DV_FONT_TEXT]) / 2 +
               c->ascent[DV_FONT_TEXT];
    int part = dv_cine_part(v);
    int line;
    int lw;
    int k;
    char time[24];

    /* round the film, which is painted by itself */
    c->fill(c, x, y, w, v->at.y, DV_CINE_BG);
    c->fill(c, x, y + v->at.y, v->at.x, v->at.h, DV_CINE_BG);
    c->fill(c, x + v->at.x + v->at.w, y + v->at.y, w - v->at.x - v->at.w,
            v->at.h, DV_CINE_BG);
    c->fill(c, x, y + v->at.y + v->at.h, w, h - v->at.y - v->at.h,
            DV_CINE_BG);
    dv_round(c, bx, by, v->bar.w, v->bar.h, 8, 8, 8, 8, 0x141414UL, 255);
    dv_icon(c, icon, bx + (DV_CINE_HOLD_W - size) / 2,
            by + (v->bar.h - size) / 2,
            over == DV_CINE_HOLD ? 0xffffffUL : 0xd0d0d0UL);
    dv_cine_line(v, &line, &lw);
    dv_cine_time(time, v->now);
    k = dv_text_width(c, DV_FONT_TEXT, time, (unsigned long)strlen(time));
    (void)dv_text(c, DV_FONT_TEXT, 0xd0d0d0UL, bx + line - 10 - k, base,
                  time, (unsigned long)strlen(time));
    dv_cine_time(time, v->length);
    (void)dv_text(c, DV_FONT_TEXT, 0xd0d0d0UL, bx + line + lw + 12, base,
                  time, (unsigned long)strlen(time));
    k = by + v->bar.h / 2;
    c->fill(c, bx + line, k - 1, lw, 3, 0x5a5a5aUL);
    if (v->length >= 100UL && v->until < v->length) { /* it arrives */
        c->fill(c, bx + line, k - 1,
                (int)((double)lw * (double)v->until / (double)v->length), 3,
                0x8c8c8cUL);
    }
    c->fill(c, bx + line, k - 1, part, 3, DV_C_ACTIVE);
    dv_round(c, bx + line + part - 6, k - 6, 13, 13, 6, 6, 6, 6,
             over == DV_CINE_LINE ? 0xffffffUL : 0xe4e4e4UL, 255);
    if (v->volume >= 0) {
        int at = bx + v->bar.w - DV_CINE_LOUD_ALL;

        icon = v->volume > 0 ? DV_ICON_SOUND : DV_ICON_SILENT;
        size = dv_icon_size(icon);
        dv_icon(c, icon, at + (DV_CINE_SOUND_W - size) / 2,
                by + (v->bar.h - size) / 2,
                over == DV_CINE_SOUND ? 0xffffffUL : 0xd0d0d0UL);
        at += DV_CINE_SOUND_W;
        part = v->volume * DV_CINE_LOUD_W / 100;
        c->fill(c, at, k - 1, DV_CINE_LOUD_W, 3, 0x5a5a5aUL);
        c->fill(c, at, k - 1, part, 3, 0xd0d0d0UL);
        dv_round(c, at + part - 5, k - 5, 11, 11, 5, 5, 5, 5,
                 over == DV_CINE_LOUD ? 0xffffffUL : 0xe4e4e4UL, 255);
    }
    k = v->bar.x - 28; /* the room for who sent it, and when */
    if (k > 80) {
        (void)dv_text_cut(c, DV_FONT_BOLD, 0xffffffUL, x + 14, base - 9,
                          v->name, k);
        (void)dv_text_cut(c, DV_FONT_TEXT, 0xc0c0c0UL, x + 14, base + 9,
                          v->when, k);
    }
    if (v->at.x >= DV_VIEW_NAV_W) { /* else the film is there */
        if (v->prev) {
            dv_view_nav(c, 0, x, y, w, h, over == DV_CINE_PREV);
        }
        if (v->next) {
            dv_view_nav(c, 1, x, y, w, h, over == DV_CINE_NEXT);
        }
    }
    dv_round(c, x + w - DV_CINE_CELL - 6, y + 8, DV_CINE_CELL - 4,
             DV_CINE_CELL - 4, 21, 21, 21, 21, 0x000000UL,
             over == DV_CINE_CLOSE ? 150 : 90);
    dv_icon(c, DV_ICON_CLOSE,
            x + w - DV_CINE_CELL - 6 + (DV_CINE_CELL - 4 - cross) / 2,
            y + 8 + (DV_CINE_CELL - 4 - cross) / 2,
            over == DV_CINE_CLOSE ? 0xffffffUL : 0xc8c8c8UL);
}

int dv_cine_at(const dv_cine *v, int w, int h, int x, int y)
{
    int line;
    int lw;

    if (x < 0 || y < 0 || x >= w || y >= h) {
        return 0;
    }
    if (x >= w - DV_CINE_CELL - 12 && y < DV_CINE_CELL + 12) {
        return DV_CINE_CLOSE;
    }
    if (x >= v->bar.x && x < v->bar.x + v->bar.w && y >= v->bar.y &&
        y < v->bar.y + v->bar.h) {
        dv_cine_line(v, &line, &lw);
        x -= v->bar.x;
        if (v->volume >= 0 && x >= v->bar.w - DV_CINE_LOUD_ALL) {
            return x < v->bar.w - DV_CINE_LOUD_ALL + DV_CINE_SOUND_W - 6
                       ? DV_CINE_SOUND
                       : DV_CINE_LOUD;
        }
        return x < DV_CINE_HOLD_W                       ? DV_CINE_HOLD
               : x >= line - 6 && x <= line + lw + 6 ? DV_CINE_LINE
                                                     : DV_CINE_NONE;
    }
    if (v->at.x >= DV_VIEW_NAV_W && y < v->bar.y) {
        if (v->prev && x < DV_VIEW_NAV_W) {
            return DV_CINE_PREV;
        }
        if (v->next && x >= w - DV_VIEW_NAV_W) {
            return DV_CINE_NEXT;
        }
    }
    return x >= v->at.x && x < v->at.x + v->at.w && y >= v->at.y &&
                   y < v->at.y + v->at.h
               ? DV_CINE_HOLD
               : DV_CINE_CLOSE;
}

int dv_cine_loud(const dv_cine *v, int x)
{
    x -= v->bar.x + v->bar.w - DV_CINE_LOUD_ALL + DV_CINE_SOUND_W;
    x = x * 100 / DV_CINE_LOUD_W;
    return x < 4 ? 0 : x > 100 ? 100 : x;
}

unsigned long dv_cine_when(const dv_cine *v, int x)
{
    int line;
    int lw;

    dv_cine_line(v, &line, &lw);
    x -= v->bar.x + line;
    x = x < 0 ? 0 : x > lw ? lw : x;
    return (unsigned long)((double)v->length * (double)x / (double)lw);
}
