/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The files asked for with a click: they come down one at a time, the
 * others wait their turn, whichever chat is open by then. No toolkit here.
 */

#ifndef FILES_H
#define FILES_H

#include "dv.h"
#include "tg_gui_session.h"

#define FILES_MAX 32

typedef struct files {
    struct {
        tg_gui_file_of file;
        int play; /* handed to the player once it is here */
        int shown; /* nobody asked for it, and it goes last: a GIF goes where
                      the pictures are kept, */
        unsigned long most; /* or 0 = such a GIF, else a file for the
                               drawer, of so many bytes at the most */
    } item[FILES_MAX];
    int count;
    int moving; /* the first one is coming down */
    unsigned long done;
    unsigned long total;
} files;

/* What the open chat's bubbles show; `disk`: which files are saved is
   looked up too. */
void files_look(const files *f, const tg_gui_state *state, dv_files *out,
                int disk);
/* The same for one message of the open chat, which need not be among those
   on show; `was` is what it was. */
int files_state(const files *f, unsigned long msg_id, int was, int disk);
/* 1 = it waits its turn now, 0 = no room, or it did already. */
int files_add(files *f, unsigned long msg_id, int play);
/* The same for a GIF in sight; `most` bytes of it at the most. */
int files_show(files *f, unsigned long msg_id);
#define FILES_SHOWN_MAX 4194304UL
/* The same for a file that comes by itself to the user's drawer. */
int files_bring(files *f, unsigned long msg_id, unsigned long most);
/* That one was asked for now, to be played: 1 = it was one of those. */
int files_asked(files *f, unsigned long msg_id);
/* Nothing is shown by itself any more, but for the one coming down. */
void files_shown_out(files *f);
/* The one coming down is one nobody asked for. */
int files_shown_moves(const files *f);
/* Where the file of message m of the open chat is: saved, or kept with the
   pictures. 0 = not here. */
int files_path(const tg_gui_message *m, char *out, unsigned long size);
/* Not wanted any more: 1 = it was one of these. The one coming down ends
   at the next step of the transfer. */
int files_drop(files *f, unsigned long msg_id);
/* The message of the open chat holds another file now: the one that came to
   be seen in the chat goes. */
void files_changed(files *f, unsigned long msg_id);
/* It is not played when it is here. */
void files_mute(files *f, unsigned long msg_id);
/* Starts the first one, when nothing is being moved. 1 = something is to be
   shown: it moves, or it is out and state->status says why. */
int files_next(files *f, tg_gui_state *state);
/* It ended with rc, saved there: state->status says how it went. 1 = it is
   to be played. */
int files_ended(files *f, tg_gui_state *state, int rc, const char *saved);

#endif
