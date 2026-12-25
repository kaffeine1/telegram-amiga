/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What comes and goes over the chat: the menu of a message, the strip over
 * the composer (or the list) that says what the next step is for, and a
 * few words about how something went.
 */

#include "dv.h"

#include <stdio.h>
#include <string.h>

#define DV_POPUP_ITEM_H 34
#define DV_POPUP_ITEM_X 54
#define DV_POPUP_RIGHT 24
#define DV_POPUP_PAD 6
#define DV_POPUP_CELL 34
#define DV_POPUP_COLS 7
#define DV_POPUP_SIDE 10
#define DV_POPUP_MIN_W 180
#define DV_POPUP_BARE_X 22 /* the names of a menu without icons */

static int dv_popup_text_x(const dv_popup *p)
{
    int k;

    for (k = 0; k < p->count; ++k) {
        if (p->item[k].icon >= 0 || p->item[k].face) {
            return DV_POPUP_ITEM_X;
        }
    }
    return p->count > 0 ? DV_POPUP_BARE_X : DV_POPUP_ITEM_X;
}

static int dv_popup_strip(const dv_popup *p)
{
    int rows = (p->reacts + DV_POPUP_COLS - 1) / DV_POPUP_COLS;

    return rows > 0 ? 1 + rows * DV_POPUP_CELL + 2 * DV_POPUP_PAD : 1;
}

void dv_popup_measure(dv_canvas *c, dv_popup *p)
{
    int k;

    p->w = p->reacts > 0 ? DV_POPUP_COLS * DV_POPUP_CELL + 2 * DV_POPUP_SIDE
                         : DV_POPUP_MIN_W;
    for (k = 0; k < p->count; ++k) {
        int w = dv_popup_text_x(p) + DV_POPUP_RIGHT +
                dv_text_width(c, DV_FONT_TEXT, p->item[k].text,
                              (unsigned long)strlen(p->item[k].text));

        p->w = w > p->w ? w : p->w;
    }
    p->h = dv_popup_strip(p) + 1 +
           (p->count > 0 ? p->count * DV_POPUP_ITEM_H + 2 * DV_POPUP_PAD : 0);
}

int dv_popup_at(const dv_popup *p, int x, int y)
{
    int strip = dv_popup_strip(p);
    int k;

    if (x < 1 || x >= p->w - 1 || y < 1) {
        return -1;
    }
    if (y < strip) {
        x -= DV_POPUP_SIDE;
        y -= 1 + DV_POPUP_PAD;
        if (x < 0 || y < 0 || x >= DV_POPUP_COLS * DV_POPUP_CELL) {
            return -1;
        }
        k = y / DV_POPUP_CELL * DV_POPUP_COLS + x / DV_POPUP_CELL;
        return k < p->reacts ? DV_POPUP_REACT + k : -1;
    }
    y -= strip + DV_POPUP_PAD;
    return y >= 0 && y / DV_POPUP_ITEM_H < p->count ? y / DV_POPUP_ITEM_H
                                                    : -1;
}

/* 13 pixels each way. */
static void dv_popup_lock(dv_canvas *c, int x, int y)
{
    dv_round(c, x, y, 13, 13, 6, 6, 6, 6, DV_C_ICON, 255);
    c->fill(c, x + 5, y + 2, 3, 1, DV_C_BG);
    c->fill(c, x + 4, y + 3, 1, 3, DV_C_BG);
    c->fill(c, x + 8, y + 3, 1, 3, DV_C_BG);
    c->fill(c, x + 3, y + 6, 7, 4, DV_C_BG);
}

void dv_popup_paint(dv_canvas *c, const dv_popup *p, int x, int y, int over)
{
    int strip = dv_popup_strip(p);
    int k;

    c->fill(c, x, y, p->w, p->h, DV_C_EDGE); /* the edge */
    c->fill(c, x + 1, y + 1, p->w - 2, p->h - 2, DV_C_BG);
    for (k = 0; k < p->reacts; ++k) {
        int cx = x + DV_POPUP_SIDE + k % DV_POPUP_COLS * DV_POPUP_CELL;
        int cy = y + 1 + DV_POPUP_PAD + k / DV_POPUP_COLS * DV_POPUP_CELL;
        int inner = DV_POPUP_CELL - 4;
        int r = inner / 2;

        if (p->chosen[k] == 1) {
            dv_round(c, cx + 2, cy + 2, inner, inner, r, r, r, r,
                     DV_C_ACTIVE, 90);
        } else if (over == DV_POPUP_REACT + k) {
            dv_round(c, cx + 2, cy + 2, inner, inner, r, r, r, r, DV_C_OVER,
                     255);
        }
        if (p->react[k] > DV_POPUP_OWN) {
            dv_emoji_at(c, p->react[k],
                        cx + (DV_POPUP_CELL - DV_EMOJI_LARGE) / 2,
                        cy + (DV_POPUP_CELL - DV_EMOJI_LARGE) / 2,
                        DV_EMOJI_LARGE);
        } else {
            int icon = p->react[k] == 0UL ? DV_ICON_DOWN : DV_ICON_SMILE;
            int size = dv_icon_size(icon);

            dv_icon(c, icon, cx + (DV_POPUP_CELL - size) / 2,
                    cy + (DV_POPUP_CELL - size) / 2, DV_C_ICON);
        }
        if (p->chosen[k] == DV_POPUP_SHUT) {
            dv_popup_lock(c, cx + DV_POPUP_CELL - 15, cy + DV_POPUP_CELL - 15);
        }
    }
    if (p->reacts > 0 && p->count > 0) {
        c->fill(c, x + 1, y + strip, p->w - 2, 1, DV_C_LINE);
    }
    y += strip + DV_POPUP_PAD;
    for (k = 0; k < p->count; ++k, y += DV_POPUP_ITEM_H) {
        int icon = p->item[k].icon;

        if (k == over) {
            c->fill(c, x + 1, y, p->w - 2, DV_POPUP_ITEM_H, DV_C_OVER);
        }
        if (p->item[k].face) {
            const dv_menu_item *who = &p->item[k];

            if (who->on) { /* a ring around the one in use */
                dv_round(c, x + 12, y + 2, 30, 30, 15, 15, 15, 15,
                         DV_C_ACTIVE, 255);
                dv_round(c, x + 14, y + 4, 26, 26, 13, 13, 13, 13,
                         k == over ? DV_C_OVER : DV_C_BG, 255);
            }
            dv_userpic(c, x + 15, y + 5, 24, who->color, who->initials,
                       who->id_hi, who->id_lo);
        } else if (icon >= 0) {
            int size = dv_icon_size(icon);

            dv_icon(c, icon, x + 27 - size / 2,
                    y + (DV_POPUP_ITEM_H - size) / 2, DV_C_ICON);
        }
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x + dv_popup_text_x(p),
                          y +
                              (DV_POPUP_ITEM_H - c->height[DV_FONT_TEXT]) /
                                  2 +
                              c->ascent[DV_FONT_TEXT],
                          p->item[k].text,
                          p->w - dv_popup_text_x(p) - DV_POPUP_RIGHT + 8);
    }
}

void dv_bar_paint(dv_canvas *c, int icon, const char *title,
                  const char *text, int x, int y, int w, int over)
{
    int size = dv_icon_size(icon);
    int cross = dv_icon_size(DV_ICON_CLOSE);
    int room = w - 52 - DV_BAR_CROSS_W;

    c->fill(c, x, y, w, DV_BAR_H, DV_C_BG);
    c->fill(c, x, y, w, 1, DV_C_LINE);
    dv_icon(c, icon, x + 25 - size / 2, y + (DV_BAR_H - size) / 2,
            DV_C_ACTIVE);
    if (text[0] == '\0') {
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + 52,
                          y + (DV_BAR_H - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          title, room);
    } else {
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + 52,
                          y + 7 + c->ascent[DV_FONT_BOLD], title, room);
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x + 52,
                          y + 26 + c->ascent[DV_FONT_TEXT], text, room);
    }
    dv_icon(c, DV_ICON_CLOSE, x + w - DV_BAR_CROSS_W / 2 - cross / 2,
            y + (DV_BAR_H - cross) / 2, over ? DV_C_FG : DV_C_ICON);
}

#define DV_PIN_PARTS 4 /* the line at its left has as many parts, no more */

void dv_pin_paint(dv_canvas *c, const char *title, const char *text, int at,
                  int count, int x, int y, int w, int over)
{
    int size = dv_icon_size(DV_ICON_PIN);
    int parts = count < 1 ? 1 : count > DV_PIN_PARTS ? DV_PIN_PARTS : count;
    int high = DV_BAR_H - 14;
    int on = at < 1 ? 0 : at - 1; /* from the bottom */
    int room = w - 20 - DV_BAR_CROSS_W;
    int k;

    if (count > parts) {
        on = on * (parts - 1) / (count - 1);
    }
    c->fill(c, x, y, w, DV_BAR_H, over ? DV_C_OVER : DV_C_BG);
    c->fill(c, x, y + DV_BAR_H - 1, w, 1, DV_C_LINE);
    for (k = 0; k < parts; ++k) {
        int bottom = high - k * (high + 2) / parts;
        int top = high - (k + 1) * (high + 2) / parts + 2;

        dv_round(c, x + 10, y + 7 + top, 3, bottom - top, 1, 1, 1, 1,
                 DV_C_ACTIVE, k == on ? 255 : 90);
    }
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + 20,
                      y + 6 + c->ascent[DV_FONT_BOLD], title, room);
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x + 20,
                      y + 25 + c->ascent[DV_FONT_TEXT], text, room);
    dv_icon(c, DV_ICON_PIN, x + w - DV_BAR_CROSS_W / 2 - size / 2,
            y + (DV_BAR_H - size) / 2, DV_C_ICON);
}

void dv_tongue_paint(dv_canvas *c, const char *text, int x, int y, int w,
                     int over)
{
    int size = dv_icon_size(DV_ICON_TRANSLATE);
    int cross = dv_icon_size(DV_ICON_CLOSE);
    int room = w - 2 * DV_BAR_CROSS_W - size - 8;
    int tw = dv_text_width(c, DV_FONT_BOLD, text, (unsigned long)strlen(text));
    int at;

    tw = tw > room ? room : tw;
    at = x + (w - tw - size - 8) / 2;
    c->fill(c, x, y, w, DV_HEAR_H, over == 1 ? DV_C_OVER : DV_C_BG);
    c->fill(c, x, y + DV_HEAR_H - 1, w, 1, DV_C_LINE);
    dv_icon(c, DV_ICON_TRANSLATE, at, y + (DV_HEAR_H - size) / 2,
            DV_C_ACTIVE);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, at + size + 8,
                      y + (DV_HEAR_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      text, room);
    dv_icon(c, DV_ICON_CLOSE, x + w - DV_BAR_CROSS_W / 2 - cross / 2,
            y + (DV_HEAR_H - cross) / 2, over == 2 ? DV_C_FG : DV_C_ICON);
}

void dv_proxy_paint(dv_canvas *c, const char *text, int x, int y, int w,
                    int over)
{
    int size = dv_icon_size(DV_ICON_SHIELD);

    c->fill(c, x, y, w, DV_HEAR_H, over ? DV_C_OVER : DV_C_BG);
    c->fill(c, x, y, w, 1, DV_C_LINE);
    dv_icon(c, DV_ICON_SHIELD, x + 27 - size / 2,
            y + (DV_HEAR_H - size) / 2, DV_C_ICON);
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x + 54,
                      y + (DV_HEAR_H - c->height[DV_FONT_TEXT]) / 2 +
                          c->ascent[DV_FONT_TEXT],
                      text, w - 64);
}

#define DV_HEAR_PACE_W 44
#define DV_HEAR_SONG_W 32 /* each of a song's own buttons */
#define DV_HEAR_LEAST 360 /* narrower than this it does without two */

/* What is right of its words: a song's order, how fast, the cross. */
static int dv_hear_right(const dv_hear *v)
{
    return DV_BAR_CROSS_W + (v->pace[0] != '\0' ? DV_HEAR_PACE_W : 0);
}

static int dv_hear_order(const dv_hear *v, int w)
{
    return v->song && w >= DV_HEAR_LEAST ? 2 * DV_HEAR_SONG_W : 0;
}

/* And what is left of them. */
static int dv_hear_left(const dv_hear *v)
{
    return v->song ? 3 * DV_HEAR_SONG_W + 10 : 44;
}

int dv_hear_at(const dv_hear *v, int w, int x)
{
    int right = w - dv_hear_right(v);

    if (x >= w - DV_BAR_CROSS_W) {
        return DV_HEAR_END;
    }
    if (x >= right) {
        return DV_HEAR_PACE;
    }
    if (x >= right - dv_hear_order(v, w)) {
        return x >= right - DV_HEAR_SONG_W ? DV_HEAR_REPEAT
                                           : DV_HEAR_SHUFFLE;
    }
    if (x >= dv_hear_left(v)) {
        return DV_HEAR_SHOW;
    }
    return !v->song                     ? DV_HEAR_HOLD
           : x < 4 + DV_HEAR_SONG_W     ? DV_HEAR_PREV
           : x < 4 + 2 * DV_HEAR_SONG_W ? DV_HEAR_HOLD
                                        : DV_HEAR_NEXT;
}

static void dv_hear_icon(dv_canvas *c, int icon, int x, int y,
                         unsigned long rgb)
{
    int size = dv_icon_size(icon);

    dv_icon(c, icon, x + (DV_HEAR_SONG_W - size) / 2,
            y + (DV_HEAR_H - size) / 2, rgb);
}

/* A song's own buttons: the ones beside it, and what comes after it. */
static void dv_hear_song(dv_canvas *c, const dv_hear *v, int x, int y, int w,
                         int over)
{
    int at = x + w - dv_hear_right(v) - DV_HEAR_SONG_W;

    dv_hear_icon(c, DV_ICON_SKIP_BACK, x + 4, y,
                 v->prev ? DV_C_ACTIVE : DV_C_LINE);
    dv_hear_icon(c, DV_ICON_SKIP, x + 4 + 2 * DV_HEAR_SONG_W, y,
                 v->next ? DV_C_ACTIVE : DV_C_LINE);
    if (dv_hear_order(v, w) == 0) {
        return;
    }
    dv_hear_icon(c, DV_ICON_REPEAT, at, y,
                 v->repeat                ? DV_C_ACTIVE
                 : over == DV_HEAR_REPEAT ? DV_C_FG
                                          : DV_C_ICON);
    if (v->repeat == 2) { /* a one in its middle */
        c->fill(c, at + DV_HEAR_SONG_W / 2, y + DV_HEAR_H / 2 - 3, 2, 6,
                DV_C_ACTIVE);
        c->fill(c, at + DV_HEAR_SONG_W / 2 - 1, y + DV_HEAR_H / 2 - 2, 1, 1,
                DV_C_ACTIVE);
    }
    dv_hear_icon(c, DV_ICON_SHUFFLE, at - DV_HEAR_SONG_W, y,
                 v->shuffle                ? DV_C_ACTIVE
                 : over == DV_HEAR_SHUFFLE ? DV_C_FG
                                           : DV_C_ICON);
}

/* How fast it goes, in a frame of its own. */
static void dv_hear_pace(dv_canvas *c, const dv_hear *v, int x, int y,
                         int over)
{
    unsigned long n = (unsigned long)strlen(v->pace);
    int tw = dv_text_width(c, DV_FONT_BOLD, v->pace, n);
    int bw = tw + 12;
    int bh = c->height[DV_FONT_BOLD] + 4;
    int by = y + (DV_HEAR_H - 2 - bh) / 2;

    x += (DV_HEAR_PACE_W - bw) / 2;
    if (over || v->fast) {
        dv_round(c, x, by, bw, bh, 4, 4, 4, 4,
                 v->fast ? DV_C_ACTIVE : DV_C_OVER, 255);
    }
    (void)dv_text(c, DV_FONT_BOLD, v->fast ? 0xffffffUL : DV_C_ICON, x + 6,
                  by + 2 + c->ascent[DV_FONT_BOLD], v->pace, n);
}

void dv_hear_paint(dv_canvas *c, const dv_hear *v, int x, int y, int w,
                   int over)
{
    int icon = v->paused ? DV_ICON_PLAY : DV_ICON_PAUSE;
    int size = dv_icon_size(icon);
    int cross = dv_icon_size(DV_ICON_CLOSE);
    int base = y + (DV_HEAR_H - c->height[DV_FONT_TEXT]) / 2 +
               c->ascent[DV_FONT_TEXT];
    int tw = dv_text_width(c, DV_FONT_TEXT, v->time,
                           (unsigned long)strlen(v->time));
    int left = dv_hear_left(v);
    int right = dv_hear_right(v) + dv_hear_order(v, w);
    int room = w - left - right - tw - 12;
    int at;

    c->fill(c, x, y, w, DV_HEAR_H, DV_C_BG);
    if (v->song) {
        dv_hear_song(c, v, x, y, w, over);
    }
    dv_icon(c, icon,
            x + (v->song ? 4 + DV_HEAR_SONG_W * 3 / 2 : 23) - size / 2,
            y + (DV_HEAR_H - size) / 2, DV_C_ACTIVE);
    at = dv_text_cut(c, DV_FONT_BOLD, DV_C_FG, x + left, base, v->who,
                     room) + 8;
    if (v->where[0] != '\0' && at < room - 30) {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + left + at, base,
                          v->where, room - at);
    }
    (void)dv_text(c, DV_FONT_TEXT, DV_C_SUB, x + w - right - tw, base,
                  v->time, (unsigned long)strlen(v->time));
    if (v->pace[0] != '\0') {
        dv_hear_pace(c, v, x + w - dv_hear_right(v), y,
                     over == DV_HEAR_PACE);
    }
    dv_icon(c, DV_ICON_CLOSE, x + w - DV_BAR_CROSS_W / 2 - cross / 2,
            y + (DV_HEAR_H - cross) / 2,
            over == DV_HEAR_END ? DV_C_FG : DV_C_ICON);
    c->fill(c, x, y + DV_HEAR_H - 2, w, 2, DV_C_LINE);
    c->fill(c, x, y + DV_HEAR_H - 2, (int)((long)w * v->permille / 1000L), 2,
            DV_C_ACTIVE);
}

#define DV_BOT_LEFT 10
#define DV_BOT_PAD 11
#define DV_BOT_H 30
#define DV_BOT_TEXT_MOST 120

int dv_bot_button_w(dv_canvas *c, const char *text)
{
    int w = dv_text_width(c, DV_FONT_BOLD, text, (unsigned long)strlen(text));

    w = text[0] == '\0'          ? dv_icon_size(DV_ICON_MENU)
        : w > DV_BOT_TEXT_MOST ? DV_BOT_TEXT_MOST
                               : w;
    return DV_BOT_LEFT + 2 * DV_BOT_PAD + w;
}

void dv_sender_paint(dv_canvas *c, const dv_menu_item *who, int x, int y,
                     int h, int over)
{
    int top = y + h - DV_COMPOSE_H + (DV_COMPOSE_H - 30) / 2;

    c->fill(c, x, y, DV_SENDER_W, h, DV_C_BG);
    if (over) {
        dv_round(c, x + 8, top - 2, 34, 34, 17, 17, 17, 17, DV_C_OVER, 255);
    }
    dv_userpic(c, x + 10, top, 30, who->color, who->initials, who->id_hi,
               who->id_lo);
}

void dv_bot_button_paint(dv_canvas *c, const char *text, int x, int y, int w,
                         int h, int over)
{
    int top = y + h - DV_COMPOSE_H + (DV_COMPOSE_H - DV_BOT_H) / 2;

    c->fill(c, x, y, w, h, DV_C_BG); /* beside the last line written */
    dv_round(c, x + DV_BOT_LEFT, top, w - DV_BOT_LEFT, DV_BOT_H, 15, 15, 15,
             15, over ? DV_C_ACTIVE_TEXT : DV_C_ACTIVE, 255);
    x += DV_BOT_LEFT + DV_BOT_PAD;
    if (text[0] == '\0') {
        dv_icon(c, DV_ICON_MENU, x,
                top + (DV_BOT_H - dv_icon_size(DV_ICON_MENU)) / 2,
                DV_C_ON);
    } else {
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ON, x,
                          top + (DV_BOT_H - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          text, w - DV_BOT_LEFT - 2 * DV_BOT_PAD);
    }
}

void dv_wide_paint(dv_canvas *c, const char *text, int x, int y, int w, int h,
                   int over)
{
    int tw = dv_text_width(c, DV_FONT_BOLD, text, (unsigned long)strlen(text));
    int at = tw < w - 20 ? (w - tw) / 2 : 10;

    c->fill(c, x, y, w, h, over ? DV_C_OVER : DV_C_BG);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + at,
                      y + (h - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      text, w - at);
}

void dv_toast_paint(dv_canvas *c, const char *text, int x, int y, int w,
                    int h)
{
    int room = w - 80;
    int tw = dv_text_width(c, DV_FONT_TEXT, text,
                           (unsigned long)strlen(text));
    int lines = tw > room ? dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, room, text,
                                       1, 0)
                          : 1;
    int th = lines * (c->height[DV_FONT_TEXT] + 3) + 17;

    tw = tw > room ? room : tw;
    x += (w - tw) / 2;
    y += h - th - 24;
    dv_round(c, x - 18, y, tw + 36, th, 10, 10, 10, 10, 0x000000UL, 178);
    (void)dv_wrapped(c, DV_FONT_TEXT, 0xffffffUL, x, y + 10, tw + 2, text, 1,
                     1);
}

void dv_bar_done(dv_canvas *c, int percent, int x, int y, int w)
{
    percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    c->fill(c, x, y + DV_BAR_H - 2, w, 2, DV_C_LINE);
    c->fill(c, x, y + DV_BAR_H - 2, w * percent / 100, 2, DV_C_ACTIVE);
}

#define DV_DOWN 42
#define DV_DOWN_AWAY 14

static int dv_jump_y(const dv_jump *b, int h, int which)
{
    int k = 1; /* one over the other, those there are */

    k += which > DV_JUMP_DOWN && b->down;
    k += which > DV_JUMP_NAMED && b->named > 0;
    k += which > DV_JUMP_LOVED && b->loved > 0;
    return h - (DV_DOWN + DV_DOWN_AWAY) * k;
}

int dv_jump_at(const dv_jump *b, int w, int h, int x, int y)
{
    int k;

    x -= w - DV_DOWN - DV_DOWN_AWAY;
    for (k = DV_JUMP_DOWN; k <= DV_JUMP_VOTED; ++k) {
        int top = dv_jump_y(b, h, k);
        int there = k == DV_JUMP_DOWN    ? b->down
                    : k == DV_JUMP_NAMED ? b->named
                    : k == DV_JUMP_LOVED ? b->loved
                                         : b->voted;

        if (there != 0 && x >= 0 && x < DV_DOWN && y >= top &&
            y < top + DV_DOWN) {
            return k;
        }
    }
    return 0;
}

static void dv_jump_one(dv_canvas *c, int x, int y, int icon, int count,
                          int over)
{
    int r = DV_DOWN / 2;
    int size = dv_icon_size(icon);
    char text[16];
    unsigned long n;
    int w;

    dv_round(c, x, y + 1, DV_DOWN, DV_DOWN, r, r, r, r, 0x000000UL, 48);
    dv_round(c, x, y, DV_DOWN, DV_DOWN, r, r, r, r,
             over ? DV_C_OVER : DV_C_BG, 255);
    dv_icon(c, icon, x + (DV_DOWN - size) / 2, y + (DV_DOWN - size) / 2,
            DV_C_ICON);
    if (count <= 0) {
        return;
    }
    sprintf(text, "%d", count > 99999 ? 99999 : count);
    n = (unsigned long)strlen(text);
    size = dv_text_width(c, DV_FONT_SMALL, text, n);
    w = size + 2 * DV_BADGE_PAD;
    w = w < DV_BADGE_H ? DV_BADGE_H : w;
    x += (DV_DOWN - w) / 2;
    y -= DV_BADGE_H / 2;
    dv_round(c, x, y, w, DV_BADGE_H, DV_BADGE_H, DV_BADGE_H, DV_BADGE_H,
             DV_BADGE_H, DV_C_ACTIVE, 255);
    (void)dv_text(c, DV_FONT_SMALL, DV_C_ON, x + (w - size) / 2,
                  y + (DV_BADGE_H - c->height[DV_FONT_SMALL]) / 2 +
                      c->ascent[DV_FONT_SMALL],
                  text, n);
}

void dv_jump_paint(dv_canvas *c, const dv_jump *b, int x, int y, int w,
                     int h, int over)
{
    x += w - DV_DOWN - DV_DOWN_AWAY;
    if (b->down) {
        dv_jump_one(c, x, y + dv_jump_y(b, h, DV_JUMP_DOWN),
                      DV_ICON_DOWN, b->news, over == DV_JUMP_DOWN);
    }
    if (b->named > 0) {
        dv_jump_one(c, x, y + dv_jump_y(b, h, DV_JUMP_NAMED),
                      DV_ICON_NAMED, b->named, over == DV_JUMP_NAMED);
    }
    if (b->loved > 0) {
        dv_jump_one(c, x, y + dv_jump_y(b, h, DV_JUMP_LOVED),
                      DV_ICON_HEART, b->loved, over == DV_JUMP_LOVED);
    }
    if (b->voted > 0) {
        dv_jump_one(c, x, y + dv_jump_y(b, h, DV_JUMP_VOTED),
                      DV_ICON_POLL, b->voted, over == DV_JUMP_VOTED);
    }
}
