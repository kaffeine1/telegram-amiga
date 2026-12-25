/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A place looked for by its name or address, with OpenStreetMap's search
 * (nominatim.openstreetmap.org). Asked only when the user presses the
 * button, never while they write, and told nothing but the words and the
 * language: that is also what the service asks of programs.
 */
#ifndef AMIGRAM_MUI_PLACES_H
#define AMIGRAM_MUI_PLACES_H

#define PLACES_MAX 6
#define PLACES_CREDIT "\xa9 OpenStreetMap contributors"
#define PLACES_CREDIT_PAGE "https://www.openstreetmap.org/copyright"

typedef struct place {
    long lat; /* millionths of a degree */
    long lon;
    char name[128];  /* UTF-8, */
    char where[200]; /* and where it is, the name left out */
} place;

/* What is asked for some words (UTF-8): 0 = too many of them. */
int places_path(char *out, unsigned long size, const char *words,
                const char *language);
/* The places in an answer, how many; -1 = it is none. */
int places_read(const char *json, unsigned long len, place *out, int most);
/* Both, and the question between them: how many, or web.h's answers. */
int places_find(const char *words, const char *language, place *out,
                int most);

#endif
