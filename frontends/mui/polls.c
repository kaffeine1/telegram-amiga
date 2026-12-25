/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The polls of the open chat: see polls.h.
 */

#include "polls.h"

#include "tg_gui_driver.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <string.h>

static void polls_add(char *out, unsigned long size, const char *utf8)
{
    unsigned long n = (unsigned long)strlen(out);

    tg_gui_driver_text_from_utf8(out + n, size - n, utf8);
}

/* In which order this account sees the answers of a poll that mixes them:
   the same one every time. Who made it sees them as they were written. */
static void polls_order(const tg_mtproto_poll *from, int count,
                        unsigned char *place)
{
    unsigned long hash[TG_MTPROTO_POLL_ANSWERS_MAX];
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    int i;
    int k;
    int n;

    (void)tg_mtproto_self_id(&hi, &lo);
    for (k = 0; k < count; ++k) {
        const tg_mtproto_poll_answer *a = &from->answers[k];
        unsigned long h = 2166136261UL ^ lo ^ from->id_lo ^ hi;

        for (i = 0; i < (int)a->option_len; ++i) {
            h = ((h ^ a->option[i]) * 16777619UL) & 0xffffffffUL;
        }
        h = ((h ^ (h >> 15)) * 0x2c1b3c6dUL) & 0xffffffffUL;
        hash[k] = h ^ (h >> 12);
        for (n = k; n > 0 && from->shuffle && !from->mine &&
                    hash[place[n - 1]] > hash[k]; --n) {
            place[n] = place[n - 1];
        }
        place[n] = (unsigned char)k;
    }
}

/* How long it is still open. */
static void polls_left(dv_poll *p, const tg_mtproto_poll *from)
{
    unsigned long now = tg_gui_session_server_time();
    unsigned long left;
    char time[48];
    char line[96];

    if (from->closed || from->until <= now || now == 0UL) {
        return;
    }
    left = from->until - now;
    left = left >= 86400UL  ? left - left % 86400UL
           : left >= 3600UL ? left - left % 3600UL
           : left >= 60UL   ? left - left % 60UL
                            : 60UL;
    tg_mtproto_period_text(time, sizeof(time), left);
    tg_locale_format(line, sizeof(line), TG_STR_U8(MSG_M_POLL_LEFT), time);
    polls_add(p->kind, sizeof(p->kind), "\n");
    polls_add(p->kind, sizeof(p->kind), line);
}

static void polls_fill(dv_poll *p, const tg_mtproto_poll *from, int mine)
{
    unsigned char place[TG_MTPROTO_POLL_ANSWERS_MAX];
    int hidden = from->hides && !from->closed;
    char votes[64];
    int k;

    p->id_hi = from->id_hi;
    p->id_lo = from->id_lo;
    p->open = !from->closed && !from->voted;
    /* Telegram tells who made the poll how it goes before they vote, and
       the right answer too: neither is shown until then */
    p->results = from->has_results && !p->open && !hidden;
    p->multiple = from->multiple;
    p->quiz = from->quiz;
    p->names = tg_mtproto_poll_has_names(from) && from->total_voters != 0UL &&
               (from->voted || from->closed || mine);
    polls_add(p->question, sizeof(p->question), from->question);
    polls_add(p->kind, sizeof(p->kind),
              from->quiz ? TG_STR_U8(MSG_S_W_QUIZ) : TG_STR_U8(MSG_S_W_POLL));
    if (from->closed) {
        polls_add(p->kind, sizeof(p->kind), TG_STR_U8(MSG_S_POLL_CLOSED));
    } else if (from->multiple && !from->voted) {
        polls_add(p->kind, sizeof(p->kind), TG_STR_U8(MSG_S_POLL_SEVERAL));
    }
    if (from->public_voters) {
        polls_add(p->kind, sizeof(p->kind), TG_STR_U8(MSG_S_POLL_PUBLIC));
    }
    polls_left(p, from);
    if (hidden && from->voted) {
        polls_add(p->foot, sizeof(p->foot), TG_STR_U8(MSG_M_POLL_AFTER));
    } else if (from->has_results) {
        tg_locale_format(votes, sizeof(votes),
                         from->total_voters == 1UL
                             ? TG_STR_U8(MSG_S_POLL_VOTES_1)
                             : TG_STR_U8(MSG_S_POLL_VOTES),
                         from->total_voters);
        polls_add(p->foot, sizeof(p->foot), votes);
    } else {
        polls_add(p->foot, sizeof(p->foot),
                  from->closed ? TG_STR_U8(MSG_S_POLL_NO_RESULTS)
                               : TG_STR_U8(MSG_S_POLL_VOTE_TO_SEE));
    }
    if (from->solution[0] != '\0' && !p->open) {
        polls_add(p->why, sizeof(p->why), from->solution);
    }
    p->count = from->answer_count > DV_POLL_ANSWERS ? DV_POLL_ANSWERS
                                                    : (int)from->answer_count;
    p->adds = from->adds && !from->closed && !from->quiz &&
              from->answer_count < (int)TG_MTPROTO_POLL_CREATE_MAX;
    polls_order(from, p->count, place);
    for (k = 0; k < p->count; ++k) {
        const tg_mtproto_poll_answer *a = &from->answers[place[k]];
        unsigned long share =
            from->total_voters > 0UL
                ? (a->voters * 100UL + from->total_voters / 2UL) /
                      from->total_voters
                : 0UL;

        polls_add(p->answer[k].text, sizeof(p->answer[k].text), a->text);
        p->answer[k].percent = share > 100UL ? 100 : (int)share;
        p->answer[k].chosen = a->chosen;
        p->answer[k].correct = a->correct && !p->open;
        p->answer[k].place = place[k];
        if (hidden && a->chosen) {
            p->mask |= 1UL << k;
        }
    }
}

static dv_poll *polls_find(dv_polls *polls, unsigned long id_hi,
                           unsigned long id_lo)
{
    int k;

    for (k = 0; k < polls->count; ++k) {
        if (polls->poll[k].id_hi == id_hi && polls->poll[k].id_lo == id_lo) {
            return &polls->poll[k];
        }
    }
    return 0;
}

void polls_look(const tg_gui_state *state, dv_polls *out)
{
    static dv_polls was;
    int i;

    was = *out;
    memset(out, 0, sizeof(*out)); /* all of it goes into the layout's key */
    sprintf(out->send, "%.*s", (int)sizeof(out->send) - 1,
            TG_STR(MSG_G_SEND_VOTE));
    sprintf(out->add, "%.*s", (int)sizeof(out->add) - 1,
            TG_STR(MSG_M_POLL_OPTION));
    for (i = state->message_count - 1; i >= 0 && out->count < DV_POLLS; --i) {
        const tg_gui_message *m = &state->messages[i];
        const tg_mtproto_poll *from;
        const dv_poll *old;

        if ((m->poll_id_hi == 0UL && m->poll_id_lo == 0UL) ||
            polls_find(out, m->poll_id_hi, m->poll_id_lo) != 0) {
            continue;
        }
        from = tg_mtproto_poll_find(m->poll_id_hi, m->poll_id_lo);
        if (from == 0) {
            continue; /* read too long ago: its message is text */
        }
        polls_fill(&out->poll[out->count], from,
                   m->is_own || tg_gui_open_chat_is_self(state));
        old = polls_find(&was, m->poll_id_hi, m->poll_id_lo);
        if (old != 0 && out->poll[out->count].open &&
            old->count == out->poll[out->count].count) {
            out->poll[out->count].mask = old->mask;
        }
        ++out->count;
    }
}

int polls_answer(dv_polls *polls, unsigned long id_hi, unsigned long id_lo,
                 int k, unsigned long *mask)
{
    dv_poll *p = polls_find(polls, id_hi, id_lo);

    if (p == 0 || !p->open || k >= p->count) {
        return -1;
    }
    if (k < 0) { /* the line that sends them */
        for (*mask = 0UL, k = 0; k < p->count; ++k) {
            *mask |= (p->mask >> k & 1UL) << p->answer[k].place;
        }
        return p->mask != 0UL ? 1 : -1;
    }
    if (p->multiple) {
        p->mask ^= 1UL << k;
        return 0;
    }
    *mask = 1UL << p->answer[k].place;
    return 1;
}
