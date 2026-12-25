/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The log: the last things the program has done, on a page of the settings.
 */

#ifndef TRAIL_H
#define TRAIL_H

#include "settings.h"

/* The page (settings.page) and its rows. */
#define TRAIL_PAGE 7200
#define TRAIL_AGAIN 7201 /* what has come since */
#define TRAIL_COPY 7202  /* all of it, for the clipboard */
#define TRAIL_LAST 7202

/* From now on it is kept. */
void trail_begin(void);
void trail_add(const char *line);
/* All of it, the oldest first. */
const char *trail_text(void);
const char *trail_title(void);
void trail_rows(settings *set);

#endif
