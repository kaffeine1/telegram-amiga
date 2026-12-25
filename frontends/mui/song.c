/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Ogg Vorbis and FLAC files while they arrive: see song.h. The two formats
 * are as RFC 3533, the Vorbis I specification and RFC 9639 describe them.
 */

#include "song.h"

#include <stdlib.h>
#include <string.h>

#define SONG_LOST_MAX 65536UL /* bytes that are nothing before the music */
#define SONG_HEAD_MAX 1000000UL
#define SONG_FLAC_HEAD 16UL   /* a frame's header at the most */

static unsigned long song_le(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

int song_kind(const unsigned char *data, unsigned long len)
{
    return len < 4UL                        ? SONG_NONE
           : memcmp(data, "OggS", 4U) == 0 ? SONG_OGG
           : memcmp(data, "fLaC", 4U) == 0 ? SONG_FLAC
                                           : SONG_NONE;
}

static int song_add(song *s, unsigned long place)
{
    if (s->count == s->room) {
        unsigned long room = s->room != 0UL ? s->room * 2UL : 1024UL;
        song_point *more = (song_point *)realloc(
            s->point, (size_t)room * sizeof(*more));

        if (more == 0) {
            s->bad = 1;
            return 0;
        }
        s->point = more;
        s->room = room;
    }
    s->point[s->count].place = place;
    s->point[s->count++].begin = s->have;
    return 1;
}

void song_free(song *s)
{
    free(s->point);
    free(s->head);
    memset(s, 0, sizeof(*s));
}

/* Room for `len` bytes and the zeros behind them. */
static int song_room(unsigned char **buf, unsigned long *room,
                     unsigned long len)
{
    unsigned char *more;

    if (len <= *room) {
        return 1;
    }
    len += len / 2UL + 1024UL;
    more = (unsigned char *)realloc(*buf, (size_t)len);
    if (more == 0) {
        return 0;
    }
    *buf = more;
    *room = len;
    return 1;
}

/* ---- Ogg ---- */

/* The length of the page at p, 0 = not whole yet, or (bad) no page. */
static unsigned long song_page(const unsigned char *p, unsigned long left,
                               int *bad)
{
    unsigned long n = 27UL;
    unsigned long k;

    *bad = left >= 5UL && (memcmp(p, "OggS", 4U) != 0 || p[4] != 0U);
    if (*bad || left < 27UL || left < 27UL + p[26]) {
        return 0UL;
    }
    n += p[26];
    for (k = 0UL; k < p[26]; ++k) {
        n += p[27UL + k];
    }
    return n <= left ? n : 0UL;
}

/* The samples up to the end of the page, when a packet ends in it. */
static unsigned long song_page_end(const unsigned char *p)
{
    return song_le(p + 6) == 0xffffffffUL && song_le(p + 10) == 0xffffffffUL
               ? SONG_NOT_SAID
               : song_le(p + 6);
}

static unsigned long song_next_ogg(const song *s, const unsigned char *data,
                                   song_read *r, unsigned char **buf,
                                   unsigned long *room, unsigned long spare,
                                   unsigned long *end)
{
    song_read at = *r;
    unsigned long n = 0UL;

    for (;;) {
        const unsigned char *p;
        const unsigned char *body;
        int more = 1;
        int k;

        if (at.k >= s->count) {
            return 0UL; /* the rest of it has not come */
        }
        p = data + s->point[at.k].place;
        body = p + 27 + p[26];
        for (k = 0; k < at.seg; ++k) {
            body += p[27 + k];
        }
        if (at.fresh && at.seg == 0 && (p[5] & 1U) != 0U) {
            while (at.seg < (int)p[26] && more) {
                more = p[27 + at.seg] == 255U;
                body += p[27 + at.seg++];
            }
            at.fresh = more; /* a page that is nothing but the middle */
            more = 1;
        } else {
            at.fresh = 0;
        }
        while (at.seg < (int)p[26] && more) {
            unsigned long len = p[27 + at.seg++];

            if (!song_room(buf, room, n + len + spare)) {
                return 0UL;
            }
            memcpy(*buf + n, body, (size_t)len);
            body += len;
            n += len;
            more = len == 255UL;
        }
        k = at.seg;
        if (at.seg >= (int)p[26]) {
            ++at.k;
            at.seg = 0;
        }
        if (more) {
            continue; /* it goes on in the next page */
        }
        while (k < (int)p[26] && p[27 + k] == 255U) {
            ++k;
        }
        *end = k >= (int)p[26] ? song_page_end(p) : SONG_NOT_SAID;
        *r = at;
        if (n == 0UL) {
            continue; /* an empty one says nothing */
        }
        memset(*buf + n, 0, (size_t)spare);
        return n;
    }
}

/* The three packets before the music, once they are here. */
static void song_ogg_heads(song *s, const unsigned char *data)
{
    unsigned char *buf = 0;
    unsigned char *head = 0;
    unsigned long room = 0UL;
    unsigned long at = 0UL;
    unsigned long len[3];
    unsigned long end;
    unsigned long k;
    song_read r;
    int no;

    memset(&r, 0, sizeof(r));
    len[0] = len[1] = 0UL;
    for (no = 0; no < 3 && !s->bad; ++no) {
        unsigned char *more;

        len[no] = song_next_ogg(s, data, &r, &buf, &room, 0UL, &end);
        if (len[no] == 0UL) {
            break;
        }
        if (len[no] < 7UL || buf[0] != 1 + 2 * no ||
            memcmp(buf + 1, "vorbis", 6U) != 0 ||
            (no == 0 && len[0] < 30UL) || at + len[no] > SONG_HEAD_MAX) {
            s->bad = 1;
            break;
        }
        if (no == 0) {
            s->channels = buf[11];
            k = song_le(buf + 12);
            s->bad = s->channels < 1 || k < 4000UL || k > 200000UL;
            s->block = k; /* the rate, until all three are here */
        }
        more = (unsigned char *)realloc(head, (size_t)(at + len[no]));
        if (more == 0) {
            s->bad = 1;
            break;
        }
        head = more;
        memcpy(head + at, buf, (size_t)len[no]);
        at += len[no];
    }
    free(buf);
    if (no == 3 && !s->bad) {
        /* two packets fewer than there are, their lengths but the last */
        unsigned long tell = 1UL + len[0] / 255UL + 1UL + len[1] / 255UL + 1UL;

        s->head = (unsigned char *)malloc((size_t)(tell + at));
        if (s->head == 0) {
            s->bad = 1;
        } else {
            unsigned char *p = s->head;

            *p++ = 2U;
            for (no = 0; no < 2; ++no) {
                for (k = len[no]; k >= 255UL; k -= 255UL) {
                    *p++ = 255U;
                }
                *p++ = (unsigned char)k;
            }
            memcpy(p, head, (size_t)at);
            s->head_len = tell + at;
            s->rate = s->block;
            s->count = 0UL; /* the music begins with the next page */
            s->have = 0UL;
        }
    }
    free(head);
}

static void song_more_ogg(song *s, const unsigned char *data,
                          unsigned long len)
{
    while (!s->bad && s->at < len) {
        const unsigned char *p = data + s->at;
        int bad;
        unsigned long n = song_page(p, len - s->at, &bad);
        unsigned long end;

        if (bad) {
            ++s->at;
            s->bad = s->rate == 0UL && ++s->lost > SONG_LOST_MAX;
            continue;
        }
        if (n == 0UL) {
            return;
        }
        if (s->rate == 0UL && s->count == 0UL) {
            s->serial = song_le(p + 14);
        }
        if (song_le(p + 14) == s->serial) {
            end = song_page_end(p);
            if (!song_add(s, s->at)) {
                return;
            }
            if (s->rate == 0UL) {
                song_ogg_heads(s, data);
            } else if (end != SONG_NOT_SAID && end > s->have) {
                s->have = end;
            }
        }
        s->at += n;
    }
}

/* ---- FLAC ---- */

/* A frame's header at p: its samples, 0 = none; *begin = the first one. */
static unsigned long song_flac_head(const song *s, const unsigned char *p,
                                    unsigned long left, unsigned long *begin)
{
    static const unsigned short blocks[16] = {0,   192,  576,  1152, 2304, 4608,
                                              0,   0,    256,  512,  1024, 2048,
                                              4096, 8192, 16384, 32768U};
    unsigned long number;
    unsigned long block;
    unsigned int crc = 0U;
    unsigned long n = 4UL;
    unsigned long k;
    int size;
    int rate;
    int more = 0;
    int bit;

    if (left < 6UL || p[0] != 0xffU || (p[1] & 0xfeU) != 0xf8U ||
        (p[3] & 1U) != 0U || (p[3] >> 4) > 10U || ((p[3] >> 1) & 7U) == 3U) {
        return 0UL;
    }
    size = p[2] >> 4;
    rate = p[2] & 15;
    if (size == 0 || rate == 15) {
        return 0UL;
    }
    number = p[n++];
    if (number >= 0x80UL) { /* as UTF-8 writes a character */
        while (more < 7 && (number & (0x80UL >> more)) != 0UL) {
            ++more;
        }
        if (more < 2 || more > 7 || left < 5UL + (unsigned long)more) {
            return 0UL;
        }
        number &= 0x7fUL >> more;
        while (--more > 0) {
            if ((p[n] & 0xc0U) != 0x80U) {
                return 0UL;
            }
            number = (number << 6) | (p[n++] & 0x3fUL);
        }
    }
    if (left < n + 5UL) {
        return 0UL;
    }
    block = blocks[size];
    if (size == 6) {
        block = p[n++] + 1UL;
    } else if (size == 7) {
        block = ((unsigned long)p[n] << 8) + p[n + 1UL] + 1UL;
        n += 2UL;
    }
    n += rate == 12 ? 1UL : rate > 12 ? 2UL : 0UL;
    for (k = 0UL; k < n; ++k) {
        crc ^= p[k];
        for (bit = 0; bit < 8; ++bit) {
            crc = (crc << 1) ^ ((crc & 0x80U) != 0U ? 0x107U : 0U);
        }
    }
    if ((crc & 0xffU) != p[n]) {
        return 0UL;
    }
    *begin = (p[1] & 1U) != 0U ? number : number * s->block;
    return block;
}

/* What stands before the music; 0 = more of it is to come. */
static int song_flac_about(song *s, const unsigned char *data,
                           unsigned long len)
{
    int last = 0;

    if (s->at == 0UL) {
        s->at = 4UL;
    }
    while (!last) {
        const unsigned char *p = data + s->at;
        unsigned long n;

        if (len < s->at || len - s->at < 4UL) {
            return 0;
        }
        n = ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3];
        last = (p[0] & 0x80U) != 0U;
        if ((p[0] & 0x7fU) == 0U) {
            if (n != 34UL) {
                s->bad = 1;
                return 0;
            }
            if (len - s->at < 38UL) {
                return 0;
            }
            if (s->head == 0) {
                s->head = (unsigned char *)malloc(34U);
            }
            if (s->head == 0) {
                s->bad = 1;
                return 0;
            }
            p += 4;
            memcpy(s->head, p, 34U);
            s->head_len = 34UL;
            s->block = ((unsigned long)p[0] << 8) | p[1];
            s->least = ((unsigned long)p[4] << 16) |
                       ((unsigned long)p[5] << 8) | p[6];
            s->channels = ((p[12] >> 1) & 7) + 1;
            s->told = (p[13] & 15U) != 0U ? 0UL
                                          : ((unsigned long)p[14] << 24) |
                                                ((unsigned long)p[15] << 16) |
                                                ((unsigned long)p[16] << 8) |
                                                p[17];
        }
        if (last && len - s->at < 4UL + n) {
            return 0; /* looked at again, from the same place */
        }
        s->at += 4UL + n;
    }
    if (s->head == 0 || s->block < 16UL) {
        s->bad = 1;
        return 0;
    }
    s->rate = ((unsigned long)s->head[10] << 12) |
              ((unsigned long)s->head[11] << 4) | (s->head[12] >> 4);
    s->bad = s->rate < 4000UL || s->rate > 700000UL;
    s->scan = s->at;
    return !s->bad;
}

static void song_more_flac(song *s, const unsigned char *data,
                           unsigned long len, int all)
{
    unsigned long begin;
    unsigned long now;

    if (s->rate == 0UL && !song_flac_about(s, data, len)) {
        return;
    }
    while (!s->bad && s->at < len) {
        now = len - s->at < SONG_FLAC_HEAD && !all
                  ? 0UL
                  : song_flac_head(s, data + s->at, len - s->at, &begin);
        if (now == 0UL) {
            if (len - s->at < SONG_FLAC_HEAD && !all) {
                return;
            }
            ++s->at; /* no frame where one should be */
            s->scan = s->at;
            if (++s->lost > SONG_LOST_MAX) {
                s->bad = s->count == 0UL;
                s->lost = s->bad ? s->lost : 0UL;
            }
            continue;
        }
        if (s->scan <= s->at) {
            s->scan = s->at + (s->least > 10UL ? s->least : 10UL);
        }
        for (; s->scan + SONG_FLAC_HEAD <= len; ++s->scan) {
            if (data[s->scan] == 0xffU &&
                song_flac_head(s, data + s->scan, len - s->scan, &begin) !=
                    0UL &&
                begin == ((s->have + now) & 0xffffffffUL)) {
                break;
            }
        }
        if (s->scan + SONG_FLAC_HEAD > len) {
            if (!all) {
                return;
            }
            s->scan = len; /* the last one */
        }
        if (!song_add(s, s->at)) {
            return;
        }
        s->have += now;
        s->at = s->scan;
    }
}

/* ---- Both ---- */

void song_more(song *s, const unsigned char *data, unsigned long len, int all)
{
    if (s->kind == SONG_NONE) {
        s->kind = song_kind(data, len);
        s->bad = s->kind == SONG_NONE && (all || len >= 4UL);
    }
    if (s->kind == SONG_OGG) {
        song_more_ogg(s, data, len);
    } else if (s->kind == SONG_FLAC) {
        song_more_flac(s, data, len, all);
    }
    if (all) {
        s->bad |= s->rate == 0UL || s->count == 0UL;
        s->told = s->have;
    }
}

int song_from(const song *s, const unsigned char *data, unsigned long at,
              song_read *r)
{
    unsigned long low = 0UL;
    unsigned long high = s->count;

    memset(r, 0, sizeof(*r));
    while (high - low > 1UL) { /* the last one that begins there */
        unsigned long mid = low + (high - low) / 2UL;

        if (s->point[mid].begin <= at) {
            low = mid;
        } else {
            high = mid;
        }
    }
    /* A page says only where it ends: the one before has to be read. */
    while (s->kind == SONG_OGG && low > 0UL) {
        --low;
        if (song_page_end(data + s->point[low].place) != SONG_NOT_SAID) {
            break;
        }
    }
    r->k = low;
    r->fresh = low > 0UL;
    return low == 0UL;
}

unsigned long song_next(const song *s, const unsigned char *data,
                        song_read *r, unsigned char **buf,
                        unsigned long *room, unsigned long spare,
                        unsigned long *end)
{
    unsigned long n;

    if (s->kind == SONG_OGG) {
        return song_next_ogg(s, data, r, buf, room, spare, end);
    }
    if (r->k >= s->count) {
        return 0UL;
    }
    n = (r->k + 1UL < s->count ? s->point[r->k + 1UL].place : s->at) -
        s->point[r->k].place;
    if (!song_room(buf, room, n + spare)) {
        return 0UL;
    }
    memcpy(*buf, data + s->point[r->k].place, (size_t)n);
    memset(*buf + n, 0, (size_t)spare);
    ++r->k;
    *end = r->k < s->count ? s->point[r->k].begin : s->have;
    return n;
}
