/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The pace of what is heard: see pace.h.
 */

#include "pace.h"

#include <stdlib.h>
#include <string.h>

#define PACE_HOP 30L  /* thousandths of a second: what each piece adds, */
#define PACE_LAP 10L  /* what of it lies over the one before, */
#define PACE_SEEK 24L /* and how far its best place is looked for */
#define PACE_COARSE 4L /* first by so many samples */

struct pace {
    int channels;
    long hop; /* samples of a channel, all of these */
    long lap;
    long seek;
    long step; /* of the source, for each hop */
    short *in; /* the source, from where the next piece belongs */
    long have;
    long room;
    int ends;    /* the source has no more */
    short *tail; /* how the piece before would go on */
    int tailed;
    short *out; /* a piece, not all taken yet */
    long out_at;
    long out_n;
};

void pace_free(pace *p)
{
    if (p != 0) {
        free(p->in);
        free(p->tail);
        free(p->out);
        free(p);
    }
}

void pace_again(pace *p)
{
    p->have = 0L;
    p->ends = 0;
    p->tailed = 0;
    p->out_at = 0L;
    p->out_n = 0L;
}

static short *pace_room(long samples, int channels)
{
    return (short *)malloc((size_t)samples * (size_t)channels *
                           sizeof(short));
}

pace *pace_new(unsigned long rate, int channels, int percent)
{
    pace *p = (pace *)calloc(1U, sizeof(*p));
    long r = (long)rate;

    if (p == 0) {
        return 0;
    }
    percent = percent < PACE_LEAST ? PACE_LEAST
              : percent > PACE_MOST ? PACE_MOST : percent;
    p->channels = channels;
    p->hop = r * PACE_HOP / 1000L;
    p->lap = r * PACE_LAP / 1000L;
    p->seek = r * PACE_SEEK / 1000L;
    p->step = p->hop * (long)percent / 100L;
    p->room = p->seek + p->hop + p->lap;
    p->room = p->room < p->step ? p->step : p->room;
    p->in = pace_room(p->room, channels);
    p->tail = pace_room(p->lap, channels);
    p->out = pace_room(p->hop, channels);
    if (p->in == 0 || p->tail == 0 || p->out == 0 || p->lap < 8L) {
        pace_free(p);
        return 0;
    }
    return p;
}

/* How well the source goes on from the tail at `at`, looking at one sample
   in `by`. */
static double pace_like(const pace *p, long at, long by)
{
    const short *a = p->tail;
    const short *b = p->in + at * p->channels;
    long jump = by * p->channels;
    long end = p->lap * p->channels;
    double both = 0.0;
    double size = 1.0;
    long k;

    for (k = 0L; k < end; k += jump) {
        double v = (double)b[k];

        both += (double)a[k] * v;
        size += v * v;
        if (p->channels == 2) {
            v = (double)b[k + 1L];
            both += (double)a[k + 1L] * v;
            size += v * v;
        }
    }
    return both > 0.0 ? both * both / size : -both * both / size;
}

static long pace_place(const pace *p)
{
    double most = pace_like(p, 0L, PACE_COARSE);
    long best = 0L;
    long from;
    long to;
    long k;

    for (k = PACE_COARSE; k <= p->seek; k += PACE_COARSE) {
        double v = pace_like(p, k, PACE_COARSE);

        if (v > most) {
            most = v;
            best = k;
        }
    }
    from = best > PACE_COARSE ? best - PACE_COARSE + 1L : 0L;
    to = best + PACE_COARSE - 1L;
    to = to > p->seek ? p->seek : to;
    most = pace_like(p, best, 1L);
    for (k = from; k <= to; ++k) {
        double v = pace_like(p, k, 1L);

        if (v > most) {
            most = v;
            best = k;
        }
    }
    return best;
}

/* The next piece. 0 = there is none. */
static int pace_piece(pace *p, sound_pull pull, void *from)
{
    int ch = p->channels;
    const short *in;
    long at;
    long n;
    long lap;
    long rest;
    long k;
    int c;

    while (!p->ends && p->have < p->room) {
        n = pull(from, p->in + p->have * ch, p->room - p->have);
        p->ends = n <= 0L;
        p->have += n > 0L ? n : 0L;
    }
    if (p->have <= 0L) {
        return 0;
    }
    at = p->tailed && p->have >= p->room ? pace_place(p) : 0L;
    in = p->in + at * ch;
    n = p->have - at < p->hop ? p->have - at : p->hop;
    memcpy(p->out, in, (size_t)n * (size_t)ch * sizeof(short));
    lap = n < p->lap ? n : p->lap;
    for (k = 0L; k < lap && p->tailed; ++k) {
        for (c = 0; c < ch; ++c) {
            long i = k * ch + c;

            p->out[i] = (short)(((long)p->tail[i] * (lap - k) +
                                 (long)in[i] * k) / lap);
        }
    }
    rest = p->have - at - n;
    rest = rest > p->lap ? p->lap : rest;
    memset(p->tail, 0, (size_t)p->lap * (size_t)ch * sizeof(short));
    memcpy(p->tail, in + n * ch, (size_t)rest * (size_t)ch * sizeof(short));
    p->tailed = 1;
    p->out_at = 0L;
    p->out_n = n;
    k = p->have < p->step ? p->have : p->step;
    p->have -= k;
    memmove(p->in, p->in + k * ch,
            (size_t)p->have * (size_t)ch * sizeof(short));
    return 1;
}

long pace_pull(pace *p, sound_pull pull, void *from, short *pcm, long n)
{
    long done = 0L;

    while (done < n) {
        long k = p->out_n - p->out_at;

        if (k == 0L) {
            if (!pace_piece(p, pull, from)) {
                break;
            }
            continue;
        }
        k = k > n - done ? n - done : k;
        memcpy(pcm + done * p->channels, p->out + p->out_at * p->channels,
               (size_t)k * (size_t)p->channels * sizeof(short));
        p->out_at += k;
        done += k;
    }
    return done;
}
