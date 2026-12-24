/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What every front end shares: see tg_gui_frontend.h.
 */

#include "tg_gui_frontend.h"

#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_mtproto_probe.h"
#include "tg_notify.h"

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
