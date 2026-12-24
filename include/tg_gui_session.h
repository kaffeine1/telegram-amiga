/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Live GUI session bridge (Phase 5b, slice 3). A thin, non-interactive driver
 * over the same MTProto chat core the console uses: it holds an authenticated
 * connection for the lifetime of the GUI window and exposes a non-blocking
 * "tick" the window event loop pumps to harvest cross-chat notifications into
 * the sidebar badges. The implementation lives at the bottom of
 * core/tg_mtproto_probe.c so it reaches that file's static network helpers
 * directly -- no de-static of the network core. See docs/GUI_ARCHITECTURE.md.
 *
 * Single session per process (one window): the state is a file-static
 * singleton; these calls are not re-entrant.
 */

#ifndef TG_GUI_SESSION_H
#define TG_GUI_SESSION_H

#include <stdio.h>

#include "tg_gui.h" /* tg_gui_state */

/* Opens a live session over a saved authorization: derives the production
   endpoint from the auth file's DC, loads the api id, holds an authenticated
   connection, binds the GUI driver to `state`, and projects the current peer
   cache into the sidebar. The caller may refresh the cache from the network
   first (tg_mtproto_gui_refresh_peer_cache). Returns 0 on success, non-zero
   when the session could not be opened (the window can still run read-only).
   `state` must outlive the session. */
int tg_gui_session_open(const char *api_file, const char *auth_file,
                        const char *peer_cache_file, tg_gui_state *state,
                        FILE *stream);

/* Why the last tg_gui_session_open() failed, in a few words for the status
   bar ("cannot reach Telegram"); empty when it did not, or nobody knows. */
const char *tg_gui_session_open_error(void);

/* Projects the cached chat list into the sidebar the way an open session
   does (hidden chats left out, Saved Messages added), without the network:
   the window shows it while it connects, and keeps it when it cannot.
   Returns the number of rows. */
int tg_gui_session_project_cached(const char *peer_cache_file,
                                  tg_gui_state *state);

/* One non-blocking poll cycle: a cadence-gated getDifference drain harvests
   inbound messages into the notify queue, which is then dispatched to the GUI
   driver (bumping + flashing the matching sidebar badge). Returns 1 when the
   GUI state changed (the caller should repaint), 0 otherwise. Safe to call
   when no session is open (returns 0). */
int tg_gui_session_tick(FILE *stream);

/* What made the window dirty since it last asked: only the typing line in
   the chat header (TG_GUI_SESSION_CHANGE_HEADER), anything else
   (TG_GUI_SESSION_CHANGE_FULL), both, or 0 when nothing said. Taking it
   clears it. In a busy group the typing line changes every few seconds,
   and a whole repaint for it cost seconds on a stock A1200. */
#define TG_GUI_SESSION_CHANGE_HEADER 1U
#define TG_GUI_SESSION_CHANGE_FULL 2U
unsigned int tg_gui_session_take_changes(void);

/* How many ticks in a row tried the network and lost the connection (a
   failed query closes it); 0 after a tick that kept it, or before any. The
   window spaces its next ticks out with it. */
unsigned long tg_gui_session_link_failures(void);

/* Bytes the sockets have delivered since the start, wrapping: the window
   watches it to tell a quiet link from a working one. */
unsigned long tg_gui_session_rx_bytes(void);

/* Receive-only live drain for the composer path. It never starts an RPC: when
   the held socket already has an encrypted frame queued, consumes at most one,
   ACKs it and applies typing/read-receipt/edit/notification pushes. Returns 1
   when GUI state changed. Safe to call frequently and with no open session. */
int tg_gui_session_receive_pending(FILE *stream);

/* Move at most one bounded inline-photo cache download step. Manual file
   transfers have priority and make this a no-op. Returns 1 only when a cached
   photo became drawable and the GUI should repaint. */
int tg_gui_session_photo_step(FILE *stream);
/* True while an inline/viewer JPEG is queued or a fetch owns the file channel.
   Used only by the native scheduler to avoid counting idle ticks as stalls. */
int tg_gui_session_photo_pending(void);

/* Inline-photo policy and demand queue. The renderer calls request_inline only
   for a visible photo; 2 means the complete JPEG is cached, 1 means only its
   stripped preview is cached, and 0 means work is queued or disabled. */
void tg_gui_session_set_inline_photos(int enabled);
/* Pause automatic photo cache traffic while the native cache manager removes
   files. Existing message metadata remains so visible photos can be requeued
   when finish() resumes the pipeline. */
void tg_gui_session_photo_cache_clear_prepare(void);
void tg_gui_session_photo_cache_clear_finish(void);
int tg_gui_session_request_inline_photo(unsigned long photo_id_hi,
                                        unsigned long photo_id_lo);

/* What a photo request asks for, the `large` argument below: the copy a
   message shows, the viewer's copy, and with "Full-size photos" on, the
   largest copy the decoder can show and the original for saving. Each kind
   has its own cache file, so turning the preference on or off never leaves
   the viewer with the other kind's picture. */
#define TG_GUI_PHOTO_KIND_INLINE 0
#define TG_GUI_PHOTO_KIND_LARGE 1
#define TG_GUI_PHOTO_KIND_FULL 2
#define TG_GUI_PHOTO_KIND_ORIGINAL 3
void tg_gui_session_set_photo_full_size(int enabled);
/* The avatars setting: off, opening a chat downloads no profile picture
   (and makes no first contact with the datacenter one lives on). On until
   the window says otherwise. */
void tg_gui_session_set_avatars(int enabled);
/* The kind the viewer asks for now: FULL with the preference on, else LARGE. */
int tg_gui_session_viewer_photo_kind(void);
/* The kind Save photo as... fetches: LARGE without the preference; with it
   the original, or FULL when the original is the very copy the viewer uses
   (a baseline JPEG), so one download serves both. */
int tg_gui_session_save_photo_kind(unsigned long photo_id_hi,
                                   unsigned long photo_id_lo);

/* Queue the larger representation for the reusable photo viewer. Returns 0
   when metadata exists (cached or queued), non-zero when the photo is unknown.
   The selected source dimensions are returned for the fixed viewer geometry. */
int tg_gui_session_request_viewer_photo(unsigned long photo_id_hi,
                                        unsigned long photo_id_lo,
                                        unsigned long *source_w,
                                        unsigned long *source_h);

/* Ensure an original cached JPEG exists even when a decoded canonical cache
   already satisfies normal painting. Used by Save photo as...: 2 = cached,
   1 = queued/active, 0 = no metadata. Progress also reports queued work. */
int tg_gui_session_request_photo_jpeg(unsigned long photo_id_hi,
                                      unsigned long photo_id_lo, int large);
int tg_gui_session_photo_fetch_progress(unsigned long photo_id_hi,
                                        unsigned long photo_id_lo, int large,
                                        unsigned long *done,
                                        unsigned long *total);

/* Stable on-disk cache name shared by the session and native window backend.
   `large` is a TG_GUI_PHOTO_KIND_*: photos/tgph<id>.jpg for the inline copy,
   -l.jpg for the viewer's, -f.jpg for the full-size one, -o.jpg for the
   original. */
int tg_gui_session_photo_cache_path(char *path, unsigned long path_size,
                                    unsigned long photo_id_hi,
                                    unsigned long photo_id_lo, int large);
/* Expanded photoStrippedSize JPEG used as the no-network first frame. */
int tg_gui_session_photo_thumb_cache_path(char *path,
                                          unsigned long path_size,
                                          unsigned long photo_id_hi,
                                          unsigned long photo_id_lo);
/* Versioned RGB888 canonical cache; `large` is the kind it was decoded from
   (inline, viewer or full-size). */
int tg_gui_session_photo_canonical_cache_path(
    char *path, unsigned long path_size,
    unsigned long photo_id_hi, unsigned long photo_id_lo, int large);

/* Discard a cached JPEG that the renderer proved undecodable. This is the only
   permanent per-session photo rejection: transport failures remain retryable. */
void tg_gui_session_photo_decode_failed(unsigned long photo_id_hi,
                                        unsigned long photo_id_lo);
void tg_gui_session_photo_decode_failed_variant(unsigned long photo_id_hi,
                                                unsigned long photo_id_lo,
                                                int large);

/* Upload progress + CANCEL hook: `completed`/`total` are parts; percentage is
   completed*100/total. Runs on the calling task after each confirmed part.
   Return non-zero to abort the upload (call returns 5); the parts already sent
   are left orphaned and Telegram expires them, so no local cleanup is needed. */
typedef int (*tg_gui_upload_progress_fn)(unsigned long completed_parts,
                                         unsigned long total_parts,
                                         void *user_data);

/* Download progress + CANCEL hook: called after each received chunk with
   (bytes so far, total). Return non-zero to abort the transfer -- the partial
   file is then removed and the call returns 5. Distinct from the void upload
   hook because a big download blocks the event loop, so it must be cancellable
   (a close-gadget click) or the user has to reset the machine. */
typedef int (*tg_gui_download_progress_fn)(unsigned long done_bytes,
                                           unsigned long total_bytes,
                                           void *user_data);

/* F9: download the document attached to message msg_id in the open chat into
   downloads/<name>. 0 ok (path in out_path), 1 fail, 2 foreign DC (unsupported
   yet), 3 disk error, 5 cancelled. Blocking on-context call -- never from the
   tick. `progress` is optional and runs after each received chunk. */
int tg_gui_session_download_document(unsigned long msg_id, char *out_path,
                                     unsigned long out_path_size, FILE *stream,
                                     tg_gui_download_progress_fn progress,
                                     void *progress_data);

/* Largest file this build can upload, in MiB (chunk size x 4000 parts). Ask
   instead of hardcoding: the value moves with the per-platform chunk. */
unsigned long tg_gui_session_upload_limit_mib(void);

/* One-line reason the last transfer failed (e.g. "part 42/240: no data for
   45s"), for the status bar. Empty string when none. Borrowed, do not free. */
const char *tg_gui_session_last_transfer_error(void);

/* F9: send the file at `path` to the open chat. Files over 10 MB use
   upload.saveBigFilePart/inputFileBig. Telegram's 4000-part bound sets the
   ceiling; it follows the per-platform chunk, so ask
   tg_gui_session_upload_limit_mib() rather than quoting a number here (this
   comment used to say 31/250 MiB and went stale the moment a chunk changed).
   0 ok, 1 fail, 2 too big for this build, 3 unreadable. Blocking; never from
   the tick. `progress` is optional and runs after each confirmed part. */

int tg_gui_session_send_document(const char *path, FILE *stream,
                                 tg_gui_upload_progress_fn progress,
                                 void *progress_data);

/* Send a JPEG as an uploaded Telegram photo. Files above 10 MiB fall back to
   document mode; malformed JPEGs return 7 without uploading any part. */
int tg_gui_session_send_photo(const char *path, FILE *stream,
                              tg_gui_upload_progress_fn progress,
                              void *progress_data);

/* --- Non-blocking transfers (0.0.8): the GUI pumps, the window stays alive.
   start_* arms the transfer on the file channel and returns immediately:
   0 = armed, else the same final rc codes as the blocking calls (reason via
   tg_gui_session_last_transfer_error). Then call transfer_step() once per
   event-loop turn: it moves ONE chunk/part (one bounded RPC) and returns 1
   while running, 0 once finished -- at that point call transfer_end(), which
   returns the final rc (download: saved path or reason in out_path).
   transfer_cancel() marks the transfer aborted; the NEXT step/end unwinds it
   (download: partial file removed; upload: parts left to expire, rc 6/5).
   One transfer at a time: busy() tells which direction is active (0 idle,
   1 download, 2 upload). The TUI keeps using the blocking calls above --
   both run the same engine underneath. */
int tg_gui_session_transfer_busy(void);
/* 1 while the transfer tries a part or chunk again after a failure. */
int tg_gui_session_transfer_retrying(void);
int tg_gui_session_transfer_start_download(unsigned long msg_id,
                                           FILE *stream);
/* caption: text in the platform charset (Latin-1 on Amiga), NULL or empty
   for none; converted to UTF-8 inside. It rides the sendMedia of the photo,
   of a document, and of the over-10-MiB photo fallback alike. */
int tg_gui_session_transfer_start_upload(const char *path,
                                         const char *caption, FILE *stream);
int tg_gui_session_transfer_start_photo(const char *path,
                                        const char *caption, FILE *stream);
/* Several files picked together. batch_begin reads the open chat, where all
   of them go whatever is open by then. Each file starts with
   transfer_start_batch_photo (kept for an album of photos; 7 = it cannot be
   a photo), transfer_start_batch_doc (kept for an album of files) or
   transfer_start_batch_file (sent alone), and is pumped and ended like any
   other transfer. batch_send_album makes ONE message out of what arrived
   (at most ten, photos or files, never both), the caption on the first;
   batch_end closes the batch and drops what it still holds. */
int tg_gui_session_batch_begin(FILE *stream);
/* The same for the chat at this 1-based cache index, open or not. */
int tg_gui_session_batch_begin_to(unsigned long peer_index, FILE *stream);
int tg_gui_session_transfer_start_batch_photo(const char *path, FILE *stream);
int tg_gui_session_transfer_start_batch_doc(const char *path, FILE *stream);
int tg_gui_session_transfer_start_batch_file(const char *path,
                                             const char *caption,
                                             FILE *stream);
/* The same, but a picture Telegram takes as a photo goes as one. */
int tg_gui_session_transfer_start_batch_sole(const char *path,
                                             const char *caption,
                                             FILE *stream);
int tg_gui_session_batch_photos(void);
int tg_gui_session_batch_send_album(const char *caption, FILE *stream);
void tg_gui_session_batch_end(void);
/* The update notice. Releases are announced on public Telegram channels
   or groups (TG_UPDATE_CHANNELS); update_look, called now and then from the
   window's quiet moments, goes round them once a day at most, one channel
   at each call, and returns 1 with a line to show when a version newer than
   this build was announced (once for each version), 0 when there is nothing
   to say, 2 when more channels wait their turn (call again soon), -1 when
   a channel could not be asked. update_newer gives that version for About
   ("" when none). update_possible is 0 in a build without channels; the
   switch is the user's and is kept in data/telegram-update.txt. Nothing is
   downloaded. */
int tg_gui_session_update_possible(void);
int tg_gui_session_update_enabled(void);
void tg_gui_session_update_set_enabled(int on);
/* A newer version found installs by itself, without the question (still
   only when signed); off unless switched on, and never while the look is
   off. Kept in the update's file. */
int tg_gui_session_update_auto(void);
void tg_gui_session_update_set_auto(int on);
const char *tg_gui_session_update_newer(void);
/* The update itself (tg_update.h): 1 when this build can install one;
   install fetches the signed manifest of `version` from the update
   channel, then this platform's program, and puts it in place of the
   running one (kept as Amigram.old). 0 = installed, 1 = Telegram refused,
   2 = failed, 3 = not in the channel, 4 = a file came wrong, 5 = not
   signed or not newer, 6 = the program could not be replaced; emsg says
   it in words. Blocking. */
int tg_gui_session_update_can_install(void);
int tg_gui_session_update_install(const char *version, char *emsg,
                                  unsigned long emsg_size, FILE *stream);

/* The translation of this version into the user's language (the first of
   the Locale preferences the update channel has one for), fetched and put
   in Catalogs/<language>/; language (32 bytes) gets its name. 0 =
   installed, shown from the next start; 7 = the preferences ask for
   English only; 3 = the channel has no translation into them; 5 = the
   manifest is not the author's; 2 = not connected or failed; 4 = a file
   came wrong; 6 = it could not be written. Blocking. */
int tg_gui_session_language_fetch(char *language, char *emsg,
                                  unsigned long emsg_size, FILE *stream);

/* The QR login (auth.exportLoginToken): the first call makes the key and
   gets a code, the next ones ask whether the phone has scanned it.
   TG_GUI_LOGIN_QR_WAIT = keep showing tg_gui_session_login_qr_link() and
   ask again in a few seconds; TG_GUI_LOGIN_OK = signed in (activate);
   TG_GUI_LOGIN_NEED_2FA = the cloud password next; TG_GUI_LOGIN_ERROR = the
   reason in tg_gui_session_login_last_error(). */
int tg_gui_session_login_qr_step(FILE *stream);
/* tg://login?token=... for the QR code, "" before the first step. */
const char *tg_gui_session_login_qr_link(void);

/* Telegram's word when it has closed this session for good
   (AUTH_KEY_DUPLICATED: the same key in two places at once,
   SESSION_REVOKED, AUTH_KEY_UNREGISTERED...), "" while the session lives.
   Once closed, no request with the window's key leaves any more. */
const char *tg_gui_session_closed_reason(void);
/* Puts the closed session's auth file aside as telegram-auth-closed.bin
   in the same drawer, so the next start asks for the phone number again.
   0 = done, 2 = nothing closed or the rename failed. */
int tg_gui_session_closed_put_aside(void);
/* Log out: auth.logOut on the window's key, its future auth token kept;
   the closing of the session then removes the account's files. 0 = logged
   out (quit now), 2 = Telegram not reached. */
int tg_gui_session_log_out(FILE *stream);
/* Log out on this computer only (Telegram not reached): the closing of the
   session removes the account's files all the same. */
void tg_gui_session_log_out_local(void);
int tg_gui_session_update_look(char *line, unsigned long size, FILE *stream);
/* Describe the current/last upload choice, including a failed start. */
int tg_gui_session_transfer_requested_photo(void);
int tg_gui_session_transfer_photo_fallback(void);
int tg_gui_session_transfer_step(unsigned long *done, unsigned long *total);
/* Bytes moved so far by the running transfer (0 when idle), for a rate
   display: downloads count real bytes, uploads count confirmed parts. */
unsigned long tg_gui_session_transfer_bytes(void);
/* Each piece of the running download as it lands in the file, with where
   in the file it goes (a refetched reference starts again at 0); 0 stops it. The window's feed to a player that starts early. */
void tg_gui_session_transfer_set_tap(void (*tap)(unsigned long at,
                                                 const unsigned char *bytes,
                                                 unsigned long len));
/* 1 when the running download is a video Telegram marks streamable, with
   its size and length in seconds known: a player can start on it early. */
int tg_gui_session_transfer_streamable(unsigned long *size,
                                       unsigned long *duration);

/* Where the file of this message of the open chat was saved by a download
   from this client, when it is still there: 1 = `out` holds its path
   (relative to the program's drawer, or absolute when the download drawer
   is elsewhere). 0 = never saved from here, or moved or deleted since. */
int tg_gui_session_saved_path(unsigned long message_id, char *out,
                              unsigned long size);

/* Whether a file is a program of these systems: opening one runs it. */
int tg_gui_session_file_is_program(const char *path);

/* Directory downloads are written to: "downloads" unless
   data/telegram-downloads.txt says otherwise (one line, e.g. "RAM:TGdl").
   Borrowed, do not free; stable for the whole run. */
const char *tg_gui_session_download_dir(void);

/* Change it (menu "Download drawer..."): applies at once and is written to
   data/telegram-downloads.txt for the next run. 0 ok, 1 rejected (empty or
   too long), 2 in force but could not be saved. */
int tg_gui_session_set_download_dir(const char *dir);
void tg_gui_session_transfer_cancel(void);
int tg_gui_session_transfer_end(char *out_path, unsigned long out_path_size);

/* F10 Saved Messages: the sidebar row index that opens the self chat (cloud
   archive) is TG_GUI_SAVED_PEER_INDEX, defined in tg_gui.h (the UI layer needs
   it too). Pinned as the LAST row; remove/reorder skip it. */

/* Opens the chat at the given 1-based peer-cache index: clears the transcript,
   fetches its recent history (incoming + outgoing) into tg_gui_state.messages
   through the GUI driver, and marks it the open chat so tg_gui_session_tick
   streams its new messages live. Returns 1 (always repaint) when a session is
   open, 0 otherwise. */
int tg_gui_session_open_chat(unsigned long peer_index, FILE *stream);

/* Topics of a forum group (0.5). A forum opens on its topic list in the
   sidebar (tg_gui_state.topic_view, each row's index a topic, the first
   row TG_GUI_TOPIC_BACK_INDEX) and with no messages. topic_open shows a
   topic's thread in the transcript, and from then on the composer, the
   files, the polls and the search go into it. topics_leave puts the chats
   back in the sidebar and leaves the topic open. */
int tg_gui_session_forum_open(void);      /* the open chat is a forum */
unsigned long tg_gui_session_topic(void); /* the topic open, 0 = none */
int tg_gui_session_topic_open(unsigned long topic_id, FILE *stream);
void tg_gui_session_topics_leave(void);
/* The open forum's row clicked again: its topics back in the sidebar. */
int tg_gui_session_topics_show(FILE *stream);
/* The open forum's topics made (topic_create: *new_id the new topic) and
   changed (topic_edit: title 0 keeps the name; closed -1 keeps the state,
   0 opens, 1 closes), then its list read again. title is the window's
   text. 0 = done, 1 = Telegram refused (topic_refusal: its reason, as
   Telegram words it), 2 = not sent or no answer. topic_closed: 1 closed,
   0 open, -1 not in the list. */
int tg_gui_session_topic_create(const char *title, unsigned long *new_id,
                                FILE *stream);
int tg_gui_session_topic_edit(unsigned long topic_id, const char *title,
                              int closed, FILE *stream);
const char *tg_gui_session_topic_refusal(void);
int tg_gui_session_topic_closed(unsigned long topic_id);

/* Pages OLDER history at the top of the open chat: fetches the getHistory page
   just below the oldest message currently shown and PREPENDS it to the transcript.
   allow_drop_newest = 1 lets a full ring evict its newest tail to make room (only
   safe when those rows are off-screen); 0 keeps them (paging then stops at the
   ring's capacity). Tri-state return: > 0 = older messages added; 0 = server
   confirmed the chat start (no older); < 0 = could not page now (fetch failed /
   nothing pageable) -- the caller must NOT treat < 0 as the chat start. */
int tg_gui_session_load_older(FILE *stream, int allow_drop_newest);

/* Searches the open chat's messages for `query` (Latin-1, as typed) with
   messages.search. The hits replace the sidebar rows, newest first: name =
   sender, preview = opening text, time = date, index = message id. Returns
   the number of hits, or -1 when the search could not run. */
int tg_gui_session_search_messages(const char *query, FILE *stream);

/* The next page of that search: older hits, put under the ones listed in
   place of the row "More results..." (the last row, whose index is
   TG_GUI_MORE_HITS_INDEX; it is there when a page came back full). Returns
   how many came (0 = there are no more), -1 when the search could not run
   (the row stays), -2 when there is no search to go on with. */
int tg_gui_session_search_messages_more(FILE *stream);

/* The open chat's messages of one kind as the hits of a search (0.9 step
   12): 1 photos, 2 videos, 3 files, 4 links, 5 voice, 6 music, 7 pinned,
   8 GIFs. Its next page is tg_gui_session_search_messages_more. Returns
   the number of hits, or -1 when it could not run. */
int tg_gui_session_search_messages_kind(int kind, FILE *stream);
/* 0.9 step 12, Saved Messages by origin: the chats its messages came from
   (their number, -1 no answer, -2 refused), the name (UTF-8) of one, and
   the saved messages from one as the rows of a search (the hits, or -1). */
int tg_gui_session_saved_origins_read(char *why, unsigned long why_size,
                                      FILE *stream);
const char *tg_gui_session_saved_origin_name(int i);
/* 0.9 step 12, a bot's "/" button: the commands of the bot at a 1-based
   cache index (their number, -1 no answer), and command i (without the
   "/", about 0) or what it does (about 1), UTF-8. */
int tg_gui_session_bot_commands(unsigned long peer_index, FILE *stream);
const char *tg_gui_session_bot_command(int i, int about);
int tg_gui_session_search_saved_from(int i, FILE *stream);

/* Shows the open chat around message_id (a search hit): reloads the
   transcript centred on it, highlights it and asks the next paint to scroll
   it into view; a page that misses the newest marks the ring bottom stale
   (newest_dropped). 1 = shown, 0 = not in the page, -1 = failed. */
int tg_gui_session_jump_to_message(unsigned long message_id, FILE *stream);

/* Shows the open chat from a day on, the date as the user's clock has it:
   the first message of that day, or of the first day after it that has
   one, with what stands around it. 1 = shown, 0 = nothing was written
   from that day on, -1 = failed. */
int tg_gui_session_jump_to_date(int year, int month, int day, FILE *stream);

/* Searches every chat of the account for `query` (messages.searchGlobal).
   The hits replace the sidebar rows, newest first: the chat's name, who
   wrote it and how the message starts, its date; a row's index is the hit's
   number, from 1. Returns the number of hits, or -1 when it could not run. */
int tg_gui_session_search_global(const char *query, FILE *stream);
/* The next page of that search: older hits under the ones listed, in the
   place of the row that offered them (index TG_GUI_MORE_HITS_INDEX).
   Returns how many were added, 0 = no more, -1 = Telegram could not be
   asked (the row stays), -2 = nothing to go on from (search again). */
int tg_gui_session_search_global_more(FILE *stream);
/* The account's calls, newest first, as the hits of that search (0.9 step
   12): the person's name, the call ("Missed call", "Outgoing call (2:08)")
   and its date; its next page and opening go as for the hits of words.
   Returns the number of calls listed, or -1 when it could not run. */
int tg_gui_session_search_calls(FILE *stream);

/* Opens the chat of hit number `hit` around its message and puts the hits
   back in the sidebar. 1 = shown, 0 = the message is gone, -1 = failed,
   -2 = the hit list is gone (search again). */
int tg_gui_session_search_global_open(unsigned long hit, FILE *stream);

/* The Archive (folder 1 of Telegram's dialog list). The sidebar shows either
   the main list, without the archived chats, or the Archive. */
int tg_gui_session_archive_view(void);       /* 1: the Archive is on show */
void tg_gui_session_set_archive_view(int on); /* switches and redraws */
int tg_gui_session_archived_count(void);     /* archived chats known */
/* 1.0 step 5: communities (the window only). The list shows a community
   the account keeps "collapsed" as one row (TG_GUI_COMMUNITY_ROW + slot);
   community_view is its slot + 1 while its chats are on show, 0 for the
   chats. Titles are UTF-8. */
int tg_gui_session_community_view(void);
void tg_gui_session_set_community_view(int slot1); /* redraws */
int tg_gui_session_community_count(void);
const char *tg_gui_session_community_title(int slot);
int tg_gui_session_community_collapsed(int slot);
/* the community of a chat this account is in: its slot, -1 for none */
int tg_gui_session_community_of_chat(int is_user, unsigned long id_hi,
                                     unsigned long id_lo);
/* communities and their chats read from Telegram: how many, -1 failed;
   no redraw */
int tg_gui_session_communities_refresh(FILE *stream);
/* one row (on) or its chats apart: 0 done, 1 refused (emsg), 2 failed */
int tg_gui_session_community_set_collapsed(int slot, int on, char *emsg,
                                           unsigned long emsg_size,
                                           FILE *stream);
/* a community list's row that is no chat of the list: 1 = it is one, and
   whether this account may join it and read it */
int tg_gui_session_community_peer_info(unsigned long row_index,
                                       int *can_join, int *can_view);
/* opens it, joining first with join: 0 opened, 1 refused, 2 failed */
int tg_gui_session_community_peer_open(unsigned long row_index, int join,
                                       char *emsg, unsigned long emsg_size,
                                       FILE *stream);
/* Its admins. How a chat of the community on show is listed: 1 shown to
   every member, 2 to its own members only, 0 not one this account may
   change. link shows it (TG_GUI_COMMUNITY_SHOW), hides it or takes it out
   of the community; 0 done, 1 refused (emsg), 2 failed; redraws. */
#define TG_GUI_COMMUNITY_SHOW 1
#define TG_GUI_COMMUNITY_HIDE 2
#define TG_GUI_COMMUNITY_REMOVE 4
int tg_gui_session_community_link_state(int is_user, unsigned long id_hi,
                                        unsigned long id_lo);
int tg_gui_session_community_link(int is_user, unsigned long id_hi,
                                  unsigned long id_lo, int how, char *emsg,
                                  unsigned long emsg_size, FILE *stream);
/* A group or channel of the list this account runs, in no community, and
   a community it manages: the first one's slot + 1 (more = how many), 0
   for none. add puts the chat in that community, shown to every member. */
int tg_gui_session_community_add_target(unsigned long peer_index,
                                        int *more);
int tg_gui_session_community_manageable(int slot);
/* A group or channel of the list this account runs, in no community: 1
   when a community may be made around it. create makes one with that
   title (Latin-1), its maker the community's owner; 0 done, 1 refused
   (emsg), 2 failed; redraws. */
int tg_gui_session_community_create_target(unsigned long peer_index);
int tg_gui_session_community_create(unsigned long peer_index,
                                    const char *title_latin1, char *emsg,
                                    unsigned long emsg_size, FILE *stream);
int tg_gui_session_community_add(int slot, unsigned long peer_index,
                                 char *emsg, unsigned long emsg_size,
                                 FILE *stream);
/* The chats asking to join the community on show (its admins only): how
   many Telegram counts; load reads the first of them (how many, -1
   failed), title in UTF-8, answer lets one in or turns it down (k = -1:
   every one); 0 done, 1 refused, 2 failed; redraws. */
unsigned long tg_gui_session_community_requests_pending(void);
int tg_gui_session_community_requests_load(char *emsg,
                                           unsigned long emsg_size,
                                           FILE *stream);
const char *tg_gui_session_community_request_title(int k);
int tg_gui_session_community_request_answer(int k, int reject, char *emsg,
                                            unsigned long emsg_size,
                                            FILE *stream);
/* The group whose members are listed is in a community this account
   manages: its slot + 1, 0 for none. member_community_ban keeps the k-th
   member out of every chat of it, or lets them back (unban); 0 done, 1
   refused (emsg), 2 failed. */
int tg_gui_session_member_community(void);
int tg_gui_session_member_community_ban(int k, int unban, char *emsg,
                                        unsigned long emsg_size,
                                        FILE *stream);
/* Telegram's chat folders, in its order with All chats among them:
   count 0 = no folders; title "" = All chats (UTF-8 otherwise); select
   filters the list by the k-th entry and keeps the choice. */
/* Stickers, GIFs, a place (0.8). media_list reads the account's favourite
   and recent stickers (gifs 0) or its saved GIFs (1), twelve at most, and
   gives how many (-1 failed); media_label names the k-th in UTF-8;
   media_send sends it to the open chat, send_location a place there
   (millionths of a degree), resend a copy of a message of the open chat
   (a sticker or GIF received) without "Forwarded from". 0 = sent,
   1 = Telegram refused (emsg says why), 2 = failed. */
int tg_gui_session_media_list(int gifs, FILE *stream);
void tg_gui_session_media_label(int k, int gifs, char *out,
                                unsigned long size);
int tg_gui_session_media_send(int k, char *emsg, unsigned long emsg_size,
                              FILE *stream);
int tg_gui_session_send_location(long lat_micro, long long_micro,
                                 char *emsg, unsigned long emsg_size,
                                 FILE *stream);
/* The sticker panel (1.0). sticker_sets gives how many sets the account
   has (read from data/ the first time, asked of Telegram with the list's
   hash once a session), sticker_set_title the k-th's title in UTF-8.
   sticker_page reads one tab, 0 = the favourite and recent stickers,
   k + 1 = set k, and gives how many stickers it holds (-1 failed, -2
   more than this machine's boxes hold), total how many the set has (more
   than the page when it was cut); sticker_alt is the emoji of the k-th,
   UTF-8. sticker_send sends the k-th to the open chat: 0 = sent,
   1 = refused (emsg says why), 2 = failed. */
int tg_gui_session_sticker_sets(FILE *stream);
void tg_gui_session_sticker_set_title(int k, char *out, unsigned long size);
int tg_gui_session_sticker_page(int tab, unsigned long *total, FILE *stream);
void tg_gui_session_sticker_alt(int k, char *out, unsigned long size);
/* 1 when sticker k of the page has a still to show (only where "Sticker
   pictures" is on and a WEBP datatype reads it): its id, by which the
   photo pipeline fetches it (tg_gui_session_request_inline_photo), and its
   size. */
int tg_gui_session_sticker_still(int k, unsigned long *id_hi,
                                 unsigned long *id_lo, unsigned long *w,
                                 unsigned long *h);
int tg_gui_session_sticker_send(int k, char *emsg, unsigned long emsg_size,
                                FILE *stream);
int tg_gui_session_sticker_page_reread(void);
int tg_gui_session_resend(unsigned long message_id, FILE *stream);
/* 0.9 step 12, under the paperclip: a throw Telegram makes (the emoji in
   UTF-8: dice, darts, ...) and a contact card (number, first and last
   name Latin-1, at most TG_GUI_INPUT_NAME_MAX each) to the open chat.
   0 = sent, 1 = refused (emsg says why), 2 = failed. */
#define TG_GUI_INPUT_NAME_MAX 64
int tg_gui_session_send_dice(const char *emoticon_utf8, char *emsg,
                             unsigned long emsg_size, FILE *stream);
int tg_gui_session_send_contact(const char *phone, const char *first,
                                const char *last, char *emsg,
                                unsigned long emsg_size, FILE *stream);
int tg_gui_session_folder_count(void);
const char *tg_gui_session_folder_title(int k);
int tg_gui_session_folder_current(void);
void tg_gui_session_folder_select(int k);
/* 1.0: All chats on show, out of a folder or community; 1 = changed */
int tg_gui_session_show_all_chats(void);
/* After show_all_chats returned 1: found = the chat was there (All chats
   is saved as the choice), else the folder or community is put back. */
void tg_gui_session_show_all_chats_done(int found);
int tg_gui_session_archive_partial(void);    /* 1: the last read was cut short */

/* Reads the Archive from Telegram: the archived chats become openable (they
   join the peer cache) and the archived set follows the server. Returns the
   number of archived chats known, -1 when the fetch failed. No redraw. */
int tg_gui_session_archive_refresh(FILE *stream);

/* An Archive larger than its view: as much of it as the online picker holds,
   from its newest chat, or (next = 1) the chats after the ones read last;
   listed like the results of an online search (tg_gui_session_search_name,
   tg_gui_session_search_open_result). How many, 0 = none more, -1 = could
   not read. more_left: 1 when there are still more after those. */
int tg_gui_session_archive_more(int next, FILE *stream);
int tg_gui_session_archive_more_left(void);

/* 1.0 step 8: the Archive view goes on past the chats the list holds. Reads
   the Archive from its newest chat and lists the archived chats the list
   does not hold under the ones it does, as rows of the view
   (TG_GUI_ARCHIVE_EXTRA_ROW + k) with their last message, time and unread
   count, as many as the view takes; then redraws the list. How many, -1 =
   could not read. tg_gui_session_archive_more_left says whether more come
   after them, for "More archived chats..." (tg_gui_session_archive_more
   with next = 1). Leaving the Archive view lets them go. */
int tg_gui_session_archive_extend(FILE *stream);
/* 1 when the view holds such rows. */
int tg_gui_session_archive_extended(void);
/* A click on one: into the chat list, and opened. 0 = done. */
int tg_gui_session_archive_extra_open(unsigned long row_index, FILE *stream);

/* Archives (1) or brings back to the main list (0) the chat at this 1-based
   cache index, on Telegram, then redraws the list. 0 = done, 2 = failed. */
int tg_gui_session_set_archived(unsigned long peer_index, int archived,
                                FILE *stream);

/* Marks the chat at this 1-based cache index as unread (1: Telegram's
   unread mark) or as read (0: reads its messages and clears the mark), then
   redraws the list. 0 = done, 2 = failed. */
int tg_gui_session_mark_unread(unsigned long peer_index, int unread,
                               FILE *stream);

/* Sends a text to the chat at this 1-based cache index, open or not (the
   ARexx port's SEND): 0 = sent, 2 = failed. */
int tg_gui_session_send_to(unsigned long peer_index, const char *text,
                           FILE *stream);

/* The newest `many` messages of the chat at this 1-based cache index, open
   or not (the ARexx port's MESSAGES): asked of Telegram and written into
   out as tg_gui_rexx_messages_add puts them. The chat is not opened, nor
   marked as read. As many as one answer brings, at most: 12 on MorphOS, 30
   on a 68k, 60 elsewhere. 0 = read (out may be empty), 2 = failed. */
int tg_gui_session_messages_text(unsigned long peer_index, int many,
                                 char *out, unsigned long size,
                                 FILE *stream);

/* Shows the open chat around the oldest unread message that mentions this
   account (state->unread_mentions says how many there are) and marks that
   mention as read: 1 = shown, 0 = none left, -1 = failed. */
int tg_gui_session_next_mention(FILE *stream);

/* Who read a message of the user's own in the open group: one line a
   reader in `out` (the window's text), newest first, the time and the
   name; readers this client cannot name are counted in a last line.
   Telegram tells it in small groups and for a week. 0 = done, 1 =
   Telegram refused (*emsg says why: CHAT_TOO_BIG, MSG_TOO_OLD, or
   MSG_ID_INVALID for a message that is not one's own), 2 = not asked or
   no answer. */
int tg_gui_session_who_read(unsigned long message_id, char *out,
                            unsigned long size, char *emsg,
                            unsigned long emsg_size, FILE *stream);

/* A message of the open chat translated by Telegram into the language
   Amigram speaks: the text in `out`, as the window draws it. 0 = done,
   1 = Telegram refused (*emsg says why), 2 = failed. */
int tg_gui_session_translate(unsigned long message_id, char *out,
                             unsigned long size, char *emsg,
                             unsigned long emsg_size, FILE *stream);

/* A public chat by its name (a t.me link clicked in a message): asked of
   Telegram by that exact name, added to the chats this client knows and
   opened; with a message id, shown around that message. 0 = opened, 1 =
   Telegram knows no such name, 2 = failed. */
int tg_gui_session_open_username(const char *username,
                                 unsigned long message_id, FILE *stream);

/* Where the account is logged in: the devices written to `out` as the
   window draws text, a line each, this one marked; how many, -1 when
   Telegram did not answer. tg_gui_session_devices_end_others logs every
   other one out: 0 = done, 2 = failed. */
int tg_gui_session_devices(char *out, unsigned long size, FILE *stream);
int tg_gui_session_devices_end_others(FILE *stream);

/* The comments of a channel's post (message_id, a message of the open
   channel): the discussion group they are written in is found, kept among
   the chats this client knows without a row in the list, and opened on
   the thread of that post, where a message sent is a comment. 0 = open,
   1 = Telegram refused (*emsg says why: the post takes no comments), 2 =
   failed. tg_gui_session_comments_back goes back to the channel and its
   post: 1 = back, 0 = no comments were open, -1 = failed. */
int tg_gui_session_open_comments(unsigned long message_id, char *emsg,
                                 unsigned long emsg_size, FILE *stream);
int tg_gui_session_comments_back(FILE *stream);
int tg_gui_session_in_comments(void);

/* A bot's buttons. tg_gui_session_keys reads the message of the open chat
   again (a bot changes its buttons at will) and writes their labels to
   `items` (item_len bytes each, at most max), as the window draws them:
   how many, 0 when the message has none now, -1 when Telegram did not
   answer. tg_gui_session_key_press presses one of the buttons read last
   and says what the window is to do with `out`. */
#define TG_GUI_KEY_DONE 0     /* nothing to show */
#define TG_GUI_KEY_SAY 1      /* the bot's answer, said in passing */
#define TG_GUI_KEY_ALERT 2    /* the bot's answer, to be read and closed */
#define TG_GUI_KEY_LINK 3     /* a link the button opens */
#define TG_GUI_KEY_COPY 4     /* a text the button copies */
#define TG_GUI_KEY_UNSERVED 5 /* a kind of button Amigram does not serve */
#define TG_GUI_KEY_FAILED 6   /* Telegram, or the bot, did not take it */
int tg_gui_session_keys(unsigned long message_id, char *items,
                        unsigned long item_len, int max, FILE *stream);
int tg_gui_session_key_press(int index, char *out, unsigned long size,
                             FILE *stream);

/* Whether this account blocked the person of the chat at this 1-based
   cache index: 1 blocked, 0 not (with ask = 0: not known to be), -1 the
   chat is no other person's or Telegram did not answer. With ask set,
   Telegram is asked when the session does not know yet. */
int tg_gui_session_user_blocked(unsigned long peer_index, int ask,
                                FILE *stream);

/* Blocks (1) or unblocks (0) that person on Telegram, for every device of
   the account. 0 = done, 2 = failed. */
int tg_gui_session_block_user(unsigned long peer_index, int block,
                              FILE *stream);

/* Whether the person of the chat at this 1-based cache index is in this
   account's contacts, asked of Telegram, with the names it has for them
   (Latin-1): 1 in them, 0 not, -1 no other person's chat or no answer. */
int tg_gui_session_contact_get(unsigned long peer_index, char *first,
                               unsigned long first_size, char *last,
                               unsigned long last_size, FILE *stream);
/* That person put in the contacts under this name (Latin-1; renamed when
   already there; share_phone: they see this account's number), or taken
   out when first is 0. 0 = done, 1 = refused (Telegram's word in why),
   2 = failed. */
int tg_gui_session_contact_set(unsigned long peer_index, const char *first,
                               const char *last, int share_phone, char *why,
                               unsigned long why_size, FILE *stream);

/* The messages tg_gui_session_send sends from now on reach the others
   without a sound (1), or with it again (0): set it around a send. */
void tg_gui_session_send_silent(int on);
/* The messages tg_gui_session_send sends from now on wait on Telegram until
   `when` (its clock, from tg_gui_session_later_when), or go at once (0). */
void tg_gui_session_send_at(unsigned long when);
/* The part of the answered message that the replies tg_gui_session_send
   sends from now on quote (Latin-1, as the window shows it), 0 = none: set
   it around a reply. When Telegram does not find it in that message the
   reply goes without it, and tg_gui_session_send_quote_dropped() says so
   once. */
void tg_gui_session_send_quote(const char *latin1);
int tg_gui_session_send_quote_dropped(void);
/* A time typed for a message that waits: "21:30" (today, or tomorrow once
   passed), "28/11 21:30" or "28/11/2026 21:30". 1 = read and within a year
   from now (*when on Telegram's clock, `shown` "28/11 21:30"), 0 = not a
   time, -1 = passed or more than a year away. */
int tg_gui_session_later_when(const char *typed, unsigned long *when,
                              char *shown, unsigned long size);
/* An hour from now as "21:30": what the time box starts with. */
void tg_gui_session_later_suggest(char *out, unsigned long size);
/* The open chat's scheduled messages as menu lines ("28/11 21:30 words"),
   soonest first: the count, or -1. Then one of them, by its place in that
   list, sent at once (send_now) or deleted: 0 = done. */
int tg_gui_session_later_list(char *items, unsigned long item_len, int max,
                              FILE *stream);
int tg_gui_session_later_act(int index, int send_now, FILE *stream);

/* The user is writing in the open chat: the others are told ("is
   typing..."), once every few seconds while the composer's text keeps
   changing. Call it from the poll while the composer holds text; it sends
   one small request when one is due and does nothing otherwise. Not in
   Saved Messages. 1 = one was sent. */
int tg_gui_session_typing_step(FILE *stream);

/* The chat list with (1) or without (0) each chat's newest message under
   its name. Without, nothing of it is kept, in memory or in
   data/telegram-last.txt. Call it before the session opens for a start
   without them, or at any time. */
void tg_gui_session_set_previews(int on);

/* The open chat is in front of the user and shows its newest message: mark
   what it shows as read on Telegram, unless this visit already has. Call
   it from the idle path while that holds; it sends one small request per
   new message. 1 = the chat list changed. */
int tg_gui_session_read_step(FILE *stream);

/* The open chat's pinned messages, shown one at a time on the bar under
   the header (state->pinned_*). _step asks Telegram for them when that is
   due, a chat just opened or a pin changed: call it from the idle path;
   1 = the bar changed. _next moves the bar to the message pinned before
   the one shown, round to the latest again; 1 = it changed. */
int tg_gui_session_pinned_step(FILE *stream);
/* The mutes of the chats in the list are learnt in the background, since
   the list is not read from Telegram at every start: one chat a call when
   one is still unknown, a few seconds apart (account.getNotifySettings).
   The window calls it from its idle path; 1 = a row's mark changed. */
int tg_gui_session_mutes_step(FILE *stream);
int tg_gui_session_pinned_next(void);
/* Whether a message of the open chat is among the pinned ones held, and
   Pin (1) / Unpin (0) sent to Telegram for it: 0 = done, 1 = Telegram
   refused (emsg, when given, takes its reason), 2 = failed. In a group
   or a channel the pin is for everyone and notifies nobody; in a private
   chat it is this account's alone. */
int tg_gui_session_message_pinned(unsigned long message_id);
int tg_gui_session_pin_message(unsigned long message_id, int pin, char *emsg,
                               unsigned long emsg_size, FILE *stream);
/* The same with a choice. wide = 1 is the louder way to pin: in a private
   chat the other person sees the pin too, in a group or a channel the
   members are notified. wide = 0 is what tg_gui_session_pin_message does. */
int tg_gui_session_pin_message_as(unsigned long message_id, int pin,
                                  int wide, char *emsg,
                                  unsigned long emsg_size, FILE *stream);

/* Whether Telegram holds the chat at this 1-based cache index muted right
   now (1), not (0), or nobody knows (-1); and Mute (muted = 1, for good)
   or Unmute (0) sent to Telegram for it, which every device follows:
   0 = done, 2 = failed. */
int tg_gui_session_chat_muted(unsigned long peer_index, FILE *stream);
int tg_gui_session_set_muted(unsigned long peer_index, int muted,
                             FILE *stream);
/* Mute for a while: `seconds` from now by Telegram's clock, after which
   the chat rings again by itself. 0 = done, 2 = failed. */
int tg_gui_session_mute_for(unsigned long peer_index, unsigned long seconds,
                            FILE *stream);

/* What leaving a chat means for it: 0 a private chat, 1 a basic group, 2 a
   channel or a supergroup, -1 unknown. */
int tg_gui_session_chat_kind(unsigned long peer_index);

/* Takes the chat off the account on Telegram: leaves a group or a channel,
   deletes a private chat's (and a basic group's) history for this account;
   with `both`, a private chat's history goes for the other person too.
   The chat then leaves the list here. 0 = done, 2 = failed. */
int tg_gui_session_leave_chat(unsigned long peer_index, int both,
                              FILE *stream);

/* 1 when the chat with this peer id is pinned on Telegram (as last read). */
int tg_gui_session_chat_pinned(unsigned long peer_id_hi,
                               unsigned long peer_id_lo);

/* Pins (pinned = 1) or unpins the chat at this 1-based cache index on
   Telegram, reads the pins again and redraws the list. 0 = done, 1 =
   Telegram refused it (too many pinned chats), 2 = failed. */
int tg_gui_session_set_pinned(unsigned long peer_index, int pinned,
                              FILE *stream);

/* The pinned sidebar row src_row dropped at the place of the pinned row
   dst_row: the pins take the new order and the list is drawn with it.
   0 = moved, 1 = nothing to move, 2 = cannot be moved. Then
   tg_gui_session_send_pins tells Telegram (messages.reorderPinnedDialogs);
   refused, the old order comes back: 0 = sent, 2 = failed. */
int tg_gui_session_move_pin(int src_row, int dst_row);
int tg_gui_session_send_pins(FILE *stream);

/* Sends `text` to the open chat and echoes it into the transcript. When
   reply_to_msg_id != 0 the message is sent as a reply to that message id.
   Returns 0 on success, non-zero on failure or when no chat is open. */
/* Where Telegram put the login code, for the code screen to say out loud:
   it only sends an SMS when no other device is signed in, otherwise the code
   arrives as a message inside Telegram, and a user watching an empty inbox
   concludes this client is broken. Short enough for the status line. Valid
   after a successful send_code. */
const char *tg_mtproto_sent_code_hint(void);

/* Digits Telegram says the code has, 0 when it did not say. */
unsigned long tg_mtproto_sent_code_length(void);

/* The other route Telegram offers when the code does not arrive ("by SMS",
   "by phone call", ...), from next_type; 0 when it offered none. */
const char *tg_mtproto_sent_code_next_route(void);

/* Seconds before Telegram accepts a resend (its timeout), 0 when it may be
   asked now. */
unsigned long tg_mtproto_sent_code_resend_wait(void);

/* Why Telegram refused the last message sent from here: its own error
   text ("USER_BANNED_IN_CHANNEL"), or "" when the message went or no
   answer came at all. */
const char *tg_gui_session_send_refusal(void);

int tg_gui_session_send(const char *text, unsigned long reply_to_msg_id,
                        FILE *stream);
/* Set before each part while a long composer text goes as several
   messages, 1 while more parts follow: the names picked from the "@" list
   then wait for the last part instead of being forgotten after the first. */
void tg_gui_session_send_more(int more);
/* Online while the window is in front: 1 marks the account online
   (account.updateStatus), 0 offline. Called at quiet moments; a request
   goes only when the wish changes or an online status is due again (every
   three minutes), so it is cheap to call often. 0 = nothing to do or done,
   2 = not taken. tg_gui_session_presence_online says whether the last one
   that went marked the account online. Telegram sends "is typing" only to
   an online account. */
int tg_gui_session_presence(int online, FILE *stream);
int tg_gui_session_presence_online(void);

/* Forwards one server-backed message from the open chat to a destination peer.
   TG_GUI_SAVED_PEER_INDEX selects Saved Messages. */
int tg_gui_session_forward(unsigned long message_id,
                           unsigned long destination_peer_index,
                           FILE *stream);

/* Public index of the peer held open by the live session, including the
   TG_GUI_SAVED_PEER_INDEX sentinel for Saved Messages. Zero means none. */
unsigned long tg_gui_session_current_peer_index(void);

/* One-line reason for the last interactive action failure (RPC name or
   transport reason). Empty after a successful query. Borrowed, do not free. */
const char *tg_gui_session_last_action_error(void);

/* Edits an own message (messages.editMessage) to `text`, and on success updates
   the on-screen bubble in place. Returns 0 ok, non-zero on failure / no chat. */
/* Reacts with codepoint `reaction_cp`; choosing the user's own reaction
   again takes it back. */
int tg_gui_session_react(unsigned long message_id, unsigned long reaction_cp,
                          FILE *stream);

/* The reactions the open chat allows: all in private chats, the group's or
   channel's own list asked once per chat and session. Returns 0 when known
   (or all), non-zero when the question failed (then all, not kept). */
int tg_gui_session_allowed_reactions(tg_reactions_allowed *out, FILE *stream);

int tg_gui_session_edit(const char *text, unsigned long message_id,
                        FILE *stream);

/* An edit begins: the message is read once more from Telegram, and the
   people it names by name (who has no username) are given to the composer,
   so that the edit sends their names again as theirs. How many, -1 when it
   could not be read (the edit then goes on without them). */
int tg_gui_session_edit_begin(unsigned long message_id, FILE *stream);

/* Deletes a message for everyone (messages./channels.deleteMessages by peer
   type), and on success removes it from the transcript. Returns 0 ok. */
int tg_gui_session_delete(unsigned long message_id, FILE *stream);

/* Several messages of the open chat at once, in one request each way:
   deleted for everyone (revoke) or for this account only, and gone from
   the transcript (0 = done, 2 = failed); forwarded to the chat at that
   cache index, in the order given (as tg_gui_session_forward). */
int tg_gui_session_delete_list(const unsigned long *message_ids, int count,
                               int revoke, FILE *stream);
int tg_gui_session_forward_list(const unsigned long *message_ids, int count,
                                unsigned long destination_peer_index,
                                FILE *stream);

/* Hides someone else's message in the open group or channel: it leaves the
   transcript and stays out on every reload (data/telegram-hidden-msgs.txt).
   In a basic group Telegram also deletes it for oneself, so it goes from
   one's other devices too. Returns 0 ok, 2 when no group is open or the
   list could not be saved. */
int tg_gui_session_hide(unsigned long message_id, FILE *stream);

/* How many messages of a chat are hidden, and bringing them back (returns
   how many there were). The caller reopens the chat to show them. */
unsigned long tg_gui_session_hidden_count(unsigned long peer_id_hi,
                                          unsigned long peer_id_lo);
unsigned long tg_gui_session_show_hidden(unsigned long peer_id_hi,
                                         unsigned long peer_id_lo);

/* Fills up to `max` entries for the composer's "@" popup (`item_size`
   bytes apart in `items`): the people of the open GROUP whose username or
   name begins with `prefix` (empty = the first ones), each as
   "Name @username" or the half there is. The people are who wrote the
   messages loaded, the group's recent members (supergroups, asked once)
   and, when nobody known matches three letters or more, who Telegram finds
   among the members. Returns the count; 0 when no group is open or nothing
   matches. */
int tg_gui_session_mention_candidates(const char *prefix, char *items,
                                      unsigned long item_size, int max,
                                      FILE *stream);

/* What the composer takes in place of the "@..." being typed when entry
   `index` of the last list is picked: "@username", or the first name of
   someone who has none (the message sent then says whose name it is).
   1 = `insert` holds it. */
int tg_gui_session_mention_pick(int index, char *insert, unsigned long size);

/* The composer was emptied: the names picked for it are let go of, so the
   same word in a later message is not a mention. */
void tg_gui_session_mentions_forget(void);

/* Polls. A message that carries one shows it written out; these are for
   its menu. poll_state: 1 = the poll is held, with what it is.
   poll_choices: its answers as the menu lists them (`item_size` bytes
   apart), with a mark each where several may be chosen (`mask` says which
   are); returns how many. poll_vote: votes the answers in `mask` (none
   takes the vote back) on that message of the open chat; 0 = done and
   shown, 1 = Telegram refused (emsg says why), 2 = failed. `names` of
   poll_state: the votes are public and there are some to name; Telegram
   names them to who voted, to who made the poll, and to everyone once
   it is closed. */
int tg_gui_session_poll_state(unsigned long poll_id_hi,
                              unsigned long poll_id_lo, int *closed,
                              int *voted, int *multiple, int *quiz,
                              int *names);
int tg_gui_session_poll_choices(unsigned long poll_id_hi,
                                unsigned long poll_id_lo, unsigned long mask,
                                int *multiple, char *items,
                                unsigned long item_size, int max);
int tg_gui_session_poll_vote(unsigned long message_id,
                             unsigned long poll_id_hi,
                             unsigned long poll_id_lo, unsigned long mask,
                             char *emsg, unsigned long emsg_size,
                             FILE *stream);
/* Opens a private chat with who wrote a message of the open group: the
   chat joins the list when it was not there, and opens. 0 = opened,
   1 = Telegram refused (emsg says why), 2 = failed, 3 = there is nobody
   to write to (an account deleted, a sender that is not a person). */
int tg_gui_session_message_sender(unsigned long message_id, char *emsg,
                                  unsigned long emsg_size, FILE *stream);
/* Who voted in the poll of a message of the open chat, where the votes
   are public: the question, then each answer with the names of who chose
   it, as text in the display's characters with lines no longer than
   `width`. 0 = `out` holds it, 1 = Telegram refused (emsg says why),
   2 = failed. */
int tg_gui_session_poll_voters(unsigned long message_id,
                               unsigned long poll_id_hi,
                               unsigned long poll_id_lo, unsigned long width,
                               char *out, unsigned long size, char *emsg,
                               unsigned long emsg_size, FILE *stream);
/* 0.9: who reacted to a message of the open chat, where Telegram names
   them: a line a reaction, its emoji then the names, as text in the
   display's characters with lines no longer than `width`. 0 = `out`
   holds it, 1 = Telegram refused (emsg says why), 2 = failed. */
int tg_gui_session_reactors(unsigned long message_id, unsigned long width,
                            char *out, unsigned long size, char *emsg,
                            unsigned long emsg_size, FILE *stream);
/* Stops the poll of a message of the open chat, for good: nobody votes
   after that, and the message shows the final results. 0 = done,
   1 = Telegram refused (emsg says why), 2 = failed. */
int tg_gui_session_poll_stop(unsigned long message_id,
                             unsigned long poll_id_hi,
                             unsigned long poll_id_lo, char *emsg,
                             unsigned long emsg_size, FILE *stream);
/* Makes a poll in the open chat. `kind` is made of the
   TG_MTPROTO_POLL_NEW_ bits: several answers allowed, public votes, a
   quiz; a quiz has `correct`, its right answer (0 = the first), and may
   have `solution`, the explanation shown after an answer. question,
   answers and solution come as the composer holds text; `count` answers,
   2 to 10, none empty. 0 = sent (it shows with the chat's next poll),
   1 = Telegram refused (emsg says why), 2 = failed, 3 = the texts are
   missing or too long, or the kind makes no sense. */
int tg_gui_session_poll_create(const char *question,
                               const char *const *answers, int count,
                               unsigned int kind, int correct,
                               const char *solution, char *emsg,
                               unsigned long emsg_size, FILE *stream);

/* Fetches the file `file_name`, `size` bytes long (0 = any small one),
   that the public channel `channel` posted, into `out_path`, and keeps it
   only when its SHA-256 is `sha256_hex` (64 lowercase hex digits): the
   WEBP datatype offered where a system has none. An empty channel name
   stands for this account's Saved Messages. Blocking, for a small file.
   0 = the file is there and is the one expected, 1 = Telegram refused
   (emsg says why), 2 = failed, 3 = the channel or the file was not found,
   4 = what came is not the file expected (removed). */
int tg_gui_session_fetch_channel_file(const char *channel,
                                      const char *file_name,
                                      unsigned long size,
                                      const char *sha256_hex,
                                      const char *out_path, char *emsg,
                                      unsigned long emsg_size, FILE *stream);

/* One file a channel posted and the place it goes to in the system. */
typedef struct tg_gui_channel_install {
    const char *file_name;  /* as the channel posted it */
    unsigned long size;     /* its bytes, 0 = any small one */
    const char *sha256_hex; /* 64 lowercase hex digits */
    const char *staging;    /* where it is fetched to and checked */
    const char *target;     /* its place: never over a file already there */
} tg_gui_channel_install;
#define TG_GUI_INSTALL_MAX 4U
#define TG_GUI_INSTALL_EXISTS 5 /* a file is already there: nothing done */
#define TG_GUI_INSTALL_WRITE 6  /* a file could not be written */
/* Fetches `count` files from the channel and puts each into its place: all
   of them or none, and never over a file already there. 0 = all in place;
   1 to 4 as tg_gui_session_fetch_channel_file() says; the two reasons
   above come with the path in emsg. Blocking. */
int tg_gui_session_install_channel_files(const char *channel,
                                         const tg_gui_channel_install *items,
                                         unsigned int count, char *emsg,
                                         unsigned long emsg_size,
                                         FILE *stream);

/* Searches Telegram for `query` (contacts.search), adds the first openable
   result to the peer cache and opens it. Small reply, MorphOS-safe. Returns 0 =
   opened, 1 = no result / network issue, 2 = bad args. */
int tg_gui_session_search_open(const char *query, FILE *stream);

/* Online search, two stages: first the account's OWN dialogs (paged like
   Reload into a throwaway cache; finds hidden chats and private groups that
   have no public username), then -- only on zero matches -- the global
   contacts.search. KEEPS the openable results (does not open or touch the
   real cache) so the window can show a picker. Returns the openable count
   (>= 0), -1 on failure. */
int tg_gui_session_search_run(const char *query, FILE *stream);
/* Count / display name of the last search's openable results (0-based). */
/* One's own names and bio (Latin-1): read (0 = done), and changed, the
   fields given only (0 = left as it is): 0 = done, 3 = the bio is too
   long, otherwise failed. */
int tg_gui_session_profile(char *first, unsigned long first_size, char *last,
                           unsigned long last_size, char *about,
                           unsigned long about_size, FILE *stream);
int tg_gui_session_set_profile(const char *first, const char *last,
                               const char *about, FILE *stream);
/* The account's contacts, by name, in the online picker's place: the
   count (then tg_gui_session_search_name / _open_result as for a search),
   or -1. */
int tg_gui_session_contacts_run(FILE *stream);
unsigned long tg_gui_session_contacts_total(void);
/* 0.9: the members of the group or channel at a cache index, filtered
   by TG_MTPROTO_MEMBERS_* (query: a name, Latin-1), and the groups in
   common with the person of a chat, both in the online picker's place.
   The rows, -1 when Telegram could not be asked, -2 when it refused (its
   reason in why). How many in all: tg_gui_session_contacts_total(). */
int tg_gui_session_members_run(unsigned long peer_index, int filter,
                               const char *query_latin1, char *why,
                               unsigned long why_size, FILE *stream);
int tg_gui_session_common_run(unsigned long peer_index, char *why,
                              unsigned long why_size, FILE *stream);
/* 0.9: a group's or channel's name, description and picture. can_edit:
   1 (a group) or 2 (a channel) when this account may change them, as the
   chat list said, 3 or 4 when that was never read (edit_check asks
   Telegram: 1 may, 0 not, -1 no answer), and the whole name (Latin-1)
   when title is given. about:
   the description now (Latin-1), 0 = read. edit: what 1 the name, 2 the
   description (empty takes it away), 3 the picture taken away; 0 done,
   -1 no answer, -2 refused (why). photo: a JPEG or PNG becomes the
   picture, blocking; 0 done, 2 too big, 3 unreadable, 7 not a picture,
   1 failed (reasons via tg_gui_session_last_transfer_error). */
int tg_gui_session_chat_can_edit(unsigned long peer_index, char *title,
                                 unsigned long title_size);
int tg_gui_session_chat_edit_check(unsigned long peer_index, FILE *stream);
/* 0.9 step 4: a group's or channel's settings, read from Telegram (0 =
   read, -1 = no answer) and kept for tg_gui_session_chat_settings_now,
   the title of its linked chat, the groups a channel may discuss in, and
   one setting changed (see tg_gui_session_chat_settings_set in
   tg_mtproto_probe.c for what value and text carry). */
#define TG_GUI_SET_RIGHTS 1
#define TG_GUI_SET_SLOW 2
#define TG_GUI_SET_TTL 3
#define TG_GUI_SET_REACTIONS 4
#define TG_GUI_SET_USERNAME 5
#define TG_GUI_SET_SIGNATURES 6
#define TG_GUI_SET_DISCUSSION 7
int tg_gui_session_chat_settings_read(unsigned long peer_index, FILE *stream);
/* 1.0 step 6: a supergroup's or channel's look, as the last settings read
   found it; the colours offered for a name (profile 0) or a profile, read
   once a session (how many, -1 no answer) and the k-th; two lists of
   custom emoji, the statuses a channel may wear (list 0) and the patterns
   behind a colour (list 1): how many, the k-th's name (Latin-1, "" when it
   has none to give) and which one an emoji is (-1 none); the account's
   emoji packs and the k-th's title (UTF-8). chat_look_set changes one
   piece: a colour (a = its id, -1 the default; b = the pattern, the k-th
   of list 1, -1 none, -2 the one it has), the status (a = the k-th of
   list 0, -1 none), the wallpaper (a = an
   RGB colour, -1 none), a pack (text = a name or link, else a = the k-th
   of the account's emoji or sticker packs, -1 none): 0 done, -1 no
   answer, -2 refused (why). chat_wallpaper_picture: a JPEG or PNG as the
   wallpaper, blocking, answers as tg_gui_session_chat_photo. */
#define TG_GUI_LOOK_NAME_COLOR 1
#define TG_GUI_LOOK_PROFILE_COLOR 2
#define TG_GUI_LOOK_STATUS 3
#define TG_GUI_LOOK_WALLPAPER 4
#define TG_GUI_LOOK_EMOJI_PACK 5
#define TG_GUI_LOOK_STICKER_PACK 6
struct tg_mtproto_chat_look;
struct tg_mtproto_look_color;
const struct tg_mtproto_chat_look *tg_gui_session_chat_look(void);
int tg_gui_session_look_colors(int profile, FILE *stream);
const struct tg_mtproto_look_color *tg_gui_session_look_color(int profile,
                                                              int k);
#define TG_GUI_LOOK_LIST_STATUSES 0
#define TG_GUI_LOOK_LIST_PATTERNS 1
int tg_gui_session_look_emoji(int list, FILE *stream);
void tg_gui_session_look_emoji_name(int list, int k, char *out,
                                    unsigned long size);
const char *tg_gui_session_look_emoji_alt(int list, int k);
int tg_gui_session_look_emoji_find(int list, unsigned long id_hi,
                                   unsigned long id_lo);
int tg_gui_session_look_emoji_sets(FILE *stream);
void tg_gui_session_look_emoji_set_title(int k, char *out,
                                         unsigned long size);
int tg_gui_session_chat_look_set(unsigned long peer_index, int what, long a,
                                 long b, const char *text, char *why,
                                 unsigned long why_size, FILE *stream);
int tg_gui_session_chat_wallpaper_picture(unsigned long peer_index,
                                          const char *path, FILE *stream);
struct tg_mtproto_chat_settings;
const struct tg_mtproto_chat_settings *tg_gui_session_chat_settings_now(void);
const char *tg_gui_session_chat_linked_title(void);
int tg_gui_session_discussion_groups(char *why, unsigned long why_size,
                                     FILE *stream);
const char *tg_gui_session_discussion_title(int k);
int tg_gui_session_discussion_current(void);
/* 0.9 step 5: invite links and join requests */
#define TG_GUI_INVITE_LIST 1
#define TG_GUI_INVITE_NEW 2
#define TG_GUI_INVITE_REVOKE 3
#define TG_GUI_INVITE_ACCEPT_ALL 4
#define TG_GUI_INVITE_DECLINE_ALL 5
struct tg_mtproto_invite;
int tg_gui_session_invite_act(unsigned long peer_index, int what, int k,
                              unsigned long seconds, unsigned long limit,
                              int request, char *why, unsigned long why_size,
                              FILE *stream);
/* 0.9 step 6: recent actions (the admin log) of a supergroup or channel */
struct tg_mtproto_admin_event;
int tg_gui_session_chat_admin_log(unsigned long peer_index);
int tg_gui_session_admin_log_run(unsigned long peer_index,
                                 unsigned long filter,
                                 const char *query_latin1,
                                 unsigned long before_hi,
                                 unsigned long before_lo, char *why,
                                 unsigned long why_size, FILE *stream);
/* 0.9 step 7: a new supergroup (broadcast 0) or channel (1), opened as
   the chat in front (0; 1 = made, not opened; -1 no answer; -2 refused,
   the reason in why); the person of row ci of the address book into a
   group or channel (0 added, 3 their privacy keeps them out, -1, -2). */
int tg_gui_session_chat_create(int broadcast, const char *title_latin1,
                               const char *about_latin1, char *why,
                               unsigned long why_size, FILE *stream);
int tg_gui_session_chat_add_member(unsigned long peer_index, int ci,
                                   char *why, unsigned long why_size,
                                   FILE *stream);

/* 0.9 step 8: privacy. Keys 0..TG_GUI_PRIVACY_KEYS-1 are, in order, the
   phone number, found by the number, last seen, profile photo, about,
   birthday, forwards, calls, peer-to-peer calls, invitations, voice
   messages. read/set/add answer 0 done, -1 no answer, -2 refused (the
   reason in why); add also 4, no room. */
#define TG_GUI_PRIVACY_KEYS 11
#define TG_GUI_BLOCKED_MAX 50
#define TG_GUI_WEBSITES_MAX 12
struct tg_mtproto_privacy;
struct tg_mtproto_web_site;
int tg_gui_session_privacy_read(int k, char *why, unsigned long why_size,
                                FILE *stream);
const struct tg_mtproto_privacy *tg_gui_session_privacy(int k);
const char *tg_gui_session_privacy_who(int allow, int i);
int tg_gui_session_privacy_set(int k, int base, int clear, char *why,
                               unsigned long why_size, FILE *stream);
int tg_gui_session_privacy_add(int k, int allow, int ci, char *why,
                               unsigned long why_size, FILE *stream);
long tg_gui_session_account_ttl(unsigned long days, char *why,
                                unsigned long why_size, FILE *stream);
int tg_gui_session_blocked_run(char *why, unsigned long why_size,
                               FILE *stream);
const char *tg_gui_session_blocked_name(int k);
unsigned long tg_gui_session_blocked_total(void);
int tg_gui_session_unblock(int k, char *why, unsigned long why_size,
                           FILE *stream);
int tg_gui_session_websites(int what, int k, char *why,
                            unsigned long why_size, FILE *stream);
const struct tg_mtproto_web_site *tg_gui_session_website(int k);

/* 0.9 step 9: the two-step password. read: 0 read, -1 no answer, -2
   refused. change: 0 done, 1 the current password wrong, 2 done but the
   recovery email waits for its code, 3 an algorithm this version does
   not know, -1, -2 as above. confirm: 0 confirmed, 1 a wrong code. */
struct tg_mtproto_password_more;
int tg_gui_session_password_read(char *why, unsigned long why_size,
                                 FILE *stream);
const struct tg_mtproto_password_more *tg_gui_session_password(void);
int tg_gui_session_password_change(const char *current, const char *fresh,
                                   const char *hint, const char *email,
                                   char *why, unsigned long why_size,
                                   FILE *stream);
int tg_gui_session_password_confirm(const char *code, char *why,
                                    unsigned long why_size, FILE *stream);

/* 0.9 step 9: the passcode asked for at start (a lock, not encryption):
   data/telegram-passcode.txt keeps a salt and a slow hash of it. set: 0
   done (code 0 or "" takes it away), -1 not written. check: 1 right. */
void tg_gui_passcode_path(const char *path);
int tg_gui_passcode_is_set(void);
int tg_gui_passcode_check(const char *code);
int tg_gui_passcode_set(const char *code);
const struct tg_mtproto_admin_event *tg_gui_session_admin_event(int k);
int tg_gui_session_admin_log_partial(unsigned long *stop_hi,
                                     unsigned long *stop_lo);
const char *tg_gui_session_admin_name(unsigned long hi, unsigned long lo);

const struct tg_mtproto_invite *tg_gui_session_invite(int k);
unsigned long tg_gui_session_invites_total(void);
void tg_gui_session_when_text(unsigned long server, char *out);
int tg_gui_session_chat_settings_set(unsigned long peer_index, int what,
                                     unsigned long value, const char *text,
                                     const tg_reactions_allowed *reactions,
                                     char *why, unsigned long why_size,
                                     FILE *stream);
int tg_gui_session_chat_photo_before(unsigned long peer_index, char *why,
                                     unsigned long why_size, FILE *stream);
int tg_gui_session_chat_about(unsigned long peer_index, char *about,
                              unsigned long about_size, FILE *stream);
int tg_gui_session_chat_edit(unsigned long peer_index, int what,
                             const char *text_latin1, char *why,
                             unsigned long why_size, FILE *stream);
int tg_gui_session_chat_photo(unsigned long peer_index, const char *path,
                              FILE *stream);
/* 0.9 step 10: one's own profile beyond names and bio (read with
   tg_gui_session_profile), one field changed, a new picture. */
const struct tg_mtproto_profile_more *tg_gui_session_profile_more(void);
#define TG_GUI_PROFILE_USERNAME 1
#define TG_GUI_PROFILE_BIRTHDAY 2
#define TG_GUI_PROFILE_CHANNEL 3
#define TG_GUI_PROFILE_COLOR 4
int tg_gui_session_profile_change(int what, unsigned long a, int b, int c,
                                  const char *text, char *why,
                                  unsigned long why_size, FILE *stream);
int tg_gui_session_profile_photo(const char *path, FILE *stream);
/* 0.9: the role of the k-th row of a members list (owner, admin,
   restricted, removed), Latin-1; "" for a plain member or another list. */
const char *tg_gui_session_search_role(int k);
/* 0.9: a member's rights, for the rows of a members list. What this
   account may do to the k-th row's person (TG_GUI_MEMBER_* or'd, 0 when
   nothing): */
#define TG_GUI_MEMBER_REMOVE 1    /* out of the group */
#define TG_GUI_MEMBER_BAN 2       /* out for a time */
#define TG_GUI_MEMBER_RESTRICT 4  /* may send less, for a time */
#define TG_GUI_MEMBER_UNBAN 8     /* let back in, restriction lifted */
#define TG_GUI_MEMBER_PROMOTE 16  /* made admin, or an admin's rights */
#define TG_GUI_MEMBER_DISMISS 32  /* an admin no more */
#define TG_GUI_MEMBER_ACCEPT 64   /* a join request let in */
#define TG_GUI_MEMBER_DECLINE 128 /* a join request turned away */
int tg_gui_session_member_can(int k);
/* 1 when the list is of a channel, 0 of a group. */
int tg_gui_session_members_broadcast(void);
/* This account's own admin rights there (TG_MTPROTO_ADMIN_*, all for the
   owner). */
unsigned long tg_gui_session_members_my_rights(void);
/* The k-th row's rights read again from Telegram, and an admin's title
   (Latin-1). 0 = read. */
int tg_gui_session_member_rights(int k, unsigned long *rights,
                                 char *rank_latin1, unsigned long rank_size,
                                 FILE *stream);
/* Do one TG_GUI_MEMBER_* to the k-th row's person: rights for a
   restriction (TG_MTPROTO_BAN_*) or an admin (TG_MTPROTO_ADMIN_*), how
   many seconds a ban or restriction lasts (0 = for ever), an admin's
   title. 0 = done, -1 no answer, -2 refused (why). */
int tg_gui_session_member_act(int k, int what, unsigned long rights,
                              unsigned long seconds, const char *rank_latin1,
                              char *why, unsigned long why_size,
                              FILE *stream);
int tg_gui_session_search_count(void);
const char *tg_gui_session_search_name(int index);
/* The peer of the index-th result, for its picture: 0 = given. */
int tg_gui_session_search_peer(int index, unsigned long *id_hi,
                               unsigned long *id_lo);
/* Open the index-th openable result of the last search. 0 = opened. */
int tg_gui_session_search_open_result(int index, FILE *stream);
/* Add an online-picker result to the real cache without opening or unhiding it.
   Returns its public peer-cache index through peer_index. */
int tg_gui_session_search_cache_result(int index, unsigned long *peer_index,
                                       FILE *stream);

/* Rebuild the sidebar from the cached chat list (no network) -- restores the
   real list after cancelling the search picker. */
void tg_gui_session_refresh_chats(void);

/* Project all cached chats for the instant local filter. Hidden rows are
   included with a visible marker; the normal sidebar projection omits them. */
void tg_gui_session_show_filterable_chats(void);

/* Explicitly opening a cached row removes its hidden marker. Non-hidden rows
   are a no-op. Returns 0 on success. */
int tg_gui_session_unhide_chat(unsigned long peer_index, FILE *stream);

/* Hide the chat at `peer_index` from the sidebar while retaining it in the
   peer cache for instant local search. Returns 0 on success. */
int tg_gui_session_remove_chat(unsigned long peer_index, FILE *stream);

/* Menu "Reload chat list": re-page the dialog list from the server (additive,
   honours hidden chats, reprojects the sidebar). 0 ok, 2 no session,
   3 unsupported on this platform (MorphOS: getDialogs freeze). */
int tg_gui_session_reload_chat_list(FILE *stream);

/* Move the chat at peer-cache public index src_index to dst_index, persist the
   new order, reproject the sidebar, and keep the open chat selected. No network
   fetch. Returns 0 on success, non-zero otherwise. */
int tg_gui_session_reorder_chat(unsigned long src_index, unsigned long dst_index,
                                FILE *stream);

/* Persist the sidebar unread badges (cleared on open, incremented live) to the
   chat cache so they survive a restart. Writes only when a count changed. */
void tg_gui_session_persist_unread(void);

/* 1 while a live session is held (so the window can enable composing). */
int tg_gui_session_is_open(void);

/* Server Unix time for Telegram's mute_until. With no open session, uses
   time(0). Local cooldowns keep their own clock so a corrected offset cannot
   shorten a chat's quiet spell. */
unsigned long tg_gui_session_server_time(void);

/* Now, in the frame message times are shown in: the wall clock, or the
   server's time in the Locale zone when the wall clock was never set. The
   transcript's day lines call today and yesterday by it. */
unsigned long tg_gui_session_display_now(void);

/* The datacenter whose first contact the open chat's avatar is waiting for,
   or 0. That contact is a key exchange (about a minute on a 14 MHz 68030),
   so open_chat leaves it for the window: once the window has painted, it
   says on the status line what is coming and calls the runner below, which
   blocks for the exchange and fetches the avatar. 0 while a transfer runs. */
unsigned long tg_gui_session_deferred_contact(void);
void tg_gui_session_run_deferred_contact(FILE *stream);

/* The avatar of one chat in the list per call, for chats never opened: only
   an open chat fetched its picture, so their rows kept the blurred stripped
   thumb. Takes the first of the most recent rows with no JPEG on disk and no
   try this session, on the home datacenter or on the one the file channel
   already points at. quick = the window is fetching them one after the
   other (a machine and a link that do one in a blink): then a picture on
   another datacenter is fetched too, moving the file channel there when no
   photo is being fetched through it, and paying the first contact with
   that datacenter once (never on a 68k, where it takes a minute). The
   window calls it on quiet turns; 1 when it tried one, 0 when nothing is
   left to do now. */
int tg_gui_session_prefetch_list_avatar(int quick, FILE *stream);

/* Closes the held connection and unbinds the notification queue. */
void tg_gui_session_close(void);

/* --- First-login flow (no saved session) -------------------------------- *
 * When there is no telegram-auth.bin yet, the window drives a phone -> code
 * -> (optional) 2FA login through these calls, each a single blocking network
 * round-trip the window wraps with a "Connessione..." status. They reuse the
 * console wizard's headless backend (auth.sendCode / auth.signIn / SRP
 * checkPassword) and persist telegram-auth.bin on success. */

/* Result codes for the step calls below. */
#define TG_GUI_LOGIN_OK           0 /* step accepted; advance */
#define TG_GUI_LOGIN_NEED_2FA     1 /* code accepted, a 2FA password is required */
#define TG_GUI_LOGIN_BAD_CODE     2 /* the login code was rejected -- re-prompt */
#define TG_GUI_LOGIN_BAD_PASSWORD 3 /* the 2FA password was wrong -- re-prompt */
#define TG_GUI_LOGIN_BAD_PHONE    4 /* the number was rejected -- re-prompt */
#define TG_GUI_LOGIN_ERROR        5 /* network/other error -- retry */
#define TG_GUI_LOGIN_CODE_EXPIRED 6 /* the code expired -- ask for a new one */
#define TG_GUI_LOGIN_QR_WAIT      7 /* a QR code is on screen -- ask again soon */
#define TG_GUI_LOGIN_SIGNED_IN    8 /* signed in without a code (a future auth token) */
#define TG_GUI_LOGIN_NO_RECOVERY  9 /* the account has no recovery email */
#define TG_GUI_LOGIN_SIGN_UP     10 /* code right, no account: offer one */
#define TG_GUI_LOGIN_BAD_NAME    11 /* Telegram refused the name */

/* Stores the file paths the login + the eventual session need. Call once before
   entering a login screen (paths must outlive the session). */
void tg_gui_session_login_begin(const char *api_file, const char *auth_file,
                                const char *peer_cache_file);

/* Requests the login code for `phone` (auth.sendCode, handling PHONE_MIGRATE by
   re-deriving the DC). On TG_GUI_LOGIN_OK the next step is the code. */
int tg_gui_session_login_send_code(const char *phone, FILE *stream);

/* Submits the login `code` (auth.signIn). TG_GUI_LOGIN_OK = logged in (call
   activate); TG_GUI_LOGIN_NEED_2FA = ask for the password; TG_GUI_LOGIN_BAD_CODE
   = re-prompt. */
int tg_gui_session_login_sign_in(const char *code, FILE *stream);

/* After TG_GUI_LOGIN_SIGN_UP: the terms of service Telegram sent with
   "no account" (UTF-8, "" when it sent none), the age they ask to confirm
   (0 = none), and auth.signUp with the names typed in the window (Latin-1;
   the last may be empty), then the terms accepted. TG_GUI_LOGIN_OK =
   signed in to the new account (call activate); TG_GUI_LOGIN_BAD_NAME =
   ask the names again; TG_GUI_LOGIN_CODE_EXPIRED = back to the number for
   a new code (the code expired, or the number got an account meanwhile). */
const char *tg_gui_session_login_terms(void);
long tg_gui_session_login_terms_min_age(void);
int tg_gui_session_login_sign_up(const char *first_name,
                                 const char *last_name, FILE *stream);

/* Asks Telegram to send the pending code by its next route (auth.resendCode),
   for a code that never arrived inside the app. TG_GUI_LOGIN_OK = sent again
   (the prompt should say the new route); otherwise last_error says why. */
int tg_gui_session_login_resend_code(FILE *stream);

/* Submits the 2FA `password` (SRP auth.checkPassword). TG_GUI_LOGIN_OK = logged
   in (call activate); TG_GUI_LOGIN_BAD_PASSWORD = re-prompt. */
/* A forgotten cloud password, on the password screen: a code mailed to
   the recovery email (`pattern` says where: OK, NO_RECOVERY, ERROR), then
   that code, which signs in and removes the password (OK, BAD_CODE for a
   wrong or expired code, ERROR). */
int tg_gui_session_login_recovery_request(char *pattern, unsigned long size,
                                          FILE *stream);
int tg_gui_session_login_recover(const char *code, FILE *stream);
int tg_gui_session_login_check_password(const char *password, FILE *stream);

/* Why the last step failed, in words (the GUI has no console: stdout is NIL:
   on a Workbench launch): a short line for the status, and what to do about
   it for the line under the field. Empty strings if none. */
const char *tg_gui_session_login_last_error(void);
const char *tg_gui_session_login_last_hint(void);

/* The number the code was asked for, digits only after a "+", for the field
   when the code has to be asked for again. Empty before send_code. */
const char *tg_gui_session_login_phone(void);

/* After a successful login, brings the window live: refreshes the peer cache,
   opens the session into `state`, sets the title/status and opens the first
   chat, flipping `state->mode` to TG_GUI_MODE_CHAT. Returns 0 on success. */
int tg_gui_session_login_activate(tg_gui_state *state, FILE *stream);

/* Crash-safe diagnostic log to a disk file (tg-gui-debug.log in the CWD), to
   pin down where a hard crash happens. tg_gui_log_enable() turns it on
   (--gui-live-debug); tg_gui_log() writes one flushed line when enabled. */
void tg_gui_log_enable(void);
int tg_gui_log_is_enabled(void);
void tg_gui_log(const char *msg);

/* The text emoticon standing for sheet glyph `index` (":)", "<3", ...), or
   "?" when the table has none. Backends draw it where a glyph cell would be
   too small to read, and the clipboard gets it in place of a pair. */
const char *tg_gui_session_emoji_text(unsigned long index);
/* 1.0: 1 when the AROS package manager installed this Amigram (it lives
   in SYS:Packages): the update and the catalogs come from there. */
int tg_gui_session_update_by_packages(void);

#endif
