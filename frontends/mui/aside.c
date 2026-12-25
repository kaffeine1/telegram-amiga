/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See aside.h.
 */

#include "aside.h"

#include <stdlib.h>
#include <string.h>

typedef struct aside {
    struct aside *next;
    unsigned long hi; /* the chat, */
    unsigned long lo;
    int group;
    unsigned long topic; /* and the topic, 0 = none */
    unsigned long reply;
    char sender[TG_GUI_NAME_MAX];
    char snippet[TG_GUI_REPLY_MAX];
    char text[1]; /* as long as it is */
} aside;

static aside *aside_first;

/* Where the open chat's hangs, or would. */
static aside **aside_find(const tg_gui_state *s)
{
    aside **at = &aside_first;

    while (*at != 0 && ((*at)->hi != s->open_chat.peer_id_hi ||
                        (*at)->lo != s->open_chat.peer_id_lo ||
                        (*at)->group != (s->open_chat.is_group != 0) ||
                        (*at)->topic != s->topic_open)) {
        at = &(*at)->next;
    }
    return at;
}

static aside *aside_make(const tg_gui_state *s)
{
    unsigned long len = (unsigned long)strlen(s->input);
    aside *one = (aside *)malloc(sizeof(*one) + (size_t)len);

    if (one != 0) {
        one->hi = s->open_chat.peer_id_hi;
        one->lo = s->open_chat.peer_id_lo;
        one->group = s->open_chat.is_group != 0;
        one->topic = s->topic_open;
        one->reply = s->reply_to_id;
        strcpy(one->sender, s->reply_sender);
        strcpy(one->snippet, s->reply_snippet);
        memcpy(one->text, s->input, (size_t)len + 1U);
    }
    return one;
}

int aside_press(tg_gui_state *state)
{
    aside **at = aside_find(state);
    aside *was = *at;
    aside *one = 0;

    if (!state->open_chat_valid ||
        (state->input[0] == '\0' && was == 0)) {
        return ASIDE_NOTHING;
    }
    if (state->input[0] != '\0') {
        one = aside_make(state);
        if (one == 0) {
            return ASIDE_FULL;
        }
    }
    if (was != 0) {
        *at = was->next;
    }
    if (one != 0) {
        one->next = aside_first;
        aside_first = one;
        state->input[0] = '\0';
        state->reply_to_id = 0UL;
        state->reply_sender[0] = '\0';
        state->reply_snippet[0] = '\0';
    }
    if (was == 0) {
        return ASIDE_PUT;
    }
    strcpy(state->input, was->text); /* it was in there before */
    if (was->reply != 0UL) {
        state->reply_to_id = was->reply;
        strcpy(state->reply_sender, was->sender);
        strcpy(state->reply_snippet, was->snippet);
    }
    free(was);
    return one != 0 ? ASIDE_SWAPPED : ASIDE_BACK;
}

int aside_count(void)
{
    const aside *one;
    int n = 0;

    for (one = aside_first; one != 0; one = one->next) {
        ++n;
    }
    return n;
}

void aside_free(void)
{
    while (aside_first != 0) {
        aside *next = aside_first->next;

        free(aside_first);
        aside_first = next;
    }
}
