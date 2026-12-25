/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A picture of a film made into pixels as large as it is, sixteen at a time:
 * for a G4 or a G5. The sums are those of dv_film.c, in 1/16ths.
 */

#include "dv_pictures.h"

#if defined(__ALTIVEC__) /* this file alone is compiled with -maltivec */

#include <altivec.h>
#undef bool
#undef pixel
#undef vector

typedef __vector signed short dv_s16;
typedef __vector unsigned char dv_u8;

/* 32768 / 4 times what the standards say, for bytes 64 times as large: luma,
   red from V, green from V and from U, blue from U. */
static const short dv_vec_parts[4][5] = {
    {9539, 13075, -6660, -3209, 16525},
    {9539, 14686, -4366, -1747, 17305},
    {8192, 11485, -5850, -2819, 14516},
    {8192, 12901, -3835, -1535, 15201}};

static dv_s16 dv_vec_all(short v)
{
    dv_s16 out = {v, v, v, v, v, v, v, v};

    return out;
}

int dv_film_vec(unsigned char *out, long out_stride, const dv_yuv *f)
{
    const short *p = dv_vec_parts[f->kind & 3];
    const dv_s16 py = dv_vec_all(p[0]);
    const dv_s16 prv = dv_vec_all(p[1]);
    const dv_s16 pgv = dv_vec_all(p[2]);
    const dv_s16 pgu = dv_vec_all(p[3]);
    const dv_s16 pbu = dv_vec_all(p[4]);
    const dv_s16 half = dv_vec_all(8);
    const dv_s16 mid = dv_vec_all(128);
    const dv_s16 dark = dv_vec_all((f->kind & DV_YUV_FULL) != 0 ? 0 : 16);
    const __vector unsigned short four = vec_splat_u16(4);
    const __vector unsigned short six = vec_splat_u16(6);
    const dv_u8 zero = vec_splat_u8(0);
    int wide = (f->w + 15) & ~15;
    int x;
    int y;

    if (f->turn != 0 || (((unsigned long)out | (unsigned long)out_stride |
                          (unsigned long)f->plane[0] |
                          (unsigned long)f->plane[1] |
                          (unsigned long)f->plane[2] |
                          (unsigned long)f->stride[0] |
                          (unsigned long)f->stride[1] |
                          (unsigned long)f->stride[2]) &
                         15UL) != 0UL ||
        f->stride[0] < wide || f->stride[1] * 2 < wide ||
        out_stride < wide * 4L) {
        return 0;
    }
    for (y = 0; y < f->h; ++y) {
        const unsigned char *yp = f->plane[0] + y * f->stride[0];
        const unsigned char *up = f->plane[1] + (y >> 1) * f->stride[1];
        const unsigned char *vp = f->plane[2] + (y >> 1) * f->stride[2];
        unsigned char *to = out + y * out_stride;

        for (x = 0; x < wide; x += 16, to += 64) {
            dv_u8 l = vec_ld(x, yp);
            dv_u8 u = vec_ld(x >> 1, up);
            dv_u8 v = vec_ld(x >> 1, vp);
            dv_s16 cu = (dv_s16)((x & 16) != 0 ? vec_mergel(zero, u)
                                               : vec_mergeh(zero, u));
            dv_s16 cv = (dv_s16)((x & 16) != 0 ? vec_mergel(zero, v)
                                               : vec_mergeh(zero, v));
            dv_s16 lh = (dv_s16)vec_mergeh(zero, l);
            dv_s16 ll = (dv_s16)vec_mergel(zero, l);
            const __vector unsigned short sl = four;
            const __vector unsigned short sh = six;
            dv_s16 rv;
            dv_s16 gc;
            dv_s16 bu;
            dv_u8 r;
            dv_u8 g;
            dv_u8 b;
            dv_u8 ag;
            dv_u8 rb;

            lh = vec_mradds(vec_sl(vec_sub(lh, dark), sh), py, half);
            ll = vec_mradds(vec_sl(vec_sub(ll, dark), sh), py, half);
            cu = vec_sl(vec_sub(cu, mid), sh);
            cv = vec_sl(vec_sub(cv, mid), sh);
            rv = vec_mradds(cv, prv, (dv_s16)zero);
            gc = vec_mradds(cu, pgu, vec_mradds(cv, pgv, (dv_s16)zero));
            bu = vec_mradds(cu, pbu, (dv_s16)zero);
            r = vec_packsu(vec_sra(vec_adds(lh, vec_mergeh(rv, rv)), sl),
                           vec_sra(vec_adds(ll, vec_mergel(rv, rv)), sl));
            g = vec_packsu(vec_sra(vec_adds(lh, vec_mergeh(gc, gc)), sl),
                           vec_sra(vec_adds(ll, vec_mergel(gc, gc)), sl));
            b = vec_packsu(vec_sra(vec_adds(lh, vec_mergeh(bu, bu)), sl),
                           vec_sra(vec_adds(ll, vec_mergel(bu, bu)), sl));
            ag = vec_mergeh(zero, g);
            rb = vec_mergeh(r, b);
            vec_st(vec_mergeh(ag, rb), 0, to);
            vec_st(vec_mergel(ag, rb), 16, to);
            ag = vec_mergel(zero, g);
            rb = vec_mergel(r, b);
            vec_st(vec_mergeh(ag, rb), 32, to);
            vec_st(vec_mergel(ag, rb), 48, to);
        }
    }
    return 1;
}

#else

int dv_film_vec(unsigned char *out, long out_stride, const dv_yuv *f)
{
    (void)out;
    (void)out_stride;
    (void)f;
    return 0;
}

#endif
