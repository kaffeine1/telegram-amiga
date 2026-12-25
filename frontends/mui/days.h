/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The small picture of each day in the calendar of a chat: the photo or the
 * film sent last on it. No toolkit here.
 */

#ifndef DAYS_H
#define DAYS_H

#include "dv.h"

#include <stdio.h>

/* The calendar has them from now on; only that of the open chat may. */
void days_open(dv_calendar *m);
/* The month shown is asked for, a question at a time; 1 = paint it again. */
int days_step(const dv_calendar *m, FILE *stream);
/* What dv_calendar's `picture` is: size x size, or 0. */
const unsigned char *days_picture(dv_canvas *c, unsigned long day, int size);
void days_close(void);

#endif
