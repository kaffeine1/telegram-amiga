/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A month to choose a day in, and under it, for a message that waits, the
 * time it goes at. Days are counted as the messages' are: 1 is 1 January
 * 1970.
 */

#include "dv.h"
#include "tg_locale.h"
#include "tg_strings.h"

#include <stdio.h>
#include <string.h>

#define DV_CAL_PAD 14
#define DV_CAL_CELL 42
#define DV_CAL_ROW 38
#define DV_CAL_ROUND 34 /* a day chosen, or its picture */
#define DV_CAL_HEAD 44
#define DV_CAL_WEEK 28
#define DV_CAL_TIME 58
#define DV_CAL_FOOT 52
#define DV_CAL_BOX 104 /* the hours, or the minutes, between their arrows */
#define DV_CAL_BUTTON_H 36

unsigned long dv_date_day(int year, int month, int day)
{
    unsigned long y = (unsigned long)(month <= 2 ? year - 1 : year);
    unsigned long mp = (unsigned long)(month > 2 ? month - 3 : month + 9);

    return y * 365UL + y / 4UL - y / 100UL + y / 400UL +
           (153UL * mp + 2UL) / 5UL + (unsigned long)day - 719468UL;
}

void dv_date_of(unsigned long day, int *year, int *month, int *mday)
{
    unsigned long z = day - 1UL + 719468UL;
    unsigned long era = z / 146097UL;
    unsigned long doe = z - era * 146097UL;
    unsigned long yoe = (doe - doe / 1460UL + doe / 36524UL -
                         doe / 146096UL) / 365UL;
    unsigned long doy = doe - (365UL * yoe + yoe / 4UL - yoe / 100UL);
    unsigned long mp = (5UL * doy + 2UL) / 153UL;

    *mday = (int)(doy - (153UL * mp + 2UL) / 5UL + 1UL);
    *month = (int)(mp < 10UL ? mp + 3UL : mp - 9UL);
    *year = (int)(yoe + era * 400UL) + (*month <= 2 ? 1 : 0);
}

void dv_month_text(char out[DV_MONTH_TEXT], int year, int month)
{
    static const long months[12] = {
        MSG_G_JANUARY, MSG_G_FEBRUARY, MSG_G_MARCH, MSG_G_APRIL, MSG_G_MAY,
        MSG_G_JUNE, MSG_G_JULY, MSG_G_AUGUST, MSG_G_SEPTEMBER, MSG_G_OCTOBER,
        MSG_G_NOVEMBER, MSG_G_DECEMBER
    };
    static const char *const months_en[12] = {
        MSG_G_JANUARY_STR, MSG_G_FEBRUARY_STR, MSG_G_MARCH_STR,
        MSG_G_APRIL_STR, MSG_G_MAY_STR, MSG_G_JUNE_STR, MSG_G_JULY_STR,
        MSG_G_AUGUST_STR, MSG_G_SEPTEMBER_STR, MSG_G_OCTOBER_STR,
        MSG_G_NOVEMBER_STR, MSG_G_DECEMBER_STR
    };

    sprintf(out, "%.30s %d", tg_str(months[month - 1], months_en[month - 1]),
            year % 10000);
}

static void dv_calendar_view(dv_calendar *m)
{
    int day;

    dv_date_of(m->day, &m->year, &m->month, &day);
}

void dv_calendar_day(dv_calendar *m, unsigned long day)
{
    m->day = day < m->first ? m->first : day > m->last ? m->last : day;
    dv_calendar_view(m);
}

void dv_calendar_step(dv_calendar *m, int by)
{
    dv_calendar_day(m, by < 0 && m->day <= (unsigned long)-by
                           ? m->first
                           : m->day + (unsigned long)(long)by);
}

static int dv_calendar_title(const dv_calendar *m)
{
    return m->title != 0 ? DV_CAL_HEAD : 0;
}

int dv_calendar_h(const dv_calendar *m)
{
    return dv_calendar_title(m) + DV_CAL_HEAD + DV_CAL_WEEK +
           6 * DV_CAL_ROW + (m->timed ? DV_CAL_TIME : 0) + DV_CAL_FOOT;
}

/* The month before (-1) or after (1) the one shown, when it has a day to
   choose. */
static int dv_calendar_turn(dv_calendar *m, int by, int go)
{
    int year = m->year;
    int month = m->month + by;
    unsigned long first;

    if (month < 1) {
        month = 12;
        --year;
    } else if (month > 12) {
        month = 1;
        ++year;
    }
    first = dv_date_day(year, month, 1);
    if (first > m->last ||
        first + (unsigned long)tg_gui_month_days(year, month) <= m->first) {
        return 0;
    }
    if (go) {
        m->year = year;
        m->month = month;
    }
    return 1;
}

static int dv_calendar_button(dv_canvas *c, const char *text)
{
    return dv_text_width(c, DV_FONT_BOLD, text,
                         (unsigned long)strlen(text)) + 32;
}

/* Where the hours (0) and the minutes (1) stand. */
static int dv_calendar_box(int which)
{
    return DV_CAL_W / 2 + (which ? 12 : -12 - DV_CAL_BOX);
}

int dv_calendar_at(dv_canvas *c, const dv_calendar *m, int x, int y)
{
    int h = dv_calendar_h(m);
    int k;

    if (x < 0 || x >= DV_CAL_W || y < 0 || y >= h) {
        return 0;
    }
    y -= dv_calendar_title(m);
    if (y >= 0 && y < DV_CAL_HEAD) {
        k = (DV_CAL_W - DV_CAL_PAD - x) / DV_CAL_CELL;
        return x >= DV_CAL_W - DV_CAL_PAD || k > 1 ? 0
               : k == 0                            ? DV_CAL_NEXT
                                                   : DV_CAL_PREV;
    }
    y -= DV_CAL_HEAD + DV_CAL_WEEK;
    if (y >= 0 && y < 6 * DV_CAL_ROW) {
        if (x < DV_CAL_PAD || x >= DV_CAL_PAD + 7 * DV_CAL_CELL) {
            return 0;
        }
        k = y / DV_CAL_ROW * 7 + (x - DV_CAL_PAD) / DV_CAL_CELL + 1 -
            tg_gui_month_first_weekday(m->year, m->month);
        if (k < 1 || k > tg_gui_month_days(m->year, m->month) ||
            dv_date_day(m->year, m->month, k) < m->first ||
            dv_date_day(m->year, m->month, k) > m->last) {
            return 0;
        }
        return DV_CAL_DAY + k;
    }
    y -= 6 * DV_CAL_ROW;
    if (m->timed && y >= 0 && y < DV_CAL_TIME) {
        for (k = 0; k < 2; ++k) {
            int at = x - dv_calendar_box(k);

            if (at >= 0 && at < DV_CAL_BOX) {
                return DV_CAL_HOUR_DOWN + 2 * k + (at >= DV_CAL_BOX / 2);
            }
        }
        return 0;
    }
    y -= m->timed ? DV_CAL_TIME : 0;
    if (y >= 0) {
        int go = m->go != 0 ? dv_calendar_button(c, m->go) + 8 : 0;
        int cancel = dv_calendar_button(c, m->cancel);
        int at = DV_CAL_W - 10 - x;

        return at < 0            ? 0
               : at < go - 8     ? DV_CAL_GO
               : at < go         ? 0
               : at < go + cancel ? DV_CAL_CANCEL
                                 : 0;
    }
    return 0;
}

int dv_calendar_do(dv_calendar *m, int what, int fine)
{
    int by = fine ? 1 : 5;

    m->digits = 0;
    if (what > DV_CAL_DAY) {
        m->day = dv_date_day(m->year, m->month, what - DV_CAL_DAY);
        return m->timed ? 0 : 1;
    }
    switch (what) {
    case DV_CAL_GO:
        return 1;
    case DV_CAL_CANCEL:
        return -1;
    case DV_CAL_PREV:
    case DV_CAL_NEXT:
        (void)dv_calendar_turn(m, what == DV_CAL_PREV ? -1 : 1, 1);
        break;
    case DV_CAL_HOUR_DOWN:
    case DV_CAL_HOUR_UP:
        m->hour = (m->hour + (what == DV_CAL_HOUR_UP ? 1 : 23)) % 24;
        break;
    case DV_CAL_MINUTE_UP: /* on the next five of them */
        m->minute = (m->minute / by + 1) * by % 60;
        break;
    case DV_CAL_MINUTE_DOWN:
        m->minute = ((m->minute + by - 1) / by * by + 60 - by) % 60;
        break;
    }
    return 0;
}

void dv_calendar_digit(dv_calendar *m, int digit)
{
    int *to = m->digits < 2 ? &m->hour : &m->minute;

    if (!m->timed || digit < 0 || digit > 9) {
        return;
    }
    if ((m->digits & 1) == 0) {
        *to = digit;
    } else if (*to * 10 + digit < (m->digits < 2 ? 24 : 60)) {
        *to = *to * 10 + digit;
    } else {
        return; /* no such hour, or minute */
    }
    m->digits = (m->digits + 1) % 4;
}

static void dv_calendar_middle(dv_canvas *c, int font, unsigned long rgb,
                               const char *text, unsigned long len, int x,
                               int y, int w, int h)
{
    (void)dv_text(c, font, rgb, x + (w - dv_text_width(c, font, text, len)) / 2,
                  y + (h - c->height[font]) / 2 + c->ascent[font], text, len);
}

static void dv_calendar_arrow(dv_canvas *c, int icon, int x, int y, int w,
                              int h, int on, int over)
{
    int size = dv_icon_size(icon);

    if (on && over) {
        dv_round(c, x + (w - 32) / 2, y + (h - 32) / 2, 32, 32, 16, 16, 16,
                 16, DV_C_OVER, 255);
    }
    dv_icon(c, icon, x + (w - size) / 2, y + (h - size) / 2,
            on ? DV_C_ICON : DV_C_MUTED);
}

/* A day with its picture, round and darkened under its number; the one
   chosen in a ring. */
static void dv_calendar_picture(dv_canvas *c, const unsigned char *rgb,
                                int x, int y, int size, int on, int over)
{
    int r = size / 2;

    if (on) {
        dv_round(c, x - 3, y - 3, size + 6, size + 6, r + 3, r + 3, r + 3,
                 r + 3, DV_C_ACTIVE, 255);
        dv_round(c, x - 1, y - 1, size + 2, size + 2, r + 1, r + 1, r + 1,
                 r + 1, DV_C_BG, 255);
    }
    dv_picture_round(c, x, y, size, size, r, r, r, r, rgb);
    dv_round(c, x, y, size, size, r, r, r, r, 0x000000UL, over ? 130 : 90);
}

void dv_calendar_paint(dv_canvas *c, dv_calendar *m, int x, int y, int over)
{
    const char *week = TG_STR(MSG_W_CAL_WEEKDAYS);
    int first = tg_gui_month_first_weekday(m->year, m->month);
    int right;
    char text[DV_MONTH_TEXT];
    int k;

    c->fill(c, x, y, DV_CAL_W, dv_calendar_h(m), DV_C_BG);
    if (m->title != 0) {
        (void)dv_text_cut(c, DV_FONT_BOLD,
                          m->note[0] != '\0' ? DV_C_ACTIVE_TEXT : DV_C_BOLD,
                          x + DV_CAL_PAD + 10,
                          y + (DV_CAL_HEAD - c->height[DV_FONT_BOLD]) / 2 + 4 +
                              c->ascent[DV_FONT_BOLD],
                          m->note[0] != '\0' ? m->note : m->title,
                          DV_CAL_W - 2 * DV_CAL_PAD - 20);
        y += DV_CAL_HEAD;
    }
    dv_month_text(text, m->year, m->month);
    (void)dv_text(c, DV_FONT_BOLD, DV_C_BOLD, x + DV_CAL_PAD + 10,
                  y + (DV_CAL_HEAD - c->height[DV_FONT_BOLD]) / 2 +
                      c->ascent[DV_FONT_BOLD],
                  text, (unsigned long)strlen(text));
    right = x + DV_CAL_W - DV_CAL_PAD - DV_CAL_CELL;
    dv_calendar_arrow(c, DV_ICON_RIGHT, right, y, DV_CAL_CELL, DV_CAL_HEAD,
                      dv_calendar_turn(m, 1, 0), over == DV_CAL_NEXT);
    dv_calendar_arrow(c, DV_ICON_LEFT, right - DV_CAL_CELL, y, DV_CAL_CELL,
                      DV_CAL_HEAD, dv_calendar_turn(m, -1, 0),
                      over == DV_CAL_PREV);
    y += DV_CAL_HEAD;
    for (k = 0; k < 7; ++k) { /* the catalog's seven words */
        unsigned long len = 0UL;

        while (week[len] != '\0' && week[len] != ' ') {
            ++len;
        }
        dv_calendar_middle(c, DV_FONT_TEXT, DV_C_SUB, week, len,
                           x + DV_CAL_PAD + k * DV_CAL_CELL, y, DV_CAL_CELL,
                           DV_CAL_WEEK);
        week += len;
        while (*week == ' ') {
            ++week;
        }
    }
    y += DV_CAL_WEEK;
    for (k = 1; k <= tg_gui_month_days(m->year, m->month); ++k) {
        unsigned long day = dv_date_day(m->year, m->month, k);
        int at = first + k - 1;
        int cx = x + DV_CAL_PAD + at % 7 * DV_CAL_CELL;
        int cy = y + at / 7 * DV_CAL_ROW;
        int on = day == m->day;
        int can = day >= m->first && day <= m->last;
        int size = on ? DV_CAL_ROUND - 6 : DV_CAL_ROUND;
        const unsigned char *rgb =
            can && m->picture != 0 ? m->picture(c, day, size) : 0;

        if (rgb != 0) {
            dv_calendar_picture(c, rgb, cx + (DV_CAL_CELL - size) / 2,
                                cy + 2 + (DV_CAL_ROUND - size) / 2, size, on,
                                over == DV_CAL_DAY + k);
        } else if (on || (can && over == DV_CAL_DAY + k)) {
            dv_round(c, cx + (DV_CAL_CELL - DV_CAL_ROUND) / 2, cy + 2,
                     DV_CAL_ROUND, DV_CAL_ROUND, DV_CAL_ROUND / 2,
                     DV_CAL_ROUND / 2, DV_CAL_ROUND / 2, DV_CAL_ROUND / 2,
                     on ? DV_C_ACTIVE : DV_C_OVER, 255);
        }
        sprintf(text, "%d", k);
        dv_calendar_middle(c, day == m->today ? DV_FONT_BOLD : DV_FONT_TEXT,
                           rgb != 0          ? 0xffffffUL
                           : on              ? DV_C_ON
                           : !can            ? DV_C_MUTED
                           : day == m->today ? DV_C_ACTIVE_TEXT
                                             : DV_C_FG,
                           text, (unsigned long)strlen(text), cx, cy,
                           DV_CAL_CELL, DV_CAL_ROW);
    }
    y += 6 * DV_CAL_ROW;
    if (m->timed) {
        int top = y + (DV_CAL_TIME - 36) / 2;

        for (k = 0; k < 2; ++k) {
            int bx = x + dv_calendar_box(k);

            dv_round(c, bx, top, DV_CAL_BOX, 36, 18, 18, 18, 18, DV_C_OVER,
                     255);
            dv_calendar_arrow(c, DV_ICON_LEFT, bx, top, 34, 36, 1, 0);
            dv_calendar_arrow(c, DV_ICON_RIGHT, bx + DV_CAL_BOX - 34, top, 34,
                              36, 1, 0);
            sprintf(text, "%02d", (k ? m->minute : m->hour) % 100);
            dv_calendar_middle(c, DV_FONT_BOLD, DV_C_BOLD, text, 2UL, bx, top,
                               DV_CAL_BOX, 36);
        }
        dv_calendar_middle(c, DV_FONT_BOLD, DV_C_BOLD, ":", 1UL,
                           x + DV_CAL_W / 2 - 12, top, 24, 36);
        y += DV_CAL_TIME;
    }
    right = x + DV_CAL_W - 10;
    for (k = DV_CAL_GO; k >= DV_CAL_CANCEL; --k) {
        const char *word = k == DV_CAL_GO ? m->go : m->cancel;
        int bw;

        if (word == 0) {
            continue;
        }
        bw = dv_calendar_button(c, word);
        right -= bw;
        if (over == k) {
            dv_round(c, right, y + (DV_CAL_FOOT - DV_CAL_BUTTON_H) / 2, bw,
                     DV_CAL_BUTTON_H, 4, 4, 4, 4, DV_C_LIT, 255);
        }
        dv_calendar_middle(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, word,
                           (unsigned long)strlen(word), right, y, bw,
                           DV_CAL_FOOT);
        right -= 8;
    }
}
