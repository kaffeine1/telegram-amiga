/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See trail.h.
 */

#include <string.h>
#include <time.h>

#include "tg_gui_session.h"
#include "tg_locale.h"
#include "trail.h"

#define TRAIL_LINES 100
#define TRAIL_LINE 200

static struct {
    char line[TRAIL_LINES][TRAIL_LINE]; /* the time, a blank, the words */
    int count;
    int next;
    char text[TRAIL_LINES * TRAIL_LINE + 1];
} trail;

#define TRAIL_TIME 8 /* 12:34:56 */

void trail_add(const char *line)
{
    char *out = trail.line[trail.next];
    time_t now = time(0);
    const struct tm *at = localtime(&now);
    unsigned long n;

    if (strncmp(line, "tick: ", 6U) == 0) {
        return; /* every few seconds, and it says nothing */
    }
    strcpy(out, "00:00:00 ");
    if (at != 0) {
        (void)strftime(out, TRAIL_TIME + 1U, "%H:%M:%S", at);
        out[TRAIL_TIME] = ' ';
    }
    out += TRAIL_TIME + 1;
    for (n = 0UL; line[n] != '\0' && n < TRAIL_LINE - TRAIL_TIME - 2UL; ++n) {
        out[n] = (unsigned char)line[n] < 32U ? ' ' : line[n];
    }
    out[n] = '\0';
    trail.next = (trail.next + 1) % TRAIL_LINES;
    trail.count += trail.count < TRAIL_LINES;
}

void trail_begin(void)
{
    tg_gui_log_set_tap(trail_add);
}

/* The k-th before the last. */
static const char *trail_at(int k)
{
    return trail.line[(trail.next + 2 * TRAIL_LINES - 1 - k) % TRAIL_LINES];
}

const char *trail_text(void)
{
    char *out = trail.text;
    int k;

    for (k = trail.count - 1; k >= 0; --k) {
        const char *line = trail_at(k);
        size_t n = strlen(line);

        memcpy(out, line, n);
        out += n;
        *out++ = '\n';
    }
    *out = '\0';
    return trail.text;
}

const char *trail_title(void)
{
    return TG_STR(MSG_X_LOG);
}

void trail_rows(settings *set)
{
    static char shown[TRAIL_LINES][TRAIL_LINE]; /* it goes on meanwhile */
    int k;

    (void)settings_add(set, DV_INFO_MORE, TRAIL_AGAIN, -1,
                       TG_STR(MSG_X_LOG_AGAIN));
    (void)settings_add(set, DV_INFO_MORE, TRAIL_COPY, -1,
                       TG_STR(MSG_G_COPY_TEXT));
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; k < trail.count; ++k) {
        dv_info_row *row = settings_add(set, DV_INFO_FIELD, 0, -1, "");

        strcpy(shown[k], trail_at(k));
        shown[k][TRAIL_TIME] = '\0';
        row->text = shown[k] + TRAIL_TIME + 1;
        row->sub = shown[k];
    }
}
