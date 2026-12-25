/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The stories: the row of who has some, over the chats, and one of them
 * being watched.
 */

#include "dv.h"
#include "dv_pictures.h"
#include "tg_locale.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- The row over the chats ---- */

#define DV_RING 56
#define DV_RING_THICK 2.0
#define DV_STRIP_PAD 6      /* before the first and after the last */
#define DV_STRIP_RING_Y 5
#define DV_STRIP_ARROW 24
#define DV_RING_FROM 0x4fd16aUL /* unseen: from green at the top right */
#define DV_RING_TO 0x3aa0f2UL   /* to blue */

static int dv_ring_mix(unsigned long a, unsigned long b, int shift, double at)
{
    int from = (int)(a >> shift & 255UL);
    int to = (int)(b >> shift & 255UL);

    return from + (int)((double)(to - from) * at);
}

void dv_story_ring(dv_canvas *c, int x, int y, int unseen)
{
    static unsigned char tile[2][DV_RING * DV_RING * 4];
    static unsigned long made[2]; /* the colour of it, + 1 */
    unsigned long quiet = unseen ? 0UL : DV_C_MUTED;
    unsigned char *p = tile[unseen != 0];
    double thick = unseen ? DV_RING_THICK : DV_RING_THICK / 2.0;
    double mid = (double)DV_RING / 2.0;
    int px;
    int py;

    if (!dv_seen(c, x, y, DV_RING, DV_RING)) {
        return;
    }
    for (py = 0; made[unseen != 0] != quiet + 1UL && py < DV_RING; ++py) {
        for (px = 0; px < DV_RING; ++px, p += 4) {
            double fx = (double)px + 0.5 - mid;
            double fy = (double)py + 0.5 - mid;
            double m = sqrt(fx * fx + fy * fy) - (mid - 2.0);
            double at = (mid - fx + mid + fy) / (double)(2 * DV_RING);
            unsigned long to = unseen ? DV_RING_TO : quiet;
            unsigned long from = unseen ? DV_RING_FROM : quiet;

            m = thick / 2.0 + 0.5 - (m < 0.0 ? -m : m);
            m = m < 0.0 ? 0.0 : m > 1.0 ? 1.0 : m;
            p[0] = (unsigned char)(m * 255.0);
            p[1] = (unsigned char)dv_ring_mix(from, to, 16, at);
            p[2] = (unsigned char)dv_ring_mix(from, to, 8, at);
            p[3] = (unsigned char)dv_ring_mix(from, to, 0, at);
        }
    }
    made[unseen != 0] = quiet + 1UL;
    c->argb(c, x, y, DV_RING, DV_RING, tile[unseen != 0], DV_RING * 4);
}

/* As far as it can be moved. */
static int dv_strip_most(const dv_strip *s, int w)
{
    int all = s->count * DV_STRIP_CELL + 2 * DV_STRIP_PAD;

    return all > w ? all - w : 0;
}

int dv_strip_move(dv_strip *s, int w, int by)
{
    int most = dv_strip_most(s, w);
    int to = s->x + by;

    to = to > most ? most : to < 0 ? 0 : to;
    if (to == s->x) {
        return 0;
    }
    s->x = to;
    return 1;
}

int dv_strip_at(const dv_strip *s, int w, int x, int y)
{
    int at;

    if (x < 0 || y < 0 || x >= w || y >= DV_STRIP_H) {
        return -1;
    }
    if (s->x > 0 && x < DV_STRIP_ARROW + 6) {
        return DV_STRIP_BACK;
    }
    if (s->x < dv_strip_most(s, w) && x >= w - DV_STRIP_ARROW - 6) {
        return DV_STRIP_ON;
    }
    x += s->x - DV_STRIP_PAD;
    at = x < 0 ? -1 : x / DV_STRIP_CELL;
    return at < s->count ? at : -1;
}

static void dv_strip_arrow(dv_canvas *c, int icon, int x, int y, int over)
{
    int size = dv_icon_size(icon);
    int r = DV_STRIP_ARROW / 2;

    dv_round(c, x, y, DV_STRIP_ARROW, DV_STRIP_ARROW, r, r, r, r, 0x000000UL,
             over ? 150 : 100);
    dv_icon(c, icon, x + (DV_STRIP_ARROW - size) / 2,
            y + (DV_STRIP_ARROW - size) / 2, 0xffffffUL);
}

void dv_strip_paint(dv_canvas *c, const dv_strip *s, int x, int y, int w)
{
    int arrow = y + DV_STRIP_RING_Y + (DV_RING - DV_STRIP_ARROW) / 2;
    int k;

    if (!dv_seen(c, x, y, w, DV_STRIP_H)) {
        return;
    }
    c->fill(c, x, y, w, DV_STRIP_H - 1, DV_C_BG);
    c->fill(c, x, y + DV_STRIP_H - 1, w, 1, DV_C_LINE);
    for (k = 0; k < s->count; ++k) {
        const dv_teller *t = &s->of[k];
        int left = x + DV_STRIP_PAD + k * DV_STRIP_CELL - s->x;
        int ring = left + (DV_STRIP_CELL - DV_RING) / 2;
        int in = (DV_RING - DV_ROW_PHOTO) / 2;
        int room = DV_STRIP_CELL - 6;
        int tw;

        if (!dv_seen(c, left, y, DV_STRIP_CELL, DV_STRIP_H)) {
            continue;
        }
        dv_userpic(c, ring + in, y + DV_STRIP_RING_Y + in, DV_ROW_PHOTO,
                   t->color, t->initials, t->id_hi, t->id_lo);
        if (!s->plain) {
            dv_story_ring(c, ring, y + DV_STRIP_RING_Y, t->unseen);
        }
        tw = dv_text_width(c, DV_FONT_SMALL, t->name,
                           (unsigned long)strlen(t->name));
        tw = tw > room ? room : tw;
        (void)dv_text_cut(c, DV_FONT_SMALL,
                          k == s->over ? DV_C_ACTIVE_TEXT
                          : t->unseen || s->plain
                              ? DV_C_FG
                                       : DV_C_SUB,
                          left + (DV_STRIP_CELL - tw) / 2,
                          y + DV_STRIP_RING_Y + DV_RING + 4 +
                              c->ascent[DV_FONT_SMALL],
                          t->name, room);
    }
    if (s->x > 0) {
        dv_strip_arrow(c, DV_ICON_LEFT, x + 4, arrow,
                       s->over == DV_STRIP_BACK);
    }
    if (s->x < dv_strip_most(s, w)) {
        dv_strip_arrow(c, DV_ICON_RIGHT, x + w - 4 - DV_STRIP_ARROW, arrow,
                       s->over == DV_STRIP_ON);
    }
}

/* ---- One being watched ---- */

#define DV_STORY_AWAY 14   /* the frame from the screen's edge */
#define DV_STORY_FOOT_H 40
#define DV_STORY_GAP 64    /* beside it: the arrows */
#define DV_STORY_NAV 40
#define DV_STORY_CELL 34   /* the buttons in it */
#define DV_STORY_LOVE 40   /* one of the reactions */
#define DV_STORY_R 10
#define DV_STORY_PAD 12
#define DV_STORY_FACE 32
#define DV_STORY_CROSS 42
#define DV_STORY_RING 64
#define DV_HEART 24
#define DV_STORY_RED 0xff4b5cUL

/* How many buttons are at the right of the frame's top. */
static int dv_story_buttons(const dv_story *v)
{
    return 1 + (v->volume >= 0) + (v->link != 0);
}

void dv_story_place(dv_story *v, int w, int h)
{
    int fh = h - 2 * DV_STORY_AWAY - DV_STORY_FOOT;
    int fw;
    int k;

    fh = fh < 160 ? 160 : fh;
    fw = fh * 9 / 16;
    if (fw > w - 2 * DV_STORY_GAP) {
        fw = w - 2 * DV_STORY_GAP;
        fw = fw < 90 ? 90 : fw;
        fh = fw * 16 / 9;
    }
    v->at.w = fw;
    v->at.h = fh;
    v->at.x = (w - fw) / 2;
    v->at.y = (h - DV_STORY_FOOT - fh) / 2;
    v->at.y = v->at.y < 0 ? 0 : v->at.y;
    for (k = 0; k < 2; ++k) {
        dv_cell *at = &v->side[k].at;

        at->w = fw * 2 / 5;
        at->h = fh * 2 / 5;
        at->x = k == 0 ? v->at.x - DV_STORY_GAP - at->w
                       : v->at.x + fw + DV_STORY_GAP;
        at->y = v->at.y + (fh - at->h) / 2;
        if (at->x < 4 || at->x + at->w > w - 4 ||
            v->side[k].who.name[0] == '\0') {
            at->w = 0; /* no room, or nobody */
            at->h = 0;
        }
    }
}

static void dv_story_size(int fw, int fh, int w, int h, int *to_w, int *to_h)
{
    double by_w = (double)fw / (double)w;
    double by_h = (double)fh / (double)h;
    double by = by_w < by_h ? by_w : by_h;
    double most = by_w < by_h ? by_h : by_w;

    by = most <= by * 1.25 ? most : by; /* little is lost at its edges */
    *to_w = (int)((double)w * by + 0.5);
    *to_h = (int)((double)h * by + 0.5);
    *to_w = *to_w < 1 ? 1 : *to_w;
    *to_h = *to_h < 1 ? 1 : *to_h;
}

void dv_story_fit(const dv_story *v, int w, int h, int *to_w, int *to_h)
{
    dv_story_size(v->at.w, v->at.h, w < 1 ? 1 : w, h < 1 ? 1 : h, to_w, to_h);
}

/* Row y of `h` as dark as words over it want, of 256: `foot` is how high
   the caption is, 0 = there is none. */
static int dv_story_light(int y, int h, int foot)
{
    int light = 256;

    if (y < DV_STORY_TOP) {
        light = 256 - 120 * (DV_STORY_TOP - y) / DV_STORY_TOP;
    }
    if (foot > 0 && y >= h - foot - 60) {
        int in = y - (h - foot - 60);

        light = light * (256 - 160 * (in > 60 ? 60 : in) / 60) / 256;
    }
    return light;
}

/* The picture `rgb`, w x h, into the middle of one fw x fh. */
static void dv_story_middle(unsigned char *out, int fw, int fh,
                            const unsigned char *rgb, int w, int h)
{
    int from_x = w > fw ? (w - fw) / 2 : 0;
    int from_y = h > fh ? (h - fh) / 2 : 0;
    int to_x = w < fw ? (fw - w) / 2 : 0;
    int to_y = h < fh ? (fh - h) / 2 : 0;
    int cw = w < fw ? w : fw;
    int ch = h < fh ? h : fh;
    int y;

    if (cw < fw || ch < fh) {
        memset(out, 0x10, (size_t)fw * (size_t)fh * 3U);
    }
    for (y = 0; y < ch; ++y) {
        memcpy(out + ((size_t)(to_y + y) * (size_t)fw + (size_t)to_x) * 3U,
               rgb + ((size_t)(from_y + y) * (size_t)w + (size_t)from_x) * 3U,
               (size_t)cw * 3U);
    }
}

static void dv_story_shade(const dv_story *v, unsigned char *out)
{
    int foot = v->cut_h;
    int y;

    for (y = 0; y < v->at.h; ++y) {
        int light = dv_story_light(y, v->at.h, foot);
        int k;

        if (light < 256) {
            unsigned char *p = out + (size_t)y * (size_t)v->at.w * 3U;

            for (k = 0; k < v->at.w * 3; ++k) {
                p[k] = (unsigned char)((int)p[k] * light >> 8);
            }
        }
    }
}

/* As much of the caption as there is room for. */
static void dv_story_words(dv_canvas *c, dv_story *v)
{
    unsigned long len;
    int w = v->at.w - 2 * DV_STORY_PAD;
    int most = v->wide ? v->at.h / 2 : v->at.h / 6;
    int key[4];
    int h;

    most = most < 3 * c->height[DV_FONT_TEXT] ? 3 * c->height[DV_FONT_TEXT]
                                              : most;
    key[0] = v->now;
    key[1] = v->wide;
    key[2] = v->at.w * 4096 + v->at.h;
    key[3] = v->serial * 2 + 1; /* never 0 */
    if (memcmp(key, v->cut_key, sizeof(key)) == 0) {
        return;
    }
    memcpy(v->cut_key, key, sizeof(key));
    v->cut[0] = '\0';
    v->cut_h = 0;
    v->more = 0;
    if (v->caption == 0 || v->caption[0] == '\0') {
        return;
    }
    len = (unsigned long)strlen(v->caption);
    len = len > sizeof(v->cut) - 4UL ? sizeof(v->cut) - 4UL : len;
    memcpy(v->cut, v->caption, (size_t)len);
    v->cut[len] = '\0';
    while ((h = dv_text_block(c, 0xffffffUL, 0xffffffUL, 0, 0, w, v->cut,
                              0)) > most &&
           len > 16UL) {
        unsigned long cut = 0UL;

        while (cut < len - len / 10UL - 1UL) { /* never half an emoji */
            cut += tg_gui_text_unit_len(v->cut, len, cut);
        }
        len = cut < len ? cut : len - 1UL;
        while (len > 0UL && (v->cut[len - 1UL] == ' ' ||
                             v->cut[len - 1UL] == '\n')) {
            --len;
        }
        strcpy(v->cut + len, "...");
        v->more = 1;
    }
    v->cut_h = h + DV_STORY_PAD;
}

int dv_story_put(dv_canvas *c, dv_story *v, const unsigned char *rgb, int w,
                 int h)
{
    size_t size = (size_t)v->at.w * (size_t)v->at.h * 3U;

    dv_story_words(c, v);
    if (v->shown == 0 || v->shown_key[1] != v->at.w ||
        v->shown_key[2] != v->at.h) {
        free(v->shown);
        v->shown = (unsigned char *)malloc(size);
        v->shown_key[1] = v->at.w;
        v->shown_key[2] = v->at.h;
    }
    v->shown_key[0] = 0; /* no photo's */
    if (v->shown == 0) {
        return 0;
    }
    dv_story_middle(v->shown, v->at.w, v->at.h, rgb, w, h);
    dv_story_shade(v, v->shown);
    return 1;
}

/* A picture of any size as large as (to_w, to_h), for the caller to free. */
static unsigned char *dv_story_scaled(const unsigned char *rgb, int w, int h,
                                      int to_w, int to_h)
{
    unsigned char *out =
        (unsigned char *)malloc((size_t)to_w * (size_t)to_h * 3U);

    if (out != 0 && (to_w >= w || to_h >= h ||
                     dv_picture_shrink(out, rgb, w, h, to_w, to_h) != 0)) {
        dv_picture_part(out, to_w, to_h, rgb, w, h, to_w, to_h, 0, 0, 1);
    }
    return out;
}

unsigned char *dv_story_page(const unsigned char *rgb, int w, int h, int fw,
                             int fh)
{
    unsigned char *out = (unsigned char *)malloc((size_t)fw * (size_t)fh *
                                                 3U);
    unsigned char *part;
    int pw;
    int ph;

    dv_story_size(fw, fh, w, h, &pw, &ph);
    part = dv_story_scaled(rgb, w, h, pw, ph);
    if (part == 0 || out == 0) {
        free(part);
        free(out);
        return 0;
    }
    dv_story_middle(out, fw, fh, part, pw, ph);
    free(part);
    return out;
}

/* The photo in its frame, made once until something about it changes. */
static void dv_story_photo(dv_canvas *c, dv_story *v)
{
    int key[5];
    unsigned char *part;
    int w;
    int h;

    dv_story_words(c, v);
    key[0] = v->serial * 2 + 1; /* never 0 */
    key[1] = v->at.w;
    key[2] = v->at.h;
    key[3] = v->cut_h;
    key[4] = v->rgb_w;
    if (v->rgb == 0 ||
        (v->shown != 0 && memcmp(key, v->shown_key, sizeof(key)) == 0)) {
        return;
    }
    dv_story_fit(v, v->rgb_w, v->rgb_h, &w, &h);
    part = dv_story_scaled(v->rgb, v->rgb_w, v->rgb_h, w, h);
    if (part != 0 && dv_story_put(c, v, part, w, h)) {
        memcpy(v->shown_key, key, sizeof(key));
    }
    free(part);
}

int dv_story_part(const dv_story *v)
{
    int n = v->count < 1 ? 1 : v->count;
    int w = (v->at.w - 2 * DV_STORY_PAD - (n - 1) * 3) / n;

    return (int)((long)(w < 1 ? 1 : w) * v->part / 1000L);
}

static void dv_story_bars(dv_canvas *c, const dv_story *v, int x, int y)
{
    int n = v->count < 1 ? 1 : v->count;
    int room = v->at.w - 2 * DV_STORY_PAD;
    int gap = 3;
    int k;

    for (k = 0; k < n; ++k) { /* together as wide as there is room */
        int left = (int)((long)(room + gap) * k / n);
        int w = (int)((long)(room + gap) * (k + 1) / n) - gap - left;
        int full = k < v->now ? w : k == v->now ? dv_story_part(v) : 0;

        w = w < 1 ? 1 : w;
        full = full > w ? w : full;
        dv_blend(c, x + DV_STORY_PAD + left + full, y + 7, w - full, 2,
                 0xffffffUL, 100);
        if (full > 0) {
            c->fill(c, x + DV_STORY_PAD + left, y + 7, full, 2, 0xffffffUL);
        }
    }
}

/* A heart as wide as the tile: the curve (x2 + y2 - 1)3 = x2 y3, and for
   one that was not given its edge alone. */
static int dv_heart_in(double x, double y, double size)
{
    double a;

    x = x / size * 1.25;
    y = y / size * 1.25 + 0.12;
    a = x * x + y * y - 1.0;
    return a * a * a - x * x * y * y * y <= 0.0;
}

static void dv_story_heart(dv_canvas *c, int x, int y, int full,
                           unsigned long rgb)
{
    static unsigned char tile[DV_HEART * DV_HEART * 4];
    double mid = (double)DV_HEART / 2.0;
    unsigned char *p = tile;
    int px;
    int py;
    int k;

    for (py = 0; py < DV_HEART; ++py) {
        for (px = 0; px < DV_HEART; ++px, p += 4) {
            int in = 0;

            for (k = 0; k < 16; ++k) {
                double fx = (double)px + (double)(k % 4) / 4.0 + 0.125 - mid;
                double fy = mid - (double)py - (double)(k / 4) / 4.0 - 0.125;

                in += dv_heart_in(fx, fy, mid) &&
                      (full || !dv_heart_in(fx, fy, mid - 2.2));
            }
            p[0] = (unsigned char)(in * 255 / 16);
            p[1] = (unsigned char)(rgb >> 16 & 255UL);
            p[2] = (unsigned char)(rgb >> 8 & 255UL);
            p[3] = (unsigned char)(rgb & 255UL);
        }
    }
    c->argb(c, x, y, DV_HEART, DV_HEART, tile, DV_HEART * 4);
}

static void dv_story_icon(dv_canvas *c, int icon, int x, int y, int cell,
                          int over)
{
    int size = dv_icon_size(icon);

    dv_icon(c, icon, x + (cell - size) / 2, y + (cell - size) / 2,
            over ? 0xffffffUL : 0xd8d8d8UL);
}

static void dv_story_round(dv_canvas *c, int icon, int x, int y, int size,
                           int over)
{
    int r = size / 2;

    dv_round(c, x, y, size, size, r, r, r, r, 0xffffffUL, over ? 60 : 28);
    dv_story_icon(c, icon, x, y, size, over);
}

/* Where the buttons in its top begin. */
static int dv_story_cells(const dv_story *v)
{
    return v->at.w - 6 - dv_story_buttons(v) * DV_STORY_CELL;
}

/* The reactions, over the frame's foot while one types. */
static int dv_story_reacts_x(const dv_story *v)
{
    return (v->at.w - DV_STORY_REACTS * DV_STORY_LOVE) / 2;
}

static void dv_story_reacts(dv_canvas *c, const dv_story *v, int x, int y,
                            int over)
{
    int left = x + dv_story_reacts_x(v);
    int top = y + v->at.h - DV_STORY_LOVE - 10;
    int r = DV_STORY_LOVE / 2;
    int in = (DV_STORY_LOVE - DV_EMOJI_LARGE) / 2;
    int k;

    dv_round(c, left - 6, top, DV_STORY_REACTS * DV_STORY_LOVE + 12,
             DV_STORY_LOVE, r, r, r, r, 0x303030UL, 255);
    for (k = 0; k < DV_STORY_REACTS; ++k) {
        int at = left + k * DV_STORY_LOVE;

        if (over == DV_STORY_REACT + k) {
            dv_round(c, at + 2, top + 2, DV_STORY_LOVE - 4, DV_STORY_LOVE - 4,
                     r - 2, r - 2, r - 2, r - 2, 0x505050UL, 255);
        }
        dv_emoji_at(c, tg_reaction_default(k), at + in, top + in,
                    DV_EMOJI_LARGE);
    }
}

void dv_story_frame(dv_canvas *c, dv_story *v, int x, int y, int over)
{
    int r = DV_STORY_R;
    int w = v->at.w;
    int h = v->at.h;
    int text = x + DV_STORY_PAD + DV_STORY_FACE + 9;
    int cells = dv_story_cells(v);
    int top = y + DV_STORY_BARS;

    dv_story_words(c, v);
    if (v->rgb != 0) {
        dv_story_photo(c, v);
    }
    if (v->shown != 0 && v->note == 0 &&
        (v->rgb == 0) == (v->shown_key[0] == 0) && v->shown_key[1] == w &&
        v->shown_key[2] == h) {
        dv_picture_round(c, x, y, w, h, r, r, r, r, v->shown);
    } else {
        dv_round(c, x, y, w, h, r, r, r, r, 0x2a2a2aUL, 255);
    }
    if (v->note != 0) {
        int tw = dv_text_block_width(c, w - 40, v->note);
        int th = dv_text_block(c, 0xffffffUL, 0xffffffUL, 0, 0, w - 40,
                               v->note, 0);

        tw = tw > w - 40 ? w - 40 : tw;
        (void)dv_text_block(c, 0xd8d8d8UL, 0xffffffUL, x + (w - tw) / 2,
                            y + (h - th) / 2, w - 40, v->note, 1);
    } else if (v->percent >= 0) {
        int cx = x + (w - DV_STORY_RING) / 2;
        int cy = y + (h - DV_STORY_RING) / 2;
        int cr = DV_STORY_RING / 2;

        dv_round(c, cx, cy, DV_STORY_RING, DV_STORY_RING, cr, cr, cr, cr,
                 0x000000UL, 110);
        dv_arc(c, cx, cy, DV_STORY_RING, v->percent, 0xffffffUL);
    }
    dv_story_bars(c, v, x, y);
    dv_userpic(c, x + DV_STORY_PAD, top + 2, DV_STORY_FACE, v->who.color,
               v->who.initials, v->who.id_hi, v->who.id_lo);
    (void)dv_text_cut(c, DV_FONT_BOLD, 0xffffffUL, text,
                      top + 1 + c->ascent[DV_FONT_BOLD], v->who.name,
                      x + cells - 6 - text);
    (void)dv_text_cut(c, DV_FONT_TEXT, 0xd0d0d0UL, text,
                      top + 19 + c->ascent[DV_FONT_TEXT], v->when,
                      x + cells - 6 - text);
    if (v->volume >= 0) {
        dv_story_icon(c, v->volume > 0 ? DV_ICON_SOUND : DV_ICON_SILENT,
                      x + cells, top + 1, DV_STORY_CELL,
                      over == DV_STORY_SOUND);
    }
    if (v->link) {
        dv_story_icon(c, DV_ICON_LINK, x + w - 6 - 2 * DV_STORY_CELL,
                      top + 1, DV_STORY_CELL, over == DV_STORY_LINK);
    }
    dv_story_icon(c, v->held ? DV_ICON_PLAY : DV_ICON_PAUSE,
                  x + w - 6 - DV_STORY_CELL, top + 1, DV_STORY_CELL,
                  over == DV_STORY_HOLD);
    v->words.x = v->at.x;
    v->words.y = v->at.y + h - v->cut_h - 4;
    v->words.w = v->cut_h > 0 && (v->more || v->wide) ? w : 0;
    v->words.h = v->cut_h + 4;
    if (v->cut_h > 0) {
        (void)dv_text_block(c, 0xffffffUL, 0x9fd6ffUL, x + DV_STORY_PAD,
                            y + h - v->cut_h, w - 2 * DV_STORY_PAD, v->cut,
                            1);
    }
    if (v->typed != 0) {
        dv_story_reacts(c, v, x, y, over);
    }
}

/* The reply: what is typed of it, its end if it is long, or what the field
   is for; and the heart, or the arrow that sends it. */
static void dv_story_answer(dv_canvas *c, const dv_story *v, int x, int y,
                            int over)
{
    int r = DV_STORY_FOOT_H / 2;
    int rw = v->at.w - DV_STORY_FOOT_H - 8;
    int in = (DV_STORY_FOOT_H - DV_HEART) / 2;
    int base = y + (DV_STORY_FOOT_H - c->height[DV_FONT_TEXT]) / 2 +
               c->ascent[DV_FONT_TEXT];
    int typed = v->typed != 0 && v->typed[0] != '\0';

    dv_round(c, x, y, rw, DV_STORY_FOOT_H, r, r, r, r, 0xffffffUL,
             over == DV_STORY_REPLY || v->typed != 0 ? 48 : 28);
    if (typed) {
        const char *from = v->typed;
        int tw = 0;

        while (*from != '\0' &&
               (tw = dv_text_width(c, DV_FONT_TEXT, from,
                                   (unsigned long)strlen(from))) > rw - 34) {
            ++from;
        }
        (void)dv_text_cut(c, DV_FONT_TEXT, 0xffffffUL, x + 16, base, from,
                          rw - 32);
        c->fill(c, x + 17 + tw, y + 11, 1, DV_STORY_FOOT_H - 22, 0xffffffUL);
    } else {
        if (v->typed != 0) {
            c->fill(c, x + 14, y + 11, 1, DV_STORY_FOOT_H - 22, 0xffffffUL);
        }
        (void)dv_text_cut(c, DV_FONT_TEXT, 0xb8b8b8UL, x + 16, base,
                          TG_STR(MSG_M_STORY_REPLY), rw - 32);
    }
    x += rw + 8;
    if (typed) {
        dv_story_round(c, DV_ICON_SEND, x, y, DV_STORY_FOOT_H,
                       over == DV_STORY_SEND);
        return;
    }
    dv_round(c, x, y, DV_STORY_FOOT_H, DV_STORY_FOOT_H, r, r, r, r,
             0xffffffUL, over == DV_STORY_HEART ? 48 : 28);
    dv_story_heart(c, x + in, y + in + 1, v->hearted,
                   v->hearted ? DV_STORY_RED : 0xe0e0e0UL);
}

/* One's own: how many saw it, and how many of them reacted. */
static void dv_story_seen(dv_canvas *c, const dv_story *v, int x, int y,
                          int over)
{
    int r = DV_STORY_FOOT_H / 2;
    int base = y + (DV_STORY_FOOT_H - c->height[DV_FONT_TEXT]) / 2 +
               c->ascent[DV_FONT_TEXT];
    char text[64];

    dv_round(c, x, y, v->at.w, DV_STORY_FOOT_H, r, r, r, r, 0xffffffUL,
             over == DV_STORY_VIEWS ? 48 : 28);
    dv_story_icon(c, DV_ICON_EYE, x + 8, y, DV_STORY_FOOT_H,
                  over == DV_STORY_VIEWS);
    if (v->views == 1L) {
        tg_locale_format(text, sizeof(text), "%s",
                         TG_STR(MSG_M_STORY_VIEW_ONE));
    } else if (v->views == 0L) {
        tg_locale_format(text, sizeof(text), "%s",
                         TG_STR(MSG_M_STORY_VIEW_NONE));
    } else {
        tg_locale_format(text, sizeof(text), TG_STR(MSG_M_STORY_VIEW_MANY),
                         (unsigned long)v->views);
    }
    (void)dv_text_cut(c, DV_FONT_TEXT, 0xffffffUL, x + 52, base, text,
                      v->at.w - 52 - (v->loved > 0L ? 90 : 16));
    if (v->loved > 0L) {
        int tw;

        sprintf(text, "%ld", v->loved);
        tw = dv_text_width(c, DV_FONT_TEXT, text,
                           (unsigned long)strlen(text));
        (void)dv_text_cut(c, DV_FONT_TEXT, 0xffffffUL,
                          x + v->at.w - 16 - tw, base, text, tw + 4);
        dv_story_heart(c, x + v->at.w - 22 - tw - DV_HEART,
                       y + (DV_STORY_FOOT_H - DV_HEART) / 2 + 1, 1,
                       DV_STORY_RED);
    }
}

void dv_story_foot(dv_canvas *c, const dv_story *v, int x, int y, int over)
{
    y += (DV_STORY_FOOT - DV_STORY_FOOT_H) / 2;
    if (v->answers) {
        dv_story_answer(c, v, x, y, over);
    } else if (v->views >= 0L) {
        dv_story_seen(c, v, x, y, over);
    }
}

/* Who is before or after: smaller, darker, with their picture and name. */
static void dv_story_beside(dv_canvas *c, dv_story_side *s, int x, int y,
                            int over)
{
    int w = s->at.w;
    int h = s->at.h;
    int r = DV_STORY_R - 2;
    int face = x + (w - DV_ROW_PHOTO) / 2;
    int top = y + h / 2 - 34;
    int tw;

    if (w <= 0) {
        return;
    }
    if (s->rgb != 0 && (s->shown == 0 || s->shown_key[0] != s->serial ||
                        s->shown_key[1] != w || s->shown_key[2] != h)) {
        unsigned char *part;
        int pw;
        int ph;

        free(s->shown);
        s->shown = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
        dv_story_size(w, h, s->rgb_w, s->rgb_h, &pw, &ph);
        part = dv_story_scaled(s->rgb, s->rgb_w, s->rgb_h, pw, ph);
        if (part != 0 && s->shown != 0) {
            dv_story_middle(s->shown, w, h, part, pw, ph);
            s->shown_key[0] = s->serial;
            s->shown_key[1] = w;
            s->shown_key[2] = h;
        } else {
            free(s->shown);
            s->shown = 0;
        }
        free(part);
    }
    if (s->rgb != 0 && s->shown != 0) {
        dv_picture_round(c, x, y, w, h, r, r, r, r, s->shown);
    } else {
        dv_round(c, x, y, w, h, r, r, r, r, 0x707070UL, 255);
    }
    dv_round(c, x, y, w, h, r, r, r, r, 0x000000UL, over ? 90 : 140);
    dv_userpic(c, face, top, DV_ROW_PHOTO, s->who.color, s->who.initials,
               s->who.id_hi, s->who.id_lo);
    dv_story_ring(c, face - 5, top - 5, s->who.unseen);
    tw = dv_text_width(c, DV_FONT_TEXT, s->who.name,
                       (unsigned long)strlen(s->who.name));
    tw = tw > w - 12 ? w - 12 : tw;
    (void)dv_text_cut(c, DV_FONT_TEXT, 0xffffffUL, x + (w - tw) / 2,
                      top + DV_ROW_PHOTO + 10 + c->ascent[DV_FONT_TEXT],
                      s->who.name, w - 12);
}

/* The arrows are in the middle of the room beside the frame. */
static int dv_story_nav(const dv_story *v, int next)
{
    int in = (DV_STORY_GAP - DV_STORY_NAV) / 2;

    return next ? v->at.x + v->at.w + in
                : v->at.x - DV_STORY_GAP + in;
}

void dv_story_paint(dv_canvas *c, dv_story *v, int x, int y, int w, int h,
                    int over)
{
    int k;

    dv_story_place(v, w, h);
    /* round the frame, which covers what was there by itself */
    c->fill(c, x, y, w, v->at.y, DV_STORY_BG);
    c->fill(c, x, y + v->at.y, v->at.x, v->at.h, DV_STORY_BG);
    c->fill(c, x + v->at.x + v->at.w, y + v->at.y, w - v->at.x - v->at.w,
            v->at.h, DV_STORY_BG);
    c->fill(c, x, y + v->at.y + v->at.h, w, h - v->at.y - v->at.h,
            DV_STORY_BG);
    for (k = 0; k < 4; ++k) { /* its corners are round */
        c->fill(c,
                x + v->at.x + (k % 2 == 0 ? 0 : v->at.w - DV_STORY_R),
                y + v->at.y + (k < 2 ? 0 : v->at.h - DV_STORY_R), DV_STORY_R,
                DV_STORY_R, DV_STORY_BG);
    }
    for (k = 0; k < 2; ++k) {
        dv_story_beside(c, &v->side[k], x + v->side[k].at.x,
                        y + v->side[k].at.y,
                        over == (k == 0 ? DV_STORY_BACK : DV_STORY_ON));
        if (k == 0 ? v->prev : v->next) {
            dv_story_round(c, k == 0 ? DV_ICON_LEFT : DV_ICON_RIGHT,
                           x + dv_story_nav(v, k),
                           y + v->at.y + (v->at.h - DV_STORY_NAV) / 2,
                           DV_STORY_NAV,
                           over == (k == 0 ? DV_STORY_PREV : DV_STORY_NEXT));
        }
    }
    dv_story_frame(c, v, x + v->at.x, y + v->at.y, over);
    dv_story_foot(c, v, x + v->at.x, y + v->at.y + v->at.h, over);
    dv_story_round(c, DV_ICON_CLOSE, x + w - DV_STORY_CROSS - 8, y + 8,
                   DV_STORY_CROSS, over == DV_STORY_CLOSE);
}

static int dv_story_in(const dv_cell *b, int x, int y)
{
    return b->w > 0 && x >= b->x && x < b->x + b->w && y >= b->y &&
           y < b->y + b->h;
}

int dv_story_at(const dv_story *v, int w, int h, int x, int y)
{
    int fx = x - v->at.x;
    int fy = y - v->at.y;
    int k;

    if (x < 0 || y < 0 || x >= w || y >= h) {
        return 0;
    }
    if (v->typed != 0) {
        k = fx - dv_story_reacts_x(v);
        if (fy >= v->at.h - DV_STORY_LOVE - 10 && fy < v->at.h - 10 &&
            k >= 0 && k < DV_STORY_REACTS * DV_STORY_LOVE) {
            return DV_STORY_REACT + k / DV_STORY_LOVE;
        }
        if (fy < v->at.h || fy >= v->at.h + DV_STORY_FOOT || fx < 0 ||
            fx >= v->at.w) {
            return DV_STORY_STOP;
        }
    }
    if (dv_story_in(&v->at, x, y)) {
        if (fy >= DV_STORY_BARS && fy < DV_STORY_BARS + DV_STORY_CELL + 2 &&
            fx >= dv_story_cells(v)) {
            if (v->link && fx >= v->at.w - 6 - 2 * DV_STORY_CELL &&
                fx < v->at.w - 6 - DV_STORY_CELL) {
                return DV_STORY_LINK;
            }
            return v->volume >= 0 && fx < dv_story_cells(v) + DV_STORY_CELL
                       ? DV_STORY_SOUND
                       : DV_STORY_HOLD;
        }
        if (dv_story_in(&v->words, x, y)) {
            return DV_STORY_WORDS;
        }
        return fx < v->at.w / 3 ? DV_STORY_PREV : DV_STORY_NEXT;
    }
    for (k = 0; k < 2; ++k) {
        int nx = dv_story_nav(v, k);

        if ((k == 0 ? v->prev : v->next) && x >= nx - 6 &&
            x < nx + DV_STORY_NAV + 6 && fy >= 0 && fy < v->at.h) {
            return k == 0 ? DV_STORY_PREV : DV_STORY_NEXT;
        }
        if (dv_story_in(&v->side[k].at, x, y)) {
            return k == 0 ? DV_STORY_BACK : DV_STORY_ON;
        }
    }
    if (fy >= v->at.h && fy < v->at.h + DV_STORY_FOOT && fx >= 0 &&
        fx < v->at.w && (v->answers || v->views >= 0L)) {
        return !v->answers ? DV_STORY_VIEWS
               : fx < v->at.w - DV_STORY_FOOT_H - 4 ? DV_STORY_REPLY
               : v->typed != 0 && v->typed[0] != '\0' ? DV_STORY_SEND
                                                       : DV_STORY_HEART;
    }
    return DV_STORY_CLOSE;
}

void dv_story_free(dv_story *v)
{
    free(v->shown);
    free(v->side[0].shown);
    free(v->side[1].shown);
    memset(v, 0, sizeof(*v));
}
