/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The ARexx port AMIGRAM, for any window client on an Amiga system: the
 * port itself and the commands that need no window. The window waits for
 * its signal, takes the commands with tg_gui_rexx_get, lets
 * tg_gui_rexx_common answer what it can and answers the others itself.
 */

#ifndef TG_GUI_REXX_H
#define TG_GUI_REXX_H

#include "tg_gui.h"

/* A command line: SEND carries a chat's name and a message. */
#define TG_GUI_REXX_ARG_MAX 1024
#if defined(TG_DIAG_FREEZE)
#define TG_GUI_DIAG_REXX_STALL 900
#define TG_GUI_DIAG_REXX_POPUP 901 /* DIAGPOPUP: the pop-up, with the last news */
#define TG_GUI_DIAG_REXX_CHIME 902 /* DIAGCHIME: the notification chime */
#endif

void tg_gui_rexx_open(void);
void tg_gui_rexx_close(void);
/* What to Wait for, 0 = the port is closed. */
unsigned long tg_gui_rexx_sigmask(void);
/* The next command (TG_GUI_REXX_*) and its argument, 0 = none waits. It is
   answered with one of the two below. */
struct Message *tg_gui_rexx_get(int *code, char *arg,
                                unsigned long arg_size);
void tg_gui_rexx_reply(struct Message *m, long rc);
/* 1 = answered here; *sent: a message went out, the window shows it. */
int tg_gui_rexx_common(tg_gui_state *state, struct Message *m, int code,
                       char *arg, int *sent);
/* SENDFILE starts a transfer and is answered when it ends: the window calls
   this for each upload that ended, with its result; 1 = it was this one. */
int tg_gui_rexx_file_ended(int rc);
/* Runs the user's script for new messages, when there is one. */
void tg_gui_rexx_news_script(const tg_gui_state *state);
/* The same for the scripts at start, when offline and when back online:
   called on every turn of the window, parked or not, it sees when one is
   due. */
void tg_gui_rexx_event_turn(const tg_gui_state *state);
/* ...and at quit, just before tg_gui_rexx_close, which waits for it. */
void tg_gui_rexx_quit_script(const tg_gui_state *state);

#endif
