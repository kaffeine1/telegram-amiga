/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See look.h.
 */

#include "look.h"

#include "column.h"
#include "manage.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <string.h>

static struct {
    unsigned long peer;
    int colors[2];
    int statuses;
    int patterns;
    int sets;       /* of the page of packs */
    int page;       /* the page of packs a name is typed for, or the
                       colours' the pattern is for */
    long color;     /* the one chosen there */
} look;

/* The plain colours a wallpaper may be: soft ones, as Telegram's are. */
static const unsigned long look_walls[9] = {
    0xf4c7c3UL, 0xf9dcb4UL, 0xf6efb0UL, 0xc9e8bfUL, 0xbfe6ecUL,
    0xbfd6f2UL, 0xd2bdf2UL, 0xf2c6dcUL, 0xd6dadfUL
};

int look_is_page(int page)
{
    return page >= LOOK_MAIN && page <= LOOK_PAGES;
}

/* The catalogs have "Name colour: %s". */
static const char *look_label(const char *text)
{
    static char label[64];
    char *colon;

    column_plain(label, sizeof(label), text);
    colon = strchr(label, ':');
    if (colon != 0) {
        while (colon > label && colon[-1] == ' ') {
            --colon;
        }
        *colon = '\0';
    }
    return label;
}

static const char *look_name(int page)
{
    switch (page) {
    case LOOK_NAME: return look_label(TG_STR(MSG_W_LOOK_NAME_COLOR_S));
    case LOOK_PROFILE: return look_label(TG_STR(MSG_W_LOOK_PROFILE_COLOR_S));
    case LOOK_STATUS: return look_label(TG_STR(MSG_W_LOOK_STATUS_S));
    case LOOK_WALL: return look_label(TG_STR(MSG_W_LOOK_WALLPAPER_S));
    case LOOK_EMOJI: return look_label(TG_STR(MSG_W_LOOK_EMOJI_PACK_S));
    case LOOK_STICKERS: return look_label(TG_STR(MSG_W_LOOK_STICKER_PACK_S));
    default: return look_label(TG_STR(MSG_RQ_LOOK));
    }
}

const char *look_title(int page)
{
    return look_name(page == LOOK_PATTERN ? look.page : page);
}

int look_back(int page)
{
    return page == LOOK_MAIN      ? MANAGE_MAIN
           : page == LOOK_PATTERN ? look.page
                                  : LOOK_MAIN;
}

void look_begin(unsigned long peer)
{
    memset(&look, 0, sizeof(look));
    look.peer = peer;
}

/* What Telegram offers; what does not come is only not offered. */
int look_read(tg_gui_state *state, int page, int step)
{
    int n;

    state->status[0] = '\0';
    if (page == LOOK_EMOJI || page == LOOK_STICKERS) {
        n = page == LOOK_EMOJI ? tg_gui_session_look_emoji_sets(stdout)
                               : tg_gui_session_sticker_sets(stdout);
        look.sets = n < 0 ? 0 : n;
        return 0;
    }
    n = step < 2 ? tg_gui_session_look_colors(step, stdout)
                 : tg_gui_session_look_emoji(step == 2
                                                 ? TG_GUI_LOOK_LIST_STATUSES
                                                 : TG_GUI_LOOK_LIST_PATTERNS,
                                             stdout);
    n = n < 0 ? 0 : n;
    if (step < 2) {
        look.colors[step] = n;
    } else if (step == 2) {
        look.statuses = n;
    } else {
        look.patterns = n;
    }
    return step < 3;
}

/* What a colour is called, by its hue. */
const char *look_hue(unsigned long rgb)
{
    long r = (long)((rgb >> 16) & 255UL);
    long g = (long)((rgb >> 8) & 255UL);
    long b = (long)(rgb & 255UL);
    long mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    long mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    long h;

    if (mx - mn < 40L) {
        return TG_STR(MSG_W_COL_GREY);
    }
    if (mx == r) {
        h = 60L * (g - b) / (mx - mn);
        h += h < 0L ? 360L : 0L;
    } else if (mx == g) {
        h = 120L + 60L * (b - r) / (mx - mn);
    } else {
        h = 240L + 60L * (r - g) / (mx - mn);
    }
    return h < 15L    ? TG_STR(MSG_W_COL_RED)
           : h < 42L  ? TG_STR(MSG_W_COL_ORANGE)
           : h < 70L  ? TG_STR(MSG_W_COL_YELLOW)
           : h < 165L ? TG_STR(MSG_W_COL_GREEN)
           : h < 200L ? TG_STR(MSG_W_COL_CYAN)
           : h < 255L ? TG_STR(MSG_W_COL_BLUE)
           : h < 290L ? TG_STR(MSG_W_COL_VIOLET)
           : h < 345L ? TG_STR(MSG_W_COL_PINK)
                      : TG_STR(MSG_W_COL_RED);
}

/* Telegram's seven of old come without their colours: these are as its own
   clients have them. */
static const unsigned long look_old[7] = {0xcc5049UL, 0xd67722UL, 0x955cdbUL,
                                          0x40a920UL, 0x309ebaUL, 0x368ad1UL,
                                          0xc7508bUL};

int look_rgb(const tg_mtproto_look_color *c, unsigned long *rgb)
{
    int k;

    rgb[0] = c->id < 7UL ? look_old[c->id] : 0x808080UL;
    if (c->rgb_count == 0) {
        return 1;
    }
    for (k = 0; k < c->rgb_count && k < 3; ++k) {
        rgb[k] = c->rgb[k];
    }
    return k;
}

void look_color_name(char *out, unsigned long size,
                     const tg_mtproto_look_color *c)
{
    unsigned long rgb[3];
    int n = look_rgb(c, rgb);
    const char *hue;

    switch (c->rgb_count == 0 ? (int)c->id : -1) {
    case 0: hue = TG_STR(MSG_W_COL_RED); break;
    case 1: hue = TG_STR(MSG_W_COL_ORANGE); break;
    case 2: hue = TG_STR(MSG_W_COL_VIOLET); break;
    case 3: hue = TG_STR(MSG_W_COL_GREEN); break;
    case 4: hue = TG_STR(MSG_W_COL_CYAN); break;
    case 5: hue = TG_STR(MSG_W_COL_BLUE); break;
    case 6: hue = TG_STR(MSG_W_COL_PINK); break;
    default: hue = look_hue(rgb[0]); break;
    }
    if (n == 1) {
        column_plain(out, size, hue);
    } else {
        tg_locale_format(out, size,
                         n == 2 ? TG_STR(MSG_W_COL_S_TWO)
                                : TG_STR(MSG_W_COL_S_THREE),
                         hue);
    }
}

static void look_color_now(char *out, unsigned long size, int profile,
                           int set, unsigned long id)
{
    int k;

    if (!set) {
        column_plain(out, size, TG_STR(MSG_W_V_DEFAULT));
        return;
    }
    for (k = 0; k < look.colors[profile]; ++k) {
        const tg_mtproto_look_color *c = tg_gui_session_look_color(profile, k);

        if (c->id == id) {
            look_color_name(out, size, c);
            return;
        }
    }
    column_plain(out, size,
                 id == TG_MTPROTO_COLOR_GIFT ? TG_STR(MSG_W_V_A_GIFT)
                                             : TG_STR(MSG_W_V_NOT_KNOWN));
}

/* The k-th emoji of a list: "wave", or "emoji 3". */
void look_emoji_name(char *out, unsigned long size, int list, int k)
{
    char name[24];

    tg_gui_session_look_emoji_name(list, k, name, sizeof(name));
    if (name[0] != '\0') {
        column_plain(out, size, name);
    } else {
        tg_locale_format(out, size, TG_STR(MSG_W_V_EMOJI_LU),
                         (unsigned long)(k + 1));
    }
}

static void look_line(settings *set, int page, int icon, const char *value)
{
    dv_info_row *row =
        settings_add(set, DV_INFO_LINE, page, icon, look_name(page));

    row->on = 1;
    column_plain(row->value, sizeof(row->value), value);
}

static void look_main_rows(settings *set)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    const tg_mtproto_chat_look *now = tg_gui_session_chat_look();
    char value[64];
    int k;

    if (s->broadcast) {
        look_color_now(value, sizeof(value), 0, now->color_set, now->color);
        look_line(set, LOOK_NAME, DV_ICON_EDIT, value);
    }
    look_color_now(value, sizeof(value), 1, now->profile_set, now->profile);
    look_line(set, LOOK_PROFILE, DV_ICON_PERSON, value);
    k = now->status_set
            ? tg_gui_session_look_emoji_find(TG_GUI_LOOK_LIST_STATUSES,
                                             now->status_hi, now->status_lo)
            : -1;
    if (k >= 0) {
        look_emoji_name(value, sizeof(value), TG_GUI_LOOK_LIST_STATUSES, k);
    } else {
        column_plain(value, sizeof(value),
                     now->status_set ? TG_STR(MSG_W_V_AN_EMOJI)
                                     : TG_STR(MSG_W_V_LOOK_NONE));
    }
    look_line(set, LOOK_STATUS, DV_ICON_SMILE, value);
    look_line(set, LOOK_WALL, DV_ICON_PHOTO,
              now->wallpaper == 2   ? TG_STR(MSG_W_V_A_PICTURE)
              : now->wallpaper == 1 ? look_hue(now->wallpaper_rgb)
                                    : TG_STR(MSG_W_V_LOOK_NONE));
    if (!s->broadcast) { /* Telegram refuses the packs on a channel */
        look_line(set, LOOK_EMOJI, DV_ICON_SMILES,
                  now->emoji_pack[0] != '\0' ? now->emoji_pack
                                             : TG_STR(MSG_W_V_LOOK_NONE));
        look_line(set, LOOK_STICKERS, DV_ICON_BOOKMARK,
                  now->sticker_pack[0] != '\0' ? now->sticker_pack
                                               : TG_STR(MSG_W_V_LOOK_NONE));
    }
}

/* One of the page's choices; `now`: it is the one there is. */
static dv_info_row *look_choice(settings *set, int k, int now,
                                const char *text)
{
    return settings_add(set, DV_INFO_LINE, LOOK_PICK + k,
                        now ? DV_ICON_CHECK : DV_INFO_NO_ICON, text);
}

static dv_info_row *look_swatch(settings *set, int k, int now,
                                const char *text, const unsigned long *rgb,
                                int n)
{
    dv_info_row *row =
        settings_add(set, DV_INFO_PERSON, LOOK_PICK + k, -1, text);

    row->on = now;
    row->rgbs = n;
    memcpy(row->rgb, rgb, (size_t)n * sizeof(rgb[0]));
    return row;
}

static void look_color_rows(settings *set, int profile)
{
    const tg_mtproto_chat_settings *s = tg_gui_session_chat_settings_now();
    const tg_mtproto_chat_look *now = tg_gui_session_chat_look();
    int is_set = profile ? now->profile_set : now->color_set;
    unsigned long id = profile ? now->profile : now->color;
    unsigned long rgb[3];
    char text[64];
    char wants[64];
    int k;

    (void)look_choice(set, 0, !is_set, TG_STR(MSG_W_V_DEFAULT));
    for (k = 0; k < look.colors[profile]; ++k) {
        const tg_mtproto_look_color *c = tg_gui_session_look_color(profile, k);
        unsigned long need = s->broadcast ? c->channel_level : c->group_level;
        int n = look_rgb(c, rgb);

        look_color_name(text, sizeof(text), c);
        if (need > now->level) {
            tg_locale_format(wants, sizeof(wants), TG_STR(MSG_W_S_LEVEL_LU),
                             text, need);
            strcpy(text, wants);
        }
        (void)look_swatch(set, 1 + k, is_set && c->id == id, text, rgb, n);
    }
}

static void look_emoji_rows(settings *set, int list, int n, int now, int from)
{
    char text[64];
    int k;

    for (k = 0; k < n; ++k) {
        dv_info_row *row;

        look_emoji_name(text, sizeof(text), list, k);
        row = look_choice(set, from + k, k == now, text);
        tg_gui_driver_text_from_utf8(row->value, sizeof(row->value),
                                     tg_gui_session_look_emoji_alt(list, k));
    }
}

static void look_pack_rows(settings *set, int emoji)
{
    const tg_mtproto_chat_look *now = tg_gui_session_chat_look();
    char utf8[96];
    char text[64];
    int k;

    (void)look_choice(set, 0,
                      (emoji ? now->emoji_pack : now->sticker_pack)[0] == '\0',
                      TG_STR(MSG_W_V_NONE));
    (void)settings_add(set, DV_INFO_MORE, LOOK_LINK, DV_INFO_NO_ICON,
                       TG_STR(MSG_W_BY_NAME_OR_LINK));
    for (k = 0; k < look.sets && k < LOOK_LAST - LOOK_PICK &&
                set->info.count < DV_INFO_ROWS - 1;
         ++k) {
        if (emoji) {
            tg_gui_session_look_emoji_set_title(k, utf8, sizeof(utf8));
        } else {
            tg_gui_session_sticker_set_title(k, utf8, sizeof(utf8));
        }
        tg_gui_driver_text_from_utf8(text, sizeof(text), utf8);
        (void)look_choice(set, 1 + k, 0, text);
    }
}

void look_rows(settings *set, int page)
{
    const tg_mtproto_chat_look *now = tg_gui_session_chat_look();
    int k;

    switch (page) {
    case LOOK_NAME:
    case LOOK_PROFILE:
        look_color_rows(set, page == LOOK_PROFILE);
        break;
    case LOOK_PATTERN:
        k = look.page == LOOK_NAME && now->color_emoji;
        (void)look_choice(set, 0, 0, TG_STR(MSG_W_V_NONE));
        if (k) {
            (void)look_choice(set, 1, 1, TG_STR(MSG_W_KEEP_PATTERN));
        }
        look_emoji_rows(set, TG_GUI_LOOK_LIST_PATTERNS, look.patterns, -1, 2);
        break;
    case LOOK_STATUS:
        (void)look_choice(set, 0, !now->status_set, TG_STR(MSG_W_V_NONE));
        look_emoji_rows(set, TG_GUI_LOOK_LIST_STATUSES, look.statuses,
                        now->status_set
                            ? tg_gui_session_look_emoji_find(
                                  TG_GUI_LOOK_LIST_STATUSES, now->status_hi,
                                  now->status_lo)
                            : -1,
                        1);
        break;
    case LOOK_WALL:
        (void)look_choice(set, 0, now->wallpaper == 0, TG_STR(MSG_W_V_NONE));
        (void)settings_add(set, DV_INFO_MORE, LOOK_FILE, DV_INFO_NO_ICON,
                           TG_STR(MSG_W_A_PICTURE_CHOICE));
        for (k = 0; k < 9; ++k) {
            (void)look_swatch(set, 1 + k,
                              now->wallpaper == 1 &&
                                  now->wallpaper_rgb == look_walls[k],
                              look_hue(look_walls[k]), &look_walls[k], 1);
        }
        break;
    case LOOK_EMOJI:
    case LOOK_STICKERS:
        look_pack_rows(set, page == LOOK_EMOJI);
        break;
    default:
        look_main_rows(set);
        break;
    }
}

static void look_refused(tg_gui_state *state, int rc, const char *why)
{
    const char *text = rc != -2 ? 0
                       : strncmp(why, "BOOST", 5) == 0
                           ? TG_STR(MSG_ST_BOOSTS_REQUIRED)
                       : strcmp(why, "PARTICIPANTS_TOO_FEW") == 0
                           ? TG_STR(MSG_ST_TOO_FEW_FOR_STICKERS)
                       : strcmp(why, "STICKERSET_INVALID") == 0
                           ? TG_STR(MSG_ST_NO_SUCH_PACK)
                           : 0;

    if (text != 0) {
        column_plain(state->status, sizeof(state->status), text);
    } else {
        tg_gui_frontend_chat_refusal(state->status, sizeof(state->status), rc,
                                     why);
    }
}

/* It was changed: how it is now, on the first page. */
static int look_changed(settings *set, tg_gui_state *state)
{
    if (tg_gui_session_chat_settings_read(look.peer, stdout) != 0) {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_LOOK_CHANGED));
    }
    set->page = LOOK_MAIN;
    return MANAGE_PAGE;
}

static int look_set(settings *set, tg_gui_state *state, int what, long a,
                    long b, const char *text)
{
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_chat_look_set(look.peer, what, a, b, text, why,
                                      sizeof(why), stdout);
    if (rc != 0) {
        look_refused(state, rc, why);
        return MANAGE_DONE;
    }
    return look_changed(set, state);
}

static int look_color_set(settings *set, tg_gui_state *state, long pattern)
{
    return look_set(set, state,
                    look.page == LOOK_PROFILE ? TG_GUI_LOOK_PROFILE_COLOR
                                              : TG_GUI_LOOK_NAME_COLOR,
                    look.color, pattern, 0);
}

/* Choice k of the page, 0 = none. */
static int look_picked(settings *set, tg_gui_state *state, int k)
{
    int profile = set->page == LOOK_PROFILE;

    switch (set->page) {
    case LOOK_NAME:
    case LOOK_PROFILE:
        if (k > look.colors[profile]) {
            return MANAGE_DONE;
        }
        look.page = set->page;
        look.color =
            k == 0 ? -1L
                   : (long)tg_gui_session_look_color(profile, k - 1)->id;
        if (k == 0 || look.patterns == 0) {
            return look_color_set(set, state, -1L);
        }
        set->page = LOOK_PATTERN;
        return MANAGE_PAGE;
    case LOOK_PATTERN:
        return look_color_set(set, state,
                              k == 0 ? -1L : k == 1 ? -2L : (long)k - 2L);
    case LOOK_STATUS:
        return look_set(set, state, TG_GUI_LOOK_STATUS, (long)k - 1L, 0L, 0);
    case LOOK_WALL:
        return k > 9 ? MANAGE_DONE
                     : look_set(set, state, TG_GUI_LOOK_WALLPAPER,
                                k == 0 ? -1L : (long)look_walls[k - 1], 0L,
                                0);
    case LOOK_EMOJI:
    case LOOK_STICKERS:
        return look_set(set, state,
                        set->page == LOOK_EMOJI ? TG_GUI_LOOK_EMOJI_PACK
                                                : TG_GUI_LOOK_STICKER_PACK,
                        (long)k - 1L, 0L, 0);
    default:
        return MANAGE_DONE;
    }
}

int look_do(settings *set, tg_gui_state *state, int id)
{
    state->status[0] = '\0';
    if (id >= LOOK_PICK && id <= LOOK_LAST) {
        return look_picked(set, state, id - LOOK_PICK);
    }
    switch (id) {
    case LOOK_LINK:
        look.page = set->page;
        return MANAGE_FORM;
    case LOOK_FILE:
        return MANAGE_FILE;
    case LOOK_MAIN:
    case LOOK_EMOJI:
    case LOOK_STICKERS:
        look.sets = 0;
        set->page = id;
        return MANAGE_READ;
    default:
        set->page = id;
        return MANAGE_PAGE;
    }
}

const char *look_pack(void)
{
    const tg_mtproto_chat_look *now = tg_gui_session_chat_look();

    return look.page == LOOK_EMOJI ? now->emoji_pack : now->sticker_pack;
}

int look_typed(settings *set, tg_gui_state *state, const char *text)
{
    int rc;

    if (text[0] == '\0') {
        return MANAGE_PAGE;
    }
    rc = look_set(set, state,
                  look.page == LOOK_EMOJI ? TG_GUI_LOOK_EMOJI_PACK
                                          : TG_GUI_LOOK_STICKER_PACK,
                  -1L, 0L, text);
    if (rc == MANAGE_PAGE) {
        state->status[0] = '\0'; /* the form takes that for a refusal */
    }
    return rc;
}

int look_picture(settings *set, tg_gui_state *state, const char *path)
{
    char why[48];
    const char *e;
    int rc = tg_gui_session_chat_wallpaper_picture(look.peer, path, stdout);

    if (rc == 0) {
        (void)look_changed(set, state);
        return 0;
    }
    e = tg_gui_session_last_transfer_error();
    sprintf(why, "%.47s", e != 0 ? e : "");
    if (rc == 2 || rc == 3) {
        column_plain(state->status, sizeof(state->status),
                     rc == 2 ? TG_STR(MSG_ST_PICTURE_TOO_BIG)
                             : TG_STR(MSG_ST_COULD_NOT_READ_THAT_FILE));
    } else if (rc == 7) {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_NOT_A_PICTURE_S), why);
    } else {
        look_refused(state, why[0] != '\0' ? -2 : -1, why);
    }
    return rc;
}
