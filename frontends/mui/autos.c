/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See autos.h.
 */

#include "autos.h"

#include "account.h"
#include "folders.h"
#include "replies.h"
#include "tg_business.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

/* What a page's rows do. */
#define AUTOS_TURN 1
#define AUTOS_MESSAGE 2
#define AUTOS_OFFLINE 3
#define AUTOS_FROM 4
#define AUTOS_TO 5
#define AUTOS_CHATS 6    /* those chosen: another page */
#define AUTOS_EXCEPT 7   /* all but those chosen, */
#define AUTOS_ONLY 8     /* or only those */
#define AUTOS_WHEN 10    /* + TG_BUSINESS_ALWAYS... */
#define AUTOS_DAYS 20    /* + how many weeks */
#define AUTOS_KIND 40    /* + a TG_BUSINESS_OLD... */
#define AUTOS_CHAT 100   /* + which chat of the list */
#define AUTOS_OTHER 1000 /* + which of those chosen, not in the list */

/* What is being changed, and whose it is. */
static tg_business_auto autos_now;
static tg_business_auto autos_was; /* as it was opened */
static int autos_away;
static tg_business_who autos_other; /* the chats of the other choice */
static int autos_dating;            /* AUTOS_FROM or AUTOS_TO */

static tg_gui_folder_chat autos_chat[TG_GUI_MAX_CHATS];
static int autos_chats;

int autos_is_page(int page)
{
    return page >= BUSINESS_HELLO && page <= BUSINESS_WHO;
}

int autos_back(int page)
{
    return page != BUSINESS_WHO ? BUSINESS_MAIN
           : autos_away         ? BUSINESS_AWAY
                                : BUSINESS_HELLO;
}

const char *autos_title(int page)
{
    return page == BUSINESS_HELLO  ? TG_STR(MSG_M_BIZ_HELLO)
           : page == BUSINESS_AWAY ? TG_STR(MSG_M_BIZ_AWAY)
           : (autos_now.who.kinds & TG_BUSINESS_EXCEPT) != 0UL
               ? TG_STR(MSG_M_FOLDER_OUT)
               : TG_STR(MSG_M_FOLDER_IN);
}

static const char *autos_name(void)
{
    return autos_away ? TG_BUSINESS_AWAY : TG_BUSINESS_HELLO;
}

/* The message it sends, 0 = none was written yet. */
static const tg_business_reply *autos_reply(void)
{
    const tg_business_reply *reply =
        tg_gui_session_quick(tg_gui_session_quick_find(autos_name()));

    return reply != 0 && reply->count > 0UL ? reply : 0;
}

/* As it is set now; one that is not there yet is for everybody. */
void autos_begin(int away)
{
    const tg_business *b = tg_gui_session_business();
    unsigned long now = tg_gui_session_server_time();

    autos_away = away;
    autos_now = away ? b->away : b->hello;
    memset(&autos_other, 0, sizeof(autos_other));
    if (!autos_now.there) {
        memset(&autos_now, 0, sizeof(autos_now));
        autos_now.who.kinds = TG_BUSINESS_EXCEPT;
    }
    if (autos_now.days == 0UL) {
        autos_now.days = 7UL;
    }
    if (autos_now.when != TG_BUSINESS_FROM_TO) {
        autos_now.from = now - now % 60UL;
        autos_now.to = autos_now.from + 86400UL;
    }
    if ((autos_now.who.kinds & TG_BUSINESS_EXCEPT) == 0UL) {
        autos_other.kinds = TG_BUSINESS_EXCEPT;
    }
    autos_was = autos_now;
}

int autos_read(void)
{
    return tg_gui_session_quick_read(0, stdout) < 0 ? -1 : 0;
}

/* Where a user is among those chosen, -1 = not there. */
static int autos_find(unsigned long hi, unsigned long lo)
{
    int k;

    for (k = 0; k < autos_now.who.count; ++k) {
        if (autos_now.who.user[k][0] == hi &&
            autos_now.who.user[k][1] == lo) {
            return k;
        }
    }
    return -1;
}

/* To whom it goes. */
static void autos_who_rows(settings *set)
{
    static const struct {
        unsigned long bit;
        int icon;
    } kind[4] = {{TG_BUSINESS_OLD, DV_ICON_CHATS},
                 {TG_BUSINESS_NEW, DV_ICON_COMMENTS},
                 {TG_BUSINESS_CONTACTS, DV_ICON_PERSON},
                 {TG_BUSINESS_OTHERS, DV_ICON_PEOPLE}};
    const char *word[4];
    int except = (autos_now.who.kinds & TG_BUSINESS_EXCEPT) != 0UL;
    char count[16];
    int k;

    word[0] = TG_STR(MSG_M_BIZ_WHO_OLD);
    word[1] = TG_STR(MSG_M_BIZ_WHO_NEW);
    word[2] = TG_STR(MSG_M_KIND_CONTACTS);
    word[3] = TG_STR(MSG_M_KIND_OTHERS);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, -1, TG_STR(MSG_M_BIZ_WHO));
    business_pick(set, AUTOS_EXCEPT, TG_STR(MSG_M_BIZ_WHO_EXCEPT), except);
    business_pick(set, AUTOS_ONLY, TG_STR(MSG_M_BIZ_WHO_ONLY), !except);
    for (k = 0; k < 4; ++k) {
        settings_add(set, DV_INFO_SWITCH, AUTOS_KIND + (int)kind[k].bit,
                     kind[k].icon, word[k])
            ->on = (autos_now.who.kinds & kind[k].bit) != 0UL;
    }
    sprintf(count, "%d", autos_now.who.count);
    business_door(set, AUTOS_CHATS, except ? DV_ICON_BLOCK : DV_ICON_CHECK,
                  except ? TG_STR(MSG_M_FOLDER_OUT) : TG_STR(MSG_M_FOLDER_IN),
                  autos_now.who.count > 0 ? count : TG_STR(MSG_W_V_NONE));
}

/* Of who is away: when it is sent. */
static void autos_when_rows(settings *set)
{
    char when[24];

    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                       TG_STR(MSG_M_BIZ_SCHEDULE));
    business_pick(set, AUTOS_WHEN + TG_BUSINESS_ALWAYS,
                  TG_STR(MSG_M_BIZ_ALWAYS),
                  autos_now.when == TG_BUSINESS_ALWAYS);
    business_pick(set, AUTOS_WHEN + TG_BUSINESS_CLOSED,
                  TG_STR(MSG_M_BIZ_OUTSIDE),
                  autos_now.when == TG_BUSINESS_CLOSED);
    business_pick(set, AUTOS_WHEN + TG_BUSINESS_FROM_TO,
                  TG_STR(MSG_M_BIZ_CUSTOM),
                  autos_now.when == TG_BUSINESS_FROM_TO);
    if (autos_now.when == TG_BUSINESS_FROM_TO) {
        tg_gui_session_when_text(autos_now.from, when);
        business_door(set, AUTOS_FROM, DV_INFO_NO_ICON,
                      TG_STR(MSG_M_BIZ_START), when);
        tg_gui_session_when_text(autos_now.to, when);
        business_door(set, AUTOS_TO, DV_INFO_NO_ICON, TG_STR(MSG_M_BIZ_END),
                      when);
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    settings_add(set, DV_INFO_SWITCH, AUTOS_OFFLINE, DV_ICON_HIDE,
                 TG_STR(MSG_M_BIZ_OFFLINE))
        ->on = autos_now.offline;
    business_note(set, TG_STR(MSG_M_BIZ_OFFLINE_NOTE));
}

static void autos_page(settings *set)
{
    static char said[256];
    const tg_business_reply *reply = autos_reply();
    char days[32];
    unsigned long k;

    settings_add(set, DV_INFO_SWITCH, AUTOS_TURN,
                 autos_away ? DV_ICON_MOON : DV_ICON_SMILE,
                 autos_away ? TG_STR(MSG_M_BIZ_AWAY_SEND)
                            : TG_STR(MSG_M_BIZ_HELLO_SEND))
        ->on = autos_now.there;
    if (!autos_now.there) {
        business_note(set, autos_away ? TG_STR(MSG_M_BIZ_AWAY_NOTE)
                                      : TG_STR(MSG_M_BIZ_HELLO_NOTE));
        return;
    }
    if (reply != 0) {
        dv_info_row *row = settings_add(set, DV_INFO_FIELD, AUTOS_MESSAGE,
                                        DV_ICON_EDIT, "");

        tg_gui_driver_text_from_utf8(said, sizeof(said), reply->text);
        row->text = said;
        row->sub = TG_STR(MSG_S_MESSAGE);
    } else {
        (void)settings_add(set, DV_INFO_MORE, AUTOS_MESSAGE, DV_ICON_EDIT,
                           autos_away ? TG_STR(MSG_M_BIZ_AWAY_NEW)
                                      : TG_STR(MSG_M_BIZ_HELLO_NEW));
    }
    if (autos_away) {
        autos_when_rows(set);
    }
    autos_who_rows(set);
    if (!autos_away) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                           TG_STR(MSG_M_BIZ_SILENCE));
        for (k = 1UL; k <= 4UL; ++k) {
            tg_locale_format(days, sizeof(days), TG_STR(MSG_W_V_LU_DAYS),
                             7UL * k);
            business_pick(set, AUTOS_DAYS + (int)k, days,
                          autos_now.days == 7UL * k);
        }
    }
}

/* The people there are chats with; those chosen are marked, also the ones
   that are in no chat of the list. */
static void autos_chat_rows(settings *set)
{
    static tg_gui_folder_chat gone;
    int k;
    int i;

    for (k = 0; k < autos_now.who.count; ++k) {
        for (i = 0; i < autos_chats &&
                    (autos_chat[i].id_hi != autos_now.who.user[k][0] ||
                     autos_chat[i].id_lo != autos_now.who.user[k][1]);
             ++i) {
        }
        if (i == autos_chats) {
            gone.id_hi = autos_now.who.user[k][0];
            gone.id_lo = autos_now.who.user[k][1];
            gone.is_user = 1;
            folders_chat_row(set, &gone, AUTOS_OTHER + k)->on = 1;
        }
    }
    for (k = 0; k < autos_chats; ++k) {
        folders_chat_row(set, &autos_chat[k], AUTOS_CHAT + k)->on =
            autos_find(autos_chat[k].id_hi, autos_chat[k].id_lo) >= 0;
    }
}

void autos_rows(settings *set, int page)
{
    if (page == BUSINESS_WHO) {
        autos_chat_rows(set);
    } else {
        autos_page(set);
    }
}

/* The people of the chat list. */
static void autos_chats_read(void)
{
    int n = tg_gui_session_folder_chats(autos_chat, TG_GUI_MAX_CHATS);
    int k;

    autos_chats = 0;
    for (k = 0; k < n; ++k) {
        if (autos_chat[k].is_user && !autos_chat[k].is_self) {
            autos_chat[autos_chats++] = autos_chat[k];
        }
    }
}

/* One of them is chosen, or is not any more. */
static void autos_chat_do(int id)
{
    tg_business_who *who = &autos_now.who;
    int at = -1;

    if (id >= AUTOS_CHAT && id < AUTOS_CHAT + autos_chats) {
        const tg_gui_folder_chat *c = &autos_chat[id - AUTOS_CHAT];

        at = autos_find(c->id_hi, c->id_lo);
        if (at < 0 && who->count < TG_BUSINESS_USERS) {
            memset(who->user[who->count], 0, sizeof(who->user[0]));
            who->user[who->count][0] = c->id_hi;
            who->user[who->count++][1] = c->id_lo;
        }
    } else if (id >= AUTOS_OTHER && id < AUTOS_OTHER + who->count) {
        at = id - AUTOS_OTHER;
    }
    if (at >= 0) {
        --who->count;
        memmove(who->user[at], who->user[at + 1],
                (size_t)(who->count - at) * sizeof(who->user[0]));
    }
}

int autos_do(settings *set, tg_gui_state *state, int id)
{
    static tg_business_who kept;

    (void)state;
    if (set->page == BUSINESS_WHO) {
        autos_chat_do(id);
        return BUSINESS_DONE;
    }
    switch (id) {
    case AUTOS_TURN:
        autos_now.there = !autos_now.there;
        break;
    case AUTOS_MESSAGE:
        return replies_open(set, autos_name(), set->page);
    case AUTOS_OFFLINE:
        autos_now.offline = !autos_now.offline;
        break;
    case AUTOS_FROM:
    case AUTOS_TO:
        autos_dating = id;
        return BUSINESS_DATE;
    case AUTOS_CHATS:
        autos_chats_read();
        set->page = BUSINESS_WHO;
        return BUSINESS_PAGE;
    case AUTOS_EXCEPT:
    case AUTOS_ONLY:
        if (((autos_now.who.kinds & TG_BUSINESS_EXCEPT) != 0UL) !=
            (id == AUTOS_EXCEPT)) { /* each has chats of its own */
            kept = autos_now.who;
            autos_now.who = autos_other;
            autos_other = kept;
        }
        break;
    default:
        if (id >= AUTOS_WHEN && id <= AUTOS_WHEN + TG_BUSINESS_FROM_TO) {
            autos_now.when = id - AUTOS_WHEN;
        } else if (id > AUTOS_DAYS && id <= AUTOS_DAYS + 4) {
            autos_now.days = 7UL * (unsigned long)(id - AUTOS_DAYS);
        } else if (id > AUTOS_KIND && id <= AUTOS_KIND + 8) {
            autos_now.who.kinds ^= (unsigned long)(id - AUTOS_KIND);
        }
        break;
    }
    return BUSINESS_DONE;
}

unsigned long autos_date(const char **title)
{
    *title = autos_dating == AUTOS_FROM ? TG_STR(MSG_M_BIZ_START)
                                        : TG_STR(MSG_M_BIZ_END);
    return tg_gui_session_display_time(
        autos_dating == AUTOS_FROM ? autos_now.from : autos_now.to);
}

void autos_dated(unsigned long when)
{
    when = tg_gui_session_server_of(when);
    if (autos_dating == AUTOS_FROM) {
        autos_now.from = when;
    } else {
        autos_now.to = when;
    }
}

/* ---- Saving ---- */

int autos_changed(void)
{
    const tg_business_auto *a = &autos_now;
    const tg_business_auto *b = &autos_was;
    int k;

    if (!a->there || !b->there) {
        return a->there != b->there;
    }
    if (a->who.kinds != b->who.kinds || a->who.count != b->who.count ||
        (autos_away ? a->offline != b->offline || a->when != b->when ||
                          (a->when == TG_BUSINESS_FROM_TO &&
                           (a->from != b->from || a->to != b->to))
                    : a->days != b->days)) {
        return 1;
    }
    for (k = 0; k < b->who.count; ++k) { /* in any order */
        if (autos_find(b->who.user[k][0], b->who.user[k][1]) < 0) {
            return 1;
        }
    }
    return 0;
}

int autos_save(tg_gui_state *state)
{
    const tg_business_reply *reply = autos_reply();
    const char *bad = 0;
    char why[48];
    int rc;

    if (autos_now.there) {
        bad = reply == 0 ? TG_STR(MSG_M_BIZ_NO_NOTE)
              : autos_now.who.kinds == 0UL && autos_now.who.count == 0
                  ? TG_STR(MSG_M_BIZ_NO_WHO)
              : autos_away && autos_now.when == TG_BUSINESS_FROM_TO &&
                      autos_now.to <= autos_now.from
                  ? TG_STR(MSG_M_BIZ_BAD_SPAN)
                  : 0;
    }
    if (bad != 0) {
        SETTINGS_PUT(state->status, bad);
        return -1;
    }
    if (reply != 0) {
        autos_now.shortcut = reply->id;
    }
    why[0] = '\0';
    rc = tg_gui_session_business_auto(autos_away, &autos_now, why,
                                      sizeof(why), stdout);
    account_told(state, rc, why, "");
    return rc;
}

void autos_cancel(void)
{
    autos_now = autos_was;
}
