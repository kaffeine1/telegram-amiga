/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A stream of samples heard through AHI, whatever they come from: a voice
 * message or the sound of a video, one at a time.
 */

#ifndef SOUND_H
#define SOUND_H

#define SOUND_OK 0
#define SOUND_NO_MEMORY 2
#define SOUND_NO_AHI 3

/* Fills pcm (16 bits, the channels side by side) with up to n samples of
   each channel; how many, 0 = there are no more. */
typedef long (*sound_pull)(void *from, short *pcm, long n);

/* The device, for up to four seconds ahead; nothing is heard yet. */
int sound_open(unsigned long rate, int channels, sound_pull pull, void *from);
void sound_close(void);
/* Heard from now on, and what `pull` gives first is sample `at`. */
void sound_go(unsigned long at);
/* How loud, of 100, for what goes out from now on; all of it at first. */
void sound_volume(int percent);
/* How fast, of 100, and as high as it is: heard so from the next sound_go
   on. 100 at first; the samples are still counted as `pull` gives them. */
void sound_pace(int percent);
/* Silence; it stands at sample `at`. */
void sound_stand(unsigned long at);
/* Call it a few times a second. 1 = it has just come to its end. */
int sound_step(void);
/* The sample being heard. */
unsigned long sound_now(void);

#endif
