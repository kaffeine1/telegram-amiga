/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The front end: the window client's outer layer, the only part that knows a
 * toolkit. One is linked in, chosen at build time (GUI_FRONTEND_SRC in the
 * makefiles): core/tg_gui_window.c, the Intuition/GadTools one, unless told
 * otherwise. The rest of the program calls these functions and nothing else
 * of it. docs/FRONTENDS.md says how to write another.
 */

#ifndef TG_GUI_FRONTEND_H
#define TG_GUI_FRONTEND_H

#include "tg_gui.h"

/* An Amiga system, whichever: there is a RastPort to draw on. */
#if defined(__amigaos3__) || defined(__amigaos4__) || defined(__MORPHOS__) || \
    defined(__AROS__)
#define TG_GUI_AMIGA 1
/* A group or channel, managed: the words and the sums. */
/* What the members may do: a switch for each, and the rights
   (TG_MTPROTO_BAN_...) that go when it is off. The first eight are about
   sending; the last is a forum's alone. */
#define TG_GUI_RIGHTS 12
#define TG_GUI_RIGHTS_SEND 8
extern const unsigned long tg_gui_frontend_rights[TG_GUI_RIGHTS];
const char *tg_gui_frontend_right_name(int k);
/* on[] of the first `count` switches, from the rights lost; and back, the
   rights that have no switch kept as they are in `lost`. */
int tg_gui_frontend_rights_on(unsigned long lost, int count, int *on);
unsigned long tg_gui_frontend_rights_lost(const int *on, int count,
                                          unsigned long lost);
/* A duration of slow mode or auto-delete; 0 = "off". */
void tg_gui_frontend_seconds(char *out, unsigned long size, unsigned long s);
/* What the session answered (rc, and Telegram's reason) to a change of the
   name, the description or the picture, and of a setting. */
void tg_gui_frontend_chat_refusal(char *said, unsigned long size, int rc,
                                  const char *why);
void tg_gui_frontend_setting_refusal(char *said, unsigned long size, int rc,
                                     const char *why);
/* The recent actions: the kinds to choose from, a person's name, and what
   an action was, after the name of who did it. */
#define TG_GUI_LOG_FILTERS 11
struct tg_mtproto_admin_event;
const char *tg_gui_frontend_log_filter(int k, unsigned long *bits);
void tg_gui_frontend_log_name(char *out, unsigned long size,
                              unsigned long hi, unsigned long lo);
void tg_gui_frontend_log_what(char *out, unsigned long size,
                              const struct tg_mtproto_admin_event *e);

#endif

/* ---- What a front end provides ---- */

/* Opens the window on `state`, runs it until the user quits and closes it.
   Returns 0 on a clean exit, non-zero when the window could not open. The
   state is the client's to change. */
int tg_gui_run_window(tg_gui_state *state);

/* A one-shot task the next window runs right after its first paint, before
   its event loop. The live client connects there, so the window (the cached
   chats, "Connecting to Telegram...") is on screen while a link is slow; an
   iconified window that reopens does not run it again. */
void tg_gui_window_set_startup(int (*task)(tg_gui_state *state));
/* For that task: show `text` in the status bar at once. */
void tg_gui_window_startup_status(const char *text);
/* ICONIFY (the launch icon's tooltype, --iconify from a Shell): the first
   window gives way to the AppIcon as soon as its startup task has
   connected. Once, and only with a chat list to go back to: a login, or a
   connection that failed, keeps the window. */
void tg_gui_window_start_iconified(int on);
#if defined(TG_GUI_DEVICES_APART)
/* Before the first file is read, and (leave 1) when the last one is
   written: the front end may have the files somewhere else. */
void tg_gui_frontend_home(int leave);
#endif
/* 0.9 step 12: with --after-update, waits for the Amigram that started
   this one to end. 1 = gone, go on; 0 = the user chose to quit. */
int tg_gui_window_after_update_wait(void);

/* ---- The caches: provided by core/tg_gui_draw.c, or by a front end that
   does its own drawing ---- */

/* Drop the cached avatar pen grid for one peer (after a fresh download) so
   the next repaint rebuilds it from the disk JPEG. */
void tg_gui_window_avatar_invalidate(unsigned long id_hi, unsigned long id_lo);
/* A file of the photo cache was written, or removed. */
void tg_gui_window_photo_cache_file_changed(const char *path);
void tg_gui_window_photo_cache_file_removed(const char *path);
/* Log out: the files of a cache drawer (avatars, photos) removed, the
   drawer itself kept. */
void tg_gui_window_clear_drawer(const char *drawer);
#if defined(TG_GUI_DEVICES_APART)
/* The limit on the disk's pictures is the core's, but only the front end
   knows what it shows. A file of theirs was read to be shown: it is not
   among the oldest any more. */
void tg_gui_window_photo_cache_file_used(const char *path);
/* From the front end: the drawer (photos, avatars) of a file with that name,
   0 = the program gives no such name and it is left alone. */
const char *tg_gui_window_picture_drawer(const char *name);
/* 1 = that picture is in sight, and stays. */
int tg_gui_window_picture_in_sight(const char *name);
#endif

/* ---- What every front end uses (core/tg_gui_frontend.c) ---- */

/* The settings kept in data/, read into `state`: once, at the top of
   tg_gui_run_window. The defaults that depend on the screen are left for
   when there is one (tg_gui_window_resolve_graphics_defaults). */
void tg_gui_frontend_load_prefs(tg_gui_state *state);

/* What a window just opened starts from: no arrow-key focus, the newest
   message in view, nothing being dragged. Before the first paint, at every
   opening. */
void tg_gui_frontend_fresh_state(tg_gui_state *state);

/* Sends state->input to the open chat, in several messages when one does not
   hold it, as a reply when reply_to_id is set. 0 = all sent, and the caller
   empties the composer; otherwise state->status says why and state->input
   keeps what did not go. */
int tg_gui_frontend_send_input(tg_gui_state *state);

/* How a step that takes a while, or needs an answer, reaches the user. */
typedef struct tg_gui_frontend_ui tg_gui_frontend_ui;
struct tg_gui_frontend_ui {
    void *context;
    /* paint the state now: a request to Telegram comes next, or its outcome
       is in state->status */
    void (*show)(tg_gui_frontend_ui *ui, tg_gui_state *state);
    /* A requester with its buttons parted by "|". Returns the button's
       number from 1, 0 for the last of several (Cancel) and when it is
       closed; 1 when there is one button. */
    int (*ask)(tg_gui_frontend_ui *ui, const char *title, const char *text,
               const char *buttons);
};

/* The menu of a message. message_menu fills state's ctx_* fields for
   message mi and returns 1 when it has a menu; tg_gui_context_items then
   lists it. The actions below are its lines; each leaves the outcome in
   state->status. */
int tg_gui_frontend_message_menu(tg_gui_state *state, int mi);
/* The composer answers message mi, or changes it: state->reply_* or
   edit_to_id are set, and state->input for an edit. */
void tg_gui_frontend_reply(tg_gui_state *state, int mi);
void tg_gui_frontend_edit(tg_gui_state *state, int mi);
/* Neither any more; an edit's text leaves state->input too. */
void tg_gui_frontend_compose_cancel(tg_gui_state *state);
/* state->input goes to Telegram as the new text of the message being
   edited. 1 = done, 0 = not taken: the edit stays open. */
int tg_gui_frontend_save_edit(tg_gui_state *state);
void tg_gui_frontend_delete(tg_gui_state *state, int mi,
                            tg_gui_frontend_ui *ui);
/* All those selected (state->pick_mode), and none is any more. */
void tg_gui_frontend_delete_picked(tg_gui_state *state,
                                   tg_gui_frontend_ui *ui);
int tg_gui_frontend_forward_picked(tg_gui_state *state,
                                   unsigned long destination,
                                   const char *name);
#if defined(TG_GUI_DEVICES_APART)
/* The same of the messages with these numbers, oldest first, which need not
   be in the transcript. Deleting them is asked about first: 1 = they are
   gone. */
int tg_gui_frontend_delete_ids(tg_gui_state *state, const unsigned long *ids,
                               int n, tg_gui_frontend_ui *ui);
int tg_gui_frontend_forward_ids(tg_gui_state *state, const unsigned long *ids,
                                int n, unsigned long destination,
                                const char *name);
#endif
/* Pinned when it is not, and the other way round (state->ctx_msg_pinned). */
void tg_gui_frontend_pin(tg_gui_state *state, int mi,
                         tg_gui_frontend_ui *ui);
/* To the chat at that cache index (TG_GUI_SAVED_PEER_INDEX: Saved
   Messages), called `name`. 0 = done. */
int tg_gui_frontend_forward(tg_gui_state *state, unsigned long message_id,
                            unsigned long destination, const char *name);
/* The vote on the message's poll: the answers in `mask`, none takes it
   back. 1 = Telegram took it. */
int tg_gui_frontend_poll_vote(tg_gui_state *state, int mi, unsigned long mask,
                              tg_gui_frontend_ui *ui);
/* No more votes on it, after asking. */
void tg_gui_frontend_poll_stop(tg_gui_state *state, int mi,
                               tg_gui_frontend_ui *ui);
/* The sticker or the GIF received goes again from this account, a copy
   without "Forwarded from". 1 = sent. */
int tg_gui_frontend_resend(tg_gui_state *state, int mi);
/* 1 when the open chat is one with a person, and *name is theirs. */
int tg_gui_frontend_chat_is_private(const tg_gui_state *state,
                                    const char **name);

/* What a chat's menu and its page do to it, at that cache index. Each
   asks first, and leaves the outcome in state->status. */
/* 1 = done on every device, 0 = not wanted after all, -1 = Telegram could
   not be reached. Without a `ui` nothing is asked: muted until it is taken
   back. */
int tg_gui_frontend_mute(tg_gui_state *state, unsigned long index, int mute,
                         tg_gui_frontend_ui *ui);
/* Blocks the person of the chat, or takes it back when they are blocked;
   offered_unblock: the user chose "Unblock", so that is not asked again.
   1 = changed. */
int tg_gui_frontend_block(tg_gui_state *state, unsigned long index,
                          const char *name, int offered_unblock,
                          tg_gui_frontend_ui *ui);
#if defined(TG_GUI_DEVICES_APART)
/* All the messages of a chat go after a question, and the chat stays: for
   the others as well where it can be asked, and always in a channel. 1 =
   done. */
int tg_gui_frontend_clear(tg_gui_state *state, unsigned long index,
                          const char *name, tg_gui_frontend_ui *ui);
#endif
/* Leaves the group or channel, or deletes the chat with a person. 1 = it
   is off the list: another one is to be opened if it was the open one. */
int tg_gui_frontend_leave(tg_gui_state *state, unsigned long index,
                          const char *name, tg_gui_frontend_ui *ui);

/* Files to the open chat. The session moves one at a time, a piece at each
   tg_gui_session_transfer_step; these say how it goes. */
/* The file's name, for the line that says how far it is; "" = none. */
void tg_gui_frontend_transfer_name_set(const char *name);
const char *tg_gui_frontend_transfer_name(void);
/* How a transfer ended, into state->status: trc is the code of
   tg_gui_session_transfer_end (or of the call that starts one), dir 1 = a
   download (`saved` holds the path on 0, the reason otherwise), 2 = an
   upload. */
void tg_gui_frontend_transfer_line(tg_gui_state *state, int dir, int trc,
                                   const char *saved);
/* Drawer and name joined the AmigaDOS way; 0 when they do not fit. */
int tg_gui_frontend_join_path(char *out, unsigned long size,
                              const char *drawer, const char *name);
const char *tg_gui_frontend_bare_name(const char *path);
unsigned long tg_gui_frontend_file_bytes(const char *path); /* 0: no file */

/* Several files picked in the requester at once, or dropped together: their
   paths wait here and go up one at a time. They leave as albums of up to
   ten, one message each, the caption on the first item of the first: photos
   as an album of photos, anything else (and photos sent as files) as an
   album of files, as the official clients group them. All of them land in
   the chat that was open when they were picked. */
#define TG_GUI_SENDQ_MAX 30   /* three albums */
#define TG_GUI_SENDQ_ALBUM 10 /* what one album holds (Telegram's limit) */
#define TG_GUI_SENDQ_PATH 256
#if defined(TG_GUI_DEVICES_APART)
#define TG_GUI_SENDQ_CAPTION 2049 /* and 1024 without Premium */
#else
#define TG_GUI_SENDQ_CAPTION 1025 /* Telegram's 1024 characters */
#endif
typedef struct tg_gui_sendq_state {
    int count;   /* files picked; 0 = no queue */
    int next;    /* the next one to start */
    int album;   /* 1: albums of photos, 2: albums of files, 0: one message
                    a file */
    int sent;    /* gone up so far */
    int skipped; /* unreadable, empty, too big, or not a photo */
    int caption_used;
    int albums;       /* albums sent so far */
    int album_photos; /* the photos or files in them */
#if defined(TG_GUI_DEVICES_APART)
    int photos;       /* with no album: they go as photos all the same */
#endif
    char caption[TG_GUI_SENDQ_CAPTION];
    char path[TG_GUI_SENDQ_MAX][TG_GUI_SENDQ_PATH];
} tg_gui_sendq_state;
extern tg_gui_sendq_state tg_gui_sendq;
/* 1 when every file in it is a photo (they go as albums of photos). */
int tg_gui_frontend_sendq_all_photos(void);
/* Once count and path are filled: nothing sent yet, no caption. */
void tg_gui_frontend_sendq_ready(int album);
/* Off it goes: 1 = a transfer runs, for the caller to step. */
int tg_gui_frontend_sendq_begin(tg_gui_state *state, tg_gui_frontend_ui *ui);
/* One of its files ended with trc: the next one starts, or state->status
   says how it all went. */
void tg_gui_frontend_sendq_ended(tg_gui_state *state, int trc,
                                 tg_gui_frontend_ui *ui);
void tg_gui_frontend_sendq_close(void);

/* The login: state->mode says which screen is up (TG_GUI_MODE_LOGIN_*),
   state->status the line over the field, state->status_hint the one under
   it, state->input what is typed (hidden when input_masked is set). A step
   asks Telegram and waits, several seconds on a slow machine, so it shows
   what it is doing through `ui` first, and the outcome at the end; when it
   leaves state->mode at TG_GUI_MODE_CHAT, the user is in. */
/* ENTER: what is typed goes to Telegram, for the screen that is up. */
void tg_gui_frontend_login_submit(tg_gui_state *state, tg_gui_frontend_ui *ui);
/* From the QR code to the phone number. */
void tg_gui_frontend_login_by_phone(tg_gui_state *state,
                                    tg_gui_frontend_ui *ui);
/* On the code screen: have it sent again, by Telegram's next route. */
void tg_gui_frontend_login_resend(tg_gui_state *state, tg_gui_frontend_ui *ui);
/* On the password screen: a code to the recovery email, and back. */
void tg_gui_frontend_login_recovery(tg_gui_state *state,
                                    tg_gui_frontend_ui *ui);
/* On the QR screen, from a timer: asks Telegram every few seconds whether
   the code was scanned; between two of them it returns at once. */
void tg_gui_frontend_login_qr_poll(tg_gui_state *state,
                                   tg_gui_frontend_ui *ui);

/* A group or channel, managed: the words and the sums. */
/* What the members may do: a switch for each, and the rights
   (TG_MTPROTO_BAN_...) that go when it is off. The first eight are about
   sending; the last is a forum's alone. */
#define TG_GUI_RIGHTS 12
#define TG_GUI_RIGHTS_SEND 8
extern const unsigned long tg_gui_frontend_rights[TG_GUI_RIGHTS];
const char *tg_gui_frontend_right_name(int k);
/* on[] of the first `count` switches, from the rights lost; and back, the
   rights that have no switch kept as they are in `lost`. */
int tg_gui_frontend_rights_on(unsigned long lost, int count, int *on);
unsigned long tg_gui_frontend_rights_lost(const int *on, int count,
                                          unsigned long lost);
/* A duration of slow mode or auto-delete; 0 = "off". */
void tg_gui_frontend_seconds(char *out, unsigned long size, unsigned long s);
/* What the session answered (rc, and Telegram's reason) to a change of the
   name, the description or the picture, and of a setting. */
void tg_gui_frontend_chat_refusal(char *said, unsigned long size, int rc,
                                  const char *why);
void tg_gui_frontend_setting_refusal(char *said, unsigned long size, int rc,
                                     const char *why);
/* The recent actions: the kinds to choose from, a person's name, and what
   an action was, after the name of who did it. */
#define TG_GUI_LOG_FILTERS 11
struct tg_mtproto_admin_event;
const char *tg_gui_frontend_log_filter(int k, unsigned long *bits);
void tg_gui_frontend_log_name(char *out, unsigned long size,
                              unsigned long hi, unsigned long lo);
void tg_gui_frontend_log_what(char *out, unsigned long size,
                              const struct tg_mtproto_admin_event *e);

#endif
