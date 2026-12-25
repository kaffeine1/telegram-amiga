/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Every emoji there is: which one a text begins with, and its picture at any
 * size. The pictures are Noto Emoji's (third_party/noto-emoji), packed by
 * scripts/gen-emoji-all.py into emojis.bin, which this file takes in whole.
 */

#include "emojis.h"

#include "puff.h"
#include "tg_emoji_sheet.h"
#include "tg_gui.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(__APPLE__)
__asm__(".const_data\n.globl _emojis_bin\n_emojis_bin:\n"
        ".incbin \"frontends/mui/emojis.bin\"\n.text\n");
#else
__asm__(".section .rodata\n.globl emojis_bin\nemojis_bin:\n"
        ".incbin \"frontends/mui/emojis.bin\"\n.previous\n");
#endif
extern const unsigned char emojis_bin[];

#define EMOJIS_MAX TG_GUI_MORE_MAX
#define EMOJIS_EDGE 36
#define EMOJIS_CPS 10 /* the longest has seven, without the selectors */
#define EMOJIS_BUCKETS 512
#define EMOJIS_TONED_KEEP 48   /* pictures with a skin tone kept */
#define EMOJIS_SIZES 4         /* sizes on show at a time */
#define EMOJIS_KEEP 6000000UL  /* bytes of pictures kept */
#define EMOJIS_SELECTOR 0xfe0fUL
#define EMOJIS_TONE 0x1f3fbUL  /* the lightest skin */

static int emojis_n = 0;
static const char *emojis_text[EMOJIS_MAX]; /* a length byte before it */
static short emojis_next[EMOJIS_MAX];       /* in its bucket, -1 = last */
static short emojis_first[EMOJIS_BUCKETS];
static short emojis_sheet[EMOJIS_MAX]; /* its number in the sheet, or -1 */
static short emojis_place_of[TG_GUI_EMOJI_MAX];

static unsigned long emojis_u32(unsigned long at)
{
    const unsigned char *p = emojis_bin + at;

    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | p[3];
}

static int emojis_u16(unsigned long at)
{
    return (emojis_bin[at] << 8) | emojis_bin[at + 1UL];
}

/* The codepoint at *p, which moves past it; 0 at the end or at a byte that
   begins none. */
static unsigned long emojis_cp(const unsigned char **p)
{
    const unsigned char *u = *p;
    unsigned long cp;
    int more;

    if (u[0] < 0x80U) {
        cp = u[0];
        more = 0;
    } else if (u[0] >= 0xc2U && u[0] < 0xe0U) {
        cp = u[0] & 31U;
        more = 1;
    } else if (u[0] >= 0xe0U && u[0] < 0xf0U) {
        cp = u[0] & 15U;
        more = 2;
    } else if (u[0] >= 0xf0U && u[0] < 0xf5U) {
        cp = u[0] & 7U;
        more = 3;
    } else {
        return 0UL;
    }
    ++u;
    while (more-- > 0) {
        if ((*u & 0xc0U) != 0x80U) {
            return 0UL;
        }
        cp = (cp << 6) | (*u++ & 63U);
    }
    if (cp != 0UL) {
        *p = u;
    }
    return cp;
}

/* What only says how the emoji before it is to look. */
static int emojis_silent(unsigned long cp)
{
    return cp == EMOJIS_SELECTOR ||
           (cp >= EMOJIS_TONE && cp < EMOJIS_TONE + EMOJIS_TONES);
}

static int emojis_bucket(unsigned long cp)
{
    return (int)((cp ^ (cp >> 9)) & (EMOJIS_BUCKETS - 1UL));
}

static void emojis_init(void)
{
    unsigned long at;
    int k;
    int n;

    if (emojis_n != 0) {
        return;
    }
    n = emojis_u16(4UL);
    n = n > (int)EMOJIS_MAX ? (int)EMOJIS_MAX : n;
    at = 24UL + 4UL * ((unsigned long)emojis_u16(4UL) + 1UL);
    for (k = 0; k < n; ++k) {
        emojis_text[k] = (const char *)emojis_bin + at + 1UL;
        at += 1UL + emojis_bin[at];
        emojis_sheet[k] = -1;
    }
    for (k = 0; k < EMOJIS_BUCKETS; ++k) {
        emojis_first[k] = -1;
    }
    for (k = n - 1; k >= 0; --k) {
        const unsigned char *p = (const unsigned char *)emojis_text[k];
        int b = emojis_bucket(emojis_cp(&p));

        emojis_next[k] = emojis_first[b];
        emojis_first[b] = (short)k;
    }
    emojis_n = n;
    for (k = 0; k < (int)TG_GUI_EMOJI_MAX; ++k) {
        emojis_place_of[k] = -1;
        if (k < (int)tg_emoji_sheet_count) {
            n = emojis_place_cp(tg_emoji_sheet_codepoints[k]);
            if (n >= 0) {
                emojis_place_of[k] = (short)n;
                emojis_sheet[n] = (short)k;
            }
        }
    }
}

int emojis_count(void)
{
    emojis_init();
    return emojis_n;
}

int emojis_from(int kind)
{
    return kind < 0 ? 0 : emojis_u16(8UL + 2UL * (unsigned long)
                                     (kind > EMOJIS_KINDS ? EMOJIS_KINDS
                                                          : kind));
}

/* The emoji whose codepoints, the silent ones left out, are cps[0..n) or as
   many of the first of them as can be; *used = how many. */
static int emojis_find(const unsigned long *cps, int n, int *used)
{
    int best = -1;
    int k;

    *used = 0;
    if (n <= 0) {
        return -1;
    }
    for (k = emojis_first[emojis_bucket(cps[0])]; k >= 0;
         k = emojis_next[k]) {
        const unsigned char *p = (const unsigned char *)emojis_text[k];
        const unsigned char *end = p + p[-1];
        int i = 0;

        while (p < end) {
            unsigned long cp = emojis_cp(&p);

            if (cp == EMOJIS_SELECTOR) {
                continue;
            }
            if (i >= n || cps[i] != cp) {
                i = -1;
                break;
            }
            ++i;
        }
        if (i > *used) {
            *used = i;
            best = k;
        }
    }
    return best;
}

int emojis_place_cp(unsigned long codepoint)
{
    int used;

    emojis_init();
    return emojis_find(&codepoint, 1, &used);
}

int emojis_place(unsigned long index)
{
    emojis_init();
    if (index >= TG_GUI_OWN_BASE) { /* a custom one: what it stands for */
        const char *alt =
            tg_mtproto_own_emoji((int)(index - TG_GUI_OWN_BASE), 0, 0);
        int plain = alt != 0 && alt[0] != '\0' ? tg_gui_more_match(alt, 0)
                                               : -1;

        return plain < 0 ? -1 : emojis_place((unsigned long)plain);
    }
    if (index < TG_GUI_EMOJI_MAX) {
        return emojis_place_of[index];
    }
    return index >= TG_GUI_MORE_BASE &&
                   index < TG_GUI_MORE_BASE + (unsigned long)emojis_n
               ? (int)(index - TG_GUI_MORE_BASE)
               : -1;
}

unsigned long emojis_index(int place)
{
    emojis_init();
    return emojis_sheet[place] >= 0
               ? (unsigned long)emojis_sheet[place]
               : TG_GUI_MORE_BASE + (unsigned long)place;
}

/* The place of the emoji the text begins with, -1 = with none; *tones = its
   skin tones, the first and eight times the second. */
static int emojis_match(const char *utf8, unsigned long *used, int *tones)
{
    const unsigned char *p = (const unsigned char *)utf8;
    const unsigned char *after[EMOJIS_CPS];
    unsigned long cps[EMOJIS_CPS];
    unsigned long cp;
    int tone[EMOJIS_CPS]; /* what follows each of them */
    int selector = 0; /* the first one asks to be a picture */
    int n = 0;
    int k;
    int m;

    emojis_init();
    while (n < EMOJIS_CPS && (cp = emojis_cp(&p)) != 0UL) {
        if (!emojis_silent(cp)) {
            if (n == 0 && emojis_first[emojis_bucket(cp)] < 0) {
                return -1;
            }
            tone[n] = 0;
            cps[n++] = cp;
        } else if (n == 0) {
            return -1;
        } else if (n == 1 && cp == EMOJIS_SELECTOR) {
            selector = 1;
        }
        if (cp >= EMOJIS_TONE && cp < EMOJIS_TONE + EMOJIS_TONES) {
            tone[n - 1] = (int)(cp - EMOJIS_TONE) + 1;
        }
        after[n - 1] = p;
    }
    k = emojis_find(cps, n, &m);
    if (k < 0 || (m == 1 && !selector && cps[0] < 0x2000UL)) {
        return -1; /* a plain (c) stays one */
    }
    if (used != 0) {
        *used = (unsigned long)(after[m - 1] - (const unsigned char *)utf8);
    }
    *tones = 0;
    while (--m >= 0) {
        if (tone[m] != 0) {
            *tones = tone[m] + (*tones & 7) * 8;
        }
    }
    return k;
}

int tg_gui_more_match(const char *utf8, unsigned long *used)
{
    int tones;
    int k = emojis_match(utf8, used, &tones);

    return k < 0 ? -1 : (int)emojis_index(k);
}

/* ---- Skin tones: an emoji with one is a custom one whose document no
   server has ---- */

#define EMOJIS_TONED 0xfffffff0UL

/* Those that take one, first and last. */
static const unsigned long emojis_skins[][2] = {
    {0x261d, 0x261d},   {0x26f9, 0x26f9},   {0x270a, 0x270d},
    {0x1f385, 0x1f385}, {0x1f3c2, 0x1f3c4}, {0x1f3c7, 0x1f3c7},
    {0x1f3ca, 0x1f3cc}, {0x1f442, 0x1f443}, {0x1f446, 0x1f450},
    {0x1f466, 0x1f478}, {0x1f47c, 0x1f47c}, {0x1f481, 0x1f483},
    {0x1f485, 0x1f487}, {0x1f48f, 0x1f48f}, {0x1f491, 0x1f491},
    {0x1f4aa, 0x1f4aa}, {0x1f574, 0x1f575}, {0x1f57a, 0x1f57a},
    {0x1f590, 0x1f590}, {0x1f595, 0x1f596}, {0x1f645, 0x1f647},
    {0x1f64b, 0x1f64f}, {0x1f6a3, 0x1f6a3}, {0x1f6b4, 0x1f6b6},
    {0x1f6c0, 0x1f6c0}, {0x1f6cc, 0x1f6cc}, {0x1f90c, 0x1f90c},
    {0x1f90f, 0x1f90f}, {0x1f918, 0x1f91f}, {0x1f926, 0x1f926},
    {0x1f930, 0x1f939}, {0x1f93c, 0x1f93e}, {0x1f977, 0x1f977},
    {0x1f9b5, 0x1f9b6}, {0x1f9b8, 0x1f9b9}, {0x1f9bb, 0x1f9bb},
    {0x1f9cd, 0x1f9cf}, {0x1f9d1, 0x1f9dd}, {0x1fac3, 0x1fac5},
    {0x1faf0, 0x1faf8}};

static int emojis_skin(unsigned long cp)
{
    int k;

    for (k = 0; k < (int)(sizeof(emojis_skins) / sizeof(emojis_skins[0]));
         ++k) {
        if (cp >= emojis_skins[k][0] && cp <= emojis_skins[k][1]) {
            return 1;
        }
    }
    return 0;
}

/* The slot of an emoji that goes as utf8[0..n). */
static int emojis_slot(int place, int tones, const char *utf8,
                       unsigned long n)
{
    int slot = tg_mtproto_own_emoji_slot(
        EMOJIS_TONED, ((unsigned long)place << 6) | (unsigned long)tones,
        utf8, n);

    return slot < 0 ? -1 : (int)TG_GUI_OWN_BASE + slot;
}

int tg_gui_more_toned(const char *utf8, unsigned long *used)
{
    unsigned long n = 0UL;
    int tones;
    int k = emojis_match(utf8, &n, &tones);

    if (k < 0 || tones == 0 || n >= 36UL) {
        return -1;
    }
    k = emojis_slot(k, tones, utf8, n);
    if (k >= 0 && used != 0) {
        *used = n;
    }
    return k;
}

int emojis_tone(unsigned long index)
{
    unsigned long hi;
    unsigned long lo;

    return index >= TG_GUI_OWN_BASE &&
                   tg_mtproto_own_emoji((int)(index - TG_GUI_OWN_BASE), &hi,
                                        &lo) != 0 &&
                   hi == EMOJIS_TONED
               ? (int)(lo & 7UL)
               : 0;
}

unsigned long tg_gui_more_plain(unsigned long index)
{
    return emojis_tone(index) != 0 ? emojis_index(emojis_place(index))
                                   : index;
}

/* An emoji of one person, or one hand, takes one tone. */
int emojis_takes(int place)
{
    const unsigned char *p;
    unsigned long cp;
    int n = 0;

    emojis_init();
    if (place < 0 || place >= emojis_n) {
        return 0;
    }
    p = (const unsigned char *)emojis_text[place];
    if (!emojis_skin(emojis_cp(&p))) {
        return 0;
    }
    while (p < (const unsigned char *)emojis_text[place] +
                   (unsigned char)emojis_text[place][-1]) {
        cp = emojis_cp(&p);
        n += emojis_skin(cp) || (cp >= 0x1f466UL && cp <= 0x1f469UL);
    }
    return n == 0;
}

unsigned long emojis_toned(int place, int tone)
{
    char utf8[44];
    const unsigned char *p;
    unsigned long first;
    unsigned long n;
    unsigned long o;
    int slot;

    if (tone < 1 || tone > EMOJIS_TONES || !emojis_takes(place)) {
        return emojis_index(place);
    }
    p = (const unsigned char *)emojis_text[place];
    n = p[-1];
    (void)emojis_cp(&p); /* the tone comes after the first, and instead of
                            what asks for the picture */
    first = (unsigned long)(p - (const unsigned char *)emojis_text[place]);
    memcpy(utf8, emojis_text[place], first);
    o = first;
    utf8[o++] = (char)0xf0;
    utf8[o++] = (char)0x9f;
    utf8[o++] = (char)0x8f;
    utf8[o++] = (char)(0xba + tone);
    if (n - first >= 3UL && memcmp(p, "\xef\xb8\x8f", 3) == 0) {
        first += 3UL;
    }
    if (o + n - first >= 36UL) {
        return emojis_index(place);
    }
    memcpy(utf8 + o, emojis_text[place] + first, n - first);
    slot = emojis_slot(place, tone, utf8, o + n - first);
    return slot < 0 ? emojis_index(place) : (unsigned long)slot;
}

static struct {
    char path[64];
    signed char tone[EMOJIS_MAX]; /* and one, 0 = not chosen */
} emojis_kept_tones;

void emojis_tones_load(const char *path)
{
    char line[80];
    FILE *f = fopen(path, "r");

    emojis_init();
    memset(&emojis_kept_tones, 0, sizeof(emojis_kept_tones));
    sprintf(emojis_kept_tones.path, "%.63s", path);
    while (f != 0 && fgets(line, sizeof(line), f) != 0) { /* "2 emoji" */
        int tones;
        int place = line[0] >= '0' && line[0] <= '0' + EMOJIS_TONES &&
                            line[1] == ' '
                        ? emojis_match(line + 2, 0, &tones)
                        : -1;

        if (place >= 0 && emojis_takes(place)) {
            emojis_kept_tones.tone[place] = (signed char)(line[0] - '0' + 1);
        }
    }
    if (f != 0) {
        fclose(f);
    }
}

int emojis_chosen(int place)
{
    return place < 0 || place >= (int)EMOJIS_MAX
               ? -1
               : emojis_kept_tones.tone[place] - 1;
}

void emojis_choose(int place, int tone)
{
    FILE *f;
    int k;

    if (!emojis_takes(place) || tone < 0 || tone > EMOJIS_TONES ||
        emojis_chosen(place) == tone) {
        return;
    }
    emojis_kept_tones.tone[place] = (signed char)(tone + 1);
    if (emojis_kept_tones.path[0] == '\0') {
        return;
    }
    (void)mkdir("data", 0777);
    f = fopen(emojis_kept_tones.path, "w");
    if (f == 0) {
        return; /* it lasts as long as the program */
    }
    for (k = 0; k < emojis_n; ++k) {
        if (emojis_kept_tones.tone[k] != 0) {
            (void)fprintf(f, "%d %s\n", emojis_kept_tones.tone[k] - 1,
                          emojis_text[k]);
        }
    }
    (void)fclose(f);
}

unsigned long tg_gui_more_utf8(unsigned long index, char *out,
                               unsigned long size)
{
    int k = emojis_place(index);
    unsigned long n;

    if (k >= 0 && emojis_tone(index) != 0) { /* as it came */
        const char *whole =
            tg_mtproto_own_emoji((int)(index - TG_GUI_OWN_BASE), 0, 0);

        n = (unsigned long)strlen(whole);
        if (n >= size) {
            return 0UL;
        }
        strcpy(out, whole);
        return n;
    }
    if (k < 0) {
        return 0UL;
    }
    n = (unsigned char)emojis_text[k][-1];
    if (n >= size) {
        return 0UL;
    }
    memcpy(out, emojis_text[k], n);
    out[n] = '\0';
    return n;
}

/* ---- The pictures ---- */

static struct {
    int size;
    unsigned char *at[EMOJIS_MAX];
} emojis_kept[EMOJIS_SIZES];
static unsigned long emojis_held = 0UL;

static void emojis_forget(void)
{
    int s;
    int k;

    for (s = 0; s < EMOJIS_SIZES; ++s) {
        for (k = 0; k < emojis_n; ++k) {
            free(emojis_kept[s].at[k]);
            emojis_kept[s].at[k] = 0;
        }
        emojis_kept[s].size = 0;
    }
    emojis_held = 0UL;
}

/* The picture as it is packed: A R G B, EMOJIS_EDGE square. */
static int emojis_open(int place, unsigned char *argb)
{
    static unsigned char raw[1 + 256 * 4 + EMOJIS_EDGE * EMOJIS_EDGE];
    unsigned long at = emojis_u32(24UL + 4UL * (unsigned long)place);
    unsigned long in = emojis_u32(28UL + 4UL * (unsigned long)place) - at;
    unsigned long out = sizeof(raw);
    const unsigned char *px;
    int k;

    if (puff(raw, &out, emojis_bin + at, &in) != 0 ||
        out != 1UL + 4UL * raw[0] + EMOJIS_EDGE * EMOJIS_EDGE) {
        return 0;
    }
    px = raw + 1 + 4 * raw[0];
    for (k = 0; k < EMOJIS_EDGE * EMOJIS_EDGE; ++k) {
        memcpy(argb + 4 * k, raw + 1 + 4 * (px[k] < raw[0] ? px[k] : 0), 4);
    }
    return 1;
}

/* One pixel of the smaller picture: what lies under it, by how much. */
static void emojis_under(const unsigned char *from, int size, int x, int y,
                         unsigned char *out)
{
    unsigned long sum[4];
    unsigned long all = 0UL;
    int x0 = x * EMOJIS_EDGE;
    int y0 = y * EMOJIS_EDGE;
    int sy;
    int k;

    sum[0] = sum[1] = sum[2] = sum[3] = 0UL;
    for (sy = y0 / size; sy * size < y0 + EMOJIS_EDGE; ++sy) {
        int top = sy * size < y0 ? y0 : sy * size;
        int foot = (sy + 1) * size > y0 + EMOJIS_EDGE ? y0 + EMOJIS_EDGE
                                                      : (sy + 1) * size;
        int sx;

        for (sx = x0 / size; sx * size < x0 + EMOJIS_EDGE; ++sx) {
            int left = sx * size < x0 ? x0 : sx * size;
            int right = (sx + 1) * size > x0 + EMOJIS_EDGE
                            ? x0 + EMOJIS_EDGE
                            : (sx + 1) * size;
            unsigned long by = (unsigned long)((foot - top) * (right - left));
            const unsigned char *p = from + 4 * (sy * EMOJIS_EDGE + sx);

            all += by;
            by *= p[0];
            sum[0] += by;
            for (k = 1; k < 4; ++k) {
                sum[k] += by / 16UL * p[k];
            }
        }
    }
    out[0] = (unsigned char)((sum[0] + all / 2UL) / all);
    for (k = 1; k < 4; ++k) {
        unsigned long v = sum[0] >= 16UL ? sum[k] / (sum[0] / 16UL) : 0UL;

        out[k] = (unsigned char)(v > 255UL ? 255UL : v);
    }
}

/* From 0 at `from` to 256 at `to`. */
static int emojis_ramp(int v, int from, int to)
{
    v = (v - from) * 256 / (to - from);
    return v < 0 ? 0 : v > 256 ? 256 : v;
}

/* A picture's yellow skin in another tone: how much a colour is the skin's
   says how much of the tone it gets, as light as it was itself. The darkest
   take the brown of hair and beards with them, or they would be the same. */
static void emojis_dye(unsigned char *argb, int tone)
{
    static const unsigned char skin[EMOJIS_TONES][3] = {
        {0xfa, 0xdc, 0xbc}, {0xe0, 0xbb, 0x95}, {0xbf, 0x8f, 0x68},
        {0x9b, 0x64, 0x3d}, {0x59, 0x45, 0x39}};
    int k;
    int j;

    for (k = 0; k < EMOJIS_EDGE * EMOJIS_EDGE; ++k, argb += 4) {
        int r = argb[1];
        int g = argb[2];
        int b = argb[3];
        int much = 0;
        int light;

        if (argb[0] == 0 || r < g || g < b || r == b) {
            continue; /* not between red and yellow */
        }
        much = emojis_ramp(60 * (g - b) / (r - b), 10, 19);
        light = 256 - emojis_ramp(60 * (g - b) / (r - b), 51, 57);
        much = light < much ? light : much;
        light = emojis_ramp((r - b) * 100 / r, 40, 62);
        much = light < much ? light : much;
        light = emojis_ramp(r, 95, 150);
        much = light < much ? light : much;
        light = (30 * r + 59 * g + 11 * b) / 78; /* 256 = the skin's */
        light = light > 290 ? 290 : light;
        for (j = 1; j < 4; ++j) {
            int v = argb[j];
            int to = skin[tone - 1][j - 1] * light / 256;

            if (tone >= 4 && much < 128 && r < 140 && r - b > 20) {
                v = v * (tone == 5 ? 150 : 200) / 256;
            }
            to = to > 255 ? 255 : to;
            argb[j] = (unsigned char)((v * (256 - much) + to * much) / 256);
        }
    }
}

const unsigned char *emojis_toned_picture(int place, int tone, int size)
{
    static struct {
        short place;
        unsigned char tone;
        unsigned char size; /* 0 = nothing is here */
        unsigned char argb[4 * EMOJIS_EDGE * EMOJIS_EDGE];
    } kept[EMOJIS_TONED_KEEP];
    static unsigned char whole[4 * EMOJIS_EDGE * EMOJIS_EDGE];
    static int next = 0;
    int k;
    int x;

    emojis_init();
    if (tone < 1 || tone > EMOJIS_TONES || place < 0 || place >= emojis_n ||
        size < 4 || size > EMOJIS_EDGE) {
        return emojis_picture(place, size);
    }
    for (k = 0; k < EMOJIS_TONED_KEEP; ++k) {
        if (kept[k].size == size && kept[k].place == place &&
            kept[k].tone == tone) {
            return kept[k].argb;
        }
    }
    if (!emojis_open(place, whole)) {
        return 0;
    }
    emojis_dye(whole, tone);
    k = next;
    next = (next + 1) % EMOJIS_TONED_KEEP;
    kept[k].place = (short)place;
    kept[k].tone = (unsigned char)tone;
    kept[k].size = (unsigned char)size;
    for (x = 0; x < size * size; ++x) {
        emojis_under(whole, size, x % size, x / size, kept[k].argb + 4 * x);
    }
    return kept[k].argb;
}

const unsigned char *emojis_picture(int place, int size)
{
    static unsigned char whole[4 * EMOJIS_EDGE * EMOJIS_EDGE];
    unsigned long bytes = 4UL * (unsigned long)size * (unsigned long)size;
    unsigned char *out;
    int s;
    int x;
    int y;

    emojis_init();
    if (place < 0 || place >= emojis_n || size < 4 || size > EMOJIS_EDGE) {
        return 0;
    }
    for (s = 0; s < EMOJIS_SIZES; ++s) {
        if (emojis_kept[s].size == size || emojis_kept[s].size == 0) {
            break;
        }
    }
    if (s < EMOJIS_SIZES && emojis_kept[s].size == size &&
        emojis_kept[s].at[place] != 0) {
        return emojis_kept[s].at[place];
    }
    if (s == EMOJIS_SIZES || emojis_held + bytes > EMOJIS_KEEP) {
        emojis_forget();
        s = 0;
    }
    out = (unsigned char *)malloc(bytes);
    if (out == 0 || !emojis_open(place, whole)) {
        free(out);
        return 0;
    }
    if (size == EMOJIS_EDGE) {
        memcpy(out, whole, bytes);
    } else {
        for (y = 0; y < size; ++y) {
            for (x = 0; x < size; ++x) {
                emojis_under(whole, size, x, y, out + 4 * (y * size + x));
            }
        }
    }
    emojis_kept[s].size = size;
    emojis_kept[s].at[place] = out;
    emojis_held += bytes;
    return out;
}
