/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The files asked for with a click: see files.h.
 */

#include "files.h"

#include "tg_gui_frontend.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int files_find(const files *f, unsigned long msg_id)
{
    int k;

    for (k = 0; k < f->count; ++k) {
        if (f->item[k].file.msg_id == msg_id &&
            tg_gui_session_file_here(&f->item[k].file)) {
            return k;
        }
    }
    return -1;
}

/* In the drawer of the pictures, whose size is kept in check. An FFS disk
   takes names of 30 characters; the last digit of its kind tells a person
   from a group. */
static void files_shown_name(const tg_gui_file_of *file, char *out)
{
    sprintf(out, "photos/tg%lx%02lx%08lx%lx.mp4", file->peer_kind & 15UL,
            file->peer_hi & 0xffffffffUL, file->peer_lo & 0xffffffffUL,
            file->msg_id & 0xffffffffUL);
}

int files_path(const tg_gui_message *m, char *out, unsigned long size)
{
    tg_gui_file_of file;
    char path[80];
    FILE *f;

    if (!m->has_document && !m->page_film) {
        return 0;
    }
    if (tg_gui_session_saved_path(m->id, out, size)) {
        return 1;
    }
    if (m->resend_kind != 2 || !tg_gui_session_file_of(m->id, &file)) {
        return 0;
    }
    files_shown_name(&file, path);
    f = fopen(path, "rb");
    if (f == 0) {
        return 0;
    }
    fclose(f);
    if (out != 0 && strlen(path) < size) {
        strcpy(out, path);
    }
    return 1;
}

static void files_out(files *f, int k)
{
    memmove(&f->item[k], &f->item[k + 1],
            (size_t)(f->count - k - 1) * sizeof(f->item[0]));
    --f->count;
}

void files_look(const files *f, const tg_gui_state *state, dv_files *out,
                int disk)
{
    int i;

    out->percent = f->total == 0UL        ? 0
                   : f->done >= f->total  ? 100
                   : f->done <= 42949672UL
                       ? (int)(f->done * 100UL / f->total)
                       : (int)(f->done / (f->total / 100UL));
    dv_send_size(out->done, f->done);
    for (i = 0; i < state->message_count; ++i) {
        const tg_gui_message *m = &state->messages[i];
        int k = m->has_document || m->page_film ? files_find(f, m->id) : -1;

        if (k >= 0) {
            out->state[i] =
                k == 0 && f->moving ? DV_FILE_MOVES : DV_FILE_WAITS;
        } else if (disk || out->state[i] == DV_FILE_MOVES ||
                   out->state[i] == DV_FILE_WAITS) {
            out->state[i] =
                files_path(m, 0, 0UL) ? DV_FILE_HERE : DV_FILE_THERE;
        }
    }
}

int files_state(const files *f, unsigned long msg_id, int was, int disk)
{
    int k = files_find(f, msg_id);

    if (k >= 0) {
        return k == 0 && f->moving ? DV_FILE_MOVES : DV_FILE_WAITS;
    }
    if (!disk && was != DV_FILE_MOVES && was != DV_FILE_WAITS) {
        return was;
    }
    return tg_gui_session_saved_path(msg_id, 0, 0UL) ? DV_FILE_HERE
                                                     : DV_FILE_THERE;
}

static int files_put(files *f, unsigned long msg_id, int play, int shown,
                     unsigned long most)
{
    tg_gui_file_of file;
    int k;

    if (f->count >= FILES_MAX || files_find(f, msg_id) >= 0 ||
        !tg_gui_session_file_of(msg_id, &file)) {
        return 0;
    }
    /* before those nobody asked for */
    for (k = f->count; !shown && k > (f->moving ? 1 : 0) &&
                       f->item[k - 1].shown; --k) {
        f->item[k] = f->item[k - 1];
    }
    f->item[k].file = file;
    f->item[k].play = play;
    f->item[k].shown = shown;
    f->item[k].most = most;
    ++f->count;
    return 1;
}

int files_add(files *f, unsigned long msg_id, int play)
{
    return files_put(f, msg_id, play, 0, 0UL);
}

int files_show(files *f, unsigned long msg_id)
{
    return files_put(f, msg_id, 0, 1, 0UL);
}

int files_bring(files *f, unsigned long msg_id, unsigned long most)
{
    return files_put(f, msg_id, 0, 1, most);
}

int files_asked(files *f, unsigned long msg_id)
{
    int k = files_find(f, msg_id);

    if (k < 0 || !f->item[k].shown || f->item[k].most == 0UL) {
        return 0;
    }
    f->item[k].shown = 0;
    f->item[k].play = 1;
    return 1;
}

void files_shown_out(files *f)
{
    int k;

    for (k = f->count - 1; k >= (f->moving ? 1 : 0); --k) {
        if (f->item[k].shown) {
            files_out(f, k);
        }
    }
}

int files_shown_moves(const files *f)
{
    return f->moving && f->count > 0 && f->item[0].shown;
}

int files_drop(files *f, unsigned long msg_id)
{
    int k = files_find(f, msg_id);

    if (k < 0) {
        return 0;
    }
    if (k == 0 && f->moving) {
        tg_gui_session_transfer_cancel();
    } else {
        files_out(f, k);
    }
    return 1;
}

void files_changed(files *f, unsigned long msg_id)
{
    tg_gui_file_of file;
    char path[80];

    (void)files_drop(f, msg_id);
    if (tg_gui_session_file_of(msg_id, &file)) {
        files_shown_name(&file, path);
        (void)remove(path);
    }
}

void files_mute(files *f, unsigned long msg_id)
{
    int k = files_find(f, msg_id);

    if (k >= 0) {
        f->item[k].play = 0;
    }
}

int files_next(files *f, tg_gui_state *state)
{
    int rc;

    if (f->count == 0 || f->moving || tg_gui_session_transfer_busy()) {
        return 0;
    }
    f->done = 0UL;
    f->total = 0UL;
    if (f->item[0].shown && f->item[0].most != 0UL) {
        rc = tg_gui_session_transfer_start_shown(&f->item[0].file, 0,
                                                 f->item[0].most, stdout);
    } else if (f->item[0].shown) {
        char path[80];

        files_shown_name(&f->item[0].file, path);
        (void)mkdir("photos", 0777); /* it is there already as a rule */
        rc = tg_gui_session_transfer_start_shown(
            &f->item[0].file, path, FILES_SHOWN_MAX, stdout);
    } else {
        rc = tg_gui_session_transfer_start_file(&f->item[0].file, stdout);
    }
    if (rc == 0) {
        f->moving = 1;
    } else if (f->item[0].shown) {
        files_out(f, 0); /* it waits for a click */
    } else {
        tg_gui_frontend_transfer_line(state, 1, rc,
                                      tg_gui_session_last_transfer_error());
        files_out(f, 0);
    }
    return 1;
}

int files_ended(files *f, tg_gui_state *state, int rc, const char *saved)
{
    /* only in its own chat: the next one may have a message of that number */
    int play = f->count > 0 && f->item[0].play && rc == 0 &&
               saved[0] != '\0' && tg_gui_session_file_here(&f->item[0].file);

    if (!files_shown_moves(f)) {
        tg_gui_frontend_transfer_line(state, 1, rc, saved);
    }
    if (f->moving && f->count > 0) {
        files_out(f, 0);
    }
    f->moving = 0;
    return play;
}
