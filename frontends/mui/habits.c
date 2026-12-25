/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See habits.h.
 */

#include "habits.h"

#include "account.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    unsigned long lock; /* seconds, 0 = never */
    int ctrl;           /* CTRL+RETURN sends, RETURN alone does not */
    int twice;          /* a double click gives a reaction */
    int still[HABITS_MOVES];
    int loud; /* the numbers of the folders leave the muted chats out */
    int bare; /* no stickers for an emoji */
    int from; /* the page HABITS_PAGE was reached from */
} habits;

static tg_reaction habits_love; /* that one, Telegram keeps it */
static int habits_loved;        /* it was read */

static const unsigned long habits_locks[] = {60UL, 300UL, 3600UL, 18000UL,
                                             0UL};
#define HABITS_LOCKS ((int)(sizeof(habits_locks) / sizeof(habits_locks[0])))

void habits_begin(void)
{
    memset(&habits, 0, sizeof(habits));
}

/* In the look file, those that stand still. */
static const char *const habits_names[HABITS_MOVES] = {"stickers", "emoji",
                                                       "effects", "gifs"};

int habits_read(const char *line)
{
    int k;

    if (strncmp(line, "autolock=", 9U) == 0) {
        unsigned long s = strtoul(line + 9, 0, 10);

        habits.lock = 0UL;
        for (k = 0; k < HABITS_LOCKS; ++k) {
            if (habits_locks[k] == s) {
                habits.lock = s;
            }
        }
        return 1;
    }
    if (strncmp(line, "send=", 5U) == 0) {
        habits.ctrl = strcmp(line + 5, "ctrl") == 0;
        return 1;
    }
    if (strncmp(line, "twice=", 6U) == 0) {
        habits.twice = strcmp(line + 6, "react") == 0;
        return 1;
    }
    if (strncmp(line, "suggest=", 8U) == 0) {
        habits.bare = strcmp(line + 8, "off") == 0;
        return 1;
    }
    if (strncmp(line, "still=", 6U) == 0) {
        for (k = 0; k < HABITS_MOVES; ++k) {
            habits.still[k] = strstr(line + 6, habits_names[k]) != 0;
        }
        return 1;
    }
    if (strncmp(line, "count=", 6U) == 0) {
        habits.loud = strcmp(line + 6, "loud") == 0;
        return 1;
    }
    return 0;
}

void habits_write(char *out)
{
    int k;

    out += sprintf(out, "autolock=%lu\nsend=%s\ntwice=%s\n", habits.lock,
            habits.ctrl ? "ctrl" : "return",
            habits.twice ? "react" : "reply");
    out += sprintf(out, "still=");
    for (k = 0; k < HABITS_MOVES; ++k) {
        if (habits.still[k]) {
            out += sprintf(out, "%s ", habits_names[k]);
        }
    }
    sprintf(out, "\ncount=%s\nsuggest=%s\n", habits.loud ? "loud" : "all",
            habits.bare ? "off" : "on");
}

int habits_away(unsigned long touched, unsigned long now)
{
    return habits.lock > 0UL && now >= touched &&
           now - touched >= habits.lock;
}

void habits_lock_row(settings *set)
{
    dv_info_row *row = settings_add(set, DV_INFO_LINE, HABITS_LOCK, -1,
                                    TG_STR(MSG_X_AUTO_LOCK));

    row->on = 1;
    tg_gui_frontend_seconds(row->value, sizeof(row->value), habits.lock);
}

int habits_sends(int shift, int ctrl)
{
    return !shift && (ctrl || !habits.ctrl);
}

int habits_twice(void)
{
    return habits.twice;
}

int habits_suggest(void)
{
    return !habits.bare;
}

const tg_reaction *habits_quick(void)
{
    return habits_loved ? &habits_love : 0;
}

int habits_quick_ask(void)
{
    char why[48];

    if (tg_gui_session_quick_reaction(0, &habits_love, why, sizeof(why),
                                      stdout) != 0) {
        return -1;
    }
    if (tg_reaction_codepoint(&habits_love) == 0UL &&
        !tg_reaction_custom(&habits_love, 0, 0)) {
        tg_reaction_set(&habits_love, 0x2764UL, 1UL, 0); /* none chosen */
    }
    habits_loved = 1;
    return 0;
}

void habits_quick_set(tg_gui_state *state, unsigned long cp)
{
    tg_reaction what;
    char why[48];
    int rc;

    memset(&what, 0, sizeof(what));
    tg_reaction_set(&what, cp, 1UL, 0);
    rc = tg_gui_session_quick_reaction(&what, &habits_love, why, sizeof(why),
                                       stdout);
    habits_loved |= rc == 0;
    account_told(state, rc, why, "");
}

int habits_muted(void)
{
    return !habits.loud;
}

void habits_count_row(settings *set)
{
    settings_add(set, DV_INFO_SWITCH, HABITS_MUTED, -1,
                 TG_STR(MSG_X_COUNT_MUTED))
        ->on = !habits.loud;
}

int habits_moves(int what)
{
    return !habits.still[what];
}

const char *habits_title(void)
{
    return TG_STR(MSG_X_ANIMATIONS);
}

int habits_back(void)
{
    return habits.from;
}

void habits_door(settings *set)
{
    (void)settings_add(set, DV_INFO_LINE, HABITS_PAGE, -1, habits_title());
}

void habits_rows(settings *set)
{
    int k;

    for (k = 0; k < HABITS_MOVES; ++k) {
        settings_add(set, DV_INFO_SWITCH, HABITS_MOVE + k,
                     k == HABITS_STICKERS  ? DV_ICON_SMILE
                     : k == HABITS_EMOJI   ? DV_ICON_SMILES
                     : k == HABITS_EFFECTS ? DV_ICON_STAR
                                           : DV_ICON_GIF,
                     k == HABITS_STICKERS  ? TG_STR(MSG_X_MOVE_STICKERS)
                     : k == HABITS_EMOJI   ? TG_STR(MSG_X_MOVE_EMOJI)
                     : k == HABITS_EFFECTS ? TG_STR(MSG_X_MOVE_EFFECTS)
                                           : TG_STR(MSG_W_KIND_GIFS))
            ->on = habits_moves(k);
    }
}

static const char *const habits_keys[2] = {"RETURN", "Ctrl+RETURN"};

void habits_writing_rows(settings *set)
{
    dv_info_row *row = settings_add(set, DV_INFO_LINE, HABITS_SEND, -1,
                                    TG_STR(MSG_X_SEND_WITH));

    row->on = 1;
    strcpy(row->value, habits_keys[habits.ctrl]);
    row = settings_add(set, DV_INFO_LINE, HABITS_TWICE, -1,
                       TG_STR(MSG_X_TWICE));
    row->on = 1;
    SETTINGS_PUT(row->value, habits.twice ? TG_STR(MSG_X_QUICK_REACTION)
                                          : TG_STR(MSG_G_REPLY));
    if (habits.twice) {
        char utf8[8];

        row = settings_add(set, DV_INFO_LINE, HABITS_QUICK, -1,
                           TG_STR(MSG_X_QUICK_REACTION));
        row->on = 1;
        if (habits_loved && tg_reaction_encode(
                                tg_reaction_codepoint(&habits_love), utf8)) {
            tg_gui_driver_text_from_utf8(row->value, sizeof(row->value),
                                         utf8);
        }
    }
    settings_add(set, DV_INFO_SWITCH, HABITS_SUGGEST, -1,
                 TG_STR(MSG_M_SUGGEST_STICKERS))
        ->on = !habits.bare;
}

int habits_is(int id)
{
    return id >= HABITS_LOCK && id <= HABITS_LAST;
}

static int habits_lock_choices(settings *set)
{
    int k;

    set->choices = HABITS_LOCKS;
    for (k = 0; k < HABITS_LOCKS; ++k) {
        tg_gui_frontend_seconds(set->choice[k], sizeof(set->choice[0]),
                                habits_locks[k]);
        if (habits_locks[k] == habits.lock) {
            set->now = k;
        }
    }
    return SETTINGS_CHOOSE;
}

static int habits_send_choices(settings *set)
{
    int k;

    set->choices = 2;
    for (k = 0; k < 2; ++k) {
        strcpy(set->choice[k], habits_keys[k]);
    }
    set->now = habits.ctrl;
    return SETTINGS_CHOOSE;
}

static int habits_twice_choices(settings *set)
{
    set->choices = 2;
    SETTINGS_PUT(set->choice[0], TG_STR(MSG_G_REPLY));
    SETTINGS_PUT(set->choice[1], TG_STR(MSG_X_QUICK_REACTION));
    set->now = habits.twice;
    return SETTINGS_CHOOSE;
}

int habits_do(settings *set, int id)
{
    if (id == HABITS_PAGE) {
        habits.from = set->page;
        set->page = id;
        return SETTINGS_DONE;
    }
    if (id == HABITS_SUGGEST) {
        habits.bare = !habits.bare;
        return SETTINGS_SHOWN;
    }
    if (id == HABITS_MUTED) {
        habits.loud = !habits.loud;
        return SETTINGS_SHOWN;
    }
    if (id >= HABITS_MOVE && id < HABITS_MOVE + HABITS_MOVES) {
        habits.still[id - HABITS_MOVE] = !habits.still[id - HABITS_MOVE];
        return SETTINGS_SHOWN;
    }
    set->id = id;
    set->now = -1;
    set->choices = 0;
    switch (id) {
    case HABITS_LOCK: return habits_lock_choices(set);
    case HABITS_SEND: return habits_send_choices(set);
    case HABITS_TWICE: return habits_twice_choices(set);
    case HABITS_QUICK: return SETTINGS_QUICK;
    default: return SETTINGS_DONE;
    }
}

void habits_choose(settings *set, tg_gui_state *state, int k)
{
    if (k < 0 || k >= set->choices) {
        return;
    }
    if (set->id == HABITS_LOCK && k < HABITS_LOCKS) {
        habits.lock = habits_locks[k];
    } else if (set->id == HABITS_SEND) {
        habits.ctrl = k == 1;
    } else if (set->id == HABITS_TWICE) {
        habits.twice = k == 1;
        if (habits.twice && !habits_loved && tg_gui_session_is_open() &&
            habits_quick_ask() != 0) {
            account_told(state, -1, "", "");
        }
    }
}
