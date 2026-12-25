/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The pages of the settings where the chat folders are made and changed.
 * Nothing goes to Telegram before "Save".
 */
#ifndef FOLDERS_H
#define FOLDERS_H

#include "settings.h"

/* The pages (settings.page). */
#define FOLDERS_LIST 3000
#define FOLDERS_EDIT 3001
#define FOLDERS_IN 3002  /* what is in the folder: kinds and chats */
#define FOLDERS_OUT 3003 /* what is left out of it */
#define FOLDERS_COLOR 3004 /* the colour of its tag */
#define FOLDERS_PAGES_LAST 3004

/* What a row does. */
#define FOLDERS_NEW 3010
#define FOLDERS_NAME 3011
#define FOLDERS_DELETE 3012
#define FOLDERS_TAGS 3013
#define FOLDERS_KIND 3020 /* + the bit */
#define FOLDERS_OF 3040   /* + which folder */
#define FOLDERS_CHAT 3100 /* + which chat of the folder's */
#define FOLDERS_SHADE 3480 /* + the colour and one, 0 = no tag */
#define FOLDERS_PICK 3500 /* + which of the list's */
#define FOLDERS_LAST 3999

/* What is left to the window after one of the calls below. */
#define FOLDERS_DONE 0
#define FOLDERS_PAGE 1   /* another page: from its top */
#define FOLDERS_ASK 2    /* ask[] first, then folders_delete */
#define FOLDERS_FORM 3   /* the name, in a form */
#define FOLDERS_CHANGED 4 /* the folders themselves: draw them again */

#define FOLDERS_TITLE 12 /* Telegram takes no more characters */

int folders_is_page(int page);
const char *folders_title(int page);
int folders_back(int page);
void folders_rows(settings *set, int page);
/* The row of a chat, one not known here too. */
dv_info_row *folders_chat_row(settings *set, const tg_gui_folder_chat *c,
                              int id);
int folders_do(settings *set, tg_gui_state *state, int id);
/* The k-th folder in the page, read from Telegram first; below 0 = a new
   one, the chat `with` in it (0 = nobody yet). 1 = it is there. */
int folders_begin(settings *set, tg_gui_state *state, int k,
                  unsigned long with);
/* Its name, as the form has it. */
const char *folders_name(void);
void folders_rename(const char *name);
/* Something was changed since it was read. */
int folders_changed(void);
/* The two buttons: of a page to choose they go back to the folder, with
   what was chosen or without it. */
int folders_save(settings *set, tg_gui_state *state);
int folders_cancel(settings *set);
int folders_delete(settings *set, tg_gui_state *state, int k);
/* The question of FOLDERS_ASK, for the k-th. */
void folders_ask_delete(settings *set, int k);
/* The one in the page, -1 = new. */
int folders_which(void);
/* What Telegram answered, in words; "" for 0. */
void folders_say(tg_gui_state *state, int rc, const char *why);

#endif
