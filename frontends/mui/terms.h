/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the account agrees with everybody else about, kept by Telegram: who
 * may write, when a message was read, what stays in the archive. Rows of
 * the pages of account.h.
 */

#ifndef TERMS_H
#define TERMS_H

#include "settings.h"

#define TERMS_WRITE 7601 /* who may write to the account */
#define TERMS_READ 7602  /* when it read something is not told */
#define TERMS_NEW 7603   /* chats of strangers go to the archive, muted */
#define TERMS_KEEP 7604  /* chats stay there though they are not muted, */
#define TERMS_KEEP_FOLDERS 7605 /* or only those of the folders */
#define TERMS_JOINED 7606   /* a contact who is new here is told */
#define TERMS_SESSIONS 7607 /* a session not used goes after that long */
#define TERMS_ADULT 7608    /* 18+ content is shown */
#define TERMS_LAST 7699

/* A request of those the page of the privacy needs, step from 0 to below
   TERMS_STEPS; 0, or -1 = no answer. */
#define TERMS_STEPS 3
int terms_read(int step);
/* What it reads: the settings (0 = not read), and whether Telegram offers
   TERMS_NEW (-1 = not known). */
struct tg_mtproto_global_privacy;
void terms_take(const struct tg_mtproto_global_privacy *all, int may);
/* The notice of a new contact: asked, 0 or -1; its row. */
int terms_joined_read(void);
int terms_joined_known(void);
void terms_joined_row(settings *set);
/* The seconds of "1" to "365" days, 0 = it is no such number. */
unsigned long terms_days_typed(const char *text);
/* Under the devices. */
void terms_session_rows(settings *set);
/* On that page: after the keys, and further down. */
void terms_key_rows(settings *set);
void terms_archive_rows(settings *set);
/* 18+ content, `adult` as TG_MTPROTO_SETTING_ADULT has it: no row when
   Telegram does not let it be changed. */
void terms_adult_row(settings *set, long adult);
/* 1 = that row is one of these. */
int terms_is(int id);
int terms_do(settings *set, tg_gui_state *state, int id);
/* Choice k of set->id. */
void terms_choose(settings *set, tg_gui_state *state, int k);

#endif
