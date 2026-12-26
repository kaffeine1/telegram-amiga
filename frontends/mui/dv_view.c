/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A photo alone on the whole screen: who sent it and when, its words, the
 * rest of its album, and what can be done with it.
 */

#include "dv.h"
#include "dv_pictures.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DV_VIEW_BG 0x222222UL
#define DV_VIEW_NAV 48      /* its circle */
#define DV_VIEW_CELL 46     /* the cross, and the buttons at the bottom */
#define DV_VIEW_STRIP 80    /* the album's pictures: how tall, how wide */
#define DV_VIEW_THUMB_W 56
#define DV_VIEW_SKIP 5
#define DV_VIEW_SKIP_AT 12  /* beside the one that is shown */
#define DV_VIEW_AWAY 8      /* the strip from the screen's edge */
#define DV_VIEW_WORDS_W 600
#define DV_VIEW_RING 64

static int dv_view_strip(const dv_view *v)
{
    return v->parts > 1 ? DV_VIEW_STRIP + 2 * DV_VIEW_AWAY : 0;
}

/* The size of the whole picture as it is shown. */
static void dv_view_size(const dv_view *v, int w, int h, int *tw, int *th)
{
    int room = h - dv_view_strip(v);
    int most = v->natural_w > 0 && v->natural_h > 0;
    int fits = most && v->natural_w <= w && v->natural_h <= room;

    *tw = most ? v->natural_w : 0;
    *th = most ? v->natural_h : 0;
    if (!most) {
        return;
    }
    if (v->zoom > 0) { /* its own size, then twice that... */
        *tw *= v->zoom + (fits ? 1 : 0);
        *th *= v->zoom + (fits ? 1 : 0);
    } else if (!fits) {
        double by_w = (double)w / (double)v->natural_w;
        double by_h = (double)room / (double)v->natural_h;
        double by = by_w < by_h ? by_w : by_h;

        *tw = (int)((double)v->natural_w * by + 0.5);
        *th = (int)((double)v->natural_h * by + 0.5);
        *tw = *tw < 1 ? 1 : *tw;
        *th = *th < 1 ? 1 : *th;
    }
}

static int dv_view_keep(int pan, int size, int room)
{
    int most = size > room ? (size - room + 1) / 2 : 0;

    return pan > most ? most : pan < -most ? -most : pan;
}

/* Where everything is on a screen w x h. */
static void dv_view_place(dv_view *v, int w, int h, int *tw, int *th,
                          int *from_x, int *from_y)
{
    int room = v->zoom > 0 ? h : h - dv_view_strip(v);
    int x;
    int y;
    int k;

    dv_view_size(v, w, h, tw, th);
    v->pan_x = dv_view_keep(v->pan_x, *tw, w);
    v->pan_y = dv_view_keep(v->pan_y, *th, room);
    x = (w - *tw) / 2 - v->pan_x;
    y = (room - *th) / 2 - v->pan_y;
    *from_x = x < 0 ? -x : 0;
    *from_y = y < 0 ? -y : 0;
    v->at.x = x < 0 ? 0 : x;
    v->at.y = y < 0 ? 0 : y;
    v->at.w = *tw - *from_x > w - v->at.x ? w - v->at.x : *tw - *from_x;
    v->at.h = *th - *from_y > room - v->at.y ? room - v->at.y
                                             : *th - *from_y;
    x = 0;
    for (k = 0; k < v->parts; ++k) {
        int here = k == v->part_at;

        x += k == 0 ? 0
             : here || k - 1 == v->part_at ? DV_VIEW_SKIP_AT
                                           : DV_VIEW_SKIP;
        v->cell[k].x = x;
        v->cell[k].y = h - DV_VIEW_AWAY - DV_VIEW_STRIP;
        v->cell[k].w = here ? DV_VIEW_STRIP : DV_VIEW_THUMB_W;
        v->cell[k].h = DV_VIEW_STRIP;
        x += v->cell[k].w;
    }
    for (k = 0; k < v->parts; ++k) {
        v->cell[k].x += (w - x) / 2;
    }
}

/* The part of the picture that shows, at the size it shows at: made once,
   until something about it changes. */
static const unsigned char *dv_view_shown(dv_view *v, int tw, int th,
                                          int from_x, int from_y)
{
    int key[10];

    if (v->rgb == 0 || v->at.w <= 0 || v->at.h <= 0) {
        return 0;
    }
    key[0] = v->serial;
    key[1] = tw;
    key[2] = th;
    key[3] = from_x;
    key[4] = from_y;
    key[5] = v->at.w;
    key[6] = v->at.h;
    key[7] = v->rough;
    key[8] = v->rgb_w;
    key[9] = v->rgb_h;
    if (v->shown != 0 && memcmp(key, v->shown_key, sizeof(key)) == 0) {
        return v->shown;
    }
    free(v->shown);
    v->shown = (unsigned char *)malloc((size_t)v->at.w * (size_t)v->at.h *
                                       3U);
    if (v->shown == 0) {
        return 0;
    }
    memcpy(v->shown_key, key, sizeof(key));
    if (tw < v->rgb_w && th < v->rgb_h && tw == v->at.w && th == v->at.h &&
        dv_picture_shrink(v->shown, v->rgb, v->rgb_w, v->rgb_h, tw, th) ==
            0) {
        return v->shown;
    }
    dv_picture_part(v->shown, v->at.w, v->at.h, v->rgb, v->rgb_w, v->rgb_h,
                    tw, th, from_x, from_y, !v->rough);
    return v->shown;
}

static void dv_view_button(dv_canvas *c, int icon, int x, int y, int size,
                           int over)
{
    int is = dv_icon_size(icon);

    dv_round(c, x, y, size, size, size / 2, size / 2, size / 2, size / 2,
             0x000000UL, over ? 150 : 90);
    dv_icon(c, icon, x + (size - is) / 2, y + (size - is) / 2,
            over ? 0xffffffUL : 0xc8c8c8UL);
}

/* Its buttons, from the right: at the foot, and at the top beside the
   cross. */
static const struct dv_view_does {
    int what;
    int icon;
    int top;
    int place;
} dv_view_does[] = {{DV_VIEW_FORWARD, DV_ICON_FORWARD, 0, 0},
                    {DV_VIEW_SAVE, DV_ICON_SAVE, 0, 1},
                    {DV_VIEW_TURN, DV_ICON_TURN, 0, 2},
                    {DV_VIEW_CLOSE, DV_ICON_CLOSE, 1, 0},
                    {DV_VIEW_GO, DV_ICON_CHATS, 1, 1},
                    {DV_VIEW_COPY, DV_ICON_COPY, 1, 2},
                    {DV_VIEW_DELETE, DV_ICON_DELETE, 1, 3}};
#define DV_VIEW_DOES (int)(sizeof(dv_view_does) / sizeof(dv_view_does[0]))

/* Where one of them is on a screen w x h; 0 = it is not there. */
static int dv_view_button_at(const dv_view *v, int k, int w, int h, int *x,
                             int *y)
{
    const struct dv_view_does *d = &dv_view_does[k];
    int place = d->place;

    if ((v->film && (d->what == DV_VIEW_TURN || d->what == DV_VIEW_COPY)) ||
        (v->once && (d->what == DV_VIEW_FORWARD || d->what == DV_VIEW_SAVE ||
                     d->what == DV_VIEW_COPY)) ||
        (d->what == DV_VIEW_DELETE && !v->mine)) {
        return 0;
    }
    if (v->plain && (d->what == DV_VIEW_FORWARD || d->what == DV_VIEW_GO)) {
        return 0; /* no message has it */
    }
    if ((d->what == DV_VIEW_DELETE && v->film) ||
        (v->plain && place > (d->top ? 1 : 0))) {
        --place;
    }
    *x = w - (place + 1) * DV_VIEW_CELL - 6 - (place > 0 ? 8 * d->top : 0);
    *y = d->top ? 8 : h - DV_VIEW_CELL - 4;
    return 1;
}

/* The sizes it comes in, at the top on the left: a frame for each, larger
   and larger, and full for the one shown. One size is no choice. */
static int dv_view_sizes(const dv_view *v)
{
    return v->film || v->sizes < 2 ? 0 : v->sizes;
}

static void dv_view_frame(dv_canvas *c, const dv_view *v, int k, int x, int y,
                          int over)
{
    int size = DV_VIEW_CELL - 4;
    int fw = 24 - 5 * (v->sizes - 1 - k);
    int fh = fw * 3 / 4;
    int here = k == v->size_at;
    unsigned long ink = here || over ? 0xffffffUL : 0xc8c8c8UL;

    dv_round(c, x, y, size, size, size / 2, size / 2, size / 2, size / 2,
             0x000000UL, over ? 150 : 90);
    x += (size - fw) / 2;
    y += (size - fh) / 2;
    if (here) {
        c->fill(c, x, y, fw, fh, ink);
        return;
    }
    c->fill(c, x, y, fw, 2, ink);
    c->fill(c, x, y + fh - 2, fw, 2, ink);
    c->fill(c, x, y + 2, 2, fh - 4, ink);
    c->fill(c, x + fw - 2, y + 2, 2, fh - 4, ink);
}

/* Its words, over the photo's lower edge; a long text is cut. */
static void dv_view_words(dv_canvas *c, const dv_view *v, int x, int y, int w,
                          int h)
{
    static char text[TG_GUI_MSG_TEXT_MAX + 4];
    unsigned long len = (unsigned long)strlen(v->caption);
    int most = w - 2 * DV_VIEW_NAV_W - 24;
    int bottom = h - (v->parts > 1 ? dv_view_strip(v) : DV_VIEW_CELL) - 10;
    int tw;
    int th;

    most = most > DV_VIEW_WORDS_W ? DV_VIEW_WORDS_W : most;
    if (len == 0UL || most < 60) {
        return;
    }
    strcpy(text, v->caption);
    while ((th = dv_text_block(c, 0xffffffUL, 0x8ed0ffUL, 0, 0, most, text,
                               0)) > h / 3 &&
           len > 16UL) {
        unsigned long cut = 0UL;

        while (cut < len - len / 8UL - 1UL) { /* never half an emoji */
            cut += tg_gui_text_unit_len(text, len, cut);
        }
        len = cut < len ? cut : len - 1UL;
        strcpy(text + len, "...");
    }
    tw = dv_text_block_width(c, most, text) + 2;
    tw = tw > most ? most : tw;
    dv_round(c, x + (w - tw) / 2 - 12, y + bottom - th - 14, tw + 24, th + 14,
             8, 8, 8, 8, 0x111111UL, 170);
    (void)dv_text_block(c, 0xffffffUL, 0x8ed0ffUL, x + (w - tw) / 2,
                        y + bottom - th - 7, tw, text, 1);
}

void dv_view_nav(dv_canvas *c, int next, int x, int y, int w, int h, int over)
{
    dv_view_button(c, next ? DV_ICON_RIGHT : DV_ICON_LEFT,
                   next ? x + w - (DV_VIEW_NAV_W + DV_VIEW_NAV) / 2
                        : x + (DV_VIEW_NAV_W - DV_VIEW_NAV) / 2,
                   y + (h - DV_VIEW_NAV) / 2, DV_VIEW_NAV, over);
}

void dv_view_paint(dv_canvas *c, dv_view *v, const tg_gui_state *state, int x,
                   int y, int w, int h, int over)
{
    const unsigned char *shown;
    int tw;
    int th;
    int from_x;
    int from_y;
    int base = y + h - 26 + c->ascent[DV_FONT_TEXT] / 2;
    int k;

    dv_view_place(v, w, h, &tw, &th, &from_x, &from_y);
    c->fill(c, x, y, w, h, DV_VIEW_BG);
    shown = dv_view_shown(v, tw, th, from_x, from_y);
    if (shown != 0) {
        c->rgb(c, x + v->at.x, y + v->at.y, v->at.w, v->at.h, shown,
               v->at.w * 3);
    } else if (v->at.w > 0 && v->at.h > 0) {
        c->fill(c, x + v->at.x, y + v->at.y, v->at.w, v->at.h, 0x2c2c2cUL);
    }
    if (v->percent >= 0 || v->film) {
        int far = v->film ? v->film_percent : v->percent;
        int cx = x + (w - DV_VIEW_RING) / 2;
        int cy = y + (h - dv_view_strip(v) - DV_VIEW_RING) / 2;

        dv_round(c, cx, cy, DV_VIEW_RING, DV_VIEW_RING, DV_VIEW_RING / 2,
                 DV_VIEW_RING / 2, DV_VIEW_RING / 2, DV_VIEW_RING / 2,
                 0x000000UL, 110);
        if (far >= 0) {
            dv_arc(c, cx, cy, DV_VIEW_RING, far, 0xffffffUL);
        }
        if (v->film) {
            int icon = far >= 0 ? DV_ICON_CLOSE : DV_ICON_PLAY;
            int is = dv_icon_size(icon);

            dv_icon(c, icon, cx + (DV_VIEW_RING - is) / 2,
                    cy + (DV_VIEW_RING - is) / 2, 0xffffffUL);
        }
    }
    if (v->at.y + v->at.h > h - DV_VIEW_CELL) { /* the words stay legible */
        for (k = 0; k < 12; ++k) {
            dv_blend(c, x, y + h - 72 + k * 6, w, 6, 0x000000UL, 10 * (k + 1));
        }
    }
    for (k = 0; k < v->parts; ++k) {
        const dv_cell *b = &v->cell[k];
        const unsigned char *rgb =
            v->part[k] < state->message_count && c->photo != 0
                ? c->photo(c, &state->messages[v->part[k]], b->w, b->h)
                : 0;

        if (rgb != 0) {
            c->rgb(c, x + b->x, y + b->y, b->w, b->h, rgb, b->w * 3);
        } else {
            c->fill(c, x + b->x, y + b->y, b->w, b->h, 0x3a3a3aUL);
        }
        if (k != v->part_at && over != DV_VIEW_PART + k) {
            dv_blend(c, x + b->x, y + b->y, b->w, b->h, DV_VIEW_BG, 120);
        }
    }
    dv_view_words(c, v, x, y, w, h);
    k = w - 4 * DV_VIEW_CELL - 24; /* the room for the name and the date */
    if (v->parts > 1 && v->cell[0].x - 28 < k) {
        k = v->cell[0].x - 28;
    }
    if (k > 60) {
        int nw = dv_text_width(c, DV_FONT_BOLD, v->name,
                               (unsigned long)strlen(v->name));
        int dw = dv_text_width(c, DV_FONT_TEXT, v->when,
                               (unsigned long)strlen(v->when));

        if (nw + 10 + dw <= k) {
            (void)dv_text(c, DV_FONT_TEXT, 0xc0c0c0UL, x + 14 + nw + 10, base,
                          v->when, (unsigned long)strlen(v->when));
        } else { /* one over the other */
            (void)dv_text_cut(c, DV_FONT_TEXT, 0xc0c0c0UL, x + 14, base,
                              v->when, k);
            base -= c->height[DV_FONT_TEXT] + 2;
        }
        (void)dv_text_cut(c, DV_FONT_BOLD, 0xffffffUL, x + 14, base, v->name,
                          k);
    }
    for (k = 0; k < DV_VIEW_DOES; ++k) {
        if (dv_view_button_at(v, k, w, h, &tw, &th)) {
            dv_view_button(c, dv_view_does[k].icon, x + tw, y + th,
                           DV_VIEW_CELL - 4, over == dv_view_does[k].what);
        }
    }
    for (k = 0; k < dv_view_sizes(v); ++k) {
        dv_view_frame(c, v, k, x + 8 + k * DV_VIEW_CELL, y + 8,
                      over == DV_VIEW_SIZE + k);
    }
    if (v->prev) {
        dv_view_nav(c, 0, x, y, w, h, over == DV_VIEW_PREV);
    }
    if (v->next) {
        dv_view_nav(c, 1, x, y, w, h, over == DV_VIEW_NEXT);
    }
}

int dv_view_at(const dv_view *v, int w, int h, int x, int y)
{
    int k;

    if (x < 0 || y < 0 || x >= w || y >= h) {
        return 0;
    }
    if (y < DV_VIEW_CELL + 12 && x >= w - DV_VIEW_CELL - 12) {
        return DV_VIEW_CLOSE;
    }
    for (k = 0; k < DV_VIEW_DOES; ++k) {
        int bx;
        int by;

        if (dv_view_button_at(v, k, w, h, &bx, &by) && x >= bx - 2 &&
            x < bx + DV_VIEW_CELL - 2 && y >= by - 4 &&
            y < by + DV_VIEW_CELL) {
            return dv_view_does[k].what;
        }
    }
    if (!v->plain && y >= h - DV_VIEW_CELL - 8 && x >= w - DV_VIEW_CELL - 10) {
        return DV_VIEW_FORWARD; /* the very corner */
    }
    if (y < DV_VIEW_CELL + 8 && x >= 6 &&
        x < 6 + dv_view_sizes(v) * DV_VIEW_CELL) {
        return DV_VIEW_SIZE + (x - 6) / DV_VIEW_CELL;
    }
    for (k = 0; k < v->parts; ++k) {
        if (x >= v->cell[k].x && x < v->cell[k].x + v->cell[k].w &&
            y >= v->cell[k].y && y < v->cell[k].y + v->cell[k].h) {
            return DV_VIEW_PART + k;
        }
    }
    if (y >= DV_VIEW_CELL + 12 &&
        y < h - (v->parts > 1 ? dv_view_strip(v) : DV_VIEW_CELL + 8)) {
        if (x < DV_VIEW_NAV_W && v->prev) {
            return DV_VIEW_PREV;
        }
        if (x >= w - DV_VIEW_NAV_W && v->next) {
            return DV_VIEW_NEXT;
        }
    }
    if (v->film && x >= v->at.x && x < v->at.x + v->at.w && y >= v->at.y &&
        y < v->at.y + v->at.h) {
        return DV_VIEW_PLAY;
    }
    return DV_VIEW_PHOTO;
}

int dv_view_moves(const dv_view *v, int w, int h)
{
    int tw;
    int th;

    dv_view_size(v, w, h, &tw, &th);
    return tw > w || (v->zoom > 0 && th > h);
}

void dv_view_zoom(dv_view *v, int step)
{
    int was = v->zoom;

    v->zoom = step == 0 ? 0 : v->zoom + step;
    v->zoom = v->zoom < 0 ? 0 : v->zoom > DV_VIEW_ZOOM ? DV_VIEW_ZOOM
                                                       : v->zoom;
    if (v->zoom == 0 || was == 0) {
        v->pan_x = 0;
        v->pan_y = 0;
    } else { /* about the same middle */
        v->pan_x = v->pan_x * v->zoom / was;
        v->pan_y = v->pan_y * v->zoom / was;
    }
}
