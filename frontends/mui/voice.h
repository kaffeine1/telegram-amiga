/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A voice message heard in the window: decoded by the program itself
 * (tg_opus.h), a few seconds ahead, and given to ahi.device.
 */

#ifndef VOICE_H
#define VOICE_H

#define VOICE_OK 0
#define VOICE_NOT_READ 1
#define VOICE_NO_MEMORY 2
#define VOICE_NO_AHI 3

/* What was playing ends. */
int voice_play(const char *path, unsigned long message_id);
void voice_stop(void);
/* Stands still, or goes on from there. */
void voice_pause(int on);
/* How fast, of 100, this one and those after it. */
void voice_pace(int percent);
/* To there, in thousandths of it. */
void voice_seek(int at);
/* Call it a few times a second. 1 = it has just come to its end. */
int voice_step(void);

unsigned long voice_message(void); /* 0 = none */
int voice_paused(void);
int voice_at(void);                /* in thousandths */
unsigned long voice_seconds(void); /* how many were heard */

#endif
