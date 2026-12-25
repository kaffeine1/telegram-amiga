/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What was being written and waits aside, one text for each chat (and each
 * topic of a forum), with what it answers. In memory only: it is gone with
 * the program. No toolkit here.
 */

#ifndef ASIDE_H
#define ASIDE_H

#include "tg_gui.h"

#define ASIDE_NOTHING 0 /* there was nothing to do */
#define ASIDE_PUT 1     /* the composer is empty now */
#define ASIDE_BACK 2    /* the open chat's text is in it again */
#define ASIDE_SWAPPED 3 /* one waited while another was written */
#define ASIDE_FULL 4    /* no memory */

/* The composer's text goes aside, or the one that waits comes back. */
int aside_press(tg_gui_state *state);
/* How many wait. */
int aside_count(void);
void aside_free(void);

#endif
