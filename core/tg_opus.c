/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Ogg Opus (RFC 3533 and RFC 7845) for voice messages: see tg_opus.h. The
 * file comes from other people: every length in it is checked against what
 * is there before it is used.
 */

#include "tg_opus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "opus.h"

#define OGG_HEAD 27UL       /* a page before its table of lengths */
#define OGG_PACKET_MAX 8192UL /* far above what Opus makes for one channel */

struct tg_opus_file {
    const unsigned char *data;
    unsigned long len;
    OpusDecoder *decoder;
    long rate;
    unsigned long next;   /* where the next page is looked for */
    unsigned long serial;
    const unsigned char *table; /* this page's lengths... */
    unsigned int lengths;
    unsigned int at;            /* ...the next of them... */
    const unsigned char *body;  /* ...and its bytes */
    int ends;
    unsigned long pre;    /* samples at the start not to be heard */
    unsigned long skip;   /* of them, how many are still to come */
    unsigned long total;
    unsigned long given;
    unsigned char packet[OGG_PACKET_MAX];
};

static unsigned long ogg_u32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* The size of the page at `at`, 0 = there is none whole. */
static unsigned long ogg_page_size(const unsigned char *data,
                                   unsigned long len, unsigned long at)
{
    unsigned long size;
    unsigned int k;

    if (at > len || len - at < OGG_HEAD ||
        memcmp(data + at, "OggS", 4U) != 0 || data[at + 4UL] != 0U) {
        return 0UL;
    }
    size = OGG_HEAD + data[at + 26UL];
    if (len - at < size) {
        return 0UL;
    }
    for (k = 0U; k < data[at + 26UL]; ++k) {
        size += data[at + OGG_HEAD + k];
    }
    return size <= len - at ? size : 0UL;
}

/* On to the next page of the stream; 0 = there is none. */
static int ogg_page(tg_opus_file *f)
{
    while (f->next < f->len) {
        unsigned long at = f->next;
        unsigned long size = ogg_page_size(f->data, f->len, at);

        if (size == 0UL) { /* not here: the next "O" */
            const unsigned char *o = (const unsigned char *)memchr(
                f->data + at + 1UL, 'O', (size_t)(f->len - at - 1UL));

            if (o == 0) {
                break;
            }
            f->next = (unsigned long)(o - f->data);
            continue;
        }
        f->next = at + size;
        if (f->serial != 0UL && ogg_u32(f->data + at + 14UL) != f->serial) {
            continue;
        }
        f->serial = ogg_u32(f->data + at + 14UL);
        f->lengths = f->data[at + 26UL];
        f->table = f->data + at + OGG_HEAD;
        f->body = f->table + f->lengths;
        f->at = 0U;
        return 1;
    }
    f->next = f->len;
    return 0;
}

/* The next packet and its length; 0 = the end. One with no end, or too long
   to be Opus, is passed over. */
static const unsigned char *ogg_packet(tg_opus_file *f, unsigned long *len)
{
    for (;;) {
        unsigned long n = 0UL;
        int whole = 0;
        int fits = 1;

        while (!whole) {
            unsigned int piece;

            if (f->at >= f->lengths && !ogg_page(f)) {
                return 0;
            }
            if (f->at >= f->lengths) {
                continue; /* a page with nothing in it */
            }
            piece = f->table[f->at++];
            if (n + piece <= OGG_PACKET_MAX) {
                memcpy(f->packet + n, f->body, piece);
                n += piece;
            } else {
                fits = 0;
            }
            f->body += piece;
            whole = piece < 255U;
        }
        if (fits) {
            *len = n;
            return f->packet;
        }
    }
}

/* The number of 48 kHz samples up to the last page's end. */
static unsigned long ogg_last_granule(const unsigned char *data,
                                      unsigned long len, unsigned long serial)
{
    unsigned long at;

    for (at = len < OGG_HEAD ? 0UL : len - OGG_HEAD + 1UL; at-- > 0UL;) {
        if (data[at] == 'O' && ogg_page_size(data, len, at) != 0UL &&
            ogg_u32(data + at + 14UL) == serial) {
            unsigned long lo = ogg_u32(data + at + 6UL);
            unsigned long hi = ogg_u32(data + at + 10UL);

            if (hi == 0UL) {
                return lo; /* 24 hours fit */
            }
            if (hi != 0xffffffffUL) {
                return 0UL;
            } /* no packet ends in it: the one before */
        }
    }
    return 0UL;
}

tg_opus_file *tg_opus_open(const unsigned char *data, unsigned long len,
                           long rate)
{
    tg_opus_file *f;
    const unsigned char *p;
    unsigned long n = 0UL;
    unsigned long last;
    long gain;
    int err = 0;

    if (data == 0 || len < OGG_HEAD) {
        return 0;
    }
    f = (tg_opus_file *)malloc(sizeof(*f));
    if (f == 0) {
        return 0;
    }
    memset(f, 0, sizeof(*f));
    f->data = data;
    f->len = len;
    f->rate = rate;
    p = ogg_packet(f, &n);
    if (p == 0 || n < 19UL || memcmp(p, "OpusHead", 8U) != 0 ||
        (p[8] & 0xf0U) != 0U || p[9] < 1U || p[9] > 2U || p[18] != 0U) {
        free(f);
        return 0;
    }
    f->skip = (unsigned long)p[10] | ((unsigned long)p[11] << 8);
    gain = (long)p[16] | ((long)p[17] << 8);
    gain = gain >= 32768L ? gain - 65536L : gain;
    last = ogg_last_granule(data, len, f->serial);
    f->total = last > f->skip ? (last - f->skip) / (48000UL / rate) : 0UL;
    f->skip /= 48000UL / (unsigned long)rate;
    f->pre = f->skip;
    p = ogg_packet(f, &n); /* the tags: nothing in them for us */
    f->decoder = p != 0 && n >= 8UL && memcmp(p, "OpusTags", 8U) == 0
                     ? opus_decoder_create((opus_int32)rate, 1, &err)
                     : 0;
    if (f->decoder == 0 || err != OPUS_OK) {
        tg_opus_close(f);
        return 0;
    }
    if (gain != 0L) {
        (void)opus_decoder_ctl(f->decoder, OPUS_SET_GAIN((opus_int32)gain));
    }
    return f;
}

void tg_opus_close(tg_opus_file *f)
{
    if (f != 0) {
        if (f->decoder != 0) {
            opus_decoder_destroy(f->decoder);
        }
        free(f);
    }
}

unsigned long tg_opus_total(const tg_opus_file *f)
{
    return f->total;
}

long tg_opus_read(tg_opus_file *f, short *pcm)
{
    const unsigned char *p;
    unsigned long n;

    while (!f->ends && (p = ogg_packet(f, &n)) != 0) {
        long got = n == 0UL ? 0L
                            : (long)opus_decode(f->decoder, p, (opus_int32)n,
                                                pcm, TG_OPUS_READ_MAX, 0);

        if (got <= 0L) {
            continue;
        }
        if (f->skip >= (unsigned long)got) {
            f->skip -= (unsigned long)got;
            continue;
        }
        if (f->skip > 0UL) {
            got -= (long)f->skip;
            memmove(pcm, pcm + f->skip, (size_t)got * sizeof(short));
            f->skip = 0UL;
        }
        if (f->total != 0UL && f->given + (unsigned long)got >= f->total) {
            got = (long)(f->total - f->given); /* the last one is padded */
            f->ends = 1;
        }
        f->given += (unsigned long)got;
        if (got > 0L) {
            return got;
        }
    }
    f->ends = 1;
    return 0L;
}

unsigned long tg_opus_seek(tg_opus_file *f, unsigned long at)
{
    unsigned long per = 48000UL / (unsigned long)f->rate;
    unsigned long want;     /* from here on it is decoded: 80 ms before */
    unsigned long done = 0UL;
    unsigned long page = 0UL;
    unsigned long n;

    if (f->total != 0UL && at > f->total) {
        at = f->total;
    }
    want = at + f->pre;
    n = (unsigned long)f->rate / 1000UL * 80UL;
    want = want > n ? want - n : 0UL;
    f->next = 0UL;
    while (ogg_page(f)) { /* the last page that ends before it */
        const unsigned char *p = f->table - OGG_HEAD;
        unsigned long ends = ogg_u32(p + 6UL) / per;

        if (ogg_u32(p + 10UL) == 0UL) {
            if (ends > want) {
                break;
            }
            if (ends > done) {
                done = ends;
                page = f->next;
            }
        }
    }
    f->next = page;
    f->lengths = 0U;
    f->at = 0U;
    f->ends = f->total != 0UL && at >= f->total;
    if (page == 0UL) { /* from the start: its two headers first */
        (void)ogg_packet(f, &n);
        (void)ogg_packet(f, &n);
    }
    (void)opus_decoder_ctl(f->decoder, OPUS_RESET_STATE);
    f->skip = at + f->pre - done;
    f->given = at;
    return at;
}

/* ---- Writing ---- */

#define OGG_PAGE_PACKETS 50 /* of 20 ms: a second */
#define OPUS_BITS 32000

struct tg_opus_writer {
    OpusEncoder *encoder;
    long rate;
    long frame;            /* the samples of a packet */
    long filled;
    unsigned long samples; /* taken in all */
    unsigned long granule; /* at 48 kHz, of the packets made */
    unsigned long pre;
    unsigned long page;    /* its number */
    int packets;           /* in the page being made */
    unsigned int lengths;
    unsigned long body_len;
    unsigned char table[255];
    unsigned char body[OGG_PAGE_PACKETS * 400];
    short pcm[960];
    unsigned char *file;
    unsigned long len;
    unsigned long room;
    int failed;
};

static void ogg_put(unsigned char *p, unsigned long v, int bytes)
{
    while (bytes-- > 0) {
        *p++ = (unsigned char)(v & 255UL);
        v >>= 8;
    }
}

static unsigned long ogg_crc(const unsigned char *p, unsigned long n)
{
    unsigned long crc = 0UL;
    int k;

    while (n-- > 0UL) {
        crc ^= (unsigned long)*p++ << 24;
        for (k = 0; k < 8; ++k) {
            crc = (crc & 0x80000000UL) != 0UL ? (crc << 1) ^ 0x04c11db7UL
                                              : crc << 1;
        }
        crc &= 0xffffffffUL;
    }
    return crc;
}

/* The page goes to the file. kind: 2 the first, 4 the last. */
static void ogg_page_out(tg_opus_writer *w, int kind)
{
    unsigned long size = OGG_HEAD + w->lengths + w->body_len;
    unsigned char *p;

    if (w->failed) {
        return;
    }
    if (w->len + size > w->room) {
        unsigned long room = w->room * 2UL + size + 16384UL;

        p = (unsigned char *)realloc(w->file, (size_t)room);
        if (p == 0) {
            w->failed = 1;
            return;
        }
        w->file = p;
        w->room = room;
    }
    p = w->file + w->len;
    memset(p, 0, (size_t)OGG_HEAD);
    memcpy(p, "OggS", 4U);
    p[5] = (unsigned char)kind;
    ogg_put(p + 6, w->granule, 4);
    ogg_put(p + 14, 0x676d4141UL, 4);
    ogg_put(p + 18, w->page++, 4);
    p[26] = (unsigned char)w->lengths;
    memcpy(p + OGG_HEAD, w->table, w->lengths);
    memcpy(p + OGG_HEAD + w->lengths, w->body, (size_t)w->body_len);
    ogg_put(p + 22, ogg_crc(p, size), 4);
    w->len += size;
    w->lengths = 0U;
    w->body_len = 0UL;
    w->packets = 0;
}

/* `n` bytes at the end of the body are a packet. */
static void ogg_packet_done(tg_opus_writer *w, unsigned long n)
{
    w->body_len += n;
    for (; n >= 255UL; n -= 255UL) {
        w->table[w->lengths++] = 255U;
    }
    w->table[w->lengths++] = (unsigned char)n;
    ++w->packets;
}

tg_opus_writer *tg_opus_begin(long rate)
{
    static const char tags[] = "OpusTags\7\0\0\0Amigram\0\0\0";
    tg_opus_writer *w = (tg_opus_writer *)malloc(sizeof(*w));
    opus_int32 ahead = 0;
    int err = 0;

    if (w == 0) {
        return 0;
    }
    memset(w, 0, sizeof(*w));
    w->rate = rate;
    w->frame = rate / 50L;
    w->encoder = opus_encoder_create((opus_int32)rate, 1,
                                     OPUS_APPLICATION_VOIP, &err);
    if (w->encoder == 0 || err != OPUS_OK) {
        tg_opus_free(w);
        return 0;
    }
    (void)opus_encoder_ctl(w->encoder, OPUS_SET_BITRATE(OPUS_BITS));
    (void)opus_encoder_ctl(w->encoder, OPUS_GET_LOOKAHEAD(&ahead));
    w->pre = (unsigned long)ahead * (48000UL / (unsigned long)rate);
    memcpy(w->body, "OpusHead\1\1", 10U);
    ogg_put(w->body + 10, w->pre, 2);
    ogg_put(w->body + 12, (unsigned long)rate, 4);
    ogg_put(w->body + 16, 0UL, 3);
    ogg_packet_done(w, 19UL);
    ogg_page_out(w, 2);
    memcpy(w->body, tags, sizeof(tags)); /* the last 0 of four is its own */
    ogg_packet_done(w, (unsigned long)sizeof(tags));
    ogg_page_out(w, 0);
    if (w->failed) {
        tg_opus_free(w);
        return 0;
    }
    return w;
}

static void opus_frame_out(tg_opus_writer *w)
{
    opus_int32 n;

    if (w->packets >= OGG_PAGE_PACKETS || w->lengths > 250U ||
        sizeof(w->body) - w->body_len < 510UL) {
        ogg_page_out(w, 0);
    }
    n = opus_encode(w->encoder, w->pcm, (int)w->frame, w->body + w->body_len,
                    500);
    if (n < 0) {
        w->failed = 1;
        return;
    }
    ogg_packet_done(w, (unsigned long)n);
    w->granule += 960UL;
    w->filled = 0L;
}

int tg_opus_write(tg_opus_writer *w, const short *pcm, long count)
{
    while (count > 0L && !w->failed) {
        long n = w->frame - w->filled;

        n = n > count ? count : n;
        memcpy(w->pcm + w->filled, pcm, (size_t)n * sizeof(short));
        w->filled += n;
        w->samples += (unsigned long)n;
        pcm += n;
        count -= n;
        if (w->filled == w->frame) {
            opus_frame_out(w);
        }
    }
    return !w->failed;
}

const unsigned char *tg_opus_end(tg_opus_writer *w, unsigned long *len)
{
    unsigned long ends =
        w->samples * (48000UL / (unsigned long)w->rate) + w->pre;

    while (!w->failed && (w->filled > 0L || w->granule < ends)) {
        memset(w->pcm + w->filled, 0,
               (size_t)(w->frame - w->filled) * sizeof(short));
        opus_frame_out(w);
    }
    w->granule = ends; /* what is after it is not heard */
    ogg_page_out(w, 4);
    *len = w->len;
    return w->failed ? 0 : w->file;
}

void tg_opus_free(tg_opus_writer *w)
{
    if (w != 0) {
        if (w->encoder != 0) {
            opus_encoder_destroy(w->encoder);
        }
        free(w->file);
        free(w);
    }
}

/* ---- Checks ---- */

/* A tone whose loudness grows: where one is in it can be told. */
static short opus_test_sample(unsigned long k)
{
    long up = (long)(k % 100UL); /* 480 Hz at 48 kHz */
    long wave = up < 50L ? up - 25L : 75L - up;

    return (short)(wave * (40L + (long)(k / 480UL)));
}

static long opus_test_loud(const short *pcm, long n)
{
    long most = 0L;

    while (n-- > 0L) {
        long v = *pcm < 0 ? -(long)*pcm : (long)*pcm;

        most = v > most ? v : most;
        ++pcm;
    }
    return most;
}

int tg_opus_self_test(void)
{
    static short pcm[TG_OPUS_READ_MAX];
    tg_opus_writer *w = tg_opus_begin(48000L);
    tg_opus_file *f;
    const unsigned char *data;
    unsigned long len = 0UL;
    unsigned long k;
    unsigned long got = 0UL;
    long n;
    int bad = 0;

    if (w == 0) {
        puts("opus self-test: no writer");
        return 1;
    }
    for (k = 0UL; k < 144321UL;) { /* three seconds and a bit */
        for (n = 0L; n < 777L && k < 144321UL; ++n) {
            pcm[n] = opus_test_sample(k++);
        }
        bad = bad || !tg_opus_write(w, pcm, n);
    }
    data = tg_opus_end(w, &len);
    f = data != 0 ? tg_opus_open(data, len, 48000L) : 0;
    if (bad || f == 0 || tg_opus_total(f) != 144321UL) {
        printf("opus self-test: written, not read back (%lu bytes)\n", len);
        tg_opus_close(f);
        tg_opus_free(w);
        return 1;
    }
    while ((n = tg_opus_read(f, pcm)) > 0L) {
        got += (unsigned long)n;
    }
    if (got != 144321UL) {
        printf("opus self-test: %lu samples\n", got);
        bad = 1;
    }
    for (k = 0UL; k <= 3UL && !bad; ++k) { /* the loudness says where */
        unsigned long at = k * 45000UL;
        long want = 25L * (40L + (long)(at / 480UL));
        long loud;

        bad = tg_opus_seek(f, at) != at || (n = tg_opus_read(f, pcm)) <= 0L;
        loud = bad ? 0L : opus_test_loud(pcm, n);
        if (bad || loud < want * 7L / 10L || loud > want * 14L / 10L) {
            printf("opus self-test: at %lu, loud %ld for %ld\n", at, loud,
                   want);
            bad = 1;
        }
    }
    if (!bad && (tg_opus_seek(f, 200000UL) != 144321UL ||
                 tg_opus_read(f, pcm) != 0L)) {
        puts("opus self-test: past the end");
        bad = 1;
    }
    tg_opus_close(f);
    for (k = 0UL; k < len && !bad; k += 97UL) { /* cut anywhere */
        f = tg_opus_open(data, k, 16000L);
        if (f != 0) {
            while (tg_opus_read(f, pcm) > 0L) {
            }
            tg_opus_close(f);
        }
    }
    tg_opus_free(w);
    return bad;
}
