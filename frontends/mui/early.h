/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A video that comes down and is played before all of it is here: when it
 * can begin, and what is read of it until then. One at a time; no toolkit
 * here.
 */

#ifndef EARLY_H
#define EARLY_H

#include "film.h"

/* The download that has just begun is the video of message `message_id`,
   `length` ms long by what the message says, 0 = it does not. */
void early_wait(unsigned long message_id, unsigned long length);
unsigned long early_of(void); /* 0 = none is waited for, or played */
/* Call it often while the download goes on. 1 = there is enough of it to
   begin, and nobody has taken it yet. */
int early_step(void);
/* It belongs to who plays it from here on, who calls early_end() before it
   is closed; 0 = there is none to take. */
film *early_take(void);
int early_taken(void);
/* The file is whole, and saved there: 1 = what was taken goes on with it. */
int early_whole(const char *path);
/* Nothing more is read, or waited for. */
void early_end(void);

#endif
