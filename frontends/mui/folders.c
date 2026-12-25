/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See folders.h.
 */

#include "folders.h"

#include "column.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <string.h>

#define FOLDERS_TEXT_LIST TG_STR(MSG_M_FOLDERS)
#define FOLDERS_TEXT_EDIT TG_STR(MSG_M_EDIT_FOLDER)
#define FOLDERS_TEXT_NEW TG_STR(MSG_M_NEW_FOLDER)
#define FOLDERS_TEXT_CREATE TG_STR(MSG_M_CREATE_FOLDER)
#define FOLDERS_TEXT_NAME TG_STR(MSG_M_FOLDER_NAME)
#define FOLDERS_TEXT_IN TG_STR(MSG_M_FOLDER_IN)
#define FOLDERS_TEXT_OUT TG_STR(MSG_M_FOLDER_OUT)
#define FOLDERS_TEXT_ADD TG_STR(MSG_M_ADD_CHATS)
#define FOLDERS_TEXT_ADD_OUT TG_STR(MSG_M_FOLDER_ADD_OUT)
#define FOLDERS_TEXT_KINDS TG_STR(MSG_M_CHAT_TYPES)
#define FOLDERS_TEXT_CHATS TG_STR(MSG_MENU_CHATS)
#define FOLDERS_TEXT_CHAT_ONE TG_STR(MSG_M_CHAT_ONE)
#define FOLDERS_TEXT_CHAT_N TG_STR(MSG_M_CHAT_N)
#define FOLDERS_TEXT_REMOVE TG_STR(MSG_M_REMOVE)
#define FOLDERS_TEXT_DELETE TG_STR(MSG_M_DELETE_FOLDER)
#define FOLDERS_TEXT_ELSEWHERE TG_STR(MSG_M_CHAT_ELSEWHERE)
#define FOLDERS_TEXT_MORE TG_STR(MSG_M_AND_MORE_D)
#define FOLDERS_TEXT_EMPTY TG_STR(MSG_ST_M_FOLDER_EMPTY)
#define FOLDERS_TEXT_NO_NAME TG_STR(MSG_ST_M_FOLDER_NO_NAME)
#define FOLDERS_TEXT_MANY TG_STR(MSG_ST_M_FOLDERS_MANY)
#define FOLDERS_TEXT_BIG TG_STR(MSG_ST_M_FOLDER_BIG)
#define FOLDERS_TEXT_FULL TG_STR(MSG_ST_M_FOLDER_FULL)
#define FOLDERS_TEXT_ASK TG_STR(MSG_M_FOLDER_DELETE_ASK)
#define FOLDERS_TEXT_COLOR TG_STR(MSG_X_FOLDER_COLOR)
#define FOLDERS_TEXT_NO_TAG TG_STR(MSG_X_NO_TAG)
#define FOLDERS_TEXT_TAGS TG_STR(MSG_X_FOLDER_TAGS)
#define FOLDERS_TEXT_ANSWERS TG_STR(MSG_RQ_DELETE_CANCEL)

static const struct {
    int bit;
    int icon;
    long id;
    const char *text;
} folders_kinds[] = {
    {0, DV_ICON_PERSON, MSG_M_KIND_CONTACTS, MSG_M_KIND_CONTACTS_STR},
    {1, DV_ICON_PERSON, MSG_M_KIND_OTHERS, MSG_M_KIND_OTHERS_STR},
    {2, DV_ICON_PEOPLE, MSG_M_KIND_GROUPS, MSG_M_KIND_GROUPS_STR},
    {3, DV_ICON_CHANNEL, MSG_M_KIND_CHANNELS, MSG_M_KIND_CHANNELS_STR},
    {4, DV_ICON_DEVICES, MSG_M_KIND_BOTS, MSG_M_KIND_BOTS_STR},
    {11, DV_ICON_SILENT, MSG_M_KIND_MUTED, MSG_M_KIND_MUTED_STR},
    {12, DV_ICON_CHECKS, MSG_M_KIND_READ, MSG_M_KIND_READ_STR},
    {13, DV_ICON_ARCHIVE, MSG_M_KIND_ARCHIVED, MSG_M_KIND_ARCHIVED_STR}
};
#define FOLDERS_KINDS \
    ((int)(sizeof(folders_kinds) / sizeof(folders_kinds[0])))
#define FOLDERS_KINDS_IN 5 /* the others leave chats out */

static const char *folders_kind(int k)
{
    return tg_str(folders_kinds[k].id, folders_kinds[k].text);
}

static tg_gui_folder_edit folders_edit;
static tg_gui_folder_edit folders_was;
static tg_gui_folder_edit folders_before; /* as a page to choose began */
static int folders_at = -1; /* the entry in the page */
static tg_gui_folder_chat folders_list[TG_GUI_MAX_CHATS];
static int folders_list_n;

int folders_is_page(int page)
{
    return page >= FOLDERS_LIST && page <= FOLDERS_PAGES_LAST;
}

const char *folders_title(int page)
{
    return page == FOLDERS_LIST  ? FOLDERS_TEXT_LIST
           : page == FOLDERS_IN  ? FOLDERS_TEXT_IN
           : page == FOLDERS_OUT ? FOLDERS_TEXT_OUT
           : page == FOLDERS_COLOR ? FOLDERS_TEXT_COLOR
           : folders_at < 0      ? FOLDERS_TEXT_NEW
                                 : FOLDERS_TEXT_EDIT;
}

int folders_back(int page)
{
    return page == FOLDERS_LIST   ? 0
           : page == FOLDERS_EDIT ? FOLDERS_LIST
                                  : FOLDERS_EDIT;
}

const char *folders_name(void)
{
    return folders_edit.title;
}

void folders_rename(const char *name)
{
    unsigned long n = (unsigned long)strlen(name);

    memset(folders_edit.title, 0, sizeof(folders_edit.title));
    memcpy(folders_edit.title, name,
           n >= sizeof(folders_edit.title) ? sizeof(folders_edit.title) - 1U
                                           : n);
}

int folders_which(void)
{
    return folders_at;
}

int folders_changed(void)
{
    return memcmp(&folders_edit, &folders_was, sizeof(folders_edit)) != 0;
}

void folders_say(tg_gui_state *state, int rc, const char *why)
{
    char *out = state->status;
    unsigned long size = sizeof(state->status);

    if (rc == 0) {
        out[0] = '\0';
    } else if (rc != -2) {
        column_plain(out, size, TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else if (strcmp(why, "FILTER_INCLUDE_EMPTY") == 0) {
        column_plain(out, size, FOLDERS_TEXT_EMPTY);
    } else if (strcmp(why, "FILTER_TITLE_EMPTY") == 0) {
        column_plain(out, size, FOLDERS_TEXT_NO_NAME);
    } else if (strcmp(why, "DIALOG_FILTERS_TOO_MUCH") == 0) {
        column_plain(out, size, FOLDERS_TEXT_MANY);
    } else if (why[0] == '\0') {
        column_plain(out, size, FOLDERS_TEXT_BIG);
    } else {
        tg_locale_format(out, size, TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
    }
}

/* ---- The rows ---- */

dv_info_row *folders_chat_row(settings *set, const tg_gui_folder_chat *c,
                              int id)
{
    dv_info_row *row =
        settings_add(set, DV_INFO_PERSON, id,
                     c->is_self ? DV_ICON_BOOKMARK : -1,
                     c->name[0] != '\0' ? c->name : FOLDERS_TEXT_ELSEWHERE);

    tg_gui_driver_initials(row->initials, sizeof(row->initials),
                           c->name[0] != '\0' ? c->name : "?");
    row->color = c->color;
    row->id_hi = c->id_hi;
    row->id_lo = c->id_lo;
    return row;
}

/* The kinds and the chats of one of the two parts of a folder. */
static void folders_part(settings *set, int out)
{
    const tg_gui_folder_edit *e = &folders_edit;
    int room = DV_INFO_ROWS / 2 - 12;
    int more = 0;
    int k;

    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_TITLE, 0, -1,
                       out ? FOLDERS_TEXT_OUT : FOLDERS_TEXT_IN);
    (void)settings_add(set, DV_INFO_MORE, out ? FOLDERS_OUT : FOLDERS_IN, -1,
                       out ? FOLDERS_TEXT_ADD_OUT : FOLDERS_TEXT_ADD);
    for (k = 0; k < FOLDERS_KINDS; ++k) {
        if ((k >= FOLDERS_KINDS_IN) == out &&
            (e->kinds & (1UL << folders_kinds[k].bit)) != 0UL) {
            strcpy(settings_add(set, DV_INFO_LINE,
                                FOLDERS_KIND + folders_kinds[k].bit,
                                folders_kinds[k].icon, folders_kind(k))
                       ->value,
                   FOLDERS_TEXT_REMOVE);
        }
    }
    for (k = 0; k < e->count; ++k) {
        if ((e->chat[k].out != 0) != out) {
            continue;
        }
        if (--room < 0) {
            ++more;
            continue;
        }
        strcpy(folders_chat_row(set, &e->chat[k], FOLDERS_CHAT + k)->value,
               FOLDERS_TEXT_REMOVE);
    }
    if (more > 0) {
        char text[48];

        tg_locale_format(text, sizeof(text), FOLDERS_TEXT_MORE, more);
        (void)settings_add(set, DV_INFO_LINE, 0, -1, text);
    }
}

/* Where the chat is in the folder, or -1. */
static int folders_find(const tg_gui_folder_chat *c, int out)
{
    int k;

    for (k = 0; k < folders_edit.count; ++k) {
        const tg_gui_folder_chat *e = &folders_edit.chat[k];

        if ((e->out != 0) == out && e->is_self == c->is_self &&
            (c->is_self ||
             (e->is_user == c->is_user && e->id_hi == c->id_hi &&
              e->id_lo == c->id_lo))) {
            return k;
        }
    }
    return -1;
}

static void folders_pick_rows(settings *set, int out)
{
    int k;

    if (!folders_edit.shared) {
        (void)settings_add(set, DV_INFO_TITLE, 0, -1, FOLDERS_TEXT_KINDS);
        for (k = 0; k < FOLDERS_KINDS; ++k) {
            if ((k >= FOLDERS_KINDS_IN) == out) {
                settings_add(set, DV_INFO_SWITCH,
                             FOLDERS_KIND + folders_kinds[k].bit,
                             folders_kinds[k].icon, folders_kind(k))
                    ->on = (folders_edit.kinds &
                            (1UL << folders_kinds[k].bit)) != 0UL;
            }
        }
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    }
    (void)settings_add(set, DV_INFO_TITLE, 0, -1, FOLDERS_TEXT_CHATS);
    for (k = 0; k < folders_list_n; ++k) {
        folders_chat_row(set, &folders_list[k], FOLDERS_PICK + k)->on =
            folders_find(&folders_list[k], out) >= 0;
    }
}

static dv_info_row *folders_shade(settings *set, int id, int color)
{
    dv_info_row *row = settings_add(set, DV_INFO_PERSON, id, -1,
                                    folders_edit.title[0] != '\0'
                                        ? folders_edit.title
                                        : FOLDERS_TEXT_NEW);

    row->rgbs = 1;
    row->rgb[0] = dv_peer_color(0, 0UL, (unsigned long)color);
    return row;
}

void folders_rows(settings *set, int page)
{
    int n = tg_gui_session_folder_count();
    int k;

    if (page == FOLDERS_COLOR) {
        (void)settings_add(set, DV_INFO_LINE, FOLDERS_SHADE,
                           folders_edit.color < 0 ? DV_ICON_CHECK
                                                  : DV_INFO_NO_ICON,
                           FOLDERS_TEXT_NO_TAG);
        for (k = 0; k < 7; ++k) {
            folders_shade(set, FOLDERS_SHADE + 1 + k, k)->on =
                folders_edit.color == k;
        }
        return;
    }

    if (page == FOLDERS_IN || page == FOLDERS_OUT) {
        folders_pick_rows(set, page == FOLDERS_OUT);
        return;
    }
    if (page == FOLDERS_EDIT) {
        dv_info_row *row =
            settings_add(set, DV_INFO_LINE, FOLDERS_NAME, DV_ICON_EDIT,
                         FOLDERS_TEXT_NAME);

        row->on = 1;
        column_plain(row->value, sizeof(row->value), folders_edit.title);
        if (tg_gui_session_premium()) {
            row = settings_add(set, DV_INFO_LINE, FOLDERS_COLOR,
                               DV_ICON_SLIDERS, FOLDERS_TEXT_COLOR);
            if (folders_edit.color < 0) {
                SETTINGS_PUT(row->value, FOLDERS_TEXT_NO_TAG);
            } else {
                row->rgbs = 1;
                row->rgb[0] = dv_peer_color(
                    0, 0UL, (unsigned long)folders_edit.color);
            }
        }
        folders_part(set, 0);
        if (!folders_edit.shared) {
            folders_part(set, 1);
        }
        if (folders_at >= 0) {
            (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
            (void)settings_add(set, DV_INFO_DANGER, FOLDERS_DELETE,
                               DV_ICON_DELETE, FOLDERS_TEXT_DELETE);
        }
        return;
    }
    for (k = 0; k < n; ++k) {
        char name[TG_GUI_FOLDER_TITLE_MAX];
        dv_info_row *row;
        int many;

        tg_gui_driver_text_from_utf8(name, sizeof(name),
                                     tg_gui_session_folder_title(k));
        if (name[0] == '\0') {
            (void)settings_add(set, DV_INFO_LINE, 0, DV_ICON_CHATS,
                               TG_STR(MSG_G_ALL_CHATS));
            continue;
        }
        row = settings_add(set, DV_INFO_LINE, FOLDERS_OF + k, DV_ICON_FOLDER,
                           name);
        many = tg_gui_session_folder_size(k);
        if (many == 1) {
            SETTINGS_PUT(row->value, FOLDERS_TEXT_CHAT_ONE);
        } else {
            tg_locale_format(row->value, sizeof(row->value),
                             FOLDERS_TEXT_CHAT_N, many);
        }
    }
    (void)settings_add(set, DV_INFO_MORE, FOLDERS_NEW, -1,
                       FOLDERS_TEXT_CREATE);
    if (tg_gui_session_premium()) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        settings_add(set, DV_INFO_SWITCH, FOLDERS_TAGS, DV_ICON_NAMED,
                     FOLDERS_TEXT_TAGS)
            ->on = tg_gui_session_folder_tags();
    }
}

/* ---- What they do ---- */

static int folders_add(const tg_gui_folder_chat *c, int out)
{
    tg_gui_folder_edit *e = &folders_edit;

    if (e->count >= TG_GUI_FOLDER_CHATS_MAX) {
        return 0;
    }
    e->chat[e->count] = *c;
    e->chat[e->count++].out = out;
    return 1;
}

static void folders_drop(int k)
{
    tg_gui_folder_edit *e = &folders_edit;

    --e->count;
    memmove(&e->chat[k], &e->chat[k + 1],
            (size_t)(e->count - k) * sizeof(e->chat[0]));
    /* nothing left over: folders_changed compares it all */
    memset(&e->chat[e->count], 0, sizeof(e->chat[0]));
}

int folders_begin(settings *set, tg_gui_state *state, int k,
                  unsigned long with)
{
    int rc = tg_gui_session_folder_begin(k, &folders_edit, stdout);
    int i;

    folders_say(state, rc, "");
    if (rc != 0) {
        return 0;
    }
    folders_at = k < 0 ? -1 : k;
    folders_before = folders_was = folders_edit;
    folders_list_n =
        tg_gui_session_folder_chats(folders_list, TG_GUI_MAX_CHATS);
    for (i = 0; with != 0UL && i < folders_list_n; ++i) {
        if (folders_list[i].index == with) {
            (void)folders_add(&folders_list[i], 0);
        }
    }
    set->page = FOLDERS_EDIT;
    return 1;
}

void folders_ask_delete(settings *set, int k)
{
    char name[TG_GUI_FOLDER_TITLE_MAX];

    tg_gui_driver_text_from_utf8(name, sizeof(name),
                                 tg_gui_session_folder_title(k));
    tg_locale_format(set->ask, sizeof(set->ask), FOLDERS_TEXT_ASK, name);
    SETTINGS_PUT(set->answers, FOLDERS_TEXT_ANSWERS);
}

int folders_do(settings *set, tg_gui_state *state, int id)
{
    int out = set->page == FOLDERS_OUT;
    int k;

    state->status[0] = '\0';
    if (id >= FOLDERS_PICK && id < FOLDERS_PICK + folders_list_n) {
        const tg_gui_folder_chat *c = &folders_list[id - FOLDERS_PICK];

        k = folders_find(c, out);
        if (k >= 0) {
            folders_drop(k);
            return FOLDERS_DONE;
        }
        k = folders_find(c, !out); /* one or the other */
        if (k >= 0) {
            folders_drop(k);
        }
        if (!folders_add(c, out)) {
            column_plain(state->status, sizeof(state->status),
                         FOLDERS_TEXT_FULL);
        }
        return FOLDERS_DONE;
    }
    if (id >= FOLDERS_SHADE && id <= FOLDERS_SHADE + 7) {
        folders_edit.color = id - FOLDERS_SHADE - 1;
        return FOLDERS_DONE;
    }
    if (id >= FOLDERS_CHAT && id < FOLDERS_CHAT + folders_edit.count) {
        folders_drop(id - FOLDERS_CHAT);
        return FOLDERS_DONE;
    }
    if (id >= FOLDERS_OF && id < FOLDERS_CHAT) {
        return folders_begin(set, state, id - FOLDERS_OF, 0UL) ? FOLDERS_PAGE
                                                             : FOLDERS_DONE;
    }
    if (id >= FOLDERS_KIND && id < FOLDERS_OF) {
        folders_edit.kinds ^= 1UL << (id - FOLDERS_KIND);
        return FOLDERS_DONE;
    }
    switch (id) {
    case FOLDERS_TAGS: {
        char why[48];

        k = tg_gui_session_folder_tags_set(!tg_gui_session_folder_tags(), why,
                                           sizeof(why), stdout);
        folders_say(state, k, why);
        return k == 0 ? FOLDERS_CHANGED : FOLDERS_DONE;
    }
    case FOLDERS_IN:
    case FOLDERS_OUT:
    case FOLDERS_COLOR:
        folders_before = folders_edit;
        set->page = id;
        return FOLDERS_PAGE;
    case FOLDERS_LIST:
        set->page = id;
        return FOLDERS_PAGE;
    case FOLDERS_NEW:
        return folders_begin(set, state, -1, 0UL) ? FOLDERS_PAGE
                                                : FOLDERS_DONE;
    case FOLDERS_NAME:
        return FOLDERS_FORM;
    case FOLDERS_DELETE:
        folders_ask_delete(set, folders_at);
        return FOLDERS_ASK;
    default:
        return FOLDERS_DONE;
    }
}

int folders_cancel(settings *set)
{
    if (set->page >= FOLDERS_IN && set->page <= FOLDERS_COLOR) {
        folders_edit = folders_before;
        set->page = FOLDERS_EDIT;
    } else {
        folders_edit = folders_was;
        set->page = FOLDERS_LIST;
    }
    return FOLDERS_PAGE;
}

int folders_save(settings *set, tg_gui_state *state)
{
    char why[48];
    int in = (folders_edit.kinds & 0x1fUL) != 0UL;
    int rc;
    int k;

    if (set->page >= FOLDERS_IN && set->page <= FOLDERS_COLOR) {
        set->page = FOLDERS_EDIT; /* chosen; the folder is saved there */
        return FOLDERS_PAGE;
    }
    for (k = 0; k < folders_edit.count && !in; ++k) {
        in = !folders_edit.chat[k].out;
    }
    if (folders_edit.title[0] == '\0' || !in) {
        folders_say(state, -2, folders_edit.title[0] == '\0'
                                   ? "FILTER_TITLE_EMPTY"
                                   : "FILTER_INCLUDE_EMPTY");
        return FOLDERS_DONE;
    }
    rc = tg_gui_session_folder_save(&folders_edit, why, sizeof(why), stdout);
    folders_say(state, rc, why);
    if (rc != 0) {
        return FOLDERS_DONE;
    }
    folders_was = folders_edit;
    set->page = FOLDERS_LIST;
    return FOLDERS_CHANGED;
}

int folders_delete(settings *set, tg_gui_state *state, int k)
{
    char why[48];
    int rc = tg_gui_session_folder_delete(k, why, sizeof(why), stdout);

    folders_say(state, rc, why);
    if (rc != 0) {
        return FOLDERS_DONE;
    }
    folders_was = folders_edit;
    set->page = FOLDERS_LIST;
    return FOLDERS_CHANGED;
}
