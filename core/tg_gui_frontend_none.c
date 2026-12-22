/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The front end with no window: what the host build links, and the smallest
 * file that satisfies tg_gui_frontend.h. A new front end can start as a copy
 * of it (docs/FRONTENDS.md).
 */

#include "tg_gui_frontend.h"

#include <stdio.h>

int tg_gui_run_window(tg_gui_state *state)
{
    (void)state;
    puts("gui window: native window not available on this build; "
         "use --gui-self-test for the layout check.");
    return 0;
}

#if !defined(TG_GUI_AMIGA) /* there core/tg_gui_draw.c has the caches */
void tg_gui_window_avatar_invalidate(unsigned long id_hi, unsigned long id_lo)
{
    (void)id_hi; /* no native window: nothing cached to drop */
    (void)id_lo;
}

void tg_gui_window_photo_cache_file_changed(const char *path)
{
    (void)path;
}

void tg_gui_window_photo_cache_file_removed(const char *path)
{
    (void)path;
}

void tg_gui_window_clear_drawer(const char *drawer)
{
    (void)drawer; /* the host build keeps no avatars or photos */
}
#endif

void tg_gui_window_set_startup(int (*task)(tg_gui_state *state))
{
    (void)task; /* no window to run it in */
}

void tg_gui_window_start_iconified(int on)
{
    (void)on; /* no window, no AppIcon */
}

int tg_gui_window_after_update_wait(void)
{
    return 1; /* the host build does not update itself */
}

void tg_gui_window_startup_status(const char *text)
{
    (void)text;
}
