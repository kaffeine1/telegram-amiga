/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A picture and the square of it that becomes somebody's: the mouse moves
 * the square and its corners. What is outside it is dark, and a little what
 * is outside the circle the others see. Or any part of a picture that is
 * about to be sent, which can be turned as well.
 */

#include "dv.h"
#include "dv_pictures.h"

#include <stdlib.h>
#include <string.h>

#define DV_CROP_PAD 12
#define DV_CROP_REACH 12 /* round a corner, where it is held */
#define DV_CROP_ARM 16   /* the corners' two lines */
#define DV_CROP_OUT 110  /* of 256: what is left of the light outside */
#define DV_CROP_RIM 190  /* and between the circle and the square */
#define DV_CROP_ROUND 36 /* the button that turns it */

static int dv_crop_start(dv_crop *v, unsigned char *rgb, int w, int h,
                         int any)
{
    size_t size;
    int most_w = DV_CROP_W - 2 * DV_CROP_PAD;
    int bad;

    memset(v, 0, sizeof(*v));
    v->rgb = rgb;
    v->w = w;
    v->h = h;
    v->side = w < h ? w : h;
    v->tall = v->side;
    v->x = (w - v->side) / 2;
    v->y = (h - v->side) / 2;
    v->least = any ? DV_CROP_PART : DV_CROP_LEAST;
    v->least = v->side < v->least ? v->side : v->least;
    v->any = any;
    if (any) {
        v->x = v->y = 0;
        v->side = w;
        v->tall = h;
    }
    /* all of it, as large as there is room for */
    if ((double)w * DV_CROP_H >= (double)h * most_w) {
        v->at.w = most_w;
        v->at.h = (int)((double)h * most_w / w + 0.5);
    } else {
        v->at.h = DV_CROP_H;
        v->at.w = (int)((double)w * DV_CROP_H / h + 0.5);
    }
    v->at.w = v->at.w < 1 ? 1 : v->at.w;
    v->at.h = v->at.h < 1 ? 1 : v->at.h;
    v->at.x = (DV_CROP_W - v->at.w) / 2;
    v->at.y = DV_CROP_PAD;
    size = (size_t)v->at.w * (size_t)v->at.h * 3U;
    v->shown = (unsigned char *)malloc(size);
    v->lit = (unsigned char *)malloc(size);
    bad = v->shown == 0 || v->lit == 0;
    if (!bad && v->at.w <= w && v->at.h <= h) {
        bad = dv_picture_shrink(v->shown, rgb, w, h, v->at.w, v->at.h);
    } else if (!bad) {
        dv_picture_part(v->shown, v->at.w, v->at.h, rgb, w, h, v->at.w,
                        v->at.h, 0, 0, 1);
    }
    if (bad) {
        dv_crop_end(v);
        return 1;
    }
    return 0;
}

int dv_crop_begin(dv_crop *v, unsigned char *rgb, int w, int h)
{
    return dv_crop_start(v, rgb, w, h, 0);
}

int dv_crop_begin_any(dv_crop *v, unsigned char *rgb, int w, int h)
{
    return dv_crop_start(v, rgb, w, h, 1);
}

int dv_crop_turn(dv_crop *v)
{
    dv_crop next;
    unsigned char *rgb = dv_picture_quarter(v->rgb, v->w, v->h);

    if (rgb == 0 || dv_crop_start(&next, rgb, v->h, v->w, v->any) != 0) {
        return 1; /* the start has let go of what it was given */
    }
    next.x = v->y;
    next.y = v->w - v->x - v->side;
    next.side = v->tall;
    next.tall = v->side;
    next.cancel = v->cancel;
    next.go = v->go;
    dv_crop_end(v);
    *v = next;
    return 0;
}

void dv_crop_end(dv_crop *v)
{
    free(v->rgb);
    free(v->shown);
    free(v->lit);
    memset(v, 0, sizeof(*v));
}

int dv_crop_h(const dv_crop *v)
{
    return v->at.y + v->at.h + DV_SEND_BUTTONS_H;
}

/* The square as it is shown, in the picture's place. */
static void dv_crop_cell(const dv_crop *v, dv_cell *out)
{
    double by = (double)v->at.w / v->w;

    out->x = (int)(v->x * by + 0.5);
    out->y = (int)(v->y * by + 0.5);
    out->w = (int)((v->x + v->side) * by + 0.5) - out->x;
    out->h = (int)((v->y + v->tall) * by + 0.5) - out->y;
    out->w = out->x + out->w > v->at.w ? v->at.w - out->x : out->w;
    out->h = out->y + out->h > v->at.h ? v->at.h - out->y : out->h;
}

static void dv_crop_buttons(const dv_crop *v, dv_send *b)
{
    memset(b, 0, sizeof(*b));
    b->cancel = v->cancel;
    b->go = v->go;
}

int dv_crop_at(dv_canvas *c, const dv_crop *v, int x, int y)
{
    dv_cell q;
    dv_send b;
    int reach;
    int reach_y;
    int right;
    int below;

    if (y >= v->at.y + v->at.h) {
        if (v->any && x >= 10 && x < 10 + DV_CROP_ROUND) {
            return DV_CROP_TURN;
        }
        dv_crop_buttons(v, &b);
        return dv_send_buttons_at(c, &b, DV_CROP_W, x,
                                  y - (v->at.y + v->at.h));
    }
    dv_crop_cell(v, &q);
    x -= v->at.x + q.x;
    y -= v->at.y + q.y;
    /* a small square must still have a middle to be moved by */
    reach = q.w / 3 < DV_CROP_REACH ? q.w / 3 : DV_CROP_REACH;
    reach_y = q.h / 3 < DV_CROP_REACH ? q.h / 3 : DV_CROP_REACH;
    right = x >= q.w / 2;
    below = y >= q.h / 2;
    x -= right ? q.w - 1 : 0;
    y -= below ? q.h - 1 : 0;
    if (x >= -DV_CROP_REACH && x <= DV_CROP_REACH && y >= -DV_CROP_REACH &&
        y <= DV_CROP_REACH && (right ? x >= -reach : x <= reach) &&
        (below ? y >= -reach_y : y <= reach_y)) {
        return DV_CROP_CORNER + right + 2 * below;
    }
    if (v->any && (below ? y <= 0 : y >= 0) && x >= -DV_CROP_REACH &&
        x <= DV_CROP_REACH && (right ? x >= -reach : x <= reach)) {
        return DV_CROP_SIDE + 2 * right;
    }
    if (v->any && (right ? x <= 0 : x >= 0) && y >= -DV_CROP_REACH &&
        y <= DV_CROP_REACH && (below ? y >= -reach_y : y <= reach_y)) {
        return DV_CROP_SIDE + 1 + 2 * below;
    }
    return (right ? x <= 0 : x >= 0) && (below ? y <= 0 : y >= 0)
               ? DV_CROP_MOVE
               : 0;
}

/* Where the mouse is on the picture, in its own pixels. */
static int dv_crop_on(const dv_crop *v, int at)
{
    double p = (double)at * v->w / v->at.w;

    return (int)(p < 0.0 ? p - 0.5 : p + 0.5);
}

void dv_crop_hold(dv_crop *v, int what, int x, int y)
{
    int corner = what - DV_CROP_CORNER;

    if (v->any && what >= DV_CROP_SIDE && what < DV_CROP_SIDE + 4) {
        /* as the corner after it: only one of its two ways counts */
        corner = what == DV_CROP_SIDE + 2   ? 1
                 : what == DV_CROP_SIDE + 3 ? 2
                                            : 0;
        v->hold = what;
    } else {
        v->hold =
            what == DV_CROP_MOVE || (corner >= 0 && corner < 4) ? what : 0;
    }
    if (v->hold == 0) {
        return;
    }
    v->grab_x = dv_crop_on(v, x - v->at.x) - v->x;
    v->grab_y = dv_crop_on(v, y - v->at.y) - v->y;
    if (corner >= 0) {
        v->grab_x -= (corner & 1) != 0 ? v->side : 0;
        v->grab_y -= (corner & 2) != 0 ? v->tall : 0;
    }
}

static int dv_crop_keep(int at, int most)
{
    return at < 0 ? 0 : at > most ? most : at;
}

/* A corner or a side of any part goes to (x, y), the others stay. */
static void dv_crop_pull(dv_crop *v, int x, int y)
{
    static const unsigned char pulls[8] = {5, 6, 9, 10, 1, 4, 2, 8};
    int which = pulls[v->hold - DV_CROP_CORNER];
    int right = v->x + v->side;
    int below = v->y + v->tall;

    if ((which & 1) != 0) {
        v->x = dv_crop_keep(x, right - v->least);
    }
    if ((which & 2) != 0) {
        right = dv_crop_keep(x, v->w);
        right = right < v->x + v->least ? v->x + v->least : right;
    }
    if ((which & 4) != 0) {
        v->y = dv_crop_keep(y, below - v->least);
    }
    if ((which & 8) != 0) {
        below = dv_crop_keep(y, v->h);
        below = below < v->y + v->least ? v->y + v->least : below;
    }
    v->side = right - v->x;
    v->tall = below - v->y;
}

int dv_crop_drag(dv_crop *v, int x, int y)
{
    int was_x = v->x;
    int was_y = v->y;
    int was = v->side;
    int was_h = v->tall;
    int corner = v->hold - DV_CROP_CORNER;

    if (v->hold == 0) {
        return 0;
    }
    x = dv_crop_on(v, x - v->at.x) - v->grab_x;
    y = dv_crop_on(v, y - v->at.y) - v->grab_y;
    if (v->hold == DV_CROP_MOVE) {
        v->x = dv_crop_keep(x, v->w - v->side);
        v->y = dv_crop_keep(y, v->h - v->tall);
    } else if (v->any) {
        dv_crop_pull(v, x, y);
    } else { /* the corner across from it stays where it is */
        int right = corner & 1;
        int below = corner & 2;
        int far_x = right ? v->x : v->x + v->side;
        int far_y = below ? v->y : v->y + v->side;
        int room_x = right ? v->w - far_x : far_x;
        int room_y = below ? v->h - far_y : far_y;
        int side_x = right ? x - far_x : far_x - x;
        int side_y = below ? y - far_y : far_y - y;
        int side = side_x > side_y ? side_x : side_y;

        side = side > room_x ? room_x : side;
        side = side > room_y ? room_y : side;
        v->side = side < v->least ? v->least : side;
        v->tall = v->side;
        v->x = right ? far_x : far_x - v->side;
        v->y = below ? far_y : far_y - v->side;
    }
    return v->x != was_x || v->y != was_y || v->side != was ||
           v->tall != was_h;
}

/* A box of light in the picture shown, cut to it. */
static void dv_crop_white(const dv_crop *v, int x, int y, int w, int h)
{
    int right = x + w > v->at.w ? v->at.w : x + w;
    int below = y + h > v->at.h ? v->at.h : y + h;

    x = x < 0 ? 0 : x;
    for (y = y < 0 ? 0 : y; y < below && x < right; ++y) {
        memset(v->lit + ((size_t)y * (size_t)v->at.w + (size_t)x) * 3U, 255,
               (size_t)(right - x) * 3U);
    }
}

/* All of it is made before it is shown: nothing flickers under the mouse. */
static void dv_crop_light(const dv_crop *v, const dv_cell *q)
{
    const unsigned char *from = v->shown;
    unsigned char *to = v->lit;
    double r = q->w / 2.0;
    double most = r * r;
    int least = q->w < q->h ? q->w : q->h;
    int arm = least / 3 < DV_CROP_ARM ? least / 3 : DV_CROP_ARM;
    int x;
    int y;
    int k;

    for (y = 0; y < v->at.h; ++y) {
        double dy = y - q->y + 0.5 - q->h / 2.0;

        for (x = 0; x < v->at.w; ++x, from += 3, to += 3) {
            unsigned int light = 256U;
            double dx = x - q->x + 0.5 - r;

            if (x < q->x || x >= q->x + q->w || y < q->y ||
                y >= q->y + q->h) {
                light = DV_CROP_OUT;
            } else if (!v->any && dx * dx + dy * dy > most) {
                light = DV_CROP_RIM;
            }
            to[0] = (unsigned char)((from[0] * light) >> 8);
            to[1] = (unsigned char)((from[1] * light) >> 8);
            to[2] = (unsigned char)((from[2] * light) >> 8);
        }
    }
    dv_crop_white(v, q->x, q->y, q->w, 1);
    dv_crop_white(v, q->x, q->y + q->h - 1, q->w, 1);
    dv_crop_white(v, q->x, q->y, 1, q->h);
    dv_crop_white(v, q->x + q->w - 1, q->y, 1, q->h);
    for (k = 0; k < 4; ++k) {
        int right = k & 1;
        int below = k & 2;

        x = right ? q->x + q->w - 3 : q->x;
        y = below ? q->y + q->h - 3 : q->y;
        dv_crop_white(v, right ? x + 3 - arm : x, y, arm, 3);
        dv_crop_white(v, x, below ? y + 3 - arm : y, 3, arm);
    }
}

void dv_crop_paint(dv_canvas *c, const dv_crop *v, int x, int y, int over,
                   int only)
{
    dv_send b;
    dv_cell q;
    int under = v->at.y + v->at.h;

    if (v->lit == 0) {
        return;
    }
    if (!only) {
        c->fill(c, x, y, DV_CROP_W, v->at.y, DV_C_BG);
        c->fill(c, x, y + v->at.y, v->at.x, v->at.h, DV_C_BG);
        c->fill(c, x + v->at.x + v->at.w, y + v->at.y,
                DV_CROP_W - v->at.x - v->at.w, v->at.h, DV_C_BG);
        dv_crop_buttons(v, &b);
        dv_send_buttons_paint(c, &b, x, y + under, DV_CROP_W, over);
        if (v->any) {
            int icon = dv_icon_size(DV_ICON_TURN);
            int by = y + under + (DV_SEND_BUTTONS_H - DV_CROP_ROUND) / 2;

            if (over == DV_CROP_TURN) {
                dv_round(c, x + 10, by, DV_CROP_ROUND, DV_CROP_ROUND,
                         DV_CROP_ROUND / 2, DV_CROP_ROUND / 2,
                         DV_CROP_ROUND / 2, DV_CROP_ROUND / 2, DV_C_LIT,
                         255);
            }
            dv_icon(c, DV_ICON_TURN, x + 10 + (DV_CROP_ROUND - icon) / 2,
                    by + (DV_CROP_ROUND - icon) / 2, DV_C_ACTIVE_TEXT);
        }
    }
    dv_crop_cell(v, &q);
    dv_crop_light(v, &q);
    c->rgb(c, x + v->at.x, y + v->at.y, v->at.w, v->at.h, v->lit,
           v->at.w * 3);
}

/* Its rows one after the other, where the picture is. */
static void dv_crop_rows(dv_crop *v)
{
    size_t row = (size_t)v->side * 3U;
    int y;

    for (y = 0; y < v->tall; ++y) {
        memmove(v->rgb + (size_t)y * row,
                v->rgb + ((size_t)(v->y + y) * (size_t)v->w + (size_t)v->x) *
                             3U,
                row);
    }
}

const unsigned char *dv_crop_taken(dv_crop *v, int *w, int *h)
{
    dv_crop_rows(v);
    *w = v->side;
    *h = v->tall;
    return v->rgb;
}

unsigned char *dv_crop_cut(dv_crop *v, int most, int *side)
{
    size_t row = (size_t)v->side * 3U;
    unsigned char *out;

    *side = v->side < most ? v->side : most;
    out = (unsigned char *)malloc((size_t)*side * (size_t)*side * 3U);
    if (out == 0) {
        return 0;
    }
    dv_crop_rows(v);
    if (*side == v->side) {
        memcpy(out, v->rgb, row * (size_t)v->side);
    } else if (dv_picture_shrink(out, v->rgb, v->side, v->side, *side,
                                 *side) != 0) {
        free(out);
        return 0;
    }
    return out;
}
