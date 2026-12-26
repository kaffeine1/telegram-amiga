/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See dv_pictures.h.
 */

#include "dv_pictures.h"
#include "png.h"
#include "webp.h"

#include "tg_avatar.h"
#include "tg_gui_frontend.h"
#include "tg_gui_session.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DV_PICTURES 640 /* custom emoji are many and small */
#define DV_PICTURES_BYTES (24UL * 1024UL * 1024UL)
#define DV_PICTURE_FILE_MAX (8L * 1024L * 1024L)
#define DV_PICTURE_EDGE_MAX 4096
#define DV_PICTURE_WHOLE 1600 /* read whole, then made small, up to this */

#define DV_PICTURE_AVATAR 1
#define DV_PICTURE_PHOTO 2
#define DV_PICTURE_STICKER 3 /* four bytes a pixel, the others have three */

typedef struct dv_picture {
    int kind; /* 0 = free */
    unsigned long id_hi;
    unsigned long id_lo;
    int w;
    int h;
    unsigned char *rgb; /* 0 = looked for and not there */
    unsigned long used;
} dv_picture;

static dv_picture dv_pictures[DV_PICTURES];
static unsigned long dv_pictures_bytes = 0UL;
static unsigned long dv_pictures_clock = 0UL;

static unsigned long dv_picture_bytes(int kind, int w, int h)
{
    return (unsigned long)w * (unsigned long)h *
           (kind == DV_PICTURE_STICKER ? 4UL : 3UL);
}

static void dv_picture_drop(dv_picture *p)
{
    if (p->rgb != 0) {
        dv_pictures_bytes -= dv_picture_bytes(p->kind, p->w, p->h);
        free(p->rgb);
    }
    memset(p, 0, sizeof(*p));
}

static dv_picture *dv_picture_find(int kind, unsigned long id_hi,
                                   unsigned long id_lo, int w, int h)
{
    int i;

    for (i = 0; i < DV_PICTURES; ++i) {
        dv_picture *p = &dv_pictures[i];

        if (p->kind == kind && p->id_hi == id_hi && p->id_lo == id_lo &&
            p->w == w && p->h == h) {
            p->used = ++dv_pictures_clock;
            return p;
        }
    }
    return 0;
}

/* A free place with room for `bytes`: the ones not used for longest go. */
static dv_picture *dv_picture_place(unsigned long bytes)
{
    for (;;) {
        dv_picture *oldest = 0;
        dv_picture *empty = 0;
        int i;

        for (i = 0; i < DV_PICTURES; ++i) {
            dv_picture *p = &dv_pictures[i];

            if (p->kind == 0) {
                empty = p;
            } else if (oldest == 0 || p->used < oldest->used) {
                oldest = p;
            }
        }
        if (empty != 0 && (dv_pictures_bytes + bytes <= DV_PICTURES_BYTES ||
                           oldest == 0)) {
            return empty;
        }
        dv_picture_drop(oldest);
    }
}

static unsigned char *dv_file_read(const char *path, unsigned long *len)
{
    FILE *file = fopen(path, "rb");
    unsigned char *data = 0;
    long size;

    if (file == 0) {
        return 0;
    }
    if (fseek(file, 0L, SEEK_END) == 0 && (size = ftell(file)) > 0L &&
        size <= DV_PICTURE_FILE_MAX && fseek(file, 0L, SEEK_SET) == 0) {
        data = (unsigned char *)malloc((size_t)size);
        if (data != 0 && fread(data, 1U, (size_t)size, file) !=
                             (size_t)size) {
            free(data);
            data = 0;
        }
        *len = (unsigned long)size;
    }
    fclose(file);
    return data;
}

/* The size a picture is read at to fill w x h with its own shape: one side
   fits, the other is cut. A very long one is squeezed rather than read at
   any size. */
static void dv_picture_fill(unsigned long sw, unsigned long sh, int w, int h,
                            int *to_w, int *to_h)
{
    *to_w = w;
    *to_h = h;
    if (sw == 0UL || sh == 0UL) {
        return;
    }
    *to_h = (int)((double)sh * (double)w / (double)sw + 0.5);
    if (*to_h < h) {
        *to_h = h;
        *to_w = (int)((double)sw * (double)h / (double)sh + 0.5);
    }
    *to_w = *to_w < w ? w : *to_w > 4 * w ? 4 * w : *to_w;
    *to_h = *to_h > 4 * h ? 4 * h : *to_h;
    if (*to_w - w <= 2 && *to_h - h <= 2) { /* a rounding, not a cut */
        *to_w = w;
        *to_h = h;
    }
}

/* The middle of a picture, w x h. */
static void dv_picture_middle(unsigned char *out, int w, int h,
                              const unsigned char *rgb, int from_w,
                              int from_h)
{
    const unsigned char *from =
        rgb + ((size_t)((from_h - h) / 2) * (size_t)from_w +
               (size_t)((from_w - w) / 2)) * 3U;
    int y;

    for (y = 0; y < h; ++y) {
        memcpy(out + (size_t)y * (size_t)w * 3U,
               from + (size_t)y * (size_t)from_w * 3U, (size_t)w * 3U);
    }
}

/* Where pixel `at` of `to` begins among `from` ones, in 256ths. */
static unsigned long dv_edge(int at, int from, int to)
{
    return (unsigned long)((double)at * (double)from * 256.0 / (double)to);
}

/* Those at its edges count for the part of them it covers. */
int dv_picture_shrink(unsigned char *out, const unsigned char *rgb, int w,
                      int h, int to_w, int to_h)
{
    unsigned long *edge =
        (unsigned long *)malloc((size_t)(to_w + 1) * sizeof(*edge));
    int x;
    int y;

    if (edge == 0) {
        return 1;
    }
    for (x = 0; x <= to_w; ++x) {
        edge[x] = dv_edge(x, w, to_w);
    }
    for (y = 0; y < to_h; ++y) {
        unsigned long y0 = dv_edge(y, h, to_h);
        unsigned long y1 = dv_edge(y + 1, h, to_h);

        for (x = 0; x < to_w; ++x, out += 3) {
            unsigned long sum[3] = {0UL, 0UL, 0UL};
            unsigned long all = 0UL;
            unsigned long sy;

            for (sy = y0 >> 8; sy << 8 < y1; ++sy) {
                unsigned long top = sy << 8 > y0 ? sy << 8 : y0;
                unsigned long end = (sy + 1UL) << 8 < y1 ? (sy + 1UL) << 8
                                                         : y1;
                unsigned long sx = edge[x] >> 8;
                const unsigned char *from =
                    rgb + ((size_t)sy * (size_t)w + (size_t)sx) * 3U;

                for (; sx << 8 < edge[x + 1]; ++sx, from += 3) {
                    unsigned long left = sx << 8 > edge[x] ? sx << 8
                                                           : edge[x];
                    unsigned long right = (sx + 1UL) << 8 < edge[x + 1]
                                              ? (sx + 1UL) << 8
                                              : edge[x + 1];
                    unsigned long part =
                        ((end - top) * (right - left) + 128UL) >> 8;

                    sum[0] += from[0] * part;
                    sum[1] += from[1] * part;
                    sum[2] += from[2] * part;
                    all += part;
                }
            }
            all = all == 0UL ? 1UL : all;
            out[0] = (unsigned char)((sum[0] + all / 2UL) / all);
            out[1] = (unsigned char)((sum[1] + all / 2UL) / all);
            out[2] = (unsigned char)((sum[2] + all / 2UL) / all);
        }
    }
    free(edge);
    return 0;
}

/* The size a JPEG says it has, and whether it comes in several passes, for
   the datatypes to read. 0 = found. */
static int dv_jpeg_size(const unsigned char *data, unsigned long len, int *w,
                        int *h, int *passes)
{
    unsigned long at = 2UL;

    while (at + 9UL <= len && data[at] == 0xffU) {
        unsigned int mark = data[at + 1UL];

        if (mark == 0xffU) { /* filling */
            ++at;
            continue;
        }
        if (mark >= 0xc0U && mark <= 0xcfU && mark != 0xc4U &&
            mark != 0xc8U && mark != 0xccU) {
            *h = (int)data[at + 5UL] << 8 | (int)data[at + 6UL];
            *w = (int)data[at + 7UL] << 8 | (int)data[at + 8UL];
            *passes = mark == 0xc2U;
            return *w > 0 && *h > 0 ? 0 : 1;
        }
        at += 2UL + ((unsigned long)data[at + 2UL] << 8 |
                     (unsigned long)data[at + 3UL]);
    }
    return 1;
}

/* A photo at the size asked for. A bigger one is read as it is and then
   made small, or thin lines come out broken. 0 = done. */
static int dv_picture_jpeg(const char *path, const unsigned char *file,
                           unsigned long len, unsigned char *out, int w,
                           int h)
{
    int passes = 0;
    int sw = 0;
    int sh = 0;

    if (png_is(file, len)) {
        unsigned char *whole = png_rgb(file, len, &sw, &sh);

        if (whole != 0) {
            passes = 0;
            if (sw > w && sh > h) {
                passes = dv_picture_shrink(out, whole, sw, sh, w, h);
            } else {
                dv_picture_part(out, w, h, whole, sw, sh, w, h, 0, 0, 1);
            }
            free(whole);
            return passes;
        }
    }
    if (dv_jpeg_size(file, len, &sw, &sh, &passes) == 0 &&
        sw <= DV_PICTURE_WHOLE && sh <= DV_PICTURE_WHOLE) {
        if (passes) {
            unsigned char *whole = 0;
            int rc = tg_image_dt_decode_rgb_max(
                path, DV_C_BG, DV_PICTURE_EDGE_MAX, &whole, &sw, &sh);

            if (rc == 0 && whole != 0) {
                if (sw > w && sh > h) {
                    rc = dv_picture_shrink(out, whole, sw, sh, w, h);
                } else {
                    dv_picture_part(out, w, h, whole, sw, sh, w, h, 0, 0, 1);
                }
            }
            free(whole);
            return rc;
        }
        if (sw > w && sh > h) {
            unsigned char *whole =
                (unsigned char *)malloc((size_t)sw * (size_t)sh * 3U);
            int rc = 1;

            if (whole != 0 &&
                tg_image_decode_jpeg_scaled(file, len, whole, sw, sh,
                                            DV_PICTURE_EDGE_MAX) == 0) {
                rc = dv_picture_shrink(out, whole, sw, sh, w, h);
            }
            free(whole);
            if (rc == 0) {
                return 0;
            }
        } else if ((sw < w || sh < h) &&
                   tg_image_decode_jpeg_bilinear_scaled(
                       file, len, out, w, h, DV_PICTURE_EDGE_MAX) == 0) {
            return 0;
        }
    }
    return tg_image_decode_jpeg_scaled(file, len, out, w, h,
                                       DV_PICTURE_EDGE_MAX);
}

/* A sticker's file in w x h, four bytes a pixel. A WebP picture, as nearly
   all of them are, is read here. A datatype gives the colours of any other
   over a ground of one's own: over black and over white, what the two differ
   by is what shows through. 0 = done. */
static int dv_picture_sticker(const char *path, const unsigned char *file,
                              unsigned long len, unsigned char *out, int w,
                              int h)
{
    size_t bytes = (size_t)w * (size_t)h * 3U;
    unsigned char *two;
    size_t i;
    int rc;
    int k;

    if (webp_is(file, len) && webp_draw(file, len, w, h, out)) {
        return 0;
    }
    two = (unsigned char *)malloc(bytes * 2U);
    rc = two != 0 ? 0 : 1;
    if (rc == 0 && !png_is(file, len) &&
        (len < 12UL || memcmp(file, "RIFF", 4U) != 0)) {
        rc = dv_picture_jpeg(path, file, len, two, w, h);
        if (rc == 0) {
            memcpy(two + bytes, two, bytes);
        }
    } else {
        for (k = 0; k < 2 && rc == 0; ++k) {
            unsigned char *rgb = 0;
            int sw = 0;
            int sh = 0;

            rgb = png_over(file, len, 255 * k, &sw, &sh);
            if (rgb == 0) {
                rc = tg_image_dt_decode_rgb(
                    path, k == 0 ? 0UL : 0xffffffUL, &rgb, &sw, &sh);
            }
            if (rc == 0) {
                rc = dv_picture_shrink(two + (size_t)k * bytes, rgb, sw, sh,
                                       w, h);
            }
            free(rgb);
        }
    }
    for (i = 0U; rc == 0 && i < bytes; i += 3U, out += 4) {
        const unsigned char *black = two + i;
        const unsigned char *white = black + bytes;
        int a = 255 - ((int)white[0] + white[1] + white[2] - black[0] -
                       black[1] - black[2] + 1) / 3;

        a = a < 0 ? 0 : a > 255 ? 255 : a;
        out[0] = (unsigned char)a;
        for (k = 0; k < 3; ++k) {
            int v = a == 0 ? 0 : (black[k] * 255 + a / 2) / a;

            out[k + 1] = (unsigned char)(v > 255 ? 255 : v);
        }
    }
    free(two);
    return rc;
}

static const unsigned char *dv_picture_get(int kind, unsigned long id_hi,
                                           unsigned long id_lo, int w, int h,
                                           int full_w, int full_h,
                                           const char *path)
{
    unsigned long bytes = dv_picture_bytes(kind, w, h);
    unsigned long len = 0UL;
    unsigned char *file;
    unsigned char *full = 0;
    int cut = full_w != w || full_h != h;
    dv_picture *p = dv_picture_place(bytes);

    p->kind = kind;
    p->id_hi = id_hi;
    p->id_lo = id_lo;
    p->w = w;
    p->h = h;
    p->used = ++dv_pictures_clock;
    file = path[0] != '\0' ? dv_file_read(path, &len) : 0;
    if (file == 0) {
        return 0;
    }
    tg_gui_window_photo_cache_file_used(path);
    p->rgb = (unsigned char *)malloc((size_t)bytes);
    if (p->rgb != 0) {
        dv_pictures_bytes += bytes;
        if (cut) {
            full = (unsigned char *)malloc((size_t)full_w * (size_t)full_h *
                                           3U);
        }
        if ((cut && full == 0) ||
            (kind == DV_PICTURE_AVATAR
                 ? tg_avatar_decode_jpeg(file, len, p->rgb, w, h)
             : kind == DV_PICTURE_STICKER
                 ? dv_picture_sticker(path, file, len, p->rgb, w, h)
                 : dv_picture_jpeg(path, file, len, cut ? full : p->rgb,
                                   full_w, full_h)) != 0) {
            dv_pictures_bytes -= bytes;
            free(p->rgb);
            p->rgb = 0;
        } else if (cut) {
            dv_picture_middle(p->rgb, w, h, full, full_w, full_h);
        }
        free(full);
    }
    free(file);
    return p->rgb;
}

/* The few pixels Telegram sends along with a name, made smooth: what there
   is until the picture itself is here. 0 = none. */
#define DV_THUMB 40
static unsigned char *dv_thumb(unsigned long id_hi, unsigned long id_lo,
                               int size)
{
    static unsigned char small[DV_THUMB * DV_THUMB * 3];
    const unsigned char *thumb = 0;
    unsigned long len = 0UL;
    unsigned char *rgb;
    int x;
    int y;
    int k;

    if (size < 2 ||
        !tg_mtproto_avatar_thumb_lookup(id_hi, id_lo, &thumb, &len) ||
        tg_avatar_decode_stripped(thumb, len, small, DV_THUMB, DV_THUMB) !=
            0) {
        return 0;
    }
    rgb = (unsigned char *)malloc((size_t)size * (size_t)size * 3U);
    for (y = 0; rgb != 0 && y < size; ++y) {
        int fy = y * (DV_THUMB - 1) * 256 / (size - 1);
        int y0 = fy >> 8;
        int y1 = y0 + 1 < DV_THUMB ? y0 + 1 : y0;

        for (x = 0; x < size; ++x) {
            int fx = x * (DV_THUMB - 1) * 256 / (size - 1);
            int x0 = fx >> 8;
            int x1 = x0 + 1 < DV_THUMB ? x0 + 1 : x0;

            for (k = 0; k < 3; ++k) {
                int up = small[(y0 * DV_THUMB + x0) * 3 + k] *
                             (256 - (fx & 255)) +
                         small[(y0 * DV_THUMB + x1) * 3 + k] * (fx & 255);
                int down = small[(y1 * DV_THUMB + x0) * 3 + k] *
                               (256 - (fx & 255)) +
                           small[(y1 * DV_THUMB + x1) * 3 + k] * (fx & 255);

                rgb[(y * size + x) * 3 + k] = (unsigned char)(
                    ((up >> 8) * (256 - (fy & 255)) +
                     (down >> 8) * (fy & 255)) >> 8);
            }
        }
    }
    return rgb;
}

#define DV_WANTED 64

static struct {
    int no_avatars;
    int no_photos;
    unsigned long wanted[DV_WANTED][2]; /* photos asked for one by one */
    unsigned long wants;
    unsigned long ruled;
} dv_rules;

void dv_pictures_rules(int avatars, int photos)
{
    dv_rules.no_avatars = !avatars;
    dv_rules.no_photos = !photos;
    ++dv_rules.ruled;
}

int dv_pictures_loads(void)
{
    return !dv_rules.no_photos;
}

unsigned long dv_pictures_ruled(void)
{
    return dv_rules.ruled;
}

void dv_pictures_want(unsigned long id_hi, unsigned long id_lo)
{
    unsigned long *one = dv_rules.wanted[dv_rules.wants++ % DV_WANTED];

    one[0] = id_hi;
    one[1] = id_lo;
    ++dv_rules.ruled;
}

int dv_pictures_waits(const tg_gui_message *m)
{
    char path[64];
    FILE *f;
    int k;

    if (!dv_rules.no_photos || !m->has_photo) {
        return 0;
    }
    for (k = 0; k < DV_WANTED; ++k) {
        if (dv_rules.wanted[k][0] == m->photo_id_hi &&
            dv_rules.wanted[k][1] == m->photo_id_lo) {
            return 0;
        }
    }
    if (tg_gui_session_photo_cache_path(path, sizeof(path), m->photo_id_hi,
                                        m->photo_id_lo,
                                        TG_GUI_PHOTO_KIND_INLINE) != 0) {
        return 0;
    }
    f = fopen(path, "rb");
    if (f != 0) {
        fclose(f);
    }
    return f == 0;
}

const unsigned char *dv_pictures_avatar(dv_canvas *c, unsigned long id_hi,
                                        unsigned long id_lo, int size)
{
    dv_picture *p;
    char path[48];

    (void)c;
    if (dv_rules.no_avatars || (id_hi == 0UL && id_lo == 0UL)) {
        return 0;
    }
    /* named at every paint: what is on screen comes first */
    tg_gui_session_avatar_want(id_hi, id_lo);
    p = dv_picture_find(DV_PICTURE_AVATAR, id_hi, id_lo, size, size);
    if (p == 0) {
        const unsigned char *rgb;

        sprintf(path, "avatars/tgav%08lx%08lx.jpg", id_hi, id_lo);
        rgb = dv_picture_get(DV_PICTURE_AVATAR, id_hi, id_lo, size, size,
                             size, size, path);
        if (rgb != 0) {
            return rgb;
        }
        p = dv_picture_find(DV_PICTURE_AVATAR, id_hi, id_lo, size, size);
    }
    if (p != 0 && p->rgb == 0) {
        p->rgb = dv_thumb(id_hi, id_lo, size);
        if (p->rgb != 0) {
            dv_pictures_bytes += (unsigned long)size * (unsigned long)size *
                                 3UL;
        }
    }
    return p != 0 ? p->rgb : 0;
}

/* The picture with that number, pw x ph as Telegram has it, in w x h. */
static const unsigned char *dv_picture_by(int kind, unsigned long id_hi,
                                          unsigned long id_lo,
                                          unsigned long pw, unsigned long ph,
                                          int w, int h)
{
    dv_picture *p;
    char path[64];
    int full_w;
    int full_h;

    if (id_hi == 0UL && id_lo == 0UL) {
        return 0;
    }
    p = dv_picture_find(kind, id_hi, id_lo, w, h);
    if (p != 0 && p->rgb != 0) {
        return p->rgb;
    }
    /* asked for at every paint, or it leaves the session's queue */
    if (tg_gui_session_request_inline_photo(id_hi, id_lo) != 2) {
        return 0;
    }
    if (p != 0) {
        return 0; /* there, and not to be read */
    }
    if (tg_gui_session_photo_cache_path(path, sizeof(path), id_hi, id_lo,
                                        TG_GUI_PHOTO_KIND_INLINE) != 0) {
        path[0] = '\0';
    }
    full_w = w;
    full_h = h;
    if (kind == DV_PICTURE_PHOTO) {
        dv_picture_fill(pw, ph, w, h, &full_w, &full_h);
    }
    return dv_picture_get(kind, id_hi, id_lo, w, h, full_w, full_h, path);
}

static const unsigned char *dv_picture_of(int kind, const tg_gui_message *m,
                                          int w, int h)
{
    return dv_picture_by(kind, m->photo_id_hi, m->photo_id_lo,
                         m->photo_width, m->photo_height, w, h);
}

const unsigned char *dv_pictures_own(dv_canvas *c, int slot, int size,
                                     int *inked)
{
    unsigned long hi;
    unsigned long lo;

    (void)c;
    return tg_gui_session_own_emoji(slot, &hi, &lo, inked)
               ? dv_picture_by(DV_PICTURE_STICKER, hi, lo, 0UL, 0UL, size,
                               size)
               : 0;
}

const unsigned char *dv_pictures_photo(dv_canvas *c, const tg_gui_message *m,
                                       int w, int h)
{
    (void)c;
    if ((m->id != 0UL || !m->has_document) && dv_pictures_waits(m)) {
        return 0; /* those of the GIFs' panel, without an id, come */
    }
    return dv_picture_of(DV_PICTURE_PHOTO, m, w, h);
}

const unsigned char *dv_pictures_sticker(dv_canvas *c,
                                         const tg_gui_message *m, int w,
                                         int h)
{
    (void)c;
    return dv_picture_of(DV_PICTURE_STICKER, m, w, h);
}

unsigned char *dv_picture_file(const char *path, int w, int h, int *got_w,
                               int *got_h)
{
    unsigned char *rgb = 0;
    unsigned char *fit;
    int full_w = 0;
    int full_h = 0;
    int out_w;
    int out_h;

    /* the system's datatypes read it at whatever size it has */
    if (tg_image_dt_decode_rgb_max(path, DV_C_BG, DV_PICTURE_EDGE_MAX, &rgb,
                                   &full_w, &full_h) != 0 ||
        rgb == 0) {
        return 0;
    }
    if (full_w <= w && full_h <= h) {
        *got_w = full_w;
        *got_h = full_h;
        return rgb;
    }
    out_w = w;
    out_h = (int)((double)full_h * (double)w / (double)full_w);
    if (out_h > h) {
        out_h = h;
        out_w = (int)((double)full_w * (double)h / (double)full_h);
    }
    out_w = out_w < 1 ? 1 : out_w;
    out_h = out_h < 1 ? 1 : out_h;
    fit = (unsigned char *)malloc((size_t)out_w * (size_t)out_h * 3U);
    if (fit != 0 &&
        dv_picture_shrink(fit, rgb, full_w, full_h, out_w, out_h) != 0) {
        free(fit);
        fit = 0;
    }
    free(rgb);
    *got_w = out_w;
    *got_h = out_h;
    return fit;
}

/* rgb fills the place `at` of `out`, what is too much of it left out. */
static void dv_album_put(unsigned char *out, int out_w, const dv_cell *at,
                         const unsigned char *rgb, int w, int h)
{
    unsigned char *less = 0;
    unsigned char *cut = (unsigned char *)malloc((size_t)at->w *
                                                 (size_t)at->h * 3U);
    int to_w = at->w;
    int to_h = (int)((double)h * (double)at->w / (double)w + 0.5);
    int k;

    if (cut == 0) {
        return;
    }
    if (to_h < at->h) {
        to_h = at->h;
        to_w = (int)((double)w * (double)at->h / (double)h + 0.5);
        to_w = to_w < at->w ? at->w : to_w;
    }
    if (to_w < w && to_h < h) {
        less = (unsigned char *)malloc((size_t)to_w * (size_t)to_h * 3U);
        if (less != 0 && dv_picture_shrink(less, rgb, w, h, to_w, to_h) == 0) {
            rgb = less;
            w = to_w;
            h = to_h;
        }
    }
    dv_picture_part(cut, at->w, at->h, rgb, w, h, to_w, to_h,
                    (to_w - at->w) / 2, (to_h - at->h) / 2, 1);
    for (k = 0; k < at->h; ++k) {
        memcpy(out + ((size_t)(at->y + k) * (size_t)out_w + (size_t)at->x) *
                         3U,
               cut + (size_t)k * (size_t)at->w * 3U, (size_t)at->w * 3U);
    }
    free(less);
    free(cut);
}

unsigned char *dv_picture_album(const char *const *path, int count, int w,
                                int *got_h)
{
    unsigned char *out = 0;
    time_t began = time(0);
    int high = 0;

    while (count > 0) {
        unsigned char *rgb[DV_ALBUM_MAX];
        dv_cell cell[DV_ALBUM_MAX];
        int size[DV_ALBUM_MAX][2];
        unsigned char *more;
        int n = count < DV_ALBUM_MAX ? count : DV_ALBUM_MAX;
        int from = high > 0 ? high + DV_ALBUM_GAP : 0;
        int k;

        for (k = 0; k < n; ++k) {
            if (time(0) - began > DV_ALBUM_SECONDS) {
                while (k > 0) {
                    free(rgb[--k]);
                }
                free(out);
                return 0;
            }
            size[k][0] = size[k][1] = w;
            rgb[k] = dv_picture_file(path[k], w, w, &size[k][0], &size[k][1]);
            cell[k].w = size[k][0];
            cell[k].h = size[k][1];
        }
        high = from + dv_album_layout(cell, n, w);
        more = (unsigned char *)realloc(out, (size_t)w * (size_t)high * 3U);
        if (more != 0) {
            memset(more + (size_t)w * (size_t)(from > 0 ? from - DV_ALBUM_GAP
                                                        : 0) * 3U,
                   0xff,
                   (size_t)w * (size_t)(high - (from > 0 ? from - DV_ALBUM_GAP
                                                         : 0)) * 3U);
        }
        for (k = 0; k < n; ++k) {
            cell[k].y += from;
            if (more != 0 && rgb[k] != 0) {
                dv_album_put(more, w, &cell[k], rgb[k], size[k][0],
                             size[k][1]);
            }
            free(rgb[k]);
        }
        if (more == 0) {
            free(out);
            return 0;
        }
        out = more;
        path += n;
        count -= n;
    }
    *got_h = high;
    return out;
}

unsigned char *dv_picture_quarter(const unsigned char *rgb, int w, int h)
{
    unsigned char *out = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
    int x;
    int y;

    for (y = 0; y < h && out != 0; ++y) {
        unsigned char *to = out + ((size_t)(w - 1) * (size_t)h +
                                   (size_t)y) * 3U;

        for (x = 0; x < w; ++x, rgb += 3, to -= (size_t)h * 3U) {
            to[0] = rgb[0];
            to[1] = rgb[1];
            to[2] = rgb[2];
        }
    }
    return out;
}

unsigned char *dv_picture_whole(const char *path, int *w, int *h)
{
    unsigned long len = 0UL;
    unsigned char *file = dv_file_read(path, &len);
    unsigned char *rgb = 0;
    int passes = 0;

    if (file == 0) {
        return 0;
    }
    tg_gui_window_photo_cache_file_used(path);
    if (dv_jpeg_size(file, len, w, h, &passes) == 0 && !passes &&
        *w <= DV_PICTURE_EDGE_MAX && *h <= DV_PICTURE_EDGE_MAX) {
        rgb = (unsigned char *)malloc((size_t)*w * (size_t)*h * 3U);
        if (rgb != 0 && tg_image_decode_jpeg_scaled(file, len, rgb, *w, *h,
                                                    DV_PICTURE_EDGE_MAX) !=
                            0) {
            free(rgb);
            rgb = 0;
        }
    }
    free(file);
    if (rgb == 0 && /* a kind only the system reads */
        tg_image_dt_decode_rgb_max(path, DV_C_BG, DV_PICTURE_EDGE_MAX, &rgb,
                                   w, h) != 0) {
        return 0;
    }
    return rgb;
}

/* Where pixel `at` of `to` is among `from` ones, in 256ths, from the middle
   of one to the middle of the other. */
static long dv_part_at(int at, int from, int to)
{
    double p = ((double)at + 0.5) * (double)from * 256.0 / (double)to - 128.0;
    double most = (double)(from - 1) * 256.0;

    return (long)(p < 0.0 ? 0.0 : p > most ? most : p);
}

void dv_picture_part(unsigned char *out, int w, int h,
                     const unsigned char *rgb, int rgb_w, int rgb_h, int to_w,
                     int to_h, int x, int y, int smooth)
{
    long *col;
    int px;
    int py;

    if (to_w == rgb_w && to_h == rgb_h) {
        for (py = 0; py < h; ++py) {
            memcpy(out + (size_t)py * (size_t)w * 3U,
                   rgb + ((size_t)(y + py) * (size_t)rgb_w + (size_t)x) * 3U,
                   (size_t)w * 3U);
        }
        return;
    }
    col = (long *)malloc((size_t)w * sizeof(*col));
    if (col == 0) {
        memset(out, 0, (size_t)w * (size_t)h * 3U);
        return;
    }
    for (px = 0; px < w; ++px) {
        col[px] = dv_part_at(x + px, rgb_w, to_w);
    }
    for (py = 0; py < h; ++py) {
        long sy = dv_part_at(y + py, rgb_h, to_h);
        const unsigned char *row =
            rgb + (size_t)((smooth ? sy : sy + 128L) >> 8) * (size_t)rgb_w *
                      3U;
        const unsigned char *under =
            (sy >> 8) + 1L < (long)rgb_h ? row + (size_t)rgb_w * 3U : row;
        int fy = (int)(sy & 255L);

        for (px = 0; px < w; ++px, out += 3) {
            const unsigned char *a;
            const unsigned char *b;
            long at = col[px];
            int fx = (int)(at & 255L);
            int on;
            int k;

            if (!smooth) {
                a = row + ((at + 128L) >> 8) * 3L;
                out[0] = a[0];
                out[1] = a[1];
                out[2] = a[2];
                continue;
            }
            a = row + (at >> 8) * 3L;
            b = under + (at >> 8) * 3L;
            on = (at >> 8) + 1L < (long)rgb_w ? 3 : 0;
            for (k = 0; k < 3; ++k) {
                int up = a[k] * (256 - fx) + a[k + on] * fx;
                int down = b[k] * (256 - fx) + b[k + on] * fx;

                out[k] = (unsigned char)((up * (256 - fy) + down * fy +
                                          32768) >> 16);
            }
        }
    }
    free(col);
}

void dv_pictures_arrived(void)
{
    int i;

    for (i = 0; i < DV_PICTURES; ++i) {
        if (dv_pictures[i].rgb == 0) {
            dv_picture_drop(&dv_pictures[i]);
        }
    }
}

void dv_pictures_avatar_arrived(unsigned long id_hi, unsigned long id_lo)
{
    int i;

    for (i = 0; i < DV_PICTURES; ++i) {
        if (dv_pictures[i].kind == DV_PICTURE_AVATAR &&
            dv_pictures[i].id_hi == id_hi && dv_pictures[i].id_lo == id_lo) {
            dv_picture_drop(&dv_pictures[i]);
        }
    }
}

void dv_pictures_free(void)
{
    int i;

    for (i = 0; i < DV_PICTURES; ++i) {
        dv_picture_drop(&dv_pictures[i]);
    }
}

unsigned long dv_pictures_now(void)
{
    return dv_pictures_clock;
}

int dv_pictures_held(int avatar, unsigned long id_hi, unsigned long id_lo,
                     unsigned long since)
{
    int i;

    for (i = 0; i < DV_PICTURES; ++i) {
        const dv_picture *p = &dv_pictures[i];

        if (p->id_lo == id_lo && p->id_hi == id_hi && p->kind != 0 &&
            (p->kind == DV_PICTURE_AVATAR) == (avatar != 0) &&
            p->used > since) {
            return 1;
        }
    }
    return 0;
}
