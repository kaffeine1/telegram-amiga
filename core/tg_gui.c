/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Portable model + renderer for the native GUI line. The per-platform backend
 * supplies only metrics and draw primitives (see tg_gui.h); everything about
 * layout lives here so it can be unit-tested on the host and shared by every
 * Amiga backend. Redraw discipline (only changed rows) comes later with the
 * real window; this file establishes the full-paint geometry first.
 */

#include "tg_gui.h"
#include "tg_config.h"
#include "tg_qr.h"
#include "tg_locale.h"
#include "tg_charset.h"
#include "tg_avatar.h"
#include "tg_version.h"
#include "tg_file.h"
#include "tg_emoji_sheet.h"
#include "tg_logo_data.h"
#include "tg_text_style.h"
#include "tg_mtproto_login.h"
#include "tg_mtproto_probe.h"

#include <time.h>

#define TG_GUI_EMOJI_BUTTON_W 22 /* smiley button in the composer row */
#define TG_GUI_ATTACH_BUTTON_W 22 /* paperclip at the left of the input */
#define TG_GUI_BOT_BUTTON_W 18 /* 0.9 step 12: a bot's "/" after the clip */
/* what stands left of the typed text: the paperclip, and a bot's "/" */
#define TG_GUI_COMPOSER_LEAD(state) \
    (TG_GUI_ATTACH_BUTTON_W + ((state)->bot_menu ? TG_GUI_BOT_BUTTON_W : 0))
#define TG_GUI_INPUT_TEXT_PAD 6 /* equal air above and below the glyph block */
#include "tg_gui_session.h" /* tg_gui_log: crash-safe first-paint trail */
#include "tg_gui_driver.h"  /* the sticker panel's labels from UTF-8 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Enough wrapped lines to render a full TG_GUI_MSG_TEXT_MAX message at a narrow
   bubble width. starts[]/lengths[] are stack arrays (~lines * 16 B per paint),
   2 KB at most, fine under the launcher stack (512 KB on the 68k). Tiered
   to match the message buffer. */
#if defined(__m68k__)
#define TG_GUI_WRAP_MAX_LINES 128
#else
#define TG_GUI_WRAP_MAX_LINES 256
#endif

/* Air between the "Replying to..." strip and the composer below it (field
   request: the strip read as glued to the box). The reserved band grows by the
   same amount, so the strip rises without reaching into the transcript, and
   every consumer of the geometry -- paint, hit test, mention popup -- reads it
   from here. */
#define TG_GUI_REPLY_LIFT 3

/* Custom-drawn vertical scrollbar geometry (no GadTools propgadget, so it is
   identical on every backend). TG_GUI_SCROLLBAR_W lives in tg_gui.h, shared
   with the event loop's knob hit-test. */
#define TG_GUI_SCROLLBAR_MIN_KNOB 14

/* When 0, tg_gui_paint skips the leading full-window clear so a repeated repaint
   of unchanged opaque content does not flash the window (used by the redraw-time
   measurement). Default on. */
static int tg_gui_clear_background = 1;

void tg_gui_set_background_clear(int enabled)
{
    tg_gui_clear_background = enabled ? 1 : 0;
}

static int tg_gui_photo_dither_parse(const char *value)
{
    if (value != 0 &&
        (value[0] == 'l' || value[0] == 'L') &&
        (value[1] == 'i' || value[1] == 'I')) {
        return TG_GUI_PHOTO_DITHER_LIGHT;
    }
    if (value != 0 &&
        (value[0] == 'o' || value[0] == 'O') &&
        (value[1] == 'f' || value[1] == 'F')) {
        return TG_GUI_PHOTO_DITHER_OFF;
    }
    return TG_GUI_PHOTO_DITHER_FULL;
}

static unsigned long tg_gui_photo_cache_limit_parse(const char *value)
{
    unsigned long parsed;
    const char *tail;

    if (value != 0 && strncmp(value, "unlimited", 9UL) == 0 &&
        (value[9] == '\0' || value[9] == '\r' || value[9] == '\n')) {
        return TG_GUI_PHOTO_CACHE_UNLIMITED_MB;
    }
    parsed = 0UL;
    tail = value;
    while (tail != 0 && *tail >= '0' && *tail <= '9') {
        parsed = parsed * 10UL + (unsigned long)(*tail - '0');
        ++tail;
    }
    if (tail == value ||
        (tail != 0 && *tail != '\0' && *tail != '\r' && *tail != '\n')) {
        return TG_GUI_PHOTO_CACHE_DEFAULT_MB;
    }
    if (parsed == 10UL || parsed == 50UL || parsed == 200UL) {
        return parsed;
    }
#if defined(TG_GUI_DEVICES_APART)
    if (parsed == 25UL || parsed == 100UL || parsed == 250UL ||
        parsed == 500UL) {
        return parsed;
    }
#endif
    return TG_GUI_PHOTO_CACHE_DEFAULT_MB;
}

static int tg_gui_photo_pref_word(const char *value, const char *word)
{
    unsigned long i;

    if (value == 0 || word == 0) {
        return 0;
    }
    i = 0UL;
    while (word[i] != '\0' && value[i] != '\0') {
        char actual;
        char expected;

        actual = value[i];
        expected = word[i];
        if (actual >= 'A' && actual <= 'Z') {
            actual = (char)(actual - 'A' + 'a');
        }
        if (expected >= 'A' && expected <= 'Z') {
            expected = (char)(expected - 'A' + 'a');
        }
        if (actual != expected) {
            return 0;
        }
        ++i;
    }
    return word[i] == '\0' &&
           (value[i] == '\0' || value[i] == '\r' || value[i] == '\n');
}

void tg_gui_photo_preferences_load(const char *path, int *inline_photos,
                                   int *inline_photos_explicit,
                                   int *photo_dither,
                                   unsigned long *photo_cache_limit_mb)
{
    tg_gui_photo_preferences_load_full(path, inline_photos,
                                       inline_photos_explicit, photo_dither,
                                       photo_cache_limit_mb, 0);
}

void tg_gui_photo_preferences_load_full(const char *path, int *inline_photos,
                                        int *inline_photos_explicit,
                                        int *photo_dither,
                                        unsigned long *photo_cache_limit_mb,
                                        int *photo_full_size)
{
    FILE *file;
    char value[64];
    int enabled;
    int explicit_choice;
    int dither;
    unsigned long cache_limit;
    int full_size;
    int first_line;

    enabled = 1;
    explicit_choice = 0;
    dither = TG_GUI_PHOTO_DITHER_FULL;
    cache_limit = TG_GUI_PHOTO_CACHE_DEFAULT_MB;
    full_size = 0;
    file = (path != 0 && path[0] != '\0') ? fopen(path, "rb") : 0;
    if (file != 0) {
        first_line = 1;
        while (fgets(value, sizeof(value), file) != 0) {
            if (first_line && tg_gui_photo_pref_word(value, "on")) {
                enabled = 1;
                explicit_choice = 1;
            } else if (first_line && tg_gui_photo_pref_word(value, "off")) {
                enabled = 0;
                explicit_choice = 1;
            } else if (strncmp(value, "dither=", 7UL) == 0) {
                dither = tg_gui_photo_dither_parse(value + 7);
            } else if (strncmp(value, "cache_limit=", 12UL) == 0) {
                cache_limit = tg_gui_photo_cache_limit_parse(value + 12);
            } else if (strncmp(value, "full_size=", 10UL) == 0) {
                full_size = tg_gui_photo_pref_word(value + 10, "on");
            }
            first_line = 0;
        }
        fclose(file);
    }
    if (inline_photos != 0) {
        *inline_photos = enabled;
    }
    if (inline_photos_explicit != 0) {
        *inline_photos_explicit = explicit_choice;
    }
    if (photo_dither != 0) {
        *photo_dither = dither;
    }
    if (photo_cache_limit_mb != 0) {
        *photo_cache_limit_mb = cache_limit;
    }
    if (photo_full_size != 0) {
        *photo_full_size = full_size;
    }
}

int tg_gui_photo_preferences_save(const char *path, int inline_photos,
                                  int inline_photos_explicit,
                                  int photo_dither,
                                  unsigned long photo_cache_limit_mb)
{
    int full_size = 0;

    tg_gui_photo_preferences_load_full(path, 0, 0, 0, 0, &full_size);
    return tg_gui_photo_preferences_save_full(
        path, inline_photos, inline_photos_explicit, photo_dither,
        photo_cache_limit_mb, full_size);
}

int tg_gui_photo_preferences_save_full(const char *path, int inline_photos,
                                       int inline_photos_explicit,
                                       int photo_dither,
                                       unsigned long photo_cache_limit_mb,
                                       int photo_full_size)
{
    FILE *file;
    char tmp[288];
    unsigned long length;
    const char *dither;
    char cache_limit[32];
    int failed;

    if (path == 0 || path[0] == '\0') {
        return 1;
    }
    length = (unsigned long)strlen(path);
    if (length + 5UL >= sizeof(tmp)) {
        return 1;
    }
    memcpy(tmp, path, length);
    memcpy(tmp + length, ".tmp", 5UL);
    file = tg_file_fopen_replace(tmp, "wb");
    if (file == 0) {
        return 1;
    }
    dither = photo_dither == TG_GUI_PHOTO_DITHER_LIGHT ? "light" :
              photo_dither == TG_GUI_PHOTO_DITHER_OFF ? "off" : "full";
    if (photo_cache_limit_mb == TG_GUI_PHOTO_CACHE_UNLIMITED_MB) {
        strcpy(cache_limit, "unlimited");
    } else {
        sprintf(cache_limit, "%lu", photo_cache_limit_mb);
    }
    failed = fputs(inline_photos_explicit
                       ? (inline_photos ? "on\n" : "off\n")
                       : "auto\n",
                   file) == EOF ||
             fputs("dither=", file) == EOF || fputs(dither, file) == EOF ||
             fputc('\n', file) == EOF ||
             fputs("cache_limit=", file) == EOF ||
             fputs(cache_limit, file) == EOF || fputc('\n', file) == EOF ||
             fputs(photo_full_size ? "full_size=on\n" : "full_size=off\n",
                   file) == EOF;
    if (fclose(file) != 0) {
        failed = 1;
    }
    if (failed) {
        (void)remove(tmp);
        return 1;
    }
    (void)remove(path);
    if (rename(tmp, path) != 0) {
        (void)remove(tmp);
        return 1;
    }
    return 0;
}

int tg_gui_inline_photos_load(const char *path)
{
    int enabled;

    tg_gui_photo_preferences_load(path, &enabled, 0, 0, 0);
    return enabled;
}

int tg_gui_inline_photos_save(const char *path, int enabled)
{
    int dither;
    unsigned long cache_limit;

    tg_gui_photo_preferences_load(path, 0, 0, &dither, &cache_limit);
    return tg_gui_photo_preferences_save(path, enabled, 1, dither,
                                         cache_limit);
}

int tg_gui_graphics_resolve(int explicit_choice, int explicit_value,
                            int classic_amiga, int cpu_at_least_040, int has_rtg)
{
    if (explicit_choice) {
        return explicit_value ? 1 : 0;
    }
    if (classic_amiga && (!cpu_at_least_040 || !has_rtg)) {
        return 0;
    }
    return 1;
}

void tg_gui_graphics_preferences_resolve(tg_gui_state *state, int classic_amiga,
                                        int cpu_at_least_040, int has_rtg)
{
    if (state == 0) {
        return;
    }
    /* Sampled once, like the defaults: a reopened window keeps it. */
    if (state->graphics_auto == 0) {
        state->graphics_auto = tg_gui_graphics_resolve(
            0, 0, classic_amiga, cpu_at_least_040, has_rtg) ? 2 : 1;
    }
    if (!state->inline_photos_default_resolved) {
        state->inline_photos = tg_gui_graphics_resolve(
            state->inline_photos_explicit, state->inline_photos,
            classic_amiga, cpu_at_least_040, has_rtg);
        state->inline_photos_default_resolved = 1;
    }
    if (!state->emoji_default_resolved) {
        state->emoji_enabled = tg_gui_graphics_resolve(
            state->emoji_explicit, state->emoji_enabled,
            classic_amiga, cpu_at_least_040, has_rtg);
        state->emoji_default_resolved = 1;
    }
    if (!state->avatars_default_resolved) {
        state->avatars_enabled = tg_gui_graphics_resolve(
            state->avatars_explicit, state->avatars_enabled,
            classic_amiga, cpu_at_least_040, has_rtg);
        state->avatars_default_resolved = 1;
    }
    if (!state->notify_default_resolved) {
        /* The pop-up with the text where the machine draws it at ease;
           the count in the title on a classic Amiga below the 68040 or
           without RTG. A mode the user picked stays. */
        if (!state->notify_explicit) {
            state->notify_mode =
                tg_gui_graphics_resolve(0, 0, classic_amiga,
                                        cpu_at_least_040, has_rtg)
                    ? TG_GUI_NOTIFY_POPUP_TEXT
                    : TG_GUI_NOTIFY_TITLE;
        }
        state->notify_default_resolved = 1;
    }
    /* Sticker pictures need the processor, not the screen: a datatype
       reads each one, in seconds on a classic Amiga below the 68040,
       where they stay off until asked for. */
    if (state->stickers_auto == 0) {
        state->stickers_auto = (classic_amiga && !cpu_at_least_040) ? 1 : 2;
    }
    if (!state->stickers_default_resolved) {
        if (!state->stickers_explicit) {
            state->stickers = state->stickers_auto == 2;
        }
        state->stickers_default_resolved = 1;
    }
    if (!state->emoji_enabled) {
        tg_gui_emoji_close(state);
    }
}

void tg_gui_avatar_preferences_load(const char *path, int *enabled,
                                    int *explicit_choice)
{
    tg_gui_photo_preferences_load(path, enabled, explicit_choice, 0, 0);
}

int tg_gui_avatar_preferences_save_choice(const char *path, int enabled,
                                          int explicit_choice)
{
    /* The emoji writer only knows the one on/off/auto line. */
    return tg_gui_emoji_preferences_save_choice(path, enabled,
                                                explicit_choice);
}

void tg_gui_emoji_preferences_load(const char *path, int *enabled,
                                   int *explicit_choice)
{
    /* The same on/off/auto first line, in a separate preference file. */
    tg_gui_photo_preferences_load(path, enabled, explicit_choice, 0, 0);
}

int tg_gui_emoji_preferences_save(const char *path, int enabled)
{
    return tg_gui_emoji_preferences_save_choice(path, enabled, 1);
}

int tg_gui_emoji_preferences_save_choice(const char *path, int enabled,
                                         int explicit_choice)
{
    FILE *file;
    char tmp[288];
    unsigned long length;
    int failed;

    if (path == 0 || path[0] == '\0') {
        return 1;
    }
    length = (unsigned long)strlen(path);
    if (length + 5UL >= sizeof(tmp)) {
        return 1;
    }
    memcpy(tmp, path, length);
    memcpy(tmp + length, ".tmp", 5UL);
    file = tg_file_fopen_replace(tmp, "wb");
    if (file == 0) {
        return 1;
    }
    failed = fputs(!explicit_choice ? "auto\n" : enabled ? "on\n" : "off\n",
                   file) == EOF;
    if (fclose(file) != 0) {
        failed = 1;
    }
    if (failed) {
        (void)remove(tmp);
        return 1;
    }
    (void)remove(path);
    if (rename(tmp, path) != 0) {
        (void)remove(tmp);
        return 1;
    }
    return 0;
}

void tg_gui_player_load(const char *path, char *out, unsigned long size)
{
    FILE *file;
    unsigned long n;

    if (out == 0 || size == 0UL) {
        return;
    }
    out[0] = '\0';
    if (path == 0 || (file = fopen(path, "rb")) == 0) {
        return;
    }
    if (fgets(out, (int)size, file) == 0) {
        out[0] = '\0';
    }
    fclose(file);
    n = (unsigned long)strlen(out);
    while (n > 0UL && (out[n - 1UL] == '\n' || out[n - 1UL] == '\r' ||
                       out[n - 1UL] == ' ')) {
        out[--n] = '\0';
    }
}

int tg_gui_player_save(const char *path, const char *player)
{
    FILE *file;
    int failed;

    if (path == 0 || path[0] == '\0') {
        return 1;
    }
    if (player == 0 || player[0] == '\0') {
        (void)remove(path);
        return 0;
    }
    file = tg_file_fopen_replace(path, "wb");
    if (file == 0) {
        return 1;
    }
    failed = fputs(player, file) == EOF || fputc('\n', file) == EOF;
    if (fclose(file) != 0) {
        failed = 1;
    }
    return failed;
}

const char *tg_gui_arexx_event_file(int event)
{
    return event == TG_GUI_AREXX_START    ? "data/telegram-arexx-start.txt"
           : event == TG_GUI_AREXX_QUIT   ? "data/telegram-arexx-quit.txt"
           : event == TG_GUI_AREXX_ONLINE ? "data/telegram-arexx-online.txt"
                                          : "data/telegram-arexx-offline.txt";
}

const char *tg_gui_arexx_event_word(int event)
{
    return event == TG_GUI_AREXX_START    ? "START"
           : event == TG_GUI_AREXX_QUIT   ? "QUIT"
           : event == TG_GUI_AREXX_ONLINE ? "ONLINE"
                                          : "OFFLINE";
}

int tg_gui_arexx_event_due(int *watch, int in_chats, int session_open,
                           unsigned long link_failures)
{
    /* *watch: 0 not started, 1 connected, 2 the connection was lost */
    int started = *watch == 0;

    if (!in_chats) {
        if (!started) {
            *watch = 1; /* a new login is no connection come back */
        }
        return -1;
    }
    if (!session_open || link_failures >= 2UL) {
        int had = *watch == 1; /* started without one, none was lost */

        *watch = 2;
        if (had) {
            return TG_GUI_AREXX_OFFLINE;
        }
    } else if (started) {
        *watch = 1;
    } else if (*watch == 2 && link_failures == 0UL) {
        *watch = 1;
        return TG_GUI_AREXX_ONLINE;
    }
    return started ? TG_GUI_AREXX_START : -1;
}

int tg_gui_player_command(char *out, unsigned long size, const char *player,
                          const char *file)
{
    const char *names[2];
    unsigned long o = 0UL;
    int k;

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    if (player == 0 || player[0] == '\0' || file == 0 || file[0] == '\0') {
        return 0;
    }
    names[0] = player;
    names[1] = file;
    for (k = 0; k < 2; ++k) {
        const char *p;

        if (o + 3UL >= size) {
            out[0] = '\0';
            return 0;
        }
        if (k == 1) {
            out[o++] = ' ';
        }
        out[o++] = '"';
        for (p = names[k]; *p != '\0'; ++p) {
            if (*p == '"' || *p == '\n' || *p == '\r' || *p == '*') {
                out[0] = '\0';
                return 0; /* '*' is AmigaDOS's escape inside quotes */
            }
            if (o + 2UL >= size) {
                out[0] = '\0';
                return 0;
            }
            out[o++] = *p;
        }
        out[o++] = '"';
    }
    out[o] = '\0';
    return 1;
}

unsigned int tg_gui_popup_font_size(unsigned int base, unsigned int height)
{
    unsigned int want;
    unsigned int by_screen;

    if (base == 0U) {
        base = 8U;
    }
    want = base + (base + 3U) / 4U;
    by_screen = (unsigned int)(((unsigned long)height * 19UL) / 1000UL);
    if (by_screen > want) {
        want = by_screen;
    }
    if (want > base * 2U) {
        want = base * 2U;
    }
    if (want > 40U) {
        want = 40U;
    }
    return want;
}

void tg_gui_notify_ring_note(tg_gui_state *state, unsigned long constructor,
                              unsigned long peer_hi, unsigned long peer_lo,
                              int silent, int is_out, unsigned long now)
{
    int i;
    int free_slot;

    if (state == 0 || silent || is_out || !state->notify_beep ||
        state->notify_mode == TG_GUI_NOTIFY_OFF) {
        return;
    }
    free_slot = -1;
    for (i = 0; i < TG_GUI_RING_PEERS; ++i) {
        tg_gui_ring_peer *slot = &state->notify_rings[i];

        if (slot->peer_constructor == constructor &&
            slot->peer_hi == peer_hi && slot->peer_lo == peer_lo) {
            slot->pending = 1;
            return;
        }
        if (free_slot < 0 && (slot->peer_constructor == 0UL ||
            (!slot->pending && now >= slot->last_ring &&
             now - slot->last_ring >= state->notify_quiet))) {
            free_slot = i;
        }
    }
    if (free_slot >= 0) {
        tg_gui_ring_peer *slot = &state->notify_rings[free_slot];

        memset(slot, 0, sizeof(*slot));
        slot->peer_constructor = constructor;
        slot->peer_hi = peer_hi;
        slot->peer_lo = peer_lo;
        slot->pending = 1;
    }
}

int tg_gui_notify_ring_take(tg_gui_state *state, unsigned long server_now,
                             unsigned long local_now)
{
    return tg_gui_notify_ring_take_sound(state, server_now, local_now, 0, 0UL);
}

int tg_gui_notify_ring_take_sound(tg_gui_state *state, unsigned long server_now,
                                   unsigned long local_now, char *sound,
                                   unsigned long sound_size)
{
    int i;

    if (sound != 0 && sound_size != 0UL) {
        sound[0] = '\0';
    }
    if (state == 0) {
        return 0;
    }
    for (i = 0; i < TG_GUI_RING_PEERS; ++i) {
        tg_gui_ring_peer *slot = &state->notify_rings[i];
        tg_mtproto_peer_notify_settings settings;
        tg_gui_notify_override value;
        int sel;
        int open_in_front;

        if (!slot->pending) {
            /* Reuse only expired history, never a recent chat's quiet spell. */
            if (slot->last_ring != 0UL && local_now >= slot->last_ring &&
                local_now - slot->last_ring >= state->notify_quiet) {
                memset(slot, 0, sizeof(*slot));
            }
            continue;
        }
        slot->pending = 0;
        sel = state->selected_chat;
        open_in_front = !state->notify_away && !state->in_search &&
                        sel >= 0 && sel < state->chat_count &&
                        state->chats[sel].peer_id_hi == slot->peer_hi &&
                        state->chats[sel].peer_id_lo == slot->peer_lo;
        tg_mtproto_peer_notify_get(slot->peer_constructor, slot->peer_hi,
                                    slot->peer_lo, &settings);
        tg_gui_notify_override_get(state->notify_override_path, slot->peer_hi,
                                    slot->peer_lo, &value);
        if (value.choice == TG_GUI_NOTIFY_RING) {
            /* asked to ring here: only a word of its own silences it */
            if ((settings.own & 1U) == 0U) {
                settings.mute_until = 0UL;
            }
            if (settings.valid && (settings.own & 2U) == 0U) {
                settings.silent = 0;
            }
        }
        if (state->notify_beep && state->notify_mode != TG_GUI_NOTIFY_OFF &&
            tg_gui_notify_should_ring(slot->peer_constructor,
                                       settings.mute_until, settings.silent,
                                       value.choice, 0, 0, open_in_front,
                                       server_now, local_now, slot->last_ring,
                                       state->notify_quiet)) {
            const char *path = tg_notify_sound_choice(1, value.sound,
                                                       state->notify_sound);
            unsigned long n = (unsigned long)strlen(path);

            if (sound != 0 && n < sound_size) {
                memcpy(sound, path, n + 1UL);
            }
            slot->last_ring = local_now;
            return 1;
        }
        if (slot->last_ring == 0UL) {
            memset(slot, 0, sizeof(*slot));
        }
    }
    return 0;
}

void tg_gui_notify_count(tg_gui_state *state, unsigned long peer_hi,
                         unsigned long peer_lo)
{
    int i;

    if (state == 0) {
        return;
    }
    for (i = 0; i < state->notify_peer_count; ++i) {
        if (state->notify_peers[i].peer_hi == peer_hi &&
            state->notify_peers[i].peer_lo == peer_lo) {
            state->notify_peers[i].count += 1;
            return;
        }
    }
    if (state->notify_peer_count < TG_GUI_NOTIFY_PEERS) {
        tg_gui_notify_peer *slot;

        slot = &state->notify_peers[state->notify_peer_count++];
        slot->peer_hi = peer_hi;
        slot->peer_lo = peer_lo;
        slot->count = 1;
        return;
    }
    state->notify_overflow += 1;
}

void tg_gui_notify_seen(tg_gui_state *state, unsigned long peer_hi,
                        unsigned long peer_lo)
{
    int i;

    if (state == 0) {
        return;
    }
    /* Overflow has no chat to wait for: opening any chat clears it. */
    state->notify_overflow = 0;
    for (i = 0; i < state->notify_peer_count; ++i) {
        if (state->notify_peers[i].peer_hi == peer_hi &&
            state->notify_peers[i].peer_lo == peer_lo) {
            state->notify_peer_count -= 1;
            state->notify_peers[i] =
                state->notify_peers[state->notify_peer_count];
            return;
        }
    }
}

int tg_gui_notify_cap(tg_gui_state *state, unsigned long peer_hi,
                      unsigned long peer_lo, int unread)
{
    int i;

    if (state == 0) {
        return 0;
    }
    for (i = 0; i < state->notify_peer_count; ++i) {
        if (state->notify_peers[i].peer_hi == peer_hi &&
            state->notify_peers[i].peer_lo == peer_lo) {
            if (unread <= 0) {
                state->notify_peer_count -= 1;
                state->notify_peers[i] =
                    state->notify_peers[state->notify_peer_count];
                return 1;
            }
            if (state->notify_peers[i].count > unread) {
                state->notify_peers[i].count = unread;
                return 1;
            }
            return 0;
        }
    }
    return 0;
}

int tg_gui_notify_total(const tg_gui_state *state)
{
    int total;
    int i;

    if (state == 0) {
        return 0;
    }
    total = state->notify_overflow;
    for (i = 0; i < state->notify_peer_count; ++i) {
        total += state->notify_peers[i].count;
    }
    return total;
}

int tg_gui_notify_count_for(const tg_gui_state *state, unsigned long peer_hi,
                            unsigned long peer_lo)
{
    int i;

    if (state == 0) {
        return 0;
    }
    for (i = 0; i < state->notify_peer_count; ++i) {
        if (state->notify_peers[i].peer_hi == peer_hi &&
            state->notify_peers[i].peer_lo == peer_lo) {
            return state->notify_peers[i].count;
        }
    }
    return 0;
}

static void tg_gui_notify_label(const tg_gui_state *state, const char *base,
                                const char *suffix, char *out,
                                unsigned long size)
{
    int total;
    unsigned long length;
    char count[32];

    if (out == 0 || size == 0UL) {
        return;
    }
    length = (unsigned long)strlen(base);
    if (length >= size) {
        length = size - 1UL;
    }
    memcpy(out, base, length);
    out[length] = '\0';
    total = tg_gui_notify_total(state);
    if (state == 0 || state->notify_mode == TG_GUI_NOTIFY_OFF || total <= 0) {
        return;
    }
    if (total > 999) {
        total = 999;
    }
    sprintf(count, " (%d%.8s)", total, suffix);
    if (length + (unsigned long)strlen(count) < size) {
        strcpy(out + length, count);
    }
}

void tg_gui_notify_title(const tg_gui_state *state, char *out,
                         unsigned long size)
{
    tg_gui_notify_label(state, TG_APP_TITLE,
                        tg_gui_notify_total(state) == 1
                            ? TG_STR(MSG_G_TITLE_NEW_ONE)
                            : TG_STR(MSG_G_TITLE_NEW),
                        out, size);
}

void tg_gui_notify_icon_label(const tg_gui_state *state, char *out,
                              unsigned long size)
{
    tg_gui_notify_label(state, TG_APP_NAME, "", out, size);
}

static void tg_gui_copy(char *dest, unsigned long size, const char *src);

void tg_gui_notify_popup_text(const tg_gui_state *state, char *head,
                              unsigned long head_size, char *body,
                              unsigned long body_size)
{
    char number[48];
    unsigned long length;
    int count;
    int total;

    if (head == 0 || head_size == 0UL || body == 0 || body_size == 0UL) {
        return;
    }
    head[0] = '\0';
    body[0] = '\0';
    if (state == 0) {
        return;
    }
    count = tg_gui_notify_count_for(state, state->notify_last_peer_hi,
                                    state->notify_last_peer_lo);
    total = tg_gui_notify_total(state);
    if (count < 1) {
        count = 1; /* a chat past the table still has this one */
    }
    if (count > 999) {
        count = 999;
    }
    if (total > 999) {
        total = 999;
    }
    /* The pop-up writes with plain Text(): no emoji pairs in its lines. */
    tg_gui_emoji_expand_pairs(head, head_size,
                              state->notify_last_name[0] != '\0'
                                  ? state->notify_last_name
                                  : "Telegram");
    if (state->notify_mode == TG_GUI_NOTIFY_POPUP_TEXT &&
        state->notify_last_text[0] != '\0') {
        if (count > 1) {
            sprintf(number, " (%d)", count);
            length = (unsigned long)strlen(head);
            if (length + (unsigned long)strlen(number) < head_size) {
                strcpy(head + length, number);
            }
        }
        tg_gui_emoji_expand_pairs(body, body_size, state->notify_last_text);
        return;
    }
    if (count == 1) {
        tg_gui_copy(number, sizeof(number), TG_STR(MSG_G_1_NEW_MESSAGE));
    } else {
        tg_locale_format(number, sizeof(number), TG_STR(MSG_G_D_NEW_MESSAGES), count);
    }
    if (total > count) {
        tg_locale_format(number + strlen(number),
                         sizeof(number) - strlen(number), TG_STR(MSG_G_IN_ALL),
                         total);
    }
    tg_gui_copy(body, body_size, number);
}

int tg_gui_notify_pick(const tg_gui_state *state, unsigned long *peer_hi,
                       unsigned long *peer_lo)
{
    if (state == 0 || peer_hi == 0 || peer_lo == 0) {
        return 0;
    }
    if (tg_gui_notify_count_for(state, state->notify_last_peer_hi,
                                state->notify_last_peer_lo) > 0) {
        *peer_hi = state->notify_last_peer_hi;
        *peer_lo = state->notify_last_peer_lo;
        return 1;
    }
    if (state->notify_peer_count > 0) {
        *peer_hi = state->notify_peers[0].peer_hi;
        *peer_lo = state->notify_peers[0].peer_lo;
        return 1;
    }
    return 0;
}

/* A choice that matches what this machine picks on its own is saved as
   "auto", so a drawer copied to another kind of machine follows that machine:
   a fast machine's "on" made a stock A1200 open with inline photos. A choice
   against the default stays explicit and travels with the drawer. Before the
   window has sampled the machine, every choice stays explicit. */
static int tg_gui_graphics_choice_explicit(const tg_gui_state *state,
                                           int value)
{
    if (state->graphics_auto == 0) {
        return 1;
    }
    return (value ? 2 : 1) != state->graphics_auto;
}

void tg_gui_set_inline_photos(tg_gui_state *state, int enabled)
{
    if (state == 0) {
        return;
    }
    state->inline_photos = enabled ? 1 : 0;
    state->inline_photos_explicit =
        tg_gui_graphics_choice_explicit(state, state->inline_photos);
    state->inline_photos_default_resolved = 1;
}

void tg_gui_set_emoji_enabled(tg_gui_state *state, int enabled)
{
    if (state == 0) {
        return;
    }
    state->emoji_enabled = enabled ? 1 : 0;
    state->emoji_explicit =
        tg_gui_graphics_choice_explicit(state, state->emoji_enabled);
    state->emoji_default_resolved = 1;
    if (!state->emoji_enabled) {
        tg_gui_emoji_close(state);
    }
}

void tg_gui_set_avatars_enabled(tg_gui_state *state, int enabled)
{
    if (state == 0) {
        return;
    }
    state->avatars_enabled = enabled ? 1 : 0;
    state->avatars_explicit =
        tg_gui_graphics_choice_explicit(state, state->avatars_enabled);
    state->avatars_default_resolved = 1;
}

void tg_gui_set_stickers(tg_gui_state *state, int enabled)
{
    if (state == 0) {
        return;
    }
    state->stickers = enabled ? 1 : 0;
    /* Equal to what the machine picks on its own, it is "auto"; before
       the machine is sampled (0) every choice is explicit. */
    state->stickers_explicit =
        (state->stickers ? 2 : 1) != state->stickers_auto;
    state->stickers_default_resolved = 1;
}

int tg_gui_stickers_pressed(const tg_gui_state *state)
{
    return state != 0 && !(state->sticker_can && state->stickers);
}

int tg_gui_emoji_inline_size(const tg_gui_state *state, int font_height)
{
    /* Keep the sheet readable even with Topaz 8. The shared line metrics
       reserve room for this cell instead of falling back to text. */
    if (state == 0 || !state->emoji_enabled) {
        return 0;
    }
    return font_height < TG_EMOJI_GLYPH_SIZE ? TG_EMOJI_GLYPH_SIZE : font_height;
}

int tg_gui_font_line_height(const tg_gui_state *state, int font_height)
{
    int cell;

    if (font_height <= 0) {
        font_height = 8;
    }
    cell = tg_gui_emoji_inline_size(state, font_height);
    return (cell > font_height ? cell : font_height) + 2;
}

int tg_gui_font_cell_ascent(const tg_gui_state *state, int font_height,
                            int font_baseline)
{
    int cell;

    if (font_height <= 0) {
        font_height = 8;
    }
    if (font_baseline <= 0 || font_baseline > font_height) {
        font_baseline = font_height;
    }
    cell = tg_gui_font_line_height(state, font_height) - 2;
    return font_baseline + (cell - font_height) / 2;
}

static int tg_gui_photo_cache_older(const tg_gui_photo_cache_item *a,
                                    const tg_gui_photo_cache_item *b)
{
    if (a->days != b->days) {
        return a->days < b->days;
    }
    if (a->minutes != b->minutes) {
        return a->minutes < b->minutes;
    }
    return a->ticks < b->ticks;
}

unsigned long long tg_gui_photo_cache_prune_plan(
    tg_gui_photo_cache_item *items, int count,
    unsigned long long limit_bytes,
    unsigned long max_remove,
    unsigned long *remove_count)
{
    unsigned long long total;
    unsigned long planned;
    int i;

    total = 0ULL;
    planned = 0UL;
    if (remove_count != 0) {
        *remove_count = 0UL;
    }
    if (items == 0 || count <= 0) {
        return 0ULL;
    }
    for (i = 0; i < count; ++i) {
        items[i].remove = 0;
        total += (unsigned long long)items[i].bytes;
    }
    if (limit_bytes == 0ULL) {
        return total;
    }
    while (total > limit_bytes &&
           (max_remove == 0UL || planned < max_remove)) {
        int oldest;

        oldest = -1;
        for (i = 0; i < count; ++i) {
            if (items[i].remove || items[i].protected_entry) {
                continue;
            }
            if (oldest < 0 ||
                tg_gui_photo_cache_older(&items[i], &items[oldest])) {
                oldest = i;
            }
        }
        if (oldest < 0) {
            break;
        }
        items[oldest].remove = 1;
        total = (unsigned long long)items[oldest].bytes > total
                    ? 0ULL : total - (unsigned long long)items[oldest].bytes;
        ++planned;
    }
    if (remove_count != 0) {
        *remove_count = planned;
    }
    return total;
}

int tg_gui_photo_cache_clear_files(const char *const *paths, int count,
                                   unsigned long *removed_files,
                                   unsigned long *removed_bytes)
{
    unsigned long files;
    unsigned long bytes;
    int failures;
    int i;

    files = 0UL;
    bytes = 0UL;
    failures = 0;
    if (paths == 0 || count < 0) {
        return 1;
    }
    for (i = 0; i < count; ++i) {
        struct stat info;
        unsigned long size;

        if (paths[i] == 0 || paths[i][0] == '\0') {
            ++failures;
            continue;
        }
        size = stat(paths[i], &info) == 0 && info.st_size > 0
                   ? (unsigned long)info.st_size : 0UL;
        if (remove(paths[i]) == 0) {
            ++files;
            bytes += size;
        } else {
            ++failures;
        }
    }
    if (removed_files != 0) {
        *removed_files = files;
    }
    if (removed_bytes != 0) {
        *removed_bytes = bytes;
    }
    return failures;
}

int tg_gui_photo_cache_choose_slot(const int *states,
                                   const unsigned char *visible,
                                   const unsigned long *last_use,
                                   int count)
{
    int i;
    int best;
    unsigned long oldest;

    if (states == 0 || visible == 0 || last_use == 0 || count <= 0) {
        return -1;
    }
    for (i = 0; i < count; ++i) {
        if (states[i] == 0) {
            return i;
        }
    }
    best = -1;
    oldest = 0UL;
    for (i = 0; i < count; ++i) {
        if (states[i] == 2 || visible[i]) {
            continue;
        }
        if (best < 0 || last_use[i] < oldest) {
            best = i;
            oldest = last_use[i];
        }
    }
    return best;
}

void tg_gui_photo_decode_gate_reset(tg_gui_photo_decode_gate *gate)
{
    if (gate != 0) {
        memset(gate, 0, sizeof(*gate));
    }
}

int tg_gui_photo_decode_gate_acquire(tg_gui_photo_decode_gate *gate,
                                     const void *owner,
                                     unsigned long id_hi,
                                     unsigned long id_lo,
                                     int scope)
{
    if (gate == 0 || owner == 0) {
        return 0;
    }
    if (gate->owner != 0) {
        return tg_gui_photo_decode_gate_owns(
            gate, owner, id_hi, id_lo, scope);
    }
    gate->owner = owner;
    gate->id_hi = id_hi;
    gate->id_lo = id_lo;
    gate->scope = scope;
    return 1;
}

int tg_gui_photo_decode_gate_owns(const tg_gui_photo_decode_gate *gate,
                                  const void *owner,
                                  unsigned long id_hi,
                                  unsigned long id_lo,
                                  int scope)
{
    return gate != 0 && owner != 0 && gate->owner == owner &&
           gate->id_hi == id_hi && gate->id_lo == id_lo &&
           gate->scope == scope;
}

void tg_gui_photo_decode_gate_release(tg_gui_photo_decode_gate *gate,
                                      const void *owner)
{
    if (gate != 0 && owner != 0 && gate->owner == owner) {
        tg_gui_photo_decode_gate_reset(gate);
    }
}

void tg_gui_photo_pace_init(tg_gui_photo_pace *pace,
                            unsigned long minimum,
                            unsigned long initial,
                            unsigned long maximum,
                            unsigned long target_ms)
{
    if (pace == 0) {
        return;
    }
    if (minimum == 0UL) {
        minimum = 1UL;
    }
    if (maximum < minimum) {
        maximum = minimum;
    }
    if (initial < minimum) {
        initial = minimum;
    } else if (initial > maximum) {
        initial = maximum;
    }
    pace->minimum = minimum;
    pace->maximum = maximum;
    pace->budget = initial;
    pace->target_ms = target_ms != 0UL ? target_ms : 1UL;
}

int tg_gui_photo_pace_observe(tg_gui_photo_pace *pace,
                              unsigned long elapsed_ms)
{
    unsigned long next;

    if (pace == 0 || pace->minimum == 0UL ||
        pace->maximum < pace->minimum || pace->target_ms == 0UL) {
        return 0;
    }
    next = pace->budget;
    if (elapsed_ms < (pace->target_ms + 1UL) / 2UL &&
        next < pace->maximum) {
        if (next > pace->maximum / 2UL) {
            next = pace->maximum;
        } else {
            next *= 2UL;
        }
    } else if (elapsed_ms > pace->target_ms && next > pace->minimum) {
        next /= 2UL;
        if (next < pace->minimum) {
            next = pace->minimum;
        }
    }
    if (next == pace->budget) {
        return 0;
    }
    pace->budget = next;
    return 1;
}

int tg_gui_photo_preview_prepare_all(int count,
                                     tg_gui_photo_preview_prepare_fn prepare,
                                     void *context)
{
    int i;
    int ready;

    if (count <= 0 || prepare == 0) {
        return 0;
    }
    ready = 0;
    for (i = 0; i < count; ++i) {
        if (prepare(context, i)) {
            ++ready;
        }
    }
    return ready;
}

typedef struct tg_gui_photo_preview_test {
    unsigned char preview_only[6];
    int quality_commits;
} tg_gui_photo_preview_test;

#if !defined(TG_NO_SELFTEST)
static int tg_gui_photo_preview_test_prepare(void *context, int index)
{
    tg_gui_photo_preview_test *test;

    test = (tg_gui_photo_preview_test *)context;
    if (test == 0 || index < 0 || index >= 6 || test->quality_commits != 0) {
        return 0;
    }
    test->preview_only[index] = 1U;
    return 1;
}
#endif /* !TG_NO_SELFTEST */

static void tg_gui_copy(char *dest, unsigned long size, const char *src)
{
    unsigned long i;

    if (dest == 0 || size == 0UL) {
        return;
    }
    if (src == 0) {
        dest[0] = '\0';
        return;
    }
    for (i = 0UL; i + 1UL < size && src[i] != '\0'; ++i) {
        dest[i] = src[i];
    }
    dest[i] = '\0';
}

static void tg_gui_set_chat(tg_gui_chat *chat, const char *name,
                            const char *preview, const char *time,
                            const char *initials, int avatar_color, int unread)
{
    tg_gui_copy(chat->name, sizeof(chat->name), name);
    tg_gui_copy(chat->preview, sizeof(chat->preview), preview);
    tg_gui_copy(chat->time, sizeof(chat->time), time);
    tg_gui_copy(chat->initials, sizeof(chat->initials), initials);
    chat->avatar_color = avatar_color;
    chat->unread = unread;
}

static void tg_gui_set_message(tg_gui_message *message, const char *sender,
                               const char *text, const char *time,
                               int sender_color, int is_own, int is_system)
{
    tg_gui_copy(message->sender, sizeof(message->sender), sender);
    tg_gui_copy(message->text, sizeof(message->text), text);
    tg_gui_copy(message->time, sizeof(message->time), time);
    message->sender_color = sender_color;
    message->is_own = is_own;
    message->is_system = is_system;
    message->reply_text[0] = '\0'; /* demo carries no replies */
}

void tg_gui_demo_state(tg_gui_state *state)
{
    state->selected_msg = -1;
    if (state == 0) {
        return;
    }
    memset(state, 0, sizeof(*state));
    state->theme = TG_GUI_THEME_DARK;
    state->inline_photos = 1;
    state->emoji_enabled = 1;
    state->emoticon_replace = 1;
    state->emoticon_undo_at = -1;
    state->charset_choice = -1;
    state->markdown = 1;
    state->list_previews = 1;
    state->avatars_enabled = 1;
    state->photo_dither = TG_GUI_PHOTO_DITHER_FULL;
    state->photo_cache_limit_mb = TG_GUI_PHOTO_CACHE_DEFAULT_MB;

    tg_gui_set_chat(&state->chats[0], "Sviluppo AmigaIta",
                    "Tu: ottimo, la pausa-bozza ha fatto il suo", "09:20",
                    "SA", 0, 0);
    tg_gui_set_chat(&state->chats[1], "Mario Rossi", "ci vediamo domani allora",
                    "13:10", "MR", 1, 2);
    tg_gui_set_chat(&state->chats[2], "MorphOS Team",
                    "Giulia: build pronta da provare", "12:48", "MT", 2, 7);
    tg_gui_set_chat(&state->chats[3], "Anna", "perfetto, grazie mille", "11:20",
                    "A", 3, 0);
    tg_gui_set_chat(&state->chats[4], "Amiga News",
                    "Nuovo update di sistema disponibile", "ieri", "AN", 4, 0);
    state->chat_count = 5;
    state->selected_chat = 0;

    tg_gui_copy(state->title, sizeof(state->title), "Sviluppo AmigaIta");
    tg_gui_copy(state->subtitle, sizeof(state->subtitle), "group - 128 members");

    tg_gui_set_message(&state->messages[0], "Henry Out",
                       "Sul 030 a 25 MHz ora si scrive fluido, niente piu' "
                       "scatti tra un tasto e l'altro.",
                       "09:14", 1, 0, 0);
    tg_gui_set_message(&state->messages[1], "Lallo", "[Photo]", "09:16", 2,
                       0, 0);
    state->messages[1].has_photo = 1;
    state->messages[1].photo_ready = 1;
    state->messages[1].photo_only = 1;
    state->messages[1].photo_id_lo = 0x1234UL;
    state->messages[1].photo_width = 320UL;
    state->messages[1].photo_height = 180UL;
    tg_gui_set_message(&state->messages[2], "",
                       "Ottimo, allora la pausa-bozza ha fatto il suo lavoro.",
                       "09:20", 0, 1, 0);
    tg_gui_set_message(&state->messages[3], "", "Marco e' entrato nel gruppo",
                       "", 0, 0, 1);
    /* The own message carries a read receipt so the demo shows the double-check
       (the peer has read it); incoming/system rows keep no mark. */
    state->messages[2].read_state = TG_GUI_READ_SEEN;
    state->message_count = 4;

    tg_gui_copy(state->input, sizeof(state->input), "");
    tg_gui_copy(state->status, sizeof(state->status), "Connected - DC4");
}

/* Style markers have no advance, everywhere, including inside URLs. Keep
   wrapping, bubble width, selection and pointer mapping on this same rule. */
static int tg_gui_marked_width(tg_gui_backend *backend, const char *text,
                               unsigned long from, unsigned long to)
{
    unsigned long i;
    unsigned long run = from;
    int w = 0;

    for (i = from; i <= to; ++i) {
        if (i == to || TG_TEXT_IS_MARKER(text[i])) {
            if (i > run) {
                w += backend->text_width(backend, text + run, i - run);
            }
            run = i + 1UL;
        }
    }
    return w;
}

/* How many leading characters of s (len of them) fit in max_width; the first
   always counts, so a glyph wider than the line still advances. Widths only
   grow as characters are added, so a doubling probe and a binary search find
   the point a character-by-character scan finds, in a handful of
   measurements: the scan measured the line again at every character, n
   measurements of up to n characters for a line of n, and a busy chat took
   seconds to lay out on a 14 MHz 68020. */
static unsigned long tg_gui_wrap_fit(tg_gui_backend *backend, const char *s,
                                     unsigned long len, int max_width)
{
    unsigned long lo;
    unsigned long hi;
    unsigned long probe;

    if (len <= 1UL) {
        return len;
    }
    lo = 1UL;
    hi = len;
    for (probe = 8UL;; probe *= 2UL) {
        if (probe >= len) {
            probe = len;
        }
        if (tg_gui_marked_width(backend, s, 0UL, probe) > max_width) {
            hi = probe - 1UL;
            break;
        }
        lo = probe;
        if (probe == len) {
            return len;
        }
    }
    while (lo < hi) {
        unsigned long mid = lo + (hi - lo + 1UL) / 2UL;

        if (tg_gui_marked_width(backend, s, 0UL, mid) > max_width) {
            hi = mid - 1UL;
        } else {
            lo = mid;
        }
    }
    return lo;
}

/* Word-wraps text to max_width using the backend's font metrics, filling the
   starts/lengths arrays with up to max_lines segments. Returns the line count.
   Always makes progress (at least one character per line) so a glyph wider than
   max_width cannot loop forever. */
static int tg_gui_wrap(tg_gui_backend *backend, const char *text, int max_width,
                       unsigned long *starts, unsigned long *lengths,
                       int max_lines)
{
    unsigned long total;
    unsigned long i;
    unsigned long nl;
    int line;

    total = (unsigned long)strlen(text);
    i = 0UL;
    nl = 0UL;
    line = 0;
    while (line < max_lines) {
        unsigned long line_start;
        unsigned long j;
        unsigned long k;

        line_start = i;
        if (line == 0 || nl < line_start) {
            /* the end of this paragraph: an explicit line break or the end */
            nl = line_start;
            while (nl < total && text[nl] != '\n') {
                ++nl;
            }
        }
        j = line_start + tg_gui_wrap_fit(backend, text + line_start,
                                         nl - line_start, max_width);
        if (j == nl && nl < total) {
            /* Emit up to (not including) the newline, then resume AFTER it --
               so real newlines and bullet lists keep their shape, and a blank
               line between paragraphs stays a blank line. */
            starts[line] = line_start;
            lengths[line] = nl - line_start;
            ++line;
            i = nl + 1UL; /* skip the '\n' */
            if (i >= total) {
                break; /* text ended on the newline: no trailing empty line */
            }
            continue;
        }
        if (j >= total) {
            starts[line] = line_start;
            lengths[line] = total - line_start;
            ++line;
            break;
        }
        /* the last space before the first character that did not fit */
        k = j;
        while (k > line_start + 1UL && text[k - 1UL] != ' ') {
            --k;
        }
        if (k > line_start + 1UL) {
            starts[line] = line_start;
            lengths[line] = k - 1UL - line_start;
            i = k;
        } else {
            /* A forced break inside a word: never between the two bytes of an
               emoji pair, which would draw as two garbage glyphs and send as
               two stray bytes. Step back to keep the pair whole on the next
               line (a line holding just one pair still advances). */
            if (j > line_start + 1UL &&
                tg_gui_emoji_pair_at(text, total, j - 1UL, 0)) {
                --j;
            }
            starts[line] = line_start;
            lengths[line] = j - line_start;
            i = j;
        }
        ++line;
    }
    return line;
}

int tg_gui_emoji_pair_at(const char *text, unsigned long len, unsigned long i,
                         unsigned long *index)
{
    unsigned char p;
    unsigned char b;

    if (text == 0 || i + 1UL >= len) {
        return 0;
    }
    p = (unsigned char)text[i];
    b = (unsigned char)text[i + 1UL];
    if (!TG_GUI_PAIR_PREFIX(p) ||
        b < TG_GUI_EMOJI_INDEX_MIN || b > TG_GUI_EMOJI_INDEX_MAX || b == '@') {
        return 0;
    }
    {
        unsigned long k = (unsigned long)(b - TG_GUI_EMOJI_INDEX_MIN);

        if (b > '@') {
            --k; /* the slot '@' would have taken */
        }
        k += (unsigned long)(p - TG_GUI_EMOJI_PREFIX0) *
             TG_GUI_EMOJI_PER_PREFIX;
        if (k >= TG_GUI_PAIR_END) {
            return 0; /* past the last there is: two plain bytes */
        }
        if (index != 0) {
            *index = k;
        }
    }
    return 1;
}

int tg_gui_cyr_pairs = 0;

unsigned long tg_gui_cyr_codepoint(unsigned long index)
{
    if (index < TG_GUI_CYR_BASE || index >= TG_GUI_CYR_BASE + TG_GUI_CYR_MAX) {
        return 0UL;
    }
    index -= TG_GUI_CYR_BASE;
    return index < 0x60UL ? 0x400UL + index : 0x490UL + (index - 0x60UL);
}

int tg_gui_cyr_encode(unsigned long codepoint, char *out)
{
    unsigned long index;
    unsigned char b;

    if (out == 0) {
        return 0;
    }
    if (codepoint >= 0x400UL && codepoint <= 0x45fUL) {
        index = codepoint - 0x400UL;
    } else if (codepoint == 0x490UL || codepoint == 0x491UL) {
        index = 0x60UL + (codepoint - 0x490UL);
    } else {
        return 0;
    }
    index += TG_GUI_CYR_BASE;
    b = (unsigned char)(TG_GUI_EMOJI_INDEX_MIN +
                        index % TG_GUI_EMOJI_PER_PREFIX);
    if (b >= '@') {
        ++b; /* skip '@' */
    }
    out[0] = (char)(TG_GUI_EMOJI_PREFIX0 + index / TG_GUI_EMOJI_PER_PREFIX);
    out[1] = (char)b;
    return 1;
}

int tg_gui_emoji_encode(unsigned long index, char *out)
{
    unsigned long k;
    unsigned char b;

    if (out == 0 || (index >= TG_GUI_EMOJI_MAX &&
                     (index < TG_GUI_CYR_BASE + TG_GUI_CYR_MAX ||
                      index >= TG_GUI_PAIR_END))) {
        return 0;
    }
    k = index % TG_GUI_EMOJI_PER_PREFIX;
    b = (unsigned char)(TG_GUI_EMOJI_INDEX_MIN + k);
    if (b >= '@') {
        ++b; /* skip '@' */
    }
    out[0] = (char)(TG_GUI_EMOJI_PREFIX0 + index / TG_GUI_EMOJI_PER_PREFIX);
    out[1] = (char)b;
    return 1;
}

int tg_gui_emoji_index_of(unsigned long codepoint)
{
    unsigned long i;

    for (i = 0UL; i < tg_emoji_sheet_count; ++i) {
        if (tg_emoji_sheet_codepoints[i] == codepoint) {
            return (int)i;
        }
    }
#if defined(TG_GUI_DEVICES_APART)
    if (codepoint >= 0x2000UL) {
        char utf8[8];

        utf8[tg_charset_utf8_put(codepoint, utf8)] = '\0';
        return tg_gui_more_match(utf8, 0);
    }
#endif
    return -1;
}

unsigned long tg_gui_text_unit_len(const char *text, unsigned long len,
                                   unsigned long i)
{
    return tg_gui_emoji_pair_at(text, len, i, 0) ? 2UL : 1UL;
}

/* The desktop client splits a long text the same way: a line break first,
   a space next, a hard cut only inside one endless word. The limit counts
   bytes of the composer text, which are Telegram's characters but for the
   emoji, two bytes here and mostly two UTF-16 units there; the markers of
   **bold** and its kin only take characters away when they are sent. An
   emoji's index byte is never a space or a line break, so a cut on one of
   those never falls inside a pair. */
unsigned long tg_gui_message_part(const char *text, unsigned long len,
                                  unsigned long limit, unsigned long *next)
{
    unsigned long cut = 0UL;
    unsigned long i;

    if (next != 0) {
        *next = len;
    }
    if (text == 0 || len == 0UL) {
        return 0UL;
    }
    if (limit == 0UL || len <= limit) {
        return len;
    }
    /* text[limit] is there: len > limit. A line break in the second half
       of the room, else a space there, else either one anywhere. */
    for (i = limit; i > limit / 2UL && cut == 0UL; --i) {
        if (text[i] == '\n') {
            cut = i;
        }
    }
    for (i = limit; i > limit / 2UL && cut == 0UL; --i) {
        if (text[i] == ' ') {
            cut = i;
        }
    }
    for (i = limit / 2UL; i > 0UL && cut == 0UL; --i) {
        if (text[i] == '\n' || text[i] == ' ') {
            cut = i;
        }
    }
    if (cut == 0UL) {
        /* one long word: cut at the room, keeping an emoji pair whole */
        cut = limit;
        if (cut > 1UL && tg_gui_emoji_pair_at(text, len, cut - 1UL, 0)) {
            --cut;
        }
        i = cut;
    } else {
        /* the breaks it was cut on neither close this part nor open the
           next one (a part of nothing but breaks comes back empty) */
        i = cut;
        while (i < len && (text[i] == '\n' || text[i] == ' ')) {
            ++i;
        }
        while (cut > 0UL && (text[cut - 1UL] == '\n' || text[cut - 1UL] == ' ')) {
            --cut;
        }
    }
    if (next != 0) {
        *next = i;
    }
    return cut;
}

int tg_gui_message_part_blank(const char *text, unsigned long len)
{
    unsigned long i;

    for (i = 0UL; text != 0 && i < len; ++i) {
        if (text[i] != ' ' && text[i] != '\n') {
            return 0;
        }
    }
    return 1;
}

unsigned long tg_gui_message_parts(const char *text, unsigned long limit)
{
    unsigned long len;
    unsigned long at = 0UL;
    unsigned long count = 0UL;

    if (text == 0) {
        return 0UL;
    }
    len = (unsigned long)strlen(text);
    while (at < len) {
        unsigned long next;
        unsigned long part =
            tg_gui_message_part(text + at, len - at, limit, &next);

        if (!tg_gui_message_part_blank(text + at, part)) {
            ++count;
        }
        if (next == 0UL) {
            break; /* cannot happen; never loop on it */
        }
        at += next;
    }
    return count;
}

void tg_gui_strip_to_line(char *dest, unsigned long size, const char *src)
{
    unsigned long len = src != 0 ? (unsigned long)strlen(src) : 0UL;
    unsigned long i = 0UL;
    unsigned long o = 0UL;
    int in_link = 0;
    int hidden = 0;

    if (dest == 0 || size == 0UL) {
        return;
    }
    while (i < len && o + 1UL < size) {
        unsigned long n = tg_gui_text_unit_len(src, len, i);

        if ((src[i] == '\n' || src[i] == ' ') &&
            src[i + 1UL] == TG_TEXT_MARKER_NOTE) {
            break; /* from here on, the addresses; the chat list keeps its
                      texts with blanks for line breaks */
        }
        if (TG_TEXT_IS_MARKER(src[i])) {
            if (src[i] == TG_TEXT_MARKER_LINK) {
                in_link = !in_link;
                if (!in_link && len - i > 3UL && src[i + 1UL] == '[' &&
                    src[i + 2UL] >= '1' && src[i + 2UL] <= '9' &&
                    src[i + 3UL] == ']') {
                    i += 3UL;
                }
            } else if (src[i] == TG_TEXT_MARKER_SPOILER) {
                hidden = !hidden;
            }
            ++i;
            continue;
        }
        if (hidden && src[i] != ' ' && src[i] != '\n') {
            dest[o++] = '*'; /* it is uncovered in the chat, not here */
            i += n;
            continue;
        }
        if (o + n >= size) {
            break;
        }
        memmove(dest + o, src + i, (size_t)n);
        o += n;
        i += n;
    }
    dest[o] = '\0';
}

void tg_gui_strip_markers(char *dest, unsigned long size, const char *src)
{
    unsigned long len;
    unsigned long i = 0UL;
    unsigned long o = 0UL;

    if (dest == 0 || size == 0UL) {
        return;
    }
    len = src != 0 ? (unsigned long)strlen(src) : 0UL;
    while (i < len && o + 1UL < size) {
        if (TG_TEXT_IS_MARKER(src[i])) {
            ++i;
        } else {
            unsigned long n = tg_gui_text_unit_len(src, len, i);

            if (o + n >= size) {
                break; /* keep a cut emoji pair whole, including in-place */
            }
            memmove(dest + o, src + i, (size_t)n);
            o += n;
            i += n;
        }
    }
    dest[o] = '\0';
}

/* The truecolour avatar and emoji pixels (the Amiga backend composes them
   on the frame through cybergraphics; here so the host tests them). */
/* Source position of output pixel i of n over a grid of g, in 1/256 of a
   source pixel, pixel centres aligned (an unscaled copy lands exactly). */
static void tg_gui_rgb_source(int i, int n, int g, int *at, int *frac)
{
    long f = (((long)(2 * i + 1) * (long)g * 128L) / (long)n) - 128L;

    if (f < 0L) {
        f = 0L;
    }
    if (f > (long)(g - 1) * 256L) {
        f = (long)(g - 1) * 256L;
    }
    *at = (int)(f >> 8);
    *frac = (int)(f & 255L);
}

static unsigned long tg_gui_isqrt(unsigned long v)
{
    unsigned long r = 0UL;
    unsigned long bit = 1UL << 30;

    while (bit > v) {
        bit >>= 2;
    }
    while (bit != 0UL) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

int tg_gui_logo_width(void)
{
    return TG_LOGO_W;
}

int tg_gui_logo_height(void)
{
    return TG_LOGO_H;
}

unsigned int tg_gui_logo_sample(int w, int h, int x, int y)
{
    int x0;
    int x1;
    int y0;
    int y1;
    int sx;
    int sy;
    unsigned long sum = 0UL;
    unsigned long n = 0UL;

    if (w <= 0 || h <= 0 || x < 0 || y < 0 || x >= w || y >= h) {
        return 0U;
    }
    x0 = (int)(((long)x * TG_LOGO_W) / w);
    x1 = (int)(((long)(x + 1) * TG_LOGO_W) / w);
    y0 = (int)(((long)y * TG_LOGO_H) / h);
    y1 = (int)(((long)(y + 1) * TG_LOGO_H) / h);
    if (x1 <= x0) {
        x1 = x0 + 1;
    }
    if (y1 <= y0) {
        y1 = y0 + 1;
    }
    for (sy = y0; sy < y1 && sy < TG_LOGO_H; ++sy) {
        for (sx = x0; sx < x1 && sx < TG_LOGO_W; ++sx) {
            unsigned int b = tg_logo_ink[sy * TG_LOGO_STRIDE + sx / 2];

            sum += (sx & 1) ? (b & 15U) : (b >> 4);
            ++n;
        }
    }
    return n != 0UL ? (unsigned int)((sum * 17UL + n / 2UL) / n) : 0U;
}

int tg_gui_logo_pick(const unsigned char *levels, int n, unsigned int v,
                     int x, int y)
{
    static const unsigned char bayer[4][4] = {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
    };
    int k;

    if (levels == 0 || n <= 1) {
        return 0;
    }
    if (v >= levels[n - 1]) {
        return n - 1;
    }
    for (k = 0; k + 1 < n; ++k) {
        unsigned int lo = levels[k];
        unsigned int hi = levels[k + 1];

        if (v < hi) {
            unsigned int t;

            if (v <= lo || hi <= lo) {
                return k;
            }
            t = ((v - lo) * 16U) / (hi - lo);
            return t > bayer[y & 3][x & 3] ? k + 1 : k;
        }
    }
    return n - 1;
}

void tg_gui_rgb_avatar_pixel(const unsigned char *rgb, int g, int w, int h,
                             int x, int y, unsigned char *px)
{
    long dx = (long)(2 * x + 1 - w);
    long dy = (long)(2 * y + 1 - h);
    long radius = (long)(w < h ? w : h); /* in half pixels */
    long dist16;
    long cover;
    int sx;
    int sy;
    int fx;
    int fy;
    int k;

    /* Coverage of the disc, in 1/256: a pixel straddling the edge takes
       the share of it inside, so the circle has no steps. */
    dist16 = (long)tg_gui_isqrt((unsigned long)(dx * dx + dy * dy) * 256UL);
    cover = (radius * 16L - dist16) * 8L + 128L;
    if (cover <= 0L) {
        return;
    }
    if (cover > 256L) {
        cover = 256L;
    }
    tg_gui_rgb_source(x, w, g, &sx, &fx);
    tg_gui_rgb_source(y, h, g, &sy, &fy);
    for (k = 0; k < 3; ++k) {
        int sx1 = sx + 1 < g ? sx + 1 : sx;
        int sy1 = sy + 1 < g ? sy + 1 : sy;
        long a = rgb[(sy * g + sx) * 3 + k];
        long b = rgb[(sy * g + sx1) * 3 + k];
        long c = rgb[(sy1 * g + sx) * 3 + k];
        long d = rgb[(sy1 * g + sx1) * 3 + k];
        long top = a * (256L - fx) + b * fx;
        long bottom = c * (256L - fx) + d * fx;
        long v = (top * (256L - fy) + bottom * fy) >> 16;

        px[k] = (unsigned char)((v * cover + (long)px[k] * (256L - cover)) >> 8);
    }
}

void tg_gui_rgb_emoji_pixel(const unsigned char *glyph, int w, int h, int x,
                            int y, unsigned char *px)
{
    /* Nearest, as the pen painter samples: the sheet is 16-pixel pixel art,
       and a bilinear scale to the usual 18-22 pixel cell blurred it (seen
       in the MorphOS VM). Index 0 is the sheet's transparency. */
    int sx = (x * TG_EMOJI_GLYPH_SIZE) / w;
    int sy = (y * TG_EMOJI_GLYPH_SIZE) / h;
    unsigned char v;
    const unsigned char *c;

    if (x < 0 || y < 0 || x >= w || y >= h) {
        return;
    }
    v = glyph[sy * TG_EMOJI_GLYPH_SIZE + sx];
    if (v == 0U) {
        return;
    }
    c = tg_emoji_sheet_palette[v - 1U];
    px[0] = c[0];
    px[1] = c[1];
    px[2] = c[2];
}

void tg_gui_emoji_expand_pairs(char *dest, unsigned long size,
                               const char *src)
{
    unsigned long len;
    unsigned long i = 0UL;
    unsigned long o = 0UL;
    unsigned long index;

    if (dest == 0 || size == 0UL) {
        return;
    }
    len = (src != 0) ? (unsigned long)strlen(src) : 0UL;
    while (i < len && o + 1UL < size) {
        if (TG_TEXT_IS_MARKER(src[i])) {
            ++i;
        } else if (tg_gui_emoji_pair_at(src, len, i, &index)) {
            const char *t = tg_gui_session_emoji_text(index);
            unsigned long n = (unsigned long)strlen(t);

            if (o + n >= size) {
                break; /* half an emoticon reads worse than none */
            }
            memcpy(dest + o, t, (size_t)n);
            o += n;
            i += 2UL;
        } else {
            dest[o++] = src[i++];
        }
    }
    dest[o] = '\0';
}

void tg_gui_requester_text(char *dest, unsigned long size, const char *src,
                           int max_lines)
{
    unsigned long len;
    unsigned long i = 0UL;
    unsigned long o = 0UL;
    unsigned long index;
    int lines = 1;

    if (dest == 0 || size == 0UL) {
        return;
    }
    len = (src != 0) ? (unsigned long)strlen(src) : 0UL;
    while (i < len) {
        const char *t = 0;
        unsigned long n = 1UL;

        if (TG_TEXT_IS_MARKER(src[i])) {
            ++i;
            continue;
        }
        if (src[i] == '\n' && lines >= max_lines) {
            /* the lines the screen has no room for */
            if (o + 5UL <= size) {
                memcpy(dest + o, "\n...", 4U);
                o += 4UL;
            }
            break;
        }
        if (tg_gui_emoji_pair_at(src, len, i, &index)) {
            t = tg_gui_session_emoji_text(index);
            n = (unsigned long)strlen(t);
        } else if (src[i] == '%') {
            t = "%%"; /* the requester reads its text as a format */
            n = 2UL;
        }
        /* room is kept for the "..." line that may still have to come */
        if (o + n + 5UL > size) {
            break;
        }
        if (t != 0) {
            memcpy(dest + o, t, (size_t)n);
            i += src[i] == '%' ? 1UL : 2UL;
        } else {
            lines += src[i] == '\n';
            dest[o] = src[i++];
        }
        o += n;
    }
    dest[o] = '\0';
}

/* Typed emoticons and the emoji they become. Each emoji is one the sheet
   draws, checked again at use, so a smaller sheet only loses entries. */
static const struct {
    const char *text;
    unsigned long codepoint;
} tg_gui_emoticons[] = {
    { ":)", 0x1f642UL }, { ":-)", 0x1f642UL },
    { ":D", 0x1f603UL }, { ":-D", 0x1f603UL },
    { ";)", 0x1f609UL }, { ";-)", 0x1f609UL },
    { ":P", 0x1f61bUL }, { ":-P", 0x1f61bUL },
    { ":p", 0x1f61bUL }, { ":-p", 0x1f61bUL },
    { ":(", 0x1f641UL }, { ":-(", 0x1f641UL },
    { ":'(", 0x1f622UL },
    { ":O", 0x1f62eUL }, { ":-O", 0x1f62eUL },
    { ":o", 0x1f62eUL }, { ":-o", 0x1f62eUL },
    { ":*", 0x1f618UL }, { ":-*", 0x1f618UL },
    { "<3", 0x2764UL },
    { "xD", 0x1f606UL }, { "XD", 0x1f606UL }
};

int tg_gui_composer_emoticon(tg_gui_state *state, unsigned long end)
{
    unsigned long n;
    unsigned long start;
    unsigned long len;
    unsigned long k;
    unsigned long c;
    int index;
    char pair[2];

    if (state == 0 || !state->emoji_enabled || !state->emoticon_replace) {
        return 0;
    }
    n = (unsigned long)strlen(state->input);
    if (end > n) {
        return 0;
    }
    /* The word must stand alone: from the start of the text or a blank. A
       link or a longer word never matches the whole table entry. */
    start = end;
    while (start > 0UL && state->input[start - 1UL] != ' ' &&
           state->input[start - 1UL] != '\n' &&
           state->input[start - 1UL] != '\t') {
        --start;
    }
    len = end - start;
    if (len < 2UL || len >= sizeof(state->emoticon_undo)) {
        return 0;
    }
    for (k = 0UL; k < sizeof(tg_gui_emoticons) / sizeof(tg_gui_emoticons[0]);
         ++k) {
        if (strlen(tg_gui_emoticons[k].text) == len &&
            memcmp(state->input + start, tg_gui_emoticons[k].text,
                   (size_t)len) == 0) {
            break;
        }
    }
    if (k == sizeof(tg_gui_emoticons) / sizeof(tg_gui_emoticons[0])) {
        return 0;
    }
    index = tg_gui_emoji_index_of(tg_gui_emoticons[k].codepoint);
    if (index < 0 || !tg_gui_emoji_encode((unsigned long)index, pair)) {
        return 0;
    }
    memcpy(state->emoticon_undo, state->input + start, (size_t)len);
    state->emoticon_undo[len] = '\0';
    /* Two bytes take the place of two or three: the text never grows. */
    memmove(state->input + start + 2UL, state->input + end, n - end + 1UL);
    state->input[start] = pair[0];
    state->input[start + 1UL] = pair[1];
    c = (unsigned long)state->input_caret;
    if (c >= end) {
        c -= len - 2UL;
    } else if (c > start) {
        c = start + 2UL;
    }
    state->input_caret = (int)c;
    state->emoticon_undo_at = (int)start;
    return 1;
}

int tg_gui_composer_emoticon_undo(tg_gui_state *state)
{
    unsigned long at;
    unsigned long n;
    unsigned long len;
    unsigned long c;

    if (state == 0 || state->emoticon_undo_at < 0) {
        return 0;
    }
    at = (unsigned long)state->emoticon_undo_at;
    state->emoticon_undo_at = -1;
    n = (unsigned long)strlen(state->input);
    len = (unsigned long)strlen(state->emoticon_undo);
    if (len < 2UL || at + 2UL > n ||
        !tg_gui_emoji_pair_at(state->input, n, at, 0) ||
        n - 2UL + len >= sizeof(state->input)) {
        return 0;
    }
    memmove(state->input + at + len, state->input + at + 2UL,
            n - (at + 2UL) + 1UL);
    memcpy(state->input + at, state->emoticon_undo, (size_t)len);
    c = (unsigned long)state->input_caret;
    if (c >= at + 2UL) {
        state->input_caret = (int)(c + len - 2UL);
    }
    return 1;
}

int tg_gui_composer_insert_emoji(tg_gui_state *state, unsigned long index)
{
    char pair[2];
    unsigned long n;
    unsigned long c;

    if (state == 0 || !state->emoji_enabled ||
        !tg_gui_emoji_encode(index, pair)) {
        return 0;
    }
    n = (unsigned long)strlen(state->input);
    if (n + 2UL >= sizeof(state->input)) {
        return 0;
    }
    c = (unsigned long)state->input_caret;
    if (c > n) {
        c = n;
    }
    memmove(&state->input[c + 2UL], &state->input[c], n - c + 1UL);
    state->input[c] = pair[0];
    state->input[c + 1UL] = pair[1];
    state->input_caret = (int)(c + 2UL);
    return 1;
}

static tg_gui_rect tg_gui_make_rect(int x, int y, int w, int h)
{
    tg_gui_rect rect;

    rect.x = x;
    rect.y = y;
    rect.w = w;
    rect.h = h;
    return rect;
}

/* Draws text but never wider than max_w, appending ".." when it has to cut.
   Columns (the chat list especially) must clip horizontally: the backends
   draw to a single RastPort with no per-column clip, so an unclipped long
   preview would bleed straight across the sidebar boundary into the
   conversation pane. */
/* Baseline that centres one line of text vertically inside a box `box_h` tall
   starting at `box_y`. draw_text places text by BASELINE, so centring has to
   work from the font's real ascent: doing it from the line height alone leaves
   the text low by the descender depth, which grows with the font (unread
   badges and the reply strip, field reports on 0.0.9). Backends without
   metrics reproduce the previous approximation. */
static int tg_gui_centred_baseline(tg_gui_backend *backend, int box_y,
                                   int box_h)
{
    int lh = backend->line_height(backend);
    int glyph_h;
    int ascent;

    if (lh <= 0) {
        return box_y;
    }
    /* line_height carries the leading; the glyph cell is what we centre. */
    glyph_h = (lh > 2) ? (lh - 2) : lh;
    ascent = (backend->font_ascent != 0) ? backend->font_ascent(backend)
                                         : glyph_h;
    if (ascent <= 0 || ascent > lh) {
        ascent = glyph_h;
    }
    return box_y + ((box_h - glyph_h) / 2) + ascent;
}

/* Navigation uses native font metrics, independent of the larger emoji cell
   reserved for messages and the composer. */
static int tg_gui_native_line_height(tg_gui_backend *backend)
{
    int h = backend->font_height != 0 ? backend->font_height(backend)
                                        : backend->line_height(backend) - 2;

    if (h <= 0) {
        h = 8;
    }
    return h + 2;
}

int tg_gui_navigation_line_height(const tg_gui_state *state, int fallback)
{
    return state != 0 && state->nav_lh > 0 ? state->nav_lh : fallback;
}

static int tg_gui_navigation_baseline(tg_gui_backend *backend, int box_y,
                                       int box_h)
{
    int native_h = tg_gui_native_line_height(backend) - 2;
    int cell_h = backend->line_height(backend) - 2;
    int ascent = native_h;

    if (backend->font_ascent != 0) {
        ascent = backend->font_ascent(backend);
        if (cell_h > native_h) {
            ascent -= (cell_h - native_h) / 2;
        }
        if (ascent <= 0 || ascent > native_h) {
            ascent = native_h;
        }
    }
    /* Centre the native letters first. Cancelling the virtual cell's padding
       before dividing also avoids a one-pixel toggle jump with odd fonts. */
    return box_y + (box_h - native_h) / 2 + ascent;
}

/* Preserve the pre-emoji avatar dimensions on each platform. */
static int tg_gui_avatar_size(tg_gui_backend *backend, int header)
{
    return 2 * tg_gui_native_line_height(backend) - (header ? 2 : 0);
}

/* Left inset of a disc of diameter h at pixel row y. Doubled coordinates
   keep the arithmetic integral: the row's centre sits at 2*y+1 of 2*h, and
   the loop is a tiny integer square root (h is a couple of text lines at
   most). Shared by every piece of round chrome below. */
static int tg_gui_round_inset(int y, int h)
{
    int dy = (2 * y + 1) - h;
    int rr = (h * h) - (dy * dy);
    int dx = 0;

    if (rr <= 0) {
        return h / 2;
    }
    while ((dx + 1) * (dx + 1) <= rr) {
        ++dx;
    }
    return (h - dx) / 2;
}

/* A pill: fully rounded left and right caps (radius h/2), one fill_rect run
   per pixel row; with w == h it is a disc. The unread pills, the jump button
   and its badge read as the desktop client's round chrome without any new
   backend primitive. A pill narrower than tall keeps the plain box. */
static void tg_gui_fill_pill(tg_gui_backend *backend, int pen, tg_gui_rect rect)
{
    int y;

    if (rect.w <= 0 || rect.h <= 0) {
        return;
    }
    if (backend->fill_pill != 0) { /* backend smooths the edge where it can */
        backend->fill_pill(backend, pen, rect);
        return;
    }
    if (rect.w < rect.h) {
        backend->fill_rect(backend, pen, rect);
        return;
    }
    for (y = 0; y < rect.h; ++y) {
        int inset = tg_gui_round_inset(y, rect.h);
        int w = rect.w - (2 * inset);

        if (w > 0) {
            backend->fill_rect(backend, pen,
                               tg_gui_make_rect(rect.x + inset, rect.y + y,
                                                w, 1));
        }
    }
}

/* The blinking caret, aligned to the glyph cell of the line it sits on.
   Text is drawn from its BASELINE, so a caret positioned from the line box
   alone floats above the letters by the font's descender depth: invisible with
   topaz 8, obvious with a tall default font (MorphOS field report, 0.0.9).
   Backends that expose the font ascent get an exact fit; the others keep the
   previous approximation. */
static void tg_gui_draw_caret(tg_gui_backend *backend, int pen, int x,
                              int baseline)
{
    int lh = backend->line_height(backend);
    int ascent;
    int h;

    if (lh <= 0) {
        return;
    }
    /* line_height carries the leading; the glyph cell itself is what the
       caret should cover. */
    h = (lh > 2) ? (lh - 2) : lh;
    ascent = (backend->font_ascent != 0) ? backend->font_ascent(backend) : h;
    if (ascent <= 0 || ascent > lh) {
        ascent = h;
    }
    backend->fill_rect(backend, pen, tg_gui_make_rect(x, baseline - ascent, 2, h));
}

static void tg_gui_draw_clipped(tg_gui_backend *backend, int pen, int x,
                                int baseline, const char *text, int max_w)
{
    static char plain[TG_GUI_MSG_TEXT_MAX];
    unsigned long n;
    unsigned long i;
    int dots_w;
    int budget;
    unsigned long fit;

    if (text == 0 || max_w <= 0) {
        return;
    }
    /* Reply strips, previews and search labels use plain drawing. Keep
       emoji pairs for the backend, but never hand it a style control. */
    for (i = 0UL; text[i] != '\0'; ++i) {
        if (TG_TEXT_IS_MARKER(text[i])) {
            tg_gui_strip_markers(plain, sizeof(plain), text);
            text = plain;
            break;
        }
    }
    n = (unsigned long)strlen(text);
    if (n == 0UL) {
        return;
    }
    if (backend->text_width(backend, text, n) <= max_w) {
        backend->draw_text(backend, pen, x, baseline, text, n);
        return;
    }
    dots_w = backend->text_width(backend, "..", 2UL);
    budget = max_w - dots_w;
    if (budget <= 0) {
        return; /* not even room for the ellipsis */
    }
    fit = n;
    while (fit > 0UL &&
           backend->text_width(backend, text, fit) > budget) {
        --fit;
    }
    if (fit > 0UL) {
        backend->draw_text(backend, pen, x, baseline, text, fit);
        backend->draw_text(backend, pen,
                           x + backend->text_width(backend, text, fit), baseline,
                           "..", 2UL);
    }
}

/* Draws a vertical scrollbar: a full-height track with a proportional knob.
   total/view/offset are in the panel's own units (chat rows or messages);
   offset is measured from the top (0..total-view). No knob when all fits. */
static void tg_gui_paint_scrollbar(tg_gui_backend *backend, int x, int track_y,
                                   int track_h, int total, int view, int offset,
                                   int *out_knob_y, int *out_knob_h)
{
    int knob_h;
    int knob_y;
    int span;
    int max_off;

    knob_y = track_y;
    knob_h = (track_h > 0) ? track_h : 0;
    if (track_h <= 0) {
        if (out_knob_y) {
            *out_knob_y = knob_y;
        }
        if (out_knob_h) {
            *out_knob_h = knob_h;
        }
        return;
    }
    backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                       tg_gui_make_rect(x, track_y, TG_GUI_SCROLLBAR_W, track_h));
    if (total <= view || view <= 0) {
        /* Everything fits: inert full track, no draggable knob. */
        if (out_knob_y) {
            *out_knob_y = track_y;
        }
        if (out_knob_h) {
            *out_knob_h = track_h;
        }
        return;
    }
    knob_h = (track_h * view) / total;
    if (knob_h < TG_GUI_SCROLLBAR_MIN_KNOB) {
        knob_h = TG_GUI_SCROLLBAR_MIN_KNOB;
    }
    if (knob_h > track_h) {
        knob_h = track_h;
    }
    span = track_h - knob_h;
    max_off = total - view;
    if (offset < 0) {
        offset = 0;
    }
    if (offset > max_off) {
        offset = max_off;
    }
    knob_y = track_y + (max_off > 0 ? (span * offset) / max_off : 0);
    backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                       tg_gui_make_rect(x + 2, knob_y, TG_GUI_SCROLLBAR_W - 4,
                                        knob_h));
    if (out_knob_y) {
        *out_knob_y = knob_y;
    }
    if (out_knob_h) {
        *out_knob_h = knob_h;
    }
}

/* The sidebar search box (top strip): its own background + the query/placeholder
   + a caret that blinks when focused. Standalone so the caret blink can repaint
   just this strip (via tg_gui_paint_caret) instead of the whole window. */
static int tg_gui_input_text_w(const tg_gui_state *state, int width, int sidebar_w);
static int tg_gui_input_rows(const tg_gui_state *state, tg_gui_backend *backend,
                             int width, int sidebar_w);
static int tg_gui_input_wrap(const tg_gui_state *state,
                             tg_gui_backend *backend, int width,
                             int sidebar_w, unsigned long *starts,
                             unsigned long *lengths);

/* Byte offset in text[0..len] whose glyph boundary sits closest to dx --
   the shared half of click-to-place-the-caret (F8). Latin-1: 1 byte = 1
   glyph, so a linear boundary scan is exact. O(len) text_width calls, only
   on a click. */
static int tg_gui_text_click_offset(tg_gui_backend *backend, const char *text,
                                    unsigned long len, int dx)
{
    unsigned long i;
    int prev = 0;

    if (dx <= 0) {
        return 0;
    }
    for (i = 1UL; i <= len; ++i) {
        int w = backend->text_width(backend, text, i);

        if (dx < (prev + w + 1) / 2) {
            return (int)(i - 1UL); /* closer to the previous boundary */
        }
        if (dx < w) {
            return (int)i;
        }
        prev = w;
    }
    return (int)len;
}

/* Where the '@' popup stands and how many people it shows: as many lines
   as there are people, TG_GUI_MENTION_ROWS at most, fewer when the window
   has no room for them above the composer. One geometry for the painter
   and the click. Returns the lines shown. */
static int tg_gui_mention_box(const tg_gui_state *state, int width, int lh,
                              int sidebar_w, int box_top, int *bx, int *by,
                              int *bw, int *ih)
{
    int rows = state->mention_count;
    int lift = state->reply_to_id != 0UL ? lh + 4 + TG_GUI_REPLY_LIFT : 0;
    int room;

    *ih = lh + 4;
    *bw = TG_GUI_MENTION_POPUP_W;
    *bx = sidebar_w + 8;
    room = (box_top - 2 - lift - 4) / *ih; /* over the reply strip, if any */
    if (rows > TG_GUI_MENTION_ROWS) {
        rows = TG_GUI_MENTION_ROWS;
    }
    if (rows > room) {
        rows = room;
    }
    if (rows < 1) {
        rows = 1;
    }
    *by = box_top - ((rows * *ih) + 4) - 2 - lift;
    if (*bx + *bw > width - 8) {
        *bw = width - 8 - *bx;
    }
    if (*by < 0) {
        *by = 0;
    }
    return rows;
}

/* The first person in view when `rows` are shown: where the list was,
   moved just enough to hold the highlighted one. */
static int tg_gui_mention_first(const tg_gui_state *state, int rows)
{
    int top = state->mention_top;

    if (state->mention_sel < top) {
        top = state->mention_sel;
    }
    if (state->mention_sel >= top + rows) {
        top = state->mention_sel - rows + 1;
    }
    if (top > state->mention_count - rows) {
        top = state->mention_count - rows;
    }
    if (top < 0) {
        top = 0;
    }
    return top;
}

int tg_gui_mention_move(tg_gui_state *state, int delta, int wrap)
{
    int sel;

    if (state == 0 || !state->mention_active || state->mention_count <= 0 ||
        delta == 0) {
        return 0;
    }
    sel = state->mention_sel + delta;
    if (wrap) {
        if (sel < 0) {
            sel = state->mention_count - 1;
        } else if (sel >= state->mention_count) {
            sel = 0;
        }
    } else {
        if (sel < 0) {
            sel = 0;
        } else if (sel >= state->mention_count) {
            sel = state->mention_count - 1;
        }
    }
    if (sel == state->mention_sel) {
        return 0;
    }
    state->mention_sel = sel;
    return 1;
}

/* Click over the '@' mention popup -> the 0-based candidate index under the
   pointer, or -1 when the pointer is outside it. Uses the geometry the popup
   is drawn with, and the stretch of the list it shows, so a click lands on
   the row the eye sees. Returns -1 unless the popup is actually up. */
int tg_gui_mention_click(const tg_gui_state *state, tg_gui_backend *backend,
                         int x, int y)
{
    int width;
    int height;
    int lh;
    int sidebar_w;
    int content_h;
    int box_top;
    int ih;
    int rows;
    int bw;
    int bx;
    int by;
    int idx;

    if (state == 0 || backend == 0 || state->mode != TG_GUI_MODE_CHAT ||
        !state->composing || !state->mention_active ||
        state->mention_count <= 0) {
        return -1;
    }
    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return -1;
    }
    sidebar_w = tg_gui_sidebar_w(width);
    content_h = height - (lh + 6);
    box_top = content_h -
              ((tg_gui_input_rows(state, backend, width, sidebar_w) * lh) +
               14);
    rows = tg_gui_mention_box(state, width, lh, sidebar_w, box_top, &bx, &by,
                              &bw, &ih);
    if (x < bx || x >= bx + bw || y < by + 2 || y >= by + 2 + (rows * ih)) {
        return -1;
    }
    idx = tg_gui_mention_first(state, rows) + ((y - (by + 2)) / ih);
    if (idx < 0 || idx >= state->mention_count) {
        return -1;
    }
    return idx;
}

/* Click in the sidebar search box -> caret byte offset in search_query, or -1
   when the click is outside the box. Geometry mirrors the search painter. */
int tg_gui_search_click_caret(const tg_gui_state *state,
                              tg_gui_backend *backend, int x, int y)
{
    int width;
    int lh;
    int sidebar_w;

    if (state == 0 || backend == 0) {
        return -1;
    }
    width = backend->width(backend);
    lh = tg_gui_native_line_height(backend);
    if (width <= 0 || lh <= 0) {
        return -1;
    }
    sidebar_w = tg_gui_sidebar_w(width);
    if (x < 0 || x >= sidebar_w || y < 0 || y >= lh + 10) {
        return -1;
    }
    return tg_gui_text_click_offset(backend, state->search_query,
                                    (unsigned long)strlen(state->search_query),
                                    x - 10);
}

/* Click in the composer -> caret byte offset in input[], or -1 outside the
   text band. Mirrors tg_gui_paint_input_row's geometry exactly: same wrap,
   same last-`rows`-lines window, same per-line baselines. */
int tg_gui_input_click_caret(const tg_gui_state *state,
                             tg_gui_backend *backend, int x, int y)
{
    unsigned long starts[TG_GUI_WRAP_MAX_LINES];
    unsigned long lengths[TG_GUI_WRAP_MAX_LINES];
    int width;
    int height;
    int lh;
    int sidebar_w;
    int area_x;
    int rows;
    int input_h;
    int box_top;
    int n;
    int first;
    int line;

    if (state == 0 || backend == 0 || state->mode != TG_GUI_MODE_CHAT) {
        return -1;
    }
    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return -1;
    }
    sidebar_w = tg_gui_sidebar_w(width);
    area_x = sidebar_w + 12 + TG_GUI_COMPOSER_LEAD(state);
    rows = tg_gui_input_rows(state, backend, width, sidebar_w);
    input_h = (rows * lh) + 14;
    box_top = (height - (lh + 6)) - input_h;
    if (state->input[0] == '\0') {
        return 0; /* empty input: anywhere in the box is offset 0 */
    }
    n = tg_gui_input_wrap(state, backend, width, sidebar_w, starts, lengths);
    first = (n > rows) ? (n - rows) : 0;
    line = first + ((y - (box_top + TG_GUI_INPUT_TEXT_PAD)) / lh);
    if (line < first) {
        line = first;
    }
    if (line >= n) {
        line = n - 1;
    }
    return (int)starts[line] +
           tg_gui_text_click_offset(backend, state->input + starts[line],
                                    lengths[line], x - area_x);
}

static void tg_gui_paint_search_box(const tg_gui_state *state,
                                    tg_gui_backend *backend)
{
    int width;
    int lh;
    int sidebar_w;
    int search_h;
    int sbase;

    width = backend->width(backend);
    lh = tg_gui_native_line_height(backend);
    if (width <= 0 || lh <= 0) {
        return;
    }
    sidebar_w = tg_gui_sidebar_w(width);
    search_h = lh + 10;
    sbase = tg_gui_navigation_baseline(backend, 0, search_h);
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(0, 0, sidebar_w, search_h));
    if (state->search_query[0] != '\0') {
        backend->draw_text(backend, TG_GUI_PEN_TEXT, 10, sbase,
                           state->search_query,
                           (unsigned long)strlen(state->search_query));
    } else {
        const char *placeholder;

        if (state->forward_pick_active) {
            placeholder = TG_STR(MSG_G_CHOOSE_DESTINATION);
        } else if (state->msg_search_active && state->msg_search_global) {
            placeholder = TG_STR(MSG_MENU_FINDALL);
        } else if (state->msg_search_active) {
            placeholder = TG_STR(MSG_G_FIND_IN_THIS_CHAT);
        } else if (state->search_active) {
            placeholder = TG_STR(MSG_G_TYPE_A_NAME_ENTER);
        } else if (state->archive_view) {
            placeholder = TG_STR(MSG_ST_ARCHIVE_ESC_GOES_BACK);
        } else if (state->community_view) {
            placeholder = TG_STR(MSG_ST_COMMUNITY_ESC_GOES_BACK);
        } else {
            placeholder = TG_STR(MSG_G_SEARCH_CHATS);
        }
        /* Its own length, in whatever language, and ".." where the field
           has no room: the lengths of the English texts cut the Italian
           ones ("Scrivi un nome, ENTE"). */
        tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT_DIM, 10, sbase,
                            placeholder, sidebar_w - 20);
    }
    if (state->search_active && state->cursor_on) {
        int cx;
        unsigned long qlen = (unsigned long)strlen(state->search_query);
        unsigned long sc = (unsigned long)((state->search_caret >= 0)
                                               ? state->search_caret
                                               : 0);

        if (sc > qlen) {
            sc = qlen;
        }
        cx = 10 + backend->text_width(backend, state->search_query, sc) + 1;
        tg_gui_draw_caret(backend, TG_GUI_PEN_TEXT, cx, sbase);
    }
}

/* The pin mark of a pinned chat, as Telegram Desktop puts it at the right
   of the row: an upright push pin from rectangles only (cap, body, flange,
   needle). Its height is halfway between the nine pixels of the smallest
   font and the text height, and its width is odd, so the needle sits dead
   centre. */
static int tg_gui_pin_mark_height(int lh)
{
    int h = (lh + 8) / 2;

    return (h > 9) ? h : 9;
}

int tg_gui_pin_mark_width(int lh)
{
    return ((tg_gui_pin_mark_height(lh) * 7) / 9) | 1;
}

/* A result of the online search takes a row of the sidebar that was a
   chat's: nothing of that chat may stay on it (its pin, its mute mark, its
   unread mark, its draft), only the result's name, the letter of its round
   mark and its place in the results (1 = the first). */
void tg_gui_chat_set_search_result(tg_gui_chat *row, const char *name, int k)
{
    unsigned long i;
    char c;

    if (row == 0 || name == 0) {
        return;
    }
    memset(row, 0, sizeof(*row));
    tg_gui_copy(row->name, sizeof(row->name), name);
    /* the first letter or digit: an emoji at the head (two bytes, the
       first 0x80 or 0x81) would draw as a box */
    c = '\0';
    for (i = 0UL; name[i] != '\0'; ++i) {
        unsigned char u = (unsigned char)name[i];
        unsigned long pair;

        if (tg_gui_emoji_pair_at(name, (unsigned long)strlen(name), i,
                                 &pair)) {
            if (tg_gui_cyr_codepoint(pair) != 0UL) {
                c = tg_gui_session_emoji_text(pair)[0];
                if (c != '\'' && c != '?') {
                    break; /* the Latin spelling's first letter */
                }
                c = '\0';
            }
            ++i;
            continue;
        }
        if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') ||
            (u >= '0' && u <= '9') || u >= 0xC0U) {
            c = name[i];
            break;
        }
    }
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 32);
    }
    row->initials[0] = (c != '\0') ? c : '?';
    row->initials[1] = '\0';
    row->avatar_color = k % TG_GUI_AVATAR_COLORS;
    row->index = (unsigned long)(k + 1);
}

static void tg_gui_draw_pin_mark(tg_gui_backend *backend, int pen, int x,
                                 int centre_y, int lh)
{
    int h = tg_gui_pin_mark_height(lh);
    int w = tg_gui_pin_mark_width(lh);
    int t = (h + 4) / 9;          /* thickness of cap and flange */
    int cap_in = (w + 3) / 7;     /* the cap is narrower than the flange */
    int body_in = cap_in + ((w >= 7) ? w / 7 : 1);
    int needle_h = (h * 4) / 9;
    int body_h = h - 2 * t - needle_h;
    int nw = (w / 7) | 1;         /* needle, odd like the width */
    int y = centre_y - h / 2;

    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x + cap_in, y, w - 2 * cap_in, t));
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x + body_in, y + t, w - 2 * body_in,
                                        body_h));
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x, y + t + body_h, w, t));
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x + (w - nw) / 2, y + 2 * t + body_h,
                                        nw, needle_h));
}

/* The mute mark of a muted chat: a small loudspeaker with a cross after
   it, from rectangles only like the pin. Eight units wide and seven tall;
   the unit is two pixels from a 14-pixel line up, one below. */
static int tg_gui_mute_mark_unit(int lh)
{
    return (lh >= 14) ? 2 : 1;
}

int tg_gui_mute_mark_width(int lh)
{
    return 8 * tg_gui_mute_mark_unit(lh);
}

static void tg_gui_draw_mute_mark(tg_gui_backend *backend, int pen, int x,
                                  int centre_y, int lh)
{
    static const signed char cross[5][2] = {
        { 5, 2 }, { 7, 2 }, { 6, 3 }, { 5, 4 }, { 7, 4 }
    };
    int u = tg_gui_mute_mark_unit(lh);
    int y = centre_y - (7 * u) / 2;
    int k;

    /* the loudspeaker: its box, then the cone in two steps */
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x, y + 2 * u, 2 * u, 3 * u));
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x + 2 * u, y + u, u, 5 * u));
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x + 3 * u, y, u, 7 * u));
    for (k = 0; k < 5; ++k) {
        backend->fill_rect(backend, pen,
                           tg_gui_make_rect(x + cross[k][0] * u,
                                            y + cross[k][1] * u, u, u));
    }
}

int tg_gui_chat_badge_pen(const tg_gui_chat *chat)
{
    if (chat == 0) {
        return TG_GUI_PEN_BADGE;
    }
    /* A chat that just got a notification draws its badge in the accent
       pen to stand out (the live event loop toggles chat->flash for a true
       blink); a muted one keeps its count but not the colour. */
    return chat->flash ? TG_GUI_PEN_ACCENT
                       : chat->muted ? TG_GUI_PEN_TEXT_DIM
                                     : TG_GUI_PEN_BADGE;
}

/* Blanks off both ends of a text, in place. */
static void tg_gui_poll_trim(char *text)
{
    unsigned long n = (unsigned long)strlen(text);
    unsigned long lead = 0UL;

    while (n > 0UL && text[n - 1UL] == ' ') {
        text[--n] = '\0';
    }
    while (text[lead] == ' ') {
        ++lead;
    }
    if (lead > 0UL) {
        memmove(text, text + lead, n - lead + 1UL);
    }
}

int tg_gui_poll_draft_tidy(tg_gui_poll_draft *draft)
{
    int kept = 0;
    int right = -1;
    int k;

    if (draft == 0) {
        return -1;
    }
    draft->question[sizeof(draft->question) - 1U] = '\0';
    tg_gui_poll_trim(draft->question);
    for (k = 0; k < TG_GUI_POLL_NEW_ANSWERS; ++k) {
        draft->answers[k][sizeof(draft->answers[k]) - 1U] = '\0';
        tg_gui_poll_trim(draft->answers[k]);
        if (draft->answers[k][0] == '\0') {
            continue;
        }
        if (k == draft->correct) {
            right = kept; /* the right answer moves up with its text */
        }
        if (k != kept) {
            strcpy(draft->answers[kept], draft->answers[k]);
            draft->answers[k][0] = '\0';
        }
        ++kept;
    }
    draft->public_votes = draft->public_votes ? 1 : 0;
    draft->quiz = draft->quiz ? 1 : 0;
    draft->multiple = (draft->multiple && !draft->quiz) ? 1 : 0;
    draft->why[sizeof(draft->why) - 1U] = '\0';
    tg_gui_poll_trim(draft->why);
    if (!draft->quiz) {
        draft->why[0] = '\0';
        draft->correct = 0;
    } else if (right >= 0) {
        draft->correct = right;
    }
    if (draft->question[0] == '\0') {
        return -1;
    }
    if (kept < 2) {
        return -2;
    }
    return (draft->quiz && right < 0) ? -3 : kept;
}

/* --- Formatting typed in the composer ------------------------------------ */

#define TG_GUI_MD_NONE (~0UL)

static int tg_gui_md_blank(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int tg_gui_md_word(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z') || c == '_' || c >= 0x80U;
}

static int tg_gui_md_mark_char(unsigned char c)
{
    return c == '*' || c == '_' || c == '~' || c == '|' || c == '+';
}

/* What may stand before an opening marker at in[i]. */
static int tg_gui_md_opens_after(const char *in, unsigned long i)
{
    unsigned char c;

    if (i == 0UL) {
        return 1;
    }
    c = (unsigned char)in[i - 1UL];
    return tg_gui_md_blank(c) || c == '(' || c == '[' || c == '{' ||
           c == '"' || c == '\'' || tg_gui_md_mark_char(c);
}

/* What may stand after a closing marker; in[j] is the first byte past it. */
static int tg_gui_md_closes_before(const char *in, unsigned long j)
{
    unsigned char c = (unsigned char)in[j];

    if (c == '\0' || tg_gui_md_blank(c)) {
        return 1;
    }
    if (c == '.') {
        /* the end of a phrase, not the dot of a file name */
        return !tg_gui_md_word((unsigned char)in[j + 1UL]);
    }
    return c == ',' || c == ';' || c == ':' || c == '!' || c == '?' ||
           c == ')' || c == ']' || c == '}' || c == '"' || c == '\'' ||
           tg_gui_md_mark_char(c);
}

/* Where the marker is that closes what a marker just before in[start]
   opened; it has to end by `limit`, where a style still open closes.
   TG_GUI_MD_NONE when there is none: the opening marker is only text. */
static unsigned long tg_gui_md_find_close(const char *in, unsigned long len,
                                          unsigned long start, int kind,
                                          const char *mark,
                                          unsigned long mlen,
                                          unsigned long limit, int pairs)
{
    unsigned long j;
    int prev_blank = 0;

    if (start >= len || in[start] == mark[0]) {
        return TG_GUI_MD_NONE; /* nothing after it, or a longer run */
    }
    if (kind == TG_GUI_MD_PRE) {
        unsigned long first = start;

        if (in[first] == '\n') {
            ++first; /* the block starts on the next line */
        }
        j = first;
        while (j + mlen <= len && j + mlen <= limit) {
            if (pairs && tg_gui_emoji_pair_at(in, len, j, 0)) {
                j += 2UL; /* an emoji of the composer: one character */
                continue;
            }
            if (j > first && strncmp(in + j, mark, (size_t)mlen) == 0 &&
                (in[j - 1UL] != '\n' || j - 1UL > first) &&
                tg_gui_md_closes_before(in, j + mlen)) {
                return j;
            }
            ++j;
        }
        return TG_GUI_MD_NONE;
    }
    if (tg_gui_md_blank((unsigned char)in[start])) {
        return TG_GUI_MD_NONE;
    }
    j = start;
    while (j + mlen <= len && j + mlen <= limit) {
        if (pairs && tg_gui_emoji_pair_at(in, len, j, 0)) {
            j += 2UL;
            prev_blank = 0;
            continue;
        }
        if (in[j] == '\n') {
            break; /* a style of one line ends on that line */
        }
        if (j > start && strncmp(in + j, mark, (size_t)mlen) == 0) {
            if (!prev_blank && tg_gui_md_closes_before(in, j + mlen)) {
                return j;
            }
            if (kind == TG_GUI_MD_CODE) {
                break; /* the first backtick after it decides */
            }
        }
        prev_blank = tg_gui_md_blank((unsigned char)in[j]);
        ++j;
    }
    return TG_GUI_MD_NONE;
}

/* [words](address) at in[i], the '[': 1 with where the ']' and the ')'
   are. The words are a line's, not blank at either end and without a
   bracket of their own; the address starts with http:// or https://, has
   no blank and no control byte, and is short enough to be one. All of it
   ends by `limit`. */
static int tg_gui_md_link_at(const char *in, unsigned long len,
                             unsigned long i, unsigned long limit, int pairs,
                             unsigned long *text_end, unsigned long *url_end)
{
    unsigned long j = i + 1UL;
    unsigned long u;
    unsigned long k;

    if (j >= len || tg_gui_md_blank((unsigned char)in[j])) {
        return 0;
    }
    while (j < len && in[j] != ']') {
        if (in[j] == '\n' || in[j] == '[' || (unsigned char)in[j] < 32U) {
            return 0;
        }
        j += (pairs && tg_gui_emoji_pair_at(in, len, j, 0)) ? 2UL : 1UL;
    }
    if (j >= len || j == i + 1UL || in[j + 1UL] != '(' ||
        tg_gui_md_blank((unsigned char)in[j - 1UL])) {
        return 0;
    }
    u = j + 2UL;
    if (strncmp(in + u, "http://", 7U) == 0) {
        k = u + 7UL;
    } else if (strncmp(in + u, "https://", 8U) == 0) {
        k = u + 8UL;
    } else {
        return 0;
    }
    if (k >= len || in[k] == ')') {
        return 0; /* a scheme alone is no address */
    }
    while (k < len && in[k] != ')') {
        if ((unsigned char)in[k] <= 32U || (unsigned char)in[k] == 127U ||
            (pairs && tg_gui_emoji_pair_at(in, len, k, 0))) {
            return 0;
        }
        ++k;
    }
    if (k >= len || k >= limit || k - u > (unsigned long)TG_GUI_MD_URL_MAX) {
        return 0;
    }
    *text_end = j;
    *url_end = k;
    return 1;
}

/* The language named right after a block's opening marker at in[i]: a
   word of letters, digits and + # . - _ alone on that line, with the
   block's code on the lines after it. Its length, 0 = none. */
static unsigned long tg_gui_md_lang_at(const char *in, unsigned long i,
                                       unsigned long close)
{
    unsigned long n = 0UL;

    while (n <= (unsigned long)TG_GUI_MD_LANG_MAX) {
        unsigned char c = (unsigned char)in[i + n];

        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') || c == '+' || c == '#' || c == '.' ||
              c == '-' || c == '_')) {
            break;
        }
        ++n;
    }
    if (n == 0UL || n > (unsigned long)TG_GUI_MD_LANG_MAX ||
        in[i + n] != '\n' || i + n + 1UL >= close ||
        (in[i + n + 1UL] == '\n' && i + n + 2UL >= close)) {
        return 0UL;
    }
    return n;
}

/* pairs: the text is the composer's, where an emoji is a pair of bytes
   whose second can be any printable character: such a pair is copied as
   it is and counts as a letter, never as a marker or as what may stand
   next to one. With pairs the text written out is the one to show: a
   block keeps the line that names its language, as its first line;
   without, it is the one to send, and the language is only in the span. */
static int tg_gui_md_parse(const char *in, char *out, unsigned long size,
                           tg_gui_md_span *spans, int max, int pairs)
{
    static const struct {
        int kind;
        const char *mark;
        unsigned long len;
    } marks[] = {
        { TG_GUI_MD_PRE, "```", 3UL }, { TG_GUI_MD_CODE, "`", 1UL },
        { TG_GUI_MD_BOLD, "**", 2UL }, { TG_GUI_MD_ITALIC, "__", 2UL },
        { TG_GUI_MD_STRIKE, "~~", 2UL }, { TG_GUI_MD_SPOILER, "||", 2UL },
        { TG_GUI_MD_UNDERLINE, "++", 2UL },
    };
    /* by kind; the link's place stays empty, links are read apart */
    unsigned long close_at[TG_GUI_MD_UNDERLINE + 1];
    unsigned long close_len[TG_GUI_MD_UNDERLINE + 1];
    int span_of[TG_GUI_MD_UNDERLINE + 1];
    unsigned long len;
    unsigned long i = 0UL;
    unsigned long n = 0UL;
    int count = 0;
    int raw = 0; /* the code or the block being copied as it is */
    int after_pair = 0; /* the character just copied was an emoji pair */
    int k;
#if defined(TG_GUI_DEVICES_APART)
    int quote = -1; /* the quote these lines are in */
#endif

    if (in == 0 || out == 0 || size == 0UL || spans == 0 || max <= 0) {
        return 0;
    }
    while (tg_gui_md_blank((unsigned char)*in)) {
        ++in;
    }
    len = (unsigned long)strlen(in);
    for (k = 0; k <= TG_GUI_MD_UNDERLINE; ++k) {
        close_at[k] = TG_GUI_MD_NONE;
        close_len[k] = 0UL;
        span_of[k] = -1;
    }
    while (i < len) {
        unsigned long limit = len;
        unsigned long m;
        int done = 0;

        for (k = 1; k <= TG_GUI_MD_UNDERLINE && !done; ++k) {
            if (close_at[k] == i) { /* a style ends here */
                spans[span_of[k]].to = n;
                i += close_len[k];
                close_at[k] = TG_GUI_MD_NONE;
                if (raw == k) {
                    raw = 0;
                }
                done = 1;
            } else if (close_at[k] < limit) {
                limit = close_at[k];
            }
        }
        if (done) {
            after_pair = 0;
            continue;
        }
#if defined(TG_GUI_DEVICES_APART)
        if (raw == 0 && (i == 0UL || in[i - 1UL] == '\n') && in[i] == '>' &&
            in[i + 1UL] == ' ' && (quote >= 0 || count < max)) {
            if (quote < 0) {
                spans[count].kind = TG_GUI_MD_QUOTE;
                spans[count].from = n;
                spans[count].arg = 0;
                spans[count].arg_len = 0UL;
                quote = count++;
            }
            after_pair = 0;
            i += 2UL;
            continue;
        }
        if (quote >= 0 && raw == 0 && in[i] == '\n' &&
            (in[i + 1UL] != '>' || in[i + 2UL] != ' ')) {
            spans[quote].to = n; /* the next line is not of it */
            quote = -1;
        }
#endif
        if (pairs && tg_gui_emoji_pair_at(in, len, i, 0)) {
            if (n + 2UL >= size) {
                return 0;
            }
            out[n++] = in[i++];
            out[n++] = in[i++];
            after_pair = 1;
            continue;
        }
        if (raw == 0 && count < max && !after_pair && in[i] == '[' &&
            tg_gui_md_opens_after(in, i)) {
            unsigned long text_end = 0UL;
            unsigned long url_end = 0UL;

            if (tg_gui_md_link_at(in, len, i, limit, pairs, &text_end,
                                  &url_end)) {
                unsigned long c;

                if (n + (text_end - i) >= size) {
                    return 0;
                }
                spans[count].kind = TG_GUI_MD_LINK;
                spans[count].from = n;
                for (c = i + 1UL; c < text_end; ++c) {
                    out[n++] = in[c];
                }
                spans[count].to = n;
                spans[count].arg = in + text_end + 2UL;
                spans[count].arg_len = url_end - (text_end + 2UL);
                ++count;
                i = url_end + 1UL;
                continue;
            }
        }
        for (m = 0UL; raw == 0 && count < max && !done && !after_pair &&
                      m < sizeof(marks) / sizeof(marks[0]); ++m) {
            unsigned long j;

            if (close_at[marks[m].kind] != TG_GUI_MD_NONE ||
                strncmp(in + i, marks[m].mark, (size_t)marks[m].len) != 0 ||
                !tg_gui_md_opens_after(in, i)) {
                continue;
            }
            j = tg_gui_md_find_close(in, len, i + marks[m].len,
                                     marks[m].kind, marks[m].mark,
                                     marks[m].len, limit, pairs);
            if (j == TG_GUI_MD_NONE) {
                continue;
            }
            spans[count].kind = marks[m].kind;
            spans[count].from = n;
            spans[count].to = n;
            spans[count].arg = 0;
            spans[count].arg_len = 0UL;
            span_of[marks[m].kind] = count++;
            close_at[marks[m].kind] = j;
            close_len[marks[m].kind] = marks[m].len;
            i += marks[m].len;
            if (marks[m].kind == TG_GUI_MD_CODE ||
                marks[m].kind == TG_GUI_MD_PRE) {
                raw = marks[m].kind;
            }
            if (marks[m].kind == TG_GUI_MD_PRE) {
                unsigned long lang = tg_gui_md_lang_at(in, i, j);

                if (lang > 0UL) {
                    spans[count - 1].arg = in + i;
                    spans[count - 1].arg_len = lang;
                    if (!pairs) {
                        i += lang + 1UL; /* sent in the entity, not as text */
                    }
                } else if (in[i] == '\n') {
                    ++i; /* the block starts on the next line */
                }
            }
            done = 1;
        }
        if (done) {
            continue;
        }
        after_pair = 0;
        if (raw == TG_GUI_MD_PRE && in[i] == '\n' &&
            close_at[TG_GUI_MD_PRE] == i + 1UL) {
            ++i; /* the line break before the block's closing marker */
            continue;
        }
        if (n + 1UL >= size) {
            return 0;
        }
        out[n++] = in[i++];
    }
    out[n] = '\0';
#if defined(TG_GUI_DEVICES_APART)
    if (quote >= 0) {
        spans[quote].to = n;
    }
#endif
    return count;
}

int tg_gui_markdown_parse(const char *in, char *out, unsigned long size,
                          tg_gui_md_span *spans, int max)
{
    return tg_gui_md_parse(in, out, size, spans, max, 0);
}

/* The internal mark of a style, 0 when the transcript has none for it. */
static char tg_gui_md_marker(int kind)
{
    switch (kind) {
    case TG_GUI_MD_BOLD: return TG_TEXT_MARKER_BOLD;
    case TG_GUI_MD_ITALIC: return TG_TEXT_MARKER_ITALIC;
    case TG_GUI_MD_CODE:
    case TG_GUI_MD_PRE: return TG_TEXT_MARKER_CODE;
    case TG_GUI_MD_STRIKE: return TG_TEXT_MARKER_STRIKE;
    case TG_GUI_MD_SPOILER: return TG_TEXT_MARKER_SPOILER;
    case TG_GUI_MD_LINK: return TG_TEXT_MARKER_LINK;
    case TG_GUI_MD_UNDERLINE: return TG_TEXT_MARKER_UNDERLINE;
#if defined(TG_GUI_DEVICES_APART)
    case TG_GUI_MD_QUOTE: return TG_TEXT_MARKER_QUOTE;
#endif
    default: return 0;
    }
}

/* 1 when the bytes of the address stand in the text as they are: such a
   link needs no line of its own (the rule of the reader of messages, so
   that what is shown at once is what is read back later). */
static int tg_gui_md_text_shows(const char *text, unsigned long n,
                                const char *url, unsigned long url_len)
{
    unsigned long i;

    if (url_len == 0UL || url_len > n) {
        return 0;
    }
    for (i = 0UL; i + url_len <= n; ++i) {
        if (memcmp(text + i, url, (size_t)url_len) == 0) {
            return 1;
        }
    }
    return 0;
}

int tg_gui_markdown_display(const char *in, char *out, unsigned long size)
{
    tg_gui_md_span spans[TG_GUI_MD_SPANS_MAX];
    char note[TG_GUI_MD_SPANS_MAX]; /* a link's number, 0 = none */
    unsigned long n;
    unsigned long extra = 0UL;
    unsigned long notes_len = 0UL;
    unsigned long w;
    unsigned long pos;
    int next = 1;
    int count;
    int k;

    count = tg_gui_md_parse(in, out, size, spans, TG_GUI_MD_SPANS_MAX, 1);
    if (count <= 0) {
        return 0;
    }
    n = (unsigned long)strlen(out);
    for (k = 0; k < count; ++k) {
        note[k] = 0;
        if (tg_gui_md_marker(spans[k].kind) == 0 ||
            spans[k].to <= spans[k].from) {
            spans[k].kind = 0; /* nothing to mark */
            continue;
        }
        if (spans[k].kind == TG_GUI_MD_LINK) {
            /* the words between the link's marks, their number, and the
               address on a line after the text: as a message read from
               Telegram shows it */
            if (spans[k].arg == 0 || spans[k].arg_len == 0UL || next > 9 ||
                tg_gui_md_text_shows(out, n, spans[k].arg,
                                     spans[k].arg_len)) {
                spans[k].kind = 0; /* sent as a link, shown as its words */
                continue;
            }
            note[k] = (char)next++;
            extra += 3UL;
            notes_len += (notes_len == 0UL ? 2UL : 1UL) + 4UL +
                         spans[k].arg_len;
        } else if (spans[k].kind == TG_GUI_MD_PRE &&
                   spans[k].arg_len > 0UL) {
            extra += 1UL; /* the mark after the line of its language */
        }
        extra += 2UL;
    }
    if (n + extra + notes_len + 1UL > size) {
        return 0;
    }
    out[n + extra + notes_len] = '\0';
    w = n + extra;
    for (k = 0; k < count; ++k) {
        if (note[k] != 0) {
            out[w++] = '\n';
            if (w == n + extra + 1UL) {
                out[w++] = TG_TEXT_MARKER_NOTE;
            }
            out[w++] = '[';
            out[w++] = (char)('0' + note[k]);
            out[w++] = ']';
            out[w++] = ' ';
            memcpy(out + w, spans[k].arg, (size_t)spans[k].arg_len);
            w += spans[k].arg_len;
        }
    }
    /* The marks go in from the end backwards, so the text moves over
       itself without a second buffer. At each place, reading forwards:
       what closes there (the last opened first), what opens there (the
       first opened first), then the character. */
    w = n + extra;
    for (pos = n;; --pos) {
        if (pos < n) {
            out[--w] = out[pos];
        }
        for (k = 0; k < count; ++k) {
            if (spans[k].kind == TG_GUI_MD_PRE && spans[k].arg_len > 0UL &&
                spans[k].from + spans[k].arg_len == pos) {
                out[--w] = TG_TEXT_MARKER_NOTE; /* before the line's end */
            }
        }
        for (k = count - 1; k >= 0; --k) {
            if (spans[k].kind != 0 && spans[k].from == pos) {
                out[--w] = tg_gui_md_marker(spans[k].kind);
            }
        }
        for (k = 0; k < count; ++k) {
            if (spans[k].kind != 0 && spans[k].to == pos) {
                if (note[k] != 0) {
                    out[--w] = ']';
                    out[--w] = (char)('0' + note[k]);
                    out[--w] = '[';
                }
                out[--w] = tg_gui_md_marker(spans[k].kind);
            }
        }
        if (pos == 0UL) {
            break;
        }
    }
    return 1;
}

/* Where the addresses of the links begin in a message's text (the line feed
   before them), or its end. */
static unsigned long tg_gui_notes_at(const char *text)
{
    unsigned long i;

    for (i = 0UL; text[i] != '\0'; ++i) {
        if (text[i] == '\n' && text[i + 1UL] == TG_TEXT_MARKER_NOTE) {
            break;
        }
    }
    return i;
}

unsigned long tg_gui_buttons_at(const tg_gui_message *message)
{
    const char *text = message->text;
    unsigned long whole = (unsigned long)strlen(text);
    unsigned long to = whole;
    unsigned int left = message->buttons;

    while (left != 0U && to > 0UL) {
        unsigned long from = to;
        unsigned long i;
        unsigned int here = 1U;

        while (from > 0UL && text[from - 1UL] != '\n') {
            --from;
        }
        if (to - from < 2UL || text[from] != '[' || text[to - 1UL] != ']') {
            return whole;
        }
        for (i = from; i + 2UL < to; ++i) {
            here += text[i] == ']' && text[i + 1UL] == ' ' &&
                    text[i + 2UL] == '[';
        }
        if (here > left) {
            return whole;
        }
        left -= here;
        if (left == 0U) {
            return from;
        }
        to = from > 0UL ? from - 1UL : 0UL;
    }
    return whole;
}

int tg_gui_message_label(const tg_gui_message *message, unsigned long *from,
                         unsigned long *to)
{
    const char *text = message->text;
    int pass;

    if (!message->has_document) {
        return 0;
    }
    *to = tg_gui_buttons_at(message);
    if (text[*to] != '\0' && *to > 0UL) {
        --*to; /* the line before a bot's buttons */
    }
    for (pass = 0; pass < 2; ++pass) {
        *from = *to;
        while (*from > 0UL && text[*from - 1UL] != '\n') {
            --*from;
        }
        if (*to > *from && text[*from] == '[' && text[*to - 1UL] == ']') {
            return 1;
        }
        *to = tg_gui_notes_at(text);
    }
    return 0;
}

/* 1 when somebody wrote something in it: a photo or a file sent alone only
   has its label. */
static int tg_gui_message_has_words(const tg_gui_message *message)
{
    unsigned long from;
    unsigned long to;

    if (message->text[0] == '\0' || message->photo_only) {
        return 0;
    }
    return !tg_gui_message_label(message, &from, &to) || from > 0UL ||
           message->text[to] != '\0';
}

void tg_gui_message_words(const tg_gui_message *message, char *out,
                          unsigned long size)
{
    unsigned long from;
    unsigned long to;

    if (out == 0 || size == 0UL) {
        return;
    }
    out[0] = '\0';
    if (message->photo_only) {
        return;
    }
    strncat(out, message->text, (size_t)size - 1U);
    if (tg_gui_message_label(message, &from, &to) && to <= strlen(out)) {
        from -= from > 0UL ? 1UL : 0UL; /* and its line feed */
        memmove(out + from, out + to, strlen(out + to) + 1U);
    }
}

void tg_gui_message_labelled(const tg_gui_message *message, const char *words,
                             char *out, unsigned long size)
{
    unsigned long from;
    unsigned long to;
    unsigned long at = tg_gui_notes_at(words);

    if (out == 0 || size == 0UL) {
        return;
    }
    out[0] = '\0';
    if (!tg_gui_message_label(message, &from, &to) ||
        strlen(words) + (to - from) + 2UL > size) {
        strncat(out, words, (size_t)size - 1U);
        return;
    }
    memcpy(out, words, (size_t)at);
    if (at > 0UL) {
        out[at] = '\n';
    }
    memcpy(out + at + (at > 0UL ? 1UL : 0UL), message->text + from,
           (size_t)(to - from));
    strcpy(out + at + (at > 0UL ? 1UL : 0UL) + (to - from), words + at);
}

int tg_gui_edit_text(const tg_gui_state *state, const char *shown, char *out,
                     unsigned long size)
{
    static char back[TG_GUI_MSG_TEXT_MAX]; /* what the markers give again */
    static char link_url[TG_GUI_MD_URL_MAX + 1];
    unsigned long len;
    unsigned long i = 0UL;
    unsigned long o = 0UL;
    int marks = 0;
    int block = 0; /* the code being written is a block */
    int code_open = 0;
    int link_open = 0; /* 1 = with its address, 2 = the address is gone */
    int fits = 1;
#if defined(TG_GUI_DEVICES_APART)
    int quote = 0;
#endif

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    if (shown == 0) {
        return 1;
    }
    len = (unsigned long)strlen(shown);
    while (state != 0 && state->markdown && fits && i < len) {
        const char *mark = 0;
        unsigned long n;

        if (shown[i] == TG_TEXT_MARKER_NOTE && code_open) {
            ++i; /* after a block's language: the line says it by itself */
            continue;
        }
        if (shown[i] == TG_TEXT_MARKER_NOTE) {
            /* the addresses after the text: each went back into its link */
            if (o > 0UL && out[o - 1UL] == '\n') {
                --o;
            }
            ++marks;
            break;
        }
        if (shown[i] == TG_TEXT_MARKER_LINK) {
            ++marks;
            if (!link_open) {
                /* [words](address), when the address is there */
                link_open = tg_gui_link_note_at(shown, (long)i + 1L,
                                                link_url, sizeof(link_url))
                                ? 1 : 2;
                ++i;
                if (link_open == 1) {
                    if (o + 1UL >= size) {
                        fits = 0;
                    } else {
                        out[o++] = '[';
                    }
                }
                continue;
            }
            ++i;
            if (link_open == 1) {
                unsigned long ul = (unsigned long)strlen(link_url);

                if (o + ul + 3UL >= size) {
                    fits = 0;
                } else {
                    out[o++] = ']';
                    out[o++] = '(';
                    memcpy(out + o, link_url, (size_t)ul);
                    o += ul;
                    out[o++] = ')';
                }
            }
            link_open = 0;
            if (shown[i] == '[' && shown[i + 1UL] >= '1' &&
                shown[i + 1UL] <= '9' && shown[i + 2UL] == ']') {
                i += 3UL; /* the number that named the address */
            }
            continue;
        }
#if defined(TG_GUI_DEVICES_APART)
        if (shown[i] == TG_TEXT_MARKER_QUOTE ||
            (quote && shown[i] == '\n' && !(code_open && block))) {
            /* "> " before each of its lines; no other line goes on in it */
            int opens = shown[i] != TG_TEXT_MARKER_QUOTE || !quote;

            ++marks;
            if (shown[i] == TG_TEXT_MARKER_QUOTE) {
                quote = !quote;
                if (quote && o > 0UL && out[o - 1UL] != '\n') {
                    fits = 0; /* it does not start where a line does */
                }
                if (!quote && shown[i + 1UL] != '\0' &&
                    shown[i + 1UL] != '\n') {
                    fits = 0;
                }
            } else if (o + 1UL < size) {
                out[o++] = '\n';
            }
            ++i;
            if (opens && fits && o + 2UL < size) {
                out[o++] = '>';
                out[o++] = ' ';
            } else if (opens) {
                fits = 0;
            }
            continue;
        }
#endif
        if (TG_TEXT_IS_MARKER(shown[i])) {
            if (shown[i] == TG_TEXT_MARKER_CODE) {
                int lang = 0;

                if (!code_open) {
                    /* code that runs over a line break is a block; its
                       first line is its language when the mark says so */
                    unsigned long j = i + 1UL;

                    block = 0;
                    while (j < len && shown[j] != TG_TEXT_MARKER_CODE) {
                        if (shown[j] == TG_TEXT_MARKER_NOTE && !block) {
                            lang = 1;
                        }
                        block = block || shown[j] == '\n';
                        ++j;
                    }
                }
                code_open = !code_open;
                /* a block without a language starts on a line of its
                   own, so that its first line is never read as one */
                mark = !block ? "`" : (code_open && !lang) ? "```\n" : "```";
            } else if (shown[i] == TG_TEXT_MARKER_BOLD) {
                mark = "**";
            } else if (shown[i] == TG_TEXT_MARKER_ITALIC) {
                mark = "__";
            } else if (shown[i] == TG_TEXT_MARKER_SPOILER) {
                mark = "||";
            } else if (shown[i] == TG_TEXT_MARKER_UNDERLINE) {
                mark = "++";
            } else {
                mark = "~~";
            }
            n = (unsigned long)strlen(mark);
            ++marks;
            ++i;
        } else {
            mark = shown + i; /* any other byte, as it is */
            n = 1UL;
            ++i;
        }
        if (o + n >= size) {
            fits = 0;
        } else {
            memcpy(out + o, mark, (size_t)n);
            o += n;
        }
    }
    out[o] = '\0';
    if (state != 0 && state->markdown && fits) {
        /* Kept only when the markers read back as the message shows. */
        int formats = tg_gui_markdown_display(out, back, sizeof(back));

        if (formats ? strcmp(back, shown) == 0 : marks == 0) {
            return 1;
        }
    }
    /* The plain text: what an edit sent before there were markers. The
       numbers and the addresses of links with a text of their own are not
       part of it. */
    tg_gui_strip_markers(out, size, shown);
    for (i = 0UL; i < len; ++i) {
        if (shown[i] == TG_TEXT_MARKER_LINK ||
            shown[i] == TG_TEXT_MARKER_NOTE) {
            break;
        }
    }
    if (i < len) {
        int after_close = 0;
        int in_link = 0;

        o = 0UL;
        for (i = 0UL; i < len; ++i) {
            unsigned long n;

            if (shown[i] == TG_TEXT_MARKER_NOTE && shown[i + 1UL] == '[') {
                if (o > 0UL && out[o - 1UL] == '\n') {
                    --o;
                }
                break;
            }
            if (shown[i] == TG_TEXT_MARKER_LINK) {
                after_close = in_link;
                in_link = !in_link;
                continue;
            }
            if (after_close && shown[i] == '[' && shown[i + 1UL] >= '1' &&
                shown[i + 1UL] <= '9' && shown[i + 2UL] == ']') {
                i += 2UL;
                after_close = 0;
                continue;
            }
            after_close = 0;
            if (TG_TEXT_IS_MARKER(shown[i])) {
                continue;
            }
            n = tg_gui_text_unit_len(shown, len, i);
            if (o + n >= size) {
                break; /* an emoji pair is never cut in two */
            }
            memcpy(out + o, shown + i, (size_t)n);
            o += n;
            i += n - 1UL;
        }
        out[o] = '\0';
    }
    for (i = 0UL; i < len; ++i) {
        if (TG_TEXT_IS_MARKER(shown[i])) {
            return 0; /* its styles go when it is saved */
        }
    }
    if (state != 0 && state->markdown &&
        tg_gui_markdown_display(out, back, sizeof(back))) {
        return 0; /* markers once sent as text would now count */
    }
    return 1;
}

void tg_gui_requester_name(char *out, unsigned long size, const char *name)
{
    unsigned long n = 0UL;
    unsigned long len;
    unsigned long i;

    if (out == 0 || size == 0UL) {
        return;
    }
    out[0] = '\0';
    if (name == 0) {
        return;
    }
    len = (unsigned long)strlen(name);
    /* '|' parts the buttons of a requester and '%' starts an argument:
       a name carrying either would break the requester apart. An emoji
       of the name is left out: the system's button cannot draw it. */
    for (i = 0UL; i < len && n + 1UL < size; ++i) {
        char c = name[i];
        unsigned long pair;

        if (tg_gui_emoji_pair_at(name, len, i, &pair)) {
            if (tg_gui_cyr_codepoint(pair) != 0UL) {
                const char *t = tg_gui_session_emoji_text(pair);

                while (*t != '\0' && n + 1UL < size) {
                    out[n++] = *t++; /* Cyrillic in Latin letters */
                }
            }
            ++i;
            continue;
        }
        if ((unsigned char)c < 32U) {
            continue;
        }
        out[n++] = (c == '|') ? '/' : (c == '%') ? ' ' : c;
    }
    out[n] = '\0';
    if (i < len && n >= 3UL) { /* cut short: say so */
        out[n - 1UL] = '.';
        out[n - 2UL] = '.';
    }
    while (n > 0UL && out[n - 1UL] == ' ') {
        out[--n] = '\0';
    }
    if (out[0] == '\0') {
        tg_gui_copy(out, size, TG_STR(MSG_G_THEM));
    }
}

int tg_gui_chat_badge_text_pen(const tg_gui_chat *chat)
{
    /* White on the dim grey is hard to read; the window's colour, which
       the dim pen is chosen to stand out from, reads well on it. */
    return (chat != 0 && chat->muted && !chat->flash) ? TG_GUI_PEN_WINDOW
                                                      : TG_GUI_PEN_BADGE_TEXT;
}

/* Height of the band under the search box, 0 when it is not shown: over
   the main list, "Archived chats", when the Archive holds any; over the
   Archive, always, the way back to the chats. Not over a search, the name
   filter, a forum's topics or the forward picker. nav_lh is the navigation
   line height the list is laid out with. */
static int tg_gui_archive_band_h(const tg_gui_state *state, int nav_lh)
{
    /* Over the Archive "Back to chats" stays, its whole list included:
       that list is drawn as the results of a search, and without the band
       the way back was ESC to the Archive's few chats, then the band. */
    if (state == 0 ||
        (!state->archive_band && !state->archive_view &&
         !state->community_view) ||
        (!state->archive_view && (state->in_search || state->in_filter)) ||
        state->topic_view || state->forward_pick_active ||
        state->mode != TG_GUI_MODE_CHAT) {
        return 0;
    }
    return nav_lh + 6;
}

/* Height of the folder band, 0 when it is not shown: over the main list
   when the account has chat folders, not over the Archive and not where
   the Archive's band steps aside. */
static int tg_gui_folder_band_h(const tg_gui_state *state, int nav_lh)
{
    if (state == 0 || !state->folder_band || state->archive_view ||
        state->in_search || state->in_filter || state->topic_view ||
        state->forward_pick_active || state->mode != TG_GUI_MODE_CHAT) {
        return 0;
    }
    return nav_lh + 6;
}

/* Where the chat rows start in the sidebar: under the search box, the
   folder band and the Archive's band. Shared by the painter, the clicks
   and the drops. */
static int tg_gui_sidebar_list_top(const tg_gui_state *state, int nav_lh)
{
    return nav_lh + 10 + tg_gui_folder_band_h(state, nav_lh) +
           tg_gui_archive_band_h(state, nav_lh);
}

/* The folder band: "Folder: Work" (or "Folder: All chats") in the dim pen,
   and a small down arrow at the right: a click opens the list. */
static void tg_gui_paint_folder_band(const tg_gui_state *state,
                                     tg_gui_backend *backend, int y,
                                     int band_h, int width)
{
    char label[80];
    int base = tg_gui_navigation_baseline(backend, y, band_h);
    int ax = width - 18;
    int ay = y + band_h / 2 - 2;
    int k;

    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(0, y, width, band_h));
    sprintf(label, TG_STR(MSG_G_FOLDER_BAND),
            state->folder_label[0] != '\0' ? state->folder_label
                                            : TG_STR(MSG_G_ALL_CHATS));
    tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT_DIM, 10, base, label,
                        width - 10 - 26);
    for (k = 0; k < 4; ++k) { /* a small triangle pointing down */
        backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                           tg_gui_make_rect(ax + k, ay + k, 7 - 2 * k, 1));
    }
    backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                       tg_gui_make_rect(0, y + band_h - 1, width, 1));
}

/* The band: "Archived chats" in the dim pen and, when something in the
   Archive is unread, the number of such chats in a pill, grey while all
   of them are muted (archived chats mostly are). Over the Archive itself
   it reads "Back to chats", without a number. */
static void tg_gui_paint_archive_band(const tg_gui_state *state,
                                      tg_gui_backend *backend, int y,
                                      int band_h, int width, int lh)
{
    const char *label = state->archive_view ? TG_STR(MSG_G_BACK_TO_CHATS)
                                            : TG_STR(MSG_MENU_ARCHIVE);
    char back[72];
    char badge[8];
    unsigned long count;
    int loud;
    int badge_w = 0;
    int base = tg_gui_navigation_baseline(backend, y, band_h);

    if (state->community_view && !state->archive_view) {
        /* over a community's chats: its name after a back mark */
        unsigned long n = 0UL;

        back[n++] = (char)0xab; /* Latin-1 left guillemet */
        back[n++] = ' ';
        while (state->community_title[n - 2UL] != '\0' &&
               n + 1UL < sizeof(back)) {
            back[n] = state->community_title[n - 2UL];
            ++n;
        }
        back[n] = '\0';
        label = back;
    }
    /* the number: the Archive's unread chats, or over a community the
       chats asking its admins to join it */
    count = state->community_view ? state->community_requests
                                  : state->archive_unread;
    loud = state->community_view || state->archive_unread_loud;
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(0, y, width, band_h));
    if (!state->archive_view && count > 0UL) {
        int badge_h = lh + 2;
        int badge_x;
        int badge_top = y + (band_h - badge_h) / 2;
        int num_w;

        sprintf(badge, "%lu", count > 999UL ? 999UL : count);
        num_w = backend->text_width(backend, badge,
                                    (unsigned long)strlen(badge));
        badge_w = num_w + 10;
        if (badge_w < lh + 6) {
            badge_w = lh + 6;
        }
        badge_x = width - 8 - badge_w;
        tg_gui_fill_pill(backend,
                         loud ? TG_GUI_PEN_BADGE : TG_GUI_PEN_TEXT_DIM,
                         tg_gui_make_rect(badge_x, badge_top, badge_w,
                                          badge_h));
        backend->draw_text(backend,
                           loud ? TG_GUI_PEN_BADGE_TEXT : TG_GUI_PEN_WINDOW,
                           badge_x + (badge_w - num_w) / 2,
                           tg_gui_navigation_baseline(backend, badge_top,
                                                      badge_h),
                           badge, (unsigned long)strlen(badge));
        badge_w += 8;
    }
    tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT_DIM, 10, base, label,
                        width - 10 - badge_w - 6);
    /* a hairline under it: the band is no chat */
    backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                       tg_gui_make_rect(0, y + band_h - 1, width, 1));
}

static void tg_gui_paint_sidebar(const tg_gui_state *state,
                                 tg_gui_backend *backend, int sidebar_w,
                                 int content_h, int lh)
{
    int search_h;
    int row_h;
    int y;
    int i;
    int view_rows;
    int need_bar;
    int list_w;
    tg_gui_state *st;

    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(0, 0, sidebar_w, content_h));

    tg_gui_paint_search_box(state, backend);
    {
        int folder_h = tg_gui_folder_band_h(state, lh);
        int band_h = tg_gui_archive_band_h(state, lh);

        if (folder_h > 0) {
            tg_gui_paint_folder_band(state, backend, lh + 10, folder_h,
                                     sidebar_w);
        }
        if (band_h > 0) {
            tg_gui_paint_archive_band(state, backend, lh + 10 + folder_h,
                                      band_h, sidebar_w, lh);
        }
    }
    /* below the search box and the Archive's band: the chat rows */
    search_h = tg_gui_sidebar_list_top(state, lh);

    row_h = (2 * lh) + 12;
    view_rows = (row_h > 0) ? ((content_h - search_h) / row_h) : 0;
    if (view_rows < 1) {
        view_rows = 1;
    }
    need_bar = state->chat_count > view_rows;
    list_w = need_bar ? (sidebar_w - TG_GUI_SCROLLBAR_W) : sidebar_w;
    /* The painter owns the geometry, so it clamps the scroll offset the event
       loop advanced freely (cast away const to write the model's own field). */
    st = (tg_gui_state *)state;
    if (st->chat_scroll > state->chat_count - view_rows) {
        st->chat_scroll = state->chat_count - view_rows;
    }
    if (st->chat_scroll < 0) {
        st->chat_scroll = 0;
    }
    /* One-shot: a fresh selection (chat opened / search result) scrolls the list
       so the selected chat is visible -- without snapping back when you scroll the
       list manually on later frames. */
    if (st->chat_scroll_to_sel) {
        int target = (state->nav_chat >= 0) ? state->nav_chat
                                            : state->selected_chat;

        st->chat_scroll_to_sel = 0;
        if (target < 0) {
            /* no row is the open chat (it is in the other list) */
        } else if (target < st->chat_scroll) {
            st->chat_scroll = target;
        } else if (target >= st->chat_scroll + view_rows) {
            st->chat_scroll = target - view_rows + 1;
        }
        if (st->chat_scroll > state->chat_count - view_rows) {
            st->chat_scroll = state->chat_count - view_rows;
        }
        if (st->chat_scroll < 0) {
            st->chat_scroll = 0;
        }
    }
    y = search_h;
    for (i = state->chat_scroll;
         i < state->chat_count && y + row_h <= content_h; ++i) {
        const tg_gui_chat *chat;
        int avatar;
        int avatar_y;
        int text_x;
        int name_pen;
        int preview_pen;

        chat = &state->chats[i];
        /* The selected row is set apart by its tint and accent bar. On the
           tint the dim grey falls under 3:1, so a tinted row draws its
           secondary text in the full text colour, as the desktop does. */
        name_pen = TG_GUI_PEN_TEXT;
        preview_pen = (i == state->selected_chat || i == state->nav_chat ||
                       (state->drag_active && i == state->drag_src))
                          ? TG_GUI_PEN_TEXT
                          : TG_GUI_PEN_TEXT_DIM;
        if (i == state->selected_chat) {
            backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                               tg_gui_make_rect(0, y, sidebar_w, row_h));
            backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                               tg_gui_make_rect(0, y, 3, row_h));
        } else if (i == state->nav_chat) {
            /* Arrow-key focus: tint only (the OPEN chat keeps its accent
               bar), so "where ENTER will land" reads at a glance. On a
               screen with too few colours the tint got the background's own
               pen and the focus vanished, so there the row is also framed. */
            backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                               tg_gui_make_rect(0, y, sidebar_w, row_h));
            if (state->focus_tint_unseen) {
                backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                                   tg_gui_make_rect(0, y, sidebar_w, 1));
                backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                                   tg_gui_make_rect(0, y + row_h - 1,
                                                    sidebar_w, 1));
                backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                                   tg_gui_make_rect(0, y, 1, row_h));
                backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                                   tg_gui_make_rect(sidebar_w - 1, y, 1,
                                                    row_h));
            }
        }
        /* The row being dragged for reorder gets a tint so it reads as "lifted". */
        if (state->drag_active && i == state->drag_src) {
            backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                               tg_gui_make_rect(0, y, sidebar_w, row_h));
        }

        avatar = tg_gui_avatar_size(backend, 0);
        avatar_y = y + (row_h - avatar) / 2;
        /* The background this row painted under its round chrome: the edge
           smoothing must blend toward it, or the ring reads as a halo. */
        backend->round_bg =
            (i == state->selected_chat || i == state->nav_chat ||
             (state->drag_active && i == state->drag_src))
                ? TG_GUI_PEN_SELECT
                : TG_GUI_PEN_WINDOW;
        /* Real avatar first (decoded stripped thumb, when the backend and the
           store have one); the classic colored-initials square is the fallback
           and the only path on backends without image support, or with the
           avatars setting off. */
        /* a result of a search, the Archive's whole list among them, has
           its peer for the picture alone */
        if (!state->avatars_enabled || backend->avatar_image == 0 ||
            !backend->avatar_image(
                backend,
                (chat->peer_id_hi | chat->peer_id_lo) != 0UL
                    ? chat->peer_id_hi
                    : chat->avatar_hi,
                (chat->peer_id_hi | chat->peer_id_lo) != 0UL
                    ? chat->peer_id_lo
                    : chat->avatar_lo,
                tg_gui_make_rect(8, avatar_y, avatar, avatar))) {
            backend->avatar_fill(backend, chat->avatar_color,
                                 tg_gui_make_rect(8, avatar_y, avatar, avatar));
            /* Centre the initials in the circle: measured width across, and
               the shared centred baseline down. The old hand-tuned formula
               (half a cell below the middle, minus a guessed descent) was
               calibrated on topaz 8 and rode high on the taller fonts other
               systems default to, MorphOS among them. */
            {
                unsigned long ilen = (unsigned long)strlen(chat->initials);
                int iw = backend->text_width(backend, chat->initials, ilen);
                int ix = 8 + ((avatar - iw) / 2);
                int iy = tg_gui_navigation_baseline(backend, avatar_y, avatar);

                if (ix < 8) {
                    ix = 8;
                }
                backend->draw_text(backend, TG_GUI_PEN_TEXT, ix, iy,
                                   chat->initials, ilen);
            }
        }

        text_x = 8 + avatar + 8;
        {
            char badge[8];
            int badge_w;
            int badge_x;
            int has_preview;
            int slot_h;
            int name_baseline;
            int name_limit;
            int badge_on;
            int time_x = 0;
            int right_x; /* where what sits at the row's right begins */

            /* The peer cache carries no last-message preview, so a row is a
               single line: the name and the unread badge sit on the avatar's
               vertical centre (level with the initials), instead of name-on-top
               with the badge a line below. When a preview is present (a future
               per-chat fill) the row keeps the two-line name-over-preview
               layout with the time top-right. */
            has_preview = chat->preview[0] != '\0';
            /* Two equal slots fit 16px emoji even with topaz 8, without growing
               the row. Single-line names share the avatar's centre. */
            slot_h = row_h / 2;
            name_baseline = has_preview
                ? tg_gui_navigation_baseline(backend, y, slot_h)
                : tg_gui_navigation_baseline(backend, y, row_h);

            badge[0] = '\0';
            badge_w = 0;
            badge_x = list_w - 10;
            /* A chat marked as unread with nothing new to count shows the
               badge empty, a round dot, as the official clients do. */
            badge_on = chat->unread > 0 || chat->unread_mark;
            if (badge_on && chat->unread <= 0) {
                badge_w = lh + 4;
                badge_x = list_w - 8 - badge_w;
            } else if (chat->unread > 0) {
                int num_w;

                sprintf(badge, "%d", chat->unread > 999 ? 999 : chat->unread);
                num_w = backend->text_width(backend, badge,
                                            (unsigned long)strlen(badge));
                badge_w = num_w + 10; /* horizontal padding inside the pill */
                if (badge_w < lh + 6) {
                    badge_w = lh + 6; /* keep it pill-shaped for one digit */
                }
                badge_x = list_w - 8 - badge_w;
            }
            /* A pinned chat without unread messages shows the pin mark
               where the badge would be (Telegram Desktop's place for it). */
            if (chat->pinned && !badge_on) {
                badge_w = tg_gui_pin_mark_width(lh);
                badge_x = list_w - 8 - badge_w;
                tg_gui_draw_pin_mark(backend, preview_pen, badge_x,
                                     has_preview ? y + slot_h + slot_h / 2
                                                 : y + row_h / 2,
                                     lh);
            }
            right_x = (badge_on || (chat->pinned && badge_w > 0))
                          ? badge_x : list_w - 6;
            /* A pinned chat with something unread shows both, the pin left
               of the badge. Telegram Desktop drops the pin there; the phone
               tells a pinned chat by its shade, and here the mark is all
               there is to tell it by. */
            if (chat->pinned && badge_on) {
                right_x -= 4 + tg_gui_pin_mark_width(lh);
                tg_gui_draw_pin_mark(backend, preview_pen, right_x,
                                     has_preview ? y + slot_h + slot_h / 2
                                                 : y + row_h / 2,
                                     lh);
            }
            /* A muted chat with nothing unread shows the mute mark there,
               left of the pin when it has one; with something unread its
               dim badge says it. */
            if (chat->muted && !badge_on) {
                right_x -= 4 + tg_gui_mute_mark_width(lh);
                tg_gui_draw_mute_mark(backend, preview_pen, right_x,
                                      has_preview ? y + slot_h + slot_h / 2
                                                  : y + row_h / 2,
                                      lh);
            }
            /* Name clips before the time column (two-line) or before the badge
               / row edge (single-line). */
            if (has_preview) {
                /* The time column is right-aligned by its real width: "07/10"
                   in an 8-pixel font is 40 pixels, more than a fixed slot. */
                time_x = list_w - 8;
                if (chat->time[0] != '\0') {
                    time_x -= backend->text_width(
                        backend, chat->time, (unsigned long)strlen(chat->time));
                }
                name_limit = time_x - 6;
            } else {
                name_limit = right_x - (right_x < list_w - 6 ? 6 : 4);
            }
            tg_gui_draw_clipped(backend, name_pen, text_x, name_baseline,
                                chat->name, name_limit - text_x);
            if (has_preview) {
                int preview_limit;
                int preview_x = text_x;
                int preview_base = tg_gui_navigation_baseline(
                    backend, y + slot_h, slot_h);

                backend->draw_text(backend, preview_pen, time_x,
                                   name_baseline, chat->time,
                                   (unsigned long)strlen(chat->time));
                preview_limit = right_x - 4;
                /* A draft says so before its text, in the link pen so it
                   stands apart from a message (the official clients use
                   red, which the palette does not have). */
                if (chat->draft) {
                    const char *label = TG_STR(MSG_G_DRAFT);
                    unsigned long label_len = (unsigned long)strlen(label);
                    int label_w = backend->text_width(backend, label,
                                                      label_len);

                    if (preview_x + label_w < preview_limit) {
                        backend->draw_text(backend, TG_GUI_PEN_LINK,
                                           preview_x, preview_base, label,
                                           label_len);
                        preview_x += label_w;
                    }
                }
                tg_gui_draw_clipped(backend, preview_pen, preview_x,
                                    preview_base, chat->preview,
                                    preview_limit - preview_x);
            }
            if (badge_on) {
                int badge_top;
                int badge_h;
                int num_x;

                badge_h = lh + 4;
                /* Two-line: pill on the preview line. Single-line: pill centred
                   on the row middle, level with the name and avatar. The count
                   stays inside the fill either way. */
                badge_top = has_preview ? y + slot_h + (slot_h - badge_h) / 2
                                        : y + (row_h - badge_h) / 2;
                tg_gui_fill_pill(backend, tg_gui_chat_badge_pen(chat),
                                 tg_gui_make_rect(badge_x, badge_top, badge_w,
                                                  badge_h));
                num_x = badge_x +
                        (badge_w - backend->text_width(
                                       backend, badge,
                                       (unsigned long)strlen(badge))) /
                            2;
                /* Centred in the pill both ways: horizontally above, and
                   vertically from the font's own ascent. */
                backend->draw_text(backend, tg_gui_chat_badge_text_pen(chat),
                                   num_x,
                                   tg_gui_navigation_baseline(backend, badge_top,
                                                           badge_h),
                                   badge, (unsigned long)strlen(badge));
            }
        }
        y += row_h;
    }
    if (need_bar) {
        int ky;
        int kh;

        tg_gui_paint_scrollbar(backend, sidebar_w - TG_GUI_SCROLLBAR_W, search_h,
                               content_h - search_h, state->chat_count,
                               view_rows, state->chat_scroll, &ky, &kh);
        st->sb_list_x = sidebar_w - TG_GUI_SCROLLBAR_W;
        st->sb_list_ty = search_h;
        st->sb_list_th = content_h - search_h;
        st->sb_list_ky = ky;
        st->sb_list_kh = kh;
        st->sb_list_max = state->chat_count - view_rows;
    } else {
        st->sb_list_max = 0;
    }
    /* Drag-drop insertion line: a 2px accent bar at the gap the drop would land in
       (same target math as tg_gui_chat_drop_target), clamped to the visible band. */
    if (state->drag_active) {
        int target = tg_gui_chat_drop_target(state, lh, state->drag_cur_y);
        int vis = target - state->chat_scroll;
        int bar_y;

        if (vis < 0) {
            vis = 0;
        }
        if (vis > view_rows) {
            vis = view_rows;
        }
        bar_y = search_h + (vis * row_h);
        backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                           tg_gui_make_rect(0, bar_y - 1, list_w, 2));
    }
}

/* Length of the web link starting at text[i], or 0 when there is none.
   Word-anchored (the caller only asks at word starts) and stops at the
   first blank; trailing punctuation is left out so a link at the end of a
   sentence does not swallow the full stop -- the same trimming the click
   handler does, so what is underlined is what opens. */
static unsigned long tg_gui_link_span(const char *text, unsigned long i,
                                      unsigned long length)
{
    unsigned long n = length - i;
    unsigned long end;

    if ((n > 7UL && strncmp(text + i, "http://", 7) == 0) ||
        (n > 8UL && strncmp(text + i, "https://", 8) == 0) ||
        (n > 4UL && strncmp(text + i, "www.", 4) == 0)) {
        end = i;
        while (end < length && text[end] != ' ' && text[end] != '\t' &&
               text[end] != '\n') {
            ++end;
        }
        while (end > i && (TG_TEXT_IS_MARKER(text[end - 1UL]) ||
                           text[end - 1UL] == '.' || text[end - 1UL] == ',' ||
                           text[end - 1UL] == ';' || text[end - 1UL] == ':' ||
                           text[end - 1UL] == '!' || text[end - 1UL] == '?' ||
                           text[end - 1UL] == ')' || text[end - 1UL] == ']' ||
                           text[end - 1UL] == '>' || text[end - 1UL] == '"')) {
            --end;
        }
        return end - i;
    }
    return 0UL;
}

/* A wrapped line or selection can start inside a URL. Keep the complete
   word's context so its link colour continues on the next line. */
static unsigned long tg_gui_link_remaining(const char *text, unsigned long at,
                                            unsigned long length)
{
    unsigned long start = at;
    unsigned long end;

    while (start > 0UL && text[start - 1UL] != ' ' &&
           text[start - 1UL] != '\t' && text[start - 1UL] != '\n') {
        --start;
    }
    while (start < length && TG_TEXT_IS_MARKER(text[start])) {
        ++start;
    }
    end = start + tg_gui_link_span(text, start, length);
    return end > at ? end - at : 0UL;
}

/* Draws one wrapped line of message text, interpreting the inline markup
   control markers as styling: each marker toggles a TG_GUI_STYLE_* bit, is
   not drawn itself, and the run between markers is drawn in the current style
   via the backend's set_style hook. *style carries across wrapped lines so a
   span that breaks over two lines stays styled. Web links are drawn in
   link_pen and underlined (0.0.8) so a clickable URL looks clickable.
   Backends without set_style get clean text (markers skipped), just
   unstyled. */
/* Set by the bubble's painter for the message it draws: 1 = its spoilers
   were clicked open and show as plain text. */
static int tg_gui_spoilers_shown = 0;

/* The style the backend is given: a spoiler that was opened is no longer
   one. */
static int tg_gui_markup_style(int style)
{
    if ((style & TG_GUI_STYLE_ULINE) != 0) {
        /* underlined words: the backend's underline, in the text's pen */
        style = (style & ~TG_GUI_STYLE_ULINE) | TG_GUI_STYLE_UNDERLINE;
    }
    return tg_gui_spoilers_shown ? (style & ~TG_GUI_STYLE_SPOILER) : style;
}

static void tg_gui_draw_markup(tg_gui_backend *backend, int pen, int link_pen,
                               int x, int baseline, const char *text,
                               unsigned long from, unsigned long length,
                               int *style)
{
    unsigned long run_start = from;
    unsigned long text_length = (unsigned long)strlen(text);
    unsigned long link_left = tg_gui_link_remaining(text, from, text_length);
    unsigned long to = from + length;
    unsigned long i;

    for (i = from; i <= to; ++i) {
        int toggle = 0;
        int boundary = 0;

        if (i < to) {
            switch (text[i]) {
            case TG_TEXT_MARKER_BOLD:
                toggle = TG_GUI_STYLE_BOLD;
                break;
            case TG_TEXT_MARKER_ITALIC:
                toggle = TG_GUI_STYLE_ITALIC;
                break;
            case TG_TEXT_MARKER_CODE:
                toggle = TG_GUI_STYLE_CODE;
                break;
            case TG_TEXT_MARKER_STRIKE:
                toggle = TG_GUI_STYLE_STRIKE;
                break;
            case TG_TEXT_MARKER_UNDERLINE:
                toggle = TG_GUI_STYLE_ULINE;
                break;
            case TG_TEXT_MARKER_SPOILER:
                toggle = TG_GUI_STYLE_SPOILER;
                break;
            case TG_TEXT_MARKER_LINK:
                /* words that are a link: underlined, in the link's pen */
                toggle = TG_GUI_STYLE_UNDERLINE;
                break;
            case TG_TEXT_MARKER_NOTE:
                toggle = TG_GUI_STYLE_NOTE;
                break;
            default:
                break;
            }
            if (link_left == 0UL &&
                (i == 0UL || text[i - 1UL] == ' ' || text[i - 1UL] == '\t' ||
                 text[i - 1UL] == '\n' || TG_TEXT_IS_MARKER(text[i - 1UL]))) {
                unsigned long span = tg_gui_link_span(text, i, text_length);

                if (span > 0UL) {
                    link_left = span;
                    boundary = 1; /* flush the plain run before the link */
                }
            }
        }
        if (toggle != 0 || boundary || i == to) {
            if (i > run_start) {
                if (backend->set_style != 0) {
                    backend->set_style(
                        backend,
                        tg_gui_markup_style(link_left > 0UL && !boundary
                                                ? (*style |
                                                   TG_GUI_STYLE_UNDERLINE)
                                                : *style));
                }
                backend->draw_text(backend,
                                   ((link_left > 0UL && !boundary) ||
                                    (*style & TG_GUI_STYLE_UNDERLINE) != 0)
                                       ? link_pen : pen,
                                   x, baseline, text + run_start,
                                   i - run_start);
                x += backend->text_width(backend, text + run_start,
                                         i - run_start);
            }
            if (toggle != 0) {
                *style ^= toggle;
                run_start = i + 1UL;
            } else {
                run_start = i; /* link boundary: the run resumes here */
            }
        }
        if (link_left > 0UL && i < to) {
            --link_left;
            if (link_left == 0UL) {
                /* Link ends AFTER this char: flush it in link style now. */
                unsigned long end = i + 1UL;

                if (end > run_start) {
                    if (backend->set_style != 0) {
                        backend->set_style(
                            backend, tg_gui_markup_style(
                                         *style | TG_GUI_STYLE_UNDERLINE));
                    }
                    backend->draw_text(backend, link_pen, x, baseline,
                                       text + run_start, end - run_start);
                    x += backend->text_width(backend, text + run_start,
                                             end - run_start);
                }
                run_start = end;
            }
        }
    }
}

/* The read-receipt mark drawn after an own message's timestamp. The bitmap fonts
   carry no check glyph, so we draw a real tick by hand (like the jump button's
   triangle): 1 check = sent (in the cloud), 2 = read by the peer. Telegram has no
   distinct "delivered to device" state for cloud chats, so there is no third
   mark. Returns 0 (none) / 1 (sent) / 2 (read) -- 0 for incoming + unsent echoes. */
static int tg_gui_check_count(const tg_gui_message *message)
{
    if (message->is_own) {
        if (message->read_state == TG_GUI_READ_SEEN) {
            return 2;
        }
        if (message->read_state == TG_GUI_READ_SENT) {
            return 1;
        }
    }
    return 0;
}

/* One check's side length for a given line height (a tick is ~square). Kept to
   ~half the line so it sits on the timestamp baseline without out-growing the
   digits and bleeding into the text line above (was lh-3, too tall on big OS4
   fonts). */
static int tg_gui_check_size(int lh)
{
    int ch = lh / 2;

    return (ch < 5) ? 5 : ch;
}

/* Pixel width the status line must reserve for `count` checks: the second check
   overlaps the first by half (Telegram-style), so two are 1.5 ticks wide. */
static int tg_gui_check_width(int count, int lh)
{
    int ch = tg_gui_check_size(lh);

    if (count <= 0) {
        return 0;
    }
    return (count >= 2) ? (ch + ((ch + 1) / 2)) : ch;
}

/* A short axis-aligned-stepped line (the backend has only fill_rect / draw_text),
   `t` px thick -- enough to render a clean tick at status-line sizes. */
static void tg_gui_draw_seg(tg_gui_backend *backend, int pen, int x0, int y0,
                            int x1, int y1, int t)
{
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int dy = (y1 > y0) ? (y1 - y0) : (y0 - y1);
    int steps = (dx > dy) ? dx : dy;
    int i;

    if (steps < 1) {
        steps = 1;
    }
    for (i = 0; i <= steps; ++i) {
        int x = x0 + (((x1 - x0) * i) / steps);
        int y = y0 + (((y1 - y0) * i) / steps);

        backend->fill_rect(backend, pen, tg_gui_make_rect(x, y, t, t));
    }
}

/* One tick with its top-left at (x, top), side `ch`: a short down-right arm into
   the bottom vertex, then a long up-right arm. */
static void tg_gui_draw_one_check(tg_gui_backend *backend, int pen, int x,
                                  int top, int ch, int t)
{
    int vx = x + ((ch * 2) / 5); /* the bottom vertex, ~0.4 from the left */
    int vy = top + ch - 1;

    tg_gui_draw_seg(backend, pen, x, top + ((ch + 1) / 2), vx, vy, t);
    tg_gui_draw_seg(backend, pen, vx, vy, x + ch - 1, top, t);
}

/* The receipt mark sitting on the status baseline: one tick for sent, two for
   read. The read pair is drawn in the azure read pen so it changes colour when
   the peer reads the message (the sent tick uses the dim timestamp pen). */
static void tg_gui_draw_checks(tg_gui_backend *backend, int x, int baseline,
                               int lh, int count, int sent_pen)
{
    int ch = tg_gui_check_size(lh);
    int t = (ch >= 9) ? 2 : 1;
    int top = baseline - ch;
    int pen = (count >= 2) ? TG_GUI_PEN_READ : sent_pen;

    if (count <= 0) {
        return;
    }
    tg_gui_draw_one_check(backend, pen, x, top, ch, t);
    if (count >= 2) {
        tg_gui_draw_one_check(backend, pen, x + ((ch + 1) / 2), top, ch, t);
    }
}

/* The eye before a channel post's count of views, in the time row: an
   almond with its pupil, 9 by 5 (twice that under a big font), drawn with
   the fills the backend has. */
static int tg_gui_eye_scale(int lh)
{
    return (lh >= 22) ? 2 : 1;
}

static int tg_gui_eye_width(int lh)
{
    return 9 * tg_gui_eye_scale(lh) + 3;
}

static void tg_gui_draw_eye(tg_gui_backend *backend, int pen, int x,
                            int baseline, int lh)
{
    static const signed char runs[7][3] = {
        {0, 2, 5}, {1, 1, 1}, {1, 7, 1}, {2, 0, 1},
        {2, 3, 3}, {2, 8, 1}, {4, 2, 5}
    };
    int s = tg_gui_eye_scale(lh);
    int top = baseline - 6 * s;
    int i;

    for (i = 0; i < 7; ++i) {
        backend->fill_rect(backend, pen,
                           tg_gui_make_rect(x + runs[i][1] * s,
                                            top + runs[i][0] * s,
                                            runs[i][2] * s, s));
    }
    /* the lower lid mirrors the upper one */
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x + 1 * s, top + 3 * s, s, s));
    backend->fill_rect(backend, pen,
                       tg_gui_make_rect(x + 7 * s, top + 3 * s, s, s));
}

/* Shared bubble geometry: the wrap, the bubble box and the header/reply
   bands, EXACTLY as the painter lays them out -- used by the painter, the
   char-level hit test and nothing else, so they can never drift apart. */
typedef struct tg_gui_bubble_geom {
    int pad;
    int bubble_x;
    int bubble_w;
    int header_h;
    int reply_h;
    int photo_w;
    int photo_h;
    int photo_gap;
    int top_pad;    /* inside the fill, above the first line */
    int status_gap; /* between the last line and the time row */
    int status_h;   /* the time row: native letters, not the emoji cell */
    int bottom_pad; /* inside the fill, below the time row */
    int reaction_h;
    int line_count;
    unsigned long starts[TG_GUI_WRAP_MAX_LINES];
    unsigned long lengths[TG_GUI_WRAP_MAX_LINES];
} tg_gui_bubble_geom;

#if defined(__m68k__)
#define TG_GUI_INLINE_PHOTO_MAX_W 256
#define TG_GUI_INLINE_PHOTO_MAX_H 256
#else
#define TG_GUI_INLINE_PHOTO_MAX_W 448
#define TG_GUI_INLINE_PHOTO_MAX_H 448
#endif

static void tg_gui_photo_geometry(const tg_gui_message *message,
                                  int content_w, int *out_w, int *out_h)
{
    int max_w;
    int w;
    int h;

    *out_w = 0;
    *out_h = 0;
    if (message == 0 || !message->has_photo ||
        message->photo_width == 0UL || message->photo_height == 0UL ||
        content_w <= 0) {
        return;
    }
    /* Photos use roughly 60% of the transcript column. This leaves visible
       chat context around them while allowing a substantially larger source
       than the first 0.0.9 candidate. */
    max_w = (content_w * 3) / 4;
    if (max_w > TG_GUI_INLINE_PHOTO_MAX_W) {
        max_w = TG_GUI_INLINE_PHOTO_MAX_W;
    }
    if (max_w > TG_GUI_STICKER_MAX_W &&
        tg_gui_message_is_sticker_still(message)) {
        max_w = TG_GUI_STICKER_MAX_W; /* a sticker is a small picture */
    }
    if (max_w < 1) {
        max_w = 1;
    }
    if (max_w > content_w) {
        max_w = content_w;
    }
    w = (message->photo_width < (unsigned long)max_w)
            ? (int)message->photo_width : max_w;
    h = (int)((message->photo_height * (unsigned long)w) /
              message->photo_width);
    if (h < 1) {
        h = 1;
    }
    if (h > TG_GUI_INLINE_PHOTO_MAX_H) {
        w = (int)(((unsigned long)w * TG_GUI_INLINE_PHOTO_MAX_H) /
                  (unsigned long)h);
        h = TG_GUI_INLINE_PHOTO_MAX_H;
    }
    if (w < 1) {
        w = 1;
    }
    *out_w = w;
    *out_h = h;
}

/* A message joins the run above it when both are incoming, from the same
   sender, with nothing else (an own message, a day separator, a system line)
   between them: the sender name then shows only on the first of the run, the
   way the desktop client groups a busy conversation. Pure derivation from
   the two neighbours, so every geometry consumer computes the same answer. */
/* Whether a line with the date goes above this message: it has a date and
   the nearest dated message above it, if any, is from another day. Rows with
   no time yet (the echo of a message just sent) neither start nor break a
   day. Pure, like the grouping below, so every geometry consumer agrees. */
static int tg_gui_message_day_break(const tg_gui_state *state, int index)
{
    unsigned long day;
    int j;

    if (state == 0 || index < 0 || index >= state->message_count) {
        return 0;
    }
    day = state->messages[index].day;
    if (day == 0UL) {
        return 0;
    }
    for (j = index - 1; j >= 0; --j) {
        if (state->messages[j].day != 0UL) {
            return state->messages[j].day != day;
        }
    }
    return 1;
}

/* 0.9 step 12: the calendar's arithmetic, Gregorian, no library time. */
int tg_gui_month_days(int year, int month)
{
    static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30,
                                 31};

    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && ((year % 4 == 0 && year % 100 != 0) ||
                       year % 400 == 0)) {
        return 29;
    }
    return days[month - 1];
}

int tg_gui_month_first_weekday(int year, int month)
{
    /* Sakamoto's: 0 = Sunday, turned to 0 = Monday */
    static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = month < 3 ? year - 1 : year;
    int w;

    if (month < 1 || month > 12) {
        return 0;
    }
    w = (y + y / 4 - y / 100 + y / 400 + t[month - 1] + 1) % 7;
    return (w + 6) % 7;
}

/* "Today", "Yesterday", or the day and the month, with the year when it is
   not the current one (or when today is unknown). */
void tg_gui_day_label(const tg_gui_state *state, unsigned long day,
                      char *out, unsigned long size)
{
    static const long months[12] = {
        MSG_G_JANUARY, MSG_G_FEBRUARY, MSG_G_MARCH, MSG_G_APRIL, MSG_G_MAY,
        MSG_G_JUNE, MSG_G_JULY, MSG_G_AUGUST, MSG_G_SEPTEMBER, MSG_G_OCTOBER,
        MSG_G_NOVEMBER, MSG_G_DECEMBER
    };
    static const char *const months_en[12] = {
        MSG_G_JANUARY_STR, MSG_G_FEBRUARY_STR, MSG_G_MARCH_STR,
        MSG_G_APRIL_STR, MSG_G_MAY_STR, MSG_G_JUNE_STR, MSG_G_JULY_STR,
        MSG_G_AUGUST_STR, MSG_G_SEPTEMBER_STR, MSG_G_OCTOBER_STR,
        MSG_G_NOVEMBER_STR, MSG_G_DECEMBER_STR
    };
    time_t when;
    struct tm *parts;
    int year;

    if (out == 0 || size < 24UL) {
        return;
    }
    out[0] = '\0';
    if (day == 0UL) {
        return;
    }
    if (state->today != 0UL && day == state->today) {
        tg_gui_copy(out, size, TG_STR(MSG_G_TODAY));
        return;
    }
    if (state->today != 0UL && day + 1UL == state->today) {
        tg_gui_copy(out, size, TG_STR(MSG_G_YESTERDAY));
        return;
    }
    year = -1;
    if (state->today != 0UL) {
        when = (time_t)((state->today - 1UL) * TG_GUI_DAY_SECONDS);
        parts = gmtime(&when);
        if (parts != 0) {
            year = parts->tm_year;
        }
    }
    when = (time_t)((day - 1UL) * TG_GUI_DAY_SECONDS);
    parts = gmtime(&when);
    if (parts == 0 || parts->tm_mon < 0 || parts->tm_mon > 11) {
        return;
    }
    if (parts->tm_year == year) {
        sprintf(out, "%d %.9s", parts->tm_mday % 100,
                tg_str(months[parts->tm_mon], months_en[parts->tm_mon]));
    } else {
        sprintf(out, "%d %.9s %d", parts->tm_mday % 100,
                tg_str(months[parts->tm_mon], months_en[parts->tm_mon]),
                (parts->tm_year + 1900) % 10000);
    }
}

int tg_gui_message_is_sticker_still(const tg_gui_message *message)
{
    /* Among the documents only a sticker is nothing but its picture. */
    return message != 0 && message->has_document && message->has_photo &&
           message->photo_only;
}

/* The air between two parts of an album, in place of the usual six. */
#define TG_GUI_ALBUM_GAP 1
/* What a message's place in a run changes of its bubble. */
#define TG_GUI_RUN_SENDER 1     /* the sender's name stands above already */
#define TG_GUI_RUN_ALBUM_PREV 2 /* it goes on the album part above it */
#define TG_GUI_RUN_ALBUM_NEXT 4 /* the album goes on in the part below */
/* The bubble needs no name of its own. */
#define TG_GUI_RUN_NAMELESS (TG_GUI_RUN_SENDER | TG_GUI_RUN_ALBUM_PREV)

/* Messages `index` and `index + 1` are two parts of one album: the same
   id, the same side of the chat, the same day. */
static int tg_gui_album_joined(const tg_gui_state *state, int index)
{
    const tg_gui_message *a;
    const tg_gui_message *b;

    if (index < 0 || index + 1 >= state->message_count) {
        return 0;
    }
    a = &state->messages[index];
    b = &state->messages[index + 1];
    return (a->album_hi != 0UL || a->album_lo != 0UL) &&
           a->album_hi == b->album_hi && a->album_lo == b->album_lo &&
           !a->is_system && !b->is_system && a->is_own == b->is_own &&
           !tg_gui_message_day_break(state, index + 1);
}

/* The TG_GUI_RUN_ bits of a message. An album, the photos or files sent
   together, arrives as one message each: its parts are drawn as one
   block, close together, with one name above and one time below. */
static int tg_gui_message_grouped(const tg_gui_state *state, int index)
{
    const tg_gui_message *m;
    const tg_gui_message *prev;
    int run = 0;

    if (state == 0 || index < 0 || index >= state->message_count) {
        return 0;
    }
    if (tg_gui_album_joined(state, index - 1)) {
        run |= TG_GUI_RUN_ALBUM_PREV;
    }
    if (tg_gui_album_joined(state, index)) {
        run |= TG_GUI_RUN_ALBUM_NEXT;
    }
    if (index == 0) {
        return run;
    }
    m = &state->messages[index];
    prev = &state->messages[index - 1];
    if (m->is_own || m->is_system || prev->is_own || prev->is_system ||
        tg_gui_message_day_break(state, index)) {
        return run;
    }
    if (m->sender[0] == '\0' || strcmp(m->sender, prev->sender) != 0) {
        return run;
    }
    return run | TG_GUI_RUN_SENDER;
}

/* What stands in for an image that is not being drawn: the marker with the
   click target that opens the viewer on demand. It says "[Photo]" for a photo,
   but a sticker's own label ("[Sticker :)]") says more for the same space, and
   for a photo_only message that label IS the whole message text. Anything
   longer than a marker falls back, so the box never grows into a paragraph. */
#define TG_GUI_PHOTO_PLACEHOLDER_MAX 24U
static const char *tg_gui_photo_placeholder(const tg_gui_message *message)
{
    const char *label = message->text + message->fwd_len;

    if (message->photo_only && label[0] == '[' &&
        strlen(label) < TG_GUI_PHOTO_PLACEHOLDER_MAX) {
        return label;
    }
    return TG_STR(MSG_S_LBL_PHOTO);
}

/* The pictures of who reacted: the avatars setting, seen by the paint that
   draws the chips (tg_gui_paint_main). Off, the faces are coloured discs of
   the same size, so the layout never depends on it. */
static int tg_gui_reaction_pictures = 0;

/* Who reacted on chip `item`, drawn as small overlapping faces from x on a
   chip ih high at y; returns the width they take. With draw 0 it only
   measures. */
static int tg_gui_reaction_faces(tg_gui_backend *backend,
                                 const tg_reactions *reactions, int item,
                                 int x, int y, int ih, int chip_pen, int draw)
{
    int d = ih - 4;
    int step;
    int n = 0;
    int k;

    if (d < 6) d = 6;
    step = (d * 2) / 3;
    for (k = 0; k < reactions->recent_count && k < TG_REACTION_RECENT_MAX; ++k) {
        unsigned long hi;
        unsigned long lo;
        int at;
        tg_gui_rect face;

        if (!tg_reactions_recent(reactions, k, &at, &hi, &lo) || at != item)
            continue;
        if (draw) {
            face = tg_gui_make_rect(x + n * step, y + (ih - d) / 2, d, d);
            if (n > 0) {
                /* a ring of the chip's colour parts it from the one before */
                tg_gui_fill_pill(backend, chip_pen,
                    tg_gui_make_rect(face.x - 1, face.y - 1, d + 2, d + 2));
            }
            backend->round_bg = chip_pen;
            if (!tg_gui_reaction_pictures || backend->avatar_image == 0 ||
                !backend->avatar_image(backend, hi, lo, face)) {
                backend->avatar_fill(backend,
                                     (int)(lo % TG_GUI_AVATAR_COLORS), face);
            }
        }
        ++n;
    }
    return n > 0 ? d + (n - 1) * step : 0;
}

/* One layout for measuring and painting the reaction chips. A narrow window
   wraps whole chips, so the transcript's kept heights and hit rows agree.
   When the message has three reactions at most and Telegram said whose they
   are, each chip shows their faces in place of its count. */
static int tg_gui_reactions_layout(tg_gui_backend *backend,
                                    const tg_reactions *reactions, int width,
                                    int lh, int x, int y, int top, int bottom,
                                    int draw, int *widest)
{
    int i;
    int dx = 0;
    int dy = 0;
    int ih = lh + 4;
    /* Room at each end of the pill: its ends are half circles, and with
       four pixels the count ran into the curve (seen on a wide font). */
    int pad = ih / 2 - 2;
    int cpad; /* this chip's: the small one where the column is very narrow */
    int w;
    int gi;
    int n;
    int faces;
    char symbol[8];
    char label[32];

    *widest = 0;
    if (pad < 5) pad = 5;
    if (reactions->count == 0 || width <= 0) return 0;
    faces = tg_reactions_faces(reactions);
    for (i = 0; i < reactions->count && i < TG_REACTION_MAX; ++i) {
        const tg_reaction *reaction = &reactions->items[i];
        unsigned long cp = tg_reaction_codepoint(reaction);
        int chip_pen = reaction->chosen ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_SURFACE;
        int text_pen = reaction->chosen ? TG_GUI_PEN_ACCENT_TEXT
                                        : TG_GUI_PEN_TEXT;

        memset(symbol, 0, sizeof(symbol));
        gi = tg_gui_emoji_index_of(cp);
        if (gi < 0 || !tg_gui_emoji_encode((unsigned long)gi, symbol)) {
            n = (int)tg_mtproto_display_codepoint_to_latin1(cp, symbol,
                                                           sizeof(symbol));
            if (n == 0 || symbol[0] == '\0') strcpy(symbol, "*");
        }
        cpad = pad;
        if (faces) {
            /* the emoji, the faces, and "+" on the account's own */
            int sw;
            int fw = tg_gui_reaction_faces(backend, reactions, i, 0, 0, ih,
                                           chip_pen, 0);
            int mw = reaction->chosen
                         ? backend->text_width(backend, "+", 1UL) + 2 : 0;

            sprintf(label, "%.7s", symbol);
            sw = backend->text_width(backend, label,
                                     (unsigned long)strlen(label));
            w = sw + 4 + fw + mw + 2 * cpad;
            if (fw > 0 && w <= width) {
                if (dx > 0 && dx + w > width) { dx = 0; dy += ih + 2; }
                if (dx + w > *widest) *widest = dx + w;
                if (draw && y + dy >= top && y + dy + ih <= bottom) {
                    int fx = x + dx + cpad + sw + 4;

                    backend->round_bg = TG_GUI_PEN_WINDOW;
                    tg_gui_fill_pill(backend, chip_pen,
                                     tg_gui_make_rect(x + dx, y + dy, w, ih));
                    tg_gui_draw_clipped(backend, text_pen, x + dx + cpad,
                        tg_gui_centred_baseline(backend, y + dy, ih), label,
                        sw);
                    (void)tg_gui_reaction_faces(backend, reactions, i, fx,
                                                y + dy, ih, chip_pen, 1);
                    if (mw > 0) {
                        tg_gui_draw_clipped(backend, text_pen, fx + fw + 2,
                            tg_gui_centred_baseline(backend, y + dy, ih), "+",
                            mw);
                    }
                }
                dx += w + 4;
                continue;
            }
            /* no room for the faces: the count, as without them */
        }
        sprintf(label, "%.7s %lu%.1s", symbol, tg_reaction_count(reaction),
                reaction->chosen ? "+" : "");
        w = backend->text_width(backend, label, (unsigned long)strlen(label)) +
            2 * cpad;
        if (w > width) {
            /* The picture and long emoticons yield to the count first. */
            sprintf(label, "* %lu%.1s", tg_reaction_count(reaction),
                    reaction->chosen ? "+" : "");
            w = backend->text_width(backend, label,
                                     (unsigned long)strlen(label)) + 2 * cpad;
            if (w > width) {
                /* ...and then the room at the ends */
                cpad = 4;
                w = backend->text_width(backend, label,
                                         (unsigned long)strlen(label)) + 8;
                if (w > width) w = width;
            }
        }
        if (dx > 0 && dx + w > width) { dx = 0; dy += ih + 2; }
        if (dx + w > *widest) *widest = dx + w;
        if (draw && y + dy >= top && y + dy + ih <= bottom) {
            backend->round_bg = TG_GUI_PEN_WINDOW;
            tg_gui_fill_pill(backend, chip_pen,
                             tg_gui_make_rect(x + dx, y + dy, w, ih));
            tg_gui_draw_clipped(backend, text_pen, x + dx + cpad,
                tg_gui_centred_baseline(backend, y + dy, ih), label,
                w - 2 * cpad);
        }
        dx += w + 4;
    }
    return dy + ih + 2;
}

static void tg_gui_bubble_geometry(tg_gui_backend *backend,
                                   const tg_gui_message *message, int area_x,
                                   int area_w, int lh, int inline_photos,
                                   int grouped, tg_gui_bubble_geom *geo)
{
    int max_bubble_w;
    int widest;
    int k;
    int has_time;
    int time_w;
    int check_count;
    int has_mark;
    int read_mark_w;
    int status_w;
    int reaction_w;

    geo->pad = 8;
    max_bubble_w = (area_w * 78) / 100;
    if (max_bubble_w < 40) {
        /* Narrow window: keep a right gutter rather than touching the edge. */
        max_bubble_w = (area_w > 2 * geo->pad) ? (area_w - 2 * geo->pad)
                                               : area_w;
    }
    if (message->has_photo && !inline_photos) {
        const char *ph = tg_gui_photo_placeholder(message);

        geo->photo_w = backend->text_width(backend, ph,
                                           (unsigned long)strlen(ph));
        geo->photo_h = lh;
    } else {
        tg_gui_photo_geometry(message, max_bubble_w - (2 * geo->pad),
                              &geo->photo_w, &geo->photo_h);
    }
    geo->photo_gap = geo->photo_h > 0 ? 4 : 0;
    if (message->photo_only && geo->photo_h > 0 && message->fwd_len == 0U) {
        geo->line_count = 0; /* the downloaded image replaces "[Photo]" */
    } else {
        geo->line_count = tg_gui_wrap(
            backend, message->text, max_bubble_w - (2 * geo->pad),
            geo->starts, geo->lengths, TG_GUI_WRAP_MAX_LINES);
        if (geo->line_count <= 0) {
            geo->line_count = 1;
            geo->starts[0] = 0UL;
            geo->lengths[0] = 0UL;
        }
        if (message->photo_only && geo->photo_h > 0) {
            /* ...but not the line that says where it was forwarded from:
               the lines of that one stay, the label after it goes. */
            int kept = 0;

            while (kept < geo->line_count &&
                   geo->starts[kept] < (unsigned long)message->fwd_len) {
                ++kept;
            }
            geo->line_count = kept;
        }
    }
    widest = geo->photo_w;
    for (k = 0; k < geo->line_count; ++k) {
        int w;

        w = tg_gui_marked_width(backend, message->text, geo->starts[k],
                                geo->starts[k] + geo->lengths[k]);
        if (w > widest) {
            widest = w;
        }
    }
    has_time = (message->time[0] != '\0');
    time_w = has_time ? backend->text_width(
                            backend, message->time,
                            (unsigned long)strlen(message->time))
                      : 0;
    if (has_time && message->has_views) {
        time_w += tg_gui_eye_width(lh); /* the eye before the count */
    }
    check_count = tg_gui_check_count(message);
    has_mark = (check_count > 0);
    read_mark_w = has_mark ? tg_gui_check_width(check_count, lh) : 0;
    status_w = time_w + read_mark_w + ((has_time && has_mark) ? 4 : 0);
    if (status_w > widest) {
        widest = status_w; /* the bubble must hold the timestamp/receipt line */
    }
    if (message->reply_text[0] != '\0') {
        int reply_w;

        reply_w = backend->text_width(backend, "> ", 2UL) +
                  tg_gui_marked_width(
                      backend, message->reply_text, 0UL,
                      (unsigned long)strlen(message->reply_text));
        if (reply_w > widest) {
            widest = reply_w; /* the quoted reference line must fit too */
        }
    }
    (void)tg_gui_reactions_layout(backend, &message->reactions,
        max_bubble_w - 2 * geo->pad, lh, 0, 0, 0, 0, 0, &reaction_w);
    if (reaction_w > widest) widest = reaction_w;
    geo->bubble_w = widest + (2 * geo->pad);
    if (geo->bubble_w > max_bubble_w) {
        geo->bubble_w = max_bubble_w;
    }
    geo->reaction_h = tg_gui_reactions_layout(backend, &message->reactions,
        geo->bubble_w - 2 * geo->pad, lh, 0, 0, 0, 0, 0, &reaction_w);
    geo->bubble_x = message->is_own ? (area_x + area_w - geo->bubble_w)
                                    : area_x;
    /* lh + lh/2: gap below the sender-name baseline wider than the font
       descent (see the painter). A grouped message drops the name entirely
       and keeps a hair of air so the run still reads as separate bubbles. */
    geo->header_h = (message->is_own || (grouped & TG_GUI_RUN_NAMELESS))
                        ? 0 : (lh + (lh / 2));
    geo->reply_h = (message->reply_text[0] != '\0') ? lh : 0;
    /* Vertical air is measured from the letters. With emoji on, a line is
       an emoji tall and small letters already float in its middle: the
       first line used to start on the fill's top edge, which left text a
       few pixels from it, while the time sat at the foot of another
       emoji-tall row, which left a wide gap above it. So the padding
       above shrinks by what the cell already gives, and the time row is
       as tall as the letters it holds. */
    {
        int nlh = tg_gui_native_line_height(backend);
        int slack = (lh > nlh) ? (lh - nlh) / 2 : 0;

        geo->top_pad = (slack < 2) ? 3 - slack : 1;
        geo->status_gap = (slack < 1) ? 1 : 0;
        geo->status_h = nlh;
        geo->bottom_pad = 3;
    }
}

/* The bubble fill with its corners clipped: a three-row step (3,1,1) above
   and below a full-width body, which reads as a rounded rectangle at every
   size the transcript produces. Costs four extra fills, no new pens. Each
   rounded edge is skipped when the viewport clip cut that edge, so a bubble
   crossing the top or bottom of the transcript stays flush there. */
static void tg_gui_fill_bubble(tg_gui_backend *backend, int pen, int x,
                               int top, int w, int h, int round_top,
                               int round_bottom)
{
    int r = 3;
    int body_top = top;
    int body_h = h;

    if (w <= 0 || h <= 0) {
        return;
    }
    if (w < (2 * r) + 2 || h < (2 * r) + ((round_top && round_bottom) ? r : 1)) {
        round_top = 0;
        round_bottom = 0;
    }
    if (round_top) {
        backend->fill_rect(backend, pen, tg_gui_make_rect(x + r, top, w - (2 * r), 1));
        backend->fill_rect(backend, pen, tg_gui_make_rect(x + 1, top + 1, w - 2, 2));
        body_top += r;
        body_h -= r;
    }
    if (round_bottom) {
        backend->fill_rect(backend, pen,
                           tg_gui_make_rect(x + 1, top + h - r, w - 2, 2));
        backend->fill_rect(backend, pen,
                           tg_gui_make_rect(x + r, top + h - 1, w - (2 * r), 1));
        body_h -= r;
    }
    backend->fill_rect(backend, pen, tg_gui_make_rect(x, body_top, w, body_h));
}

/* The right edge and the bottom of the bubble painted last: where a channel
   post's share button goes. */
static int tg_gui_last_bubble_right = 0;
static int tg_gui_last_bubble_bottom = 0;

/* 0.9 step 12: the share glyph, an arrow leaving to the right and up,
   12 wide (bit 11 = left column). */
static const unsigned short tg_gui_share_rows[10] = {
    0x010, 0x018, 0x01c, 0x1fe, 0x3ff, 0x7fe, 0xe1c, 0xc18, 0xc10, 0x800
};
#define TG_GUI_SHARE_W 18

static void tg_gui_paint_share_button(tg_gui_backend *backend, int x, int y)
{
    int r;

    for (r = 0; r < 10; ++r) {
        int c = 0;

        while (c < 12) {
            int start;

            if ((tg_gui_share_rows[r] & (1U << (11 - c))) == 0U) {
                ++c;
                continue;
            }
            start = c++;
            while (c < 12 && (tg_gui_share_rows[r] & (1U << (11 - c))) != 0U) {
                ++c;
            }
            backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                               tg_gui_make_rect(x + 3 + start, y + 4 + r,
                                                c - start, 1));
        }
    }
}

int tg_gui_share_hit(const tg_gui_state *state, int x, int y)
{
    int i;

    if (state == 0 || state->msg_cached <= 0) {
        return -1;
    }
    for (i = 0; i < state->message_count && i < state->msg_cached; ++i) {
        if (state->share_w[i] != 0 && x >= state->share_x[i] &&
            x < state->share_x[i] + state->share_w[i] &&
            y >= state->share_y[i] &&
            y < state->share_y[i] + state->share_w[i]) {
            return i;
        }
    }
    return -1;
}

static int tg_gui_paint_bubble(tg_gui_backend *backend,
                               const tg_gui_message *message, int area_x,
                               int area_w, int y, int lh, int top, int bottom,
                               long sel_lo, long sel_hi, int inline_photos,
                               int grouped, tg_gui_rect *out_photo,
                               int *out_x)
{
    int style;
    unsigned long starts[TG_GUI_WRAP_MAX_LINES];
    unsigned long lengths[TG_GUI_WRAP_MAX_LINES];
    int pad;
    int line_count;
    int k;
    int bubble_w;
    int bubble_x;
    int bubble_h;
    int header_h;
    int fill_pen;
    int text_pen;
    int time_pen;
    int has_time;
    int time_w;
    int eye_w;
    int has_reply;
    int reply_h;
    int photo_w;
    int photo_h;
    int photo_gap;
    int top_pad;
    int status_gap;
    int status_h;
    int bottom_pad;
    int content_y;
    int check_count;
    int read_mark_w;
    int has_mark;
    int has_status;
    int status_w;

    {
        tg_gui_bubble_geom geo;

        tg_gui_bubble_geometry(backend, message, area_x, area_w, lh,
                               inline_photos, grouped, &geo);
        pad = geo.pad;
        line_count = geo.line_count;
        for (k = 0; k < line_count; ++k) {
            starts[k] = geo.starts[k];
            lengths[k] = geo.lengths[k];
        }
        bubble_w = geo.bubble_w;
        header_h = geo.header_h;
        reply_h = geo.reply_h;
        photo_w = geo.photo_w;
        photo_h = geo.photo_h;
        photo_gap = geo.photo_gap;
        top_pad = geo.top_pad;
        status_gap = geo.status_gap;
        status_h = geo.status_h;
        bottom_pad = geo.bottom_pad;
        bubble_x = geo.bubble_x;
    }
    if (out_x != 0) {
        *out_x = bubble_x;
    }
    content_y = y + header_h + top_pad; /* reply, photo and text start here */
    has_time = (message->time[0] != '\0');
    time_w = has_time ? backend->text_width(backend, message->time,
                                            (unsigned long)strlen(message->time))
                      : 0;
    eye_w = (has_time && message->has_views) ? tg_gui_eye_width(lh) : 0;
    time_w += eye_w;
    check_count = tg_gui_check_count(message);
    has_mark = (check_count > 0);
    read_mark_w = has_mark ? tg_gui_check_width(check_count, lh)
                           : 0;
    /* an album's time and receipt stand under its last part only */
    has_status = (has_time || has_mark) &&
                 !(grouped & TG_GUI_RUN_ALBUM_NEXT);
    status_w = time_w + read_mark_w + ((has_time && has_mark) ? 4 : 0);
    (void)status_w;
    has_reply = (message->reply_text[0] != '\0');
    /* Reserve a line inside the bubble for the timestamp / read-receipt mark so
       it stays on the coloured background instead of spilling out below it, plus
       one for the quoted-reply reference line when present. */
    bubble_h = header_h + top_pad + reply_h + photo_h + photo_gap +
               (line_count * lh) + (has_status ? status_gap + status_h : 0) +
               bottom_pad;
    tg_gui_last_bubble_right = bubble_x + bubble_w;
    tg_gui_last_bubble_bottom = y + bubble_h;

    if (message->is_own) {
        fill_pen = TG_GUI_PEN_ACCENT;
        text_pen = TG_GUI_PEN_ACCENT_TEXT;
        time_pen = TG_GUI_PEN_ACCENT_TEXT;
    } else {
        fill_pen = TG_GUI_PEN_SURFACE;
        text_pen = TG_GUI_PEN_TEXT;
        time_pen = TG_GUI_PEN_TEXT_DIM;
        {
            int sender_pen;

            /* Enforce the avatar-tint band here rather than leaning on the
               backend to clamp an out-of-range sender_color. */
            sender_pen = message->sender_color;
            if (sender_pen < 0 || sender_pen >= TG_GUI_AVATAR_COLORS) {
                sender_pen = 0;
            }
            if (!(grouped & TG_GUI_RUN_NAMELESS) && (y + lh) <= bottom &&
                y >= top) {
                backend->draw_text(backend, sender_pen + TG_GUI_PEN_NAME_BASE,
                                   bubble_x + 2,
                                   tg_gui_centred_baseline(backend, y, lh),
                                   message->sender,
                                   (unsigned long)strlen(message->sender));
            }
        }
    }
    if (photo_h > 0 && inline_photos &&
        tg_gui_message_is_sticker_still(message)) {
        /* A sticker has no bubble: its picture stands on the chat's own
           background, the colour its transparent parts were filled with. */
        fill_pen = TG_GUI_PEN_WINDOW;
        time_pen = TG_GUI_PEN_TEXT_DIM;
    }

    /* Clip every drawn part to the transcript bottom so a tall bubble near the
       edge cannot bleed into the input row / status bar on a resized window. */
    {
        int fill_top;
        int fill_bottom;

        fill_top = y + header_h;
        fill_bottom = y + bubble_h;
        if (fill_top < top) {
            fill_top = top;
        }
        if (fill_bottom > bottom) {
            fill_bottom = bottom;
        }
        if (fill_bottom > fill_top) {
            /* the parts of an album meet with square corners */
            tg_gui_fill_bubble(backend, fill_pen, bubble_x, fill_top,
                               bubble_w, fill_bottom - fill_top,
                               fill_top == y + header_h &&
                                   !(grouped & TG_GUI_RUN_ALBUM_PREV),
                               fill_bottom == y + bubble_h &&
                                   !(grouped & TG_GUI_RUN_ALBUM_NEXT));
        }
    }
    if (has_reply) {
        int reply_baseline;

        reply_baseline = tg_gui_centred_baseline(backend, content_y, lh);
        if (content_y >= top && content_y + lh <= bottom) {
            char line[TG_GUI_REPLY_MAX + 4];

            line[0] = '>';
            line[1] = ' ';
            tg_gui_copy(line + 2, sizeof(line) - 2, message->reply_text);
            /* Dimmed, plain (no markup), clipped to the bubble width with "..". */
            tg_gui_draw_clipped(backend, time_pen, bubble_x + pad, reply_baseline,
                                line, bubble_w - (2 * pad));
        }
    }
    if (out_photo != 0) {
        *out_photo = tg_gui_make_rect(0, 0, 0, 0);
    }
    if (photo_h > 0) {
        tg_gui_rect photo_rect;
        tg_gui_rect clip;
        int drawn;

        photo_rect = tg_gui_make_rect(bubble_x + pad,
                                      content_y + reply_h + 2,
                                      photo_w, photo_h);
        if (out_photo != 0) {
            *out_photo = photo_rect;
        }
        clip = tg_gui_make_rect(area_x, top, area_w, bottom - top);
        drawn = 0;
        if (inline_photos && backend->photo_image != 0) {
            drawn = backend->photo_image(backend, message->photo_id_hi,
                                         message->photo_id_lo,
                                         message->photo_width,
                                         message->photo_height,
                                         photo_rect, clip);
        }
        if (!drawn && photo_rect.y + lh >= top && photo_rect.y < bottom) {
            /* A deferred first decode (notably during NEWSIZE) must not leave
               an unexplained empty bubble. The next stable paint replaces
               this marker with the cached canonical image. */
            const char *ph = tg_gui_photo_placeholder(message);

            backend->draw_text(backend, time_pen, photo_rect.x,
                               photo_rect.y + lh, ph,
                               (unsigned long)strlen(ph));
        }
    }
    style = 0;
    for (k = 0; k < line_count; ++k) {
        int baseline;
        int line_top;

        line_top = content_y + reply_h + photo_h + photo_gap + (k * lh);
        baseline = tg_gui_centred_baseline(backend, line_top, lh);
        if (line_top >= top && line_top + lh <= bottom) {
            /* Mouse selection: tint the selected char range of THIS visual
               line before the glyphs go down, so the text stays crisp on the
               SELECT band (same language as the selected sidebar row). */
            if (sel_hi > sel_lo) {
                long ls = (long)starts[k];
                long le = ls + (long)lengths[k];
                long lo = sel_lo > ls ? sel_lo : ls;
                long hi = sel_hi < le ? sel_hi : le;

                if (hi > lo) {
                    int x0 = bubble_x + pad +
                             tg_gui_marked_width(backend, message->text,
                                                 (unsigned long)ls,
                                                 (unsigned long)lo);
                    int sw = tg_gui_marked_width(backend, message->text,
                                                 (unsigned long)lo,
                                                 (unsigned long)hi);
                    int sy = line_top + 1;
                    int sh = lh - 2;

                    if (sy < top) { /* clip to the transcript viewport */
                        sh -= top - sy;
                        sy = top;
                    }
                    if (sy + sh > bottom) {
                        sh = bottom - sy;
                    }
                    if (sw > 0 && sh > 0) {
                        backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                                           tg_gui_make_rect(x0, sy, sw, sh));
                    }
                }
            }
            /* On an OWN bubble the background is the accent blue, where a
               blue link would vanish: use the azure that the read-receipt
               ticks already prove readable there. */
            tg_gui_spoilers_shown = message->spoiler_open;
            tg_gui_draw_markup(backend, text_pen,
                               message->is_own ? TG_GUI_PEN_READ
                                               : TG_GUI_PEN_LINK,
                               bubble_x + pad, baseline,
                               message->text, starts[k], lengths[k], &style);
            tg_gui_spoilers_shown = 0;
        }
    }
    if (backend->set_style != 0) {
        backend->set_style(backend, 0); /* reset before time / next bubble */
    }
    if (has_status) {
        int status_top;
        int status_baseline;
        int status_x;

        /* Its own row below the last text line, right-aligned, inside the
           fill: timestamp then (for own messages) the read-receipt mark. */
        status_top = content_y + reply_h + photo_h + photo_gap +
                     (line_count * lh) + status_gap;
        status_baseline =
            tg_gui_navigation_baseline(backend, status_top, status_h);
        status_x = bubble_x + bubble_w - pad - status_w;
        if (status_x < bubble_x + pad) {
            status_x = bubble_x + pad;
        }
        if (status_top + status_h <= bottom && status_baseline - lh >= top) {
            if (eye_w > 0) {
                tg_gui_draw_eye(backend, time_pen, status_x, status_baseline,
                                lh);
            }
            if (has_time) {
                backend->draw_text(backend, time_pen, status_x + eye_w,
                                   status_baseline, message->time,
                                   (unsigned long)strlen(message->time));
            }
            if (has_mark) {
                int mark_x;

                mark_x = status_x + time_w + ((has_time) ? 4 : 0);
                tg_gui_draw_checks(backend, mark_x, status_baseline, lh,
                                   check_count, time_pen);
            }
        }
    }
    {
        int reaction_w;
        int reaction_h = tg_gui_reactions_layout(backend, &message->reactions,
            bubble_w - 2 * pad, lh, bubble_x + pad, y + bubble_h + 2,
            top, bottom, 1, &reaction_w);

        return bubble_h + reaction_h +
               ((grouped & TG_GUI_RUN_ALBUM_NEXT) ? TG_GUI_ALBUM_GAP : 6);
    }
}

/* The vertical space a message occupies (matching what tg_gui_paint_bubble
   advances y by) without drawing -- used to anchor the newest messages to the
   bottom of the transcript so a fresh send/receive is always visible. */
static int tg_gui_message_height(tg_gui_backend *backend,
                                 const tg_gui_message *message, int area_w,
                                 int lh, int inline_photos, int grouped)
{
    tg_gui_bubble_geom geo;
    int has_time;
    int has_status;

    if (message->is_system) {
        return lh + 6;
    }
    tg_gui_bubble_geometry(backend, message, 0, area_w, lh, inline_photos,
                           grouped, &geo);
    has_time = (message->time[0] != '\0');
    /* The status line also shows for an own message's read-receipt mark even
       when it has no timestamp (the optimistic echo). */
    has_status = (has_time || (tg_gui_check_count(message) > 0)) &&
                 !(grouped & TG_GUI_RUN_ALBUM_NEXT);
    /* bubble_h + the gap, mirroring tg_gui_paint_bubble's return (incl.
       reply line). */
    return geo.header_h + geo.top_pad + geo.reply_h + geo.photo_h +
           geo.photo_gap + (geo.line_count * lh) +
           (has_status ? geo.status_gap + geo.status_h : 0) + geo.bottom_pad +
           geo.reaction_h +
           ((grouped & TG_GUI_RUN_ALBUM_NEXT) ? TG_GUI_ALBUM_GAP : 6);
}

/* Each message keeps the height worked out for it, with a key of everything
   that height depends on: a repaint used to wrap every loaded message again,
   twice (the scroll range, then the rows), and in a busy group on a stock
   A1200 that was some 8500 measurements for 70 texts drawn. The key is a
   32-bit FNV-1a over the text and the fields that change the bubble's
   height, seeded with the paint's own metrics (column width, line height,
   inline photos, and the widths of a few probe strings, which change with
   the font and with the emoji setting). */
static unsigned long tg_gui_layout_mix(unsigned long h, unsigned long v)
{
    int i;

    for (i = 0; i < 4; ++i) {
        h = ((h ^ (v & 0xffUL)) * 16777619UL) & 0xffffffffUL;
        v >>= 8;
    }
    return h;
}

static unsigned long tg_gui_layout_metrics(tg_gui_backend *backend,
                                           int area_w, int lh,
                                           int inline_photos)
{
    static const char probe[] = "abcdefghij klmnopqrstuvwxyz ABCDEFGHIJ";
    char pair[2];
    unsigned long h = 2166136261UL;

    h = tg_gui_layout_mix(h, (unsigned long)area_w);
    h = tg_gui_layout_mix(h, (unsigned long)lh);
    h = tg_gui_layout_mix(h, (unsigned long)(inline_photos ? 1 : 0));
    h = tg_gui_layout_mix(h, (unsigned long)backend->text_width(backend, "M",
                                                                1UL));
    h = tg_gui_layout_mix(h, (unsigned long)backend->text_width(
                                 backend, probe,
                                 (unsigned long)(sizeof(probe) - 1U)));
    if (tg_gui_emoji_encode(0UL, pair)) {
        h = tg_gui_layout_mix(h, (unsigned long)backend->text_width(
                                     backend, pair, 2UL));
    }
    return h;
}

/* tg_gui_message_height through the message's cache. */
static int tg_gui_message_height_kept(const tg_gui_state *state,
                                      tg_gui_backend *backend, int index,
                                      int area_w, int lh, int grouped,
                                      unsigned long metrics)
{
    tg_gui_message *message = (tg_gui_message *)&state->messages[index];
    unsigned long key;
    const char *t;
    /* The line with the date above it is part of the row it opens. */
    int day_h = tg_gui_message_day_break(state, index) ? lh + 6 : 0;

    if (message->is_system) {
        return day_h + lh + 6;
    }
    key = tg_gui_layout_mix(metrics,
                            (unsigned long)((message->is_own ? 1 : 0) |
                                            ((grouped & TG_GUI_RUN_SENDER)
                                                 ? 2 : 0) |
                                            ((grouped &
                                              TG_GUI_RUN_ALBUM_PREV)
                                                 ? 128 : 0) |
                                            ((grouped &
                                              TG_GUI_RUN_ALBUM_NEXT)
                                                 ? 256 : 0) |
                                            (message->reply_text[0] ? 4 : 0) |
                                            (message->has_photo ? 8 : 0) |
                                            (message->photo_only ? 16 : 0) |
                                            (message->time[0] ? 32 : 0) |
                                            (tg_gui_check_count(message) > 0
                                                 ? 64 : 0)));
    key = tg_gui_layout_mix(key, message->photo_width);
    key = tg_gui_layout_mix(key, message->photo_height);
    {
        const unsigned char *bytes = (const unsigned char *)&message->reactions;
        unsigned long i;

        for (i = 0UL; i < sizeof(message->reactions); ++i)
            key = tg_gui_layout_mix(key, bytes[i]);
    }
    for (t = message->text; *t != '\0'; ++t) {
        key = ((key ^ (unsigned char)*t) * 16777619UL) & 0xffffffffUL;
    }
    if (key == 0UL) {
        key = 1UL;
    }
    if (message->layout_key != key) {
        message->layout_h = tg_gui_message_height(
            backend, message, area_w, lh, state->inline_photos, grouped);
        message->layout_key = key;
    }
    return day_h + message->layout_h;
}

/* Draws just the bottom composer row: the input box, the typed text (or the
   placeholder / idle text) with the blinking caret, and the Send button.
   Factored out of tg_gui_paint_main so the caret blink (tg_gui_paint_caret) can
   repaint ONLY this strip instead of the whole window -- a full repaint twice a
   second was visible as a constant refresh on slow planar displays (OS3). The
   geometry is recomputed from the backend so it matches tg_gui_paint_main. */
/* Composer box geometry. The input box grows to WRAP a long message instead of
   running it off the right edge, capped so it never eats the transcript. Shared
   by the input-row painter, tg_gui_paint_main (transcript_bottom) and -- via the
   painter-cached state->input_h -- the hit-test, so all three agree. */
#define TG_GUI_INPUT_MAX_ROWS 4

/* Width available for the typed text: from the text origin to just before the
   Send button at width-64. */
static int tg_gui_input_text_w(const tg_gui_state *state, int width, int sidebar_w)
{
    int w;

    w = (width - 64 - (state->emoji_enabled ? TG_GUI_EMOJI_BUTTON_W : 0)) -
        (sidebar_w + 12 + TG_GUI_COMPOSER_LEAD(state)) - 8;
    if (w < 20) {
        w = 20;
    }
    return w;
}

/* The composer's lines: tg_gui_wrap's, plus the empty line that a final
   line feed opens, where the caret stands after Shift+Enter (issue #18:
   without it the caret stayed on the line above, one blank further right,
   and the box grew only at the next key). A message bubble keeps no such
   trailing line, so this stays the composer's own. */
/* A composer holding a long text (a paste of several messages, issue #14)
   is wrapped from near its end only. The box shows the last rows; the whole
   text at every key would cost a slow machine dearly, and past
   TG_GUI_WRAP_MAX_LINES the rows shown would come from the middle. The tail
   starts at a line where it can, so its rows are the ones the whole text
   gives. Returns the offset the wrap starts from. */
#define TG_GUI_INPUT_WRAP_TAIL 1024UL
#define TG_GUI_INPUT_WRAP_TAIL_LINES ((unsigned long)TG_GUI_WRAP_MAX_LINES / 4UL)

static unsigned long tg_gui_input_wrap_base(const char *text,
                                            unsigned long total)
{
    unsigned long base;
    unsigned long i;
    unsigned long breaks = 0UL;

    if (total <= TG_GUI_INPUT_WRAP_TAIL) {
        return 0UL;
    }
    base = total - TG_GUI_INPUT_WRAP_TAIL; /* >= 1 */
    for (i = base; i < total && text[i - 1UL] != '\n'; ++i) {
    }
    if (i < total) {
        base = i; /* the start of a line */
    } else {
        for (i = base; i < total && text[i - 1UL] != ' '; ++i) {
        }
        if (i < total) {
            base = i; /* the start of a word */
        } else if (tg_gui_emoji_pair_at(text, total, base - 1UL, 0)) {
            ++base; /* not between an emoji's two bytes */
        }
    }
    for (i = base; i < total; ++i) {
        if (text[i] == '\n') {
            ++breaks;
        }
    }
    /* a run of short lines: fewer of them */
    while (breaks > TG_GUI_INPUT_WRAP_TAIL_LINES && base < total) {
        if (text[base] == '\n') {
            --breaks;
        }
        ++base;
    }
    return base;
}

static int tg_gui_input_wrap(const tg_gui_state *state,
                             tg_gui_backend *backend, int width,
                             int sidebar_w, unsigned long *starts,
                             unsigned long *lengths)
{
    unsigned long total = (unsigned long)strlen(state->input);
    unsigned long base = tg_gui_input_wrap_base(state->input, total);
    int n;
    int k;

    n = tg_gui_wrap(backend, state->input + base,
                    tg_gui_input_text_w(state, width, sidebar_w), starts,
                    lengths, TG_GUI_WRAP_MAX_LINES);
    if (n < 1) {
        n = 1;
        starts[0] = 0UL;
        lengths[0] = total - base;
    }
    for (k = 0; k < n; ++k) {
        starts[k] += base;
    }
    if (total > 0UL && state->input[total - 1UL] == '\n' &&
        n < TG_GUI_WRAP_MAX_LINES) {
        starts[n] = total;
        lengths[n] = 0UL;
        ++n;
    }
    return n;
}

/* Number of wrapped input rows to show (1..TG_GUI_INPUT_MAX_ROWS). */
static int tg_gui_input_rows(const tg_gui_state *state, tg_gui_backend *backend,
                             int width, int sidebar_w)
{
    unsigned long starts[TG_GUI_WRAP_MAX_LINES];
    unsigned long lengths[TG_GUI_WRAP_MAX_LINES];
    int n;

    if (state->mode != TG_GUI_MODE_CHAT || state->input[0] == '\0') {
        return 1;
    }
    n = tg_gui_input_wrap(state, backend, width, sidebar_w, starts, lengths);
    if (n > TG_GUI_INPUT_MAX_ROWS) {
        n = TG_GUI_INPUT_MAX_ROWS;
    }
    return n;
}

static int tg_gui_input_h(const tg_gui_state *state, tg_gui_backend *backend,
                          int width, int sidebar_w, int lh)
{
    int h = (tg_gui_input_rows(state, backend, width, sidebar_w) * lh) + 14;
    if (state->reply_to_id != 0UL) {
        /* room for the "Replying to ..." header strip above the box, plus the
           air that lifts it clear of the composer */
        h += lh + 4 + TG_GUI_REPLY_LIFT;
    }
    return h;
}

int tg_gui_input_layout_height(const tg_gui_state *state,
                               tg_gui_backend *backend)
{
    int width;
    int lh;
    int sidebar_w;

    if (state == 0 || backend == 0 || backend->width == 0 ||
        backend->line_height == 0) {
        return 0;
    }
    width = backend->width(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || lh <= 0) {
        return 0;
    }
    sidebar_w = tg_gui_sidebar_w(width);
    return tg_gui_input_h(state, backend, width, sidebar_w, lh);
}

/* --- Emoji picker --------------------------------------------------------- */

/* The paperclip at the left of the input, in the manner of Telegram
   Desktop's: a thin clip tilted 45 degrees, its outer loop and inner loop
   joined at the top. Pixel art in the current theme's dim pen, one-pixel
   45-degree strands (the only clean diagonal in one bit), so it needs no
   image datatype, file or palette. 16 px for small fonts, 20 px when the
   field is tall enough; the button is 22 px wide. */
static const unsigned long tg_gui_attach_rows16[16] = {
    0x00000UL, 0x00000UL, 0x00070UL, 0x00088UL, 0x00108UL, 0x00208UL,
    0x00490UL, 0x00920UL, 0x01248UL, 0x02490UL, 0x02320UL, 0x02040UL,
    0x02080UL, 0x01100UL, 0x00e00UL, 0x00000UL
};
static const unsigned long tg_gui_attach_rows20[20] = {
    0x00000UL, 0x00000UL, 0x00060UL, 0x00090UL, 0x00108UL, 0x00208UL,
    0x00410UL, 0x00920UL, 0x01248UL, 0x02490UL, 0x04920UL, 0x09240UL,
    0x11480UL, 0x10900UL, 0x10200UL, 0x10400UL, 0x08800UL, 0x07000UL,
    0x00000UL, 0x00000UL
};

static void tg_gui_paint_attach_button(tg_gui_backend *backend, int sidebar_w,
                                       int box_top, int input_h)
{
    const unsigned long *rows = tg_gui_attach_rows16;
    int n = 16;
    int bx;
    int by;
    int y;

    if (input_h - 4 >= 22) {
        rows = tg_gui_attach_rows20;
        n = 20;
    }
    bx = sidebar_w + 8 + (TG_GUI_ATTACH_BUTTON_W - n) / 2;
    by = box_top + (input_h - 4 - n) / 2;
    for (y = 0; y < n; ++y) {
        int x = 0;

        while (x < n) {
            int start;

            if ((rows[y] & (1UL << (n - 1 - x))) == 0UL) {
                ++x;
                continue;
            }
            start = x++;
            while (x < n && (rows[y] & (1UL << (n - 1 - x))) != 0UL) {
                ++x;
            }
            backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                               tg_gui_make_rect(bx + start, by + y,
                                                x - start, 1));
        }
    }
}

/* The smiley button between the input and Send, in the spirit of the desktop
   client's toggle at the right end of the field: a sheet glyph in a square,
   the first grinning face if the sheet has it. */
static void tg_gui_paint_emoji_button(const tg_gui_state *state,
                                      tg_gui_backend *backend, int width,
                                      int box_top, int input_h)
{
    int side = input_h - 8;
    int idx;
    int bx;
    int by;

    if (side > TG_EMOJI_GLYPH_SIZE) {
        side = TG_EMOJI_GLYPH_SIZE;
    }
    if (side < 8) {
        side = 8;
    }
    bx = width - 64 - TG_GUI_EMOJI_BUTTON_W + (TG_GUI_EMOJI_BUTTON_W - side) / 2;
    /* The visible input and Send button leave four pixels below the row. */
    by = box_top + (input_h - 4 - side) / 2;
    if (state->emoji_active) {
        backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                           tg_gui_make_rect(bx - 2, by - 2, side + 4, side + 4));
    }
    idx = tg_gui_emoji_index_of(0x1f600UL);
    if (idx < 0) {
        idx = 0;
    }
    if (backend->glyph_image == 0 ||
        !backend->glyph_image(backend, (unsigned long)idx, bx, by, side)) {
        backend->draw_text(backend, TG_GUI_PEN_TEXT, bx, by + side - 2, ":)", 2UL);
    }
}

/* Panel geometry from the same numbers the composer painter uses. Cells are
   squares of the line height plus padding; the recents row, when there is
   one, is the first row and the sheet follows. */
typedef struct tg_gui_emoji_geom {
    int cell;    /* cell side */
    int cols;
    int rows;    /* visible rows (recents row included) */
    int x;
    int y;
    int w;
    int h;
    int recents; /* cells in the recents row (0 = no such row) */
    int total;   /* cells addressable: recents + sheet */
} tg_gui_emoji_geom;

static void tg_gui_emoji_geometry(const tg_gui_state *state, int width,
                                  int height, int lh, tg_gui_emoji_geom *geo)
{
    int sidebar_w = tg_gui_sidebar_w(width);
    int sheet_rows;

    /* A cell is at least the sheet's native 16 pixels: the panel is not
       inline text, so a 9 pixel font must not shrink the pictures into
       blobs. Fonts taller than that get proportionally larger cells. */
    geo->cell = (lh > TG_EMOJI_GLYPH_SIZE ? lh : TG_EMOJI_GLYPH_SIZE) + 6;
    geo->x = sidebar_w + 8;
    geo->w = width - 16 - sidebar_w;
    geo->cols = geo->w / geo->cell;
    if (geo->cols < 4) {
        geo->cols = 4;
    }
    if (geo->cols > 16) {
        geo->cols = 16;
    }
    geo->w = geo->cols * geo->cell + 4;
    geo->recents = state->emoji_recent_count > geo->cols
                       ? geo->cols : state->emoji_recent_count;
    geo->total = geo->recents + (int)tg_emoji_sheet_count;
    sheet_rows = ((int)tg_emoji_sheet_count + geo->cols - 1) / geo->cols;
    geo->rows = sheet_rows + (geo->recents > 0 ? 1 : 0);
    /* Never taller than the window minus the composer and header. */
    if (geo->rows * geo->cell + 4 > height - 3 * lh - 24) {
        geo->rows = (height - 3 * lh - 24) / geo->cell;
        if (geo->rows < 1) {
            geo->rows = 1;
        }
    }
    geo->h = geo->rows * geo->cell + 4;
    /* Sits directly above the composer box (the box top is height - lh*3
       - ... in the painter; the painter passes the real box top through
       tg_gui_emoji_paint, this is the default for the hit test). */
    geo->y = height - (lh + 12) - geo->h - 2;
    if (geo->y < 0) {
        geo->y = 0;
    }
}

/* Cell index -> sheet glyph index. */
static unsigned long tg_gui_emoji_cell_glyph(const tg_gui_state *state,
                                             const tg_gui_emoji_geom *geo,
                                             int cell)
{
    if (cell < geo->recents) {
        return state->emoji_recent[cell];
    }
    return (unsigned long)(cell - geo->recents);
}

/* Row/column of a cell: the recents row is row 0 and is padded to `cols`. */
static void tg_gui_emoji_cell_pos(const tg_gui_emoji_geom *geo, int cell,
                                  int *row, int *col)
{
    if (geo->recents > 0 && cell < geo->recents) {
        *row = 0;
        *col = cell;
        return;
    }
    cell -= geo->recents;
    *row = cell / geo->cols + (geo->recents > 0 ? 1 : 0);
    *col = cell % geo->cols;
}

/* The last painted window metrics, so keys and hit tests use the geometry
   the user is looking at. Painter side state, hence not in tg_gui_state. */
static int tg_gui_emoji_geom_w;
static int tg_gui_emoji_geom_h;
static int tg_gui_emoji_geom_lh;
/* GCC < 10 puts tentative definitions in COMMON, rejected by the AROS ELF REL loader. */
int tg_gui_emoji_geom_y = 0; /* panel top as painted; the self-test reads it */

void tg_gui_emoji_open(tg_gui_state *state)
{
    if (state == 0 || !state->emoji_enabled) {
        return;
    }
    if (state->emoji_recent_count == 0) {
        tg_gui_emoji_recent_load(state);
    }
    state->sticker_active = 0; /* the two panels share the place */
    state->emoji_active = 1;
    state->emoji_sel = 0;
    state->emoji_keyed = 0;
    state->composing = 1;
    state->mention_active = 0;
    state->mention_count = 0;
}

void tg_gui_emoji_close(tg_gui_state *state)
{
    if (state != 0) {
        state->emoji_active = 0;
    }
}

void tg_gui_emoji_move(tg_gui_state *state, int dx, int dy)
{
    tg_gui_emoji_geom geo;
    int row;
    int col;
    int target;

    if (state == 0 || !state->emoji_enabled || !state->emoji_active) {
        return;
    }
    /* The first arrow shows the highlight where it is (the first cell, or
       the glyph just picked) and moves nothing: from then on ENTER inserts. */
    if (!state->emoji_keyed) {
        state->emoji_keyed = 1;
        return;
    }
    /* Geometry for a nominal window: only cols matters for movement, and
       cols depends on the width the painter had; keep the last painted one
       through a static so keys and paint agree. */
    tg_gui_emoji_geometry(state, tg_gui_emoji_geom_w > 0 ? tg_gui_emoji_geom_w : 640,
                          tg_gui_emoji_geom_h > 0 ? tg_gui_emoji_geom_h : 256,
                          tg_gui_emoji_geom_lh > 0 ? tg_gui_emoji_geom_lh : 8,
                          &geo);
    if (geo.total <= 0) {
        return;
    }
    tg_gui_emoji_cell_pos(&geo, state->emoji_sel, &row, &col);
    if (dx != 0) {
        target = state->emoji_sel + dx;
    } else {
        int trow = row + dy;

        if (geo.recents > 0 && row == 1 && dy < 0) {
            target = col < geo.recents ? col : geo.recents - 1;
        } else if (geo.recents > 0 && row == 0 && dy > 0) {
            target = geo.recents + col;
        } else if (trow < 0) {
            return;
        } else {
            target = state->emoji_sel + dy * geo.cols;
        }
    }
    if (target < 0) {
        target = 0;
    }
    if (target >= geo.total) {
        target = geo.total - 1;
    }
    state->emoji_sel = target;
}

static void tg_gui_emoji_recent_push(tg_gui_state *state, unsigned long glyph)
{
    int i;
    int at = -1;

    for (i = 0; i < state->emoji_recent_count; ++i) {
        if (state->emoji_recent[i] == glyph) {
            at = i;
            break;
        }
    }
    if (at < 0) {
        if (state->emoji_recent_count < TG_GUI_EMOJI_RECENT_MAX) {
            at = state->emoji_recent_count++;
        } else {
            at = TG_GUI_EMOJI_RECENT_MAX - 1;
        }
    }
    for (i = at; i > 0; --i) {
        state->emoji_recent[i] = state->emoji_recent[i - 1];
    }
    state->emoji_recent[0] = (unsigned short)glyph;
}

/* An emoji there is, not a Cyrillic letter or a number past them. */
static int tg_gui_emoji_known(unsigned long index)
{
#if defined(TG_GUI_DEVICES_APART)
    char utf8[40];

    return tg_gui_more_utf8(index, utf8, sizeof(utf8)) != 0UL;
#else
    return index < tg_emoji_sheet_count;
#endif
}

int tg_gui_emoji_take(tg_gui_state *state, unsigned long index)
{
    if (state == 0 || !tg_gui_emoji_known(index) ||
        !tg_gui_composer_insert_emoji(state, index)) {
        return 0;
    }
#if defined(TG_GUI_DEVICES_APART)
    index = tg_gui_more_plain(index);
    if (index >= TG_GUI_OWN_BASE) {
        return 1; /* its number is good for this run only */
    }
#endif
    tg_gui_emoji_recent_push(state, index);
    tg_gui_emoji_recent_save(state);
    return 1;
}

int tg_gui_emoji_pick(tg_gui_state *state)
{
    tg_gui_emoji_geom geo;
    unsigned long glyph;
    int from_recents;

    if (state == 0 || !state->emoji_enabled || !state->emoji_active) {
        return 0;
    }
    tg_gui_emoji_geometry(state, tg_gui_emoji_geom_w > 0 ? tg_gui_emoji_geom_w : 640,
                          tg_gui_emoji_geom_h > 0 ? tg_gui_emoji_geom_h : 256,
                          tg_gui_emoji_geom_lh > 0 ? tg_gui_emoji_geom_lh : 8,
                          &geo);
    if (state->emoji_sel < 0 || state->emoji_sel >= geo.total) {
        return 0;
    }
    glyph = tg_gui_emoji_cell_glyph(state, &geo, state->emoji_sel);
    from_recents = state->emoji_sel < geo.recents;
    if (!tg_gui_emoji_take(state, glyph)) {
        return 0;
    }
    /* The recents row may have grown by one cell, which shifts every sheet
       cell right by one: keep the selection on the glyph that was picked, so
       an arrow and ENTER repeat it instead of taking its neighbour. A pick
       from the recents row moved that glyph to the front. */
    tg_gui_emoji_geometry(state, tg_gui_emoji_geom_w > 0 ? tg_gui_emoji_geom_w : 640,
                          tg_gui_emoji_geom_h > 0 ? tg_gui_emoji_geom_h : 256,
                          tg_gui_emoji_geom_lh > 0 ? tg_gui_emoji_geom_lh : 8,
                          &geo);
    state->emoji_sel = from_recents ? 0 : geo.recents + (int)glyph;
    /* The next ENTER sends: it inserted the glyph again, and a tester took
       it for a send that did nothing. */
    state->emoji_keyed = 0;
    return 1;
}

int tg_gui_emoji_cell_at(const tg_gui_state *state, int width, int lh,
                         int x, int y)
{
    tg_gui_emoji_geom geo;
    int col;
    int row;
    int cell;

    if (state == 0 || !state->emoji_enabled || !state->emoji_active) {
        return -1;
    }
    /* The panel the user sees is the one the painter laid out: same width
       and line height as that paint, and the top it actually drew at (the
       composer box moves with the reply strip and the wrapped rows). */
    if (tg_gui_emoji_geom_w > 0) {
        width = tg_gui_emoji_geom_w;
        lh = tg_gui_emoji_geom_lh;
    }
    tg_gui_emoji_geometry(state, width,
                          tg_gui_emoji_geom_h > 0 ? tg_gui_emoji_geom_h : 256,
                          lh, &geo);
    if (tg_gui_emoji_geom_w > 0) {
        geo.y = tg_gui_emoji_geom_y;
    }
    if (x < geo.x + 2 || y < geo.y + 2 || x >= geo.x + 2 + geo.cols * geo.cell ||
        y >= geo.y + 2 + geo.rows * geo.cell) {
        return -1;
    }
    col = (x - geo.x - 2) / geo.cell;
    row = (y - geo.y - 2) / geo.cell;
    if (geo.recents > 0) {
        if (row == 0) {
            return col < geo.recents ? col : -1;
        }
        cell = geo.recents + (row - 1) * geo.cols + col;
    } else {
        cell = row * geo.cols + col;
    }
    return cell < geo.total ? cell : -1;
}

void tg_gui_emoji_recent_load(tg_gui_state *state)
{
    FILE *f;
    unsigned long v;

    if (state == 0) {
        return;
    }
    state->emoji_recent_count = 0;
    f = fopen("data/telegram-emoji-recent.txt", "r");
    if (f == 0) {
        return;
    }
    while (state->emoji_recent_count < TG_GUI_EMOJI_RECENT_MAX &&
           fscanf(f, "%lu", &v) == 1) {
        if (tg_gui_emoji_known(v)) {
            state->emoji_recent[state->emoji_recent_count++] =
                (unsigned short)v;
        }
    }
    fclose(f);
}

void tg_gui_emoji_recent_save(const tg_gui_state *state)
{
    FILE *f;
    int i;

    if (state == 0) {
        return;
    }
    f = tg_file_fopen_replace("data/telegram-emoji-recent.txt", "w");
    if (f == 0) {
        return;
    }
    for (i = 0; i < state->emoji_recent_count; ++i) {
        fprintf(f, "%u\n", (unsigned)state->emoji_recent[i]);
    }
    fclose(f);
}

/* --- the sticker panel (1.0) ----------------------------------------------
   Where the emoji panel sits: a band with the tab's name between two
   arrows (the previous and the next tab), then a grid of the tab's
   stickers, a few rows at a time, scrolled to keep the highlight in view.
   Each sticker shows its emoji: a grid that costs nothing to draw on any
   machine. */
typedef struct tg_gui_sticker_geom {
    int cell;
    int cols;
    int rows;       /* rows in view */
    int rows_total; /* rows of the whole tab */
    int band_h;
    int x;
    int y;
    int w;
    int h;
} tg_gui_sticker_geom;

static int tg_gui_sticker_geom_w;
static int tg_gui_sticker_geom_h;
static int tg_gui_sticker_geom_lh;
int tg_gui_sticker_geom_y = 0;
int tg_gui_sticker_geom_cols = 0;

#define TG_GUI_STICKER_ROWS_MAX 5
static void tg_gui_popup_frame(tg_gui_backend *backend, int pen,
                               tg_gui_rect rect);

static void tg_gui_sticker_geometry(const tg_gui_state *state, int width,
                                    int height, int lh,
                                    tg_gui_sticker_geom *geo)
{
    int sidebar_w = tg_gui_sidebar_w(width);
    int room;

    geo->cell = (lh > TG_EMOJI_GLYPH_SIZE ? lh : TG_EMOJI_GLYPH_SIZE) + 8;
    if (state->sticker_pictures) {
        /* a picture wants more room than an emoji */
        geo->cell = 2 * lh + 8 < 40 ? 40 : 2 * lh + 8;
    }
    geo->x = sidebar_w + 8;
    geo->w = width - 16 - sidebar_w;
    geo->cols = (geo->w - 4) / geo->cell;
    if (geo->cols < 4) {
        geo->cols = 4;
    }
    if (geo->cols > 16) {
        geo->cols = 16;
    }
    geo->w = geo->cols * geo->cell + 4;
    geo->band_h = lh + 6;
    geo->rows_total = (state->sticker_count + geo->cols - 1) / geo->cols;
    if (geo->rows_total < 1) {
        geo->rows_total = 1;
    }
    geo->rows = geo->rows_total;
    if (geo->rows > TG_GUI_STICKER_ROWS_MAX) {
        geo->rows = TG_GUI_STICKER_ROWS_MAX;
    }
    /* never taller than the window minus the composer and header */
    room = (height - 3 * lh - 24 - geo->band_h) / geo->cell;
    if (geo->rows > room) {
        geo->rows = room > 1 ? room : 1;
    }
    geo->h = geo->band_h + geo->rows * geo->cell + 4;
    geo->y = height - (lh + 12) - geo->h - 2;
    if (geo->y < 0) {
        geo->y = 0;
    }
}

/* the geometry the user is looking at */
static void tg_gui_sticker_geometry_seen(const tg_gui_state *state,
                                         tg_gui_sticker_geom *geo)
{
    tg_gui_sticker_geometry(
        state, tg_gui_sticker_geom_w > 0 ? tg_gui_sticker_geom_w : 640,
        tg_gui_sticker_geom_h > 0 ? tg_gui_sticker_geom_h : 256,
        tg_gui_sticker_geom_lh > 0 ? tg_gui_sticker_geom_lh : 8, geo);
    if (tg_gui_sticker_geom_w > 0) {
        geo->y = tg_gui_sticker_geom_y;
    }
}

/* keeps sticker_top so that the highlighted row is in view */
static void tg_gui_sticker_follow(tg_gui_state *state,
                                  const tg_gui_sticker_geom *geo)
{
    int row = state->sticker_sel / geo->cols;

    if (row < state->sticker_top) {
        state->sticker_top = row;
    }
    if (row >= state->sticker_top + geo->rows) {
        state->sticker_top = row - geo->rows + 1;
    }
    if (state->sticker_top > geo->rows_total - geo->rows) {
        state->sticker_top = geo->rows_total - geo->rows;
    }
    if (state->sticker_top < 0) {
        state->sticker_top = 0;
    }
}

void tg_gui_sticker_open(tg_gui_state *state)
{
    if (state == 0) {
        return;
    }
    state->emoji_active = 0;
    state->mention_active = 0;
    state->mention_count = 0;
    state->composing = 1; /* the keys go to the panel, as with the emoji */
    state->sticker_active = 1;
    state->sticker_sel = 0;
    state->sticker_keyed = 0;
    state->sticker_top = 0;
}

void tg_gui_sticker_close(tg_gui_state *state)
{
    if (state != 0) {
        state->sticker_active = 0;
    }
}

void tg_gui_sticker_move(tg_gui_state *state, int dx, int dy)
{
    tg_gui_sticker_geom geo;
    int target;

    if (state == 0 || !state->sticker_active || state->sticker_count <= 0) {
        return;
    }
    if (!state->sticker_keyed) {
        state->sticker_keyed = 1;
    } else {
        tg_gui_sticker_geometry_seen(state, &geo);
        target = state->sticker_sel + dx + dy * geo.cols;
        if (dy != 0 && (target < 0 || target >= state->sticker_count)) {
            target = state->sticker_sel; /* no row there */
        }
        if (target < 0) {
            target = 0;
        }
        if (target >= state->sticker_count) {
            target = state->sticker_count - 1;
        }
        state->sticker_sel = target;
    }
    tg_gui_sticker_geometry_seen(state, &geo);
    tg_gui_sticker_follow(state, &geo);
}

void tg_gui_sticker_scroll(tg_gui_state *state, int rows)
{
    tg_gui_sticker_geom geo;

    if (state == 0 || !state->sticker_active) {
        return;
    }
    tg_gui_sticker_geometry_seen(state, &geo);
    state->sticker_top += rows;
    if (state->sticker_top > geo.rows_total - geo.rows) {
        state->sticker_top = geo.rows_total - geo.rows;
    }
    if (state->sticker_top < 0) {
        state->sticker_top = 0;
    }
}

int tg_gui_sticker_hit(const tg_gui_state *state, int x, int y)
{
    tg_gui_sticker_geom geo;
    int cell;

    if (state == 0 || !state->sticker_active || tg_gui_sticker_geom_w <= 0) {
        return -1;
    }
    tg_gui_sticker_geometry_seen(state, &geo);
    if (x < geo.x || x >= geo.x + geo.w || y < geo.y ||
        y >= geo.y + geo.h) {
        return -1;
    }
    if (y < geo.y + geo.band_h) {
        if (x < geo.x + geo.band_h + 4) {
            return TG_GUI_HIT_STICKER_PREV;
        }
        if (x >= geo.x + geo.w - geo.band_h - 4) {
            return TG_GUI_HIT_STICKER_NEXT;
        }
        return -1;
    }
    if (state->sticker_note[0] != '\0' || x < geo.x + 2 ||
        x >= geo.x + 2 + geo.cols * geo.cell ||
        y < geo.y + geo.band_h + 2 ||
        y >= geo.y + geo.band_h + 2 + geo.rows * geo.cell) {
        return -1;
    }
    cell = (state->sticker_top + (y - geo.y - geo.band_h - 2) / geo.cell) *
               geo.cols +
           (x - geo.x - 2) / geo.cell;
    return cell < state->sticker_count ? TG_GUI_HIT_STICKER_BASE + cell : -1;
}

void tg_gui_sticker_set_label(tg_gui_state *state, int k,
                              const char *alt_utf8)
{
    char latin[48];
    char *label;
    unsigned long n;

    if (state == 0 || k < 0 || k >= TG_GUI_STICKER_CELLS_MAX) {
        return;
    }
    label = state->sticker_label[k];
    label[0] = '\0';
    if (alt_utf8 == 0 || alt_utf8[0] == '\0') {
        return;
    }
    tg_gui_driver_text_from_utf8(latin, sizeof(latin), alt_utf8);
    if (tg_gui_emoji_pair_at(latin, (unsigned long)strlen(latin), 0UL, 0)) {
        label[0] = latin[0]; /* the glyph is all the cell needs */
        label[1] = latin[1];
        label[2] = '\0';
        return;
    }
    /* no glyph: the emoticon or the first letters, whole */
    for (n = 0UL; latin[n] != '\0' && latin[n] != ' ' &&
                  n + 1UL < TG_GUI_STICKER_LABEL_MAX;
         ++n) {
        label[n] = latin[n];
    }
    label[n] = '\0';
}

static void tg_gui_sticker_paint(const tg_gui_state *state,
                                 tg_gui_backend *backend, int width,
                                 int height, int lh, int box_top)
{
    tg_gui_state *st = (tg_gui_state *)state;
    tg_gui_sticker_geom geo;
    char band[TG_GUI_NAME_MAX + 24];
    int base;
    int tw;
    int i;

    if (!state->sticker_active) {
        return;
    }
    tg_gui_sticker_geom_w = width;
    tg_gui_sticker_geom_h = height;
    tg_gui_sticker_geom_lh = lh;
    tg_gui_sticker_geometry(state, width, height, lh, &geo);
    geo.y = box_top - geo.h - 2;
    if (state->reply_to_id != 0UL) {
        geo.y -= (lh + 4 + TG_GUI_REPLY_LIFT);
    }
    if (geo.y < 0) {
        geo.y = 0;
    }
    tg_gui_sticker_geom_y = geo.y;
    tg_gui_sticker_geom_cols = geo.cols;
    tg_gui_sticker_follow(st, &geo);
    tg_gui_popup_frame(backend, TG_GUI_PEN_ACCENT,
                       tg_gui_make_rect(geo.x - 1, geo.y - 1, geo.w + 2,
                                        geo.h + 2));
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(geo.x, geo.y, geo.w, geo.h));
    /* the band: < name (count) > */
    base = geo.y + 3 + lh - 2;
    if (state->sticker_tabs > 1) {
        backend->draw_text(backend, TG_GUI_PEN_ACCENT, geo.x + 6, base, "<",
                           1UL);
        backend->draw_text(backend, TG_GUI_PEN_ACCENT,
                           geo.x + geo.w - 6 -
                               backend->text_width(backend, ">", 1UL),
                           base, ">", 1UL);
    }
    if (state->sticker_note[0] == '\0' &&
        state->sticker_total > (unsigned long)state->sticker_count) {
        sprintf(band, "%.*s (%d/%lu)", TG_GUI_NAME_MAX - 1,
                state->sticker_title, state->sticker_count,
                state->sticker_total % 100000UL);
    } else {
        sprintf(band, "%.*s", TG_GUI_NAME_MAX - 1, state->sticker_title);
    }
    tw = backend->text_width(backend, band, (unsigned long)strlen(band));
    if (tw > geo.w - 2 * geo.band_h - 8) {
        tw = geo.w - 2 * geo.band_h - 8;
    }
    tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT, geo.x + (geo.w - tw) / 2,
                        base, band, geo.w - 2 * geo.band_h - 8);
    backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                       tg_gui_make_rect(geo.x + 2, geo.y + geo.band_h - 1,
                                        geo.w - 4, 1));
    if (state->sticker_note[0] != '\0') {
        /* reading, nothing there, or could not read */
        tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT_DIM, geo.x + 8,
                            geo.y + geo.band_h + 2 + (geo.cell + lh) / 2 - 2,
                            state->sticker_note, geo.w - 16);
        return;
    }
    for (i = 0; i < geo.rows * geo.cols; ++i) {
        int cell = state->sticker_top * geo.cols + i;
        int cx = geo.x + 2 + (i % geo.cols) * geo.cell;
        int cy = geo.y + geo.band_h + 2 + (i / geo.cols) * geo.cell;
        const char *label;
        unsigned long glyph;

        if (cell >= state->sticker_count) {
            break;
        }
        label = state->sticker_label[cell];
        if (cell == state->sticker_sel && state->sticker_keyed) {
            backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                               tg_gui_make_rect(cx, cy, geo.cell, geo.cell));
        }
        if (state->sticker_pictures && backend->sticker_image != 0 &&
            (state->sticker_id_hi[cell] != 0UL ||
             state->sticker_id_lo[cell] != 0UL) &&
            backend->sticker_image(backend, state->sticker_id_hi[cell],
                                   state->sticker_id_lo[cell],
                                   tg_gui_make_rect(cx + 3, cy + 3,
                                                    geo.cell - 6,
                                                    geo.cell - 6))) {
            continue; /* its picture; the emoji until it is ready */
        }
        if (tg_gui_emoji_pair_at(label, (unsigned long)strlen(label), 0UL,
                                 &glyph) &&
            backend->glyph_image != 0 &&
            backend->glyph_image(backend, glyph, cx + 4, cy + 4,
                                 geo.cell - 8)) {
            continue;
        }
        if (label[0] != '\0' && (unsigned char)label[0] >= 0x20U &&
            (unsigned char)label[0] < 0x80U) {
            tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT, cx + 2,
                                cy + (geo.cell + lh) / 2 - 2, label,
                                geo.cell - 4);
        } else {
            backend->fill_rect(backend, TG_GUI_PEN_TEXT,
                               tg_gui_make_rect(cx + geo.cell / 2 - 1,
                                                cy + geo.cell / 2 - 1, 2, 2));
        }
    }
    if (geo.rows_total > geo.rows) {
        /* where the rows in view are in the whole tab */
        int track = geo.rows * geo.cell;
        int thumb = (track * geo.rows) / geo.rows_total;
        int at;

        if (thumb < 6) {
            thumb = 6;
        }
        at = ((track - thumb) * state->sticker_top) /
             (geo.rows_total - geo.rows);
        backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                           tg_gui_make_rect(geo.x + geo.w - 3,
                                            geo.y + geo.band_h + 2 + at, 2,
                                            thumb));
    }
}

/* Record exactly the opaque area that can cover a directly replayed photo. */
static void tg_gui_popup_frame(tg_gui_backend *backend, int pen,
                                tg_gui_rect rect)
{
    if (backend->popup_area != 0) {
        backend->popup_area(backend, rect);
    }
    backend->fill_rect(backend, pen, rect);
}

/* The panel itself: accent frame, surface, one square per glyph, the
   highlighted cell in the accent pen. Without a glyph primitive (the
   recording backend) each cell shows a dot so geometry still exercises. */
static void tg_gui_emoji_paint(const tg_gui_state *state,
                               tg_gui_backend *backend,
                               int width, int height, int lh, int box_top)
{
    tg_gui_emoji_geom geo;
    int cell;

    if (!state->emoji_enabled || !state->emoji_active) {
        return;
    }
    tg_gui_emoji_geom_w = width;
    tg_gui_emoji_geom_h = height;
    tg_gui_emoji_geom_lh = lh;
    tg_gui_emoji_geometry(state, width, height, lh, &geo);
    geo.y = box_top - geo.h - 2;
    if (state->reply_to_id != 0UL) {
        geo.y -= (lh + 4 + TG_GUI_REPLY_LIFT);
    }
    if (geo.y < 0) {
        geo.y = 0;
    }
    tg_gui_emoji_geom_y = geo.y;
    tg_gui_popup_frame(backend, TG_GUI_PEN_ACCENT,
                        tg_gui_make_rect(geo.x - 1, geo.y - 1, geo.w + 2,
                                         geo.h + 2));
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(geo.x, geo.y, geo.w, geo.h));
    for (cell = 0; cell < geo.total; ++cell) {
        int row;
        int col;
        int cx;
        int cy;
        unsigned long glyph;

        tg_gui_emoji_cell_pos(&geo, cell, &row, &col);
        if (row >= geo.rows) {
            break;
        }
        cx = geo.x + 2 + col * geo.cell;
        cy = geo.y + 2 + row * geo.cell;
        /* Highlighted only while ENTER would insert it. */
        if (cell == state->emoji_sel && state->emoji_keyed) {
            backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                               tg_gui_make_rect(cx, cy, geo.cell, geo.cell));
        }
        glyph = tg_gui_emoji_cell_glyph(state, &geo, cell);
        if (backend->glyph_image == 0 ||
            !backend->glyph_image(backend, glyph, cx + 3, cy + 3,
                                  geo.cell - 6)) {
            backend->fill_rect(backend, TG_GUI_PEN_TEXT,
                               tg_gui_make_rect(cx + geo.cell / 2 - 1,
                                                cy + geo.cell / 2 - 1, 2, 2));
        }
    }
    if (geo.recents > 0) {
        /* a thin rule under the recents row */
        backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                           tg_gui_make_rect(geo.x + 2, geo.y + 2 + geo.cell - 1,
                                            geo.cols * geo.cell, 1));
    }
}

/* The mention list and emoji panel are composed above the input row. */
static void tg_gui_paint_popups_at(const tg_gui_state *state,
                                   tg_gui_backend *backend, int width,
                                   int height, int lh, int box_top)
{
    int sidebar_w = tg_gui_sidebar_w(width);

    /* '@' mention popup: the people above the composer (over the reply
       strip when one is shown); the highlighted row is what ENTER/TAB will
       insert. A list longer than the popup scrolls under the highlight,
       and a mark at the right says where in it the popup is. Same
       accent-frame + surface look as the context menu. */
    if (state->composing && state->mention_active && state->mention_count > 0) {
        int n = state->mention_count;
        int ih;
        int bw;
        int bx;
        int by;
        int rows = tg_gui_mention_box(state, width, lh, sidebar_w, box_top,
                                      &bx, &by, &bw, &ih);
        int bh = (rows * ih) + 4;
        int top = tg_gui_mention_first(state, rows);
        int more = n > rows;
        int mi;

        ((tg_gui_state *)state)->mention_top = top;
        tg_gui_popup_frame(backend, TG_GUI_PEN_ACCENT,
                            tg_gui_make_rect(bx - 1, by - 1, bw + 2, bh + 2));
        backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                           tg_gui_make_rect(bx, by, bw, bh));
        for (mi = 0; mi < rows && top + mi < n; ++mi) {
            int pen = TG_GUI_PEN_TEXT;
            char row[TG_GUI_MENTION_LEN + 2];
            unsigned long rl = 0UL;
            const char *u = state->mention_items[top + mi];

            if (top + mi == state->mention_sel) {
                backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                                   tg_gui_make_rect(bx, by + 2 + (mi * ih),
                                                    bw, ih));
                pen = TG_GUI_PEN_ACCENT_TEXT;
            }
            while (*u != '\0' && rl < sizeof(row) - 1UL) {
                row[rl++] = *u++;
            }
            row[rl] = '\0';
            /* "Name @username": cut to the popup, never drawn past it. */
            tg_gui_draw_clipped(backend, pen, bx + 8,
                                by + 2 + (mi * ih) + lh, row,
                                bw - 16 - (more ? 6 : 0));
        }
        if (more) {
            /* Where the lines in view are in the whole list. */
            int track = bh - 4;
            int thumb = (track * rows) / n;
            int at;

            if (thumb < 6) {
                thumb = 6;
            }
            at = ((track - thumb) * top) / (n - rows);
            backend->fill_rect(backend, TG_GUI_PEN_WINDOW,
                               tg_gui_make_rect(bx + bw - 5, by + 2, 3,
                                                track));
            backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                               tg_gui_make_rect(bx + bw - 5, by + 2 + at, 3,
                                                thumb));
        }
    }
    tg_gui_emoji_paint(state, backend, width, height, lh, box_top);
    tg_gui_sticker_paint(state, backend, width, height, lh, box_top);
}

/* Draws just the bottom composer row: the input box (now wrapped to multiple
   lines for a long message, with the caret on the right line), the placeholder /
   idle text, and the Send button. Factored out so the caret blink can repaint
   ONLY this strip. Geometry is recomputed from the backend to match
   tg_gui_paint_main, and the box height comes from the shared helper above. */
/* The bar that takes the composer's place while several messages are
   selected: how many, then Forward, Delete and Cancel at the right. Their
   places go to the state, for the click. */
static void tg_gui_paint_pick_bar(const tg_gui_state *state,
                                  tg_gui_backend *backend, int sidebar_w,
                                  int width, int box_top, int content_h,
                                  int count)
{
    const char *names[3];
    tg_gui_state *st = (tg_gui_state *)state;
    char label[32];
    int x0 = sidebar_w + 8;
    int w = width - sidebar_w - 16;
    int h = content_h - 4 - box_top;
    int by = box_top + 3;
    int bh = h - 6;
    int right = x0 + w - 6;
    int base;
    int k;

    names[0] = TG_STR(MSG_W_CANCEL);
    names[1] = TG_STR(MSG_G_SEL_DELETE);
    names[2] = TG_STR(MSG_G_SEL_FORWARD);

    backend->fill_rect(backend, TG_GUI_PEN_WINDOW,
                       tg_gui_make_rect(sidebar_w, box_top,
                                        width - sidebar_w,
                                        content_h - box_top));
    if (w < 40 || h < 8) {
        st->pick_fw_w = st->pick_del_w = st->pick_can_w = 0;
        return;
    }
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(x0, box_top, w, h));
    base = tg_gui_centred_baseline(backend, by, bh);
    for (k = 0; k < 3; ++k) {
        unsigned long n = (unsigned long)strlen(names[k]);
        int bw = backend->text_width(backend, names[k], n) + 16;
        int bx = right - bw;

        if (bx < x0 + 4) {
            bw = 0; /* no room: the button is left out, ESC still cancels */
        } else {
            backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                               tg_gui_make_rect(bx, by, bw, bh));
            backend->draw_text(backend, TG_GUI_PEN_ACCENT_TEXT, bx + 8, base,
                               names[k], n);
            right = bx - 8;
        }
        if (k == 0) {
            st->pick_can_x = bx;
            st->pick_can_w = bw;
        } else if (k == 1) {
            st->pick_del_x = bx;
            st->pick_del_w = bw;
        } else {
            st->pick_fw_x = bx;
            st->pick_fw_w = bw;
        }
    }
    tg_locale_format(label, sizeof(label), TG_STR(MSG_G_D_SELECTED), count);
    tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT, x0 + 8, base, label,
                        right - (x0 + 8));
}

static void tg_gui_paint_input_row(const tg_gui_state *state,
                                   tg_gui_backend *backend)
{
    int width;
    int height;
    int lh;
    int sidebar_w;
    int status_h;
    int content_h;
    int area_x;
    int input_h;
    int box_top;
    int rows;
    int text_base;

    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return;
    }
    status_h = lh + 6;
    content_h = height - status_h;
    sidebar_w = tg_gui_sidebar_w(width);
    area_x = sidebar_w + 12 + TG_GUI_COMPOSER_LEAD(state);
    rows = tg_gui_input_rows(state, backend, width, sidebar_w);
    input_h = (rows * lh) + 14;
    box_top = content_h - input_h;
    {
        /* Several messages selected: their bar stands here instead. */
        int picked = tg_gui_pick_count(state);

        if (picked > 0) {
            tg_gui_paint_pick_bar(state, backend, sidebar_w, width, box_top,
                                  content_h, picked);
            return;
        }
    }
    /* Centre the glyph cells, including their descenders. The first row has
       the same top padding at every wrap count; later rows add only leading.
       A baseline derived from lh alone sat low with tall MorphOS fonts. */
    text_base = tg_gui_centred_baseline(backend, box_top,
                                        lh - 2 + 2 * TG_GUI_INPUT_TEXT_PAD);

    /* When replying, a dim header strip sits ABOVE the box (the box itself does
       not move -- tg_gui_input_h reserved the extra line so the transcript
       shrank instead). It shows "<sender>: <snippet>" with an accent quote bar
       on the left and an "X" cancel hot-spot on the right. */
    if (state->reply_to_id != 0UL) {
        int strip_y = box_top - (lh + 4) - TG_GUI_REPLY_LIFT;
        int strip_h = lh + 2;
        /* Centred in the strip instead of hanging off a line-height guess,
           which left the text on the strip's bottom edge at every font size. */
        int strip_base = tg_gui_centred_baseline(backend, strip_y, strip_h);
        char head[TG_GUI_NAME_MAX + TG_GUI_REPLY_MAX + 4];
        unsigned long hp = 0UL;
        const char *s;

        backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                           tg_gui_make_rect(sidebar_w + 8, strip_y,
                                            width - sidebar_w - 16, strip_h));
        backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                           tg_gui_make_rect(sidebar_w + 8, strip_y, 3, strip_h));
        s = state->reply_sender;
        while (*s != '\0' && hp + 2UL < sizeof(head)) {
            head[hp++] = *s++;
        }
        if (hp + 2UL < sizeof(head)) {
            head[hp++] = ':';
            head[hp++] = ' ';
        }
        s = state->reply_snippet;
        while (*s != '\0' && hp + 1UL < sizeof(head)) {
            head[hp++] = *s++;
        }
        head[hp] = '\0';
        tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT_DIM, sidebar_w + 16,
                            strip_base, head, width - sidebar_w - 16 - 26);
        backend->draw_text(backend, TG_GUI_PEN_TEXT, width - 22, strip_base,
                           "X", 1UL);
    }

    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(sidebar_w + 8, box_top,
                                        width - sidebar_w - 16, input_h - 4));
    tg_gui_paint_attach_button(backend, sidebar_w, box_top, input_h);
    if (state->bot_menu) {
        /* a bot's commands: a "/" in the accent pen, on the text's line */
        int gw = backend->text_width(backend, "/", 1UL);

        backend->draw_text(backend, TG_GUI_PEN_ACCENT,
                           sidebar_w + 8 + TG_GUI_ATTACH_BUTTON_W +
                               (TG_GUI_BOT_BUTTON_W - gw) / 2,
                           text_base, "/", 1UL);
    }
    if (state->input[0] != '\0') {
        unsigned long starts[TG_GUI_WRAP_MAX_LINES];
        unsigned long lengths[TG_GUI_WRAP_MAX_LINES];
        int n;
        int first;
        int k;

        n = tg_gui_input_wrap(state, backend, width, sidebar_w, starts,
                              lengths);
        /* If the message wraps past the box, show its LAST `rows` lines so the
           caret (normally at the end while typing) stays in view. */
        first = (n > rows) ? (n - rows) : 0;
        /* Composer selection tint: behind the glyphs, per visual line. */
        if (state->composing && state->in_sel_active) {
            long tl = (long)strlen(state->input);
            long a = (long)state->in_sel_anchor;
            long b = (long)state->input_caret;
            long lo = a < b ? a : b;
            long hi = a > b ? a : b;

            if (lo < 0) {
                lo = 0;
            }
            if (hi > tl) {
                hi = tl;
            }
            for (k = first; k < n && (k - first) < rows && hi > lo; ++k) {
                long ls = (long)starts[k];
                long le = ls + (long)lengths[k];
                long slo = lo > ls ? lo : ls;
                long shi = hi < le ? hi : le;

                if (shi > slo) {
                    int x0 = area_x +
                             backend->text_width(
                                 backend, state->input + ls,
                                 (unsigned long)(slo - ls));
                    int sw = backend->text_width(
                        backend, state->input + slo,
                        (unsigned long)(shi - slo));

                    backend->fill_rect(
                        backend, TG_GUI_PEN_SELECT,
                        tg_gui_make_rect(x0,
                                         box_top + ((k - first) * lh) +
                                             TG_GUI_INPUT_TEXT_PAD,
                                         sw, lh - 2));
                }
            }
        }
        for (k = first; k < n && (k - first) < rows; ++k) {
            backend->draw_text(backend, TG_GUI_PEN_TEXT, area_x,
                               text_base + ((k - first) * lh),
                               state->input + starts[k], lengths[k]);
        }
        if (state->composing && state->cursor_on) {
            unsigned long caret_off;
            int line;

            caret_off = (unsigned long)state->input_caret;
            if (caret_off > (unsigned long)strlen(state->input)) {
                caret_off = (unsigned long)strlen(state->input);
            }
            /* The wrapped line the caret falls on (first line it fits within). */
            line = n - 1;
            for (k = 0; k < n; ++k) {
                if (caret_off >= starts[k] &&
                    caret_off <= starts[k] + lengths[k]) {
                    line = k;
                    break;
                }
            }
            /* a caret above the wrapped tail of a long text is out of view */
            if (line >= first && (line - first) < rows &&
                caret_off >= starts[line]) {
                int caret_x;

                caret_x = area_x +
                          backend->text_width(backend,
                                              state->input + starts[line],
                                              caret_off - starts[line]) +
                          1;
                /* Same baseline the line's text was drawn from, just above. */
                tg_gui_draw_caret(backend, TG_GUI_PEN_TEXT, caret_x,
                                  text_base + ((line - first) * lh));
            }
        }
    } else if (state->composing) {
        if (state->cursor_on) {
            /* Empty composer: the baseline the first typed line will use. */
            tg_gui_draw_caret(backend, TG_GUI_PEN_TEXT, area_x,
                              text_base);
        }
    } else {
        /* an empty chat with a bot offers to start it */
        const char *hint = state->bot_start
                               ? TG_STR(MSG_G_PRESS_ENTER_TO_START_THE_BOT)
                               : TG_STR(MSG_G_WRITE_A_MESSAGE);

        backend->draw_text(backend, TG_GUI_PEN_TEXT_DIM, area_x, text_base,
                           hint, (unsigned long)strlen(hint));
    }
    backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                       tg_gui_make_rect(width - 64, box_top, 56, input_h - 4));
    backend->draw_text(backend, TG_GUI_PEN_ACCENT_TEXT, width - 56,
                       tg_gui_centred_baseline(backend, box_top, input_h - 4),
                       TG_STR(MSG_G_SEND),
                       (unsigned long)strlen(TG_STR(MSG_G_SEND)));
    if (state->emoji_enabled) {
        tg_gui_paint_emoji_button(state, backend, width, box_top, input_h);
    }

    tg_gui_paint_popups_at(state, backend, width, height, lh, box_top);
}

/* The floating "scroll to newest" button: an accent square with a filled
   down-triangle (the bitmap fonts carry no arrow glyph and the backend has only
   fill_rect/draw_text). When `unread` > 0 a small badge with the count (clamped
   to "9+") sits at the top-right. */
static void tg_gui_paint_jump_button(tg_gui_backend *backend, int x, int y,
                                     int w, int h, int unread)
{
    int cx = x + (w / 2);
    int arm = w / 4;             /* half-width of the triangle's top edge */
    int ty = y + (h / 2) - (arm / 2);
    int r;

    backend->round_bg = TG_GUI_PEN_WINDOW;
    tg_gui_fill_pill(backend, TG_GUI_PEN_ACCENT, tg_gui_make_rect(x, y, w, h));
    for (r = 0; r <= arm; ++r) {
        int half = arm - r;      /* wide at top, narrowing to a point downward */
        backend->fill_rect(backend, TG_GUI_PEN_ACCENT_TEXT,
                           tg_gui_make_rect(cx - half, ty + r, (2 * half) + 1, 1));
    }
    if (unread > 0) {
        char num[4];
        int bw = backend->line_height(backend);
        int bx = x + w - bw + 2;
        int by = y - 2;

        if (unread > 9) {
            num[0] = '9';
            num[1] = '+';
            num[2] = '\0';
        } else {
            num[0] = (char)('0' + unread);
            num[1] = '\0';
        }
        tg_gui_fill_pill(backend, TG_GUI_PEN_BADGE,
                         tg_gui_make_rect(bx, by, bw, bw));
        backend->draw_text(backend, TG_GUI_PEN_BADGE_TEXT, bx + 2,
                           tg_gui_centred_baseline(backend, by, bw), num,
                           (unsigned long)strlen(num));
    }
}

/* The mention button: a round "@" in the jump button's column, with how
   many unread messages mention the user. A click shows the oldest. */
static void tg_gui_paint_mention_button(tg_gui_backend *backend, int x, int y,
                                        int w, int h, int count)
{
    static const char at[] = "@";
    int tw = backend->text_width(backend, at, 1UL);

    backend->round_bg = TG_GUI_PEN_WINDOW;
    tg_gui_fill_pill(backend, TG_GUI_PEN_ACCENT, tg_gui_make_rect(x, y, w, h));
    backend->draw_text(backend, TG_GUI_PEN_ACCENT_TEXT, x + (w - tw) / 2,
                       tg_gui_centred_baseline(backend, y, h), at, 1UL);
    if (count > 0) {
        char num[4];
        int bw = backend->line_height(backend);
        int bx = x + w - bw + 2;
        int by = y - 2;

        if (count > 9) {
            num[0] = '9';
            num[1] = '+';
            num[2] = '\0';
        } else {
            num[0] = (char)('0' + count);
            num[1] = '\0';
        }
        tg_gui_fill_pill(backend, TG_GUI_PEN_BADGE,
                         tg_gui_make_rect(bx, by, bw, bw));
        backend->draw_text(backend, TG_GUI_PEN_BADGE_TEXT, bx + 2,
                           tg_gui_centred_baseline(backend, by, bw), num,
                           (unsigned long)strlen(num));
    }
}

/* The chat header's height: two text slots and their margins. */
static int tg_gui_header_h(tg_gui_backend *backend)
{
    return 3 * tg_gui_native_line_height(backend) + 14;
}

/* The chat header: the open chat's avatar, its title, and the second line,
   the subtitle or, while someone types, "X is typing...". Painted with the
   main panel, and on its own (tg_gui_paint_header_area) when only that line
   changed. */
static void tg_gui_paint_header(const tg_gui_state *state,
                                tg_gui_backend *backend, int area_x,
                                int area_w, int header_h)
{
    /* The open chat's avatar sits before the title, same drawing as its
       sidebar row (real image first, initials square as the fallback), so
       the header answers "which chat am I in" the way the desktop client
       does (field request). Text shifts right only when a chat is open, so
       the login/cached states keep their plain layout. */
    {
        int text_x = area_x;
        int slot_h = tg_gui_native_line_height(backend) + 6;
        int text_top = (header_h - 2 * slot_h) / 2;
        const tg_gui_chat *open_chat = 0;

        if (state->in_filter || state->in_search ||
            state->forward_pick_active || tg_gui_topics_listed(state)) {
            /* The sidebar shows other rows (a forum's topics among them)
               and selected_chat is the one highlighted there, while the
               title and the messages below are still the open chat's: its
               avatar comes from the copy taken when it was opened. */
            if (state->open_chat_valid) {
                open_chat = &state->open_chat;
            }
        } else if (state->selected_chat >= 0 &&
                   state->selected_chat < state->chat_count) {
            open_chat = &state->chats[state->selected_chat];
        } else if (state->open_chat_valid) {
            /* The open chat is in the other list (the Archive, or the main
               list while the Archive shows). */
            open_chat = &state->open_chat;
        }
        if (open_chat != 0) {
            int av = tg_gui_avatar_size(backend, 1);
            int av_y = (header_h - av) / 2;

            backend->round_bg = TG_GUI_PEN_WINDOW;
            if (!state->avatars_enabled || backend->avatar_image == 0 ||
                !backend->avatar_image(backend, open_chat->peer_id_hi,
                                       open_chat->peer_id_lo,
                                       tg_gui_make_rect(area_x, av_y, av, av))) {
                backend->avatar_fill(backend, open_chat->avatar_color,
                                     tg_gui_make_rect(area_x, av_y, av, av));
                {
                    unsigned long ilen =
                        (unsigned long)strlen(open_chat->initials);
                    int iw = backend->text_width(backend, open_chat->initials,
                                                 ilen);
                    int ix = area_x + ((av - iw) / 2);

                    if (ix < area_x) {
                        ix = area_x;
                    }
                    backend->draw_text(backend, TG_GUI_PEN_TEXT, ix,
                                       tg_gui_navigation_baseline(backend, av_y, av),
                                       open_chat->initials, ilen);
                }
            }
            text_x = area_x + av + 8;
        }
        tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT, text_x,
                            tg_gui_navigation_baseline(backend, text_top, slot_h),
                            state->title, area_w - (text_x - area_x));
        /* While the peer is typing, the second header line shows "X is
           typing..." in the accent colour instead of the static subtitle
           (Telegram's cue). */
        if (state->typing[0] != '\0') {
            tg_gui_draw_clipped(backend, TG_GUI_PEN_ACCENT, text_x,
                                tg_gui_navigation_baseline(backend, text_top + slot_h,
                                                           slot_h),
                                state->typing,
                                area_w - (text_x - area_x));
        } else {
            tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT_DIM, text_x,
                                tg_gui_navigation_baseline(backend, text_top + slot_h,
                                                           slot_h),
                                state->subtitle,
                                area_w - (text_x - area_x));
        }
    }
}

/* A service line ("Anna added Marco", "You pinned a message"): centred in the
   transcript on a pill of the bubble colour, as the official clients show it,
   and cut with "..." when wider than the column. It takes the row height of
   any system line (lh + 6) and is drawn only while the whole pill is in
   view; it used to start a quarter in, plain, and was never filled. */
static void tg_gui_paint_system_line(tg_gui_backend *backend,
                                     const char *text,
                                     int area_x, int area_w, int y, int lh,
                                     int transcript_top, int transcript_bottom)
{
    char line[TG_GUI_MSG_TEXT_MAX];
    unsigned long length;
    int pad = lh / 2;
    int pill_y = y + 2;
    int pill_h = lh + 2;
    int max_w;
    int pill_w;
    int pill_x;

    max_w = area_w - (2 * pad) - 8;
    if (max_w <= 0 || pill_y < transcript_top ||
        pill_y + pill_h > transcript_bottom) {
        return;
    }
    length = (unsigned long)strlen(text);
    if (length >= sizeof(line)) {
        length = sizeof(line) - 1UL;
    }
    memcpy(line, text, (size_t)length);
    line[length] = '\0';
    if (length > 0UL && backend->text_width(backend, line, length) > max_w) {
        int dots_w = backend->text_width(backend, "...", 3UL);
        unsigned long keep = 0UL;

        if (max_w > dots_w) {
            keep = tg_gui_wrap_fit(backend, line, length, max_w - dots_w);
        }
        if (keep > 0UL && tg_gui_emoji_pair_at(line, length, keep - 1UL, 0)) {
            --keep; /* never half an emoji pair */
        }
        if (keep + 3UL >= sizeof(line)) {
            keep = sizeof(line) - 4UL;
        }
        memcpy(line + keep, "...", 4U);
        length = keep + 3UL;
    }
    pill_w = backend->text_width(backend, line, length) + (2 * pad);
    pill_x = area_x + ((area_w - pill_w) / 2);
    backend->round_bg = TG_GUI_PEN_WINDOW;
    tg_gui_fill_pill(backend, TG_GUI_PEN_SURFACE,
                     tg_gui_make_rect(pill_x, pill_y, pill_w, pill_h));
    backend->draw_text(backend, TG_GUI_PEN_TEXT_DIM, pill_x + pad,
                       tg_gui_centred_baseline(backend, pill_y, pill_h), line,
                       length);
}

static void tg_gui_paint_main(const tg_gui_state *state,
                              tg_gui_backend *backend, int sidebar_w,
                              int width, int content_h, int lh)
{
    int area_x;
    int area_w;
    int header_h;
    int input_h;
    int y;
    int i;
    int transcript_bottom;
    int transcript_top;
    tg_gui_state *st;
    unsigned long layout_metrics;

    /* Clear this panel's own background (the sidebar already does the same), so
       tg_gui_paint no longer needs a leading full-window clear that flashed the
       entire window on every repaint -- very visible on OS3 planar displays. The
       sidebar + this main panel + the status bar tile the whole window. */
    backend->fill_rect(backend, TG_GUI_PEN_WINDOW,
                       tg_gui_make_rect(sidebar_w, 0, width - sidebar_w,
                                        content_h));
    tg_gui_reaction_pictures = state->avatars_enabled;

    area_x = sidebar_w + 12;
    area_w = width - sidebar_w - 24 - TG_GUI_SCROLLBAR_W;
    if (area_w < 40) {
        area_w = 40;
    }
    ((tg_gui_state *)state)->tr_area_x = area_x;
    ((tg_gui_state *)state)->tr_area_w = area_w;
    /* ANY transcript mutation (generation bump) invalidates a char-range
       selection AND a latched-but-unreleased press: at a full ring the count
       stays constant while every index shifts, so a count snapshot lies. */
    if (state->sel_active &&
        (state->msg_gen != state->sel_gen_snap || state->sel_msg < 0 ||
         state->sel_msg >= state->message_count)) {
        ((tg_gui_state *)state)->sel_active = 0;
    }
    if (state->sel_press_armed && state->msg_gen != state->sel_press_gen) {
        ((tg_gui_state *)state)->sel_press_armed = 0;
        ((tg_gui_state *)state)->sel_press_char = -1;
    }

    header_h = tg_gui_header_h(backend);
    tg_gui_paint_header(state, backend, area_x, area_w, header_h);

    input_h = tg_gui_input_h(state, backend, width, sidebar_w, lh);
    ((tg_gui_state *)state)->input_h = input_h; /* cache for the hit-test */
    transcript_bottom = content_h - input_h - 4;

    /* Both header lines and their emoji fit above this stable boundary. */
    y = header_h;
    /* The pinned message, when the chat has one: a bar of one line between
       the header and the messages, which start below it. A click on it
       shows the message (the event loop reads the rect cached here). */
    ((tg_gui_state *)state)->pin_h = 0;
    if (state->pinned_id != 0UL && state->pinned_text[0] != '\0') {
        char label[32];
        unsigned long label_len;
        int bar_h = tg_gui_native_line_height(backend) + 8;
        int bar_x = sidebar_w + 6;
        /* Out to the window's edge, over the scrollbar's column (the
           scrollbar starts below the bar): the bar belongs to the window,
           and it no longer lines up with the messages under it. */
        int bar_w = width - 6 - bar_x;

        /* Several pins: which one this is, "Pinned 2/5: ". */
        if (state->pinned_count > 1 && state->pinned_index >= 1 &&
            state->pinned_index <= state->pinned_count &&
            state->pinned_count < 1000) {
            tg_locale_format(label, sizeof(label), TG_STR(MSG_G_PINNED_D_D), state->pinned_index,
                    state->pinned_count);
        } else {
            tg_gui_copy(label, sizeof(label), TG_STR(MSG_G_PINNED));
        }
        label_len = (unsigned long)strlen(label);
        if (y + bar_h + 2 * lh < transcript_bottom && bar_w > 60) {
            int base = tg_gui_navigation_baseline(backend, y, bar_h);
            int label_w = backend->text_width(backend, label, label_len);
            int tx = bar_x + 10;

            /* A frame of one-pixel lines round the fill, the accent stripe
               inside it. Without the frame the bar was the incoming
               bubble's colour, lined up with the messages, with the stripe
               a selected message has, and it read as one more message in
               the chat (a tester reported it). */
            backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                               tg_gui_make_rect(bar_x, y, bar_w, bar_h));
            backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                               tg_gui_make_rect(bar_x, y, bar_w, 1));
            backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                               tg_gui_make_rect(bar_x, y + bar_h - 1, bar_w,
                                                1));
            backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                               tg_gui_make_rect(bar_x, y, 1, bar_h));
            backend->fill_rect(backend, TG_GUI_PEN_TEXT_DIM,
                               tg_gui_make_rect(bar_x + bar_w - 1, y, 1,
                                                bar_h));
            backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                               tg_gui_make_rect(bar_x + 1, y + 1, 3,
                                                bar_h - 2));
            if (tx + label_w < bar_x + bar_w) {
                backend->draw_text(backend, TG_GUI_PEN_LINK, tx, base, label,
                                   label_len);
                tx += label_w;
            }
            tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT, tx, base,
                                state->pinned_text, bar_x + bar_w - 7 - tx);
            ((tg_gui_state *)state)->pin_x = bar_x;
            ((tg_gui_state *)state)->pin_y = y;
            ((tg_gui_state *)state)->pin_w = bar_w;
            ((tg_gui_state *)state)->pin_h = bar_h;
            y += bar_h + 4;
        }
    }
    transcript_top = y;
    /* 0.9 step 11: the chat's background picture, when one is chosen, over
       the window colour of the messages' area (to the window's edge, under
       the scrollbar drawn later) */
    if (backend->backdrop != 0 && transcript_bottom > transcript_top) {
        (void)backend->backdrop(
            backend, tg_gui_make_rect(sidebar_w, transcript_top,
                                      width - sidebar_w,
                                      transcript_bottom - transcript_top));
    }
    /* Pixel-granular transcript scroll: transcript_scroll is a PIXEL offset up
       from the newest-pinned position (0 = newest pinned to the bottom). This
       lets a single message taller than the viewport be scrolled through fully --
       the old message-granular scroll left such a bubble's tail clipped and
       unreachable. */
    {
        int avail;
        int total;
        int max_scroll;
        int j;

        avail = transcript_bottom - transcript_top;
        total = 0;
        layout_metrics = tg_gui_layout_metrics(backend, area_w, lh,
                                               state->inline_photos);
        for (j = 0; j < state->message_count; ++j) {
            total += tg_gui_message_height_kept(
                state, backend, j, area_w, lh,
                tg_gui_message_grouped(state, j), layout_metrics);
        }
        {
            int real_max = (total > avail) ? (total - avail) : 0;
            /* Forced "pull older" range: when the loaded rows fit (no real scroll)
               but the chat has older history, add a small phantom range so a
               scrollbar is drawn and a drag-up / wheel-up can trigger load_older. */
            int forced = (real_max == 0 && state->more_above &&
                          state->message_count > 0) ? lh : 0;
            int content_scroll;

            max_scroll = real_max + forced;
            /* The painter owns the geometry: clamp the offset the event loop
               advanced freely (cast away const to write the model's own field). */
            st = (tg_gui_state *)state;
            /* One-shot after a jump to a search hit: centre the selected
               message (scroll counts pixels up from the newest-pinned
               bottom, so it is the height below the message plus half its
               own, less half the view). */
            /* The message stays there afterwards: scroll counts from the
               bottom, so a picture arriving in a message under it pushed it
               out of the view (a channel of posts with pictures showed the
               next post). While the reader has not scrolled, it is centred
               again on every paint. */
            if (!st->msg_scroll_to_sel && st->jump_msg_id != 0UL) {
                if (st->selected_msg >= 0 &&
                    st->selected_msg < st->message_count &&
                    st->messages[st->selected_msg].id == st->jump_msg_id &&
                    st->transcript_scroll == st->jump_scroll) {
                    st->msg_scroll_to_sel = 1;
                } else {
                    st->jump_msg_id = 0UL;
                }
            } else if (st->msg_scroll_to_sel) {
                st->jump_msg_id =
                    (st->selected_msg >= 0 &&
                     st->selected_msg < st->message_count)
                        ? st->messages[st->selected_msg].id : 0UL;
            }
            if (st->msg_scroll_to_sel) {
                st->msg_scroll_to_sel = 0;
                if (st->selected_msg >= 0 &&
                    st->selected_msg < st->message_count) {
                    int below = 0;
                    int own_h;

                    for (j = st->selected_msg + 1; j < st->message_count; ++j) {
                        below += tg_gui_message_height_kept(
                            state, backend, j, area_w, lh,
                            tg_gui_message_grouped(state, j), layout_metrics);
                    }
                    own_h = tg_gui_message_height_kept(
                        state, backend, st->selected_msg, area_w, lh,
                        tg_gui_message_grouped(state, st->selected_msg),
                        layout_metrics);
                    st->transcript_scroll = below + own_h / 2 - avail / 2;
                    if (st->transcript_scroll > real_max) {
                        st->transcript_scroll = real_max;
                    }
                }
            }
            if (st->transcript_scroll > max_scroll) {
                st->transcript_scroll = max_scroll;
            }
            if (st->transcript_scroll < 0) {
                st->transcript_scroll = 0;
            }
            if (st->transcript_scroll <= 0) {
                /* at the newest message: the view follows the chat again */
                st->jump_msg_id = 0UL;
            }
            st->jump_scroll = st->transcript_scroll;
            /* Content scroll uses only the REAL range, so a phantom bar keeps the
               newest pinned to the bottom -- the phantom is a load-older handle,
               not an actual scroll into blank space. */
            content_scroll = (st->transcript_scroll < real_max) ?
                             st->transcript_scroll : real_max;
            /* Oldest message's top y; scroll == 0 pins the newest to the bottom. */
            y = transcript_bottom - total + content_scroll;
            if (max_scroll > 0) {
                int ky;
                int kh;

                /* Knob sized against avail+max_scroll: a real overflow gives
                   `total` (unchanged); a phantom range leaves a small gap at the
                   top so there is a knob to grab and drag up. */
                tg_gui_paint_scrollbar(backend, width - TG_GUI_SCROLLBAR_W,
                                       transcript_top, avail, avail + max_scroll,
                                       avail, max_scroll - st->transcript_scroll,
                                       &ky, &kh);
                st->sb_tr_x = width - TG_GUI_SCROLLBAR_W;
                st->sb_tr_ty = transcript_top;
                st->sb_tr_th = avail;
                st->sb_tr_ky = ky;
                st->sb_tr_kh = kh;
                st->sb_tr_max = max_scroll;
            } else {
                st->sb_tr_max = 0;
            }
            /* Scroll-to-bottom button: draw only when NOT at the true newest AND
               a REAL scroll exists. at_true_bottom = (transcript_scroll==0 &&
               !newest_dropped). The phantom pull-older range (real_max==0,
               forced=lh) does NOT count -- there the newest is already pinned to
               the visual bottom, so a jump button would be noise. When the newest
               was evicted by paging, real_max>0 (the stale ring overflows), so the
               button correctly appears even at transcript_scroll==0. */
            {
                int at_true_bottom = (st->transcript_scroll == 0 &&
                                      !st->newest_dropped);
                if (!at_true_bottom && real_max > 0) {
                    int jbw = lh + 8;
                    int jbh = lh + 8;
                    int gap = 4;
                    int jbx = width - TG_GUI_SCROLLBAR_W - jbw - gap;
                    int jby = transcript_bottom - jbh - gap;

                    if (jbx < area_x) {
                        jbx = area_x;
                    }
                    tg_gui_paint_jump_button(backend, jbx, jby, jbw, jbh,
                                             st->unread_below);
                    st->jb_x = jbx;
                    st->jb_y = jby;
                    st->jb_w = jbw;
                    st->jb_h = jbh;
                } else {
                    st->jb_w = 0;
                }
            }
            /* Unread mentions: the "@" button, where the jump button is or
               just over it when both show. */
            st->mb_w = 0;
            if (st->unread_mentions > 0) {
                int mbw = lh + 8;
                int mbh = lh + 8;
                int gap = 4;
                int mbx = width - TG_GUI_SCROLLBAR_W - mbw - gap;
                int mby = transcript_bottom - mbh - gap;

                if (st->jb_w > 0) {
                    mby = st->jb_y - mbh - gap - 2;
                }
                if (mbx < area_x) {
                    mbx = area_x;
                }
                if (mby > transcript_top) {
                    tg_gui_paint_mention_button(backend, mbx, mby, mbw, mbh,
                                                st->unread_mentions);
                    st->mb_x = mbx;
                    st->mb_y = mby;
                    st->mb_w = mbw;
                    st->mb_h = mbh;
                }
            }
        }
    }
    ((tg_gui_state *)state)->msg_cached = state->message_count;
    for (i = 0; i < TG_GUI_MAX_MESSAGES; ++i) {
        ((tg_gui_state *)state)->photo_w[i] = 0;
        ((tg_gui_state *)state)->photo_h[i] = 0;
        ((tg_gui_state *)state)->msg_left[i] = 0;
        ((tg_gui_state *)state)->share_w[i] = 0;
    }
    for (i = 0; i < state->message_count; ++i) {
        const tg_gui_message *message;
        int h;

        message = &state->messages[i];
        /* Cache this row's top (renderer space, scroll already applied) for the
           click-to-reply hit-test; the bottom is the next row's top. */
        ((tg_gui_state *)state)->msg_top[i] = y;
        h = tg_gui_message_height_kept(state, backend, i, area_w, lh,
                                       tg_gui_message_grouped(state, i),
                                       layout_metrics);
        /* A new day opens with its date, on the pill of a service line; the
           row below it starts one line lower. */
        if (tg_gui_message_day_break(state, i)) {
            char day_text[32];

            if (y + lh + 6 > transcript_top && y < transcript_bottom) {
                tg_gui_day_label(state, message->day, day_text,
                                 sizeof(day_text));
                tg_gui_paint_system_line(backend, day_text, area_x, area_w, y,
                                         lh, transcript_top,
                                         transcript_bottom);
            }
            y += lh + 6;
            h -= lh + 6;
        }
        /* Draw only messages intersecting the viewport; each part is clipped to
           [transcript_top, transcript_bottom] inside the bubble. */
        if (y + h > transcript_top && y < transcript_bottom) {
            if ((i == state->selected_msg ||
                 (state->pick_mode && message->picked)) &&
                !message->is_system) {
                /* Clicked-row highlight (and, while several messages are
                   being selected, the mark of each one chosen), same language as the selected chat
                   row in the sidebar: the darker SELECT tint across the row
                   plus the left accent bar; the bubble then paints on top. */
                int by = (y > transcript_top) ? y : transcript_top;
                int bb = (y + h < transcript_bottom) ? (y + h)
                                                     : transcript_bottom;

                if (bb > by) {
                    backend->fill_rect(backend, TG_GUI_PEN_SELECT,
                                       tg_gui_make_rect(area_x - 6, by,
                                                        area_w + 6, bb - by));
                    backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                                       tg_gui_make_rect(area_x - 6, by, 3,
                                                        bb - by));
                }
            }
            if (message->is_system) {
                tg_gui_paint_system_line(backend, message->text, area_x,
                                         area_w, y,
                                         lh, transcript_top,
                                         transcript_bottom);
            } else {
                long sel_lo = -1;
                long sel_hi = -1;
                tg_gui_rect photo_rect;

                if (state->sel_active && i == state->sel_msg) {
                    sel_lo = state->sel_a < state->sel_b ? state->sel_a
                                                         : state->sel_b;
                    sel_hi = (state->sel_a > state->sel_b ? state->sel_a
                                                          : state->sel_b) +
                             1L; /* the char under the pointer is included */
                    {
                        long tl = (long)strlen(message->text);

                        if (sel_hi > tl) {
                            sel_hi = tl;
                        }
                    }
                }
                (void)tg_gui_paint_bubble(
                    backend, message, area_x, area_w, y, lh, transcript_top,
                    transcript_bottom, sel_lo, sel_hi, state->inline_photos,
                    tg_gui_message_grouped(state, i), &photo_rect,
                    &st->msg_left[i]);
                if (photo_rect.w > 0 && photo_rect.h > 0) {
                    st->photo_x[i] = photo_rect.x;
                    st->photo_y[i] = photo_rect.y;
                    st->photo_w[i] = photo_rect.w;
                    st->photo_h[i] = photo_rect.h;
                }
                /* 0.9 step 12: a channel's post gets its share button
                   beside the bubble's foot, where there is room for it,
                   and not in the middle of an album. */
                if (message->is_post && !message->is_own &&
                    message->id != 0UL && !state->pick_mode &&
                    !(tg_gui_message_grouped(state, i) &
                      TG_GUI_RUN_ALBUM_NEXT)) {
                    int sx = tg_gui_last_bubble_right + 6;
                    int sy = tg_gui_last_bubble_bottom - TG_GUI_SHARE_W;

                    if (sx + TG_GUI_SHARE_W <= area_x + area_w &&
                        sy >= transcript_top &&
                        sy + TG_GUI_SHARE_W <= transcript_bottom) {
                        tg_gui_paint_share_button(backend, sx, sy);
                        st->share_x[i] = sx;
                        st->share_y[i] = sy;
                        st->share_w[i] = TG_GUI_SHARE_W;
                    }
                }
            }
        }
        y += h;
    }

    tg_gui_paint_input_row(state, backend);
}

/* Where a dragged row may land, as insert-before targets [*lo, *hi]. The
   pinned rows lead the list and keep to themselves: a pinned row moves among
   the pins (its new place goes to Telegram), any other row stays below them,
   and above Saved Messages when that row ends the list unpinned. */
static void tg_gui_chat_drop_bounds(const tg_gui_state *state, int *lo,
                                    int *hi)
{
    int pins = 0;

    while (pins < state->chat_count && state->chats[pins].pinned) {
        ++pins;
    }
    if (state->drag_src < pins) {
        *lo = 0;
        *hi = pins;
        return;
    }
    *lo = pins;
    *hi = state->chat_count;
    if (state->chat_count > pins &&
        state->chats[state->chat_count - 1].index == TG_GUI_SAVED_PEER_INDEX) {
        *hi = state->chat_count - 1;
    }
}

/* Cursor Y (inner-relative) -> drag-drop insert-before target in [0, chat_count].
   Mirrors tg_gui_paint_sidebar's search_h/row_h/chat_scroll, rounding to the
   nearest inter-row gap so the drop lands where the insertion line is drawn.
   During a drag the target keeps to the dragged row's part of the list
   (tg_gui_chat_drop_bounds), so the line shows where the row will go. */
int tg_gui_chat_drop_target(const tg_gui_state *state, int lh, int y)
{
    int search_h;
    int row_h;
    int rel;
    int slot;
    int target;
    int lo;
    int hi;

    if (state == 0) {
        return 0;
    }
    lh = tg_gui_navigation_line_height(state, lh);
    search_h = tg_gui_sidebar_list_top(state, lh); /* as the painter */
    row_h = (2 * lh) + 12;
    if (row_h < 1) {
        row_h = 1;
    }
    rel = y - search_h;
    slot = (rel + (row_h / 2)) / row_h;
    if (slot < 0) {
        slot = 0;
    }
    target = state->chat_scroll + slot;
    if (target < 0) {
        target = 0;
    }
    if (target > state->chat_count) {
        target = state->chat_count;
    }
    if (state->drag_active && state->drag_src >= 0 &&
        state->drag_src < state->chat_count) {
        tg_gui_chat_drop_bounds(state, &lo, &hi);
        if (target < lo) {
            target = lo;
        }
        if (target > hi) {
            target = hi;
        }
    }
    return target;
}

/* Sidebar width for a given window width -- shared by the painter and the
   hit-test so a click maps to exactly what was drawn. */
int tg_gui_sidebar_w(int width)
{
    int sidebar_w;

    if (width < 280) {
        sidebar_w = width / 3;
    } else {
        sidebar_w = (width * 36) / 100;
        if (sidebar_w < 120) {
            sidebar_w = 120;
        }
        if (sidebar_w > width - 160) {
            sidebar_w = width - 160;
        }
    }
    if (sidebar_w < 1) {
        sidebar_w = 1;
    }
    return sidebar_w;
}


long tg_gui_transcript_char_at(const tg_gui_state *state,
                               tg_gui_backend *backend, int lh, int msg_index,
                               int x, int y)
{
    tg_gui_bubble_geom geo;
    const tg_gui_message *message;
    int ty;
    int k;
    long ls;
    long ll;
    int lx;
    long c;

    if (state == 0 || backend == 0 || msg_index < 0 ||
        msg_index >= state->message_count ||
        state->msg_cached != state->message_count) {
        return -1;
    }
    message = &state->messages[msg_index];
    if (message->is_system || message->text[0] == '\0' ||
        (message->photo_only && message->has_photo)) {
        return -1;
    }
    tg_gui_bubble_geometry(backend, message, state->tr_area_x,
                           state->tr_area_w, lh, state->inline_photos,
                           tg_gui_message_grouped(state, msg_index), &geo);
    ty = y - (state->msg_top[msg_index] +
              (tg_gui_message_day_break(state, msg_index) ? lh + 6 : 0) +
              geo.header_h + geo.top_pad + geo.reply_h + geo.photo_h +
              geo.photo_gap);
    if (geo.reaction_h > 0 && ty >= geo.line_count * lh +
        ((message->time[0] != '\0' || tg_gui_check_count(message) > 0) ?
            geo.status_gap + geo.status_h : 0) + geo.bottom_pad + 2) {
        return -1; /* a reaction chip must not open the body's last URL */
    }
    if (ty < 0) {
        return 0; /* header band or above: clamp to the start */
    }
    k = ty / lh;
    if (k >= geo.line_count) {
        return (long)strlen(message->text); /* below the text: clamp to end */
    }
    ls = (long)geo.starts[k];
    ll = (long)geo.lengths[k];
    lx = x - (geo.bubble_x + geo.pad);
    if (lx <= 0) {
        return ls;
    }
    for (c = 1; c <= ll; ++c) {
        if (tg_gui_marked_width(backend, message->text, (unsigned long)ls,
                                (unsigned long)(ls + c)) > lx) {
            return ls + c - 1;
        }
    }
    return ls + ll;
}

int tg_gui_message_reveal_spoiler(tg_gui_message *m)
{
    unsigned long i;

    if (m == 0 || m->spoiler_open) {
        return 0;
    }
    for (i = 0UL; m->text[i] != '\0'; ++i) {
        if (m->text[i] == TG_TEXT_MARKER_SPOILER) {
            m->spoiler_open = 1;
            return 1;
        }
    }
    return 0;
}

/* If the character at offset `ch` of message `m` sits inside a web link,
   copy the link into out (prefixing bare www. with http://) and return 1.
   A "link" is the whitespace-delimited word around ch, stripped of the
   style markers and wrapping punctuation, starting with http(s):// or www.
   Pure text scan: entities already put the URL text in the message body. */
int tg_gui_first_url(const tg_gui_message *m, char *out,
                     unsigned long out_size)
{
    long i;
    int at_word = 1;

    if (m == 0 || out == 0) {
        return 0;
    }
    for (i = 0L; m->text[i] != '\0'; ++i) {
        char c = m->text[i];

        if (c == ' ' || c == '\n' || c == '\t') {
            at_word = 1;
            continue;
        }
        if (at_word && tg_gui_url_at(m, i, out, out_size)) {
            return 1;
        }
        at_word = 0;
    }
    return 0;
}

/* The address of the link with a text of its own that the character at
   `ch` belongs to: its words stand between two link marks, the number
   after them names a line after the note mark. 1 and the address in out;
   0 when ch is not on such words (or on their number), or the address is
   not there (a text cut short). */
int tg_gui_link_note_at(const char *text, long ch, char *out,
                        unsigned long out_size)
{
    long open = -1;
    long close = -1;
    long i;
    long notes = -1;
    char digit;

    if (text == 0 || out == 0 || out_size == 0UL || ch < 0) {
        return 0;
    }
    out[0] = '\0';
    for (i = 0L; text[i] != '\0'; ++i) {
        /* the mark before the addresses; the one after a block's
           language is followed by the end of its line */
        if (text[i] == TG_TEXT_MARKER_NOTE && text[i + 1L] == '[') {
            notes = i;
            break;
        }
        if (text[i] != TG_TEXT_MARKER_LINK) {
            continue;
        }
        if (open < 0) {
            open = i;
        } else {
            close = i;
            /* the words, their marks, or the "[n]" right after them */
            if (ch >= open && ch <= close + 3L) {
                break;
            }
            open = -1;
            close = -1;
        }
    }
    if (open < 0 || close < 0 || ch < open || ch > close + 3L ||
        text[close + 1L] != '[' || text[close + 2L] < '1' ||
        text[close + 2L] > '9' || text[close + 3L] != ']') {
        return 0;
    }
    digit = text[close + 2L];
    if (notes < 0) {
        for (i = close; text[i] != '\0'; ++i) {
            if (text[i] == TG_TEXT_MARKER_NOTE && text[i + 1L] == '[') {
                notes = i;
                break;
            }
        }
    }
    if (notes < 0) {
        return 0;
    }
    /* the line "[n] address" among those after the mark */
    for (i = notes + 1L; text[i] != '\0'; ++i) {
        if ((i == notes + 1L || text[i - 1L] == '\n') && text[i] == '[' &&
            text[i + 1L] == digit && text[i + 2L] == ']' &&
            text[i + 3L] == ' ') {
            unsigned long n = 0UL;

            for (i += 4L; text[i] != '\0' && text[i] != '\n'; ++i) {
                if (n + 1UL >= out_size) {
                    out[0] = '\0';
                    return 0; /* never half an address */
                }
                out[n++] = text[i];
            }
            out[n] = '\0';
            return n > 0UL;
        }
    }
    return 0;
}

int tg_gui_url_at(const tg_gui_message *m, long ch, char *out,
                  unsigned long out_size)
{
    long len;
    long a;
    long b;
    unsigned long n;
    unsigned long need;
    unsigned long i;
    const char *w;
    long wl;
    int www;

    if (m == 0 || out == 0 || out_size < 12UL || m->is_system ||
        m->text[0] == '\0' || ch < 0) {
        return 0;
    }
    len = (long)strlen(m->text);
    if (ch >= len) {
        ch = len - 1;
    }
    if (tg_gui_link_note_at(m->text, ch, out, out_size)) {
        return 1; /* words that are a link: their own address */
    }
    if (m->text[ch] == ' ' || m->text[ch] == '\n' || m->text[ch] == '\t') {
        return 0; /* clicked the gap between words */
    }
    a = ch;
    while (a > 0 && m->text[a - 1] != ' ' && m->text[a - 1] != '\n' &&
           m->text[a - 1] != '\t') {
        --a;
    }
    b = ch;
    while (b + 1 < len && m->text[b + 1] != ' ' && m->text[b + 1] != '\n' &&
           m->text[b + 1] != '\t') {
        ++b;
    }
    /* Strip style markers and wrapping punctuation from both ends. */
    while (a <= b && (TG_TEXT_IS_MARKER(m->text[a]) ||
                      m->text[a] == '(' || m->text[a] == '<' ||
                      m->text[a] == '[' || m->text[a] == '"' ||
                      m->text[a] == '\'')) {
        ++a;
    }
    while (b >= a && (TG_TEXT_IS_MARKER(m->text[b]) ||
                      m->text[b] == ')' || m->text[b] == '>' ||
                      m->text[b] == ']' || m->text[b] == '"' ||
                      m->text[b] == '\'' || m->text[b] == '.' ||
                      m->text[b] == ',' || m->text[b] == ';' ||
                      m->text[b] == ':' || m->text[b] == '!' ||
                      m->text[b] == '?')) {
        --b;
    }
    if (b < a) {
        return 0;
    }
    w = m->text + a;
    wl = b - a + 1;
    www = 0;
    /* The minimum lengths MUST match tg_gui_link_span's, or the renderer
       underlines addresses this refuses to open: scheme plus at least one
       character of host (http://x, https://x, www.a). */
    if ((wl > 7 && strncmp(w, "http://", 7) == 0) ||
        (wl > 8 && strncmp(w, "https://", 8) == 0)) {
        ;
    } else if (wl > 4 && strncmp(w, "www.", 4) == 0) {
        www = 1; /* bare www.: prefix a scheme for the opener */
    } else {
        return 0;
    }
    need = www ? 7UL : 0UL;
    for (i = 0UL; i < (unsigned long)wl; ++i) {
        if (!TG_TEXT_IS_MARKER(w[i])) {
            ++need;
        }
    }
    if (need + 1UL > out_size) {
        return 0; /* longer than the caller can take: not clickable */
    }
    n = 0UL;
    if (www) {
        strcpy(out, "http://");
        n = 7UL;
    }
    for (i = 0UL; i < (unsigned long)wl; ++i) {
        if (!TG_TEXT_IS_MARKER(w[i])) {
            out[n++] = w[i];
        }
    }
    out[n] = '\0';
    return 1;
}

int tg_gui_reply_quote_take(tg_gui_state *state, int mi)
{
    static char sel[TG_GUI_MSG_TEXT_MAX];

    if (state == 0) {
        return 0;
    }
    state->reply_quote[0] = '\0';
    state->reply_quote_id = 0UL;
    if (mi < 0 || mi >= state->message_count || !state->sel_active ||
        state->sel_msg != mi ||
        !tg_gui_selection_get(state, sel, sizeof(sel))) {
        return 0;
    }
    tg_gui_strip_markers(state->reply_quote, sizeof(state->reply_quote), sel);
    if (state->reply_quote[0] == '\0') {
        return 0;
    }
    state->reply_quote_id = state->messages[mi].id;
    return 1;
}

const char *tg_gui_reply_quote_for_send(const tg_gui_state *state)
{
    if (state == 0 || state->reply_to_id == 0UL ||
        state->reply_quote_id != state->reply_to_id ||
        state->reply_quote[0] == '\0') {
        return 0;
    }
    return state->reply_quote;
}

int tg_gui_selection_get(const tg_gui_state *state, char *out,
                         unsigned long out_size)
{
    long lo;
    long hi;
    long tl;
    const char *text;

    if (state == 0 || out == 0 || out_size == 0UL || !state->sel_active ||
        state->sel_msg < 0 || state->sel_msg >= state->message_count) {
        return 0;
    }
    text = state->messages[state->sel_msg].text;
    tl = (long)strlen(text);
    lo = state->sel_a < state->sel_b ? state->sel_a : state->sel_b;
    hi = (state->sel_a > state->sel_b ? state->sel_a : state->sel_b) + 1L;
    if (lo < 0) {
        lo = 0;
    }
    if (hi > tl) {
        hi = tl;
    }
    if (hi <= lo) {
        return 0;
    }
    if ((unsigned long)(hi - lo) >= out_size) {
        hi = lo + (long)out_size - 1L;
    }
    memcpy(out, text + lo, (unsigned long)(hi - lo));
    out[hi - lo] = '\0';
    return 1;
}

int tg_gui_hit_test(const tg_gui_state *state, int width, int height, int lh,
                    int x, int y)
{
    int sidebar_w;
    int status_h;
    int content_h;
    int input_h;

    if (state != 0 && state->sticker_active) {
        int shit = tg_gui_sticker_hit(state, x, y);

        if (shit >= 0) {
            return shit;
        }
    }
    if (state != 0 && state->emoji_active) {
        int ecell = tg_gui_emoji_cell_at(state, width, lh, x, y);

        if (ecell >= 0) {
            return TG_GUI_HIT_EMOJI_BASE + ecell;
        }
    }
    if (state == 0 || lh <= 0 || width <= 0 || height <= 0) {
        return TG_GUI_HIT_NONE;
    }
    status_h = lh + 6;
    content_h = height - status_h;
    sidebar_w = tg_gui_sidebar_w(width);
    input_h = (state->input_h > 0) ? state->input_h : (lh + 14);
    /* The input row / Send button live along the bottom of the right pane. */
    if (y >= content_h - input_h && y < content_h - 4 && x >= sidebar_w &&
        tg_gui_pick_count(state) > 0) {
        /* The bar of the selected messages stands where the composer was. */
        if (state->pick_fw_w > 0 && x >= state->pick_fw_x &&
            x < state->pick_fw_x + state->pick_fw_w) {
            return TG_GUI_HIT_PICK_FORWARD;
        }
        if (state->pick_del_w > 0 && x >= state->pick_del_x &&
            x < state->pick_del_x + state->pick_del_w) {
            return TG_GUI_HIT_PICK_DELETE;
        }
        if (state->pick_can_w > 0 && x >= state->pick_can_x &&
            x < state->pick_can_x + state->pick_can_w) {
            return TG_GUI_HIT_PICK_CANCEL;
        }
        return TG_GUI_HIT_NONE;
    }
    if (y >= content_h - input_h && y < content_h - 4 && x >= sidebar_w) {
        /* When replying, the top line of the region is the "<sender>: <snippet>"
           header; its far-right "X" cancels the reply, the rest just focuses. */
        if (state->reply_to_id != 0UL &&
            y < content_h - input_h + lh + 4 + TG_GUI_REPLY_LIFT) {
            if (x >= width - 26) {
                return TG_GUI_HIT_REPLY_CANCEL;
            }
            return TG_GUI_HIT_INPUT;
        }
        if (state->emoji_enabled &&
            x >= width - 64 - TG_GUI_EMOJI_BUTTON_W && x < width - 64) {
            return TG_GUI_HIT_EMOJI_BUTTON;
        }
        if (x >= sidebar_w + 8 &&
            x < sidebar_w + 8 + TG_GUI_ATTACH_BUTTON_W) {
            return TG_GUI_HIT_ATTACH_BUTTON;
        }
        if (state->bot_menu && x >= sidebar_w + 8 + TG_GUI_ATTACH_BUTTON_W &&
            x < sidebar_w + 8 + TG_GUI_ATTACH_BUTTON_W + TG_GUI_BOT_BUTTON_W) {
            return TG_GUI_HIT_BOT_MENU;
        }
        if (x >= width - 64) {
            return TG_GUI_HIT_SEND;
        }
        return TG_GUI_HIT_INPUT;
    }
    /* Sidebar chat rows (search box on top, then fixed-height rows). */
    if (x >= 0 && x < sidebar_w && y >= 0 && y < content_h) {
        int search_h;
        int row_h;
        int nav_lh = tg_gui_navigation_line_height(state, lh);

        search_h = tg_gui_sidebar_list_top(state, nav_lh);
        row_h = (2 * nav_lh) + 12;
        if (y >= nav_lh + 10 &&
            y < nav_lh + 10 + tg_gui_folder_band_h(state, nav_lh)) {
            return TG_GUI_HIT_FOLDER; /* the folder band */
        }
        if (y >= nav_lh + 10 && y < search_h) {
            return TG_GUI_HIT_ARCHIVE; /* the Archive's band */
        }
        if (y >= search_h) {
            int row;

            row = (y - search_h) / row_h + state->chat_scroll;
            if (row >= 0 && row < state->chat_count) {
                return row;
            }
        } else {
            return TG_GUI_HIT_SEARCH; /* the search box strip at the top */
        }
    }
    /* A click on a transcript bubble picks it as the reply target. Use the row
       tops cached by the last paint (msg_top[]/msg_cached); scan newest-first so
       the topmost row wins when the cached bounds touch. System lines and the
       not-yet-acked optimistic echo (id == 0) cannot be replied to. */
    if (x >= sidebar_w && y >= 0 && y < content_h - input_h
        && state->msg_cached > 0) {
        int last = state->msg_cached;
        int mi;

        if (last > state->message_count) {
            last = state->message_count;
        }
        /* The pinned bar covers the top of the transcript: nothing under
           it can be picked. */
        if (state->pin_h > 0 && y >= state->pin_y &&
            y < state->pin_y + state->pin_h) {
            return TG_GUI_HIT_NONE;
        }
        for (mi = last - 1; mi >= 0; --mi) {
            if (state->messages[mi].has_photo && state->photo_w[mi] > 0 &&
                state->photo_h[mi] > 0 && x >= state->photo_x[mi] &&
                x < state->photo_x[mi] + state->photo_w[mi] &&
                y >= state->photo_y[mi] &&
                y < state->photo_y[mi] + state->photo_h[mi]) {
                return TG_GUI_HIT_PHOTO_BASE - mi;
            }
        }
        for (mi = last - 1; mi >= 0; --mi) {
            int top = state->msg_top[mi];
            int bot = (mi + 1 < last) ? state->msg_top[mi + 1]
                                      : (content_h - input_h);

            if (y >= top && y < bot) {
                const tg_gui_message *m = &state->messages[mi];

                if (m->is_system || m->id == 0UL) {
                    return TG_GUI_HIT_NONE;
                }
                return TG_GUI_HIT_MESSAGE_BASE - mi;
            }
        }
    }
    return TG_GUI_HIT_NONE;
}

/* Draws one centered line, clamped into the window so it never overflows. */
static void tg_gui_draw_centered(tg_gui_backend *backend, int pen, int width,
                                 int baseline, const char *text)
{
    int tw;
    int x;

    if (text == 0 || text[0] == '\0' || baseline < 0) {
        return;
    }
    tw = backend->text_width(backend, text, (unsigned long)strlen(text));
    x = (width - tw) / 2;
    if (x < 2) {
        x = 2;
    }
    tg_gui_draw_clipped(backend, pen, x, baseline, text, width - x - 2);
}

tg_gui_rect tg_gui_login_input_rect(int width, int height, int lh)
{
    int box_w;

    box_w = (width - 40 < 280) ? (width - 40) : 280;
    if (box_w < 40) {
        box_w = (width > 8) ? (width - 8) : width;
    }
    return tg_gui_make_rect((width / 2) - (box_w / 2),
                            (height / 2) + 4,
                            box_w,
                            lh + 8);
}

/* Draws just the login input box: the SURFACE field, the typed text (masked for
   the 2FA password) centred in the box, and the blinking caret. Factored out of
   tg_gui_paint_login so the caret blink (tg_gui_paint_caret) repaints ONLY this
   box, not the whole login screen. Geometry is recomputed to match
   tg_gui_paint_login. */
static void tg_gui_paint_login_input(const tg_gui_state *state,
                                     tg_gui_backend *backend)
{
    int width;
    int height;
    int lh;
    tg_gui_rect box;
    int box_w;
    int box_x;
    int box_y;
    int box_h;
    const char *field;
    char masked[TG_GUI_TEXT_MAX];

    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return;
    }
    box = tg_gui_login_input_rect(width, height, lh);
    box_x = box.x;
    box_y = box.y;
    box_w = box.w;
    box_h = box.h;
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE, box);

    if (state->input_masked) {
        unsigned long n;
        unsigned long i;

        n = (unsigned long)strlen(state->input);
        if (n >= sizeof(masked)) {
            n = sizeof(masked) - 1UL;
        }
        for (i = 0UL; i < n; ++i) {
            masked[i] = '*';
        }
        masked[n] = '\0';
        field = masked;
    } else {
        field = state->input;
    }
    {
        int tw;
        int text_x;

        /* Centre the typed text in the box so it lines up under the centred
           title/status above and the hint below. Long input falls back to
           left-aligned + clipped to the box. */
        tw = backend->text_width(backend, field, (unsigned long)strlen(field));
        text_x = box_x + (box_w - tw) / 2;
        if (text_x < box_x + 6) {
            text_x = box_x + 6;
        }
        /* Vertically too, like the composer: with emoji on, lh is the taller
           emoji cell, and a baseline at box_y + lh + 1 sat the digits low. */
        tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT, text_x,
                            tg_gui_centred_baseline(backend, box_y, box_h),
                            field, box_x + box_w - 6 - text_x);
        if (state->cursor_on) {
            int caret_x;

            caret_x = text_x + tw;
            if (caret_x < box_x + box_w - 2) {
                backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                                   tg_gui_make_rect(caret_x, box_y + 3, 2,
                                                    box_h - 6));
            }
        }
    }
}

/* The first-login screen: a centered panel with the title, the current prompt
   (state->status), the input field (masked for the 2FA password) with caret,
   and a key hint. Shown while state->mode is a TG_GUI_MODE_LOGIN_* value. */
/* One-shot trail for the very first paint (--gui-live-debug): a field crash
   inside the initial render leaves the LAST primitive named in the log (an
   AmiKit 12/13 setup dies exactly there, both on PiStorm and under WinUAE,
   while the TUI works). Later repaints skip the trail. */
static int tg_gui_first_paint_logged;

/* The DIRECT render path runs the whole painter under LockLayerRom, where the
   trail's DOS I/O must never happen (a filesystem requester under a layer lock
   deadlocks Intuition): the window backend calls this before locking, so the
   trail stays exclusive to the off-screen (unlocked) render. */
void tg_gui_paint_trail_off(void)
{
    tg_gui_first_paint_logged = 1;
}

/* The QR login screen: the code to scan, dark modules on a white field
   with its quiet margin, as large as the window allows, the three steps on
   the phone under it, and how to log in with the number instead. The code
   is encoded once per link (a few hundred thousand steps on a 68000), and
   each row's dark modules go out as runs, not one fill per module. */
static tg_qr_code tg_gui_qr;
static char tg_gui_qr_for[sizeof(((tg_gui_state *)0)->login_qr)];
static int tg_gui_qr_ready;

static void tg_gui_paint_login_qr(const tg_gui_state *state,
                                  tg_gui_backend *backend)
{
    const char *steps[3];
    int width = backend->width(backend);
    int height = backend->height(backend);
    int lh = backend->line_height(backend);
    int quiet = 4;
    int cells;
    int ratio;
    int mw;
    int mh;
    int side_w;
    int side_h;
    int text_h;
    int top;
    int x0;
    int y0;
    int y;
    int i;

    steps[0] = TG_STR(MSG_QR_STEP1);
    steps[1] = TG_STR(MSG_QR_STEP2);
    steps[2] = TG_STR(MSG_QR_STEP3);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return;
    }
    if (tg_gui_clear_background) {
        backend->fill_rect(backend, TG_GUI_PEN_WINDOW,
                           tg_gui_make_rect(0, 0, width, height));
    }
    if (strcmp(tg_gui_qr_for, state->login_qr) != 0) {
        tg_gui_copy(tg_gui_qr_for, sizeof(tg_gui_qr_for), state->login_qr);
        tg_gui_qr_ready =
            state->login_qr[0] != '\0' &&
            tg_qr_encode((const unsigned char *)state->login_qr,
                         (unsigned long)strlen(state->login_qr), -1,
                         &tg_gui_qr) == 0;
    }
    /* title, three steps, status, keys: six lines and their gaps; a
       failure adds its reason's own line above what to do about it */
    text_h = 6 * lh + 28 + (state->status_hint[0] != '\0' ? lh + 2 : 0);
    cells = (tg_gui_qr_ready ? tg_gui_qr.size : 37) + 2 * quiet;
    ratio = (state->pixel_ratio10 >= 5 && state->pixel_ratio10 <= 40)
                ? state->pixel_ratio10
                : 10;
    tg_qr_module_size(width - 8, height - text_h - 8, cells, ratio, 1, &mw,
                      &mh);
    if (mw < 3) {
        /* A small window: half the margin, which phones still read, for
           bigger modules. */
        quiet = 2;
        cells -= 4;
        tg_qr_module_size(width - 8, height - text_h - 8, cells, ratio, 1,
                          &mw, &mh);
    }
    side_w = mw * cells;
    side_h = mh * cells;
    top = (height - (text_h + side_h)) / 2;
    if (top < 2) {
        top = 2;
    }
    tg_gui_draw_centered(backend, TG_GUI_PEN_ACCENT, width, top + lh,
                         TG_APP_TITLE);
    y0 = top + lh + 8;
    x0 = (width - side_w) / 2;
    if (tg_gui_qr_ready) {
        /* BADGE_TEXT is pure white and WINDOW nearly black on every lane:
           the strongest contrast the palette has. */
        backend->fill_rect(backend, TG_GUI_PEN_BADGE_TEXT,
                           tg_gui_make_rect(x0, y0, side_w, side_h));
        for (y = 0; y < tg_gui_qr.size; ++y) {
            int x = 0;

            while (x < tg_gui_qr.size) {
                int run = 0;

                while (x + run < tg_gui_qr.size &&
                       tg_qr_dark(&tg_gui_qr, x + run, y)) {
                    ++run;
                }
                if (run > 0) {
                    backend->fill_rect(
                        backend, TG_GUI_PEN_WINDOW,
                        tg_gui_make_rect(x0 + (x + quiet) * mw,
                                         y0 + (y + quiet) * mh,
                                         run * mw, mh));
                    x += run;
                } else {
                    ++x;
                }
            }
        }
    } else {
        backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                           tg_gui_make_rect(x0, y0, side_w, side_h));
    }
    y = y0 + side_h + 6 + lh;
    for (i = 0; i < 3; ++i) {
        tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT, width, y, steps[i]);
        y += lh + 2;
    }
    y += 4;
    if (state->status_hint[0] != '\0') {
        /* a failure: its reason on a line of its own under the steps (it
           used to go one line up, over step 3), what to do under it */
        tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT_DIM, width, y,
                             state->status);
        y += lh + 2;
    }
    tg_gui_draw_centered(backend, TG_GUI_PEN_ACCENT, width, y,
                         state->status_hint[0] != '\0' ? state->status_hint
                                                       : state->status);
    y += lh + 6;
    tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT_DIM, width, y,
                         TG_STR(MSG_QR_KEYS));
}

static void tg_gui_paint_login(const tg_gui_state *state,
                               tg_gui_backend *backend)
{
    int width;
    int height;
    int lh;
    int mid;
    int footer;

    if (state->mode == TG_GUI_MODE_LOGIN_QR) {
        tg_gui_paint_login_qr(state, backend);
        tg_gui_first_paint_logged = 1;
        return;
    }

    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return;
    }
    if (!tg_gui_first_paint_logged) {
        tg_gui_log("login paint: clear");
    }
    if (tg_gui_clear_background) {
        backend->fill_rect(backend, TG_GUI_PEN_WINDOW,
                           tg_gui_make_rect(0, 0, width, height));
    }
    mid = height / 2;

    if (!tg_gui_first_paint_logged) {
        tg_gui_log("login paint: title+status");
    }
    tg_gui_draw_centered(backend, TG_GUI_PEN_ACCENT, width, mid - (3 * lh),
                         TG_APP_TITLE);
    tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT_DIM, width, mid - (2 * lh),
                         TG_STR(MSG_G_INTRO_NOTE));
    tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT, width, mid - lh,
                         state->status);

    if (!tg_gui_first_paint_logged) {
        tg_gui_log("login paint: input box");
    }
    tg_gui_paint_login_input(state, backend);

    if (!tg_gui_first_paint_logged) {
        tg_gui_log("login paint: footer");
    }
    /* What to do about a failure, just under the field (whose box ends at
       mid + lh + 12); the key hints then move one line down. */
    footer = mid + (3 * lh);
    if (state->status_hint[0] != '\0' ||
        state->mode == TG_GUI_MODE_LOGIN_PHONE) {
        /* With nothing to correct, the number screen says that an account
           must exist already; a failure's own hint takes the line. */
        tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT_DIM, width,
                             mid + (2 * lh) + 12,
                             state->status_hint[0] != '\0'
                                 ? state->status_hint
                                 : TG_STR(MSG_G_ACCOUNT_NOTE));
        footer = mid + (3 * lh) + 16; /* one line under the hint */
    }
    tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT_DIM, width, footer,
                         TG_STR(MSG_G_LOGIN_KEYS));
    if (state->mode == TG_GUI_MODE_LOGIN_CODE) {
        /* When Telegram named another route, say how to ask for it: the
           in-app code does not always show up, and the official apps offer
           the same way out after a wait. */
        const char *route = tg_mtproto_sent_code_next_route();

        if (route != 0) {
            char hint[64];

            tg_locale_format(hint, sizeof(hint), TG_STR(MSG_G_NO_CODE_PRESS_S),
                             route);
            tg_gui_draw_centered(backend, TG_GUI_PEN_TEXT_DIM, width,
                                 footer + lh + 2, hint);
        }
    }
    if (!tg_gui_first_paint_logged) {
        tg_gui_log("login paint: done");
        tg_gui_first_paint_logged = 1;
    }
}

static void tg_gui_paint_context_menu(const tg_gui_state *state,
                                      tg_gui_backend *backend);

/* Repaints ONLY the active caret region -- the composer input row in chat mode,
   or the login input box otherwise -- so the ~2 Hz caret blink no longer
   repaints the whole window (a visible, constant refresh on slow OS3 displays).
   Geometry is recomputed by the panel helpers to match a full tg_gui_paint. */
void tg_gui_paint_caret(const tg_gui_state *state, tg_gui_backend *backend)
{
    if (state == 0 || backend == 0) {
        return;
    }
    if (state->mode == TG_GUI_MODE_LOGIN_QR) {
        return; /* no field and no caret on the QR screen */
    }
    if (state->mode != TG_GUI_MODE_CHAT) {
        tg_gui_paint_login_input(state, backend);
    } else if (state->search_active) {
        tg_gui_paint_search_box(state, backend);
    } else {
        tg_gui_paint_input_row(state, backend);
        /* An open right-click menu can overlap the input row (opening it on
           the LAST message pops it up right above the composer), and this
           partial repaint would erase that slice of it a blink later -- the
           full repaint draws the popup last for exactly that reason. Repaint
           it on top; no-op while the menu is closed. (Sam460/OS4 field
           report, issue #5 follow-up.) */
        tg_gui_paint_context_menu(state, backend);
    }
}

/* --- Right-click context menu (popup at the pointer) ------------------- */

/* Items shown for the open menu, by target message: Reply always; Edit + Delete
   only on an OWN message with a server id. Fills labels[]/ids[] (each sized
   TG_GUI_CTX_ITEMS_MAX) and returns the count. */
void tg_gui_note_open_chat(tg_gui_state *state)
{
    if (state == 0 || state->selected_chat < 0 ||
        state->selected_chat >= state->chat_count ||
        tg_gui_topics_listed(state)) { /* a topic's row is no chat */
        return;
    }
    state->open_chat = state->chats[state->selected_chat];
    state->open_chat_valid = 1;
}

/* The row of the chat open in the transcript: its sidebar row, or the copy
   taken when it was opened while it sits in the other list (selected_chat
   -1). NULL when there is neither. */
const tg_gui_chat *tg_gui_open_chat_row(const tg_gui_state *state)
{
    if (state == 0) {
        return 0;
    }
    if (state->selected_chat >= 0 &&
        state->selected_chat < state->chat_count &&
        !tg_gui_topics_listed(state)) {
        return &state->chats[state->selected_chat];
    }
    return state->open_chat_valid ? &state->open_chat : 0;
}

static int tg_gui_pick_can(const tg_gui_message *m)
{
    return !m->is_system && m->id != 0UL;
}

int tg_gui_pick_count(const tg_gui_state *state)
{
    int n = 0;
    int i;

    if (state == 0 || !state->pick_mode) {
        return 0;
    }
    for (i = 0; i < state->message_count; ++i) {
        if (state->messages[i].picked) {
            ++n;
        }
    }
    return n;
}

void tg_gui_pick_end(tg_gui_state *state)
{
    int i;

    if (state == 0) {
        return;
    }
    for (i = 0; i < state->message_count; ++i) {
        state->messages[i].picked = 0;
    }
    state->pick_mode = 0;
    state->pick_anchor_id = 0UL;
}

void tg_gui_pick_begin(tg_gui_state *state, int mi)
{
    if (state == 0 || mi < 0 || mi >= state->message_count ||
        !tg_gui_pick_can(&state->messages[mi])) {
        return;
    }
    tg_gui_pick_end(state);
    state->pick_mode = 1;
    state->messages[mi].picked = 1;
    state->pick_anchor_id = state->messages[mi].id;
    /* The bar takes the composer's place: what was going on there stops.
       The text typed stays, for when the bar goes. */
    state->composing = 0;
    state->reply_to_id = 0UL;
    state->selected_msg = -1;
}

int tg_gui_pick_gutter(const tg_gui_state *state, int mi, int x)
{
    if (state == 0 || mi < 0 || mi >= state->message_count ||
        mi >= state->msg_cached || !tg_gui_pick_can(&state->messages[mi])) {
        return 0;
    }
    /* msg_left 0 (not drawn, a service line) leaves no gutter */
    return x >= state->tr_area_x - 8 && x < state->msg_left[mi];
}

int tg_gui_pick_toggle(tg_gui_state *state, int mi, int extend)
{
    int count;
    int i;

    if (state == 0 || !state->pick_mode || mi < 0 ||
        mi >= state->message_count ||
        !tg_gui_pick_can(&state->messages[mi])) {
        return tg_gui_pick_count(state);
    }
    if (extend && state->pick_anchor_id != 0UL) {
        int from = -1;

        for (i = 0; i < state->message_count; ++i) {
            if (state->messages[i].id == state->pick_anchor_id) {
                from = i;
                break;
            }
        }
        if (from >= 0) {
            int lo = from < mi ? from : mi;
            int hi = from < mi ? mi : from;

            for (i = lo; i <= hi; ++i) {
                if (tg_gui_pick_can(&state->messages[i])) {
                    state->messages[i].picked = 1;
                }
            }
            return tg_gui_pick_count(state);
        }
    }
    state->messages[mi].picked = state->messages[mi].picked ? 0 : 1;
    state->pick_anchor_id = state->messages[mi].id;
    count = tg_gui_pick_count(state);
    if (count == 0) {
        tg_gui_pick_end(state); /* nothing left chosen: the composer is back */
    }
    return count;
}

int tg_gui_pick_ids(const tg_gui_state *state, unsigned long *ids, int max,
                    int which)
{
    int self_chat;
    int n = 0;
    int i;
    int j;

    if (state == 0 || ids == 0 || max <= 0 || !state->pick_mode) {
        return 0;
    }
    self_chat = tg_gui_open_chat_is_self(state);
    for (i = 0; i < state->message_count && n < max; ++i) {
        const tg_gui_message *m = &state->messages[i];
        int own = m->is_own || self_chat;

        if (!m->picked || !tg_gui_pick_can(m) ||
            (which == TG_GUI_PICK_OWN && !own) ||
            (which == TG_GUI_PICK_OTHERS && own)) {
            continue;
        }
        /* Oldest first, whatever order the transcript holds them in. */
        for (j = n; j > 0 && ids[j - 1] > m->id; --j) {
            ids[j] = ids[j - 1];
        }
        ids[j] = m->id;
        ++n;
    }
    return n;
}

int tg_gui_open_chat_is_self(const tg_gui_state *state)
{
    const tg_gui_chat *row = tg_gui_open_chat_row(state);

    return row != 0 && row->index == TG_GUI_SAVED_PEER_INDEX;
}

int tg_gui_context_follow(tg_gui_state *state)
{
    int i;

    if (state == 0 || !state->ctx_visible || state->ctx_chat > 0 ||
        state->ctx_msg_id == 0UL) {
        return state != 0 && state->ctx_visible;
    }
    if (state->ctx_msg >= 0 && state->ctx_msg < state->message_count &&
        state->messages[state->ctx_msg].id == state->ctx_msg_id) {
        return 1;
    }
    for (i = 0; i < state->message_count; ++i) {
        if (state->messages[i].id == state->ctx_msg_id &&
            !state->messages[i].is_system) {
            state->ctx_msg = i;
            return 1;
        }
    }
    state->ctx_visible = 0;
    state->ctx_react = 0;
    state->ctx_poll = 0;
    state->ctx_attach = 0;
    state->ctx_msg = -1;
    state->ctx_msg_id = 0UL;
    return 0;
}

/* The first grid holds ten cells. It shows the defaults (the chat allows
   all) or the start of the chat's list; when there is more to choose from,
   its last cell is the arrow to the whole list instead. */
static int tg_gui_react_more(const tg_gui_state *state)
{
    return !state->react_all &&
           (state->react_defaults ? state->react_choice_count > 0
                                  : state->react_choice_count >
                                        TG_REACTION_DEFAULTS);
}

static int tg_gui_react_choice_count(const tg_gui_state *state)
{
    if (state->react_all && state->react_choice_count > 0) {
        return state->react_choice_count;
    }
    if (tg_gui_react_more(state)) {
        return TG_REACTION_DEFAULTS;
    }
    return state->react_choice_count > 0 && !state->react_defaults
               ? state->react_choice_count
               : TG_REACTION_DEFAULTS;
}

/* 0.9: what an admin does to a member, after the person's own lines;
   can is TG_GUI_MEMBER_* (see tg_gui_session.h): a removed one is let
   back in, a restricted one has the limits lifted. */
static void tg_gui_member_items(int can, const char **labels, int *ids,
                                int *n)
{
    if ((can & 1) != 0) { /* TG_GUI_MEMBER_REMOVE */
        labels[*n] = TG_STR(MSG_G_MEMBER_REMOVE);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_REMOVE;
    }
    if ((can & 2) != 0) { /* BAN */
        labels[*n] = TG_STR(MSG_G_MEMBER_BAN);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_BAN;
    }
    if ((can & 4) != 0) { /* RESTRICT */
        labels[*n] = TG_STR(MSG_G_MEMBER_RESTRICT);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_RESTRICT;
    }
    if ((can & 8) != 0) { /* UNBAN: restricted when they may be removed */
        labels[*n] = (can & 1) != 0 ? TG_STR(MSG_G_MEMBER_LIFT)
                                    : TG_STR(MSG_G_MEMBER_LET_BACK);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_UNBAN;
    }
    if ((can & 16) != 0) { /* PROMOTE: an admin already when DISMISS */
        labels[*n] = (can & 32) != 0 ? TG_STR(MSG_G_MEMBER_ADMIN_RIGHTS)
                                     : TG_STR(MSG_G_MEMBER_MAKE_ADMIN);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_PROMOTE;
    }
    if ((can & 32) != 0) { /* DISMISS */
        labels[*n] = TG_STR(MSG_G_MEMBER_DISMISS);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_DISMISS;
    }
    if ((can & 64) != 0) { /* ACCEPT: a join request */
        labels[*n] = TG_STR(MSG_G_MEMBER_ACCEPT);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_ACCEPT;
    }
    if ((can & 128) != 0) { /* DECLINE */
        labels[*n] = TG_STR(MSG_G_MEMBER_DECLINE);
        ids[(*n)++] = TG_GUI_CTX_MEMBER_DECLINE;
    }
}

/* 1.0 step 5: what an admin of the community on show does to its chat
   under the pointer, and the chats asking to join it. */
static void tg_gui_community_admin_items(const tg_gui_state *state,
                                         const char **labels, int *ids,
                                         int *n)
{
    if (state->ctx_community_link > 0) {
        labels[*n] = state->ctx_community_link == 2
                         ? TG_STR(MSG_G_SHOW_IN_COMMUNITY)
                         : TG_STR(MSG_G_HIDE_FROM_COMMUNITY);
        ids[(*n)++] = TG_GUI_CTX_COMMUNITY_SHOWN;
        labels[*n] = TG_STR(MSG_G_REMOVE_FROM_COMMUNITY);
        ids[(*n)++] = TG_GUI_CTX_COMMUNITY_REMOVE;
    }
    if (state->community_view && state->community_requests > 0UL) {
        labels[*n] = state->ctx_community_req_label;
        ids[(*n)++] = TG_GUI_CTX_COMMUNITY_REQUESTS;
    }
}

/* Entry i's codepoint, 0 for the arrow. */
static unsigned long tg_gui_react_choice(const tg_gui_state *state, int i)
{
    if (state->react_all && state->react_choice_count > 0) {
        return state->react_choices[i];
    }
    if (tg_gui_react_more(state) && i == TG_REACTION_DEFAULTS - 1) {
        return 0UL;
    }
    return state->react_choice_count > 0 && !state->react_defaults
               ? state->react_choices[i]
               : tg_reaction_default(i);
}

int tg_gui_react_set_choices(tg_gui_state *state,
                             const tg_reactions_allowed *allowed)
{
    int i;

    state->react_choice_count = 0;
    state->react_defaults = 0;
    state->react_all = 0;
    if (allowed == 0 || allowed->mode == TG_REACTIONS_ALLOW_ALL) {
        /* Every standard reaction the sheet draws, behind the defaults. */
        state->react_defaults = 1;
        for (i = 0; i < TG_REACTION_STANDARD &&
                    state->react_choice_count < TG_GUI_REACT_CHOICES_MAX;
             ++i) {
            if (tg_gui_emoji_index_of(tg_reaction_standard(i)) >= 0) {
                state->react_choices[state->react_choice_count++] =
                    tg_reaction_standard(i);
            }
        }
        return TG_GUI_REACT_CHOICES_OK;
    }
    if (allowed->mode == TG_REACTIONS_ALLOW_NONE || allowed->count <= 0) {
        return TG_GUI_REACT_CHOICES_NONE;
    }
    /* The chat's list in its own order, as far as the sheet can draw it. */
    for (i = 0; i < allowed->count && i < TG_REACTION_ALLOWED_MAX &&
                state->react_choice_count < TG_GUI_REACT_CHOICES_MAX; ++i) {
        if (tg_gui_emoji_index_of(allowed->cps[i]) >= 0) {
            state->react_choices[state->react_choice_count++] =
                allowed->cps[i];
        }
    }
    return state->react_choice_count > 0 ? TG_GUI_REACT_CHOICES_OK
                                         : TG_GUI_REACT_CHOICES_UNDRAWN;
}

unsigned long tg_gui_react_choice_at(const tg_gui_state *state, int i)
{
    if (state == 0 || i < 0 || i >= tg_gui_react_choice_count(state)) {
        return 0UL;
    }
    return tg_gui_react_choice(state, i);
}

int tg_gui_topics_listed(const tg_gui_state *state)
{
    return state != 0 && state->topic_view && state->chat_count > 0 &&
           state->chats[0].index == TG_GUI_TOPIC_BACK_INDEX;
}

unsigned long tg_gui_avatar_prefetch_gap(unsigned long last_ms,
                                         int quick_machine)
{
    if (last_ms == 0UL) {
        return quick_machine ? 0UL : TG_GUI_AV_PREFETCH_GAP_SECONDS;
    }
    return last_ms <= TG_GUI_AV_QUICK_MS ? 0UL
                                         : TG_GUI_AV_PREFETCH_GAP_SECONDS;
}

void tg_gui_send_failure_line(int rc, const char *refusal, char *out,
                              unsigned long size)
{
    static const struct {
        const char *code;
        long msg; /* the words' catalog id */
        const char *words;
    } known[] = {
        { "CHAT_WRITE_FORBIDDEN", MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA, MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA_STR },
        { "USER_BANNED_IN_CHANNEL", MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA, MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA_STR },
        { "CHAT_RESTRICTED", MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA, MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA_STR },
        { "CHAT_SEND_PLAIN_FORBIDDEN", MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA, MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA_STR },
        { "CHAT_GUEST_SEND_FORBIDDEN", MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA, MSG_G_REFUSE_YOU_CANNOT_WRITE_IN_THIS_CHA_STR },
        { "CHAT_ADMIN_REQUIRED", MSG_G_REFUSE_ONLY_THE_ADMINS_CAN_WRITE_HE, MSG_G_REFUSE_ONLY_THE_ADMINS_CAN_WRITE_HE_STR },
        { "CHANNEL_PRIVATE", MSG_G_REFUSE_YOU_ARE_NOT_IN_THIS_CHAT_ANY, MSG_G_REFUSE_YOU_ARE_NOT_IN_THIS_CHAT_ANY_STR },
        { "PRIVACY_PREMIUM_REQUIRED", MSG_G_REFUSE_ONLY_THEIR_CONTACTS_CAN_WRIT, MSG_G_REFUSE_ONLY_THEIR_CONTACTS_CAN_WRIT_STR },
        { "USER_IS_BLOCKED", MSG_G_REFUSE_THIS_PERSON_HAS_BLOCKED_YOU, MSG_G_REFUSE_THIS_PERSON_HAS_BLOCKED_YOU_STR },
        { "YOU_BLOCKED_USER", MSG_G_REFUSE_YOU_HAVE_BLOCKED_THIS_PERSON, MSG_G_REFUSE_YOU_HAVE_BLOCKED_THIS_PERSON_STR },
        { "PEER_FLOOD", MSG_G_REFUSE_TELEGRAM_LIMITS_YOUR_NEW_CHA, MSG_G_REFUSE_TELEGRAM_LIMITS_YOUR_NEW_CHA_STR },
        { "INPUT_USER_DEACTIVATED", MSG_G_REFUSE_THIS_ACCOUNT_WAS_DELETED, MSG_G_REFUSE_THIS_ACCOUNT_WAS_DELETED_STR },
        { "USER_DEACTIVATED", MSG_G_REFUSE_THIS_ACCOUNT_WAS_DELETED, MSG_G_REFUSE_THIS_ACCOUNT_WAS_DELETED_STR },
        { "MESSAGE_TOO_LONG", MSG_G_REFUSE_THE_MESSAGE_IS_TOO_LONG, MSG_G_REFUSE_THE_MESSAGE_IS_TOO_LONG_STR },
        { "MESSAGE_EMPTY", MSG_G_REFUSE_THE_MESSAGE_IS_EMPTY, MSG_G_REFUSE_THE_MESSAGE_IS_EMPTY_STR },
        { "ENTITY_BOUNDS_INVALID", MSG_G_REFUSE_TELEGRAM_REFUSED_THE_FORMATT, MSG_G_REFUSE_TELEGRAM_REFUSED_THE_FORMATT_STR },
        { "ENTITIES_TOO_LONG", MSG_G_REFUSE_TELEGRAM_REFUSED_THE_FORMATT, MSG_G_REFUSE_TELEGRAM_REFUSED_THE_FORMATT_STR },
        { "TOPIC_NOT_CHOSEN", MSG_G_REFUSE_CHOOSE_A_TOPIC_IN_THE_LIST_F, MSG_G_REFUSE_CHOOSE_A_TOPIC_IN_THE_LIST_F_STR },
        { "TOPIC_CLOSED", MSG_G_REFUSE_THIS_TOPIC_IS_CLOSED, MSG_G_REFUSE_THIS_TOPIC_IS_CLOSED_STR },
        { "TOPIC_DELETED", MSG_G_REFUSE_THIS_TOPIC_WAS_DELETED, MSG_G_REFUSE_THIS_TOPIC_WAS_DELETED_STR },
    };
    char line[80];
    unsigned long k;

    if (out == 0 || size == 0UL) {
        return;
    }
    if (rc == 3) {
        /* it may have gone: sending it again could make two */
        tg_gui_copy(line, sizeof(line), TG_STR(MSG_G_NOT_CONFIRMED_CHECK_THE_CHAT));
    } else if (refusal == 0 || refusal[0] == '\0') {
        tg_gui_copy(line, sizeof(line), TG_STR(MSG_G_NOT_SENT_NO_ANSWER_FROM));
    } else if (strncmp(refusal, "SLOWMODE_WAIT_", 14U) == 0 ||
               strncmp(refusal, "FLOOD_WAIT_", 11U) == 0) {
        int slow = refusal[0] == 'S';
        unsigned long secs = strtoul(refusal + (slow ? 14 : 11), 0, 10);

        tg_locale_format(line, sizeof(line),
                         slow ? TG_STR(MSG_G_NOT_SENT_SLOW_MODE)
                              : TG_STR(MSG_G_NOT_SENT_FLOOD),
                         secs);
    } else {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_G_NOT_SENT_36S), refusal);
        for (k = 0UL; k < sizeof(known) / sizeof(known[0]); ++k) {
            if (strcmp(refusal, known[k].code) == 0) {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_G_NOT_SENT_S),
                                 tg_str(known[k].msg, known[k].words));
            }
        }
    }
    tg_gui_copy(out, size, line);
}

void tg_gui_context_sender_label(tg_gui_state *state)
{
    const tg_gui_chat *row;
    const tg_gui_message *m;
    char who[28];

    if (state == 0) {
        return;
    }
    state->ctx_sender[0] = '\0';
    row = tg_gui_open_chat_row(state);
    if (row == 0 || !row->is_group || state->ctx_msg < 0 ||
        state->ctx_msg >= state->message_count) {
        return;
    }
    m = &state->messages[state->ctx_msg];
    if (m->id == 0UL || m->is_own || m->is_system || !m->from_user ||
        (m->from_id_hi == 0UL && m->from_id_lo == 0UL) ||
        m->sender[0] == '\0') {
        return;
    }
    /* The name as a requester's button takes it: cut to fit, no emoji. */
    tg_gui_requester_name(who, sizeof(who), m->sender);
    tg_locale_format(state->ctx_sender, sizeof(state->ctx_sender),
                     TG_STR(MSG_G_MESSAGE_NAME), who);
}

void tg_gui_attach_menu_open(tg_gui_state *state, int x, int y, int lh)
{
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];
    int n;

    if (state == 0) {
        return;
    }
    state->ctx_attach = 1;
    state->ctx_react = 0;
    state->ctx_poll = 0;
    state->ctx_chat = 0;
    state->ctx_sender[0] = '\0';
    state->ctx_msg = -1;
    state->ctx_msg_id = 0UL;
    state->ctx_hover = -1;
    state->ctx_w = 0;
    n = tg_gui_context_items(state, labels, ids);
    /* Its lower edge two pixels over the click: the menu grows upwards,
       clear of the input line and of the pointer. */
    state->ctx_x = x;
    state->ctx_open_y = y;
    state->ctx_y = y - (n * (lh + 4) + 4) - 2;
    if (state->ctx_y < 0) {
        state->ctx_y = 0;
    }
    state->ctx_visible = 1;
}

void tg_gui_scheduled_menu_open(tg_gui_state *state, int lh)
{
    int n;

    if (state == 0 || state->poll_item_count <= 0) {
        return;
    }
    n = state->poll_item_count < TG_GUI_POLL_ITEMS_MAX
            ? state->poll_item_count : TG_GUI_POLL_ITEMS_MAX;
    state->ctx_attach = 1;
    state->ctx_react = 0;
    state->ctx_poll = 3;
    state->ctx_chat = 0;
    state->ctx_sender[0] = '\0';
    state->ctx_msg = -1;
    state->ctx_msg_id = 0UL;
    state->ctx_hover = -1;
    state->ctx_w = 0;
    /* above the paperclip, as its menu was */
    state->ctx_y = state->ctx_open_y - (n * (lh + 4) + 4) - 2;
    if (state->ctx_y < 0) {
        state->ctx_y = 0;
    }
    state->ctx_visible = 1;
}

void tg_gui_media_menu_open(tg_gui_state *state, int lh, int kind)
{
    tg_gui_scheduled_menu_open(state, lh);
    if (state != 0 && state->ctx_visible) {
        state->ctx_poll = kind;
    }
}

void tg_gui_folder_menu_open(tg_gui_state *state, int lh)
{
    int nav_lh;

    if (state == 0 || state->poll_item_count <= 0) {
        return;
    }
    nav_lh = tg_gui_navigation_line_height(state, lh);
    state->ctx_attach = 0;
    state->ctx_react = 0;
    state->ctx_poll = 4;
    state->ctx_chat = 0;
    state->ctx_sender[0] = '\0';
    state->ctx_msg = -1;
    state->ctx_msg_id = 0UL;
    state->ctx_hover = -1;
    state->ctx_w = 0;
    /* under the band, at its left edge */
    state->ctx_x = 10;
    state->ctx_y = nav_lh + 10 + tg_gui_folder_band_h(state, nav_lh);
    state->ctx_open_y = state->ctx_y;
    state->ctx_visible = 1;
}

int tg_gui_may_start_iconified(int mode, int session_open)
{
    return mode == TG_GUI_MODE_CHAT && session_open != 0;
}

void tg_gui_wrap_text(char *dest, unsigned long size, const char *src,
                      int width)
{
    unsigned long o = 0UL;
    unsigned long line_start = 0UL; /* in dest */
    unsigned long last_space = 0UL; /* in dest, 0 = none on this line */

    if (dest == 0 || size == 0UL) {
        return;
    }
    if (width < 8) {
        width = 8;
    }
    while (src != 0 && *src != '\0' && o + 2UL < size) {
        char ch = *src++;

        if (ch == '\n') {
            dest[o++] = ch;
            line_start = o;
            last_space = 0UL;
            continue;
        }
        if (o - line_start >= (unsigned long)width) {
            if (last_space > line_start) {
                /* back to the last space of the line: it becomes the
                   break, and what followed it starts the next line */
                dest[last_space] = '\n';
                line_start = last_space + 1UL;
            } else {
                dest[o++] = '\n';
                line_start = o;
            }
            last_space = 0UL;
            if (ch == ' ' && o == line_start) {
                continue; /* no line starts with the space it broke at */
            }
        }
        if (ch == ' ') {
            last_space = o;
        }
        dest[o++] = ch;
    }
    dest[o] = '\0';
}

/* `text` starts with `word`, whatever the case of its letters. */
static int tg_gui_starts_nocase(const char *text, const char *word)
{
    while (*word != '\0') {
        char a = *text++;
        char b = *word++;

        if (a >= 'A' && a <= 'Z') {
            a = (char)(a - 'A' + 'a');
        }
        if (a != b) {
            return 0;
        }
    }
    return 1;
}

/* The value of `key` in a link's query ("a=1&b=2"), up to '&' or '#'.
   1 = found and not empty, and it fitted. */
static int tg_gui_link_query(const char *query, const char *key, char *out,
                             unsigned long size)
{
    unsigned long klen = (unsigned long)strlen(key);
    const char *p = query;
    unsigned long n = 0UL;

    out[0] = '\0';
    while (*p != '\0' && *p != '#') {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            p += klen + 1UL;
            while (*p != '\0' && *p != '&' && *p != '#') {
                if (n + 1UL >= size) {
                    out[0] = '\0';
                    return 0;
                }
                out[n++] = *p++;
            }
            out[n] = '\0';
            return n > 0UL;
        }
        while (*p != '\0' && *p != '&' && *p != '#') {
            ++p;
        }
        if (*p == '&') {
            ++p;
        }
    }
    return 0;
}

int tg_gui_link_app_only(const char *url)
{
    return url != 0 && tg_gui_starts_nocase(url, "tg:");
}

int tg_gui_tme_link(const char *url, char *name, unsigned long name_size,
                    unsigned long *message_id)
{
    /* first words of a t.me path that are not a chat's name */
    static const char *const other[] = {
        "joinchat", "addstickers", "addemoji", "share", "proxy", "socks",
        "login", "setlanguage", "addtheme", "confirmphone", "invoice",
        "giftcode", "boost", "addlist", "contact", "nft", "stars"
    };
    const char *p = url;
    unsigned long n = 0UL;
    unsigned long id = 0UL;
    unsigned int k;
    int digits = 0;

    if (url == 0 || name == 0 || name_size < 6UL || message_id == 0) {
        return 0;
    }
    name[0] = '\0';
    *message_id = 0UL;
    /* tg://resolve?domain=name&post=12, the form Telegram's own apps use
       (a bot's link button gives it): read as t.me/name/12 */
    if (tg_gui_starts_nocase(p, "tg://resolve?") ||
        tg_gui_starts_nocase(p, "tg:resolve?")) {
        char dom[40];
        char post[12];
        char again[64];

        p = strchr(p, '?') + 1;
        if (!tg_gui_link_query(p, "domain", dom, sizeof(dom))) {
            return 0;
        }
        strcpy(again, "t.me/");
        strcat(again, dom);
        if (tg_gui_link_query(p, "post", post, sizeof(post))) {
            strcat(again, "/");
            strcat(again, post);
        }
        return tg_gui_tme_link(again, name, name_size, message_id);
    }
    if (tg_gui_starts_nocase(p, "https://")) {
        p += 8;
    } else if (tg_gui_starts_nocase(p, "http://")) {
        p += 7;
    }
    if (tg_gui_starts_nocase(p, "www.")) {
        p += 4;
    }
    if (tg_gui_starts_nocase(p, "t.me/")) {
        p += 5;
    } else if (tg_gui_starts_nocase(p, "telegram.me/")) {
        p += 12;
    } else {
        return 0;
    }
    if (p[0] == 's' && p[1] == '/') {
        p += 2; /* t.me/s/name: the same channel, as a web page */
    }
    /* a public name: a letter, then letters, digits and '_', 4 to 32 */
    if (!((p[0] >= 'a' && p[0] <= 'z') || (p[0] >= 'A' && p[0] <= 'Z'))) {
        return 0;
    }
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
           (*p >= '0' && *p <= '9') || *p == '_') {
        if (n + 1UL >= name_size || n >= 32UL) {
            name[0] = '\0';
            return 0;
        }
        name[n++] = *p++;
    }
    name[n] = '\0';
    if (n < 4UL) {
        name[0] = '\0';
        return 0;
    }
    for (k = 0U; k < sizeof(other) / sizeof(other[0]); ++k) {
        if (strlen(other[k]) == n && tg_gui_starts_nocase(name, other[k])) {
            name[0] = '\0';
            return 0;
        }
    }
    if (*p == '/') {
        ++p;
        while (*p >= '0' && *p <= '9' && digits < 10) {
            id = id * 10UL + (unsigned long)(*p - '0');
            ++digits;
            ++p;
        }
        if (*p == '/') {
            /* name/thread/message: the message is the last number */
            unsigned long last = 0UL;
            int more = 0;

            ++p;
            while (*p >= '0' && *p <= '9' && more < 10) {
                last = last * 10UL + (unsigned long)(*p - '0');
                ++more;
                ++p;
            }
            if (digits == 0 || more == 0) {
                name[0] = '\0';
                return 0;
            }
            id = last;
        }
    }
    /* what may follow: the end, a query, an anchor; anything else is a
       link of another kind (a bot's web app, a path this client does
       not know) */
    if (*p != '\0' && *p != '?' && *p != '#') {
        name[0] = '\0';
        return 0;
    }
    if (id > 0x7fffffffUL) {
        id = 0UL;
    }
    *message_id = id;
    return 1;
}

int tg_gui_parse_date(const char *text, int *year, int *month, int *day)
{
    static const int month_days[12] = { 31, 28, 31, 30, 31, 30,
                                        31, 31, 30, 31, 30, 31 };
    const char *p = text;
    long part[3];
    int digits[3];
    char sep = '\0';
    int last;
    int y;
    int m;
    int d;
    int n;

    if (text == 0 || year == 0 || month == 0 || day == 0) {
        return 0;
    }
    while (*p == ' ') {
        ++p;
    }
    for (n = 0; n < 3; ++n) {
        part[n] = 0L;
        digits[n] = 0;
        while (*p >= '0' && *p <= '9' && digits[n] < 4) {
            part[n] = part[n] * 10L + (long)(*p - '0');
            ++digits[n];
            ++p;
        }
        if (digits[n] == 0) {
            return 0;
        }
        if (n < 2) {
            /* the same mark both times: 12/11.2026 is no date */
            if ((*p != '/' && *p != '.' && *p != '-') ||
                (sep != '\0' && *p != sep)) {
                return 0;
            }
            sep = *p++;
        }
    }
    while (*p == ' ') {
        ++p;
    }
    if (*p != '\0') {
        return 0; /* a fifth digit, or words after it */
    }
    if (digits[0] == 4) {
        if (digits[1] > 2 || digits[2] > 2) {
            return 0;
        }
        y = (int)part[0];
        m = (int)part[1];
        d = (int)part[2];
    } else {
        if (digits[0] > 2 || digits[1] > 2 ||
            (digits[2] != 2 && digits[2] != 4)) {
            return 0;
        }
        d = (int)part[0];
        m = (int)part[1];
        y = (int)part[2] + (digits[2] == 2 ? 2000 : 0);
    }
    /* Telegram opened in 2013 */
    if (y < 2013 || y > 2099 || m < 1 || m > 12 || d < 1) {
        return 0;
    }
    last = month_days[m - 1];
    if (m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) {
        last = 29;
    }
    if (d > last) {
        return 0;
    }
    *year = y;
    *month = m;
    *day = d;
    return 1;
}

int tg_gui_context_items(const tg_gui_state *state, const char **labels,
                         int *ids)
{
    int n = 0;

    if ((state->ctx_attach &&
         (state->ctx_poll == 3 || state->ctx_poll == 5 ||
          state->ctx_poll == 6)) ||
        state->ctx_poll == 4) {
        /* Scheduled...: the chat's waiting messages, soonest first; the
           account's stickers or GIFs; or the chat folders, from the
           folder band */
        while (n < state->poll_item_count && n < TG_GUI_POLL_ITEMS_MAX) {
            labels[n] = state->poll_items[n];
            ids[n] = TG_GUI_CTX_POLL_FIRST + n;
            ++n;
        }
        return n;
    }
    if (state->ctx_attach) {
        /* The paperclip's menu. A poll only where Telegram takes one. */
        const tg_gui_chat *row = tg_gui_open_chat_row(state);

        labels[n] = TG_STR(MSG_G_PHOTO);
        ids[n++] = TG_GUI_CTX_SENDPHOTO;
        labels[n] = TG_STR(MSG_G_FILE);
        ids[n++] = TG_GUI_CTX_SENDFILE;
        if (row != 0 &&
            (row->is_group || row->index == TG_GUI_SAVED_PEER_INDEX)) {
            labels[n] = TG_STR(MSG_G_POLL);
            ids[n++] = TG_GUI_CTX_POLL_NEW;
        }
        /* what Telegram itself keeps for the account, and a place */
        labels[n] = TG_STR(MSG_G_STICKER);
        ids[n++] = TG_GUI_CTX_STICKER;
        labels[n] = TG_STR(MSG_G_GIF);
        ids[n++] = TG_GUI_CTX_GIF;
        labels[n] = TG_STR(MSG_G_LOCATION);
        ids[n++] = TG_GUI_CTX_LOCATION;
        /* a throw Telegram makes, and a person's number */
        labels[n] = TG_STR(MSG_G_DICE);
        ids[n++] = TG_GUI_CTX_DICE;
        labels[n] = TG_STR(MSG_G_CONTACT);
        ids[n++] = TG_GUI_CTX_SEND_CONTACT;
        /* the composer's text at a time, and what waits for its time */
        labels[n] = TG_STR(MSG_G_SEND_LATER);
        ids[n++] = TG_GUI_CTX_SEND_LATER;
        labels[n] = TG_STR(MSG_G_SCHEDULED);
        ids[n++] = TG_GUI_CTX_SCHEDULED;
        return n;
    }
    if (state->ctx_topic != 0UL && state->ctx_chat == 0 &&
        state->ctx_msg < 0) {
        /* A forum topic's row: its name and whether it takes messages
           (Telegram says whether this account may change them). */
        labels[n] = TG_STR(MSG_G_RENAME_TOPIC);
        ids[n++] = TG_GUI_CTX_TOPIC_RENAME;
        labels[n] = state->ctx_topic_closed ? TG_STR(MSG_G_REOPEN_TOPIC) : TG_STR(MSG_G_CLOSE_TOPIC);
        ids[n++] = TG_GUI_CTX_TOPIC_CLOSE;
        return n;
    }
    if (state->ctx_chat > 0 && state->ctx_chat <= state->chat_count &&
        state->chats[state->ctx_chat - 1].contact_row) {
        /* A row of the address book: the person, not a chat of the list;
           while members are being added, first "Add to <group>". */
        if (state->add_to_on && state->search_active) {
            labels[n] = state->add_to_label;
            ids[n++] = TG_GUI_CTX_CONTACT_ADD;
        }
        labels[n] = TG_STR(MSG_G_OPEN_CHAT);
        ids[n++] = TG_GUI_CTX_CONTACT_OPEN;
        labels[n] = TG_STR(MSG_G_CONTACT);
        ids[n++] = TG_GUI_CTX_CHAT_CONTACT;
        labels[n] = TG_STR(MSG_G_BLOCK);
        ids[n++] = TG_GUI_CTX_CHAT_BLOCK;
        tg_gui_member_items(state->chats[state->ctx_chat - 1].member_can,
                            labels, ids, &n);
        /* the group is in a community this account runs: out of all of
           its chats, or back */
        if (state->ctx_community_ban > 0) {
            labels[n] = state->ctx_community_ban == 2
                            ? TG_STR(MSG_G_LET_BACK_INTO_COMMUNITY)
                            : TG_STR(MSG_G_BAN_FROM_COMMUNITY);
            ids[n++] = TG_GUI_CTX_COMMUNITY_BAN;
        }
        return n;
    }
    if (state->ctx_chat > 0 && state->ctx_chat <= state->chat_count &&
        TG_GUI_IS_COMMUNITY_ROW(state->chats[state->ctx_chat - 1].index)) {
        /* 1.0 step 5: a community gathered in one row: its chats apart */
        labels[n] = TG_STR(MSG_G_SHOW_CHATS_APART);
        ids[n++] = TG_GUI_CTX_COMMUNITY_APART;
        return n;
    }
    if (state->ctx_chat > 0 && state->ctx_chat <= state->chat_count &&
        TG_GUI_IS_COMMUNITY_PEER_ROW(
            state->chats[state->ctx_chat - 1].index)) {
        /* a community's chat the list does not hold */
        labels[n] = TG_STR(MSG_G_JOIN);
        ids[n++] = TG_GUI_CTX_COMMUNITY_JOIN;
        tg_gui_community_admin_items(state, labels, ids, &n);
        labels[n] = TG_STR(MSG_G_BACK_TO_CHATS);
        ids[n++] = TG_GUI_CTX_COMMUNITY_BACK;
        return n;
    }
    if (state->ctx_chat > 0 && state->ctx_chat <= state->chat_count) {
        /* Pins belong to the main list, Saved Messages included; the
           Archive offers the way back instead. */
        if (!state->archive_view) {
            labels[n] = state->chats[state->ctx_chat - 1].pinned
                            ? TG_STR(MSG_G_UNPIN) : TG_STR(MSG_G_PIN);
            ids[n++] = TG_GUI_CTX_CHAT_PIN;
        }
        if (state->chats[state->ctx_chat - 1].index !=
            TG_GUI_SAVED_PEER_INDEX) {
            labels[n] = state->archive_view ? TG_STR(MSG_G_UNARCHIVE) : TG_STR(MSG_G_ARCHIVE);
            ids[n++] = TG_GUI_CTX_CHAT_ARCHIVE;
            labels[n] = (state->chats[state->ctx_chat - 1].unread > 0 ||
                         state->chats[state->ctx_chat - 1].unread_mark)
                            ? TG_STR(MSG_G_MARK_AS_READ) : TG_STR(MSG_G_MARK_AS_UNREAD);
            ids[n++] = TG_GUI_CTX_CHAT_READ;
        }
        labels[n] = TG_STR(MSG_RQ_REMOVE_CHAT);
        ids[n++] = TG_GUI_CTX_CHAT_REMOVE;
        /* Muted on Telegram, or only on this machine (a mute from before
           it was sent there, or one Telegram did not get). */
        /* "Mute..." asks for how long; Saved Messages is muted here only,
           and for good. */
        labels[n] = (state->ctx_muted ||
                     state->ctx_notify_choice == TG_GUI_NOTIFY_MUTE)
                        ? TG_STR(MSG_G_UNMUTE)
                        : (state->chats[state->ctx_chat - 1].index !=
                                   TG_GUI_SAVED_PEER_INDEX
                               ? TG_STR(MSG_G_MUTE) : TG_STR(MSG_RQ_MUTE));
        ids[n++] = TG_GUI_CTX_CHAT_MUTE;
        if (state->chats[state->ctx_chat - 1].is_group) {
            labels[n] = state->ctx_notify_choice == TG_GUI_NOTIFY_RING ?
                        TG_STR(MSG_G_DISABLE_RING) : TG_STR(MSG_G_ENABLE_RING);
            ids[n++] = TG_GUI_CTX_CHAT_RING;
        }
        labels[n] = TG_STR(MSG_G_SOUND);
        ids[n++] = TG_GUI_CTX_CHAT_SOUND;
        labels[n] = TG_STR(MSG_G_DEFAULT_SOUND);
        ids[n++] = TG_GUI_CTX_CHAT_DEFAULT_SOUND;
        if (state->ctx_hidden_count != 0UL) {
            labels[n] = TG_STR(MSG_G_SHOW_HIDDEN_MESSAGES);
            ids[n++] = TG_GUI_CTX_CHAT_SHOW_HIDDEN;
        }
        /* who is in a group or channel; whom a person shares groups with */
        if (state->chats[state->ctx_chat - 1].is_group) {
            labels[n] = TG_STR(MSG_G_MEMBERS);
            ids[n++] = TG_GUI_CTX_CHAT_MEMBERS;
        }
        if (state->chats[state->ctx_chat - 1].is_group &&
            state->ctx_can_edit != 0) {
            labels[n] = state->ctx_can_edit == 2 ? TG_STR(MSG_G_EDIT_CHANNEL)
                                                 : TG_STR(MSG_G_EDIT_GROUP);
            ids[n++] = TG_GUI_CTX_CHAT_EDIT;
        }
        if (state->chats[state->ctx_chat - 1].is_group &&
            state->ctx_can_log) {
            labels[n] = TG_STR(MSG_G_RECENT_ACTIONS);
            ids[n++] = TG_GUI_CTX_CHAT_ADMIN_LOG;
        }
        if (state->chats[state->ctx_chat - 1].is_group &&
            (state->ctx_can_log || state->ctx_can_edit)) {
            labels[n] = TG_STR(MSG_G_ADD_MEMBERS);
            ids[n++] = TG_GUI_CTX_CHAT_ADD_MEMBERS;
        }
        /* A person can be put in the contacts, renamed there or taken
           out (Telegram is asked which when it is chosen), and blocked on
           Telegram, or let back in. */
        if (state->ctx_can_block &&
            !state->chats[state->ctx_chat - 1].is_group &&
            state->chats[state->ctx_chat - 1].index !=
                TG_GUI_SAVED_PEER_INDEX) {
            labels[n] = TG_STR(MSG_G_CONTACT);
            ids[n++] = TG_GUI_CTX_CHAT_CONTACT;
        }
        if (state->ctx_can_block &&
            !state->chats[state->ctx_chat - 1].is_group &&
            state->chats[state->ctx_chat - 1].index !=
                TG_GUI_SAVED_PEER_INDEX) {
            labels[n] = state->ctx_blocked ? TG_STR(MSG_G_UNBLOCK)
                                           : TG_STR(MSG_G_BLOCK);
            ids[n++] = TG_GUI_CTX_CHAT_BLOCK;
        }
        if (state->ctx_can_block &&
            !state->chats[state->ctx_chat - 1].is_group &&
            state->chats[state->ctx_chat - 1].index !=
                TG_GUI_SAVED_PEER_INDEX) {
            labels[n] = TG_STR(MSG_G_GROUPS_IN_COMMON);
            ids[n++] = TG_GUI_CTX_CHAT_COMMON;
        }
        /* Gone from Telegram, not just from this list: last of the chat's
           own items, and asked again before it happens. */
        if (state->chats[state->ctx_chat - 1].index !=
            TG_GUI_SAVED_PEER_INDEX) {
            labels[n] = state->chats[state->ctx_chat - 1].is_group
                            ? TG_STR(MSG_G_LEAVE) : TG_STR(MSG_G_DELETE_CHAT);
            ids[n++] = TG_GUI_CTX_CHAT_LEAVE;
        }
        /* A row's menu holds what concerns that chat. The list's own
           commands (Archived chats, Reload chat list) are in the Chats
           menu, with their shortcuts; the way out of the Archive is the
           one kept here too, where the pointer already is. */
        /* a chat of a community whose chats the list shows apart: the
           community back in one row */
        if (state->ctx_community > 0) {
            labels[n] = state->ctx_community_label;
            ids[n++] = TG_GUI_CTX_COMMUNITY_GATHER;
        }
        /* a chat this account runs, in no community: into one it runs */
        if (state->ctx_community_add > 0) {
            labels[n] = state->ctx_community_label;
            ids[n++] = TG_GUI_CTX_COMMUNITY_ADD;
        }
        if (state->ctx_community_create) {
            labels[n] = TG_STR(MSG_G_MAKE_COMMUNITY);
            ids[n++] = TG_GUI_CTX_COMMUNITY_CREATE;
        }
        tg_gui_community_admin_items(state, labels, ids, &n);
        if (state->archive_view) {
            labels[n] = TG_STR(MSG_G_BACK_TO_CHATS);
            ids[n++] = TG_GUI_CTX_LIST_ARCHIVE;
        } else if (state->community_view) {
            labels[n] = TG_STR(MSG_G_BACK_TO_CHATS);
            ids[n++] = TG_GUI_CTX_COMMUNITY_BACK;
        }
        return n;
    }
    /* A bot's buttons, one a line: they take the menu's place the way a
       poll's answers do, and the same room holds their labels. */
    if (state->ctx_poll == 2 && state->ctx_msg >= 0 &&
        state->ctx_msg < state->message_count &&
        state->messages[state->ctx_msg].id != 0UL &&
        state->poll_item_count > 0) {
        while (n < state->poll_item_count && n < TG_GUI_POLL_ITEMS_MAX) {
            labels[n] = state->poll_items[n];
            ids[n] = TG_GUI_CTX_POLL_FIRST + n;
            ++n;
        }
        return n;
    }
    /* A poll's answers, one a line; with several allowed, each carries
       its mark and a last line sends the vote. */
    if (state->ctx_poll && state->ctx_msg >= 0 &&
        state->ctx_msg < state->message_count &&
        state->messages[state->ctx_msg].id != 0UL &&
        (state->messages[state->ctx_msg].poll_id_hi != 0UL ||
         state->messages[state->ctx_msg].poll_id_lo != 0UL) &&
        state->poll_item_count > 0) {
        while (n < state->poll_item_count && n < TG_GUI_POLL_ITEMS_MAX) {
            labels[n] = state->poll_items[n];
            ids[n] = TG_GUI_CTX_POLL_FIRST + n;
            ++n;
        }
        if (state->poll_multiple) {
            labels[n] = TG_STR(MSG_G_SEND_VOTE);
            ids[n++] = TG_GUI_CTX_POLL_SEND;
        }
        return n;
    }
    if (state->ctx_react && state->ctx_msg >= 0 &&
        state->ctx_msg < state->message_count &&
        state->messages[state->ctx_msg].id != 0UL &&
        !state->messages[state->ctx_msg].is_system) {
        int count = tg_gui_react_choice_count(state);

        while (n < count) {
            if (tg_gui_react_choice(state, n) == 0UL) {
                labels[n] = TG_STR(MSG_G_MORE);
                ids[n] = TG_GUI_CTX_REACT_MORE;
            } else {
                labels[n] = state->react_choice_count > 0 ||
                                    n >= TG_REACTION_DEFAULTS
                                ? "" : tg_reaction_name(n);
                ids[n] = TG_GUI_CTX_REACTION_FIRST + n;
            }
            ++n;
        }
        return n;
    }
    /* React... leads, as the official clients put the reactions first. */
    if (state->ctx_msg >= 0 && state->ctx_msg < state->message_count &&
        state->messages[state->ctx_msg].id != 0UL &&
        !state->messages[state->ctx_msg].is_system) {
        labels[n] = TG_STR(MSG_G_REACT);
        ids[n++] = TG_GUI_CTX_REACT;
        /* A poll: the vote, or taking it back, right under. */
        if (state->messages[state->ctx_msg].poll_id_hi != 0UL ||
            state->messages[state->ctx_msg].poll_id_lo != 0UL) {
            if (state->ctx_poll_open) {
                labels[n] = TG_STR(MSG_G_VOTE);
                ids[n++] = TG_GUI_CTX_POLL;
            } else if (state->ctx_poll_voted) {
                labels[n] = TG_STR(MSG_G_TAKE_BACK_VOTE);
                ids[n++] = TG_GUI_CTX_POLL_RETRACT;
            }
            if (state->ctx_poll_names) {
                labels[n] = TG_STR(MSG_G_WHO_VOTED);
                ids[n++] = TG_GUI_CTX_POLL_VOTERS;
            }
            /* Who made the poll may stop it while it is open. In Saved
               Messages every message is the user's own. */
            if (state->ctx_poll_live &&
                (state->messages[state->ctx_msg].is_own ||
                 tg_gui_open_chat_is_self(state))) {
                labels[n] = TG_STR(MSG_RQ_STOP_POLL);
                ids[n++] = TG_GUI_CTX_POLL_STOP;
            }
        }
        /* A bot's buttons, listed under the text: pressed from here. */
        if (state->messages[state->ctx_msg].buttons > 0U) {
            labels[n] = TG_STR(MSG_G_BUTTONS);
            ids[n++] = TG_GUI_CTX_KEYS;
        }
        /* A channel's post that takes comments: they open from here. */
        if (state->messages[state->ctx_msg].has_comments) {
            labels[n] = TG_STR(MSG_G_COMMENTS);
            ids[n++] = TG_GUI_CTX_COMMENTS;
        }
        /* Reactions Telegram puts names to (a group's, a person's): who
           left them, from here. A channel's are counts alone. */
        if (state->messages[state->ctx_msg].reactions.count > 0U &&
            ((state->messages[state->ctx_msg].reactions.min &
              TG_REACTIONS_NAMED) != 0U ||
             (tg_gui_open_chat_row(state) != 0 &&
              !tg_gui_open_chat_row(state)->is_group))) {
            labels[n] = TG_STR(MSG_G_WHO_REACTED);
            ids[n++] = TG_GUI_CTX_WHO_REACTED;
        }
    }
    labels[n] = TG_STR(MSG_G_REPLY);
    ids[n] = TG_GUI_CTX_REPLY;
    ++n;
    if (state->ctx_sender[0] != '\0') {
        /* A group message of someone else: a private chat with them. */
        labels[n] = state->ctx_sender;
        ids[n++] = TG_GUI_CTX_MSG_SENDER;
    }
    if (state->ctx_msg >= 0 && state->ctx_msg < state->message_count &&
        state->messages[state->ctx_msg].id != 0UL) {
        const tg_gui_message *m = &state->messages[state->ctx_msg];

        /* Saved Messages: the server clears the out flag there (nothing in
           the self chat is "outgoing"), yet every message is the user's own
           -- so the self chat offers Edit/Delete on all of them. */
        if (m->is_own || tg_gui_open_chat_is_self(state)) {
            /* a poll and a sticker have no words to change */
            if (m->poll_id_hi == 0UL && m->poll_id_lo == 0UL &&
                m->resend_kind != 1) {
                labels[n] = TG_STR(MSG_MENU_EDIT);
                ids[n] = TG_GUI_CTX_EDIT;
                ++n;
            }
            labels[n] = TG_STR(MSG_G_DELETE);
            ids[n] = TG_GUI_CTX_DELETE;
            ++n;
            if (m->is_own && !m->is_system &&
                tg_gui_open_chat_row(state) != 0 &&
                tg_gui_open_chat_row(state)->is_group) {
                /* One's own message in a group: Telegram tells who read
                   it, in a small group and for a week. */
                labels[n] = TG_STR(MSG_G_WHO_READ);
                ids[n] = TG_GUI_CTX_WHO_READ;
                ++n;
            }
        } else if (!m->is_system && tg_gui_open_chat_row(state) != 0 &&
                   tg_gui_open_chat_row(state)->is_group) {
            /* Telegram lets nobody delete someone else's message for
               themselves in a supergroup: the client hides it instead. */
            labels[n] = TG_STR(MSG_G_HIDE_MESSAGE);
            ids[n] = TG_GUI_CTX_HIDE;
            ++n;
        } else if (!m->is_system && tg_gui_open_chat_row(state) != 0) {
            /* A chat with one person: either side may delete any message
               of it, for itself or for both. */
            labels[n] = TG_STR(MSG_G_DELETE);
            ids[n] = TG_GUI_CTX_DELETE;
            ++n;
        }
        if (m->resend_kind == 1 || m->resend_kind == 2) {
            /* A sticker or a GIF someone sent: the same one goes from
               here too, as one's own. */
            labels[n] = m->resend_kind == 1 ? TG_STR(MSG_G_SEND_THIS_STICKER)
                                            : TG_STR(MSG_G_SEND_THIS_GIF);
            ids[n] = TG_GUI_CTX_RESEND;
            ++n;
        }
        if (m->has_document && m->playable) {
            /* A video or a sound plays: downloaded first when it is not
               here yet, then handed to the player of the settings, or to
               the Workbench. It takes Open's place once the file is here. */
            labels[n] = m->id != 0UL && m->id == state->voice_playing_id
                            ? TG_STR(MSG_G_STOP)
                            : TG_STR(MSG_G_PLAY);
            ids[n] = TG_GUI_CTX_FILE_PLAY;
            ++n;
        }
        if (m->has_document && state->ctx_file_saved) {
            /* Already saved from here and still on disk: what one does
               with a file one has. */
            if (!m->playable) {
                labels[n] = TG_STR(MSG_G_OPEN);
                ids[n] = TG_GUI_CTX_FILE_OPEN;
                ++n;
            }
            labels[n] = TG_STR(MSG_G_SHOW_IN_DRAWER);
            ids[n] = TG_GUI_CTX_FILE_SHOW;
            ++n;
        } else if (m->has_document) { /* incoming OR own: you can save either */
            labels[n] = TG_STR(MSG_G_DOWNLOAD);
            ids[n] = TG_GUI_CTX_DOWNLOAD;
            ++n;
        }
        if (m->has_photo) {
            labels[n] = TG_STR(MSG_G_SAVE_PHOTO_AS);
            ids[n] = TG_GUI_CTX_SAVE_PHOTO;
            ++n;
        }
        if (tg_gui_message_has_words(m)) {
            labels[n] = TG_STR(MSG_G_COPY_TEXT);
            ids[n] = TG_GUI_CTX_COPY;
            ++n;
        }
        if (tg_gui_message_has_words(m) && !m->is_own && !m->is_system &&
            !tg_gui_open_chat_is_self(state)) {
            /* Someone else's words: Telegram puts them in the language
               this client speaks. */
            labels[n] = TG_STR(MSG_G_TRANSLATE);
            ids[n] = TG_GUI_CTX_TRANSLATE;
            ++n;
        }
        if (!m->is_system) {
            labels[n] = TG_STR(MSG_G_SELECT);
            ids[n] = TG_GUI_CTX_SELECT;
            ++n;
            labels[n] = state->ctx_msg_pinned ? TG_STR(MSG_G_UNPIN) : TG_STR(MSG_G_PIN);
            ids[n] = TG_GUI_CTX_MSG_PIN;
            ++n;
            labels[n] = TG_STR(MSG_G_FORWARD_TO_SAVED);
            ids[n] = TG_GUI_CTX_FORWARD_SAVED;
            ++n;
            labels[n] = TG_STR(MSG_G_FORWARD_TO);
            ids[n] = TG_GUI_CTX_FORWARD_TO;
            ++n;
        }
#if defined(TG_GUI_DEVICES_APART)
        if (m->ttl != 0UL) { /* seen once: nothing of it is kept */
            int from;
            int to = 0;

            for (from = 0; from < n; ++from) {
                if (ids[from] != TG_GUI_CTX_DOWNLOAD &&
                    ids[from] != TG_GUI_CTX_FILE_SHOW &&
                    ids[from] != TG_GUI_CTX_FILE_OPEN &&
                    ids[from] != TG_GUI_CTX_SAVE_PHOTO &&
                    ids[from] != TG_GUI_CTX_FORWARD_SAVED &&
                    ids[from] != TG_GUI_CTX_FORWARD_TO) {
                    labels[to] = labels[from];
                    ids[to++] = ids[from];
                }
            }
            n = to;
        }
#endif
    }
    /* A message's menu holds what concerns that message. What is about
       the chat (Find in chat, Send file..., Send photo...) is in the
       menus and under the paperclip, and what is a preference
       ("Download drawer...", issue #11) in the settings. */
    return n;
}

static int tg_gui_fold(int c)
{
    /* lower case in the text's character set (tg_charset.h) */
    return (int)tg_charset_lower_byte((unsigned char)(c & 0xff));
}

static const struct {
    const char *word;
    int code;
    int takes; /* an argument: 1 always, 2 or none */
} tg_gui_rexx_words[] = {
    {"show", TG_GUI_REXX_SHOW, 0},
    {"hide", TG_GUI_REXX_HIDE, 0},
    {"open", TG_GUI_REXX_OPEN, 1},
    {"quit", TG_GUI_REXX_QUIT, 0},
    {"send", TG_GUI_REXX_SEND, 1},
    {"sendfile", TG_GUI_REXX_SENDFILE, 1},
    {"markread", TG_GUI_REXX_MARKREAD, 1},
    {"unread", TG_GUI_REXX_UNREAD, 2},
    {"chat", TG_GUI_REXX_CHAT, 0},
    {"chats", TG_GUI_REXX_CHATS, 0},
    {"contacts", TG_GUI_REXX_CONTACTS, 0},
    {"last", TG_GUI_REXX_LAST, 0},
    {"messages", TG_GUI_REXX_MESSAGES, 2},
    {"news", TG_GUI_REXX_NEWS, 0},
    {"status", TG_GUI_REXX_STATUS, 0},
    {"version", TG_GUI_REXX_VERSION, 0},
    {"help", TG_GUI_REXX_HELP, 0},
};
#define TG_GUI_REXX_WORDS \
    ((int)(sizeof(tg_gui_rexx_words) / sizeof(tg_gui_rexx_words[0])))

void tg_gui_rexx_help_text(char *out, unsigned long size)
{
    unsigned long n = 0UL;
    int k;

    if (out == 0 || size == 0UL) {
        return;
    }
    for (k = 0; k < TG_GUI_REXX_WORDS; ++k) {
        const char *w = tg_gui_rexx_words[k].word;

        if (n + (unsigned long)strlen(w) + 2UL > size) {
            break;
        }
        if (n != 0UL) {
            out[n++] = '\n';
        }
        for (; *w != '\0'; ++w) {
            out[n++] = (char)(*w - 'a' + 'A');
        }
    }
    out[n] = '\0';
}

int tg_gui_rexx_command(char *text, const char **arg)
{
    char *s = text;
    char *rest;
    unsigned long n;
    unsigned long len;
    int k;

    if (arg != 0) {
        *arg = "";
    }
    if (text == 0) {
        return TG_GUI_REXX_UNKNOWN;
    }
    while (*s == ' ' || *s == '\t') {
        ++s;
    }
    for (n = 0UL; s[n] != '\0' && s[n] != ' ' && s[n] != '\t'; ++n) {
    }
    rest = s + n;
    while (*rest == ' ' || *rest == '\t') {
        ++rest;
    }
    len = (unsigned long)strlen(rest);
    while (len > 0UL && (rest[len - 1UL] == ' ' || rest[len - 1UL] == '\t' ||
                         rest[len - 1UL] == '\n' || rest[len - 1UL] == '\r')) {
        rest[--len] = '\0';
    }
    for (k = 0; k < TG_GUI_REXX_WORDS; ++k) {
        unsigned long i;

        if (strlen(tg_gui_rexx_words[k].word) != n) {
            continue;
        }
        for (i = 0UL; i < n; ++i) {
            if (tg_gui_fold(s[i]) != tg_gui_rexx_words[k].word[i]) {
                break;
            }
        }
        if (i == n) {
            int code = tg_gui_rexx_words[k].code;

            if (tg_gui_rexx_words[k].takes != 2 &&
                tg_gui_rexx_words[k].takes != (rest[0] != '\0')) {
                return TG_GUI_REXX_UNKNOWN;
            }
            /* OPEN's, MARKREAD's and UNREAD's is one name: the quotes
               around it are not part of it. SEND's and MESSAGES' have more
               than a name, parted later. */
            if ((code == TG_GUI_REXX_OPEN || code == TG_GUI_REXX_MARKREAD ||
                 code == TG_GUI_REXX_UNREAD) &&
                len >= 2UL &&
                (rest[0] == '"' || rest[0] == '\'') &&
                rest[len - 1UL] == rest[0]) {
                rest[len - 1UL] = '\0';
                ++rest;
                if (rest[0] == '\0' && code == TG_GUI_REXX_UNREAD) {
                    /* a script's empty name, not the count of them all */
                    return TG_GUI_REXX_UNKNOWN;
                }
            }
            if (arg != 0) {
                *arg = rest;
            }
            return code;
        }
    }
    return TG_GUI_REXX_UNKNOWN;
}

/* The word `word`, in either case, at s: past it and its spaces, else 0. */
static char *tg_gui_rexx_word(char *s, const char *word)
{
    while (*word != '\0') {
        int c = *s >= 'a' && *s <= 'z' ? *s - 32 : *s;

        if (c != *word) {
            return 0;
        }
        ++s;
        ++word;
    }
    if (*s != '\0' && *s != ' ') {
        return 0;
    }
    while (*s == ' ') {
        ++s;
    }
    return s;
}

int tg_gui_rexx_split_file(char *rest, const char **path, int *document,
                           const char **caption)
{
    static char none[1];
    char *s = rest;
    char *end;
    char *next;

    *document = 0;
    *caption = none;
    while (*s == ' ') {
        ++s;
    }
    if (*s == '"') {
        end = strchr(s + 1, '"');
        if (end == 0) {
            return 0;
        }
        *path = ++s;
        *end++ = '\0';
    } else { /* a name with spaces ends where an option begins */
        *path = s;
        for (end = s; *end != '\0'; ++end) {
            if (*end == ' ' && (tg_gui_rexx_word(end + 1, "DOCUMENT") != 0 ||
                                tg_gui_rexx_word(end + 1, "CAPTION") != 0)) {
                break;
            }
        }
        if (*end != '\0') {
            *end++ = '\0';
        }
    }
    if (**path == '\0') {
        return 0;
    }
    for (;;) {
        while (*end == ' ') {
            ++end;
        }
        if (*end == '\0') {
            return 1;
        }
        if ((next = tg_gui_rexx_word(end, "DOCUMENT")) != 0) {
            *document = 1;
            end = next;
        } else if ((next = tg_gui_rexx_word(end, "CAPTION")) != 0) {
            *caption = next;
            return 1;
        } else {
            return 0;
        }
    }
}

int tg_gui_rexx_split_send(char *rest, const char **chat, const char **text)
{
    char *s = rest;
    char *end;

    if (rest == 0 || chat == 0 || text == 0) {
        return 0;
    }
    while (*s == ' ' || *s == '\t') {
        ++s;
    }
    if (*s == '"' || *s == '\'') {
        char quote = *s++;

        end = s;
        while (*end != '\0' && *end != quote) {
            ++end;
        }
        if (*end != quote) {
            return 0; /* the name's quote never closes */
        }
    } else {
        end = s;
        while (*end != '\0' && *end != ' ' && *end != '\t') {
            ++end;
        }
        if (*end == '\0') {
            return 0; /* a name and no text */
        }
    }
    if (end == s) {
        return 0;
    }
    *end++ = '\0';
    while (*end == ' ' || *end == '\t') {
        ++end;
    }
    if (*end == '\0') {
        return 0;
    }
    *chat = s;
    *text = end;
    return 1;
}

int tg_gui_rexx_split_messages(char *rest, const char **chat, int *many)
{
    char *s = rest;
    char *end;
    int n = 0;

    if (rest == 0 || chat == 0 || many == 0) {
        return 0;
    }
    *chat = "";
    *many = 10;
    while (*s == ' ' || *s == '\t') {
        ++s;
    }
    if (*s == '\0') {
        return 1;
    }
    for (end = s; *end >= '0' && *end <= '9'; ++end) {
    }
    if (*end != '\0') {
        /* not a number alone: the chat comes first */
        if (*s == '"' || *s == '\'') {
            char quote = *s++;

            end = s;
            while (*end != '\0' && *end != quote) {
                ++end;
            }
            if (*end != quote || end == s) {
                return 0; /* the quote never closes, or no name in it */
            }
        } else {
            for (end = s; *end != '\0' && *end != ' ' && *end != '\t';
                 ++end) {
            }
        }
        *chat = s;
        s = end;
        if (*s != '\0') {
            *s++ = '\0';
        }
        while (*s == ' ' || *s == '\t') {
            ++s;
        }
        if (*s == '\0') {
            return 1;
        }
    }
    for (; *s >= '0' && *s <= '9'; ++s) {
        if (n < 1000) {
            n = n * 10 + (*s - '0');
        }
    }
    *many = n;
    return *s == '\0' && n > 0;
}

int tg_gui_chat_named(const tg_gui_state *state, const char *name)
{
    unsigned long want;
    int i;

    if (state == 0 || name == 0 || name[0] == '\0' ||
        tg_gui_topics_listed(state)) { /* a topic's row is no chat */
        return -1;
    }
    want = (unsigned long)strlen(name);
    for (i = 0; i < state->chat_count; ++i) {
        char row[TG_GUI_NAME_MAX * 2];
        unsigned long k;

        if (TG_GUI_IS_NOT_A_CHAT_ROW(state->chats[i].index)) {
            continue;
        }

        /* the name as CHATS prints it: emoji and Cyrillic pairs (1.0)
           spelled out, so a script finds the chat by what it read */
        tg_gui_emoji_expand_pairs(row, sizeof(row), state->chats[i].name);
        if ((unsigned long)strlen(row) != want) {
            continue;
        }
        for (k = 0UL; k < want; ++k) {
            if (tg_gui_fold(row[k]) != tg_gui_fold(name[k])) {
                break;
            }
        }
        if (k == want) {
            return i;
        }
    }
    return -1;
}

unsigned long tg_gui_unread_total(const tg_gui_state *state)
{
    unsigned long total = 0UL;
    int i;

    if (state == 0) {
        return 0UL;
    }
    for (i = 0; i < state->chat_count; ++i) {
        if (state->chats[i].unread > 0) {
            total += (unsigned long)state->chats[i].unread;
        }
    }
    return total;
}

int tg_gui_rexx_chats_text(const tg_gui_state *state, char *out,
                           unsigned long size)
{
    unsigned long used = 0UL;
    int lines = 0;
    int i;

    if (out == 0 || size == 0UL) {
        return -1;
    }
    out[0] = '\0';
    if (state == 0 || state->mode != TG_GUI_MODE_CHAT || state->in_search ||
        state->in_filter || state->forward_pick_active ||
        tg_gui_topics_listed(state)) {
        return -1;
    }
    for (i = 0; i < state->chat_count; ++i) {
        char name[TG_GUI_NAME_MAX * 2];
        char count[16];
        unsigned long n;
        unsigned long c;

        if (state->chats[i].index == TG_GUI_ARCHIVE_MORE_INDEX) {
            continue;
        }
        tg_gui_emoji_expand_pairs(name, sizeof(name), state->chats[i].name);
        sprintf(count, "\t%d\n",
                state->chats[i].unread > 0 ? state->chats[i].unread : 0);
        n = (unsigned long)strlen(name);
        c = (unsigned long)strlen(count);
        if (used + n + c + 1UL > size) {
            break; /* whole lines only */
        }
        memcpy(out + used, name, n);
        memcpy(out + used + n, count, c + 1UL);
        used += n + c;
        ++lines;
    }
    return lines;
}

int tg_gui_rexx_news_text(const tg_gui_state *state, char *out,
                          unsigned long size)
{
    static char name[TG_GUI_NAME_MAX * 2];
    static char text[TG_GUI_NOTIFY_TEXT_MAX * 2];
    unsigned long n;
    unsigned long k;

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    if (state == 0 || state->notify_seq == 0UL ||
        state->notify_last_name[0] == '\0') {
        return 0;
    }
    /* the style marks go with the emoji's expansion */
    tg_gui_emoji_expand_pairs(name, sizeof(name), state->notify_last_name);
    tg_gui_emoji_expand_pairs(text, sizeof(text), state->notify_last_text);
    for (k = 0UL; name[k] != '\0'; ++k) {
        if (name[k] == '\n' || name[k] == '\r' || name[k] == '\t') {
            name[k] = ' ';
        }
    }
    for (k = 0UL; text[k] != '\0'; ++k) {
        if (text[k] == '\n' || text[k] == '\r' || text[k] == '\t') {
            text[k] = ' ';
        }
    }
    n = (unsigned long)strlen(name);
    if (n + 2UL > size) {
        return 0;
    }
    memcpy(out, name, n);
    out[n++] = '\t';
    for (k = 0UL; text[k] != '\0' && n + 1UL < size; ++k) {
        out[n++] = text[k];
    }
    out[n] = '\0';
    return 1;
}

int tg_gui_rexx_names_add(char *out, unsigned long size, const char *name)
{
    char plain[TG_GUI_NAME_MAX * 2];
    unsigned long used;
    unsigned long n;
    unsigned long k;

    if (out == 0 || size == 0UL || name == 0) {
        return 0;
    }
    tg_gui_emoji_expand_pairs(plain, sizeof(plain), name);
    for (k = 0UL; plain[k] != '\0'; ++k) {
        if (plain[k] == '\n' || plain[k] == '\r' || plain[k] == '\t') {
            plain[k] = ' ';
        }
    }
    used = (unsigned long)strlen(out);
    n = (unsigned long)strlen(plain);
    if (n == 0UL || used + n + 2UL > size) {
        return 0;
    }
    if (used > 0UL) {
        out[used++] = '\n';
    }
    memcpy(out + used, plain, n + 1UL);
    return 1;
}

/* A message as LAST and MESSAGES answer it: who, a TAB, the text on one
   line, the emoji as text. Its length, 0 when not even who fits. */
static char tg_gui_rexx_line[TG_GUI_MSG_TEXT_MAX + TG_GUI_NAME_MAX];
static unsigned long tg_gui_rexx_message_line(const char *who,
                                              const char *body, char *out,
                                              unsigned long size)
{
    static char plain[TG_GUI_MSG_TEXT_MAX];
    static char text[TG_GUI_MSG_TEXT_MAX * 2];
    unsigned long n;
    unsigned long k;

    out[0] = '\0';
    tg_gui_strip_markers(plain, sizeof(plain), body);
    tg_gui_emoji_expand_pairs(text, sizeof(text), plain);
    for (k = 0UL; text[k] != '\0'; ++k) {
        if (text[k] == '\n' || text[k] == '\r' || text[k] == '\t') {
            text[k] = ' ';
        }
    }
    tg_gui_emoji_expand_pairs(plain, sizeof(plain), who);
    n = (unsigned long)strlen(plain);
    if (n + 2UL > size) {
        return 0UL;
    }
    memcpy(out, plain, n);
    out[n++] = '\t';
    for (k = 0UL; text[k] != '\0' && n + 1UL < size; ++k) {
        out[n++] = text[k];
    }
    out[n] = '\0';
    return n;
}

int tg_gui_rexx_last_text(const tg_gui_state *state, char *out,
                          unsigned long size)
{
    if (out == 0 || size == 0UL) {
        return -1;
    }
    return tg_gui_rexx_messages_text(state, 1, out, size);
}

int tg_gui_rexx_messages_text(const tg_gui_state *state, int many, char *out,
                              unsigned long size)
{
    char *line = tg_gui_rexx_line;
    unsigned long at;
    int told = 0;
    int i;

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    if (state == 0 || state->mode != TG_GUI_MODE_CHAT ||
        !state->open_chat_valid) {
        return 0;
    }
    /* From the newest back, written from the buffer's end: the ones that
       do not fit are the oldest. */
    at = size - 1UL;
    out[at] = '\0';
    for (i = state->message_count - 1; i >= 0 && told < many; --i) {
        const tg_gui_message *m = &state->messages[i];
        unsigned long n;

        if (m->is_system || m->id == 0UL) {
            continue;
        }
        n = tg_gui_rexx_message_line(
            m->is_own ? TG_STR(MSG_S_YOU)
                      : (m->sender[0] != '\0' ? m->sender
                                              : state->open_chat.name),
            m->text + m->fwd_len, line,
            size < sizeof(tg_gui_rexx_line) ? size
                                            : sizeof(tg_gui_rexx_line));
        if (n == 0UL || n + (told > 0 ? 1UL : 0UL) > at) {
            break;
        }
        if (told > 0) {
            out[--at] = '\n';
        }
        at -= n;
        memcpy(out + at, line, n);
        ++told;
    }
    memmove(out, out + at, size - at);
    return told;
}

void tg_gui_rexx_messages_add(char *out, unsigned long size, int many,
                              const char *who, const char *text)
{
    unsigned long used;
    unsigned long n;
    unsigned long k;
    int lines = 0;

    if (out == 0 || size == 0UL || who == 0 || text == 0) {
        return;
    }
    n = tg_gui_rexx_message_line(who, text, tg_gui_rexx_line,
                                 size < sizeof(tg_gui_rexx_line)
                                     ? size : sizeof(tg_gui_rexx_line));
    if (n == 0UL) {
        return;
    }
    used = (unsigned long)strlen(out);
    for (k = 0UL; k < used; ++k) {
        lines += out[k] == '\n';
    }
    lines += used > 0UL;
    /* the oldest go until the new one fits */
    while (used > 0UL && (lines >= many || used + n + 2UL > size)) {
        const char *next = strchr(out, '\n');

        if (next == 0) {
            used = 0UL;
        } else {
            used -= (unsigned long)(next + 1 - out);
            memmove(out, next + 1, used + 1UL);
        }
        --lines;
    }
    if (used > 0UL) {
        out[used++] = '\n';
    }
    memcpy(out + used, tg_gui_rexx_line, n + 1UL);
}

void tg_gui_arexx_preferences_load(const char *path, int *port_on,
                                   int *send_on)
{
    FILE *file;
    char line[32];

    if (port_on != 0) {
        *port_on = 1;
    }
    if (send_on != 0) {
        *send_on = 0;
    }
    if (path == 0 || path[0] == '\0') {
        return;
    }
    file = fopen(path, "rb");
    if (file == 0) {
        return;
    }
    while (fgets(line, (int)sizeof(line), file) != 0) {
        int on = strncmp(line + 5, "on", 2U) == 0 &&
                 (line[7] == '\0' || line[7] == '\n' || line[7] == '\r');

        if (strncmp(line, "port=", 5U) == 0 && port_on != 0) {
            *port_on = on || strncmp(line + 5, "off", 3U) != 0;
        } else if (strncmp(line, "send=", 5U) == 0 && send_on != 0) {
            *send_on = on; /* anything but a plain "on" keeps it off */
        }
    }
    (void)fclose(file);
}

int tg_gui_arexx_preferences_save(const char *path, int port_on, int send_on)
{
    FILE *file;
    char tmp[288];
    unsigned long length;
    int failed;

    if (path == 0 || path[0] == '\0') {
        return 1;
    }
    length = (unsigned long)strlen(path);
    if (length + 5UL >= sizeof(tmp)) {
        return 1;
    }
    memcpy(tmp, path, length);
    memcpy(tmp + length, ".tmp", 5UL);
    file = tg_file_fopen_replace(tmp, "wb");
    if (file == 0) {
        return 1;
    }
    failed = fprintf(file, "port=%s\nsend=%s\n", port_on ? "on" : "off",
                     send_on ? "on" : "off") < 0;
    if (fclose(file) != 0) {
        failed = 1;
    }
    if (failed) {
        (void)remove(tmp);
        return 1;
    }
    (void)remove(path);
    if (rename(tmp, path) != 0) {
        (void)remove(tmp);
        return 1;
    }
    return 0;
}

int tg_gui_chat_by_name(const tg_gui_state *state, const char *name)
{
    unsigned long want;
    int pass;
    int i;

    if (state == 0 || name == 0 || name[0] == '\0') {
        return -1;
    }
    want = (unsigned long)strlen(name);
    /* 0: the whole name; 1: its start; 2: anywhere in it. */
    for (pass = 0; pass < 3; ++pass) {
        for (i = 0; i < state->chat_count; ++i) {
            char row[TG_GUI_NAME_MAX * 2];
            unsigned long have;
            unsigned long at;

            /* as CHATS prints it, as in tg_gui_chat_named */
            tg_gui_emoji_expand_pairs(row, sizeof(row),
                                      state->chats[i].name);
            have = (unsigned long)strlen(row);

            if (have < want || (pass == 0 && have != want)) {
                continue;
            }
            for (at = 0UL; at + want <= have; ++at) {
                unsigned long k;

                for (k = 0UL; k < want; ++k) {
                    if (tg_gui_fold(row[at + k]) != tg_gui_fold(name[k])) {
                        break;
                    }
                }
                if (k == want) {
                    return i;
                }
                if (pass < 2) {
                    break; /* only from the first letter */
                }
            }
        }
    }
    return -1;
}

/* What the first bytes of a file say it is: 1 a JPEG, 2 a PNG, 0 neither.
   The name is not asked: on an Amiga a picture needs no extension, the
   datatypes read the content, and so do we. */
int tg_gui_file_photo_kind(const unsigned char *head, unsigned long count)
{
    static const unsigned char png[8] = {
        0x89U, 'P', 'N', 'G', 0x0dU, 0x0aU, 0x1aU, 0x0aU
    };

    if (head == 0) {
        return 0;
    }
    if (count >= 3UL && head[0] == 0xffU && head[1] == 0xd8U &&
        head[2] == 0xffU) {
        return 1;
    }
    if (count >= 8UL && memcmp(head, png, 8) == 0) {
        return 2;
    }
    return 0;
}

int tg_gui_attachment_is_photo(const char *path)
{
    unsigned char head[8];
    unsigned long got;
    FILE *file;

    if (path == 0 || path[0] == '\0') {
        return 0;
    }
    file = fopen(path, "rb");
    if (file == 0) {
        return 0; /* a drawer, or a file that cannot be read */
    }
    got = (unsigned long)fread(head, 1, sizeof(head), file);
    fclose(file);
    return tg_gui_file_photo_kind(head, got) != 0;
}

int tg_gui_photo_default_filename(char *out, unsigned long out_size,
                                  unsigned long photo_id_hi,
                                  unsigned long photo_id_lo,
                                  const char *source_path)
{
    static const unsigned char png_magic[8] = {
        0x89U, 'P', 'N', 'G', 13U, 10U, 26U, 10U
    };
    FILE *file;
    unsigned char magic[8];
    size_t got;
    const char *extension;
    unsigned long short_id;
    char name[40];
    unsigned long length;

    if (out == 0 || out_size == 0UL) {
        return 1;
    }
    out[0] = '\0';
    if (source_path == 0 || (photo_id_hi == 0UL && photo_id_lo == 0UL)) {
        return 1;
    }
    /* Telegram can re-encode an uploaded PNG. Name the bytes we actually
       received, never the upload's name or the internal cache suffix. */
    file = fopen(source_path, "rb");
    if (file == 0) {
        return 1;
    }
    got = fread(magic, 1, sizeof(magic), file);
    fclose(file);
    if (got == sizeof(magic) && memcmp(magic, png_magic, sizeof(magic)) == 0) {
        extension = "png";
    } else if (got >= 3U && magic[0] == 0xffU && magic[1] == 0xd8U &&
               magic[2] == 0xffU) {
        extension = "jpg";
    } else {
        return 1;
    }
    short_id = photo_id_lo != 0UL ? photo_id_lo : photo_id_hi;
    short_id &= 0xffffffffUL;
    sprintf(name, "photo-%08lx.%.3s", short_id, extension);
    length = (unsigned long)strlen(name);
    if (length + 1UL > out_size) {
        out[0] = '\0';
        return 1;
    }
    memcpy(out, name, length + 1UL);
    return 0;
}

int tg_gui_photo_build_destination(char *out, unsigned long out_size,
                                   const char *drawer, const char *name)
{
    unsigned long drawer_len;
    unsigned long name_len;
    int slash;

    if (out == 0 || out_size == 0UL || drawer == 0 || name == 0 ||
        drawer[0] == '\0' || name[0] == '\0') {
        return 1;
    }
    drawer_len = (unsigned long)strlen(drawer);
    name_len = (unsigned long)strlen(name);
    slash = drawer[drawer_len - 1UL] != ':' &&
            drawer[drawer_len - 1UL] != '/';
    if (drawer_len + (slash ? 1UL : 0UL) + name_len + 1UL > out_size) {
        out[0] = '\0';
        return 1;
    }
    memcpy(out, drawer, drawer_len);
    if (slash) {
        out[drawer_len++] = '/';
    }
    memcpy(out + drawer_len, name, name_len + 1UL);
    return 0;
}

int tg_gui_photo_save_allowed(int destination_exists,
                              int overwrite_confirmed)
{
    return !destination_exists || overwrite_confirmed;
}

/* Measures the popup width from the labels the CURRENT state would show: the
   widest label plus the 8px text inset on each side, never below the
   TG_GUI_CTX_W minimum. The result is stored in state->ctx_w by the opener, so
   the paint and the backend-free hit-test share one width (issue #11: the
   fixed width truncated "Send file..." / "Download drawer..." on wider
   fonts). */
/* The React... chooser is a grid of the reactions' own emoji, five to a
   row, like the strip of the official desktop client, instead of a list of
   their names. Square cells of a line and a bit. The whole list, behind
   the arrow, is wider: ten to a row, so the 69 standard reactions take
   seven rows and stay inside a 256 line screen. */
#define TG_GUI_REACT_COLS 5
#define TG_GUI_REACT_COLS_ALL 10

static int tg_gui_react_cols(const tg_gui_state *state)
{
    return state->react_all ? TG_GUI_REACT_COLS_ALL : TG_GUI_REACT_COLS;
}

static int tg_gui_context_is_react_grid(const tg_gui_state *state)
{
    return state->ctx_react && state->ctx_msg >= 0 &&
           state->ctx_msg < state->message_count &&
           state->messages[state->ctx_msg].id != 0UL &&
           !state->messages[state->ctx_msg].is_system;
}

static int tg_gui_react_cell(int lh)
{
    return lh + 8;
}

int tg_gui_context_menu_measure(const tg_gui_state *state,
                                tg_gui_backend *backend)
{
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];
    int n;
    int i;
    int w = TG_GUI_CTX_W;

    if (state == 0 || backend == 0 || backend->text_width == 0) {
        return w;
    }
    if (tg_gui_context_is_react_grid(state) && backend->line_height != 0) {
        return tg_gui_react_cols(state) *
                   tg_gui_react_cell(backend->line_height(backend)) + 4;
    }
    n = tg_gui_context_items(state, labels, ids);
    for (i = 0; i < n; ++i) {
        int tw = backend->text_width(backend, labels[i],
                                     (unsigned long)strlen(labels[i])) + 16;

        if (tw > w) {
            w = tw;
        }
    }
    return w;
}

/* Shared geometry for the popup: box rect + per-item height for `count` items,
   clamped so the box stays fully inside the window. Backend-free: the width
   was measured (and stored) when the menu opened; 0 = the fixed minimum.
   The reaction grid's item height is its square cell. */
static void tg_gui_context_box(const tg_gui_state *state, int count, int width,
                               int height, int lh, int *bx, int *by, int *bw,
                               int *bh, int *item_h)
{
    int ih = lh + 4;
    int w = (state->ctx_w > 0) ? state->ctx_w : TG_GUI_CTX_W;
    int h = (count * ih) + 4;
    int x = state->ctx_x;
    int y = state->ctx_y;

    if (tg_gui_context_is_react_grid(state)) {
        int cols = tg_gui_react_cols(state);

        ih = tg_gui_react_cell(lh);
        w = cols * ih + 4;
        h = ((count + cols - 1) / cols) * ih + 4;
    }

    if (x + w > width) {
        x = width - w;
    }
    if (x < 0) {
        x = 0;
    }
    if (y + h > height) {
        y = height - h;
    }
    if (y < 0) {
        y = 0;
    }
    *bx = x;
    *by = y;
    *bw = w;
    *bh = h;
    *item_h = ih;
}

/* The arrow cell: a small downward chevron, as the desktop strip ends. */
static void tg_gui_paint_react_arrow(tg_gui_backend *backend, int cx, int cy,
                                     int cell)
{
    int half = cell / 5;
    int x = cx + cell / 2;
    int y = cy + (cell - half) / 2;
    int r;

    if (half < 2) {
        half = 2;
    }
    for (r = 0; r < half; ++r) {
        /* Two strokes two pixels thick meeting at the bottom. */
        backend->fill_rect(backend, TG_GUI_PEN_TEXT,
                           tg_gui_make_rect(x - half + r, y + r, 2, 1));
        backend->fill_rect(backend, TG_GUI_PEN_TEXT,
                           tg_gui_make_rect(x + half - r - 2, y + r, 2, 1));
    }
    backend->fill_rect(backend, TG_GUI_PEN_TEXT,
                       tg_gui_make_rect(x - 1, y + half, 2, 1));
}

/* The reaction grid: each reaction's emoji in its cell, the cell under the
   pointer in the menu's highlight, the user's own reaction on the accent
   (choosing it again takes it back). Where a glyph cannot be drawn (emoji
   switched off) its emoticon stands in. */
static void tg_gui_paint_react_grid(const tg_gui_state *state,
                                    tg_gui_backend *backend, int n, int bx,
                                    int by, int cell, int lh)
{
    const tg_reactions *have = &state->messages[state->ctx_msg].reactions;
    int cols = tg_gui_react_cols(state);
    int i;

    for (i = 0; i < n; ++i) {
        int cx = bx + 2 + (i % cols) * cell;
        int cy = by + 2 + (i / cols) * cell;
        unsigned long cp = tg_gui_react_choice(state, i);
        int idx = tg_gui_emoji_index_of(cp);
        int mine = 0;
        int k;

        if (cp == 0UL) {
            if (i == state->ctx_hover) {
                backend->round_bg = TG_GUI_PEN_SURFACE;
                tg_gui_fill_pill(backend, TG_GUI_PEN_SELECT,
                                 tg_gui_make_rect(cx + 1, cy + 1, cell - 2,
                                                  cell - 2));
            }
            tg_gui_paint_react_arrow(backend, cx, cy, cell);
            continue;
        }

        for (k = 0; k < have->count && k < TG_REACTION_MAX; ++k) {
            if (have->items[k].chosen &&
                tg_reaction_codepoint(&have->items[k]) == cp) {
                mine = 1;
            }
        }
        if (i == state->ctx_hover || mine) {
            backend->round_bg = TG_GUI_PEN_SURFACE;
            tg_gui_fill_pill(backend, i == state->ctx_hover
                                          ? TG_GUI_PEN_SELECT
                                          : TG_GUI_PEN_ACCENT,
                             tg_gui_make_rect(cx + 1, cy + 1, cell - 2,
                                              cell - 2));
        }
        if (idx < 0 || backend->glyph_image == 0 ||
            !backend->glyph_image(backend, (unsigned long)idx, cx + 4,
                                  cy + 4, cell - 8)) {
            const char *t = idx >= 0
                                ? tg_gui_session_emoji_text((unsigned long)idx)
                                : "*";
            unsigned long tl = (unsigned long)strlen(t);
            int tw = backend->text_width(backend, t, tl);

            backend->draw_text(backend, TG_GUI_PEN_TEXT,
                               cx + (cell - tw) / 2,
                               tg_gui_centred_baseline(backend, cy, cell), t,
                               tl);
        }
    }
    (void)lh;
}

/* Draws the context menu on top of everything when open: an accent frame, a
   surface fill, and each item's label. */
static void tg_gui_paint_context_menu(const tg_gui_state *state,
                                      tg_gui_backend *backend)
{
    int width;
    int height;
    int lh;
    int bx, by, bw, bh, ih, n, i;
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];

    if (!state->ctx_visible) {
        return;
    }
    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return;
    }
    n = tg_gui_context_items(state, labels, ids);
    tg_gui_context_box(state, n, width, height, lh, &bx, &by, &bw, &bh, &ih);
    /* System menu colours (0.0.8): the popup now matches the new-look
       menubar instead of the dark chat theme -- outline, background, text
       and the hover highlight all come from the screen's own pens. */
    tg_gui_popup_frame(backend, TG_GUI_PEN_MENU_FRAME,
                        tg_gui_make_rect(bx - 1, by - 1, bw + 2, bh + 2));
    if (tg_gui_context_is_react_grid(state)) {
        /* On the chat's own dark surface, not the system menu's grey: the
           sheet's soft edges were blended over black when it was made, so
           on a light grey every emoji wore a dark rim (G5, 2026-10-26). */
        backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                           tg_gui_make_rect(bx, by, bw, bh));
        tg_gui_paint_react_grid(state, backend, n, bx, by, ih, lh);
        return;
    }
    backend->fill_rect(backend, TG_GUI_PEN_MENU_BACK,
                       tg_gui_make_rect(bx, by, bw, bh));
    for (i = 0; i < n; ++i) {
        int text_pen = TG_GUI_PEN_MENU_TEXT;

        if (i == state->ctx_hover) {
            /* Highlight the entry under the pointer so the user sees which of
               Reply/Edit/Delete the click will pick (system fill colours). */
            backend->fill_rect(backend, TG_GUI_PEN_MENU_FILL,
                               tg_gui_make_rect(bx, by + 2 + (i * ih), bw, ih));
            text_pen = TG_GUI_PEN_MENU_FILLTEXT;
        }
        backend->draw_text(backend, text_pen, bx + 8,
                           by + 2 + (i * ih) + lh, labels[i],
                           (unsigned long)strlen(labels[i]));
    }
}

/* The open context menu alone, for a paint that changes nothing but the menu
   (opening it, or the hover moving to another item): the box is opaque and
   the full paint draws it last, so nothing under it needs redrawing. Returns
   0 and paints nothing when no menu is open. */
int tg_gui_paint_context_menu_area(const tg_gui_state *state,
                                   tg_gui_backend *backend,
                                   tg_gui_rect *out_rect)
{
    int width;
    int height;
    int lh;
    int bx, by, bw, bh, ih, n;
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];

    if (state == 0 || backend == 0 || state->mode != TG_GUI_MODE_CHAT ||
        !state->ctx_visible) {
        return 0;
    }
    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return 0;
    }
    n = tg_gui_context_items(state, labels, ids);
    tg_gui_context_box(state, n, width, height, lh, &bx, &by, &bw, &bh, &ih);
    tg_gui_paint_context_menu(state, backend);
    if (out_rect != 0) {
        *out_rect = tg_gui_make_rect(bx - 1, by - 1, bw + 2, bh + 2);
    }
    return 1;
}

/* The grid cell under (x, y), counted row by row. */
static int tg_gui_react_grid_at(int cols, int bx, int by, int cell, int x,
                                int y)
{
    int col = (x - (bx + 2)) / cell;
    int row = (y - (by + 2)) / cell;

    if (col < 0) {
        col = 0;
    }
    if (col >= cols) {
        col = cols - 1;
    }
    if (row < 0) {
        row = 0;
    }
    return row * cols + col;
}

int tg_gui_context_menu_hit(const tg_gui_state *state, int width, int height,
                            int lh, int x, int y)
{
    int bx, by, bw, bh, ih, n, i;
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];

    if (state == 0 || !state->ctx_visible || lh <= 0 || width <= 0 ||
        height <= 0) {
        return -1;
    }
    n = tg_gui_context_items(state, labels, ids);
    tg_gui_context_box(state, n, width, height, lh, &bx, &by, &bw, &bh, &ih);
    if (x < bx || x >= bx + bw || y < by || y >= by + bh) {
        return -1; /* outside the box -> dismiss */
    }
    if (tg_gui_context_is_react_grid(state)) {
        i = tg_gui_react_grid_at(tg_gui_react_cols(state), bx, by, ih,
                                   x, y);
        return i < n ? ids[i] : -1;
    }
    i = (y - (by + 2)) / ih;
    if (i < 0) {
        i = 0;
    }
    if (i >= n) {
        i = n - 1;
    }
    return ids[i]; /* item id: TG_GUI_CTX_REPLY / EDIT / DELETE */
}

int tg_gui_context_menu_index(const tg_gui_state *state, int width, int height,
                              int lh, int x, int y)
{
    int bx, by, bw, bh, ih, n, i;
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];

    if (state == 0 || !state->ctx_visible || lh <= 0 || width <= 0 ||
        height <= 0) {
        return -1;
    }
    n = tg_gui_context_items(state, labels, ids);
    tg_gui_context_box(state, n, width, height, lh, &bx, &by, &bw, &bh, &ih);
    if (x < bx || x >= bx + bw || y < by || y >= by + bh) {
        return -1; /* outside the box -> no item highlighted */
    }
    if (tg_gui_context_is_react_grid(state)) {
        i = tg_gui_react_grid_at(tg_gui_react_cols(state), bx, by, ih,
                                   x, y);
        return i < n ? i : -1;
    }
    i = (y - (by + 2)) / ih;
    if (i < 0) {
        i = 0;
    }
    if (i >= n) {
        i = n - 1;
    }
    return i; /* 0-based item index, for ctx_hover highlighting */
}

int tg_gui_mention_token(const char *input, int caret, int *start)
{
    int i;

    if (input == 0 || start == 0 || caret < 0) {
        return -1;
    }
    i = caret - 1;
    while (i >= 0) {
        char c = input[i];

        if (c == '@') {
            if (i == 0 || input[i - 1] == ' ' || input[i - 1] == '\n' ||
                input[i - 1] == '\t') {
                *start = i;
                return caret - i - 1; /* prefix length, 0 for a bare '@' */
            }
            return -1; /* '@' glued to a word (email-style): not a mention */
        }
        if (c == ' ' || c == '\n' || c == '\t') {
            return -1; /* whitespace between '@' and the caret: no token */
        }
        --i;
    }
    return -1;
}

/* The status bar: the strip under the transcript and the list. */
static void tg_gui_paint_status_strip(const tg_gui_state *state,
                                      tg_gui_backend *backend, int width,
                                      int content_h, int status_h, int lh)
{
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(0, content_h, width, status_h));
    backend->draw_text(backend, TG_GUI_PEN_TEXT_DIM, 10, content_h + lh,
                       state->status, (unsigned long)strlen(state->status));
}

int tg_gui_paint_status_bar(const tg_gui_state *state,
                            tg_gui_backend *backend, tg_gui_rect *out_rect)
{
    int width;
    int height;
    int lh;
    int status_h;
    int content_h;

    if (state == 0 || backend == 0 || state->mode != TG_GUI_MODE_CHAT ||
        state->ctx_visible) {
        return 0; /* another screen, or a menu that may cover the bar */
    }
    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return 0;
    }
    status_h = lh + 6;
    content_h = height - status_h;
    tg_gui_paint_status_strip(state, backend, width, content_h, status_h, lh);
    if (out_rect != 0) {
        *out_rect = tg_gui_make_rect(0, content_h, width, status_h);
    }
    return 1;
}

/* The chat list alone, for a paint that changes nothing else (an avatar
   built in the background): the sidebar fills its own region. Declines with
   a context menu open, since the full paint draws that over everything. */
int tg_gui_paint_header_area(const tg_gui_state *state,
                             tg_gui_backend *backend, tg_gui_rect *out_rect)
{
    int width;
    int height;
    int sidebar_w;
    int area_x;
    int area_w;
    int header_h;

    if (state == 0 || backend == 0 || state->mode != TG_GUI_MODE_CHAT ||
        state->ctx_visible || state->emoji_active || state->sticker_active ||
        state->mention_active) {
        return 0;
    }
    width = backend->width(backend);
    height = backend->height(backend);
    if (width <= 0 || height <= 0 || backend->line_height(backend) <= 0) {
        return 0;
    }
    sidebar_w = tg_gui_sidebar_w(width);
    area_x = sidebar_w + 12;
    area_w = width - sidebar_w - 24 - TG_GUI_SCROLLBAR_W;
    if (area_w < 40) {
        area_w = 40;
    }
    header_h = tg_gui_header_h(backend);
    if (header_h <= 0 || header_h > height) {
        return 0;
    }
    backend->fill_rect(backend, TG_GUI_PEN_WINDOW,
                       tg_gui_make_rect(sidebar_w, 0, width - sidebar_w,
                                        header_h));
    tg_gui_paint_header(state, backend, area_x, area_w, header_h);
    if (out_rect != 0) {
        *out_rect = tg_gui_make_rect(sidebar_w, 0, width - sidebar_w,
                                     header_h);
    }
    return 1;
}

int tg_gui_paint_sidebar_area(const tg_gui_state *state,
                              tg_gui_backend *backend, tg_gui_rect *out_rect)
{
    int width;
    int height;
    int lh;
    int sidebar_w;
    int content_h;

    if (state == 0 || backend == 0 || state->mode != TG_GUI_MODE_CHAT ||
        state->ctx_visible) {
        return 0;
    }
    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return 0;
    }
    content_h = height - (lh + 6);
    sidebar_w = tg_gui_sidebar_w(width);
    ((tg_gui_state *)state)->nav_lh = tg_gui_native_line_height(backend);
    tg_gui_paint_sidebar(state, backend, sidebar_w, content_h, state->nav_lh);
    if (out_rect != 0) {
        *out_rect = tg_gui_make_rect(0, 0, sidebar_w, content_h);
    }
    return 1;
}


/* --- 0.9 step 11: skins ---------------------------------------------------
   A skin is the colour of every pen role, avatar tint and sender name. Four
   are built in; a fifth takes the screen's own pens (the window does it);
   others are text files in the Skins drawer, one "key = rrggbb" a line,
   '#' starting a remark, that may begin from a built-in with "base =". */
static const char *const tg_gui_skin_keys[TG_GUI_SKIN_COLORS] = {
    "window", "surface", "text", "text-dim", "accent", "accent-text",
    "select", "badge", "badge-text", "read", "menu-back", "menu-text",
    "menu-fill", "menu-filltext", "menu-frame", "link",
    "avatar1", "avatar2", "avatar3", "avatar4", "avatar5", "avatar6",
    "name1", "name2", "name3", "name4", "name5", "name6"};

static const char *const tg_gui_skin_builtin_keys[TG_GUI_SKIN_BUILTINS] = {
    "dark", "light", "workbench", "magicwb", "screen"};

static const unsigned char
    tg_gui_skin_tables[TG_GUI_SKIN_BUILTINS - 1][TG_GUI_SKIN_COLORS][3] = {
    { /* dark: the colours Amigram always had */
     {0x12, 0x14, 0x1a}, {0x26, 0x2b, 0x37}, {0xe6, 0xea, 0xf0},
     {0x93, 0x9a, 0xa6}, {0x2a, 0x6e, 0xb4}, {0xf0, 0xf6, 0xff},
     {0x2b, 0x52, 0x78}, {0x2d, 0x78, 0xc2}, {0xff, 0xff, 0xff},
     {0x8f, 0xdc, 0xff}, {0xaa, 0xaa, 0xaa}, {0x00, 0x00, 0x00},
     {0x00, 0x55, 0xaa}, {0xff, 0xff, 0xff}, {0x00, 0x00, 0x00},
     {0x6f, 0xb8, 0xff},
     {0x2f, 0x8f, 0x74}, {0xc0, 0x5a, 0x3c}, {0x6a, 0x5f, 0xc8},
     {0xbf, 0x52, 0x7e}, {0xb0, 0x7a, 0x1f}, {0x2c, 0x7c, 0xb8},
     {0x77, 0xb6, 0xa4}, {0xd6, 0x93, 0x80}, {0x9e, 0x97, 0xdb},
     {0xd5, 0x8e, 0xab}, {0xcb, 0xa8, 0x6d}, {0x75, 0xa9, 0xd0}},
    { /* light: white bubbles on a pale page, dark text */
     {0xe9, 0xed, 0xf2}, {0xff, 0xff, 0xff}, {0x14, 0x18, 0x1e},
     {0x6b, 0x74, 0x80}, {0x2f, 0x7f, 0xd0}, {0xff, 0xff, 0xff},
     {0xc6, 0xdc, 0xf4}, {0x2f, 0x7f, 0xd0}, {0xff, 0xff, 0xff},
     {0xd8, 0xf2, 0xff}, {0xaa, 0xaa, 0xaa}, {0x00, 0x00, 0x00},
     {0x00, 0x55, 0xaa}, {0xff, 0xff, 0xff}, {0x00, 0x00, 0x00},
     {0x1a, 0x62, 0xb8},
     {0x2f, 0x8f, 0x74}, {0xc0, 0x5a, 0x3c}, {0x6a, 0x5f, 0xc8},
     {0xbf, 0x52, 0x7e}, {0xb0, 0x7a, 0x1f}, {0x2c, 0x7c, 0xb8},
     {0x1f, 0x6e, 0x59}, {0xa3, 0x45, 0x2a}, {0x51, 0x47, 0xb0},
     {0xa0, 0x3c, 0x66}, {0x87, 0x5c, 0x10}, {0x1d, 0x63, 0x9a}},
    { /* workbench: the grey, black, white and blue of Workbench 2 and 3 */
     {0xaa, 0xaa, 0xaa}, {0xcc, 0xcc, 0xcc}, {0x00, 0x00, 0x00},
     {0x44, 0x44, 0x44}, {0x66, 0x88, 0xbb}, {0xff, 0xff, 0xff},
     {0x88, 0xa0, 0xcc}, {0x66, 0x88, 0xbb}, {0xff, 0xff, 0xff},
     {0xff, 0xff, 0xff}, {0xaa, 0xaa, 0xaa}, {0x00, 0x00, 0x00},
     {0x66, 0x88, 0xbb}, {0xff, 0xff, 0xff}, {0x00, 0x00, 0x00},
     {0x00, 0x33, 0x99},
     {0x2f, 0x8f, 0x74}, {0xc0, 0x5a, 0x3c}, {0x6a, 0x5f, 0xc8},
     {0xbf, 0x52, 0x7e}, {0xb0, 0x7a, 0x1f}, {0x2c, 0x7c, 0xb8},
     {0x1a, 0x5e, 0x4c}, {0x8a, 0x34, 0x1c}, {0x45, 0x3c, 0x99},
     {0x8a, 0x2c, 0x55}, {0x6e, 0x4b, 0x0c}, {0x15, 0x50, 0x80}},
    { /* magicwb: the eight colours of MagicWB */
     {0x95, 0x95, 0x95}, {0xaf, 0xaf, 0xaf}, {0x00, 0x00, 0x00},
     {0x3c, 0x3c, 0x3c}, {0x3b, 0x67, 0xa2}, {0xff, 0xff, 0xff},
     {0x7b, 0x7b, 0x7b}, {0x3b, 0x67, 0xa2}, {0xff, 0xff, 0xff},
     {0xff, 0xa9, 0x97}, {0x95, 0x95, 0x95}, {0x00, 0x00, 0x00},
     {0x3b, 0x67, 0xa2}, {0xff, 0xff, 0xff}, {0x00, 0x00, 0x00},
     {0x1f, 0x3f, 0x7a},
     {0x2f, 0x8f, 0x74}, {0xaa, 0x60, 0x40}, {0x6a, 0x5f, 0xc8},
     {0xbf, 0x52, 0x7e}, {0xaa, 0x90, 0x7c}, {0x3b, 0x67, 0xa2},
     {0x1a, 0x5e, 0x4c}, {0x7a, 0x3a, 0x20}, {0x45, 0x3c, 0x99},
     {0x8a, 0x2c, 0x55}, {0x5e, 0x48, 0x38}, {0x1f, 0x3f, 0x7a}}};

const char *tg_gui_skin_builtin_key(int k)
{
    return k >= 0 && k < TG_GUI_SKIN_BUILTINS ? tg_gui_skin_builtin_keys[k]
                                              : "";
}

int tg_gui_skin_builtin_index(const char *key)
{
    int k;

    for (k = 0; key != 0 && k < TG_GUI_SKIN_BUILTINS; ++k) {
        if (strcmp(key, tg_gui_skin_builtin_keys[k]) == 0) {
            return k;
        }
    }
    return -1;
}

const char *tg_gui_skin_builtin_name(int k)
{
    switch (k) {
    case 0: return TG_STR(MSG_SETV_SKIN_DARK);
    case 1: return TG_STR(MSG_SETV_SKIN_LIGHT);
    case 2: return "Workbench";
    case 3: return "MagicWB";
    case 4: return TG_STR(MSG_SETV_SKIN_SCREEN);
    default: return "";
    }
}

int tg_gui_skin_builtin(int k, unsigned char *rgb)
{
    if (rgb == 0 || k < 0 || k >= TG_GUI_SKIN_BUILTINS - 1) {
        return 0;
    }
    memcpy(rgb, tg_gui_skin_tables[k], (size_t)TG_GUI_SKIN_COLORS * 3U);
    return 1;
}

static int tg_gui_skin_hex(int c)
{
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

int tg_gui_skin_parse(const char *text, unsigned char *rgb)
{
    const char *p = text;
    int got = 0;

    if (text == 0 || rgb == 0) {
        return -1;
    }
    while (*p != '\0') {
        char key[24];
        const char *e = p;
        unsigned long n = 0UL;
        int k;

        while (*e != '\0' && *e != '\n') {
            ++e;
        }
        while (p < e && (*p == ' ' || *p == '\t')) {
            ++p;
        }
        while (p < e && *p != '=' && *p != ' ' && *p != '\t' &&
               n + 1UL < sizeof(key)) {
            key[n++] = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
            ++p;
        }
        key[n] = '\0';
        while (p < e && (*p == ' ' || *p == '\t' || *p == '=')) {
            ++p;
        }
        if (n > 0UL && key[0] != '#') {
            if (strcmp(key, "base") == 0) {
                char base[16];
                unsigned long b = 0UL;

                while (p + b < e && p[b] > ' ' && b + 1UL < sizeof(base)) {
                    base[b] = p[b];
                    ++b;
                }
                base[b] = '\0';
                if (!tg_gui_skin_builtin(tg_gui_skin_builtin_index(base),
                                         rgb)) {
                    return -1;
                }
            } else {
                int v[6];
                int i;

                for (k = 0; k < TG_GUI_SKIN_COLORS; ++k) {
                    if (strcmp(key, tg_gui_skin_keys[k]) == 0) {
                        break;
                    }
                }
                if (*p == '#') {
                    ++p;
                }
                for (i = 0; i < 6; ++i) {
                    v[i] = p + i < e ? tg_gui_skin_hex((unsigned char)p[i])
                                     : -1;
                }
                if (k == TG_GUI_SKIN_COLORS || v[0] < 0 || v[1] < 0 ||
                    v[2] < 0 || v[3] < 0 || v[4] < 0 || v[5] < 0) {
                    return -1; /* a word or a colour not understood */
                }
                rgb[k * 3] = (unsigned char)(v[0] * 16 + v[1]);
                rgb[k * 3 + 1] = (unsigned char)(v[2] * 16 + v[3]);
                rgb[k * 3 + 2] = (unsigned char)(v[4] * 16 + v[5]);
                ++got;
            }
        }
        p = *e == '\n' ? e + 1 : e;
    }
    return got;
}

/* --- keys of one's own (0.9 step 12) ----------------------------------- */

char tg_gui_keymap_key(int c)
{
    if (c >= 'a' && c <= 'z') {
        c -= 'a' - 'A';
    }
    return (c > 0x20 && c < 0x7f) ? (char)c : (char)0;
}

static int tg_gui_keymap_find(const tg_gui_keymap *map, long id)
{
    int i;

    for (i = 0; i < map->count; ++i) {
        if (map->id[i] == id) {
            return i;
        }
    }
    return -1;
}

void tg_gui_keymap_set(tg_gui_keymap *map, long id, int key)
{
    int at;

    if (map == 0 || id <= 0L) {
        return;
    }
    at = tg_gui_keymap_find(map, id);
    if (key < 0) {
        if (at >= 0) {
            --map->count;
            map->id[at] = map->id[map->count];
            map->key[at] = map->key[map->count];
        }
        return;
    }
    if (at < 0) {
        if (map->count >= TG_GUI_KEYMAP_MAX) {
            return;
        }
        at = map->count++;
        map->id[at] = id;
    }
    map->key[at] = key == 0 ? (char)0 : tg_gui_keymap_key(key);
}

int tg_gui_keymap_parse(const char *text, tg_gui_keymap *map)
{
    const char *p = text;

    if (map == 0) {
        return 0;
    }
    map->count = 0;
    while (p != 0 && *p != '\0') {
        long id = 0L;
        int key = -1;

        while (*p == ' ' || *p == '\t') {
            ++p;
        }
        if (*p >= '0' && *p <= '9') {
            while (*p >= '0' && *p <= '9') {
                id = id * 10L + (long)(*p++ - '0');
            }
            if (*p != ' ' && *p != '\t') {
                id = 0L; /* "9x": no space, no entry */
            }
            while (*p == ' ' || *p == '\t') {
                ++p;
            }
            if (*p == '-' && (p[1] == '\n' || p[1] == '\r' ||
                              p[1] == '\0' || p[1] == ' ')) {
                key = 0;
            } else if (tg_gui_keymap_key((unsigned char)*p) != 0) {
                key = (unsigned char)*p;
            }
            if (key >= 0 && id > 0L && id < 1000L) {
                tg_gui_keymap_set(map, id, key);
            }
        }
        while (*p != '\0' && *p != '\n') {
            ++p;
        }
        if (*p == '\n') {
            ++p;
        }
    }
    return map->count;
}

int tg_gui_keymap_format(const tg_gui_keymap *map, char *out,
                         unsigned long size)
{
    unsigned long len;
    int i;

    if (out == 0 || size < 80UL) {
        return -1;
    }
    strcpy(out, "# Amigram menu keys: an item's number and its Amiga key, - for none\n");
    len = (unsigned long)strlen(out);
    for (i = 0; map != 0 && i < map->count; ++i) {
        if (len + 16UL >= size) {
            return -1;
        }
        sprintf(out + len, "%ld %c\n", map->id[i],
                map->key[i] != 0 ? map->key[i] : '-');
        len += (unsigned long)strlen(out + len);
    }
    return 0;
}

void tg_gui_keymap_resolve(const tg_gui_keymap *map, const long *ids,
                           const char *defaults, int n, char *out)
{
    int i;
    int j;
    int at;

    for (i = 0; i < n; ++i) {
        at = map != 0 ? tg_gui_keymap_find(map, ids[i]) : -1;
        out[i] = at >= 0 ? map->key[at] : (char)0;
    }
    for (i = 0; i < n; ++i) {
        int taken = 0;

        if ((map != 0 && tg_gui_keymap_find(map, ids[i]) >= 0) ||
            defaults[i] == 0) {
            continue;
        }
        for (j = 0; j < n && !taken; ++j) {
            taken = j != i && out[j] != 0 &&
                    out[j] == tg_gui_keymap_key((unsigned char)defaults[i]);
        }
        out[i] = taken ? (char)0
                       : tg_gui_keymap_key((unsigned char)defaults[i]);
    }
}

/* --- the settings panel -------------------------------------------------- */

typedef struct tg_gui_settings_line {
    long msg; /* the label's catalog id (tg_locale.h) */
    const char *label;
    int id; /* 0 = a group's heading */
} tg_gui_settings_line;

/* The labels are the ones the Settings menu had, so the manuals' "Settings >
   Show avatars" still names a line of this panel. */
static const tg_gui_settings_line tg_gui_settings_table[] = {
    {MSG_SET_NEW_MESSAGES, MSG_SET_NEW_MESSAGES_STR, 0},
    {MSG_SET_NOTIFICATIONS, MSG_SET_NOTIFICATIONS_STR, TG_GUI_SET_NOTIFY},
    {MSG_SET_BEEP, MSG_SET_BEEP_STR, TG_GUI_SET_BEEP},
    {MSG_SET_PAUSE_BETWEEN_SOUNDS, MSG_SET_PAUSE_BETWEEN_SOUNDS_STR, TG_GUI_SET_QUIET},
    {MSG_SET_SOUND_FILE, MSG_SET_SOUND_FILE_STR, TG_GUI_SET_SOUND_FILE},
    {MSG_SET_BUILT_IN_CHIME, MSG_SET_BUILT_IN_CHIME_STR, TG_GUI_SET_CHIME},
    {MSG_SET_PHOTOS_AND_EMOJI, MSG_SET_PHOTOS_AND_EMOJI_STR, 0},
    {MSG_SET_SHOW_INLINE_PHOTOS, MSG_SET_SHOW_INLINE_PHOTOS_STR, TG_GUI_SET_INLINE},
    {MSG_SET_STICKER_PICTURES, MSG_SET_STICKER_PICTURES_STR, TG_GUI_SET_STICKERS},
    {MSG_SET_FULL_SIZE_PHOTOS, MSG_SET_FULL_SIZE_PHOTOS_STR, TG_GUI_SET_FULLSIZE},
    {MSG_SET_PHOTO_DITHERING, MSG_SET_PHOTO_DITHERING_STR, TG_GUI_SET_DITHER},
    {MSG_SET_PHOTO_CACHE_LIMIT, MSG_SET_PHOTO_CACHE_LIMIT_STR, TG_GUI_SET_CACHE},
    {MSG_SET_CLEAR_CACHE, MSG_SET_CLEAR_CACHE_STR, TG_GUI_SET_CACHE_CLEAR},
    {MSG_SET_ENABLE_EMOJI, MSG_SET_ENABLE_EMOJI_STR, TG_GUI_SET_EMOJI},
    {MSG_SET_EMOTICONS_BECOME_EMOJI, MSG_SET_EMOTICONS_BECOME_EMOJI_STR, TG_GUI_SET_EMOTICONS},
    {MSG_SET_SHOW_AVATARS, MSG_SET_SHOW_AVATARS_STR, TG_GUI_SET_AVATARS},
    {MSG_SET_PREVIEWS_IN_THE_CHAT_LIST, MSG_SET_PREVIEWS_IN_THE_CHAT_LIST_STR, TG_GUI_SET_PREVIEWS},
    {MSG_SET_WRITING, MSG_SET_WRITING_STR, 0},
    {MSG_SET_MARKDOWN_FORMATTING, MSG_SET_MARKDOWN_FORMATTING_STR, TG_GUI_SET_MARKDOWN},
    {MSG_SET_SHOW_WHEN_I_TYPE, MSG_SET_SHOW_WHEN_I_TYPE_STR, TG_GUI_SET_TYPING},
    {MSG_SET_LOOK, MSG_SET_LOOK_STR, 0},
    {MSG_SET_SKIN, MSG_SET_SKIN_STR, TG_GUI_SET_SKIN},
    {MSG_SET_FONT, MSG_SET_FONT_STR, TG_GUI_SET_FONT},
    {MSG_SET_CYRILLIC_FONT, MSG_SET_CYRILLIC_FONT_STR, TG_GUI_SET_CYR_FONT},
    {MSG_SET_TYPE_CYRILLIC, MSG_SET_TYPE_CYRILLIC_STR, TG_GUI_SET_CYR_KEYS},
    {MSG_SET_CHAT_BACKGROUND, MSG_SET_CHAT_BACKGROUND_STR, TG_GUI_SET_BACKDROP},
    {MSG_SET_MENU_KEYS, MSG_SET_MENU_KEYS_STR, TG_GUI_SET_KEYS},
    {MSG_SET_WINDOW_AND_FILES, MSG_SET_WINDOW_AND_FILES_STR, 0},
    {MSG_SET_USE_OWN_SCREEN, MSG_SET_USE_OWN_SCREEN_STR, TG_GUI_SET_OWN_SCREEN},
    {MSG_SET_PUBLIC_SCREEN, MSG_SET_PUBLIC_SCREEN_STR, TG_GUI_SET_PUBSCREEN},
    {MSG_SET_DOWNLOAD_DRAWER, MSG_SET_DOWNLOAD_DRAWER_STR, TG_GUI_SET_DOWNLOAD},
    {MSG_SET_MEDIA_PLAYER, MSG_SET_MEDIA_PLAYER_STR, TG_GUI_SET_PLAYER},
    {MSG_SET_LANGUAGE, MSG_SET_LANGUAGE_STR, TG_GUI_SET_LANGUAGE},
    {MSG_SET_CHARACTERS, MSG_SET_CHARACTERS_STR, TG_GUI_SET_CHARSET},
    {MSG_SET_CHECK_FOR_UPDATES, MSG_SET_CHECK_FOR_UPDATES_STR, TG_GUI_SET_UPDATES},
    {MSG_SET_INSTALL_UPDATES_BY_THEMSELVES, MSG_SET_INSTALL_UPDATES_BY_THEMSELVES_STR, TG_GUI_SET_UPDATE_AUTO},
    {MSG_SET_AREXX, MSG_SET_AREXX_STR, 0},
    {MSG_SET_AREXX_PORT, MSG_SET_AREXX_PORT_STR, TG_GUI_SET_AREXX_PORT},
    {MSG_SET_SCRIPTS_MAY_SEND_MESSAGES, MSG_SET_SCRIPTS_MAY_SEND_MESSAGES_STR, TG_GUI_SET_AREXX_SEND},
    {MSG_SET_SCRIPT_FOR_NEW_MESSAGES, MSG_SET_SCRIPT_FOR_NEW_MESSAGES_STR, TG_GUI_SET_AREXX_NEWS},
    {MSG_SET_SCRIPT_AT_START, MSG_SET_SCRIPT_AT_START_STR, TG_GUI_SET_AREXX_START},
    {MSG_SET_SCRIPT_OFFLINE, MSG_SET_SCRIPT_OFFLINE_STR, TG_GUI_SET_AREXX_OFFLINE},
    {MSG_SET_SCRIPT_BACK_ONLINE, MSG_SET_SCRIPT_BACK_ONLINE_STR, TG_GUI_SET_AREXX_ONLINE},
    {MSG_SET_SCRIPT_AT_QUIT, MSG_SET_SCRIPT_AT_QUIT_STR, TG_GUI_SET_AREXX_QUIT},
};
#define TG_GUI_SETTINGS_LINES \
    ((int)(sizeof(tg_gui_settings_table) / sizeof(tg_gui_settings_table[0])))

int tg_gui_settings_lines(void)
{
    return TG_GUI_SETTINGS_LINES;
}

int tg_gui_settings_line_id(int line)
{
    return line >= 0 && line < TG_GUI_SETTINGS_LINES
               ? tg_gui_settings_table[line].id : 0;
}

const char *tg_gui_settings_line_label(int line)
{
    return line >= 0 && line < TG_GUI_SETTINGS_LINES
               ? tg_str(tg_gui_settings_table[line].msg,
                        tg_gui_settings_table[line].label)
               : "";
}

int tg_gui_settings_kind(int id)
{
    switch (id) {
    case TG_GUI_SET_NOTIFY:
    case TG_GUI_SET_QUIET:
    case TG_GUI_SET_DITHER:
    case TG_GUI_SET_CACHE:
    case TG_GUI_SET_CHARSET:
    case TG_GUI_SET_SKIN:
    case TG_GUI_SET_PUBSCREEN:
        return TG_GUI_SET_KIND_CHOICE;
    case TG_GUI_SET_SOUND_FILE:
    case TG_GUI_SET_CHIME:
    case TG_GUI_SET_CACHE_CLEAR:
    case TG_GUI_SET_DOWNLOAD:
    case TG_GUI_SET_PLAYER:
    case TG_GUI_SET_AREXX_NEWS:
    case TG_GUI_SET_AREXX_START:
    case TG_GUI_SET_AREXX_QUIT:
    case TG_GUI_SET_AREXX_ONLINE:
    case TG_GUI_SET_AREXX_OFFLINE:
    case TG_GUI_SET_LANGUAGE:
    case TG_GUI_SET_FONT:
    case TG_GUI_SET_CYR_FONT:
    case TG_GUI_SET_BACKDROP:
    case TG_GUI_SET_KEYS:
        return TG_GUI_SET_KIND_ACTION;
    case 0:
        return TG_GUI_SET_KIND_HEADING;
    default:
        return TG_GUI_SET_KIND_SWITCH;
    }
}

int tg_gui_settings_disabled(const tg_gui_state *state, int id)
{
    if (state == 0) {
        return 1;
    }
    return (id == TG_GUI_SET_EMOTICONS && !state->emoji_enabled) ||
           (id == TG_GUI_SET_QUIET && !state->notify_beep) ||
           (id == TG_GUI_SET_STICKERS && !state->inline_photos) ||
           (id == TG_GUI_SET_AREXX_SEND && !state->arexx_port) ||
           (id == TG_GUI_SET_AREXX_NEWS && !state->arexx_port) ||
           (TG_GUI_SET_AREXX_EVENT(id) >= 0 && !state->arexx_port) ||
           (id == TG_GUI_SET_UPDATES && !state->update_can) ||
           (id == TG_GUI_SET_LANGUAGE && !state->update_can) ||
           (id == TG_GUI_SET_CYR_KEYS && state->cyr_font_name[0] == '\0') ||
           (id == TG_GUI_SET_PUBSCREEN && state->settings_own_screen) ||
           (id == TG_GUI_SET_UPDATE_AUTO &&
            (!state->update_can || !state->update_check));
}

/* The last part of a path: what follows the last ':' or '/'. */
static const char *tg_gui_settings_leaf(const char *path)
{
    const char *leaf = path;
    const char *p;

    for (p = path; *p != '\0'; ++p) {
        if ((*p == '/' || *p == ':') && p[1] != '\0') {
            leaf = p + 1;
        }
    }
    return leaf;
}

void tg_gui_settings_value(const tg_gui_state *state, int id, char *out,
                           unsigned long out_size)
{
    const char *text = "";
    char quiet_text[24];
    int on = -1;

    if (out == 0 || out_size == 0UL) {
        return;
    }
    out[0] = '\0';
    if (state == 0) {
        return;
    }
    switch (id) {
    case TG_GUI_SET_NOTIFY:
        text = state->notify_mode == TG_GUI_NOTIFY_OFF
                   ? TG_STR(MSG_SETV_OFF)
                   : state->notify_mode == TG_GUI_NOTIFY_TITLE
                         ? TG_STR(MSG_SETV_COUNT_TITLE)
                         : state->notify_mode == TG_GUI_NOTIFY_POPUP
                               ? TG_STR(MSG_SETV_COUNT_POPUP)
                               : TG_STR(MSG_SETV_POPUP_TEXT);
        break;
    case TG_GUI_SET_QUIET:
        /* Any number the file holds, as it is; the line steps through
           off, 5, 10, 30 seconds and a minute. */
        if (state->notify_quiet == 0UL) {
            text = TG_STR(MSG_SETV_OFF);
        } else if (state->notify_quiet == 60UL) {
            text = TG_STR(MSG_SETV_1_MINUTE);
        } else {
            tg_locale_format(quiet_text, sizeof(quiet_text),
                             TG_STR(MSG_SETV_SECONDS),
                    state->notify_quiet > TG_NOTIFY_QUIET_MAX
                        ? TG_NOTIFY_QUIET_MAX : state->notify_quiet);
            text = quiet_text;
        }
        break;
    case TG_GUI_SET_DITHER:
        text = state->photo_dither == TG_GUI_PHOTO_DITHER_LIGHT
                   ? TG_STR(MSG_SETV_LIGHT)
                   : state->photo_dither == TG_GUI_PHOTO_DITHER_OFF
                         ? TG_STR(MSG_SETV_OFF) : TG_STR(MSG_SETV_FULL);
        break;
    case TG_GUI_SET_CACHE:
#if defined(TG_GUI_DEVICES_APART)
        if (state->photo_cache_limit_mb != TG_GUI_PHOTO_CACHE_UNLIMITED_MB) {
            sprintf(quiet_text, "< %lu MB >",
                    state->photo_cache_limit_mb % 1000UL);
            text = quiet_text;
            break;
        }
#endif
        text = state->photo_cache_limit_mb == 10UL
                   ? "< 10 MB >"
                   : state->photo_cache_limit_mb == 200UL
                         ? "< 200 MB >"
                         : state->photo_cache_limit_mb ==
                                   TG_GUI_PHOTO_CACHE_UNLIMITED_MB
                               ? TG_STR(MSG_SETV_UNLIMITED) : "< 50 MB >";
        break;
    case TG_GUI_SET_SOUND_FILE:
        text = state->notify_sound[0] != '\0'
                   ? tg_gui_settings_leaf(state->notify_sound)
                   : TG_STR(MSG_SETV_BUILTIN_CHIME);
        break;
    case TG_GUI_SET_DOWNLOAD:
        text = state->settings_download;
        break;
    case TG_GUI_SET_PLAYER:
        text = state->video_player[0] != '\0'
                   ? tg_gui_settings_leaf(state->video_player)
                   : TG_STR(MSG_SETV_WORKBENCH);
        break;
    case TG_GUI_SET_AREXX_NEWS:
        text = state->arexx_news[0] != '\0'
                   ? tg_gui_settings_leaf(state->arexx_news)
                   : TG_STR(MSG_SETV_NO_SCRIPT);
        break;
    case TG_GUI_SET_AREXX_START:
    case TG_GUI_SET_AREXX_QUIT:
    case TG_GUI_SET_AREXX_ONLINE:
    case TG_GUI_SET_AREXX_OFFLINE:
        text = state->arexx_event[TG_GUI_SET_AREXX_EVENT(id)];
        text = text[0] != '\0' ? tg_gui_settings_leaf(text)
                               : TG_STR(MSG_SETV_NO_SCRIPT);
        break;
    case TG_GUI_SET_BACKDROP:
        text = state->backdrop[0] != '\0'
                   ? tg_gui_settings_leaf(state->backdrop)
                   : TG_STR(MSG_SETV_NO_BACKGROUND);
        break;
    case TG_GUI_SET_KEYS:
        if (state->menu_keys > 0) {
            tg_locale_format(out, out_size, TG_STR(MSG_SETV_KEYS_CHANGED),
                             state->menu_keys);
            return;
        }
        text = TG_STR(MSG_SETV_KEYS_STANDARD);
        break;
    case TG_GUI_SET_LANGUAGE:
        /* the catalog in use: Amigram speaks it from start to quit */
        text = tg_locale_language()[0] != '\0' ? tg_locale_language()
                                                 : TG_STR(MSG_SETV_ENGLISH);
        break;
    case TG_GUI_SET_CHARSET:
        /* What the file asks for; "automatic" names the set in use (the
           system's, the catalog's or Latin-1). A choice made now is used
           from the next start, so the set in use may differ from it. */
        if (state->charset_choice < 0) {
            tg_locale_format(out, out_size, TG_STR(MSG_SETV_CHARSET_AUTO),
                             tg_charset_name(tg_charset_current()));
        } else {
            tg_locale_format(out, out_size, "< %s >",
                             tg_charset_name(state->charset_choice));
        }
        return;
    case TG_GUI_SET_SKIN: {
        /* a built-in by its name, a file of Skins/ without ".skin" */
        int k = tg_gui_skin_builtin_index(state->skin);
        char name[40];
        unsigned long n;

        tg_gui_copy(name, sizeof(name),
                    k >= 0 ? tg_gui_skin_builtin_name(k)
                    : state->skin[0] != '\0' ? state->skin
                                             : tg_gui_skin_builtin_name(0));
        n = (unsigned long)strlen(name);
        if (n > 5UL && strcmp(name + n - 5UL, ".skin") == 0) {
            name[n - 5UL] = '\0';
        }
        tg_locale_format(out, out_size, "< %s >", name);
        return;
    }
    case TG_GUI_SET_FONT:
        if (state->font_name[0] == '\0' || state->font_size <= 0) {
            text = TG_STR(MSG_SETV_SCREEN_FONT);
        } else {
            char name[40];
            unsigned long n;

            tg_gui_copy(name, sizeof(name), state->font_name);
            n = (unsigned long)strlen(name);
            if (n > 5UL && strcmp(name + n - 5UL, ".font") == 0) {
                name[n - 5UL] = '\0';
            }
            tg_locale_format(out, out_size, "%s %d", name, state->font_size);
            return;
        }
        break;
    case TG_GUI_SET_BEEP: on = state->notify_beep; break;
    case TG_GUI_SET_INLINE: on = state->inline_photos; break;
    case TG_GUI_SET_FULLSIZE: on = state->photo_full_size; break;
    case TG_GUI_SET_EMOJI: on = state->emoji_enabled; break;
    case TG_GUI_SET_EMOTICONS: on = state->emoticon_replace; break;
    case TG_GUI_SET_MARKDOWN: on = state->markdown; break;
    case TG_GUI_SET_PREVIEWS: on = state->list_previews; break;
    case TG_GUI_SET_TYPING: on = state->typing_send; break;
    case TG_GUI_SET_CYR_KEYS:
        on = state->cyr_keys && state->cyr_font_name[0] != '\0';
        break;
    case TG_GUI_SET_CYR_FONT:
        if (state->cyr_font_name[0] == '\0') {
            text = TG_STR(MSG_SETV_LATIN_LETTERS);
        } else {
            char name[40];
            unsigned long n;

            tg_gui_copy(name, sizeof(name), state->cyr_font_name);
            n = (unsigned long)strlen(name);
            if (n > 5UL && strcmp(name + n - 5UL, ".font") == 0) {
                name[n - 5UL] = '\0';
            }
            tg_locale_format(out, out_size, "%s", name);
            return;
        }
        break;
    case TG_GUI_SET_STICKERS:
        on = state->sticker_can && state->stickers;
        break;
    case TG_GUI_SET_AVATARS: on = state->avatars_enabled; break;
    case TG_GUI_SET_OWN_SCREEN: on = state->settings_own_screen; break;
    case TG_GUI_SET_PUBSCREEN:
        tg_locale_format(out, out_size, "< %s >",
                         state->pub_screen[0] != '\0'
                             ? state->pub_screen
                             : TG_STR(MSG_SETV_DEFAULT_SCREEN));
        return;
    case TG_GUI_SET_AREXX_PORT: on = state->arexx_port; break;
    case TG_GUI_SET_AREXX_SEND: on = state->arexx_send; break;
    case TG_GUI_SET_UPDATES:
        on = state->update_can && state->update_check;
        break;
    case TG_GUI_SET_UPDATE_AUTO:
        on = state->update_can && state->update_check && state->update_auto;
        break;
    default: break;
    }
    if (on >= 0) {
        text = on ? "[x]" : "[ ]";
    }
    tg_gui_copy(out, out_size, text);
}

static int tg_gui_settings_first_line(void)
{
    int i;

    for (i = 0; i < TG_GUI_SETTINGS_LINES; ++i) {
        if (tg_gui_settings_table[i].id != 0) {
            return i;
        }
    }
    return 0;
}

void tg_gui_settings_show(tg_gui_state *state, int open)
{
    if (state == 0) {
        return;
    }
    state->settings_open = open ? 1 : 0;
    state->settings_scroll = 0;
    if (open) {
        state->charset_choice = tg_locale_charset_choice();
    }
    state->settings_sel = tg_gui_settings_first_line();
    state->set_rows = 0;
    state->set_close_w = 0;
}

int tg_gui_settings_selected(const tg_gui_state *state)
{
    if (state == 0 || !state->settings_open) {
        return 0;
    }
    return tg_gui_settings_line_id(state->settings_sel);
}

int tg_gui_settings_move(tg_gui_state *state, int delta)
{
    int at;

    if (state == 0 || !state->settings_open || delta == 0) {
        return 0;
    }
    at = state->settings_sel;
    for (;;) {
        at += delta > 0 ? 1 : -1;
        if (at < 0 || at >= TG_GUI_SETTINGS_LINES) {
            return 0; /* nothing further that way */
        }
        if (tg_gui_settings_table[at].id != 0) {
            state->settings_sel = at;
            return 1;
        }
    }
}

int tg_gui_settings_page(tg_gui_state *state, int dir)
{
    int rows;
    int max_scroll;
    int scroll;
    int at;

    if (state == 0 || !state->settings_open || state->set_rows <= 0) {
        return 0;
    }
    rows = state->set_rows;
    max_scroll = TG_GUI_SETTINGS_LINES - rows;
    if (max_scroll <= 0) {
        return 0;
    }
    scroll = state->settings_scroll + (dir > 0 ? rows : -rows);
    if (scroll < 0) {
        scroll = 0;
    }
    if (scroll > max_scroll) {
        scroll = max_scroll;
    }
    if (scroll == state->settings_scroll) {
        return 0;
    }
    state->settings_scroll = scroll;
    /* The selection comes along: the first line of the page that is one. */
    for (at = scroll; at < scroll + rows && at < TG_GUI_SETTINGS_LINES;
         ++at) {
        if (tg_gui_settings_table[at].id != 0) {
            state->settings_sel = at;
            break;
        }
    }
    return 1;
}

int tg_gui_settings_hit(const tg_gui_state *state, int x, int y)
{
    int line;

    if (state == 0 || !state->settings_open || state->set_row_h <= 0) {
        return TG_GUI_SET_HIT_OUTSIDE;
    }
    if (x < state->set_x || x >= state->set_x + state->set_w) {
        return TG_GUI_SET_HIT_OUTSIDE;
    }
    if (y < state->set_y) {
        if (state->set_close_w > 0 && x >= state->set_close_x &&
            x < state->set_close_x + state->set_close_w) {
            return TG_GUI_SET_HIT_CLOSE;
        }
        return TG_GUI_SET_HIT_UP;
    }
    if (y >= state->set_hint_y) {
        return TG_GUI_SET_HIT_DOWN;
    }
    line = state->settings_scroll + (y - state->set_y) / state->set_row_h;
    if (line < 0 || line >= TG_GUI_SETTINGS_LINES ||
        line >= state->settings_scroll + state->set_rows ||
        tg_gui_settings_table[line].id == 0) {
        return TG_GUI_SET_HIT_NOTHING;
    }
    return line;
}

/* The panel takes the place of the chat, from the top of the window to the
   status bar: a title row, the lines, a hint row. When the lines do not all
   fit they scroll with the selection; the title and hint rows then say
   there is more, and a press on them moves a page. */
static void tg_gui_paint_settings(const tg_gui_state *state,
                                  tg_gui_backend *backend, int sidebar_w,
                                  int width, int content_h)
{
    tg_gui_state *st = (tg_gui_state *)state;
    const char *title = TG_STR(MSG_SET_TITLE);
    char value[TG_GUI_NAME_MAX];
    int rh = tg_gui_native_line_height(backend) + 4;
    int x0 = sidebar_w;
    int w = width - sidebar_w;
    int left = x0 + 12;
    int right = x0 + w - 12;
    int lines_y = rh + 6;
    int hint_y = content_h - rh - 2;
    int rows;
    int max_scroll;
    int i;
    const char *hint;

    if (w < 80 || hint_y - lines_y < rh) {
        return; /* no room: the chat stays, ESC still closes the panel */
    }
    backend->fill_rect(backend, TG_GUI_PEN_WINDOW,
                       tg_gui_make_rect(x0, 0, w, content_h));
    rows = (hint_y - lines_y) / rh;
    if (rows > TG_GUI_SETTINGS_LINES) {
        rows = TG_GUI_SETTINGS_LINES;
    }
    max_scroll = TG_GUI_SETTINGS_LINES - rows;
    /* The selected line stays in view, with its heading when that is the
       line just above it. */
    if (st->settings_sel < st->settings_scroll) {
        st->settings_scroll = st->settings_sel;
        if (st->settings_scroll > 0 &&
            tg_gui_settings_table[st->settings_scroll - 1].id == 0) {
            --st->settings_scroll;
        }
    }
    if (st->settings_sel >= st->settings_scroll + rows) {
        st->settings_scroll = st->settings_sel - rows + 1;
    }
    if (st->settings_scroll > max_scroll) {
        st->settings_scroll = max_scroll;
    }
    if (st->settings_scroll < 0) {
        st->settings_scroll = 0;
    }
    st->set_x = x0;
    st->set_w = w;
    st->set_y = lines_y;
    st->set_row_h = rh;
    st->set_rows = rows;
    st->set_hint_y = hint_y;

    backend->draw_text(backend, TG_GUI_PEN_TEXT, left,
                       tg_gui_navigation_baseline(backend, 2, rh), title,
                       (unsigned long)strlen(title));
    {
        /* The way out for the mouse: a button at the right of the title. */
        const char *close_label = TG_STR(MSG_SET_CLOSE);
        const char *above = TG_STR(MSG_SET_MORE_ABOVE);
        unsigned long cn = (unsigned long)strlen(close_label);
        int cw = backend->text_width(backend, close_label, cn) + 16;
        int cx = right - cw;

        st->set_close_x = cx;
        st->set_close_w = cw;
        backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                           tg_gui_make_rect(cx, 1, cw, rh));
        backend->draw_text(backend, TG_GUI_PEN_ACCENT_TEXT, cx + 8,
                           tg_gui_navigation_baseline(backend, 1, rh),
                           close_label, cn);
        if (st->settings_scroll > 0) {
            unsigned long n = (unsigned long)strlen(above);

            backend->draw_text(backend, TG_GUI_PEN_TEXT_DIM,
                               cx - 10 -
                                   backend->text_width(backend, above, n),
                               tg_gui_navigation_baseline(backend, 2, rh),
                               above, n);
        }
    }
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(x0 + 6, rh + 2, w - 12, 1));

    for (i = 0; i < rows; ++i) {
        int line = st->settings_scroll + i;
        int y = lines_y + i * rh;
        int id;
        int base;
        int pen;
        const char *label;

        if (line >= TG_GUI_SETTINGS_LINES) {
            break;
        }
        id = tg_gui_settings_table[line].id;
        label = tg_str(tg_gui_settings_table[line].msg,
                       tg_gui_settings_table[line].label);
        base = tg_gui_navigation_baseline(backend, y, rh);
        if (id == 0) {
            backend->draw_text(backend, TG_GUI_PEN_LINK, left, base, label,
                               (unsigned long)strlen(label));
            continue;
        }
        pen = tg_gui_settings_disabled(state, id) ? TG_GUI_PEN_TEXT_DIM
                                                  : TG_GUI_PEN_TEXT;
        if (line == st->settings_sel) {
            backend->fill_rect(backend, TG_GUI_PEN_ACCENT,
                               tg_gui_make_rect(x0 + 6, y, w - 12, rh));
            pen = TG_GUI_PEN_ACCENT_TEXT;
        }
        tg_gui_settings_value(state, id, value, sizeof(value));
        {
            unsigned long vn = (unsigned long)strlen(value);
            int vw = backend->text_width(backend, value, vn);
            int vx = right - 4 - vw;
            int label_x = left + 10;

            /* The value keeps its place at the right; a long one (a drawer's
               path) gives way to the label and is cut at its left. */
            if (vx < label_x + 40) {
                vx = label_x + 40;
            }
            tg_gui_draw_clipped(backend, pen, label_x, base, label,
                                vx - 8 - label_x);
            if (vn > 0UL) {
                tg_gui_draw_clipped(backend, pen, vx, base, value,
                                    right - 4 - vx);
            }
        }
    }
    hint = st->settings_scroll < max_scroll
               ? TG_STR(MSG_SET_MORE_BELOW)
               : TG_STR(MSG_SET_KEYS);
    backend->fill_rect(backend, TG_GUI_PEN_SURFACE,
                       tg_gui_make_rect(x0 + 6, hint_y, w - 12, 1));
    tg_gui_draw_clipped(backend, TG_GUI_PEN_TEXT_DIM, left,
                        tg_gui_navigation_baseline(backend, hint_y + 2, rh),
                        hint, w - 24);
}

void tg_gui_paint(const tg_gui_state *state, tg_gui_backend *backend)
{
    int width;
    int height;
    int lh;
    int sidebar_w;
    int status_h;
    int content_h;

    if (state == 0 || backend == 0) {
        return;
    }
    if (state->mode != TG_GUI_MODE_CHAT) {
        tg_gui_paint_login(state, backend);
        return;
    }
    width = backend->width(backend);
    height = backend->height(backend);
    lh = backend->line_height(backend);
    if (width <= 0 || height <= 0 || lh <= 0) {
        return;
    }

    status_h = lh + 6;
    content_h = height - status_h;
    /* Below ~280px there is no room for both a 120px list and a usable
       conversation, so just split a third; above it, 36% clamped to [120,
       width-160]. */
    sidebar_w = tg_gui_sidebar_w(width);

    /* No leading full-window clear: tg_gui_paint_sidebar, tg_gui_paint_main and
       the status bar below each fill their own region, so they tile the whole
       window. This avoids the full-window flash that was visible as a constant
       refresh on slow OS3 planar displays. */
    if (!tg_gui_first_paint_logged) {
        tg_gui_log("chat paint: sidebar");
    }
    ((tg_gui_state *)state)->nav_lh = tg_gui_native_line_height(backend);
    tg_gui_paint_sidebar(state, backend, sidebar_w, content_h, state->nav_lh);
    if (!tg_gui_first_paint_logged) {
        tg_gui_log("chat paint: main");
    }
    tg_gui_paint_main(state, backend, sidebar_w, width, content_h, lh);
    if (state->settings_open) {
        tg_gui_paint_settings(state, backend, sidebar_w, width, content_h);
    }

    if (!tg_gui_first_paint_logged) {
        tg_gui_log("chat paint: status");
    }
    tg_gui_paint_status_strip(state, backend, width, content_h, status_h, lh);
    /* Drawn last so it overlays the transcript/status; part of the off-screen
       render, so the double-buffer blit carries it and a repaint with
       ctx_visible==0 cleanly removes it. */
    tg_gui_paint_context_menu(state, backend);
    if (!tg_gui_first_paint_logged) {
        tg_gui_log("chat paint: done");
        tg_gui_first_paint_logged = 1;
    }
}

/* --- Recording backend for the self-test ------------------------------- */

typedef struct tg_gui_record {
    int width;
    int height;
    int line_h;
    int ascent;
    int font_h;
    int first_text_x;
    int first_text_y;
    tg_gui_rect first_avatar;
    tg_gui_rect second_avatar;
    tg_gui_rect last_avatar;
    int last_avatar_color; /* colour index of the last avatar fill */
    const char *watch_text[5];
    int watch_y[5];
    int watch_x[5];
    int watch_hits[5];
    tg_gui_rect last_surface;     /* the latest fill in the bubble pen */
    tg_gui_rect last_white;       /* the latest fill in the BADGE_TEXT pen */
    tg_gui_rect watch_surface[5]; /* ...as it stood when the text was drawn */
    const tg_gui_state *link_state;
    const char *link_text;
    unsigned long link_chars;
    int link_msg;
    int link_bad_hits;
    int avatar_images;
    unsigned long want_avatar_lo; /* a peer whose picture must be asked */
    int saw_avatar_lo;
    int fills;
    int avatars;
    int photos;
    int photo_decodes;
    int photo_size_changed;
    unsigned long photo_cache_hi;
    unsigned long photo_cache_lo;
    int photo_last_w;
    int photo_last_h;
    int texts;
    int glyphs; /* emoji glyph cells drawn through glyph_image */
    tg_gui_rect popup_rects[3];
    int popup_count;
    int popup_pending;
    int popup_frames;
    int min_x;
    int min_y;
    int max_x;
    int max_y;
    int read_marks; /* set when a fill in the READ pen (the read double-check) drew */
    int thin_dim_fills; /* 1-pixel lines in the TEXT_DIM pen (frames, rules) */
    const char *forbidden; /* a string that must NEVER be drawn (e.g. a password) */
    int forbidden_hits;    /* how many draw_text calls contained `forbidden` */
} tg_gui_record;

#if !defined(TG_NO_SELFTEST)

/* One scratch state for the self-test blocks below. Each block used to keep a
   copy of its own, on the stack or static: on a 64-bit build the struct is
   over half a megabyte, so two of them on the stack (this frame under
   tg_app_run's) overran the 1 MB AmigaOS stack on AROS ARM, and every static
   one costs the 68k package a quarter megabyte of BSS. The blocks run one
   after another and each starts from zero, so one object serves them all. */
static tg_gui_state tg_gui_test_scratch;

tg_gui_state *tg_gui_test_scratch_state(void)
{
    memset(&tg_gui_test_scratch, 0, sizeof(tg_gui_test_scratch));
    return &tg_gui_test_scratch;
}

static int tg_gui_rec_width(tg_gui_backend *backend)
{
    return ((tg_gui_record *)backend->context)->width;
}

static int tg_gui_rec_height(tg_gui_backend *backend)
{
    return ((tg_gui_record *)backend->context)->height;
}

static int tg_gui_rec_line_height(tg_gui_backend *backend)
{
    int h = ((tg_gui_record *)backend->context)->line_h;

    return h > 0 ? h : 10;
}

static int tg_gui_rec_ascent(tg_gui_backend *backend)
{
    return ((tg_gui_record *)backend->context)->ascent;
}

static int tg_gui_rec_font_height(tg_gui_backend *backend)
{
    return ((tg_gui_record *)backend->context)->font_h;
}

#define TG_GUI_REC_EMOJI_CELL 12
static int tg_gui_rec_glyph(tg_gui_backend *backend, unsigned long index,
                            int x, int y_top, int size)
{
    tg_gui_record *record = (tg_gui_record *)backend->context;

    (void)index; (void)x; (void)y_top; (void)size;
    record->glyphs += 1;
    return 1;
}

static int tg_gui_rec_text_width(tg_gui_backend *backend, const char *text,
                                 unsigned long length)
{
    unsigned long i;
    int w = 0;

    (void)backend;
    for (i = 0UL; i < length; ) {
        if (tg_gui_emoji_pair_at(text, length, i, 0)) {
            w += TG_GUI_REC_EMOJI_CELL;
            i += 2UL;
        } else {
            w += 6;
            i += 1UL;
        }
    }
    return w;
}


static void tg_gui_rec_track(tg_gui_record *record, int x, int y)
{
    if (x < record->min_x) {
        record->min_x = x;
    }
    if (y < record->min_y) {
        record->min_y = y;
    }
    if (x > record->max_x) {
        record->max_x = x;
    }
    if (y > record->max_y) {
        record->max_y = y;
    }
}

static void tg_gui_rec_fill(tg_gui_backend *backend, int pen, tg_gui_rect rect)
{
    tg_gui_record *record;

    record = (tg_gui_record *)backend->context;
    record->fills += 1;
    if (record->popup_pending && record->popup_count <= 3) {
        tg_gui_rect p = record->popup_rects[record->popup_count - 1];

        if (p.x == rect.x && p.y == rect.y && p.w == rect.w && p.h == rect.h) {
            ++record->popup_frames;
        }
        record->popup_pending = 0;
    }
    /* The read double-check is the only thing drawn in the azure READ pen, so a
       fill in that pen proves the receipt mark rendered (its many tick segments
       just set the flag idempotently). */
    if (pen == TG_GUI_PEN_READ) {
        record->read_marks = 1;
    }
    if (pen == TG_GUI_PEN_BADGE_TEXT) {
        record->last_white = rect;
    }
    if (pen == TG_GUI_PEN_TEXT_DIM && (rect.w == 1 || rect.h == 1)) {
        record->thin_dim_fills += 1;
    }
    if (pen == TG_GUI_PEN_SURFACE) {
        tg_gui_rect *s = &record->last_surface;

        /* rows of one rounded shape join into the shape's own box */
        if (s->w > 0 && rect.y == s->y + s->h && rect.x < s->x + s->w &&
            rect.x + rect.w > s->x) {
            int right = (rect.x + rect.w > s->x + s->w) ? rect.x + rect.w
                                                        : s->x + s->w;

            if (rect.x < s->x) {
                s->x = rect.x;
            }
            s->w = right - s->x;
            s->h += rect.h;
        } else {
            *s = rect;
        }
    }
    tg_gui_rec_track(record, rect.x, rect.y);
    tg_gui_rec_track(record, rect.x + rect.w, rect.y + rect.h);
}

static void tg_gui_rec_popup(tg_gui_backend *backend, tg_gui_rect rect)
{
    tg_gui_record *record = (tg_gui_record *)backend->context;

    if (record->popup_count < 3) {
        record->popup_rects[record->popup_count] = rect;
    }
    ++record->popup_count;
    record->popup_pending = 1;
}

static void tg_gui_rec_avatar(tg_gui_backend *backend, int color_index,
                              tg_gui_rect rect)
{
    tg_gui_record *record;

    record = (tg_gui_record *)backend->context;
    if (record->avatars == 0) {
        record->first_avatar = rect;
    } else if (record->avatars == 1) {
        record->second_avatar = rect;
    }
    record->last_avatar = rect;
    record->last_avatar_color = color_index;
    record->avatars += 1;
    tg_gui_rec_track(record, rect.x, rect.y);
    tg_gui_rec_track(record, rect.x + rect.w, rect.y + rect.h);
}

static int tg_gui_rec_avatar_image(tg_gui_backend *backend,
                                   unsigned long peer_id_hi,
                                   unsigned long peer_id_lo, tg_gui_rect rect)
{
    tg_gui_record *record = (tg_gui_record *)backend->context;

    (void)peer_id_hi;
    if (record->want_avatar_lo != 0UL &&
        peer_id_lo == record->want_avatar_lo) {
        record->saw_avatar_lo = 1;
    }
    record->avatar_images += 1;
    tg_gui_rec_avatar(backend, 0, rect);
    return 1;
}

static int tg_gui_rec_photo(tg_gui_backend *backend,
                            unsigned long photo_id_hi,
                            unsigned long photo_id_lo,
                            unsigned long source_w,
                            unsigned long source_h,
                            tg_gui_rect rect,
                            tg_gui_rect clip)
{
    tg_gui_record *record;

    (void)photo_id_hi;
    (void)photo_id_lo;
    (void)source_w;
    (void)source_h;
    (void)clip;
    record = (tg_gui_record *)backend->context;
    record->photos += 1;
    if (record->photo_decodes == 0 ||
        record->photo_cache_hi != photo_id_hi ||
        record->photo_cache_lo != photo_id_lo) {
        record->photo_decodes += 1;
        record->photo_cache_hi = photo_id_hi;
        record->photo_cache_lo = photo_id_lo;
    } else if (record->photo_last_w != rect.w ||
               record->photo_last_h != rect.h) {
        record->photo_size_changed = 1;
    }
    record->photo_last_w = rect.w;
    record->photo_last_h = rect.h;
    tg_gui_rec_track(record, rect.x, rect.y);
    tg_gui_rec_track(record, rect.x + rect.w, rect.y + rect.h);
    return 1;
}

static void tg_gui_rec_text(tg_gui_backend *backend, int pen, int x,
                            int baseline, const char *text,
                            unsigned long length)
{
    tg_gui_record *record;
    int w;

    (void)pen;
    record = (tg_gui_record *)backend->context;
    if (record->texts == 0) {
        record->first_text_x = x;
        record->first_text_y = baseline;
    }
    record->texts += 1;
    if (record->link_text != 0 &&
        (pen == TG_GUI_PEN_LINK || pen == TG_GUI_PEN_READ)) {
        unsigned long i;

        /* Exercise the click path from the actual drawn glyph coordinates,
           including every continuation of a wrapped URL below its picture. */
        for (i = 0UL; i < length; ++i) {
            char url[TG_GUI_MSG_TEXT_MAX + 8];
            int px = x + backend->text_width(backend, text, i) + 3;
            int py = baseline - 2;
            long ch = tg_gui_transcript_char_at(
                record->link_state, backend, record->line_h,
                record->link_msg, px, py);

            if (record->link_chars >= strlen(record->link_text) ||
                text[i] != record->link_text[record->link_chars] ||
                tg_gui_hit_test(record->link_state, record->width,
                                 record->height, record->line_h, px, py) !=
                    TG_GUI_HIT_MESSAGE_BASE - record->link_msg ||
                !tg_gui_url_at(&record->link_state->messages[record->link_msg],
                                ch, url, sizeof(url)) ||
                strcmp(url, record->link_text) != 0) {
                ++record->link_bad_hits;
            }
            ++record->link_chars;
        }
    }
    for (w = 0; w < 5; ++w) {
        const char *watched = record->watch_text[w];

        if (watched != 0 && length == (unsigned long)strlen(watched) &&
            memcmp(text, watched, length) == 0) {
            record->watch_y[w] = baseline;
            record->watch_x[w] = x;
            record->watch_surface[w] = record->last_surface;
            ++record->watch_hits[w];
        }
    }
    /* The read receipt is no longer text -- it is drawn as ticks in the READ pen
       and counted in tg_gui_rec_fill. */
    /* Guard that a forbidden string (a masked password) never reaches draw. */
    if (record->forbidden != 0 && record->forbidden[0] != '\0' && text != 0) {
        unsigned long flen;

        flen = (unsigned long)strlen(record->forbidden);
        if (length >= flen) {
            unsigned long i;

            for (i = 0UL; i + flen <= length; ++i) {
                unsigned long j;

                for (j = 0UL; j < flen && text[i + j] == record->forbidden[j];
                     ++j) {
                }
                if (j == flen) {
                    record->forbidden_hits += 1;
                    break;
                }
            }
        }
    }
    tg_gui_rec_track(record, x, baseline);
    tg_gui_rec_track(record, x + (int)(length * 6UL), baseline);
}

/* The character-by-character wrap that tg_gui_wrap replaced, kept as the
   reference the self-test holds the fast one to. */
static int tg_gui_wrap_linear(tg_gui_backend *backend, const char *text,
                              int max_width, unsigned long *starts,
                              unsigned long *lengths, int max_lines)
{
    unsigned long total;
    unsigned long i;
    int line;

    total = (unsigned long)strlen(text);
    i = 0UL;
    line = 0;
    while (line < max_lines) {
        unsigned long line_start;
        unsigned long last_space;
        int have_space;
        unsigned long j;
        int hard_break;

        line_start = i;
        last_space = 0UL;
        have_space = 0;
        hard_break = 0;
        j = i;
        while (j < total) {
            if (text[j] == '\n') {
                hard_break = 1;
                break;
            }
            if (j > line_start &&
                tg_gui_marked_width(backend, text, line_start,
                                     j + 1UL) > max_width) {
                break;
            }
            if (text[j] == ' ') {
                last_space = j;
                have_space = 1;
            }
            ++j;
        }
        if (hard_break) {
            starts[line] = line_start;
            lengths[line] = j - line_start;
            ++line;
            i = j + 1UL;
            if (i >= total) {
                break;
            }
            continue;
        }
        if (j >= total) {
            starts[line] = line_start;
            lengths[line] = total - line_start;
            ++line;
            break;
        }
        if (have_space && last_space > line_start) {
            starts[line] = line_start;
            lengths[line] = last_space - line_start;
            i = last_space + 1UL;
        } else {
            if (j > line_start + 1UL &&
                tg_gui_emoji_pair_at(text, total, j - 1UL, 0)) {
                --j;
            }
            starts[line] = line_start;
            lengths[line] = j - line_start;
            i = j;
        }
        ++line;
    }
    return line;
}

/* The kept-height test's font: the wrap test's widths, except that an emoji
   pair measures as a long text emoticon while tg_gui_kept_test_emoji is 0,
   as the real backends do with the emoji off (wide enough to move the line
   breaks, which is when a kept height would go stale). */
static int tg_gui_kept_test_emoji = 1;
static unsigned long tg_gui_wrap_test_chars;

static int tg_gui_kept_test_width(tg_gui_backend *backend, const char *text,
                                  unsigned long length)
{
    unsigned long i;
    int w = 0;

    (void)backend;
    tg_gui_wrap_test_chars += length;
    for (i = 0UL; i < length;) {
        if (tg_gui_emoji_pair_at(text, length, i, 0)) {
            w += tg_gui_kept_test_emoji ? 16 : 96;
            i += 2UL;
        } else {
            w += 3 + (int)((unsigned char)text[i] % 7U);
            i += 1UL;
        }
    }
    return w;
}

/* A proportional font for the wrap comparison: 3 to 9 px a character, an
   emoji pair a 16 px cell. It counts the characters it was asked to measure,
   the cost that grows with them (TextLength and the emoji scan). */

static int tg_gui_wrap_test_width(tg_gui_backend *backend, const char *text,
                                  unsigned long length)
{
    unsigned long i;
    int w = 0;

    (void)backend;
    tg_gui_wrap_test_chars += length;
    for (i = 0UL; i < length;) {
        if (tg_gui_emoji_pair_at(text, length, i, 0)) {
            w += 16;
            i += 2UL;
        } else {
            w += 3 + (int)((unsigned char)text[i] % 7U);
            i += 1UL;
        }
    }
    return w;
}

typedef struct tg_gui_markup_record {
    char text[128];
    int styles[128];
    int pens[128];
    unsigned long length;
    int style;
} tg_gui_markup_record;

static void tg_gui_markup_test_style(tg_gui_backend *backend, int style)
{
    tg_gui_markup_record *record = (tg_gui_markup_record *)backend->context;

    record->style = style;
}

static void tg_gui_markup_test_draw(tg_gui_backend *backend, int pen, int x,
                                    int baseline, const char *text,
                                    unsigned long length)
{
    tg_gui_markup_record *record = (tg_gui_markup_record *)backend->context;
    unsigned long i;

    (void)x;
    (void)baseline;
    for (i = 0UL; i < length && record->length + 1UL < sizeof(record->text);
         ++i) {
        record->styles[record->length] = record->style;
        record->pens[record->length] = pen;
        record->text[record->length++] = text[i];
    }
    record->text[record->length] = '\0';
}

static int tg_gui_markup_self_test(void)
{
    static const char styled[] =
        "\034bold\034 \035italic\035 \036code\036 \037strike\037";
    static const char literal[] = "* _ ` ~ 2*3 ~/docs";
    tg_gui_backend backend;
    tg_gui_markup_record record;
    unsigned long i;
    int style;
    int plain;

    memset(&backend, 0, sizeof(backend));
    backend.context = &record;
    backend.text_width = tg_gui_rec_text_width;
    backend.draw_text = tg_gui_markup_test_draw;
    for (plain = 0; plain <= 1; ++plain) {
        memset(&record, 0, sizeof(record));
        backend.set_style = plain ? 0 : tg_gui_markup_test_style;
        style = 0;
        tg_gui_draw_markup(&backend, 0, 0, 0, 0, styled, 0UL,
                            (unsigned long)strlen(styled), &style);
        if (strcmp(record.text, "bold italic code strike") != 0 || style != 0) {
            puts("gui self-test: entity markers did not draw clean styled text");
            return 2;
        }
        for (i = 0UL; i < record.length; ++i) {
            int want = 0;

            if (!plain) {
                want = i < 4UL ? TG_GUI_STYLE_BOLD :
                       i >= 5UL && i < 11UL ? TG_GUI_STYLE_ITALIC :
                       i >= 12UL && i < 16UL ? TG_GUI_STYLE_CODE :
                       i >= 17UL ? TG_GUI_STYLE_STRIKE : 0;
            }
            if (record.styles[i] != want) {
                puts("gui self-test: entity text lost its painter style");
                return 2;
            }
        }
    }
    memset(&record, 0, sizeof(record));
    backend.set_style = tg_gui_markup_test_style;
    style = 0;
    tg_gui_draw_markup(&backend, 0, 0, 0, 0, literal, 0UL,
                        (unsigned long)strlen(literal), &style);
    if (strcmp(record.text, literal) != 0 || style != 0) {
        puts("gui self-test: literal punctuation was read as styling");
        return 2;
    }
    for (i = 0UL; i < record.length; ++i) {
        if (record.styles[i] != 0) {
            puts("gui self-test: literal punctuation switched painter style");
            return 2;
        }
    }
    {
        /* A spoiler is drawn with its own style until its message was
           clicked open; then it is text like the rest, and what else
           styles it stays (the bold here). */
        static const char hidden[] = "a \034\032hid\032\034 b";
        static tg_gui_message sm;
        int open;

        for (open = 0; open <= 1; ++open) {
            memset(&record, 0, sizeof(record));
            style = 0;
            tg_gui_spoilers_shown = open;
            tg_gui_draw_markup(&backend, 0, 0, 0, 0, hidden, 0UL,
                               (unsigned long)strlen(hidden), &style);
            tg_gui_spoilers_shown = 0;
            if (strcmp(record.text, "a hid b") != 0 || style != 0) {
                puts("gui self-test: a spoiler's markers were drawn");
                return 2;
            }
            for (i = 0UL; i < record.length; ++i) {
                int want = (i >= 2UL && i < 5UL)
                               ? (TG_GUI_STYLE_BOLD |
                                  (open ? 0 : TG_GUI_STYLE_SPOILER))
                               : 0;

                if (record.styles[i] != want) {
                    puts("gui self-test: a spoiler has the wrong style");
                    return 2;
                }
            }
        }
        /* The click that opens it: once, and only where there is one. */
        memset(&sm, 0, sizeof(sm));
        tg_gui_copy(sm.text, sizeof(sm.text), "a \032hid\032 b");
        if (tg_gui_message_reveal_spoiler(&sm) != 1 || !sm.spoiler_open ||
            tg_gui_message_reveal_spoiler(&sm) != 0) {
            puts("gui self-test: a spoiler does not open on its click");
            return 2;
        }
        memset(&sm, 0, sizeof(sm));
        tg_gui_copy(sm.text, sizeof(sm.text), "\034plain bold\034");
        if (tg_gui_message_reveal_spoiler(&sm) != 0 || sm.spoiler_open ||
            tg_gui_message_reveal_spoiler(0) != 0) {
            puts("gui self-test: a message without a spoiler opened one");
            return 2;
        }
        {
            /* A click on the words of a link with a text of its own gives
               the address its number names; next to them, nothing. */
            static const char linked[] =
                "see \030this page\030[1] \030now\030[2]\n\031[1] "
                "https://example.org/a\n[2] http://b.example/x";
            char url[64];
            char tiny[8];

            if (!tg_gui_link_note_at(linked, 6L, url, sizeof(url)) ||
                strcmp(url, "https://example.org/a") != 0 ||
                !tg_gui_link_note_at(linked, 4L, url, sizeof(url)) ||
                !tg_gui_link_note_at(linked, 15L, url, sizeof(url)) ||
                strcmp(url, "https://example.org/a") != 0 || /* its "[1]" */
                !tg_gui_link_note_at(linked, 20L, url, sizeof(url)) ||
                strcmp(url, "http://b.example/x") != 0 ||
                tg_gui_link_note_at(linked, 1L, url, sizeof(url)) ||
                tg_gui_link_note_at(linked, 18L, url, sizeof(url)) ||
                tg_gui_link_note_at(linked, 30L, url, sizeof(url)) ||
                tg_gui_link_note_at(linked, 6L, tiny, sizeof(tiny)) ||
                tiny[0] != '\0' ||
                tg_gui_link_note_at("plain words", 3L, url, sizeof(url)) ||
                tg_gui_link_note_at("a \030cut\030[1] off", 3L, url,
                                    sizeof(url)) ||
                tg_gui_link_note_at(0, 3L, url, sizeof(url))) {
                puts("gui self-test: the address of linked words is wrong");
                return 2;
            }
            memset(&sm, 0, sizeof(sm));
            tg_gui_copy(sm.text, sizeof(sm.text), linked);
            if (!tg_gui_url_at(&sm, 6L, url, sizeof(url)) ||
                strcmp(url, "https://example.org/a") != 0 ||
                !tg_gui_url_at(&sm, 40L, url, sizeof(url)) ||
                strcmp(url, "https://example.org/a") != 0) {
                puts("gui self-test: a click on linked words opens nothing");
                return 2;
            }
            /* the words are drawn underlined, the rest is not */
            memset(&record, 0, sizeof(record));
            style = 0;
            tg_gui_draw_markup(&backend, 0, 0, 0, 0, linked, 0UL,
                               (unsigned long)strlen(linked), &style);
            if (strncmp(record.text, "see this page[1] now[2]\n[1] ", 28U) !=
                    0 ||
                record.styles[0] != 0 ||
                record.styles[4] != TG_GUI_STYLE_UNDERLINE ||
                record.styles[12] != TG_GUI_STYLE_UNDERLINE ||
                record.styles[13] != 0 ||
                record.styles[17] != TG_GUI_STYLE_UNDERLINE ||
                (record.styles[24] & TG_GUI_STYLE_NOTE) == 0) {
                puts("gui self-test: linked words are not drawn as a link");
                return 2;
            }
            /* underlined words: underlined, in the text's pen, not the
               link's (pens 5 and 9 here) */
            memset(&record, 0, sizeof(record));
            style = 0;
            tg_gui_draw_markup(&backend, 5, 9, 0, 0, "a \027un\027 b", 0UL,
                               8UL, &style);
            if (strcmp(record.text, "a un b") != 0 || record.styles[0] != 0 ||
                record.styles[2] != TG_GUI_STYLE_UNDERLINE ||
                record.styles[3] != TG_GUI_STYLE_UNDERLINE ||
                record.styles[5] != 0 || record.pens[2] != 5 ||
                record.pens[3] != 5 || style != 0) {
                puts("gui self-test: underlined words drawn wrong");
                return 2;
            }
        }
        /* The text client and the plain copies print it between bars. */
        if (TG_TEXT_MARKER_ASCII(TG_TEXT_MARKER_SPOILER) != '|' ||
            TG_TEXT_MARKER_ASCII(TG_TEXT_MARKER_STRIKE) != '~' ||
            TG_TEXT_MARKER_ASCII(TG_TEXT_MARKER_BOLD) != '*' ||
            !TG_TEXT_IS_MARKER(TG_TEXT_MARKER_SPOILER) ||
            !TG_TEXT_IS_MARKER(TG_TEXT_MARKER_LINK) ||
            !TG_TEXT_IS_MARKER(TG_TEXT_MARKER_NOTE) ||
            !TG_TEXT_MARKER_SILENT(TG_TEXT_MARKER_LINK) ||
            !TG_TEXT_MARKER_SILENT(TG_TEXT_MARKER_NOTE) ||
            TG_TEXT_MARKER_SILENT(TG_TEXT_MARKER_SPOILER) ||
            TG_TEXT_MARKER_SILENT(TG_TEXT_MARKER_BOLD) ||
            !TG_TEXT_IS_MARKER(TG_TEXT_MARKER_UNDERLINE) ||
            !TG_TEXT_MARKER_SILENT(TG_TEXT_MARKER_UNDERLINE) ||
            TG_TEXT_IS_MARKER('\033') || TG_TEXT_IS_MARKER('\025') ||
            TG_TEXT_IS_MARKER(' ')) {
            puts("gui self-test: the spoiler's marker is not one");
            return 2;
        }
    }
    {
        const char *wrapped = "\034ab_cd\034";
        unsigned long starts[4];
        unsigned long lengths[4];
        int lines;
        int k;

        memset(&record, 0, sizeof(record));
        style = 0;
        lines = tg_gui_wrap(&backend, wrapped, 18, starts, lengths, 4);
        for (k = 0; k < lines; ++k) {
            tg_gui_draw_markup(&backend, 0, 0, 0, 0, wrapped, starts[k],
                                lengths[k], &style);
        }
        if (lines != 2 || strcmp(record.text, "ab_cd") != 0 || style != 0 ||
            tg_gui_marked_width(&backend, wrapped, 0UL, 7UL) != 30 ||
            tg_gui_marked_width(&backend, literal, 0UL,
                                 (unsigned long)strlen(literal)) !=
                (int)strlen(literal) * 6) {
            puts("gui self-test: marker width or wrapped style changed");
            return 2;
        }
        for (i = 0UL; i < record.length; ++i) {
            if (record.styles[i] != TG_GUI_STYLE_BOLD) {
                puts("gui self-test: wrapped entity lost its painter style");
                return 2;
            }
        }
    }
    {
        tg_gui_state *state = tg_gui_test_scratch_state();
        char got[64];

        strcpy(state->messages[0].text,
               "\034https://example.org/a*_`~\034");
        if (!tg_gui_url_at(&state->messages[0], 10L, got, sizeof(got)) ||
            strcmp(got, "https://example.org/a*_`~") != 0) {
            puts("gui self-test: URL export changed literal punctuation");
            return 2;
        }
        /* The first address of a message, the one its preview is for. */
        strcpy(state->messages[0].text,
               "leggi (qui) e poi\n[Link: Sito - Titolo]\n"
               "https://example.org/uno www.example.org/due");
        if (!tg_gui_first_url(&state->messages[0], got, sizeof(got)) ||
            strcmp(got, "https://example.org/uno") != 0) {
            printf("gui self-test: first URL is \"%s\"\n", got);
            return 2;
        }
        strcpy(state->messages[0].text, "nessun indirizzo qui");
        if (tg_gui_first_url(&state->messages[0], got, sizeof(got))) {
            puts("gui self-test: found an address in plain words");
            return 2;
        }
    }
    return 0;
}

static int tg_gui_plain_text_self_test(void)
{
    static const char source[] =
        "\034*\034 \035_\035 \036`\036 \037~\037 \x80!";
    static const char plain[] = "* _ ` ~ \x80!";
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_backend backend;
    tg_gui_markup_record record;
    char got[64];
    char want[64];
    char head[32];

    /* The composer and plain GUI rows keep the emoji pair. */
    tg_gui_strip_markers(got, sizeof(got), source);
    if (strcmp(got, plain) != 0) {
        puts("gui self-test: plain GUI copy retained a marker");
        return 2;
    }
    strcpy(got, source);
    tg_gui_strip_markers(got, sizeof(got), got);
    if (strcmp(got, plain) != 0) {
        puts("gui self-test: in-place plain GUI copy retained a marker");
        return 2;
    }
    strcpy(got, "\030qui\030[1] e \034la\034 [2]\n\031[1] https://a.b");
    tg_gui_strip_to_line(got, sizeof(got), got);
    if (strcmp(got, "qui e la [2]") != 0) {
        puts("gui self-test: a line kept the number of a link");
        return 2;
    }
    strcpy(got, "\030qui\030[1] \031[1] https://a.b");
    tg_gui_strip_to_line(got, sizeof(got), got);
    if (strcmp(got, "qui") != 0) {
        puts("gui self-test: a line kept the address of a link");
        return 2;
    }
    strcpy(got, "chi: \032un \034gran\034 finale\032 [2]");
    tg_gui_strip_to_line(got, sizeof(got), got);
    if (strcmp(got, "chi: ** **** ****** [2]") != 0) {
        puts("gui self-test: a line gave a hidden text away");
        return 2;
    }
    tg_gui_strip_markers(got, 2UL, "\034\x80!");
    if (got[0] != '\0') {
        puts("gui self-test: plain GUI copy cut an emoji pair");
        return 2;
    }
    memset(&backend, 0, sizeof(backend));
    memset(&record, 0, sizeof(record));
    backend.context = &record;
    backend.text_width = tg_gui_rec_text_width;
    backend.draw_text = tg_gui_markup_test_draw;
    tg_gui_draw_clipped(&backend, 0, 0, 0, source, 1000);
    if (strcmp(record.text, plain) != 0) {
        puts("gui self-test: plain GUI painter received a marker");
        return 2;
    }
    /* The exact helper used by clipboard, requester and title exports. */
    sprintf(want, "* _ ` ~ %.16s", tg_gui_session_emoji_text(0UL));
    tg_gui_emoji_expand_pairs(got, sizeof(got), source);
    if (strcmp(got, want) != 0) {
        puts("gui self-test: clipboard export retained a marker");
        return 2;
    }
    state->notify_mode = TG_GUI_NOTIFY_POPUP_TEXT;
    strcpy(state->notify_last_name, "\034Chat\034");
    strcpy(state->notify_last_text, source);
    tg_gui_notify_popup_text(state, head, sizeof(head), got, sizeof(got));
    if (strcmp(head, "Chat") != 0 || strcmp(got, want) != 0) {
        puts("gui self-test: pop-up export retained a marker");
        return 2;
    }
    return 0;
}

static int tg_gui_notify_policy_self_test(void)
{
    static const struct {
        unsigned long kind;
        unsigned long mute;
        int peer_silent, choice, silent, out, open;
        unsigned long server_now, local_now, last;
        int ring;
    } cases[] = {
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 100UL, 100UL, 0UL, 1 },
        { TG_MTPROTO_PEER_CHAT_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_CHAT_CONSTRUCTOR, 0UL, 0, 2, 0, 0, 0, 100UL, 100UL, 0UL, 1 },
        { TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0, 2, 0, 0, 0, 100UL, 100UL, 0UL, 1 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 1, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_CHAT_CONSTRUCTOR, 0UL, 0, 1, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0, 1, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 101UL, 0, 0, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 99UL, 0, 0, 0, 0, 0, 100UL, 100UL, 0UL, 1 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 100UL, 0, 0, 0, 0, 0, 100UL, 100UL, 0UL, 1 },
        { TG_MTPROTO_PEER_CHAT_CONSTRUCTOR, 101UL, 0, 2, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 1, 0, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_CHAT_CONSTRUCTOR, 0UL, 1, 2, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 1, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_CHAT_CONSTRUCTOR, 0UL, 0, 2, 1, 0, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 1, 0, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 1, 100UL, 100UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 129UL, 129UL, 100UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 130UL, 130UL, 100UL, 1 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 131UL, 131UL, 100UL, 1 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 99UL, 99UL, 100UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 0UL, 0UL, 0UL, 0 },
        { 0UL, 0UL, 0, 2, 0, 0, 0, 100UL, 100UL, 0UL, 0 },
        /* A wrong local clock must not expire or extend a server mute. */
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 1500UL, 0, 0, 0, 0, 0, 1000UL, 2000UL, 0UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 1500UL, 0, 0, 0, 0, 0, 2000UL, 1000UL, 0UL, 1 },
        /* An offset correction must not shorten or prolong the local wait. */
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 2000UL, 129UL, 100UL, 0 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 50UL, 130UL, 100UL, 1 },
        { TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 0, 0, 0, 0, 0, 2000UL, 99UL, 100UL, 0 }
    };
    unsigned long i;

    for (i = 0UL; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (tg_gui_notify_should_ring(cases[i].kind, cases[i].mute,
                cases[i].peer_silent, cases[i].choice, cases[i].silent,
                cases[i].out, cases[i].open, cases[i].server_now,
                cases[i].local_now, cases[i].last, 30UL) !=
            cases[i].ring) {
            printf("gui self-test: ring policy case %lu failed\n", i);
            return 2;
        }
    }
    /* The pause is the user's: none rings at once, five seconds waits
       five, and a clock gone back still rings with no pause set. */
    if (!tg_gui_notify_should_ring(TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL,
            0, 0, 0, 0, 0, 100UL, 100UL, 100UL, 0UL) ||
        !tg_gui_notify_should_ring(TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL,
            0, 0, 0, 0, 0, 100UL, 90UL, 100UL, 0UL) ||
        tg_gui_notify_should_ring(TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL,
            0, 0, 0, 0, 0, 104UL, 104UL, 100UL, 5UL) ||
        !tg_gui_notify_should_ring(TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL,
            0, 0, 0, 0, 0, 105UL, 105UL, 100UL, 5UL) ||
        tg_gui_notify_should_ring(TG_MTPROTO_PEER_CHAT_CONSTRUCTOR, 0UL,
            0, 0, 0, 0, 0, 100UL, 100UL, 0UL, 0UL)) {
        puts("gui self-test: ring pause setting not followed");
        return 2;
    }
    return 0;
}

static int tg_gui_notify_override_self_test(void)
{
    const char *path = "tg-gui-chat-notify-self-test.tmp";
    tg_gui_notify_override value;
    tg_gui_notify_override read;
    FILE *file;
    unsigned long i;
    int failed;

    (void)remove(path);
    tg_gui_notify_override_get(path, 0UL, 1UL, &read);
    if (read.choice != TG_GUI_NOTIFY_DEFAULT || read.sound[0] != '\0') {
        puts("gui self-test: missing chat override is not default");
        return 2;
    }
    memset(&value, 0, sizeof(value));
    value.choice = TG_GUI_NOTIFY_MUTE;
    strcpy(value.sound, "Sounds/quiet chime.8svx");
    if (tg_gui_notify_override_set(path, 0x12345678UL, 0xabcdef01UL,
                                    &value) != 0) {
        puts("gui self-test: first chat override save failed");
        return 2;
    }
    failed = 0;
    tg_gui_notify_override_get(path, 0x12345678UL, 0xabcdef01UL, &read);
    failed |= read.choice != TG_GUI_NOTIFY_MUTE ||
              strcmp(read.sound, value.sound) != 0;
    value.choice = TG_GUI_NOTIFY_RING;
    failed |= tg_gui_notify_override_set(path, 0UL, 2UL, &value) != 0;
    value.choice = TG_GUI_NOTIFY_RING;
    failed |= tg_gui_notify_override_set(path, 0x12345678UL, 0xabcdef01UL,
                                          &value) != 0;
    tg_gui_notify_override_get(path, 0x12345678UL, 0xabcdef01UL, &read);
    failed |= read.choice != TG_GUI_NOTIFY_RING ||
              strcmp(read.sound, value.sound) != 0;
    value.choice = TG_GUI_NOTIFY_DEFAULT;
    failed |= tg_gui_notify_override_set(path, 0x12345678UL, 0xabcdef01UL,
                                          &value) != 0;
    tg_gui_notify_override_get(path, 0x12345678UL, 0xabcdef01UL, &read);
    failed |= read.choice != TG_GUI_NOTIFY_DEFAULT;
    tg_gui_notify_override_get(path, 0UL, 2UL, &read);
    failed |= read.choice != TG_GUI_NOTIFY_RING ||
              strcmp(read.sound, value.sound) != 0;
    /* A long file, a final line without newline and a future filename
       survive changing another chat. */
    file = fopen(path, "ab");
    if (file == 0) {
        failed = 1;
    } else {
        for (i = 10UL; i < 180UL; ++i) {
            if (fprintf(file, "00000001 %08lx mute Sounds/later.8svx\n", i) < 0) {
                failed = 1;
            }
        }
        if (fputs("00000002 00000003 ring Sounds/no newline.8svx", file) == EOF) {
            failed = 1;
        }
        if (fclose(file) != 0) {
            failed = 1;
        }
    }
    value.choice = TG_GUI_NOTIFY_MUTE;
    failed |= tg_gui_notify_override_set(path, 0UL, 2UL, &value) != 0;
    tg_gui_notify_override_get(path, 1UL, 179UL, &read);
    failed |= read.choice != TG_GUI_NOTIFY_MUTE ||
              strcmp(read.sound, "Sounds/later.8svx") != 0;
    tg_gui_notify_override_get(path, 2UL, 3UL, &read);
    failed |= read.choice != TG_GUI_NOTIFY_RING ||
              strcmp(read.sound, "Sounds/no newline.8svx") != 0;
    failed |= tg_gui_notify_override_set(
                  "tg-gui-chat-notify-self-test.tmp/child", 0UL, 1UL,
                  &value) == 0;
    tg_gui_notify_override_get(path, 0UL, 2UL, &read);
    failed |= read.choice != TG_GUI_NOTIFY_MUTE;
    (void)remove(path);
    if (failed) {
        puts("gui self-test: chat override round trip failed");
        return 2;
    }
    return 0;
}

static int tg_gui_notify_queue_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    int i;

    state->notify_mode = TG_GUI_NOTIFY_TITLE;
    state->notify_beep = 1;
    state->notify_away = 1;
    /* With no pause every message of a chat rings, one after another. */
    state->notify_quiet = 0UL;
    for (i = 0; i < 3; ++i) {
        tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                                 9UL, 1UL, 0, 0, 50UL);
        if (!tg_gui_notify_ring_take(state, 50UL, 50UL)) {
            puts("gui self-test: no pause set, a message did not ring");
            return 2;
        }
    }
    memset(state->notify_rings, 0, sizeof(state->notify_rings));
    state->notify_quiet = 30UL; /* the cases below are of a 30 s pause */
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 1UL, 0, 0, 100UL);
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 1UL, 1, 0, 100UL);
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 1UL, 0, 0, 100UL);
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 2UL, 0, 0, 100UL);
    if (!tg_gui_notify_ring_take(state, 100UL, 100UL) ||
        !tg_gui_notify_ring_take(state, 100UL, 100UL) ||
        tg_gui_notify_ring_take(state, 100UL, 100UL)) {
        puts("gui self-test: per-chat burst rings lost or repeated");
        return 2;
    }
    tg_gui_notify_seen(state, 2UL, 1UL);
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 1UL, 0, 0, 101UL);
    if (tg_gui_notify_ring_take(state, 101UL, 101UL)) {
        puts("gui self-test: reading news reset the quiet spell");
        return 2;
    }
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 1UL, 0, 0, 130UL);
    if (!tg_gui_notify_ring_take(state, 130UL, 130UL)) {
        puts("gui self-test: later burst did not ring again");
        return 2;
    }
    memset(state->notify_rings, 0, sizeof(state->notify_rings));
    state->chat_count = 1;
    state->chats[0].peer_id_hi = 2UL;
    state->chats[0].peer_id_lo = 1UL;
    state->notify_away = 0;
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 1UL, 0, 0, 200UL);
    if (tg_gui_notify_ring_take(state, 200UL, 200UL)) {
        puts("gui self-test: chat brought to front still rang");
        return 2;
    }
    state->notify_away = 1;
    for (i = 0; i < 4; ++i) {
        state->notify_beep = i != 0;
        state->notify_mode = i == 1 ? TG_GUI_NOTIFY_OFF : TG_GUI_NOTIFY_TITLE;
        tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                                 2UL, 1UL, i == 2, i == 3, 200UL);
        if (tg_gui_notify_ring_take(state, 200UL, 200UL)) {
            puts("gui self-test: disabled, silent or own message rang");
            return 2;
        }
    }
    /* Turning Beep off after collecting a message consumes it silently. */
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             2UL, 1UL, 0, 0, 200UL);
    state->notify_beep = 0;
    if (tg_gui_notify_ring_take(state, 200UL, 200UL)) {
        puts("gui self-test: pending chime ignored Beep off");
        return 2;
    }
    state->notify_beep = 1;
    if (tg_gui_notify_ring_take(state, 200UL, 200UL)) {
        puts("gui self-test: Beep on replayed discarded news");
        return 2;
    }
    /* Capacity pressure cannot steal a recent chat's quiet spell. */
    for (i = 0; i < TG_GUI_RING_PEERS; ++i) {
        tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                                 3UL, (unsigned long)i, 0, 0, 300UL);
    }
    for (i = 0; i < TG_GUI_RING_PEERS; ++i) {
        if (!tg_gui_notify_ring_take(state, 300UL, 300UL)) {
            puts("gui self-test: ring table lost a pending chat");
            return 2;
        }
    }
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             4UL, 1UL, 0, 0, 301UL);
    if (tg_gui_notify_ring_take(state, 301UL, 301UL)) {
        puts("gui self-test: full ring table replaced recent history");
        return 2;
    }
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                             4UL, 1UL, 0, 0, 330UL);
    if (!tg_gui_notify_ring_take(state, 330UL, 330UL)) {
        puts("gui self-test: expired ring table was not reusable");
        return 2;
    }
    return 0;
}

/* A muted chat in the list: the dim badge when it has something unread,
   the small crossed loudspeaker when it has not, beside the pin when it is
   pinned too. The mark is eight rectangles. */
static int tg_gui_mute_mark_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_backend backend;
    tg_gui_record record;
    tg_gui_chat *chat = &state->chats[1];
    int plain;
    int muted;
    int pinned;
    int both;
    int unread;
    int unread_muted;
    int unread_pinned;

    memset(&backend, 0, sizeof(backend));
    backend.context = &record;
    backend.width = tg_gui_rec_width;
    backend.height = tg_gui_rec_height;
    backend.line_height = tg_gui_rec_line_height;
    backend.text_width = tg_gui_rec_text_width;
    backend.draw_text = tg_gui_rec_text;
    backend.fill_rect = tg_gui_rec_fill;
    backend.avatar_fill = tg_gui_rec_avatar;
    state->selected_msg = -1;
    state->chat_count = 2;
    tg_gui_copy(state->chats[0].name, sizeof(state->chats[0].name), "One");
    state->chats[0].index = 1UL;
    tg_gui_copy(chat->name, sizeof(chat->name), "Two");
    chat->index = 2UL;
#define TG_MUTE_PAINT(out) \
    do { \
        memset(&record, 0, sizeof(record)); \
        record.width = 480; \
        record.height = 320; \
        record.line_h = 18; \
        tg_gui_paint(state, &backend); \
        (out) = record.fills; \
    } while (0)
    TG_MUTE_PAINT(plain);
    chat->muted = 1;
    TG_MUTE_PAINT(muted);
    chat->pinned = 1;
    TG_MUTE_PAINT(both);
    chat->muted = 0;
    TG_MUTE_PAINT(pinned);
    chat->pinned = 0;
    chat->unread = 3;
    TG_MUTE_PAINT(unread);
    chat->muted = 1;
    TG_MUTE_PAINT(unread_muted);
    chat->muted = 0;
    chat->pinned = 1;
    TG_MUTE_PAINT(unread_pinned);
    chat->pinned = 0;
    chat->muted = 1;
#undef TG_MUTE_PAINT
    if (muted != plain + 8 || both != pinned + 8 || pinned <= plain ||
        unread_muted != unread) {
        printf("gui self-test: mute mark wrong (fills %d/%d plain, %d/%d "
               "pinned, %d/%d unread)\n", plain, muted, pinned, both,
               unread, unread_muted);
        return 2;
    }
    /* a pinned chat with something unread shows its pin beside the badge:
       the badge's rectangles and the pin's */
    if (unread_pinned != unread + (pinned - plain)) {
        printf("gui self-test: a pinned chat with unread messages lost its "
               "pin (fills %d, badge alone %d, pin alone %d)\n",
               unread_pinned, unread, pinned - plain);
        return 2;
    }
    /* the badge: dim when muted, with its number in the window's colour;
       the accent and the usual number while it blinks either way */
    if (tg_gui_chat_badge_pen(chat) != TG_GUI_PEN_TEXT_DIM ||
        tg_gui_chat_badge_text_pen(chat) != TG_GUI_PEN_WINDOW) {
        puts("gui self-test: a muted chat's badge is not dim");
        return 2;
    }
    chat->flash = 1;
    if (tg_gui_chat_badge_pen(chat) != TG_GUI_PEN_ACCENT ||
        tg_gui_chat_badge_text_pen(chat) != TG_GUI_PEN_BADGE_TEXT) {
        puts("gui self-test: a muted chat's badge does not blink");
        return 2;
    }
    chat->flash = 0;
    chat->muted = 0;
    if (tg_gui_chat_badge_pen(chat) != TG_GUI_PEN_BADGE ||
        tg_gui_chat_badge_text_pen(chat) != TG_GUI_PEN_BADGE_TEXT ||
        tg_gui_chat_badge_text_pen(0) != TG_GUI_PEN_BADGE_TEXT ||
        tg_gui_chat_badge_pen(0) != TG_GUI_PEN_BADGE ||
        tg_gui_mute_mark_width(8) != 8 || tg_gui_mute_mark_width(18) != 16) {
        puts("gui self-test: badge pen or mute mark width wrong");
        return 2;
    }
    return 0;
}

static int tg_gui_search_result_row_self_test(void)
{
    static tg_gui_chat row;

    memset(&row, 0, sizeof(row));
    tg_gui_copy(row.name, sizeof(row.name), "Pinned chat");
    tg_gui_copy(row.preview, sizeof(row.preview), "a draft");
    tg_gui_copy(row.time, sizeof(row.time), "09:50");
    row.unread = 5;
    row.index = 40UL;
    row.peer_id_hi = 1UL;
    row.peer_id_lo = 2UL;
    row.is_group = 1;
    row.flash = 1;
    row.pinned = 1;
    row.unread_mark = 1;
    row.draft = 1;
    row.muted = 1;
    tg_gui_chat_set_search_result(&row, "python", 2);
    if (strcmp(row.name, "python") != 0 || strcmp(row.initials, "P") != 0 ||
        row.index != 3UL || row.avatar_color != 2 % TG_GUI_AVATAR_COLORS) {
        puts("gui self-test: a search result's row is not the result");
        return 2;
    }
    if (row.pinned || row.muted || row.unread_mark || row.draft ||
        row.unread != 0 || row.flash || row.is_group ||
        row.preview[0] != '\0' || row.time[0] != '\0' ||
        row.peer_id_hi != 0UL || row.peer_id_lo != 0UL) {
        puts("gui self-test: a search result kept marks of the chat whose "
             "row it took");
        return 2;
    }
    tg_gui_chat_set_search_result(&row, "", 0);
    if (strcmp(row.initials, "?") != 0 || row.index != 1UL) {
        puts("gui self-test: a nameless search result has no mark");
        return 2;
    }
    return 0;
}

/* A poll before it leaves: the blanks at the ends go, the answers left
   empty are dropped and the others close up in their order; a poll needs a
   question and two answers. */
static int tg_gui_poll_draft_self_test(void)
{
    static tg_gui_poll_draft draft;
    int n;

    memset(&draft, 0, sizeof(draft));
    strcpy(draft.question, "  Pizza o pasta?  ");
    strcpy(draft.answers[0], " Pizza");
    strcpy(draft.answers[2], "Pasta ");
    strcpy(draft.answers[3], "   ");
    strcpy(draft.answers[9], "Tutte e due");
    draft.multiple = 7;
    n = tg_gui_poll_draft_tidy(&draft);
    if (n != 3 || strcmp(draft.question, "Pizza o pasta?") != 0 ||
        strcmp(draft.answers[0], "Pizza") != 0 ||
        strcmp(draft.answers[1], "Pasta") != 0 ||
        strcmp(draft.answers[2], "Tutte e due") != 0 ||
        draft.answers[3][0] != '\0' || draft.answers[9][0] != '\0' ||
        draft.multiple != 1) {
        printf("gui self-test: poll draft not tidied (%d answers)\n", n);
        return 2;
    }
    draft.answers[1][0] = '\0';
    draft.answers[2][0] = '\0';
    if (tg_gui_poll_draft_tidy(&draft) != -2) {
        puts("gui self-test: a poll with one answer passed");
        return 2;
    }
    strcpy(draft.answers[5], "Pasta");
    strcpy(draft.question, "   ");
    if (tg_gui_poll_draft_tidy(&draft) != -1 ||
        strcmp(draft.answers[1], "Pasta") != 0 ||
        tg_gui_poll_draft_tidy(0) != -1) {
        puts("gui self-test: a poll without a question passed");
        return 2;
    }
    strcpy(draft.question, "Ok?");
    if (tg_gui_poll_draft_tidy(&draft) != 2) {
        puts("gui self-test: a good poll draft was refused");
        return 2;
    }
    /* A quiz: its right answer moves up with its text when the empty
       lines above it go; it allows one answer; it keeps its explanation,
       which a plain poll loses; and it needs its right answer to be one
       of the answers typed. */
    memset(&draft, 0, sizeof(draft));
    strcpy(draft.question, "Capitale?");
    strcpy(draft.answers[1], "Milano");
    strcpy(draft.answers[4], "Roma");
    strcpy(draft.answers[6], "Torino");
    strcpy(draft.why, "  dal 1871 ");
    draft.quiz = 5;
    draft.multiple = 1;
    draft.public_votes = 3;
    draft.correct = 4;
    n = tg_gui_poll_draft_tidy(&draft);
    if (n != 3 || draft.correct != 1 || draft.quiz != 1 ||
        draft.multiple != 0 || draft.public_votes != 1 ||
        strcmp(draft.answers[1], "Roma") != 0 ||
        strcmp(draft.why, "dal 1871") != 0) {
        printf("gui self-test: quiz draft not tidied (%d, right %d)\n", n,
               draft.correct);
        return 2;
    }
    draft.correct = 7; /* an empty line */
    if (tg_gui_poll_draft_tidy(&draft) != -3 || draft.correct != 7) {
        puts("gui self-test: a quiz without its right answer passed");
        return 2;
    }
    draft.quiz = 0;
    draft.multiple = 1;
    if (tg_gui_poll_draft_tidy(&draft) != 3 || draft.why[0] != '\0' ||
        draft.correct != 0 || draft.multiple != 1) {
        puts("gui self-test: a plain poll kept what only a quiz has");
        return 2;
    }
    return 0;
}

/* A dragged row lands within its part of the list: pins among the pins,
   the rest below them and above an unpinned Saved Messages at the end;
   with no drag on, the target is the plain row gap. */
static int tg_gui_chat_drop_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    int lh = tg_gui_navigation_line_height(state, 8);
    int search_h = lh + 10;
    int row_h = (2 * lh) + 12;
    int i;

    /* rows: pinned 5, pinned Saved Messages, 7, 8, 9 */
    state->chat_count = 5;
    for (i = 0; i < 5; ++i) {
        state->chats[i].index = (unsigned long)(5 + i);
    }
    state->chats[0].pinned = 1;
    state->chats[1].pinned = 1;
    state->chats[1].index = TG_GUI_SAVED_PEER_INDEX;
    state->drag_src = 0;
    state->drag_active = 0;
    if (tg_gui_chat_drop_target(state, 8, search_h + 4 * row_h) != 4) {
        puts("gui self-test: a drop target moved with no drag on");
        return 2;
    }
    state->drag_active = 1;
    if (tg_gui_chat_drop_target(state, 8, search_h + 4 * row_h) != 2 ||
        tg_gui_chat_drop_target(state, 8, search_h + row_h) != 1 ||
        tg_gui_chat_drop_target(state, 8, search_h) != 0) {
        puts("gui self-test: a pin dragged out of the pins");
        return 2;
    }
    state->drag_src = 3;
    if (tg_gui_chat_drop_target(state, 8, search_h) != 2 ||
        tg_gui_chat_drop_target(state, 8, search_h + 5 * row_h) != 5 ||
        tg_gui_chat_drop_target(state, 8, search_h + 3 * row_h) != 3) {
        puts("gui self-test: a chat dragged among the pins");
        return 2;
    }
    /* Saved Messages unpinned at the end: nothing goes below it. */
    state->chats[1].pinned = 0;
    state->chats[1].index = 6UL;
    state->chats[4].index = TG_GUI_SAVED_PEER_INDEX;
    if (tg_gui_chat_drop_target(state, 8, search_h + 5 * row_h) != 4 ||
        tg_gui_chat_drop_target(state, 8, search_h) != 1) {
        puts("gui self-test: a chat dropped below Saved Messages");
        return 2;
    }
    return 0;
}

/* The Archive's band: drawn under the search box with its count, the
   rows one band lower for the painter, the clicks and the drops alike, a
   click on it is the Archive; not over the Archive itself or a filtered
   list, and no badge when nothing in the Archive is unread. */
static int tg_gui_archive_band_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_backend backend;
    tg_gui_record record;
    int nav;
    int row_y;
    int ok;
    int k;

    tg_gui_demo_state(state);
    state->mode = TG_GUI_MODE_CHAT;
    state->chat_scroll = 0;
    tg_gui_copy(state->chats[2].name, sizeof(state->chats[2].name),
                "Zeta row");
    memset(&backend, 0, sizeof(backend));
    memset(&record, 0, sizeof(record));
    record.width = 640;
    record.height = 480;
    record.line_h = 18;
    backend.context = &record;
    backend.width = tg_gui_rec_width;
    backend.height = tg_gui_rec_height;
    backend.line_height = tg_gui_rec_line_height;
    backend.text_width = tg_gui_rec_text_width;
    backend.draw_text = tg_gui_rec_text;
    backend.fill_rect = tg_gui_rec_fill;
    backend.avatar_fill = tg_gui_rec_avatar;
    record.watch_text[0] = TG_STR(MSG_MENU_ARCHIVE);
    record.watch_text[1] = "Zeta row";
    record.watch_text[2] = "77";
    state->archive_band = 0;
    state->archive_unread = 77UL;
    tg_gui_paint(state, &backend);
    nav = state->nav_lh;
    row_y = record.watch_y[1];
    ok = nav > 0 && record.watch_hits[0] == 0 && record.watch_hits[1] == 1 &&
         record.watch_hits[2] == 0 &&
         tg_gui_hit_test(state, 640, 480, 18, 20, nav + 10) == 0;
    state->archive_band = 1;
    for (k = 0; k < 5; ++k) {
        record.watch_hits[k] = 0;
    }
    tg_gui_paint(state, &backend);
    ok = ok && record.watch_hits[0] == 1 && record.watch_hits[1] == 1 &&
         record.watch_hits[2] == 1 && record.watch_y[1] == row_y + nav + 6 &&
         record.watch_y[0] < record.watch_y[1] &&
         tg_gui_hit_test(state, 640, 480, 18, 20, nav + 10) ==
             TG_GUI_HIT_ARCHIVE &&
         tg_gui_hit_test(state, 640, 480, 18, 20, 2 * nav + 15) ==
             TG_GUI_HIT_ARCHIVE &&
         tg_gui_hit_test(state, 640, 480, 18, 20, 2 * nav + 16) == 0 &&
         tg_gui_hit_test(state, 640, 480, 18, 20, nav + 9) ==
             TG_GUI_HIT_SEARCH;
    /* nothing unread: the band without a badge */
    state->archive_unread = 0UL;
    for (k = 0; k < 5; ++k) {
        record.watch_hits[k] = 0;
    }
    tg_gui_paint(state, &backend);
    ok = ok && record.watch_hits[0] == 1 && record.watch_hits[2] == 0;
    /* a drag lands one band lower too: the gap above row 2 */
    for (k = 0; k < state->chat_count; ++k) {
        state->chats[k].pinned = 0;
    }
    state->drag_src = 3;
    state->drag_active = 1;
    ok = ok && state->chat_count > 3 &&
         tg_gui_chat_drop_target(state, 18,
                                 2 * nav + 16 + 2 * (2 * nav + 12)) == 2;
    state->drag_src = -1;
    state->drag_active = 0;
    /* over the Archive itself the band leads back to the chats, even with
       no chat left archived; over a filtered list there is no band */
    state->archive_view = 1;
    state->archive_band = 0;
    record.watch_text[3] = TG_STR(MSG_G_BACK_TO_CHATS);
    for (k = 0; k < 5; ++k) {
        record.watch_hits[k] = 0;
    }
    tg_gui_paint(state, &backend);
    ok = ok && record.watch_hits[0] == 0 && record.watch_hits[3] == 1 &&
         tg_gui_hit_test(state, 640, 480, 18, 20, nav + 10) ==
             TG_GUI_HIT_ARCHIVE;
    /* ...and over the Archive's whole list, drawn as search results */
    state->in_search = 1;
    record.watch_hits[3] = 0;
    tg_gui_paint(state, &backend);
    ok = ok && record.watch_hits[3] == 1 &&
         tg_gui_hit_test(state, 640, 480, 18, 20, nav + 10) ==
             TG_GUI_HIT_ARCHIVE;
    state->in_search = 0;
    state->archive_view = 0;
    state->archive_band = 1;
    record.watch_text[3] = 0;
    state->in_filter = 1;
    for (k = 0; k < 5; ++k) {
        record.watch_hits[k] = 0;
    }
    tg_gui_paint(state, &backend);
    ok = ok && record.watch_hits[0] == 0;
    state->in_filter = 0;
    if (!ok) {
        puts("gui self-test: the Archive's band is not where it should be");
        return 2;
    }
    /* The folder band goes over the Archive's, which moves one band down;
       a click on it is the folder band's. Not over the Archive. */
    {
        char want[80];

        state->folder_band = 1;
        tg_gui_copy(state->folder_label, sizeof(state->folder_label),
                    "Work");
        sprintf(want, TG_STR(MSG_G_FOLDER_BAND), "Work");
        record.watch_text[3] = want;
        for (k = 0; k < 5; ++k) {
            record.watch_hits[k] = 0;
        }
        tg_gui_paint(state, &backend);
        ok = record.watch_hits[3] == 1 && record.watch_hits[0] == 1 &&
             record.watch_y[3] < record.watch_y[0] &&
             record.watch_y[1] == row_y + 2 * (nav + 6) &&
             tg_gui_hit_test(state, 640, 480, 18, 20, nav + 10) ==
                 TG_GUI_HIT_FOLDER &&
             tg_gui_hit_test(state, 640, 480, 18, 20, 2 * nav + 16) ==
                 TG_GUI_HIT_ARCHIVE &&
             tg_gui_hit_test(state, 640, 480, 18, 20, 3 * nav + 22) == 0;
        state->archive_view = 1;
        record.watch_hits[3] = 0;
        tg_gui_paint(state, &backend);
        ok = ok && record.watch_hits[3] == 0;
        state->archive_view = 0;
        state->folder_band = 0;
        state->folder_label[0] = '\0';
        record.watch_text[3] = 0;
        if (!ok) {
            puts("gui self-test: the folder band is not where it should be");
            return 2;
        }
    }
    /* The search field's hint, in whatever language: the whole text where
       the field has room for it, never cut to the English one's length. */
    state->search_active = 1;
    state->search_query[0] = '\0';
    record.watch_text[0] = TG_STR(MSG_G_TYPE_A_NAME_ENTER);
    record.watch_text[1] = 0;
    record.watch_text[2] = 0;
    for (k = 0; k < 5; ++k) {
        record.watch_hits[k] = 0;
    }
    tg_gui_paint(state, &backend);
    state->search_active = 0;
    if (record.watch_hits[0] != 1) {
        puts("gui self-test: the search field's hint is cut short");
        return 2;
    }
    return 0;
}

static int tg_gui_notify_menu_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];

    /* A forum topic's row: rename, and close or reopen; the topic's id
       does not turn a message's menu or a chat's into a topic's. */
    state->ctx_topic = 7UL;
    state->ctx_topic_closed = 0;
    state->ctx_chat = 0;
    state->ctx_msg = -1;
    if (tg_gui_context_items(state, labels, ids) != 2 ||
        ids[0] != TG_GUI_CTX_TOPIC_RENAME ||
        strcmp(labels[0], TG_STR(MSG_G_RENAME_TOPIC)) != 0 ||
        ids[1] != TG_GUI_CTX_TOPIC_CLOSE ||
        strcmp(labels[1], TG_STR(MSG_G_CLOSE_TOPIC)) != 0) {
        puts("gui self-test: a topic's menu");
        return 2;
    }
    state->ctx_topic_closed = 1;
    if (tg_gui_context_items(state, labels, ids) != 2 ||
        strcmp(labels[1], TG_STR(MSG_G_REOPEN_TOPIC)) != 0) {
        puts("gui self-test: a closed topic's menu");
        return 2;
    }
    state->chat_count = 1;
    state->ctx_chat = 1;
    state->chats[0].index = 5UL;
    if (tg_gui_context_items(state, labels, ids) < 3 ||
        ids[0] == TG_GUI_CTX_TOPIC_RENAME) {
        puts("gui self-test: a chat's menu became a topic's");
        return 2;
    }
    state->ctx_topic = 0UL;
    state->ctx_topic_closed = 0;
    state->ctx_msg = -1;

    state->chat_count = 1;
    state->ctx_chat = 1;
    state->chats[0].index = 5UL;
    state->chats[0].pinned = 0;
    if (tg_gui_context_items(state, labels, ids) != 8 ||
        ids[0] != TG_GUI_CTX_CHAT_PIN || strcmp(labels[0], TG_STR(MSG_G_PIN)) != 0 ||
        ids[1] != TG_GUI_CTX_CHAT_ARCHIVE ||
        strcmp(labels[1], TG_STR(MSG_G_ARCHIVE)) != 0 ||
        ids[2] != TG_GUI_CTX_CHAT_READ ||
        strcmp(labels[2], TG_STR(MSG_G_MARK_AS_UNREAD)) != 0 ||
        ids[3] != TG_GUI_CTX_CHAT_REMOVE || ids[4] != TG_GUI_CTX_CHAT_MUTE ||
        strcmp(labels[4], TG_STR(MSG_G_MUTE)) != 0 || ids[5] != TG_GUI_CTX_CHAT_SOUND ||
        strcmp(labels[5], TG_STR(MSG_G_SOUND)) != 0 ||
        ids[6] != TG_GUI_CTX_CHAT_DEFAULT_SOUND ||
        strcmp(labels[6], TG_STR(MSG_G_DEFAULT_SOUND)) != 0 ||
        ids[7] != TG_GUI_CTX_CHAT_LEAVE ||
        strcmp(labels[7], TG_STR(MSG_G_DELETE_CHAT)) != 0) {
        puts("gui self-test: direct chat sound menu wrong");
        return 2;
    }
    state->chats[0].pinned = 1;
    if (tg_gui_context_items(state, labels, ids) != 8 ||
        strcmp(labels[0], TG_STR(MSG_G_UNPIN)) != 0) {
        puts("gui self-test: a pinned chat's menu cannot unpin");
        return 2;
    }
    /* A chat with something unread, or marked so, offers to mark it read. */
    state->chats[0].unread_mark = 1;
    if (tg_gui_context_items(state, labels, ids) != 8 ||
        strcmp(labels[2], TG_STR(MSG_G_MARK_AS_READ)) != 0) {
        puts("gui self-test: a marked chat's menu cannot mark it read");
        return 2;
    }
    state->chats[0].unread_mark = 0;
    /* Starting on the AppIcon is for a connected chat list: a login keeps
       its window, and so does a connection that failed. */
    if (!tg_gui_may_start_iconified(TG_GUI_MODE_CHAT, 1) ||
        tg_gui_may_start_iconified(TG_GUI_MODE_CHAT, 0) ||
        tg_gui_may_start_iconified(TG_GUI_MODE_LOGIN_QR, 1) ||
        tg_gui_may_start_iconified(TG_GUI_MODE_LOGIN_QR, 0)) {
        puts("gui self-test: when a window may start iconified wrong");
        return 2;
    }
    /* A text for a requester, which does not wrap: broken at the spaces,
       a word longer than a line cut, the text's own breaks kept. */
    {
        char wrapped[96];

        tg_gui_wrap_text(wrapped, sizeof(wrapped),
                         "one two three four five six seven", 12);
        if (strcmp(wrapped, "one two\nthree four\nfive six\nseven") != 0) {
            printf("gui self-test: a text wrapped as \"%s\"\n", wrapped);
            return 2;
        }
        tg_gui_wrap_text(wrapped, sizeof(wrapped),
                         "abcdefghijklmnop\nxy z", 8);
        if (strcmp(wrapped, "abcdefgh\nijklmnop\nxy z") != 0) {
            printf("gui self-test: a long word wrapped as \"%s\"\n",
                   wrapped);
            return 2;
        }
        tg_gui_wrap_text(wrapped, 10UL, "one two three four", 12);
        if (strlen(wrapped) > 9UL) {
            puts("gui self-test: a wrapped text outgrew its buffer");
            return 2;
        }
    }
    /* A link to a public chat on Telegram: with and without its scheme,
       with a message, as a web page, with a query; and the t.me links
       that are no chat's. */
    {
        static const struct {
            const char *url;
            int ok;
            const char *name;
            unsigned long id;
        } links[] = {
            { "https://t.me/amigram1", 1, "amigram1", 0UL },
            { "t.me/amigram1/42", 1, "amigram1", 42UL },
            { "HTTP://T.ME/Durov", 1, "Durov", 0UL },
            { "https://telegram.me/telegram/457", 1, "telegram", 457UL },
            { "https://t.me/s/telegram", 1, "telegram", 0UL },
            { "https://t.me/some_bot?start=abc", 1, "some_bot", 0UL },
            { "https://t.me/forum_chat/7/1234", 1, "forum_chat", 1234UL },
            { "https://www.t.me/name_1#x", 1, "name_1", 0UL },
            { "https://t.me/+AbCdEf123", 0, "", 0UL },
            { "https://t.me/joinchat/AbCdEf", 0, "", 0UL },
            { "https://t.me/addstickers/Animals", 0, "", 0UL },
            { "https://t.me/c/1234567/89", 0, "", 0UL },
            { "https://t.me/share/url?url=x", 0, "", 0UL },
            { "https://t.me/some_bot/app", 0, "", 0UL },
            { "https://t.me/abc", 0, "", 0UL },
            { "https://t.me/1name", 0, "", 0UL },
            { "https://t.me/", 0, "", 0UL },
            { "https://example.org/t.me/name", 0, "", 0UL },
            { "https://t.me/name with space", 0, "", 0UL },
            { "tg://resolve?domain=telegram&post=457", 1, "telegram", 457UL },
            { "tg://resolve?post=12&domain=amigram1", 1, "amigram1", 12UL },
            { "TG://resolve?domain=Durov", 1, "Durov", 0UL },
            { "tg:resolve?domain=amigram1&start=x", 1, "amigram1", 0UL },
            { "tg://resolve?domain=abc", 0, "", 0UL },
            { "tg://resolve?domain=joinchat", 0, "", 0UL },
            { "tg://resolve?domain=amigram1&post=1x", 0, "", 0UL },
            { "tg://resolve?domainx=amigram1", 0, "", 0UL },
            { "tg://resolve?", 0, "", 0UL },
            { "tg://premium_offer?ref=premium", 0, "", 0UL },
            { "", 0, "", 0UL }
        };
        unsigned int k;

        for (k = 0U; k < sizeof(links) / sizeof(links[0]); ++k) {
            char got[40];
            unsigned long id = 99UL;
            int ok = tg_gui_tme_link(links[k].url, got, sizeof(got), &id);

            if (ok != links[k].ok || strcmp(got, links[k].name) != 0 ||
                id != links[k].id) {
                printf("gui self-test: the link \"%s\" read wrong\n",
                       links[k].url);
                return 2;
            }
        }
        /* what only Telegram's own apps open: not for the browser */
        if (!tg_gui_link_app_only("tg://premium_offer?ref=premium") ||
            !tg_gui_link_app_only("TG:settings") ||
            tg_gui_link_app_only("https://t.me/amigram1") ||
            tg_gui_link_app_only("http://tg.example.org") ||
            tg_gui_link_app_only("") || tg_gui_link_app_only(0)) {
            puts("gui self-test: a link only Telegram opens read wrong");
            return 2;
        }
    }
    /* A date typed where words are searched: the three orders it is
       written in, a day that does not exist, and what is only words. */
    {
        static const struct {
            const char *text;
            int ok;
            int y;
            int m;
            int d;
        } dates[] = {
            { "12/11/2026", 1, 2026, 11, 12 },
            { " 1.2.26 ", 1, 2026, 2, 1 },
            { "2026-11-12", 1, 2026, 11, 12 },
            { "2026-1-5", 1, 2026, 1, 5 },
            { "29/02/2024", 1, 2024, 2, 29 },
            { "29/02/2026", 0, 0, 0, 0 },
            { "31/04/2026", 0, 0, 0, 0 },
            { "12/13/2026", 0, 0, 0, 0 },
            { "1/1/2012", 0, 0, 0, 0 },
            { "12/11", 0, 0, 0, 0 },
            { "12/11/202", 0, 0, 0, 0 },
            { "12/11/20261", 0, 0, 0, 0 },
            { "12-11.2026", 0, 0, 0, 0 },
            { "12/11/2026 x", 0, 0, 0, 0 },
            { "hello", 0, 0, 0, 0 },
            { "", 0, 0, 0, 0 }
        };
        unsigned int k;

        for (k = 0U; k < sizeof(dates) / sizeof(dates[0]); ++k) {
            int y = -1;
            int m = -1;
            int d = -1;
            int got = tg_gui_parse_date(dates[k].text, &y, &m, &d);

            if (got != dates[k].ok ||
                (got && (y != dates[k].y || m != dates[k].m ||
                         d != dates[k].d))) {
                printf("gui self-test: the date \"%s\" read wrong\n",
                       dates[k].text);
                return 2;
            }
        }
    }
    /* A person can be put in the contacts and blocked: the two lines
       before the chat's deletion, the second reading Unblock once they are
       known blocked. Never a group, never Saved Messages. */
    state->ctx_can_block = 1;
    if (tg_gui_context_items(state, labels, ids) != 11 ||
        ids[7] != TG_GUI_CTX_CHAT_CONTACT ||
        strcmp(labels[7], TG_STR(MSG_G_CONTACT)) != 0 ||
        ids[8] != TG_GUI_CTX_CHAT_BLOCK ||
        strcmp(labels[8], TG_STR(MSG_G_BLOCK)) != 0 ||
        ids[9] != TG_GUI_CTX_CHAT_COMMON ||
        strcmp(labels[9], TG_STR(MSG_G_GROUPS_IN_COMMON)) != 0 ||
        ids[10] != TG_GUI_CTX_CHAT_LEAVE) {
        puts("gui self-test: a person's menu cannot block them");
        return 2;
    }
    state->ctx_blocked = 1;
    if (tg_gui_context_items(state, labels, ids) != 11 ||
        ids[8] != TG_GUI_CTX_CHAT_BLOCK ||
        strcmp(labels[8], TG_STR(MSG_G_UNBLOCK)) != 0) {
        puts("gui self-test: a blocked person's menu cannot unblock them");
        return 2;
    }
    {
        int kind;

        for (kind = 0; kind < 2; ++kind) {
            int n;
            int i;

            if (kind == 0) {
                state->chats[0].is_group = 1;
            } else {
                state->chats[0].index = TG_GUI_SAVED_PEER_INDEX;
            }
            n = tg_gui_context_items(state, labels, ids);
            state->chats[0].is_group = 0;
            state->chats[0].index = 5UL;
            for (i = 0; i < n; ++i) {
                if (ids[i] == TG_GUI_CTX_CHAT_BLOCK ||
                    ids[i] == TG_GUI_CTX_CHAT_CONTACT ||
                    ids[i] == TG_GUI_CTX_CHAT_COMMON ||
                    (kind == 1 && ids[i] == TG_GUI_CTX_CHAT_MEMBERS)) {
                    puts("gui self-test: a group or Saved Messages can be "
                         "blocked");
                    return 2;
                }
            }
        }
    }
    state->ctx_can_block = 0;
    state->ctx_blocked = 0;
    /* A search result's initial is its first letter, past an emoji at the
       head of its name. */
    {
        static tg_gui_chat one;
        char named[16];

        named[0] = (char)TG_GUI_EMOJI_PREFIX0;
        named[1] = (char)1;
        strcpy(named + 2, " offerte");
        tg_gui_chat_set_search_result(&one, named, 0);
        if (one.initials[0] != 'O') {
            puts("gui self-test: a result's initial is not its first letter");
            return 2;
        }
        tg_gui_chat_set_search_result(&one, "", 0);
        if (one.initials[0] != '?') {
            puts("gui self-test: a nameless result's initial");
            return 2;
        }
    }
    /* A row of the address book has a menu of its own: the chat opened,
       the contact renamed or taken out, the person blocked. */
    state->chats[0].contact_row = 1;
    if (tg_gui_context_items(state, labels, ids) != 3 ||
        ids[0] != TG_GUI_CTX_CONTACT_OPEN ||
        strcmp(labels[0], TG_STR(MSG_G_OPEN_CHAT)) != 0 ||
        ids[1] != TG_GUI_CTX_CHAT_CONTACT || ids[2] != TG_GUI_CTX_CHAT_BLOCK) {
        puts("gui self-test: a contact's row has not its own menu");
        return 2;
    }
    /* 0.9 step 7: while members are added from the address book, "Add
       to <group>" first; not once the address book has gone */
    {
        int was_search = state->search_active;

        state->add_to_on = 1;
        strcpy(state->add_to_label, "Add to G");
        state->search_active = 1;
        if (tg_gui_context_items(state, labels, ids) != 4 ||
            ids[0] != TG_GUI_CTX_CONTACT_ADD ||
            strcmp(labels[0], "Add to G") != 0 ||
            ids[1] != TG_GUI_CTX_CONTACT_OPEN) {
            puts("gui self-test: a contact cannot be added to the new group");
            return 2;
        }
        state->search_active = 0;
        if (tg_gui_context_items(state, labels, ids) != 3) {
            puts("gui self-test: Add to stays after the address book");
            return 2;
        }
        state->add_to_on = 0;
        state->search_active = was_search;
    }
    /* a member's row, by what this account may do there: all of it on a
       restricted member, letting back in alone on a removed one */
    state->chats[0].member_can = 1 | 2 | 4 | 8 | 16;
    if (tg_gui_context_items(state, labels, ids) != 8 ||
        ids[3] != TG_GUI_CTX_MEMBER_REMOVE ||
        ids[4] != TG_GUI_CTX_MEMBER_BAN ||
        ids[5] != TG_GUI_CTX_MEMBER_RESTRICT ||
        ids[6] != TG_GUI_CTX_MEMBER_UNBAN ||
        strcmp(labels[6], TG_STR(MSG_G_MEMBER_LIFT)) != 0 ||
        ids[7] != TG_GUI_CTX_MEMBER_PROMOTE ||
        strcmp(labels[7], TG_STR(MSG_G_MEMBER_MAKE_ADMIN)) != 0) {
        puts("gui self-test: a member's row has not an admin's lines");
        return 2;
    }
    state->chats[0].member_can = 8;
    if (tg_gui_context_items(state, labels, ids) != 4 ||
        ids[3] != TG_GUI_CTX_MEMBER_UNBAN ||
        strcmp(labels[3], TG_STR(MSG_G_MEMBER_LET_BACK)) != 0) {
        puts("gui self-test: a removed member is not let back in");
        return 2;
    }
    state->chats[0].member_can = 16 | 32;
    if (tg_gui_context_items(state, labels, ids) != 5 ||
        strcmp(labels[3], TG_STR(MSG_G_MEMBER_ADMIN_RIGHTS)) != 0 ||
        ids[4] != TG_GUI_CTX_MEMBER_DISMISS) {
        puts("gui self-test: an admin's row has not their rights");
        return 2;
    }
    state->chats[0].member_can = 64 | 128; /* a join request */
    if (tg_gui_context_items(state, labels, ids) != 5 ||
        ids[3] != TG_GUI_CTX_MEMBER_ACCEPT ||
        strcmp(labels[3], TG_STR(MSG_G_MEMBER_ACCEPT)) != 0 ||
        ids[4] != TG_GUI_CTX_MEMBER_DECLINE) {
        puts("gui self-test: a join request is not answered");
        return 2;
    }
    state->chats[0].member_can = 0;
    state->chats[0].contact_row = 0;
    /* In the Archive the menu leads with the way back, and has no pin;
       its last line, there only, leaves the Archive. */
    state->archive_view = 1;
    if (tg_gui_context_items(state, labels, ids) != 8 ||
        ids[0] != TG_GUI_CTX_CHAT_ARCHIVE ||
        strcmp(labels[0], TG_STR(MSG_G_UNARCHIVE)) != 0 ||
        ids[1] != TG_GUI_CTX_CHAT_READ ||
        ids[2] != TG_GUI_CTX_CHAT_REMOVE ||
        ids[7] != TG_GUI_CTX_LIST_ARCHIVE ||
        strcmp(labels[7], TG_STR(MSG_G_BACK_TO_CHATS)) != 0) {
        puts("gui self-test: an archived chat's menu cannot unarchive");
        return 2;
    }
    state->archive_view = 0;
    state->chats[0].pinned = 0;
    state->chats[0].index = TG_GUI_SAVED_PEER_INDEX;
    /* Saved Messages pins like any chat (inputPeerSelf), and has no
       Archive, read mark or Leave. */
    if (tg_gui_context_items(state, labels, ids) != 5 ||
        ids[0] != TG_GUI_CTX_CHAT_PIN || strcmp(labels[0], TG_STR(MSG_G_PIN)) != 0 ||
        ids[1] != TG_GUI_CTX_CHAT_REMOVE ||
        ids[4] != TG_GUI_CTX_CHAT_DEFAULT_SOUND) {
        puts("gui self-test: Saved Messages cannot be pinned");
        return 2;
    }
    state->chats[0].pinned = 1;
    if (tg_gui_context_items(state, labels, ids) != 5 ||
        strcmp(labels[0], TG_STR(MSG_G_UNPIN)) != 0) {
        puts("gui self-test: pinned Saved Messages cannot be unpinned");
        return 2;
    }
    state->chats[0].pinned = 0;
    /* Saved Messages is muted on this machine only, and nothing is asked:
       its item has no dots. */
    if (ids[2] != TG_GUI_CTX_CHAT_MUTE || strcmp(labels[2], TG_STR(MSG_RQ_MUTE)) != 0) {
        puts("gui self-test: Saved Messages' Mute promises a question");
        return 2;
    }
    state->chats[0].index = 5UL;
    state->ctx_notify_choice = TG_GUI_NOTIFY_MUTE;
    if (tg_gui_context_items(state, labels, ids) != 8 ||
        strcmp(labels[4], TG_STR(MSG_G_UNMUTE)) != 0) {
        puts("gui self-test: muted chat menu cannot unmute");
        return 2;
    }
    state->chats[0].is_group = 1;
    if (tg_gui_context_items(state, labels, ids) != 10 ||
        ids[5] != TG_GUI_CTX_CHAT_RING || strcmp(labels[5], TG_STR(MSG_G_ENABLE_RING)) != 0 ||
        ids[6] != TG_GUI_CTX_CHAT_SOUND ||
        ids[7] != TG_GUI_CTX_CHAT_DEFAULT_SOUND ||
        ids[8] != TG_GUI_CTX_CHAT_MEMBERS ||
        strcmp(labels[8], TG_STR(MSG_G_MEMBERS)) != 0 ||
        ids[9] != TG_GUI_CTX_CHAT_LEAVE || strcmp(labels[9], TG_STR(MSG_G_LEAVE)) != 0) {
        puts("gui self-test: group menu cannot enable ringing");
        return 2;
    }
    state->ctx_notify_choice = TG_GUI_NOTIFY_RING;
    if (tg_gui_context_items(state, labels, ids) != 10 ||
        strcmp(labels[4], TG_STR(MSG_G_MUTE)) != 0 ||
        strcmp(labels[5], TG_STR(MSG_G_DISABLE_RING)) != 0) {
        puts("gui self-test: ringing group menu cannot go quiet");
        return 2;
    }
    /* Muted on Telegram: Unmute, whatever this machine's own choice. */
    state->ctx_muted = 1;
    if (tg_gui_context_items(state, labels, ids) != 10 ||
        strcmp(labels[4], TG_STR(MSG_G_UNMUTE)) != 0 ||
        strcmp(labels[5], TG_STR(MSG_G_DISABLE_RING)) != 0) {
        puts("gui self-test: a chat muted on Telegram cannot be unmuted");
        return 2;
    }
    state->ctx_muted = 0;
    state->ctx_hidden_count = 2UL;
    if (tg_gui_context_items(state, labels, ids) != 11 ||
        ids[8] != TG_GUI_CTX_CHAT_SHOW_HIDDEN ||
        ids[9] != TG_GUI_CTX_CHAT_MEMBERS ||
        ids[10] != TG_GUI_CTX_CHAT_LEAVE) {
        puts("gui self-test: group menu cannot show hidden messages");
        return 2;
    }
    state->ctx_hidden_count = 0UL;
    /* 0.9: Edit group... after Members... where this account may change
       the group, Edit channel... for a channel, nothing otherwise */
    state->ctx_can_edit = 1;
    if (tg_gui_context_items(state, labels, ids) != 12 ||
        ids[8] != TG_GUI_CTX_CHAT_MEMBERS ||
        ids[9] != TG_GUI_CTX_CHAT_EDIT ||
        strcmp(labels[9], TG_STR(MSG_G_EDIT_GROUP)) != 0 ||
        ids[10] != TG_GUI_CTX_CHAT_ADD_MEMBERS ||
        ids[11] != TG_GUI_CTX_CHAT_LEAVE) {
        puts("gui self-test: a group one may change has no Edit group");
        return 2;
    }
    state->ctx_can_edit = 2;
    if (tg_gui_context_items(state, labels, ids) != 12 ||
        strcmp(labels[9], TG_STR(MSG_G_EDIT_CHANNEL)) != 0) {
        puts("gui self-test: a channel one may change has no Edit channel");
        return 2;
    }
    /* 0.9 step 6: Recent actions... after it, where one is an admin */
    state->ctx_can_log = 1;
    if (tg_gui_context_items(state, labels, ids) != 13 ||
        ids[10] != TG_GUI_CTX_CHAT_ADMIN_LOG ||
        ids[11] != TG_GUI_CTX_CHAT_ADD_MEMBERS ||
        ids[12] != TG_GUI_CTX_CHAT_LEAVE) {
        puts("gui self-test: an admin's channel has no Recent actions");
        return 2;
    }
    /* 0.9 step 7: an admin who may not change the info still adds */
    state->ctx_can_edit = 0;
    if (tg_gui_context_items(state, labels, ids) != 12 ||
        ids[9] != TG_GUI_CTX_CHAT_ADMIN_LOG ||
        ids[10] != TG_GUI_CTX_CHAT_ADD_MEMBERS) {
        puts("gui self-test: an admin's channel has no Add members");
        return 2;
    }
    state->ctx_can_log = 0;
    state->chats[0].is_group = 0;
    {
        int n = tg_gui_context_items(state, labels, ids);
        int i;

        for (i = 0; i < n; ++i) {
            if (ids[i] == TG_GUI_CTX_CHAT_EDIT) {
                puts("gui self-test: a private chat offers Edit group");
                return 2;
            }
        }
    }
    state->chats[0].is_group = 1;
    state->ctx_can_edit = 0;
    /* The list's own commands are the Chats menu's: outside the
       Archive a row's menu has none of them, and what sends a file or a
       photo is no part of it either. */
    {
        int n = tg_gui_context_items(state, labels, ids);
        int i;

        for (i = 0; i < n; ++i) {
            if (ids[i] == TG_GUI_CTX_LIST_ARCHIVE ||
                ids[i] == TG_GUI_CTX_SENDFILE ||
                ids[i] == TG_GUI_CTX_SENDPHOTO ||
                strcmp(labels[i], TG_STR(MSG_MENU_RELOAD)) == 0) {
                puts("gui self-test: a chat's menu repeats the Chats "
                     "menu");
                return 2;
            }
        }
    }
    /* "Hide message": someone else's message, and only in a group. */
    {
        static const struct {
            int group;
            int own;
            int hide;
            int del;
        } cases[] = { { 1, 0, 1, 0 }, { 1, 1, 0, 1 }, { 0, 0, 0, 1 },
                      { 0, 1, 0, 1 } };
        unsigned long c;
        int found;
        int deletes;
        int n;
        int i;

        state->ctx_chat = 0;
        state->selected_chat = 0;
        state->message_count = 1;
        state->ctx_msg = 0;
        state->messages[0].id = 7UL;
        state->messages[0].is_system = 0;
        for (c = 0UL; c < sizeof(cases) / sizeof(cases[0]); ++c) {
            state->chats[0].is_group = cases[c].group;
            state->messages[0].is_own = cases[c].own;
            n = tg_gui_context_items(state, labels, ids);
            found = 0;
            deletes = 0;
            for (i = 0; i < n; ++i) {
                found = found || (ids[i] == TG_GUI_CTX_HIDE &&
                                  strcmp(labels[i], TG_STR(MSG_G_HIDE_MESSAGE)) == 0);
                deletes += ids[i] == TG_GUI_CTX_DELETE;
            }
            /* ...and Delete: one's own anywhere, and in a chat with one
               person the other person's too. */
            if (found != cases[c].hide || deletes != cases[c].del ||
                n > TG_GUI_CTX_MENU_ITEMS) {
                printf("gui self-test: Hide message case %lu wrong\n", c);
                return 2;
            }
            /* What is about the chat, not the message, is in the menus
               and under the paperclip: a message's menu ends with its
               own items. */
            for (i = 0; i < n; ++i) {
                if (ids[i] == TG_GUI_CTX_SENDFILE ||
                    ids[i] == TG_GUI_CTX_SENDPHOTO ||
                    strcmp(labels[i], "Find in chat") == 0) {
                    printf("gui self-test: message menu %lu repeats the "
                           "menus\n", c);
                    return 2;
                }
            }
        }
        /* A service line has neither, in a chat with one person too. */
        state->chats[0].is_group = 0;
        state->messages[0].is_own = 0;
        state->messages[0].is_system = 1;
        n = tg_gui_context_items(state, labels, ids);
        for (i = 0; i < n; ++i) {
            if (ids[i] == TG_GUI_CTX_DELETE || ids[i] == TG_GUI_CTX_HIDE) {
                puts("gui self-test: a service line can be deleted");
                return 2;
            }
        }
        state->messages[0].is_system = 0;
        state->message_count = 0;
    }
    /* A name on a requester's button: nothing that parts the buttons or
       starts an argument, cut with two dots when it is long. */
    /* A message that did not leave: the reason in words, never longer
       than the status line. */
    {
        static const struct {
            int rc;
            const char *refusal;
            const char *line;
        } fail[] = {
            { 2, "", "Not sent: no answer from Telegram" },
            { 2, 0, "Not sent: no answer from Telegram" },
            { 3, "", "Not confirmed: check the chat before resending" },
            { 3, "PEER_FLOOD",
              "Not confirmed: check the chat before resending" },
            { 2, "USER_BANNED_IN_CHANNEL",
              "Not sent: you cannot write in this chat" },
            { 2, "CHAT_WRITE_FORBIDDEN",
              "Not sent: you cannot write in this chat" },
            { 2, "PRIVACY_PREMIUM_REQUIRED",
              "Not sent: only their contacts can write" },
            { 2, "USER_IS_BLOCKED", "Not sent: this person has blocked you" },
            { 2, "INPUT_USER_DEACTIVATED",
              "Not sent: this account was deleted" },
            { 2, "SLOWMODE_WAIT_30", "Not sent: slow mode, wait 30 s" },
            { 2, "FLOOD_WAIT_417",
              "Not sent: too many messages, wait 417 s" },
            { 2, "ENTITY_BOUNDS_INVALID",
              "Not sent: Telegram refused the formatting" },
            { 2, "SOMETHING_NEW", "Not sent: SOMETHING_NEW" },
            { 2, "A_CODE_FAR_LONGER_THAN_ANY_STATUS_LINE_COULD_EVER_HOLD",
              "Not sent: A_CODE_FAR_LONGER_THAN_ANY_STATUS_LI" },
        };
        static const char *const codes[] = {
            "CHAT_WRITE_FORBIDDEN", "USER_BANNED_IN_CHANNEL",
            "CHAT_RESTRICTED", "CHAT_SEND_PLAIN_FORBIDDEN",
            "CHAT_GUEST_SEND_FORBIDDEN", "CHAT_ADMIN_REQUIRED",
            "CHANNEL_PRIVATE", "PRIVACY_PREMIUM_REQUIRED", "USER_IS_BLOCKED",
            "YOU_BLOCKED_USER", "PEER_FLOOD", "INPUT_USER_DEACTIVATED",
            "USER_DEACTIVATED", "MESSAGE_TOO_LONG", "MESSAGE_EMPTY",
            "ENTITY_BOUNDS_INVALID", "ENTITIES_TOO_LONG",
            "SLOWMODE_WAIT_999999999", "FLOOD_WAIT_999999999"
        };
        char line[80];
        char status[48]; /* as large as the window's status line */
        unsigned long c;

        for (c = 0UL; c < sizeof(fail) / sizeof(fail[0]); ++c) {
            tg_gui_send_failure_line(fail[c].rc, fail[c].refusal, line,
                                     sizeof(line));
            /* the English lines: checked word for word without a
               catalog (TG_CATALOG) */
            if (tg_locale_language()[0] == '\0' &&
                strcmp(line, fail[c].line) != 0) {
                printf("gui self-test: send failure case %lu wrong (%s)\n",
                       c, line);
                return 2;
            }
        }
        /* every reason it knows fits the status line whole, and none is
           left as Telegram's bare code */
        for (c = 0UL; c < sizeof(codes) / sizeof(codes[0]); ++c) {
            tg_gui_send_failure_line(2, codes[c], line, sizeof(line));
            tg_gui_send_failure_line(2, codes[c], status, sizeof(status));
            if (strlen(line) > 47U || strcmp(line, status) != 0 ||
                strstr(line, "_") != 0) {
                printf("gui self-test: send failure words wrong (%s)\n",
                       line);
                return 2;
            }
        }
    }
    /* "Message <name>": on someone else's message in a group, when the
       sender is a person; right under Reply. Nowhere else. */
    {
        static const struct {
            int group;
            int own;
            int system;
            int person;
            unsigned long from;
            int offered;
        } who[] = {
            { 1, 0, 0, 1, 77UL, 1 },
            { 1, 1, 0, 1, 77UL, 0 }, /* one's own */
            { 1, 0, 1, 1, 77UL, 0 }, /* a service line */
            { 1, 0, 0, 0, 77UL, 0 }, /* a channel writing as itself */
            { 1, 0, 0, 1, 0UL, 0 },  /* nobody named */
            { 0, 0, 0, 1, 77UL, 0 }, /* a chat with one person */
        };
        unsigned long c;
        int n;
        int i;
        int at;

        state->ctx_chat = 0;
        state->ctx_attach = 0;
        state->selected_chat = 0;
        state->message_count = 1;
        state->ctx_msg = 0;
        state->messages[0].id = 7UL;
        strcpy(state->messages[0].sender, "Anna|Bo");
        for (c = 0UL; c < sizeof(who) / sizeof(who[0]); ++c) {
            state->chats[0].is_group = who[c].group;
            state->messages[0].is_own = who[c].own;
            state->messages[0].is_system = who[c].system;
            state->messages[0].from_user = who[c].person;
            state->messages[0].from_id_lo = who[c].from;
            tg_gui_context_sender_label(state);
            n = tg_gui_context_items(state, labels, ids);
            at = -1;
            for (i = 0; i < n; ++i) {
                if (ids[i] == TG_GUI_CTX_MSG_SENDER) {
                    at = i;
                }
            }
            if ((at >= 0) != who[c].offered ||
                (at >= 0 && (strcmp(labels[at], "Message Anna/Bo") != 0 ||
                             at < 1 || ids[at - 1] != TG_GUI_CTX_REPLY)) ||
                n > TG_GUI_CTX_MENU_ITEMS) {
                printf("gui self-test: Message <name> case %lu wrong\n", c);
                return 2;
            }
        }
        /* a long name is cut, the label still fits its buffer */
        state->chats[0].is_group = 1;
        state->messages[0].is_own = 0;
        state->messages[0].is_system = 0;
        state->messages[0].from_user = 1;
        state->messages[0].from_id_lo = 77UL;
        strcpy(state->messages[0].sender,
               "A name far too long for one line of a menu");
        tg_gui_context_sender_label(state);
        if (strlen(state->ctx_sender) != 8U + 27U ||
            strcmp(state->ctx_sender + 8U + 25U, "..") != 0) {
            printf("gui self-test: Message <name> is not cut (%s)\n",
                   state->ctx_sender);
            return 2;
        }
        state->ctx_sender[0] = '\0';
        state->messages[0].from_user = 0;
        state->messages[0].from_id_lo = 0UL;
        state->messages[0].sender[0] = '\0';
        state->messages[0].id = 0UL;
        state->message_count = 0;
        state->ctx_msg = -1;
    }
    /* 0.9 step 12: the calendar. December 2026 starts on a Tuesday and
       has 31 days; February has 29 in 2024 and 2000, 28 in 2100; 1 January
       2001 was a Monday, 1 October 2023 a Sunday. */
    if (tg_gui_month_first_weekday(2026, 12) != 1 ||
        tg_gui_month_days(2026, 12) != 31 ||
        tg_gui_month_days(2024, 2) != 29 || tg_gui_month_days(2000, 2) != 29 ||
        tg_gui_month_days(2100, 2) != 28 ||
        tg_gui_month_first_weekday(2001, 1) != 0 ||
        tg_gui_month_first_weekday(2023, 10) != 6 ||
        tg_gui_month_days(2026, 13) != 0) {
        puts("gui self-test: the calendar counts the days wrong");
        return 2;
    }
    /* The paperclip's menu: Photo and File anywhere, Poll where Telegram
       takes polls (a group, a channel, Saved Messages). It opens above
       the click, never over it, and the message menu is itself again
       once it is closed. */
    {
        int kept_index = state->chats[0].index;
        int n;
        int top;

        state->selected_chat = 0;
        state->chats[0].is_group = 1;
        tg_gui_attach_menu_open(state, 200, 300, 18);
        n = tg_gui_context_items(state, labels, ids);
        top = 300 - (n * (18 + 4) + 4) - 2;
        if (!state->ctx_visible || !state->ctx_attach || n != 10 ||
            ids[0] != TG_GUI_CTX_SENDPHOTO ||
            strcmp(labels[0], TG_STR(MSG_G_PHOTO)) != 0 ||
            ids[1] != TG_GUI_CTX_SENDFILE ||
            strcmp(labels[1], TG_STR(MSG_G_FILE)) != 0 ||
            ids[2] != TG_GUI_CTX_POLL_NEW ||
            strcmp(labels[2], TG_STR(MSG_G_POLL)) != 0 ||
            ids[3] != TG_GUI_CTX_STICKER ||
            strcmp(labels[3], TG_STR(MSG_G_STICKER)) != 0 ||
            ids[4] != TG_GUI_CTX_GIF ||
            strcmp(labels[4], TG_STR(MSG_G_GIF)) != 0 ||
            ids[5] != TG_GUI_CTX_LOCATION ||
            strcmp(labels[5], TG_STR(MSG_G_LOCATION)) != 0 ||
            ids[6] != TG_GUI_CTX_DICE ||
            strcmp(labels[6], TG_STR(MSG_G_DICE)) != 0 ||
            ids[7] != TG_GUI_CTX_SEND_CONTACT ||
            strcmp(labels[7], TG_STR(MSG_G_CONTACT)) != 0 ||
            ids[8] != TG_GUI_CTX_SEND_LATER ||
            strcmp(labels[8], TG_STR(MSG_G_SEND_LATER)) != 0 ||
            ids[9] != TG_GUI_CTX_SCHEDULED ||
            strcmp(labels[9], TG_STR(MSG_G_SCHEDULED)) != 0 ||
            state->ctx_y != top ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 200, 300) != -1 ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, 298) != -1 ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, 296) !=
                TG_GUI_CTX_SCHEDULED ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, top + 1) !=
                TG_GUI_CTX_SENDPHOTO ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, top - 1) !=
                -1) {
            puts("gui self-test: the paperclip's menu is wrong");
            return 2;
        }
        state->chats[0].is_group = 0; /* a chat with one person: no poll */
        tg_gui_attach_menu_open(state, 200, 300, 18);
        n = tg_gui_context_items(state, labels, ids);
        top = 300 - (n * (18 + 4) + 4) - 2;
        if (n != 9 || ids[0] != TG_GUI_CTX_SENDPHOTO ||
            ids[1] != TG_GUI_CTX_SENDFILE ||
            ids[2] != TG_GUI_CTX_STICKER ||
            ids[5] != TG_GUI_CTX_DICE || ids[7] != TG_GUI_CTX_SEND_LATER ||
            ids[8] != TG_GUI_CTX_SCHEDULED ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, 296) !=
                TG_GUI_CTX_SCHEDULED ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, top + 1) !=
                TG_GUI_CTX_SENDPHOTO ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, top - 1) !=
                -1) {
            puts("gui self-test: the paperclip offers a poll to one person");
            return 2;
        }
        state->chats[0].index = TG_GUI_SAVED_PEER_INDEX;
        tg_gui_attach_menu_open(state, 200, 300, 18);
        n = tg_gui_context_items(state, labels, ids);
        state->chats[0].index = kept_index;
        if (n != 10 || ids[2] != TG_GUI_CTX_POLL_NEW) {
            puts("gui self-test: the paperclip has no poll in Saved Messages");
            return 2;
        }
        /* Scheduled...: the chat's waiting messages take the menu, above
           the paperclip as its own menu was, and a click picks one. */
        strcpy(state->poll_items[0], "28/11 21:30  ciao");
        strcpy(state->poll_items[1], "29/11 08:00  buongiorno");
        state->poll_item_count = 2;
        tg_gui_attach_menu_open(state, 200, 300, 18);
        tg_gui_scheduled_menu_open(state, 18);
        n = tg_gui_context_items(state, labels, ids);
        if (n != 2 || ids[0] != TG_GUI_CTX_POLL_FIRST ||
            ids[1] != TG_GUI_CTX_POLL_FIRST + 1 ||
            strcmp(labels[1], state->poll_items[1]) != 0 ||
            !state->ctx_attach || state->ctx_poll != 3 ||
            !state->ctx_visible ||
            state->ctx_y != 300 - (2 * (18 + 4) + 4) - 2 ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, 296) !=
                TG_GUI_CTX_POLL_FIRST + 1) {
            puts("gui self-test: the scheduled messages' menu is wrong");
            state->poll_item_count = 0;
            state->ctx_poll = 0;
            return 2;
        }
        /* Sticker... and GIF...: the same place, the menu of kind 5 / 6 */
        tg_gui_attach_menu_open(state, 200, 300, 18);
        tg_gui_media_menu_open(state, 18, 6);
        n = tg_gui_context_items(state, labels, ids);
        if (n != 2 || ids[1] != TG_GUI_CTX_POLL_FIRST + 1 ||
            !state->ctx_attach || state->ctx_poll != 6 ||
            tg_gui_context_menu_hit(state, 480, 320, 18, 204, 296) !=
                TG_GUI_CTX_POLL_FIRST + 1) {
            puts("gui self-test: the GIFs' menu is wrong");
            state->poll_item_count = 0;
            state->ctx_poll = 0;
            return 2;
        }
        state->poll_item_count = 0;
        state->ctx_poll = 0;
        /* near the top of the window the menu stays inside it */
        tg_gui_attach_menu_open(state, 200, 10, 18);
        if (state->ctx_y != 0) {
            puts("gui self-test: the paperclip's menu leaves the window");
            return 2;
        }
        state->ctx_visible = 0;
        state->ctx_attach = 0;
        n = tg_gui_context_items(state, labels, ids);
        if (n < 1 || ids[0] == TG_GUI_CTX_SENDPHOTO) {
            puts("gui self-test: the paperclip's menu does not go away");
            return 2;
        }
    }
    /* Formatting typed in the composer: what the transcript shows for
       each text (the internal marks in the markers' place), and the texts
       that are left exactly as typed. */
    {
        static const struct {
            const char *typed;
            const char *shown; /* 0 = not formatting */
        } md[] = {
            { "**bold**", "\034bold\034" },
            { "a **b** c", "a \034b\034 c" },
            { "__it__ and ~~no~~", "\035it\035 and \037no\037" },
            { "`code` here", "\036code\036 here" },
            { "||secret|| x", "\032secret\032 x" },
            { "[site](https://example.org/a) now",
              "\030site\030[1] now\n\031[1] https://example.org/a" },
            { "see [a b](http://x.org) and [c](https://y.org/z)",
              "see \030a b\030[1] and \030c\030[2]\n\031[1] http://x.org"
              "\n[2] https://y.org/z" },
            { "**[bold](https://b.org)**",
              "\034\030bold\030[1]\034\n\031[1] https://b.org" },
            /* the address already shown: plain words, no line for it */
            { "[https://x.org](https://x.org) ok", "https://x.org ok" },
            { "```python\nprint(1)\n```", "\036python\031\nprint(1)\036" },
            { "```c\nint a;\nint b;```", "\036c\031\nint a;\nint b;\036" },
            /* a word alone after the marker with nothing under it, or a
               line that is no single word, is code */
            { "```make```", "\036make\036" },
            { "```x = 1\ny = 2```", "\036x = 1\ny = 2\036" },
            { "**a ||b||**", "\034a \032b\032\034" },
            { "**bold __both__**", "\034bold \035both\035\034" },
            { "(**b**), \"__i__\".", "(\034b\034), \"\035i\035\"." },
            { "```\nint a;\nint b;\n```", "\036int a;\nint b;\036" },
            { "see ```x = 1``` now", "see \036x = 1\036 now" },
            { "`**not bold**`", "\036**not bold**\036" },
            { "`a **b** c`", "\036a **b** c\036" },
            { "`a `b`", "`a \036b\036" }, /* the first backtick decides */
            { "  **lead**", "\034lead\034" },
            { "**a __b** c__", "\034a __b\034 c__" }, /* no crossing */
            { "**a**__b__", "\034a\034\035b\035" },
            { "caff\xe8 **s\xec**!", "caff\xe8 \034s\xec\034!" },
            /* an emoji of the composer is a pair of bytes whose second
               can look like a marker or a bracket: it is one letter */
            { "`a\x80` b`", "\036a\x80` b\036" },
            { "**a\x81***", "\034a\x81*\034" },
            { "\x80(**b**", 0 },
            { "**b**\x80*", 0 },
            { "2 ** 3 ** 4", 0 },
            { "[1](2)", 0 },
            { "[text](ftp://x.org)", 0 },
            { "[ text](http://x.org)", 0 },
            { "[text ](http://x.org)", 0 },
            { "[text] (http://x.org)", 0 },
            { "array[i](http://x.org)", 0 },
            { "[a](http://)", 0 },
            { "[a](http://x .org)", 0 },
            { "[a\nb](http://x.org)", 0 },
            { "[](http://x.org)", 0 },
            { "[a](http://x.org", 0 },
            { "a**b**c", 0 },
            { "**a**b", 0 },
            { "**open only", 0 },
            { "** spaced **", 0 },
            { "** a**", 0 },
            { "**a **", 0 },
            { "```\n\n```", 0 },
            { "__init__.py", 0 },
            { "snake__case__name", 0 },
            { "a || b || c", 0 },
            { "http://x.org/__a__", 0 },
            { "**two\nlines**", 0 },
            { "****", 0 },
            { "``", 0 },
            { "`a\nb`", 0 },
            { "```\n```", 0 },
            { "plain text", 0 },
            { "", 0 },
        };
        tg_gui_md_span spans[TG_GUI_MD_SPANS_MAX + 2];
        char shown[160];
        char many[160];
        unsigned long c;
        int n;

        for (c = 0UL; c < sizeof(md) / sizeof(md[0]); ++c) {
            int did = tg_gui_markdown_display(md[c].typed, shown,
                                              sizeof(shown));

            if (did != (md[c].shown != 0) ||
                (did && strcmp(shown, md[c].shown) != 0)) {
                printf("gui self-test: markdown case %lu wrong (%s)\n", c,
                       md[c].typed);
                return 2;
            }
        }
        /* Where the stretches are, in bytes of the text without markers:
           what the message carries. A character of two bytes counts two
           here; the session turns the places into UTF-16 units. */
        n = tg_gui_markdown_parse("a **b** `c` ||d||", shown, sizeof(shown),
                                  spans, TG_GUI_MD_SPANS_MAX);
        if (n != 3 || strcmp(shown, "a b c d") != 0 ||
            spans[0].kind != TG_GUI_MD_BOLD || spans[0].from != 2UL ||
            spans[0].to != 3UL || spans[1].kind != TG_GUI_MD_CODE ||
            spans[1].from != 4UL || spans[1].to != 5UL ||
            spans[2].kind != TG_GUI_MD_SPOILER || spans[2].from != 6UL ||
            spans[2].to != 7UL) {
            puts("gui self-test: markdown stretches are in the wrong place");
            return 2;
        }
        /* ++words++ underline them; "C++" and "i++ ++j" do not (the
           closing mark wants no blank before it, the opening one no letter
           before it). The mark shows as the transcript's, and an edit
           writes it back as ++. */
        n = tg_gui_markdown_parse("a ++un++ b", shown, sizeof(shown), spans,
                                  TG_GUI_MD_SPANS_MAX);
        if (n != 1 || strcmp(shown, "a un b") != 0 ||
            spans[0].kind != TG_GUI_MD_UNDERLINE || spans[0].from != 2UL ||
            spans[0].to != 4UL ||
            tg_gui_markdown_parse("C++ and i++ ++j", shown, sizeof(shown),
                                  spans, TG_GUI_MD_SPANS_MAX) != 0) {
            puts("gui self-test: ++underline++ read wrong");
            return 2;
        }
        {
            static char back[64];
            static tg_gui_state ed;

            ed.markdown = 1;
            if (!tg_gui_markdown_display("a ++un++ b", back, sizeof(back)) ||
                strcmp(back, "a \027un\027 b") != 0 ||
                !tg_gui_edit_text(&ed, "a \027un\027 b", back,
                                  sizeof(back)) ||
                strcmp(back, "a ++un++ b") != 0) {
                puts("gui self-test: an underline shown, or edited, wrong");
                return 2;
            }
        }
        n = tg_gui_markdown_parse("**\xc3\xa8** ```\nx\n```", shown,
                                  sizeof(shown), spans, TG_GUI_MD_SPANS_MAX);
        if (n != 2 || strcmp(shown, "\xc3\xa8 x") != 0 ||
            spans[0].from != 0UL || spans[0].to != 2UL ||
            spans[1].kind != TG_GUI_MD_PRE || spans[1].from != 3UL ||
            spans[1].to != 4UL) {
            puts("gui self-test: markdown counts a two-byte character wrong");
            return 2;
        }
        /* The text that is sent is UTF-8 and holds no emoji pairs: a
           capital A with a grave accent ends in the byte a pair starts
           with, and is a letter all the same. */
        n = tg_gui_markdown_parse("**\xc3\x80**", shown, sizeof(shown), spans,
                                  TG_GUI_MD_SPANS_MAX);
        if (n != 1 || strcmp(shown, "\xc3\x80") != 0 ||
            spans[0].from != 0UL || spans[0].to != 2UL) {
            puts("gui self-test: markdown takes UTF-8 for an emoji pair");
            return 2;
        }
        /* More stretches than a message carries: the ones past the limit
           stay as typed. A text that does not fit is left alone. */
        many[0] = '\0';
        for (c = 0UL; c < (unsigned long)TG_GUI_MD_SPANS_MAX + 1UL; ++c) {
            strcat(many, "**a** ");
        }
        n = tg_gui_markdown_parse(many, shown, sizeof(shown), spans,
                                  TG_GUI_MD_SPANS_MAX);
        if (n != TG_GUI_MD_SPANS_MAX || strstr(shown, "**a**") == 0 ||
            strlen(shown) != (2UL * TG_GUI_MD_SPANS_MAX) + 6UL ||
            tg_gui_markdown_parse("**bold**", shown, 4UL, spans,
                                  TG_GUI_MD_SPANS_MAX) != 0 ||
            tg_gui_markdown_display("**bold**", shown, 6UL) != 0 ||
            tg_gui_markdown_display("**bold**", shown, 7UL) != 1 ||
            strcmp(shown, "\034bold\034") != 0) {
            puts("gui self-test: markdown limits are wrong");
            return 2;
        }
    }
    /* A message back in the composer for an edit: its styles as the
       markers that give them again, or the plain text and a 0 when
       saving would change how it shows. */
    {
        static const struct {
            int setting;
            const char *shown;
            const char *composer;
            int kept;
        } ed[] = {
            { 1, "\034bold\034 e \035it\035", "**bold** e __it__", 1 },
            { 1, "x \037no\037, \036code\036.", "x ~~no~~, `code`.", 1 },
            { 1, "\036a = 1;\nb = 2;\036", "```\na = 1;\nb = 2;```", 1 },
            /* a block whose first line is one word is not given a
               language by the edit; one that has a language keeps it */
            { 1, "\036make\nall\036", "```\nmake\nall```", 1 },
            { 1, "\036python\031\nprint(1)\036", "```python\nprint(1)```",
              1 },
            { 1, "\030site\030[1] now\n\031[1] https://example.org/a",
              "[site](https://example.org/a) now", 1 },
            { 1, "a \030b c\030[1] d \030e\030[2]\n\031[1] http://x.org"
                 "\n[2] https://y.org/z",
              "a [b c](http://x.org) d [e](https://y.org/z)", 1 },
            /* its address cut away: the words stay, the link goes */
            { 1, "a \030b c\030[1] d", "a b c d", 0 },
            { 1, "\034bold \035both\035\034", "**bold __both__**", 1 },
            { 1, "\034a\x80*\034 fine", "**a\x80*** fine", 1 },
            { 1, "x \032secret\032 y", "x ||secret|| y", 1 },
            { 1, "plain text", "plain text", 1 },
            { 1, "2 ** 3 e __init__.py", "2 ** 3 e __init__.py", 1 },
            { 1, "", "", 1 },
            /* bold inside a word has no marker that is understood */
            { 1, "a\034b\034c", "abc", 0 },
            { 1, "\034 spaced\034", " spaced", 0 },
            /* markers sent as text would count when saved again */
            { 1, "**x** was typed", "**x** was typed", 0 },
            /* the setting off: plain, and the styles go */
            { 0, "\034bold\034", "bold", 0 },
            { 0, "\032secret\032", "secret", 0 },
            { 0, "\030site\030[1] now\n\031[1] https://example.org/a",
              "site now", 0 },
            { 0, "\036python\031\nprint(1)\036", "python\nprint(1)", 0 },
            { 0, "**x** was typed", "**x** was typed", 1 },
            { 0, "plain text", "plain text", 1 },
        };
        char composer[64];
        int was = state->markdown;
        unsigned long c;

        for (c = 0UL; c < sizeof(ed) / sizeof(ed[0]); ++c) {
            int kept;

            state->markdown = ed[c].setting;
            kept = tg_gui_edit_text(state, ed[c].shown, composer,
                                    sizeof(composer));
            if (kept != ed[c].kept || strcmp(composer, ed[c].composer) != 0) {
                state->markdown = was;
                printf("gui self-test: edit text case %lu wrong (%s)\n", c,
                       composer);
                return 2;
            }
        }
        /* a text that does not fit with its markers goes in plain */
        state->markdown = 1;
        if (tg_gui_edit_text(state, "\034bold\034", composer, 8UL) != 0 ||
            strcmp(composer, "bold") != 0 ||
            tg_gui_edit_text(state, "\034bold\034", composer, 9UL) != 1 ||
            strcmp(composer, "**bold**") != 0) {
            state->markdown = was;
            puts("gui self-test: edit text limits are wrong");
            return 2;
        }
        state->markdown = was;
    }
    {
        static const struct {
            const char *text;
            int photo_only;
            int document;
            const char *words;
        } said[] = {
            {"[Photo]", 1, 0, ""},
            {"a caption", 0, 0, "a caption"},
            {"[mine]", 0, 0, "[mine]"},
            {"[File: a.lha (3 MB)]", 0, 1, ""},
            {"two\n[lines]\n[File: a.lha (3 MB)]", 0, 1, "two\n[lines]"},
            {"no label", 0, 1, "no label"},
            {"x\n[File: a]\n" "\031" "[1] http://a.b", 0, 1,
             "x\n" "\031" "[1] http://a.b"}};
        static tg_gui_message m;
        char words[64];
        unsigned long c;

        for (c = 0UL; c < sizeof(said) / sizeof(said[0]); ++c) {
            memset(&m, 0, sizeof(m));
            strcpy(m.text, said[c].text);
            m.photo_only = said[c].photo_only;
            m.has_document = said[c].document;
            tg_gui_message_words(&m, words, sizeof(words));
            if (strcmp(words, said[c].words) != 0) {
                printf("gui self-test: words of a message %lu wrong (%s)\n",
                       c, words);
                return 2;
            }
            if (said[c].document) {
                char again[64];

                tg_gui_message_labelled(&m, words, again, sizeof(again));
                if (strcmp(again, said[c].text) != 0) {
                    printf("gui self-test: label of a message %lu wrong "
                           "(%s)\n", c, again);
                    return 2;
                }
            }
        }
    }
    {
        char name[16];

        tg_gui_requester_name(name, sizeof(name), "Anna|Bo 100%");
        if (strcmp(name, "Anna/Bo 100") != 0) {
            printf("gui self-test: requester name wrong (%s)\n", name);
            return 2;
        }
        tg_gui_requester_name(name, sizeof(name), "A very long name indeed");
        if (strlen(name) != 15U || strcmp(name + 13, "..") != 0 ||
            strncmp(name, "A very long n", 13U) != 0) {
            printf("gui self-test: long requester name wrong (%s)\n", name);
            return 2;
        }
        tg_gui_requester_name(name, sizeof(name), "");
        if (strcmp(name, TG_STR(MSG_G_THEM)) != 0) {
            puts("gui self-test: empty requester name wrong");
            return 2;
        }
        {
            /* an emoji of the name, as the chat list keeps it */
            char with_emoji[12];

            strcpy(with_emoji, "Anna ");
            with_emoji[5] = (char)TG_GUI_EMOJI_PREFIX0;
            with_emoji[6] = (char)TG_GUI_EMOJI_INDEX_MIN;
            strcpy(with_emoji + 7, " Bo");
            tg_gui_requester_name(name, sizeof(name), with_emoji);
            if (strcmp(name, "Anna  Bo") != 0) {
                printf("gui self-test: requester name keeps an emoji (%s)\n",
                       name);
                return 2;
            }
            with_emoji[5] = '\0';
            with_emoji[4] = (char)TG_GUI_EMOJI_PREFIX0; /* "Anna" + a pair */
            with_emoji[5] = (char)TG_GUI_EMOJI_INDEX_MIN;
            with_emoji[6] = '\0';
            tg_gui_requester_name(name, sizeof(name), with_emoji);
            if (strcmp(name, "Anna") != 0) {
                printf("gui self-test: requester name ends in an emoji (%s)\n",
                       name);
                return 2;
            }
        }
    }
    return 0;
}

static int tg_gui_notify_sound_preferences_self_test(void)
{
    const char *path = "tg-gui-sound-preferences-self-test.tmp";
    const char *name = "Work:Notification Sounds/Small bell.8svx";
    char sound[TG_NOTIFY_SOUND_MAX];
    char longest[TG_NOTIFY_SOUND_MAX + 1];
    unsigned long quiet;
    FILE *file;
    int mode;
    int beep;
    int explicit_mode;
    int i;
    int ok;

    (void)remove(path);
    strcpy(sound, "stale");
    tg_notify_preferences_load(path, &mode, &beep, &explicit_mode,
                                sound, sizeof(sound), &quiet);
    ok = sound[0] == '\0' && mode == TG_NOTIFY_TITLE && !beep && !explicit_mode;
    ok = ok && quiet == 0UL &&
         tg_notify_preferences_save(path, TG_NOTIFY_POPUP_TEXT, 1, 0,
                                    name, 10UL) == 0;
    tg_notify_preferences_load(path, &mode, &beep, &explicit_mode,
                                sound, sizeof(sound), &quiet);
    ok = ok && strcmp(sound, name) == 0 && beep == 1 && explicit_mode == 0 &&
         quiet == 10UL;
    /* A phase 1 file, including CRLF and an unknown setting. */
    file = tg_file_fopen_replace(path, "wb");
    if (file == 0) {
        ok = 0;
    } else {
        fputs("mode=PoPuP\r\nbeep=ON\r\nfuture=ignored\r\n", file);
        /* a file from before the pause: none, every message rings */
        ok = fclose(file) == 0 && ok;
    }
    tg_notify_preferences_load(path, &mode, &beep, &explicit_mode,
                                sound, sizeof(sound), &quiet);
    ok = ok && sound[0] == '\0' && mode == TG_NOTIFY_POPUP && beep &&
         explicit_mode && quiet == 0UL;
    for (i = 0; i < TG_NOTIFY_SOUND_MAX - 1; ++i) {
        longest[i] = i % 11 == 7 ? ' ' : 'a';
    }
    longest[TG_NOTIFY_SOUND_MAX - 1] = '\0';
    ok = ok && tg_notify_preferences_save(path, TG_NOTIFY_TITLE, 1, 1,
                                           longest, 99999UL) == 0;
    /* An unknown physical line cannot be reinterpreted in small chunks. */
    file = fopen(path, "ab");
    if (file == 0) {
        ok = 0;
    } else {
        for (i = 0; i < 319; ++i) {
            fputc('x', file);
        }
        fputs("mode=off\n", file);
        ok = fclose(file) == 0 && ok;
    }
    tg_notify_preferences_load(path, &mode, &beep, &explicit_mode,
                                sound, sizeof(sound), &quiet);
    ok = ok && strcmp(sound, longest) == 0 && mode == TG_NOTIFY_TITLE &&
         beep && explicit_mode && quiet == TG_NOTIFY_QUIET_MAX;
    longest[TG_NOTIFY_SOUND_MAX - 1] = 'x';
    longest[TG_NOTIFY_SOUND_MAX] = '\0';
    ok = ok && tg_notify_preferences_save(path, TG_NOTIFY_OFF, 0, 1,
                                           longest, 0UL) != 0 &&
         tg_notify_preferences_save(path, TG_NOTIFY_OFF, 0, 1,
                                     "RAM:bell\nbeep=off", 0UL) != 0;
    ok = ok && tg_notify_preferences_save(path, TG_NOTIFY_TITLE, 1, 1, "",
                                           5UL) == 0;
    strcpy(sound, "stale");
    tg_notify_preferences_load(path, &mode, &beep, &explicit_mode,
                                sound, sizeof(sound), &quiet);
    ok = ok && sound[0] == '\0' && mode == TG_NOTIFY_TITLE && beep &&
         quiet == 5UL;
    /* A pause that is not a number keeps the default. */
    file = tg_file_fopen_replace(path, "wb");
    if (file == 0) {
        ok = 0;
    } else {
        fputs("beep=on\nquiet=ten\n", file);
        ok = fclose(file) == 0 && ok;
    }
    tg_notify_preferences_load(path, &mode, &beep, &explicit_mode,
                                sound, sizeof(sound), &quiet);
    ok = ok && beep && quiet == 0UL;
    (void)remove(path);
    if (!ok) {
        puts("gui self-test: sound preferences round trip/default/legacy failed");
        return 2;
    }
    return 0;
}

/* The phase 1 reader's grammar, retained here to check forward compatibility
   against the original limits rather than the new parser's own expectations. */
static int tg_gui_notify_phase1_choice(const char *path, unsigned long peer_lo)
{
    FILE *file;
    char line[320];
    char word[8];
    unsigned long hi;
    unsigned long lo;
    int used;
    int choice = TG_NOTIFY_DEFAULT;

    file = fopen(path, "rb");
    if (file != 0) {
        while (fgets(line, sizeof(line), file) != 0) {
            used = 0;
            if (sscanf(line, "%8lx %8lx %7s %n", &hi, &lo, word, &used) == 3 &&
                used != 0 && hi == 0UL && lo == peer_lo &&
                strcspn(line + used, "\r\n") < 256UL &&
                (strcmp(word, "mute") == 0 || strcmp(word, "ring") == 0)) {
                choice = strcmp(word, "mute") == 0 ? TG_NOTIFY_MUTE : TG_NOTIFY_RING;
            }
        }
        fclose(file);
    }
    return choice;
}

static int tg_gui_notify_sound_override_self_test(void)
{
    const char *path = "tg-gui-sound-overrides-self-test.tmp";
    tg_notify_override value;
    tg_notify_override read;
    FILE *file;
    int choice;
    int i;
    int ok;

    file = tg_file_fopen_replace(path, "wb");
    if (file == 0) {
        return 2;
    }
    fputs("00000000 00000001 mute\n00000000 00000002 ring\n", file);
    ok = fclose(file) == 0;
    tg_notify_override_get(path, 0UL, 1UL, &read);
    ok = ok && read.choice == TG_NOTIFY_MUTE && read.sound[0] == '\0';
    tg_notify_override_get(path, 0UL, 2UL, &read);
    ok = ok && read.choice == TG_NOTIFY_RING && read.sound[0] == '\0';
    memset(&value, 0, sizeof(value));
    strcpy(value.sound, "Sounds/two soft notes.8svx");
    for (choice = TG_NOTIFY_DEFAULT; choice <= TG_NOTIFY_RING; ++choice) {
        value.choice = choice;
        ok = ok && tg_notify_override_set(path, 0UL, 3UL, &value) == 0;
        tg_notify_override_get(path, 0UL, 3UL, &read);
        ok = ok && read.choice == choice && strcmp(read.sound, value.sound) == 0 &&
             tg_gui_notify_phase1_choice(path, 3UL) == choice;
    }
    for (i = 0; i < TG_NOTIFY_SOUND_MAX - 1; ++i) {
        value.sound[i] = i % 9 == 4 ? ' ' : 'b';
    }
    value.sound[TG_NOTIFY_SOUND_MAX - 1] = '\0';
    for (choice = TG_NOTIFY_DEFAULT; choice <= TG_NOTIFY_RING; ++choice) {
        value.choice = choice;
        ok = ok && tg_notify_override_set(path, 0UL, 3UL, &value) == 0;
        tg_notify_override_get(path, 0UL, 3UL, &read);
        ok = ok && read.choice == choice && strcmp(read.sound, value.sound) == 0 &&
             tg_gui_notify_phase1_choice(path, 3UL) == choice;
    }
    value.sound[0] = '\0';
    value.choice = TG_NOTIFY_MUTE;
    ok = ok && tg_notify_override_set(path, 0UL, 3UL, &value) == 0;
    tg_notify_override_get(path, 0UL, 3UL, &read);
    ok = ok && read.choice == TG_NOTIFY_MUTE && read.sound[0] == '\0';
    value.choice = TG_NOTIFY_DEFAULT;
    ok = ok && tg_notify_override_set(path, 0UL, 3UL, &value) == 0;
    tg_notify_override_get(path, 0UL, 3UL, &read);
    ok = ok && read.choice == TG_NOTIFY_DEFAULT && read.sound[0] == '\0';
    tg_notify_override_get(path, 0UL, 2UL, &read);
    ok = ok && read.choice == TG_NOTIFY_RING && read.sound[0] == '\0';
    strcpy(value.sound, "RAM:bad\nname");
    ok = ok && tg_notify_override_set(path, 0UL, 3UL, &value) != 0;
    memset(value.sound, 'x', sizeof(value.sound));
    ok = ok && tg_notify_override_set(path, 0UL, 3UL, &value) != 0;
    (void)remove(path);
    if (!ok) {
        puts("gui self-test: sound overrides/phase 1 compatibility failed");
        return 2;
    }
    return 0;
}

static int tg_gui_notify_sound_choice_self_test(void)
{
    static const struct {
        int ring;
        const char *chat;
        const char *global;
        const char *want;
    } cases[] = {
        { 1, "chat sound", "global sound", "chat sound" },
        { 1, "", "global sound", "global sound" },
        { 1, 0, "global sound", "global sound" },
        { 1, "", "", "" }, { 1, 0, 0, "" },
        { 0, "chat sound", "global sound", 0 }, { 0, "", "", 0 }
    };
    const char *path = "tg-gui-sound-choice-self-test.tmp";
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_notify_override value;
    char sound[TG_NOTIFY_SOUND_MAX];
    const char *got;
    unsigned long i;
    int ok = 1;

    for (i = 0UL; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        got = tg_notify_sound_choice(cases[i].ring, cases[i].chat, cases[i].global);
        if ((got == 0) != (cases[i].want == 0) ||
            (got != 0 && strcmp(got, cases[i].want) != 0)) {
            puts("gui self-test: sound choice precedence/silence failed");
            return 2;
        }
    }
    (void)remove(path);
    memset(&value, 0, sizeof(value));
    strcpy(value.sound, "chat sound");
    ok = tg_notify_override_set(path, 0UL, 42UL, &value) == 0;
    state->notify_mode = TG_NOTIFY_TITLE;
    state->notify_beep = 1;
    state->notify_away = 1;
    state->notify_override_path = path;
    strcpy(state->notify_sound, "global sound");
    for (i = 0UL; i < 3UL; ++i) {
        if (i == 2UL) {
            state->notify_sound[0] = '\0';
        }
        tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                                  0UL, 42UL + i, 0, 0, 100UL);
        ok = ok && tg_gui_notify_ring_take_sound(state, 100UL, 100UL,
                                                   sound, sizeof(sound)) &&
             strcmp(sound, i == 0UL ? "chat sound" :
                           i == 1UL ? "global sound" : "") == 0;
    }
    value.choice = TG_NOTIFY_MUTE;
    ok = ok && tg_notify_override_set(path, 0UL, 42UL, &value) == 0;
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_USER_CONSTRUCTOR,
                              0UL, 42UL, 0, 0, 200UL);
    ok = ok && !tg_gui_notify_ring_take_sound(state, 200UL, 200UL,
                                               sound, sizeof(sound));
    (void)remove(path);
    if (!ok) {
        puts("gui self-test: queued chat/global/chime/mute sound failed");
        return 2;
    }
    return 0;
}

static int tg_gui_notify_settings_self_test(void)
{
    /* messages.peerDialogs and dialog ids from tg_mtproto_login.c. A channel
       with local ring must still obey Telegram's silent and mute_until. */
    static const unsigned long words[] = {
        0x1cb5c415UL, 1UL, 0xd58a08c6UL, 0UL,
        TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR, 9UL, 9UL,
        1UL, 0UL, 0UL, 1UL, 0UL, 0UL, 0x99622c0cUL, 6UL,
        0x997275b5UL, 500UL
    };
    const char *path = "tg-gui-ring-settings-self-test.tmp";
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_notify_override value;
    tg_mtproto_dialog_peer_list list;
    tg_mtproto_tl_writer writer;
    unsigned char body[96];
    unsigned long i;
    int pass;
    int ok;

    memset(&value, 0, sizeof(value));
    value.choice = TG_GUI_NOTIFY_RING;
    (void)remove(path);
    ok = tg_gui_notify_override_set(path, 9UL, 9UL, &value) == 0;
    state->notify_override_path = path;
    state->notify_beep = 1;
    state->notify_mode = TG_GUI_NOTIFY_TITLE;
    state->notify_away = 1;
    state->notify_quiet = 30UL; /* the pause these cases measure */
    for (pass = 0; pass < 2 && ok; ++pass) {
        tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
        for (i = 0UL; i < sizeof(words) / sizeof(words[0]); ++i) {
            if (tg_mtproto_tl_write_u32(&writer,
                    pass == 1 && i == 15UL ? 0xbc799737UL : words[i]) !=
                TG_MTPROTO_TL_OK) {
                ok = 0;
            }
        }
        ok = ok && tg_mtproto_parse_dialog_peer_list(0x3371c354UL, body,
                       writer.length, &list) == TG_MTPROTO_TL_OK &&
             list.count == 1UL;
        tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR,
                                 9UL, 9UL, 0, 0, 1000UL);
        ok = ok && !tg_gui_notify_ring_take(state, 400UL, 1000UL);
        tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR,
                                 9UL, 9UL, 0, 0, 1001UL);
        ok = ok && tg_gui_notify_ring_take(state, 501UL, 1001UL) == (pass == 1);
    }
    /* The server offset jumps and then returns. Thirty local seconds, not
       those corrected timestamps, decide when this chat can ring again. */
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR,
                             9UL, 9UL, 0, 0, 1002UL);
    ok = ok && !tg_gui_notify_ring_take(state, 100000UL, 1002UL);
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR,
                             9UL, 9UL, 0, 0, 1031UL);
    ok = ok && tg_gui_notify_ring_take(state, 550UL, 1031UL);
    value.choice = TG_GUI_NOTIFY_MUTE;
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR,
                             9UL, 9UL, 0, 0, 1100UL);
    ok = ok && tg_gui_notify_override_set(path, 9UL, 9UL, &value) == 0 &&
         !tg_gui_notify_ring_take(state, 600UL, 1100UL);
    value.choice = TG_GUI_NOTIFY_DEFAULT;
    ok = ok && tg_gui_notify_override_set(path, 9UL, 9UL, &value) == 0;
    tg_gui_notify_ring_note(state, TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR,
                             9UL, 9UL, 0, 0, 1200UL);
    ok = ok && !tg_gui_notify_ring_take(state, 700UL, 1200UL);
    (void)remove(path);
    if (!ok) {
        puts("gui self-test: dialog or local sound settings bypassed");
        return 2;
    }
    return 0;
}

static int tg_gui_reactions_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_message *message = &state->messages[0];
    tg_gui_backend backend;
    tg_gui_record record;
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];
    int base;
    int wide;
    int narrow;
    int painted;
    int w;
    int i;
    int bx, by, bw, bh, ih;
    unsigned long key;
    unsigned long metrics;
    char label[16];
    int ok;

    memset(&backend, 0, sizeof(backend));
    memset(&record, 0, sizeof(record));
    record.width = 480;
    record.height = 320;
    record.line_h = 18;
    backend.context = &record;
    backend.width = tg_gui_rec_width;
    backend.height = tg_gui_rec_height;
    backend.line_height = tg_gui_rec_line_height;
    backend.text_width = tg_gui_rec_text_width;
    backend.draw_text = tg_gui_rec_text;
    backend.fill_rect = tg_gui_rec_fill;
    backend.avatar_fill = tg_gui_rec_avatar;
    backend.set_style = 0;
    state->message_count = 2;
    strcpy(message->text, "hello");
    message->id = 42UL;
    message->is_own = 1;
    strcpy(state->messages[1].text, "next");
    state->messages[1].id = 43UL;
    state->messages[1].is_own = 1;
    base = tg_gui_message_height(&backend, message, 300, 18, 0, 0);
    message->reactions.count = 4;
    for (i = 0; i < 4; ++i)
        tg_reaction_set(&message->reactions.items[i], i == 0 ? 0x1f44dUL : 0UL,
                         (unsigned long)i + 3UL, i == 0);
    wide = tg_gui_message_height(&backend, message, 300, 18, 0, 0);
    narrow = tg_gui_message_height(&backend, message, 100, 18, 0, 0);
    ok = wide == base + 24 && narrow > wide;
    memset(label, 0, sizeof(label));
    ok = ok && tg_gui_emoji_encode((unsigned long)tg_gui_emoji_index_of(0x1f44dUL),
                                    label);
    strcat(label, " 3+");
    record.watch_text[0] = label;
    record.watch_text[1] = "* 4";
    painted = tg_gui_paint_bubble(&backend, message, 0, 300, 20, 18,
                                  0, 300, -1L, -1L, 0, 0, 0, 0);
    ok = ok && painted == wide && record.watch_hits[0] == 1 &&
         record.watch_hits[1] == 1 && record.watch_y[0] > 20 + base - 6;
    /* Very narrow chips use a plain mark; clipping may omit a whole row but
       cannot draw part of it over the composer or above the viewport. */
    record.watch_hits[0] = 0;
    record.watch_text[0] = "* 3+";
    (void)tg_gui_reactions_layout(&backend, &message->reactions, 32, 18,
                                   0, 10, 10, 32, 1, &w);
    ok = ok && record.watch_hits[0] == 1 && w <= 32;
    record.watch_hits[0] = 0;
    (void)tg_gui_reactions_layout(&backend, &message->reactions, 32, 18,
                                   0, 10, 11, 31, 1, &w);
    ok = ok && record.watch_hits[0] == 0;
    /* Room at the ends of a chip: its ends are round, and the count stays
       off them (line height 18: a chip 22 high, 9 pixels at each end). */
    record.watch_hits[0] = 0;
    record.watch_text[0] = label;
    (void)tg_gui_reactions_layout(&backend, &message->reactions, 300, 18,
                                   0, 10, 0, 200, 1, &w);
    ok = ok && record.watch_hits[0] == 1 && record.watch_x[0] == 9;
    /* Who reacted: three reactions whose people Telegram named show their
       faces in place of the counts, chip by chip, overlapping by a third;
       with no room for them the counts come back. */
    {
        tg_reactions r;
        char thumb[8];

        memset(&r, 0, sizeof(r));
        r.count = 2;
        tg_reaction_set(&r.items[0], 0x1f44dUL, 2UL, 1);
        tg_reaction_set(&r.items[1], 0x2764UL, 1UL, 0);
        (void)tg_reactions_add_recent(&r, 0x2764UL, 0UL, 7UL);
        (void)tg_reactions_add_recent(&r, 0x1f44dUL, 0UL, 8UL);
        (void)tg_reactions_add_recent(&r, 0x1f44dUL, 0UL, 9UL);
        memset(thumb, 0, sizeof(thumb));
        (void)tg_gui_emoji_encode(
            (unsigned long)tg_gui_emoji_index_of(0x1f44dUL), thumb);
        record.avatars = 0;
        record.watch_hits[0] = 0;
        record.watch_hits[1] = 0;
        record.watch_text[0] = thumb;
        record.watch_text[1] = "+";
        (void)tg_gui_reactions_layout(&backend, &r, 300, 18, 0, 10, 0, 200,
                                       1, &w);
        ok = ok && record.avatars == 3 && record.watch_hits[0] == 1 &&
             record.watch_hits[1] == 1 && record.first_avatar.w == 18 &&
             record.second_avatar.x - record.first_avatar.x == 12 &&
             record.last_avatar_color == 7 % TG_GUI_AVATAR_COLORS;
        record.avatars = 0;
        (void)tg_gui_reactions_layout(&backend, &r, 40, 18, 0, 10, 0, 200,
                                       1, &w);
        ok = ok && record.avatars == 0 && w <= 40;
        if (!ok) puts("gui self-test: faces of who reacted");
        /* thumb ends with this block: the paints below must not look
           for it */
        record.watch_text[0] = 0;
        record.watch_text[1] = 0;
    }
    metrics = tg_gui_layout_metrics(&backend, 100, 18, 0);
    (void)tg_gui_message_height_kept(state, &backend, 0, 100, 18, 0, metrics);
    key = message->layout_key;
    message->reactions.count = 0;
    ok = ok && tg_gui_message_height_kept(state, &backend, 0, 100, 18, 0,
                                          metrics) < narrow &&
         message->layout_key != key;
    message->reactions.count = 4;
    strcpy(message->text, "https://example.org");
    tg_gui_paint(state, &backend);
    ok = ok && state->msg_cached == 2 &&
         tg_gui_hit_test(state, 480, 320, 18, state->tr_area_x + 10,
             state->msg_top[1] - 8) == TG_GUI_HIT_MESSAGE_BASE &&
         tg_gui_transcript_char_at(state, &backend, 18, 0,
             state->tr_area_x + 10, state->msg_top[1] - 8) == -1;
    /* Every offered reaction must exist in the sheet. Check the chooser's
       actual item geometry and ids, including the final OK entry. */
    state->ctx_visible = 1;
    state->ctx_msg = 0;
    state->ctx_react = 0;
    ok = ok && tg_gui_context_items(state, labels, ids) > 1 &&
         ids[0] == TG_GUI_CTX_REACT; /* the reactions lead the menu */
    state->ctx_react = 1;
    state->ctx_w = tg_gui_context_menu_measure(state, &backend);
    ok = ok && tg_gui_context_items(state, labels, ids) == TG_REACTION_DEFAULTS;
    tg_gui_context_box(state, TG_REACTION_DEFAULTS, 480, 320, 18,
                        &bx, &by, &bw, &bh, &ih);
    /* A grid of five emoji to a row: square cells of a line and eight. */
    ok = ok && state->ctx_w == 5 * (18 + 8) + 4 && ih == 18 + 8 &&
         bw == state->ctx_w && bh == 2 * ih + 4;
    for (i = 0; i < TG_REACTION_DEFAULTS && ok; ++i) {
        int cx = bx + 2 + (i % 5) * ih + ih / 2;
        int cy = by + 2 + (i / 5) * ih + ih / 2;

        ok = tg_gui_emoji_index_of(tg_reaction_default(i)) >= 0 &&
             tg_gui_context_menu_hit(state, 480, 320, 18, cx, cy) ==
                 TG_GUI_CTX_REACTION_FIRST + i &&
             tg_gui_context_menu_index(state, 480, 320, 18, cx, cy) == i;
    }
    if (!ok) puts("gui self-test: reaction row/layout/menu failed");
    {
        /* A chat's own list: drawable emoji in its order, up to ten; none
           allowed, or none drawable, opens nothing; all = the defaults. */
        tg_reactions_allowed allowed;

        memset(&allowed, 0, sizeof(allowed));
        allowed.mode = TG_REACTIONS_ALLOW_SOME;
        allowed.count = 3;
        allowed.cps[0] = 0x1f525UL;
        allowed.cps[1] = 0x1fae8UL; /* not in the sheet */
        allowed.cps[2] = 0x2764UL;
        ok = ok && tg_gui_react_set_choices(state, &allowed) ==
                       TG_GUI_REACT_CHOICES_OK &&
             state->react_choice_count == 2 &&
             tg_gui_react_choice_at(state, 1) == 0x2764UL &&
             tg_gui_react_choice_at(state, 2) == 0UL &&
             tg_gui_context_items(state, labels, ids) == 2;
        state->ctx_w = tg_gui_context_menu_measure(state, &backend);
        tg_gui_context_box(state, 2, 480, 320, 18, &bx, &by, &bw, &bh, &ih);
        ok = ok && tg_gui_context_menu_hit(state, 480, 320, 18,
                       bx + 2 + ih + ih / 2, by + 2 + ih / 2) ==
                       TG_GUI_CTX_REACTION_FIRST + 1 &&
             bh == ih + 4;
        allowed.count = 1;
        allowed.cps[0] = 0x1fae8UL;
        ok = ok && tg_gui_react_set_choices(state, &allowed) ==
                       TG_GUI_REACT_CHOICES_UNDRAWN;
        allowed.mode = TG_REACTIONS_ALLOW_NONE;
        ok = ok && tg_gui_react_set_choices(state, &allowed) ==
                       TG_GUI_REACT_CHOICES_NONE;
        allowed.mode = TG_REACTIONS_ALLOW_ALL;
        ok = ok && tg_gui_react_set_choices(state, &allowed) ==
                       TG_GUI_REACT_CHOICES_OK &&
             tg_gui_react_choice_at(state, 8) == tg_reaction_default(8) &&
             tg_gui_react_choice_at(state, 9) == 0UL &&
             tg_gui_context_items(state, labels, ids) ==
                 TG_REACTION_DEFAULTS &&
             ids[8] == TG_GUI_CTX_REACTION_FIRST + 8 &&
             ids[9] == TG_GUI_CTX_REACT_MORE;
        {
            /* All allowed: the arrow opens every standard reaction, ten
               to a row, in Telegram's order. Each has a glyph on the
               sheet and an emoticon where the glyph cannot be drawn. */
            int drawn = 0;
            int k;

            for (k = 0; k < TG_REACTION_STANDARD; ++k) {
                if (tg_gui_emoji_index_of(tg_reaction_standard(k)) >= 0) {
                    ++drawn;
                }
            }
            state->ctx_w = tg_gui_context_menu_measure(state, &backend);
            tg_gui_context_box(state, TG_REACTION_DEFAULTS, 480, 320, 18,
                                &bx, &by, &bw, &bh, &ih);
            ok = ok && drawn == TG_REACTION_STANDARD &&
                 state->react_choice_count == drawn &&
                 tg_gui_context_menu_hit(state, 480, 320, 18,
                     bx + 2 + 4 * ih + ih / 2, by + 2 + ih + ih / 2) ==
                     TG_GUI_CTX_REACT_MORE;
            state->react_all = 1;
            state->ctx_w = tg_gui_context_menu_measure(state, &backend);
            tg_gui_context_box(state, drawn, 480, 320, 18,
                                &bx, &by, &bw, &bh, &ih);
            ok = ok && tg_gui_context_items(state, labels, ids) == drawn &&
                 tg_gui_react_choice_at(state, 0) == tg_reaction_standard(0) &&
                 state->ctx_w == 10 * ih + 4 && bw == state->ctx_w &&
                 bh == ((drawn + 9) / 10) * ih + 4 &&
                 tg_gui_context_menu_hit(state, 480, 320, 18,
                     bx + 2 + 2 * ih + ih / 2, by + 2 + ih + ih / 2) ==
                     TG_GUI_CTX_REACTION_FIRST + 12 &&
                 tg_gui_react_choice_at(state, drawn) == 0UL;
            for (k = 0; k < drawn && ok; ++k) {
                int gi = tg_gui_emoji_index_of(tg_reaction_standard(k));

                ok = ids[k] == TG_GUI_CTX_REACTION_FIRST + k &&
                     tg_gui_react_choice_at(state, k) != 0UL &&
                     strcmp(tg_gui_session_emoji_text((unsigned long)gi),
                            "?") != 0;
            }
        }
        {
            /* A group's own list longer than the grid: nine and the arrow,
               then the whole list. */
            int k;
            int n = 0;

            memset(&allowed, 0, sizeof(allowed));
            allowed.mode = TG_REACTIONS_ALLOW_SOME;
            for (k = 0; k < TG_REACTION_STANDARD &&
                        allowed.count < TG_REACTION_ALLOWED_MAX; ++k) {
                if (tg_gui_emoji_index_of(tg_reaction_standard(k)) >= 0 &&
                    n < 12) {
                    allowed.cps[allowed.count++] = tg_reaction_standard(k);
                    ++n;
                }
            }
            ok = ok && tg_gui_react_set_choices(state, &allowed) ==
                           TG_GUI_REACT_CHOICES_OK &&
                 state->react_all == 0 && state->react_defaults == 0 &&
                 tg_gui_context_items(state, labels, ids) ==
                     TG_REACTION_DEFAULTS &&
                 tg_gui_react_choice_at(state, 8) == allowed.cps[8] &&
                 ids[9] == TG_GUI_CTX_REACT_MORE;
            state->react_all = 1;
            ok = ok && tg_gui_context_items(state, labels, ids) == 12 &&
                 tg_gui_react_choice_at(state, 11) == allowed.cps[11];
            /* Exactly ten fit with no arrow. */
            allowed.count = 10;
            ok = ok && tg_gui_react_set_choices(state, &allowed) ==
                           TG_GUI_REACT_CHOICES_OK &&
                 tg_gui_context_items(state, labels, ids) == 10 &&
                 ids[9] == TG_GUI_CTX_REACTION_FIRST + 9;
        }
        state->react_choice_count = 0;
        state->react_defaults = 0;
        state->react_all = 0;
        if (!ok) puts("gui self-test: allowed reaction choices failed");
    }
    {
        /* A full transcript drops its oldest row for each new message, so
           an open menu must follow its message, not its row, and close
           when the message is gone. */
        for (i = 0; i < 3; ++i) {
            state->messages[i].id = 10UL + (unsigned long)i;
            state->messages[i].is_system = 0;
        }
        state->message_count = 3;
        state->ctx_visible = 1;
        state->ctx_chat = 0;
        state->ctx_react = 1;
        state->ctx_msg = 1;
        state->ctx_msg_id = 11UL;
        ok = ok && tg_gui_context_follow(state) == 1 && state->ctx_msg == 1;
        state->messages[0] = state->messages[1];
        state->messages[1] = state->messages[2];
        state->messages[2].id = 13UL;
        ok = ok && tg_gui_context_follow(state) == 1 && state->ctx_msg == 0 &&
             state->ctx_react == 1;
        state->messages[0].id = 14UL;
        ok = ok && tg_gui_context_follow(state) == 0 &&
             !state->ctx_visible && !state->ctx_react && state->ctx_msg == -1;
        if (!ok) puts("gui self-test: context menu follow failed");
    }
    return ok ? 0 : 2;
}

/* The logo of About: stored pixels read back at full size, a scaled copy
   inside its range, and the dither giving each shade its share. */
static int tg_gui_logo_self_test(void)
{
    static const unsigned char two[2] = {0, 255};
    static const unsigned char five[5] = {0, 64, 128, 191, 255};
    int w = tg_gui_logo_width();
    int h = tg_gui_logo_height();
    int x;
    int y;
    int ones = 0;
    unsigned long ink = 0UL;

    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            unsigned int b = tg_logo_ink[y * TG_LOGO_STRIDE + x / 2];
            unsigned int nib = (x & 1) ? (b & 15U) : (b >> 4);

            if (tg_gui_logo_sample(w, h, x, y) != nib * 17U) {
                printf("gui self-test: logo pixel %d,%d read back wrong\n",
                       x, y);
                return 2;
            }
            ink += nib;
        }
    }
    if (ink == 0UL || tg_gui_logo_sample(1, 1, 0, 0) == 0U ||
        tg_gui_logo_sample(1, 1, 0, 0) > 255U ||
        tg_gui_logo_sample(w, h, w, 0) != 0U ||
        tg_gui_logo_sample(0, h, 0, 0) != 0U) {
        puts("gui self-test: the logo scaled out of range");
        return 2;
    }
    for (y = 0; y < 4; ++y) {
        for (x = 0; x < 4; ++x) {
            ones += tg_gui_logo_pick(two, 2, 128U, x, y);
            if (tg_gui_logo_pick(two, 2, 0U, x, y) != 0 ||
                tg_gui_logo_pick(two, 2, 255U, x, y) != 1 ||
                tg_gui_logo_pick(five, 5, 128U, x, y) != 2 ||
                tg_gui_logo_pick(five, 5, 100U, x, y) < 1 ||
                tg_gui_logo_pick(five, 5, 100U, x, y) > 2) {
                puts("gui self-test: a logo shade picked wrong");
                return 2;
            }
        }
    }
    if (ones != 8) {
        printf("gui self-test: half ink took %d of 16 cells\n", ones);
        return 2;
    }
    return 0;
}

/* The truecolour pixels: exact colours where nothing is scaled, the
   background kept outside the disc and the glyph, a blend on the edges. */
static int tg_gui_rgb_pixels_self_test(void)
{
    static unsigned char grid[4 * 4 * 3];
    static unsigned char glyph[TG_EMOJI_GLYPH_SIZE * TG_EMOJI_GLYPH_SIZE];
    unsigned char px[3];
    const unsigned char *c;
    int i;
    int ok = 1;

    for (i = 0; i < 16; ++i) {
        grid[i * 3] = (unsigned char)(i * 16);
        grid[i * 3 + 1] = (unsigned char)(255 - i * 16);
        grid[i * 3 + 2] = 77U;
    }
    /* Unscaled: inside the disc each pixel is its own source pixel. */
    px[0] = px[1] = px[2] = 9U;
    tg_gui_rgb_avatar_pixel(grid, 4, 4, 4, 1, 2, px);
    ok = ok && px[0] == grid[(2 * 4 + 1) * 3] &&
         px[1] == grid[(2 * 4 + 1) * 3 + 1] && px[2] == 77U;
    /* Outside the disc the background stays; on its edge it is a mix. */
    px[0] = px[1] = px[2] = 9U;
    tg_gui_rgb_avatar_pixel(grid, 4, 32, 32, 0, 0, px);
    ok = ok && px[0] == 9U && px[1] == 9U && px[2] == 9U;
    px[0] = px[1] = px[2] = 0U;
    tg_gui_rgb_avatar_pixel(grid, 4, 32, 32, 4, 4, px); /* a quarter in */
    ok = ok && px[2] > 0U && px[2] < 77U;
    /* Upscaled, pixel 15 of 32 samples the grid at 1 + 112/256 on both
       axes: 80, 96, 144 and 160 mix to 115 exactly. */
    px[0] = px[1] = px[2] = 0U;
    tg_gui_rgb_avatar_pixel(grid, 4, 32, 32, 15, 15, px);
    ok = ok && px[0] == 115U;
    if (!ok) {
        puts("gui self-test: truecolour avatar pixels failed");
        return 2;
    }
    memset(glyph, 0, sizeof(glyph));
    glyph[4 * TG_EMOJI_GLYPH_SIZE + 3] = 5U;
    c = tg_emoji_sheet_palette[4];
    px[0] = px[1] = px[2] = 9U;
    tg_gui_rgb_emoji_pixel(glyph, TG_EMOJI_GLYPH_SIZE, TG_EMOJI_GLYPH_SIZE,
                           3, 4, px);
    ok = px[0] == c[0] && px[1] == c[1] && px[2] == c[2];
    px[0] = px[1] = px[2] = 9U;
    tg_gui_rgb_emoji_pixel(glyph, TG_EMOJI_GLYPH_SIZE, TG_EMOJI_GLYPH_SIZE,
                           6, 4, px);
    ok = ok && px[0] == 9U && px[1] == 9U && px[2] == 9U;
    /* Twice the size, nearest: pixels 6-7 of row 8 are source pixel 3,
       pixel 8 is source pixel 4, transparent. */
    px[0] = px[1] = px[2] = 200U;
    tg_gui_rgb_emoji_pixel(glyph, 2 * TG_EMOJI_GLYPH_SIZE,
                           2 * TG_EMOJI_GLYPH_SIZE, 7, 9, px);
    ok = ok && px[0] == c[0] && px[1] == c[1] && px[2] == c[2];
    px[0] = px[1] = px[2] = 200U;
    tg_gui_rgb_emoji_pixel(glyph, 2 * TG_EMOJI_GLYPH_SIZE,
                           2 * TG_EMOJI_GLYPH_SIZE, 8, 9, px);
    ok = ok && px[0] == 200U && px[1] == 200U && px[2] == 200U;
    if (!ok) {
        puts("gui self-test: truecolour emoji pixels failed");
        return 2;
    }
    return 0;
}

static tg_gui_rect tg_gui_rec_backdrop_area;

static int tg_gui_rec_backdrop(tg_gui_backend *backend, tg_gui_rect area)
{
    (void)backend;
    tg_gui_rec_backdrop_area = area;
    return 1;
}

static int tg_gui_keymap_self_test(void)
{
    static const long ids[4] = { 1L, 2L, 3L, 4L };
    static const char defaults[4] = { 'I', 'T', 0, 'q' };
    tg_gui_keymap map;
    char out[4];
    char text[256];
    int ok;

    /* As they came: nothing chosen, nothing changes. */
    ok = tg_gui_keymap_parse("", &map) == 0;
    tg_gui_keymap_resolve(&map, ids, defaults, 4, out);
    ok = ok && out[0] == 'I' && out[1] == 'T' && out[2] == 0 &&
         out[3] == 'Q';
    /* The third takes T: the second loses it; the fourth has none. */
    ok = ok && tg_gui_keymap_parse("# a comment\n3 t\n4 -\n9x\n7 \n",
                                   &map) == 2;
    tg_gui_keymap_resolve(&map, ids, defaults, 4, out);
    ok = ok && out[0] == 'I' && out[1] == 0 && out[2] == 'T' && out[3] == 0;
    /* Written and read back the same; "*" gives the first its own back. */
    tg_gui_keymap_set(&map, 1L, 'k');
    tg_gui_keymap_set(&map, 4L, -1);
    ok = ok && tg_gui_keymap_format(&map, text, sizeof(text)) == 0 &&
         strstr(text, "\n1 K\n") != 0 &&
         tg_gui_keymap_parse(text, &map) == 2;
    tg_gui_keymap_resolve(&map, ids, defaults, 4, out);
    ok = ok && out[0] == 'K' && out[1] == 0 && out[2] == 'T' &&
         out[3] == 'Q' && tg_gui_keymap_key(' ') == 0 &&
         tg_gui_keymap_key('.') == '.';
    if (!ok) {
        puts("gui self-test: menu keys of one's own wrong");
        return 2;
    }
    return 0;
}


/* The sticker panel's picture hook for the self-test: the still of id_lo
   tg_gui_test_sticker_ready is ready, the others are not. */
static unsigned long tg_gui_test_sticker_ready;
static int tg_gui_test_sticker_calls;
static int tg_gui_test_sticker_side;

static int tg_gui_test_sticker_image(tg_gui_backend *backend,
                                     unsigned long id_hi,
                                     unsigned long id_lo, tg_gui_rect rect)
{
    (void)backend;
    (void)id_hi;
    ++tg_gui_test_sticker_calls;
    tg_gui_test_sticker_side = rect.w == rect.h ? rect.w : -1;
    return tg_gui_test_sticker_ready != 0UL &&
           id_lo == tg_gui_test_sticker_ready;
}

int tg_gui_self_test(void)
{
    static tg_gui_state state; /* over half a megabyte on a 64-bit build: not on the stack */
    tg_gui_backend backend;
    tg_gui_record record;
    int ok;

    if (tg_gui_rgb_pixels_self_test() != 0 ||
        tg_gui_keymap_self_test() != 0 ||
        tg_gui_logo_self_test() != 0 ||
        tg_gui_markup_self_test() != 0 ||
        tg_gui_plain_text_self_test() != 0 ||
        tg_gui_reactions_self_test() != 0 ||
        tg_gui_notify_policy_self_test() != 0 ||
        tg_gui_notify_override_self_test() != 0 ||
        tg_gui_notify_queue_self_test() != 0 ||
        tg_voice_self_test() != 0 ||
        tg_config_self_test() != 0 ||
        tg_gui_notify_menu_self_test() != 0 ||
        tg_gui_chat_drop_self_test() != 0 ||
        tg_gui_archive_band_self_test() != 0 ||
        tg_gui_mute_mark_self_test() != 0 ||
        tg_gui_search_result_row_self_test() != 0 ||
        tg_gui_poll_draft_self_test() != 0 ||
        tg_gui_notify_sound_preferences_self_test() != 0 ||
        tg_gui_notify_sound_override_self_test() != 0 ||
        tg_gui_notify_sound_choice_self_test() != 0 ||
        tg_gui_notify_settings_self_test() != 0) {
        return 2;
    }
    /* The pause between two background avatars: none where the last one
       came in a blink, or on a quick machine before the first; the old
       breathing space after a slow one, on any machine. */
    if (tg_gui_avatar_prefetch_gap(0UL, 1) != 0UL ||
        tg_gui_avatar_prefetch_gap(0UL, 0) != TG_GUI_AV_PREFETCH_GAP_SECONDS ||
        tg_gui_avatar_prefetch_gap(1UL, 0) != 0UL ||
        tg_gui_avatar_prefetch_gap(TG_GUI_AV_QUICK_MS, 0) != 0UL ||
        tg_gui_avatar_prefetch_gap(TG_GUI_AV_QUICK_MS + 1UL, 0) !=
            TG_GUI_AV_PREFETCH_GAP_SECONDS ||
        tg_gui_avatar_prefetch_gap(TG_GUI_AV_QUICK_MS + 1UL, 1) !=
            TG_GUI_AV_PREFETCH_GAP_SECONDS ||
        tg_gui_avatar_prefetch_gap(4000UL, 1) !=
            TG_GUI_AV_PREFETCH_GAP_SECONDS ||
        TG_GUI_AV_PREFETCH_GAP_SECONDS == 0UL) {
        puts("gui self-test: the pause between background avatars");
        return 2;
    }
    tg_gui_demo_state(&state);
    if (state.chat_count <= 0 || state.message_count <= 0) {
        puts("gui self-test: demo state empty");
        return 2;
    }
    /* Reply with part of a message selected quotes that part, its style
       marks out, for that message only: not with the selection in another
       message, not once the reply goes to another message. */
    {
        static char kept[TG_GUI_MSG_TEXT_MAX];
        unsigned long kept_id = state.messages[0].id;
        int ok;

        memcpy(kept, state.messages[0].text, sizeof(kept));
        sprintf(state.messages[0].text, "Ciao a %ctutti%c, si prova",
                TG_TEXT_MARKER_BOLD, TG_TEXT_MARKER_BOLD);
        state.messages[0].id = 42UL;
        state.sel_active = 1;
        state.sel_msg = 0;
        state.sel_a = 12; /* backwards, as a drag to the left gives it */
        state.sel_b = 5;
        ok = tg_gui_reply_quote_take(&state, 0) == 1 &&
             strcmp(state.reply_quote, "a tutti") == 0 &&
             state.reply_quote_id == 42UL;
        state.reply_to_id = 42UL;
        ok = ok && tg_gui_reply_quote_for_send(&state) == state.reply_quote;
        state.reply_to_id = 43UL;
        ok = ok && tg_gui_reply_quote_for_send(&state) == 0;
        ok = ok && (state.message_count < 2 ||
                    (tg_gui_reply_quote_take(&state, 1) == 0 &&
                     state.reply_quote[0] == '\0' &&
                     state.reply_quote_id == 0UL));
        state.sel_active = 0;
        ok = ok && tg_gui_reply_quote_take(&state, 0) == 0;
        state.reply_to_id = 0UL;
        memcpy(state.messages[0].text, kept, sizeof(kept));
        state.messages[0].id = kept_id;
        if (!ok) {
            puts("gui self-test: a reply does not quote the selection");
            return 2;
        }
    }

    memset(&record, 0, sizeof(record));
    record.width = 480;
    record.height = 320;
    record.min_x = record.width;
    record.min_y = record.height;
    record.max_x = 0;
    record.max_y = 0;
    record.forbidden = "[Photo]"; /* ready media replaces its fallback label */

    backend.context = &record;
    backend.width = tg_gui_rec_width;
    backend.height = tg_gui_rec_height;
    backend.line_height = tg_gui_rec_line_height;
    backend.font_ascent = 0; /* recorder: exercise the renderer's fallback */
    backend.font_height = 0;
    backend.popup_area = 0;
    backend.backdrop = 0;
    backend.text_width = tg_gui_rec_text_width;
    backend.glyph_image = tg_gui_rec_glyph;
    backend.fill_rect = tg_gui_rec_fill;
    backend.avatar_image = 0;
    backend.photo_image = tg_gui_rec_photo;
    backend.fill_pill = 0; /* recorder: exercise the renderer's row fallback */
    backend.round_bg = TG_GUI_PEN_WINDOW;
    /* The oldest slot is visible and the next one is active: neither may be
       evicted. Once every resident slot is protected, the cache must wait. */
    {
        int states[4] = { 1, 1, 2, 1 };
        unsigned char visible[4] = { 1U, 0U, 0U, 1U };
        unsigned long used[4] = { 1UL, 2UL, 3UL, 4UL };

        if (tg_gui_photo_cache_choose_slot(states, visible, used, 4) != 1) {
            puts("gui self-test: photo cache evicted a visible/active slot");
            return 2;
        }
        visible[1] = 1U;
        if (tg_gui_photo_cache_choose_slot(states, visible, used, 4) != -1) {
            puts("gui self-test: photo cache ignored protected slots");
            return 2;
        }
        states[2] = 0;
        if (tg_gui_photo_cache_choose_slot(states, visible, used, 4) != 2) {
            puts("gui self-test: photo cache did not prefer a free slot");
            return 2;
        }
    }
    /* Pass zero is independent from the one-at-a-time quality decoder: every
       requested slot must become a stripped preview before the first quality
       commit is allowed to run. */
    {
        tg_gui_photo_preview_test previews;
        int ready;
        int i;

        memset(&previews, 0, sizeof(previews));
        ready = tg_gui_photo_preview_prepare_all(
            6, tg_gui_photo_preview_test_prepare, &previews);
        previews.quality_commits = 1;
        if (ready != 6) {
            puts("gui self-test: stripped previews remained serialized");
            return 2;
        }
        for (i = 0; i < 6; ++i) {
            if (!previews.preview_only[i]) {
                puts("gui self-test: stripped preview tier incomplete");
                return 2;
            }
        }
    }
    /* Two cache fetches may complete back-to-back, but only the current owner
       may decode and publish. Different patterns make an accidental cross-slot
       commit visible instead of merely checking a busy flag. */
    {
        tg_gui_photo_decode_gate gate;
        unsigned char source_a[7] = { 1U, 3U, 5U, 7U, 9U, 11U, 13U };
        unsigned char source_b[7] = { 2U, 4U, 6U, 8U, 10U, 12U, 14U };
        unsigned char slot_a[7];
        unsigned char slot_b[7];
        int token_a = 1;
        int token_b = 2;

        memset(slot_a, 0, sizeof(slot_a));
        memset(slot_b, 0, sizeof(slot_b));
        tg_gui_photo_decode_gate_reset(&gate);
        if (!tg_gui_photo_decode_gate_acquire(
                &gate, &token_a, 0x11111111UL, 0x01010101UL, 0) ||
            tg_gui_photo_decode_gate_acquire(
                &gate, &token_b, 0x22222222UL, 0x02020202UL, 0)) {
            puts("gui self-test: photo decoders overlapped");
            return 2;
        }
        memcpy(slot_a, source_a, sizeof(slot_a));
        if (memcmp(slot_b, source_b, sizeof(slot_b)) == 0) {
            puts("gui self-test: queued photo committed early");
            return 2;
        }
        tg_gui_photo_decode_gate_release(&gate, &token_a);
        if (!tg_gui_photo_decode_gate_acquire(
                &gate, &token_b, 0x22222222UL, 0x02020202UL, 0)) {
            puts("gui self-test: queued photo did not acquire decoder");
            return 2;
        }
        memcpy(slot_b, source_b, sizeof(slot_b));
        if (memcmp(slot_a, source_a, sizeof(slot_a)) != 0 ||
            memcmp(slot_b, source_b, sizeof(slot_b)) != 0) {
            puts("gui self-test: photo decoder committed to wrong slot");
            return 2;
        }
        tg_gui_photo_decode_gate_release(&gate, &token_b);
    }
    /* The real scheduler measures DateStamp ticks. Drive the same controller
       with deterministic samples here: a fast machine reaches the cap, a slow
       one returns to the historical minimum, and changing slice widths cannot
       change the produced bytes. */
    {
        tg_gui_photo_pace fast;
        tg_gui_photo_pace slow;
        tg_gui_photo_pace decode;
        tg_gui_photo_pace replay;
        unsigned char source[257];
        unsigned char adaptive[257];
        unsigned char direct[257];
        unsigned long at;
        unsigned long i;

        tg_gui_photo_pace_init(&fast, 4UL, 12UL, 256UL, 120UL);
        for (i = 0UL; i < 8UL; ++i) {
            (void)tg_gui_photo_pace_observe(&fast, 20UL);
        }
        tg_gui_photo_pace_init(&slow, 4UL, 12UL, 256UL, 120UL);
        for (i = 0UL; i < 4UL; ++i) {
            (void)tg_gui_photo_pace_observe(&slow, 180UL);
        }
        if (fast.budget != fast.maximum || slow.budget != slow.minimum) {
            puts("gui self-test: adaptive photo pace did not converge");
            return 2;
        }
        /* A slow pen replay used to be charged to the decoder and pinned its
           budget to the floor. Independent clocks must let fast entropy work
           accelerate even while replay remains expensive. */
        tg_gui_photo_pace_init(&decode, 4UL, 12UL, 256UL, 120UL);
        tg_gui_photo_pace_init(&replay, 4UL, 12UL, 256UL, 120UL);
        for (i = 0UL; i < 5UL; ++i) {
            (void)tg_gui_photo_pace_observe(&decode, 20UL);
            (void)tg_gui_photo_pace_observe(&replay, 240UL);
        }
        if (decode.budget <= 12UL || replay.budget != replay.minimum) {
            puts("gui self-test: photo cost centres contaminated pacing");
            return 2;
        }
        for (i = 0UL; i < sizeof(source); ++i) {
            source[i] = (unsigned char)((i * 37UL + 11UL) & 255UL);
            direct[i] = (unsigned char)(source[i] ^ 0x5aU);
        }
        memset(adaptive, 0, sizeof(adaptive));
        tg_gui_photo_pace_init(&fast, 4UL, 4UL, 64UL, 120UL);
        at = 0UL;
        while (at < sizeof(source)) {
            unsigned long count = fast.budget;

            if (count > sizeof(source) - at) {
                count = sizeof(source) - at;
            }
            for (i = 0UL; i < count; ++i) {
                adaptive[at + i] = (unsigned char)(source[at + i] ^ 0x5aU);
            }
            at += count;
            (void)tg_gui_photo_pace_observe(&fast, 20UL);
        }
        if (memcmp(adaptive, direct, sizeof(direct)) != 0) {
            puts("gui self-test: adaptive photo slices changed output");
            return 2;
        }
    }
    /* The fast wrap breaks exactly where the character-by-character one
       did: generated texts with words, runs of spaces, newlines and emoji
       pairs, every width from 1 to 260 px, with the monospaced recording
       font and a proportional one; and at message widths (from 120 px) it
       measures well under half the characters (the same texts on every
       machine: the generator keeps to 32 bits). */
    {
        static char text[220];
        unsigned long fs[TG_GUI_WRAP_MAX_LINES];
        unsigned long fl[TG_GUI_WRAP_MAX_LINES];
        unsigned long rs[TG_GUI_WRAP_MAX_LINES];
        unsigned long rl[TG_GUI_WRAP_MAX_LINES];
        unsigned long seed = 12345UL;
        unsigned long fast_chars = 0UL;
        unsigned long linear_chars = 0UL;
        tg_gui_backend wb = backend;
        int round;

        for (round = 0; round < 60; ++round) {
            unsigned long len;
            unsigned long n;
            int font;
            int width;

            seed = (seed * 1103515245UL + 12345UL) & 0xffffffffUL;
            len = (seed >> 8) % 200UL;
            for (n = 0UL; n < len; ++n) {
                unsigned long r;

                seed = (seed * 1103515245UL + 12345UL) & 0xffffffffUL;
                r = (seed >> 9) % 40UL;
                if (r < 6UL) {
                    text[n] = ' ';
                } else if (r == 6UL) {
                    text[n] = '\n';
                } else if (r == 7UL && n + 1UL < len) {
                    tg_gui_emoji_encode((seed >> 3) % 50UL, text + n);
                    ++n;
                } else {
                    text[n] = (char)('a' + (int)(r % 26UL));
                }
            }
            text[len] = '\0';
            for (font = 0; font < 2; ++font) {
                wb.text_width = font ? tg_gui_wrap_test_width
                                     : tg_gui_rec_text_width;
                for (width = 1; width <= 260; width += 7) {
                    int a;
                    int b;
                    int l;

                    tg_gui_wrap_test_chars = 0UL;
                    a = tg_gui_wrap(&wb, text, width, fs, fl,
                                    TG_GUI_WRAP_MAX_LINES);
                    if (font && width >= 120) {
                        fast_chars += tg_gui_wrap_test_chars;
                    }
                    tg_gui_wrap_test_chars = 0UL;
                    b = tg_gui_wrap_linear(&wb, text, width, rs, rl,
                                           TG_GUI_WRAP_MAX_LINES);
                    if (font && width >= 120) {
                        linear_chars += tg_gui_wrap_test_chars;
                    }
                    if (a != b) {
                        printf("gui self-test: fast wrap gave %d lines, "
                               "not %d (round %d, width %d)\n",
                               a, b, round, width);
                        return 2;
                    }
                    for (l = 0; l < a; ++l) {
                        if (fs[l] != rs[l] || fl[l] != rl[l]) {
                            printf("gui self-test: fast wrap line %d moved "
                                   "(round %d, width %d)\n",
                                   l, round, width);
                            return 2;
                        }
                    }
                }
            }
        }
        if (fast_chars * 5UL > linear_chars * 2UL) {
            printf("gui self-test: fast wrap measured %lu characters, the "
                   "scan %lu\n", fast_chars, linear_chars);
            return 2;
        }
    }

    /* Newlines split into real lines (recording backend, wide max_width so
       only the '\n' breaks apply): "a\nbc\n\nd" -> a / bc / (blank) / d. */
    {
        unsigned long ws[8];
        unsigned long wl[8];
        int nl = tg_gui_wrap(&backend, "a\nbc\n\nd", 10000, ws, wl, 8);

        if (nl != 4 || wl[0] != 1UL || wl[1] != 2UL || wl[2] != 0UL ||
            wl[3] != 1UL) {
            puts("gui self-test: newline wrap mismatch");
            return 2;
        }
    }

    /* F8 click-to-caret mapping (recording backend: 6 px per char). */
    {
        int off;

        strcpy(state.search_query, "abc");
        state.search_caret = 0;
        /* box text starts at x=10; boundaries at 10,16,22,28 */
        off = tg_gui_search_click_caret(&state, &backend, 18, 4);
        if (off != 1) { /* 18-10=8: nearest boundary after 'a' (9.5 midpoint) */
            puts("gui self-test: search click caret mismatch");
            return 2;
        }
        off = tg_gui_search_click_caret(&state, &backend, 40, 4);
        if (off != 3) { /* beyond the text: caret at the end */
            puts("gui self-test: search click end mismatch");
            return 2;
        }
        off = tg_gui_search_click_caret(&state, &backend, 5000, 4);
        if (off != -1) { /* outside the sidebar box */
            puts("gui self-test: search click outside mismatch");
            return 2;
        }
        state.search_query[0] = '\0';
    }
    backend.avatar_fill = tg_gui_rec_avatar;
    backend.draw_text = tg_gui_rec_text;
    backend.set_style = 0; /* recorder renders plain; markers are just skipped */
    /* A channel's post says how many saw it: the eye before the count is
       nine fills inside its box, at either size, and the time row (the
       bubble with it, when that row is the widest thing) is that much
       wider. */
    {
        static tg_gui_message post;
        tg_gui_bubble_geom plain;
        tg_gui_bubble_geom seen;
        tg_gui_record rec;
        tg_gui_backend vb = backend;
        int big;

        for (big = 0; big < 2; ++big) {
            int lh = big ? 24 : 10;

            memset(&rec, 0, sizeof(rec));
            rec.width = 640;
            rec.height = 480;
            rec.min_x = rec.width;
            rec.min_y = rec.height;
            vb.context = &rec;
            tg_gui_draw_eye(&vb, TG_GUI_PEN_TEXT, 100, 60, lh);
            if (rec.fills != 9 || tg_gui_eye_width(lh) != (big ? 21 : 12) ||
                rec.min_x < 100 || rec.max_x > 100 + tg_gui_eye_width(lh) ||
                rec.min_y < 60 - 6 * (big ? 2 : 1) || rec.max_y > 60) {
                printf("gui self-test: the views eye is %d fills, x %d-%d, "
                       "y %d-%d (size %d)\n", rec.fills, rec.min_x,
                       rec.max_x, rec.min_y, rec.max_y, big);
                return 2;
            }
        }
        memset(&post, 0, sizeof(post));
        strcpy(post.text, "a");
        strcpy(post.time, "1.2K  12:00");
        tg_gui_bubble_geometry(&vb, &post, 0, 600, 10, 0, 0, &plain);
        post.has_views = 1U;
        tg_gui_bubble_geometry(&vb, &post, 0, 600, 10, 0, 0, &seen);
        if (seen.bubble_w - plain.bubble_w != tg_gui_eye_width(10)) {
            printf("gui self-test: the views eye widens the bubble by %d\n",
                   seen.bubble_w - plain.bubble_w);
            return 2;
        }
        /* A forwarded photo with no caption: the picture (here its
           stand-in, the photos being off) takes the label's place, not
           the line that says where it comes from; the stand-in is the
           label itself. */
        memset(&post, 0, sizeof(post));
        strcpy(post.text, "\035" "Forwarded from Anna" "\035" "\n"
                          "[Sticker :)]");
        post.fwd_len = 22U;
        post.has_photo = 1;
        post.photo_only = 1;
        tg_gui_bubble_geometry(&vb, &post, 0, 600, 10, 0, 0, &seen);
        post.fwd_len = 0U;
        tg_gui_bubble_geometry(&vb, &post, 0, 600, 10, 0, 0, &plain);
        post.fwd_len = 22U;
        if (seen.line_count != 1 || seen.starts[0] != 0UL ||
            plain.line_count != 0 ||
            strcmp(tg_gui_photo_placeholder(&post), "[Sticker :)]") != 0) {
            printf("gui self-test: a forwarded photo keeps %d lines, a "
                   "plain one %d\n", seen.line_count, plain.line_count);
            return 2;
        }
    }
    /* Each message keeps its height: a repaint with the kept heights places
       every row exactly where one working everything out again does, after
       an edit, at another width and with the emoji off too, and a second
       repaint of the same chat measures a fraction of the first. */
    {
        static const char *words =
            "the quick brown fox jumps over the lazy dog while a stock "
            "A1200 lays out a busy group one line at a time ";
        tg_gui_state *kept = tg_gui_test_scratch_state();
        static int tops[TG_GUI_MAX_MESSAGES];
        tg_gui_record rec;
        tg_gui_backend kb = backend;
        unsigned long first;
        unsigned long second;
        int step;
        int m;

        tg_gui_demo_state(kept);
        for (m = 0; m < 12 && m < TG_GUI_MAX_MESSAGES; ++m) {
            tg_gui_message *msg = &kept->messages[m];
            unsigned long len = 40UL + (unsigned long)m * 23UL;
            unsigned long k;

            memset(msg, 0, sizeof(*msg));
            strcpy(msg->sender, (m % 3) ? "Lallo" : "Henry Out");
            strcpy(msg->time, "09:14");
            msg->is_own = (m % 4) == 1;
            msg->read_state = msg->is_own ? TG_GUI_READ_SEEN : 0;
            if (m == 5) {
                strcpy(msg->reply_text, "an earlier line");
            }
            for (k = 0UL; k < len && k + 1UL < sizeof(msg->text); ++k) {
                msg->text[k] = words[k % strlen(words)];
                if ((m % 2) == 0 && k % 37UL == 20UL &&
                    k + 2UL < len && k + 2UL < sizeof(msg->text)) {
                    tg_gui_emoji_encode((unsigned long)m, msg->text + k);
                    ++k;
                }
            }
            msg->text[k] = '\0';
        }
        kept->message_count = m;
        kept->transcript_scroll = 0;
        kb.text_width = tg_gui_kept_test_width;
        tg_gui_kept_test_emoji = 1;
        for (step = 0; step < 4; ++step) {
            int cold_max;

            memset(&rec, 0, sizeof(rec));
            rec.width = step >= 2 ? 520 : 640; /* step 3: only the emoji */
            rec.height = 480;
            rec.min_x = rec.width;
            rec.min_y = rec.height;
            kb.context = &rec;
            if (step == 1) {
                strcat(kept->messages[3].text, " and one more line");
            }
            if (step == 3) {
                tg_gui_set_emoji_enabled(kept, 0);
                tg_gui_kept_test_emoji = 0;
            }
            /* the kept heights, then everything worked out again */
            tg_gui_wrap_test_chars = 0UL;
            tg_gui_paint(kept, &kb);
            first = tg_gui_wrap_test_chars;
            memcpy(tops, kept->msg_top, sizeof(int) * (size_t)m);
            cold_max = kept->sb_tr_max;
            tg_gui_wrap_test_chars = 0UL;
            tg_gui_paint(kept, &kb);
            second = tg_gui_wrap_test_chars;
            if (memcmp(tops, kept->msg_top, sizeof(int) * (size_t)m) != 0 ||
                cold_max != kept->sb_tr_max) {
                printf("gui self-test: kept heights moved rows (step %d)\n",
                       step);
                return 2;
            }
            for (m = 0; m < kept->message_count; ++m) {
                kept->messages[m].layout_key = 0UL;
            }
            tg_gui_paint(kept, &kb);
            if (memcmp(tops, kept->msg_top,
                       sizeof(int) * (size_t)kept->message_count) != 0 ||
                cold_max != kept->sb_tr_max) {
                printf("gui self-test: kept heights differ from fresh ones "
                       "(step %d)\n", step);
                return 2;
            }
            m = kept->message_count;
            if (step == 0 && second * 2UL > first) {
                printf("gui self-test: a repaint with kept heights measured "
                       "%lu characters, the first %lu\n", second, first);
                return 2;
            }
        }
    }

    /* Literal URL punctuation must count towards the click target, even
       when a photo, reply or sender band precedes the body. Narrow windows
       force the URL across lines; emoji on/off changes the text line height. */
    {
        tg_gui_state *draft = tg_gui_test_scratch_state();
        const char *url = "https://example.org/a_b*c~d_e*f~g_h*i~j_image.png";
        int narrow;
        int enabled;
        int photos;
        int kind;

        for (narrow = 0; narrow <= 1; ++narrow) {
            for (enabled = 0; enabled <= 1; ++enabled) {
                for (photos = 0; photos <= 1; ++photos) {
                    for (kind = 0; kind < 3; ++kind) {
                        tg_gui_record rec;
                        tg_gui_backend b = backend;
                        tg_gui_message *m;
                        int mi = kind == 2 ? 1 : 0;

                        memset(&rec, 0, sizeof(rec));
                        tg_gui_demo_state(draft);
                        memset(draft->messages, 0, sizeof(draft->messages));
                        draft->message_count = mi + 1;
                        draft->selected_msg = -1;
                        draft->inline_photos = photos;
                        draft->emoji_enabled = enabled;
                        m = &draft->messages[mi];
                        m->id = 2UL;
                        m->is_own = kind == 1;
                        strcpy(m->sender, "Example");
                        strcpy(m->text, "*See* ");
                        strcat(m->text, url);
                        strcat(m->text, "\n[Link: Example - Image]\nDescription.");
                        strcpy(m->reply_text, "Earlier message");
                        m->has_photo = 1;
                        m->photo_ready = 1;
                        m->photo_width = 320UL;
                        m->photo_height = 180UL;
                        if (mi == 1) {
                            draft->messages[0].id = 1UL;
                            strcpy(draft->messages[0].sender, "Example");
                            strcpy(draft->messages[0].text, "Earlier message");
                        }
                        rec.width = narrow ? 480 : 1280;
                        rec.height = 720;
                        rec.font_h = 8;
                        rec.line_h = tg_gui_font_line_height(draft, 8);
                        rec.ascent = tg_gui_font_cell_ascent(draft, 8, 6);
                        rec.link_state = draft;
                        rec.link_msg = mi;
                        rec.link_text = url;
                        b.context = &rec;
                        b.font_ascent = tg_gui_rec_ascent;
                        b.font_height = tg_gui_rec_font_height;
                        tg_gui_paint(draft, &b);
                        if (rec.link_bad_hits != 0 ||
                            rec.link_chars != strlen(url)) {
                            puts("gui self-test: drawn URL glyph did not open its link");
                            return 2;
                        }
                        if (draft->photo_w[mi] <= 0 || draft->photo_h[mi] <= 0 ||
                            tg_gui_hit_test(draft, rec.width, rec.height,
                                             rec.line_h, draft->photo_x[mi] + 2,
                                             draft->photo_y[mi] + 2) !=
                                TG_GUI_HIT_PHOTO_BASE - mi) {
                            puts("gui self-test: URL click stole the picture target");
                            return 2;
                        }
                    }
                }
            }
        }
    }

    /* Every server-backed message exposes both forwarding actions. Pin the
       context-menu capacity and IDs so adding another conditional item cannot
       silently overrun the fixed arrays or drop the destination picker. */
    {
        const char *labels[TG_GUI_CTX_ITEMS_MAX];
        int ids[TG_GUI_CTX_ITEMS_MAX];
        int count;
        int i;
        int saw_saved;
        int saw_picker;
        int saw_photo_save;
        int saw_pin = 0;
        int saw_unpin = 0;

        state.ctx_msg = 0;
        state.messages[0].id = 123UL;
        state.messages[0].is_own = 1;
        state.messages[0].has_document = 1;
        state.messages[0].has_photo = 1;
        /* A file not saved yet offers Download; one that a download from
           here saved offers Open and Show in drawer in its place, which
           makes the longest menu there is. */
        state.ctx_file_saved = 0;
        count = tg_gui_context_items(&state, labels, ids);
        {
            int saw_download = 0;
            int saw_open = 0;

            for (i = 0; i < count; ++i) {
                saw_download |= ids[i] == TG_GUI_CTX_DOWNLOAD;
                saw_open |= ids[i] == TG_GUI_CTX_FILE_OPEN ||
                            ids[i] == TG_GUI_CTX_FILE_SHOW;
            }
            if (count != TG_GUI_CTX_MENU_ITEMS - 2 || !saw_download ||
                saw_open) {
                puts("gui self-test: a file not saved must offer Download");
                return 2;
            }
        }
        {
            /* One's own message in a group also offers Who read..., right
               under Delete, and that is the longest menu once its file is
               saved; with one person, or on someone else's message, it is
               not there. */
            tg_gui_chat *open_row =
                (tg_gui_chat *)tg_gui_open_chat_row(&state);
            int was_group = open_row != 0 ? open_row->is_group : 0;
            int at_delete = -1;
            int at_read = -1;
            int plain;

            for (i = 0; i < count; ++i) {
                at_read = ids[i] == TG_GUI_CTX_WHO_READ ? i : at_read;
            }
            plain = at_read < 0 && open_row != 0 && !was_group;
            if (open_row != 0) {
                open_row->is_group = 1;
            }
            state.ctx_file_saved = 1;
            count = tg_gui_context_items(&state, labels, ids);
            for (i = 0; i < count; ++i) {
                if (ids[i] == TG_GUI_CTX_DELETE) {
                    at_delete = i;
                }
                if (ids[i] == TG_GUI_CTX_WHO_READ &&
                    strcmp(labels[i], TG_STR(MSG_G_WHO_READ)) == 0) {
                    at_read = i;
                }
            }
            if (!plain || count != TG_GUI_CTX_MENU_ITEMS || at_delete < 0 ||
                at_read != at_delete + 1) {
                printf("gui self-test: Who read... in a group's own message "
                       "(%d items, at %d after %d, plain %d)\n", count,
                       at_read, at_delete, plain);
                return 2;
            }
            state.messages[0].is_own = 0;
            count = tg_gui_context_items(&state, labels, ids);
            for (i = 0; i < count; ++i) {
                if (ids[i] == TG_GUI_CTX_WHO_READ) {
                    puts("gui self-test: Who read... on someone else's "
                         "message");
                    return 2;
                }
            }
            state.messages[0].is_own = 1;
            if (open_row != 0) {
                open_row->is_group = was_group;
            }
            state.ctx_file_saved = 0;
        }
        state.ctx_file_saved = 1;
        count = tg_gui_context_items(&state, labels, ids);
        {
            int saw_download = 0;
            int at_open = -1;
            int at_show = -1;

            for (i = 0; i < count; ++i) {
                saw_download |= ids[i] == TG_GUI_CTX_DOWNLOAD;
                if (ids[i] == TG_GUI_CTX_FILE_OPEN &&
                    strcmp(labels[i], TG_STR(MSG_G_OPEN)) == 0) {
                    at_open = i;
                }
                if (ids[i] == TG_GUI_CTX_FILE_SHOW &&
                    strcmp(labels[i], TG_STR(MSG_G_SHOW_IN_DRAWER)) == 0) {
                    at_show = i;
                }
            }
            if (saw_download || at_open < 0 || at_show != at_open + 1) {
                puts("gui self-test: a saved file must offer Open and "
                     "Show in drawer");
                return 2;
            }
        }
        saw_saved = 0;
        saw_picker = 0;
        saw_photo_save = 0;
        for (i = 0; i < count; ++i) {
            if (ids[i] == TG_GUI_CTX_FORWARD_SAVED) {
                saw_saved = 1;
            } else if (ids[i] == TG_GUI_CTX_FORWARD_TO) {
                saw_picker = 1;
            } else if (ids[i] == TG_GUI_CTX_SAVE_PHOTO) {
                saw_photo_save = 1;
            } else if (ids[i] == TG_GUI_CTX_MSG_PIN) {
                saw_pin = strcmp(labels[i], TG_STR(MSG_G_PIN)) == 0;
            }
        }
        /* A message that is pinned offers Unpin in the same place. */
        state.ctx_msg_pinned = 1;
        if (tg_gui_context_items(&state, labels, ids) == count) {
            for (i = 0; i < count; ++i) {
                if (ids[i] == TG_GUI_CTX_MSG_PIN) {
                    saw_unpin = strcmp(labels[i], TG_STR(MSG_G_UNPIN)) == 0;
                }
            }
        }
        state.ctx_msg_pinned = 0;
        state.ctx_file_saved = 0;
        state.messages[0].id = 0UL;
        state.messages[0].is_own = 0;
        state.messages[0].has_document = 0;
        state.messages[0].has_photo = 0;
        /* one short of the longest: this chat is no group (no Who read) */
        if (count != TG_GUI_CTX_MENU_ITEMS - 1 || !saw_saved || !saw_picker ||
            !saw_photo_save || !saw_pin || !saw_unpin) {
            puts("gui self-test: forwarding context items missing");
            return 2;
        }
        /* A video offers Play first: with Download while it is not here,
           with Show in drawer once it is, Open left out (Play opens it),
           and the menu no longer than the longest. */
        {
            int pass;

            state.messages[0].id = 124UL;
            state.messages[0].is_own = 1;
            state.messages[0].has_document = 1;
            state.messages[0].has_photo = 1; /* the frame */
            state.messages[0].playable = 1;
            for (pass = 0; pass < 2; ++pass) {
                int at_play = -1;
                int saw_download = 0;
                int saw_open = 0;
                int saw_show = 0;

                state.ctx_file_saved = pass;
                count = tg_gui_context_items(&state, labels, ids);
                for (i = 0; i < count; ++i) {
                    if (ids[i] == TG_GUI_CTX_FILE_PLAY &&
                        strcmp(labels[i], TG_STR(MSG_G_PLAY)) == 0 && at_play < 0) {
                        at_play = i;
                    }
                    saw_download |= ids[i] == TG_GUI_CTX_DOWNLOAD;
                    saw_open |= ids[i] == TG_GUI_CTX_FILE_OPEN;
                    saw_show |= ids[i] == TG_GUI_CTX_FILE_SHOW;
                }
                if (at_play < 0 || saw_open || count > TG_GUI_CTX_MENU_ITEMS ||
                    saw_download != !pass || saw_show != pass) {
                    puts("gui self-test: a video's or a sound's menu must "
                         "offer Play");
                    return 2;
                }
            }
            /* the voice message playing: Stop in Play's place, the same
               item; another message keeps Play */
            state.messages[0].playable = 2;
            state.voice_playing_id = 124UL;
            count = tg_gui_context_items(&state, labels, ids);
            for (i = 0; i < count && ids[i] != TG_GUI_CTX_FILE_PLAY; ++i) {
            }
            if (i >= count || strcmp(labels[i], TG_STR(MSG_G_STOP)) != 0) {
                puts("gui self-test: the voice message playing has no Stop");
                return 2;
            }
            state.voice_playing_id = 125UL;
            count = tg_gui_context_items(&state, labels, ids);
            for (i = 0; i < count && ids[i] != TG_GUI_CTX_FILE_PLAY; ++i) {
            }
            if (i >= count || strcmp(labels[i], TG_STR(MSG_G_PLAY)) != 0) {
                puts("gui self-test: Stop on a voice message not playing");
                return 2;
            }
            state.voice_playing_id = 0UL;
            state.messages[0].playable = 1;
            /* A GIF someone sent: Send this GIF, still within the longest */
            state.messages[0].is_own = 0;
            state.messages[0].resend_kind = 2;
            count = tg_gui_context_items(&state, labels, ids);
            for (i = 0; i < count && ids[i] != TG_GUI_CTX_RESEND; ++i) {
            }
            state.messages[0].resend_kind = 0;
            if (i >= count || strcmp(labels[i], TG_STR(MSG_G_SEND_THIS_GIF)) != 0 ||
                count > TG_GUI_CTX_MENU_ITEMS) {
                puts("gui self-test: a GIF's menu must offer Send this GIF");
                return 2;
            }
            state.ctx_file_saved = 0;
            state.messages[0].id = 0UL;
            state.messages[0].is_own = 0;
            state.messages[0].has_document = 0;
            state.messages[0].has_photo = 0;
            state.messages[0].playable = 0;
        }
        /* The player: its line in the settings, the command that hands a
           file to it, and its file read back. */
        {
            static const char tmp_player[] = "tg-player-test.txt";
            char cmd[64];
            char value[48];
            char back[TG_NOTIFY_SOUND_MAX];

            /* The script news runs: none until one is chosen, then its
               name; a line that waits for the ARexx port. And what NEWS
               answers: nothing before any news, then the chat, a TAB and
               the text on one line, without style marks. */
            {
                char news[64];
                unsigned long seq = state.notify_seq;
                int port = state.arexx_port;
                int ok;

                state.arexx_news[0] = '\0';
                state.arexx_port = 1;
                tg_gui_settings_value(&state, TG_GUI_SET_AREXX_NEWS, value,
                                      sizeof(value));
                ok = strcmp(value, TG_STR(MSG_SETV_NO_SCRIPT)) == 0 &&
                     tg_gui_settings_kind(TG_GUI_SET_AREXX_NEWS) ==
                         TG_GUI_SET_KIND_ACTION &&
                     !tg_gui_settings_disabled(&state,
                                               TG_GUI_SET_AREXX_NEWS);
                tg_gui_copy(state.arexx_news, sizeof(state.arexx_news),
                            "Work:Rexx/news.rexx");
                tg_gui_settings_value(&state, TG_GUI_SET_AREXX_NEWS, value,
                                      sizeof(value));
                state.arexx_port = 0;
                ok = ok && strcmp(value, "news.rexx") == 0 &&
                     tg_gui_settings_disabled(&state, TG_GUI_SET_AREXX_NEWS);
                /* the script at quit, the same kind of line */
                tg_gui_copy(state.arexx_event[TG_GUI_AREXX_QUIT],
                            sizeof(state.arexx_event[0]), "S:bye.rexx");
                tg_gui_settings_value(&state, TG_GUI_SET_AREXX_QUIT, value,
                                      sizeof(value));
                ok = ok && strcmp(value, "bye.rexx") == 0 &&
                     tg_gui_settings_disabled(&state, TG_GUI_SET_AREXX_QUIT);
                state.arexx_event[TG_GUI_AREXX_QUIT][0] = '\0';
                tg_gui_settings_value(&state, TG_GUI_SET_AREXX_QUIT, value,
                                      sizeof(value));
                ok = ok && strcmp(value, TG_STR(MSG_SETV_NO_SCRIPT)) == 0 &&
                     tg_gui_settings_kind(TG_GUI_SET_AREXX_QUIT) ==
                         TG_GUI_SET_KIND_ACTION;
                {
                    /* START once, when the chats are there; OFFLINE, once,
                       for a connection really lost, not after one look, and
                       ONLINE after it */
                    static const struct {
                        int chats;
                        int open;
                        unsigned long lost;
                        int due;
                    } turns[] = {
                        {0, 0, 0UL, -1},
                        {1, 1, 0UL, TG_GUI_AREXX_START},
                        {1, 1, 0UL, -1},
                        {1, 1, 1UL, -1},
                        {1, 1, 0UL, -1},
                        {1, 1, 2UL, TG_GUI_AREXX_OFFLINE},
                        {1, 1, 3UL, -1},
                        {1, 1, 0UL, TG_GUI_AREXX_ONLINE},
                        {1, 1, 0UL, -1},
                        {1, 0, 0UL, TG_GUI_AREXX_OFFLINE},
                        {1, 0, 0UL, -1},
                        {0, 0, 0UL, -1},
                        {1, 1, 0UL, -1}
                    };
                    unsigned int t;
                    int watch = 0;

                    for (t = 0U; t < sizeof(turns) / sizeof(turns[0]); ++t) {
                        ok = ok && tg_gui_arexx_event_due(
                                       &watch, turns[t].chats, turns[t].open,
                                       turns[t].lost) == turns[t].due;
                    }
                    /* started without a connection: none was lost */
                    watch = 0;
                    ok = ok &&
                         tg_gui_arexx_event_due(&watch, 1, 0, 0UL) ==
                             TG_GUI_AREXX_START &&
                         tg_gui_arexx_event_due(&watch, 1, 0, 0UL) == -1 &&
                         tg_gui_arexx_event_due(&watch, 1, 1, 0UL) ==
                             TG_GUI_AREXX_ONLINE;
                    for (t = 0U; t < (unsigned int)TG_GUI_AREXX_EVENTS; ++t) {
                        /* a file and a word each */
                        ok = ok && (t == 0U ||
                                    strcmp(tg_gui_arexx_event_file((int)t),
                                           tg_gui_arexx_event_file(
                                               (int)t - 1)) != 0) &&
                             TG_GUI_SET_AREXX_EVENT(TG_GUI_SET_AREXX_START +
                                                    (int)t) == (int)t;
                    }
                    ok = ok &&
                         strcmp(tg_gui_arexx_event_word(TG_GUI_AREXX_OFFLINE),
                                "OFFLINE") == 0;
                }
                state.arexx_port = port;
                state.arexx_news[0] = '\0';
                state.notify_seq = 0UL;
                ok = ok && tg_gui_rexx_news_text(&state, news,
                                                 sizeof(news)) == 0 &&
                     news[0] == '\0';
                state.notify_seq = 3UL;
                sprintf(state.notify_last_name, "%cAmici%c",
                        TG_TEXT_MARKER_BOLD, TG_TEXT_MARKER_BOLD);
                strcpy(state.notify_last_text, "Anna: ciao\ntutti");
                ok = ok && tg_gui_rexx_news_text(&state, news,
                                                 sizeof(news)) == 1 &&
                     strcmp(news, "Amici\tAnna: ciao tutti") == 0;
                state.notify_seq = seq;
                state.notify_last_name[0] = '\0';
                state.notify_last_text[0] = '\0';
                if (!ok) {
                    puts("gui self-test: the news script's line or NEWS");
                    return 2;
                }
            }

            state.video_player[0] = '\0';
            tg_gui_settings_value(&state, TG_GUI_SET_PLAYER, value,
                                  sizeof(value));
            if (strcmp(value, TG_STR(MSG_SETV_WORKBENCH)) != 0 ||
                tg_gui_settings_kind(TG_GUI_SET_PLAYER) !=
                    TG_GUI_SET_KIND_ACTION) {
                puts("gui self-test: media player settings line");
                return 2;
            }
            tg_gui_copy(state.video_player, sizeof(state.video_player),
                        "Work:Video/MPlayer");
            tg_gui_settings_value(&state, TG_GUI_SET_PLAYER, value,
                                  sizeof(value));
            if (strcmp(value, "MPlayer") != 0 ||
                !tg_gui_player_command(cmd, sizeof(cmd), state.video_player,
                                       "Work:Down loads/clip.mp4") ||
                strcmp(cmd, "\"Work:Video/MPlayer\" "
                            "\"Work:Down loads/clip.mp4\"") != 0 ||
                tg_gui_player_command(cmd, sizeof(cmd), "MPlayer",
                                      "bad\"name.mp4") ||
                tg_gui_player_command(cmd, sizeof(cmd), "MPlayer",
                                      "bad*name.mp4") ||
                tg_gui_player_command(cmd, sizeof(cmd), "MPlayer",
                                      "line\nbreak.mp4") ||
                tg_gui_player_command(cmd, sizeof(cmd), "", "clip.mp4") ||
                tg_gui_player_command(cmd, 20UL, "MPlayer",
                                      "a-name-far-too-long.mp4") ||
                cmd[0] != '\0') {
                puts("gui self-test: media player command line");
                return 2;
            }
            if (tg_gui_player_save(tmp_player, state.video_player) != 0) {
                puts("gui self-test: media player not saved");
                return 2;
            }
            tg_gui_player_load(tmp_player, back, sizeof(back));
            if (strcmp(back, "Work:Video/MPlayer") != 0 ||
                tg_gui_player_save(tmp_player, "") != 0) {
                (void)remove(tmp_player);
                puts("gui self-test: media player not read back");
                return 2;
            }
            tg_gui_player_load(tmp_player, back, sizeof(back));
            state.video_player[0] = '\0';
            if (back[0] != '\0') {
                (void)remove(tmp_player);
                puts("gui self-test: media player not cleared");
                return 2;
            }
        }
    }

    /* A poll's message: Vote... right under React... while it can be
       voted, Take back vote once it is, neither when it is closed; and
       the answers in the menu's place, with Send vote when several may
       be chosen. */
    {
        const char *labels[TG_GUI_CTX_ITEMS_MAX];
        int ids[TG_GUI_CTX_ITEMS_MAX];
        int was_own = state.messages[0].is_own;
        int plain;
        int count;
        int ok_poll;
        int k;
        int stops;

        state.ctx_visible = 1;
        state.ctx_chat = 0;
        state.ctx_react = 0;
        state.ctx_poll = 0;
        state.ctx_poll_live = 0;
        state.ctx_msg = 0;
        state.messages[0].id = 123UL;
        state.messages[0].is_own = 0;
        plain = tg_gui_context_items(&state, labels, ids);
        state.messages[0].poll_id_lo = 7UL;
        state.ctx_poll_open = 0;
        state.ctx_poll_voted = 0;
        ok_poll = tg_gui_context_items(&state, labels, ids) == plain;
        state.ctx_poll_open = 1;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count == plain + 1 && count <= TG_GUI_CTX_MENU_ITEMS &&
                  ids[0] == TG_GUI_CTX_REACT && ids[1] == TG_GUI_CTX_POLL &&
                  strcmp(labels[1], TG_STR(MSG_G_VOTE)) == 0;
        state.ctx_poll_open = 0;
        state.ctx_poll_voted = 1;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count == plain + 1 &&
                  ids[1] == TG_GUI_CTX_POLL_RETRACT &&
                  strcmp(labels[1], TG_STR(MSG_G_TAKE_BACK_VOTE)) == 0;
        /* Stop poll: on one's own poll while it is open, voted or not,
           right under the vote; never on someone else's, never on a
           poll that is closed or no longer held. */
        state.ctx_poll_live = 1;
        count = tg_gui_context_items(&state, labels, ids);
        for (k = 0, stops = 0; k < count; ++k) {
            stops += ids[k] == TG_GUI_CTX_POLL_STOP;
        }
        ok_poll = ok_poll && count == plain + 1 && stops == 0;
        state.messages[0].is_own = 1;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count <= TG_GUI_CTX_MENU_ITEMS &&
                  ids[1] == TG_GUI_CTX_POLL_RETRACT &&
                  ids[2] == TG_GUI_CTX_POLL_STOP &&
                  strcmp(labels[2], TG_STR(MSG_RQ_STOP_POLL)) == 0;
        state.ctx_poll_voted = 0;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && ids[1] == TG_GUI_CTX_POLL_STOP;
        state.ctx_poll_live = 0;
        count = tg_gui_context_items(&state, labels, ids);
        for (k = 0, stops = 0; k < count; ++k) {
            stops += ids[k] == TG_GUI_CTX_POLL_STOP;
        }
        ok_poll = ok_poll && stops == 0;
        state.messages[0].is_own = 0;
        state.ctx_poll_voted = 1;
        /* Who voted...: only where the session says the names can be
           asked, under the vote and above Stop poll. */
        state.ctx_poll_names = 1;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count == plain + 2 &&
                  ids[1] == TG_GUI_CTX_POLL_RETRACT &&
                  ids[2] == TG_GUI_CTX_POLL_VOTERS &&
                  strcmp(labels[2], TG_STR(MSG_G_WHO_VOTED)) == 0;
        state.messages[0].is_own = 1;
        state.ctx_poll_live = 1;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count <= TG_GUI_CTX_MENU_ITEMS &&
                  ids[2] == TG_GUI_CTX_POLL_VOTERS &&
                  ids[3] == TG_GUI_CTX_POLL_STOP;
        state.messages[0].is_own = 0;
        state.ctx_poll_live = 0;
        state.ctx_poll_voted = 0; /* a closed poll: no vote to take back */
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count == plain + 1 &&
                  ids[1] == TG_GUI_CTX_POLL_VOTERS;
        state.ctx_poll_names = 0;
        state.ctx_poll_voted = 1;
        /* The answers: one of two, then several with their marks. */
        strcpy(state.poll_items[0], "Pizza");
        strcpy(state.poll_items[1], "Pasta");
        state.poll_item_count = 2;
        state.poll_multiple = 0;
        state.ctx_poll = 1;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count == 2 && ids[0] == TG_GUI_CTX_POLL_FIRST &&
                  ids[1] == TG_GUI_CTX_POLL_FIRST + 1 &&
                  strcmp(labels[1], "Pasta") == 0;
        state.poll_multiple = 1;
        count = tg_gui_context_items(&state, labels, ids);
        ok_poll = ok_poll && count == 3 && ids[2] == TG_GUI_CTX_POLL_SEND &&
                  strcmp(labels[2], TG_STR(MSG_G_SEND_VOTE)) == 0;
        /* No answers to show, or a message without a poll: the usual
           menu. */
        state.poll_item_count = 0;
        ok_poll = ok_poll &&
                  tg_gui_context_items(&state, labels, ids) == plain + 1;
        state.poll_item_count = 2;
        state.messages[0].poll_id_lo = 0UL;
        ok_poll = ok_poll && tg_gui_context_items(&state, labels, ids) == plain;
        state.ctx_poll = 0;
        state.ctx_poll_voted = 0;
        state.poll_item_count = 0;
        state.poll_multiple = 0;
        state.ctx_visible = 0;
        state.ctx_msg = -1;
        state.messages[0].id = 0UL;
        state.messages[0].is_own = was_own;
        if (!ok_poll) {
            puts("gui self-test: a poll's menu is wrong");
            return 2;
        }
    }

    /* A bot's buttons: a message that carries some offers "Buttons..."
       right under React, a message without them does not; once read,
       the buttons take the menu's place, one a line with the ids a
       poll's answers have, and nothing else is on it. */
    {
        const char *labels[TG_GUI_CTX_ITEMS_MAX];
        int ids[TG_GUI_CTX_ITEMS_MAX];
        tg_gui_message saved = state.messages[0];
        int saved_count = state.message_count;
        int plain;
        int count;
        int ok_keys;

        if (state.message_count < 1) {
            state.message_count = 1;
        }
        state.messages[0].id = 77UL;
        state.messages[0].is_system = 0;
        state.messages[0].poll_id_hi = 0UL;
        state.messages[0].poll_id_lo = 0UL;
        state.messages[0].buttons = 0U;
        state.ctx_visible = 1;
        state.ctx_chat = 0;
        state.ctx_react = 0;
        state.ctx_poll = 0;
        state.ctx_attach = 0;
        state.ctx_topic = 0UL;
        state.ctx_msg = 0;
        plain = tg_gui_context_items(&state, labels, ids);
        state.messages[0].buttons = 3U;
        count = tg_gui_context_items(&state, labels, ids);
        ok_keys = count == plain + 1 && ids[0] == TG_GUI_CTX_REACT &&
                  ids[1] == TG_GUI_CTX_KEYS &&
                  strcmp(labels[1], TG_STR(MSG_G_BUTTONS)) == 0 &&
                  ids[2] == TG_GUI_CTX_REPLY;
        strcpy(state.poll_items[0], "Yes");
        strcpy(state.poll_items[1], "No");
        strcpy(state.poll_items[2], "Site");
        state.poll_item_count = 3;
        state.poll_multiple = 0;
        state.ctx_poll = 2;
        count = tg_gui_context_items(&state, labels, ids);
        ok_keys = ok_keys && count == 3 &&
                  ids[0] == TG_GUI_CTX_POLL_FIRST &&
                  ids[2] == TG_GUI_CTX_POLL_FIRST + 2 &&
                  strcmp(labels[0], "Yes") == 0 &&
                  strcmp(labels[2], "Site") == 0;
        /* no button read: the message's own menu again */
        state.poll_item_count = 0;
        count = tg_gui_context_items(&state, labels, ids);
        ok_keys = ok_keys && count == plain + 1 && ids[1] == TG_GUI_CTX_KEYS;
        /* a post that takes comments offers them, under the buttons */
        state.ctx_poll = 0;
        state.messages[0].has_comments = 1U;
        count = tg_gui_context_items(&state, labels, ids);
        ok_keys = ok_keys && count == plain + 2 &&
                  ids[1] == TG_GUI_CTX_KEYS &&
                  ids[2] == TG_GUI_CTX_COMMENTS &&
                  strcmp(labels[2], TG_STR(MSG_G_COMMENTS)) == 0;
        state.messages[0].buttons = 0U;
        count = tg_gui_context_items(&state, labels, ids);
        ok_keys = ok_keys && count == plain + 1 &&
                  ids[1] == TG_GUI_CTX_COMMENTS;
        state.ctx_poll = 0;
        state.ctx_visible = 0;
        state.ctx_msg = -1;
        state.messages[0] = saved;
        state.message_count = saved_count;
        if (!ok_keys) {
            puts("gui self-test: the menu of a bot's buttons is wrong");
            return 2;
        }
    }

    /* Translate: on someone else's text, right under Copy text; not on
       one's own message, not on a service line, not where there is no
       text to translate. */
    {
        const char *labels[TG_GUI_CTX_ITEMS_MAX];
        int ids[TG_GUI_CTX_ITEMS_MAX];
        tg_gui_message saved = state.messages[0];
        int saved_count = state.message_count;
        int count;
        int at_copy = -1;
        int at_translate = -1;
        int kind;
        int i;
        int ok_translate;

        if (state.message_count < 1) {
            state.message_count = 1;
        }
        state.messages[0].id = 78UL;
        state.messages[0].is_system = 0;
        state.messages[0].is_own = 0;
        state.messages[0].buttons = 0U;
        state.messages[0].has_comments = 0U;
        strcpy(state.messages[0].text, "ciao");
        state.ctx_visible = 1;
        state.ctx_chat = 0;
        state.ctx_react = 0;
        state.ctx_poll = 0;
        state.ctx_attach = 0;
        state.ctx_topic = 0UL;
        state.ctx_msg = 0;
        count = tg_gui_context_items(&state, labels, ids);
        for (i = 0; i < count; ++i) {
            if (ids[i] == TG_GUI_CTX_COPY) {
                at_copy = i;
            }
            if (ids[i] == TG_GUI_CTX_TRANSLATE &&
                strcmp(labels[i], TG_STR(MSG_G_TRANSLATE)) == 0) {
                at_translate = i;
            }
        }
        ok_translate = at_copy >= 0 && at_translate == at_copy + 1;
        for (kind = 0; kind < 3; ++kind) {
            state.messages[0].is_own = kind == 0;
            state.messages[0].is_system = kind == 1;
            strcpy(state.messages[0].text, kind == 2 ? "" : "ciao");
            count = tg_gui_context_items(&state, labels, ids);
            for (i = 0; i < count; ++i) {
                if (ids[i] == TG_GUI_CTX_TRANSLATE) {
                    ok_translate = 0;
                }
            }
        }
        /* a photo or a file sent alone has no words to copy or translate */
        state.messages[0].is_own = 0;
        state.messages[0].is_system = 0;
        for (kind = 0; kind < 4; ++kind) {
            int words = 0;

            state.messages[0].photo_only = kind == 0;
            state.messages[0].has_photo = kind <= 1;
            state.messages[0].has_document = kind >= 2;
            strcpy(state.messages[0].text,
                   kind == 0   ? "[Photo]"
                   : kind == 1 ? "ciao"
                   : kind == 2 ? "[File: a.txt (1 KB)]"
                               : "ciao\n[File: a.txt (1 KB)]");
            count = tg_gui_context_items(&state, labels, ids);
            for (i = 0; i < count; ++i) {
                words += ids[i] == TG_GUI_CTX_COPY ||
                         ids[i] == TG_GUI_CTX_TRANSLATE;
            }
            ok_translate = ok_translate && words == (kind & 1 ? 2 : 0);
        }
        state.ctx_visible = 0;
        state.ctx_msg = -1;
        state.messages[0] = saved;
        state.message_count = saved_count;
        if (!ok_translate) {
            puts("gui self-test: Translate is not where it belongs");
            return 2;
        }
    }

    /* An empty chat with a bot: the composer says that ENTER starts it,
       in the place of its usual words; any other chat keeps those. */
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        int saved_composing = state.composing;
        int saved_start = state.bot_start;
        char saved_first = state.input[0];
        int pass;
        int ok_start = 1;

        state.composing = 0;
        state.input[0] = '\0';
        for (pass = 0; pass < 2; ++pass) {
            memset(&rec, 0, sizeof(rec));
            rec.width = 640;
            rec.height = 480;
            rec.watch_text[0] = TG_STR(MSG_G_PRESS_ENTER_TO_START_THE_BOT);
            rec.watch_text[1] = TG_STR(MSG_G_WRITE_A_MESSAGE);
            b.context = &rec;
            state.bot_start = pass == 0;
            tg_gui_paint(&state, &b);
            ok_start = ok_start &&
                       rec.watch_hits[0] == (pass == 0 ? 1 : 0) &&
                       rec.watch_hits[1] == (pass == 0 ? 0 : 1);
        }
        state.composing = saved_composing;
        state.bot_start = saved_start;
        state.input[0] = saved_first;
        if (!ok_start) {
            puts("gui self-test: an empty chat with a bot does not offer "
                 "to start it");
            return 2;
        }
    }

    /* Selecting several messages: Select in a message's menu starts it,
       a click turns a mark, Shift takes the range from the message last
       clicked (a service line is never chosen), the ids come oldest
       first and by whose they are, the bar stands in the composer's
       place with its three buttons, and the last mark gone ends it. */
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        tg_gui_message saved[4];
        const char *labels[TG_GUI_CTX_ITEMS_MAX];
        int ids[TG_GUI_CTX_ITEMS_MAX];
        unsigned long got[8];
        int saved_count = state.message_count;
        int saved_composing = state.composing;
        int saved_selected = state.selected_msg;
        unsigned long saved_reply = state.reply_to_id;
        int count;
        int lh;
        int bar_y;
        int ok_pick;
        int saw_select = 0;
        int i;

        for (i = 0; i < 4; ++i) {
            saved[i] = state.messages[i];
        }
        state.message_count = 4;
        for (i = 0; i < 4; ++i) {
            state.messages[i].id = 104UL - (unsigned long)i; /* newest first */
            state.messages[i].is_system = 0;
            state.messages[i].is_own = (i == 1 || i == 3);
            state.messages[i].picked = 0;
        }
        state.messages[2].is_system = 1; /* "Anna joined" */
        state.ctx_visible = 1;
        state.ctx_chat = 0;
        state.ctx_react = 0;
        state.ctx_poll = 0;
        state.ctx_msg = 0;
        count = tg_gui_context_items(&state, labels, ids);
        for (i = 0; i < count; ++i) {
            if (ids[i] == TG_GUI_CTX_SELECT &&
                strcmp(labels[i], TG_STR(MSG_G_SELECT)) == 0) {
                saw_select = 1;
            }
        }
        state.ctx_visible = 0;
        state.ctx_msg = -1;
        state.composing = 1;
        state.reply_to_id = 55UL;
        ok_pick = saw_select && tg_gui_pick_count(&state) == 0;
        {
            /* The gutter left of a bubble, as the last paint drew it: from
               the transcript's edge up to the bubble, not the bubble, not a
               service line, not a row the paint did not draw. */
            int saved_cached = state.msg_cached;
            int saved_area = state.tr_area_x;

            state.msg_cached = 4;
            state.tr_area_x = 240;
            state.msg_left[0] = 240; /* incoming: the bubble at the edge */
            state.msg_left[1] = 400; /* one's own: a wide gutter */
            state.msg_left[2] = 0;   /* a service line */
            state.msg_left[3] = 0;   /* not drawn */
            ok_pick = ok_pick && tg_gui_pick_gutter(&state, 0, 234) &&
                      !tg_gui_pick_gutter(&state, 0, 240) &&
                      !tg_gui_pick_gutter(&state, 0, 200) &&
                      tg_gui_pick_gutter(&state, 1, 300) &&
                      !tg_gui_pick_gutter(&state, 1, 420) &&
                      !tg_gui_pick_gutter(&state, 2, 236) &&
                      !tg_gui_pick_gutter(&state, 3, 236) &&
                      !tg_gui_pick_gutter(&state, 4, 236);
            state.msg_left[3] = 400; /* drawn, but by an older paint */
            state.msg_cached = 2;
            ok_pick = ok_pick && !tg_gui_pick_gutter(&state, 3, 300);
            state.msg_cached = saved_cached;
            state.tr_area_x = saved_area;
        }
        tg_gui_pick_begin(&state, 2); /* a service line: not a start */
        ok_pick = ok_pick && !state.pick_mode;
        tg_gui_pick_begin(&state, 0);
        ok_pick = ok_pick && state.pick_mode && !state.composing &&
                  state.reply_to_id == 0UL && tg_gui_pick_count(&state) == 1 &&
                  tg_gui_pick_toggle(&state, 2, 0) == 1 && /* service line */
                  tg_gui_pick_toggle(&state, 3, 1) == 3 && /* 0..3 less it */
                  state.messages[1].picked && !state.messages[2].picked &&
                  tg_gui_pick_ids(&state, got, 8, TG_GUI_PICK_ALL) == 3 &&
                  got[0] == 101UL && got[1] == 103UL && got[2] == 104UL &&
                  tg_gui_pick_ids(&state, got, 8, TG_GUI_PICK_OWN) == 2 &&
                  got[0] == 101UL && got[1] == 103UL &&
                  tg_gui_pick_ids(&state, got, 8, TG_GUI_PICK_OTHERS) == 1 &&
                  got[0] == 104UL &&
                  tg_gui_pick_ids(&state, got, 2, TG_GUI_PICK_ALL) == 2;
        /* The bar: how many, and the three buttons where a click finds
           them; the composer's own text is not drawn. */
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        {
            static char three[32]; /* "3 selected" in the user's language */

            tg_locale_format(three, sizeof(three), TG_STR(MSG_G_D_SELECTED),
                             3);
            rec.watch_text[0] = three;
        }
        rec.watch_text[1] = TG_STR(MSG_G_SEL_FORWARD);
        rec.watch_text[2] = TG_STR(MSG_G_DELETE);
        rec.watch_text[3] = TG_STR(MSG_W_CANCEL);
        rec.watch_text[4] = TG_STR(MSG_G_SEND);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        lh = b.line_height(&b);
        bar_y = (480 - (lh + 6)) - state.input_h + 6;
        ok_pick = ok_pick && rec.watch_hits[0] == 1 &&
                  rec.watch_hits[1] == 1 && rec.watch_hits[2] == 1 &&
                  rec.watch_hits[3] == 1 && rec.watch_hits[4] == 0 &&
                  state.pick_fw_w > 0 && state.pick_del_w > 0 &&
                  state.pick_can_w > 0 &&
                  state.pick_fw_x < state.pick_del_x &&
                  state.pick_del_x < state.pick_can_x &&
                  state.pick_can_x + state.pick_can_w <= 640 &&
                  tg_gui_hit_test(&state, 640, 480, lh, state.pick_fw_x + 2,
                                  bar_y) == TG_GUI_HIT_PICK_FORWARD &&
                  tg_gui_hit_test(&state, 640, 480, lh, state.pick_del_x + 2,
                                  bar_y) == TG_GUI_HIT_PICK_DELETE &&
                  tg_gui_hit_test(&state, 640, 480, lh, state.pick_can_x + 2,
                                  bar_y) == TG_GUI_HIT_PICK_CANCEL &&
                  tg_gui_hit_test(&state, 640, 480, lh,
                                  tg_gui_sidebar_w(640) + 30, bar_y) ==
                      TG_GUI_HIT_NONE;
        /* A plain click on a chosen one takes its mark away; the last
           one gone, the mode ends and the composer is back. */
        ok_pick = ok_pick && tg_gui_pick_toggle(&state, 0, 0) == 2 &&
                  tg_gui_pick_toggle(&state, 1, 0) == 1 &&
                  state.pick_mode && tg_gui_pick_toggle(&state, 3, 0) == 0 &&
                  !state.pick_mode;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = TG_STR(MSG_G_SEND);
        rec.watch_text[1] = TG_STR(MSG_W_CANCEL);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_pick = ok_pick && rec.watch_hits[0] == 1 &&
                  rec.watch_hits[1] == 0 &&
                  tg_gui_hit_test(&state, 640, 480, lh, 640 - 20, bar_y) ==
                      TG_GUI_HIT_SEND;
        /* Left by hand (ESC, Cancel): every mark goes. */
        tg_gui_pick_begin(&state, 1);
        (void)tg_gui_pick_toggle(&state, 3, 0);
        tg_gui_pick_end(&state);
        ok_pick = ok_pick && !state.pick_mode &&
                  !state.messages[1].picked && !state.messages[3].picked &&
                  tg_gui_pick_ids(&state, got, 8, TG_GUI_PICK_ALL) == 0;
        for (i = 0; i < 4; ++i) {
            state.messages[i] = saved[i];
        }
        state.message_count = saved_count;
        state.composing = saved_composing;
        state.selected_msg = saved_selected;
        state.reply_to_id = saved_reply;
        if (!ok_pick) {
            printf("gui self-test: selecting several messages is wrong "
                   "(%d chosen, bar %d %d %d)\n",
                   tg_gui_pick_count(&state), state.pick_fw_x,
                   state.pick_del_x, state.pick_can_x);
            return 2;
        }
    }

    /* Sender grouping: a run of incoming messages from one sender shows the
       name once. Own, system and sender-change neighbours all break the run,
       and the first message never groups. */
    {
        tg_gui_message saved0 = state.messages[0];
        tg_gui_message saved1 = state.messages[1];

        tg_gui_copy(state.messages[0].sender, sizeof(state.messages[0].sender),
                    "Mario");
        tg_gui_copy(state.messages[1].sender, sizeof(state.messages[1].sender),
                    "Mario");
        state.messages[0].is_own = 0;
        state.messages[0].is_system = 0;
        state.messages[1].is_own = 0;
        state.messages[1].is_system = 0;
        if (tg_gui_message_grouped(&state, 0) ||
            !tg_gui_message_grouped(&state, 1)) {
            puts("gui self-test: sender grouping run mismatch");
            return 2;
        }
        tg_gui_copy(state.messages[1].sender, sizeof(state.messages[1].sender),
                    "Luigi");
        if (tg_gui_message_grouped(&state, 1)) {
            puts("gui self-test: sender change must break the group");
            return 2;
        }
        tg_gui_copy(state.messages[1].sender, sizeof(state.messages[1].sender),
                    "Mario");
        state.messages[0].is_own = 1;
        if (tg_gui_message_grouped(&state, 1)) {
            puts("gui self-test: own message above must break the group");
            return 2;
        }
        state.messages[0] = saved0;
        state.messages[1] = saved1;
    }

    /* A sticker whose picture is shown is a document that is nothing but
       its picture: not a photo, not a file with a frame and a label, not
       a sticker whose picture is not there. It is drawn small, where a
       photo of the same size takes the room a photo may. */
    {
        static tg_gui_message saved; /* too big for the stack */
        tg_gui_message *m = &state.messages[0];
        tg_gui_bubble_geom geo;
        int sticker_w;
        int ok_sticker = 1;

        saved = *m;
        m->has_document = 1;
        m->has_photo = 1;
        m->photo_only = 1;
        m->photo_width = 320UL;
        m->photo_height = 320UL;
        ok_sticker = ok_sticker && tg_gui_message_is_sticker_still(m) &&
                     !tg_gui_message_is_sticker_still(0);
        tg_gui_bubble_geometry(&backend, m, 0, 600, 18, 1, 0, &geo);
        sticker_w = geo.photo_w;
        ok_sticker = ok_sticker && sticker_w == TG_GUI_STICKER_MAX_W &&
                     geo.photo_h == TG_GUI_STICKER_MAX_W;
        m->has_document = 0; /* a photo */
        tg_gui_bubble_geometry(&backend, m, 0, 600, 18, 1, 0, &geo);
        ok_sticker = ok_sticker && !tg_gui_message_is_sticker_still(m) &&
                     geo.photo_w > sticker_w;
        m->has_document = 1;
        m->photo_only = 0; /* a clip: its frame and its label */
        ok_sticker = ok_sticker && !tg_gui_message_is_sticker_still(m);
        m->photo_only = 1;
        m->has_photo = 0; /* no picture to show */
        ok_sticker = ok_sticker && !tg_gui_message_is_sticker_still(m);
        *m = saved;
        if (!ok_sticker) {
            printf("gui self-test: a sticker's picture is told or sized "
                   "wrong (%d wide)\n", sticker_w);
            return 2;
        }
    }

    /* An album: the photos sent together are parts of one block. An
       incoming one has the name above its first part and none above the
       others; the time stands under the last part only; the parts are a
       pixel apart where two messages are six. Another album, the other
       side of the chat, a new day or no album at all ends the block. */
    {
        static tg_gui_message saved[3]; /* too big for the stack */
        tg_gui_bubble_geom geo;
        int r0;
        int r1;
        int r2;
        int alone;
        int inside;
        int k;
        int ok_album = 1;

        for (k = 0; k < 3; ++k) {
            saved[k] = state.messages[k];
            tg_gui_copy(state.messages[k].sender,
                        sizeof(state.messages[k].sender), "Mario");
            tg_gui_copy(state.messages[k].time,
                        sizeof(state.messages[k].time), "12:00");
            state.messages[k].is_own = 0;
            state.messages[k].is_system = 0;
            state.messages[k].day = 0UL;
            state.messages[k].album_hi = 0UL;
            state.messages[k].album_lo = 0x77UL;
        }
        r0 = tg_gui_message_grouped(&state, 0);
        r1 = tg_gui_message_grouped(&state, 1);
        r2 = tg_gui_message_grouped(&state, 2);
        ok_album = ok_album && r0 == TG_GUI_RUN_ALBUM_NEXT &&
                   r1 == (TG_GUI_RUN_SENDER | TG_GUI_RUN_ALBUM_PREV |
                          TG_GUI_RUN_ALBUM_NEXT) &&
                   (r2 & (TG_GUI_RUN_ALBUM_PREV | TG_GUI_RUN_ALBUM_NEXT)) ==
                       TG_GUI_RUN_ALBUM_PREV;
        /* the name above the first part, none above a part that follows,
           whoever wrote the message before it */
        tg_gui_bubble_geometry(&backend, &state.messages[0], 0, 300, 18, 0,
                               r0, &geo);
        ok_album = ok_album && geo.header_h > 0;
        tg_gui_bubble_geometry(&backend, &state.messages[1], 0, 300, 18, 0,
                               TG_GUI_RUN_ALBUM_PREV, &geo);
        ok_album = ok_album && geo.header_h == 0;
        /* a part with another below it: no time row, and the small gap */
        alone = tg_gui_message_height(&backend, &state.messages[1], 300, 18,
                                      0, TG_GUI_RUN_SENDER);
        inside = tg_gui_message_height(&backend, &state.messages[1], 300, 18,
                                       0, r1);
        ok_album = ok_album &&
                   alone - inside == geo.status_gap + geo.status_h + 6 -
                                         TG_GUI_ALBUM_GAP &&
                   tg_gui_message_height(&backend, &state.messages[1], 300,
                                         18, 0,
                                         TG_GUI_RUN_SENDER |
                                             TG_GUI_RUN_ALBUM_PREV) == alone;
        /* another album below */
        state.messages[2].album_lo = 0x78UL;
        ok_album = ok_album &&
                   tg_gui_message_grouped(&state, 1) ==
                       (TG_GUI_RUN_SENDER | TG_GUI_RUN_ALBUM_PREV) &&
                   tg_gui_message_grouped(&state, 2) == TG_GUI_RUN_SENDER;
        state.messages[2].album_lo = 0x77UL;
        state.messages[2].album_hi = 1UL; /* the id is all of its 64 bits */
        ok_album = ok_album &&
                   tg_gui_message_grouped(&state, 2) == TG_GUI_RUN_SENDER;
        state.messages[2].album_hi = 0UL;
        /* the other side of the chat */
        state.messages[2].is_own = 1;
        ok_album = ok_album &&
                   tg_gui_message_grouped(&state, 1) ==
                       (TG_GUI_RUN_SENDER | TG_GUI_RUN_ALBUM_PREV) &&
                   tg_gui_message_grouped(&state, 2) == 0;
        state.messages[2].is_own = 0;
        /* a new day */
        state.messages[1].day = 20751UL;
        state.messages[2].day = 20752UL;
        ok_album = ok_album &&
                   (tg_gui_message_grouped(&state, 1) &
                    TG_GUI_RUN_ALBUM_NEXT) == 0 &&
                   tg_gui_message_grouped(&state, 2) == 0;
        state.messages[1].day = 0UL;
        state.messages[2].day = 0UL;
        /* a service line is part of nothing */
        state.messages[1].is_system = 1;
        ok_album = ok_album && tg_gui_message_grouped(&state, 0) == 0 &&
                   (tg_gui_message_grouped(&state, 2) &
                    TG_GUI_RUN_ALBUM_PREV) == 0;
        state.messages[1].is_system = 0;
        /* messages that are no album's, id 0 0, stay apart */
        for (k = 0; k < 3; ++k) {
            state.messages[k].album_lo = 0UL;
        }
        ok_album = ok_album && tg_gui_message_grouped(&state, 0) == 0 &&
                   tg_gui_message_grouped(&state, 1) == TG_GUI_RUN_SENDER;
        for (k = 0; k < 3; ++k) {
            state.messages[k] = saved[k];
        }
        if (!ok_album) {
            printf("gui self-test: an album is not one block (%d %d %d, "
                   "%d %d)\n", r0, r1, r2, alone, inside);
            return 2;
        }
    }

    /* Day lines: a line with the date opens each day (Today, Yesterday,
       the date, the year when it is another), a new day breaks a sender's
       run, a row with no time neither opens nor breaks one, and the painter
       draws each line once. Day numbers are days since 1970 plus one:
       20752 is 25 October 2026. */
    {
        tg_gui_message saved0 = state.messages[0];
        tg_gui_message saved1 = state.messages[1];
        unsigned long saved_today = state.today;
        char label[32];
        tg_gui_record rec;
        tg_gui_backend b = backend;
        int k;
        int failed = 0;

        for (k = 0; k < 2; ++k) {
            tg_gui_copy(state.messages[k].sender,
                        sizeof(state.messages[k].sender), "Mario");
            state.messages[k].is_own = 0;
            state.messages[k].is_system = 0;
        }
        state.today = 20752UL;
        state.messages[0].day = 20751UL;
        state.messages[1].day = 20752UL;
        if (!tg_gui_message_day_break(&state, 0) ||
            !tg_gui_message_day_break(&state, 1) ||
            tg_gui_message_grouped(&state, 1)) {
            failed = 1;
        }
        memset(&rec, 0, sizeof(rec));
        rec.width = 480;
        rec.height = 900; /* every row in view: the transcript sits low */
        rec.watch_text[0] = TG_STR(MSG_G_YESTERDAY);
        rec.watch_text[1] = TG_STR(MSG_G_TODAY);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        if (rec.watch_hits[0] != 1 || rec.watch_hits[1] != 1 ||
            rec.watch_y[1] <= rec.watch_y[0]) {
            printf("gui self-test: day lines drawn %d/%d at %d/%d\n",
                   rec.watch_hits[0], rec.watch_hits[1], rec.watch_y[0],
                   rec.watch_y[1]);
            failed = 1;
        }
        state.messages[1].day = 20751UL;
        if (tg_gui_message_day_break(&state, 1) ||
            !tg_gui_message_grouped(&state, 1)) {
            failed = 1;
        }
        state.messages[1].day = 0UL; /* the echo of a message just sent */
        if (tg_gui_message_day_break(&state, 1)) {
            failed = 1;
        }
        tg_gui_day_label(&state, 20752UL, label, sizeof(label));
        failed |= strcmp(label, TG_STR(MSG_G_TODAY)) != 0;
        tg_gui_day_label(&state, 20751UL, label, sizeof(label));
        failed |= strcmp(label, TG_STR(MSG_G_YESTERDAY)) != 0;
        {
            char want[32]; /* the months in the user's language */

            tg_gui_day_label(&state, 20518UL, label, sizeof(label));
            sprintf(want, "5 %.9s", TG_STR(MSG_G_MARCH));
            failed |= strcmp(label, want) != 0;
            tg_gui_day_label(&state, 20454UL, label, sizeof(label));
            sprintf(want, "31 %.9s 2025", TG_STR(MSG_G_DECEMBER));
            failed |= strcmp(label, want) != 0;
            state.today = 0UL; /* not known yet: the full date */
            tg_gui_day_label(&state, 20752UL, label, sizeof(label));
            sprintf(want, "25 %.9s 2026", TG_STR(MSG_G_OCTOBER));
            failed |= strcmp(label, want) != 0;
        }
        state.messages[0] = saved0;
        state.messages[1] = saved1;
        state.today = saved_today;
        if (failed) {
            puts("gui self-test: day lines wrong");
            return 2;
        }
    }

    /* A chat that holds a draft shows it under the name, after "Draft: ";
       a plain preview has no such label. */
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        tg_gui_chat saved_chat = state.chats[0];
        int pass;

        for (pass = 0; pass < 2; ++pass) {
            tg_gui_copy(state.chats[0].preview,
                        sizeof(state.chats[0].preview), "unsent words");
            state.chats[0].draft = pass == 0;
            state.chats[0].unread = 0;
            state.chats[0].unread_mark = 0;
            memset(&rec, 0, sizeof(rec));
            rec.width = 640;
            rec.height = 480;
            rec.watch_text[0] = TG_STR(MSG_G_DRAFT);
            rec.watch_text[1] = state.chats[0].preview;
            b.context = &rec;
            tg_gui_paint(&state, &b);
            if (rec.watch_hits[1] != 1 ||
                rec.watch_hits[0] != (pass == 0 ? 1 : 0) ||
                (pass == 0 && (rec.watch_y[0] != rec.watch_y[1] ||
                               rec.watch_x[1] <= rec.watch_x[0]))) {
                printf("gui self-test: draft row pass %d drew %d/%d at %d/%d\n",
                       pass, rec.watch_hits[0], rec.watch_hits[1],
                       rec.watch_x[0], rec.watch_x[1]);
                state.chats[0] = saved_chat;
                return 2;
            }
        }
        state.chats[0] = saved_chat;
    }

    /* A forum's topic row: its unread count sits on the line of its newest
       message, right of it, as a chat's does on a one-line row. */
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        tg_gui_chat saved0 = state.chats[0];
        tg_gui_chat saved1 = state.chats[1];
        int saved_count = state.chat_count;
        int saved_sel = state.selected_chat;

        memset(&state.chats[0], 0, sizeof(state.chats[0]));
        memset(&state.chats[1], 0, sizeof(state.chats[1]));
        tg_gui_copy(state.chats[0].name, sizeof(state.chats[0].name),
                    "All chats");
        tg_gui_copy(state.chats[0].preview, sizeof(state.chats[0].preview),
                    "Back to the chat list");
        state.chats[0].index = TG_GUI_TOPIC_BACK_INDEX;
        tg_gui_copy(state.chats[1].name, sizeof(state.chats[1].name), "News");
        tg_gui_copy(state.chats[1].preview, sizeof(state.chats[1].preview),
                    "Ann: hello there");
        tg_gui_copy(state.chats[1].time, sizeof(state.chats[1].time), "12:33");
        state.chats[1].index = 40UL;
        state.chats[1].unread = 7;
        state.chats[1].is_group = 1;
        state.chat_count = 2;
        state.selected_chat = -1;
        state.topic_view = 1;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = "7";
        rec.watch_text[1] = state.chats[1].preview;
        rec.watch_text[2] = "12:33";
        b.context = &rec;
        tg_gui_paint(&state, &b);
        state.topic_view = 0;
        state.chats[0] = saved0;
        state.chats[1] = saved1;
        state.chat_count = saved_count;
        state.selected_chat = saved_sel;
        if (rec.watch_hits[0] != 1 || rec.watch_hits[1] != 1 ||
            rec.watch_hits[2] != 1 || rec.watch_y[0] != rec.watch_y[1] ||
            rec.watch_x[0] <= rec.watch_x[1] ||
            rec.watch_y[2] >= rec.watch_y[1]) {
            printf("gui self-test: topic row drew %d/%d/%d at y %d/%d/%d\n",
                   rec.watch_hits[0], rec.watch_hits[1], rec.watch_hits[2],
                   rec.watch_y[0], rec.watch_y[1], rec.watch_y[2]);
            return 2;
        }
    }

    /* The settings panel: its lines and values, the selection that skips
       the headings, the drawing, the clicks, and the scroll when the
       window is too short for all the lines. */
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        char value[TG_GUI_NAME_MAX];
        int saved_notify = state.notify_mode;
        int saved_emoji = state.emoji_enabled;
        int saved_port = state.arexx_port;
        int saved_send = state.arexx_send;
        int ok_set = 1;
        int lines = tg_gui_settings_lines();
        int switches = 0;
        int i;

        for (i = 0; i < lines; ++i) {
            int id = tg_gui_settings_line_id(i);

            if (id != 0 &&
                tg_gui_settings_kind(id) == TG_GUI_SET_KIND_SWITCH) {
                ++switches;
            }
            /* every line has a label, and every id shows up once */
            ok_set = ok_set && tg_gui_settings_line_label(i)[0] != '\0';
        }
        /* 0.9 step 11: the skin by its name, a file's without ".skin";
           the font by name and size, or the screen's */
        tg_gui_copy(state.skin, sizeof(state.skin), "magicwb");
        tg_gui_settings_value(&state, TG_GUI_SET_SKIN, value, sizeof(value));
        ok_set = ok_set && strcmp(value, "< MagicWB >") == 0;
        tg_gui_copy(state.skin, sizeof(state.skin), "Amber.skin");
        tg_gui_settings_value(&state, TG_GUI_SET_SKIN, value, sizeof(value));
        ok_set = ok_set && strcmp(value, "< Amber >") == 0 &&
                 tg_gui_settings_kind(TG_GUI_SET_SKIN) ==
                     TG_GUI_SET_KIND_CHOICE;
        state.skin[0] = '\0';
        tg_gui_copy(state.font_name, sizeof(state.font_name), "topaz.font");
        state.font_size = 8;
        tg_gui_settings_value(&state, TG_GUI_SET_FONT, value, sizeof(value));
        ok_set = ok_set && strcmp(value, "topaz 8") == 0;
        state.font_name[0] = '\0';
        state.font_size = 0;
        tg_gui_settings_value(&state, TG_GUI_SET_FONT, value, sizeof(value));
        ok_set = ok_set && strcmp(value, TG_STR(MSG_SETV_SCREEN_FONT)) == 0;
        tg_gui_copy(state.backdrop, sizeof(state.backdrop),
                    "Work:Pictures/Sunset.jpg");
        tg_gui_settings_value(&state, TG_GUI_SET_BACKDROP, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "Sunset.jpg") == 0;
        state.backdrop[0] = '\0';
        tg_gui_settings_value(&state, TG_GUI_SET_BACKDROP, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, TG_STR(MSG_SETV_NO_BACKGROUND)) == 0;
        state.menu_keys = 3;
        tg_gui_settings_value(&state, TG_GUI_SET_KEYS, value, sizeof(value));
        {
            /* the catalog's words, not English: the self-tests run with
               each catalog too */
            char want[TG_GUI_NAME_MAX];

            tg_locale_format(want, sizeof(want), TG_STR(MSG_SETV_KEYS_CHANGED),
                             3);
            ok_set = ok_set && strcmp(value, want) == 0;
        }
        state.menu_keys = 0;
        tg_gui_settings_value(&state, TG_GUI_SET_KEYS, value, sizeof(value));
        ok_set = ok_set && strcmp(value, TG_STR(MSG_SETV_KEYS_STANDARD)) == 0 &&
                 tg_gui_settings_kind(TG_GUI_SET_KEYS) ==
                     TG_GUI_SET_KIND_ACTION;
        /* 1.0: the Cyrillic font by its name, or Latin letters; its
           keyboard switch only with a font */
        tg_gui_copy(state.cyr_font_name, sizeof(state.cyr_font_name),
                    "cyrillic.font");
        tg_gui_settings_value(&state, TG_GUI_SET_CYR_FONT, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "cyrillic") == 0 &&
                 !tg_gui_settings_disabled(&state, TG_GUI_SET_CYR_KEYS);
        state.cyr_font_name[0] = '\0';
        tg_gui_settings_value(&state, TG_GUI_SET_CYR_FONT, value,
                              sizeof(value));
        ok_set = ok_set &&
                 strcmp(value, TG_STR(MSG_SETV_LATIN_LETTERS)) == 0 &&
                 tg_gui_settings_disabled(&state, TG_GUI_SET_CYR_KEYS);
        /* 1.0: the public screen by name, the default one without */
        tg_gui_copy(state.pub_screen, sizeof(state.pub_screen), "DOPUS.1");
        tg_gui_settings_value(&state, TG_GUI_SET_PUBSCREEN, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "< DOPUS.1 >") == 0 &&
                 tg_gui_settings_kind(TG_GUI_SET_PUBSCREEN) ==
                     TG_GUI_SET_KIND_CHOICE;
        state.pub_screen[0] = '\0';
        ok_set = ok_set && lines == 44 && switches == 16 &&
                 tg_gui_settings_line_id(0) == 0 &&
                 tg_gui_settings_kind(TG_GUI_SET_NOTIFY) ==
                     TG_GUI_SET_KIND_CHOICE &&
                 tg_gui_settings_kind(TG_GUI_SET_QUIET) ==
                     TG_GUI_SET_KIND_CHOICE &&
                 tg_gui_settings_kind(TG_GUI_SET_DOWNLOAD) ==
                     TG_GUI_SET_KIND_ACTION &&
                 tg_gui_settings_kind(0) == TG_GUI_SET_KIND_HEADING;

        /* Closed: nothing selected, nothing drawn, every press is outside. */
        tg_gui_settings_show(&state, 0);
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = TG_STR(MSG_SET_TITLE);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_set = ok_set && rec.watch_hits[0] == 0 &&
                 tg_gui_settings_selected(&state) == 0 &&
                 tg_gui_settings_hit(&state, 400, 200) ==
                     TG_GUI_SET_HIT_OUTSIDE;

        /* Open: the first line that is not a heading is selected. */
        tg_gui_settings_show(&state, 1);
        state.notify_mode = TG_GUI_NOTIFY_POPUP;
        state.emoji_enabled = 0;
        state.arexx_port = 1;
        state.arexx_send = 0;
        tg_gui_copy(state.settings_download, sizeof(state.settings_download),
                    "Work:Downloads");
        ok_set = ok_set &&
                 tg_gui_settings_selected(&state) == TG_GUI_SET_NOTIFY;
        tg_gui_settings_value(&state, TG_GUI_SET_NOTIFY, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, TG_STR(MSG_SETV_COUNT_POPUP)) == 0;
        tg_gui_settings_value(&state, TG_GUI_SET_AREXX_PORT, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "[x]") == 0;
        tg_gui_settings_value(&state, TG_GUI_SET_AREXX_SEND, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "[ ]") == 0;
        tg_gui_settings_value(&state, TG_GUI_SET_DOWNLOAD, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "Work:Downloads") == 0;
        tg_gui_copy(state.notify_sound, sizeof(state.notify_sound),
                    "Work:Sounds/ding.8svx");
        tg_gui_settings_value(&state, TG_GUI_SET_SOUND_FILE, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "ding.8svx") == 0;
        state.notify_sound[0] = '\0';
        tg_gui_settings_value(&state, TG_GUI_SET_SOUND_FILE, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, TG_STR(MSG_SETV_BUILTIN_CHIME)) == 0;
        /* The pause between sounds: off unless set, any number from the
           file shown as it is, and dim while Beep is off. */
        {
            unsigned long saved_quiet = state.notify_quiet;
            int saved_beep = state.notify_beep;

            state.notify_quiet = 0UL;
            tg_gui_settings_value(&state, TG_GUI_SET_QUIET, value,
                                  sizeof(value));
            ok_set = ok_set && strcmp(value, TG_STR(MSG_SETV_OFF)) == 0;
            state.notify_quiet = 60UL;
            tg_gui_settings_value(&state, TG_GUI_SET_QUIET, value,
                                  sizeof(value));
            ok_set = ok_set && strcmp(value, TG_STR(MSG_SETV_1_MINUTE)) == 0;
            state.notify_quiet = 20UL;
            tg_gui_settings_value(&state, TG_GUI_SET_QUIET, value,
                                  sizeof(value));
            {
                char want[32];

                tg_locale_format(want, sizeof(want), TG_STR(MSG_SETV_SECONDS),
                                 20UL);
                ok_set = ok_set && strcmp(value, want) == 0;
            }
            state.notify_beep = 0;
            ok_set = ok_set &&
                     tg_gui_settings_disabled(&state, TG_GUI_SET_QUIET);
            state.notify_beep = 1;
            ok_set = ok_set &&
                     !tg_gui_settings_disabled(&state, TG_GUI_SET_QUIET);
            state.notify_quiet = saved_quiet;
            state.notify_beep = saved_beep;
        }
        /* Emoticons need emoji, SEND needs the port, and the look for
           updates a build that has a channel to look at. */
        ok_set = ok_set &&
                 tg_gui_settings_disabled(&state, TG_GUI_SET_EMOTICONS) &&
                 !tg_gui_settings_disabled(&state, TG_GUI_SET_AREXX_SEND) &&
                 !tg_gui_settings_disabled(&state, TG_GUI_SET_BEEP);
        state.update_can = 0;
        state.update_check = 1;
        tg_gui_settings_value(&state, TG_GUI_SET_UPDATES, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "[ ]") == 0 &&
                 tg_gui_settings_disabled(&state, TG_GUI_SET_UPDATES) &&
                 tg_gui_settings_kind(TG_GUI_SET_UPDATES) ==
                     TG_GUI_SET_KIND_SWITCH;
        state.update_can = 1;
        tg_gui_settings_value(&state, TG_GUI_SET_UPDATES, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "[x]") == 0 &&
                 !tg_gui_settings_disabled(&state, TG_GUI_SET_UPDATES);
        state.update_check = 0;
        tg_gui_settings_value(&state, TG_GUI_SET_UPDATES, value,
                              sizeof(value));
        ok_set = ok_set && strcmp(value, "[ ]") == 0;
        state.update_can = 0;
        /* Sticker pictures: marked only where the user wants them and the
           system can read them, and out of reach without inline photos,
           which they are a kind of. */
        {
            int saved_inline = state.inline_photos;
            int saved_stickers = state.stickers;
            int saved_can = state.sticker_can;

            state.inline_photos = 1;
            state.stickers = 1;
            state.sticker_can = 0;
            tg_gui_settings_value(&state, TG_GUI_SET_STICKERS, value,
                                  sizeof(value));
            /* Pressing the line asks for the opposite of what it shows:
               wanted, but with no datatype, it shows off, and a press
               still asks for the pictures (so the datatype is offered). */
            ok_set = ok_set && strcmp(value, "[ ]") == 0 &&
                     !tg_gui_settings_disabled(&state, TG_GUI_SET_STICKERS) &&
                     tg_gui_stickers_pressed(&state) == 1;
            state.sticker_can = 1;
            tg_gui_settings_value(&state, TG_GUI_SET_STICKERS, value,
                                  sizeof(value));
            ok_set = ok_set && strcmp(value, "[x]") == 0 &&
                     tg_gui_stickers_pressed(&state) == 0;
            state.stickers = 0;
            tg_gui_settings_value(&state, TG_GUI_SET_STICKERS, value,
                                  sizeof(value));
            ok_set = ok_set && strcmp(value, "[ ]") == 0 &&
                     tg_gui_stickers_pressed(&state) == 1 &&
                     tg_gui_stickers_pressed(0) == 0;
            state.sticker_can = 0;
            ok_set = ok_set && tg_gui_stickers_pressed(&state) == 1;
            state.sticker_can = 1;
            state.inline_photos = 0;
            ok_set = ok_set &&
                     tg_gui_settings_disabled(&state, TG_GUI_SET_STICKERS);
            state.inline_photos = saved_inline;
            state.stickers = saved_stickers;
            state.sticker_can = saved_can;
        }
        state.arexx_port = 0;
        ok_set = ok_set &&
                 tg_gui_settings_disabled(&state, TG_GUI_SET_AREXX_SEND);
        state.arexx_port = 1;
        /* the language: the catalog in use, English without one; an
           action, and off where the update channel cannot be reached */
        tg_gui_settings_value(&state, TG_GUI_SET_LANGUAGE, value,
                              sizeof(value));
        ok_set = ok_set &&
                 tg_gui_settings_kind(TG_GUI_SET_LANGUAGE) ==
                     TG_GUI_SET_KIND_ACTION &&
                 strcmp(value, tg_locale_language()[0] != '\0'
                                   ? tg_locale_language()
                                   : TG_STR(MSG_SETV_ENGLISH)) == 0;
        {
            int saved_can_update = state.update_can;

            state.update_can = 0;
            ok_set = ok_set &&
                     tg_gui_settings_disabled(&state, TG_GUI_SET_LANGUAGE);
            state.update_can = 1;
            ok_set = ok_set &&
                     !tg_gui_settings_disabled(&state, TG_GUI_SET_LANGUAGE);
            state.update_can = saved_can_update;
        }
        /* the character set: a choice, automatic naming the set in use */
        {
            char want[64];
            int saved_choice = state.charset_choice;

            state.charset_choice = -1;
            tg_gui_settings_value(&state, TG_GUI_SET_CHARSET, value,
                                  sizeof(value));
            tg_locale_format(want, sizeof(want), TG_STR(MSG_SETV_CHARSET_AUTO),
                             tg_charset_name(tg_charset_current()));
            ok_set = ok_set &&
                     tg_gui_settings_kind(TG_GUI_SET_CHARSET) ==
                         TG_GUI_SET_KIND_CHOICE &&
                     strcmp(value, want) == 0 &&
                     !tg_gui_settings_disabled(&state, TG_GUI_SET_CHARSET);
            state.charset_choice = TG_CHARSET_LATIN2;
            tg_gui_settings_value(&state, TG_GUI_SET_CHARSET, value,
                                  sizeof(value));
            ok_set = ok_set && strcmp(value, "< ISO-8859-2 >") == 0;
            state.charset_choice = saved_choice;
        }
        /* Installing by itself: a switch that waits for the look, and
           shows off while the look is off, whatever it holds. */
        {
            int can = state.update_can;
            int check = state.update_check;
            int autoinst = state.update_auto;

            state.update_can = 1;
            state.update_check = 1;
            state.update_auto = 1;
            tg_gui_settings_value(&state, TG_GUI_SET_UPDATE_AUTO, value,
                                  sizeof(value));
            ok_set = ok_set && strcmp(value, "[x]") == 0 &&
                     tg_gui_settings_kind(TG_GUI_SET_UPDATE_AUTO) ==
                         TG_GUI_SET_KIND_SWITCH &&
                     !tg_gui_settings_disabled(&state,
                                               TG_GUI_SET_UPDATE_AUTO);
            state.update_check = 0;
            tg_gui_settings_value(&state, TG_GUI_SET_UPDATE_AUTO, value,
                                  sizeof(value));
            ok_set = ok_set && strcmp(value, "[ ]") == 0 &&
                     tg_gui_settings_disabled(&state,
                                              TG_GUI_SET_UPDATE_AUTO);
            state.update_check = 1;
            state.update_can = 0;
            ok_set = ok_set &&
                     tg_gui_settings_disabled(&state, TG_GUI_SET_UPDATE_AUTO);
            state.update_can = can;
            state.update_check = check;
            state.update_auto = autoinst;
        }

        /* Down from the last line of a group lands on the first of the
           next, over the heading; up from the first line goes nowhere. */
        ok_set = ok_set && tg_gui_settings_move(&state, -1) == 0 &&
                 tg_gui_settings_move(&state, 1) == 1 &&
                 tg_gui_settings_selected(&state) == TG_GUI_SET_BEEP &&
                 tg_gui_settings_move(&state, 1) == 1 &&
                 tg_gui_settings_selected(&state) == TG_GUI_SET_QUIET &&
                 tg_gui_settings_move(&state, 1) == 1 &&
                 tg_gui_settings_move(&state, 1) == 1 &&
                 tg_gui_settings_selected(&state) == TG_GUI_SET_CHIME &&
                 tg_gui_settings_move(&state, 1) == 1 &&
                 tg_gui_settings_selected(&state) == TG_GUI_SET_INLINE &&
                 tg_gui_settings_move(&state, -1) == 1 &&
                 tg_gui_settings_selected(&state) == TG_GUI_SET_CHIME;

        /* Painted: title, a heading, the selected line's label and value;
           a press on a line names it, on a heading nothing, beside the
           panel it is outside. */
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 860; /* tall enough for every line */
        rec.watch_text[0] = TG_STR(MSG_SET_TITLE);
        rec.watch_text[1] = TG_STR(MSG_SET_PHOTOS_AND_EMOJI);
        rec.watch_text[2] = TG_STR(MSG_SET_BUILT_IN_CHIME);
        rec.watch_text[3] = TG_STR(MSG_SETV_COUNT_POPUP);
        rec.watch_text[4] = TG_STR(MSG_SET_CLOSE);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_set = ok_set && rec.watch_hits[0] == 1 && rec.watch_hits[1] == 1 &&
                 rec.watch_hits[2] == 1 && rec.watch_hits[3] == 1 &&
                 rec.watch_hits[4] == 1 && state.set_rows == lines &&
                 state.set_x == tg_gui_sidebar_w(640) &&
                 rec.watch_x[3] > rec.watch_x[2] &&
                 tg_gui_settings_hit(&state, state.set_x + 40,
                                     state.set_y + 2) ==
                     TG_GUI_SET_HIT_NOTHING && /* line 0 is a heading */
                 tg_gui_settings_hit(&state, state.set_x + 40,
                                     state.set_y + state.set_row_h + 2) ==
                     1 &&
                 tg_gui_settings_hit(&state, state.set_x + 40,
                                     state.set_y + 4 * state.set_row_h + 2) ==
                     4 &&
                 tg_gui_settings_hit(&state, 20, 200) ==
                     TG_GUI_SET_HIT_OUTSIDE &&
                 tg_gui_settings_hit(&state, state.set_x + 40, 3) ==
                     TG_GUI_SET_HIT_UP &&
                 /* The Close button, at the right of the title row. */
                 state.set_close_w > 0 &&
                 state.set_close_x + state.set_close_w <= 640 &&
                 rec.watch_x[4] > state.set_close_x &&
                 tg_gui_settings_hit(&state, state.set_close_x + 2, 3) ==
                     TG_GUI_SET_HIT_CLOSE &&
                 tg_gui_settings_hit(&state, state.set_close_x - 2, 3) ==
                     TG_GUI_SET_HIT_UP &&
                 tg_gui_settings_hit(&state, state.set_x + 40,
                                     state.set_hint_y + 3) ==
                     TG_GUI_SET_HIT_DOWN &&
                 tg_gui_settings_page(&state, 1) == 0; /* all in view */

        /* A short window: the lines scroll with the selection, the rows
           say there is more, and a page moves both. */
        tg_gui_settings_show(&state, 1);
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 200;
        rec.watch_text[0] = TG_STR(MSG_SET_AREXX_PORT);
        rec.watch_text[1] = TG_STR(MSG_SET_NOTIFICATIONS);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_set = ok_set && state.set_rows > 0 && state.set_rows < lines &&
                 rec.watch_hits[0] == 0 && rec.watch_hits[1] == 1 &&
                 state.settings_scroll == 0;
        for (i = 0; i < lines; ++i) {
            (void)tg_gui_settings_move(&state, 1);
        }
        ok_set = ok_set &&
                 tg_gui_settings_selected(&state) == TG_GUI_SET_AREXX_QUIT;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 200;
        rec.watch_text[0] = TG_STR(MSG_SET_SCRIPT_AT_QUIT);
        rec.watch_text[1] = TG_STR(MSG_SET_NOTIFICATIONS);
        rec.watch_text[2] = TG_STR(MSG_SET_MORE_ABOVE);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_set = ok_set && rec.watch_hits[0] == 1 && rec.watch_hits[1] == 0 &&
                 rec.watch_hits[2] == 1 &&
                 state.settings_scroll == lines - state.set_rows &&
                 tg_gui_settings_page(&state, -1) == 1 &&
                 state.settings_scroll < lines - state.set_rows &&
                 tg_gui_settings_selected(&state) != 0;

        tg_gui_settings_show(&state, 0);
        /* 0.9 step 11: the chat's background asked for the messages' area
           only, below the header, above the line one writes in */
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 400;
        b.context = &rec;
        b.backdrop = tg_gui_rec_backdrop;
        tg_gui_rec_backdrop_area.w = 0;
        tg_gui_paint(&state, &b);
        b.backdrop = 0;
        ok_set = ok_set && tg_gui_rec_backdrop_area.w > 0 &&
                 tg_gui_rec_backdrop_area.x == tg_gui_sidebar_w(640) &&
                 tg_gui_rec_backdrop_area.x + tg_gui_rec_backdrop_area.w ==
                     640 &&
                 tg_gui_rec_backdrop_area.y >= tg_gui_header_h(&b) &&
                 tg_gui_rec_backdrop_area.y + tg_gui_rec_backdrop_area.h <=
                     rec.height - state.input_h;
        state.notify_mode = saved_notify;
        state.emoji_enabled = saved_emoji;
        state.arexx_port = saved_port;
        state.arexx_send = saved_send;
        state.settings_download[0] = '\0';
        if (!ok_set) {
            printf("gui self-test: settings panel wrong (%d lines, %d rows "
                   "in view, scroll %d)\n",
                   lines, state.set_rows, state.settings_scroll);
            return 2;
        }
        tg_gui_paint(&state, &b);
    }

    /* The '@' popup with more people than it shows: eight lines, the list
       scrolling under the highlight; the cursor keys go round the ends,
       the wheel stops at them; a click names the person on that line; a
       window with little room shows fewer lines, the highlighted one
       among them. Twenty people: not where the list holds fewer (68k). */
#if TG_GUI_MENTION_MAX >= 20
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        int saved_composing = state.composing;
        unsigned long saved_reply = state.reply_to_id;
        int ok_pop;
        int bx;
        int by;
        int bw;
        int ih;
        int rows;
        int lh;
        int box_top;
        int i;

        state.composing = 1;
        state.reply_to_id = 0UL;
        state.mention_active = 1;
        state.mention_count = 20;
        state.mention_sel = 0;
        state.mention_top = 0;
        for (i = 0; i < 20; ++i) {
            sprintf(state.mention_items[i], "P%02d", i);
        }
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = "P00";
        rec.watch_text[1] = "P07";
        rec.watch_text[2] = "P08";
        b.context = &rec;
        tg_gui_paint(&state, &b);
        lh = b.line_height(&b);
        box_top = (480 - (lh + 6)) -
                  ((tg_gui_input_rows(&state, &b, 640,
                                      tg_gui_sidebar_w(640)) * lh) + 14);
        rows = tg_gui_mention_box(&state, 640, lh, tg_gui_sidebar_w(640),
                                  box_top, &bx, &by, &bw, &ih);
        ok_pop = rows == TG_GUI_MENTION_ROWS && rec.watch_hits[0] == 1 &&
                 rec.watch_hits[1] == 1 && rec.watch_hits[2] == 0 &&
                 state.mention_top == 0 &&
                 tg_gui_mention_click(&state, &b, bx + 10, by + 3) == 0 &&
                 tg_gui_mention_click(&state, &b, bx + 10,
                                      by + 2 + (7 * ih) + 1) == 7 &&
                 tg_gui_mention_click(&state, &b, bx + 10,
                                      by + 2 + (8 * ih) + 1) == -1 &&
                 tg_gui_mention_click(&state, &b, bx - 3, by + 3) == -1;
        /* Down to the tenth person: the list has moved two on. */
        for (i = 0; i < 9; ++i) {
            ok_pop = ok_pop && tg_gui_mention_move(&state, 1, 1) == 1;
        }
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = "P01";
        rec.watch_text[1] = "P02";
        rec.watch_text[2] = "P09";
        rec.watch_text[3] = "P10";
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_pop = ok_pop && state.mention_sel == 9 && state.mention_top == 2 &&
                 rec.watch_hits[0] == 0 && rec.watch_hits[1] == 1 &&
                 rec.watch_hits[2] == 1 && rec.watch_hits[3] == 0 &&
                 tg_gui_mention_click(&state, &b, bx + 10, by + 3) == 2 &&
                 tg_gui_mention_click(&state, &b, bx + 10,
                                      by + 2 + (7 * ih) + 1) == 9;
        /* Up inside what is in view: the list stays where it is. */
        ok_pop = ok_pop && tg_gui_mention_move(&state, -3, 1) == 1;
        tg_gui_paint(&state, &b);
        ok_pop = ok_pop && state.mention_sel == 6 && state.mention_top == 2;
        /* The wheel stops at the ends; the keys go round them. */
        state.mention_sel = 0;
        ok_pop = ok_pop && tg_gui_mention_move(&state, -1, 0) == 0 &&
                 state.mention_sel == 0 &&
                 tg_gui_mention_move(&state, -1, 1) == 1 &&
                 state.mention_sel == 19 &&
                 tg_gui_mention_move(&state, 1, 0) == 0 &&
                 state.mention_sel == 19;
        tg_gui_paint(&state, &b);
        ok_pop = ok_pop && state.mention_top == 12 &&
                 tg_gui_mention_move(&state, 1, 1) == 1 &&
                 state.mention_sel == 0;
        /* ...and round to the first person the list comes back up. */
        tg_gui_paint(&state, &b);
        ok_pop = ok_pop && state.mention_top == 0;
        /* Little room above the composer: fewer lines, the highlighted
           person still among them. */
        state.mention_sel = 5;
        state.mention_top = 0;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 120;
        rec.watch_text[0] = "P05";
        b.context = &rec;
        tg_gui_paint(&state, &b);
        box_top = (120 - (lh + 6)) -
                  ((tg_gui_input_rows(&state, &b, 640,
                                      tg_gui_sidebar_w(640)) * lh) + 14);
        rows = tg_gui_mention_box(&state, 640, lh, tg_gui_sidebar_w(640),
                                  box_top, &bx, &by, &bw, &ih);
        ok_pop = ok_pop && rows >= 1 && rows < TG_GUI_MENTION_ROWS &&
                 by >= 0 && rec.watch_hits[0] == 1 &&
                 state.mention_top == 5 - rows + 1;
        /* Two people: two lines, no more. */
        state.mention_count = 2;
        state.mention_sel = 1;
        state.mention_top = 7; /* left over from a longer list */
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = "P00";
        rec.watch_text[1] = "P01";
        rec.watch_text[2] = "P02";
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_pop = ok_pop && state.mention_top == 0 && rec.watch_hits[0] == 1 &&
                 rec.watch_hits[1] == 1 && rec.watch_hits[2] == 0;
        if (!ok_pop) {
            printf("gui self-test: mention popup scrolls wrong (sel %d, top "
                   "%d, %d lines)\n",
                   state.mention_sel, state.mention_top, rows);
            return 2;
        }
        state.composing = saved_composing;
        state.reply_to_id = saved_reply;
        state.mention_active = 0;
        state.mention_count = 0;
        state.mention_sel = 0;
        state.mention_top = 0;
    }
#endif

    /* The ARexx port: what a command line asks, and the chat a name
       means. */
    {
        char line[48];
        const char *arg = 0;
        tg_gui_chat saved[3];
        int saved_count = state.chat_count;
        int ok_rx = 1;

        strcpy(line, "show");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_SHOW;
        strcpy(line, "  HIDE  ");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_HIDE;
        strcpy(line, "Quit");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_QUIT;
        strcpy(line, "open \"Mario Rossi\" ");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_OPEN &&
                strcmp(arg, "Mario Rossi") == 0;
        strcpy(line, "OPEN amiga ita");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_OPEN &&
                strcmp(arg, "amiga ita") == 0;
        /* OPEN wants a name, the others take none, and nothing else is a
           command. */
        strcpy(line, "open");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;
        strcpy(line, "show now");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;
        strcpy(line, "shower");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;
        strcpy(line, "");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;

        /* The commands that answer, and SEND with its two parts. */
        strcpy(line, "unread");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNREAD &&
                arg[0] == '\0';
        strcpy(line, "Chat");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_CHAT;
        strcpy(line, "VERSION");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_VERSION;
        strcpy(line, "unread \"Mario Rossi\"");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNREAD &&
                strcmp(arg, "Mario Rossi") == 0;
        strcpy(line, "unread \"\"");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;
        strcpy(line, "contacts");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_CONTACTS;
        strcpy(line, "Chats");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_CHATS;
        strcpy(line, " LAST ");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_LAST;
        strcpy(line, "last 3");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;
        strcpy(line, "News");
        ok_rx = ok_rx && tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_NEWS;
        strcpy(line, "MarkRead 'Mario Rossi'");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_MARKREAD &&
                strcmp(arg, "Mario Rossi") == 0;
        strcpy(line, "messages");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_MESSAGES &&
                arg[0] == '\0';
        strcpy(line, "messages 5");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_MESSAGES &&
                strcmp(arg, "5") == 0;
        {
            /* MESSAGES' chat and how many, each there or not */
            static const struct {
                const char *rest;
                const char *chat;
                int many; /* 0 = refused */
            } wants[] = {
                {"", "", 10}, {"5", "", 5}, {"0", "", 0},
                {"\"Mario Rossi\"", "Mario Rossi", 10},
                {"'Mario Rossi'  30", "Mario Rossi", 30},
                {"Amiga", "Amiga", 10}, {"Amiga 3", "Amiga", 3},
                {"\"2048\"", "2048", 10}, {"Mario Rossi", "", 0},
                {"\"Amiga\" 0", "", 0}, {"\"Amiga\" 3x", "", 0},
                {"\"Amiga", "", 0}, {"\"\" 5", "", 0},
            };
            unsigned int w;

            for (w = 0U; w < sizeof(wants) / sizeof(wants[0]); ++w) {
                const char *chat = 0;
                int many = -1;
                int got;

                strcpy(line, wants[w].rest);
                got = tg_gui_rexx_split_messages(line, &chat, &many);
                ok_rx = ok_rx && got == (wants[w].many != 0) &&
                        (!got || (many == wants[w].many &&
                                  strcmp(chat, wants[w].chat) == 0));
            }
        }
        strcpy(line, "status");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_STATUS;
        {
            char help[160];

            tg_gui_rexx_help_text(help, sizeof(help));
            ok_rx = ok_rx && strncmp(help, "SHOW\nHIDE\nOPEN\n", 15) == 0 &&
                    strcmp(help + strlen(help) - 5U, "\nHELP") == 0;
            tg_gui_rexx_help_text(help, 7UL);
            ok_rx = ok_rx && strcmp(help, "SHOW") == 0;
        }
        strcpy(line, "news all");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;
        strcpy(line, "send");
        ok_rx = ok_rx &&
                tg_gui_rexx_command(line, &arg) == TG_GUI_REXX_UNKNOWN;
        {
            char send[64];
            const char *chat = 0;
            const char *text = 0;

            strcpy(send, "SEND \"Mario Rossi\" build \"ok\"");
            ok_rx = ok_rx &&
                    tg_gui_rexx_command(send, &arg) == TG_GUI_REXX_SEND &&
                    tg_gui_rexx_split_send((char *)arg, &chat, &text) &&
                    strcmp(chat, "Mario Rossi") == 0 &&
                    strcmp(text, "build \"ok\"") == 0;
            strcpy(send, "send Amiga   ciao a tutti ");
            ok_rx = ok_rx &&
                    tg_gui_rexx_command(send, &arg) == TG_GUI_REXX_SEND &&
                    tg_gui_rexx_split_send((char *)arg, &chat, &text) &&
                    strcmp(chat, "Amiga") == 0 &&
                    strcmp(text, "ciao a tutti") == 0;
            /* A name and no text, an open quote, an empty name: nothing
               is sent. */
            strcpy(send, "Amiga");
            ok_rx = ok_rx && !tg_gui_rexx_split_send(send, &chat, &text);
            strcpy(send, "\"Mario Rossi ciao");
            ok_rx = ok_rx && !tg_gui_rexx_split_send(send, &chat, &text);
            strcpy(send, "\"\" ciao");
            ok_rx = ok_rx && !tg_gui_rexx_split_send(send, &chat, &text);
            strcpy(send, "\"Mario Rossi\"   ");
            ok_rx = ok_rx && !tg_gui_rexx_split_send(send, &chat, &text);
            /* SENDFILE's file, plain or quoted, and what may follow it */
            {
                int doc = 9;

                strcpy(send, "RAM:my file.txt");
                ok_rx = ok_rx &&
                        tg_gui_rexx_split_file(send, &chat, &doc, &text) &&
                        strcmp(chat, "RAM:my file.txt") == 0 && doc == 0 &&
                        text[0] == '\0';
                strcpy(send, "\"RAM:a b.jpg\" document caption Il mio Amiga");
                ok_rx = ok_rx &&
                        tg_gui_rexx_split_file(send, &chat, &doc, &text) &&
                        strcmp(chat, "RAM:a b.jpg") == 0 && doc == 1 &&
                        strcmp(text, "Il mio Amiga") == 0;
                strcpy(send, "RAM:c d.jpg CAPTION a DOCUMENT");
                ok_rx = ok_rx &&
                        tg_gui_rexx_split_file(send, &chat, &doc, &text) &&
                        strcmp(chat, "RAM:c d.jpg") == 0 && doc == 0 &&
                        strcmp(text, "a DOCUMENT") == 0;
                strcpy(send, "RAM:documents.txt");
                ok_rx = ok_rx &&
                        tg_gui_rexx_split_file(send, &chat, &doc, &text) &&
                        strcmp(chat, "RAM:documents.txt") == 0 && doc == 0;
                strcpy(send, "\"RAM:open.txt");
                ok_rx = ok_rx &&
                        !tg_gui_rexx_split_file(send, &chat, &doc, &text);
                strcpy(send, "\"RAM:x.txt\" oops");
                ok_rx = ok_rx &&
                        !tg_gui_rexx_split_file(send, &chat, &doc, &text);
            }
        }

        memcpy(saved, state.chats, sizeof(saved));
        state.chat_count = 3;
        strcpy(state.chats[0].name, "Amiga Italia");
        strcpy(state.chats[1].name, "Amiga");
        strcpy(state.chats[2].name, "Caff\xe8 Amiga");
        ok_rx = ok_rx && tg_gui_chat_by_name(&state, "amiga") == 1 &&
                tg_gui_chat_by_name(&state, "AMIGA I") == 0 &&
                tg_gui_chat_by_name(&state, "CAFF\xc8") == 2 &&
                tg_gui_chat_by_name(&state, "italia") == 0 &&
                tg_gui_chat_by_name(&state, "morphos") == -1 &&
                tg_gui_chat_by_name(&state, "") == -1;
        /* A message goes only to the chat named in full; the count is the
           badges' sum. */
        state.chats[0].unread = 3;
        state.chats[1].unread = 0;
        state.chats[2].unread = 4;
        ok_rx = ok_rx && tg_gui_chat_named(&state, "AMIGA") == 1 &&
                tg_gui_chat_named(&state, "amiga italia") == 0 &&
                tg_gui_chat_named(&state, "Amiga I") == -1 &&
                tg_gui_chat_named(&state, "italia") == -1 &&
                tg_gui_unread_total(&state) == 7UL;
        {
            /* a forum's topics beside its messages: their rows carry the
               topics' numbers, and none is taken for a chat; nor is a
               community's row, which stands for several */
            unsigned long first = state.chats[0].index;
            unsigned long second = state.chats[1].index;
            int view = state.topic_view;

            state.chats[0].index = TG_GUI_TOPIC_BACK_INDEX;
            state.topic_view = 1;
            ok_rx = ok_rx && tg_gui_chat_named(&state, "amiga") == -1;
            state.topic_view = view;
            state.chats[0].index = first;
            state.chats[1].index = TG_GUI_COMMUNITY_ROW;
            ok_rx = ok_rx && tg_gui_chat_named(&state, "amiga") == -1;
            state.chats[1].index = second;
        }
        /* CHATS: a line a chat, whole lines only, none while the list
           holds search results; LAST: the newest message of the open
           chat, the sender, a TAB and the text on one line. */
        {
            static char out[128];
            int saved_mode = state.mode;
            int saved_search = state.in_search;
            int saved_valid = state.open_chat_valid;
            int saved_msgs = state.message_count;
            tg_gui_message saved_msg = state.messages[0];

            state.mode = TG_GUI_MODE_CHAT;
            state.in_search = 0;
            ok_rx = ok_rx && tg_gui_rexx_chats_text(&state, out,
                                                    sizeof(out)) == 3 &&
                    strcmp(out, "Amiga Italia\t3\nAmiga\t0\n"
                                "Caff\xe8 Amiga\t4\n") == 0 &&
                    tg_gui_rexx_chats_text(&state, out, 20UL) == 1 &&
                    strcmp(out, "Amiga Italia\t3\n") == 0;
            state.in_search = 1;
            ok_rx = ok_rx && tg_gui_rexx_chats_text(&state, out,
                                                    sizeof(out)) == -1 &&
                    out[0] == '\0';
            state.in_search = 0;
            state.open_chat_valid = 1;
            state.message_count = 1;
            memset(&state.messages[0], 0, sizeof(state.messages[0]));
            state.messages[0].id = 77UL;
            strcpy(state.messages[0].sender, "Anna");
            strcpy(state.messages[0].text, "ciao\na tutti");
            ok_rx = ok_rx && tg_gui_rexx_last_text(&state, out,
                                                   sizeof(out)) == 1 &&
                    strcmp(out, "Anna\tciao a tutti") == 0;
            state.messages[0].is_own = 1;
            ok_rx = ok_rx && tg_gui_rexx_last_text(&state, out,
                                                   sizeof(out)) == 1 &&
                    strncmp(out, TG_STR(MSG_S_YOU),
                            strlen(TG_STR(MSG_S_YOU))) == 0;
            {
                /* the newest that fit, the oldest first */
                static tg_gui_message second;
                char want[64];

                second = state.messages[1];
                state.messages[0].is_own = 0;
                state.messages[1] = state.messages[0];
                strcpy(state.messages[1].text, "due");
                state.messages[1].id = state.messages[0].id + 1UL;
                state.message_count = 2;
                strcpy(want, "Anna\tciao a tutti\nAnna\tdue");
                ok_rx = ok_rx &&
                        tg_gui_rexx_messages_text(&state, 9, out,
                                                  sizeof(out)) == 2 &&
                        strcmp(out, want) == 0 &&
                        tg_gui_rexx_messages_text(&state, 1, out,
                                                  sizeof(out)) == 1 &&
                        strcmp(out, "Anna\tdue") == 0 &&
                        tg_gui_rexx_messages_text(&state, 9, out, 20UL) ==
                            1 &&
                        strcmp(out, "Anna\tdue") == 0;
                state.messages[1] = second;
                state.message_count = 1;
            }
            /* the same lines one by one, the oldest first: no more than
               asked, and the oldest leave when there is no room */
            out[0] = '\0';
            tg_gui_rexx_messages_add(out, sizeof(out), 2, "Anna", "uno");
            tg_gui_rexx_messages_add(out, sizeof(out), 2, "Anna", "d\nue");
            ok_rx = ok_rx && strcmp(out, "Anna\tuno\nAnna\td ue") == 0;
            tg_gui_rexx_messages_add(out, sizeof(out), 2, "Bob", "tre");
            ok_rx = ok_rx && strcmp(out, "Anna\td ue\nBob\ttre") == 0;
            tg_gui_rexx_messages_add(out, 18UL, 9, "Bob", "quattro");
            ok_rx = ok_rx && strcmp(out, "Bob\tquattro") == 0;
            /* CONTACTS: a name a line, whole names only */
            out[0] = '\0';
            ok_rx = ok_rx && tg_gui_rexx_names_add(out, 12UL, "Anna") &&
                    tg_gui_rexx_names_add(out, 12UL, "Bob\n") &&
                    !tg_gui_rexx_names_add(out, 12UL, "Carlo") &&
                    strcmp(out, "Anna\nBob ") == 0;
            state.messages[0].is_system = 1;
            ok_rx = ok_rx && tg_gui_rexx_last_text(&state, out,
                                                   sizeof(out)) == 0 &&
                    out[0] == '\0';
            state.messages[0] = saved_msg;
            state.message_count = saved_msgs;
            state.open_chat_valid = saved_valid;
            state.in_search = saved_search;
            state.mode = saved_mode;
        }
        /* The switches: the port is on and sending off until the file
           says otherwise, and only a plain "on" allows sending. */
        {
            static const char path[] = "tg-arexx-test.tmp";
            int port = -1;
            int send = -1;
            FILE *f;

            (void)remove(path);
            tg_gui_arexx_preferences_load(path, &port, &send);
            ok_rx = ok_rx && port == 1 && send == 0;
            ok_rx = ok_rx &&
                    tg_gui_arexx_preferences_save(path, 0, 1) == 0;
            tg_gui_arexx_preferences_load(path, &port, &send);
            ok_rx = ok_rx && port == 0 && send == 1;
            f = fopen(path, "wb");
            if (f != 0) {
                fputs("send=only\nport=maybe\n", f);
                fclose(f);
            }
            tg_gui_arexx_preferences_load(path, &port, &send);
            ok_rx = ok_rx && port == 1 && send == 0;
            (void)remove(path);
        }
        memcpy(state.chats, saved, sizeof(saved));
        state.chat_count = saved_count;
        if (!ok_rx) {
            puts("gui self-test: ARexx command or chat name wrong");
            return 2;
        }
    }

    /* Unread mentions put an "@" button in the jump button's column; none,
       no button. */
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        int ok_at;

        state.unread_mentions = 0;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = "@";
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_at = rec.watch_hits[0] == 0 && state.mb_w == 0;
        state.unread_mentions = 3;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = "@";
        rec.watch_text[1] = "3";
        b.context = &rec;
        tg_gui_paint(&state, &b);
        ok_at = ok_at && rec.watch_hits[0] == 1 && rec.watch_hits[1] >= 1 &&
                state.mb_w > 0 && state.mb_h > 0 &&
                state.mb_x > tg_gui_sidebar_w(640) &&
                rec.watch_x[0] >= state.mb_x &&
                rec.watch_x[0] < state.mb_x + state.mb_w;
        state.unread_mentions = 0;
        if (!ok_at) {
            printf("gui self-test: mention button drew %d/%d, rect %d,%d %dx%d\n",
                   rec.watch_hits[0], rec.watch_hits[1], state.mb_x,
                   state.mb_y, state.mb_w, state.mb_h);
            return 2;
        }
        tg_gui_paint(&state, &b);
    }

    /* The pinned message has a bar of its own under the header: its label
       and its text on one line, and nothing under the bar to pick. No
       pinned message, no bar. */
    {
        tg_gui_record rec;
        tg_gui_backend b = backend;
        int header_bottom;
        int lh_now;
        int ok_bar = 1;
        int thin_without_bar;

        state.pinned_id = 0UL;
        state.pinned_text[0] = '\0';
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = TG_STR(MSG_G_PINNED);
        b.context = &rec;
        tg_gui_paint(&state, &b);
        header_bottom = tg_gui_header_h(&b);
        ok_bar = ok_bar && rec.watch_hits[0] == 0 && state.pin_h == 0;
        thin_without_bar = rec.thin_dim_fills;

        state.pinned_id = 77UL;
        tg_gui_copy(state.pinned_text, sizeof(state.pinned_text),
                    "regole del gruppo");
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 480;
        rec.watch_text[0] = TG_STR(MSG_G_PINNED);
        rec.watch_text[1] = state.pinned_text;
        b.context = &rec;
        tg_gui_paint(&state, &b);
        lh_now = b.line_height(&b);
        ok_bar = ok_bar && rec.watch_hits[0] == 1 && rec.watch_hits[1] == 1 &&
                 rec.watch_y[0] == rec.watch_y[1] &&
                 rec.watch_x[1] > rec.watch_x[0] && state.pin_h > 0 &&
                 state.pin_y == header_bottom &&
                 state.pin_x >= tg_gui_sidebar_w(640) &&
                 rec.watch_y[0] > state.pin_y &&
                 rec.watch_y[0] <= state.pin_y + state.pin_h &&
                 /* framed, and out to the window's edge */
                 rec.thin_dim_fills == thin_without_bar + 4 &&
                 state.pin_x + state.pin_w == 640 - 6 &&
                 tg_gui_hit_test(&state, 640, 480, lh_now,
                                 state.pin_x + 20,
                                 state.pin_y + state.pin_h / 2) ==
                     TG_GUI_HIT_NONE;
        /* In a window too short for the messages they reach up under the
           bar: a click just below it picks one, a click on it picks none. */
        if (ok_bar) {
            unsigned long saved_ids[TG_GUI_MAX_MESSAGES];
            int below;
            int on_bar;
            int k;

            /* Only a message with a server id can be picked. */
            for (k = 0; k < state.message_count; ++k) {
                saved_ids[k] = state.messages[k].id;
                state.messages[k].id = (unsigned long)(900 + k);
            }
            memset(&rec, 0, sizeof(rec));
            rec.width = 640;
            rec.height = 170;
            b.context = &rec;
            tg_gui_paint(&state, &b);
            below = tg_gui_hit_test(&state, 640, 170, lh_now,
                                    state.pin_x + 20,
                                    state.pin_y + state.pin_h + 6);
            on_bar = tg_gui_hit_test(&state, 640, 170, lh_now,
                                     state.pin_x + 20,
                                     state.pin_y + state.pin_h / 2);
            for (k = 0; k < state.message_count; ++k) {
                state.messages[k].id = saved_ids[k];
            }
            if (state.pin_h <= 0 || below > TG_GUI_HIT_MESSAGE_BASE ||
                on_bar != TG_GUI_HIT_NONE) {
                printf("gui self-test: short window, bar %d+%d, click below "
                       "%d, on it %d\n",
                       state.pin_y, state.pin_h, below, on_bar);
                state.pinned_id = 0UL;
                state.pinned_text[0] = '\0';
                return 2;
            }
        }
        /* Several pinned messages: the bar says which one it shows. */
        if (ok_bar) {
            state.pinned_index = 2;
            state.pinned_count = 3;
            memset(&rec, 0, sizeof(rec));
            rec.width = 640;
            rec.height = 480;
            {
                static char two_of_three[32];

                tg_locale_format(two_of_three, sizeof(two_of_three),
                                 TG_STR(MSG_G_PINNED_D_D), 2, 3);
                rec.watch_text[0] = two_of_three;
            }
            rec.watch_text[1] = TG_STR(MSG_G_PINNED);
            b.context = &rec;
            tg_gui_paint(&state, &b);
            state.pinned_index = 0;
            state.pinned_count = 0;
            if (rec.watch_hits[0] != 1 || rec.watch_hits[1] != 0) {
                printf("gui self-test: bar of several pins drew %d/%d\n",
                       rec.watch_hits[0], rec.watch_hits[1]);
                state.pinned_id = 0UL;
                state.pinned_text[0] = '\0';
                return 2;
            }
        }
        if (!ok_bar) {
            printf("gui self-test: pinned bar drew %d/%d, bar %d+%d under "
                   "a header of %d\n",
                   rec.watch_hits[0], rec.watch_hits[1], state.pin_y,
                   state.pin_h, header_bottom);
            state.pinned_id = 0UL;
            state.pinned_text[0] = '\0';
            return 2;
        }
        state.pinned_id = 0UL;
        state.pinned_text[0] = '\0';
        tg_gui_paint(&state, &b);
    }

    /* After a jump the message asked for stays where it was put while what
       is under it grows (a picture that arrives later makes its message
       taller), and lets go once the reader scrolls. */
    if (state.message_count >= 3) {
        static tg_gui_message saved_one;
        tg_gui_record rec;
        tg_gui_backend b = backend;
        int saved_sel = state.selected_msg;
        int saved_scroll = state.transcript_scroll;
        unsigned long saved_id = state.messages[0].id;
        int top_first;
        int top_grown;
        int top_let_go;
        int h_first;
        int h_grown;
        int scroll_grown;
        int held;

        /* the message under the one asked for: plain text, three heights */
        saved_one = state.messages[1];
        memset(&state.messages[1], 0, sizeof(state.messages[1]));
        state.messages[1].id = 902UL;
        tg_gui_copy(state.messages[1].text, sizeof(state.messages[1].text),
                    "uno");
        state.messages[0].id = 901UL;
        state.selected_msg = 0;
        state.msg_scroll_to_sel = 1;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 170;
        b.context = &rec;
        tg_gui_paint(&state, &b);
        top_first = state.msg_top[0];
        h_first = state.msg_top[2] - state.msg_top[1];
        tg_gui_copy(state.messages[1].text, sizeof(state.messages[1].text),
                    "uno\ndue\ntre\nquattro\ncinque\nsei");
        tg_gui_paint(&state, &b);
        top_grown = state.msg_top[0];
        h_grown = state.msg_top[2] - state.msg_top[1];
        scroll_grown = state.transcript_scroll;
        /* the reader scrolls a little: nothing is held any more */
        state.transcript_scroll -= 7;
        held = state.transcript_scroll;
        tg_gui_copy(state.messages[1].text, sizeof(state.messages[1].text),
                    "uno\ndue\ntre\nquattro\ncinque\nsei\nsette\notto\n"
                    "nove\ndieci\nundici\ndodici");
        tg_gui_paint(&state, &b);
        top_let_go = state.msg_top[0];
        state.messages[1] = saved_one;
        state.messages[0].id = saved_id;
        state.selected_msg = saved_sel;
        state.transcript_scroll = saved_scroll;
        state.jump_msg_id = 0UL;
        if (h_grown <= h_first || top_grown != top_first ||
            scroll_grown < 7 || state.jump_scroll != held ||
            top_let_go >= top_grown - 7) {
            printf("gui self-test: a jump's message at %d, %d after the "
                   "one under it grew from %d to %d (scroll %d), %d once "
                   "scrolled (scroll %d, kept %d)\n",
                   top_first, top_grown, h_first, h_grown, scroll_grown,
                   top_let_go, state.jump_scroll, held);
            return 2;
        }
        tg_gui_paint(&state, &b);
    }

    /* Save-as naming/path joining is platform-neutral. Existing destinations
       are rejected until the requester explicitly confirms replacement. */
    {
        static const unsigned char jpeg_header[] = { 0xffU, 0xd8U, 0xffU };
        static const unsigned char png_header[] = {
            0x89U, 'P', 'N', 'G', 13U, 10U, 26U, 10U
        };
        const char *fixture = "tg-photo-name-selftest.png";
        FILE *file;
        char name[40];
        char path[80];
        int named;

        /* A JPEG under a .png name must still be suggested as .jpg. */
        file = tg_file_fopen_replace(fixture, "wb");
        if (file == 0) {
            return 2;
        }
        named = fwrite(jpeg_header, 1, sizeof(jpeg_header), file) ==
                sizeof(jpeg_header);
        if (fclose(file) != 0) {
            named = 0;
        }
        named = named && tg_gui_photo_default_filename(
                            name, sizeof(name), 0x11UL, 0x1234UL, fixture) == 0;
        (void)remove(fixture);
        if (!named ||
            strcmp(name, "photo-00001234.jpg") != 0 ||
            tg_gui_photo_build_destination(path, sizeof(path),
                                           "RAM:Downloads", name) != 0 ||
            strcmp(path, "RAM:Downloads/photo-00001234.jpg") != 0 ||
            tg_gui_photo_build_destination(path, sizeof(path),
                                           "RAM:", name) != 0 ||
            strcmp(path, "RAM:photo-00001234.jpg") != 0 ||
            tg_gui_photo_save_allowed(1, 0) ||
            !tg_gui_photo_save_allowed(1, 1) ||
            !tg_gui_photo_save_allowed(0, 0)) {
            puts("gui self-test: photo save-as path policy mismatch");
            return 2;
        }
        /* Cache names currently end in .jpg. A PNG keeps its actual format,
           including after a fresh fetch; a missing/unknown header is refused. */
        fixture = "tg-photo-name-selftest.jpg";
        file = tg_file_fopen_replace(fixture, "wb");
        if (file == 0) {
            return 2;
        }
        named = fwrite(png_header, 1, sizeof(png_header), file) ==
                sizeof(png_header);
        if (fclose(file) != 0) {
            named = 0;
        }
        named = named && tg_gui_photo_default_filename(
                            name, sizeof(name), 0x11UL, 0x1234UL, fixture) == 0;
        if (!named || strcmp(name, "photo-00001234.png") != 0 ||
            tg_gui_photo_default_filename(name, 5UL, 0x11UL, 0x1234UL,
                                           fixture) == 0 || name[0] != '\0') {
            (void)remove(fixture);
            puts("gui self-test: PNG save-as format mismatch");
            return 2;
        }
        file = tg_file_fopen_replace(fixture, "wb");
        if (file == 0) {
            return 2;
        }
        (void)fwrite(png_header, 1, 7U, file);
        fclose(file);
        named = tg_gui_photo_default_filename(name, sizeof(name), 0x11UL,
                                               0x1234UL, fixture);
        (void)remove(fixture);
        if (named == 0 || name[0] != '\0' ||
            tg_gui_photo_default_filename(name, sizeof(name), 0x11UL,
                                           0x1234UL, fixture) == 0) {
            puts("gui self-test: unknown/missing photo got a format");
            return 2;
        }
    }

    tg_gui_paint(&state, &backend);

    ok = 1;
    if (record.fills <= 0 || record.texts <= 0 || record.avatars <= 0 ||
        record.photos != 1) {
        ok = 0;
    }
    if (record.min_x < 0 || record.min_y < 0) {
        ok = 0;
    }
    if (record.max_x > record.width || record.max_y > record.height) {
        ok = 0;
    }
    /* The demo's one "seen" own message must emit exactly one receipt mark. */
    if (record.read_marks != 1) {
        printf("gui self-test: expected 1 read mark, drew %d\n",
               record.read_marks);
        return 2;
    }
    if (record.forbidden_hits != 0) {
        puts("gui self-test: ready photo must hide the [Photo] fallback");
        return 2;
    }
    if (!ok) {
        printf("gui self-test: failed (%d fills, %d avatars, %d photos, %d texts, "
               "bounds x[%d..%d] y[%d..%d] in %dx%d)\n",
               record.fills, record.avatars, record.photos, record.texts, record.min_x,
               record.max_x, record.min_y, record.max_y, record.width,
               record.height);
        return 2;
    }

    /* Repaint at another window width: the bubble geometry changes, but the
       backend's photo identity remains the same canonical cache entry. */
    record.width = 390;
    tg_gui_paint(&state, &backend);
    if (record.photos != 2 || record.photo_decodes != 1 ||
        !record.photo_size_changed) {
        puts("gui self-test: photo cache followed bubble geometry");
        return 2;
    }
    record.width = 480;

    /* 0.9 step 12: a channel's post has a share button beside its bubble,
       found by its own hit; one's own messages and other rows have none. */
    {
        int in = -1;
        int own = -1;
        int m;
        int ok_share;

        unsigned long saved_in_id = 0UL;
        unsigned long saved_own_id = 0UL;

        for (m = 0; m < state.message_count; ++m) {
            if (!state.messages[m].is_system) {
                if (state.messages[m].is_own) {
                    own = own < 0 ? m : own;
                } else {
                    in = in < 0 ? m : in;
                }
            }
        }
        ok_share = in >= 0 && own >= 0;
        if (ok_share) {
            saved_in_id = state.messages[in].id;
            saved_own_id = state.messages[own].id;
            state.messages[in].id = 701UL;
            state.messages[own].id = 702UL;
            state.messages[in].is_post = 1;
            state.messages[own].is_post = 1;
            tg_gui_paint(&state, &backend);
            ok_share = state.share_w[in] != 0 && state.share_w[own] == 0 &&
                       tg_gui_share_hit(&state, state.share_x[in] + 9,
                                        state.share_y[in] + 9) == in &&
                       tg_gui_share_hit(&state, state.share_x[in] - 3,
                                        state.share_y[in] + 9) == -1 &&
                       state.share_x[in] >= state.msg_left[in];
            state.messages[in].is_post = 0;
            state.messages[own].is_post = 0;
            state.messages[in].id = saved_in_id;
            state.messages[own].id = saved_own_id;
            tg_gui_paint(&state, &backend);
            ok_share = ok_share && state.share_w[in] == 0 &&
                       tg_gui_share_hit(&state, 0, 0) == -1;
        }
        if (!ok_share) {
            puts("gui self-test: a post's share button is not where it is hit");
            return 2;
        }
    }

    /* A photo is a first-class click target. With inline media disabled the
       backend must receive no photo primitive at all, while the [Photo] label
       keeps the same on-demand viewer hit target. */
    {
        tg_gui_record off_record;
        int hit;

        hit = tg_gui_hit_test(&state, 390, 320, 10,
                              state.photo_x[1] + state.photo_w[1] / 2,
                              state.photo_y[1] + state.photo_h[1] / 2);
        if (hit != TG_GUI_HIT_PHOTO_BASE - 1) {
            puts("gui self-test: inline photo hit-test mismatch");
            return 2;
        }
        state.inline_photos = 0;
        memset(&off_record, 0, sizeof(off_record));
        off_record.width = 480;
        off_record.height = 320;
        off_record.min_x = off_record.width;
        off_record.min_y = off_record.height;
        backend.context = &off_record;
        tg_gui_paint(&state, &backend);
        hit = tg_gui_hit_test(&state, 480, 320, 10,
                              state.photo_x[1] + state.photo_w[1] / 2,
                              state.photo_y[1] + state.photo_h[1] / 2);
        state.inline_photos = 1;
        backend.context = &record;
        if (off_record.photos != 0 || state.photo_w[1] <= 0 ||
            state.photo_h[1] <= 0 || hit != TG_GUI_HIT_PHOTO_BASE - 1) {
            puts("gui self-test: disabled inline photo did background work");
            return 2;
        }

        /* Issue #14: a text longer than one message goes as several. The
           cut falls on the last line break of the room, else on its last
           space, a line break in the first half losing to a space in the
           second; a long word is cut at the room but never inside an emoji
           pair; the breaks cut on do not open the next part; a blank part
           is not counted. A composer holding four messages is wrapped from
           a line near its end, and its rows end where the text ends; a
           caret above that tail is not drawn from a wrong offset. */
        {
            static char big[TG_GUI_INPUT_MAX];
            unsigned long starts[TG_GUI_WRAP_MAX_LINES];
            unsigned long lengths[TG_GUI_WRAP_MAX_LINES];
            unsigned long next = 99UL;
            unsigned long total;
            unsigned long i;
            char pair[2];
            int lines;
            int l;

            if (tg_gui_message_part("hello", 5UL, 10UL, &next) != 5UL ||
                next != 5UL || tg_gui_message_parts("hello", 10UL) != 1UL ||
                tg_gui_message_part("aaaaaa\nbbb ccc", 14UL, 10UL, &next) !=
                    6UL || next != 7UL ||
                tg_gui_message_part("aaaaaaa bbbbbbbb", 16UL, 10UL, &next) !=
                    7UL || next != 8UL ||
                tg_gui_message_part("aa\naaaaa bbbbbb", 15UL, 10UL, &next) !=
                    8UL || next != 9UL ||
                tg_gui_message_part("a bbbbbbbbbbbb", 14UL, 10UL, &next) !=
                    1UL || next != 2UL ||
                tg_gui_message_part("abcdefghijklmno", 15UL, 10UL, &next) !=
                    10UL || next != 10UL ||
                tg_gui_message_part("aaaaaaaa\n\n\n\nbbbbbb", 18UL, 10UL,
                                    &next) != 8UL || next != 12UL ||
                tg_gui_message_parts("aaaaaaaa\n\n\n\nbbbbbb", 10UL) != 2UL ||
                tg_gui_message_parts("aaaaaaaaaa          ", 10UL) != 1UL ||
                tg_gui_message_parts("          aaaa", 10UL) != 1UL ||
                tg_gui_message_parts("", 10UL) != 0UL ||
                !tg_gui_message_part_blank(" \n ", 3UL) ||
                tg_gui_message_part_blank(" a", 2UL)) {
                puts("gui self-test: long text cut in the wrong place");
                return 2;
            }
            tg_gui_emoji_encode(7UL, pair);
            memcpy(big, "abcdefghi", 9);
            big[9] = pair[0];
            big[10] = pair[1];
            memcpy(big + 11, "xyz", 4);
            if (tg_gui_message_part(big, 14UL, 10UL, &next) != 9UL ||
                next != 9UL ||
                !tg_gui_emoji_pair_at(big, 14UL, next, 0)) {
                puts("gui self-test: long text cut inside an emoji pair");
                return 2;
            }
            /* every part of a full composer within one message, and all of
               the text in the parts */
            for (i = 0UL; i + 1UL < sizeof(big); ++i) {
                big[i] = (char)((i % 61UL) == 60UL ? '\n'
                                : (i % 7UL) == 6UL ? ' ' : 'a' + (char)(i % 7UL));
            }
            big[sizeof(big) - 1UL] = '\0';
            total = (unsigned long)strlen(big);
            {
                unsigned long at = 0UL;
                unsigned long kept = 0UL;
                unsigned long count = 0UL;

                while (at < total) {
                    unsigned long part = tg_gui_message_part(
                        big + at, total - at, TG_GUI_MSG_TEXT_MAX - 1UL, &next);
                    unsigned long b;

                    if (part == 0UL || part > TG_GUI_MSG_TEXT_MAX - 1UL ||
                        next < part) {
                        puts("gui self-test: a long text part is too big");
                        return 2;
                    }
                    for (b = part; b < next; ++b) {
                        if (big[at + b] != ' ' && big[at + b] != '\n') {
                            puts("gui self-test: a long text lost a letter");
                            return 2;
                        }
                    }
                    kept += part;
                    at += next;
                    ++count;
                }
                /* lines end on a line break, so four messages' worth of
                   bytes can need a fifth for the last line or so */
                if (count < 4UL || count > 5UL ||
                    tg_gui_message_parts(big, TG_GUI_MSG_TEXT_MAX - 1UL) !=
                        count ||
                    kept + (4UL * count) < total) {
                    puts("gui self-test: a full composer splits wrongly");
                    return 2;
                }
            }
            memcpy(state.input, big, total + 1UL);
            lines = tg_gui_input_wrap(&state, &backend, 640,
                                      tg_gui_sidebar_w(640), starts, lengths);
            if (lines < 1 || lines >= TG_GUI_WRAP_MAX_LINES ||
                starts[0] == 0UL || big[starts[0] - 1UL] != '\n' ||
                starts[lines - 1] + lengths[lines - 1] != total) {
                puts("gui self-test: a long composer is not wrapped from its end");
                return 2;
            }
            for (l = 1; l < lines; ++l) {
                if (starts[l] < starts[l - 1] + lengths[l - 1]) {
                    puts("gui self-test: long composer rows out of order");
                    return 2;
                }
            }
            /* a run of one-letter lines: no more rows than the tail allows */
            for (i = 0UL; i + 2UL < sizeof(big); i += 2UL) {
                big[i] = 'x';
                big[i + 1UL] = '\n';
            }
            big[i] = 'x';
            big[i + 1UL] = '\0';
            total = (unsigned long)strlen(big);
            memcpy(state.input, big, total + 1UL);
            lines = tg_gui_input_wrap(&state, &backend, 640,
                                      tg_gui_sidebar_w(640), starts, lengths);
            if (lines < 1 ||
                (unsigned long)lines > TG_GUI_INPUT_WRAP_TAIL_LINES + 1UL ||
                starts[lines - 1] + lengths[lines - 1] != total) {
                puts("gui self-test: short lines overflow the composer wrap");
                return 2;
            }
            {
                int was_mode = state.mode;
                int was_composing = state.composing;
                int was_cursor = state.cursor_on;

                state.mode = TG_GUI_MODE_CHAT;
                state.composing = 1;
                state.cursor_on = 1;
                state.input_caret = 0; /* above the wrapped tail */
                tg_gui_paint(&state, &backend);
                state.mode = was_mode;
                state.composing = was_composing;
                state.cursor_on = was_cursor;
            }
            state.input[0] = '\0';
            state.input_caret = 0;
        }

        /* 0.0.93: emoji pairs. Encode and decode round-trip every glyph index,
           '@' is never an index byte, the wrap never splits a pair on a forced
           break, the recording backend measures a pair as one cell, and the
           composer insert puts the two bytes at the caret. */
        {
            unsigned long k;
            unsigned long back;
            char pair[2];
            char text[40];
            unsigned long starts[TG_GUI_WRAP_MAX_LINES];
            unsigned long lengths[TG_GUI_WRAP_MAX_LINES];
            int lines;
            int l;

            for (k = 0UL; k < TG_GUI_EMOJI_MAX; ++k) {
                if (!tg_gui_emoji_encode(k, pair) || pair[1] == '@' ||
                    !tg_gui_emoji_pair_at(pair, 2UL, 0UL, &back) || back != k) {
                    printf("gui self-test: emoji pair %lu does not round-trip\n", k);
                    return 2;
                }
            }
            if (tg_gui_emoji_encode(TG_GUI_EMOJI_MAX, pair) ||
                tg_gui_emoji_pair_at("\x80@", 2UL, 0UL, &back) ||
                tg_gui_emoji_pair_at("a\x80", 2UL, 1UL, &back)) {
                puts("gui self-test: emoji pair accepted out of range");
                return 2;
            }
            /* 1.0: Cyrillic pairs. Every letter round-trips to its
               codepoint, past the last one the bytes are no pair, a
               received Cyrillic name becomes pairs only while the window
               has its Cyrillic font, and text for the system spells it in
               Latin letters. */
            {
                unsigned long cp;
                unsigned long cps[3];
                char got[32];
                int c;

                cps[0] = 0x400UL;
                cps[1] = 0x45fUL;
                cps[2] = 0x491UL;
                for (cp = 0x400UL; cp <= 0x491UL; ++cp) {
                    int ok = (cp <= 0x45fUL || cp >= 0x490UL);

                    if (tg_gui_cyr_encode(cp, pair) != ok ||
                        (ok && (pair[1] == '@' ||
                                !tg_gui_emoji_pair_at(pair, 2UL, 0UL, &back) ||
                                tg_gui_cyr_codepoint(back) != cp))) {
                        printf("gui self-test: Cyrillic %04lx does not "
                               "round-trip\n", cp);
                        return 2;
                    }
                }
                for (c = 0; c < 3; ++c) {
                    (void)tg_gui_cyr_encode(cps[c], pair);
                    if (!TG_GUI_PAIR_PREFIX(pair[0])) {
                        puts("gui self-test: Cyrillic prefix wrong");
                        return 2;
                    }
                }
                if (tg_gui_emoji_pair_at("\x83'", 2UL, 0UL, &back) ||
                    tg_gui_cyr_codepoint(0UL) != 0UL) {
                    puts("gui self-test: Cyrillic pair past the last letter");
                    return 2;
                }
                /* "Привет" */
                tg_gui_driver_text_from_utf8(
                    got, sizeof(got),
                    "\xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82");
                if (strcmp(got, "Privet") != 0) {
                    printf("gui self-test: Cyrillic without its font: %s\n",
                           got);
                    return 2;
                }
                tg_gui_cyr_pairs = 1;
                tg_gui_driver_text_from_utf8(
                    got, sizeof(got),
                    "\xd0\x9f\xd1\x80\xd0\xb8 \xc3\xa8");
                tg_gui_cyr_pairs = 0;
                if (strlen(got) != 8U ||
                    !tg_gui_emoji_pair_at(got, 8UL, 0UL, &back) ||
                    tg_gui_cyr_codepoint(back) != 0x41fUL ||
                    !tg_gui_emoji_pair_at(got, 8UL, 4UL, &back) ||
                    tg_gui_cyr_codepoint(back) != 0x438UL ||
                    got[6] != ' ' || (unsigned char)got[7] != 0xe8U ||
                    tg_gui_text_unit_len(got, 8UL, 2UL) != 2UL) {
                    puts("gui self-test: Cyrillic with its font not pairs");
                    return 2;
                }
                tg_gui_emoji_expand_pairs(text, sizeof(text), got);
                if (strcmp(text, "Pri \xe8") != 0) {
                    printf("gui self-test: Cyrillic for the system: %s\n",
                           text);
                    return 2;
                }
            }
            /* 7 letters then a pair, no spaces, in 8 cells of 6 px: the forced
               break must land BEFORE the pair, never inside it. */
            tg_gui_emoji_encode(5UL, pair);
            memcpy(text, "abcdefg", 7);
            text[7] = pair[0]; text[8] = pair[1]; text[9] = 'h'; text[10] = '\0';
            lines = tg_gui_wrap(&backend, text, 8 * 6 + 1, starts, lengths,
                                TG_GUI_WRAP_MAX_LINES);
            for (l = 0; l < lines; ++l) {
                unsigned long e = starts[l] + lengths[l];

                if (e > 0UL && e <= 10UL &&
                    tg_gui_emoji_pair_at(text, 10UL, e - 1UL, 0)) {
                    puts("gui self-test: wrap split an emoji pair");
                    return 2;
                }
            }
            if (tg_gui_rec_text_width(&backend, text, 10UL) !=
                8 * 6 + TG_GUI_REC_EMOJI_CELL) {
                puts("gui self-test: recording width of a pair");
                return 2;
            }
            strcpy(state.input, "ab");
            state.input_caret = 1;
            if (!tg_gui_composer_insert_emoji(&state, 5UL) ||
                state.input_caret != 3 || strlen(state.input) != 4UL ||
                state.input[0] != 'a' || state.input[3] != 'b' ||
                !tg_gui_emoji_pair_at(state.input, 4UL, 1UL, &back) || back != 5UL) {
                puts("gui self-test: composer emoji insert");
                return 2;
            }
            state.input[0] = '\0';
            state.input_caret = 0;
        }

        /* 0.0.98: a typed emoticon standing alone becomes its emoji when a
           space follows (or the message is sent), Backspace straight after
           brings the characters back once, and words, links and the switch
           being off leave the text alone. */
        {
            unsigned long idx = 0UL;
            int failed = 0;
            int smile = tg_gui_emoji_index_of(0x1f642UL);
            int heart = tg_gui_emoji_index_of(0x2764UL);

            state.emoticon_replace = 1;
            state.emoticon_undo_at = -1;
            strcpy(state.input, ":) ");
            state.input_caret = 3;
            if (!tg_gui_composer_emoticon(&state, 2UL) ||
                strlen(state.input) != 3UL || state.input[2] != ' ' ||
                state.input_caret != 3 ||
                !tg_gui_emoji_pair_at(state.input, 3UL, 0UL, &idx) ||
                (int)idx != smile) {
                failed = 1;
            }
            if (!tg_gui_composer_emoticon_undo(&state) ||
                strcmp(state.input, ":) ") != 0 || state.input_caret != 3 ||
                tg_gui_composer_emoticon_undo(&state)) {
                failed = 1;
            }
            strcpy(state.input, "ok :-) yes"); /* caret at the end */
            state.input_caret = 10;
            if (!tg_gui_composer_emoticon(&state, 6UL) ||
                state.input_caret != 9 || strlen(state.input) != 9UL ||
                strcmp(state.input + 5, " yes") != 0) {
                failed = 1;
            }
            strcpy(state.input, "<3");
            state.input_caret = 2;
            if (!tg_gui_composer_emoticon(&state, 2UL) ||
                !tg_gui_emoji_pair_at(state.input, 2UL, 0UL, &idx) ||
                (int)idx != heart) {
                failed = 1;
            }
            strcpy(state.input, "a:) http://x.com/:) :/");
            state.input_caret = 0;
            if (tg_gui_composer_emoticon(&state, 3UL) ||
                tg_gui_composer_emoticon(&state, 19UL) ||
                tg_gui_composer_emoticon(&state, 22UL)) {
                failed = 1;
            }
            strcpy(state.input, ":)");
            state.emoticon_replace = 0;
            failed |= tg_gui_composer_emoticon(&state, 2UL);
            state.emoticon_replace = 1;
            state.emoji_enabled = 0;
            failed |= tg_gui_composer_emoticon(&state, 2UL);
            state.emoji_enabled = 1;
            if (failed || strcmp(state.input, ":)") != 0) {
                puts("gui self-test: emoticon replacement");
                return 2;
            }
            state.input[0] = '\0';
            state.input_caret = 0;
            state.emoticon_undo_at = -1;
        }

        /* 0.0.93: the emoji picker paints inside the window with one glyph per
           cell, the arrows move the highlight, ENTER inserts and puts the
           glyph at the front of the recents, and a click on a cell hits it. */
        {
            tg_gui_record em_record;
            int before;
            int hit;

            state.composing = 1;
            state.input[0] = '\0';
            state.input_caret = 0;
            state.emoji_recent_count = 0;
            tg_gui_emoji_open(&state);
            memset(&em_record, 0, sizeof(em_record));
            em_record.width = 480;
            em_record.height = 320;
            em_record.min_x = em_record.width;
            em_record.min_y = em_record.height;
            backend.context = &em_record;
            tg_gui_paint(&state, &backend);
            if (em_record.glyphs < 20 || em_record.min_x < 0 ||
                em_record.max_x > 480 || em_record.min_y < 0 ||
                em_record.max_y > 320) {
                printf("gui self-test: emoji panel drew %d glyphs, box %d..%d x %d..%d\n",
                       em_record.glyphs, em_record.min_x, em_record.max_x,
                       em_record.min_y, em_record.max_y);
                return 2;
            }
            /* No highlight until an arrow shows it, and that first arrow
               moves nothing: until then ENTER sends. */
            if (state.emoji_keyed) {
                puts("gui self-test: emoji panel opened with a highlight");
                return 2;
            }
            tg_gui_emoji_move(&state, 1, 0);
            if (!state.emoji_keyed || state.emoji_sel != 0) {
                printf("gui self-test: first emoji arrow (keyed %d, sel %d)\n",
                       state.emoji_keyed, state.emoji_sel);
                return 2;
            }
            tg_gui_emoji_move(&state, 1, 0);
            tg_gui_emoji_move(&state, 0, 1);
            before = state.emoji_sel;
            if (before <= 1 || !tg_gui_emoji_pick(&state) ||
                strlen(state.input) != 2UL || state.emoji_recent_count != 1 ||
                state.emoji_recent[0] != (unsigned short)before) {
                puts("gui self-test: emoji pick / recents");
                return 2;
            }
            /* a pick hides the highlight: the next ENTER sends */
            if (state.emoji_keyed) {
                puts("gui self-test: emoji highlight kept after a pick");
                return 2;
            }
            /* the new recents row shifted the sheet by one cell: the
               highlight must still sit on the glyph just picked, and a
               second pick must repeat it */
            if (state.emoji_sel != before + 1 || !tg_gui_emoji_pick(&state) ||
                strlen(state.input) != 4UL || state.input[2] != state.input[0] ||
                state.input[3] != state.input[1] ||
                state.emoji_recent_count != 1) {
                printf("gui self-test: emoji highlight after pick (sel %d, before %d)\n",
                       state.emoji_sel, before);
                return 2;
            }
            /* now a recents row exists: repaint and hit its first cell */
            tg_gui_paint(&state, &backend);
            hit = tg_gui_hit_test(&state, 480, 320, 10,
                                  (tg_gui_sidebar_w(480)) + 8 + 2 + 3,
                                  tg_gui_emoji_geom_y + 2 + 3);
            if (hit != TG_GUI_HIT_EMOJI_BASE + 0) {
                printf("gui self-test: emoji hit test gave %d\n", hit);
                return 2;
            }
            tg_gui_emoji_close(&state);
            /* the smiley button sits between the input and Send */
            hit = tg_gui_hit_test(&state, 480, 320, 10, 480 - 64 - 4, 292);
            if (hit != TG_GUI_HIT_EMOJI_BUTTON) {
                printf("gui self-test: emoji button hit gave %d\n", hit);
                return 2;
            }
            (void)remove("data/telegram-emoji-recent.txt");
            state.input[0] = '\0';
            state.input_caret = 0;
            state.emoji_recent_count = 0;
            backend.context = &record;
        }

        /* 1.0: the sticker panel. 120 stickers of a set cut at 120 of 150:
           the band says so between its arrows, a few rows show, the first
           arrow only shows the highlight, the rows follow it down, the
           wheel scrolls, a click names its cell or arrow, and a note in
           place of the grid takes no clicks. */
        {
            tg_gui_record st_record;
            tg_gui_sticker_geom sgeo;
            int k;
            int hit;
            int sx;
            int sy;

            state.composing = 0;
            tg_gui_emoji_open(&state);
            tg_gui_sticker_open(&state);
            if (!state.sticker_active || state.emoji_active ||
                !state.composing) {
                puts("gui self-test: sticker panel open");
                return 2;
            }
            for (k = 0; k < TG_GUI_STICKER_CELLS_MAX; ++k) {
                tg_gui_sticker_set_label(&state, k,
                                         (k % 2) == 0 ? "\xf0\x9f\x98\x80"
                                                      : "ok fine");
            }
            if (!tg_gui_emoji_pair_at(state.sticker_label[0],
                                      strlen(state.sticker_label[0]), 0UL,
                                      0) ||
                strcmp(state.sticker_label[1], "ok") != 0) {
                puts("gui self-test: sticker labels");
                return 2;
            }
            state.sticker_count = TG_GUI_STICKER_CELLS_MAX;
            state.sticker_total = 150UL;
            state.sticker_tabs = 3;
            state.sticker_note[0] = '\0';
            tg_gui_copy(state.sticker_title, sizeof(state.sticker_title),
                        "Cats");
            memset(&st_record, 0, sizeof(st_record));
            st_record.width = 480;
            st_record.height = 320;
            st_record.min_x = st_record.width;
            st_record.min_y = st_record.height;
            st_record.watch_text[0] = "Cats (120/150)";
            backend.context = &st_record;
            tg_gui_paint(&state, &backend);
            tg_gui_sticker_geometry(&state, 480, 320, 10, &sgeo);
            if (st_record.watch_hits[0] != 1 || st_record.glyphs < 10 ||
                st_record.min_x < 0 || st_record.max_x > 480 ||
                st_record.min_y < 0 || st_record.max_y > 320 ||
                sgeo.rows >= sgeo.rows_total || sgeo.rows < 1) {
                printf("gui self-test: sticker panel band %d, %d glyphs, "
                       "rows %d of %d\n", st_record.watch_hits[0],
                       st_record.glyphs, sgeo.rows, sgeo.rows_total);
                return 2;
            }
            sx = tg_gui_sidebar_w(480) + 8;
            sy = tg_gui_sticker_geom_y;
            if (tg_gui_hit_test(&state, 480, 320, 10, sx + 2 + 3,
                                sy + sgeo.band_h + 2 + 3) !=
                    TG_GUI_HIT_STICKER_BASE ||
                tg_gui_hit_test(&state, 480, 320, 10,
                                sx + 2 + sgeo.cell + 3,
                                sy + sgeo.band_h + 2 + sgeo.cell + 3) !=
                    TG_GUI_HIT_STICKER_BASE + sgeo.cols + 1 ||
                tg_gui_hit_test(&state, 480, 320, 10, sx + 3, sy + 3) !=
                    TG_GUI_HIT_STICKER_PREV ||
                tg_gui_hit_test(&state, 480, 320, 10, sx + sgeo.w - 3,
                                sy + 3) != TG_GUI_HIT_STICKER_NEXT) {
                puts("gui self-test: sticker panel hits");
                return 2;
            }
            tg_gui_sticker_move(&state, 0, 1);
            if (!state.sticker_keyed || state.sticker_sel != 0) {
                puts("gui self-test: first sticker arrow");
                return 2;
            }
            for (k = 0; k < sgeo.rows + 1; ++k) {
                tg_gui_sticker_move(&state, 0, 1);
            }
            tg_gui_sticker_move(&state, 1, 0);
            if (state.sticker_sel != (sgeo.rows + 1) * sgeo.cols + 1 ||
                state.sticker_top != 2) {
                printf("gui self-test: sticker rows follow (sel %d, top %d)\n",
                       state.sticker_sel, state.sticker_top);
                return 2;
            }
            /* the highlighted cell, scrolled, is still the one a click
               finds where it is drawn */
            tg_gui_paint(&state, &backend);
            hit = tg_gui_hit_test(
                &state, 480, 320, 10, sx + 2 + sgeo.cell + 3,
                tg_gui_sticker_geom_y + sgeo.band_h + 2 +
                    (sgeo.rows - 1) * sgeo.cell + 3);
            if (hit != TG_GUI_HIT_STICKER_BASE + state.sticker_sel) {
                printf("gui self-test: scrolled sticker hit %d (sel %d)\n",
                       hit, state.sticker_sel);
                return 2;
            }
            tg_gui_sticker_scroll(&state, 100);
            if (state.sticker_top != sgeo.rows_total - sgeo.rows) {
                puts("gui self-test: sticker wheel down");
                return 2;
            }
            tg_gui_sticker_scroll(&state, -100);
            /* a row that is not full: down from above it stays put */
            state.sticker_count = sgeo.cols + 1;
            state.sticker_sel = 3;
            tg_gui_sticker_move(&state, 0, 1);
            if (state.sticker_sel != 3 || state.sticker_top != 0) {
                printf("gui self-test: sticker down past the end (sel %d)\n",
                       state.sticker_sel);
                return 2;
            }
            tg_gui_copy(state.sticker_note, sizeof(state.sticker_note),
                        "Reading your stickers...");
            tg_gui_paint(&state, &backend);
            if (tg_gui_hit_test(&state, 480, 320, 10, sx + 2 + 3,
                                tg_gui_sticker_geom_y + sgeo.band_h + 2 +
                                    3) >= TG_GUI_HIT_STICKER_BASE) {
                puts("gui self-test: a sticker note took a click");
                return 2;
            }
            /* where pictures are on: larger cells, the backend asked for
               each cell that has a still, its picture in place of the
               emoji when ready, the emoji while it is not */
            {
                int plain_cell = sgeo.cell;
                int glyphs_waiting;

                state.sticker_note[0] = '\0';
                state.sticker_count = 6;
                state.sticker_sel = 0;
                state.sticker_top = 0;
                state.sticker_keyed = 0;
                memset(state.sticker_id_hi, 0, sizeof(state.sticker_id_hi));
                memset(state.sticker_id_lo, 0, sizeof(state.sticker_id_lo));
                state.sticker_id_hi[0] = 7UL;
                state.sticker_id_lo[0] = 1UL;
                state.sticker_id_hi[2] = 7UL;
                state.sticker_id_lo[2] = 3UL;
                state.sticker_pictures = 1;
                tg_gui_sticker_geometry(&state, 480, 320, 10, &sgeo);
                backend.sticker_image = tg_gui_test_sticker_image;
                tg_gui_test_sticker_ready = 0UL;
                tg_gui_test_sticker_calls = 0;
                memset(&st_record, 0, sizeof(st_record));
                st_record.width = 480;
                st_record.height = 320;
                tg_gui_paint(&state, &backend);
                glyphs_waiting = st_record.glyphs;
                if (sgeo.cell < 40 || sgeo.cell <= plain_cell ||
                    tg_gui_test_sticker_calls != 2 ||
                    tg_gui_test_sticker_side != sgeo.cell - 6) {
                    printf("gui self-test: sticker pictures cell %d (plain "
                           "%d), %d asked, side %d\n", sgeo.cell, plain_cell,
                           tg_gui_test_sticker_calls,
                           tg_gui_test_sticker_side);
                    return 2;
                }
                tg_gui_test_sticker_ready = 1UL;
                tg_gui_test_sticker_calls = 0;
                memset(&st_record, 0, sizeof(st_record));
                st_record.width = 480;
                st_record.height = 320;
                tg_gui_paint(&state, &backend);
                if (tg_gui_test_sticker_calls != 2 ||
                    st_record.glyphs != glyphs_waiting - 1) {
                    printf("gui self-test: a ready sticker picture %d "
                           "glyphs (was %d), %d asked\n", st_record.glyphs,
                           glyphs_waiting, tg_gui_test_sticker_calls);
                    return 2;
                }
                backend.sticker_image = 0;
                state.sticker_pictures = 0;
            }
            tg_gui_emoji_open(&state);
            if (state.sticker_active || !state.emoji_active) {
                puts("gui self-test: the emoji panel did not take the place");
                return 2;
            }
            tg_gui_emoji_close(&state);
            state.sticker_note[0] = '\0';
            state.sticker_count = 0;
            state.sticker_total = 0UL;
            state.composing = 0;
            backend.context = &record;
        }

        /* Turning emoji off while composing removes both UI entry points,
           closes the picker and keeps the existing pair intact. */
        {
            tg_gui_record disabled;
            char kept[8];
            int enabled_width;
            int h;

            state.input[0] = '\0';
            state.input_caret = 0;
            if (!tg_gui_composer_insert_emoji(&state, 0UL)) {
                puts("gui self-test: emoji toggle fixture");
                return 2;
            }
            strcpy(kept, state.input);
            tg_gui_emoji_open(&state);
            enabled_width = tg_gui_input_text_w(&state, 480, tg_gui_sidebar_w(480));
            tg_gui_set_emoji_enabled(&state, 0);
            if (state.emoji_active || !state.emoji_explicit ||
                !state.emoji_default_resolved || !state.inline_photos) {
                puts("gui self-test: emoji toggle did not close picker independently");
                return 2;
            }
            tg_gui_emoji_open(&state);
            if (state.emoji_active || tg_gui_emoji_pick(&state) ||
                tg_gui_composer_insert_emoji(&state, 1UL) ||
                strcmp(kept, state.input) != 0 || state.input_caret != 2) {
                puts("gui self-test: disabled emoji changed the composer");
                return 2;
            }
            memset(&disabled, 0, sizeof(disabled));
            disabled.width = 480;
            disabled.height = 320;
            backend.context = &disabled;
            tg_gui_paint(&state, &backend);
            if (disabled.glyphs != 0 ||
                tg_gui_hit_test(&state, 480, 320, 10, 480 - 64 - 4, 292) !=
                    TG_GUI_HIT_INPUT ||
                tg_gui_input_text_w(&state, 480, tg_gui_sidebar_w(480)) <=
                    enabled_width) {
                puts("gui self-test: disabled emoji still paints or reserves its button");
                return 2;
            }
            for (h = 8; h <= 24; ++h) {
                if (tg_gui_emoji_inline_size(&state, h) != 0) {
                    puts("gui self-test: disabled emoji still selects graphical text");
                    return 2;
                }
            }
            tg_gui_set_emoji_enabled(&state, 1);
            for (h = 8; h <= 24; ++h) {
                if (tg_gui_emoji_inline_size(&state, h) != (h < 16 ? 16 : h)) {
                    puts("gui self-test: enabled emoji is unreadable on small font");
                    return 2;
                }
            }
            tg_gui_emoji_open(&state);
            if (!state.emoji_active || strcmp(kept, state.input) != 0) {
                puts("gui self-test: emoji cannot be enabled again");
                return 2;
            }
            tg_gui_emoji_close(&state);
            state.input[0] = '\0';
            state.input_caret = 0;
            backend.context = &record;
        }

        /* 0.0.92: with inline photos off, a sticker's marker says what the
           sticker is instead of "[Photo]", and it keeps the click target that
           opens the viewer. A photo's marker is unchanged. */
        {
            char kept[TG_GUI_MSG_TEXT_MAX];
            tg_gui_record st_record;

            strcpy(kept, state.messages[1].text);
            strcpy(state.messages[1].text, "[Sticker :)]");
            state.inline_photos = 0;
            memset(&st_record, 0, sizeof(st_record));
            st_record.width = 480;
            st_record.height = 320;
            st_record.min_x = st_record.width;
            st_record.min_y = st_record.height;
            st_record.forbidden = TG_STR(MSG_S_LBL_PHOTO);
            backend.context = &st_record;
            tg_gui_paint(&state, &backend);
            strcpy(state.messages[1].text, kept);
            state.inline_photos = 1;
            backend.context = &record;
            if (st_record.forbidden_hits != 0 || state.photo_w[1] <= 0) {
                puts("gui self-test: sticker marker fell back to [Photo]");
                return 2;
            }
        }
    }

    /* A small native font stays at its original size, centred in a readable
       emoji cell. Row spacing must contain it; OFF restores compact metrics. */
    {
        static const int metrics[][5] = {
            /* font height/baseline, line height, cell ascent, emoji square */
            {8, 6, 18, 10, 16},
            {9, 6, 18, 9, 16},
            {12, 9, 18, 11, 16},
            {16, 11, 18, 11, 16},
            {24, 18, 26, 18, 24}
        };
        tg_gui_state *draft = tg_gui_test_scratch_state();
        unsigned long i;
        int enabled;

        tg_gui_demo_state(draft);
        for (i = 0; i < sizeof(metrics) / sizeof(metrics[0]); ++i) {
            const int *m = metrics[i];

            draft->emoji_enabled = 1;
            if (tg_gui_font_line_height(draft, m[0]) != m[2] ||
                tg_gui_font_cell_ascent(draft, m[0], m[1]) != m[3] ||
                tg_gui_emoji_inline_size(draft, m[0]) != m[4]) {
                puts("gui self-test: emoji line metrics do not fit the glyph");
                return 2;
            }
            draft->emoji_enabled = 0;
            if (tg_gui_font_line_height(draft, m[0]) != m[0] + 2 ||
                tg_gui_font_cell_ascent(draft, m[0], m[1]) != m[1]) {
                puts("gui self-test: disabled emoji did not restore font metrics");
                return 2;
            }
        }
        for (enabled = 0; enabled <= 1; ++enabled) {
            tg_gui_record rec;
            tg_gui_backend b = backend;
            int sw = tg_gui_sidebar_w(1280);
            int y;

            memset(&rec, 0, sizeof(rec));
            rec.width = 1280;
            rec.height = 720;
            draft->emoji_enabled = enabled;
            rec.line_h = tg_gui_font_line_height(draft, 8);
            rec.ascent = tg_gui_font_cell_ascent(draft, 8, 6);
            b.context = &rec;
            b.font_ascent = tg_gui_rec_ascent;
            strcpy(draft->input, "abc");
            draft->input_caret = 2;
            draft->composing = 1;
            tg_gui_paint_input_row(draft, &b);
            y = rec.first_text_y;
            if (rec.first_text_x != sw + 34 ||
                tg_gui_input_click_caret(draft, &b, rec.first_text_x + 6, y) != 1 ||
                tg_gui_hit_test(draft, 1280, 720, rec.line_h,
                                 sw + 18, y) != TG_GUI_HIT_ATTACH_BUTTON ||
                tg_gui_hit_test(draft, 1280, 720, rec.line_h,
                                 rec.first_text_x, y) != TG_GUI_HIT_INPUT) {
                puts("gui self-test: paperclip overlaps input or shifts caret clicks");
                return 2;
            }
            /* 0.9 step 12: a bot's "/" stands after the clip and the
               text moves over by its width, clicks with it */
            draft->bot_menu = 1;
            tg_gui_paint_input_row(draft, &b);
            /* the "/" is the first text drawn, inside its button */
            if (rec.first_text_x < sw + 8 + TG_GUI_ATTACH_BUTTON_W ||
                rec.first_text_x >= sw + 8 + TG_GUI_ATTACH_BUTTON_W +
                                        TG_GUI_BOT_BUTTON_W ||
                tg_gui_hit_test(draft, 1280, 720, rec.line_h,
                                sw + 8 + TG_GUI_ATTACH_BUTTON_W + 4, y) !=
                    TG_GUI_HIT_BOT_MENU ||
                tg_gui_input_click_caret(
                    draft, &b, sw + 34 + TG_GUI_BOT_BUTTON_W + 6, y) != 1 ||
                tg_gui_hit_test(draft, 1280, 720, rec.line_h,
                                sw + 34 + TG_GUI_BOT_BUTTON_W, y) !=
                    TG_GUI_HIT_INPUT) {
                draft->bot_menu = 0;
                puts("gui self-test: a bot's / button overlaps the input");
                return 2;
            }
            draft->bot_menu = 0;
            tg_gui_paint_input_row(draft, &b);
            /* Shift+Enter (issue #18): a final line feed opens an empty
               row at once, which grows the box and takes the caret. */
            {
                int lh = rec.line_h;
                int row1 = (720 - (lh + 6)) - (2 * lh + 14) +
                           TG_GUI_INPUT_TEXT_PAD + lh + 1;

                strcpy(draft->input, "abc\n");
                draft->input_caret = 4;
                if (tg_gui_input_rows(draft, &b, 1280, sw) != 2 ||
                    tg_gui_input_click_caret(draft, &b,
                                             rec.first_text_x + 6,
                                             row1) != 4) {
                    puts("gui self-test: a final line feed opens no row");
                    return 2;
                }
                strcpy(draft->input, "abc\n\n");
                draft->input_caret = 5;
                if (tg_gui_input_rows(draft, &b, 1280, sw) != 3) {
                    puts("gui self-test: two final line feeds, not 3 rows");
                    return 2;
                }
                strcpy(draft->input, "abc");
                draft->input_caret = 2;
            }
            /* The login field centres the same 8-pixel font (baseline 6):
               as much air above the glyphs as below, emoji cell or not. */
            {
                int box_y = rec.height / 2 + 4;
                int box_h = rec.line_h + 8;
                int top_gap;
                int bottom_gap;
                int saved_mode = draft->mode;

                draft->mode = TG_GUI_MODE_LOGIN_PHONE;
                rec.texts = 0;
                tg_gui_paint_login_input(draft, &b);
                draft->mode = saved_mode;
                top_gap = rec.first_text_y - 6 - box_y;
                bottom_gap = box_y + box_h - rec.first_text_y - 2;
                if (rec.texts == 0 || top_gap - bottom_gap > 1 ||
                    bottom_gap - top_gap > 1) {
                    puts("gui self-test: login field text is not centred");
                    return 2;
                }
            }
            /* A bubble keeps air above its text and below its time, with no
               wide hole between them, in the emoji cell or not. The letters
               of the 8-pixel font run from baseline - 6 to baseline + 1. */
            {
                tg_gui_backend bb = b;
                int ret;
                int text_top;
                int time_top;
                int fill_bottom;

                rec.font_h = 8;
                bb.font_height = tg_gui_rec_font_height;
                memset(&draft->messages[0], 0, sizeof(draft->messages[0]));
                draft->messages[0].is_own = 1;
                strcpy(draft->messages[0].text, "abc");
                strcpy(draft->messages[0].time, "12:34");
                rec.texts = 0;
                rec.watch_text[0] = "12:34";
                rec.watch_hits[0] = 0;
                ret = tg_gui_paint_bubble(&bb, &draft->messages[0], 10, 480,
                                          10, rec.line_h, 0, 200, 0, 0, 1, 0,
                                          0, 0);
                rec.watch_text[0] = 0;
                rec.font_h = 0;
                text_top = rec.first_text_y - 6;
                time_top = rec.watch_y[0] - 6;
                fill_bottom = 10 + ret - 6;
                if (rec.texts == 0 || rec.watch_hits[0] != 1 ||
                    text_top - 10 < 3 ||
                    fill_bottom - (rec.watch_y[0] + 2) < 3 ||
                    time_top - (rec.first_text_y + 2) > (text_top - 10) + 4) {
                    puts("gui self-test: bubble text and time unevenly spaced");
                    return 2;
                }
            }
            if (enabled) {
                char pair[2];
                int glyph_bottom;
                int reply_band;

                /* Clicking the last pixel of the first line's tall emoji
                   must stay on that line, not select the next wrapped row. */
                memset(&draft->messages[0], 0, sizeof(draft->messages[0]));
                draft->messages[0].is_own = 1;
                (void)tg_gui_emoji_encode(0UL, pair);
                strcpy(draft->messages[0].text, "aXXb\nabc");
                draft->messages[0].text[1] = pair[0];
                draft->messages[0].text[2] = pair[1];
                draft->message_count = draft->msg_cached = 1;
                draft->msg_top[0] = 10;
                draft->tr_area_x = 10;
                draft->tr_area_w = 480;
                rec.texts = 0;
                (void)tg_gui_paint_bubble(&b, &draft->messages[0], 10, 480,
                                          10, rec.line_h, 0, 200, 0, 0, 1, 0, 0,
                                          0);
                glyph_bottom = rec.first_text_y - rec.ascent + 15;
                if (tg_gui_transcript_char_at(draft, &b, rec.line_h, 0,
                                               rec.first_text_x + 6,
                                               glyph_bottom) != 1) {
                    puts("gui self-test: tall emoji click leaked into next chat row");
                    return 2;
                }
                memcpy(draft->messages[0].reply_text, pair, 2);
                draft->messages[0].reply_text[2] = '\0';
                rec.texts = 0;
                (void)tg_gui_paint_bubble(&b, &draft->messages[0], 10, 480,
                                          10, rec.line_h, 0, 200, 0, 0, 1, 0, 0,
                                          0);
                {
                    tg_gui_bubble_geom rgeo;

                    /* The reply band starts below the bubble's top padding. */
                    tg_gui_bubble_geometry(&b, &draft->messages[0], 10, 480,
                                           rec.line_h, 0, 0, &rgeo);
                    reply_band = 10 + rgeo.header_h + rgeo.top_pad;
                }
                if (rec.first_text_y - rec.ascent < reply_band ||
                    rec.first_text_y - rec.ascent + 16 >
                        reply_band + rec.line_h) {
                    puts("gui self-test: tall reply emoji overlaps the message body");
                    return 2;
                }
            }
        }
        {
            /* A photo is known by its first bytes, whatever it is called:
               no extension, or another file's, changes nothing. */
            static const unsigned char jpg[8] = {
                0xffU, 0xd8U, 0xffU, 0xe0U, 0x00U, 0x10U, 'J', 'F'
            };
            static const unsigned char png[8] = {
                0x89U, 'P', 'N', 'G', 0x0dU, 0x0aU, 0x1aU, 0x0aU
            };
            static const unsigned char iff[12] = {
                'F', 'O', 'R', 'M', 0, 0, 1, 0, 'I', 'L', 'B', 'M'
            };
            static const char bare[] = "tg-photo-kind-test";
            static const char liar[] = "tg-photo-kind-test.jpg";
            unsigned char bad[8];
            int ok_kind;
            FILE *f;

            memcpy(bad, png, sizeof(bad));
            bad[7] = 0x00U;
            ok_kind = tg_gui_file_photo_kind(jpg, 8UL) == 1 &&
                      tg_gui_file_photo_kind(jpg, 3UL) == 1 &&
                      tg_gui_file_photo_kind(jpg, 2UL) == 0 &&
                      tg_gui_file_photo_kind(png, 8UL) == 2 &&
                      tg_gui_file_photo_kind(png, 7UL) == 0 &&
                      tg_gui_file_photo_kind(bad, 8UL) == 0 &&
                      tg_gui_file_photo_kind(iff, 12UL) == 0 &&
                      tg_gui_file_photo_kind(jpg, 0UL) == 0 &&
                      tg_gui_file_photo_kind(0, 8UL) == 0;
            (void)remove(bare);
            (void)remove(liar);
            ok_kind = ok_kind && !tg_gui_attachment_is_photo(bare) &&
                      !tg_gui_attachment_is_photo("") &&
                      !tg_gui_attachment_is_photo(0);
            f = fopen(bare, "wb"); /* a JPEG with no extension */
            if (f != 0) {
                fwrite(jpg, 1, sizeof(jpg), f);
                fclose(f);
            }
            ok_kind = ok_kind && f != 0 && tg_gui_attachment_is_photo(bare);
            f = fopen(bare, "wb"); /* a PNG with no extension */
            if (f != 0) {
                fwrite(png, 1, sizeof(png), f);
                fclose(f);
            }
            ok_kind = ok_kind && f != 0 && tg_gui_attachment_is_photo(bare);
            f = fopen(bare, "wb"); /* two bytes: too short to say */
            if (f != 0) {
                fwrite(jpg, 1, 2, f);
                fclose(f);
            }
            ok_kind = ok_kind && f != 0 && !tg_gui_attachment_is_photo(bare);
            f = fopen(liar, "wb"); /* called .jpg, and it is not one */
            if (f != 0) {
                fwrite(iff, 1, sizeof(iff), f);
                fclose(f);
            }
            ok_kind = ok_kind && f != 0 && !tg_gui_attachment_is_photo(liar);
            (void)remove(bare);
            (void)remove(liar);
            if (!ok_kind) {
                puts("gui self-test: attachment photo/file choice mismatch");
                return 2;
            }
        }
    }

    /* A buffered backend must know every opaque popup area, including its
       outline, to put it back above photos without calling a text renderer
       under a native layer lock. Full and caret paints must agree, and a
       closed popup must not leave a stale region in the next frame. */
    {
        tg_gui_state *draft = tg_gui_test_scratch_state();
        int mask;
        int caret;

        for (mask = 0; mask < 8; ++mask) {
            tg_gui_rect full[3];
            int expected = ((mask & 1) != 0) + ((mask & 2) != 0) +
                           ((mask & 4) != 0);

            tg_gui_demo_state(draft);
            draft->messages[1].id = 2UL;
            draft->composing = 1;
            draft->ctx_visible = (mask & 1) != 0;
            draft->ctx_msg = 1;
            draft->ctx_x = 320;
            draft->ctx_y = 200;
            draft->mention_active = (mask & 2) != 0;
            draft->mention_count = 1;
            strcpy(draft->mention_items[0], "sample");
            draft->emoji_enabled = 1;
            draft->emoji_active = (mask & 4) != 0;
            for (caret = 0; caret < 2; ++caret) {
                tg_gui_record rec;
                tg_gui_backend b = backend;
                int p;

                memset(&rec, 0, sizeof(rec));
                rec.width = 640;
                rec.height = 480;
                b.context = &rec;
                b.popup_area = tg_gui_rec_popup;
                if (caret) {
                    tg_gui_paint_caret(draft, &b);
                } else {
                    tg_gui_paint(draft, &b);
                }
                if (rec.popup_count != expected ||
                    rec.popup_frames != expected) {
                    puts("gui self-test: popup replay bounds miss an opaque frame");
                    return 2;
                }
                for (p = 0; p < expected; ++p) {
                    tg_gui_rect r = rec.popup_rects[p];

                    if (r.w <= 2 || r.h <= 2 || r.x < -1 || r.y < -1 ||
                        r.x + r.w > rec.width || r.y + r.h > rec.height) {
                        puts("gui self-test: popup replay bounds leave the window");
                        return 2;
                    }
                    if (!caret) {
                        full[p] = r;
                    } else if (r.x != full[p].x || r.y != full[p].y ||
                               r.w != full[p].w || r.h != full[p].h) {
                        puts("gui self-test: caret changes popup replay bounds");
                        return 2;
                    }
                }
            }
        }
    }

    /* Emoji spacing must not resize avatars, rows or the open-chat header.
       Record the actual painter at OS3 resolution, including odd native fonts,
       initials/photos, single/two-line rows and both subtitle/typing paths. */
    {
        static const int fonts[][11] = {
            /* native height/baseline, avatar diameters, search/row/header heights,
               then search/name/single-line/title baselines */
            {8, 6, 20, 18, 20, 32, 44, 12, 30, 70, 16},
            {9, 6, 22, 20, 21, 34, 47, 12, 31, 73, 16},
            {12, 9, 28, 26, 24, 40, 56, 15, 37, 87, 21},
            {16, 11, 36, 34, 28, 48, 68, 17, 43, 103, 25},
            {24, 18, 52, 50, 36, 64, 92, 24, 58, 138, 36}
        };
        tg_gui_state *draft = tg_gui_test_scratch_state();
        unsigned long f;
        int enabled;
        int images;

        for (f = 0; f < sizeof(fonts) / sizeof(fonts[0]); ++f) {
            for (enabled = 0; enabled <= 1; ++enabled) {
                /* images: 0 no image support, 1 images, 2 images with the
                   avatars setting off (initials, nothing asked for) */
                for (images = 0; images <= 2; ++images) {
                    tg_gui_record rec;
                    tg_gui_backend b = backend;
                    int w;

                    tg_gui_demo_state(draft);
                    tg_gui_set_emoji_enabled(draft, enabled);
                    if (images == 2) {
                        draft->avatars_enabled = 0;
                    }
                    strcpy(draft->chats[0].name, "Row name \x80!");
                    strcpy(draft->chats[0].preview, "Preview \x80!");
                    strcpy(draft->chats[1].name, "Single \x80!");
                    draft->chats[1].preview[0] = '\0';
                    strcpy(draft->title, "Header title \x80!");
                    strcpy(draft->subtitle, "Header subtitle \x80!");
                    if (images) {
                        strcpy(draft->typing, "Header typing \x80!");
                    }
                    /* a result's row (no peer of its own) asks for the
                       picture of the peer it carries for that */
                    draft->chats[1].peer_id_hi = 0UL;
                    draft->chats[1].peer_id_lo = 0UL;
                    draft->chats[1].avatar_hi = 0UL;
                    draft->chats[1].avatar_lo = 0x5150UL;
                    draft->more_above = 1; /* ensure a transcript scrollbar */
                    memset(&rec, 0, sizeof(rec));
                    rec.want_avatar_lo = 0x5150UL;
                    rec.width = 1280;
                    rec.height = 720;
                    rec.font_h = fonts[f][0];
                    rec.line_h = tg_gui_font_line_height(draft, rec.font_h);
                    rec.ascent = tg_gui_font_cell_ascent(
                        draft, rec.font_h, fonts[f][1]);
                    rec.watch_text[0] = draft->chats[0].name;
                    rec.watch_text[1] = draft->chats[0].preview;
                    rec.watch_text[2] = draft->chats[1].name;
                    rec.watch_text[3] = draft->title;
                    rec.watch_text[4] = images ? draft->typing : draft->subtitle;
                    b.context = &rec;
                    b.font_height = tg_gui_rec_font_height;
                    b.font_ascent = tg_gui_rec_ascent;
                    b.avatar_image = images ? tg_gui_rec_avatar_image : 0;
                    tg_gui_paint(draft, &b);
                    if (rec.avatars != draft->chat_count + 1 ||
                        rec.avatar_images != (images == 1 ? rec.avatars : 0)) {
                        puts("gui self-test: avatar paths were not painted");
                        return 2;
                    }
                    if (rec.saw_avatar_lo != (images == 1)) {
                        puts("gui self-test: a result's row did not ask for "
                             "its peer's picture");
                        return 2;
                    }
                    if (rec.first_avatar.w != fonts[f][2] ||
                        rec.first_avatar.h != fonts[f][2] ||
                        rec.first_avatar.x != 8) {
                        puts("gui self-test: emoji setting resized sidebar avatars");
                        return 2;
                    }
                    if (rec.last_avatar.w != fonts[f][3] ||
                        rec.last_avatar.h != fonts[f][3] ||
                        rec.last_avatar.x != tg_gui_sidebar_w(1280) + 12) {
                        puts("gui self-test: emoji setting resized the header avatar");
                        return 2;
                    }
                    if (2 * rec.first_avatar.y + rec.first_avatar.h !=
                        2 * fonts[f][4] + fonts[f][5]) {
                        puts("gui self-test: sidebar avatar left the row centre");
                        return 2;
                    }
                    if (rec.last_avatar.y != (fonts[f][6] - fonts[f][3]) / 2) {
                        puts("gui self-test: header avatar left the header centre");
                        return 2;
                    }
                    if (rec.second_avatar.y - rec.first_avatar.y != fonts[f][5]) {
                        puts("gui self-test: emoji setting expanded chat rows");
                        return 2;
                    }
                    if (draft->sb_tr_max <= 0 || draft->sb_tr_ty != fonts[f][6]) {
                        puts("gui self-test: emoji setting expanded the chat header");
                        return 2;
                    }
                    for (w = 0; w < 5; ++w) {
                        if (rec.watch_hits[w] != 1) {
                            puts("gui self-test: navigation labels were not painted");
                            return 2;
                        }
                    }
                    if (enabled) {
                        int cell = tg_gui_emoji_inline_size(draft, rec.font_h);
                        int name_top = rec.watch_y[0] - rec.ascent;
                        int preview_top = rec.watch_y[1] - rec.ascent;
                        int title_top = rec.watch_y[3] - rec.ascent;
                        int subtitle_top = rec.watch_y[4] - rec.ascent;

                        /* The native draw_text places each encoded emoji at
                           baseline - cell ascent. Both 16px pictures must fit
                           inside the real row/header and clear each other. */
                        if (name_top < fonts[f][4] ||
                            name_top + cell > preview_top ||
                            preview_top + cell > fonts[f][4] + fonts[f][5] ||
                            title_top < 0 || title_top + cell > subtitle_top ||
                            subtitle_top + cell > draft->sb_tr_ty) {
                            puts("gui self-test: navigation emoji escaped compact rows");
                            return 2;
                        }
                    }
                    if (rec.first_text_y != fonts[f][7] ||
                        rec.watch_y[0] != fonts[f][8] ||
                        rec.watch_y[1] != fonts[f][8] + fonts[f][5] / 2 ||
                        rec.watch_y[2] != fonts[f][9] ||
                        rec.watch_y[3] != fonts[f][10] ||
                        rec.watch_y[4] != fonts[f][10] + fonts[f][5] / 2) {
                        puts("gui self-test: navigation text moved with emoji spacing");
                        return 2;
                    }
                    if (tg_gui_hit_test(draft, 1280, 720, rec.line_h, 12,
                                        fonts[f][4] - 1) != TG_GUI_HIT_SEARCH ||
                        tg_gui_hit_test(draft, 1280, 720, rec.line_h, 12,
                                        fonts[f][4]) != 0 ||
                        tg_gui_hit_test(draft, 1280, 720, rec.line_h, 12,
                                        fonts[f][4] + fonts[f][5] - 1) != 0 ||
                        tg_gui_hit_test(draft, 1280, 720, rec.line_h, 12,
                                        fonts[f][4] + fonts[f][5]) != 1) {
                        puts("gui self-test: chat clicks missed compact rows");
                        return 2;
                    }
                    if (tg_gui_search_click_caret(draft, &b, 12,
                                                  fonts[f][4] - 1) != 0 ||
                        tg_gui_search_click_caret(draft, &b, 12,
                                                  fonts[f][4]) != -1) {
                        puts("gui self-test: search click entered a chat row");
                        return 2;
                    }
                    if (tg_gui_chat_drop_target(draft, rec.line_h,
                            fonts[f][4] + fonts[f][5] / 2 - 1) != 0 ||
                        tg_gui_chat_drop_target(draft, rec.line_h,
                            fonts[f][4] + fonts[f][5] / 2) != 1) {
                        puts("gui self-test: chat reorder missed compact row gaps");
                        return 2;
                    }
                }
            }
        }
#if TG_GUI_MAX_CHATS > 21
        /* A scrolled list must use the same row pitch for its knob, hits and
           drops. Toggle the same state, as the live Settings menu does. (Needs
           more chats than the 21 rows on screen: a low-memory profile with a
           shorter list has nothing to scroll and skips this part.) */
        tg_gui_demo_state(draft);
        for (enabled = draft->chat_count; enabled < TG_GUI_MAX_CHATS; ++enabled) {
            draft->chats[enabled] = draft->chats[4];
        }
        draft->chat_count = TG_GUI_MAX_CHATS;
        draft->chat_scroll = 3;
        for (enabled = 0; enabled <= 1; ++enabled) {
            tg_gui_record rec;
            tg_gui_backend b = backend;

            memset(&rec, 0, sizeof(rec));
            tg_gui_set_emoji_enabled(draft, enabled);
            rec.width = 1280;
            rec.height = 720;
            rec.font_h = 8;
            rec.line_h = tg_gui_font_line_height(draft, 8);
            rec.ascent = tg_gui_font_cell_ascent(draft, 8, 6);
            b.context = &rec;
            b.font_height = tg_gui_rec_font_height;
            b.font_ascent = tg_gui_rec_ascent;
            tg_gui_paint(draft, &b);
            if (draft->sb_list_ty != 20 ||
                draft->sb_list_max != TG_GUI_MAX_CHATS - 21 ||
                rec.avatars != 22 || draft->chat_scroll != 3 ||
                tg_gui_hit_test(draft, 1280, 720, rec.line_h, 12, 52) != 4 ||
                tg_gui_chat_drop_target(draft, rec.line_h, 84) != 5) {
                puts("gui self-test: scrolled list lost compact navigation geometry");
                return 2;
            }
        }
#endif
    }

    /* The old first-line format remains readable. "auto" preserves dither and
       cache choices without turning the hardware default into a user choice. */
    {
        const char *pref = "tg-gui-photos-selftest.txt";
        FILE *file;
        int enabled;
        int explicit_choice;
        int dither;
        unsigned long cache_limit;

        (void)remove(pref);
        tg_gui_photo_preferences_load(pref, &enabled, &explicit_choice,
                                      &dither, &cache_limit);
        if (!enabled || explicit_choice ||
            dither != TG_GUI_PHOTO_DITHER_FULL ||
            cache_limit != TG_GUI_PHOTO_CACHE_DEFAULT_MB ||
            tg_gui_photo_preferences_save(
                pref, 1, 0, TG_GUI_PHOTO_DITHER_LIGHT, 200UL) != 0) {
            (void)remove(pref);
            puts("gui self-test: photo preference default/save mismatch");
            return 2;
        }
        tg_gui_photo_preferences_load(pref, &enabled, &explicit_choice,
                                      &dither, &cache_limit);
        if (!enabled || explicit_choice ||
            dither != TG_GUI_PHOTO_DITHER_LIGHT ||
            cache_limit != 200UL) {
            (void)remove(pref);
            puts("gui self-test: photo preference round-trip mismatch");
            return 2;
        }
        if (tg_gui_photo_preferences_save(
                pref, 0, 1, TG_GUI_PHOTO_DITHER_OFF, 10UL) != 0) {
            (void)remove(pref);
            puts("gui self-test: explicit photo preference save failed");
            return 2;
        }
        tg_gui_photo_preferences_load(pref, &enabled, &explicit_choice,
                                      &dither, &cache_limit);
        if (enabled || !explicit_choice ||
            dither != TG_GUI_PHOTO_DITHER_OFF || cache_limit != 10UL) {
            (void)remove(pref);
            puts("gui self-test: explicit photo preference mismatch");
            return 2;
        }
        /* 0.0.95: full_size=on is kept, also when the plain save writes
           another photo setting, and off turns it off */
        {
            int full = 0;

            if (tg_gui_photo_preferences_save_full(
                    pref, 0, 1, TG_GUI_PHOTO_DITHER_OFF, 10UL, 1) != 0) {
                (void)remove(pref);
                puts("gui self-test: full-size photo save failed");
                return 2;
            }
            tg_gui_photo_preferences_load_full(pref, &enabled,
                                               &explicit_choice, &dither,
                                               &cache_limit, &full);
            if (!full || enabled || dither != TG_GUI_PHOTO_DITHER_OFF) {
                (void)remove(pref);
                puts("gui self-test: full-size photo round-trip mismatch");
                return 2;
            }
            full = 0;
            if (tg_gui_photo_preferences_save(
                    pref, 1, 1, TG_GUI_PHOTO_DITHER_FULL, 50UL) != 0) {
                (void)remove(pref);
                puts("gui self-test: photo save beside full-size failed");
                return 2;
            }
            tg_gui_photo_preferences_load_full(pref, &enabled,
                                               &explicit_choice, &dither,
                                               &cache_limit, &full);
            if (!full || !enabled || dither != TG_GUI_PHOTO_DITHER_FULL ||
                cache_limit != 50UL) {
                (void)remove(pref);
                puts("gui self-test: another photo save lost full-size");
                return 2;
            }
            if (tg_gui_photo_preferences_save_full(
                    pref, 1, 1, TG_GUI_PHOTO_DITHER_FULL, 50UL, 0) != 0) {
                (void)remove(pref);
                puts("gui self-test: full-size photo off save failed");
                return 2;
            }
            tg_gui_photo_preferences_load_full(pref, 0, 0, 0, 0, &full);
            if (full) {
                (void)remove(pref);
                puts("gui self-test: full-size photo stayed on");
                return 2;
            }
        }
        file = tg_file_fopen_replace(pref, "wb");
        if (file == 0) {
            (void)remove(pref);
            puts("gui self-test: old photo preference fixture failed");
            return 2;
        }
        enabled = fputs("On\n", file) != EOF;
        if (fclose(file) != 0) {
            enabled = 0;
        }
        if (!enabled) {
            (void)remove(pref);
            puts("gui self-test: old photo preference fixture failed");
            return 2;
        }
        tg_gui_photo_preferences_load(pref, &enabled, &explicit_choice,
                                      &dither, &cache_limit);
        if (!enabled || !explicit_choice ||
            dither != TG_GUI_PHOTO_DITHER_FULL ||
            cache_limit != TG_GUI_PHOTO_CACHE_DEFAULT_MB) {
            (void)remove(pref);
            puts("gui self-test: old photo preference compatibility failed");
            return 2;
        }
        (void)remove(pref);
    }

    /* Hardware default matrix. Explicit OFF and ON win everywhere; without a
       choice, classic Amiga hardware needs both a 040-class CPU and RTG. */
    {
        int explicit_choice;
        int value;
        int classic_amiga;
        int cpu_040;
        int has_rtg;

        for (explicit_choice = 0; explicit_choice <= 1; ++explicit_choice) {
            for (value = 0; value <= 1; ++value) {
                for (classic_amiga = 0; classic_amiga <= 1; ++classic_amiga) {
                    for (cpu_040 = 0; cpu_040 <= 1; ++cpu_040) {
                        for (has_rtg = 0; has_rtg <= 1; ++has_rtg) {
                            int expected;
                            int actual;

                            expected = explicit_choice
                                           ? value
                                           : !(classic_amiga &&
                                               (!cpu_040 || !has_rtg));
                            actual = tg_gui_graphics_resolve(
                                explicit_choice, value, classic_amiga, cpu_040,
                                has_rtg);
                            if (actual != expected) {
                                puts("gui self-test: inline default matrix mismatch");
                                return 2;
                            }
                        }
                    }
                }
            }
        }
    }

    /* Both features use the actual screen/CPU default, independently of each
       other's saved choice. OCS/ECS/AGA all report a non-RTG screen here. */
    {
        static const int cases[][9] = {
            /* Classic, 040+/PPC, RTG, photo/emoji explicit+value, results */
            {1, 0, 0, 0, 1, 0, 1, 0, 0},
            {1, 1, 0, 0, 1, 0, 1, 0, 0},
            {1, 0, 1, 0, 1, 0, 1, 0, 0},
            {1, 1, 1, 0, 0, 0, 0, 1, 1},
            {0, 0, 0, 0, 0, 0, 0, 1, 1},
            {1, 0, 0, 1, 1, 0, 1, 1, 0},
            {1, 0, 0, 0, 1, 1, 1, 0, 1},
            {1, 1, 1, 1, 0, 0, 0, 0, 1},
            {1, 1, 1, 0, 0, 1, 0, 1, 0},
            {0, 1, 1, 1, 0, 1, 0, 0, 0}
        };
        tg_gui_state *prefs = tg_gui_test_scratch_state();
        unsigned long i;

        for (i = 0UL; i < sizeof(cases) / sizeof(cases[0]); ++i) {
            const int *c = cases[i];

            memset(prefs, 0, sizeof(*prefs));
            prefs->inline_photos_explicit = c[3];
            prefs->inline_photos = c[4];
            prefs->emoji_explicit = c[5];
            prefs->emoji_enabled = c[6];
            tg_gui_graphics_preferences_resolve(prefs, c[0], c[1], c[2]);
            if (prefs->inline_photos != c[7] || prefs->emoji_enabled != c[8] ||
                prefs->inline_photos_explicit != c[3] || prefs->emoji_explicit != c[5] ||
                !prefs->inline_photos_default_resolved || !prefs->emoji_default_resolved) {
                printf("gui self-test: photo/emoji hardware case %lu failed\n", i);
                return 2;
            }
            /* Avatars, with no saved choice here, take the machine's own
               default whatever photos and emoji were set to. */
            if (prefs->avatars_enabled !=
                    tg_gui_graphics_resolve(0, 0, c[0], c[1], c[2]) ||
                prefs->avatars_explicit || !prefs->avatars_default_resolved) {
                printf("gui self-test: avatar hardware case %lu failed\n", i);
                return 2;
            }
            /* Sticker pictures follow the processor alone: off on a
               classic Amiga below the 68040, on everywhere else, with or
               without a graphics card. */
            if (prefs->stickers != !(c[0] && !c[1]) ||
                prefs->stickers_explicit ||
                !prefs->stickers_default_resolved ||
                prefs->stickers_auto != (prefs->stickers ? 2 : 1)) {
                printf("gui self-test: sticker hardware case %lu failed\n",
                       i);
                return 2;
            }
            tg_gui_graphics_preferences_resolve(prefs, 0, 1, 1);
            if (prefs->inline_photos != c[7] || prefs->emoji_enabled != c[8] ||
                prefs->stickers != !(c[0] && !c[1])) {
                puts("gui self-test: graphics choice changed during window reopen");
                return 2;
            }
            /* a saved choice wins over the machine's, either way */
            memset(prefs, 0, sizeof(*prefs));
            prefs->stickers_explicit = 1;
            prefs->stickers = (c[0] && !c[1]) ? 1 : 0;
            tg_gui_graphics_preferences_resolve(prefs, c[0], c[1], c[2]);
            if (prefs->stickers != ((c[0] && !c[1]) ? 1 : 0) ||
                !prefs->stickers_explicit) {
                printf("gui self-test: saved sticker choice %lu lost\n", i);
                return 2;
            }
        }
    }

    /* A menu choice equal to the sampled machine default is saved as "auto",
       so a drawer copied to another kind of machine follows that machine; a
       choice against the default stays explicit. Both files round-trip it. */
    {
        static const int cases[][4] = {
            /* Classic, 040+/PPC, RTG, what the machine picks on its own */
            {1, 0, 0, 0},
            {1, 1, 0, 0},
            {1, 1, 1, 1},
            {0, 0, 0, 1}
        };
        tg_gui_state *prefs = tg_gui_test_scratch_state();
        const char *emoji_path = "tg-gui-emoji-auto-self-test.tmp";
        const char *photo_path = "tg-gui-photo-auto-self-test.tmp";
        const char *avatar_path = "tg-gui-avatar-auto-self-test.tmp";
        unsigned long i;
        int value;

        for (i = 0UL; i < sizeof(cases) / sizeof(cases[0]); ++i) {
            const int *c = cases[i];

            for (value = 0; value <= 1; ++value) {
                int want_explicit = value != c[3];
                int enabled;
                int explicit_choice;

                memset(prefs, 0, sizeof(*prefs));
                /* before the machine is sampled a choice is explicit */
                tg_gui_set_stickers(prefs, value);
                if (prefs->stickers != value || !prefs->stickers_explicit) {
                    puts("gui self-test: early sticker choice not explicit");
                    return 2;
                }
                memset(prefs, 0, sizeof(*prefs));
                tg_gui_graphics_preferences_resolve(prefs, c[0], c[1], c[2]);
                /* the stickers' own default: the processor alone */
                tg_gui_set_stickers(prefs, value);
                if (prefs->stickers != value ||
                    prefs->stickers_explicit !=
                        (value != !(c[0] && !c[1])) ||
                    !prefs->stickers_default_resolved) {
                    printf("gui self-test: sticker auto choice %lu/%d "
                           "failed\n", i, value);
                    return 2;
                }
                tg_gui_set_inline_photos(prefs, value);
                tg_gui_set_emoji_enabled(prefs, value);
                tg_gui_set_avatars_enabled(prefs, value);
                if (prefs->inline_photos != value ||
                    prefs->emoji_enabled != value ||
                    prefs->avatars_enabled != value ||
                    prefs->inline_photos_explicit != want_explicit ||
                    prefs->emoji_explicit != want_explicit ||
                    prefs->avatars_explicit != want_explicit) {
                    printf("gui self-test: auto choice case %lu/%d failed\n",
                           i, value);
                    return 2;
                }
                if (tg_gui_emoji_preferences_save_choice(
                        emoji_path, prefs->emoji_enabled,
                        prefs->emoji_explicit) != 0 ||
                    tg_gui_photo_preferences_save_full(
                        photo_path, prefs->inline_photos,
                        prefs->inline_photos_explicit,
                        TG_GUI_PHOTO_DITHER_FULL, 50UL, 0) != 0 ||
                    tg_gui_avatar_preferences_save_choice(
                        avatar_path, prefs->avatars_enabled,
                        prefs->avatars_explicit) != 0) {
                    (void)remove(emoji_path);
                    (void)remove(photo_path);
                    (void)remove(avatar_path);
                    puts("gui self-test: auto choice save failed");
                    return 2;
                }
                tg_gui_avatar_preferences_load(avatar_path, &enabled,
                                               &explicit_choice);
                if (explicit_choice != want_explicit ||
                    (want_explicit && enabled != value)) {
                    (void)remove(emoji_path);
                    (void)remove(photo_path);
                    (void)remove(avatar_path);
                    puts("gui self-test: avatar auto choice round-trip failed");
                    return 2;
                }
                tg_gui_emoji_preferences_load(emoji_path, &enabled,
                                              &explicit_choice);
                if (explicit_choice != want_explicit ||
                    (want_explicit && enabled != value)) {
                    (void)remove(emoji_path);
                    (void)remove(photo_path);
                    puts("gui self-test: emoji auto choice round-trip failed");
                    return 2;
                }
                tg_gui_photo_preferences_load(photo_path, &enabled,
                                              &explicit_choice, 0, 0);
                if (explicit_choice != want_explicit ||
                    (want_explicit && enabled != value)) {
                    (void)remove(emoji_path);
                    (void)remove(photo_path);
                    puts("gui self-test: photo auto choice round-trip failed");
                    return 2;
                }
            }
        }
        (void)remove(emoji_path);
        (void)remove(photo_path);
        (void)remove(avatar_path);
        /* Before a window sampled the machine, every choice stays explicit. */
        memset(prefs, 0, sizeof(*prefs));
        tg_gui_set_inline_photos(prefs, 1);
        tg_gui_set_emoji_enabled(prefs, 0);
        tg_gui_set_avatars_enabled(prefs, 0);
        if (!prefs->inline_photos_explicit || !prefs->emoji_explicit ||
            !prefs->avatars_explicit) {
            puts("gui self-test: unsampled choice was not kept explicit");
            return 2;
        }
    }

    /* New-message notifications: the count per chat and in total, the
       title and AppIcon texts, and the setting file's round trip. */
    {
        tg_gui_state *ns = tg_gui_test_scratch_state();
        const char *path = "tg-gui-notify-self-test.tmp";
        char text[96];
        int mode;
        int beep;
        int i;

        memset(ns, 0, sizeof(*ns));
        ns->notify_mode = TG_GUI_NOTIFY_TITLE;
        tg_gui_notify_title(ns, text, sizeof(text));
        if (strcmp(text, TG_APP_TITLE) != 0) {
            puts("gui self-test: notify title without news is not plain");
            return 2;
        }
        tg_gui_notify_count(ns, 0UL, 0x10UL);
        tg_gui_notify_count(ns, 0UL, 0x10UL);
        tg_gui_notify_count(ns, 0UL, 0x20UL);
        if (tg_gui_notify_total(ns) != 3 ||
            tg_gui_notify_count_for(ns, 0UL, 0x10UL) != 2) {
            puts("gui self-test: notify count per chat wrong");
            return 2;
        }
        tg_gui_notify_title(ns, text, sizeof(text));
        /* the English words: checked without a catalog (TG_CATALOG) */
        if (tg_locale_language()[0] == '\0' &&
            strcmp(text, TG_APP_TITLE " (3 new)") != 0) {
            printf("gui self-test: notify title \"%s\"\n", text);
            return 2;
        }
        tg_gui_notify_icon_label(ns, text, sizeof(text));
        if (strcmp(text, TG_APP_NAME " (3)") != 0) {
            printf("gui self-test: notify icon label \"%s\"\n", text);
            return 2;
        }
        ns->notify_mode = TG_GUI_NOTIFY_OFF;
        tg_gui_notify_title(ns, text, sizeof(text));
        if (strcmp(text, TG_APP_TITLE) != 0) {
            puts("gui self-test: notify off still counts in the title");
            return 2;
        }
        ns->notify_mode = TG_GUI_NOTIFY_TITLE;
        /* A chat read on another device: its news count no more than what
           is left unread there, and go when nothing is left; the other
           chats keep theirs. */
        tg_gui_notify_count(ns, 0UL, 0x10UL);
        tg_gui_notify_count(ns, 0UL, 0x30UL);
        if (tg_gui_notify_cap(ns, 0UL, 0x10UL, 5) != 0 ||
            tg_gui_notify_cap(ns, 0UL, 0x10UL, 2) != 1 ||
            tg_gui_notify_count_for(ns, 0UL, 0x10UL) != 2 ||
            tg_gui_notify_cap(ns, 0UL, 0x30UL, 0) != 1 ||
            tg_gui_notify_count_for(ns, 0UL, 0x30UL) != 0 ||
            tg_gui_notify_cap(ns, 0UL, 0x99UL, 0) != 0 ||
            tg_gui_notify_cap(0, 0UL, 0x10UL, 0) != 0 ||
            tg_gui_notify_total(ns) != 3 ||
            tg_gui_notify_count_for(ns, 0UL, 0x20UL) != 1) {
            puts("gui self-test: a chat read elsewhere kept its news");
            return 2;
        }
        tg_gui_notify_seen(ns, 0UL, 0x10UL);
        if (tg_gui_notify_total(ns) != 1 ||
            tg_gui_notify_count_for(ns, 0UL, 0x10UL) != 0) {
            puts("gui self-test: opening a chat did not clear its news");
            return 2;
        }
        /* A full table spills into the overflow, which any open clears. */
        for (i = 0; i < TG_GUI_NOTIFY_PEERS + 2; ++i) {
            tg_gui_notify_count(ns, 1UL, (unsigned long)i);
        }
        if (tg_gui_notify_total(ns) != TG_GUI_NOTIFY_PEERS + 3) {
            puts("gui self-test: notify table overflow lost a count");
            return 2;
        }
        tg_gui_notify_seen(ns, 0UL, 0x20UL);
        if (tg_gui_notify_total(ns) != TG_GUI_NOTIFY_PEERS - 1) {
            puts("gui self-test: notify overflow not cleared by an open");
            return 2;
        }
        if (tg_gui_notify_preferences_save(path, TG_GUI_NOTIFY_POPUP_TEXT,
                                           1, 1, "", 0UL) != 0) {
            puts("gui self-test: notify setting save failed");
            return 2;
        }
        tg_gui_notify_preferences_load(path, &mode, &beep, &i, 0, 0UL, 0);
        if (mode != TG_GUI_NOTIFY_POPUP_TEXT || beep != 1 || i != 1) {
            (void)remove(path);
            puts("gui self-test: notify setting round trip failed");
            return 2;
        }
        if (tg_gui_notify_preferences_save(path, TG_GUI_NOTIFY_OFF, 0, 1, "", 0UL) !=
            0) {
            (void)remove(path);
            puts("gui self-test: notify setting save failed");
            return 2;
        }
        tg_gui_notify_preferences_load(path, &mode, &beep, &i, 0, 0UL, 0);
        if (mode != TG_GUI_NOTIFY_OFF || beep != 0 || i != 1) {
            (void)remove(path);
            puts("gui self-test: notify off round trip failed");
            return 2;
        }
        /* A beep toggled while the mode follows the machine keeps "auto". */
        if (tg_gui_notify_preferences_save(path, TG_GUI_NOTIFY_POPUP_TEXT, 1,
                                           0, "", 0UL) != 0) {
            (void)remove(path);
            puts("gui self-test: notify setting save failed");
            return 2;
        }
        tg_gui_notify_preferences_load(path, &mode, &beep, &i, 0, 0UL, 0);
        (void)remove(path);
        if (beep != 1 || i != 0) {
            puts("gui self-test: notify auto mode did not stay auto");
            return 2;
        }
        tg_gui_notify_preferences_load(path, &mode, &beep, &i, 0, 0UL, 0);
        if (mode != TG_GUI_NOTIFY_TITLE || beep != 0 || i != 0) {
            puts("gui self-test: notify defaults wrong");
            return 2;
        }
        /* The machine picks the mode the user has not: the pop-up with the
           text on a fast one, the count in the title on a slow classic,
           and the user's own pick stays on either. */
        memset(ns, 0, sizeof(*ns));
        ns->notify_mode = TG_GUI_NOTIFY_TITLE;
        tg_gui_graphics_preferences_resolve(ns, 0, 1, 1);
        if (ns->notify_mode != TG_GUI_NOTIFY_POPUP_TEXT) {
            puts("gui self-test: notify default on a fast machine wrong");
            return 2;
        }
        memset(ns, 0, sizeof(*ns));
        ns->notify_mode = TG_GUI_NOTIFY_TITLE;
        tg_gui_graphics_preferences_resolve(ns, 1, 0, 0);
        if (ns->notify_mode != TG_GUI_NOTIFY_TITLE) {
            puts("gui self-test: notify default on a slow classic wrong");
            return 2;
        }
        memset(ns, 0, sizeof(*ns));
        ns->notify_mode = TG_GUI_NOTIFY_OFF;
        ns->notify_explicit = 1;
        tg_gui_graphics_preferences_resolve(ns, 0, 1, 1);
        if (ns->notify_mode != TG_GUI_NOTIFY_OFF) {
            puts("gui self-test: notify default overrode the user's pick");
            return 2;
        }
        memset(ns, 0, sizeof(*ns));
        /* The pop-up's font follows the screen: a quarter above its font
           on a low screen, the height's share on a tall one, within twice
           the screen font. */
        if (tg_gui_popup_font_size(8U, 256U) != 10U ||
            tg_gui_popup_font_size(16U, 1080U) != 20U ||
            tg_gui_popup_font_size(13U, 1080U) != 20U ||
            tg_gui_popup_font_size(13U, 720U) != 17U ||
            tg_gui_popup_font_size(16U, 1440U) != 27U ||
            tg_gui_popup_font_size(8U, 1080U) != 16U) {
            puts("gui self-test: pop-up font size does not follow the screen");
            return 2;
        }
        /* The chime: silent at both ends, loud in the middle, in range. */
        {
            static signed char wave[TG_GUI_CHIME_LENGTH];
            unsigned long k;
            int peak = 0;

            tg_gui_chime_render(wave);
            for (k = 0UL; k < TG_GUI_CHIME_LENGTH; ++k) {
                int v = wave[k] < 0 ? -wave[k] : wave[k];

                if (v > peak) {
                    peak = v;
                }
            }
            if (wave[0] != 0 || wave[TG_GUI_CHIME_NOTE] != 0 ||
                wave[TG_GUI_CHIME_LENGTH - 1UL] > 1 ||
                wave[TG_GUI_CHIME_LENGTH - 1UL] < -1 || peak < 80 ||
                peak > 101) {
                printf("gui self-test: chime wave wrong (peak %d)\n", peak);
                return 2;
            }
        }

        /* The pop-up's lines: the chat and the count, or the text. */
        {
            char head[TG_GUI_NAME_MAX + 16];
            char body[TG_GUI_NOTIFY_TEXT_MAX];
            unsigned long hi;
            unsigned long lo;

            memset(ns, 0, sizeof(*ns));
            ns->notify_mode = TG_GUI_NOTIFY_POPUP;
            if (tg_gui_notify_pick(ns, &hi, &lo) != 0) {
                puts("gui self-test: notify pick without news");
                return 2;
            }
            tg_gui_notify_count(ns, 0UL, 0x30UL);
            tg_gui_notify_count(ns, 0UL, 0x40UL);
            tg_gui_notify_count(ns, 0UL, 0x40UL);
            ns->notify_last_peer_lo = 0x40UL;
            strcpy(ns->notify_last_name, "Mario Rossi");
            strcpy(ns->notify_last_text, "ciao, ci sei?");
            tg_gui_notify_popup_text(ns, head, sizeof(head), body,
                                     sizeof(body));
            if (strcmp(head, "Mario Rossi") != 0 ||
                (tg_locale_language()[0] == '\0' &&
                 strcmp(body, "2 new messages, 3 in all") != 0)) {
                printf("gui self-test: notify pop-up \"%s\" \"%s\"\n", head,
                       body);
                return 2;
            }
            ns->notify_mode = TG_GUI_NOTIFY_POPUP_TEXT;
            tg_gui_notify_popup_text(ns, head, sizeof(head), body,
                                     sizeof(body));
            if (strcmp(head, "Mario Rossi (2)") != 0 ||
                strcmp(body, "ciao, ci sei?") != 0) {
                printf("gui self-test: notify text pop-up \"%s\" \"%s\"\n",
                       head, body);
                return 2;
            }
            /* A name or a text with an emoji pair: the pop-up draws with
               plain Text(), so the pair arrives as its text emoticon (the
               Pi400 showed the prefix byte as a box after a group name). */
            {
                int gi = tg_gui_emoji_index_of(0x1f601UL);
                char pair[3];
                char want[TG_GUI_NAME_MAX + 16];
                const char *face;

                if (gi < 0 || !tg_gui_emoji_encode((unsigned long)gi, pair)) {
                    puts("gui self-test: notify emoji not in the sheet");
                    return 2;
                }
                pair[2] = '\0';
                face = tg_gui_session_emoji_text((unsigned long)gi);
                sprintf(ns->notify_last_name, "Amici dell'Amiga%.2s", pair);
                sprintf(ns->notify_last_text, "ciao %.2s", pair);
                tg_gui_notify_popup_text(ns, head, sizeof(head), body,
                                         sizeof(body));
                sprintf(want, "Amici dell'Amiga%.8s (2)", face);
                if (strcmp(head, want) != 0 ||
                    strncmp(body, "ciao ", 5) != 0 ||
                    strcmp(body + 5, face) != 0) {
                    printf("gui self-test: notify pop-up emoji \"%s\" "
                           "\"%s\"\n", head, body);
                    return 2;
                }
                /* No half emoticon where the room ends. */
                sprintf(body, "ab%.2s", pair);
                tg_gui_emoji_expand_pairs(want, 2UL + strlen(face), body);
                if (strcmp(want, "ab") != 0) {
                    printf("gui self-test: emoji expand cut \"%s\"\n", want);
                    return 2;
                }
                tg_gui_emoji_expand_pairs(want, 3UL + strlen(face), body);
                if (strncmp(want, "ab", 2) != 0 ||
                    strcmp(want + 2, face) != 0) {
                    printf("gui self-test: emoji expand fit \"%s\"\n", want);
                    return 2;
                }
                /* A requester's text: the emoticon for the pair, a '%'
                   doubled, a style mark dropped, and only the lines that
                   fit, with "..." for the rest. */
                {
                    char req[64];

                    sprintf(body, "50%% %.2s\034ok\nb\nc\nd", pair);
                    tg_gui_requester_text(req, sizeof(req), body, 9);
                    sprintf(want, "50%%%% %.8sok\nb\nc\nd", face);
                    if (strcmp(req, want) != 0) {
                        printf("gui self-test: requester text \"%s\"\n", req);
                        return 2;
                    }
                    tg_gui_requester_text(req, sizeof(req), body, 2);
                    sprintf(want, "50%%%% %.8sok\nb\n...", face);
                    if (strcmp(req, want) != 0) {
                        printf("gui self-test: requester lines \"%s\"\n",
                               req);
                        return 2;
                    }
                    /* a short buffer: whole pieces only, "..." has room */
                    tg_gui_requester_text(req, 9UL, "ab%cd\ne\nf", 2);
                    if (strcmp(req, "ab%%") != 0) {
                        printf("gui self-test: requester cut \"%s\"\n", req);
                        return 2;
                    }
                    tg_gui_requester_text(req, 12UL, "ab\ne\nf", 2);
                    if (strcmp(req, "ab\ne\n...") != 0) {
                        printf("gui self-test: requester end \"%s\"\n", req);
                        return 2;
                    }
                }
                strcpy(ns->notify_last_name, "Mario Rossi");
                strcpy(ns->notify_last_text, "ciao, ci sei?");
            }
            if (tg_gui_notify_pick(ns, &hi, &lo) != 1 || lo != 0x40UL) {
                puts("gui self-test: notify pick missed the last chat");
                return 2;
            }
            tg_gui_notify_seen(ns, 0UL, 0x40UL);
            if (tg_gui_notify_pick(ns, &hi, &lo) != 1 || lo != 0x30UL) {
                puts("gui self-test: notify pick missed the other chat");
                return 2;
            }
            ns->notify_last_text[0] = '\0';
            ns->notify_last_peer_lo = 0x30UL;
            tg_gui_notify_popup_text(ns, head, sizeof(head), body,
                                     sizeof(body));
            if (strcmp(body, TG_STR(MSG_G_1_NEW_MESSAGE)) != 0) {
                printf("gui self-test: notify empty text \"%s\"\n", body);
                return 2;
            }
        }
    }

    /* Notification buffers also feed native OS calls. Check every small
       capacity with full-length inputs and a count beyond the display cap. */
    {
        tg_gui_state *ns = tg_gui_test_scratch_state();
        char head[130];
        char body[130];
        char want[128];
        unsigned long size;
        int kind;

        memset(ns, 0, sizeof(*ns));
        ns->notify_mode = TG_GUI_NOTIFY_POPUP_TEXT;
        tg_gui_notify_count(ns, 0UL, 1UL);
        ns->notify_peers[0].count = 1000;
        ns->notify_last_peer_lo = 1UL;
        memset(ns->notify_last_name, 'A', sizeof(ns->notify_last_name) - 1U);
        memset(ns->notify_last_text, 'B', sizeof(ns->notify_last_text) - 1U);
        for (kind = 0; kind < 3; ++kind) {
            for (size = 0UL; size <= 128UL; ++size) {
                memset(head, 'Z', sizeof(head));
                memset(body, 'Z', sizeof(body));
                if (kind == 0) {
                    tg_gui_notify_title(ns, head + 1, size);
                } else if (kind == 1) {
                    tg_gui_notify_icon_label(ns, head + 1, size);
                } else {
                    tg_gui_notify_popup_text(ns, head + 1, size,
                                             body + 1, size);
                }
                if (head[0] != 'Z' || head[size + 1UL] != 'Z' ||
                    body[0] != 'Z' || body[size + 1UL] != 'Z' ||
                    (size > 0UL && memchr(head + 1, '\0', size) == 0) ||
                    (kind == 2 && size > 0UL &&
                     memchr(body + 1, '\0', size) == 0)) {
                    printf("gui self-test: notify buffer bounds kind=%d "
                           "size=%lu\n", kind, size);
                    return 2;
                }
            }
            if (kind == 0) {
                sprintf(want, "%.80s (999%.8s)", TG_APP_TITLE,
                        TG_STR(MSG_G_TITLE_NEW));
            } else if (kind == 1) {
                strcpy(want, TG_APP_NAME " (999)");
            } else {
                sprintf(want, "%.47s (999)", ns->notify_last_name);
            }
            if (strcmp(head + 1, want) != 0 ||
                (kind == 2 && strcmp(body + 1, ns->notify_last_text) != 0)) {
                puts("gui self-test: notify long text or capped count wrong");
                return 2;
            }
        }
    }

    /* Missing settings stay automatic; explicit emoji OFF/ON survives a new
       run. A failed save must report failure instead of claiming persistence. */
    {
        const char *path = "tg-gui-emoji-self-test.tmp";
        int enabled;
        int explicit_choice;
        int choice;

        (void)remove(path);
        tg_gui_emoji_preferences_load(path, &enabled, &explicit_choice);
        if (!enabled || explicit_choice) {
            puts("gui self-test: missing emoji preference is not automatic");
            return 2;
        }
        for (choice = 0; choice <= 1; ++choice) {
            if (tg_gui_emoji_preferences_save(path, choice) != 0) {
                (void)remove(path);
                puts("gui self-test: emoji preference save failed");
                return 2;
            }
            tg_gui_emoji_preferences_load(path, &enabled, &explicit_choice);
            if (enabled != choice || !explicit_choice) {
                (void)remove(path);
                puts("gui self-test: emoji preference round-trip failed");
                return 2;
            }
        }
        if (tg_gui_emoji_preferences_save(0, 0) == 0 ||
            tg_gui_emoji_preferences_save("tg-gui-emoji-self-test.tmp/child", 0) == 0) {
            (void)remove(path);
            puts("gui self-test: emoji preference hid save failure");
            return 2;
        }
        tg_gui_emoji_preferences_load(path, &enabled, &explicit_choice);
        (void)remove(path);
        if (!enabled || !explicit_choice) {
            puts("gui self-test: failed emoji save changed prior choice");
            return 2;
        }
    }

    /* Disk-cache policy is portable: protected visible photos survive even
       when older, and the oldest unprotected entries are selected first. */
    {
        tg_gui_photo_cache_item items[4];
        unsigned long remove_count;
        unsigned long long remain;

        memset(items, 0, sizeof(items));
        items[0].bytes = 6UL;
        items[0].days = 1UL;
        items[0].protected_entry = 1;
        items[1].bytes = 7UL;
        items[1].days = 2UL;
        items[2].bytes = 8UL;
        items[2].days = 3UL;
        items[3].bytes = 9UL;
        items[3].days = 4UL;
        remain = tg_gui_photo_cache_prune_plan(
            items, 4, 17UL, 0UL, &remove_count);
        if (remain != 15ULL || remove_count != 2UL || items[0].remove ||
            !items[1].remove || !items[2].remove || items[3].remove) {
            puts("gui self-test: photo cache prune policy mismatch");
            return 2;
        }

        memset(items, 0, sizeof(items));
        items[0].bytes = 3000000000UL;
        items[0].days = 1UL;
        items[1].bytes = 3000000000UL;
        items[1].days = 2UL;
        remain = tg_gui_photo_cache_prune_plan(
            items, 2, 4000000000ULL, 0UL, &remove_count);
        if (remain != 3000000000ULL || remove_count != 1UL ||
            !items[0].remove || items[1].remove) {
            puts("gui self-test: large photo cache total overflow");
            return 2;
        }

        memset(items, 0, sizeof(items));
        items[0].bytes = 6UL;
        items[0].days = 1UL;
        items[1].bytes = 7UL;
        items[1].days = 2UL;
        items[2].bytes = 8UL;
        items[2].days = 3UL;
        remain = tg_gui_photo_cache_prune_plan(
            items, 3, 5ULL, 1UL, &remove_count);
        if (remain != 15ULL || remove_count != 1UL ||
            !items[0].remove || items[1].remove || items[2].remove) {
            puts("gui self-test: photo cache prune tick was not bounded");
            return 2;
        }
    }

    /* Clear uses real files in an isolated host-side fixture and reports the
       bytes it actually removed, not an optimistic catalog count. */
    {
        const char *dir = "tg-gui-photo-cache-selftest";
        const char *paths[2];
        FILE *file;
        unsigned long removed_files;
        unsigned long removed_bytes;
        int i;

        paths[0] = "tg-gui-photo-cache-selftest/a.jpg";
        paths[1] = "tg-gui-photo-cache-selftest/b.pgc";
        (void)mkdir(dir, 0777);
        for (i = 0; i < 2; ++i) {
            int n;
            int size = i == 0 ? 11 : 23;

            file = tg_file_fopen_replace(paths[i], "wb");
            if (file == 0) {
                (void)remove(paths[0]);
                (void)remove(paths[1]);
                (void)remove(dir);
                puts("gui self-test: photo cache fixture open failed");
                return 2;
            }
            for (n = 0; n < size; ++n) {
                (void)fputc(n, file);
            }
            if (fclose(file) != 0) {
                (void)remove(paths[0]);
                (void)remove(paths[1]);
                (void)remove(dir);
                puts("gui self-test: photo cache fixture write failed");
                return 2;
            }
        }
        file = 0;
        if (tg_gui_photo_cache_clear_files(
                paths, 2, &removed_files, &removed_bytes) != 0 ||
            removed_files != 2UL || removed_bytes != 34UL ||
            (file = fopen(paths[0], "rb")) != 0) {
            if (file != 0) {
                fclose(file);
            }
            (void)remove(paths[0]);
            (void)remove(paths[1]);
            (void)remove(dir);
            puts("gui self-test: photo cache clear mismatch");
            return 2;
        }
        (void)remove(dir);
    }

    /* The "is typing" header line is a transient overlay (live-only, not in the
       demo); paint it once into a fresh recorder to keep that branch in bounds. */
    {
        tg_gui_record trec;

        tg_gui_copy(state.typing, sizeof(state.typing), "Mario is typing...");
        memset(&trec, 0, sizeof(trec));
        trec.width = 480;
        trec.height = 320;
        trec.min_x = trec.width;
        trec.min_y = trec.height;
        backend.context = &trec;
        tg_gui_paint(&state, &backend);
        state.typing[0] = '\0';
        if (trec.texts <= 0 || trec.min_x < 0 || trec.min_y < 0 ||
            trec.max_x > trec.width || trec.max_y > trec.height) {
            puts("gui self-test: typing header overlay out of bounds");
            return 2;
        }
    }

    /* The first-login 2FA screen must paint in bounds AND mask the password:
       the raw secret must never reach the backend's draw_text. */
    {
        tg_gui_state *ls = tg_gui_test_scratch_state();
        tg_gui_record lrec;

        memset(ls, 0, sizeof(*ls));
        ls->theme = TG_GUI_THEME_DARK;
        ls->mode = TG_GUI_MODE_LOGIN_2FA;
        ls->input_masked = 1;
        ls->cursor_on = 1;
        tg_gui_copy(ls->input, sizeof(ls->input), "zzqp7secret");
        tg_gui_copy(ls->status, sizeof(ls->status), "2FA password");

        memset(&lrec, 0, sizeof(lrec));
        lrec.width = 480;
        lrec.height = 320;
        lrec.min_x = lrec.width;
        lrec.min_y = lrec.height;
        lrec.forbidden = "zzqp7secret";
        backend.context = &lrec;
        tg_gui_paint(ls, &backend);
        if (lrec.texts <= 0 || lrec.min_x < 0 || lrec.min_y < 0 ||
            lrec.max_x > lrec.width || lrec.max_y > lrec.height) {
            puts("gui self-test: login screen out of bounds");
            return 2;
        }
        if (lrec.forbidden_hits != 0) {
            puts("gui self-test: 2FA password must be masked, not drawn");
            return 2;
        }
    }

    /* '@' mention token finder: the pure text rules the composer popup rides on. */
    {
        int st = -1;

        if (tg_gui_mention_token("@ma", 3, &st) != 2 || st != 0) {
            puts("gui self-test: mention token at line start failed");
            return 2;
        }
        if (tg_gui_mention_token("ciao @lu", 8, &st) != 2 || st != 5) {
            puts("gui self-test: mention token after space failed");
            return 2;
        }
        if (tg_gui_mention_token("ciao @", 6, &st) != 0 || st != 5) {
            puts("gui self-test: bare '@' must yield an empty prefix");
            return 2;
        }
        if (tg_gui_mention_token("mail@host", 9, &st) != -1) {
            puts("gui self-test: email-style '@' must not be a mention");
            return 2;
        }
        if (tg_gui_mention_token("@ma poi", 7, &st) != -1) {
            puts("gui self-test: space between '@' and caret must end the token");
            return 2;
        }
        if (tg_gui_mention_token("ciao", 4, &st) != -1 ||
            tg_gui_mention_token("", 0, &st) != -1) {
            puts("gui self-test: no-'@' input must yield no token");
            return 2;
        }
    }

    /* 0.0.94: a transfer's percentage repaints the status bar alone, so the
       photos above it are not replayed (they flashed on a Vampire at every
       new percent). The strip is the bar and nothing else: one fill over
       exactly its rect and the status text inside it. With a context menu
       open, which may cover the bar, the call declines and draws nothing, so
       the window falls back to the full paint. */
    {
        tg_gui_state *st = tg_gui_test_scratch_state();
        tg_gui_record srec;
        tg_gui_backend sb = backend;
        tg_gui_rect r;
        int sok;

        tg_gui_demo_state(st);
        tg_gui_copy(st->status, sizeof(st->status),
                    "Downloading 42% 118 KB/s (ESC cancels)");
        memset(&srec, 0, sizeof(srec));
        srec.width = 640;
        srec.height = 400;
        srec.min_x = srec.width;
        srec.min_y = srec.height;
        sb.context = &srec;
        memset(&r, 0, sizeof(r));
        sok = tg_gui_paint_status_bar(st, &sb, &r);
        if (!sok || r.x != 0 || r.w != 640 || r.h != 10 + 6 ||
            r.y + r.h != 400 || srec.fills != 1 || srec.texts != 1 ||
            srec.min_y < r.y || srec.max_y > r.y + r.h ||
            srec.first_text_y < r.y || srec.first_text_y > r.y + r.h) {
            puts("gui self-test: status bar repaint left its strip");
            return 2;
        }
        st->ctx_visible = 1;
        memset(&srec, 0, sizeof(srec));
        srec.width = 640;
        srec.height = 400;
        if (tg_gui_paint_status_bar(st, &sb, &r) != 0 || srec.fills != 0 ||
            srec.texts != 0) {
            puts("gui self-test: status bar repaint ignored an open menu");
            return 2;
        }
    }

    /* The context menu repaints alone when it opens or its hover moves: the
       call paints inside exactly the box the full paint frames as a popup,
       hover highlight included, and declines when no menu is open. */
    {
        tg_gui_state *st = tg_gui_test_scratch_state();
        tg_gui_record frec;
        tg_gui_record crec;
        tg_gui_backend cb = backend;
        tg_gui_rect r;
        int cok;
        int framed;
        int k;

        tg_gui_demo_state(st);
        cb.popup_area = tg_gui_rec_popup;
        memset(&frec, 0, sizeof(frec));
        frec.width = 640;
        frec.height = 400;
        frec.min_x = frec.width;
        frec.min_y = frec.height;
        cb.context = &frec;
        st->ctx_visible = 1;
        st->ctx_msg = 0;
        /* a message Telegram knows, as the window asks before it opens
           the menu: its menu has more than one line to hover over */
        st->messages[0].id = 77UL;
        st->ctx_x = 300;
        st->ctx_y = 120;
        st->ctx_hover = 1;
        st->ctx_w = tg_gui_context_menu_measure(st, &cb);
        tg_gui_paint(st, &cb);
        memset(&crec, 0, sizeof(crec));
        crec.width = 640;
        crec.height = 400;
        crec.min_x = crec.width;
        crec.min_y = crec.height;
        cb.context = &crec;
        memset(&r, 0, sizeof(r));
        cok = tg_gui_paint_context_menu_area(st, &cb, &r);
        framed = 0;
        for (k = 0; k < frec.popup_count && k < 3; ++k) {
            if (frec.popup_rects[k].x == r.x && frec.popup_rects[k].y == r.y &&
                frec.popup_rects[k].w == r.w && frec.popup_rects[k].h == r.h) {
                framed = 1;
            }
        }
        if (!cok || !framed || crec.fills < 3 || crec.texts < 1 ||
            crec.min_x < r.x || crec.min_y < r.y ||
            crec.max_x > r.x + r.w || crec.max_y > r.y + r.h) {
            puts("gui self-test: context menu repaint left its box");
            return 2;
        }
        st->ctx_visible = 0;
        memset(&crec, 0, sizeof(crec));
        crec.width = 640;
        crec.height = 400;
        cb.context = &crec;
        if (tg_gui_paint_context_menu_area(st, &cb, &r) != 0 ||
            crec.fills != 0 || crec.texts != 0) {
            puts("gui self-test: context menu repaint drew without a menu");
            return 2;
        }
    }

    /* The chat list repaints alone when only an avatar changed: every fill
       and text stays inside the sidebar rect, its avatars are all drawn, and
       the call declines with a context menu open. */
    {
        tg_gui_state *st = tg_gui_test_scratch_state();
        tg_gui_record lrec;
        tg_gui_backend lb = backend;
        tg_gui_rect r;
        int lok;

        tg_gui_demo_state(st);
        memset(&lrec, 0, sizeof(lrec));
        lrec.width = 640;
        lrec.height = 400;
        lrec.min_x = lrec.width;
        lrec.min_y = lrec.height;
        lb.context = &lrec;
        memset(&r, 0, sizeof(r));
        lok = tg_gui_paint_sidebar_area(st, &lb, &r);
        if (!lok || r.x != 0 || r.y != 0 || r.w != tg_gui_sidebar_w(640) ||
            r.h != 400 - (10 + 6) || lrec.fills < 1 ||
            lrec.avatars + lrec.avatar_images < st->chat_count ||
            lrec.min_x < r.x || lrec.min_y < r.y ||
            lrec.max_x > r.x + r.w || lrec.max_y > r.y + r.h) {
            puts("gui self-test: chat list repaint left its column");
            return 2;
        }
        st->ctx_visible = 1;
        memset(&lrec, 0, sizeof(lrec));
        lrec.width = 640;
        lrec.height = 400;
        lb.context = &lrec;
        if (tg_gui_paint_sidebar_area(st, &lb, &r) != 0 || lrec.fills != 0) {
            puts("gui self-test: chat list repaint ignored an open menu");
            return 2;
        }
    }

    /* The chat header repaints alone when only the typing line changed:
       everything stays inside the header band, the typing line is drawn
       (and the subtitle once it is gone), and the call declines with a
       context menu, the emoji picker or the mention list open. */
    {
        tg_gui_state *st = tg_gui_test_scratch_state();
        tg_gui_record hrec;
        tg_gui_backend hb = backend;
        tg_gui_rect r;
        int band;
        int pass;

        tg_gui_demo_state(st);
        for (pass = 0; pass < 2; ++pass) {
            strcpy(st->typing, pass == 0 ? "Lallo is typing..." : "");
            memset(&hrec, 0, sizeof(hrec));
            hrec.width = 640;
            hrec.height = 400;
            hrec.min_x = hrec.width;
            hrec.min_y = hrec.height;
            hrec.watch_text[0] = pass == 0 ? st->typing : st->subtitle;
            hrec.watch_text[1] = st->title;
            hb.context = &hrec;
            memset(&r, 0, sizeof(r));
            band = 3 * tg_gui_native_line_height(&hb) + 14;
            if (!tg_gui_paint_header_area(st, &hb, &r) ||
                r.x != tg_gui_sidebar_w(640) || r.y != 0 ||
                r.w != 640 - tg_gui_sidebar_w(640) || r.h != band ||
                hrec.watch_hits[0] != 1 || hrec.watch_hits[1] != 1 ||
                hrec.min_x < r.x || hrec.min_y < r.y ||
                hrec.max_x > r.x + r.w || hrec.max_y > r.y + r.h) {
                printf("gui self-test: header repaint left its band "
                       "(pass %d)\n", pass);
                return 2;
            }
        }
        for (pass = 0; pass < 3; ++pass) {
            st->ctx_visible = pass == 0;
            st->emoji_active = pass == 1;
            st->mention_active = pass == 2;
            memset(&hrec, 0, sizeof(hrec));
            hrec.width = 640;
            hrec.height = 400;
            hb.context = &hrec;
            if (tg_gui_paint_header_area(st, &hb, &r) != 0 ||
                hrec.fills != 0 || hrec.texts != 0) {
                puts("gui self-test: header repaint ignored an open popup");
                return 2;
            }
        }
        st->ctx_visible = 0;
        st->emoji_active = 0;
        st->mention_active = 0;
    }

    /* The nearest-colour search behind every avatar, photo and emoji pen
       moved into tg_avatar.c (compiled at -O2 on the 68k) and lost its
       multiplications: it must pick exactly what the old loop picked, the
       first of equal distances included, and say -1 for an empty pool. */
    {
        static unsigned char pal[48 * 3];
        unsigned long seed = 12345UL;
        unsigned char rgb[3];
        int i;
        int round;
        long d;

        for (i = 0; i < 48 * 3; ++i) {
            seed = (seed * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
            pal[i] = (unsigned char)((seed >> 16) & 0xFFUL);
        }
        pal[5 * 3 + 0] = pal[2 * 3 + 0]; /* a duplicate: first one wins */
        pal[5 * 3 + 1] = pal[2 * 3 + 1];
        pal[5 * 3 + 2] = pal[2 * 3 + 2];
        for (round = 0; round < 3000; ++round) {
            int want = -1;
            long want_d = 0x7fffffffL;
            int got;

            for (i = 0; i < 3; ++i) {
                seed = (seed * 1103515245UL + 12345UL) & 0xFFFFFFFFUL;
                rgb[i] = (unsigned char)((seed >> 16) & 0xFFUL);
            }
            if (round == 7) {
                rgb[0] = pal[2 * 3 + 0];
                rgb[1] = pal[2 * 3 + 1];
                rgb[2] = pal[2 * 3 + 2];
            }
            for (i = 0; i < 48; ++i) {
                long dr = (long)pal[i * 3 + 0] - (long)rgb[0];
                long dg = (long)pal[i * 3 + 1] - (long)rgb[1];
                long db = (long)pal[i * 3 + 2] - (long)rgb[2];
                long dd = dr * dr + dg * dg + db * db;

                if (dd < want_d) {
                    want_d = dd;
                    want = i;
                }
            }
            got = tg_avatar_nearest(pal, 48, rgb, &d);
            if (got != want || d != want_d) {
                printf("gui self-test: nearest colour %d/%ld, wanted %d/%ld\n",
                       got, d, want, want_d);
                return 2;
            }
        }
        if (tg_avatar_nearest(pal, 0, rgb, &d) != -1) {
            puts("gui self-test: nearest colour in an empty pool");
            return 2;
        }
    }
    /* While the sidebar shows filter results, the header keeps the avatar of
       the chat open below, not that of the highlighted result. */
    {
        tg_gui_state *draft = tg_gui_test_scratch_state();
        tg_gui_record rec;
        tg_gui_backend b = backend;

        tg_gui_demo_state(draft); /* "Sviluppo AmigaIta", colour 0, open */
        tg_gui_note_open_chat(draft);
        draft->in_filter = 1;
        tg_gui_set_chat(&draft->chats[0], "Search Telegram...", "", "", ">",
                        1, 0);
        tg_gui_set_chat(&draft->chats[1], "Anna", "", "", "A", 3, 0);
        draft->chat_count = 2;
        draft->selected_chat = 1; /* the arrow is on Anna */
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 400;
        b.context = &rec;
        b.avatar_image = 0;
        tg_gui_paint(draft, &b);
        if (rec.avatars == 0 || rec.last_avatar_color != 0) {
            puts("gui self-test: the header took a filter result's avatar");
            return 2;
        }
        draft->in_filter = 0; /* back on the chat list: the selection is open */
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 400;
        tg_gui_paint(draft, &b);
        if (rec.last_avatar_color != 3) {
            puts("gui self-test: the header lost the open chat's avatar");
            return 2;
        }
    }
    /* The arrow focus is a tint; where the tint shares the background's pen
       (a 4-colour screen) the row also gets a frame of four 1-pixel lines. */
    {
        tg_gui_state *draft = tg_gui_test_scratch_state();
        tg_gui_record rec;
        tg_gui_backend b = backend;
        int plain;

        tg_gui_demo_state(draft);
        draft->nav_chat = 2; /* the arrow on a row other than the open one */
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 400;
        b.context = &rec;
        tg_gui_paint(draft, &b);
        plain = rec.thin_dim_fills;
        draft->focus_tint_unseen = 1;
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 400;
        tg_gui_paint(draft, &b);
        if (rec.thin_dim_fills != plain + 4) {
            puts("gui self-test: the arrow focus has no frame where its tint "
                 "cannot show");
            return 2;
        }
    }
    /* A service line (the demo's "Marco e' entrato nel gruppo") stands
       centred in the transcript, on a pill of the bubble colour wider than
       the line; it used to start a quarter in, with nothing behind it. */
    {
        tg_gui_state *draft = tg_gui_test_scratch_state();
        tg_gui_record rec;
        tg_gui_backend b = backend;
        static const char line[] = "Marco e' entrato nel gruppo";
        tg_gui_rect pill;
        int text_w;
        int centre;

        tg_gui_demo_state(draft);
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 400;
        rec.watch_text[0] = line;
        b.context = &rec;
        tg_gui_paint(draft, &b);
        text_w = b.text_width(&b, line, (unsigned long)(sizeof(line) - 1U));
        centre = draft->tr_area_x + (draft->tr_area_w / 2);
        pill = rec.watch_surface[0];
        if (rec.watch_hits[0] != 1 ||
            rec.watch_x[0] + (text_w / 2) < centre - 1 ||
            rec.watch_x[0] + (text_w / 2) > centre + 1 ||
            pill.w <= text_w || pill.x + (pill.w / 2) < centre - 1 ||
            pill.x + (pill.w / 2) > centre + 1) {
            printf("gui self-test: the service line is not centred on its "
                   "pill (text at %d, pill %d+%d, centre %d)\n",
                   rec.watch_x[0], pill.x, pill.w, centre);
            return 2;
        }
    }
    /* After a failed login step the screen says what to do under the field
       (whose box ends at mid + lh + 12), and the key hints step down a line
       for it; without one they stay where they always were. */
    {
        tg_gui_state *draft = tg_gui_test_scratch_state();
        tg_gui_record rec;
        tg_gui_backend b = backend;
        const char *keys = TG_STR(MSG_G_LOGIN_KEYS);
        static const char hint[] = "Type it with the country code";
        int lh;
        int mid = 200;
        int plain_y;

        draft->mode = TG_GUI_MODE_LOGIN_CODE;
        draft->status_hint[0] = '\0';
        tg_gui_copy(draft->status, sizeof(draft->status),
                    "Wrong code - try again");
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 2 * mid;
        rec.watch_text[0] = keys;
        b.context = &rec;
        lh = b.line_height(&b);
        tg_gui_paint(draft, &b);
        plain_y = rec.watch_y[0];
        /* The number screen with nothing to correct says an account must
           exist, on the hint's line, and the keys step down for it. */
        draft->mode = TG_GUI_MODE_LOGIN_PHONE;
        tg_gui_copy(draft->status, sizeof(draft->status),
                    "Enter your phone number (+...)");
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 2 * mid;
        rec.watch_text[0] = keys;
        rec.watch_text[2] = TG_STR(MSG_G_ACCOUNT_NOTE);
        tg_gui_paint(draft, &b);
        if (plain_y != mid + (3 * lh) || rec.watch_hits[2] != 1 ||
            rec.watch_y[2] - (lh - 2) < mid + lh + 12 ||
            rec.watch_y[0] < rec.watch_y[2] + lh) {
            printf("gui self-test: account note at %d (%d hits), keys at %d "
                   "(plain %d)\n", rec.watch_y[2], rec.watch_hits[2],
                   rec.watch_y[0], plain_y);
            return 2;
        }
        /* A failure's hint takes that line instead. */
        tg_gui_copy(draft->status, sizeof(draft->status),
                    "That number is not valid");
        tg_gui_copy(draft->status_hint, sizeof(draft->status_hint), hint);
        memset(&rec, 0, sizeof(rec));
        rec.width = 640;
        rec.height = 2 * mid;
        rec.watch_text[0] = keys;
        rec.watch_text[1] = hint;
        rec.watch_text[2] = TG_STR(MSG_G_ACCOUNT_NOTE);
        tg_gui_paint(draft, &b);
        if (rec.watch_hits[1] != 1 || rec.watch_hits[2] != 0 ||
            rec.watch_y[1] - (lh - 2) < mid + lh + 12 ||
            rec.watch_y[0] < rec.watch_y[1] + lh) {
            printf("gui self-test: login hint at %d, keys at %d (plain %d)\n",
                   rec.watch_y[1], rec.watch_y[0], plain_y);
            return 2;
        }
        /* Whole in the smallest window, in an 8-pixel font like Topaz. */
        if ((int)strlen(TG_STR(MSG_G_ACCOUNT_NOTE)) * 8 > 480 - 4) {
            puts("gui self-test: the account note does not fit 480 pixels");
            return 2;
        }
        draft->status_hint[0] = '\0';
    }
    /* The QR code the login screen draws. */
    if (tg_qr_self_test() != 0) {
        return 2;
    }
    /* The QR login screen in the smallest window: the code as runs of dark
       fills, all inside, the title over it, the steps under it, the keys
       last; and no caret, which would draw a field over the code. */
    {
        tg_gui_state *draft = tg_gui_test_scratch_state();
        tg_gui_record rec;
        tg_gui_backend b = backend;
        /* the user's language: with a catalog (TG_CATALOG on the host)
           this checks the translated screen */
        const char *step2 = TG_STR(MSG_QR_STEP2);
        const char *qkeys = TG_STR(MSG_QR_KEYS);
        int before;

        draft->mode = TG_GUI_MODE_LOGIN_QR;
        tg_gui_copy(draft->login_qr, sizeof(draft->login_qr),
                    "tg://login?token="
                    "AQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHyA");
        tg_gui_copy(draft->status, sizeof(draft->status),
                    "Scan it with Telegram on your phone");
        memset(&rec, 0, sizeof(rec));
        rec.width = 480;
        rec.height = 320;
        rec.min_x = rec.width;
        rec.min_y = rec.height;
        rec.watch_text[0] = TG_APP_TITLE;
        rec.watch_text[1] = step2;
        rec.watch_text[2] = qkeys;
        b.context = &rec;
        tg_gui_paint(draft, &b);
        if (rec.watch_hits[0] != 1 || rec.watch_hits[1] != 1 ||
            rec.watch_hits[2] != 1 || rec.watch_y[0] >= rec.watch_y[1] ||
            rec.watch_y[1] >= rec.watch_y[2] || rec.watch_y[2] > rec.height ||
            rec.fills < 60 || rec.min_x < 0 || rec.min_y < 0 ||
            rec.max_x > rec.width || rec.max_y > rec.height) {
            printf("gui self-test: QR screen wrong (title %d, steps %d, "
                   "keys %d, %d fills, x %d..%d, y %d..%d)\n",
                   rec.watch_y[0], rec.watch_y[1], rec.watch_y[2], rec.fills,
                   rec.min_x, rec.max_x, rec.min_y, rec.max_y);
            return 2;
        }
        before = rec.fills;
        tg_gui_paint_caret(draft, &b);
        if (rec.fills != before) {
            puts("gui self-test: a caret drawn on the QR screen");
            return 2;
        }
        /* A narrow window: the code shrinks to its width. */
        memset(&rec, 0, sizeof(rec));
        rec.width = 240;
        rec.height = 480;
        rec.min_x = rec.width;
        rec.min_y = rec.height;
        tg_gui_paint(draft, &b);
        if (rec.fills < 60 || rec.min_x < 0 || rec.max_x > rec.width) {
            printf("gui self-test: QR in a narrow window: x %d..%d\n",
                   rec.min_x, rec.max_x);
            return 2;
        }
        /* A hires screen without interlace (PAL 640x256, pixels twice as
           tall as wide): the code half as high as wide in pixels, so it
           shows square, and bigger than with square modules there. */
        draft->pixel_ratio10 = 20;
        memset(&rec, 0, sizeof(rec));
        rec.width = 632;
        rec.height = 230;
        rec.min_x = rec.width;
        rec.min_y = rec.height;
        tg_gui_paint(draft, &b);
        if (rec.last_white.w * 10 < rec.last_white.h * 19 ||
            rec.last_white.w * 10 > rec.last_white.h * 21 ||
            rec.last_white.w < 150 || rec.max_y > rec.height) {
            printf("gui self-test: QR on a hires screen %dx%d\n",
                   rec.last_white.w, rec.last_white.h);
            return 2;
        }
        draft->pixel_ratio10 = 0;
        /* A failure (no network): its reason and what to do each on a line
           of their own between step 3 and the keys, none over another, all
           inside the smallest window. The reason used to go over step 3. */
        {
            static const char reason[] = "Could not reach Telegram";
            static const char what[] = "Check the network, then press R";
            int qlh = b.line_height(&b);

            tg_gui_copy(draft->status, sizeof(draft->status), reason);
            tg_gui_copy(draft->status_hint, sizeof(draft->status_hint),
                        what);
            memset(&rec, 0, sizeof(rec));
            rec.width = 480;
            rec.height = 320;
            rec.min_x = rec.width;
            rec.min_y = rec.height;
            rec.watch_text[0] = TG_STR(MSG_QR_STEP3);
            rec.watch_text[1] = reason;
            rec.watch_text[2] = what;
            rec.watch_text[3] = qkeys;
            tg_gui_paint(draft, &b);
            if (rec.watch_hits[0] != 1 || rec.watch_hits[1] != 1 ||
                rec.watch_hits[2] != 1 || rec.watch_hits[3] != 1 ||
                rec.watch_y[1] < rec.watch_y[0] + qlh ||
                rec.watch_y[2] < rec.watch_y[1] + qlh ||
                rec.watch_y[3] < rec.watch_y[2] + qlh ||
                rec.watch_y[3] > rec.height || rec.max_y > rec.height) {
                printf("gui self-test: QR failure lines step3 %d reason %d "
                       "hint %d keys %d (lh %d, bottom %d)\n",
                       rec.watch_y[0], rec.watch_y[1], rec.watch_y[2],
                       rec.watch_y[3], qlh, rec.max_y);
                return 2;
            }
            draft->status_hint[0] = '\0';
            tg_gui_copy(draft->status, sizeof(draft->status),
                        "Scan it with Telegram on your phone");
        }
        /* Before the first code: a grey field, the keys still there. */
        draft->login_qr[0] = '\0';
        memset(&rec, 0, sizeof(rec));
        rec.width = 480;
        rec.height = 320;
        rec.watch_text[2] = qkeys;
        tg_gui_paint(draft, &b);
        if (rec.watch_hits[2] != 1 || rec.fills > 4) {
            printf("gui self-test: QR screen before the code: %d fills\n",
                   rec.fills);
            return 2;
        }
    }

    /* 0.9 step 9: the passcode kept as a salted hash, checked, taken
       away (in a file of its own, never the drawer's) */
    tg_gui_passcode_path("amigram-passcode-test.tmp");
    if (tg_gui_passcode_set("Kick 1.3") != 0 ||
        !tg_gui_passcode_is_set() || !tg_gui_passcode_check("Kick 1.3") ||
        tg_gui_passcode_check("Kick 1.2") || tg_gui_passcode_check("") ||
        tg_gui_passcode_set(0) != 0 || tg_gui_passcode_is_set() ||
        tg_gui_passcode_check("Kick 1.3")) {
        tg_gui_passcode_set(0);
        tg_gui_passcode_path(0);
        puts("gui self-test: the passcode");
        return 2;
    }
    tg_gui_passcode_path(0);

    /* 0.9 step 11: a skin file read over a built-in: its base, a colour
       with and without '#', remarks and spaces; a word not known or a
       colour cut short refuses the file */
    {
        static unsigned char rgb[TG_GUI_SKIN_COLORS * 3];
        static const char good[] =
            "# my skin\n base = light\nwindow = #102030\r\n"
            "  Accent=a0b0c0\n\nname6 = 010203";

        memset(rgb, 0, sizeof(rgb));
        if (tg_gui_skin_parse(good, rgb) != 3 || rgb[0] != 0x10U ||
            rgb[2] != 0x30U || rgb[4 * 3] != 0xa0U ||
            rgb[27 * 3 + 2] != 0x03U || rgb[3] != 0xffU || /* light's */
            tg_gui_skin_parse("windw = 102030", rgb) != -1 ||
            tg_gui_skin_parse("window = 1020", rgb) != -1 ||
            tg_gui_skin_parse("base = nope", rgb) != -1 ||
            tg_gui_skin_builtin_index("magicwb") != 3 ||
            tg_gui_skin_builtin(4, rgb) || !tg_gui_skin_builtin(0, rgb) ||
            rgb[0] != 0x12U) {
            puts("gui self-test: skins");
            return 2;
        }
        /* the skins the packages carry, when run from the sources */
        {
            static char text[4096];
            static const char *const files[2] = {
                "assets/skins/Example.skin", "assets/skins/Amber.skin"};
            int i;

            for (i = 0; i < 2; ++i) {
                FILE *f = fopen(files[i], "r");
                unsigned long n;

                if (f == 0) {
                    continue;
                }
                n = (unsigned long)fread(text, 1, sizeof(text) - 1U, f);
                fclose(f);
                text[n] = '\0';
                if (tg_gui_skin_parse(text, rgb) < 10) {
                    printf("gui self-test: %s not understood\n", files[i]);
                    return 2;
                }
            }
        }
    }

    printf("gui self-test: ok (%d chats, %d msgs, %d fills, %d avatars, "
           "%d photos, %d texts, within %dx%d)\n",
           state.chat_count, state.message_count, record.fills, record.avatars,
           record.photos, record.texts, record.width, record.height);
    return 0;
}
#endif /* !TG_NO_SELFTEST */
