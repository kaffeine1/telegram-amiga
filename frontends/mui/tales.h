/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The stories: who has some, which ones, and what is known of each. Only
 * what there is takes room; nothing is drawn here.
 */

#ifndef TALES_H
#define TALES_H

#include "dv.h"
#include "tg_mtproto_login.h"

#include <stdio.h>

#define TALES_PEOPLE 60 /* at the most */
#define TALES_EACH 30
#define TALES_AGAIN 600UL /* seconds between two questions */

typedef struct tale {
    unsigned long id;
    unsigned long date;
    unsigned long expires;
    int what; /* TG_MTPROTO_STORY_*; BARE: the rest is not known yet */
    int friends; /* for close friends only */
    int sent;    /* this account reacted */
    unsigned long views; /* who saw it, how many, and how many reacted */
    unsigned long loved;
    unsigned long seconds;
    int asked;   /* by its number, for want of its media: not twice */
    char *caption;               /* as it is drawn, 0 = none */
    tg_mtproto_photo_meta *photo; /* 0 = none */
    tg_mtproto_document_meta *film;
} tale;

typedef struct tales_person {
    tg_mtproto_story_peer who;
    char name[TG_GUI_NAME_MAX];
    int own;
    int kept;  /* those left on their page, not the ones of today */
    unsigned long read; /* all up to this one were seen */
    int count;
    int room;
    tale *of; /* the oldest first, but the newest of those kept */
} tales_person;

typedef struct tales {
    tales_person *person[TALES_PEOPLE];
    int count;
    dv_teller row[TALES_PEOPLE]; /* the same, as they are drawn */
    dv_strip strip;
    char state[TG_MTPROTO_STORIES_STATE]; /* what the server calls it */
    unsigned long asked_at; /* 0 = not yet */
    int more;               /* another page is to come */
    int pages;
} tales;

/* One request, when it is time for one: `now` in seconds. */
#define TALES_NOTHING 0 /* it is not */
#define TALES_SAME 1
#define TALES_NEW 2 /* the row over the chats is another */
int tales_step(tales *t, unsigned long now, FILE *stream);
void tales_free(tales *t);

/* For what an answer holds: begin a person, give them a story. */
tales_person *tales_person_new(const tg_mtproto_story_peer *who,
                               const char *name);
void tales_person_free(tales_person *p);
/* Another one like it, for a watch that ends it. 0 = no memory. */
tales_person *tales_person_copy(const tales_person *p);
/* A new one in its place by number, or what is new about one that is there.
   0 = no memory, or there are too many. */
int tales_put(tales_person *p, const tg_mtproto_story *s);
/* Their stories that are over at `now` go; how many are left. */
int tales_prune(tales_person *p, unsigned long now);
int tales_unseen(const tales_person *p);
/* This account first, then who has something new, else as they came. */
void tales_sort(tales *t);

/* ---- Watching them ---- */

#define TALES_PHOTO_MS 6000UL /* how long a photo stays */

/* A video, from its file on. */
#define TALES_FILM_NONE 0  /* a photo, or not looked at yet */
#define TALES_FILM_WANT 1  /* its file is to be fetched */
#define TALES_FILM_MOVES 2 /* it is on its way */
#define TALES_FILM_HERE 3  /* to be played */
#define TALES_FILM_PLAYS 4
#define TALES_FILM_BAD 5   /* its still picture has to do */

/* What Telegram is told of a story that was on the screen. */
#define TALES_TELL_READ 1 /* seen, and those before it */
#define TALES_TELL_VIEW 2 /* seen: one that is not among those of today */
#define TALES_TOLD 3      /* nothing, or not any more */

typedef struct tales_watch {
    const tg_gui_state *state; /* for the words of a day */
    tales *all;          /* whose are watched one after the other, or 0 */
    int person;          /* which of them */
    tales_person *alone; /* without `all`: this one's, given back in the end */
    int at;              /* which story */
    int on;
    unsigned char *rgb;
    int whole;   /* the larger picture is here, or is not to be had */
    int seen;    /* it was on the screen: TALES_TELL_..., or TALES_TOLD */
    int tries;   /* to tell it */
    int refused; /* copies that could not be read */
    int film;    /* TALES_FILM_... */
    unsigned long ran; /* milliseconds a photo has been there */
    unsigned long clock; /* and when that was counted */
    unsigned char *near_rgb[2];
    unsigned long near_id[2]; /* the photos of those beside */
    dv_story look;
} tales_watch;

/* From the first one not seen yet of person k. 0 = there is none. */
int tales_watch_row(tales_watch *w, const tg_gui_state *state, tales *t,
                    int k);
/* One person's alone, from story `at`; `p` is the watch's from here on. */
int tales_watch_alone(tales_watch *w, const tg_gui_state *state,
                      tales_person *p, int at);
/* Someone's story `id`, asked for by its number, for tales_watch_alone;
   `t`: what is known of who was seen. 0 = there is none, and *rc says why:
   0 = it is gone, else there was no answer. */
tales_person *tales_fetch(const tales *t, const tg_mtproto_story_peer *who,
                          const char *name, unsigned long id, int *rc,
                          FILE *stream);
void tales_watch_end(tales_watch *w);
tales_person *tales_whose(const tales_watch *w);
tale *tales_now(const tales_watch *w);
/* The story after (1) or before (-1) it, or the next person's: 0 = there is
   no more. Before the first one is that one again. */
int tales_go(tales_watch *w, int way);
int tales_go_person(tales_watch *w, int way);
/* What is missing of it: one request at the most. 1 = its frame shows
   something else, 2 = so does what is round it. */
int tales_watch_step(tales_watch *w, FILE *stream);
/* It is on the screen now, all of it: what there is to tell of that, sent
   by tales_tell when there is time. Never for one that was only fetched. */
void tales_shown(tales_watch *w, unsigned long now);
/* 1 = it asked something. */
int tales_tell(tales_watch *w, FILE *stream);
/* What was seen in `w`, for the rings of the row: before it ends. */
void tales_learn(tales *t, const tales_watch *w);
/* A heart sent, or taken away: 0 = done, 1 = refused (why), 2 = no answer. */
int tales_heart(tales_watch *w, char *why, unsigned long why_size,
                FILE *stream);
/* The same with any emoji, by its codepoint, 0 = taken away. */
int tales_react(tales_watch *w, unsigned long cp, char *why,
                unsigned long why_size, FILE *stream);
/* A photo's time goes on, unless it is held: 1 = its bar has moved, 2 = it
   is over. */
int tales_watch_tick(tales_watch *w, unsigned long clock);
/* "5 minutes ago", or the day and the time. */
void tales_when(char *out, unsigned long size, const tg_gui_state *state,
                const tale *s);
/* The file its film is kept in; 1 = all of it is there. */
int tales_film_path(const tale *s, char *out);
/* The request for its film failed: 1 = once more, with a new reference. */
int tales_film_again(tales_watch *w, FILE *stream);

#endif
