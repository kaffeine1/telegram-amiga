/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See sharing.h.
 */

#include "sharing.h"

#include "column.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

#define SHARING_TEXT_LINKS TG_STR(MSG_M_SHARE_FOLDER)
#define SHARING_TEXT_NEW TG_STR(MSG_M_NEW_LINK)
#define SHARING_TEXT_QR TG_STR(MSG_M_QR)
#define SHARING_TEXT_COPY TG_STR(MSG_M_COPY_LINK)
#define SHARING_TEXT_DELETE TG_STR(MSG_M_DELETE_LINK)
#define SHARING_TEXT_ASK TG_STR(MSG_M_DELETE_LINK_ASK)
#define SHARING_TEXT_ANSWERS TG_STR(MSG_RQ_DELETE_CANCEL)
#define SHARING_TEXT_INFO TG_STR(MSG_M_SHARE_INFO)
#define SHARING_TEXT_CHAT_ONE TG_STR(MSG_M_CHAT_ONE)
#define SHARING_TEXT_CHAT_N TG_STR(MSG_M_CHAT_N)
#define SHARING_TEXT_ADD TG_STR(MSG_M_ADD_FOLDER)
#define SHARING_TEXT_JOIN TG_STR(MSG_G_JOIN)
#define SHARING_TEXT_HERE TG_STR(MSG_ST_M_FOLDER_HERE)
#define SHARING_TEXT_DEAD TG_STR(MSG_ST_M_FOLDER_DEAD)
#define SHARING_TEXT_NOBODY TG_STR(MSG_ST_M_CHOOSE_ONE)
#define SHARING_TEXT_NONE TG_STR(MSG_M_NONE_TO_SHARE)
#define SHARING_TEXT_ADMIN TG_STR(MSG_ST_M_SHARE_ADMIN)
#define SHARING_TEXT_MANY TG_STR(MSG_ST_M_NO_MORE)

#define SHARING_CHATS (SHARING_LAST - SHARING_CHAT + 1)

static struct {
    int folder; /* which entry */
    int links;
    int link;  /* the one a menu or a question is about */
    int here;  /* of someone else's folder: it is here already */
    char slug[128];
    char text[96];
    char title[TG_GUI_FOLDER_TITLE_MAX];
    int count;
    unsigned char on[SHARING_CHATS];
    unsigned char can[SHARING_CHATS]; /* be shared: no private chat can */
} sharing;

static tg_gui_folder_edit sharing_edit;
static char sharing_sub[32][24]; /* how many chats each link is to */

int sharing_is_page(int page)
{
    return page >= SHARING_LINKS && page <= SHARING_JOIN;
}

const char *sharing_title(int page)
{
    return page == SHARING_NEW  ? SHARING_TEXT_NEW
           : page == SHARING_QR ? SHARING_TEXT_QR
           : page == SHARING_JOIN && sharing.title[0] != '\0'
               ? sharing.title
               : SHARING_TEXT_LINKS;
}

int sharing_back(int page)
{
    return page == SHARING_NEW || page == SHARING_QR ? SHARING_LINKS : 0;
}

const char *sharing_go(int page)
{
    return page == SHARING_NEW    ? TG_STR(MSG_W_CREATE)
           : page == SHARING_JOIN ? (sharing.here ? SHARING_TEXT_JOIN
                                                  : SHARING_TEXT_ADD)
                                  : 0;
}

const char *sharing_text(void)
{
    return sharing.text;
}

/* 1 = it went well. */
static int sharing_said(tg_gui_state *state, int rc, const char *why)
{
    char *out = state->status;
    unsigned long size = sizeof(state->status);
    const char *text =
        rc == 0    ? ""
        : rc != -2 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
        : strcmp(why, "INVITE_SLUG_EXPIRED") == 0 ||
                strcmp(why, "INVITE_SLUG_INVALID") == 0 ||
                strcmp(why, "INVITE_SLUG_EMPTY") == 0
            ? SHARING_TEXT_DEAD
        : strcmp(why, "CHAT_ADMIN_REQUIRED") == 0 ||
                strcmp(why, "CHANNEL_PRIVATE") == 0
            ? SHARING_TEXT_ADMIN
        : strstr(why, "TOO_MUCH") != 0 || strstr(why, "TOO_MANY") != 0
            ? SHARING_TEXT_MANY
            : 0;

    if (text != 0) {
        column_plain(out, size, text);
    } else {
        tg_locale_format(out, size, TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
    }
    return rc == 0;
}

static int sharing_read(tg_gui_state *state)
{
    char why[48];
    int n = tg_gui_session_folder_links(sharing.folder, why, sizeof(why),
                                        stdout);

    sharing.links = n < 0 ? 0 : n;
    return sharing_said(state, n < 0 ? n : 0, why);
}

int sharing_begin(settings *set, tg_gui_state *state, int k)
{
    memset(&sharing, 0, sizeof(sharing));
    sharing.folder = k;
    set->page = SHARING_LINKS;
    return sharing_read(state);
}

/* What follows one of those starts. */
static int sharing_word(const char *const start[4], const char *url,
                        char *slug, unsigned long size)
{
    unsigned long n;
    int k;

    url += strncmp(url, "https://", 8) == 0  ? 8
           : strncmp(url, "http://", 7) == 0 ? 7
                                             : 0;
    for (k = 0; k < 4; ++k) {
        n = (unsigned long)strlen(start[k]);
        if (strncmp(url, start[k], (size_t)n) == 0) {
            url += n;
            n = (unsigned long)strcspn(url, "/?&#");
            if (n == 0UL || n >= size) {
                return 0;
            }
            memcpy(slug, url, (size_t)n);
            slug[n] = '\0';
            return 1;
        }
    }
    return 0;
}

int sharing_slug(const char *url, char *slug, unsigned long size)
{
    static const char *const start[4] = {"t.me/addlist/",
                                         "telegram.me/addlist/",
                                         "telegram.dog/addlist/",
                                         "tg://addlist?slug="};

    return sharing_word(start, url, slug, size);
}

int sharing_gift(const char *url, char *slug, unsigned long size)
{
    static const char *const start[4] = {"t.me/giftcode/",
                                         "telegram.me/giftcode/",
                                         "telegram.dog/giftcode/",
                                         "tg://giftcode?slug="};

    return sharing_word(start, url, slug, size);
}

int sharing_open(settings *set, tg_gui_state *state, const char *slug)
{
    char why[48];
    int rc;
    int k;

    memset(&sharing, 0, sizeof(sharing));
    strncpy(sharing.slug, slug, sizeof(sharing.slug) - 1U);
    rc = tg_gui_session_shared_look(slug, &sharing.here, sharing.title,
                                    sizeof(sharing.title), why, sizeof(why),
                                    stdout);
    if (!sharing_said(state, rc, why)) {
        return 0;
    }
    memset(&sharing_edit, 0, sizeof(sharing_edit));
    sharing_edit.count = tg_gui_session_shared_chats(sharing_edit.chat,
                                                     TG_GUI_FOLDER_CHATS_MAX);
    if (sharing_edit.count == 0) {
        column_plain(state->status, sizeof(state->status),
                     sharing.here ? SHARING_TEXT_HERE : SHARING_TEXT_DEAD);
        return 0;
    }
    for (k = 0; k < sharing_edit.count && k < SHARING_CHATS; ++k) {
        sharing.can[k] = sharing.on[k] = 1;
    }
    sharing.count = k;
    set->page = SHARING_JOIN;
    return 1;
}

static const char *sharing_many(char *out, unsigned long size, int n)
{
    if (n == 1) {
        tg_locale_format(out, size, "%s", SHARING_TEXT_CHAT_ONE);
    } else {
        tg_locale_format(out, size, SHARING_TEXT_CHAT_N, n);
    }
    return out;
}

static void sharing_chat_rows(settings *set)
{
    int listed = 0;
    int k;

    for (k = 0; k < sharing.count && set->info.count < DV_INFO_ROWS - 1;
         ++k) {
        const tg_gui_folder_chat *c = &sharing_edit.chat[k];
        dv_info_row *row;

        if (!sharing.can[k]) {
            continue;
        }
        row = settings_add(set, DV_INFO_PERSON, SHARING_CHAT + k, -1,
                           c->name[0] != '\0' ? c->name : "?");
        tg_gui_driver_initials(row->initials, sizeof(row->initials),
                               c->name[0] != '\0' ? c->name : "?");
        row->color = c->color;
        row->id_hi = c->id_hi;
        row->id_lo = c->id_lo;
        row->on = sharing.on[k];
        ++listed;
    }
    if (listed == 0) {
        (void)settings_add(set, DV_INFO_LINE, 0, DV_INFO_NO_ICON,
                           SHARING_TEXT_NONE);
    }
}

void sharing_rows(settings *set, int page)
{
    tg_gui_folder_link link;
    int k;

    if (page == SHARING_NEW || page == SHARING_JOIN) {
        sharing_chat_rows(set);
        return;
    }
    if (page == SHARING_QR) {
        settings_add(set, DV_INFO_QR, 0, -1, "")->text = sharing.text;
        settings_add(set, DV_INFO_FIELD, SHARING_COPIED, DV_ICON_LINK, "")
            ->text = sharing.text;
        (void)settings_add(set, DV_INFO_LINE, SHARING_COPIED, DV_ICON_COPY,
                           SHARING_TEXT_COPY);
        return;
    }
    settings_add(set, DV_INFO_FIELD, 0, DV_ICON_INFO, "")->text =
        SHARING_TEXT_INFO;
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_MORE, SHARING_NEW, -1, SHARING_TEXT_NEW);
    for (k = 0; k < sharing.links &&
                k < (int)(sizeof(sharing_sub) / sizeof(sharing_sub[0]));
         ++k) {
        tg_gui_session_folder_link(k, &link);
        settings_add(set, DV_INFO_FIELD, SHARING_LINK + k, DV_ICON_LINK,
                     link.url)
            ->sub = sharing_many(sharing_sub[k], sizeof(sharing_sub[k]),
                                link.chats);
    }
}

int sharing_do(settings *set, tg_gui_state *state, int id)
{
    tg_gui_folder_link link;
    int rc;
    int k;

    state->status[0] = '\0';
    if (id >= SHARING_CHAT && id < SHARING_CHAT + sharing.count) {
        sharing.on[id - SHARING_CHAT] = !sharing.on[id - SHARING_CHAT];
        return SHARING_DONE;
    }
    if (id >= SHARING_LINK && id < SHARING_LINK + sharing.links) {
        sharing.link = id - SHARING_LINK;
        tg_gui_session_folder_link(sharing.link, &link);
        strcpy(sharing.text, link.url);
        SETTINGS_PUT(set->choice[0], SHARING_TEXT_COPY);
        SETTINGS_PUT(set->choice[1], SHARING_TEXT_QR);
        SETTINGS_PUT(set->choice[2], SHARING_TEXT_DELETE);
        set->choices = 3;
        set->now = -1;
        set->id = id;
        return SHARING_CHOOSE;
    }
    if (id == SHARING_COPIED) {
        return SHARING_COPY;
    }
    if (id != SHARING_NEW) {
        return SHARING_DONE;
    }
    rc = tg_gui_session_folder_begin(sharing.folder, &sharing_edit, stdout);
    if (!sharing_said(state, rc, "")) {
        return SHARING_DONE;
    }
    sharing.count = 0;
    for (k = 0; k < sharing_edit.count && k < SHARING_CHATS; ++k) {
        const tg_gui_folder_chat *c = &sharing_edit.chat[k];

        sharing.can[k] = !c->is_user && !c->is_self && !c->out;
        sharing.on[k] = sharing.can[k];
        ++sharing.count;
    }
    set->page = SHARING_NEW;
    return SHARING_PAGE;
}

int sharing_choose(settings *set, tg_gui_state *state, int k)
{
    state->status[0] = '\0';
    if (k == 0) {
        return SHARING_COPY;
    }
    if (k == 1) {
        set->page = SHARING_QR;
        return SHARING_PAGE;
    }
    if (k != 2) {
        return SHARING_DONE;
    }
    SETTINGS_PUT(set->ask, SHARING_TEXT_ASK);
    SETTINGS_PUT(set->answers, SHARING_TEXT_ANSWERS);
    return SHARING_ASK;
}

int sharing_yes(settings *set, tg_gui_state *state)
{
    char why[48];
    int rc = tg_gui_session_folder_link_drop(sharing.folder, sharing.link,
                                             why, sizeof(why), stdout);

    set->page = SHARING_LINKS;
    if (sharing_said(state, rc, why)) {
        (void)sharing_read(state);
    }
    return SHARING_DONE;
}

int sharing_save(settings *set, tg_gui_state *state)
{
    char why[48];
    int some = 0;
    int rc;
    int k;

    state->status[0] = '\0';
    for (k = 0; k < sharing.count; ++k) {
        some += sharing.on[k];
    }
    if (some == 0) {
        column_plain(state->status, sizeof(state->status),
                     SHARING_TEXT_NOBODY);
        return SHARING_DONE;
    }
    if (set->page == SHARING_JOIN) {
        rc = tg_gui_session_shared_join(sharing.slug, sharing.on, why,
                                        sizeof(why), stdout);
        return sharing_said(state, rc, why) ? SHARING_OUT : SHARING_DONE;
    }
    rc = tg_gui_session_folder_link_new(sharing.on, why, sizeof(why), stdout);
    if (!sharing_said(state, rc, why)) {
        return SHARING_DONE;
    }
    set->page = SHARING_LINKS;
    (void)sharing_read(state);
    return SHARING_PAGE;
}
