/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A question with its answers, in a box as Telegram Desktop has them: the
 * way out at the left, what is done at the right, one under the other when
 * they do not fit side by side.
 */

#include "dv.h"

#include <string.h>

#define DV_ASK_ROW 36
#define DV_ASK_FOOT 10
#define DV_ASK_LONG 300UL /* a text that wants a wider box */
#define DV_ASK_WIDE 480

/* `answers` is as requesters have them: "Delete|Cancel", the way out last. */
void dv_ask_set(dv_ask *a, const char *title, const char *text,
                const char *answers, int gone)
{
    char *p;

    memset(a, 0, sizeof(*a));
    a->title = title;
    a->text = text;
    a->gone = gone;
    a->enter = 1;
    a->w = strlen(text) > DV_ASK_LONG ? DV_ASK_WIDE : DV_SEND_W;
    strncpy(a->words, answers, sizeof(a->words) - 1U);
    for (p = a->words; a->count < DV_ASK_ANSWERS;) {
        a->answer[a->count++] = p;
        p = strchr(p, '|');
        if (p == 0) {
            break;
        }
        *p++ = '\0';
    }
}

static int ask_text_h(dv_canvas *c, const dv_ask *a)
{
    return dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, a->w - 2 * DV_SEND_PAD,
                      a->text, 0, 0) *
           (c->height[DV_FONT_TEXT] + 3);
}

static int ask_answer_w(dv_canvas *c, const char *text)
{
    return dv_text_width(c, DV_FONT_BOLD, text,
                         (unsigned long)strlen(text)) + 24;
}

static int ask_in_a_row(dv_canvas *c, const dv_ask *a)
{
    int w = 20;
    int k;

    for (k = 0; k < a->count; ++k) {
        w += ask_answer_w(c, a->answer[k]) + (k > 0 ? 8 : 0);
    }
    return w <= a->w;
}

int dv_ask_h(dv_canvas *c, const dv_ask *a)
{
    if (a->look == DV_ASK_LOVE) {
        return dv_love_h(c, a);
    }
    if (a->look == DV_ASK_ABOUT) {
        return dv_about_h(c, a);
    }
    return DV_SEND_TITLE_H + ask_text_h(c, a) + 2 * DV_ASK_FOOT + 6 +
           DV_ASK_ROW * (ask_in_a_row(c, a) ? 1 : a->count);
}

/* Where answer k is in the box. */
static void ask_place(dv_canvas *c, const dv_ask *a, int k, dv_cell *at)
{
    int h = dv_ask_h(c, a);
    int n;

    if (a->look == DV_ASK_LOVE) {
        dv_love_place(c, a, k, at);
        return;
    }
    if (a->look == DV_ASK_ABOUT) {
        dv_about_place(c, a, k, at);
        return;
    }
    at->w = ask_answer_w(c, a->answer[k]);
    at->h = DV_ASK_ROW;
    at->x = a->w - 10 - at->w;
    if (!ask_in_a_row(c, a)) {
        at->w = at->w > a->w - 20 ? a->w - 20 : at->w;
        at->x = a->w - 10 - at->w;
        at->y = h - DV_ASK_FOOT - (a->count - k) * DV_ASK_ROW;
        return;
    }
    at->y = h - DV_ASK_FOOT - DV_ASK_ROW;
    if (k == a->count - 1) { /* the way out, before all the others */
        for (n = 0; n < k; ++n) {
            at->x -= ask_answer_w(c, a->answer[n]) + 8;
        }
        return;
    }
    for (n = k + 1; n < a->count - 1; ++n) {
        at->x -= ask_answer_w(c, a->answer[n]) + 8;
    }
}

int dv_ask_at(dv_canvas *c, const dv_ask *a, int x, int y)
{
    int k;

    for (k = 0; k < a->count; ++k) {
        dv_cell at;

        ask_place(c, a, k, &at);
        if (x >= at.x && x < at.x + at.w && y >= at.y && y < at.y + at.h) {
            return k + 1;
        }
    }
    return 0;
}

/* What answer k (from 1, 0 = none was given) stands for, as requesters say
   it: from 1, the way out is 0. */
int dv_ask_said(const dv_ask *a, int k)
{
    return k < 1 || (k == a->count && a->count > 1) ? 0 : k;
}

void dv_ask_paint(dv_canvas *c, const dv_ask *a, int x, int y, int over)
{
    int k;

    if (a->look == DV_ASK_LOVE) {
        dv_love_paint(c, a, x, y, over);
        return;
    }
    if (a->look == DV_ASK_ABOUT) {
        dv_about_paint(c, a, x, y, over);
        return;
    }
    c->fill(c, x, y, a->w, dv_ask_h(c, a), DV_C_BG);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x + DV_SEND_PAD,
                      y + (DV_SEND_TITLE_H - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      a->title, a->w - 2 * DV_SEND_PAD);
    (void)dv_wrapped(c, DV_FONT_TEXT, DV_C_FG, x + DV_SEND_PAD,
                     y + DV_SEND_TITLE_H, a->w - 2 * DV_SEND_PAD, a->text, 0,
                     1);
    for (k = 0; k < a->count; ++k) {
        dv_cell at;

        ask_place(c, a, k, &at);
        if (over == k + 1) {
            dv_round(c, x + at.x, y + at.y, at.w, at.h, 4, 4, 4, 4, DV_C_LIT,
                     255);
        }
        (void)dv_text_cut(c, DV_FONT_BOLD,
                          a->gone && k < a->count - 1 ? DV_C_DRAFT
                                                      : DV_C_ACTIVE_TEXT,
                          x + at.x + 12,
                          y + at.y + (at.h - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          a->answer[k], at.w - 22);
    }
}
