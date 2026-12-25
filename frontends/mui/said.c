/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The words of the voice messages (said.h).
 */

#include "said.h"

#include "tg_gui_session.h"

#include <stdio.h>
#include <string.h>

#define SAID_KEPT 32
#define SAID_WORDS 2048
#define SAID_TURNS 10   /* beats between two looks at one that comes */
#define SAID_LOOKS 40

typedef struct said_one {
    unsigned long peer_hi;
    unsigned long peer_lo;
    unsigned long id; /* 0 = free */
    unsigned long used;
    int state;
    int turns;
    int looks;
    char words[SAID_WORDS];
} said_one;

static said_one said_kept[SAID_KEPT];
static unsigned long said_uses = 0UL;

static said_one *said_of(unsigned long id, int add)
{
    unsigned long hi;
    unsigned long lo;
    said_one *old = &said_kept[0];
    int k;

    if (id == 0UL || !tg_gui_session_open_peer(&hi, &lo)) {
        return 0;
    }
    for (k = 0; k < SAID_KEPT; ++k) {
        said_one *e = &said_kept[k];

        if (e->id == id && e->peer_hi == hi && e->peer_lo == lo) {
            e->used = ++said_uses;
            return e;
        }
        old = e->used < old->used ? e : old;
    }
    if (!add) {
        return 0;
    }
    memset(old, 0, sizeof(*old));
    old->peer_hi = hi;
    old->peer_lo = lo;
    old->id = id;
    old->used = ++said_uses;
    old->state = SAID_OFFER;
    return old;
}

/* Where the words stand in the message, over its label: 1 = they do. */
static int said_there(const tg_gui_message *m, const char *words,
                      unsigned long *at)
{
    unsigned long n = (unsigned long)strlen(words) + 1UL;
    unsigned long to;

    if (!tg_gui_message_label(m, at, &to) || *at < n ||
        m->text[*at - 1UL] != '\n' ||
        memcmp(m->text + *at - n, words, (size_t)(n - 1UL)) != 0) {
        return 0;
    }
    *at -= n;
    return 1;
}

int said_put(tg_gui_message *m, const char *words)
{
    unsigned long n = (unsigned long)strlen(words) + 1UL;
    unsigned long len = (unsigned long)strlen(m->text);
    unsigned long at;
    unsigned long to;

    if (n == 1UL || said_there(m, words, &at) ||
        !tg_gui_message_label(m, &at, &to) ||
        len + n + 1UL > sizeof(m->text)) {
        return 0;
    }
    memmove(m->text + at + n, m->text + at, (size_t)(len - at + 1UL));
    memcpy(m->text + at, words, (size_t)(n - 1UL));
    m->text[at + n - 1UL] = '\n';
    return 1;
}

int said_take(tg_gui_message *m, const char *words)
{
    unsigned long n = (unsigned long)strlen(words) + 1UL;
    unsigned long at;

    if (n == 1UL || !said_there(m, words, &at)) {
        return 0;
    }
    memmove(m->text + at, m->text + at + n, strlen(m->text + at + n) + 1U);
    return 1;
}

void said_out(tg_gui_message *m)
{
    said_one *e = said_of(m->id, 0);

    if (e != 0 && e->state == SAID_SHOWN) {
        (void)said_take(m, e->words);
        e->state = SAID_OFFER;
    }
}

int said_state(const tg_gui_message *m)
{
    const said_one *e;

    if (m->playable != 2 || !tg_gui_session_premium()) {
        return SAID_NOT;
    }
    e = said_of(m->id, 0);
    return e == 0 ? SAID_OFFER : e->state;
}

/* Asks once: 0 = the words are here, or they come. */
static int said_ask(said_one *e, char *why, unsigned long size)
{
    int comes = 0;
    int rc = tg_gui_session_transcribe(e->id, e->words, sizeof(e->words),
                                       &comes, why, size, stdout);

    if (rc != 0) {
        e->state = SAID_OFFER;
        e->words[0] = '\0';
        return rc;
    }
    e->state = comes ? SAID_COMES : SAID_SHOWN;
    e->turns = SAID_TURNS;
    if (!comes && e->words[0] == '\0') {
        e->state = SAID_OFFER;
        return 4;
    }
    if (comes) {
        e->words[0] = '\0'; /* whole or not at all */
    }
    return 0;
}

int said_press(tg_gui_state *state, int mi, char *why, unsigned long size)
{
    tg_gui_message *m = &state->messages[mi];
    said_one *e;
    int rc = 0;

    why[0] = '\0';
    if (said_state(m) == SAID_NOT || (e = said_of(m->id, 1)) == 0 ||
        e->state == SAID_COMES) {
        return 0;
    }
    if (e->state == SAID_SHOWN) {
        said_out(m);
        return 0;
    }
    if (e->words[0] != '\0') {
        e->state = SAID_SHOWN;
    } else {
        e->looks = 0;
        rc = said_ask(e, why, size);
    }
    if (rc == 0 && e->state == SAID_SHOWN) {
        (void)said_put(m, e->words);
    }
    return rc;
}

int said_step(tg_gui_state *state, int *failed, char *why,
              unsigned long size)
{
    int changed = 0;
    int asked = 0;
    int i;

    *failed = 0;
    for (i = 0; i < state->message_count; ++i) {
        tg_gui_message *m = &state->messages[i];
        said_one *e = m->playable == 2 ? said_of(m->id, 0) : 0;

        if (e == 0) {
            continue;
        }
        if (e->state == SAID_COMES && !asked && --e->turns <= 0) {
            asked = 1;
            if (++e->looks > SAID_LOOKS) {
                e->state = SAID_OFFER; /* it never came */
                *failed = 2;
            } else {
                *failed = said_ask(e, why, size);
            }
            changed |= e->state != SAID_COMES;
        }
        if (e->state == SAID_SHOWN) {
            changed |= said_put(m, e->words); /* it was read again meanwhile */
        }
    }
    return changed;
}
