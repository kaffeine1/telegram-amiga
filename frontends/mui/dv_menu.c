/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The main menu, in the chat list's place while it is open: who is signed
 * in, then an icon and a name for each thing to do.
 */

#include "dv.h"

#include <string.h>

#define DV_MENU_COVER_H 122
#define DV_MENU_ITEM_H 40
#define DV_MENU_ITEM_LOW 28 /* in a window too low for them all */
#define DV_MENU_GAP 13 /* a line with room round it */
#define DV_MENU_PHOTO 48

/* How high an item is with `h` for the whole menu. */
static int dv_menu_row(const dv_menu *m, int h)
{
    int room = h - DV_MENU_COVER_H;
    int k;

    for (k = 0; k < m->count; ++k) {
        room -= m->item[k].apart ? DV_MENU_GAP : 0;
    }
    if (m->count > 0 && room < m->count * DV_MENU_ITEM_H) {
        room /= m->count;
        return room > DV_MENU_ITEM_LOW ? room : DV_MENU_ITEM_LOW;
    }
    return DV_MENU_ITEM_H;
}

/* All of it, which may be more than the window holds. */
int dv_menu_height(const dv_menu *m, int h)
{
    int tall = DV_MENU_COVER_H + m->count * dv_menu_row(m, h);
    int k;

    for (k = 0; k < m->count; ++k) {
        tall += m->item[k].apart ? DV_MENU_GAP : 0;
    }
    return tall;
}

int dv_menu_at(const dv_menu *m, int y)
{
    int row = m->row > 0 ? m->row : DV_MENU_ITEM_H;
    int top = DV_MENU_COVER_H;
    int k;

    if (y >= DV_MENU_COVER_H - 52 && y < DV_MENU_COVER_H - 8) {
        return DV_MENU_HEAD;
    }
    for (k = 0; k < m->count; ++k) {
        top += m->item[k].apart ? DV_MENU_GAP : 0;
        if (y >= top && y < top + row) {
            return k;
        }
        top += row;
    }
    return -1;
}

/* A little arrow, down or up. */
static void dv_menu_arrow(dv_canvas *c, int x, int y, int up,
                          unsigned long rgb)
{
    int k;

    for (k = 0; k < 5; ++k) {
        int at = up ? y + 4 - k : y + k;

        c->fill(c, x + k, at, 2, 2, rgb);
        c->fill(c, x + 8 - k, at, 2, 2, rgb);
    }
}

void dv_menu_paint(dv_canvas *c, dv_menu *m, int x, int y, int w, int h,
                   int scroll, int over)
{
    int top = y - scroll + DV_MENU_COVER_H;
    int row = dv_menu_row(m, h);
    int k;

    m->row = row;
    c->fill(c, x, y, w, h, DV_C_BG);
    y -= scroll;
    dv_userpic(c, x + 24, y + 14, DV_MENU_PHOTO, m->color, m->initials,
               m->id_hi, m->id_lo);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x + 24,
                      y + 80 + c->ascent[DV_FONT_BOLD], m->name, w - 74);
    dv_menu_arrow(c, x + w - 34, y + 86, m->open,
                  over == DV_MENU_HEAD ? DV_C_BOLD : DV_C_ICON);
    c->fill(c, x, top - 8, w, 1, DV_C_LINE);
    for (k = 0; k < m->count; ++k) {
        int size = dv_icon_size(m->item[k].icon);

        if (m->item[k].apart) {
            c->fill(c, x, top + DV_MENU_GAP / 2, w, 1, DV_C_LINE);
            top += DV_MENU_GAP;
        }
        if (k == over) {
            c->fill(c, x, top, w, row, DV_C_OVER);
        }
        if (m->item[k].love) {
            dv_round(c, x + 10, top + 2, w - 20, row - 4, 8, 8, 8, 8,
                     DV_C_DRAFT, k == over ? 70 : 38);
        }
        if (m->item[k].face) {
            dv_userpic(c, x + 23, top + (row - 26) / 2, 26,
                       m->item[k].color, m->item[k].initials,
                       m->item[k].on ? m->id_hi : 0UL,
                       m->item[k].on ? m->id_lo : 0UL);
            if (m->item[k].on) {
                dv_icon(c, DV_ICON_CHECK,
                        x + w - 24 - dv_icon_size(DV_ICON_CHECK),
                        top + (row -
                               dv_icon_size(DV_ICON_CHECK)) / 2,
                        DV_C_ACTIVE);
            }
        } else if (m->item[k].love) {
            dv_emoji_at(c, 0x2764UL, x + 36 - DV_EMOJI_LARGE / 2,
                        top + (row - DV_EMOJI_LARGE) / 2, DV_EMOJI_LARGE);
        } else {
            dv_icon(c, m->item[k].icon, x + 36 - size / 2,
                    top + (row - size) / 2, DV_C_ICON);
        }
        (void)dv_text_cut(c, DV_FONT_BOLD,
                          m->item[k].love ? DV_C_DRAFT : DV_C_FG, x + 64,
                          top +
                              (row - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          m->item[k].text,
                          w - (m->item[k].turns ? 124 : 74));
        if (m->item[k].turns) {
            dv_switch(c, x + w - 54, top + (row - 18) / 2,
                      m->item[k].on);
        }
        top += row;
    }
}
