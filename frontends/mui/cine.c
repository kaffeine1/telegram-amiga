/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The one video that plays alone: see cine.h.
 */

#include "cine.h"

#include <string.h>
#include <sys/time.h>

#include "sound.h"

#define CINE_AHEAD 2000UL /* milliseconds there must be before it goes on */
#define CINE_AHEAD_MAX 16000UL

static struct {
    unsigned long id;
    film *f;
    unsigned long rate; /* of its sound, 0 = silent */
    int heard;          /* its sound has not ended: it is the clock */
    int held;
    int ended;
    int dry;             /* it waits for more of its file */
    unsigned long ahead; /* what it waits for: longer each time */
    unsigned long at;    /* where it stands, or stood at `since` */
    unsigned long since;
} cine;

static int cine_loud = 100;

unsigned long cine_clock(void)
{
    struct timeval now;

    return gettimeofday(&now, 0) != 0
               ? 0UL
               : (unsigned long)now.tv_sec * 1000UL +
                     (unsigned long)now.tv_usec / 1000UL; /* it may wrap */
}

static unsigned long cine_ms(unsigned long samples)
{
    return samples / cine.rate * 1000UL +
           samples % cine.rate * 1000UL / cine.rate;
}

static unsigned long cine_samples(unsigned long ms)
{
    return ms / 1000UL * cine.rate + ms % 1000UL * cine.rate / 1000UL;
}

unsigned long cine_length(void)
{
    return cine.f != 0 ? film_length(cine.f) : 0UL;
}

unsigned long cine_now(void)
{
    unsigned long at = cine.at;

    if (cine.f == 0) {
        return 0UL;
    }
    if (!cine.held && !cine.dry) {
        at = cine.heard ? cine_ms(sound_now())
                        : at + (cine_clock() - cine.since);
    }
    return at > film_length(cine.f) ? film_length(cine.f) : at;
}

static long cine_pull(void *from, short *pcm, long most)
{
    (void)from;
    return film_sound_read(cine.f, pcm, most);
}

/* It stands at cine.at until there is more of it. */
static void cine_wait(void)
{
    cine.dry = 1;
    cine.heard = 0;
    if (cine.rate != 0UL) {
        sound_stand(cine_samples(cine.at));
    }
}

/* 1 = `ahead` of it after `at` is here, or all there is. */
static int cine_has(const film *f, unsigned long at, unsigned long ahead)
{
    unsigned long until = film_until(f);

    return !film_early(f) || until >= film_length(f) ||
           (until > at && until - at >= ahead);
}

int cine_enough(const film *f)
{
    return cine_has(f, 0UL, CINE_AHEAD);
}

/* Its sound and its clock from cine.at on. */
static void cine_go(void)
{
    if (!cine_has(cine.f, cine.at, cine.dry ? cine.ahead : 1UL)) {
        cine_wait();
        return;
    }
    cine.dry = 0;
    cine.since = cine_clock();
    cine.heard = 0;
    if (cine.rate != 0UL) {
        unsigned long at = film_sound_seek(cine.f, cine.at);

        cine.heard = 1;
        sound_go(cine_samples(at));
    }
}

int cine_open(const char *path, unsigned long message_id)
{
    cine_close();
    return cine_take(film_open(path), message_id);
}

int cine_take(film *f, unsigned long message_id)
{
    int channels = 0;

    cine_close();
    cine.f = f;
    if (cine.f == 0) {
        return 0;
    }
    cine.ahead = CINE_AHEAD;
    cine.id = message_id;
    (void)film_step(cine.f, 0UL);
    if (!film_shows(cine.f)) { /* a kind of picture that is not made here */
        cine_close();
        return 0;
    }
    if (!film_sound(cine.f, &cine.rate, &channels) ||
        sound_open(cine.rate, channels, cine_pull, 0) != SOUND_OK) {
        cine.rate = 0UL; /* seen, then, and not heard */
    } else {
        sound_volume(cine_loud);
    }
    cine_go();
    return 1;
}

void cine_close(void)
{
    if (cine.rate != 0UL) {
        sound_close();
    }
    film_close(cine.f);
    memset(&cine, 0, sizeof(cine));
}

unsigned long cine_message(void)
{
    return cine.id;
}

film *cine_film(void)
{
    return cine.f;
}

int cine_held(void)
{
    return cine.held;
}

int cine_waits(void)
{
    return cine.dry && !cine.held;
}

void cine_hold(int on)
{
    if (cine.f == 0 || on == cine.held) {
        return;
    }
    if (on) {
        cine.at = cine_now();
        cine.held = 1;
        if (cine.rate != 0UL) {
            sound_stand(cine_samples(cine.at));
        }
        return;
    }
    cine.held = 0;
    if (cine.ended) {
        cine_seek(0UL);
    } else {
        cine_go();
    }
}

int cine_volume(void)
{
    return cine.rate != 0UL ? cine_loud : -1;
}

void cine_volume_set(int percent)
{
    if (cine.rate == 0UL || percent == cine_loud) {
        return;
    }
    cine_loud = percent;
    sound_volume(percent);
    if (!cine.held && !cine.dry && cine.heard) {
        /* what is on its way had the old one */
        cine.at = cine_now();
        cine_go();
    }
}

void cine_seek(unsigned long at)
{
    if (cine.f == 0) {
        return;
    }
    at = at > film_length(cine.f) ? film_length(cine.f) : at;
    film_seek(cine.f, at);
    cine.at = at;
    cine.ended = 0;
    cine.dry = 0;
    if (!cine.held) {
        cine_go();
    }
}

/* What it needs has not come yet, or has. */
static void cine_supply(void)
{
    if (cine.dry) {
        if (cine_has(cine.f, cine.at, cine.ahead)) {
            cine_go();
        }
    } else if (!cine_has(cine.f, cine_now(), 1UL)) {
        cine.at = cine_now();
        cine.ahead = cine.ahead < CINE_AHEAD_MAX ? cine.ahead * 2UL
                                                 : cine.ahead;
        cine_wait();
    }
}

int cine_step(void)
{
    int rc;

    if (cine.f == 0) {
        return 0;
    }
    if (cine.heard && !cine.held && sound_step()) {
        cine.at = cine_ms(sound_now()); /* the clock takes over */
        cine.since = cine_clock();
        cine.heard = 0;
        if (film_sound_dry(cine.f)) {
            cine_wait(); /* it has not ended */
        }
    }
    if (!cine.held) {
        cine_supply();
    }
    rc = film_step(cine.f, cine_now());
    if (rc < 0 && !cine.held) {
        cine.at = film_length(cine.f);
        cine.held = 1;
        cine.ended = 1;
        if (cine.rate != 0UL) {
            sound_stand(cine_samples(cine.at));
        }
    }
    return rc > 0;
}
