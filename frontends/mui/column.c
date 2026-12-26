/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the third column says of the open chat (column.h).
 */

#include "column.h"

#include "person.h"
#include "tales.h"
#include "tg_business.h"
#include "tg_gui_driver.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* The list's own rows, while a search of the session has the place. */
static tg_gui_chat column_list[TG_GUI_MAX_CHATS];
static int column_list_count;
static int column_list_selected;

static int column_search_mine; /* the session's search is the column's */

/* The kinds in Telegram Desktop's order; it has the pinned messages over
   the chat, where this window has nothing yet: first here. */
static const struct {
    int kind;
    int icon;
} column_kinds[8] = {{7, DV_ICON_PIN},   {1, DV_ICON_PHOTO},
                     {2, DV_ICON_VIDEO}, {3, DV_ICON_FILE},
                     {6, DV_ICON_MUSIC}, {4, DV_ICON_LINK},
                     {5, DV_ICON_MIC},   {8, DV_ICON_GIF}};

static const char *column_kind_name(int kind)
{
    switch (kind) {
    case 1: return TG_STR(MSG_W_KIND_PHOTOS);
    case 2: return TG_STR(MSG_W_KIND_VIDEOS);
    case 3: return TG_STR(MSG_W_KIND_FILES);
    case 4: return TG_STR(MSG_W_KIND_LINKS);
    case 5: return TG_STR(MSG_W_KIND_VOICE);
    case 6: return TG_STR(MSG_W_KIND_MUSIC);
    case 7: return TG_STR(MSG_W_MENU_PINNED_LIST);
    default: return TG_STR(MSG_W_KIND_GIFS);
    }
}

void column_plain(char *out, unsigned long size, const char *text)
{
    unsigned long n = (unsigned long)strlen(text);

    while (n > 0UL && (text[n - 1UL] == '.' || text[n - 1UL] == '\n')) {
        --n;
    }
    n = n >= size ? size - 1UL : n;
    memcpy(out, text, n);
    out[n] = '\0';
}

void column_forget(column *c, unsigned long peer)
{
    tales_person_free(c->kept);
    gifts_forget(&c->shown);
    memset(c, 0, sizeof(*c));
    c->peer = peer;
}

void column_search_taken(column *c)
{
    (void)c;
    column_search_mine = 0;
}

/* ---- Reading ---- */

char column_comma = ',';

void column_grouped(char *text, unsigned long size)
{
    unsigned long len = (unsigned long)strlen(text);
    char *p = text;

    while (*p != '\0') {
        unsigned long n = (unsigned long)strspn(p, "0123456789");

        for (; n > 3UL && len + 1UL < size; ++len) {
            unsigned long first = n % 3UL == 0UL ? 3UL : n % 3UL;

            p += first;
            memmove(p + 1, p, strlen(p) + 1U);
            *p++ = column_comma;
            n -= first;
        }
        p += n > 0UL ? n : 1UL;
    }
}

static void column_status(column *c)
{
    const tg_gui_page *p = &c->page;
    char many[TG_GUI_NAME_MAX];
    int channel = p->kind == TG_GUI_PAGE_CHANNEL;

    c->status[0] = '\0';
    if (!p->members_known) {
        return;
    }
    if (p->members == 1UL) {
        sprintf(many, "%.40s",
                channel ? TG_STR(MSG_M_SUBSCRIBER_ONE)
                        : TG_STR(MSG_M_MEMBER_ONE));
    } else {
        tg_locale_format(many, sizeof(many),
                         channel ? TG_STR(MSG_M_SUBSCRIBERS)
                                 : TG_STR(MSG_M_MEMBERS),
                         p->members);
    }
    if (p->online > 1UL && !channel) {
        tg_locale_format(c->status, sizeof(c->status), TG_STR(MSG_M_ONLINE),
                         many, p->online);
    } else {
        strcpy(c->status, many);
    }
    column_grouped(c->status, sizeof(c->status));
}

void column_named(column_peer *p, const char *name, int k)
{
    static tg_gui_chat row;

    memset(p, 0, sizeof(*p));
    tg_gui_chat_set_search_result(&row, name, k);
    strcpy(p->name, row.name);
    strcpy(p->initials, row.initials);
    p->color = tg_gui_driver_color_for(row.name); /* the list's */
}

static void column_rank(column_peer *p)
{
    char word[32];

    column_plain(word, sizeof(word), TG_STR(MSG_S_ROLE_OWNER));
    p->rank = strcmp(p->role, word) == 0 ? 1 : 0;
    column_plain(word, sizeof(word), TG_STR(MSG_S_ROLE_ADMIN));
    p->rank = strcmp(p->role, word) == 0 ? 2 : p->rank;
}

void column_tagged(column_peer *p)
{
    column_rank(p);
    if (tg_gui_session_member_tag(p->id_hi, p->id_lo, p->tag,
                                  sizeof(p->tag)) >= 0 &&
        (p->rank != 0 || p->role[0] == '\0')) {
        strcpy(p->role, p->tag); /* "restricted" says more than a tag */
    }
}

int column_self(column_peer *p)
{
    const char *role = "";
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    const char *name = tg_gui_session_members_self(&role, &hi, &lo);

    if (name == 0) {
        return 0;
    }
    column_named(p, name, 0);
    column_plain(p->role, sizeof(p->role), role);
    p->id_hi = hi;
    p->id_lo = lo;
    column_tagged(p);
    p->online = 1; /* it is here */
    sprintf(p->seen, "%.40s", TG_STR(MSG_G_SEEN_ONLINE));
    return 1;
}

/* The people or groups the session just found, after the first `base` ones
   there are; members from number `from` of them all. How many are new. */
static int column_people(column *c, int n, int members, int base,
                         unsigned long from)
{
    int k;

    c->people_count = base;
    c->members_kept = members;
    if (base == 0) {
        c->has_me = members && n >= 0 && column_self(&c->me);
    }
    for (k = 0; k < n && c->people_count < COLUMN_PEOPLE; ++k) {
        column_peer *p = &c->people[c->people_count];
        int i = 0;

        column_named(p, tg_gui_session_search_name(k), k);
        (void)tg_gui_session_search_peer(k, &p->id_hi, &p->id_lo);
        while (i < base && (c->people[i].id_hi != p->id_hi ||
                            c->people[i].id_lo != p->id_lo)) {
            ++i;
        }
        if (i < base) {
            continue; /* somebody came in, and moved them all */
        }
        ++c->people_count;
        if (members) {
            column_plain(p->role, sizeof(p->role),
                         tg_gui_session_search_role(k));
            column_tagged(p);
            p->online = tg_gui_session_seen(p->id_hi, p->id_lo, p->seen,
                                            sizeof(p->seen), &p->order);
        }
        p->at = k;
        p->from = from;
    }
    for (k = base + 1; members && k < c->people_count; ++k) {
        column_peer one = c->people[k];
        int to = k;

        while (to > base && c->people[to - 1].order < one.order) {
            c->people[to] = c->people[to - 1];
            --to;
        }
        c->people[to] = one;
    }
    return c->people_count - base;
}

/* The chats the saved messages came from. */
static void column_origins(column *c)
{
    char why[48];
    int n = tg_gui_session_saved_origins_read(why, sizeof(why), stdout);
    int k;

    c->has_origins = n < 0 ? -1 : 1;
    c->people_count = n < 0 ? 0 : n;
    for (k = 0; k < c->people_count; ++k) {
        column_peer *p = &c->people[k];

        column_named(p, tg_gui_session_saved_origin_name(k), k);
        (void)tg_gui_session_saved_origin_peer(k, &p->id_hi, &p->id_lo);
    }
}

/* What people[] are, for a list of their own or the page. */
#define COLUMN_RUN_COMMON 0
#define COLUMN_RUN_MEMBERS 1
#define COLUMN_RUN_SIMILAR 2
static int column_run_people(const column *c, int what, unsigned long *from)
{
    char why[48];

    if (what == COLUMN_RUN_SIMILAR) {
        return tg_gui_session_similar_run(c->peer, stdout);
    }
    return what == COLUMN_RUN_MEMBERS
               ? tg_gui_session_members_page(
                     c->peer,
                     c->words[0] != '\0' ? TG_MTPROTO_MEMBERS_SEARCH
                                         : TG_MTPROTO_MEMBERS_RECENT,
                     c->words, from, why, sizeof(why), stdout)
               : tg_gui_session_common_run(c->peer, why, sizeof(why),
                                           stdout);
}

/* The members from the first one, or the ones after those there are. 1 =
   some came. */
static int column_members(column *c, int more)
{
    unsigned long from = more ? c->members_next : 0UL;
    unsigned long next = from;
    int n = column_run_people(c, COLUMN_RUN_MEMBERS, &next);
    int came;

    if (more && n < 0) {
        c->near = 0; /* at another scroll */
        return 0;
    }
    c->has_members = n < 0 ? -1 : 1;
    came = column_people(c, n, 1, more ? c->people_count : 0, from);
    c->members_next = next;
    c->members_end = n < 0 || next == from || (more && came == 0) ||
                     next > tg_gui_session_contacts_total() ||
                     c->people_count >= COLUMN_PEOPLE;
    return n >= 0;
}

static void column_story(void *data, const tg_mtproto_story *story)
{
    if (story->what != TG_MTPROTO_STORY_GONE &&
        story->what != TG_MTPROTO_STORY_LIVE) {
        (void)tales_put((tales_person *)data, story);
    }
}

/* The stories they left on their page, the newest ones. */
static void column_stories(column *c, const tg_gui_state *state)
{
    static tg_mtproto_stories_head head;
    tg_mtproto_story_peer who;
    tg_mtproto_story_sink sink;
    char name[TG_GUI_NAME_MAX];

    c->has_stories = -1;
    memset(&who, 0, sizeof(who));
    who.constructor = c->page.kind == TG_GUI_PAGE_PERSON
                          ? TG_MTPROTO_PEER_USER_CONSTRUCTOR
                          : TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR;
    who.id_hi = state->open_chat.peer_id_hi;
    who.id_lo = state->open_chat.peer_id_lo;
    if (!tg_gui_session_story_known(&who, name, sizeof(name))) {
        return;
    }
    c->kept = tales_person_new(&who, name);
    if (c->kept == 0) {
        return;
    }
    c->kept->kept = 1;
    sink.data = c->kept;
    sink.person = 0;
    sink.story = column_story;
    if (tg_gui_session_stories_kept(&who, 0UL, (unsigned long)TALES_EACH,
                                    &sink, &head, stdout) == 0 &&
        c->kept->count > 0) {
        c->has_stories = 1;
        c->stories = head.total > (unsigned long)c->kept->count
                         ? head.total
                         : (unsigned long)c->kept->count;
    }
}

void column_stories_shots(column *c)
{
    int k;

    c->hit_count = 0; /* the messages' own went */
    c->more = 0;
    for (k = 0; c->kept != 0 && k < c->kept->count && k < TG_GUI_MAX_CHATS;
         ++k) {
        const tale *s = &c->kept->of[k];
        dv_info_shot *shot = &c->shots[k];

        memset(shot, 0, sizeof(*shot));
        shot->id = COLUMN_DO_HIT + k;
        if (s->photo != 0) {
            tg_gui_session_story_photo(s->photo, 0);
            shot->id_hi = s->photo->id_hi;
            shot->id_lo = s->photo->id_lo;
            shot->w = (int)s->photo->width;
            shot->h = (int)s->photo->height;
        }
        if (s->what == TG_MTPROTO_STORY_VIDEO && s->seconds < 6000UL) {
            sprintf(shot->label, "%lu:%02lu", s->seconds / 60UL,
                    s->seconds % 60UL);
        }
    }
}

void column_own(column *c)
{
    const tg_business *b = tg_gui_session_business();
    tg_gui_page *p = &c->page;

    memset(p, 0, sizeof(*p));
    if (b->hours.there) {
        p->hours = b->hours.count;
        p->open_now = b->hours.open_now;
        memcpy(p->open, b->hours.open, sizeof(p->open));
        strcpy(p->zone, b->hours.zone);
    }
    if (b->place.there) {
        tg_gui_driver_text_from_utf8(p->place, sizeof(p->place),
                                     b->place.address);
        p->point = b->place.point;
        p->lat = b->place.lat;
        p->lon = b->place.lon;
    }
}

int column_step(column *c, tg_gui_state *state, int shown)
{
    int self = c->peer == TG_GUI_SAVED_PEER_INDEX;

    if (c->peer == 0UL || !tg_gui_session_is_open()) {
        return 0;
    }
    if (self && shown && !c->has_own) {
        c->has_own = 1;
        if (tg_gui_session_business_read(stdout) == 0) {
            column_own(c);
        }
        return 1;
    }
    if (c->page.hours > 0 && !c->has_zones && shown) {
        c->has_zones = 1; /* how long it is until a shop opens */
        (void)tg_gui_session_zones(stdout);
        return 1;
    }
    if (c->has_page == 0 && !self &&
        (shown || c->wanted ||
         state->bot_menu || /* its button is by the text field */
         tg_gui_session_chat_kind(c->peer) != 0)) {
        if (tg_gui_session_page(c->peer, &c->page, stdout) != 0) {
            c->has_page = -1;
            return 0;
        }
        c->has_page = 1;
        column_status(c);
        sprintf(c->link, "%s%.40s",
                c->page.kind == TG_GUI_PAGE_PERSON ? "@" : "t.me/",
                c->page.username);
        if (c->status[0] != '\0' && (state->subtitle[0] == '\0' ||
                                     c->page.kind != TG_GUI_PAGE_PERSON)) {
            sprintf(state->subtitle, "%.47s", c->status);
        }
        return 1;
    }
    if (c->has_mute == 0 && !self && /* or a button under the chat says it */
        (shown || (state->channel & TG_GUI_CHANNEL_BROADCAST) != 0)) {
        c->has_mute = 1;
        c->muted = tg_gui_session_chat_muted(c->peer, stdout) == 1;
        return 1;
    }
    if (c->senders == 0 && c->has_page > 0 &&
        c->page.kind == TG_GUI_PAGE_GROUP &&
        (state->channel & TG_GUI_CHANNEL_LEFT) == 0) {
        c->senders = tg_gui_session_senders(c->peer, stdout);
        c->senders = c->senders > 1 ? c->senders : -1;
        return 1;
    }
    if (!shown) {
        return 0;
    }
    if (c->has_counts == 0) {
        c->has_counts =
            tg_gui_session_kind_counts(c->peer, c->counts, stdout) == 0 ? 1
                                                                        : -1;
        return c->has_counts > 0;
    }
    if (self && c->has_origins == 0) {
        column_origins(c);
        return c->people_count > 0;
    }
    if (c->has_stories == 0 && c->has_page > 0 && c->page.stories &&
        state->open_chat_valid && state->open_chat.index == c->peer) {
        column_stories(c, state);
        return c->has_stories > 0;
    }
    if (c->has_gifts == 0 && c->has_page > 0 && c->page.gifts_may) {
        c->has_gifts =
            gifts_read(&c->shown, c->peer, stdout) == 0 ? 1 : -1;
        return c->shown.total > 0UL;
    }
    /* The session keeps one list of people: not while the search's results
       wait for a click. */
    if (c->has_members == 0 && c->has_page > 0 && c->page.members_listed &&
        c->page.kind == TG_GUI_PAGE_GROUP && c->view != COLUMN_COMMON &&
        !state->in_search) {
        return column_members(c, 0);
    }
    if (c->near && c->has_members > 0 && c->members_kept &&
        !c->members_end && !state->in_search &&
        (c->view == COLUMN_PAGE || c->view == COLUMN_MEMBERS)) {
        return column_members(c, 1);
    }
    if (c->has_similar == 0 && c->has_page > 0 &&
        (state->bot_menu || c->page.kind == TG_GUI_PAGE_CHANNEL) &&
        c->view == COLUMN_PAGE && !state->in_search) {
        c->similar = column_run_people(c, COLUMN_RUN_SIMILAR, 0);
        c->has_similar = c->similar < 0 ? -1 : 1;
        return c->similar > 0;
    }
    return 0;
}

/* ---- The lists of messages ---- */

/* The session writes a search's hits where the list of chats is. */
static void column_list_keep(const tg_gui_state *state)
{
    memcpy(column_list, state->chats, sizeof(column_list));
    column_list_count = state->chat_count;
    column_list_selected = state->selected_chat;
}

/* The picture of hit k, and how long its video is: "[Video 0:08 ...". The
   size is known when the hit has just come; it is kept after that. */
static void column_shot(dv_info_shot *shot, const tg_gui_chat *hit, int k)
{
    unsigned long w = 0UL;
    unsigned long h = 0UL;
    const char *at = hit->preview;
    int n;

    if (shot->id != COLUMN_DO_HIT + k || shot->id_hi != hit->lead_hi ||
        shot->id_lo != hit->lead_lo) {
        memset(shot, 0, sizeof(*shot));
        shot->id = COLUMN_DO_HIT + k;
        shot->id_hi = hit->lead_hi;
        shot->id_lo = hit->lead_lo;
    }
    if ((hit->lead_hi != 0UL || hit->lead_lo != 0UL) &&
        tg_gui_session_photo_size(hit->lead_hi, hit->lead_lo, &w, &h)) {
        shot->w = (int)w;
        shot->h = (int)h;
    }
    shot->label[0] = '\0';
    at = *at == '[' ? strchr(at, ' ') : 0;
    n = at != 0 ? (int)strspn(at + 1, "0123456789:") : 0;
    if (n > 3 && n < (int)sizeof(shot->label) &&
        memchr(at + 1, ':', (size_t)n) != 0) {
        memcpy(shot->label, at + 1, (size_t)n);
        shot->label[n] = '\0';
    }
}

static void column_list_back(column *c, tg_gui_state *state)
{
    int k;
    int n = state->chat_count;

    n = n < 0 ? 0 : n > TG_GUI_MAX_CHATS ? TG_GUI_MAX_CHATS : n;
    c->more = n > 0 && state->chats[n - 1].index == TG_GUI_MORE_HITS_INDEX;
    c->hit_count = n;
    memcpy(c->hits, state->chats, (unsigned long)n * sizeof(c->hits[0]));
    for (k = 0; k < n; ++k) {
        column_shot(&c->shots[k], &c->hits[k], k);
    }
    memcpy(state->chats, column_list, sizeof(column_list));
    state->chat_count = column_list_count;
    state->selected_chat = column_list_selected;
}

/* Where a message is among those chosen, or would be. */
static int column_pick_at(const column *c, unsigned long id)
{
    int k = 0;

    while (k < c->pick_count && c->picks[k] < id) {
        ++k;
    }
    return k;
}

static int column_picked(const column *c, unsigned long id)
{
    int k = column_pick_at(c, id);

    return k < c->pick_count && c->picks[k] == id;
}

void column_pick(column *c, int k)
{
    unsigned long id;
    int at;

    if (k < 0 || k >= c->hit_count - (c->more != 0) ||
        c->view == COLUMN_STORIES) {
        return;
    }
    id = c->hits[k].index;
    at = column_pick_at(c, id);
    if (column_picked(c, id)) {
        --c->pick_count;
        memmove(&c->picks[at], &c->picks[at + 1],
                (size_t)(c->pick_count - at) * sizeof(c->picks[0]));
    } else if (c->pick_count < COLUMN_PICKS) {
        memmove(&c->picks[at + 1], &c->picks[at],
                (size_t)(c->pick_count - at) * sizeof(c->picks[0]));
        c->picks[at] = id;
        ++c->pick_count;
    }
}

void column_picks_gone(column *c)
{
    unsigned long gone = 0UL;
    int to = 0;
    int k;

    for (k = 0; k < c->hit_count; ++k) {
        if (c->hits[k].index != TG_GUI_MORE_HITS_INDEX &&
            column_picked(c, c->hits[k].index)) {
            ++gone;
            continue;
        }
        if (to != k) {
            c->hits[to] = c->hits[k];
            c->shots[to] = c->shots[k];
            c->shots[to].id = COLUMN_DO_HIT + to;
            c->file[to] = c->file[k];
        }
        ++to;
    }
    c->hit_count = to;
    c->pick_count = 0;
    if (c->view >= 0 && c->view < TG_GUI_KINDS) {
        c->counts[c->view] -=
            gone < c->counts[c->view] ? gone : c->counts[c->view];
    }
}

/* The messages of a kind, those with the words if there are any, or the
   ones saved from a chat: 0 = read. */
static int column_read(column *c, tg_gui_state *state, int view)
{
    int n;

    column_list_keep(state);
    n = view >= COLUMN_ORIGIN
            ? tg_gui_session_search_saved_from(view - COLUMN_ORIGIN, stdout)
        : c->words[0] != '\0'
            ? tg_gui_session_search_messages_both(view, c->words, stdout)
            : tg_gui_session_search_messages_kind(view, stdout);
    column_list_back(c, state);
    column_search_mine = 1;
    if (n < 0) {
        c->hit_count = 0;
        c->more = 0;
        return 1;
    }
    return 0;
}

int column_open_view(column *c, tg_gui_state *state, int view)
{
    int n;

    c->seeking = 0;
    c->pick_count = 0;
    if (c->words[0] != '\0') { /* what had them is no list to keep */
        c->words[0] = '\0';
        if (c->members_kept) {
            c->has_members = 0;
            c->people_count = 0;
        }
    }
    if (view == COLUMN_QR) {
        c->view = view;
        return 0;
    }
    if (view == COLUMN_MEMBERS) {
        if (!c->members_kept) {
            c->has_members = 0;
            c->people_count = 0;
        }
        c->view = view;
        return 0;
    }
    if (view == COLUMN_PAGE) {
        c->view = view;
        if (!c->members_kept && c->has_origins == 0) {
            c->has_members = 0; /* the common groups had their place */
            c->people_count = 0;
        }
        return 0;
    }
    if (view == COLUMN_COMMON || view == COLUMN_SIMILAR) {
        if (state->in_search) {
            return 1;
        }
        n = column_run_people(c, view == COLUMN_COMMON ? COLUMN_RUN_COMMON
                                                       : COLUMN_RUN_SIMILAR,
                              0);
        if (n < 0) {
            return 1;
        }
        (void)column_people(c, n, 0, 0, 0UL);
        c->view = view;
        return 0;
    }
    if (view == COLUMN_STORIES) {
        if (c->has_stories <= 0) {
            return 1;
        }
        column_stories_shots(c);
        c->view = view;
        return 0;
    }
    if (view == COLUMN_GIFTS || view == COLUMN_MUSIC) {
        n = view == COLUMN_GIFTS
                ? c->shown.count == 0 &&
                      gifts_read(&c->shown, c->peer, stdout) != 0
                : c->shown.songs == 0 &&
                      gifts_read_songs(&c->shown, c->peer, stdout) != 0;
        c->view = n ? c->view : view;
        return n;
    }
    if (column_read(c, state, view) != 0) {
        return 1;
    }
    c->view = view;
    return 0;
}

int column_more(column *c, tg_gui_state *state)
{
    int n;

    if (c->view == COLUMN_GIFTS || c->view == COLUMN_MUSIC) {
        return c->view == COLUMN_GIFTS
                   ? gifts_read(&c->shown, c->peer, stdout)
                   : gifts_read_songs(&c->shown, c->peer, stdout);
    }
    if (!c->more || c->view == COLUMN_PAGE || c->view == COLUMN_COMMON ||
        c->view == COLUMN_MEMBERS || c->view == COLUMN_QR ||
        c->view == COLUMN_SIMILAR || c->view == COLUMN_STORIES) {
        return 1;
    }
    if (!column_search_mine) {
        return column_read(c, state, c->view); /* from its top again */
    }
    column_list_keep(state);
    memcpy(state->chats, c->hits, sizeof(c->hits));
    state->chat_count = c->hit_count;
    n = tg_gui_session_search_messages_more(stdout);
    column_list_back(c, state);
    return n < 0;
}

int column_seeks(const column *c)
{
    return c->view == COLUMN_MEMBERS ||
           (c->view >= COLUMN_PHOTOS && c->view < COLUMN_PINS);
}

int column_seek(column *c, tg_gui_state *state, const char *words)
{
    char was[TG_GUI_SEARCH_MAX];

    while (*words == ' ') {
        ++words;
    }
    if (!column_seeks(c) || strcmp(words, c->words) == 0) {
        return 0;
    }
    if (state->in_search) {
        return 1; /* the session's list of people is in use */
    }
    c->pick_count = 0;
    strcpy(was, c->words);
    sprintf(c->words, "%.*s", (int)sizeof(c->words) - 1, words);
    if (c->view != COLUMN_MEMBERS) {
        if (column_read(c, state, c->view) == 0) {
            return 0;
        }
        strcpy(c->words, was);
        return 1;
    }
    if (column_members(c, 0)) {
        return 0;
    }
    strcpy(c->words, was);
    c->has_members = 0;
    c->people_count = 0;
    return 1;
}

int column_member(column *c, int k)
{
    column_peer want;
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;

    if (k < 0 || k >= c->people_count) {
        return -1;
    }
    want = c->people[k];
    k = want.at;
    if (tg_gui_session_search_peer(k, &hi, &lo) != 0 || hi != want.id_hi ||
        lo != want.id_lo) {
        /* another list has been read since: this one again */
        int n = column_run_people(
            c, c->members_kept             ? COLUMN_RUN_MEMBERS
               : c->view == COLUMN_SIMILAR ? COLUMN_RUN_SIMILAR
                                           : COLUMN_RUN_COMMON,
            &want.from);

        for (k = 0; k < n; ++k) {
            if (tg_gui_session_search_peer(k, &hi, &lo) == 0 &&
                hi == want.id_hi && lo == want.id_lo) {
                break;
            }
        }
        if (n < 0 || k >= n) {
            return -1;
        }
    }
    return k;
}

int column_open_peer(column *c, tg_gui_state *state, int k)
{
    (void)state;
    k = column_member(c, k);
    return k < 0 ? 1 : tg_gui_session_search_open_result(k, stdout);
}

/* ---- The rows ---- */

static dv_info_row *column_add(column *c, int kind, int id, int icon,
                               const char *text)
{
    /* the last one is written over, never past */
    dv_info_row *row = &c->info.row[c->info.count < DV_INFO_ROWS
                                        ? c->info.count++
                                        : DV_INFO_ROWS - 1];

    memset(row, 0, sizeof(*row));
    row->kind = kind;
    row->id = id;
    row->icon = icon;
    row->text = text;
    row->sub = "";
    return row;
}

static void column_count(dv_info_row *row, unsigned long n)
{
    if (n > 999999UL) {
        sprintf(row->value, "%luM", (n / 1000000UL) % 10000UL);
    } else {
        sprintf(row->value, "%lu", n);
    }
}

/* When a shop is open, and where it is; the icon for what comes next. */
static int column_shop(column *c, int icon)
{
    static char hours[900];
    static char zone[80];
    static char place[TG_GUI_NAME_MAX];
    const tg_gui_page *p = &c->page;

    if (p->hours > 0) {
        person_hours(hours, sizeof(hours), p);
        sprintf(zone, p->zone[0] != '\0' ? "%.36s (%.39s)" : "%.36s%s",
                TG_STR(MSG_X_BUSINESS_HOURS), p->zone);
        column_add(c, DV_INFO_FIELD, 0, icon, hours)->sub = zone;
        icon = -1;
    }
    if (p->place[0] != '\0') {
        column_plain(place, sizeof(place), TG_STR(MSG_G_LOCATION));
        column_add(c, DV_INFO_FIELD, COLUMN_DO_PLACE, icon, p->place)->sub =
            place;
        icon = -1;
    }
    return icon;
}

static void column_page_fields(column *c, unsigned long today)
{
    static char born[80];
    const tg_gui_page *p = &c->page;
    int person = p->kind == TG_GUI_PAGE_PERSON;
    int icon = DV_ICON_INFO; /* beside the first of them */

    if (c->has_page <= 0) {
        return;
    }
    if (p->channel[0] != '\0') {
        column_add(c, DV_INFO_FIELD,
                   p->channel_name[0] != '\0' ? COLUMN_DO_CHANNEL : 0, icon,
                   p->channel)->sub = TG_STR(MSG_W_PF_CHANNEL);
        icon = -1;
    }
    if (p->phone[0] != '\0') {
        column_add(c, DV_INFO_FIELD, COLUMN_DO_PHONE, icon, p->phone)->sub =
            TG_STR(MSG_W_PK_PHONE);
        icon = -1;
    }
    if (p->about[0] != '\0') {
        column_add(c, DV_INFO_FIELD, 0, icon, p->about)->sub =
            person ? TG_STR(MSG_W_PF_BIO) : TG_STR(MSG_W_DESCRIPTION);
        icon = -1;
    }
    if (p->username[0] != '\0') {
        column_add(c, DV_INFO_FIELD, COLUMN_DO_NAME, icon, c->link)->sub =
            person ? TG_STR(MSG_W_PF_USERNAME) : TG_STR(MSG_M_LINK);
        icon = -1;
    }
    if (p->also[0] != '\0') {
        column_add(c, DV_INFO_FIELD, COLUMN_DO_ALSO, icon, p->also)->sub =
            TG_STR(MSG_X_ALSO);
        icon = -1;
    }
    if (p->day != 0) {
        int now = person_born(born, sizeof(born), p, today);

        column_add(c, DV_INFO_FIELD, 0, icon, born)->sub =
            now ? TG_STR(MSG_X_BIRTHDAY_TODAY) : TG_STR(MSG_W_PF_BIRTHDAY);
        icon = -1;
    }
    icon = column_shop(c, icon);
    if (p->song[0] != '\0') {
        column_add(c, DV_INFO_FIELD, COLUMN_DO_VIEW + COLUMN_MUSIC,
                   DV_ICON_MUSIC, p->song)->sub = TG_STR(MSG_X_PLAYLIST);
        icon = icon == DV_ICON_INFO ? icon : -1;
    }
    if (p->note[0] != '\0') {
        column_add(c, DV_INFO_FIELD, COLUMN_DO_NOTE, icon, p->note)->sub =
            TG_STR(MSG_X_NOTE_YOURS);
    }
}

static const char *column_similar_name(const column *c)
{
    return c->page.kind == TG_GUI_PAGE_CHANNEL
               ? TG_STR(MSG_X_SIMILAR_CHANNELS)
               : TG_STR(MSG_M_SIMILAR_BOTS);
}

static void column_page_lists(column *c)
{
    static char common[TG_GUI_NAME_MAX];
    static char stories[TG_GUI_NAME_MAX];
    int first = 1;
    int k;

    if (c->has_stories > 0) {
        (void)column_add(c, DV_INFO_GAP, 0, -1, "");
        first = 0;
        if (c->stories == 1UL) {
            sprintf(stories, "%.40s", TG_STR(MSG_M_STORY_ONE));
        } else {
            tg_locale_format(stories, sizeof(stories),
                             TG_STR(MSG_M_STORY_MANY), c->stories);
        }
        (void)column_add(c, DV_INFO_LINE, COLUMN_DO_VIEW + COLUMN_STORIES,
                         DV_ICON_PLAY, stories);
    }
    for (k = 0; c->has_counts > 0 && k < 8; ++k) {
        int kind = column_kinds[k].kind;
        dv_info_row *row;

        if (c->counts[kind] == 0UL) {
            continue;
        }
        if (first) {
            (void)column_add(c, DV_INFO_GAP, 0, -1, "");
            first = 0;
        }
        row = column_add(c, DV_INFO_LINE, COLUMN_DO_VIEW + kind,
                         column_kinds[k].icon, column_kind_name(kind));
        column_count(row, c->counts[kind]);
    }
    if (c->has_page > 0 && c->page.common > 0UL) {
        if (first) {
            (void)column_add(c, DV_INFO_GAP, 0, -1, "");
            first = 0;
        }
        column_plain(common, sizeof(common), TG_STR(MSG_G_GROUPS_IN_COMMON));
        column_count(column_add(c, DV_INFO_LINE,
                                COLUMN_DO_VIEW + COLUMN_COMMON,
                                DV_ICON_PEOPLE, common),
                     c->page.common);
    }
    if (c->has_page > 0 && (c->page.gifts > 0UL || c->shown.total > 0UL)) {
        if (first) {
            (void)column_add(c, DV_INFO_GAP, 0, -1, "");
            first = 0;
        }
        column_count(column_add(c, DV_INFO_LINE, COLUMN_DO_VIEW + COLUMN_GIFTS,
                                DV_ICON_STAR, TG_STR(MSG_X_GIFTS)),
                     c->page.gifts > 0UL ? c->page.gifts : c->shown.total);
    }
    if (c->has_similar > 0 && c->similar > 0) {
        if (first) {
            (void)column_add(c, DV_INFO_GAP, 0, -1, "");
        }
        column_count(column_add(c, DV_INFO_LINE,
                                COLUMN_DO_VIEW + COLUMN_SIMILAR,
                                c->page.kind == TG_GUI_PAGE_CHANNEL
                                    ? DV_ICON_IS_CHANNEL
                                    : DV_ICON_IS_BOT,
                                column_similar_name(c)),
                     (unsigned long)c->similar);
    }
}

static void column_person_row(column *c, const column_peer *p, int id)
{
    dv_info_row *row = column_add(c, DV_INFO_PERSON, id, -1, p->name);

    row->sub = p->role;
    if (p->seen[0] != '\0') { /* the role goes to the right */
        row->sub = p->seen;
        sprintf(row->value, "%.31s", p->role);
        row->role = p->rank;
        row->online = p->online;
    }
    strcpy(row->initials, p->initials);
    row->color = p->color;
    row->id_hi = p->id_hi;
    row->id_lo = p->id_lo;
    row->who = c->view == COLUMN_COMMON ? DV_WHO_CHANNEL
               : id == 0 || id == COLUMN_DO_ME || id >= COLUMN_DO_PERSON
                   ? DV_WHO_PERSON
                   : 0; /* any chat */
}

static void column_people_rows(column *c, int id)
{
    int k;

    if (id == COLUMN_DO_PERSON && c->members_kept && c->has_me) {
        column_person_row(c, &c->me,
                          tg_gui_session_self_tag_can() ? COLUMN_DO_ME : 0);
    }
    for (k = 0; k < c->people_count; ++k) {
        column_person_row(c, &c->people[k], id + k);
    }
}

/* The month of hit k, over it when the one before it is of another. */
static int column_month(column *c, int k)
{
    static int year;
    static int month;
    int was_year = year;
    int was_month = month;
    int day;

    if (c->hits[k].day == 0UL || c->view == COLUMN_PINS) {
        return 0;
    }
    dv_date_of(c->hits[k].day, &year, &month, &day);
    if (k > 0 && c->hits[k - 1].day != 0UL && year == was_year &&
        month == was_month) {
        return 0;
    }
    dv_month_text(column_add(c, DV_INFO_MONTH, 0, -1, "")->value, year,
                  month);
    return 1;
}

/* Words that nothing has. */
static void column_none(column *c)
{
    if (c->hit_count == 0 && c->words[0] != '\0') {
        (void)column_add(c, DV_INFO_FIELD, 0, -1,
                         TG_STR(MSG_S_POLL_NO_RESULTS));
    }
}

/* The photos, the videos and the GIFs, three in a row; a month begins a
   row of its own. */
static void column_shots_rows(column *c)
{
    int n = c->hit_count - (c->more != 0);
    dv_info_row *row = 0;
    int k;

    column_none(c);
    for (k = 0; k < n; ++k) {
        c->shots[k].on = column_picked(c, c->hits[k].index);
        if (column_month(c, k) || row == 0 ||
            row->shots == DV_INFO_SHOTS_MAX) {
            row = column_add(c, DV_INFO_SHOTS, 0, -1, "");
            row->shot = &c->shots[k];
        }
        ++row->shots;
    }
    if (c->more) {
        (void)column_add(c, DV_INFO_MORE, COLUMN_DO_MORE, -1, c->hits[n].name);
    }
}

static void column_stories_rows(column *c)
{
    dv_info_row *row = 0;
    int k;

    for (k = 0; c->kept != 0 && k < c->kept->count && k < TG_GUI_MAX_CHATS;
         ++k) {
        if (row == 0 || row->shots == DV_INFO_SHOTS_MAX) {
            row = column_add(c, DV_INFO_SHOTS, 0, -1, "");
            row->shot = &c->shots[k];
            row->tall = 1;
        }
        ++row->shots;
    }
}

static void column_gifts_rows(column *c)
{
    dv_info_row *row = 0;
    int k;

    for (k = 0; k < c->shown.count; ++k) {
        if (row == 0 || row->shots == DV_INFO_SHOTS_MAX) {
            row = column_add(c, DV_INFO_GIFTS, 0, -1, "");
            row->gift = &c->shown.cell[k];
        }
        ++row->shots;
    }
    if (gifts_more(&c->shown)) {
        (void)column_add(c, DV_INFO_MORE, COLUMN_DO_MORE, -1,
                         TG_STR(MSG_M_FOUND_MORE));
    }
}

/* The songs, each with its cover if it has one. */
static void column_music_rows(column *c)
{
    static char title[GIFTS_MAX][96];
    static char who[GIFTS_MAX][96];
    static dv_info_shot cover[GIFTS_MAX];
    int k;

    for (k = 0; k < c->shown.songs && k < GIFTS_MAX; ++k) {
        const tg_mtproto_song *song = &c->shown.song[k];
        dv_info_row *row;

        gifts_song_name(song, title[k], who[k], sizeof(who[k]));
        memset(&cover[k], 0, sizeof(cover[k]));
        if (song->cover.has_photo) {
            cover[k].id_hi = song->cover.id_hi;
            cover[k].id_lo = song->cover.id_lo;
            cover[k].w = (int)song->cover.width;
            cover[k].h = (int)song->cover.height;
        }
        row = column_add(c, DV_INFO_TILE, COLUMN_DO_HIT + k, DV_ICON_MUSIC,
                         title[k]);
        row->sub = who[k];
        row->shot = &cover[k];
        if (song->file.id_lo == c->shown.moving[1] &&
            song->file.id_hi == c->shown.moving[0]) {
            sprintf(row->value, "%d%%", c->shown.percent % 101);
        } else if (song->file.duration < 360000UL) {
            sprintf(row->value, "%lu:%02lu", song->file.duration / 60UL,
                    song->file.duration % 60UL);
        }
    }
    if (gifts_more_songs(&c->shown)) {
        (void)column_add(c, DV_INFO_MORE, COLUMN_DO_MORE, -1,
                         TG_STR(MSG_M_FOUND_MORE));
    }
}

int column_file(char *text, const char **name, const char **size)
{
    char *end = text + strlen(text);
    char *label = 0;
    char *at;

    *size = "";
    if (end == text || end[-1] != ']') {
        return 0;
    }
    for (at = text; (at = strchr(at, '[')) != 0; ++at) {
        char *colon = strstr(at, ": ");

        if ((at == text || at[-1] == ' ') && colon != 0 &&
            memchr(at, ' ', (size_t)(colon - at)) == 0) {
            label = colon + 2;
        }
    }
    if (label == 0) {
        return 0;
    }
    *--end = '\0';
    *name = label;
    if (end > label && end[-1] == ')') {
        for (at = end; at > label && !(at[0] == ' ' && at[1] == '(');) {
            --at;
        }
        if (at > label) {
            end[-1] = '\0';
            at[0] = '\0';
            *size = at + 2;
        }
    }
    return label[0] != '\0';
}

/* The word at `text` is an address: its length. */
static unsigned long column_url_len(const char *text)
{
    unsigned long n = (unsigned long)strcspn(text, " ");
    unsigned long k;

    for (k = 1UL; k + 1UL < n; ++k) {
        if (text[k] == '.' && isalnum((unsigned char)text[k - 1UL]) &&
            isalpha((unsigned char)text[k + 1UL])) {
            return n;
        }
    }
    return 0UL;
}

static const char *column_site(const char *url)
{
    const char *at = strstr(url, "://");

    at = at != 0 ? at + 3 : url;
    return strncmp(at, "www.", 4U) == 0 ? at + 4 : at;
}

int column_link(const char *text, char *title, char *url, unsigned long size)
{
    const char *label = strstr(text, "[");
    const char *at = text;
    unsigned long n = 0UL;

    while (*at != '\0' && (n = column_url_len(at)) == 0UL) {
        at += strcspn(at, " ");
        at += strspn(at, " ");
    }
    if (n == 0UL) {
        return 0;
    }
    n = n < size ? n : size - 1UL;
    memcpy(url, at, (size_t)n);
    url[n] = '\0';
    for (; label != 0; label = strchr(label + 1, '[')) {
        const char *colon = strstr(label, ": ");
        const char *end = strchr(label, ']');
        const char *dash;

        if ((label == text || label[-1] == ' ') && colon != 0 && end != 0 &&
            colon < end &&
            memchr(label, ' ', (size_t)(colon - label)) == 0) {
            at = colon + 2;
            dash = strstr(at, " - ");
            at = dash != 0 && dash < end ? dash + 3 : at;
            n = (unsigned long)(end - at);
            n = n < size ? n : size - 1UL;
            memcpy(title, at, (size_t)n);
            title[n] = '\0';
            if (n > 0UL) {
                return 1;
            }
        }
    }
    at = column_site(url);
    n = (unsigned long)strcspn(at, "/?#");
    memcpy(title, at, (size_t)n);
    title[n] = '\0';
    return 1;
}

/* A file's suffix for its tile, and which colour that is. */
void column_suffix(dv_info_row *row, const char *name)
{
    static const char *const kinds[3] = {
        " lha lzx zip rar 7z gz tgz xz adf iso dms ", " pdf ps doc docx rtf ",
        " exe run apk dmg xls xlsx "};
    const char *dot = strrchr(name, '.');
    char find[8];
    int n = 0;
    int k;

    if (dot != 0 && strlen(dot + 1) <= 4U) {
        while (dot[n + 1] != '\0') {
            row->tile[n] = (char)tolower((unsigned char)dot[n + 1]);
            ++n;
        }
    }
    row->tile[n] = '\0';
    sprintf(find, " %s ", row->tile);
    for (k = 0; k < 3; ++k) {
        if (n > 0 && strstr(kinds[k], find) != 0) {
            row->color = k + 1;
        }
    }
}

int column_has_files(const column *c)
{
    return c->view == COLUMN_FILES || c->view == COLUMN_VOICE ||
           c->view == COLUMN_SONGS;
}

/* Where the row's file is, and how much of it has come. */
static void column_file_row(const column *c, int k, dv_info_row *row)
{
    static char moves[64];

    row->file = 1 + c->file[k];
    if (c->file[k] == DV_FILE_MOVES) {
        row->percent = c->file_percent;
        if (row->sub[0] != '\0' && c->view == COLUMN_FILES) {
            sprintf(moves, "%.23s / %.23s", c->file_done, row->sub);
            row->sub = moves;
        }
    }
}

/* A file with its name, its size and its picture; a link with its title.
   0 = the message does not say. */
static int column_tile_row(column *c, int k, char *text)
{
    static char titles[TG_GUI_MAX_CHATS][96];
    static char urls[TG_GUI_MAX_CHATS][96];
    const char *name = titles[k];
    const char *sub = urls[k];
    dv_info_row *row;

    if (c->view == COLUMN_FILES ? !column_file(text, &name, &sub)
                                : c->view != COLUMN_LINKS ||
                                      !column_link(text, titles[k], urls[k],
                                                   sizeof(urls[k]))) {
        return 0;
    }
    row = column_add(c, DV_INFO_TILE, COLUMN_DO_HIT + k, -1, name);
    row->sub = sub;
    row->shot = &c->shots[k];
    if (c->view == COLUMN_FILES) {
        column_suffix(row, name);
        column_file_row(c, k, row);
    } else {
        row->tile[0] = (char)toupper((unsigned char)column_site(sub)[0]);
    }
    sprintf(row->value, "%.7s", c->hits[k].time);
    return 1;
}

static void column_hits_rows(column *c)
{
    static char plain[TG_GUI_MAX_CHATS][TG_GUI_TEXT_MAX];
    int k;

    column_none(c);
    for (k = 0; k < c->hit_count; ++k) {
        const tg_gui_chat *hit = &c->hits[k];
        dv_info_row *row;
        char *at;

        if (hit->index == TG_GUI_MORE_HITS_INDEX) {
            (void)column_add(c, DV_INFO_MORE, COLUMN_DO_MORE, -1, hit->name);
            continue;
        }
        (void)column_month(c, k);
        tg_gui_strip_markers(plain[k], sizeof(plain[k]), hit->preview);
        for (at = plain[k]; *at != '\0'; ++at) {
            *at = *at == '\n' || *at == '\r' || *at == '\t' ? ' ' : *at;
        }
        if (column_tile_row(c, k, plain[k])) {
            c->info.row[c->info.count - 1].on = column_picked(c, hit->index);
            continue;
        }
        dv_plain_label(plain[k]);
        row = column_add(c, column_has_files(c) ? DV_INFO_TILE : DV_INFO_HIT,
                         COLUMN_DO_HIT + k, -1, hit->name);
        row->sub = plain[k];
        if (column_has_files(c)) {
            row->sound = c->view == COLUMN_FILES ? 0
                         : c->heard == hit->index ? 2
                                                  : 1;
            column_file_row(c, k, row);
        }
        sprintf(row->value, "%.7s", hit->time);
        row->on = column_picked(c, hit->index);
    }
}

void column_url(const column *c, char out[64])
{
    out[0] = '\0';
    if (c->has_page > 0 && c->page.username[0] != '\0') {
        sprintf(out, "https://t.me/%.39s", c->page.username);
    }
}

static void column_qr_rows(column *c)
{
    static char url[64];

    column_url(c, url);
    if (url[0] != '\0') {
        (void)column_add(c, DV_INFO_QR, 0, -1, url);
        (void)column_add(c, DV_INFO_FIELD, COLUMN_DO_URL, DV_ICON_LINK, url);
    }
}

void column_rows(column *c, const tg_gui_state *state)
{
    int self = c->peer == TG_GUI_SAVED_PEER_INDEX;
    int person = c->has_page > 0 && c->page.kind == TG_GUI_PAGE_PERSON;
    dv_info_row *row;

    c->info.count = 0;
    if (c->peer == 0UL || state->title[0] == '\0') {
        return;
    }
    if (c->view == COLUMN_QR) {
        column_qr_rows(c);
        return;
    }
    if (c->view == COLUMN_COMMON || c->view == COLUMN_SIMILAR ||
        c->view == COLUMN_MEMBERS) {
        column_people_rows(c, COLUMN_DO_PERSON);
        if (c->view == COLUMN_MEMBERS && c->info.count == 0 &&
            c->has_members > 0) {
            (void)column_add(c, DV_INFO_FIELD, 0, -1,
                             TG_STR(MSG_ST_NOBODY_THERE));
        }
        return;
    }
    if (c->view == COLUMN_PHOTOS || c->view == COLUMN_VIDEOS ||
        c->view == COLUMN_GIFS) {
        column_shots_rows(c);
        return;
    }
    if (c->view == COLUMN_STORIES) {
        column_stories_rows(c);
        return;
    }
    if (c->view == COLUMN_GIFTS) {
        column_gifts_rows(c);
        return;
    }
    if (c->view == COLUMN_MUSIC) {
        column_music_rows(c);
        return;
    }
    if (c->view != COLUMN_PAGE) {
        column_hits_rows(c);
        return;
    }
    row = column_add(c, DV_INFO_COVER,
                     c->has_page > 0 && c->page.photo ? COLUMN_DO_FACE : 0,
                     self ? DV_ICON_BOOKMARK : -1, state->title);
    row->sub = c->status[0] != '\0' ? c->status : state->subtitle;
    if (state->open_chat_valid) {
        strcpy(row->initials, state->open_chat.initials);
        row->color = state->open_chat.avatar_color;
        row->id_hi = state->open_chat.peer_id_hi;
        row->id_lo = state->open_chat.peer_id_lo;
        row->on = dv_open_verified(state);
        row->who = self                        ? 0
                   : state->open_chat.is_group ? DV_WHO_CHANNEL
                                               : DV_WHO_PERSON;
    }
    if (self && (c->page.hours > 0 || c->page.place[0] != '\0')) {
        (void)column_add(c, DV_INFO_GAP, 0, -1, "");
        (void)column_shop(c, DV_ICON_INFO);
    }
    if (!self) {
        (void)column_add(c, DV_INFO_GAP, 0, -1, "");
        column_page_fields(c, state->today);
        if (c->has_page > 0 && c->page.username[0] != '\0') {
            (void)column_add(c, DV_INFO_LINE, COLUMN_DO_VIEW + COLUMN_QR,
                             DV_ICON_LINK, TG_STR(MSG_M_QR));
        }
        column_add(c, DV_INFO_SWITCH, COLUMN_DO_MUTE, DV_ICON_BELL,
                   TG_STR(MSG_SET_NOTIFICATIONS))
            ->on = !c->muted;
    }
    column_page_lists(c);
    if (self && c->people_count > 0) {
        (void)column_add(c, DV_INFO_GAP, 0, -1, "");
        (void)column_add(c, DV_INFO_TITLE, 0, DV_ICON_BOOKMARK,
                         TG_STR(MSG_W_SAVED_FROM_TITLE));
        column_people_rows(c, COLUMN_DO_VIEW + COLUMN_ORIGIN);
    }
    if (c->has_members > 0 && c->members_kept &&
        (c->people_count > 0 || c->has_me)) {
        (void)column_add(c, DV_INFO_GAP, 0, -1, "");
        (void)column_add(c, DV_INFO_TITLE, COLUMN_DO_VIEW + COLUMN_MEMBERS,
                         DV_ICON_PEOPLE, TG_STR(MSG_RQ_MEMBERS));
        if (tg_gui_session_members_my_rights() != 0UL) {
            static char add[TG_GUI_NAME_MAX];

            column_plain(add, sizeof(add), TG_STR(MSG_G_ADD_MEMBERS));
            (void)column_add(c, DV_INFO_MORE, COLUMN_DO_ADD, -1, add);
        }
        column_people_rows(c, COLUMN_DO_PERSON);
    }
    if (c->has_page > 0) {
        static char last[2][TG_GUI_NAME_MAX];

        (void)column_add(c, DV_INFO_GAP, 0, -1, "");
        if (person) {
            column_plain(last[0], sizeof(last[0]),
                         c->page.blocked ? TG_STR(MSG_G_UNBLOCK)
                                         : TG_STR(MSG_G_BLOCK));
            (void)column_add(c, DV_INFO_DANGER, COLUMN_DO_BLOCK,
                             DV_ICON_BLOCK, last[0]);
        }
        if ((tg_gui_session_open_channel() &
             (TG_GUI_CHANNEL_LEFT | TG_GUI_CHANNEL_COMMENTS)) != 0) {
            return; /* nothing to leave */
        }
        column_plain(last[1], sizeof(last[1]),
                     person ? TG_STR(MSG_G_DELETE_CHAT)
                            : TG_STR(MSG_G_LEAVE));
        (void)column_add(c, DV_INFO_DANGER, COLUMN_DO_LEAVE,
                         person ? DV_ICON_DELETE : DV_ICON_LEAVE, last[1]);
    }
}

int column_title_icon(const column *c)
{
    int k;

    switch (c->pick_count > 0 ? COLUMN_PAGE : c->view) {
    case COLUMN_PAGE: return -1;
    case COLUMN_COMMON:
    case COLUMN_MEMBERS: return DV_ICON_PEOPLE;
    case COLUMN_SIMILAR:
        return c->page.kind == TG_GUI_PAGE_CHANNEL ? DV_ICON_IS_CHANNEL
                                                   : DV_ICON_IS_BOT;
    case COLUMN_STORIES: return DV_ICON_PLAY;
    case COLUMN_GIFTS: return DV_ICON_STAR;
    case COLUMN_MUSIC: return DV_ICON_MUSIC;
    case COLUMN_QR: return DV_ICON_LINK;
    default: break;
    }
    for (k = 0; k < 8; ++k) {
        if (column_kinds[k].kind == c->view) {
            return column_kinds[k].icon;
        }
    }
    return -1;
}

const char *column_title(const column *c)
{
    static char picked[TG_GUI_NAME_MAX];

    if (c->pick_count > 0) {
        return tg_locale_format(picked, sizeof(picked),
                                TG_STR(MSG_G_D_SELECTED), c->pick_count);
    }
    static char common[TG_GUI_NAME_MAX];

    if (c->view == COLUMN_COMMON) {
        column_plain(common, sizeof(common), TG_STR(MSG_G_GROUPS_IN_COMMON));
        return common;
    }
    if (c->view == COLUMN_SIMILAR) {
        return column_similar_name(c);
    }
    if (c->view == COLUMN_STORIES) {
        return TG_STR(MSG_M_STORIES);
    }
    if (c->view == COLUMN_GIFTS) {
        return TG_STR(MSG_X_GIFTS);
    }
    if (c->view == COLUMN_MUSIC) {
        return TG_STR(MSG_X_PLAYLIST);
    }
    if (c->view == COLUMN_MEMBERS) {
        return TG_STR(MSG_RQ_MEMBERS);
    }
    if (c->view == COLUMN_QR) {
        return TG_STR(MSG_M_QR);
    }
    if (c->view >= COLUMN_ORIGIN) {
        return c->view - COLUMN_ORIGIN < c->people_count
                   ? c->people[c->view - COLUMN_ORIGIN].name
                   : "";
    }
    if (c->view != COLUMN_PAGE) {
        return column_kind_name(c->view);
    }
    if (c->peer == TG_GUI_SAVED_PEER_INDEX) {
        return TG_STR(MSG_S_SAVED_MESSAGES);
    }
    if (c->has_page <= 0) {
        return "";
    }
    return c->page.kind == TG_GUI_PAGE_PERSON  ? TG_STR(MSG_M_USER_INFO)
           : c->page.kind == TG_GUI_PAGE_GROUP ? TG_STR(MSG_M_GROUP_INFO)
                                               : TG_STR(MSG_M_CHANNEL_INFO);
}
