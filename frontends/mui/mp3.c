/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The frames of an MP3: see mp3.h. MPEG 1, 2 and 2.5, layer III.
 */

#include "mp3.h"

#include <stdlib.h>
#include <string.h>

/* The bits of a header that do not change from frame to frame: the sync,
   the version, the layer and the rate. */
#define MP3_SAME 0xfffe0c00UL
#define MP3_LOST_MAX 65536UL

static unsigned long mp3_word(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

static unsigned long mp3_rate(unsigned long h)
{
    static const unsigned long rates[3] = {44100UL, 48000UL, 32000UL};
    unsigned long version = (h >> 19) & 3UL; /* 3 = 1, 2 = 2, 0 = 2.5 */

    return rates[(h >> 10) & 3UL] >> (version == 3UL   ? 0
                                      : version == 2UL ? 1
                                                       : 2);
}

unsigned long mp3_frame_len(const unsigned char *p)
{
    static const unsigned short one[16] = {0,   32,  40,  48,  56,  64,
                                           80,  96,  112, 128, 160, 192,
                                           224, 256, 320, 0};
    static const unsigned short two[16] = {0,  8,  16, 24,  32,  40,  48,  56,
                                           64, 80, 96, 112, 128, 144, 160, 0};
    unsigned long h = mp3_word(p);
    unsigned long version = (h >> 19) & 3UL;
    unsigned long bits;

    if ((h >> 21) != 0x7ffUL || version == 1UL || ((h >> 17) & 3UL) != 1UL ||
        ((h >> 10) & 3UL) == 3UL) {
        return 0UL;
    }
    bits = version == 3UL ? one[(h >> 12) & 15UL] : two[(h >> 12) & 15UL];
    if (bits == 0UL) {
        return 0UL; /* a free one has no length of its own */
    }
    return (version == 3UL ? 144000UL : 72000UL) * bits / mp3_rate(h) +
           ((h >> 9) & 1UL);
}

/* The first frame often holds no music but the numbers of the file: how
   many frames follow is one of them, 0 when it does not say. */
static int mp3_is_numbers(const unsigned char *p, unsigned long len,
                          unsigned long *frames)
{
    unsigned long k;

    for (k = 4UL; k + 4UL <= len && k <= 36UL; ++k) {
        int other = memcmp(p + k, "VBRI", 4U) == 0;

        if (other || memcmp(p + k, "Xing", 4U) == 0 ||
            memcmp(p + k, "Info", 4U) == 0) {
            unsigned long at = k + (other ? 14UL : 8UL);

            *frames = at + 4UL <= len && (other || (p[k + 7UL] & 1U) != 0U)
                          ? mp3_word(p + at)
                          : 0UL;
            return 1;
        }
    }
    return 0;
}

static int mp3_add(mp3_index *x, unsigned long at)
{
    if (x->count == x->room) {
        unsigned long room = x->room != 0UL ? x->room * 2UL : 4096UL;
        unsigned long *more = (unsigned long *)realloc(
            x->place, (size_t)room * sizeof(*more));

        if (more == 0) {
            x->bad = 1;
            return 0;
        }
        x->place = more;
        x->room = room;
    }
    x->place[x->count++] = at;
    return 1;
}

void mp3_more(mp3_index *x, const unsigned char *data, unsigned long len,
              int all)
{
    while (!x->tag_done && !x->bad) { /* there may be more than one */
        const unsigned char *p = data + x->at;

        if (len < x->at || len - x->at < 10UL) {
            x->bad = all;
            return;
        }
        if (memcmp(p, "ID3", 3U) != 0) {
            x->tag_done = 1;
            break;
        }
        x->at += 10UL + ((unsigned long)(p[6] & 0x7fU) << 21) +
                 ((unsigned long)(p[7] & 0x7fU) << 14) +
                 ((unsigned long)(p[8] & 0x7fU) << 7) +
                 (unsigned long)(p[9] & 0x7fU) +
                 ((p[5] & 0x10U) != 0U ? 10UL : 0UL);
    }
    while (!x->bad && x->at < len && len - x->at >= 4UL) {
        const unsigned char *p = data + x->at;
        unsigned long n = mp3_frame_len(p);
        unsigned long h = mp3_word(p);

        if (n != 0UL && x->rate != 0UL && (h & MP3_SAME) != x->kind) {
            n = 0UL;
        }
        if (n != 0UL && len - x->at < n + (x->rate == 0UL && !all ? 4UL
                                                                  : 0UL)) {
            return; /* it is not whole yet */
        }
        if (n != 0UL && x->rate == 0UL && len - x->at >= n + 4UL &&
            (mp3_frame_len(p + n) == 0UL ||
             (mp3_word(p + n) & MP3_SAME) != (h & MP3_SAME))) {
            n = 0UL; /* it only looked like the first one */
        }
        if (n == 0UL) {
            ++x->at;
            x->bad = x->rate == 0UL && ++x->lost > MP3_LOST_MAX;
            continue;
        }
        if (x->rate == 0UL) {
            x->rate = mp3_rate(h);
            x->kind = h & MP3_SAME;
            x->samples = ((h >> 19) & 3UL) == 3UL ? 1152 : 576;
            x->channels = ((h >> 6) & 3UL) == 3UL ? 1 : 2;
            if (mp3_is_numbers(p, n, &x->told)) {
                x->at += n;
                continue;
            }
        }
        if (!mp3_add(x, x->at)) {
            return;
        }
        x->at += n;
    }
    if (all && x->rate == 0UL) {
        x->bad = 1;
    }
}

void mp3_free(mp3_index *x)
{
    free(x->place);
    memset(x, 0, sizeof(*x));
}
