/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The system clipboard (clipboard.device, unit 0), for any window client. Text
 * is in the composer's own characters: Latin-1 with the emoji pairs.
 */

#ifndef TG_GUI_CLIP_H
#define TG_GUI_CLIP_H

int tg_gui_clip_write_text(const char *text);
int tg_gui_clip_has_picture(void);
#if defined(TG_GUI_DEVICES_APART)
/* A whole IFF FORM, as it is. 1 = the clipboard has it. */
int tg_gui_clip_write_form(const unsigned char *form, unsigned long size);
#endif
unsigned long tg_gui_clip_read_text(char *out, unsigned long out_size);
/* The bytes the last tg_gui_clip_read_text left behind: its text was longer
   than the buffer. */
unsigned long tg_gui_clip_text_left(void);

#endif
