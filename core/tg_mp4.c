/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The parts of an MP4 file (ISO/IEC 14496-12, -14 and -15): see tg_mp4.h.
 * Every number comes from the file and is not to be trusted: a box never
 * reaches past the one it is in, and a sample never past the file.
 */

#include "tg_mp4.h"

#include <stdlib.h>
#include <string.h>

#define MP4_MOOV_MAX (32UL * 1024UL * 1024UL)
#define MP4_TRIES_MAX 16 /* tracks looked into */
#define MP4_SAMPLES_MAX 1000000UL
#define MP4_DEEP 8 /* boxes inside boxes */
#define MP4_MOOF_MAX (4UL * 1024UL * 1024UL)
#define MP4_SIDX_MAX (256UL * 1024UL)

typedef struct mp4_box {
    const unsigned char *p;
    unsigned long len;
} mp4_box;

typedef struct mp4_trak {
    mp4_box stsd, stts, ctts, stsc, stsz, stco, co64, stss, elst;
    unsigned long handler;
    unsigned long scale;
    unsigned long id;
    int turn;
} mp4_trak;

static unsigned long mp4_u32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

static unsigned long mp4_u16(const unsigned char *p)
{
    return ((unsigned long)p[0] << 8) | (unsigned long)p[1];
}

#define MP4_NAME(a, b, c, d)                                                \
    (((unsigned long)(a) << 24) | ((unsigned long)(b) << 16) |              \
     ((unsigned long)(c) << 8) | (unsigned long)(d))

/* The box at the beginning of `in`, which is made shorter by it. 0 = there
   is none any more. */
static int mp4_next(mp4_box *in, unsigned long *name, mp4_box *box)
{
    unsigned long size;
    unsigned long head = 8UL;

    if (in->len < 8UL) {
        return 0;
    }
    size = mp4_u32(in->p);
    *name = mp4_u32(in->p + 4);
    if (size == 1UL) {
        if (in->len < 16UL || mp4_u32(in->p + 8) != 0UL) {
            return 0;
        }
        size = mp4_u32(in->p + 12);
        head = 16UL;
    } else if (size == 0UL) {
        size = in->len; /* up to the end */
    }
    if (size < head || size > in->len) {
        return 0;
    }
    box->p = in->p + head;
    box->len = size - head;
    in->p += size;
    in->len -= size;
    return 1;
}

/* a * b / c, no more than 32 bits; the product may have 64. */
static unsigned long mp4_scale(unsigned long a, unsigned long b,
                               unsigned long c)
{
    double v = c != 0UL ? (double)a * (double)b / (double)c : 0.0;

    return v >= 4294967295.0 ? 0xffffffffUL : (unsigned long)v;
}

/* The matrix of a track, 3 x 3, turns it by a quarter or two. */
static int mp4_turn(const unsigned char *p)
{
    unsigned long a = mp4_u32(p);
    unsigned long b = mp4_u32(p + 4);

    if (a == 0UL && b != 0UL) {
        return (b & 0x80000000UL) != 0UL ? 270 : 90;
    }
    return (a & 0x80000000UL) != 0UL ? 180 : 0;
}

static void mp4_walk(mp4_box in, mp4_trak *t, int deep)
{
    unsigned long name;
    mp4_box b;

    while (deep < MP4_DEEP && mp4_next(&in, &name, &b)) {
        switch (name) {
        case MP4_NAME('m', 'd', 'i', 'a'):
        case MP4_NAME('m', 'i', 'n', 'f'):
        case MP4_NAME('s', 't', 'b', 'l'):
        case MP4_NAME('e', 'd', 't', 's'):
            mp4_walk(b, t, deep + 1);
            break;
        case MP4_NAME('t', 'k', 'h', 'd'): {
            unsigned long at = b.len > 0UL && b.p[0] == 1 ? 52UL : 40UL;

            if (b.len >= at + 36UL) {
                t->turn = mp4_turn(b.p + at);
                t->id = mp4_u32(b.p + (at == 52UL ? 20 : 12));
            }
            break;
        }
        case MP4_NAME('m', 'd', 'h', 'd'): {
            unsigned long at = b.len > 0UL && b.p[0] == 1 ? 20UL : 12UL;

            if (b.len >= at + 4UL) {
                t->scale = mp4_u32(b.p + at);
            }
            break;
        }
        case MP4_NAME('h', 'd', 'l', 'r'):
            if (b.len >= 12UL && t->handler == 0UL) {
                t->handler = mp4_u32(b.p + 8);
            }
            break;
        case MP4_NAME('s', 't', 's', 'd'):
            t->stsd = b;
            break;
        case MP4_NAME('s', 't', 't', 's'):
            t->stts = b;
            break;
        case MP4_NAME('c', 't', 't', 's'):
            t->ctts = b;
            break;
        case MP4_NAME('s', 't', 's', 'c'):
            t->stsc = b;
            break;
        case MP4_NAME('s', 't', 's', 'z'):
            t->stsz = b;
            break;
        case MP4_NAME('s', 't', 'c', 'o'):
            t->stco = b;
            break;
        case MP4_NAME('c', 'o', '6', '4'):
            t->co64 = b;
            break;
        case MP4_NAME('s', 't', 's', 's'):
            t->stss = b;
            break;
        case MP4_NAME('e', 'l', 's', 't'):
            t->elst = b;
            break;
        default:
            break;
        }
    }
}

/* How many entries of `each` bytes a table has, after its version, its
   flags and that number; never more than fit in it. */
static unsigned long mp4_entries(const mp4_box *b, unsigned long each)
{
    unsigned long n;

    if (b->len < 8UL) {
        return 0UL;
    }
    n = mp4_u32(b->p + 4);
    return n > (b->len - 8UL) / each ? (b->len - 8UL) / each : n;
}

/* The length of a descriptor, in up to four bytes of seven bits. */
static int mp4_descriptor(mp4_box *b, int *tag, mp4_box *in)
{
    unsigned long n = 0UL;
    int k;

    if (b->len < 2UL) {
        return 0;
    }
    *tag = b->p[0];
    ++b->p;
    --b->len;
    for (k = 0; k < 4 && b->len > 0UL; ++k) {
        int c = b->p[0];

        ++b->p;
        --b->len;
        n = (n << 7) | (unsigned long)(c & 0x7f);
        if ((c & 0x80) == 0) {
            break;
        }
    }
    in->p = b->p;
    in->len = n > b->len ? b->len : n;
    b->p += in->len;
    b->len -= in->len;
    return 1;
}

/* What the decoder of an MPEG-4 sound begins with. */
static void mp4_esds(mp4_box b, tg_mp4_track *t)
{
    mp4_box in;
    int tag;

    if (b.len < 4UL) {
        return;
    }
    b.p += 4;
    b.len -= 4UL;
    if (!mp4_descriptor(&b, &tag, &in) || tag != 3 || in.len < 3UL) {
        return;
    }
    {
        int flags = in.p[2];
        unsigned long skip = 3UL;

        skip += (flags & 0x80) != 0 ? 2UL : 0UL;
        if ((flags & 0x40) != 0 && in.len > skip) {
            skip += 1UL + in.p[skip];
        }
        skip += (flags & 0x20) != 0 ? 2UL : 0UL;
        if (skip >= in.len) {
            return;
        }
        b.p = in.p + skip;
        b.len = in.len - skip;
    }
    if (!mp4_descriptor(&b, &tag, &in) || tag != 4 || in.len < 13UL) {
        return;
    }
    if (in.p[0] != 0x40) {
        t->codec[0] = '\0'; /* not AAC: an MP3, say */
        return;
    }
    b.p = in.p + 13;
    b.len = in.len - 13UL;
    if (mp4_descriptor(&b, &tag, &in) && tag == 5 &&
        in.len <= TG_MP4_SETUP_MAX) {
        memcpy(t->setup, in.p, (size_t)in.len);
        t->setup_len = in.len;
    }
}

static void mp4_codec(const mp4_trak *in, int which, tg_mp4_track *t)
{
    mp4_box b;
    mp4_box entry;
    unsigned long name;
    unsigned long skip = which == TG_MP4_VIDEO ? 78UL : 28UL;

    if (in->stsd.len < 8UL) {
        return;
    }
    b.p = in->stsd.p + 8;
    b.len = in->stsd.len - 8UL;
    if (!mp4_next(&b, &name, &entry) || entry.len < skip) {
        return;
    }
    t->codec[0] = (char)(name >> 24);
    t->codec[1] = (char)(name >> 16);
    t->codec[2] = (char)(name >> 8);
    t->codec[3] = (char)name;
    if (which == TG_MP4_VIDEO) {
        t->w = (int)mp4_u16(entry.p + 24);
        t->h = (int)mp4_u16(entry.p + 26);
    } else {
        t->channels = (int)mp4_u16(entry.p + 16);
        t->rate = mp4_u32(entry.p + 24) >> 16;
    }
    entry.p += skip;
    entry.len -= skip;
    while (mp4_next(&entry, &name, &b)) {
        if ((name == MP4_NAME('a', 'v', 'c', 'C') ||
             name == MP4_NAME('h', 'v', 'c', 'C')) &&
            b.len <= TG_MP4_SETUP_MAX) {
            memcpy(t->setup, b.p, (size_t)b.len);
            t->setup_len = b.len;
        } else if (name == MP4_NAME('e', 's', 'd', 's')) {
            mp4_esds(b, t);
        }
    }
}

/* Where the film begins in the track's own time. */
static unsigned long mp4_begins(const mp4_trak *in)
{
    int wide = in->elst.len > 0UL && in->elst.p[0] == 1;
    unsigned long each = wide ? 20UL : 12UL;
    unsigned long n = mp4_entries(&in->elst, each);
    unsigned long k;

    for (k = 0UL; k < n; ++k) {
        const unsigned char *p = in->elst.p + 8 + k * each;
        unsigned long hi = wide ? mp4_u32(p + 8) : 0UL;
        unsigned long at = wide ? mp4_u32(p + 12) : mp4_u32(p + 4);

        if (at != 0xffffffffUL && hi == 0UL) { /* else a pause before it */
            return at;
        }
    }
    return 0UL;
}

static int mp4_places(const mp4_trak *in, unsigned long size, tg_mp4_track *t)
{
    int wide = in->co64.len != 0UL;
    const mp4_box *chunk = wide ? &in->co64 : &in->stco;
    unsigned long chunks = mp4_entries(chunk, wide ? 8UL : 4UL);
    unsigned long runs = mp4_entries(&in->stsc, 12UL);
    unsigned long run = 0UL;
    unsigned long same = mp4_u32(in->stsz.p + 4);
    unsigned long c;
    unsigned long i = 0UL;

    if (runs == 0UL) {
        return 0;
    }
    for (c = 0UL; c < chunks && i < t->count; ++c) {
        const unsigned char *p = chunk->p + 8 + c * (wide ? 8UL : 4UL);
        unsigned long at = wide ? mp4_u32(p + 4) : mp4_u32(p);
        unsigned long n;

        while (run + 1UL < runs &&
               mp4_u32(in->stsc.p + 8 + (run + 1UL) * 12UL) <= c + 1UL) {
            ++run;
        }
        if (wide && mp4_u32(p) != 0UL) {
            return 0; /* past four gigabytes */
        }
        for (n = mp4_u32(in->stsc.p + 8 + run * 12UL + 4UL);
             n > 0UL && i < t->count; --n, ++i) {
            unsigned long len =
                same != 0UL ? same : mp4_u32(in->stsz.p + 12 + i * 4UL);

            if (at > size || len > size - at) {
                t->count = i; /* the file was cut here */
                break;
            }
            t->sample[i].at = at;
            t->sample[i].len = len;
            t->max_len = len > t->max_len ? len : t->max_len;
            at += len;
        }
    }
    t->count = i < t->count ? i : t->count;
    return t->count > 0UL;
}

/* When a sample is due, in the track's own time: `late` is its shift, which
   may be less than nothing. */
static unsigned long mp4_due(unsigned long at, unsigned long late,
                             unsigned long begins)
{
    unsigned long due = (late & 0x80000000UL) != 0UL &&
                                0xffffffffUL - late + 1UL > at
                            ? 0UL
                            : (at + late) & 0xffffffffUL;

    return due > begins ? due - begins : 0UL;
}

static void mp4_times(const mp4_trak *in, tg_mp4_track *t)
{
    unsigned long begins = mp4_begins(in);
    unsigned long n = mp4_entries(&in->stts, 8UL);
    unsigned long k;
    unsigned long i = 0UL;
    unsigned long at = 0UL;
    unsigned long ends = 0UL;
    unsigned long left = 0UL;
    unsigned long late = 0UL;
    unsigned long shifts = mp4_entries(&in->ctts, 8UL);
    unsigned long shift = 0UL;

    for (k = 0UL; k < n && i < t->count; ++k) {
        unsigned long same = mp4_u32(in->stts.p + 8 + k * 8UL);
        unsigned long step = mp4_u32(in->stts.p + 12 + k * 8UL);

        for (; same > 0UL && i < t->count; --same, ++i) {
            unsigned long due;

            while (left == 0UL && shift < shifts) {
                left = mp4_u32(in->ctts.p + 8 + shift * 8UL);
                late = mp4_u32(in->ctts.p + 12 + shift * 8UL);
                ++shift;
            }
            if (left > 0UL) {
                --left;
            } else {
                late = 0UL;
            }
            due = mp4_due(at, late, begins);
            t->sample[i].due = mp4_scale(due, 1000UL, in->scale);
            ends = due + step > ends ? due + step : ends;
            at = (at + step) & 0xffffffffUL;
        }
    }
    t->count = i < t->count ? i : t->count;
    t->length = mp4_scale(ends, 1000UL, in->scale);
}

static void mp4_keys(const mp4_trak *in, tg_mp4_track *t)
{
    unsigned long n = mp4_entries(&in->stss, 4UL);
    unsigned long k;

    for (k = 0UL; k < t->count; ++k) {
        t->sample[k].key = in->stss.len == 0UL;
    }
    for (k = 0UL; k < n; ++k) {
        unsigned long at = mp4_u32(in->stss.p + 8 + k * 4UL);

        if (at >= 1UL && at <= t->count) {
            t->sample[at - 1UL].key = 1;
        }
    }
    if (t->count > 0UL) {
        t->sample[0].key = 1;
    }
}

static int mp4_track(const mp4_trak *in, unsigned long size, int which,
                     int pieces, tg_mp4_track *t)
{
    unsigned long same;

    if (in->scale == 0UL) {
        return 0;
    }
    t->turn = in->turn;
    t->id = in->id;
    t->scale = in->scale;
    t->begins = mp4_begins(in);
    if (pieces && (in->stsz.len < 12UL || mp4_u32(in->stsz.p + 8) == 0UL)) {
        mp4_codec(in, which, t);
        return 1; /* its samples are in what follows */
    }
    if (in->stsz.len < 12UL || in->stsc.len < 20UL ||
        (in->stco.len < 12UL && in->co64.len < 16UL)) {
        return 0;
    }
    same = mp4_u32(in->stsz.p + 4);
    t->count = mp4_u32(in->stsz.p + 8);
    if (same == 0UL && t->count > (in->stsz.len - 12UL) / 4UL) {
        t->count = (in->stsz.len - 12UL) / 4UL;
    }
    if (t->count == 0UL || t->count > MP4_SAMPLES_MAX) {
        t->count = 0UL;
        return 0;
    }
    t->sample = (tg_mp4_sample *)calloc((size_t)t->count,
                                        sizeof(t->sample[0]));
    if (t->sample == 0) {
        t->count = 0UL;
        return 0;
    }
    mp4_codec(in, which, t);
    if (!mp4_places(in, size, t)) {
        t->count = 0UL;
        return 0;
    }
    mp4_times(in, t);
    mp4_keys(in, t);
    return t->count > 0UL;
}

static void mp4_free_track(tg_mp4_track *t)
{
    free(t->sample);
    memset(t, 0, sizeof(*t));
}

void tg_mp4_close(tg_mp4 *f)
{
    if (f != 0) {
        mp4_free_track(&f->track[TG_MP4_VIDEO]);
        mp4_free_track(&f->track[TG_MP4_AUDIO]);
        free(f);
    }
}

/* ---- A film in fragments ---- */

/* The head of the box at `at`: how much of it is head, 0 = it cannot be
   read, or is none. `len` is what follows the head. */
static unsigned long mp4_head(tg_mp4_read read, void *from,
                              unsigned long size, unsigned long at,
                              unsigned long *name, unsigned long *len)
{
    unsigned char head[16];
    unsigned long skip = 8UL;
    unsigned long n;

    if (at > size || size - at < 8UL || !read(from, at, head, 8UL)) {
        return 0UL;
    }
    n = mp4_u32(head);
    if (n == 1UL) {
        if (size - at < 16UL || !read(from, at + 8UL, head + 8, 8UL) ||
            mp4_u32(head + 8) != 0UL) {
            return 0UL;
        }
        n = mp4_u32(head + 12);
        skip = 16UL;
    } else if (n == 0UL) {
        n = size - at;
    }
    *name = mp4_u32(head + 4);
    if (n < skip || n > size - at) {
        return 0UL;
    }
    *len = n - skip;
    return skip;
}

/* A run of samples, "trun", the first of them at *at unless it says where:
   counted from `base`. */
static void mp4_run(tg_mp4 *f, tg_mp4_track *t, mp4_box b,
                    unsigned long base, const unsigned long *usual,
                    unsigned long *at)
{
    unsigned long flags = b.len >= 8UL ? mp4_u32(b.p) & 0xffffffUL : 0UL;
    unsigned long n = b.len >= 8UL ? mp4_u32(b.p + 4) : 0UL;
    unsigned long skip = 8UL + ((flags & 1UL) != 0UL ? 4UL : 0UL) +
                         ((flags & 4UL) != 0UL ? 4UL : 0UL);
    unsigned long each = 0UL;
    unsigned long bit;
    unsigned long k;
    const unsigned char *p;

    for (bit = 0x100UL; bit <= 0x800UL; bit <<= 1) {
        each += (flags & bit) != 0UL ? 4UL : 0UL;
    }
    if (n == 0UL || b.len < skip ||
        (each != 0UL && n > (b.len - skip) / each)) {
        return;
    }
    if ((flags & 1UL) != 0UL) {
        *at = (base + mp4_u32(b.p + 8)) & 0xffffffffUL;
    }
    n = n > MP4_SAMPLES_MAX - t->count ? MP4_SAMPLES_MAX - t->count : n;
    if (t->count + n > t->room) {
        unsigned long room = t->count + n + t->count / 2UL;
        tg_mp4_sample *more = (tg_mp4_sample *)realloc(
            t->sample, (size_t)room * sizeof(*more));

        if (more == 0) {
            return;
        }
        t->sample = more;
        t->room = room;
    }
    p = b.p + skip;
    for (k = 0UL; k < n; ++k) {
        tg_mp4_sample *s = &t->sample[t->count];
        unsigned long value[4]; /* time, length, flags, shift */
        int i;

        for (i = 0; i < 4; ++i) {
            value[i] = i < 3 ? usual[i] : 0UL;
            if ((flags & (0x100UL << i)) != 0UL) {
                value[i] = mp4_u32(p);
                p += 4;
            }
        }
        if (k == 0UL && (flags & 4UL) != 0UL) {
            value[2] = mp4_u32(b.p + skip - 4UL);
        }
        if (*at > f->size || value[1] > f->size - *at) {
            return; /* the file was cut here */
        }
        s->at = *at;
        s->len = value[1];
        s->due = mp4_scale(mp4_due(t->clock, value[3], t->begins), 1000UL,
                           t->scale);
        s->key = t->count == 0UL || (value[2] & 0x10000UL) == 0UL;
        t->max_len = s->len > t->max_len ? s->len : t->max_len;
        *at += s->len;
        t->clock = (t->clock + value[0]) & 0xffffffffUL;
        ++t->count;
    }
}

/* The samples of one track in a fragment, "traf"; `base` is where the
   fragment begins. */
static void mp4_fragment(tg_mp4 *f, mp4_box in, unsigned long base)
{
    tg_mp4_track *t = 0;
    unsigned long usual[3] = {0UL, 0UL, 0UL};
    unsigned long at = base;
    unsigned long name;
    mp4_box b;

    while (mp4_next(&in, &name, &b)) {
        if (name == MP4_NAME('t', 'f', 'h', 'd') && b.len >= 8UL && t == 0) {
            unsigned long flags = mp4_u32(b.p) & 0xffffffUL;
            unsigned long id = mp4_u32(b.p + 4);
            unsigned long skip = 8UL;
            int k;

            for (k = 0; k < TG_MP4_TRACKS && t == 0; ++k) {
                if (f->track[k].scale != 0UL && f->track[k].id == id) {
                    t = &f->track[k];
                    memcpy(usual, t->usual, sizeof(usual));
                }
            }
            if (t == 0) {
                return;
            }
            if ((flags & 1UL) != 0UL) {
                if (b.len < 16UL || mp4_u32(b.p + 8) != 0UL) {
                    return;
                }
                base = mp4_u32(b.p + 12);
                at = base;
                skip = 16UL;
            }
            skip += (flags & 2UL) != 0UL ? 4UL : 0UL;
            for (k = 0; k < 3; ++k) {
                if ((flags & (8UL << k)) != 0UL && b.len >= skip + 4UL) {
                    usual[k] = mp4_u32(b.p + skip);
                    skip += 4UL;
                }
            }
        } else if (name == MP4_NAME('t', 'f', 'd', 't') && t != 0) {
            if (b.len >= 12UL && b.p[0] == 1 && mp4_u32(b.p + 4) == 0UL) {
                t->clock = mp4_u32(b.p + 8);
            } else if (b.len >= 8UL && b.p[0] == 0) {
                t->clock = mp4_u32(b.p + 4);
            }
        } else if (name == MP4_NAME('t', 'r', 'u', 'n') && t != 0) {
            mp4_run(f, t, b, base, usual, &at);
        }
    }
}

/* An index of the fragments, "sidx", says how long they are together. */
static void mp4_index(tg_mp4 *f, const mp4_box *b)
{
    unsigned long skip = b->len > 0UL && b->p[0] != 0 ? 32UL : 24UL;
    double all = 0.0;
    unsigned long scale;
    unsigned long n;
    unsigned long k;

    if (b->len < skip) {
        return;
    }
    scale = mp4_u32(b->p + 8);
    n = mp4_u16(b->p + skip - 2UL);
    for (k = 0UL; k < n && (b->len - skip) / 12UL > k; ++k) {
        all += (double)mp4_u32(b->p + skip + k * 12UL + 4UL);
    }
    if (scale != 0UL && all * 1000.0 / (double)scale < 4294967295.0) {
        unsigned long ms = (unsigned long)(all * 1000.0 / (double)scale);

        f->said = ms > f->said ? ms : f->said;
    }
}

unsigned long tg_mp4_known(const tg_mp4 *f, int which)
{
    const tg_mp4_track *t = &f->track[which];

    return !f->more || t->scale == 0UL
               ? 0xffffffffUL
               : mp4_scale(mp4_due(t->clock, 0UL, t->begins), 1000UL,
                           t->scale);
}

void tg_mp4_more(tg_mp4 *f, tg_mp4_read read, void *from)
{
    int k;

    while (f->more) {
        unsigned long name = 0UL;
        unsigned long len = 0UL;
        unsigned long skip =
            mp4_head(read, from, f->size, f->next, &name, &len);
        int moof = name == MP4_NAME('m', 'o', 'o', 'f');

        if (skip == 0UL) {
            /* the end of it, or it is not here yet */
            f->more = f->size - f->next >= 8UL && name == 0UL;
            break;
        }
        if ((moof && len <= MP4_MOOF_MAX) ||
            (name == MP4_NAME('s', 'i', 'd', 'x') && len <= MP4_SIDX_MAX)) {
            unsigned char *p = (unsigned char *)malloc((size_t)len + 1U);
            mp4_box in;
            mp4_box b;

            if (p == 0 || !read(from, f->next + skip, p, len)) {
                free(p);
                break;
            }
            in.p = p;
            in.len = len;
            if (!moof) {
                mp4_index(f, &in);
            }
            while (moof && mp4_next(&in, &name, &b)) {
                if (name == MP4_NAME('t', 'r', 'a', 'f')) {
                    mp4_fragment(f, b, f->next);
                }
            }
            free(p);
        }
        f->next += skip + len;
    }
    for (k = 0; k < TG_MP4_TRACKS; ++k) {
        tg_mp4_track *t = &f->track[k];
        unsigned long ends =
            mp4_scale(mp4_due(t->clock, 0UL, t->begins), 1000UL, t->scale);

        if (t->count > 0UL && t->room > 0UL) {
            t->length = f->more && f->said > ends ? f->said : ends;
        }
    }
}

/* What a sample is when a fragment does not say: "trex", in "mvex". */
static void mp4_usual(tg_mp4 *f, mp4_box in)
{
    unsigned long name;
    mp4_box b;

    while (mp4_next(&in, &name, &b)) {
        int k;

        for (k = 0; name == MP4_NAME('t', 'r', 'e', 'x') && b.len >= 24UL &&
                    k < TG_MP4_TRACKS;
             ++k) {
            tg_mp4_track *t = &f->track[k];

            if (t->scale != 0UL && t->id == mp4_u32(b.p + 4)) {
                t->usual[0] = mp4_u32(b.p + 12);
                t->usual[1] = mp4_u32(b.p + 16);
                t->usual[2] = mp4_u32(b.p + 20);
            }
        }
    }
}

/* The box "moov" of the file, to be freed; *next is where the one after it
   begins. */
static unsigned char *mp4_moov(tg_mp4_read read, void *from,
                               unsigned long size, unsigned long *len,
                               unsigned long *next)
{
    unsigned long at = 0UL;
    int boxes;

    for (boxes = 0; boxes < 1000; ++boxes) {
        unsigned long name = 0UL;
        unsigned long skip = mp4_head(read, from, size, at, &name, len);

        if (skip == 0UL) {
            return 0;
        }
        if (name == MP4_NAME('m', 'o', 'o', 'v')) {
            unsigned char *p;

            *next = at + skip + *len;
            if (*len == 0UL || *len > MP4_MOOV_MAX) {
                return 0;
            }
            p = (unsigned char *)malloc((size_t)*len);
            if (p != 0 && !read(from, at + skip, p, *len)) {
                free(p);
                p = 0;
            }
            return p;
        }
        at += skip + *len;
    }
    return 0;
}

tg_mp4 *tg_mp4_open(tg_mp4_read read, void *from, unsigned long size)
{
    unsigned long len = 0UL;
    unsigned long next = 0UL;
    unsigned char *moov = mp4_moov(read, from, size, &len, &next);
    tg_mp4 *f = moov != 0 ? (tg_mp4 *)calloc(1U, sizeof(*f)) : 0;
    unsigned long name;
    int tried = 0;
    mp4_box pieces;
    mp4_box in;
    mp4_box b;

    pieces.p = 0;
    pieces.len = 0UL;
    if (f != 0) {
        in.p = moov;
        in.len = len;
        while (mp4_next(&in, &name, &b)) {
            if (name == MP4_NAME('m', 'v', 'e', 'x')) {
                pieces = b;
            }
        }
        in.p = moov;
        in.len = len;
        while (mp4_next(&in, &name, &b)) {
            mp4_trak t;
            int which;

            if (name != MP4_NAME('t', 'r', 'a', 'k')) {
                continue;
            }
            memset(&t, 0, sizeof(t));
            mp4_walk(b, &t, 0);
            which = t.handler == MP4_NAME('v', 'i', 'd', 'e') ? TG_MP4_VIDEO
                    : t.handler == MP4_NAME('s', 'o', 'u', 'n')
                        ? TG_MP4_AUDIO
                        : -1;
            if (which >= 0 && f->track[which].scale == 0UL &&
                tried++ < MP4_TRIES_MAX &&
                !mp4_track(&t, size, which, pieces.p != 0,
                           &f->track[which])) {
                mp4_free_track(&f->track[which]);
            }
        }
        if (pieces.p != 0) {
            mp4_usual(f, pieces);
            f->more = 1;
            f->next = next;
            f->size = size;
            tg_mp4_more(f, read, from);
        }
        if (f->track[TG_MP4_VIDEO].count == 0UL) {
            tg_mp4_close(f);
            f = 0;
        }
    }
    free(moov);
    return f;
}

/* ---- The self-test ---- */

typedef struct mp4_made {
    unsigned char p[1024];
    unsigned long len;
} mp4_made;

static int mp4_made_read(void *from, unsigned long at, unsigned char *buf,
                         unsigned long len)
{
    const mp4_made *m = (const mp4_made *)from;

    if (at > m->len || len > m->len - at) {
        return 0;
    }
    memcpy(buf, m->p + at, (size_t)len);
    return 1;
}

static void mp4_put(mp4_made *m, unsigned long v)
{
    m->p[m->len++] = (unsigned char)(v >> 24);
    m->p[m->len++] = (unsigned char)(v >> 16);
    m->p[m->len++] = (unsigned char)(v >> 8);
    m->p[m->len++] = (unsigned char)v;
}

static unsigned long mp4_begin(mp4_made *m, unsigned long name)
{
    unsigned long at = m->len;

    mp4_put(m, 0UL);
    mp4_put(m, name);
    return at;
}

static void mp4_end(mp4_made *m, unsigned long at)
{
    unsigned long len = m->len;

    m->len = at;
    mp4_put(m, len - at);
    m->len = len;
}

static void mp4_zero(mp4_made *m, int words)
{
    while (words-- > 0) {
        mp4_put(m, 0UL);
    }
}

/* Four pictures in two chunks, 100 ms each, the second shown after the
   third; turned by a quarter. */
static void mp4_make(mp4_made *m)
{
    unsigned long moov, trak, mdia, minf, stbl, b, e;

    m->len = 0UL;
    b = mp4_begin(m, MP4_NAME('m', 'd', 'a', 't'));
    mp4_zero(m, 10);
    mp4_end(m, b);
    moov = mp4_begin(m, MP4_NAME('m', 'o', 'o', 'v'));
    trak = mp4_begin(m, MP4_NAME('t', 'r', 'a', 'k'));
    b = mp4_begin(m, MP4_NAME('t', 'k', 'h', 'd'));
    mp4_zero(m, 10);
    mp4_put(m, 0UL);
    mp4_put(m, 0x10000UL);
    mp4_zero(m, 9);
    mp4_end(m, b);
    mdia = mp4_begin(m, MP4_NAME('m', 'd', 'i', 'a'));
    b = mp4_begin(m, MP4_NAME('m', 'd', 'h', 'd'));
    mp4_zero(m, 3);
    mp4_put(m, 600UL);
    mp4_zero(m, 2);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('h', 'd', 'l', 'r'));
    mp4_zero(m, 2);
    mp4_put(m, MP4_NAME('v', 'i', 'd', 'e'));
    mp4_end(m, b);
    minf = mp4_begin(m, MP4_NAME('m', 'i', 'n', 'f'));
    stbl = mp4_begin(m, MP4_NAME('s', 't', 'b', 'l'));
    b = mp4_begin(m, MP4_NAME('s', 't', 's', 'd'));
    mp4_put(m, 0UL);
    mp4_put(m, 1UL);
    e = mp4_begin(m, MP4_NAME('a', 'v', 'c', '1'));
    mp4_zero(m, 6);
    mp4_put(m, (320UL << 16) | 240UL);
    mp4_zero(m, 12);
    m->p[m->len++] = 0;
    m->p[m->len++] = 0;
    {
        unsigned long a = mp4_begin(m, MP4_NAME('a', 'v', 'c', 'C'));

        mp4_put(m, 0x01640015UL);
        mp4_end(m, a);
    }
    mp4_end(m, e);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('s', 't', 't', 's'));
    mp4_put(m, 0UL);
    mp4_put(m, 1UL);
    mp4_put(m, 4UL);
    mp4_put(m, 60UL);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('c', 't', 't', 's'));
    mp4_put(m, 0UL);
    mp4_put(m, 4UL);
    mp4_put(m, 1UL);
    mp4_put(m, 0UL);
    mp4_put(m, 1UL);
    mp4_put(m, 60UL);
    mp4_put(m, 1UL);
    mp4_put(m, 0xffffffffUL - 59UL);
    mp4_put(m, 1UL);
    mp4_put(m, 0UL);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('s', 't', 's', 'c'));
    mp4_put(m, 0UL);
    mp4_put(m, 2UL);
    mp4_put(m, 1UL);
    mp4_put(m, 3UL);
    mp4_put(m, 1UL);
    mp4_put(m, 2UL);
    mp4_put(m, 1UL);
    mp4_put(m, 1UL);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('s', 't', 's', 'z'));
    mp4_zero(m, 2);
    mp4_put(m, 4UL);
    mp4_put(m, 10UL);
    mp4_put(m, 5UL);
    mp4_put(m, 7UL);
    mp4_put(m, 6UL);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('s', 't', 'c', 'o'));
    mp4_put(m, 0UL);
    mp4_put(m, 2UL);
    mp4_put(m, 8UL);
    mp4_put(m, 40UL);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('s', 't', 's', 's'));
    mp4_put(m, 0UL);
    mp4_put(m, 1UL);
    mp4_put(m, 4UL);
    mp4_end(m, b);
    mp4_end(m, stbl);
    mp4_end(m, minf);
    mp4_end(m, mdia);
    mp4_end(m, trak);
    mp4_end(m, moov);
}

/* A fragment with two pictures of 7 and 5 bytes, 40 units long, the first
   on its own; where it began. */
static unsigned long mp4_make_moof(mp4_made *m, unsigned long clock)
{
    unsigned long from = mp4_begin(m, MP4_NAME('m', 'o', 'o', 'f'));
    unsigned long traf = mp4_begin(m, MP4_NAME('t', 'r', 'a', 'f'));
    unsigned long b = mp4_begin(m, MP4_NAME('t', 'f', 'h', 'd'));
    unsigned long where;

    mp4_put(m, 0x20020UL);
    mp4_put(m, 1UL);
    mp4_put(m, 0x1010000UL);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('t', 'f', 'd', 't'));
    mp4_put(m, 0x1000000UL);
    mp4_put(m, 0UL);
    mp4_put(m, clock);
    mp4_end(m, b);
    b = mp4_begin(m, MP4_NAME('t', 'r', 'u', 'n'));
    mp4_put(m, 0xa05UL);
    mp4_put(m, 2UL);
    where = m->len;
    mp4_put(m, 0UL);
    mp4_put(m, 0x2000000UL);
    mp4_put(m, 7UL);
    mp4_put(m, 0UL);
    mp4_put(m, 5UL);
    mp4_put(m, 40UL);
    mp4_end(m, b);
    mp4_end(m, traf);
    mp4_end(m, from);
    b = m->len;
    m->len = where;
    mp4_put(m, b + 8UL - from);
    m->len = b;
    b = mp4_begin(m, MP4_NAME('m', 'd', 'a', 't'));
    mp4_zero(m, 3);
    mp4_end(m, b);
    return from;
}

/* What of it is there grows: the reader below gives no more. */
static unsigned long mp4_made_here;

static int mp4_made_early(void *from, unsigned long at, unsigned char *buf,
                          unsigned long len)
{
    return at <= mp4_made_here && len <= mp4_made_here - at &&
           mp4_made_read(from, at, buf, len);
}

static int mp4_pieces_test(void)
{
    static mp4_made m;
    static mp4_made cut;
    unsigned long first;
    unsigned long second;
    unsigned long b;
    unsigned long k;
    tg_mp4 *f;
    const tg_mp4_track *t;
    int rc = 0;

    m.len = 0UL;
    k = mp4_begin(&m, MP4_NAME('m', 'o', 'o', 'v'));
    first = mp4_begin(&m, MP4_NAME('t', 'r', 'a', 'k'));
    b = mp4_begin(&m, MP4_NAME('t', 'k', 'h', 'd'));
    mp4_zero(&m, 3);
    mp4_put(&m, 1UL);
    mp4_zero(&m, 17);
    mp4_end(&m, b);
    second = mp4_begin(&m, MP4_NAME('m', 'd', 'i', 'a'));
    b = mp4_begin(&m, MP4_NAME('m', 'd', 'h', 'd'));
    mp4_zero(&m, 3);
    mp4_put(&m, 400UL);
    mp4_zero(&m, 2);
    mp4_end(&m, b);
    b = mp4_begin(&m, MP4_NAME('h', 'd', 'l', 'r'));
    mp4_zero(&m, 2);
    mp4_put(&m, MP4_NAME('v', 'i', 'd', 'e'));
    mp4_end(&m, b);
    mp4_end(&m, second);
    mp4_end(&m, first);
    second = mp4_begin(&m, MP4_NAME('m', 'v', 'e', 'x'));
    b = mp4_begin(&m, MP4_NAME('t', 'r', 'e', 'x'));
    mp4_put(&m, 0UL);
    mp4_put(&m, 1UL);
    mp4_put(&m, 1UL);
    mp4_put(&m, 40UL);
    mp4_zero(&m, 2);
    mp4_end(&m, b);
    mp4_end(&m, second);
    mp4_end(&m, k);
    b = mp4_begin(&m, MP4_NAME('s', 'i', 'd', 'x'));
    mp4_zero(&m, 2);
    mp4_put(&m, 400UL);
    mp4_zero(&m, 2);
    mp4_put(&m, 2UL);
    for (k = 0UL; k < 2UL; ++k) {
        mp4_put(&m, 100UL);
        mp4_put(&m, 80UL);
        mp4_put(&m, 0UL);
    }
    mp4_end(&m, b);
    first = mp4_make_moof(&m, 0UL);
    second = mp4_make_moof(&m, 80UL);
    /* all of it */
    f = tg_mp4_open(mp4_made_read, &m, m.len);
    t = f != 0 ? &f->track[TG_MP4_VIDEO] : 0;
    if (t == 0 || f->more || t->count != 4UL || t->length != 400UL ||
        t->max_len != 7UL || !t->sample[0].key || t->sample[1].key ||
        !t->sample[2].key || t->sample[1].len != 5UL ||
        t->sample[1].at != t->sample[0].at + 7UL ||
        t->sample[1].due != 200UL || t->sample[2].due != 200UL ||
        t->sample[3].due != 400UL || t->sample[0].at <= first ||
        t->sample[2].at - t->sample[0].at != second - first) {
        rc = 5;
    }
    tg_mp4_close(f);
    /* as it comes */
    mp4_made_here = first;
    f = tg_mp4_open(mp4_made_early, &m, m.len);
    rc = rc == 0 && f != 0 ? 6 : rc;
    tg_mp4_close(f);
    mp4_made_here = second + 20UL;
    f = tg_mp4_open(mp4_made_early, &m, m.len);
    t = f != 0 ? &f->track[TG_MP4_VIDEO] : 0;
    if (rc == 0 && (t == 0 || !f->more || t->count != 2UL ||
                    t->length != 400UL ||
                    tg_mp4_known(f, TG_MP4_VIDEO) != 200UL ||
                    tg_mp4_known(f, TG_MP4_AUDIO) != 0xffffffffUL)) {
        rc = 7;
    }
    if (f != 0) {
        mp4_made_here = m.len;
        tg_mp4_more(f, mp4_made_early, &m);
        if (rc == 0 && (f->more || t->count != 4UL)) {
            rc = 8;
        }
    }
    tg_mp4_close(f);
    for (k = 0UL; k < m.len; ++k) {
        cut = m;
        cut.p[k] ^= 0xffU;
        tg_mp4_close(tg_mp4_open(mp4_made_read, &cut, cut.len));
        cut = m;
        cut.len = k;
        tg_mp4_close(tg_mp4_open(mp4_made_read, &cut, cut.len));
    }
    return rc;
}

int tg_mp4_self_test(void)
{
    static const unsigned long at[4] = {8UL, 18UL, 23UL, 40UL};
    static const unsigned long due[4] = {0UL, 200UL, 100UL, 300UL};
    static mp4_made m;
    static mp4_made cut;
    tg_mp4 *f;
    const tg_mp4_track *t;
    unsigned long k;
    int rc = 0;

    mp4_make(&m);
    f = tg_mp4_open(mp4_made_read, &m, m.len);
    if (f == 0) {
        return 1;
    }
    t = &f->track[TG_MP4_VIDEO];
    if (t->count != 4UL || strcmp(t->codec, "avc1") != 0 || t->w != 320 ||
        t->h != 240 || t->turn != 90 || t->length != 400UL ||
        t->setup_len != 4UL || t->max_len != 10UL ||
        f->track[TG_MP4_AUDIO].count != 0UL) {
        rc = 2;
    }
    for (k = 0UL; rc == 0 && k < 4UL; ++k) {
        if (t->sample[k].at != at[k] || t->sample[k].due != due[k] ||
            t->sample[k].key != (k == 0UL || k == 3UL)) {
            rc = 3;
        }
    }
    tg_mp4_close(f);
    /* the same film in the newer coding */
    cut = m;
    for (k = 0UL; k + 4UL <= cut.len; ++k) {
        if (memcmp(cut.p + k, "avc1", 4U) == 0) {
            memcpy(cut.p + k, "hvc1", 4U);
        } else if (memcmp(cut.p + k, "avcC", 4U) == 0) {
            memcpy(cut.p + k, "hvcC", 4U);
        }
    }
    f = tg_mp4_open(mp4_made_read, &cut, cut.len);
    if (f == 0 || strcmp(f->track[TG_MP4_VIDEO].codec, "hvc1") != 0 ||
        f->track[TG_MP4_VIDEO].setup_len != 4UL) {
        rc = rc == 0 ? 4 : rc;
    }
    tg_mp4_close(f);
    /* any byte of it may be wrong, and any of its end missing */
    for (k = 0UL; k < m.len; ++k) {
        cut = m;
        cut.p[k] ^= 0xffU;
        tg_mp4_close(tg_mp4_open(mp4_made_read, &cut, cut.len));
        cut = m;
        cut.len = k;
        tg_mp4_close(tg_mp4_open(mp4_made_read, &cut, cut.len));
    }
    return rc != 0 ? rc : mp4_pieces_test();
}
