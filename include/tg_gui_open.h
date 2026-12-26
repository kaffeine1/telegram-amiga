/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A file handed to the system: to the Workbench, as a double click on its
 * icon would, or to a program that plays it. For any window client on an
 * Amiga system.
 */

#ifndef TG_GUI_OPEN_H
#define TG_GUI_OPEN_H

#include "tg_gui.h"
#include "tg_gui_frontend.h"

/* Where "Support development..." leads. */
#define TG_GUI_SUPPORT_URL "https://www.patreon.com/c/kaffeine1"
#define TG_GUI_SUPPORT_KOFI_URL "https://ko-fi.com/kaffeine1"
#define TG_GUI_SUPPORT_GITHUB_URL "https://github.com/sponsors/kaffeine1"
#define TG_GUI_SOURCES_URL "https://github.com/kaffeine1/telegram-amiga"

/* Opens the file, or with `parent` its drawer. 1 = the Workbench took it,
   -1 = a Workbench too old to open things (3.0, 3.1), 0 = it refused. */
int tg_gui_open_workbench(const char *path, int parent);
/* Runs `player` on the file as a process of its own. 1 = it started. */
int tg_gui_open_player(const char *player, const char *path);

/* These leave the outcome in state->status. */
/* The file a download from here saved for that message of the open chat, or
   with `show` its drawer. One that is a program is run only after asking. */
void tg_gui_open_saved(tg_gui_state *state, unsigned long message_id,
                       int show, tg_gui_frontend_ui *ui);
#if defined(TG_GUI_DEVICES_APART)
/* The same of a file known by its path. */
void tg_gui_open_file(tg_gui_state *state, const char *path, int show,
                      tg_gui_frontend_ui *ui);
#endif
/* A video or a sound: to the media player of the settings, or to the
   Workbench. no_opus: it is a voice message the system cannot decode, and
   the line says so. */
void tg_gui_open_play(tg_gui_state *state, const char *path, int no_opus);

/* An address to the browser; to the clipboard when there is none to take
   it. */
void tg_gui_open_web(tg_gui_state *state, const char *url);
/* A chat, or a message of one, that the address names on Telegram: opened
   here. 1 = it is the open chat now, *message_id the message asked for (0 =
   none); 0 = not such an address, or Telegram did not find it. */
int tg_gui_open_tme(tg_gui_state *state, const char *url,
                    unsigned long *message_id, tg_gui_frontend_ui *ui);
/* A link that was clicked: one of the two above. 1 = the open chat is
   another one. */
int tg_gui_open_link(tg_gui_state *state, const char *url,
                     unsigned long *message_id, tg_gui_frontend_ui *ui);

/* Button `index` of the bot's message whose buttons were read last
   (tg_gui_session_keys) is pressed, and the bot's answer followed: words in
   the status or in a requester, a text to the clipboard, an address after a
   question, because the button does not say where it leads. 1 = the open
   chat is another one, as above. */
#if defined(TG_GUI_DEVICES_APART)
/* Asked first about the address of a button: 1 = it was seen to. */
extern int (*tg_gui_open_key_link)(const char *url);
/* The buttons only a front end can follow, TG_GUI_KEY_INLINE and on: 1 =
   seen to, 2 = and another chat is open. */
extern int (*tg_gui_open_key_more)(int what, const char *got);
/* The page of a bot's program (tg_gui_session_bot_page) in the browser,
   when the reader says yes: it will know who they are. */
void tg_gui_open_bot_page(tg_gui_state *state, int how, const char *url,
                          tg_gui_frontend_ui *ui);
#endif
int tg_gui_open_key(tg_gui_state *state, int index, unsigned long *message_id,
                    tg_gui_frontend_ui *ui);

/* 1 = that file can be read. */
int tg_gui_photo_file_here(const char *path);
/* A copy of the file, whole or not at all: what had that name stays until
   the new one is complete. 0 = done. */
int tg_gui_photo_copy(const char *source, const char *destination);
/* A photo's cached file kept in the download drawer, under a name nothing
   there has: `out` tells it. 1 = done. */
int tg_gui_photo_save(const char *source, unsigned long id_hi,
                      unsigned long id_lo, char *out, unsigned long size);

#endif
