/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The panel the smile opens: the emoji, the stickers a set at a time with
 * the account's sets in a strip at its foot, the saved GIFs. A field under
 * the tabs looks for others.
 */

#include "dv.h"

#include <string.h>

#define DV_TRAY_TABS_H 40
#define DV_TRAY_FIND_H 42 /* the field to look for something */
#define DV_TRAY_ROW_H 48
#define DV_TRAY_STRIP_H 44
#define DV_TRAY_STRIP_CELL 38
#define DV_TRAY_PART 30 /* a kind of emoji, or a pack, beside the others */
#define DV_TRAY_PAD 8
#define DV_TRAY_TITLE_H 30
#define DV_TRAY_COLS 5 /* stickers in a row */
#define DV_TRAY_CELL 66
#define DV_TRAY_GIF_COLS 3
#define DV_TRAY_GIF_W 110
#define DV_TRAY_GIF_H 82

int dv_tray_box(int w, int h, int *x, int *y, int *pw, int *ph)
{
    return dv_emoji_panel_box(w, h, x, y, pw, ph) &&
           *ph >= DV_TRAY_TABS_H + DV_TRAY_FIND_H + DV_TRAY_STRIP_H +
                      DV_TRAY_CELL;
}

/* What scrolls: its top in the panel and its height. */
static int dv_tray_inner(const dv_tray *t, int ph, int *top)
{
    *top = DV_TRAY_TABS_H + DV_TRAY_FIND_H;
    return ph - *top - 4 -
           (t->tab != DV_TRAY_GIFS ? DV_TRAY_STRIP_H : 0);
}

/* 1 = the emoji everybody has are on show, by their kinds. */
static int dv_tray_plain(const dv_tray *t)
{
    return t->tab == DV_TRAY_EMOJI && t->pack == 0 && t->find[0] == '\0';
}

static int dv_tray_cols(const dv_tray *t)
{
    return t->tab == DV_TRAY_EMOJI  ? DV_EMOJI_COLS
           : t->tab == DV_TRAY_GIFS ? DV_TRAY_GIF_COLS
                                    : DV_TRAY_COLS;
}

static int dv_tray_cell_w(const dv_tray *t)
{
    return t->tab == DV_TRAY_EMOJI  ? DV_EMOJI_CELL
           : t->tab == DV_TRAY_GIFS ? DV_TRAY_GIF_W
                                    : DV_TRAY_CELL;
}

static int dv_tray_cell_h(const dv_tray *t)
{
    return t->tab == DV_TRAY_EMOJI  ? DV_EMOJI_CELL
           : t->tab == DV_TRAY_GIFS ? DV_TRAY_GIF_H
                                    : DV_TRAY_CELL;
}

/* What there is over the cells: the title, or the sets found. */
static int dv_tray_head(const dv_tray *t)
{
    return t->find[0] != '\0'       ? 2 + t->rows * DV_TRAY_ROW_H
           : t->tab == DV_TRAY_GIFS ? 2
                                    : DV_TRAY_TITLE_H;
}

int dv_tray_total(const dv_tray *t)
{
    int cols = dv_tray_cols(t);

    if (dv_tray_plain(t)) {
        return dv_emoji_panel_total(&t->emoji);
    }
    return dv_tray_head(t) +
           (t->cells + cols - 1) / cols * dv_tray_cell_h(t) + DV_TRAY_PAD;
}

int dv_tray_scroll(dv_tray *t, int ph, int to)
{
    int *at = dv_tray_plain(t) ? &t->emoji.scroll : &t->scroll;
    int top;
    int most = dv_tray_total(t) - dv_tray_inner(t, ph, &top);
    int was = *at;

    to = to > most ? most : to;
    *at = to < 0 ? 0 : to;
    return *at != was;
}

int dv_tray_scrolled(const dv_tray *t)
{
    return dv_tray_plain(t) ? t->emoji.scroll : t->scroll;
}

/* The mouse at y on the bar: where the handle's middle goes. */
int dv_tray_bar(dv_tray *t, int ph, int y)
{
    int top;
    int h = dv_tray_inner(t, ph, &top);

    return dv_tray_scroll(t, ph,
                          (int)((double)(y - top) *
                                (double)dv_tray_total(t) / (double)h) -
                              h / 2);
}

int dv_tray_ends(const dv_tray *t, int ph)
{
    int top;
    int h = dv_tray_inner(t, ph, &top);

    return dv_tray_scrolled(t) + 2 * h >= dv_tray_total(t);
}

int dv_tray_type(dv_tray *t, int letter)
{
    unsigned long n = (unsigned long)strlen(t->find);
    unsigned long last = 0UL;
    unsigned long step;
    unsigned long at;
    unsigned long index;

    if (letter > 0) {
        if (n + 1UL >= sizeof(t->find)) {
            return 0;
        }
        t->find[n] = (char)letter;
        t->find[n + 1UL] = '\0';
        return 1;
    }
    if (n == 0UL) {
        return 0;
    }
    if (letter < 0) {
        t->find[0] = '\0';
        return 1;
    }
    for (at = 0UL; at < n; at += step) { /* an emoji is two of them */
        step = tg_gui_emoji_pair_at(t->find, n, at, &index) ? 2UL : 1UL;
        last = at;
    }
    t->find[last] = '\0';
    return 1;
}

/* How wide a cell of the strip is: the emoji's kinds have it all when there
   are no packs, and leave room for a few when there are. */
static int dv_tray_part_w(const dv_tray *t, int pw)
{
    return t->tab != DV_TRAY_EMOJI ? DV_TRAY_STRIP_CELL
           : t->packs == 0         ? (pw - 2 * DV_TRAY_PAD) / DV_EMOJI_PARTS
                                   : DV_TRAY_PART;
}

/* There is a gear at the end of the strip. */
static int dv_tray_geared(const dv_tray *t)
{
    return !t->only && (t->tab == DV_TRAY_STICKERS ||
                        (t->tab == DV_TRAY_EMOJI && t->packs > 0));
}

/* How many of them there is room for; the first is for the ones used
   last. */
static int dv_tray_strip(const dv_tray *t, int pw)
{
    return (pw - 2 * DV_TRAY_PAD) / dv_tray_part_w(t, pw) -
           dv_tray_geared(t);
}

/* Where the gear is, from the panel's left. */
static int dv_tray_gear(int pw)
{
    return pw - DV_TRAY_PAD - DV_TRAY_PART;
}

void dv_tray_strip_move(dv_tray *t, int pw, int by)
{
    int emoji = t->tab == DV_TRAY_EMOJI;
    int *first = emoji ? &t->pack_first : &t->first;
    int most = (emoji ? DV_EMOJI_PARTS + t->packs : t->sets + 1) -
               dv_tray_strip(t, pw);

    *first += by;
    *first = *first > most ? most : *first;
    *first = *first < 0 ? 0 : *first;
}

/* The set or the pack on show in view, with the next ones. */
void dv_tray_strip_show(dv_tray *t, int pw)
{
    int emoji = t->tab == DV_TRAY_EMOJI;
    int on = emoji ? DV_EMOJI_PARTS - 1 + t->pack : t->set;
    int first = emoji ? t->pack_first : t->first;

    if (t->tab == DV_TRAY_GIFS || (emoji && t->pack <= 0) ||
        on > (emoji ? DV_EMOJI_PARTS + t->packs : t->sets)) {
        return;
    }
    if (on < first + 1) {
        dv_tray_strip_move(t, pw, on - 1 - first);
    } else if (on > first + dv_tray_strip(t, pw) - 3) {
        dv_tray_strip_move(t, pw, on + 3 - first - dv_tray_strip(t, pw));
    }
}

int dv_tray_faceless(const dv_tray *t, int pw)
{
    int end = t->pack_first + dv_tray_strip(t, pw) - DV_EMOJI_PARTS;
    int k = t->pack_first - DV_EMOJI_PARTS + 1;

    if (t->tab == DV_TRAY_STICKERS) {
        end = t->first + dv_tray_strip(t, pw) - 1;
        for (k = t->first < 1 ? 1 : t->first; k <= end && k <= t->sets;
             ++k) {
            if (t->icon[k].w == 0) {
                return k;
            }
        }
        for (k = 0; t->find[0] != '\0' && k < t->rows; ++k) {
            if (t->row[k].set > 0 && t->icon[t->row[k].set].w == 0) {
                return t->row[k].set;
            }
        }
        return 0;
    }
    for (k = k < 1 ? 1 : k; k <= end && k <= t->packs; ++k) {
        if (t->pack_icon[k].w == 0 && t->pack_icon[k].own == 0UL) {
            return k;
        }
    }
    return 0;
}

int dv_tray_at(const dv_tray *t, int pw, int ph, int x, int y)
{
    int top;
    int h = dv_tray_inner(t, ph, &top);
    int cell;

    if (x < 0 || y < 0 || x >= pw || y >= ph) {
        return -1;
    }
    if (y < DV_TRAY_TABS_H) {
        cell = t->only ? DV_TRAY_EMOJI : x * DV_TRAY_TABS / pw;
        return DV_TRAY_AT_TAB + cell;
    }
    if (y < top) {
        return t->find[0] != '\0' && x >= pw - DV_TRAY_PAD - 32
                   ? DV_TRAY_AT_CLEAR
                   : DV_TRAY_AT_FIND;
    }
    if (y >= top + h && dv_tray_geared(t) && x >= dv_tray_gear(pw)) {
        return DV_TRAY_AT_GEAR;
    }
    if (y >= top + h && t->tab == DV_TRAY_EMOJI) {
        cell = x < DV_TRAY_PAD
                   ? -1
                   : (x - DV_TRAY_PAD) / dv_tray_part_w(t, pw);
        if (cell < 0 || cell >= dv_tray_strip(t, pw)) {
            return -1;
        }
        cell += t->pack_first;
        return cell < DV_EMOJI_PARTS + t->packs ? DV_TRAY_AT_SET + cell : -1;
    }
    if (y >= top + h) {
        if (t->tab != DV_TRAY_STICKERS || x < DV_TRAY_PAD) {
            return -1;
        }
        cell = (x - DV_TRAY_PAD) / DV_TRAY_STRIP_CELL;
        return cell < dv_tray_strip(t, pw) && t->first + cell <= t->sets
                   ? DV_TRAY_AT_SET + t->first + cell
                   : -1;
    }
    y -= top;
    if (x >= pw - DV_SCROLL_W) {
        return DV_TRAY_AT_BAR;
    }
    if (dv_tray_plain(t)) {
        return dv_emoji_panel_at(&t->emoji, h, x, y);
    }
    if (t->tab == DV_TRAY_STICKERS && t->add != 0 && x >= pw / 2 &&
        t->find[0] == '\0' && y + t->scroll < DV_TRAY_TITLE_H) {
        return DV_TRAY_AT_ADD;
    }
    if (t->find[0] != '\0' && y + t->scroll < t->rows * DV_TRAY_ROW_H) {
        return DV_TRAY_AT_ROW + (y + t->scroll) / DV_TRAY_ROW_H;
    }
    x -= DV_TRAY_PAD;
    y += t->scroll - dv_tray_head(t);
    if (x < 0 || y < 0 || x >= dv_tray_cols(t) * dv_tray_cell_w(t)) {
        return -1;
    }
    cell = y / dv_tray_cell_h(t) * dv_tray_cols(t) + x / dv_tray_cell_w(t);
    return cell < t->cells ? cell : -1;
}

/* What the views draw pictures of is a message: one with this in it. */
static const tg_gui_message *dv_tray_message(const dv_tray_cell *cell)
{
    static tg_gui_message m;

    m.has_photo = 1;
    m.has_document = 1;
    m.photo_id_hi = cell->id_hi;
    m.photo_id_lo = cell->id_lo;
    m.photo_width = (unsigned long)cell->w;
    m.photo_height = (unsigned long)cell->h;
    return &m;
}

void dv_tray_still(dv_canvas *c, const dv_tray_cell *cell, int x, int y,
                   int edge)
{
    const unsigned char *argb = 0;

    if (cell->w > 0 && cell->h > 0 && c->sticker != 0) {
        int most = cell->w > cell->h ? cell->w : cell->h;
        int to = most < edge ? most : edge;
        int w = (int)((long)cell->w * to / most);
        int h = (int)((long)cell->h * to / most);

        w = w < 1 ? 1 : w;
        h = h < 1 ? 1 : h;
        argb = c->sticker(c, dv_tray_message(cell), w, h);
        if (argb != 0 && cell->inked && !c->flat && w <= DV_TRAY_CELL &&
            h <= DV_TRAY_CELL) {
            static unsigned char tile[4 * DV_TRAY_CELL * DV_TRAY_CELL];
            int k;

            for (k = 0; k < 4 * w * h; k += 4) {
                tile[k] = argb[k];
                tile[k + 1] = (unsigned char)(DV_C_FG >> 16);
                tile[k + 2] = (unsigned char)(DV_C_FG >> 8);
                tile[k + 3] = (unsigned char)DV_C_FG;
            }
            argb = tile;
        }
        if (argb != 0) {
            c->argb(c, x + (edge - w) / 2, y + (edge - h) / 2, w, h, argb,
                    w * 4);
            if (c->spot != 0) {
                c->spot(c, 0, cell->id_hi, cell->id_lo, x + (edge - w) / 2,
                        y + (edge - h) / 2, w, h,
                        cell->inked ? (long)DV_C_FG : -1L);
            }
        }
    }
    if (argb == 0) {
        unsigned long n = (unsigned long)strlen(cell->label);
        unsigned long index;

        if (cell->own != 0UL ||
            tg_gui_emoji_pair_at(cell->label, n, 0UL, &index)) {
            int size = edge < DV_EMOJI_SIZE ? edge : DV_EMOJI_SIZE;

            dv_emoji_nth(c, cell->own != 0UL ? cell->own : index,
                         x + (edge - size) / 2, y + (edge - size) / 2, size);
            return;
        }
        (void)dv_text(c, DV_FONT_TEXT, DV_C_SUB,
                      x + (edge - dv_text_width(c, DV_FONT_TEXT, cell->label,
                                                n)) / 2,
                      y + (edge - c->height[DV_FONT_TEXT]) / 2 +
                          c->ascent[DV_FONT_TEXT],
                      cell->label, n);
    }
}

void dv_tray_tile(dv_canvas *c, const dv_tray_cell *cell, int x, int y,
                  int w, int h, int over)
{
    const unsigned char *rgb = 0;
    const unsigned char *argb = 0;

    if (cell->gif && c->gif != 0) {
        argb = c->gif(c, cell->id_hi, cell->id_lo, w, h);
    }
    if (argb == 0 && cell->w > 0 && cell->h > 0 && c->photo != 0) {
        rgb = c->photo(c, dv_tray_message(cell), w, h);
    }
    if (argb != 0) {
        c->argb(c, x, y, w, h, argb, w * 4);
    } else if (rgb != 0) {
        c->rgb(c, x, y, w, h, rgb, w * 3);
    } else {
        c->fill(c, x, y, w, h, DV_C_OVER);
        if (cell->w <= 0) {
            int size = dv_icon_size(DV_ICON_GIF);

            dv_icon(c, DV_ICON_GIF, x + (w - size) / 2, y + (h - size) / 2,
                    DV_C_ICON);
        }
    }
    if (cell->gif && c->spot != 0) {
        c->spot(c, 0, cell->id_hi, cell->id_lo, x, y, w, h, -1L);
    }
    if (over) {
        dv_blend(c, x, y, w, h, 0x000000UL, 40);
    }
}

/* The emoji's parts at the foot, each by one of its own, then the packs. */
static void dv_tray_parts(dv_canvas *c, const dv_tray *t, int x, int y,
                          int pw)
{
    static const unsigned long stands[DV_EMOJI_PARTS] = {
        0UL,       0x1f600UL, 0x1f43bUL, 0x1f354UL,
        0x1f697UL, 0x26bdUL,  0x1f4a1UL, 0x1f523UL};
    int w = dv_tray_part_w(t, pw);
    int on = t->find[0] != '\0' ? -1
             : t->pack > 0      ? DV_EMOJI_PARTS - 1 + t->pack
                                : dv_emoji_panel_part(&t->emoji);
    int end = t->pack_first + dv_tray_strip(t, pw);
    int k;

    end = end > DV_EMOJI_PARTS + t->packs ? DV_EMOJI_PARTS + t->packs : end;
    y += (DV_TRAY_STRIP_H - DV_TRAY_STRIP_CELL) / 2 + 1;
    for (k = t->pack_first; k < end; ++k, x += w) {
        int size = k == 0 ? dv_icon_size(DV_ICON_CLOCK) : DV_EMOJI_SIZE;

        if (k == on || t->over == DV_TRAY_AT_SET + k) {
            dv_round(c, x + 1, y + 1, w - 2, DV_TRAY_STRIP_CELL - 2, 6, 6, 6,
                     6, DV_C_OVER, 255);
        }
        if (k == 0) {
            dv_icon(c, DV_ICON_CLOCK, x + (w - size) / 2,
                    y + (DV_TRAY_STRIP_CELL - size) / 2, DV_C_ICON);
        } else if (k >= DV_EMOJI_PARTS) {
            dv_tray_still(c, &t->pack_icon[k - DV_EMOJI_PARTS + 1],
                          x + (w - DV_EMOJI_SIZE) / 2,
                          y + (DV_TRAY_STRIP_CELL - DV_EMOJI_SIZE) / 2,
                          DV_EMOJI_SIZE);
        } else {
            dv_emoji_at(c, stands[k], x + (w - size) / 2,
                        y + (DV_TRAY_STRIP_CELL - size) / 2, size);
        }
    }
}

/* The field: a glass, what is typed with the caret after it, a cross. */
static void dv_tray_field(dv_canvas *c, const dv_tray *t, int x, int y,
                          int pw)
{
    unsigned long n = (unsigned long)strlen(t->find);
    int h = DV_TRAY_FIND_H - 12;
    int glass = dv_icon_size(DV_ICON_SEARCH);
    int cross = dv_icon_size(DV_ICON_CLOSE);
    int left = x + DV_TRAY_PAD + 14 + glass;
    int room = pw - 2 * DV_TRAY_PAD - glass - 28 - cross;
    int base;
    int skip = 0;
    int w;

    y += 6;
    dv_round(c, x + DV_TRAY_PAD, y, pw - 2 * DV_TRAY_PAD, h, h / 2, h / 2,
             h / 2, h / 2, DV_C_OVER, 255);
    dv_icon(c, DV_ICON_SEARCH, x + DV_TRAY_PAD + 8, y + (h - glass) / 2,
            DV_C_ICON);
    base = y + (h - c->height[DV_FONT_TEXT]) / 2 + c->ascent[DV_FONT_TEXT];
    if (n == 0UL && t->hint != 0) {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left, base, t->hint,
                          room);
    }
    /* of a long one the end is seen */
    w = dv_text_width(c, DV_FONT_TEXT, t->find, n);
    while (w > room && (unsigned long)skip < n) {
        unsigned long index;

        skip += tg_gui_emoji_pair_at(t->find, n, (unsigned long)skip, &index)
                    ? 2
                    : 1;
        w = dv_text_width(c, DV_FONT_TEXT, t->find + skip,
                          n - (unsigned long)skip);
    }
    (void)dv_text(c, DV_FONT_TEXT, DV_C_FG, left, base, t->find + skip,
                  n - (unsigned long)skip);
    if (t->finding) {
        c->fill(c, left + w + 1, y + (h - c->height[DV_FONT_TEXT]) / 2, 1,
                c->height[DV_FONT_TEXT], DV_C_FG);
    }
    if (n > 0UL) {
        dv_icon(c, DV_ICON_CLOSE, x + pw - DV_TRAY_PAD - 8 - cross,
                y + (h - cross) / 2,
                t->over == DV_TRAY_AT_CLEAR ? DV_C_FG : DV_C_ICON);
    }
}

void dv_tray_frame(dv_canvas *c, const dv_tray *t, int x, int y, int pw,
                   int ph)
{
    int top;
    int foot = y + dv_tray_inner(t, ph, &top) + top;
    int base = y + (DV_TRAY_TABS_H - c->height[DV_FONT_BOLD]) / 2 +
               c->ascent[DV_FONT_BOLD];
    int tabs = t->only ? 1 : DV_TRAY_TABS;
    int k;

    dv_emoji_panel_frame(c, x, y, pw, ph);
    for (k = 0; k < tabs; ++k) {
        int left = x + k * pw / tabs;
        int right = x + (k + 1) * pw / tabs;
        unsigned long n = (unsigned long)strlen(t->name[k]);
        int w = dv_text_width(c, DV_FONT_BOLD, t->name[k], n);

        (void)dv_text(c, DV_FONT_BOLD,
                      k == t->tab ? DV_C_ACTIVE_TEXT
                      : t->over == DV_TRAY_AT_TAB + k ? DV_C_FG
                                                      : DV_C_SUB,
                      (left + right - w) / 2, base, t->name[k], n);
        if (k == t->tab) {
            dv_round(c, (left + right - w) / 2, y + DV_TRAY_TABS_H - 4, w, 3,
                     1, 1, 0, 0, DV_C_ACTIVE, 255);
        }
    }
    c->fill(c, x, y + DV_TRAY_TABS_H - 1, pw, 1, DV_C_LINE);
    dv_tray_field(c, t, x, y + DV_TRAY_TABS_H, pw);
    if (t->tab == DV_TRAY_GIFS) {
        return;
    }
    c->fill(c, x, foot, pw, 1, DV_C_LINE);
    if (dv_tray_geared(t)) {
        int size = dv_icon_size(DV_ICON_GEAR);

        dv_icon(c, DV_ICON_GEAR,
                x + dv_tray_gear(pw) + (DV_TRAY_PART - size) / 2,
                foot + 1 + (DV_TRAY_STRIP_H - size) / 2,
                t->over == DV_TRAY_AT_GEAR ? DV_C_FG : DV_C_ICON);
    }
    if (t->tab == DV_TRAY_EMOJI) {
        dv_tray_parts(c, t, x + DV_TRAY_PAD, foot, pw);
        return;
    }
    for (k = 0; k < dv_tray_strip(t, pw) && t->first + k <= t->sets; ++k) {
        int set = t->first + k;
        int cx = x + DV_TRAY_PAD + k * DV_TRAY_STRIP_CELL;
        int cy = foot + (DV_TRAY_STRIP_H - DV_TRAY_STRIP_CELL) / 2 + 1;
        int size = dv_icon_size(DV_ICON_CLOCK);

        if ((set == t->set && t->find[0] == '\0') ||
            t->over == DV_TRAY_AT_SET + set) {
            dv_round(c, cx + 1, cy + 1, DV_TRAY_STRIP_CELL - 2,
                     DV_TRAY_STRIP_CELL - 2, 6, 6, 6, 6, DV_C_OVER, 255);
        }
        if (set == 0) {
            dv_icon(c, DV_ICON_CLOCK, cx + (DV_TRAY_STRIP_CELL - size) / 2,
                    cy + (DV_TRAY_STRIP_CELL - size) / 2, DV_C_ICON);
        } else {
            dv_tray_still(c, &t->icon[set], cx + 4, cy + 4,
                          DV_TRAY_STRIP_CELL - 8);
        }
    }
}

void dv_tray_view(const dv_tray *t, int ph, int *top, int *h)
{
    *h = dv_tray_inner(t, ph, top);
}

/* The sets found, from y down. */
static void dv_tray_rows(dv_canvas *c, const dv_tray *t, int x, int y,
                         int pw)
{
    int left = x + DV_TRAY_PAD + DV_TRAY_ROW_H;
    int room = pw - DV_TRAY_PAD - DV_TRAY_ROW_H - DV_SCROLL_W - 8;
    int gap = (DV_TRAY_ROW_H - c->height[DV_FONT_BOLD] -
               c->height[DV_FONT_SMALL]) / 2;
    void (*spot)(dv_canvas *, int, unsigned long, unsigned long, int, int,
                 int, int, long) = c->spot;
    int k;

    c->spot = 0; /* their pictures stand still */
    for (k = 0; k < t->rows; ++k, y += DV_TRAY_ROW_H) {
        const dv_tray_row *r = &t->row[k];

        if (!dv_seen(c, x, y, pw, DV_TRAY_ROW_H)) {
            continue;
        }
        if (t->over == DV_TRAY_AT_ROW + k) {
            dv_round(c, x + DV_TRAY_PAD, y, pw - 2 * DV_TRAY_PAD - 4,
                     DV_TRAY_ROW_H, 8, 8, 8, 8, DV_C_OVER, 255);
        }
        dv_tray_still(c, r->set > 0 ? &t->icon[r->set] : &r->icon,
                      x + DV_TRAY_PAD + 6, y + 6, DV_TRAY_ROW_H - 12);
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_FG, left,
                          y + gap + c->ascent[DV_FONT_BOLD], r->title, room);
        (void)dv_text_cut(c, DV_FONT_SMALL, DV_C_SUB, left,
                          y + gap + c->height[DV_FONT_BOLD] +
                              c->ascent[DV_FONT_SMALL],
                          r->line, room);
    }
    c->spot = spot;
}

void dv_tray_paint(dv_canvas *c, const dv_tray *t, int x, int y, int pw,
                   int ph)
{
    int top;
    int h = dv_tray_inner(t, ph, &top);
    int cw = dv_tray_cell_w(t);
    int ch = dv_tray_cell_h(t);
    int k;

    y += top;
    if (dv_tray_plain(t)) {
        dv_emoji_panel_paint(c, &t->emoji, x, y, pw, h);
        return;
    }
    top = y - t->scroll;
    if (t->say[0] != '\0') {
        unsigned long n = (unsigned long)strlen(t->say);
        int w = dv_text_width(c, DV_FONT_TEXT, t->say, n);

        w = w > pw - 24 ? pw - 24 : w;
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + (pw - w) / 2,
                          y + h / 2, t->say, pw - 24);
    }
    if (t->find[0] != '\0') {
        dv_tray_rows(c, t, x, top, pw);
    } else if (t->tab != DV_TRAY_GIFS) {
        int base = top + (DV_TRAY_TITLE_H - c->height[DV_FONT_BOLD]) / 2 +
                   c->ascent[DV_FONT_BOLD];
        int room = pw - 2 * DV_TRAY_PAD - 16;

        if (t->tab == DV_TRAY_STICKERS && t->add != 0) {
            unsigned long n = (unsigned long)strlen(t->add);
            int w = dv_text_width(c, DV_FONT_BOLD, t->add, n);

            w = w > pw / 2 - DV_SCROLL_W - 8 ? pw / 2 - DV_SCROLL_W - 8 : w;
            (void)dv_text_cut(c, DV_FONT_BOLD,
                              t->over == DV_TRAY_AT_ADD ? DV_C_FG
                                                        : DV_C_ACTIVE_TEXT,
                              x + pw - DV_SCROLL_W - 8 - w, base, t->add, w);
            room -= w + 8;
        }
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_SUB, x + DV_TRAY_PAD + 8,
                          base, t->title, room);
    }
    top += dv_tray_head(t);
    for (k = 0; k < t->cells; ++k) {
        const dv_tray_cell *cell = &t->cell[k];
        int cx = x + DV_TRAY_PAD + k % dv_tray_cols(t) * cw;
        int cy = top + k / dv_tray_cols(t) * ch;

        if (!dv_seen(c, cx, cy, cw, ch)) {
            continue;
        }
        if (t->tab != DV_TRAY_GIFS) {
            void (*spot)(dv_canvas *, int, unsigned long, unsigned long, int,
                         int, int, int, long) = c->spot;

            if (t->over == k) {
                dv_round(c, cx, cy, cw, ch, 8, 8, 8, 8, DV_C_OVER, 255);
            } else {
                c->spot = 0; /* the one under the mouse alone moves */
            }
            dv_tray_still(c, cell, cx + 4, cy + 4, cw - 8);
            c->spot = spot;
            continue;
        }
        dv_tray_tile(c, cell, cx + 2, cy + 2, cw - 4, ch - 4, t->over == k);
    }
    dv_scroll_paint(c, x, y, pw, h, dv_tray_total(t), t->scroll, 0,
                    DV_C_BG);
}
