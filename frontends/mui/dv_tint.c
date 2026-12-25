/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Another colour for what is blue: both palettes turned to the one chosen.
 * What is written stays as easy to read, since each colour keeps how light
 * or dark it is to the eye.
 */

#include "dv.h"

/* The first is Telegram's own, for no change at all. */
static const unsigned long dv_tints[DV_TINTS] = {
    0x40a7e3UL, 0x2fb5b0UL, 0x4fae4eUL, 0xd6b22bUL,
    0xe07f3aUL, 0xd2564eUL, 0xd4679fUL, 0x9273d1UL
};

unsigned long dv_tint_rgb(int k)
{
    return dv_tints[k > 0 && k < DV_TINTS ? k : 0];
}

/* 0 to 6, a sixth of the circle each; how far from grey, 0 to 1. */
static void dv_tint_hue(const float *rgb, float *hue, float *sat)
{
    float most = rgb[0] > rgb[1] ? rgb[0] : rgb[1];
    float least = rgb[0] < rgb[1] ? rgb[0] : rgb[1];
    float wide;

    most = rgb[2] > most ? rgb[2] : most;
    least = rgb[2] < least ? rgb[2] : least;
    wide = most - least;
    *hue = 0.0f;
    *sat = most > 0.0f ? wide / most : 0.0f;
    if (wide <= 0.0f) {
        return;
    }
    if (most == rgb[0]) {
        *hue = (rgb[1] - rgb[2]) / wide;
        *hue += *hue < 0.0f ? 6.0f : 0.0f;
    } else if (most == rgb[1]) {
        *hue = 2.0f + (rgb[2] - rgb[0]) / wide;
    } else {
        *hue = 4.0f + (rgb[0] - rgb[1]) / wide;
    }
}

/* The colour of that hue, as strong as `sat`, 1 its brightest part. */
static void dv_tint_of(float hue, float sat, float *rgb)
{
    int k;

    for (k = 0; k < 3; ++k) {
        /* how far the hue is from this one's middle: red 0, green 2, blue
           4 */
        float far = hue - 2.0f * (float)k;

        far = far > 3.0f ? far - 6.0f : far < -3.0f ? far + 6.0f : far;
        far = far < 0.0f ? -far : far;
        far = far < 1.0f ? 0.0f : far > 2.0f ? 1.0f : far - 1.0f;
        rgb[k] = 1.0f - sat * far;
    }
}

static float dv_tint_light(const float *rgb)
{
    return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
}

static void dv_tint_split(unsigned long color, float *rgb)
{
    rgb[0] = (float)((color >> 16) & 255UL) / 255.0f;
    rgb[1] = (float)((color >> 8) & 255UL) / 255.0f;
    rgb[2] = (float)(color & 255UL) / 255.0f;
}

unsigned long dv_tint(unsigned long color, int tint)
{
    float rgb[3];
    float hue;
    float sat;
    float to;
    float strong;
    float light;
    float now;
    unsigned long out = 0UL;
    int k;

    if (tint <= 0 || tint >= DV_TINTS) {
        return color;
    }
    dv_tint_split(color, rgb);
    dv_tint_hue(rgb, &hue, &sat);
    light = dv_tint_light(rgb);
    if (sat < 0.03f || hue < 1.0f || hue > 4.4f) {
        return color; /* greys, and the red of what is wrong */
    }
    dv_tint_split(dv_tints[tint], rgb);
    dv_tint_hue(rgb, &to, &strong);
    /* the blues keep their small distances; the greens of one's own
       messages come along */
    to += hue > 3.0f ? (hue - 3.4f) * 0.25f : 0.0f;
    to += to < 0.0f ? 6.0f : to >= 6.0f ? -6.0f : 0.0f;
    if (light < 0.2f) {
        sat *= 0.6f; /* the grounds of the night: only a breath of it */
    }
    dv_tint_of(to, sat, rgb);
    now = dv_tint_light(rgb);
    for (k = 0; k < 3; ++k) {
        float part = now >= light
                         ? rgb[k] * light / now
                         : 1.0f - (1.0f - rgb[k]) * (1.0f - light) /
                                      (1.0f - now);

        part = part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
        out = out << 8 | (unsigned long)(part * 255.0f + 0.5f);
    }
    return out;
}
