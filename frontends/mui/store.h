/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The names of the pictures the program keeps on the disk, in photos/ and
 * avatars/: what the limit on their size may count and take away, and
 * whose they are.
 */

#ifndef STORE_H
#define STORE_H

#define STORE_NOT 0   /* not one of ours */
#define STORE_FACE 1  /* the picture of a person or a chat */
#define STORE_SMALL 2 /* a photo or a sticker as the chat shows it */
#define STORE_LARGE 3 /* a photo as the viewer shows it */
#define STORE_MOVES 4 /* a sticker or an emoji that moves */
#define STORE_FILM 5  /* a GIF, and it has no number */

int store_kind(const char *name, unsigned long *id_hi, unsigned long *id_lo);

#endif
