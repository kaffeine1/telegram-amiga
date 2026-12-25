/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A video sticker: see vp9.h. What shows through it is a second film, of
 * brightness alone, that goes along with the first.
 */

#include "vp9.h"

#include <stdlib.h>
#include <string.h>

#include <libavcodec/avcodec.h>

#include "dv_pictures.h"
#include "film.h"

struct vp9 {
    const unsigned char *file;
    const webm *film;
    unsigned long next;     /* the piece that comes now */
    AVCodecContext *codec[2]; /* the colours, and what shows through */
    AVFrame *shown[2];
    AVFrame *fresh;
    AVPacket *packet;
};

static AVCodecContext *vp9_codec(void)
{
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_VP9);
    AVCodecContext *c = codec != 0 ? avcodec_alloc_context3(codec) : 0;

    if (c == 0) {
        return 0;
    }
    c->thread_count = 1;
    /* a picture says how large it is once more, and may lie */
    c->max_pixels = (int64_t)WEBM_SIDE_MAX * WEBM_SIDE_MAX;
    if (avcodec_open2(c, codec, 0) != 0) {
        avcodec_free_context(&c);
    }
    return c;
}

vp9 *vp9_open(const unsigned char *file, const webm *film)
{
    vp9 *v = (vp9 *)calloc(1U, sizeof(*v));
    unsigned long k;
    int through = 0;

    if (v == 0) {
        return 0;
    }
    v->file = file;
    v->film = film;
    for (k = 0UL; k < film->count; ++k) {
        through |= film->piece[k].alpha_len != 0UL;
    }
    film_processor();
    v->codec[0] = vp9_codec();
    v->codec[1] = through ? vp9_codec() : 0;
    v->shown[0] = av_frame_alloc();
    v->shown[1] = av_frame_alloc();
    v->fresh = av_frame_alloc();
    v->packet = av_packet_alloc();
    if (v->codec[0] == 0 || (through && v->codec[1] == 0) ||
        v->shown[0] == 0 || v->shown[1] == 0 || v->fresh == 0 ||
        v->packet == 0) {
        vp9_close(v);
        return 0;
    }
    return v;
}

void vp9_close(vp9 *v)
{
    int k;

    if (v == 0) {
        return;
    }
    av_packet_free(&v->packet);
    av_frame_free(&v->fresh);
    for (k = 0; k < 2; ++k) {
        av_frame_free(&v->shown[k]);
        avcodec_free_context(&v->codec[k]);
    }
    free(v);
}

/* One piece for one of the two; the picture it gives, if it gives one, is
   the one shown. */
static void vp9_piece(vp9 *v, int which, unsigned long at, unsigned long len)
{
    if (len == 0UL || av_new_packet(v->packet, (int)len) < 0) {
        return;
    }
    memcpy(v->packet->data, v->file + at, (size_t)len);
    (void)avcodec_send_packet(v->codec[which], v->packet);
    av_packet_unref(v->packet);
    while (avcodec_receive_frame(v->codec[which], v->fresh) == 0) {
        av_frame_unref(v->shown[which]);
        av_frame_move_ref(v->shown[which], v->fresh);
    }
}

int vp9_draw(vp9 *v, unsigned long frame, int w, int h, unsigned char *argb)
{
    const AVFrame *p = v->shown[0];
    const AVFrame *a = v->shown[1];
    dv_yuv y;
    int k;

    if (frame >= v->film->count) {
        return 0;
    }
    if (frame + 1UL < v->next) { /* round again */
        for (k = 0; k < 2; ++k) {
            if (v->codec[k] != 0) {
                avcodec_flush_buffers(v->codec[k]);
            }
        }
        v->next = 0UL;
    }
    for (; v->next <= frame; ++v->next) {
        const webm_piece *piece = &v->film->piece[v->next];

        vp9_piece(v, 0, piece->at, piece->len);
        if (v->codec[1] != 0) {
            vp9_piece(v, 1, piece->alpha_at, piece->alpha_len);
        }
    }
    if (p->data[0] == 0 || p->format != AV_PIX_FMT_YUV420P) {
        return 0;
    }
    for (k = 0; k < 3; ++k) {
        y.plane[k] = p->data[k];
        y.stride[k] = (long)p->linesize[k];
    }
    y.w = p->width;
    y.h = p->height;
    y.turn = 0;
    y.kind = (p->colorspace == AVCOL_SPC_BT709 ? DV_YUV_709 : 0) |
             (p->color_range == AVCOL_RANGE_JPEG ? DV_YUV_FULL : 0);
    if (a->data[0] == 0 || a->width != p->width || a->height != p->height ||
        (a->format != AV_PIX_FMT_YUV420P && a->format != AV_PIX_FMT_GRAY8)) {
        dv_film_through(argb, w, h, &y, 0, 0L);
    } else {
        dv_film_through(argb, w, h, &y, a->data[0], (long)a->linesize[0]);
    }
    return 1;
}
