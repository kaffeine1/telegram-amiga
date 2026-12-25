/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Where the pictures of a video sticker are in its file: WebM, one track of
 * VP9 and, beside each picture, another that says what shows through.
 */

#ifndef WEBM_H
#define WEBM_H

#define WEBM_SIDE_MAX 1024 /* Telegram's have 512 at most */

typedef struct webm_piece {
    unsigned long at; /* in the file */
    unsigned long len;
    unsigned long alpha_at;
    unsigned long alpha_len; /* 0 = it has none */
    unsigned long due;       /* milliseconds */
} webm_piece;

typedef struct webm {
    int w;
    int h;
    unsigned long count;
    unsigned long length; /* milliseconds, all of them */
    webm_piece *piece;
} webm;

/* The whole file, `len` bytes in memory; it is not kept. 0 = it is not one
   that is played here, or there is no memory. */
webm *webm_open(const unsigned char *file, unsigned long len);
void webm_close(webm *film);
/* 0 = well. */
int webm_self_test(void);

#endif
