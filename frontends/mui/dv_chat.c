/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The open chat as Telegram Desktop draws it: the header, and the messages
 * in bubbles that join when one person writes several in a row, with the
 * dates between them. dv_message() both measures and draws one, so the two
 * can never disagree.
 */

#include "dv.h"
#include "stranger.h"
#include "dv_pictures.h"
#include "tags.h"

#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_text_style.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DV_JOIN_MINUTES 15
#define DV_LINES_MAX 512
#define DV_PHOTO_MIN 100
#define DV_STICKER_W 256
#define DV_REPLY_H 42
#define DV_REPLY_GAP 5
#define DV_CHIP_H 26
#define DV_CHIP_GAP 4
#define DV_CHIP_FACE 20
#define DV_CHIP_FACE_STEP 14 /* they overlap */
#define DV_FILE_ROUND 44 /* the circle that stands for a file */
#define DV_FILE_THUMB 72 /* or its picture, when it has one */
#define DV_FILE_SKIP 10
#define DV_FILE_GAP 8    /* between two files of one message */
#define DV_FILE_MIN_W 220
#define DV_PLAY 44
#define DV_SERVICE_TOP 10
#define DV_UNREAD_H 32
#define DV_UNREAD_GAP 8
#define DV_TEXT_UNREAD TG_STR(MSG_M_UNREAD)
#define DV_SERVICE_PAD_X 12

#define DV_ST_BOLD 1
#define DV_ST_ITALIC 2
#define DV_ST_CODE 4
#define DV_ST_STRIKE 8
#define DV_ST_LINK 16
#define DV_ST_URL 1024 /* a line that starts inside a bare address */
#define DV_ST_UNDER 32
#define DV_ST_SPOILER 64
#define DV_ST_QUOTE 128

/* The room a quote of the text takes beside its lines, over and under. */
#define DV_CITE_LEFT 10
#define DV_CITE_RIGHT 20
#define DV_CITE_PAD 3
#define DV_CITE_SKIP 3

typedef struct dv_line {
    unsigned long from;
    unsigned long len;
    int style; /* in force where it starts */
    int w;    /* with a quote's room at its left */
    int x;    /* ...which is this */
    int y;    /* under the first line's top, quotes and all */
    int cite; /* the quote it is in, counted from 1 */
} dv_line;

typedef struct dv_ink {
    unsigned long text;
    unsigned long link;
    unsigned long mono;
    unsigned long under; /* the bubble, for what covers a spoiler */
    int open;            /* the spoilers show */
} dv_ink;

/* One thread, one message at a time. */
static dv_line dv_lines[DV_LINES_MAX];
static int dv_lines_h; /* all of them */

/* The link under the mouse, in the text it is in. */
static const char *dv_hot_text;
static unsigned long dv_hot_from;
static unsigned long dv_hot_to;

/* The words selected, in the same way. */
static const char *dv_sel_text;
static unsigned long dv_sel_from;
static unsigned long dv_sel_to;

/* A look for the character at a place: it goes where the words are drawn,
   with a canvas that draws nothing. */
static struct {
    int on;
    int x;
    int y;
    const char *text; /* found: in this text, */
    unsigned long at; /* this one */
    int kind;         /* or something with a place of its own */
    int words;        /* 1 = the place between characters nearest to it, */
    const char *near; /* in this text, 0 = the one on its line */
} dv_probe;

/* Something to click is drawn there. */
static void dv_probe_cell(int kind, unsigned long at, int x, int y, int w,
                          int h)
{
    if (dv_probe.on && dv_probe.x >= x && dv_probe.x < x + w &&
        dv_probe.y >= y && dv_probe.y < y + h) {
        dv_probe.kind = kind;
        dv_probe.at = at;
    }
}

/* ---- Text with styles ---- */

static int dv_style_bit(char mark)
{
    switch (mark) {
    case TG_TEXT_MARKER_BOLD: return DV_ST_BOLD;
    case TG_TEXT_MARKER_ITALIC: return DV_ST_ITALIC;
    case TG_TEXT_MARKER_CODE: return DV_ST_CODE;
    case TG_TEXT_MARKER_STRIKE: return DV_ST_STRIKE;
    case TG_TEXT_MARKER_LINK: return DV_ST_LINK;
    case TG_TEXT_MARKER_UNDERLINE: return DV_ST_UNDER;
    case TG_TEXT_MARKER_SPOILER: return DV_ST_SPOILER;
    case TG_TEXT_MARKER_QUOTE: return DV_ST_QUOTE;
    default: return 0; /* a note's mark says nothing about style */
    }
}

/* All of a text is in this font, 0 = as its styles say. */
static int dv_one_font;

static int dv_style_font(int style)
{
    return dv_one_font != 0 ? dv_one_font
           : (style & DV_ST_CODE) != 0 ? DV_FONT_MONO
           : (style & DV_ST_BOLD) != 0 ? DV_FONT_BOLD
           : (style & DV_ST_ITALIC) != 0 ? DV_FONT_ITALIC
                                         : DV_FONT_TEXT;
}

/* The text without the addresses of links with words of their own: the
   words are blue, as on the desktop, and a click has the address. */
unsigned long dv_shown_len(const char *text)
{
    const char *p;

    for (p = text; *p != '\0'; ++p) {
        if (*p == TG_TEXT_MARKER_NOTE && p[1] == '[' && p > text &&
            p[-1] == '\n') {
            return (unsigned long)(p - text) - 1UL;
        }
    }
    return (unsigned long)(p - text);
}

/* The length of an address from p on, without the sentence's full stop. */
static unsigned long dv_url_rest(const char *p, unsigned long left)
{
    unsigned long n = 0UL;

    while (n < left && (unsigned char)p[n] > ' ' &&
           !TG_TEXT_IS_MARKER(p[n])) {
        ++n;
    }
    while (n > 0UL && strchr(".,;:!?)'\"", p[n - 1UL]) != 0) {
        --n;
    }
    return n;
}

/* "@name" of someone on Telegram; 0 = not one. */
static unsigned long dv_mention_len(const char *p, unsigned long left)
{
    unsigned long n = 1UL;

    if (left < 5UL || p[0] != '@' ||
        !((p[1] >= 'a' && p[1] <= 'z') || (p[1] >= 'A' && p[1] <= 'Z'))) {
        return 0UL;
    }
    while (n < left && ((p[n] >= 'a' && p[n] <= 'z') ||
                        (p[n] >= 'A' && p[n] <= 'Z') ||
                        (p[n] >= '0' && p[n] <= '9') || p[n] == '_')) {
        ++n;
    }
    return n >= 5UL && n <= 33UL ? n : 0UL;
}

static int dv_word_char(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') || ch == '_';
}

/* "#word": letters and digits, and not digits alone; 0 = not one. */
static unsigned long dv_tag_len(const char *p, unsigned long left)
{
    unsigned long n = 1UL;
    int letters = 0;

    while (n < left &&
           (dv_word_char(p[n]) || (unsigned char)p[n] >= 0xc0U)) {
        letters |= p[n] < '0' || p[n] > '9';
        ++n;
    }
    return letters && n <= 64UL ? n : 0UL;
}

/* The chat drawn is a bot's: "/word" in it is a command. */
static int dv_commands;

static unsigned long dv_command_len(const char *p, unsigned long left)
{
    unsigned long n = 1UL;

    while (n < left && dv_word_char(p[n])) {
        ++n;
    }
    if (n > 1UL && n < left && p[n] == '@') { /* the bot meant, by name */
        n += dv_mention_len(p + n, left - n);
    }
    return n > 1UL && n <= 64UL && (n == left || p[n] != '/') ? n : 0UL;
}

/* The length of a bare address that starts at p, 0 = none. */
static unsigned long dv_url_len(const char *p, unsigned long left)
{
    static const char *const heads[] = {"https://", "http://", "www.",
                                        "t.me/"};
    int k;

    if (left > 1UL && p[0] == '#') {
        return dv_tag_len(p, left);
    }
    if (left > 1UL && p[0] == '/') {
        return dv_commands ? dv_command_len(p, left) : 0UL;
    }
    for (k = 0; k < 4; ++k) {
        unsigned long h = (unsigned long)strlen(heads[k]);

        if (left > h && strncmp(p, heads[k], (size_t)h) == 0) {
            break;
        }
    }
    return k == 4 ? dv_mention_len(p, left) : dv_url_rest(p, left);
}

/* 1 when a bare address that starts before `at` goes on past it. */
static int dv_url_cut(const char *text, unsigned long at, unsigned long len)
{
    unsigned long i = at;

    while (i > 0UL && (unsigned char)text[i - 1UL] > ' ') {
        --i;
    }
    for (; i < at; ++i) {
        unsigned long n = dv_url_len(text + i, len - i);

        if (n != 0UL) {
            return i + n > at;
        }
    }
    return 0;
}

/* What covers a hidden text: dust, always the same in the same place. */
static void dv_dust(dv_canvas *c, int x, int y, int w, int h,
                    unsigned long ink)
{
    unsigned long seed = 40503UL;
    int n = w * h / 11;

    while (n-- > 0 && w > 1 && h > 1) {
        int dx;
        int dy;

        seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
        dx = (int)((seed >> 12) % (unsigned long)(w - 1));
        seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
        dy = (int)((seed >> 12) % (unsigned long)(h - 1));
        dv_blend(c, x + dx, y + dy, 1 + (n % 3 == 0), 1 + (n % 5 == 0), ink,
                 110 + n % 4 * 45);
    }
}

/* Measures text[from..to) in the style at *style, which moves on with it,
   and draws it when ink is given. */
static int dv_styled(dv_canvas *c, const char *text, unsigned long from,
                     unsigned long to, int *style, int x, int base,
                     const dv_ink *ink)
{
    unsigned long i = from;
    unsigned long run = from;
    unsigned long url_to = 0UL;
    int at = x;

    if ((*style & DV_ST_URL) != 0) {
        *style &= ~DV_ST_URL;
        url_to = from + dv_url_rest(text + from, to - from);
        i = url_to;
    }
    for (;;) {
        int mark = i < to && TG_TEXT_IS_MARKER(text[i]);
        unsigned long url = 0UL;

        if (i < to && !mark && i >= url_to &&
            (i == 0UL || (unsigned char)text[i - 1UL] <= ' ' ||
             text[i - 1UL] == '(' || TG_TEXT_IS_MARKER(text[i - 1UL]))) {
            url = dv_url_len(text + i, to - i);
        }
        if (i >= to || mark || url != 0UL || (url_to != 0UL && i == url_to)) {
            if (i > run) {
                int font = dv_style_font(*style);
                int w;

                if (ink != 0) {
                    int link = (*style & DV_ST_LINK) != 0 || i <= url_to;

                    if (text == dv_sel_text && run < dv_sel_to &&
                        i > dv_sel_from) {
                        int x0 = run < dv_sel_from
                                     ? dv_text_width(c, font, text + run,
                                                     dv_sel_from - run)
                                     : 0;
                        int x1 = dv_text_width(
                            c, font, text + run,
                            (i < dv_sel_to ? i : dv_sel_to) - run);

                        dv_blend(c, at + x0, base - c->ascent[DV_FONT_TEXT],
                                 x1 - x0, c->height[DV_FONT_TEXT],
                                 DV_C_ACTIVE, 90);
                    }
                    w = dv_text(c, font,
                                link ? ink->link
                                : (*style & DV_ST_CODE) != 0 ? ink->mono
                                                             : ink->text,
                                at, base, text + run, i - run);
                    if ((*style & DV_ST_STRIKE) != 0) {
                        c->fill(c, at, base - c->ascent[font] / 3, w, 1,
                                ink->text);
                    }
                    if ((*style & DV_ST_UNDER) != 0) {
                        c->fill(c, at, base + 2, w, 1, ink->text);
                    }
                    if (link && text == dv_hot_text && run >= dv_hot_from &&
                        i <= dv_hot_to) {
                        c->fill(c, at, base + 2, w, 1, ink->link);
                    }
                    if (dv_probe.words) {
                        unsigned long next = run;
                        int left = at;

                        while (next < i) {
                            int right;

                            next += tg_gui_text_unit_len(text, i, next);
                            right = at + dv_text_width(c, font, text + run,
                                                       next - run);
                            if (dv_probe.x < (left + right) / 2) {
                                break;
                            }
                            dv_probe.at = next;
                            left = right;
                        }
                    } else if (dv_probe.on && dv_probe.x >= at &&
                               dv_probe.x < at + w) {
                        unsigned long to_there = run;

                        dv_probe.text = text;
                        do { /* the last one that starts before it */
                            dv_probe.at = to_there;
                            to_there += tg_gui_text_unit_len(text, i,
                                                             to_there);
                        } while (to_there < i &&
                                 at + dv_text_width(c, font, text + run,
                                                    to_there - run) <=
                                     dv_probe.x);
                    }
                    if ((*style & DV_ST_SPOILER) != 0 && !ink->open) {
                        c->fill(c, at, base - c->ascent[font], w,
                                c->height[font], ink->under);
                        dv_dust(c, at, base - c->ascent[font] + 1, w,
                                c->height[font] - 2, ink->text);
                    }
                } else {
                    w = dv_text_width(c, font, text + run, i - run);
                }
                at += w;
            }
            run = i;
            if (i >= to) {
                break;
            }
            if (mark) {
                int bit = dv_style_bit(text[i]);

                *style ^= bit;
                ++i;
                /* "[1]" after a link's words is the console's way */
                if (bit == DV_ST_LINK && (*style & DV_ST_LINK) == 0 &&
                    i + 2UL < to && text[i] == '[' && text[i + 2UL] == ']') {
                    i += 3UL;
                }
                run = i;
                url_to = 0UL;
                continue;
            }
            if (url != 0UL) {
                url_to = i + url;
                i = url_to;
                continue;
            }
            url_to = 0UL;
        }
        i += tg_gui_text_unit_len(text, to, i);
    }
    return at - x;
}

/* Whether the line that starts there is one of a quote; *opens = it is the
   first of it. */
static int dv_cites(const char *text, unsigned long at, unsigned long len,
                    int style, int *opens)
{
    *opens = 0;
    for (; at < len && TG_TEXT_IS_MARKER(text[at]); ++at) {
        if (text[at] == TG_TEXT_MARKER_QUOTE) {
            style ^= DV_ST_QUOTE;
            *opens = (style & DV_ST_QUOTE) != 0;
        }
    }
    return (style & DV_ST_QUOTE) != 0;
}

/* Breaks text[from..len) into dv_lines at `max` pixels. */
static int dv_wrap(dv_canvas *c, const char *text, unsigned long from,
                   unsigned long len, int max)
{
    unsigned long i = from;
    int lh = c->height[dv_one_font != 0 ? dv_one_font : DV_FONT_TEXT];
    int all = max;
    int cites = 0;
    int in = 0; /* the line before is one of a quote */
    int y = 0;
    int style = 0;
    int n = 0;

    while (i < len && n < DV_LINES_MAX) {
        dv_line *line = &dv_lines[n];
        unsigned long end = i;  /* what the line holds so far */
        int end_style = style;
        int w = 0;

        int opens;
        int cite = dv_cites(text, i, len, style, &opens);

        if (in && (!cite || opens)) {
            y += DV_CITE_PAD + DV_CITE_SKIP;
        }
        if (cite && (!in || opens)) {
            y += DV_CITE_PAD + (n > 0 ? DV_CITE_SKIP : 0);
            ++cites;
        }
        in = cite;
        max = cite ? all - DV_CITE_LEFT - DV_CITE_RIGHT : all;
        line->from = i;
        line->style = style;
        line->x = cite ? DV_CITE_LEFT : 0;
        line->y = y;
        line->cite = cite ? cites : 0;
        y += lh;
        for (;;) {
            unsigned long word = end;
            int word_style = end_style;
            int ww;

            while (word < len && text[word] == ' ') {
                ++word;
            }
            while (word < len && text[word] != ' ' && text[word] != '\n') {
                ++word;
            }
            if (word == end) {
                break;
            }
            ww = dv_styled(c, text, end, word, &word_style, 0, 0, 0);
            if (w + ww > max && end > i) {
                break;
            }
            if (w + ww > max) { /* one long word: as much as fits */
                unsigned long at = i;
                int s = style;

                word = i;
                ww = 0;
                while (at < len) {
                    unsigned long unit = tg_gui_text_unit_len(text, len, at);
                    int uw = dv_styled(c, text, at, at + unit, &s, 0, 0, 0);

                    if (ww + uw > max && at > i) {
                        break;
                    }
                    ww += uw;
                    at += unit;
                    word = at;
                    word_style = s;
                }
                end = word;
                end_style = word_style |
                            (dv_url_cut(text, end, len) ? DV_ST_URL : 0);
                w = ww;
                break;
            }
            w += ww;
            end = word;
            end_style = word_style;
        }
        line->len = end - i;
        line->w = w + (cite ? DV_CITE_LEFT + DV_CITE_RIGHT : 0);
        ++n;
        style = end_style;
        if (end < len && text[end] == '\n') {
            ++end;
        } else {
            while (end < len && text[end] == ' ') {
                ++end;
            }
            if (end < len && text[end] == '\n') {
                ++end;
            }
        }
        i = end;
    }
    dv_lines_h = y + (in ? DV_CITE_PAD : 0);
    return n;
}

int dv_text_block_in(dv_canvas *c, int font, unsigned long rgb,
                     unsigned long link, int x, int y, int w,
                     const char *text, int draw)
{
    dv_ink ink;
    int lines;
    int k;

    dv_one_font = font;
    lines = dv_wrap(c, text, 0UL, dv_shown_len(text), w);
    memset(&ink, 0, sizeof(ink));
    ink.text = rgb;
    ink.link = link;
    ink.mono = rgb;
    for (k = 0; draw && k < lines; ++k) {
        int style = dv_lines[k].style;
        int top = y + dv_lines[k].y;

        if (dv_probe.on && (dv_probe.y < top ||
                            dv_probe.y >= top + c->height[font])) {
            continue; /* the place looked for is in another line */
        }
        (void)dv_styled(c, text, dv_lines[k].from,
                        dv_lines[k].from + dv_lines[k].len, &style,
                        x + dv_lines[k].x, top + c->ascent[font], &ink);
        if (dv_lines[k].cite != 0 && !dv_probe.on) {
            c->fill(c, x, top, 3, c->height[font], rgb);
        }
    }
    dv_one_font = 0;
    return lines > 0 ? dv_lines_h : 0;
}

int dv_text_block(dv_canvas *c, unsigned long rgb, unsigned long link, int x,
                  int y, int w, const char *text, int draw)
{
    return dv_text_block_in(c, DV_FONT_TEXT, rgb, link, x, y, w, text, draw);
}

int dv_text_block_width(dv_canvas *c, int w, const char *text)
{
    int lines = dv_wrap(c, text, 0UL, (unsigned long)strlen(text), w);
    int most = 0;
    int k;

    for (k = 0; k < lines; ++k) {
        most = dv_lines[k].w > most ? dv_lines[k].w : most;
    }
    return most;
}

/* ---- One message ---- */

/* A group shows who wrote: name and picture. */
/* On the right, in green: one's own, but for a channel's posts, which are
   the channel's whoever wrote them. */
#define DV_OUT(m) ((m)->is_own && !(m)->is_post)

/* The chat shows who wrote; beside a channel's posts there is no picture. */
static int dv_faces(const tg_gui_state *state)
{
    return (state->channel & TG_GUI_CHANNEL_BROADCAST) != 0 ? 0
           : state->open_chat_valid ? state->open_chat.is_group
           : state->selected_chat >= 0 &&
                     state->selected_chat < state->chat_count
               ? state->chats[state->selected_chat].is_group
               : 0;
}

static int dv_minutes(const tg_gui_message *m)
{
    const char *t = m->clock[0] != '\0' ? m->clock : m->time;

    if (t[0] < '0' || t[0] > '9' || t[1] < '0' || t[1] > '9' || t[2] != ':' ||
        t[3] < '0' || t[3] > '9' || t[4] < '0' || t[4] > '9') {
        return -1;
    }
    return ((t[0] - '0') * 10 + t[1] - '0') * 60 + (t[3] - '0') * 10 + t[4] -
           '0';
}

/* b goes on where a stopped: the same person, a few minutes later. */
static int dv_joined(const tg_gui_message *a, const tg_gui_message *b)
{
    int ma = dv_minutes(a);
    int mb = dv_minutes(b);

    return !a->is_system && !b->is_system && DV_OUT(a) == DV_OUT(b) &&
           a->day == b->day && !a->is_post && !b->is_post &&
           (DV_OUT(a) || (a->from_id_hi == b->from_id_hi &&
                          a->from_id_lo == b->from_id_lo &&
                          strcmp(a->sender, b->sender) == 0)) &&
           ma >= 0 && mb >= ma && mb - ma < DV_JOIN_MINUTES;
}

static void dv_photo_size(const tg_gui_message *m, int max, int *w, int *h)
{
    unsigned long sw = m->photo_width != 0UL ? m->photo_width : 320UL;
    unsigned long sh = m->photo_height != 0UL ? m->photo_height : 240UL;

    if (tg_gui_message_is_sticker_still(m)) { /* never made bigger */
        unsigned long edge = sw > sh ? sw : sh;
        unsigned long most = max < DV_STICKER_W ? (unsigned long)max
                                                : (unsigned long)DV_STICKER_W;

        most = edge < most ? edge : most;
        *w = (int)(sw * most / edge);
        *h = (int)(sh * most / edge);
        *w = *w < 1 ? 1 : *w;
        *h = *h < 1 ? 1 : *h;
        return;
    }
    if (m->round) {
        *w = *h = max < DV_DISC_MAX ? max : DV_DISC_MAX;
        return;
    }
    *w = max;
    *h = (int)(sh * (unsigned long)max / sw);
    if (sw < (unsigned long)max && sh < (unsigned long)DV_MSG_MAX_W) {
        *w = (int)sw;
        *h = (int)sh;
    } else if (*h > DV_MSG_MAX_W) {
        *h = DV_MSG_MAX_W;
        *w = (int)(sw * (unsigned long)DV_MSG_MAX_W / sh);
    }
    if (*w < DV_PHOTO_MIN) {
        *w = DV_PHOTO_MIN;
    }
    if (*h < DV_PHOTO_MIN) {
        *h = DV_PHOTO_MIN;
    }
}

/* Who reacted on chip `item`, small faces from x on; their width. bubble is
   what the chip lies on, the ring that parts one face from the next. */
static int dv_chip_faces(dv_canvas *c, const tg_reactions *all, int item,
                         int x, int y, unsigned long bubble,
                         unsigned long tint, int alpha, int draw)
{
    unsigned long hi;
    unsigned long lo;
    int at;
    int n = 0;
    int k;

    for (k = 0; k < (int)all->recent_count; ++k) {
        if (!tg_reactions_recent(all, k, &at, &hi, &lo) || at != item) {
            continue;
        }
        if (draw) {
            if (n > 0) {
                int d = DV_CHIP_FACE + 4;

                dv_round(c, x - 2, y - 2, d, d, d / 2, d / 2, d / 2, d / 2,
                         bubble, 255);
                dv_round(c, x - 2, y - 2, d, d, d / 2, d / 2, d / 2, d / 2,
                         tint, alpha);
            }
            dv_userpic(c, x, y, DV_CHIP_FACE, (int)(lo & 7UL), "", hi, lo);
        }
        x += DV_CHIP_FACE_STEP;
        ++n;
    }
    return n > 0 ? DV_CHIP_FACE + (n - 1) * DV_CHIP_FACE_STEP : 0;
}

static int dv_chip_text(const tg_reaction *r, int faces, char *out)
{
    unsigned long count = tg_reaction_count(r);
    int n = dv_reaction_pair(r, out);

    out[n] = '\0';
    if (!faces) {
        sprintf(out + n, " %lu", count);
    }
    return (int)strlen(out);
}

/* The time row in two parts: how many saw a channel's post (there is an eye
   before it), and "edited" with the time. The comments the row speaks of
   have a strip of their own. */
static void dv_time_parts(const tg_gui_message *m, char *views, char *rest)
{
    const char *p = strstr(m->time, "  ");
    const char *q;

    views[0] = '\0';
    if (m->has_views && p != 0 && p - m->time < 16) {
        memcpy(views, m->time, (size_t)(p - m->time));
        views[p - m->time] = '\0';
    }
    for (p = m->time; (q = strstr(p, "  ")) != 0; p = q + 2) {
        ;
    }
    strcpy(rest, p);
}

#define DV_REST_MAX (TG_GUI_MSG_TIME_MAX + TG_GUI_NAME_MAX + 8)
#define DV_EFFECT_SIZE 14
#define DV_EFFECT_W 18

static unsigned long (*dv_effect)(const tg_gui_message *m) = 0;

void dv_chat_effects(unsigned long (*face)(const tg_gui_message *m))
{
    dv_effect = face;
}

static unsigned long dv_effect_of(const tg_gui_message *m)
{
    return dv_effect != 0 && (m->effect_hi | m->effect_lo) != 0UL
               ? dv_effect(m) : 0UL;
}

/* Who signed a post, as much of the name as a time may be wide with, then
   ", " and `rest`; `out` as long as all of it. */
#define DV_SIGN_MAX 144
static void dv_signed(dv_canvas *c, const tg_gui_message *m, char *rest)
{
    char name[TG_GUI_NAME_MAX + 4];
    unsigned long n = (unsigned long)strlen(m->author);
    int room = DV_SIGN_MAX - dv_text_width(c, DV_FONT_TEXT, rest,
                                           (unsigned long)strlen(rest));

    if (n == 0UL) {
        return;
    }
    memcpy(name, m->author, (size_t)n + 1U);
    if (dv_text_width(c, DV_FONT_TEXT, name, n) > room) {
        while (n > 0UL && dv_text_width(c, DV_FONT_TEXT, name, n) + 12 >
                              room) {
            n -= n > 1UL && TG_GUI_PAIR_PREFIX(name[n - 2UL]) ? 2UL : 1UL;
        }
        strcpy(name + n, "...");
    }
    n = (unsigned long)strlen(name);
    memmove(rest + n + 2UL, rest, strlen(rest) + 1U);
    memcpy(rest, name, (size_t)n);
    memcpy(rest + n, ", ", 2U);
}

int dv_time_views_at(dv_canvas *c, const tg_gui_message *m, int back)
{
    char views[16];
    char rest[DV_REST_MAX];
    int w = DV_OUT(m) && m->read_state != TG_GUI_READ_NONE
                ? dv_icon_size(DV_ICON_CHECKS) + 3
                : 0;

    dv_time_parts(m, views, rest);
    dv_signed(c, m, rest);
    w += dv_text_width(c, DV_FONT_TEXT, rest, (unsigned long)strlen(rest));
    return views[0] != '\0' && back > w + 4 &&
           back <= w + 11 + dv_icon_size(DV_ICON_EYE) +
                       dv_text_width(c, DV_FONT_TEXT, views,
                                     (unsigned long)strlen(views));
}

static int dv_time_width(dv_canvas *c, const tg_gui_message *m)
{
    char views[16];
    char rest[DV_REST_MAX];
    int w;

    dv_time_parts(m, views, rest);
    dv_signed(c, m, rest);
    w = dv_text_width(c, DV_FONT_TEXT, rest, (unsigned long)strlen(rest));
    if (views[0] != '\0') {
        w += dv_icon_size(DV_ICON_EYE) + 3 + 8 +
             dv_text_width(c, DV_FONT_TEXT, views,
                           (unsigned long)strlen(views));
    }
    if (DV_OUT(m) && m->read_state != TG_GUI_READ_NONE) {
        w += dv_icon_size(DV_ICON_CHECKS) + 3;
    }
    return w + (dv_effect_of(m) != 0UL ? DV_EFFECT_W : 0);
}

/* A little clock: not on Telegram yet. */
static void dv_wait_paint(dv_canvas *c, int x, int y, unsigned long rgb)
{
    c->fill(c, x + 3, y, 5, 1, rgb);
    c->fill(c, x + 3, y + 10, 5, 1, rgb);
    c->fill(c, x, y + 3, 1, 5, rgb);
    c->fill(c, x + 10, y + 3, 1, 5, rgb);
    c->fill(c, x + 1, y + 1, 2, 2, rgb);
    c->fill(c, x + 8, y + 1, 2, 2, rgb);
    c->fill(c, x + 1, y + 8, 2, 2, rgb);
    c->fill(c, x + 8, y + 8, 2, 2, rgb);
    c->fill(c, x + 5, y + 2, 1, 4, rgb);
    c->fill(c, x + 5, y + 5, 3, 1, rgb);
}

static void dv_time_paint(dv_canvas *c, const tg_gui_message *m, int right,
                          int base, unsigned long rgb, unsigned long tick)
{
    char views[16];
    char rest[DV_REST_MAX];
    int x = right - dv_time_width(c, m);
    unsigned long effect = dv_effect_of(m);

    dv_time_parts(m, views, rest);
    dv_signed(c, m, rest);
    if (effect != 0UL) {
        dv_emoji_at(c, effect, x, base - DV_EFFECT_SIZE + 3, DV_EFFECT_SIZE);
        dv_probe_cell(DV_SPOT_EFFECT, 0UL, x - 2, base - DV_EFFECT_SIZE,
                      DV_EFFECT_W, DV_EFFECT_SIZE + 5);
        x += DV_EFFECT_W;
    }
    if (views[0] != '\0') {
        int size = dv_icon_size(DV_ICON_EYE);

        dv_icon(c, DV_ICON_EYE, x, base - size + 3, rgb);
        x += size + 3;
        x += dv_text(c, DV_FONT_TEXT, rgb, x, base, views,
                     (unsigned long)strlen(views)) + 8;
    }
    if (DV_OUT(m) && m->read_state != TG_GUI_READ_NONE) {
        int icon = m->read_state == TG_GUI_READ_SEEN ? DV_ICON_CHECKS
                                                     : DV_ICON_CHECK;

        if (m->read_state == TG_GUI_READ_WAITING) {
            dv_wait_paint(c, right - dv_icon_size(DV_ICON_CHECKS) + 2,
                          base - 9, tick);
        } else {
            dv_icon(c, icon, right - dv_icon_size(DV_ICON_CHECKS), base - 9,
                    tick);
        }
    }
    (void)dv_text(c, DV_FONT_TEXT, rgb, x, base, rest,
                  (unsigned long)strlen(rest));
}

/* The length of the word a label starts with, 0 = none of those known. */
static unsigned long dv_label_word(const char *p, int *named)
{
    const char *whole[3];
    const char *words[6];
    unsigned long n;
    unsigned int k;

    whole[0] = TG_STR(MSG_S_LBL_PHOTO);
    whole[1] = TG_STR(MSG_S_LBL_LOCATION);
    whole[2] = TG_STR(MSG_S_LBL_MEDIA);
    words[0] = TG_STR(MSG_S_W_STICKER);
    words[1] = TG_STR(MSG_S_W_GIF);
    words[2] = TG_STR(MSG_S_W_VIDEO);
    words[3] = TG_STR(MSG_S_W_VOICE);
    words[4] = TG_STR(MSG_S_W_AUDIO);
    words[5] = TG_STR(MSG_S_W_FILE);
    *named = 0;
    for (k = 0U; k < 3U; ++k) { /* they have their brackets */
        n = (unsigned long)strlen(whole[k]);
        if (n > 2UL && strncmp(p - 1, whole[k], (size_t)n) == 0) {
            return n - 2UL;
        }
    }
    for (k = 0U; k < 6U; ++k) {
        n = (unsigned long)strlen(words[k]);
        if (n > 0UL && strncmp(p, words[k], (size_t)n) == 0 &&
            (p[n] == ' ' || p[n] == ':' || p[n] == ']')) {
            *named = p[n] == ':';
            return n;
        }
    }
    return 0UL;
}

/* A label after the words: a link's preview goes with all that follows it,
   the label of a file or a picture is put before them, where the rest of
   dv_plain_label wants it. */
static void dv_label_first(char *line)
{
    static char label[200];
    const char *link = TG_STR(MSG_S_W_LINK);
    unsigned long n = (unsigned long)strlen(link);
    unsigned long len;
    char *words = line;
    char *at;
    int named;

    for (at = strchr(line, '['); at != 0; at = strchr(at + 1, '[')) {
        if (at == line || (at[-1] != ' ' && at[-1] != '\n')) {
            continue;
        }
        if (strncmp(at + 1, link, (size_t)n) == 0 && at[n + 1UL] == ':') {
            while (at > line && (at[-1] == ' ' || at[-1] == '\n')) {
                --at;
            }
            *at = '\0';
            return;
        }
        len = (unsigned long)strlen(at);
        if (dv_label_word(at + 1, &named) == 0UL || at[len - 1UL] != ']' ||
            len >= sizeof(label)) {
            continue;
        }
        if (at >= line + 2 && at[-2] == ':') { /* it is first already */
            return;
        }
        if ((words = strstr(line, ": ")) == 0 || words > at) {
            words = line;
        } else {
            words += 2;
        }
        strcpy(label, at);
        memmove(words + len + 1UL, words, (size_t)(at - words) - 1U);
        memcpy(words, label, (size_t)len);
        words[len] = ' ';
        return;
    }
}

void dv_plain_label(char *line)
{
    char *at;
    char *end;
    char *words;
    unsigned long n;
    int named;

    dv_label_first(line);
    at = line;
    if (*at != '[') { /* after who wrote it */
        at = strstr(line, ": [");
        if (at == 0) {
            return;
        }
        at += 2;
    }
    if (dv_todo_label(at)) {
        return;
    }
    n = dv_label_word(at + 1, &named);
    if (n == 0UL) {
        return;
    }
    end = strstr(at, ")]");
    end = end != 0 && strchr(at, '(') != 0 && strchr(at, '(') < end
              ? end + 1
              : strchr(at, ']');
    if (end == 0) { /* cut short */
        end = at + strlen(at);
        words = end;
    } else {
        words = end + 1;
    }
    while (*words == ' ' || *words == '\n') {
        ++words;
    }
    if (*words != '\0' && !named) {
        memmove(at, words, strlen(words) + 1U);
        return;
    }
    if (named) { /* its name, without the size */
        char *from = at + 1 + n + 1UL;
        char *to = end;
        unsigned long len;

        while (*from == ' ') {
            ++from;
        }
        while (to > from && *to != '(') {
            --to;
        }
        if (to == from) {
            to = end;
        }
        while (to > from && to[-1] == ' ') {
            --to;
        }
        len = (unsigned long)(to - from);
        memmove(at, from, (size_t)len);
        at += len;
        if (*words != '\0') { /* there was more room than this takes */
            *at++ = ',';
            *at++ = ' ';
            memmove(at, words, strlen(words) + 1U);
            return;
        }
        *at = '\0';
        return;
    }
    if (*end == ']' && at[1UL + n] == ' ' &&
        strncmp(at + 1, TG_STR(MSG_S_W_STICKER), (size_t)n) == 0) {
        *end = '\0'; /* with its emoji */
        memmove(at, at + 1, strlen(at + 1) + 1U);
        return;
    }
    memmove(at, at + 1, (size_t)n);
    at[n] = '\0';
}

static const char *dv_reply_words(char *out, const char *text)
{
    strncpy(out, text, TG_GUI_REPLY_MAX - 1U);
    out[TG_GUI_REPLY_MAX - 1U] = '\0';
    dv_plain_label(out);
    return out;
}

/* The colours of who wrote a message, or what one answers: `by` is a
   TG_GUI_BY_*. 0 = that is not known. */
static int dv_by_colors(const tg_gui_state *state, int by, int color,
                        unsigned long hi, unsigned long lo,
                        unsigned long *rgb)
{
    int is_user = by == TG_GUI_BY_PERSON;

    if (by == TG_GUI_BY_ME) {
        is_user = 1;
        if (!tg_mtproto_self_id(&hi, &lo)) {
            return 0;
        }
    } else if (by == TG_GUI_BY_CHAT) {
        if (!state->open_chat_valid) {
            return 0;
        }
        is_user = !state->open_chat.is_group;
        hi = state->open_chat.peer_id_hi;
        lo = state->open_chat.peer_id_lo;
    }
    if (by == 0 || (hi | lo) == 0UL) {
        return 0;
    }
    return dv_name_colors(is_user, color, hi, lo, rgb);
}

/* The colours of what is quoted in a bubble: the green of one's own, else
   those of who wrote it. The reply knows whom it answers, or the message is
   here (one that quotes some words has only those). */
static int dv_reply_colors(const tg_gui_state *state, const tg_gui_message *m,
                           unsigned long *rgb)
{
    int by = m->reply_by;
    unsigned long hi = m->reply_by_hi;
    unsigned long lo = m->reply_by_lo;
    int n;
    int k;

    rgb[0] = DV_OUT(m) ? DV_C_OUT_REPLY : DV_C_IN_REPLY;
    if (DV_OUT(m)) {
        return 1;
    }
    for (k = 0; by == 0 && m->reply_to_id != 0UL && k < state->message_count;
         ++k) {
        if (state->messages[k].id == m->reply_to_id) {
            by = tg_gui_message_by(&state->messages[k]);
            hi = state->messages[k].from_id_hi;
            lo = state->messages[k].from_id_lo;
        }
    }
    n = dv_by_colors(state, by, 0, hi, lo, rgb);
    return n > 0 ? n : 1;
}

/* What stands after the name in a bubble on `bg`: paler than the name, and
   no seal. */
static void dv_named_marks(const tg_gui_state *state, const tg_gui_message *m,
                           unsigned long rgb, unsigned long bg, dv_marks *out)
{
    int by = tg_gui_message_by(m);
    int shift;

    memset(out, 0, sizeof(*out));
    if (by == TG_GUI_BY_CHAT && state->open_chat_valid) {
        out->is_user = !state->open_chat.is_group;
        out->id_hi = state->open_chat.peer_id_hi;
        out->id_lo = state->open_chat.peer_id_lo;
    } else if (by == TG_GUI_BY_PERSON || by == TG_GUI_BY_CHANNEL) {
        out->is_user = by == TG_GUI_BY_PERSON;
        out->id_hi = m->from_id_hi;
        out->id_lo = m->from_id_lo;
    }
    for (shift = 0; shift < 24; shift += 8) {
        out->rgb |= (((rgb >> shift & 255UL) * 115UL +
                      (bg >> shift & 255UL) * 140UL) / 255UL)
                    << shift;
    }
}

/* A tinted box in a bubble on `bg`, with a bar at its left that is striped
   with the other colours. */
#define DV_STRIPE 7
static void dv_quote_box(dv_canvas *c, int x, int y, int w, int h,
                         const unsigned long *rgb, int colors,
                         unsigned long bg)
{
    int px;
    int at;

    dv_round(c, x, y, w, h, 5, 5, 5, 5, rgb[0], 26);
    dv_round(c, x, y, 5, h, 5, 0, 0, 5, rgb[0], 255);
    dv_blend(c, x + 3, y, 2, h, bg, 215);
    for (px = 0; colors > 1 && px < 3; ++px) { /* slanted */
        for (at = DV_STRIPE - px; at + DV_STRIPE <= h - 4; at += DV_STRIPE) {
            int k = (at + px) / DV_STRIPE % colors;

            if (k > 0) {
                c->fill(c, x + px, y + at, 1, DV_STRIPE, rgb[k]);
            }
        }
    }
}

/* The boxes of the quotes among the lines just wrapped, those from `at` on
   down, with the two marks in their corner. */
static void dv_cites_paint(dv_canvas *c, int lines, int x, int at, int w,
                           const unsigned long *rgb, int colors,
                           unsigned long bg)
{
    int lh = c->height[DV_FONT_TEXT];
    int k;
    int j;
    int to;

    for (k = 0; k < lines; k = to) {
        to = k + 1;
        if (dv_lines[k].cite == 0) {
            continue;
        }
        while (to < lines && dv_lines[to].cite == dv_lines[k].cite) {
            ++to;
        }
        dv_quote_box(c, x, at + dv_lines[k].y - DV_CITE_PAD, w,
                     dv_lines[to - 1].y + lh - dv_lines[k].y +
                         2 * DV_CITE_PAD,
                     rgb, colors, bg);
        for (j = 0; j < 2; ++j) {
            int left = x + w - 14 + j * 5;
            int top = at + dv_lines[k].y + 2;

            c->fill(c, left, top, 3, 3, rgb[0]);
            c->fill(c, left + 1, top + 3, 2, 1, rgb[0]);
            c->fill(c, left + 1, top + 4, 1, 1, rgb[0]);
        }
    }
}

/* "Anna: the message answered", or without her. */
static void dv_reply_paint(dv_canvas *c, const char *text, int named, int x,
                           int y, int w, const unsigned long *colors, int n,
                           unsigned long bg)
{
    unsigned long rgb = colors[0];
    char name[TG_GUI_REPLY_MAX];
    char plain[TG_GUI_REPLY_MAX];
    const char *body;
    int left = x + 10;

    text = dv_reply_words(plain, text);
    body = named ? strstr(text, ": ") : 0;

    dv_quote_box(c, x, y, w, DV_REPLY_H, colors, n, bg);
    if (body != 0 && body - text < TG_GUI_REPLY_MAX) {
        memcpy(name, text, (size_t)(body - text));
        name[body - text] = '\0';
        body += 2;
        (void)dv_text_cut(c, DV_FONT_BOLD, rgb, left,
                          y + 3 + c->ascent[DV_FONT_BOLD], name,
                          w - 10 - 6);
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, left,
                          y + DV_REPLY_H - 3 - c->height[DV_FONT_TEXT] +
                              c->ascent[DV_FONT_TEXT],
                          body, w - 10 - 6);
    } else {
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, left,
                          y + (DV_REPLY_H - c->height[DV_FONT_TEXT]) / 2 +
                              c->ascent[DV_FONT_TEXT],
                          text, w - 10 - 6);
    }
}

static int dv_reply_width(dv_canvas *c, const char *text, int named)
{
    char plain[TG_GUI_REPLY_MAX];
    const char *body;
    unsigned long n;
    int a = 0;
    int b;

    text = dv_reply_words(plain, text);
    body = named ? strstr(text, ": ") : 0;
    n = (unsigned long)strlen(text);
    if (body != 0) {
        a = dv_text_width(c, DV_FONT_BOLD, text,
                          (unsigned long)(body - text));
        body += 2;
        n -= (unsigned long)(body - text);
        text = body;
    }
    b = dv_text_width(c, DV_FONT_TEXT, text, n);
    return (a > b ? a : b) + 16;
}

/* A picture sent covered: its colours run into each other, under dust. */
#define DV_VEIL 6 /* how many colours a side */
static unsigned char *dv_veil(const unsigned char *rgb, int w, int h)
{
    unsigned long mean[DV_VEIL][DV_VEIL][3];
    unsigned char *out = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
    unsigned long dust = 7UL;
    int x;
    int y;
    int k;

    if (out == 0 || w < 2 || h < 2) {
        return out;
    }
    for (y = 0; y < DV_VEIL; ++y) {
        for (x = 0; x < DV_VEIL; ++x) {
            int fx = x * w / DV_VEIL;
            int fy = y * h / DV_VEIL;
            int tx = (x + 1) * w / DV_VEIL;
            int ty = (y + 1) * h / DV_VEIL;
            unsigned long n = 0UL;
            int px;
            int py;

            memset(mean[y][x], 0, sizeof(mean[y][x]));
            for (py = fy; py < ty; py += 3) {
                for (px = fx; px < tx; px += 3, ++n) {
                    for (k = 0; k < 3; ++k) {
                        mean[y][x][k] += rgb[(py * w + px) * 3 + k];
                    }
                }
            }
            for (k = 0; k < 3; ++k) {
                mean[y][x][k] /= n != 0UL ? n : 1UL;
            }
        }
    }
    for (y = 0; y < h; ++y) {
        unsigned long gy = (unsigned long)y * (DV_VEIL - 1) * 256UL /
                           (unsigned long)(h - 1);
        int iy = gy >= (DV_VEIL - 1) * 256UL ? DV_VEIL - 2 : (int)(gy >> 8);

        gy -= (unsigned long)iy * 256UL;
        for (x = 0; x < w; ++x) {
            unsigned long gx = (unsigned long)x * (DV_VEIL - 1) * 256UL /
                               (unsigned long)(w - 1);
            int ix =
                gx >= (DV_VEIL - 1) * 256UL ? DV_VEIL - 2 : (int)(gx >> 8);
            unsigned char *to = out + (y * w + x) * 3;
            int speck;

            gx -= (unsigned long)ix * 256UL;
            dust = (dust * 1103515245UL + 12345UL) & 0x7fffffffUL;
            speck = (dust >> 16) % 48UL == 0UL;
            for (k = 0; k < 3; ++k) {
                unsigned long a = mean[iy][ix][k] * (256UL - gx) +
                                  mean[iy][ix + 1][k] * gx;
                unsigned long b = mean[iy + 1][ix][k] * (256UL - gx) +
                                  mean[iy + 1][ix + 1][k] * gx;
                unsigned long v = (a * (256UL - gy) + b * gy) >> 16;

                to[k] = (unsigned char)(speck ? (v + 3UL * 255UL) / 4UL
                                              : v * 7UL / 8UL);
            }
        }
    }
    return out;
}

static void dv_picture_paint(dv_canvas *c, const tg_gui_message *m, int x,
                             int y, int w, int h, int r0, int r1, int r2,
                             int r3)
{
    const unsigned char *rgb = 0;

    if (!dv_seen(c, x, y, w, h)) {
        return;
    }
    if (c->photo != 0) {
        rgb = c->photo(c, m, w, h);
    }
    if (rgb != 0 && m->photo_hidden && !m->spoiler_open) {
        unsigned char *veil = dv_veil(rgb, w, h);

        if (veil != 0) {
            if (m->round && w == h) {
                dv_picture_disc(c, x, y, w, veil);
            } else {
                dv_picture_round(c, x, y, w, h, r0, r1, r2, r3, veil);
            }
            free(veil);
            return;
        }
        rgb = 0;
    }
    if (rgb != 0 && m->round && w == h) {
        dv_picture_disc(c, x, y, w, rgb);
    } else if (rgb != 0) {
        dv_picture_round(c, x, y, w, h, r0, r1, r2, r3, rgb);
    } else { /* on its way */
        dv_round(c, x, y, w, h, r0, r1, r2, r3, DV_C_HOLE, 255);
    }
}

/* ---- What a message carries ---- */

#define DV_WORDS 0 /* nothing but its text, or what has no shape of its own */
#define DV_PHOTO 1
#define DV_CLIP 2  /* a video or a GIF, by one of its pictures */
#define DV_FILE 3
#define DV_STICKER 4 /* its picture, on nothing */
#define DV_DIE 5     /* so is a die */
#define DV_FACES 6   /* and an emoji or a few with no words */
#define DV_FACES_MAX 3
#define DV_MAP 7     /* a place on its map */
#define DV_RING 8    /* a video message, in its circle */
#define DV_FACE 36
#define DV_FACE_W 40
#define DV_FACE_MOVES 160 /* one that moves */
#define DV_FACES_W 84 /* the time needs so much */
#define DV_LOOSE(kind) ((kind) == DV_STICKER || (kind) == DV_DIE || \
                        (kind) == DV_FACES || (kind) == DV_RING)

typedef struct dv_label {
    char name[TG_GUI_MSG_TEXT_MAX];
    char size[24];
    char length[16]; /* "1:32", or none */
} dv_label;

/* The label of a file, "[File: name (3 MB)]" or "[Video 1:32 640x360
   (3 MB)]", in its parts. Returns DV_CLIP or DV_FILE, 0 = there is none. */
static int dv_label_read(const tg_gui_message *m, dv_label *l)
{
    unsigned long from;
    unsigned long to;
    char *p;
    char *q;
    int kind = DV_FILE;

    l->name[0] = '\0';
    l->size[0] = '\0';
    l->length[0] = '\0';
    if (m->resend_kind == 1 || !tg_gui_message_label(m, &from, &to) ||
        to - from < 3UL) {
        return 0; /* a sticker is its picture, or its emoji */
    }
    memcpy(l->name, m->text + from + 1UL, (size_t)(to - from - 2UL));
    l->name[to - from - 2UL] = '\0';
    p = strrchr(l->name, '(');
    if (p != 0 && p > l->name && p[-1] == ' ') {
        unsigned long n = (unsigned long)strlen(p + 1);

        if (n > 0UL && p[n] == ')' && n <= sizeof(l->size)) {
            memcpy(l->size, p + 1, (size_t)n - 1U);
            l->size[n - 1UL] = '\0';
            p[-1] = '\0';
        }
    }
    p = strstr(l->name, ": ");
    if (p != 0) { /* what it is, then its own name */
        memmove(l->name, p + 2, strlen(p + 2) + 1U);
        p = m->playable ? strrchr(l->name, ' ') : 0; /* and how long it is */
        if (p != 0 && p > l->name && strchr(p, ':') != 0 &&
            p[1 + strspn(p + 1, "0123456789:")] == '\0' &&
            strlen(p + 1) < sizeof(l->length)) {
            strcpy(l->length, p + 1);
            *p = '\0';
        }
        return kind;
    }
    if (m->playable == 1 || m->playable == 2) {
        kind = m->playable == 1 ? DV_CLIP : DV_FILE;
        for (p = l->name; (q = strchr(p, ' ')) != 0; p = q + 1) {
            unsigned long n = (unsigned long)strspn(q + 1, "0123456789:");

            if (n > 2UL && n < sizeof(l->length) &&
                memchr(q + 1, ':', (size_t)n) != 0) {
                memcpy(l->length, q + 1, (size_t)n);
                l->length[n] = '\0';
                break;
            }
        }
    }
    return kind;
}

unsigned long dv_chat_length(const tg_gui_message *m)
{
    dv_label l;
    const char *p;
    unsigned long part = 0UL;
    unsigned long all = 0UL;

    if (!dv_label_read(m, &l)) {
        return 0UL;
    }
    for (p = l.length; *p != '\0'; ++p) {
        if (*p == ':') {
            all = (all + part) * 60UL;
            part = 0UL;
        } else {
            part = part * 10UL + (unsigned long)(*p - '0');
        }
    }
    all += part;
    return all > 86400UL ? 0UL : all * 1000UL;
}

/* What a link leads to, as the message's text carries it: a line
   "[Link: site - title]", then maybe the first words of the page, then maybe
   its address. */
typedef struct dv_page {
    char site[TG_GUI_NAME_MAX];
    char title[128];
    char words[400];
    char url[DV_URL_MAX];
} dv_page;

/* Where that line begins in m's text; -1 = there is none. */
static long dv_page_at(const tg_gui_message *m)
{
    const char *link = TG_STR(MSG_S_W_LINK);
    unsigned long n = (unsigned long)strlen(link);
    const char *p = m->text;
    long at = -1L;

    if (m->has_document || m->is_system) {
        return -1L;
    }
    while (p != 0 && *p != '\0') {
        if (*p == '[' && strncmp(p + 1, link, (size_t)n) == 0 &&
            p[n + 1UL] == ':' && p[n + 2UL] == ' ') {
            unsigned long len = (unsigned long)strcspn(p, "\n");

            if (len > n + 4UL && p[len - 1UL] == ']') {
                at = (long)(p - m->text);
            }
        }
        p = strchr(p, '\n');
        p = p != 0 ? p + 1 : 0;
    }
    return at;
}

static void dv_page_part(char *out, unsigned long size, const char *from,
                         unsigned long len)
{
    len = len < size ? len : size - 1UL;
    memcpy(out, from, (size_t)len);
    out[len] = '\0';
    tg_gui_strip_markers(out, size, out);
}

static int dv_page_read(const tg_gui_message *m, dv_page *page)
{
    long at = dv_page_at(m);
    const char *p;
    const char *end;
    const char *cut;

    page->site[0] = '\0';
    page->title[0] = '\0';
    page->words[0] = '\0';
    page->url[0] = '\0';
    if (at < 0L) {
        return 0;
    }
    p = m->text + at + 3L + (long)strlen(TG_STR(MSG_S_W_LINK));
    end = m->text + at + (long)strcspn(m->text + at, "\n");
    cut = strstr(p, " - ");
    if (cut != 0 && cut < end && cut - p < (long)sizeof(page->site)) {
        dv_page_part(page->site, sizeof(page->site), p,
                     (unsigned long)(cut - p));
        p = cut + 3;
    }
    dv_page_part(page->title, sizeof(page->title), p,
                 (unsigned long)(end - 1 - p));
    while (*end == '\n' && end[1] != TG_TEXT_MARKER_NOTE) {
        unsigned long len;

        p = end + 1;
        len = (unsigned long)strcspn(p, "\n");
        end = p + len;
        if (strncmp(p, "http", 4U) == 0 && memchr(p, ' ', (size_t)len) == 0) {
            if (len < sizeof(page->url)) {
                dv_page_part(page->url, sizeof(page->url), p, len);
            }
            break;
        }
        if (page->words[0] != '\0' || *p == '[') {
            break; /* a bot's buttons */
        }
        dv_page_part(page->words, sizeof(page->words), p, len);
    }
    return 1;
}

static int dv_no_pages;

void dv_pages_show(int on)
{
    dv_no_pages = !on;
}

int dv_page_link(const tg_gui_message *m, char *out, unsigned long size)
{
    static dv_page page;

    if (!dv_page_read(m, &page)) {
        return 0;
    }
    if ((unsigned long)strlen(page.url) < size) {
        strcpy(out, page.url);
    } else {
        out[0] = '\0';
    }
    return 1;
}

static int dv_large = 1;

void dv_faces_large(int on)
{
    dv_large = on;
}

/* The emoji of a message that is nothing else, DV_FACES_MAX at most: how
   many, 0 = there is more to it. */
static int dv_smiles(const tg_gui_message *m, unsigned long *index)
{
    unsigned long i = (unsigned long)m->fwd_len;
    unsigned long len = dv_shown_len(m->text);
    int n = 0;

    if (i != 0UL && i < len && m->text[i] == '\n') {
        ++i;
    }
    if (!dv_large || m->is_system || m->buttons != 0 ||
        dv_page_at(m) >= 0L) {
        return 0;
    }
    for (; i < len; i += 2UL) {
        if (n == DV_FACES_MAX ||
            !tg_gui_emoji_pair_at(m->text, len, i, &index[n]) ||
            tg_gui_cyr_codepoint(index[n]) != 0UL) {
            return 0;
        }
        ++n;
    }
    return n;
}

/* The document of the one emoji of message m, if it moves. */
static int dv_face_moves(dv_canvas *c, const tg_gui_message *m,
                         unsigned long *hi, unsigned long *lo)
{
    unsigned long index[DV_FACES_MAX];

    return c->face != 0 && dv_smiles(m, index) == 1 &&
           index[0] < TG_GUI_OWN_BASE && c->face(c, index[0], hi, lo);
}

/* What message m shows over its words; its label in *l. */
static int dv_kind(const tg_gui_state *state, const tg_gui_message *m,
                   dv_label *l)
{
    int seen = m->has_photo && state->inline_photos && !m->photo_is_link &&
               dv_page_at(m) < 0L;
    int kind = dv_label_read(m, l);

    if (seen && tg_gui_message_is_sticker_still(m)) {
        return DV_STICKER;
    }
    if (kind == 0) {
        dv_card card;
        unsigned long index[DV_FACES_MAX];

        return seen                                     ? DV_PHOTO
               : state->inline_photos && dv_card_mapped(m) &&
                       dv_card_read(m, &card) == DV_CARD_PLACE
                   ? DV_MAP
               : dv_card_read(m, &card) == DV_CARD_DIE ? DV_DIE
               : dv_smiles(m, index) > 0                ? DV_FACES
                                                       : DV_WORDS;
    }
    return kind == DV_CLIP && !seen      ? DV_FILE
           : kind == DV_CLIP && m->round ? DV_RING
                                         : kind;
}

/* The words of message m: text[*from .. *to), without the line that says
   where it comes from and without the label of what it carries. */
static void dv_words(const tg_gui_message *m, int kind, unsigned long *from,
                     unsigned long *to)
{
    unsigned long label;
    unsigned long end;

    *from = (unsigned long)m->fwd_len;
    *to = dv_shown_len(m->text);
    label = tg_gui_buttons_at(m); /* they stand under the bubble */
    if (label < *to) {
        *to = label > 0UL ? label - 1UL : 0UL;
    }
    if (dv_page_at(m) >= 0L && (unsigned long)dv_page_at(m) <= *to) {
        *to = (unsigned long)dv_page_at(m); /* it has a box */
        *to -= *to > 0UL ? 1UL : 0UL;
    }
    if (*from != 0UL && *from < *to && m->text[*from] == '\n') {
        ++*from;
    }
    if (kind == DV_DIE || kind == DV_FACES) {
        *to = *from;
    } else if ((kind == DV_PHOTO || kind == DV_STICKER) &&
        (m->photo_only ||
         (m->buttons != 0 && *to > *from && m->text[*from] == '[' &&
          m->text[*to - 1UL] == ']' &&
          memchr(m->text + *from, '\n', (size_t)(*to - *from)) == 0))) {
        *to = *from; /* "[Photo]" */
    } else if ((kind == DV_CLIP || kind == DV_FILE || kind == DV_RING) &&
               tg_gui_message_label(m, &label, &end) && label <= *to) {
        /* one behind the addresses of the links is out already */
        *to = label > *from ? label - 1UL : *from;
    }
    if (*to < *from) {
        *to = *from;
    }
}

/* How many messages from i on are one album, 1 = none. The pictures of an
   album stand together when no more than one has words, which go under them
   all; its files, each with its own. *captioned = the one with words. */
static int dv_album(const tg_gui_state *state, int i, int *captioned)
{
    static dv_label l;
    const tg_gui_message *m = &state->messages[i];
    unsigned long from;
    unsigned long to;
    int worded = 0;
    int pictures = 0;
    int files = 0;
    int n;

    *captioned = i;
    if (m->is_system || (m->album_hi == 0UL && m->album_lo == 0UL)) {
        return 1;
    }
    for (n = 0; n < DV_ALBUM_MAX && i + n < state->message_count; ++n) {
        const tg_gui_message *p = m + n;
        int kind;

        if (p->is_system || p->album_hi != m->album_hi ||
            p->album_lo != m->album_lo || DV_OUT(p) != DV_OUT(m) ||
            p->day != m->day) {
            break;
        }
        kind = dv_kind(state, p, &l);
        dv_words(p, kind, &from, &to);
        pictures += kind == DV_PHOTO || kind == DV_CLIP;
        files += kind == DV_FILE;
        if (to > from) {
            if (worded++ == 0) {
                *captioned = i + n;
            }
        }
    }
    if (files == n) {
        *captioned = i;
        return n;
    }
    if (pictures == n && worded <= 1) {
        return n;
    }
    *captioned = i;
    return 1;
}

/* A dark pill with light words, at (x, y); its width. */
static int dv_pill_small(dv_canvas *c, const char *text, int x, int y)
{
    unsigned long n = (unsigned long)strlen(text);
    int lh = c->height[DV_FONT_TEXT];
    int w = dv_text_width(c, DV_FONT_TEXT, text, n) + 14;

    dv_round(c, x, y, w, lh + 2, 9, 9, 9, 9, 0x000000UL, 100);
    (void)dv_text(c, DV_FONT_TEXT, 0xffffffUL, x + 7,
                  y + 1 + c->ascent[DV_FONT_TEXT], text, n);
    return w;
}

/* What is done with a file, in a circle d wide. */
static void dv_file_round(dv_canvas *c, const dv_files *f, int i, int icon,
                          int heard, int x, int y, int d,
                          unsigned long rgb, int alpha)
{
    int busy = f->state[i] == DV_FILE_WAITS || f->state[i] == DV_FILE_MOVES;
    unsigned long ink = alpha < 255 ? 0xffffffUL : DV_C_ON;
    int size;

    /* a song may be heard while it still comes: its button is that one */
    icon = busy && !heard ? DV_ICON_CLOSE : icon;
    size = dv_icon_size(icon);
    dv_round(c, x, y, d, d, d / 2, d / 2, d / 2, d / 2, rgb, alpha);
    dv_icon(c, icon, x + (d - size) / 2, y + (d - size) / 2, ink);
    if (busy) {
        dv_arc(c, x, y, d, f->state[i] == DV_FILE_MOVES ? f->percent : 0,
               ink);
    }
}

/* "1.2 MB / 3 MB" while it comes down, its size otherwise. */
static const char *dv_file_size(const dv_files *f, int i, const char *size)
{
    static char text[64];

    if (f->state[i] != DV_FILE_MOVES) {
        return size;
    }
    sprintf(text, "%.23s / %.23s", f->done, size);
    return text;
}

/* Under a file's name; of music, how long it is or how much was heard. */
static const char *dv_file_foot(const tg_gui_message *m, const dv_files *f,
                                int i, const dv_label *l)
{
    static char text[64];

    int heard = f->voice != 0UL && f->voice == m->id;

    if ((f->state[i] == DV_FILE_MOVES && !heard) || l->length[0] == '\0') {
        return dv_file_size(f, i, l->size);
    }
    if (heard) {
        sprintf(text, "%lu:%02lu / %.15s", f->voice_secs / 60UL,
                f->voice_secs % 60UL, l->length);
    } else {
        sprintf(text, "%.15s, %.23s", l->length, l->size);
    }
    return text;
}

void dv_file_name(const tg_gui_message *m, char *out, unsigned long size)
{
    static dv_label l;

    (void)dv_label_read(m, &l);
    out[0] = '\0';
    strncat(out, l.name, (size_t)size - 1U);
}

int dv_is_file(const tg_gui_message *m)
{
    static dv_label l;

    return dv_label_read(m, &l) != 0 && strchr(l.name, '.') != 0;
}

long dv_file_mb(const tg_gui_message *m)
{
    static dv_label l;
    unsigned long n = 0UL;
    char unit = '\0';

    if (dv_label_read(m, &l) == 0 ||
        sscanf(l.size, "%8lu %c", &n, &unit) != 2) {
        return -1L;
    }
    return unit == 'M' ? (long)n : unit == 'K' || unit == 'B' ? 0L : -1L;
}

dv_film_spot dv_films[DV_FILMS];

static dv_film_spot *dv_film_of(unsigned long id)
{
    int k;

    for (k = 0; k < DV_FILMS; ++k) {
        if (id != 0UL && dv_films[k].id == id) {
            return &dv_films[k];
        }
    }
    return 0;
}

#define DV_UNHEARD 6 /* the dot of what nobody has played yet */
/* It can be seen once, or for so long: at the top of its picture. */
static void dv_once_paint(dv_canvas *c, const tg_gui_message *m, int x, int y,
                          int w)
{
    char text[64];
    int tw;

    if (m->ttl >= 0x7fffffffUL) {
        sprintf(text, "%.60s", TG_STR(MSG_M_ONCE));
    } else {
        sprintf(text, "%lu:%02lu", m->ttl / 60UL, m->ttl % 60UL);
    }
    tw = dv_text_width(c, DV_FONT_TEXT, text, (unsigned long)strlen(text)) +
         14;
    if (tw + 12 < w) {
        (void)dv_pill_small(c, text,
                            m->round ? x + (w - tw) / 2 : x + w - tw - 6,
                            y + (m->round ? 14 : 6));
    }
}

/* The picture of a photo or a clip; a clip says that it plays, and for how
   long. */
static void dv_seen_paint(dv_canvas *c, const tg_gui_message *m,
                          const dv_files *f, int i, int kind,
                          const dv_label *l, int x, int y, int w, int h,
                          int r0, int r1, int r2, int r3)
{
    int d = DV_PLAY > h - 8 ? h - 8 : DV_PLAY;
    int size = dv_icon_size(DV_ICON_PLAY);
    dv_film_spot *film;

    if (kind == DV_DIE) {
        dv_card card;

        if (dv_card_read(m, &card) == DV_CARD_DIE) {
            dv_die_paint(c, card.line[0] - '0', x + (w - DV_DIE_SIZE) / 2, y,
                         DV_DIE_SIZE);
        }
        return;
    }
    if (kind == DV_FACES) {
        unsigned long index[DV_FACES_MAX];
        int n = dv_smiles(m, index);
        unsigned long hi;
        unsigned long lo;
        int k;

        if (dv_face_moves(c, m, &hi, &lo)) {
            static tg_gui_message still;
            const unsigned char *argb = 0;
            int edge = w < DV_FACE_MOVES ? w : DV_FACE_MOVES;

            x += (w - edge) / 2;
            y += (h - edge) / 2;
            if (!dv_seen(c, x, y, edge, edge)) {
                return;
            }
            still.photo_id_hi = hi;
            still.photo_id_lo = lo;
            argb = c->sticker != 0 ? c->sticker(c, &still, edge, edge) : 0;
            if (argb != 0) {
                c->argb(c, x, y, edge, edge, argb, edge * 4);
            } else { /* until it is here */
                dv_emoji_nth(c, index[0], x + (edge - DV_FACE) / 2,
                             y + (edge - DV_FACE) / 2, DV_FACE);
            }
            if (c->spot != 0) {
                c->spot(c, 2, hi, lo, x, y, edge, edge, -1L);
            }
            return;
        }
        x += (DV_OUT(m) ? w - n * DV_FACE_W : 0) + (DV_FACE_W - DV_FACE) / 2;
        for (k = 0; k < n; ++k) {
            dv_emoji_nth(c, index[k], x + k * DV_FACE_W, y + 2, DV_FACE);
        }
        return;
    }
    if (kind == DV_STICKER) {
        const unsigned char *argb;
        int sw;
        int sh;

        dv_photo_size(m, w, &sw, &sh); /* the bubble may be wider */
        if (c->sticker != 0 && dv_seen(c, x, y, w, h) &&
            (argb = c->sticker(c, m, sw, sh)) != 0) {
            c->argb(c, x + (w - sw) / 2, y + (h - sh) / 2, sw, sh, argb,
                    sw * 4);
            if (c->spot != 0) {
                c->spot(c, 0, m->photo_id_hi, m->photo_id_lo,
                        x + (w - sw) / 2, y + (h - sh) / 2, sw, sh, -1L);
            }
        }
        return;
    }
    if (kind == DV_RING) { /* the bubble, if it has one, may be wider */
        x += (w - h) / 2;
        w = h;
        r0 = r1 = r2 = r3 = w / 2;
    }
    dv_picture_paint(c, m, x, y, w, h, r0, r1, r2, r3);
    if (m->ttl != 0UL && dv_seen(c, x, y, w, h)) {
        dv_once_paint(c, m, x, y, w);
    }
    if (kind == DV_MAP && dv_seen(c, x, y, w, h)) {
        dv_card_mark(c, x, y, w, h);
    }
    if (kind == DV_PHOTO && d >= size && dv_seen(c, x, y, w, h) &&
        dv_pictures_waits(m)) { /* a click brings it */
        int icon = dv_icon_size(DV_ICON_SAVE);

        dv_round(c, x + (w - d) / 2, y + (h - d) / 2, d, d, d / 2, d / 2,
                 d / 2, d / 2, 0x000000UL, 100);
        dv_icon(c, DV_ICON_SAVE, x + (w - icon) / 2, y + (h - icon) / 2,
                0xffffffUL);
    }
    if ((kind != DV_CLIP && kind != DV_RING) || !dv_seen(c, x, y, w, h)) {
        return;
    }
    if (kind == DV_RING) { /* at the foot, where the time has the right */
        const char *text = f->state[i] == DV_FILE_MOVES
                               ? dv_file_size(f, i, l->size)
                               : l->length;
        int foot = y + h - c->height[DV_FONT_TEXT] - 8;
        int pw = text[0] != '\0' ? dv_pill_small(c, text, x, foot) : 0;

        if (m->unheard) {
            dv_round(c, x + pw + 4,
                     foot + (c->height[DV_FONT_TEXT] + 2 - DV_UNHEARD) / 2,
                     DV_UNHEARD, DV_UNHEARD, DV_UNHEARD / 2, DV_UNHEARD / 2,
                     DV_UNHEARD / 2, DV_UNHEARD / 2, DV_C_ACTIVE, 255);
        }
    }
    film = dv_film_of(m->id);
    if (film != 0) {
        film->there = 1;
        film->x = x;
        film->y = y;
        film->w = w;
        film->h = h;
        if (!film->held) {
            return; /* it needs no words while it moves */
        }
    }
    if (d >= size) {
        dv_file_round(c, f, i, DV_ICON_PLAY, 0, x + (w - d) / 2,
                      y + (h - d) / 2, d, 0x000000UL, 100);
    }
    if (kind == DV_RING) {
        ;
    } else if (f->state[i] == DV_FILE_MOVES) {
        (void)dv_pill_small(c, dv_file_size(f, i, l->size), x + 6, y + 6);
    } else if (l->length[0] != '\0' || m->resend_kind == 2) {
        (void)dv_pill_small(c,
                            m->resend_kind == 2 ? TG_STR(MSG_S_W_GIF)
                                                : l->length,
                            x + 6, y + 6);
    }
}

/* ---- A voice message: its wave ---- */

#define DV_WAVE_H 21
#define DV_WAVE_LOW 3
#define DV_WAVE_STEP 3 /* a bar and the gap after it */
#define DV_WAVE_MAX 100

long dv_message_page_at(const tg_gui_message *m)
{
    return dv_page_at(m);
}

static int dv_is_voice(const tg_gui_message *m, const dv_label *l)
{
    return m->playable == 2 && l->length[0] != '\0';
}

/* How many bars there is room for. */
static int dv_wave_count(int inner)
{
    int n = (inner - DV_FILE_ROUND - DV_FILE_SKIP) / DV_WAVE_STEP;

    return n > DV_WAVE_MAX ? DV_WAVE_MAX : n < 1 ? 1 : n;
}

/* What stands of its words, for the button after the wave. */
#define DV_SAY_W 26
#define DV_SAY_H 20
#define DV_SAY_ROOM (DV_SAY_W + 10)
static int (*dv_say)(const tg_gui_message *m) = 0;

void dv_chat_says(int (*state)(const tg_gui_message *m))
{
    dv_say = state;
}

static int dv_say_room(const tg_gui_message *m)
{
    return m->ttl == 0UL && dv_say != 0 && dv_say(m) != 0 ? DV_SAY_ROOM : 0;
}

/* An arrow to an A, dots while the words come, lit while they are shown. */
static void dv_say_paint(dv_canvas *c, const tg_gui_message *m, int x, int y)
{
    int state = dv_say(m);
    unsigned long rgb = DV_OUT(m) ? DV_C_OUT_FILE : DV_C_ACTIVE;
    unsigned long ink = state == 3 ? DV_C_BG : rgb;
    int k;

    dv_round(c, x, y, DV_SAY_W, DV_SAY_H, 5, 5, 5, 5, rgb,
             state == 3 ? 255 : 36);
    if (state == 2) {
        for (k = 0; k < 3; ++k) {
            dv_round(c, x + 6 + k * 5, y + DV_SAY_H / 2 - 1, 3, 3, 1, 1, 1, 1,
                     ink, 255);
        }
        return;
    }
    c->fill(c, x + 4, y + DV_SAY_H / 2, 6, 1, ink);
    for (k = 1; k < 3; ++k) {
        c->fill(c, x + 9 - k, y + DV_SAY_H / 2 - k, 1, 1, ink);
        c->fill(c, x + 9 - k, y + DV_SAY_H / 2 + k, 1, 1, ink);
    }
    (void)dv_text(c, DV_FONT_BOLD, ink, x + 13,
                  y + (DV_SAY_H - c->height[DV_FONT_BOLD]) / 2 +
                      c->ascent[DV_FONT_BOLD],
                  "A", 1UL);
}

/* A long one is given more room, up to a point. */
static int dv_wave_wants(const char *length)
{
    int secs = atoi(length) * 60;
    const char *p = strchr(length, ':');

    secs += p != 0 ? atoi(p + 1) : 0;
    return 50 + (secs > 50 ? 50 : secs);
}

/* The circle, the wave, how long it is or how much of it was heard. */
static void dv_voice_paint(dv_canvas *c, const tg_gui_message *m,
                           const dv_files *f, int i, const dv_label *l, int x,
                           int y, int inner)
{
    static unsigned char bars[DV_WAVE_MAX];
    int mine = f->voice != 0UL && f->voice == m->id;
    int own = DV_OUT(m);
    int room = dv_say_room(m);
    int count = dv_wave_count(inner - room);
    int left = x + DV_FILE_ROUND + DV_FILE_SKIP;
    int foot = y + DV_FILE_ROUND - c->height[DV_FONT_TEXT];
    int lit = mine ? (count * f->voice_at + 999) / 1000 : 0;
    char text[64];
    int k;

    dv_file_round(c, f, i,
                  mine && !f->voice_paused ? DV_ICON_PAUSE : DV_ICON_PLAY, 0,
                  x, y, DV_FILE_ROUND, own ? DV_C_OUT_FILE : DV_C_ACTIVE, 255);
    if (c->wave == 0 || !c->wave(m->id, bars, count)) {
        memset(bars, 0, sizeof(bars));
    }
    for (k = 0; k < count; ++k) {
        int tall = DV_WAVE_LOW + (DV_WAVE_H - DV_WAVE_LOW) * bars[k] / 31;

        c->fill(c, left + k * DV_WAVE_STEP, foot - 2 - tall, 2, tall,
                own ? (k < lit ? DV_C_OUT_FILE : DV_C_OUT_WAVE)
                    : (k < lit ? DV_C_ACTIVE : DV_C_IN_WAVE));
    }
    if (f->state[i] == DV_FILE_MOVES || f->state[i] == DV_FILE_WAITS) {
        sprintf(text, "%.60s", dv_file_size(f, i, l->size));
    } else if (mine) {
        sprintf(text, "%lu:%02lu / %.15s", f->voice_secs / 60UL,
                f->voice_secs % 60UL, l->length);
    } else {
        sprintf(text, "%.15s", l->length);
    }
    if (room > 0) {
        dv_say_paint(c, m, x + inner - DV_SAY_W, foot - 2 - DV_SAY_H);
    }
    k = dv_text_cut(c, DV_FONT_TEXT, own ? DV_C_OUT_DATE : DV_C_IN_DATE,
                    left, foot + c->ascent[DV_FONT_TEXT], text,
                    inner - DV_FILE_ROUND - DV_FILE_SKIP);
    if (m->ttl != 0UL) { /* a "1" by its button: once */
        int by = DV_FILE_ROUND - 14;

        dv_round(c, x + by, y + by, 16, 16, 8, 8, 8, 8,
                 own ? DV_C_OUT : DV_C_IN, 255);
        dv_round(c, x + by + 1, y + by + 1, 14, 14, 7, 7, 7, 7,
                 own ? DV_C_OUT_FILE : DV_C_ACTIVE, 255);
        (void)dv_text(c, DV_FONT_BOLD, DV_C_ON,
                      x + by + 8 - dv_text_width(c, DV_FONT_BOLD, "1", 1UL) /
                                       2,
                      y + by + 8 - c->height[DV_FONT_BOLD] / 2 +
                          c->ascent[DV_FONT_BOLD],
                      "1", 1UL);
    }
    if (m->unheard) {
        dv_round(c, left + k + 5,
                 foot + (c->height[DV_FONT_TEXT] - DV_UNHEARD) / 2 + 1,
                 DV_UNHEARD, DV_UNHEARD, DV_UNHEARD / 2, DV_UNHEARD / 2,
                 DV_UNHEARD / 2, DV_UNHEARD / 2,
                 own ? DV_C_OUT_FILE : DV_C_ACTIVE, 255);
    }
}

/* How far the song that is heard is: a line in the middle of its row,
   between its name and its time, and as much around it to take hold of. */
#define DV_SONG_LINE 2
#define DV_SONG_GAP 3
#define DV_SONG_HOLD 12

static int dv_file_box(const tg_gui_state *state, const tg_gui_message *m)
{
    return m->has_photo && state->inline_photos && !m->photo_is_link &&
                   !dv_pictures_waits(m)
               ? DV_FILE_THUMB
               : DV_FILE_ROUND;
}

/* A file: a circle or its picture, its name, its size. Returns the height;
   *w = the width it would like, *last = how far its last line goes. */
static int dv_file_row(dv_canvas *c, const tg_gui_state *state,
                       const dv_files *f, int i, const dv_label *l, int x,
                       int y, int inner, int draw, int *w, int *last)
{
    const tg_gui_message *m = &state->messages[i];
    int box = dv_file_box(state, m);
    int thumb = box == DV_FILE_THUMB;
    int lh = c->height[DV_FONT_TEXT];
    int top = y + (box - c->height[DV_FONT_BOLD] - lh - 2) / 2;
    int left = x + box + DV_FILE_SKIP;
    int under = top + c->height[DV_FONT_BOLD] + 2;

    if (dv_is_voice(m, l) && !thumb) {
        if (draw) {
            dv_voice_paint(c, m, f, i, l, x, y, inner);
        } else {
            int wide = box + DV_FILE_SKIP +
                       dv_wave_wants(l->length) * DV_WAVE_STEP +
                       dv_say_room(m);

            *last = box + DV_FILE_SKIP + /* "0:03 / 0:07" */
                    2 * dv_text_width(c, DV_FONT_TEXT, "00:00 /", 7UL);
            *w = wide > *w ? wide : *w;
        }
        return box;
    }
    if (!draw) {
        int name = dv_text_width(c, DV_FONT_BOLD, l->name,
                                 (unsigned long)strlen(l->name));
        const char *size = dv_file_foot(m, f, i, l);

        *last = box + DV_FILE_SKIP +
                dv_text_width(c, DV_FONT_TEXT, size,
                              (unsigned long)strlen(size));
        name += box + DV_FILE_SKIP;
        *w = name > *w ? name : *w;
        *w = *last > *w ? *last : *w;
        *w = *w < DV_FILE_MIN_W ? DV_FILE_MIN_W : *w;
        return box;
    }
    {
        int heard = m->playable == 3 && f->voice != 0UL && f->voice == m->id;
        int icon = heard && !f->voice_paused ? DV_ICON_PAUSE
                   : m->playable              ? DV_ICON_PLAY
                   : f->state[i] == DV_FILE_THERE ? DV_ICON_SAVE
                                                   : DV_ICON_FILE;

        if (!thumb) {
            dv_file_round(c, f, i, icon, heard, x, y, box,
                          DV_OUT(m) ? DV_C_OUT_FILE : DV_C_ACTIVE, 255);
        } else {
            int at = (box - DV_FILE_ROUND) / 2;

            dv_picture_paint(c, m, x, y, box, box, DV_BUBBLE_R_SMALL,
                             DV_BUBBLE_R_SMALL, DV_BUBBLE_R_SMALL,
                             DV_BUBBLE_R_SMALL);
            if (icon != DV_ICON_FILE || f->state[i] != DV_FILE_HERE) {
                dv_file_round(c, f, i, icon, heard, x + at, y + at,
                              DV_FILE_ROUND, 0x000000UL, 100);
            }
        }
        if (heard) {
            int wide = inner - box - DV_FILE_SKIP;
            int mid = y + (box - DV_SONG_LINE) / 2;

            c->fill(c, left, mid, wide, DV_SONG_LINE,
                    DV_OUT(m) ? DV_C_OUT_WAVE : DV_C_IN_WAVE);
            c->fill(c, left, mid, (int)((long)wide * f->voice_at / 1000L),
                    DV_SONG_LINE, DV_OUT(m) ? DV_C_OUT_FILE : DV_C_ACTIVE);
            top = mid - DV_SONG_GAP - c->height[DV_FONT_BOLD];
            under = mid + DV_SONG_LINE + DV_SONG_GAP;
        }
    }
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_FG, left,
                      top + c->ascent[DV_FONT_BOLD], l->name,
                      inner - box - DV_FILE_SKIP);
    (void)dv_text_cut(c, DV_FONT_TEXT,
                      DV_OUT(m) ? DV_C_OUT_DATE : DV_C_IN_DATE, left,
                      under + c->ascent[DV_FONT_TEXT],
                      dv_file_foot(m, f, i, l),
                      inner - box - DV_FILE_SKIP);
    return box;
}

/* ---- What a link leads to ---- */

#define DV_PAGE_LEFT 11 /* past the bar */
#define DV_PAGE_RIGHT 9
#define DV_PAGE_PAD 5
#define DV_PAGE_TITLE_LINES 3
#define DV_PAGE_WORDS_LINES 6
#define DV_INSTANT_H 30
#define DV_INSTANT_WORDS "Instant View" /* its name in every language */

/* Words on as many lines as they ask for, `most` at the most (the last one
   cut); `text` begins with DV_FONT_BOLD's marker when it is drawn so. */
static int dv_page_words(dv_canvas *c, const char *text, int font, int x,
                         int y, int max, int most, int draw, int *w)
{
    unsigned long skip = font == DV_FONT_BOLD ? 1UL : 0UL;
    int lines = dv_wrap(c, text, 0UL, (unsigned long)strlen(text), max);
    int lh = c->height[font];
    int k;

    for (k = 0; k < lines && k < most; ++k) {
        unsigned long from = dv_lines[k].from;
        unsigned long len = dv_lines[k].len;

        if (dv_lines[k].w > *w) {
            *w = dv_lines[k].w;
        }
        if (!draw) {
            continue;
        }
        if (k == 0 && skip != 0UL && len > 0UL) {
            from += skip;
            len -= skip;
        }
        if (k == most - 1 && lines > most) {
            (void)dv_text_cut(c, font, DV_C_FG, x,
                              y + k * lh + c->ascent[font], text + from, max);
        } else {
            (void)dv_text(c, font, DV_C_FG, x, y + k * lh + c->ascent[font],
                          text + from, len);
        }
    }
    return (lines < most ? lines : most) * lh;
}

/* The picture is a video's, or a GIF's: a click there plays it. */
static void dv_page_film(dv_canvas *c, const tg_gui_message *m,
                         const dv_files *f, int i, int x, int y, int w, int h)
{
    int d = DV_PLAY > h - 8 ? h - 8 : DV_PLAY;
    char text[24];

    if (!dv_seen(c, x, y, w, h)) {
        return;
    }
    if (d >= dv_icon_size(DV_ICON_PLAY)) {
        dv_file_round(c, f, i, DV_ICON_PLAY, 0, x + (w - d) / 2,
                      y + (h - d) / 2, d, 0x000000UL, 100);
    }
    sprintf(text, "%lu:%02lu", m->page_secs / 60UL % 6000UL,
            m->page_secs % 60UL);
    if (f->state[i] == DV_FILE_MOVES || m->page_film == 2 ||
        m->page_secs != 0UL) {
        (void)dv_pill_small(c,
                            f->state[i] == DV_FILE_MOVES ? f->done
                            : m->page_film == 2 ? TG_STR(MSG_S_W_GIF)
                                                : text,
                            x + 6, y + 6);
    }
    dv_probe_cell(DV_SPOT_PAGE_FILM, 0UL, x, y, w, h);
}

/* A bar, a tint, the site, the title, some words, the picture under them.
   Returns the height; *w = the width it would like. */
static int dv_page_paint(dv_canvas *c, const tg_gui_message *m,
                         const dv_page *page, const dv_files *f, int i,
                         int seen,
                         const unsigned long *colors, int n,
                         unsigned long bg, int x, int y, int inner, int tall,
                         int draw, int *w)
{
    static char title[sizeof(page->title) + 2];
    unsigned long rgb = colors[0];
    int room = inner - DV_PAGE_LEFT - DV_PAGE_RIGHT;
    int left = x + DV_PAGE_LEFT;
    int at = y + DV_PAGE_PAD;
    int wide = 0;

    if (draw) {
        dv_quote_box(c, x, y, inner, tall, colors, n, bg);
    }
    if (page->site[0] != '\0') {
        if (draw) {
            (void)dv_text_cut(c, DV_FONT_BOLD, rgb, left,
                              at + c->ascent[DV_FONT_BOLD], page->site, room);
        } else {
            wide = dv_text_width(c, DV_FONT_BOLD, page->site,
                                 (unsigned long)strlen(page->site));
        }
        at += c->height[DV_FONT_BOLD];
    }
    if (page->title[0] != '\0') {
        title[0] = TG_TEXT_MARKER_BOLD;
        strcpy(title + 1, page->title);
        at += dv_page_words(c, title, DV_FONT_BOLD, left, at, room,
                            DV_PAGE_TITLE_LINES, draw, &wide);
    }
    if (page->words[0] != '\0') {
        at += dv_page_words(c, page->words, DV_FONT_TEXT, left, at, room,
                            DV_PAGE_WORDS_LINES, draw, &wide);
    }
    if (seen) {
        int pw;
        int ph;

        dv_photo_size(m, room, &pw, &ph);
        at += 6;
        if (draw) {
            dv_picture_paint(c, m, left, at, pw, ph, DV_BUBBLE_R_SMALL,
                             DV_BUBBLE_R_SMALL, DV_BUBBLE_R_SMALL,
                             DV_BUBBLE_R_SMALL);
            if (m->page_film) {
                dv_page_film(c, m, f, i, left, at, pw, ph);
            }
        }
        wide = pw > wide ? pw : wide;
        at += ph + 3;
    }
    if (m->instant) {
        int tw = dv_text_width(c, DV_FONT_BOLD, DV_INSTANT_WORDS,
                               (unsigned long)strlen(DV_INSTANT_WORDS));

        at += 6;
        if (draw) {
            dv_blend(c, left, at, room, 1, rgb, 70);
            (void)dv_text(c, DV_FONT_BOLD, rgb, left + (room - tw) / 2,
                          at + (DV_INSTANT_H - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          DV_INSTANT_WORDS,
                          (unsigned long)strlen(DV_INSTANT_WORDS));
            dv_probe_cell(DV_SPOT_ARTICLE, 0UL, x, at, inner, DV_INSTANT_H);
        }
        wide = tw > wide ? tw : wide;
        at += DV_INSTANT_H - DV_PAGE_PAD;
    }
    wide = (wide < room ? wide : room) + DV_PAGE_LEFT + DV_PAGE_RIGHT;
    *w = wide > *w ? wide : *w;
    return at - y + DV_PAGE_PAD;
}

/* ---- A poll ---- */

#define DV_POLL_LEFT 40   /* the circles, or the shares */
#define DV_POLL_ROUND 18
#define DV_POLL_PAD 9     /* over and under an answer */
#define DV_POLL_BAR 4
#define DV_POLL_MIN_W 270

static const dv_poll *dv_poll_of(const dv_polls *polls,
                                 const tg_gui_message *m)
{
    int k;

    if (m->poll_id_hi == 0UL && m->poll_id_lo == 0UL) {
        return 0;
    }
    for (k = 0; k < polls->count; ++k) {
        if (polls->poll[k].id_hi == m->poll_id_hi &&
            polls->poll[k].id_lo == m->poll_id_lo) {
            return &polls->poll[k];
        }
    }
    return 0;
}

/* Words on as many lines as they ask for; returns their height, the widest
   goes to *w. */
static int dv_poll_words(dv_canvas *c, const char *text, int font,
                         unsigned long rgb, int x, int y, int max, int draw,
                         int *w)
{
    unsigned long len = (unsigned long)strlen(text);
    int lines = dv_wrap(c, text, 0UL, len, max);
    int lh = c->height[font];
    int k;

    for (k = 0; k < lines; ++k) {
        const char *from = text + dv_lines[k].from;
        int lw = dv_text_width(c, font, from, dv_lines[k].len);

        *w = lw > *w ? lw : *w;
        if (draw) {
            (void)dv_text(c, font, rgb, x, y + k * lh + c->ascent[font], from,
                          dv_lines[k].len);
        }
    }
    return lines * lh;
}

/* Returns the height; *w = the width it would like. The line at the bottom
   shares its row with the time. */
static int dv_poll_paint(dv_canvas *c, const dv_poll *p, const char *send,
                         const char *add, int own, int x, int y, int inner,
                         int time_w, int draw, int *w, int *last)
{
    unsigned long tint = own ? DV_C_OUT_REPLY : DV_C_ACTIVE;
    unsigned long quiet = own ? DV_C_OUT_DATE : DV_C_IN_DATE;
    unsigned long link = own ? DV_C_OUT_SERVICE : DV_C_ACTIVE_TEXT;
    unsigned long under = own ? DV_C_OUT : DV_C_IN;
    int voting = p->open && p->multiple && p->mask != 0UL;
    const char *foot = voting ? send : p->foot;
    int foot_w = dv_text_width(c, DV_FONT_TEXT, foot,
                               (unsigned long)strlen(foot));
    int lh = c->height[DV_FONT_TEXT];
    int at = y;
    int wide = 0;
    int k;

    /* wrapped as regular text and drawn bold: a margin for that */
    at += dv_poll_words(c, p->question, DV_FONT_BOLD, DV_C_FG, x, at,
                        inner - inner / 8, draw, &wide);
    at += 2;
    at += dv_poll_words(c, p->kind, DV_FONT_TEXT, quiet, x, at, inner, draw,
                        &wide);
    at += 4;
    for (k = 0; k < p->count; ++k) {
        int top = at;
        int aw = 0;

        at += DV_POLL_PAD;
        if (draw && p->results) {
            char share[8];
            int sw;

            sprintf(share, "%d%%", p->answer[k].percent);
            sw = dv_text_width(c, DV_FONT_BOLD, share,
                               (unsigned long)strlen(share));
            (void)dv_text(c, DV_FONT_BOLD, DV_C_FG, x + DV_POLL_LEFT - 6 - sw,
                          at + c->ascent[DV_FONT_BOLD], share,
                          (unsigned long)strlen(share));
        } else if (draw) {
            int cy = at + (lh - DV_POLL_ROUND) / 2;
            int r = DV_POLL_ROUND / 2;

            if ((p->mask & (1UL << k)) != 0UL) {
                dv_round(c, x + 4, cy, 2 * r, 2 * r, r, r, r, r, tint, 255);
                dv_icon(c, DV_ICON_CHECK,
                        x + 4 + r - dv_icon_size(DV_ICON_CHECK) / 2,
                        cy + r - dv_icon_size(DV_ICON_CHECK) / 2, DV_C_ON);
            } else {
                dv_round(c, x + 4, cy, 2 * r, 2 * r, r, r, r, r, quiet, 255);
                dv_round(c, x + 6, cy + 2, 2 * r - 4, 2 * r - 4, r - 2, r - 2,
                         r - 2, r - 2, under, 255);
            }
        }
        at += dv_poll_words(c, p->answer[k].text, DV_FONT_TEXT, DV_C_FG,
                            x + DV_POLL_LEFT, at, inner - DV_POLL_LEFT, draw,
                            &aw);
        wide = aw + DV_POLL_LEFT > wide ? aw + DV_POLL_LEFT : wide;
        if (p->results) {
            int room = inner - DV_POLL_LEFT;
            int bar = room * p->answer[k].percent / 100;
            int wrong = p->quiz && p->answer[k].chosen &&
                        !p->answer[k].correct;
            unsigned long rgb = wrong ? DV_C_DRAFT : tint;

            at += 4;
            if (draw) {
                bar = bar < DV_POLL_BAR ? DV_POLL_BAR : bar;
                dv_round(c, x + DV_POLL_LEFT, at, bar, DV_POLL_BAR, 2, 2, 2,
                         2, rgb, 255);
                if (p->answer[k].chosen ||
                    (p->quiz && p->answer[k].correct)) {
                    dv_round(c, x + DV_POLL_LEFT - 20, at - 5, 14, 14, 7, 7,
                             7, 7, rgb, 255);
                    dv_icon(c, wrong ? DV_ICON_CLOSE : DV_ICON_CHECK,
                            x + DV_POLL_LEFT - 13 -
                                dv_icon_size(wrong ? DV_ICON_CLOSE
                                                   : DV_ICON_CHECK) / 2,
                            at + 2 - dv_icon_size(wrong ? DV_ICON_CLOSE
                                                        : DV_ICON_CHECK) / 2,
                            DV_C_ON);
                }
            }
            at += DV_POLL_BAR;
        }
        at += DV_POLL_PAD;
        if (draw && p->open) {
            dv_probe_cell(DV_SPOT_ANSWER, (unsigned long)k, x, top, inner,
                          at - top);
        }
        if (draw && k + 1 < p->count && !p->results) {
            dv_blend(c, x + DV_POLL_LEFT, at - 1, inner - DV_POLL_LEFT, 1,
                     quiet, 80);
        }
    }
    if (p->adds) { /* a plus where the circles are */
        int aw = 0;
        int top = at;

        at += DV_POLL_PAD;
        if (draw) {
            int mid = x + 4 + DV_POLL_ROUND / 2;

            c->fill(c, mid - 6, at + lh / 2 - 1, 12, 2, link);
            c->fill(c, mid - 1, at + lh / 2 - 6, 2, 12, link);
        }
        at += dv_poll_words(c, add, DV_FONT_TEXT, link, x + DV_POLL_LEFT, at,
                            inner - DV_POLL_LEFT, draw, &aw) +
              DV_POLL_PAD;
        wide = aw + DV_POLL_LEFT > wide ? aw + DV_POLL_LEFT : wide;
        if (draw) {
            dv_probe_cell(DV_SPOT_ADD_ANSWER, 0UL, x, top, inner, at - top);
        }
    }
    if (p->why[0] != '\0') {
        at += 4;
        at += dv_poll_words(c, p->why, DV_FONT_TEXT, quiet, x, at, inner,
                            draw, &wide);
    }
    at += 6;
    if (draw) {
        int mid = x + (inner - foot_w) / 2;

        if (mid + foot_w + 8 > x + inner - time_w) {
            mid = x; /* no room in the middle beside the time */
        }
        (void)dv_text(c, DV_FONT_TEXT, voting || p->names ? link : quiet, mid,
                      at + c->ascent[DV_FONT_TEXT], foot,
                      (unsigned long)strlen(foot));
        if (voting || p->names) {
            dv_probe_cell(voting ? DV_SPOT_VOTE : DV_SPOT_VOTERS, 0UL, mid - 8,
                          at - 4, foot_w + 16, lh + 8);
        }
    }
    at += lh;
    wide = foot_w + time_w + 20 > wide ? foot_w + time_w + 20 : wide;
    wide = wide < DV_POLL_MIN_W ? DV_POLL_MIN_W : wide;
    *w = wide > *w ? wide : *w;
    *last = foot_w;
    return at - y;
}

/* A checklist: the same, its circles full where a thing is done. */
static int dv_todo_paint(dv_canvas *c, const tg_gui_message *m,
                         const dv_card *card, int own, int x, int y,
                         int inner, int time_w, int draw, int *w, int *last)
{
    static char item[260];
    unsigned long tint = own ? DV_C_OUT_REPLY : DV_C_ACTIVE;
    unsigned long quiet = own ? DV_C_OUT_DATE : DV_C_IN_DATE;
    unsigned long under = own ? DV_C_OUT : DV_C_IN;
    int foot_w = dv_text_width(c, DV_FONT_TEXT, card->line,
                               (unsigned long)strlen(card->line));
    int lh = c->height[DV_FONT_TEXT];
    int r = DV_POLL_ROUND / 2;
    int at = y;
    int wide = 0;
    int done;
    int k;

    at += dv_poll_words(c, card->name, DV_FONT_BOLD, DV_C_FG, x, at,
                        inner - inner / 8, draw, &wide);
    at += 2;
    at += dv_poll_words(c, TG_STR(MSG_X_CHECKLIST), DV_FONT_TEXT, quiet, x,
                        at, inner, draw, &wide);
    at += 4;
    for (k = 0; (done = dv_todo_item(m, k, item, sizeof(item))) >= 0; ++k) {
        int top = at;
        int aw = 0;

        if (draw && k > 0) {
            dv_blend(c, x + DV_POLL_LEFT, at - 1, inner - DV_POLL_LEFT, 1,
                     quiet, 80);
        }
        at += DV_POLL_PAD;
        if (draw) {
            int cy = at + (lh - DV_POLL_ROUND) / 2;

            dv_round(c, x + 4, cy, 2 * r, 2 * r, r, r, r, r,
                     done ? tint : quiet, 255);
            if (done) {
                dv_icon(c, DV_ICON_CHECK,
                        x + 4 + r - dv_icon_size(DV_ICON_CHECK) / 2,
                        cy + r - dv_icon_size(DV_ICON_CHECK) / 2, 0xffffffUL);
            } else {
                dv_round(c, x + 6, cy + 2, 2 * r - 4, 2 * r - 4, r - 2, r - 2,
                         r - 2, r - 2, under, 255);
            }
        }
        at += dv_poll_words(c, item, DV_FONT_TEXT, done ? quiet : DV_C_FG,
                            x + DV_POLL_LEFT, at, inner - DV_POLL_LEFT, draw,
                            &aw);
        wide = aw + DV_POLL_LEFT > wide ? aw + DV_POLL_LEFT : wide;
        at += DV_POLL_PAD;
        if (draw) {
            dv_probe_cell(DV_SPOT_ITEM, (unsigned long)k, x, top, inner,
                          at - top);
        }
    }
    at += 6;
    if (draw) {
        int mid = x + (inner - foot_w) / 2;

        mid = mid + foot_w + 8 > x + inner - time_w ? x : mid;
        (void)dv_text(c, DV_FONT_TEXT, quiet, mid,
                      at + c->ascent[DV_FONT_TEXT], card->line,
                      (unsigned long)strlen(card->line));
    }
    at += lh;
    wide = foot_w + time_w + 20 > wide ? foot_w + time_w + 20 : wide;
    wide = wide < DV_POLL_MIN_W ? DV_POLL_MIN_W : wide;
    *w = wide > *w ? wide : *w;
    *last = foot_w;
    return at - y;
}

/* ---- A bot's buttons ---- */

#define DV_KEY_H 36
#define DV_KEY_GAP 4

/* The button at *p, past its '[': its words into `label`, *p after its ']'.
   Returns how many letters they are. */
static unsigned long dv_key_read(const char **p, char *label,
                                 unsigned long size)
{
    const char *from = *p;
    const char *end = from;
    unsigned long len;

    while (*end != '\0' && *end != '\n' &&
           !(end[0] == ']' &&
             (end[1] == '\0' || end[1] == '\n' ||
              (end[1] == ' ' && end[2] == '[')))) {
        ++end;
    }
    len = (unsigned long)(end - from);
    len = len >= size ? size - 1UL : len;
    memcpy(label, from, (size_t)len);
    label[len] = '\0';
    *p = *end == ']' ? end + 1 : end;
    return len;
}

void dv_key_label(const tg_gui_message *m, int no, char *out,
                  unsigned long size)
{
    const char *p = m->text + tg_gui_buttons_at(m);

    out[0] = '\0';
    for (; no >= 0 && *p != '\0'; --no) {
        ++p; /* the '[' */
        (void)dv_key_read(&p, out, size);
        while (*p == ' ' || *p == '\n') {
            ++p;
        }
    }
    if (no >= 0) {
        out[0] = '\0';
    }
}

/* Under the bubble at (x, y), as wide as it: returns their height, and in *w
   the width they would like. */
static int dv_keys_paint(dv_canvas *c, const tg_gui_message *m,
                         const dv_spot *hot, int x, int y, int bw, int draw,
                         int *w)
{
    const char *p = m->text + tg_gui_buttons_at(m);
    unsigned long no = 0UL;
    int at = y;

    *w = 0;
    while (*p != '\0') {
        const char *q;
        int n = 1;
        int k;
        int from = x;

        for (q = p; *q != '\0' && *q != '\n'; ++q) {
            n += q[0] == ']' && q[1] == ' ' && q[2] == '[';
        }
        at += DV_KEY_GAP;
        for (k = 0; k < n; ++k, ++no) {
            char label[TG_GUI_NAME_MAX];
            unsigned long len;
            int kw;
            int to = x + (bw + DV_KEY_GAP) * (k + 1) / n - DV_KEY_GAP;

            ++p; /* the '[' */
            len = dv_key_read(&p, label, sizeof(label));
            kw = dv_text_width(c, DV_FONT_BOLD, label, len);
            if (kw * n + (n - 1) * DV_KEY_GAP + 24 * n > *w) {
                *w = kw * n + (n - 1) * DV_KEY_GAP + 24 * n;
            }
            if (draw) {
                int over = hot->kind == DV_SPOT_KEY && hot->id == m->id &&
                           hot->from == no;

                kw = kw > to - from - 12 ? to - from - 12 : kw;
                dv_round(c, from, at, to - from, DV_KEY_H, DV_BUBBLE_R_SMALL,
                         DV_BUBBLE_R_SMALL, DV_BUBBLE_R_SMALL,
                         DV_BUBBLE_R_SMALL, DV_C_SERVICE,
                         over ? 210 : DV_A_SERVICE);
                (void)dv_text_cut(c, DV_FONT_BOLD, 0xffffffUL,
                                  from + (to - from - kw) / 2,
                                  at + (DV_KEY_H - c->height[DV_FONT_BOLD]) /
                                           2 + c->ascent[DV_FONT_BOLD],
                                  label, to - from - 12);
                dv_probe_cell(DV_SPOT_KEY, no, from, at, to - from, DV_KEY_H);
            }
            from = to + DV_KEY_GAP;
            p += k + 1 < n; /* the space between two */
        }
        at += DV_KEY_H;
        p = *q == '\n' ? q + 1 : q;
    }
    return at - y;
}

/* The strip at the foot of a channel's post that takes comments: which of
   the `n` messages from i has them, -1 = none does, or one reads them. */
static int dv_comments_of(const tg_gui_state *state, int i, int n)
{
    int k;

    for (k = 0; k < n; ++k) {
        if (state->messages[i + k].is_post &&
            state->messages[i + k].has_comments &&
            (state->channel & TG_GUI_CHANNEL_COMMENTS) == 0) {
            return k;
        }
    }
    return -1;
}

/* Returns the width it would like; draws it at (x, y) with `draw` set. */
static int dv_comments_paint(dv_canvas *c, const tg_gui_message *m,
                             unsigned long at, int over, int x, int y, int w,
                             int r2, int r3, int draw)
{
    char text[64];
    int base = y + (DV_COMMENTS_H - c->height[DV_FONT_BOLD]) / 2 +
               c->ascent[DV_FONT_BOLD];
    int size = dv_icon_size(DV_ICON_COMMENTS);
    int go = dv_icon_size(DV_ICON_RIGHT);
    unsigned long n;

    if (m->comments > 1UL) {
        tg_locale_format(text, sizeof(text), TG_STR(MSG_G_D_COMMENTS),
                         m->comments);
    } else {
        tg_locale_format(text, sizeof(text), "%s",
                         m->comments == 1UL ? TG_STR(MSG_G_1_COMMENT)
                                            : TG_STR(MSG_G_COMMENTS));
    }
    for (n = (unsigned long)strlen(text); n > 0UL && text[n - 1UL] == '.';) {
        text[--n] = '\0'; /* the menu's dots */
    }
    if (draw) {
        if (over) {
            dv_round(c, x, y, w, DV_COMMENTS_H, 0, 0, r2, r3, DV_C_OVER, 255);
        }
        dv_blend(c, x, y, w, 1, DV_C_IN_SHADOW, 48);
        dv_icon(c, DV_ICON_COMMENTS, x + 10, y + (DV_COMMENTS_H - size) / 2,
                DV_C_ACTIVE_TEXT);
        (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + 18 + size,
                          base, text, w - 26 - size - go);
        dv_icon(c, DV_ICON_RIGHT, x + w - go - 4,
                y + (DV_COMMENTS_H - go) / 2, DV_C_ACTIVE_TEXT);
        dv_probe_cell(DV_SPOT_COMMENTS, at, x, y, w, DV_COMMENTS_H);
    }
    return 26 + size + go + 16 + dv_text_width(c, DV_FONT_BOLD, text, n);
}

#define DV_A_PICKED 76

/* The corners of a bubble, clockwise from the top left one: small where it
   joins its neighbour, none at its tail. */
static void dv_corners(const tg_gui_message *m, const dv_box *b, int *r)
{
    r[0] = r[1] = r[2] = r[3] = DV_BUBBLE_R;
    if (DV_OUT(m)) {
        r[1] = b->joined_prev ? DV_BUBBLE_R_SMALL : DV_BUBBLE_R;
        r[2] = b->joined_next ? DV_BUBBLE_R_SMALL : 0;
    } else {
        r[0] = b->joined_prev ? DV_BUBBLE_R_SMALL : DV_BUBBLE_R;
        r[3] = b->joined_next ? DV_BUBBLE_R_SMALL : 0;
    }
}

/* The blue over the messages selected: all the bubble at (x, y), or the
   parts of it that are. */
static void dv_picked_paint(dv_canvas *c, const tg_gui_message *m,
                            const dv_box *b, int n, int x, int y)
{
    int r[4];
    int count = 0;
    int k;

    for (k = 0; k < n; ++k) {
        count += m[k].picked != 0;
    }
    if (count == n) {
        dv_corners(m, b, r);
        dv_round(c, x, y, b->bw, b->bh, r[0], r[1], r[2], r[3], DV_C_ACTIVE,
                 DV_A_PICKED);
        return;
    }
    for (k = 0; k < n; ++k) {
        if (m[k].picked) {
            dv_blend(c, x + b[k].cell.x, y + b[k].cell.y, b[k].cell.w,
                     b[k].cell.h, DV_C_ACTIVE, DV_A_PICKED);
        }
    }
}

/* Measures message i, or the album of n that starts there, for a bubble up
   to `max` wide into b[0].bw, .bh and every part's cell; with `draw` set,
   draws it at (x, y) in the size they hold. */
/* "via @bot", with something to click, `gap` after x; its width with that,
   0 = by none. */
static int dv_via_paint(dv_canvas *c, const tg_gui_message *m,
                        unsigned long rgb, int x, int y, int gap, int most,
                        int draw)
{
    char name[sizeof(m->via) + 1];
    char line[sizeof(m->via) + 40];
    int w;

    if (m->via[0] == '\0' || most <= gap + 20) {
        return 0;
    }
    sprintf(name, "@%.*s", (int)sizeof(m->via) - 1, m->via);
    tg_locale_format(line, sizeof(line), TG_STR(MSG_M_VIA), name);
    w = dv_text_width(c, DV_FONT_TEXT, line, (unsigned long)strlen(line));
    w = w > most - gap ? most - gap : w;
    if (draw) {
        (void)dv_text_cut(c, DV_FONT_TEXT, rgb, x + gap,
                          y + c->ascent[DV_FONT_TEXT], line, w);
        dv_probe_cell(DV_SPOT_VIA, 0UL, x + gap, y, w,
                      c->height[DV_FONT_TEXT]);
    }
    return w + gap;
}

static void dv_message(dv_canvas *c, const tg_gui_state *state,
                       const dv_chat *v, int i, int n, int max, dv_box *b,
                       int x, int y, int draw)
{
    static dv_label l;
    static dv_page page;
    const dv_files *f = &v->files;
    static dv_card card;
    const dv_poll *poll = 0;
    const tg_gui_message *m = &state->messages[i];
    const tg_gui_message *end = m + n - 1; /* the time is the last one's */
    const tg_gui_message *liked = m;
    int kind = dv_kind(state, m, &l);
    int album = n > 1 && kind != DV_FILE;
    int cap = album ? b->captioned - i : 0;
    int joined_prev = b->joined_prev;
    int joined_next = b->joined_next;
    int *bw = &b->bw;
    int *bh = &b->bh;
    unsigned long service = DV_OUT(m) ? DV_C_OUT_SERVICE : DV_C_ACTIVE_TEXT;
    unsigned long date_rgb = DV_OUT(m) ? DV_C_OUT_DATE : DV_C_IN_DATE;
    unsigned long bg = DV_OUT(m) ? DV_C_OUT : DV_C_IN;
    unsigned long from;
    unsigned long to;
    int lh = c->height[DV_FONT_TEXT];
    int asc = c->ascent[DV_FONT_TEXT];
    int faces = dv_faces(state) && !DV_OUT(m);
    int photo = kind == DV_PHOTO || kind == DV_CLIP || kind == DV_MAP ||
                DV_LOOSE(kind);
    int named = (faces || m->is_post) && !joined_prev &&
                !DV_LOOSE(kind) && m->sender[0] != '\0';
    int paged = n == 1 && !dv_no_pages && dv_page_read(m, &page);
    int linked = m->has_photo && state->inline_photos && !dv_no_pages &&
                 m->photo_is_link != TG_PHOTO_IS_MAP &&
                 (m->photo_is_link || paged) && !dv_pictures_waits(m);
    int alone;
    int over;      /* the words over the picture, the page over them */
    int last_seen; /* the picture is what the bubble ends with */
    int part;
    int inner;
    int time_w = dv_time_width(c, end);
    int photo_w = 0;
    int photo_h = 0;
    int photo_at = 0;
    int link_w = 0;
    int link_h = 0;
    int lines;
    int last;       /* what the row the time may share holds */
    int chips_h = 0;
    int w = 0;
    int wrap;
    int k;
    int at;
    int r[4];
    int r0;
    int r1;
    int r2;
    int r3;
    int left = x + DV_MSG_PAD_X;
    int head = named || m->fwd_len != 0 || m->reply_text[0] != '\0' ||
               (m->via[0] != '\0' && !DV_LOOSE(kind));
    int talk = dv_comments_of(state, i, n);
    int strip = talk >= 0 ? DV_COMMENTS_H : 0;
    int bare; /* on nothing but the background */
    int sent = DV_CARD_NONE; /* a person or a place */
    unsigned long his[3]; /* the colours of who wrote it */
    int colors = dv_by_colors(state, tg_gui_message_by(m), m->sender_color,
                              m->from_id_hi, m->from_id_lo, his);
    int known = colors != 0;
    dv_ink ink;

    if (!known) {
        colors = 1;
        his[0] = dv_peer_color(m->sender_color, m->from_id_hi, m->from_id_lo);
    }
    dv_words(m + cap, kind, &from, &to);
    if (kind == DV_WORDS && n == 1) {
        poll = dv_poll_of(&v->polls, m);
        sent = poll == 0 ? dv_card_read(m, &card) : DV_CARD_NONE;
        to = poll != 0 || sent != DV_CARD_NONE ? from : to;
    }
    if (kind == DV_MAP) {
        (void)dv_card_read(m, &card);
        head = head || card.lines > 0;
        to = from;
    }
    alone = photo && to == from;
    over = m[cap].above && to > from && !DV_LOOSE(kind) && kind != DV_MAP;
    last_seen = over && photo && liked->reactions.count == 0 && !m->fact;
    bare = DV_LOOSE(kind) && alone && !head && strip == 0;
    for (k = 0; k < n && liked->reactions.count == 0; ++k) {
        liked = m[k].reactions.count != 0 ? m + k : m;
    }
    if (album) {
        photo_w = max;
        if (!draw) {
            dv_cell cell[DV_ALBUM_MAX];

            for (k = 0; k < n; ++k) {
                cell[k].w = (int)m[k].photo_width;
                cell[k].h = (int)m[k].photo_height;
            }
            photo_h = dv_album_layout(cell, n, max);
            for (k = 0; k < n; ++k) {
                b[k].cell = cell[k];
            }
        } else {
            for (k = 0; k < n; ++k) {
                if (b[k].cell.y + b[k].cell.h - b[0].cell.y > photo_h) {
                    photo_h = b[k].cell.y + b[k].cell.h - b[0].cell.y;
                }
            }
        }
    } else if (photo) {
        dv_photo_size(m, max, &photo_w, &photo_h);
        if (kind == DV_DIE) {
            photo_w = DV_DIE_SIZE;
            photo_h = DV_DIE_SIZE + lh + 10; /* the time goes under it */
        } else if (kind == DV_FACES) {
            unsigned long index[DV_FACES_MAX];

            photo_w = dv_smiles(m, index) * DV_FACE_W;
            photo_w = photo_w < DV_FACES_W ? DV_FACES_W : photo_w;
            photo_h = DV_FACE + lh + 12;
            if (dv_face_moves(c, m, &index[1], &index[2])) {
                photo_w = max < DV_FACE_MOVES ? max : DV_FACE_MOVES;
                photo_h = photo_w;
            }
        }
        if ((!alone || (DV_LOOSE(kind) && !bare)) && photo_w < 200) {
            photo_w = max < 200 ? max : 200;
        }
        max = photo_w;
    }
    inner = max - 2 * DV_MSG_PAD_X;
    wrap = inner;
    last = photo ? inner : 0;
    dv_corners(m, b, r);
    r0 = r[0];
    r1 = r[1];
    r2 = r[2];
    r3 = r[3];
    if (draw) {
        if (!bare && (!alone || head || liked->reactions.count != 0 ||
                      strip != 0)) {
            dv_round(c, x, y, *bw, *bh, r0, r1, r2, r3, bg, 255);
            dv_blend(c, x + r3, y + *bh, *bw - r2 - r3, 1,
                     DV_OUT(m) ? DV_C_OUT_SHADOW : DV_C_IN_SHADOW, 48);
        }
        if (!joined_next && !alone) {
            dv_tail(c, DV_OUT(m) ? x + *bw : x, y + *bh,
                    DV_OUT(m) ? 1 : -1, bg);
        }
        inner = *bw - 2 * DV_MSG_PAD_X;
        if (strip != 0) {
            (void)dv_comments_paint(c, m + talk, (unsigned long)talk,
                                    v->hot.kind == DV_SPOT_COMMENTS &&
                                        v->hot.id == m->id,
                                    x, y + *bh - strip, *bw, r2, r3, 1);
        }
    }

    at = y + (photo && !head && !over ? 0 : DV_MSG_PAD_Y);
    if (named) {
        dv_marks marks;
        char tag[TG_GUI_INPUT_NAME_MAX];
        int role = -1;
        int tag_w = 0;
        int via_w;

        tag[0] = '\0';
        if (faces && m->from_user) {
            role = tg_gui_session_name_tag(m->from_id_hi, m->from_id_lo, tag,
                                           sizeof(tag));
        }
        if (role >= 0) {
            tag_w = dv_role_paint(c, tag, role, date_rgb, left + inner, at,
                                  inner / 2, draw);
        }
        dv_named_marks(state, m, his[0], bg, &marks);
        via_w = dv_via_paint(c, m, service, 0, 0, 5, inner / 2, 0);
        if (draw) {
            k = dv_text_cut(c, DV_FONT_BOLD, his[0], left,
                            at + c->ascent[DV_FONT_BOLD], m->sender,
                            inner - tag_w - via_w -
                                dv_marks_paint(c, &marks, 0, 0, 0));
            k += dv_marks_paint(c, &marks, left + k,
                                at + c->ascent[DV_FONT_BOLD] / 2 + 1, 1);
            (void)dv_via_paint(c, m, service, left + k,
                               at + c->ascent[DV_FONT_BOLD] - asc, 5,
                               via_w, 1);
        } else {
            k = dv_text_width(c, DV_FONT_BOLD, m->sender,
                              (unsigned long)strlen(m->sender)) +
                dv_marks_paint(c, &marks, 0, 0, 0) + tag_w + via_w;
            w = k > w ? k : w;
        }
        at += c->height[DV_FONT_BOLD];
    }
    if (!named && m->via[0] != '\0' && !DV_LOOSE(kind)) {
        k = dv_via_paint(c, m, service, left, at, 0, inner, draw);
        w = k > w ? k : w;
        at += lh;
    }
    if (m->fwd_len != 0) {
        char line[TG_GUI_NAME_MAX * 3];
        unsigned long n = (unsigned long)m->fwd_len;

        if (n >= sizeof(line)) {
            n = sizeof(line) - 1UL;
        }
        memcpy(line, m->text, (size_t)n);
        while (n > 0UL && line[n - 1UL] == '\n') {
            --n;
        }
        line[n] = '\0';
        tg_gui_strip_markers(line, sizeof(line), line);
        if (draw) {
            (void)dv_text_cut(c, DV_FONT_TEXT, service, left, at + asc, line,
                              inner);
        } else {
            k = dv_text_width(c, DV_FONT_TEXT, line,
                              (unsigned long)strlen(line));
            w = k > w ? k : w;
        }
        at += lh;
    }
    if (m->reply_text[0] != '\0') {
        at += 2;
        if (!draw) {
            b->quote.x = DV_MSG_PAD_X;
            b->quote.y = at - y;
            b->quote.w = max; /* the bubble's, once that is known */
            b->quote.h = DV_REPLY_H;
        }
        if (draw) {
            unsigned long rgb[3];

            k = dv_reply_colors(state, m, rgb);
            dv_reply_paint(c, m->reply_text, m->reply_named, left, at, inner,
                           rgb, k, bg);
        } else {
            k = dv_reply_width(c, m->reply_text, m->reply_named);
            w = k > w ? k : w;
        }
        at += DV_REPLY_H + DV_REPLY_GAP;
    }
    if (w > inner) {
        w = inner;
    }
    if (kind == DV_MAP) {
        at += dv_card_over(c, &card, DV_OUT(m), left, at, inner, draw, &w);
        w = w > inner ? inner : w;
    }
    ink.text = DV_C_FG;
    ink.link = DV_OUT(m) ? DV_C_OUT_LINK : DV_C_ACTIVE_TEXT;
    ink.mono = DV_OUT(m) ? DV_C_OUT_MONO : DV_C_IN_MONO;
    ink.under = bg;
    /* what is seen, the words, the page of a link: or the other way round */
    for (part = 0; part < 3; ++part) {
        if (photo && part == (over ? 2 : 0)) {
            int under = over ? !last_seen
                             : !alone || liked->reactions.count != 0;

            if (over) {
                at += 5;
            } else if (head) {
                at += 3;
            }
            photo_at = at - y;
            if (draw) { /* the corners are the bubble's */
                int c0 = head || over ? 0 : r0;
                int c1 = head || over ? 0 : r1;
                int c2 = under || strip != 0 ? 0
                         : r2 == 0           ? DV_BUBBLE_R_SMALL
                                             : r2;
                int c3 = under || strip != 0 ? 0
                         : r3 == 0           ? DV_BUBBLE_R_SMALL
                                             : r3;

                for (k = 0; k < n; ++k) {
                    dv_cell one;
                    int top;
                    int right;
                    int bottom;

                    one.x = 0;
                    one.y = 0;
                    one.w = *bw;
                    one.h = photo_h;
                    if (album) {
                        one = b[k].cell;
                        one.y -= photo_at;
                        kind = dv_kind(state, m + k, &l);
                    }
                    top = one.y == 0;
                    right = one.x + one.w == *bw;
                    bottom = one.y + one.h == photo_h;
                    dv_seen_paint(c, m + k, f, i + k, kind, &l, x + one.x,
                                  at + one.y,
                                  one.w, one.h, top && one.x == 0 ? c0 : 0,
                                  top && right ? c1 : 0,
                                  bottom && right ? c2 : 0,
                                  bottom && one.x == 0 ? c3 : 0);
                }
            }
            if (!album && !draw && kind != DV_MAP &&
                (!DV_LOOSE(kind) || kind == DV_RING)) {
                /* those have nothing to open */
                b->media.x = 0;
                b->media.y = photo_at;
                b->media.w = photo_w;
                b->media.h = photo_h;
            }
            w = inner;
            at += photo_h + (under ? DV_MSG_PAD_Y - 2 : 0);
        }
        if (part == 1) {
            for (k = album ? cap : 0; k < (album ? cap + 1 : n); ++k) {
                const tg_gui_message *p = m + k; /* or file by file */
                int row = at;
                int j;

                if (k > 0 && !album) {
                    kind = dv_kind(state, p, &l);
                    dv_words(p, kind, &from, &to);
                    at += DV_FILE_GAP;
                }
                if (kind == DV_FILE) {
                    int tall = dv_file_row(c, state, f, i + k, &l, left, at,
                                           inner,
                                           draw, &w, &last);

                    if (!draw) {
                        b[k].media.x = DV_MSG_PAD_X;
                        b[k].media.y = at - y;
                        b[k].media.w = max - 2 * DV_MSG_PAD_X;
                        b[k].media.h = tall;
                    }
                    at += tall;
                    at += to > from ? 5 : 0;
                }
                lines = to > from ? dv_wrap(c, p->text, from, to, wrap) : 0;
                ink.open = p->spoiler_open;
                if (draw && !dv_probe.on && !dv_probe.words) {
                    unsigned long own =
                        DV_OUT(m) ? DV_C_OUT_REPLY : DV_C_IN_REPLY;
                    int plain = DV_OUT(m) || !known;

                    dv_cites_paint(c, lines, left, at, inner,
                                   plain ? &own : his,
                                   plain ? 1 : colors, bg);
                }
                for (j = 0; j < lines; ++j) {
                    int style = dv_lines[j].style;
                    int top = at + dv_lines[j].y;

                    w = dv_lines[j].w > w ? dv_lines[j].w : w;
                    last = dv_lines[j].cite != 0 ? inner : dv_lines[j].w;
                    if (draw && dv_probe.words) {
                        if (dv_probe.near == p->text
                                ? j == 0 || dv_probe.y >= top
                                : dv_probe.near == 0 && dv_probe.y >= top &&
                                      dv_probe.y < top + lh) {
                            dv_probe.text = p->text;
                            dv_probe.at = dv_lines[j].from;
                            (void)dv_styled(c, p->text, dv_lines[j].from,
                                            dv_lines[j].from + dv_lines[j].len,
                                            &style, left + dv_lines[j].x,
                                            top + asc,
                                            &ink);
                        }
                    } else if (draw && top + lh > c->clip_y &&
                        top < c->clip_y + c->clip_h &&
                        (!dv_probe.on || (dv_probe.y >= top &&
                                          dv_probe.y < top + lh))) {
                        (void)dv_styled(c, p->text, dv_lines[j].from,
                                        dv_lines[j].from + dv_lines[j].len,
                                        &style,
                                        left + dv_lines[j].x, top + asc, &ink);
                    }
                }
                at += lines > 0 ? dv_lines_h : 0;
                if (n > 1 && !album && !draw) { /* a click on it is about it */
                    b[k].cell.x = 0;
                    b[k].cell.y = row - y;
                    b[k].cell.w = max;
                    b[k].cell.h = at - row;
                }
            }
            if (poll != 0) {
                at += dv_poll_paint(c, poll, v->polls.send, v->polls.add,
                                    DV_OUT(m), left, at,
                                    inner, time_w, draw, &w, &last);
            }
            if (sent == DV_CARD_TODO) {
                at += dv_todo_paint(c, m, &card, DV_OUT(m), left, at, inner,
                                    time_w,
                                    draw, &w, &last);
            } else if (sent != DV_CARD_NONE) {
                at += dv_card_paint(c, sent, &card, DV_OUT(m), left, at,
                                    inner, draw,
                                    &w, &last);
            }
            if (w > inner) {
                w = inner;
            }
        }
        if (part != (over ? 0 : 2)) {
            continue;
        }
        if (paged) {
            int tall;

            at += over ? 2 : to > from ? 5 : 2;
            if (DV_OUT(m) || !known) {
                his[0] = DV_OUT(m) ? DV_C_OUT_REPLY : DV_C_IN_REPLY;
                colors = 1;
            }
            tall = dv_page_paint(c, m, &page, f, i, linked, his, colors, bg,
                                 left,
                                 at, inner, draw ? b->media.h : 0, draw, &w);
            if (!draw) { /* a click on it is one on the link */
                b->media.x = DV_MSG_PAD_X;
                b->media.y = at - y;
                b->media.w = max;
                b->media.h = tall;
            }
            at += tall + 3;
            last = inner; /* the time goes under it */
        } else if (linked) {
            dv_photo_size(m, draw ? inner : max - 2 * DV_MSG_PAD_X, &link_w,
                          &link_h);
            at += over ? 2 : 6;
            if (!draw) { /* a click on it is one on the link */
                b->media.x = DV_MSG_PAD_X;
                b->media.y = at - y;
                b->media.w = link_w;
                b->media.h = link_h;
            }
            if (draw) {
                dv_picture_paint(c, m, left, at, link_w, link_h,
                                 DV_BUBBLE_R_SMALL, DV_BUBBLE_R_SMALL,
                                 DV_BUBBLE_R_SMALL, DV_BUBBLE_R_SMALL);
            }
            w = link_w > w ? link_w : w;
            at += link_h + 4;
            last = inner; /* the time goes under it */
        }
    }
    if (album && !draw) {
        for (k = 0; k < n; ++k) {
            b[k].cell.y += photo_at;
            b[k].media = b[k].cell;
        }
    }
    if (m->fact && !bare && !alone) {
        const char *words = TG_STR(MSG_M_FACT);
        int tw = dv_text_width(c, DV_FONT_BOLD, words,
                               (unsigned long)strlen(words));

        at += 6;
        if (draw) {
            dv_blend(c, left, at, inner, 1, service, 70);
            (void)dv_text(c, DV_FONT_BOLD, service, left,
                          at + (DV_INSTANT_H - c->height[DV_FONT_BOLD]) / 2 +
                              c->ascent[DV_FONT_BOLD],
                          words, (unsigned long)strlen(words));
            dv_probe_cell(DV_SPOT_FACT, 0UL, left, at, inner, DV_INSTANT_H);
        }
        w = tw > w ? tw : w;
        last = tw;
        at += DV_INSTANT_H;
    }
    if (liked->reactions.count != 0) {
        int cx = left;

        chips_h = DV_CHIP_H;
        at += alone ? 0 : 5;
        for (k = 0;
             k < (int)liked->reactions.count && k < TG_REACTION_MAX; ++k) {
            const tg_reaction *r = &liked->reactions.items[k];
            char text[32];
            /* three at most, and all of them known: the faces say more */
            int fw = tg_reactions_faces(&liked->reactions)
                         ? dv_chip_faces(c, &liked->reactions, k, 0, 0, 0UL,
                                         0UL, 0, 0)
                         : 0;
            int n = dv_chip_text(r, fw > 0, text);
            int tw = dv_text_width(c, DV_FONT_BOLD, text, (unsigned long)n);
            int tag = (liked->reactions.min & TG_REACTIONS_TAGS) != 0;
            int chip = tag ? tags_chip(c, r, 0UL, 0, 0, 0UL, 0, 0UL, 0)
                           : tw + (fw > 0 ? fw + 15 : 16);

            if (cx > left && cx + chip > left + inner) {
                cx = left;
                at += DV_CHIP_H + DV_CHIP_GAP;
            }
            if (draw && tag) {
                (void)tags_chip(c, r, 0UL, cx, at,
                                bare        ? DV_C_SERVICE
                                : DV_OUT(m) ? DV_C_OUT_REPLY
                                            : DV_C_ACTIVE,
                                bare ? DV_A_SERVICE : 255,
                                bare ? 0xffffffUL : DV_C_ON, 1);
            } else if (draw) {
                unsigned long tint = bare        ? DV_C_SERVICE
                                     : DV_OUT(m) ? DV_C_OUT_REPLY
                                                 : DV_C_ACTIVE;

                dv_round(c, cx, at, chip, DV_CHIP_H, DV_CHIP_H / 2,
                         DV_CHIP_H / 2, DV_CHIP_H / 2, DV_CHIP_H / 2, tint,
                         r->chosen ? 255 : bare ? DV_A_SERVICE : 40);
                (void)dv_text(c, DV_FONT_BOLD,
                              bare        ? 0xffffffUL
                              : r->chosen ? DV_C_ON
                                          : service,
                              cx + 8,
                              at + (DV_CHIP_H - c->height[DV_FONT_BOLD]) / 2 +
                                  c->ascent[DV_FONT_BOLD],
                              text, (unsigned long)n);
                if (fw > 0) {
                    (void)dv_chip_faces(
                        c, &liked->reactions, k, cx + 8 + tw + 4,
                        at + (DV_CHIP_H - DV_CHIP_FACE) / 2,
                        bare        ? DV_C_SERVICE
                        : DV_OUT(m) ? DV_C_OUT
                                    : DV_C_IN,
                        tint, r->chosen ? 255 : bare ? DV_A_SERVICE : 40, 1);
                }
            }
            dv_probe_cell(DV_SPOT_REACT,
                          (unsigned long)((liked - m) * 16 + k), cx, at, chip,
                          DV_CHIP_H);
            cx += chip + DV_CHIP_GAP;
        }
        last = cx - DV_CHIP_GAP - left;
        w = last > w ? last : w;
        at += DV_CHIP_H;
    }
    if (bare || last_seen || (alone && chips_h == 0)) {
        if (draw) { /* the time on the picture */
            int tw = time_w + 16;
            int ty = (bare ? y + photo_at + photo_h : y + *bh - strip) - 6 -
                     (lh + 2);

            dv_round(c, x + *bw - 6 - tw, ty, tw, lh + 2, 10, 10, 10, 10,
                     bare ? DV_C_SERVICE : 0x000000UL,
                     bare ? DV_A_SERVICE : 84);
            (void)dv_time_paint(c, end, x + *bw - 6 - 8, ty + 1 + asc,
                                0xffffffUL, 0xffffffUL);
        } else {
            *bw = photo_w;
            *bh = at - y + strip;
        }
        return;
    }
    if (!draw) {
        if (last + 12 + time_w <= inner) {
            w = last + 12 + time_w > w ? last + 12 + time_w : w;
        } else {
            at += lh;
            w = time_w > w ? time_w : w;
        }
        if (strip != 0) {
            k = dv_comments_paint(c, m + talk, 0UL, 0, 0, 0, 0, 0, 0, 0) -
                2 * DV_MSG_PAD_X;
            k = k > inner ? inner : k;
            w = k > w ? k : w;
        }
        *bw = photo ? photo_w : w + 2 * DV_MSG_PAD_X;
        *bh = at - y + DV_MSG_PAD_Y + strip;
        return;
    }
    (void)dv_time_paint(c, end, x + *bw - DV_MSG_PAD_X + 2,
                        y + *bh - strip - DV_MSG_PAD_Y + 3 - lh + asc, date_rgb,
                        DV_OUT(m) ? DV_C_SENT : date_rgb);
}

/* A date, or what Telegram says about the chat, on a dark pill. */
static int dv_pill(dv_canvas *c, const char *text, int x, int y, int w,
                   int draw)
{
    int lh = c->height[DV_FONT_BOLD];
    unsigned long len = dv_shown_len(text);
    int lines = dv_wrap(c, text, 0UL, len, w - 2 * DV_SERVICE_PAD_X - 20);
    int widest = 0;
    int h;
    int r;
    int k;

    if (lines > 8) {
        lines = 8;
    }
    h = lines * lh + 7;
    if (!draw) {
        return h;
    }
    for (k = 0; k < lines; ++k) { /* wrapped regular, drawn bold: wider */
        int bw = dv_text_width(c, DV_FONT_BOLD, text + dv_lines[k].from,
                               dv_lines[k].len);

        widest = bw > widest ? bw : widest;
    }
    widest += 2 * DV_SERVICE_PAD_X;
    r = h < 28 ? h / 2 : 13;
    dv_round(c, x + (w - widest) / 2, y, widest, h, r, r, r, r, DV_C_SERVICE,
             DV_A_SERVICE);
    for (k = 0; k < lines; ++k) {
        int bw = dv_text_width(c, DV_FONT_BOLD, text + dv_lines[k].from,
                               dv_lines[k].len);

        (void)dv_text(c, DV_FONT_BOLD, 0xffffffUL, x + (w - bw) / 2,
                      y + 3 + k * lh + c->ascent[DV_FONT_BOLD],
                      text + dv_lines[k].from, dv_lines[k].len);
    }
    return h;
}

/* A picture suggested for a profile, in the middle of the chat: its circle,
   the line of the message and a button. Returns the height; *at = its box
   from (x, y), w wide. */
#define DV_OFFER_W 210
#define DV_OFFER_DISC 120
#define DV_OFFER_PAD 12

static int dv_offer(dv_canvas *c, const tg_gui_message *m, int x, int y,
                    int w, int draw, dv_cell *at)
{
    static tg_gui_message disc;
    const char *go = TG_STR(MSG_X_PHOTO_VIEW);
    int wide = w - 20 < DV_OFFER_W ? w - 20 : DV_OFFER_W;
    int inner = wide - 2 * DV_OFFER_PAD;
    int button = c->height[DV_FONT_BOLD] + 12;
    int tw = dv_text_width(c, DV_FONT_BOLD, go, (unsigned long)strlen(go));
    int words;

    tw = tw > inner - 24 ? inner - 24 : tw;
    at->x = (w - wide) / 2;
    at->y = 0;
    at->w = wide;
    x += at->x;
    if (draw) {
        dv_round(c, x, y, wide, at->h, 16, 16, 16, 16,
                 DV_C_SERVICE, DV_A_SERVICE);
        disc = *m;
        disc.round = 1;
        disc.photo_hidden = 0;
        dv_picture_paint(c, &disc, x + (wide - DV_OFFER_DISC) / 2,
                         y + DV_OFFER_PAD, DV_OFFER_DISC, DV_OFFER_DISC,
                         DV_OFFER_DISC / 2, DV_OFFER_DISC / 2,
                         DV_OFFER_DISC / 2, DV_OFFER_DISC / 2);
    }
    y += DV_OFFER_PAD + DV_OFFER_DISC + 8;
    words = dv_wrapped(c, DV_FONT_TEXT, 0xffffffUL, x + DV_OFFER_PAD, y,
                       inner, m->text, 1, draw) *
            (c->height[DV_FONT_TEXT] + 3);
    y += words + 8;
    if (draw) {
        dv_round(c, x + (wide - tw) / 2 - 12, y, tw + 24, button, button / 2,
                 button / 2, button / 2, button / 2, 0xffffffUL, 48);
        (void)dv_text_cut(c, DV_FONT_BOLD, 0xffffffUL, x + (wide - tw) / 2,
                          y + 6 + c->ascent[DV_FONT_BOLD], go, tw);
    }
    at->h = 2 * DV_OFFER_PAD + DV_OFFER_DISC + 16 + words + button;
    return at->h;
}

/* ---- The history ---- */

static unsigned long dv_mash(unsigned long key, const void *data,
                             unsigned long n)
{
    const unsigned char *p = (const unsigned char *)data;

    while (n-- > 0UL) {
        key = ((key ^ *p++) * 16777619UL) & 0xffffffffUL;
    }
    return key;
}

/* Changes with all that a height depends on. */
static unsigned long dv_chat_key(const tg_gui_state *state, int w,
                                 unsigned long unread)
{
    unsigned long key = 2166136261UL;
    unsigned long looks = tg_mtproto_name_looks_gen();
    unsigned long tags = tg_mtproto_ranks_gen();
    unsigned long ruled = dv_pictures_ruled();
    int i;

    key = dv_mash(key, &w, sizeof(w));
    key = dv_mash(key, &ruled, sizeof(ruled));
    key = dv_mash(key, &dv_no_pages, sizeof(dv_no_pages));
    key = dv_mash(key, &state->message_count, sizeof(state->message_count));
    key = dv_mash(key, &state->inline_photos, sizeof(state->inline_photos));
    i = dv_faces(state);
    key = dv_mash(key, &i, sizeof(i));
    key = dv_mash(key, &state->channel, sizeof(state->channel));
    key = dv_mash(key, &unread, sizeof(unread));
    key = dv_mash(key, &looks, sizeof(looks)); /* what stands by a name */
    key = dv_mash(key, &tags, sizeof(tags));
    for (i = 0; i < state->message_count; ++i) {
        const tg_gui_message *m = &state->messages[i];
        unsigned long effect = dv_effect_of(m);

        key = dv_mash(key, &effect, sizeof(effect));
        key = dv_mash(key, m->text, (unsigned long)strlen(m->text));
        key = dv_mash(key, m->sender, (unsigned long)strlen(m->sender));
        key = dv_mash(key, m->via, (unsigned long)strlen(m->via));
        key = dv_mash(key, m->author, (unsigned long)strlen(m->author));
        key = dv_mash(key, m->time, (unsigned long)strlen(m->time));
        key = dv_mash(key, m->reply_text,
                      (unsigned long)strlen(m->reply_text));
        key = dv_mash(key, &m->id, sizeof(m->id));
        key = dv_mash(key, &m->day, sizeof(m->day));
        key = dv_mash(key, &m->read_state, sizeof(m->read_state));
        key = dv_mash(key, &m->has_photo, sizeof(m->has_photo));
        key = dv_mash(key, &m->fact, sizeof(m->fact));
        key = dv_mash(key, &m->above, sizeof(m->above));
        key = dv_mash(key, &m->photo_only, sizeof(m->photo_only));
        key = dv_mash(key, &m->photo_width, sizeof(m->photo_width));
        key = dv_mash(key, &m->photo_height, sizeof(m->photo_height));
        key = dv_mash(key, &m->reactions, sizeof(m->reactions));
        key = dv_mash(key, &m->album_hi, sizeof(m->album_hi));
        key = dv_mash(key, &m->album_lo, sizeof(m->album_lo));
        key = dv_mash(key, &m->has_document, sizeof(m->has_document));
        key = dv_mash(key, &m->story_id, sizeof(m->story_id));
        key = dv_mash(key, &m->playable, sizeof(m->playable));
        key = dv_mash(key, &m->buttons, sizeof(m->buttons));
        key = dv_mash(key, &m->has_comments, sizeof(m->has_comments));
        key = dv_mash(key, &m->comments, sizeof(m->comments));
    }
    return key != 0UL ? key : 1UL;
}

static int dv_has_day(const tg_gui_state *state, int i)
{
    return state->messages[i].day != 0UL &&
           (i == 0 || state->messages[i].day != state->messages[i - 1].day);
}

/* The first message not read yet is among these. */
static int dv_has_unread(const dv_chat *v, const tg_gui_state *state, int i,
                         int n)
{
    while (n-- > 0) {
        if (v->unread != 0UL && state->messages[i + n].id == v->unread) {
            return 1;
        }
    }
    return 0;
}

void dv_chat_layout(dv_canvas *c, dv_chat *v, const tg_gui_state *state,
                    int w)
{
    unsigned long key =
        dv_mash(dv_chat_key(state, w, v->unread), v->polls.poll,
                (unsigned long)v->polls.count * sizeof(v->polls.poll[0]));
    int faces = dv_faces(state);
    int at = 0;
    int i;
    int k;
    int n;

    if (v->card != 0) {
        key = dv_mash(key, v->card, sizeof(*v->card));
    }
    if (v->key == key) {
        return;
    }
    v->key = key;
    v->w = w;
    v->card_h = v->card != 0 ? dv_stranger_h(c, v->card, w) : 0;
    at = v->card_h;
    v->count = state->message_count;
    for (i = 0; i < v->count; i += n) {
        const tg_gui_message *m = &state->messages[i];
        dv_box *b = &v->box[i];
        int captioned;
        int day = dv_has_day(state, i);
        int left = faces && !DV_OUT(m) ? DV_MSG_PHOTO_X + DV_MSG_PHOTO_SKIP
                                       : DV_MSG_SIDE;
        int max = w - left - DV_MSG_FAR;

        n = dv_album(state, i, &captioned);
        memset(b, 0, sizeof(*b));
        b->parts = n;
        b->captioned = captioned;
        b->y = at;
        if (day) {
            b->day_h = DV_SERVICE_TOP + dv_pill(c, "0", 0, 0, w, 0) + 2;
        }
        if (dv_has_unread(v, state, i, n)) {
            b->bar_h = DV_UNREAD_H + 2 * DV_UNREAD_GAP;
            b->day_h += b->bar_h;
        }
        b->joined_prev = (unsigned char)(i > 0 && !day && b->bar_h == 0 &&
                                         dv_joined(&state->messages[i - 1],
                                                   m));
        b->joined_next = (unsigned char)(i + n < v->count &&
                                         !dv_has_day(state, i + n) &&
                                         !dv_has_unread(v, state, i + n, 1) &&
                                         dv_joined(m + n - 1, m + n));
        if (m->is_system) {
            b->bx = 0;
            b->bw = w;
            b->bh = m->has_photo ? dv_offer(c, m, 0, 0, w, 0, &b->media)
                                 : dv_pill(c, m->text, 0, 0, w, 0);
            b->by = at + b->day_h + DV_SERVICE_TOP;
        } else {
            if (max > DV_MSG_MAX_W) {
                max = DV_MSG_MAX_W;
            }
            if (max < 120) {
                max = 120;
            }
            for (k = 0; k < n; ++k) {
                memset(&b[k].media, 0, sizeof(b[k].media));
            }
            dv_message(c, state, v, i, n, max, b, 0, 0, 0);
            if (m->buttons != 0) {
                int keys_w;

                b->keys_h = dv_keys_paint(c, m, &v->hot, 0, 0, b->bw, 0,
                                          &keys_w);
                if (keys_w > b->bw) {
                    b->bw = keys_w > max ? max : keys_w;
                }
            }
            if (b->quote.w > 0) {
                b->quote.w = b->bw - 2 * b->quote.x;
            }
            for (k = 0; k < n; ++k) { /* the bubble may be narrower */
                if (b[k].media.x + b[k].media.w > b->bw) {
                    b[k].media.w = b->bw - 2 * b[k].media.x;
                }
            }
            b->bx = DV_OUT(m) ? w - DV_MSG_SIDE - b->bw : left;
            b->by = at + b->day_h + (b->joined_prev ? 0 : 6);
        }
        b->h = b->by + b->bh + b->keys_h + 2 - at;
        at += b->h;
        for (k = 1; k < n; ++k) { /* the album's place is every part's */
            dv_cell cell = b[k].cell;
            dv_cell media = b[k].media;

            b[k] = b[0];
            b[k].parts = 0;
            b[k].cell = cell;
            b[k].media = media;
        }
    }
    v->total = at + DV_MSG_PAD_Y;
}

/* Where the history starts: a short one stands at the bottom, and a card
   alone in the middle. */
static int dv_chat_top(const dv_chat *v, int h, int scroll)
{
    if (v->count == 0 && v->card_h > 0 && v->total < h) {
        return (h - v->total) / 2;
    }
    return h - v->total + scroll;
}

int dv_chat_card_at(dv_canvas *c, const dv_chat *v, int w, int h, int scroll,
                    int x, int y)
{
    return v->card != 0 && v->card_h > 0 &&
           dv_stranger_at(c, v->card, w, x, y - dv_chat_top(v, h, scroll));
}

static void dv_unread_paint(dv_canvas *c, int x, int y, int w)
{
    const char *text = DV_TEXT_UNREAD;
    unsigned long len = (unsigned long)strlen(text);

    c->fill(c, x, y, w, DV_UNREAD_H, DV_C_UNREAD);
    (void)dv_text(c, DV_FONT_BOLD, DV_C_UNREAD_FG,
                  x + (w - dv_text_width(c, DV_FONT_BOLD, text, len)) / 2,
                  y + (DV_UNREAD_H - c->height[DV_FONT_BOLD]) / 2 +
                      c->ascent[DV_FONT_BOLD],
                  text, len);
}

/* The first message at the top of the view, y there, and where the pill
   with its day goes; -1 = the day stands there by itself. */
static int dv_dated_find(const dv_chat *v, int y, int top, int h, int *at)
{
    int first = -1;
    int i;

    *at = y + DV_SERVICE_TOP;
    for (i = 0; i < v->count; i += v->box[i].parts) {
        const dv_box *b = &v->box[i];
        int own = top + b->y + DV_SERVICE_TOP; /* its own date */

        if (first < 0) {
            if (top + b->y + b->h <= y) {
                continue;
            }
            first = i;
            if (b->day_h > b->bar_h && own >= *at) {
                return -1;
            }
        } else if (b->day_h > b->bar_h) {
            *at = own < *at + h + 2 ? own - h - 2 : *at;
            break;
        }
    }
    return first;
}

/* The day of what is at the top, over it while the chat scrolls. */
static void dv_dated_paint(dv_canvas *c, const dv_chat *v,
                           const tg_gui_state *state, int x, int y, int w,
                           int top)
{
    char label[48];
    int at;
    int first = dv_dated_find(v, y, top, dv_pill(c, "0", x, y, w, 0), &at);

    if (first >= 0 && state->messages[first].day != 0UL) {
        tg_gui_day_label(state, state->messages[first].day, label,
                         sizeof(label));
        (void)dv_pill(c, label, x, at, w, 1);
    }
}

void dv_chat_paint(dv_canvas *c, dv_chat *v, const tg_gui_state *state,
                   int x, int y, int w, int h, int scroll)
{
    int faces = dv_faces(state);
    int top;
    int i;
    int k;
    int n;

    for (k = 0; k < DV_FILMS; ++k) {
        dv_films[k].there = 0;
    }
    dv_backdrop_paint(c, &v->backdrop, x, y, w, h);
    dv_commands = state->bot_menu;
    dv_chat_layout(c, v, state, w);
    if (state->title[0] == '\0' && state->chat_count > 0) {
        (void)dv_pill(c, TG_STR(MSG_X_PICK_A_CHAT), x,
                      y + (h - c->height[DV_FONT_BOLD]) / 2 - 3, w, 1);
        return;
    }
    top = y + dv_chat_top(v, h, scroll);
    if (v->card != 0 && top + v->card_h > c->clip_y) {
        dv_stranger_paint(c, v->card, x, top, w);
    }
    for (i = 0; i < v->count; i += n) {
        const tg_gui_message *m = &state->messages[i];
        dv_box *b = &v->box[i];

        n = b->parts;
        if (top + b->y + b->h + 2 <= c->clip_y || top + b->y >= c->clip_y +
                                                                  c->clip_h) {
            continue;
        }
        if (b->bar_h != 0) {
            dv_unread_paint(c, x, top + b->y + b->day_h - DV_UNREAD_H -
                                      DV_UNREAD_GAP, w);
        }
        if (b->day_h > b->bar_h) {
            char label[48];

            tg_gui_day_label(state, m->day, label, sizeof(label));
            (void)dv_pill(c, label, x, top + b->y + DV_SERVICE_TOP, w, 1);
        }
        if (m->is_system && m->has_photo) {
            (void)dv_offer(c, m, x, top + b->by, w, 1, &b->media);
            continue;
        }
        if (m->is_system) {
            (void)dv_pill(c, m->text, x, top + b->by, w, 1);
            continue;
        }
        for (k = 0; k < n; ++k) {
            if (m[k].id != 0UL && m[k].id == v->lit) {
                dv_blend(c, x, top + b->by - 2, w, b->bh + 4, DV_C_ACTIVE,
                         70);
            }
        }
        {
            int left = faces && !DV_OUT(m)
                           ? DV_MSG_PHOTO_X + DV_MSG_PHOTO_SKIP
                           : DV_MSG_SIDE;
            int max = w - left - DV_MSG_FAR;

            max = max > DV_MSG_MAX_W ? DV_MSG_MAX_W : max < 120 ? 120 : max;
            dv_hot_text = 0;
            for (k = 0; k < n && v->hot.kind == DV_SPOT_LINK; ++k) {
                if (m[k].id == v->hot.id) {
                    dv_hot_text = m[k].text;
                    dv_hot_from = v->hot.from;
                    dv_hot_to = v->hot.to;
                }
            }
            for (k = 0; k < n && v->sel_id != 0UL; ++k) {
                if (m[k].id == v->sel_id) {
                    dv_sel_text = m[k].text;
                    dv_sel_from =
                        v->sel_from < v->sel_to ? v->sel_from : v->sel_to;
                    dv_sel_to =
                        v->sel_from < v->sel_to ? v->sel_to : v->sel_from;
                }
            }
            dv_dress_begin(dv_dress_worn(), DV_OUT(m),
                           top + b->by + b->bh / 2 - y, h);
            dv_message(c, state, v, i, n, max, b, x + b->bx,
                       top + b->by, 1);
            dv_dress_end();
            dv_hot_text = 0;
            dv_sel_text = 0;
            if (state->pick_mode) {
                dv_picked_paint(c, m, b, n, x + b->bx, top + b->by);
            }
            if (b->keys_h != 0) {
                (void)dv_keys_paint(c, m, &v->hot, x + b->bx,
                                    top + b->by + b->bh, b->bw, 1, &max);
            }
        }
        if (faces && !DV_OUT(m) && !b->joined_next) {
            char initials[3];

            initials[0] = m->sender[0];
            initials[1] = '\0';
            dv_userpic(c, x + DV_MSG_PHOTO_X,
                       top + b->by + b->bh - DV_MSG_PHOTO, DV_MSG_PHOTO,
                       m->sender_color, initials, m->from_id_hi,
                       m->from_id_lo);
        }
    }
    if (v->dated) {
        dv_dated_paint(c, v, state, x, y, w, top);
    }
}

int dv_chat_hit(const dv_chat *v, int w, int h, int scroll, int x, int y)
{
    int at = y - dv_chat_top(v, h, scroll);
    int i;
    int k;

    (void)w;
    for (i = 0; i < v->count; i += v->box[i].parts) {
        const dv_box *b = &v->box[i];

        if (at < b->by || at >= b->by + b->bh) {
            continue;
        }
        if (x < b->bx || x >= b->bx + b->bw) {
            return -1;
        }
        for (k = 0; k < b->parts && b->parts > 1; ++k) {
            const dv_cell *cell = &b[k].cell;

            if (x - b->bx >= cell->x && x - b->bx < cell->x + cell->w &&
                at - b->by >= cell->y && at - b->by < cell->y + cell->h) {
                return i + k;
            }
        }
        return b->captioned;
    }
    return -1;
}

int dv_chat_row(const dv_chat *v, const tg_gui_state *state, int h,
                int scroll, int y)
{
    int at = y - dv_chat_top(v, h, scroll);
    int row = -1;
    int i;

    for (i = 0; i < v->count; i += v->box[i].parts) {
        if (!state->messages[i].is_system && state->messages[i].id != 0UL) {
            if (row >= 0 && at < v->box[i].y) {
                break;
            }
            row = i;
        }
    }
    return row;
}

/* ---- What the words under a click do ---- */

static void dv_no_fill(dv_canvas *c, int x, int y, int w, int h,
                       unsigned long rgb)
{
    (void)c;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)rgb;
}

static void dv_no_pixels(dv_canvas *c, int x, int y, int w, int h,
                         const unsigned char *pixels, int stride)
{
    (void)c;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)pixels;
    (void)stride;
}

static void dv_no_text(dv_canvas *c, int font, unsigned long rgb, int x,
                       int baseline, const char *text, unsigned long len)
{
    (void)c;
    (void)font;
    (void)rgb;
    (void)x;
    (void)baseline;
    (void)text;
    (void)len;
}

static void dv_url_join(char *out, const char *head, const char *p,
                        unsigned long n)
{
    unsigned long at = (unsigned long)strlen(head);

    if (at + n >= DV_URL_MAX) {
        out[0] = '\0'; /* too long: not one to click */
        return;
    }
    strcpy(out, head);
    memcpy(out + at, p, (size_t)n);
    out[at + n] = '\0';
}

/* The link of a text the character at `ch` is in, as the words are drawn. */
static int dv_link_at(const char *text, unsigned long ch, dv_spot *out)
{
    unsigned long len = dv_shown_len(text);
    unsigned long open = 0UL;
    unsigned long i;
    int inside = 0;

    for (i = 0UL; i < len; ++i) {
        if (text[i] == TG_TEXT_MARKER_LINK) {
            if (inside && ch > open && ch < i) {
                out->from = open + 1UL;
                out->to = i;
                return tg_gui_link_note_at(text, (long)ch, out->url,
                                           DV_URL_MAX);
            }
            inside = !inside;
            open = i;
        }
    }
    for (i = 0UL; i <= ch && i < len;) {
        unsigned long n = 0UL;

        if (i == 0UL || (unsigned char)text[i - 1UL] <= ' ' ||
            text[i - 1UL] == '(' || TG_TEXT_IS_MARKER(text[i - 1UL])) {
            n = dv_url_len(text + i, len - i);
        }
        if (ch < i + n) {
            out->from = i;
            out->to = i + n;
            if (text[i] == '@') {
                dv_url_join(out->url, "https://t.me/", text + i + 1UL,
                            n - 1UL);
            } else {
                dv_url_join(out->url,
                            strncmp(text + i, "http", 4U) == 0 ||
                                    text[i] == '#' || text[i] == '/'
                                ? ""
                            : text[i] == 'w'                   ? "http://"
                                                               : "https://",
                            text + i, n);
            }
            return out->url[0] != '\0';
        }
        i += n != 0UL ? n : 1UL;
    }
    return 0;
}

static int dv_covered(const tg_gui_message *m, unsigned long ch)
{
    unsigned long i;
    int covered = 0;

    for (i = 0UL; i < ch && m->text[i] != '\0'; ++i) {
        covered ^= m->text[i] == TG_TEXT_MARKER_SPOILER;
    }
    return covered && !m->spoiler_open;
}

/* A look at (x, y) begins: `quiet` measures as c does, and draws nothing. */
static void dv_probe_begin(dv_canvas *quiet, const dv_canvas *c, int x, int y)
{
    *quiet = *c;
    memset(&dv_probe, 0, sizeof(dv_probe));
    dv_probe.on = 1;
    dv_probe.x = x;
    dv_probe.y = y;
    quiet->fill = dv_no_fill;
    quiet->argb = dv_no_pixels;
    quiet->rgb = dv_no_pixels;
    quiet->text = dv_no_text;
    quiet->photo = 0;
    quiet->sticker = 0; /* `face` stays: it is as large as that */
    quiet->spot = 0;
    quiet->avatar = 0;
    quiet->clip_x = x;
    quiet->clip_y = y;
    quiet->clip_w = 1;
    quiet->clip_h = 1;
}

static int dv_link_at(const char *text, unsigned long ch, dv_spot *out);

int dv_text_block_link(dv_canvas *c, int font, int x, int y, int w,
                       const char *text, int at_x, int at_y,
                       char url[DV_URL_MAX])
{
    static dv_spot spot;
    dv_canvas quiet;

    url[0] = '\0';
    memset(&spot, 0, sizeof(spot));
    dv_probe_begin(&quiet, c, at_x, at_y);
    (void)dv_text_block_in(&quiet, font, 0UL, 0UL, x, y, w, text, 1);
    dv_probe.on = 0;
    if (dv_probe.text != text || !dv_link_at(text, dv_probe.at, &spot) ||
        spot.url[0] == '#' || spot.url[0] == '/') {
        return 0;
    }
    strcpy(url, spot.url);
    return url[0] != '\0';
}

/* And goes through the bubble that begins with message `first`. */
static void dv_probe_message(dv_canvas *quiet, const dv_chat *v,
                             const tg_gui_state *state, int w, int top,
                             int first)
{
    static dv_box as[DV_ALBUM_MAX]; /* v's stay as they are */
    const dv_box *b = &v->box[first];
    int left = dv_faces(state) && !DV_OUT(&state->messages[first])
                   ? DV_MSG_PHOTO_X + DV_MSG_PHOTO_SKIP
                   : DV_MSG_SIDE;
    int max = w - left - DV_MSG_FAR;

    max = max > DV_MSG_MAX_W ? DV_MSG_MAX_W : max < 120 ? 120 : max;
    memcpy(as, b, (size_t)b->parts * sizeof(as[0]));
    dv_message(quiet, state, v, first, b->parts, max, as, b->bx,
               top + b->by, 1);
}

/* The message whose day's pill is at (x, y); -1 = none. */
static int dv_day_at(dv_canvas *c, const dv_chat *v,
                     const tg_gui_state *state, int w, int top, int x, int y)
{
    int h = dv_pill(c, "0", 0, 0, w, 0);
    int mi = -1;
    int at;
    int i;

    if (v->dated) {
        mi = dv_dated_find(v, 0, top, h, &at);
        mi = mi >= 0 && y >= at && y < at + h ? mi : -1;
    }
    for (i = 0; i < v->count && mi < 0; i += v->box[i].parts) {
        at = top + v->box[i].y + DV_SERVICE_TOP;
        if (v->box[i].day_h > v->box[i].bar_h && y >= at && y < at + h) {
            mi = i;
        }
    }
    if (mi >= 0) {
        char label[48];
        int half;

        tg_gui_day_label(state, state->messages[mi].day, label,
                         sizeof(label));
        half = dv_text_width(c, DV_FONT_BOLD, label,
                             (unsigned long)strlen(label)) / 2 +
               DV_SERVICE_PAD_X;
        mi = x >= w / 2 - half && x < w / 2 + half ? mi : -1;
    }
    return mi >= 0 && state->messages[mi].day != 0UL ? mi : -1;
}

int dv_chat_spot(dv_canvas *c, dv_chat *v, const tg_gui_state *state, int w,
                 int h, int scroll, int x, int y, dv_spot *out)
{
    dv_canvas quiet;
    int mi = dv_chat_hit(v, w, h, scroll, x, y);
    int top = dv_chat_top(v, h, scroll);
    const dv_box *b;
    int first;
    int n;
    int k;

    memset(out, 0, sizeof(*out));
    dv_commands = state->bot_menu;
    if (v->w != w || v->count != state->message_count) {
        return 0;
    }
    k = dv_day_at(c, v, state, w, top, x, y);
    if (k >= 0) {
        out->kind = DV_SPOT_DAY;
        out->mi = k;
        out->id = state->messages[k].id;
        out->from = state->messages[k].day;
        return 1;
    }
    dv_probe_begin(&quiet, c, x, y);
    for (k = 0; mi < 0 && k < v->count; ++k) { /* the buttons under one */
        b = &v->box[k];
        if (b->keys_h != 0 && b->parts != 0 &&
            y >= top + b->by + b->bh &&
            y < top + b->by + b->bh + b->keys_h) {
            (void)dv_keys_paint(&quiet, &state->messages[k], &v->hot, b->bx,
                                top + b->by + b->bh, b->bw, 1, &n);
            dv_probe.on = 0;
            out->kind = dv_probe.kind;
            out->mi = k;
            out->id = state->messages[k].id;
            out->from = dv_probe.at;
            return out->kind != DV_SPOT_NONE;
        }
    }
    dv_probe.on = 0;
    if (mi < 0 || mi >= state->message_count ||
        state->messages[mi].is_system) {
        return 0;
    }
    for (first = mi; first > 0 && v->box[first].parts == 0;) {
        --first;
    }
    b = &v->box[first];
    n = b->parts;
    if (b->quote.w > 0 && state->messages[first].reply_to_id != 0UL &&
        x >= b->bx + b->quote.x && x < b->bx + b->quote.x + b->quote.w &&
        y >= top + b->by + b->quote.y &&
        y < top + b->by + b->quote.y + b->quote.h) {
        out->kind = DV_SPOT_QUOTE;
        out->mi = first;
        out->id = state->messages[first].id;
        return 1;
    }
    if (n == 1) {
        dv_card card;

        if (dv_card_read(&state->messages[first], &card) == DV_CARD_PLACE) {
            out->kind = DV_SPOT_LINK;
            out->mi = first;
            out->id = state->messages[first].id;
            dv_card_url(&card, out->url);
            return 1;
        }
    }
    dv_probe.on = 1;
    dv_probe_message(&quiet, v, state, w, top, first);
    dv_probe.on = 0;
    if (dv_probe.kind != DV_SPOT_NONE) {
        out->kind = dv_probe.kind;
        out->mi = first;
        out->id = state->messages[first].id;
        out->from = dv_probe.at;
        return 1;
    }
    for (k = 0; k < n && dv_probe.text != 0; ++k) {
        const tg_gui_message *m = &state->messages[first + k];

        if (dv_probe.text != m->text) {
            continue;
        }
        out->mi = first + k;
        out->id = m->id;
        if (dv_covered(m, dv_probe.at)) {
            out->kind = DV_SPOT_SPOILER;
        } else if (dv_link_at(m->text, dv_probe.at, out)) {
            out->kind = DV_SPOT_LINK;
        }
    }
    if (out->kind == DV_SPOT_NONE && state->messages[mi].story_id != 0UL) {
        out->kind = DV_SPOT_STORY;
        out->mi = mi;
        out->id = state->messages[mi].id;
    }
    return out->kind != DV_SPOT_NONE;
}

int dv_chat_words(dv_canvas *c, dv_chat *v, const tg_gui_state *state, int w,
                  int h, int scroll, int x, int y, unsigned long *id,
                  unsigned long *at)
{
    dv_canvas quiet;
    int mi = -1;
    int first;

    if (v->w != w || v->count != state->message_count) {
        return 0;
    }
    dv_commands = state->bot_menu;
    if (*id == 0UL) {
        mi = dv_chat_hit(v, w, h, scroll, x, y);
    } else {
        for (mi = v->count - 1; mi >= 0 && state->messages[mi].id != *id;) {
            --mi;
        }
    }
    if (mi < 0 || state->messages[mi].is_system) {
        return 0;
    }
    for (first = mi; first > 0 && v->box[first].parts == 0;) {
        --first;
    }
    dv_probe_begin(&quiet, c, x, y);
    dv_probe.words = 1;
    dv_probe.near = *id != 0UL ? state->messages[mi].text : 0;
    dv_probe_message(&quiet, v, state, w, dv_chat_top(v, h, scroll), first);
    dv_probe.on = 0;
    dv_probe.words = 0;
    for (mi = first; mi < first + v->box[first].parts; ++mi) {
        if (dv_probe.text == state->messages[mi].text) {
            *id = state->messages[mi].id;
            *at = dv_probe.at;
            return *id != 0UL;
        }
    }
    return 0;
}

static int dv_wordy(char ch)
{
    unsigned char u = (unsigned char)ch;

    return u >= 128U || (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') ||
           (u >= 'a' && u <= 'z') || u == '_' || TG_TEXT_IS_MARKER(ch);
}

void dv_word_at(const char *text, unsigned long at, unsigned long *from,
                unsigned long *to)
{
    unsigned long len = (unsigned long)strlen(text);

    *from = *to = at > len ? len : at;
    while (*from > 0UL && dv_wordy(text[*from - 1UL])) {
        --*from;
    }
    while (*to < len && dv_wordy(text[*to])) {
        ++*to;
    }
    if (*from == *to && *to < len && text[*to] != '\n') {
        ++*to; /* a sign by itself */
    }
}

unsigned long dv_chat_selected(const dv_chat *v, const tg_gui_state *state,
                               char *out, unsigned long size)
{
    unsigned long from = v->sel_from < v->sel_to ? v->sel_from : v->sel_to;
    unsigned long to = v->sel_from < v->sel_to ? v->sel_to : v->sel_from;
    unsigned long len;
    int i;

    out[0] = '\0';
    for (i = 0; v->sel_id != 0UL && i < state->message_count; ++i) {
        if (state->messages[i].id != v->sel_id) {
            continue;
        }
        len = (unsigned long)strlen(state->messages[i].text);
        to = to > len ? len : to;
        if (from < to) {
            to = to - from >= size ? from + size - 1UL : to;
            memmove(out, state->messages[i].text + from, (size_t)(to - from));
            out[to - from] = '\0';
            tg_gui_strip_markers(out, size, out);
        }
        break;
    }
    return (unsigned long)strlen(out);
}

int dv_spot_same(const dv_spot *a, const dv_spot *b)
{
    return a->kind == b->kind && a->id == b->id && a->from == b->from;
}

int dv_chat_bubble(const dv_chat *v, int h, int scroll, int i, dv_cell *at)
{
    if (i < 0 || i >= v->count) {
        return 0;
    }
    while (i > 0 && v->box[i].parts == 0) {
        --i;
    }
    at->x = v->box[i].bx;
    at->y = dv_chat_top(v, h, scroll) + v->box[i].by;
    at->w = v->box[i].bw;
    at->h = v->box[i].bh;
    return at->w > 0 && at->h > 0;
}

int dv_chat_media(const dv_chat *v, int h, int scroll, int i, dv_cell *at)
{
    const dv_box *b;

    if (i < 0 || i >= v->count || v->box[i].media.w <= 0) {
        return 0;
    }
    b = &v->box[i];
    at->x = b->bx + b->media.x;
    at->y = dv_chat_top(v, h, scroll) + b->by + b->media.y;
    at->w = b->media.w;
    at->h = b->media.h;
    return 1;
}

int dv_chat_media_at(const dv_chat *v, int h, int scroll, int x, int y)
{
    dv_cell at;
    int i;

    for (i = 0; i < v->count; ++i) {
        if (dv_chat_media(v, h, scroll, i, &at) && x >= at.x &&
            x < at.x + at.w && y >= at.y && y < at.y + at.h) {
            return i;
        }
    }
    return -1;
}

int dv_chat_say_at(const dv_chat *v, const tg_gui_state *state, int h,
                   int scroll, int x, int y)
{
    int i = dv_chat_media_at(v, h, scroll, x, y);
    dv_cell at;

    return i >= 0 && state->messages[i].playable == 2 &&
                   dv_say_room(&state->messages[i]) > 0 &&
                   dv_chat_media(v, h, scroll, i, &at) &&
                   x >= at.x + at.w - DV_SAY_W - 2 && y < at.y + DV_SAY_H + 8
               ? i
               : -1;
}

int dv_chat_heard(const dv_chat *v, const tg_gui_state *state, int h,
                  int scroll, dv_cell *at)
{
    int i;

    for (i = 0; i < v->count && v->files.voice != 0UL; ++i) {
        const tg_gui_message *m = &state->messages[i];
        int left = DV_FILE_ROUND + DV_FILE_SKIP;

        if (m->id != v->files.voice || m->playable < 2 ||
            !dv_chat_media(v, h, scroll, i, at)) {
            continue;
        }
        at->w = v->box[i].bw - 2 * v->box[i].media.x; /* as it is painted */
        if (m->playable == 2) {
            at->w = dv_wave_count(at->w - dv_say_room(m)) * DV_WAVE_STEP;
        } else {
            left = dv_file_box(state, m) + DV_FILE_SKIP;
            at->w -= left;
            at->y += (at->h - DV_SONG_HOLD) / 2;
            at->h = DV_SONG_HOLD;
        }
        at->x += left;
        return at->w > 0;
    }
    return 0;
}

int dv_line_at(int x, int w)
{
    return x <= 0 || w <= 0 ? 0 : x >= w ? 1000 : (int)((long)x * 1000L / w);
}

/* ---- The header ---- */

#define DV_HEADER_CELL 40 /* a button */
#define DV_HEADER_PAD 6
#define DV_HEADER_BACK_W 48

/* Forward, Delete and Cancel, where they were painted. */
static dv_cell dv_picks[3];

static void dv_picks_paint(dv_canvas *c, const tg_gui_state *state, int x,
                           int y, int w, int over)
{
    const char *names[3];
    char many[16];
    int base = y + (DV_TOP_H - c->height[DV_FONT_BOLD]) / 2 +
               c->ascent[DV_FONT_BOLD];
    int at = 14;
    int k;

    names[0] = TG_STR(MSG_G_SEL_FORWARD);
    names[1] = TG_STR(MSG_G_SEL_DELETE);
    names[2] = TG_STR(MSG_W_CANCEL);
    sprintf(many, "%d", tg_gui_pick_count(state));
    for (k = 0; k < 3; ++k) {
        dv_cell *b = &dv_picks[k];
        unsigned long len = (unsigned long)strlen(names[k]);
        int tw = dv_text_width(c, DV_FONT_BOLD, names[k], len);
        int lit = over == DV_HEADER_FORWARD + k;

        b->y = (DV_TOP_H - 36) / 2;
        b->h = 36;
        b->w = tw + 28;
        if (k == 2) {
            b->x = w - 10 - b->w;
            if (lit) {
                dv_round(c, x + b->x, y + b->y, b->w, b->h, 6, 6, 6, 6,
                         DV_C_OVER, 255);
            }
            (void)dv_text(c, DV_FONT_BOLD, DV_C_ACTIVE_TEXT, x + b->x + 14,
                          base, names[k], len);
            break;
        }
        b->x = at;
        b->w += 8 + dv_text_width(c, DV_FONT_BOLD, many,
                                  (unsigned long)strlen(many));
        at += b->w + 10;
        dv_round(c, x + b->x, y + b->y, b->w, b->h, 6, 6, 6, 6,
                 lit ? DV_C_ACTIVE_TEXT : DV_C_ACTIVE, 255);
        (void)dv_text(c, DV_FONT_BOLD, DV_C_ON, x + b->x + 14, base,
                      names[k], len);
        (void)dv_text(c, DV_FONT_BOLD,
                      DV_C_ON == 0xffffffUL ? 0xcceeffUL : DV_C_ON,
                      x + b->x + 14 + tw + 8,
                      base, many, (unsigned long)strlen(many));
    }
}

int dv_header_at(const tg_gui_state *state, int w, int x)
{
    int cell = (w - DV_HEADER_PAD - x) / DV_HEADER_CELL;

    if (state->title[0] == '\0') {
        return 0;
    }
    if (state->pick_mode) {
        for (cell = 2; cell >= 0; --cell) {
            if (x >= dv_picks[cell].x &&
                x < dv_picks[cell].x + dv_picks[cell].w) {
                return DV_HEADER_FORWARD + cell;
            }
        }
        return 0;
    }
    if ((state->channel & TG_GUI_CHANNEL_COMMENTS) != 0 &&
        x < DV_HEADER_BACK_W) {
        return DV_HEADER_BACK;
    }
    return x >= w - DV_HEADER_PAD || cell == 0 ? DV_HEADER_DOTS
           : cell == 1                         ? DV_HEADER_COLUMN
           : cell == 2                         ? DV_HEADER_SEARCH
                                               : DV_HEADER_NAME;
}

void dv_header_paint(dv_canvas *c, const tg_gui_state *state, int x, int y,
                     int w, int column, int over)
{
    static const struct {
        int what;
        int icon;
    } buttons[3] = {{DV_HEADER_DOTS, DV_ICON_DOTS},
                    {DV_HEADER_COLUMN, DV_ICON_COLUMN},
                    {DV_HEADER_SEARCH, DV_ICON_SEARCH}};
    const char *sub = state->typing[0] != '\0' ? state->typing
                                               : state->subtitle;
    const char *title = state->title;
    int right = x + w - DV_HEADER_PAD;
    int left = x + 17;
    int size;
    dv_marks marks;
    int k;

    c->fill(c, x, y, w, DV_TOP_H - 1, DV_C_BG);
    c->fill(c, x, y + DV_TOP_H - 1, w, 1, DV_C_LINE);
    if (state->title[0] == '\0') {
        return;
    }
    if (state->pick_mode) {
        dv_picks_paint(c, state, x, y, w, over);
        return;
    }
    for (k = 0; k < 3; ++k) {
        size = dv_icon_size(buttons[k].icon);
        right -= DV_HEADER_CELL;
        if (over == buttons[k].what) {
            dv_round(c, right, y + (DV_TOP_H - 40) / 2, DV_HEADER_CELL, 40,
                     20, 20, 20, 20, DV_C_OVER, 255);
        }
        dv_icon(c, buttons[k].icon, right + (DV_HEADER_CELL - size) / 2,
                y + (DV_TOP_H - size) / 2,
                buttons[k].what == DV_HEADER_COLUMN && column ? DV_C_ACTIVE
                                                              : DV_C_ICON);
    }
    right -= 8;
    if ((state->channel & TG_GUI_CHANNEL_COMMENTS) != 0) {
        size = dv_icon_size(DV_ICON_BACK);
        if (over == DV_HEADER_BACK) {
            dv_round(c, x + 4, y + (DV_TOP_H - 40) / 2, 40, 40, 20, 20, 20,
                     20, DV_C_OVER, 255);
        }
        dv_icon(c, DV_ICON_BACK, x + 24 - size / 2, y + (DV_TOP_H - size) / 2,
                DV_C_ICON);
        left = x + DV_HEADER_BACK_W + 4;
    }
    dv_open_marks(state, &marks);
    if (state->topic_open != 0UL && state->topic_title[0] != '\0') {
        title = state->topic_title; /* and the group's name under it */
        sub = state->typing[0] != '\0' ? state->typing : state->title;
        memset(&marks, 0, sizeof(marks));
    }
    k = y + (sub[0] != '\0' ? 9 : 18) + c->ascent[DV_FONT_BOLD];
    size = dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, left, k, title,
                       right - left - dv_marks_paint(c, &marks, 0, 0, 0));
    (void)dv_marks_paint(c, &marks, left + size,
                         k - c->ascent[DV_FONT_BOLD] / 2 + 1, 1);
    (void)dv_text_cut(c, DV_FONT_TEXT,
                      state->typing[0] != '\0' ? DV_C_ACTIVE_TEXT : DV_C_SUB,
                      left, y + 28 + c->ascent[DV_FONT_TEXT], sub,
                      right - left);
}
