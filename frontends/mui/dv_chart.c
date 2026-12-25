/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The page with the statistics: its numbers, then one graph under the
 * other (stats.h). A graph is made once into pixels of its own and kept
 * while it is in sight; what follows the pointer is drawn over it.
 */

#include "stats.h"

#include "column.h"
#include "tg_locale.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CH_PAD 24
#define CH_MOST 760  /* wider lines are hard to follow */
#define CH_GUTTER 46 /* the values beside a graph */
#define CH_PLOT 200
#define CH_DATES 24
#define CH_TITLE 44
#define CH_CELL 52  /* a number and what it is */
#define CH_GAP 10   /* the ground between two parts */
#define CH_PILL 28  /* the button of a line */
#define CH_PILL_GAP 8
#define CH_PARTS 5  /* lines across a graph */
#define CH_BOX_ROW 20
#define CH_BOX_ROWS 10 /* in the box by the pointer */

/* ---- Scales ---- */

typedef struct ch_scale {
    double from;
    double step; /* CH_PARTS of them */
} ch_scale;

static int ch_kind(const chart *c)
{
    int k;

    for (k = 0; k < c->count && c->line[k].off; ++k) {
    }
    k = k < c->count ? c->line[k].type : CHART_LINE;
    return c->percentage ? CHART_AREA : k;
}

/* The values of a row over one another, as an area or a bar has them. */
static double ch_sum(const chart *c, int row)
{
    double all = 0.0;
    int k;

    for (k = 0; k < c->count; ++k) {
        if (!c->line[k].off && c->line[k].value[row] > 0L) {
            all += (double)c->line[k].value[row];
        }
    }
    return all;
}

static ch_scale ch_round(double from, double to)
{
    static const double nice[8] = {1.0, 2.0, 3.0, 4.0,
                                   5.0, 6.0, 8.0, 10.0};
    ch_scale s;
    double ten = 1.0;
    int k = 0;

    for (;;) { /* the least step that reaches the top */
        s.step = nice[k] * ten;
        s.from = floor(from / s.step) * s.step;
        if (s.from + CH_PARTS * s.step >= to || ten > 1e15) {
            return s;
        }
        if (++k == 8) {
            k = 1;
            ten *= 10.0;
        }
    }
}

/* What a line is measured by. */
static ch_scale ch_scale_of(const chart *c, int line)
{
    ch_scale s;
    double from = 0.0;
    double to = 0.0;
    int any = 0;
    int kind = ch_kind(c);
    int i;
    int k;

    if (c->percentage) {
        s.from = 0.0;
        s.step = 100.0 / CH_PARTS;
        return s;
    }
    for (i = 0; i < c->rows; ++i) {
        if (kind == CHART_BAR || kind == CHART_AREA) {
            double v = ch_sum(c, i);

            to = v > to ? v : to;
            continue;
        }
        for (k = 0; k < c->count; ++k) {
            double v = (double)c->line[k].value[i];

            if (c->apart ? k != line : c->line[k].off) {
                continue;
            }
            from = !any || v < from ? v : from;
            to = !any || v > to ? v : to;
            any = 1;
        }
    }
    return ch_round(from, to);
}

static double ch_y(const ch_scale *s, double v, int h)
{
    return h - (v - s->from) / (CH_PARTS * s->step) * h;
}

/* ---- The pixels ---- */

/* One more part of a pixel: parts side by side, none over another. */
static void ch_mix(unsigned char *p, unsigned long rgb, int part)
{
    int had = p[0];
    int all = had + part;
    int k;

    if (part <= 0 || had >= 255) {
        return;
    }
    for (k = 0; k < 3; ++k) {
        int v = (int)(rgb >> (16 - 8 * k) & 0xffUL);

        p[1 + k] = (unsigned char)((p[1 + k] * had + v * part) / all);
    }
    p[0] = (unsigned char)(all > 255 ? 255 : all);
}

/* The same over what is there. */
static void ch_over(unsigned char *p, unsigned long rgb, int part)
{
    int under = p[0] * (255 - part) / 255;
    int all = under + part;
    int k;

    if (part <= 0) {
        return;
    }
    for (k = 0; k < 3; ++k) {
        int v = (int)(rgb >> (16 - 8 * k) & 0xffUL);

        p[1 + k] = (unsigned char)((p[1 + k] * under + v * part) / all);
    }
    p[0] = (unsigned char)all;
}

/* The column at x filled between two heights. */
static void ch_span(chart *c, int x, double top, double bottom,
                    unsigned long rgb)
{
    int y;

    top = top < 0.0 ? 0.0 : top;
    bottom = bottom > c->h ? c->h : bottom;
    for (y = (int)top; y < c->h && y < bottom; ++y) {
        double a = top > y ? top : y;
        double b = bottom < y + 1 ? bottom : y + 1;

        ch_mix(c->pixels + ((size_t)y * (size_t)c->w + (size_t)x) * 4U, rgb,
               (int)((b - a) * 255.0 + 0.5));
    }
}

static void ch_stack(chart *c, const ch_scale *s, int bars)
{
    int x;

    for (x = 0; x < c->w; ++x) {
        double at = 0.0; /* between a row and the next */
        double all;
        double sum = 0.0;
        int row;
        int next;
        int k;

        if (bars || c->rows == 1) {
            int end = (int)((double)(x + 1) * c->rows / c->w);

            row = (int)((double)x * c->rows / c->w);
            for (k = row + 1; k < end; ++k) { /* the tallest of several */
                row = ch_sum(c, k) > ch_sum(c, row) ? k : row;
            }
            next = row;
        } else {
            at = (double)x * (c->rows - 1) / (c->w > 1 ? c->w - 1 : 1);
            row = (int)at;
            row = row > c->rows - 2 ? c->rows - 2 : row;
            next = row + 1;
            at -= row;
        }
        all = c->percentage
                  ? ch_sum(c, row) * (1.0 - at) + ch_sum(c, next) * at
                  : 0.0;
        for (k = 0; k < c->count; ++k) {
            double a = (double)c->line[k].value[row];
            double b = (double)c->line[k].value[next];
            double v = (a > 0.0 ? a : 0.0) * (1.0 - at) +
                       (b > 0.0 ? b : 0.0) * at;

            if (c->line[k].off || v <= 0.0) {
                continue;
            }
            v = c->percentage ? v * 100.0 / all : v;
            ch_span(c, x, ch_y(s, sum + v, c->h), ch_y(s, sum, c->h),
                    c->line[k].rgb);
            sum += v;
        }
    }
}

/* A piece of a line two pixels thick, its shape put into the mask. */
static void ch_piece(const chart *c, unsigned char *mask, double x0,
                     double y0, double x1, double y1)
{
    double dx = x1 - x0;
    double dy = y1 - y0;
    double len = dx * dx + dy * dy;
    int from = (int)floor((x0 < x1 ? x0 : x1) - 2.0);
    int to = (int)ceil((x0 < x1 ? x1 : x0) + 2.0);
    int x;
    int y;

    from = from < 0 ? 0 : from;
    to = to >= c->w ? c->w - 1 : to;
    for (x = from; x <= to; ++x) {
        double a = x + 0.5 - 2.0;
        double b = x + 0.5 + 2.0;
        double ya;
        double yb;
        int low;
        int high;

        /* where the line is beside this column, two pixels more */
        a = a < x0 ? x0 : a > x1 ? x1 : a;
        b = b < x0 ? x0 : b > x1 ? x1 : b;
        ya = dx > 0.0 ? y0 + dy * (a - x0) / dx : y0;
        yb = dx > 0.0 ? y0 + dy * (b - x0) / dx : y1;
        low = (int)floor((ya < yb ? ya : yb) - 2.0);
        high = (int)ceil((ya < yb ? yb : ya) + 2.0);
        low = low < 0 ? 0 : low;
        high = high >= c->h ? c->h - 1 : high;
        for (y = low; y <= high; ++y) {
            double px = x + 0.5 - x0;
            double py = y + 0.5 - y0;
            double t = len > 0.0 ? (px * dx + py * dy) / len : 0.0;
            double part;
            unsigned char *m = mask + (size_t)y * (size_t)c->w + (size_t)x;

            t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
            px -= t * dx;
            py -= t * dy;
            part = 1.5 - sqrt(px * px + py * py);
            part = part < 0.0 ? 0.0 : part > 1.0 ? 1.0 : part;
            if (part * 255.0 > *m) {
                *m = (unsigned char)(part * 255.0);
            }
        }
    }
}

/* Where a row stands, 0 to w. */
static double ch_x(const chart *c, int row, int w)
{
    int kind = ch_kind(c);

    return kind == CHART_BAR || kind == CHART_STEP || c->rows == 1
               ? (row + 0.5) * w / c->rows
               : 1.0 + (double)row * (w - 2) / (c->rows - 1);
}

static void ch_trace(chart *c, int line, unsigned char *mask)
{
    const long *v = c->line[line].value;
    ch_scale s = ch_scale_of(c, line);
    double wide = (double)c->w / c->rows;
    double x0 = 0.0;
    double y0 = 0.0;
    int i;

    memset(mask, 0, (size_t)c->w * (size_t)c->h);
    for (i = 0; i < c->rows; ++i) {
        double x = ch_x(c, i, c->w);
        double y = ch_y(&s, (double)v[i], c->h);

        /* the line's middle stays inside */
        y = y < 1.0 ? 1.0 : y > c->h - 1.0 ? c->h - 1.0 : y;
        if (c->line[line].type == CHART_STEP || c->rows == 1) {
            if (i > 0) {
                ch_piece(c, mask, x0, y0, x - wide / 2.0, y);
            }
            ch_piece(c, mask, x - wide / 2.0, y, x + wide / 2.0, y);
            x0 = x + wide / 2.0;
        } else {
            if (i > 0) {
                ch_piece(c, mask, x0, y0, x, y);
            }
            x0 = x;
        }
        y0 = y;
    }
    for (i = 0; i < c->w * c->h; ++i) {
        ch_over(c->pixels + (size_t)i * 4U, c->line[line].rgb, mask[i]);
    }
}

/* Made again only when its size or its lines have changed. */
static int ch_make(chart *c, int w, int h)
{
    unsigned char *mask;
    unsigned long lines = 0UL;
    int kind = ch_kind(c);
    int k;

    for (k = 0; k < c->count; ++k) {
        lines |= c->line[k].off ? 0UL : 1UL << k;
    }
    if (c->pixels != 0 && c->w == w && c->h == h && c->drawn == lines) {
        return 1;
    }
    free(c->pixels);
    c->pixels = (unsigned char *)calloc((size_t)w * (size_t)h, 4U);
    if (c->pixels == 0) {
        return 0;
    }
    c->w = w;
    c->h = h;
    c->drawn = lines;
    if (kind == CHART_BAR || kind == CHART_AREA) {
        ch_scale s = ch_scale_of(c, 0);

        ch_stack(c, &s, kind == CHART_BAR);
        return 1;
    }
    mask = (unsigned char *)malloc((size_t)w * (size_t)h);
    for (k = 0; mask != 0 && k < c->count; ++k) {
        if (!c->line[k].off) {
            ch_trace(c, k, mask);
        }
    }
    free(mask);
    return 1;
}

/* ---- Words ---- */

static void ch_two(char *out, int a, char between, int b)
{
    sprintf(out, "%02d%c%02d", a % 100, between, b % 100);
}

/* A row's moment, in short under the graph. */
static void ch_when(const chart *c, int row, int full, char out[24])
{
    unsigned long at = c->when[row];
    int y;
    int m;
    int d;

    if (c->hours) {
        ch_two(out, (int)at, ':', 0);
        return;
    }
    dv_date_of(DV_DAY_OF(at), &y, &m, &d);
    ch_two(out, d, '.', m);
    if (full) {
        sprintf(out + strlen(out), ".%04d", y % 10000);
    }
    if (c->rows > 1 && c->when[1] - c->when[0] < 86400UL &&
        (full || c->when[c->rows - 1] - c->when[0] <= 2UL * 86400UL)) {
        char *to = full ? out + strlen(out) : out;

        if (full) {
            *to++ = ' ';
        }
        ch_two(to, (int)(at / 3600UL % 24UL), ':', (int)(at / 60UL % 60UL));
    }
}

/* 1,234,567 */
static void ch_whole(char out[24], double v)
{
    double a = v < 0.0 ? -v : v;

    sprintf(out, "%s%lu", v < 0.0 ? "-" : "",
            (unsigned long)((a > 4e9 ? 4e9 : a) + 0.5));
    column_grouped(out, 24UL);
}

static int ch_base(const dv_canvas *c, int font, int y, int h)
{
    return y + (h - c->height[font]) / 2 + c->ascent[font];
}

static void ch_right(dv_canvas *c, int font, unsigned long rgb, int right,
                     int base, const char *text)
{
    unsigned long n = (unsigned long)strlen(text);

    (void)dv_text(c, font, rgb, right - dv_text_width(c, font, text, n),
                  base, text, n);
}

/* ---- A graph ---- */

/* The buttons of the lines, on as many rows as it takes. paint 0 = only
   measured, or with `hx` >= 0 the one at (hx, hy) looked for. The height,
   or which one, -1 = none. */
static int ch_legend(dv_canvas *c, const chart *g, int x, int y, int w,
                     int paint, int over, int hx, int hy)
{
    int left = x;
    int top = y;
    int k;

    if (g->count < 2) {
        return hx >= 0 ? -1 : 0;
    }
    for (k = 0; k < g->count; ++k) {
        const chart_line *l = &g->line[k];
        unsigned long n = (unsigned long)strlen(l->name);
        int wide = dv_text_width(c, DV_FONT_TEXT, l->name, n) + 24;

        wide = wide > w ? w : wide;
        if (left > x && left + wide > x + w) {
            left = x;
            top += CH_PILL + CH_PILL_GAP;
        }
        if (hx >= 0 && hx >= left && hx < left + wide && hy >= top &&
            hy < top + CH_PILL) {
            return k;
        }
        if (paint) {
            int r = CH_PILL / 2;

            dv_round(c, left, top, wide, CH_PILL, r, r, r, r, l->rgb,
                     k == over ? 220 : 255);
            if (l->off) {
                dv_round(c, left + 1, top + 1, wide - 2, CH_PILL - 2, r - 1,
                         r - 1, r - 1, r - 1, DV_C_BG, 255);
            }
            (void)dv_text_cut(c, DV_FONT_TEXT, l->off ? l->rgb : 0xffffffUL,
                              left + 12,
                              ch_base(c, DV_FONT_TEXT, top, CH_PILL),
                              l->name, wide - 22);
        }
        left += wide + CH_PILL_GAP;
    }
    return hx >= 0 ? -1 : top + CH_PILL - y;
}

/* Where its plot is on the page. */
static void ch_plot(const stats_page *p, const stats_graph *g, int *x,
                    int *y, int *w)
{
    int all = p->w - 2 * CH_PAD;

    all = all > CH_MOST ? CH_MOST : all;
    *x = (p->w - all) / 2 + CH_GUTTER;
    *y = g->y + CH_TITLE;
    *w = all - CH_GUTTER - (g->c.apart ? CH_GUTTER : 0);
}

static void ch_axes(dv_canvas *c, const chart *g, int x, int y, int w)
{
    ch_scale s[2];
    char text[24];
    int two = g->apart;
    int last = -1000;
    int every;
    int k;

    s[0] = ch_scale_of(g, 0);
    s[1] = two ? ch_scale_of(g, 1) : s[0];
    for (k = 0; k <= CH_PARTS; ++k) {
        int at = y + CH_PLOT - k * CH_PLOT / CH_PARTS;
        int base = ch_base(c, DV_FONT_SMALL, at - 10, 20);

        c->fill(c, x, at - (k == 0 ? 0 : 1), w, 1, DV_C_LINE);
        if (!two || !g->line[0].off) {
            chart_short(text, s[0].from + k * s[0].step);
            if (g->percentage) {
                strcat(text, "%");
            }
            ch_right(c, DV_FONT_SMALL, two ? g->line[0].rgb : DV_C_SUB,
                     x - 8, base, text);
        }
        if (two && !g->line[1].off) {
            chart_short(text, s[1].from + k * s[1].step);
            (void)dv_text(c, DV_FONT_SMALL, g->line[1].rgb, x + w + 8, base,
                          text, (unsigned long)strlen(text));
        }
    }
    /* as many dates as there is room for, the same rows apart */
    every = (g->rows * 64 + w - 1) / (w > 0 ? w : 1);
    every = every < 1 ? 1 : every;
    for (k = 0; k < g->rows; k += every) {
        int at = x + (int)ch_x(g, k, w);
        int wide;

        ch_when(g, k, 0, text);
        wide = dv_text_width(c, DV_FONT_SMALL, text,
                             (unsigned long)strlen(text));
        at -= wide / 2;
        at = at < x ? x : at > x + w - wide ? x + w - wide : at;
        if (at < last + 10) {
            continue;
        }
        (void)dv_text(c, DV_FONT_SMALL, DV_C_SUB, at,
                      ch_base(c, DV_FONT_SMALL, y + CH_PLOT, CH_DATES), text,
                      (unsigned long)strlen(text));
        last = at + wide;
    }
}

/* The row under the pointer: a line through it, and what it says. */
static void ch_told(dv_canvas *c, const chart *g, int row, int x, int y,
                    int w)
{
    int at = x + (int)ch_x(g, row, w);
    int kind = ch_kind(g);
    double all = ch_sum(g, row);
    int shown[CH_BOX_ROWS];
    char text[24];
    char part[16];
    int count = 0;
    int names = 0;
    int values = 0;
    int bw;
    int bh;
    int bx;
    int k;

    c->fill(c, at, y, 1, CH_PLOT, DV_C_MUTED);
    for (k = 0; k < g->count; ++k) {
        const chart_line *l = &g->line[k];
        int wide;

        if (l->off) {
            continue;
        }
        if (kind == CHART_LINE || kind == CHART_STEP) {
            ch_scale s = ch_scale_of(g, k);
            int dot = y + (int)ch_y(&s, (double)l->value[row], CH_PLOT);

            dv_round(c, at - 5, dot - 5, 10, 10, 5, 5, 5, 5, l->rgb, 255);
            dv_round(c, at - 3, dot - 3, 6, 6, 3, 3, 3, 3, DV_C_BG, 255);
        }
        if (count == CH_BOX_ROWS ||
            (g->count > CH_BOX_ROWS && l->value[row] == 0L)) {
            continue;
        }
        shown[count++] = k;
        wide = dv_text_width(c, DV_FONT_TEXT, l->name,
                             (unsigned long)strlen(l->name));
        names = wide > names ? wide : names;
        ch_whole(text, (double)l->value[row]);
        wide = dv_text_width(c, DV_FONT_BOLD, text,
                             (unsigned long)strlen(text));
        values = wide > values ? wide : values;
    }
    names = names > 200 ? 200 : names;
    names += g->percentage ? 40 : 0;
    ch_when(g, row, 1, text);
    k = dv_text_width(c, DV_FONT_BOLD, text, (unsigned long)strlen(text));
    bw = names + 20 + values;
    bw = (bw < k ? k : bw) + 24;
    bh = 32 + count * CH_BOX_ROW + 6;
    bx = at + 14 + bw > x + w ? at - 14 - bw : at + 14;
    bx = bx < 4 ? 4 : bx;
    dv_round(c, bx, y, bw, bh, 8, 8, 8, 8, DV_C_EDGE, 255);
    dv_round(c, bx + 1, y + 1, bw - 2, bh - 2, 7, 7, 7, 7, DV_C_BG, 255);
    (void)dv_text(c, DV_FONT_BOLD, DV_C_BOLD, bx + 12,
                  ch_base(c, DV_FONT_BOLD, y + 6, 24), text,
                  (unsigned long)strlen(text));
    for (k = 0; k < count; ++k) {
        const chart_line *l = &g->line[shown[k]];
        int top = y + 32 + k * CH_BOX_ROW;
        int left = bx + 12;

        if (g->percentage) {
            double v = l->value[row] > 0L ? (double)l->value[row] : 0.0;

            sprintf(part, "%d%%",
                    all > 0.0 ? (int)(v * 100.0 / all + 0.5) : 0);
            ch_right(c, DV_FONT_BOLD, DV_C_FG, left + 34,
                     ch_base(c, DV_FONT_BOLD, top, CH_BOX_ROW), part);
            left += 40;
        }
        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_FG, left,
                          ch_base(c, DV_FONT_TEXT, top, CH_BOX_ROW), l->name,
                          names - (g->percentage ? 40 : 0));
        ch_whole(text, (double)l->value[row]);
        ch_right(c, DV_FONT_BOLD, l->rgb, bx + bw - 12,
                 ch_base(c, DV_FONT_BOLD, top, CH_BOX_ROW), text);
    }
}

/* ---- The page ---- */

static int ch_values(const stats_page *p)
{
    int n = 0;
    int k;

    for (k = 0; k <= TG_MTPROTO_STATS_VALUES; ++k) {
        n += p->value[k].there;
    }
    return n;
}

int stats_layout(dv_canvas *c, stats_page *p, int w)
{
    int n = ch_values(p);
    int y = 0;
    int k;

    p->w = w;
    if (n > 0) {
        y = CH_TITLE + (n + 1) / 2 * CH_CELL + 10;
    }
    for (k = 0; k < TG_MTPROTO_STATS_GRAPHS; ++k) {
        stats_graph *g = &p->graph[k];

        if (!g->there) {
            continue;
        }
        y += y > 0 ? CH_GAP : 0;
        g->y = y;
        y += CH_TITLE + CH_PLOT + CH_DATES + 10;
        g->legend_y = y;
        if (g->c.rows > 0) {
            int x;
            int top;
            int wide;
            int h;

            ch_plot(p, g, &x, &top, &wide);
            h = ch_legend(c, &g->c, x, y, wide, 0, -1, -1, 0);
            y += h > 0 ? h + 10 : 0;
        }
        y += 6;
    }
    p->total = y;
    return y;
}

static void ch_overview(dv_canvas *c, const stats_page *p, int x, int y,
                        int w)
{
    char text[64];
    char more[24];
    int n = 0;
    int k;

    (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, x,
                      ch_base(c, DV_FONT_BOLD, y, CH_TITLE),
                      TG_STR(MSG_M_STATS_OVERVIEW), w / 2);
    if (p->period[1] != 0UL) {
        int d[6];

        dv_date_of(DV_DAY_OF(p->period[0]), &d[2], &d[1], &d[0]);
        dv_date_of(DV_DAY_OF(p->period[1]), &d[5], &d[4], &d[3]);
        sprintf(text, "%02d.%02d.%04d - %02d.%02d.%04d", d[0] % 100,
                d[1] % 100, d[2] % 10000, d[3] % 100, d[4] % 100,
                d[5] % 10000);
        ch_right(c, DV_FONT_SMALL, DV_C_SUB, x + w,
                 ch_base(c, DV_FONT_SMALL, y, CH_TITLE), text);
    }
    y += CH_TITLE;
    for (k = 0; k <= TG_MTPROTO_STATS_VALUES; ++k) {
        const stats_value *v = &p->value[k];
        int at = x + n % 2 * (w / 2);
        int top = y + n / 2 * CH_CELL;
        int wide;
        double by = v->now - v->was;

        if (!v->there) {
            continue;
        }
        ++n;
        if (v->share) {
            double part = v->was > 0.0 ? v->now * 1000.0 / v->was : 0.0;
            int tenths = part < 0.0      ? 0
                         : part > 1000.0 ? 1000
                                         : (int)(part + 0.5);

            sprintf(text, "%d.%d%%", tenths / 10, tenths % 10);
        } else if (v->now < 100.0 && v->now > -100.0) {
            chart_short(text, v->now);
        } else {
            ch_whole(text, v->now);
        }
        (void)dv_text(c, DV_FONT_BOLD, DV_C_BOLD, at,
                      ch_base(c, DV_FONT_BOLD, top, 24), text,
                      (unsigned long)strlen(text));
        wide = dv_text_width(c, DV_FONT_BOLD, text,
                             (unsigned long)strlen(text));
        if (!v->share && by != 0.0) {
            chart_short(more, by);
            sprintf(text, "%s%s", by > 0.0 ? "+" : "", more);
            if (v->was > 0.0) {
                double part = by * 100.0 / v->was;

                chart_short(more, part < 0.0 ? -part : part);
                sprintf(text + strlen(text), " (%s%%)", more);
            }
            (void)dv_text_cut(c, DV_FONT_SMALL,
                              by > 0.0 ? DV_C_SENT : DV_C_DRAFT,
                              at + wide + 8,
                              ch_base(c, DV_FONT_SMALL, top + 1, 24), text,
                              w / 2 - wide - 12);
        }
        (void)dv_text_cut(c, DV_FONT_SMALL, DV_C_SUB, at,
                          ch_base(c, DV_FONT_SMALL, top + 22, 18),
                          stats_value_name(p->what, k), w / 2 - 10);
    }
}

/* Instead of what is not there. */
static void ch_says(dv_canvas *c, const char *text, int x, int y, int w,
                    int h)
{
    int wide = dv_text_width(c, DV_FONT_TEXT, text,
                             (unsigned long)strlen(text));

    wide = wide > w - 20 ? w - 20 : wide;
    (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + (w - wide) / 2,
                      ch_base(c, DV_FONT_TEXT, y, h), text, wide + 1);
}

void stats_paint(dv_canvas *c, stats_page *p, int x, int y, int w, int h,
                 int scroll)
{
    int all = w - 2 * CH_PAD;
    int left;
    int k;

    all = all > CH_MOST ? CH_MOST : all;
    left = x + (w - all) / 2;
    c->fill(c, x, y, w, h, DV_C_BG);
    if (p->state != STATS_HERE || p->total == 0) {
        char line[96];

        if (p->state == STATS_REFUSED && p->why[0] != '\0') {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), p->why);
        } else {
            sprintf(line, "%.90s",
                    p->state == STATS_WAITS ? TG_STR(MSG_ST_STATS_LOADING)
                    : p->state == STATS_REFUSED
                        ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                        : TG_STR(MSG_M_STATS_NONE));
        }
        ch_says(c, line, x, y, w, h);
        return;
    }
    y -= scroll;
    if (ch_values(p) > 0) {
        ch_overview(c, p, left, y, all);
    }
    for (k = 0; k < TG_MTPROTO_STATS_GRAPHS; ++k) {
        stats_graph *g = &p->graph[k];
        int px;
        int py;
        int pw;

        if (!g->there) {
            continue;
        }
        if (g->y > 0) {
            c->fill(c, x, y + g->y - CH_GAP, w, CH_GAP, DV_C_OVER);
        }
        ch_plot(p, g, &px, &py, &pw);
        if (pw < 40 || !dv_seen(c, x, y + g->y, w,
                                CH_TITLE + CH_PLOT + CH_DATES)) {
            free(g->c.pixels); /* made again when it comes back */
            g->c.pixels = 0;
        } else {
            (void)dv_text_cut(c, DV_FONT_BOLD, DV_C_BOLD, left,
                              ch_base(c, DV_FONT_BOLD, y + g->y, CH_TITLE),
                              stats_graph_name(p->what, k), all);
            if (g->c.rows == 0) {
                ch_says(c, TG_STR(MSG_ST_STATS_LOADING), left, y + py, all,
                        CH_PLOT);
                continue;
            }
            ch_axes(c, &g->c, x + px, y + py, pw);
            if (ch_make(&g->c, pw, CH_PLOT)) {
                c->argb(c, x + px, y + py, pw, CH_PLOT, g->c.pixels, pw * 4);
            }
        }
        if (g->c.rows > 0 && pw >= 40) {
            (void)ch_legend(c, &g->c, x + px, y + g->legend_y, pw, 1,
                            p->over == k ? p->button : -1, -1, 0);
        }
    }
    if (p->over >= 0 && p->row >= 0) { /* over the others */
        const stats_graph *g = &p->graph[p->over];
        int px;
        int py;
        int pw;

        ch_plot(p, g, &px, &py, &pw);
        if (g->there && p->row < g->c.rows && pw >= 40) {
            ch_told(c, &g->c, p->row, x + px, y + py, pw);
        }
    }
}

/* What there is at (x, y) of the page. */
static void ch_find(dv_canvas *c, const stats_page *p, int x, int y,
                    int *over, int *row, int *button)
{
    int k;

    *over = *row = *button = -1;
    if (x < 0 || p->state != STATS_HERE) {
        return;
    }
    for (k = 0; k < TG_MTPROTO_STATS_GRAPHS; ++k) {
        const stats_graph *g = &p->graph[k];
        int px;
        int py;
        int pw;

        if (!g->there || g->c.rows == 0) {
            continue;
        }
        ch_plot(p, g, &px, &py, &pw);
        if (pw < 40) {
            continue;
        }
        if (y >= py && y < py + CH_PLOT && x >= px && x < px + pw) {
            int kind = ch_kind(&g->c);
            int rows = g->c.rows;

            *over = k;
            *row = kind == CHART_BAR || kind == CHART_STEP || rows == 1
                       ? (int)((double)(x - px) * rows / pw)
                       : (int)((double)(x - px) * (rows - 1) / pw + 0.5);
            *row = *row < 0 ? 0 : *row >= rows ? rows - 1 : *row;
            return;
        }
        *button = ch_legend(c, &g->c, px, g->legend_y, pw, 0, -1, x, y);
        if (*button >= 0) {
            *over = k;
            return;
        }
    }
}

int stats_move(dv_canvas *c, stats_page *p, int x, int y)
{
    int over;
    int row;
    int button;
    int same;

    ch_find(c, p, x, y, &over, &row, &button);
    same = over == p->over && row == p->row && button == p->button;
    p->over = over;
    p->row = row;
    p->button = button;
    return !same;
}

int stats_press(dv_canvas *c, stats_page *p, int x, int y)
{
    int moved = stats_move(c, p, x, y);

    return (p->button >= 0 &&
            chart_turn(&p->graph[p->over].c, p->button)) ||
           moved;
}
