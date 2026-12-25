/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A voice message recorded with ahi.device, from the input its preferences
 * name for unit 0. A process of its own reads it, since nothing may be lost
 * while the window is busy; the window encodes what came.
 */

#ifndef REC_H
#define REC_H

#include "waves.h"

#define REC_OK 0
#define REC_NO_MEMORY 1
#define REC_NO_AHI 2 /* there is none, or it does not record */
#define REC_NOT_WRITTEN 3
#define REC_SHORT 4 /* less than a second: nothing to send */

int rec_begin(void);
/* Call it a few times a second: REC_OK while it goes on. */
int rec_step(void);
int rec_on(void);
/* What is said meanwhile is not in it. */
void rec_pause(int on);
int rec_paused(void);
unsigned long rec_tenths(void); /* how long it is by now */
int rec_level(void);            /* how loud it is, from 0 to 100 */
/* It is over: into that file, and its wave. Not REC_OK = it is lost. */
int rec_end(const char *path, unsigned char *wave, unsigned long *wave_len);
void rec_drop(void);

#endif
