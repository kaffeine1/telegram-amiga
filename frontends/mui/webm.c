/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The parts of a WebM file (EBML, RFC 8794, and Matroska, RFC 9559): see
 * webm.h. Every number comes from a stranger's file: an element never
 * reaches past the one it is in, and a picture never past the file.
 */

#include "webm.h"

#include <stdlib.h>
#include <string.h>

#define WEBM_PIECES_MAX 2000UL
#define WEBM_TICK 1000000.0 /* nanoseconds in a millisecond */
#define WEBM_STEP 33UL      /* how long a picture stays, if nothing says */

#define WEBM_EBML 0x1a45dfa3UL
#define WEBM_SEGMENT 0x18538067UL
#define WEBM_CLUSTER 0x1f43b675UL
#define WEBM_INFO 0x1549a966UL
#define WEBM_SCALE 0x2ad7b1UL
#define WEBM_TRACKS 0x1654ae6bUL
#define WEBM_ENTRY 0xaeUL
#define WEBM_NUMBER 0xd7UL
#define WEBM_KIND 0x83UL
#define WEBM_CODEC 0x86UL
#define WEBM_ENCODED 0x6d80UL
#define WEBM_LASTS 0x23e383UL
#define WEBM_VIDEO 0xe0UL
#define WEBM_WIDTH 0xb0UL
#define WEBM_HEIGHT 0xbaUL
#define WEBM_TIME 0xe7UL
#define WEBM_SIMPLE 0xa3UL
#define WEBM_GROUP 0xa0UL
#define WEBM_BLOCK 0xa1UL
#define WEBM_ADDITIONS 0x75a1UL
#define WEBM_MORE 0xa6UL
#define WEBM_ADD_ID 0xeeUL
#define WEBM_ADDITIONAL 0xa5UL

typedef struct webm_part {
    const unsigned char *p;
    unsigned long len;
} webm_part;

typedef struct webm_read {
    const unsigned char *file;
    webm *film;
    unsigned long room;   /* for so many pieces */
    unsigned long track;  /* the pictures' number, 0 = not known yet */
    unsigned long lasts;  /* a picture, in milliseconds */
    double scale;         /* a tick of the file, in milliseconds */
    double time;          /* of the cluster, in ticks */
} webm_read;

/* A number that says by its first bit set how long it is; `keep` leaves
   that bit in, as names have it. Returns its bytes, 0 = there is none.
   *all = it stands for "not known". */
static int webm_number(const webm_part *in, int most, int keep,
                       unsigned long *value, int *all)
{
    unsigned long v;
    int over = 0;
    int ones;
    int n = 1;
    int k;

    if (in->len == 0UL || in->p[0] == 0U) {
        return 0;
    }
    while ((in->p[0] & (0x80U >> (n - 1))) == 0U) {
        ++n;
    }
    if (n > most || (unsigned long)n > in->len) {
        return 0;
    }
    v = keep ? in->p[0] : in->p[0] & (0x7fUL >> (n - 1));
    ones = (in->p[0] & (0x7fU >> (n - 1))) == (0x7fU >> (n - 1));
    for (k = 1; k < n; ++k) {
        over |= v > 0xffffffUL;
        ones = ones && in->p[k] == 0xffU;
        v = (v << 8 | in->p[k]) & 0xffffffffUL;
    }
    *value = over ? 0xffffffffUL : v;
    *all = ones;
    return n;
}

/* The element at the beginning of `in`, which is made shorter by its head
   alone. 0 = there is none any more. An end that is not known, or past the
   one of `in`, is that one; then *open is set. */
static int webm_next(webm_part *in, unsigned long *name, webm_part *part,
                     int *open)
{
    unsigned long size;
    int all;
    int n = webm_number(in, 4, 1, name, &all);

    if (n == 0) {
        return 0;
    }
    in->p += n;
    in->len -= (unsigned long)n;
    n = webm_number(in, 8, 0, &size, &all);
    if (n == 0) {
        return 0;
    }
    in->p += n;
    in->len -= (unsigned long)n;
    *open = all || size > in->len;
    part->p = in->p;
    part->len = *open ? in->len : size;
    return 1;
}

static void webm_past(webm_part *in, const webm_part *part)
{
    in->p += part->len;
    in->len -= part->len;
}

static double webm_uint(const webm_part *part)
{
    double v = 0.0;
    unsigned long k;

    for (k = 0UL; k < part->len && k < 8UL; ++k) {
        v = v * 256.0 + (double)part->p[k];
    }
    return v;
}

/* The same where only small ones make sense: the others are 0. */
static unsigned long webm_small(const webm_part *part)
{
    double v = webm_uint(part);

    return v < 1e9 ? (unsigned long)v : 0UL;
}

/* How large its pictures are. */
static void webm_video(webm_part in, unsigned long *w, unsigned long *h)
{
    webm_part part;
    unsigned long name;
    int open;

    while (webm_next(&in, &name, &part, &open) && !open) {
        if (name == WEBM_WIDTH) {
            *w = webm_small(&part);
        } else if (name == WEBM_HEIGHT) {
            *h = webm_small(&part);
        }
        webm_past(&in, &part);
    }
}

/* A track: the first one with pictures of VP9 is the one. */
static void webm_track(webm_read *r, webm_part in)
{
    webm_part part;
    unsigned long number = 0UL;
    unsigned long name;
    unsigned long w = 0UL;
    unsigned long h = 0UL;
    double lasts = 0.0;
    int video = 0;
    int vp9 = 0;
    int open;

    while (webm_next(&in, &name, &part, &open) && !open) {
        switch (name) {
        case WEBM_NUMBER:
            number = webm_small(&part);
            break;
        case WEBM_KIND:
            video = webm_small(&part) == 1UL;
            break;
        case WEBM_CODEC:
            vp9 = part.len >= 5UL && memcmp(part.p, "V_VP9", 5U) == 0;
            break;
        case WEBM_LASTS:
            lasts = webm_uint(&part) / WEBM_TICK;
            break;
        case WEBM_VIDEO:
            webm_video(part, &w, &h);
            break;
        case WEBM_ENCODED: /* packed once more: nobody does that */
            return;
        default:
            break;
        }
        webm_past(&in, &part);
    }
    if (r->track == 0UL && number != 0UL && video && vp9 && w > 0UL &&
        h > 0UL && w <= (unsigned long)WEBM_SIDE_MAX &&
        h <= (unsigned long)WEBM_SIDE_MAX) {
        r->track = number;
        r->film->w = (int)w;
        r->film->h = (int)h;
        if (lasts >= 1.0 && lasts <= 10000.0) {
            r->lasts = (unsigned long)(lasts + 0.5);
        }
    }
}

/* One more place for a picture. 0 = no memory, or there are too many. */
static webm_piece *webm_place(webm_read *r)
{
    webm *film = r->film;

    if (film->count == r->room) {
        unsigned long room = r->room == 0UL ? 128UL : r->room * 2UL;
        webm_piece *more;

        if (film->count >= WEBM_PIECES_MAX) {
            return 0;
        }
        more = (webm_piece *)realloc(film->piece,
                                     (size_t)room * sizeof(*more));
        if (more == 0) {
            return 0;
        }
        film->piece = more;
        r->room = room;
    }
    memset(&film->piece[film->count], 0, sizeof(film->piece[0]));
    return &film->piece[film->count++];
}

/* A block: whose it is, when it is due, and the picture. 0 = no more. */
static int webm_block(webm_read *r, webm_part in, const webm_part *alpha)
{
    webm_piece *piece;
    unsigned long track;
    double due;
    long at;
    int all;
    int n = webm_number(&in, 4, 0, &track, &all);

    if (n == 0 || in.len <= (unsigned long)n + 3UL || track != r->track ||
        (in.p[n + 2] & 0x06U) != 0U) { /* several in one: not here */
        return 1;
    }
    at = (long)in.p[n] << 8 | (long)in.p[n + 1];
    at -= at >= 0x8000L ? 0x10000L : 0L;
    due = (r->time + (double)at) * r->scale;
    piece = webm_place(r);
    if (piece == 0) {
        return 0;
    }
    piece->at = (unsigned long)(in.p - r->file) + (unsigned long)n + 3UL;
    piece->len = in.len - (unsigned long)n - 3UL;
    if (alpha->len > 0UL) {
        piece->alpha_at = (unsigned long)(alpha->p - r->file);
        piece->alpha_len = alpha->len;
    }
    piece->due = due > 0.0 && due < 1e9 ? (unsigned long)(due + 0.5) : 0UL;
    if (r->film->count > 1UL && piece->due < piece[-1].due) {
        piece->due = piece[-1].due;
    }
    return 1;
}

/* One of the things that go with a block, and its number. */
static webm_part webm_more(webm_part in, unsigned long *id)
{
    webm_part part;
    webm_part data;
    unsigned long name;
    int open;

    data.p = 0;
    data.len = 0UL;
    *id = 1UL;
    while (webm_next(&in, &name, &part, &open) && !open) {
        if (name == WEBM_ADD_ID) {
            *id = webm_small(&part);
        } else if (name == WEBM_ADDITIONAL) {
            data = part;
        }
        webm_past(&in, &part);
    }
    return data;
}

/* All of them: number 1 is what shows through. */
static void webm_additions(webm_part in, webm_part *alpha)
{
    webm_part part;
    webm_part data;
    unsigned long name;
    unsigned long id;
    int open;

    while (webm_next(&in, &name, &part, &open) && !open) {
        if (name == WEBM_MORE) {
            data = webm_more(part, &id);
            if (id == 1UL) {
                *alpha = data;
            }
        }
        webm_past(&in, &part);
    }
}

static int webm_group(webm_read *r, webm_part in)
{
    webm_part part;
    webm_part block;
    webm_part alpha;
    unsigned long name;
    int open;

    block.p = 0;
    block.len = 0UL;
    alpha = block;
    while (webm_next(&in, &name, &part, &open) && !open) {
        if (name == WEBM_BLOCK) {
            block = part;
        } else if (name == WEBM_ADDITIONS) {
            webm_additions(part, &alpha);
        }
        webm_past(&in, &part);
    }
    return block.len == 0UL || webm_block(r, block, &alpha);
}

/* The file from one end to the other. What is in the segment and in its
   clusters is read as if it stood by itself: their ends need not be
   known. */
static void webm_all(webm_read *r, webm_part in)
{
    webm_part part;
    webm_part sub;
    webm_part none;
    unsigned long name;
    int open;
    int go = 1;

    none.p = 0;
    none.len = 0UL;
    while (go && webm_next(&in, &name, &part, &open)) {
        if (name == WEBM_SEGMENT || name == WEBM_CLUSTER) {
            continue;
        }
        if (open) {
            break; /* the end of it is missing */
        }
        switch (name) {
        case WEBM_INFO:
        case WEBM_TRACKS:
            sub = part;
            while (webm_next(&sub, &name, &part, &open) && !open) {
                if (name == WEBM_SCALE) {
                    double scale = webm_uint(&part) / WEBM_TICK;

                    r->scale = scale > 0.0 && scale <= 1e6 ? scale : 1.0;
                } else if (name == WEBM_ENTRY) {
                    webm_track(r, part);
                }
                webm_past(&sub, &part);
            }
            in.len -= (unsigned long)(sub.p - in.p) + sub.len;
            in.p = sub.p + sub.len;
            continue;
        case WEBM_TIME:
            r->time = webm_uint(&part);
            break;
        case WEBM_SIMPLE:
            go = webm_block(r, part, &none);
            break;
        case WEBM_GROUP:
            go = webm_group(r, part);
            break;
        default:
            break;
        }
        webm_past(&in, &part);
    }
}

webm *webm_open(const unsigned char *file, unsigned long len)
{
    webm_read r;
    webm_part in;

    if (len < 4UL || file[0] != 0x1aU || file[1] != 0x45U ||
        file[2] != 0xdfU || file[3] != 0xa3U) {
        return 0;
    }
    memset(&r, 0, sizeof(r));
    r.file = file;
    r.scale = 1.0;
    r.film = (webm *)calloc(1U, sizeof(*r.film));
    if (r.film == 0) {
        return 0;
    }
    in.p = file;
    in.len = len;
    webm_all(&r, in);
    if (r.film->count == 0UL) {
        webm_close(r.film);
        return 0;
    }
    if (r.lasts == 0UL) {
        const webm_piece *p = r.film->piece;

        r.lasts = r.film->count > 1UL
                      ? (p[r.film->count - 1UL].due - p[0].due) /
                            (r.film->count - 1UL)
                      : 0UL;
        r.lasts = r.lasts == 0UL ? WEBM_STEP : r.lasts;
    }
    r.film->length = r.film->piece[r.film->count - 1UL].due + r.lasts;
    return r.film;
}

void webm_close(webm *film)
{
    if (film != 0) {
        free(film->piece);
        free(film);
    }
}

/* ---- Its test ---- */

/* 16 x 12, two pictures of three bytes: the first with what shows through,
   the second 40 ticks after it. */
static const unsigned char webm_made[] = {
    0x1a, 0x45, 0xdf, 0xa3, 0x84, 0x42, 0x86, 0x81, 0x01, /* the head */
    0x18, 0x53, 0x80, 0x67, 0x01, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, /* the segment, until the end */
    0x15, 0x49, 0xa9, 0x66, 0x87, 0x2a, 0xd7, 0xb1, 0x83, 0x0f, 0x42,
    0x40, /* a tick is a millisecond */
    0x16, 0x54, 0xae, 0x6b, 0x98, 0xae, 0x96, 0xd7, 0x81, 0x01, 0x83,
    0x81, 0x01, 0x86, 0x85, 0x56, 0x5f, 0x56, 0x50, 0x39, 0xe0, 0x87,
    0xb0, 0x81, 0x10, 0xba, 0x82, 0x00, 0x0c, 0xec, /* the track */
    0x80, /* nothing */
    0x1f, 0x43, 0xb6, 0x75, 0xff, 0xe7, 0x81, 0x0a, /* a cluster, at 10 */
    0xa0, 0x95, 0xa1, 0x87, 0x81, 0x00, 0x00, 0x00, 0x11, 0x12, 0x13,
    0x75, 0xa1, 0x89, 0xa6, 0x87, 0xee, 0x81, 0x01, 0xa5, 0x82, 0x21,
    0x22, /* a picture, and what shows through */
    0xa3, 0x87, 0x81, 0x00, 0x28, 0x80, 0x31, 0x32, 0x33};

int webm_self_test(void)
{
    static unsigned char bad[sizeof(webm_made)];
    webm *film = webm_open(webm_made, sizeof(webm_made));
    unsigned long len = (unsigned long)sizeof(webm_made);
    unsigned long k;
    int rc = 0;

    if (film == 0) {
        return 1;
    }
    if (film->w != 16 || film->h != 12 || film->count != 2UL) {
        rc = 2;
    } else if (film->piece[0].due != 10UL || film->piece[1].due != 50UL ||
               film->length != 90UL) {
        rc = 3;
    } else if (film->piece[0].len != 3UL || film->piece[1].len != 3UL ||
               webm_made[film->piece[0].at] != 0x11U ||
               webm_made[film->piece[1].at] != 0x31U) {
        rc = 4;
    } else if (film->piece[0].alpha_len != 2UL ||
               webm_made[film->piece[0].alpha_at] != 0x21U ||
               film->piece[1].alpha_len != 0UL) {
        rc = 5;
    }
    webm_close(film);
    /* any byte of it may be wrong, and any of its end missing */
    for (k = 0UL; k < len; ++k) {
        memcpy(bad, webm_made, sizeof(bad));
        bad[k] ^= 0xffU;
        webm_close(webm_open(bad, len));
        webm_close(webm_open(webm_made, k));
    }
    return rc;
}
