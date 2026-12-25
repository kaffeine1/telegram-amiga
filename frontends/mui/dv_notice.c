/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The card in the corner of the screen that says a message came: the
 * picture, the chat's name and the message, as Telegram Desktop's own.
 */

#include "dv.h"

#include <string.h>

#define DV_NOTICE_PAD 9
#define DV_NOTICE_TEXT_X (DV_NOTICE_PAD + DV_NOTICE_PHOTO + 12)
#define DV_NOTICE_CLOSE 30 /* the corner of the cross */

int dv_notice_at(int x, int y)
{
    if (x < 0 || x >= DV_NOTICE_W || y < 0 || y >= DV_NOTICE_H) {
        return 0;
    }
    return x >= DV_NOTICE_W - DV_NOTICE_CLOSE && y < DV_NOTICE_CLOSE
               ? DV_NOTICE_AWAY
               : DV_NOTICE_OPEN;
}

void dv_notice_paint(dv_canvas *c, const dv_notice *n, int x, int y,
                     int over)
{
    static char line[TG_GUI_TEXT_MAX];
    int room = DV_NOTICE_W - DV_NOTICE_TEXT_X - DV_NOTICE_PAD;
    int left = x + DV_NOTICE_TEXT_X;
    int step = c->height[DV_FONT_TEXT] + 2;
    int base = y + DV_NOTICE_PAD + 2 + c->ascent[DV_FONT_BOLD];
    int size = dv_icon_size(DV_ICON_CLOSE);
    const char *p;
    int k;

    c->fill(c, x, y, DV_NOTICE_W, DV_NOTICE_H, DV_C_LINE);
    c->fill(c, x + 1, y + 1, DV_NOTICE_W - 2, DV_NOTICE_H - 2, DV_C_BG);
    dv_userpic(c, x + DV_NOTICE_PAD, y + DV_NOTICE_PAD, DV_NOTICE_PHOTO,
               n->color, n->initials, n->id_hi, n->id_lo);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, left, base, n->head,
                      room - DV_NOTICE_CLOSE + DV_NOTICE_PAD);
    dv_icon(c, DV_ICON_CLOSE,
            x + DV_NOTICE_W - 1 - (DV_NOTICE_CLOSE + size) / 2,
            y + 1 + (DV_NOTICE_CLOSE - size) / 2,
            over == DV_NOTICE_AWAY ? DV_C_FG : DV_C_MUTED);
    /* two lines of it: broken at the last blank that fits */
    tg_gui_strip_markers(line, sizeof(line), n->body);
    dv_plain_label(line);
    for (k = 0; line[k] != '\0'; ++k) {
        if (line[k] == '\n' || line[k] == '\r' || line[k] == '\t') {
            line[k] = ' ';
        }
    }
    p = line;
    base += step + 2;
    if (dv_text_width(c, DV_FONT_TEXT, p, (unsigned long)strlen(p)) > room) {
        unsigned long fit = 0UL;
        unsigned long i;

        for (i = 1UL; p[i] != '\0'; ++i) {
            if (p[i] == ' ') {
                if (dv_text_width(c, DV_FONT_TEXT, p, i) > room) {
                    break;
                }
                fit = i;
            }
        }
        if (fit > 0UL) {
            (void)dv_text(c, DV_FONT_TEXT, n->dim ? DV_C_SUB : DV_C_FG, left,
                          base, p, fit);
            p += fit + 1UL;
            base += step;
        }
    }
    (void)dv_text_cut(c, DV_FONT_TEXT, n->dim ? DV_C_SUB : DV_C_FG, left,
                      base, p, room);
}
