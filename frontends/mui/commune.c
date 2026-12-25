/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "commune.h"

#include "dv.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

static void commune_copy(char *out, unsigned long size, const char *text)
{
    unsigned long n = (unsigned long)strlen(text);

    n = n < size ? n : size - 1UL;
    memcpy(out, text, (size_t)n);
    out[n] = '\0';
}

static void commune_title(char *out, unsigned long size, int slot)
{
    tg_gui_driver_text_from_utf8(out, size,
                                 tg_gui_session_community_title(slot));
}

static int commune_line_add(commune_line *out, int n, int id, int icon,
                            const char *text)
{
    unsigned long len;

    out[n].id = id;
    out[n].icon = icon;
    commune_copy(out[n].text, sizeof(out[n].text), text);
    len = (unsigned long)strlen(out[n].text);
    while (len > 0UL && out[n].text[len - 1UL] == '.') {
        out[n].text[--len] = '\0';
    }
    return n + 1;
}

static int commune_slot = -1; /* whose lines are in the menu */
static char commune_was[TG_MTPROTO_COMMUNITY_TITLE_MAX]; /* "" = a new one */

/* What an admin may do with the community itself. */
static int commune_own(int slot, commune_line *out, int n)
{
    int may = tg_gui_session_community_may(slot);

    commune_slot = slot;
    if (may & TG_GUI_COMMUNITY_NAME) {
        n = commune_line_add(out, n, COMMUNE_RENAME, DV_ICON_EDIT,
                             TG_STR(MSG_X_COMMUNITY_RENAME));
    }
    if (may & TG_GUI_COMMUNITY_ADDS) {
        n = commune_line_add(out, n, COMMUNE_WHO, DV_ICON_PEOPLE,
                             TG_STR(MSG_X_COMMUNITY_WHO));
    }
    if (may & TG_GUI_COMMUNITY_ERASE) {
        n = commune_line_add(out, n, COMMUNE_ERASE, DV_ICON_DELETE,
                             TG_STR(MSG_X_COMMUNITY_DELETE));
    }
    return n;
}

int commune_menu(const tg_gui_state *state, const tg_gui_chat *row,
                 commune_line *out)
{
    char text[96];
    char name[64];
    int n = 0;
    int slot;
    int more = 0;

    if (row != 0 && TG_GUI_IS_COMMUNITY_ROW(row->index)) {
        n = commune_line_add(out, 0, COMMUNE_APART, DV_ICON_CHATS,
                             TG_STR(MSG_G_SHOW_CHATS_APART));
        return commune_own((int)(row->index - TG_GUI_COMMUNITY_ROW), out, n);
    }
    if (row != 0 && TG_GUI_IS_COMMUNITY_PEER_ROW(row->index)) {
        int can_join = 0;
        int can_view = 0;

        if (tg_gui_session_community_peer_info(row->index, &can_join,
                                               &can_view)) {
            if (can_join) {
                n = commune_line_add(out, n, COMMUNE_JOIN, DV_ICON_PEOPLE,
                                     TG_STR(MSG_G_JOIN));
            }
            if (can_view) {
                n = commune_line_add(out, n, COMMUNE_READ, DV_ICON_EYE,
                                     TG_STR(MSG_G_OPEN));
            }
        }
    } else if (row != 0 && !TG_GUI_IS_NOT_A_CHAT_ROW(row->index)) {
        slot = tg_gui_session_community_of_chat(
            !row->is_group, row->peer_id_hi, row->peer_id_lo);
        if (state->community_view) {
            int now = tg_gui_session_community_link_state(
                !row->is_group, row->peer_id_hi, row->peer_id_lo);

            if (now != 0) {
                n = commune_line_add(out, n, COMMUNE_SHOWN,
                                     now == 1 ? DV_ICON_HIDE : DV_ICON_EYE,
                                     now == 1
                                         ? TG_STR(MSG_G_HIDE_FROM_COMMUNITY)
                                         : TG_STR(MSG_G_SHOW_IN_COMMUNITY));
                n = commune_line_add(out, n, COMMUNE_REMOVE, DV_ICON_CLOSE,
                                     TG_STR(MSG_G_REMOVE_FROM_COMMUNITY));
            }
        } else if (slot >= 0) {
            if (!tg_gui_session_community_collapsed(slot)) {
                commune_title(name, sizeof(name), slot);
                tg_locale_format(text, sizeof(text), TG_STR(MSG_G_GATHER_IN_S),
                                 name);
                n = commune_line_add(out, n, COMMUNE_GATHER, DV_ICON_CHATS,
                                     text);
            }
        } else if (row->is_group && !state->archive_view) {
            slot = tg_gui_session_community_add_target(row->index, &more);
            if (slot > 0) {
                commune_title(name, sizeof(name), slot - 1);
                tg_locale_format(text, sizeof(text), TG_STR(MSG_G_ADD_TO_S),
                                 name);
                n = commune_line_add(out, n, COMMUNE_ADD, DV_ICON_CHATS,
                                     more > 1 ? TG_STR(MSG_G_ADD_TO_COMMUNITY)
                                              : text);
            }
            if (slot > 0 ||
                tg_gui_session_community_create_target(row->index)) {
                n = commune_line_add(out, n, COMMUNE_MAKE, DV_ICON_PEOPLE,
                                     TG_STR(MSG_G_MAKE_COMMUNITY));
            }
        }
    }
    if (state->community_view && state->community_requests > 0UL) {
        tg_locale_format(text, sizeof(text), TG_STR(MSG_G_REQUESTS_TO_JOIN_LU),
                         state->community_requests);
        n = commune_line_add(out, n, COMMUNE_ASKING, DV_ICON_PERSON, text);
    }
    if (row == 0 && state->community_view) {
        n = commune_own(state->community_view - 1, out, n);
    }
    return n;
}

int commune_member(int can, commune_line *out)
{
    if (tg_gui_session_member_community() <= 0) {
        return 0;
    }
    if (can & (TG_GUI_MEMBER_REMOVE | TG_GUI_MEMBER_BAN)) {
        return commune_line_add(out, 0, COMMUNE_BAN, DV_ICON_BLOCK,
                                TG_STR(MSG_G_BAN_FROM_COMMUNITY));
    }
    if (can & TG_GUI_MEMBER_UNBAN) {
        return commune_line_add(out, 0, COMMUNE_UNBAN, DV_ICON_CHECK,
                                TG_STR(MSG_G_LET_BACK_INTO_COMMUNITY));
    }
    return 0;
}

/* How a change went; `done` with a and b in it when it was done. */
static int commune_said(char *said, unsigned long size, int rc,
                        const char *why, const char *done, const char *a,
                        const char *b)
{
    if (rc == 1 && strstr(why, "NOT_MODIFIED") != 0) {
        commune_copy(said, size, TG_STR(MSG_ST_NOTHING_CHANGED));
    } else if (rc == 1) {
        tg_locale_format(said, size, TG_STR(MSG_ST_TELEGRAM_REFUSED_48S),
                         why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
    } else if (rc != 0) {
        commune_copy(said, size, TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else {
        tg_locale_format(said, size, done, a, b);
    }
    return rc == 0;
}

/* The community the chat goes into: the one there is, or the one picked; -1
   = none. */
static int commune_which(const tg_gui_chat *row, tg_gui_frontend_ui *ui)
{
    static char buttons[4 * 66 + 48];
    static char body[256];
    char title[64];
    int slots[4];
    int more = 0;
    int count = 0;
    int pick;
    int k;
    int slot = tg_gui_session_community_add_target(row->index, &more) - 1;

    if (slot < 0 || more <= 1) {
        return slot;
    }
    buttons[0] = '\0';
    for (k = 0; k < tg_gui_session_community_count() && count < 4; ++k) {
        char *c;

        if (tg_gui_session_community_manageable(k)) {
            commune_title(title, sizeof(title), k);
            for (c = title; *c != '\0'; ++c) { /* a requester's own signs */
                *c = *c == '|' || *c == '%' || *c == '_' || *c == '*' ? ' '
                                                                      : *c;
            }
            strcat(buttons, title);
            strcat(buttons, "|");
            slots[count++] = k;
        }
    }
    commune_copy(buttons + strlen(buttons),
                       sizeof(buttons) - strlen(buttons), TG_STR(MSG_W_CANCEL));
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_ADD_S_TO_WHICH),
                     row->name);
    pick = ui->ask(ui, TG_STR(MSG_RQ_COMMUNITY), body, buttons);
    return pick < 1 || pick > count ? -1 : slots[pick - 1];
}

/* The chats that ask to join, one after the other. */
static void commune_asking(tg_gui_state *state, tg_gui_frontend_ui *ui,
                           char *said, unsigned long size)
{
    static char body[480];
    char name[TG_MTPROTO_COMMUNITY_TITLE_MAX];
    char why[48];
    int n;
    int k;
    int rc = 0;

    why[0] = '\0';
    n = tg_gui_session_community_requests_load(why, sizeof(why), stdout);
    if (n < 0) {
        (void)commune_said(said, size, why[0] != '\0' ? 1 : 2, why, "", "",
                           "");
        return;
    }
    for (k = 0; k < n && rc == 0; ++k) {
        int pick;

        tg_gui_driver_text_from_utf8(
            name, sizeof(name), tg_gui_session_community_request_title(k));
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_S_ASKS_TO_JOIN_S),
                         name, state->community_title);
        pick = ui->ask(ui, TG_STR(MSG_RQ_COMMUNITY), body,
                       TG_STR(MSG_RQ_LET_IN_TURN_DOWN_ALL_LATER));
        if (pick < 1 || pick > 3) {
            break; /* later */
        }
        rc = tg_gui_session_community_request_answer(
            pick == 3 ? -1 : k, pick == 2, why, sizeof(why), stdout);
        if (pick == 3) {
            break;
        }
    }
    if (rc != 0) {
        (void)commune_said(said, size, rc, why, "", "", "");
    } else if (tg_gui_session_community_requests_pending() == 0UL) {
        commune_copy(said, size, TG_STR(MSG_ST_NO_REQUESTS_TO_JOIN));
    }
}

/* Who can add chats, and the end of a community: both after a question. */
static void commune_change(int what, tg_gui_frontend_ui *ui, char *said,
                           unsigned long size)
{
    static char body[480];
    char title[64];
    char why[48];
    int closed = tg_gui_session_community_adds_closed(commune_slot);
    int pick;

    why[0] = '\0';
    commune_title(title, sizeof(title), commune_slot);
    if (what == COMMUNE_WHO) {
        tg_locale_format(body, sizeof(body), TG_STR(MSG_X_COMMUNITY_WHO_S),
                         title,
                         closed ? TG_STR(MSG_X_COMMUNITY_NOW_ADMINS)
                                : TG_STR(MSG_X_COMMUNITY_NOW_ALL));
        pick = ui->ask(ui, TG_STR(MSG_RQ_COMMUNITY), body,
                       TG_STR(MSG_X_COMMUNITY_WHO_ANSWERS));
        if ((pick != 1 && pick != 2) || closed == (pick == 2)) {
            return;
        }
        (void)commune_said(said, size,
                           tg_gui_session_community_change(
                               commune_slot, TG_GUI_COMMUNITY_ADDS, pick == 2,
                               0, why, sizeof(why), stdout),
                           why,
                           pick == 2 ? TG_STR(MSG_X_COMMUNITY_NOW_ADMINS)
                                     : TG_STR(MSG_X_COMMUNITY_NOW_ALL),
                           "", "");
        return;
    }
    tg_locale_format(body, sizeof(body), TG_STR(MSG_X_COMMUNITY_DELETE_S),
                     title);
    if (ui->ask(ui, TG_STR(MSG_RQ_COMMUNITY), body,
                TG_STR(MSG_RQ_DELETE_CANCEL)) == 1) {
        (void)commune_said(said, size,
                           tg_gui_session_community_change(
                               commune_slot, TG_GUI_COMMUNITY_ERASE, 0, 0,
                               why, sizeof(why), stdout),
                           why, TG_STR(MSG_ST_X_COMMUNITY_GONE), "", "");
    }
}

const char *commune_renaming(void)
{
    return commune_was[0] != '\0' ? commune_was : 0;
}

int commune_rename(const char *name, char *said, unsigned long size)
{
    char why[48];

    said[0] = why[0] = '\0';
    if (strcmp(name, commune_was) == 0) {
        return 1;
    }
    return commune_said(said, size,
                        tg_gui_session_community_change(
                            commune_slot, TG_GUI_COMMUNITY_NAME, 0, name, why,
                            sizeof(why), stdout),
                        why, "", "", ""); /* one sees it */
}

void commune_do(tg_gui_state *state, const tg_gui_chat *row, int what,
                tg_gui_frontend_ui *ui, char *said, unsigned long size)
{
    static char body[480];
    char title[64];
    char why[48];
    int slot;
    int now;

    said[0] = why[0] = '\0';
    commune_was[0] = '\0';
    switch (what) {
    case COMMUNE_RENAME:
        commune_title(commune_was, sizeof(commune_was), commune_slot);
        break;
    case COMMUNE_WHO:
    case COMMUNE_ERASE:
        commune_change(what, ui, said, size);
        break;
    case COMMUNE_APART:
    case COMMUNE_GATHER:
        slot = what == COMMUNE_APART
                   ? (int)(row->index - TG_GUI_COMMUNITY_ROW)
                   : tg_gui_session_community_of_chat(
                         !row->is_group, row->peer_id_hi, row->peer_id_lo);
        if (slot >= 0) {
            (void)commune_said(said, size,
                               tg_gui_session_community_set_collapsed(
                                   slot, what == COMMUNE_GATHER, why,
                                   sizeof(why), stdout),
                               why, "", "", ""); /* one sees it */
        }
        break;
    case COMMUNE_ADD:
        slot = commune_which(row, ui);
        if (slot >= 0) {
            commune_title(title, sizeof(title), slot);
            (void)commune_said(said, size,
                               tg_gui_session_community_add(
                                   slot, row->index, why, sizeof(why), stdout),
                               why, TG_STR(MSG_ST_S_IN_S_NOW), row->name,
                               title);
        }
        break;
    case COMMUNE_SHOWN:
    case COMMUNE_REMOVE:
        now = tg_gui_session_community_link_state(
            !row->is_group, row->peer_id_hi, row->peer_id_lo);
        if (now == 0) {
            break;
        }
        if (what == COMMUNE_REMOVE) {
            tg_locale_format(body, sizeof(body), TG_STR(MSG_W_TAKE_S_OUT_OF_S),
                             row->name, state->community_title);
            if (ui->ask(ui, TG_STR(MSG_RQ_COMMUNITY), body,
                        TG_STR(MSG_RQ_REMOVE_CANCEL)) != 1) {
                break;
            }
        }
        (void)commune_said(
            said, size,
            tg_gui_session_community_link(
                !row->is_group, row->peer_id_hi, row->peer_id_lo,
                what == COMMUNE_REMOVE ? TG_GUI_COMMUNITY_REMOVE
                : now == 1             ? TG_GUI_COMMUNITY_HIDE
                                       : TG_GUI_COMMUNITY_SHOW,
                why, sizeof(why), stdout),
            why,
            what == COMMUNE_REMOVE ? TG_STR(MSG_ST_S_OUT_OF_COMMUNITY)
            : now == 1             ? TG_STR(MSG_ST_S_HIDDEN_FROM_COMMUNITY)
                                   : TG_STR(MSG_ST_S_SHOWN_IN_COMMUNITY),
            row->name, "");
        break;
    case COMMUNE_ASKING:
        commune_asking(state, ui, said, size);
        break;
    default:
        break;
    }
}

int commune_open(const tg_gui_chat *row, int what, tg_gui_frontend_ui *ui,
                 char *said, unsigned long size)
{
    static char body[256];
    char why[48];
    int can_join = 0;
    int can_view = 0;

    said[0] = why[0] = '\0';
    if (!tg_gui_session_community_peer_info(row->index, &can_join,
                                            &can_view)) {
        return 0;
    }
    if (what == 0 && can_join) {
        int pick;

        tg_locale_format(body, sizeof(body), TG_STR(MSG_RQ_NOT_IN_CHAT_S),
                         row->name);
        pick = ui->ask(ui, TG_STR(MSG_RQ_COMMUNITY), body,
                       can_view ? TG_STR(MSG_RQ_JOIN_READ_CANCEL)
                                : TG_STR(MSG_RQ_JOIN_CANCEL));
        if (pick != 1 && (pick != 2 || !can_view)) {
            return 0;
        }
        what = pick == 1 ? COMMUNE_JOIN : COMMUNE_READ;
    }
    if (what != COMMUNE_JOIN && !can_view) {
        commune_copy(said, size, TG_STR(MSG_ST_COMMUNITY_CHAT_CLOSED));
        return 0;
    }
    return commune_said(said, size,
                        tg_gui_session_community_peer_open(
                            row->index, what == COMMUNE_JOIN, why,
                            sizeof(why), stdout),
                        why, "", "", "");
}

int commune_make(const tg_gui_chat *row, const char *name, char *said,
                 unsigned long size)
{
    char why[48];

    why[0] = '\0';
    return commune_said(said, size,
                        tg_gui_session_community_create(
                            row->index, name, why, sizeof(why), stdout),
                        why, TG_STR(MSG_ST_COMMUNITY_S_MADE), name, "");
}

int commune_ban_ask(const char *name, tg_gui_frontend_ui *ui)
{
    static char body[256];
    char title[64];
    int slot = tg_gui_session_member_community();

    if (slot <= 0) {
        return 0;
    }
    commune_title(title, sizeof(title), slot - 1);
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_KEEP_S_OUT_OF_COMMUNITY_S),
                     name, title);
    return ui->ask(ui, TG_STR(MSG_RQ_COMMUNITY), body,
                   TG_STR(MSG_RQ_BAN_CANCEL)) == 1;
}

int commune_ban(int k, int unban, const char *name, char *said,
                unsigned long size)
{
    char why[48];

    why[0] = '\0';
    return commune_said(said, size,
                        tg_gui_session_member_community_ban(
                            k, unban, why, sizeof(why), stdout),
                        why,
                        unban ? TG_STR(MSG_ST_S_MAY_COME_BACK)
                              : TG_STR(MSG_ST_S_OUT_OF_EVERY_CHAT),
                        name, "");
}
