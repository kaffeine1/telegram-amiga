/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The pages of Telegram Business in the settings: what an account with
 * Premium shows and sends to who writes to it.
 */

#ifndef BUSINESS_H
#define BUSINESS_H

#include "settings.h"

/* The pages (settings.page). */
#define BUSINESS_MAIN 7930
#define BUSINESS_HOURS 7931
#define BUSINESS_DAY 7932   /* one of the days, its times */
#define BUSINESS_ZONES 7933
#define BUSINESS_PLACE 7934
#define BUSINESS_REPLIES 7935 /* replies.h: all the quick replies, */
#define BUSINESS_REPLY 7936   /* and one of them */
#define BUSINESS_HELLO 7937   /* autos.h: the greeting, */
#define BUSINESS_AWAY 7938    /* what is answered while away, */
#define BUSINESS_WHO 7939     /* and the chats of either */
#define BUSINESS_LINKS 7940   /* links.h: the links to a chat, */
#define BUSINESS_LINK 7941    /* one of them, */
#define BUSINESS_INTRO 7942   /* and what is read before the first message */
#define BUSINESS_PAGES_LAST 7949

/* What is left to the window after one of the calls below. */
#define BUSINESS_DONE 0
#define BUSINESS_PAGE 1   /* another page: from its top */
#define BUSINESS_READ 2   /* the same, and business_read first */
#define BUSINESS_BACK 3   /* the page before, where it was */
#define BUSINESS_FORM 4   /* the fields of business_form */
#define BUSINESS_FIND 5   /* a place, for business_placed */
#define BUSINESS_ASK 6    /* ask[] and answers[], then business_yes */
#define BUSINESS_DATE 7   /* the calendar, for business_dated */
#define BUSINESS_COPY 8   /* business_copied goes to the clipboard */

int business_is_page(int page);
const char *business_title(int page);
/* The page before it, 0 = the first of the settings. */
int business_back(int page);
/* What the page needs of Telegram: 0, or -1 = no answer. */
int business_read(int page);
void business_rows(settings *set, int page);
/* A row was pressed: its ids are the page's own. */
int business_do(settings *set, tg_gui_state *state, int id);
/* The moment that BUSINESS_DATE asks for, by the clock on the screen, what
   it is, and the one that was chosen. */
unsigned long business_date(const char **title);
void business_dated(unsigned long when);
const char *business_copied(void);
/* The question was answered with its first button. */
int business_yes(settings *set, tg_gui_state *state);

/* The pages that are saved as a whole: what their button says, 0 = the page
   has none; whether leaving `page` would lose something; and the two
   buttons, the second one also when it is left. */
const char *business_go(int page);
int business_changed(int page);
int business_save(settings *set, tg_gui_state *state);
void business_cancel(void);

/* A box with fields: what they are for, and what is in them. */
#define BUSINESS_FIELDS 2
typedef struct business_box {
    const char *title;
    const char *note; /* 0 = none */
    const char *go;
    int count;
    const char *label[BUSINESS_FIELDS];
    const char *text[BUSINESS_FIELDS];
    int most[BUSINESS_FIELDS]; /* letters */
} business_box;
const business_box *business_form(void);
/* What was written: 0 = taken, else what is wrong with it. The page may be
   another one afterwards. */
const char *business_typed(settings *set, tg_gui_state *state,
                           const char *const *text);
/* The point on the map, millionths of a degree, and what is there (UTF-8,
   "" = not known): the address, unless there is one. */
void business_placed(long lat, long lon, const char *name);

/* ---- For the files that have some of these pages ---- */

/* A text under the rows, which says what they are for. */
void business_note(settings *set, const char *text);
/* One of a few that exclude each other. */
void business_pick(settings *set, int id, const char *text, int on);
/* A line that leads to a page, and what is set there. */
void business_door(settings *set, int id, int icon, const char *text,
                   const char *value);
/* The box of business_form, empty. */
business_box *business_box_new(void);
/* What was typed as UTF-8; and a text in UTF-8 cut to so many letters. */
void business_utf8(char *out, unsigned long size, const char *typed);
void business_letters(char *out, unsigned long size, const char *text,
                      int most);

#endif
