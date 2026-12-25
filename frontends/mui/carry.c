/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See carry.h.
 */
#include <stdio.h>
#include <string.h>

#include "carry.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_gui_driver.h"

#define CARRY_BEATS 3 /* of the window: the words stay as they are */
#define CARRY_LINK 280

static unsigned long carry_ids[TG_GUI_MAX_MESSAGES];
static int carry_count;
static int carry_hide; /* 1 = who wrote them, 2 = their captions too */
static int carry_captions; /* some have one */
static unsigned long carry_from;
static unsigned long carry_dest;
static char carry_who[TG_GUI_NAME_MAX];
static char carry_words[TG_GUI_REPLY_MAX];

static char carry_link[CARRY_LINK]; /* the first one of the text */
static char carry_said[TG_GUI_REPLY_MAX * 2]; /* its page */
static int carry_wait;
static int carry_off; /* no page wanted with carry_link */

static void carry_copy(char *out, unsigned long size, const char *from)
{
    out[0] = '\0';
    strncat(out, from, (size_t)size - 1U);
}

int carry_take(const tg_gui_state *state, unsigned long id, int picked,
               unsigned long to)
{
    int k;
    int i;

    carry_drop();
    if (picked) {
        carry_count = tg_gui_pick_ids(state, carry_ids, TG_GUI_MAX_MESSAGES,
                                      TG_GUI_PICK_ALL);
    } else if (id != 0UL) {
        carry_ids[0] = id;
        carry_count = 1;
    }
    for (i = 0; i < state->message_count; ++i) {
        const tg_gui_message *m = &state->messages[i];
        static char words[TG_GUI_MSG_TEXT_MAX];
        static char plain[TG_GUI_MSG_TEXT_MAX];

        for (k = 0; k < carry_count && carry_ids[k] != m->id; ++k) {
            ;
        }
        if (k == carry_count) {
            continue;
        }
        if (m->photo_id_hi != 0UL || m->photo_id_lo != 0UL) {
            tg_gui_message_words(m, words, sizeof(words));
            carry_captions |= words[0] != '\0' && !m->photo_is_link;
        }
        carry_copy(carry_who, sizeof(carry_who),
                           m->sender[0] != '\0' ? m->sender : state->title);
        tg_gui_strip_markers(plain, sizeof(plain), m->text);
        carry_copy(carry_words, sizeof(carry_words), plain);
    }
    carry_from = tg_gui_session_current_peer_index();
    carry_dest = to;
    return carry_count > 0;
}

void carry_to(unsigned long to)
{
    carry_dest = to;
}

void carry_drop(void)
{
    carry_count = 0;
    carry_hide = 0;
    carry_captions = 0;
    carry_dest = 0UL;
    carry_who[0] = '\0';
    carry_words[0] = '\0';
}

int carry_here(const tg_gui_state *state)
{
    return carry_count > 0 && state->title[0] != '\0' &&
                   (!state->forum_open || state->topic_open != 0UL) &&
                   carry_dest == tg_gui_session_current_peer_index()
               ? carry_count
               : 0;
}

void carry_says(char *title, unsigned long title_size, char *text,
                unsigned long text_size)
{
    if (carry_count > 1) {
        tg_locale_format(title, title_size, TG_STR(MSG_M_FORWARDS_D),
                         carry_count);
    } else {
        carry_copy(title, title_size, carry_who);
    }
    carry_copy(text, text_size,
                       carry_hide ? TG_STR(MSG_M_NO_SENDERS) : carry_words);
}

static void carry_item(dv_popup *p, int id, int icon, const char *text)
{
    dv_menu_item *item = &p->item[p->count++];

    item->id = id;
    item->icon = icon;
    item->apart = 0;
    carry_copy(item->text, sizeof(item->text), text);
}

void carry_menu(dv_popup *p)
{
    p->count = 0;
    p->reacts = 0;
    carry_item(p, CARRY_NAMES, DV_ICON_PERSON,
               carry_hide ? TG_STR(MSG_M_SHOW_SENDERS)
                          : TG_STR(MSG_M_HIDE_SENDERS));
    if (carry_captions) {
        carry_item(p, CARRY_CAPTIONS, DV_ICON_PHOTO,
                   carry_hide == 2 ? TG_STR(MSG_M_SHOW_CAPTIONS)
                                   : TG_STR(MSG_M_HIDE_CAPTIONS));
    }
    carry_item(p, CARRY_OTHER, DV_ICON_FORWARD, TG_STR(MSG_M_OTHER_CHAT));
    carry_item(p, CARRY_NOT, DV_ICON_CLOSE, TG_STR(MSG_M_NO_FORWARD));
}

int carry_turn(int what)
{
    if (what == CARRY_NAMES) {
        carry_hide = carry_hide ? 0 : 1;
    } else if (what == CARRY_CAPTIONS) {
        /* without captions they go without names, as Telegram has it */
        carry_hide = carry_hide == 2 ? 1 : 2;
    } else {
        return 0;
    }
    return 1;
}

int carry_go(FILE *stream)
{
    int rc = tg_gui_session_forward_from(carry_from, carry_ids, carry_count,
                                         carry_dest, carry_hide, stream);

    if (rc == 0) {
        carry_drop();
    }
    return rc;
}

int carry_typed(const char *input)
{
    static tg_gui_message m; /* the core looks for links in these */
    char link[CARRY_LINK];
    int shown = carry_said[0] != '\0';

    link[0] = '\0';
    if (input != 0) {
        carry_copy(m.text, sizeof(m.text), input);
        if (!tg_gui_first_url(&m, link, sizeof(link))) {
            link[0] = '\0';
        }
    }
    if (strcmp(link, carry_link) == 0) {
        return 0;
    }
    strcpy(carry_link, link);
    carry_said[0] = '\0';
    carry_off = 0;
    carry_wait = link[0] != '\0' ? CARRY_BEATS : 0;
    return shown;
}

int carry_beat(FILE *stream)
{
    if (carry_wait == 0 || --carry_wait > 0) {
        return 0;
    }
    return tg_gui_session_link_preview(carry_link, carry_said,
                                       sizeof(carry_said), stream);
}

int carry_page(char *title, unsigned long title_size, char *text,
               unsigned long text_size)
{
    char *at;

    if (carry_said[0] == '\0' || carry_off) {
        return 0;
    }
    /* "[Link: Site - Title]" and the words under it */
    carry_copy(title, title_size, TG_STR(MSG_M_LINK_PREVIEW));
    carry_copy(text, text_size, carry_said);
    at = text[0] == '[' ? strchr(text, ' ') : 0;
    if (at != 0) {
        memmove(text, at + 1, strlen(at + 1) + 1U);
        at = strchr(text, ']');
        if (at != 0) {
            *at = '\0';
        }
    }
    return 1;
}

void carry_page_off(void)
{
    carry_off = 1;
}

int carry_plain(void)
{
    return carry_link[0] != '\0' && carry_off;
}

/* The strip's words, and how a turn of the menu leaves the next one. */
int carry_self_test(void)
{
    static tg_gui_state state;
    static dv_popup p;
    char title[64];
    char text[64];
    int ok;

    memset(&state, 0, sizeof(state));
    strcpy(state.title, "Amici");
    state.message_count = 2;
    state.messages[0].id = 7UL;
    strcpy(state.messages[0].sender, "Anna");
    strcpy(state.messages[0].text, "ciao");
    state.messages[1].id = 8UL;
    state.messages[1].photo_id_lo = 1UL;
    strcpy(state.messages[1].text, "al mare");
    ok = carry_take(&state, 7UL, 0, 0UL) && !carry_captions;
    carry_says(title, sizeof(title), text, sizeof(text));
    ok = ok && strcmp(title, "Anna") == 0 && strcmp(text, "ciao") == 0;
    ok = ok && carry_take(&state, 8UL, 0, 0UL) && carry_captions;
    carry_menu(&p);
    ok = ok && p.count == 4 && carry_turn(CARRY_CAPTIONS) &&
         carry_hide == 2 && carry_turn(CARRY_CAPTIONS) && carry_hide == 1 &&
         carry_turn(CARRY_NAMES) && carry_hide == 0 &&
         !carry_turn(CARRY_NOT);
    carry_drop();
    ok = ok && !carry_here(&state);
    /* a page is asked for once, and not after it was taken off */
    ok = ok && !carry_typed("vedi https://a.b/c qui") && carry_wait > 0;
    strcpy(carry_said, "[Link: Site - Name]\nwords");
    ok = ok && carry_page(title, sizeof(title), text, sizeof(text)) &&
         strcmp(text, "Site - Name") == 0 && !carry_plain();
    carry_page_off();
    ok = ok && carry_plain() &&
         !carry_page(title, sizeof(title), text, sizeof(text)) &&
         !carry_typed("vedi https://a.b/c qui!") && carry_plain() &&
         carry_typed("") && !carry_plain();
    return ok ? 0 : 2;
}
