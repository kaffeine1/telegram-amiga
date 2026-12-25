/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A voice message heard in the window: see voice.h. libopus makes the
 * samples, sound.c has them heard.
 */

#include "voice.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sound.h"
#include "tg_opus.h"

#define VOICE_RATE 48000UL
#define VOICE_FILE_MAX (32UL * 1024UL * 1024UL)

static int voice_percent = 100; /* its pace */

static struct {
    unsigned long id; /* 0 = nothing */
    unsigned char *file;
    tg_opus_file *of;
    short rest[TG_OPUS_READ_MAX]; /* decoded, for the next block */
    long rest_at;
    long rest_n;
    int ends; /* everything is decoded */
    int paused;
} voice;

void voice_stop(void)
{
    if (voice.id != 0UL) {
        sound_close();
    }
    tg_opus_close(voice.of);
    free(voice.file);
    memset(&voice, 0, sizeof(voice));
}

static long voice_pull(void *from, short *pcm, long most)
{
    long n = 0L;

    (void)from;
    while (n < most && !voice.ends) {
        long k = voice.rest_n - voice.rest_at;

        if (k == 0L) {
            voice.rest_at = 0L;
            voice.rest_n = tg_opus_read(voice.of, voice.rest);
            voice.ends = voice.rest_n == 0L;
            continue;
        }
        k = k > most - n ? most - n : k;
        memcpy(pcm + n, voice.rest + voice.rest_at, (size_t)k * 2U);
        voice.rest_at += k;
        n += k;
    }
    return n;
}

static int voice_load(const char *path, unsigned long *len)
{
    FILE *f = fopen(path, "rb");
    long n = -1L;
    int rc = VOICE_NOT_READ;

    if (f == 0) {
        return rc;
    }
    if (fseek(f, 0L, SEEK_END) == 0) {
        n = ftell(f);
    }
    if (n > 0L && (unsigned long)n <= VOICE_FILE_MAX &&
        fseek(f, 0L, SEEK_SET) == 0) {
        voice.file = (unsigned char *)malloc((size_t)n);
        rc = voice.file == 0 ? VOICE_NO_MEMORY
             : fread(voice.file, 1U, (size_t)n, f) == (size_t)n
                 ? VOICE_OK
                 : VOICE_NOT_READ;
    }
    fclose(f);
    *len = (unsigned long)n;
    return rc;
}

int voice_play(const char *path, unsigned long message_id)
{
    unsigned long len = 0UL;
    int rc;

    voice_stop();
    rc = voice_load(path, &len);
    if (rc == VOICE_OK) {
        voice.of = tg_opus_open(voice.file, len, (long)VOICE_RATE);
        rc = voice.of == 0 ? VOICE_NOT_READ : VOICE_OK;
    }
    if (rc == VOICE_OK) {
        rc = sound_open(VOICE_RATE, 1, voice_pull, 0);
        rc = rc == SOUND_OK          ? VOICE_OK
             : rc == SOUND_NO_MEMORY ? VOICE_NO_MEMORY
                                     : VOICE_NO_AHI;
    }
    if (rc != VOICE_OK) {
        voice_stop();
        return rc;
    }
    voice.id = message_id;
    sound_pace(voice_percent);
    sound_go(0UL);
    return VOICE_OK;
}

static void voice_go(unsigned long at)
{
    sound_stand(at);
    at = tg_opus_seek(voice.of, at);
    voice.rest_at = 0L;
    voice.rest_n = 0L;
    voice.ends = 0;
    if (voice.paused) {
        sound_stand(at);
    } else {
        sound_go(at);
    }
}

void voice_pause(int on)
{
    if (voice.id != 0UL && on != voice.paused) {
        unsigned long at = sound_now();

        voice.paused = on;
        voice_go(at);
    }
}

void voice_pace(int percent)
{
    voice_percent = percent;
    if (voice.id != 0UL) {
        unsigned long at = sound_now();

        sound_stand(at);
        sound_pace(percent);
        voice_go(at);
    }
}

void voice_seek(int at)
{
    if (voice.id != 0UL) {
        voice_go(tg_opus_total(voice.of) / 1000UL * (unsigned long)at);
    }
}

int voice_step(void)
{
    if (voice.id == 0UL || voice.paused || !sound_step()) {
        return 0;
    }
    voice_stop();
    return 1;
}

unsigned long voice_message(void)
{
    return voice.id;
}

int voice_paused(void)
{
    return voice.paused;
}

int voice_at(void)
{
    unsigned long total = voice.id != 0UL ? tg_opus_total(voice.of) : 0UL;
    unsigned long at;

    if (total == 0UL) {
        return 0;
    }
    at = sound_now() / (total / 1000UL + 1UL);
    return at > 1000UL ? 1000 : (int)at;
}

unsigned long voice_seconds(void)
{
    return voice.id != 0UL ? sound_now() / VOICE_RATE : 0UL;
}
