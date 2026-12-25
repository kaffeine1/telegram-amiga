/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A song heard while it arrives: see tune.h.
 */

#include "tune.h"

#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/log.h>
#include <libavutil/mem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mp3.h"
#include "song.h"
#include "sound.h"

#define TUNE_FILE_MAX (64UL * 1024UL * 1024UL)
#define TUNE_AHEAD 2UL /* seconds there must be before it starts */
#define TUNE_FRAME_MIN 24UL /* bytes, of the shortest frame there is */
#define TUNE_BEFORE 8UL /* frames decoded before the one sought: each may
                           hold the beginning of those after it */

static int tune_percent = 100; /* the pace */

static struct {
    unsigned long of; /* 0 = nothing */
    unsigned long id; /* 0 = it is not heard yet */
    unsigned char *file;
    unsigned long size;
    unsigned long len; /* here */
    int whole;
    mp3_index x;
    song s; /* or this, when it is one of its kinds */
    song_read read;
    unsigned char *bytes; /* the packet decoded last */
    unsigned long room;
    unsigned long pos;  /* the sample after `frame` */
    unsigned long want; /* nothing before this one is heard */
    int known;          /* `pos` is known */
    AVCodecContext *codec;
    AVPacket *packet;
    AVFrame *frame;
    unsigned long next; /* the frame decoded next */
    unsigned long mute; /* frames that are not heard, after a seek */
    long at;            /* of the samples of `frame` */
    int paused;
    int dry; /* it waits for more of the file */
    long samples; /* of `frame`, or as many of silence */
} tune;

void tune_stop(void)
{
    if (tune.id != 0UL) {
        sound_close();
    }
    avcodec_free_context(&tune.codec);
    av_packet_free(&tune.packet);
    av_frame_free(&tune.frame);
    mp3_free(&tune.x);
    song_free(&tune.s);
    free(tune.bytes);
    free(tune.file);
    memset(&tune, 0, sizeof(tune));
}

int tune_wait(unsigned long message_id, unsigned long size)
{
    tune_stop();
    if (message_id == 0UL || size == 0UL || size > TUNE_FILE_MAX) {
        return 0;
    }
    tune.file = (unsigned char *)malloc((size_t)size);
    if (tune.file == 0) {
        return 0;
    }
    tune.size = size;
    tune.of = message_id;
    return 1;
}

/* What there is to be played now. */
static void tune_look(int all)
{
    if (tune.s.kind == SONG_NONE && tune.x.at == 0UL && tune.len < 4UL &&
        !all) {
        return; /* it does not say yet what it is */
    }
    if (tune.s.kind != SONG_NONE ||
        song_kind(tune.file, tune.len) != SONG_NONE) {
        song_more(&tune.s, tune.file, tune.len, all);
    } else {
        mp3_more(&tune.x, tune.file, tune.len, all);
    }
}

static unsigned long tune_rate(void)
{
    return tune.s.kind != SONG_NONE ? tune.s.rate : tune.x.rate;
}

static int tune_channels(void)
{
    return (tune.s.kind != SONG_NONE ? tune.s.channels : tune.x.channels) > 1
               ? 2
               : 1;
}

void tune_put(unsigned long at, const unsigned char *bytes, unsigned long len)
{
    if (tune.of == 0UL || at > tune.len || at > tune.size ||
        len > tune.size - at) {
        return;
    }
    if (at + len <= tune.len) {
        return; /* the file began again: this is here already */
    }
    memcpy(tune.file + at, bytes, (size_t)len);
    tune.len = at + len;
    tune_look(0);
    if ((tune.x.bad || tune.s.bad) && tune.id == 0UL) {
        tune_stop(); /* another kind: it is played when it is here */
    }
}

void tune_whole(int ok)
{
    if (tune.of == 0UL) {
        return;
    }
    if (!ok) {
        tune_stop();
        return;
    }
    tune.whole = 1;
    tune_look(1);
    if (tune.x.count == 0UL && tune.s.count == 0UL) {
        tune_stop();
    }
}

unsigned long tune_of(void)
{
    return tune.of;
}

/* Two seconds after the frame that is next, or all there is. */
static int tune_enough(void)
{
    const mp3_index *x = &tune.x;

    if (tune.s.kind != SONG_NONE && !tune.whole) {
        return tune.s.rate != 0UL && tune.s.have > tune.pos &&
               tune.s.have - tune.pos >= tune.s.rate * TUNE_AHEAD;
    }
    return tune.whole ||
           (x->rate != 0UL && x->count > tune.next &&
            (x->count - tune.next) * (unsigned long)x->samples >=
                x->rate * TUNE_AHEAD);
}

int tune_ready(void)
{
    return tune.of != 0UL && tune.id == 0UL &&
           (tune.x.count > 0UL || tune.s.count > 0UL) && tune_enough();
}

/* The next packet of an Ogg or a FLAC file that has something to be heard. */
static int tune_decode_song(void)
{
    for (;;) {
        unsigned long end = SONG_NOT_SAID;
        unsigned long len =
            song_next(&tune.s, tune.file, &tune.read, &tune.bytes, &tune.room,
                      AV_INPUT_BUFFER_PADDING_SIZE, &end);
        unsigned long from;
        unsigned long n = 0UL;

        if (len == 0UL) {
            return 0;
        }
        tune.packet->data = tune.bytes;
        tune.packet->size = (int)len;
        if (avcodec_send_packet(tune.codec, tune.packet) == 0 &&
            avcodec_receive_frame(tune.codec, tune.frame) == 0 &&
            tune.frame->nb_samples > 0) {
            n = (unsigned long)tune.frame->nb_samples;
        }
        if (tune.s.kind == SONG_FLAC && end != SONG_NOT_SAID && end >= n) {
            tune.pos = end - n;
            tune.known = 1;
        }
        from = tune.pos;
        tune.pos += n;
        if (end != SONG_NOT_SAID) {
            if (tune.known && end > from && end < tune.pos) {
                n = end - from; /* the song ends within it */
            }
            tune.pos = end;
        }
        if (!tune.known) {
            tune.known = end != SONG_NOT_SAID;
            continue;
        }
        if (n == 0UL || from + n <= tune.want) {
            continue;
        }
        tune.at = from < tune.want ? (long)(tune.want - from) : 0L;
        tune.samples = (long)n;
        return 1;
    }
}

/* The next frame's samples. 0 = it is not here. */
static int tune_decode(void)
{
    static unsigned char bytes[MP3_FRAME_MAX + AV_INPUT_BUFFER_PADDING_SIZE];

    if (tune.s.kind != SONG_NONE) {
        return tune_decode_song();
    }
    while (tune.next < tune.x.count) {
        const unsigned char *p = tune.file + tune.x.place[tune.next];
        unsigned long n = mp3_frame_len(p);
        int mute = tune.mute > 0UL;
        int rc;

        ++tune.next;
        tune.mute -= mute ? 1UL : 0UL;
        if (n == 0UL || n > MP3_FRAME_MAX) {
            continue;
        }
        memcpy(bytes, p, (size_t)n);
        memset(bytes + n, 0, AV_INPUT_BUFFER_PADDING_SIZE);
        tune.packet->data = bytes;
        tune.packet->size = (int)n;
        rc = avcodec_send_packet(tune.codec, tune.packet);
        if (rc == 0) {
            rc = avcodec_receive_frame(tune.codec, tune.frame);
        }
        if (mute) {
            continue;
        }
        tune.at = 0L;
        tune.samples = (long)tune.x.samples;
        if (rc != 0 || tune.frame->format != AV_SAMPLE_FMT_S16P ||
            tune.frame->nb_samples != tune.x.samples) {
            av_frame_unref(tune.frame); /* silence, and in time */
        }
        return 1;
    }
    return 0;
}

/* Sample `at` of channel `ch`, whatever it is kept as. */
static short tune_sample(const AVFrame *f, int ch, long at)
{
    int all = f->ch_layout.nb_channels;
    const unsigned char *p = f->extended_data[0];
    double v;

    ch = ch < all ? ch : 0;
    switch (f->format) {
    case AV_SAMPLE_FMT_S16:
        return ((const short *)(const void *)p)[at * all + ch];
    case AV_SAMPLE_FMT_S16P:
        return ((const short *)(void *)f->extended_data[ch])[at];
    case AV_SAMPLE_FMT_S32:
        return (short)(((const int *)(const void *)p)[at * all + ch] >> 16);
    case AV_SAMPLE_FMT_S32P:
        return (short)(((const int *)(void *)f->extended_data[ch])[at] >> 16);
    case AV_SAMPLE_FMT_FLTP:
        v = ((const float *)(void *)f->extended_data[ch])[at] * 32767.0;
        return (short)(v > 32767.0 ? 32767.0 : v < -32768.0 ? -32768.0 : v);
    default:
        return 0;
    }
}

static long tune_pull(void *from, short *pcm, long most)
{
    int two = tune_channels() == 2;
    long n = 0L;

    (void)from;
    while (n < most) {
        long k = tune.samples - tune.at;
        long i;

        if (k <= 0L) {
            if (!tune_decode()) {
                break;
            }
            continue;
        }
        k = k > most - n ? most - n : k;
        if (tune.frame->nb_samples == 0) {
            memset(pcm, 0, (size_t)k * (two ? 4U : 2U));
            pcm += two ? 2L * k : k;
        } else {
            for (i = 0L; i < k; ++i) {
                *pcm++ = tune_sample(tune.frame, 0, tune.at + i);
                if (two) {
                    *pcm++ = tune_sample(tune.frame, 1, tune.at + i);
                }
            }
        }
        tune.at += k;
        n += k;
    }
    return n;
}

int tune_start(void)
{
    const AVCodec *codec = avcodec_find_decoder(
        tune.s.kind == SONG_OGG    ? AV_CODEC_ID_VORBIS
        : tune.s.kind == SONG_FLAC ? AV_CODEC_ID_FLAC
                                   : AV_CODEC_ID_MP3);

    if (!tune_ready()) {
        return 0;
    }
    av_log_set_level(AV_LOG_QUIET);
    tune.codec = codec != 0 ? avcodec_alloc_context3(codec) : 0;
    tune.packet = av_packet_alloc();
    tune.frame = av_frame_alloc();
    if (tune.codec != 0 && tune.s.head != 0) {
        tune.codec->extradata = (uint8_t *)av_mallocz(
            (size_t)tune.s.head_len + AV_INPUT_BUFFER_PADDING_SIZE);
        if (tune.codec->extradata != 0) {
            memcpy(tune.codec->extradata, tune.s.head,
                   (size_t)tune.s.head_len);
            tune.codec->extradata_size = (int)tune.s.head_len;
        }
    }
    if (tune.codec == 0 || tune.packet == 0 || tune.frame == 0 ||
        avcodec_open2(tune.codec, codec, 0) != 0 ||
        sound_open(tune_rate(), tune_channels(), tune_pull, 0) != SOUND_OK) {
        tune_stop();
        return 0;
    }
    tune.at = tune.samples = 0L;
    tune.known = 1;
    tune.id = tune.of;
    sound_pace(tune_percent);
    sound_go(0UL);
    return 1;
}

static void tune_go_song(unsigned long at)
{
    if (at >= tune.s.have) {
        at = tune.s.have > tune.s.rate ? tune.s.have - tune.s.rate : 0UL;
    }
    sound_stand(at);
    avcodec_flush_buffers(tune.codec);
    tune.known = song_from(&tune.s, tune.file, at, &tune.read);
    tune.pos = 0UL;
    tune.want = at;
    tune.at = tune.samples = 0L;
    tune.dry = 0;
    if (!tune.paused) {
        sound_go(at);
    }
}

/* From sample `at`, or the last ones that are here. */
static void tune_go(unsigned long at)
{
    unsigned long samples = (unsigned long)tune.x.samples;
    unsigned long k;

    if (tune.s.kind != SONG_NONE) {
        tune_go_song(at);
        return;
    }
    k = at / samples;
    k = k >= tune.x.count ? tune.x.count - 1UL : k;
    sound_stand(k * samples);
    avcodec_flush_buffers(tune.codec);
    tune.mute = k < TUNE_BEFORE ? k : TUNE_BEFORE;
    tune.next = k - tune.mute;
    tune.at = tune.samples = 0L;
    tune.dry = 0;
    if (!tune.paused) {
        sound_go(k * samples);
    }
}

/* What a file is that begins so: an MP3 one has its tag first, or a frame
   of its third layer. */
static int tune_known(const unsigned char *head, int mp3)
{
    return song_kind(head, 4UL) != SONG_NONE ||
           (mp3 && (memcmp(head, "ID3", 3U) == 0 ||
                    (head[0] == 0xffU && (head[1] & 0xe6U) == 0xe2U)));
}

int tune_takes(const char *path)
{
    FILE *f = fopen(path, "rb");
    unsigned char head[4];
    int ok = f != 0 && fread(head, 1U, 4U, f) == 4U && tune_known(head, 1);

    if (f != 0) {
        fclose(f);
    }
    return ok;
}

void tune_pace(int percent)
{
    tune_percent = percent;
    if (tune.id != 0UL) {
        unsigned long at = sound_now();

        sound_stand(at);
        sound_pace(percent);
        tune_go(at);
    }
}

int tune_file(unsigned long message_id, const char *path, int mp3)
{
    FILE *f = fopen(path, "rb");
    unsigned char head[4];
    long size = -1L;
    int ok = 0;

    if (f == 0) {
        return 0;
    }
    if (fread(head, 1U, 4U, f) == 4U && tune_known(head, mp3) &&
        fseek(f, 0L, SEEK_END) == 0) {
        size = ftell(f);
    }
    if (size > 0L && fseek(f, 0L, SEEK_SET) == 0 &&
        tune_wait(message_id, (unsigned long)size)) {
        tune.len = (unsigned long)fread(tune.file, 1U, (size_t)size, f);
        ok = tune.len == (unsigned long)size;
        tune_whole(ok);
    }
    fclose(f);
    if (ok && tune_start()) {
        return 1;
    }
    tune_stop();
    return 0;
}

unsigned long tune_message(void)
{
    return tune.id;
}

int tune_paused(void)
{
    return tune.paused;
}

void tune_pause(int on)
{
    if (tune.id != 0UL && on != tune.paused) {
        unsigned long at = sound_now();

        tune.paused = on;
        tune_go(at);
    }
}

/* All its samples; of a file that still arrives, as many as it says it has,
   or as there would be if it went on as it began. */
static unsigned long tune_long(void)
{
    unsigned long frames = tune.x.count;

    if (tune.s.kind != SONG_NONE) {
        double all = (double)tune.s.have;

        if (tune.s.told != 0UL) {
            return tune.s.told;
        }
        if (tune.s.at != 0UL) {
            all = all * (double)tune.size / (double)tune.s.at;
        }
        return all < 4294967295.0 ? (unsigned long)all : tune.s.have;
    }
    if (!tune.whole && tune.x.told >= frames &&
        tune.x.told <= tune.size / TUNE_FRAME_MIN) {
        frames = tune.x.told;
    } else if (!tune.whole && frames > 0UL) {
        unsigned long first = tune.x.place[0];
        unsigned long each = (tune.x.at - first) / frames;

        frames = each != 0UL ? (tune.size - first) / each : frames;
    }
    return frames * (unsigned long)tune.x.samples;
}

void tune_seek(int at)
{
    if (tune.id != 0UL) {
        tune_go(tune_long() / 1000UL * (unsigned long)at);
    }
}

int tune_at(void)
{
    unsigned long at;

    if (tune.id == 0UL) {
        return 0;
    }
    at = sound_now() / (tune_long() / 1000UL + 1UL);
    return at > 1000UL ? 1000 : (int)at;
}

unsigned long tune_seconds(void)
{
    return tune.id != 0UL ? sound_now() / tune_rate() : 0UL;
}

int tune_step(void)
{
    if (tune.id == 0UL || tune.paused) {
        return 0;
    }
    if (tune.dry) {
        if (!tune_enough()) {
            return 0;
        }
        tune.dry = 0;
        sound_go(sound_now());
        return 0;
    }
    if (!sound_step()) {
        return 0;
    }
    if (!tune.whole) {
        tune.dry = 1;
        return 0;
    }
    tune_stop();
    return 1;
}
