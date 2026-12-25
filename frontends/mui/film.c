/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A GIF or a video: see film.h. tg_mp4.c says where each piece is, and
 * libavcodec makes pictures of them, on the caller's own process.
 */

#include "film.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libavcodec/avcodec.h>
#include <libavutil/cpu.h>

#include "dv_pictures.h"
#include "tg_avatar.h"
#include "tg_mp4.h"

#if defined(__MORPHOS__)
#include <exec/system.h>
#include <proto/exec.h>
#endif

#define FILM_SIDE_MAX 4096
#define FILM_PIECE_MAX (8UL * 1024UL * 1024UL)
#define FILM_LATE 200UL  /* behind by this much, it leaves pictures out */
#define FILM_LOST 1000UL /* by this much, it goes to a later one at once */
#define FILM_IDLE_MAX 256UL /* pieces in a row that nothing came out of */
#define FILM_IDLE_BYTES (32UL * 1024UL * 1024UL)
#define FILM_AHEAD 32UL  /* a picture may come this many after its turn */
#define FILM_BURST 6     /* pictures decoded before the caller is back */

struct film {
    FILE *file;
    film_reader early; /* it still arrives, and is read through this */
    void *from;
    unsigned long size;
    unsigned long here; /* the bytes there are, from the beginning on */
    unsigned long first[TG_MP4_TRACKS]; /* the first piece not all here */
    int dry[TG_MP4_TRACKS]; /* its decoder waits for that */
    tg_mp4 *mp4;
    AVCodecContext *codec;
    AVPacket *packet;
    AVFrame *shown; /* the picture due by now */
    AVFrame *next;  /* the one after it */
    int has_shown;
    int has_next;
    unsigned long piece; /* the next one for the decoder */
    int drained;         /* it was told that there are no more */
    unsigned long wanted; /* pictures before this are not shown: a seek */
    unsigned char *rgb;  /* `shown`, w x h */
    int w;
    int h;
    int fresh; /* rgb is of the picture before */
    unsigned char *wide; /* `shown` again, as large as it is */
    long wide_stride;
    int wide_h;
    int wide_fresh;
    AVCodecContext *ear; /* its sound's decoder, 0 = it is silent */
    AVFrame *heard;      /* samples, from heard_at on still to be given */
    int heard_at;
    unsigned long word; /* the next piece of sound */
    int word_drained;
    int two; /* what its sound is given as, whatever comes later */
    unsigned long idle[TG_MP4_TRACKS]; /* see FILM_IDLE_MAX */
    unsigned long idle_bytes[TG_MP4_TRACKS];
};

static int film_read(void *from, unsigned long at, unsigned char *buf,
                     unsigned long len)
{
    film *f = (film *)from;

    if (f->early != 0) {
        return f->early(f->from, at, buf, len);
    }
    return f->file != 0 && fseek(f->file, (long)at, SEEK_SET) == 0 &&
           fread(buf, 1U, (size_t)len, f->file) == (size_t)len;
}

void film_processor(void)
{
#if defined(__MORPHOS__)
    ULONG altivec = 0UL;

    (void)NewGetSystemAttrs(&altivec, sizeof(altivec),
                            SYSTEMINFOTYPE_PPC_ALTIVEC, TAG_DONE);
    av_force_cpu_flags(altivec ? AV_CPU_FLAG_ALTIVEC : 0);
#endif
    av_log_set_level(AV_LOG_QUIET);
}

/* A decoder for this track, 0 = none. */
static AVCodecContext *film_codec(const tg_mp4_track *t, enum AVCodecID id)
{
    const AVCodec *codec = avcodec_find_decoder(id);
    AVCodecContext *c = codec != 0 ? avcodec_alloc_context3(codec) : 0;

    if (c == 0) {
        return 0;
    }
    c->extradata = (uint8_t *)av_mallocz((size_t)t->setup_len +
                                         AV_INPUT_BUFFER_PADDING_SIZE);
    if (c->extradata != 0) {
        memcpy(c->extradata, t->setup, (size_t)t->setup_len);
        c->extradata_size = (int)t->setup_len;
        c->width = t->w;
        c->height = t->h;
        c->sample_rate = (int)t->rate;
        c->thread_count = 1;
        if (avcodec_open2(c, codec, 0) == 0) {
            return c;
        }
    }
    avcodec_free_context(&c);
    return 0;
}

static int film_decoder(film *f)
{
    const tg_mp4_track *t = &f->mp4->track[TG_MP4_VIDEO];
    int newer = strcmp(t->codec, "hvc1") == 0 || strcmp(t->codec, "hev1") == 0;

    if ((!newer && strcmp(t->codec, "avc1") != 0) || t->setup_len == 0UL ||
        t->w < 1 || t->h < 1 || t->w > FILM_SIDE_MAX || t->h > FILM_SIDE_MAX ||
        t->max_len > FILM_PIECE_MAX) {
        return 0;
    }
    film_processor();
    f->codec = film_codec(t, newer ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264);
    f->packet = av_packet_alloc();
    f->shown = av_frame_alloc();
    f->next = av_frame_alloc();
    return f->codec != 0 && f->packet != 0 && f->shown != 0 && f->next != 0;
}

/* The file's size, 0 = there is none. */
static unsigned long film_file(film *f, const char *path)
{
    long size = -1L;

    f->file = fopen(path, "rb");
    if (f->file != 0 && fseek(f->file, 0L, SEEK_END) == 0) {
        size = ftell(f->file);
    }
    return size > 0L ? (unsigned long)size : 0UL;
}

static film *film_begin(film *f)
{
    if (f->size != 0UL) {
        f->mp4 = tg_mp4_open(film_read, f, f->size);
    }
    if (f->mp4 == 0 || !film_decoder(f)) {
        film_close(f);
        return 0;
    }
    return f;
}

film *film_open(const char *path)
{
    film *f = (film *)calloc(1U, sizeof(*f));

    if (f == 0) {
        return 0;
    }
    f->size = film_file(f, path);
    f->here = f->size;
    f = film_begin(f);
    if (f != 0) {
        f->mp4->more = 0; /* what cannot be read now never is */
    }
    return f;
}

film *film_open_early(film_reader read, void *from, unsigned long size)
{
    film *f = (film *)calloc(1U, sizeof(*f));

    if (f == 0) {
        return 0;
    }
    f->early = read;
    f->from = from;
    f->size = size;
    return film_begin(f);
}

static int film_piece_here(const film *f, const tg_mp4_sample *s)
{
    return s->at <= f->here && s->len <= f->here - s->at;
}

void film_said(film *f, unsigned long length)
{
    int k;

    if (!f->mp4->more || f->mp4->said != 0UL) {
        return;
    }
    f->mp4->said = length;
    for (k = 0; k < TG_MP4_TRACKS; ++k) {
        tg_mp4_track *t = &f->mp4->track[k];

        if (t->count > 0UL && t->length < length) {
            t->length = length;
        }
    }
}

void film_here(film *f, unsigned long here)
{
    int k;

    f->here = here > f->size ? f->size : here;
    if (f->mp4->more) { /* a film in fragments goes on telling */
        tg_mp4_more(f->mp4, film_read, f);
        f->mp4->more = f->mp4->more && f->early != 0;
    }
    for (k = 0; k < TG_MP4_TRACKS; ++k) {
        const tg_mp4_track *t = &f->mp4->track[k];

        while (f->first[k] < t->count &&
               film_piece_here(f, &t->sample[f->first[k]])) {
            ++f->first[k];
        }
    }
}

int film_whole(film *f, const char *path)
{
    int ok;

    if (f->early == 0) {
        return 1;
    }
    f->early = 0;
    ok = film_file(f, path) == f->size;
    if (ok) {
        film_here(f, f->size);
    } else if (f->file != 0) {
        fclose(f->file);
        f->file = 0;
    }
    return ok;
}

int film_early(const film *f)
{
    return f->early != 0;
}

unsigned long film_until(const film *f)
{
    unsigned long until = 0xffffffffUL;
    int k;

    for (k = 0; f->early != 0 && k < TG_MP4_TRACKS; ++k) {
        const tg_mp4_track *t = &f->mp4->track[k];
        unsigned long i;

        /* a sound that is not played keeps nobody waiting */
        for (i = f->first[k]; i < t->count && i < f->first[k] + FILM_AHEAD &&
                              (k == TG_MP4_VIDEO || f->ear != 0 ||
                               f->heard == 0);
             ++i) {
            until = t->sample[i].due < until ? t->sample[i].due : until;
        }
        if (i == t->count && i < f->first[k] + FILM_AHEAD &&
            tg_mp4_known(f->mp4, k) < until) {
            until = tg_mp4_known(f->mp4, k);
        }
    }
    return until;
}

int film_sound_dry(const film *f)
{
    return f->dry[TG_MP4_AUDIO];
}

void film_close(film *f)
{
    if (f == 0) {
        return;
    }
    av_frame_free(&f->heard);
    avcodec_free_context(&f->ear);
    av_frame_free(&f->next);
    av_frame_free(&f->shown);
    av_packet_free(&f->packet);
    avcodec_free_context(&f->codec);
    tg_mp4_close(f->mp4);
    if (f->file != 0) {
        fclose(f->file);
    }
    av_free(f->wide);
    free(f->rgb);
    free(f);
}

void film_size(const film *f, int *w, int *h)
{
    const tg_mp4_track *t = &f->mp4->track[TG_MP4_VIDEO];
    int sideways = t->turn == 90 || t->turn == 270;

    *w = sideways ? t->h : t->w;
    *h = sideways ? t->w : t->h;
}

unsigned long film_length(const film *f)
{
    return f->mp4->track[TG_MP4_VIDEO].length;
}

/* One more piece of a track for its decoder. 0 = there are no more, the
   file cannot be read, or the piece is not here yet: then it is `dry`. */
static int film_feed(film *f, int which)
{
    const tg_mp4_track *t = &f->mp4->track[which];
    AVCodecContext *codec = which == TG_MP4_VIDEO ? f->codec : f->ear;
    unsigned long *piece = which == TG_MP4_VIDEO ? &f->piece : &f->word;
    int *drained = which == TG_MP4_VIDEO ? &f->drained : &f->word_drained;
    const tg_mp4_sample *s;
    int rc;

    if (f->idle[which] > FILM_IDLE_MAX ||
        f->idle_bytes[which] > FILM_IDLE_BYTES) {
        return 0; /* it is no film: no more time goes into it */
    }
    if (*piece >= t->count) {
        f->dry[which] = f->mp4->more;
        if (*drained || f->mp4->more) {
            return 0;
        }
        *drained = 1;
        return avcodec_send_packet(codec, 0) == 0;
    }
    s = &t->sample[*piece];
    f->dry[which] = f->early != 0 && !film_piece_here(f, s);
    if (f->dry[which]) {
        return 0;
    }
    ++*piece;
    ++f->idle[which];
    f->idle_bytes[which] += s->len;
    if (s->len == 0UL || s->len > FILM_PIECE_MAX) {
        return 1;
    }
    if (av_new_packet(f->packet, (int)s->len) < 0) {
        return 0;
    }
    f->packet->pts = (int64_t)s->due;
    f->packet->flags = s->key ? AV_PKT_FLAG_KEY : 0;
    rc = film_read(f, s->at, f->packet->data, s->len);
    if (rc) {
        (void)avcodec_send_packet(codec, f->packet); /* or it is skipped */
    }
    av_packet_unref(f->packet);
    return rc;
}

/* The picture after the one there. */
static int film_more(film *f)
{
    while (!f->has_next) {
        int rc = avcodec_receive_frame(f->codec, f->next);

        if (rc == 0) {
            f->idle[TG_MP4_VIDEO] = 0UL;
            f->idle_bytes[TG_MP4_VIDEO] = 0UL;
            f->has_next = f->next->format == AV_PIX_FMT_YUV420P ||
                          f->next->format == AV_PIX_FMT_YUVJ420P;
            if (!f->has_next) {
                av_frame_unref(f->next);
                return 0; /* more than 8 bits, or another kind of colour */
            }
        } else if (rc != AVERROR(EAGAIN) || !film_feed(f, TG_MP4_VIDEO)) {
            return 0;
        }
    }
    return 1;
}

static unsigned long film_due(const AVFrame *p)
{
    return p->pts == AV_NOPTS_VALUE || p->pts < 0 ? 0UL
                                                  : (unsigned long)p->pts;
}

/* The next piece for the decoder is number k, which needs none before it. */
static void film_from(film *f, unsigned long k)
{
    avcodec_flush_buffers(f->codec);
    f->codec->skip_frame = AVDISCARD_DEFAULT;
    if (f->has_next) {
        av_frame_unref(f->next);
        f->has_next = 0;
    }
    f->drained = 0;
    f->dry[TG_MP4_VIDEO] = 0;
    f->piece = k;
}

/* The last piece due by `at` that needs none before it. */
static unsigned long film_key(const film *f, unsigned long at)
{
    const tg_mp4_track *t = &f->mp4->track[TG_MP4_VIDEO];
    unsigned long from = 0UL;
    unsigned long k;

    for (k = 0UL; k < t->count; ++k) {
        if (t->sample[k].key && t->sample[k].due <= at) {
            from = k;
        }
    }
    return from;
}

int film_step(film *f, unsigned long now)
{
    int sought = f->wanted != 0UL;
    int moved = 0;

    now = now < f->wanted ? f->wanted : now;
    if (f->has_shown && now > film_due(f->shown) + FILM_LOST) {
        unsigned long key = film_key(f, now);

        if (key > f->piece) {
            film_from(f, key);
        }
    }
    while ((sought || moved < FILM_BURST) && film_more(f)) {
        unsigned long due = film_due(f->next);

        if (f->has_shown && due > now) {
            break;
        }
        f->codec->skip_frame =
            now > due + FILM_LATE ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
        av_frame_unref(f->shown);
        av_frame_move_ref(f->shown, f->next);
        f->has_next = 0;
        f->has_shown = 1;
        f->fresh = 0;
        f->wide_fresh = 0;
        ++moved;
    }
    if (f->dry[TG_MP4_VIDEO] && !f->has_next) {
        return moved != 0; /* what was sought is sought again */
    }
    f->wanted = 0UL;
    if (!moved && !f->has_next && now >= film_length(f)) {
        return -1;
    }
    return moved != 0;
}

int film_shows(const film *f)
{
    return f->has_shown;
}

unsigned long film_at(const film *f)
{
    return f->has_shown ? film_due(f->shown) : 0UL;
}

unsigned long film_next(const film *f)
{
    return f->has_next ? film_due(f->next) : film_length(f);
}

void film_seek(film *f, unsigned long at)
{
    film_from(f, film_key(f, at));
    f->has_shown = 0; /* though it is still what film_picture gives */
    f->wanted = at;
}

static void film_yuv(const film *f, dv_yuv *y)
{
    int k;

    for (k = 0; k < 3; ++k) {
        y->plane[k] = f->shown->data[k];
        y->stride[k] = (long)f->shown->linesize[k];
    }
    y->w = f->shown->width;
    y->h = f->shown->height;
    y->turn = f->mp4->track[TG_MP4_VIDEO].turn;
    y->kind = (f->shown->colorspace == AVCOL_SPC_BT709 ? DV_YUV_709 : 0) |
              (f->shown->color_range == AVCOL_RANGE_JPEG ||
                       f->shown->format == AV_PIX_FMT_YUVJ420P
                   ? DV_YUV_FULL
                   : 0);
}

const unsigned char *film_pixels(film *f, long *stride)
{
    dv_yuv y;

    /* the caller goes by film_size(), which the pictures need not heed */
    if (f->shown->data[0] == 0 ||
        f->shown->width != f->mp4->track[TG_MP4_VIDEO].w ||
        f->shown->height != f->mp4->track[TG_MP4_VIDEO].h ||
        (av_get_cpu_flags() & AV_CPU_FLAG_ALTIVEC) == 0) {
        return 0;
    }
    if (!f->wide_fresh) {
        film_yuv(f, &y);
        if (f->wide != 0 && (f->wide_stride != ((y.w + 15L) & ~15L) * 4L ||
                             f->wide_h != y.h)) {
            av_free(f->wide);
            f->wide = 0;
        }
        if (f->wide == 0) {
            f->wide_stride = ((y.w + 15L) & ~15L) * 4L;
            f->wide_h = y.h;
            f->wide = (unsigned char *)av_malloc((size_t)f->wide_stride *
                                                 (size_t)y.h);
        }
        f->wide_fresh =
            f->wide != 0 && dv_film_vec(f->wide, f->wide_stride, &y);
    }
    *stride = f->wide_stride;
    return f->wide_fresh ? f->wide : 0;
}

const unsigned char *film_picture(film *f, int w, int h)
{
    dv_yuv y;

    if (w < 1 || h < 1 || f->shown->data[0] == 0) {
        return 0;
    }
    if (f->rgb != 0 && (f->w != w || f->h != h)) {
        free(f->rgb);
        f->rgb = 0;
    }
    if (f->rgb == 0) {
        f->rgb = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
        f->w = w;
        f->h = h;
        f->fresh = 0;
    }
    if (f->rgb == 0) {
        return 0;
    }
    if (!f->fresh) {
        film_yuv(f, &y);
        f->fresh = dv_film(f->rgb, w, h, &y);
    }
    return f->rgb;
}

/* ---- Its sound ---- */

/* More samples in f->heard. */
static int film_listen(film *f)
{
    while (f->ear != 0) {
        int rc = avcodec_receive_frame(f->ear, f->heard);

        if (rc == 0) {
            f->heard_at = 0;
            if (f->heard->nb_samples > 0) {
                f->idle[TG_MP4_AUDIO] = 0UL;
                f->idle_bytes[TG_MP4_AUDIO] = 0UL;
                return f->heard->format == AV_SAMPLE_FMT_FLTP;
            }
        } else if (rc != AVERROR(EAGAIN) || !film_feed(f, TG_MP4_AUDIO)) {
            break;
        }
    }
    return 0;
}

int film_sound(film *f, unsigned long *rate, int *channels)
{
    const tg_mp4_track *t = &f->mp4->track[TG_MP4_AUDIO];

    if (f->ear == 0 && f->heard == 0 && t->count > 0UL &&
        strcmp(t->codec, "mp4a") == 0 && t->setup_len > 0UL &&
        t->max_len <= FILM_PIECE_MAX) {
        f->heard = av_frame_alloc();
        f->ear = f->heard != 0 ? film_codec(t, AV_CODEC_ID_AAC) : 0;
        if (!film_listen(f)) {
            avcodec_free_context(&f->ear);
        }
    }
    if (f->ear == 0) {
        return 0;
    }
    /* as it was decoded: the file may say half of it */
    *rate = (unsigned long)f->ear->sample_rate;
    f->two = f->ear->ch_layout.nb_channels > 1;
    *channels = f->two ? 2 : 1;
    return *rate >= 4000UL && *rate <= 96000UL;
}

static short film_short(float v)
{
    v *= 32768.0f;
    return (short)(v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v);
}

long film_sound_read(film *f, short *pcm, long most)
{
    int two = f->two;
    long n = 0L;

    while (n < most && f->ear != 0) {
        const float *l;
        const float *r;
        const float *c; /* the voices of a film with more loudspeakers */
        int all = f->heard->ch_layout.nb_channels;
        long k = (long)(f->heard->nb_samples - f->heard_at);
        long i;

        if (k <= 0L) {
            if (!film_listen(f)) {
                break;
            }
            continue;
        }
        k = k > most - n ? most - n : k;
        l = (const float *)(void *)f->heard->extended_data[0] + f->heard_at;
        r = all > 1 ? (const float *)(void *)f->heard->extended_data[1] +
                          f->heard_at
                    : l;
        c = all > 2 ? (const float *)(void *)f->heard->extended_data[2] +
                          f->heard_at
                    : 0;
        for (i = 0L; i < k; ++i) {
            float mid = c != 0 ? c[i] * 0.7f : 0.0f;

            *pcm++ = film_short(l[i] + mid);
            if (two) {
                *pcm++ = film_short(r[i] + mid);
            }
        }
        f->heard_at += (int)k;
        n += k;
    }
    return n;
}

unsigned long film_sound_seek(film *f, unsigned long at)
{
    const tg_mp4_track *t = &f->mp4->track[TG_MP4_AUDIO];
    unsigned long k = 0UL;

    if (f->ear == 0) {
        return at;
    }
    while (k + 1UL < t->count && t->sample[k + 1UL].due <= at) {
        ++k;
    }
    avcodec_flush_buffers(f->ear);
    av_frame_unref(f->heard);
    f->heard_at = 0;
    f->word = k;
    f->word_drained = 0;
    f->dry[TG_MP4_AUDIO] = 0;
    return t->count > 0UL ? t->sample[k].due : at;
}

/* 1 = there is next to nothing to see on it, as before a film fades in. */
static int film_dark(const unsigned char *rgb, unsigned long bytes)
{
    unsigned long sum = 0UL;
    unsigned long k;

    for (k = 0UL; k < bytes; ++k) { /* at most 320 x 320 x 3 of them */
        sum += rgb[k];
    }
    return sum / bytes < 32UL;
}

int film_thumb(const char *video, const char *jpeg, unsigned long *w,
               unsigned long *h)
{
    film *f = film_open(video);
    const unsigned char *rgb = 0;
    unsigned long at = 0UL;
    int fw;
    int fh;
    int tw;
    int th;
    int most;
    int turn;
    int rc = 0;

    if (f == 0) {
        return 0;
    }
    film_size(f, &fw, &fh);
    if (fw <= 0 || fh <= 0) {
        film_close(f);
        return 0;
    }
    most = fw > fh ? fw : fh;
    tw = most > 320 ? (int)((long)fw * 320L / most) : fw;
    th = most > 320 ? (int)((long)fh * 320L / most) : fh;
    tw = tw > 0 ? tw : 1;
    th = th > 0 ? th : 1;
    for (turn = 0; turn < 2; ++turn) {
        const unsigned char *got;
        int tries;

        if (turn != 0) { /* the first picture is black: one further on */
            at = film_length(f) / 2UL;
            at = at > 1500UL ? 1500UL : at;
            film_seek(f, at);
        }
        for (tries = 0; tries < 60; ++tries) {
            if (film_step(f, at) < 0 || film_shows(f)) {
                break;
            }
        }
        got = film_shows(f) ? film_picture(f, tw, th) : 0;
        if (got != 0) {
            rgb = got;
        }
        if (rgb == 0 || !film_dark(rgb, (unsigned long)tw *
                                            (unsigned long)th * 3UL)) {
            break;
        }
    }
    if (rgb != 0 && tg_jpeg_write_file(jpeg, rgb, tw, th, 80) == 0) {
        *w = (unsigned long)fw;
        *h = (unsigned long)fh;
        rc = 1;
    }
    film_close(f);
    return rc;
}
