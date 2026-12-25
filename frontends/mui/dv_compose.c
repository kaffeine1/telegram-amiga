/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The composer as it shows: its text cut into lines at the width there is,
 * the caret, the selection.
 */

#include "dv.h"

#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

static unsigned long dv_compose_key(const char *text, unsigned long len)
{
    unsigned long key = 5381UL + len;
    unsigned long i;

    for (i = 0UL; i < len; ++i) {
        key = (key * 33UL + (unsigned char)text[i]) & 0xffffffffUL;
    }
    return key;
}

/* Where the line that starts at `from` ends: after its line feed, after the
   last space that fits, or in the middle of a word too long for it. */
static unsigned long dv_compose_end(dv_canvas *c, const char *text,
                                    unsigned long len, unsigned long from,
                                    int w)
{
    unsigned long end = from; /* what the line holds so far */
    int used = 0;

    while (end < len && text[end] != '\n') {
        unsigned long word = end;
        unsigned long after;
        int ww;

        while (word < len && text[word] != ' ' && text[word] != '\n') {
            ++word;
        }
        ww = dv_text_width(c, DV_FONT_TEXT, text + end, word - end);
        if (used + ww > w) {
            if (end > from) {
                return end;
            }
            while (end < word) {
                unsigned long unit = tg_gui_text_unit_len(text, len, end);
                int uw = dv_text_width(c, DV_FONT_TEXT, text + end, unit);

                if (used + uw > w && end > from) {
                    return end;
                }
                used += uw;
                end += unit;
            }
            return end; /* the pieces are narrower than the word */
        }
        after = word;
        while (after < len && text[after] == ' ') {
            ++after; /* spaces hang over the edge */
        }
        used += dv_text_width(c, DV_FONT_TEXT, text + end, after - end);
        end = after;
    }
    return end < len ? end + 1UL : end;
}

int dv_compose_layout(dv_canvas *c, dv_compose *v, const char *text, int w)
{
    unsigned long len = (unsigned long)strlen(text);
    unsigned long key = dv_compose_key(text, len);
    unsigned long at = 0UL;

    w = w < 20 ? 20 : w;
    if (v->count > 0 && v->w == w && v->key == key && v->len == len) {
        return v->count;
    }
    v->w = w;
    v->key = key;
    v->len = len;
    v->count = 0;
    v->from[0] = 0;
    while (at < len && v->count < TG_GUI_INPUT_MAX) {
        at = dv_compose_end(c, text, len, at, w);
        v->from[++v->count] = (int)at;
    }
    if (len == 0UL || text[len - 1UL] == '\n') {
        v->from[++v->count] = (int)len; /* an empty line to write on */
    }
    return v->count;
}

/* The characters of a line without what ends it. */
static unsigned long dv_compose_shown(const dv_compose *v, const char *text,
                                      int line)
{
    unsigned long from = (unsigned long)v->from[line];
    unsigned long to = (unsigned long)v->from[line + 1];

    return to > from && text[to - 1UL] == '\n' ? to - from - 1UL : to - from;
}

int dv_compose_line_end(const dv_compose *v, const char *text, int line)
{
    int to = v->from[line + 1];

    /* a cut line's end is the start of the next: before its last space */
    return to > v->from[line] && (text[to - 1] == '\n' ||
                                  (line + 1 < v->count && text[to - 1] == ' '))
               ? to - 1
               : to;
}

int dv_compose_line(const dv_compose *v, unsigned long at)
{
    int line = v->count - 1;

    while (line > 0 && (unsigned long)v->from[line] > at) {
        --line;
    }
    return line < 0 ? 0 : line;
}

int dv_compose_x(dv_canvas *c, const dv_compose *v, const char *text,
                 unsigned long at)
{
    int line = dv_compose_line(v, at);
    unsigned long from = (unsigned long)v->from[line];
    unsigned long shown = dv_compose_shown(v, text, line);
    int x;

    at = at - from > shown ? shown : at - from;
    x = dv_text_width(c, DV_FONT_TEXT, text + from, at);
    return x > v->w ? v->w : x; /* the spaces that hang over */
}

unsigned long dv_compose_at(dv_canvas *c, const dv_compose *v,
                            const char *text, int x, int line)
{
    unsigned long start;
    unsigned long from;
    unsigned long to;
    int at = 0;

    if (line < 0) {
        return 0UL;
    }
    if (line >= v->count) {
        return v->len;
    }
    start = (unsigned long)v->from[line];
    from = start;
    to = from + dv_compose_shown(v, text, line);
    while (from < to) {
        unsigned long unit = tg_gui_text_unit_len(text, to, from);
        /* from the line's start, as it is drawn: the widths of single
           characters do not add up to it */
        int next = dv_text_width(c, DV_FONT_TEXT, text + start,
                                 from + unit - start);

        if (x < (at + next + 1) / 2) {
            break;
        }
        /* past the last character of a cut line is the next one's start */
        if (from + unit == to && line + 1 < v->count &&
            (unsigned long)v->from[line + 1] == to) {
            break;
        }
        at = next;
        from += unit;
    }
    return from;
}

void dv_compose_paint(dv_canvas *c, const dv_compose *v, const char *text,
                      const char *hint, int x, int y, unsigned long sel_from,
                      unsigned long sel_to, long caret)
{
    int lh = c->height[DV_FONT_TEXT];
    int line;

    if (text[0] == '\0') {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x,
                          y + c->ascent[DV_FONT_TEXT], hint, v->w);
    }
    for (line = 0; line < v->count; ++line) {
        unsigned long from = (unsigned long)v->from[line];
        unsigned long shown = dv_compose_shown(v, text, line);
        int top = y + line * lh;

        if (!dv_seen(c, x, top, v->w + 2, lh)) {
            continue;
        }
        if (sel_from < sel_to && sel_from < (unsigned long)v->from[line + 1] &&
            sel_to > from) {
            unsigned long a = sel_from > from ? sel_from - from : 0UL;
            unsigned long b = sel_to - from;
            int x0;
            int x1;

            a = a > shown ? shown : a;
            x0 = dv_text_width(c, DV_FONT_TEXT, text + from, a);
            x1 = dv_text_width(c, DV_FONT_TEXT, text + from,
                               b > shown ? shown : b);
            x1 += b > shown ? 4 : 0; /* the line feed is in it */
            x1 = x1 > v->w + 2 ? v->w + 2 : x1;
            if (x1 > x0) {
                c->fill(c, x + x0, top, x1 - x0, lh, DV_C_SELECTED);
            }
        }
        (void)dv_text(c, DV_FONT_TEXT, DV_C_FG, x,
                      top + c->ascent[DV_FONT_TEXT], text + from, shown);
    }
    if (caret >= 0) {
        int at = dv_compose_line(v, (unsigned long)caret);

        c->fill(c, x + dv_compose_x(c, v, text, (unsigned long)caret),
                y + at * lh, 1, lh, DV_C_FG);
    }
}

/* ---- A voice message being recorded ---- */

#define DV_RECORD_CANCEL_W 140
#define DV_RECORD_BUTTON 34

int dv_record_at(int w, int x, int may_once)
{
    if (x >= (w - DV_RECORD_CANCEL_W) / 2 &&
        x < (w + DV_RECORD_CANCEL_W) / 2) {
        return DV_RECORD_CANCEL;
    }
    if (x >= w - DV_RECORD_BUTTON && x < w) {
        return DV_RECORD_PAUSE;
    }
    return may_once && x >= w - 2 * DV_RECORD_BUTTON && x < w
               ? DV_RECORD_ONCE
               : 0;
}

void dv_record_paint(dv_canvas *c, const dv_record *r, int over, int x, int y,
                     int w, int h)
{
    const char *cancel = TG_STR(MSG_W_CANCEL);
    unsigned long n = (unsigned long)strlen(cancel);
    int lh = c->height[DV_FONT_TEXT];
    int base = y + (h - lh) / 2 + c->ascent[DV_FONT_TEXT];
    int d = 10 + 2 * (r->level * 5 / 100); /* it breathes with the voice */
    int left = x + w - DV_RECORD_BUTTON;
    int icon = r->paused ? DV_ICON_MIC : DV_ICON_PAUSE;
    char text[24];

    c->fill(c, x, y, w, h, DV_C_BG);
    d = r->paused ? 10 : d;
    dv_round(c, x + 10 - d / 2, y + h / 2 - d / 2, d, d, d / 2, d / 2, d / 2,
             d / 2, r->paused ? DV_C_ICON : 0xe53935UL, 255);
    sprintf(text, "%lu:%02lu,%lu", r->tenths / 600UL, r->tenths / 10UL % 60UL,
            r->tenths % 10UL);
    (void)dv_text(c, DV_FONT_TEXT, DV_C_FG, x + 26, base, text,
                  (unsigned long)strlen(text));
    if (over == DV_RECORD_CANCEL) {
        dv_round(c, x + (w - DV_RECORD_CANCEL_W) / 2, y + (h - lh) / 2 - 5,
                 DV_RECORD_CANCEL_W, lh + 10, 6, 6, 6, 6, DV_C_OVER, 255);
    }
    (void)dv_text(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT,
                  x + (w - dv_text_width(c, DV_FONT_BOLD, cancel, n)) / 2,
                  base, cancel, n);
    if (over > DV_RECORD_CANCEL) {
        dv_round(c, over == DV_RECORD_PAUSE ? left : left - DV_RECORD_BUTTON,
                 y + (h - DV_RECORD_BUTTON) / 2, DV_RECORD_BUTTON,
                 DV_RECORD_BUTTON, 6, 6, 6, 6, DV_C_OVER, 255);
    }
    dv_icon(c, icon, left + (DV_RECORD_BUTTON - dv_icon_size(icon)) / 2,
            y + (h - dv_icon_size(icon)) / 2,
            r->paused ? DV_C_ACTIVE_TEXT : DV_C_ICON);
    if (r->may_once) { /* a 1 in a ring, or in a disc */
        int bx = left - DV_RECORD_BUTTON + (DV_RECORD_BUTTON - 20) / 2;
        int by = y + (h - 20) / 2;
        int tw = dv_text_width(c, DV_FONT_BOLD, "1", 1UL);

        dv_round(c, bx, by, 20, 20, 10, 10, 10, 10,
                 r->once ? DV_C_ACTIVE_TEXT : DV_C_ICON, 255);
        if (!r->once) {
            dv_round(c, bx + 2, by + 2, 16, 16, 8, 8, 8, 8,
                     over == DV_RECORD_ONCE ? DV_C_OVER : DV_C_BG, 255);
        }
        (void)dv_text(c, DV_FONT_BOLD, r->once ? DV_C_BG : DV_C_ICON,
                      bx + (20 - tw) / 2,
                      y + (h - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      "1", 1UL);
    }
}
