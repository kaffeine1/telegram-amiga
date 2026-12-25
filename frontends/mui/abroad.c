/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See abroad.h.
 */

#include "abroad.h"

#include "tg_gui_session.h"
#include "tongue.h"

#include <stdio.h>
#include <string.h>

#define ABROAD_LOOK 12 /* messages of the others, for their language */

static struct {
    unsigned long was; /* what was written, as a number, 0 = nothing */
    unsigned long is;  /* and its translation */
    int last;          /* the language chosen last + 1, 0 = none yet */
} abroad;

static unsigned long abroad_sum(const char *text)
{
    unsigned long n = 5381UL;

    while (*text != '\0') {
        n = (n * 33UL + (unsigned char)*text++) & 0xffffffffUL;
    }
    return n | 1UL;
}

/* The language most of the last messages of the others are in, unless the
   text is in it already; -1 = it cannot be told. */
static int abroad_theirs(const tg_gui_state *state)
{
    int hits[TONGUES];
    const char *mine = tongue_of(state->input,
                                 (unsigned long)strlen(state->input));
    int best = -1;
    int seen = 0;
    int i;
    int k;

    memset(hits, 0, sizeof(hits));
    for (i = state->message_count - 1; i >= 0 && seen < ABROAD_LOOK; --i) {
        const tg_gui_message *m = &state->messages[i];
        unsigned long from;
        unsigned long to;
        const char *code;

        if (m->is_own || m->is_system || tongue_changed(m) ||
            !tongue_words(m, &from, &to)) {
            continue;
        }
        ++seen;
        code = tongue_of(m->text + from, to - from);
        for (k = 0; k < TONGUES; ++k) {
            hits[k] += code[0] != '\0' && strcmp(code, tongue_code(k)) == 0;
        }
    }
    for (k = 0; k < TONGUES; ++k) {
        if (hits[k] > (best < 0 ? 0 : hits[best])) {
            best = k;
        }
    }
    return best >= 0 && strcmp(mine, tongue_code(best)) == 0 ? -1 : best;
}

int abroad_order(const tg_gui_state *state, int k, int *likely)
{
    int first = abroad_theirs(state);

    first = first < 0 ? abroad.last - 1 : first;
    *likely = k == 0 && first >= 0;
    if (k < 0 || k >= TONGUES) {
        return -1;
    }
    if (first < 0) {
        return k;
    }
    return k == 0 ? first : k <= first ? k - 1 : k;
}

/* The composer's text gives its place to another. */
static void abroad_put(compose *u, tg_gui_state *state, const char *text)
{
    unsigned long was = abroad_sum(state->input);

    compose_select_all(state);
    (void)compose_insert(u, state, text, (unsigned long)strlen(text),
                         COMPOSE_WHOLE);
    abroad.was = was;
    abroad.is = abroad_sum(state->input);
}

int abroad_rewrite(compose *u, tg_gui_state *state, int how, char *why,
                   unsigned long size)
{
    static char text[TG_GUI_INPUT_MAX];
    int rc;

    why[0] = '\0';
    if (state->input[0] == '\0') {
        return 2;
    }
    rc = tg_gui_session_rewrite(state, state->input, how, text, sizeof(text),
                                why, size, stdout);
    if (rc == 0 && strcmp(text, state->input) != 0) {
        abroad_put(u, state, text);
    }
    return rc;
}

int abroad_go(compose *u, tg_gui_state *state, int to, char *why,
              unsigned long size)
{
    static char text[TG_GUI_INPUT_MAX];
    const char *code = tongue_code(to);
    int rc;

    why[0] = '\0';
    if (code == 0 || state->input[0] == '\0') {
        return 2;
    }
    rc = tg_gui_session_translate_text(state, state->input, code, text,
                                       sizeof(text), why, size, stdout);
    if (rc != 0) {
        return rc;
    }
    abroad.last = to + 1;
    if (strcmp(text, state->input) == 0) {
        return 0; /* it was in that language */
    }
    abroad_put(u, state, text);
    return 0;
}

int abroad_there(const compose *u, const tg_gui_state *state)
{
    return abroad.was != 0UL && compose_can_undo(u) &&
           abroad_sum(state->input) == abroad.is;
}

int abroad_back(compose *u, tg_gui_state *state)
{
    int there = abroad_there(u, state);

    while (there && abroad_sum(state->input) != abroad.was) {
        if (!compose_undo(u, state)) {
            return 0; /* as far as it goes */
        }
    }
    return there;
}

void abroad_forget(void)
{
    abroad.was = 0UL;
}
