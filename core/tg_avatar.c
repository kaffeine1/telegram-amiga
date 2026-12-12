/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Avatar v1: expand a Telegram "stripped thumb" (the ~30-40 byte inline JPEG
 * skeleton in userProfilePhoto/chatPhoto) into a real baseline JPEG, decode it
 * with the vendored TJpgDec, and scale to a small RGB square. The 623-byte
 * header template and the [164]=h/[166]=w patch rule are byte-exact from
 * tdesktop (via Telethon utils.stripped_photo_to_jpg); invariants are asserted
 * in tg_avatar_self_test.
 */

#include <stdlib.h>
#include <string.h>
#include "tg_avatar.h"
#include "tg_file.h"
#include "tg_rare_heap.h"
#include "../third_party/tjpgd/tjpgd.h"

static const unsigned char tg_avatar_jpeg_header[623] = {
    0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01,
    0x01, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0xff, 0xdb, 0x00, 0x43,
    0x00, 0x28, 0x1c, 0x1e, 0x23, 0x1e, 0x19, 0x28, 0x23, 0x21, 0x23, 0x2d,
    0x2b, 0x28, 0x30, 0x3c, 0x64, 0x41, 0x3c, 0x37, 0x37, 0x3c, 0x7b, 0x58,
    0x5d, 0x49, 0x64, 0x91, 0x80, 0x99, 0x96, 0x8f, 0x80, 0x8c, 0x8a, 0xa0,
    0xb4, 0xe6, 0xc3, 0xa0, 0xaa, 0xda, 0xad, 0x8a, 0x8c, 0xc8, 0xff, 0xcb,
    0xda, 0xee, 0xf5, 0xff, 0xff, 0xff, 0x9b, 0xc1, 0xff, 0xff, 0xff, 0xfa,
    0xff, 0xe6, 0xfd, 0xff, 0xf8, 0xff, 0xdb, 0x00, 0x43, 0x01, 0x2b, 0x2d,
    0x2d, 0x3c, 0x35, 0x3c, 0x76, 0x41, 0x41, 0x76, 0xf8, 0xa5, 0x8c, 0xa5,
    0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8,
    0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8,
    0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8,
    0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8, 0xf8,
    0xf8, 0xf8, 0xff, 0xc0, 0x00, 0x11, 0x08, 0x00, 0x00, 0x00, 0x00, 0x03,
    0x01, 0x22, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11, 0x01, 0xff, 0xc4, 0x00,
    0x1f, 0x00, 0x00, 0x01, 0x05, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05,
    0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0xff, 0xc4, 0x00, 0xb5, 0x10, 0x00,
    0x02, 0x01, 0x03, 0x03, 0x02, 0x04, 0x03, 0x05, 0x05, 0x04, 0x04, 0x00,
    0x00, 0x01, 0x7d, 0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21,
    0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81,
    0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24,
    0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25,
    0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a,
    0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56,
    0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a,
    0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86,
    0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99,
    0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3,
    0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6,
    0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9,
    0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1,
    0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xff, 0xc4, 0x00,
    0x1f, 0x01, 0x00, 0x03, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05,
    0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0xff, 0xc4, 0x00, 0xb5, 0x11, 0x00,
    0x02, 0x01, 0x02, 0x04, 0x04, 0x03, 0x04, 0x07, 0x05, 0x04, 0x04, 0x00,
    0x01, 0x02, 0x77, 0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31,
    0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08,
    0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15,
    0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18,
    0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39,
    0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55,
    0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69,
    0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84,
    0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97,
    0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa,
    0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4,
    0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7,
    0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea,
    0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xff, 0xda, 0x00,
    0x0c, 0x03, 0x01, 0x00, 0x02, 0x11, 0x03, 0x11, 0x00, 0x3f, 0x00
};

int tg_avatar_expand_stripped(const unsigned char *stripped,
                              unsigned long stripped_len,
                              unsigned char *out, unsigned long out_cap,
                              unsigned long *out_len)
{
    unsigned long need;

    if (stripped == 0 || out == 0 || out_len == 0 || stripped_len < 3UL ||
        stripped[0] != 0x01U) {
        return 1;
    }
    need = sizeof(tg_avatar_jpeg_header) + (stripped_len - 3UL) + 2UL;
    if (need > out_cap) {
        return 1;
    }
    memcpy(out, tg_avatar_jpeg_header, sizeof(tg_avatar_jpeg_header));
    out[164] = stripped[1]; /* height low byte */
    out[166] = stripped[2]; /* width  low byte */
    memcpy(out + sizeof(tg_avatar_jpeg_header), stripped + 3,
           stripped_len - 3UL);
    out[need - 2UL] = 0xffU;
    out[need - 1UL] = 0xd9U;
    *out_len = need;
    return 0;
}

/* tjpgd input/output plumbing: decode FROM a memory buffer INTO a fixed RGB888
   frame capped at TG_AVATAR_SRC_MAX^2 (stripped thumbs are ~40 px). */
typedef struct tg_avatar_io {
    const unsigned char *data;
    unsigned long size;
    unsigned long pos;
    unsigned char *rgb;   /* TG_AVATAR_SRC_MAX * TG_AVATAR_SRC_MAX * 3 */
    unsigned int w;
    unsigned int h;
    unsigned int stride;
} tg_avatar_io;

static size_t tg_avatar_in(JDEC *jd, uint8_t *buf, size_t len)
{
    tg_avatar_io *io = (tg_avatar_io *)jd->device;

    if (io->pos + len > io->size) {
        len = (size_t)(io->size - io->pos);
    }
    if (buf != 0 && len > 0) {
        memcpy(buf, io->data + io->pos, len);
    }
    io->pos += len;
    return len;
}

static int tg_avatar_out(JDEC *jd, void *bitmap, JRECT *rect)
{
    tg_avatar_io *io = (tg_avatar_io *)jd->device;
    const unsigned char *src = (const unsigned char *)bitmap;
    unsigned int y;
    unsigned int x;

    for (y = rect->top; y <= rect->bottom; ++y) {
        for (x = rect->left; x <= rect->right; ++x) {
            if (x < io->w && y < io->h) {
                unsigned char *d = io->rgb +
                    (((unsigned long)y * io->stride + x) * 3UL);
                d[0] = src[0];
                d[1] = src[1];
                d[2] = src[2];
            }
            src += 3;
        }
    }
    return 1;
}

static void tg_image_scale_axis(unsigned int pos,
                                unsigned int dst_size,
                                unsigned int src_size,
                                int *index0,
                                int *index1,
                                unsigned long *fraction)
{
    unsigned long numerator;
    unsigned long denominator;
    unsigned long whole;
    unsigned long remainder;

    numerator = 0UL;
    denominator = 1UL;
    if (dst_size > 1U && src_size > 1U) {
        numerator = (unsigned long)pos * (unsigned long)(src_size - 1U);
        denominator = (unsigned long)(dst_size - 1U);
    }
    whole = numerator / denominator;
    remainder = numerator % denominator;
    *index0 = (int)whole;
    if (index1 != 0) {
        *index1 = *index0 + 1 < (int)src_size ? *index0 + 1 : *index0;
    }
    *fraction = (remainder * 65536UL) / denominator;
}

static int tg_image_scale_rgb_bilinear_stride(
    const unsigned char *src_rgb, int sw, int sh, int src_stride,
    unsigned char *dst_rgb, int dw, int dh)
{
    int *x_index;
    unsigned short *x_fraction;
    int y;
    int x;

    if (src_rgb == 0 || dst_rgb == 0 || sw <= 0 || sh <= 0 ||
        src_stride < sw || dw <= 0 || dh <= 0 ||
        sw > 65535 || sh > 65535 || dw > 65535 || dh > 65535) {
        return 1;
    }
    x_index = (int *)malloc((size_t)dw * sizeof(*x_index));
    x_fraction =
        (unsigned short *)malloc((size_t)dw * sizeof(*x_fraction));
    if (x_index == 0 || x_fraction == 0) {
        free(x_index);
        free(x_fraction);
        return 1;
    }
    for (x = 0; x < dw; ++x) {
        unsigned long fx;

        tg_image_scale_axis((unsigned int)x, (unsigned int)dw,
                            (unsigned int)sw, &x_index[x], 0, &fx);
        x_fraction[x] = (unsigned short)fx;
    }
    for (y = 0; y < dh; ++y) {
        unsigned long fy;
        int y0;
        int y1;

        tg_image_scale_axis((unsigned int)y, (unsigned int)dh,
                            (unsigned int)sh, &y0, &y1, &fy);
        for (x = 0; x < dw; ++x) {
            int x0;
            int x1;
            unsigned long fx;
            int c;

            x0 = x_index[x];
            x1 = x0 + 1 < sw ? x0 + 1 : x0;
            fx = (unsigned long)x_fraction[x];
            for (c = 0; c < 3; ++c) {
                unsigned long top;
                unsigned long bottom;
                unsigned long value;
                const unsigned char *row0;
                const unsigned char *row1;

                row0 = src_rgb +
                    ((unsigned long)y0 * (unsigned long)src_stride * 3UL);
                row1 = src_rgb +
                    ((unsigned long)y1 * (unsigned long)src_stride * 3UL);
                top = ((unsigned long)row0[x0 * 3 + c] *
                           (65536UL - fx) +
                       (unsigned long)row0[x1 * 3 + c] * fx + 32768UL) >> 16;
                bottom = ((unsigned long)row1[x0 * 3 + c] *
                              (65536UL - fx) +
                          (unsigned long)row1[x1 * 3 + c] * fx +
                          32768UL) >> 16;
                value = (top * (65536UL - fy) + bottom * fy + 32768UL) >> 16;
                dst_rgb[(((unsigned long)y * (unsigned long)dw +
                          (unsigned long)x) * 3UL) + (unsigned long)c] =
                    (unsigned char)value;
            }
        }
    }
    free(x_index);
    free(x_fraction);
    return 0;
}

int tg_image_scale_rgb_bilinear(const unsigned char *src_rgb,
                                int sw, int sh,
                                unsigned char *dst_rgb,
                                int dw, int dh)
{
    return tg_image_scale_rgb_bilinear_stride(src_rgb, sw, sh, sw,
                                               dst_rgb, dw, dh);
}

#define TG_IMAGE_CANON_CACHE_HEADER 20U
#define TG_IMAGE_CANON_CACHE_VERSION 2U
#define TG_IMAGE_CANON_CACHE_RGB888 1U

static void tg_image_cache_put_u32(unsigned char *p, unsigned long value)
{
    p[0] = (unsigned char)(value & 0xffUL);
    p[1] = (unsigned char)((value >> 8) & 0xffUL);
    p[2] = (unsigned char)((value >> 16) & 0xffUL);
    p[3] = (unsigned char)((value >> 24) & 0xffUL);
}

static unsigned long tg_image_cache_get_u32(const unsigned char *p)
{
    return (unsigned long)p[0] |
           ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) |
           ((unsigned long)p[3] << 24);
}

int tg_image_canonical_cache_prepare(FILE *file, int expected_w,
                                     int expected_h,
                                     unsigned long *payload_size)
{
    unsigned char header[TG_IMAGE_CANON_CACHE_HEADER];
    unsigned long stored_w;
    unsigned long stored_h;
    unsigned long stored_size;
    unsigned long expected_size;
    long file_size;

    if (file == 0 || expected_w <= 0 || expected_h <= 0 ||
        expected_w > 4096 || expected_h > 4096 ||
        payload_size == 0) {
        return 1;
    }
    if (fseek(file, 0L, SEEK_SET) != 0 ||
        fread(header, 1, sizeof(header), file) != sizeof(header)) {
        return 1;
    }
    stored_w = tg_image_cache_get_u32(header + 8);
    stored_h = tg_image_cache_get_u32(header + 12);
    stored_size = tg_image_cache_get_u32(header + 16);
    expected_size = (unsigned long)expected_w *
                    (unsigned long)expected_h * 3UL;
    if (header[0] != (unsigned char)'T' ||
        header[1] != (unsigned char)'G' ||
        header[2] != (unsigned char)'P' ||
        header[3] != (unsigned char)'C' ||
        header[4] != TG_IMAGE_CANON_CACHE_VERSION ||
        header[5] != TG_IMAGE_CANON_CACHE_RGB888 ||
        stored_w != (unsigned long)expected_w ||
        stored_h != (unsigned long)expected_h ||
        stored_size != expected_size) {
        return 1;
    }
    if (fseek(file, 0L, SEEK_END) != 0) {
        return 1;
    }
    file_size = ftell(file);
    if (file_size < 0L ||
        (unsigned long)file_size !=
            (unsigned long)TG_IMAGE_CANON_CACHE_HEADER + stored_size ||
        fseek(file, (long)TG_IMAGE_CANON_CACHE_HEADER, SEEK_SET) != 0) {
        return 1;
    }
    *payload_size = stored_size;
    return 0;
}

int tg_image_canonical_cache_write(const char *path,
                                   const unsigned char *rgb,
                                   int w, int h)
{
    unsigned char header[TG_IMAGE_CANON_CACHE_HEADER];
    unsigned long payload_size;
    char part_path[256];
    FILE *file;
    int ok;
    int close_rc;

    if (path == 0 || rgb == 0 || w <= 0 || h <= 0 ||
        w > 4096 || h > 4096 ||
        strlen(path) + 5U >= sizeof(part_path)) {
        return 1;
    }
    payload_size = (unsigned long)w * (unsigned long)h * 3UL;
    memset(header, 0, sizeof(header));
    header[0] = (unsigned char)'T';
    header[1] = (unsigned char)'G';
    header[2] = (unsigned char)'P';
    header[3] = (unsigned char)'C';
    header[4] = TG_IMAGE_CANON_CACHE_VERSION;
    header[5] = TG_IMAGE_CANON_CACHE_RGB888;
    tg_image_cache_put_u32(header + 8, (unsigned long)w);
    tg_image_cache_put_u32(header + 12, (unsigned long)h);
    tg_image_cache_put_u32(header + 16, payload_size);
    sprintf(part_path, "%s.tmp", path);
    file = tg_file_fopen_replace(part_path, "wb");
    if (file == 0) {
        return 1;
    }
    ok = fwrite(header, 1, sizeof(header), file) == sizeof(header) &&
         fwrite(rgb, 1, payload_size, file) == payload_size;
    close_rc = fclose(file);
    if (close_rc != 0) {
        ok = 0;
    }
    if (ok) {
        (void)remove(path); /* AmigaDOS Rename does not replace a target. */
        ok = rename(part_path, path) == 0;
    }
    if (!ok) {
        (void)remove(part_path);
        return 1;
    }
    return 0;
}

int tg_image_canonical_cache_read(const char *path,
                                  unsigned char *rgb,
                                  unsigned long rgb_cap,
                                  int expected_w, int expected_h)
{
    FILE *file;
    unsigned long payload_size;
    int ok;

    if (path == 0 || rgb == 0) {
        return 1;
    }
    file = fopen(path, "rb");
    if (file == 0) {
        return 1;
    }
    ok = tg_image_canonical_cache_prepare(
             file, expected_w, expected_h, &payload_size) == 0 &&
         payload_size <= rgb_cap &&
         fread(rgb, 1, payload_size, file) == payload_size;
    fclose(file);
    return ok ? 0 : 1;
}

int tg_avatar_decode_jpeg(const unsigned char *jpeg, unsigned long jpeg_len,
                          unsigned char *dst_rgb, int dw, int dh)
{
    static unsigned char work[3500 + 512];
    static unsigned char src_rgb[TG_AVATAR_SRC_MAX * TG_AVATAR_SRC_MAX * 3];
    tg_avatar_io io;
    JDEC jd;
    unsigned int scale;

    if (jpeg == 0 || jpeg_len == 0UL || dst_rgb == 0 || dw <= 0 || dh <= 0) {
        return 1;
    }
    memset(&io, 0, sizeof(io));
    memset(src_rgb, 0, sizeof(src_rgb));
    io.data = jpeg;
    io.size = jpeg_len;
    io.rgb = src_rgb;
    io.stride = TG_AVATAR_SRC_MAX;
    if (jd_prepare(&jd, tg_avatar_in, work, sizeof(work), &io) != JDR_OK) {
        return 1;
    }
    /* Smallest 1/2^scale output that fits the source frame: a 160px avatar
       decodes at 1/4 (40px), a stripped thumb (~40px) at 1/1. */
    for (scale = 0; scale <= 3; ++scale) {
        if ((jd.width >> scale) <= TG_AVATAR_SRC_MAX &&
            (jd.height >> scale) <= TG_AVATAR_SRC_MAX) {
            break;
        }
    }
    if (scale > 3 || (jd.width >> scale) == 0 || (jd.height >> scale) == 0) {
        return 1;
    }
    /* A destination that a coarser pass still covers takes it. At 1/8 tjpgd
       keeps only each block's average and skips the IDCT, and a 160px
       avatar comes out at exactly the 20px a slow 68k's chat list shows. */
    while (scale < 3 &&
           (unsigned int)(jd.width >> (scale + 1)) >= (unsigned int)dw &&
           (unsigned int)(jd.height >> (scale + 1)) >= (unsigned int)dh) {
        ++scale;
    }
    io.w = (unsigned int)(jd.width >> scale);
    io.h = (unsigned int)(jd.height >> scale);
    if (jd_decomp(&jd, tg_avatar_out, (uint8_t)scale) != JDR_OK) {
        return 1;
    }
    return tg_image_scale_rgb_bilinear_stride(
        src_rgb, (int)io.w, (int)io.h, TG_AVATAR_SRC_MAX,
        dst_rgb, dw, dh);
}

/* Squared channel differences for tg_avatar_nearest, built on first use. */
static long tg_avatar_sq[511];
static int tg_avatar_sq_ready;

int tg_avatar_nearest(const unsigned char *pal, int n,
                      const unsigned char *rgb, long *out_d)
{
    const long *sq;
    long best_d = 0x7fffffffL;
    int best = -1;
    int i;

    if (!tg_avatar_sq_ready) {
        for (i = 0; i < 511; ++i) {
            long d = (long)i - 255L;

            tg_avatar_sq[i] = d * d;
        }
        tg_avatar_sq_ready = 1;
    }
    sq = tg_avatar_sq + 255;
    for (i = 0; i < n; ++i, pal += 3) {
        long d = sq[(int)pal[0] - (int)rgb[0]] +
                 sq[(int)pal[1] - (int)rgb[1]] +
                 sq[(int)pal[2] - (int)rgb[2]];

        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    if (out_d != 0) {
        *out_d = best_d;
    }
    return best;
}

/* --- Colour choice for small palettes (the emoji on AGA/ECS screens) -----
   Luma and the two chroma axes of BT.601 in 0..255 units, with the chroma
   counted three times: a change of tint costs more than a change of
   brightness, so a yellow prefers a paler or darker yellow to a brown of the
   same brightness, which plain RGB distance does not. The offsets keep every
   division on a positive numerator, so all compilers round alike. */
static void tg_avatar_ycc(const unsigned char *rgb, long *y, long *cb,
                          long *cr)
{
    long r = (long)rgb[0];
    long g = (long)rgb[1];
    long b = (long)rgb[2];

    *y = (77L * r + 150L * g + 29L * b) / 256L;
    *cb = (-43L * r - 85L * g + 128L * b + 32768L) / 256L - 128L;
    *cr = (128L * r - 107L * g - 21L * b + 32768L) / 256L - 128L;
}

long tg_avatar_tint_distance(const unsigned char *a, const unsigned char *b)
{
    long ya, ca, ra;
    long yb, cb, rb;
    long dy, dc, dr;

    tg_avatar_ycc(a, &ya, &ca, &ra);
    tg_avatar_ycc(b, &yb, &cb, &rb);
    dy = ya - yb;
    dc = ca - cb;
    dr = ra - rb;
    return dy * dy + 3L * (dc * dc + dr * dr);
}

int tg_avatar_tint_groups(const unsigned char *pal,
                          const unsigned long *weight, int n, long same,
                          int max_groups, int *group_of,
                          unsigned char *group_rgb,
                          unsigned long *group_weight)
{
    static int order[256];
    static int tmp_group[256];
    static int seed[64];
    static unsigned long sum[64][3];
    static unsigned long wsum[64];
    static int rank[64];
    static int remap[64];
    int count = 0;
    int ng = 0;
    int i;
    int j;

    if (pal == 0 || weight == 0 || group_of == 0 || group_rgb == 0 ||
        group_weight == 0 || n <= 0) {
        return 0;
    }
    if (n > 256) {
        n = 256;
    }
    if (max_groups > 64) {
        max_groups = 64;
    }
    if (max_groups < 1) {
        max_groups = 1;
    }
    /* used entries, heaviest first (insertion sort; ties keep index order) */
    for (i = 0; i < n; ++i) {
        group_of[i] = -1;
        if (weight[i] == 0UL) {
            continue;
        }
        j = count;
        while (j > 0 && weight[order[j - 1]] < weight[i]) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = i;
        ++count;
    }
    for (i = 0; i < count; ++i) {
        int e = order[i];
        int g = -1;
        long best_d = 0x7fffffffL;
        int nearest = 0;

        for (j = 0; j < ng; ++j) {
            long d = tg_avatar_tint_distance(pal + e * 3, pal + seed[j] * 3);

            if (d < same) {
                g = j; /* the first group close enough */
                break;
            }
            if (d < best_d) {
                best_d = d;
                nearest = j;
            }
        }
        if (g < 0) {
            if (ng < max_groups) {
                g = ng++;
                seed[g] = e;
                sum[g][0] = sum[g][1] = sum[g][2] = 0UL;
                wsum[g] = 0UL;
            } else {
                g = nearest;
            }
        }
        tmp_group[e] = g;
        sum[g][0] += (unsigned long)pal[e * 3 + 0] * weight[e];
        sum[g][1] += (unsigned long)pal[e * 3 + 1] * weight[e];
        sum[g][2] += (unsigned long)pal[e * 3 + 2] * weight[e];
        wsum[g] += weight[e];
    }
    /* groups by total weight, heaviest first */
    for (i = 0; i < ng; ++i) {
        j = i;
        while (j > 0 && wsum[rank[j - 1]] < wsum[i]) {
            rank[j] = rank[j - 1];
            --j;
        }
        rank[j] = i;
    }
    for (i = 0; i < ng; ++i) {
        int g = rank[i];

        remap[g] = i;
        for (j = 0; j < 3; ++j) {
            group_rgb[i * 3 + j] =
                (unsigned char)((sum[g][j] + wsum[g] / 2UL) / wsum[g]);
        }
        group_weight[i] = wsum[g];
    }
    for (i = 0; i < count; ++i) {
        group_of[order[i]] = remap[tmp_group[order[i]]];
    }
    return ng;
}

int tg_avatar_nearest_tint(const unsigned char *pal,
                           const unsigned char *usable, int n,
                           const unsigned char *rgb, long *out_d)
{
    long best_d = 0x7fffffffL;
    int best = -1;
    int i;

    for (i = 0; i < n; ++i) {
        long d;

        if (usable != 0 && !usable[i]) {
            continue;
        }
        d = tg_avatar_tint_distance(pal + i * 3, rgb);
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    if (out_d != 0) {
        *out_d = best_d;
    }
    return best;
}

long tg_avatar_best_tint_pair(const unsigned char *pal,
                              const unsigned char *usable, int n,
                              const unsigned char *rgb, int k, int *pa,
                              int *pb)
{
    int near_i[8];
    long near_d[8];
    int found = 0;
    long best_d = -1L;
    int i;
    int j;

    if (k > 8) {
        k = 8;
    }
    if (k < 2 || pal == 0 || rgb == 0 || pa == 0 || pb == 0) {
        return -1L;
    }
    /* the k nearest usable entries, kept sorted */
    for (i = 0; i < n; ++i) {
        long d;

        if (usable != 0 && !usable[i]) {
            continue;
        }
        d = tg_avatar_tint_distance(pal + i * 3, rgb);
        if (found < k) {
            j = found++;
        } else if (d < near_d[k - 1]) {
            j = k - 1;
        } else {
            continue;
        }
        while (j > 0 && near_d[j - 1] > d) {
            near_d[j] = near_d[j - 1];
            near_i[j] = near_i[j - 1];
            --j;
        }
        near_d[j] = d;
        near_i[j] = i;
    }
    for (i = 0; i < found; ++i) {
        for (j = i + 1; j < found; ++j) {
            const unsigned char *a = pal + near_i[i] * 3;
            const unsigned char *b = pal + near_i[j] * 3;
            unsigned char mix[3];
            long d;

            mix[0] = (unsigned char)(((unsigned int)a[0] + b[0] + 1U) / 2U);
            mix[1] = (unsigned char)(((unsigned int)a[1] + b[1] + 1U) / 2U);
            mix[2] = (unsigned char)(((unsigned int)a[2] + b[2] + 1U) / 2U);
            d = tg_avatar_tint_distance(mix, rgb);
            if (best_d < 0L || d < best_d) {
                best_d = d;
                *pa = near_i[i];
                *pb = near_i[j];
            }
        }
    }
    return best_d;
}

typedef struct tg_image_jpeg_io {
    const unsigned char *data;
    unsigned long size;
    unsigned long pos;
    unsigned char *dst_rgb;
    unsigned int sw;
    unsigned int sh;
    unsigned int dw;
    unsigned int dh;
    int ready_rows;
} tg_image_jpeg_io;

struct tg_image_jpeg_decoder {
    JDEC jd;
    tg_image_jpeg_io io;
    unsigned char *work;
    unsigned char *resample_rgb;
    unsigned char *final_rgb;
    int final_w;
    int final_h;
    int bilinear_pending;
    int failed;
};

static size_t tg_image_jpeg_in(JDEC *jd, uint8_t *buf, size_t len)
{
    tg_image_jpeg_io *io;

    io = (tg_image_jpeg_io *)jd->device;
    if (io->pos + len > io->size) {
        len = (size_t)(io->size - io->pos);
    }
    if (buf != 0 && len > 0U) {
        memcpy(buf, io->data + io->pos, len);
    }
    io->pos += (unsigned long)len;
    return len;
}

static unsigned int tg_image_scale_ceil(unsigned int value,
                                        unsigned int dst,
                                        unsigned int src)
{
    return (unsigned int)(((unsigned long)value * (unsigned long)dst +
                           (unsigned long)src - 1UL) /
                          (unsigned long)src);
}

/* Scale each completed tjpgd MCU directly into the canonical destination.
   There is no full-size source frame: every destination pixel belongs to one
   MCU rectangle, so the callbacks fill disjoint regions from top to bottom. */
static int tg_image_jpeg_out(JDEC *jd, void *bitmap, JRECT *rect)
{
    tg_image_jpeg_io *io;
    const unsigned char *src;
    unsigned int rw;
    unsigned int dx0;
    unsigned int dx1;
    unsigned int dy0;
    unsigned int dy1;
    unsigned int dx;
    unsigned int dy;

    io = (tg_image_jpeg_io *)jd->device;
    src = (const unsigned char *)bitmap;
    rw = (unsigned int)rect->right - (unsigned int)rect->left + 1U;
    dx0 = tg_image_scale_ceil((unsigned int)rect->left, io->dw, io->sw);
    dx1 = tg_image_scale_ceil((unsigned int)rect->right + 1U, io->dw, io->sw);
    dy0 = tg_image_scale_ceil((unsigned int)rect->top, io->dh, io->sh);
    dy1 = tg_image_scale_ceil((unsigned int)rect->bottom + 1U, io->dh, io->sh);
    if (dx1 > io->dw) {
        dx1 = io->dw;
    }
    if (dy1 > io->dh) {
        dy1 = io->dh;
    }
    for (dy = dy0; dy < dy1; ++dy) {
        unsigned int sy;

        sy = (unsigned int)(((unsigned long)dy * io->sh) / io->dh);
        for (dx = dx0; dx < dx1; ++dx) {
            unsigned int sx;
            const unsigned char *s;
            unsigned char *d;

            sx = (unsigned int)(((unsigned long)dx * io->sw) / io->dw);
            s = src + ((((unsigned long)sy - rect->top) * rw +
                        ((unsigned long)sx - rect->left)) * 3UL);
            d = io->dst_rgb +
                ((((unsigned long)dy * io->dw) + dx) * 3UL);
            d[0] = s[0];
            d[1] = s[1];
            d[2] = s[2];
        }
    }
    if ((unsigned int)rect->right + 1U >= io->sw &&
        (int)dy1 > io->ready_rows) {
        io->ready_rows = (int)dy1;
    }
    return 1;
}

static tg_image_jpeg_decoder *tg_image_jpeg_decoder_begin_scale_internal(
    const unsigned char *jpeg, unsigned long jpeg_len,
    unsigned char *dst_rgb, int dw, int dh, int source_edge_cap,
    int requested_scale, int bilinear_upscale,
    int *actual_scale, int *decode_rc)
{
    tg_image_jpeg_decoder *decoder;
    JRESULT jr;
    unsigned int scale;
    unsigned int sw;
    unsigned int sh;

    if (decode_rc != 0) {
        *decode_rc = (int)JDR_PAR;
    }
    if (actual_scale != 0) {
        *actual_scale = TG_IMAGE_JPEG_SCALE_AUTO;
    }
    /* The cap only bounds the scale tjpgd decodes at: blocks are scaled
       straight into dst_rgb, so a larger cap costs time, not a frame. 4096
       lets full-size photos decode a 2560 copy at 1/2 for a 1024 view. */
    if (jpeg == 0 || jpeg_len == 0UL || dst_rgb == 0 || dw <= 0 || dh <= 0 ||
        source_edge_cap <= 0 || source_edge_cap > 4096 ||
        requested_scale < TG_IMAGE_JPEG_SCALE_AUTO || requested_scale > 3) {
        return 0;
    }
    decoder = (tg_image_jpeg_decoder *)calloc(1, sizeof(*decoder));
    if (decoder == 0) {
        if (decode_rc != 0) {
            *decode_rc = (int)JDR_MEM1;
        }
        return 0;
    }
    decoder->work = (unsigned char *)malloc(4012U);
    if (decoder->work == 0) {
        free(decoder);
        if (decode_rc != 0) {
            *decode_rc = (int)JDR_MEM1;
        }
        return 0;
    }
    decoder->io.data = jpeg;
    decoder->io.size = jpeg_len;
    decoder->io.dst_rgb = dst_rgb;
    decoder->io.dw = (unsigned int)dw;
    decoder->io.dh = (unsigned int)dh;
    jr = jd_prepare(&decoder->jd, tg_image_jpeg_in, decoder->work, 4012U,
                    &decoder->io);
    if (jr != JDR_OK) {
        tg_image_jpeg_decoder_destroy(decoder);
        if (decode_rc != 0) {
            *decode_rc = (int)jr;
        }
        return 0;
    }
    sw = sh = 0U;
    scale = requested_scale == TG_IMAGE_JPEG_SCALE_AUTO
        ? 0U : (unsigned int)requested_scale;
    for (; scale <= 3U; ++scale) {
        unsigned int div;
        unsigned int cap_w;
        unsigned int cap_h;

        div = 1U << scale;
        cap_w = ((unsigned int)decoder->jd.width + div - 1U) / div;
        cap_h = ((unsigned int)decoder->jd.height + div - 1U) / div;
        if (cap_w > 0U && cap_h > 0U &&
            cap_w <= (unsigned int)source_edge_cap &&
            cap_h <= (unsigned int)source_edge_cap) {
            sw = (unsigned int)decoder->jd.width >> scale;
            sh = (unsigned int)decoder->jd.height >> scale;
            break;
        }
        if (requested_scale != TG_IMAGE_JPEG_SCALE_AUTO) {
            scale = 4U;
            break;
        }
    }
    if (scale > 3U || sw == 0U || sh == 0U) {
        tg_image_jpeg_decoder_destroy(decoder);
        if (decode_rc != 0) {
            *decode_rc = (int)JDR_PAR;
        }
        return 0;
    }
    decoder->io.sw = sw;
    decoder->io.sh = sh;
    if (bilinear_upscale && (sw < (unsigned int)dw || sh < (unsigned int)dh)) {
        unsigned long pixels;

        pixels = (unsigned long)sw * (unsigned long)sh;
        decoder->resample_rgb =
            (unsigned char *)malloc((size_t)pixels * 3U);
        if (decoder->resample_rgb == 0) {
            tg_image_jpeg_decoder_destroy(decoder);
            if (decode_rc != 0) {
                *decode_rc = (int)JDR_MEM1;
            }
            return 0;
        }
        decoder->final_rgb = dst_rgb;
        decoder->final_w = dw;
        decoder->final_h = dh;
        decoder->bilinear_pending = 1;
        decoder->io.dst_rgb = decoder->resample_rgb;
        decoder->io.dw = sw;
        decoder->io.dh = sh;
    }
    jr = jd_decomp_begin(&decoder->jd, (uint8_t)scale);
    if (jr != JDR_OK) {
        tg_image_jpeg_decoder_destroy(decoder);
        if (decode_rc != 0) {
            *decode_rc = (int)jr;
        }
        return 0;
    }
    if (decode_rc != 0) {
        *decode_rc = (int)JDR_OK;
    }
    if (actual_scale != 0) {
        *actual_scale = (int)scale;
    }
    return decoder;
}

tg_image_jpeg_decoder *tg_image_jpeg_decoder_begin_scale(
    const unsigned char *jpeg, unsigned long jpeg_len,
    unsigned char *dst_rgb, int dw, int dh, int source_edge_cap,
    int requested_scale, int *actual_scale, int *decode_rc)
{
    return tg_image_jpeg_decoder_begin_scale_internal(
        jpeg, jpeg_len, dst_rgb, dw, dh, source_edge_cap,
        requested_scale, 0, actual_scale, decode_rc);
}

tg_image_jpeg_decoder *tg_image_jpeg_decoder_begin_scale_bilinear(
    const unsigned char *jpeg, unsigned long jpeg_len,
    unsigned char *dst_rgb, int dw, int dh, int source_edge_cap,
    int requested_scale, int *actual_scale, int *decode_rc)
{
    return tg_image_jpeg_decoder_begin_scale_internal(
        jpeg, jpeg_len, dst_rgb, dw, dh, source_edge_cap,
        requested_scale, 1, actual_scale, decode_rc);
}

tg_image_jpeg_decoder *tg_image_jpeg_decoder_begin(
    const unsigned char *jpeg, unsigned long jpeg_len,
    unsigned char *dst_rgb, int dw, int dh, int source_edge_cap,
    int *decode_rc)
{
    return tg_image_jpeg_decoder_begin_scale(
        jpeg, jpeg_len, dst_rgb, dw, dh, source_edge_cap,
        TG_IMAGE_JPEG_SCALE_AUTO, 0, decode_rc);
}

int tg_image_jpeg_decoder_step(tg_image_jpeg_decoder *decoder,
                               unsigned int max_mcus,
                               int *ready_rows,
                               int *decode_rc)
{
    JRESULT jr;
    int done;

    if (ready_rows != 0) {
        *ready_rows = decoder != 0 ? decoder->io.ready_rows : 0;
    }
    if (decode_rc != 0) {
        *decode_rc = (int)JDR_PAR;
    }
    if (decoder == 0 || max_mcus == 0U || decoder->failed) {
        return -1;
    }
    done = 0;
    jr = jd_decomp_step(&decoder->jd, tg_image_jpeg_out, max_mcus, &done);
    if (jr != JDR_OK) {
        decoder->failed = 1;
        if (decode_rc != 0) {
            *decode_rc = (int)jr;
        }
        return -1;
    }
    if (done) {
        if (decoder->bilinear_pending) {
            if (tg_image_scale_rgb_bilinear(
                    decoder->resample_rgb,
                    (int)decoder->io.sw, (int)decoder->io.sh,
                    decoder->final_rgb,
                    decoder->final_w, decoder->final_h) != 0) {
                decoder->failed = 1;
                if (decode_rc != 0) {
                    *decode_rc = (int)JDR_FMT3;
                }
                return -1;
            }
            free(decoder->resample_rgb);
            decoder->resample_rgb = 0;
            decoder->bilinear_pending = 0;
            decoder->io.ready_rows = decoder->final_h;
        } else {
            decoder->io.ready_rows = (int)decoder->io.dh;
        }
    }
    if (ready_rows != 0) {
        *ready_rows = decoder->io.ready_rows;
    }
    if (decode_rc != 0) {
        *decode_rc = (int)JDR_OK;
    }
    return done ? 1 : 0;
}

void tg_image_jpeg_decoder_destroy(tg_image_jpeg_decoder *decoder)
{
    if (decoder == 0) {
        return;
    }
    free(decoder->resample_rgb);
    free(decoder->work);
    free(decoder);
}

int tg_image_decode_jpeg_scaled(const unsigned char *jpeg,
                                unsigned long jpeg_len,
                                unsigned char *dst_rgb,
                                int dw, int dh,
                                int source_edge_cap)
{
    tg_image_jpeg_decoder *decoder;
    int ready_rows;
    int decode_rc;
    int step;

    decoder = tg_image_jpeg_decoder_begin(jpeg, jpeg_len, dst_rgb, dw, dh,
                                          source_edge_cap, &decode_rc);
    if (decoder == 0) {
        return 1;
    }
    do {
        step = tg_image_jpeg_decoder_step(decoder, ~0U, &ready_rows,
                                          &decode_rc);
    } while (step == 0);
    tg_image_jpeg_decoder_destroy(decoder);
    return step == 1 ? 0 : 1;
}

int tg_image_decode_jpeg_bilinear_scaled(const unsigned char *jpeg,
                                         unsigned long jpeg_len,
                                         unsigned char *dst_rgb,
                                         int dw, int dh,
                                         int source_edge_cap)
{
    tg_image_jpeg_decoder *decoder;
    int ready_rows;
    int decode_rc;
    int step;

    decoder = tg_image_jpeg_decoder_begin_scale_bilinear(
        jpeg, jpeg_len, dst_rgb, dw, dh, source_edge_cap,
        TG_IMAGE_JPEG_SCALE_AUTO, 0, &decode_rc);
    if (decoder == 0) {
        return 1;
    }
    do {
        step = tg_image_jpeg_decoder_step(decoder, ~0U, &ready_rows,
                                          &decode_rc);
    } while (step == 0);
    tg_image_jpeg_decoder_destroy(decoder);
    return step == 1 ? 0 : 1;
}

int tg_image_canonical_size(unsigned long source_w,
                            unsigned long source_h,
                            int edge_cap,
                            int *out_w,
                            int *out_h)
{
    unsigned long w;
    unsigned long h;

    if (source_w == 0UL || source_h == 0UL || edge_cap <= 0 ||
        out_w == 0 || out_h == 0) {
        return 1;
    }
    w = source_w;
    h = source_h;
    if (w > (unsigned long)edge_cap || h > (unsigned long)edge_cap) {
        if (w >= h) {
            h = (h * (unsigned long)edge_cap) / w;
            w = (unsigned long)edge_cap;
        } else {
            w = (w * (unsigned long)edge_cap) / h;
            h = (unsigned long)edge_cap;
        }
    }
    if (w == 0UL) {
        w = 1UL;
    }
    if (h == 0UL) {
        h = 1UL;
    }
    *out_w = (int)w;
    *out_h = (int)h;
    return 0;
}

void tg_image_ordered_dither_rgb_level(const unsigned char *rgb,
                                       int x, int y, int amplitude,
                                       unsigned char *out_rgb)
{
    static const signed char bayer[16] = {
        -8,  0, -6,  2,
         4, -4,  6, -2,
        -5,  3, -7,  1,
         7, -1,  5, -3
    };
    int offset;
    int c;

    if (rgb == 0 || out_rgb == 0) {
        return;
    }
    if (amplitude < 0) {
        amplitude = 0;
    } else if (amplitude > 4) {
        amplitude = 4;
    }
    offset = (int)bayer[((y & 3) << 2) | (x & 3)] * amplitude;
    for (c = 0; c < 3; ++c) {
        int value;

        value = (int)rgb[c] + offset;
        if (value < 0) {
            value = 0;
        } else if (value > 255) {
            value = 255;
        }
        out_rgb[c] = (unsigned char)value;
    }
}

void tg_image_ordered_dither_rgb(const unsigned char *rgb,
                                 int x, int y,
                                 unsigned char *out_rgb)
{
    tg_image_ordered_dither_rgb_level(rgb, x, y, 4, out_rgb);
}

int tg_avatar_decode_stripped(const unsigned char *stripped,
                              unsigned long stripped_len,
                              unsigned char *dst_rgb, int dw, int dh)
{
    static unsigned char jpeg[900];
    unsigned long jpeg_len;

    if (tg_avatar_expand_stripped(stripped, stripped_len, jpeg, sizeof(jpeg),
                                  &jpeg_len) != 0) {
        return 1;
    }
    return tg_avatar_decode_jpeg(jpeg, jpeg_len, dst_rgb, dw, dh);
}

#if !defined(TG_NO_GUI)
/* --- 0.9 step 10: a picture of one's own, cut square and written as a
   baseline JPEG ------------------------------------------------------------
   The profile picture is chosen from disk, read through the datatypes,
   cut to a square (its start, middle or end) and made smaller; what goes
   to Telegram is a JPEG written here: 4:4:4, the tables of the JPEG
   standard's annex K, an integer DCT (the slow-but-exact one of the
   Independent JPEG Group's library, rewritten), so that a 68k without an
   FPU does it in seconds and a 512-pixel picture is some 50 KB, not the
   three quarters of a megabyte an uncompressed PNG would be. */

static const unsigned char tg_jpeg_zigzag[64] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

static const unsigned char tg_jpeg_q_luma[64] = {
    16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55,
    14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
    18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92,
    49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};

static const unsigned char tg_jpeg_q_chroma[64] = {
    17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};

/* code counts for the lengths 1..16, then the symbols in code order */
static const unsigned char tg_jpeg_dc_luma_bits[16] = {
    0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0};
static const unsigned char tg_jpeg_dc_chroma_bits[16] = {
    0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0};
static const unsigned char tg_jpeg_dc_vals[12] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
static const unsigned char tg_jpeg_ac_luma_bits[16] = {
    0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d};
static const unsigned char tg_jpeg_ac_luma_vals[162] = {
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06,
    0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08,
    0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72,
    0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28,
    0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45,
    0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
    0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75,
    0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89,
    0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3,
    0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6,
    0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9,
    0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2,
    0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4,
    0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
static const unsigned char tg_jpeg_ac_chroma_bits[16] = {
    0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77};
static const unsigned char tg_jpeg_ac_chroma_vals[162] = {
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41,
    0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91,
    0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1,
    0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26,
    0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44,
    0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
    0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74,
    0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
    0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a,
    0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4,
    0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7,
    0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda,
    0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4,
    0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};

typedef struct tg_jpeg_huff {
    unsigned short code[256];
    unsigned char size[256]; /* 0: no code for this symbol */
} tg_jpeg_huff;

typedef struct tg_jpeg_out {
    FILE *f;
    unsigned long acc;
    int nbits;
    int failed;
} tg_jpeg_out;

/* The codes of a table, as the standard's annex C makes them from the
   counts. 0 = a valid table (no code of all ones, the counts and the
   symbols agree). */
static int tg_jpeg_huff_build(const unsigned char *bits,
                              const unsigned char *vals, unsigned long nvals,
                              tg_jpeg_huff *h)
{
    unsigned long code = 0UL;
    unsigned long k = 0UL;
    int len;
    int i;

    memset(h, 0, sizeof(*h));
    for (len = 1; len <= 16; ++len) {
        for (i = 0; i < (int)bits[len - 1]; ++i) {
            if (k >= nvals || h->size[vals[k]] != 0U ||
                code + 1UL >= (1UL << len) + (len == 16 ? 0UL : 1UL)) {
                return 1;
            }
            h->code[vals[k]] = (unsigned short)code;
            h->size[vals[k]] = (unsigned char)len;
            ++code;
            ++k;
        }
        code <<= 1;
    }
    return k == nvals ? 0 : 1;
}

static void tg_jpeg_put_byte(tg_jpeg_out *o, int b)
{
    if (putc(b, o->f) == EOF) {
        o->failed = 1;
    }
}

static void tg_jpeg_bits(tg_jpeg_out *o, unsigned long value, int n)
{
    if (n <= 0) {
        return;
    }
    o->acc = (o->acc << n) | (value & ((1UL << n) - 1UL));
    o->nbits += n;
    while (o->nbits >= 8) {
        int b = (int)((o->acc >> (o->nbits - 8)) & 0xffUL);

        tg_jpeg_put_byte(o, b);
        if (b == 0xff) {
            tg_jpeg_put_byte(o, 0); /* stuffed */
        }
        o->nbits -= 8;
    }
    o->acc &= (1UL << o->nbits) - 1UL;
}

static int tg_jpeg_magnitude(long v)
{
    int n = 0;

    if (v < 0) {
        v = -v;
    }
    while (v != 0) {
        ++n;
        v >>= 1;
    }
    return n;
}

#define TG_JPEG_CB 13
#define TG_JPEG_PB 2
#define TG_JPEG_DESCALE(x, n) (((x) + (1L << ((n) - 1))) >> (n))

/* The forward DCT of a block of samples centred on 0, in place; the
   result is eight times the transform, as in the library it follows. */
static void tg_jpeg_fdct(long *d)
{
    long t0, t1, t2, t3, t4, t5, t6, t7, t10, t11, t12, t13;
    long z1, z2, z3, z4, z5;
    long *p;
    int i;

    for (p = d, i = 0; i < 8; ++i, p += 8) {
        t0 = p[0] + p[7]; t7 = p[0] - p[7];
        t1 = p[1] + p[6]; t6 = p[1] - p[6];
        t2 = p[2] + p[5]; t5 = p[2] - p[5];
        t3 = p[3] + p[4]; t4 = p[3] - p[4];
        t10 = t0 + t3; t13 = t0 - t3;
        t11 = t1 + t2; t12 = t1 - t2;
        p[0] = (t10 + t11) * (1L << TG_JPEG_PB);
        p[4] = (t10 - t11) * (1L << TG_JPEG_PB);
        z1 = (t12 + t13) * 4433L;
        p[2] = TG_JPEG_DESCALE(z1 + t13 * 6270L, TG_JPEG_CB - TG_JPEG_PB);
        p[6] = TG_JPEG_DESCALE(z1 - t12 * 15137L, TG_JPEG_CB - TG_JPEG_PB);
        z1 = t4 + t7; z2 = t5 + t6; z3 = t4 + t6; z4 = t5 + t7;
        z5 = (z3 + z4) * 9633L;
        t4 *= 2446L; t5 *= 16819L; t6 *= 25172L; t7 *= 12299L;
        z1 *= -7373L; z2 *= -20995L; z3 *= -16069L; z4 *= -3196L;
        z3 += z5; z4 += z5;
        p[7] = TG_JPEG_DESCALE(t4 + z1 + z3, TG_JPEG_CB - TG_JPEG_PB);
        p[5] = TG_JPEG_DESCALE(t5 + z2 + z4, TG_JPEG_CB - TG_JPEG_PB);
        p[3] = TG_JPEG_DESCALE(t6 + z2 + z3, TG_JPEG_CB - TG_JPEG_PB);
        p[1] = TG_JPEG_DESCALE(t7 + z1 + z4, TG_JPEG_CB - TG_JPEG_PB);
    }
    for (p = d, i = 0; i < 8; ++i, ++p) {
        t0 = p[0] + p[56]; t7 = p[0] - p[56];
        t1 = p[8] + p[48]; t6 = p[8] - p[48];
        t2 = p[16] + p[40]; t5 = p[16] - p[40];
        t3 = p[24] + p[32]; t4 = p[24] - p[32];
        t10 = t0 + t3; t13 = t0 - t3;
        t11 = t1 + t2; t12 = t1 - t2;
        p[0] = TG_JPEG_DESCALE(t10 + t11, TG_JPEG_PB);
        p[32] = TG_JPEG_DESCALE(t10 - t11, TG_JPEG_PB);
        z1 = (t12 + t13) * 4433L;
        p[16] = TG_JPEG_DESCALE(z1 + t13 * 6270L, TG_JPEG_CB + TG_JPEG_PB);
        p[48] = TG_JPEG_DESCALE(z1 - t12 * 15137L, TG_JPEG_CB + TG_JPEG_PB);
        z1 = t4 + t7; z2 = t5 + t6; z3 = t4 + t6; z4 = t5 + t7;
        z5 = (z3 + z4) * 9633L;
        t4 *= 2446L; t5 *= 16819L; t6 *= 25172L; t7 *= 12299L;
        z1 *= -7373L; z2 *= -20995L; z3 *= -16069L; z4 *= -3196L;
        z3 += z5; z4 += z5;
        p[56] = TG_JPEG_DESCALE(t4 + z1 + z3, TG_JPEG_CB + TG_JPEG_PB);
        p[40] = TG_JPEG_DESCALE(t5 + z2 + z4, TG_JPEG_CB + TG_JPEG_PB);
        p[24] = TG_JPEG_DESCALE(t6 + z2 + z3, TG_JPEG_CB + TG_JPEG_PB);
        p[8] = TG_JPEG_DESCALE(t7 + z1 + z4, TG_JPEG_CB + TG_JPEG_PB);
    }
}

static void tg_jpeg_block(tg_jpeg_out *o, long *d, const unsigned short *q,
                          const tg_jpeg_huff *dc, const tg_jpeg_huff *ac,
                          long *prev)
{
    long v[64];
    long diff;
    int k;
    int run = 0;
    int n;

    tg_jpeg_fdct(d);
    for (k = 0; k < 64; ++k) {
        long c = d[tg_jpeg_zigzag[k]];
        long div = (long)q[k] * 8L;

        v[k] = c < 0 ? -((-c + div / 2) / div) : (c + div / 2) / div;
        if (k > 0 && v[k] > 1023) {
            v[k] = 1023;
        } else if (k > 0 && v[k] < -1023) {
            v[k] = -1023;
        }
    }
    diff = v[0] - *prev;
    *prev = v[0];
    n = tg_jpeg_magnitude(diff);
    tg_jpeg_bits(o, dc->code[n], dc->size[n]);
    tg_jpeg_bits(o, (unsigned long)(diff < 0 ? diff - 1 : diff), n);
    for (k = 1; k < 64; ++k) {
        if (v[k] == 0) {
            ++run;
            continue;
        }
        while (run > 15) {
            tg_jpeg_bits(o, ac->code[0xf0], ac->size[0xf0]);
            run -= 16;
        }
        n = tg_jpeg_magnitude(v[k]);
        tg_jpeg_bits(o, ac->code[(run << 4) | n], ac->size[(run << 4) | n]);
        tg_jpeg_bits(o, (unsigned long)(v[k] < 0 ? v[k] - 1 : v[k]), n);
        run = 0;
    }
    if (run > 0) {
        tg_jpeg_bits(o, ac->code[0], ac->size[0]);
    }
}

static void tg_jpeg_marker(tg_jpeg_out *o, int marker, unsigned long len)
{
    tg_jpeg_put_byte(o, 0xff);
    tg_jpeg_put_byte(o, marker);
    tg_jpeg_put_byte(o, (int)((len >> 8) & 0xffUL));
    tg_jpeg_put_byte(o, (int)(len & 0xffUL));
}

static void tg_jpeg_dht(tg_jpeg_out *o, int id, const unsigned char *bits,
                        const unsigned char *vals, unsigned long nvals)
{
    unsigned long k;

    tg_jpeg_put_byte(o, id);
    for (k = 0UL; k < 16UL; ++k) {
        tg_jpeg_put_byte(o, bits[k]);
    }
    for (k = 0UL; k < nvals; ++k) {
        tg_jpeg_put_byte(o, vals[k]);
    }
}

/* The four tables built, for the writer and for the self-test. */
static int tg_jpeg_tables(tg_jpeg_huff *h)
{
    return tg_jpeg_huff_build(tg_jpeg_dc_luma_bits, tg_jpeg_dc_vals, 12UL,
                              &h[0]) |
           tg_jpeg_huff_build(tg_jpeg_ac_luma_bits, tg_jpeg_ac_luma_vals,
                              162UL, &h[1]) |
           tg_jpeg_huff_build(tg_jpeg_dc_chroma_bits, tg_jpeg_dc_vals, 12UL,
                              &h[2]) |
           tg_jpeg_huff_build(tg_jpeg_ac_chroma_bits, tg_jpeg_ac_chroma_vals,
                              162UL, &h[3]);
}

int tg_jpeg_write_file(const char *path, const unsigned char *rgb, int w,
                       int h, int quality)
{
    static tg_jpeg_huff huff[4];
    unsigned short ql[64];
    unsigned short qc[64];
    tg_jpeg_out o;
    long prev[3] = {0L, 0L, 0L};
    long blk[3][64];
    long scale;
    int bx;
    int by;
    int k;

    if (path == 0 || rgb == 0 || w <= 0 || h <= 0 || w > 65535 ||
        h > 65535 || tg_jpeg_tables(huff) != 0) {
        return 1;
    }
    if (quality < 1) {
        quality = 1;
    } else if (quality > 100) {
        quality = 100;
    }
    scale = quality < 50 ? 5000L / quality : 200L - 2L * quality;
    for (k = 0; k < 64; ++k) { /* both in zigzag order, as in the file */
        long a = ((long)tg_jpeg_q_luma[tg_jpeg_zigzag[k]] * scale + 50L) /
                 100L;
        long b = ((long)tg_jpeg_q_chroma[tg_jpeg_zigzag[k]] * scale + 50L) /
                 100L;

        ql[k] = (unsigned short)(a < 1L ? 1L : a > 255L ? 255L : a);
        qc[k] = (unsigned short)(b < 1L ? 1L : b > 255L ? 255L : b);
    }
    memset(&o, 0, sizeof(o));
    o.f = fopen(path, "wb");
    if (o.f == 0) {
        return 1;
    }
    tg_jpeg_put_byte(&o, 0xff);
    tg_jpeg_put_byte(&o, 0xd8);
    tg_jpeg_marker(&o, 0xe0, 16UL); /* JFIF 1.1, no density */
    {
        static const unsigned char jfif[12] = {'J', 'F', 'I', 'F', 0, 1, 1,
                                               0, 0, 1, 0, 1};

        for (k = 0; k < 12; ++k) {
            tg_jpeg_put_byte(&o, jfif[k]);
        }
        tg_jpeg_put_byte(&o, 0);
        tg_jpeg_put_byte(&o, 0);
    }
    tg_jpeg_marker(&o, 0xdb, 132UL);
    tg_jpeg_put_byte(&o, 0);
    for (k = 0; k < 64; ++k) {
        tg_jpeg_put_byte(&o, ql[k]);
    }
    tg_jpeg_put_byte(&o, 1);
    for (k = 0; k < 64; ++k) {
        tg_jpeg_put_byte(&o, qc[k]);
    }
    tg_jpeg_marker(&o, 0xc0, 17UL);
    tg_jpeg_put_byte(&o, 8);
    tg_jpeg_put_byte(&o, (h >> 8) & 0xff);
    tg_jpeg_put_byte(&o, h & 0xff);
    tg_jpeg_put_byte(&o, (w >> 8) & 0xff);
    tg_jpeg_put_byte(&o, w & 0xff);
    tg_jpeg_put_byte(&o, 3);
    for (k = 1; k <= 3; ++k) {
        tg_jpeg_put_byte(&o, k);
        tg_jpeg_put_byte(&o, 0x11);
        tg_jpeg_put_byte(&o, k == 1 ? 0 : 1);
    }
    tg_jpeg_marker(&o, 0xc4, 2UL + 4UL * 17UL + 12UL * 2UL + 162UL * 2UL);
    tg_jpeg_dht(&o, 0x00, tg_jpeg_dc_luma_bits, tg_jpeg_dc_vals, 12UL);
    tg_jpeg_dht(&o, 0x10, tg_jpeg_ac_luma_bits, tg_jpeg_ac_luma_vals, 162UL);
    tg_jpeg_dht(&o, 0x01, tg_jpeg_dc_chroma_bits, tg_jpeg_dc_vals, 12UL);
    tg_jpeg_dht(&o, 0x11, tg_jpeg_ac_chroma_bits, tg_jpeg_ac_chroma_vals,
                162UL);
    tg_jpeg_marker(&o, 0xda, 12UL);
    tg_jpeg_put_byte(&o, 3);
    for (k = 1; k <= 3; ++k) {
        tg_jpeg_put_byte(&o, k);
        tg_jpeg_put_byte(&o, k == 1 ? 0x00 : 0x11);
    }
    tg_jpeg_put_byte(&o, 0);
    tg_jpeg_put_byte(&o, 63);
    tg_jpeg_put_byte(&o, 0);
    for (by = 0; by < h && !o.failed; by += 8) {
        for (bx = 0; bx < w; bx += 8) {
            int y;
            int x;

            for (y = 0; y < 8; ++y) {
                int sy = by + y < h ? by + y : h - 1; /* edges repeated */

                for (x = 0; x < 8; ++x) {
                    int sx = bx + x < w ? bx + x : w - 1;
                    const unsigned char *px =
                        rgb + ((unsigned long)sy * (unsigned long)w +
                               (unsigned long)sx) * 3UL;
                    long r = px[0];
                    long g = px[1];
                    long b = px[2];

                    blk[0][y * 8 + x] =
                        ((77L * r + 150L * g + 29L * b + 128L) >> 8) - 128L;
                    blk[1][y * 8 + x] =
                        ((-43L * r - 85L * g + 128L * b + 32896L) >> 8) -
                        128L;
                    blk[2][y * 8 + x] =
                        ((128L * r - 107L * g - 21L * b + 32896L) >> 8) -
                        128L;
                }
            }
            tg_jpeg_block(&o, blk[0], ql, &huff[0], &huff[1], &prev[0]);
            tg_jpeg_block(&o, blk[1], qc, &huff[2], &huff[3], &prev[1]);
            tg_jpeg_block(&o, blk[2], qc, &huff[2], &huff[3], &prev[2]);
        }
    }
    if (o.nbits > 0) {
        tg_jpeg_bits(&o, 0x7fUL, 8 - o.nbits); /* padded with ones */
    }
    tg_jpeg_put_byte(&o, 0xff);
    tg_jpeg_put_byte(&o, 0xd9);
    if (fclose(o.f) != 0) {
        o.failed = 1;
    }
    if (o.failed) {
        remove(path);
        return 1;
    }
    return 0;
}

/* The square of a picture: its start (top or left), middle or end,
   made `side` pixels a side at most (never larger than it was). The
   result in *out (malloc'd, side*side*3) and its side in *out_side. */
int tg_image_square_cut(const unsigned char *rgb, int w, int h, int where,
                        int side, unsigned char **out, int *out_side)
{
    int edge;
    int off;
    const unsigned char *from;

    if (rgb == 0 || w <= 0 || h <= 0 || side <= 0 || out == 0 ||
        out_side == 0) {
        return 1;
    }
    edge = w < h ? w : h;
    off = where == 0 ? 0 : where == 2 ? (w > h ? w - edge : h - edge)
                                      : (w > h ? w - edge : h - edge) / 2;
    from = w > h ? rgb + (unsigned long)off * 3UL
                 : rgb + (unsigned long)off * (unsigned long)w * 3UL;
    if (side > edge) {
        side = edge;
    }
    *out = (unsigned char *)malloc((size_t)side * (size_t)side * 3U);
    if (*out == 0) {
        return 1;
    }
    if (tg_image_scale_rgb_bilinear_stride(from, edge, edge, w, *out, side,
                                           side) != 0) {
        free(*out);
        *out = 0;
        return 1;
    }
    *out_side = side;
    return 0;
}

/* 0.9 step 12: a camera's JPEG says in its EXIF how it was held; the
   datatypes do not turn it. Bytes of the file's head: the orientation
   (1..8, 1 = as stored, also when there is none) and the size the frame
   header gives (0 when not found). */
static unsigned long tg_exif_u16(const unsigned char *p, int big)
{
    return big ? ((unsigned long)p[0] << 8) | p[1]
               : ((unsigned long)p[1] << 8) | p[0];
}

static unsigned long tg_exif_u32(const unsigned char *p, int big)
{
    return big ? (tg_exif_u16(p, 1) << 16) | tg_exif_u16(p + 2, 1)
               : (tg_exif_u16(p + 2, 0) << 16) | tg_exif_u16(p, 0);
}

int tg_image_jpeg_orientation(const unsigned char *data, unsigned long len,
                              int *sof_w, int *sof_h)
{
    unsigned long at = 2UL;
    int orientation = 1;

    if (sof_w != 0) {
        *sof_w = 0;
    }
    if (sof_h != 0) {
        *sof_h = 0;
    }
    if (data == 0 || len < 4UL || data[0] != 0xffU || data[1] != 0xd8U) {
        return 1;
    }
    while (at + 4UL <= len && data[at] == 0xffU) {
        unsigned int marker = data[at + 1UL];
        unsigned long seg = tg_exif_u16(data + at + 2UL, 1);
        const unsigned char *p = data + at + 4UL;

        if (marker == 0xd8U || (marker >= 0xd0U && marker <= 0xd7U) ||
            marker == 0x01U || marker == 0xffU) {
            at += marker == 0xffU ? 1UL : 2UL; /* fill, or no length */
            continue;
        }
        if (seg < 2UL || marker == 0xdaU || marker == 0xd9U) {
            break; /* the scan: no header comes after it */
        }
        if (marker == 0xe1U && at + 2UL + seg <= len && seg >= 16UL &&
            memcmp(p, "Exif\0\0", 6) == 0) {
            const unsigned char *tiff = p + 6;
            unsigned long tlen = seg - 8UL;
            int big = tiff[0] == 'M';
            unsigned long ifd;
            unsigned long n;
            unsigned long k;

            if ((tiff[0] == 'I' || tiff[0] == 'M') && tiff[1] == tiff[0] &&
                tg_exif_u16(tiff + 2, big) == 42UL) {
                ifd = tg_exif_u32(tiff + 4, big);
                if (ifd + 2UL <= tlen) {
                    n = tg_exif_u16(tiff + ifd, big);
                    for (k = 0UL; k < n && ifd + 2UL + k * 12UL + 12UL <= tlen;
                         ++k) {
                        const unsigned char *e = tiff + ifd + 2UL + k * 12UL;

                        if (tg_exif_u16(e, big) == 0x0112UL &&
                            tg_exif_u16(e + 2, big) == 3UL) {
                            unsigned long v = tg_exif_u16(e + 8, big);

                            if (v >= 1UL && v <= 8UL) {
                                orientation = (int)v;
                            }
                            break;
                        }
                    }
                }
            }
        } else if (marker >= 0xc0U && marker <= 0xcfU && marker != 0xc4U &&
                   marker != 0xc8U && marker != 0xccU && seg >= 7UL &&
                   at + 2UL + seg <= len) {
            if (sof_h != 0) {
                *sof_h = (int)tg_exif_u16(p + 1, 1);
            }
            if (sof_w != 0) {
                *sof_w = (int)tg_exif_u16(p + 3, 1);
            }
            break;
        }
        at += 2UL + seg;
    }
    return orientation;
}

#define TG_IMAGE_HEAD_READ (65536UL + 4UL)

int tg_image_file_orientation(const char *path, int *sof_w, int *sof_h)
{
#if TG_RARE_ON_HEAP
    unsigned char *head;
#else
    static unsigned char head[TG_IMAGE_HEAD_READ];
#endif
    FILE *f;
    size_t got;
    int orientation;

    if (sof_w != 0) {
        *sof_w = 0;
    }
    if (sof_h != 0) {
        *sof_h = 0;
    }
    if (path == 0 || (f = fopen(path, "rb")) == 0) {
        return 1;
    }
#if TG_RARE_ON_HEAP
    /* no memory: shown as it was stored, as for a file without EXIF */
    head = (unsigned char *)malloc((size_t)TG_IMAGE_HEAD_READ);
    if (head == 0) {
        fclose(f);
        return 1;
    }
#endif
    got = fread(head, 1, (size_t)TG_IMAGE_HEAD_READ, f);
    fclose(f);
    orientation = tg_image_jpeg_orientation(head, (unsigned long)got, sof_w,
                                            sof_h);
#if TG_RARE_ON_HEAP
    free(head);
#endif
    return orientation;
}

/* The picture turned upright: the same buffer for 1, otherwise a new one
   (the old freed) and the new sides; 0 when there was no memory, the old
   buffer still the caller's. */
unsigned char *tg_image_rgb_orient(unsigned char *rgb, int *w, int *h,
                                   int orientation)
{
    unsigned char *out;
    int sw;
    int sh;
    int dw;
    int dh;
    int x;
    int y;

    if (rgb == 0 || w == 0 || h == 0 || orientation < 2 || orientation > 8) {
        return rgb;
    }
    sw = *w;
    sh = *h;
    dw = orientation >= 5 ? sh : sw;
    dh = orientation >= 5 ? sw : sh;
    out = (unsigned char *)malloc((size_t)sw * (size_t)sh * 3U);
    if (out == 0) {
        return 0;
    }
    for (y = 0; y < dh; ++y) {
        for (x = 0; x < dw; ++x) {
            int sx;
            int sy;
            const unsigned char *from;
            unsigned char *to = out + ((size_t)y * (size_t)dw + (size_t)x) * 3U;

            switch (orientation) {
            case 2: sx = sw - 1 - x; sy = y; break;            /* mirrored */
            case 3: sx = sw - 1 - x; sy = sh - 1 - y; break;   /* upside down */
            case 4: sx = x; sy = sh - 1 - y; break;            /* flipped */
            case 5: sx = y; sy = x; break;                     /* transposed */
            case 6: sx = y; sy = sh - 1 - x; break;            /* a quarter right */
            case 7: sx = sw - 1 - y; sy = sh - 1 - x; break;   /* transversed */
            default: sx = sw - 1 - y; sy = x; break;           /* a quarter left */
            }
            from = rgb + ((size_t)sy * (size_t)sw + (size_t)sx) * 3U;
            to[0] = from[0];
            to[1] = from[1];
            to[2] = from[2];
        }
    }
    free(rgb);
    *w = dw;
    *h = dh;
    return out;
}
#endif /* !TG_NO_GUI */

#if !defined(TG_NO_SELFTEST)
static unsigned long tg_avatar_self_test_hash(const unsigned char *data,
                                               unsigned long size)
{
    unsigned long hash;
    unsigned long i;

    hash = 2166136261UL;
    for (i = 0UL; i < size; ++i) {
        hash ^= (unsigned long)data[i];
        hash = (hash * 16777619UL) & 0xffffffffUL;
    }
    return hash;
}

/* Model the GUI's stripped/1:8/1:4/final frame transitions with deliberately
   unrelated source widths. Each complete RGB frame and its palette replay use
   the same published stride before the next pass replaces it. */
static int tg_avatar_photo_transition_self_test(void)
{
    static const int source_w[4] = { 37, 71, 137, 263 };
    static const int source_h[4] = { 5, 7, 9, 11 };
    static const unsigned long rgb_golden[4] = {
        0x7d063e38UL, 0x3c081814UL, 0xa69e00eaUL, 0x17b7af36UL
    };
    static const unsigned long pen_golden[4] = {
        0x20b4f0ceUL, 0xfc660737UL, 0x69e80bf5UL, 0xf72baeaaUL
    };
    static unsigned char source[263 * 11 * 3];
    static unsigned char frame[449 * 19 * 3];
    static unsigned char rgb_replay[113 * 13 * 3];
    static unsigned char pen_replay[113 * 13];
    int pass;

    for (pass = 0; pass < 4; ++pass) {
        int y;
        int replay_at;
        int pen_at;

        for (y = 0; y < source_h[pass]; ++y) {
            int x;

            for (x = 0; x < source_w[pass]; ++x) {
                unsigned long at;

                at = ((unsigned long)y * (unsigned long)source_w[pass] +
                      (unsigned long)x) * 3UL;
                source[at] = (unsigned char)(x * 17 + y * 3 + pass * 29);
                source[at + 1UL] =
                    (unsigned char)(x * 5 + y * 19 + pass * 31);
                source[at + 2UL] =
                    (unsigned char)(x * 11 + y * 7 + pass * 13);
            }
        }
        if (tg_image_scale_rgb_bilinear(
                source, source_w[pass], source_h[pass],
                frame, 449, 19) != 0) {
            return 0;
        }
        replay_at = 0;
        pen_at = 0;
        for (y = 0; y < 13; ++y) {
            int sy;
            int x;

            sy = (y * 19) / 13;
            for (x = 0; x < 113; ++x) {
                int sx;
                unsigned long at;
                unsigned char r;
                unsigned char g;
                unsigned char b;

                sx = (x * 449) / 113;
                at = ((unsigned long)sy * 449UL + (unsigned long)sx) * 3UL;
                r = frame[at];
                g = frame[at + 1UL];
                b = frame[at + 2UL];
                rgb_replay[replay_at++] = r;
                rgb_replay[replay_at++] = g;
                rgb_replay[replay_at++] = b;
                pen_replay[pen_at++] = (unsigned char)(
                    (r & 0xe0U) | ((g >> 3) & 0x1cU) | (b >> 6));
            }
        }
        if (tg_avatar_self_test_hash(
                rgb_replay, (unsigned long)replay_at) != rgb_golden[pass] ||
            tg_avatar_self_test_hash(
                pen_replay, (unsigned long)pen_at) != pen_golden[pass]) {
            return 0;
        }
    }
    return 1;
}

int tg_avatar_self_test(void)
{
#include "tg_photo_test_fixture.inc"
    static const unsigned char photo_jpeg[] = {
        0xff, 0xd8, 0xff, 0xe0, 0x00, 0x10, 0x4a, 0x46, 0x49, 0x46, 0x00, 0x01,
        0x01, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0xff, 0xdb, 0x00, 0x43,
        0x00, 0x0e, 0x0a, 0x0b, 0x0d, 0x0b, 0x09, 0x0e, 0x0d, 0x0c, 0x0d, 0x10,
        0x0f, 0x0e, 0x11, 0x16, 0x24, 0x17, 0x16, 0x14, 0x14, 0x16, 0x2c, 0x20,
        0x21, 0x1a, 0x24, 0x34, 0x2e, 0x37, 0x36, 0x33, 0x2e, 0x32, 0x32, 0x3a,
        0x41, 0x53, 0x46, 0x3a, 0x3d, 0x4e, 0x3e, 0x32, 0x32, 0x48, 0x62, 0x49,
        0x4e, 0x56, 0x58, 0x5d, 0x5e, 0x5d, 0x38, 0x45, 0x66, 0x6d, 0x65, 0x5a,
        0x6c, 0x53, 0x5b, 0x5d, 0x59, 0xff, 0xdb, 0x00, 0x43, 0x01, 0x0f, 0x10,
        0x10, 0x16, 0x13, 0x16, 0x2a, 0x17, 0x17, 0x2a, 0x59, 0x3b, 0x32, 0x3b,
        0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59,
        0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59,
        0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59,
        0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59, 0x59,
        0x59, 0x59, 0xff, 0xc0, 0x00, 0x11, 0x08, 0x00, 0x04, 0x00, 0x08, 0x03,
        0x01, 0x22, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11, 0x01, 0xff, 0xc4, 0x00,
        0x15, 0x00, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0xff, 0xc4, 0x00, 0x19,
        0x10, 0x01, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x02, 0x05, 0x11, 0x12, 0xff,
        0xc4, 0x00, 0x15, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x06, 0xff, 0xc4,
        0x00, 0x1c, 0x11, 0x00, 0x01, 0x03, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x04, 0x03,
        0x05, 0x11, 0x12, 0x31, 0xff, 0xda, 0x00, 0x0c, 0x03, 0x01, 0x00, 0x02,
        0x11, 0x03, 0x11, 0x00, 0x3f, 0x00, 0x93, 0x0b, 0x33, 0x6e, 0x76, 0x00,
        0xf9, 0x14, 0xdb, 0xbf, 0x14, 0xdd, 0xf0, 0x93, 0x31, 0xd9, 0x5f, 0xff,
        0xd9
    };
    static const unsigned char probe[] = { 0x01, 0x08, 0x08, 0xaa, 0xbb };
    unsigned char out[900];
    unsigned long out_len;

    if (!tg_avatar_photo_transition_self_test()) {
        puts("avatar self-test: photo pass stride transition failed");
        return 2;
    }

    /* template invariants (byte-exact from tdesktop/Telethon) */
    if (sizeof(tg_avatar_jpeg_header) != 623 ||
        tg_avatar_jpeg_header[0] != 0xffU ||
        tg_avatar_jpeg_header[1] != 0xd8U ||
        tg_avatar_jpeg_header[158] != 0xffU ||
        tg_avatar_jpeg_header[159] != 0xc0U ||
        tg_avatar_jpeg_header[160] != 0x00U ||
        tg_avatar_jpeg_header[161] != 0x11U ||
        tg_avatar_jpeg_header[162] != 0x08U) {
        puts("avatar self-test: header template invariants broken");
        return 2;
    }
    if (tg_avatar_expand_stripped(probe, sizeof(probe), out, sizeof(out),
                                  &out_len) != 0 ||
        out_len != 623UL + 2UL + 2UL || out[164] != 0x08U ||
        out[166] != 0x08U || out[623] != 0xaaU || out[624] != 0xbbU ||
        out[out_len - 2UL] != 0xffU || out[out_len - 1UL] != 0xd9U) {
        puts("avatar self-test: expansion failed");
        return 2;
    }
    /* reject rules: too short / wrong marker / does not fit */
    if (tg_avatar_expand_stripped(probe, 2UL, out, sizeof(out), &out_len) == 0) {
        puts("avatar self-test: short payload must be rejected");
        return 2;
    }
    {
        int w;
        int h;
        unsigned char scaled[16 * 8 * 3];
        unsigned char native_rgb[8 * 4 * 3];
        unsigned char smooth[16 * 8 * 3];
        unsigned char smooth_expected[16 * 8 * 3];
        static const unsigned char bilinear_src[12] = {
            0U, 0U, 0U,       255U, 0U, 0U,
            0U, 255U, 0U,     255U, 255U, 255U
        };
        unsigned char bilinear_dst[3 * 3 * 3];
        unsigned char cache_roundtrip[12];
        unsigned char rgb[3];
        unsigned char dithered[3];

        if (tg_image_canonical_size(4000UL, 3000UL, 256, &w, &h) != 0 ||
            w != 256 || h != 192 ||
            tg_image_canonical_size(100UL, 200UL, 256, &w, &h) != 0 ||
            w != 100 || h != 200 ||
            tg_image_canonical_size(0UL, 200UL, 256, &w, &h) == 0 ||
            tg_image_decode_jpeg_scaled(photo_jpeg, sizeof(photo_jpeg),
                                        scaled, 16, 8, 32) != 0 ||
            memcmp(scaled, scaled + ((16 * 8 - 1) * 3), 3) == 0) {
            puts("avatar self-test: canonical photo geometry failed");
            return 2;
        }
        /* 0.0.95: full-size photos decode at up to 4096 (a 2560 copy at 1/2
           for a 1024 view); the cap used to stop at 1024 */
        if (tg_image_decode_jpeg_scaled(photo_jpeg, sizeof(photo_jpeg),
                                        native_rgb, 8, 4, 4096) != 0 ||
            tg_image_decode_jpeg_scaled(photo_jpeg, sizeof(photo_jpeg),
                                        native_rgb, 8, 4, 4097) == 0) {
            puts("avatar self-test: full-size decode cap wrong");
            return 2;
        }
        if (tg_image_decode_jpeg_scaled(
                photo_jpeg, sizeof(photo_jpeg), native_rgb, 8, 4, 32) != 0 ||
            tg_image_scale_rgb_bilinear(
                native_rgb, 8, 4, smooth_expected, 16, 8) != 0 ||
            tg_image_decode_jpeg_bilinear_scaled(
                photo_jpeg, sizeof(photo_jpeg), smooth, 16, 8, 32) != 0 ||
            memcmp(smooth, smooth_expected, sizeof(smooth)) != 0 ||
            memcmp(smooth, scaled, sizeof(smooth)) == 0) {
            puts("avatar self-test: filtered final upscale failed");
            return 2;
        }
        if (tg_image_scale_rgb_bilinear(
                bilinear_src, 2, 2, bilinear_dst, 3, 3) != 0 ||
            bilinear_dst[(4 * 3)] != 128U ||
            bilinear_dst[(4 * 3) + 1] != 128U ||
            bilinear_dst[(4 * 3) + 2] != 64U ||
            memcmp(bilinear_dst, bilinear_src, 3U) != 0 ||
            memcmp(bilinear_dst + (8 * 3), bilinear_src + 9, 3U) != 0) {
            puts("avatar self-test: bilinear photo scaling failed");
            return 2;
        }
        (void)remove("tg-photo-cache-selftest.pgc");
        if (tg_image_canonical_cache_write(
                "tg-photo-cache-selftest.pgc", bilinear_src, 2, 2) != 0 ||
            tg_image_canonical_cache_read(
                "tg-photo-cache-selftest.pgc", cache_roundtrip,
                sizeof(cache_roundtrip), 2, 2) != 0 ||
            memcmp(cache_roundtrip, bilinear_src,
                   sizeof(cache_roundtrip)) != 0) {
            (void)remove("tg-photo-cache-selftest.pgc");
            puts("avatar self-test: canonical cache roundtrip failed");
            return 2;
        }
        {
            FILE *bad;
            int bad_ok;

            bad = tg_file_fopen_replace("tg-photo-cache-selftest.pgc", "wb");
            if (bad == 0) {
                (void)remove("tg-photo-cache-selftest.pgc");
                puts("avatar self-test: corrupt cache setup failed");
                return 2;
            }
            bad_ok = fwrite("bad", 1, 3U, bad) == 3U;
            if (fclose(bad) != 0) {
                bad_ok = 0;
            }
            if (!bad_ok || tg_image_canonical_cache_read(
                    "tg-photo-cache-selftest.pgc", cache_roundtrip,
                    sizeof(cache_roundtrip), 2, 2) == 0) {
                (void)remove("tg-photo-cache-selftest.pgc");
                puts("avatar self-test: corrupt canonical cache accepted");
                return 2;
            }
        }
        (void)remove("tg-photo-cache-selftest.pgc");
        rgb[0] = 1U;
        rgb[1] = 128U;
        rgb[2] = 254U;
        tg_image_ordered_dither_rgb(rgb, 0, 0, dithered);
        if (dithered[0] != 0U || dithered[1] != 96U ||
            dithered[2] != 222U) {
            puts("avatar self-test: ordered photo dither failed");
            return 2;
        }
        tg_image_ordered_dither_rgb(rgb, 0, 3, dithered);
        if (dithered[0] != 29U || dithered[1] != 156U ||
            dithered[2] != 255U) {
            puts("avatar self-test: ordered photo dither clamp failed");
            return 2;
        }
        tg_image_ordered_dither_rgb_level(rgb, 0, 0, 2, dithered);
        if (dithered[0] != 0U || dithered[1] != 112U ||
            dithered[2] != 238U) {
            puts("avatar self-test: light photo dither failed");
            return 2;
        }
        tg_image_ordered_dither_rgb_level(rgb, 0, 0, 0, dithered);
        if (memcmp(rgb, dithered, 3U) != 0) {
            puts("avatar self-test: disabled photo dither failed");
            return 2;
        }
    }
    {
        static unsigned char progressive[32 * 32 * 3];
        static unsigned char complete[32 * 32 * 3];
        static unsigned char quality[32 * 32 * 3];
        tg_image_jpeg_decoder *decoder;
        int ready_rows;
        int previous_rows;
        int decode_rc;
        int step_rc;
        int steps;
        int saw_partial;

        memset(progressive, 0, sizeof(progressive));
        decoder = tg_image_jpeg_decoder_begin(
            tg_progress_jpeg, sizeof(tg_progress_jpeg), progressive,
            32, 32, 64, &decode_rc);
        if (decoder == 0) {
            puts("avatar self-test: progressive JPEG begin failed");
            return 2;
        }
        ready_rows = previous_rows = steps = saw_partial = 0;
        do {
            step_rc = tg_image_jpeg_decoder_step(
                decoder, 1U, &ready_rows, &decode_rc);
            ++steps;
            if (ready_rows < previous_rows || ready_rows > 32 || steps > 64) {
                tg_image_jpeg_decoder_destroy(decoder);
                puts("avatar self-test: progressive JPEG state mismatch");
                return 2;
            }
            if (ready_rows > 0 && ready_rows < 32) {
                saw_partial = 1;
            }
            previous_rows = ready_rows;
        } while (step_rc == 0);
        tg_image_jpeg_decoder_destroy(decoder);
        if (step_rc != 1 || ready_rows != 32 || !saw_partial || steps <= 1 ||
            tg_image_decode_jpeg_scaled(
                tg_progress_jpeg, sizeof(tg_progress_jpeg), complete,
                32, 32, 64) != 0 ||
            memcmp(progressive, complete, sizeof(progressive)) != 0) {
            puts("avatar self-test: progressive JPEG result mismatch");
            return 2;
        }
        /* The GUI's browser-style quality sequence must converge byte-for-byte
           to the ordinary finest-scale decode. Every pass is still sliced. */
        {
            static const int pass_scale[3] = { 3, 2, 0 };
            int pass;

            memset(quality, 0, sizeof(quality));
            for (pass = 0; pass < 3; ++pass) {
                int actual_scale;

                decoder = tg_image_jpeg_decoder_begin_scale(
                    tg_progress_jpeg, sizeof(tg_progress_jpeg), quality,
                    32, 32, 64, pass_scale[pass], &actual_scale, &decode_rc);
                if (decoder == 0 || actual_scale != pass_scale[pass]) {
                    tg_image_jpeg_decoder_destroy(decoder);
                    puts("avatar self-test: quality pass begin failed");
                    return 2;
                }
                do {
                    step_rc = tg_image_jpeg_decoder_step(
                        decoder, 1U, &ready_rows, &decode_rc);
                } while (step_rc == 0);
                tg_image_jpeg_decoder_destroy(decoder);
                if (step_rc != 1) {
                    puts("avatar self-test: quality pass decode failed");
                    return 2;
                }
            }
            if (memcmp(quality, complete, sizeof(quality)) != 0) {
                puts("avatar self-test: quality passes do not converge");
                return 2;
            }
        }
    }
    /* Small-palette colour choice (the emoji on AGA): tint before
       brightness, shades grouped by pixel weight, the best two-pen mix. */
    {
        static const unsigned char yellow[3] = { 251U, 205U, 45U };
        static const unsigned char brown[3] = { 150U, 90U, 30U };
        static const unsigned char pale[3] = { 255U, 255U, 170U };
        static const unsigned char orange[3] = { 230U, 130U, 20U };
        /* plain RGB distance picks the greenish one, a tint distance the
           darker yellow: tint before brightness */
        static const unsigned char darker[3] = { 190U, 150U, 40U };
        static const unsigned char greenish[3] = { 200U, 220U, 100U };
        /* three yellow shades, a red, a dark orange shade, an unused slot */
        static const unsigned char shades[6 * 3] = {
            254U, 227U, 49U,   239U, 87U, 60U,   251U, 205U, 45U,
            206U, 141U, 30U,   240U, 204U, 43U,  0U, 0U, 255U
        };
        static const unsigned long shade_w[6] = { 8UL, 12UL, 10UL, 3UL,
                                                  6UL, 0UL };
        /* what a full Workbench might offer: no yellow at all, a darker
           yellow nearest, then an orange, then a pale yellow; the best mix
           pairs the orange with the third nearest, the pale yellow */
        static const unsigned char screen[5 * 3] = {
            0U, 0U, 0U,   180U, 150U, 30U,   230U, 130U, 20U,
            255U, 255U, 170U,   60U, 80U, 200U
        };
        /* two greys far enough to found two groups, and one between them
           close to both: it joins the first, heavier group */
        static const unsigned char greys[3 * 3] = {
            180U, 180U, 180U,   230U, 230U, 230U,   205U, 205U, 205U
        };
        static const unsigned long grey_w[3] = { 10UL, 5UL, 1UL };
        unsigned char usable[5] = { 1U, 1U, 1U, 1U, 1U };
        int group_of[6];
        unsigned char group_rgb[6 * 3];
        unsigned long group_weight[6];
        int groups;
        int best;
        int pa = -1;
        int pb = -1;
        long d;
        long dp;

        if (tg_avatar_tint_distance(yellow, yellow) != 0L ||
            tg_avatar_tint_distance(yellow, pale) !=
                tg_avatar_tint_distance(pale, yellow) ||
            tg_avatar_tint_distance(yellow, pale) >=
                tg_avatar_tint_distance(yellow, brown) ||
            tg_avatar_tint_distance(yellow, orange) >=
                tg_avatar_tint_distance(yellow, brown) ||
            tg_avatar_tint_distance(yellow, darker) >=
                tg_avatar_tint_distance(yellow, greenish)) {
            puts("avatar self-test: tint distance does not put tint first");
            return 2;
        }
        groups = tg_avatar_tint_groups(shades, shade_w, 6, 1600L, 64,
                                       group_of, group_rgb, group_weight);
        if (groups != 3 || group_weight[0] != 24UL ||
            group_weight[1] != 12UL || group_weight[2] != 3UL ||
            group_of[0] != 0 || group_of[2] != 0 || group_of[4] != 0 ||
            group_of[1] != 1 || group_of[3] != 2 || group_of[5] != -1 ||
            group_rgb[0] < 240U || group_rgb[1] < 204U ||
            group_rgb[1] > 227U || group_rgb[2] > 49U) {
            printf("avatar self-test: shade groups wrong (%d groups)\n",
                   groups);
            return 2;
        }
        if (tg_avatar_tint_groups(greys, grey_w, 3, 1600L, 64, group_of,
                                  group_rgb, group_weight) != 2 ||
            group_of[0] != 0 || group_of[1] != 1 || group_of[2] != 0) {
            puts("avatar self-test: a shade between groups left the first");
            return 2;
        }
        best = tg_avatar_nearest_tint(screen, usable, 5, yellow, &d);
        if (best != 1) {
            printf("avatar self-test: nearest tint picked %d\n", best);
            return 2;
        }
        usable[1] = 0U; /* the darker yellow held exclusively elsewhere */
        if (tg_avatar_nearest_tint(screen, usable, 5, yellow, &d) != 2) {
            puts("avatar self-test: nearest tint ignored the usable mask");
            return 2;
        }
        usable[1] = 1U;
        (void)tg_avatar_nearest_tint(screen, usable, 5, yellow, &d);
        dp = tg_avatar_best_tint_pair(screen, usable, 5, yellow, 8, &pa, &pb);
        if (dp < 0L || dp >= d ||
            !((pa == 2 && pb == 3) || (pa == 3 && pb == 2))) {
            printf("avatar self-test: best pair %d+%d (%ld vs %ld)\n",
                   pa, pb, dp, d);
            return 2;
        }
    }

#if !defined(TG_NO_GUI)
    /* 0.9 step 12: EXIF orientation. Intel order with 6 and the frame
       4x2, Motorola order with 8; no EXIF is 1. A picture 3x2 turned a
       quarter right is 2x3 with its bottom-left pixel at the top-left. */
    {
        static const unsigned char ii[] = {
            0xff, 0xd8, 0xff, 0xe1, 0x00, 0x22, 'E', 'x', 'i', 'f', 0, 0,
            'I', 'I', 42, 0, 8, 0, 0, 0, 1, 0, 0x12, 0x01, 3, 0, 1, 0, 0, 0,
            6, 0, 0, 0, 0, 0, 0, 0,
            0xff, 0xc0, 0x00, 0x0b, 8, 0x00, 0x02, 0x00, 0x04, 1, 1, 0x11, 0,
            0xff, 0xda};
        static const unsigned char mm[] = {
            0xff, 0xd8, 0xff, 0xe1, 0x00, 0x22, 'E', 'x', 'i', 'f', 0, 0,
            'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1, 0x01, 0x12, 0, 3, 0, 0, 0, 1,
            0, 8, 0, 0, 0, 0, 0, 0,
            0xff, 0xda};
        static const unsigned char none[] = {0xff, 0xd8, 0xff, 0xda};
        unsigned char *pic3 = (unsigned char *)malloc(18);
        int ow = 3;
        int oh = 2;
        int sw = 0;
        int sh = 0;
        int k;

        if (pic3 == 0 ||
            tg_image_jpeg_orientation(ii, sizeof(ii), &sw, &sh) != 6 ||
            sw != 4 || sh != 2 ||
            tg_image_jpeg_orientation(mm, sizeof(mm), 0, 0) != 8 ||
            tg_image_jpeg_orientation(none, sizeof(none), 0, 0) != 1) {
            puts("avatar self-test: EXIF orientation read wrong");
            free(pic3);
            return 1;
        }
        for (k = 0; k < 18; ++k) { /* pixel i is i,i,i */
            pic3[k] = (unsigned char)(k / 3);
        }
        /* 0 1 2 / 3 4 5 a quarter right: 3 0 / 4 1 / 5 2 */
        pic3 = tg_image_rgb_orient(pic3, &ow, &oh, 6);
        if (pic3 == 0 || ow != 2 || oh != 3 || pic3[0] != 3 ||
            pic3[3] != 0 || pic3[6] != 4 || pic3[15] != 2) {
            puts("avatar self-test: a picture turned wrong");
            free(pic3);
            return 1;
        }
        /* and a quarter left takes it back */
        pic3 = tg_image_rgb_orient(pic3, &ow, &oh, 8);
        for (k = 0; pic3 != 0 && k < 6 && pic3[k * 3] == k; ++k) {
        }
        free(pic3);
        if (k != 6 || ow != 3 || oh != 2) {
            puts("avatar self-test: a picture turned back wrong");
            return 1;
        }
    }
    /* step 10: the JPEG writer. The AC tables hold each of the 162
       symbols once; a picture written and read back by the decoder is
       the picture (within what quality 90 loses); the square cut takes
       the side asked for from the end asked for. */
    {
        static tg_jpeg_huff tables[4];
        static unsigned char pic[64 * 64 * 3];
        static unsigned char back[64 * 64 * 3];
        static unsigned char file[16384];
        unsigned char *cut = 0;
        unsigned long got;
        unsigned long err = 0UL;
        unsigned long worst = 0UL;
        int side = 0;
        int x;
        int y;
        int sym;
        FILE *f;

        if (tg_jpeg_tables(tables) != 0) {
            puts("avatar self-test: jpeg tables");
            return 1;
        }
        for (sym = 0; sym < 256; ++sym) {
            int want = sym == 0 || sym == 0xf0 ||
                       ((sym & 15) >= 1 && (sym & 15) <= 10);

            if ((tables[1].size[sym] != 0U) != want ||
                (tables[3].size[sym] != 0U) != want) {
                puts("avatar self-test: jpeg ac symbols");
                return 1;
            }
        }
        for (y = 0; y < 64; ++y) {
            for (x = 0; x < 64; ++x) {
                unsigned char *p = pic + (y * 64 + x) * 3;

                p[0] = (unsigned char)(x * 4);
                p[1] = (unsigned char)(y * 4);
                p[2] = (unsigned char)(x < 32 ? 200 : 40);
            }
        }
        if (tg_jpeg_write_file("amigram-jpeg-test.tmp", pic, 64, 64, 90) !=
            0) {
            puts("avatar self-test: jpeg write");
            return 1;
        }
        f = fopen("amigram-jpeg-test.tmp", "rb");
        got = f != 0 ? (unsigned long)fread(file, 1, sizeof(file), f) : 0UL;
        if (f != 0) {
            fclose(f);
        }
        remove("amigram-jpeg-test.tmp");
        if (got < 600UL || got >= sizeof(file) || file[0] != 0xffU ||
            file[1] != 0xd8U || file[got - 2] != 0xffU ||
            file[got - 1] != 0xd9U ||
            tg_avatar_decode_jpeg(file, got, back, 64, 64) != 0) {
            puts("avatar self-test: jpeg read back");
            return 1;
        }
        for (x = 0; x < 64 * 64 * 3; ++x) {
            unsigned long d = pic[x] > back[x]
                                  ? (unsigned long)(pic[x] - back[x])
                                  : (unsigned long)(back[x] - pic[x]);

            err += d;
            if (d > worst) {
                worst = d;
            }
        }
        if (err / (64UL * 64UL * 3UL) > 3UL || worst > 48UL) {
            printf("avatar self-test: jpeg error %lu worst %lu\n",
                   err / (64UL * 64UL * 3UL), worst);
            return 1;
        }
        /* 64 wide, 32 high: the end's square starts at x 32 */
        if (tg_image_square_cut(pic, 64, 32, 2, 16, &cut, &side) != 0 ||
            side != 16 || cut == 0 || cut[0] < 120U || cut[2] != 40U) {
            free(cut);
            puts("avatar self-test: square cut");
            return 1;
        }
        free(cut);
        cut = 0;
        if (tg_image_square_cut(pic, 64, 32, 0, 99, &cut, &side) != 0 ||
            side != 32 || cut[0] != 0U || cut[2] != 200U) {
            free(cut);
            puts("avatar self-test: square cut start");
            return 1;
        }
        free(cut);
    }
#endif
    puts("avatar self-test: ok (template 623 bytes, patch h/w, FFD9 tail)");
    return 0;
}
#endif /* !TG_NO_SELFTEST */
