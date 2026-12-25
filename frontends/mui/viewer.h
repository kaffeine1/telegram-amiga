/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Which photo of the open chat is on the whole screen, its larger copy as
 * it arrives, and the ones before and after it. No toolkit here.
 */

#ifndef VIEWER_H
#define VIEWER_H

#include "dv.h"
#include "portraits.h"

typedef struct viewer {
    unsigned long id; /* its message */
    unsigned long photo_hi;
    unsigned long photo_lo;
    unsigned char *rgb;
    int whole;   /* the larger copy is here, or is not to be had */
    int refused; /* copies that could not be read */
    int saving;  /* to be kept once it is here */
    portraits *gallery; /* someone's pictures, no message's: `mi` is then
                           which of them. viewer_free frees it */
    int turn;    /* how many quarters to the left */
    dv_view look;
} viewer;

/* 1 = the message is a photo to look at. */
int viewer_takes(const tg_gui_message *m);
/* 1 = a video, whose picture it shows until it is played. */
int viewer_film(const tg_gui_message *m);
/* `own` is the name of who is signed in. */
void viewer_set(viewer *v, const tg_gui_state *state, int mi, const char *own);
/* Who sent message mi, and when. */
void viewer_who(const tg_gui_state *state, int mi, const char *own,
                char *name, unsigned long name_size, char *when);
/* The photo or video before (-1) or after (1) it: its message, or -1. */
int viewer_beside(const viewer *v, const tg_gui_state *state, int way);
/* What changed since: 1 = draw it again, 0 = nothing, -1 = the message is
   gone. */
int viewer_step(viewer *v, const tg_gui_state *state);
/* A quarter more, to the left. 1 = draw it again. */
int viewer_turn(viewer *v);
/* The file to keep: 1 = in path, 0 = still coming, -1 = not to be had. */
int viewer_file(const viewer *v, char *path, unsigned long size);
void viewer_free(viewer *v);

#endif
