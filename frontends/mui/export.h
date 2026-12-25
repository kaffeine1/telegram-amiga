/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A chat written to files: a book of pages to read, or JSON for programs,
 * and its photos and files beside it. One question or one file at a time;
 * the front end asks for the next step between its events.
 */

#ifndef EXPORT_H
#define EXPORT_H

#include "tg_gui_session.h"
#include "tg_mtproto_login.h"

#include <stdio.h>

#define EXPORT_PHOTOS 0
#define EXPORT_VIDEOS 1 /* GIFs and round ones too */
#define EXPORT_VOICE 2
#define EXPORT_FILES 3 /* all the others: music, stickers */
#define EXPORT_KINDS 4

typedef struct export_want {
    int media[EXPORT_KINDS];
    unsigned long most;  /* bytes of a file, 0 = none is too large */
    unsigned long since; /* Telegram's clock, 0 = from the first message */
    unsigned long until; /* the first moment out of it, 0 = to the last */
    int json;
} export_want;

/* ---- What is written ---- */

#define EXPORT_PATH 160
#define EXPORT_PAGE 1000 /* messages in a page to read */
#define EXPORT_PAGES 512 /* pages whose first message is remembered */
#define EXPORT_FILE_NAME 31

/* `file`: where a message's photo or file was saved, inside the drawer; ""
   = it has one that was left out, 0 = it has none. */
typedef struct export_book {
    FILE *f;
    int json;
    int bad; /* something could not be written */
    char drawer[EXPORT_PATH];
    tg_gui_export_chat chat;
    unsigned long count; /* messages written */
    int page;            /* from 1 */
    unsigned long first[EXPORT_PAGES]; /* their first message's number */
    unsigned long day; /* of the latest message */
} export_book;
/* The drawer is there already. 0 = opened. */
int export_book_open(export_book *b, const tg_gui_export_chat *chat,
                     const char *drawer, int json);
void export_book_message(export_book *b, const tg_mtproto_message_text *m,
                         const tg_gui_export_names *who, const char *file);
/* 0 = all of it was written. */
int export_book_close(export_book *b);

/* Which of EXPORT_... a message's media is, -1 = it has none. */
int export_media(const tg_mtproto_message_text *m);
/* "photos/photo_12.jpg", "files/12_Report.pdf": its place in the drawer, a
   name of 30 plain characters at the most. */
void export_file_name(const tg_mtproto_message_text *m, char *out,
                      unsigned long size);

/* ---- The work ---- */

#define EXPORT_IDLE 0
#define EXPORT_RUNS 1  /* ask again */
#define EXPORT_MOVES 2 /* a file is on its way: export_file_over is next */
#define EXPORT_DONE 3
#define EXPORT_FAILED 4 /* the drawer cannot be written in */
#define EXPORT_CUT 5    /* Telegram no longer answers: what was read stays */

/* A new drawer ChatExport_YYYY-MM-DD inside `in`. 0 = begun, 1 = it cannot
   be made there, 2 = no memory. */
int export_begin(const tg_gui_export_chat *chat, const export_want *want,
                 const char *in);
int export_on(void);
/* A page, some messages, or a file begun; `now` in seconds. */
int export_step(unsigned long now, FILE *stream);
int export_moves(void);
/* That transfer ended: rc 0 = saved. */
void export_file_over(int rc, const char *why);
/* It made room for something else: the same file, later. */
void export_file_again(void);
/* Its files closed as they are; also after the last step. 0 = all of them
   were written well. */
int export_end(void);
unsigned long export_count(void);
int export_percent(void);
const char *export_drawer(void);
/* How long Telegram asks to wait, 0 = it said something else. */
unsigned long export_flood(const char *why);

#endif
