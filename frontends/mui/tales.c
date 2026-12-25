/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The stories: who has some, which ones, and what is known of each
 * (tales.h).
 */

#include "tales.h"

#include "dv_pictures.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdlib.h>
#include <string.h>

/* ---- What is known ---- */

static void tale_free(tale *s)
{
    free(s->caption);
    free(s->photo);
    free(s->film);
    memset(s, 0, sizeof(*s));
}

tales_person *tales_person_new(const tg_mtproto_story_peer *who,
                               const char *name)
{
    tales_person *p = (tales_person *)malloc(sizeof(*p));

    if (p != 0) {
        memset(p, 0, sizeof(*p));
        p->who = *who;
        p->own = who->constructor == TG_MTPROTO_PEER_SELF_CONSTRUCTOR;
        sprintf(p->name, "%.*s", (int)sizeof(p->name) - 1, name);
    }
    return p;
}

void tales_person_free(tales_person *p)
{
    int k;

    if (p == 0) {
        return;
    }
    for (k = 0; k < p->count; ++k) {
        tale_free(&p->of[k]);
    }
    free(p->of);
    free(p);
}

static int tales_find(const tales_person *p, unsigned long id)
{
    int k;

    for (k = 0; k < p->count; ++k) {
        if (p->of[k].id == id) {
            return k;
        }
    }
    return -1;
}

static void *tales_copy(void *was, const void *from, size_t size, int is)
{
    void *to = is && was == 0 ? malloc(size) : was;

    if (!is) {
        free(was);
        return 0;
    }
    if (to != 0) {
        memcpy(to, from, size);
    }
    return to;
}

tales_person *tales_person_copy(const tales_person *p)
{
    tales_person *to = (tales_person *)malloc(sizeof(*to));
    int k;

    if (to == 0) {
        return 0;
    }
    *to = *p;
    to->count = 0;
    to->room = p->count;
    to->of = (tale *)malloc((size_t)(p->count + 1) * sizeof(*to->of));
    for (k = 0; to->of != 0 && k < p->count; ++k) {
        const tale *s = &p->of[k];
        tale *one = &to->of[to->count++];

        *one = *s;
        one->asked = 0;
        one->photo = (tg_mtproto_photo_meta *)tales_copy(
            0, s->photo, sizeof(*s->photo), s->photo != 0);
        one->film = (tg_mtproto_document_meta *)tales_copy(
            0, s->film, sizeof(*s->film), s->film != 0);
        one->caption = (char *)tales_copy(
            0, s->caption, s->caption != 0 ? strlen(s->caption) + 1U : 0U,
            s->caption != 0);
    }
    if (to->of == 0) {
        free(to);
        to = 0;
    }
    return to;
}

int tales_put(tales_person *p, const tg_mtproto_story *s)
{
    static char text[TG_MTPROTO_STORY_CAPTION];
    int k = tales_find(p, s->id);
    tale *t;

    if (k < 0) {
        if (p->count >= TALES_EACH || s->id == 0UL) {
            return 0;
        }
        if (p->count == p->room) {
            tale *more = (tale *)realloc(
                p->of, (size_t)(p->room + 6) * sizeof(*more));

            if (more == 0) {
                return 0;
            }
            p->of = more;
            p->room += 6;
        }
        for (k = p->count; k > 0 && (p->kept ? p->of[k - 1].id < s->id
                                             : p->of[k - 1].id > s->id);
             --k) {
            p->of[k] = p->of[k - 1];
        }
        ++p->count;
        memset(&p->of[k], 0, sizeof(p->of[k]));
        p->of[k].id = s->id;
        p->of[k].what = TG_MTPROTO_STORY_BARE;
    }
    t = &p->of[k];
    if (s->what == TG_MTPROTO_STORY_BARE && s->date == 0UL) {
        return 1;
    }
    if (s->what == TG_MTPROTO_STORY_GONE) {
        k = t->asked;
        tale_free(t);
        t->id = s->id;
        t->asked = k;
        t->what = s->what;
        return 1;
    }
    t->date = s->date;
    t->expires = s->expires;
    t->friends = s->close_friends;
    if (s->what == TG_MTPROTO_STORY_BARE) {
        return 1; /* what was known of it stays */
    }
    t->what = s->what;
    t->sent = s->sent != 0UL || s->sent_hi != 0UL || s->sent_lo != 0UL;
    t->views = s->views;
    t->loved = s->loved;
    t->seconds = s->seconds;
    t->photo = (tg_mtproto_photo_meta *)tales_copy(
        t->photo, &s->photo, sizeof(s->photo), s->photo.has_photo);
    t->film = (tg_mtproto_document_meta *)tales_copy(
        t->film, &s->film, sizeof(s->film),
        s->what == TG_MTPROTO_STORY_VIDEO && s->film.has_document);
    free(t->caption);
    t->caption = 0;
    tg_gui_driver_text_from_utf8(text, sizeof(text), s->caption);
    if (text[0] != '\0') {
        t->caption = (char *)malloc(strlen(text) + 1U);
        if (t->caption != 0) {
            strcpy(t->caption, text);
        }
    }
    return 1;
}

int tales_prune(tales_person *p, unsigned long now)
{
    int left = 0;
    int k;

    for (k = 0; k < p->count; ++k) {
        if (!p->kept && p->of[k].expires != 0UL && p->of[k].expires <= now) {
            tale_free(&p->of[k]);
        } else {
            tale one = p->of[k];

            p->of[left++] = one;
        }
    }
    p->count = left;
    return left;
}

int tales_unseen(const tales_person *p)
{
    return p->count > 0 && p->of[p->count - 1].id > p->read;
}

/* ---- The row over the chats ---- */

static int tales_rank(const tales_person *p)
{
    return p->own ? 0 : tales_unseen(p) ? 1 : 2;
}

static void tales_row(tales *t)
{
    int k;

    for (k = 0; k < t->count; ++k) {
        const tales_person *p = t->person[k];
        dv_teller *row = &t->row[k];

        memset(row, 0, sizeof(*row));
        sprintf(row->name, "%.*s", (int)sizeof(row->name) - 1,
                p->own ? TG_STR(MSG_M_MY_STORY) : p->name);
        tg_gui_driver_initials(row->initials, sizeof(row->initials), p->name);
        row->color = tg_gui_driver_color_for(p->name);
        row->id_hi = p->who.id_hi;
        row->id_lo = p->who.id_lo;
        row->unseen = tales_unseen(p);
    }
    t->strip.of = t->row;
    t->strip.count = t->count;
}

void tales_sort(tales *t)
{
    int k;

    for (k = 1; k < t->count; ++k) {
        tales_person *one = t->person[k];
        int to = k;

        while (to > 0 && tales_rank(t->person[to - 1]) > tales_rank(one)) {
            t->person[to] = t->person[to - 1];
            --to;
        }
        t->person[to] = one;
    }
    tales_row(t);
}

static void tales_none(tales *t)
{
    while (t->count > 0) {
        tales_person_free(t->person[--t->count]);
        t->person[t->count] = 0;
    }
    t->strip.count = 0;
}

void tales_free(tales *t)
{
    tales_none(t);
    memset(t, 0, sizeof(*t));
}

/* ---- Asking ---- */

typedef struct tales_answer {
    tales *all;
    tales_person *into; /* whose the stories are that follow, 0 = nobody's */
    int fresh;          /* the first page: those from before go */
} tales_answer;

static void tales_told(void *data, unsigned long constructor,
                       unsigned long id_hi, unsigned long id_lo,
                       unsigned long read_id)
{
    tales_answer *a = (tales_answer *)data;
    tales *t = a->all;
    tg_mtproto_story_peer who;
    char name[TG_GUI_NAME_MAX];
    int k;

    if (a->fresh) {
        tales_none(t);
        a->fresh = 0;
    }
    a->into = 0;
    memset(&who, 0, sizeof(who));
    who.constructor = constructor;
    who.id_hi = id_hi;
    who.id_lo = id_lo;
    if (t->count >= TALES_PEOPLE ||
        !tg_gui_session_story_who(&who, name, sizeof(name))) {
        return;
    }
    for (k = 0; k < t->count; ++k) {
        if (t->person[k]->who.id_hi == id_hi &&
            t->person[k]->who.id_lo == id_lo &&
            t->person[k]->who.constructor == who.constructor) {
            a->into = t->person[k];
            return;
        }
    }
    a->into = tales_person_new(&who, name);
    if (a->into != 0) {
        a->into->read = read_id;
        t->person[t->count++] = a->into;
    }
}

static void tales_story(void *data, const tg_mtproto_story *story)
{
    tales_answer *a = (tales_answer *)data;

    if (a->into != 0 && story->what != TG_MTPROTO_STORY_LIVE &&
        story->what != TG_MTPROTO_STORY_GONE) {
        (void)tales_put(a->into, story);
    }
}

/* Without those that are over, and who has none left. */
static int tales_tidy(tales *t, unsigned long now)
{
    int was = t->count;
    int left = 0;
    int k;

    for (k = 0; k < was; ++k) {
        if (tales_prune(t->person[k], now) > 0) {
            t->person[left++] = t->person[k];
        } else {
            tales_person_free(t->person[k]);
        }
    }
    t->count = left;
    tales_sort(t);
    return left != was;
}

#define TALES_PAGES 4

int tales_step(tales *t, unsigned long now, FILE *stream)
{
    static tg_mtproto_stories_head head;
    tg_mtproto_story_sink sink;
    tales_answer answer;
    int rc;

    if (!t->more && t->asked_at != 0UL && now >= t->asked_at &&
        now - t->asked_at < TALES_AGAIN) {
        return TALES_NOTHING;
    }
    if (!t->more) {
        t->asked_at = now == 0UL ? 1UL : now;
        t->pages = 0;
    }
    answer.all = t;
    answer.into = 0;
    answer.fresh = !t->more;
    sink.data = &answer;
    sink.person = tales_told;
    sink.story = tales_story;
    rc = tg_gui_session_stories_all(t->more, t->state, &sink, &head, stream);
    t->more = 0;
    if (rc != 0) { /* the same as before, or no answer: these stay */
        return tales_tidy(t, now) ? TALES_NEW : TALES_SAME;
    }
    if (answer.fresh) {
        tales_none(t); /* nobody has any */
    }
    memcpy(t->state, head.state, sizeof(t->state));
    t->more = head.has_more && ++t->pages < TALES_PAGES &&
              t->count < TALES_PEOPLE;
    (void)tales_tidy(t, now);
    return TALES_NEW;
}

/* ---- Watching them ---- */

tales_person *tales_whose(const tales_watch *w)
{
    return w->all == 0                                       ? w->alone
           : w->person >= 0 && w->person < w->all->count
               ? w->all->person[w->person]
               : 0;
}

tale *tales_now(const tales_watch *w)
{
    const tales_person *p = tales_whose(w);

    return p != 0 && w->at >= 0 && w->at < p->count ? &p->of[w->at] : 0;
}

void tales_when(char *out, unsigned long size, const tg_gui_state *state,
                const tale *s)
{
    unsigned long now = tg_gui_session_server_time();
    unsigned long age = now > s->date ? now - s->date : 0UL;
    char text[64];

    text[0] = '\0';
    if (s->date == 0UL) {
        ;
    } else if (age < 60UL) {
        tg_locale_format(text, sizeof(text), "%s", TG_STR(MSG_M_JUST_NOW));
    } else if (age < 3600UL) {
        tg_locale_format(text, sizeof(text),
                         age < 120UL ? TG_STR(MSG_M_MINUTE_AGO)
                                     : TG_STR(MSG_M_MINUTES_AGO),
                         age / 60UL);
    } else if (age < 86400UL) {
        tg_locale_format(text, sizeof(text),
                         age < 7200UL ? TG_STR(MSG_M_HOUR_AGO)
                                      : TG_STR(MSG_M_HOURS_AGO),
                         age / 3600UL);
    } else {
        unsigned long at = tg_gui_session_display_time(s->date);

        tg_gui_day_label(state, at / TG_GUI_DAY_SECONDS + 1UL, text,
                         sizeof(text) - 8UL);
        sprintf(text + strlen(text), ", %02lu:%02lu", at / 3600UL % 24UL,
                at / 60UL % 60UL);
    }
    if (s->friends) {
        tg_locale_format(out, size, "%s, %s", text,
                         TG_STR(MSG_M_CLOSE_FRIENDS));
    } else {
        tg_locale_format(out, size, "%s", text);
    }
}

static void tales_teller(dv_teller *out, const tales_person *p)
{
    memset(out, 0, sizeof(*out));
    sprintf(out->name, "%.*s", (int)sizeof(out->name) - 1,
            p->own ? TG_STR(MSG_M_MY_STORY) : p->name);
    tg_gui_driver_initials(out->initials, sizeof(out->initials), p->name);
    out->color = tg_gui_driver_color_for(p->name);
    out->id_hi = p->who.id_hi;
    out->id_lo = p->who.id_lo;
    out->unseen = tales_unseen(p);
}

/* The one to begin with: the first not seen, else the first. */
static int tales_first(const tales_person *p)
{
    int k;

    for (k = 0; k < p->count; ++k) {
        if (p->of[k].id > p->read) {
            return k;
        }
    }
    return 0;
}

static void tales_picture(tales_watch *w, unsigned char *rgb, int pw, int ph)
{
    free(w->rgb);
    w->rgb = rgb;
    w->look.rgb = rgb;
    w->look.rgb_w = pw;
    w->look.rgb_h = ph;
    ++w->look.serial;
}

/* What is on the disk of a photo that is small: as the chat shows it, or
   the few dots that came with it. */
static unsigned char *tales_small(const tg_mtproto_photo_meta *photo, int *pw,
                                  int *ph)
{
    unsigned char *rgb = 0;
    char path[64];

    if (tg_gui_session_photo_cache_path(path, sizeof(path), photo->id_hi,
                                        photo->id_lo,
                                        TG_GUI_PHOTO_KIND_INLINE) == 0) {
        rgb = dv_picture_whole(path, pw, ph);
    }
    if (rgb == 0 &&
        tg_gui_session_photo_thumb_cache_path(path, sizeof(path),
                                              photo->id_hi,
                                              photo->id_lo) == 0) {
        rgb = dv_picture_whole(path, pw, ph);
    }
    return rgb;
}

/* The people beside this one, with what their next story looks like. */
static void tales_beside(tales_watch *w)
{
    int k;

    for (k = 0; k < 2; ++k) {
        dv_story_side *side = &w->look.side[k];
        const tales_person *p = 0;
        const tale *s = 0;
        int i = w->person + (k == 0 ? -1 : 1);

        if (w->all != 0 && i >= 0 && i < w->all->count) {
            p = w->all->person[i];
            s = p->count > 0 ? &p->of[tales_first(p)] : 0;
        }
        side->who.name[0] = '\0';
        if (s == 0 || s->photo == 0 || s->photo->id_lo != w->near_id[k]) {
            free(w->near_rgb[k]);
            w->near_rgb[k] = 0;
            w->near_id[k] = 0UL;
            side->rgb = 0;
        }
        if (p == 0) {
            continue;
        }
        tales_teller(&side->who, p);
        if (s != 0 && s->photo != 0 && w->near_rgb[k] == 0) {
            tg_gui_session_story_photo(s->photo, 0);
            w->near_rgb[k] = tales_small(s->photo, &side->rgb_w,
                                         &side->rgb_h);
            w->near_id[k] = s->photo->id_lo;
            side->rgb = w->near_rgb[k];
            ++side->serial;
        }
    }
}

/* What is known of the story that is shown now. */
static void tales_look(tales_watch *w)
{
    const tales_person *p = tales_whose(w);
    const tale *s = tales_now(w);
    dv_story *l = &w->look;

    tales_teller(&l->who, p);
    if (w->all == 0) { /* its name is Telegram's, whosever it is */
        sprintf(l->who.name, "%.*s", (int)sizeof(l->who.name) - 1, p->name);
    }
    tales_when(l->when, sizeof(l->when), w->state, s);
    l->caption = s->caption;
    l->note = s->what == TG_MTPROTO_STORY_GONE ? TG_STR(MSG_ST_STORY_GONE)
              : s->what == TG_MTPROTO_STORY_OTHER
                  ? TG_STR(MSG_M_STORY_OTHER)
                  : 0;
    l->count = p->count;
    l->now = w->at;
    l->answers = !p->own && s->what != TG_MTPROTO_STORY_GONE;
    l->hearted = s->sent;
    l->link = s->what != TG_MTPROTO_STORY_GONE &&
              s->what != TG_MTPROTO_STORY_BARE;
    l->views = p->own && l->link ? (long)s->views : -1L;
    l->loved = (long)s->loved;
    l->prev = w->at > 0 || (w->all != 0 && w->person > 0);
    l->next = w->at + 1 < p->count ||
              (w->all != 0 && w->person + 1 < w->all->count);
}

/* The photo of the story, as far as it is here. */
static int tales_load(tales_watch *w)
{
    tale *s = tales_now(w);
    int kind = tg_gui_session_viewer_photo_kind();
    unsigned long done = 0UL;
    unsigned long total = 0UL;
    unsigned char *rgb;
    char path[64];
    int have;
    int percent;
    int pw = 0;
    int ph = 0;

    have = tg_gui_session_request_photo_jpeg(s->photo->id_hi, s->photo->id_lo,
                                             kind);
    if (have == 2 && tg_gui_session_photo_cache_path(
                         path, sizeof(path), s->photo->id_hi,
                         s->photo->id_lo, kind) == 0) {
        rgb = dv_picture_whole(path, &pw, &ph);
        if (rgb != 0) {
            tales_picture(w, rgb, pw, ph);
            w->whole = 1;
            s->asked = 0;
        } else if (++w->refused < 3) { /* another of its sizes may do */
            tg_gui_session_photo_decode_failed_variant(
                s->photo->id_hi, s->photo->id_lo, kind);
            return 0;
        } else {
            w->whole = -1;
        }
    } else if (have != 1) {
        w->whole = -1;
    }
    if (w->whole != 0) {
        w->look.percent = -1;
        return 1;
    }
    (void)tg_gui_session_photo_fetch_progress(s->photo->id_hi,
                                              s->photo->id_lo, kind, &done,
                                              &total);
    percent = total == 0UL    ? 0
              : done >= total ? 100
                              : (int)(done / (total / 100UL + 1UL));
    if (percent != w->look.percent) {
        w->look.percent = percent;
        return 1;
    }
    return 0;
}

/* Its media, once they are known. */
static void tales_media(tales_watch *w)
{
    const tale *s = tales_now(w);
    char path[64];
    int pw = 0;
    int ph = 0;

    w->look.percent = -1;
    if (s->what == TG_MTPROTO_STORY_BARE) {
        w->look.percent = 0;
        return;
    }
    if (s->what == TG_MTPROTO_STORY_VIDEO) {
        if (s->film != 0) {
            char line[80];

            sprintf(line, "story film: %lux%lu %.7s %lu KB",
                    s->film->width, s->film->height, s->film->codec,
                    s->film->size_lo / 1024UL);
            tg_gui_log(line);
        }
        w->film = s->film == 0              ? TALES_FILM_BAD
                  : tales_film_path(s, path) ? TALES_FILM_HERE
                                             : TALES_FILM_WANT;
    }
    if (s->photo == 0) {
        w->whole = -1;
        return;
    }
    tg_gui_session_story_photo(s->photo, 0);
    w->look.percent = 0;
    if (w->film == TALES_FILM_NONE || w->film == TALES_FILM_BAD) {
        (void)tales_load(w);
    }
    if (w->rgb == 0) { /* until then */
        unsigned char *rgb = tales_small(s->photo, &pw, &ph);

        tales_picture(w, rgb, pw, ph);
    }
}

/* Another story is shown. */
static void tales_begin(tales_watch *w)
{
    w->whole = 0;
    w->seen = 0;
    w->tries = 0;
    w->refused = 0;
    w->film = TALES_FILM_NONE;
    w->ran = 0UL;
    w->clock = 0UL;
    w->look.part = 0;
    w->look.held = 0;
    w->look.wide = 0;
    w->look.typed = 0;
    w->look.volume = -1;
    w->look.shown_key[0] = -1; /* nothing of the one before */
    tales_picture(w, 0, 0, 0);
    tales_beside(w);
    tales_look(w);
    tales_media(w);
}

int tales_watch_row(tales_watch *w, const tg_gui_state *state, tales *t,
                    int k)
{
    tales_watch_end(w);
    if (k < 0 || k >= t->count || t->person[k]->count == 0) {
        return 0;
    }
    w->state = state;
    w->all = t;
    w->person = k;
    w->at = tales_first(t->person[k]);
    w->on = 1;
    tales_begin(w);
    return 1;
}

int tales_watch_alone(tales_watch *w, const tg_gui_state *state,
                      tales_person *p, int at)
{
    tales_watch_end(w);
    if (p == 0 || at < 0 || at >= p->count) {
        tales_person_free(p);
        return 0;
    }
    w->state = state;
    w->alone = p;
    w->at = at;
    w->on = 1;
    tales_begin(w);
    return 1;
}

void tales_watch_end(tales_watch *w)
{
    free(w->rgb);
    free(w->near_rgb[0]);
    free(w->near_rgb[1]);
    dv_story_free(&w->look);
    tales_person_free(w->alone);
    memset(w, 0, sizeof(*w));
}

int tales_go_person(tales_watch *w, int way)
{
    int k = w->person + way;

    if (w->all == 0 || k < 0 || k >= w->all->count) {
        return 0;
    }
    w->person = k;
    w->at = tales_first(w->all->person[k]);
    tales_begin(w);
    return 1;
}

int tales_go(tales_watch *w, int way)
{
    const tales_person *p = tales_whose(w);
    int to = w->at + way;

    if (p == 0) {
        return 0;
    }
    if (to >= 0 && to < p->count) {
        w->at = to;
        tales_begin(w);
        return 1;
    }
    if (tales_go_person(w, way)) {
        return 1;
    }
    if (way < 0) {
        tales_begin(w);
        return 1;
    }
    return 0;
}

/* ---- What is missing ---- */

static void tales_known(void *data, const tg_mtproto_story *story)
{
    tales_person *p = (tales_person *)data;

    if (tales_find(p, story->id) >= 0) {
        (void)tales_put(p, story);
    }
}

/* Some stories of a person by their number, `id` for sure: those with their
   dates alone, too. 0 = answered; what is not in the answer is gone. */
static int tales_ask(tales_person *p, unsigned long id, FILE *stream)
{
    static tg_mtproto_stories_head head;
    unsigned long ids[TALES_EACH];
    tg_mtproto_story_sink sink;
    int count = 0;
    int k;
    int rc;

    ids[count++] = id;
    for (k = 0; k < p->count; ++k) {
        if (p->of[k].id != id && p->of[k].what == TG_MTPROTO_STORY_BARE &&
            count < TALES_EACH) {
            ids[count++] = p->of[k].id;
        }
    }
    sink.data = p;
    sink.person = 0;
    sink.story = tales_known;
    rc = tg_gui_session_stories_of(&p->who, ids, count, &sink, &head, stream);
    for (k = 0; rc == 0 && k < count; ++k) {
        int at = tales_find(p, ids[k]);

        if (at >= 0 && p->of[at].what == TG_MTPROTO_STORY_BARE) {
            p->of[at].what = TG_MTPROTO_STORY_GONE;
        }
    }
    return rc;
}

tales_person *tales_fetch(const tales *t, const tg_mtproto_story_peer *who,
                          const char *name, unsigned long id, int *rc,
                          FILE *stream)
{
    static tg_mtproto_story bare;
    tales_person *p = tales_person_new(who, name);
    int k;

    *rc = 2;
    bare.id = id;
    if (p == 0 || !tales_put(p, &bare)) {
        tales_person_free(p);
        return 0;
    }
    for (k = 0; k < t->count; ++k) {
        const tales_person *one = t->person[k];

        if (one->who.id_hi == who->id_hi && one->who.id_lo == who->id_lo &&
            one->who.constructor == who->constructor) {
            p->read = one->read;
        }
    }
    *rc = tales_ask(p, id, stream);
    if (*rc != 0 || p->of[0].what == TG_MTPROTO_STORY_GONE) {
        tales_person_free(p);
        return 0;
    }
    return p;
}

/* The one after it, so that a click finds it here. */
static int tales_ahead(tales_watch *w, FILE *stream)
{
    tales_person *p = tales_whose(w);
    int at = w->at + 1;
    tale *s;

    if (at >= p->count) {
        if (w->all == 0 || w->person + 1 >= w->all->count) {
            return 0;
        }
        p = w->all->person[w->person + 1];
        at = tales_first(p);
    }
    s = &p->of[at];
    if (s->what == TG_MTPROTO_STORY_BARE && !s->asked) {
        s->asked = 1; /* no answer: when it is its turn */
        if (tales_ask(p, s->id, stream) == 0) {
            s->asked = 0;
            tales_beside(w);
            return 2;
        }
    } else if (s->photo != 0 && s->what == TG_MTPROTO_STORY_PHOTO) {
        tg_gui_session_story_photo(s->photo, 0);
        (void)tg_gui_session_request_photo_jpeg(
            s->photo->id_hi, s->photo->id_lo,
            tg_gui_session_viewer_photo_kind());
    }
    return 0;
}

int tales_watch_step(tales_watch *w, FILE *stream)
{
    tales_person *p = tales_whose(w);
    tale *s = tales_now(w);
    int changed = 0;

    if (s == 0) {
        return 0;
    }
    if (s->what == TG_MTPROTO_STORY_BARE) {
        if (tales_ask(p, s->id, stream) != 0) {
            if (w->refused++ >= 2) {
                w->look.note = TG_STR(MSG_ST_STORY_FAILED);
                w->look.percent = -1;
                w->whole = -1;
                return 1;
            }
            return 0;
        }
        tales_look(w);
        tales_media(w);
        return 2;
    }
    if (w->whole == 0 && s->photo != 0 &&
        (w->film == TALES_FILM_NONE || w->film == TALES_FILM_BAD)) {
        changed = tales_load(w);
        if (w->whole < 0 && !s->asked) { /* the reference may be too old */
            s->asked = 1;
            if (tales_ask(p, s->id, stream) == 0 && s->photo != 0) {
                tg_gui_session_story_photo(s->photo, 1);
                w->whole = 0;
                w->refused = 0;
                w->look.percent = 0;
            }
            tales_look(w);
        }
        if (w->whole < 0 && w->rgb == 0 && w->look.note == 0) {
            w->look.note = TG_STR(MSG_ST_STORY_FAILED);
        }
        return changed;
    }
    return tales_ahead(w, stream);
}

int tales_watch_tick(tales_watch *w, unsigned long clock)
{
    int was = dv_story_part(&w->look);
    unsigned long gone = w->clock == 0UL ? 0UL : clock - w->clock;

    w->clock = clock == 0UL ? 1UL : clock;
    if (w->whole == 0 || w->look.held || w->look.wide ||
        w->look.typed != 0 ||
        (w->film != TALES_FILM_NONE && w->film != TALES_FILM_BAD)) {
        return 0;
    }
    w->ran += gone > 1000UL ? 1000UL : gone; /* the machine was busy */
    if (w->ran >= TALES_PHOTO_MS) {
        w->look.part = 1000;
        return 2;
    }
    w->look.part = (int)(w->ran * 1000UL / TALES_PHOTO_MS);
    return dv_story_part(&w->look) != was;
}

/* ---- What Telegram is told ---- */

void tales_shown(tales_watch *w, unsigned long now)
{
    tales_person *p = tales_whose(w);
    const tale *s = tales_now(w);

    if (s == 0 || w->seen != 0 || w->look.rgb_w == 0 ||
        s->what == TG_MTPROTO_STORY_BARE ||
        s->what == TG_MTPROTO_STORY_OTHER ||
        s->what == TG_MTPROTO_STORY_GONE ||
        (w->film == TALES_FILM_PLAYS ? w->look.rgb != 0 : w->whole != 1)) {
        return; /* the small picture is not the story */
    }
    if (p->kept || s->expires <= now) {
        w->seen = p->own ? TALES_TOLD : TALES_TELL_VIEW;
    } else if (s->id > p->read) {
        p->read = s->id;
        w->seen = TALES_TELL_READ;
    } else {
        w->seen = TALES_TOLD;
    }
}

int tales_tell(tales_watch *w, FILE *stream)
{
    const tales_person *p = tales_whose(w);
    const tale *s = tales_now(w);

    if (s == 0 || (w->seen != TALES_TELL_READ && w->seen != TALES_TELL_VIEW)) {
        return 0;
    }
    if (tg_gui_session_story_seen(&p->who, s->id, w->seen == TALES_TELL_VIEW,
                                  stream) != 2 ||
        ++w->tries >= 3) {
        w->seen = TALES_TOLD;
    }
    return 1;
}

void tales_learn(tales *t, const tales_watch *w)
{
    const tales_person *p = tales_whose(w);
    int k;

    for (k = 0; w->all == 0 && p != 0 && !p->kept && k < t->count; ++k) {
        tales_person *one = t->person[k];

        if (one->who.id_hi == p->who.id_hi && one->who.id_lo == p->who.id_lo &&
            one->who.constructor == p->who.constructor &&
            one->read < p->read) {
            one->read = p->read;
        }
    }
    tales_sort(t);
}

#define TALES_HEART 0x2764UL

int tales_react(tales_watch *w, unsigned long cp, char *why,
                unsigned long why_size, FILE *stream)
{
    const tales_person *p = tales_whose(w);
    tale *s = tales_now(w);
    int rc;

    if (s == 0 || p->own) {
        return 2;
    }
    rc = tg_gui_session_story_react(&p->who, s->id, cp, why, why_size,
                                    stream);
    if (rc == 0) {
        s->sent = cp != 0UL;
        w->look.hearted = s->sent;
    }
    return rc;
}

int tales_heart(tales_watch *w, char *why, unsigned long why_size,
                FILE *stream)
{
    const tale *s = tales_now(w);

    return tales_react(w, s != 0 && s->sent ? 0UL : TALES_HEART, why,
                       why_size, stream);
}

/* ---- Its film ---- */

int tales_film_path(const tale *s, char *out)
{
    unsigned long size = 0UL;
    FILE *f;

    out[0] = '\0';
    if (s->film == 0) {
        return 0;
    }
    /* a name store.c takes for a film's */
    sprintf(out, "photos/tg57%08lx%08lx.mp4", s->film->id_hi & 0xffffffffUL,
            s->film->id_lo & 0xffffffffUL);
    f = fopen(out, "rb");
    if (f == 0) {
        return 0;
    }
    if (fseek(f, 0L, SEEK_END) == 0) {
        size = (unsigned long)ftell(f);
    }
    fclose(f);
    return size == s->film->size_lo && size != 0UL;
}

int tales_film_again(tales_watch *w, FILE *stream)
{
    tale *s = tales_now(w);

    w->film = TALES_FILM_BAD; /* what there is of it is its still */
    if (s != 0 && !s->asked) {
        s->asked = 1;
        if (tales_ask(tales_whose(w), s->id, stream) == 0 && s->film != 0) {
            w->film = TALES_FILM_WANT;
        }
        tales_look(w);
    }
    return w->film == TALES_FILM_WANT;
}
