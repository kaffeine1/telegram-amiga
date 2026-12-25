/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The keyboard shortcuts of the window: which keys do what, their file, and
 * the page of the settings that changes them. No toolkit here.
 */
#ifndef KEYS_H
#define KEYS_H

#include "settings.h"

/* What a shortcut does, in the page's order. */
#define KEYS_NONE 0
#define KEYS_HELP 1 /* this page */
#define KEYS_FIND 2 /* in this chat */
#define KEYS_FIND_ALL 3
#define KEYS_CONTACTS 4
#define KEYS_SAVED 5
#define KEYS_ARCHIVE 6
#define KEYS_NEXT 7 /* chat */
#define KEYS_PREV 8
#define KEYS_FOLDER_NEXT 9
#define KEYS_FOLDER_PREV 10
#define KEYS_MENU 11 /* the chat's */
#define KEYS_OLDER 12 /* the message to answer */
#define KEYS_NEWER 13
#define KEYS_FILE 14
#define KEYS_VOICE 15
#define KEYS_ASIDE 16 /* what is being written, away and back */
#define KEYS_SETTINGS 17
#define KEYS_LOCK 18
#define KEYS_ICONIFY 19
#define KEYS_QUIT 20
#define KEYS_FIRST 21
#define KEYS_LAST_CHAT 22
#define KEYS_READ 23 /* these have no keys until one gives them some */
#define KEYS_PUT 24  /* the open chat, into the archive or out of it */
#define KEYS_WAITING 25 /* the scheduled messages */
#define KEYS_QUIET 26   /* send what is written, without sound */
#define KEYS_LATER 27
#define KEYS_COUNT 28
#define KEYS_FOLDER 100 /* + 0 to 7: a folder, or a pinned chat; not one
                           to change */

/* A press: the keys held, and a small letter, a digit, a sign or one of
   these. */
#define KEYS_CTRL 1
#define KEYS_ALT 2
#define KEYS_SHIFT 4
#define KEYS_UP 1
#define KEYS_DOWN 2
#define KEYS_LEFT 3
#define KEYS_RIGHT 4
#define KEYS_TAB 5
#define KEYS_HOME 6
#define KEYS_END 7
#define KEYS_PGUP 8
#define KEYS_PGDOWN 9
#define KEYS_F 10 /* + 1 to 10 */

/* The page (settings.page) and its rows. */
#define KEYS_PAGE 7100
#define KEYS_ROW 7110 /* + the action */
#define KEYS_DEFAULTS 7190
#define KEYS_PRESSED 7191 /* keys_offer had one */
#define KEYS_LAST 7199

void keys_load(const char *path);
int keys_action(int mods, int key);
/* What an action is called and its keys, for the bubble over its button. */
void keys_tip(int action, char *out, unsigned long size);
const char *keys_title(void);
void keys_rows(settings *set);
void keys_do(settings *set, tg_gui_state *state, int id);
/* A row waits for its keys: they come here first, then keys_do does what
   KEYS_PRESSED says. key 0 = none for it, -1 = as it was. */
int keys_waiting(void);
void keys_offer(int mods, int key);
void keys_leave(void);

#endif
