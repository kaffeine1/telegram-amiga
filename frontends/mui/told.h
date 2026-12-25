/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The people Telegram told of a message: who read it, who reacted, who
 * voted for what; pages of the settings' box.
 */
#ifndef TOLD_H
#define TOLD_H

#include "settings.h"

/* The pages (settings.page). */
#define TOLD_READ 6000
#define TOLD_REACTED 6001
#define TOLD_VOTED 6002
#define TOLD_STORY 6003 /* who saw a story */

#define TOLD_WHO 6100 /* + which of them: a row to press */
#define TOLD_LAST 6999

int told_is_page(int page);
const char *told_title(int page);
/* poll: of TOLD_VOTED, whose answers these are. */
void told_begin(unsigned long poll_hi, unsigned long poll_lo);
void told_rows(settings *set, int page);

#endif
