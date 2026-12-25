/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The box that shows what is about to be sent: a picture, or a row for each
 * file, whether pictures go as photos, and the two buttons. The caption
 * between them is the composer's.
 */

#include "dv.h"

#include <stdio.h>
#include <string.h>

#define DV_SEND_ROWS 5 /* more of them scroll */
#define DV_SEND_BOX 18 /* the switch's square */
#define DV_SEND_BUTTON_H 36
#define DV_SEND_BUTTON_PAD 16

int dv_send_body(const dv_send *b)
{
    return b->rgb != 0 ? b->h : b->count * DV_SEND_ROW_H;
}

/* The switches from the top one down: which there is, its text. */
static const char *dv_send_switch(const dv_send *b, int k, int *id, int *on)
{
    if (b->compress != 0 && k-- == 0) {
        *id = DV_SEND_SWITCH;
        *on = b->on;
        return b->compress;
    }
    if (b->group != 0 && k-- == 0) {
        *id = DV_SEND_GROUP;
        *on = b->group_on;
        return b->group;
    }
    if (b->cover != 0 && k-- == 0) {
        *id = DV_SEND_COVER;
        *on = b->cover_on;
        return b->cover;
    }
    if (b->over != 0 && k-- == 0) {
        *id = DV_SEND_OVER;
        *on = b->over_on;
        return b->over;
    }
    if (b->timer != 0 && k == 0) {
        *id = DV_SEND_TIMER;
        *on = b->timer_on;
        return b->timer;
    }
    return 0;
}

int dv_send_foot(const dv_send *b)
{
    int n = (b->compress != 0) + (b->group != 0) + (b->cover != 0) +
            (b->over != 0) + (b->timer != 0);

    return n > 0 ? n * DV_SEND_SWITCH_H : 8;
}

int dv_send_top_h(const dv_send *b)
{
    int body = dv_send_body(b);
    int most = b->rgb != 0 ? DV_SEND_PREVIEW_H
                           : DV_SEND_ROWS * DV_SEND_ROW_H;

    return DV_SEND_TITLE_H + (body > most ? most : body) + dv_send_foot(b);
}

int dv_send_top_at(const dv_send *b, int w, int h, int x, int y, int scroll)
{
    int foot = h - dv_send_foot(b);
    int id = 0;
    int on;

    if (y >= foot) {
        return x >= DV_SEND_PAD && y < h &&
                       dv_send_switch(b, (y - foot) / DV_SEND_SWITCH_H, &id,
                                      &on) != 0
                   ? id
                   : 0;
    }
    if (b->rgb != 0 && b->edits && y >= DV_SEND_TITLE_H) {
        return DV_SEND_EDIT;
    }
    y -= DV_SEND_TITLE_H;
    if (b->rgb != 0 || !b->remove || y < 0 || x < w - DV_SEND_PAD - 24 ||
        x >= w - DV_SEND_PAD + 8 || (y + scroll) / DV_SEND_ROW_H >= b->count) {
        return 0;
    }
    return DV_SEND_REMOVE + (y + scroll) / DV_SEND_ROW_H;
}

void dv_send_size(char *out, unsigned long bytes)
{
    if (bytes < 1024UL) {
        sprintf(out, "%lu B", bytes);
    } else if (bytes < 1024UL * 1024UL) {
        sprintf(out, "%lu.%lu KB", bytes / 1024UL,
                bytes % 1024UL * 10UL / 1024UL);
    } else {
        sprintf(out, "%lu.%lu MB", bytes / (1024UL * 1024UL),
                bytes / 1024UL % 1024UL * 10UL / 1024UL);
    }
}

static void dv_send_row(dv_canvas *c, const dv_send_file *f, int x, int y,
                        int w, int remove)
{
    char size[32];
    int icon = dv_icon_size(DV_ICON_FILE);
    int text = x + 52;

    if (remove) {
        int cross = dv_icon_size(DV_ICON_CLOSE);

        dv_icon(c, DV_ICON_CLOSE, x + w - 10 - cross / 2,
                y + 27 - cross / 2, DV_C_SUB);
        w -= 30;
    }
    dv_round(c, x, y + 6, 42, 42, 21, 21, 21, 21, DV_C_ACTIVE, 255);
    dv_icon(c, DV_ICON_FILE, x + 21 - icon / 2, y + 27 - icon / 2, DV_C_BG);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, text,
                      y + 9 + c->ascent[DV_FONT_BOLD], f->name,
                      w - (text - x));
    dv_send_size(size, f->bytes);
    (void)dv_text(c, DV_FONT_TEXT, DV_C_SUB, text,
                  y + 28 + c->ascent[DV_FONT_TEXT], size,
                  (unsigned long)strlen(size));
}

/* A tick in its square, or the empty square. */
void dv_tick(dv_canvas *c, const char *text, int on, int x, int y, int w)
{
    int top = y + (DV_SEND_SWITCH_H - DV_SEND_BOX) / 2;
    int icon = dv_icon_size(DV_ICON_CHECK);

    dv_round(c, x, top, DV_SEND_BOX, DV_SEND_BOX, 3, 3, 3, 3,
             on ? DV_C_ACTIVE : DV_C_MUTED, 255);
    if (on) {
        dv_icon(c, DV_ICON_CHECK, x + (DV_SEND_BOX - icon) / 2,
                top + (DV_SEND_BOX - icon) / 2, DV_C_BG);
    } else {
        dv_round(c, x + 2, top + 2, DV_SEND_BOX - 4, DV_SEND_BOX - 4, 2, 2, 2,
                 2, DV_C_BG, 255);
    }
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x + DV_SEND_BOX + 12,
                      y + (DV_SEND_SWITCH_H - c->height[DV_FONT_TEXT]) / 2 +
                          c->ascent[DV_FONT_TEXT],
                      text, w - DV_SEND_BOX - 12);
}

void dv_send_top_paint(dv_canvas *c, const dv_send *b, int x, int y, int w,
                       int h, int scroll)
{
    int inner = w - 2 * DV_SEND_PAD;
    int foot = dv_send_foot(b);
    const char *text;
    int id;
    int on;
    int room = h - DV_SEND_TITLE_H - foot;
    int k;

    c->fill(c, x, y, w, h, DV_C_BG);
    if (b->rgb != 0) {
        c->rgb(c, x + (w - b->w) / 2,
               y + DV_SEND_TITLE_H +
                   (room > b->h ? (room - b->h) / 2 : -scroll),
               b->w, b->h, b->rgb, b->w * 3);
        if (b->edits && b->w >= 48 && b->h >= 48) {
            int icon = dv_icon_size(DV_ICON_EDIT);
            int bx = x + (w + b->w) / 2 - 40;
            int by = y + DV_SEND_TITLE_H + 8 +
                     (room > b->h ? (room - b->h) / 2 : -scroll);

            dv_round(c, bx, by, 32, 32, 16, 16, 16, 16, 0x000000UL, 100);
            dv_icon(c, DV_ICON_EDIT, bx + 16 - icon / 2, by + 16 - icon / 2,
                    0xffffffUL);
        }
    } else {
        for (k = 0; k < b->count; ++k) {
            int top = y + DV_SEND_TITLE_H + k * DV_SEND_ROW_H - scroll;

            if (dv_seen(c, x, top, w, DV_SEND_ROW_H)) {
                dv_send_row(c, &b->file[k], x + DV_SEND_PAD, top, inner,
                            b->remove);
            }
        }
    }
    /* they scroll under the title and the switch */
    c->fill(c, x, y, w, DV_SEND_TITLE_H, DV_C_BG);
    c->fill(c, x, y + h - foot, w, foot, DV_C_BG);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x + DV_SEND_PAD,
                      y + (DV_SEND_TITLE_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      b->title, inner);
    for (k = 0; (text = dv_send_switch(b, k, &id, &on)) != 0; ++k) {
        dv_tick(c, text, on, x + DV_SEND_PAD,
                y + h - foot + k * DV_SEND_SWITCH_H, inner);
    }
}

static int dv_send_button_w(dv_canvas *c, const char *text)
{
    return dv_text_width(c, DV_FONT_BOLD, text,
                         (unsigned long)strlen(text)) +
           2 * DV_SEND_BUTTON_PAD;
}

int dv_send_buttons_at(dv_canvas *c, const dv_send *b, int w, int x, int y)
{
    int go = w - 10 - dv_send_button_w(c, b->go);
    int cancel = go - 8 - dv_send_button_w(c, b->cancel);

    if (y < 0 || y >= DV_SEND_BUTTONS_H || x < cancel || x >= w - 10) {
        return 0;
    }
    return x >= go ? DV_SEND_GO : x < go - 8 ? DV_SEND_CANCEL : 0;
}

void dv_send_buttons_paint(dv_canvas *c, const dv_send *b, int x, int y,
                           int w, int over)
{
    int k;
    int right = x + w - 10;

    c->fill(c, x, y, w, DV_SEND_BUTTONS_H, DV_C_BG);
    y += (DV_SEND_BUTTONS_H - DV_SEND_BUTTON_H) / 2;
    for (k = DV_SEND_GO; k >= DV_SEND_CANCEL; --k) {
        const char *text = k == DV_SEND_GO ? b->go : b->cancel;
        int bw = dv_send_button_w(c, text);

        right -= bw;
        if (over == k) {
            dv_round(c, right, y, bw, DV_SEND_BUTTON_H, 4, 4, 4, 4,
                     DV_C_LIT, 255);
        }
        (void)dv_text(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT,
                      right + DV_SEND_BUTTON_PAD,
                      y + (DV_SEND_BUTTON_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      text, (unsigned long)strlen(text));
        right -= 8;
    }
}
