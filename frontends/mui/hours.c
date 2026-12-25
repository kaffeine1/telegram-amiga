/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See hours.h.
 */

#include "hours.h"

#include "tg_gui_frontend.h"
#include "tg_locale.h"
#include "tg_strings.h"

#include <stdio.h>
#include <string.h>

#define HOURS_WEEK (7L * HOURS_DAY)

/* One more time of a day, if there is room. */
static void hours_put(hours_week *week, int day, long from, long to)
{
    int n = week->count[day];

    if (from < to && n < TG_BUSINESS_TIMES) {
        week->time[day][n][0] = (short)from;
        week->time[day][n][1] = (short)to;
        week->count[day] = n + 1;
    }
}

static void hours_drop(hours_week *week, int day, int k)
{
    --week->count[day];
    memmove(week->time[day][k], week->time[day][k + 1],
            (size_t)(week->count[day] - k) * sizeof(week->time[day][0]));
}

void hours_tidy(hours_week *week, int day)
{
    short (*time)[2] = week->time[day];
    int k;

    for (k = 1; k < week->count[day];) { /* a few of them: by swaps */
        short from = time[k][0];
        short to = time[k][1];

        if (from < time[k - 1][0]) {
            time[k][0] = time[k - 1][0];
            time[k][1] = time[k - 1][1];
            time[k - 1][0] = from;
            time[k - 1][1] = to;
            k = k > 1 ? k - 1 : 1;
        } else if (from <= time[k - 1][1]) {
            if (to > time[k - 1][1]) {
                time[k - 1][1] = to;
            }
            hours_drop(week, day, k);
        } else {
            ++k;
        }
    }
}

void hours_split(hours_week *week, const tg_business_hours *hours)
{
    static tg_business_hours whole;
    int day;
    int k;

    /* made one where they touch, over midnight too */
    memset(week, 0, sizeof(*week));
    whole = *hours;
    for (k = 1; k < whole.count; ++k) {
        unsigned short from = whole.open[k][0];
        unsigned short to = whole.open[k][1];
        int at = k;

        for (; at > 0 && whole.open[at - 1][0] > from; --at) {
            whole.open[at][0] = whole.open[at - 1][0];
            whole.open[at][1] = whole.open[at - 1][1];
        }
        whole.open[at][0] = from;
        whole.open[at][1] = to;
    }
    for (k = 0; k < whole.count; ++k) {
        long from = whole.open[k][0];
        long to = whole.open[k][1];

        while (k + 1 < whole.count && whole.open[k + 1][0] <= to) {
            ++k;
            to = whole.open[k][1] > to ? whole.open[k][1] : to;
        }
        while (from < to) {
            long begin;
            long end;

            day = (int)(from / HOURS_DAY);
            begin = (long)day * HOURS_DAY;
            end = begin + HOURS_DAY;
            /* a whole day stays one, and a night belongs to its evening */
            if (to <= end || (from > begin && to <= end + HOURS_NIGHT)) {
                end = to;
            }
            hours_put(week, day % 7, from - begin, end - begin);
            from = end;
        }
    }
    /* Sunday's night is on Telegram's Monday */
    k = week->count[6] - 1;
    if (k >= 0 && week->count[0] > 0 && week->time[6][k][0] > 0 &&
        week->time[6][k][1] == HOURS_DAY && week->time[0][0][0] == 0 &&
        week->time[0][0][1] <= HOURS_NIGHT) {
        week->time[6][k][1] = (short)(HOURS_DAY + week->time[0][0][1]);
        hours_drop(week, 0, 0);
    }
    for (day = 0; day < 7; ++day) {
        hours_tidy(week, day);
    }
}

int hours_join(tg_business_hours *hours, const hours_week *week)
{
    static long time[7 * TG_BUSINESS_TIMES + 1][2];
    int count = 0;
    int n = 0;
    int day;
    int k;

    hours->count = 0;
    for (day = 0; day < 7; ++day) {
        for (k = 0; k < week->count[day]; ++k) {
            time[count][0] = (long)day * HOURS_DAY + week->time[day][k][0];
            time[count][1] = (long)day * HOURS_DAY + week->time[day][k][1];
            if (time[count][1] > HOURS_WEEK) { /* a night of Sunday's */
                memmove(time[1], time[0],
                        (size_t)(count + 1) * sizeof(time[0]));
                time[0][0] = 0L;
                time[0][1] = time[++count][1] - HOURS_WEEK;
                time[count][1] = HOURS_WEEK;
            }
            ++count;
        }
    }
    for (k = 0; k < count; ++k) {
        long from = time[k][0];
        long to = time[k][1];

        while (k + 1 < count && time[k + 1][0] <= to) {
            ++k;
            to = time[k][1] > to ? time[k][1] : to;
        }
        if (n == TG_BUSINESS_TIMES) {
            return 0;
        }
        hours->open[n][0] = (unsigned short)from;
        hours->open[n++][1] = (unsigned short)to;
    }
    hours->count = n;
    return 1;
}

void hours_clock(char out[8], int minute)
{
    if (minute != HOURS_DAY) { /* which is said so */
        minute = minute < 0 ? 0 : minute % HOURS_DAY;
    }
    sprintf(out, "%02d:%02d", minute / 60, minute % 60);
}

void hours_day_text(char *out, unsigned long size, const hours_week *week,
                    int day)
{
    unsigned long at = 0UL;
    char from[8];
    char to[8];
    int k;

    if (week->count[day] == 0 ||
        (week->time[day][0][0] == 0 && week->time[day][0][1] >= HOURS_DAY)) {
        sprintf(out, "%.*s", (int)size - 1,
                week->count[day] == 0 ? TG_STR(MSG_X_DAY_CLOSED)
                                      : TG_STR(MSG_X_DAY_WHOLE));
        return;
    }
    out[0] = '\0';
    for (k = 0; k < week->count[day] && at + 16UL < size; ++k) {
        hours_clock(from, week->time[day][k][0]);
        hours_clock(to, week->time[day][k][1]);
        at += (unsigned long)sprintf(out + at, "%s%s - %s",
                                     at > 0UL ? ", " : "", from, to);
    }
}

int hours_typed(const char *text)
{
    int part[2];
    int digits;
    int k;

    part[0] = part[1] = 0;
    while (*text == ' ') {
        ++text;
    }
    for (k = 0; k < 2; ++k) {
        for (digits = 0; *text >= '0' && *text <= '9'; ++text) {
            part[k] = part[k] * 10 + (*text - '0');
            if (++digits > 2) {
                return -1;
            }
        }
        if (digits == 0) {
            return -1;
        }
        if (k > 0 || (*text != ':' && *text != '.')) {
            break;
        }
        ++text;
    }
    while (*text == ' ') {
        ++text;
    }
    return *text != '\0' || part[1] > 59 || part[0] > 24 ||
                   (part[0] == 24 && part[1] > 0)
               ? -1
               : part[0] * 60 + part[1];
}

long hours_now(unsigned long when, long offset)
{
    unsigned long there = when + (unsigned long)offset; /* west: it wraps */

    there &= 0xffffffffUL;
    /* 1 January 1970 was a Thursday */
    return (long)((there / 60UL + 3UL * HOURS_DAY) %
                  (unsigned long)HOURS_WEEK);
}

long hours_until(const unsigned short (*open)[2], int count, long now)
{
    long best = -1L;
    int k;

    for (k = 0; k < count; ++k) {
        long from = open[k][0];
        long to = open[k][1];
        long until;

        if ((now >= from && now < to) || now + HOURS_WEEK < to) {
            return 0L;
        }
        until = from > now ? from - now : from + HOURS_WEEK - now;
        best = best < 0L || until < best ? until : best;
    }
    return best;
}

void hours_state(char *out, unsigned long size, long until)
{
    char time[48];

    if (until <= 0L) {
        sprintf(out, "%.*s", (int)size - 1,
                until == 0L ? TG_STR(MSG_X_OPEN_NOW)
                            : TG_STR(MSG_X_CLOSED_NOW));
        return;
    }
    /* days, or hours, or minutes: not all of them */
    until -= until % (until >= HOURS_DAY ? HOURS_DAY : until >= 60L ? 60L
                                                                    : 1L);
    tg_gui_frontend_seconds(time, sizeof(time), (unsigned long)until * 60UL);
    tg_locale_format(out, size, TG_STR(MSG_M_BIZ_OPENS_IN), time);
}
