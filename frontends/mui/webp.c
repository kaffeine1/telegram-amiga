/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A sticker that stands still: see webp.h.
 */

#include "webp.h"

#include <string.h>

#include <libavcodec/avcodec.h>

#include "dv_pictures.h"
#include "film.h"

#define WEBP_SIDE_MAX 1024 /* Telegram's have 512 */

/* Four bytes a pixel, what shows through first: each of `argb` is the mean
   of those it stands for, as heavy as they can be seen. */
static void webp_whole(const AVFrame *p, int w, int h, unsigned char *argb)
{
    int x;
    int y;

    for (y = 0; y < h; ++y) {
        int y0 = y * p->height / h;
        int y1 = (y + 1) * p->height / h;

        y1 = y1 > y0 ? y1 : y0 + 1;
        for (x = 0; x < w; ++x, argb += 4) {
            int x0 = x * p->width / w;
            int x1 = (x + 1) * p->width / w;
            unsigned long a = 0UL;
            unsigned long sum[3];
            unsigned long n;
            int k;
            int i;
            int j;

            x1 = x1 > x0 ? x1 : x0 + 1;
            sum[0] = sum[1] = sum[2] = 0UL;
            for (j = y0; j < y1; ++j) {
                const unsigned char *s =
                    p->data[0] + (long)j * p->linesize[0] + 4 * x0;

                for (i = x0; i < x1; ++i, s += 4) {
                    a += s[0];
                    for (k = 0; k < 3; ++k) {
                        sum[k] += (unsigned long)s[k + 1] * s[0];
                    }
                }
            }
            n = (unsigned long)(y1 - y0) * (unsigned long)(x1 - x0);
            argb[0] = (unsigned char)((a + n / 2UL) / n);
            for (k = 0; k < 3; ++k) {
                argb[k + 1] = (unsigned char)(
                    a != 0UL ? (sum[k] + a / 2UL) / a : 0UL);
            }
        }
    }
}

static int webp_frame(const AVFrame *p, int w, int h, unsigned char *argb)
{
    dv_yuv y;
    int k;

    if (p->width < 1 || p->height < 1 || p->data[0] == 0) {
        return 0;
    }
    if (p->format == AV_PIX_FMT_ARGB) {
        webp_whole(p, w, h, argb);
        return 1;
    }
    if (p->format != AV_PIX_FMT_YUV420P && p->format != AV_PIX_FMT_YUVA420P) {
        return 0;
    }
    for (k = 0; k < 3; ++k) {
        y.plane[k] = p->data[k];
        y.stride[k] = (long)p->linesize[k];
    }
    y.w = p->width;
    y.h = p->height;
    y.turn = 0;
    y.kind = 0;
    if (p->format == AV_PIX_FMT_YUVA420P) {
        dv_film_through(argb, w, h, &y, p->data[3], (long)p->linesize[3]);
    } else {
        dv_film_through(argb, w, h, &y, 0, 0L);
    }
    return 1;
}

int webp_is(const unsigned char *file, unsigned long len)
{
    return len > 16UL && memcmp(file, "RIFF", 4U) == 0 &&
           memcmp(file + 8, "WEBP", 4U) == 0;
}

int webp_draw(const unsigned char *file, unsigned long len, int w, int h,
              unsigned char *argb)
{
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_WEBP);
    AVCodecContext *c = codec != 0 ? avcodec_alloc_context3(codec) : 0;
    AVFrame *frame = av_frame_alloc();
    AVPacket *packet = av_packet_alloc();
    int ok = 0;

    if (c != 0 && frame != 0 && packet != 0) {
        film_processor();
        c->thread_count = 1;
        c->max_pixels = (int64_t)WEBP_SIDE_MAX * WEBP_SIDE_MAX;
        if (avcodec_open2(c, codec, 0) == 0 &&
            av_new_packet(packet, (int)len) == 0) {
            memcpy(packet->data, file, (size_t)len);
            ok = avcodec_send_packet(c, packet) == 0 &&
                 avcodec_receive_frame(c, frame) == 0 &&
                 webp_frame(frame, w, h, argb);
        }
    }
    av_packet_free(&packet);
    av_frame_free(&frame);
    avcodec_free_context(&c);
    return ok;
}
