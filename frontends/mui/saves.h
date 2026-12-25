/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The files saved from here that are still on the disk, the newest first. A
 * page of the settings' box, reached from the main menu. No toolkit here.
 */

#ifndef SAVES_H
#define SAVES_H

#include "settings.h"
#include "tg_gui_session.h"

#define SAVES_PAGE 7400
#define SAVES_FILE 7401 /* + which */
#define SAVES_MAX 48

const char *saves_title(void);
/* The files are looked for and listed. */
void saves_rows(settings *set);
/* The rows of these. */
void saves_list(settings *set, const tg_gui_saved *file, int count);
/* The file of that row, 0 = the row is not one. */
const tg_gui_saved *saves_at(const settings *set, int id);
/* The name at the end of a path. */
const char *saves_name(const char *path);

#endif
