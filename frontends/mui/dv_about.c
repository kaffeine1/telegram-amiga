/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * "About": a coloured head with the program's icon, its name and version,
 * what it is, who made it and who is thanked, each beside its sign, and a
 * card that opens the sources. It is a dv_ask of another look, as dv_love.c
 * is: the first answer is the card, the last the way out, and one between
 * them, when there is one, installs a newer version.
 */

#include "dv.h"
#include "png.h"
#include "tg_logo_data.h"

#include <stdlib.h>
#include <string.h>

#define ABOUT_W 524
#define ABOUT_HEAD 162
#define ABOUT_PAD 24
#define ABOUT_CARD 62
#define ABOUT_FOOT 48
#define ABOUT_MARK 38
#define ABOUT_ROW_GAP 12
#define ABOUT_LINE 3 /* between two lines, as dv_wrapped() has it */
#define ABOUT_CREST 84

/* The paragraphs of the text, in every language. */
#define ABOUT_INTRO 0
#define ABOUT_AUTHOR 1 /* and the address, on a line of its own */
#define ABOUT_HELPED 2
#define ABOUT_THANKS 3
#define ABOUT_TESTERS 4
#define ABOUT_SOURCES 5 /* and where, on a line of its own */
#define ABOUT_PARTS 6

static struct {
    char words[1400];
    char *part[ABOUT_PARTS];
    char *address; /* the second lines */
    char *place;
    const char *version;
    const char *newer; /* 0 = none is out */
} about;

/* Who is named stands out in the text. */
static const char *const about_names[] = {
    "Michele Dipace", "Javier de las Rivas", "Bohun", "Enrico Vidale",
    "Mirko \"CIP\" Cipolla"};

void dv_about_text(char *out, unsigned long size, const char *body,
                   const char *thanks)
{
    unsigned long more = (unsigned long)strlen(thanks) + 1UL;
    char *line;

    strncpy(out, body, size - 1UL);
    out[size - 1UL] = '\0';
    line = strstr(out, "Carlo Spadoni"); /* the icons here are not theirs */
    if (line != 0) {
        char *end = strchr(line, '\n');

        while (line > out && line[-1] != '\n') {
            --line;
        }
        if (end != 0) {
            memmove(line, end + 1, strlen(end + 1) + 1U);
        }
    }
    line = strstr(out, "Enrico Vidale");
    line = line != 0 ? strstr(line, "\n\n") : 0;
    if (line != 0 && strlen(out) + more < size) {
        memmove(line + more, line, strlen(line) + 1U);
        line[0] = '\n';
        memcpy(line + 1, thanks, (size_t)more - 1U);
    }
}

/* The lines of a paragraph become one: the box breaks it where it wants. */
static void about_flow(char *p)
{
    for (; *p != '\0'; ++p) {
        if (*p == '\n') {
            *p = ' ';
        }
    }
}

/* Its second line, cut off it; "" = it has none. */
static char *about_second(char *p)
{
    char *end = strchr(p, '\n');

    if (end == 0) {
        return p + strlen(p);
    }
    *end = '\0';
    return end + 1;
}

/* `text` is the paragraphs, an empty line between them; `answers` has the
   card's button first. 0 = the text is not as it is known: ask it plainly. */
int dv_about_set(dv_ask *a, const char *title, const char *version,
                 const char *newer, const char *text, const char *answers)
{
    char *p = about.words;
    int k;

    if (strlen(text) >= sizeof(about.words)) {
        return 0;
    }
    strcpy(about.words, text);
    for (k = 0; k < ABOUT_PARTS && p != 0; ++k) {
        about.part[k] = p;
        p = strstr(p, "\n\n");
        if (p != 0) {
            *p = '\0';
            p += 2;
        }
    }
    if (k < ABOUT_PARTS || p != 0) {
        return 0;
    }
    about.address = about_second(about.part[ABOUT_AUTHOR]);
    about.place = about_second(about.part[ABOUT_SOURCES]);
    for (k = 0; k < ABOUT_PARTS; ++k) {
        about_flow(about.part[k]);
    }
    p = about.part[ABOUT_SOURCES];
    p += strlen(p);
    while (p > about.part[ABOUT_SOURCES] && (p[-1] == ':' || p[-1] == ' ')) {
        *--p = '\0'; /* what follows is under it, not after it */
    }
    about.version = version;
    about.newer = newer;
    dv_ask_set(a, title, text, answers, 0);
    a->look = DV_ASK_ABOUT;
    a->enter = a->count > 2 ? 2 : a->count;
    a->w = ABOUT_W;
    return 1;
}

/* 1 = the word that starts at `at` is of someone's name. */
static int about_named(const char *text, unsigned long at)
{
    int k;

    for (k = 0; k < (int)(sizeof(about_names) / sizeof(about_names[0]));
         ++k) {
        const char *name = strstr(text, about_names[k]);

        if (name != 0 && at >= (unsigned long)(name - text) &&
            at < (unsigned long)(name - text) + strlen(about_names[k])) {
            return 1;
        }
    }
    return 0;
}

/* A text broken at its spaces, the names in it bold; its height. */
static int about_words(dv_canvas *c, int x, int y, int w, const char *text,
                       int paint)
{
    int line = c->height[DV_FONT_TEXT] + ABOUT_LINE;
    unsigned long at = 0UL;
    int down = 0;
    int along = 0;

    while (text[at] != '\0') {
        unsigned long n = 0UL;
        int bold = about_named(text, at);
        int font = bold ? DV_FONT_BOLD : DV_FONT_TEXT;
        int wide;

        while (text[at + n] != '\0' && text[at + n] != ' ') {
            ++n;
        }
        wide = dv_text_width(c, font, text + at, n);
        if (along > 0 && along + wide > w) {
            along = 0;
            down += line;
        }
        if (paint) {
            (void)dv_text(c, font, bold ? DV_C_BOLD : DV_C_FG, x + along,
                          y + down + c->ascent[DV_FONT_TEXT], text + at, n);
        }
        along += wide + dv_text_width(c, font, " ", 1UL);
        at += n;
        while (text[at] == ' ') {
            ++at;
        }
    }
    return down + line;
}

/* ---- Where everything is ---- */

/* The author's logo is at the right of the first two rows. */
static int about_text_w(int part)
{
    return ABOUT_W - 2 * ABOUT_PAD - ABOUT_MARK - 14 -
           (part <= ABOUT_HELPED ? TG_LOGO_W + 14 : 0);
}

static int about_row_h(dv_canvas *c, int part)
{
    int h = about_words(c, 0, 0, about_text_w(part), about.part[part], 0);

    if (part == ABOUT_AUTHOR) {
        h += c->height[DV_FONT_TEXT] + ABOUT_LINE;
    }
    return h > ABOUT_MARK ? h : ABOUT_MARK;
}

static int about_intro_y(const dv_ask *a)
{
    return ABOUT_HEAD + 16 + (a->count > 2 ? ABOUT_CARD + 14 : 0);
}

static int about_rows_y(dv_canvas *c, const dv_ask *a)
{
    return about_intro_y(a) + 16 +
           dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, ABOUT_W - 2 * ABOUT_PAD,
                      about.part[ABOUT_INTRO], 1, 0) *
               (c->height[DV_FONT_TEXT] + ABOUT_LINE);
}

static int about_sources_y(dv_canvas *c, const dv_ask *a)
{
    int y = about_rows_y(c, a);
    int k;

    for (k = ABOUT_AUTHOR; k < ABOUT_SOURCES; ++k) {
        y += about_row_h(c, k) + ABOUT_ROW_GAP;
    }
    return y + 2;
}

int dv_about_h(dv_canvas *c, const dv_ask *a)
{
    return about_sources_y(c, a) + ABOUT_CARD + ABOUT_FOOT;
}

void dv_about_place(dv_canvas *c, const dv_ask *a, int k, dv_cell *at)
{
    if (k < a->count - 1) {
        at->x = ABOUT_PAD - 8;
        at->w = a->w - 2 * at->x;
        at->y = k == 0 ? about_sources_y(c, a) : ABOUT_HEAD + 16;
        at->h = ABOUT_CARD;
        return;
    }
    at->w = dv_text_width(c, DV_FONT_BOLD, a->answer[k],
                          (unsigned long)strlen(a->answer[k])) + 40;
    at->h = 34;
    at->x = (a->w - at->w) / 2;
    at->y = dv_about_h(c, a) - 7 - at->h;
}

/* ---- The drawing ---- */

/* The icon with what one sees through it, alpha first: the reader puts a
   PNG over a grey, and over black and over white tell how much that is. */
static const unsigned char *about_crest(void)
{
    static unsigned char tile[4 * ABOUT_CREST * ABOUT_CREST];
    static int made; /* -1 = it cannot be read */
    unsigned char *black;
    unsigned char *white;
    unsigned long k;
    int n;
    int w = 0;
    int h = 0;

    if (made != 0) {
        return made > 0 ? tile : 0;
    }
    made = -1;
    black = png_over(dv_crest, dv_crest_size, 0, &w, &h);
    white = png_over(dv_crest, dv_crest_size, 255, &w, &h);
    if (black != 0 && white != 0 && w == ABOUT_CREST && h == ABOUT_CREST) {
        for (k = 0UL; k < ABOUT_CREST * ABOUT_CREST; ++k) {
            const unsigned char *b = black + 3UL * k;
            int alpha = 255 - (white[3UL * k] - b[0]);

            tile[4UL * k] = (unsigned char)alpha;
            for (n = 0; n < 3; ++n) {
                int v = alpha > 0 ? b[n] * 255 / alpha : 0;

                tile[4UL * k + 1UL + (unsigned long)n] =
                    (unsigned char)(v > 255 ? 255 : v);
            }
        }
        made = 1;
    }
    free(black);
    free(white);
    return made > 0 ? tile : 0;
}

static void about_disc(dv_canvas *c, int x, int y, int size,
                       unsigned long rgb, int alpha)
{
    int r = size / 2;

    dv_round(c, x, y, size, size, r, r, r, r, rgb, alpha);
}

/* The author's logo, its ink in the colour of the text. */
static void about_logo(dv_canvas *c, int x, int y)
{
    static unsigned char tile[4 * TG_LOGO_W * TG_LOGO_H];
    unsigned long rgb = DV_C_BOLD;
    unsigned char *p = tile;
    int px;
    int py;

    for (py = 0; py < TG_LOGO_H; ++py) {
        for (px = 0; px < TG_LOGO_W; ++px, p += 4) {
            int two = tg_logo_ink[py * TG_LOGO_STRIDE + px / 2];

            p[0] = (unsigned char)(17 * ((px & 1) != 0 ? two & 15 : two >> 4));
            p[1] = (unsigned char)(rgb >> 16);
            p[2] = (unsigned char)(rgb >> 8);
            p[3] = (unsigned char)rgb;
        }
    }
    c->argb(c, x, y, TG_LOGO_W, TG_LOGO_H, tile, TG_LOGO_W * 4);
}

static void about_centred(dv_canvas *c, int font, unsigned long rgb, int x,
                          int y, int w, const char *text)
{
    int n = dv_text_width(c, font, text, (unsigned long)strlen(text));

    n = n > w ? w : n;
    (void)dv_text_cut(c, font, rgb, x + (w - n) / 2, y + c->ascent[font],
                      text, w);
}

static void about_head(dv_canvas *c, const dv_ask *a, int x, int y)
{
    const unsigned char *crest = about_crest();
    int middle = x + a->w / 2;
    int k;

    for (k = 0; k < ABOUT_HEAD; ++k) {
        c->fill(c, x, y + k, a->w, 1,
                dv_between(0x35b4f2UL, 0x3f55c9UL, k, ABOUT_HEAD));
    }
    about_disc(c, x + 26, y + 18, 54, 0xffffffUL, 22);
    about_disc(c, x + 84, y + 78, 26, 0xffffffUL, 30);
    about_disc(c, x + a->w - 88, y + 30, 66, 0xffffffUL, 22);
    about_disc(c, x + a->w - 126, y + 14, 20, 0xffffffUL, 34);
    about_disc(c, middle - 53, y + 6, 106, 0xffffffUL, 60);
    about_disc(c, middle - 47, y + 12, 94, 0xffffffUL, 255);
    if (crest != 0) {
        c->argb(c, middle - ABOUT_CREST / 2, y + 17, ABOUT_CREST,
                ABOUT_CREST, crest, ABOUT_CREST * 4);
    }
    about_centred(c, DV_FONT_TITLE, 0xffffffUL, x + ABOUT_PAD, y + 112,
                  a->w - 2 * ABOUT_PAD, a->title);
    about_centred(c, DV_FONT_TEXT, 0xe4effcUL, x + ABOUT_PAD,
                  y + 115 + c->height[DV_FONT_TITLE],
                  a->w - 2 * ABOUT_PAD, about.version);
}

static void about_mark(dv_canvas *c, int icon, unsigned long rgb, int x,
                       int y)
{
    int size = dv_icon_size(icon);

    about_disc(c, x, y, ABOUT_MARK, rgb, 255);
    dv_icon(c, icon, x + (ABOUT_MARK - size) / 2,
            y + (ABOUT_MARK - size) / 2, 0xffffffUL);
}

static void about_row(dv_canvas *c, int part, int x, int y)
{
    static const struct {
        int icon;
        unsigned long rgb;
    } sign[ABOUT_PARTS] = {{0, 0UL},
                           {DV_ICON_PERSON, 0x3a9be8UL},
                           {DV_ICON_PEOPLE, 0x3fae5aUL},
                           {DV_ICON_HEART, 0xe5486fUL},
                           {DV_ICON_DEVICES, 0xf09a37UL},
                           {0, 0UL}};
    int h = about_row_h(c, part);
    int left = x + ABOUT_PAD + ABOUT_MARK + 14;
    int text = about_words(c, 0, 0, about_text_w(part), about.part[part], 0);
    int line = c->height[DV_FONT_TEXT] + ABOUT_LINE;

    about_mark(c, sign[part].icon, sign[part].rgb, x + ABOUT_PAD, y);
    if (part == ABOUT_AUTHOR) {
        text += line;
    }
    y += text < h ? (h - text) / 2 : 0;
    y += about_words(c, left, y, about_text_w(part), about.part[part], 1);
    if (part == ABOUT_AUTHOR) {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left,
                          y + c->ascent[DV_FONT_TEXT], about.address,
                          about_text_w(part));
    }
}

void dv_about_paint(dv_canvas *c, const dv_ask *a, int x, int y, int over)
{
    int last = a->count - 1;
    dv_cell at;
    int k;

    c->fill(c, x, y + ABOUT_HEAD, a->w, dv_about_h(c, a) - ABOUT_HEAD,
            DV_C_BG);
    about_head(c, a, x, y);
    if (last > 1) {
        dv_about_place(c, a, 1, &at);
        at.x += x;
        at.y += y;
        dv_place_card(c, &at, 0x2f9e4fUL, about.newer, 0, a->answer[1],
                      over == 2);
        about_mark(c, DV_ICON_SAVE, 0x2f9e4fUL, at.x + 12,
                   at.y + (at.h - ABOUT_MARK) / 2);
    }
    (void)dv_wrapped(c, DV_FONT_TEXT, DV_C_FG, x + ABOUT_PAD,
                     y + about_intro_y(a), a->w - 2 * ABOUT_PAD,
                     about.part[ABOUT_INTRO], 1, 1);
    k = y + about_rows_y(c, a);
    about_logo(c, x + a->w - ABOUT_PAD - TG_LOGO_W,
               k + (about_row_h(c, ABOUT_AUTHOR) + ABOUT_ROW_GAP +
                    about_row_h(c, ABOUT_HELPED) - TG_LOGO_H) / 2);
    about_row(c, ABOUT_AUTHOR, x, k);
    k += about_row_h(c, ABOUT_AUTHOR) + ABOUT_ROW_GAP;
    about_row(c, ABOUT_HELPED, x, k);
    k += about_row_h(c, ABOUT_HELPED) + ABOUT_ROW_GAP;
    about_row(c, ABOUT_THANKS, x, k);
    k += about_row_h(c, ABOUT_THANKS) + ABOUT_ROW_GAP;
    about_row(c, ABOUT_TESTERS, x, k);
    dv_about_place(c, a, 0, &at);
    at.x += x;
    at.y += y;
    dv_place_card(c, &at, 0x6e5bd6UL, about.part[ABOUT_SOURCES], about.place,
                  a->answer[0], over == 1);
    about_mark(c, DV_ICON_LINK, 0x6e5bd6UL, at.x + 12,
               at.y + (at.h - ABOUT_MARK) / 2);
    dv_about_place(c, a, last, &at);
    if (over == last + 1) {
        dv_round(c, x + at.x, y + at.y, at.w, at.h, 4, 4, 4, 4, DV_C_LIT,
                 255);
    }
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + at.x + 20,
                      y + at.y + (at.h - c->height[DV_FONT_BOLD]) / 2 +
                          c->ascent[DV_FONT_BOLD],
                      a->answer[last], at.w - 36);
}
