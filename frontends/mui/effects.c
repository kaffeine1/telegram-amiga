/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The effects of messages: see effects.h.
 */

#include "effects.h"

#include <string.h>

#include "emojis.h"
#include "moves.h"
#include "tg_gui_session.h"

#define EFFECTS_FEW 7        /* on the menu, the arrow too */
#define EFFECTS_SIDE 256     /* as large as moves.c takes them */
#define EFFECTS_LEAST 96
#define EFFECTS_WAIT 12000UL /* milliseconds its file has to come */

static struct {
    unsigned long peer_hi; /* the chat whose newest message this is */
    unsigned long peer_lo;
    unsigned long newest;
    unsigned long message; /* the one it plays over, 0 = none */
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long since;
    dv_cell at; /* as the chat was painted last, w = 0: out of sight */
    int strip[TG_GUI_REACT_CHOICES_MAX]; /* which effect, -1 = the arrow */
    int strips;
} effects;

/* ---- To choose one ---- */

int effects_strip(dv_popup *p, int all, unsigned long id_hi,
                  unsigned long id_lo)
{
    int count = tg_gui_session_effects();
    int n = 0;
    int k;

    for (k = 0; k < count && n < TG_GUI_REACT_CHOICES_MAX; ++k) {
        unsigned long hi = 0UL;
        unsigned long lo = 0UL;
        int premium = 0;
        unsigned long face = tg_gui_session_effect(k, &hi, &lo, &premium);

        if (face <= DV_POPUP_OWN || emojis_place_cp(face) < 0) {
            continue;
        }
        if (!all && n == EFFECTS_FEW) { /* there is one more: the arrow */
            p->react[n - 1] = 0UL;
            p->chosen[n - 1] = 0;
            effects.strip[n - 1] = -1;
            break;
        }
        p->react[n] = face;
        p->chosen[n] = premium && !tg_gui_session_premium() ? DV_POPUP_SHUT
                       : hi == id_hi && lo == id_lo          ? 1
                                                             : 0;
        effects.strip[n++] = k;
    }
    effects.strips = n;
    p->reacts = n;
    return n;
}

int effects_at(int k, unsigned long *id_hi, unsigned long *id_lo)
{
    int premium = 0;

    if (k < 0 || k >= effects.strips) {
        return EFFECTS_NONE;
    }
    if (effects.strip[k] < 0) {
        return EFFECTS_ALL;
    }
    if (tg_gui_session_effect(effects.strip[k], id_hi, id_lo, &premium) ==
        0UL) {
        return EFFECTS_NONE;
    }
    return premium && !tg_gui_session_premium() ? EFFECTS_SHUT : EFFECTS_ONE;
}

unsigned long effects_face(const tg_gui_message *m)
{
    unsigned long face = tg_gui_session_effect_face(m->effect_hi,
                                                    m->effect_lo);

    return face != 0UL && emojis_place_cp(face) >= 0 ? face : 0UL;
}

/* ---- Over the chat ---- */

void effects_play(const tg_gui_message *m, unsigned long now)
{
    if ((m->effect_hi | m->effect_lo) == 0UL || m->id == 0UL) {
        return;
    }
    effects.message = m->id;
    effects.id_hi = m->effect_hi;
    effects.id_lo = m->effect_lo;
    effects.since = now;
    effects.at.w = 0;
    (void)tg_gui_session_effect_face(m->effect_hi, m->effect_lo);
    moves_again(m->effect_hi, m->effect_lo);
}

void effects_look(const tg_gui_state *s, unsigned long now, int may)
{
    const tg_gui_message *play = 0;
    unsigned long newest = 0UL;
    int same = s->open_chat_valid &&
               s->open_chat.peer_id_hi == effects.peer_hi &&
               s->open_chat.peer_id_lo == effects.peer_lo;
    int i;

    for (i = 0; i < s->message_count; ++i) {
        const tg_gui_message *m = &s->messages[i];

        if (same && effects.newest != 0UL && m->id > effects.newest &&
            (m->effect_hi | m->effect_lo) != 0UL) {
            play = m;
        }
        newest = m->id > newest ? m->id : newest;
    }
    if (!same) {
        effects.message = 0UL;
        effects.newest = 0UL;
        effects.peer_hi = s->open_chat.peer_id_hi;
        effects.peer_lo = s->open_chat.peer_id_lo;
    }
    effects.newest = newest > effects.newest ? newest : effects.newest;
    if (play != 0 && may) {
        effects_play(play, now);
    }
}

int effects_beat(unsigned long now)
{
    if (effects.message == 0UL ||
        (!moves_ended(effects.id_hi, effects.id_lo) &&
         (moves_picture(effects.id_hi, effects.id_lo, effects.at.w,
                        effects.at.h) != 0 ||
          ((now - effects.since) & 0xffffffffUL) < EFFECTS_WAIT))) {
        return 0;
    }
    effects.message = 0UL;
    return 1;
}

int effects_on(void)
{
    return effects.message != 0UL;
}

/* A square by the time of its bubble, all of it in the chat. */
static int effects_cell(const dv_chat *v, const tg_gui_state *s, int w,
                        int h, int scroll, dv_cell *at)
{
    dv_cell b;
    int side = w < h ? w : h;
    int i;

    side = side > EFFECTS_SIDE ? EFFECTS_SIDE : side;
    for (i = 0; i < s->message_count && s->messages[i].id != effects.message;
         ++i) {
        ;
    }
    if (effects.message == 0UL || side < EFFECTS_LEAST ||
        i == s->message_count || !dv_chat_bubble(v, h, scroll, i, &b) ||
        b.y + b.h <= 0 || b.y >= h) {
        return 0;
    }
    at->w = side;
    at->h = side;
    at->x = s->messages[i].is_own ? b.x + b.w - side : b.x;
    at->y = b.y + b.h - side / 2;
    at->x = at->x > w - side ? w - side : at->x;
    at->y = at->y > h - side ? h - side : at->y;
    at->x = at->x < 0 ? 0 : at->x;
    at->y = at->y < 0 ? 0 : at->y;
    return 1;
}

void effects_place(const dv_chat *v, const tg_gui_state *s, int x, int y,
                   int w, int h, int scroll)
{
    if (!effects_cell(v, s, w, h, scroll, &effects.at)) {
        memset(&effects.at, 0, sizeof(effects.at));
    }
    effects.at.x += x;
    effects.at.y += y;
}

int effects_is(unsigned long id_hi, unsigned long id_lo)
{
    return effects.message != 0UL && id_hi == effects.id_hi &&
           id_lo == effects.id_lo;
}

int effects_over(unsigned long id_hi, unsigned long id_lo, int x, int y,
                 int w, int h)
{
    const dv_cell *at = &effects.at;

    return effects.message != 0UL && at->w > 0 &&
           (id_hi != effects.id_hi || id_lo != effects.id_lo) && x < at->x + at->w && at->x < x + w &&
           y < at->y + at->h && at->y < y + h;
}

void effects_paint(dv_canvas *c, const dv_chat *v, const tg_gui_state *s,
                   int x, int y, int w, int h, int scroll,
                   const unsigned char *(*picture)(unsigned long id_hi,
                                                   unsigned long id_lo,
                                                   int w, int h))
{
    const unsigned char *now;
    dv_cell at;

    if (!effects_cell(v, s, w, h, scroll, &at) ||
        !dv_seen(c, x + at.x, y + at.y, at.w, at.h)) {
        return;
    }
    now = picture(effects.id_hi, effects.id_lo, at.w, at.h);
    if (now != 0) {
        c->argb(c, x + at.x, y + at.y, at.w, at.h, now, 4 * at.w);
    }
    if (c->spot != 0) {
        c->spot(c, 2, effects.id_hi, effects.id_lo, x + at.x, y + at.y, at.w,
                at.h, -1L);
    }
}
