/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The pictures a person, a group or a channel has had, for the viewer: read
 * a page at a time, the newest first. No toolkit here.
 */

#ifndef PORTRAITS_H
#define PORTRAITS_H

#include "dv.h"
#include "tg_gui_session.h"
#include "tg_mtproto_login.h"

#define PORTRAITS_PAGE 40
#define PORTRAITS_MAX 400

typedef struct portraits {
    unsigned long peer; /* its cache index */
    char name[TG_GUI_NAME_MAX];
    int at;             /* the one on show */
    int count;
    int ended;          /* there are no more to ask for */
    unsigned long total;
    tg_mtproto_portrait *of; /* room for a page after the last */
} portraits;

/* 0 = no memory. */
portraits *portraits_new(unsigned long peer, const char *name);
void portraits_free(portraits *p);
/* Room for a page more: where it goes, 0 = there is none. */
tg_mtproto_portrait *portraits_room(portraits *p);
/* n came there, -1 = no answer, of `total`: how many were new. */
int portraits_took(portraits *p, int n, unsigned long total);
/* Asks Telegram for the next page: how many were new, -1 = no answer. */
int portraits_read(portraits *p);
/* The one beside the one on show, -1 = there is none. */
int portraits_beside(const portraits *p, int way);
/* What the viewer says of the one on show. */
void portraits_look(const portraits *p, const tg_gui_state *state,
                    dv_view *look);

#endif
