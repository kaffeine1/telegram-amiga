/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The emoji panel: the ones used last, then all there are a kind at a time,
 * over the bottom right corner of the chat.
 */

#include "dv.h"

#include "emojis.h"

#define DV_EMOJI_PAD 8
#define DV_EMOJI_TITLE_H 32
#define DV_EMOJI_AWAY 10
#define DV_EMOJI_TONES_W ((EMOJIS_TONES + 1) * DV_EMOJI_CELL + 8)
#define DV_EMOJI_TONES_H (DV_EMOJI_CELL + 8)

/* How many a part has: 0 is the ones used last, 1 the first kind. */
static int dv_emoji_part(const dv_emoji_panel *p, int part)
{
    return part == 0 ? p->recents
                     : emojis_from(part) - emojis_from(part - 1);
}

static int dv_emoji_part_h(const dv_emoji_panel *p, int part)
{
    int n = dv_emoji_part(p, part);

    return n > 0 ? DV_EMOJI_TITLE_H + (n + DV_EMOJI_COLS - 1) /
                                          DV_EMOJI_COLS * DV_EMOJI_CELL
                 : 0;
}

/* The cell a part begins with. */
static int dv_emoji_part_first(const dv_emoji_panel *p, int part)
{
    return part == 0 ? 0 : p->recents + emojis_from(part - 1);
}

int dv_emoji_panel_box(int w, int h, int *x, int *y, int *pw, int *ph)
{
    *pw = DV_EMOJI_PANEL_W;
    *ph = h - 2 * DV_EMOJI_AWAY;
    *ph = *ph > DV_EMOJI_PANEL_H ? DV_EMOJI_PANEL_H : *ph;
    *x = w - *pw - DV_EMOJI_AWAY;
    *y = h - *ph - DV_EMOJI_AWAY;
    return *x >= 0 && *ph >= 3 * DV_EMOJI_CELL;
}

int dv_emoji_panel_part_y(const dv_emoji_panel *p, int part)
{
    int y = 0;
    int k;

    for (k = 0; k < part; ++k) {
        y += dv_emoji_part_h(p, k);
    }
    return y;
}

int dv_emoji_panel_total(const dv_emoji_panel *p)
{
    return dv_emoji_panel_part_y(p, DV_EMOJI_PARTS) + DV_EMOJI_PAD;
}

int dv_emoji_panel_part(const dv_emoji_panel *p)
{
    int part = 0;

    while (part + 1 < DV_EMOJI_PARTS &&
           dv_emoji_panel_part_y(p, part + 1) <= p->scroll) {
        ++part;
    }
    return part;
}

/* The strip with a cell's tones, in what scrolls: over it, or under it when
   there is no room. */
static void dv_emoji_tones_box(const dv_emoji_panel *p, int *x, int *y)
{
    int part = 0;
    int cell = p->tones - 1;

    while (part + 1 < DV_EMOJI_PARTS &&
           cell >= dv_emoji_part_first(p, part) + dv_emoji_part(p, part)) {
        ++part;
    }
    cell -= dv_emoji_part_first(p, part);
    *y = dv_emoji_panel_part_y(p, part) + DV_EMOJI_TITLE_H +
         cell / DV_EMOJI_COLS * DV_EMOJI_CELL;
    *y -= *y - DV_EMOJI_TONES_H - 2 >= p->scroll ? DV_EMOJI_TONES_H + 2
                                                 : -DV_EMOJI_CELL - 2;
    *x = DV_EMOJI_PAD + cell % DV_EMOJI_COLS * DV_EMOJI_CELL;
    part = DV_EMOJI_PAD + DV_EMOJI_COLS * DV_EMOJI_CELL - DV_EMOJI_TONES_W;
    *x = *x > part ? part : *x;
}

int dv_emoji_panel_at(const dv_emoji_panel *p, int ph, int x, int y)
{
    int part;
    int cell;

    if (p->tones > 0 && y >= 0 && y < ph) {
        int sx;
        int sy;

        dv_emoji_tones_box(p, &sx, &sy);
        sx = x - sx;
        sy = y + p->scroll - sy;
        if (sx >= 0 && sx < DV_EMOJI_TONES_W && sy >= 0 &&
            sy < DV_EMOJI_TONES_H) {
            cell = (sx - 4) / DV_EMOJI_CELL;
            return DV_EMOJI_AT_TONE +
                   (cell > EMOJIS_TONES ? EMOJIS_TONES : cell);
        }
    }
    x -= DV_EMOJI_PAD;
    if (y < 0 || y >= ph || x < 0 || x >= DV_EMOJI_COLS * DV_EMOJI_CELL) {
        return -1;
    }
    y += p->scroll;
    for (part = 0; part < DV_EMOJI_PARTS; ++part) {
        int h = dv_emoji_part_h(p, part);

        if (y < h) {
            y -= DV_EMOJI_TITLE_H;
            cell = y / DV_EMOJI_CELL * DV_EMOJI_COLS + x / DV_EMOJI_CELL;
            return y >= 0 && cell < dv_emoji_part(p, part)
                       ? dv_emoji_part_first(p, part) + cell
                       : -1;
        }
        y -= h;
    }
    return -1;
}

unsigned long dv_emoji_panel_index(const dv_emoji_panel *p, int cell)
{
    return cell < p->recents ? (unsigned long)p->recent[cell]
                             : emojis_index(cell - p->recents);
}

/* The emoji at a place with a tone, in a cell. */
static void dv_emoji_toned(dv_canvas *c, int place, int tone, int x, int y)
{
    const unsigned char *argb;

    x += (DV_EMOJI_CELL - DV_EMOJI_LARGE) / 2;
    y += (DV_EMOJI_CELL - DV_EMOJI_LARGE) / 2;
    if (!dv_seen(c, x, y, DV_EMOJI_LARGE, DV_EMOJI_LARGE)) {
        return;
    }
    argb = emojis_toned_picture(place, tone, DV_EMOJI_LARGE);
    if (argb != 0) {
        c->argb(c, x, y, DV_EMOJI_LARGE, DV_EMOJI_LARGE, argb,
                DV_EMOJI_LARGE * 4);
    }
}

static void dv_emoji_tones(dv_canvas *c, const dv_emoji_panel *p, int x,
                           int y)
{
    int place = emojis_place(dv_emoji_panel_index(p, p->tones - 1));
    int sx;
    int sy;
    int k;

    dv_emoji_tones_box(p, &sx, &sy);
    x += sx;
    y += sy - p->scroll;
    dv_round(c, x - 1, y, DV_EMOJI_TONES_W + 2, DV_EMOJI_TONES_H + 2, 9, 9,
             9, 9, 0x000000UL, 60);
    dv_round(c, x, y, DV_EMOJI_TONES_W, DV_EMOJI_TONES_H, 8, 8, 8, 8, DV_C_BG,
             255);
    for (k = 0; k <= EMOJIS_TONES; ++k) {
        int cx = x + 4 + k * DV_EMOJI_CELL;

        if (p->over == DV_EMOJI_AT_TONE + k) {
            dv_round(c, cx + 2, y + 6, DV_EMOJI_CELL - 4, DV_EMOJI_CELL - 4,
                     6, 6, 6, 6, DV_C_OVER, 255);
        }
        dv_emoji_toned(c, place, k, cx, y + 4);
    }
}

static void dv_emoji_cells(dv_canvas *c, const dv_emoji_panel *p, int first,
                           int count, int x, int y)
{
    int k = c->clip_y > y ? (c->clip_y - y) / DV_EMOJI_CELL * DV_EMOJI_COLS
                          : 0;

    for (; k < count; ++k) {
        int cx = x + k % DV_EMOJI_COLS * DV_EMOJI_CELL;
        int cy = y + k / DV_EMOJI_COLS * DV_EMOJI_CELL;
        unsigned long index = dv_emoji_panel_index(p, first + k);
        int tone = p->bare ? 0 : emojis_chosen(emojis_place(index));
        void (*spot)(dv_canvas *, int, unsigned long, unsigned long, int,
                     int, int, int, long) = c->spot;

        if (cy >= c->clip_y + c->clip_h) {
            break;
        }
        if (p->over == first + k) {
            dv_round(c, cx + 2, cy + 2, DV_EMOJI_CELL - 4, DV_EMOJI_CELL - 4,
                     6, 6, 6, 6, DV_C_OVER, 255);
        } else {
            c->spot = 0; /* the one under the mouse alone moves */
        }
        if (tone > 0) {
            dv_emoji_toned(c, emojis_place(index), tone, cx, cy);
        } else {
            dv_emoji_nth(c, index, cx + (DV_EMOJI_CELL - DV_EMOJI_LARGE) / 2,
                         cy + (DV_EMOJI_CELL - DV_EMOJI_LARGE) / 2,
                         DV_EMOJI_LARGE);
        }
        c->spot = spot;
    }
}

void dv_emoji_panel_frame(dv_canvas *c, int x, int y, int pw, int ph)
{
    dv_round(c, x - 1, y, pw + 2, ph + 2, 9, 9, 9, 9, 0x000000UL, 40);
    dv_round(c, x, y, pw, ph, 8, 8, 8, 8, DV_C_BG, 255);
}

void dv_emoji_panel_paint(dv_canvas *c, const dv_emoji_panel *p, int x,
                          int y, int pw, int ph)
{
    int top = y - p->scroll;
    int part;

    for (part = 0; part < DV_EMOJI_PARTS; ++part) {
        int h = dv_emoji_part_h(p, part);

        if (h > 0 && dv_seen(c, x, top, pw, h)) {
            (void)dv_text_cut(
                c, DV_FONT_BOLD, DV_C_SUB, x + DV_EMOJI_PAD + 8,
                top + (DV_EMOJI_TITLE_H - c->height[DV_FONT_BOLD]) / 2 +
                    c->ascent[DV_FONT_BOLD],
                p->title[part], DV_EMOJI_COLS * DV_EMOJI_CELL - 16);
            dv_emoji_cells(c, p, dv_emoji_part_first(p, part),
                           dv_emoji_part(p, part), x + DV_EMOJI_PAD,
                           top + DV_EMOJI_TITLE_H);
        }
        top += h;
    }
    if (p->tones > 0) {
        dv_emoji_tones(c, p, x, y);
    }
    dv_scroll_paint(c, x, y, pw, ph, dv_emoji_panel_total(p), p->scroll, 0,
                    DV_C_BG);
}
