/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See settings.h.
 */

#include "settings.h"

#include "account.h"
#include "business.h"
#include "folders.h"
#include "habits.h"
#include "keys.h"
#include "loads.h"
#include "look.h"
#include "manage.h"
#include "notices.h"
#include "packs.h"
#include "walls.h"
#include "proxies.h"
#include "rules.h"
#include "saves.h"
#include "room.h"
#include "secret.h"
#include "self.h"
#include "invites.h"
#include "sharing.h"
#include "terms.h"
#include "told.h"
#include "tongue.h"
#include "trail.h"
#include "column.h"
#include "tg_avatar.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_rexx.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_notify.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define SETTINGS_TEXT_FACE TG_STR(MSG_M_SET_FACE)

/* The ones that mean something in this window. */
static int settings_used(int id)
{
    switch (id) {
    case TG_GUI_SET_NOTIFY:
    case TG_GUI_SET_BEEP:
    case TG_GUI_SET_QUIET:
    case TG_GUI_SET_SOUND_FILE:
    case TG_GUI_SET_CHIME:
    case TG_GUI_SET_STICKERS:
    case TG_GUI_SET_CACHE:
    case TG_GUI_SET_CACHE_CLEAR:
    case TG_GUI_SET_EMOTICONS:
    case TG_GUI_SET_PREVIEWS:
    case TG_GUI_SET_MARKDOWN:
    case TG_GUI_SET_TYPING:
    case TG_GUI_SET_DOWNLOAD:
    case TG_GUI_SET_PLAYER:
    case TG_GUI_SET_AREXX_PORT:
    case TG_GUI_SET_AREXX_SEND:
    case TG_GUI_SET_AREXX_NEWS:
    case TG_GUI_SET_AREXX_START:
    case TG_GUI_SET_AREXX_QUIT:
    case TG_GUI_SET_AREXX_ONLINE:
    case TG_GUI_SET_AREXX_OFFLINE:
        return 1;
    default:
        return 0;
    }
}

/* The icon of the group whose first line that is. */
static int settings_icon(int id)
{
    switch (id) {
    case TG_GUI_SET_NOTIFY: return DV_ICON_BELL;
    case TG_GUI_SET_STICKERS: return DV_ICON_PHOTO;
    case TG_GUI_SET_MARKDOWN: return DV_ICON_EDIT;
    default: return DV_ICON_FOLDER;
    }
}

dv_info_row *settings_add(settings *set, int kind, int id, int icon,
                          const char *text)
{
    dv_info_row *row = &set->info.row[set->info.count];
    char *label = set->label[set->info.count];

    memset(row, 0, sizeof(*row));
    if (set->info.count + 1 <
        (int)(sizeof(set->label) / sizeof(set->label[0]))) {
        ++set->info.count;
    }
    column_plain(label, sizeof(set->label[0]), text);
    row->kind = kind;
    row->id = id;
    row->icon = icon;
    row->text = label;
    row->sub = "";
    return row;
}

/* What it is set to, without the arrows the core's panel has around it. */
static void settings_value(const tg_gui_state *state, int id, char *out,
                           unsigned long size)
{
    char text[128];
    const char *from = text;
    unsigned long n;

    tg_gui_settings_value(state, id, text, sizeof(text));
    n = (unsigned long)strlen(text);
    if (n > 4UL && text[0] == '<' && text[n - 1UL] == '>') {
        text[n - 2UL] = '\0';
        from += 2;
    }
    column_plain(out, size, from);
}

static void settings_line(settings *set, const tg_gui_state *state, int line)
{
    int id = tg_gui_settings_line_id(line);
    int kind = tg_gui_settings_kind(id);
    int off = tg_gui_settings_disabled(state, id);
    char value[8];
    dv_info_row *row =
        settings_add(set, kind == TG_GUI_SET_KIND_SWITCH ? DV_INFO_SWITCH
                                                         : DV_INFO_LINE,
                     off ? 0 : id, -1, tg_gui_settings_line_label(line));

    if (kind == TG_GUI_SET_KIND_SWITCH) {
        tg_gui_settings_value(state, id, value, sizeof(value));
        row->on = value[1] == 'x' && !off;
        return;
    }
    row->on = 1; /* the value in blue */
    if (id == TG_GUI_SET_DOWNLOAD) {
        const char *dir = tg_gui_session_download_dir();
        unsigned long n = (unsigned long)strlen(dir);

        n = n >= sizeof(row->value) ? sizeof(row->value) - 1UL : n;
        memcpy(row->value, dir, n);
        row->value[n] = '\0';
    } else if (id != TG_GUI_SET_CHIME) {
        settings_value(state, id, row->value, sizeof(row->value));
    }
}

/* What is blue as a rule, in one of eight colours. */
static void settings_tint(settings *set)
{
    int k;

    for (k = 0; k < DV_TINTS; ++k) {
        dv_info_row *row = settings_add(
            set, DV_INFO_PERSON, SETTINGS_TINT + 1 + k, -1,
            k == 0 ? TG_STR(MSG_W_V_DEFAULT) : look_hue(dv_tint_rgb(k)));

        row->on = k == set->tint;
        row->rgbs = 1;
        row->rgb[0] = dv_tint_rgb(k);
    }
}

static const char *settings_theme_name(int theme)
{
    return theme == DV_NIGHT  ? TG_STR(MSG_SETV_SKIN_DARK)
           : theme == DV_GREY ? TG_STR(MSG_W_COL_GREY)
           : theme == DV_BLUE ? TG_STR(MSG_W_COL_BLUE)
                              : TG_STR(MSG_SETV_SKIN_LIGHT);
}

/* Telegram Desktop's own two, and those of the old Workbenches. */
static void settings_themes(settings *set)
{
    int k;

    for (k = 0; k < DV_THEMES; ++k) {
        dv_info_row *row = settings_add(set, DV_INFO_PERSON,
                                        SETTINGS_THEME + 1 + k, -1,
                                        settings_theme_name(k));

        row->on = k == set->theme;
        row->sub = k == DV_GREY   ? "Workbench 3.1"
                   : k == DV_BLUE ? "Workbench 1.3"
                                  : "";
        row->rgbs = 3;
        dv_theme_swatch(k, row->rgb);
    }
}

/* The languages whose messages are not translated. */
static void settings_tongues(settings *set)
{
    char name[32];
    int k;

    for (k = 0; k < TONGUES; ++k) {
        tg_gui_driver_text_from_utf8(name, sizeof(name), tongue_name(k));
        settings_add(set, DV_INFO_SWITCH, SETTINGS_TONGUES + 1 + k, -1, name)
            ->on = tongue_left(k);
    }
}

/* Beside the language of the program: which one, or how many. */
static void settings_left(settings *set)
{
    dv_info_row *row =
        settings_add(set, DV_INFO_LINE, SETTINGS_TONGUES, DV_ICON_TRANSLATE,
                     TG_STR(MSG_X_LEAVE_TONGUES));
    int n = 0;
    int k;

    row->on = 1;
    for (k = 0; k < TONGUES; ++k) {
        if (tongue_left(k) && ++n == 1) {
            tg_gui_driver_text_from_utf8(row->value, sizeof(row->value),
                                         tongue_name(k));
        }
    }
    if (n > 1) {
        sprintf(row->value, "%d", n);
    }
}

int settings_holds(int page, int line)
{
    int lines = tg_gui_settings_lines();
    int k;

    if (page < SETTINGS_PAGE || page >= SETTINGS_PAGE + lines) {
        return 0;
    }
    for (k = page - SETTINGS_PAGE + 1;
         k < lines && tg_gui_settings_line_id(k) != 0; ++k) {
        if (tg_gui_settings_line_id(k) == line) {
            return 1;
        }
    }
    return 0;
}

int settings_read(int page)
{
    if (self_is_page(page)) {
        return self_read(page);
    }
    return settings_holds(page, TG_GUI_SET_NOTIFY) ? terms_joined_read()
                                                   : habits_quick_ask();
}

void settings_rows(settings *set, const tg_gui_state *state,
                   const dv_menu *me)
{
    int lines = tg_gui_settings_lines();
    int heading = -1;
    int pictures = 0;
    int notices = 0;
    int writing = 0;
    int k;

    set->info.count = 0;
    if (account_is_page(set->page)) {
        account_rows(set, set->page);
        return;
    }
    if (business_is_page(set->page)) {
        business_rows(set, set->page);
        return;
    }
    if (folders_is_page(set->page)) {
        folders_rows(set, set->page);
        return;
    }
    if (manage_is_page(set->page)) {
        manage_rows(set, set->page);
        return;
    }
    if (rules_is_page(set->page)) {
        rules_rows(set, set->page);
        return;
    }
    if (sharing_is_page(set->page)) {
        sharing_rows(set, set->page);
        return;
    }
    if (set->page == INVITES_PAGE) {
        invites_rows(set);
        return;
    }
    if (told_is_page(set->page)) {
        told_rows(set, set->page);
        return;
    }
    if (notices_is_page(set->page)) {
        notices_rows(set, set->page);
        return;
    }
    if (proxies_is_page(set->page)) {
        proxies_rows(set);
        return;
    }
    if (set->page == KEYS_PAGE) {
        keys_rows(set);
        return;
    }
    if (set->page == TRAIL_PAGE) {
        trail_rows(set);
        return;
    }
    if (set->page == LOADS_PAGE) {
        loads_rows(set);
        return;
    }
    if (set->page == ROOM_PAGE) {
        room_rows(set);
        return;
    }
    if (self_is_page(set->page)) {
        self_rows(set, set->page);
        return;
    }
    if (set->page == HABITS_PAGE) {
        habits_rows(set);
        return;
    }
    if (packs_is_page(set->page)) {
        packs_rows(set);
        return;
    }
    if (walls_is_page(set->page)) {
        walls_rows(set, state);
        return;
    }
    if (set->page == SAVES_PAGE) {
        saves_rows(set);
        return;
    }
    if (set->page == SETTINGS_TINT) {
        settings_tint(set);
        return;
    }
    if (set->page == SETTINGS_THEME) {
        settings_themes(set);
        return;
    }
    if (set->page == SETTINGS_TONGUES) {
        settings_tongues(set);
        return;
    }
    if (set->page != 0) {
        for (k = set->page - SETTINGS_PAGE + 1;
             k < lines && tg_gui_settings_line_id(k) != 0; ++k) {
            if (settings_used(tg_gui_settings_line_id(k)) &&
                !(tg_gui_settings_line_id(k) == TG_GUI_SET_CHIME &&
                  state->notify_sound[0] == '\0')) {
                settings_line(set, state, k);
            }
            if (tg_gui_settings_line_id(k) == TG_GUI_SET_CACHE_CLEAR) {
                SETTINGS_PUT(set->label[set->info.count - 1], room_title());
                strcpy(set->info.row[set->info.count - 1].value, set->used);
            }
            pictures |= tg_gui_settings_line_id(k) == TG_GUI_SET_STICKERS;
            notices |= tg_gui_settings_line_id(k) == TG_GUI_SET_NOTIFY;
            writing |= tg_gui_settings_line_id(k) == TG_GUI_SET_MARKDOWN;
            if (tg_gui_settings_line_id(k) == TG_GUI_SET_NOTIFY &&
                set->beacon != 0) {
                settings_add(set, DV_INFO_SWITCH, SETTINGS_BEACON, -1,
                             TG_STR(MSG_W_BEACON))
                    ->on = set->beacon > 1;
            }
        }
        if (pictures) {
            dv_info_row *row;

            settings_add(set, DV_INFO_SWITCH, SETTINGS_FACES, -1,
                         TG_STR(MSG_X_SHOW_FACES))
                ->on = set->faces;
            settings_add(set, DV_INFO_SWITCH, SETTINGS_PAGES, -1,
                         TG_STR(MSG_X_SHOW_PAGES))
                ->on = set->pages;
            loads_door(set);
            habits_door(set);
            packs_doors(set);
            row = settings_add(set, DV_INFO_LINE, SETTINGS_THEME, -1,
                               TG_STR(MSG_SET_SKIN));
            row->on = 1;
            column_plain(row->value, sizeof(row->value),
                         settings_theme_name(set->theme));
            if (set->theme <= DV_NIGHT) { /* the others have their own */
                row = settings_add(set, DV_INFO_LINE, SETTINGS_TINT, -1,
                                   TG_STR(MSG_X_ACCENT));
                row->on = 1;
                column_plain(row->value, sizeof(row->value),
                             set->tint == 0
                                 ? TG_STR(MSG_W_V_DEFAULT)
                                 : look_hue(dv_tint_rgb(set->tint)));
            }
            walls_door(set);
            settings_add(set, DV_INFO_SWITCH, SETTINGS_STORIES, -1,
                         TG_STR(MSG_SET_STORIES))
                ->on = set->stories;
        }
        if (notices) {
            habits_count_row(set);
            terms_joined_row(set);
            notices_doors(set);
        }
        if (writing) {
            habits_writing_rows(set);
        }
        return;
    }
    if (me != 0 && me->name[0] != '\0') {
        dv_info_row *row = settings_add(set, DV_INFO_COVER, 0, -1, me->name);

        memcpy(row->initials, me->initials, sizeof(me->initials));
        row->color = me->color;
        row->id_hi = me->id_hi;
        row->id_lo = me->id_lo;
        row->who = DV_WHO_PERSON;
        (void)settings_add(set, DV_INFO_LINE, ACCOUNT_PROFILE, DV_ICON_EDIT,
                           TG_STR(MSG_RQ_MY_PROFILE));
        (void)settings_add(set, DV_INFO_LINE, ACCOUNT_PHOTO, DV_ICON_PHOTO,
                           SETTINGS_TEXT_FACE);
        (void)settings_add(set, DV_INFO_LINE, ACCOUNT_FACELESS,
                           DV_ICON_DELETE, TG_STR(MSG_X_FACE_DELETE));
        self_doors(set);
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    }
    for (k = 0; k < lines; ++k) {
        int id = tg_gui_settings_line_id(k);

        if (id == 0) {
            heading = k;
        } else if (heading >= 0 && settings_used(id)) {
            (void)settings_add(set, DV_INFO_LINE, SETTINGS_PAGE + heading,
                               settings_icon(id),
                               tg_gui_settings_line_label(heading));
            heading = -1;
        }
    }
    (void)settings_add(set, DV_INFO_LINE, ACCOUNT_PRIVACY, DV_ICON_LOCK,
                       TG_STR(MSG_RQ_PRIVACY));
    (void)settings_add(set, DV_INFO_LINE, FOLDERS_LIST, DV_ICON_FOLDER,
                       folders_title(FOLDERS_LIST));
    (void)settings_add(set, DV_INFO_LINE, ACCOUNT_DEVICES, DV_ICON_DEVICES,
                       TG_STR(MSG_RQ_DEVICES));
    SETTINGS_PUT(settings_add(set, DV_INFO_LINE, PROXIES_PAGE,
                              DV_ICON_SHIELD, proxies_title())->value,
                 tg_proxy_in_use() >= 0
                     ? proxies_kind(tg_proxy_at(tg_proxy_in_use())->kind)
                     : TG_STR(MSG_M_PROXY_NONE));
    (void)settings_add(set, DV_INFO_LINE, KEYS_PAGE, DV_ICON_SLIDERS,
                       keys_title());
    for (k = 0; k < lines; ++k) {
        if (tg_gui_settings_line_id(k) == TG_GUI_SET_LANGUAGE) {
            dv_info_row *row =
                settings_add(set, DV_INFO_LINE, TG_GUI_SET_LANGUAGE,
                             DV_ICON_TRANSLATE, tg_gui_settings_line_label(k));

            row->on = 1;
            settings_value(state, TG_GUI_SET_LANGUAGE, row->value,
                           sizeof(row->value));
        }
    }
    settings_left(set);
    for (k = 0; k < lines; ++k) {
        int id = tg_gui_settings_line_id(k);

        if ((id == TG_GUI_SET_UPDATES && state->update_can) ||
            (id == TG_GUI_SET_UPDATE_AUTO && state->update_can &&
             state->update_check)) {
            settings_line(set, state, k);
            set->info.row[set->info.count - 1].icon =
                id == TG_GUI_SET_UPDATES ? DV_ICON_TURN : DV_INFO_NO_ICON;
        }
    }
    (void)settings_add(set, DV_INFO_LINE, BUSINESS_MAIN, DV_ICON_STAR,
                       business_title(BUSINESS_MAIN));
    (void)settings_add(set, DV_INFO_LINE, TRAIL_PAGE, DV_ICON_INFO,
                       trail_title());
}

const char *settings_title(const settings *set)
{
    return account_is_page(set->page)   ? account_title(set->page)
           : business_is_page(set->page) ? business_title(set->page)
           : folders_is_page(set->page) ? folders_title(set->page)
           : manage_is_page(set->page)  ? manage_title(set->page)
           : rules_is_page(set->page)   ? rules_title(set->page)
           : told_is_page(set->page)    ? told_title(set->page)
           : notices_is_page(set->page) ? notices_title(set->page)
           : sharing_is_page(set->page) ? sharing_title(set->page)
           : set->page == INVITES_PAGE  ? invites_title()
           : proxies_is_page(set->page) ? proxies_title()
           : set->page == KEYS_PAGE     ? keys_title()
           : set->page == LOADS_PAGE    ? loads_title()
           : set->page == ROOM_PAGE     ? room_title()
           : set->page == HABITS_PAGE   ? habits_title()
           : packs_is_page(set->page)   ? packs_title(set->page)
           : walls_is_page(set->page)   ? walls_title(set->page)
           : self_is_page(set->page)    ? self_title(set->page)
           : set->page == SAVES_PAGE    ? saves_title()
           : set->page == TRAIL_PAGE    ? trail_title()
           : set->page == SETTINGS_TINT ? TG_STR(MSG_X_ACCENT)
           : set->page == SETTINGS_THEME ? TG_STR(MSG_SET_SKIN)
           : set->page == SETTINGS_TONGUES ? TG_STR(MSG_X_LEAVE_TONGUES)
           : set->page != 0
               ? tg_gui_settings_line_label(set->page - SETTINGS_PAGE)
               : TG_STR(MSG_SET_TITLE);
}

static void settings_say(tg_gui_state *state, const char *text)
{
    column_plain(state->status, sizeof(state->status), text);
}

/* A file of one line, on or off. */
static void settings_save(tg_gui_state *state, const char *path, int on,
                          const char *failed)
{
    (void)mkdir("data", 0777);
    if (tg_gui_emoji_preferences_save(path, on) != 0) {
        settings_say(state, failed);
    }
}

static void settings_save_notify(tg_gui_state *state)
{
    (void)mkdir("data", 0777);
    if (tg_gui_notify_preferences_save(
            TG_NOTIFY_FILE, state->notify_mode, state->notify_beep,
            state->notify_explicit, state->notify_sound,
            state->notify_quiet) != 0) {
        settings_say(state, TG_STR(MSG_ST_COULD_NOT_SAVE_THE_NEW));
    }
}

static void settings_stickers(tg_gui_state *state)
{
    tg_gui_set_stickers(state, tg_gui_stickers_pressed(state));
    if (state->stickers) {
        /* asked again: a datatype may have come since */
        tg_image_dt_forget_webp();
        state->sticker_can = tg_image_dt_reads_webp();
    }
    tg_mtproto_set_sticker_stills(state->stickers && state->sticker_can);
    (void)mkdir("data", 0777);
    if (tg_gui_emoji_preferences_save_choice(TG_GUI_STICKERS_FILE,
                                             state->stickers,
                                             state->stickers_explicit) != 0) {
        settings_say(state, TG_STR(MSG_ST_COULD_NOT_SAVE_THE_STICKER));
    } else if (state->stickers && !state->sticker_can) {
        settings_say(state, TG_STR(MSG_ST_NO_WEBP_DATATYPE_HERE_STICKERS));
    }
}

static const unsigned long settings_quiet[] = {0UL, 5UL, 10UL, 30UL, 60UL};
static const unsigned long settings_cache[] = {
    25UL,  50UL,  100UL,
    250UL, 500UL, TG_GUI_PHOTO_CACHE_UNLIMITED_MB};
#define SETTINGS_N(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* Choice k of a line put in the state: 0 = there is no such one. */
static int settings_put(tg_gui_state *state, int id, int k)
{
    switch (id) {
    case TG_GUI_SET_NOTIFY:
        state->notify_mode = k;
        return k <= TG_GUI_NOTIFY_POPUP_TEXT;
    case TG_GUI_SET_QUIET:
        state->notify_quiet = k < SETTINGS_N(settings_quiet)
                                  ? settings_quiet[k]
                                  : 0UL;
        return k < SETTINGS_N(settings_quiet);
    case TG_GUI_SET_CACHE:
        state->photo_cache_limit_mb =
            k < SETTINGS_N(settings_cache) ? settings_cache[k] : 50UL;
        return k < SETTINGS_N(settings_cache);
    default:
        return 0;
    }
}

/* Every value the line can have, as the core words it. */
static void settings_choices(settings *set, tg_gui_state *state, int id)
{
    int mode = state->notify_mode;
    unsigned long quiet = state->notify_quiet;
    unsigned long cache = state->photo_cache_limit_mb;
    char now[48];

    set->id = id;
    set->choices = 0;
    set->now = -1;
    settings_value(state, id, now, sizeof(now));
    while (set->choices < SETTINGS_CHOICES &&
           settings_put(state, id, set->choices)) {
        char *text = set->choice[set->choices];

        settings_value(state, id, text, sizeof(set->choice[0]));
        if (strcmp(text, now) == 0) {
            set->now = set->choices;
        }
        ++set->choices;
    }
    state->notify_mode = mode;
    state->notify_quiet = quiet;
    state->photo_cache_limit_mb = cache;
}

void settings_choose(settings *set, tg_gui_state *state, int k)
{
    state->status[0] = '\0';
    if (k < 0 || k >= set->choices) {
        return;
    }
    if (notices_is_page(set->page)) {
        notices_choose(set, state, k);
        return;
    }
    if (set->page == LOADS_PAGE) {
        loads_choose(set, k);
        return;
    }
    if (self_is(set->id)) {
        self_choose(set, state, k);
        return;
    }
    if (secret_is(set->id)) {
        secret_choose(set, state, k);
        return;
    }
    if (terms_is(set->id)) {
        terms_choose(set, state, k);
        return;
    }
    if (habits_is(set->id)) {
        habits_choose(set, state, k);
        return;
    }
    if (set->id >= ACCOUNT_KEY) {
        account_choose(set, state, k);
        return;
    }
    (void)settings_put(state, set->id, k);
    if (set->id == TG_GUI_SET_CACHE) {
        (void)mkdir("data", 0777);
        if (tg_gui_photo_preferences_save(
                "data/telegram-photos.txt", state->inline_photos,
                state->inline_photos_explicit, state->photo_dither,
                state->photo_cache_limit_mb) != 0) {
            settings_say(state, TG_STR(MSG_ST_COULD_NOT_SAVE_PHOTO_SETTING));
        }
        return;
    }
    if (set->id == TG_GUI_SET_NOTIFY) {
        state->notify_explicit = 1;
    }
    settings_save_notify(state);
}

char *settings_script(tg_gui_state *state, int id)
{
    int event = TG_GUI_SET_AREXX_EVENT(id);

    return event >= 0                    ? state->arexx_event[event]
           : id == TG_GUI_SET_AREXX_NEWS ? state->arexx_news
                                         : 0;
}

void settings_path(tg_gui_state *state, int id, const char *path)
{
    int player = id == TG_GUI_SET_PLAYER;
    int event = TG_GUI_SET_AREXX_EVENT(id);
    char *script = settings_script(state, id);
    char *out = player        ? state->video_player
                : script != 0 ? script
                              : state->notify_sound;
    unsigned long size = player   ? sizeof(state->video_player)
                         : script != 0 ? sizeof(state->arexx_news)
                                       : sizeof(state->notify_sound);

    state->status[0] = '\0';
    if (strlen(path) >= size) {
        settings_say(state, TG_STR(MSG_ST_THAT_DRAWER_NAME_IS_NOT));
        return;
    }
    strcpy(out, path);
    if (!player && script == 0) {
        settings_save_notify(state);
        return;
    }
    (void)mkdir("data", 0777);
    if (tg_gui_player_save(player       ? TG_GUI_PLAYER_FILE
                           : event >= 0 ? tg_gui_arexx_event_file(event)
                                        : TG_GUI_AREXX_NEWS_FILE,
                           path) != 0) {
        settings_say(state,
                     player ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_MEDIA)
                            : TG_STR(MSG_ST_COULD_NOT_SAVE_THE_SCRIPT));
    }
}

/* The two switches of ARexx: the port opens or closes at once. */
static void settings_arexx(tg_gui_state *state, int id)
{
    if (id == TG_GUI_SET_AREXX_SEND) {
        state->arexx_send = !state->arexx_send;
    } else {
        state->arexx_port = !state->arexx_port;
        if (state->arexx_port) {
            tg_gui_rexx_open();
        } else {
            tg_gui_rexx_close();
        }
    }
    (void)mkdir("data", 0777);
    if (tg_gui_arexx_preferences_save(TG_GUI_AREXX_FILE, state->arexx_port,
                                      state->arexx_send) != 0) {
        settings_say(state, TG_STR(MSG_ST_COULD_NOT_SAVE_THE_AREXX));
    }
}

int settings_do(settings *set, tg_gui_state *state, int id)
{
    int k;

    state->status[0] = '\0';
    if (id >= RULES_PAGE && id <= RULES_LAST) {
        return rules_do(set, state, id);
    }
    if (loads_is(set, id)) {
        return loads_do(set, id);
    }
    if (id >= ROOM_PAGE && id <= ROOM_LAST) {
        return room_do(set, id);
    }
    if (id == BUSINESS_MAIN && set->page == 0) {
        (void)business_do(set, state, id);
        return SETTINGS_READ;
    }
    if (self_is(id)) {
        return self_do(set, state, id);
    }
    if (secret_is(id)) {
        return secret_do(set, id);
    }
    if (terms_is(id)) {
        return terms_do(set, state, id);
    }
    if (habits_is(id)) {
        return habits_do(set, id);
    }
    if (id == SETTINGS_FACES || id == SETTINGS_PAGES) {
        int *on = id == SETTINGS_FACES ? &set->faces : &set->pages;

        *on = !*on;
        return SETTINGS_SHOWN;
    }
    if (id == PROXIES_PAGE && set->page == 0) {
        set->page = id;
        return SETTINGS_DONE;
    }
    if (id >= NOTICES_PEOPLE && id <= NOTICES_LAST) {
        return notices_do(set, id);
    }
    if (id >= TRAIL_PAGE && id <= TRAIL_LAST) {
        set->page = TRAIL_PAGE;
        return id == TRAIL_COPY ? SETTINGS_COPY : SETTINGS_DONE;
    }
    if (id >= KEYS_PAGE && id <= KEYS_LAST) {
        keys_do(set, state, id);
        return SETTINGS_DONE;
    }
    if (id > SETTINGS_TINT && id <= SETTINGS_TINT + DV_TINTS) {
        set->tint = id - SETTINGS_TINT - 1;
        return SETTINGS_TINTED;
    }
    if (id > SETTINGS_THEME && id <= SETTINGS_THEME + DV_THEMES) {
        set->theme = id - SETTINGS_THEME - 1;
        return SETTINGS_TINTED;
    }
    if (id > SETTINGS_TONGUES && id <= SETTINGS_TONGUES + TONGUES) {
        k = id - SETTINGS_TONGUES - 1;
        tongue_leave(k, !tongue_left(k));
        return SETTINGS_LEFT;
    }
    if (id == SETTINGS_TINT || id == SETTINGS_THEME) {
        set->tint_from = set->page;
    }
    if (id >= SETTINGS_PAGE) {
        set->page = id;
        return (settings_holds(id, TG_GUI_SET_MARKDOWN) && habits_twice() &&
                habits_quick() == 0) ||
                       (settings_holds(id, TG_GUI_SET_NOTIFY) &&
                        tg_gui_session_is_open() && !terms_joined_known())
                   ? SETTINGS_READ
                   : SETTINGS_DONE;
    }
    if (account_is_page(id)) {
        set->page = id;
        return SETTINGS_READ;
    }
    if (id == ACCOUNT_PROFILE || id == ACCOUNT_PHOTO) {
        return id == ACCOUNT_PHOTO ? SETTINGS_FACE : SETTINGS_PROFILE;
    }
    if (id > ACCOUNT_PRIVACY && id < SETTINGS_BEACON) {
        return account_do(set, state, id);
    }
    switch (id) {
    case SETTINGS_BEACON:
        return SETTINGS_TURN;
    case SETTINGS_STORIES:
        set->stories = !set->stories;
        return SETTINGS_TOLD;
    case TG_GUI_SET_NOTIFY:
    case TG_GUI_SET_QUIET:
    case TG_GUI_SET_CACHE:
        settings_choices(set, state, id);
        return SETTINGS_CHOOSE;
    case TG_GUI_SET_BEEP:
        state->notify_beep = !state->notify_beep;
        settings_save_notify(state);
        return state->notify_beep ? SETTINGS_LISTEN : SETTINGS_DONE;
    case TG_GUI_SET_CHIME:
        settings_path(state, id, "");
        return SETTINGS_LISTEN;
    case TG_GUI_SET_SOUND_FILE:
    case TG_GUI_SET_PLAYER:
    case TG_GUI_SET_AREXX_NEWS:
    case TG_GUI_SET_AREXX_START:
    case TG_GUI_SET_AREXX_QUIT:
    case TG_GUI_SET_AREXX_ONLINE:
    case TG_GUI_SET_AREXX_OFFLINE:
        return SETTINGS_FILE;
    case TG_GUI_SET_AREXX_PORT:
    case TG_GUI_SET_AREXX_SEND:
        settings_arexx(state, id);
        break;
    case TG_GUI_SET_DOWNLOAD:
        return SETTINGS_DRAWER;
    case TG_GUI_SET_CACHE_CLEAR:
        return room_do(set, ROOM_PAGE);
    case TG_GUI_SET_LANGUAGE:
        return SETTINGS_LANGUAGE;
    case TG_GUI_SET_UPDATES:
        state->update_check = !state->update_check;
        tg_gui_session_update_set_enabled(state->update_check);
        break;
    case TG_GUI_SET_UPDATE_AUTO:
        state->update_auto = !state->update_auto;
        tg_gui_session_update_set_auto(state->update_auto);
        break;
    case TG_GUI_SET_STICKERS:
        settings_stickers(state);
        break;
    case TG_GUI_SET_EMOTICONS:
        state->emoticon_replace = !state->emoticon_replace;
        state->emoticon_undo_at = -1;
        settings_save(state, TG_GUI_EMOTICON_FILE, state->emoticon_replace,
                      TG_STR(MSG_ST_COULD_NOT_SAVE_EMOTICON_SETTING));
        break;
    case TG_GUI_SET_PREVIEWS:
        state->list_previews = !state->list_previews;
        tg_gui_session_set_previews(state->list_previews);
        settings_save(state, TG_GUI_PREVIEWS_FILE, state->list_previews,
                      TG_STR(MSG_ST_COULD_NOT_SAVE_THE_PREVIEWS));
        return state->list_previews ? SETTINGS_RELOAD : SETTINGS_DONE;
    case TG_GUI_SET_MARKDOWN:
        state->markdown = !state->markdown;
        settings_save(state, TG_GUI_MARKDOWN_FILE, state->markdown,
                      TG_STR(MSG_ST_COULD_NOT_SAVE_THE_MARKDOWN));
        break;
    case TG_GUI_SET_TYPING:
        state->typing_send = !state->typing_send;
        settings_save(state, TG_GUI_TYPING_FILE, state->typing_send,
                      TG_STR(MSG_ST_COULD_NOT_SAVE_THE_TYPING));
        break;
    default:
        break;
    }
    return SETTINGS_DONE;
}
