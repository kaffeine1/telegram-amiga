/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Where the pictures of an album go: in rows as wide as the bubble, or a
 * tall one at the left with the others in a pile beside it. Every way to
 * share them out is weighed, and the one nearest to a good shape is taken.
 */

#include "dv.h"

#define DV_ALBUM_ROW 4       /* the most in one row */
#define DV_ALBUM_SMALL 75    /* a side under this is too small to see */
#define DV_ALBUM_SHAPE_MIN 0.6
#define DV_ALBUM_SHAPE_MAX 2.0

/* How far from good a height is, small sides counted. */
static double dv_album_cost(double total, double want, double least)
{
    double cost = (total > want ? total - want : want - total) / want;

    if (least < (double)DV_ALBUM_SMALL) {
        cost += 0.3 + ((double)DV_ALBUM_SMALL - least) /
                          (double)DV_ALBUM_SMALL;
    }
    return cost;
}

/* The width over the height of picture k, within what is good to see. */
static double dv_album_shape(const dv_cell *cell, int k)
{
    double r = cell[k].w > 0 && cell[k].h > 0
                   ? (double)cell[k].w / (double)cell[k].h
                   : 4.0 / 3.0;

    return r < DV_ALBUM_SHAPE_MIN   ? DV_ALBUM_SHAPE_MIN
           : r > DV_ALBUM_SHAPE_MAX ? DV_ALBUM_SHAPE_MAX
                                    : r;
}

/* Tries every way to go on from picture `at` with rows of 1 to 4. */
typedef struct dv_album_try {
    double shape[DV_ALBUM_MAX];
    int n;
    int w;
    double want;
    int row[DV_ALBUM_MAX];  /* how many in each, so far */
    int best[DV_ALBUM_MAX];
    int best_rows;
    double best_cost;
} dv_album_try;

static double dv_album_row_h(const dv_album_try *t, int at, int count)
{
    double sum = 0.0;
    int k;

    for (k = 0; k < count; ++k) {
        sum += t->shape[at + k];
    }
    return (double)(t->w - (count - 1) * DV_ALBUM_GAP) / sum;
}

static void dv_album_rows(dv_album_try *t, int at, int rows, double total,
                          double least, double worse)
{
    int count;
    int k;

    if (at == t->n) {
        double cost = dv_album_cost(total, t->want, least) + worse;

        if (t->best_rows == 0 || cost < t->best_cost) {
            t->best_cost = cost;
            t->best_rows = rows;
            for (k = 0; k < rows; ++k) {
                t->best[k] = t->row[k];
            }
        }
        return;
    }
    for (count = 1; count <= DV_ALBUM_ROW && at + count <= t->n; ++count) {
        double h = dv_album_row_h(t, at, count);
        double low = h < least ? h : least;

        for (k = 0; k < count; ++k) {
            double w = h * t->shape[at + k];

            low = w < low ? w : low;
        }
        t->row[rows] = count;
        /* the big ones are better on top */
        dv_album_rows(t, at + count, rows + 1,
                      total + h + (rows > 0 ? (double)DV_ALBUM_GAP : 0.0),
                      low,
                      worse + (rows > 0 && t->row[rows - 1] > count ? 0.15
                                                                    : 0.0));
    }
}

int dv_album_layout(dv_cell *cell, int n, int w)
{
    dv_album_try t;
    double pile = 0.0;  /* the height of the pile, one wide */
    double pile_w;
    double squeeze = 1.0;
    int most = w * 13 / 10;
    int total = 0;
    int at = 0;
    int k;

    if (n < 1 || n > DV_ALBUM_MAX) {
        return 0;
    }
    for (k = 0; k < n; ++k) {
        t.shape[k] = dv_album_shape(cell, k);
        pile += k > 0 ? 1.0 / t.shape[k] : 0.0;
    }
    t.n = n;
    t.w = w;
    t.want = n == 2 ? (double)w * 0.75 : (double)w;
    t.best_rows = 0;
    t.best_cost = 0.0;
    dv_album_rows(&t, 0, 0, 0.0, (double)w, 0.0);
    if ((n == 3 || n == 4) && t.shape[0] < 1.2) {
        double gaps = (double)((n - 2) * DV_ALBUM_GAP);
        double h;
        double least;

        pile_w = ((double)(w - DV_ALBUM_GAP) - t.shape[0] * gaps) /
                 (1.0 + t.shape[0] * pile);
        h = pile_w * pile + gaps;
        least = pile_w;
        for (k = 1; k < n; ++k) {
            double one = pile_w / t.shape[k];

            least = one < least ? one : least;
        }
        if (h <= (double)most &&
            dv_album_cost(h, t.want, least) < t.best_cost) {
            int left = w - DV_ALBUM_GAP - (int)(pile_w + 0.5);

            total = (int)(h + 0.5);
            cell[0].x = 0;
            cell[0].y = 0;
            cell[0].w = left;
            cell[0].h = total;
            for (k = 1; k < n; ++k) {
                cell[k].x = left + DV_ALBUM_GAP;
                cell[k].y = at;
                cell[k].w = w - left - DV_ALBUM_GAP;
                cell[k].h = k == n - 1 ? total - at
                                       : (int)(pile_w / t.shape[k] + 0.5);
                at += cell[k].h + DV_ALBUM_GAP;
            }
            return total;
        }
    }
    { /* too high: every row gives something */
        double high = 0.0;

        for (k = 0; k < t.best_rows; ++k) {
            high += dv_album_row_h(&t, at, t.best[k]);
            at += t.best[k];
        }
        if (high > (double)most) {
            squeeze = (double)most / high;
        }
    }
    at = 0;
    for (k = 0; k < t.best_rows; ++k) {
        double row_h = dv_album_row_h(&t, at, t.best[k]);
        int h = (int)(row_h * squeeze + 0.5);
        int x = 0;
        int i;

        total += k > 0 ? DV_ALBUM_GAP : 0;
        for (i = 0; i < t.best[k]; ++i) {
            dv_cell *b = &cell[at + i];

            b->x = x;
            b->y = total;
            b->w = i == t.best[k] - 1 ? w - x
                                      : (int)(row_h * t.shape[at + i] + 0.5);
            b->h = h;
            x += b->w + DV_ALBUM_GAP;
        }
        at += t.best[k];
        total += h;
    }
    return total;
}
