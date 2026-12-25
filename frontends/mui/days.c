/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "days.h"

#include "tg_avatar.h"
#include "tg_gui_session.h"

#include <stdlib.h>
#include <string.h>

/* The few dots of a picture, made once: they stand for it until it is here,
   and for good when pictures are not to come by themselves. */
#define DAYS_FEW 32
static struct {
    unsigned long id_hi;
    unsigned long id_lo;
    int size;
    unsigned char *rgb; /* 0 = they do not read */
} days_few[DAYS_FEW];

void days_open(dv_calendar *m)
{
    m->picture = days_picture;
}

int days_step(const dv_calendar *m, FILE *stream)
{
    unsigned long first;

    if (m->picture == 0) {
        return 0;
    }
    first = dv_date_day(m->year, m->month, 1);
    tg_gui_session_days(first,
                        first + (unsigned long)tg_gui_month_days(
                                    m->year, m->month) - 1UL);
    return tg_gui_session_days_step(stream);
}

/* The middle of the dots, size x size. */
static unsigned char *days_dots(const tg_gui_day_photo *p, int size)
{
    unsigned long w = p->width > 0UL ? p->width : 1UL;
    unsigned long h = p->height > 0UL ? p->height : 1UL;
    int full_w = size;
    int full_h = size;
    unsigned char *full;
    unsigned char *rgb;
    int y;

    if (p->few_len == 0UL || w > 100000UL || h > 100000UL) {
        return 0;
    }
    if (w > h) {
        full_w = w / h >= 4UL ? 4 * size
                              : (int)((unsigned long)size * w / h);
    } else {
        full_h = h / w >= 4UL ? 4 * size
                              : (int)((unsigned long)size * h / w);
    }
    full = (unsigned char *)malloc((size_t)full_w * (size_t)full_h * 3U);
    rgb = (unsigned char *)malloc((size_t)size * (size_t)size * 3U);
    if (full == 0 || rgb == 0 ||
        tg_avatar_decode_stripped(p->few, p->few_len, full, full_w,
                                  full_h) != 0) {
        free(full);
        free(rgb);
        return 0;
    }
    for (y = 0; y < size; ++y) {
        memcpy(rgb + (size_t)y * (size_t)size * 3U,
               full + ((size_t)((full_h - size) / 2 + y) * (size_t)full_w +
                       (size_t)((full_w - size) / 2)) * 3U,
               (size_t)size * 3U);
    }
    free(full);
    return rgb;
}

const unsigned char *days_picture(dv_canvas *c, unsigned long day, int size)
{
    static tg_gui_message m; /* what pictures are asked for by */
    const unsigned char *rgb = 0;
    tg_gui_day_photo p;
    int k = (int)(day % DAYS_FEW);

    if (!tg_gui_session_day_photo(day, &p)) {
        return 0;
    }
    if (c->photo != 0 && p.width > 0UL && p.height > 0UL) {
        m.has_photo = 1;
        m.photo_id_hi = p.id_hi;
        m.photo_id_lo = p.id_lo;
        m.photo_width = p.width;
        m.photo_height = p.height;
        rgb = c->photo(c, &m, size, size);
    }
    if (rgb != 0) {
        return rgb;
    }
    if (days_few[k].id_hi != p.id_hi || days_few[k].id_lo != p.id_lo ||
        days_few[k].size != size) {
        free(days_few[k].rgb);
        days_few[k].id_hi = p.id_hi;
        days_few[k].id_lo = p.id_lo;
        days_few[k].size = size;
        days_few[k].rgb = days_dots(&p, size);
    }
    return days_few[k].rgb;
}

void days_close(void)
{
    int k;

    for (k = 0; k < DAYS_FEW; ++k) {
        free(days_few[k].rgb);
    }
    memset(days_few, 0, sizeof(days_few));
    tg_gui_session_days(0UL, 0UL);
}
