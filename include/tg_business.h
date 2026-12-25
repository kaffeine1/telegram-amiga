/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Telegram Business: what an account with Premium tells who writes to it.
 * Only for the front ends with TG_GUI_DEVICES_APART. Texts are UTF-8.
 */

#ifndef TG_BUSINESS_H
#define TG_BUSINESS_H

#include "tg_mtproto_login.h"

#include <stdio.h>

#if defined(TG_GUI_DEVICES_APART)

#define TG_BUSINESS_TIMES 28 /* Telegram takes no more in a week */
#define TG_BUSINESS_WEEK (7U * 1440U)
#define TG_BUSINESS_USERS 100
#define TG_BUSINESS_TITLE 32 /* letters of an intro's title, */
#define TG_BUSINESS_ABOUT 70 /* and of what is under it */

typedef struct tg_business_hours {
    int there;    /* they are shown to the others */
    int open_now;
    int count;
    unsigned short open[TG_BUSINESS_TIMES][2]; /* from and to, minutes from
                                                  Monday, `to` maybe on the
                                                  Monday after */
    char zone[40]; /* "Europe/Rome", whose clock they are of */
} tg_business_hours;

typedef struct tg_business_place {
    int there;
    int point; /* it is on the map: millionths of a degree */
    long lat;
    long lon;
    char address[256];
} tg_business_place;

/* To whom a message goes by itself: `kinds` and `user`, or with
   TG_BUSINESS_EXCEPT all but those. */
#define TG_BUSINESS_OLD 1UL
#define TG_BUSINESS_NEW 2UL
#define TG_BUSINESS_CONTACTS 4UL
#define TG_BUSINESS_OTHERS 8UL
#define TG_BUSINESS_EXCEPT 32UL
typedef struct tg_business_who {
    unsigned long kinds;
    int count;
    unsigned long user[TG_BUSINESS_USERS][4]; /* id, access hash (0, 0 as
                                                 Telegram tells them) */
} tg_business_who;

/* The greeting, or what is answered while away. */
#define TG_BUSINESS_ALWAYS 0
#define TG_BUSINESS_CLOSED 1 /* outside the hours */
#define TG_BUSINESS_FROM_TO 2
typedef struct tg_business_auto {
    int there;
    unsigned long shortcut; /* the quick reply that is sent */
    tg_business_who who;
    unsigned long days; /* the greeting: after so many of silence */
    int offline;        /* away: only when not online */
    int when;           /* away: TG_BUSINESS_ALWAYS... */
    unsigned long from; /* Telegram's clock */
    unsigned long to;
} tg_business_auto;

/* What is seen in place of an empty chat with this account. */
typedef struct tg_business_intro {
    int there;
    char title[TG_BUSINESS_TITLE * 4 + 1];
    char text[TG_BUSINESS_ABOUT * 4 + 1];
    tg_mtproto_document_meta sticker;
} tg_business_intro;

typedef struct tg_business {
    tg_business_hours hours;
    tg_business_place place;
    tg_business_auto hello;
    tg_business_auto away;
    tg_business_intro intro;
} tg_business;

/* A time zone Telegram knows, and how far it is from UTC today. */
#define TG_BUSINESS_ZONES 500
typedef struct tg_business_zone {
    char id[40];
    char name[64];
    long offset; /* seconds east */
} tg_business_zone;

/* Messages kept under a name, to be sent with one click. Those of the
   greeting and of who is away are two of them, with names of their own. */
#define TG_BUSINESS_REPLIES 100
#define TG_BUSINESS_NAME 32     /* letters */
#define TG_BUSINESS_NOTES 20    /* messages under a name */
#define TG_BUSINESS_HELLO "hello"
#define TG_BUSINESS_AWAY "away"
typedef struct tg_business_reply {
    unsigned long id;
    unsigned long top; /* its first message */
    unsigned long count;
    char name[132];
    char text[120];    /* how that message starts */
} tg_business_reply;
/* A message of one of them, UTF-8; what is no text says what it is. */
typedef struct tg_business_note {
    unsigned long id;
    char text[1024];
} tg_business_note;

/* A link that opens a chat with this account. */
#define TG_BUSINESS_LINKS 100
#define TG_BUSINESS_LINK_NAME 32 /* letters */
typedef struct tg_business_link {
    char link[80]; /* "https://t.me/m/..." */
    char text[4100]; /* what is in the text field then */
    char name[132];
    unsigned long views;
    unsigned char styles[512]; /* the text's Vector<MessageEntity>, */
    unsigned long style_n;     /* so many bytes; good for `text` alone */
} tg_business_link;

/* All of it from users.userFull; 1 = read. */
int tg_mtproto_parse_business(unsigned long constructor,
                              const unsigned char *body,
                              unsigned long length, tg_business *out);

/* account.updateBusinessWorkHours and updateBusinessLocation: what is not
   `there` is taken away. */
tg_mtproto_tl_status tg_mtproto_build_business_hours(
    tg_mtproto_tl_writer *writer, const tg_business_hours *hours);
tg_mtproto_tl_status tg_mtproto_build_business_place(
    tg_mtproto_tl_writer *writer, const tg_business_place *place);
/* help.getTimezonesList, and its answer: how many zones, -1 = it is none. */
tg_mtproto_tl_status tg_mtproto_build_timezones(tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_timezones(unsigned long constructor,
                               const unsigned char *body,
                               unsigned long length, tg_business_zone *out,
                               int max);

/* account.updateBusinessGreetingMessage, or ...AwayMessage: the same. */
tg_mtproto_tl_status tg_mtproto_build_business_auto(
    tg_mtproto_tl_writer *writer, int away, const tg_business_auto *message);
/* account.updateBusinessIntro. */
tg_mtproto_tl_status tg_mtproto_build_business_intro(
    tg_mtproto_tl_writer *writer, const tg_business_intro *intro);
/* account.getBusinessChatLinks, and what comes: how many, -1 = it is none;
   out 0 = they are only counted. */
tg_mtproto_tl_status tg_mtproto_build_chat_links(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_chat_links(unsigned long constructor,
                                const unsigned char *body,
                                unsigned long length, tg_business_link *out,
                                int max);
/* account.createBusinessChatLink (its `link` is ""), or edit...; and
   account.deleteBusinessChatLink. */
tg_mtproto_tl_status tg_mtproto_build_chat_link(
    tg_mtproto_tl_writer *writer, const tg_business_link *link);
tg_mtproto_tl_status tg_mtproto_build_chat_link_gone(
    tg_mtproto_tl_writer *writer, const tg_business_link *link);
/* messages.getQuickReplies and its answer: how many, -1 = it is none. */
tg_mtproto_tl_status tg_mtproto_build_quick_replies(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_quick_replies(unsigned long constructor,
                                   const unsigned char *body,
                                   unsigned long length,
                                   tg_business_reply *out, int max);
/* messages.reorderQuickReplies, editQuickReplyShortcut and
   deleteQuickReplyShortcut. */
tg_mtproto_tl_status tg_mtproto_build_quick_order(
    tg_mtproto_tl_writer *writer, const tg_business_reply *replies,
    int count);
tg_mtproto_tl_status tg_mtproto_build_quick_rename(
    tg_mtproto_tl_writer *writer, unsigned long id, const char *name);
tg_mtproto_tl_status tg_mtproto_build_quick_delete(
    tg_mtproto_tl_writer *writer, unsigned long id);
/* messages.getQuickReplyMessages, all of them, and what there is in the
   answer (-1 = none is there); one of them taken out; one more, which also
   makes the name if there was none. */
tg_mtproto_tl_status tg_mtproto_build_quick_notes(
    tg_mtproto_tl_writer *writer, unsigned long id);
int tg_mtproto_parse_quick_notes(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long length, tg_business_note *out,
                                 int max);
tg_mtproto_tl_status tg_mtproto_build_quick_drop(
    tg_mtproto_tl_writer *writer, unsigned long id, unsigned long note);
tg_mtproto_tl_status tg_mtproto_build_quick_add(
    tg_mtproto_tl_writer *writer, const char *name, const char *text,
    unsigned long random_hi, unsigned long random_lo);
/* messages.sendQuickReplyMessages: all the notes to a chat; random has two
   words for each. */
tg_mtproto_tl_status tg_mtproto_build_quick_send(
    tg_mtproto_tl_writer *writer, const tg_mtproto_peer_cache_entry *peer,
    unsigned long id, const tg_business_note *notes, int count,
    const unsigned long *random);

/* The account's own, asked: 0 = read, -1 = no answer. Kept until it is
   asked again or changed; before that it is empty. */
int tg_gui_session_business_read(FILE *stream);
const tg_business *tg_gui_session_business(void);
/* One part of it changed. 0 = done, -1 = no answer, -2 = refused (why). */
int tg_gui_session_business_hours(const tg_business_hours *hours, char *why,
                                  unsigned long why_size, FILE *stream);
int tg_gui_session_business_place(const tg_business_place *place, char *why,
                                  unsigned long why_size, FILE *stream);
/* The greeting, or the answer of who is away. */
int tg_gui_session_business_auto(int away, const tg_business_auto *message,
                                 char *why, unsigned long why_size,
                                 FILE *stream);
int tg_gui_session_business_intro(const tg_business_intro *intro, char *why,
                                  unsigned long why_size, FILE *stream);
/* The links to a chat with this account, read: how many, -1 = no answer.
   One of them, 0 past the end; made or changed (link "" = a new one; its
   styles go with it as they are) and deleted, and the list read again. */
int tg_gui_session_chat_links(FILE *stream);
const tg_business_link *tg_gui_session_chat_link(int k);
int tg_gui_session_chat_link_save(const tg_business_link *link, char *why,
                                  unsigned long why_size, FILE *stream);
int tg_gui_session_chat_link_delete(int k, char *why, unsigned long why_size,
                                    FILE *stream);
/* For the tests: that one is the only one, 0 = none is there. */
void tg_gui_session_chat_link_sample(const tg_business_link *link);
/* A moment as tg_gui_session_display_time gives it, on Telegram's clock. */
unsigned long tg_gui_session_server_of(unsigned long display);
/* The quick replies, asked again when `again`, else if it was long ago: how
   many, -1 = no answer. And one of them, 0 past the end; that name's, -1. */
int tg_gui_session_quick_read(int again, FILE *stream);
const tg_business_reply *tg_gui_session_quick(int k);
int tg_gui_session_quick_find(const char *name);
/* For the tests, which have no session: so many are there, all empty. */
void tg_gui_session_quick_sample(int replies, int notes);
/* What is done with one of them, by its place in the list (names and texts
   are UTF-8): 0 = done, -1, -2 as above. The list is then read again. */
int tg_gui_session_quick_add(const char *name, const char *text, char *why,
                             unsigned long why_size, FILE *stream);
int tg_gui_session_quick_rename(int k, const char *name, char *why,
                                unsigned long why_size, FILE *stream);
int tg_gui_session_quick_delete(int k, char *why, unsigned long why_size,
                                FILE *stream);
int tg_gui_session_quick_move(int k, int by, char *why,
                              unsigned long why_size, FILE *stream);
/* Its messages, read: how many, -1 = no answer; one of them, taken out. */
int tg_gui_session_quick_notes(int k, FILE *stream);
const tg_business_note *tg_gui_session_quick_note(int n);
int tg_gui_session_quick_drop(int k, int n, char *why,
                              unsigned long why_size, FILE *stream);
/* All of them to the open chat. */
int tg_gui_session_quick_send(int k, char *why, unsigned long why_size,
                              FILE *stream);
/* The time zones, asked once in a session: their number, -1 = no answer. */
int tg_gui_session_zones(FILE *stream);
const tg_business_zone *tg_gui_session_zone(int k); /* 0 past the end */
/* Which of those asked has that id, -1 = none; and the one this machine
   seems to be in. */
int tg_gui_session_zone_find(const char *id);
int tg_gui_session_zone_here(void);

#endif
#endif
