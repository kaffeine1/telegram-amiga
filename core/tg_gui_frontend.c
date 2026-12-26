/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What every front end shares: see tg_gui_frontend.h.
 */

#include "tg_gui_frontend.h"

#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_mtproto_probe.h"
#include "tg_notify.h"
#include "tg_version.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

void tg_gui_frontend_load_prefs(tg_gui_state *state)
{
    if (state == 0) {
        return;
    }
    state->notify_override_path = TG_GUI_NOTIFY_OVERRIDE_FILE;
    tg_gui_emoji_preferences_load("data/telegram-emoji.txt",
                                  &state->emoji_enabled, &state->emoji_explicit);
    {
        int emoticons_explicit = 0;

        state->emoticon_replace = 1;
        tg_gui_emoji_preferences_load(TG_GUI_EMOTICON_FILE,
                                      &state->emoticon_replace,
                                      &emoticons_explicit);
        state->emoticon_undo_at = -1;
    }
    {
        int markdown_explicit = 0;

        state->markdown = 1;
        tg_gui_emoji_preferences_load(TG_GUI_MARKDOWN_FILE, &state->markdown,
                                      &markdown_explicit);
    }
    {
        /* "is typing..." for the others is a small request every few
           seconds of writing: on by default where that costs nothing, off
           on a 68k, where each one holds the keyboard for a moment. */
        int typing_explicit = 0;

#if defined(__m68k__)
        state->typing_send = 0;
#else
        state->typing_send = 1;
#endif
        tg_gui_emoji_preferences_load(TG_GUI_TYPING_FILE, &state->typing_send,
                                      &typing_explicit);
#if defined(__m68k__)
        if (!typing_explicit) {
            state->typing_send = 0; /* the loader's own default is on */
        }
#endif
    }
    {
        int cyr_explicit = 0;

        state->cyr_keys = 0;
        tg_gui_emoji_preferences_load(TG_GUI_CYR_KEYS_FILE, &state->cyr_keys,
                                      &cyr_explicit);
        if (!cyr_explicit) {
            state->cyr_keys = 0; /* the loader's own default is on */
        }
    }
    {
        int previews_explicit = 0;

        state->list_previews = 1;
        tg_gui_emoji_preferences_load(TG_GUI_PREVIEWS_FILE,
                                      &state->list_previews,
                                      &previews_explicit);
        tg_gui_session_set_previews(state->list_previews);
    }
    /* Sticker pictures: the choice saved, when there is one. The
       machine's own default (off below the 68040) and the look for a WEBP
       datatype wait for the window, with the other adaptive defaults. */
    state->stickers = 1;
    tg_gui_emoji_preferences_load(TG_GUI_STICKERS_FILE, &state->stickers,
                                  &state->stickers_explicit);
    state->stickers_default_resolved = 0;
    state->sticker_can = 0;
    tg_mtproto_set_sticker_stills(0);
    state->emoji_default_resolved = 0;
    tg_gui_avatar_preferences_load("data/telegram-avatars.txt",
                                   &state->avatars_enabled,
                                   &state->avatars_explicit);
    state->avatars_default_resolved = 0;
    tg_gui_notify_preferences_load(TG_NOTIFY_FILE,
                                   &state->notify_mode, &state->notify_beep,
                                   &state->notify_explicit, state->notify_sound,
                                   sizeof(state->notify_sound),
                                   &state->notify_quiet);
    state->notify_default_resolved = 0;
    tg_gui_player_load(TG_GUI_PLAYER_FILE, state->video_player,
                       sizeof(state->video_player));
    tg_gui_player_load(TG_GUI_AREXX_NEWS_FILE, state->arexx_news,
                       sizeof(state->arexx_news));
    {
        int event;

        for (event = 0; event < TG_GUI_AREXX_EVENTS; ++event) {
            tg_gui_player_load(tg_gui_arexx_event_file(event),
                               state->arexx_event[event],
                               sizeof(state->arexx_event[event]));
        }
    }
    if (state->photo_cache_limit_mb != TG_GUI_PHOTO_CACHE_UNLIMITED_MB &&
#if defined(TG_GUI_DEVICES_APART)
        state->photo_cache_limit_mb != 25UL &&
        state->photo_cache_limit_mb != 100UL &&
        state->photo_cache_limit_mb != 250UL &&
        state->photo_cache_limit_mb != 500UL &&
#endif
        state->photo_cache_limit_mb != 10UL &&
        state->photo_cache_limit_mb != 50UL &&
        state->photo_cache_limit_mb != 200UL) {
        state->photo_cache_limit_mb = TG_GUI_PHOTO_CACHE_DEFAULT_MB;
    }
    tg_gui_arexx_preferences_load(TG_GUI_AREXX_FILE, &state->arexx_port,
                                  &state->arexx_send);
    state->update_can = tg_gui_session_update_possible();
    state->update_check = tg_gui_session_update_enabled();
    state->update_auto = tg_gui_session_update_auto();
}

#if !defined(TG_NO_GUI)

static void tg_gui_frontend_copy(char *dest, unsigned long size,
                                 const char *src)
{
    unsigned long i;

    for (i = 0UL; i + 1UL < size && src[i] != '\0'; ++i) {
        dest[i] = src[i];
    }
    dest[i] = '\0';
}

/* Push a just-sent line into the composer recall ring (UP/DOWN). Skips empty and
   consecutive duplicates, shifts the ring when full, resets the recall cursor.
   Mirrors the TUI's tg_chat_history_add. A text longer than a slot is left
   out rather than kept cut short, where ENTER would send it as if whole:
   the slots held 255 characters until 0.5, though they had room for a
   message. */
static void tg_gui_history_add(tg_gui_state *state, const char *text)
{
    int i;

    state->history_pos = -1;
    if (text == 0 || text[0] == '\0' ||
        strlen(text) >= sizeof(state->history[0])) {
        return;
    }
    if (state->history_count > 0 &&
        strcmp(state->history[state->history_count - 1], text) == 0) {
        return;
    }
    if (state->history_count >= TG_GUI_HISTORY_MAX) {
        for (i = 1; i < TG_GUI_HISTORY_MAX; ++i) {
            tg_gui_frontend_copy(state->history[i - 1],
                               sizeof(state->history[0]),
                               state->history[i]);
        }
        state->history_count = TG_GUI_HISTORY_MAX - 1;
    }
    tg_gui_frontend_copy(state->history[state->history_count],
                       sizeof(state->history[0]), text);
    ++state->history_count;
}

/* Sends what the composer holds: one message, or several when the text is
   longer than one message holds (a long paste, issue #14), each part cut
   where a line or a word ends, as the desktop client does. The parts go one
   after another, the reply with the first, a name picked from the "@" list
   with whichever part holds it. At the first part that does not go, the
   parts still to go stay in the composer and the status line says why.
   0 = all sent; otherwise tg_gui_session_send's answer. */
int tg_gui_frontend_send_input(tg_gui_state *state)
{
    static char part[TG_GUI_MSG_TEXT_MAX];
    unsigned long total = (unsigned long)strlen(state->input);
    unsigned long parts =
        tg_gui_message_parts(state->input, sizeof(part) - 1UL);
    unsigned long at = 0UL;
    unsigned long done = 0UL;

    /* the quote of a reply, its part of the message (the first part) */
    tg_gui_session_send_quote(tg_gui_reply_quote_for_send(state));
    if (total < sizeof(part)) {
        /* one message, sent as it always was */
        int sent = tg_gui_session_send(state->input, state->reply_to_id,
                                       stdout);

        tg_gui_session_send_quote(0);

        if (sent != 0) {
            char line[80];

            tg_gui_send_failure_line(sent, tg_gui_session_send_refusal(),
                                     line, sizeof(line));
            tg_gui_frontend_copy(state->status, sizeof(state->status), line);
            return sent;
        }
        state->reply_to_id = 0UL;
        state->reply_sender[0] = '\0';
        state->reply_snippet[0] = '\0';
        tg_gui_history_add(state, state->input);
        return 0;
    }
    while (at < total) {
        unsigned long next;
        unsigned long len = tg_gui_message_part(
            state->input + at, total - at, sizeof(part) - 1UL, &next);
        int sent;

        if (tg_gui_message_part_blank(state->input + at, len)) {
            at += next;
            continue;
        }
        memcpy(part, state->input + at, len);
        part[len] = '\0';
        tg_gui_session_send_more(done + 1UL < parts);
        sent = tg_gui_session_send(part,
                                   done == 0UL ? state->reply_to_id : 0UL,
                                   stdout);
        tg_gui_session_send_quote(0);
        if (sent != 0) {
            char line[80];

            tg_gui_session_send_more(0);
            if (done > 0UL) {
                /* what went is in the chat; the rest waits here */
                memmove(state->input, state->input + at, total - at + 1UL);
                state->input_caret = (int)strlen(state->input);
                state->in_sel_active = 0;
            }
            tg_gui_send_failure_line(sent, tg_gui_session_send_refusal(),
                                     line, sizeof(line));
            tg_gui_frontend_copy(state->status, sizeof(state->status), line);
            return sent;
        }
        if (done == 0UL) {
            /* the reply went with the first part */
            state->reply_to_id = 0UL;
            state->reply_sender[0] = '\0';
            state->reply_snippet[0] = '\0';
        }
        ++done;
        at += next;
    }
    tg_gui_session_send_more(0);
    tg_gui_history_add(state, state->input);
    return 0;
}

/* ---- The login ---- */

/* Brings the window live after a successful login: opens the session over the
   freshly-written auth.bin (activate flips state->mode to chat + opens the first
   chat). If the re-open fails, the login itself still succeeded (auth.bin is
   written), so drop to chat mode offline rather than trapping the user back in
   the login screen -- where login.active is now cleared and every retry would
   just error. A relaunch will connect. */
static void tg_gui_login_finish(tg_gui_state *state)
{
    if (tg_gui_session_login_activate(state, stdout) == 0) {
        return;
    }
    state->mode = TG_GUI_MODE_CHAT;
    state->composing = 0;
    state->input_masked = 0;
    state->input[0] = '\0';
    tg_gui_frontend_copy(state->title, sizeof(state->title), TG_APP_TITLE);
    state->open_chat_valid = 0;
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_LOGGED_IN_RELAUNCH_TO_CONNECT));
}

/* The login code prompt, with Telegram's own answer about where it sent the
   code (inside the app, SMS, a call) and how many digits it has when the
   server said so. */
static void tg_gui_login_code_prompt(tg_gui_state *state)
{
    const char *hint = tg_mtproto_sent_code_hint();
    unsigned long digits = tg_mtproto_sent_code_length();
    char line[TG_GUI_STATUS_LINE(TG_GUI_NAME_MAX + 16)];

    /* The status line is short: keep the hint inside it and only add the
       digit count when there is room for it. */
    if (digits > 0UL && digits < 100UL) {
        /* 35, not 34: "Code sent in Telegram on your phone" is 35 characters
           and the old limit showed it as "...your phon (5 digits)". With two
           digits at most the line is 47 characters, inside the status. */
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_35S_LU_DIGITS), hint, digits);
    } else {
        sprintf(line, "%.46s", hint);
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
}

/* A login step failed: what happened over the field, in words, and what to
   do under it. fallback stands in when the step left no reason. */
static void tg_gui_login_failed(tg_gui_state *state, const char *fallback)
{
    const char *e = tg_gui_session_login_last_error();
    const char *h = tg_gui_session_login_last_hint();

    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         (e != 0 && e[0] != '\0') ? e : fallback);
    tg_gui_frontend_copy(state->status_hint, sizeof(state->status_hint),
                         h != 0 ? h : "");
}

/* Telegram's terms in a requester: lines broken at the last space before
   `width` letters, so a long paragraph does not make it wider than the
   screen. */
static void tg_gui_login_wrap(char *text, unsigned long width)
{
    unsigned long col = 0UL;
    char *space = 0;
    char *p;

    for (p = text; *p != '\0'; ++p) {
        if (*p == '\n') {
            col = 0UL;
            space = 0;
            continue;
        }
        if (*p == ' ') {
            space = p;
        }
        if (++col > width && space != 0) {
            *space = '\n';
            col = (unsigned long)(p - space);
            space = 0;
        }
    }
}

/* The code was right and no account stands behind the number: Telegram's
   terms, and the choice of making one here. Accept turns to the name; Cancel
   goes back to the number. */
static void tg_gui_login_offer_account(tg_gui_state *state,
                                       tg_gui_frontend_ui *ui)
{
    static char terms[TG_MTPROTO_TERMS_TEXT_MAX];
    static char text[TG_MTPROTO_TERMS_TEXT_MAX + 512];
    const char *buttons;
    const char *t = tg_gui_session_login_terms();
    long age = tg_gui_session_login_terms_min_age();

    if (t[0] != '\0') {
        tg_gui_driver_text_from_utf8(terms, sizeof(terms), t);
        tg_gui_login_wrap(terms, 64UL);
        tg_locale_format(text, sizeof(text), TG_STR(MSG_RQ_NO_ACCOUNT_TERMS),
                         terms);
        if (age > 0L) {
            unsigned long n = (unsigned long)strlen(text);

            if (n + 2UL < sizeof(text)) {
                strcpy(text + n, "\n\n");
                tg_locale_format(text + n + 2UL, sizeof(text) - n - 2UL,
                                 TG_STR(MSG_G_MIN_AGE_LU),
                                 (unsigned long)age);
            }
        }
        buttons = TG_STR(MSG_RQ_ACCEPT_CANCEL);
    } else {
        tg_gui_frontend_copy(text, sizeof(text),
                             TG_STR(MSG_RQ_NO_ACCOUNT_CREATE));
        buttons = TG_STR(MSG_RQ_CREATE_CANCEL);
    }
    state->input[0] = '\0';
    state->status_hint[0] = '\0';
    if (ui->ask(ui, TG_STR(MSG_RQ_NEW_ACCOUNT), text, buttons)) {
        tg_gui_log("login: new account, names next");
        state->mode = TG_GUI_MODE_LOGIN_NAME;
        state->login_first_name[0] = '\0';
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_NEW_ACCOUNT_FIRST));
        tg_gui_frontend_copy(state->status_hint, sizeof(state->status_hint),
                             TG_STR(MSG_G_NEW_ACCOUNT_NOTE));
    } else {
        tg_gui_log("login: no account made");
        state->mode = TG_GUI_MODE_LOGIN_PHONE;
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_LG_NO_ACCOUNT));
        tg_gui_frontend_copy(state->status_hint, sizeof(state->status_hint),
                             TG_STR(MSG_G_ACCOUNT_NOTE));
        tg_gui_frontend_copy(state->input, sizeof(state->input),
                             tg_gui_session_login_phone());
    }
}

/* The password screen's own line under the field: how to get a code
   when the password is forgotten. A failure's hint keeps the line. */
static void tg_gui_login_2fa_hint(tg_gui_state *state)
{
    if (state->status_hint[0] == '\0') {
        tg_gui_frontend_copy(state->status_hint, sizeof(state->status_hint),
                             TG_STR(MSG_G_FORGOT_IT_TAB_MAILS_A));
    }
}

/* TAB on the password screen: Telegram mails a code to the recovery email
   and the field takes that code; TAB again goes back to the password. */
void tg_gui_frontend_login_recovery(tg_gui_state *state, tg_gui_frontend_ui *ui)
{
    char pattern[64];
    char line[TG_GUI_STATUS_LINE(TG_GUI_NAME_MAX)];
    int rc;

    memset(state->input, 0, sizeof(state->input));
    state->status_hint[0] = '\0';
    if (state->login_recovery) {
        state->login_recovery = 0;
        state->input_masked = 1;
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_2FA_PASSWORD_ENTER_IF_YOU));
        tg_gui_login_2fa_hint(state);
        ui->show(ui, state);
        return;
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_ASKING_FOR_A_RECOVERY_CODE));
    state->cursor_on = 0;
    ui->show(ui, state);
    rc = tg_gui_session_login_recovery_request(pattern, sizeof(pattern),
                                               stdout);
    if (rc == TG_GUI_LOGIN_OK) {
        state->login_recovery = 1;
        state->input_masked = 0;
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_CODE_SENT_TO_S),
                         pattern);
        tg_gui_frontend_copy(state->status, sizeof(state->status), line);
        tg_gui_frontend_copy(state->status_hint, sizeof(state->status_hint),
                             TG_STR(MSG_G_THE_PASSWORD_GOES_TAB_BACK));
    } else if (rc == TG_GUI_LOGIN_NO_RECOVERY) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_NO_RECOVERY_EMAIL));
        tg_gui_frontend_copy(state->status_hint, sizeof(state->status_hint),
                             TG_STR(MSG_G_ONLY_TELEGRAM_S_APPS_RESET));
    } else {
        tg_gui_login_failed(state, TG_STR(MSG_W_NO_ANSWER_FROM_TELEGRAM));
    }
    state->cursor_on = 1;
    ui->show(ui, state);
}

/* The code expired, and retyping it cannot help: back to the number, already
   in the field, so ENTER asks Telegram for a new code. */
static void tg_gui_login_code_expired(tg_gui_state *state)
{
    state->mode = TG_GUI_MODE_LOGIN_PHONE;
    tg_gui_login_failed(state, TG_STR(MSG_W_THAT_CODE_HAS_EXPIRED));
    tg_gui_frontend_copy(state->input, sizeof(state->input),
                         tg_gui_session_login_phone());
}

/* The QR screen asks Telegram every few seconds whether the phone has
   scanned the code: the same token comes back until it expires, then a new
   one, which is drawn at once. The first ask makes the key, the slow part
   on a 68k, under a line that says so. */
static time_t tg_gui_login_qr_next;

void tg_gui_frontend_login_qr_poll(tg_gui_state *state, tg_gui_frontend_ui *ui)
{
    time_t now = time(0);
    const char *link;
    int first;
    int rc;

    if (now == (time_t)-1 || now < tg_gui_login_qr_next) {
        return;
    }
    first = tg_gui_session_login_qr_link()[0] == '\0';
    if (first) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_GETTING_A_CODE_FROM_TELEGRAM));
        state->status_hint[0] = '\0';
        ui->show(ui, state);
    }
    rc = tg_gui_session_login_qr_step(stdout);
    now = time(0);
    tg_gui_login_qr_next = now + (rc == TG_GUI_LOGIN_QR_WAIT ? 5 : 10);
    if (rc == TG_GUI_LOGIN_QR_WAIT) {
        link = tg_gui_session_login_qr_link();
        if (first || strcmp(link, state->login_qr) != 0) {
            tg_gui_frontend_copy(state->login_qr, sizeof(state->login_qr),
                                 link);
            state->status_hint[0] = '\0';
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_QR_SCAN));
            ui->show(ui, state);
        }
    } else if (rc == TG_GUI_LOGIN_OK) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_SIGNED_IN_OPENING_YOUR_CHATS));
        ui->show(ui, state);
        tg_gui_login_finish(state);
        ui->show(ui, state);
    } else if (rc == TG_GUI_LOGIN_NEED_2FA) {
        state->mode = TG_GUI_MODE_LOGIN_2FA;
        state->input[0] = '\0';
        state->input_masked = 1;
        state->login_recovery = 0;
        state->status_hint[0] = '\0';
        tg_gui_login_2fa_hint(state);
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_SCANNED_NOW_YOUR_CLOUD_PASSWORD));
        state->cursor_on = 1;
        ui->show(ui, state);
    } else {
        /* The code stays (or the screen keeps waiting for one) and the
           next ask comes in a few seconds. */
        tg_gui_login_failed(state, TG_STR(MSG_W_NO_ANSWER_FROM_TELEGRAM));
        ui->show(ui, state);
    }
}

void tg_gui_frontend_login_by_phone(tg_gui_state *state, tg_gui_frontend_ui *ui)
{
    state->mode = TG_GUI_MODE_LOGIN_PHONE;
    state->input[0] = '\0';
    state->status_hint[0] = '\0';
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_ENTER_YOUR_PHONE_NUMBER));
    state->cursor_on = 1;
    ui->show(ui, state);
}

/* The in-app code never came: ask Telegram for its next route
   (auth.resendCode), the "send it by SMS" the official apps offer after a
   wait. */
void tg_gui_frontend_login_resend(tg_gui_state *state, tg_gui_frontend_ui *ui)
{
    const char *route = tg_mtproto_sent_code_next_route();
    unsigned long wait = tg_mtproto_sent_code_resend_wait();
    char line[TG_GUI_STATUS_LINE(TG_GUI_NAME_MAX)];

    state->status_hint[0] = '\0';
    if (route == 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_TELEGRAM_OFFERS_NO_OTHER_WAY));
        tg_gui_frontend_copy(state->status_hint,
                             sizeof(state->status_hint),
                             TG_STR(MSG_ST_LOOK_FOR_THE_CODE_IN));
    } else if (wait > 0UL) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_WAIT_LU_S_THEN_PRESS),
                wait > 9999UL ? 9999UL : wait);
        tg_gui_frontend_copy(state->status, sizeof(state->status), line);
    } else {
        int rc;

        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_ASKING_TELEGRAM_TO_RESEND));
        state->cursor_on = 0;
        ui->show(ui, state);
        rc = tg_gui_session_login_resend_code(stdout);
        state->input[0] = '\0';
        if (rc == TG_GUI_LOGIN_OK) {
            tg_gui_login_code_prompt(state); /* the new route */
        } else if (rc == TG_GUI_LOGIN_CODE_EXPIRED) {
            tg_gui_login_code_expired(state);
        } else {
            tg_gui_login_failed(state, TG_STR(MSG_W_RESEND_FAILED_TRY_AGAIN));
        }
    }
    state->cursor_on = 1;
    ui->show(ui, state);
}

void tg_gui_frontend_login_submit(tg_gui_state *state, tg_gui_frontend_ui *ui)
{
    /* Never submit an EMPTY phone/code field. sendCode/signIn block for several
       seconds, during which a held/auto-repeating RETURN queues a second submit;
       once the step has advanced to the code, that stray RETURN fired signIn with
       an empty code -> a cryptic "query-build-failed" before the user could type
       it (the code had already arrived on the phone). Re-prompt instead.
       LOGIN_2FA is DELIBERATELY excluded: an empty submit there is the legitimate
       way to finish login on an account with no 2FA password -- check_password
       asks the server (account.getPassword) and the "no password required"
       shortcut completes the login. Blocking it traps such users in a re-prompt
       loop if they ever land on the 2FA screen. A real 2FA account just gets a
       harmless "password-invalid" and re-prompts. */
    if ((state->mode == TG_GUI_MODE_LOGIN_PHONE ||
         state->mode == TG_GUI_MODE_LOGIN_CODE ||
         state->mode == TG_GUI_MODE_LOGIN_NAME) &&
        state->input[0] == '\0') {
        if (state->mode == TG_GUI_MODE_LOGIN_NAME) {
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_ST_TYPE_FIRST_NAME));
        } else if (state->mode == TG_GUI_MODE_LOGIN_PHONE) {
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_ST_ENTER_YOUR_PHONE_COUNTRY_CODE));
        } else {
            tg_gui_login_code_prompt(state);
        }
        state->cursor_on = 1;
        ui->show(ui, state);
        return;
    }

    if (state->mode == TG_GUI_MODE_LOGIN_NAME) {
        /* the first name is kept, the field turns to the last name */
        tg_gui_frontend_copy(state->login_first_name,
                             sizeof(state->login_first_name), state->input);
        state->input[0] = '\0';
        state->mode = TG_GUI_MODE_LOGIN_SURNAME;
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_NEW_ACCOUNT_LAST));
        tg_gui_frontend_copy(state->status_hint, sizeof(state->status_hint),
                             TG_STR(MSG_G_NEW_ACCOUNT_NOTE));
        state->cursor_on = 1;
        ui->show(ui, state);
        return;
    }

    /* RETURN: submit the current field. Show progress first -- the DH/RPC round
       trip blocks the window for several seconds on a slow link. */
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_CONNECTING_TO_TELEGRAM));
    state->status_hint[0] = '\0';
    state->cursor_on = 0;
    ui->show(ui, state);

    if (state->mode == TG_GUI_MODE_LOGIN_PHONE) {
        int rc;

        rc = tg_gui_session_login_send_code(state->input, stdout);
        state->input[0] = '\0';
        if (rc == TG_GUI_LOGIN_OK) {
            state->mode = TG_GUI_MODE_LOGIN_CODE;
            /* Say WHERE the code went. Telegram sends it inside the app when
               another device is signed in, and someone waiting for an SMS
               concludes this client is broken (field question). */
            tg_gui_login_code_prompt(state);
        } else if (rc == TG_GUI_LOGIN_SIGNED_IN) {
            /* An earlier login on this computer left a future auth token,
               and Telegram took it instead of a code. */
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_ST_NO_CODE_NEEDED_OPENING_YOUR));
            ui->show(ui, state);
            tg_gui_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_NEED_2FA) {
            state->mode = TG_GUI_MODE_LOGIN_2FA;
            state->input_masked = 1;
            state->login_recovery = 0;
            tg_gui_login_2fa_hint(state);
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_ST_NO_CODE_NEEDED_YOUR_CLOUD));
        } else {
            tg_gui_login_failed(state, TG_STR(MSG_W_THAT_NUMBER_WAS_NOT_ACCEPTED));
        }
    } else if (state->mode == TG_GUI_MODE_LOGIN_CODE) {
        int rc;

        rc = tg_gui_session_login_sign_in(state->input, stdout);
        state->input[0] = '\0';
        if (rc == TG_GUI_LOGIN_OK) {
            tg_gui_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_NEED_2FA) {
            state->mode = TG_GUI_MODE_LOGIN_2FA;
            state->input_masked = 1;
            state->login_recovery = 0;
            tg_gui_login_2fa_hint(state);
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_ST_2FA_PASSWORD_ENTER_IF_YOU));
        } else if (rc == TG_GUI_LOGIN_SIGN_UP) {
            tg_gui_login_offer_account(state, ui);
        } else if (rc == TG_GUI_LOGIN_CODE_EXPIRED) {
            tg_gui_login_code_expired(state);
        } else if (rc == TG_GUI_LOGIN_BAD_CODE) {
            tg_gui_login_failed(state, TG_STR(MSG_W_WRONG_CODE_TRY_AGAIN));
            state->mode = TG_GUI_MODE_LOGIN_CODE;
        } else {
            tg_gui_login_failed(state, TG_STR(MSG_W_ERROR_TRY_THE_CODE_AGAIN));
        }
    } else if (state->mode == TG_GUI_MODE_LOGIN_SURNAME) {
        static char last[160]; /* Telegram keeps 64 letters */
        int rc;

        tg_gui_frontend_copy(last, sizeof(last), state->input);
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_CREATING_ACCOUNT));
        ui->show(ui, state);
        rc = tg_gui_session_login_sign_up(state->login_first_name, last,
                                          stdout);
        state->input[0] = '\0';
        if (rc == TG_GUI_LOGIN_OK) {
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_ST_ACCOUNT_CREATED));
            state->status_hint[0] = '\0';
            ui->show(ui, state);
            tg_gui_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_BAD_NAME) {
            /* back to the first name, as typed, to change either */
            tg_gui_login_failed(state, TG_STR(MSG_ST_LG_NAME_REFUSED));
            state->mode = TG_GUI_MODE_LOGIN_NAME;
            tg_gui_frontend_copy(state->input, sizeof(state->input),
                                 state->login_first_name);
        } else if (rc == TG_GUI_LOGIN_CODE_EXPIRED ||
                   rc == TG_GUI_LOGIN_BAD_CODE) {
            tg_gui_login_code_expired(state);
        } else {
            /* the last name stays in the field: ENTER tries again */
            tg_gui_login_failed(state, TG_STR(MSG_W_NO_ANSWER_FROM_TELEGRAM));
            tg_gui_frontend_copy(state->input, sizeof(state->input), last);
        }
    } else if (state->login_recovery) {
        /* the code from the recovery email */
        int rc;

        rc = tg_gui_session_login_recover(state->input, stdout);
        memset(state->input, 0, sizeof(state->input));
        if (rc == TG_GUI_LOGIN_OK) {
            state->login_recovery = 0;
            state->input_masked = 0;
            (void)ui->ask(ui, TG_STR(MSG_RQ_CLOUD_PASSWORD),
                          TG_STR(MSG_W_SIGNED_IN_THE_CLOUD_PASSWORD),
                          TG_STR(MSG_RQ_OK));
            tg_gui_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_BAD_CODE) {
            tg_gui_login_failed(state, TG_STR(MSG_W_WRONG_OR_EXPIRED_CODE));
        } else {
            tg_gui_login_failed(state, TG_STR(MSG_W_ERROR_TRY_THE_CODE_AGAIN));
        }
    } else { /* TG_GUI_MODE_LOGIN_2FA */
        int rc;

        rc = tg_gui_session_login_check_password(state->input, stdout);
        memset(state->input, 0, sizeof(state->input)); /* wipe the password */
        if (rc == TG_GUI_LOGIN_OK) {
            state->input_masked = 0;
            tg_gui_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_BAD_PASSWORD) {
            tg_gui_login_failed(state, TG_STR(MSG_W_WRONG_PASSWORD_TRY_AGAIN));
            tg_gui_login_2fa_hint(state);
        } else {
            tg_gui_login_failed(state,
                                TG_STR(MSG_W_ERROR_TRY_THE_PASSWORD_AGAIN));
        }
    }
    state->cursor_on = 1;
    ui->show(ui, state);
}

#endif

/* Every window open starts fresh: no keyboard focus in the composer, no
   arrow-key focus, the transcript at its newest message. A window reopened
   after a Workbench reset or an AppIcon used to paint its first frame from the
   state of the window that closed and only then reset it: the composer still
   looked focused, the status line still said ENTER sends, and the Q and ESC
   typed into it quit the program. The sidebar showed one scroll position and
   took clicks for another. So this runs before the first paint. A draft in
   the composer stays; ENTER picks it up again. */
void tg_gui_frontend_fresh_state(tg_gui_state *state)
{
    if (state->composing) {
        state->composing = 0;
        state->in_sel_active = 0;
        state->mention_active = 0;
        state->mention_count = 0;
        tg_gui_emoji_close(state);
        if (state->mode == TG_GUI_MODE_CHAT) {
            tg_locale_format(state->status, sizeof(state->status), "%s",
                             TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
        }
    }
    state->nav_chat = -1;   /* no arrow-key focus yet (0 would tint row 0) */
    state->in_filter = 0;
    state->forward_pick_active = 0;
    state->forward_message_id = 0UL;
    state->forward_source_index = 0UL;
    state->history_count = 0;
    state->history_pos = -1;
    state->history_draft[0] = '\0';
    state->chat_scroll = 0;
    state->chat_scroll_to_sel = 1; /* the open chat stays in view */
    state->transcript_scroll = 0;
    state->sb_drag = 0;
    state->drag_src = -1; /* no row-reorder drag armed */
    state->drag_active = 0;
    /* A login screen shows its caret from the first frame. */
    state->cursor_on = (state->mode != TG_GUI_MODE_CHAT) ? 1 : 0;
}

/* ---- The menu of a message ---- */

int tg_gui_frontend_message_menu(tg_gui_state *state, int mi)
{
    const tg_gui_message *m;

    if (state == 0 || mi < 0 || mi >= state->message_count ||
        state->messages[mi].is_system || state->messages[mi].id == 0UL) {
        return 0;
    }
    m = &state->messages[mi];
    state->ctx_visible = 1;
    state->ctx_react = 0;
    state->ctx_poll = 0;
    state->ctx_attach = 0;
    state->ctx_chat = 0;
    state->ctx_topic = 0UL;
    state->ctx_hover = -1;
    state->ctx_msg = mi;
    state->ctx_msg_id = m->id;
    /* "Message <name>", where there is someone. */
    tg_gui_context_sender_label(state);
    state->ctx_msg_pinned = tg_gui_session_message_pinned(m->id);
    /* A file that a download from here saved, and that is still there: Open
       and Show in drawer take Download's place. */
    state->ctx_file_saved =
        m->has_document && tg_gui_session_saved_path(m->id, 0, 0UL);
    /* A poll: Vote... while it is open and not voted, Take back vote once
       it is (a quiz answer stays). */
    state->ctx_poll_open = 0;
    state->ctx_poll_voted = 0;
    state->ctx_poll_live = 0;
    state->ctx_poll_names = 0;
    if (m->poll_id_hi != 0UL || m->poll_id_lo != 0UL) {
        int closed = 0;
        int voted = 0;
        int quiz = 0;
        int names = 0;

        if (tg_gui_session_poll_state(m->poll_id_hi, m->poll_id_lo, &closed,
                                      &voted, 0, &quiz, &names)) {
            /* who voted is told to who can see the results */
            state->ctx_poll_names =
                names && (voted || closed || m->is_own ||
                          tg_gui_open_chat_is_self(state));
            state->ctx_poll_open = !closed && !voted;
            state->ctx_poll_voted = !closed && voted && !quiz;
#if defined(TG_GUI_DEVICES_APART)
            if (tg_mtproto_poll_find(m->poll_id_hi, m->poll_id_lo) != 0 &&
                tg_mtproto_poll_find(m->poll_id_hi, m->poll_id_lo)->final) {
                state->ctx_poll_voted = 0;
            }
#endif
            state->ctx_poll_live = !closed;
        }
    }
    return 1;
}

/* The message a menu's line is about, 0 when it cannot be acted on. */
static const tg_gui_message *tg_gui_frontend_message(
    const tg_gui_state *state, int mi)
{
    if (mi < 0 || mi >= state->message_count ||
        state->messages[mi].is_system || state->messages[mi].id == 0UL) {
        return 0;
    }
    return &state->messages[mi];
}

void tg_gui_frontend_reply(tg_gui_state *state, int mi)
{
    const tg_gui_message *m = tg_gui_frontend_message(state, mi);

    if (m == 0) {
        return;
    }
#if defined(TG_GUI_DEVICES_APART)
    tg_gui_session_reply_there(0);
#endif
    state->reply_to_id = m->id;
    tg_gui_frontend_copy(state->reply_sender, sizeof(state->reply_sender),
                         m->sender);
    /* A selection dragged in THIS message: the reply quotes it, and the bar
       shows the part quoted. */
    (void)tg_gui_reply_quote_take(state, mi);
    tg_gui_strip_to_line(state->reply_snippet, sizeof(state->reply_snippet),
                         state->reply_quote_id != 0UL ? state->reply_quote
                                                      : m->text);
    state->edit_to_id = 0UL;
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         state->reply_quote_id != 0UL
                             ? TG_STR(MSG_ST_REPLY_QUOTING_ENTER_SENDS)
                             : TG_STR(MSG_ST_REPLY_ENTER_SENDS_ESC_CANCELS));
}

/* The message could not be read again: its words end where the preview of a
   link begins, as the transcript shows it ("[Link: site - title]"). */
static void tg_gui_edit_cut_preview(char *words)
{
    char label[48];
    char *at;
    char *last = 0;

    tg_locale_format(label, sizeof(label), "\n[%.40s: ",
                     TG_STR(MSG_S_W_LINK));
    for (at = strstr(words, label); at != 0; at = strstr(at + 1, label)) {
        last = at;
    }
    if (last != 0) {
        *last = '\0';
    }
}

/* What the composer held when the edit of that message began. */
static char tg_gui_edit_was[TG_GUI_MSG_TEXT_MAX];
static unsigned long tg_gui_edit_was_id;

void tg_gui_frontend_edit(tg_gui_state *state, int mi)
{
    static char words[TG_GUI_MSG_TEXT_MAX];
    const tg_gui_message *m = tg_gui_frontend_message(state, mi);

    if (m == 0 || (!m->is_own && !tg_gui_open_chat_is_self(state))) {
        return;
    }
    /* The message is read again first: for the people it names by name, so
       that the edit names them again as theirs, and for its own words,
       which the transcript shows with a link's preview behind them. */
    tg_gui_message_words(m, words, sizeof(words));
    if (tg_gui_session_edit_begin(m->id, words, sizeof(words), stdout) < 0) {
        tg_gui_edit_cut_preview(words);
    }
#if defined(TG_GUI_DEVICES_APART)
    tg_gui_session_reply_there(0);
#endif
    state->edit_to_id = m->id;
    state->reply_to_id = 0UL;
    state->reply_sender[0] = '\0';
    state->reply_snippet[0] = '\0';
    /* With its markers, so that the styles are sent again; plain when they
       cannot be. */
    tg_gui_frontend_copy(
        state->status, sizeof(state->status),
        tg_gui_edit_text(state, words, state->input, sizeof(state->input))
            ? TG_STR(MSG_ST_EDITING_ENTER_SAVES_ESC_CANCELS)
            : TG_STR(MSG_ST_EDITING_SAVING_CHANGES_THE_FORMATTING));
    tg_gui_edit_was_id = 0UL;
    if (strlen(state->input) < sizeof(tg_gui_edit_was)) {
        strcpy(tg_gui_edit_was, state->input);
        tg_gui_edit_was_id = state->edit_to_id;
    }
}

void tg_gui_frontend_compose_cancel(tg_gui_state *state)
{
    if (state->edit_to_id != 0UL) {
        state->input[0] = '\0';
        state->input_caret = 0;
    }
#if defined(TG_GUI_DEVICES_APART)
    tg_gui_session_reply_there(0);
#endif
    state->edit_to_id = 0UL;
    state->reply_to_id = 0UL;
    state->reply_sender[0] = '\0';
    state->reply_snippet[0] = '\0';
}

int tg_gui_frontend_save_edit(tg_gui_state *state)
{
    if (strlen(state->input) >= TG_GUI_MSG_TEXT_MAX) {
        /* an edit stays one message: Telegram would refuse it */
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_EDIT_TOO_LONG));
        return 0;
    }
    if (tg_gui_edit_was_id == state->edit_to_id &&
        strcmp(tg_gui_edit_was, state->input) == 0) {
        /* as it was: Telegram would refuse it as not modified */
        state->edit_to_id = 0UL;
        return 1;
    }
    if (tg_gui_session_edit(state->input, state->edit_to_id, stdout) != 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_EDIT_NOT_SAVED));
        return 0;
    }
    state->edit_to_id = 0UL;
    return 1;
}

int tg_gui_frontend_chat_is_private(const tg_gui_state *state,
                                    const char **name)
{
    const tg_gui_chat *row = tg_gui_open_chat_row(state);

    if (row == 0 || row->is_group || row->index == TG_GUI_SAVED_PEER_INDEX) {
        return 0;
    }
    if (name != 0) {
        *name = row->name;
    }
    return 1;
}

/* A question with the choice a chat with one person allows: the first
   button acts for both sides, the second for this account alone. 1 = for
   both, 0 = for me only, -1 = cancelled. */
static int tg_gui_frontend_ask_sides(tg_gui_frontend_ui *ui,
                                     const char *title, const char *body,
                                     const char *name)
{
    char who[24];
    char buttons[64];
    int pick;

    tg_gui_requester_name(who, sizeof(who), name);
    tg_locale_format(buttons, sizeof(buttons), TG_STR(MSG_ST_FOR_ME_AND_S_FOR),
                     who);
    pick = ui->ask(ui, title, body, buttons);
    return pick == 1 ? 1 : (pick == 2 ? 0 : -1);
}

void tg_gui_frontend_delete(tg_gui_state *state, int mi,
                            tg_gui_frontend_ui *ui)
{
    const tg_gui_message *m = tg_gui_frontend_message(state, mi);
    int self = tg_gui_open_chat_is_self(state);
    const char *other = 0;
    unsigned long id;

    if (m == 0) {
        return;
    }
    id = m->id;
    if (tg_gui_frontend_chat_is_private(state, &other)) {
        /* A chat with one person: any message of it, for both or for this
           account alone. */
        int both = tg_gui_frontend_ask_sides(
            ui, TG_STR(MSG_RQ_DELETE_MESSAGE),
            TG_STR(MSG_RQ_DELETE_THIS_MESSAGE), other);

        if (both < 0 ||
            tg_gui_session_delete_list(&id, 1, both, stdout) == 0) {
            return;
        }
    } else if ((!m->is_own && !self) ||
               ui->ask(ui, TG_STR(MSG_RQ_DELETE_MESSAGE),
                       self ? TG_STR(MSG_RQ_DELETE_THIS_MESSAGE)
                            : TG_STR(MSG_RQ_DELETE_THIS_MESSAGE_FOR_EVERYONE),
                       TG_STR(MSG_RQ_DELETE_CANCEL)) != 1 ||
               tg_gui_session_delete(id, stdout) == 0) {
        return;
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_COULD_NOT_DELETE_THIS_MESSAGE));
}

/* All the selected messages, after one confirmation. This account's own go
   for everyone, as Delete does for one. Someone else's go from this account
   only in a private chat, and in a group are hidden here, as Hide message
   does for one: Telegram lets nobody delete them for the others. */
void tg_gui_frontend_delete_picked(tg_gui_state *state,
                                   tg_gui_frontend_ui *ui)
{
    static unsigned long own[TG_GUI_MAX_MESSAGES];
    static unsigned long others[TG_GUI_MAX_MESSAGES];
    char body[400];
    char line[TG_GUI_STATUS_LINE(128)]; /* the status line is shorter: cut on the copy */
    int n_own = tg_gui_pick_ids(state, own, TG_GUI_MAX_MESSAGES,
                                TG_GUI_PICK_OWN);
    int n_others = tg_gui_pick_ids(state, others, TG_GUI_MAX_MESSAGES,
                                   TG_GUI_PICK_OTHERS);
    int n = n_own + n_others;
    int is_group =
        tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) > 0;
    const char *other = 0;
    int both = -1; /* 0, 1: a chat with one person */
    int failed = 0;
    int k;

    if (n <= 0) {
        return;
    }
    if (tg_gui_frontend_chat_is_private(state, &other)) {
        /* all of them the same way, for both or for this account alone, in
           one request */
        tg_locale_format(body, sizeof(body),
                         n == 1 ? TG_STR(MSG_RQ_DELETE_MESSAGES_ASK_1)
                                : TG_STR(MSG_RQ_DELETE_MESSAGES_ASK),
                         n);
        both = tg_gui_frontend_ask_sides(ui, TG_STR(MSG_RQ_DELETE_MESSAGES),
                                         body, other);
        if (both < 0) {
            return; /* the selection stays as it was */
        }
        n = tg_gui_pick_ids(state, own, TG_GUI_MAX_MESSAGES,
                            TG_GUI_PICK_ALL);
    } else {
        if (tg_gui_open_chat_is_self(state)) {
            tg_locale_format(body, sizeof(body),
                             n == 1 ? TG_STR(MSG_RQ_DELETE_MESSAGES_ASK_1)
                                    : TG_STR(MSG_RQ_DELETE_MESSAGES_ASK),
                             n);
        } else if (n_others == 0) {
            tg_locale_format(body, sizeof(body),
                             n == 1 ? TG_STR(MSG_RQ_DELETE_FOR_EVERYONE_1)
                                    : TG_STR(MSG_RQ_DELETE_FOR_EVERYONE),
                             n);
        } else if (is_group && n_own == 0) {
            tg_locale_format(body, sizeof(body),
                             n == 1 ? TG_STR(MSG_RQ_HIDE_OTHERS_1)
                                    : TG_STR(MSG_RQ_HIDE_OTHERS),
                             n);
        } else if (is_group) {
            tg_locale_format(body, sizeof(body),
                             TG_STR(MSG_ST_DELETE_D_OF_YOUR_MESSAGES), n_own,
                             n_others);
        } else {
            tg_locale_format(body, sizeof(body),
                             n == 1 ? TG_STR(MSG_RQ_DELETE_MIXED_1)
                                    : TG_STR(MSG_RQ_DELETE_MIXED),
                             n);
        }
        if (ui->ask(ui, TG_STR(MSG_RQ_DELETE_MESSAGES), body,
                    TG_STR(MSG_RQ_DELETE_CANCEL)) != 1) {
            return;
        }
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_DELETING));
    ui->show(ui, state);
    if (both >= 0) {
        failed = tg_gui_session_delete_list(own, n, both, stdout) != 0;
    } else {
        failed = n_own > 0 &&
                 tg_gui_session_delete_list(own, n_own, 1, stdout) != 0;
        for (k = 0; k < n_others && is_group; ++k) {
            failed |= tg_gui_session_hide(others[k], stdout) != 0;
        }
        if (n_others > 0 && !is_group &&
            tg_gui_session_delete_list(others, n_others, 0, stdout) != 0) {
            failed = 1;
        }
    }
    tg_gui_pick_end(state);
    if (failed) {
        tg_gui_frontend_copy(line, sizeof(line),
                             both >= 0
                                 ? TG_STR(MSG_ST_THE_MESSAGES_COULD_NOT_BE)
                                 : TG_STR(MSG_ST_SOME_MESSAGES_COULD_NOT_BE));
    } else {
        tg_locale_format(line, sizeof(line),
                         n == 1 ? (both > 0
                                       ? TG_STR(MSG_ST_MESSAGE_DELETED_BOTH_1)
                                       : TG_STR(MSG_ST_MESSAGE_DELETED_1))
                                : (both > 0
                                       ? TG_STR(MSG_ST_MESSAGES_DELETED_BOTH)
                                       : TG_STR(MSG_ST_MESSAGES_DELETED)),
                         n);
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
}

/* state->status, when Telegram said no for the reason `why`. */
static void tg_gui_frontend_refused(tg_gui_state *state, const char *format,
                                    const char *why)
{
    char line[TG_GUI_STATUS_LINE(96)]; /* the status line is shorter: cut on the copy */

    tg_locale_format(line, sizeof(line), format,
                     why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
}

int tg_gui_frontend_poll_vote(tg_gui_state *state, int mi, unsigned long mask,
                              tg_gui_frontend_ui *ui)
{
    const tg_gui_message *m = tg_gui_frontend_message(state, mi);
    char why[48];
    int rc;

    if (m == 0) {
        return 0;
    }
    why[0] = '\0';
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         mask != 0UL ? TG_STR(MSG_ST_VOTING)
                                     : TG_STR(MSG_ST_TAKING_THE_VOTE_BACK));
    ui->show(ui, state);
    /* Telegram's answer carries the votes: the message shows them */
    rc = tg_gui_session_poll_vote(m->id, m->poll_id_hi, m->poll_id_lo, mask,
                                  why, sizeof(why), stdout);
    if (rc == 1) {
        tg_gui_frontend_refused(state, TG_STR(MSG_ST_VOTE_REFUSED_32S), why);
    } else {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             rc != 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                             : mask != 0UL ? TG_STR(MSG_ST_VOTED)
                                           : TG_STR(MSG_ST_VOTE_TAKEN_BACK));
    }
    return rc == 0;
}

void tg_gui_frontend_poll_stop(tg_gui_state *state, int mi,
                               tg_gui_frontend_ui *ui)
{
    const tg_gui_message *m = tg_gui_frontend_message(state, mi);
    unsigned long id;
    unsigned long poll_hi;
    unsigned long poll_lo;
    char why[48];
    int rc;

    if (m == 0) {
        return;
    }
    id = m->id;
    poll_hi = m->poll_id_hi;
    poll_lo = m->poll_id_lo;
    if (ui->ask(ui, TG_STR(MSG_RQ_STOP_POLL),
                TG_STR(MSG_RQ_STOP_THIS_POLL_NOBODY_CAN),
                TG_STR(MSG_RQ_STOP_POLL_CANCEL)) != 1) {
        return;
    }
    why[0] = '\0';
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_STOPPING_THE_POLL));
    ui->show(ui, state);
    rc = tg_gui_session_poll_stop(id, poll_hi, poll_lo, why, sizeof(why),
                                  stdout);
    if (rc == 1) {
        tg_gui_frontend_refused(state, TG_STR(MSG_ST_NOT_STOPPED_32S), why);
    } else {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             rc == 0 ? TG_STR(MSG_ST_POLL_STOPPED)
                                     : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

int tg_gui_frontend_resend(tg_gui_state *state, int mi)
{
    const tg_gui_message *m = tg_gui_frontend_message(state, mi);
    const char *why;
    int kind;

    if (m == 0) {
        return 0;
    }
    kind = m->resend_kind;
    if (tg_gui_session_resend(m->id, stdout) == 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             kind == 1 ? TG_STR(MSG_ST_STICKER_SENT)
                                       : TG_STR(MSG_ST_GIF_SENT));
        return 1;
    }
    why = tg_gui_session_last_action_error();
    if (why != 0 && why[0] != '\0') {
        tg_gui_frontend_refused(state, TG_STR(MSG_ST_TELEGRAM_REFUSED_48S),
                                why);
    } else {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_COULD_NOT_SEND_IT));
    }
    return 0;
}

void tg_gui_frontend_pin(tg_gui_state *state, int mi, tg_gui_frontend_ui *ui)
{
    const tg_gui_message *m = tg_gui_frontend_message(state, mi);
    int want = !state->ctx_msg_pinned;
    int kind = tg_gui_session_chat_kind(tg_gui_session_current_peer_index());
    const char *other = 0;
    const char *said;
    char why[48];
    unsigned long id;
    int wide = 0;
    int rc;

    if (m == 0) {
        return;
    }
    id = m->id;
    /* How to pin: in a chat with one person for both or for this account
       alone, in a group or a channel with or without telling the members.
       Unpinning, and Saved Messages, ask nothing. */
    if (want && tg_gui_frontend_chat_is_private(state, &other)) {
        wide = tg_gui_frontend_ask_sides(ui, TG_STR(MSG_RQ_PIN_MESSAGE),
                                         TG_STR(MSG_W_PIN_THIS_MESSAGE),
                                         other);
    } else if (want && kind > 0) {
        int pick = ui->ask(ui, TG_STR(MSG_RQ_PIN_MESSAGE),
                           TG_STR(MSG_RQ_PIN_THIS_MESSAGE_FOR_EVERYONE),
                           TG_STR(MSG_RQ_PIN_AND_NOTIFY_PIN_QUIETLY));

        wide = pick == 1 ? 1 : (pick == 2 ? 0 : -1);
    }
    if (wide < 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_NOT_PINNED));
        return;
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         want ? TG_STR(MSG_ST_PINNING)
                              : TG_STR(MSG_ST_UNPINNING));
    ui->show(ui, state);
    rc = tg_gui_session_pin_message_as(id, want, wide, why, sizeof(why),
                                       stdout);
    if (rc == 1) { /* CHAT_ADMIN_REQUIRED and its kin */
        said = want ? TG_STR(MSG_ST_TELEGRAM_REFUSED_YOU_CANNOT_PIN)
                    : TG_STR(MSG_ST_TELEGRAM_REFUSED_YOU_CANNOT_UNPIN);
    } else if (rc != 0) {
        said = TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM);
    } else if (!want) {
        said = TG_STR(MSG_ST_UNPINNED);
    } else if (kind == 0 || tg_gui_open_chat_is_self(state)) {
        said = wide ? TG_STR(MSG_ST_PINNED_FOR_BOTH)
                    : TG_STR(MSG_ST_PINNED_FOR_YOU_ONLY);
    } else {
        said = wide ? TG_STR(MSG_ST_PINNED_MEMBERS_NOTIFIED)
                    : TG_STR(MSG_ST_PINNED_FOR_EVERYONE);
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), said);
}

/* How the forwarding of n messages went, in the status line. */
static void tg_gui_frontend_forwarded(tg_gui_state *state, int rc, int n,
                                      unsigned long destination,
                                      const char *name)
{
    char line[TG_GUI_STATUS_LINE(128)]; /* the status line is shorter: cut on the copy */
    const char *why = tg_gui_session_last_action_error();

    if (rc == 0 && n > 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_FORWARDED_D_TO_32S), n, name);
    } else if (rc == 0 && destination == TG_GUI_SAVED_PEER_INDEX) {
        tg_gui_frontend_copy(line, sizeof(line),
                             TG_STR(MSG_ST_FORWARDED_TO_SAVED_MESSAGES));
    } else if (rc == 0) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_FORWARDED_TO_32S),
                         name);
    } else if (why != 0 && why[0] != '\0') {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_FORWARD_FAILED_30S),
                         why);
    } else {
        tg_gui_frontend_copy(line, sizeof(line),
                             TG_STR(MSG_ST_COULD_NOT_FORWARD_MESSAGE));
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
}

int tg_gui_frontend_forward(tg_gui_state *state, unsigned long message_id,
                            unsigned long destination, const char *name)
{
    int rc = tg_gui_session_forward(message_id, destination, stdout);

    tg_gui_frontend_forwarded(state, rc, 1, destination, name);
    return rc;
}

int tg_gui_frontend_forward_picked(tg_gui_state *state,
                                   unsigned long destination,
                                   const char *name)
{
    static unsigned long ids[TG_GUI_MAX_MESSAGES];
    int n = tg_gui_pick_ids(state, ids, TG_GUI_MAX_MESSAGES,
                            TG_GUI_PICK_ALL);
    int rc = n > 0 ? tg_gui_session_forward_list(ids, n, destination, stdout)
                   : 2;

    if (rc == 0) {
        tg_gui_pick_end(state);
    }
    tg_gui_frontend_forwarded(state, rc, n, destination, name);
    return rc;
}

#if defined(TG_GUI_DEVICES_APART)
int tg_gui_frontend_forward_ids(tg_gui_state *state, const unsigned long *ids,
                                int n, unsigned long destination,
                                const char *name)
{
    int rc = n > 0 ? tg_gui_session_forward_list(ids, n, destination, stdout)
                   : 2;

    tg_gui_frontend_forwarded(state, rc, n, destination, name);
    return rc;
}

int tg_gui_frontend_delete_ids(tg_gui_state *state, const unsigned long *ids,
                               int n, tg_gui_frontend_ui *ui)
{
    char body[128];
    const char *other = 0;
    int both = 1;
    int ok;

    if (n <= 0) {
        return 0;
    }
    tg_locale_format(body, sizeof(body),
                     n == 1 ? TG_STR(MSG_RQ_DELETE_MESSAGES_ASK_1)
                            : TG_STR(MSG_RQ_DELETE_MESSAGES_ASK),
                     n);
    if (tg_gui_frontend_chat_is_private(state, &other)) {
        both = tg_gui_frontend_ask_sides(ui, TG_STR(MSG_RQ_DELETE_MESSAGES),
                                         body, other);
    } else if (ui->ask(ui, TG_STR(MSG_RQ_DELETE_MESSAGES), body,
                       TG_STR(MSG_RQ_DELETE_CANCEL)) != 1) {
        both = -1;
    }
    if (both < 0) {
        return 0;
    }
    ok = tg_gui_session_delete_list(ids, n, both, stdout) == 0;
    if (ok) {
        tg_locale_format(body, sizeof(body),
                         n == 1 ? TG_STR(MSG_ST_MESSAGE_DELETED_1)
                                : TG_STR(MSG_ST_MESSAGES_DELETED),
                         n);
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         ok ? body : TG_STR(MSG_ST_THE_MESSAGES_COULD_NOT_BE));
    return ok;
}
#endif

int tg_gui_frontend_mute(tg_gui_state *state, unsigned long index, int mute,
                         tg_gui_frontend_ui *ui)
{
    int how = 3; /* 1 an hour, 2 eight hours, 3 until it is taken back */
    int rc;

    if (mute && ui != 0) {
        ui->show(ui, state); /* a menu leaves the screen first */
        how = ui->ask(ui, TG_STR(MSG_RQ_MUTE),
                      TG_STR(MSG_RQ_MUTE_THIS_CHAT_ON_EVERY),
                      TG_STR(MSG_RQ_FOR_1_HOUR_FOR_8));
        if (how == 0) {
            tg_gui_frontend_copy(state->status, sizeof(state->status),
                                 TG_STR(MSG_ST_NOT_MUTED));
            return 0;
        }
    }
    rc = how == 3 ? tg_gui_session_set_muted(index, mute, stdout)
                  : tg_gui_session_mute_for(
                        index, how == 1 ? 3600UL : 28800UL, stdout);
    if (rc != 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             mute ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                                  : TG_STR(
                                        MSG_ST_COULD_NOT_UNMUTE_ON_TELEGRAM));
        return -1;
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         !mute      ? TG_STR(MSG_ST_UNMUTED)
                         : how == 1 ? TG_STR(MSG_ST_MUTED_FOR_1_HOUR_ON)
                         : how == 2 ? TG_STR(MSG_ST_MUTED_FOR_8_HOURS_ON)
                                    : TG_STR(MSG_ST_MUTED_ON_EVERY_DEVICE));
    return 1;
}

/* A question about a chat: `pre`, its name, `post`. A requester may read a
   "%" as a format of its own, so none goes in. */
static void tg_gui_frontend_about(char *body, unsigned long size,
                                  const char *pre, const char *name,
                                  const char *post)
{
    char shown[3 * TG_GUI_NAME_MAX]; /* an emoticon outgrows its pair */
    const char *part[3];
    unsigned long n = 0UL;
    int k;

    tg_gui_emoji_expand_pairs(shown, sizeof(shown), name);
    part[0] = pre;
    part[1] = shown;
    part[2] = post;
    for (k = 0; k < 3; ++k) {
        const char *p;

        for (p = part[k]; *p != '\0' && n + 1UL < size; ++p) {
            if (k != 1 || *p != '%') {
                body[n++] = *p;
            }
        }
    }
    body[n] = '\0';
}

int tg_gui_frontend_block(tg_gui_state *state, unsigned long index,
                          const char *name, int offered_unblock,
                          tg_gui_frontend_ui *ui)
{
    char body[3 * TG_GUI_NAME_MAX + 240];
    const char *said;
    int blocked;
    int done;

    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_ASKING_TELEGRAM));
    ui->show(ui, state);
    blocked = tg_gui_session_user_blocked(index, 1, stdout);
    if (blocked < 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        ui->show(ui, state);
        return 0;
    }
    state->status[0] = '\0';
    ui->show(ui, state);
    if (!(blocked && offered_unblock)) {
        tg_gui_frontend_about(body, sizeof(body),
                              blocked ? TG_STR(MSG_W_ALREADY_BLOCKED)
                                      : TG_STR(MSG_W_BLOCK_THIS_PERSON),
                              name,
                              blocked ? TG_STR(MSG_W_UNBLOCK_THEM)
                                      : TG_STR(MSG_W_BLOCKED_CANNOT_WRITE));
        if (ui->ask(ui, TG_STR(MSG_RQ_BLOCK), body,
                    blocked ? TG_STR(MSG_RQ_UNBLOCK_CANCEL)
                            : TG_STR(MSG_RQ_BLOCK_CANCEL)) != 1) {
            return 0;
        }
    }
    done = tg_gui_session_block_user(index, !blocked, stdout) == 0;
    if (done) {
        said = blocked ? TG_STR(MSG_ST_UNBLOCKED_ON_TELEGRAM)
                       : TG_STR(MSG_ST_BLOCKED_ON_TELEGRAM);
    } else {
        said = blocked ? TG_STR(MSG_ST_COULD_NOT_UNBLOCK)
                       : TG_STR(MSG_ST_COULD_NOT_BLOCK);
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), said);
    ui->show(ui, state);
    return done;
}

#if defined(TG_GUI_DEVICES_APART)
int tg_gui_frontend_clear(tg_gui_state *state, unsigned long index,
                          const char *name, tg_gui_frontend_ui *ui)
{
    char body[3 * TG_GUI_NAME_MAX + 160];
    char shown[3 * TG_GUI_NAME_MAX];
    char why[48];
    int kind = tg_gui_session_chat_kind(index); /* 0 = with a person */
    int saved = index == TG_GUI_SAVED_PEER_INDEX;
    int channel = tg_gui_session_clear_may(index) == 2;
    int both = channel;
    int rc;

    tg_gui_emoji_expand_pairs(shown, sizeof(shown), name);
    if (saved) {
        tg_gui_frontend_copy(body, sizeof(body), TG_STR(MSG_M_CLEAR_SAVED));
    } else {
        tg_locale_format(body, sizeof(body),
                         channel ? TG_STR(MSG_M_CLEAR_ALL_S)
                                 : TG_STR(MSG_M_CLEAR_ASK_S),
                         shown);
    }
    if (kind == 0 && !saved) {
        both = tg_gui_frontend_ask_sides(ui, TG_STR(MSG_M_CLEAR), body, name);
        if (both < 0) {
            return 0;
        }
    } else if (ui->ask(ui, TG_STR(MSG_M_CLEAR), body,
                       TG_STR(MSG_RQ_DELETE_CANCEL)) != 1) {
        return 0;
    }
    why[0] = '\0';
    rc = tg_gui_session_chat_clear(index, both, why, sizeof(why), stdout);
    if (rc == 0) {
        state->status[0] = '\0';
        return 1;
    }
    if (rc == -2) {
        tg_locale_format(body, sizeof(body),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
    } else {
        tg_gui_frontend_copy(body, sizeof(body),
                             TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), body);
    ui->show(ui, state);
    return 0;
}
#endif

int tg_gui_frontend_leave(tg_gui_state *state, unsigned long index,
                          const char *name, tg_gui_frontend_ui *ui)
{
    char body[3 * TG_GUI_NAME_MAX + 240];
    int kind = tg_gui_session_chat_kind(index); /* 0 = with a person */
    int both = 0;

    if (kind < 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_COULD_NOT_READ_THIS_CHAT));
        ui->show(ui, state);
        return 0;
    }
    ui->show(ui, state); /* a menu leaves the screen first */
    if (kind == 0) {
        tg_gui_frontend_about(body, sizeof(body),
                              TG_STR(MSG_W_DELETE_THIS_CHAT_ON_TELEGRAM),
                              name, TG_STR(MSG_W_ITS_MESSAGES_ARE_DELETED_ON));
        both = tg_gui_frontend_ask_sides(ui, TG_STR(MSG_RQ_DELETE_CHAT),
                                         body, name);
        if (both < 0) {
            return 0;
        }
    } else {
        tg_gui_frontend_about(
            body, sizeof(body),
            kind == 1 ? TG_STR(MSG_W_LEAVE_THIS_GROUP)
                      : TG_STR(MSG_W_LEAVE_THIS_GROUP_OR_CHANNEL),
            name,
            kind == 1 ? TG_STR(MSG_W_YOU_LEAVE_IT_ON_TELEGRAM)
                      : TG_STR(MSG_W_YOU_LEAVE_IT_ON_TELEGRAM_2));
        if (ui->ask(ui, TG_STR(MSG_RQ_LEAVE), body,
                    TG_STR(MSG_RQ_LEAVE_CANCEL)) != 1) {
            return 0;
        }
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         kind == 0 ? TG_STR(MSG_ST_DELETING_THE_CHAT)
                                   : TG_STR(MSG_ST_LEAVING));
    ui->show(ui, state);
    if (tg_gui_session_leave_chat(index, both, stdout) != 0) {
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             kind == 0
                                 ? TG_STR(MSG_ST_COULD_NOT_DELETE_IT_NETWORK)
                                 : TG_STR(MSG_ST_COULD_NOT_LEAVE_NETWORK));
        ui->show(ui, state);
        return 0;
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         kind != 0 ? TG_STR(MSG_ST_LEFT)
                         : both    ? TG_STR(MSG_ST_CHAT_DELETED_FOR_BOTH)
                                   : TG_STR(MSG_ST_CHAT_DELETED_FOR_YOU_ONLY));
    return 1;
}

/* ---- Files on their way ---- */

/* Name of the file being uploaded, for the progress line. */
static char tg_gui_xfer_name[24];

void tg_gui_frontend_transfer_name_set(const char *name)
{
    unsigned long n = 0UL;

    if (name != 0) {
        while (name[n] != '\0' && n + 1UL < sizeof(tg_gui_xfer_name)) {
            tg_gui_xfer_name[n] = name[n];
            ++n;
        }
    }
    tg_gui_xfer_name[n] = '\0';
}

const char *tg_gui_frontend_transfer_name(void)
{
    return tg_gui_xfer_name;
}

void tg_gui_frontend_transfer_line(tg_gui_state *state, int dir, int trc,
                                   const char *saved)
{
    char line[TG_GUI_STATUS_LINE(192)];
    int requested_photo;
    int photo_fallback;

    if (saved == 0) {
        saved = "";
    }
    requested_photo = dir == 2 &&
                      tg_gui_session_transfer_requested_photo();
    photo_fallback = requested_photo &&
                     tg_gui_session_transfer_photo_fallback();
    if (dir == 2) {
        if (trc == 0) {
            if (photo_fallback) {
                tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_SENT_PHOTO_WAS_OVER));
            } else if (requested_photo) {
                tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_PHOTO_SENT));
            } else {
                tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_SENT));
            }
        } else if (trc == 2) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_FILE_TOO_BIG_LU_MIB),
                    tg_gui_session_upload_limit_mib());
        } else if (trc == 3) {
            tg_gui_frontend_copy(line, sizeof(line), requested_photo ? TG_STR(MSG_ST_COULD_NOT_READ_THAT_PHOTO)
                                         : TG_STR(MSG_ST_COULD_NOT_READ_THAT_FILE));
        } else if (trc == 5) {
            tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_THAT_FILE_IS_EMPTY_0));
        } else if (trc == 6) {
            tg_gui_frontend_copy(line, sizeof(line), requested_photo ? TG_STR(MSG_ST_PHOTO_UPLOAD_CANCELLED)
                                         : TG_STR(MSG_ST_UPLOAD_CANCELLED));
        } else if (trc == 7) {
            const char *why = tg_gui_session_last_transfer_error();

            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_NOT_SENT_AS_A_PHOTO),
                    (why != 0 && why[0] != '\0') ? why
                                                  : TG_STR(MSG_ST_NOT_A_VALID_JPEG_OR));
        } else {
            const char *why = tg_gui_session_last_transfer_error();

            if (why != 0 && why[0] != '\0') {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_UPLOAD_FAILED_100S), why);
            } else {
                tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_UPLOAD_FAILED));
            }
        }
    } else {
        if (trc == 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SAVED_TO_160S), saved);
        } else if (trc == 2) {
            tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_IS_ON_ANOTHER_SERVER));
        } else if (trc == 3) {
            /* "RAM: is full, stopped at ... KB" when the volume ran out */
            if (saved[0] != '\0') {
                sprintf(line, "%.170s", saved);
            } else {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_COULD_NOT_WRITE_TO_28S),
                        tg_gui_session_download_dir());
            }
        } else if (trc == 6) {
            /* refused before the first byte: "Need ... KB, only ... free" */
            if (saved[0] != '\0') {
                sprintf(line, "%.170s", saved);
            } else {
                tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_NOT_ENOUGH_ROOM_FOR_THAT));
            }
        } else if (trc == 5) {
            tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_DOWNLOAD_CANCELLED));
        } else if (trc == 4) {
            if (saved[0] != '\0') {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TRANSFER_FAILED_160S), saved);
            } else {
                tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_TRANSFER_FAILED_SERVER_ERROR));
            }
        } else {
            if (saved[0] != '\0') {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_NOT_FOUND_170S), saved);
            } else {
                tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_NOT_FOUND_OR_REFERENCE));
            }
        }
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
}

tg_gui_sendq_state tg_gui_sendq;

/* Drawer and name the AmigaDOS way: a '/' between them only when the drawer
   does not already end in ':' or '/'. 0 when the path did not fit. */
int tg_gui_frontend_join_path(char *out, unsigned long size,
                                   const char *drawer, const char *name)
{
    unsigned long n = 0UL;
    const char *p;
    int whole = 1;

    for (p = drawer; p != 0 && *p != '\0'; ++p) {
        if (n + 2UL < size) {
            out[n++] = *p;
        } else {
            whole = 0;
        }
    }
    if (n > 0UL && out[n - 1UL] != ':' && out[n - 1UL] != '/') {
        out[n++] = '/';
    }
    for (p = name; p != 0 && *p != '\0'; ++p) {
        if (n + 1UL < size) {
            out[n++] = *p;
        } else {
            whole = 0;
        }
    }
    out[n] = '\0';
    return whole;
}

const char *tg_gui_frontend_bare_name(const char *path)
{
    const char *name = path;
    const char *p;

    for (p = path; *p != '\0'; ++p) {
        if (*p == '/' || *p == ':') {
            name = p + 1;
        }
    }
    return name;
}

unsigned long tg_gui_frontend_file_bytes(const char *path)
{
    FILE *f = fopen(path, "rb");
    unsigned long bytes = 0UL;
    long size;

    if (f != 0) {
        if (fseek(f, 0L, SEEK_END) == 0 && (size = ftell(f)) > 0L) {
            bytes = (unsigned long)size;
        }
        fclose(f);
    }
    return bytes;
}

void tg_gui_frontend_sendq_close(void)
{
    tg_gui_sendq.count = 0;
    tg_gui_sendq.next = 0;
    tg_gui_session_batch_end();
}

/* What is up so far leaves as one album (the caption goes with the first
   album only): 0 = sent or none to send, 1 = it did not go. */
static int tg_gui_frontend_sendq_album(tg_gui_state *state,
                                     tg_gui_frontend_ui *ui)
{
    int photos = tg_gui_session_batch_photos();
    char line[48];

    if (photos <= 0) {
        return 0;
    }
    if (tg_gui_sendq.albums > 0 || tg_gui_sendq.count > TG_GUI_SENDQ_ALBUM) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SENDING_ALBUM_D), tg_gui_sendq.albums + 1);
    } else {
        tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_SENDING_THE_ALBUM));
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
    ui->show(ui, state);
    if (tg_gui_session_batch_send_album(
            tg_gui_sendq.albums == 0 ? tg_gui_sendq.caption : "", stdout) !=
        0) {
        return 1;
    }
    ++tg_gui_sendq.albums;
    tg_gui_sendq.album_photos += photos;
    return 0;
}

/* The queue is over: what happened, in one status line. */
static void tg_gui_frontend_sendq_report(tg_gui_state *state,
                                       tg_gui_frontend_ui *ui)
{
    char line[TG_GUI_STATUS_LINE(96)];

    if (tg_gui_sendq.album) {
        if (tg_gui_frontend_sendq_album(state, ui) != 0) {
            const char *why = tg_gui_session_last_transfer_error();

            if (tg_gui_sendq.albums > 0) {
                tg_locale_format(line, sizeof(line),
                                 tg_gui_sendq.albums == 1
                                     ? TG_STR(MSG_ST_ALBUM_SENT_LAST_NOT_1)
                                     : TG_STR(MSG_ST_ALBUMS_SENT_LAST_NOT),
                                 tg_gui_sendq.albums,
                                 (why != 0 && why[0] != '\0')
                                     ? why : TG_STR(MSG_ST_NO_REPLY));
            } else {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_ALBUM_NOT_SENT_30S),
                        (why != 0 && why[0] != '\0') ? why : TG_STR(MSG_ST_NO_REPLY));
            }
        } else if (tg_gui_sendq.albums > 0) {
            int photos = tg_gui_sendq.album == 1;
            int one = tg_gui_sendq.album_photos == 1;

            if (tg_gui_sendq.albums == 1) {
                tg_locale_format(line, sizeof(line),
                                 photos ? (one ? TG_STR(MSG_ST_ALBUM_SENT_PHOTO_1)
                                               : TG_STR(MSG_ST_ALBUM_SENT_PHOTOS))
                                        : (one ? TG_STR(MSG_ST_ALBUM_SENT_FILE_1)
                                               : TG_STR(MSG_ST_ALBUM_SENT_FILES)),
                                 tg_gui_sendq.album_photos);
            } else {
                tg_locale_format(line, sizeof(line),
                                 photos ? TG_STR(MSG_ST_ALBUMS_SENT_PHOTOS)
                                        : TG_STR(MSG_ST_ALBUMS_SENT_FILES),
                                 tg_gui_sendq.albums,
                                 tg_gui_sendq.album_photos);
            }
            if (tg_gui_sendq.skipped > 0) {
                tg_locale_format(line + strlen(line),
                                 sizeof(line) - strlen(line),
                                 TG_STR(MSG_ST_SKIPPED), tg_gui_sendq.skipped);
            }
        } else {
            const char *why = tg_gui_session_last_transfer_error();

            tg_locale_format(line, sizeof(line),
                             tg_gui_sendq.album == 1
                                 ? TG_STR(MSG_ST_NO_PHOTO_SENT)
                                 : TG_STR(MSG_ST_NO_FILE_SENT),
                             (why != 0 && why[0] != '\0')
                                 ? why : TG_STR(MSG_ST_NONE_WAS_READABLE));
        }
    } else if (tg_gui_sendq.sent > 0) {
        tg_locale_format(line, sizeof(line),
                         tg_gui_sendq.sent == 1 ? TG_STR(MSG_ST_FILES_SENT_1)
                                                : TG_STR(MSG_ST_FILES_SENT),
                         tg_gui_sendq.sent);
        if (tg_gui_sendq.skipped > 0) {
            tg_locale_format(line + strlen(line), sizeof(line) - strlen(line),
                             TG_STR(MSG_ST_SKIPPED), tg_gui_sendq.skipped);
        }
    } else {
        tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_NO_FILE_COULD_BE_SENT));
    }
    tg_gui_frontend_sendq_close();
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
    ui->show(ui, state);
}

/* Starts the next file that can start: 1 = a transfer is running again,
   0 = the queue is over and its closing line is in the status. A file that
   cannot start (unreadable, empty, too big, not a photo) is left out and
   the others still go. */
static int tg_gui_frontend_sendq_next(tg_gui_state *state,
                                    tg_gui_frontend_ui *ui)
{
    while (tg_gui_sendq.next < tg_gui_sendq.count) {
        int item = tg_gui_sendq.next++;
        const char *path = tg_gui_sendq.path[item];
        char name[48]; /* the progress line shows its first 20 */
        int rc;

        if (tg_gui_sendq.album == 1) {
            rc = tg_gui_session_transfer_start_batch_photo(path, stdout);
        } else if (tg_gui_sendq.album == 2) {
            rc = tg_gui_session_transfer_start_batch_doc(path, stdout);
#if defined(TG_GUI_DEVICES_APART)
        } else if (tg_gui_sendq.photos) {
            rc = tg_gui_session_transfer_start_batch_sole(
                path, tg_gui_sendq.caption_used ? 0 : tg_gui_sendq.caption,
                stdout);
#endif
        } else {
            rc = tg_gui_session_transfer_start_batch_file(
                path, tg_gui_sendq.caption_used ? 0 : tg_gui_sendq.caption,
                stdout);
        }
        if (rc == 0) {
            tg_gui_sendq.caption_used = 1;
            /* "2/5 name" in the progress line, for the whole transfer */
            sprintf(name, "%d/%d %.16s", item + 1, tg_gui_sendq.count,
                    tg_gui_frontend_bare_name(path));
            tg_gui_frontend_transfer_name_set(name);
            return 1;
        }
        ++tg_gui_sendq.skipped;
        {
            char sl[96];

            sprintf(sl, "sendq: file %d of %d left out, rc=%d (%.40s)",
                    item + 1, tg_gui_sendq.count, rc,
                    tg_gui_session_last_transfer_error());
            tg_gui_log(sl);
        }
    }
    tg_gui_frontend_sendq_report(state, ui);
    return 0;
}

/* One file of the queue ended with trc (tg_gui_session_transfer_end): on to
   the next, or the whole queue stops. A cancel stops everything; so does a
   file that failed on its way up, since what broke it (the network) would
   break the others, one long wait each. */
void tg_gui_frontend_sendq_ended(tg_gui_state *state, int trc,
                                 tg_gui_frontend_ui *ui)
{
    char line[TG_GUI_STATUS_LINE(96)];

    if (trc == 0) {
        ++tg_gui_sendq.sent;
        /* ten photos up: they leave as an album before the next ones */
        if (tg_gui_sendq.album &&
            tg_gui_session_batch_photos() >= TG_GUI_SENDQ_ALBUM &&
            tg_gui_sendq.next < tg_gui_sendq.count &&
            tg_gui_frontend_sendq_album(state, ui) != 0) {
            const char *why = tg_gui_session_last_transfer_error();

            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_ALBUM_D_NOT_SENT_30S),
                    tg_gui_sendq.albums + 1,
                    (why != 0 && why[0] != '\0') ? why : TG_STR(MSG_ST_NO_REPLY));
            tg_gui_frontend_sendq_close();
            tg_gui_frontend_copy(state->status, sizeof(state->status), line);
            ui->show(ui, state);
            return;
        }
        (void)tg_gui_frontend_sendq_next(state, ui);
        return;
    }
    if (trc == 6) {
        if (tg_gui_sendq.album) {
            tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_ALBUM_CANCELLED));
        } else if (tg_gui_sendq.sent > 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_CANCELLED_D_OF_D_FILES),
                    tg_gui_sendq.sent, tg_gui_sendq.count);
        } else {
            tg_gui_frontend_copy(line, sizeof(line), TG_STR(MSG_ST_UPLOAD_CANCELLED));
        }
    } else {
        const char *why = tg_gui_session_last_transfer_error();

        if (why == 0 || why[0] == '\0') {
            why = TG_STR(MSG_W_UPLOAD_FAILED);
        }
        if (tg_gui_sendq.album) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_ALBUM_NOT_SENT_30S), why);
        } else {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_STOPPED_AT_FILE_D_OF),
                    tg_gui_sendq.next, tg_gui_sendq.count, why);
        }
    }
    tg_gui_frontend_sendq_close();
    tg_gui_frontend_copy(state->status, sizeof(state->status), line);
    ui->show(ui, state);
}

int tg_gui_frontend_sendq_all_photos(void)
{
    int i;

    for (i = 0; i < tg_gui_sendq.count; ++i) {
        if (!tg_gui_attachment_is_photo(tg_gui_sendq.path[i])) {
            return 0;
        }
    }
    return tg_gui_sendq.count > 0;
}

void tg_gui_frontend_sendq_ready(int album)
{
    tg_gui_sendq.album = album;
    tg_gui_sendq.next = 0;
    tg_gui_sendq.sent = 0;
    tg_gui_sendq.skipped = 0;
    tg_gui_sendq.caption_used = 0;
    tg_gui_sendq.albums = 0;
    tg_gui_sendq.album_photos = 0;
#if defined(TG_GUI_DEVICES_APART)
    tg_gui_sendq.photos = 0;
#endif
    tg_gui_sendq.caption[0] = '\0';
}

int tg_gui_frontend_sendq_begin(tg_gui_state *state, tg_gui_frontend_ui *ui)
{
    if (tg_gui_session_batch_begin(stdout) != 0) {
        tg_gui_sendq.count = 0;
        tg_gui_frontend_copy(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_COULD_NOT_START_THE_UPLOAD));
        ui->show(ui, state);
        return 0;
    }
    if (!tg_gui_frontend_sendq_next(state, ui)) {
        return 0;
    }
    tg_gui_frontend_copy(state->status, sizeof(state->status),
                         tg_gui_sendq.album == 1
                             ? TG_STR(MSG_ST_SENDING_PHOTOS_ESC_CANCELS)
                             : TG_STR(MSG_ST_SENDING_FILES_ESC_CANCELS));
    return 1;
}

/* ---- A group or channel, managed ---- */

const unsigned long tg_gui_frontend_rights[TG_GUI_RIGHTS] = {
    TG_MTPROTO_BAN_SEND_PLAIN,
    TG_MTPROTO_BAN_SEND_PHOTOS,
    TG_MTPROTO_BAN_SEND_VIDEOS | TG_MTPROTO_BAN_SEND_ROUNDVIDEOS,
    TG_MTPROTO_BAN_SEND_DOCS,
    TG_MTPROTO_BAN_SEND_VOICES | TG_MTPROTO_BAN_SEND_AUDIOS,
    TG_MTPROTO_BAN_SEND_STICKERS | TG_MTPROTO_BAN_SEND_GIFS |
        TG_MTPROTO_BAN_SEND_GAMES | TG_MTPROTO_BAN_SEND_INLINE,
    TG_MTPROTO_BAN_SEND_POLLS,
    TG_MTPROTO_BAN_EMBED_LINKS,
    TG_MTPROTO_BAN_INVITE_USERS,
    TG_MTPROTO_BAN_PIN_MESSAGES,
    TG_MTPROTO_BAN_CHANGE_INFO,
    TG_MTPROTO_BAN_MANAGE_TOPICS
};

const char *tg_gui_frontend_right_name(int k)
{
    switch (k) {
    case 0: return TG_STR(MSG_W_R_TEXT);
    case 1: return TG_STR(MSG_W_R_PHOTOS);
    case 2: return TG_STR(MSG_W_R_VIDEOS);
    case 3: return TG_STR(MSG_W_R_FILES);
    case 4: return TG_STR(MSG_W_R_VOICE);
    case 5: return TG_STR(MSG_W_R_STICKERS);
    case 6: return TG_STR(MSG_W_R_POLLS);
    case 7: return TG_STR(MSG_W_R_LINKS);
    case 8: return TG_STR(MSG_W_A_INVITE);
    case 9: return TG_STR(MSG_W_A_PIN);
    case 10: return TG_STR(MSG_W_A_INFO);
    default: return TG_STR(MSG_W_A_TOPICS);
    }
}

int tg_gui_frontend_rights_on(unsigned long lost, int count, int *on)
{
    int k;

    for (k = 0; k < count; ++k) {
        on[k] = (lost & tg_gui_frontend_rights[k]) == 0UL;
        if (k < TG_GUI_RIGHTS_SEND) {
            /* send_messages, send_media: the old way of taking all of it */
            on[k] = on[k] && (lost & TG_MTPROTO_BAN_SEND_MESSAGES) == 0UL &&
                    (k == 0 || k == 7 ||
                     (lost & TG_MTPROTO_BAN_SEND_MEDIA) == 0UL);
        }
    }
    return count;
}

unsigned long tg_gui_frontend_rights_lost(const int *on, int count,
                                          unsigned long lost)
{
    unsigned long shown = TG_MTPROTO_BAN_SEND_MESSAGES |
                          TG_MTPROTO_BAN_SEND_MEDIA;
    unsigned long out = 0UL;
    int k;

    for (k = 0; k < count; ++k) {
        shown |= tg_gui_frontend_rights[k];
        if (!on[k]) {
            out |= tg_gui_frontend_rights[k];
        }
    }
    if (on[1] + on[2] + on[3] + on[4] + on[5] + on[6] == 0) {
        out |= TG_MTPROTO_BAN_SEND_MEDIA; /* no media at all */
        if (!on[0] && !on[7]) {
            out |= TG_MTPROTO_BAN_SEND_MESSAGES; /* only reading */
        }
    }
    return out | (lost & ~shown);
}

/* What a refused change of a group's name, description or picture means,
   on the status line. */
void tg_gui_frontend_chat_refusal(char *said, unsigned long size, int rc,
                                  const char *why)
{
    if (rc == -2 && strcmp(why, "CHAT_NOT_MODIFIED") == 0) {
        tg_gui_frontend_copy(said, size, TG_STR(MSG_ST_NOTHING_CHANGED));
    } else if (rc == -2 && (strcmp(why, "CHAT_ADMIN_REQUIRED") == 0 ||
                            strcmp(why, "RIGHT_FORBIDDEN") == 0)) {
        tg_gui_frontend_copy(said, size,
                             TG_STR(MSG_ST_ONLY_AN_ADMIN_MAY_CHANGE));
    } else if (rc == -2 && strcmp(why, "CHAT_ABOUT_TOO_LONG") == 0) {
        tg_gui_frontend_copy(said, size, TG_STR(MSG_ST_DESCRIPTION_TOO_LONG));
    } else if (rc == -2) {
        tg_locale_format(said, size, TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                         why);
    } else {
        tg_gui_frontend_copy(said, size,
                             TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

/* A duration of slow mode or auto-delete, as the settings show it. */
void tg_gui_frontend_seconds(char *out, unsigned long size, unsigned long s)
{
    if (s == 0UL) {
        tg_gui_frontend_copy(out, size, TG_STR(MSG_W_V_OFF));
    } else if (s == 86400UL) {
        tg_gui_frontend_copy(out, size, TG_STR(MSG_W_V_ONE_DAY));
    } else if (s == 604800UL) {
        tg_gui_frontend_copy(out, size, TG_STR(MSG_W_V_ONE_WEEK));
    } else if (s == 2678400UL) {
        tg_gui_frontend_copy(out, size, TG_STR(MSG_W_V_ONE_MONTH));
    } else if (s % 86400UL == 0UL) {
        tg_locale_format(out, size, TG_STR(MSG_W_V_LU_DAYS), s / 86400UL);
    } else if (s % 3600UL == 0UL) {
        tg_locale_format(out, size, TG_STR(MSG_W_V_LU_H), s / 3600UL);
    } else if (s % 60UL == 0UL) {
        tg_locale_format(out, size, TG_STR(MSG_W_V_LU_MIN), s / 60UL);
    } else {
        tg_locale_format(out, size, TG_STR(MSG_W_V_LU_S), s);
    }
}

/* What a refused setting means on the status line. */
void tg_gui_frontend_setting_refusal(char *said, unsigned long size, int rc,
                                     const char *why)
{
    if (rc == 3 || (rc == -2 && (strcmp(why, "USERNAME_OCCUPIED") == 0 ||
                                 strcmp(why, "USERNAME_INVALID") == 0 ||
                                 strcmp(why, "USERNAME_PURCHASE_AVAILABLE") ==
                                     0))) {
        tg_gui_frontend_copy(said, size, TG_STR(MSG_ST_LINK_TAKEN));
    } else if (rc == -2 &&
               strcmp(why, "CHANNELS_ADMIN_PUBLIC_TOO_MUCH") == 0) {
        tg_gui_frontend_copy(said, size,
                             TG_STR(MSG_ST_TOO_MANY_PUBLIC_LINKS));
    } else {
        tg_gui_frontend_chat_refusal(said, size, rc, why);
    }
}

/* The filter switches and the channelAdminLogEventsFilter flags each
   stands for. */
static const unsigned long tg_gui_log_filter_bits[TG_GUI_LOG_FILTERS] = {
    0x7UL,     /* join, leave, invite */
    0x78UL,    /* ban, unban, kick, unkick */
    0x180UL,   /* promote, demote */
    0x200UL,   /* info */
    0x400UL,   /* settings */
    0x800UL,   /* pinned */
    0x1000UL,  /* edit */
    0x2000UL,  /* delete */
    0x8000UL,  /* invites */
    0x4000UL,  /* group calls */
    0x70000UL  /* send, forums, subscriptions */
};

const char *tg_gui_frontend_log_filter(int k, unsigned long *bits)
{
    *bits = tg_gui_log_filter_bits[k];
    switch (k) {
    case 0: return TG_STR(MSG_W_LOG_F_JOIN);
    case 1: return TG_STR(MSG_W_LOG_F_BANS);
    case 2: return TG_STR(MSG_W_LOG_F_ADMINS);
    case 3: return TG_STR(MSG_W_LOG_F_INFO);
    case 4: return TG_STR(MSG_W_LOG_F_SETTINGS);
    case 5: return TG_STR(MSG_W_LOG_F_PINNED);
    case 6: return TG_STR(MSG_W_LOG_F_EDITED);
    case 7: return TG_STR(MSG_W_LOG_F_DELETED);
    case 8: return TG_STR(MSG_W_LOG_F_INVITES);
    case 9: return TG_STR(MSG_W_LOG_F_CALLS);
    default: return TG_STR(MSG_W_LOG_F_OTHER);
    }
}

/* A person the page names, as the window shows names. */
void tg_gui_frontend_log_name(char *out, unsigned long size,
                              unsigned long hi, unsigned long lo)
{
    const char *utf8 = tg_gui_session_admin_name(hi, lo);

    if (utf8[0] == '\0') {
        tg_gui_frontend_copy(out, size, TG_STR(MSG_W_E_SOMEONE));
        return;
    }
    tg_gui_driver_text_from_utf8(out, (unsigned long)size, utf8);
}

/* What an event did, after the name of who did it. */
void tg_gui_frontend_log_what(char *out, unsigned long size,
                              const tg_mtproto_admin_event *e)
{
    static char text[96];
    static char whom[64];
    const char *with = 0;  /* a format with %s */
    const char *plain = 0; /* a text as it is */
    const char *arg = text;
    int on = e->on;

    tg_gui_driver_text_from_utf8(text, sizeof(text), e->text);
    tg_gui_frontend_log_name(whom, sizeof(whom), e->target_hi, e->target_lo);
    switch (e->action) {
    case 0xe6dfb825UL: with = TG_STR(MSG_W_E_TITLE_S); break;
    case 0x55188a2eUL: plain = TG_STR(MSG_W_E_ABOUT); break;
    case 0x6a4afc38UL:
        if (text[0] != '\0') {
            with = TG_STR(MSG_W_E_LINK_S);
        } else {
            plain = TG_STR(MSG_W_E_LINK_OFF);
        }
        break;
    case 0xf04fb3a9UL: plain = TG_STR(MSG_W_E_LINKS); break;
    case 0x434bd2afUL:
        plain = on ? TG_STR(MSG_W_E_PHOTO) : TG_STR(MSG_W_E_PHOTO_OFF);
        break;
    case 0x1b7907aeUL:
        plain = on ? TG_STR(MSG_W_E_INVITES_ON) : TG_STR(MSG_W_E_INVITES_OFF);
        break;
    case 0x26ae0971UL:
        plain = on ? TG_STR(MSG_W_E_SIGN_ON) : TG_STR(MSG_W_E_SIGN_OFF);
        break;
    case 0xe9e82c18UL:
        with = on ? TG_STR(MSG_W_E_PIN_S) : TG_STR(MSG_W_E_UNPIN_S);
        break;
    case 0x709b2405UL: with = TG_STR(MSG_W_E_EDIT_S); break;
    case 0x42e047bbUL: with = TG_STR(MSG_W_E_DELETE_S); break;
    case 0x183040d3UL: plain = TG_STR(MSG_W_E_JOINED); break;
    case 0xf89777f2UL: plain = TG_STR(MSG_W_E_LEFT); break;
    case 0xe31c34d8UL: with = TG_STR(MSG_W_E_ADDED_S); arg = whom; break;
    case 0x5806b4ecUL: /* EditRank: the member's title, given or taken */
        if (text[0] != '\0') {
            tg_locale_format(out, size, TG_STR(MSG_W_E_RANK_SS), whom, text);
            return;
        }
        with = TG_STR(MSG_W_E_RANK_OFF_S);
        arg = whom;
        break;
    case 0xe6d83d7eUL: /* ToggleBan: by the roles before and after */
        arg = whom;
        with = e->after == TG_MTPROTO_ROLE_REMOVED
                   ? TG_STR(MSG_W_E_REMOVED_S)
               : e->after == TG_MTPROTO_ROLE_RESTRICTED
                   ? TG_STR(MSG_W_E_RESTRICTED_S)
               : e->before == TG_MTPROTO_ROLE_REMOVED
                   ? TG_STR(MSG_W_E_LET_BACK_S)
                   : TG_STR(MSG_W_E_UNRESTRICTED_S);
        break;
    case 0xd5676710UL: /* ToggleAdmin */
        arg = whom;
        with = (e->after == TG_MTPROTO_ROLE_ADMIN ||
                e->after == TG_MTPROTO_ROLE_OWNER)
                   ? ((e->before == TG_MTPROTO_ROLE_ADMIN ||
                       e->before == TG_MTPROTO_ROLE_OWNER)
                          ? TG_STR(MSG_W_E_RIGHTS_S)
                          : TG_STR(MSG_W_E_PROMOTED_S))
                   : TG_STR(MSG_W_E_DISMISSED_S);
        break;
    case 0x64642db3UL: with = TG_STR(MSG_W_E_SUB_S); arg = whom; break;
    case 0xb1c3caa7UL: plain = TG_STR(MSG_W_E_STICKERS); break;
    case 0x46d840abUL: plain = TG_STR(MSG_W_E_EMOJI_SET); break;
    case 0x5f5c95f1UL:
        plain = on ? TG_STR(MSG_W_E_HISTORY_HIDDEN)
                   : TG_STR(MSG_W_E_HISTORY_SHOWN);
        break;
    case 0x2df5fc0aUL: plain = TG_STR(MSG_W_E_PERMISSIONS); break;
    case 0x8f079643UL: with = TG_STR(MSG_W_E_POLL_S); break;
    case 0x050c7ac8UL: plain = TG_STR(MSG_W_E_DISCUSSION); break;
    case 0x0e6b76aeUL: plain = TG_STR(MSG_W_E_LOCATION); break;
    case 0x53909779UL:
    case 0x6e941a38UL:
        if (e->after <= 0L) {
            plain = e->action == 0x53909779UL ? TG_STR(MSG_W_E_SLOW_OFF)
                                              : TG_STR(MSG_W_E_TTL_OFF);
        } else {
            tg_gui_frontend_seconds(text, sizeof(text),
                                       (unsigned long)e->after);
            with = e->action == 0x53909779UL ? TG_STR(MSG_W_E_SLOW_S)
                                             : TG_STR(MSG_W_E_TTL_S);
        }
        break;
    case 0x23209745UL: plain = TG_STR(MSG_W_E_CALL_START); break;
    case 0xdb9f9140UL: plain = TG_STR(MSG_W_E_CALL_END); break;
    case 0xf92424d2UL: with = TG_STR(MSG_W_E_CALL_MUTE_S); arg = whom; break;
    case 0xe64429c0UL:
        with = TG_STR(MSG_W_E_CALL_UNMUTE_S);
        arg = whom;
        break;
    case 0x3e7f6847UL:
        with = TG_STR(MSG_W_E_CALL_VOLUME_S);
        arg = whom;
        break;
    case 0x56d6a247UL: plain = TG_STR(MSG_W_E_CALL_SETTINGS); break;
    case 0xfe9fc158UL: plain = TG_STR(MSG_W_E_JOINED_LINK); break;
    case 0x5a50fca4UL: plain = TG_STR(MSG_W_E_LINK_DELETED); break;
    case 0x410a134eUL: with = TG_STR(MSG_W_E_LINK_REVOKED_S); break;
    case 0xe90ebb59UL: plain = TG_STR(MSG_W_E_LINK_EDITED); break;
    case 0xafb6144aUL:
        with = TG_STR(MSG_W_E_JOINED_ACCEPTED_S);
        arg = whom;
        break;
    case 0xcb2ac766UL:
        plain = on ? TG_STR(MSG_W_E_NOFWD_ON) : TG_STR(MSG_W_E_NOFWD_OFF);
        break;
    case 0x278f2868UL: with = TG_STR(MSG_W_E_SENT_S); break;
    case 0xbe4e0ef8UL: plain = TG_STR(MSG_W_E_REACTIONS); break;
    case 0x02cc6383UL:
        plain = on ? TG_STR(MSG_W_E_FORUM_ON) : TG_STR(MSG_W_E_FORUM_OFF);
        break;
    case 0x58707d28UL: with = TG_STR(MSG_W_E_TOPIC_NEW_S); break;
    case 0xf06fe208UL: with = TG_STR(MSG_W_E_TOPIC_EDIT_S); break;
    case 0xae168909UL: with = TG_STR(MSG_W_E_TOPIC_DEL_S); break;
    case 0x5d8d353bUL:
        if (on) {
            with = TG_STR(MSG_W_E_TOPIC_PIN_S);
        } else {
            plain = TG_STR(MSG_W_E_TOPIC_UNPIN);
        }
        break;
    case 0x64f36dfcUL:
        plain = on ? TG_STR(MSG_W_E_ANTISPAM_ON)
                   : TG_STR(MSG_W_E_ANTISPAM_OFF);
        break;
    case 0x5796e780UL:
    case 0x5e477b25UL: plain = TG_STR(MSG_W_E_COLOR); break;
    case 0x31bb5d52UL: plain = TG_STR(MSG_W_E_WALLPAPER); break;
    case 0x3ea9feb1UL: plain = TG_STR(MSG_W_E_STATUS); break;
    case 0x60a79c79UL:
        plain = on ? TG_STR(MSG_W_E_SIGNPROF_ON)
                   : TG_STR(MSG_W_E_SIGNPROF_OFF);
        break;
    case 0xc517f77eUL:
        plain = on ? TG_STR(MSG_W_E_AUTOTR_ON) : TG_STR(MSG_W_E_AUTOTR_OFF);
        break;
    default:
        plain = "?";
        break;
    }
    if (with != 0) {
        tg_locale_format(out, size, with, arg);
    } else {
        tg_gui_frontend_copy(out, size, plain);
    }
}
