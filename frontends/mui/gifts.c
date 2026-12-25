/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See gifts.h.
 */

#include "gifts.h"
#include "column.h"

#include "tg_locale.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gifts_forget(gifts *g)
{
    free(g->of);
    free(g->cell);
    free(g->song);
    memset(g, 0, sizeof(*g));
}

/* "2,000", or "10K" where it is long. */
static void gifts_number(char out[16], unsigned long n)
{
    if (n >= 10000UL) {
        sprintf(out, "%luK", n / 1000UL);
    } else {
        sprintf(out, "%lu", n);
        column_grouped(out, 16UL);
    }
}

/* What is drawn of one. */
static void gifts_cell(dv_gift *cell, const tg_mtproto_gift *g, int k)
{
    column_peer who;
    char number[16];

    memset(cell, 0, sizeof(*cell));
    cell->id = COLUMN_DO_HIT + k;
    if (g->still.has_photo) {
        cell->id_hi = g->still.id_hi;
        cell->id_lo = g->still.id_lo;
        cell->w = (int)g->still.width;
        cell->h = (int)g->still.height;
    }
    cell->unique = g->unique;
    cell->center = g->center;
    cell->edge = g->edge;
    strcpy(cell->title, g->title);
    if (g->unique) {
        sprintf(number, "%lu", g->number);
        column_grouped(number, sizeof(number));
        sprintf(cell->line, "#%.14s", number);
    } else {
        gifts_number(cell->line, g->stars);
    }
    if (g->total > 0UL && !g->unique) {
        gifts_number(number, g->total);
        tg_locale_format(cell->badge, sizeof(cell->badge),
                         TG_STR(MSG_X_GIFT_OF), number);
    }
    if (g->name[0] != '\0') {
        column_named(&who, g->name, 0);
        cell->from = 1;
        cell->from_hi = g->from[1];
        cell->from_lo = g->from[2];
        cell->color = who.color;
        strcpy(cell->initials, who.initials);
    }
}

int gifts_put(gifts *g, const tg_mtproto_gift *of, int n)
{
    size_t all = (size_t)(g->count + n);
    void *grown;

    if (n <= 0) {
        return 1;
    }
    grown = realloc(g->of, all * sizeof(*g->of));
    if (grown == 0) {
        return 0;
    }
    g->of = (tg_mtproto_gift *)grown;
    grown = realloc(g->cell, all * sizeof(*g->cell));
    if (grown == 0) {
        return 0;
    }
    g->cell = (dv_gift *)grown;
    for (; n > 0; --n, ++of, ++g->count) {
        g->of[g->count] = *of;
        gifts_cell(&g->cell[g->count], of, g->count);
    }
    return 1;
}

int gifts_put_songs(gifts *g, const tg_mtproto_song *of, int n)
{
    void *grown;

    if (n <= 0) {
        return 1;
    }
    grown = realloc(g->song, (size_t)(g->songs + n) * sizeof(*g->song));
    if (grown == 0) {
        return 0;
    }
    g->song = (tg_mtproto_song *)grown;
    memcpy(g->song + g->songs, of, (size_t)n * sizeof(*of));
    g->songs += n;
    return 1;
}

int gifts_more(const gifts *g)
{
    return g->next[0] != '\0' && g->count > 0 &&
           g->count + GIFTS_PAGE <= GIFTS_MAX;
}

int gifts_more_songs(const gifts *g)
{
    return g->songs > 0 && (unsigned long)g->songs < g->song_total &&
           g->songs + GIFTS_PAGE <= GIFTS_MAX;
}

int gifts_read(gifts *g, unsigned long peer, FILE *stream)
{
    static tg_mtproto_gift page[GIFTS_PAGE + TG_MTPROTO_GIFTS_PINNED];
    tg_mtproto_gifts_head head;
    int n = tg_gui_session_gifts(peer, g->next, page,
                                 GIFTS_PAGE + TG_MTPROTO_GIFTS_PINNED, &head,
                                 stream);

    if (n < 0 || !gifts_put(g, page, n)) {
        return 1;
    }
    g->total = head.count;
    strcpy(g->next, n > 0 ? head.next : "");
    return 0;
}

int gifts_read_songs(gifts *g, unsigned long peer, FILE *stream)
{
    static tg_mtproto_song page[GIFTS_PAGE];
    unsigned long total;
    int n = tg_gui_session_music(peer, (unsigned long)g->songs, page,
                                 GIFTS_PAGE, &total, stream);

    if (n < 0 || !gifts_put_songs(g, page, n)) {
        return 1;
    }
    g->song_total = n > 0 ? total : (unsigned long)g->songs;
    return 0;
}

/* One line more, when there is something to say in it. */
static void gifts_line(char *text, unsigned long size, const char *format,
                       const char *what)
{
    char line[160];
    unsigned long at = (unsigned long)strlen(text);

    if (what[0] == '\0') {
        return;
    }
    tg_locale_format(line, sizeof(line), format, what);
    if (at + (unsigned long)strlen(line) + 2UL < size) {
        sprintf(text + at, "%s%s", at > 0UL ? "\n" : "", line);
    }
}

void gifts_tell(const gifts *g, int k, char *title, unsigned long title_size,
                char *text, unsigned long size)
{
    const tg_mtproto_gift *of = &g->of[k];
    char word[64];
    int year;
    int month;
    int day;

    sprintf(title, "%.*s", (int)title_size - 24,
            of->title[0] != '\0' ? of->title : TG_STR(MSG_X_GIFT));
    if (of->unique) {
        sprintf(title + strlen(title), " %s", g->cell[k].line);
    }
    text[0] = '\0';
    gifts_line(text, size, TG_STR(MSG_X_GIFT_FROM),
               of->name[0] != '\0' ? of->name : TG_STR(MSG_X_GIFT_HIDDEN));
    dv_date_of(DV_DAY_OF(of->date), &year, &month, &day);
    sprintf(word, "%02d.%02d.%04d", day % 100, month % 100, year % 10000);
    gifts_line(text, size, TG_STR(MSG_X_GIFT_DATE), word);
    if (!of->unique) {
        if (of->stars == 1UL) {
            sprintf(word, "%.40s", TG_STR(MSG_SV_STAR_1));
        } else {
            tg_locale_format(word, sizeof(word), TG_STR(MSG_SV_STARS),
                             of->stars);
        }
        gifts_line(text, size, TG_STR(MSG_X_GIFT_VALUE), word);
    }
    gifts_line(text, size, TG_STR(MSG_X_GIFT_MODEL), of->model);
    gifts_line(text, size, TG_STR(MSG_X_GIFT_SYMBOL), of->symbol);
    gifts_line(text, size, TG_STR(MSG_X_GIFT_GROUND), of->backdrop);
    if (of->words[0] != '\0' &&
        strlen(text) + strlen(of->words) + 3U < (size_t)size) {
        sprintf(text + strlen(text), "\n\n%s", of->words);
    }
}

void gifts_song_name(const tg_mtproto_song *song, char *title, char *who,
                     unsigned long size)
{
    const char *all = song->file.song[0] != '\0' ? song->file.song
                                                 : song->file.file_name;
    const char *dash = strstr(all, " - ");

    who[0] = '\0';
    if (song->file.song[0] != '\0' && dash != 0 && dash[3] != '\0') {
        sprintf(who, "%.*s",
                (int)((unsigned long)(dash - all) < size
                          ? (unsigned long)(dash - all) : size - 1UL),
                all);
        all = dash + 3;
    }
    sprintf(title, "%.*s", (int)size - 1,
            all[0] != '\0' ? all : TG_STR(MSG_W_KIND_MUSIC));
}

int gifts_song_find(const gifts *g, unsigned long id_hi, unsigned long id_lo)
{
    int k;

    for (k = 0; k < g->songs; ++k) {
        if (g->song[k].file.id_hi == id_hi && g->song[k].file.id_lo == id_lo) {
            return k;
        }
    }
    return -1;
}

int gifts_song_path(const tg_mtproto_song *song, char out[64])
{
    long size = -1L;
    FILE *f;

    /* a name store.c takes for one it may clear */
    sprintf(out, "photos/tg58%08lx%08lx.mp4", song->file.id_hi & 0xffffffffUL,
            song->file.id_lo & 0xffffffffUL);
    f = fopen(out, "rb");
    if (f == 0) {
        return 0;
    }
    if (fseek(f, 0L, SEEK_END) == 0) {
        size = ftell(f);
    }
    fclose(f);
    return size > 0L && (unsigned long)size == song->file.size_lo;
}
