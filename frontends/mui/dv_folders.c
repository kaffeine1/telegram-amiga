/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The chat folders in the dark column at the left of Telegram Desktop's
 * window: the menu's button on top, then an icon and a name for each.
 */

#include "dv.h"

#include "tg_locale.h"

#include <stdio.h>
#include <string.h>


int dv_folders_at(const dv_folders *f, int y)
{
    int k;

    if (y < 0) {
        return -1;
    }
    if (y < DV_TOP_H) {
        return DV_RAIL_MENU;
    }
    for (k = 0; k < f->count; ++k) {
        if (y < f->foot[k]) {
            return k;
        }
    }
    if (f->count == 0) {
        return -1;
    }
    if (f->away && y < f->away_foot) {
        return DV_RAIL_ARCHIVE;
    }
    return y < (f->away ? f->away_foot : f->foot[f->count - 1]) + DV_RAIL_H
               ? DV_RAIL_EDIT
               : -1;
}

int dv_folders_drop_at(const dv_folders *f, int y)
{
    int k = dv_folders_at(f, y);

    return k == DV_RAIL_EDIT || (k == DV_RAIL_ARCHIVE && !f->away_on) ||
                   (k >= 0 && f->title[k][0] != '\0' && !f->has[k])
               ? k
               : -1;
}

/* How many of the name's bytes its first line takes: all of them where they
   fit, or up to the last space that lets them. */
static unsigned long folders_break(dv_canvas *c, const char *name, int w)
{
    unsigned long len = (unsigned long)strlen(name);
    unsigned long at;

    if (dv_text_width(c, DV_FONT_SMALL, name, len) <= w) {
        return len;
    }
    for (at = len; at > 1UL; --at) {
        if (name[at - 1UL] == ' ' &&
            dv_text_width(c, DV_FONT_SMALL, name, at - 1UL) <= w) {
            return at - 1UL;
        }
    }
    return len;
}

static void folders_line(dv_canvas *c, const char *text, unsigned long rgb,
                         int x, int y, int w)
{
    int tw = dv_text_width(c, DV_FONT_SMALL, text, (unsigned long)strlen(text));

    if (tw > w - 8) {
        tw = w - 8;
    }
    (void)dv_text_cut(c, DV_FONT_SMALL, rgb, x + (w - tw) / 2,
                      y + c->ascent[DV_FONT_SMALL], text, w - 8);
}

/* One button, active 2 = a chat may be dropped there now; how high it is. */
static int folders_button(dv_canvas *c, const char *title, int icon, int x,
                          int top, int w, int active, int over)
{
    unsigned long rgb = active == 2 ? DV_C_ON
                        : active    ? DV_C_RAIL_FG_ACTIVE
                                    : DV_C_RAIL_FG;
    unsigned long len = (unsigned long)strlen(title);
    unsigned long cut = folders_break(c, title, w - 8);
    int h = DV_RAIL_H + (cut < len ? DV_RAIL_LINE : 0);
    int size = dv_icon_size(icon);
    char first[TG_GUI_NAME_MAX];

    if (active || over) {
        c->fill(c, x, top, w, h,
                active == 2 ? DV_C_ACTIVE
                : active    ? DV_C_RAIL_ACTIVE
                            : DV_C_RAIL_OVER);
    }
    dv_icon(c, icon, x + (w - size) / 2, top + 9,
            active == 2 ? DV_C_ON
            : active    ? DV_C_RAIL_FG_ACTIVE
                        : DV_C_RAIL_ICON);
    if (cut < len && cut < sizeof(first)) {
        memcpy(first, title, cut);
        first[cut] = '\0';
        folders_line(c, first, rgb, x, top + 38, w);
        folders_line(c, title + cut + 1UL, rgb, x, top + 38 + DV_RAIL_LINE, w);
    } else {
        folders_line(c, title, rgb, x, top + 38, w);
    }
    return h;
}

/* How many unread, on a rim of the button's own colour that keeps it off the
   icon. */
static void folders_badge(dv_canvas *c, int unread, int loud, int left,
                          int top, unsigned long rim)
{
    char text[16];
    int tw;
    int bw;

    sprintf(text, "%d", unread > 9999 ? 9999 : unread);
    tw = dv_text_width(c, DV_FONT_SMALL, text, (unsigned long)strlen(text));
    bw = tw + 8 < 16 ? 16 : tw + 8;
    dv_round(c, left - 2, top + 4, bw + 4, 20, 10, 10, 10, 10, rim, 255);
    dv_round(c, left, top + 6, bw, 16, 8, 8, 8, 8,
             loud ? DV_C_RAIL_FG_ACTIVE : DV_C_RAIL_ICON, 255);
    (void)dv_text(c, DV_FONT_SMALL, DV_C_RAIL_ON, left + (bw - tw) / 2,
                  top + 6 + (16 - c->height[DV_FONT_SMALL]) / 2 +
                      c->ascent[DV_FONT_SMALL],
                  text, (unsigned long)strlen(text));
}

/* The Archive's button; how high it is. */
static int folders_away(dv_canvas *c, const dv_folders *f, int x, int top,
                        int w, int over)
{
    int active = f->carry && f->drop == DV_RAIL_ARCHIVE ? 2 : f->away_on;
    int h = folders_button(c, TG_STR(MSG_MENU_ARCHIVE), DV_ICON_ARCHIVE_FULL,
                           x, top, w, active, over && !f->carry);

    if (f->away_unread > 0 && active != 2) {
        folders_badge(c, f->away_unread, f->away_loud, x + w / 2 + 3, top,
                      active             ? DV_C_RAIL_ACTIVE
                      : over && !f->carry ? DV_C_RAIL_OVER
                                          : DV_C_RAIL);
    }
    if (f->carry && f->away_on) { /* there already */
        dv_blend(c, x, top, w, h, DV_C_RAIL, 128);
    }
    return h;
}

void dv_folders_paint(dv_canvas *c, dv_folders *f, int x, int y, int w, int h,
                      int over)
{
    int size = dv_icon_size(DV_ICON_MENU);
    int top = y + DV_TOP_H;
    int k;

    c->fill(c, x, y, w, h, DV_C_RAIL);
    if (over == DV_RAIL_MENU) {
        c->fill(c, x, y, w, DV_TOP_H, DV_C_RAIL_OVER);
    }
    dv_icon(c, DV_ICON_MENU, x + (w - size) / 2, y + (DV_TOP_H - size) / 2,
            DV_C_RAIL_ICON);
    for (k = 0; k < f->count; ++k) {
        int all = f->title[k][0] == '\0';
        int active = f->carry && f->drop == k ? 2
                     : k == f->current && !f->away_on;
        int next = top + folders_button(c,
                                        all ? TG_STR(MSG_G_ALL_CHATS)
                                            : f->title[k],
                                        all ? DV_ICON_CHATS_FULL
                                            : DV_ICON_FOLDER_FULL,
                                        x, top, w, active,
                                        k == over && !f->carry);

        if (f->carry && f->has[k]) {
            size = dv_icon_size(DV_ICON_CHECK);
            dv_round(c, x + w / 2 + 3, top + 4, 20, 20, 10, 10, 10, 10,
                     DV_C_ACTIVE, 255);
            dv_icon(c, DV_ICON_CHECK, x + w / 2 + 13 - size / 2,
                    top + 14 - size / 2, DV_C_ON);
        } else if (f->unread[k] > 0 && active != 2) {
            folders_badge(c, f->unread[k], f->loud[k], x + w / 2 + 3, top,
                          active      ? DV_C_RAIL_ACTIVE
                          : k == over ? DV_C_RAIL_OVER
                                      : DV_C_RAIL);
        }
        if (f->carry && (all || f->has[k])) { /* not there */
            dv_blend(c, x, top, w, next - top, DV_C_RAIL, 128);
        }
        top = next;
        f->foot[k] = top - y;
    }
    if (f->count > 0 && f->away) {
        top += folders_away(c, f, x, top, w, over == DV_RAIL_ARCHIVE);
        f->away_foot = top - y;
    }
    if (f->count > 0) {
        if (f->carry) {
            (void)folders_button(c, TG_STR(MSG_M_NEW_FOLDER),
                                 DV_ICON_FOLDER_FULL, x, top, w,
                                 f->drop == DV_RAIL_EDIT ? 2 : 0, 0);
        } else {
            (void)folders_button(c, TG_STR(MSG_MENU_EDIT), DV_ICON_SLIDERS, x,
                                 top, w, 0, over == DV_RAIL_EDIT);
        }
    }
    if (f->carry && f->carry_x >= 0 && f->held != 0) {
        const tg_gui_chat *m = f->held;
        int own = (m->avatar_hi | m->avatar_lo) != 0UL;
        int left = x + (f->carry_x + 38 > w ? w - 38 : f->carry_x);

        dv_round(c, left + 1, y + f->carry_y + 10, 36, 36, 18, 18,
                 18, 18, DV_C_ON, 255);
        dv_userpic(c, left + 3, y + f->carry_y + 12, 32,
                   m->avatar_color, m->initials,
                   own ? m->avatar_hi : m->peer_id_hi,
                   own ? m->avatar_lo : m->peer_id_lo);
    }
}
