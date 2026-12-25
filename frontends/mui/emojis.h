/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Every emoji there is (emojis.c). An emoji's place is its number in
 * Unicode's order; its index is what a pair in the window's text carries
 * (tg_gui.h): the sheet's number for the ones the sheet has.
 */
#ifndef AMIGRAM_MUI_EMOJIS_H
#define AMIGRAM_MUI_EMOJIS_H

/* people, nature, food, travel, activity, objects, symbols and flags */
#define EMOJIS_KINDS 7

int emojis_count(void);
/* The place where a kind begins; of EMOJIS_KINDS, the count. */
int emojis_from(int kind);
int emojis_place(unsigned long index); /* -1 = none */
int emojis_place_cp(unsigned long codepoint);
unsigned long emojis_index(int place);
/* A R G B, size x size, 36 at most; good until the next call. 0 = none. */
const unsigned char *emojis_picture(int place, int size);

/* Skin tones, 1 to EMOJIS_TONES from the lightest, 0 = the usual yellow.
   Which one an index has, 1 = the emoji at a place takes them, its index
   with one (the plain one if there is no room for more), and its picture. */
#define EMOJIS_TONES 5
int emojis_tone(unsigned long index);
int emojis_takes(int place);
unsigned long emojis_toned(int place, int tone);
const unsigned char *emojis_toned_picture(int place, int tone, int size);

/* The one chosen for it, -1 = none was yet; kept in the file named first. */
void emojis_tones_load(const char *path);
int emojis_chosen(int place);
void emojis_choose(int place, int tone);

#endif
