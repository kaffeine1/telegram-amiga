/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Voice messages, which are always Ogg Opus: read from memory into samples
 * and written from them, with libopus (third_party/opus) inside the program.
 * One channel of 16 bits, no system calls: the same on every machine. Only
 * the builds that link libopus have it.
 */

#ifndef TG_OPUS_H
#define TG_OPUS_H

typedef struct tg_opus_file tg_opus_file;

/* The most samples one read gives: 120 ms at 48 kHz. */
#define TG_OPUS_READ_MAX 5760

/* `data` stays the caller's, and must stay until the close. `rate`: 48000,
   24000, 16000, 12000 or 8000. 0 = it is not a file of these, or there is no
   memory. */
tg_opus_file *tg_opus_open(const unsigned char *data, unsigned long len,
                           long rate);
void tg_opus_close(tg_opus_file *f);
/* How many samples it has at that rate, 0 = unknown. */
unsigned long tg_opus_total(const tg_opus_file *f);
/* The next samples, room for TG_OPUS_READ_MAX of them: how many, 0 = the
   end. What cannot be decoded is left out. */
long tg_opus_read(tg_opus_file *f, short *pcm);
/* The next read begins at sample `at`, or at the end. Returns where. */
unsigned long tg_opus_seek(tg_opus_file *f, unsigned long at);

/* The other way: samples in, a file in memory out, as Telegram wants a
   voice message. 0 = no memory. */
typedef struct tg_opus_writer tg_opus_writer;
tg_opus_writer *tg_opus_begin(long rate);
/* 1 = taken; 0 = it failed, and there is nothing more to be had. */
int tg_opus_write(tg_opus_writer *w, const short *pcm, long count);
/* The whole file, the writer's own until it is freed; 0 = it failed. */
const unsigned char *tg_opus_end(tg_opus_writer *w, unsigned long *len);
void tg_opus_free(tg_opus_writer *w);

int tg_opus_self_test(void);

#endif
