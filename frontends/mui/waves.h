/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The sound waves of the voice messages, as Telegram sends them with each
 * one: a hundred steps or so from 0 to 31, five bits each. No toolkit here.
 */

#ifndef WAVES_H
#define WAVES_H

/* From now on the waves are kept as messages are read. */
void waves_begin(void);
void waves_end(void);
/* That message's wave as `count` bars from 0 to 31: 1 = it is known. */
int waves_bars(unsigned long message_id, unsigned char *bars, int count);

/* The other way, for a voice message made here: the loudest sample of each
   stretch of it, all of the same length. Returns the bytes of the wave. */
#define WAVES_BYTES 63
unsigned long waves_make(const unsigned short *peaks, int count,
                         unsigned char *bits);

int waves_self_test(void);

#endif
