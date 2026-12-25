/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Statistics: what Telegram tells of them, and the JSON of its graphs
 * (stats.h).
 */

#include "stats.h"

#include "export.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdlib.h>
#include <string.h>

/* ---- The JSON of a graph ---- */

typedef struct json_at {
    const char *p;
    const char *end;
} json_at;

static int json_next(json_at *j)
{
    while (j->p < j->end &&
           (*j->p == ' ' || *j->p == '\n' || *j->p == '\r' ||
            *j->p == '\t')) {
        ++j->p;
    }
    return j->p < j->end ? (unsigned char)*j->p : -1;
}

/* That sign, stepped over: 1 = it was there. */
static int json_is(json_at *j, char c)
{
    if (json_next(j) != (unsigned char)c) {
        return 0;
    }
    ++j->p;
    return 1;
}

static int json_hex(json_at *j, unsigned long *v)
{
    int k;

    *v = 0UL;
    if (j->end - j->p < 4) {
        return 0;
    }
    for (k = 0; k < 4; ++k) {
        char c = *j->p++;
        int d = c >= '0' && c <= '9'   ? c - '0'
                : c >= 'a' && c <= 'f' ? c - 'a' + 10
                : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                       : -1;

        if (d < 0) {
            return 0;
        }
        *v = *v << 4 | (unsigned long)d;
    }
    return 1;
}

static int json_utf8(char *out, unsigned long cp)
{
    if (cp < 0x80UL) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800UL) {
        out[0] = (char)(0xc0UL | cp >> 6);
        out[1] = (char)(0x80UL | (cp & 0x3fUL));
        return 2;
    }
    if (cp < 0x10000UL) {
        out[0] = (char)(0xe0UL | cp >> 12);
        out[1] = (char)(0x80UL | (cp >> 6 & 0x3fUL));
        out[2] = (char)(0x80UL | (cp & 0x3fUL));
        return 3;
    }
    out[0] = (char)(0xf0UL | cp >> 18);
    out[1] = (char)(0x80UL | (cp >> 12 & 0x3fUL));
    out[2] = (char)(0x80UL | (cp >> 6 & 0x3fUL));
    out[3] = (char)(0x80UL | (cp & 0x3fUL));
    return 4;
}

/* A string, cut to `size` at a whole letter. 1 = read to its end. */
static int json_string(json_at *j, char *out, unsigned long size)
{
    unsigned long n = 0UL;
    int full = 0;

    if (!json_is(j, '"')) {
        return 0;
    }
    while (j->p < j->end && *j->p != '"') {
        char piece[4];
        int len = 1;
        int k;

        piece[0] = *j->p++;
        if (piece[0] == '\\') {
            unsigned long cp;
            unsigned long low;

            if (j->p >= j->end) {
                return 0;
            }
            piece[0] = *j->p++;
            if (piece[0] == 'u') {
                if (!json_hex(j, &cp)) {
                    return 0;
                }
                if (cp >= 0xd800UL && cp < 0xdc00UL && j->end - j->p > 6 &&
                    j->p[0] == '\\' && j->p[1] == 'u') {
                    j->p += 2;
                    if (!json_hex(j, &low)) {
                        return 0;
                    }
                    cp = 0x10000UL + ((cp & 0x3ffUL) << 10) +
                         (low & 0x3ffUL);
                }
                len = json_utf8(piece, cp == 0UL ? 32UL : cp);
            } else if (piece[0] == 'n' || piece[0] == 't' ||
                       piece[0] == 'r' || piece[0] == 'b' ||
                       piece[0] == 'f') {
                piece[0] = ' ';
            }
        } else { /* the rest of its letter */
            while (len < 4 && j->p < j->end && (piece[0] & 0x80) != 0 &&
                   ((unsigned char)*j->p & 0xc0U) == 0x80U) {
                piece[len++] = *j->p++;
            }
        }
        full |= n + (unsigned long)len >= size;
        for (k = 0; k < len && !full; ++k) {
            out[n++] = piece[k];
        }
    }
    out[n] = '\0';
    return json_is(j, '"');
}

/* A number, what follows its point left out; null and the like are 0. */
static int json_number(json_at *j, double *out)
{
    const char *from;
    double v = 0.0;
    int less;

    (void)json_next(j);
    less = json_is(j, '-');
    from = j->p;
    while (j->p < j->end && *j->p >= '0' && *j->p <= '9') {
        v = v < 1e17 ? v * 10.0 + (*j->p - '0') : v;
        ++j->p;
    }
    while (j->p < j->end &&
           (*j->p == '.' || (*j->p >= '0' && *j->p <= '9') ||
            (*j->p >= 'a' && *j->p <= 'z') || *j->p == 'E' ||
            *j->p == '+' || *j->p == '-')) {
        ++j->p;
    }
    *out = less ? -v : v;
    return j->p > from;
}

/* Whatever stands here, stepped over. */
static int json_skip(json_at *j)
{
    char none[4];
    double v;
    int deep = 0;
    int c;

    do {
        c = json_next(j);
        if (c < 0) {
            return 0;
        }
        if (c == '"') {
            if (!json_string(j, none, sizeof(none))) {
                return 0;
            }
        } else if (c == '{' || c == '[') {
            ++deep;
            ++j->p;
        } else if (c == '}' || c == ']') {
            if (--deep < 0) {
                return 0;
            }
            ++j->p;
        } else if (c == ',' || c == ':') {
            if (deep == 0) {
                return 0;
            }
            ++j->p;
        } else if (!json_number(j, &v)) {
            return 0;
        }
    } while (deep > 0);
    return 1;
}

static int chart_at(chart *c, const char *id)
{
    int k;

    for (k = 0; k < c->count; ++k) {
        if (strcmp(c->line[k].id, id) == 0) {
            return k;
        }
    }
    return -1;
}

/* ["y0",1,2,3]: a column of `columns`, or the dates. */
static int chart_column(chart *c, json_at *j)
{
    json_at from;
    char id[sizeof(c->line[0].id)];
    long *value = 0;
    unsigned long *when = 0;
    double v;
    int is_x;
    int n = 0;
    int rows;
    int k;

    if (!json_is(j, '[') || !json_string(j, id, sizeof(id))) {
        return 0;
    }
    is_x = strcmp(id, "x") == 0;
    from = *j;
    while (json_is(j, ',')) {
        if (!json_number(j, &v)) {
            return 0;
        }
        ++n;
    }
    if (!json_is(j, ']')) {
        return 0;
    }
    rows = n > CHART_ROWS ? CHART_ROWS : n;
    if (rows == 0 || (c->rows != 0 && rows != c->rows) ||
        (is_x && c->when != 0) || (!is_x && chart_at(c, id) >= 0)) {
        return 0;
    }
    if (!is_x && c->count == CHART_LINES) {
        return 1; /* no room: the others show */
    }
    if (is_x) {
        when = (unsigned long *)malloc((size_t)rows * sizeof(*when));
        c->when = when;
    } else {
        value = (long *)malloc((size_t)rows * sizeof(*value));
        strcpy(c->line[c->count].id, id);
        c->line[c->count++].value = value;
    }
    if (when == 0 && value == 0) {
        return 0;
    }
    c->rows = rows;
    for (k = -(n - rows); k < rows; ++k) {
        (void)json_is(&from, ',');
        (void)json_number(&from, &v);
        if (k < 0) {
            continue;
        }
        if (value != 0) {
            value[k] = v > 2e9 ? 2000000000L : v < -2e9 ? -2000000000L
                                                        : (long)v;
        } else { /* thousandths of a second, or the hours of a day */
            when[k] = v < 0.0     ? 0UL
                      : v < 1e8   ? (unsigned long)v
                      : v < 4e12  ? (unsigned long)(v / 1000.0)
                                  : 4000000000UL;
        }
    }
    return 1;
}

static unsigned long chart_rgb(const char *text)
{
    const char *p = strrchr(text, '#');
    unsigned long v = 0UL;
    int k;

    for (k = 1; p != 0 && k <= 6; ++k) {
        char ch = p[k];
        int d = ch >= '0' && ch <= '9'   ? ch - '0'
                : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
                : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10
                                         : -1;

        if (d < 0) {
            return 0x3896e8UL;
        }
        v = v << 4 | (unsigned long)d;
    }
    return p != 0 ? v : 0x3896e8UL;
}

#define CHART_TYPES 1
#define CHART_NAMES 2
#define CHART_COLORS 3

/* {"y0":"line","x":"x"}: a word for each column. */
static int chart_words(chart *c, json_at *j, int what)
{
    char id[sizeof(c->line[0].id)];
    static char word[4 * CHART_NAME];
    int k;

    if (!json_is(j, '{')) {
        return 0;
    }
    if (json_is(j, '}')) {
        return 1;
    }
    do {
        if (!json_string(j, id, sizeof(id)) || !json_is(j, ':') ||
            !json_string(j, word, sizeof(word))) {
            return 0;
        }
        k = chart_at(c, id);
        if (k < 0) {
            continue;
        }
        if (what == CHART_NAMES) {
            tg_gui_driver_text_from_utf8(c->line[k].name, CHART_NAME, word);
        } else if (what == CHART_COLORS) {
            c->line[k].rgb = chart_rgb(word);
        } else {
            c->line[k].type = strcmp(word, "bar") == 0    ? CHART_BAR
                              : strcmp(word, "area") == 0 ? CHART_AREA
                              : strcmp(word, "step") == 0 ? CHART_STEP
                                                          : CHART_LINE;
        }
    } while (json_is(j, ','));
    return json_is(j, '}');
}

/* ["y3"]: the lines not shown at first. */
static int chart_hidden(chart *c, json_at *j)
{
    char id[sizeof(c->line[0].id)];
    int k;

    if (!json_is(j, '[')) {
        return 0;
    }
    if (json_is(j, ']')) {
        return 1;
    }
    do {
        if (!json_string(j, id, sizeof(id))) {
            return 0;
        }
        k = chart_at(c, id);
        if (k >= 0) {
            (void)chart_turn(c, k);
        }
    } while (json_is(j, ','));
    return json_is(j, ']');
}

static int json_true(json_at *j, int *out)
{
    *out = json_next(j) == 't' || json_next(j) == '1';
    return json_skip(j);
}

/* The fields of the whole graph; the columns must be known before the words
   about them, wherever they stand: `first` reads only those. */
static int chart_fields(chart *c, json_at *j, int first)
{
    char key[16];
    int ok;

    if (!json_is(j, '{')) {
        return 0;
    }
    if (json_is(j, '}')) {
        return 1;
    }
    do {
        if (!json_string(j, key, sizeof(key)) || !json_is(j, ':')) {
            return 0;
        }
        if (first) {
            if (strcmp(key, "columns") != 0) {
                ok = json_skip(j);
            } else {
                ok = json_is(j, '[');
                do {
                    ok = ok && chart_column(c, j);
                } while (ok && json_is(j, ','));
                ok = ok && json_is(j, ']');
            }
        } else if (strcmp(key, "types") == 0) {
            ok = chart_words(c, j, CHART_TYPES);
        } else if (strcmp(key, "names") == 0) {
            ok = chart_words(c, j, CHART_NAMES);
        } else if (strcmp(key, "colors") == 0) {
            ok = chart_words(c, j, CHART_COLORS);
        } else if (strcmp(key, "hidden") == 0) {
            ok = chart_hidden(c, j);
        } else if (strcmp(key, "percentage") == 0) {
            ok = json_true(j, &c->percentage);
        } else if (strcmp(key, "stacked") == 0) {
            ok = json_true(j, &c->stacked);
        } else if (strcmp(key, "y_scaled") == 0) {
            ok = json_true(j, &c->apart);
        } else {
            ok = json_skip(j);
        }
        if (!ok) {
            return 0;
        }
    } while (json_is(j, ','));
    return json_is(j, '}');
}

void chart_free(chart *c)
{
    int k;

    for (k = 0; k < c->count; ++k) {
        free(c->line[k].value);
    }
    free(c->when);
    free(c->pixels);
    memset(c, 0, sizeof(*c));
}

int chart_read(chart *c, const char *json, unsigned long length)
{
    json_at j;
    int k;

    memset(c, 0, sizeof(*c));
    j.p = json;
    j.end = json + length;
    k = chart_fields(c, &j, 1) && c->when != 0 && c->count > 0;
    j.p = json;
    if (!k || !chart_fields(c, &j, 0)) {
        chart_free(c);
        return 1;
    }
    for (k = 0; k < c->count; ++k) {
        if (c->line[k].name[0] == '\0') {
            strcpy(c->line[k].name, c->line[k].id);
        }
    }
    c->hours = c->when[c->rows - 1] < 24UL;
    c->apart = c->apart && c->count == 2;
    return 0;
}

int chart_turn(chart *c, int line)
{
    int on = 0;
    int k;

    if (line < 0 || line >= c->count) {
        return 0;
    }
    for (k = 0; k < c->count; ++k) {
        on += !c->line[k].off;
    }
    if (on == 1 && !c->line[line].off) {
        return 0;
    }
    c->line[line].off = !c->line[line].off;
    return 1;
}

long chart_value(const chart *c, int line, int row)
{
    return row >= 0 && row < c->rows && line >= 0 && line < c->count
               ? c->line[line].value[row]
               : 0L;
}

void chart_short(char out[16], double v)
{
    double a = v < 0.0 ? -v : v;
    const char *less = v < 0.0 ? "-" : "";
    char letter = a >= 1e6 ? 'M' : 'K';
    unsigned long tenths;

    if (a < 1000.0) { /* a tenth only where there is one */
        tenths = (unsigned long)(a * 10.0 + 0.5);
        if (tenths % 10UL == 0UL || a >= 100.0) {
            sprintf(out, "%s%lu", less, (unsigned long)(a + 0.5));
        } else {
            sprintf(out, "%s%lu.%lu", less, tenths / 10UL, tenths % 10UL);
        }
        return;
    }
    a = a > 2e12 ? 2e12 : a;
    tenths = (unsigned long)(a / (letter == 'M' ? 1e5 : 1e2) + 0.5);
    if (tenths % 10UL == 0UL || tenths >= 10000UL) {
        sprintf(out, "%s%lu%c", less, tenths / 10UL, letter);
    } else {
        sprintf(out, "%s%lu.%lu%c", less, tenths / 10UL, tenths % 10UL,
                letter);
    }
}

/* ---- What Telegram tells ---- */

/* What came may be no number at all, or one nobody has. */
static double stats_sane(double v)
{
    return v != v ? 0.0 : v > 1e12 ? 1e12 : v < -1e12 ? -1e12 : v;
}

void stats_told_value(void *data, int which, int share, double now,
                      double was)
{
    stats_page *p = (stats_page *)data;

    if (which >= 0 && which <= TG_MTPROTO_STATS_VALUES) {
        p->value[which].there = 1;
        p->value[which].share = share;
        p->value[which].now = stats_sane(now);
        p->value[which].was = stats_sane(was);
    }
}

void stats_told_graph(void *data, int which, int what, const char *text,
                      unsigned long length)
{
    stats_page *p = (stats_page *)data;
    stats_graph *g;

    if (which < 0 || which >= TG_MTPROTO_STATS_GRAPHS) {
        return;
    }
    g = &p->graph[which];
    free(g->token);
    g->token = 0;
    chart_free(&g->c);
    g->there = 0;
    if (what == TG_MTPROTO_GRAPH_JSON) {
        g->there = chart_read(&g->c, text, length) == 0;
    } else if (what == TG_MTPROTO_GRAPH_LATER && length < 480UL) {
        g->token = (char *)malloc((size_t)length + 1U);
        if (g->token != 0) {
            memcpy(g->token, text, (size_t)length);
            g->token[length] = '\0';
            g->there = 1;
        }
    }
}

void stats_close(stats_page *p)
{
    int k;

    for (k = 0; k < TG_MTPROTO_STATS_GRAPHS; ++k) {
        free(p->graph[k].token);
        chart_free(&p->graph[k].c);
    }
    memset(p, 0, sizeof(*p));
    p->over = p->button = -1;
}

void stats_open(stats_page *p, unsigned long peer, unsigned long msg,
                const char *title)
{
    stats_close(p);
    p->on = 1;
    p->peer = peer;
    p->msg = msg;
    p->what = msg != 0UL ? TG_MTPROTO_STATS_MESSAGE
                         : TG_MTPROTO_STATS_CHANNEL;
    sprintf(p->title, "%.*s", (int)sizeof(p->title) - 1, title);
}

int stats_waits(const stats_page *p)
{
    int k;

    for (k = 0; k < TG_MTPROTO_STATS_GRAPHS; ++k) {
        if (p->graph[k].token != 0) {
            return k;
        }
    }
    return -1;
}

int stats_step(stats_page *p, unsigned long now, FILE *stream)
{
    tg_mtproto_stats_sink sink;
    char why[48];
    unsigned long wait;
    int k = -1;
    int rc;

    if (!p->on || p->state == STATS_REFUSED ||
        (p->wait != 0UL && now < p->wait && p->wait - now < 100001UL)) {
        return 0;
    }
    if (p->state == STATS_HERE) {
        k = stats_waits(p);
        if (k < 0) {
            return 0;
        }
    }
    sink.data = p;
    sink.value = stats_told_value;
    sink.graph = stats_told_graph;
    p->wait = 0UL;
    if (k < 0) {
        int dark = (DV_C_BG >> 8 & 0xffUL) < 0x80UL;

        rc = tg_gui_session_stats_read(p->peer, p->msg, dark, &sink,
                                       p->period, why, sizeof(why), stream);
        if (rc >= 0) {
            p->what = rc;
            p->state = STATS_HERE;
            p->tries = 0;
            return 1;
        }
    } else {
        rc = tg_gui_session_stats_graph(p->peer, p->graph[k].token, k, &sink,
                                        why, sizeof(why), stream);
        if (rc == 0) {
            p->tries = 0;
            return 1;
        }
    }
    if (rc == -3) { /* a file is on its way: after it */
        p->wait = now + 1UL;
        return 0;
    }
    wait = rc == -1 ? export_flood(why) : 0UL;
    if (wait != 0UL || (rc == -2 && ++p->tries < 4)) {
        p->wait = now + (wait != 0UL ? wait + 1UL : 3UL);
        return 0;
    }
    p->tries = 0;
    if (k < 0) {
        p->state = STATS_REFUSED;
        strcpy(p->why, rc == -1 ? why : "");
    } else { /* the others may still come */
        free(p->graph[k].token);
        p->graph[k].token = 0;
        p->graph[k].there = 0;
    }
    return 1;
}

/* ---- Their names ---- */

const char *stats_value_name(int what, int which)
{
    if (what == TG_MTPROTO_STATS_GROUP) {
        switch (which) {
        case 0: return TG_STR(MSG_RQ_MEMBERS);
        case 1: return TG_STR(MSG_M_FOUND_WORDS);
        case 2: return TG_STR(MSG_M_STATS_VIEWERS);
        default: return TG_STR(MSG_M_STATS_POSTERS);
        }
    }
    switch (which) {
    case 0: return TG_STR(MSG_M_STATS_FOLLOWERS);
    case 1: return TG_STR(MSG_M_STATS_VIEWS);
    case 2: return TG_STR(MSG_M_STATS_SHARES);
    case 3: return TG_STR(MSG_M_STATS_REACTIONS);
    case 4: return TG_STR(MSG_M_STATS_STORY_VIEWS);
    case 5: return TG_STR(MSG_M_STATS_STORY_SHARES);
    case 6: return TG_STR(MSG_M_STATS_STORY_REACTS);
    default: return TG_STR(MSG_M_STATS_NOTIFY);
    }
}

const char *stats_graph_name(int what, int which)
{
    if (what == TG_MTPROTO_STATS_MESSAGE) {
        return which == 0 ? TG_STR(MSG_M_STATS_INTERACTIONS)
                          : TG_STR(MSG_RQ_REACTIONS);
    }
    if (what == TG_MTPROTO_STATS_GROUP) {
        switch (which) {
        case 0: return TG_STR(MSG_M_STATS_GROWTH);
        case 1: return TG_STR(MSG_RQ_MEMBERS);
        case 2: return TG_STR(MSG_M_STATS_ARRIVALS);
        case 3: return TG_STR(MSG_M_STATS_LANGUAGES);
        case 4: return TG_STR(MSG_M_FOUND_WORDS);
        case 5: return TG_STR(MSG_M_STATS_ACTIONS);
        case 6: return TG_STR(MSG_M_STATS_HOURS);
        default: return TG_STR(MSG_M_STATS_WEEKDAYS);
        }
    }
    switch (which) {
    case 0: return TG_STR(MSG_M_STATS_GROWTH);
    case 1: return TG_STR(MSG_M_STATS_FOLLOWERS);
    case 2: return TG_STR(MSG_SET_NOTIFICATIONS);
    case 3: return TG_STR(MSG_M_STATS_HOURS);
    case 4: return TG_STR(MSG_M_STATS_INTERACTIONS);
    case 5: return TG_STR(MSG_M_STATS_INSTANT);
    case 6: return TG_STR(MSG_M_STATS_SOURCES);
    case 7: return TG_STR(MSG_M_STATS_ARRIVALS);
    case 8: return TG_STR(MSG_M_STATS_LANGUAGES);
    case 9: return TG_STR(MSG_RQ_REACTIONS);
    case 10: return TG_STR(MSG_M_STATS_STORY_INTER);
    default: return TG_STR(MSG_M_STATS_STORY_EMOTION);
    }
}

#if !defined(TG_NO_SELFTEST)
static int stats_bad(const char *json)
{
    static chart c;

    if (chart_read(&c, json, (unsigned long)strlen(json)) == 0) {
        chart_free(&c);
        return 0;
    }
    return c.count == 0 && c.rows == 0;
}

/* 0 = well. */
int stats_self_test(void)
{
    static const char good[] =
        "{ \"names\":{\"y0\":\"Joined \\u00e8 \\\"a\\\"\",\"y1\":\"Left\"},"
        "\"columns\":[[\"x\",1766448000000,1766534400000,1766620800000],"
        "[\"y0\",1,-2,3000000000],[\"y1\",4.7,null,6]],"
        "\"types\":{\"y0\":\"bar\",\"y1\":\"step\",\"x\":\"x\"},"
        "\"colors\":{\"y0\":\"GREEN#4BD964\",\"y1\":\"nothing\"},"
        "\"more\":{\"a\":[1,{\"b\":\"}\"}],\"c\":false},"
        "\"hidden\":[\"y1\"],\"stacked\":true,\"percentage\":false}";
    static chart c;
    static stats_page p;
    char text[16];
    unsigned long k;
    int ok;

    ok = chart_read(&c, good, (unsigned long)sizeof(good) - 1UL) == 0 &&
         c.rows == 3 && c.count == 2 && c.when[0] == 1766448000UL &&
         c.when[2] == 1766620800UL && !c.hours && c.stacked &&
         !c.percentage && c.line[0].value[1] == -2L &&
         c.line[0].value[2] == 2000000000L && c.line[1].value[0] == 4L &&
         c.line[1].value[1] == 0L && c.line[1].value[2] == 6L &&
         c.line[0].type == CHART_BAR && c.line[1].type == CHART_STEP &&
         c.line[0].rgb == 0x4bd964UL && c.line[1].rgb == 0x3896e8UL &&
         strcmp(c.line[0].name, "Joined \xe8 \"a\"") == 0 &&
         !c.line[0].off && c.line[1].off;
    /* the last line that shows stays */
    ok = ok && !chart_turn(&c, 0) && chart_turn(&c, 1) &&
         chart_turn(&c, 0) && c.line[0].off && !chart_turn(&c, 2);
    chart_free(&c);
    /* cut anywhere, it is refused and nothing is left of it */
    for (k = 0UL; ok && k + 1UL < (unsigned long)sizeof(good); ++k) {
        ok = chart_read(&c, good, k) != 0 && c.count == 0 && c.when == 0;
    }
    ok = ok && stats_bad("[]") && stats_bad("{}") &&
         stats_bad("{\"columns\":[[\"x\",1,2],[\"y0\",1]]}") &&
         stats_bad("{\"columns\":[[\"x\"],[\"y0\"]]}") &&
         stats_bad("{\"columns\":[[\"y0\",1,2]]}") &&
         stats_bad("{\"columns\":[[\"x\",1,2],[\"x\",1,2],[\"y0\",1,2]]}");
    if (!ok) {
        puts("stats self-test: a graph's JSON");
        return 1;
    }
    chart_short(text, 999.0);
    ok = strcmp(text, "999") == 0;
    chart_short(text, 1000.0);
    ok = ok && strcmp(text, "1K") == 0;
    chart_short(text, -12340.0);
    ok = ok && strcmp(text, "-12.3K") == 0;
    chart_short(text, 4500000.0);
    ok = ok && strcmp(text, "4.5M") == 0;
    chart_short(text, 2.5);
    ok = ok && strcmp(text, "2.5") == 0;
    if (!ok) {
        puts("stats self-test: a short number");
        return 1;
    }
    stats_open(&p, 1UL, 0UL, "News");
    stats_told_graph(&p, 3, TG_MTPROTO_GRAPH_LATER, "tokenX", 5UL);
    stats_told_graph(&p, 4, TG_MTPROTO_GRAPH_NONE, "why", 3UL);
    ok = stats_waits(&p) == 3 && strcmp(p.graph[3].token, "token") == 0 &&
         !p.graph[4].there;
    stats_told_graph(&p, 3, TG_MTPROTO_GRAPH_JSON, good,
                     (unsigned long)sizeof(good) - 1UL);
    ok = ok && stats_waits(&p) == -1 && p.graph[3].there &&
         p.graph[3].c.rows == 3;
    stats_close(&p);
    if (!ok) {
        puts("stats self-test: a graph that comes later");
        return 1;
    }
    return 0;
}
#endif
