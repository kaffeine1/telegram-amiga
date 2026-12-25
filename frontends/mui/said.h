/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What a voice message says, written out by Telegram for a Premium account.
 * The words go into the message over its label, as a caption stands, so that
 * they are drawn, selected and copied as any others.
 */
#ifndef AMIGRAM_MUI_SAID_H
#define AMIGRAM_MUI_SAID_H

#include "tg_gui.h"

#define SAID_NOT 0   /* no button */
#define SAID_OFFER 1
#define SAID_COMES 2 /* asked for */
#define SAID_SHOWN 3

int said_state(const tg_gui_message *m);
/* The button of messages[mi]: 0 = done, else tg_gui_session_transcribe's
   answer with its reason in `why`, 4 = no words in it. */
int said_press(tg_gui_state *state, int mi, char *why, unsigned long size);
/* A quiet turn. *failed is as said_press's. 1 = something to redraw. */
int said_step(tg_gui_state *state, int *failed, char *why,
              unsigned long size);
/* The words out of a message, before it is edited. */
void said_out(tg_gui_message *m);
/* Words over a message's label, and away from there: 1 = done. */
int said_put(tg_gui_message *m, const char *words);
int said_take(tg_gui_message *m, const char *words);

#endif
