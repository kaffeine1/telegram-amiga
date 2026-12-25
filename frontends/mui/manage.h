/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * "Manage group" and "Manage channel": the pages, in the box of the
 * settings, where a group's or channel's own settings are changed. What
 * has a Save under it goes to Telegram then, the rest at once.
 */
#ifndef MANAGE_H
#define MANAGE_H

#include "column.h"
#include "settings.h"

/* The pages (settings.page). */
#define MANAGE_MAIN 4000
#define MANAGE_RIGHTS 4001    /* what the members may do */
#define MANAGE_REACTIONS 4002
#define MANAGE_INVITES 4003
#define MANAGE_NEW_LINK 4004
#define MANAGE_REQUESTS 4005  /* who asks to come in */
#define MANAGE_ADMINS 4006
#define MANAGE_RESTRICTED 4007
#define MANAGE_REMOVED 4008
#define MANAGE_LIMITS 4009    /* what one member may send */
#define MANAGE_ADMIN 4010     /* what one admin may do */
#define MANAGE_TALK 4011      /* a channel's discussion group */
#define MANAGE_LOG 4012       /* the recent actions */
#define MANAGE_FILTERS 4013   /* which of them */
#define MANAGE_PICK 4014      /* a member to make an admin of, or restrict */
#define MANAGE_QR 4015        /* an invite link for a phone to read */
#define MANAGE_REVOKED 4016   /* links that work no more */
#define MANAGE_OTHER 4017     /* the links of another admin */
#define MANAGE_JOINED 4018    /* who came in with a link */
#define MANAGE_MEMBERS 4019   /* or a channel's subscribers */
#define MANAGE_PAGES 4019

/* What a row does. */
#define MANAGE_ABOUT 4020
#define MANAGE_PICTURE 4021
#define MANAGE_NAME 4022      /* the public link */
#define MANAGE_SIGN 4023
#define MANAGE_SIGN_PROFILE 4024
#define MANAGE_SLOW 4025
#define MANAGE_TTL 4026
#define MANAGE_ALLOW 4030     /* + TG_REACTIONS_ALLOW_... */
#define MANAGE_FOR 4035       /* how long a new link works, or the limits */
#define MANAGE_MOST 4036      /* how many may come in with it */
#define MANAGE_FIRST 4037     /* they ask first */
#define MANAGE_ALL_IN 4038
#define MANAGE_ALL_OUT 4039
#define MANAGE_TITLE 4040     /* an admin's */
#define MANAGE_FIND 4041      /* words in the recent actions */
#define MANAGE_OLDER 4042
#define MANAGE_NO_TALK 4043
#define MANAGE_SEEK 4044      /* a member, by name */
#define MANAGE_TOPICS 4046    /* the group has topics, or no more */
#define MANAGE_COPIED 4045    /* the link of MANAGE_QR */
#define MANAGE_REACTS 4047    /* how many reactions a post may have */
#define MANAGE_PAID 4048      /* and those paid with Stars */
#define MANAGE_TAG 4049       /* a member's */
#define MANAGE_GIVE 4051      /* the owner is another, from now on */
#define MANAGE_HISTORY 4052   /* what who comes in finds */
#define MANAGE_CLOSED 4053    /* nothing is saved or forwarded */
#define MANAGE_JOIN_SEND 4054 /* only members write */
#define MANAGE_APPROVE 4055   /* who comes in is approved first */
#define MANAGE_HIDE 4056      /* the members */
#define MANAGE_ANTISPAM 4057
#define MANAGE_LINK_NAME 4058
#define MANAGE_LINKS_GONE 4059 /* the revoked links, deleted */
#define MANAGE_UNTIL 4060     /* a date of one's own */
#define MANAGE_MANY 4061      /* a number of one's own */
#define MANAGE_ADDING 4062    /* people, from the contacts */
#define MANAGE_GROW 4063      /* a basic group is to be a supergroup */
#define MANAGE_NEW_TALK 4064  /* a new group for the discussion */
#define MANAGE_LIMIT_NEW 4065 /* someone to restrict, by name */
#define MANAGE_SWITCH 4100    /* + which, of a page of switches */
#define MANAGE_LINK 4200      /* + which invite link */
#define MANAGE_WHOSE 4240     /* + which admin's links */
#define MANAGE_GROUP 4300     /* + which group to discuss in */
#define MANAGE_PERSON 4400    /* + which of the page's */
#define MANAGE_EVENT 4600     /* + which of the recent actions */
/* from 4700: look.h */
#define MANAGE_LAST 4999

/* What is left to the window after one of the calls below. */
#define MANAGE_DONE 0
#define MANAGE_PAGE 1    /* another page: from its top */
#define MANAGE_READ 2    /* the same, to be read with manage_read */
#define MANAGE_CHOOSE 3  /* one of choice[], then manage_choose */
#define MANAGE_ASK 4     /* ask[] and answers[], then manage_yes */
#define MANAGE_FORM 5    /* one field, manage_form and manage_typed */
#define MANAGE_FORM_ABOUT 6 /* the name and the description */
#define MANAGE_FILE 7    /* a picture, then manage_picture */
#define MANAGE_COPY 8    /* manage_text() to the clipboard */
#define MANAGE_SECRET 9  /* the two-step password, then manage_give */
#define MANAGE_SHARE 10  /* manage_text() to a chat still to be chosen */
#define MANAGE_ADD 11    /* the contacts, to come into the open chat */
#define MANAGE_LEAVE 12  /* the page was opened alone, and is done */

int manage_is_page(int page);
/* 1 = the group got or lost its topics: its chat is to be opened again.
   Says so once. */
int manage_turned(void);
const char *manage_title(int page);
/* The page behind this one, 0 = none: the box closes. */
int manage_back(int page);
/* The switches of an admin's page: the rights `mine` lets this account give,
   on as in `now`; a new admin has them all but the last two, as in
   Telegram's own programs. */
void manage_admin_page(settings *set, unsigned long mine, unsigned long now,
                       int fresh, int channel, int forum);
/* The page of one person of the column's list, `listed` people the session
   still has: flag TG_GUI_MEMBER_PROMOTE or _RESTRICT. MANAGE_PAGE, or
   MANAGE_DONE and why not in state->status. The page behind it is 0. */
int manage_member(settings *set, tg_gui_state *state, unsigned long peer,
                  const column_peer *who, int listed, int flag);
/* 1 = that one is to be read again, as the session has other links or
   people by now. */
int manage_again(int page);
/* What the button under the page says; 0 = it has none. */
const char *manage_go(int page);
/* The group or channel at that cache index; the first page is to be read. */
void manage_begin(settings *set, unsigned long peer);
unsigned long manage_which(void);
/* The settings are there, of a supergroup (0), a basic group (1) or a
   channel (2): what the first read finds. */
void manage_known(int kind);
/* One request of those a page needs, step from 0: 1 = there is another,
   0 = that was the last, -1 = state->status says why not. */
int manage_read(tg_gui_state *state, int page, int step);
void manage_rows(settings *set, int page);
int manage_do(settings *set, tg_gui_state *state, int id);
int manage_choose(settings *set, tg_gui_state *state, int k);
/* Button `pick` of the question, from 1. */
int manage_yes(settings *set, tg_gui_state *state, int pick);
int manage_save(settings *set, tg_gui_state *state);
int manage_cancel(settings *set);
int manage_picture(tg_gui_state *state, const char *path);
/* The field to fill in: its label, what is in it, and its length. */
const char *manage_form(const char **label, const char **text, int *most);
/* What was typed there: when it is not good, state->status says why. */
int manage_typed(settings *set, tg_gui_state *state, const char *text);
const char *manage_text(void);
/* What MANAGE_GIVE is called for this group or channel, and done: 0 (then
   MANAGE_ADMINS is to be read), 1 the wrong password, else state->status
   or, with MANAGE_ASK to come, set->ask says why not. */
const char *manage_give_name(void);
int manage_give(settings *set, tg_gui_state *state, const char *password);
/* What Telegram said against it: 1 = set->ask has it in words. */
int manage_give_words(settings *set, const char *why);

#endif
