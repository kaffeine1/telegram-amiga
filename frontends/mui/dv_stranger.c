/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The strip and the card of a chat with somebody not known (stranger.h).
 */

#include "stranger.h"

#include "tg_locale.h"
#include "tg_strings.h"

#include <string.h>

/* ---- The strip ---- */

#define DV_ASKS_SKIP 10 /* a button's words from its sides */
#define DV_ASKS_NOTE 8  /* and the note's from top and foot */

static int dv_asks_note_h(dv_canvas *c, const dv_asks *s, int w)
{
    return s->note[0] == '\0'
               ? 0
               : dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, w - 2 * DV_ASKS_SKIP,
                            s->note, 0, 0) *
                         (c->height[DV_FONT_TEXT] + 3) +
                     2 * DV_ASKS_NOTE;
}

int dv_asks_h(dv_canvas *c, const dv_asks *s, int w)
{
    return dv_asks_note_h(c, s, w) + DV_BAR_H;
}

static int dv_asks_wants(dv_canvas *c, const char *text)
{
    return dv_text_width(c, DV_FONT_BOLD, text, (unsigned long)strlen(text)) +
           2 * DV_ASKS_SKIP;
}

/* Where the second of two buttons begins: at the middle, unless one of them
   needs more; the cross is over the second. */
static int dv_asks_split(dv_canvas *c, const dv_asks *s, int w)
{
    int room = w - DV_BAR_CROSS_W;
    int left;
    int right;

    if (s->count < 2) {
        return w;
    }
    left = dv_asks_wants(c, s->text[0]);
    right = dv_asks_wants(c, s->text[1]);
    if (left <= w / 2 && right + 2 * DV_BAR_CROSS_W <= w - w / 2) {
        return w / 2;
    }
    return left + right <= room ? left + (room - left - right) / 2
                                : room * left / (left + right);
}

int dv_asks_at(dv_canvas *c, const dv_asks *s, int w, int x, int y)
{
    if (x < 0 || x >= w || y < dv_asks_note_h(c, s, w) || s->count == 0) {
        return 0;
    }
    if (x >= w - DV_BAR_CROSS_W) {
        return STRANGER_CROSS;
    }
    return s->what[x >= dv_asks_split(c, s, w)];
}

static void dv_asks_button(dv_canvas *c, const dv_asks *s, int k, int x,
                            int y, int w, int over)
{
    int red = s->what[k] == STRANGER_BLOCK || s->what[k] == STRANGER_LEAVE;
    int last = k == s->count - 1; /* the cross stands on it */
    int tw = dv_asks_wants(c, s->text[k]) - 2 * DV_ASKS_SKIP;
    int room = w - 2 * DV_ASKS_SKIP;
    int at;

    if (over == s->what[k]) {
        c->fill(c, x, y, w, DV_BAR_H - 1, DV_C_OVER);
    }
    if (last && tw > room - 2 * DV_BAR_CROSS_W) {
        room -= DV_BAR_CROSS_W; /* beside it, no more in the middle */
    }
    tw = tw > room ? room : tw;
    at = x + DV_ASKS_SKIP + (room - tw) / 2;
    (void)dv_text_cut(c, DV_FONT_BOLD, red ? DV_C_DRAFT : DV_C_ACTIVE_TEXT,
                      at,
                      y + (DV_BAR_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      s->text[k], tw);
}

void dv_asks_paint(dv_canvas *c, const dv_asks *s, int x, int y, int w,
                    int over)
{
    int cross = dv_icon_size(DV_ICON_CLOSE);
    int note = dv_asks_note_h(c, s, w);
    int split = dv_asks_split(c, s, w);

    c->fill(c, x, y, w, note + DV_BAR_H, DV_C_BG);
    if (note > 0) {
        (void)dv_wrapped(c, DV_FONT_TEXT, DV_C_SUB, x + DV_ASKS_SKIP,
                         y + DV_ASKS_NOTE, w - 2 * DV_ASKS_SKIP, s->note, 1,
                         1);
        c->fill(c, x, y + note - 1, w, 1, DV_C_LINE);
        y += note;
    }
    if (s->count > 0) {
        dv_asks_button(c, s, 0, x, y, split, over);
    }
    if (s->count > 1) {
        dv_asks_button(c, s, 1, x + split, y, w - split, over);
    }
    c->fill(c, x, y + DV_BAR_H - 1, w, 1, DV_C_LINE);
    dv_icon(c, DV_ICON_CLOSE, x + w - DV_BAR_CROSS_W / 2 - cross / 2,
            y + (DV_BAR_H - cross) / 2,
            over == STRANGER_CROSS ? DV_C_FG : DV_C_ICON);
}

/* ---- The card ---- */

#define DV_STRANGER_PAD 14
#define DV_STRANGER_MIN 220
#define DV_STRANGER_TOP 10 /* over the card, and between it and the pills */
#define DV_STRANGER_FADED 0xdfe6dfUL
#define DV_STRANGER_LINE (c->height[DV_FONT_TEXT] + 5)

static int dv_stranger_wide(dv_canvas *c, int font, const char *text)
{
    return dv_text_width(c, font, text, (unsigned long)strlen(text));
}

/* Its two columns, and how wide it is. */
static int dv_stranger_columns(dv_canvas *c, const dv_stranger *s, int w,
                               int *labels)
{
    int values = 0;
    int wide;
    int k;

    *labels = 0;
    for (k = 0; k < s->rows; ++k) {
        int n = dv_stranger_wide(c, DV_FONT_TEXT, s->label[k]);

        *labels = n > *labels ? n : *labels;
        n = dv_stranger_wide(c, DV_FONT_BOLD, s->value[k]);
        values = n > values ? n : values;
    }
    wide = *labels + 10 + values;
    k = dv_stranger_wide(c, DV_FONT_BOLD, s->name);
    wide = k > wide ? k : wide;
    k = dv_stranger_wide(c, DV_FONT_TEXT, TG_STR(MSG_X_NOT_OFFICIAL)) + 26;
    wide = k > wide && !s->official ? k : wide;
    wide += 2 * DV_STRANGER_PAD;
    wide = wide < DV_STRANGER_MIN ? DV_STRANGER_MIN : wide;
    return wide > w - 20 ? w - 20 : wide;
}

/* Where its rows begin, from its top. */
static int dv_stranger_rows_y(dv_canvas *c)
{
    return DV_STRANGER_TOP + DV_STRANGER_PAD + 2 * DV_STRANGER_LINE + 8;
}

static int dv_stranger_box_h(dv_canvas *c, const dv_stranger *s)
{
    return dv_stranger_rows_y(c) - DV_STRANGER_TOP +
           s->rows * DV_STRANGER_LINE +
           (s->official ? 0 : 8 + DV_STRANGER_LINE) + DV_STRANGER_PAD - 4;
}

int dv_stranger_h(dv_canvas *c, const dv_stranger *s, int w)
{
    int h = DV_STRANGER_TOP + dv_stranger_box_h(c, s);
    int k;

    (void)w;
    for (k = 0; k < 2; ++k) {
        h += s->news[k][0] != '\0' ? DV_STRANGER_TOP +
                                         c->height[DV_FONT_BOLD] + 7
                                   : 0;
    }
    return h;
}

static void dv_stranger_middle(dv_canvas *c, int font, unsigned long rgb,
                               const char *text, int x, int y, int w)
{
    int tw = dv_stranger_wide(c, font, text);

    tw = tw > w ? w : tw;
    (void)dv_text_cut(c, font, rgb, x + (w - tw) / 2, y + c->ascent[font],
                      text, tw);
}

void dv_stranger_paint(dv_canvas *c, const dv_stranger *s, int x, int y,
                       int w)
{
    int labels;
    int wide = dv_stranger_columns(c, s, w, &labels);
    int high = dv_stranger_box_h(c, s);
    int left = x + (w - wide) / 2;
    int at = y + DV_STRANGER_TOP + DV_STRANGER_PAD - 2;
    int k;

    dv_round(c, left, y + DV_STRANGER_TOP, wide, high, 16, 16, 16, 16,
             DV_C_SERVICE, DV_A_SERVICE);
    dv_stranger_middle(c, DV_FONT_BOLD, 0xffffffUL, s->name,
                       left + DV_STRANGER_PAD, at,
                       wide - 2 * DV_STRANGER_PAD);
    dv_stranger_middle(c, DV_FONT_TEXT, DV_STRANGER_FADED,
                       TG_STR(MSG_X_NOT_CONTACT), left + DV_STRANGER_PAD,
                       at + DV_STRANGER_LINE, wide - 2 * DV_STRANGER_PAD);
    at = y + dv_stranger_rows_y(c);
    for (k = 0; k < s->rows; ++k) {
        int lw = dv_stranger_wide(c, DV_FONT_TEXT, s->label[k]);
        int right = left + DV_STRANGER_PAD + labels;

        (void)dv_text_cut(c, DV_FONT_TEXT, DV_STRANGER_FADED, right - lw,
                          at + c->ascent[DV_FONT_TEXT], s->label[k], lw);
        (void)dv_text_cut(c, DV_FONT_BOLD, 0xffffffUL, right + 10,
                          at + c->ascent[DV_FONT_BOLD], s->value[k],
                          left + wide - 6 - right - 10);
        if (k == s->groups) {
            int size = dv_icon_size(DV_ICON_RIGHT);

            lw = dv_stranger_wide(c, DV_FONT_BOLD, s->value[k]);
            dv_icon(c, DV_ICON_RIGHT, right + 12 + lw,
                    at + (c->height[DV_FONT_BOLD] - size) / 2, 0xffffffUL);
        }
        at += DV_STRANGER_LINE;
    }
    if (!s->official) {
        dv_stranger_middle(c, DV_FONT_TEXT, DV_STRANGER_FADED,
                           TG_STR(MSG_X_NOT_OFFICIAL),
                           left + DV_STRANGER_PAD, at + 8,
                           wide - 2 * DV_STRANGER_PAD);
    }
    at = y + DV_STRANGER_TOP + high;
    for (k = 0; k < 2; ++k) {
        int tall = c->height[DV_FONT_BOLD] + 7;
        int tw = dv_stranger_wide(c, DV_FONT_BOLD, s->news[k]) + 24;

        if (s->news[k][0] == '\0') {
            continue;
        }
        tw = tw > w - 20 ? w - 20 : tw;
        at += DV_STRANGER_TOP;
        dv_round(c, x + (w - tw) / 2, at, tw, tall, tall / 2, tall / 2,
                 tall / 2, tall / 2, DV_C_SERVICE, DV_A_SERVICE);
        dv_stranger_middle(c, DV_FONT_BOLD, 0xffffffUL, s->news[k],
                           x + (w - tw) / 2 + 12, at + 3, tw - 24);
        at += tall;
    }
}

int dv_stranger_at(dv_canvas *c, const dv_stranger *s, int w, int x, int y)
{
    int labels;
    int wide = dv_stranger_columns(c, s, w, &labels);

    y -= dv_stranger_rows_y(c);
    x -= (w - wide) / 2;
    return s->groups >= 0 && x >= 0 && x < wide && y >= 0 &&
           y / DV_STRANGER_LINE == s->groups;
}
