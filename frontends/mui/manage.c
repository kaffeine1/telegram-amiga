/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See manage.h.
 */

#include "manage.h"

#include "column.h"
#include "look.h"
#include "terms.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_reaction.h"

#include <stdio.h>
#include <string.h>

#define MANAGE_TEXT_GROUP TG_STR(MSG_M_MANAGE_GROUP)
#define MANAGE_TEXT_CHANNEL TG_STR(MSG_M_MANAGE_CHANNEL)
#define MANAGE_TEXT_ABOUT TG_STR(MSG_M_NAME_ABOUT)
#define MANAGE_TEXT_PICTURE TG_STR(MSG_M_PICTURE)
#define MANAGE_TEXT_TYPE TG_STR(MSG_M_TYPE)
#define MANAGE_TEXT_ADMINS TG_STR(MSG_M_ADMINS)
#define MANAGE_TEXT_RESTRICTED TG_STR(MSG_M_RESTRICTED)
#define MANAGE_TEXT_REMOVED TG_STR(MSG_M_REMOVED)
#define MANAGE_TEXT_NOBODY TG_STR(MSG_W_PV_NOBODY)
#define MANAGE_TEXT_NEW_LINK TG_STR(MSG_M_NEW_LINK)
#define MANAGE_TEXT_COPY_LINK TG_STR(MSG_M_COPY_LINK)
#define MANAGE_TEXT_QR TG_STR(MSG_M_QR)
#define MANAGE_TEXT_NEW_ADMIN TG_STR(MSG_M_NEW_ADMIN)
#define MANAGE_TEXT_SEEK TG_STR(MSG_M_SEEK_NAME)
#define MANAGE_TEXT_ALL_ARE TG_STR(MSG_M_ALL_ADMINS)
#define MANAGE_TEXT_FOR TG_STR(MSG_M_WORKS_FOR)
#define MANAGE_TEXT_MOST TG_STR(MSG_M_MAY_JOIN)
#define MANAGE_TEXT_FIRST TG_STR(MSG_M_APPROVES)
#define MANAGE_TEXT_LIMITS_FOR TG_STR(MSG_M_LIMITS_LAST)
#define MANAGE_TEXT_TITLE TG_STR(MSG_M_TITLE)
#define MANAGE_TEXT_TALK TG_STR(MSG_M_TALK_ASK)
#define MANAGE_TEXT_TALK_ANSWERS TG_STR(MSG_M_LINK_CANCEL)
#define MANAGE_TEXT_NO_TALK TG_STR(MSG_M_NO_TALK_ASK)
#define MANAGE_TEXT_NO_TALK_ANSWERS TG_STR(MSG_M_UNLINK_CANCEL)
#define MANAGE_TEXT_REACTS TG_STR(MSG_M_REACTS_MOST)
#define MANAGE_TEXT_PAID TG_STR(MSG_M_REACTS_PAID)
#define MANAGE_TEXT_GONE TG_STR(MSG_ST_M_GONE)

#define MANAGE_LINKS 40   /* drawn, of the session's */
#define MANAGE_EVENTS 60  /* kept, a page after the other */
#define MANAGE_SWITCHES 32
#define MANAGE_ADMIN_RIGHTS 17
#define MANAGE_LARGE 100UL /* members, for the switches of large groups */

typedef struct manage_event {
    char who[64];
    char what[200];
    char when[24];
} manage_event;

static struct {
    unsigned long peer;
    int kind;  /* 0 supergroup, 1 basic group, 2 channel */
    int known; /* the settings were read */
    int grows; /* the row that wants a supergroup */
    int pick;  /* the list a picked member goes into */
    int anyone; /* a name may be anyone's */
    int guest; /* the one found is not in the group */
    int links; /* -1 = not known */
    int links_n;
    unsigned long asking;
    int filter; /* the people of the page */
    char seek[64]; /* those of that name only */
    column_peer people[TG_GUI_MAX_CHATS];
    unsigned char may[TG_GUI_MAX_CHATS]; /* be made an admin */
    int people_n;
    unsigned long all; /* as many as Telegram says there are */
    int has_me; /* this account is one of them, with no row of its own */
    column_peer me;
    int owner;
    int gives; /* the group may be given to the one of MANAGE_ADMIN */
    int turned;
    column_peer who; /* the one of MANAGE_LIMITS and MANAGE_ADMIN */
    int from;        /* and the page they were on */
    int talks;
    /* the switches of the page */
    int on[MANAGE_SWITCHES];
    unsigned long bits[MANAGE_SWITCHES];
    unsigned long cp[MANAGE_SWITCHES];
    int switches;
    int mode;            /* TG_REACTIONS_ALLOW_... */
    int reacts;          /* different ones a post may have, 0 not said */
    int paid;            /* and those paid with Stars */
    unsigned long lost;  /* the rights as they were */
    char rank[17];
    int lasts;  /* which duration: of a link, of limits */
    int most;   /* and which number of people */
    int first;
    unsigned long until; /* lasts -1: a date of one's own */
    unsigned long many;  /* most -1: a number of one's own */
    /* the links */
    int list;   /* the page they are on */
    int whose;  /* which admin's, -1 = this account's */
    int whose_n;
    unsigned long listed; /* as many as Telegram says there are */
    int link;   /* the one of MANAGE_NEW_LINK, -1 = a new one */
    char name[33];
    int named;  /* the name was changed */
    /* the recent actions */
    unsigned long filters;
    char query[64];
    int events;
    int more;      /* there are older ones */
    int unread;    /* one was of an unknown kind */
    unsigned long before_hi;
    unsigned long before_lo;
    int field; /* which of the fields the form is for */
    char text[96];
} manage;

static manage_event manage_events[MANAGE_EVENTS];
static char manage_sub[MANAGE_LINKS][160];

static const unsigned long manage_slow[7] = {0UL,   10UL,  30UL,  60UL,
                                             300UL, 900UL, 3600UL};
static const unsigned long manage_ttl[4] = {0UL, 86400UL, 604800UL,
                                            2678400UL};
static const unsigned long manage_link_for[4] = {
    0UL, 86400UL, 7UL * 86400UL, 30UL * 86400UL};
static const unsigned long manage_link_most[4] = {0UL, 1UL, 10UL, 100UL};
static const unsigned long manage_limit_for[3] = {86400UL, 7UL * 86400UL,
                                                  0UL};

int manage_is_page(int page)
{
    return (page >= MANAGE_MAIN && page <= MANAGE_PAGES) ||
           look_is_page(page);
}

int manage_turned(void)
{
    int turned = manage.turned;

    manage.turned = 0;
    return turned;
}

unsigned long manage_which(void)
{
    return manage.peer;
}

const char *manage_text(void)
{
    return manage.text;
}

const char *manage_title(int page)
{
    if (look_is_page(page)) {
        return look_title(page);
    }
    switch (page) {
    case MANAGE_RIGHTS: return TG_STR(MSG_W_PERMISSIONS);
    case MANAGE_REACTIONS: return TG_STR(MSG_RQ_REACTIONS);
    case MANAGE_INVITES: return TG_STR(MSG_RQ_INVITE_LINKS);
    case MANAGE_NEW_LINK:
        return manage.link >= 0 ? TG_STR(MSG_X_LINK_EDIT)
                                : MANAGE_TEXT_NEW_LINK;
    case MANAGE_REVOKED: return TG_STR(MSG_X_LINKS_REVOKED);
    case MANAGE_OTHER: return TG_STR(MSG_RQ_INVITE_LINKS);
    case MANAGE_JOINED: return TG_STR(MSG_X_LINK_JOINED);
    case MANAGE_MEMBERS:
        return manage.kind == 2 ? TG_STR(MSG_X_SUBSCRIBERS)
                                : TG_STR(MSG_RQ_MEMBERS);
    case MANAGE_REQUESTS: return TG_STR(MSG_RQ_JOIN_REQUESTS);
    case MANAGE_ADMINS: return MANAGE_TEXT_ADMINS;
    case MANAGE_PICK:
        return manage.pick == MANAGE_RESTRICTED ? TG_STR(MSG_X_LIMIT_NEW)
                                                : MANAGE_TEXT_NEW_ADMIN;
    case MANAGE_QR: return MANAGE_TEXT_QR;
    case MANAGE_RESTRICTED: return MANAGE_TEXT_RESTRICTED;
    case MANAGE_REMOVED: return MANAGE_TEXT_REMOVED;
    case MANAGE_LIMITS: return TG_STR(MSG_W_RESTRICT);
    case MANAGE_ADMIN: return TG_STR(MSG_W_ADMIN_RIGHTS);
    case MANAGE_TALK:
        return manage.kind == 2 ? TG_STR(MSG_W_DISCUSSION)
                                : TG_STR(MSG_X_LINKED);
    case MANAGE_LOG: return TG_STR(MSG_RQ_RECENT_ACTIONS);
    case MANAGE_FILTERS: return TG_STR(MSG_W_LOG_FILTERS);
    default:
        return manage.kind == 2 ? MANAGE_TEXT_CHANNEL : MANAGE_TEXT_GROUP;
    }
}

int manage_back(int page)
{
    return look_is_page(page)        ? look_back(page)
           : page == MANAGE_MAIN     ? 0
           : page == MANAGE_NEW_LINK ? manage.list
           : page == MANAGE_QR       ? manage.list
           : page == MANAGE_JOINED   ? manage.list
           : page == MANAGE_OTHER    ? MANAGE_INVITES
           : page == MANAGE_REVOKED
               ? (manage.whose >= 0 ? MANAGE_OTHER : MANAGE_INVITES)
           : page == MANAGE_PICK     ? manage.pick
           : page == MANAGE_FILTERS  ? MANAGE_LOG
           : page == MANAGE_LIMITS || page == MANAGE_ADMIN ? manage.from
                                                           : MANAGE_MAIN;
}

int manage_again(int page)
{
    if (page == MANAGE_REVOKED || page == MANAGE_OTHER) {
        manage.links_n = 0;
        return 1;
    }
    return page == MANAGE_PICK;
}

const char *manage_go(int page)
{
    return page == MANAGE_NEW_LINK && manage.link < 0 ? TG_STR(MSG_W_CREATE)
           : page == MANAGE_NEW_LINK                  ? TG_STR(MSG_W_SAVE)
           : page == MANAGE_RIGHTS || page == MANAGE_REACTIONS ||
                   page == MANAGE_LIMITS || page == MANAGE_ADMIN ||
                   page == MANAGE_FILTERS
               ? TG_STR(MSG_W_SAVE)
               : 0;
}

void manage_begin(settings *set, unsigned long peer)
{
    int k = tg_gui_session_chat_can_edit(peer, 0, 0UL);

    memset(&manage, 0, sizeof(manage));
    manage.peer = peer;
    manage.kind = k == 2 || k == 4 ? 2 : 0;
    manage.links = manage.whose = manage.link = -1;
    manage.list = MANAGE_INVITES;
    set->page = MANAGE_MAIN;
}

void manage_known(int kind)
{
    manage.known = 1;
    manage.kind = kind;
}

static void manage_say(tg_gui_state *state, const char *text)
{
    column_plain(state->status, sizeof(state->status), text);
}

/* What the session answered to a question about links or people. */
static void manage_refused(tg_gui_state *state, int rc, const char *why)
{
    if (rc == -2 && (strcmp(why, "CHAT_ADMIN_REQUIRED") == 0 ||
                     strcmp(why, "RIGHT_FORBIDDEN") == 0)) {
        manage_say(state, TG_STR(MSG_ST_ONLY_AN_ADMIN_SEES_THAT));
    } else if (rc == -2) {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
    } else {
        manage_say(state, TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

/* Piece k of a requester's buttons, "Off|10 s|...": the catalogs have the
   choices that way. 0 = there is none. */
static int manage_piece(char *out, unsigned long size, const char *text,
                        int k)
{
    char piece[64];
    unsigned long n;

    while (k > 0 && *text != '\0') {
        k -= *text++ == '|';
    }
    if (k > 0 || *text == '\0') {
        out[0] = '\0';
        return 0;
    }
    n = (unsigned long)strcspn(text, "|");
    n = n >= sizeof(piece) ? sizeof(piece) - 1UL : n;
    memcpy(piece, text, n);
    piece[n] = '\0';
    column_plain(out, size, piece);
    return 1;
}

/* All the pieces but the last, Cancel. */
static int manage_pieces(settings *set, int id, const char *text, int now)
{
    char next[sizeof(set->choice[0])];
    int n = 0;

    while (n < SETTINGS_CHOICES &&
           manage_piece(next, sizeof(next), text, n + 1)) {
        (void)manage_piece(set->choice[n], sizeof(set->choice[0]), text, n);
        ++n;
    }
    set->choices = n;
    set->now = now;
    set->id = id;
    return MANAGE_CHOOSE;
}

/* The same, and at the end one that is typed. */
static int manage_pieces_or(settings *set, int id, const char *text, int now,
                            const char *own)
{
    int rc = manage_pieces(set, id, text, now);

    if (set->choices < SETTINGS_CHOICES) {
        SETTINGS_PUT(set->choice[set->choices], own);
        set->now = now < 0 ? set->choices : now;
        ++set->choices;
    }
    return rc;
}

/* ---- Reading ---- */

static void manage_people_take(int n)
{
    int k;

    manage.people_n = n > TG_GUI_MAX_CHATS ? TG_GUI_MAX_CHATS : n;
    for (k = 0; k < manage.people_n; ++k) {
        column_peer *p = &manage.people[k];

        column_named(p, tg_gui_session_search_name(k), k);
        (void)tg_gui_session_search_peer(k, &p->id_hi, &p->id_lo);
        sprintf(p->role, "%.31s", tg_gui_session_search_role(k));
        if (manage.filter == TG_MTPROTO_MEMBERS_JOINED) {
            tg_gui_session_when_text(tg_gui_session_member_since(k), p->role);
        }
        if (manage.guest) {
            sprintf(p->role, "%.31s", TG_STR(MSG_X_NOT_IN_GROUP));
        }
        column_tagged(p);
        manage.may[k] =
            manage.anyone
                ? (tg_gui_session_member_can(k) & TG_GUI_MEMBER_RESTRICT) != 0
                : (tg_gui_session_member_can(k) &
                   (TG_GUI_MEMBER_PROMOTE | TG_GUI_MEMBER_DISMISS)) ==
                      TG_GUI_MEMBER_PROMOTE;
    }
}

static int manage_people_run(char *why, unsigned long size)
{
    int named = manage.filter == TG_MTPROTO_MEMBERS_SEARCH &&
                manage.seek[0] == '@' && manage.seek[1] != '\0';
    int n = tg_gui_session_members_run(
        manage.peer, manage.filter,
        manage.filter == TG_MTPROTO_MEMBERS_JOINED ? manage.text
                                                   : manage.seek + named,
        why, size, stdout);

    manage.guest = 0;
    if (n == 0 && named && manage.anyone) {
        n = tg_gui_session_member_named(manage.seek + 1, stdout);
        manage.guest = n == 1;
    }
    return n;
}

/* The row a person has in the session's list, which others use too: read
   again when it is another by now. -1 = gone, or no answer. */
static int manage_find(const column_peer *who)
{
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    char why[48];
    int again;
    int n = manage.people_n;
    int k;

    for (again = 0; again < 2; ++again) {
        for (k = 0; k < n; ++k) {
            if (tg_gui_session_search_peer(k, &hi, &lo) == 0 &&
                hi == who->id_hi && lo == who->id_lo &&
                (again || tg_gui_session_member_can(k) != 0)) {
                return k;
            }
        }
        if (!again) {
            n = manage_people_run(why, sizeof(why));
        }
    }
    return -1;
}

/* The next page of the recent actions, after those there are. */
static int manage_log_read(tg_gui_state *state)
{
    const tg_mtproto_admin_event *e = 0;
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    char why[48];
    int partial;
    int n;
    int k;

    n = tg_gui_session_admin_log_run(manage.peer, manage.filters,
                                     manage.query, manage.before_hi,
                                     manage.before_lo, why, sizeof(why),
                                     stdout);
    if (n < 0) {
        manage_refused(state, n, why);
        return -1;
    }
    partial = tg_gui_session_admin_log_partial(&hi, &lo);
    for (k = 0; k < n && manage.events < MANAGE_EVENTS; ++k) {
        manage_event *out = &manage_events[manage.events];

        e = tg_gui_session_admin_event(k);
        if (e == 0) {
            break;
        }
        tg_gui_frontend_log_name(out->who, sizeof(out->who), e->actor_hi,
                                 e->actor_lo);
        tg_gui_frontend_log_what(out->what, sizeof(out->what), e);
        tg_gui_session_when_text(e->date, out->when);
        ++manage.events;
        manage.before_hi = e->id_hi;
        manage.before_lo = e->id_lo;
    }
    if (partial && (hi != 0UL || lo != 0UL)) {
        manage.unread = 1;
        manage.before_hi = hi; /* past the one that cannot be shown */
        manage.before_lo = lo;
    }
    manage.more = (partial && (hi != 0UL || lo != 0UL)) ||
                  n >= TG_MTPROTO_ADMIN_LOG_MAX - 1;
    return 0;
}

static void manage_log_forget(void)
{
    manage.events = 0;
    manage.more = 0;
    manage.unread = 0;
    manage.before_hi = manage.before_lo = 0UL;
}

int manage_read(tg_gui_state *state, int page, int step)
{
    const tg_mtproto_chat_settings *s;
    char why[48];
    int n;
    int k;

    if (look_is_page(page)) {
        return look_read(state, page, step);
    }
    state->status[0] = '\0';
    why[0] = '\0';
    switch (page) {
    case MANAGE_MAIN:
        if (step == 0) {
            if (tg_gui_session_chat_settings_read(manage.peer, stdout) != 0) {
                manage_say(state, TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                return -1;
            }
            s = tg_gui_session_chat_settings_now();
            manage_known(!s->channel ? 1 : s->broadcast ? 2 : 0);
            manage.owner = manage.kind == 0 &&
                           tg_gui_session_chat_owner(manage.peer, stdout);
            return 1;
        }
        /* fall through - how many links there are */
    case MANAGE_INVITES:
        if (page == MANAGE_INVITES && step == 1) {
            n = tg_gui_session_links(manage.peer, TG_MTPROTO_LINKS_ADMINS, -1,
                                     -1, why, sizeof(why), stdout);
            manage.whose_n = n < 0 ? 0 : n;
            return 0; /* the links are there all the same */
        }
        n = tg_gui_session_invite_act(manage.peer, TG_GUI_INVITE_LIST, 0, 0UL,
                                      0UL, 0, why, sizeof(why), stdout);
        manage.list = MANAGE_INVITES;
        manage.whose = -1;
        manage.links_n = n < 0 ? 0 : n > MANAGE_LINKS ? MANAGE_LINKS : n;
        manage.links = n < 0 ? -1 : (int)tg_gui_session_invites_total();
        if (manage.links >= 0 && manage.links < n) {
            manage.links = n;
        }
        manage.asking = 0UL;
        for (k = 0; k < n; ++k) {
            const tg_mtproto_invite *inv = tg_gui_session_invite(k);

            manage.asking += inv != 0 ? inv->requested : 0UL;
        }
        if (n < 0 && page == MANAGE_INVITES) {
            manage_refused(state, n, why);
            return -1;
        }
        manage.listed = manage.links < 0 ? 0UL : (unsigned long)manage.links;
        /* the owner sees those of the others; and on the first page the
           rest is of use without them */
        return page == MANAGE_INVITES &&
               tg_gui_session_chat_settings_now()->creator;
    case MANAGE_REVOKED:
    case MANAGE_OTHER:
        n = tg_gui_session_links(manage.peer,
                                 page == MANAGE_REVOKED
                                     ? TG_MTPROTO_LINKS_REVOKED
                                     : TG_MTPROTO_LINKS_LIST,
                                 manage.whose, -1, why, sizeof(why), stdout);
        manage.list = page;
        manage.links_n = n < 0 ? 0 : n > MANAGE_LINKS ? MANAGE_LINKS : n;
        manage.listed = n < 0 ? 0UL : tg_gui_session_invites_total();
        if (n < 0) {
            manage_refused(state, n, why);
        }
        return n < 0 ? -1 : 0;
    case MANAGE_REQUESTS:
    case MANAGE_ADMINS:
    case MANAGE_RESTRICTED:
    case MANAGE_REMOVED:
    case MANAGE_JOINED:
    case MANAGE_MEMBERS:
    case MANAGE_PICK:
        if (page != MANAGE_PICK && page != MANAGE_MEMBERS) {
            manage.seek[0] = '\0';
        }
        manage.filter = page == MANAGE_REQUESTS ? TG_MTPROTO_MEMBERS_REQUESTS
                        : page == MANAGE_JOINED ? TG_MTPROTO_MEMBERS_JOINED
                        : page == MANAGE_PICK || page == MANAGE_MEMBERS
                            ? (manage.seek[0] != '\0'
                                   ? TG_MTPROTO_MEMBERS_SEARCH
                                   : TG_MTPROTO_MEMBERS_RECENT)
                        : page == MANAGE_ADMINS ? TG_MTPROTO_MEMBERS_ADMINS
                        : page == MANAGE_REMOVED
                            ? TG_MTPROTO_MEMBERS_REMOVED
                            : TG_MTPROTO_MEMBERS_RESTRICTED;
        manage.anyone = page == MANAGE_PICK &&
                        manage.pick == MANAGE_RESTRICTED;
        n = manage_people_run(why, sizeof(why));
        manage_people_take(n < 0 ? 0 : n);
        manage.all = n < 0 ? 0UL : tg_gui_session_contacts_total();
        manage.has_me = n >= 0 &&
                        (page == MANAGE_ADMINS ||
                         (page == MANAGE_MEMBERS && manage.seek[0] == '\0')) &&
                        column_self(&manage.me);
        if (n < 0) {
            manage_refused(state, n, why);
        }
        return n < 0 ? -1 : 0;
    case MANAGE_TALK:
        if (manage.kind != 2) { /* the group's channel is known already */
            return 0;
        }
        n = tg_gui_session_discussion_groups(why, sizeof(why), stdout);
        manage.talks = n < 0 ? 0 : n > 100 ? 100 : n;
        if (n < 0) {
            manage_refused(state, n, why);
        }
        return n < 0 ? -1 : 0;
    case MANAGE_LOG:
        return manage_log_read(state);
    default:
        return 0;
    }
}

/* ---- The rows ---- */

/* "Slow mode: off" of the catalogs, as a line and its value. */
static dv_info_row *manage_line(settings *set, int id, int icon,
                                const char *format, const char *value)
{
    char text[160];
    char *at;
    dv_info_row *row;

    tg_locale_format(text, sizeof(text), format, value);
    at = strchr(text, ':');
    if (at != 0) {
        *at++ = '\0';
        at += *at == ' ';
    }
    row = settings_add(set, DV_INFO_LINE, id, icon, text);
    row->on = 1;
    column_plain(row->value, sizeof(row->value), at != 0 ? at : value);
    return row;
}

static void manage_count(dv_info_row *row, unsigned long n)
{
    row->on = 1;
    sprintf(row->value, "%lu", n);
}

/* What this account may do there, the owner everything. */
static int manage_may(unsigned long right)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();

    return s->creator || (s->my_rights & right) != 0UL;
}

/* Who may write and come in, and what they find: the owner's switches,
   each for the groups or channels Telegram has it for. */
static void manage_type_rows(settings *set)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    int kind = manage.kind;
    int open = s->username[0] != '\0';
    char value[48];

    if (kind == 0 && s->full_known && !open && !s->has_linked &&
        !s->has_location && !s->forum &&
        manage_may(TG_MTPROTO_ADMIN_BAN_USERS)) {
        (void)manage_piece(value, sizeof(value),
                           TG_STR(MSG_X_HISTORY_CHOICES), s->hidden_history);
        (void)manage_line(set, MANAGE_HISTORY, DV_ICON_CLOCK,
                          TG_STR(MSG_X_HISTORY_NEW_S), value);
    }
    if (!s->creator) {
        return;
    }
    if (kind == 1) { /* who comes into a basic group finds nothing */
        (void)manage_piece(value, sizeof(value),
                           TG_STR(MSG_X_HISTORY_CHOICES), 1);
        (void)manage_line(set, MANAGE_HISTORY, DV_ICON_CLOCK,
                          TG_STR(MSG_X_HISTORY_NEW_S), value);
    }
    if (kind == 0 && s->has_linked) {
        settings_add(set, DV_INFO_SWITCH, MANAGE_JOIN_SEND, DV_ICON_PEOPLE,
                     TG_STR(MSG_X_ONLY_MEMBERS))
            ->on = s->join_to_send;
    }
    if (kind == 0 ? !s->has_linked || s->join_to_send : kind == 2 && !open) {
        settings_add(set, DV_INFO_SWITCH, MANAGE_APPROVE, DV_ICON_PERSON,
                     kind == 2 ? TG_STR(MSG_X_APPROVE_SUBS)
                               : TG_STR(MSG_X_APPROVE_MEMBERS))
            ->on = s->join_request;
    }
    if (s->chat_known) {
        settings_add(set, DV_INFO_SWITCH, MANAGE_CLOSED, DV_ICON_LOCK,
                     TG_STR(MSG_X_NO_SAVING))
            ->on = s->closed;
    }
}

static void manage_main_rows(settings *set)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    char value[96];
    dv_info_row *row;
    int kind = manage.kind;

    (void)settings_add(set, DV_INFO_LINE, MANAGE_ABOUT, DV_ICON_EDIT,
                       MANAGE_TEXT_ABOUT);
    (void)settings_add(set, DV_INFO_LINE, MANAGE_PICTURE, DV_ICON_PHOTO,
                       MANAGE_TEXT_PICTURE);
    if (!manage.known) {
        return; /* on its way */
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    if (kind != 1 || s->creator) {
        row = settings_add(set, DV_INFO_LINE, MANAGE_NAME, DV_ICON_LOCK,
                           MANAGE_TEXT_TYPE);
        row->on = 1;
        if (s->username[0] != '\0') {
            sprintf(row->value, "t.me/%.40s", s->username);
        } else {
            const char *text = TG_STR(MSG_W_SET_PRIVATE);
            const char *at = strchr(text, ':');

            column_plain(row->value, sizeof(row->value),
                         at != 0 ? at + 1 + (at[1] == ' ') : text);
        }
    }
    manage_type_rows(set);
    if (kind == 2) {
        const char *title = tg_gui_session_chat_linked_title();

        (void)manage_line(set, MANAGE_TALK, DV_ICON_CHATS,
                          TG_STR(MSG_W_SET_DISCUSSION_S),
                          !s->full_known   ? TG_STR(MSG_W_V_NOT_KNOWN)
                          : !s->has_linked ? TG_STR(MSG_W_V_NO_GROUP)
                          : title[0] != '\0' ? title
                                             : TG_STR(MSG_W_V_NOT_KNOWN));
    } else if (s->has_linked) {
        row = settings_add(set, DV_INFO_LINE, MANAGE_TALK, DV_ICON_CHANNEL,
                           TG_STR(MSG_X_LINKED));
        row->on = 1;
        column_plain(row->value, sizeof(row->value),
                     tg_gui_session_chat_linked_title());
    }
    if (!s->reactions_known) {
        column_plain(value, sizeof(value), TG_STR(MSG_W_V_NOT_KNOWN));
    } else if (s->reactions.mode == TG_REACTIONS_ALLOW_ALL) {
        column_plain(value, sizeof(value), TG_STR(MSG_W_V_ALL));
    } else if (s->reactions.mode == TG_REACTIONS_ALLOW_NONE) {
        column_plain(value, sizeof(value), TG_STR(MSG_W_V_NONE));
    } else {
        tg_locale_format(value, sizeof(value), TG_STR(MSG_W_V_D_CHOSEN),
                         s->reactions.count);
    }
    (void)manage_line(set, MANAGE_REACTIONS, DV_ICON_SMILE,
                      TG_STR(MSG_W_SET_REACTIONS_S), value);
    if (kind != 1) {
        (void)settings_add(set, DV_INFO_LINE, LOOK_MAIN, DV_ICON_PHOTO,
                           look_title(LOOK_MAIN));
    }
    if (kind != 2 && s->default_known) {
        int on[TG_GUI_RIGHTS];
        int n = tg_gui_frontend_rights_on(
            s->default_rights, s->forum ? TG_GUI_RIGHTS : TG_GUI_RIGHTS - 1,
            on);
        int allowed = 0;
        int k;

        for (k = 0; k < n; ++k) {
            allowed += on[k];
        }
        row = settings_add(set, DV_INFO_LINE, MANAGE_RIGHTS, DV_ICON_SLIDERS,
                           TG_STR(MSG_W_PERMISSIONS));
        row->on = 1;
        sprintf(row->value, "%d/%d", allowed, n);
    }
    if ((kind == 0 && (manage.owner || s->forum)) ||
        (kind == 1 && s->creator)) {
        settings_add(set, DV_INFO_SWITCH,
                     manage.owner || kind == 1 ? MANAGE_TOPICS : 0,
                     DV_ICON_CHATS, TG_STR(MSG_M_TOPICS))
            ->on = s->forum;
    }
    if ((kind == 0 || (kind == 1 && s->creator)) && s->full_known) {
        tg_gui_frontend_seconds(value, sizeof(value), s->slowmode_seconds);
        (void)manage_line(set, MANAGE_SLOW, DV_ICON_CLOCK,
                          TG_STR(MSG_W_SET_SLOW_S), value);
    }
    if (s->full_known) {
        tg_gui_frontend_seconds(value, sizeof(value), s->ttl_period);
        (void)manage_line(set, MANAGE_TTL, DV_ICON_DELETE,
                          TG_STR(MSG_W_SET_TTL_S), value);
    }
    if (kind == 2) {
        settings_add(set, DV_INFO_SWITCH, MANAGE_SIGN, DV_ICON_NAMED,
                     TG_STR(MSG_W_SIGN_POSTS))
            ->on = s->signatures;
        if (s->signatures) {
            settings_add(set, DV_INFO_SWITCH, MANAGE_SIGN_PROFILE, -1,
                         TG_STR(MSG_W_SIGN_PROFILES))
                ->on = s->signature_profiles;
        }
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    row = settings_add(set, DV_INFO_LINE, MANAGE_INVITES, DV_ICON_LINK,
                       TG_STR(MSG_RQ_INVITE_LINKS));
    if (manage.links >= 0) {
        manage_count(row, (unsigned long)manage.links);
    }
    row = settings_add(set, DV_INFO_LINE, MANAGE_REQUESTS, DV_ICON_PERSON,
                       TG_STR(MSG_RQ_JOIN_REQUESTS));
    if (manage.asking > 0UL) {
        manage_count(row, manage.asking);
    }
    if (kind == 1 || s->lists_members) {
        row = settings_add(set, DV_INFO_LINE, MANAGE_MEMBERS, DV_ICON_PEOPLE,
                           manage_title(MANAGE_MEMBERS));
        if (s->members != 0UL) {
            manage_count(row, s->members);
        }
    }
    if (kind == 1) {
        return; /* Telegram keeps no such lists of a basic group */
    }
    (void)settings_add(set, DV_INFO_LINE, MANAGE_ADMINS, DV_ICON_SHIELD,
                       MANAGE_TEXT_ADMINS);
    if (kind == 0) {
        (void)settings_add(set, DV_INFO_LINE, MANAGE_RESTRICTED, DV_ICON_SILENT,
                           MANAGE_TEXT_RESTRICTED);
    }
    (void)settings_add(set, DV_INFO_LINE, MANAGE_REMOVED, DV_ICON_BLOCK,
                       MANAGE_TEXT_REMOVED);
    (void)settings_add(set, DV_INFO_LINE, MANAGE_LOG, DV_ICON_LATER,
                       TG_STR(MSG_RQ_RECENT_ACTIONS));
}

static void manage_part(char *out, unsigned long size, const char *text)
{
    unsigned long len = (unsigned long)strlen(out);

    if (len + 3UL < size) {
        if (len > 0UL) {
            strcpy(out + len, ", ");
            len += 2UL;
        }
        column_plain(out + len, size - len, text);
    }
}

static dv_info_row *manage_person_row(settings *set, const column_peer *p,
                                      int id);

/* Another admin, with how many links they have. */
static void manage_whose_row(settings *set, int k, int id)
{
    const tg_mtproto_link_admin *a = tg_gui_session_link_admin(k);
    char name[TG_GUI_NAME_MAX];
    column_peer p;

    if (a != 0) {
        tg_gui_driver_text_from_utf8(name, sizeof(name), a->name);
        column_named(&p, name, k);
        p.id_hi = a->id[0];
        p.id_lo = a->id[1];
        sprintf(p.role, "%lu", a->links);
        (void)manage_person_row(set, &p, id);
    }
}

/* What is before the links, and after them. */
static void manage_links_top(settings *set, int page)
{
    if (page == MANAGE_INVITES) {
        (void)settings_add(set, DV_INFO_MORE, MANAGE_NEW_LINK, -1,
                           MANAGE_TEXT_NEW_LINK);
        return;
    }
    if (page == MANAGE_OTHER) {
        manage_whose_row(set, manage.whose, 0);
    } else if (manage.links_n > 0) {
        (void)settings_add(set, DV_INFO_DANGER, MANAGE_LINKS_GONE,
                           DV_ICON_DELETE, TG_STR(MSG_X_LINKS_DELETE));
    }
    if (manage.links_n == 0) {
        (void)settings_add(set, DV_INFO_LINE, 0, -1, TG_STR(MSG_X_LINKS_NONE));
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
}

static void manage_links_end(settings *set, int page)
{
    int k;

    if (page == MANAGE_REVOKED) {
        return;
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_LINE, MANAGE_REVOKED, DV_ICON_DELETE,
                       TG_STR(MSG_X_LINKS_REVOKED));
    if (page == MANAGE_INVITES && manage.whose_n > 0) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                           TG_STR(MSG_X_LINKS_OTHERS));
        for (k = 0; k < manage.whose_n; ++k) {
            manage_whose_row(set, k, MANAGE_WHOSE + k);
        }
    }
}

static void manage_invite_rows(settings *set, int page)
{
    int k;

    manage_links_top(set, page);
    for (k = 0; k < manage.links_n; ++k) {
        const tg_mtproto_invite *inv = tg_gui_session_invite(k);
        char *sub = manage_sub[k];
        unsigned long size = sizeof(manage_sub[0]);
        const char *link;
        char part[64];
        char when[24];

        if (inv == 0) {
            break;
        }
        sub[0] = '\0';
        if (inv->title[0] != '\0') {
            tg_gui_driver_text_from_utf8(part, sizeof(part), inv->title);
            manage_part(sub, size, part);
        }
        if (inv->permanent) {
            manage_part(sub, size, TG_STR(MSG_W_INV_PERMANENT));
        }
        if (inv->usage_limit != 0UL) {
            tg_locale_format(part, sizeof(part),
                             TG_STR(MSG_W_INV_JOINED_LU_OF_LU), inv->usage,
                             inv->usage_limit);
            manage_part(sub, size, part);
        } else if (inv->usage != 0UL) {
            tg_locale_format(part, sizeof(part), TG_STR(MSG_W_INV_JOINED_LU),
                             inv->usage);
            manage_part(sub, size, part);
        }
        if (inv->expire_date != 0UL) {
            tg_gui_session_when_text(inv->expire_date, when);
            tg_locale_format(part, sizeof(part), TG_STR(MSG_W_INV_UNTIL_S),
                             when);
            manage_part(sub, size, part);
        }
        if (inv->request_needed) {
            manage_part(sub, size, TG_STR(MSG_W_INV_ASKS_FIRST));
        }
        if (inv->requested != 0UL) {
            tg_locale_format(part, sizeof(part), TG_STR(MSG_W_INV_LU_ASKING),
                             inv->requested);
            manage_part(sub, size, part);
        }
        link = strncmp(inv->link, "https://", 8) == 0 ? inv->link + 8
                                                      : inv->link;
        settings_add(set, DV_INFO_FIELD, MANAGE_LINK + k, DV_ICON_LINK, link)
            ->sub = sub;
    }
    if (manage.listed > (unsigned long)manage.links_n) {
        char text[48];

        tg_locale_format(text, sizeof(text), TG_STR(MSG_W_AND_LU_MORE),
                         manage.listed - (unsigned long)manage.links_n);
        (void)settings_add(set, DV_INFO_LINE, 0, -1, text);
    }
    manage_links_end(set, page);
}

static dv_info_row *manage_person_row(settings *set, const column_peer *p,
                                      int id)
{
    dv_info_row *row = settings_add(set, DV_INFO_PERSON, id, -1, p->name);

    strcpy(row->initials, p->initials);
    strcpy(row->value, p->role);
    row->color = p->color;
    row->id_hi = p->id_hi;
    row->id_lo = p->id_lo;
    return row;
}

/* The people by name. */
static void manage_seek_row(settings *set)
{
    dv_info_row *row = settings_add(set, DV_INFO_LINE, MANAGE_SEEK,
                                    DV_ICON_SEARCH, MANAGE_TEXT_SEEK);

    row->on = 1;
    column_plain(row->value, sizeof(row->value), manage.seek);
}

/* What is over the members: hidden or not, more of them, and by name. */
static void manage_members_top(settings *set)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();

    if (manage.kind == 0 && manage_may(TG_MTPROTO_ADMIN_BAN_USERS) &&
        (s->hidden_members || s->members >= MANAGE_LARGE)) {
        settings_add(set, DV_INFO_SWITCH, MANAGE_HIDE, DV_ICON_HIDE,
                     TG_STR(MSG_X_HIDE_MEMBERS))
            ->on = s->hidden_members;
    }
    if (manage_may(TG_MTPROTO_ADMIN_INVITE_USERS) ||
        (manage.kind != 2 &&
         (s->default_rights & TG_MTPROTO_BAN_INVITE_USERS) == 0UL)) {
        (void)settings_add(set, DV_INFO_MORE, MANAGE_ADDING, -1,
                           TG_STR(MSG_M_ADD_PEOPLE));
    }
    manage_seek_row(set);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
}

/* Those who are no admins yet, and may be made one from here. */
static void manage_pick_rows(settings *set)
{
    int listed = 0;
    int k;

    manage_seek_row(set);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; k < manage.people_n; ++k) {
        if (manage.may[k]) {
            (void)manage_person_row(set, &manage.people[k],
                                    MANAGE_PERSON + k);
            ++listed;
        }
    }
    if (listed == 0) {
        (void)settings_add(set, DV_INFO_LINE, 0, -1,
                           manage.pick == MANAGE_RESTRICTED
                               ? MANAGE_TEXT_NOBODY
                               : MANAGE_TEXT_ALL_ARE);
    }
    if (manage.pick == MANAGE_RESTRICTED) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        (void)settings_add(set, DV_INFO_LINE, 0, -1,
                           TG_STR(MSG_X_LIMIT_ANYONE));
    }
}

static void manage_qr_rows(settings *set)
{
    settings_add(set, DV_INFO_QR, 0, -1, "")->text = manage.text;
    settings_add(set, DV_INFO_FIELD, MANAGE_COPIED, DV_ICON_LINK, "")->text =
        manage.text;
    (void)settings_add(set, DV_INFO_LINE, MANAGE_COPIED, DV_ICON_COPY,
                       MANAGE_TEXT_COPY_LINK);
}

static void manage_people_rows(settings *set, int page)
{
    int k;

    if (page == MANAGE_ADMINS && manage.kind == 0 && manage_may(~0UL)) {
        settings_add(set, DV_INFO_SWITCH, MANAGE_ANTISPAM, DV_ICON_SHIELD,
                     TG_STR(MSG_X_ANTISPAM))
            ->on = tg_gui_session_chat_settings_now()->antispam;
    }
    if (page == MANAGE_MEMBERS) {
        manage_members_top(set);
    }
    if (page == MANAGE_ADMINS) {
        (void)settings_add(set, DV_INFO_MORE, MANAGE_PICK, -1,
                           MANAGE_TEXT_NEW_ADMIN);
    }
    if (page == MANAGE_RESTRICTED && manage.kind == 0 &&
        manage_may(TG_MTPROTO_ADMIN_BAN_USERS)) {
        (void)settings_add(set, DV_INFO_MORE, MANAGE_LIMIT_NEW, -1,
                           TG_STR(MSG_X_LIMIT_NEW));
    }
    if ((page == MANAGE_ADMINS || page == MANAGE_MEMBERS) && manage.has_me) {
        (void)manage_person_row(set, &manage.me, 0);
    } else if (manage.people_n == 0) {
        (void)settings_add(set, DV_INFO_LINE, 0, -1,
                           page == MANAGE_REQUESTS
                               ? TG_STR(MSG_ST_NO_JOIN_REQUESTS)
                           : page == MANAGE_JOINED
                               ? TG_STR(MSG_X_LINK_NOBODY)
                               : MANAGE_TEXT_NOBODY);
        return;
    }
    if (page == MANAGE_REQUESTS && manage.people_n > 1) {
        char text[48];

        (void)manage_piece(text, sizeof(text), TG_STR(MSG_RQ_JOIN_CHOICES),
                           1);
        (void)settings_add(set, DV_INFO_MORE, MANAGE_ALL_IN, DV_ICON_CHECK,
                           text);
        (void)manage_piece(text, sizeof(text), TG_STR(MSG_RQ_JOIN_CHOICES),
                           2);
        (void)settings_add(set, DV_INFO_DANGER, MANAGE_ALL_OUT, DV_ICON_CLOSE,
                           text);
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    }
    for (k = 0; k < manage.people_n; ++k) {
        (void)manage_person_row(set, &manage.people[k], MANAGE_PERSON + k);
    }
    if (page == MANAGE_MEMBERS && manage.all > (unsigned long)k) {
        char text[48];

        tg_locale_format(text, sizeof(text), TG_STR(MSG_W_AND_LU_MORE),
                         manage.all - (unsigned long)k);
        (void)settings_add(set, DV_INFO_LINE, MANAGE_SEEK, -1, text);
    }
}

/* One of the pieces of a catalog text, as the value of a line. */
static void manage_piece_line(settings *set, int id, const char *label,
                              const char *pieces, int k)
{
    dv_info_row *row = settings_add(set, DV_INFO_LINE, id, -1, label);

    row->on = 1;
    (void)manage_piece(row->value, sizeof(row->value), pieces, k);
}

/* Until when, or the date that was typed. */
static void manage_until_line(settings *set, const char *label,
                              const char *pieces)
{
    dv_info_row *row;

    if (manage.lasts >= 0) {
        manage_piece_line(set, MANAGE_FOR, label, pieces, manage.lasts);
        return;
    }
    row = settings_add(set, DV_INFO_LINE, MANAGE_FOR, -1, label);
    row->on = 1;
    tg_gui_session_when_text(manage.until, row->value);
}

/* A new link, or one as it is changed. */
static void manage_link_rows(settings *set)
{
    const tg_mtproto_invite *inv =
        manage.link >= 0 ? tg_gui_session_invite(manage.link) : 0;
    dv_info_row *row = settings_add(set, DV_INFO_LINE, MANAGE_LINK_NAME, -1,
                                    TG_STR(MSG_X_LINK_NAME));

    row->on = 1;
    strcpy(row->value, manage.name);
    if (inv != 0 && inv->paid) {
        return; /* nothing else can be changed */
    }
    manage_until_line(set, MANAGE_TEXT_FOR,
                      TG_STR(MSG_RQ_INVITE_EXPIRY_CHOICES));
    if (tg_gui_session_chat_settings_now()->username[0] == '\0') {
        settings_add(set, DV_INFO_SWITCH, MANAGE_FIRST, -1, MANAGE_TEXT_FIRST)
            ->on = manage.first;
    }
    if (manage.first) {
        return; /* Telegram takes no limit with it */
    }
    if (manage.most >= 0) {
        manage_piece_line(set, MANAGE_MOST, MANAGE_TEXT_MOST,
                          TG_STR(MSG_RQ_INVITE_LIMIT_CHOICES), manage.most);
        return;
    }
    manage_count(settings_add(set, DV_INFO_LINE, MANAGE_MOST, -1,
                              MANAGE_TEXT_MOST),
                 manage.many);
}

/* What the switches of a person's page are about. */
/* An admin's rights in the order of the page, and where each has a
   meaning. */
#define MANAGE_IN_GROUP 1
#define MANAGE_IN_CHANNEL 2
#define MANAGE_IN_BOTH 3
#define MANAGE_IN_FORUM 4
static const struct {
    unsigned long bit;
    int where;
} manage_admin[MANAGE_ADMIN_RIGHTS] = {
    {TG_MTPROTO_ADMIN_CHANGE_INFO, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_MANAGE_WELCOME, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_POST_MESSAGES, MANAGE_IN_CHANNEL},
    {TG_MTPROTO_ADMIN_EDIT_MESSAGES, MANAGE_IN_CHANNEL},
    {TG_MTPROTO_ADMIN_DELETE_MESSAGES, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_BAN_USERS, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_INVITE_USERS, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_MANAGE_TOPICS, MANAGE_IN_FORUM},
    {TG_MTPROTO_ADMIN_PIN_MESSAGES, MANAGE_IN_GROUP},
    {TG_MTPROTO_ADMIN_POST_STORIES, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_EDIT_STORIES, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_DELETE_STORIES, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_MANAGE_CALL, MANAGE_IN_BOTH},
    {TG_MTPROTO_ADMIN_MANAGE_DIRECT, MANAGE_IN_CHANNEL},
    {TG_MTPROTO_ADMIN_MANAGE_RANKS, MANAGE_IN_GROUP},
    {TG_MTPROTO_ADMIN_ANONYMOUS, MANAGE_IN_GROUP},
    {TG_MTPROTO_ADMIN_ADD_ADMINS, MANAGE_IN_BOTH}};

void manage_admin_page(settings *set, unsigned long mine, unsigned long now,
                       int fresh, int channel, int forum)
{
    int here = channel ? MANAGE_IN_CHANNEL
                       : MANAGE_IN_GROUP | (forum ? MANAGE_IN_FORUM : 0);
    int k;

    manage.switches = 0;
    if (fresh) {
        now = 0UL;
        for (k = 0; k < MANAGE_ADMIN_RIGHTS - 2; ++k) {
            now |= manage_admin[k].where & here ? manage_admin[k].bit : 0UL;
        }
        now &= mine;
    }
    manage.lost = now;
    for (k = 0; k < MANAGE_ADMIN_RIGHTS; ++k) {
        if ((mine & manage_admin[k].bit) != 0UL &&
            (manage_admin[k].where & here) != 0) {
            manage.bits[manage.switches] = manage_admin[k].bit;
            manage.on[manage.switches++] = (now & manage_admin[k].bit) != 0UL;
        }
    }
    set->page = MANAGE_ADMIN;
}

static const char *manage_right_name(unsigned long bit)
{
    return bit == TG_MTPROTO_ADMIN_CHANGE_INFO     ? TG_STR(MSG_W_A_INFO)
           : bit == TG_MTPROTO_ADMIN_MANAGE_WELCOME
               ? TG_STR(MSG_X_A_WELCOME)
           : bit == TG_MTPROTO_ADMIN_MANAGE_TOPICS ? TG_STR(MSG_W_A_TOPICS)
           : bit == TG_MTPROTO_ADMIN_POST_STORIES
               ? TG_STR(MSG_X_A_STORY_POST)
           : bit == TG_MTPROTO_ADMIN_EDIT_STORIES
               ? TG_STR(MSG_X_A_STORY_EDIT)
           : bit == TG_MTPROTO_ADMIN_DELETE_STORIES
               ? TG_STR(MSG_X_A_STORY_DELETE)
           : bit == TG_MTPROTO_ADMIN_MANAGE_DIRECT ? TG_STR(MSG_X_A_DIRECT)
           : bit == TG_MTPROTO_ADMIN_MANAGE_RANKS  ? TG_STR(MSG_X_A_RANKS)
           : bit == TG_MTPROTO_ADMIN_POST_MESSAGES ? TG_STR(MSG_W_A_POST)
           : bit == TG_MTPROTO_ADMIN_EDIT_MESSAGES ? TG_STR(MSG_W_A_EDIT)
           : bit == TG_MTPROTO_ADMIN_DELETE_MESSAGES ? TG_STR(MSG_W_A_DELETE)
           : bit == TG_MTPROTO_ADMIN_BAN_USERS       ? TG_STR(MSG_W_A_BAN)
           : bit == TG_MTPROTO_ADMIN_INVITE_USERS    ? TG_STR(MSG_W_A_INVITE)
           : bit == TG_MTPROTO_ADMIN_PIN_MESSAGES    ? TG_STR(MSG_W_A_PIN)
           : bit == TG_MTPROTO_ADMIN_MANAGE_CALL     ? TG_STR(MSG_W_A_CALLS)
           : bit == TG_MTPROTO_ADMIN_ANONYMOUS       ? TG_STR(MSG_W_A_ANON)
                                                     : TG_STR(MSG_W_A_ADMINS);
}

/* A reaction's own picture before its name. */
static void manage_reaction_row(settings *set, int k)
{
    unsigned long cp = manage.cp[k];
    const char *name = "";
    char utf8[8];
    char text[64];
    int i;

    for (i = 0; i < TG_REACTION_DEFAULTS; ++i) {
        if (tg_reaction_default(i) == cp) {
            name = tg_reaction_name(i);
        }
    }
    for (i = 0; name[0] == '\0' && i < TG_REACTION_STANDARD; ++i) {
        if (tg_reaction_standard(i) == cp) {
            name = tg_reaction_standard_name(i);
        }
    }
    text[0] = '\0';
    memset(utf8, 0, sizeof(utf8));
    if (tg_reaction_encode(cp, utf8)) {
        tg_gui_driver_text_from_utf8(text, 24UL, utf8);
        strcat(text, "  ");
    }
    strncat(text, name, sizeof(text) - strlen(text) - 1U);
    settings_add(set, DV_INFO_SWITCH, MANAGE_SWITCH + k, -1, text)->on =
        manage.on[k];
}

static void manage_log_rows(settings *set)
{
    dv_info_row *row;
    int k;

    row = settings_add(set, DV_INFO_LINE, MANAGE_FIND, DV_ICON_SEARCH,
                       TG_STR(MSG_W_LOG_SEARCH));
    row->on = 1;
    column_plain(row->value, sizeof(row->value), manage.query);
    row = settings_add(set, DV_INFO_LINE, MANAGE_FILTERS, DV_ICON_SLIDERS,
                       TG_STR(MSG_W_LOG_FILTERS));
    row->on = 1;
    column_plain(row->value, sizeof(row->value),
                 manage.filters == 0UL ? TG_STR(MSG_W_V_ALL) : "");
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    if (manage.events == 0) {
        (void)settings_add(set, DV_INFO_LINE, 0, -1,
                           manage.unread ? TG_STR(MSG_W_LOG_UNREADABLE)
                                         : TG_STR(MSG_W_NO_RECENT_ACTIONS));
    }
    for (k = 0; k < manage.events; ++k) {
        manage_event *e = &manage_events[k];

        row = settings_add(set, DV_INFO_HIT, MANAGE_EVENT + k, -1, e->who);
        row->sub = e->what;
        strcpy(row->value, e->when);
    }
    if (manage.more && manage.events < MANAGE_EVENTS) {
        char text[32];

        (void)manage_piece(text, sizeof(text),
                           TG_STR(MSG_RQ_LOG_BUTTONS_MORE), 0);
        (void)settings_add(set, DV_INFO_MORE, MANAGE_OLDER, -1, text);
    }
}

void manage_rows(settings *set, int page)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    char text[TG_GUI_NAME_MAX];
    int k;

    if (look_is_page(page)) {
        look_rows(set, page);
        return;
    }
    switch (page) {
    case MANAGE_RIGHTS:
        for (k = 0; k < manage.switches; ++k) {
            settings_add(set, DV_INFO_SWITCH, MANAGE_SWITCH + k, -1,
                         tg_gui_frontend_right_name(k))
                ->on = manage.on[k];
        }
        break;
    case MANAGE_REACTIONS:
        for (k = 0; k < 3; ++k) {
            static const int mode[3] = {TG_REACTIONS_ALLOW_ALL,
                                        TG_REACTIONS_ALLOW_SOME,
                                        TG_REACTIONS_ALLOW_NONE};

            (void)manage_piece(text, sizeof(text),
                               TG_STR(MSG_RQ_REACTIONS_CHOICES), k);
            strcpy(settings_add(set, DV_INFO_LINE, MANAGE_ALLOW + mode[k],
                                manage.mode == mode[k] ? DV_ICON_CHECK
                                                       : DV_INFO_NO_ICON,
                                text)
                       ->value,
                   "");
        }
        if (manage.mode == TG_REACTIONS_ALLOW_SOME) {
            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
            for (k = 0; k < manage.switches; ++k) {
                manage_reaction_row(set, k);
            }
        }
        if (manage.mode != TG_REACTIONS_ALLOW_NONE && s->broadcast) {
            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
            manage_count(settings_add(set, DV_INFO_LINE, MANAGE_REACTS, -1,
                                      MANAGE_TEXT_REACTS),
                         (unsigned long)manage.reacts);
            settings_add(set, DV_INFO_SWITCH, MANAGE_PAID, -1,
                         MANAGE_TEXT_PAID)
                ->on = manage.paid;
        }
        break;
    case MANAGE_INVITES:
    case MANAGE_REVOKED:
    case MANAGE_OTHER:
        manage_invite_rows(set, page);
        break;
    case MANAGE_NEW_LINK:
        manage_link_rows(set);
        break;
    case MANAGE_REQUESTS:
    case MANAGE_ADMINS:
    case MANAGE_RESTRICTED:
    case MANAGE_REMOVED:
    case MANAGE_JOINED:
    case MANAGE_MEMBERS:
        manage_people_rows(set, page);
        break;
    case MANAGE_LIMITS:
        (void)manage_person_row(set, &manage.who, 0);
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        for (k = 0; k < manage.switches; ++k) {
            settings_add(set, DV_INFO_SWITCH, MANAGE_SWITCH + k, -1,
                         tg_gui_frontend_right_name(k))
                ->on = manage.on[k];
        }
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        manage_until_line(set, MANAGE_TEXT_LIMITS_FOR,
                          TG_STR(MSG_RQ_DAY_WEEK_EVER_CANCEL));
        break;
    case MANAGE_ADMIN:
        (void)manage_person_row(set, &manage.who, 0);
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        for (k = 0; k < manage.switches; ++k) {
            settings_add(set, DV_INFO_SWITCH, MANAGE_SWITCH + k, -1,
                         manage_right_name(manage.bits[k]))
                ->on = manage.on[k];
        }
        if (manage.kind == 0) {
            dv_info_row *row;

            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
            row = settings_add(set, DV_INFO_LINE, MANAGE_TITLE, DV_ICON_EDIT,
                               MANAGE_TEXT_TITLE);
            row->on = 1;
            strcpy(row->value, manage.rank);
        }
        if (manage.gives) {
            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
            (void)settings_add(set, DV_INFO_DANGER, MANAGE_GIVE,
                               DV_ICON_SHIELD, manage_give_name());
        }
        break;
    case MANAGE_TALK:
        if (manage.kind != 2) {
            column_plain(text, sizeof(text),
                         tg_gui_session_chat_linked_title());
            settings_add(set, DV_INFO_FIELD, 0, DV_ICON_CHANNEL, text)->sub =
                TG_STR(MSG_X_LINKED_ABOUT);
            if (manage_may(TG_MTPROTO_ADMIN_PIN_MESSAGES)) {
                (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
                (void)settings_add(set, DV_INFO_DANGER, MANAGE_NO_TALK,
                                   DV_ICON_CLOSE, TG_STR(MSG_X_UNLINK));
            }
            break;
        }
        if (!s->has_linked) {
            (void)settings_add(set, DV_INFO_MORE, MANAGE_NEW_TALK, -1,
                               TG_STR(MSG_X_NEW_TALK));
        }
        if (s->has_linked) {
            (void)settings_add(set, DV_INFO_DANGER, MANAGE_NO_TALK,
                               DV_ICON_CLOSE, TG_STR(MSG_W_V_NO_GROUP));
            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        }
        if (manage.talks == 0) {
            (void)settings_add(set, DV_INFO_LINE, 0, -1,
                               TG_STR(MSG_ST_NO_GROUP_TO_LINK));
        }
        for (k = 0; k < manage.talks; ++k) {
            column_plain(text, sizeof(text),
                         tg_gui_session_discussion_title(k));
            (void)settings_add(set, DV_INFO_LINE, MANAGE_GROUP + k,
                               k == tg_gui_session_discussion_current()
                                   ? DV_ICON_CHECK
                                   : DV_ICON_PEOPLE,
                               text);
        }
        break;
    case MANAGE_PICK:
        manage_pick_rows(set);
        break;
    case MANAGE_QR:
        manage_qr_rows(set);
        break;
    case MANAGE_LOG:
        manage_log_rows(set);
        break;
    case MANAGE_FILTERS:
        for (k = 0; k < manage.switches; ++k) {
            unsigned long bits;

            settings_add(set, DV_INFO_SWITCH, MANAGE_SWITCH + k, -1,
                         tg_gui_frontend_log_filter(k, &bits))
                ->on = manage.on[k];
        }
        break;
    default:
        manage_main_rows(set);
        break;
    }
}

/* ---- What they do ---- */

/* A setting to Telegram; all of them are then read again. */
static int manage_set(settings *set, tg_gui_state *state, int what,
                      unsigned long value, const char *text,
                      const tg_reactions_allowed *reactions)
{
    char why[48];
    int rc = tg_gui_session_chat_settings_set(manage.peer, what, value, text,
                                              reactions, why, sizeof(why),
                                              stdout);

    if (rc != 0) {
        tg_gui_frontend_setting_refusal(state->status, sizeof(state->status),
                                        rc, why);
        return MANAGE_DONE;
    }
    set->page = MANAGE_MAIN;
    return MANAGE_READ;
}

/* One of the switches: the settings there are take it by themselves. */
static int manage_switch(tg_gui_state *state, int what, unsigned long value)
{
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_chat_settings_set(manage.peer,
                                          TG_GUI_SET_SWITCH + what, value, "",
                                          0, why, sizeof(why), stdout);
    if (rc != 0) {
        tg_gui_frontend_setting_refusal(state->status, sizeof(state->status),
                                        rc, why);
    }
    return MANAGE_DONE;
}

static void manage_reactions_begin(void)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    int some = s->reactions.mode == TG_REACTIONS_ALLOW_SOME;
    int n = 0;
    int k;
    int i;

    manage.mode = s->reactions.mode;
    manage.reacts = s->reactions.most > 0 ? s->reactions.most
                                          : TG_REACTION_POST_MAX;
    manage.paid = s->reactions.paid == 2;
    for (k = 0; some && k < s->reactions.count && n < MANAGE_SWITCHES; ++k) {
        manage.cp[n] = s->reactions.cps[k];
        manage.on[n++] = 1;
    }
    for (k = 0; k < TG_REACTION_DEFAULTS && n < MANAGE_SWITCHES; ++k) {
        for (i = 0; i < n && manage.cp[i] != tg_reaction_default(k); ++i) {
        }
        if (i == n) {
            manage.cp[n] = tg_reaction_default(k);
            manage.on[n++] = !some;
        }
    }
    manage.switches = n;
}

static void manage_filters_begin(void)
{
    int k;

    manage.switches = TG_GUI_LOG_FILTERS;
    for (k = 0; k < TG_GUI_LOG_FILTERS; ++k) {
        unsigned long bits;

        (void)tg_gui_frontend_log_filter(k, &bits);
        manage.on[k] = manage.filters == 0UL || (manage.filters & bits) != 0UL;
    }
}

/* What may be done to a person of the page. */
static const struct {
    int flag;
} manage_acts[] = {{TG_GUI_MEMBER_ACCEPT},   {TG_GUI_MEMBER_DECLINE},
                   {TG_GUI_MEMBER_PROMOTE},  {TG_GUI_MEMBER_DISMISS},
                   {TG_GUI_MEMBER_TAG},      {TG_GUI_MEMBER_RESTRICT},
                   {TG_GUI_MEMBER_UNBAN},    {TG_GUI_MEMBER_BAN},
                   {TG_GUI_MEMBER_REMOVE}};
#define MANAGE_ACTS ((int)(sizeof(manage_acts) / sizeof(manage_acts[0])))
static int manage_offered[SETTINGS_CHOICES];

static const char *manage_act_name(int flag, int can)
{
    switch (flag) {
    case TG_GUI_MEMBER_ACCEPT: return TG_STR(MSG_G_MEMBER_ACCEPT);
    case TG_GUI_MEMBER_DECLINE: return TG_STR(MSG_G_MEMBER_DECLINE);
    case TG_GUI_MEMBER_PROMOTE:
        return (can & TG_GUI_MEMBER_DISMISS) != 0
                   ? TG_STR(MSG_G_MEMBER_ADMIN_RIGHTS)
                   : TG_STR(MSG_G_MEMBER_MAKE_ADMIN);
    case TG_GUI_MEMBER_DISMISS: return TG_STR(MSG_G_MEMBER_DISMISS);
    case TG_GUI_MEMBER_TAG: return TG_STR(MSG_G_MEMBER_TAG);
    case TG_GUI_MEMBER_RESTRICT: return TG_STR(MSG_G_MEMBER_RESTRICT);
    case TG_GUI_MEMBER_UNBAN:
        return manage.filter == TG_MTPROTO_MEMBERS_REMOVED
                   ? TG_STR(MSG_G_MEMBER_LET_BACK)
                   : TG_STR(MSG_G_MEMBER_LIFT);
    case TG_GUI_MEMBER_BAN: return TG_STR(MSG_G_MEMBER_BAN);
    default: return TG_STR(MSG_G_MEMBER_REMOVE);
    }
}

static int manage_person(settings *set, tg_gui_state *state, int k)
{
    int row = manage_find(&manage.people[k]);
    int can = row < 0 ? 0 : tg_gui_session_member_can(row);
    int i;

    if (row < 0) {
        manage_say(state, MANAGE_TEXT_GONE);
        return MANAGE_DONE;
    }
    set->choices = 0;
    set->now = -1;
    set->id = MANAGE_PERSON + k;
    for (i = 0; i < MANAGE_ACTS && set->choices < SETTINGS_CHOICES; ++i) {
        if ((can & manage_acts[i].flag) != 0) {
            manage_offered[set->choices] = manage_acts[i].flag;
            column_plain(set->choice[set->choices++], sizeof(set->choice[0]),
                         manage_act_name(manage_acts[i].flag, can));
        }
    }
    return set->choices > 0 ? MANAGE_CHOOSE : MANAGE_DONE;
}

/* The change is sent; the page is read again after it. */
static int manage_act(settings *set, tg_gui_state *state, int flag,
                      unsigned long rights, unsigned long seconds,
                      const char *rank)
{
    char why[48];
    int row = manage_find(&manage.who);
    int rc;

    if (row < 0) {
        manage_say(state, MANAGE_TEXT_GONE);
        return MANAGE_DONE;
    }
    why[0] = '\0';
    rc = tg_gui_session_member_act(row, flag, rights, seconds, rank, why,
                                   sizeof(why), stdout);
    if (rc != 0) {
        tg_gui_frontend_chat_refusal(state->status, sizeof(state->status), rc,
                                     why);
        return MANAGE_DONE;
    }
    if (manage.from == 0) { /* asked in the column: said there */
        tg_locale_format(state->status, sizeof(state->status),
                         flag == TG_GUI_MEMBER_PROMOTE
                             ? TG_STR(MSG_ST_S_IS_AN_ADMIN)
                         : flag == TG_GUI_MEMBER_RESTRICT
                             ? TG_STR(MSG_ST_S_IS_RESTRICTED)
                             : TG_STR(MSG_ST_S_HAS_NO_LIMITS),
                         manage.who.name);
        return MANAGE_LEAVE;
    }
    set->page = manage.from == MANAGE_PICK ? manage.pick : manage.from;
    return MANAGE_READ;
}

/* The switches of a person's page, from what they may do now. */
static int manage_person_page(settings *set, tg_gui_state *state, int flag)
{
    char rank[64];
    unsigned long now = 0UL;
    int row = manage_find(&manage.who);
    int fresh;

    if (row < 0) {
        manage_say(state, MANAGE_TEXT_GONE);
        return MANAGE_DONE;
    }
    rank[0] = '\0';
    if (tg_gui_session_member_rights(row, &now, rank, sizeof(rank), stdout) !=
        0) {
        manage_say(state, TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return MANAGE_DONE;
    }
    sprintf(manage.rank, "%.16s", rank);
    manage.switches = 0;
    if (flag == TG_GUI_MEMBER_RESTRICT) {
        manage.switches =
            tg_gui_frontend_rights_on(now, TG_GUI_RIGHTS_SEND, manage.on);
        manage.lasts = 2; /* until they are lifted */
        set->page = MANAGE_LIMITS;
        return MANAGE_PAGE;
    }
    manage.gives =
        (tg_gui_session_member_can(row) & TG_GUI_MEMBER_DISMISS) != 0 &&
        tg_gui_session_give_may(manage.peer, row, stdout);
    fresh = (tg_gui_session_member_can(row) & TG_GUI_MEMBER_DISMISS) == 0;
    if (fresh) {
        manage.rank[0] = '\0';
    }
    manage_admin_page(set, tg_gui_session_members_my_rights(), now, fresh,
                      tg_gui_session_members_broadcast(),
                      tg_gui_session_chat_settings_now()->forum ||
                          tg_gui_session_forum_open());
    return MANAGE_PAGE;
}

static int manage_ask(settings *set, int id, const char *answers)
{
    set->id = id;
    sprintf(set->answers, "%.63s", answers);
    return MANAGE_ASK;
}

/* What may be done with a link, in the order of the menu. */
#define MANAGE_DO_COPY 1
#define MANAGE_DO_SHARE 2
#define MANAGE_DO_QR 3
#define MANAGE_DO_EDIT 4
#define MANAGE_DO_JOINED 5
#define MANAGE_DO_REVOKE 6
#define MANAGE_DO_DELETE 7

static void manage_link_offer(settings *set, int what, const char *text)
{
    manage_offered[set->choices] = what;
    SETTINGS_PUT(set->choice[set->choices], text);
    ++set->choices;
}

static int manage_link_menu(settings *set, int id)
{
    const tg_mtproto_invite *inv = tg_gui_session_invite(id - MANAGE_LINK);
    char text[48];

    if (inv == 0) {
        return MANAGE_DONE;
    }
    set->choices = 0;
    set->now = -1;
    set->id = id;
    if (!inv->revoked) {
        manage_link_offer(set, MANAGE_DO_COPY, MANAGE_TEXT_COPY_LINK);
        manage_link_offer(set, MANAGE_DO_SHARE, TG_STR(MSG_X_LINK_SHARE));
        manage_link_offer(set, MANAGE_DO_QR, MANAGE_TEXT_QR);
        if (!inv->permanent) {
            manage_link_offer(set, MANAGE_DO_EDIT, TG_STR(MSG_X_LINK_EDIT));
        }
    }
    if (inv->usage != 0UL) {
        manage_link_offer(set, MANAGE_DO_JOINED, TG_STR(MSG_X_LINK_JOINED));
    }
    if (inv->revoked) {
        manage_link_offer(set, MANAGE_DO_DELETE, TG_STR(MSG_M_DELETE_LINK));
    } else {
        (void)manage_piece(text, sizeof(text), TG_STR(MSG_RQ_REVOKE_CANCEL),
                           0);
        manage_link_offer(set, MANAGE_DO_REVOKE, text);
    }
    return MANAGE_CHOOSE;
}

/* The page of a new link, or of link k as it is now. */
static int manage_link_page(settings *set, int k)
{
    const tg_mtproto_invite *inv = k >= 0 ? tg_gui_session_invite(k) : 0;

    manage.link = inv != 0 ? k : -1;
    manage.lasts = manage.most = manage.first = manage.named = 0;
    manage.name[0] = '\0';
    if (inv != 0) {
        tg_gui_driver_text_from_utf8(manage.name, sizeof(manage.name),
                                     inv->title);
        manage.until = inv->expire_date;
        manage.lasts = inv->expire_date != 0UL ? -1 : 0;
        manage.many = inv->usage_limit;
        for (manage.most = 3;
             manage.most >= 0 && manage_link_most[manage.most] != manage.many;
             --manage.most) {
        }
        manage.first = inv->request_needed;
    }
    set->page = MANAGE_NEW_LINK;
    return MANAGE_PAGE;
}

int manage_do(settings *set, tg_gui_state *state, int id)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    int k;

    if (id >= LOOK_MAIN && id <= LOOK_LAST) {
        if (id == LOOK_MAIN) {
            look_begin(manage.peer);
        }
        manage.field = id;
        return look_do(set, state, id);
    }
    state->status[0] = '\0';
    if (id >= MANAGE_EVENT && id < MANAGE_EVENT + manage.events) {
        const manage_event *e = &manage_events[id - MANAGE_EVENT];

        sprintf(set->ask, "%s\n%s\n\n%s", e->when, e->who, e->what);
        return manage_ask(set, id, TG_STR(MSG_RQ_OK));
    }
    if (id >= MANAGE_PERSON && id < MANAGE_PERSON + manage.people_n) {
        if (set->page == MANAGE_PICK) {
            manage.who = manage.people[id - MANAGE_PERSON];
            manage.from = MANAGE_PICK;
            return manage_person_page(set, state,
                                      manage.pick == MANAGE_RESTRICTED
                                          ? TG_GUI_MEMBER_RESTRICT
                                          : TG_GUI_MEMBER_PROMOTE);
        }
        return manage_person(set, state, id - MANAGE_PERSON);
    }
    if (id >= MANAGE_GROUP && id < MANAGE_GROUP + manage.talks) {
        if (id - MANAGE_GROUP == tg_gui_session_discussion_current()) {
            return MANAGE_DONE;
        }
        tg_locale_format(set->ask, sizeof(set->ask), MANAGE_TEXT_TALK,
                tg_gui_session_discussion_title(id - MANAGE_GROUP));
        return manage_ask(set, id, MANAGE_TEXT_TALK_ANSWERS);
    }
    if (id >= MANAGE_LINK && id < MANAGE_LINK + manage.links_n) {
        return manage_link_menu(set, id);
    }
    if (id >= MANAGE_WHOSE && id < MANAGE_WHOSE + manage.whose_n) {
        manage.whose = id - MANAGE_WHOSE;
        manage.links_n = 0;
        set->page = MANAGE_OTHER;
        return MANAGE_READ;
    }
    if (id >= MANAGE_SWITCH && id < MANAGE_SWITCH + manage.switches) {
        manage.on[id - MANAGE_SWITCH] = !manage.on[id - MANAGE_SWITCH];
        return MANAGE_DONE;
    }
    if (id >= MANAGE_ALLOW && id <= MANAGE_ALLOW + TG_REACTIONS_ALLOW_SOME) {
        manage.mode = id - MANAGE_ALLOW;
        return MANAGE_DONE;
    }
    if (manage.kind == 1 && (id == MANAGE_NAME || id == MANAGE_HISTORY ||
                             id == MANAGE_TOPICS || id == MANAGE_SLOW)) {
        manage.grows = id;
        SETTINGS_PUT(set->ask, TG_STR(MSG_X_GROW_ASK));
        return manage_ask(set, MANAGE_GROW, TG_STR(MSG_X_GROW_ANSWERS));
    }
    switch (id) {
    case MANAGE_ABOUT:
        return MANAGE_FORM_ABOUT;
    case MANAGE_PICTURE:
        return manage_pieces(set, id,
                             TG_STR(MSG_RQ_NEW_BEFORE_TAKE_AWAY_CANCEL), -1);
    case MANAGE_NAME:
    case MANAGE_TITLE:
    case MANAGE_FIND:
    case MANAGE_SEEK:
    case MANAGE_LINK_NAME:
    case MANAGE_NEW_TALK:
        manage.field = id;
        return MANAGE_FORM;
    case MANAGE_RIGHTS:
        manage.lost = s->default_rights;
        manage.switches = tg_gui_frontend_rights_on(
            manage.lost, s->forum ? TG_GUI_RIGHTS : TG_GUI_RIGHTS - 1,
            manage.on);
        set->page = id;
        return MANAGE_PAGE;
    case MANAGE_REACTIONS:
        manage_reactions_begin();
        set->page = id;
        return MANAGE_PAGE;
    case MANAGE_FILTERS:
        manage_filters_begin();
        set->page = id;
        return MANAGE_PAGE;
    case MANAGE_NEW_LINK:
        return manage_link_page(set, -1);
    case MANAGE_REVOKED:
        manage.links_n = 0;
        set->page = id;
        return MANAGE_READ;
    case MANAGE_LINKS_GONE:
        SETTINGS_PUT(set->ask, TG_STR(MSG_X_LINKS_DELETE_ASK));
        return manage_ask(set, id, TG_STR(MSG_RQ_DELETE_CANCEL));
    case MANAGE_LOG:
        manage.filters = 0UL;
        manage.query[0] = '\0';
        manage_log_forget();
        set->page = id;
        return MANAGE_READ;
    case MANAGE_OLDER:
        (void)manage_log_read(state);
        return MANAGE_DONE;
    case MANAGE_COPIED:
        return MANAGE_COPY;
    case MANAGE_ADDING:
        return MANAGE_ADD;
    case MANAGE_GIVE:
        tg_locale_format(set->ask, sizeof(set->ask), TG_STR(MSG_X_GIVE_ASK_S),
                         manage.who.name);
        return manage_ask(set, id, TG_STR(MSG_X_GIVE_ANSWERS));
    case MANAGE_PICK:
    case MANAGE_LIMIT_NEW:
    case MANAGE_REQUESTS:
    case MANAGE_ADMINS:
    case MANAGE_RESTRICTED:
    case MANAGE_REMOVED:
    case MANAGE_MEMBERS:
        manage.seek[0] = '\0';
        manage.people_n = 0;
        if (id == MANAGE_PICK || id == MANAGE_LIMIT_NEW) {
            manage.pick = id == MANAGE_PICK ? MANAGE_ADMINS
                                            : MANAGE_RESTRICTED;
            id = MANAGE_PICK;
        }
        set->page = id;
        return MANAGE_READ;
    case MANAGE_INVITES:
    case MANAGE_TALK:
        manage.talks = 0;
        set->page = id;
        return MANAGE_READ;
    case MANAGE_SIGN:
        return manage_set(set, state, TG_GUI_SET_SIGNATURES,
                          s->signatures ? 0UL
                          : s->signature_profiles ? 3UL
                                                  : 1UL,
                          "", 0);
    case MANAGE_TOPICS:
        k = manage_set(set, state, TG_GUI_SET_FORUM, s->forum ? 0UL : 1UL,
                       "", 0);
        manage.turned = k == MANAGE_READ;
        return k;
    case MANAGE_SIGN_PROFILE:
        return manage_set(set, state, TG_GUI_SET_SIGNATURES,
                          s->signature_profiles ? 1UL : 3UL, "", 0);
    case MANAGE_HISTORY:
        return manage_pieces(set, id, TG_STR(MSG_X_HISTORY_CHOICES),
                             s->hidden_history);
    case MANAGE_CLOSED:
        return manage_switch(state, TG_MTPROTO_SWITCH_CLOSED,
                             s->closed ? 0UL : 1UL);
    case MANAGE_JOIN_SEND:
        return manage_switch(state, TG_MTPROTO_SWITCH_JOIN_TO_SEND,
                             s->join_to_send ? 0UL : 1UL);
    case MANAGE_APPROVE:
        if (!s->join_request && manage.links > 0) {
            SETTINGS_PUT(set->ask, TG_STR(MSG_X_APPROVE_LINKS));
            return manage_ask(set, id, TG_STR(MSG_X_APPROVE_LINKS_ANSWERS));
        }
        return manage_switch(state, TG_MTPROTO_SWITCH_JOIN_REQUEST,
                             s->join_request ? 0UL : 1UL);
    case MANAGE_HIDE:
    case MANAGE_ANTISPAM:
        k = id == MANAGE_HIDE ? s->hidden_members : s->antispam;
        if (!k && s->members < MANAGE_LARGE) {
            manage_say(state, TG_STR(MSG_ST_X_FEW_MEMBERS));
            return MANAGE_DONE;
        }
        return manage_switch(state,
                             id == MANAGE_HIDE ? TG_MTPROTO_SWITCH_MEMBERS
                                               : TG_MTPROTO_SWITCH_ANTISPAM,
                             k ? 0UL : 1UL);
    case MANAGE_SLOW:
        for (k = 6; k >= 0 && manage_slow[k] != s->slowmode_seconds; --k) {
        }
        return manage_pieces(set, id, TG_STR(MSG_RQ_SLOW_MODE_CHOICES), k);
    case MANAGE_TTL:
        for (k = 3; k >= 0 && manage_ttl[k] != s->ttl_period; --k) {
        }
        (void)manage_pieces(set, id, TG_STR(MSG_RQ_AUTO_DELETE_CHOICES),
                            k < 0 ? 4 : k);
        SETTINGS_PUT(set->choice[4], TG_STR(MSG_X_OTHER_TIME));
        set->choices = 5;
        return MANAGE_CHOOSE;
    case MANAGE_FOR:
        return manage_pieces_or(set, id,
                                set->page == MANAGE_LIMITS
                                    ? TG_STR(MSG_RQ_DAY_WEEK_EVER_CANCEL)
                                    : TG_STR(MSG_RQ_INVITE_EXPIRY_CHOICES),
                                manage.lasts, TG_STR(MSG_X_OTHER_DATE));
    case MANAGE_MOST:
        return manage_pieces_or(set, id, TG_STR(MSG_RQ_INVITE_LIMIT_CHOICES),
                                manage.most, TG_STR(MSG_X_OTHER_NUMBER));
    case MANAGE_FIRST:
        manage.first = !manage.first;
        return MANAGE_DONE;
    case MANAGE_REACTS:
        for (k = 0; k < TG_REACTION_POST_MAX; ++k) {
            sprintf(set->choice[k], "%d", k + 1);
        }
        set->choices = TG_REACTION_POST_MAX;
        set->now = manage.reacts - 1;
        set->id = id;
        return MANAGE_CHOOSE;
    case MANAGE_PAID:
        manage.paid = !manage.paid;
        return MANAGE_DONE;
    case MANAGE_ALL_IN:
    case MANAGE_ALL_OUT: {
        char name[TG_GUI_NAME_MAX];

        name[0] = '\0';
        (void)tg_gui_session_chat_can_edit(manage.peer, name, sizeof(name));
        tg_locale_format(set->ask, sizeof(set->ask),
                         id == MANAGE_ALL_IN ? TG_STR(MSG_W_ACCEPT_ALL_S)
                                             : TG_STR(MSG_W_DECLINE_ALL_S),
                         name);
        return manage_ask(set, id,
                          id == MANAGE_ALL_IN
                              ? TG_STR(MSG_RQ_ACCEPT_ALL_CANCEL)
                              : TG_STR(MSG_RQ_DECLINE_ALL_CANCEL));
    }
    case MANAGE_NO_TALK:
        SETTINGS_PUT(set->ask, manage.kind == 2 ? MANAGE_TEXT_NO_TALK
                                                : TG_STR(MSG_X_UNLINK_ASK));
        return manage_ask(set, id, MANAGE_TEXT_NO_TALK_ANSWERS);
    default:
        return MANAGE_DONE;
    }
}

/* What was chosen for person k of the page. */
int manage_member(settings *set, tg_gui_state *state, unsigned long peer,
                  const column_peer *who, int listed, int flag)
{
    manage_begin(set, peer);
    manage.kind = tg_gui_session_members_broadcast() ? 2 : 0;
    manage.filter = TG_MTPROTO_MEMBERS_RECENT;
    manage.people_n = listed;
    manage.who = *who;
    manage.from = 0;
    return manage_person_page(set, state, flag);
}

static int manage_person_chose(settings *set, tg_gui_state *state, int k,
                               int flag)
{
    char group[TG_GUI_NAME_MAX];

    manage.who = manage.people[k];
    manage.from = set->page;
    group[0] = '\0';
    (void)tg_gui_session_chat_can_edit(manage.peer, group, sizeof(group));
    switch (flag) {
    case TG_GUI_MEMBER_PROMOTE:
    case TG_GUI_MEMBER_RESTRICT:
        return manage_person_page(set, state, flag);
    case TG_GUI_MEMBER_TAG:
        manage.field = MANAGE_TAG;
        return MANAGE_FORM;
    case TG_GUI_MEMBER_DISMISS:
        tg_locale_format(set->ask, sizeof(set->ask),
                         TG_STR(MSG_W_TAKE_ADMIN_FROM_S), manage.who.name);
        return manage_ask(set, flag, TG_STR(MSG_RQ_DISMISS_CANCEL));
    case TG_GUI_MEMBER_BAN:
        tg_locale_format(set->ask, sizeof(set->ask),
                         TG_STR(MSG_W_KEEP_S_OUT_OF_S), manage.who.name,
                         group);
        return manage_ask(set, flag, TG_STR(MSG_RQ_DAY_WEEK_MONTH_CANCEL));
    case TG_GUI_MEMBER_REMOVE:
        tg_locale_format(set->ask, sizeof(set->ask),
                         TG_STR(MSG_W_REMOVE_S_FROM_S), manage.who.name,
                         group);
        return manage_ask(set, flag, TG_STR(MSG_RQ_REMOVE_CANCEL));
    default: /* let in, turned away, or free again: at once */
        return manage_act(set, state, flag, 0UL, 0UL, "");
    }
}

int manage_choose(settings *set, tg_gui_state *state, int k)
{
    char why[48];
    int id = set->id;
    int rc;

    state->status[0] = '\0';
    if (k < 0 || k >= set->choices) {
        return MANAGE_DONE;
    }
    if (id >= MANAGE_PERSON && id < MANAGE_PERSON + manage.people_n) {
        return manage_person_chose(set, state, id - MANAGE_PERSON,
                                   manage_offered[k]);
    }
    if (id >= MANAGE_LINK && id < MANAGE_LINK + manage.links_n) {
        const tg_mtproto_invite *inv =
            tg_gui_session_invite(id - MANAGE_LINK);

        if (inv == 0) {
            return MANAGE_DONE;
        }
        sprintf(manage.text, "%.79s", inv->link);
        switch (manage_offered[k]) {
        case MANAGE_DO_COPY:
            return MANAGE_COPY;
        case MANAGE_DO_SHARE:
            return MANAGE_SHARE;
        case MANAGE_DO_QR:
            set->page = MANAGE_QR;
            return MANAGE_PAGE;
        case MANAGE_DO_EDIT:
            return manage_link_page(set, id - MANAGE_LINK);
        case MANAGE_DO_JOINED:
            manage.people_n = 0;
            set->page = MANAGE_JOINED;
            return MANAGE_READ;
        case MANAGE_DO_DELETE:
            tg_locale_format(set->ask, sizeof(set->ask),
                             TG_STR(MSG_X_LINK_DELETE_ASK_S), manage.text);
            return manage_ask(set, id, TG_STR(MSG_RQ_DELETE_CANCEL));
        default:
            tg_locale_format(set->ask, sizeof(set->ask),
                             TG_STR(MSG_W_REVOKE_S), manage.text);
            return manage_ask(set, id, TG_STR(MSG_RQ_REVOKE_CANCEL));
        }
    }
    switch (id) {
    case MANAGE_PICTURE:
        if (k == 0) {
            return MANAGE_FILE;
        }
        why[0] = '\0';
        rc = k == 1 ? tg_gui_session_chat_photo_before(manage.peer, why,
                                                       sizeof(why), stdout)
                    : tg_gui_session_chat_edit(manage.peer, 3, 0, why,
                                               sizeof(why), stdout);
        if (rc == 0) {
            manage_say(state, k == 1 ? TG_STR(MSG_ST_PICTURE_PUT_BACK)
                                     : TG_STR(MSG_ST_PICTURE_TAKEN_AWAY));
        } else if (rc == 4) {
            manage_say(state, TG_STR(MSG_ST_NO_PICTURE_BEFORE));
        } else {
            tg_gui_frontend_chat_refusal(state->status, sizeof(state->status),
                                         rc, why);
        }
        return MANAGE_DONE;
    case MANAGE_SLOW:
        return k == set->now || k >= 7
                   ? MANAGE_DONE
                   : manage_set(set, state, TG_GUI_SET_SLOW, manage_slow[k],
                                "", 0);
    case MANAGE_HISTORY:
        return k == set->now || k >= 2
                   ? MANAGE_DONE
                   : manage_switch(state, TG_MTPROTO_SWITCH_HISTORY,
                                   (unsigned long)k);
    case MANAGE_TTL:
        if (k == 4) {
            manage.field = MANAGE_TTL;
            return MANAGE_FORM;
        }
        return k == set->now || k >= 4
                   ? MANAGE_DONE
                   : manage_set(set, state, TG_GUI_SET_TTL, manage_ttl[k], "",
                                0);
    case MANAGE_FOR:
    case MANAGE_MOST:
        if (k == set->choices - 1) {
            manage.field = id == MANAGE_FOR ? MANAGE_UNTIL : MANAGE_MANY;
            return MANAGE_FORM;
        }
        *(id == MANAGE_FOR ? &manage.lasts : &manage.most) = k;
        return MANAGE_DONE;
    case MANAGE_REACTS:
        manage.reacts = k + 1;
        return MANAGE_DONE;
    default:
        return MANAGE_DONE;
    }
}

const char *manage_give_name(void)
{
    return manage.kind == 2 ? TG_STR(MSG_X_GIVE_CHANNEL)
                            : TG_STR(MSG_X_GIVE_GROUP);
}

int manage_give_words(settings *set, const char *why)
{
    if (strncmp(why, "PASSWORD_MISSING", 16) != 0 &&
        strncmp(why, "PASSWORD_TOO_FRESH", 18) != 0 &&
        strncmp(why, "SESSION_TOO_FRESH", 17) != 0) {
        return 0;
    }
    SETTINGS_PUT(set->ask, TG_STR(MSG_X_GIVE_WHEN));
    return 1;
}

int manage_give(settings *set, tg_gui_state *state, const char *password)
{
    char why[48];
    int row = manage_find(&manage.who);
    int rc;

    state->status[0] = '\0';
    set->ask[0] = '\0';
    if (row < 0) {
        manage_say(state, MANAGE_TEXT_GONE);
        return -1;
    }
    why[0] = '\0';
    rc = tg_gui_session_give(manage.peer, row, password, why, sizeof(why),
                             stdout);
    if (rc == 3) {
        manage_say(state, TG_STR(MSG_ST_2FA_UNKNOWN));
    } else if (rc == 1) {
        manage_say(state, TG_STR(MSG_ST_2FA_WRONG));
    } else if (rc != 0 && (rc != -2 || !manage_give_words(set, why))) {
        manage_refused(state, rc, why);
    }
    if (rc == 0 && password != 0) {
        manage.owner = manage.gives = 0;
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_X_GIVE_DONE_S), manage.who.name);
        manage.people_n = 0;
        set->page = MANAGE_ADMINS;
    }
    return rc;
}

/* The group becomes a supergroup, and what was asked for is done if it says
   itself what: the rest is on the page, which is the new one's now. */
static int manage_grow(settings *set, tg_gui_state *state)
{
    unsigned long now;
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_migrate(manage.peer, &now, why, sizeof(why), stdout);
    if (rc > 0) {
        manage_say(state, TG_STR(MSG_ST_MADE_NOT_OPENED));
        return MANAGE_LEAVE;
    }
    if (rc != 0) {
        manage_refused(state, rc, why);
        return MANAGE_DONE;
    }
    manage.peer = now;
    manage.turned = 1;
    manage_known(0);
    if (manage.grows == MANAGE_HISTORY) {
        (void)manage_switch(state, TG_MTPROTO_SWITCH_HISTORY, 0UL);
    } else if (manage.grows == MANAGE_TOPICS) {
        (void)manage_set(set, state, TG_GUI_SET_FORUM, 1UL, "", 0);
    }
    set->page = MANAGE_MAIN;
    return MANAGE_READ;
}

int manage_yes(settings *set, tg_gui_state *state, int pick)
{
    char why[48];
    int id = set->id;
    int rc;

    state->status[0] = '\0';
    why[0] = '\0';
    if (pick < 1 || (id >= MANAGE_EVENT && id <= MANAGE_LAST)) {
        return MANAGE_DONE;
    }
    if (id >= MANAGE_GROUP && id < MANAGE_GROUP + manage.talks) {
        return manage_set(set, state, TG_GUI_SET_DISCUSSION,
                          (unsigned long)(id - MANAGE_GROUP) + 1UL, "", 0);
    }
    if (id >= MANAGE_LINK && id < MANAGE_LINK + manage.links_n) {
        rc = set->page == MANAGE_REVOKED
                 ? tg_gui_session_links(manage.peer, TG_MTPROTO_LINKS_DELETE,
                                        manage.whose, id - MANAGE_LINK, why,
                                        sizeof(why), stdout)
                 : tg_gui_session_invite_act(
                       manage.peer, TG_GUI_INVITE_REVOKE, id - MANAGE_LINK,
                       0UL, 0UL, 0, why, sizeof(why), stdout);
        if (rc != 0) {
            manage_refused(state, rc, why);
            return MANAGE_DONE;
        }
        return MANAGE_READ;
    }
    switch (id) {
    case MANAGE_GROW:
        return manage_grow(set, state);
    case MANAGE_GIVE:
        if (manage_give(set, state, 0) == 0) {
            return MANAGE_SECRET;
        }
        return set->ask[0] != '\0' ? manage_ask(set, 0, TG_STR(MSG_RQ_OK))
                                   : MANAGE_DONE;
    case MANAGE_NO_TALK:
        if (manage.kind == 2) {
            return manage_set(set, state, TG_GUI_SET_DISCUSSION, 0UL, "", 0);
        }
        rc = tg_gui_session_discussion_leave(manage.peer, why, sizeof(why),
                                             stdout);
        if (rc != 0) {
            manage_refused(state, rc, why);
            return MANAGE_DONE;
        }
        set->page = MANAGE_MAIN;
        return MANAGE_READ;
    case MANAGE_APPROVE:
        return manage_switch(state, TG_MTPROTO_SWITCH_JOIN_REQUEST,
                             pick == 1 ? 3UL : 1UL);
    case MANAGE_ALL_IN:
    case MANAGE_ALL_OUT:
    case MANAGE_LINKS_GONE:
        rc = id == MANAGE_LINKS_GONE
                 ? tg_gui_session_links(manage.peer,
                                        TG_MTPROTO_LINKS_DELETE_ALL,
                                        manage.whose, -1, why, sizeof(why),
                                        stdout)
                 : tg_gui_session_invite_act(
                       manage.peer,
                       id == MANAGE_ALL_IN ? TG_GUI_INVITE_ACCEPT_ALL
                                           : TG_GUI_INVITE_DECLINE_ALL,
                       0, 0UL, 0UL, 0, why, sizeof(why), stdout);
        if (rc != 0) {
            manage_refused(state, rc, why);
            return MANAGE_DONE;
        }
        return MANAGE_READ;
    case TG_GUI_MEMBER_BAN:
        return manage_act(set, state, id, 0UL,
                          pick == 1   ? 86400UL
                          : pick == 2 ? 7UL * 86400UL
                                      : 30UL * 86400UL,
                          "");
    case TG_GUI_MEMBER_DISMISS:
    case TG_GUI_MEMBER_REMOVE:
        return manage_act(set, state, id, 0UL, 0UL, "");
    default:
        return MANAGE_DONE;
    }
}

static int manage_reactions_save(settings *set, tg_gui_state *state)
{
    static tg_reactions_allowed ra;
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    int k;

    ra = s->reactions;
    ra.mode = manage.mode;
    if (manage.mode == TG_REACTIONS_ALLOW_SOME) {
        ra.count = 0;
        for (k = 0; k < manage.switches; ++k) {
            if (manage.on[k]) {
                ra.cps[ra.count++] = manage.cp[k];
            }
        }
        /* those there was no room to show stay as they are */
        for (k = manage.switches;
             s->reactions.mode == TG_REACTIONS_ALLOW_SOME &&
             k < s->reactions.count && ra.count < TG_REACTION_ALLOWED_MAX;
             ++k) {
            ra.cps[ra.count++] = s->reactions.cps[k];
        }
        if (ra.count == 0) {
            manage_say(state, TG_STR(MSG_ST_PICK_ONE_REACTION));
            return MANAGE_DONE;
        }
    }
    if (s->broadcast) {
        int paid = manage.mode != TG_REACTIONS_ALLOW_NONE && manage.paid;

        /* eleven is what a channel has when nobody chose */
        if (ra.most != 0 || manage.reacts != TG_REACTION_POST_MAX) {
            ra.most = manage.reacts;
        }
        ra.paid = paid == (ra.paid == 2) ? 0 : paid ? 2 : 1;
    } else {
        ra.paid = 0;
    }
    return manage_set(set, state, TG_GUI_SET_REACTIONS,
                      manage.kind != 2 ? 1UL : 0UL, "", &ra);
}

/* What members lose with the switches as they are; 0 = nobody touched them.
   A switch left alone keeps the part of its rights that was lost. */
static int manage_rights_now(unsigned long *rights)
{
    int was[MANAGE_SWITCHES];
    int changed = 0;
    int k;

    (void)tg_gui_frontend_rights_on(manage.lost, manage.switches, was);
    *rights = tg_gui_frontend_rights_lost(manage.on, manage.switches,
                                          manage.lost);
    for (k = 0; k < manage.switches; ++k) {
        unsigned long lost = manage.lost & tg_gui_frontend_rights[k];

        if (was[k] != manage.on[k]) {
            changed = 1;
        } else if (lost != 0UL) {
            *rights = (*rights & ~tg_gui_frontend_rights[k]) | lost;
        }
    }
    return changed;
}

/* Until when on Telegram's clock, `for_` what the choices stand for. 0 =
   its clock is not known, 1 = *until is right, 0UL for ever. */
static int manage_until(const unsigned long *for_, unsigned long *until)
{
    unsigned long now;

    *until = manage.lasts < 0 ? manage.until : for_[manage.lasts];
    if (manage.lasts < 0 || *until == 0UL) {
        return 1;
    }
    now = tg_gui_session_server_time();
    *until += now;
    return now != 0UL;
}

static int manage_link_save(settings *set, tg_gui_state *state)
{
    unsigned long until;
    char why[48];
    int rc = -1;

    why[0] = '\0';
    if (manage_until(manage_link_for, &until)) {
        rc = tg_gui_session_link_save(
            manage.peer, manage.link,
            manage.named || manage.link < 0 ? manage.name : 0, until,
            manage.first      ? 0UL
            : manage.most < 0 ? manage.many
                              : manage_link_most[manage.most],
            manage.first, why, sizeof(why), stdout);
    }
    if (rc != 0) {
        manage_refused(state, rc, why);
        return MANAGE_DONE;
    }
    set->page = manage.list;
    return MANAGE_READ;
}

int manage_save(settings *set, tg_gui_state *state)
{
    unsigned long rights;
    char why[48];
    int rc;
    int k;

    state->status[0] = '\0';
    why[0] = '\0';
    switch (set->page) {
    case MANAGE_RIGHTS:
        if (!manage_rights_now(&rights)) {
            return manage_cancel(set);
        }
        return manage_set(set, state, TG_GUI_SET_RIGHTS, rights, "", 0);
    case MANAGE_REACTIONS:
        return manage_reactions_save(set, state);
    case MANAGE_NEW_LINK:
        return manage_link_save(set, state);
    case MANAGE_LIMITS:
        rights = tg_gui_frontend_rights_lost(manage.on, manage.switches, 0UL);
        if (rights != 0UL) {
            unsigned long secs = 0UL;

            if (!manage_until(manage_limit_for, &secs)) {
                manage_refused(state, -1, why);
                return MANAGE_DONE;
            }
            if (secs != 0UL) {
                secs -= tg_gui_session_server_time();
            }
            return manage_act(set, state, TG_GUI_MEMBER_RESTRICT, rights,
                              secs, "");
        }
        k = manage_find(&manage.who); /* everything allowed again */
        return k >= 0 && (tg_gui_session_member_can(k) &
                          TG_GUI_MEMBER_UNBAN) != 0
                   ? manage_act(set, state, TG_GUI_MEMBER_UNBAN, 0UL, 0UL, "")
                   : manage_cancel(set);
    case MANAGE_ADMIN:
        rights = manage.lost | TG_MTPROTO_ADMIN_OTHER;
        for (k = 0; k < manage.switches; ++k) {
            rights = manage.on[k] ? rights | manage.bits[k]
                                  : rights & ~manage.bits[k];
        }
        return manage_act(set, state, TG_GUI_MEMBER_PROMOTE, rights, 0UL,
                          manage.rank);
    case MANAGE_FILTERS:
        manage.filters = 0UL;
        for (k = 0, rc = 0; k < manage.switches; ++k) {
            unsigned long bits;

            (void)tg_gui_frontend_log_filter(k, &bits);
            manage.filters |= manage.on[k] ? bits : 0UL;
            rc += manage.on[k];
        }
        if (rc == manage.switches) {
            manage.filters = 0UL; /* no filter; none on shows them all too */
        }
        manage_log_forget();
        set->page = MANAGE_LOG;
        return MANAGE_READ;
    default:
        return MANAGE_DONE;
    }
}

int manage_cancel(settings *set)
{
    if (manage_back(set->page) == 0) {
        return MANAGE_LEAVE;
    }
    set->page = manage_back(set->page);
    return MANAGE_PAGE;
}

int manage_picture(tg_gui_state *state, const char *path)
{
    const char *e;
    char why[48];
    int rc = tg_gui_session_chat_photo(manage.peer, path, stdout);

    switch (rc) {
    case 0:
        manage_say(state, TG_STR(MSG_ST_PICTURE_CHANGED));
        break;
    case 2:
        manage_say(state, TG_STR(MSG_ST_PICTURE_TOO_BIG));
        break;
    case 3:
        manage_say(state, TG_STR(MSG_ST_COULD_NOT_READ_THAT_FILE));
        break;
    case 7:
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_NOT_A_PICTURE_S),
                         tg_gui_session_last_transfer_error());
        break;
    default:
        e = tg_gui_session_last_transfer_error();
        sprintf(why, "%.47s", e != 0 ? e : "");
        tg_gui_frontend_chat_refusal(state->status, sizeof(state->status),
                                     why[0] != '\0' ? -2 : -1, why);
        break;
    }
    return rc;
}

/* ---- The field of a form ---- */

const char *manage_form(const char **label, const char **text, int *most)
{
    char name[TG_GUI_NAME_MAX];
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();

    switch (manage.field) {
    case MANAGE_NAME:
        *label = TG_STR(MSG_W_PUBLIC_LINK_FIELD);
        *text = s->username;
        *most = 32;
        return TG_STR(MSG_W_PUBLIC_LINK);
    case MANAGE_TTL:
        *label = TG_STR(MSG_X_DAYS_HINT);
        *text = "";
        *most = 3;
        return TG_STR(MSG_X_AUTO_DELETE);
    case MANAGE_NEW_TALK: /* "<the channel> Chat", as elsewhere */
        name[0] = '\0';
        (void)tg_gui_session_chat_can_edit(manage.peer, name, sizeof(name));
        sprintf(manage.seek, "%.50s Chat", name);
        *label = TG_STR(MSG_W_NAME_FIELD);
        *text = manage.seek;
        *most = 63;
        return TG_STR(MSG_X_NEW_TALK);
    case MANAGE_LINK_NAME:
        *label = TG_STR(MSG_X_LINK_NAME);
        *text = manage.name;
        *most = 32;
        return TG_STR(MSG_X_LINK_NAME);
    case MANAGE_UNTIL:
        *label = TG_STR(MSG_X_UNTIL_WHEN);
        *text = "";
        *most = 20;
        return TG_STR(MSG_X_OTHER_DATE);
    case MANAGE_MANY:
        *label = MANAGE_TEXT_MOST;
        *text = "";
        *most = 5;
        return TG_STR(MSG_X_OTHER_NUMBER);
    case MANAGE_SEEK:
        *label = TG_STR(MSG_W_LOG_WORDS);
        *text = manage.seek;
        *most = (int)sizeof(manage.seek) - 1;
        return MANAGE_TEXT_SEEK;
    case LOOK_LINK:
        *label = TG_STR(MSG_W_PACK_FIELD);
        *text = look_pack();
        *most = 90;
        return TG_STR(MSG_W_PACK_NAME_INFO);
    case MANAGE_TAG:
        *label = TG_STR(MSG_X_TAG_NAME);
        *text = manage.who.tag;
        *most = 16;
        return TG_STR(MSG_G_MEMBER_TAG);
    case MANAGE_TITLE:
        *label = MANAGE_TEXT_TITLE;
        *text = manage.rank;
        *most = 16;
        return MANAGE_TEXT_TITLE;
    default:
        *label = TG_STR(MSG_W_LOG_WORDS);
        *text = manage.query;
        *most = (int)sizeof(manage.query) - 1;
        return TG_STR(MSG_W_LOG_SEARCH);
    }
}

/* "28/11" is that day from its beginning. */
static void manage_until_typed(tg_gui_state *state, const char *text)
{
    unsigned long when = 0UL;
    char typed[32];
    char shown[32];
    int rc;

    sprintf(typed, "%.24s%s", text, strchr(text, ':') == 0 ? " 00:00" : "");
    rc = tg_gui_session_later_when(typed, &when, shown, sizeof(shown));
    if (rc == 1) {
        manage.until = when;
        manage.lasts = -1;
    } else {
        manage_say(state, rc < 0 ? TG_STR(MSG_ST_THAT_TIME_HAS_PASSED)
                                 : TG_STR(MSG_ST_WRITE_THE_TIME_AS));
    }
}

static void manage_many_typed(tg_gui_state *state, const char *text)
{
    unsigned long n = 0UL;

    while (*text >= '0' && *text <= '9' && n < 100000UL) {
        n = n * 10UL + (unsigned long)(*text++ - '0');
    }
    if (*text != '\0' || n == 0UL || n > 99999UL) {
        manage_say(state, TG_STR(MSG_ST_X_HOW_MANY));
        return;
    }
    manage.many = n;
    manage.most = -1;
}

/* The new group for the discussion: in the list of them if it is only made. */
static int manage_new_talk(settings *set, tg_gui_state *state,
                           const char *name)
{
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_discussion_make(manage.peer, name, why, sizeof(why),
                                        stdout);
    if (rc < 0) {
        manage_refused(state, rc, why);
        return MANAGE_PAGE;
    }
    if (rc > 0) {
        manage_say(state, TG_STR(MSG_ST_X_NOT_LINKED));
    } else {
        set->page = MANAGE_MAIN;
    }
    return MANAGE_READ;
}

int manage_typed(settings *set, tg_gui_state *state, const char *text)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    char name[40];
    unsigned long seconds;

    state->status[0] = '\0';
    switch (manage.field) {
    case MANAGE_NAME: /* the name, @name or t.me/name */
        text += strncmp(text, "https://", 8) == 0 ? 8 : 0;
        text += strncmp(text, "t.me/", 5) == 0 ? 5 : 0;
        text += *text == '@';
        sprintf(name, "%.32s", text);
        if (strcmp(name, s->username) == 0) {
            return MANAGE_PAGE;
        }
        return manage_set(set, state, TG_GUI_SET_USERNAME, 0UL, name, 0);
    case MANAGE_TITLE:
        sprintf(manage.rank, "%.16s", text);
        return MANAGE_PAGE;
    case MANAGE_NEW_TALK:
        return text[0] == '\0' ? MANAGE_PAGE
                               : manage_new_talk(set, state, text);
    case MANAGE_LINK_NAME:
        manage.named = manage.named || strcmp(manage.name, text) != 0;
        sprintf(manage.name, "%.32s", text);
        return MANAGE_PAGE;
    case MANAGE_UNTIL:
        manage_until_typed(state, text);
        return MANAGE_PAGE;
    case MANAGE_MANY:
        manage_many_typed(state, text);
        return MANAGE_PAGE;
    case MANAGE_TAG:
        return strcmp(manage.who.tag, text) == 0
                   ? MANAGE_PAGE
                   : manage_act(set, state, TG_GUI_MEMBER_TAG, 0UL, 0UL,
                                text);
    case MANAGE_TTL:
        seconds = terms_days_typed(text);
        if (seconds == 0UL) {
            manage_say(state, TG_STR(MSG_X_DAYS_HINT));
            return MANAGE_DONE;
        }
        return manage_set(set, state, TG_GUI_SET_TTL, seconds, "", 0);
    case MANAGE_SEEK:
        sprintf(manage.seek, "%.63s", text);
        return MANAGE_READ;
    case LOOK_LINK:
        return look_typed(set, state, text);
    default:
        if (strcmp(manage.query, text) == 0) {
            return MANAGE_PAGE;
        }
        sprintf(manage.query, "%.63s", text);
        manage_log_forget();
        return MANAGE_READ;
    }
}
