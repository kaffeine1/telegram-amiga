/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See walls.h.
 */

#include "walls.h"

#include "account.h"
#include "column.h"
#include "dv_pictures.h"
#include "moves.h"
#include "png.h"
#include "svg.h"
#include "tg_avatar.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WALLS_SIDE 1600         /* a picture's longer side, in memory */
#define WALLS_PATTERN 1000      /* how high a pattern is drawn */
#define WALLS_FILE_MAX 4194304L /* bytes */
#define WALLS_KEPT "data/wallpaper.dat"
#define WALLS_SEND "data/telegram-wall.jpg"

/* One of Telegram's, and as much of it as is here. */
typedef struct walls_one {
    tg_mtproto_wallpaper is;
    dv_paper paper;
    int whole; /* no more of it comes */
    int still; /* and it is only the small picture */
} walls_one;

static struct {
    int chat; /* the gallery is for the open one */
    int from; /* the page it was reached from */
    int count; /* of the gallery, -1 = it was not read */
    dv_info_shot shot[WALLS_MAX];
    dv_paper colors[WALLS_MAX];

    /* the one looked at */
    walls_one see;
    char path[WALLS_PATH]; /* a file of one's own, "" = one of Telegram's */
    dv_paper soft;         /* the same out of focus */
    int blur;
    int go; /* it is taken as soon as it is here */
    dv_info_shot large;
    int theme; /* it is what this look has, 1 = the first */

    /* the looks */
    int themes; /* how many, -1 = not read */
    dv_info_shot look[WALLS_THEMES + 1];
    dv_paper back[WALLS_THEMES];
    dv_dress dress[WALLS_THEMES];
    char face[WALLS_THEMES][16];

    /* behind all chats */
    char file[WALLS_PATH];
    tg_mtproto_wallpaper all; /* is 0 = the file, or nothing */
    int all_file;             /* it has one in WALLS_KEPT */
    int all_blur;

    /* behind the open one */
    walls_one open;
} walls;

/* ---- Reading them ---- */

static void walls_colors(dv_paper *out, const tg_mtproto_wallpaper *p)
{
    memset(out, 0, sizeof(*out));
    out->colors = p->colors;
    memcpy(out->color, p->color, sizeof(out->color));
    out->turn = p->turn;
    out->pattern = p->pattern;
    out->strength = p->strength;
    if (p->pattern && p->strength == 0) {
        out->strength = 50; /* nothing was said of it */
    }
    if (p->pattern && p->colors == 0) {
        out->colors = 4;
        memcpy(out->color, &DV_C_WALL_1, sizeof(out->color));
    }
}

static unsigned char *walls_bytes(const char *path, unsigned long *len)
{
    FILE *f = fopen(path, "rb");
    unsigned char *data = 0;
    long size;

    if (f == 0) {
        return 0;
    }
    if (fseek(f, 0L, SEEK_END) == 0 && (size = ftell(f)) > 0L &&
        size <= WALLS_FILE_MAX && fseek(f, 0L, SEEK_SET) == 0) {
        data = (unsigned char *)malloc((size_t)size);
        if (data != 0 &&
            fread(data, 1U, (size_t)size, f) != (size_t)size) {
            free(data);
            data = 0;
        }
        *len = (unsigned long)size;
    }
    fclose(f);
    return data;
}

/* What a PNG lets through is where the pattern is. */
static unsigned char *walls_png(const unsigned char *data, unsigned long len,
                                int *w, int *h)
{
    unsigned char *black = png_over(data, len, 0, w, h);
    unsigned char *white = black != 0 ? png_over(data, len, 255, w, h) : 0;
    long n = white != 0 ? (long)*w * *h : 0L;
    long k;

    for (k = 0L; k < n; ++k) { /* in the same memory */
        black[k] = (unsigned char)(255 - (white[3L * k] - black[3L * k]));
    }
    if (white == 0) {
        free(black);
        black = 0;
    }
    free(white);
    return black;
}

/* A picture, as large as there is any use for. */
static unsigned char *walls_picture(const char *path, int *w, int *h)
{
    unsigned long len = 0UL;
    unsigned char *data = walls_bytes(path, &len);
    unsigned char *rgb = data != 0 ? png_rgb(data, len, w, h) : 0;
    unsigned char *small;
    int most;
    int to_w;
    int to_h;

    free(data);
    if (rgb == 0) {
        rgb = dv_picture_whole(path, w, h);
    }
    most = rgb == 0 ? 0 : *w > *h ? *w : *h;
    if (most <= WALLS_SIDE) {
        return rgb;
    }
    to_w = (int)((long)*w * WALLS_SIDE / most);
    to_h = (int)((long)*h * WALLS_SIDE / most);
    to_w = to_w < 1 ? 1 : to_w;
    to_h = to_h < 1 ? 1 : to_h;
    small = (unsigned char *)malloc((size_t)to_w * (size_t)to_h * 3U);
    if (small != 0 &&
        dv_picture_shrink(small, rgb, *w, *h, to_w, to_h) != 0) {
        free(small);
        small = 0;
    }
    free(rgb);
    *w = to_w;
    *h = to_h;
    return small;
}

/* The drawing or the picture of a wallpaper, whatever its file is: 1 = it
   is in `out` now. */
static int walls_load(dv_paper *out, const char *path)
{
    unsigned char *pixels = 0;
    unsigned char *data;
    unsigned char *text;
    unsigned long len = 0UL;
    unsigned long got = 0UL;
    int w = 0;
    int h = 0;

    if (!out->pattern) {
        pixels = walls_picture(path, &w, &h);
    } else if ((data = walls_bytes(path, &len)) != 0) {
        if (png_is(data, len)) {
            pixels = walls_png(data, len, &w, &h);
        } else {
            text = moves_gunzip(data, len, &got);
            h = WALLS_PATTERN;
            pixels = text != 0 ? svg_mask((const char *)text, got, h, &w)
                               : svg_mask((const char *)data, len, h, &w);
            free(text);
        }
        free(data);
    }
    if (pixels == 0 || w < 1 || h < 1) {
        free(pixels);
        return 0;
    }
    free(out->pixels);
    out->pixels = pixels;
    out->w = w;
    out->h = h;
    return 1;
}

static void walls_one_free(walls_one *one)
{
    dv_paper_free(&one->paper);
    memset(one, 0, sizeof(*one));
}

static void walls_one_begin(walls_one *one, const tg_mtproto_wallpaper *is)
{
    walls_one_free(one);
    one->is = *is;
    walls_colors(&one->paper, is);
    one->whole = !is->file.has_document;
}

/* Where the small picture of it is, 0 = not here yet. */
static int walls_still(const walls_one *one, char *path, unsigned long size)
{
    return tg_gui_session_request_inline_photo(one->is.file.id_hi,
                                               one->is.file.id_lo) == 2 &&
           tg_gui_session_photo_cache_path(path, size, one->is.file.id_hi,
                                           one->is.file.id_lo,
                                           TG_GUI_PHOTO_KIND_INLINE) == 0;
}

/* Its file, or the small picture when there is no having that, as soon as
   it is here: 1 = there is more of it than before. */
static int walls_more(walls_one *one)
{
    char path[64];
    int rc;

    if (one->whole || !one->is.is) {
        return 0;
    }
    rc = tg_gui_session_moving(one->is.file.id_hi, one->is.file.id_lo, path,
                               sizeof(path));
    if (rc == 1 || (rc == 0 && !tg_gui_session_is_open())) {
        return 0;
    }
    if (rc == 2) {
        one->whole = walls_load(&one->paper, path);
        if (!one->whole) {
            tg_gui_session_moving_bad(one->is.file.id_hi,
                                      one->is.file.id_lo);
        }
        return one->whole;
    }
    if (walls_still(one, path, sizeof(path))) {
        one->whole = one->still = 1;
        return walls_load(&one->paper, path);
    }
    return 0;
}

/* The same picture once more, out of focus. */
static void walls_soften(dv_paper *out, const dv_paper *p)
{
    size_t bytes = (size_t)p->w * (size_t)p->h * 3U;

    dv_paper_free(out);
    if (p->pixels == 0 || p->pattern) {
        return;
    }
    *out = *p;
    out->pixels = (unsigned char *)malloc(bytes);
    if (out->pixels == 0) {
        memset(out, 0, sizeof(*out));
        return;
    }
    memcpy(out->pixels, p->pixels, bytes);
    if (!dv_paper_blur(out)) {
        dv_paper_free(out);
    }
}

/* ---- Behind all chats ---- */

void walls_begin(void)
{
    walls_one_free(&walls.see);
    walls_one_free(&walls.open);
    dv_paper_free(&walls.soft);
    memset(&walls, 0, sizeof(walls));
    walls.count = walls.themes = -1;
    dv_dress_wear(0);
}

const char *walls_file(void)
{
    return walls.file;
}

int walls_line(const char *line)
{
    tg_mtproto_wallpaper p;
    int blur;
    int file;

    if (strncmp(line, "wall=", 5U) == 0) {
        walls.file[0] = '\0';
        strncat(walls.file, line + 5, sizeof(walls.file) - 1U);
        return 1;
    }
    if (strncmp(line, "blur=", 5U) == 0) {
        walls.all_blur = strcmp(line + 5, "on") == 0;
        return 1;
    }
    if (strncmp(line, "paper=", 6U) != 0) {
        return 0;
    }
    memset(&p, 0, sizeof(p));
    if (sscanf(line + 6, "%lx %lx %d %lx %lx %lx %lx %d %d %d %d %d",
               &p.id_hi, &p.id_lo, &p.colors, &p.color[0], &p.color[1],
               &p.color[2], &p.color[3], &p.turn, &p.pattern, &p.strength,
               &blur, &file) == 12 &&
        p.colors >= 0 && p.colors <= 4 && p.strength >= -100 &&
        p.strength <= 100 && (p.colors > 0 || file)) {
        p.is = 1;
        p.pattern = p.pattern != 0;
        p.blur = blur != 0;
        walls.all = p;
        walls.all_file = file != 0;
    }
    return 1;
}

void walls_write(char *out)
{
    const tg_mtproto_wallpaper *p = &walls.all;

    out += sprintf(out, "wall=%s\nblur=%s\n", walls.file,
                   walls.all_blur ? "on" : "off");
    if (p->is) {
        sprintf(out,
                "paper=%lx %lx %d %06lx %06lx %06lx %06lx %d %d %d %d %d\n",
                p->id_hi, p->id_lo, p->colors, p->color[0], p->color[1],
                p->color[2], p->color[3], p->turn, p->pattern, p->strength,
                p->blur, walls.all_file);
    }
}

/* The picture `path`, or Telegram's own colours for "": 0 = it cannot be
   read, and the one before stays. */
static int walls_use(const char *path, int blur)
{
    dv_paper p;

    memset(&p, 0, sizeof(p));
    if (path[0] != '\0' && !walls_load(&p, path)) {
        return 0;
    }
    if (blur && path[0] != '\0') {
        (void)dv_paper_blur(&p);
    }
    dv_wall_set(0, &p);
    memmove(walls.file, path, strlen(path) + 1U);
    walls.all_blur = blur;
    memset(&walls.all, 0, sizeof(walls.all));
    walls.all_file = 0;
    return 1;
}

void walls_start(void)
{
    dv_paper p;

    if (!walls.all.is) {
        /* its volume may be there next time */
        if (walls.file[0] != '\0') {
            (void)walls_use(walls.file, walls.all_blur);
        }
        return;
    }
    walls_colors(&p, &walls.all);
    if (walls.all_file && walls_load(&p, WALLS_KEPT) && walls.all.blur) {
        (void)dv_paper_blur(&p);
    }
    if (dv_paper_is(&p)) {
        dv_wall_set(0, &p);
    }
}

/* The photos on the disk may be cleared, this one stays. */
static int walls_keep(const char *from)
{
    unsigned long len = 0UL;
    unsigned char *data = walls_bytes(from, &len);
    FILE *f = data != 0 ? fopen(WALLS_KEPT, "wb") : 0;
    int ok = 0;

    if (f != 0) {
        ok = fwrite(data, 1U, (size_t)len, f) == (size_t)len;
        ok = fclose(f) == 0 && ok;
    }
    free(data);
    return ok;
}

/* The one looked at goes behind all chats, now that all of it is here. */
static int walls_take(void)
{
    walls_one *one = &walls.see;
    char path[64];

    walls.go = 0;
    walls.all_file = 0;
    if (one->paper.pixels != 0) {
        path[0] = '\0';
        if (one->still ? walls_still(one, path, sizeof(path))
                       : tg_gui_session_moving(one->is.file.id_hi,
                                               one->is.file.id_lo, path,
                                               sizeof(path)) == 2) {
            walls.all_file = walls_keep(path);
        }
        if (walls.blur && walls.soft.pixels == 0) {
            walls_soften(&walls.soft, &one->paper);
        }
    }
    walls.all = one->is;
    walls.all.blur = walls.blur;
    walls.file[0] = '\0';
    if (walls.blur && walls.soft.pixels != 0) {
        dv_wall_set(0, &walls.soft);
        memset(&walls.soft, 0, sizeof(walls.soft));
    } else {
        dv_wall_set(0, &one->paper);
        memset(&one->paper, 0, sizeof(one->paper));
    }
    walls_one_free(one);
    return WALLS_SET;
}

/* ---- Behind the open chat ---- */

/* The same wallpaper, whenever its file was asked for. */
static int walls_same(const tg_mtproto_wallpaper *a,
                      const tg_mtproto_wallpaper *b)
{
    return a->is && b->is && a->id_hi == b->id_hi && a->id_lo == b->id_lo &&
           a->file.id_hi == b->file.id_hi && a->file.id_lo == b->file.id_lo &&
           a->colors == b->colors && a->turn == b->turn &&
           a->strength == b->strength && a->pattern == b->pattern &&
           a->blur == b->blur &&
           memcmp(a->color, b->color, sizeof(a->color)) == 0;
}

/* The one of the two looks a theme has that goes with the window. */
static const tg_mtproto_theme_look *walls_look(const tg_mtproto_chat_theme *t)
{
    int dark = dv_dark() ? TG_MTPROTO_THEME_DARK : TG_MTPROTO_THEME_LIGHT;

    return t->look[dark].is ? &t->look[dark] : &t->look[!dark];
}

static const tg_mtproto_theme_look *walls_named(const char *emoji)
{
    const tg_mtproto_chat_theme *t;
    int k;

    for (k = 0; emoji[0] != '\0' && (t = tg_gui_session_theme(k)) != 0;
         ++k) {
        if (strcmp(t->emoji, emoji) == 0) {
            return walls_look(t);
        }
    }
    return 0;
}

static void walls_dress(dv_dress *out, const tg_mtproto_theme_look *l)
{
    memset(out, 0, sizeof(*out));
    if (l != 0) {
        out->is = 1;
        out->accent = l->accent;
        out->own = l->own;
        out->colors = l->colors;
        memcpy(out->color, l->color, sizeof(out->color));
    }
}

static int walls_same_dress(const dv_dress *a, const dv_dress *b)
{
    return a->is == b->is && a->accent == b->accent && a->own == b->own &&
           a->colors == b->colors &&
           memcmp(a->color, b->color, sizeof(a->color)) == 0;
}

static int walls_chat_paper(const tg_mtproto_wallpaper *now);

int walls_chat(void)
{
    const tg_mtproto_wallpaper *now = tg_gui_session_chat_wall(0);
    const tg_mtproto_theme_look *l = walls_named(tg_gui_session_chat_theme());
    const tg_mtproto_theme_look *of = now != 0 ? walls_named(now->emoji) : 0;
    dv_dress d;
    int new_dress;

    if (of != 0 && of->paper.is) {
        now = &of->paper; /* it is that theme's */
    } else if (now == 0 && l != 0 && l->paper.is) {
        now = &l->paper;
    }
    walls_dress(&d, l);
    new_dress = !walls_same_dress(&d, dv_dress_worn());
    if (new_dress) {
        dv_dress_wear(&d);
    }
    return walls_chat_paper(now) || new_dress;
}

static int walls_chat_paper(const tg_mtproto_wallpaper *now)
{
    walls_one *one = &walls.open;

    if (now == 0) {
        if (!one->is.is) {
            return 0;
        }
        walls_one_free(one);
        dv_wall_set(1, 0);
        return 1;
    }
    if (!walls_same(now, &one->is)) {
        walls_one_begin(one, now);
        (void)walls_more(one);
    } else if (!walls_more(one)) {
        return 0;
    }
    if (one->is.blur && one->paper.pixels != 0) {
        (void)dv_paper_blur(&one->paper);
    }
    dv_wall_set(1, &one->paper);
    /* that has it now; the colours may be needed again */
    walls_colors(&one->paper, &one->is);
    return 1;
}

/* ---- The pages ---- */

int walls_is(int id)
{
    return id > 0 && id % WALLS_STEP >= WALLS_PAGE &&
           id % WALLS_STEP <= WALLS_LAST;
}

int walls_is_page(int page)
{
    return (page >= WALLS_PAGE && page <= WALLS_PAGE_SEE) ||
           page == WALLS_PAGE_THEMES;
}

const char *walls_title(int page)
{
    return page == WALLS_PAGE_THEMES ||
                   (page == WALLS_PAGE_SEE && walls.theme != 0)
               ? TG_STR(MSG_X_THEME_SELECT)
           : page == WALLS_PAGE_SEE ? TG_STR(MSG_X_WALL_PREVIEW)
                                    : TG_STR(MSG_X_WALL_CHOOSE);
}

int walls_back(int page)
{
    return page == WALLS_PAGE_SEE ? walls.theme != 0 ? WALLS_PAGE_THEMES
                                    : walls.chat     ? WALLS_PAGE_CHAT
                                                     : WALLS_PAGE
           : page != WALLS_PAGE   ? -1
                                  : walls.from;
}

void walls_door(settings *set)
{
    const char *path = walls.file;
    const char *name = path;
    dv_info_row *row = settings_add(set, DV_INFO_LINE, WALLS_PAGE, -1,
                                    TG_STR(MSG_M_CHAT_WALL));

    row->on = 1;
    for (; *path != '\0'; ++path) {
        name = *path == '/' || *path == ':' ? path + 1 : name;
    }
    column_plain(row->value, sizeof(row->value), name);
}

static int walls_read_themes(void)
{
    int n = tg_gui_session_themes(stdout);
    int k;

    walls.themes = n > WALLS_THEMES ? WALLS_THEMES : n;
    for (k = 0; k < walls.themes; ++k) {
        const tg_mtproto_chat_theme *t = tg_gui_session_theme(k);
        const tg_mtproto_theme_look *l = walls_look(t);
        dv_info_shot *shot = &walls.look[k + 1];

        memset(shot, 0, sizeof(*shot));
        shot->id = WALLS_THEME + (k + 1) * WALLS_STEP;
        shot->id_hi = l->paper.file.id_hi;
        shot->id_lo = l->paper.file.id_lo;
        shot->w = (int)l->paper.still.width;
        shot->h = (int)l->paper.still.height;
        walls_dress(&walls.dress[k], l);
        shot->dress = &walls.dress[k];
        walls_colors(&walls.back[k], &l->paper);
        shot->paper = dv_paper_is(&walls.back[k]) ? &walls.back[k] : 0;
        tg_gui_driver_text_from_utf8(walls.face[k], sizeof(walls.face[k]),
                                     t->emoji);
        shot->words = walls.face[k];
    }
    return n < 0 ? -1 : 0;
}

int walls_read(int page)
{
    int n;
    int k;

    if (page == WALLS_PAGE_THEMES) {
        return walls_read_themes();
    }
    walls.chat = page == WALLS_PAGE_CHAT;
    n = tg_gui_session_walls(stdout);
    walls.count = n > WALLS_MAX ? WALLS_MAX : n;
    for (k = 0; k < walls.count; ++k) {
        const tg_mtproto_wallpaper *p = tg_gui_session_wall(k);
        dv_info_shot *shot = &walls.shot[k];

        memset(shot, 0, sizeof(*shot));
        shot->id = WALLS_CELL + k * WALLS_STEP;
        shot->id_hi = p->file.id_hi;
        shot->id_lo = p->file.id_lo;
        shot->w = (int)p->still.width;
        shot->h = (int)p->still.height;
        if (p->colors > 0 || p->pattern) {
            walls_colors(&walls.colors[k], p);
            shot->paper = &walls.colors[k];
        }
    }
    return n < 0 ? -1 : 0;
}

/* The one now in use there; 0 = none of Telegram's. */
static const tg_mtproto_wallpaper *walls_used(void)
{
    return walls.chat      ? tg_gui_session_chat_wall(0)
           : walls.all.is ? &walls.all
                          : 0;
}

static void walls_gallery(settings *set)
{
    const tg_mtproto_wallpaper *used = walls_used();
    dv_info_row *row;
    int k;

    (void)settings_add(set, DV_INFO_LINE, WALLS_FILE, DV_ICON_PHOTO,
                       TG_STR(MSG_X_WALL_FILE));
    if (used != 0 || (!walls.chat && walls.file[0] != '\0')) {
        (void)settings_add(set, DV_INFO_LINE, WALLS_NONE, DV_ICON_CLOSE,
                           walls.chat ? TG_STR(MSG_X_WALL_REMOVE)
                                      : TG_STR(MSG_M_WALL_OFF));
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; k < walls.count; k += DV_INFO_SHOTS_MAX) {
        int left = walls.count - k;
        int i;

        row = settings_add(set, DV_INFO_SHOTS, 0, -1, "");
        row->shot = &walls.shot[k];
        row->shots = left < DV_INFO_SHOTS_MAX ? left : DV_INFO_SHOTS_MAX;
        row->tall = 1;
        for (i = 0; i < row->shots; ++i) {
            const tg_mtproto_wallpaper *p = tg_gui_session_wall(k + i);

            walls.shot[k + i].on = used != 0 && p != 0 &&
                                   (p->id_lo | p->id_hi) != 0UL &&
                                   p->id_lo == used->id_lo &&
                                   p->id_hi == used->id_hi;
        }
    }
}

static void walls_themes(settings *set)
{
    const char *now = tg_gui_session_chat_theme();
    int count = walls.themes > 0 ? walls.themes : 0;
    int k;
    int i;

    memset(&walls.look[0], 0, sizeof(walls.look[0]));
    walls.look[0].id = WALLS_THEME;
    walls.look[0].words = TG_STR(MSG_X_THEME_NONE);
    walls.look[0].on = now[0] == '\0';
    for (k = 0; k <= count; k += DV_INFO_SHOTS_MAX) {
        int left = count + 1 - k;
        dv_info_row *row = settings_add(set, DV_INFO_SHOTS, 0, -1, "");

        row->shot = &walls.look[k];
        row->shots = left < DV_INFO_SHOTS_MAX ? left : DV_INFO_SHOTS_MAX;
        row->tall = 1;
        for (i = k > 0 ? k : 1; i < k + row->shots; ++i) {
            const tg_mtproto_chat_theme *t = tg_gui_session_theme(i - 1);

            walls.look[i].on = t != 0 && strcmp(t->emoji, now) == 0;
        }
    }
}

static void walls_seen(settings *set, const tg_gui_state *state)
{
    dv_info_shot *shot = &walls.large;
    const tg_mtproto_wallpaper *is = &walls.see.is;
    dv_info_row *row;
    char words[64];

    memset(shot, 0, sizeof(*shot));
    shot->paper = walls.blur && walls.soft.pixels != 0 ? &walls.soft
                                                       : &walls.see.paper;
    if (is->is && is->file.has_document) {
        shot->id_hi = is->file.id_hi;
        shot->id_lo = is->file.id_lo;
        shot->w = (int)is->still.width;
        shot->h = (int)is->still.height;
    }
    row = settings_add(set, DV_INFO_PAPER, 0, -1,
                       TG_STR(MSG_X_WALL_TRY_1));
    row->text = TG_STR(MSG_X_WALL_TRY_1); /* with its full stop */
    row->sub = TG_STR(MSG_X_WALL_TRY_2);
    row->shot = shot;
    row->shots = 1;
    if (walls.theme != 0) {
        shot->dress = &walls.dress[walls.theme - 1];
        (void)settings_add(set, DV_INFO_MORE, WALLS_APPLY, -1,
                           TG_STR(MSG_X_THEME_APPLY));
        return;
    }
    if (walls.path[0] != '\0' || (is->file.has_document && !is->pattern)) {
        settings_add(set, DV_INFO_SWITCH, WALLS_BLUR, -1,
                     TG_STR(MSG_X_WALL_BLUR))
            ->on = walls.blur;
    }
    (void)settings_add(set, DV_INFO_MORE, WALLS_APPLY, -1,
                       walls.chat ? TG_STR(MSG_X_WALL_FOR_ME)
                                  : TG_STR(MSG_X_WALL_APPLY));
    if (walls.chat) {
        tg_locale_format(words, sizeof(words), TG_STR(MSG_X_WALL_FOR_BOTH),
                         state->title);
        (void)settings_add(set, DV_INFO_MORE, WALLS_BOTH, -1, words);
    }
}

void walls_rows(settings *set, const tg_gui_state *state)
{
    if (set->page == WALLS_PAGE_SEE) {
        walls_seen(set, state);
    } else if (set->page == WALLS_PAGE_THEMES) {
        walls_themes(set);
    } else {
        walls.chat = set->page == WALLS_PAGE_CHAT;
        walls_gallery(set);
    }
}

static void walls_see_free(void)
{
    walls_one_free(&walls.see);
    dv_paper_free(&walls.soft);
    walls.path[0] = '\0';
    walls.blur = walls.go = walls.theme = 0;
}

void walls_end(void)
{
    walls_see_free();
    walls.count = walls.themes = -1;
    tg_gui_session_walls_free();
}

int walls_pick(settings *set, tg_gui_state *state, const char *path)
{
    walls_see_free();
    if (path[0] == '\0' || strlen(path) >= sizeof(walls.path) ||
        !walls_load(&walls.see.paper, path)) {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_M_NO_WALL));
        return WALLS_SHOW;
    }
    strcpy(walls.path, path);
    walls.see.whole = 1;
    set->page = WALLS_PAGE_SEE;
    return WALLS_SHOW;
}

/* A file of one's own to Telegram, which takes nothing but a JPEG: as
   tg_gui_session_chat_wall_file answers. */
static int walls_send_file(int both)
{
    const dv_paper *p = &walls.see.paper;
    int rc;

    if (tg_jpeg_write_file(WALLS_SEND, p->pixels, p->w, p->h, 87) != 0) {
        return 3;
    }
    rc = tg_gui_session_chat_wall_file(WALLS_SEND, walls.blur, both, stdout);
    (void)remove(WALLS_SEND);
    return rc;
}

/* The one looked at for the open chat, or (gone) none any more. */
static int walls_send(tg_gui_state *state, int gone, int both)
{
    char why[48];
    int rc;

    why[0] = '\0';
    if (both && !tg_gui_session_premium()) {
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_X_WALL_PREMIUM));
        return WALLS_SHOW;
    }
    if (!gone && walls.path[0] != '\0') {
        rc = walls_send_file(both);
        if (rc != 0) {
            column_plain(state->status, sizeof(state->status),
                         rc == 1 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                                 : TG_STR(MSG_M_NO_WALL));
            return WALLS_SHOW;
        }
        return WALLS_SENT;
    }
    rc = tg_gui_session_chat_wall_set(gone ? 0 : &walls.see.is, walls.blur,
                                      both, why, sizeof(why), stdout);
    if (rc != 0) {
        account_told(state, rc == 1 ? -2 : rc, why, "");
        return WALLS_SHOW;
    }
    return WALLS_SENT;
}

/* Look k of the page for the open chat, 0 = none any more. */
static int walls_send_theme(tg_gui_state *state, int k)
{
    const tg_mtproto_chat_theme *t = tg_gui_session_theme(k - 1);
    char why[48];
    int rc;

    why[0] = '\0';
    rc = tg_gui_session_chat_theme_set(t != 0 ? t->emoji : "", why,
                                       sizeof(why), stdout);
    if (rc != 0) {
        account_told(state, rc == 1 ? -2 : rc, why, "");
        return WALLS_SHOW;
    }
    return WALLS_SENT;
}

/* One of the looks was pressed: it is shown first, but for none. */
static int walls_theme(settings *set, tg_gui_state *state, int k)
{
    const tg_mtproto_chat_theme *t = tg_gui_session_theme(k - 1);

    if (k == 0) {
        return tg_gui_session_chat_theme()[0] == '\0'
                   ? WALLS_SHOW
                   : walls_send_theme(state, 0);
    }
    if (t == 0 || k > walls.themes) {
        return WALLS_SHOW;
    }
    walls_see_free();
    walls_one_begin(&walls.see, &walls_look(t)->paper);
    (void)walls_more(&walls.see);
    walls.theme = k;
    set->page = WALLS_PAGE_SEE;
    return WALLS_SHOW;
}

int walls_do(settings *set, tg_gui_state *state, int id)
{
    const tg_mtproto_wallpaper *p;

    state->status[0] = '\0';
    if (id == WALLS_PAGE) {
        walls.from = set->page;
        set->page = id;
        return WALLS_READ;
    }
    if (id % WALLS_STEP == WALLS_CELL) {
        p = tg_gui_session_wall(id / WALLS_STEP);
        if (p == 0) {
            return WALLS_SHOW;
        }
        walls_see_free();
        walls_one_begin(&walls.see, p);
        (void)walls_more(&walls.see);
        set->page = WALLS_PAGE_SEE;
        return WALLS_SHOW;
    }
    if (id % WALLS_STEP == WALLS_THEME) {
        return walls_theme(set, state, id / WALLS_STEP);
    }
    switch (id) {
    case WALLS_FILE: return WALLS_ASK;
    case WALLS_NONE:
        return walls.chat ? walls_send(state, 1, 0)
               : walls_use("", 0) ? WALLS_SET
                                  : WALLS_SHOW;
    case WALLS_BLUR:
        walls.blur = !walls.blur;
        if (walls.blur && walls.soft.pixels == 0) {
            walls_soften(&walls.soft, &walls.see.paper);
        }
        return WALLS_SHOW;
    case WALLS_BOTH:
    case WALLS_APPLY:
        if (walls.theme != 0) {
            return walls_send_theme(state, walls.theme);
        }
        if (walls.chat) {
            return walls_send(state, 0, id == WALLS_BOTH);
        }
        if (walls.path[0] != '\0') {
            return walls_use(walls.path, walls.blur) ? WALLS_SET
                                                     : WALLS_SHOW;
        }
        if (walls.see.whole) {
            return walls_take();
        }
        walls.go = 1;
        column_plain(state->status, sizeof(state->status),
                     TG_STR(MSG_X_WALL_LOADING));
        return WALLS_SHOW;
    default: return WALLS_SHOW;
    }
}

int walls_step(const settings *set)
{
    if (set->page != WALLS_PAGE_SEE || !walls.see.is.is ||
        !walls_more(&walls.see)) {
        return WALLS_IDLE;
    }
    if (walls.go) {
        return walls_take();
    }
    if (walls.blur) {
        walls_soften(&walls.soft, &walls.see.paper);
    }
    return WALLS_SHOW;
}
