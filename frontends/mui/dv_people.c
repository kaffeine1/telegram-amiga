/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The people an "@" in the composer may mean, or what a bot named in it
 * found, over the bottom of the chat and as wide as it is.
 */

#include "dv.h"

#include <string.h>

#define DV_PEOPLE_ROWS 5 /* seen at once */
#define DV_PEOPLE_PHOTO 30
#define DV_PEOPLE_X 16
#define DV_PEOPLE_EDGE 8 /* before the emoji of a strip */
#define DV_PEOPLE_EMOJI 24

/* "Name Surname @username", or the half there is. */
void dv_people_set(dv_people *p, int k, const char *said,
                   unsigned long id_hi, unsigned long id_lo, int color)
{
    dv_person *row = &p->row[k];
    const char *at = said[0] == '@' ? said : 0;
    const char *t;
    unsigned long n;

    for (t = said; *t != '\0'; ++t) {
        if (t[0] == ' ' && t[1] == '@') {
            at = t + 1;
        }
    }
    n = at == 0 ? (unsigned long)strlen(said)
        : at > said ? (unsigned long)(at - said) - 1UL
                    : 0UL;
    n = n < sizeof(row->name) ? n : sizeof(row->name) - 1UL;
    memcpy(row->name, said, n);
    row->name[n] = '\0';
    n = at != 0 ? (unsigned long)strlen(at) : 0UL;
    n = n < sizeof(row->user) ? n : sizeof(row->user) - 1UL;
    if (n > 0UL) {
        memcpy(row->user, at, n);
    }
    row->user[n] = '\0';
    row->id_hi = id_hi;
    row->id_lo = id_lo;
    row->color = color;
    t = row->name[0] != '\0' ? row->name : row->user + (row->user[0] == '@');
    row->initials[0] = t[0];
    row->initials[1] = '\0';
    t = strrchr(row->name, ' ');
    if (t != 0 && t[1] != '\0') {
        row->initials[1] = t[1];
        row->initials[2] = '\0';
    }
}

static int dv_people_letter(char ch)
{
    unsigned char c = (unsigned char)ch;

    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c >= 0xc0U;
}

int dv_people_smile(const char *input, int caret, int *start)
{
    int i = caret;

    while (i > 0 && dv_people_letter(input[i - 1])) {
        --i;
    }
    /* an emoji's two bytes may end as a letter, "http:" as a word would */
    if (caret - i < 2 || i < 1 || input[i - 1] != ':' ||
        dv_people_letter(input[caret]) ||
        (i > 1 && input[i - 2] != ' ' && input[i - 2] != '\n' &&
         input[i - 2] != '(')) {
        return -1;
    }
    *start = i - 1;
    return caret - i;
}

int dv_people_strip(int w)
{
    int n = (w - 2 * DV_PEOPLE_EDGE) / DV_PEOPLE_ROW;

    return n < 1 ? 1 : n > TG_GUI_MENTION_MAX ? TG_GUI_MENTION_MAX : n;
}

int dv_people_h(const dv_people *p, int h)
{
    int rows = p->count < DV_PEOPLE_ROWS ? p->count : DV_PEOPLE_ROWS;

    if (p->strip) {
        return p->count > 0 ? DV_PEOPLE_ROW : 0;
    }
    while (rows > 1 && rows * DV_PEOPLE_ROW > h - DV_PEOPLE_ROW) {
        --rows;
    }
    return rows * DV_PEOPLE_ROW;
}

int dv_people_scroll(dv_people *p, int h, int by)
{
    int most = p->count - dv_people_h(p, h) / DV_PEOPLE_ROW;
    int was = p->top;

    if (p->strip) {
        return 0;
    }
    p->top += by;
    p->top = p->top > most ? most : p->top;
    p->top = p->top < 0 ? 0 : p->top;
    return p->top != was;
}

void dv_people_step(dv_people *p, int h, int by)
{
    int rows = dv_people_h(p, h) / DV_PEOPLE_ROW;

    if (p->count <= 0) {
        return;
    }
    p->on = p->on < 0 ? (by < 0 ? p->count - 1 : 0)
                      : (p->on + by + p->count) % p->count;
    if (p->strip) {
        return;
    }
    if (p->on < p->top) {
        p->top = p->on;
    } else if (p->on >= p->top + rows) {
        p->top = p->on - rows + 1;
    }
}

int dv_people_at(const dv_people *p, int w, int h, int x, int y)
{
    int ph = dv_people_h(p, h);

    y -= h - ph;
    if (x < 0 || x >= w || y < 0 || y >= ph) {
        return -1;
    }
    if (p->strip) {
        x -= DV_PEOPLE_EDGE;
        return x < 0 || x / DV_PEOPLE_ROW >= p->count ? -1
                                                      : x / DV_PEOPLE_ROW;
    }
    return p->top + y / DV_PEOPLE_ROW;
}

int dv_people_drop_at(const dv_people *p, int w, int x)
{
    return p->tags && x >= w - DV_PEOPLE_ROW - DV_PEOPLE_EDGE;
}

void dv_people_paint(dv_canvas *c, const dv_people *p, int x, int y, int w,
                     int h)
{
    int ph = dv_people_h(p, h);
    int k;

    y += h - ph;
    c->fill(c, x, y - 1, w, 1, DV_C_LINE);
    c->fill(c, x, y, w, ph, DV_C_BG);
    for (k = 0; p->strip && k < p->count; ++k) {
        unsigned long index = 0UL;
        int left = x + DV_PEOPLE_EDGE + k * DV_PEOPLE_ROW;
        int in = (DV_PEOPLE_ROW - DV_PEOPLE_EMOJI) / 2;

        if (left + DV_PEOPLE_ROW > x + w ||
            !tg_gui_emoji_pair_at(p->row[k].name, 2UL, 0UL, &index)) {
            break;
        }
        if (k == p->on) {
            dv_round(c, left + 2, y + 2, DV_PEOPLE_ROW - 4,
                     DV_PEOPLE_ROW - 4, 4, 4, 4, 4, DV_C_OVER, 255);
        }
        dv_emoji_nth(c, index, left + in, y + in, DV_PEOPLE_EMOJI);
    }
    if (p->strip) {
        return;
    }
    for (k = p->top; k < p->count && (k - p->top) * DV_PEOPLE_ROW < ph;
         ++k) {
        const dv_person *row = &p->row[k];
        int top = y + (k - p->top) * DV_PEOPLE_ROW;
        int left = x + DV_PEOPLE_X;
        int right = x + w - DV_PEOPLE_X;
        int base = top + (DV_PEOPLE_ROW - c->height[DV_FONT_BOLD]) / 2 +
                   c->ascent[DV_FONT_BOLD];

        if (k == p->on) {
            c->fill(c, x, top, w, DV_PEOPLE_ROW, DV_C_OVER);
            if (p->tags) {
                int size = dv_icon_size(DV_ICON_CLOSE);

                right -= DV_PEOPLE_ROW;
                dv_icon(c, DV_ICON_CLOSE,
                        x + w - DV_PEOPLE_EDGE - (DV_PEOPLE_ROW + size) / 2,
                        top + (DV_PEOPLE_ROW - size) / 2, DV_C_ICON);
            }
        }
        if (!p->plain) {
            dv_userpic(c, left, top + (DV_PEOPLE_ROW - DV_PEOPLE_PHOTO) / 2,
                       DV_PEOPLE_PHOTO, row->color, row->initials,
                       row->id_hi, row->id_lo);
            left += DV_PEOPLE_PHOTO + 10;
        }
        if (row->name[0] != '\0') {
            left += dv_text_cut(c, DV_FONT_BOLD, DV_C_FG, left, base,
                                row->name, right - left) + 8;
        }
        if (row->user[0] != '\0' && right - left > 40) {
            (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left, base,
                              row->user, right - left);
        }
    }
    dv_scroll_paint(c, x, y, w, ph, p->count * DV_PEOPLE_ROW,
                    p->top * DV_PEOPLE_ROW, 0, DV_C_BG);
}

/* ---- What a bot found ---- */

#define DV_FINDS_BUTTON_H 36
#define DV_FINDS_ROW_H 56
#define DV_FINDS_TILE_W 120
#define DV_FINDS_TILE_H 90
#define DV_FINDS_THUMB 44
#define DV_FINDS_MOST 300 /* its height */

static int dv_finds_cols(const dv_finds *f, int w)
{
    return !f->gallery               ? 1
           : w < 2 * DV_FINDS_TILE_W ? 2
                                     : w / DV_FINDS_TILE_W;
}

static int dv_finds_row_h(const dv_finds *f)
{
    return f->gallery ? DV_FINDS_TILE_H : DV_FINDS_ROW_H;
}

static int dv_finds_button_h(const dv_finds *f)
{
    return f->button[0] != '\0' ? DV_FINDS_BUTTON_H : 0;
}

static int dv_finds_rows(const dv_finds *f, int w)
{
    int cols = dv_finds_cols(f, w);

    return (f->count + cols - 1) / cols;
}

/* How many rows are seen: whole ones only, as nothing cuts them. */
static int dv_finds_seen(const dv_finds *f, int w, int h)
{
    int room = (h < DV_FINDS_MOST + DV_PEOPLE_ROW ? h - DV_PEOPLE_ROW
                                                  : DV_FINDS_MOST) -
               dv_finds_button_h(f);
    int rows = dv_finds_rows(f, w);
    int most = room / dv_finds_row_h(f);

    most = most < 1 ? 1 : most;
    return rows < most ? rows : most;
}

int dv_finds_h(const dv_finds *f, int w, int h)
{
    return dv_finds_button_h(f) + dv_finds_seen(f, w, h) * dv_finds_row_h(f);
}

int dv_finds_scroll(dv_finds *f, int w, int h, int by)
{
    int most = dv_finds_rows(f, w) - dv_finds_seen(f, w, h);
    int was = f->top;

    f->top += by;
    f->top = f->top > most ? most : f->top;
    f->top = f->top < 0 ? 0 : f->top;
    return f->top != was;
}

void dv_finds_step(dv_finds *f, int w, int h, int by, int rows)
{
    int cols = dv_finds_cols(f, w);
    int to = f->on < 0 ? 0 : f->on + by + rows * cols;
    int row;

    if (f->count <= 0) {
        return;
    }
    to = to >= f->count ? f->count - 1 : to;
    f->on = to < 0 ? 0 : to;
    row = f->on / cols;
    if (row < f->top) {
        f->top = row;
    } else if (row >= f->top + dv_finds_seen(f, w, h)) {
        f->top = row - dv_finds_seen(f, w, h) + 1;
    }
}

int dv_finds_ends(const dv_finds *f, int w, int h)
{
    return f->top + 2 * dv_finds_seen(f, w, h) >= dv_finds_rows(f, w);
}

int dv_finds_at(const dv_finds *f, int w, int h, int x, int y)
{
    int cols = dv_finds_cols(f, w);
    int k;

    y -= h - dv_finds_h(f, w, h);
    if (x < 0 || x >= w || y < 0 || y >= dv_finds_h(f, w, h)) {
        return -1;
    }
    if (y < dv_finds_button_h(f)) {
        return DV_FINDS_BUTTON;
    }
    y -= dv_finds_button_h(f);
    k = (f->top + y / dv_finds_row_h(f)) * cols + x * cols / w;
    /* beside the last one: over the list all the same */
    return k < f->count ? k : f->count > 0 ? f->count - 1 : -1;
}

/* No picture that Telegram has: the first letter of its title. */
static void dv_finds_letter(dv_canvas *c, const dv_find *one, int x, int y,
                            int w, int h)
{
    const char *t = one->title[0] != '\0' ? one->title : one->line;
    unsigned long index;
    unsigned long n = (unsigned long)strlen(t);

    n = tg_gui_emoji_pair_at(t, n, 0UL, &index) ? 2UL : n > 0UL;
    dv_round(c, x, y, w, h, 6, 6, 6, 6, DV_C_ACTIVE, 255);
    (void)dv_text(c, DV_FONT_BOLD, DV_C_BG,
                  x + (w - dv_text_width(c, DV_FONT_BOLD, t, n)) / 2,
                  y + (h - c->height[DV_FONT_BOLD]) / 2 +
                      c->ascent[DV_FONT_BOLD],
                  t, n);
}

/* A line: a picture, or a letter, and two lines. */
static void dv_finds_line(dv_canvas *c, const dv_find *one, int on, int x,
                          int y, int w)
{
    int left = x + DV_PEOPLE_X;
    int gap = (DV_FINDS_ROW_H - DV_FINDS_THUMB) / 2;
    int room = w - 2 * DV_PEOPLE_X - DV_FINDS_THUMB - 12;
    int bold = c->height[DV_FONT_BOLD];
    int top = y + (DV_FINDS_ROW_H - bold - c->height[DV_FONT_TEXT]) / 2;

    if (on) {
        c->fill(c, x, y, w, DV_FINDS_ROW_H, DV_C_OVER);
    }
    if (one->still.w > 0 && one->sticker) {
        dv_tray_still(c, &one->still, left, y + gap, DV_FINDS_THUMB);
    } else if (one->still.w > 0) {
        dv_tray_tile(c, &one->still, left, y + gap, DV_FINDS_THUMB,
                     DV_FINDS_THUMB, 0);
    } else {
        dv_finds_letter(c, one, left, y + gap, DV_FINDS_THUMB,
                        DV_FINDS_THUMB);
    }
    left += DV_FINDS_THUMB + 12;
    if (one->title[0] == '\0' || one->line[0] == '\0') { /* only one */
        top = y + (DV_FINDS_ROW_H - bold) / 2;
    }
    if (one->title[0] != '\0') {
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_FG, left,
                          top + c->ascent[DV_FONT_BOLD], one->title, room);
        top += bold;
    }
    if (one->line[0] != '\0') {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left,
                          top + c->ascent[DV_FONT_TEXT], one->line, room);
    }
}

void dv_finds_paint(dv_canvas *c, const dv_finds *f, int x, int y, int w,
                    int h)
{
    int cols = dv_finds_cols(f, w);
    int seen = dv_finds_seen(f, w, h);
    int rh = dv_finds_row_h(f);
    int ph = dv_finds_h(f, w, h);
    void (*spot)(dv_canvas *, int, unsigned long, unsigned long, int, int,
                 int, int, long) = c->spot;
    int k;

    if (ph <= 0) {
        return;
    }
    y += h - ph;
    c->fill(c, x, y - 1, w, 1, DV_C_LINE);
    c->fill(c, x, y, w, ph, DV_C_BG);
    if (f->button[0] != '\0') {
        unsigned long n = (unsigned long)strlen(f->button);
        int tw = dv_text_width(c, DV_FONT_BOLD, f->button, n);
        int room = w - 2 * DV_PEOPLE_X;

        if (f->on == DV_FINDS_BUTTON) {
            c->fill(c, x, y, w, DV_FINDS_BUTTON_H, DV_C_OVER);
        }
        tw = tw > room ? room : tw;
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + (w - tw) / 2,
                          y + (DV_FINDS_BUTTON_H -
                               c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          f->button, room);
        y += DV_FINDS_BUTTON_H;
    }
    c->spot = 0; /* the stickers stand still */
    for (k = f->top * cols; k < f->count && k < (f->top + seen) * cols;
         ++k) {
        const dv_find *one = &f->one[k];
        int row = y + (k / cols - f->top) * rh;
        int left = x + k % cols * w / cols;
        int cw = x + (k % cols + 1) * w / cols - left;

        if (!dv_seen(c, left, row, cw, rh)) {
            continue;
        }
        if (!f->gallery) {
            dv_finds_line(c, one, k == f->on, x, row, w);
        } else if (one->sticker) {
            if (k == f->on) {
                c->fill(c, left, row, cw, rh, DV_C_OVER);
            }
            dv_tray_still(c, &one->still, left + (cw - rh + 8) / 2, row + 4,
                          rh - 8);
        } else if (one->still.w <= 0 && !one->still.gif &&
                   (one->title[0] != '\0' || one->line[0] != '\0')) {
            dv_finds_letter(c, one, left + 2, row + 2, cw - 4, rh - 4);
            if (k == f->on) {
                dv_blend(c, left + 2, row + 2, cw - 4, rh - 4, 0x000000UL,
                         40);
            }
        } else {
            c->spot = spot;
            dv_tray_tile(c, &one->still, left + 2, row + 2, cw - 4, rh - 4,
                         k == f->on);
            c->spot = 0;
        }
    }
    c->spot = spot;
    dv_scroll_paint(c, x, y, w, seen * rh, dv_finds_rows(f, w) * rh,
                    f->top * rh, 0, DV_C_BG);
}
