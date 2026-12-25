/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The links of Telegram that are to no public name: an invitation to a
 * chat, whose card is a page of the settings' box, a message of a private
 * chat, and a set of stickers or emoji; and those to boost a chat. No
 * toolkit here.
 */
#ifndef INVITES_H
#define INVITES_H

#include "settings.h"

#define INVITES_PAGE 6605 /* settings.page: the card */

/* What a link is to. */
#define INVITES_NOT 0
#define INVITES_CHAT 1  /* `word`: the hash */
#define INVITES_SET 2   /* `word`: the set's name */
#define INVITES_EMOJI 3 /* the same, of custom emoji */
#define INVITES_POST 4  /* a chat's id, and a message or 0 */
#define INVITES_BOOST 5 /* to boost a chat: its name in `word`, or its id */
#define INVITES_WORD 72
typedef struct invites_link {
    int kind;
    char word[INVITES_WORD];
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long message;
} invites_link;
int invites_read(const char *url, invites_link *out);

/* What a private link leads to: 1 = its card is to be opened, 2 = the
   account is in that chat, which is open now, 0 = state->status says why
   neither. */
int invites_open(settings *set, tg_gui_state *state, const char *hash);
const char *invites_title(void);
void invites_rows(settings *set);
const char *invites_go(void); /* the button's words */
/* It was pressed: 1 = the chat is open, 2 = the admins were asked, 0 =
   state->status says why not. */
int invites_join(tg_gui_state *state);
/* For the preview. */
void invites_show(const tg_gui_invite *invite);

#endif
