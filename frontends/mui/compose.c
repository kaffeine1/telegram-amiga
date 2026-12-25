/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See compose.h.
 */

#include "compose.h"

#include <stdlib.h>
#include <string.h>

static unsigned long compose_len(const tg_gui_state *s)
{
    return (unsigned long)strlen(s->input);
}

static unsigned long compose_caret(const tg_gui_state *s)
{
    unsigned long len = compose_len(s);

    return s->input_caret < 0                       ? 0UL
           : (unsigned long)s->input_caret > len ? len
                                                 : (unsigned long)
                                                       s->input_caret;
}

/* ---- Undo ---- */

static void compose_cut(compose *u, int count)
{
    while (u->count > count) {
        free(u->text[--u->count]);
    }
}

void compose_forget(compose *u)
{
    compose_cut(u, 0);
    u->at = 0;
    u->kind = 0;
}

/* The text as it is, over the ones kept. */
static int compose_push(compose *u, const tg_gui_state *s)
{
    unsigned long len = compose_len(s);
    char *copy = (char *)malloc((size_t)len + 1U);

    if (copy == 0) {
        return 0;
    }
    memcpy(copy, s->input, (size_t)len + 1U);
    if (u->count == COMPOSE_UNDO) {
        free(u->text[0]);
        memmove(u->text, u->text + 1,
                (COMPOSE_UNDO - 1) * sizeof(u->text[0]));
        memmove(u->caret, u->caret + 1,
                (COMPOSE_UNDO - 1) * sizeof(u->caret[0]));
        --u->count;
        u->at = u->at > 0 ? u->at - 1 : 0;
    }
    u->text[u->count] = copy;
    u->caret[u->count] = (int)compose_caret(s);
    ++u->count;
    return 1;
}

/* Before the text changes. */
static void compose_keep(compose *u, tg_gui_state *s, int kind)
{
    s->emoticon_undo_at = -1;
    if (kind != COMPOSE_WHOLE && kind == u->kind && u->at == u->count) {
        return;
    }
    compose_cut(u, u->at);
    if (compose_push(u, s)) {
        u->at = u->count;
    }
    u->kind = kind;
}

static void compose_restore(compose *u, tg_gui_state *s)
{
    strcpy(s->input, u->text[u->at]);
    s->input_caret = u->caret[u->at];
    s->in_sel_active = 0;
    s->emoticon_undo_at = -1;
    u->kind = 0;
}

int compose_can_undo(const compose *u)
{
    return u->at > 0;
}

int compose_undo(compose *u, tg_gui_state *s)
{
    if (u->at == 0) {
        return 0;
    }
    if (u->at == u->count && !compose_push(u, s)) {
        return 0; /* no memory for the way back */
    }
    /* a full list has dropped its oldest text to take this one */
    if (u->at == 0) {
        compose_cut(u, u->count - 1);
        return 0;
    }
    --u->at;
    compose_restore(u, s);
    return 1;
}

int compose_redo(compose *u, tg_gui_state *s)
{
    if (u->at + 1 >= u->count) {
        return 0;
    }
    ++u->at;
    compose_restore(u, s);
    if (u->at == u->count - 1) { /* the newest: it is the text itself */
        compose_cut(u, u->at);
    }
    return 1;
}

/* ---- The caret and the selection ---- */

int compose_selected(const tg_gui_state *s, unsigned long *from,
                     unsigned long *to)
{
    unsigned long len = compose_len(s);
    unsigned long a = compose_caret(s);
    unsigned long b = s->in_sel_anchor < 0 ? 0UL
                                           : (unsigned long)s->in_sel_anchor;

    b = b > len ? len : b;
    if (!s->in_sel_active || a == b) {
        return 0;
    }
    *from = a < b ? a : b;
    *to = a < b ? b : a;
    return 1;
}

void compose_move(tg_gui_state *s, unsigned long to, int select)
{
    unsigned long len = compose_len(s);

    if (select && !s->in_sel_active) {
        s->in_sel_anchor = (int)compose_caret(s);
    }
    s->in_sel_active = select;
    s->input_caret = (int)(to > len ? len : to);
}

/* The start of the character before `at`: an emoji is two bytes, and only
   from the start of the line is it sure which. */
static unsigned long compose_before(const tg_gui_state *s, unsigned long at)
{
    unsigned long len = compose_len(s);
    unsigned long i = at;

    if (at == 0UL) {
        return 0UL;
    }
    --i;
    while (i > 0UL && s->input[i - 1UL] != '\n') {
        --i;
    }
    for (;;) {
        unsigned long next = i + tg_gui_text_unit_len(s->input, len, i);

        if (next >= at || next <= i) {
            return i;
        }
        i = next;
    }
}

static int compose_blank(char c)
{
    return c == ' ' || c == '\n';
}

unsigned long compose_step(const tg_gui_state *s, unsigned long at, int dir,
                           int word)
{
    unsigned long len = compose_len(s);

    at = at > len ? len : at;
    if (!word) {
        return dir < 0      ? compose_before(s, at)
               : at < len ? at + tg_gui_text_unit_len(s->input, len, at)
                            : len;
    }
    if (dir < 0) {
        while (at > 0UL && compose_blank(s->input[at - 1UL])) {
            --at;
        }
        while (at > 0UL && !compose_blank(s->input[at - 1UL])) {
            --at;
        }
        return at;
    }
    while (at < len && !compose_blank(s->input[at])) {
        ++at;
    }
    while (at < len && compose_blank(s->input[at])) {
        ++at;
    }
    return at;
}

void compose_select_word(tg_gui_state *s, unsigned long at)
{
    unsigned long len = compose_len(s);
    unsigned long from = at > len ? len : at;
    unsigned long to = from;
    int blank = from < len && compose_blank(s->input[from]);

    while (from > 0UL && s->input[from - 1UL] != '\n' &&
           compose_blank(s->input[from - 1UL]) == blank) {
        --from;
    }
    while (to < len && s->input[to] != '\n' &&
           compose_blank(s->input[to]) == blank) {
        ++to;
    }
    s->in_sel_anchor = (int)from;
    s->input_caret = (int)to;
    s->in_sel_active = to > from;
}

void compose_select_all(tg_gui_state *s)
{
    s->in_sel_anchor = 0;
    s->input_caret = (int)compose_len(s);
    s->in_sel_active = s->input_caret > 0;
}

unsigned long compose_copy(const tg_gui_state *s, char *out,
                           unsigned long cap)
{
    unsigned long from = 0UL;
    unsigned long to = 0UL;

    if (!compose_selected(s, &from, &to) || to - from >= cap) {
        to = from;
    }
    memcpy(out, s->input + from, (size_t)(to - from));
    out[to - from] = '\0';
    return to - from;
}

/* ---- Changes ---- */

static int compose_drop(tg_gui_state *s, unsigned long from, unsigned long to)
{
    memmove(s->input + from, s->input + to,
            (size_t)(compose_len(s) - to) + 1U);
    s->input_caret = (int)from;
    s->in_sel_active = 0;
    return 1;
}

unsigned long compose_insert(compose *u, tg_gui_state *s, const char *text,
                             unsigned long len, int kind)
{
    unsigned long from;
    unsigned long to;
    unsigned long have;
    unsigned long at;
    unsigned long room;
    int selected = compose_selected(s, &from, &to);

    if (len == 0UL) {
        return 0UL;
    }
    compose_keep(u, s, selected ? COMPOSE_WHOLE : kind);
    if (selected) {
        (void)compose_drop(s, from, to);
        u->kind = kind;
    }
    s->in_sel_active = 0;
    have = compose_len(s);
    at = compose_caret(s);
    room = (unsigned long)sizeof(s->input) - 1UL - have;
    if (len > room) { /* as much as fits, never half an emoji */
        unsigned long fits = 0UL;

        while (fits < room) {
            unsigned long unit = tg_gui_text_unit_len(text, len, fits);

            if (fits + unit > room) {
                break;
            }
            fits += unit;
        }
        len = fits;
    }
    memmove(s->input + at + len, s->input + at, (size_t)(have - at) + 1U);
    memcpy(s->input + at, text, (size_t)len);
    s->input_caret = (int)(at + len);
    return len;
}

void compose_wrap(compose *u, tg_gui_state *s, const char *mark,
                  const char *end)
{
    static char text[sizeof(s->input)];
    unsigned long before = (unsigned long)strlen(mark);
    unsigned long after = (unsigned long)strlen(end);
    unsigned long len = compose_len(s);
    unsigned long from = compose_caret(s);
    unsigned long to = from;
    unsigned long n;

    (void)compose_selected(s, &from, &to);
    n = to - from;
    if (from >= before && to + after <= len &&
        memcmp(s->input + from - before, mark, (size_t)before) == 0 &&
        memcmp(s->input + to, end, (size_t)after) == 0) {
        memcpy(text, s->input + from, (size_t)n);
        s->in_sel_anchor = (int)(from - before);
        s->input_caret = (int)(to + after);
        s->in_sel_active = 1;
        from -= before;
        if (n == 0UL) {
            compose_keep(u, s, COMPOSE_WHOLE);
            (void)compose_drop(s, from, to + after);
        } else {
            (void)compose_insert(u, s, text, n, COMPOSE_WHOLE);
        }
    } else {
        if (len + before + after >= sizeof(s->input)) {
            return;
        }
        memcpy(text, mark, (size_t)before);
        memcpy(text + before, s->input + from, (size_t)n);
        memcpy(text + before + n, end, (size_t)after);
        (void)compose_insert(u, s, text, before + n + after, COMPOSE_WHOLE);
        from += before;
    }
    s->in_sel_anchor = (int)from;
    s->input_caret = (int)(from + n);
    s->in_sel_active = n > 0UL;
}

void compose_quote(compose *u, tg_gui_state *s)
{
    static char text[sizeof(s->input)];
    unsigned long len = compose_len(s);
    unsigned long from = compose_caret(s);
    unsigned long to = from;
    unsigned long at;
    unsigned long n = 0UL;
    int off = 1; /* each of them is a quote's already */

    (void)compose_selected(s, &from, &to);
    if (to > from && s->input[to - 1UL] == '\n') {
        --to;
    }
    while (from > 0UL && s->input[from - 1UL] != '\n') {
        --from;
    }
    while (to < len && s->input[to] != '\n') {
        ++to;
    }
    for (at = from; at <= to; ++at) {
        if (at == from || s->input[at - 1UL] == '\n') {
            off = off && strncmp(s->input + at, "> ", 2U) == 0;
        }
    }
    for (at = from; at <= to; ++at) {
        if (at == from || s->input[at - 1UL] == '\n') {
            if (off) {
                at += 2UL;
            } else if (n + 2UL < sizeof(text)) {
                text[n++] = '>';
                text[n++] = ' ';
            }
        }
        if (at < to && n + 1UL < sizeof(text)) {
            text[n++] = s->input[at];
        }
    }
    if (len - (to - from) + n >= sizeof(s->input)) {
        return;
    }
    s->in_sel_anchor = (int)from;
    s->input_caret = (int)to;
    s->in_sel_active = to > from;
    if (n == 0UL) {
        compose_keep(u, s, COMPOSE_WHOLE);
        (void)compose_drop(s, from, to);
        s->input_caret = (int)from;
        s->in_sel_active = 0;
        return;
    }
    (void)compose_insert(u, s, text, n, COMPOSE_WHOLE);
}

int compose_plain(compose *u, tg_gui_state *s)
{
    static char part[sizeof(s->input)];
    static char text[sizeof(s->input)];
    static tg_gui_md_span spans[TG_GUI_MD_SPANS_MAX];
    unsigned long from = 0UL;
    unsigned long to = compose_len(s);
    unsigned long n;

    if (!compose_selected(s, &from, &to)) {
        from = 0UL;
        to = compose_len(s);
    }
    memcpy(part, s->input + from, (size_t)(to - from));
    part[to - from] = '\0';
    if (tg_gui_markdown_parse(part, text, sizeof(text), spans,
                              TG_GUI_MD_SPANS_MAX) <= 0) {
        return 0;
    }
    n = (unsigned long)strlen(text);
    if (n == 0UL) {
        return 0;
    }
    s->in_sel_anchor = (int)from;
    s->input_caret = (int)to;
    s->in_sel_active = 1;
    (void)compose_insert(u, s, text, n, COMPOSE_WHOLE);
    s->in_sel_anchor = (int)from;
    s->input_caret = (int)(from + n);
    s->in_sel_active = 1;
    return 1;
}

void compose_type(compose *u, tg_gui_state *s, char typed)
{
    int smile = 0;

    if (compose_blank(typed) && !s->in_sel_active) {
        compose_keep(u, s, COMPOSE_TYPED);
        smile = tg_gui_composer_emoticon(s, compose_caret(s));
    }
    if (smile) {
        int at = s->emoticon_undo_at;

        (void)compose_insert(u, s, &typed, 1UL, COMPOSE_TYPED);
        s->emoticon_undo_at = at; /* Backspace right now undoes it */
    } else {
        (void)compose_insert(u, s, &typed, 1UL, COMPOSE_TYPED);
    }
    if (compose_blank(typed)) {
        u->kind = 0; /* the next word is another step */
    }
}

int compose_emoji(compose *u, tg_gui_state *s, unsigned long index)
{
    unsigned long from;
    unsigned long to;

    if (compose_len(s) + 2UL >= sizeof(s->input)) {
        return 0;
    }
    compose_keep(u, s, COMPOSE_WHOLE);
    if (compose_selected(s, &from, &to)) {
        (void)compose_drop(s, from, to);
    }
    s->in_sel_active = 0;
    return tg_gui_emoji_take(s, index);
}

int compose_erase(compose *u, tg_gui_state *s, int dir, int word)
{
    unsigned long from;
    unsigned long to;
    int smile = s->emoticon_undo_at;

    if (compose_selected(s, &from, &to)) {
        compose_keep(u, s, COMPOSE_WHOLE);
        return compose_drop(s, from, to);
    }
    s->in_sel_active = 0;
    if (dir < 0 && !word && smile >= 0) {
        compose_keep(u, s, COMPOSE_WHOLE);
        s->emoticon_undo_at = smile;
        if (tg_gui_composer_emoticon_undo(s)) {
            return 1;
        }
    }
    from = compose_caret(s);
    to = compose_step(s, from, dir, word);
    if (from == to) {
        return 0;
    }
    compose_keep(u, s, word ? COMPOSE_WHOLE : COMPOSE_ERASED);
    return dir < 0 ? compose_drop(s, to, from) : compose_drop(s, from, to);
}

unsigned long compose_clean(char *text, unsigned long len)
{
    unsigned long from;
    unsigned long to = 0UL;

    for (from = 0UL; from < len; ++from) {
        unsigned char c = (unsigned char)text[from];

        if (c == '\r') {
            if (from + 1UL < len && text[from + 1UL] == '\n') {
                continue; /* the two count once */
            }
            c = '\n';
        } else if (c == '\t') {
            c = ' ';
        }
        if (c == '\n' || c >= 32U) {
            text[to++] = (char)c;
        }
    }
    text[to] = '\0';
    return to;
}
