/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Shapes with smooth edges, icons, userpics, text with emoji and the
 * background of a chat, on a dv_canvas.
 */

#include "dv.h"
#include "dv_pictures.h"

#include "emojis.h"
#include "tg_mtproto_login.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DV_TILE 72

/* One tile of pixels for everything drawn with an alpha: one thread. */
static unsigned char dv_tile[DV_TILE * DV_TILE * 4];

/* ---- The themes: dv.h has the order of their colours ---- */

/* The four colours of each Workbench, and shades of them where one of the
   four could not be read on another. */
static const unsigned long dv_theme_rgb[DV_THEMES][DV_COLORS] = {
    {0xffffffUL, 0x000000UL, 0x999999UL, 0xf1f1f1UL, 0x40a7e3UL,
     0x168acdUL, 0x222222UL, 0xe7e7e7UL, 0x419fd9UL, 0xbbbbbbUL,
     0x5dc452UL, 0xdd4b39UL, 0xffffffUL, 0xeffddeUL, 0xa0acb6UL,
     0x6db566UL, 0x748ea2UL, 0x3ac346UL, 0x45a32dUL, 0x168acdUL,
     0x37a1deUL, 0x5eb854UL, 0x4e7391UL, 0x459866UL, 0x517c41UL,
     0x999999UL, 0xbfe0f5UL, 0x78c67fUL, 0xb3e2b4UL, 0xd4dee6UL,
     0xc4d6c0UL, 0xd0d0d0UL, 0x39a5dbUL, 0xe3f1faUL, 0x293a4cUL,
     0x17212bUL, 0x223142UL, 0x8897a6UL, 0x64b9faUL, 0x8393a3UL,
     0xdbddbbUL, 0x6ba587UL, 0xd5d88dUL, 0x88b884UL, 0xfcfbfaUL,
     0x538bb4UL, 0xffffffUL, 0xffffffUL, 0xffffffUL},
    {0x17212bUL, 0xf5f5f5UL, 0x708499UL, 0x232e3cUL, 0x5288c1UL,
     0x6ab3f3UL, 0xe9e8e8UL, 0x111921UL, 0x2b5278UL, 0x3e546aUL,
     0x72bcfdUL, 0xff525dUL, 0x182533UL, 0x2b5278UL, 0x6d7f8fUL,
     0x7da8d3UL, 0x0e1621UL, 0x0e1621UL, 0x90caffUL, 0x83caffUL,
     0x429bdbUL, 0x65b9f4UL, 0x5a8cb7UL, 0xaed1f3UL, 0x213040UL,
     0x6c7883UL, 0x2e70a5UL, 0x4c9ce2UL, 0x4b7fb3UL, 0x3a4d61UL,
     0x1d2b3aUL, 0x0a1018UL, 0x3476abUL, 0x232e3cUL, 0x0e1621UL,
     0x25303eUL, 0x1e2733UL, 0x768c9eUL, 0x64b9faUL, 0x768c9eUL,
     0x101a26UL, 0x0d141eUL, 0x14202dUL, 0x0e1722UL, 0x182433UL,
     0xffffffUL, 0xffffffUL, 0xffffffUL, 0xffffffUL},
    {0xaaaaaaUL, 0x000000UL, 0x333333UL, 0xbbbbbbUL, 0x1a3c70UL,
     0x1a3c70UL, 0x000000UL, 0x666666UL, 0x6688bbUL, 0x555555UL,
     0x000000UL, 0x800000UL, 0xffffffUL, 0x6688bbUL, 0x555555UL,
     0x000000UL, 0x000000UL, 0x000000UL, 0x001a44UL, 0xffffffUL,
     0x1a3c70UL, 0x001a44UL, 0x1a3c70UL, 0x001a44UL, 0x000000UL,
     0x222222UL, 0x6688bbUL, 0x001a44UL, 0xaabbddUL, 0xaabbddUL,
     0x888888UL, 0x000000UL, 0x335588UL, 0xc4c4c4UL, 0x000000UL,
     0x335588UL, 0x333333UL, 0xaaaaaaUL, 0xffffffUL, 0xaaaaaaUL,
     0xaaaaaaUL, 0xaaaaaaUL, 0xaaaaaaUL, 0xaaaaaaUL, 0x6688bbUL,
     0x000000UL, 0xffffffUL, 0x000000UL, 0x000000UL},
    {0x0055aaUL, 0xffffffUL, 0xd0deeeUL, 0x004488UL, 0xff8800UL,
     0xffc077UL, 0xffffffUL, 0x000022UL, 0xff8800UL, 0x88aaccUL,
     0xffc077UL, 0xffbdbdUL, 0x000022UL, 0x003377UL, 0xaabbccUL,
     0xbbccddUL, 0x000000UL, 0x000000UL, 0xffc077UL, 0xffaa44UL,
     0xff8800UL, 0xff8800UL, 0xaacceeUL, 0xaacceeUL, 0x000022UL,
     0xd0deeeUL, 0x000022UL, 0xff8800UL, 0x5577aaUL, 0x445577UL,
     0x003366UL, 0xffffffUL, 0xffa030UL, 0x004488UL, 0x000022UL,
     0x003377UL, 0x001f55UL, 0xd0deeeUL, 0xff8800UL, 0xd0deeeUL,
     0x0055aaUL, 0x0055aaUL, 0x0055aaUL, 0x0055aaUL, 0x000022UL,
     0xffffffUL, 0x000022UL, 0x000022UL, 0x000022UL}
};
unsigned long dv_color[DV_COLORS] = {
    0xffffffUL, 0x000000UL, 0x999999UL, 0xf1f1f1UL, 0x40a7e3UL,
    0x168acdUL, 0x222222UL, 0xe7e7e7UL, 0x419fd9UL, 0xbbbbbbUL,
    0x5dc452UL, 0xdd4b39UL, 0xffffffUL, 0xeffddeUL, 0xa0acb6UL,
    0x6db566UL, 0x748ea2UL, 0x3ac346UL, 0x45a32dUL, 0x168acdUL,
    0x37a1deUL, 0x5eb854UL, 0x4e7391UL, 0x459866UL, 0x517c41UL,
    0x999999UL, 0xbfe0f5UL, 0x78c67fUL, 0xb3e2b4UL, 0xd4dee6UL,
    0xc4d6c0UL, 0xd0d0d0UL, 0x39a5dbUL, 0xe3f1faUL, 0x293a4cUL,
    0x17212bUL, 0x223142UL, 0x8897a6UL, 0x64b9faUL, 0x8393a3UL,
    0xdbddbbUL, 0x6ba587UL, 0xd5d88dUL, 0x88b884UL, 0xfcfbfaUL,
    0x538bb4UL, 0xffffffUL, 0xffffffUL, 0xffffffUL
};
static int dv_themed;
static int dv_tinted;

/* What is behind the chats in the place of the theme's own colours: of all
   of them, and of the open one. */
static dv_paper dv_wall_is[2];

static const dv_paper *dv_wall_now(void)
{
    return dv_paper_is(&dv_wall_is[1])   ? &dv_wall_is[1]
           : dv_paper_is(&dv_wall_is[0]) ? &dv_wall_is[0]
                                         : 0;
}

/* The dates and such are written on the wall's own colour, darker. */
#define DV_INK 24
static void dv_wall_ink(void)
{
    static unsigned char small[DV_INK * DV_INK * 3];
    const dv_paper *p = dv_wall_now();
    unsigned long sum[3];
    int k;

    if (p == 0) {
        return;
    }
    dv_paper_draw(small, DV_INK, DV_INK, p);
    sum[0] = sum[1] = sum[2] = 0UL;
    for (k = 0; k < DV_INK * DV_INK * 3; ++k) {
        sum[k % 3] += small[k];
    }
    DV_C_SERVICE = 0UL;
    for (k = 0; k < 3; ++k) {
        DV_C_SERVICE = DV_C_SERVICE << 8 |
                       sum[k] / (2UL * DV_INK * DV_INK);
    }
}

void dv_wall_set(int chat, const dv_paper *p)
{
    dv_paper_free(&dv_wall_is[chat]);
    if (p != 0) {
        dv_wall_is[chat] = *p;
    }
    dv_theme(dv_themed);
}

void dv_theme_swatch(int theme, unsigned long *rgb)
{
    const unsigned long *of = dv_theme_rgb[theme];

    rgb[0] = of[0];
    rgb[1] = theme > DV_NIGHT ? of[45] : of[34];
    rgb[2] = of[4];
}

void dv_theme(int theme)
{
    int k;

    dv_themed = theme > 0 && theme < DV_THEMES ? theme : DV_DAY;
    for (k = 0; k < DV_COLORS; ++k) {
        dv_color[k] = dv_tint(dv_theme_rgb[dv_themed][k],
                              dv_themed <= DV_NIGHT ? dv_tinted : 0);
    }
    dv_wall_ink();
}

void dv_accent(int tint)
{
    dv_tinted = tint;
    dv_theme(dv_themed);
}

int dv_seen(const dv_canvas *c, int x, int y, int w, int h)
{
    return w > 0 && h > 0 && x < c->clip_x + c->clip_w && x + w > c->clip_x &&
           y < c->clip_y + c->clip_h && y + h > c->clip_y;
}

static void dv_put(unsigned char *p, unsigned long rgb, int alpha)
{
    p[0] = (unsigned char)alpha;
    p[1] = (unsigned char)((rgb >> 16) & 255UL);
    p[2] = (unsigned char)((rgb >> 8) & 255UL);
    p[3] = (unsigned char)(rgb & 255UL);
}

void dv_blend(dv_canvas *c, int x, int y, int w, int h, unsigned long rgb,
              int alpha)
{
    int i;
    int tx;
    int ty;

    if (!dv_seen(c, x, y, w, h) || alpha <= 0) {
        return;
    }
    if (alpha >= 255) {
        c->fill(c, x, y, w, h, rgb);
        return;
    }
    for (i = 0; i < DV_TILE * DV_TILE; ++i) {
        dv_put(dv_tile + i * 4, rgb, alpha);
    }
    for (ty = 0; ty < h; ty += DV_TILE) {
        int th = h - ty < DV_TILE ? h - ty : DV_TILE;

        for (tx = 0; tx < w; tx += DV_TILE) {
            int tw = w - tx < DV_TILE ? w - tx : DV_TILE;

            if (dv_seen(c, x + tx, y + ty, tw, th)) {
                c->argb(c, x + tx, y + ty, tw, th, dv_tile, DV_TILE * 4);
            }
        }
    }
}

/* How much of the pixel (px, py) lies within r of (cx, cy), 0 to 255. */
static int dv_cover(double px, double py, double cx, double cy, double r)
{
    double dx = px + 0.5 - cx;
    double dy = py + 0.5 - cy;
    double d = r + 0.5 - sqrt(dx * dx + dy * dy);

    if (d <= 0.0) {
        return 0;
    }
    if (d >= 1.0) {
        return 255;
    }
    return (int)(d * 255.0);
}

/* One corner of radius r at (x, y); (sx, sy) = where the circle's centre
   is: 1 to the right of / below the corner's box, 0 on its other side. */
static void dv_corner(dv_canvas *c, int x, int y, int r, int sx, int sy,
                      unsigned long rgb, int alpha)
{
    int px;
    int py;

    if (r <= 0 || r > DV_TILE || !dv_seen(c, x, y, r, r)) {
        return;
    }
    for (py = 0; py < r; ++py) {
        for (px = 0; px < r; ++px) {
            int a = dv_cover((double)px, (double)py, sx ? (double)r : 0.0,
                             sy ? (double)r : 0.0, (double)r);

            dv_put(dv_tile + (py * r + px) * 4, rgb, a * alpha / 255);
        }
    }
    c->argb(c, x, y, r, r, dv_tile, r * 4);
}

void dv_round(dv_canvas *c, int x, int y, int w, int h, int r0, int r1,
              int r2, int r3, unsigned long rgb, int alpha)
{
    int top = r0 > r1 ? r0 : r1;
    int bottom = r2 > r3 ? r2 : r3;

    if (!dv_seen(c, x, y, w, h)) {
        return;
    }
    if (top + bottom > h) { /* a pill */
        top = h / 2;
        bottom = h - top;
        r0 = r0 > top ? top : r0;
        r1 = r1 > top ? top : r1;
        r2 = r2 > bottom ? bottom : r2;
        r3 = r3 > bottom ? bottom : r3;
    }
    dv_blend(c, x + r0, y, w - r0 - r1, top, rgb, alpha);
    dv_blend(c, x, y + r0, r0, top - r0, rgb, alpha);
    dv_blend(c, x + w - r1, y + r1, r1, top - r1, rgb, alpha);
    dv_blend(c, x, y + top, w, h - top - bottom, rgb, alpha);
    dv_blend(c, x + r3, y + h - bottom, w - r3 - r2, bottom, rgb, alpha);
    dv_blend(c, x, y + h - bottom, r3, bottom - r3, rgb, alpha);
    dv_blend(c, x + w - r2, y + h - bottom, r2, bottom - r2, rgb, alpha);
    dv_corner(c, x, y, r0, 1, 1, rgb, alpha);
    dv_corner(c, x + w - r1, y, r1, 0, 1, rgb, alpha);
    dv_corner(c, x + w - r2, y + h - r2, r2, 0, 0, rgb, alpha);
    dv_corner(c, x, y + h - r3, r3, 1, 0, rgb, alpha);
}

/* The corner again, its colour out of a picture. */
static void dv_corner_picture(dv_canvas *c, int x, int y, int r, int sx,
                              int sy, const unsigned char *rgb, int stride)
{
    int px;
    int py;

    if (r <= 0 || r > DV_TILE || !dv_seen(c, x, y, r, r)) {
        return;
    }
    for (py = 0; py < r; ++py) {
        for (px = 0; px < r; ++px) {
            const unsigned char *s = rgb + py * stride + px * 3;
            unsigned char *d = dv_tile + (py * r + px) * 4;

            d[0] = (unsigned char)dv_cover(
                (double)px, (double)py, sx ? (double)r : 0.0,
                sy ? (double)r : 0.0, (double)r);
            d[1] = s[0];
            d[2] = s[1];
            d[3] = s[2];
        }
    }
    c->argb(c, x, y, r, r, dv_tile, r * 4);
}

/* A picture d x d in a circle as wide, some rows at a time. */
void dv_picture_disc(dv_canvas *c, int x, int y, int d,
                     const unsigned char *rgb)
{
    static unsigned char band[DV_DISC_MAX * 16 * 4];
    double r = (double)d / 2.0;
    int py;

    if (d < 2 || d > DV_DISC_MAX) {
        return;
    }
    for (py = 0; py < d; py += 16) {
        int rows = d - py < 16 ? d - py : 16;
        unsigned char *to = band;
        int row;
        int px;

        if (!dv_seen(c, x, y + py, d, rows)) {
            rgb += (long)d * rows * 3L;
            continue;
        }
        for (row = 0; row < rows; ++row) {
            double dy = (double)(py + row) + 0.5 - r;

            for (px = 0; px < d; ++px, to += 4, rgb += 3) {
                double dx = (double)px + 0.5 - r;
                double far = dx * dx + dy * dy;
                double in = far <= (r - 1.0) * (r - 1.0) ? 1.0
                            : far >= (r + 1.0) * (r + 1.0)
                                ? 0.0
                                : r + 0.5 - sqrt(far);

                to[0] = (unsigned char)(in >= 1.0  ? 255.0
                                        : in <= 0.0 ? 0.0
                                                    : in * 255.0);
                to[1] = rgb[0];
                to[2] = rgb[1];
                to[3] = rgb[2];
            }
        }
        c->argb(c, x, y + py, d, rows, band, d * 4);
    }
}

void dv_picture_round(dv_canvas *c, int x, int y, int w, int h, int r0,
                      int r1, int r2, int r3, const unsigned char *rgb)
{
    int top = r0 > r1 ? r0 : r1;
    int bottom = r2 > r3 ? r2 : r3;
    int stride = w * 3;
#define DV_AT(px, py) (rgb + (py) * stride + (px) * 3)

    if (!dv_seen(c, x, y, w, h) || top + bottom > h) {
        return;
    }
    if (h - top - bottom > 0) {
        c->rgb(c, x, y + top, w, h - top - bottom, DV_AT(0, top), stride);
    }
    if (top > 0) {
        c->rgb(c, x + r0, y, w - r0 - r1, top, DV_AT(r0, 0), stride);
        if (top > r0 && r0 > 0) {
            c->rgb(c, x, y + r0, r0, top - r0, DV_AT(0, r0), stride);
        }
        if (top > r1 && r1 > 0) {
            c->rgb(c, x + w - r1, y + r1, r1, top - r1, DV_AT(w - r1, r1),
                   stride);
        }
    }
    if (bottom > 0) {
        c->rgb(c, x + r3, y + h - bottom, w - r3 - r2, bottom,
               DV_AT(r3, h - bottom), stride);
        if (bottom > r3 && r3 > 0) {
            c->rgb(c, x, y + h - bottom, r3, bottom - r3,
                   DV_AT(0, h - bottom), stride);
        }
        if (bottom > r2 && r2 > 0) {
            c->rgb(c, x + w - r2, y + h - bottom, r2, bottom - r2,
                   DV_AT(w - r2, h - bottom), stride);
        }
    }
    dv_corner_picture(c, x, y, r0, 1, 1, DV_AT(0, 0), stride);
    dv_corner_picture(c, x + w - r1, y, r1, 0, 1, DV_AT(w - r1, 0), stride);
    dv_corner_picture(c, x + w - r2, y + h - r2, r2, 0, 0,
                      DV_AT(w - r2, h - r2), stride);
    dv_corner_picture(c, x, y + h - r3, r3, 1, 0, DV_AT(0, h - r3), stride);
#undef DV_AT
}

#define DV_TAIL_W 7
#define DV_TAIL_H 9

void dv_tail(dv_canvas *c, int x, int y, int side, unsigned long rgb)
{
    int left = side < 0 ? x - DV_TAIL_W : x;
    int px;
    int py;

    if (!dv_seen(c, left, y - DV_TAIL_H, DV_TAIL_W, DV_TAIL_H)) {
        return;
    }
    for (py = 0; py < DV_TAIL_H; ++py) {
        for (px = 0; px < DV_TAIL_W; ++px) {
            /* what a circle standing over the point leaves */
            int a = 255 - dv_cover((double)px, (double)py,
                                   side < 0 ? 0.0 : (double)DV_TAIL_W, 0.5,
                                   7.6);

            dv_put(dv_tile + (py * DV_TAIL_W + px) * 4, rgb, a);
        }
    }
    c->argb(c, left, y - DV_TAIL_H, DV_TAIL_W, DV_TAIL_H, dv_tile,
            DV_TAIL_W * 4);
}

/* ---- Userpics ---- */

static const unsigned long dv_pic_top[8] = {
    0xff845eUL, 0x9ad164UL, 0xfebb5bUL, 0x5caffaUL,
    0xb694f9UL, 0xff8aacUL, 0x5bcbe3UL, 0xfebb5bUL
};
static const unsigned long dv_pic_bottom[8] = {
    0xd45246UL, 0x46ba43UL, 0xf68136UL, 0x408acfUL,
    0x6c61dfUL, 0xd95574UL, 0x359ad4UL, 0xf68136UL
};
static const unsigned long dv_name_rgb[DV_THEMES][8] = {
    {0xc03d33UL, 0x4fad2dUL, 0xce671bUL, 0x168acdUL,
     0x8544d6UL, 0xcd4073UL, 0x2996adUL, 0xce671bUL},
    {0xfb6169UL, 0x85de85UL, 0xf3bc5cUL, 0x65bdf3UL,
     0xb48bf2UL, 0xff5694UL, 0x62d4e3UL, 0xfaa357UL},
    /* these are on the grey and on the blue too, not only in a bubble */
    {0x7a1010UL, 0x094709UL, 0x663000UL, 0x1a3c70UL,
     0x4b1c86UL, 0x7a1242UL, 0x0a4352UL, 0x663000UL},
    {0xffc4c0UL, 0xb8f0b0UL, 0xffd9a0UL, 0xbfe0ffUL,
     0xdcd0ffUL, 0xffc4daUL, 0xb0ecf8UL, 0xffd9a0UL}
};
static const unsigned long dv_role_rgb[DV_THEMES][2] = {
    {0x9b6be0UL, 0x4fae5cUL}, {0x9b6be0UL, 0x4fae5cUL},
    {0x4b1c86UL, 0x094709UL}, {0xdcd0ffUL, 0xb8f0b0UL}
};

static int dv_id_color(int color, unsigned long id_hi, unsigned long id_lo)
{
    /* red, orange, purple, green, cyan, blue, pink: by the id's rest of 7 */
    static const unsigned char order[7] = {0, 7, 4, 1, 6, 3, 5};

    if ((id_hi | id_lo) == 0UL) {
        return (int)((unsigned int)color & 7U);
    }
    return order[((id_hi % 7UL) * 4UL + id_lo % 7UL) % 7UL];
}

unsigned long dv_peer_color(int color, unsigned long id_hi,
                            unsigned long id_lo)
{
    int k = dv_id_color(color, id_hi, id_lo);

    return dv_name_rgb[dv_themed][k];
}

unsigned long dv_role_color(int role)
{
    return dv_role_rgb[dv_themed][role == 1 ? 0 : 1];
}

int dv_name_colors(int is_user, int color, unsigned long id_hi,
                   unsigned long id_lo, unsigned long *rgb)
{
    int basic;
    int dark = dv_themed == DV_NIGHT || dv_themed == DV_BLUE;
    int n = tg_mtproto_name_colors(is_user, id_hi, id_lo, dark, rgb, &basic);

    if (n > 0) {
        return n;
    }
    rgb[0] = basic >= 0 ? dv_peer_color(0, 0UL, (unsigned long)basic)
                        : dv_peer_color(color, id_hi, id_lo);
    return 1;
}

static int dv_mix(unsigned long a, unsigned long b, int shift, int i, int n)
{
    int from = (int)((a >> shift) & 255UL);
    int to = (int)((b >> shift) & 255UL);

    return from + (to - from) * i / (n > 1 ? n - 1 : 1);
}

/* How far a point is from a solid shape's edge, less than nought inside. */
static double dv_slab(double x, double y, double x0, double y0, double x1,
                     double y1, double r)
{
    double dx = fabs(x - (x0 + x1) / 2.0) - (x1 - x0) / 2.0 + r;
    double dy = fabs(y - (y0 + y1) / 2.0) - (y1 - y0) / 2.0 + r;
    double in = dx > dy ? dx : dy;

    if (dx > 0.0 && dy > 0.0) {
        return sqrt(dx * dx + dy * dy) - r;
    }
    return in - r;
}

static void dv_userpic_shape(dv_canvas *c, int x, int y, int size, int color,
                             const char *initials, unsigned long id_hi,
                             unsigned long id_lo, int square)
{
    const unsigned char *rgb = 0;
    double r = (double)size / 2.0;
    int k = dv_id_color(color, id_hi, id_lo);
    int px;
    int py;

    if (size > DV_TILE || !dv_seen(c, x, y, size, size)) {
        return;
    }
    if (c->avatar != 0 && (id_hi | id_lo) != 0UL) {
        rgb = c->avatar(c, id_hi, id_lo, size);
    }
    for (py = 0; py < size; ++py) {
        for (px = 0; px < size; ++px) {
            unsigned char *d = dv_tile + (py * size + px) * 4;

            if (square) {
                double a = 0.5 - dv_slab((double)px + 0.5, (double)py + 0.5,
                                         0.0, 0.0, (double)size,
                                         (double)size, 0.3 * (double)size);

                d[0] = (unsigned char)(a <= 0.0   ? 0.0
                                       : a >= 1.0 ? 255.0
                                                  : a * 255.0);
            } else {
                d[0] = (unsigned char)dv_cover((double)px, (double)py, r, r,
                                               r);
            }
            if (rgb != 0) {
                memcpy(d + 1, rgb + (py * size + px) * 3, 3);
            } else {
                d[1] = (unsigned char)dv_mix(dv_pic_top[k], dv_pic_bottom[k],
                                             16, py, size);
                d[2] = (unsigned char)dv_mix(dv_pic_top[k], dv_pic_bottom[k],
                                             8, py, size);
                d[3] = (unsigned char)dv_mix(dv_pic_top[k], dv_pic_bottom[k],
                                             0, py, size);
            }
        }
    }
    c->argb(c, x, y, size, size, dv_tile, size * 4);
    if (rgb == 0 && initials != 0 && initials[0] != '\0') {
        unsigned long n = (unsigned long)strlen(initials);
        int font = size > 60 ? DV_FONT_TITLE : DV_FONT_BOLD;
        int w = dv_text_width(c, font, initials, n);

        (void)dv_text(c, font, 0xffffffUL, x + (size - w) / 2,
                      y + (size - c->height[font]) / 2 + c->ascent[font],
                      initials, n);
    }
}

void dv_userpic(dv_canvas *c, int x, int y, int size, int color,
                const char *initials, unsigned long id_hi,
                unsigned long id_lo)
{
    dv_userpic_shape(c, x, y, size, color, initials, id_hi, id_lo, 0);
}

void dv_online(dv_canvas *c, int x, int y, int size, unsigned long ground)
{
    int at = size - 12;

    dv_round(c, x + at - 1, y + at - 1, 14, 14, 7, 7, 7, 7, ground, 255);
    dv_round(c, x + at + 1, y + at + 1, 10, 10, 5, 5, 5, 5, 0x4fce5dUL, 255);
}

void dv_userpic_square(dv_canvas *c, int x, int y, int size, int color,
                       const char *initials, unsigned long id_hi,
                       unsigned long id_lo)
{
    dv_userpic_shape(c, x, y, size, color, initials, id_hi, id_lo, 1);
}

/* ---- Icons: strokes with round ends, in tenths of a pixel ---- */

typedef struct dv_icon_def {
    int size;
    int thick;       /* tenths of a pixel */
    const short *seg; /* x0 y0 x1 y1 ...; a radius after -1: a ring at x y */
    int count;       /* of numbers */
} dv_icon_def;

/* A ring is {-1, x, y, r}, a dot {-2, x, y, r}. */
static const short dv_i_search[] = {-1, 80, 80, 55, 121, 121, 165, 165};
static const short dv_i_menu[] = {20, 50, 180, 50, 20, 100, 180, 100,
                                  20, 150, 180, 150};
static const short dv_i_dots[] = {-2, 100, 40, 17, -2, 100, 100, 17,
                                  -2, 100, 160, 17};
static const short dv_i_clip[] = {
    190, 95,  112, 173, 112, 173, 92,  184, 92,  184, 70,  184,
    70,  184, 50,  173, 50,  173, 39,  155, 39,  155, 39,  132,
    39,  132, 50,  113, 50,  113, 128, 35,  128, 35,  146, 29,
    146, 29,  164, 35,  164, 35,  174, 50,  174, 50,  174, 67,
    174, 67,  165, 80,  165, 80,  92,  153, 92,  153, 80,  153,
    80,  153, 73,  143, 73,  143, 77,  131, 77,  131, 137, 71};
static const short dv_i_smile[] = {
    -1,  110, 110, 88,  -2,  80,  85,  12,  -2,  140, 85,  12,
    65,  130, 80,  147, 80,  147, 100, 156, 100, 156, 120, 156,
    120, 156, 140, 147, 140, 147, 155, 130};
static const short dv_i_send[] = {
    30,  30,  210, 110, 210, 110, 30,  190, 30,  190, 48,  125,
    48,  125, 130, 110, 130, 110, 48,  95,  48,  95,  30,  30};
static const short dv_i_mic[] = {
    85,  40,  95,  28,  95,  28,  110, 24,  110, 24,  125, 28,
    125, 28,  135, 40,  135, 40,  135, 105, 135, 105, 125, 118,
    125, 118, 110, 123, 110, 123, 95,  118, 95,  118, 85,  105,
    85,  105, 85,  40,  55,  100, 60,  125, 60,  125, 78,  145,
    78,  145, 110, 153, 110, 153, 142, 145, 142, 145, 160, 125,
    160, 125, 165, 100, 110, 153, 110, 190};
static const short dv_i_check[] = {20, 65, 50, 95, 50, 95, 115, 25};
static const short dv_i_checks[] = {10, 65, 40, 95, 40, 95, 105, 25,
                                    77, 88, 85, 95, 85, 95, 150, 25};
static const short dv_i_pin[] = {
    85,  20,  130, 65,  90,  25,  60,  58,  60,  58,  28,  66,
    28,  66,  84,  122, 84,  122, 92,  90,  92,  90,  125, 60,
    55,  95,  20,  130};
static const short dv_i_mute[] = {
    20,  45,  42,  45,  42,  45,  70,  22,  70,  22,  70,  108,
    70,  108, 42,  85,  42,  85,  20,  85,  20,  85,  20,  45,
    88,  50,  118, 80,  118, 50,  88,  80};
static const short dv_i_down[] = {45, 80, 110, 142, 110, 142, 175, 80};
static const short dv_i_close[] = {50, 50, 150, 150, 150, 50, 50, 150};
static const short dv_i_clock[] = {-1, 70, 65, 48, 70, 38, 70, 65,
                                   70, 65, 90, 65};

#define DV_N(a) ((int)(sizeof(a) / sizeof((a)[0])))
static const short dv_i_chats[] = {
    30,  60,  30,  150, 30,  150, 40,  165, 40,  165, 55,  165,
    55,  165, 55,  200, 55,  200, 95,  165, 95,  165, 175, 165,
    175, 165, 190, 150, 190, 150, 190, 60,  190, 60,  175, 45,
    175, 45,  45,  45,  45,  45,  30,  60,  75,  90,  145, 90,
    75,  120, 120, 120, 225, 95,  235, 110, 235, 110, 235, 185,
    235, 185, 225, 198, 225, 198, 215, 198, 215, 198, 215, 230,
    215, 230, 178, 198, 178, 198, 130, 198};
static const short dv_i_folder[] = {
    30,  60,  42,  48,  42,  48,  100, 48,  100, 48,  125, 75,
    125, 75,  218, 75,  218, 75,  230, 88,  230, 88,  230, 200,
    230, 200, 218, 212, 218, 212, 42,  212, 42,  212, 30,  200,
    30,  200, 30,  60,  30,  108, 230, 108};
static const short dv_i_back[] = {95,  45,  40, 100, 40, 100, 95, 155,
                                  40,  100, 165, 100};
static const short dv_i_person[] = {
    -1,  120, 78,  38,  45,  200, 50,  172, 50,  172, 72,  150,
    72,  150, 100, 141, 100, 141, 140, 141, 140, 141, 168, 150,
    168, 150, 190, 172, 190, 172, 195, 200, 195, 200, 45,  200};
static const short dv_i_bookmark[] = {
    65,  45,  75,  35,  75,  35,  165, 35,  165, 35,  175, 45,
    175, 45,  175, 200, 175, 200, 120, 158, 120, 158, 65,  200,
    65,  200, 65,  45};
static const short dv_i_archive[] = {
    35,  45,  205, 45,  205, 45,  205, 85,  205, 85,  35,  85,
    35,  85,  35,  45,  48,  85,  48,  198, 48,  198, 192, 198,
    192, 198, 192, 85,  95,  120, 145, 120};
static const short dv_i_info[] = {-1,  120, 120, 85,  -2, 120, 82, 10,
                                  120, 112, 120, 162};
static const short dv_i_leave[] = {
    125, 40,  55,  40,  55,  40,  45,  50,  45,  50,  45,  190,
    45,  190, 55,  200, 55,  200, 125, 200, 100, 120, 205, 120,
    165, 80,  205, 120, 205, 120, 165, 160};
static const short dv_i_reply[] = {
    100, 55,  40,  110, 40,  110, 100, 165, 40,  110, 140, 110,
    140, 110, 175, 122, 175, 122, 196, 150, 196, 150, 202, 185};
static const short dv_i_edit[] = {
    50,  190, 60,  150, 60,  150, 160, 50,  160, 50,  175, 50,
    175, 50,  190, 65,  190, 65,  190, 80,  190, 80,  90,  180,
    90,  180, 50,  190, 140, 70,  170, 100};
static const short dv_i_copy[] = {
    90,  85,  185, 85,  185, 85,  195, 95,  195, 95,  195, 190,
    195, 190, 185, 200, 185, 200, 90,  200, 90,  200, 80,  190,
    80,  190, 80,  95,  80,  95,  90,  85,  55,  155, 45,  145,
    45,  145, 45,  55,  45,  55,  55,  45,  55,  45,  145, 45,
    145, 45,  155, 55};
static const short dv_i_forward[] = {
    140, 55,  200, 110, 200, 110, 140, 165, 200, 110, 100, 110,
    100, 110, 65,  122, 65,  122, 44,  150, 44,  150, 38,  185};
static const short dv_i_delete[] = {
    45,  65,  195, 65,  95,  65,  100, 42,  100, 42,  140, 42,
    140, 42,  145, 65,  60,  65,  70,  195, 70,  195, 80,  203,
    80,  203, 160, 203, 160, 203, 170, 195, 170, 195, 180, 65,
    102, 95,  105, 172, 138, 95,  135, 172};
static const short dv_i_hide[] = {
    35,  120, 70,  82,  70,  82,  120, 65,  120, 65,  170, 82,
    170, 82,  205, 120, 205, 120, 170, 158, 170, 158, 120, 175,
    120, 175, 70,  158, 70,  158, 35,  120, -1,  120, 120, 24,
    55,  50,  185, 190};
static const short dv_i_translate[] = {
    35,  65,  135, 65,  85,  45,  85,  65,  115, 65,  95,  110,
    95,  110, 40,  145, 60,  90,  80,  118, 80,  118, 115, 140,
    115, 200, 157, 95,  157, 95,  200, 200, 130, 165, 185, 165};
static const short dv_i_smiles[] = {
    -1,  120, 120, 82,  -2,  92,  98,  11,  -2,  148, 98,  11,
    82,  140, 98,  158, 98,  158, 120, 165, 120, 165, 142, 158,
    142, 158, 158, 140};
static const short dv_i_unpin[] = {
    140, 45,  195, 100, 145, 50,  115, 83,  115, 83,  80,  92,
    80,  92,  148, 160, 148, 160, 157, 125, 157, 125, 190, 95,
    108, 132, 50,  190, 45,  45,  195, 195};
static const short dv_i_column[] = {
    35,  45,  205, 45,  205, 45,  205, 195, 205, 195, 35,  195,
    35,  195, 35,  45,  145, 45,  145, 195, 162, 80,  188, 80,
    162, 108, 188, 108};
static const short dv_i_bell[] = {
    45,  175, 195, 175, 45,  175, 68,  148, 68,  148, 68,  100,
    68,  100, 88,  62,  88,  62,  120, 50,  120, 50,  152, 62,
    152, 62,  172, 100, 172, 100, 172, 148, 172, 148, 195, 175,
    120, 32,  120, 50,  104, 200, 136, 200};
static const short dv_i_photo[] = {
    35,  50,  205, 50,  205, 50,  205, 190, 205, 190, 35,  190,
    35,  190, 35,  50,  40,  170, 90,  115, 90,  115, 130, 160,
    130, 160, 155, 135, 155, 135, 200, 175, -2,  155, 90,  13};
static const short dv_i_video[] = {
    30,  65,  150, 65,  150, 65,  150, 175, 150, 175, 30,  175,
    30,  175, 30,  65,  150, 108, 210, 75,  210, 75,  210, 165,
    210, 165, 150, 132};
static const short dv_i_file[] = {
    60,  35,  145, 35,  145, 35,  185, 75,  185, 75,  185, 205,
    185, 205, 60,  205, 60,  205, 60,  35,  142, 35,  142, 78,
    142, 78,  185, 78,  88,  120, 157, 120, 88,  155, 157, 155};
static const short dv_i_link[] = {
    105, 80,  135, 50,  135, 50,  165, 45,  165, 45,  190, 65,
    190, 65,  195, 95,  195, 95,  155, 138, 155, 138, 125, 142,
    135, 160, 105, 190, 105, 190, 75,  195, 75,  195, 50,  175,
    50,  175, 45,  145, 45,  145, 85,  102, 85,  102, 115, 98};
static const short dv_i_music[] = {
    95,  175, 95,  55,  95,  55,  185, 38,  185, 38,  185, 158,
    95,  88,  185, 70,  -1,  72,  175, 23,  -1,  162, 158, 23};
static const short dv_i_gif[] = {
    30,  60,  210, 60,  210, 60,  210, 180, 210, 180, 30,  180,
    30,  180, 30,  60,  95,  102, 78,  95,  78,  95,  62,  105,
    62,  105, 62,  135, 62,  135, 78,  146, 78,  146, 97,  138,
    97,  138, 97,  122, 97,  122, 82,  122, 122, 95,  122, 146,
    150, 146, 150, 95,  150, 95,  182, 95,  150, 120, 175, 120};
static const short dv_i_people[] = {
    -1,  92,  82,  33,  25,  190, 32,  160, 32,  160, 62,  142,
    62,  142, 122, 142, 122, 142, 152, 160, 152, 160, 159, 190,
    159, 190, 25,  190, 148, 50,  172, 58,  172, 58,  180, 82,
    180, 82,  172, 106, 172, 106, 148, 114, 172, 142, 202, 155,
    202, 155, 215, 190, 215, 190, 188, 190};
static const short dv_i_block[] = {-1, 120, 120, 82, 65, 65, 175, 175};
static const short dv_i_play[] = {
    88,  68,  88,  172, 88,  172, 176, 120, 176, 120, 88,  68,
    104, 96,  104, 144, 104, 144, 146, 120, 146, 120, 104, 96,
    112, 120, 130, 120};
static const short dv_i_pause[] = {90, 78, 90, 162, 150, 78, 150, 162};
static const short dv_i_save[] = {120, 62,  120, 172, 74,  128, 120, 173,
                                  120, 173, 166, 128};
static const short dv_i_left[] = {145, 65, 90, 120, 90, 120, 145, 175};
static const short dv_i_right[] = {95, 65, 150, 120, 150, 120, 95, 175};
static const short dv_i_eye[] = {
    17, 85, 45, 55, 45, 55, 85, 42, 85, 42, 125, 55,
    125, 55, 153, 85, 153, 85, 125, 115, 125, 115, 85, 128,
    85, 128, 45, 115, 45, 115, 17, 85, -2, 85, 85, 22};
static const short dv_i_comments[] = {
    60,  45,  180, 45,  180, 45,  205, 70,  205, 70,  205, 140,
    205, 140, 180, 165, 180, 165, 120, 165, 120, 165, 75,  203,
    75,  203, 75,  165, 75,  165, 60,  165, 60,  165, 35,  140,
    35,  140, 35,  70,  35,  70,  60,  45};
static const short dv_i_gear[] = {
    -1, 120, 120, 32,
    101, 55, 105, 33, 105, 33, 135, 33, 135, 33, 139, 55,
    139, 55, 152, 60, 152, 60, 171, 48, 171, 48, 192, 69,
    192, 69, 180, 88, 180, 88, 185, 101, 185, 101, 207, 105,
    207, 105, 207, 135, 207, 135, 185, 139, 185, 139, 180, 152,
    180, 152, 192, 171, 192, 171, 171, 192, 171, 192, 152, 180,
    152, 180, 139, 185, 139, 185, 135, 207, 135, 207, 105, 207,
    105, 207, 101, 185, 101, 185, 88, 180, 88, 180, 69, 192,
    69, 192, 48, 171, 48, 171, 60, 152, 60, 152, 55, 139,
    55, 139, 33, 135, 33, 135, 33, 105, 33, 105, 55, 101,
    55, 101, 60, 88, 60, 88, 48, 69, 48, 69, 69, 48,
    69, 48, 88, 60, 88, 60, 101, 55};

#define DV_I_SPEAKER                                                       \
    45, 95, 75, 95, 45, 95, 45, 145, 45, 145, 75, 145, 75, 95, 112, 62,    \
    75, 145, 112, 178, 112, 62, 112, 178
static const short dv_i_sound[] = {
    DV_I_SPEAKER, 140, 95, 150, 120, 150, 120, 140, 145,
    162, 72, 182, 120, 182, 120, 162, 168};
static const short dv_i_silent[] = {DV_I_SPEAKER, 145, 98, 189, 142,
                                    189, 98, 145, 142};

static const short dv_i_moon[] = {
    192, 140, 182, 166, 182, 166, 162, 187, 162, 187, 137, 199,
    137, 199, 109, 202, 109, 202, 82,  194, 82,  194, 59,  177,
    59,  177, 44,  154, 44,  154, 38,  126, 38,  126, 42,  98,
    42,  98,  56,  74,  56,  74,  78,  56,  78,  56,  105, 47,
    105, 47,  91,  67,  91,  67,  86,  91,  86,  91,  90,  115,
    90,  115, 103, 136, 103, 136, 123, 150, 123, 150, 147, 156,
    147, 156, 171, 152, 171, 152, 192, 140};

static const short dv_i_heart[] = {
    120, 196, 60,  139, 60,  139, 42,  114, 42,  114, 39,  88,
    39,  88,  50,  66,  50,  66,  72,  55,  72,  55,  97,  60,
    97,  60,  120, 83,  120, 83,  143, 60,  143, 60,  168, 55,
    168, 55,  190, 66,  190, 66,  201, 88,  201, 88,  198, 114,
    198, 114, 180, 139, 180, 139, 120, 196};

static const short dv_i_book[] = {
    120, 72,  98,  58,  98,  58,  70,  53,  70,  53,  38,  53,
    38,  53,  38,  180, 38,  180, 72,  180, 72,  180, 100, 185,
    100, 185, 120, 198, 120, 198, 140, 185, 140, 185, 168, 180,
    168, 180, 202, 180, 202, 180, 202, 53,  202, 53,  170, 53,
    170, 53,  142, 58,  142, 58,  120, 72,  120, 72,  120, 198};

static const short dv_i_calendar[] = {
    50,  55,  190, 55,  190, 55,  202, 67,  202, 67,  202, 188,
    202, 188, 190, 200, 190, 200, 50,  200, 50,  200, 38,  188,
    38,  188, 38,  67,  38,  67,  50,  55,  38,  98,  202, 98,
    80,  35,  80,  68,  160, 35,  160, 68,  -2,  85,  132, 11,
    -2,  120, 132, 11,  -2,  155, 132, 11,  -2,  85,  166, 11,
    -2,  120, 166, 11};
static const short dv_i_later[] = {-1,  120, 120, 85,  120, 72, 120, 122,
                                   120, 122, 155, 142};
static const short dv_i_select[] = {-1,  120, 120, 85,  84, 122, 110, 148,
                                    110, 148, 158, 98};

static const short dv_i_named[] = {
    -1,  110, 110, 34,  146, 76,  146, 128, 146, 128, 154, 142,
    154, 142, 168, 144, 168, 144, 182, 132, 182, 132, 186, 110,
    186, 110, 178, 76,  178, 76,  154, 48,  154, 48,  122, 34,
    122, 34,  92,  36,  92,  36,  60,  54,  60,  54,  40,  84,
    40,  84,  36,  120, 36,  120, 48,  152, 48,  152, 74,  176,
    74,  176, 108, 186, 108, 186, 142, 180};

static const short dv_i_channel[] = {
    45,  100, 45,  140, 45,  100, 90,  100, 90,  100, 185, 55,
    185, 55,  185, 185, 185, 185, 90,  140, 90,  140, 45,  140,
    75,  140, 90,  195, 90,  195, 115, 195, 115, 195, 106, 150};
static const short dv_i_poll[] = {60,  190, 60, 115, 120, 190,
                                  120, 50,  180, 190, 180, 85};
static const short dv_i_place[] = {
    -1,  120, 95,  22, 120, 208, 62,  122, 62,  122, 58,  85,
    58,  85,  82,  47, 82,  47,  120, 34,  120, 34,  158, 47,
    158, 47,  182, 85, 182, 85,  178, 122, 178, 122, 120, 208};
static const short dv_i_dice[] = {
    45, 45, 195, 45, 195, 45, 195, 195, 195, 195, 45, 195, 45, 195, 45, 45,
    -1, 85, 85, 4, -1, 155, 155, 4, -1, 120, 120, 4, -1, 155, 85, 4,
    -1, 85, 155, 4};

static const short dv_i_lock[] = {
    60, 110, 180, 110,  180, 110, 180, 200,  180, 200, 60, 200,
    60, 200, 60, 110,   85, 110, 85, 75,     155, 110, 155, 75,
    85, 75, 100, 48,    100, 48, 140, 48,    140, 48, 155, 75,
    120, 145, 120, 165};
static const short dv_i_devices[] = {
    40, 50, 170, 50,    40, 50, 40, 150,     40, 150, 115, 150,
    170, 50, 170, 75,   75, 190, 115, 190,   95, 150, 95, 190,
    145, 100, 205, 100, 205, 100, 205, 195,  205, 195, 145, 195,
    145, 195, 145, 100};

static const short dv_i_sliders[] = {32,  80,  178, 80,  -1, 207, 80,  27,
                                     -1,  53,  190, 27,  82, 190, 228, 190};

static const short dv_i_phone[] = {
    50, 38, 84, 34, 84, 34, 102, 78, 102, 78, 82, 98, 82, 98, 106, 134, 106,
    134, 142, 158, 142, 158, 162, 138, 162, 138, 206, 156, 206, 156, 202, 190,
    202, 190, 182, 206, 182, 206, 140, 196, 140, 196, 88, 162, 88, 162, 52,
    116, 52, 116, 34, 70, 34, 70, 36, 52, 36, 52, 50, 38};
static const short dv_i_shield[] = {
    120, 28, 190, 54, 190, 54, 190, 118, 190, 118, 166, 170, 166, 170, 120,
    210, 120, 210, 74, 170, 74, 170, 50, 118, 50, 118, 50, 54, 50, 54, 120,
    28, 88, 118, 112, 142, 112, 142, 154, 94};

static const short dv_i_seal_tick[] = {50, 83, 71, 104, 71, 104, 111, 61};

static const short dv_i_turn[] = { /* most of a circle, to the left */
    62,  74,  84,  56,  84,  56,  112, 48,  112, 48,  140, 52,  140, 52,
    166, 68,  166, 68,  182, 92,  182, 92,  186, 120, 186, 120, 178, 148,
    178, 148, 160, 170, 160, 170, 134, 184, 134, 184, 106, 185, 106, 185,
    80,  174, 80,  174, 60,  154, 60,  154, 51,  128, 58,  42,  58,  78,
    58,  78,  94,  78};
static const short dv_i_skip[] = { /* on to the next one */
    76,  78,  76,  162, 76,  162, 142, 120, 142, 120, 76,  78,
    90,  102, 90,  138, 90,  138, 118, 120, 118, 120, 90,  102,
    162, 76,  162, 164};
static const short dv_i_skip_back[] = {
    164, 78,  164, 162, 164, 162, 98,  120, 98,  120, 164, 78,
    150, 102, 150, 138, 150, 138, 122, 120, 122, 120, 150, 102,
    78,  76,  78,  164};
static const short dv_i_repeat[] = {
    60, 116, 60, 88, 60, 88, 74, 74, 74, 74, 178, 74, 178, 74, 154, 50,
    178, 74, 154, 98, 180, 124, 180, 152, 180, 152, 166, 166, 166, 166,
    62, 166, 62, 166, 86, 142, 62, 166, 86, 190};
static const short dv_i_shuffle[] = {
    48, 80, 84, 80, 84, 80, 146, 160, 146, 160, 190, 160, 190, 160, 170,
    140, 190, 160, 170, 180, 48, 160, 84, 160, 84, 160, 104, 134, 126, 106,
    146, 80, 146, 80, 190, 80, 190, 80, 170, 60, 190, 80, 170, 100};
static const dv_icon_def dv_icons[] = {
    {18, 17, dv_i_search, DV_N(dv_i_search)},
    {20, 17, dv_i_menu, DV_N(dv_i_menu)},
    {20, 10, dv_i_dots, DV_N(dv_i_dots)},
    {22, 17, dv_i_clip, DV_N(dv_i_clip)},
    {22, 17, dv_i_smile, DV_N(dv_i_smile)},
    {24, 40, dv_i_send, DV_N(dv_i_send)},
    {22, 18, dv_i_mic, DV_N(dv_i_mic)},
    {13, 14, dv_i_check, DV_N(dv_i_check)},
    {17, 14, dv_i_checks, DV_N(dv_i_checks)},
    {15, 15, dv_i_pin, DV_N(dv_i_pin)},
    {14, 13, dv_i_mute, DV_N(dv_i_mute)},
    {22, 20, dv_i_down, DV_N(dv_i_down)},
    {20, 17, dv_i_close, DV_N(dv_i_close)},
    {14, 13, dv_i_clock, DV_N(dv_i_clock)},
    {26, 19, dv_i_chats, DV_N(dv_i_chats)},
    {26, 19, dv_i_folder, DV_N(dv_i_folder)},
    {20, 17, dv_i_back, DV_N(dv_i_back)},
    {24, 17, dv_i_person, DV_N(dv_i_person)},
    {24, 17, dv_i_bookmark, DV_N(dv_i_bookmark)},
    {24, 17, dv_i_archive, DV_N(dv_i_archive)},
    {24, 17, dv_i_info, DV_N(dv_i_info)},
    {24, 17, dv_i_leave, DV_N(dv_i_leave)},
    {24, 17, dv_i_reply, DV_N(dv_i_reply)},
    {24, 17, dv_i_edit, DV_N(dv_i_edit)},
    {24, 17, dv_i_copy, DV_N(dv_i_copy)},
    {24, 17, dv_i_forward, DV_N(dv_i_forward)},
    {24, 17, dv_i_delete, DV_N(dv_i_delete)},
    {24, 17, dv_i_hide, DV_N(dv_i_hide)},
    {24, 17, dv_i_translate, DV_N(dv_i_translate)},
    {24, 17, dv_i_smiles, DV_N(dv_i_smiles)},
    {24, 17, dv_i_unpin, DV_N(dv_i_unpin)},
    {24, 17, dv_i_column, DV_N(dv_i_column)},
    {24, 17, dv_i_bell, DV_N(dv_i_bell)},
    {24, 17, dv_i_photo, DV_N(dv_i_photo)},
    {24, 17, dv_i_video, DV_N(dv_i_video)},
    {24, 17, dv_i_file, DV_N(dv_i_file)},
    {24, 17, dv_i_link, DV_N(dv_i_link)},
    {24, 17, dv_i_music, DV_N(dv_i_music)},
    {24, 17, dv_i_gif, DV_N(dv_i_gif)},
    {24, 17, dv_i_people, DV_N(dv_i_people)},
    {24, 17, dv_i_block, DV_N(dv_i_block)},
    {24, 26, dv_i_play, DV_N(dv_i_play)},
    {24, 22, dv_i_save, DV_N(dv_i_save)},
    {24, 24, dv_i_left, DV_N(dv_i_left)},
    {24, 24, dv_i_right, DV_N(dv_i_right)},
    {17, 14, dv_i_eye, DV_N(dv_i_eye)},
    {22, 18, dv_i_comments, DV_N(dv_i_comments)},
    {24, 17, dv_i_gear, DV_N(dv_i_gear)},
    {24, 40, dv_i_pause, DV_N(dv_i_pause)},
    {24, 17, dv_i_sound, DV_N(dv_i_sound)},
    {24, 17, dv_i_silent, DV_N(dv_i_silent)},
    {24, 17, dv_i_moon, DV_N(dv_i_moon)},
    {24, 17, dv_i_calendar, DV_N(dv_i_calendar)},
    {24, 17, dv_i_later, DV_N(dv_i_later)},
    {24, 17, dv_i_select, DV_N(dv_i_select)},
    {22, 17, dv_i_named, DV_N(dv_i_named)},
    {24, 17, dv_i_channel, DV_N(dv_i_channel)},
    {24, 20, dv_i_poll, DV_N(dv_i_poll)},
    {24, 17, dv_i_place, DV_N(dv_i_place)},
    {24, 17, dv_i_dice, DV_N(dv_i_dice)},
    {24, 17, dv_i_lock, DV_N(dv_i_lock)},
    {24, 17, dv_i_devices, DV_N(dv_i_devices)},
    {26, 19, dv_i_sliders, DV_N(dv_i_sliders)},
    {30, 0, 0, 0}, /* the two solid ones: dv_solid() */
    {26, 0, 0, 0},
    {24, 17, dv_i_phone, DV_N(dv_i_phone)},
    {24, 17, dv_i_shield, DV_N(dv_i_shield)},
    {16, 0, 0, 0}, /* solid again */
    {16, 0, 0, 0},
    {16, 0, 0, 0},
    {16, 0, 0, 0},
    {15, 0, 0, 0},
    {16, 0, 0, 0},
    {16, 16, dv_i_seal_tick, DV_N(dv_i_seal_tick)},
    {16, 0, 0, 0},
    {24, 17, dv_i_heart, DV_N(dv_i_heart)},
    {24, 17, dv_i_book, DV_N(dv_i_book)},
    {24, 17, dv_i_turn, DV_N(dv_i_turn)},
    {24, 20, dv_i_skip, DV_N(dv_i_skip)},
    {24, 20, dv_i_skip_back, DV_N(dv_i_skip_back)},
    {24, 17, dv_i_repeat, DV_N(dv_i_repeat)},
    {24, 17, dv_i_shuffle, DV_N(dv_i_shuffle)},
    {26, 0, 0, 0} /* solid */
};

int dv_icon_size(int icon)
{
    return dv_icons[icon].size;
}

static double dv_segment(double px, double py, double x0, double y0,
                         double x1, double y1)
{
    double dx = x1 - x0;
    double dy = y1 - y0;
    double len = dx * dx + dy * dy;
    double t = len > 0.0 ? ((px - x0) * dx + (py - y0) * dy) / len : 0.0;

    if (t < 0.0) {
        t = 0.0;
    } else if (t > 1.0) {
        t = 1.0;
    }
    dx = px - (x0 + dx * t);
    dy = py - (y0 + dy * t);
    return sqrt(dx * dx + dy * dy);
}

/* A speech bubble 20 by 19, its tail at the foot, at the left. */
static double dv_bubble(double x, double y)
{
    double ex = (x - 10.1) / 10.1;
    double ey = (y - 9.5) / 9.5;
    double m = (sqrt(ex * ex + ey * ey) - 1.0) * 9.5;
    double t;

    /* the tail: below the bubble's middle, above its foot, and right of a
       side that bends in on its way down to the tip */
    ex = x + 2.2;
    ey = y - 14.6;
    t = 5.2 - sqrt(ex * ex + ey * ey);
    if (y - 20.0 > t) {
        t = y - 20.0;
    }
    if (13.5 - y > t) {
        t = 13.5 - y;
    }
    if (x - 9.0 > t) {
        t = x - 9.0;
    }
    if (0.7 - x > t) {
        t = 0.7 - x;
    }
    return t < m ? t : m;
}

static double dv_disc(double x, double y, double cx, double cy, double r)
{
    return sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) - r;
}

static double dv_least(double a, double b)
{
    return a < b ? a : b;
}

static double dv_most(double a, double b)
{
    return a > b ? a : b;
}

static double dv_solid(int icon, double x, double y);

/* The small ones of the chat list, on 16 by 16 (the pin on 15). */
static double dv_solid_small(int icon, double x, double y)
{
    double m;
    double n;

    if (icon == DV_ICON_IS_GROUP) {
        m = dv_least(dv_disc(x, y, 6.0, 5.3, 2.7),
                     dv_most(dv_slab(x, y, 0.9, 9.0, 11.1, 17.0, 4.0),
                             y - 13.4));
        n = dv_least(dv_disc(x, y, 11.4, 5.9, 2.1),
                     dv_most(dv_slab(x, y, 8.0, 9.3, 15.2, 17.0, 3.4),
                             y - 13.4));
        return dv_least(m, dv_most(n, 1.2 - m));
    }
    if (icon == DV_ICON_IS_FORUM) {
        return dv_solid(DV_ICON_CHATS_FULL, x * 1.875, y * 1.875 - 2.0) /
               1.875;
    }
    if (icon == DV_ICON_IS_CHANNEL) {
        m = (fabs(y - 7.2) - (1.9 + 0.42 * (x - 5.0))) / 1.085; /* the horn */
        m = dv_most(dv_most(m, x - 12.6), 4.6 - x);
        m = dv_least(m, dv_slab(x, y, 1.2, 4.9, 7.0, 9.5, 1.9));
        m = dv_least(m, dv_slab(x, y, 3.6, 8.0, 6.6, 13.8, 1.3));
        return dv_least(m, dv_slab(x, y, 13.6, 5.3, 15.0, 9.1, 0.7));
    }
    if (icon == DV_ICON_IS_BOT) {
        m = dv_slab(x, y, 2.4, 5.0, 13.6, 13.2, 2.9);
        m = dv_most(m, 1.35 - dv_disc(x, y, 5.8, 8.8, 0.0));
        m = dv_most(m, 1.35 - dv_disc(x, y, 10.2, 8.8, 0.0));
        m = dv_least(m, dv_segment(x, y, 8.0, 3.0, 8.0, 6.0) - 0.7);
        m = dv_least(m, dv_disc(x, y, 8.0, 2.6, 1.2));
        m = dv_least(m, dv_slab(x, y, 0.5, 7.4, 1.7, 10.8, 0.6));
        return dv_least(m, dv_slab(x, y, 14.3, 7.4, 15.5, 10.8, 0.6));
    }
    if (icon == DV_ICON_SEAL) {
        n = atan2(y - 8.0, x - 8.0);
        return dv_disc(x, y, 8.0, 8.0, 6.7 + 0.6 * cos(8.0 * n));
    }
    if (icon == DV_ICON_STAR) {
        /* the side from a point to the notch beside it, ten times */
        double tip = 5.8;
        double in = 3.0;
        double turn = 0.6283185307179586; /* 36 degrees */
        double r = dv_disc(x, y, 8.0, 8.4, 0.0);

        n = fabs(atan2(x - 8.0, 8.4 - y));
        n = fabs(n - 2.0 * turn * floor(n / (2.0 * turn) + 0.5));
        x = r * cos(n);
        y = r * sin(n);
        m = dv_segment(x, y, tip, 0.0, in * cos(turn), in * sin(turn));
        n = (in * cos(turn) - tip) * y - in * sin(turn) * (x - tip);
        return (n > 0.0 ? -m : m) - 1.1; /* round points */
    }
    /* the pin, its point down at the left */
    m = ((x - 7.9) + (y - 7.1)) * 0.70711;
    n = ((y - 7.1) - (x - 7.9)) * 0.70711;
    x = m;
    y = n;
    m = dv_slab(x, y, -3.2, -6.3, 3.2, -4.3, 0.9);
    m = dv_least(m, dv_slab(x, y, -2.2, -5.0, 2.2, 0.0, 0.3));
    m = dv_least(m, dv_slab(x, y, -4.3, -1.0, 4.3, 1.3, 1.1));
    return dv_least(m, dv_segment(x, y, 0.0, 1.0, 0.0, 6.4) - 0.65);
}

static double dv_solid(int icon, double x, double y)
{
    double m;
    double n;

    if (icon == DV_ICON_ARCHIVE_FULL) { /* a box, its lid and its handle */
        m = dv_slab(x, y, 3.6, 11.4, 22.4, 22.4, 2.2);
        m = dv_most(m, -dv_slab(x, y, 9.4, 14.0, 16.6, 16.4, 1.2));
        return dv_least(m, dv_slab(x, y, 2.0, 4.6, 24.0, 10.0, 1.6));
    }
    if (icon >= DV_ICON_IS_GROUP) {
        return dv_solid_small(icon, x, y);
    }

    if (icon == DV_ICON_FOLDER_FULL) {
        m = dv_slab(x, y, 2.0, 7.7, 24.0, 22.0, 2.4);
        n = dv_slab(x, y, 2.0, 4.8, 12.2, 16.0, 2.4);
        m = n < m ? n : m;
        /* the slope from the tab down to the folder */
        n = dv_segment(x, y, 9.8, 7.2, 12.4, 9.9) - 2.4;
        return n < m ? n : m;
    }
    /* two bubbles, the one behind kept off the one in front */
    m = dv_bubble(x - 1.0, y - 2.0);
    n = dv_bubble(29.0 - x, y - 4.2);
    if (2.0 - m > n) {
        n = 2.0 - m;
    }
    return m < n ? m : n;
}

void dv_icon(dv_canvas *c, int icon, int x, int y, unsigned long rgb)
{
    /* each icon's shape, worked out once: the list draws them by the dozen */
    static unsigned char *kept[DV_N(dv_icons)];
    const dv_icon_def *d;
    unsigned char *shape;
    int px;
    int py;
    int k;

    if (icon < 0 || icon >= DV_N(dv_icons)) {
        return;
    }
    d = &dv_icons[icon];
    if (!dv_seen(c, x, y, d->size, d->size)) {
        return;
    }
    shape = kept[icon];
    if (shape == 0) {
        shape = (unsigned char *)malloc((size_t)(d->size * d->size));
        if (shape == 0) {
            return;
        }
        for (py = 0; py < d->size; ++py) {
            for (px = 0; px < d->size; ++px) {
                double best = 1000.0;
                double fx = (double)px + 0.5;
                double fy = (double)py + 0.5;
                double a;

                for (k = 0; k + 3 < d->count; k += 4) {
                    const short *s = d->seg + k;
                    double m;

                    if (s[0] < 0) {
                        double ex = fx - (double)s[1] / 10.0;
                        double ey = fy - (double)s[2] / 10.0;

                        m = sqrt(ex * ex + ey * ey) - (double)s[3] / 10.0;
                        if (s[0] == -1 && m < 0.0) {
                            m = -m;
                        } else if (s[0] == -2) {
                            m += (double)d->thick / 20.0;
                        }
                    } else {
                        m = dv_segment(fx, fy, (double)s[0] / 10.0,
                                       (double)s[1] / 10.0,
                                       (double)s[2] / 10.0,
                                       (double)s[3] / 10.0);
                    }
                    if (m < best) {
                        best = m;
                    }
                }
                if (d->seg == 0) {
                    best = dv_solid(icon, fx, fy);
                }
                a = (double)d->thick / 20.0 + 0.5 - best;
                a = a < 0.0 ? 0.0 : a > 1.0 ? 1.0 : a;
                shape[py * d->size + px] = (unsigned char)(a * 255.0);
            }
        }
        kept[icon] = shape;
    }
    for (k = 0; k < d->size * d->size; ++k) {
        dv_put(dv_tile + k * 4, rgb, shape[k]);
    }
    c->argb(c, x, y, d->size, d->size, dv_tile, d->size * 4);
}

#define DV_ARC_THICK 3.0
#define DV_ARC_LEAST 4 /* percent: there is always something to see */

void dv_arc(dv_canvas *c, int x, int y, int size, int percent,
            unsigned long rgb)
{
    double mid = (double)size / 2.0;
    double r = mid - 4.5;
    double end;
    double ex;
    double ey;
    int px;
    int py;

    if (size > DV_TILE || size < 16 || !dv_seen(c, x, y, size, size)) {
        return;
    }
    percent = percent < DV_ARC_LEAST ? DV_ARC_LEAST
              : percent > 100        ? 100
                                     : percent;
    end = 6.283185307179586 * (double)percent / 100.0;
    ex = mid + r * sin(end);
    ey = mid - r * cos(end);
    for (py = 0; py < size; ++py) {
        for (px = 0; px < size; ++px) {
            double fx = (double)px + 0.5 - mid;
            double fy = (double)py + 0.5 - mid;
            double m = sqrt(fx * fx + fy * fy) - r;

            m = m < 0.0 ? -m : m;
            if (m < DV_ARC_THICK / 2.0 + 0.5 && percent < 100) {
                /* clockwise from the top, up to the end? */
                double by = fx * (ey - mid) - fy * (ex - mid);
                int in = percent <= 50 ? fx >= 0.0 && by >= 0.0
                                       : fx >= 0.0 || by >= 0.0;

                if (!in) { /* past it: as far as its round ends */
                    double tx = fx + mid - ex;
                    double ty = fy + mid - ey;
                    double head = sqrt(tx * tx + ty * ty);
                    double tail = sqrt(fx * fx + (fy + r) * (fy + r));

                    m = head < tail ? head : tail;
                }
            }
            m = DV_ARC_THICK / 2.0 + 0.5 - m;
            m = m < 0.0 ? 0.0 : m > 1.0 ? 1.0 : m;
            dv_put(dv_tile + (py * size + px) * 4, rgb, (int)(m * 255.0));
        }
    }
    c->argb(c, x, y, size, size, dv_tile, size * 4);
}

/* ---- Text ---- */

/* An emoji in the line whose words have the colour rgb. 0 = there is no
   picture of it, or not yet. */
static int dv_emoji_inline(dv_canvas *c, unsigned long index, int x, int y,
                            int size, unsigned long rgb)
{
    static unsigned char tile[4 * DV_EMOJI_LARGEST * DV_EMOJI_LARGEST];
    const unsigned char *argb = 0;
    int inked = 0;
    int own = 0;

    if (!dv_seen(c, x, y, size, size)) {
        return 1;
    }
    if (emojis_tone(index) != 0) {
        argb = emojis_toned_picture(emojis_place(index), emojis_tone(index),
                                    size);
    } else if (index >= TG_GUI_OWN_BASE && c->own != 0) {
        argb = c->own(c, (int)(index - TG_GUI_OWN_BASE), size, &inked);
        if (argb != 0 && inked && size <= DV_EMOJI_LARGEST) {
            int k;

            for (k = 0; k < 4 * size * size; k += 4) {
                tile[k] = argb[k];
                tile[k + 1] = (unsigned char)(rgb >> 16);
                tile[k + 2] = (unsigned char)(rgb >> 8);
                tile[k + 3] = (unsigned char)rgb;
            }
            argb = tile;
        }
        own = argb != 0;
    }
    if (argb == 0) {
        argb = emojis_picture(emojis_place(index), size);
    }
    if (argb != 0) {
        c->argb(c, x, y, size, size, argb, size * 4);
    }
    if (own && c->spot != 0) {
        unsigned long hi;
        unsigned long lo;

        if (tg_mtproto_own_emoji((int)(index - TG_GUI_OWN_BASE), &hi, &lo) !=
            0) {
            c->spot(c, 1, hi, lo, x, y, size, size, inked ? (long)rgb : -1L);
        }
    }
    return argb != 0;
}

void dv_emoji_nth(dv_canvas *c, unsigned long index, int x, int y, int size)
{
    (void)dv_emoji_inline(c, index, x, y, size, DV_C_ACTIVE);
}

#define DV_MARK_GAP 3

int dv_role_paint(dv_canvas *c, const char *text, int role, unsigned long rgb,
                  int right, int y, int most, int draw)
{
    int pad = role != 0 ? 7 : 0;
    int h = c->height[DV_FONT_TEXT] + 2;
    int w;

    if (text[0] == '\0' || most <= 2 * pad) {
        return 0;
    }
    w = dv_text_width(c, DV_FONT_TEXT, text, (unsigned long)strlen(text));
    w = w > most - 2 * pad ? most - 2 * pad : w;
    if (draw) {
        if (role != 0) {
            rgb = dv_role_color(role);
            dv_round(c, right - w - 2 * pad, y - 1, w + 2 * pad, h, h / 2,
                     h / 2, h / 2, h / 2, rgb, 48);
        }
        (void)dv_text_cut(c, DV_FONT_TEXT, rgb, right - pad - w,
                          y + c->ascent[DV_FONT_TEXT], text, w);
    }
    return w + 2 * pad + 6;
}

int dv_marks_paint(dv_canvas *c, const dv_marks *m, int x, int middle,
                   int draw)
{
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    int is = tg_gui_session_name_mark(m->is_user, m->id_hi, m->id_lo, &hi,
                                      &lo);
    int seal = m->verified && (m->both || is != TG_GUI_NAME_EMOJI);
    int star = dv_icon_size(DV_ICON_STAR);
    int w = 0;

    if (is == TG_GUI_NAME_EMOJI) {
        int at = x + DV_MARK_GAP;

        if (draw && dv_seen(c, at, middle - DV_EMOJI_SIZE / 2, DV_EMOJI_SIZE,
                            DV_EMOJI_SIZE)) {
            /* a place among the custom ones only for one that is seen */
            int slot = tg_mtproto_own_emoji_slot(hi, lo, "", 0UL);

            if ((slot < 0 ||
                 !dv_emoji_inline(c, TG_GUI_OWN_BASE + (unsigned long)slot,
                                  at, middle - DV_EMOJI_SIZE / 2,
                                  DV_EMOJI_SIZE, m->rgb)) &&
                m->is_user) { /* the star until it is here */
                dv_icon(c, DV_ICON_STAR, at + (DV_EMOJI_SIZE - star) / 2,
                        middle - star / 2, m->rgb);
            }
        }
        w = DV_MARK_GAP + DV_EMOJI_SIZE;
    } else if (is == TG_GUI_NAME_STAR && !seal) {
        if (draw) {
            dv_icon(c, DV_ICON_STAR, x + DV_MARK_GAP, middle - star / 2,
                    m->rgb);
        }
        w = DV_MARK_GAP + star;
    }
    if (seal) {
        if (draw) {
            dv_seal(c, x + w + DV_MARK_GAP, middle, m->seal, m->tick);
        }
        w += DV_MARK_GAP + dv_icon_size(DV_ICON_SEAL);
    }
    return w;
}

void dv_emoji_at(dv_canvas *c, unsigned long codepoint, int x, int y,
                 int size)
{
    int place = emojis_place_cp(codepoint);

    if (place >= 0) {
        dv_emoji_nth(c, emojis_index(place), x, y, size);
    }
}

/* Measures text[0..len), and draws it when `draw` is set. */
static int dv_run(dv_canvas *c, int font, unsigned long rgb, int x,
                  int baseline, const char *text, unsigned long len, int draw)
{
    unsigned long i = 0UL;
    unsigned long from = 0UL;
    unsigned long index;
    int at = x;

    for (;;) {
        int pair = i < len && tg_gui_emoji_pair_at(text, len, i, &index);

        if (i >= len || pair) {
            if (i > from) {
                if (draw) {
                    c->text(c, font, rgb, at, baseline, text + from,
                            i - from);
                }
                at += c->width(c, font, text + from, i - from);
            }
            if (i >= len) {
                break;
            }
            if (draw) {
                (void)dv_emoji_inline(
                    c, index, at + (DV_EMOJI_W - DV_EMOJI_SIZE) / 2,
                    baseline - DV_EMOJI_UP, DV_EMOJI_SIZE, rgb);
            }
            at += DV_EMOJI_W;
            i += 2UL;
            from = i;
            continue;
        }
        ++i;
    }
    return at - x;
}

int dv_text_width(dv_canvas *c, int font, const char *text,
                  unsigned long len)
{
    return dv_run(c, font, 0UL, 0, 0, text, len, 0);
}

int dv_text(dv_canvas *c, int font, unsigned long rgb, int x, int baseline,
            const char *text, unsigned long len)
{
    if (baseline - c->ascent[font] >= c->clip_y + c->clip_h ||
        baseline + c->height[font] <= c->clip_y) {
        return dv_run(c, font, rgb, x, baseline, text, len, 0);
    }
    return dv_run(c, font, rgb, x, baseline, text, len, 1);
}

int dv_text_cut(dv_canvas *c, int font, unsigned long rgb, int x,
                int baseline, const char *text, int max)
{
    unsigned long len = (unsigned long)strlen(text);
    unsigned long lo = 0UL;
    unsigned long hi;
    int dots;
    int w;

    if (max <= 0) {
        return 0;
    }
    if (dv_text_width(c, font, text, len) <= max) {
        return dv_text(c, font, rgb, x, baseline, text, len);
    }
    dots = c->width(c, font, "...", 3UL);
    hi = len;
    while (lo < hi) { /* the most characters that leave room for the dots */
        unsigned long mid = lo + (hi - lo + 1UL) / 2UL;

        if (dv_text_width(c, font, text, mid) + dots <= max) {
            lo = mid;
        } else {
            hi = mid - 1UL;
        }
    }
    if (lo > 0UL && tg_gui_emoji_pair_at(text, len, lo - 1UL, 0)) {
        --lo;
    }
    while (lo > 0UL && text[lo - 1UL] == ' ') {
        --lo;
    }
    w = dv_text(c, font, rgb, x, baseline, text, lo);
    (void)dv_text(c, font, rgb, x + w, baseline, "...", 3UL);
    return w + dots;
}

/* ---- The background ---- */

/* Four colours melting into each other, as Telegram's own default. */
static void dv_backdrop_make(unsigned char *out, int w, int h)
{
    dv_paper p;

    memset(&p, 0, sizeof(p));
    p.colors = 4;
    memcpy(p.color, &DV_C_WALL_1, sizeof(p.color));
    dv_paper_draw(out, w, h, &p);
}

void dv_backdrop_paint(dv_canvas *c, dv_backdrop *b, int x, int y, int w,
                       int h)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    if (b->rgb == 0 || b->w != w || b->h != h) {
        dv_backdrop_free(b);
        b->rgb = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
        if (b->rgb != 0) {
            b->w = w;
            b->h = h;
            if (dv_wall_now() != 0) {
                dv_paper_draw(b->rgb, w, h, dv_wall_now());
            } else {
                dv_backdrop_make(b->rgb, w, h);
            }
        }
    }
    if (b->rgb == 0) {
        c->fill(c, x, y, w, h, DV_C_WALL_4);
        return;
    }
    c->rgb(c, x, y, w, h, b->rgb, w * 3);
}

void dv_backdrop_free(dv_backdrop *b)
{
    free(b->rgb);
    b->rgb = 0;
    b->w = 0;
    b->h = 0;
}

/* ---- The scroll bar ---- */

#define DV_SCROLL_THUMB_MIN 30
#define DV_SCROLL_BAR_W 5

int dv_scroll_thumb(int h, int total, int top, int *y, int *size)
{
    int room = h - 4;

    if (total <= h || room <= DV_SCROLL_THUMB_MIN) {
        return 0;
    }
    *size = (int)((long)room * (long)h / (long)total);
    if (*size < DV_SCROLL_THUMB_MIN) {
        *size = DV_SCROLL_THUMB_MIN;
    }
    top = top < 0 ? 0 : top > total - h ? total - h : top;
    *y = 2 + (int)((double)(room - *size) * (double)top /
                   (double)(total - h));
    return 1;
}

unsigned long dv_wall_ground(void)
{
    /* dv_wall_ink() left half of a wall's own colour there */
    return dv_wall_now() != 0 ? (DV_C_SERVICE & 0x7f7f7fUL) << 1
                              : DV_C_WALL_4;
}

void dv_scroll_paint(dv_canvas *c, int x, int y, int w, int h, int total,
                     int top, int held, unsigned long ground)
{
    int dark = dv_dark_is(ground);
    int at;
    int size;

    if (dv_scroll_thumb(h, total, top, &at, &size)) {
        dv_round(c, x + w - DV_SCROLL_BAR_W - 3, y + at, DV_SCROLL_BAR_W,
                 size, 2, 2, 2, 2, dark ? 0xffffffUL : 0x000000UL,
                 (held ? 122 : 72) + (dark ? 12 : 0));
    }
}

int dv_reaction_pair(const tg_reaction *r, char *out)
{
    unsigned long hi;
    unsigned long lo;
    int index = tg_gui_emoji_index_of(tg_reaction_codepoint(r));

    if (tg_reaction_paid(r)) {
        index = tg_gui_emoji_index_of(0x2b50UL); /* a star */
    } else if (index < 0 && tg_reaction_custom(r, &hi, &lo)) {
        int slot = tg_mtproto_own_emoji_slot(hi, lo, "", 0UL);

        index = slot < 0 ? -1 : (int)TG_GUI_OWN_BASE + slot;
    }
    if (index >= 0 && tg_gui_emoji_encode((unsigned long)index, out)) {
        return 2;
    }
    out[0] = '*';
    return 1;
}
