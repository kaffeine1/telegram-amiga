/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A person, a place or a throw of the die sent as a message: Telegram's
 * answer reaches the window as a line in square brackets, drawn here as
 * what it is.
 */

#include <stdio.h>
#include <string.h>

#include "dv.h"
#include "dv_pictures.h"
#include "tg_gui_driver.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#define DV_CARD_ROUND 48
#define DV_CARD_GAP 12

/* The words in the places of a pattern's one or two "%...": 1 = the text is
   made as the pattern is. */
static int card_parts(const char *text, const char *pattern, char *one,
                      unsigned long one_size, char *two,
                      unsigned long two_size)
{
    const char *hole = strchr(pattern, '%');
    const char *mid;
    const char *next;
    const char *end;
    const char *cut;
    unsigned long before;
    unsigned long tail;
    unsigned long n;
    unsigned long len = (unsigned long)strlen(text);

    if (hole == 0 || strchr(pattern, '$') != 0) {
        return 0;
    }
    before = (unsigned long)(hole - pattern);
    mid = hole + strcspn(hole, "su") + 1;
    if (strncmp(text, pattern, (size_t)before) != 0) {
        return 0;
    }
    next = two != 0 ? strchr(mid, '%') : 0;
    if (two != 0 && next == 0) {
        return 0;
    }
    end = two != 0 ? next + strcspn(next, "su") + 1 : mid;
    tail = (unsigned long)strlen(end);
    if (len < before + tail || strcmp(text + len - tail, end) != 0) {
        return 0;
    }
    text += before;
    len -= before + tail;
    if (two == 0) {
        if (len == 0UL || len >= one_size) {
            return 0;
        }
        memcpy(one, text, (size_t)len);
        one[len] = '\0';
        return 1;
    }
    n = (unsigned long)(next - mid);
    if (n == 0UL || len < n) {
        return 0;
    }
    for (cut = text + len - n; cut > text; --cut) { /* the last one */
        if (strncmp(cut, mid, (size_t)n) == 0) {
            break;
        }
    }
    if (cut <= text || (unsigned long)(cut - text) >= one_size ||
        len - (unsigned long)(cut - text) - n >= two_size) {
        return 0;
    }
    memcpy(one, text, (size_t)(cut - text));
    one[cut - text] = '\0';
    len -= (unsigned long)(cut - text) + n;
    memcpy(two, cut + n, (size_t)len);
    two[len] = '\0';
    return 1;
}

static const char *card_words(const tg_gui_message *m)
{
    const char *from = m->text + m->fwd_len;

    return from + (m->fwd_len != 0 && *from == '\n');
}

/* A pattern as it is in the text of a message. */
static const char *card_pattern(const char *utf8)
{
    static char out[96];

    tg_gui_driver_text_from_utf8(out, sizeof(out), utf8);
    return out;
}

int dv_todo_label(char *at)
{
    const char *pattern = card_pattern(TG_STR_U8(MSG_S_LBL_TODO_S));
    size_t head = strcspn(pattern, "%");
    char *end;

    if (at[0] != '[' || pattern[0] != '[' || pattern[head] == '\0' ||
        strncmp(at, pattern, head) != 0) {
        return 0;
    }
    for (end = strchr(at + head, ']'); end != 0; end = strchr(end + 1, ']')) {
        if (end[1] == '\0' || (end[1] != '\0' && end[2] == '[' &&
                               end[3] != '\0' && end[4] == ']')) {
            *end = '\0'; /* the items, or nothing, after the title */
            break;
        }
    }
    memmove(at, at + 1, strlen(at));
    return 1;
}

int dv_todo_item(const tg_gui_message *m, int k, char *out,
                 unsigned long size)
{
    const char *p = strchr(card_words(m), '\n');
    unsigned long n;

    for (; p != 0 && k > 0; --k) {
        p = strchr(p + 1, '\n');
    }
    if (p == 0 || (strncmp(p + 1, "[ ] ", 4) != 0 &&
                   strncmp(p + 1, "[x] ", 4) != 0)) {
        return -1;
    }
    n = (unsigned long)strcspn(p + 5, "\n");
    n = n < size ? n : size - 1UL;
    memcpy(out, p + 5, (size_t)n);
    out[n] = '\0';
    return p[2] == 'x';
}

/* A list, or a place with a name: the first line says which, those under
   it are the items, or the name and the address. */
static int card_lines(const tg_gui_message *m, const char *first,
                      const char *more, dv_card *card)
{
    char item[4];
    const char *p;
    unsigned long done = 0UL;
    unsigned long n = 0UL;
    int on;

    if (card_parts(first, card_pattern(TG_STR_U8(MSG_S_LBL_TODO_S)),
                   card->name, sizeof(card->name), 0, 0UL)) {
        for (p = more; p != 0; p = strchr(p + 1, '\n'), ++n) {
            on = dv_todo_item(m, (int)n, item, sizeof(item));
            if (on < 0) {
                return DV_CARD_NONE;
            }
            done += (unsigned long)on;
        }
        tg_locale_format(card->line, sizeof(card->line),
                         TG_STR(MSG_X_TODO_DONE), done, n);
        return DV_CARD_TODO;
    }
    if (!card_parts(first, card_pattern(TG_STR_U8(MSG_S_LBL_LOCATION_AT)),
                    card->where, sizeof(card->where), 0, 0UL) ||
        strspn(card->where, "0123456789.,- ") != strlen(card->where)) {
        return DV_CARD_NONE;
    }
    card->line[0] = '\0';
    p = strchr(more + 1, '\n');
    n = p != 0 ? (unsigned long)(p - more - 1)
               : (unsigned long)strlen(more + 1);
    n = n < sizeof(card->name) ? n : sizeof(card->name) - 1UL;
    memcpy(card->name, more + 1, (size_t)n);
    card->name[n] = '\0';
    if (p != 0 && strchr(p + 1, '\n') != 0) {
        return DV_CARD_NONE; /* words of somebody's own */
    }
    if (p != 0) {
        n = (unsigned long)strlen(p + 1);
        n = n < sizeof(card->line) ? n : sizeof(card->line) - 1UL;
        memcpy(card->line, p + 1, (size_t)n);
        card->line[n] = '\0';
    }
    card->lines = card->line[0] != '\0' ? 2 : 1;
    return DV_CARD_PLACE;
}

/* The name of a label, without its brackets and what is in the place of its
   "%s". */
static void card_label(char *out, unsigned long size, const char *label)
{
    unsigned long n = (unsigned long)strcspn(label + 1, "%]");

    while (n > 0UL && label[n] == ' ') {
        --n;
    }
    n = n < size ? n : size - 1UL;
    memcpy(out, label + 1, (size_t)n);
    out[n] = '\0';
}

int dv_card_read(const tg_gui_message *m, dv_card *card)
{
    char text[200];
    const char *from = card_words(m);
    const char *more = strchr(from, '\n');
    unsigned long n = more != 0 ? (unsigned long)(more - from)
                                : (unsigned long)strlen(from);

    if (*from != '[' || n >= sizeof(text) || from[n - 1UL] != ']' ||
        m->has_document ||
        (m->has_photo && m->photo_is_link != TG_PHOTO_IS_MAP)) {
        return DV_CARD_NONE;
    }
    card->lines = 0;
    memcpy(text, from, (size_t)n);
    text[n] = '\0';
    if (more != 0) {
        return card_lines(m, text, more, card);
    }
    if (m->story_id != 0UL &&
        strcmp(text, card_pattern(TG_STR_U8(MSG_S_LBL_STORY))) == 0) {
        card_label(card->name, sizeof(card->name), text);
        strcpy(card->line, TG_STR(MSG_M_STORY_VIEW));
        return DV_CARD_STORY;
    }
    if (card_parts(text, TG_STR(MSG_S_LBL_CONTACT_S), card->name,
                   sizeof(card->name), card->line, sizeof(card->line))) {
        return DV_CARD_PERSON;
    }
    if (card_parts(text, TG_STR(MSG_S_LBL_LOCATION_AT), card->line,
                   sizeof(card->line), 0, 0UL) &&
        strspn(card->line, "0123456789.,- ") == strlen(card->line) &&
        strlen(card->line) < sizeof(card->where)) {
        strcpy(card->where, card->line);
        card_label(card->name, sizeof(card->name),
                   TG_STR(MSG_S_LBL_LOCATION));
        return DV_CARD_PLACE;
    }
    if (card_parts(text, card_pattern(TG_STR_U8(MSG_S_LBL_LIVE_LOCATION_S)),
                   card->where, sizeof(card->where), 0, 0UL) &&
        strspn(card->where, "0123456789.,- ") == strlen(card->where)) {
        strcpy(card->line, card->where);
        card_label(card->name, sizeof(card->name),
                   card_pattern(TG_STR_U8(MSG_S_LBL_LIVE_LOCATION_S)));
        card->lines = 1;
        return DV_CARD_PLACE;
    }
    if (card_parts(text, TG_STR(MSG_S_LBL_DICE_D), card->name,
                   sizeof(card->name), card->line, sizeof(card->line)) &&
        strcmp(card->name, TG_STR(MSG_S_DICE_NAME_DICE)) == 0 &&
        card->line[0] >= '1' && card->line[0] <= '6' &&
        card->line[1] == '\0') {
        return DV_CARD_DIE;
    }
    return DV_CARD_NONE;
}

int dv_card_mapped(const tg_gui_message *m)
{
    return m->has_photo && m->photo_is_link == TG_PHOTO_IS_MAP &&
           !dv_pictures_waits(m);
}

int dv_card_over(dv_canvas *c, const dv_card *card, int own, int x, int y,
                 int inner, int draw, int *w)
{
    int at = 0;
    int k;

    for (k = 0; k < card->lines; ++k) {
        int font = k == 0 ? DV_FONT_BOLD : DV_FONT_TEXT;
        const char *line = k == 0 ? card->name : card->line;
        int wide = dv_text_width(c, font, line, (unsigned long)strlen(line));

        *w = wide > *w ? wide : *w;
        if (draw) {
            (void)dv_text_cut(c, font,
                              k > 0 ? DV_C_FG
                              : own ? DV_C_OUT_SERVICE
                                    : DV_C_ACTIVE_TEXT,
                              x, y + at + c->ascent[font], line, inner);
        }
        at += c->height[font] + 1;
    }
    return at;
}

/* A drop, its point on the place: a circle and what narrows down from it. */
#define CARD_MARK_R 11
#define CARD_MARK_H 32
void dv_card_mark(dv_canvas *c, int x, int y, int w, int h)
{
    int cx = x + w / 2;
    int top = y + h / 2 - CARD_MARK_H;
    int from = CARD_MARK_R + 4; /* where the circle's sides turn inwards */
    int row;

    if (h / 2 < CARD_MARK_H) {
        return;
    }
    dv_round(c, cx - CARD_MARK_R, top, 2 * CARD_MARK_R, 2 * CARD_MARK_R,
             CARD_MARK_R, CARD_MARK_R, CARD_MARK_R, CARD_MARK_R, 0xfd4444UL,
             255);
    for (row = from; row < CARD_MARK_H; ++row) {
        /* half as wide as this, in 256ths of a pixel */
        long half = (long)(CARD_MARK_H - row) * (CARD_MARK_R - 1) * 256L /
                    (CARD_MARK_H - from);
        int whole = (int)(half >> 8);

        if (whole > 0) {
            c->fill(c, cx - whole, top + row, 2 * whole, 1, 0xfd4444UL);
        }
        dv_blend(c, cx - whole - 1, top + row, 1, 1, 0xfd4444UL,
                 (int)(half & 255L));
        dv_blend(c, cx + whole, top + row, 1, 1, 0xfd4444UL,
                 (int)(half & 255L));
    }
    dv_round(c, cx - 4, top + CARD_MARK_R - 4, 8, 8, 4, 4, 4, 4, 0xffffffUL,
             255);
}

void dv_card_url(const dv_card *card, char *out)
{
    const char *p;

    strcpy(out, "https://maps.google.com/maps?q=");
    out += strlen(out);
    for (p = card->where; *p != '\0'; ++p) {
        if (*p != ' ') {
            *out++ = *p;
        }
    }
    strcpy(out, "&z=16");
}

int dv_card_paint(dv_canvas *c, int kind, const dv_card *card, int own, int x,
                  int y, int inner, int draw, int *w, int *last)
{
    unsigned long tint = own ? DV_C_OUT_REPLY : DV_C_ACTIVE;
    int left = DV_CARD_ROUND + DV_CARD_GAP;
    int name_w = dv_text_width(c, DV_FONT_BOLD, card->name,
                               (unsigned long)strlen(card->name));
    int line_w = dv_text_width(c, DV_FONT_TEXT, card->line,
                               (unsigned long)strlen(card->line));
    int lines = c->height[DV_FONT_BOLD] + 3 + c->height[DV_FONT_TEXT];
    int top = y + 2 + (DV_CARD_ROUND - lines) / 2;

    if (draw) {
        if (kind == DV_CARD_PERSON) {
            const char *second = strrchr(card->name, ' ');
            char initials[4];

            initials[0] = card->name[0];
            initials[1] = second != 0 ? second[1] : '\0';
            initials[2] = '\0';
            dv_userpic(c, x, y + 2, DV_CARD_ROUND,
                       tg_gui_driver_color_for(card->name), initials, 0UL,
                       0UL);
        } else {
            int icon = kind == DV_CARD_STORY ? DV_ICON_PLAY : DV_ICON_PLACE;
            int size = dv_icon_size(icon);
            int r = DV_CARD_ROUND / 2;

            dv_round(c, x, y + 2, DV_CARD_ROUND, DV_CARD_ROUND, r, r, r, r,
                     tint, 255);
            dv_icon(c, icon, x + (DV_CARD_ROUND - size) / 2,
                    y + 2 + (DV_CARD_ROUND - size) / 2, DV_C_ON);
        }
        (void)dv_text_cut(c, DV_FONT_BOLD,
                          own ? DV_C_OUT_SERVICE : DV_C_ACTIVE_TEXT, x + left,
                          top + c->ascent[DV_FONT_BOLD], card->name,
                          inner - left);
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, x + left,
                          top + c->height[DV_FONT_BOLD] + 3 +
                              c->ascent[DV_FONT_TEXT],
                          card->line, inner - left);
    }
    name_w = left + (name_w > line_w ? name_w : line_w);
    *w = name_w > *w ? name_w : *w;
    *last = name_w;
    return DV_CARD_ROUND + 4;
}

void dv_die_paint(dv_canvas *c, int value, int x, int y, int size)
{
    /* which of the nine places have a dot, from the top left */
    static const int dots[6] = {0x010, 0x101, 0x111, 0x145, 0x155, 0x16d};
    int dot = size / 5;
    int k;

    dv_round(c, x, y, size, size, size / 6, size / 6, size / 6, size / 6,
             0xffffffUL, 255);
    for (k = 0; k < 9; ++k) {
        if (dots[value - 1] & (1 << k)) {
            int cx = x + size / 4 + (k % 3) * size / 4;
            int cy = y + size / 4 + (k / 3) * size / 4;

            dv_round(c, cx - dot / 2, cy - dot / 2, dot, dot, dot / 2,
                     dot / 2, dot / 2, dot / 2,
                     value == 1 ? 0xe53935UL : 0x2b2b2bUL, 255);
        }
    }
}
