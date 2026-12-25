/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "told.h"

#include "column.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_reaction.h"

#include <stdio.h>
#include <string.h>

static unsigned long told_poll_hi;
static unsigned long told_poll_lo;
static char told_when[TG_MTPROTO_TOLD_MAX][20]; /* the rows' second lines */

int told_is_page(int page)
{
    return page >= TOLD_READ && page <= TOLD_STORY;
}

const char *told_title(int page)
{
    static char title[64];

    column_plain(title, sizeof(title),
                 page == TOLD_READ      ? TG_STR(MSG_RQ_WHO_READ)
                 : page == TOLD_REACTED ? TG_STR(MSG_G_WHO_REACTED)
                 : page == TOLD_STORY   ? TG_STR(MSG_M_STORY_WHO)
                                        : TG_STR(MSG_RQ_WHO_VOTED));
    return title;
}

void told_begin(unsigned long poll_hi, unsigned long poll_lo)
{
    told_poll_hi = poll_hi;
    told_poll_lo = poll_lo;
}

static void told_person(settings *set, int k, const tg_gui_told *who,
                        int page)
{
    column_peer one;
    dv_info_row *row;

    column_named(&one, who->name, k);
    row = settings_add(set, DV_INFO_PERSON, who->can_open ? TOLD_WHO + k : 0,
                       -1, one.name);
    strcpy(row->initials, one.initials);
    row->color = one.color;
    row->id_hi = who->id_hi;
    row->id_lo = who->id_lo;
    row->who = DV_WHO_PERSON;
    if (page == TOLD_REACTED || (page == TOLD_STORY && who->cp != 0UL)) {
        char emoji[8];

        /* one there is no picture of here: a star */
        if (who->cp == 0UL || !tg_reaction_encode(who->cp, emoji)) {
            strcpy(emoji, "*");
        }
        tg_gui_driver_text_from_utf8(row->value, sizeof(row->value), emoji);
    }
    if (k < (int)(sizeof(told_when) / sizeof(told_when[0]))) {
        strcpy(told_when[k], who->when);
        row->sub = told_when[k];
    }
}

void told_rows(settings *set, int page)
{
    const tg_mtproto_poll *poll =
        page == TOLD_VOTED ? tg_mtproto_poll_find(told_poll_hi, told_poll_lo)
                           : 0;
    int n = tg_gui_session_told_count();
    unsigned long all = tg_gui_session_told_total();
    char text[96];
    tg_gui_told who;
    int group = -1;
    int listed = 0;
    int k;

    for (k = 0; k < n && set->info.count < DV_INFO_ROWS - 4; ++k) {
        tg_gui_session_told(k, &who);
        if (poll != 0 && who.group != group) {
            if (group >= 0) {
                (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
            }
            group = who.group;
            tg_gui_driver_text_from_utf8(
                text, sizeof(text),
                group < (int)poll->answer_count ? poll->answers[group].text
                                                : "");
            (void)settings_add(set, DV_INFO_TITLE, 0, DV_ICON_POLL, text);
        }
        told_person(set, k, &who, page);
        ++listed;
    }
    if (page != TOLD_VOTED && all > (unsigned long)listed) {
        tg_locale_format(text, sizeof(text), TG_STR(MSG_S_READ_AND_MORE),
                         all - (unsigned long)listed);
        (void)settings_add(set, DV_INFO_LINE, 0, DV_INFO_NO_ICON, text);
    }
}
