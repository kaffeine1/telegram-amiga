/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What is behind the chats: colours that melt into each other, a picture,
 * or a pattern over the colours.
 */

#include "dv.h"
#include "dv_pictures.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DV_GRID 24

/* The colour at (x, y), both from 0 to 1, of three or four of them. */
static void dv_paper_melt(const unsigned long *color, int n, double x,
                          double y, double *part)
{
    static const double px[4] = {0.80, 0.35, 0.20, 0.65};
    static const double py[4] = {0.10, 0.25, 0.90, 0.75};
    double sum = 0.0;
    int k;
    int i;

    part[0] = part[1] = part[2] = 0.0;
    for (k = 0; k < n; ++k) {
        double dx = x - px[k];
        double dy = y - py[k];
        double f = 0.95 - sqrt(dx * dx + dy * dy);

        if (f > 0.0) {
            f = f * f * f * f;
            sum += f;
            for (i = 0; i < 3; ++i) {
                part[i] += f * (double)((color[k] >> (16 - 8 * i)) & 255UL);
            }
        }
    }
    for (i = 0; i < 3; ++i) {
        part[i] = sum > 0.0 ? part[i] / sum : 0.0;
    }
}

/* One colour, two that melt in a direction, or more. */
static void dv_paper_colors(unsigned char *out, int w, int h,
                            const dv_paper *p)
{
    static int grid[(DV_GRID + 1) * (DV_GRID + 1)][3];
    const unsigned long *color = p->color;
    double to_x = -sin(p->turn * 3.14159265358979 / 180.0);
    double to_y = cos(p->turn * 3.14159265358979 / 180.0);
    int gx;
    int gy;
    int x;
    int y;
    int i;

    for (gy = 0; gy <= DV_GRID; ++gy) {
        for (gx = 0; gx <= DV_GRID; ++gx) {
            double part[3];
            double at = 0.0;

            if (p->colors > 2) {
                dv_paper_melt(color, p->colors, (double)gx / DV_GRID,
                              (double)gy / DV_GRID, part);
            } else {
                if (p->colors > 1) {
                    at = 0.5 + (((double)gx / DV_GRID - 0.5) * to_x +
                                ((double)gy / DV_GRID - 0.5) * to_y) /
                                   (fabs(to_x) + fabs(to_y));
                }
                for (i = 0; i < 3; ++i) {
                    double from = (double)((color[0] >> (16 - 8 * i)) &
                                           255UL);
                    double to = (double)((color[1] >> (16 - 8 * i)) & 255UL);

                    part[i] = from + (to - from) * at;
                }
            }
            for (i = 0; i < 3; ++i) {
                grid[gy * (DV_GRID + 1) + gx][i] = (int)(part[i] * 256.0);
            }
        }
    }
    for (y = 0; y < h; ++y) {
        long fy = (long)y * DV_GRID * 256L / h;
        int ry = (int)(fy >> 8);
        int ty = (int)(fy & 255L);

        for (x = 0; x < w; ++x) {
            long fx = (long)x * DV_GRID * 256L / w;
            int rx = (int)(fx >> 8);
            int tx = (int)(fx & 255L);
            int at = ry * (DV_GRID + 1) + rx;

            for (i = 0; i < 3; ++i) {
                long a = (long)grid[at][i] * (256 - tx) +
                         (long)grid[at + 1][i] * tx;
                long b = (long)grid[at + DV_GRID + 1][i] * (256 - tx) +
                         (long)grid[at + DV_GRID + 2][i] * tx;

                *out++ = (unsigned char)(((a >> 8) * (256 - ty) +
                                          (b >> 8) * ty) >> 16);
            }
        }
    }
}

/* As large as covers w x h, its middle in the middle. */
static void dv_paper_picture(unsigned char *out, int w, int h,
                             const dv_paper *p)
{
    double by = (double)w / p->w;
    int to_w;
    int to_h;

    if (by < (double)h / p->h) {
        by = (double)h / p->h;
    }
    to_w = (int)(by * p->w + 0.5);
    to_h = (int)(by * p->h + 0.5);
    to_w = to_w < w ? w : to_w;
    to_h = to_h < h ? h : to_h;
    dv_picture_part(out, w, h, p->pixels, p->w, p->h, to_w, to_h,
                    (to_w - w) / 2, (to_h - h) / 2, 1);
}

/* How much of the pattern is at (x, y), in 1/256 of its pixels. */
static int dv_paper_cover(const dv_paper *p, long x, long y)
{
    int x0 = (int)(x >> 8);
    int y0 = (int)(y >> 8);
    int x1 = x0 + 1 < p->w ? x0 + 1 : 0; /* the next one begins there */
    int y1 = y0 + 1 < p->h ? y0 + 1 : y0;
    const unsigned char *up = p->pixels + (long)y0 * p->w;
    const unsigned char *down = p->pixels + (long)y1 * p->w;
    int tx = (int)(x & 255L);
    int ty = (int)(y & 255L);

    return ((up[x0] * (256 - tx) + up[x1] * tx) * (256 - ty) +
            (down[x0] * (256 - tx) + down[x1] * tx) * ty) >>
           16;
}

/* The pattern over the colours in `out`: as high as they are, and as often
   beside itself as it takes. It darkens them, as black in soft light, or is
   what is left of them on black. */
static void dv_paper_over(unsigned char *out, int w, int h,
                          const dv_paper *p)
{
    int black = p->strength < 0;
    int most = black ? -p->strength : p->strength;
    double tile = (double)p->w * h / p->h;
    double from = tile - fmod(w / 2.0 - tile / 2.0, tile);
    int x;
    int y;
    int i;

    for (y = 0; y < h; ++y) {
        long py = (long)((double)y * p->h * 256.0 / h);

        for (x = 0; x < w; ++x, out += 3) {
            long px = (long)(fmod(from + x, tile) * p->w * 256.0 / tile);
            int part;

            px = px > p->w * 256L - 1L ? p->w * 256L - 1L : px;
            part = dv_paper_cover(p, px < 0L ? 0L : px, py) * most / 100;
            for (i = 0; i < 3; ++i) {
                int v = out[i];

                out[i] = (unsigned char)(black ? v * part / 255
                                               : v - (v - v * v / 255) *
                                                         part / 255);
            }
        }
    }
}

int dv_paper_is(const dv_paper *p)
{
    return p->colors > 0 || p->pixels != 0;
}

void dv_paper_draw(unsigned char *out, int w, int h, const dv_paper *p)
{
    if (p->pixels != 0 && !p->pattern) {
        dv_paper_picture(out, w, h, p);
    } else if (p->colors > 0) {
        dv_paper_colors(out, w, h, p);
        if (p->pixels != 0) {
            dv_paper_over(out, w, h, p);
        }
    } else {
        memset(out, 0, (size_t)w * (size_t)h * 3U);
    }
}

void dv_paper_free(dv_paper *p)
{
    free(p->pixels);
    memset(p, 0, sizeof(*p));
}

/* The mean of what is round each pixel of a line, `step` bytes from one to
   the next, r on each side. */
static void dv_blur_line(unsigned char *line, int count, int step, int r,
                         unsigned char *was)
{
    long sum = 0L;
    int all = 2 * r + 1;
    int k;

    for (k = 0; k < count; ++k) {
        was[k] = line[(long)k * step];
    }
    for (k = -r; k <= r; ++k) {
        sum += was[k < 0 ? 0 : k >= count ? count - 1 : k];
    }
    for (k = 0; k < count; ++k) {
        int in = k + r + 1;
        int gone = k - r;

        line[(long)k * step] = (unsigned char)(sum / all);
        sum += was[in >= count ? count - 1 : in];
        sum -= was[gone < 0 ? 0 : gone];
    }
}

#define DV_BLUR_SIDE 450 /* there is no more to see in a larger one */
#define DV_BLUR 6

int dv_paper_blur(dv_paper *p)
{
    int most = p->w > p->h ? p->w : p->h;
    int w = p->w;
    int h = p->h;
    unsigned char *small;
    unsigned char *was;
    int pass;
    int k;

    if (p->pixels == 0 || p->pattern) {
        return 0;
    }
    if (most > DV_BLUR_SIDE) {
        w = (int)((long)w * DV_BLUR_SIDE / most);
        h = (int)((long)h * DV_BLUR_SIDE / most);
        w = w < 1 ? 1 : w;
        h = h < 1 ? 1 : h;
    }
    small = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
    was = (unsigned char *)malloc((size_t)(w > h ? w : h));
    if (small == 0 || was == 0 ||
        dv_picture_shrink(small, p->pixels, p->w, p->h, w, h) != 0) {
        free(small);
        free(was);
        return 0;
    }
    for (pass = 0; pass < 3; ++pass) { /* three of them look round */
        for (k = 0; k < 3 * h; ++k) {
            dv_blur_line(small + (long)(k / 3) * w * 3 + k % 3, w, 3,
                         DV_BLUR, was);
        }
        for (k = 0; k < 3 * w; ++k) {
            dv_blur_line(small + k, h, 3 * w, DV_BLUR, was);
        }
    }
    free(was);
    free(p->pixels);
    p->pixels = small;
    p->w = w;
    p->h = h;
    return 1;
}
