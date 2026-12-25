/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The polls of the open chat as its bubbles show them, from what the
 * session holds. No toolkit here.
 */

#ifndef POLLS_H
#define POLLS_H

#include "dv.h"

/* The polls of the messages there are now; what was marked in one that
   takes several answers stays marked. */
void polls_look(const tg_gui_state *state, dv_polls *out);
/* A click on answer k: 1 = *mask is the vote to send, 0 = a mark turned, -1
   = the poll takes no vote. */
int polls_answer(dv_polls *polls, unsigned long id_hi, unsigned long id_lo,
                 int k, unsigned long *mask);

#endif
