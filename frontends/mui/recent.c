/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "recent.h"

#include "tg_gui_session.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static struct {
    char path[64];
    unsigned long id[RECENT_MAX][2];
    int count;
} recent;

void recent_load(const char *path)
{
    char line[48];
    FILE *f = fopen(path, "r");

    sprintf(recent.path, "%.63s", path);
    recent.count = 0;
    while (f != 0 && recent.count < RECENT_MAX &&
           fgets(line, sizeof(line), f) != 0) {
        unsigned long hi;
        unsigned long lo;

        if (sscanf(line, "%8lx %8lx", &hi, &lo) == 2 && (hi | lo) != 0UL) {
            recent.id[recent.count][0] = hi;
            recent.id[recent.count++][1] = lo;
        }
    }
    if (f != 0) {
        fclose(f);
    }
}

static void recent_save(void)
{
    FILE *f;
    int k;

    (void)mkdir("data", 0777);
    f = fopen(recent.path, "w");
    if (f == 0) {
        return; /* they last as long as the program */
    }
    for (k = 0; k < recent.count; ++k) {
        (void)fprintf(f, "%08lx %08lx\n", recent.id[k][0], recent.id[k][1]);
    }
    (void)fclose(f);
}

void recent_add(unsigned long id_hi, unsigned long id_lo)
{
    int k;

    if ((id_hi | id_lo) == 0UL) {
        return;
    }
    for (k = 0; k < recent.count && (recent.id[k][0] != id_hi ||
                                     recent.id[k][1] != id_lo); ++k) {
        ;
    }
    if (k == 0 && recent.count > 0) {
        return; /* it is the last one already */
    }
    if (k == recent.count) {
        recent.count += recent.count < RECENT_MAX;
        k = recent.count - 1;
    }
    memmove(recent.id[1], recent.id[0], (size_t)k * sizeof(recent.id[0]));
    recent.id[0][0] = id_hi;
    recent.id[0][1] = id_lo;
    recent_save();
}

void recent_clear(void)
{
    recent.count = 0;
    (void)remove(recent.path);
}

int recent_count(void)
{
    return recent.count;
}

int recent_rows(tg_gui_state *state)
{
    static tg_gui_chat kept[RECENT_MAX];
    int n = 0;
    int i;
    int k;

    for (i = 0; i < recent.count; ++i) {
        for (k = 0; k < state->chat_count; ++k) {
            if (state->chats[k].peer_id_hi == recent.id[i][0] &&
                state->chats[k].peer_id_lo == recent.id[i][1]) {
                kept[n++] = state->chats[k];
                break;
            }
        }
    }
    memcpy(state->chats, kept, (size_t)n * sizeof(kept[0]));
    state->chat_count = n;
    return n;
}

/* ---- The people written to most ---- */

static struct {
    unsigned long id[OFTEN_MAX][2];
    int count;
    int asked;
    dv_teller who[OFTEN_MAX];
    unsigned long index[OFTEN_MAX];
    dv_strip strip;
} often;

int often_ask(void)
{
    if (often.asked || !tg_gui_session_is_open()) {
        return 0;
    }
    often.asked = 1;
    often.count = tg_gui_session_often(often.id, OFTEN_MAX, stdout);
    often.count = often.count < 0 ? 0 : often.count;
    return 1;
}

void often_tell(const tg_gui_state *state)
{
    int i;
    int k;

    often.strip.of = often.who;
    often.strip.count = 0;
    often.strip.over = -1;
    often.strip.plain = 1;
    for (i = 0; i < often.count; ++i) {
        for (k = 0; k < state->chat_count; ++k) {
            const tg_gui_chat *chat = &state->chats[k];

            if (chat->peer_id_hi == often.id[i][0] &&
                chat->peer_id_lo == often.id[i][1] && !chat->is_group) {
                dv_teller *who = &often.who[often.strip.count];

                memset(who, 0, sizeof(*who));
                strcpy(who->name, chat->name);
                strcpy(who->initials, chat->initials);
                who->color = chat->avatar_color;
                who->id_hi = chat->peer_id_hi;
                who->id_lo = chat->peer_id_lo;
                often.index[often.strip.count++] = chat->index;
                break;
            }
        }
    }
}

int often_known(void)
{
    return often.count;
}

void often_forget(void)
{
    memset(&often, 0, sizeof(often));
}

dv_strip *often_strip(void)
{
    return &often.strip;
}

unsigned long often_index(int k)
{
    return k >= 0 && k < often.strip.count ? often.index[k] : 0UL;
}
