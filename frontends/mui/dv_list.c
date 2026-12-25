/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The chat list as Telegram Desktop draws it: rows of 62 pixels, the
 * picture, the name with the date at its right, the last message with the
 * unread badge at its right.
 */

#include "dv.h"

#include "tg_gui_driver.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

static const dv_strip *dv_told = 0; /* who has stories */

static const dv_strip *dv_often = 0;

void dv_list_often(const dv_strip *strip)
{
    dv_often = strip;
}

void dv_list_told(const dv_strip *strip)
{
    dv_told = strip;
}

/* Their row, over everything else: in the list of all chats alone. */
static int dv_list_strip(const tg_gui_state *state)
{
    if (dv_often != 0 && dv_often->count > 0 && state->in_search) {
        return DV_STRIP_H;
    }
    return dv_told != 0 && dv_told->count > 0 && !state->topic_view &&
                   !state->forward_pick_active && !state->archive_view &&
                   !state->in_search && !state->in_filter &&
                   !state->community_view
               ? DV_STRIP_H
               : 0;
}

/* The room over the first chat: the row that opens the Archive, or over the
   Archive (and a community's chats) the way back. */
static int dv_list_first(const tg_gui_state *state)
{
    if (state->topic_view || state->forward_pick_active) {
        return 0;
    }
    if (state->archive_view) {
        return DV_LIST_BACK_H;
    }
    if (state->in_search || state->in_filter) {
        return dv_list_strip(state);
    }
    if (state->community_view) {
        return DV_LIST_BACK_H;
    }
    return dv_list_strip(state) +
           (state->archive_band && !state->archive_away ? DV_ROW_H : 0);
}

static const dv_list_head *dv_heads;
static int dv_head_count;

void dv_list_heads(const dv_list_head *heads, int count)
{
    dv_heads = heads;
    dv_head_count = count;
}

static void (*dv_look)(const tg_gui_chat *chat, tg_gui_row_look *out);
static int (*dv_forum)(const tg_gui_chat *chat);

/* Who tells a row's marks: what it is, verified, its ticks; and, quickly,
   whether it is a forum's. */
void dv_list_looks(void (*look)(const tg_gui_chat *chat,
                                tg_gui_row_look *out),
                   int (*forum)(const tg_gui_chat *chat))
{
    dv_look = look;
    dv_forum = forum;
}

static int (*dv_tags)(const tg_gui_chat *chat, tg_gui_folder_tag *out,
                      int max) = 0;

void dv_list_tags(int (*tags)(const tg_gui_chat *chat, tg_gui_folder_tag *out,
                              int max))
{
    dv_tags = tags;
}

static int (*dv_icon_of)(unsigned long hi, unsigned long lo) = 0;
static int (*dv_topic_icon)(unsigned long topic) = 0;

void dv_list_icons(int (*custom)(unsigned long hi, unsigned long lo),
                   int (*topic)(unsigned long topic))
{
    dv_icon_of = custom;
    dv_topic_icon = topic;
}

int dv_open_verified(const tg_gui_state *state)
{
    tg_gui_row_look look;

    memset(&look, 0, sizeof(look));
    if (dv_look != 0 && state->open_chat_valid) {
        dv_look(&state->open_chat, &look);
    }
    return look.verified;
}

/* The saved messages are this account's own chat, not its name. */
static void dv_chat_marks(const tg_gui_chat *chat, dv_marks *m)
{
    memset(m, 0, sizeof(*m));
    if (chat->index != 0UL && chat->index != TG_GUI_SAVED_PEER_INDEX &&
        chat->initials[0] != DV_LIST_SAVED &&
        !TG_GUI_IS_COMMUNITY_ROW(chat->index)) {
        m->is_user = !chat->is_group;
        m->id_hi = chat->peer_id_hi;
        m->id_lo = chat->peer_id_lo;
    }
    m->rgb = DV_C_ACTIVE;
    m->seal = DV_C_ACTIVE;
    m->tick = DV_C_ON;
}

void dv_open_marks(const tg_gui_state *state, dv_marks *m)
{
    memset(m, 0, sizeof(*m));
    if (state->open_chat_valid) {
        dv_chat_marks(&state->open_chat, m);
        m->verified = dv_open_verified(state);
        m->both = 1;
    }
}

void dv_seal(dv_canvas *c, int x, int middle, unsigned long rgb,
             unsigned long tick)
{
    int half = dv_icon_size(DV_ICON_SEAL) / 2;

    dv_icon(c, DV_ICON_SEAL, x, middle - half, rgb);
    dv_icon(c, DV_ICON_SEAL_TICK, x, middle - half, tick);
}

/* The rows that may have more than two lines: not the results of a search. */
static int dv_list_rich(const tg_gui_state *state, int row)
{
    return row >= 0 && row < state->chat_count && !state->topic_view &&
           !state->in_search && !state->in_filter &&
           !state->forward_pick_active;
}

/* A forum has a line more, with its topics. */
static int dv_list_is_forum(const tg_gui_state *state, int row)
{
    return dv_forum != 0 && dv_list_rich(state, row) &&
           dv_forum(&state->chats[row]);
}

int dv_list_row_h(const tg_gui_state *state, int row)
{
    if (state->topic_view && row >= 0 && row < state->chat_count &&
        state->chats[row].index == TG_GUI_TOPIC_BACK_INDEX) {
        return 0; /* the way back stands over the list */
    }
    return (dv_list_is_forum(state, row) ? DV_ROW_FORUM_H : DV_ROW_H) +
           (dv_tags != 0 && dv_list_rich(state, row) &&
                    dv_tags(&state->chats[row], 0, 1) > 0
                ? DV_ROW_TAGS_H
                : 0);
}

/* One with nothing under it is there only for what can be clicked in it. */
static int dv_head_seen(const tg_gui_state *state, int k)
{
    return dv_heads[k].row < state->chat_count ||
           (dv_heads[k].row == state->chat_count && dv_heads[k].more != 0);
}

int dv_list_row_y(const tg_gui_state *state, int row)
{
    int y = dv_list_first(state);
    int k;

    for (k = 0; k < row; ++k) {
        y += dv_list_row_h(state, k);
    }
    for (k = 0; k < dv_head_count && state->in_search; ++k) {
        y += dv_heads[k].row <= row && dv_head_seen(state, k)
                 ? DV_LIST_HEAD_H
                 : 0;
    }
    return y;
}

int dv_list_head_at(const tg_gui_state *state, int y)
{
    int k;

    for (k = 0; k < dv_head_count && state->in_search; ++k) {
        int top = dv_list_row_y(state, dv_heads[k].row);

        if (dv_heads[k].more != 0 && dv_head_seen(state, k) &&
            y >= top - DV_LIST_HEAD_H && y < top) {
            return k;
        }
    }
    return -1;
}

int dv_list_height(const tg_gui_state *state)
{
    return dv_list_row_y(state, state->chat_count);
}

int dv_list_row_at(const tg_gui_state *state, int y)
{
    int first = dv_list_first(state);
    int row = (y - first) / DV_ROW_H; /* this one or, over it, another */

    if (y >= 0 && y < first) {
        return y < dv_list_strip(state) ? DV_LIST_STORIES : DV_LIST_ARCHIVE;
    }
    row += state->topic_view; /* the first one has no height */
    row = row >= state->chat_count ? state->chat_count - 1 : row;
    while (row > 0 && dv_list_row_y(state, row) > y) {
        --row; /* there are strips over it */
    }
    return y < 0 || row < 0 || y < dv_list_row_y(state, row) ||
                   y >= dv_list_row_y(state, row) + dv_list_row_h(state, row)
               ? -1
               : row;
}

/* The badge at the right of the second line; returns the room it takes. */
static int dv_list_badge(dv_canvas *c, const tg_gui_chat *chat, int unread,
                         int right, int y, int active, int mention)
{
    char text[16];
    int size;
    int w;

    if (unread <= 0 && !chat->unread_mark) {
        if (!chat->pinned) {
            return 0;
        }
        size = dv_icon_size(DV_ICON_PIN_FULL);
        dv_icon(c, DV_ICON_PIN_FULL, right - size, y + (DV_BADGE_H - size) / 2,
                active ? DV_C_ROW_FG : DV_C_MUTED);
        return size + DV_BADGE_PAD;
    }
    text[0] = '\0';
    if (unread > 0) {
        if (unread > 99999) {
            strcpy(text, "99999");
        } else {
            sprintf(text, "%d", unread);
        }
    }
    w = dv_text_width(c, DV_FONT_SMALL, text, (unsigned long)strlen(text));
    size = w + 2 * DV_BADGE_PAD;
    if (size < DV_BADGE_H) {
        size = DV_BADGE_H;
    }
    dv_round(c, right - size, y, size, DV_BADGE_H, DV_BADGE_H, DV_BADGE_H,
             DV_BADGE_H, DV_BADGE_H,
             active ? DV_C_ROW_FG : chat->muted ? DV_C_MUTED : DV_C_ACTIVE,
             255);
    (void)dv_text(c, DV_FONT_SMALL, active ? DV_C_ROW_ACTIVE : DV_C_ON,
                  right - size + (size - w) / 2,
                  y + (DV_BADGE_H - c->height[DV_FONT_SMALL]) / 2 +
                      c->ascent[DV_FONT_SMALL],
                  text, (unsigned long)strlen(text));
    if (mention) { /* an "@" before it, never grey */
        right -= size + 4;
        w = dv_text_width(c, DV_FONT_SMALL, "@", 1UL);
        dv_round(c, right - DV_BADGE_H, y, DV_BADGE_H, DV_BADGE_H, DV_BADGE_H,
                 DV_BADGE_H, DV_BADGE_H, DV_BADGE_H,
                 active ? DV_C_ROW_FG : DV_C_ACTIVE, 255);
        (void)dv_text(c, DV_FONT_SMALL, active ? DV_C_ROW_ACTIVE : DV_C_ON,
                      right - DV_BADGE_H + (DV_BADGE_H - w + 1) / 2,
                      y + (DV_BADGE_H - c->height[DV_FONT_SMALL]) / 2 +
                          c->ascent[DV_FONT_SMALL] - 1,
                      "@", 1UL);
        size += DV_BADGE_H + 4;
    }
    return size + DV_BADGE_PAD;
}

/* A drawing in a disc, where a chat has its picture. */
static void dv_list_sign(dv_canvas *c, int x, int y, int icon,
                         unsigned long rgb)
{
    int size = dv_icon_size(icon);
    int half = DV_ROW_PHOTO / 2;

    dv_round(c, x + DV_ROW_PAD_X, y + DV_ROW_PAD_Y, DV_ROW_PHOTO,
             DV_ROW_PHOTO, half, half, half, half, rgb, 255);
    dv_icon(c, icon, x + DV_ROW_PAD_X + (DV_ROW_PHOTO - size) / 2,
            y + DV_ROW_PAD_Y + (DV_ROW_PHOTO - size) / 2, DV_C_ON);
}

/* When the last message is from: the hour today, the day of the week in the
   week before, then the date. The row's own text when it is not known. */
static void dv_list_when(char *out, const tg_gui_chat *chat,
                         unsigned long when, unsigned long today)
{
    unsigned long day = when / TG_GUI_DAY_SECONDS + 1UL;

    strcpy(out, chat->time);
    if (out[0] == '\0' || when == 0UL || today == 0UL || day >= today) {
        return;
    }
    if (today - day < 7UL) {
        const char *week = TG_STR(MSG_DV_WEEKDAYS);
        int k = (int)((day + 2UL) % 7UL); /* day 1 was a Thursday */
        int n = 0;

        while (k > 0 && *week != '\0') {
            k -= *week++ == ' ';
        }
        while (week[n] != '\0' && week[n] != ' ' && n < 11) {
            out[n] = week[n];
            ++n;
        }
        out[n] = '\0';
    } else {
        int year;
        int month;
        int mday;

        dv_date_of(day, &year, &month, &mday);
        sprintf(out, "%02d.%02d.%02d", mday % 100, month % 100, year % 100);
    }
}

/* Where the names of the topics are, as last painted. */
#define DV_LIST_HITS 12
static struct {
    unsigned long chat;
    int count;
    unsigned long id[TG_GUI_ROW_TOPICS];
    int from[TG_GUI_ROW_TOPICS];
    int to[TG_GUI_ROW_TOPICS];
} dv_hits[DV_LIST_HITS];

unsigned long dv_list_topic_at(const tg_gui_state *state, int x, int y)
{
    int row = dv_list_row_at(state, y);
    int k;
    int i;

    if (!dv_list_is_forum(state, row)) {
        return 0UL;
    }
    y -= dv_list_row_y(state, row);
    if (y < DV_ROW_TOPICS_Y - 2 || y >= DV_ROW_FORUM_TEXT_Y - 2) {
        return 0UL;
    }
    for (k = 0; k < DV_LIST_HITS; ++k) {
        for (i = 0; dv_hits[k].chat == state->chats[row].index &&
                    i < dv_hits[k].count; ++i) {
            if (x >= dv_hits[k].from[i] && x < dv_hits[k].to[i]) {
                return dv_hits[k].id[i];
            }
        }
    }
    return 0UL;
}

/* The last topics of a forum, the ones with something unread brighter. */
static void dv_list_topics(dv_canvas *c, const tg_gui_row_look *look,
                           unsigned long chat, int x, int y, int right,
                           int active, int list_x)
{
    static int next = 0;
    int hit = 0;
    int base = y + c->ascent[DV_FONT_TEXT];
    int size = 14;
    int top = y + (c->height[DV_FONT_TEXT] - size) / 2;
    int k;

    while (hit < DV_LIST_HITS && dv_hits[hit].chat != chat) {
        ++hit;
    }
    if (hit == DV_LIST_HITS) {
        hit = next;
        next = (next + 1) % DV_LIST_HITS;
    }
    dv_hits[hit].chat = chat;
    dv_hits[hit].count = 0;
    for (k = 0; k < look->topic_count && right - x > size + 24; ++k) {
        const tg_gui_row_topic *t = &look->topics[k];
        int from = x;
        int icon = dv_icon_of != 0 && t->color != 0UL
                       ? dv_icon_of(t->icon_hi, t->icon_lo)
                       : -1;
        unsigned long rgb = active      ? DV_C_ROW_FG
                            : t->unread ? DV_C_BOLD
                                        : DV_C_SUB;

        if (t->color == 0UL) {
            x += dv_text(c, DV_FONT_TEXT, rgb, x, base, "# ", 2UL);
        } else if (icon >= 0) {
            dv_emoji_nth(c, (unsigned long)icon, x - 1,
                         y + (c->height[DV_FONT_TEXT] - DV_EMOJI_SIZE) / 2,
                         DV_EMOJI_SIZE);
            x += DV_EMOJI_SIZE + 2;
        } else {
            char letter[2];
            int w;

            letter[0] = t->name[0];
            letter[1] = '\0';
            dv_round(c, x, top, size, size, 7, 7, 7, 2, t->color, 255);
            w = dv_text_width(c, DV_FONT_SMALL, letter, 1UL);
            (void)dv_text(c, DV_FONT_SMALL, 0xffffffUL,
                          x + (size - w + 1) / 2,
                          top + (size - c->height[DV_FONT_SMALL]) / 2 +
                              c->ascent[DV_FONT_SMALL],
                          letter, 1UL);
            x += size + 4;
        }
        x += dv_text_cut(c, DV_FONT_TEXT, rgb, x, base, t->name, right - x) +
             10;
        dv_hits[hit].id[k] = t->id;
        dv_hits[hit].from[k] = from - list_x - 4;
        dv_hits[hit].to[k] = x - list_x - 4;
        dv_hits[hit].count = k + 1;
    }
}

/* A folder's title as its tag has it: small, in capitals. */
static void dv_list_tag_text(char *out, unsigned long size, const char *title)
{
    unsigned long k;

    tg_gui_driver_text_from_utf8(out, size, title);
    dv_plain_label(out);
    for (k = 0UL; out[k] != '\0'; ++k) {
        int c = (unsigned char)out[k];

        if (c >= 0x80 && c <= (int)TG_GUI_PAIR_LAST && out[k + 1UL] != '\0') {
            ++k; /* an emoji */
        } else if ((c >= 'a' && c <= 'z') ||
                   (c >= 0xe0 && c <= 0xfe && c != 0xf7)) {
            out[k] = (char)(c - 0x20);
        }
    }
}

/* The folders the chat is in, each in its colour; those with no room are
   counted at the end. */
static void dv_list_tag_line(dv_canvas *c, const tg_gui_chat *chat, int x,
                             int y, int right, int active)
{
    tg_gui_folder_tag tags[TG_GUI_FOLDER_TAGS_MAX];
    int n = dv_tags(chat, tags, TG_GUI_FOLDER_TAGS_MAX);
    int base = y + (DV_ROW_TAG_H - c->height[DV_FONT_SMALL]) / 2 +
               c->ascent[DV_FONT_SMALL];
    int k;

    for (k = 0; k < n; ++k) {
        char text[TG_GUI_FOLDER_TITLE_MAX];
        unsigned long rgb =
            active ? DV_C_ROW_FG
                   : dv_peer_color(0, 0UL, (unsigned long)tags[k].color);
        int keep = k + 1 < n ? 26 : 0; /* for "+2" after it */
        int w;

        dv_list_tag_text(text, sizeof(text), tags[k].title);
        w = dv_text_width(c, DV_FONT_SMALL, text, (unsigned long)strlen(text));
        if (k > 0 && x + w + 10 + keep > right) {
            sprintf(text, "+%d", n - k);
            w = dv_text_width(c, DV_FONT_SMALL, text,
                              (unsigned long)strlen(text));
            rgb = active ? DV_C_ROW_FG : DV_C_SUB;
            k = n;
        }
        if (w + 10 + keep > right - x) {
            w = right - x - 10 - keep; /* the first one, cut */
        }
        dv_round(c, x, y, w + 10, DV_ROW_TAG_H, 4, 4, 4, 4, rgb,
                 active ? 60 : 38);
        (void)dv_text_cut(c, DV_FONT_SMALL, rgb, x + 5, base, text, w + 1);
        x += w + 10 + 4;
    }
}

/* A topic's icon before its name: its emoji, or its letter on its own
   colour, as the balloon Telegram gives it; a # for General. */
static void dv_list_topic(dv_canvas *c, const tg_gui_chat *chat, int x, int y,
                          int active)
{
    /* as tg_gui_driver_topic_color numbers them */
    static const unsigned long rgb[6] = {0x8eee98UL, 0xfb6f5fUL, 0xcb86dbUL,
                                         0xff93b2UL, 0xffd67eUL, 0x6fb9f0UL};
    int general = chat->index == 1UL;
    const char *text = general ? "#" : chat->initials;
    int font = general ? DV_FONT_TITLE : DV_FONT_SMALL;
    unsigned long n = (unsigned long)strlen(text);
    int size = DV_TOPIC_ICON;
    int icon = general || dv_topic_icon == 0 ? -1
                                             : dv_topic_icon(chat->index);

    if (icon >= 0) {
        dv_emoji_nth(c, (unsigned long)icon, x, y, size);
        return;
    }
    if (!general) {
        dv_round(c, x, y, size, size, 10, 10, 10, 3,
                 rgb[chat->avatar_color % 6], 255);
    }
    (void)dv_text(c, font,
                  !general ? 0xffffffUL
                  : active ? DV_C_ROW_FG
                           : DV_C_MUTED,
                  x + (size - dv_text_width(c, font, text, n) + 1) / 2,
                  y + (size - c->height[font]) / 2 + c->ascent[font], text,
                  n);
}

/* The small picture of the last message; a video's has the triangle, on a
   shade of its own, or a bright picture would swallow it. */
static void dv_list_small(dv_canvas *c, int x, int y,
                          const tg_gui_row_look *look)
{
    int k;

    dv_picture_round(c, x, y, TG_GUI_ROW_SMALL, TG_GUI_ROW_SMALL, 2, 2, 2, 2,
                     look->small);
    if (look->small_film) {
        dv_round(c, x + 2, y + 2, 12, 12, 6, 6, 6, 6, 0x000000UL, 120);
        for (k = 0; k < 4; ++k) {
            c->fill(c, x + 6 + k, y + 4 + k, 1, 8 - 2 * k, 0xffffffUL);
        }
    }
}

static void dv_list_face(dv_canvas *c, const tg_gui_chat *chat,
                         const tg_gui_row_look *look, int x, int y)
{
    int own = (chat->avatar_hi | chat->avatar_lo) != 0UL;

    (look->what == TG_GUI_ROW_FORUM ? dv_userpic_square : dv_userpic)(
        c, x + DV_ROW_PAD_X, y + DV_ROW_PAD_Y, DV_ROW_PHOTO,
        chat->avatar_color, chat->initials,
        own ? chat->avatar_hi : chat->peer_id_hi,
        own ? chat->avatar_lo : chat->peer_id_lo);
}

static void dv_list_row(dv_canvas *c, const tg_gui_state *state,
                        const tg_gui_chat *chat, int x, int y, int w, int h,
                        int forum, int active, int over)
{
    int tagged = h > (forum ? DV_ROW_FORUM_H : DV_ROW_H);
    int text_y = y + (forum ? DV_ROW_FORUM_TEXT_Y : DV_ROW_TEXT_Y);
    static const int kinds[5] = {-1, DV_ICON_IS_BOT, DV_ICON_IS_GROUP,
                                 DV_ICON_IS_FORUM, DV_ICON_IS_CHANNEL};
    tg_gui_row_look look;
    dv_marks marks;
    char when[24];
    static char line[TG_GUI_TEXT_MAX];
    unsigned long name_rgb = active ? DV_C_ROW_FG : DV_C_BOLD;
    int unread = chat->unread;
    unsigned long sub_rgb = active ? DV_C_ROW_FG : DV_C_SUB;
    int right = x + w - DV_ROW_PAD_X;
    int text_x = x + (state->topic_view ? DV_TOPIC_TEXT_X : DV_ROW_TEXT_X);
    int left = text_x;
    int base = y + DV_ROW_NAME_Y + c->ascent[DV_FONT_BOLD];
    int mark_y;
    int room;
    int k;

    memset(&look, 0, sizeof(look));
    if (dv_look != 0 && !state->topic_view && chat->index != 0UL &&
        !TG_GUI_IS_COMMUNITY_ROW(chat->index)) {
        dv_look(chat, &look);
        if (state->in_search) { /* a found message is not the last one */
            look.sent = 0;
            look.when = 0UL;
        }
    }
    if (unread > 0 && look.topic_count > 0) {
        /* a forum counts its topics, not their messages */
        unread = look.topics_unread > 0 ? look.topics_unread : 1;
    }
    dv_list_when(when, chat, look.when, state->today);
    if (h == DV_ROW_H && chat->preview[0] == '\0' && chat->time[0] == '\0' &&
        chat->unread <= 0 && !chat->unread_mark && !chat->draft) {
        /* a name alone, as in the contacts: in the middle */
        base = y + (DV_ROW_H - c->height[DV_FONT_BOLD]) / 2 +
               c->ascent[DV_FONT_BOLD];
    }

    c->fill(c, x, y, w, h,
            active ? DV_C_ROW_ACTIVE : over ? DV_C_OVER : DV_C_BG);
    if (chat->index == 0UL && strcmp(chat->initials, ">") == 0) {
        dv_list_sign(c, x, y, DV_ICON_SEARCH, DV_C_ACTIVE); /* go online */
    } else if (chat->index == TG_GUI_SAVED_PEER_INDEX ||
               chat->initials[0] == DV_LIST_SAVED) {
        dv_list_sign(c, x, y, DV_ICON_BOOKMARK, DV_C_ACTIVE);
    } else if (state->topic_view) {
        dv_list_topic(c, chat, x + 10,
                      y + DV_ROW_NAME_Y +
                          (c->height[DV_FONT_BOLD] - DV_TOPIC_ICON) / 2,
                      active);
    } else {
        dv_list_face(c, chat, &look, x, y);
        if (look.online) {
            dv_online(c, x + DV_ROW_PAD_X, y + DV_ROW_PAD_Y, DV_ROW_PHOTO,
                      active ? DV_C_ROW_ACTIVE : over ? DV_C_OVER : DV_C_BG);
        }
    }
    /* the first line: the date takes its place, the ticks before it, the
       name the rest */
    room = right - left;
    if (when[0] != '\0') {
        unsigned long n = (unsigned long)strlen(when);
        int tw = dv_text_width(c, DV_FONT_TEXT, when, n);

        (void)dv_text(c, DV_FONT_TEXT, sub_rgb, right - tw, base, when, n);
        if (look.sent != 0) {
            int icon = look.sent > 1 ? DV_ICON_CHECKS : DV_ICON_CHECK;

            tw += dv_icon_size(icon) + 3;
            dv_icon(c, icon, right - tw,
                    base - c->ascent[DV_FONT_TEXT] / 2 -
                        dv_icon_size(icon) / 2 + 3,
                    active ? DV_C_ROW_FG : DV_C_SENT);
        }
        room -= tw + 5;
    }
    mark_y = base - c->ascent[DV_FONT_BOLD] / 2 + 1;
    if (kinds[look.what] >= 0) {
        k = dv_icon_size(kinds[look.what]);
        dv_icon(c, kinds[look.what], left, mark_y - k / 2,
                active ? DV_C_ROW_FG : DV_C_BOLD);
        left += k + 3;
        room -= k + 3;
    }
    if (chat->muted) {
        room -= dv_icon_size(DV_ICON_MUTE) + 3;
    }
    if (state->topic_view) {
        memset(&marks, 0, sizeof(marks));
    } else {
        dv_chat_marks(chat, &marks);
        marks.verified = look.verified;
    }
    if (active) {
        marks.rgb = DV_C_ROW_FG;
        marks.seal = DV_C_ROW_FG;
        marks.tick = DV_C_ROW_ACTIVE;
    }
    room -= dv_marks_paint(c, &marks, 0, 0, 0);
    left += dv_text_cut(c, DV_FONT_BOLD, name_rgb, left, base, chat->name,
                        room);
    left += dv_marks_paint(c, &marks, left, mark_y, 1) + 3;
    if (chat->muted) {
        dv_icon(c, DV_ICON_MUTE, left,
                mark_y - dv_icon_size(DV_ICON_MUTE) / 2,
                active ? DV_C_ROW_FG : DV_C_MUTED);
    }
    left = text_x;
    if (tagged) {
        dv_list_tag_line(c, chat, left, y + h - DV_ROW_TAG_H - 9, right,
                         active);
    }
    if (forum) {
        dv_list_topics(c, &look, chat->index, left, y + DV_ROW_TOPICS_Y,
                       right, active, x);
    }
    /* the second line */
    base = text_y + c->ascent[DV_FONT_TEXT];
    room = right - left -
           dv_list_badge(c, chat, unread, right,
                         text_y +
                             (c->height[DV_FONT_TEXT] - DV_BADGE_H) / 2,
                         active, look.mention);
    tg_gui_strip_markers(line, sizeof(line), chat->preview);
    if (chat->index == TG_GUI_SAVED_PEER_INDEX && !chat->draft) {
        const char *you = TG_STR(MSG_S_YOU);
        size_t n = strlen(you);

        if (strncmp(line, you, n) == 0 && line[n] == ':' &&
            line[n + 1U] == ' ') { /* who else */
            memmove(line, line + n + 2U, strlen(line + n + 2U) + 1U);
        }
    }
    dv_plain_label(line);
    for (k = 0; line[k] != '\0'; ++k) {
        if (line[k] == '\n' || line[k] == '\r' || line[k] == '\t') {
            line[k] = ' ';
        }
    }
    if (chat->draft) {
        const char *word = TG_STR(MSG_G_DRAFT);

        k = dv_text(c, DV_FONT_TEXT, active ? DV_C_ROW_FG : DV_C_DRAFT, left,
                    base, word, (unsigned long)strlen(word));
        left += k;
        room -= k;
        (void)dv_text_cut(c, DV_FONT_TEXT, sub_rgb, left, base, line, room);
        return;
    }
    k = 0; /* how much of the line is written: who, before the picture */
    if (chat->is_group && !look.unnamed) { /* "Anna: hello": who wrote it in blue */
        char *colon = strstr(line, ": ");

        if (colon != 0 && colon - line < TG_GUI_NAME_MAX) {
            unsigned long n = (unsigned long)(colon - line) + 1UL;
            int nw = dv_text_width(c, DV_FONT_TEXT, line, n);

            if (nw < room) {
                nw = dv_text(c, DV_FONT_TEXT,
                             active ? DV_C_ROW_FG : DV_C_ACTIVE_TEXT, left,
                             base, line, n);
                left += nw;
                room -= nw;
                k = (int)n;
            }
        }
    }
    if (look.small != 0 && !chat->is_group) { /* "You: ", before it too */
        const char *you = TG_STR(MSG_S_YOU);
        int n = (int)strlen(you);

        if (strncmp(line, you, (size_t)n) == 0 && line[n] == ':' &&
            line[n + 1] == ' ') {
            k = n + 1;
            n = dv_text(c, DV_FONT_TEXT, sub_rgb, left, base, line,
                        (unsigned long)k);
            left += n;
            room -= n;
        }
    }
    if (look.small != 0 && !state->in_search &&
        room > TG_GUI_ROW_SMALL + 40) {
        int gap = k > 0 ? 4 : 0;

        dv_list_small(c, left + gap,
                      text_y +
                          (c->height[DV_FONT_TEXT] - TG_GUI_ROW_SMALL) / 2,
                      &look);
        gap += TG_GUI_ROW_SMALL + 4;
        left += gap;
        room -= gap;
        k += line[k] == ' ';
    }
    (void)dv_text_cut(c, DV_FONT_TEXT, sub_rgb, left, base, line + k, room);
}

static void dv_list_archive(dv_canvas *c, const tg_gui_state *state, int x,
                            int y, int w, int h, int over)
{
    static tg_gui_chat all; /* the badge's */
    const char *name = state->community_view && !state->archive_view
                           ? state->community_title
                           : TG_STR(MSG_MENU_ARCHIVE);
    int base = y + (h - c->height[DV_FONT_BOLD]) / 2 + c->ascent[DV_FONT_BOLD];
    int right = x + w - DV_ROW_PAD_X;
    int left = x + DV_ROW_TEXT_X;
    int size;

    c->fill(c, x, y, w, h, over ? DV_C_OVER : DV_C_BG);
    if (h == DV_LIST_BACK_H) {
        size = dv_icon_size(DV_ICON_BACK);
        dv_icon(c, DV_ICON_BACK,
                x + DV_ROW_PAD_X + (DV_ROW_PHOTO - size) / 2,
                y + (h - size) / 2, DV_C_SUB);
        c->fill(c, x, y + h - 1, w, 1, DV_C_LINE);
        all.unread = (int)state->community_requests;
        all.muted = 0;
        if (state->archive_view) {
            all.unread = 0;
        }
    } else {
        dv_list_sign(c, x, y, DV_ICON_ARCHIVE, DV_C_MUTED);
        all.unread = (int)state->archive_unread;
        all.muted = !state->archive_unread_loud;
        if (state->archive_names[0] != '\0') { /* two lines, as a chat's */
            base = y + DV_ROW_NAME_Y + c->ascent[DV_FONT_BOLD];
            (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, left, base, name,
                              right - left);
            right -= dv_list_badge(
                c, &all, all.unread, right,
                y + DV_ROW_TEXT_Y +
                    (c->height[DV_FONT_TEXT] - DV_BADGE_H) / 2,
                0, 0);
            (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, left,
                              y + DV_ROW_TEXT_Y + c->ascent[DV_FONT_TEXT],
                              state->archive_names, right - left);
            return;
        }
    }
    right -= dv_list_badge(c, &all, all.unread, right, y + (h - DV_BADGE_H) / 2, 0,
                           0);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, left, base, name,
                      right - left);
}

void dv_list_paint(dv_canvas *c, const tg_gui_state *state, int x, int y,
                   int w, int h, int scroll, int over)
{
    int row;
    int strip = dv_list_strip(state);
    int first = dv_list_first(state);
    int end = dv_list_height(state) - scroll;

    for (row = 0; row < dv_head_count && state->in_search; ++row) {
        const dv_list_head *head = &dv_heads[row];
        int top = y + dv_list_row_y(state, head->row) - DV_LIST_HEAD_H -
                  scroll;

        if (dv_head_seen(state, row) &&
            dv_seen(c, x, top, w, DV_LIST_HEAD_H)) {
            c->fill(c, x, top, w, DV_LIST_HEAD_H, DV_C_OVER);
            (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + DV_ROW_PAD_X,
                              top + (DV_LIST_HEAD_H -
                                     c->height[DV_FONT_TEXT]) / 2 +
                                  c->ascent[DV_FONT_TEXT],
                              head->text, w - 2 * DV_ROW_PAD_X);
            if (head->more != 0) {
                unsigned long n = (unsigned long)strlen(head->more);

                (void)dv_text(c, DV_FONT_TEXT, DV_C_ACTIVE_TEXT,
                              x + w - DV_ROW_PAD_X -
                                  dv_text_width(c, DV_FONT_TEXT, head->more,
                                                n),
                              top + (DV_LIST_HEAD_H -
                                     c->height[DV_FONT_TEXT]) / 2 +
                                  c->ascent[DV_FONT_TEXT],
                              head->more, n);
            }
        }
    }
    if (strip > scroll) {
        dv_strip_paint(c, state->in_search ? dv_often : dv_told, x,
                       y - scroll, w);
    }
    if (first > strip && first > scroll) {
        dv_list_archive(c, state, x, y + strip - scroll, w, first - strip,
                        over == DV_LIST_ARCHIVE);
    }
    for (row = 0; row < state->chat_count; ++row) {
        int high = dv_list_row_h(state, row);
        int top = y + dv_list_row_y(state, row) - scroll;

        if (top >= y + h) {
            break;
        }
        if (high > 0 && dv_seen(c, x, top, w, high)) {
            dv_list_row(c, state, &state->chats[row], x, top, w, high,
                        dv_list_is_forum(state, row),
                        row == state->selected_chat &&
                            state->title[0] != '\0',
                        row == over);
        }
    }
    if (end < h) {
        c->fill(c, x, y + (end < 0 ? 0 : end), w, h - (end < 0 ? 0 : end),
                DV_C_BG);
    }
}

/* ---- The chats beside a forum's topics ---- */

static int dv_beside_first(const tg_gui_state *state)
{
    return state->archive_band && !state->archive_away &&
                   !state->archive_view && !state->community_view
               ? DV_ROW_H
               : 0;
}

int dv_beside_height(const tg_gui_state *state)
{
    return dv_beside_first(state) + state->chat_count * DV_ROW_H;
}

int dv_beside_at(const tg_gui_state *state, int y)
{
    int first = dv_beside_first(state);

    if (y < 0 || y >= dv_beside_height(state)) {
        return -1;
    }
    return y < first ? DV_BESIDE_ARCHIVE : (y - first) / DV_ROW_H;
}

/* What is unread, on the corner of a picture that ends at right, bottom:
   the number, and the "@" when one is named there. */
static void dv_beside_badge(dv_canvas *c, int unread, int mark, int muted,
                           int mention, int right, int bottom)
{
    char text[16];
    int y = bottom - DV_BADGE_H;
    int k;

    text[0] = '\0';
    if (unread > 0) {
        sprintf(text, unread > 999 ? "..%02d" : "%d",
                unread > 999 ? unread % 100 : unread);
    }
    for (k = 0; k < 2; ++k) {
        int tw;
        int w;

        if (k == 1) {
            strcpy(text, "@");
        }
        if (k == 0 ? unread <= 0 && !mark : !mention) {
            continue;
        }
        tw = dv_text_width(c, DV_FONT_SMALL, text,
                           (unsigned long)strlen(text));
        w = tw + 2 * DV_BADGE_PAD;
        w = w < DV_BADGE_H ? DV_BADGE_H : w;
        /* a rim of the column's colour keeps it off the picture */
        dv_round(c, right - w - 2, y - 2, w + 4, DV_BADGE_H + 4, 11, 11, 11,
                 11, DV_C_OVER, 255);
        dv_round(c, right - w, y, w, DV_BADGE_H, 9, 9, 9, 9,
                 muted && k == 0 ? DV_C_MUTED : DV_C_ACTIVE, 255);
        (void)dv_text(c, DV_FONT_SMALL, DV_C_ON, right - w + (w - tw) / 2,
                      y + (DV_BADGE_H - c->height[DV_FONT_SMALL]) / 2 +
                          c->ascent[DV_FONT_SMALL],
                      text, (unsigned long)strlen(text));
        right -= w + 2;
    }
}

static void dv_beside_row(dv_canvas *c, const tg_gui_chat *chat, int x, int y,
                         int active)
{
    tg_gui_row_look look;
    int right = x + DV_ROW_PAD_X + DV_ROW_PHOTO + 2;
    int bottom = y + DV_ROW_PAD_Y + DV_ROW_PHOTO + 1;
    int unread = chat->unread;

    memset(&look, 0, sizeof(look));
    if (dv_look != 0 && chat->index != 0UL &&
        !TG_GUI_IS_COMMUNITY_ROW(chat->index)) {
        dv_look(chat, &look);
    }
    if (unread > 0 && look.topic_count > 0) { /* its topics, as in the list */
        unread = look.topics_unread > 0 ? look.topics_unread : 1;
    }
    if (chat->index == TG_GUI_ARCHIVE_MORE_INDEX) {
        dv_list_sign(c, x, y, DV_ICON_ARCHIVE, DV_C_MUTED);
    } else if (chat->index == TG_GUI_SAVED_PEER_INDEX) {
        dv_list_sign(c, x, y, DV_ICON_BOOKMARK, DV_C_ACTIVE);
    } else {
        dv_list_face(c, chat, &look, x, y);
    }
    if (unread > 0 || chat->unread_mark || look.mention) {
        dv_beside_badge(c, unread, chat->unread_mark, chat->muted,
                       look.mention, right, bottom);
    } else if (look.online) {
        dv_online(c, x + DV_ROW_PAD_X, y + DV_ROW_PAD_Y, DV_ROW_PHOTO,
                  DV_C_OVER);
    }
    if (active) { /* the forum whose topics they are */
        dv_round(c, x, y + DV_ROW_PAD_Y, 5, DV_ROW_PHOTO, 0, 4, 4, 0,
                 DV_C_ACTIVE, 255);
    }
}

void dv_beside_paint(dv_canvas *c, const tg_gui_state *state, int x, int y,
                    int w, int h, int scroll, int over)
{
    int first = dv_beside_first(state);
    int row;

    c->fill(c, x, y, w, h, DV_C_OVER);
    if (first > scroll) {
        dv_list_sign(c, x, y - scroll, DV_ICON_ARCHIVE, DV_C_MUTED);
        if (state->archive_unread > 0UL) {
            dv_beside_badge(c, (int)state->archive_unread, 0,
                           !state->archive_unread_loud, 0,
                           x + DV_ROW_PAD_X + DV_ROW_PHOTO + 2,
                           y - scroll + DV_ROW_PAD_Y + DV_ROW_PHOTO + 1);
        }
    }
    for (row = 0; row < state->chat_count; ++row) {
        int top = y + first + row * DV_ROW_H - scroll;

        if (top >= y + h) {
            break;
        }
        if (dv_seen(c, x, top, w, DV_ROW_H)) {
            dv_beside_row(c, &state->chats[row], x, top,
                         row == state->selected_chat);
        }
    }
    (void)over; /* they are all the colour a row has under the mouse */
    c->fill(c, x + w - 1, y, 1, h, DV_C_LINE);
}

static void dv_beside_button(dv_canvas *c, int icon, int x, int y, int w,
                            int over)
{
    int size = dv_icon_size(icon);

    if (over) {
        dv_round(c, x + (w - 40) / 2, y + (DV_TOP_H - 40) / 2, 40, 40, 20, 20,
                 20, 20, DV_C_LINE, 255);
    }
    dv_icon(c, icon, x + (w - size) / 2, y + (DV_TOP_H - size) / 2,
            DV_C_ICON);
}

void dv_beside_top_paint(dv_canvas *c, int icon, int x, int y, int w, int over)
{
    c->fill(c, x, y, w, DV_TOP_H, DV_C_OVER);
    dv_beside_button(c, icon, x, y, w - 1, over);
    c->fill(c, x + w - 1, y, 1, DV_TOP_H, DV_C_LINE);
}

int dv_forum_at(int w, int x)
{
    return x < 0 || x >= w ? 0
           : x < 46        ? DV_FORUM_BACK
           : x >= w - 44   ? DV_FORUM_DOTS
                           : DV_FORUM_NAME;
}

void dv_forum_paint(dv_canvas *c, const char *name, const char *sub, int x,
                    int y, int w, int over)
{
    int room = w - 46 - 48;

    c->fill(c, x, y, w, DV_TOP_H - 1, DV_C_BG);
    c->fill(c, x, y + DV_TOP_H - 1, w, 1, DV_C_LINE);
    dv_beside_button(c, DV_ICON_BACK, x, y, 46, over == DV_FORUM_BACK);
    dv_beside_button(c, DV_ICON_DOTS, x + w - 44, y, 42,
                    over == DV_FORUM_DOTS);
    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x + 46,
                      y + (sub[0] != '\0' ? 9 : 18) +
                          c->ascent[DV_FONT_BOLD],
                      name, room);
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + 46,
                      y + 28 + c->ascent[DV_FONT_TEXT], sub, room);
}
