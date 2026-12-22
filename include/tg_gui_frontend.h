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

/* ---- What every front end uses (core/tg_gui_frontend.c) ---- */

/* The settings kept in data/, read into `state`: once, at the top of
   tg_gui_run_window. The defaults that depend on the screen are left for
   when there is one (tg_gui_window_resolve_graphics_defaults). */
void tg_gui_frontend_load_prefs(tg_gui_state *state);

/* What a window just opened starts from: no arrow-key focus, the newest
   message in view, nothing being dragged. Before the first paint, at every
   opening. */
void tg_gui_frontend_fresh_state(tg_gui_state *state);

#endif
