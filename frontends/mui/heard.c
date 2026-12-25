/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * How what is heard goes on: see heard.h.
 */

#include "heard.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define HEARD_LAST 128

static int heard_paces[2] = {100, 100};
static int heard_again; /* heard_repeat() */
static int heard_mixed;
static unsigned long heard_last[HEARD_LAST]; /* the newest at the end */
static int heard_count;

int heard_pace(int song)
{
    return heard_paces[song != 0];
}

void heard_pace_next(int song)
{
    int *p = &heard_paces[song != 0];

    *p = *p >= 200 ? 100 : *p + 50;
}

const char *heard_pace_text(int percent)
{
    return percent == 150 ? "1.5x" : percent == 200 ? "2x" : "1x";
}

int heard_repeat(void)
{
    return heard_again;
}

void heard_repeat_next(void)
{
    heard_again = (heard_again + 1) % 3;
}

int heard_shuffle(void)
{
    return heard_mixed;
}

void heard_shuffle_turn(void)
{
    heard_mixed = !heard_mixed;
    if (heard_mixed && heard_count > 1) { /* this one alone counts */
        heard_last[0] = heard_last[heard_count - 1];
        heard_count = 1;
    }
}

static int heard_was(unsigned long id)
{
    int k;

    for (k = 0; k < heard_count && heard_last[k] != id; ++k) {
    }
    return k < heard_count ? k : -1;
}

void heard_begins(unsigned long id)
{
    int k = heard_was(id);

    if (k < 0 && heard_count == HEARD_LAST) {
        k = 0;
    }
    if (k >= 0) {
        memmove(heard_last + k, heard_last + k + 1,
                (size_t)(heard_count - k - 1) * sizeof(heard_last[0]));
        --heard_count;
    }
    heard_last[heard_count++] = id;
}

static int heard_song(const tg_gui_message *m)
{
    return m->playable == 3 && m->id != 0UL;
}

/* One of those that were not heard yet, whichever. */
static int heard_any(const tg_gui_state *s, unsigned long id)
{
    static unsigned long seed;
    int fresh = 0;
    int k;

    for (k = 0; k < s->message_count; ++k) {
        fresh += heard_song(&s->messages[k]) &&
                 heard_was(s->messages[k].id) < 0;
    }
    if (fresh == 0) {
        if (heard_again != 1) {
            return -1;
        }
        heard_count = 0; /* all over again */
        heard_begins(id);
        for (k = 0; k < s->message_count; ++k) {
            fresh += heard_song(&s->messages[k]) && s->messages[k].id != id;
        }
        if (fresh == 0) {
            return -1;
        }
    }
    if (seed == 0UL) {
        seed = (unsigned long)time(0);
    }
    seed = (seed * 1103515245UL + 12345UL) & 0x7fffffffUL;
    fresh = (int)((seed >> 8) % (unsigned long)fresh);
    for (k = 0; k < s->message_count; ++k) {
        if (heard_song(&s->messages[k]) &&
            heard_was(s->messages[k].id) < 0 && fresh-- == 0) {
            return k;
        }
    }
    return -1;
}

int heard_beside(const tg_gui_state *state, unsigned long id, int way,
                 int ended)
{
    int all = state->message_count;
    int here = -1;
    int k;
    int i;

    for (k = 0; k < all; ++k) {
        here = state->messages[k].id == id ? k : here;
    }
    if (ended && heard_again == 2) {
        return here;
    }
    if (heard_mixed && way < 0) { /* the one that was heard before */
        k = heard_was(id);
        for (i = 0; i < all && k > 0; ++i) {
            if (state->messages[i].id == heard_last[k - 1]) {
                return i;
            }
        }
        return -1;
    }
    if (here < 0) {
        return -1;
    }
    if (heard_mixed) {
        k = heard_any(state, id);
        return k < 0 && ended && heard_again == 1 ? here : k;
    }
    for (k = 1; k <= all; ++k) {
        i = here + way * k;
        if (i < 0 || i >= all) {
            if (heard_again != 1) {
                break;
            }
            i = (i + all) % all;
        }
        if (heard_song(&state->messages[i]) && (i != here || ended)) {
            return i;
        }
    }
    return -1;
}

void heard_write(char *line)
{
    sprintf(line, "heard=%d %d %d %d\n", heard_paces[0], heard_paces[1],
            heard_again, heard_mixed);
}

int heard_read(const char *line)
{
    int got[4];
    int n;
    int k;

    if (strncmp(line, "heard=", 6U) != 0) {
        return 0;
    }
    n = sscanf(line + 6, "%d %d %d %d", &got[0], &got[1], &got[2], &got[3]);
    if (n >= 2) {
        for (k = 0; k < 2; ++k) {
            heard_paces[k] = got[k] == 150 || got[k] == 200 ? got[k] : 100;
        }
    }
    if (n == 4) {
        heard_again = got[2] >= 0 && got[2] <= 2 ? got[2] : 0;
        heard_mixed = got[3] == 1;
    }
    return 1;
}
