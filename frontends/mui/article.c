/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * An article read inside the program (article.h): its pieces kept one after
 * the other, measured once for a width, and only those in sight drawn.
 */

#include "article.h"

#include "tg_gui.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"

#include <stdlib.h>
#include <string.h>

#define AR_PAD 24
#define AR_MOST 640 /* longer lines are hard to read */
#define AR_GAP 12
#define AR_IN 14    /* a quote's words, or a code's, in their box */
#define AR_HIGH 640 /* a picture at most */

void article_open(article_page *p, unsigned long peer, const char *url,
                  const char *title)
{
    article_close(p);
    p->on = 1;
    p->peer = peer;
    strncpy(p->url, url, sizeof(p->url) - 1U);
    strncpy(p->title, title, sizeof(p->title) - 1U);
}

void article_close(article_page *p)
{
    int k;

    for (k = 0; k < p->count; ++k) {
        free(p->piece[k].text);
        free(p->piece[k].photo);
    }
    free(p->piece);
    memset(p, 0, sizeof(*p));
}

/* ---- As it is told ---- */

static article_piece *ar_add(article_page *p, int kind)
{
    article_piece *a;

    if (p->count == p->room) {
        int room = p->room + 64;

        a = (article_piece *)realloc(p->piece, (size_t)room * sizeof(*a));
        if (a == 0) {
            return 0;
        }
        p->piece = a;
        p->room = room;
    }
    a = &p->piece[p->count++];
    memset(a, 0, sizeof(*a));
    a->kind = kind;
    p->total = 0;
    return a;
}

static void ar_told_piece(void *data, int kind, const char *utf8,
                          unsigned long when)
{
    static char text[TG_GUI_MSG_TEXT_MAX + 24];
    article_piece *a;

    if (kind != TG_MTPROTO_ARTICLE_LINE && when == 0UL &&
        utf8[strspn(utf8, " \n")] == '\0') {
        return; /* a place to jump to, without words */
    }
    a = ar_add((article_page *)data, kind);
    if (a == 0) {
        return;
    }
    tg_gui_driver_text_from_utf8(text, TG_GUI_MSG_TEXT_MAX, utf8);
    if (when != 0UL) {
        int y;
        int m;
        int d;

        dv_date_of(DV_DAY_OF(when), &y, &m, &d);
        sprintf(text + strlen(text), "%s%02d.%02d.%04d",
                text[0] != '\0' ? "  \267  " : "", d % 100, m % 100,
                y % 10000);
    }
    a->text = (char *)malloc(strlen(text) + 1U);
    if (a->text != 0) {
        strcpy(a->text, text);
    }
}

static void ar_told_picture(void *data, unsigned long id_hi,
                            unsigned long id_lo, int film)
{
    article_piece *a = ar_add((article_page *)data, ARTICLE_PICTURE);

    if (a != 0) {
        a->id_hi = id_hi;
        a->id_lo = id_lo;
        a->film = film;
    }
}

static void ar_told_photo(void *data, const tg_mtproto_photo_meta *photo)
{
    article_page *p = (article_page *)data;
    int k;

    for (k = 0; k < p->count && photo->has_photo; ++k) {
        article_piece *a = &p->piece[k];

        if (a->kind != ARTICLE_PICTURE || a->photo != 0 ||
            a->id_hi != photo->id_hi || a->id_lo != photo->id_lo) {
            continue;
        }
        a->photo = (tg_mtproto_photo_meta *)malloc(sizeof(*photo));
        if (a->photo != 0) {
            *a->photo = *photo;
        }
    }
    p->total = 0;
}

void article_sink(article_page *p, tg_mtproto_article_sink *sink)
{
    sink->data = p;
    sink->piece = ar_told_piece;
    sink->picture = ar_told_picture;
    sink->photo = ar_told_photo;
}

int article_step(article_page *p, FILE *stream)
{
    tg_mtproto_article_sink sink;
    int rc;

    if (!p->on || p->state != ARTICLE_WAITS) {
        return 0;
    }
    article_sink(p, &sink);
    rc = tg_gui_session_article(p->url, &sink, stream);
    if (rc == 1) {
        return -1;
    }
    p->state = rc == 0 ? ARTICLE_HERE : ARTICLE_REFUSED;
    return 1;
}

/* ---- As it looks ---- */

static int ar_font(int kind)
{
    return kind == TG_MTPROTO_ARTICLE_TITLE  ? DV_FONT_TITLE
           : kind == TG_MTPROTO_ARTICLE_HEAD ? DV_FONT_BOLD
                                             : DV_FONT_TEXT;
}

static unsigned long ar_ink(int kind)
{
    return kind == TG_MTPROTO_ARTICLE_AUTHOR ||
                   kind == TG_MTPROTO_ARTICLE_CAPTION
               ? DV_C_SUB
           : kind == TG_MTPROTO_ARTICLE_CODE ? DV_C_IN_MONO
                                             : DV_C_FG;
}

static int ar_boxed(int kind)
{
    return kind == TG_MTPROTO_ARTICLE_QUOTE ||
           kind == TG_MTPROTO_ARTICLE_CODE;
}

static void ar_picture_size(article_piece *a, int all)
{
    const tg_mtproto_photo_meta *f = a->photo;
    unsigned long w = f->has_large ? f->large_width : f->width;
    unsigned long h = f->has_large ? f->large_height : f->height;

    if (w == 0UL || h == 0UL || w > 20000UL || h > 20000UL) {
        w = 320UL;
        h = 240UL;
    }
    a->w = w < (unsigned long)all ? (int)w : all;
    a->h = (int)(h * (unsigned long)a->w / w);
    if (a->h > AR_HIGH) {
        a->h = AR_HIGH;
        a->w = (int)(w * (unsigned long)AR_HIGH / h);
    }
    a->w = a->w < 1 ? 1 : a->w;
    a->h = a->h < 1 ? 1 : a->h;
    a->x = (all - a->w) / 2;
}

static int ar_all(int w)
{
    int all = w - 2 * AR_PAD;

    return all > AR_MOST ? AR_MOST : all < 40 ? 40 : all;
}

int article_layout(dv_canvas *c, article_page *p, int w)
{
    int all = ar_all(w);
    int y = AR_PAD;
    int k;

    if (p->total != 0 && p->wide == w) {
        return p->total;
    }
    for (k = 0; k < p->count; ++k) {
        article_piece *a = &p->piece[k];

        a->x = 0;
        a->w = all;
        a->h = 0;
        if (a->kind == ARTICLE_PICTURE) {
            if (a->photo != 0) {
                ar_picture_size(a, all);
            }
        } else if (a->kind == TG_MTPROTO_ARTICLE_LINE) {
            a->h = 1;
        } else if (a->text != 0 && a->text[0] != '\0') {
            int in = ar_boxed(a->kind) ? AR_IN : 0;

            a->h = dv_text_block_in(c, ar_font(a->kind), 0UL, 0UL, 0, 0,
                                    all - 2 * in, a->text, 0) +
                   (in != 0 ? 14 : 0);
            y += a->kind == TG_MTPROTO_ARTICLE_HEAD && k > 0 ? 8 : 0;
        }
        /* what is under a picture belongs to it */
        if (a->kind == TG_MTPROTO_ARTICLE_CAPTION && k > 0 && a->h != 0 &&
            p->piece[k - 1].kind == ARTICLE_PICTURE) {
            y -= 4;
        }
        a->y = y;
        y += a->h != 0 ? a->h + AR_GAP : 0;
    }
    p->wide = w;
    p->total = y - AR_GAP + AR_PAD;
    return p->total;
}

static void ar_picture(dv_canvas *c, article_piece *a, int x, int y)
{
    static tg_gui_message m; /* what a picture is asked for with */
    const unsigned char *rgb;

    memset(&m, 0, sizeof(m));
    m.has_photo = 1;
    m.photo_id_hi = a->id_hi;
    m.photo_id_lo = a->id_lo;
    m.photo_width = (unsigned long)a->w;
    m.photo_height = (unsigned long)a->h;
    tg_gui_session_story_photo(a->photo, 0); /* others may have taken over */
    rgb = c->photo != 0 ? c->photo(c, &m, a->w, a->h) : 0;
    if (rgb != 0) {
        c->rgb(c, x, y, a->w, a->h, rgb, a->w * 3);
    } else {
        c->fill(c, x, y, a->w, a->h, DV_C_HOLE);
    }
    if (a->film) {
        int size = dv_icon_size(DV_ICON_PLAY);

        dv_round(c, x + a->w / 2 - 22, y + a->h / 2 - 22, 44, 44, 22, 22, 22,
                 22, 0x000000UL, 130);
        dv_icon(c, DV_ICON_PLAY, x + (a->w - size) / 2,
                y + (a->h - size) / 2, 0xffffffUL);
    }
}

void article_paint(dv_canvas *c, article_page *p, int x, int y, int w, int h,
                   int scroll)
{
    int left = x + (w - ar_all(w)) / 2;
    int k;

    c->fill(c, x, y, w, h, DV_C_BG);
    if (p->state != ARTICLE_HERE) {
        char says[96];
        int wide;

        if (p->state == ARTICLE_WAITS) {
            tg_locale_format(says, sizeof(says), TG_STR(MSG_ST_OPENING),
                             p->title);
        } else {
            sprintf(says, "%.90s", TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        }
        wide = dv_text_block_width(c, w - 20, says);
        (void)dv_text_block(c, DV_C_SUB, DV_C_SUB, x + (w - wide) / 2,
                            y + h / 2 - c->height[DV_FONT_TEXT] / 2, w - 20,
                            says, 1);
        return;
    }
    y -= scroll;
    for (k = 0; k < p->count; ++k) {
        article_piece *a = &p->piece[k];
        int at = left + a->x;
        int top = y + a->y;
        int in = 0;

        if (a->h == 0 || top + a->h <= c->clip_y ||
            top >= c->clip_y + c->clip_h) {
            continue;
        }
        if (a->kind == ARTICLE_PICTURE) {
            ar_picture(c, a, at, top);
            continue;
        }
        if (a->kind == TG_MTPROTO_ARTICLE_LINE) {
            c->fill(c, at + a->w / 4, top, a->w / 2, 1, DV_C_LINE);
            continue;
        }
        if (ar_boxed(a->kind)) {
            in = AR_IN;
            dv_round(c, at, top, a->w, a->h, 5, 5, 5, 5, DV_C_ACTIVE, 26);
            if (a->kind == TG_MTPROTO_ARTICLE_QUOTE) {
                c->fill(c, at, top, 3, a->h, DV_C_ACTIVE);
            }
        }
        (void)dv_text_block_in(c, ar_font(a->kind), ar_ink(a->kind),
                               DV_C_ACTIVE_TEXT, at + in,
                               top + (in != 0 ? 7 : 0), a->w - 2 * in,
                               a->text, 1);
    }
}

int article_at(dv_canvas *c, article_page *p, int w, int x, int y,
               char url[DV_URL_MAX])
{
    int left = (w - ar_all(w)) / 2;
    int k;

    url[0] = '\0';
    for (k = 0; k < p->count && p->state == ARTICLE_HERE; ++k) {
        const article_piece *a = &p->piece[k];
        int in = ar_boxed(a->kind) ? AR_IN : 0;

        if (y < a->y || y >= a->y + a->h || x < left + a->x ||
            x >= left + a->x + a->w) {
            continue;
        }
        if (a->kind == ARTICLE_PICTURE) {
            if (a->film) {
                strcpy(url, p->url);
            }
        } else if (a->text != 0) {
            (void)dv_text_block_link(c, ar_font(a->kind), left + a->x + in,
                                     a->y + (in != 0 ? 7 : 0), a->w - 2 * in,
                                     a->text, x, y, url);
        }
        return url[0] != '\0';
    }
    return 0;
}
