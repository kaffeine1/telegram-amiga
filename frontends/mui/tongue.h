/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A whole chat in the reader's language, for a Premium account: whether its
 * messages are in another one, and Telegram's translations in their place.
 */
#ifndef AMIGRAM_MUI_TONGUE_H
#define AMIGRAM_MUI_TONGUE_H

#include "tg_gui.h"

#define TONGUE_NOT 0   /* nothing to offer */
#define TONGUE_OFFER 1 /* the strip offers it */
#define TONGUE_ON 2    /* and now the way back */

/* The language some words are in, "" = it cannot be told. */
const char *tongue_of(const char *text, unsigned long len);
/* The words of a message that would be translated: 1 = there are some. */
int tongue_words(const tg_gui_message *m, unsigned long *from,
                 unsigned long *to);

/* The languages whose messages are left as they are: number k of them, in
   its own words (UTF-8), 0 = there are no more. */
#define TONGUES 13
const char *tongue_name(int k);
const char *tongue_code(int k); /* "it" */
int tongue_left(int k);
void tongue_leave(int k, int on);
/* Their codes in a line, "it,de", and from one. */
void tongue_left_line(char *out, unsigned long size);
void tongue_left_read(const char *line);
/* 1 = the message is surely in one of them. */
int tongue_stays(const tg_gui_message *m);

/* 1 = most of the messages others wrote are not in `mine`, and may be
   translated. */
int tongue_foreign(const tg_gui_state *state, const char *mine);

int tongue_state(const tg_gui_state *state);
/* The open chat's strip: translate it, or as it was; or no strip. */
void tongue_press(const tg_gui_state *state);
void tongue_hide(const tg_gui_state *state);
/* A turn: 1 = something to redraw; *failed as
   tg_gui_session_translate_many's answer, its reason in `why`. */
int tongue_step(tg_gui_state *state, int *failed, char *why,
                unsigned long size);
/* A message whose words are not the ones that were sent. */
int tongue_changed(const tg_gui_message *m);
/* Its own words again: before it is edited, or the translation would take
   their place for everybody. */
void tongue_out(tg_gui_message *m);
/* Another account, or the end. */
void tongue_forget(void);

#endif
