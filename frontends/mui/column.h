/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the third column says of the open chat: read from Telegram a piece
 * at a time, kept, and laid out as the rows dv_info.c draws. No toolkit
 * here.
 */

#ifndef COLUMN_H
#define COLUMN_H

#include "dv.h"
#include "gifts.h"
#include "tg_gui_session.h"

/* What is in it: the chat's page, or a list opened from there. */
#define COLUMN_PAGE 0
/* 1 to 8: the messages of a kind (tg_gui_session_search_messages_kind) */
#define COLUMN_PHOTOS 1 /* the session's kinds */
#define COLUMN_VIDEOS 2
#define COLUMN_FILES 3
#define COLUMN_LINKS 4
#define COLUMN_VOICE 5
#define COLUMN_SONGS 6
#define COLUMN_PINS 7
#define COLUMN_GIFS 8
#define COLUMN_COMMON 9 /* the groups in common */
#define COLUMN_SIMILAR 10 /* the bots like this one */
#define COLUMN_STORIES 11 /* those left on the page */
#define COLUMN_MEMBERS 12 /* the group's people, alone */
#define COLUMN_QR 13      /* the link to them, as a code */
#define COLUMN_GIFTS 14   /* the gifts they show */
#define COLUMN_MUSIC 15   /* the music on their page */
#define COLUMN_ORIGIN 20 /* + which of the chats messages were saved from */

/* What a row does (dv_info_row.id). */
#define COLUMN_DO_NAME 1 /* the username or the link, to the clipboard */
#define COLUMN_DO_PHONE 2
#define COLUMN_DO_MUTE 3
#define COLUMN_DO_BLOCK 4
#define COLUMN_DO_LEAVE 5
#define COLUMN_DO_MORE 6
#define COLUMN_DO_ADD 7 /* more members */
#define COLUMN_DO_ME 8  /* this account's own row: its tag */
#define COLUMN_DO_FACE 9 /* the picture on the page, on the whole screen */
#define COLUMN_DO_VIEW 10     /* + the list to open */
#define COLUMN_DO_CHANNEL 90  /* a person's own: it opens */
#define COLUMN_DO_NOTE 91     /* what is noted of them, to change it */
#define COLUMN_DO_ALSO 92     /* their other names, to the clipboard */
#define COLUMN_DO_PLACE 93    /* where their shop is, on a map */
#define COLUMN_DO_URL 94      /* the whole link, there too */
#define COLUMN_DO_PERSON 100  /* + which: a member or a common group */
#define COLUMN_DO_HIT 1000    /* + which message */

typedef struct column_peer {
    char name[TG_GUI_NAME_MAX];
    char role[32]; /* or the tag, for who has one */
    char tag[32];
    int rank;   /* the role: 1 the owner, 2 staff, 0 another or none */
    char seen[TG_GUI_NAME_MAX]; /* "online", "last seen at 14:05" */
    int online;
    unsigned long order; /* who was here last comes first */
    int at;     /* its row in the session's list, */
    unsigned long from; /* which began at that one of them all */
    char initials[TG_GUI_INITIALS_MAX];
    int color;
    unsigned long id_hi;
    unsigned long id_lo;
} column_peer;

/* Row k of a list, by its name as Telegram has it; not whose it is. */
void column_named(column_peer *p, const char *name, int k);
/* This account in the members just read, for a row nothing is done with. 0 =
   it is not one of them. */
int column_self(column_peer *p);
/* What role[] of a member of the list just read is, and in its place the
   tag, where they have one. */
void column_tagged(column_peer *p);

/* A group's people are read as far as this. */
#define COLUMN_PEOPLE 512 /* below COLUMN_DO_HIT */

/* So many messages are forwarded or deleted at once. */
#define COLUMN_PICKS 100

typedef struct column {
    unsigned long peer; /* the open chat's cache index, 0 = none */
    int view;
    int has_page;       /* 0 not asked yet, 1 read, -1 not to be had */
    int wanted;         /* its page is needed though it does not show */
    int has_counts;
    int has_members;
    int has_mute;
    int senders;        /* as whom one may write there: how many, -1 none */
    int has_zones;      /* asked, for the times of a shop */
    int has_own;        /* Saved Messages: this account's shop, in .page */
    tg_gui_page page;
    unsigned long counts[TG_GUI_KINDS];
    column_peer people[COLUMN_PEOPLE]; /* members, or common groups */
    int people_count;
    int members_kept;   /* people[] are the members */
    int members_end;    /* all of them */
    unsigned long members_next; /* else the ones from here on */
    int near;           /* the last rows are on show: to be gone on with */
    int seeking;        /* there is a field for words to look for */
    char words[TG_GUI_SEARCH_MAX]; /* the list is of what has them */
    int has_me;         /* and this account is one, not in people[] */
    column_peer me;
    int has_origins;    /* Saved Messages: people[] are where from */
    int has_similar;    /* a bot: how many there are like it */
    int similar;
    int has_stories;    /* those left on the page: */
    struct tales_person *kept; /* the first ones, given back with the chat */
    unsigned long stories;     /* and how many there are */
    int has_gifts;      /* a channel: asked for */
    gifts shown;        /* the gifts and the music there are */
    int muted;
    tg_gui_chat hits[TG_GUI_MAX_CHATS];
    int hit_count;
    dv_info_shot shots[TG_GUI_MAX_CHATS]; /* their pictures, by hit */
    unsigned char file[TG_GUI_MAX_CHATS]; /* where their files are, by hit:
                                             DV_FILE_*, the caller's */
    int file_percent;   /* of the one coming down, */
    char file_done[24]; /* and "1.2 MB" of it */
    unsigned long heard; /* the message being heard, 0 = none */
    unsigned long picks[COLUMN_PICKS]; /* the messages chosen, oldest first */
    int pick_count;
    int more;           /* the last of them leads to older ones */
    char status[TG_GUI_NAME_MAX]; /* "128 members, 14 online" */
    char link[64];
    dv_info info;
} column;

/* The list on show is of files, whose places `file` says. */
int column_has_files(const column *c);
/* "https://t.me/name", "" when there is no public name. */
void column_url(const column *c, char out[64]);
/* Another chat is open (or the same again): nothing is known of it. */
void column_forget(column *c, unsigned long peer);
/* Saved Messages: what this account's own page says of its shop, once
   tg_gui_session_business has it. */
void column_own(column *c);
/* Reads the next piece missing, one request to Telegram; `shown`: the
   column is there, else only what the chat's header wants is read. 1 =
   something new came. */
int column_step(column *c, tg_gui_state *state, int shown);
/* Opens a list, or the page again. 0 = done, else no answer. */
int column_open_view(column *c, tg_gui_state *state, int view);
int column_more(column *c, tg_gui_state *state);
/* 1 = words can be looked for in the list on show; and the list of what
   has them, "" = all of it again. 0 = done, else no answer. */
int column_seeks(const column *c);
/* What a file's tile says, and its colour. */
void column_suffix(dv_info_row *row, const char *name);
/* Hit k is chosen, or is not any more. */
void column_pick(column *c, int k);
/* Those chosen were deleted: they leave the list. */
void column_picks_gone(column *c);
int column_seek(column *c, tg_gui_state *state, const char *words);
/* Opens the chat of person or group k. 0 = done. */
int column_open_peer(column *c, tg_gui_state *state, int k);
/* The row that member k has in the session's list, read again when another
   list has taken its place: -1 = gone, or no answer. */
int column_member(column *c, int k);
/* The rows for what there is now. */
void column_rows(column *c, const tg_gui_state *state);
const char *column_title(const column *c);
/* The icon that goes with it, the one of the line that led here; -1 = none. */
int column_title_icon(const column *c);
/* The pictures of kept[] in shots[]: after it has changed. */
void column_stories_shots(column *c);
/* A search of messages ran for someone else: the column's own cannot be
   gone on with (the session keeps one). */
void column_search_taken(column *c);
/* Of a message of the Files list, "words [File: name (size)]": its name and
   its size, the text cut at their ends. 0 = it does not say. */
int column_file(char *text, const char **name, const char **size);
/* Of a message of the Links list, what its preview is titled ("[Link: site -
   title]", else the site) and the address, both cut out into `title` and
   `url`. 0 = there is no address. */
int column_link(const char *text, char *title, char *url,
                unsigned long size);
/* `text` without the dots at its end, as a menu's or a console's has. */
void column_plain(char *out, unsigned long size, const char *text);
/* "8906248 people" as "8,906,248 people", as long as it fits in `size`. */
void column_grouped(char *text, unsigned long size);
/* What stands between the thousands: a comma, unless told otherwise. */
extern char column_comma;

#endif
