/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "rules.h"

#include <stdio.h>
#include <string.h>

#include "account.h"
#include "column.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#define RULES_TEXT_ALWAYS TG_STR(MSG_M_ALWAYS)
#define RULES_TEXT_NEVER TG_STR(MSG_M_NEVER)
#define RULES_TEXT_ADD TG_STR(MSG_M_ADD_PEOPLE)
#define RULES_TEXT_REMOVE TG_STR(MSG_M_REMOVE)
#define RULES_TEXT_NONE TG_STR(MSG_M_NO_EXCEPTIONS)
#define RULES_TEXT_NONE_ASK TG_STR(MSG_M_NO_EXCEPTIONS_ASK)
#define RULES_TEXT_NONE_ANSWERS TG_STR(MSG_RQ_REMOVE_CANCEL)

static struct {
    int key;
    column_peer people[TG_GUI_MAX_CHATS]; /* the contacts */
    int people_n;                         /* -1 = not read */
} rules;

int rules_is_page(int page)
{
    return page >= RULES_PAGE && page <= RULES_DENY;
}

void rules_begin(settings *set, int k)
{
    rules.key = k;
    rules.people_n = -1;
    set->page = RULES_PAGE;
}

const char *rules_title(int page)
{
    return page == RULES_ALLOW  ? RULES_TEXT_ALWAYS
           : page == RULES_DENY ? RULES_TEXT_NEVER
                                : account_key(rules.key);
}

int rules_back(int page)
{
    return page == RULES_PAGE ? ACCOUNT_PRIVACY : RULES_PAGE;
}

static dv_info_row *rules_person(settings *set, const column_peer *p, int id)
{
    dv_info_row *row = settings_add(set, DV_INFO_PERSON, id, -1, p->name);

    strcpy(row->initials, p->initials);
    row->color = p->color;
    row->id_hi = p->id_hi;
    row->id_lo = p->id_lo;
    return row;
}

/* Those let in (allow = 1) or kept out whatever the rule says. */
static void rules_side(settings *set, const tg_mtproto_privacy *p, int allow)
{
    const tg_mtproto_privacy_person *who = allow ? p->allow : p->deny;
    int n = allow ? p->allow_count : p->deny_count;
    int groups = allow ? p->allow_chat_count : p->deny_chat_count;
    column_peer one;
    char text[64];
    int k;

    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                       allow ? RULES_TEXT_ALWAYS : RULES_TEXT_NEVER);
    for (k = 0; k < n; ++k) {
        const char *name = tg_gui_session_privacy_who(allow, k);

        column_named(&one,
                     name[0] != '\0' ? name : TG_STR(MSG_G_DELETED_ACCOUNT),
                     k);
        one.id_hi = who[k].id_hi;
        one.id_lo = who[k].id_lo;
        strcpy(rules_person(set, &one, (allow ? RULES_IN : RULES_OUT) + k)
                   ->value,
               RULES_TEXT_REMOVE);
    }
    if (groups > 0) {
        tg_locale_format(text, sizeof(text), TG_STR(MSG_W_EXC_GROUPS_D),
                         groups);
        (void)settings_add(set, DV_INFO_LINE, 0, DV_ICON_PEOPLE, text);
    }
    (void)settings_add(set, DV_INFO_MORE, allow ? RULES_ALLOW : RULES_DENY,
                       -1, RULES_TEXT_ADD);
}

void rules_rows(settings *set, int page)
{
    const tg_mtproto_privacy *p = tg_gui_session_privacy(rules.key);
    int k;

    if (page != RULES_PAGE) {
        for (k = 0; k < rules.people_n; ++k) {
            (void)rules_person(set, &rules.people[k], RULES_WHO + k);
        }
        if (rules.people_n == 0) {
            (void)settings_add(set, DV_INFO_FIELD, 0, -1,
                               TG_STR(MSG_ST_THIS_ACCOUNT_HAS_NO));
        }
        return;
    }
    if (p == 0) {
        return;
    }
    for (k = TG_MTPROTO_PRIVACY_ALL; k <= TG_MTPROTO_PRIVACY_NOBODY; ++k) {
        (void)settings_add(set, DV_INFO_LINE, RULES_BASE + k,
                           p->base == k ? DV_ICON_CHECK : DV_INFO_NO_ICON,
                           account_base(k));
    }
    if (p->base != TG_MTPROTO_PRIVACY_ALL) {
        rules_side(set, p, 1);
    }
    if (p->base != TG_MTPROTO_PRIVACY_NOBODY) {
        rules_side(set, p, 0);
    }
    if (p->allow_count + p->deny_count + p->allow_chat_count +
            p->deny_chat_count >
        0) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        (void)settings_add(set, DV_INFO_DANGER, RULES_NONE, DV_ICON_DELETE,
                           RULES_TEXT_NONE);
    }
}

int rules_read(int page, int step)
{
    char why[48];
    int n;
    int k;

    (void)step;
    if (!tg_gui_session_is_open()) {
        return -1;
    }
    if (page == RULES_PAGE) { /* again: with the names of its people */
        return tg_gui_session_privacy_read(rules.key, why, sizeof(why),
                                           stdout) == 0
                   ? 0
                   : -1;
    }
    n = tg_gui_session_contacts_run(stdout);
    rules.people_n = n > TG_GUI_MAX_CHATS ? TG_GUI_MAX_CHATS : n;
    for (k = 0; k < rules.people_n; ++k) {
        column_named(&rules.people[k], tg_gui_session_search_name(k), k);
        (void)tg_gui_session_search_peer(k, &rules.people[k].id_hi,
                                         &rules.people[k].id_lo);
    }
    return n < 0 ? -1 : 0;
}

/* The row of the session's list with that contact, read again if another
   list has taken its place; -1 = gone. */
static int rules_find(const column_peer *want)
{
    unsigned long hi;
    unsigned long lo;
    int turn;
    int k;

    for (turn = 0; turn < 2; ++turn) {
        for (k = 0; tg_gui_session_search_peer(k, &hi, &lo) == 0; ++k) {
            if (hi == want->id_hi && lo == want->id_lo) {
                return k;
            }
        }
        if (turn == 0 && tg_gui_session_contacts_run(stdout) < 0) {
            break;
        }
    }
    return -1;
}

static void rules_told(tg_gui_state *state, int rc, const char *why)
{
    if (rc == 4) {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_PRIVACY_FULL));
        return;
    }
    account_told(state, rc, why, "");
}

int rules_do(settings *set, tg_gui_state *state, int id)
{
    const tg_mtproto_privacy *p = tg_gui_session_privacy(rules.key);
    char why[48];
    int k;
    int rc;

    set->id = id;
    why[0] = '\0';
    if (p == 0) {
        return SETTINGS_DONE;
    }
    if (p->partial) { /* what was not read would be lost */
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_PRIVACY_TOO_MANY));
        return SETTINGS_DONE;
    }
    if (id == RULES_ALLOW || id == RULES_DENY) {
        rules.people_n = -1;
        set->page = id;
        return SETTINGS_READ;
    }
    if (id == RULES_NONE) {
        SETTINGS_PUT(set->ask, RULES_TEXT_NONE_ASK);
        SETTINGS_PUT(set->answers, RULES_TEXT_NONE_ANSWERS);
        return SETTINGS_ASK;
    }
    if (id >= RULES_WHO) {
        k = id - RULES_WHO;
        k = k < rules.people_n ? rules_find(&rules.people[k]) : -1;
        rc = k < 0 ? -1
                   : tg_gui_session_privacy_add(
                         rules.key, set->page == RULES_ALLOW, k, why,
                         sizeof(why), stdout);
        rules_told(state, rc, why);
        set->page = rc == 0 ? RULES_PAGE : set->page;
        return SETTINGS_DONE;
    }
    if (id >= RULES_IN) {
        int allow = id < RULES_OUT;

        k = id - (allow ? RULES_IN : RULES_OUT);
        if (k < (allow ? p->allow_count : p->deny_count)) {
            rc = tg_gui_session_privacy_drop(rules.key, allow, k, why,
                                             sizeof(why), stdout);
            rules_told(state, rc, why);
        }
        return SETTINGS_DONE;
    }
    k = id - RULES_BASE;
    if (k >= TG_MTPROTO_PRIVACY_ALL && k <= TG_MTPROTO_PRIVACY_NOBODY &&
        k != p->base) {
        rc = tg_gui_session_privacy_set(rules.key, k, 0, why, sizeof(why),
                                        stdout);
        rules_told(state, rc, why);
    }
    return SETTINGS_DONE;
}

void rules_choose(settings *set, tg_gui_state *state)
{
    const tg_mtproto_privacy *p = tg_gui_session_privacy(rules.key);
    char why[48];
    int rc;

    if (set->id != RULES_NONE || p == 0) {
        return;
    }
    why[0] = '\0';
    rc = tg_gui_session_privacy_set(rules.key, p->base, 1, why, sizeof(why),
                                    stdout);
    rules_told(state, rc, why);
}
