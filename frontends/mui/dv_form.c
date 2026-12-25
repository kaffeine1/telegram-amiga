/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A box with fields to fill: what is over the fields (its name, a line that
 * explains) and what is under them (something with a menu, switches, what
 * is wrong, the two buttons). The fields between them are the toolkit's own.
 */

#include "dv.h"

#include <string.h>

#define DV_FORM_NOTE_GAP 10
#define DV_FORM_BAD_H 24
#define DV_FORM_RING 20
#define DV_FORM_ROW_TALL 48
#define DV_FORM_CREDIT_H 26
#define DV_FORM_ROW_TEXT (DV_SEND_PAD + 36)

int dv_form_top_h(dv_canvas *c, const dv_form *f, int w)
{
    int lines = f->note == 0 || f->note[0] == '\0'
                    ? 0
                    : dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0,
                               w - 2 * DV_SEND_PAD, f->note, 0, 0);

    return DV_SEND_TITLE_H +
           (lines > 0 ? lines * (c->height[DV_FONT_TEXT] + 3) +
                            DV_FORM_NOTE_GAP
                      : 0);
}

void dv_form_top_paint(dv_canvas *c, const dv_form *f, int x, int y, int w,
                       int h)
{
    c->fill(c, x, y, w, h, DV_C_BG);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x + DV_SEND_PAD,
                      y + (DV_SEND_TITLE_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      f->title, w - 2 * DV_SEND_PAD);
    if (f->note != 0) {
        (void)dv_wrapped(c, DV_FONT_TEXT, DV_C_SUB, x + DV_SEND_PAD,
                       y + DV_SEND_TITLE_H, w - 2 * DV_SEND_PAD, f->note, 0,
                       1);
    }
}

static int dv_form_pick_h(const dv_form *f)
{
    return f->pick != 0 ? DV_SEND_SWITCH_H : 0;
}

static int dv_form_rows_h(const dv_form *f)
{
    return f->rows * DV_FORM_ROW_TALL +
           (f->rows > 0 && f->credit != 0 ? DV_FORM_CREDIT_H : 0);
}

int dv_form_foot_h(const dv_form *f)
{
    return 8 + dv_form_rows_h(f) + dv_form_pick_h(f) +
           f->checks * DV_SEND_SWITCH_H + DV_FORM_BAD_H + DV_SEND_BUTTONS_H;
}

static void dv_form_buttons(const dv_form *f, dv_send *b)
{
    memset(b, 0, sizeof(*b));
    b->cancel = f->cancel;
    b->go = f->go;
}

int dv_form_foot_at(dv_canvas *c, const dv_form *f, int w, int x, int y)
{
    dv_send b;
    int rows = dv_form_rows_h(f);
    int top = 8 + dv_form_pick_h(f);
    int k;

    if (y >= 8 && y < 8 + rows) {
        k = (y - 8) / DV_FORM_ROW_TALL;
        if (k < f->rows) {
            return DV_FORM_ROW + k;
        }
        return x >= DV_SEND_PAD &&
                       x < DV_SEND_PAD +
                               c->width(c, DV_FONT_TEXT, f->credit,
                                        (unsigned long)strlen(f->credit))
                   ? DV_FORM_CREDIT
                   : 0;
    }
    y -= y >= 8 ? rows : 0;
    k = y >= top ? (y - top) / DV_SEND_SWITCH_H : -1;

    if (y >= 8 && y < top) {
        return x >= DV_SEND_PAD && x < w - DV_SEND_PAD ? DV_FORM_PICK : 0;
    }
    if (k >= 0 && k < f->checks) {
        return x >= DV_SEND_PAD && x < w - DV_SEND_PAD ? DV_FORM_CHECK + k
                                                       : 0;
    }
    dv_form_buttons(f, &b);
    return dv_send_buttons_at(
        c, &b, w, x, y - (dv_form_foot_h(f) - rows - DV_SEND_BUTTONS_H));
}

/* What is chosen, at the right in blue; the words before it give way. */
static void dv_form_pick_paint(dv_canvas *c, const dv_form *f, int x, int y,
                               int w)
{
    const char *picked = f->picked != 0 ? f->picked : "";
    int wide =
        c->width(c, DV_FONT_TEXT, picked, (unsigned long)strlen(picked));
    int most = w * 3 / 5;

    wide = wide > most ? most : wide;
    y += (DV_SEND_SWITCH_H - c->height[DV_FONT_TEXT]) / 2 +
         c->ascent[DV_FONT_TEXT];
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x, y, f->pick,
                      w - wide - 12);
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_ACTIVE_TEXT, x + w - wide, y,
                      picked, wide);
}

static void dv_form_rows_paint(dv_canvas *c, const dv_form *f, int x, int y,
                               int w, int over)
{
    int name = (DV_FORM_ROW_TALL - c->height[DV_FONT_BOLD] -
                c->height[DV_FONT_TEXT] - 3) / 2;
    int k;

    for (k = 0; k < f->rows; ++k, y += DV_FORM_ROW_TALL) {
        int alone = f->under[k] == 0 || f->under[k][0] == '\0';

        if (over == DV_FORM_ROW + k) {
            c->fill(c, x, y, w, DV_FORM_ROW_TALL, DV_C_OVER);
        }
        dv_icon(c, DV_ICON_PLACE, x + DV_SEND_PAD - 2,
                y + (DV_FORM_ROW_TALL - 24) / 2, DV_C_ACTIVE_TEXT);
        (void)dv_text_cut(
            c, DV_FONT_BOLD, DV_C_BOLD, x + DV_FORM_ROW_TEXT,
            y + (alone ? (DV_FORM_ROW_TALL - c->height[DV_FONT_BOLD]) / 2
                       : name) + c->ascent[DV_FONT_BOLD],
            f->row[k], w - DV_FORM_ROW_TEXT - DV_SEND_PAD);
        if (!alone) {
            (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB,
                              x + DV_FORM_ROW_TEXT,
                              y + name + c->height[DV_FONT_BOLD] + 3 +
                                  c->ascent[DV_FONT_TEXT],
                              f->under[k],
                              w - DV_FORM_ROW_TEXT - DV_SEND_PAD);
        }
    }
    if (f->rows > 0 && f->credit != 0) {
        (void)dv_text_cut(c, DV_FONT_TEXT,
                          over == DV_FORM_CREDIT ? DV_C_ACTIVE_TEXT
                                                 : DV_C_SUB,
                          x + DV_SEND_PAD,
                          y + (DV_FORM_CREDIT_H -
                               c->height[DV_FONT_TEXT]) / 2 +
                              c->ascent[DV_FONT_TEXT],
                          f->credit, w - 2 * DV_SEND_PAD);
    }
}

void dv_form_foot_paint(dv_canvas *c, const dv_form *f, int x, int y, int w,
                        int over)
{
    dv_send b;
    int k;

    c->fill(c, x, y, w, dv_form_foot_h(f), DV_C_BG);
    y += 8;
    dv_form_rows_paint(c, f, x, y, w, over);
    y += dv_form_rows_h(f);
    if (f->pick != 0) {
        dv_form_pick_paint(c, f, x + DV_SEND_PAD, y, w - 2 * DV_SEND_PAD);
        y += DV_SEND_SWITCH_H;
    }
    for (k = 0; k < f->checks; ++k, y += DV_SEND_SWITCH_H) {
        dv_tick(c, f->check[k], f->on[k], x + DV_SEND_PAD, y,
                  w - 2 * DV_SEND_PAD);
    }
    if (f->bad != 0) {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_DRAFT, x + DV_SEND_PAD,
                          y + (DV_FORM_BAD_H - c->height[DV_FONT_TEXT]) / 2 +
                              c->ascent[DV_FONT_TEXT],
                          f->bad, w - 2 * DV_SEND_PAD);
    }
    dv_form_buttons(f, &b);
    dv_send_buttons_paint(c, &b, x, y + DV_FORM_BAD_H, w, over);
}

void dv_form_ring(dv_canvas *c, int on, int x, int y, int w, int h)
{
    int r = DV_FORM_RING / 2;

    c->fill(c, x, y, w, h, DV_C_BG);
    y += (h - DV_FORM_RING) / 2;
    dv_round(c, x, y, DV_FORM_RING, DV_FORM_RING, r, r, r, r,
             on ? DV_C_ACTIVE : DV_C_MUTED, 255);
    dv_round(c, x + 2, y + 2, DV_FORM_RING - 4, DV_FORM_RING - 4, r - 2,
             r - 2, r - 2, r - 2, DV_C_BG, 255);
    if (on) {
        dv_round(c, x + 5, y + 5, DV_FORM_RING - 10, DV_FORM_RING - 10, r - 5,
                 r - 5, r - 5, r - 5, DV_C_ACTIVE, 255);
    }
}
