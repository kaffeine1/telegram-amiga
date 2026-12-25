/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A stream of samples heard through AHI: see sound.h. The blocks are linked
 * one after the other, so what the window does in the meantime is not heard.
 */

#include "sound.h"
#include "pace.h"

#include <devices/ahi.h>
#include <dos/dos.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>

#include <string.h>

#define SOUND_QUEUE 16 /* blocks of a quarter of a second */

static struct {
    sound_pull pull;
    void *from;
    int volume; /* of 100 */
    int percent; /* its pace */
    pace *pace;  /* 0 = as it is */
    unsigned long rate;
    int channels;
    long block; /* samples */
    struct MsgPort *port;
    struct AHIRequest *io[SOUND_QUEUE];
    long len[SOUND_QUEUE]; /* the samples each block stands for */
    short *pcm;            /* the blocks, one after the other */
    int oldest;            /* of the ones with the device */
    int queued;
    int going;
    unsigned long base;    /* where the oldest block begins */
    unsigned long since_at; /* where it was when `since` was */
    struct DateStamp since;
} sound;

static long sound_ticks(void)
{
    struct DateStamp now;

    DateStamp(&now);
    return (now.ds_Days - sound.since.ds_Days) * 24L * 60L * 3000L +
           (now.ds_Minute - sound.since.ds_Minute) * 3000L + now.ds_Tick -
           sound.since.ds_Tick;
}

/* By the clock, within what the device has. */
unsigned long sound_now(void)
{
    unsigned long end = sound.base;
    unsigned long at;
    long ticks;
    int k;

    if (sound.queued == 0) {
        return sound.base;
    }
    for (k = 0; k < sound.queued; ++k) {
        end += (unsigned long)sound.len[(sound.oldest + k) % SOUND_QUEUE];
    }
    ticks = sound_ticks();
    at = sound.since_at +
         (ticks > 0L ? (unsigned long)ticks : 0UL) *
             (sound.rate / 50UL * (unsigned long)sound.percent / 100UL);
    return at < sound.base ? sound.base : at > end ? end : at;
}

/* Takes back what the device has, the last first: none of them starts. */
void sound_stand(unsigned long at)
{
    while (sound.queued > 0) {
        struct IORequest *io = (struct IORequest *)
            sound.io[(sound.oldest + --sound.queued) % SOUND_QUEUE];

        if (CheckIO(io) == 0) {
            AbortIO(io);
        }
        (void)WaitIO(io);
    }
    sound.oldest = 0;
    sound.going = 0;
    sound.base = at;
    if (sound.pace != 0) {
        pace_again(sound.pace);
    }
}

void sound_close(void)
{
    int k;

    sound_stand(0UL);
    if (sound.io[0] != 0) {
        if (sound.io[0]->ahir_Std.io_Device != 0) {
            CloseDevice((struct IORequest *)sound.io[0]);
        }
        DeleteIORequest((struct IORequest *)sound.io[0]);
    }
    for (k = 1; k < SOUND_QUEUE; ++k) {
        FreeVec(sound.io[k]); /* copies of the first */
    }
    if (sound.port != 0) {
        DeleteMsgPort(sound.port);
    }
    FreeVec(sound.pcm);
    pace_free(sound.pace);
    memset(&sound, 0, sizeof(sound));
}

void sound_volume(int percent)
{
    sound.volume = percent < 0 ? 0 : percent > 100 ? 100 : percent;
}

void sound_pace(int percent)
{
    if (sound.port == 0 || percent == sound.percent) {
        return;
    }
    pace_free(sound.pace);
    sound.pace = percent != 100
                     ? pace_new(sound.rate, sound.channels, percent)
                     : 0;
    sound.percent = sound.pace != 0 ? percent : 100;
}

static void sound_fill(void)
{
    while (sound.queued < SOUND_QUEUE) {
        int slot = (sound.oldest + sound.queued) % SOUND_QUEUE;
        struct AHIRequest *io = sound.io[slot];
        short *pcm = sound.pcm + (long)slot * sound.block * sound.channels;
        long n = sound.pace != 0
                     ? pace_pull(sound.pace, sound.pull, sound.from, pcm,
                                 sound.block)
                     : sound.pull(sound.from, pcm, sound.block);

        if (n <= 0L) {
            break;
        }
        sound.len[slot] = n * sound.percent / 100L;
        io->ahir_Std.io_Command = CMD_WRITE;
        io->ahir_Std.io_Data = (APTR)pcm;
        io->ahir_Std.io_Length = (ULONG)n * 2UL * (ULONG)sound.channels;
        io->ahir_Std.io_Offset = 0;
        io->ahir_Type = sound.channels == 2 ? AHIST_S16S : AHIST_M16S;
        io->ahir_Frequency = (ULONG)sound.rate;
        io->ahir_Volume = 0x10000 / 100 * sound.volume;
        io->ahir_Position = 0x8000;
        io->ahir_Link =
            sound.queued > 0
                ? sound.io[(slot + SOUND_QUEUE - 1) % SOUND_QUEUE]
                : 0;
        if (sound.queued == 0) { /* it starts now */
            sound.since_at = sound.base;
            DateStamp(&sound.since);
        }
        SendIO((struct IORequest *)io);
        ++sound.queued;
    }
}

static int sound_device(void)
{
    int k;

    sound.pcm = (short *)AllocVec((ULONG)(sound.block * SOUND_QUEUE) *
                                      (ULONG)sound.channels * sizeof(short),
                                  MEMF_PUBLIC);
    sound.port = CreateMsgPort();
    if (sound.pcm == 0 || sound.port == 0) {
        return SOUND_NO_MEMORY;
    }
    sound.io[0] = (struct AHIRequest *)CreateIORequest(
        sound.port, sizeof(struct AHIRequest));
    if (sound.io[0] == 0) {
        return SOUND_NO_MEMORY;
    }
    sound.io[0]->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT,
                   (struct IORequest *)sound.io[0], 0) != 0) {
        sound.io[0]->ahir_Std.io_Device = 0;
        return SOUND_NO_AHI;
    }
    for (k = 1; k < SOUND_QUEUE; ++k) {
        sound.io[k] = (struct AHIRequest *)AllocVec(
            sizeof(struct AHIRequest), MEMF_PUBLIC);
        if (sound.io[k] == 0) {
            return SOUND_NO_MEMORY;
        }
        CopyMem(sound.io[0], sound.io[k], sizeof(struct AHIRequest));
    }
    return SOUND_OK;
}

int sound_open(unsigned long rate, int channels, sound_pull pull, void *from)
{
    int rc;

    sound_close();
    sound.pull = pull;
    sound.from = from;
    sound.rate = rate;
    sound.volume = 100;
    sound.percent = 100;
    sound.channels = channels;
    sound.block = (long)(rate / 4UL);
    rc = sound_device();
    if (rc != SOUND_OK) {
        sound_close();
    }
    return rc;
}

void sound_go(unsigned long at)
{
    if (sound.port != 0) {
        sound_stand(at);
        sound.going = 1;
        sound_fill();
    }
}

int sound_step(void)
{
    if (!sound.going) {
        return 0;
    }
    while (sound.queued > 0 &&
           CheckIO((struct IORequest *)sound.io[sound.oldest]) != 0) {
        (void)WaitIO((struct IORequest *)sound.io[sound.oldest]);
        sound.base += (unsigned long)sound.len[sound.oldest];
        sound.oldest = (sound.oldest + 1) % SOUND_QUEUE;
        --sound.queued;
    }
    sound_fill();
    if (sound.queued == 0) {
        sound.going = 0;
        return 1;
    }
    return 0;
}
