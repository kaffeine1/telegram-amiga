/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The third column: what there is to know of a chat, or of a person, and
 * the lists it leads to. The caller says what the rows are; their places
 * and their looks are here.
 */

#include "dv.h"
#include "tg_qr.h"

#include <stdlib.h>
#include <string.h>

#define DV_INFO_TEXT_X 79
#define DV_INFO_RIGHT 20
#define DV_INFO_ICON_X 34 /* the middle of an icon */
#define DV_INFO_COVER_H 108
#define DV_INFO_COVER_PHOTO 72
#define DV_INFO_PERSON_H 54
#define DV_INFO_PERSON_PHOTO 42
#define DV_INFO_QR_SIDE 260
#define DV_INFO_GAP_H 24
#define DV_INFO_GAP_BAR 10
#define DV_INFO_SWITCH_W 34
#define DV_INFO_SWITCH_H 14
#define DV_INFO_SHOT_GAP 4

/* The side of a picture in a row of three. */
static int dv_info_shot_edge(int w)
{
    return (w - 4 * DV_INFO_SHOT_GAP) / DV_INFO_SHOTS_MAX;
}

/* How high they are: as a square, or as a story is in Telegram Desktop. */
static int dv_info_shot_h(const dv_info_row *row, int edge)
{
    if (row->kind == DV_INFO_GIFTS) {
        return dv_gift_h(edge);
    }
    return row->tall ? edge * 145 / 100 : edge;
}

static int dv_info_row_height(dv_canvas *c, const dv_info_row *row, int w)
{
    int line = c->height[DV_FONT_TEXT];

    switch (row->kind) {
    case DV_INFO_COVER: return DV_INFO_COVER_H;
    case DV_INFO_GAP: return DV_INFO_GAP_H;
    case DV_INFO_TABS:
    case DV_INFO_TITLE: return 44;
    case DV_INFO_MONTH: return c->height[DV_FONT_BOLD] + 14;
    case DV_INFO_PERSON: return DV_INFO_PERSON_H;
    case DV_INFO_HIT:
    case DV_INFO_TILE: return DV_INFO_PERSON_H;
    case DV_INFO_GIFTS:
    case DV_INFO_SHOTS:
        return dv_info_shot_h(row, dv_info_shot_edge(w)) + DV_INFO_SHOT_GAP;
    case DV_INFO_QR: return DV_INFO_QR_SIDE + 40;
    case DV_INFO_PAPER: return w * 9 / 8;
    case DV_INFO_FIELD:
        return 9 + line + 9 +
               dv_text_block(c, DV_C_FG, DV_C_ACTIVE_TEXT, 0, 0,
                             w - DV_INFO_TEXT_X - DV_INFO_RIGHT, row->text,
                             0);
    default: return line + 20;
    }
}

/* How much of a tile's right end belongs to what is pressed there. */
static int dv_info_act_width(dv_canvas *c, const dv_info_row *row)
{
    if (row->act == 0) {
        return 0;
    }
    return DV_INFO_RIGHT + 8 +
           (row->value[0] == '\0'
                ? dv_icon_size(DV_ICON_CLOSE)
                : 24 + dv_text_width(c, DV_FONT_BOLD, row->value,
                                     (unsigned long)strlen(row->value)));
}

int dv_info_layout(dv_canvas *c, dv_info *info, int w)
{
    int y = 0;
    int k;

    for (k = 0; k < info->count; ++k) {
        info->row[k].y = y;
        info->row[k].h = dv_info_row_height(c, &info->row[k], w);
        info->row[k].act_w = dv_info_act_width(c, &info->row[k]);
        y += info->row[k].h;
    }
    info->total = y + 8;
    return info->total;
}

/* A place is a row's number and, for the pictures and the tabs, which of
   them; 1 = what is at the right of a tile. */
int dv_info_at(const dv_info *info, int w, int x, int y)
{
    int k;

    for (k = 0; k < info->count; ++k) {
        const dv_info_row *row = &info->row[k];

        if (y >= row->y && y < row->y + row->h) {
            if (row->kind == DV_INFO_SHOTS || row->kind == DV_INFO_GIFTS) {
                int cell = (x - DV_INFO_SHOT_GAP / 2) /
                           (dv_info_shot_edge(w) + DV_INFO_SHOT_GAP);

                return x >= DV_INFO_SHOT_GAP / 2 && cell < row->shots
                           ? k * DV_INFO_SHOTS_MAX + cell
                           : -1;
            }
            if (row->kind == DV_INFO_COVER &&
                (x < 19 || x >= 19 + DV_INFO_COVER_PHOTO || y < row->y + 18 ||
                 y >= row->y + 18 + DV_INFO_COVER_PHOTO)) {
                return -1; /* only the picture */
            }
            if (row->kind == DV_INFO_TABS) {
                return k * DV_INFO_SHOTS_MAX + (x < 0 ? 0 : x * 3 / w);
            }
            if (row->act != 0 && x >= w - row->act_w) {
                return k * DV_INFO_SHOTS_MAX + 1;
            }
            return row->id != 0 ? k * DV_INFO_SHOTS_MAX : -1;
        }
    }
    return -1;
}

int dv_info_id(const dv_info *info, int place)
{
    const dv_info_row *row;

    if (place < 0 || place / DV_INFO_SHOTS_MAX >= info->count) {
        return 0;
    }
    row = &info->row[place / DV_INFO_SHOTS_MAX];
    place %= DV_INFO_SHOTS_MAX;
    return row->kind == DV_INFO_SHOTS  ? row->shot[place].id
           : row->kind == DV_INFO_GIFTS ? row->gift[place].id
           : row->kind == DV_INFO_TABS ? row->id + place
           : place == 1                ? row->act
                                       : row->id;
}

/* The month that stays at the top, scrolled so far: its row, or -1; and
   where it is, above the top when the next one pushes it away. */
static int dv_info_month(const dv_info *info, int scroll, int *top)
{
    int found = -1;
    int k;

    *top = 0;
    for (k = 0; k < info->count; ++k) {
        const dv_info_row *row = &info->row[k];

        if (row->kind != DV_INFO_MONTH) {
            continue;
        }
        if (row->y > scroll) {
            if (found >= 0 && row->y - scroll < info->row[found].h) {
                *top = row->y - scroll - info->row[found].h;
            }
            break;
        }
        found = k;
    }
    return found;
}

int dv_info_seen_at(const dv_info *info, int w, int x, int y, int scroll)
{
    int top;
    int k = dv_info_month(info, scroll, &top);

    return k >= 0 && y < top + info->row[k].h
               ? -1
               : dv_info_at(info, w, x, y + scroll);
}

static const unsigned char *dv_info_picture(dv_canvas *c,
                                            const dv_info_shot *shot,
                                            int edge, int high)
{
    static tg_gui_message m; /* what pictures are asked for by */

    if (shot == 0 || shot->w <= 0 || shot->h <= 0 || c->photo == 0) {
        return 0;
    }
    m.has_photo = 1;
    m.photo_id_hi = shot->id_hi;
    m.photo_id_lo = shot->id_lo;
    m.photo_width = (unsigned long)shot->w;
    m.photo_height = (unsigned long)shot->h;
    return c->photo(c, &m, edge, high);
}

/* Its colours at (x, y), with the pattern as far as it is here: its own
   pixels, or the still. 0 = no memory. */
static int dv_info_paper(dv_canvas *c, const dv_info_shot *shot, int x,
                         int y, int w, int h)
{
    static tg_gui_message m;
    dv_paper p = *shot->paper;
    unsigned char *rgb = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
    unsigned char *mask = 0;

    if (rgb == 0) {
        return 0;
    }
    if (p.pattern && p.pixels == 0 && shot->w > 0 && shot->h > 0 &&
        c->sticker != 0) {
        int wide = (int)((long)shot->w * h / shot->h);
        const unsigned char *argb;
        long k;

        m.photo_id_hi = shot->id_hi;
        m.photo_id_lo = shot->id_lo;
        wide = wide < 1 ? 1 : wide > 2 * h ? 2 * h : wide;
        argb = c->sticker(c, &m, wide, h);
        mask = argb != 0 ? (unsigned char *)malloc((size_t)wide * (size_t)h)
                         : 0;
        for (k = 0L; mask != 0 && k < (long)wide * h; ++k) {
            mask[k] = argb[4L * k];
        }
        p.pixels = mask;
        p.w = wide;
        p.h = h;
    }
    dv_paper_draw(rgb, w, h, &p);
    c->rgb(c, x, y, w, h, rgb, w * 3);
    free(mask);
    free(rgb);
    return 1;
}

/* A message as it will look there, at the side it stands on. */
static int dv_info_bubble(dv_canvas *c, const char *text, int out, int x,
                          int y, int w)
{
    int most = w * 3 / 4 - 22;
    int tw = dv_text_block_width(c, most, text);
    int th = dv_text_block(c, DV_C_FG, DV_C_FG, 0, 0, most, text, 0);
    int left = out ? x + w - tw - 22 - 10 : x + 10;

    dv_round(c, left, y + 1, tw + 22, th + 14, 10, 10, out ? 4 : 10,
             out ? 10 : 4, out ? DV_C_OUT_SHADOW : DV_C_IN_SHADOW, 70);
    dv_round(c, left, y, tw + 22, th + 14, 10, 10, out ? 4 : 10,
             out ? 10 : 4, out ? DV_C_OUT : DV_C_IN, 255);
    (void)dv_text_block(c, DV_C_FG, DV_C_FG, left + 11, y + 7, most, text, 1);
    return th + 14;
}

/* A wallpaper with two messages before it. */
static void dv_info_preview(dv_canvas *c, const dv_info_row *row, int x,
                            int y, int w)
{
    const dv_info_shot *shot = &row->shot[0];
    const unsigned char *rgb = 0;
    int high = 0;

    if (dv_paper_is(shot->paper)) {
        (void)dv_info_paper(c, shot, x, y, w, row->h);
    } else {
        rgb = dv_info_picture(c, shot, w, row->h);
        if (rgb != 0) {
            c->rgb(c, x, y, w, row->h, rgb, w * 3);
        } else {
            c->fill(c, x, y, w, row->h, DV_C_HOLE);
        }
    }
    if (shot->dress != 0) {
        dv_dress_begin(shot->dress, 0, 1, 2);
    }
    high = dv_info_bubble(c, row->text, 0, x, y + row->h / 2, w);
    dv_dress_end();
    if (shot->dress != 0) {
        dv_dress_begin(shot->dress, 1, 1, 2);
    }
    (void)dv_info_bubble(c, row->sub, 1, x, y + row->h / 2 + high + 10, w);
    dv_dress_end();
}

/* It is one of those chosen: a tick, its middle there. */
static void dv_info_tick(dv_canvas *c, int x, int y)
{
    int half = dv_icon_size(DV_ICON_CHECK) / 2;

    dv_round(c, x - 10, y - 10, 20, 20, 10, 10, 10, 10, DV_C_BG, 255);
    dv_round(c, x - 8, y - 8, 16, 16, 8, 8, 8, 8, DV_C_ACTIVE, 255);
    dv_icon(c, DV_ICON_CHECK, x - half, y - half, DV_C_ON);
}

/* A chat's look, w x h at (x, y): a message of each, and its emoji; or only
   its words. */
static void dv_info_look(dv_canvas *c, const dv_info_shot *shot, int x,
                         int y, int w, int h)
{
    int bar = w * 6 / 10;
    int line = c->height[DV_FONT_TEXT];
    int own;

    if (shot->dress == 0) {
        int high = dv_text_block(c, DV_C_FG, DV_C_FG, 0, 0, w - 12,
                                 shot->words, 0);
        int wide = dv_text_block_width(c, w - 12, shot->words);

        (void)dv_text_block(c, DV_C_FG, DV_C_FG, x + (w - wide) / 2,
                            y + (h - high) / 2, w - 12, shot->words, 1);
        return;
    }
    for (own = 0; own < 2; ++own) {
        dv_dress_begin(shot->dress, own, 1, 2);
        dv_round(c, own ? x + w - bar - 8 : x + 8, y + 12 + own * 28, bar, 20,
                 10, 10, own ? 3 : 10, own ? 10 : 3,
                 own ? DV_C_OUT : DV_C_IN, 255);
        dv_dress_end();
    }
    (void)dv_text(c, DV_FONT_TEXT, 0xffffffUL,
                  x + (w - dv_text_width(c, DV_FONT_TEXT, shot->words,
                                         (unsigned long)strlen(
                                             shot->words))) / 2,
                  y + h - line - 12 + c->ascent[DV_FONT_TEXT], shot->words,
                  (unsigned long)strlen(shot->words));
}

/* `over`: which picture the mouse is on, -1 = none. */
static void dv_info_shots(dv_canvas *c, const dv_info_row *row, int x, int y,
                          int w, int over)
{
    int edge = dv_info_shot_edge(w);
    int high = dv_info_shot_h(row, edge);
    int k;

    c->fill(c, x, y, w, row->h, DV_C_BG);
    y += DV_INFO_SHOT_GAP;
    for (k = 0; k < row->shots; ++k) {
        const dv_info_shot *shot = &row->shot[k];
        int left = x + DV_INFO_SHOT_GAP + k * (edge + DV_INFO_SHOT_GAP);
        const unsigned char *rgb =
            shot->paper != 0 ? 0 : dv_info_picture(c, shot, edge, high);

        if (shot->paper != 0 &&
            dv_info_paper(c, shot, left, y, edge, high)) {
            ; /* it is there */
        } else if (rgb != 0) {
            c->rgb(c, left, y, edge, high, rgb, edge * 3);
        } else {
            c->fill(c, left, y, edge, high, DV_C_OVER);
        }
        if (shot->words != 0) {
            dv_info_look(c, shot, left, y, edge, high);
        }
        if (k == over) {
            dv_blend(c, left, y, edge, high, 0x000000UL, 40);
        }
        if (shot->label[0] != '\0') {
            unsigned long n = (unsigned long)strlen(shot->label);
            int lw = dv_text_width(c, DV_FONT_TEXT, shot->label, n);
            int lh = c->height[DV_FONT_TEXT] + 2;
            int ly = y + high - lh - 5;

            dv_round(c, left + 5, ly, lw + 10, lh, 6, 6, 6, 6, 0x000000UL,
                     120);
            (void)dv_text(c, DV_FONT_TEXT, 0xffffffUL, left + 10,
                          ly + 1 + c->ascent[DV_FONT_TEXT], shot->label, n);
        }
        if (shot->on) {
            dv_blend(c, left, y, edge, high, 0x000000UL, 60);
            dv_info_tick(c, left + edge - 16, y + 16);
        }
    }
}

static void dv_info_icon(dv_canvas *c, int icon, int x, int y, int h,
                         unsigned long rgb)
{
    int size;

    if (icon < 0) {
        return; /* a title without one */
    }
    size = dv_icon_size(icon);
    dv_icon(c, icon, x + DV_INFO_ICON_X - size / 2, y + (h - size) / 2, rgb);
}

void dv_switch(dv_canvas *c, int x, int y, int on)
{
    int r = DV_INFO_SWITCH_H / 2;
    unsigned long rgb = on ? DV_C_ACTIVE : DV_C_MUTED;
    int at = on ? x + DV_INFO_SWITCH_W - 18 : x;

    dv_round(c, x, y, DV_INFO_SWITCH_W, DV_INFO_SWITCH_H, r, r, r, r, rgb,
             255);
    dv_round(c, at, y - 2, 18, 18, 9, 9, 9, 9, rgb, 255);
    dv_round(c, at + 2, y, 14, 14, 7, 7, 7, 7, DV_C_BG, 255);
}

/* Dark on white whatever the colours, or no phone reads it. */
static void dv_info_qr(dv_canvas *c, const char *text, int x, int y, int w)
{
    static tg_qr_code code;
    static char of[TG_QR_MAX_BYTES + 1]; /* what the code is of */
    unsigned long n = (unsigned long)strlen(text);
    int side = DV_INFO_QR_SIDE;
    int module;
    int i;
    int j;

    if (n == 0UL || n > TG_QR_MAX_BYTES) {
        return;
    }
    if (strcmp(of, text) != 0) {
        of[0] = '\0';
        if (tg_qr_encode((const unsigned char *)text, n, -1, &code) != 0) {
            return;
        }
        strcpy(of, text);
    }
    x += (w - side) / 2;
    dv_round(c, x, y, side, side, 12, 12, 12, 12, 0xffffffUL, 255);
    module = side / (code.size + 8); /* four modules of white around it */
    x += (side - module * code.size) / 2;
    y += (side - module * code.size) / 2;
    for (j = 0; j < code.size; ++j) {
        for (i = 0; i < code.size; ++i) {
            int run = 0;

            while (i + run < code.size && tg_qr_dark(&code, i + run, j)) {
                ++run;
            }
            if (run > 0) {
                c->fill(c, x + i * module, y + j * module, run * module,
                        module, 0x000000UL);
                i += run - 1;
            }
        }
    }
}

/* A round sample of one colour, or of two halves, a third in the middle. */
static void dv_info_swatch(dv_canvas *c, const dv_info_row *row, int x, int y)
{
    int half = DV_INFO_PERSON_PHOTO / 2;

    if (row->rgbs > 1 &&
        (row->rgb[0] == DV_C_BG || row->rgb[1] == DV_C_BG)) {
        /* a line around what would be lost on the ground */
        dv_round(c, x - 1, y - 1, 2 * half + 2, 2 * half + 2, half + 1,
                 half + 1, half + 1, half + 1, DV_C_SUB, 255);
    }
    dv_round(c, x, y, 2 * half, 2 * half, half, half, half, half, row->rgb[0],
             255);
    if (row->rgbs > 1) {
        dv_round(c, x + half, y, half, 2 * half, 0, half, half, 0,
                 row->rgb[1], 255);
    }
    if (row->rgbs > 2) {
        dv_round(c, x + half - 9, y + half - 9, 18, 18, 9, 9, 9, 9,
                 row->rgb[2], 255);
    }
}

static void dv_info_marks(const dv_info_row *row, dv_marks *m)
{
    memset(m, 0, sizeof(*m));
    if (row->who != 0) {
        m->is_user = row->who == DV_WHO_PERSON;
        m->id_hi = row->id_hi;
        m->id_lo = row->id_lo;
    }
    m->rgb = DV_C_ACTIVE;
    m->seal = DV_C_ACTIVE;
    m->tick = DV_C_ON;
}

/* The names of the lists side by side, a line under the one on show;
   `over` as dv_info_row_paint's. */
static void dv_info_tabs(dv_canvas *c, const dv_info_row *row, int x, int y,
                         int w, int over)
{
    const char *name = row->text;
    int base = y + (row->h - c->height[DV_FONT_BOLD]) / 2 +
               c->ascent[DV_FONT_BOLD];
    int k;

    for (k = 0; k < 3; ++k) {
        unsigned long n = (unsigned long)strcspn(name, "\n");
        int left = x + k * w / 3;
        int right = x + (k + 1) * w / 3;
        int tw;

        while (n > 0UL && dv_text_width(c, DV_FONT_BOLD, name, n) >
                              right - left - 6) {
            --n; /* a long word in a narrow box */
        }
        tw = dv_text_width(c, DV_FONT_BOLD, name, n);
        (void)dv_text(c, DV_FONT_BOLD,
                      k == row->on      ? DV_C_ACTIVE_TEXT
                      : k == over - 1   ? DV_C_FG
                                        : DV_C_SUB,
                      (left + right - tw) / 2, base, name, n);
        if (k == row->on) {
            dv_round(c, (left + right - tw) / 2, y + row->h - 4, tw, 3, 1, 1,
                     0, 0, DV_C_ACTIVE, 255);
        }
        name += strcspn(name, "\n");
        name += *name == '\n';
    }
    c->fill(c, x, y + row->h - 1, w, 1, DV_C_LINE);
}

/* What is pressed at the right of a tile. */
static void dv_info_act(dv_canvas *c, const dv_info_row *row, int x, int y,
                        int w, int over)
{
    int size = dv_icon_size(DV_ICON_CLOSE);
    int bh = c->height[DV_FONT_BOLD] + 10;
    int bw = row->act_w - DV_INFO_RIGHT - 8;

    if (row->value[0] == '\0') {
        dv_icon(c, DV_ICON_CLOSE, x + w - DV_INFO_RIGHT - size,
                y + (row->h - size) / 2, over ? DV_C_DRAFT : DV_C_ICON);
        return;
    }
    x += w - DV_INFO_RIGHT - bw;
    y += (row->h - bh) / 2;
    dv_round(c, x, y, bw, bh, bh / 2, bh / 2, bh / 2, bh / 2, DV_C_ACTIVE,
             over ? 220 : 255);
    (void)dv_text(c, DV_FONT_BOLD, DV_C_ON, x + 12,
                  y + 5 + c->ascent[DV_FONT_BOLD], row->value,
                  (unsigned long)strlen(row->value));
}

static void dv_info_two_lines(dv_canvas *c, const dv_info_row *row, int x,
                              int y, int right)
{
    dv_marks marks;
    int bold = row->sub != 0 && row->sub[0] != '\0'
                   ? 11
                   : (DV_INFO_PERSON_H - c->height[DV_FONT_BOLD]) / 2;

    if (row->act == 0) {
        right -= dv_role_paint(c, row->value, row->role, DV_C_SUB, right,
                               y + bold, (right - x) * 2 / 3, 1);
    }
    dv_info_marks(row, &marks);
    right -= dv_marks_paint(c, &marks, 0, 0, 0);
    x += dv_text_cut(c, DV_FONT_BOLD, DV_C_FG, x,
                     y + bold + c->ascent[DV_FONT_BOLD], row->text,
                     right - x);
    (void)dv_marks_paint(c, &marks, x,
                         y + bold + c->ascent[DV_FONT_BOLD] / 2 + 1, 1);
}

/* What a click does with a file, in a circle: a sound is played, one on
   its way is given up. */
static void dv_info_file(dv_canvas *c, const dv_info_row *row, int x, int y)
{
    int d = DV_INFO_PERSON_PHOTO;
    int busy = row->file > DV_FILE_WAITS;
    int icon = busy ? DV_ICON_CLOSE
               : row->sound == 2 ? DV_ICON_PAUSE
                                 : DV_ICON_PLAY;
    int size = dv_icon_size(icon);

    dv_round(c, x, y, d, d, d / 2, d / 2, d / 2, d / 2, DV_C_ACTIVE, 255);
    dv_icon(c, icon, x + (d - size) / 2, y + (d - size) / 2, DV_C_ON);
    if (busy) {
        dv_arc(c, x, y, d, row->percent, DV_C_ON);
    }
}

/* The file's picture, or a square with its suffix or a site's initial. */
static void dv_info_tile(dv_canvas *c, const dv_info_row *row, int x, int y)
{
    static const unsigned long tint[4] = {0x4aa3e0UL, 0xe8a33dUL, 0xe06a5cUL,
                                          0x5fb760UL};
    int size = DV_INFO_PERSON_PHOTO;
    const unsigned char *rgb;
    unsigned long n = (unsigned long)strlen(row->tile);
    int font = n > 3UL ? DV_FONT_TEXT : DV_FONT_BOLD;

    if (row->sound || row->file > DV_FILE_WAITS) {
        dv_info_file(c, row, x, y);
        return;
    }
    if (row->shot != 0 && row->shot->sticker) {
        static dv_tray_cell cell;

        cell.id_hi = row->shot->id_hi;
        cell.id_lo = row->shot->id_lo;
        cell.w = row->shot->w;
        cell.h = row->shot->h;
        strcpy(cell.label, row->tile);
        dv_tray_still(c, &cell, x, y, size);
        return;
    }
    rgb = dv_info_picture(c, row->shot, size, size);

    if (rgb != 0) {
        dv_picture_round(c, x, y, size, size, 6, 6, 6, 6, rgb);
        return;
    }
    dv_round(c, x, y, size, size, 6, 6, 6, 6,
             tint[(unsigned int)row->color & 3U], 255);
    if (row->icon >= 0) {
        int icon = dv_icon_size(row->icon);

        dv_icon(c, row->icon, x + (size - icon) / 2, y + (size - icon) / 2,
                0xffffffUL);
        return;
    }
    (void)dv_text(c, font, 0xffffffUL,
                  x + (size - dv_text_width(c, font, row->tile, n)) / 2,
                  y + (size - c->height[font]) / 2 + c->ascent[font],
                  row->tile, n);
}

/* `over`: 0 = the mouse is not on it, else 1 + which picture of it. */
static void dv_info_row_paint(dv_canvas *c, const dv_info_row *row, int x,
                              int y, int w, int over)
{
    int right = x + w - DV_INFO_RIGHT;
    int left = x + DV_INFO_TEXT_X;
    int base = y + (row->h - c->height[DV_FONT_TEXT]) / 2 +
               c->ascent[DV_FONT_TEXT];
    unsigned long rgb = row->kind == DV_INFO_DANGER ? DV_C_DRAFT
                        : row->kind == DV_INFO_MORE ? DV_C_ACTIVE_TEXT
                                                    : DV_C_FG;

    if (row->kind == DV_INFO_SHOTS) {
        dv_info_shots(c, row, x, y, w, over - 1);
        return;
    }
    if (row->kind == DV_INFO_GIFTS) {
        int edge = dv_info_shot_edge(w);
        int k;

        c->fill(c, x, y, w, row->h, DV_C_BG);
        for (k = 0; k < row->shots; ++k) {
            dv_gift_paint(c, &row->gift[k],
                          x + DV_INFO_SHOT_GAP + k * (edge + DV_INFO_SHOT_GAP),
                          y + DV_INFO_SHOT_GAP, edge, k == over - 1);
        }
        return;
    }
    if (row->kind == DV_INFO_PAPER) {
        dv_info_preview(c, row, x, y, w);
        return;
    }
    if (row->kind == DV_INFO_TABS) {
        c->fill(c, x, y, w, row->h, DV_C_BG);
        dv_info_tabs(c, row, x, y, w, over);
        return;
    }
    c->fill(c, x, y, w, row->h,
            over && row->kind != DV_INFO_COVER ? DV_C_OVER : DV_C_BG);
    switch (row->kind) {
    case DV_INFO_COVER: {
        dv_marks marks;
        int line = y + (row->sub != 0 && row->sub[0] != '\0'
                            ? 31
                            : 54 - c->height[DV_FONT_TITLE] / 2) +
                   c->ascent[DV_FONT_TITLE];
        int used;

        if (row->icon >= 0) { /* the saved messages' */
            int size = dv_icon_size(row->icon);
            int half = DV_INFO_COVER_PHOTO / 2;

            dv_round(c, x + 19, y + 18, DV_INFO_COVER_PHOTO,
                     DV_INFO_COVER_PHOTO, half, half, half, half, DV_C_ACTIVE,
                     255);
            dv_icon(c, row->icon, x + 19 + half - size / 2,
                    y + 18 + half - size / 2, DV_C_ON);
        } else {
            dv_userpic(c, x + 19, y + 18, DV_INFO_COVER_PHOTO, row->color,
                       row->initials, row->id_hi, row->id_lo);
        }
        dv_info_marks(row, &marks);
        marks.verified = row->on; /* by Telegram */
        marks.both = 1;
        used = dv_text_cut(c, DV_FONT_TITLE, DV_C_BOLD, x + 109, line,
                           row->text,
                           right - x - 109 -
                               dv_marks_paint(c, &marks, 0, 0, 0));
        (void)dv_marks_paint(c, &marks, x + 110 + used,
                             line - c->ascent[DV_FONT_TITLE] / 2 + 1, 1);
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + 109,
                          y + 34 + c->height[DV_FONT_TITLE] +
                              c->ascent[DV_FONT_TEXT],
                          row->sub != 0 ? row->sub : "", right - x - 109);
        break;
    }
    case DV_INFO_GAP:
        c->fill(c, x, y + (DV_INFO_GAP_H - DV_INFO_GAP_BAR) / 2, w,
                DV_INFO_GAP_BAR, DV_C_OVER);
        break;
    case DV_INFO_FIELD: {
        int h;

        if (row->icon >= 0) {
            dv_info_icon(c, row->icon, x, y, 9 + 2 * c->height[DV_FONT_TEXT],
                         DV_C_ICON);
        }
        h = dv_text_block(c, row->id != 0 ? DV_C_ACTIVE_TEXT : DV_C_FG,
                          DV_C_ACTIVE_TEXT, left, y + 9,
                          right - left, row->text, 1);
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left,
                          y + 11 + h + c->ascent[DV_FONT_TEXT],
                          row->sub != 0 ? row->sub : "", right - left);
        break;
    }
    case DV_INFO_QR:
        dv_info_qr(c, row->text, x, y + 20, w);
        break;
    case DV_INFO_TITLE:
        if (row->icon == -1) { /* over a part of the settings */
            left = x + 23;
        } else {
            dv_info_icon(c, row->icon, x, y, row->h, DV_C_ICON);
        }
        (void)dv_text_cut(c, DV_FONT_BOLD,
                          row->icon == -1 ? DV_C_ACTIVE_TEXT : DV_C_BOLD, left,
                          y + (row->h - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          row->text, right - left - 24);
        if (row->id != 0) {
            int size = dv_icon_size(DV_ICON_SEARCH);

            dv_icon(c, DV_ICON_SEARCH, right - size,
                    y + (row->h - size) / 2, DV_C_ICON);
        }
        break;
    case DV_INFO_MONTH:
        c->fill(c, x, y, w, row->h, DV_C_BG);
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x + 18,
                          y + 7 + c->ascent[DV_FONT_BOLD], row->value,
                          right - x - 18);
        break;
    case DV_INFO_PERSON:
        if (row->icon >= 0) { /* the saved messages' */
            int size = dv_icon_size(row->icon);
            int half = DV_INFO_PERSON_PHOTO / 2;

            dv_round(c, x + 18, y + 6, 2 * half, 2 * half, half, half, half,
                     half, DV_C_ACTIVE, 255);
            dv_icon(c, row->icon, x + 18 + half - size / 2,
                    y + 6 + half - size / 2, DV_C_ON);
        } else if (row->rgbs > 0) {
            dv_info_swatch(c, row, x + 18, y + 6);
        } else {
            dv_userpic(c, x + 18, y + 6, DV_INFO_PERSON_PHOTO, row->color,
                       row->initials, row->id_hi, row->id_lo);
        }
        if (row->online) {
            dv_online(c, x + 18, y + 6, DV_INFO_PERSON_PHOTO,
                      over ? DV_C_OVER : DV_C_BG);
        }
        if (row->on) { /* chosen */
            dv_info_tick(c, x + 54, y + 42);
        }
        dv_info_two_lines(c, row, left, y, right);
        (void)dv_text_cut(c, DV_FONT_TEXT,
                          row->online ? DV_C_ACTIVE_TEXT : DV_C_SUB, left,
                          y + 31 + c->ascent[DV_FONT_TEXT],
                          row->sub != 0 ? row->sub : "", right - left);
        break;
    case DV_INFO_TILE:
        dv_info_tile(c, row, x + 18, y + 6);
        if (row->act != 0) {
            dv_info_act(c, row, x, y, w, over == 2);
            right = x + w - row->act_w;
        }
        if (row->on) {
            dv_info_tick(c, x + 54, y + 42);
        }
        dv_info_two_lines(c, row, left, y, right);
        if (row->file == 1 + DV_FILE_THERE) { /* a click brings it here */
            int size = dv_icon_size(DV_ICON_SAVE);

            dv_icon(c, DV_ICON_SAVE, right - size,
                    y + 31 + (c->height[DV_FONT_TEXT] - size) / 2, DV_C_ICON);
            right -= size + 8;
        }
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left,
                          y + 31 + c->ascent[DV_FONT_TEXT], row->sub,
                          right - left);
        break;
    case DV_INFO_HIT:
        dv_info_two_lines(c, row, x + 20, y, right);
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + 20,
                          y + 31 + c->ascent[DV_FONT_TEXT],
                          row->sub != 0 ? row->sub : "",
                          right - x - 20 - (row->on ? 24 : 0));
        if (row->on) {
            dv_info_tick(c, right - 10, y + 42);
        }
        break;
    default:
        if (row->icon >= 0) {
            dv_info_icon(c, row->icon, x, y, row->h,
                         row->kind == DV_INFO_DANGER ? DV_C_DRAFT
                                                     : DV_C_ICON);
        } else if (row->icon != DV_INFO_NO_ICON) {
            left = x + 23;
        }
        if (row->kind == DV_INFO_SWITCH) {
            right -= DV_INFO_SWITCH_W;
            dv_switch(c, right, y + (row->h - DV_INFO_SWITCH_H) / 2,
                           row->on);
            right -= 8;
        } else if (row->rgbs > 0) { /* a colour in place of a word */
            right -= 18;
            dv_round(c, right, y + (row->h - 18) / 2, 18, 18, 9, 9, 9, 9,
                     row->rgb[0], 255);
            right -= 8;
        } else if (row->value[0] != '\0') {
            unsigned long n = (unsigned long)strlen(row->value);
            int vw = dv_text_width(c, DV_FONT_TEXT, row->value, n);
            int most = right - left -
                       dv_text_width(c, DV_FONT_TEXT, row->text,
                                     (unsigned long)strlen(row->text)) - 16;

            most = most < (right - left) / 2 ? (right - left) / 2 : most;
            vw = vw > most ? most : vw;
            right -= vw;
            (void)dv_text_cut(c, DV_FONT_TEXT,
                              row->on ? DV_C_ACTIVE_TEXT : DV_C_SUB, right,
                              base, row->value, vw);
            right -= 8;
        }
        (void)dv_text_cut(c, DV_FONT_TEXT, rgb, left, base, row->text,
                          right - left);
        break;
    }
}

void dv_info_paint(dv_canvas *c, const dv_info *info, int x, int y, int w,
                   int h, int scroll, int over)
{
    int end = 0;
    int month;
    int at;
    int k;

    for (k = 0; k < info->count; ++k) {
        const dv_info_row *row = &info->row[k];
        int top = y + row->y - scroll;

        end = row->y + row->h - scroll;
        if (dv_seen(c, x, top, w, row->h)) {
            dv_info_row_paint(c, row, x, top, w,
                              over >= 0 && k == over / DV_INFO_SHOTS_MAX
                                  ? 1 + over % DV_INFO_SHOTS_MAX
                                  : 0);
        }
    }
    end = end < 0 ? 0 : end;
    if (end < h) {
        c->fill(c, x, y + end, w, h - end, DV_C_BG);
    }
    month = dv_info_month(info, scroll, &at);
    if (month >= 0 && dv_seen(c, x, y + at, w, info->row[month].h)) {
        dv_info_row_paint(c, &info->row[month], x, y + at, w, 0);
    }
}

void dv_info_top_paint(dv_canvas *c, const char *title, int back, int x,
                       int y, int w, int over)
{
    int size = dv_icon_size(DV_ICON_CLOSE);
    int left = x + 24;
    int picks = (back & DV_INFO_WITH_PICKS) != 0;
    int find = picks                      ? 2 * DV_INFO_FIND_W
               : back & DV_INFO_WITH_FIND ? DV_INFO_FIND_W
                                          : 0;

    c->fill(c, x, y, w, DV_TOP_H - 1, DV_C_BG);
    c->fill(c, x, y + DV_TOP_H - 1, w, 1, DV_C_LINE);
    if (back & DV_INFO_WITH_BACK) {
        int bs = dv_icon_size(DV_ICON_BACK);

        dv_icon(c, DV_ICON_BACK, x + (DV_INFO_BACK_W - bs) / 2,
                y + (DV_TOP_H - bs) / 2,
                over == DV_INFO_TOP_BACK ? DV_C_FG : DV_C_ICON);
        left = x + DV_INFO_BACK_W;
    }
    if (back >> 4 != 0) {
        int icon = (back >> 4) - 1;
        int is = dv_icon_size(icon);

        dv_icon(c, icon, left, y + (DV_TOP_H - is) / 2, DV_C_ICON);
        left += is + 12;
    }
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, left,
                      y + (DV_TOP_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      title, x + w - DV_INFO_CLOSE_W - find - left);
    if (picks) {
        int fs = dv_icon_size(DV_ICON_FORWARD);
        int ds = dv_icon_size(DV_ICON_DELETE);

        dv_icon(c, DV_ICON_FORWARD,
                x + w - DV_INFO_CLOSE_W - (3 * DV_INFO_FIND_W + fs) / 2,
                y + (DV_TOP_H - fs) / 2,
                over == DV_INFO_TOP_FORWARD ? DV_C_FG : DV_C_ICON);
        dv_icon(c, DV_ICON_DELETE,
                x + w - DV_INFO_CLOSE_W - (DV_INFO_FIND_W + ds) / 2,
                y + (DV_TOP_H - ds) / 2,
                over == DV_INFO_TOP_DELETE ? DV_C_FG : DV_C_ICON);
    } else if (find > 0) {
        int fs = dv_icon_size(DV_ICON_SEARCH);

        dv_icon(c, DV_ICON_SEARCH,
                x + w - DV_INFO_CLOSE_W - (find + fs) / 2,
                y + (DV_TOP_H - fs) / 2,
                over == DV_INFO_TOP_FIND ? DV_C_FG : DV_C_ICON);
    }
    dv_icon(c, DV_ICON_CLOSE, x + w - DV_INFO_CLOSE_W / 2 - size / 2,
            y + (DV_TOP_H - size) / 2,
            over == DV_INFO_TOP_CLOSE ? DV_C_FG : DV_C_ICON);
}

int dv_info_top_at(int back, int w, int x)
{
    if (x >= w - DV_INFO_CLOSE_W) {
        return DV_INFO_TOP_CLOSE;
    }
    if ((back & DV_INFO_WITH_PICKS) != 0 &&
        x >= w - DV_INFO_CLOSE_W - 2 * DV_INFO_FIND_W) {
        return x >= w - DV_INFO_CLOSE_W - DV_INFO_FIND_W
                   ? DV_INFO_TOP_DELETE
                   : DV_INFO_TOP_FORWARD;
    }
    if ((back & DV_INFO_WITH_FIND) != 0 &&
        x >= w - DV_INFO_CLOSE_W - DV_INFO_FIND_W) {
        return DV_INFO_TOP_FIND;
    }
    return (back & DV_INFO_WITH_BACK) != 0 && x < DV_INFO_BACK_W
               ? DV_INFO_TOP_BACK
               : 0;
}
