/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Stickers and custom emoji that move: see moves.h. A mover is one document
 * at one size, a spot is a place it is seen at.
 */

#include "moves.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "film.h"
#include "lottie.h"
#include "puff.h"
#include "vp9.h"
#include "webp.h"
#include "webm.h"
#include "tg_gui_frontend.h"

#define MOVES_MAX 96
#define MOVES_SPOTS 96
#define MOVES_SIDE_MAX 256
#define MOVES_FRAMES_MAX 720UL
#define MOVES_FILMS 3 /* decoders at once: each takes some megabytes */
#define MOVES_GIFS 16 /* and of GIFs: a panel full of them */
#define MOVES_GIF_RATE 20UL /* pictures a second they are taken at */
#define MOVES_FILE_MAX (1024L * 1024L)
#define MOVES_JSON_MAX (2UL * 1024UL * 1024UL)

#define MOVES_SLICE 12UL   /* milliseconds of drawing before the window has
                              its turn again */
#define MOVES_AWAY 120UL   /* not called for so long: something else had the
                              time, and the stickers are not to blame */
#define MOVES_LOOK 1000UL  /* how long the pace is watched before it changes */
#define MOVES_HEAVY 350UL  /* of a second: too much */
#define MOVES_LIGHT 120UL  /* and little enough for more */
#define MOVES_CALM 3       /* seconds of that before more is tried */
#define MOVES_CALM_MAX 60
#define MOVES_ASK 200UL    /* a file on its way is asked for again */
#define MOVES_ASK_LONG 2000UL /* and one that may not move at all */
#define MOVES_SETTLE 100UL /* the view was painted twice within this: what is
                              under them is not looked for until it rests */
#define MOVES_PACES 4

/* Pictures a second; at the last pace the emoji in the words that are not
   all kept stand still. */
static const unsigned long moves_paces[MOVES_PACES] = {30UL, 15UL, 10UL,
                                                       10UL};

#define MOVER_ASKED 1 /* its file is not here */
#define MOVER_THERE 2
#define MOVER_BAD 3

typedef struct mover {
    int is; /* 0 = free */
    unsigned long id_hi;
    unsigned long id_lo;
    int w;
    int h;
    int what;           /* the most urgent of its places */
    int seen;           /* how many of them the last painting had */
    unsigned long used; /* moves.uses, when it was last seen */
    unsigned long ask;  /* the clock when its file is asked for again */
    char path[64];
    lottie *drawn;      /* it is one of these, while it is open */
    vp9 *film;
    webm *parts;
    film *gif;
    unsigned char *file;
    unsigned long frames; /* 0 = never opened yet */
    unsigned long rate;
    unsigned char **kept; /* its pictures, packed; 0 = not this one */
    unsigned long *kept_len;
    unsigned long bytes;
    int large;          /* a GIF: kept only while it is in sight */
    int narrow;         /* there is no room to keep them */
    unsigned long step; /* every how many pictures one is shown */
    long at;            /* the picture in `now`, -1 = none was made yet */
    unsigned char *now;
    int again;          /* the same is put on the screen some more times */
    int ended;          /* it moved once, and that was it */
    int still;          /* `file` is a picture, file_len long */
    unsigned long file_len;
    unsigned long due;
    unsigned long part; /* of a millisecond, in 1 / rate */
} mover;

typedef struct moves_place {
    int k; /* the mover */
    int panel;
    dv_cell at;
    dv_cell cut; /* what of it is in sight */
    long ink;    /* its colour when only its shape counts, or -1 */
    int dead;    /* what is under it could not be had */
    unsigned char *under; /* tight RGB, `cut` */
    unsigned char *over;  /* what shows through and the colours that are
                             added, 0 = nothing is over it */
} moves_place;

static struct {
    const moves_way *way; /* 0 = off */
    unsigned long room;
    unsigned long kept;
    unsigned long uses;
    mover m[MOVES_MAX];
    moves_place place[MOVES_SPOTS];
    int places;
    unsigned char *made; /* a picture being made, or put together */
    unsigned long made_size;
    unsigned char *plain;
    unsigned long plain_size;
    unsigned long rest;  /* the clock until the window has its turn */
    unsigned long last;  /* when the last turn ended */
    int ran;
    int pace;
    unsigned long since; /* the pace is watched from here on: */
    unsigned long spent;
    unsigned long shown;
    unsigned long late;
    int calm;
    int patience;
    unsigned long painted; /* when the view was, the last time */
    unsigned long settle;  /* it is being scrolled: until then they wait */
} moves;

static int moves_once; /* moves_loop's, whatever has begun or ended */

static long moves_from(unsigned long a, unsigned long b)
{
    unsigned long d = (a - b) & 0xffffffffUL; /* the clock may wrap */

    return d >= 0x80000000UL ? -(long)(0xffffffffUL - d) - 1L : (long)d;
}

/* ---- A picture, packed ----
   Runs with a head of two bytes: the kind above, and one less than how many
   pixels it is for. */

#define PACK_NOTHING 0U /* nothing is there */
#define PACK_ONE 1U     /* the same colour: four bytes */
#define PACK_FULL 2U    /* nothing shows through: three bytes each */
#define PACK_ANY 3U     /* four bytes each */
#define PACK_MOST 16384UL

static int moves_same(const unsigned char *a, const unsigned char *b)
{
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
}

/* The run at the beginning, and its kind. */
static unsigned long moves_run(const unsigned char *p, unsigned long pixels,
                               unsigned int *kind)
{
    unsigned long most = pixels < PACK_MOST ? pixels : PACK_MOST;
    unsigned long n = 1UL;

    if (p[0] == 0U) {
        *kind = PACK_NOTHING;
        while (n < most && p[4UL * n] == 0U) {
            ++n;
        }
        return n;
    }
    while (n < most && moves_same(p, p + 4UL * n)) {
        ++n;
    }
    if (n >= 3UL) {
        *kind = PACK_ONE;
        return n;
    }
    *kind = p[0] == 255U ? PACK_FULL : PACK_ANY;
    for (n = 1UL; n < most; ++n) {
        const unsigned char *q = p + 4UL * n;

        if (q[0] == 0U || (q[0] == 255U) != (*kind == PACK_FULL) ||
            (n + 2UL < most && moves_same(q, q + 4) &&
             moves_same(q, q + 8))) {
            break;
        }
    }
    return n;
}

static unsigned long moves_packed(const unsigned char *p,
                                  unsigned long pixels, unsigned char *out)
{
    unsigned long len = 0UL;

    while (pixels > 0UL) {
        unsigned int kind;
        unsigned long n = moves_run(p, pixels, &kind);
        unsigned long k;

        if (out != 0) {
            unsigned char *to = out + len;

            *to++ = (unsigned char)(kind << 6 | (n - 1UL) >> 8);
            *to++ = (unsigned char)((n - 1UL) & 255UL);
            if (kind == PACK_ONE) {
                memcpy(to, p, 4U);
            } else if (kind == PACK_ANY) {
                memcpy(to, p, (size_t)(4UL * n));
            } else if (kind == PACK_FULL) {
                for (k = 0UL; k < n; ++k, to += 3) {
                    to[0] = p[4UL * k + 1UL];
                    to[1] = p[4UL * k + 2UL];
                    to[2] = p[4UL * k + 3UL];
                }
            }
        }
        len += 2UL + (kind == PACK_ONE    ? 4UL
                      : kind == PACK_ANY  ? 4UL * n
                      : kind == PACK_FULL ? 3UL * n
                                          : 0UL);
        p += 4UL * n;
        pixels -= n;
    }
    return len;
}

unsigned char *moves_pack(const unsigned char *argb, unsigned long pixels,
                          unsigned long *len)
{
    unsigned char *out;

    *len = moves_packed(argb, pixels, 0);
    out = (unsigned char *)malloc((size_t)*len + 1U);
    if (out != 0) {
        (void)moves_packed(argb, pixels, out);
    }
    return out;
}

void moves_unpack(const unsigned char *packed, unsigned long len,
                  unsigned char *argb, unsigned long pixels)
{
    const unsigned char *end = packed + len;

    while (pixels > 0UL && end - packed >= 2) {
        unsigned int kind = packed[0] >> 6;
        unsigned long n =
            ((unsigned long)(packed[0] & 63U) << 8 | packed[1]) + 1UL;
        unsigned long k;

        packed += 2;
        n = n > pixels ? pixels : n;
        if (kind == PACK_NOTHING) {
            memset(argb, 0, (size_t)(4UL * n));
        } else if (kind == PACK_ONE) {
            for (k = 0UL; k < 4UL * n; k += 4UL) {
                argb[k] = packed[0];
                argb[k + 1UL] = packed[1];
                argb[k + 2UL] = packed[2];
                argb[k + 3UL] = packed[3];
            }
            packed += 4;
        } else if (kind == PACK_ANY) {
            memcpy(argb, packed, (size_t)(4UL * n));
            packed += 4UL * n;
        } else {
            for (k = 0UL; k < 4UL * n; k += 4UL, packed += 3) {
                argb[k] = 255U;
                argb[k + 1UL] = packed[0];
                argb[k + 2UL] = packed[1];
                argb[k + 3UL] = packed[2];
            }
        }
        argb += 4UL * n;
        pixels -= n;
    }
}

/* ---- Room ---- */

static unsigned char *moves_room(unsigned char **buf, unsigned long *size,
                                 unsigned long bytes)
{
    if (*size < bytes) {
        free(*buf);
        *buf = (unsigned char *)malloc((size_t)bytes);
        *size = *buf != 0 ? bytes : 0UL;
    }
    return *buf;
}

static unsigned long mover_pixels(const mover *m)
{
    return (unsigned long)m->w * (unsigned long)m->h;
}

/* What it is made from goes, what was made of it stays. */
static void mover_shut(mover *m)
{
    lottie_close(m->drawn);
    vp9_close(m->film);
    webm_close(m->parts);
    if (m->gif != 0) {
        film_close(m->gif);
    }
    free(m->file);
    m->gif = 0;
    m->drawn = 0;
    m->film = 0;
    m->parts = 0;
    m->file = 0;
    m->still = 0;
}

static void mover_unkeep(mover *m)
{
    unsigned long k;

    for (k = 0UL; m->kept != 0 && k < m->frames; ++k) {
        free(m->kept[k]);
        m->kept[k] = 0;
    }
    moves.kept -= m->bytes;
    m->bytes = 0UL;
}

static void mover_free(mover *m)
{
    mover_shut(m);
    mover_unkeep(m);
    free(m->kept);
    free(m->kept_len);
    free(m->now);
    memset(m, 0, sizeof(*m));
}

/* The pictures of the one out of sight for longest go. 0 = all that are kept
   are in sight. */
static int moves_forget(void)
{
    mover *oldest = 0;
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        mover *m = &moves.m[k];

        if (m->bytes != 0UL && m->seen == 0 &&
            (oldest == 0 || m->used < oldest->used)) {
            oldest = m;
        }
    }
    if (oldest != 0) {
        mover_unkeep(oldest);
    }
    return oldest != 0;
}

/* `now` is picture f of it: kept for the next round. */
static void mover_keep(mover *m, unsigned long f)
{
    unsigned long len;
    unsigned char *packed;

    if (m->narrow || m->kept[f] != 0) {
        return;
    }
    packed = moves_pack(m->now, mover_pixels(m), &len);
    while (packed != 0 && moves.kept + len > moves.room && moves_forget()) {
    }
    if (packed == 0 || moves.kept + len > moves.room) {
        free(packed);
        m->narrow = 1;
        if (m->film != 0 || m->gif != 0) { /* a film is made from its first picture on: some
                               of them save nothing */
            mover_unkeep(m);
        }
        return;
    }
    m->kept[f] = packed;
    m->kept_len[f] = len;
    m->bytes += len;
    moves.kept += len;
}

/* 1 = a round costs no more than copying. */
static int mover_whole(const mover *m)
{
    unsigned long k;

    if (m->kept == 0 || m->frames == 0UL || m->step == 0UL) {
        return 0;
    }
    for (k = 0UL; k < m->frames; k += m->step) {
        if (m->kept[k] == 0) {
            return 0;
        }
    }
    return 1;
}

/* ---- Its file ---- */

static unsigned char *moves_read(const char *path, unsigned long *len)
{
    FILE *file = fopen(path, "rb");
    unsigned char *data = 0;
    long size = -1L;

    if (file == 0) {
        return 0;
    }
    if (fseek(file, 0L, SEEK_END) == 0) {
        size = ftell(file);
    }
    if (size > 4L && size <= MOVES_FILE_MAX &&
        fseek(file, 0L, SEEK_SET) == 0) {
        data = (unsigned char *)malloc((size_t)size);
        if (data != 0 &&
            fread(data, 1U, (size_t)size, file) != (size_t)size) {
            free(data);
            data = 0;
        }
        *len = (unsigned long)size;
    }
    fclose(file);
    tg_gui_window_photo_cache_file_used(path);
    return data;
}

/* What a gzip file (RFC 1952) has inside, to be freed. 0 = it is not one. */
unsigned char *moves_gunzip(const unsigned char *p, unsigned long len,
                            unsigned long *got)
{
    unsigned long at = 10UL;
    unsigned long from;
    unsigned char *out;
    int k;

    if (len < 18UL || p[0] != 0x1fU || p[1] != 0x8bU || p[2] != 8U ||
        (p[3] & 0xe0U) != 0U) {
        return 0;
    }
    if ((p[3] & 4U) != 0U) {
        at += 2UL + p[10] + ((unsigned long)p[11] << 8);
    }
    for (k = 8; k <= 16; k += 8) { /* a name, a comment */
        if ((p[3] & k) != 0) {
            while (at < len && p[at] != 0U) {
                ++at;
            }
            ++at;
        }
    }
    at += (p[3] & 2U) != 0U ? 2UL : 0UL;
    *got = p[len - 4UL] | (unsigned long)p[len - 3UL] << 8 |
           (unsigned long)p[len - 2UL] << 16 |
           (unsigned long)p[len - 1UL] << 24;
    if (at + 8UL >= len || *got == 0UL || *got > MOVES_JSON_MAX) {
        return 0;
    }
    out = (unsigned char *)malloc((size_t)*got);
    from = len - 8UL - at;
    if (out != 0 && puff(out, got, p + at, &from) != 0) {
        free(out);
        out = 0;
    }
    return out;
}

static int moves_films_open(int gifs)
{
    int n = 0;
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        n += gifs ? moves.m[k].gif != 0 : moves.m[k].film != 0;
    }
    return n;
}

/* Picture f of a GIF, as much of it as fills the place, from its middle. */
static int mover_gif(mover *m, unsigned long f, unsigned char *argb)
{
    unsigned long at = f * 1000UL / m->rate;
    const unsigned char *rgb;
    int w;
    int h;
    int x;
    int y;

    if (at < film_at(m->gif)) {
        film_seek(m->gif, 0UL);
    }
    (void)film_step(m->gif, at);
    film_size(m->gif, &w, &h);
    if (w < 1 || h < 1) {
        return 0;
    }
    if ((long)w * m->h > (long)h * m->w) {
        w = (int)(((long)w * m->h + h - 1) / h);
        h = m->h;
    } else {
        h = (int)(((long)h * m->w + w - 1) / w);
        w = m->w;
    }
    rgb = w <= 4 * MOVES_SIDE_MAX && h <= 4 * MOVES_SIDE_MAX
              ? film_picture(m->gif, w, h)
              : 0;
    if (rgb == 0) {
        return 0;
    }
    rgb += 3L * ((long)((h - m->h) / 2) * w + (w - m->w) / 2);
    for (y = 0; y < m->h; ++y, rgb += 3 * (w - m->w)) {
        for (x = 0; x < m->w; ++x, rgb += 3, argb += 4) {
            argb[0] = 255U;
            argb[1] = rgb[0];
            argb[2] = rgb[1];
            argb[3] = rgb[2];
        }
    }
    return 1;
}

/* An open drawing holds some hundred kilobytes: a chat full of emoji would
   have dozens at once. Each is closed after its first round, and the next
   ones have their turn. */
static int moves_crowded(void)
{
    unsigned long bytes = 0UL;
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        if (moves.m[k].drawn != 0) {
            bytes += lottie_memory(moves.m[k].drawn);
        }
    }
    return bytes > moves.room;
}

/* 1 = open, 0 = not now, -1 = it cannot be played. */
static int mover_open(mover *m)
{
    unsigned long len = 0UL;
    unsigned long frames = 0UL;
    unsigned long rate = 0UL;

    if (m->drawn != 0 || m->film != 0 || m->gif != 0 || m->still) {
        return 1;
    }
    if (m->what == MOVES_EMOJI && moves_crowded()) {
        return 0;
    }
    m->file = moves_read(m->path, &len);
    if (m->file == 0) { /* taken away to make room: it comes once more */
        m->is = MOVER_ASKED;
        return 0;
    }
    if (m->file[0] == 0x1fU) {
        unsigned char *json = moves_gunzip(m->file, len, &len);

        m->drawn = json != 0 ? lottie_open(json, len) : 0;
        free(json);
        free(m->file);
        m->file = 0;
        if (m->drawn != 0) {
            frames = lottie_frames(m->drawn);
            rate = lottie_rate(m->drawn);
        }
    } else if (webp_is(m->file, len)) { /* a film of one picture */
        m->still = 1;
        m->file_len = len;
        frames = 1UL;
        rate = 30UL;
    } else if (len > 12UL && memcmp(m->file + 4, "ftyp", 4U) == 0) {
        free(m->file);
        m->file = 0;
        if (moves_films_open(1) >= MOVES_GIFS) {
            return 0;
        }
        m->gif = film_open(m->path);
        m->large = 1;
        if (m->gif != 0) {
            rate = MOVES_GIF_RATE;
            frames = (film_length(m->gif) * rate + 999UL) / 1000UL;
            frames = frames < 1UL                ? 1UL
                     : frames > MOVES_FRAMES_MAX ? MOVES_FRAMES_MAX
                                                 : frames;
        }
    } else {
        if (moves_films_open(0) >= MOVES_FILMS) {
            mover_shut(m);
            return 0;
        }
        m->parts = webm_open(m->file, len);
        m->film = m->parts != 0 ? vp9_open(m->file, m->parts) : 0;
        if (m->film != 0) {
            frames = m->parts->count;
            rate = (frames * 1000UL + m->parts->length / 2UL) /
                   m->parts->length;
        }
    }
    rate = rate < 1UL ? 1UL : rate > 60UL ? 60UL : rate;
    if (frames == 0UL || frames > MOVES_FRAMES_MAX ||
        (m->frames != 0UL && m->frames != frames)) {
        return -1;
    }
    if (m->kept == 0) {
        m->kept = (unsigned char **)calloc((size_t)frames, sizeof(*m->kept));
        m->kept_len =
            (unsigned long *)calloc((size_t)frames, sizeof(*m->kept_len));
        if (m->kept == 0 || m->kept_len == 0) {
            free(m->kept);
            free(m->kept_len);
            m->kept = 0;
            m->kept_len = 0;
            return -1;
        }
    }
    m->frames = frames;
    m->rate = rate;
    return 1;
}

/* ---- Movers ---- */

static mover *mover_find(unsigned long id_hi, unsigned long id_lo, int w,
                         int h)
{
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        mover *m = &moves.m[k];

        if (m->is != 0 && m->id_lo == id_lo && m->id_hi == id_hi &&
            m->w == w && m->h == h) {
            return m;
        }
    }
    return 0;
}

/* A free one, or the one out of sight for longest. */
static mover *mover_new(void)
{
    mover *best = 0;
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        mover *m = &moves.m[k];

        if (m->is == 0) {
            return m;
        }
        if (m->seen == 0 && (best == 0 || m->used < best->used)) {
            best = m;
        }
    }
    if (best != 0) {
        mover_free(best);
    }
    return best;
}

static unsigned long mover_step(const mover *m)
{
    unsigned long pace = moves_paces[moves.pace];
    unsigned long step = (m->rate + pace / 2UL) / pace;

    return step < 1UL ? 1UL : step;
}

static int mover_now(mover *m)
{
    if (m->now == 0) {
        m->now = (unsigned char *)malloc((size_t)(4UL * mover_pixels(m)));
    }
    return m->now != 0;
}

/* Its next picture into `now`. 1 = it is another one, 0 = it looks the same,
   -1 = there is none now. */
static int mover_next(mover *m)
{
    unsigned long bytes = 4UL * mover_pixels(m);
    unsigned long f;
    int changed = 1;
    int rc;

    if (m->frames == 0UL && (rc = mover_open(m)) != 1) {
        return rc < 0 ? -2 : -1;
    }
    if (m->at < 0L) {
        m->step = mover_step(m);
        f = 0UL;
    } else {
        unsigned long step = mover_step(m);

        if (step > m->step && !mover_whole(m)) {
            m->step = step; /* less to do, at once */
        }
        f = ((unsigned long)m->at / m->step + 1UL) * m->step;
        if (f >= m->frames &&
            (m->what == MOVES_FACE || m->frames == 1UL ||
             (m->what == MOVES_STICKER && moves_once))) {
            if (m->again == 0) {
                m->ended = 1;
                mover_shut(m);
            }
            return 0;
        }
        if (f >= m->frames) { /* round again */
            f = 0UL;
            if (mover_whole(m)) {
                mover_shut(m);
            }
            m->step = step < m->step ? step : m->step;
        }
    }
    if (!mover_now(m)) {
        return -1;
    }
    if (m->kept[f] != 0) {
        const unsigned char *was = m->at >= 0L ? m->kept[m->at] : 0;

        changed = was == 0 || m->kept_len[f] != m->kept_len[m->at] ||
                  memcmp(was, m->kept[f], (size_t)m->kept_len[f]) != 0;
        if (changed) {
            moves_unpack(m->kept[f], m->kept_len[f], m->now,
                         mover_pixels(m));
        }
    } else {
        rc = mover_open(m);
        if (rc != 1) {
            return rc < 0 ? -2 : -1;
        }
        if (moves_room(&moves.made, &moves.made_size, bytes) == 0) {
            return -1;
        }
        if (m->drawn != 0 && !lottie_draw(m->drawn, f, m->w, m->h,
                                          moves.made)) {
            return -1; /* no memory now */
        }
        if (m->still && !webp_draw(m->file, m->file_len, m->w, m->h,
                                   moves.made)) {
            return -2;
        }
        if (m->film != 0 && !vp9_draw(m->film, f, m->w, m->h, moves.made)) {
            return m->at < 0L ? -2 : -1;
        }
        if (m->gif != 0 && !mover_gif(m, f, moves.made)) {
            return m->at < 0L ? -2 : -1;
        }
        changed = m->at < 0L || memcmp(m->now, moves.made, (size_t)bytes);
        if (changed) {
            memcpy(m->now, moves.made, (size_t)bytes);
        }
        mover_keep(m, f);
    }
    m->at = (long)f;
    return changed != 0;
}

/* ---- Where they are ---- */

static void place_free(moves_place *p)
{
    free(p->under);
    free(p->over);
    p->under = 0;
    p->over = 0;
}

void moves_paint(void)
{
    int k;

    for (k = 0; k < moves.places; ++k) {
        place_free(&moves.place[k]);
    }
    moves.places = 0;
    for (k = 0; k < MOVES_MAX; ++k) {
        moves.m[k].seen = 0;
    }
    if (moves.way != 0) {
        unsigned long now = moves.way->clock();

        moves.settle = moves_from(now, moves.painted) < (long)MOVES_SETTLE
                           ? now + MOVES_SETTLE
                           : now;
        moves.painted = now;
    }
}

void moves_spot(const dv_canvas *c, int what, unsigned long id_hi,
                unsigned long id_lo, int x, int y, int w, int h, long ink)
{
    moves_place *p;
    mover *m;

    if (moves.way == 0 || (id_hi | id_lo) == 0UL || w < 1 || h < 1 ||
        w > MOVES_SIDE_MAX || h > MOVES_SIDE_MAX ||
        moves.places == MOVES_SPOTS || !dv_seen(c, x, y, w, h)) {
        return;
    }
    m = mover_find(id_hi, id_lo, w, h);
    if (m == 0) {
        m = mover_new();
        if (m == 0) {
            return;
        }
        m->is = MOVER_ASKED;
        m->id_hi = id_hi;
        m->id_lo = id_lo;
        m->w = w;
        m->h = h;
        m->at = -1L;
        m->ask = moves.way->clock();
    }
    if (m->seen == 0) {
        m->what = what;
        if (moves.uses - m->used > 1UL) { /* it was out of sight */
            m->due = moves.way->clock();
        }
    }
    m->what = what < m->what ? what : m->what;
    ++m->seen;
    m->used = moves.uses;
    p = &moves.place[moves.places++];
    memset(p, 0, sizeof(*p));
    p->k = (int)(m - moves.m);
    p->panel = what == MOVES_PANEL;
    p->ink = ink;
    p->at.x = x;
    p->at.y = y;
    p->at.w = w;
    p->at.h = h;
    p->cut.x = x < c->clip_x ? c->clip_x : x;
    p->cut.y = y < c->clip_y ? c->clip_y : y;
    x += w;
    y += h;
    x = x > c->clip_x + c->clip_w ? c->clip_x + c->clip_w : x;
    y = y > c->clip_y + c->clip_h ? c->clip_y + c->clip_h : y;
    p->cut.w = x - p->cut.x;
    p->cut.h = y - p->cut.y;
}

const unsigned char *moves_picture(unsigned long id_hi, unsigned long id_lo,
                                   int w, int h)
{
    mover *m = moves.way != 0 ? mover_find(id_hi, id_lo, w, h) : 0;

    if (m == 0 || m->is != MOVER_THERE || m->at < 0L) {
        return 0;
    }
    if (m->now == 0) { /* back in sight: where it was, or from the start */
        if (m->kept[m->at] == 0 || !mover_now(m)) {
            m->at = -1L;
            m->ended = 0;
            return 0;
        }
        moves_unpack(m->kept[m->at], m->kept_len[m->at], m->now,
                     mover_pixels(m));
    }
    return m->now;
}

int moves_ended(unsigned long id_hi, unsigned long id_lo)
{
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        const mover *m = &moves.m[k];

        if (m->is != 0 && m->id_lo == id_lo && m->id_hi == id_hi &&
            (m->ended || m->is == MOVER_BAD)) {
            return 1;
        }
    }
    return 0;
}

void moves_again(unsigned long id_hi, unsigned long id_lo)
{
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        mover *m = &moves.m[k];

        if (m->is == MOVER_THERE && m->id_lo == id_lo && m->id_hi == id_hi) {
            m->ended = 0;
            m->at = -1L;
            m->due = moves.way->clock();
        }
    }
}

int moves_seen(unsigned long id_hi, unsigned long id_lo)
{
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        const mover *m = &moves.m[k];

        if (m->is != 0 && m->seen != 0 && m->id_lo == id_lo &&
            m->id_hi == id_hi) {
            return 1;
        }
    }
    return 0;
}

const unsigned char *moves_plain(int as, int w, int h)
{
    unsigned long bytes = 4UL * (unsigned long)w * (unsigned long)h;
    unsigned long k;

    if (moves_room(&moves.plain, &moves.plain_size, bytes) == 0) {
        return 0;
    }
    memset(moves.plain, as == MOVES_AS_WHITE ? 255 : 0, (size_t)bytes);
    for (k = 0UL; as == MOVES_AS_BLACK && k < bytes; k += 4UL) {
        moves.plain[k] = 255U;
    }
    return moves.plain;
}

static unsigned long cell_area(const dv_cell *c)
{
    return (unsigned long)c->w * (unsigned long)c->h;
}

static dv_cell cell_both(const dv_cell *a, const dv_cell *b)
{
    dv_cell c;
    int right = a->x + a->w > b->x + b->w ? a->x + a->w : b->x + b->w;
    int foot = a->y + a->h > b->y + b->h ? a->y + a->h : b->y + b->h;

    c.x = a->x < b->x ? a->x : b->x;
    c.y = a->y < b->y ? a->y : b->y;
    c.w = right - c.x;
    c.h = foot - c.y;
    return c;
}

int moves_outside(const dv_cell *r, const dv_cell *hole, dv_cell *out)
{
    int right = r->x + r->w;
    int foot = r->y + r->h;
    int x0 = hole->x > r->x ? hole->x : r->x;
    int y0 = hole->y > r->y ? hole->y : r->y;
    int x1 = hole->x + hole->w < right ? hole->x + hole->w : right;
    int y1 = hole->y + hole->h < foot ? hole->y + hole->h : foot;
    int n = 0;

    if (x0 >= x1 || y0 >= y1) {
        out[0] = *r;
        return 1;
    }
    if (y0 > r->y) { /* over it, under it, left and right */
        out[n] = *r;
        out[n++].h = y0 - r->y;
    }
    if (y1 < foot) {
        out[n] = *r;
        out[n].y = y1;
        out[n++].h = foot - y1;
    }
    if (x0 > r->x) {
        out[n].x = r->x;
        out[n].y = y0;
        out[n].w = x0 - r->x;
        out[n++].h = y1 - y0;
    }
    if (x1 < right) {
        out[n].x = x1;
        out[n].y = y0;
        out[n].w = right - x1;
        out[n++].h = y1 - y0;
    }
    return n;
}

/* What is under a place and what is over it, from the part `at` of the view
   as it looks with nothing there, with black and with white. What is over it
   takes some of what is below away and adds colours of its own: with black
   only those are seen, and how far white is from it says how much of a
   sticker gets through. */
static void place_take(moves_place *p, const dv_cell *at,
                       const unsigned char *rgb)
{
    unsigned long all = 3UL * cell_area(at);
    unsigned long n = cell_area(&p->cut);
    unsigned char *under = (unsigned char *)malloc((size_t)(3UL * n));
    unsigned char *over = (unsigned char *)malloc((size_t)(4UL * n));
    int covered = 0;
    int y;
    int x;

    p->under = under;
    p->over = over;
    if (under == 0 || over == 0) {
        place_free(p);
        p->dead = 1;
        return;
    }
    for (y = 0; y < p->cut.h; ++y) {
        const unsigned char *none =
            rgb + 3UL * ((unsigned long)(p->cut.y - at->y + y) *
                             (unsigned long)at->w +
                         (unsigned long)(p->cut.x - at->x));
        const unsigned char *black = none + all;
        const unsigned char *white = black + all;

        memcpy(under, none, 3U * (size_t)p->cut.w);
        under += 3 * p->cut.w;
        for (x = 0; x < p->cut.w; ++x, over += 4, black += 3, white += 3) {
            int far = ((int)white[0] + white[1] + white[2] - black[0] -
                       black[1] - black[2] + 1) / 3;

            far = far < 0 ? 0 : far > 252 ? 255 : far;
            over[0] = (unsigned char)far;
            over[1] = black[0];
            over[2] = black[1];
            over[3] = black[2];
            covered |= far != 255;
        }
    }
    if (!covered) {
        free(p->over);
        p->over = 0;
    }
}

/* The same for this one and for those near it that need it too: the emoji of
   some words cost no more than one of them. */
static void places_look(moves_place *first)
{
    dv_cell at = first->cut;
    unsigned long sum = cell_area(&at);
    unsigned char *rgb;
    unsigned char in[MOVES_SPOTS];
    int ok;
    int k;

    memset(in, 0, sizeof(in));
    for (k = 0; k < moves.places; ++k) {
        moves_place *p = &moves.place[k];
        dv_cell both = cell_both(&at, &p->cut);

        if (p == first) {
            in[k] = 1U;
        } else if (p->under == 0 && !p->dead && p->panel == first->panel &&
                   both.w <= 512 && both.h <= 512 &&
                   cell_area(&both) <=
                       2UL * (sum + cell_area(&p->cut)) + 4096UL) {
            in[k] = 1U;
            at = both;
            sum += cell_area(&p->cut);
        }
    }
    rgb = (unsigned char *)malloc((size_t)(9UL * cell_area(&at)));
    ok = rgb != 0;
    for (k = MOVES_AS_NONE; ok && k <= MOVES_AS_WHITE; ++k) {
        ok = moves.way->look(&at, first->panel, k,
                             rgb + (unsigned long)k * 3UL * cell_area(&at));
    }
    for (k = 0; k < moves.places; ++k) {
        if (in[k] && ok) {
            place_take(&moves.place[k], &at, rgb);
        } else if (in[k]) {
            moves.place[k].dead = 1;
        }
    }
    free(rgb);
}

#define MOVES_255(v) (((v) + 127) / 255)

/* The picture between what is under it and what is over it. */
static void place_show(moves_place *p, const mover *m)
{
    unsigned char *out;
    const unsigned char *under;
    const unsigned char *over;
    int x;
    int y;
    int k;

    if (p->under == 0 && !p->dead) {
        places_look(p);
    }
    out = moves_room(&moves.made, &moves.made_size,
                     4UL * cell_area(&p->cut));
    if (p->under == 0 || out == 0) {
        return;
    }
    under = p->under;
    over = p->over;
    for (y = 0; y < p->cut.h; ++y) {
        const unsigned char *s =
            m->now + 4UL * ((unsigned long)(p->cut.y - p->at.y + y) *
                                (unsigned long)m->w +
                            (unsigned long)(p->cut.x - p->at.x));

        for (x = 0; x < p->cut.w; ++x, s += 4, under += 3, out += 4) {
            int a = s[0];
            int ink[3];

            ink[0] = p->ink < 0L ? s[1] : (int)(p->ink >> 16 & 255L);
            ink[1] = p->ink < 0L ? s[2] : (int)(p->ink >> 8 & 255L);
            ink[2] = p->ink < 0L ? s[3] : (int)(p->ink & 255L);
            out[0] = 255U;
            if (a != 0 && over != 0 && over[0] != 255U) {
                for (k = 0; k < 3; ++k) {
                    int v = over[k + 1] + MOVES_255(ink[k] * over[0]);

                    ink[k] = v > 255 ? 255 : v;
                }
            }
            for (k = 0; k < 3; ++k) {
                out[k + 1] = (unsigned char)(
                    a == 0     ? under[k]
                    : a == 255 ? ink[k]
                               : MOVES_255(ink[k] * a +
                                           under[k] * (255 - a)));
            }
            over += over != 0 ? 4 : 0;
        }
    }
    moves.way->show(&p->cut, p->panel, moves.made, 4 * p->cut.w);
}

/* ---- Their turn ---- */

void moves_begin(const moves_way *way, unsigned long room)
{
    moves_end();
    moves.way = way;
    moves.room = room;
    moves.patience = MOVES_CALM;
    moves.painted = way->clock() - 2UL * MOVES_SETTLE;
    moves.settle = moves.painted;
}

void moves_end(void)
{
    int k;

    moves_paint();
    for (k = 0; k < MOVES_MAX; ++k) {
        mover_free(&moves.m[k]);
    }
    free(moves.made);
    free(moves.plain);
    memset(&moves, 0, sizeof(moves));
}

void moves_beat(void)
{
    unsigned long now;
    int k;

    if (moves.way == 0) {
        return;
    }
    now = moves.way->clock();
    for (k = 0; k < MOVES_MAX; ++k) {
        mover *m = &moves.m[k];
        int is;

        if (m->is == MOVER_THERE && m->seen == 0) {
            mover_shut(m);
            if (m->large) {
                mover_unkeep(m);
            }
            free(m->now);
            m->now = 0;
            m->narrow = 0;
            if (m->ended && m->frames > 1UL) {
                m->ended = 0;
                m->at = -1L;
            }
        }
        if (m->is != MOVER_ASKED || m->seen == 0 ||
            moves_from(now, m->ask) < 0L) {
            continue;
        }
        is = moves.way->file(m->id_hi, m->id_lo, m->path, sizeof(m->path));
        m->ask = now + (is == 1 ? MOVES_ASK : MOVES_ASK_LONG);
        if (is == 2) {
            m->is = MOVER_THERE;
            m->due = now;
        }
    }
    ++moves.uses;
}

void moves_loop(int on)
{
    moves_once = !on;
}

int moves_any(void)
{
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        if (moves.m[k].seen != 0 && moves.m[k].is == MOVER_THERE &&
            !moves.m[k].ended) {
            return 1;
        }
    }
    return 0;
}

int moves_pace(void)
{
    return (int)moves_paces[moves.pace];
}

unsigned long moves_kept(void)
{
    return moves.kept;
}

/* It has a turn when its time comes. */
static int mover_plays(const mover *m)
{
    return m->is == MOVER_THERE && m->seen != 0 && !m->ended &&
           (moves.pace < MOVES_PACES - 1 || m->what != MOVES_EMOJI ||
            mover_whole(m));
}

/* The most urgent of those due, 0 = none is; *wait = how long until one
   is. */
static mover *moves_due(unsigned long now, unsigned long *wait)
{
    mover *best = 0;
    int k;

    for (k = 0; k < MOVES_MAX; ++k) {
        mover *m = &moves.m[k];
        long in = moves_from(m->due, now);

        if (!mover_plays(m)) {
            continue;
        }
        if (in > 0L) {
            *wait = (unsigned long)in < *wait ? (unsigned long)in : *wait;
        } else if (best == 0 || m->what < best->what ||
                   (m->what == best->what &&
                    moves_from(m->due, best->due) < 0L)) {
            best = m;
        }
    }
    return best;
}

static void mover_turn(mover *m, unsigned long now, int away)
{
    unsigned long lasts;
    int rc = mover_next(m);
    int k;

    if (rc == -2) {
        mover_shut(m);
        m->is = MOVER_BAD;
        moves.way->bad(m->id_hi, m->id_lo);
        return;
    }
    if (rc < 0) {
        m->due = now + MOVES_ASK;
        return;
    }
    m->again = rc > 0 ? 3 : m->again;
    if (m->again > 0) {
        /* the system may leave out what is drawn while it puts the windows
           together: before it stands still it is drawn again */
        --m->again;
        for (k = 0; k < moves.places; ++k) {
            if (&moves.m[moves.place[k].k] == m) {
                place_show(&moves.place[k], m);
            }
        }
    }
    lasts = m->step * 1000UL + m->part;
    m->part = lasts % m->rate;
    lasts /= m->rate;
    ++moves.shown;
    if (moves_from(now, m->due) > (long)lasts) { /* it goes slower, rather
                                                    than leave some out */
        moves.late += !away;
        m->due = now;
        m->part = 0UL;
    }
    m->due += lasts;
}

/* Too much time went into them, or there is some to spare. */
static void moves_watch(unsigned long now)
{
    unsigned long all = (unsigned long)moves_from(now, moves.since);
    unsigned long load;

    if (all < MOVES_LOOK) {
        return;
    }
    load = moves.spent * 1000UL / all;
    if (load > MOVES_HEAVY || moves.late * 4UL > moves.shown) {
        if (moves.pace < MOVES_PACES - 1) {
            ++moves.pace;
            moves.patience *= 2;
            moves.patience = moves.patience > MOVES_CALM_MAX
                                 ? MOVES_CALM_MAX
                                 : moves.patience;
        }
        moves.calm = 0;
    } else if (load < MOVES_LIGHT && moves.late == 0UL) {
        if (++moves.calm >= moves.patience && moves.pace > 0) {
            --moves.pace;
            moves.calm = 0;
        } else if (moves.pace == 0 && moves.calm >= MOVES_CALM_MAX) {
            moves.patience = MOVES_CALM;
        }
    } else {
        moves.calm = 0;
    }
    moves.since = now;
    moves.spent = 0UL;
    moves.shown = 0UL;
    moves.late = 0UL;
}

unsigned long moves_turn(void)
{
    unsigned long wait = 1000UL;
    unsigned long from;
    unsigned long now;
    mover *m;
    int away;

    if (moves.way == 0) {
        return wait;
    }
    from = now = moves.way->clock();
    if (moves_from(moves.settle, now) > 0L) {
        return (unsigned long)moves_from(moves.settle, now);
    }
    if (moves.ran && moves_from(moves.rest, now) > 0L) {
        return (unsigned long)moves_from(moves.rest, now);
    }
    away = !moves.ran || moves_from(now, moves.last) > (long)MOVES_AWAY;
    if (away) {
        moves.since = now;
        moves.spent = 0UL;
        moves.shown = 0UL;
        moves.late = 0UL;
    }
    while (moves_from(now, from) < (long)MOVES_SLICE &&
           (m = moves_due(now, &wait)) != 0) {
        mover_turn(m, now, away);
        now = moves.way->clock();
    }
    moves.spent += (unsigned long)moves_from(now, from);
    moves_watch(now);
    /* the window has as much time as they had */
    moves.rest = now + (unsigned long)moves_from(now, from);
    moves.last = now;
    moves.ran = 1;
    if (moves_due(now, &wait) != 0) {
        wait = 0UL;
    }
    from = (unsigned long)moves_from(moves.rest, now);
    return wait > from ? wait : from;
}
