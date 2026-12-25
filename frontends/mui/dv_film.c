/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A picture of a film, brightness and colour apart as a decoder gives them,
 * made into the pixels of a rectangle.
 */

#include "dv_pictures.h"

#include <stdlib.h>
#include <string.h>

/* 65536 times what the standards say: red and green from V, green and blue
   from U. Of each, BT.601 and BT.709 with 16 to 235, then with 0 to 255. */
static const long dv_yuv_parts[4][4] = {{104597L, 53279L, 25675L, 132201L},
                                        {117489L, 34925L, 13975L, 138438L},
                                        {91881L, 46802L, 22553L, 116130L},
                                        {103206L, 30679L, 12276L, 121609L}};

static struct {
    int made; /* 1 + the kind they were made for */
    long y[256];
    long rv[256];
    long gv[256];
    long gu[256];
    long bu[256];
} dv_yuv_is;

static void dv_yuv_make(int kind)
{
    const long *p = dv_yuv_parts[kind & 3];
    int k;

    if (dv_yuv_is.made == kind + 1) {
        return;
    }
    for (k = 0; k < 256; ++k) {
        long c = (long)k - 128L;

        dv_yuv_is.y[k] = ((kind & DV_YUV_FULL) != 0
                              ? (long)k * 65536L
                              : ((long)k - 16L) * 76309L) +
                         32768L;
        dv_yuv_is.rv[k] = c * p[0];
        dv_yuv_is.gv[k] = -c * p[1];
        dv_yuv_is.gu[k] = -c * p[2];
        dv_yuv_is.bu[k] = c * p[3];
    }
    dv_yuv_is.made = kind + 1;
}

static unsigned char dv_yuv_byte(long v)
{
    return (unsigned char)(v < 0L ? 0L : v > 0xffffffL ? 255L : v >> 16);
}

/* Where pixel k of `to` falls among `of`, 256 times it, never past the
   last; with means of `each` pixels, the first of them. */
static long dv_film_at(int k, int of, int to, int each)
{
    long at = (long)((2.0 * k + 1.0) * of * 128.0 / to) - (long)each * 128L;
    long most = (long)(of - each) * 256L;

    at = at < 0L ? 0L : at > most ? most : at;
    return each > 1 ? at & ~255L : at;
}

typedef struct dv_plane {
    const unsigned char *p; /* its top left as it is shown */
    long right;             /* to the next one on the right */
    long down;
} dv_plane;

static void dv_plane_of(dv_plane *out, const dv_yuv *f, int k)
{
    int w = k == 0 ? f->w : (f->w + 1) / 2;
    int h = k == 0 ? f->h : (f->h + 1) / 2;
    long s = f->stride[k];

    out->p = f->plane[k];
    out->right = 1L;
    out->down = s;
    if (f->turn == 90) {
        out->p += (h - 1) * s;
        out->right = -s;
        out->down = 1L;
    } else if (f->turn == 180) {
        out->p += (h - 1) * s + w - 1;
        out->right = -1L;
        out->down = -s;
    } else if (f->turn == 270) {
        out->p += w - 1;
        out->right = s;
        out->down = -1L;
    }
}

int dv_film(unsigned char *out, int to_w, int to_h, const dv_yuv *f)
{
    int sideways = f->turn == 90 || f->turn == 270;
    int w = sideways ? f->h : f->w;
    int h = sideways ? f->w : f->h;
    int each = w / (to_w > 0 ? to_w : 1);
    dv_plane plane[3];
    long *col;
    int x;
    int y;

    if (w < 1 || h < 1 || to_w < 1 || to_h < 1) {
        return 0;
    }
    each = each > h / to_h ? h / to_h : each;
    each = each < 1 ? 1 : each > 4 ? 4 : each;
    col = (long *)malloc((size_t)to_w * sizeof(*col));
    if (col == 0) {
        return 0;
    }
    for (x = 0; x < to_w; ++x) {
        col[x] = dv_film_at(x, w, to_w, each);
    }
    for (x = 0; x < 3; ++x) {
        dv_plane_of(&plane[x], f, x);
    }
    dv_yuv_make(f->kind);
    for (y = 0; y < to_h; ++y) {
        long sy = dv_film_at(y, h, to_h, each);
        long middle = (sy >> 8) + each / 2;
        const unsigned char *row = plane[0].p + (sy >> 8) * plane[0].down;
        const unsigned char *u = plane[1].p + (middle >> 1) * plane[1].down;
        const unsigned char *v = plane[2].p + (middle >> 1) * plane[2].down;
        long under = (sy >> 8) + 1L < (long)h ? plane[0].down : 0L;
        long fy = sy & 255L;

        for (x = 0; x < to_w; ++x, out += 3) {
            long at = col[x] >> 8;
            const unsigned char *p = row + at * plane[0].right;
            long c = (at + each / 2) >> 1;
            int cu = u[c * plane[1].right];
            int cv = v[c * plane[2].right];
            long l;

            if (each == 1) {
                long fx = col[x] & 255L;
                long next = at + 1L < (long)w ? plane[0].right : 0L;

                l = fx == 0L && fy == 0L
                        ? p[0]
                        : ((p[0] * (256L - fx) + p[next] * fx) *
                               (256L - fy) +
                           (p[under] * (256L - fx) + p[under + next] * fx) *
                               fy +
                           32768L) >>
                              16;
            } else {
                int i;
                int k;

                for (l = 0L, k = 0; k < each; ++k) {
                    const unsigned char *q = p + k * plane[0].down;

                    for (i = 0; i < each; ++i, q += plane[0].right) {
                        l += *q;
                    }
                }
                l = (l + each * each / 2) / (each * each);
            }
            l = dv_yuv_is.y[l];
            out[0] = dv_yuv_byte(l + dv_yuv_is.rv[cv]);
            out[1] = dv_yuv_byte(l + dv_yuv_is.gv[cv] + dv_yuv_is.gu[cu]);
            out[2] = dv_yuv_byte(l + dv_yuv_is.bu[cu]);
        }
    }
    free(col);
    return 1;
}

void dv_film_through(unsigned char *argb, int to_w, int to_h,
                     const dv_yuv *f, const unsigned char *alpha,
                     long alpha_stride)
{
    int x;
    int y;

    dv_yuv_make(f->kind);
    for (y = 0; y < to_h; ++y) {
        int y0 = (int)((long)y * f->h / to_h);
        int y1 = (int)((long)(y + 1) * f->h / to_h);

        y1 = y1 <= y0 ? y0 + 1 : y1;
        for (x = 0; x < to_w; ++x, argb += 4) {
            int x0 = (int)((long)x * f->w / to_w);
            int x1 = (int)((long)(x + 1) * f->w / to_w);
            unsigned long all = 0UL;
            unsigned long sum[3] = {0UL, 0UL, 0UL};
            long light;
            int cy;
            int cx;
            int u;
            int v;

            x1 = x1 <= x0 ? x0 + 1 : x1;
            for (cy = y0; cy < y1; ++cy) {
                const unsigned char *l = f->plane[0] + cy * f->stride[0];
                const unsigned char *b =
                    f->plane[1] + (cy >> 1) * f->stride[1];
                const unsigned char *r =
                    f->plane[2] + (cy >> 1) * f->stride[2];
                const unsigned char *a =
                    alpha != 0 ? alpha + cy * alpha_stride : 0;

                for (cx = x0; cx < x1; ++cx) {
                    unsigned long part = a != 0 ? a[cx] : 255UL;

                    all += part;
                    sum[0] += part * l[cx];
                    sum[1] += part * b[cx >> 1];
                    sum[2] += part * r[cx >> 1];
                }
            }
            cx = (y1 - y0) * (x1 - x0);
            argb[0] = (unsigned char)((all + (unsigned long)cx / 2UL) /
                                      (unsigned long)cx);
            if (argb[0] == 0U) {
                argb[1] = argb[2] = argb[3] = 0U;
                continue;
            }
            light = dv_yuv_is.y[(sum[0] + all / 2UL) / all];
            u = (int)((sum[1] + all / 2UL) / all);
            v = (int)((sum[2] + all / 2UL) / all);
            argb[1] = dv_yuv_byte(light + dv_yuv_is.rv[v]);
            argb[2] =
                dv_yuv_byte(light + dv_yuv_is.gv[v] + dv_yuv_is.gu[u]);
            argb[3] = dv_yuv_byte(light + dv_yuv_is.bu[u]);
        }
    }
}
