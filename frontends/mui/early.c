/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A video played before all of it is here: see early.h. An MP4 cannot be
 * played without its index, the box "moov". It is often the last one: then
 * the end of the file is asked for first, and kept in memory until the index
 * is read.
 */

#include "early.h"

#include <stdlib.h>
#include <string.h>

#include "cine.h"
#include "tg_gui_session.h"

#define EARLY_BLOCK 131072UL
#define EARLY_BLOCKS 4 /* the pictures and the sound are read far apart */
#define EARLY_TAIL_MAX (4UL * 1024UL * 1024UL)
#define EARLY_NEAR (1024UL * 1024UL) /* so close, it comes by itself */
#define EARLY_BOXES 1000

static struct {
    unsigned long of; /* 0 = nothing */
    unsigned long size;
    unsigned long length; /* in ms, 0 = not known */
    film *f;
    int taken;
    int hopeless;     /* it is played when it is here */
    unsigned long at; /* the box looked at */
    int boxes;
    unsigned char *tail; /* the file from tail_at to its end */
    unsigned long tail_at;
    int asked;
    struct {
        unsigned char *p;
        unsigned long at;
        unsigned long len;
        unsigned long used; /* when, by `turn` */
    } block[EARLY_BLOCKS];
    unsigned long turn;
} early;

static void early_tail_free(void)
{
    if (early.tail != 0) {
        tg_gui_session_transfer_ahead(0UL, 0, 0UL);
        free(early.tail);
        early.tail = 0;
    }
}

void early_end(void)
{
    int k;

    if (!early.taken) {
        film_close(early.f);
    }
    early_tail_free();
    for (k = 0; k < EARLY_BLOCKS; ++k) {
        free(early.block[k].p);
    }
    memset(&early, 0, sizeof(early));
}

void early_wait(unsigned long message_id, unsigned long length)
{
    early_end();
    early.length = length;
    early.size = tg_gui_session_transfer_size();
    early.of = early.size != 0UL ? message_id : 0UL;
}

unsigned long early_of(void)
{
    return early.of;
}

/* The block that holds byte `at`, which is in the file: the disk is asked
   for much at a time, and not for each piece. */
static int early_block(unsigned long at)
{
    unsigned long from = at - at % EARLY_BLOCK;
    unsigned long here = tg_gui_session_transfer_landed();
    int k;
    int old = 0;

    for (k = 0; k < EARLY_BLOCKS; ++k) {
        if (early.block[k].p != 0 && early.block[k].at == from &&
            at - from < early.block[k].len) {
            break;
        }
        if (early.block[k].used < early.block[old].used) {
            old = k;
        }
    }
    if (k == EARLY_BLOCKS) {
        unsigned long len;

        if (at >= here) {
            return -1;
        }
        len = here - from < EARLY_BLOCK ? here - from : EARLY_BLOCK;
        k = old;
        early.block[k].len = 0UL;
        if (early.block[k].p == 0) {
            early.block[k].p = (unsigned char *)malloc((size_t)EARLY_BLOCK);
        }
        if (early.block[k].p == 0 ||
            !tg_gui_session_transfer_read(from, early.block[k].p, len)) {
            return -1;
        }
        early.block[k].at = from;
        early.block[k].len = len;
    }
    early.block[k].used = ++early.turn;
    return k;
}

static int early_read(void *of, unsigned long at, unsigned char *buf,
                      unsigned long len)
{
    (void)of;
    if (early.of == 0UL || at > early.size || len > early.size - at) {
        return 0;
    }
    if (early.tail != 0 && at >= early.tail_at &&
        tg_gui_session_transfer_ahead_is() == 1) {
        memcpy(buf, early.tail + (at - early.tail_at), (size_t)len);
        return 1;
    }
    while (len > 0UL) {
        int k = early_block(at);
        unsigned long skip = at % EARLY_BLOCK;
        unsigned long n;

        if (k < 0) {
            return 0;
        }
        n = early.block[k].len - skip;
        n = n > len ? len : n;
        memcpy(buf, early.block[k].p + skip, (size_t)n);
        at += n;
        buf += n;
        len -= n;
    }
    return 1;
}

/* The index may be from early.at on: the end of the file is asked for, when
   it is far and there is not too much of it. */
static void early_ask(unsigned long here)
{
    unsigned long len = early.size - early.at;

    if (early.asked || len > EARLY_TAIL_MAX ||
        early.at < here + EARLY_NEAR) {
        return;
    }
    early.asked = 1;
    early.tail = (unsigned char *)malloc((size_t)len);
    early.tail_at = early.at;
    if (early.tail != 0) {
        tg_gui_session_transfer_ahead(early.at, early.tail, len);
    }
}

static unsigned long early_u32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

/* From one box to the next, up to the index. 1 = all of it is here, 0 = not
   yet, -1 = there is none. */
static int early_index(void)
{
    unsigned long here = tg_gui_session_transfer_landed();

    for (; early.boxes < EARLY_BOXES; ++early.boxes) {
        unsigned char head[16];
        unsigned long left = early.size - early.at;
        unsigned long n;
        unsigned long skip = 8UL;

        if (left < 8UL) {
            return -1;
        }
        memset(head, 0, sizeof(head));
        if (!early_read(0, early.at, head, left < 16UL ? left : 16UL)) {
            early_ask(here);
            return 0;
        }
        n = early_u32(head);
        if (n == 1UL) {
            if (early_u32(head + 8) != 0UL) {
                return -1;
            }
            n = early_u32(head + 12);
            skip = 16UL;
        } else if (n == 0UL) {
            n = left;
        }
        if (n < skip || n > left) {
            return -1;
        }
        if (memcmp(head + 4, "moov", 4U) == 0) {
            return (early.tail != 0 &&
                    tg_gui_session_transfer_ahead_is() == 1) ||
                   (early.at < here && n <= here - early.at);
        }
        early.at += n;
    }
    return -1;
}

int early_step(void)
{
    unsigned long here = tg_gui_session_transfer_landed();

    if (early.of == 0UL || early.hopeless || here == 0UL) {
        return 0;
    }
    if (early.f == 0) {
        int rc = early_index();

        if (rc > 0) {
            early.f = film_open_early(early_read, 0, early.size);
            if (early.f != 0) {
                film_said(early.f, early.length);
            }
        }
        /* one in fragments has its first pictures behind the index */
        early.hopeless =
            rc < 0 || (rc > 0 && early.f == 0 &&
                       (early.tail != 0 || early.at + EARLY_NEAR < here));
        if (early.hopeless || early.f != 0) {
            early_tail_free();
        }
        if (early.f == 0) {
            return 0;
        }
    }
    film_here(early.f, here);
    if (early.taken || !cine_enough(early.f)) {
        return 0;
    }
    /* a decoder may want many pictures before it gives the first */
    return film_shows(early.f) || film_step(early.f, 0UL) > 0;
}

film *early_take(void)
{
    film *f = early.taken ? 0 : early.f;

    early.taken = early.f != 0;
    return f;
}

int early_taken(void)
{
    return early.taken;
}

int early_whole(const char *path)
{
    return early.taken && film_whole(early.f, path);
}
