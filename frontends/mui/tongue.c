/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Whole chats translated (tongue.h).
 */

#include "tongue.h"

#include "dv.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TONGUE_CHATS 32
#define TONGUE_KEPT 400
#define TONGUE_ONCE 8 /* messages asked for at a time */
#define TONGUE_MIN 3  /* foreign messages before it is offered; one is
                         enough of a channel's */

/* ---- Which language ---- */

/* Words that are common in one language and rare in the others, in the
   window's Latin-1 and in small letters. */
typedef struct tongue_list {
    const char *code;
    const char *words;
} tongue_list;

static const tongue_list tongue_lists[] = {
    {"en", " the and you that with this have are was for not but what your"
           " from they will would there their it's is of to my we be can "},
    {"it", " che di il non per una sono con come questo della anche pi\371"
           " perch\351 ho gli del nel alla ma hai cosa quando \350 mi lo ci "},
    {"de", " der die und das ist nicht ich mit ein eine auf f\374r von dem"
           " den auch es wie aber wir sich wenn noch hat bei "},
    {"fr", " les des est une pas vous pour dans qui avec sur mais nous plus"
           " ce sont c'est je cette aux tout bien fait et "},
    {"es", " los las una por para est\341 pero m\341s como muy hay esto y"
           " con del qu\351 ya todo tiene cuando el es yo "},
    {"pt", " n\343o uma para com os mais mas voc\352 isso muito est\341 por"
           " tem foi s\343o ao da do eu j\341 um em "},
    {"nl", " het een van niet dat zijn voor maar ook naar bij wat heb ik"
           " deze geen wel als nog dan er en je "},
    {"da", " og ikke det jeg til af som p\345 med der hvad kan har fra ogs\345"
           " v\346re bliver noget meget "},
    {"sv", " och inte det jag som p\345 f\366r att \344r med av har till om"
           " \344ven n\345gon mycket fr\345n vad "},
    {"no", " og ikke det jeg til av som p\345 med er hva kan har fra ogs\345"
           " v\346re noe mye blir "},
    {"fi", " ja ei on se ett\344 mutta my\366s niin kun ovat oli h\344n"
           " t\344m\344 kuin mit\344 minun sinun olen "},
    {"pl", " nie to si\352 na jest \277e z do jak ale tak co czy przez dla"
           " ju\277 tylko jego by\263o mam "}};

#define TONGUE_LISTS ((int)(sizeof(tongue_lists) / sizeof(tongue_lists[0])))

static int tongue_small(int c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7)
               ? c + 32
               : c;
}

static int tongue_letter(int c)
{
    return (c >= 'a' && c <= 'z') || c >= 0xdf || c == '\'';
}

const char *tongue_of(const char *text, unsigned long len)
{
    int hits[TONGUE_LISTS];
    char word[16];
    unsigned long i;
    unsigned long index;
    int n = 1;
    int cyrillic = 0;
    int best = 0;
    int next = 0;
    int k;

    memset(hits, 0, sizeof(hits));
    word[0] = ' ';
    for (i = 0UL; i <= len; ++i) {
        int c = i < len ? tongue_small((unsigned char)text[i]) : ' ';

        if (i < len && tg_gui_emoji_pair_at(text, len, i, &index)) {
            cyrillic += tg_gui_cyr_codepoint(index) != 0UL;
            ++i;
            c = ' ';
        }
        if (tongue_letter(c)) {
            if (n < 13) {
                word[n] = (char)c;
            }
            ++n;
            continue;
        }
        if (n > 1 && n < 13) {
            word[n] = ' ';
            word[n + 1] = '\0';
            for (k = 0; k < TONGUE_LISTS; ++k) {
                hits[k] += strstr(tongue_lists[k].words, word) != 0;
            }
        }
        n = 1;
    }
    if (cyrillic >= 8) {
        return "ru";
    }
    for (k = 1; k < TONGUE_LISTS; ++k) {
        best = hits[k] > hits[best] ? k : best;
    }
    for (k = 0; k < TONGUE_LISTS; ++k) {
        next = k != best && hits[k] > next ? hits[k] : next;
    }
    return hits[best] >= 2 && hits[best] > next ? tongue_lists[best].code
                                                : "";
}

/* ---- Those left as they are ---- */

static const struct {
    const char *code;
    const char *name;
} tongue_names[TONGUES] = {{"da", "Dansk"},
                           {"de", "Deutsch"},
                           {"en", "English"},
                           {"es", "Espa\303\261ol"},
                           {"fr", "Fran\303\247ais"},
                           {"it", "Italiano"},
                           {"nl", "Nederlands"},
                           {"no", "Norsk"},
                           {"pl", "Polski"},
                           {"pt", "Portugu\303\252s"},
                           {"fi", "Suomi"},
                           {"sv", "Svenska"},
                           {"ru", "\320\240\321\203\321\201\321\201\320\272"
                                  "\320\270\320\271"}};
static int tongue_leaves[TONGUES];
/* What was found out about the open chat, and for which messages. */
static unsigned long tongue_key[4];
static int tongue_offer = 0;

const char *tongue_name(int k)
{
    return k >= 0 && k < TONGUES ? tongue_names[k].name : 0;
}

const char *tongue_code(int k)
{
    return k >= 0 && k < TONGUES ? tongue_names[k].code : 0;
}

int tongue_left(int k)
{
    return k >= 0 && k < TONGUES && tongue_leaves[k];
}

void tongue_leave(int k, int on)
{
    if (k >= 0 && k < TONGUES) {
        tongue_leaves[k] = on != 0;
        memset(tongue_key, 0, sizeof(tongue_key)); /* found out again */
    }
}

void tongue_left_line(char *out, unsigned long size)
{
    unsigned long n = 0UL;
    int k;

    out[0] = '\0';
    for (k = 0; k < TONGUES; ++k) {
        if (tongue_leaves[k] && n + 4UL <= size) {
            sprintf(out + n, "%s%s", n > 0UL ? "," : "",
                    tongue_names[k].code);
            n += (unsigned long)strlen(out + n);
        }
    }
}

void tongue_left_read(const char *line)
{
    int k;

    for (k = 0; k < TONGUES; ++k) {
        const char *at = line;

        while (at != 0 && strncmp(at, tongue_names[k].code, 2U) != 0) {
            at = strchr(at, ',');
            at = at != 0 ? at + 1 : 0;
        }
        tongue_leave(k, at != 0 && (at[2] == ',' || at[2] == '\0'));
    }
}

/* 1 = some words' language is known, and is one of those. */
static int tongue_is_left(const char *code)
{
    int k;

    for (k = 0; k < TONGUES; ++k) {
        if (tongue_leaves[k] && strcmp(code, tongue_names[k].code) == 0) {
            return 1;
        }
    }
    return 0;
}

/* ---- The words of a message ---- */

/* Without what Telegram or the program put around them. */
static int tongue_range(const tg_gui_message *m, unsigned long *from,
                        unsigned long *to)
{
    unsigned long at;
    unsigned long end;
    long page;
    int letters = 0;

    if (m->is_system || m->photo_only || m->playable == 2 ||
        m->poll_id_hi != 0UL || m->poll_id_lo != 0UL) {
        return 0;
    }
    *from = (unsigned long)m->fwd_len;
    while (m->text[*from] == '\n') {
        ++*from;
    }
    *to = tg_gui_buttons_at(m);
    if (tg_gui_message_label(m, &at, &end)) {
        *to = at < *to ? at : *to;
    }
    page = dv_message_page_at(m);
    if (page >= 0L && (unsigned long)page < *to) {
        *to = (unsigned long)page;
    }
    while (*to > *from && (m->text[*to - 1UL] == '\n' ||
                           m->text[*to - 1UL] == ' ')) {
        --*to;
    }
    for (at = *from; at < *to && letters < 2; ++at) {
        letters += tongue_letter(tongue_small((unsigned char)m->text[at]));
    }
    return letters >= 2;
}

int tongue_words(const tg_gui_message *m, unsigned long *from,
                 unsigned long *to)
{
    return (!m->is_own || m->is_post) && m->id != 0UL &&
           tongue_range(m, from, to);
}

int tongue_foreign(const tg_gui_state *state, const char *mine)
{
    int other = 0;
    int same = 0;
    int i;

    for (i = 0; i < state->message_count; ++i) {
        const tg_gui_message *m = &state->messages[i];
        unsigned long from;
        unsigned long to;
        const char *code;

        if (tongue_words(m, &from, &to)) {
            code = tongue_of(m->text + from, to - from);
            if (code[0] != '\0' && (strncmp(code, mine, 2) == 0 ||
                                    tongue_is_left(code))) {
                ++same;
            } else {
                other += code[0] != '\0';
            }
        }
    }
    return other >= (state->channel ? 1 : TONGUE_MIN) && other > same;
}

/* ---- The chats and their messages ---- */

typedef struct tongue_chat {
    unsigned long hi;
    unsigned long lo;
    int mode; /* 0 = as it comes, 1 = translated, 2 = no strip */
} tongue_chat;

typedef struct tongue_one {
    unsigned long hi;
    unsigned long lo;
    unsigned long id; /* 0 = free */
    unsigned long used;
    char *was;
    char *now; /* 0 = asked for in vain */
} tongue_one;

static tongue_chat tongue_chats[TONGUE_CHATS];
static int tongue_turn = 0;
static tongue_one tongue_kept[TONGUE_KEPT];
static unsigned long tongue_uses = 0UL;

static tongue_chat *tongue_here(int add)
{
    unsigned long hi;
    unsigned long lo;
    int k;

    if (!tg_gui_session_open_peer(&hi, &lo)) {
        return 0;
    }
    for (k = 0; k < TONGUE_CHATS; ++k) {
        if (tongue_chats[k].hi == hi && tongue_chats[k].lo == lo) {
            return &tongue_chats[k];
        }
    }
    if (!add) {
        return 0;
    }
    k = tongue_turn;
    tongue_turn = (tongue_turn + 1) % TONGUE_CHATS;
    tongue_chats[k].hi = hi;
    tongue_chats[k].lo = lo;
    tongue_chats[k].mode = 0;
    return &tongue_chats[k];
}

static void tongue_free(tongue_one *e)
{
    free(e->was);
    free(e->now);
    memset(e, 0, sizeof(*e));
}

void tongue_forget(void)
{
    int k;

    for (k = 0; k < TONGUE_KEPT; ++k) {
        tongue_free(&tongue_kept[k]);
    }
    memset(tongue_chats, 0, sizeof(tongue_chats));
    memset(tongue_key, 0, sizeof(tongue_key));
    tongue_offer = 0;
}

static tongue_one *tongue_find(unsigned long id)
{
    unsigned long hi;
    unsigned long lo;
    int k;

    if (id == 0UL || !tg_gui_session_open_peer(&hi, &lo)) {
        return 0;
    }
    for (k = 0; k < TONGUE_KEPT; ++k) {
        if (tongue_kept[k].id == id && tongue_kept[k].hi == hi &&
            tongue_kept[k].lo == lo) {
            return &tongue_kept[k];
        }
    }
    return 0;
}

static char *tongue_copy(const char *text, unsigned long len)
{
    char *out = (char *)malloc((size_t)len + 1U);

    if (out != 0) {
        memcpy(out, text, (size_t)len);
        out[len] = '\0';
    }
    return out;
}

static tongue_one *tongue_add(unsigned long id, const char *text,
                              unsigned long len)
{
    tongue_one *e = &tongue_kept[0];
    int k;

    for (k = 1; k < TONGUE_KEPT; ++k) {
        e = tongue_kept[k].used < e->used ? &tongue_kept[k] : e;
    }
    tongue_free(e);
    if (!tg_gui_session_open_peer(&e->hi, &e->lo) ||
        (e->was = tongue_copy(text, len)) == 0) {
        return 0;
    }
    e->id = id;
    e->used = ++tongue_uses;
    return e;
}

static int tongue_same(const char *text, unsigned long len, const char *is)
{
    return is != 0 && strlen(is) == (size_t)len &&
           memcmp(text, is, (size_t)len) == 0;
}

/* `is` in the place of the words of a message: 1 = it fitted. */
static int tongue_put(tg_gui_message *m, unsigned long from, unsigned long to,
                      const char *is)
{
    unsigned long n = (unsigned long)strlen(is);
    unsigned long tail = (unsigned long)strlen(m->text + to) + 1UL;

    if (from + n + tail > sizeof(m->text)) {
        return 0;
    }
    memmove(m->text + from + n, m->text + to, (size_t)tail);
    memcpy(m->text + from, is, (size_t)n);
    return 1;
}

int tongue_changed(const tg_gui_message *m)
{
    const tongue_one *e = tongue_find(m->id);
    unsigned long from;
    unsigned long to;

    return e != 0 && tongue_words(m, &from, &to) &&
           tongue_same(m->text + from, to - from, e->now) &&
           !tongue_same(m->text + from, to - from, e->was);
}

int tongue_stays(const tg_gui_message *m)
{
    unsigned long from;
    unsigned long to;

    if (tongue_changed(m)) { /* what it was before it was translated */
        const char *was = tongue_find(m->id)->was;

        return tongue_is_left(tongue_of(was, (unsigned long)strlen(was)));
    }
    return tongue_range(m, &from, &to) &&
           tongue_is_left(tongue_of(m->text + from, to - from));
}

void tongue_out(tg_gui_message *m)
{
    unsigned long from;
    unsigned long to;

    if (tongue_changed(m) && tongue_words(m, &from, &to)) {
        (void)tongue_put(m, from, to, tongue_find(m->id)->was);
    }
}

int tongue_state(const tg_gui_state *state)
{
    const tongue_chat *chat = tongue_here(0);
    unsigned long key[4];
    int n = state->message_count;

    if (!tg_gui_session_premium() || n == 0 ||
        !tg_gui_session_open_peer(&key[0], &key[1]) ||
        (chat != 0 && chat->mode == 2)) {
        return TONGUE_NOT;
    }
    if (chat != 0 && chat->mode == 1) {
        return TONGUE_ON;
    }
    key[2] = state->messages[0].id;
    key[3] = state->messages[n - 1].id;
    if (memcmp(key, tongue_key, sizeof(key)) != 0) {
        memcpy(tongue_key, key, sizeof(key));
        tongue_offer = tongue_foreign(state, TG_STR_U8(MSG_S_LANGUAGE_CODE));
    }
    return tongue_offer ? TONGUE_OFFER : TONGUE_NOT;
}

void tongue_press(const tg_gui_state *state)
{
    tongue_chat *chat = tongue_state(state) != TONGUE_NOT ? tongue_here(1)
                                                          : 0;

    if (chat != 0) {
        chat->mode = chat->mode == 1 ? 0 : 1;
        tongue_offer = 1; /* the way there again */
    }
}

void tongue_hide(const tg_gui_state *state)
{
    tongue_chat *chat = tongue_state(state) != TONGUE_NOT ? tongue_here(1)
                                                          : 0;

    if (chat != 0) {
        chat->mode = 2;
    }
}

static unsigned long tongue_ids[TONGUE_ONCE];

static void tongue_got(int k, const char *text)
{
    tongue_one *e = tongue_find(tongue_ids[k]);

    if (e != 0 && e->now == 0 && text[0] != '\0') {
        e->now = tongue_copy(text, (unsigned long)strlen(text));
    }
}

int tongue_step(tg_gui_state *state, int *failed, char *why,
                unsigned long size)
{
    tongue_chat *chat = tongue_here(0);
    char mine[8];
    int on = chat != 0 && chat->mode == 1;
    int changed = 0;
    int asks = 0;
    int i;

    *failed = 0;
    if (chat == 0) {
        return 0; /* nothing was ever translated here */
    }
    sprintf(mine, "%.7s", TG_STR_U8(MSG_S_LANGUAGE_CODE));
    for (i = state->message_count - 1; i >= 0; --i) {
        tg_gui_message *m = &state->messages[i];
        tongue_one *e;
        const char *is;
        unsigned long from;
        unsigned long to;
        unsigned long len;

        if (!tongue_words(m, &from, &to)) {
            continue;
        }
        is = m->text + from;
        len = to - from;
        e = tongue_find(m->id);
        if (e != 0 && !tongue_same(is, len, e->was) &&
            !tongue_same(is, len, e->now)) {
            tongue_free(e); /* it was edited */
            e = 0;
        }
        if (e != 0) {
            const char *want = on ? e->now : e->was;

            e->used = ++tongue_uses;
            if (want != 0 && !tongue_same(is, len, want)) {
                changed |= tongue_put(m, from, to, want);
            }
        } else if (on && asks < TONGUE_ONCE &&
                   strncmp(tongue_of(is, len), mine, 2) != 0 &&
                   !tongue_is_left(tongue_of(is, len)) &&
                   tongue_add(m->id, is, len) != 0) {
            tongue_ids[asks++] = m->id;
        }
    }
    if (asks > 0) {
        *failed = tg_gui_session_translate_many(tongue_ids, asks, mine,
                                                tongue_got, why, size,
                                                stdout);
        for (i = 0; i < asks && *failed != 0; ++i) {
            tongue_one *e = tongue_find(tongue_ids[i]);

            if (e != 0) {
                tongue_free(e);
            }
        }
        chat->mode = *failed != 0 ? 0 : chat->mode;
        changed = 1;
    }
    return changed;
}
