/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The GUI chat driver: the bridge that lets the chat engine feed the native
 * GUI. It implements tg_chat_driver.on_message (the seam from step 3) by
 * projecting each resolved tg_chat_message_row into a tg_gui_message appended
 * to a tg_gui_state -- instead of the console driver, which prints it. This is
 * what turns the demo GUI window into one that shows real conversation rows.
 *
 * Portable projection with local notification preferences, no network.
 * Host-testable. See tg_chat_engine.h
 * (tg_chat_driver / tg_chat_message_row) and tg_gui.h (tg_gui_state).
 */

#ifndef TG_GUI_DRIVER_H
#define TG_GUI_DRIVER_H

#include "tg_chat_engine.h"
#include "tg_gui.h"
#include "tg_mtproto_login.h"

typedef struct tg_gui_chat_driver {
    tg_gui_state *state; /* the GUI model this driver appends messages to */
    /* Insert position for the load-older paging path: -1 (default) appends the
       row at the end (newest); >= 0 inserts it at that index and advances, so an
       oldest-first batch lands in order ABOVE the existing transcript. */
    int prepend_at;
    /* When prepending into a FULL ring: 1 drops the newest tail to make room
       (safe only when the newest is off-screen, i.e. a scrollbar scrolled to the
       top); 0 refuses the insert so on-screen newest rows are never evicted (the
       fits-the-window case) -- paging then simply stops at the ring's capacity. */
    int prepend_allow_drop;
    /* The draft a chat holds, in the composer's own text (Latin-1 with the
       emoji pairs), or 0 when it holds none. Set by the session after the
       bind; 0 = no drafts (the tests, the demo). The chat list shows it
       under the name. */
    const char *(*draft_text)(int is_user, unsigned long peer_id_hi,
                              unsigned long peer_id_lo);
    /* News of a chat that has no row on show, because a forum's topics
       stand in the sidebar: the session counts it for when the chat list
       comes back and gives the chat's name, in the GUI's text. 1 = a chat
       of the list; 0 = not one (hidden, archived, unknown): no notice.
       Set by the session after the bind; 0 = none (the tests). */
    int (*offlist_news)(const tg_chat_notify_entry *entry, char *name,
                        unsigned long size);
    /* The newest message a chat is known to hold: who wrote it, its text
       (UTF-8, as Telegram sent it) and its time, shown under the chat's
       name as the official clients do. 1 = `out` is filled (its texts stay
       good until the next call); 0 = not known. Saved Messages asks as
       user 0 0. Set by the session after the bind; 0 = no previews (the
       tests, the demo, the setting switched off). A draft goes before it. */
    int (*last_row)(int is_user, unsigned long peer_id_hi,
                    unsigned long peer_id_lo, tg_chat_message_row *out);
} tg_gui_chat_driver;

#if defined(TG_GUI_DEVICES_APART)
/* The words of a message are over its picture, or under it again. */
void tg_gui_driver_set_above(tg_gui_chat_driver *gui,
                             unsigned long message_id, int above);
#endif
/* The message was edited (an update said so): its time row says "edited".
   1 = it changed. */
int tg_gui_driver_mark_edited(tg_gui_chat_driver *gui,
                              unsigned long message_id);

/* The previews of the chat list read again from last_row, row by row: a
   chat that got news, an edit or a deletion shows it without the list
   being built again. Leaves alone the rows that are something else (search
   results, a forum's topics, the list being filtered) and the drafts.
   1 = a row changed. */
int tg_gui_driver_refresh_previews(tg_gui_chat_driver *gui);

/* Binds chat_driver (the engine-facing vtable) so its on_message appends to
   `state` through `gui`. After this, hand chat_driver to the engine; every row
   it emits lands in state->messages (newest last, oldest dropped past the
   ring's capacity). */
void tg_gui_chat_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                             tg_chat_driver *chat_driver);

/* Binds chat_driver so each row becomes a message-search hit in the sidebar
   instead of a transcript bubble: rows arrive oldest first and land newest
   first in state->chats (name = sender, preview = text on one line, time =
   HH:MM today or the date, index = the message id). The caller empties the
   list (chat_count = 0) before the fetch. */
void tg_gui_search_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                               tg_chat_driver *chat_driver);
/* Binds a driver whose rows only fill the replies of the transcript that wait
   for them (reply_pending): the row itself is not shown. */
void tg_gui_reply_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                              tg_chat_driver *chat_driver);

#if defined(TG_GUI_DEVICES_APART)
/* Binds a driver whose rows take the place of the messages on show with the
   same id: one whose picture or file is another now. */
void tg_gui_renew_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                              tg_chat_driver *chat_driver);
#endif

/* A forum's topics into the sidebar rows (0.5), in the order given, under
   a first row that goes back to the chats (index TG_GUI_TOPIC_BACK_INDEX):
   name = the topic's title, preview = its newest message with who wrote it,
   time = HH:MM today or the date, the unread count, the pin, and the
   topic's colour as the nearest avatar tint; index = the topic's id. Sets
   state->topic_view. */
void tg_gui_driver_show_topics(tg_gui_state *state,
                               const tg_chat_topic_row *rows, int count);

/* The avatar tint nearest to a topic's icon colour (0xRRGGBB): Telegram's
   six land on six different tints. */
int tg_gui_driver_topic_color(unsigned long rgb);

/* UTF-8 from Telegram into the text the GUI draws and the composer edits:
   Latin-1, an emoji the glyph sheet knows as its two-byte pair, line breaks
   kept. Cut to the buffer on a character boundary. */
void tg_gui_driver_text_from_utf8(char *dest, unsigned long size,
                                  const char *utf8);

/* Index of the shown message with this server id, -1 when not shown. */
int tg_gui_driver_index_of(const tg_gui_chat_driver *gui,
                           unsigned long message_id);

/* Maps a sender name to a stable avatar tint index [0, TG_GUI_AVATAR_COLORS).
   Exposed so the chat-list projection can colour the same name identically. */
int tg_gui_driver_color_for(const char *name);
/* The one or two letters in the circle of a chat without a picture. */
void tg_gui_driver_initials(char *dest, unsigned long size, const char *name);

/* Appends a just-sent outgoing message to the transcript optimistically (no
   network), so it shows at once even when a confirm-poll would be slow to come
   back (notably MorphOS). `text` is already Latin-1 (typed) and copied
   verbatim; `own_label` is the sender label. */
/* The clock of the newest message, when it has none: an own one just added.
   And the one on its way (TG_GUI_READ_WAITING) taken out again. */
void tg_gui_driver_stamp_own(tg_gui_chat_driver *gui,
                             unsigned long local_epoch);
void tg_gui_driver_drop_waiting(tg_gui_chat_driver *gui);
#if defined(TG_GUI_DEVICES_APART)
/* The effect one's own message `id` was sent with. */
void tg_gui_driver_effect_own(tg_gui_chat_driver *gui, unsigned long id,
                              unsigned long effect_hi,
                              unsigned long effect_lo);
#endif
void tg_gui_driver_append_own(tg_gui_chat_driver *gui, const char *text,
                              const char *own_label, const char *reply_snippet,
                              unsigned long sent_id);

/* The time of that message, as the server's answer to the send has it,
   already in the machine's own time (as a row's local_epoch). */
void tg_gui_driver_set_sent_time(tg_gui_chat_driver *gui,
                                 unsigned long sent_id,
                                 unsigned long local_epoch);

/* The peer has read our outgoing messages up to read_outbox_max: advance the
   open-chat read cursor (monotonic) and promote shown own messages at or below
   it from "sent" to "seen". Returns 1 if any mark changed (repaint needed).
   Called by the live session after a getPeerDialogs refresh. */
int tg_gui_driver_set_read_outbox_max(tg_gui_chat_driver *gui,
                                      unsigned long read_outbox_max);

/* Reset the read cursor when switching chats (so it can drop to the new chat's
   value rather than being pinned by the monotonic advance above). */
void tg_gui_driver_reset_read_outbox(tg_gui_chat_driver *gui);

/* 1 if any shown own message is still "sent" (awaiting the peer's read receipt).
   The live poll uses this to tighten the read-cursor refresh cadence while a
   double-check is pending, so it updates near real-time instead of every Nth
   tick, then relaxes once everything is read. */
int tg_gui_driver_has_unseen_own(const tg_gui_chat_driver *gui);

/* Edit: replace the text of the shown message with this server id (Latin-1
   verbatim). Returns 1 if found (a repaint is needed). */
int tg_gui_driver_update_text(tg_gui_chat_driver *gui, unsigned long message_id,
                              const char *text);

/* Server updates carry UTF-8. Convert it to the GUI's Latin-1 display encoding,
   then replace the shown message text by id. */
int tg_gui_driver_update_text_utf8(tg_gui_chat_driver *gui,
                                   unsigned long message_id,
                                   const char *text);

int tg_gui_driver_update_reactions(tg_gui_chat_driver *gui,
                                    unsigned long message_id,
                                    const tg_reactions *reactions);

/* The messages whose reactions the periodic poll asks for, as Telegram's
   reactions page wants: shown, not the user's own, already carrying
   reactions. Newest first from the bottom of the view (rows scrolled out
   below it are skipped), at most `max`. Returns how many went into ids.
   A message whose reactions history could not read is asked for too,
   own or not, until one answer came for it. */
unsigned int tg_gui_driver_reaction_poll_ids(const tg_gui_chat_driver *gui,
                                             unsigned long *ids,
                                             unsigned int max);

/* The poll answered for these ids: their reactions are known now, even
   when Telegram had none to report. */
void tg_gui_driver_reactions_asked(tg_gui_chat_driver *gui,
                                   const unsigned long *ids, unsigned int n);

/* Attach send/history metadata, then complete every pending message with the
   matching 64-bit webpage id. Text uses the edit path; photos remain lazy. */
void tg_gui_driver_set_pending_webpage(tg_gui_chat_driver *gui,
                                       unsigned long message_id,
                                       unsigned long id_hi,
                                       unsigned long id_lo);
int tg_gui_driver_apply_webpage(tg_gui_chat_driver *gui,
                                const tg_mtproto_web_page *page,
                                int photo_ready);
/* The picture beside an edited message: the one of its link's preview, or
   none when `photo` has none. `film` and `secs` as in tg_gui_message. */
void tg_gui_driver_set_page_picture(tg_gui_chat_driver *gui,
                                    unsigned long message_id,
                                    const tg_mtproto_photo_meta *photo,
                                    int photo_ready, int is_link, int instant,
                                    int film, unsigned long secs);

/* Delete: drop the shown message with this server id, shifting the tail up.
   Returns 1 if removed (a repaint is needed). */
int tg_gui_driver_remove_by_id(tg_gui_chat_driver *gui,
                               unsigned long message_id);

/* A background photo download completed: mark every shown message carrying
   that Telegram photo id ready. Returns 1 when the model changed. */
int tg_gui_driver_mark_photo_ready(tg_gui_chat_driver *gui,
                                   unsigned long photo_id_hi,
                                   unsigned long photo_id_lo);

/* Host-CI self-test: feeds synthetic rows through the driver and asserts the
   resulting tg_gui_state (sender, text, time, is_own, colour, ring overflow).
   Returns 0 on success. */
int tg_gui_driver_self_test(void);

#endif
