/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See packs.h.
 */

#include "packs.h"

#include "account.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

#define PACKS_MINE 0
#define PACKS_TRENDING 1
#define PACKS_ARCHIVED 2

typedef struct packs_one {
    char title[TG_GUI_NAME_MAX * 2]; /* UTF-8 */
    char line[48];
    int tab;    /* the account's, 0 = it is not one of them */
    int at;     /* which one of its list */
    int gone;   /* it was removed here, and can be put back */
    int asked;  /* there is no picture of it, or it was looked for */
    dv_info_shot shot;
} packs_one;

static struct {
    int off;     /* an emoji alone is as small as the others */
    int once;    /* a sticker moves once */
    int from;    /* the page these were reached from */
    int emoji;
    int list;
    int shelf;   /* how many of the list are here, -1 = not asked */
    int all;     /* how many there are */
    int more;    /* what is asked next goes after those */
    int see;     /* packs_see's */
    int gone;    /* the one removed last is shown, */
    int gone_at; /* there */
    packs_one lost;
    packs_one one[PACKS_MAX];
    int count;
} packs;

void packs_begin(void)
{
    memset(&packs, 0, sizeof(packs));
    packs.shelf = -1;
}

int packs_large(void)
{
    return !packs.off;
}

int packs_loop(void)
{
    return !packs.once;
}

int packs_line(const char *line)
{
    if (strncmp(line, "large=", 6U) == 0) {
        packs.off = strcmp(line + 6, "off") == 0;
        return 1;
    }
    if (strncmp(line, "loop=", 5U) == 0) {
        packs.once = strcmp(line + 5, "off") == 0;
        return 1;
    }
    return 0;
}

void packs_write(char *out)
{
    sprintf(out, "large=%s\nloop=%s\n", packs.off ? "off" : "on",
            packs.once ? "off" : "on");
}

int packs_is(int id)
{
    return id > 0 && id % PACKS_STEP >= PACKS_PAGE &&
           id % PACKS_STEP <= PACKS_LAST;
}

int packs_is_page(int page)
{
    return page == PACKS_PAGE || page == PACKS_PAGE_EMOJI;
}

const char *packs_title(int page)
{
    return page == PACKS_PAGE ? TG_STR(MSG_X_MANAGE_SETS)
                              : TG_STR(MSG_X_MANAGE_EMOJI);
}

int packs_back(void)
{
    return packs.from;
}

int packs_see(int *emoji)
{
    *emoji = packs.emoji;
    return packs.see;
}

void packs_doors(settings *set)
{
    settings_add(set, DV_INFO_SWITCH, PACKS_LARGE, -1,
                 TG_STR(MSG_X_LARGE_EMOJI))
        ->on = !packs.off;
    settings_add(set, DV_INFO_SWITCH, PACKS_LOOP, -1,
                 TG_STR(MSG_X_LOOP_STICKERS))
        ->on = !packs.once;
    (void)settings_add(set, DV_INFO_LINE, PACKS_PAGE, -1,
                       packs_title(PACKS_PAGE));
    (void)settings_add(set, DV_INFO_LINE, PACKS_PAGE_EMOJI, -1,
                       packs_title(PACKS_PAGE_EMOJI));
}

/* Its picture as far as it is known; `ask` = one request for it. */
static int packs_picture(packs_one *one, int ask)
{
    unsigned long w = 0UL;
    unsigned long h = 0UL;
    int rc = tg_gui_session_sticker_set_icon(one->tab, ask, &one->shot.id_hi,
                                             &one->shot.id_lo, &w, &h,
                                             stdout);

    one->asked = rc != 0;
    if (rc != 1) {
        return 0;
    }
    one->shot.w = (int)w;
    one->shot.h = (int)h;
    return 1;
}

/* One more of the list, 0 = there is no place. */
static packs_one *packs_new(void)
{
    packs_one *one = &packs.one[packs.count];

    if (packs.count == PACKS_MAX) {
        return 0;
    }
    ++packs.count;
    memset(one, 0, sizeof(*one));
    one->shot.sticker = 1;
    return one;
}

static void packs_counted(packs_one *one, unsigned long count)
{
    tg_locale_format(one->line, sizeof(one->line),
                     packs.emoji ? TG_STR(MSG_X_EMOJI_LU)
                                 : TG_STR(MSG_G_STICKERS_LU),
                     count);
}

static void packs_mine(void)
{
    int n = packs.emoji ? tg_gui_session_emoji_packs(0)
                        : tg_gui_session_sticker_sets(0);
    packs_one *one;
    int k;

    for (k = 0; k <= n; ++k) {
        if (packs.gone && k == (packs.gone_at < n ? packs.gone_at : n) &&
            (one = packs_new()) != 0) {
            *one = packs.lost;
        }
        if (k == n || (one = packs_new()) == 0) {
            break;
        }
        one->at = k;
        if (packs.emoji) {
            one->tab = TG_GUI_STICKER_TAB_PACK + k;
            tg_gui_session_emoji_pack_title(k, one->title,
                                            sizeof(one->title));
            packs_counted(one, tg_gui_session_emoji_pack_count(k));
        } else {
            one->tab = k + 1;
            tg_gui_session_sticker_set_title(k, one->title,
                                             sizeof(one->title));
            packs_counted(one, tg_gui_session_sticker_set_count(k));
        }
        (void)packs_picture(one, 0);
    }
}

static void packs_others(void)
{
    int k;

    for (k = 0; k < packs.shelf; ++k) {
        packs_one *one = packs_new();
        unsigned long count;
        unsigned long w;
        unsigned long h;

        if (one == 0) {
            break;
        }
        one->at = k;
        one->asked = 1; /* they come with it */
        one->tab = tg_gui_session_shelf_set(
            k, one->title, sizeof(one->title), &count, &one->shot.id_hi,
            &one->shot.id_lo, &w, &h);
        one->shot.w = (int)w;
        one->shot.h = (int)h;
        packs_counted(one, count);
    }
}

/* The row of set k. */
static void packs_row(settings *set, int k)
{
    packs_one *one = &packs.one[k];
    char title[64];
    dv_info_row *row;

    tg_gui_driver_text_from_utf8(title, sizeof(title), one->title);
    row = settings_add(set, DV_INFO_TILE, PACKS_ROW + k * PACKS_STEP, -1,
                       title);
    row->shot = &one->shot;
    row->sub = one->line;
    row->tile[0] = title[0];
    row->tile[1] = '\0';
    row->color = k;
    if (one->gone) {
        row->id = 0;
        row->act = PACKS_ACT + k * PACKS_STEP;
        SETTINGS_PUT(row->value, TG_STR(MSG_M_UNDO));
    } else if (packs.list == PACKS_MINE) {
        row->act = PACKS_ACT + k * PACKS_STEP; /* a cross */
    } else if (one->tab == 0) {
        row->act = PACKS_ACT + k * PACKS_STEP;
        SETTINGS_PUT(row->value, TG_STR(MSG_W_ADD));
    } else {
        SETTINGS_PUT(row->value, TG_STR(MSG_X_SET_HERE));
    }
}

void packs_rows(settings *set)
{
    char tabs[64];
    int k;

    packs.emoji = set->page == PACKS_PAGE_EMOJI;
    sprintf(tabs, "%.20s\n%.20s\n%.20s", TG_STR(MSG_X_SETS_MINE),
            TG_STR(MSG_X_SETS_TRENDING), TG_STR(MSG_X_SETS_ARCHIVED));
    settings_add(set, DV_INFO_TABS, PACKS_TAB, -1, tabs)->on = packs.list;
    packs.count = 0;
    if (packs.list == PACKS_MINE) {
        packs_mine();
    } else {
        packs_others();
    }
    for (k = 0; k < packs.count; ++k) {
        packs_row(set, k);
    }
    if (packs.list != PACKS_MINE && packs.shelf > 0 &&
        packs.shelf < packs.all) {
        (void)settings_add(set, DV_INFO_MORE, PACKS_MORE, -1,
                           TG_STR(MSG_M_FOUND_MORE));
    }
    if (packs.count == 0 && (packs.list == PACKS_MINE || packs.shelf == 0)) {
        settings_add(set, DV_INFO_FIELD, 0, -1, TG_STR(MSG_X_SETS_NONE))
            ->sub = "";
    }
}

int packs_read(int page)
{
    int all = 0;
    int n;

    packs.emoji = page == PACKS_PAGE_EMOJI;
    /* whichever list it is: what is the account's is marked there */
    if (packs.emoji) {
        (void)tg_gui_session_emoji_packs(stdout);
    } else {
        (void)tg_gui_session_sticker_sets(stdout);
    }
    if (packs.list == PACKS_MINE) {
        return 0;
    }
    n = tg_gui_session_shelf(packs.list == PACKS_ARCHIVED
                                 ? TG_GUI_SHELF_ARCHIVED
                                 : TG_GUI_SHELF_TRENDING,
                             packs.emoji, packs.more, &all, stdout);
    packs.more = 0;
    if (n < 0) {
        return -1;
    }
    packs.shelf = n;
    packs.all = all;
    return 0;
}

void packs_end(void)
{
    packs.shelf = -1;
    packs.gone = 0;
    packs.count = 0;
    packs.list = PACKS_MINE;
    tg_gui_session_shelf_free();
}

int packs_can(const settings *set, int id)
{
    int k = id / PACKS_STEP;
    const packs_one *one = &packs.one[k];
    int n = packs.emoji ? tg_gui_session_emoji_packs(0)
                        : tg_gui_session_sticker_sets(0);

    if (!packs_is_page(set->page) || !packs_is(id) ||
        id % PACKS_STEP < PACKS_ROW || k >= packs.count || one->gone) {
        return 0;
    }
    if (one->tab == 0) {
        return 1 << PACKS_ADD;
    }
    return 1 << PACKS_REMOVE |
           (packs.list == PACKS_MINE && !tg_gui_session_sets_cut(packs.emoji)
                ? (one->at > 0 ? 1 << PACKS_UP : 0) |
                      (one->at + 1 < n ? 1 << PACKS_DOWN : 0)
                : 0);
}

/* rc is 1 when Telegram refused, 2 when it did not answer. */
static void packs_told(tg_gui_state *state, int rc, const char *why,
                       const char *done)
{
    account_told(state, rc == 1 ? -2 : rc, why, done);
}

/* The set that was removed goes where it was. */
static int packs_undo(tg_gui_state *state)
{
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_sticker_set_keep(TG_GUI_STICKER_TAB_SEEN, 1, why,
                                         sizeof(why), stdout);
    if (rc == 0) {
        (void)packs_read(packs.emoji ? PACKS_PAGE_EMOJI : PACKS_PAGE);
        if (packs.gone_at > 0) { /* it comes back as the first one */
            (void)tg_gui_session_sets_order(packs.emoji, 0, packs.gone_at,
                                            why, sizeof(why), stdout);
        }
        packs.gone = 0;
    }
    packs_told(state, rc, why, "");
    return PACKS_SHOW;
}

int packs_act(settings *set, tg_gui_state *state, int id, int act)
{
    int k = id / PACKS_STEP;
    packs_one *one = &packs.one[k];
    char why[48];
    int rc;

    why[0] = '\0';
    state->status[0] = '\0';
    if (!packs_is_page(set->page) || k >= packs.count) {
        return PACKS_SHOW;
    }
    if (one->gone) {
        return packs_undo(state);
    }
    if (one->tab == 0) {
        tg_gui_session_shelf_see(one->at);
    }
    if (act == PACKS_OPEN) {
        packs.see = one->tab != 0 ? one->tab : TG_GUI_STICKER_TAB_SEEN;
        return PACKS_SEE;
    }
    if (act == PACKS_UP || act == PACKS_DOWN) {
        packs.gone = 0;
        rc = tg_gui_session_sets_order(packs.emoji, one->at,
                                       one->at + (act == PACKS_UP ? -1 : 1),
                                       why, sizeof(why), stdout);
        packs_told(state, rc, why, "");
        return PACKS_SHOW;
    }
    if (act == PACKS_ADD && one->tab != 0) {
        return PACKS_SHOW;
    }
    rc = tg_gui_session_sticker_set_keep(
        one->tab != 0 ? one->tab : TG_GUI_STICKER_TAB_SEEN,
        act == PACKS_ADD, why, sizeof(why), stdout);
    if (rc == 0) {
        packs.gone = 0;
        if (act == PACKS_REMOVE && packs.list == PACKS_MINE) {
            packs.gone = 1;
            packs.gone_at = one->at;
            packs.lost = *one;
            packs.lost.gone = 1;
            packs.lost.tab = 0;
            SETTINGS_PUT(packs.lost.line, TG_STR(MSG_X_SET_REMOVED));
        }
        /* the account's list, not that of the page */
        if (packs.emoji) {
            (void)tg_gui_session_emoji_packs(stdout);
        } else {
            (void)tg_gui_session_sticker_sets(stdout);
        }
    }
    packs_told(state, rc, why,
               rc == 0 && tg_gui_session_sets_made_room()
                   ? TG_STR(MSG_X_SETS_MADE_ROOM)
                   : "");
    return PACKS_SHOW;
}

int packs_do(settings *set, tg_gui_state *state, int id)
{
    state->status[0] = '\0';
    if (id == PACKS_LARGE) {
        packs.off = !packs.off;
        return PACKS_LOOK;
    }
    if (id == PACKS_LOOP) {
        packs.once = !packs.once;
        return PACKS_LOOK;
    }
    if (packs_is_page(id)) {
        if (!packs_is_page(set->page)) {
            packs.from = set->page;
        }
        packs_end();
        set->page = id;
        packs.emoji = id == PACKS_PAGE_EMOJI;
        return PACKS_READ;
    }
    if (id >= PACKS_TAB && id < PACKS_TAB + 3) {
        if (id - PACKS_TAB == packs.list) {
            return PACKS_SHOW;
        }
        packs.list = id - PACKS_TAB;
        packs.shelf = -1;
        packs.gone = 0;
        return PACKS_READ;
    }
    if (id == PACKS_MORE) {
        packs.more = 1;
        return PACKS_READ;
    }
    if (id % PACKS_STEP == PACKS_ROW) {
        return packs_act(set, state, id, PACKS_OPEN);
    }
    return packs_act(set, state, id,
                     packs.list == PACKS_MINE ? PACKS_REMOVE : PACKS_ADD);
}

int packs_step(settings *set, int y, int end)
{
    int k;

    if (!packs_is_page(set->page) || packs.list != PACKS_MINE) {
        return 0;
    }
    for (k = 0; k < set->info.count; ++k) {
        const dv_info_row *row = &set->info.row[k];
        int at = row->id / PACKS_STEP;

        if (row->id % PACKS_STEP != PACKS_ROW || at >= packs.count ||
            row->y + row->h <= y || row->y >= end || packs.one[at].asked) {
            continue;
        }
        return packs_picture(&packs.one[at], 1);
    }
    return 0;
}
