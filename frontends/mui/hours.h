/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The hours of a shop: a week as Telegram has it, in minutes from Monday,
 * and as people write it, day by day.
 */

#ifndef HOURS_H
#define HOURS_H

#include "tg_business.h"

#define HOURS_DAY 1440
#define HOURS_NIGHT 360 /* until six it is still the evening before */

/* The times of each day, 0 = Monday: from and to, minutes from its midnight;
   `to` may be HOURS_NIGHT past the next one. */
typedef struct hours_week {
    int count[7];
    short time[7][TG_BUSINESS_TIMES][2];
} hours_week;

void hours_split(hours_week *week, const tg_business_hours *hours);
/* Back in minutes from Monday, those that touch made one. 0 = there are too
   many for Telegram. */
int hours_join(tg_business_hours *hours, const hours_week *week);
/* A day's times in order, those that touch made one. */
void hours_tidy(hours_week *week, int day);
/* "09:00 - 13:00, 14:00 - 18:00", "closed", "open 24 hours". */
void hours_day_text(char *out, unsigned long size, const hours_week *week,
                    int day);
void hours_clock(char out[8], int minute);
/* "9:30", "9", "24:00": the minutes, -1 = no time of the day. */
int hours_typed(const char *text);
/* The minute of the week at a server's time in a zone so many seconds east
   of UTC; and in how many it opens: 0 = it is open, -1 = it never does. */
long hours_now(unsigned long when, long offset);
long hours_until(const unsigned short (*open)[2], int count, long now);
/* "Closed, opens in 3 h"; "Open now". */
void hours_state(char *out, unsigned long size, long until);

#endif
