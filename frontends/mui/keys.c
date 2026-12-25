/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See keys.h.
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "column.h"
#include "keys.h"
#include "tg_locale.h"

typedef struct keys_press {
    int mods;
    int key;
} keys_press;

/* As Telegram Desktop has them; `word` is the file's. */
static const struct {
    const char *word;
    keys_press press;
} keys_known[KEYS_COUNT] = {
    {"", {0, 0}},
    {"shortcuts", {0, KEYS_F + 1}},
    {"search_chat", {KEYS_CTRL, 'f'}},
    {"search", {KEYS_CTRL, 'k'}},
    {"contacts", {KEYS_CTRL, 'j'}},
    {"saved_messages", {KEYS_CTRL, '0'}},
    {"archive", {KEYS_CTRL, '9'}},
    {"next_chat", {KEYS_ALT, KEYS_DOWN}},
    {"previous_chat", {KEYS_ALT, KEYS_UP}},
    {"next_folder", {KEYS_CTRL | KEYS_SHIFT, KEYS_DOWN}},
    {"previous_folder", {KEYS_CTRL | KEYS_SHIFT, KEYS_UP}},
    {"chat_menu", {KEYS_CTRL, '\\'}},
    {"reply_older", {KEYS_CTRL, KEYS_UP}},
    {"reply_newer", {KEYS_CTRL, KEYS_DOWN}},
    {"send_file", {KEYS_CTRL, 'o'}},
    {"record_voice", {KEYS_CTRL, 'r'}},
    {"put_aside", {KEYS_CTRL, 's'}},
    {"settings", {KEYS_CTRL, ','}},
    {"lock", {KEYS_CTRL, 'l'}},
    {"iconify", {KEYS_CTRL, 'm'}},
    {"quit", {KEYS_CTRL, 'q'}},
    {"first_chat", {KEYS_CTRL | KEYS_ALT, KEYS_HOME}},
    {"last_chat", {KEYS_CTRL | KEYS_ALT, KEYS_END}},
    {"read_chat", {0, 0}},
    {"archive_chat", {0, 0}},
    {"show_scheduled", {0, 0}},
    {"message_silently", {0, 0}},
    {"message_scheduled", {0, 0}}};

/* The page has them by what they are about. */
static const unsigned char keys_order[KEYS_COUNT - 1] = {
    KEYS_HELP,        KEYS_FIND,        KEYS_FIND_ALL,   KEYS_CONTACTS,
    KEYS_SAVED,       KEYS_ARCHIVE,     KEYS_NEXT,       KEYS_PREV,
    KEYS_FIRST,       KEYS_LAST_CHAT,   KEYS_FOLDER_NEXT,
    KEYS_FOLDER_PREV, KEYS_MENU,        KEYS_READ,       KEYS_PUT,
    KEYS_OLDER,       KEYS_NEWER,       KEYS_FILE,       KEYS_VOICE,
    KEYS_QUIET,       KEYS_LATER,       KEYS_WAITING,    KEYS_ASIDE,
    KEYS_SETTINGS,    KEYS_LOCK,        KEYS_ICONIFY,    KEYS_QUIT};

static struct {
    keys_press now[KEYS_COUNT];
    char path[64];
    int waiting; /* the action whose keys are asked for */
    keys_press offered;
} keys;

static const char *const keys_special[KEYS_F] = {
    "",    "Up",   "Down", "Left",   "Right",
    "Tab", "Home", "End",  "PageUp", "PageDown"};

static void keys_write(const keys_press *press, char *out)
{
    *out = '\0';
    if (press->key == 0) {
        return;
    }
    sprintf(out, "%s%s%s", (press->mods & KEYS_CTRL) != 0 ? "Ctrl+" : "",
            (press->mods & KEYS_ALT) != 0 ? "Alt+" : "",
            (press->mods & KEYS_SHIFT) != 0 ? "Shift+" : "");
    out += strlen(out);
    if (press->key < KEYS_F) {
        strcpy(out, keys_special[press->key]);
    } else if (press->key <= KEYS_F + 10) {
        sprintf(out, "F%d", press->key - KEYS_F);
    } else {
        sprintf(out, "%c", toupper((unsigned char)press->key));
    }
}

static int keys_begins(const char **text, const char *word)
{
    const char *at = *text;

    for (; *word != '\0'; ++word, ++at) {
        if (tolower((unsigned char)*at) != tolower((unsigned char)*word)) {
            return 0;
        }
    }
    *text = at;
    return 1;
}

/* "ctrl+shift+up": 1 = it is one ("" is none). */
static int keys_read(const char *text, keys_press *press)
{
    static const char *const held[3] = {"ctrl+", "alt+", "shift+"};
    int k;

    press->mods = 0;
    press->key = 0;
    for (k = 0; k < 3; ++k) {
        if (keys_begins(&text, held[k])) {
            press->mods |= 1 << k;
        }
    }
    if (text[0] != '\0' && text[1] == '\0') {
        press->key = tolower((unsigned char)text[0]);
        return press->key > 32;
    }
    for (k = 1; k < KEYS_F; ++k) {
        const char *at = text;

        if (keys_begins(&at, keys_special[k]) && *at == '\0') {
            press->key = k;
            return 1;
        }
    }
    if (tolower((unsigned char)text[0]) == 'f' &&
        sscanf(text + 1, "%d", &k) == 1 && k >= 1 && k <= 10) {
        press->key = KEYS_F + k;
        return 1;
    }
    return press->mods == 0 && text[0] == '\0';
}

static void keys_reset(void)
{
    int k;

    for (k = 0; k < KEYS_COUNT; ++k) {
        keys.now[k] = keys_known[k].press;
    }
}

void keys_load(const char *path)
{
    char line[96];
    FILE *f = fopen(path, "r");

    sprintf(keys.path, "%.63s", path);
    keys_reset();
    while (f != 0 && fgets(line, sizeof(line), f) != 0) {
        char *at = strchr(line, '=');
        keys_press press;
        int k;

        line[strcspn(line, "\r\n")] = '\0';
        if (at == 0 || !keys_read(at + 1, &press)) {
            continue;
        }
        *at = '\0';
        for (k = 1; k < KEYS_COUNT; ++k) {
            if (strcmp(line, keys_known[k].word) == 0) {
                keys.now[k] = press;
            }
        }
    }
    if (f != 0) {
        fclose(f);
    }
}

/* Only what was changed is written. */
static int keys_save(void)
{
    char text[32];
    FILE *f;
    int bad = 0;
    int k;

    (void)mkdir("data", 0777);
    f = fopen(keys.path, "w");
    if (f == 0) {
        return 1;
    }
    for (k = 1; k < KEYS_COUNT; ++k) {
        if (keys.now[k].key != keys_known[k].press.key ||
            keys.now[k].mods != keys_known[k].press.mods) {
            keys_write(&keys.now[k], text);
            bad |= fprintf(f, "%s=%s\n", keys_known[k].word, text) < 0;
        }
    }
    return (fclose(f) != 0) | bad;
}

int keys_action(int mods, int key)
{
    int k;

    for (k = 1; key != 0 && k < KEYS_COUNT; ++k) {
        if (keys.now[k].key == key && keys.now[k].mods == mods) {
            return k;
        }
    }
    if (mods == KEYS_CTRL && key >= '1' && key <= '8') {
        return KEYS_FOLDER + key - '1';
    }
    if (key == KEYS_TAB && (mods & ~KEYS_SHIFT) == KEYS_CTRL) {
        return mods == KEYS_CTRL ? KEYS_NEXT : KEYS_PREV;
    }
    if (mods == KEYS_CTRL && (key == KEYS_PGDOWN || key == KEYS_PGUP)) {
        return key == KEYS_PGDOWN ? KEYS_NEXT : KEYS_PREV;
    }
    return KEYS_NONE;
}

/* What the text's field does with them, and what a letter types. */
static int keys_free(const keys_press *press)
{
    int typed = press->key > KEYS_F + 10;

    if (press->mods == KEYS_CTRL && typed &&
        strchr("zyxcvabiu12345678", press->key) != 0) {
        return 0;
    }
    return (press->mods & (KEYS_CTRL | KEYS_ALT)) != 0 ||
           (press->key > KEYS_F && !typed);
}

const char *keys_title(void)
{
    return TG_STR(MSG_K_SHORTCUTS);
}

static const char *keys_name(int action)
{
    switch (action) {
    case KEYS_HELP: return TG_STR(MSG_K_SHORTCUTS);
    case KEYS_FIND: return TG_STR(MSG_MENU_FINDCHAT);
    case KEYS_FIND_ALL: return TG_STR(MSG_MENU_FINDALL);
    case KEYS_CONTACTS: return TG_STR(MSG_MENU_CONTACTS);
    case KEYS_SAVED: return TG_STR(MSG_S_SAVED_MESSAGES);
    case KEYS_ARCHIVE: return TG_STR(MSG_MENU_ARCHIVE);
    case KEYS_NEXT: return TG_STR(MSG_K_NEXT_CHAT);
    case KEYS_PREV: return TG_STR(MSG_K_PREV_CHAT);
    case KEYS_FOLDER_NEXT: return TG_STR(MSG_MENU_FOLDER_NEXT);
    case KEYS_FOLDER_PREV: return TG_STR(MSG_MENU_FOLDER_PREV);
    case KEYS_MENU: return TG_STR(MSG_K_CHAT_MENU);
    case KEYS_OLDER: return TG_STR(MSG_K_REPLY_OLDER);
    case KEYS_NEWER: return TG_STR(MSG_K_REPLY_NEWER);
    case KEYS_FILE: return TG_STR(MSG_MENU_SENDFILE);
    case KEYS_VOICE: return TG_STR(MSG_K_RECORD);
    case KEYS_ASIDE: return TG_STR(MSG_K_ASIDE);
    case KEYS_SETTINGS: return TG_STR(MSG_MENU_SETTINGS);
    case KEYS_LOCK: return TG_STR(MSG_K_LOCK);
    case KEYS_FIRST: return TG_STR(MSG_M_FIRST_CHAT);
    case KEYS_LAST_CHAT: return TG_STR(MSG_M_LAST_CHAT);
    case KEYS_READ: return TG_STR(MSG_G_MARK_AS_READ);
    case KEYS_PUT: return TG_STR(MSG_M_ARCHIVE_CHAT);
    case KEYS_WAITING: return TG_STR(MSG_M_LATER);
    case KEYS_QUIET: return TG_STR(MSG_M_QUIET);
    case KEYS_LATER: return TG_STR(MSG_G_SEND_LATER);
    case KEYS_ICONIFY: return TG_STR(MSG_MENU_ICONIFY);
    default: return TG_STR(MSG_MENU_QUIT);
    }
}

void keys_tip(int action, char *out, unsigned long size)
{
    char press[32];
    unsigned long n;

    keys_write(&keys.now[action], press);
    column_plain(out, size, keys_name(action));
    n = (unsigned long)strlen(out);
    while (n > 0UL && out[n - 1UL] == '.') {
        out[--n] = '\0';
    }
    if (press[0] != '\0' && n + strlen(press) + 5UL < size) {
        sprintf(out + n, "  (%s)", press);
    }
}

void keys_rows(settings *set)
{
    dv_info_row *row;
    int i;

    settings_add(set, DV_INFO_FIELD, 0, DV_ICON_INFO, "")->text =
        TG_STR(MSG_K_INFO); /* longer than a label */
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (i = 0; i < KEYS_COUNT - 1; ++i) {
        int k = keys_order[i];

        row = settings_add(set, DV_INFO_LINE, KEYS_ROW + k, -1, keys_name(k));
        row->on = 1;
        if (keys.waiting == k) {
            column_plain(row->value, sizeof(row->value),
                         TG_STR(MSG_K_PRESS));
            strcat(row->value, "...");
        } else if (keys.now[k].key == 0) {
            column_plain(row->value, sizeof(row->value),
                         TG_STR(MSG_W_V_NONE));
        } else {
            keys_write(&keys.now[k], row->value);
        }
        if (k == KEYS_FOLDER_PREV) {
            row = settings_add(set, DV_INFO_LINE, 0, -1,
                               TG_STR(MSG_K_FOLDERS));
            strcpy(row->value, "Ctrl+1 - Ctrl+8");
        }
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    (void)settings_add(set, DV_INFO_MORE, KEYS_DEFAULTS, -1,
                       TG_STR(MSG_K_DEFAULTS));
}

static void keys_take(tg_gui_state *state)
{
    keys_press press = keys.offered;
    int action = keys.waiting;
    int k;

    keys.waiting = 0;
    if (press.key < 0 || action <= 0) {
        return;
    }
    if (press.key != 0 && !keys_free(&press)) {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_K_NOT_THESE));
        return;
    }
    for (k = 1; press.key != 0 && k < KEYS_COUNT; ++k) {
        if (k != action && keys.now[k].key == press.key &&
            keys.now[k].mods == press.mods) {
            keys.now[k].key = 0; /* they do one thing only */
            keys.now[k].mods = 0;
            sprintf(state->status, "%.40s: -", keys_name(k));
        }
    }
    keys.now[action] = press;
}

void keys_do(settings *set, tg_gui_state *state, int id)
{
    if (id == KEYS_PAGE) {
        keys.waiting = 0;
        set->page = id;
        return;
    }
    if (id == KEYS_PRESSED) {
        keys_take(state);
    } else if (id == KEYS_DEFAULTS) {
        keys.waiting = 0;
        keys_reset();
    } else {
        id -= KEYS_ROW;
        keys.waiting = keys.waiting == id ? 0 : id;
        return;
    }
    if (keys_save() != 0) {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_K_NOT_SAVED));
    }
}

int keys_waiting(void)
{
    return keys.waiting != 0;
}

void keys_offer(int mods, int key)
{
    keys.offered.mods = mods;
    keys.offered.key = key;
}

void keys_leave(void)
{
    keys.waiting = 0;
}
