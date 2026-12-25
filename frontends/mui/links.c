/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See links.h.
 */

#include "links.h"

#include "account.h"
#include "column.h"
#include "tg_business.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

#define LINKS_LETTERS 1000 /* of a text written here */

/* What a page's rows do. */
#define LINKS_ADD 1
#define LINKS_COPY 2
#define LINKS_NAME 3
#define LINKS_TEXT 4
#define LINKS_DELETE 5
#define LINKS_STICKER_OFF 6
#define LINKS_RESET 7
#define LINKS_ONE 100 /* + which link */

static char links_open[80]; /* the address of the one that is open */
static int links_box;       /* what the box is for: LINKS_ADD... */
static tg_business_intro links_intro; /* as it is being changed */

int links_is_page(int page)
{
    return page >= BUSINESS_LINKS && page <= BUSINESS_INTRO;
}

const char *links_title(int page)
{
    return page == BUSINESS_INTRO  ? TG_STR(MSG_M_BIZ_INTRO)
           : page == BUSINESS_LINK ? TG_STR(MSG_X_LINK_EDIT)
                                   : TG_STR(MSG_M_BIZ_LINKS);
}

const char *links_which(void)
{
    return links_open;
}

/* Where the open one is in the list, -1 = it has gone. */
static int links_at(void)
{
    const tg_business_link *one;
    int k;

    for (k = 0; (one = tg_gui_session_chat_link(k)) != 0; ++k) {
        if (strcmp(one->link, links_open) == 0) {
            return k;
        }
    }
    return -1;
}

int links_read(int page)
{
    return page != BUSINESS_INTRO && tg_gui_session_chat_links(stdout) < 0
               ? -1
               : 0;
}

/* An address without the "https://" that they all have. */
static const char *links_short(const char *link)
{
    return strncmp(link, "https://", 8) == 0 ? link + 8 : link;
}

/* A text and, under it, what it is. */
static void links_field(settings *set, int id, int icon, const char *text,
                        const char *what)
{
    dv_info_row *row = settings_add(set, DV_INFO_FIELD, id, icon, "");

    row->text = text;
    row->sub = what;
}

/* Whether a text can be written again in a field of this window: of one
   line, not too long, and with letters that it has. */
static int links_fits(const char *text)
{
    static char shown[4100];
    static char back[4100];

    tg_gui_driver_text_from_utf8(shown, sizeof(shown), text);
    business_utf8(back, sizeof(back), shown);
    return strlen(shown) <= LINKS_LETTERS && strchr(text, '\n') == 0 &&
           strcmp(back, text) == 0;
}

/* "Title", from the text that has a colon after it. */
static void links_title_word(char *out, unsigned long size)
{
    unsigned long n;

    column_plain(out, size, TG_STR(MSG_W_TITLE_FIELD));
    for (n = strlen(out);
         n > 0UL && (out[n - 1UL] == ':' || out[n - 1UL] == ' '); --n) {
        out[n - 1UL] = '\0';
    }
}

/* All of them. */
static void links_all(settings *set)
{
    static char said[TG_BUSINESS_LINKS][2][136];
    const tg_business_link *one;
    int k;

    (void)settings_add(set, DV_INFO_MORE, LINKS_ADD, DV_INFO_NO_ICON,
                       TG_STR(MSG_M_BIZ_LINK_NEW));
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; k < TG_BUSINESS_LINKS &&
                (one = tg_gui_session_chat_link(k)) != 0;
         ++k) {
        char *under = said[k][1];

        tg_gui_driver_text_from_utf8(said[k][0], sizeof(said[k][0]),
                                     one->name[0] != '\0'
                                         ? one->name
                                         : links_short(one->link));
        tg_locale_format(under, 64UL, TG_STR(MSG_M_BIZ_CLICKS), one->views);
        if (one->text[0] != '\0') {
            strcat(under, " - ");
            tg_gui_driver_text_from_utf8(under + strlen(under),
                                         sizeof(said[k][1]) - strlen(under),
                                         one->text);
        }
        links_field(set, LINKS_ONE + k, k == 0 ? DV_ICON_LINK : -1,
                    said[k][0], under);
    }
    if (k > 0) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    }
    business_note(set, TG_STR(MSG_M_BIZ_LINKS_NOTE));
}

/* One of them. */
static void links_one(settings *set)
{
    static char text[4100];
    static char name[136];
    static char clicks[64];
    const tg_business_link *one = tg_gui_session_chat_link(links_at());

    if (one == 0) {
        return;
    }
    tg_gui_driver_text_from_utf8(text, sizeof(text), one->text);
    tg_gui_driver_text_from_utf8(name, sizeof(name), one->name);
    tg_locale_format(clicks, sizeof(clicks), TG_STR(MSG_M_BIZ_CLICKS),
                     one->views);
    links_field(set, LINKS_COPY, DV_ICON_LINK, links_short(one->link),
                clicks);
    if (text[0] != '\0') {
        links_field(set, links_fits(one->text) ? LINKS_TEXT : 0,
                    DV_ICON_COMMENTS, text, TG_STR(MSG_M_BIZ_LINK_TEXT));
    } else {
        business_door(set, LINKS_TEXT, DV_ICON_COMMENTS,
                      TG_STR(MSG_M_BIZ_LINK_TEXT), TG_STR(MSG_W_V_NONE));
    }
    if (name[0] != '\0') {
        links_field(set, LINKS_NAME, DV_ICON_EDIT, name,
                    TG_STR(MSG_M_BIZ_LINK_NAME));
    } else {
        business_door(set, LINKS_NAME, DV_ICON_EDIT,
                      TG_STR(MSG_M_BIZ_LINK_NAME), TG_STR(MSG_W_V_NONE));
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_LINE, LINKS_COPY, DV_ICON_COPY,
                       TG_STR(MSG_M_COPY_LINK));
    (void)settings_add(set, DV_INFO_DANGER, LINKS_DELETE, DV_ICON_DELETE,
                       TG_STR(MSG_G_DELETE));
}

/* What is read before the first message. */
static void links_intro_rows(settings *set)
{
    static char title[136];
    static char text[300];
    char word[40];

    links_title_word(word, sizeof(word));
    tg_gui_driver_text_from_utf8(title, sizeof(title), links_intro.title);
    tg_gui_driver_text_from_utf8(text, sizeof(text), links_intro.text);
    business_door(set, LINKS_NAME, DV_ICON_EDIT, word,
                  title[0] != '\0' ? title : TG_STR(MSG_W_V_NONE));
    if (text[0] != '\0') {
        links_field(set, LINKS_NAME, DV_ICON_COMMENTS, text,
                    TG_STR(MSG_S_MESSAGE));
    } else {
        business_door(set, LINKS_NAME, DV_ICON_COMMENTS,
                      TG_STR(MSG_S_MESSAGE), TG_STR(MSG_W_V_NONE));
    }
    if (links_intro.sticker.has_document) {
        column_plain(word, sizeof(word), TG_STR(MSG_G_STICKER));
        (void)settings_add(set, DV_INFO_LINE, 0, DV_ICON_SMILE, word);
        (void)settings_add(set, DV_INFO_DANGER, LINKS_STICKER_OFF,
                           DV_INFO_NO_ICON, TG_STR(MSG_M_REMOVE));
    }
    if (links_intro.there) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        (void)settings_add(set, DV_INFO_DANGER, LINKS_RESET, DV_ICON_DELETE,
                           TG_STR(MSG_M_BIZ_INTRO_RESET));
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    business_note(set, TG_STR(MSG_M_BIZ_INTRO_NOTE));
}

void links_rows(settings *set, int page)
{
    if (page == BUSINESS_LINKS) {
        links_all(set);
    } else if (page == BUSINESS_LINK) {
        links_one(set);
    } else {
        links_intro_rows(set);
    }
}

/* ---- The boxes ---- */

/* One more field of the box, with a text in it (UTF-8). */
static void links_box_add(business_box *f, const char *label,
                          const char *text, int most)
{
    static char kept[BUSINESS_FIELDS][LINKS_LETTERS + 1];
    int k = f->count++;

    tg_gui_driver_text_from_utf8(kept[k], sizeof(kept[k]), text);
    f->label[k] = label;
    f->text[k] = kept[k];
    f->most[k] = most;
}

/* The box of what was pressed. */
static int links_form(int page, int id)
{
    static char word[40];
    const tg_business_link *one =
        page == BUSINESS_LINK ? tg_gui_session_chat_link(links_at()) : 0;
    business_box *f = business_box_new();

    links_box = id;
    f->go = TG_STR(MSG_W_SAVE);
    if (page == BUSINESS_INTRO) {
        links_title_word(word, sizeof(word));
        f->title = TG_STR(MSG_M_BIZ_INTRO);
        f->go = TG_STR(MSG_W_OK_WORD);
        links_box_add(f, word, links_intro.title, TG_BUSINESS_TITLE);
        links_box_add(f, TG_STR(MSG_S_MESSAGE), links_intro.text,
                      TG_BUSINESS_ABOUT);
        return BUSINESS_FORM;
    }
    f->title = id == LINKS_ADD ? TG_STR(MSG_M_BIZ_LINK_NEW)
                               : TG_STR(MSG_X_LINK_EDIT);
    if (id != LINKS_NAME) {
        links_box_add(f, TG_STR(MSG_M_BIZ_LINK_TEXT),
                      one != 0 ? one->text : "", LINKS_LETTERS);
    }
    if (id != LINKS_TEXT) {
        links_box_add(f, TG_STR(MSG_M_BIZ_LINK_NAME),
                      one != 0 ? one->name : "", TG_BUSINESS_LINK_NAME);
    }
    return BUSINESS_FORM;
}

/* What was written in place of a text (UTF-8). One left as it was shown
   stays as it was, also with letters this window does not have. 1 = it is
   another one. */
static int links_take(char *text, unsigned long size, const char *typed,
                      int most)
{
    static char shown[LINKS_LETTERS + 1];
    static char fresh[4 * LINKS_LETTERS + 16];

    tg_gui_driver_text_from_utf8(shown, sizeof(shown), text);
    if (strcmp(shown, typed) == 0) {
        return 0;
    }
    business_utf8(fresh, sizeof(fresh), typed);
    business_letters(text, size, fresh, most);
    return 1;
}

const char *links_typed(settings *set, tg_gui_state *state,
                        const char *const *text)
{
    static tg_business_link link;
    static char refused[sizeof(state->status)];
    const tg_business_link *one = tg_gui_session_chat_link(links_at());
    char why[48];
    int changed = links_box == LINKS_ADD;
    int rc;

    if (set->page == BUSINESS_INTRO) {
        (void)links_take(links_intro.title, sizeof(links_intro.title),
                         text[0], TG_BUSINESS_TITLE);
        (void)links_take(links_intro.text, sizeof(links_intro.text), text[1],
                         TG_BUSINESS_ABOUT);
        links_intro.there = links_intro.title[0] != '\0' ||
                            links_intro.text[0] != '\0' ||
                            links_intro.sticker.has_document;
        return 0;
    }
    memset(&link, 0, sizeof(link));
    if (links_box != LINKS_ADD) {
        if (one == 0) {
            return 0;
        }
        link = *one;
    }
    if (links_box != LINKS_NAME &&
        links_take(link.text, sizeof(link.text), text[0], LINKS_LETTERS)) {
        link.style_n = 0UL; /* they were for the other text */
        changed = 1;
    }
    if (links_box != LINKS_TEXT &&
        links_take(link.name, sizeof(link.name),
                   text[links_box == LINKS_ADD ? 1 : 0],
                   TG_BUSINESS_LINK_NAME)) {
        changed = 1;
    }
    if (!changed) {
        return 0;
    }
    why[0] = '\0';
    rc = tg_gui_session_chat_link_save(&link, why, sizeof(why), stdout);
    account_told(state, rc, why, "");
    if (rc == 0) {
        return 0;
    }
    strcpy(refused, state->status); /* it stays in the box */
    state->status[0] = '\0';
    return refused;
}

/* ---- What is pressed ---- */

/* The intro: nothing is sent before it is saved. */
static int links_intro_do(int id)
{
    if (id == LINKS_NAME) {
        return links_form(BUSINESS_INTRO, id);
    }
    if (id == LINKS_RESET) {
        memset(&links_intro, 0, sizeof(links_intro));
    } else if (id == LINKS_STICKER_OFF) {
        memset(&links_intro.sticker, 0, sizeof(links_intro.sticker));
        links_intro.there = links_intro.title[0] != '\0' ||
                            links_intro.text[0] != '\0';
    }
    return BUSINESS_DONE;
}

int links_do(settings *set, tg_gui_state *state, int id)
{
    const tg_business_link *one;

    (void)state;
    if (set->page == BUSINESS_INTRO) {
        return links_intro_do(id);
    }
    if (set->page == BUSINESS_LINKS) {
        one = tg_gui_session_chat_link(id - LINKS_ONE);
        if (id == LINKS_ADD) {
            return links_form(set->page, id);
        }
        if (one != 0) {
            strcpy(links_open, one->link);
            set->page = BUSINESS_LINK;
            return BUSINESS_PAGE;
        }
        return BUSINESS_DONE;
    }
    switch (id) {
    case LINKS_COPY:
        return BUSINESS_COPY;
    case LINKS_NAME:
    case LINKS_TEXT:
        return links_form(set->page, id);
    case LINKS_DELETE:
        SETTINGS_PUT(set->ask, TG_STR(MSG_M_BIZ_LINK_SURE));
        SETTINGS_PUT(set->answers, TG_STR(MSG_RQ_DELETE_CANCEL));
        return BUSINESS_ASK;
    default:
        return BUSINESS_DONE;
    }
}

int links_yes(settings *set, tg_gui_state *state)
{
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_chat_link_delete(links_at(), why, sizeof(why),
                                         stdout);
    account_told(state, rc, why, "");
    if (rc != 0) {
        return BUSINESS_DONE;
    }
    set->page = BUSINESS_LINKS;
    return BUSINESS_BACK;
}

/* ---- Saving the intro ---- */

void links_intro_begin(void)
{
    links_intro = tg_gui_session_business()->intro;
}

int links_changed(void)
{
    const tg_business_intro *was = &tg_gui_session_business()->intro;

    return links_intro.there != was->there ||
           strcmp(links_intro.title, was->title) != 0 ||
           strcmp(links_intro.text, was->text) != 0 ||
           links_intro.sticker.has_document != was->sticker.has_document;
}

int links_save(tg_gui_state *state)
{
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_business_intro(&links_intro, why, sizeof(why),
                                       stdout);
    account_told(state, rc, why, "");
    return rc;
}
