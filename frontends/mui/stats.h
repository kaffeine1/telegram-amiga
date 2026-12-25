/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The statistics of a channel, a supergroup or one message: the graphs read
 * out of Telegram's JSON (stats.c), and the page that shows them
 * (dv_chart.c).
 */

#ifndef STATS_H
#define STATS_H

#include "dv.h"
#include "tg_mtproto_login.h"

#include <stdio.h>

/* ---- One graph ---- */

#define CHART_LINES 24
#define CHART_ROWS 4000 /* more than these: the latest ones */
#define CHART_NAME 40

#define CHART_LINE 0
#define CHART_BAR 1
#define CHART_AREA 2
#define CHART_STEP 3

typedef struct chart_line {
    char id[12];
    char name[CHART_NAME];
    int type;
    unsigned long rgb;
    int off; /* hidden with its button */
    long *value;
} chart_line;

typedef struct chart {
    int rows; /* 0 = nothing was read */
    int count;
    unsigned long *when; /* seconds; or plain numbers, with `hours` */
    int hours;           /* the hours of a day, 0 to 23 */
    int percentage;
    int stacked;
    int apart; /* two lines, each on its own scale */
    chart_line line[CHART_LINES];
    /* as it was drawn last */
    unsigned char *pixels;
    int w;
    int h;
    unsigned long drawn; /* which lines it has */
} chart;

/* 0 = read; else nothing is kept. */
int chart_read(chart *c, const char *json, unsigned long length);
void chart_free(chart *c);
/* A line's button; the last one that shows stays. 1 = changed. */
int chart_turn(chart *c, int line);

/* A value of a row; the lines that show together make 100%. */
long chart_value(const chart *c, int line, int row);
/* "1234", "12.3K", "4.5M". */
void chart_short(char out[16], double v);

/* ---- The page ---- */

#define STATS_WAITS 0
#define STATS_HERE 1
#define STATS_REFUSED 2 /* why */

typedef struct stats_graph {
    int there;   /* Telegram has one, or may have */
    char *token; /* it comes later: what to ask for it with */
    chart c;
    int y; /* on the page */
    int legend_y;
} stats_graph;

typedef struct stats_value {
    int there;
    int share;
    double now;
    double was;
} stats_value;

typedef struct stats_page {
    int on;
    unsigned long peer;
    unsigned long msg; /* 0 = the whole chat's */
    int state;
    int what; /* TG_MTPROTO_STATS_* */
    char why[48];
    char title[96];
    unsigned long period[2];
    stats_value value[TG_MTPROTO_STATS_VALUES + 1];
    stats_graph graph[TG_MTPROTO_STATS_GRAPHS];
    unsigned long wait; /* no question before this moment */
    int tries;
    int total; /* its height, for `w` */
    int w;
    /* under the pointer: which graph (-1 = none), its row, or a button */
    int over;
    int row;
    int button;
} stats_page;

/* `title` as it is shown. Nothing is asked yet. */
void stats_open(stats_page *p, unsigned long peer, unsigned long msg,
                const char *title);
void stats_close(stats_page *p);
/* The next question, `now` in seconds; 1 = there is something new. */
int stats_step(stats_page *p, unsigned long now, FILE *stream);
/* Which graph is still to be asked for, -1 = none. */
int stats_waits(const stats_page *p);
/* What Telegram tells, for tests too. */
void stats_told_value(void *data, int which, int share, double now,
                      double was);
void stats_told_graph(void *data, int which, int what, const char *text,
                      unsigned long length);
const char *stats_value_name(int what, int which);
const char *stats_graph_name(int what, int which);
int stats_self_test(void);

/* ---- Drawn (dv_chart.c) ---- */

int stats_layout(dv_canvas *c, stats_page *p, int w);
void stats_paint(dv_canvas *c, stats_page *p, int x, int y, int w, int h,
                 int scroll);
/* The pointer at (x, y) of the page, x -1 = it left. 1 = drawn again. */
int stats_move(dv_canvas *c, stats_page *p, int x, int y);
/* A press there. 1 = drawn again. */
int stats_press(dv_canvas *c, stats_page *p, int x, int y);

#endif
