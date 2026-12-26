/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The settings, as Telegram Desktop shows them: a page that leads to the
 * others, one for each group. What they are called and what they are now
 * comes from the core's table, and they are saved in the core's files. No
 * toolkit here.
 */

#ifndef SETTINGS_H
#define SETTINGS_H

#include "dv.h"

/* What a row does (dv_info_row.id): a TG_GUI_SET_... or a page. */
#define SETTINGS_BEACON 902   /* MorphOS shows the notices, or we do */
#define SETTINGS_FACES 7313 /* switches: the chats' pictures are shown, */
#define SETTINGS_PAGES 7315 /* and what a link leads to is shown */
#define SETTINGS_STORIES 903  /* the row of who has some */
#define SETTINGS_UPDATE_NOW 904 /* "Check now" */
#define SETTINGS_TINT 7210 /* a page: + 1 + the colour of dv_tint */
#define SETTINGS_THEME 7220 /* a page: + 1 + a theme of dv.h */
#define SETTINGS_TONGUES 7225 /* a page: + 1 + a language of tongue.h */
#define SETTINGS_PAGE 1000 /* + the heading's line in the core's table */

/* From 3000 on: folders.h; from 4000: manage.h; from
   5000: rules.h; from 6000: told.h;
   from 6600: sharing.h; from 7310: notices.h, loads.h, and
   on the first page 7330: proxies.h; from 7400: saves.h;
   from 7500: habits.h; from 7600: terms.h; from 7700: self.h;
   from 7850: packs.h, from 7880: walls.h, which the window asks before
   settings_do; from 7930: business.h; from 7950: secret.h; from
   7960: room.h */

/* What is left to the window after settings_do. */
#define SETTINGS_DONE 0
/* A text of the catalogs into an array, cut to it. */
#define SETTINGS_PUT(out, text) \
    tg_locale_format(out, sizeof(out), "%s", text)

#define SETTINGS_CHOOSE 1   /* one of choice[] */
#define SETTINGS_FILE 2     /* a file, for settings_path */
#define SETTINGS_DRAWER 3   /* the download drawer */
#define SETTINGS_CLEAR 4    /* the photos kept on the disk, after asking */
#define SETTINGS_LANGUAGE 5 /* the translation, from the channel */
#define SETTINGS_LISTEN 6   /* the sound was changed: it is played */
#define SETTINGS_RELOAD 7   /* the chat list has more to show: read again */
#define SETTINGS_ASK 9      /* ask[] first, then account_choose(-1) */
#define SETTINGS_READ 10    /* a page of account.h, to be read */
#define SETTINGS_PROFILE 11 /* the names and the bio, in a form */
#define SETTINGS_FACE 12    /* the account's picture, from a file */
#define SETTINGS_CODE 13    /* the passcode, in a form */
#define SETTINGS_TURN 15    /* SETTINGS_BEACON */
#define SETTINGS_SECRET 14  /* the two-step password, the same */
#define SETTINGS_TINTED 16  /* other colours: .theme, .tint */
#define SETTINGS_SHOWN 18   /* .faces, .pages or what loads.h has */
#define SETTINGS_LEFT 17    /* the languages not to be translated */
#define SETTINGS_LOOK 22    /* for a newer version, at once */

#define SETTINGS_TOLD 19    /* SETTINGS_STORIES: .stories */

#define SETTINGS_COPY 20    /* the text of trail.h, for the clipboard */

#define SETTINGS_QUICK 21   /* one of all the reactions: habits_quick_set */

#define SETTINGS_PAYMENT 30 /* what is kept for payments, in a form */
#define SETTINGS_DEVICE 31  /* the name of this device, the same */
#define SETTINGS_MAIL 32    /* where the sign-in codes go, the same */

#define SETTINGS_CHOICES 11
typedef struct settings {
    int page; /* 0 = the first one, else a heading's line */
    int id;   /* what choice[] is for */
    char choice[SETTINGS_CHOICES][48];
    int choices;
    int now;
    int beacon;       /* 0 = the system has none, 1 = off, 2 = on */
    char used[16];    /* what the pictures on the disk take, "" = not known */
    int stories;      /* the row of who has some is shown */
    int theme;        /* the colours of the window */
    int tint;         /* what is blue in them */
    int faces;        /* SETTINGS_FACES, SETTINGS_PAGES */
    int pages;
    int tint_from;    /* the page the page of either was opened from */
    char label[DV_INFO_ROWS][64]; /* the rows' words */
    char ask[320];
    char answers[64];
    dv_info info;
} settings;

/* The rows for what is set now; `me`: whose account it is. */
/* The page `page` of the settings has the line `line` (TG_GUI_SET_*). */
int settings_holds(int page, int line);
/* What Telegram keeps for one of them, asked; 0, -1 no answer. */
int settings_read(int page);
void settings_rows(settings *set, const tg_gui_state *state,
                   const dv_menu *me);
const char *settings_title(const settings *set);
/* One more row, its words copied. */
dv_info_row *settings_add(settings *set, int kind, int id, int icon,
                          const char *text);
/* A row was pressed. state->status says what went wrong, or nothing. */
int settings_do(settings *set, tg_gui_state *state, int id);
/* Choice k of set->id. */
void settings_choose(settings *set, tg_gui_state *state, int k);
/* Where the path of the ARexx script a line chooses is, 0 for no such line. */
char *settings_script(tg_gui_state *state, int id);
/* A file for a line that has one: a sound, the player, a script; "" = none. */
void settings_path(tg_gui_state *state, int id, const char *path);

#endif
