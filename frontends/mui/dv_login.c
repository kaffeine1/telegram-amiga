/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The desktop view: the login's pages. The text field in the middle is the
 * toolkit's own: a page is the part over it, the field, the part under it.
 * The page with the QR code has no field and is drawn whole.
 */

#include "dv.h"

#include "tg_qr.h"

#include <string.h>

#define DV_L_BUTTON_H 42
#define DV_L_BUTTON_Y 58 /* from the field */
#define DV_L_LINK_Y 116
#define DV_L_LINK_H 26
#define DV_L_BACK 54     /* the arrow's square in the corner */
#define DV_L_QR 5        /* a module, when there is room */
#define DV_L_GAP 6

/* How much of a word wider than a line goes on it: up to a mark of a path
   or a name in its second half, else as many letters as there is room for,
   at least one. */
static unsigned long dv_word_part(dv_canvas *c, int font, const char *text,
                                  unsigned long n, int w)
{
    unsigned long lo = 1UL;
    unsigned long hi = n;
    unsigned long k;

    while (lo < hi) { /* the longest beginning that fits */
        unsigned long mid = (lo + hi + 1UL) / 2UL;

        if (dv_text_width(c, font, text, mid) <= w) {
            lo = mid;
        } else {
            hi = mid - 1UL;
        }
    }
    for (k = lo; k > lo / 2UL && k > 1UL; --k) {
        if (strchr("/:._-", text[k - 1UL]) != 0) {
            return k;
        }
    }
    while (lo > 1UL && lo < n && ((unsigned char)text[lo] & 0xc0U) == 0x80U) {
        --lo; /* never half a letter */
    }
    return lo;
}

int dv_wrapped(dv_canvas *c, int font, unsigned long rgb, int x, int y, int w,
             const char *text, int centre, int paint)
{
    int lines = 0;

    while (*text != '\0') {
        unsigned long at = 0UL;
        unsigned long fits = 0UL;
        unsigned long next;

        for (;;) { /* one word more, as long as they fit */
            unsigned long end = at;

            while (text[end] != '\0' && text[end] != ' ' &&
                   text[end] != '\n') {
                ++end;
            }
            if (fits > 0UL && dv_text_width(c, font, text, end) > w) {
                break;
            }
            fits = end;
            if (text[end] != ' ') {
                break;
            }
            at = end + 1UL;
        }
        next = fits + (text[fits] != '\0' ? 1UL : 0UL);
        if (fits > 1UL && dv_text_width(c, font, text, fits) > w) {
            fits = dv_word_part(c, font, text, fits, w);
            next = fits;
        }
        if (paint) {
            int tw = dv_text_width(c, font, text, fits);

            (void)dv_text(c, font, rgb, centre ? x + (w - tw) / 2 : x,
                          y + lines * (c->height[font] + 3) + c->ascent[font],
                          text, fits);
        }
        ++lines;
        text += next;
    }
    return lines;
}

static void dv_back(dv_canvas *c, const dv_login *l, int x, int y, int over)
{
    int size = dv_icon_size(DV_ICON_BACK);

    if (l->back) {
        dv_icon(c, DV_ICON_BACK, x + (DV_L_BACK - size) / 2,
                y + (DV_L_BACK - size) / 2,
                over == DV_LOGIN_BACK ? DV_C_BOLD : DV_C_ICON);
    }
}

/* The way to the proxies, in the corner on the right. */
static void dv_shield(dv_canvas *c, const dv_login *l, int x, int y, int w,
                      int over)
{
    int size = dv_icon_size(DV_ICON_SHIELD);
    int left = x + w - DV_L_BACK;

    if (!l->shield) {
        return;
    }
    dv_icon(c, DV_ICON_SHIELD, left + (DV_L_BACK - size) / 2,
            y + (DV_L_BACK - size) / 2,
            l->shield > 1              ? DV_C_ACTIVE
            : over == DV_LOGIN_SHIELD ? DV_C_BOLD
                                      : DV_C_ICON);
    if (l->line != 0 && l->line[0] != '\0') {
        int room = w - 2 * DV_L_BACK;
        int tw = dv_text_width(c, DV_FONT_TEXT, l->line,
                               (unsigned long)strlen(l->line));

        tw = tw > room ? room : tw;
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left - tw,
                          y + (DV_L_BACK - c->height[DV_FONT_TEXT]) / 2 +
                              c->ascent[DV_FONT_TEXT],
                          l->line, room);
    }
}

static void dv_link(dv_canvas *c, const char *text, int on, int x, int y,
                    int w, int over)
{
    unsigned long n = (unsigned long)strlen(text);
    int tw = dv_text_width(c, DV_FONT_TEXT, text, n);
    int base = y + (DV_L_LINK_H - c->height[DV_FONT_TEXT]) / 2 +
               c->ascent[DV_FONT_TEXT];

    if (n == 0UL) {
        return;
    }
    x += (w - tw) / 2;
    (void)dv_text(c, DV_FONT_TEXT, on ? DV_C_ACTIVE_TEXT : DV_C_SUB, x,
                  base, text, n);
    if (on && over == DV_LOGIN_LINK) {
        c->fill(c, x, base + 2, tw, 1, DV_C_ACTIVE_TEXT);
    }
}

void dv_login_top(dv_canvas *c, const dv_login *l, int x, int y, int w, int h,
                  int over)
{
    int left = x + (w - DV_LOGIN_W) / 2;
    int lines = dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, DV_LOGIN_W, l->text, 0,
                         0);
    int at = y + h - 16 - lines * (c->height[DV_FONT_TEXT] + 3);

    c->fill(c, x, y, w, h, DV_C_BG);
    dv_back(c, l, x, y, over);
    dv_shield(c, l, x, y, w, over);
    (void)dv_wrapped(c, DV_FONT_TEXT, l->bad ? DV_C_DRAFT : DV_C_SUB, left, at,
                   DV_LOGIN_W, l->text, 0, 1);
    at -= 10 + c->height[DV_FONT_TITLE];
    (void)dv_text_cut(c, DV_FONT_TITLE, DV_C_BOLD, left,
                      at + c->ascent[DV_FONT_TITLE], l->title, DV_LOGIN_W);
}

void dv_login_bottom(dv_canvas *c, const dv_login *l, int x, int y, int w,
                     int h, int over)
{
    int left = x + (w - DV_LOGIN_W) / 2;
    unsigned long n = (unsigned long)strlen(l->button);
    int tw = dv_text_width(c, DV_FONT_BOLD, l->button, n);

    c->fill(c, x, y, w, h, DV_C_BG);
    c->fill(c, left, y, DV_LOGIN_W, 2, l->bad ? DV_C_DRAFT : DV_C_ACTIVE);
    (void)dv_wrapped(c, DV_FONT_TEXT, DV_C_SUB, left, y + 10, DV_LOGIN_W,
                   l->note, 0, 1);
    dv_round(c, left, y + DV_L_BUTTON_Y, DV_LOGIN_W, DV_L_BUTTON_H, 6, 6, 6,
             6,
             l->busy                  ? DV_C_MUTED
             : over == DV_LOGIN_NEXT ? DV_C_BUTTON_OVER
                                     : DV_C_ACTIVE,
             255);
    (void)dv_text(c, DV_FONT_BOLD, DV_C_ON, left + (DV_LOGIN_W - tw) / 2,
                  y + DV_L_BUTTON_Y +
                      (DV_L_BUTTON_H - c->height[DV_FONT_BOLD]) / 2 +
                      c->ascent[DV_FONT_BOLD],
                  l->button, n);
    dv_link(c, l->link, l->link_on && !l->busy, left, y + DV_L_LINK_Y,
            DV_LOGIN_W, over);
}

/* The QR page from top to bottom: the code, what to do with it, the way to
   the phone number. */
typedef struct dv_qr_place {
    int module;
    int side;
    int code_y;
    int text_y;
    int link_y;
} dv_qr_place;

static void dv_qr_layout(const dv_login *l, int h, int title_h, int line_h,
                         dv_qr_place *p)
{
    int modules = l->modules > 0 ? l->modules : 37;
    int text = title_h + 14 + 3 * (line_h + DV_L_GAP) + 10 + line_h + 10 +
               DV_L_LINK_H;
    int room = h - text - 44;

    p->module = room / modules;
    p->module = p->module > DV_L_QR ? DV_L_QR : p->module;
    p->module = p->module < 2 ? 2 : p->module;
    p->side = p->module * modules;
    p->code_y = (h - text - p->side - 24) / 2;
    p->code_y = p->code_y < 8 ? 8 : p->code_y;
    p->text_y = p->code_y + p->side + 24;
    p->link_y = p->text_y + text - DV_L_LINK_H;
}

void dv_login_qr(dv_canvas *c, dv_login *l, int x, int y, int w, int h,
                 int over)
{
    static tg_qr_code code;
    int line_h = c->height[DV_FONT_TEXT];
    dv_qr_place p;
    int widest = 0;
    int left;
    int at;
    int k;
    int i;
    int j;

    c->fill(c, x, y, w, h, DV_C_BG);
    dv_back(c, l, x, y, over);
    dv_shield(c, l, x, y, w, over);
    if (strcmp(l->qr_for, l->qr) != 0) {
        strcpy(l->qr_for, l->qr);
        l->modules = l->qr[0] != '\0' &&
                             tg_qr_encode((const unsigned char *)l->qr,
                                          (unsigned long)strlen(l->qr), -1,
                                          &code) == 0
                         ? code.size
                         : 0;
    }
    l->title_h = c->height[DV_FONT_TITLE];
    l->line_h = line_h;
    dv_qr_layout(l, h, l->title_h, line_h, &p);
    left = x + (w - p.side) / 2;
    if (l->modules > 0) { /* dark on white, or no phone reads it */
        c->fill(c, left - 8, y + p.code_y - 8, p.side + 16, p.side + 16,
                0xffffffUL);
        for (j = 0; j < code.size; ++j) {
            for (i = 0; i < code.size; ++i) {
                int run = 0;

                while (i + run < code.size && tg_qr_dark(&code, i + run, j)) {
                    ++run;
                }
                if (run > 0) {
                    c->fill(c, left + i * p.module, y + p.code_y + j * p.module,
                            run * p.module, p.module, 0x000000UL);
                    i += run - 1;
                }
            }
        }
    } else {
        dv_round(c, left, y + p.code_y, p.side, p.side, 12, 12, 12, 12,
                 DV_C_OVER, 255);
    }
    at = y + p.text_y;
    k = dv_text_width(c, DV_FONT_TITLE, l->title,
                      (unsigned long)strlen(l->title));
    k = k > w - 20 ? w - 20 : k;
    (void)dv_text_cut(c, DV_FONT_TITLE, DV_C_BOLD, x + (w - k) / 2,
                      at + c->ascent[DV_FONT_TITLE], l->title, w - 20);
    at += l->title_h + 14;
    for (k = 0; k < 3; ++k) {
        i = dv_text_width(c, DV_FONT_TEXT, l->step[k],
                          (unsigned long)strlen(l->step[k]));
        widest = i > widest ? i : widest;
    }
    widest = widest > w - 20 ? w - 20 : widest;
    for (k = 0; k < 3; ++k) {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x + (w - widest) / 2,
                          at + c->ascent[DV_FONT_TEXT], l->step[k], w - 20);
        at += line_h + DV_L_GAP;
    }
    at += 10;
    k = dv_text_width(c, DV_FONT_TEXT, l->text,
                      (unsigned long)strlen(l->text));
    k = k > w - 20 ? w - 20 : k;
    (void)dv_text_cut(c, DV_FONT_TEXT, l->bad ? DV_C_DRAFT : DV_C_SUB,
                      x + (w - k) / 2, at + c->ascent[DV_FONT_TEXT], l->text,
                      w - 20);
    dv_link(c, l->link, l->link_on, x + (w - DV_LOGIN_W) / 2, y + p.link_y,
            DV_LOGIN_W, over);
}

int dv_login_at(const dv_login *l, int part, int w, int h, int x, int y)
{
    int link_y = DV_L_LINK_Y;

    if (x < 0 || y < 0 || x >= w || y >= h) {
        return 0;
    }
    if (part != DV_LOGIN_BOTTOM) {
        if (l->back && x < DV_L_BACK && y < DV_L_BACK) {
            return DV_LOGIN_BACK;
        }
        if (l->shield && x >= w - DV_L_BACK && y < DV_L_BACK) {
            return DV_LOGIN_SHIELD;
        }
        if (part == DV_LOGIN_TOP) {
            return 0;
        }
    }
    x -= (w - DV_LOGIN_W) / 2;
    if (x < 0 || x >= DV_LOGIN_W || l->busy) {
        return 0;
    }
    if (part == DV_LOGIN_QR) {
        dv_qr_place p;

        dv_qr_layout(l, h, l->title_h, l->line_h, &p);
        link_y = p.link_y;
    } else if (y >= DV_L_BUTTON_Y && y < DV_L_BUTTON_Y + DV_L_BUTTON_H) {
        return DV_LOGIN_NEXT;
    }
    return l->link_on && l->link[0] != '\0' && y >= link_y &&
                   y < link_y + DV_L_LINK_H
               ? DV_LOGIN_LINK
               : 0;
}
