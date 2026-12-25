/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * "Support development": a coloured head with a heart, a few words, and a
 * card for each place, its address a link and a button at its right. It is
 * a dv_ask of another look: the answers are the places, the way out last.
 */

#include "dv.h"

#include <string.h>

#define LOVE_W 440
#define LOVE_HEAD 132
#define LOVE_PAD 24
#define LOVE_CARD 62
#define LOVE_GAP 8
#define LOVE_FOOT 52
#define LOVE_MARK 38
#define LOVE_HEART 48 /* the largest heart */
#define LOVE_CUP 0x2615UL

typedef struct love_place {
    unsigned long rgb;
    const char *address;
} love_place;

static const love_place love_places[DV_LOVE_PLACES] = {
    {0xf1465aUL, "www.patreon.com/c/kaffeine1"},
    {0x8250dfUL, "github.com/sponsors/kaffeine1"},
    {0x1f9bd8UL, "ko-fi.com/kaffeine1"}};

/* `text` ends with the addresses, which the cards have; a line of it breaks
   where the box wants it. */
void dv_love_set(dv_ask *a, const char *title, const char *text,
                 const char *answers, const char *open)
{
    unsigned long n = 0UL;
    int part = 0;

    dv_ask_set(a, title, text, answers, 0);
    a->open = open;
    a->w = LOVE_W;
    a->said[0][0] = '\0';
    a->said[1][0] = '\0';
    while (*text != '\0' && part < 2) {
        if (text[0] == '\n' && text[1] == '\n') {
            a->said[part++][n] = '\0';
            n = 0UL;
            text += 2;
            continue;
        }
        if (n + 1UL < sizeof(a->said[0])) {
            a->said[part][n++] = (char)(*text == '\n' ? ' ' : *text);
        }
        ++text;
    }
    if (part < 2) {
        a->said[part][n] = '\0';
    }
}

static int love_words_h(dv_canvas *c, const dv_ask *a, int part)
{
    return dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, a->w - 2 * LOVE_PAD,
                      a->said[part], 0, 0) *
           (c->height[DV_FONT_TEXT] + 3);
}

static int love_cards_y(dv_canvas *c, const dv_ask *a)
{
    return LOVE_HEAD + 16 + love_words_h(c, a, 0) + 14;
}

static int love_after_y(dv_canvas *c, const dv_ask *a)
{
    return love_cards_y(c, a) + (a->count - 1) * (LOVE_CARD + LOVE_GAP) + 6;
}

int dv_love_h(dv_canvas *c, const dv_ask *a)
{
    return love_after_y(c, a) + love_words_h(c, a, 1) + LOVE_FOOT;
}

/* The answers are cards but the last one. */
void dv_love_place(dv_canvas *c, const dv_ask *a, int k, dv_cell *at)
{
    if (k < a->count - 1) {
        at->x = LOVE_PAD - 8;
        at->w = a->w - 2 * at->x;
        at->y = love_cards_y(c, a) + k * (LOVE_CARD + LOVE_GAP);
        at->h = LOVE_CARD;
        return;
    }
    at->w = dv_text_width(c, DV_FONT_BOLD, a->answer[k],
                          (unsigned long)strlen(a->answer[k])) + 40;
    at->h = 34;
    at->x = (a->w - at->w) / 2;
    at->y = dv_love_h(c, a) - 10 - at->h;
}

static unsigned long love_between(unsigned long a, unsigned long b, int at,
                                  int of)
{
    unsigned long out = 0UL;
    int shift;

    for (shift = 0; shift < 24; shift += 8) {
        long from = (long)((a >> shift) & 255UL);
        long to = (long)((b >> shift) & 255UL);

        out |= (unsigned long)(from + (to - from) * at / of) << shift;
    }
    return out;
}

static void love_disc(dv_canvas *c, int x, int y, int size,
                      unsigned long rgb, int alpha)
{
    int r = size / 2;

    dv_round(c, x, y, size, size, r, r, r, r, rgb, alpha);
}

/* A heart in a box `size` square with smooth edges, from one colour above
   to another below: inside is where (x2 + y2 - 1)^3 <= x2 * y^3. */
static void love_heart(dv_canvas *c, int x, int y, int size,
                       unsigned long above, unsigned long below, int alpha)
{
    static unsigned char tile[4 * LOVE_HEART * LOVE_HEART];
    unsigned char *p = tile;
    int px;
    int py;
    int k;

    for (py = 0; py < size; ++py) {
        unsigned long rgb = love_between(above, below, py, size);

        for (px = 0; px < size; ++px, p += 4) {
            int in = 0;

            for (k = 0; k < 16; ++k) {
                double hx = ((px + ((k & 3) + 0.5) / 4.0) / size - 0.5) * 2.4;
                double hy =
                    1.28 - (py + ((k >> 2) + 0.5) / 4.0) / size * 2.4;
                double e = hx * hx + hy * hy - 1.0;

                in += e * e * e <= hx * hx * hy * hy * hy;
            }
            p[0] = (unsigned char)(in * alpha / 16);
            p[1] = (unsigned char)(rgb >> 16);
            p[2] = (unsigned char)(rgb >> 8);
            p[3] = (unsigned char)rgb;
        }
    }
    c->argb(c, x, y, size, size, tile, size * 4);
}

static void love_light(dv_canvas *c, int x, int y, int size, int alpha)
{
    love_heart(c, x, y, size, 0xffffffUL, 0xffffffUL, alpha);
}

static void love_head(dv_canvas *c, const dv_ask *a, int x, int y)
{
    int k;
    int middle = x + a->w / 2;
    int size = 72;

    for (k = 0; k < LOVE_HEAD; ++k) {
        c->fill(c, x, y + k, a->w, 1,
                love_between(0xff5f6dUL, 0x8e3fd0UL, k, LOVE_HEAD));
    }
    love_light(c, x + 22, y + 16, 40, 40); /* others, far behind */
    love_light(c, x + 78, y + 62, 22, 56);
    love_light(c, x + 112, y + 18, 16, 70);
    love_light(c, x + a->w - 66, y + 46, 44, 40);
    love_light(c, x + a->w - 100, y + 16, 20, 60);
    love_light(c, x + a->w - 128, y + 68, 14, 76);
    love_disc(c, middle - size / 2 - 6, y + 8, size + 12, 0xffffffUL, 60);
    love_disc(c, middle - size / 2, y + 14, size, 0xffffffUL, 255);
    love_heart(c, middle - LOVE_HEART / 2, y + 15 + (size - LOVE_HEART) / 2,
               LOVE_HEART, 0xff5a68UL, 0xd81e4aUL, 255);
    k = dv_text_width(c, DV_FONT_TITLE, a->title,
                      (unsigned long)strlen(a->title));
    k = k > a->w - 2 * LOVE_PAD ? a->w - 2 * LOVE_PAD : k;
    (void)dv_text_cut(c, DV_FONT_TITLE, 0xffffffUL, middle - k / 2,
                      y + 96 + c->ascent[DV_FONT_TITLE], a->title,
                      a->w - 2 * LOVE_PAD);
}

/* What stands for a place, white on its colour. */
static void love_mark(dv_canvas *c, int k, int x, int y)
{
    int size = dv_icon_size(DV_ICON_HEART);

    love_disc(c, x, y, LOVE_MARK, love_places[k].rgb, 255);
    if (k == 0) { /* a bar and a disc */
        c->fill(c, x + 10, y + 10, 4, 18, 0xffffffUL);
        love_disc(c, x + 16, y + 10, 14, 0xffffffUL, 255);
    } else if (k == 1) {
        dv_icon(c, DV_ICON_HEART, x + (LOVE_MARK - size) / 2,
                y + (LOVE_MARK - size) / 2, 0xffffffUL);
    } else {
        dv_emoji_at(c, LOVE_CUP, x + (LOVE_MARK - DV_EMOJI_LARGE) / 2,
                    y + (LOVE_MARK - DV_EMOJI_LARGE) / 2, DV_EMOJI_LARGE);
    }
}

static void love_card(dv_canvas *c, const dv_ask *a, int k, int x, int y,
                      int over)
{
    const love_place *p = &love_places[k];
    int bold = c->height[DV_FONT_BOLD];
    int text = c->height[DV_FONT_TEXT];
    int button;
    dv_cell at;
    int top;
    int w;
    int n;

    dv_love_place(c, a, k, &at);
    x += at.x;
    y += at.y;
    dv_round(c, x, y, at.w, at.h, 10, 10, 10, 10, p->rgb, over ? 64 : 30);
    love_mark(c, k, x + 12, y + (at.h - LOVE_MARK) / 2);
    w = dv_text_width(c, DV_FONT_BOLD, a->open,
                      (unsigned long)strlen(a->open));
    button = w + 36;
    n = x + at.w - 12 - button;
    dv_round(c, n, y + (at.h - 32) / 2, button, 32, 16, 16, 16, 16,
             over ? love_between(p->rgb, 0UL, 1, 6) : p->rgb, 255);
    (void)dv_text(c, DV_FONT_BOLD, 0xffffffUL, n + (button - w) / 2,
                  y + (at.h - bold) / 2 + c->ascent[DV_FONT_BOLD],
                  a->open, (unsigned long)strlen(a->open));
    n -= x + 62 + 8;
    top = y + (at.h - bold - 3 - text) / 2;
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x + 62,
                      top + c->ascent[DV_FONT_BOLD], a->answer[k], n);
    top += bold + 3;
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_ACTIVE_TEXT, x + 62,
                      top + c->ascent[DV_FONT_TEXT], p->address, n);
    w = dv_text_width(c, DV_FONT_TEXT, p->address,
                      (unsigned long)strlen(p->address));
    c->fill(c, x + 62, top + c->ascent[DV_FONT_TEXT] + 2, w < n ? w : n, 1,
            DV_C_ACTIVE_TEXT);
}

void dv_love_paint(dv_canvas *c, const dv_ask *a, int x, int y, int over)
{
    int last = a->count - 1;
    dv_cell at;
    int k;

    c->fill(c, x, y + LOVE_HEAD, a->w, dv_love_h(c, a) - LOVE_HEAD, DV_C_BG);
    love_head(c, a, x, y);
    (void)dv_wrapped(c, DV_FONT_TEXT, DV_C_FG, x + LOVE_PAD,
                     y + LOVE_HEAD + 16, a->w - 2 * LOVE_PAD, a->said[0], 1,
                     1);
    for (k = 0; k < last && k < DV_LOVE_PLACES; ++k) {
        love_card(c, a, k, x, y, over == k + 1);
    }
    (void)dv_wrapped(c, DV_FONT_TEXT, DV_C_SUB, x + LOVE_PAD,
                     y + love_after_y(c, a), a->w - 2 * LOVE_PAD, a->said[1],
                     1, 1);
    dv_love_place(c, a, last, &at);
    if (over == last + 1) {
        dv_round(c, x + at.x, y + at.y, at.w, at.h, 4, 4, 4, 4, DV_C_LIT,
                 255);
    }
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + at.x + 20,
                      y + at.y + (at.h - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      a->answer[last], at.w - 36);
}
