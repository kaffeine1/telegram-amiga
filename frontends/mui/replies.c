/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See replies.h.
 */

#include "replies.h"

#include "account.h"
#include "tg_business.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

/* What a page's rows do. */
#define REPLIES_ADD 1
#define REPLIES_NAME 2
#define REPLIES_UP 3
#define REPLIES_DOWN 4
#define REPLIES_DELETE 5
#define REPLIES_NOTE_OFF 20 /* + which message */
#define REPLIES_ONE 100     /* + which reply */

#define REPLIES_LETTERS 1000 /* of a new message */

/* The reply whose page it is, by its name: its place in the list changes. */
static char replies_name[132];
static int replies_behind;
static int replies_box; /* what the box is for: one of the above */

int replies_open(settings *set, const char *name, int from)
{
    sprintf(replies_name, "%.131s", name);
    replies_behind = from;
    set->page = BUSINESS_REPLY;
    return BUSINESS_READ;
}

int replies_from(void)
{
    return replies_behind;
}

/* Those of the two automatic messages keep their names. */
static int replies_fixed(void)
{
    return replies_behind != BUSINESS_REPLIES;
}

const char *replies_title(void)
{
    static char title[140];

    if (replies_fixed()) {
        return strcmp(replies_name, TG_BUSINESS_AWAY) == 0
                   ? TG_STR(MSG_M_BIZ_AWAY)
                   : TG_STR(MSG_M_BIZ_HELLO);
    }
    title[0] = '/';
    tg_gui_driver_text_from_utf8(title + 1, sizeof(title) - 1UL,
                                 replies_name);
    return title;
}

int replies_read(int page)
{
    if (tg_gui_session_quick_read(1, stdout) < 0) {
        return -1;
    }
    return page == BUSINESS_REPLY &&
                   tg_gui_session_quick_notes(
                       tg_gui_session_quick_find(replies_name), stdout) < 0
               ? -1
               : 0;
}

/* All of them. */
static void replies_all(settings *set)
{
    static char said[TG_BUSINESS_REPLIES][2][136];
    const tg_business_reply *one;
    char count[24];
    int k;

    (void)settings_add(set, DV_INFO_MORE, REPLIES_ADD, DV_INFO_NO_ICON,
                       TG_STR(MSG_M_BIZ_REPLY_ADD));
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; (one = tg_gui_session_quick(k)) != 0; ++k) {
        dv_info_row *row = settings_add(set, DV_INFO_FIELD, REPLIES_ONE + k,
                                        k == 0 ? DV_ICON_REPLY : -1, "");

        said[k][0][0] = '/';
        tg_gui_driver_text_from_utf8(said[k][0] + 1, sizeof(said[k][0]) - 1UL,
                                     one->name);
        count[0] = '\0';
        if (one->count > 1UL) {
            sprintf(count, "(%lu) ", one->count);
        }
        strcpy(said[k][1], count);
        tg_gui_driver_text_from_utf8(said[k][1] + strlen(count),
                                     sizeof(said[k][1]) - strlen(count),
                                     one->text);
        row->text = said[k][0];
        row->sub = said[k][1];
    }
    if (k > 0) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    }
    business_note(set, TG_STR(MSG_M_BIZ_REPLIES_NOTE));
}

/* The messages of one, and what can be done with it. */
static void replies_one(settings *set)
{
    static char said[TG_BUSINESS_NOTES][1024];
    int at = tg_gui_session_quick_find(replies_name);
    const tg_business_note *note;
    int k;

    for (k = 0; (note = tg_gui_session_quick_note(k)) != 0; ++k) {
        dv_info_row *row =
            settings_add(set, DV_INFO_FIELD, 0, DV_ICON_COMMENTS, "");

        tg_gui_driver_text_from_utf8(said[k], sizeof(said[k]), note->text);
        row->text = said[k];
        row->sub = TG_STR(MSG_S_MESSAGE);
        (void)settings_add(set, DV_INFO_DANGER, REPLIES_NOTE_OFF + k,
                           DV_INFO_NO_ICON, TG_STR(MSG_M_REMOVE));
    }
    if (k < TG_BUSINESS_NOTES) {
        (void)settings_add(set, DV_INFO_MORE, REPLIES_ADD, DV_INFO_NO_ICON,
                           TG_STR(MSG_M_BIZ_NOTE_ADD));
    }
    if (at < 0 || replies_fixed()) {
        return;
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_LINE, REPLIES_NAME, DV_ICON_EDIT,
                       TG_STR(MSG_M_BIZ_SHORTCUT_EDIT));
    if (at > 0) {
        (void)settings_add(set, DV_INFO_LINE, REPLIES_UP, DV_INFO_NO_ICON,
                           TG_STR(MSG_M_MOVE_UP));
    }
    if (tg_gui_session_quick(at + 1) != 0) {
        (void)settings_add(set, DV_INFO_LINE, REPLIES_DOWN, DV_INFO_NO_ICON,
                           TG_STR(MSG_M_MOVE_DOWN));
    }
    (void)settings_add(set, DV_INFO_DANGER, REPLIES_DELETE, DV_ICON_DELETE,
                       TG_STR(MSG_M_BIZ_REPLY_DELETE));
}

void replies_rows(settings *set, int page)
{
    if (page == BUSINESS_REPLIES) {
        replies_all(set);
    } else {
        replies_one(set);
    }
}

/* The box for a new reply, one more message or another name. */
static int replies_form(int what, int named, int text)
{
    static char name[136];
    business_box *f = business_box_new();

    replies_box = what;
    if (named) {
        name[0] = '\0';
        if (what == REPLIES_NAME) {
            tg_gui_driver_text_from_utf8(name, sizeof(name), replies_name);
        }
        f->note = TG_STR(MSG_M_BIZ_SHORTCUT_NOTE);
        f->label[0] = TG_STR(MSG_M_BIZ_SHORTCUT);
        f->text[0] = name;
        f->most[0] = TG_BUSINESS_NAME;
        f->count = 1;
    }
    if (text) {
        f->label[f->count] = TG_STR(MSG_S_MESSAGE);
        f->text[f->count] = "";
        f->most[f->count++] = REPLIES_LETTERS;
    }
    f->title = what == REPLIES_NAME ? TG_STR(MSG_M_BIZ_SHORTCUT_EDIT)
               : named              ? TG_STR(MSG_M_BIZ_REPLY_NEW)
                                    : TG_STR(MSG_M_BIZ_NOTE_ADD);
    f->go = TG_STR(MSG_W_SAVE);
    return BUSINESS_FORM;
}

/* After a change: the messages as they are now. When the last one has gone
   the reply has too, and its page with it. */
static int replies_again(settings *set)
{
    int at = tg_gui_session_quick_find(replies_name);

    (void)tg_gui_session_quick_notes(at, stdout);
    if (at < 0 && !replies_fixed()) {
        set->page = BUSINESS_REPLIES;
        return BUSINESS_BACK;
    }
    return BUSINESS_DONE;
}

int replies_do(settings *set, tg_gui_state *state, int id)
{
    int at = tg_gui_session_quick_find(replies_name);
    char why[48];
    int rc = 0;

    if (set->page == BUSINESS_REPLIES) {
        const tg_business_reply *one = tg_gui_session_quick(id - REPLIES_ONE);

        return id == REPLIES_ADD ? replies_form(id, 1, 1)
               : one != 0
                   ? replies_open(set, one->name, BUSINESS_REPLIES)
                   : BUSINESS_DONE;
    }
    why[0] = '\0';
    if (id == REPLIES_ADD) {
        return replies_form(id, 0, 1);
    }
    if (id == REPLIES_NAME) {
        return replies_form(id, 1, 0);
    }
    if (id == REPLIES_DELETE) {
        SETTINGS_PUT(set->ask, TG_STR(MSG_M_BIZ_REPLY_SURE));
        SETTINGS_PUT(set->answers, TG_STR(MSG_RQ_DELETE_CANCEL));
        return BUSINESS_ASK;
    }
    if (id == REPLIES_UP || id == REPLIES_DOWN) {
        rc = tg_gui_session_quick_move(at, id == REPLIES_UP ? -1 : 1, why,
                                       sizeof(why), stdout);
    } else if (tg_gui_session_quick_note(id - REPLIES_NOTE_OFF) != 0) {
        rc = tg_gui_session_quick_drop(at, id - REPLIES_NOTE_OFF, why,
                                       sizeof(why), stdout);
    }
    account_told(state, rc, why, "");
    return rc == 0 ? replies_again(set) : BUSINESS_DONE;
}

int replies_yes(settings *set, tg_gui_state *state)
{
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_quick_delete(tg_gui_session_quick_find(replies_name),
                                     why, sizeof(why), stdout);
    account_told(state, rc, why, "");
    return rc == 0 ? replies_again(set) : BUSINESS_DONE;
}

/* A name as Telegram takes it (UTF-8): 0 = it is good. */
static const char *replies_name_bad(const char *name)
{
    const char *p;
    int letters = 0;

    for (p = name; *p != '\0'; ++p) {
        unsigned char c = (unsigned char)*p;

        letters += (c & 0xc0U) != 0x80U;
        if (c < 0x80U && c != '_' && !(c >= '0' && c <= '9') &&
            !((c | 32) >= 'a' && (c | 32) <= 'z')) {
            letters = 0;
            break;
        }
    }
    return letters < 1 || letters > TG_BUSINESS_NAME
               ? TG_STR(MSG_M_BIZ_SHORTCUT_NOTE)
           : tg_gui_session_quick_find(name) >= 0
               ? TG_STR(MSG_M_BIZ_SHORTCUT_USED)
               : 0;
}

const char *replies_typed(settings *set, tg_gui_state *state,
                          const char *const *text)
{
    static char name[132];
    static char message[4 * REPLIES_LETTERS];
    int fresh = set->page == BUSINESS_REPLIES;
    const char *bad;
    char why[48];
    int rc;

    strcpy(name, replies_name);
    if (fresh || replies_box == REPLIES_NAME) {
        business_letters(name, sizeof(name),
                         tg_locale_utf8(text[0][0] == '/' ? text[0] + 1
                                                          : text[0]),
                         TG_BUSINESS_NAME + 1);
        if (!fresh && strcmp(name, replies_name) == 0) {
            return 0;
        }
        bad = replies_name_bad(name);
        if (bad != 0) {
            return bad;
        }
    }
    why[0] = '\0';
    if (replies_box == REPLIES_NAME) {
        rc = tg_gui_session_quick_rename(
            tg_gui_session_quick_find(replies_name), name, why, sizeof(why),
            stdout);
    } else {
        business_utf8(message, sizeof(message), text[fresh ? 1 : 0]);
        if (message[0] == '\0') {
            return TG_STR(MSG_M_BIZ_NOTE_EMPTY);
        }
        rc = tg_gui_session_quick_add(name, message, why, sizeof(why),
                                      stdout);
    }
    account_told(state, rc, why, "");
    if (rc != 0) { /* it stays in the box */
        static char refused[sizeof(state->status)];

        strcpy(refused, state->status);
        state->status[0] = '\0';
        return refused;
    }
    if (fresh) {
        (void)replies_open(set, name, BUSINESS_REPLIES);
    }
    strcpy(replies_name, name);
    (void)replies_again(set);
    return 0;
}

int replies_list(dv_people *p, const char *typed, int *which)
{
    const tg_business_reply *one;
    char name[136];
    char text[sizeof(one->text)];
    int n = 0;
    int k;
    int i;

    for (k = 0; n < TG_GUI_MENTION_MAX &&
                (one = tg_gui_session_quick(k)) != 0;
         ++k) {
        dv_person *row = &p->row[n];

        tg_gui_driver_text_from_utf8(name, sizeof(name), one->name);
        for (i = 0; typed[i] != '\0'; ++i) { /* A and a are the same */
            unsigned char a = (unsigned char)typed[i];
            unsigned char b = (unsigned char)name[i];

            a += a >= 'A' && a <= 'Z' ? 32 : 0;
            b += b >= 'A' && b <= 'Z' ? 32 : 0;
            if (a != b) {
                break;
            }
        }
        if (typed[i] != '\0' || one->count == 0UL) {
            continue;
        }
        memset(row, 0, sizeof(*row));
        sprintf(row->name, "/%.*s", (int)sizeof(row->name) - 2, name);
        tg_gui_driver_text_from_utf8(text, sizeof(text), one->text);
        sprintf(row->user, "%.*s", (int)sizeof(row->user) - 1, text);
        which[n++] = k;
    }
    return n;
}
