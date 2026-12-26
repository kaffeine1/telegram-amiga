/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The photo on the whole screen: see viewer.h.
 */

#include "viewer.h"

#include "dv_pictures.h"
#include "tg_gui_session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VIEWER_EDGE 2560UL /* the most Telegram keeps of a photo */
#define VIEWER_FILM 848UL
#define VIEWER_TRIES 3

int viewer_takes(const tg_gui_message *m)
{
    return m->has_photo && !m->has_document && !m->photo_is_link &&
           m->id != 0UL && (m->photo_id_hi != 0UL || m->photo_id_lo != 0UL);
}

int viewer_film(const tg_gui_message *m)
{
    return m->has_photo && m->has_document && m->playable == 1 &&
           m->resend_kind != 2 && !m->photo_is_link && m->id != 0UL;
}

static int viewer_shows(const tg_gui_message *m)
{
    return viewer_takes(m) || viewer_film(m);
}

static int viewer_find(const viewer *v, const tg_gui_state *state)
{
    int i;

    for (i = 0; i < state->message_count; ++i) {
        if (state->messages[i].id == v->id &&
            viewer_shows(&state->messages[i])) {
            return i;
        }
    }
    return -1;
}

int viewer_beside(const viewer *v, const tg_gui_state *state, int way)
{
    int i;

    if (v->gallery != 0) {
        return portraits_beside(v->gallery, way);
    }
    i = viewer_find(v, state);
    if (i < 0 || state->messages[i].ttl != 0UL) {
        return -1;
    }
    for (i += way; i >= 0 && i < state->message_count; i += way) {
        if (viewer_shows(&state->messages[i]) &&
            state->messages[i].ttl == 0UL) {
            return i;
        }
    }
    return -1;
}

/* Another picture takes the place of the one shown, turned as that was. */
static void viewer_picture(viewer *v, unsigned char *rgb, int w, int h)
{
    int k;

    for (k = 0; k < v->turn && rgb != 0; ++k) {
        unsigned char *other = dv_picture_quarter(rgb, w, h);
        int was = w;

        if (other == 0) {
            v->turn = k;
            break;
        }
        free(rgb);
        rgb = other;
        w = h;
        h = was;
    }
    free(v->rgb);
    v->rgb = rgb;
    v->look.rgb = rgb;
    v->look.rgb_w = w;
    v->look.rgb_h = h;
    ++v->look.serial;
}

/* How large it is shown. A video's picture is a small one: it stands for
   the film, about as large as those are. */
static void viewer_size(viewer *v, unsigned long w, unsigned long h)
{
    unsigned long most = w > h ? w : h;
    unsigned long edge = v->look.film ? VIEWER_FILM : VIEWER_EDGE;

    if (most > edge || (v->look.film && most > 0UL)) {
        w = (w * edge + most / 2UL) / most;
        h = (h * edge + most / 2UL) / most;
    }
    v->look.natural_w = (int)(v->turn % 2 ? h : w);
    v->look.natural_h = (int)(v->turn % 2 ? w : h);
}

int viewer_turn(viewer *v)
{
    unsigned char *rgb;
    int w = v->look.rgb_w;
    int h = v->look.rgb_h;
    int turn = v->turn;

    if (v->rgb == 0 || v->look.film ||
        (rgb = dv_picture_quarter(v->rgb, w, h)) == 0) {
        return 0;
    }
    v->turn = 0; /* it is turned already */
    viewer_picture(v, rgb, h, w);
    v->turn = (turn + 1) % 4;
    w = v->look.natural_w;
    v->look.natural_w = v->look.natural_h;
    v->look.natural_h = w;
    v->look.zoom = 0;
    v->look.pan_x = 0;
    v->look.pan_y = 0;
    return 1;
}

static unsigned long viewer_wanted; /* the edge chosen, 0 = none was */

unsigned long viewer_edge(long edge)
{
    if (edge >= 0L) {
        viewer_wanted = (unsigned long)edge;
    }
    return viewer_wanted;
}

/* Which of the sizes a photo comes in is shown: the largest that is not over
   the one chosen, or the smallest. Without a choice, the usual one. */
static int viewer_pick(const tg_gui_photo_choice *copy, int count)
{
    int usual = tg_gui_session_viewer_photo_kind();
    int at = 0;
    int k;

    for (k = 0; k < count; ++k) {
        if (viewer_wanted == 0UL ? copy[k].kind == usual
                                 : copy[k].box <= viewer_wanted) {
            at = k;
        }
    }
    return at;
}

static int viewer_kind(unsigned long hi, unsigned long lo)
{
    tg_gui_photo_choice copy[DV_VIEW_SIZES];
    int count = tg_gui_session_photo_copies(hi, lo, copy, DV_VIEW_SIZES);

    return viewer_wanted == 0UL || count == 0
               ? tg_gui_session_viewer_photo_kind()
               : copy[viewer_pick(copy, count)].kind;
}

/* The sizes this photo comes in, and the one it is shown at. */
static void viewer_copies(viewer *v)
{
    dv_view *l = &v->look;

    /* what is seen once has one file, which goes when it was seen */
    l->sizes = l->film || l->once
                   ? 0
                   : tg_gui_session_photo_copies(v->photo_hi, v->photo_lo,
                                                 v->copy, DV_VIEW_SIZES);
    l->size_at = viewer_pick(v->copy, l->sizes);
    v->kind = l->film || l->once ? tg_gui_session_viewer_photo_kind()
                                 : viewer_kind(v->photo_hi, v->photo_lo);
    if (l->sizes > 0) {
        viewer_size(v, v->copy[l->size_at].w, v->copy[l->size_at].h);
    }
}

/* The larger copy, asked for until it is here. 1 = it came. */
static int viewer_load(viewer *v)
{
    int kind = v->kind;
    int have = tg_gui_session_request_photo_jpeg(v->photo_hi, v->photo_lo,
                                                 kind);
    unsigned long done = 0UL;
    unsigned long total = 0UL;
    unsigned char *rgb;
    char path[64];
    int percent;
    int w = 0;
    int h = 0;

    if (have == 2 &&
        tg_gui_session_photo_cache_path(path, sizeof(path), v->photo_hi,
                                        v->photo_lo, kind) == 0) {
        rgb = dv_picture_whole(path, &w, &h);
        if (rgb != 0) {
            viewer_picture(v, rgb, w, h);
            viewer_size(v, (unsigned long)w, (unsigned long)h);
        } else if (++v->refused < VIEWER_TRIES) {
            /* another of its sizes may do */
            tg_gui_session_photo_decode_failed_variant(v->photo_hi,
                                                       v->photo_lo, kind);
            return 0;
        }
        have = 0;
    }
    if (have == 0) {
        v->whole = 1;
        v->look.percent = -1;
        return 1;
    }
    (void)tg_gui_session_photo_fetch_progress(v->photo_hi, v->photo_lo, kind,
                                              &done, &total);
    percent = total == 0UL ? 0
              : done >= total ? 100
                              : (int)(done / (total / 100UL + 1UL));
    if (percent != v->look.percent) {
        v->look.percent = percent;
        return 1;
    }
    return 0;
}

/* The rest of its album, and whether there are others beside it. */
static int viewer_round(viewer *v, const tg_gui_state *state, int mi)
{
    const tg_gui_message *m = &state->messages[mi];
    dv_view *l = &v->look;
    int part[DV_VIEW_PARTS];
    int parts = 0;
    int at = 0;
    int prev = viewer_beside(v, state, -1) >= 0;
    int next = viewer_beside(v, state, 1) >= 0;
    int first = mi;
    int i;

    memset(part, 0, sizeof(part));
    if (m->album_hi != 0UL || m->album_lo != 0UL) {
        while (first > 0 &&
               state->messages[first - 1].album_hi == m->album_hi &&
               state->messages[first - 1].album_lo == m->album_lo) {
            --first;
        }
        for (i = first; i < state->message_count && parts < DV_VIEW_PARTS &&
                        state->messages[i].album_hi == m->album_hi &&
                        state->messages[i].album_lo == m->album_lo;
             ++i) {
            if (viewer_shows(&state->messages[i])) {
                at = i == mi ? parts : at;
                part[parts++] = i;
            }
        }
    }
    if (l->prev == prev && l->next == next && l->parts == parts &&
        l->part_at == at && memcmp(l->part, part, sizeof(part)) == 0) {
        return 0;
    }
    l->prev = prev;
    l->next = next;
    l->parts = parts;
    l->part_at = at;
    memcpy(l->part, part, sizeof(part));
    return 1;
}

static void viewer_words(viewer *v, const tg_gui_state *state, int mi)
{
    char *text = v->look.caption;
    int i;

    tg_gui_message_words(&state->messages[mi], text,
                         sizeof(v->look.caption));
    for (i = 0; text[0] == '\0' && i < v->look.parts; ++i) {
        /* an album's words are under all of its photos */
        tg_gui_message_words(&state->messages[v->look.part[i]], text,
                             sizeof(v->look.caption));
    }
    text[dv_shown_len(text)] = '\0';
}

void viewer_who(const tg_gui_state *state, int mi, const char *own,
                char *name, unsigned long name_size, char *when)
{
    const tg_gui_message *m = &state->messages[mi];
    char day[TG_GUI_NAME_MAX];

    sprintf(name, "%.*s", (int)name_size - 1,
            m->is_own && !m->is_post && own[0] != '\0' ? own
            : (!m->is_own || m->is_post) && m->sender[0] != '\0' ? m->sender
                                                 : state->title);
    day[0] = '\0';
    if (m->day != 0UL) {
        tg_gui_day_label(state, m->day, day, sizeof(day));
    }
    sprintf(when, "%.40s%s%.5s", day, day[0] != '\0' ? ", " : "", m->clock);
}

/* What stands for it until the larger copy is here. */
static void viewer_meanwhile(viewer *v)
{
    unsigned char *rgb;
    char path[64];
    int w = 0;
    int h = 0;

    if (v->rgb != 0 ||
        tg_gui_session_photo_cache_path(path, sizeof(path), v->photo_hi,
                                        v->photo_lo,
                                        TG_GUI_PHOTO_KIND_INLINE) != 0) {
        return;
    }
    rgb = dv_picture_whole(path, &w, &h);
    if (rgb == 0 && /* the few dots that came with the message */
        tg_gui_session_photo_thumb_cache_path(path, sizeof(path), v->photo_hi,
                                              v->photo_lo) == 0) {
        rgb = dv_picture_whole(path, &w, &h);
    }
    viewer_picture(v, rgb, w, h);
    if (rgb != 0 && (v->look.natural_w == 0 || v->look.natural_h == 0)) {
        viewer_size(v, (unsigned long)w, (unsigned long)h);
    }
}

static void viewer_fresh(viewer *v, unsigned long hi, unsigned long lo)
{
    v->photo_hi = hi;
    v->photo_lo = lo;
    v->whole = 0;
    v->refused = 0;
    v->saving = 0;
    v->turn = 0;
    v->look.zoom = 0;
    v->look.pan_x = 0;
    v->look.pan_y = 0;
    v->look.rough = 0;
    v->look.percent = 0;
    v->look.film_percent = -1;
}

/* Picture k of the gallery, and those beside it told to the session: what
   it may be asked for is what it was told of last. */
static void viewer_portrait(viewer *v, const tg_gui_state *state, int k)
{
    portraits *p = v->gallery;
    const tg_mtproto_photo_meta *photo;
    int way;

    if (k < 0 || k >= p->count) {
        return;
    }
    p->at = k;
    for (way = 1; way >= -1; --way) {
        if (portraits_beside(p, way) >= 0) {
            tg_gui_session_story_photo(&p->of[k + way].photo, 0);
        }
    }
    photo = &p->of[k].photo;
    v->id = 0UL;
    viewer_fresh(v, photo->id_hi, photo->id_lo);
    v->look.film = 0;
    v->look.once = 0;
    v->look.mine = 0;
    v->look.parts = 0;
    viewer_size(v, photo->has_large ? photo->large_width : photo->width,
                photo->has_large ? photo->large_height : photo->height);
    viewer_copies(v);
    portraits_look(p, state, &v->look);
    viewer_picture(v, 0, 0, 0);
    (void)viewer_load(v);
    viewer_meanwhile(v);
}

void viewer_set(viewer *v, const tg_gui_state *state, int mi, const char *own)
{
    const tg_gui_message *m = &state->messages[mi];

    if (v->gallery != 0) {
        viewer_portrait(v, state, mi);
        return;
    }
    v->id = m->id;
    viewer_fresh(v, m->photo_id_hi, m->photo_id_lo);
    v->look.film = viewer_film(m);
    v->look.once = m->ttl != 0UL;
    viewer_size(v, m->photo_width, m->photo_height);
    viewer_copies(v);
    viewer_who(state, mi, own, v->look.name, sizeof(v->look.name),
               v->look.when);
    (void)viewer_round(v, state, mi);
    viewer_words(v, state, mi);
    viewer_picture(v, 0, 0, 0);
    (void)viewer_load(v);
    viewer_meanwhile(v);
}

int viewer_step(viewer *v, const tg_gui_state *state)
{
    int mi = v->gallery != 0 ? v->gallery->at : viewer_find(v, state);
    int changed = 0;
    int way;

    if (mi < 0) {
        return -1;
    }
    if (v->gallery == 0) {
        changed = viewer_round(v, state, mi);
    } else if (v->whole && !v->gallery->ended &&
               mi + 3 > v->gallery->count) {
        changed = portraits_read(v->gallery) > 0; /* the older ones */
        portraits_look(v->gallery, state, &v->look);
        if (portraits_beside(v->gallery, 1) >= 0) {
            tg_gui_session_story_photo(&v->gallery->of[mi + 1].photo, 0);
        }
    }
    if (!v->whole) {
        return viewer_load(v) || changed;
    }
    for (way = -1; way <= 1 && dv_pictures_loads();
         way += 2) { /* the next click finds it here */
        int i = viewer_beside(v, state, way);

        if (i >= 0 && v->gallery != 0) {
            const tg_mtproto_photo_meta *one = &v->gallery->of[i].photo;

            (void)tg_gui_session_request_photo_jpeg(
                one->id_hi, one->id_lo, viewer_kind(one->id_hi, one->id_lo));
        } else if (i >= 0) {
            (void)tg_gui_session_request_photo_jpeg(
                state->messages[i].photo_id_hi,
                state->messages[i].photo_id_lo,
                viewer_film(&state->messages[i])
                    ? tg_gui_session_viewer_photo_kind()
                    : viewer_kind(state->messages[i].photo_id_hi,
                                  state->messages[i].photo_id_lo));
        }
    }
    return changed;
}

int viewer_size_set(viewer *v, int k)
{
    dv_view *l = &v->look;

    if (k < 0 || k >= l->sizes) {
        return 0;
    }
    viewer_wanted = v->copy[k].box;
    if (k == l->size_at && v->kind == v->copy[k].kind) {
        return 0;
    }
    viewer_copies(v); /* the picture there stays until the other is here */
    v->whole = 0;
    v->refused = 0;
    l->zoom = 0;
    l->pan_x = 0;
    l->pan_y = 0;
    l->percent = 0;
    (void)viewer_load(v);
    return 1;
}

void viewer_size_told(const viewer *v, int k, char *out)
{
    const tg_gui_photo_choice *one = &v->copy[k];

    out[0] = '\0';
    if (k >= 0 && k < v->look.sizes) {
        sprintf(out, "%lu x %lu, ", one->w, one->h);
        dv_send_size(out + strlen(out), one->bytes);
    }
}

int viewer_file(const viewer *v, char *path, unsigned long size)
{
    /* the size that is looked at; without the viewer, the usual one */
    int kind = v->kind != 0 ? v->kind
                            : tg_gui_session_save_photo_kind(v->photo_hi,
                                                             v->photo_lo);
    int have = tg_gui_session_request_photo_jpeg(v->photo_hi, v->photo_lo,
                                                 kind);

    if (have != 2) {
        return have == 1 ? 0 : -1;
    }
    return tg_gui_session_photo_cache_path(path, size, v->photo_hi,
                                           v->photo_lo, kind) == 0
               ? 1
               : -1;
}

void viewer_free(viewer *v)
{
    free(v->rgb);
    free(v->look.shown);
    portraits_free(v->gallery);
    memset(v, 0, sizeof(*v));
}
