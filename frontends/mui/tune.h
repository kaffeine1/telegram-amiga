/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A song heard while its file is still arriving. The bytes are kept here;
 * libavcodec makes the samples, sound.c has them heard.
 */

#ifndef TUNE_H
#define TUNE_H

/* Message `message_id`'s file of `size` bytes begins to arrive; what is
   heard goes on until tune_ready says there is something to start on. */
int tune_wait(unsigned long message_id, unsigned long size);
void tune_put(unsigned long at, const unsigned char *bytes,
              unsigned long len);
/* Nothing more comes: the file is whole, or (0) it will not be. */
void tune_whole(int ok);
/* The song that arrives or is heard, 0 = none. */
unsigned long tune_of(void);

/* There is enough of it, and it is not heard yet. */
int tune_ready(void);
int tune_start(void); /* 1 = it is heard now */
/* A file that is here: 1 = it is heard. An Ogg Vorbis or a FLAC one, or
   (`mp3`) an MP3 one too; the others have players of their own. */
int tune_file(unsigned long message_id, const char *path, int mp3);
/* 1 = a file of those three. */
int tune_takes(const char *path);
/* How fast, of 100, this song and those after it. */
void tune_pace(int percent);
void tune_stop(void);

unsigned long tune_message(void); /* the one heard, 0 = none */
int tune_paused(void);
void tune_pause(int on);
void tune_seek(int at); /* of 1000 */
int tune_at(void);      /* of 1000 */
unsigned long tune_seconds(void);
/* Call it a few times a second. 1 = it has just come to its end. */
int tune_step(void);

#endif
