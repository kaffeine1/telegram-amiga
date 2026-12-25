/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "hashes.h"

#include "tg_locale.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define HASHES_CHIP_H 26
#define HASHES_PAD 10 /* beside the chips, and in them */
#define HASHES_GAP 6

int hashes_word(const char *words, char *tag, unsigned long size)
{
    unsigned long n = (unsigned long)strcspn(words, " \n");

    tag[0] = '\0';
    if (words[0] != '#' || n < 2UL) {
        return 0;
    }
    if (words[n + (unsigned long)strspn(words + n, " \n")] == '\0' &&
        strchr(words + 1, '#') == 0 && n <= size) {
        memcpy(tag, words + 1, (size_t)(n - 1UL));
        tag[n - 1UL] = '\0';
    }
    return 1;
}

static struct {
    char path[64];
    char tag[HASHES_KEPT][TG_GUI_MENTION_LEN]; /* with their sign */
    int count;
} hashes;

/* How many bytes of a hashtag's letter are at i, 0 = it is none. */
static unsigned long hashes_letter(const char *t, unsigned long len,
                                   unsigned long i)
{
    unsigned char c = i < len ? (unsigned char)t[i] : 0U;
    unsigned long index;

    if (c == 0U) {
        return 0UL;
    }
    if (tg_gui_emoji_pair_at(t, len, i, &index)) {
        return index >= TG_GUI_CYR_BASE &&
                       index < TG_GUI_CYR_BASE + TG_GUI_CYR_MAX
                   ? 2UL
                   : 0UL;
    }
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                   (c >= 'a' && c <= 'z') || c == '_' || c >= 0xc0U
               ? 1UL
               : 0UL;
}

/* The next hashtag from *i on, its sign at *from; *i is after it. 0 = there
   are no more. */
static int hashes_next(const char *t, unsigned long len, unsigned long *i,
                       unsigned long *from)
{
    int free = 1; /* a sign may stand here: no letter before it */

    while (*i < len) {
        unsigned long index;
        unsigned long n;

        if (t[*i] == '#' && free) {
            *from = (*i)++;
            while ((n = hashes_letter(t, len, *i)) != 0UL) {
                *i += n;
            }
            return 1;
        }
        free = hashes_letter(t, len, *i) == 0UL && t[*i] != '#' &&
               t[*i] != '/' && t[*i] != '&';
        *i += tg_gui_emoji_pair_at(t, len, *i, &index) ? 2UL : 1UL;
    }
    return 0;
}

static void hashes_put(const char *tag)
{
    int k;

    for (k = 0; k < hashes.count && strcmp(hashes.tag[k], tag) != 0; ++k) {
        ;
    }
    if (k == hashes.count) {
        hashes.count += hashes.count < HASHES_KEPT;
        k = hashes.count - 1;
    }
    memmove(hashes.tag[1], hashes.tag[0], (size_t)k * sizeof(hashes.tag[0]));
    strcpy(hashes.tag[0], tag);
}

static void hashes_save(void)
{
    FILE *f;
    int k;

    if (hashes.count == 0) {
        (void)remove(hashes.path);
        return;
    }
    (void)mkdir("data", 0777);
    f = fopen(hashes.path, "w");
    for (k = 0; f != 0 && k < hashes.count; ++k) {
        (void)fprintf(f, "%s\n", hashes.tag[k]);
    }
    if (f != 0) {
        (void)fclose(f);
    }
}

void hashes_load(const char *path)
{
    char line[TG_GUI_MENTION_LEN + 2];
    FILE *f = fopen(path, "r");

    sprintf(hashes.path, "%.63s", path);
    hashes.count = 0;
    while (f != 0 && hashes.count < HASHES_KEPT &&
           fgets(line, sizeof(line), f) != 0) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '#' && line[1] != '\0' &&
            strlen(line) < sizeof(hashes.tag[0])) {
            strcpy(hashes.tag[hashes.count++], line);
        }
    }
    if (f != 0) {
        (void)fclose(f);
    }
}

void hashes_note(const char *text)
{
    unsigned long len = (unsigned long)strlen(text);
    unsigned long i = 0UL;
    unsigned long from;
    int some = 0;

    while (hashes_next(text, len, &i, &from)) {
        char tag[TG_GUI_MENTION_LEN];
        unsigned long n = i - from;

        if (n < 2UL || n >= sizeof(tag)) {
            continue;
        }
        memcpy(tag, text + from, (size_t)n);
        tag[n] = '\0';
        if (tag[1 + strspn(tag + 1, "0123456789")] != '\0') {
            hashes_put(tag); /* a number alone is no hashtag */
            some = 1;
        }
    }
    if (some) {
        hashes_save();
    }
}

int hashes_typed(const char *text, int caret, int *start)
{
    unsigned long len = (unsigned long)strlen(text);
    unsigned long i = 0UL;
    unsigned long from;

    while (caret > 0 && hashes_next(text, len, &i, &from)) {
        if (i == (unsigned long)caret) {
            *start = (int)from;
            return caret - (int)from - 1;
        }
    }
    return -1;
}

int hashes_rows(dv_people *p, const char *begin)
{
    size_t n = strlen(begin);
    int count = 0;
    int k;

    for (k = 0; k < hashes.count && count < TG_GUI_MENTION_MAX; ++k) {
        if (strncmp(hashes.tag[k] + 1, begin, n) == 0 &&
            hashes.tag[k][1 + n] != '\0') {
            memset(&p->row[count], 0, sizeof(p->row[0]));
            strcpy(p->row[count++].name, hashes.tag[k]);
        }
    }
    return count;
}

void hashes_drop(const char *tag)
{
    int k;

    for (k = 0; k < hashes.count; ++k) {
        if (strcmp(hashes.tag[k], tag) == 0) {
            --hashes.count;
            memmove(hashes.tag[k], hashes.tag[k + 1],
                    (size_t)(hashes.count - k) * sizeof(hashes.tag[0]));
            hashes_save();
            return;
        }
    }
}

static const char *hashes_name(int place)
{
    return place == HASHES_CHAT   ? TG_STR(MSG_X_THIS_CHAT)
           : place == HASHES_MINE ? TG_STR(MSG_X_MY_MESSAGES)
                                  : TG_STR(MSG_X_PUBLIC_POSTS);
}

/* Each in its place: drawn, or the one at (px, py) looked for. */
static int hashes_lay(dv_canvas *c, int x, int y, int w, int first, int now,
                      int over, int draw, int px, int py, int *hit)
{
    int cx = HASHES_PAD;
    int at = 8;
    int k;

    for (k = first; k <= HASHES_POSTS; ++k) {
        const char *name = hashes_name(k);
        unsigned long n = (unsigned long)strlen(name);
        int chip = 2 * HASHES_PAD + dv_text_width(c, DV_FONT_BOLD, name, n);

        if (cx > HASHES_PAD && cx + chip > w - HASHES_PAD) {
            cx = HASHES_PAD;
            at += HASHES_CHIP_H + HASHES_GAP;
        }
        if (draw) {
            dv_round(c, x + cx, y + at, chip, HASHES_CHIP_H, 13, 13, 13, 13,
                     k == now || k == over ? DV_C_ACTIVE : DV_C_ICON,
                     k == now    ? 255
                     : k == over ? 60
                                 : 40);
            (void)dv_text(c, DV_FONT_BOLD,
                          k == now ? DV_C_ON : DV_C_ACTIVE_TEXT,
                          x + cx + HASHES_PAD,
                          y + at +
                              (HASHES_CHIP_H - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          name, n);
        }
        if (hit != 0 && px >= cx && px < cx + chip && py >= at &&
            py < at + HASHES_CHIP_H) {
            *hit = k;
        }
        cx += chip + HASHES_GAP;
    }
    return at + HASHES_CHIP_H + 9;
}

int hashes_strip(dv_canvas *c, int x, int y, int w, int first, int now,
                 int over, int draw)
{
    int h = hashes_lay(c, x, y, w, first, now, over, 0, 0, 0, 0);

    if (draw) {
        c->fill(c, x, y, w, h, DV_C_BG);
        (void)hashes_lay(c, x, y, w, first, now, over, 1, 0, 0, 0);
        c->fill(c, x, y + h - 1, w, 1, DV_C_LINE);
    }
    return h;
}

int hashes_strip_at(dv_canvas *c, int w, int first, int x, int y)
{
    int hit = -1;

    (void)hashes_lay(c, 0, 0, w, first, -1, -1, 0, x, y, &hit);
    return hit;
}
