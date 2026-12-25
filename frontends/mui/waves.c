/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The sound waves of the voice messages: see waves.h.
 */

#include "waves.h"

#include <stdio.h>
#include <string.h>

#include "tg_gui_session.h"
#include "tg_mtproto_login.h"

#define WAVES_KEPT 256
#define WAVE_BYTES WAVES_BYTES
#define WAVES_STEPS 100
#define WAVES_QUIET 2500UL

static struct {
    unsigned long hi; /* the document's number */
    unsigned long lo;
    unsigned long message; /* the row of the open chat it is in, 0 = none */
    int len;
    unsigned char bits[WAVE_BYTES];
} waves_kept[WAVES_KEPT];
static int waves_next = 0;

static void waves_keep(unsigned long hi, unsigned long lo,
                       const unsigned char *bits, unsigned long len)
{
    int i;

    for (i = 0; i < WAVES_KEPT; ++i) {
        if (waves_kept[i].hi == hi && waves_kept[i].lo == lo) {
            break;
        }
    }
    if (i == WAVES_KEPT) { /* in the place of the oldest */
        i = waves_next;
        waves_next = (waves_next + 1) % WAVES_KEPT;
        waves_kept[i].message = 0UL;
    }
    waves_kept[i].hi = hi;
    waves_kept[i].lo = lo;
    waves_kept[i].len = len > WAVE_BYTES ? WAVE_BYTES : (int)len;
    memcpy(waves_kept[i].bits, bits, (size_t)waves_kept[i].len);
}

/* Two chats may use the same number: only the last one told has it. */
static void waves_row(unsigned long message_id, unsigned long hi,
                      unsigned long lo)
{
    int i;

    for (i = 0; i < WAVES_KEPT; ++i) {
        if (waves_kept[i].hi == hi && waves_kept[i].lo == lo) {
            waves_kept[i].message = message_id;
        } else if (waves_kept[i].message == message_id) {
            waves_kept[i].message = 0UL;
        }
    }
}

void waves_begin(void)
{
    tg_mtproto_set_wave_keeper(waves_keep);
    tg_gui_session_set_voice_row(waves_row);
}

void waves_end(void)
{
    tg_mtproto_set_wave_keeper(0);
    tg_gui_session_set_voice_row(0);
}

int waves_bars(unsigned long message_id, unsigned char *bars, int count)
{
    int steps;
    int i;
    int k;

    for (i = 0; i < WAVES_KEPT; ++i) {
        if (message_id != 0UL && waves_kept[i].message == message_id) {
            break;
        }
    }
    if (i == WAVES_KEPT || (steps = waves_kept[i].len * 8 / 5) == 0) {
        return 0;
    }
    for (k = 0; k < count; ++k) {
        int from = k * steps / count;
        int to = (k + 1) * steps / count;
        int most = 0;

        do { /* the highest of the steps a bar stands for */
            int bit = from * 5;
            int word = waves_kept[i].bits[bit / 8];

            if (bit / 8 + 1 < waves_kept[i].len) {
                word |= waves_kept[i].bits[bit / 8 + 1] << 8;
            }
            word = (word >> (bit % 8)) & 31;
            most = word > most ? word : most;
        } while (++from < to);
        bars[k] = (unsigned char)most;
    }
    return 1;
}

unsigned long waves_make(const unsigned short *peaks, int count,
                         unsigned char *bits)
{
    unsigned long most = 0UL; /* what is drawn as high as it goes */
    int k;
    int i;

    memset(bits, 0, WAVES_BYTES);
    if (count <= 0) {
        return 0UL;
    }
    for (i = 0; i < count; ++i) {
        most += peaks[i];
    }
    most = most / (unsigned long)count * 18UL / 10UL;
    most = most < WAVES_QUIET ? WAVES_QUIET : most; /* silence is flat */
    for (k = 0; k < WAVES_STEPS; ++k) {
        int from = (int)((long)k * count / WAVES_STEPS);
        int to = (int)((long)(k + 1) * count / WAVES_STEPS);
        unsigned long v = 0UL;
        int bit = k * 5;

        do {
            v = peaks[from] > v ? peaks[from] : v;
        } while (++from < to);
        v = v < most ? v * 31UL / most : 31UL;
        bits[bit / 8] |= (unsigned char)(v << (bit % 8));
        if (bit % 8 > 3) {
            bits[bit / 8 + 1] |= (unsigned char)(v >> (8 - bit % 8));
        }
    }
    return WAVES_BYTES;
}

int waves_self_test(void)
{
    /* the steps 1, 2, 3 ... 8, five bits each, the lowest first */
    static const unsigned char bits[5] = {0x41, 0x0c, 0x52, 0xcc, 0x41};
    unsigned char bars[8];
    int k;

    waves_keep(1UL, 2UL, bits, 5UL);
    waves_row(77UL, 1UL, 2UL);
    if (waves_bars(76UL, bars, 8) || !waves_bars(77UL, bars, 8)) {
        puts("waves self-test: not found by its message");
        return 1;
    }
    for (k = 0; k < 8; ++k) {
        if (bars[k] != k + 1) {
            printf("waves self-test: step %d is %d\n", k, bars[k]);
            return 1;
        }
    }
    if (!waves_bars(77UL, bars, 4) || bars[0] != 2 || bars[3] != 8) {
        puts("waves self-test: fewer bars than steps");
        return 1;
    }
    waves_row(77UL, 3UL, 4UL); /* another chat's message 77 */
    if (waves_bars(77UL, bars, 8)) {
        puts("waves self-test: another chat's wave");
        return 1;
    }
    { /* one made here is read back */
        static unsigned short peaks[350];
        static unsigned char made[WAVES_BYTES];
        static unsigned char all[WAVES_STEPS];

        for (k = 0; k < 350; ++k) {
            peaks[k] = (unsigned short)(k * 93);
        }
        waves_keep(5UL, 6UL, made, waves_make(peaks, 350, made));
        waves_row(78UL, 5UL, 6UL);
        if (!waves_bars(78UL, all, WAVES_STEPS)) {
            puts("waves self-test: the one made is not there");
            return 1;
        }
        for (k = 0; k < WAVES_STEPS; ++k) {
            int want = (k * 350 / WAVES_STEPS + 3) * 31 / 314;

            want = want > 31 ? 31 : want;

            if (all[k] < want - 1 || all[k] > want + 1) {
                printf("waves self-test: made step %d is %d, not %d\n", k,
                       all[k], want);
                return 1;
            }
        }
    }
    return 0;
}
