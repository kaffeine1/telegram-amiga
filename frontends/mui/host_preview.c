/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The desktop view on a Mac: --gui-test writes build/dv-preview.png with
 * made-up chats, to work on the drawing without an Amiga. Not part of any
 * release. scripts/mui-preview.sh builds and runs it.
 */

#include "abroad.h"
#include "account.h"
#include "accounts.h"
#include "aside.h"
#include "autos.h"
#include "business.h"
#include "hours.h"
#include "tg_business.h"
#include "days.h"
#include "compose.h"
#include "column.h"
#include "sharing.h"
#include "dv.h"
#include "effects.h"
#include "emojis.h"
#include "export.h"
#include "manage.h"
#include "person.h"
#include "replies.h"
#include "portraits.h"
#include "film.h"
#include "habits.h"
#include "loads.h"
#include "saves.h"
#include "moves.h"
#include "hashes.h"
#include "notices.h"
#include "packs.h"
#include "svg.h"
#include "walls.h"
#include "proxies.h"
#include "recent.h"
#include "mp3.h"
#include "song.h"
#include "waves.h"
#include "carry.h"
#include "dv_pictures.h"
#include "places.h"
#include "polls.h"
#include "png.h"
#include "web.h"
#include "vp9.h"
#include "webp.h"
#include "tg_mp4.h"

#include "said.h"
#include "room.h"
#include "secret.h"
#include "self.h"
#include "settings.h"
#include "terms.h"
#include "tags.h"
#include "article.h"
#include "stats.h"
#include "stranger.h"
#include "store.h"
#include "tales.h"
#include "tongue.h"
#include "trail.h"
#include "tg_locale.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_rexx.h"
#include "tg_gui_session.h"
#include "tg_charset.h"
#include "tg_mtproto_login.h"

#include <ApplicationServices/ApplicationServices.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct host_ctx {
    CGContextRef cg;
    int h;
    CTFontRef font[DV_FONTS];
} host_ctx;

static CGRect host_rect(dv_canvas *c, int x, int y, int w, int h)
{
    return CGRectMake(x, ((host_ctx *)c->ctx)->h - y - h, w, h);
}

static void host_color(CGContextRef cg, unsigned long rgb)
{
    CGContextSetRGBFillColor(cg, (double)((rgb >> 16) & 255UL) / 255.0,
                             (double)((rgb >> 8) & 255UL) / 255.0,
                             (double)(rgb & 255UL) / 255.0, 1.0);
}

static void host_fill(dv_canvas *c, int x, int y, int w, int h,
                      unsigned long rgb)
{
    CGContextRef cg = ((host_ctx *)c->ctx)->cg;

    if (w > 0 && h > 0) {
        host_color(cg, rgb);
        CGContextFillRect(cg, host_rect(c, x, y, w, h));
    }
}

static void host_pixels(dv_canvas *c, int x, int y, int w, int h,
                        const unsigned char *pixels, int stride, int bytes)
{
    CGContextRef cg = ((host_ctx *)c->ctx)->cg;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    CGDataProviderRef data = CGDataProviderCreateWithData(
        0, pixels, (size_t)(stride * (h - 1) + w * bytes), 0);
    CGImageRef image = CGImageCreate(
        (size_t)w, (size_t)h, 8, (size_t)(bytes * 8), (size_t)stride, space,
        bytes == 4 ? (CGBitmapInfo)kCGImageAlphaFirst
                   : (CGBitmapInfo)kCGImageAlphaNone,
        data, 0, false, kCGRenderingIntentDefault);

    CGContextSetInterpolationQuality(cg, kCGInterpolationNone);
    CGContextDrawImage(cg, host_rect(c, x, y, w, h), image);
    CGImageRelease(image);
    CGDataProviderRelease(data);
    CGColorSpaceRelease(space);
}

static void host_argb(dv_canvas *c, int x, int y, int w, int h,
                      const unsigned char *pixels, int stride)
{
    host_pixels(c, x, y, w, h, pixels, stride, 4);
}

static void host_rgb(dv_canvas *c, int x, int y, int w, int h,
                     const unsigned char *pixels, int stride)
{
    host_pixels(c, x, y, w, h, pixels, stride, 3);
}

static CTLineRef host_line(dv_canvas *c, int font, const char *text,
                           unsigned long len)
{
    const void *keys[2];
    const void *values[2];
    CFStringRef string = CFStringCreateWithBytes(
        0, (const UInt8 *)text, (CFIndex)len, kCFStringEncodingISOLatin1,
        false);
    CFDictionaryRef how;
    CFAttributedStringRef with;
    CTLineRef line;

    keys[0] = kCTFontAttributeName;
    values[0] = ((host_ctx *)c->ctx)->font[font];
    keys[1] = kCTForegroundColorFromContextAttributeName;
    values[1] = kCFBooleanTrue;
    how = CFDictionaryCreate(0, keys, values, 2,
                             &kCFTypeDictionaryKeyCallBacks,
                             &kCFTypeDictionaryValueCallBacks);
    with = CFAttributedStringCreate(0, string, how);
    line = CTLineCreateWithAttributedString(with);
    CFRelease(with);
    CFRelease(how);
    CFRelease(string);
    return line;
}

static void host_text(dv_canvas *c, int font, unsigned long rgb, int x,
                      int baseline, const char *text, unsigned long len)
{
    host_ctx *h = (host_ctx *)c->ctx;
    CTLineRef line = host_line(c, font, text, len);

    host_color(h->cg, rgb);
    CGContextSetTextPosition(h->cg, x, h->h - baseline);
    CTLineDraw(line, h->cg);
    CFRelease(line);
}

static int host_failed;

static int host_width(dv_canvas *c, int font, const char *text,
                      unsigned long len)
{
    CTLineRef line = host_line(c, font, text, len);
    int w = (int)(CTLineGetTypographicBounds(line, 0, 0, 0) + 0.5);

    CFRelease(line);
    return w;
}

/* A made-up picture. */
static const unsigned char *host_photo(dv_canvas *c, const tg_gui_message *m,
                                       int w, int h)
{
    static unsigned char *rgb = 0;
    int x;
    int y;

    (void)c;
    (void)m;
    free(rgb);
    rgb = (unsigned char *)malloc((size_t)(w * h * 3));
    if (rgb == 0) {
        return 0;
    }
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            unsigned char *p = rgb + (y * w + x) * 3;
            int hill = h * 3 / 5 + (x * (w - x)) / (3 * w) - w / 14;

            if (y > hill) {
                p[0] = 58;
                p[1] = (unsigned char)(120 - 40 * (y - hill) / h);
                p[2] = 92;
            } else {
                p[0] = (unsigned char)(120 + 120 * y / h);
                p[1] = (unsigned char)(150 + 40 * y / h);
                p[2] = (unsigned char)(215 - 60 * y / h);
            }
        }
    }
    return rgb;
}

/* A made-up sticker: a face with a soft edge, nothing around it. */
static const unsigned char *host_sticker(dv_canvas *c,
                                         const tg_gui_message *m, int w,
                                         int h)
{
    static unsigned char *argb = 0;
    int x;
    int y;

    (void)c;
    (void)m;
    free(argb);
    argb = (unsigned char *)malloc((size_t)(w * h * 4));
    for (y = 0; argb != 0 && y < h; ++y) {
        for (x = 0; x < w; ++x) {
            unsigned char *p = argb + (y * w + x) * 4;
            double dx = (x + 0.5) * 2.0 / w - 1.0;
            double dy = (y + 0.5) * 2.0 / h - 1.0;
            double d = (1.0 - sqrt(dx * dx + dy * dy)) * w / 6.0;

            p[0] = (unsigned char)(d <= 0.0 ? 0 : d >= 1.0 ? 255 : d * 255.0);
            p[1] = 255;
            p[2] = 200;
            p[3] = (dx > 0.2 && dx < 0.45) || (dx < -0.2 && dx > -0.45) ? 0
                                                                        : 60;
        }
    }
    return argb;
}

/* ---- What it shows ---- */

static void host_png(CGContextRef cg, const char *path);
static void host_clip(dv_canvas *c, int x, int y, int w, int h);

static void host_message(tg_gui_state *s, const char *sender, int color,
                         const char *text, const char *clock, int own,
                         unsigned long day)
{
    tg_gui_message *m = &s->messages[s->message_count++];

    memset(m, 0, sizeof(*m));
    strcpy(m->sender, sender);
    strcpy(m->text, text);
    strcpy(m->time, clock);
    strcpy(m->clock, clock);
    m->sender_color = color;
    m->is_own = own;
    m->read_state = own ? TG_GUI_READ_SEEN : TG_GUI_READ_NONE;
    m->id = (unsigned long)s->message_count;
    m->from_id_lo = (unsigned long)color + 1UL;
    m->day = day;
}

static void host_demo(tg_gui_state *s)
{
    tg_gui_message *m;
    int smile = tg_gui_emoji_index_of(0x1F604UL);
    int heart = tg_gui_emoji_index_of(0x2764UL);
    char pair[4];
    int k;

    tg_gui_demo_state(s);
    s->today = 20810UL;
    s->message_count = 0;
    s->open_chat = s->chats[0];
    s->open_chat.is_group = 1;
    s->open_chat_valid = 1;
    s->chats[0].is_group = 1;
    s->chats[0].pinned = 1;
    for (k = 0; k < s->chat_count; ++k) {
        s->chats[k].index = (unsigned long)(k == 0 ? 8 : k);
    }
    s->chats[2].is_group = 1;
    s->chats[2].muted = 1;
    s->chats[3].draft = 1;
    memset(pair, 0, sizeof(pair));
    (void)tg_gui_emoji_encode((unsigned long)(smile < 0 ? 0 : smile), pair);
    host_message(s, "Henry Out", 1,
                 "Sul 030 a 25 MHz ora si scrive fluido, niente piu' scatti "
                 "tra un tasto e l'altro.", "18:52", 0, 20809UL);
    host_message(s, "Henry Out", 1, "Provato anche con le foto.", "18:53", 0,
                 20809UL);
    host_message(s, "", 0, "Ottimo, grazie della prova!", "18:55", 1,
                 20809UL);
    host_message(s, "Lallo", 5, "", "09:16", 0, 20810UL);
    m = &s->messages[s->message_count - 1];
    m->has_photo = 1;
    m->photo_hidden = getenv("DV_HIDDEN") != 0;
    m->photo_only = 1;
    m->photo_width = 640UL;
    m->photo_height = 360UL;
    host_message(s, "Lallo", 5,
                 "Vista dal balcone \034stamattina\034, note su "
                 "https://example.org/amiga e il comando \036version full\036",
                 "09:17", 0, 20810UL);
    m = &s->messages[s->message_count - 1];
    if (heart >= 0) {
        m->reactions.count = 2;
        tg_reaction_set(&m->reactions.items[0], 0x2764UL, 2UL, 1);
        tg_reaction_set(&m->reactions.items[1], 0x1f44dUL, 1UL, 0);
        (void)tg_reactions_add_recent(&m->reactions, 0x2764UL, 0UL, 20810UL);
        (void)tg_reactions_add_recent(&m->reactions, 0x2764UL, 0UL, 20811UL);
        (void)tg_reactions_add_recent(&m->reactions, 0x1f44dUL, 0UL, 20812UL);
    }
    host_message(s, "", 0, "Marco e' entrato nel gruppo", "", 0, 20810UL);
    s->messages[s->message_count - 1].is_system = 1;
    host_message(s, "", 0, "Che bella ", "09:20", 1, 20810UL);
    m = &s->messages[s->message_count - 1];
    strcat(m->text, pair);
    strcpy(m->reply_text, "Lallo: Vista dal balcone stamattina, note su "
                          "https://example.org/amiga");
    m->reply_named = 1U;
    host_message(s, "", 0, "La pausa-bozza ha fatto il suo lavoro.", "09:21",
                 1, 20810UL);
    s->messages[s->message_count - 1].read_state = TG_GUI_READ_SENT;
}

/* The places of an album's pictures: none over another, all of them within
   the block, every side of it reached. */
static void host_num(long got, long want, const char *what);
static void host_same(const char *got, const char *want, const char *what);
static void host_months(dv_canvas *c, int x, int h);

static void host_cells(void)
{
    static const int shapes[6][2] = {{1280, 720}, {720, 1280}, {800, 800},
                                     {4000, 300}, {200, 3000}, {0, 0}};
    dv_cell cell[DV_ALBUM_MAX];
    int seed;
    int n;
    int w;

    for (w = 120; w <= 430; w += 155) {
        for (n = 1; n <= DV_ALBUM_MAX; ++n) {
            for (seed = 0; seed < 216; ++seed) {
                long area = 0L;
                int h;
                int i;
                int k;

                for (k = 0; k < n; ++k) {
                    int s = (k % 3 == 0   ? seed
                             : k % 3 == 1 ? seed / 6
                                          : seed / 36) % 6;

                    cell[k].w = shapes[s][0];
                    cell[k].h = shapes[s][1];
                }
                h = dv_album_layout(cell, n, w);
                host_num(h > 0 && h <= w * 2, 1, "an album's height");
                for (k = 0; k < n; ++k) {
                    const dv_cell *a = &cell[k];

                    host_num(a->x >= 0 && a->y >= 0 && a->w > 0 && a->h > 0 &&
                                 a->x + a->w <= w && a->y + a->h <= h,
                             1, "an album's part within it");
                    area += (long)(a->w + DV_ALBUM_GAP) *
                            (long)(a->h + DV_ALBUM_GAP);
                    for (i = 0; i < k; ++i) {
                        const dv_cell *b = &cell[i];

                        host_num(a->x < b->x + b->w && b->x < a->x + a->w &&
                                     a->y < b->y + b->h && b->y < a->y + a->h,
                                 0, "two parts of an album on one another");
                    }
                }
                host_num(area, (long)(w + DV_ALBUM_GAP) *
                                   (long)(h + DV_ALBUM_GAP),
                         "an album without holes");
            }
        }
    }
}

static tg_gui_message *host_part(tg_gui_state *s, const char *text, int own,
                                 unsigned long album, unsigned long pw,
                                 unsigned long ph)
{
    tg_gui_message *m;

    host_message(s, own ? "" : "Lallo", 5, text, "10:02", own, 20810UL);
    m = &s->messages[s->message_count - 1];
    m->album_lo = album;
    m->has_photo = pw != 0UL;
    m->photo_only = m->has_photo && strcmp(text, "[Photo]") == 0;
    m->photo_width = pw;
    m->photo_height = ph;
    return m;
}

static unsigned long host_effect_face(const tg_gui_message *m)
{
    return m->effect_lo != 0UL ? 0x1f525UL : 0UL;
}

/* Every message is found where it is drawn. */
static void host_hits(const dv_chat *v, int w, int h)
{
    int i;
    int k;

    for (i = 0; i < v->count; i += v->box[i].parts) {
        const dv_box *b = &v->box[i];

        for (k = 0; k < b->parts; ++k) {
            const dv_cell *q = &b[k].cell;
            int x = b->bx + (b->parts > 1 ? q->x + q->w / 2 : b->bw / 2);
            int y = b->by + (b->parts > 1 ? q->y + q->h / 2 : b->bh / 2);

            host_num(dv_chat_hit(v, w, h, v->total - h, x, y),
                     v->count > 0 && b->bw < w ? i + k : dv_chat_hit(
                         v, w, h, v->total - h, x, y),
                     "a click on a part");
        }
    }
}

static void host_albums(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_chat v;
    tg_gui_message *m;

    s->message_count = 0;
    (void)host_part(s, "[Photo]", 0, 1UL, 1280UL, 720UL);
    (void)host_part(s, "[Photo]", 0, 1UL, 1280UL, 960UL);
    (void)host_part(s, "Tre foto \034della fiera\034, le altre domani", 0,
                    1UL, 1280UL, 720UL);
    (void)host_part(s, "[Photo]", 1, 2UL, 720UL, 1280UL);
    (void)host_part(s, "[Photo]", 1, 2UL, 960UL, 960UL);
    m = host_part(s, "[Video 1:32 640x360 (3 MB)]", 1, 2UL, 640UL, 360UL);
    m->has_document = 1;
    m->playable = 1;
    host_num((int)dv_chat_length(m), 92000, "how long a video is");
    s->inline_photos = 1;
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_hits(&v, w, h);
    host_num(v.box[0].parts, 3, "an album of three");
    host_num(v.box[0].captioned, 2, "its words");
    host_num(v.box[3].parts, 3, "an album with a video");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-album.png");
    s->message_count = 0;
    m = host_part(s, "[File: Amigram-1.0-MorphOS.lha (812 KB)]", 0, 0UL, 0UL,
                  0UL);
    m->has_document = 1;
    m = host_part(s, "La versione (nuova)\n[File: sorgenti (2).lha (3 MB)]", 1,
                  3UL, 0UL, 0UL);
    m->has_document = 1;
    m = host_part(s, "[File: Un nome molto lungo che non ci sta di sicuro in "
                     "una riga sola.txt (480 B)]", 1, 3UL, 0UL, 0UL);
    m->has_document = 1;
    m = host_part(s, "[File: scansione.png (1 MB)]", 1, 3UL, 900UL, 1200UL);
    m->has_document = 1;
    m = host_part(s, "[Voice 0:07 (24 KB)]", 0, 0UL, 0UL, 0UL);
    m->has_document = 1;
    m->playable = 2;
    m = host_part(s, "[GIF 0:03 400x300 (300 KB)]", 0, 0UL, 200UL, 150UL);
    m->has_document = 1;
    m->playable = 1;
    m->resend_kind = 2;
    m = host_part(s, "[Sticker x]", 1, 0UL, 0UL, 0UL);
    m->has_document = 1;
    m->resend_kind = 1;
    v.files.state[0] = DV_FILE_HERE;
    v.files.state[1] = DV_FILE_MOVES;
    v.files.state[2] = DV_FILE_WAITS;
    v.files.percent = 62;
    strcpy(v.files.done, "1.9 MB");
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_hits(&v, w, h);
    host_num(v.box[1].parts, 3, "an album of files");
    {
        dv_cell at;
        int i;

        for (i = 0; i < 6; ++i) { /* each file answers for itself */
            host_num(dv_chat_media(&v, h, 0, i, &at), 1, "a file's place");
            host_num(dv_chat_media_at(&v, h, 0, at.x, at.y), i,
                     "a file's corner");
            host_num(dv_chat_media_at(&v, h, 0, at.x + at.w - 1,
                                      at.y + at.h - 1),
                     i, "a file's other corner");
            host_num(at.x >= v.box[i].bx &&
                         at.x + at.w <= v.box[i].bx + v.box[i].bw,
                     1, "a file inside its bubble");
        }
        host_num(dv_chat_media(&v, h, 0, 6, &at), 0, "a sticker's file");
        host_num(dv_chat_media_at(&v, h, 0, 1, h / 2), -1, "no file there");
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-files.png");
    /* two with words: each by itself, nothing hidden */
    s->message_count = 0;
    (void)host_part(s, "una", 0, 4UL, 640UL, 480UL);
    (void)host_part(s, "due", 0, 4UL, 640UL, 480UL);
    dv_chat_layout(c, &v, s, w);
    host_num(v.box[0].parts, 1, "two captions");
    dv_backdrop_free(&v.backdrop);
}

/* Up to three emoji with no words are large and stand on the background. */
static void host_faces(dv_canvas *c, tg_gui_state *s, dv_chat *v, int x,
                       int w, int h)
{
    static const char *const said[] = {
        "\xf0\x9f\x98\x82",
        "\xf0\x9f\x91\x8d\xf0\x9f\x8f\xbb",
        "\xf0\x9f\x87\xae\xf0\x9f\x87\xb9\xe2\x9d\xa4\xef\xb8\x8f"
        "\xf0\x9f\x8e\x84",
        "\xf0\x9f\x8e\x84\xf0\x9f\x8e\x84\xf0\x9f\x8e\x84\xf0\x9f\x8e"
        "\x84",
        "\xf0\x9f\x98\x82 ok"};
    char text[64];
    int i;

    s->message_count = 0;
    for (i = 0; i < 5; ++i) {
        tg_gui_driver_text_from_utf8(text, sizeof(text), said[i]);
        host_message(s, "Anna", 2, text, "18:55", i & 1, 20810UL);
    }
    s->messages[1].reactions.count = 1;
    tg_reaction_set(&s->messages[1].reactions.items[0], 0x2764UL, 3UL, 0);
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, v, s, x, 0, w, h, 0);
    host_num(v->box[0].bw, 84, "one emoji's width");
    host_num(v->box[2].bw, 120, "three emoji's width");
    host_num(v->box[3].bh < 60, 1, "four emoji are words");
    host_num(v->box[4].bh < 60, 1, "an emoji with words is words");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-faces.png");
}

/* Saved Messages with tags: two messages', and the strip to look for one. */
static void host_saved_tags(dv_canvas *c, tg_gui_state *s, dv_chat *v, int x,
                            int w, int h)
{
    static tg_mtproto_saved_tag list[5];
    static const unsigned long cps[5] = {0x1f44dUL, 0x2764UL, 0x1f525UL,
                                         0x1f44fUL, 0UL};
    static const char *const names[5] = {"da leggere", "", "Amiga", "",
                                         "citt\xc3\xa0"};
    static dv_spot at;
    int seen[3] = {0, 0, 0};
    int hits[5] = {0, 0, 0, 0, 0};
    int k;
    int y;
    int sh;

    memset(list, 0, sizeof(list));
    for (k = 0; k < 5; ++k) {
        tg_reaction_set(&list[k].what, cps[k], 3UL + 7UL * (unsigned)k, 0);
        strcpy(list[k].title, names[k]);
    }
    tg_reaction_custom_set(&list[4].what, 12UL, 34UL);
    host_num(tags_take(list, 5), 1, "the tags are new");
    host_num(tags_take(list, 5), 0, "and then the same");
    host_num(strcmp(tags_name(&list[4].what), "citt\xe0"), 0,
             "a tag's name");
    host_num(tags_name(&list[1].what)[0], 0, "a tag without one");
    s->message_count = 0;
    host_message(s, "Io", 2, "La guida di Reggae da rileggere con calma",
                 "18:55", 1, 20810UL);
    host_message(s, "Io", 2, "Una nota", "18:57", 1, 20810UL);
    host_message(s, "Anna", 3, "Inoltrato da lei", "18:58", 0, 20810UL);
    for (k = 0; k < 3; ++k) {
        tg_reactions *r = &s->messages[k].reactions;

        r->min = TG_REACTIONS_TAGS;
        r->count = k == 0 ? 3U : 1U;
        r->items[0] = list[k].what;
        r->items[1] = list[2].what;
        r->items[2] = list[4].what;
        r->items[0].chosen = 1U;
    }
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, v, s, x, 0, w, h, 0);
    for (y = 0; y < h; y += 5) {
        for (k = 0; k < w; k += 5) {
            if (dv_chat_spot(c, v, s, w, h, 0, k, y, &at) &&
                at.kind == DV_SPOT_REACT && at.from < 3UL) {
                seen[at.from] |= 1 << at.mi;
            }
        }
    }
    host_num(seen[0], 7, "the first tag of each message");
    host_num(seen[1] & seen[2], 1, "the others of the first");
    tags_choose(&list[2].what);
    host_num(tags_chosen() != 0, 1, "a tag chosen");
    host_clip(c, w, 0, 300, h);
    sh = tags_strip(c, w, 60, 300, 3, 1);
    host_num(sh > 60, 1, "two rows of tags");
    for (y = 0; y < sh; y += 3) {
        for (k = 0; k < 300; k += 3) {
            int hit = tags_strip_at(c, 300, k, y);

            if (hit >= 0) {
                hits[hit] = 1;
            }
        }
    }
    host_num(hits[0] + hits[1] + hits[2] + hits[3] + hits[4], 5,
             "each tag of the strip");
    {
        char tag[8];
        int first;

        for (first = HASHES_CHAT; first <= HASHES_MINE; ++first) {
            host_clip(c, 0, 440 + first * 100, 300, 90);
            y = hashes_strip(c, 0, 440 + first * 100, 300, first,
                             first + 1, HASHES_POSTS, 1);
            memset(hits, 0, sizeof(hits));
            for (k = 0; k < 300 * y; ++k) {
                int hit = hashes_strip_at(c, 300, first, k % 300, k / 300);

                if (hit >= 0) {
                    hits[hit] = 1;
                }
            }
            host_num(hits[0] + 10 * hits[1] + 100 * hits[2],
                     first == HASHES_CHAT ? 111 : 110, "where to look");
        }
        host_num(hashes_word("#amiga", tag, sizeof(tag)) &&
                     strcmp(tag, "amiga") == 0,
                 1, "a hashtag");
        host_num(hashes_word("#amiga  ", tag, sizeof(tag)) &&
                     strcmp(tag, "amiga") == 0,
                 1, "one with blanks after it");
        host_num(hashes_word("#amiga os", tag, sizeof(tag)) &&
                     tag[0] == '\0',
                 1, "one with other words");
        host_num(hashes_word("#amigans", tag, sizeof(tag)) &&
                     strcmp(tag, "amigans") == 0,
                 1, "one as long as there is room for");
        host_num(hashes_word("#amigaone", tag, sizeof(tag)) &&
                     tag[0] == '\0',
                 1, "one too long");
        host_num(hashes_word("#", tag, sizeof(tag)) ||
                     hashes_word("# a", tag, sizeof(tag)) ||
                     hashes_word("a #b", tag, sizeof(tag)),
                 0, "no hashtag");
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-saved-tags.png");
    tags_choose(0);
    (void)tags_take(list, 0);
}

/* A voice message's button for its words, in each of its states, and the
   words over its label. */
static int host_say(const tg_gui_message *m)
{
    return m->playable == 2 ? (int)(m->id % 4UL) : 0;
}

static void host_says(dv_canvas *c, tg_gui_state *s, dv_chat *v, int x, int w,
                      int h)
{
    static const unsigned char answer[] = {
        1, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 4, 'C', 'i', 'a', 'o', 0, 0, 0};
    static const char label[] = "[Voice 0:07 (24 KB)]";
    static const char words[] = "Ciao, ci vediamo alla fiera domani?";
    char text[16];
    char whole[96];
    tg_gui_message *m;
    dv_cell at;
    int pending = 0;
    int i;

    host_num(tg_mtproto_parse_transcribed(0xcfb9d957UL, answer,
                                          (unsigned long)sizeof(answer),
                                          &pending, text, sizeof(text)) &&
                 pending && strcmp(text, "Ciao") == 0,
             1, "a transcription's answer");
    host_num(tg_mtproto_parse_transcribed(0xcfb9d957UL, answer, 14UL,
                                          &pending, text, sizeof(text)),
             0, "a transcription cut short");
    dv_chat_says(host_say);
    s->message_count = 0;
    for (i = 0; i < 8; ++i) {
        m = host_part(s, label, i & 1, 0UL, 0UL, 0UL);
        m->has_document = 1;
        m->playable = 2;
        m->id = (unsigned long)(100 + i / 2);
        if (i / 2 == 3) {
            sprintf(whole, "%s\n%s", words, label);
            host_num(said_put(m, words), 1, "the words put");
            host_num(strcmp(m->text, whole), 0, "the words over the label");
            host_num(said_put(m, words), 0, "the words put once");
            if (i == 7) {
                host_num(said_take(m, words), 1, "the words taken");
                host_num(strcmp(m->text, label), 0, "the label as it was");
                (void)said_put(m, words);
            }
        }
    }
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, v, s, x, 0, w, h, 0);
    for (i = 0; i < 8; ++i) {
        host_num(dv_chat_media(v, h, 0, i, &at), 1, "a voice's place");
        host_num(dv_chat_say_at(v, s, h, 0, at.x + at.w - 4, at.y + 8),
                 i / 2 > 0 ? i : -1, "the button for the words");
        host_num(dv_chat_say_at(v, s, h, 0, at.x + 8, at.y + 8), -1,
                 "the voice's own button");
    }
    dv_chat_says(0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-says.png");
}

/* The line of a song that is heard, and the wave of a voice message: in the
   chat, and where they are taken hold of. */
static void host_lines(dv_canvas *c, tg_gui_state *s, dv_chat *v, int x,
                       int w, int h)
{
    static const char song[] = "[Audio: Lallo - Balcone d'estate 3:20 (3 MB)]";
    tg_gui_message *m;
    dv_cell row;
    dv_cell at;
    int i;

    s->message_count = 0;
    for (i = 0; i < 6; ++i) {
        m = host_part(s, i < 4 ? song : "[Voice 0:07 (24 KB)]", i & 1, 0UL,
                      i / 2 == 1 ? 90UL : 0UL, i / 2 == 1 ? 90UL : 0UL);
        m->has_document = 1;
        m->photo_only = 0;
        m->playable = i < 4 ? 3 : 2;
        m->id = (unsigned long)(200 + i);
    }
    v->files.voice_at = 400;
    v->files.voice_secs = 80UL;
    host_clip(c, x, 0, w, h);
    host_num(dv_chat_heard(v, s, h, 0, &at), 0, "no line in silence");
    for (i = 0; i < s->message_count; ++i) {
        v->files.voice = s->messages[i].id;
        dv_chat_paint(c, v, s, x, 0, w, h, 0);
        if (i == 1) {
            host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-song.png");
        }
        host_num(dv_chat_heard(v, s, h, 0, &at), 1, "the line's place");
        host_num(dv_chat_media(v, h, 0, i, &row) && at.x > row.x + 40 &&
                     at.x + at.w <= row.x + row.w && at.y >= row.y &&
                     at.y + at.h <= row.y + row.h,
                 1, "the line within its row");
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-voice.png");
    v->files.voice = 999UL;
    host_num(dv_chat_heard(v, s, h, 0, &at), 0, "another chat's line");
    v->files.voice = 0UL;
    host_num(dv_line_at(-5, 200), 0, "before the line");
    host_num(dv_line_at(50, 200), 250, "a quarter of the line");
    host_num(dv_line_at(900, 200), 1000, "past the line");
}

/* Which files are the program's own, and which are left alone. */
static void host_store(void)
{
    static const struct {
        const char *name;
        int kind;
    } file[] = {{"tgph0123456789abcdef.jpg", STORE_SMALL},
                {"tgph0123456789abcdef-t.jpg", STORE_SMALL},
                {"tgph0123456789abcdef-t.jpg.part", STORE_SMALL},
                {"tgph0123456789abcdef-f.jpg", STORE_LARGE},
                {"tgph0123456789abcdef-l.pgc", STORE_LARGE},
                {"tgph0123456789abcdef-m.dat", STORE_MOVES},
                {"tgph0123456789abcdef-m.part", STORE_MOVES},
                {"tgav0123456789abcdef.jpg", STORE_FACE},
                {"tg2004a1b2c3d1f.mp4", STORE_FILM},
                {"tgav0123456789abcdef.pid", STORE_NOT},
                {"tgph0123456789abcdef", STORE_NOT},
                {"tgph0123456789abcdef.jpg.info", STORE_NOT},
                {"tgph0123456789abcdeg.jpg", STORE_NOT},
                {"tgph0123456789abcdef-w.jpg", STORE_LARGE},
                {"tgph0123456789abcdef-q.jpg", STORE_NOT},
                {"tgph0123.jpg", STORE_NOT},
                {"tgav0123456789abcdef-l.jpg", STORE_NOT},
                {"tg2004a1b2c3d1f0123456789abcdef0.mp4", STORE_NOT},
                {"tg-my-holiday-2026.mp4", STORE_NOT},
                {"balcony.jpg", STORE_NOT},
                {"", STORE_NOT}};
    unsigned long hi;
    unsigned long lo;
    int k;

    for (k = 0; k < (int)(sizeof(file) / sizeof(file[0])); ++k) {
        const char *drawer = tg_gui_window_picture_drawer(file[k].name);

        host_num(store_kind(file[k].name, &hi, &lo), file[k].kind,
                 file[k].name);
        host_num(drawer == 0 ? 0 : drawer[0],
                 file[k].kind == STORE_NOT    ? 0
                 : file[k].kind == STORE_FACE ? 'a'
                                              : 'p',
                 "its drawer");
    }
    (void)store_kind(file[7].name, &hi, &lo);
    host_num(hi == 0x01234567UL && lo == 0x89abcdefUL, 1, "whose it is");
}

/* Which language, which words, and Telegram's answer for two messages. */
static char host_told[2][64];

static void host_told_one(int k, const char *utf8)
{
    if (k < 2) {
        sprintf(host_told[k], "%.63s", utf8);
    }
}

static void host_tongue(dv_canvas *c, tg_gui_state *s, int x, int w)
{
    static const struct {
        const char *text;
        const char *code;
    } say[] = {
        {"The new version is out and you can get it from the site", "en"},
        {"La versione nuova \350 uscita, la trovi sul sito con il resto",
         "it"},
        {"Die neue Version ist da und l\344uft auch auf dem A1200", "de"},
        {"La nouvelle version est sur le site et elle marche avec tout",
         "fr"},
        {"La nueva versi\363n est\341 en el sitio, pero hay que esperar por "
         "los catalogos",
         "es"},
        {"Nowa wersja jest na stronie i nie dzia\263a tylko z dyskietki",
         "pl"},
        {"ok :)", ""},
        {"MorphOS 3.21", ""}};
    static const unsigned char answer[] = {
        0x15, 0xc4, 0xb5, 0x1c, 2,    0,    0,    0,    0x46, 0x31, 0x1f,
        0x75, 4,    'C',  'i',  'a',  'o',  0,    0,    0,    0x15, 0xc4,
        0xb5, 0x1c, 1,    0,    0,    0,    0xc9, 0x0b, 0x61, 0xbd, 0,
        0,    0,    0,    2,    0,    0,    0,    0x46, 0x31, 0x1f, 0x75,
        2,    's',  'i',  0,    0x15, 0xc4, 0xb5, 0x1c, 0,    0,    0,
        0};
    static const char en[] = "The new version is out and you can get it";
    char line[3 * TONGUES + 1];
    tg_gui_message *m;
    unsigned long from;
    unsigned long to;
    int i;

    for (i = 0; i < (int)(sizeof(say) / sizeof(say[0])); ++i) {
        host_num(strcmp(tongue_of(say[i].text,
                                  (unsigned long)strlen(say[i].text)),
                        say[i].code),
                 0, say[i].text);
    }
    host_num(tg_mtproto_parse_translate_many(
                 0x33db32f8UL, answer, (unsigned long)sizeof(answer),
                 host_told_one),
             2, "two texts translated");
    host_num(strcmp(host_told[0], "\034Ci\034ao"), 0, "the first, half bold");
    host_num(strcmp(host_told[1], "si"), 0, "the second");
    host_num(tg_mtproto_parse_translate_many(0x33db32f8UL, answer, 40UL,
                                             host_told_one),
             -1, "an answer cut short");
    s->message_count = 0;
    for (i = 0; i < 4; ++i) {
        host_message(s, "Anna", 2, i == 3 ? say[1].text : en, "18:55", 0,
                     20810UL);
        s->messages[i].id = (unsigned long)(i + 1);
    }
    host_num(tongue_foreign(s, "it"), 1, "a chat in another language");
    host_num(tongue_foreign(s, "en"), 0, "a chat in one's own");
    tongue_left_read("no,en,xx,ital");
    host_num(tongue_foreign(s, "it"), 0, "a chat not to be translated");
    host_num(tongue_stays(&s->messages[0]), 1, "a message in that language");
    host_num(tongue_stays(&s->messages[3]), 0, "one in another");
    s->messages[0].is_own = 1;
    host_num(tongue_stays(&s->messages[0]), 1, "one's own in that language");
    s->messages[0].is_own = 0;
    tongue_left_line(line, sizeof(line));
    host_num(strcmp(line, "en,no"), 0, "the languages left, in a line");
    for (i = 0; i < TONGUES; ++i) {
        tongue_leave(i, 1);
    }
    tongue_left_line(line, sizeof(line));
    host_num((int)strlen(line), 3 * TONGUES - 1, "all of them in a line");
    strcpy(s->messages[1].text, "ok :)");
    host_num(tongue_stays(&s->messages[1]), 0, "one that cannot be told");
    strcpy(s->messages[1].text, en);
    tongue_left_read("");
    host_num(tongue_foreign(s, "it"), 1, "none of them left");
    s->message_count = 2;
    host_num(tongue_foreign(s, "it"), 0, "too few to tell");
    m = &s->messages[0];
    sprintf(m->text, "%s\n[File: a.lha (3 KB)]", en);
    m->has_document = 1;
    host_num(tongue_words(m, &from, &to) && from == 0UL &&
                 to == (unsigned long)strlen(en),
             1, "a caption without its label");
    m->is_own = 1;
    host_num(tongue_words(m, &from, &to), 0, "one's own words stay");
    for (i = 0; i < 3; ++i) {
        host_clip(c, x, i * 40, w, 40);
        dv_tongue_paint(c, i < 2 ? "Traduci in italiano" : "Mostra l'originale",
                        x, i * 40, w, i);
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-tongue.png");
}

/* Somebody not known writes: the strip and the card. */
static void host_stranger(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_chat v;
    static column about;
    static tg_gui_chat chat;
    tg_mtproto_peer_settings is;
    const dv_asks *asks;
    const dv_stranger *card;
    char text[64];
    int high;
    int y = 0;
    int i;

    host_num(strcmp(stranger_country("IT", text), "Italy"), 0, "a country");
    host_num(strcmp(stranger_country("ZW", text), "Zimbabwe"), 0, "the last");
    host_num(strlen(stranger_country("XX", text)), 0, "no country");
    host_num(strlen(stranger_country("|A", text)), 0, "nor one");
    stranger_ago(text, 1000UL, 1000UL + 3599UL);
    host_num(strcmp(text, "less than an hour ago"), 0, "minutes ago");
    stranger_ago(text, 1000UL, 1000UL + 5UL * 3600UL);
    host_num(strcmp(text, "5 hours ago"), 0, "hours ago");
    stranger_ago(text, 1000UL, 1000UL + 59UL * 86400UL);
    host_num(strcmp(text, "59 days ago"), 0, "days ago");
    stranger_ago(text, 1000UL, 1000UL + 95UL * 86400UL);
    host_num(strcmp(text, "3 months ago"), 0, "months ago");
    stranger_ago(text, 5000UL, 1000UL);
    host_num(strcmp(text, "less than an hour ago"), 0, "a clock behind");
    chat = s->open_chat;
    strcpy(s->title, "Marta Bianchi");
    s->open_chat_valid = 1;
    s->open_chat.index = 7UL;
    s->open_chat.is_group = 0;
    s->open_chat.peer_id_hi = 0UL;
    s->open_chat.peer_id_lo = 4711UL;
    memset(&about, 0, sizeof(about));
    about.peer = 7UL;
    about.has_page = 1;
    about.page.common = 3UL;
    host_clip(c, x, 0, w, h);
    c->fill(c, x, 0, w, h, DV_C_BG);
    for (i = 0; i < 8; ++i) {
        static const unsigned long ask[8] = {
            TG_MTPROTO_ASK_ADD | TG_MTPROTO_ASK_BLOCK | TG_MTPROTO_ASK_REPORT,
            TG_MTPROTO_ASK_ADD,
            TG_MTPROTO_ASK_SHARE,
            TG_MTPROTO_ASK_SPAM | TG_MTPROTO_ASK_BLOCK,
            TG_MTPROTO_ASK_ARCHIVED | TG_MTPROTO_ASK_BLOCK,
            TG_MTPROTO_ASK_REPORT,
            TG_MTPROTO_ASK_REPORT | TG_MTPROTO_ASK_ARCHIVED,
            0UL};
        static const int first[8] = {STRANGER_ADD,       STRANGER_ADD,
                                     STRANGER_SHARE,     STRANGER_BLOCK,
                                     STRANGER_UNARCHIVE, STRANGER_LEAVE,
                                     STRANGER_UNARCHIVE, 0};
        static const int last[8] = {STRANGER_BLOCK, STRANGER_ADD,
                                    STRANGER_SHARE, STRANGER_NOT_SPAM,
                                    STRANGER_BLOCK, STRANGER_LEAVE,
                                    STRANGER_LEAVE, 0};

        memset(&is, 0, sizeof(is));
        is.ask = ask[i];
        s->open_chat.is_group = i == 5 || i == 6;
        stranger_told(s, &is);
        host_num(stranger_card(s, &about) == 0, 1, "no country, no card");
        asks = stranger_strip(s);
        host_num(asks != 0, i != 7, "a strip");
        if (asks == 0) {
            continue;
        }
        high = dv_asks_h(c, asks, w);
        dv_asks_paint(c, asks, x, y, w, i == 0 ? STRANGER_BLOCK : 0);
        host_num(dv_asks_at(c, asks, w, 20, high - 5), first[i], "the first");
        host_num(dv_asks_at(c, asks, w, w - DV_BAR_CROSS_W - 2, high - 5),
                 last[i], "the last");
        host_num(dv_asks_at(c, asks, w, w - 5, high - 5), STRANGER_CROSS,
                 "the cross");
        host_num(dv_asks_at(c, asks, w, 20, 2), i == 3 ? 0 : first[i],
                 "over the line");
        y += high + 8;
    }
    asks = 0;
    s->open_chat.is_group = 0;
    is.ask = TG_MTPROTO_ASK_ADD | TG_MTPROTO_ASK_BLOCK;
    stranger_told(s, &is);
    dv_asks_paint(c, stranger_strip(s), x, y, 260, 0); /* no room at all */
    is.ask |= TG_MTPROTO_ASK_ARCHIVED;
    stranger_told(s, &is);
    stranger_unarchived(s);
    asks = stranger_strip(s);
    host_num(asks != 0 && asks->count == 1 && asks->what[0] == STRANGER_ADD,
             1, "out of the archive");
    stranger_answered();
    host_num(stranger_strip(s) == 0, 1, "answered");
    stranger_told(s, &is);
    s->open_chat.peer_id_lo = 4712UL;
    host_num(stranger_strip(s) == 0, 1, "another chat");
    s->open_chat.peer_id_lo = 4711UL;
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-stranger.png");
    strcpy(is.country, "IT");
    is.month = 3;
    is.year = 2021;
    is.name_date = tg_gui_session_server_time() - 7200UL;
    is.photo_date = tg_gui_session_server_time() - 3UL * 86400UL;
    s->message_count = 0;
    stranger_told(s, &is);
    memset(&v, 0, sizeof(v));
    about.has_page = 0;
    card = stranger_card(s, &about);
    host_num(card != 0 && card->rows == 2 && card->groups == -1, 1,
             "a card before the page");
    v.card = card;
    dv_chat_layout(c, &v, s, w);
    high = v.total;
    about.has_page = 1;
    v.card = stranger_card(s, &about);
    dv_chat_layout(c, &v, s, w);
    host_num(v.total > high && v.card->groups == 2, 1, "the groups come");
    (void)stranger_card(s, &about);
    host_num(v.card->rows, 3, "and once");
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    for (i = 0, high = 0; i < h; ++i) {
        high += dv_chat_card_at(c, &v, w, h, 0, w / 2, i);
    }
    host_num(high, c->height[DV_FONT_TEXT] + 5, "the row of the groups");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-card.png");
    host_message(s, "Marta", 2, "Hello, is the A1200 still for sale?", "18:55",
                 0, 20810UL);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_num(v.box[0].y, v.card_h, "the message under it");
    host_num(dv_chat_hit(&v, w, h, 0, 60, h - DV_MSG_PAD_Y - 20), 0,
             "which is hit");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-card-chat.png");
    dv_backdrop_free(&v.backdrop);
    s->open_chat = chat;
    s->open_chat_valid = 0;
    stranger_forget();
}

/* The gifts somebody shows, what is told of one, and their music. */
static void host_gifts(dv_canvas *c, tg_gui_state *s, int x, int h)
{
    static const char *const names[5] = {"Anna Rossi", "", "Marta Bianchi",
                                         "Luca", ""};
    static const char *const songs[4] = {
        "Anna Rossi - Night drive", "Marta - A song with quite a long title",
        "Untitled tune", ""};
    static column col;
    static tg_mtproto_gift gift[5];
    static tg_mtproto_song song[4];
    char title[96];
    char text[640];
    char path[64];
    dv_info *info = &col.info;
    int gifts_row = 0;
    int song_row = 0;
    int k;

    memset(&col, 0, sizeof(col));
    col.peer = 5UL;
    col.has_page = 1;
    col.page.kind = TG_GUI_PAGE_PERSON;
    col.page.gifts = 40UL;
    strcpy(col.page.song, "Anna Rossi - Night drive");
    column_rows(&col, s);
    for (k = 0; k < info->count; ++k) {
        gifts_row += info->row[k].id == COLUMN_DO_VIEW + COLUMN_GIFTS &&
                     strcmp(info->row[k].value, "40") == 0;
        song_row += info->row[k].id == COLUMN_DO_VIEW + COLUMN_MUSIC &&
                    strcmp(info->row[k].text, col.page.song) == 0;
    }
    host_num(gifts_row, 1, "how many gifts");
    host_num(song_row, 1, "the first song");
    host_clip(c, x, 0, DV_INFO_W, h);
    (void)dv_info_layout(c, info, DV_INFO_W);
    dv_info_paint(c, info, x, 0, DV_INFO_W, h, 0, -1);
    for (k = 0; k < 5; ++k) {
        gift[k].date = 1700000000UL;
        gift[k].stars = k == 0 ? 50UL : 2500UL;
        gift[k].total = k == 2 ? 2000UL : k == 3 ? 150000UL : 0UL;
        gift[k].still.has_photo = 1;
        gift[k].still.id_lo = 900UL + (unsigned long)k;
        gift[k].still.width = gift[k].still.height = 128UL;
        strcpy(gift[k].name, names[k]);
        gift[k].from[2] = 60UL + (unsigned long)k;
    }
    gift[1].unique = gift[4].unique = 1;
    gift[1].number = 12345UL;
    gift[1].center = 0x7fb8e0UL;
    gift[1].edge = 0x3a6ea8UL;
    gift[4].number = 7UL;
    gift[4].center = 0xe0a060UL;
    gift[4].edge = 0x9a4a2aUL;
    strcpy(gift[1].title, "Plush Pepe");
    strcpy(gift[1].model, "Frozen");
    strcpy(gift[1].symbol, "Acorn");
    strcpy(gift[1].backdrop, "Navy Blue");
    strcpy(gift[4].title, "Santa's Winter Hat");
    strcpy(gift[0].words, "Happy birthday!");
    host_num(gifts_put(&col.shown, gift, 5), 1, "five gifts");
    strcpy(col.shown.next, "later");
    col.view = COLUMN_GIFTS;
    column_rows(&col, s);
    host_num(info->count, 3, "three in a row, and more to be read");
    host_num(info->row[1].shots, 2, "the last two gifts");
    host_num(info->row[2].id, COLUMN_DO_MORE, "the row for more gifts");
    host_num(strcmp(column_title(&col), "Gifts"), 0, "the gifts' title");
    host_num(strcmp(col.shown.cell[1].line, "#12,345"), 0, "its number");
    host_num(strcmp(col.shown.cell[2].line, "2,500"), 0, "its price");
    host_num(strcmp(col.shown.cell[3].badge, "1 of 150K"), 0, "a rare one");
    (void)dv_info_layout(c, info, DV_INFO_W);
    host_num(dv_info_id(info, dv_info_seen_at(info, DV_INFO_W,
                                              DV_INFO_W / 2,
                                              info->row[1].y + 9, 0)),
             COLUMN_DO_HIT + 4, "the fifth gift");
    host_clip(c, x + DV_INFO_W, 0, DV_INFO_W, h);
    dv_info_paint(c, info, x + DV_INFO_W, 0, DV_INFO_W, h, 0, 0);
    gifts_tell(&col.shown, 0, title, sizeof(title), text, sizeof(text));
    host_num(strcmp(title, "Gift"), 0, "a plain gift's title");
    host_num(strcmp(text, "From: Anna Rossi\nDate: 14.11.2023\n"
                          "Value: 50 Stars\n\nHappy birthday!"),
             0, "what is told of it");
    gifts_tell(&col.shown, 1, title, sizeof(title), text, sizeof(text));
    host_num(strcmp(title, "Plush Pepe #12,345"), 0, "a unique one's title");
    host_num(strcmp(text, "From: Hidden user\nDate: 14.11.2023\n"
                          "Model: Frozen\nSymbol: Acorn\n"
                          "Backdrop: Navy Blue"),
             0, "what is told of that");
    {
        dv_ask ask;

        dv_ask_set(&ask, title, text, "OK", 0);
        host_clip(c, x, 0, 3 * DV_INFO_W, h);
        (void)dv_ask_h(c, &ask);
        dv_ask_paint(c, &ask, x + DV_INFO_W, 330, 0);
    }
    for (k = 0; k < 4; ++k) {
        song[k].file.duration = 65UL + 100UL * (unsigned long)k;
        song[k].file.id_lo = 0x77UL + (unsigned long)k;
        song[k].file.size_lo = 4000UL;
        sprintf(song[k].file.song, "%.*s",
                (int)sizeof(song[k].file.song) - 1, songs[k]);
    }
    strcpy(song[3].file.file_name, "track - 04.mp3");
    song[1].cover.has_photo = 1;
    song[1].cover.id_lo = 500UL;
    song[1].cover.width = song[1].cover.height = 320UL;
    host_num(gifts_put_songs(&col.shown, song, 4), 1, "four songs");
    col.shown.song_total = 9UL;
    col.view = COLUMN_MUSIC;
    column_rows(&col, s);
    host_num(info->count, 5, "the songs, and more to be read");
    if (song[0].file.song[0] != '\0') {
        host_num(strcmp(info->row[0].text, "Night drive"), 0, "its title");
        host_num(strcmp(info->row[0].sub, "Anna Rossi"), 0, "who plays it");
    }
    host_num(strcmp(info->row[0].value, "1:05"), 0, "how long it is");
    host_num(strcmp(info->row[3].text, "track - 04.mp3"), 0, "a file's name");
    col.shown.moving[1] = song[2].file.id_lo;
    col.shown.percent = 40;
    host_num(gifts_song_find(&col.shown, 0UL, song[2].file.id_lo), 2,
             "the song on its way");
    host_num(gifts_song_find(&col.shown, 1UL, 3UL), -1, "another one");
    column_rows(&col, s);
    host_num(strcmp(info->row[2].value, "40%"), 0, "how much is here");
    host_num(gifts_song_path(&song[0], path), 0, "it is not here");
    host_num(strcmp(path, "photos/tg580000000000000077.mp4"), 0,
             "where it goes");
    host_num(store_kind(path + 7, &gift[0].stars, &gift[0].total),
             STORE_FILM, "and it may be cleared from there");
    (void)dv_info_layout(c, info, DV_INFO_W);
    host_clip(c, x + 2 * DV_INFO_W, 0, DV_INFO_W, h);
    dv_info_paint(c, info, x + 2 * DV_INFO_W, 0, DV_INFO_W, h, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-gifts.png");
    column_forget(&col, 0UL);
    host_num(col.shown.count, 0, "nothing is kept of them");
}

/* A picture suggested for a profile. */
static void host_offer(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_chat v;
    dv_cell at;
    tg_gui_message *m;

    s->message_count = 0;
    host_message(s, "Marta", 2, "Look at this one", "18:55", 0, 20810UL);
    host_message(s, "", 0, "Marta Bianchi suggested a profile photo", "18:56",
                 0, 20810UL);
    m = &s->messages[1];
    m->id = 2UL;
    m->is_system = 1;
    m->has_photo = 1;
    m->photo_id_lo = 77UL;
    m->photo_width = m->photo_height = 640UL;
    memset(&v, 0, sizeof(v));
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_num(dv_chat_media(&v, h, 0, 1, &at), 1, "a picture suggested");
    host_num(at.x + at.w / 2, w / 2, "in the middle");
    host_num(dv_chat_media_at(&v, h, 0, w / 2, at.y + at.h - 14), 1,
             "its button");
    host_num(dv_chat_media_at(&v, h, 0, 20, at.y + 20), -1, "beside it");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-offer.png");
    dv_backdrop_free(&v.backdrop);
    s->message_count = 0;
}

/* Lines quoted inside a message: a box of their own round them. */
static void host_cites(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_chat v;
    unsigned long id = 0UL;
    unsigned long at;
    int plain;

    memset(&v, 0, sizeof(v));
    s->message_count = 0;
    (void)host_part(s, "one line\nand another\nand one more", 0, 0UL, 0UL,
                    0UL);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    plain = v.box[0].bh;
    s->message_count = 0;
    (void)host_part(s, "one line\n\026and another\026\nand one more", 0, 0UL,
                    0UL, 0UL);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_num(v.box[0].bh, plain + 12, "the room of a quote");
    s->message_count = 0;
    (void)host_part(s,
                    "\026Chi va piano va sano e va \034lontano\034, e questa "
                    "citazione va a capo due o tre volte per vedere "
                    "come riempie il suo riquadro.\nUn'altra riga.\026\n"
                    "Che ne pensate?",
                    0, 0UL, 0UL, 0UL);
    (void)host_part(s, "Dice bene:\n\026va sano\026\n\026e lontano\026\n"
                       "secondo me.", 1, 0UL, 0UL, 0UL);
    (void)host_part(s, "\026Solo una citazione\026", 0, 0UL, 0UL, 0UL);
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    /* a click finds the word where it is drawn */
    host_num(dv_chat_words(c, &v, s, w, h, 0, v.box[2].bx + 30,
                           h - 48, &id, &at) &&
                 id == s->messages[2].id,
             1, "a word inside a quote");
    {
        dv_record r;
        int k;

        memset(&r, 0, sizeof(r));
        r.tenths = 723UL;
        r.level = 60;
        r.may_once = 1;
        for (k = 0; k < 3; ++k) {
            r.once = k == 1;
            r.paused = k == 2;
            host_clip(c, x, k * 50, w, DV_COMPOSE_H);
            dv_record_paint(c, &r, k == 1 ? DV_RECORD_ONCE : k, x, k * 50, w,
                            DV_COMPOSE_H);
        }
        host_num(dv_record_at(w, w / 2, 1), DV_RECORD_CANCEL, "no recording");
        host_num(dv_record_at(w, w - 5, 1), DV_RECORD_PAUSE, "a pause");
        host_num(dv_record_at(w, w - 40, 1), DV_RECORD_ONCE, "heard once");
        host_num(dv_record_at(w, w - 40, 0), 0, "a group hears it again");
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-cites.png");
}

/* A sticker stands on the background, unless it answers a message. */
static void host_stickers(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_chat v;
    tg_gui_message *m;
    dv_cell at;
    int i;

    memset(&v, 0, sizeof(v));
    s->message_count = 0;
    for (i = 0; i < 4; ++i) {
        m = host_part(s, "[Sticker :)]", i & 1, 0UL, i == 2 ? 512UL : 128UL,
                      i == 2 ? 384UL : 128UL);
        m->has_document = 1;
        m->photo_only = 1;
        m->resend_kind = 1;
    }
    m = &s->messages[1];
    m->reactions.count = 1;
    tg_reaction_set(&m->reactions.items[0], 0x2764UL, 3UL, 0);
    strcpy(s->messages[3].reply_text, "Anna: ci vediamo domani?");
    s->messages[3].reply_named = 1U;
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_num(v.box[0].bw, 128, "a sticker's own width");
    host_num(v.box[0].bh, 128, "a sticker's own height");
    host_num(v.box[2].bw, 256, "a big sticker made small");
    host_num(v.box[2].bh, 192, "a big sticker keeps its shape");
    host_num(v.box[3].bw, 200, "a sticker that answers has a bubble");
    for (i = 0; i < 4; ++i) {
        host_num(dv_chat_media(&v, h, 0, i, &at), 0, "a sticker opens nothing");
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-stickers.png");
    host_faces(c, s, &v, x, w, h);
    host_saved_tags(c, s, &v, x, w, h);
    host_says(c, s, &v, x, w, h);
    host_lines(c, s, &v, x, w, h);
    host_store();
    host_tongue(c, s, x, w);
    dv_backdrop_free(&v.backdrop);
}

/* ---- What moves ---- */

/* Nor is there one for the stickers that stand still: a square. */
int webp_is(const unsigned char *file, unsigned long len)
{
    return len > 16UL && memcmp(file, "RIFF", 4U) == 0;
}

int webp_draw(const unsigned char *file, unsigned long len, int w, int h,
              unsigned char *argb)
{
    (void)file;
    (void)len;
    memset(argb, 255, (size_t)(4 * w * h));
    return 1;
}

/* libavcodec is not here: a video sticker is a square of glass that goes
   down. */
struct vp9 {
    int unused;
};

vp9 *vp9_open(const unsigned char *file, const webm *film)
{
    (void)file;
    (void)film;
    return (vp9 *)calloc(1U, sizeof(vp9));
}

void vp9_close(vp9 *v)
{
    free(v);
}

int vp9_draw(vp9 *v, unsigned long frame, int w, int h, unsigned char *argb)
{
    int k;

    (void)v;
    memset(argb, 0, (size_t)(4 * w * h));
    for (k = 0; k < w * h; ++k, argb += 4) {
        int y = k / w - (int)frame;

        if (k % w >= w / 4 && y >= h / 3 && y < h) {
            argb[0] = (unsigned char)(y < h / 2 ? 128 : 255);
            argb[1] = (unsigned char)(k % w * 255 / w);
            argb[2] = 40;
            argb[3] = 200;
        }
    }
    return 1;
}

/* A GIF is two seconds that get brighter. */
struct film {
    unsigned long at;
    unsigned char rgb[3 * 64 * 64];
};

film *film_open(const char *path)
{
    (void)path;
    return (film *)calloc(1U, sizeof(film));
}

void film_close(film *f)
{
    free(f);
}

void film_size(const film *f, int *w, int *h)
{
    (void)f;
    *w = 200;
    *h = 100;
}

unsigned long film_length(const film *f)
{
    (void)f;
    return 2000UL;
}

int film_step(film *f, unsigned long now)
{
    f->at = now;
    return 1;
}

unsigned long film_at(const film *f)
{
    return f->at;
}

void film_seek(film *f, unsigned long at)
{
    f->at = at;
}

const unsigned char *film_picture(film *f, int w, int h)
{
    if (3 * w * h > (int)sizeof(f->rgb)) {
        return 0;
    }
    memset(f->rgb, (int)(f->at / 10UL), sizeof(f->rgb));
    return f->rgb;
}

static struct {
    dv_canvas *c;
    tg_gui_state *s;
    dv_chat v;
    int w;
    int h;
    unsigned long clock; /* what the machine's says */
    unsigned long cost;  /* what each look at it takes, for the pace */
    int coming;
    int bad;
    int looks;
    int shown;
} host_moving;

static unsigned long host_moving_clock(void)
{
    return host_moving.clock += host_moving.cost;
}

static int host_moving_file(unsigned long id_hi, unsigned long id_lo,
                            char *path, unsigned long size)
{
    if (id_hi != 0UL || size < 48UL) {
        return 0;
    }
    if (host_moving.coming > 0) {
        --host_moving.coming;
        return 1;
    }
    sprintf(path, "build/moving-%lu.dat", id_lo);
    return id_lo < 5UL ? 2 : 0;
}

static void host_moving_bad(unsigned long id_hi, unsigned long id_lo)
{
    host_moving.bad += id_hi == 0UL && id_lo == 4UL;
}

static int host_moving_as;

static const unsigned char *host_moving_plain(dv_canvas *c,
                                              const tg_gui_message *m, int w,
                                              int h)
{
    (void)c;
    (void)m;
    return moves_plain(host_moving_as, w, h);
}

static const unsigned char *host_moving_sticker(dv_canvas *c,
                                                const tg_gui_message *m,
                                                int w, int h)
{
    const unsigned char *now =
        moves_picture(m->photo_id_hi, m->photo_id_lo, w, h);

    return now != 0 ? now : host_sticker(c, m, w, h);
}

static void host_moving_spot(dv_canvas *c, int own, unsigned long id_hi,
                             unsigned long id_lo, int x, int y, int w, int h,
                             long ink)
{
    moves_spot(c, own == 2 ? MOVES_FACE : own ? MOVES_EMOJI : MOVES_STICKER,
               id_hi, id_lo, x, y, w, h, ink);
}

static const unsigned char *host_moving_flat(unsigned long id_hi,
                                             unsigned long id_lo, int w,
                                             int h)
{
    (void)id_hi;
    (void)id_lo;
    return moves_plain(host_moving_as, w, h);
}

static void host_moving_paint(dv_canvas *c, int x, int y)
{
    if (c->spot != 0) {
        effects_place(&host_moving.v, host_moving.s, x, y, host_moving.w,
                      host_moving.h, 0);
    }
    dv_chat_paint(c, &host_moving.v, host_moving.s, x, y, host_moving.w,
                  host_moving.h, 0);
    effects_paint(c, &host_moving.v, host_moving.s, x, y, host_moving.w,
                  host_moving.h, 0,
                  c->sticker == host_moving_plain ? host_moving_flat
                                                  : moves_picture);
    dv_toast_paint(c, "over it", x, y, host_moving.w, host_moving.h);
}

static int host_moving_look(const dv_cell *at, int panel, int as,
                            unsigned char *rgb)
{
    dv_canvas c = *host_moving.c;
    host_ctx h = *(host_ctx *)c.ctx;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    const unsigned char *p;
    int x;
    int y;

    (void)panel;
    ++host_moving.looks;
    h.h = at->h;
    h.cg = CGBitmapContextCreate(0, (size_t)at->w, (size_t)at->h, 8,
                                 (size_t)at->w * 4U, space,
                                 (CGBitmapInfo)kCGImageAlphaNoneSkipFirst);
    CGContextSetShouldSmoothFonts(h.cg, false);
    c.ctx = &h;
    c.clip_x = 0;
    c.clip_y = 0;
    c.clip_w = at->w;
    c.clip_h = at->h;
    c.sticker = host_moving_plain;
    c.spot = 0;
    c.flat = 1;
    host_moving_as = as;
    host_moving_paint(&c, -at->x, -at->y);
    p = (const unsigned char *)CGBitmapContextGetData(h.cg);
    for (y = 0; y < at->h; ++y) {
        for (x = 0; x < at->w; ++x, p += 4, rgb += 3) {
            memcpy(rgb, p + 1, 3U);
        }
    }
    CGContextRelease(h.cg);
    CGColorSpaceRelease(space);
    return 1;
}

static void host_moving_show(const dv_cell *at, int panel,
                             const unsigned char *argb, int stride)
{
    unsigned char *full =
        (unsigned char *)malloc((size_t)stride * (size_t)at->h);
    int k;

    (void)panel;
    ++host_moving.shown;
    for (k = 0; full != 0 && k < stride * at->h; ++k) {
        full[k] = k % 4 == 0 ? 255U : argb[k];
    }
    host_argb(host_moving.c, at->x, at->y, at->w, at->h, full, stride);
    free(full);
}

/* A film of `count` pictures, 30 a second. */
static void host_moving_make(const char *path, int count)
{
    static const unsigned char head[] = {
        0x1a, 0x45, 0xdf, 0xa3, 0x80, 0x18, 0x53, 0x80, 0x67, 0xff, 0x16,
        0x54, 0xae, 0x6b, 0x98, 0xae, 0x96, 0xd7, 0x81, 0x01, 0x83, 0x81,
        0x01, 0x86, 0x85, 0x56, 0x5f, 0x56, 0x50, 0x39, 0xe0, 0x87, 0xb0,
        0x81, 0x10, 0xba, 0x82, 0x00, 0x0c, 0x1f, 0x43, 0xb6, 0x75, 0xff};
    FILE *f = fopen(path, "wb");
    int k;

    if (f == 0) {
        return;
    }
    fwrite(head, 1U, sizeof(head), f);
    for (k = 0; k < count; ++k) {
        int at = (k * 100 + 1) / 3;

        fprintf(f, "%c%c%c%c%c%c%c", 0xa3, 0x85, 0x81, at >> 8, at & 255,
                0x80, k);
    }
    fclose(f);
}

/* How far what is on the screen is from the whole view painted anew. */
static int host_moving_off(int x, int w, int h)
{
    CGContextRef cg = ((host_ctx *)host_moving.c->ctx)->cg;
    const unsigned char *now =
        (const unsigned char *)CGBitmapContextGetData(cg);
    size_t row = CGBitmapContextGetBytesPerRow(cg);
    unsigned char *was = (unsigned char *)malloc(row * (size_t)h);
    void (*spot)(dv_canvas *, int, unsigned long, unsigned long, int, int,
                 int, int, long) = host_moving.c->spot;
    int most = 0;
    int i;
    int y;

    if (was == 0) {
        return 999;
    }
    memcpy(was, now, row * (size_t)h);
    host_moving.c->spot = 0;
    host_moving_paint(host_moving.c, x, 0);
    host_moving.c->spot = spot;
    for (y = 0; y < h; ++y) {
        for (i = 4 * x; i < 4 * (x + w); ++i) {
            int d = (int)was[row * (size_t)y + (size_t)i] -
                    (int)now[row * (size_t)y + (size_t)i];

            d = i % 4 == 0 ? 0 : d < 0 ? -d : d;
            most = d > most ? d : most;
        }
    }
    free(was);
    return most;
}

/* Turns for so many milliseconds, as often as they are asked for. */
static int host_moving_run(unsigned long ms)
{
    unsigned long end = host_moving.clock + ms;
    int from = host_moving.shown;

    while (host_moving.clock < end) {
        unsigned long wait = moves_turn();

        host_moving.clock += wait < 2UL ? 2UL : wait;
    }
    return host_moving.shown - from;
}

static int host_moving_face(dv_canvas *c, unsigned long index,
                            unsigned long *id_hi, unsigned long *id_lo)
{
    (void)c;
    (void)index;
    *id_hi = 0UL;
    *id_lo = 2UL;
    return 1;
}

static void host_moves(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static const moves_way way = {host_moving_clock, host_moving_file,
                                  host_moving_bad, host_moving_look,
                                  host_moving_show};
    static unsigned char argb[4 * 20000];
    static unsigned char back[4 * 20000];
    dv_cell r;
    dv_cell hole;
    dv_cell out[4];
    unsigned char *packed;
    unsigned long len = 0UL;
    unsigned long kept;
    FILE *f;
    int area = 0;
    int n;
    int k;

    /* a picture packed and laid out again */
    for (k = 0; k < 20000; ++k) {
        int kind = k < 17000 ? 0 : k / 7 % 5;

        argb[4 * k] = (unsigned char)(kind == 0 ? 0 : kind < 3 ? 255 : k);
        for (n = 1; n < 4 && argb[4 * k] != 0; ++n) {
            argb[4 * k + n] = (unsigned char)(kind == 1 ? 9 : k * n);
        }
    }
    packed = moves_pack(argb, 20000UL, &len);
    host_num(packed != 0 && len < 14000UL, 1, "a packed picture's size");
    memset(back, 7, sizeof(back));
    moves_unpack(packed, len, back, 20000UL);
    host_num(memcmp(argb, back, sizeof(back)), 0, "a picture as it was");
    free(packed);

    /* what is left beside a hole */
    r.x = 0;
    r.y = 0;
    r.w = 100;
    r.h = 100;
    hole.x = 20;
    hole.y = 10;
    hole.w = 40;
    hole.h = 60;
    n = moves_outside(&r, &hole, out);
    for (k = 0; k < n; ++k) {
        area += out[k].w * out[k].h;
    }
    host_num(n, 4, "the parts beside a hole");
    host_num(area, 100 * 100 - 40 * 60, "...and nothing twice");
    hole.x = 200;
    host_num(moves_outside(&r, &hole, out), 1, "a hole elsewhere");
    host_num(moves_outside(&r, &r, out), 0, "nothing beside it");

    s->message_count = 0;
    for (k = 1; k <= 4; ++k) {
        tg_gui_message *m =
            host_part(s, "[Sticker :)]", k & 1, 0UL, 128UL, 128UL);

        m->has_document = 1;
        m->photo_only = 1;
        m->resend_kind = 1;
        m->photo_id_hi = 0UL;
        m->photo_id_lo = (unsigned long)k;
    }
    host_moving_make("build/moving-1.dat", 30);
    host_moving_make("build/moving-2.dat", 12);
    host_moving_make("build/moving-3.dat", 1);
    f = fopen("build/moving-4.dat", "wb");
    if (f != 0) {
        fputs("this is not a sticker", f);
        fclose(f);
    }
    memset(&host_moving, 0, sizeof(host_moving));
    host_moving.c = c;
    host_moving.s = s;
    host_moving.w = w;
    host_moving.h = h;
    host_moving.clock = 0xffffff00UL; /* it wraps on the way */
    host_moving.coming = 3;
    c->spot = host_moving_spot;
    c->sticker = host_moving_sticker;
    host_clip(c, x, 0, w, h);
    moves_begin(&way, 4UL * 1024UL * 1024UL);
    moves_paint();
    host_moving_paint(c, x, 0);
    moves_beat();
    host_num(moves_any(), 1, "one of them is here at once");
    for (k = 0; k < 4; ++k) {
        host_moving.clock += 250UL;
        moves_beat();
    }
    n = host_moving_run(1000UL);
    host_num(n > 45 && n < 75, 1, "two that play, for a second");
    host_num(host_moving.bad, 1, "one that cannot be played");
    host_num(host_moving_off(x, w, h) <= 3, 1, "a picture between the rest");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-moves.png");
    (void)host_moving_run(2000UL);
    kept = moves_kept();
    k = host_moving.looks;
    host_num(kept > 0UL, 1, "their pictures are kept");
    (void)host_moving_run(3000UL);
    host_num(moves_kept() == kept, 1, "and no more after a round");
    host_num(host_moving.looks, k, "what is under them is looked at once");
    host_num(moves_pace(), 30, "as many as they have");
    host_num(host_moving_off(x, w, h) <= 3, 1, "the same rounds later");

    /* a machine that is too slow for them */
    host_moving.cost = 14UL;
    (void)host_moving_run(6000UL);
    host_num(moves_pace(), 10, "fewer pictures on a slow machine");
    host_moving.cost = 0UL;
    (void)host_moving_run(120000UL);
    host_num(moves_pace(), 30, "and all again when there is time");

    moves_paint(); /* scrolled away */
    host_num(moves_any(), 0, "nothing in sight");
    host_num(host_moving_run(500UL), 0, "nothing shown out of sight");
    moves_beat();
    host_moving_paint(c, x, 0);
    host_num(moves_any(), 1, "back in sight");
    host_num(host_moving_run(500UL) > 10, 1, "and it goes on");

    /* a sticker does the same when it is not to go on */
    moves_loop(0);
    (void)host_moving_run(8000UL);
    host_num(moves_any(), 0, "it moved once");
    moves_paint();
    moves_beat();
    host_moving_paint(c, x, 0);
    host_num(moves_any(), 1, "and again in sight");
    moves_loop(1);
    (void)host_moving_run(8000UL);
    host_num(moves_any(), 1, "round after round");

    /* an emoji alone in a message moves once, each time it is in sight */
    s->message_count = 0;
    (void)host_part(s, "\200\041", 0, 0UL, 0UL, 0UL);
    c->face = host_moving_face;
    moves_beat();
    host_moving.clock += 3000UL;
    moves_paint();
    host_moving_paint(c, x, 0);
    moves_beat();
    host_num(moves_any(), 1, "an emoji that moves");
    host_num(host_moving_run(3000UL) > 5, 1, "it does");
    host_num(moves_any(), 0, "but once");
    host_num(host_moving_run(1000UL), 0, "and no more");
    host_num(host_moving_off(x, w, h) <= 3, 1, "its last picture stays");
    moves_paint();
    moves_beat();
    host_moving_paint(c, x, 0);
    host_num(moves_any(), 1, "back in sight it moves again");
    c->face = 0;

    /* a GIF fills its place, round after round */
    f = fopen("build/moving-3.dat", "wb");
    if (f != 0) {
        fputs("1234ftypisom and the rest of it", f);
        fclose(f);
    }
    s->message_count = 0;
    moves_paint();
    moves_beat();
    host_moving_paint(c, x, 0);
    moves_spot(c, MOVES_STICKER, 0UL, 3UL, x + 20, 20, 40, 30, -1L);
    moves_beat();
    host_num(moves_any(), 1, "a GIF that moves");
    host_num(host_moving_run(3000UL) > 40, 1, "past its end");
    {
        const unsigned char *p = moves_picture(0UL, 3UL, 40, 30);

        host_num(p != 0 && p[0] == 255U && p[1] == p[4 * 40 * 30 - 1], 1,
                 "all of its place");
    }

    /* one that stands still is drawn from its file, and stays */
    f = fopen("build/moving-2.dat", "wb");
    if (f != 0) {
        fputs("RIFF1234WEBP and the rest of it", f);
        fclose(f);
    }
    moves_end();
    host_moving.clock += 3000UL;
    moves_begin(&way, 4UL * 1024UL * 1024UL);
    s->message_count = 0;
    {
        tg_gui_message *m = host_part(s, "[Sticker :)]", 0, 0UL, 256UL,
                                      256UL);

        m->has_document = 1;
        m->photo_only = 1;
        m->resend_kind = 1;
        m->photo_id_hi = 0UL;
        m->photo_id_lo = 2UL;
    }
    moves_paint();
    host_moving_paint(c, x, 0);
    moves_beat();
    k = host_moving_run(2000UL);
    host_num(k > 0 && k < 8, 1, "a sticker that stands still");
    host_num(moves_any(), 0, "and does no more");
    moves_paint();
    moves_beat();
    host_moving_paint(c, x, 0);
    host_num(moves_any(), 0, "nor back in sight");
    host_num(moves_picture(0UL, 2UL, 256, 256) != 0, 1, "where it is still");
    moves_end();
    host_num(moves_turn() > 0UL && moves_kept() == 0UL, 1, "all of it gone");
    c->spot = 0;
    c->sticker = host_sticker;
    dv_backdrop_free(&host_moving.v.backdrop);
}

/* Words of message mi under the mouse: line after line they go on, from the
   first to the last; then some are selected, over two lines when it has
   them. */
static void host_words(dv_canvas *c, dv_chat *v, const tg_gui_state *s, int w,
                       int h, int mi)
{
    static char out[TG_GUI_MSG_TEXT_MAX];
    unsigned long len = (unsigned long)strlen(s->messages[mi].text);
    unsigned long low = len;
    unsigned long high = 0UL;
    unsigned long line = 0UL;
    int back = 0;
    int x;
    int y;

    for (y = 0; y < h; y += 3) {
        unsigned long last = 0UL;

        for (x = 0; x < w; x += 3) {
            unsigned long id = 0UL;
            unsigned long at = 0UL;

            if (!dv_chat_words(c, v, s, w, h, 0, x, y, &id, &at) ||
                id != s->messages[mi].id) {
                continue;
            }
            back += at < last || at < line || at > len;
            last = at;
            low = at < low ? at : low;
            high = at > high ? at : high;
        }
        line = last > line && last > 0UL ? low : line;
    }
    host_num(back, 0, "words out of their order");
    if (mi != 2) { /* that one ends with an address not shown */
        host_num(high == len, 1, "the last word can be reached");
    }
    v->sel_id = s->messages[mi].id;
    v->sel_from = high; /* from the end back, as the mouse may go */
    v->sel_to = low;
    host_num(dv_chat_selected(v, s, out, sizeof(out)) > 0UL &&
                 dv_chat_selected(v, s, out, 6UL) <= 5UL,
             1, "the words selected");
    v->sel_id = 0UL;
}

/* Every pixel of the chat asked what is under it: `want` must be found, and
   the hits must be where its words are. */
static void host_spot(dv_canvas *c, dv_chat *v, const tg_gui_state *s, int w,
                      int h, int kind, int mi, const char *want)
{
    static dv_spot at;
    char what[96];
    int hits = 0;
    int stray = 0;
    int x;
    int y;

    for (y = 0; y < h; y += 3) {
        for (x = 0; x < w; x += 3) {
            if (!dv_chat_spot(c, v, s, w, h, 0, x, y, &at) || at.mi != mi ||
                at.kind != kind) {
                continue;
            }
            if (kind == DV_SPOT_LINK && strcmp(at.url, want) != 0) {
                continue;
            }
            ++hits;
            stray += x < v->box[mi].bx || x >= v->box[mi].bx + v->box[mi].bw;
            v->hot = at;
        }
    }
    snprintf(what, sizeof(what), "spot %d of message %d: %s", kind, mi, want);
    host_num(hits > 8, 1, what);
    host_num(stray, 0, "a spot outside its bubble");
}

/* What a click in the words of a message finds. */
static void host_links(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_chat v;
    static dv_spot at;
    tg_gui_message *m;
    int i;
    int k;

    s->message_count = 0;
    m = host_part(s, "guarda \034https://example.org/una/strada/molto/lunga/"
                     "che/va/a/capo/di/sicuro?in=questa&bolla=stretta\034 "
                     "(www.example.net).", 0, 0UL, 0UL, 0UL);
    m = host_part(s, "ciao @amigram_news, scrivi a me@example.org o @abc, e"
                     " /usr/bin n#1 #12", 0, 0UL, 0UL, 0UL);
    m = host_part(s, "le \030parole blu\030[1] portano altrove\n"
                     "\031[1] https://example.com/nota", 0, 0UL, 0UL, 0UL);
    m = host_part(s, "il finale \032e' questo https://example.org\032 e poi",
                  1, 0UL, 0UL, 0UL);
    m = host_part(s, "Rispondo a te su t.me/amigram1/12 #Amiga_4000, /help@some_bot",
                  1, 0UL, 0UL, 0UL);
    strcpy(m->reply_text, "Lallo: una frase");
    m->reply_named = 1U;
    m->reply_to_id = 1UL;
    for (i = 0; i < s->message_count; ++i) {
        s->messages[i].id = 900UL + (unsigned long)i;
    }
    host_clip(c, x, 0, w, h);
    s->bot_menu = 1;
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 0,
              "https://example.org/una/strada/molto/lunga/che/va/a/capo/di/"
              "sicuro?in=questa&bolla=stretta");
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 0, "http://www.example.net");
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 1, "https://t.me/amigram_news");
    host_words(c, &v, s, w, h, 0);
    host_words(c, &v, s, w, h, 2);
    host_words(c, &v, s, w, h, 4);
    {
        unsigned long from;
        unsigned long to;

        dv_word_at("una parola, due", 6UL, &from, &to);
        host_num((int)(from * 100UL + to), 410, "a word clicked twice");
        dv_word_at("una parola, due", 10UL, &from, &to);
        host_num((int)(from * 100UL + to), 410, "at its end");
        dv_word_at("a, , b", 3UL, &from, &to);
        host_num((int)(from * 100UL + to), 304, "a sign by itself");
    }
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 2, "https://example.com/nota");
    host_spot(c, &v, s, w, h, DV_SPOT_SPOILER, 3, "");
    host_spot(c, &v, s, w, h, DV_SPOT_QUOTE, 4, "");
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 4, "https://t.me/amigram1/12");
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 4, "#Amiga_4000");
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 4, "/help@some_bot");
    (void)tg_gui_message_reveal_spoiler(&s->messages[3]);
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 3, "https://example.org");
    for (i = 0, k = 0; i < h; i += 3) { /* nothing else in the second one */
        int j;

        for (j = 0; j < w; j += 3) {
            k += dv_chat_spot(c, &v, s, w, h, 0, j, i, &at) && at.mi == 1 &&
                 strcmp(at.url, "https://t.me/amigram_news") != 0;
        }
    }
    host_num(k, 0, "an address that is not one");
    host_spot(c, &v, s, w, h, DV_SPOT_LINK, 0,
              "https://example.org/una/strada/molto/lunga/che/va/a/capo/di/"
              "sicuro?in=questa&bolla=stretta");
    v.sel_id = s->messages[4].id;
    v.sel_from = 4UL;
    v.sel_to = (unsigned long)strlen(s->messages[4].text) - 6UL;
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    s->bot_menu = 0;
    v.sel_id = 0UL;
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-links.png");
    dv_backdrop_free(&v.backdrop);
}

/* A message that holds a story, beside one that only says so. */
static void host_storied(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    static dv_chat v;
    static dv_spot at;
    int count = s->message_count;
    int found[2];
    int i;
    int j;

    s->message_count = 0;
    host_message(s, "Lallo", 5, "[Story]", "10:02", 0, 20810UL);
    host_message(s, "Lallo", 5, "[Story]", "10:03", 0, 20810UL);
    s->messages[1].story_id = 8UL;
    memset(&v, 0, sizeof(v));
    host_clip(c, 0, 0, w, h);
    dv_chat_paint(c, &v, s, 0, 0, w, h, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-storied.png");
    memset(found, 0, sizeof(found));
    for (i = 0; i < h; i += 3) {
        for (j = 0; j < w; j += 3) {
            if (dv_chat_spot(c, &v, s, w, h, 0, j, i, &at) &&
                at.kind == DV_SPOT_STORY) {
                ++found[at.mi];
            }
        }
    }
    host_num(found[0], 0, "a word that is no story");
    host_num(found[1] > 200, 1, "a story is clicked anywhere");
    s->message_count = count;
    dv_backdrop_free(&v.backdrop);
}

static dv_poll *host_poll(dv_polls *all, unsigned long id, const char *what,
                          const char *kind, const char *foot,
                          const char *const *answer, int count)
{
    dv_poll *p = &all->poll[all->count++];
    int k;

    p->id_lo = id;
    strcpy(p->question, what);
    strcpy(p->kind, kind);
    strcpy(p->foot, foot);
    p->count = count;
    for (k = 0; k < count; ++k) {
        strcpy(p->answer[k].text, answer[k]);
    }
    return p;
}

/* The answers and the buttons a click finds: each of them, in its order. */

/* What links lead to: with a site, a title too long for its lines, words, an
   address of its own; without a site; behind the notes of a link. */
static void host_pages(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static const char *const url[] = {"https://example.org/una/pagina", "",
                                      "https://example.net/nota", ""};
    static dv_chat v;
    static char got[DV_URL_MAX];
    char text[TG_GUI_MSG_TEXT_MAX];
    const char *link = TG_STR(MSG_S_W_LINK);
    dv_cell at;
    int i;

    memset(&v, 0, sizeof(v));
    s->message_count = 0;
    sprintf(text, "leggi qui\n[%s: Amiga News - Un titolo che non finisce mai, "
                  "tanto lungo che ci vogliono almeno quattro righe per "
                  "scriverlo tutto e due]\nLe prime parole della pagina, quel "
                  "che basta per capire di che cosa parla e per andare a "
                  "capo.\nhttps://example.org/una/pagina", link);
    (void)host_part(s, text, 0, 0UL, 0UL, 0UL);
    sprintf(text, "https://example.com\n[%s: Senza sito]", link);
    (void)host_part(s, text, 1, 0UL, 0UL, 0UL);
    sprintf(text, "le \030parole blu\030[1] portano la'\n"
                  "\031[1] https://example.net/nota\n"
                  "[%s: Sito - Titolo]\nhttps://example.net/nota", link);
    (void)host_part(s, text, 0, 0UL, 0UL, 0UL);
    (void)host_part(s, "[Linea: una nota tra parentesi]", 0, 0UL, 0UL, 0UL);
    for (i = 0; i < s->message_count; ++i) {
        s->messages[i].id = 970UL + (unsigned long)i;
    }
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    for (i = 0; i < s->message_count; ++i) {
        host_num(dv_page_link(&s->messages[i], got, sizeof(got)), i < 3,
                 "a page's box");
        host_num(i < 3 && strcmp(got, url[i]) != 0, 0, "a page's address");
        host_num(dv_chat_media(&v, h, 0, i, &at), i < 3, "the box's place");
        if (i < 3) {
            host_num(dv_chat_media_at(&v, h, 0, at.x + 5, at.y + 5), i,
                     "a click on the box");
        }
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-pages.png");
}

static void host_places(dv_canvas *c, dv_chat *v, const tg_gui_state *s,
                        int w, int h, int kind, int mi, int count)
{
    static dv_spot at;
    unsigned long seen = 0UL;
    unsigned long last = 0UL;
    int back = 0;
    int x;
    int y;

    for (y = 0; y < h; y += 3) {
        for (x = 0; x < w; x += 3) {
            if (dv_chat_spot(c, v, s, w, h, 0, x, y, &at) && at.mi == mi &&
                at.kind == kind) {
                back += kind == DV_SPOT_ANSWER && at.from < last;
                last = at.from;
                seen |= 1UL << at.from;
                v->hot = at;
            }
        }
    }
    host_num((int)seen, (int)((1UL << count) - 1UL), "answers or buttons");
    host_num(back, 0, "an answer out of its order");
}

/* A channel: every post on the left under the channel's name, no picture
   beside it; under the chat what there is to do there. */
static void host_channel(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_chat v;
    int foot = DV_COMPOSE_H;
    int i;

    memset(&v, 0, sizeof(v));
    s->message_count = 0;
    host_message(s, "Amiga News", 3, "Un post scritto da un altro.", "18:52",
                 0, s->today);
    host_message(s, "Amiga News", 3, "E uno scritto da questo account, che e' "
                                     "comunque del canale.", "18:53", 1,
                 s->today);
    for (i = 0; i < s->message_count; ++i) {
        s->messages[i].is_post = 1;
        s->messages[i].id = 950UL + (unsigned long)i;
        s->messages[i].has_views = 1U;
        s->messages[i].views = 1234UL;
        s->messages[i].has_comments = 1U;
        s->messages[i].comments = i == 0 ? 0UL : 12UL;
        strcpy(s->messages[i].time,
               i == 0 ? "1.2K  18:52" : "1.2K  12 commenti  edited 18:53");
    }
    s->channel = TG_GUI_CHANNEL_KNOWN | TG_GUI_CHANNEL_BROADCAST;
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h - foot, 0);
    for (i = 0; i < s->message_count; ++i) {
        if (v.box[i].bx != DV_MSG_SIDE) {
            printf("preview: post %d stands at %d\n", i, v.box[i].bx);
            exit(1);
        }
    }
    host_places(c, &v, s, w, h - foot, DV_SPOT_COMMENTS, 0, 1);
    host_places(c, &v, s, w, h - foot, DV_SPOT_COMMENTS, 1, 1);
    dv_wide_paint(c, "Disattiva audio", x, h - foot, w, foot, 0);
    dv_bot_button_paint(c, "", x, h - foot, dv_bot_button_w(c, ""), foot, 0);
    i = dv_bot_button_w(c, "Apri il negozio");
    dv_bot_button_paint(c, "Apri il negozio", x + w - i - 10, h - foot, i,
                        foot, 0);
    {
        static dv_popup p;
        int k;

        memset(&p, 0, sizeof(p));
        p.count = 3;
        for (k = 0; k < 3; ++k) {
            dv_menu_item *it = &p.item[k];

            it->icon = -1;
            it->face = 1;
            it->on = k == 1;
            it->color = k + 1;
            it->initials[0] = (char)('A' + k);
            strcpy(it->text, k == 0   ? "Il mio nome"
                             : k == 1 ? "Un canale mio"
                                      : "Resta anonimo");
        }
        dv_popup_measure(c, &p);
        dv_popup_paint(c, &p, x + 10, h - foot - p.h - 60, 2);
        dv_sender_paint(c, &p.item[1], x + 200, h - foot, foot, 0);
    }
    host_num(dv_bot_button_w(c, "Un'etichetta che non finisce mai, e poi mai"),
             152, "the widest button of a bot");
    s->channel = TG_GUI_CHANNEL_COMMENTS;
    dv_header_paint(c, s, x, 0, w, 0, DV_HEADER_BACK);
    if (dv_header_at(s, w, 20) != DV_HEADER_BACK ||
        dv_header_at(s, w, 80) != DV_HEADER_NAME) {
        puts("preview: no way out of the comments");
        exit(1);
    }
    host_places(c, &v, s, w, h - foot, DV_SPOT_COMMENTS, 1, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-channel.png");
    s->channel = 0;
}

static void host_polls(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    int k;
    static const char *const where[] = {
        "Milano",
        ("Un posto dal nome tanto lungo che va a capo di sicuro, perche' "
         "una riga non gli basta"),
        "Online"};
    static const char *const year[] = {"1985", "1987", "1992"};
    static dv_chat v;
    unsigned long mixed = 0UL;
    tg_gui_message *m;
    dv_poll *p;
    int i;

    memset(&v, 0, sizeof(v));
    strcpy(v.polls.send, "Invia voto");
    p = host_poll(&v.polls, 1UL, "Dove ci vediamo questa volta?",
                  "Sondaggio, piu' risposte", "Vota per vedere i risultati",
                  where, 3);
    p->open = 1;
    p->multiple = 1;
    p->mask = 2UL;
    p->adds = 1;
    strcpy(v.polls.add, "Aggiungi una risposta");
    p->answer[0].place = 2; /* Telegram has them in another order */
    p->answer[2].place = 1;
    host_num(polls_answer(&v.polls, 0UL, 1UL, 2, &mixed), 0, "one marked");
    host_num(polls_answer(&v.polls, 0UL, 1UL, -1, &mixed), 1, "sent");
    host_num((int)mixed, 3, "the answers as Telegram counts them");
    p->mask = 2UL;
    p = host_poll(&v.polls, 2UL, "Dove ci vediamo?",
                  "Sondaggio, voti pubblici", "8 voti", where, 3);
    p->results = 1;
    p->names = 1;
    p->answer[0].percent = 63;
    p->answer[0].chosen = 1;
    p->answer[1].percent = 37;
    p = host_poll(&v.polls, 3UL, "Quando usci' Amiga 1000?", "Quiz", "3 voti",
                  year, 3);
    p->results = 1;
    p->quiz = 1;
    p->answer[0].percent = 67;
    p->answer[0].correct = 1;
    p->answer[1].percent = 33;
    p->answer[1].chosen = 1;
    strcpy(p->why, "Fu presentato a New York il 23 luglio 1985.");
    s->message_count = 0;
    for (i = 0; i < 3; ++i) {
        m = host_part(s, "[Sondaggio] il testo di sempre", i == 1, 0UL, 0UL,
                      0UL);
        m->poll_id_lo = (unsigned long)i + 1UL;
    }
    m = host_part(s, "Scegli:\n[Si] [No]\n[Il sito] [Un pulsante dal nome "
                     "troppo lungo per stare] [Tre]\n[Solo]",
                  0, 0UL, 0UL, 0UL);
    m->buttons = 6;
    m = host_part(s, "[Photo]\n[Apri]", 0, 0UL, 0UL, 0UL);
    m->buttons = 1;
    m = host_part(s, "Non sono pulsanti:\n[Uno]", 0, 0UL, 0UL, 0UL);
    m->buttons = 2;
    for (i = 0; i < s->message_count; ++i) {
        s->messages[i].id = 900UL + (unsigned long)i;
    }
    host_clip(c, x, 0, w, h);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    dv_chat_paint(c, &v, s, x, 0, w, h, v.total > h ? v.total - h : 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-polls1.png");
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_places(c, &v, s, w, h, DV_SPOT_KEY, 3, 6);
    host_places(c, &v, s, w, h, DV_SPOT_KEY, 4, 1);
    host_places(c, &v, s, w, h, DV_SPOT_KEY, 5, 0);
    host_places(c, &v, s, w, h, DV_SPOT_ANSWER, 2, 0);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-polls2.png");
    /* a video's words: its label stands behind the links' addresses */
    m = &s->messages[5];
    strcpy(m->text, "Un \030video\030[1]\n\031[1] https://example.com/\n"
                    "[Video: a.mp4 (2 KB)]");
    m->has_document = 1;
    m->has_photo = 1;
    m->photo_width = 320UL;
    m->photo_height = 200UL;
    m->buttons = 0;
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_num(v.box[5].bh < 200 + 2 * c->height[DV_FONT_TEXT] + 20, 1,
             "a video's words without the addresses of its links");
    s->message_count = 2;
    host_places(c, &v, s, w, h, DV_SPOT_ANSWER, 0, 0); /* not laid out yet */
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_places(c, &v, s, w, h, DV_SPOT_ANSWER, 0, 3);
    host_places(c, &v, s, w, h, DV_SPOT_VOTE, 0, 1);
    host_places(c, &v, s, w, h, DV_SPOT_ADD_ANSWER, 0, 1);
    host_places(c, &v, s, w, h, DV_SPOT_VOTERS, 1, 1);
    /* checklists, a place with a name, one that moves */
    s->message_count = 0;
    (void)host_part(s, "[Checklist: Per la fiera]\n[x] Prenotare il tavolo\n"
                       "[ ] Portare il monitor, i cavi e tutto quello che "
                       "serve per far vedere due macchine insieme\n"
                       "[ ] Adesivi",
                    1, 0UL, 0UL, 0UL);
    (void)host_part(s, "[Checklist: Spesa]\n[x] pane\n[ ] latte", 0, 0UL, 0UL,
                    0UL);
    (void)host_part(s, "[Location 45.46420, 9.19000]\nBar Roma\nVia Po 1, "
                       "Milano", 0, 0UL, 0UL, 0UL);
    (void)host_part(s, "[Live location 45.46420, 9.19000]", 1, 0UL, 0UL, 0UL);
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_places(c, &v, s, w, h, DV_SPOT_ITEM, 0, 3);
    host_places(c, &v, s, w, h, DV_SPOT_ITEM, 1, 2);
    host_places(c, &v, s, w, h, DV_SPOT_LINK, 2, 1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-lists.png");
    /* the same places with the map around them, and one with no name */
    s->message_count = 0;
    for (k = 0; k < 3; ++k) {
        host_part(s, k == 0 ? "[Location 45.46420, 9.19000]\nBar Roma\n"
                              "Via Po 1, Milano"
                     : k == 1 ? "[Live location 45.46420, 9.19000]"
                              : "[Location 45.46420, 9.19000]",
                  k & 1, 1UL, 320UL, 240UL)
            ->photo_is_link = TG_PHOTO_IS_MAP;
    }
    dv_chat_paint(c, &v, s, x, 0, w, h, 0);
    host_places(c, &v, s, w, h, DV_SPOT_LINK, 0, 1);
    host_places(c, &v, s, w, h, DV_SPOT_LINK, 2, 1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-maps.png");
    dv_backdrop_free(&v.backdrop);
}

static void host_png(CGContextRef cg, const char *path)
{
    CGImageRef image = CGBitmapContextCreateImage(cg);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        0, (const UInt8 *)path, (CFIndex)strlen(path), false);
    CGImageDestinationRef out =
        CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, 0);

    if (out != 0) {
        CGImageDestinationAddImage(out, image, 0);
        (void)CGImageDestinationFinalize(out);
        CFRelease(out);
    }
    CFRelease(url);
    CGImageRelease(image);
}

static void host_clip(dv_canvas *c, int x, int y, int w, int h)
{
    CGContextRef cg = ((host_ctx *)c->ctx)->cg;

    CGContextRestoreGState(cg);
    CGContextSaveGState(cg);
    CGContextClipToRect(cg, host_rect(c, x, y, w, h));
    c->clip_x = x;
    c->clip_y = y;
    c->clip_w = w;
    c->clip_h = h;
}

#define HOST_PROXIES "build/dv-preview-proxies.txt"

/* The proxies: their page, the line under the chats, the shields. */
static void host_proxies(dv_canvas *c, int h)
{
    static settings set;
    static dv_menu me;
    static tg_gui_state s;
    static tg_proxy p;
    static dv_login l;
    char text[640];
    int row;
    int k;

    (void)remove(HOST_PROXIES);
    tg_proxy_load(HOST_PROXIES);
    set.page = 0;
    settings_rows(&set, &s, &me);
    for (k = 0; k < set.info.count &&
                set.info.row[k].id != PROXIES_PAGE; ++k) {
    }
    host_num(k < set.info.count, 1, "the proxies among the settings");
    host_num(strcmp(set.info.row[k].value, TG_STR(MSG_M_PROXY_NONE)), 0,
             "none is in use");
    host_num(settings_do(&set, &s, PROXIES_PAGE), SETTINGS_DONE,
             "their page is opened");
    host_num(set.page, PROXIES_PAGE, "that one");
    host_num(strcmp(settings_title(&set), proxies_title()), 0, "its title");
    host_num(proxies_do(PROXIES_USE), PROXIES_KINDS, "there is none to use");
    set.page = NOTICES_GROUPS; /* the same number is a chat's there */
    (void)settings_do(&set, &s, PROXIES_PAGE);
    host_num(set.page, NOTICES_GROUPS, "a chat on another page is a chat");
    set.page = PROXIES_PAGE;
    set.choices = 0;

    host_num(proxies_typed(&p, TG_PROXY_SOCKS5, "proxy.example.org ",
                           "1080 ", "anna", "a b") == 0,
             1, "a proxy as it is typed");
    host_num(strcmp(p.host, "proxy.example.org") == 0 && p.port == 1080U &&
                 strcmp(p.pass, "a b") == 0,
             1, "what was typed");
    host_num(tg_proxy_put(-1, &p), 0, "it is the first");
    host_same(proxies_typed(&p, TG_PROXY_HTTP, "a/b", "80", "", ""),
              TG_STR(MSG_ST_PROXY_SERVER), "no such server");
    host_same(proxies_typed(&p, TG_PROXY_HTTP, "a.b", "65536", "", ""),
              TG_STR(MSG_ST_PROXY_SERVER), "no such port");
    host_num(proxies_typed(&p, TG_PROXY_HTTP, "10.0.0.7", "8080", "", "") ==
                 0,
             1, "one with no password");
    host_num(tg_proxy_put(-1, &p), 1, "it is the second");
    host_same(proxies_typed(&p, TG_PROXY_MTPROTO, "a.b", "443", "12", ""),
              TG_STR(MSG_ST_PROXY_SECRET), "no such secret");
    host_num(proxies_link("https://t.me/amigram1", &p, text, sizeof(text)),
             0, "a link to something else");
    host_num(proxies_link("tg://proxy?server=a.b&port=443", &p, text,
                          sizeof(text)),
             -1, "a link with no secret");
    host_num(proxies_link("https://t.me/proxy?server=mt.example.org&port=443"
                          "&secret=dd000102030405060708090a0b0c0d0e0f",
                          &p, text, sizeof(text)),
             1, "a link to a proxy");
    host_num(strstr(text, "mt.example.org:443 (MTProto)") != 0, 1,
             "the question names it");
    host_num(tg_proxy_put(-1, &p), 2, "it is the third");

    host_num(proxies_do(3), PROXIES_NEW, "a click uses it");
    host_num(tg_proxy_in_use(), 2, "that one");
    host_num(proxies_do(3), PROXIES_DONE, "it is used already");
    host_num(strcmp(proxies_line(), TG_STR(MSG_ST_PROXY_CONNECTING)), 0,
             "the line while it is tried");
    settings_rows(&set, &s, &me);
    for (row = 0; set.info.row[row].kind != DV_INFO_PERSON; ++row) {
    }
    host_num(set.info.row[row + 2].id == 3 &&
                 set.info.row[row + 2].icon == DV_ICON_CHECK &&
                 set.info.row[row].icon == DV_ICON_SHIELD,
             1, "the page marks the one in use");
    host_num(strcmp(set.info.row[row].value, "SOCKS5"), 0, "and the kinds");
    (void)dv_info_layout(c, &set.info, 392);
    host_clip(c, 0, 0, 392, h);
    dv_info_top_paint(c, settings_title(&set), 1, 0, 0, 392, 0);
    dv_info_paint(c, &set.info, 0, DV_TOP_H, 392, h - DV_TOP_H, 0, row);
    host_clip(c, 400, 0, 320, h);
    c->fill(c, 400, 0, 320, h, DV_C_BG);
    dv_proxy_paint(c, TG_STR(MSG_ST_PROXY_WHY_PASSWORD), 400, 0, 320, 0);
    dv_proxy_paint(c, proxies_line(), 400, 2 * DV_HEAR_H, 320, 1);
    host_num(proxies_do(PROXIES_USE), PROXIES_NEW, "none is used any more");
    host_num(tg_proxy_in_use() == -1 && tg_proxy_chosen() == 2, 1,
             "which one it was is not forgotten");
    host_num(proxies_line()[0], 0, "and there is nothing to say");

    strcpy(l.title, "Phone");
    l.back = 1;
    l.button = "Next";
    host_num(dv_login_at(&l, DV_LOGIN_TOP, 360, 300, 350, 10), 0,
             "the login without a shield");
    l.shield = 2;
    l.line = TG_STR(MSG_ST_PROXY_WHY_AWAY);
    host_num(dv_login_at(&l, DV_LOGIN_TOP, 360, 300, 350, 10),
             DV_LOGIN_SHIELD, "the login's shield");
    host_num(dv_login_at(&l, DV_LOGIN_QR, 360, 300, 10, 10), DV_LOGIN_BACK,
             "its arrow in the other corner");
    host_clip(c, 400, 3 * DV_HEAR_H + 20, 360, 300);
    dv_login_top(c, &l, 400, 3 * DV_HEAR_H + 20, 360, 300, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-proxies.png");
    while (tg_proxy_count() > 0) {
        tg_proxy_drop(0);
    }
    (void)remove(HOST_PROXIES);
}

/* The login's two pages, side by side. */
static void host_login(dv_canvas *c, int w, int h)
{
    static dv_login l;
    int half = w / 2;

    strcpy(l.title, "Scan it with Telegram on your phone");
    strcpy(l.link, "Log in by phone number");
    strcpy(l.qr, "tg://login?token="
                 "AQK3n8Z0cVd5Yp1sTq7mXw2RbL9eHjF4uGkC6aNoPiSxQ0");
    l.step[0] = "1. Open Telegram on your phone";
    l.step[1] = "2. Settings > Devices > Link Desktop Device";
    l.step[2] = "3. Point the phone at this code";
    l.link_on = 1;
    host_clip(c, 0, 0, half, h);
    dv_login_qr(c, &l, 0, 0, half, h, DV_LOGIN_LINK);
    strcpy(l.title, "Code");
    strcpy(l.text, "Code sent in Telegram on your phone (5 digits)");
    strcpy(l.note, "");
    strcpy(l.link, "Send the code by SMS (in 42 s)");
    l.button = "Next";
    l.link_on = 0;
    l.back = 1;
    host_clip(c, half, 0, w - half, h);
    dv_login_top(c, &l, half, 0, w - half, h / 2 - 14, 0);
    c->fill(c, half, h / 2 - 14, w - half, 28, DV_C_BG);
    dv_login_bottom(c, &l, half, h / 2 + 14, w - half, h / 2 - 14, 0);
    c->fill(c, half, 0, 1, h, DV_C_LINE);
}

static void host_menu(dv_canvas *c, int h)
{
    static dv_menu m;
    static const int icons[6] = {DV_ICON_PERSON, DV_ICON_BOOKMARK,
                                 DV_ICON_ARCHIVE, DV_ICON_INFO,
                                 DV_ICON_LEAVE, DV_ICON_CLOSE};
    static const char *const texts[6] = {"Contacts", "Saved Messages",
                                         "Archived chats", "About",
                                         "Log out", "Quit"};
    int k;

    strcpy(m.name, "Anna Rossi");
    strcpy(m.initials, "AR");
    m.color = 4;
    m.count = 6;
    for (k = 0; k < 6; ++k) {
        m.item[k].icon = icons[k];
        m.item[k].apart = k == 3;
        strcpy(m.item[k].text, texts[k]);
    }
    m.item[3].love = 1;
    host_clip(c, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h - DV_TOP_H);
    dv_menu_paint(c, &m, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h - DV_TOP_H, 0,
                  1);
    host_num(dv_menu_at(&m, 90), DV_MENU_HEAD, "whose menu it is");
    host_num(dv_menu_at(&m, 122 + 45), 1, "the second thing in the menu");
    m.open = 1;
    for (k = 0; k < 3; ++k) {
        static const char *const who[3] = {"Anna Rossi", "Amiga Club",
                                           "Add account"};

        m.item[k].face = 1;
        m.item[k].color = k == 0 ? 4 : k + 3;
        m.item[k].on = k == 0;
        strcpy(m.item[k].text, who[k]);
        strcpy(m.item[k].initials, k == 0 ? "AR" : k == 1 ? "A" : "+");
    }
    host_clip(c, 620, 0, 260, h);
    host_num(dv_menu_height(&m, 100), 122 + 13 + 6 * 28,
             "a menu taller than its window");
    dv_menu_paint(c, &m, 620, 0, 260, h, 0, DV_MENU_HEAD);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-menu.png");
}

static void host_acc_file(const char *path, const char *want, const char *what)
{
    char text[200];
    FILE *f = fopen(path, "rb");
    size_t n = f != 0 ? fread(text, 1U, sizeof(text) - 1U, f) : 0U;

    text[n] = '\0';
    if (f != 0) {
        fclose(f);
    }
    host_num(f != 0 && strcmp(text, want) == 0, 1, what);
}

/* Several accounts, in a drawer of their own. */
static void host_accounts(void)
{
    char top[1024];
    FILE *f;

    host_num(getcwd(top, sizeof(top)) != 0, 1, "where we are");
    (void)system("rm -rf build/accounts-test && "
                 "mkdir -p build/accounts-test/data");
    host_num(chdir("build/accounts-test"), 0, "the drawer of the test");
    f = fopen("data/telegram-mui.txt", "wb");
    fputs("night\n", f);
    fclose(f);
    accounts_enter();
    host_num(accounts_now() == 1 && accounts_count() == 0 && !accounts_new(),
             1, "one account, as ever");
    accounts_signed("");
    host_num(accounts_count(), 0, "still no list");
    accounts_signed("Anna Rossi");
    host_num(access("data/telegram-accounts.txt", 0) != 0, 1,
             "one alone writes nothing");
    host_num(accounts_add(), 1, "one more");
    host_num(accounts_leave(), 1, "a new start");
    host_acc_file("data/telegram-accounts.txt", "use 1\nnext 2\n1 Anna Rossi\n",
              "the list with a new one");
    host_acc_file("accounts/2/data/telegram-mui.txt", "night\n",
              "its looks came along");
    accounts_enter();
    host_num(accounts_now() == 2 && accounts_new(), 1, "in the new one");
    host_num(access("data/telegram-mui.txt", 0) == 0 &&
                 access("accounts", 0) != 0,
             1, "in its own drawer");
    (void)accounts_leave(); /* nobody signed in */
    host_acc_file("data/telegram-accounts.txt", "use 1\n1 Anna Rossi\n",
              "back to the first");
    accounts_enter();
    host_num(accounts_now(), 1, "the first again");
    host_num(accounts_add(), 1, "a second try");
    (void)accounts_leave();
    accounts_enter();
    accounts_signed("");
    accounts_signed("Bruno 2");
    host_num(accounts_now() == 2 && accounts_count() == 2 && !accounts_new() &&
                 strcmp(accounts_name(1), "Bruno 2") == 0,
             1, "two of them");
    (void)accounts_leave();
    host_acc_file("data/telegram-accounts.txt",
              "use 2\n1 Anna Rossi\n2 Bruno 2\n", "both in the list");
    accounts_enter();
    host_num(accounts_now(), 2, "the last one used");
    host_num(accounts_choose(5), 0, "one that is not there");
    host_num(accounts_choose(1), 1, "the other one");
    (void)accounts_leave();
    accounts_enter();
    host_num(accounts_now(), 1, "chosen");
    accounts_out();
    (void)accounts_leave();
    host_acc_file("data/telegram-accounts.txt", "use 2\n2 Bruno 2\n",
              "the first logged out");
    accounts_enter();
    host_num(accounts_now(), 2, "the one that is left");
    host_num(accounts_add(), 1, "the first drawer is free again");
    (void)accounts_leave();
    accounts_enter();
    host_num(accounts_now() == 1 && accounts_new(), 1, "a new first one");
    (void)accounts_leave();
    host_num(chdir(top), 0, "back");
}

/* A message with a photo, a video or a file while it is changed, and what
   it is once another one took its place. */
/* A message with an effect: its emoji by the time, and what plays once over
   the chat when it arrives, or when that emoji is clicked. */
static void host_effects(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static const moves_way way = {host_moving_clock, host_moving_file,
                                  host_moving_bad, host_moving_look,
                                  host_moving_show};
    tg_gui_message *m;
    dv_popup p;
    dv_spot at;
    dv_cell b;
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    int plain;
    int seen = 0;
    int k;

    memset(&p, 0, sizeof(p));
    host_num(effects_strip(&p, 0, 0UL, 0UL), 0, "no effects known here");
    host_num(effects_at(0, &hi, &lo), EFFECTS_NONE,
             "and none to choose");
    host_moving_make("build/moving-2.dat", 12);
    s->message_count = 0;
    s->open_chat_valid = 1;
    s->open_chat.peer_id_lo = 77UL;
    memset(&host_moving, 0, sizeof(host_moving));
    host_moving.c = c;
    host_moving.s = s;
    host_moving.w = w;
    host_moving.h = h;
    host_moving.clock = 5000UL;
    c->spot = host_moving_spot;
    c->sticker = host_moving_sticker;
    host_clip(c, x, 0, w, h);
    moves_begin(&way, 4UL * 1024UL * 1024UL);
    m = host_part(s, "Good evening", 0, 0UL, 0UL, 0UL);
    m->id = 5UL;
    effects_look(s, host_moving.clock, 1);
    dv_chat_layout(c, &host_moving.v, s, w);
    plain = host_moving.v.box[0].bw;
    m->effect_lo = 2UL;
    effects_look(s, host_moving.clock, 1);
    host_num(effects_on(), 0, "a chat that was there plays nothing");
    dv_chat_effects(host_effect_face);
    m = host_part(s, "Happy birthday!", 1, 0UL, 0UL, 0UL);
    m->id = 6UL;
    m->effect_lo = 2UL;
    dv_chat_layout(c, &host_moving.v, s, w);
    host_num(host_moving.v.box[0].bw > plain, 1, "room for its emoji");
    effects_look(s, host_moving.clock, 1);
    host_num(effects_on(), 1, "one that arrives plays");
    moves_paint();
    host_moving_paint(c, x, 0);
    host_num(moves_seen(0UL, 2UL), 1, "over the chat");
    moves_beat();
    (void)host_moving_run(200UL);
    host_num(host_moving.shown > 2, 1, "it moves");
    host_num(host_moving_off(x, w, h) <= 3, 1, "between the rest");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-effects.png");
    host_num(effects_beat(host_moving.clock), 0, "not done yet");
    (void)host_moving_run(2000UL);
    host_num(effects_beat(host_moving.clock), 1, "once");
    host_num(effects_on(), 0, "and it is over");
    moves_paint();
    host_moving_paint(c, x, 0);
    host_num(moves_seen(0UL, 2UL), 0, "gone from the chat");
    effects_play(m, host_moving.clock); /* clicked, before the next beat */
    host_num(effects_beat(host_moving.clock), 0, "from its start again");
    effects_play(&s->messages[0], host_moving.clock);
    moves_paint();
    host_moving_paint(c, x, 0);
    (void)dv_chat_bubble(&host_moving.v, h, 0, 0, &b);
    host_num(effects_over(0UL, 9UL, x + b.x + 20, b.y + b.h - 10, 9, 9), 1,
             "by its message");
    host_num(effects_over(0UL, 2UL, x + b.x + 20, b.y + b.h - 10, 9, 9), 0,
             "it is not in its own way");
    for (k = b.x; k < b.x + b.w; ++k) {
        seen += dv_chat_spot(c, &host_moving.v, s, w, h, 0, k,
                             b.y + b.h - 12, &at) &&
                at.kind == DV_SPOT_EFFECT && at.id == 5UL;
    }
    host_num(seen > 12 && seen < 24, 1, "its emoji can be clicked");
    m->effect_lo = 9UL; /* a file that never comes */
    effects_play(m, host_moving.clock);
    host_num(effects_beat(host_moving.clock + 5000UL), 0, "waited for");
    host_num(effects_beat(host_moving.clock + 13000UL), 1, "not for ever");
    dv_chat_effects(0);
    moves_end();
    c->spot = 0;
    c->sticker = host_sticker;
    dv_backdrop_free(&host_moving.v.backdrop);
}

static void host_swap(dv_canvas *c, int x, int y, int w)
{
    static tg_gui_state now;
    tg_gui_chat_driver again;
    tg_chat_driver driver;
    tg_chat_message_row row;
    tg_gui_message *m = &now.messages[1];
    int k;

    now.message_count = 2;
    now.messages[0].id = 7UL;
    m->id = 8UL;
    m->picked = 1U;
    strcpy(m->text, "Before");
    host_num(dv_swap_can(m), DV_SWAP_NOT, "words have no file");
    memset(&row, 0, sizeof(row));
    row.id = 8UL;
    row.text = "After";
    row.has_photo = 1;
    row.photo_id_lo = 9UL;
    tg_gui_renew_driver_bind(&again, &now, &driver);
    driver.on_message(driver.ctx, &row);
    row.id = 90UL;
    driver.on_message(driver.ctx, &row);
    host_num(now.message_count, 2, "a message read again adds none");
    host_num((long)now.msg_gen, 1L, "one message was read again");
    host_num(m->photo_id_lo == 9UL && m->picked &&
                 strcmp(m->text, "After") == 0,
             1, "it is what was read");
    host_num(dv_swap_can(m), DV_SWAP_SEEN, "a photo");
    m->photo_is_link = 1;
    host_num(dv_swap_can(m), DV_SWAP_NOT, "a link's picture");
    m->photo_is_link = 0;
    m->has_document = 1;
    host_num(dv_swap_can(m), DV_SWAP_FILE, "a file with a picture");
    m->playable = 1;
    host_num(dv_swap_can(m), DV_SWAP_SEEN, "a video");
    m->playable = 2;
    host_num(dv_swap_can(m), DV_SWAP_NOT, "a voice message");
    m->playable = 0;
    m->resend_kind = 1;
    host_num(dv_swap_can(m), DV_SWAP_NOT, "a sticker");
    host_num(dv_swap_at(20), 1, "the pencil");
    host_num(dv_swap_at(60), 0, "the words beside it");
    now.messages[0].has_photo = 1;
    now.messages[0].photo_width = 450UL;
    now.messages[0].photo_height = 800UL;
    m->has_photo = 0;
    host_clip(c, x, y, w, 3 * DV_BAR_H);
    for (k = 0; k < 3; ++k) {
        dv_bar_paint(c, DV_ICON_EDIT, "Edit message", "Tre giorni alla fiera",
                     x, y + k * DV_BAR_H, w, 0);
        dv_swap_paint(c, &now.messages[k == 2], x, y + k * DV_BAR_H, k == 1);
    }
}

static void host_popup(dv_canvas *c, int x, int y, int w, int h)
{
    static dv_popup p;
    static const int icons[10] = {DV_ICON_REPLY,   DV_ICON_CHATS,
                                  DV_ICON_EDIT,    DV_ICON_UNPIN,
                                  DV_ICON_COPY,    DV_ICON_TRANSLATE,
                                  DV_ICON_FORWARD, DV_ICON_BOOKMARK,
                                  DV_ICON_HIDE,    DV_ICON_DELETE};
    static const char *const texts[10] = {
        "Reply",     "Message Anna",  "Edit",
        "Unpin",     "Copy text",     "Translate",
        "Forward to...", "Forward to Saved", "Hide message",
        "Delete"};
    int k;

    for (k = 0; k < 8; ++k) {
        p.react[k] = k < 6 ? tg_reaction_default(k)
                     : k < 7 ? 0UL : DV_POPUP_OWN;
    }
    p.chosen[1] = 1;
    p.chosen[4] = DV_POPUP_SHUT;
    p.reacts = 8;
    p.count = 10;
    for (k = 0; k < p.count; ++k) {
        p.item[k].icon = icons[k];
        strcpy(p.item[k].text, texts[k]);
    }
    dv_popup_measure(c, &p);
    host_clip(c, x, y, w, h);
    {   /* words with no blank where the line ends */
        static const char path[] =
            "Saved in Work:Internet/Downloads/Amigram/una_cartella_lunga/"
            "programma-con-un-nome-che-non-finisce-mai_e_va_avanti_ancora"
            "_1.2.3_AmigaOS4_MorphOS_AROS.lha";
        static const char solid[] = "WWWWWWWWWWWWWWWWWWWWWWWW";
        int one = dv_text_width(c, DV_FONT_TEXT, "WWWW", 4UL);

        host_num(dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, one, solid, 1, 0), 6,
                 "a word over six lines");
        host_num(dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, 1, "abc", 1, 0), 3,
                 "no room at all");
        host_num(dv_wrapped(c, DV_FONT_TEXT, 0UL, 0, 0, 3 * one, "two words",
                            1, 0), 1, "words that fit");
        dv_toast_paint(c, path, x, y, w, h - DV_BAR_H - DV_COMPOSE_H);
        host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-toast.png");
    }
    dv_toast_paint(c, "Forwarded to Saved Messages", x, y, w,
                   h - DV_BAR_H - DV_COMPOSE_H);
    dv_bar_paint(c, DV_ICON_REPLY, "Anna Rossi",
                 "Have you tried it on the real one?", x,
                 y + h - DV_BAR_H - DV_COMPOSE_H, w, 0);
    {
        static const dv_hear hear = {"Anna Rossi", "Sviluppo AmigaIta",
                                     "0:07", "1.5x", 1, 0, 380,
                                     0, 0, 0, 0, 0};

        dv_hear_paint(c, &hear, x, y, w, DV_HEAR_END);
    }
    dv_pin_paint(c, "Pinned 2/5", "Le regole del gruppo, da leggere prima", 2,
                 5, x, y + DV_HEAR_H, w, 0);
    dv_popup_paint(c, &p, x + 210, y + 80, 6);
    {
        static dv_notice n;

        strcpy(n.head, "Sviluppo AmigaIta");
        strcpy(n.body, "Lallo: la nuova versione parte anche dal cassetto "
                       "RAM, provala \034quando puoi\034 e dimmi");
        strcpy(n.initials, "SA");
        dv_notice_paint(c, &n, x + 10, y + 10, DV_NOTICE_AWAY);
        host_num(dv_notice_at(DV_NOTICE_W - 5, 5), DV_NOTICE_AWAY,
                 "the card's cross");
        host_num(dv_notice_at(50, 50), DV_NOTICE_OPEN, "the card");
    }
}

/* How light a colour is to the eye, 0 to 1 (WCAG 2). */
static double host_light(unsigned long rgb)
{
    static const double part[3] = {0.0722, 0.7152, 0.2126};
    double sum = 0.0;
    int k;

    for (k = 0; k < 3; ++k) {
        double v = (double)(rgb >> (8 * k) & 255UL) / 255.0;

        sum += part[k] * (v <= 0.03928 ? v / 12.92
                                       : pow((v + 0.055) / 1.055, 2.4));
    }
    return sum;
}

/* The two themes that are not Telegram Desktop's: what is written on what,
   and how far apart the two are at least, in tenths. */
static void host_themes(int now)
{
    static const struct {
        int ink;
        int on;
        int least;
        const char *what;
    } pair[] = {{1, 0, 45, "a name on the ground"},
                {1, 3, 45, "a name under the mouse"},
                {2, 0, 45, "a time on the ground"},
                {2, 3, 45, "a time under the mouse"},
                {5, 0, 45, "a link on the ground"},
                {5, 3, 45, "a link under the mouse"},
                {6, 0, 45, "a bold name"},
                {10, 0, 45, "the ticks"},
                {11, 0, 45, "a draft"},
                {11, 3, 45, "a draft under the mouse"},
                {25, 0, 45, "an icon"},
                {25, 3, 45, "an icon under the mouse"},
                {46, 4, 45, "a button"},
                {46, 32, 45, "a button under the mouse"},
                {47, 8, 45, "the chosen chat"},
                {1, 12, 45, "a message"},
                {14, 12, 45, "its time"},
                {5, 12, 45, "its links"},
                {20, 12, 45, "a reply in it"},
                {22, 12, 45, "a code in it"},
                {1, 13, 45, "one's own message"},
                {15, 13, 45, "its time"},
                {18, 13, 45, "its forward"},
                {19, 13, 35, "its links"},
                {21, 13, 45, "a reply in it"},
                {23, 13, 45, "a code in it"},
                {46, 27, 45, "a file's icon in it"},
                {1, 26, 45, "a marked word"},
                {1, 33, 45, "a lit row"},
                {45, 44, 45, "the unread line"},
                {37, 34, 45, "a folder"},
                {38, 35, 40, "the chosen folder"},
                {37, 36, 45, "a folder under the mouse"},
                {48, 38, 45, "a folder's badge"},
                {48, 39, 45, "a quiet folder's badge"},
                {46, 9, 0, "a quiet chat's badge"}};
    static const int under[3] = {0, 3, 12};
    int theme;
    int k;
    int j;

    for (theme = DV_GREY; theme < DV_THEMES; ++theme) {
        dv_theme(theme);
        for (k = 0; k < (int)(sizeof(pair) / sizeof(pair[0])) + 27; ++k) {
            int many = (int)(sizeof(pair) / sizeof(pair[0]));
            int least = k < many ? pair[k].least : 45;
            unsigned long ink;
            unsigned long on;
            double a;
            double b;

            if (k < many) {
                ink = dv_color[pair[k].ink];
                on = dv_color[pair[k].on];
            } else { /* the names of people */
                j = k - many;
                ink = j < 24 ? dv_peer_color(j / 3, 0UL, 0UL)
                             : dv_role_color(1 + (j & 1));
                on = dv_color[under[j % 3]];
            }
            a = host_light(ink);
            b = host_light(on);
            a = a > b ? (a + 0.05) / (b + 0.05) : (b + 0.05) / (a + 0.05);
            if (a * 10.0 < (double)least) {
                printf("preview: theme %d, %s: %06lx on %06lx is %.1f\n",
                       theme, k < many ? pair[k].what : "a person's name",
                       ink, on, a);
                host_failed = 1;
            }
        }
    }
    dv_theme(now);
}

/* The log: it keeps the last lines, and an endless one is cut. */
static void host_trail(settings *set, tg_gui_state *s)
{
    char line[400];
    const char *text;
    int from = set->page;
    int k;
    int n = 0;

    for (k = 0; k < 130; ++k) {
        sprintf(line, "line %d\n", k);
        trail_add(line);
    }
    memset(line, 'x', sizeof(line) - 1U);
    line[sizeof(line) - 1U] = '\0';
    trail_add(line);
    text = trail_text();
    host_num(strncmp(text + 9, "line 31 \n", 9U), 0, "the oldest line");
    for (; *text != '\0'; ++text) {
        n += *text == '\n';
    }
    host_num(n, 100, "the lines of the log");
    host_num(settings_do(set, s, TRAIL_PAGE), SETTINGS_DONE, "the log");
    settings_rows(set, s, 0);
    host_num(set->info.count, 103, "its rows");
    host_num((long)strlen(set->info.row[3].text), 190, "the last one");
    host_num(strcmp(set->info.row[4].text, "line 129 "), 0, "the one before");
    host_num(settings_do(set, s, TRAIL_COPY), SETTINGS_COPY, "copied");
    set->page = from;
}

/* For how long a chat is muted. */
static void host_span(void)
{
    char answers[NOTICES_ANSWERS];

    host_num((long)notices_span("", "", "1"), 60, "a minute");
    host_num((long)notices_span("2", " 3", "4"), 2 * 86400L + 3 * 3600L + 240,
             "days, hours and minutes");
    host_num((long)notices_span("365", "", ""), 365L * 86400L, "a year");
    host_num((long)notices_span("", "0", ""), 0, "nothing");
    host_num((long)notices_span("365", "", "1"), 0, "more than a year");
    host_num((long)notices_span("", "9999", ""), 0, "too many hours");
    host_num((long)notices_span("", "", "-5"), 0, "no number");
    host_num((long)notices_span("", "", "4294967297"), 0, "a long one");
    notices_answers(answers);
    host_same(answers,
              "For 1 hour|For 8 hours|For another time...|Until I unmute|"
              "Cancel",
              "one more answer");
}

/* The files saved from here. */
static void host_saves(dv_canvas *c, settings *set, tg_gui_state *s, int h)
{
    static tg_gui_saved file[2];
    int from = set->page;

    set->page = SAVES_PAGE;
    host_same(settings_title(set), "Downloads", "the page's title");
    host_same(saves_name("Work:Amigram/downloads/a.lha"), "a.lha", "a file");
    host_same(saves_name("RAM:b.txt"), "b.txt", "one of a volume");
    host_same(saves_name("c"), "c", "one of here");
    set->info.count = 0;
    saves_list(set, file, 0);
    host_num(set->info.count, 1, "none, and it says so");
    strcpy(file[0].path, "Work:Amigram/downloads/Scout_3.7.lha");
    strcpy(file[0].chat, "MorphOS");
    file[0].size = 312UL * 1024UL;
    strcpy(file[1].path, "RAM:minutes.pdf");
    file[1].size = 900UL;
    set->info.count = 0;
    saves_list(set, file, 2);
    host_num(set->info.count, 2, "two files");
    host_same(set->info.row[0].text, "Scout_3.7.lha", "its name");
    host_same(set->info.row[0].sub, "312.0 KB, MorphOS", "size and chat");
    host_same(set->info.row[1].sub, "900 B", "a chat not known");
    host_same(set->info.row[0].tile, "lha", "its tile");
    host_num(set->info.row[1].id, SAVES_FILE + 1, "the second");
    host_num(saves_at(set, SAVES_FILE) == 0, 1, "none was looked for");
    (void)dv_info_layout(c, &set->info, DV_INFO_W);
    host_clip(c, 0, 0, DV_INFO_W, h);
    dv_info_paint(c, &set->info, 0, 0, DV_INFO_W, h, 0, SAVES_FILE);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-saves.png");
    set->page = from;
    settings_rows(set, s, 0);
}

/* The sets of stickers: without a session there are none, so the rows are
   put together here to be looked at. */
static void host_packs(dv_canvas *c, settings *set, tg_gui_state *s, int h)
{
    static dv_info_shot still[4];
    static const char *const names[4] = {"Hot Cherry", "Great Minds",
                                         "Cats in boxes, the second set",
                                         "Resistance Dog"};
    const dv_info *info = &set->info;
    char lines[PACKS_LINES];
    int from = set->page;
    int emoji = 1;
    int k;

    packs_begin();
    host_num(packs_large() && packs_loop(), 1, "as Telegram Desktop has it");
    packs_write(lines);
    host_num(strcmp(lines, "large=on\nloop=on\n"), 0, "their lines");
    host_num(packs_line("large=off") && packs_line("loop=off") &&
                 !packs_line("large"),
             1, "read again");
    host_num(packs_large() || packs_loop(), 0, "both off");
    host_num(packs_do(set, s, PACKS_LARGE), PACKS_LOOK, "the switch");
    host_num(packs_large(), 1, "it is on");
    packs_begin();
    host_num(packs_do(set, s, PACKS_PAGE), PACKS_READ, "the page");
    host_num(set->page == PACKS_PAGE && packs_back() == from, 1,
             "and the way back");
    host_same(settings_title(set), "Manage sticker sets", "its title");
    settings_rows(set, s, 0);
    host_num(info->count, 2, "the lists, and that this one is empty");
    host_num(packs_can(set, PACKS_ROW), 0, "no menu where there is no set");
    host_num(packs_step(set, 0, 900), 0, "nor a picture to look for");
    for (k = 0; k < 4; ++k) {
        dv_info_row *row;

        if (k == 0) {
            set->info.count = 1;
        }
        row = settings_add(set, DV_INFO_TILE, PACKS_ROW + k * PACKS_STEP, -1,
                           names[k]);
        still[k].sticker = 1;
        still[k].w = still[k].h = k == 3 ? 0 : 128;
        row->shot = &still[k];
        row->sub = k == 1 ? "Removed" : "Stickers: 24";
        row->act = PACKS_ACT + k * PACKS_STEP;
        strcpy(row->tile, "R");
        if (k == 1) {
            strcpy(row->value, "Undo");
            row->id = 0;
        }
    }
    (void)dv_info_layout(c, &set->info, 319);
    host_num(dv_info_id(info, dv_info_at(info, 319, 20, 10)), PACKS_TAB,
             "the first list");
    host_num(dv_info_id(info, dv_info_at(info, 319, 160, 10)), PACKS_TAB + 1,
             "the second");
    host_num(dv_info_id(info, dv_info_at(info, 319, 318, 10)), PACKS_TAB + 2,
             "the third");
    host_num(dv_info_id(info, dv_info_at(info, 319, 100, info->row[1].y + 9)),
             PACKS_ROW, "a set");
    host_num(dv_info_id(info, dv_info_at(info, 319, 300, info->row[1].y + 9)),
             PACKS_ACT, "its cross");
    host_num(dv_info_id(info, dv_info_at(info, 319, 100, info->row[2].y + 9)),
             0, "one that is gone");
    host_num(dv_info_id(info, dv_info_at(info, 319, 270, info->row[2].y + 9)),
             PACKS_ACT + PACKS_STEP, "it can come back");
    host_clip(c, 0, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set->info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0,
                  2 * DV_INFO_SHOTS_MAX + 1);
    for (k = 1; k < 5; ++k) {
        dv_info_row *row = &set->info.row[k];

        strcpy(row->value, k == 2 ? "Added" : "Add");
        row->act = k == 2 ? 0 : PACKS_ACT + (k - 1) * PACKS_STEP;
        row->sub = "Stickers: 24";
    }
    set->info.row[0].on = 1;
    settings_add(set, DV_INFO_MORE, PACKS_MORE, -1, "Show more");
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, 320, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 320, 0, 319, 0);
    dv_info_paint(c, &set->info, 320, DV_TOP_H, 319, h - DV_TOP_H, 0,
                  DV_INFO_SHOTS_MAX);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-packs.png");
    host_num(packs_do(set, s, PACKS_TAB + 1), PACKS_READ, "another list");
    host_num(packs_do(set, s, PACKS_TAB + 1), PACKS_SHOW, "it is on show");
    host_num(packs_is(PACKS_ACT + 129 * PACKS_STEP) && !packs_is(7901) &&
                 !packs_is(HABITS_PAGE),
             1, "which rows are of here");
    (void)packs_do(set, s, PACKS_PAGE_EMOJI);
    host_same(settings_title(set), "Custom emoji sets", "the other page");
    host_num(packs_back(), from, "with the same way back");
    (void)packs_see(&emoji);
    host_num(emoji, 1, "its sets are of emoji");
    packs_end();
    packs_begin();
    set->page = from;
    settings_rows(set, s, 0);
}

/* A pattern as Telegram's are: figures, with lines and filled. */
static const char host_pattern[] =
    "<?xml version=\"1.0\"?><!-- <svg> --><svg viewBox=\"0 0 100 200\" "
    "xmlns=\"http://www.w3.org/2000/svg\"><defs><style>.a{fill:none;"
    "stroke:#000;stroke-width:3;stroke-linecap:round}</style><rect "
    "width=\"100\" height=\"200\"/></defs><g><circle class=\"a\" cx=\"22\" "
    "cy=\"24\" r=\"11\"/><g transform=\"translate(70 40) rotate(45)\"><rect "
    "x=\"-10\" y=\"-10\" width=\"20\" height=\"20\" rx=\"4\"/></g><path "
    "class=\"a\" d=\"M15 80q10-20 20 0t20 0\"/><path d=\"M70 100a14 14 0 "
    "1 0 1 0zm-5 8h10v12h-10z\" fill-rule=\"evenodd\"/><polygon "
    "points=\"20,120 34,146 6,146\"/><line class=\"a\" x1=\"60\" "
    "y1=\"150\" x2=\"88\" y2=\"162\"/><path d=\"M30 165v20h20c0-11-9-20-20"
    "-20Z\" opacity=\".5\"/></g></svg>";

static void host_svg(void)
{
    static const char *const bad[] = {
        "", "no drawing", "<svg", "<svg viewBox=\"0 0 0 0\"/>",
        "<svg viewBox=\"0 0 9 9\"></svg>", "<g/>",
        "<svg viewBox=\"0 0 9 9\"><path d=\"M\""
    };
    unsigned long len = (unsigned long)strlen(host_pattern);
    unsigned long k;
    int w = 0;
    unsigned char *m = svg_mask(host_pattern, len, 400, &w);

    host_num(m != 0, 1, "a pattern is read");
    if (m == 0) {
        return;
    }
    host_num(w, 200, "as wide as it is high");
#define HOST_AT(x, y) m[2L * (y)*w + 2L * (x)]
    host_num(HOST_AT(90, 190), 0, "what is only defined is not drawn");
    host_num(HOST_AT(22, 24), 0, "a ring is empty");
    host_num(HOST_AT(33, 24), 255, "and has its line");
    host_num(HOST_AT(70, 28), 255, "a square turned is higher");
    host_num(HOST_AT(61, 31), 0, "and has no corner there");
    host_num(HOST_AT(25, 70), 255, "a curve goes up");
    host_num(HOST_AT(45, 90), 255, "and the next one down");
    host_num(HOST_AT(70, 104), 255, "a disc made of an arc");
    host_num(HOST_AT(70, 114), 0, "with a hole");
    host_num(HOST_AT(20, 140), 255, "a triangle");
    host_num(HOST_AT(74, 156), 255, "a line");
    host_num(HOST_AT(36, 178) > 124 && HOST_AT(36, 178) < 131, 1,
             "half of it shows");
#undef HOST_AT
    free(m);
    for (k = 0UL; k < sizeof(bad) / sizeof(bad[0]); ++k) {
        host_num(svg_mask(bad[k], (unsigned long)strlen(bad[k]), 40, &w) == 0,
                 1, bad[k]);
    }
    for (k = 0UL; k < len; k += 3UL) { /* only not to fall over */
        free(svg_mask(host_pattern, k, 40, &w));
    }
}

/* A chat in the colours of its theme, a light one and one on black, and
   that nothing else has them. */
static void host_dressed(dv_canvas *c, tg_gui_state *s, dv_chat *v, int x,
                         int w, int h)
{
    static const dv_dress looks[2] = {
        {1, 0xb06cc7UL, 0x9a4fb5UL, 2, {0xf4e2ffUL, 0xffe0eaUL, 0, 0}},
        {1, 0x4fa9c9UL, 0xffffffUL, 3, {0x9d5cd0UL, 0x4c7be0UL, 0x2f9e9aUL,
                                        0}}
    };
    static const unsigned long ground[2][4] = {
        {0xf3c9e6UL, 0xe8b8f0UL, 0xc9b2f5UL, 0xf7d5c8UL},
        {0x7fa381UL, 0x6f7be0UL, 0x9c4fb8UL, 0x3f7f95UL}
    };
    unsigned long was[DV_COLORS];
    dv_paper p;
    int k;

    memcpy(was, dv_color, sizeof(was));
    dv_dress_begin(dv_dress_worn(), 1, 1, 2);
    host_num(memcmp(was, dv_color, sizeof(was)), 0, "a chat without a look");
    dv_dress_end();
    dv_dress_begin(&looks[1], 1, 0, 100);
    host_num((long)DV_C_OUT, 0x9d5cd0L, "the first colour at the top");
    host_num((long)DV_C_FG, 0xffffffL, "white is read on it");
    host_num((long)DV_C_OUT_FILE, 0xffffffL, "its own accent");
    host_num((long)DV_C_ON, (long)DV_C_OUT, "and what is written on that");
    dv_dress_begin(&looks[0], 1, 0, 100);
    host_num((long)DV_C_OUT, 0x9d5cd0L, "one at a time");
    dv_dress_end();
    host_num(memcmp(was, dv_color, sizeof(was)), 0, "all put back");
    dv_dress_begin(&looks[1], 1, 50, 100);
    host_num((long)DV_C_OUT, 0x4c7be0L, "the next one in the middle");
    dv_dress_end();
    dv_dress_begin(&looks[1], 1, 900, 100);
    host_num((long)DV_C_OUT, 0x2f9e9aL, "the last one at the end");
    dv_dress_end();
    dv_dress_begin(&looks[0], 0, 0, 100);
    host_num(DV_C_OUT == was[13] && DV_C_FG == was[1], 1,
             "another's message is not coloured");
    host_num((long)DV_C_ACTIVE_TEXT, 0xb06cc7L, "but for the accent");
    dv_dress_end();
    host_clip(c, x, DV_TOP_H, w, h);
    for (k = 0; k < 2; ++k) {
        memset(&p, 0, sizeof(p));
        p.colors = 4;
        memcpy(p.color, ground[k], sizeof(p.color));
        p.pattern = 1;
        p.strength = k == 0 ? 45 : -55;
        p.h = 600;
        p.pixels = svg_mask(host_pattern, (unsigned long)strlen(host_pattern),
                            600, &p.w);
        dv_wall_set(1, &p);
        dv_backdrop_free(&v->backdrop);
        dv_dress_wear(&looks[k]);
        dv_chat_paint(c, v, s, x, DV_TOP_H, w, h, 0);
        host_png(((host_ctx *)c->ctx)->cg,
                 k == 0 ? "build/dv-preview-dress.png"
                        : "build/dv-preview-dress2.png");
    }
    dv_dress_wear(0);
    dv_wall_set(1, 0);
    dv_backdrop_free(&v->backdrop);
    host_num(memcmp(was, dv_color, sizeof(was)), 0, "the window's own again");
}

static unsigned long host_paper_at(const dv_paper *p, int x, int y)
{
    static unsigned char rgb[60 * 40 * 3];
    const unsigned char *at = rgb + 3 * (y * 60 + x);

    dv_paper_draw(rgb, 60, 40, p);
    return (unsigned long)at[0] << 16 | (unsigned long)at[1] << 8 | at[2];
}

static void host_papers(void)
{
    dv_paper p;
    int k;

    memset(&p, 0, sizeof(p));
    host_num(dv_paper_is(&p), 0, "no wallpaper");
    p.colors = 1;
    p.color[0] = 0x336699UL;
    host_num((long)host_paper_at(&p, 59, 39), 0x336699L, "one colour");
    p.colors = 2;
    p.color[0] = 0xff0000UL;
    p.color[1] = 0x0000ffUL;
    host_num((long)host_paper_at(&p, 30, 0), 0xff0000L, "the first above");
    host_num(host_paper_at(&p, 3, 39) < 0x100000UL, 1, "the other below");
    p.turn = 90;
    host_num(host_paper_at(&p, 59, 20) > 0xf00000UL, 1, "from the right");
    host_num(host_paper_at(&p, 0, 20) < 0x020000UL, 1, "to the left");
    p.turn = 45;
    host_num(host_paper_at(&p, 59, 0) > 0xf00000UL, 1, "from a corner");
    host_num(host_paper_at(&p, 0, 39) < 0x100000UL, 1, "to the other one");
    /* the left half of a pattern as wide as high: it is there twice */
    p.colors = 1;
    p.color[0] = 0x808080UL;
    p.pattern = 1;
    p.strength = 100;
    p.w = p.h = 40;
    p.pixels = (unsigned char *)malloc(1600U);
    for (k = 0; p.pixels != 0 && k < 1600; ++k) {
        p.pixels[k] = k % 40 < 20 ? 255 : 0;
    }
    host_num((long)host_paper_at(&p, 20, 9), 0x404040L, "darker there");
    host_num((long)host_paper_at(&p, 40, 9), 0x808080L, "not beside it");
    host_num((long)host_paper_at(&p, 55, 9), 0x404040L, "and once more");
    p.strength = -50;
    host_num((long)host_paper_at(&p, 40, 9), 0L, "on black");
    host_num((long)host_paper_at(&p, 20, 9), 0x3f3f3fL, "in its colour");
    host_num(dv_paper_blur(&p), 0, "a pattern is never blurred");
    dv_paper_free(&p);
    p.w = 900;
    p.h = 40;
    p.pixels = (unsigned char *)malloc(900U * 40U * 3U);
    for (k = 0; p.pixels != 0 && k < 900 * 40 * 3; ++k) {
        p.pixels[k] = k / 3 % 900 < 450 ? 0 : 200;
    }
    host_num(dv_paper_blur(&p), 1, "a picture is");
    host_num(p.w == 450 && p.h == 20, 1, "and small");
    host_num(p.pixels[0] == 0 && p.pixels[449 * 3] > 197, 1, "its ends");
    host_num(p.pixels[225 * 3] > 70 && p.pixels[225 * 3] < 130, 1,
             "no edge any more");
    dv_paper_free(&p);
}

/* The wallpapers: the look file's lines, the file taken for all chats, and
   how the gallery and one of them look, put together here. */
static void host_walls(dv_canvas *c, settings *set, tg_gui_state *s, int h)
{
    static dv_info_shot shot[9];
    static dv_paper paper[9];
    static dv_dress look[6];
    static char face[16];
    static const unsigned long tint[7][4] = {
        {0xdbddbbUL, 0x6ba587UL, 0xd5d88dUL, 0x88b884UL},
        {0xfec496UL, 0xdd6cb9UL, 0x962fbfUL, 0x4f5bd5UL},
        {0x8adbf2UL, 0x888decUL, 0xe39fecUL, 0x679cedUL},
        {0x7fa381UL, 0xfff5c5UL, 0x336f55UL, 0xfbe37dUL},
        {0xf9e0a7UL, 0xe8a26bUL, 0, 0},
        {0x9fb8d3UL, 0, 0, 0},
        {0x2a7d8fUL, 0x6a3fa0UL, 0xc0506bUL, 0x355c9aUL}
    };
    char lines[WALLS_LINES];
    char again[WALLS_LINES];
    char line[WALLS_LINES];
    dv_paper p;
    dv_info_row *row;
    FILE *f;
    int from = set->page;
    int k;

    walls_begin();
    walls_write(lines);
    host_same(lines, "wall=\nblur=off\n", "Telegram's own colours");
    strcpy(line, "paper=1a2b 99 2 ff0000 00ff00 0 0 45 0 0 0 0");
    host_num(walls_line(line) && !walls_line("walls=1"), 1, "its line");
    walls_write(again);
    host_same(again,
              "wall=\nblur=off\npaper=1a2b 99 2 ff0000 00ff00 000000 "
              "000000 45 0 0 0 0\n",
              "written as it was read");
    walls_start();
    {
        dv_backdrop b;

        memset(&b, 0, sizeof(b));
        host_clip(c, 0, 0, 100, 100);
        dv_backdrop_paint(c, &b, 0, 0, 100, 100);
        host_num(b.rgb != 0 && b.rgb[1] > b.rgb[99 * 3 + 1], 1,
                 "it is behind the chats, turned");
        dv_backdrop_free(&b);
    }
    walls_begin();
    dv_wall_set(0, 0);
    host_num(walls_do(set, s, WALLS_PAGE), WALLS_READ, "the page");
    host_num(set->page == WALLS_PAGE && walls_back(WALLS_PAGE) == from, 1,
             "and the way back");
    host_same(settings_title(set), "Choose a wallpaper", "its title");
    settings_rows(set, s, 0);
    host_num(set->info.count, 2, "only a file, without a session");
    host_num(walls_do(set, s, WALLS_FILE), WALLS_ASK, "that file");
    host_num(walls_do(set, s, WALLS_CELL + 3 * WALLS_STEP), WALLS_SHOW,
             "one that is not there");
    host_num(set->page, WALLS_PAGE, "leads nowhere");
    (void)walls_pick(set, s, "build/no such file");
    host_num(set->page == WALLS_PAGE && s->status[0] != '\0', 1,
             "a file that cannot be read");
    host_num(walls_pick(set, s, "build/dv-preview-packs.png"), WALLS_SHOW,
             "one that can");
    host_num(set->page, WALLS_PAGE_SEE, "is shown first");
    settings_rows(set, s, 0);
    host_num(set->info.count, 3, "with a switch and a button");
    host_num(set->info.row[0].kind, DV_INFO_PAPER, "the picture");
    host_num(walls_do(set, s, WALLS_BLUR), WALLS_SHOW, "out of focus");
    settings_rows(set, s, 0);
    host_num(set->info.row[1].on, 1, "it is");
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, 640, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 640, 0, 319, 0);
    dv_info_paint(c, &set->info, 640, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    host_num(walls_step(set), WALLS_IDLE, "nothing more of it comes");
    host_num(walls_do(set, s, WALLS_APPLY), WALLS_SET, "it is taken");
    host_same(walls_file(), "build/dv-preview-packs.png", "for all chats");
    walls_write(lines);
    host_same(lines, "wall=build/dv-preview-packs.png\nblur=on\n",
              "its lines");
    host_num(walls_back(WALLS_PAGE_SEE), WALLS_PAGE, "back to the others");
    set->page = WALLS_PAGE;
    settings_rows(set, s, 0);
    host_num(set->info.row[1].id, WALLS_NONE, "and it can go");
    host_num(walls_do(set, s, WALLS_NONE), WALLS_SET, "it does");
    host_same(walls_file(), "", "none any more");
    host_num(walls_back(WALLS_PAGE_CHAT), -1, "a chat's closes the box");
    host_num(walls_chat(), 0, "no chat is open");
    host_num(walls_is(WALLS_CELL + 199 * WALLS_STEP) && !walls_is(PACKS_ROW) &&
                 !walls_is(7902),
             1, "which rows are of here");

    /* a pattern's file, gzipped as they are, but not made smaller */
    f = fopen("data/wallpaper.dat", "rb");
    if (f != 0) {
        fclose(f); /* somebody's own */
    } else {
        static const unsigned char head[11] = {0x1fU, 0x8bU, 8U, 0, 0, 0,
                                               0, 0, 0, 3U, 1U};
        unsigned int n = (unsigned int)strlen(host_pattern);
        unsigned char size[4];

        (void)mkdir("data", 0777);
        f = fopen("data/wallpaper.dat", "wb");
        size[0] = (unsigned char)n;
        size[1] = (unsigned char)(n >> 8);
        size[2] = (unsigned char)~n;
        size[3] = (unsigned char)(~n >> 8);
        if (f != 0) {
            (void)fwrite(head, 1U, sizeof(head), f);
            (void)fwrite(size, 1U, 4U, f);
            (void)fwrite(host_pattern, 1U, n, f);
            (void)fwrite("\0\0\0\0", 1U, 4U, f);
            size[2] = size[3] = 0;
            (void)fwrite(size, 1U, 4U, f);
            fclose(f);
        }
        walls_begin();
        (void)walls_line("paper=1 2 4 dbddbb 6ba587 d5d88d 88b884 0 1 50 0 "
                         "1");
        walls_start();
        (void)remove("data/wallpaper.dat");
        {
            static dv_backdrop b;

            host_clip(c, 0, 0, 640, h);
            dv_backdrop_paint(c, &b, 0, 0, 640, h);
            host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-paper.png");
            dv_backdrop_free(&b);
        }
        dv_wall_set(0, 0);
        walls_begin();
    }

    /* the gallery */
    set->page = WALLS_PAGE;
    settings_rows(set, s, 0);
    settings_add(set, DV_INFO_LINE, WALLS_NONE, DV_ICON_CLOSE,
                 "Use the default background");
    set->info.row[1] = set->info.row[2];
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    set->info.row[2] = set->info.row[3];
    set->info.count = 3;
    for (k = 0; k < 9; ++k) {
        shot[k].id = WALLS_CELL + k * WALLS_STEP;
        shot[k].id_lo = 1UL + (unsigned long)k;
        shot[k].w = 180;
        shot[k].h = 320;
        if (k < 7) {
            paper[k].colors = k < 4 || k == 6 ? 4 : k == 4 ? 2 : 1;
            memcpy(paper[k].color, tint[k], sizeof(tint[k]));
            paper[k].turn = 45;
            if (k < 2 || k == 6) {
                paper[k].pattern = 1;
                paper[k].strength = k == 6 ? -60 : 50;
                paper[k].h = 300;
                paper[k].pixels = svg_mask(
                    host_pattern, (unsigned long)strlen(host_pattern), 300,
                    &paper[k].w);
            }
            shot[k].paper = &paper[k];
        }
        shot[k].on = k == 1;
        if (k % 3 == 0) {
            row = settings_add(set, DV_INFO_SHOTS, 0, -1, "");
            row->shot = &shot[k];
            row->shots = 3;
            row->tall = 1;
        }
    }
    (void)dv_info_layout(c, &set->info, 319);
    k = set->info.row[3].y + 20;
    host_num(dv_info_id(&set->info, dv_info_at(&set->info, 319, 160, k)),
             WALLS_CELL + WALLS_STEP, "the second of them");
    host_clip(c, 0, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set->info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0,
                  3 * DV_INFO_SHOTS_MAX + 2);
    /* the looks of a chat, and one of them */
    host_num(walls_do(set, s, WALLS_THEME), WALLS_SHOW, "none to take away");
    host_num(walls_do(set, s, WALLS_THEME + WALLS_STEP), WALLS_SHOW,
             "none to look at");
    set->page = WALLS_PAGE_THEMES;
    host_num(walls_is_page(set->page) && walls_back(set->page) == -1, 1,
             "their page");
    host_same(settings_title(set), "Select theme", "its title");
    settings_rows(set, s, 0);
    host_num(set->info.count == 1 && set->info.row[0].shots == 1 &&
                 set->info.row[0].shot[0].on,
             1, "without a session there is only none");
    for (k = 0; k < 6; ++k) {
        look[k].is = 1;
        look[k].accent = tint[k % 3 + 1][2];
        look[k].own = k < 3 ? 0xffffffUL : 0x3a7bb0UL;
        look[k].colors = k < 3 ? 2 : 1;
        look[k].color[0] = k < 3 ? tint[k % 3 + 1][3] : 0xe4f5ffUL;
        look[k].color[1] = tint[k % 3 + 1][1];
        shot[k].id = WALLS_THEME + k * WALLS_STEP;
        shot[k].on = k == 2;
        shot[k].words = k == 0 ? "No theme" : ":)";
        shot[k].dress = k == 0 ? 0 : &look[k];
        shot[k].paper = k == 0 ? 0 : &paper[k];
        shot[k].w = k == 0 ? 0 : 180;
    }
    tg_gui_driver_text_from_utf8(face, sizeof(face), "\360\237\216\204");
    shot[1].words = face;
    set->info.count = 0;
    for (k = 0; k < 6; k += 3) {
        row = settings_add(set, DV_INFO_SHOTS, 0, -1, "");
        row->shot = &shot[k];
        row->shots = 3;
        row->tall = 1;
    }
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, 640, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 640, 0, 319, 0);
    dv_info_paint(c, &set->info, 640, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    /* one of them, for a chat */
    set->page = WALLS_PAGE_SEE;
    set->info.count = 0;
    row = settings_add(set, DV_INFO_PAPER, 0, -1,
                       "Apply the wallpaper in this chat.");
    row->text = "Apply the wallpaper in this chat.";
    row->sub = "Looks good.";
    row->shot = &shot[1];
    row->shots = 1;
    (void)settings_add(set, DV_INFO_MORE, WALLS_APPLY, -1, "Apply for me");
    (void)settings_add(set, DV_INFO_MORE, WALLS_BOTH, -1,
                       "Apply for me and Anna");
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, 320, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 320, 0, 319, 0);
    dv_info_paint(c, &set->info, 320, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-walls.png");
    for (k = 0; k < 9; ++k) {
        dv_paper_free(&paper[k]);
    }

    /* the open chat's goes before that of all */
    memset(&p, 0, sizeof(p));
    p.colors = 1;
    p.color[0] = 0x00ff00UL;
    dv_wall_set(0, &p);
    p.color[0] = 0x0000ffUL;
    dv_wall_set(1, &p);
    host_num((long)DV_C_SERVICE, 0x00007fL, "written on the chat's own");
    dv_wall_set(1, 0);
    host_num((long)DV_C_SERVICE, 0x007f00L, "on that of all of them");
    dv_wall_set(0, 0);
    walls_end();
    s->status[0] = '\0';
    set->page = from;
    settings_rows(set, s, 0);
}

/* The settings: the first page, and those it leads to. */
/* What comes down by itself: the page, the lines of the look file, and
   which files of a chat do. */
static void host_loads(dv_canvas *c, settings *set, tg_gui_state *s, int h)
{
    static tg_gui_message m;
    char lines[LOADS_LINES];
    int from = set->page;

    loads_begin();
    loads_write(lines);
    host_num(strcmp(lines, "loads=on\nfiles=0,0,0\n"), 0, "at first");
    host_num(loads_read("loads=off") && !loads_photos(0) && !loads_photos(2),
             1, "as it was written once");
    host_num(loads_read("loads=on,off,on") && loads_read("files=5,,700") &&
                 loads_photos(0) && !loads_photos(1) && loads_photos(2),
             1, "each kind its own");
    host_num(loads_files(0) == 5 && loads_files(1) == 0 &&
                 loads_files(2) == 100,
             1, "sizes there are");
    host_num(loads_read("load=on"), 0, "another line");
    {
        static const unsigned long kb[ROOM_KINDS] = {1024UL, 2560UL, 0UL,
                                                     512UL};

        host_num(room_told(kb, 1) && !room_told(kb, 1), 1, "what they take");
        host_num(settings_do(set, s, TG_GUI_SET_CACHE_CLEAR) ==
                         SETTINGS_DONE &&
                     set->page == ROOM_PAGE && room_back() == from,
                 1, "what is on the disk");
        settings_rows(set, s, 0);
        host_num(set->info.count == 7 &&
                     strcmp(set->info.row[1].value, "2.5 MB") == 0 &&
                     strcmp(set->info.row[5].value, "4.0 MB") == 0,
                 1, "by what it is");
        host_num(settings_do(set, s, ROOM_KIND + ROOM_FILMS) ==
                         SETTINGS_CLEAR &&
                     room_which() == ROOM_FILMS &&
                     settings_do(set, s, ROOM_ALL) == SETTINGS_CLEAR &&
                     room_which() == -1,
                 1, "one kind, or all");
        host_num(room_kind("tgav0000000100000002.jpg") == ROOM_FACES &&
                     room_kind("tgph0000000100000002-m.dat") == ROOM_MOVES &&
                     room_kind("tgph0000000100000002-l.jpg") ==
                         ROOM_PHOTOS &&
                     room_kind("mine.jpg") == -1,
                 1, "which kind a file is");
        set->page = from;
    }
    host_num(settings_do(set, s, LOADS_PAGE), SETTINGS_DONE, "the page");
    host_num(set->page == LOADS_PAGE && loads_back() == from, 1,
             "and the way back");
    host_num(settings_do(set, s, LOADS_FILES + 1), SETTINGS_CHOOSE,
             "how large the files of the groups may be");
    host_num(set->now, 0, "none for now");
    settings_choose(set, s, 2);
    host_num(loads_files(1), 2, "two megabytes");
    host_num(settings_do(set, s, LOADS_PHOTOS + 1), SETTINGS_SHOWN,
             "their photos");
    loads_write(lines);
    host_num(strcmp(lines, "loads=on\nfiles=5,2,100\n"), 0, "as chosen");
    settings_rows(set, s, 0);
    host_num(set->info.count, 11, "its rows");
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, 640, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 640, 0, 319, 0);
    dv_info_paint(c, &set->info, 640, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-loads.png");
    m.id = 9UL;
    m.has_document = 1;
    strcpy(m.text, "[File: nota.pdf (4 MB)]");
    host_num(dv_file_mb(&m), 4, "megabytes");
    host_num(loads_wants(s, &m), 1, "small enough for a private chat");
    s->open_chat.is_group = 1;
    host_num(loads_wants(s, &m), 0, "not for a group");
    s->channel = TG_GUI_CHANNEL_KNOWN | TG_GUI_CHANNEL_BROADCAST;
    host_num(loads_wants(s, &m), 1, "for a channel it is");
    strcpy(m.text, "[File: nota.pdf (900 KB)]");
    host_num(dv_file_mb(&m), 0, "less than one");
    strcpy(m.text, "[File: nota.pdf]");
    host_num(loads_wants(s, &m), 0, "nobody knows how large");
    s->open_chat.is_group = 0;
    s->channel = 0;
    loads_begin();
    set->page = from;
}

/* What this program does on this machine: the lines of the look file and
   the rows. */
static void host_habits(dv_canvas *c, settings *set, tg_gui_state *s, int h)
{
    char lines[HABITS_LINES];
    int from = set->page;

    habits_begin();
    habits_write(lines);
    host_num(strncmp(lines, "autolock=0\n", 11U), 0, "no lock of itself");
    host_num(habits_away(1000UL, 999999UL), 0, "never");
    set->page = ACCOUNT_PRIVACY;
    host_num(settings_do(set, s, HABITS_LOCK), SETTINGS_CHOOSE, "a lock");
    host_num(set->choices == 5 && set->now == 4, 1, "after how long");
    settings_choose(set, s, 1);
    host_num(habits_away(1000UL, 1299UL), 0, "not yet");
    host_num(habits_away(1000UL, 1300UL), 1, "five minutes");
    host_num(habits_away(1000UL, 10UL), 0, "the clock was put back");
    habits_write(lines);
    host_num(strncmp(lines, "autolock=300\n", 13U), 0, "kept");
    host_num(habits_read("autolock=3600") && !habits_away(0UL, 3599UL) &&
                 habits_away(0UL, 3600UL),
             1, "read again");
    host_num(habits_read("autolock=7") && !habits_away(0UL, 9999UL), 1,
             "a time there is not");
    host_num(habits_read("auto=1"), 0, "another line");
    host_num(habits_sends(0, 0) && habits_sends(0, 1) && !habits_sends(1, 0),
             1, "RETURN sends");
    host_num(settings_do(set, s, HABITS_SEND), SETTINGS_CHOOSE, "the key");
    settings_choose(set, s, 1);
    host_num(!habits_sends(0, 0) && habits_sends(0, 1) &&
                 !habits_sends(1, 1),
             1, "it takes CTRL");
    habits_write(lines);
    host_num(strstr(lines, "\nsend=ctrl\n") != 0, 1, "that is kept");
    host_num(habits_read("send=return") && habits_sends(0, 0), 1,
             "RETURN again");
    host_num(settings_do(set, s, HABITS_TWICE), SETTINGS_CHOOSE,
             "a double click");
    host_num(set->now == 0 && set->choices == 2, 1, "it replies");
    set->info.count = 0;
    habits_writing_rows(set);
    host_num(set->info.count, 3, "no reaction to choose then");
    settings_choose(set, s, 1);
    host_num(habits_twice() && habits_quick() == 0, 1,
             "it reacts, with what is not known");
    set->info.count = 0;
    habits_writing_rows(set);
    host_num(set->info.count == 4 && set->info.row[2].id == HABITS_QUICK, 1,
             "with what");
    host_num(settings_do(set, s, HABITS_SUGGEST) == SETTINGS_SHOWN &&
                 !habits_suggest() && !habits_read("suggest"),
             1, "no stickers for an emoji");
    host_num(habits_read("suggest=on") && habits_suggest(), 1,
             "they are offered again");
    host_num(settings_do(set, s, HABITS_QUICK), SETTINGS_QUICK,
             "all the reactions");
    habits_write(lines);
    host_num(strstr(lines, "\ntwice=react\n") != 0, 1, "kept as well");
    host_num(strstr(lines, "\nstill=\ncount=all\n") != 0, 1,
             "all of it moves, all are counted");
    host_num(settings_do(set, s, HABITS_MUTED), SETTINGS_SHOWN,
             "not the muted ones");
    habits_write(lines);
    host_num(strstr(lines, "\ncount=loud\n") != 0 && !habits_muted(), 1,
             "kept");
    host_num(habits_read("count=all") && habits_muted(), 1, "back again");
    set->page = 1003;
    host_num(settings_do(set, s, HABITS_PAGE), SETTINGS_DONE,
             "what moves");
    host_num(set->page == HABITS_PAGE && habits_back() == 1003, 1,
             "its page, and the way back");
    host_num(settings_do(set, s, HABITS_MOVE + HABITS_GIFS), SETTINGS_SHOWN,
             "the GIFs");
    (void)settings_do(set, s, HABITS_MOVE + HABITS_EMOJI);
    settings_rows(set, s, 0);
    host_num(set->info.count == 4 && set->info.row[0].on &&
                 !set->info.row[1].on && set->info.row[2].on &&
                 !set->info.row[3].on,
             1, "two of them stand still");
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, 640, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, 640, 0, 319, 0);
    dv_info_paint(c, &set->info, 640, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    habits_write(lines);
    host_num(strstr(lines, "\nstill=emoji gifs \n") != 0, 1, "their names");
    host_num(habits_read("still=stickers effects ") &&
                 !habits_moves(HABITS_STICKERS) &&
                 habits_moves(HABITS_EMOJI) &&
                 !habits_moves(HABITS_EFFECTS) && habits_moves(HABITS_GIFS),
             1, "read again");
    habits_begin();
    set->page = from;
}

static void host_settings(dv_canvas *c, int h)
{
    static settings set;
    static dv_menu me;
    static tg_gui_state s;
    char now[48];
    int x = 0;
    int k;

    strcpy(me.name, "Anna Rossi");
    strcpy(me.initials, "AR");
    s.notify_mode = TG_GUI_NOTIFY_POPUP_TEXT;
    s.notify_beep = 1;
    s.notify_quiet = 30UL;
    s.photo_cache_limit_mb = 50UL;
    s.markdown = s.emoticon_replace = s.emoji_enabled = 1;
    s.inline_photos = s.list_previews = 1;
    strcpy(set.used, "38.4 MB");
    set.faces = set.pages = 1;
    for (k = 0; k < 3; ++k) {
        settings_rows(&set, &s, &me);
        (void)dv_info_layout(c, &set.info, 319);
        host_clip(c, x, 0, 319, h);
        dv_info_top_paint(c, settings_title(&set), k > 0, x, 0, 319, 0);
        dv_info_paint(c, &set.info, x, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
        x += 320;
        set.page = 0;
        settings_rows(&set, &s, &me);
        (void)settings_do(&set, &s, set.info.row[4 + k].id);
    }
    host_num(settings_do(&set, &s, SETTINGS_PAGES), SETTINGS_SHOWN,
             "a switch about the pictures");
    host_num(!set.pages && set.faces, 1, "that one alone");
    set.pages = 1;
    host_num(settings_do(&set, &s, TG_GUI_SET_NOTIFY), SETTINGS_CHOOSE,
             "a setting with choices");
    host_num(set.choices, 4, "the notifications' choices");
    host_num(set.now, 3, "the one in use");
    host_num(s.notify_mode, TG_GUI_NOTIFY_POPUP_TEXT, "nothing chosen yet");
    host_num(settings_do(&set, &s, TG_GUI_SET_QUIET), SETTINGS_CHOOSE,
             "the pause");
    host_num(set.now, 3, "30 seconds");
    strcpy(now, set.choice[0]);
    host_num(now[0] != '<' && set.choices == 5, 1, "the pause's choices");
    host_num(settings_do(&set, &s, TG_GUI_SET_CACHE), SETTINGS_CHOOSE,
             "the cache");
    host_num(set.choices == 6 && set.now == 1, 1, "50 MB of 6");
    host_num((int)s.photo_cache_limit_mb, 50, "the cache as it was");
    host_num(settings_do(&set, &s, TG_GUI_SET_AREXX_OFFLINE), SETTINGS_FILE,
             "the script when offline");
    host_num(settings_script(&s, TG_GUI_SET_AREXX_OFFLINE) ==
                 s.arexx_event[TG_GUI_AREXX_OFFLINE],
             1, "where its path is");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-settings.png");
    /* "Check now" stands under its switch, when that is on */
    s.update_can = 1;
    for (x = 0; x < 2; ++x) {
        int found = 0;

        s.update_check = x;
        set.page = 0;
        settings_rows(&set, &s, &me);
        for (k = 0; k < set.info.count; ++k) {
            found += set.info.row[k].id == SETTINGS_UPDATE_NOW &&
                     set.info.row[k - 1].id == TG_GUI_SET_UPDATES;
        }
        host_num(found, x, "the row to look for a version now");
    }
    host_num(settings_do(&set, &s, SETTINGS_UPDATE_NOW), SETTINGS_LOOK,
             "a look now");
    s.update_can = s.update_check = 0;
    /* the chats with notices of their own, from the page of the notices */
    set.page = 0;
    settings_rows(&set, &s, &me);
    for (k = 0; set.info.row[k].icon != DV_ICON_BELL; ++k) {
    }
    (void)settings_do(&set, &s, set.info.row[k].id);
    settings_rows(&set, &s, &me);
    x = set.page;
    for (k = 0; k < set.info.count &&
                set.info.row[k].id != NOTICES_GROUPS; ++k) {
    }
    host_num(k < set.info.count, 1, "the groups' notices on that page");
    host_num(settings_do(&set, &s, NOTICES_GROUPS), SETTINGS_READ,
             "they are asked for");
    settings_rows(&set, &s, &me);
    host_num(set.info.count, 0, "nothing is said before the answer");
    host_num(notices_back(), x, "back from them");
    host_num(settings_do(&set, &s, NOTICES_CHAT + 2), SETTINGS_CHOOSE,
             "what the notices of a chat may be");
    host_num(set.choices, 5, "its choices");
    set.choices = 0;
    set.page = 0;
    settings_rows(&set, &s, &me);
    for (k = 0; set.info.row[k].icon != DV_ICON_PHOTO ||
                set.info.row[k].id < SETTINGS_PAGE; ++k) {
    }
    (void)settings_do(&set, &s, set.info.row[k].id);
    settings_rows(&set, &s, &me);
    for (k = 0; k < set.info.count &&
                set.info.row[k].id != SETTINGS_THEME; ++k) {
    }
    host_num(k < set.info.count, 1, "the themes among the pictures");
    host_num(set.info.row[k + 1].id, SETTINGS_TINT, "the accent after them");
    x = set.page;
    (void)settings_do(&set, &s, SETTINGS_THEME);
    host_num(set.tint_from, x, "the way back from the themes");
    host_num(settings_do(&set, &s, SETTINGS_THEME + 1 + DV_BLUE),
             SETTINGS_TINTED, "another theme");
    host_num(set.theme, DV_BLUE, "the blue one");
    for (k = 0; k < 2; ++k) {
        settings_rows(&set, &s, &me);
        (void)dv_info_layout(c, &set.info, 319);
        host_clip(c, 320 * k, 0, 319, h);
        dv_info_top_paint(c, settings_title(&set), 1, 320 * k, 0, 319, 0);
        dv_info_paint(c, &set.info, 320 * k, DV_TOP_H, 319, h - DV_TOP_H, 0,
                      -1);
        set.page = x;
    }
    for (k = 0; k < set.info.count; ++k) {
        host_num(set.info.row[k].id == SETTINGS_TINT, 0,
                 "no accent in a theme that has its own");
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-themes.png");
    host_loads(c, &set, &s, h);
    host_saves(c, &set, &s, h);
    host_packs(c, &set, &s, h);
    host_svg();
    host_papers();
    host_walls(c, &set, &s, h);
    host_span();
    host_trail(&set, &s);
    (void)settings_do(&set, &s, SETTINGS_TONGUES);
    host_num(settings_do(&set, &s, SETTINGS_STORIES), SETTINGS_TOLD,
             "the row of the stories");
    host_num(set.stories, 1, "turned on");
    host_num(settings_do(&set, &s, SETTINGS_TONGUES + 3), SETTINGS_LEFT,
             "a language not to be translated");
    (void)settings_do(&set, &s, SETTINGS_TONGUES + 6);
    host_num(tongue_left(2) && tongue_left(5) && !tongue_left(3), 1,
             "English and Italian");
    host_habits(c, &set, &s, h);
    for (k = 0; k < 2; ++k) {
        settings_rows(&set, &s, 0);
        (void)dv_info_layout(c, &set.info, 319);
        host_clip(c, 320 * k, 0, 319, h);
        dv_info_top_paint(c, settings_title(&set), 1, 320 * k, 0, 319, 0);
        dv_info_paint(c, &set.info, 320 * k, DV_TOP_H, 319, h - DV_TOP_H, 0,
                      -1);
        set.page = 0;
    }
    tongue_left_read("");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-leave.png");
}

static void host_birthday(const char *text, int want, int day, int month,
                          int year)
{
    int got[3];
    char out[16];

    got[0] = got[1] = got[2] = -7;
    host_num(account_birthday(text, dv_date_day(2026, 12, 24), &got[0],
                              &got[1], &got[2]),
             want, text);
    if (want < 0) {
        return;
    }
    host_num(got[0], day, "the birthday's day");
    host_num(got[1], month, "its month");
    host_num(got[2], year, "its year");
    account_birthday_text(out, got[0], got[1], got[2]);
    host_num(account_birthday(out, dv_date_day(2026, 12, 24), &got[0],
                              &got[1], &got[2]) == want &&
                 got[0] == day && got[1] == month && got[2] == year,
             1, "a birthday as it is shown");
}

/* The rows of terms.c alone, column k. */
static void host_terms_draw(dv_canvas *c, settings *set, int k, int h)
{
    set->info.count = 0;
    terms_key_rows(set);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    terms_archive_rows(set);
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, k * 320, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, k * 320, 0, 319, 0);
    dv_info_paint(c, &set->info, k * 320, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
}

/* How many of its rows can be pressed. */
static int host_terms_rows(const settings *set)
{
    int n = 0;
    int k;

    for (k = 0; k < set->info.count; ++k) {
        n += terms_is(set->info.row[k].id);
    }
    return n;
}

static void host_terms(dv_canvas *c, settings *set, tg_gui_state *s, int h)
{
    tg_mtproto_global_privacy all;

    memset(&all, 0, sizeof(all));
    host_clip(c, 0, 0, 960, h);
    c->fill(c, 0, 0, 960, h, DV_C_MUTED);
    terms_take(&all, 0);
    host_terms_draw(c, set, 0, h);
    host_num(host_terms_rows(set), 4, "no switch Telegram does not offer");
    all.flags = TG_MTPROTO_GLOBAL_PREMIUM | TG_MTPROTO_GLOBAL_KEEP_UNMUTED |
                TG_MTPROTO_GLOBAL_KEEP_FOLDERS;
    terms_take(&all, 1);
    host_terms_draw(c, set, 1, h);
    host_num(host_terms_rows(set), 4, "all kept: the folders go without");
    host_num(settings_do(set, s, TERMS_WRITE), SETTINGS_CHOOSE,
             "who may write, chosen");
    host_num(set->now, 1, "contacts and Premium now");
    all.flags = TG_MTPROTO_GLOBAL_STARS | TG_MTPROTO_GLOBAL_ARCHIVE;
    all.stars_lo = 250UL;
    terms_take(&all, 0);
    host_terms_draw(c, set, 2, h);
    host_num(host_terms_rows(set), 5, "on already, so it is shown");
    (void)settings_do(set, s, TERMS_WRITE);
    host_num(set->now, -1, "a price is neither of the two");
    terms_take(0, -1);
    set->info.count = 0;
    terms_joined_row(set);
    host_num(host_terms_rows(set), 0, "a notice not read yet");
    terms_adult_row(set, -1L);
    terms_adult_row(set, 1L);
    host_num(host_terms_rows(set), 0, "18+ content, not mine to say");
    terms_adult_row(set, 2L);
    host_num(host_terms_rows(set) == 1 &&
                 !set->info.row[set->info.count - 1].on,
             1, "mine to say, and off");
    set->info.count = 1;
    terms_session_rows(set);
    host_num(set->info.count, 1, "no sessions read, no word of old ones");
    (void)settings_do(set, s, TERMS_SESSIONS);
    host_num(set->choices == 5 && set->now == -1, 1, "a week to a year");
    host_num(strcmp(set->choice[0], TG_STR(MSG_W_V_ONE_WEEK)) == 0 &&
                 strcmp(set->choice[1], TG_STR(MSG_W_V_ONE_MONTH)) == 0 &&
                 strncmp(set->choice[3], "6 ", 2U) == 0 &&
                 strncmp(set->choice[4], "12 ", 3U) == 0,
             1, "their words");
    host_num(settings_do(set, s, SELF_STATUS), SETTINGS_READ,
             "the emoji beside my name");
    settings_rows(set, s, 0);
    host_num(set->info.count == 1 && set->info.row[0].id == SELF_EMOJI &&
                 set->info.row[0].icon == DV_ICON_CHECK,
             1, "none, before they are read");
    host_num(settings_do(set, s, SELF_EMOJI + 1), SETTINGS_CHOOSE,
             "for how long");
    host_num(set->choices, 6, "until it is changed, to a week");
    host_num(settings_do(set, s, SELF_COLOR), SETTINGS_READ,
             "and its colour");
    host_num(account_back(set->page), 0, "back to the first page");
    set->info.count = 0;
    self_doors(set);
    host_num(set->info.count == 2 && set->info.row[0].value[0] != '\0' &&
                 set->info.row[1].value[0] != '\0',
             1, "what they are now");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-terms.png");
}

/* A page of Telegram Business in column k of a picture. */
static void host_business_page(dv_canvas *c, settings *set, tg_gui_state *s,
                               int k, int h)
{
    settings_rows(set, s, 0);
    (void)dv_info_layout(c, &set->info, 319);
    host_clip(c, k * 320, 0, 319, h);
    dv_info_top_paint(c, settings_title(set), 1, k * 320, 0, 319, 0);
    dv_info_paint(c, &set->info, k * 320, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
}

/* The row with that id, 0 = none. */
static const dv_info_row *host_business_row(const settings *set, int id)
{
    int k;

    for (k = 0; k < set->info.count; ++k) {
        if (set->info.row[k].id == id) {
            return &set->info.row[k];
        }
    }
    return 0;
}

/* A week in minutes from Monday and by its days, there and back. */
static void host_hours(void)
{
    static const unsigned short open[6][2] = {
        {10020, 10080}, /* Sunday from eleven, */
        {0, 120},       /* until two of the night */
        {540, 780},
        {780, 1080},    /* what touches is one */
        {1800, 3000},   /* Tuesday from six until two */
        {4320, 7200}    /* Thursday and Friday whole */
    };
    static tg_business_hours hours;
    static hours_week week;
    char text[80];

    memset(&hours, 0, sizeof(hours));
    memcpy(hours.open, open, sizeof(open));
    hours.count = 6;
    hours_split(&week, &hours);
    hours_day_text(text, sizeof(text), &week, 0);
    host_same(text, "09:00 - 18:00", "Monday, without Sunday's night");
    hours_day_text(text, sizeof(text), &week, 1);
    host_same(text, "06:00 - 02:00", "a night belongs to its evening");
    hours_day_text(text, sizeof(text), &week, 2);
    host_same(text, "closed", "Wednesday");
    hours_day_text(text, sizeof(text), &week, 4);
    host_same(text, "open 24 hours", "Friday");
    hours_day_text(text, sizeof(text), &week, 6);
    host_same(text, "23:00 - 02:00", "Sunday");
    host_num(hours_join(&hours, &week), 1, "back in minutes");
    host_num(hours.count, 5, "so many times");
    host_num(hours.open[0][0] == 0 && hours.open[0][1] == 120 &&
                 hours.open[1][0] == 540 && hours.open[1][1] == 1080 &&
                 hours.open[3][0] == 4320 && hours.open[3][1] == 7200 &&
                 hours.open[4][0] == 10020 && hours.open[4][1] == 10080,
             1, "the same times");
    host_num(hours_typed("9:30"), 570, "9:30");
    host_num(hours_typed(" 9 "), 540, "9");
    host_num(hours_typed("24:00"), 1440, "midnight");
    host_num(hours_typed("24:01"), -1, "past it");
    host_num(hours_typed("9:75"), -1, "no such minute");
    host_num(hours_typed("nine"), -1, "a word");
    host_num(hours_typed(""), -1, "nothing");
    /* Monday 5 January 2026, 08:15 UTC, in Rome and in New York */
    host_num((int)hours_now(1767600900UL, 3600L), 555, "a quarter past nine");
    host_num((int)hours_now(1767600900UL, -18000L), 195, "deep in the night");
    host_num((int)hours_until((const unsigned short (*)[2])hours.open,
                              hours.count, 555L),
             0, "it is open");
    host_num((int)hours_until((const unsigned short (*)[2])hours.open,
                              hours.count, 1080L),
             720, "until the next morning");
    host_num((int)hours_until((const unsigned short (*)[2])hours.open, 3,
                              7200L),
             2880, "over the week's end");
    host_num((int)hours_until((const unsigned short (*)[2])hours.open, 0, 1L),
             -1, "never");
    hours_state(text, sizeof(text), 725L);
    host_same(text, "Closed, opens in 12 h", "in hours");
    hours_state(text, sizeof(text), 2900L);
    host_same(text, "Closed, opens in 2 days", "in days");
    hours_state(text, sizeof(text), 0L);
    host_same(text, "Open now", "open");
}

/* The hours are changed: what the pages show, and what comes of it. */
static void host_business_hours(dv_canvas *c, settings *set, tg_gui_state *s,
                                tg_business *b, int h)
{
    static const char *const night[2] = {"20:00", "2"};
    static const char *const wrong[2] = {"20:00", "9:00"};

    memset(&b->hours, 0, sizeof(b->hours));
    set->page = BUSINESS_MAIN;
    host_num(business_do(set, s, BUSINESS_HOURS), BUSINESS_READ, "the hours");
    (void)business_read(set->page);
    host_num(business_changed(set->page), 0, "nothing changed yet");
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 10) == 0, 1, "off: no days");
    host_num(business_do(set, s, 1), BUSINESS_DONE, "turned on");
    host_num(business_changed(set->page), 1, "that is a change");
    settings_rows(set, s, 0);
    host_same(host_business_row(set, 10)->text, "Monday", "the first day");
    host_same(host_business_row(set, 10)->value, "09:00 - 18:00",
              "the hours of an office");
    host_same(host_business_row(set, 16)->value, "closed", "Sunday");
    host_num(business_do(set, s, 14), BUSINESS_PAGE, "Friday");
    host_same(settings_title(set), "Friday", "the page's name");
    host_num(business_do(set, s, 3), BUSINESS_FORM, "one more time");
    host_same(business_form()->text[0], "18:30", "after the last one");
    host_same(business_form()->text[1], "22:30", "for four hours");
    host_num(business_typed(set, s, wrong) != 0, 1, "too long a night");
    host_num(business_typed(set, s, night) == 0, 1, "a night");
    host_clip(c, 0, 0, 960, h);
    c->fill(c, 0, 0, 960, h, DV_C_MUTED);
    host_business_page(c, set, s, 1, h);
    host_num(host_business_row(set, 21) != 0, 1, "two times now");
    host_num(business_do(set, s, 60), BUSINESS_DONE, "the first is taken out");
    settings_rows(set, s, 0);
    host_same(host_business_row(set, 20)->text, "20:00 - 02:00", "one left");
    host_num(business_do(set, s, 4), BUSINESS_DONE, "all day");
    set->page = business_back(set->page);
    host_num(set->page, BUSINESS_HOURS, "back to the week");
    host_business_page(c, set, s, 0, h);
    host_same(host_business_row(set, 14)->value, "open 24 hours", "Friday");
    business_cancel();
    host_num(business_changed(set->page), 0, "as it was");
}

/* Where the shop is. */
static void host_business_place(dv_canvas *c, settings *set, tg_gui_state *s,
                                tg_business *b, int h)
{
    static const char *const typed[2] = {"Via Roma 1, Milano", ""};
    static tg_gui_page page;
    static column own;
    char map[PERSON_MAP];

    memset(&b->place, 0, sizeof(b->place));
    set->page = BUSINESS_MAIN;
    host_num(business_do(set, s, BUSINESS_PLACE), BUSINESS_PAGE, "the place");
    host_num(business_changed(set->page), 0, "nothing changed yet");
    host_num(business_do(set, s, 6), BUSINESS_FIND, "on the map");
    business_placed(45464200L, 9190000L, "Duomo, Milano");
    settings_rows(set, s, 0);
    host_same(host_business_row(set, 5)->text, "Duomo, Milano",
              "the address of what was found");
    host_num(business_do(set, s, 5), BUSINESS_FORM, "the address");
    host_num(business_typed(set, s, typed) == 0, 1, "another one");
    host_num(business_changed(set->page), 1, "that is a change");
    host_business_page(c, set, s, 2, h);
    host_same(host_business_row(set, 5)->text, typed[0], "it is there");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-business-hours.png");
    (void)business_do(set, s, 2);
    host_num(business_changed(set->page), 0, "taken away again");
    strcpy(page.place, "Via Roma 1");
    person_map(map, &page);
    host_same(map, "https://maps.google.com/maps?q=Via%20Roma%201&z=16",
              "a map by the address");
    strcpy(b->place.address, "Via Roma 1");
    b->place.there = 1;
    b->hours.there = b->hours.count = 1;
    b->hours.open[0][1] = 10080;
    memset(&own, 0, sizeof(own));
    own.peer = TG_GUI_SAVED_PEER_INDEX;
    column_own(&own);
    strcpy(s->title, "Saved Messages");
    column_rows(&own, s);
    host_num(own.info.count, 4, "both on the page of oneself");
    host_same(own.info.row[2].text, "Closed now\nMon - Sun: open 24 hours",
              "as told, with no zone known");
    host_num(own.info.row[3].id, COLUMN_DO_PLACE, "a click opens the map");
    memset(&b->hours, 0, sizeof(b->hours));
    page.point = 1;
    page.lat = 45464200L;
    page.lon = 9190000L;
    person_map(map, &page);
    host_same(map, "https://maps.google.com/maps?q=45.46420,9.19000&z=16",
              "a map by the point");
}

/* The quick replies: their pages, and the list a "/" gives. */
static void host_replies(dv_canvas *c, settings *set, tg_gui_state *s, int h)
{
    static const char *const names[4] = {"hello", "Prices", "prepay",
                                         "perch\xc3\xa9"};
    static const char *const texts[4] = {
        "Good morning! How can I help you?", "The list of the prices",
        "Half of it now, the rest when it is done", "Perch\xc3\xa9 no?"};
    static const char *const bad[2] = {"two words", "Something"};
    static const char *const used[2] = {"/hello", "Something"};
    static const char *const empty[2] = {"other", ""};
    static dv_people list;
    tg_business_reply *r;
    tg_business_note *n;
    int which[TG_GUI_MENTION_MAX];
    int k;

    tg_gui_session_quick_sample(4, 2);
    for (k = 0; k < 4; ++k) {
        r = (tg_business_reply *)tg_gui_session_quick(k);
        r->id = (unsigned long)k + 1UL;
        r->count = k == 1 ? 2UL : 1UL;
        strcpy(r->name, names[k]);
        strcpy(r->text, texts[k]);
    }
    for (k = 0; k < 2; ++k) {
        n = (tg_business_note *)tg_gui_session_quick_note(k);
        n->id = (unsigned long)k + 1UL;
        strcpy(n->text, k == 0 ? texts[1] : "One euro each.\nTwo for ten.");
    }
    host_clip(c, 0, 0, 960, h);
    c->fill(c, 0, 0, 960, h, DV_C_MUTED);
    set->page = BUSINESS_MAIN;
    settings_rows(set, s, 0);
    host_same(host_business_row(set, BUSINESS_REPLIES)->value, "4",
              "how many there are");
    host_num(business_do(set, s, BUSINESS_REPLIES), BUSINESS_READ,
             "the quick replies");
    host_business_page(c, set, s, 0, h);
    host_same(host_business_row(set, 101)->text, "/Prices", "one of them");
    host_same(host_business_row(set, 101)->sub, "(2) The list of the prices",
              "how it starts");
    host_num(business_do(set, s, 1), BUSINESS_FORM, "a new one");
    host_num(business_form()->count, 2, "a name and a message");
    host_same(business_typed(set, s, bad), TG_STR(MSG_M_BIZ_SHORTCUT_NOTE),
              "a name with a space");
    host_same(business_typed(set, s, used), TG_STR(MSG_M_BIZ_SHORTCUT_USED),
              "a name there is");
    host_same(business_typed(set, s, empty), TG_STR(MSG_M_BIZ_NOTE_EMPTY),
              "nothing to say");
    host_num(business_do(set, s, 101), BUSINESS_READ, "its page");
    host_business_page(c, set, s, 1, h);
    host_same(settings_title(set), "/Prices", "the page's name");
    host_num(host_business_row(set, 3) != 0 && host_business_row(set, 4) != 0,
             1, "it goes up and down");
    host_num(business_do(set, s, 5), BUSINESS_ASK, "to be deleted");
    host_num(business_do(set, s, 2), BUSINESS_FORM, "another name");
    host_same(business_form()->text[0], "Prices", "the one it has");
    host_num(business_back(set->page), BUSINESS_REPLIES, "back to them");
    host_num(replies_open(set, TG_BUSINESS_AWAY, BUSINESS_MAIN),
             BUSINESS_READ, "the one of who is away");
    settings_rows(set, s, 0);
    host_same(settings_title(set), TG_STR(MSG_M_BIZ_AWAY), "its title");
    host_num(host_business_row(set, 2) == 0 &&
                 host_business_row(set, 5) == 0,
             1, "it keeps its name");
    host_num(replies_list(&list, "pr", which), 2, "two that start with pr");
    host_same(list.row[0].name, "/Prices", "the first");
    host_num(which[1], 2, "and where the second is");
    host_num(replies_list(&list, "", which), 4, "all of them");
    host_num(replies_list(&list, "x", which), 0, "none");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-replies.png");
    tg_gui_session_quick_sample(0, 0);
}

/* The greeting and who is away. */
static void host_autos(dv_canvas *c, settings *set, tg_gui_state *s,
                       tg_business *b, int h)
{
    const char *title;
    tg_business_reply *r;

    memset(&b->hello, 0, sizeof(b->hello));
    memset(&b->away, 0, sizeof(b->away));
    host_clip(c, 0, 0, 960, h);
    c->fill(c, 0, 0, 960, h, DV_C_MUTED);
    set->page = BUSINESS_MAIN;
    host_num(business_do(set, s, BUSINESS_HELLO), BUSINESS_READ,
             "the greeting");
    (void)business_read(set->page);
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 2) == 0, 1, "off: no message to write");
    host_num(business_changed(set->page), 0, "nothing changed yet");
    (void)business_do(set, s, 1);
    host_num(business_changed(set->page), 1, "turned on");
    host_num(business_save(set, s), BUSINESS_DONE, "it cannot be saved");
    host_same(s->status, TG_STR(MSG_M_BIZ_NO_NOTE), "with no message");
    tg_gui_session_quick_sample(1, 0);
    r = (tg_business_reply *)tg_gui_session_quick(0);
    r->id = 3UL;
    r->count = 1UL;
    strcpy(r->name, TG_BUSINESS_HELLO);
    strcpy(r->text, "Good morning! How can I help you?");
    host_business_page(c, set, s, 0, h);
    host_same(host_business_row(set, 2)->text, r->text, "the message");
    host_num(host_business_row(set, 21)->icon, DV_ICON_CHECK, "seven days");
    (void)business_do(set, s, 22);
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 22)->icon, DV_ICON_CHECK, "or fourteen");
    (void)business_do(set, s, 8);
    host_num(business_save(set, s), BUSINESS_DONE, "only those chosen");
    host_same(s->status, TG_STR(MSG_M_BIZ_NO_WHO), "and none is");
    (void)business_do(set, s, 42);
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 42)->on, 1, "the new chats");
    (void)business_do(set, s, 7);
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 42)->on, 0, "all but none again");
    host_num(business_do(set, s, 2), BUSINESS_READ, "to the message");
    host_num(set->page == BUSINESS_REPLY &&
                 business_back(set->page) == BUSINESS_HELLO,
             1, "and back");
    host_num(business_changed(set->page), 1, "with what was changed");
    business_cancel();

    b->away.there = 1;
    b->away.shortcut = 4UL;
    b->away.offline = 1;
    b->away.when = TG_BUSINESS_FROM_TO;
    b->away.from = 1767600900UL;
    b->away.to = b->away.from + 86400UL;
    b->away.who.kinds = TG_BUSINESS_OLD | TG_BUSINESS_CONTACTS;
    b->away.who.count = 1;
    b->away.who.user[0][1] = 77UL;
    set->page = BUSINESS_MAIN;
    (void)business_do(set, s, BUSINESS_AWAY);
    (void)business_read(set->page);
    host_num(business_changed(set->page), 0, "as Telegram has it");
    strcpy(r->name, TG_BUSINESS_AWAY);
    strcpy(r->text, "We are on holiday until Tuesday.");
    host_business_page(c, set, s, 1, h);
    host_same(host_business_row(set, 6)->value, "1", "one chat chosen");
    host_num(business_do(set, s, 5), BUSINESS_DATE, "the end");
    host_num(business_date(&title) ==
                 tg_gui_session_display_time(b->away.to),
             1, "as it is");
    business_dated(tg_gui_session_display_time(b->away.from - 600UL));
    host_num(business_save(set, s), BUSINESS_DONE, "before the start");
    host_same(s->status, TG_STR(MSG_M_BIZ_BAD_SPAN), "that is wrong");
    host_num(business_do(set, s, 6), BUSINESS_PAGE, "the chats");
    host_business_page(c, set, s, 2, h);
    host_same(settings_title(set), TG_STR(MSG_M_FOLDER_IN), "their page");
    host_num(host_business_row(set, 1000)->on, 1, "one not in the list");
    (void)business_do(set, s, 1000);
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 1000) == 0, 1, "it is out");
    host_num(business_back(set->page), BUSINESS_AWAY, "back");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-autos.png");
    business_cancel();
    memset(&b->away, 0, sizeof(b->away));
    tg_gui_session_quick_sample(0, 0);
}

/* The links to a chat, and the intro. */
static void host_chat_links(dv_canvas *c, settings *set, tg_gui_state *s,
                            tg_business *b, int h)
{
    static tg_business_link link;
    const char *typed[BUSINESS_FIELDS];

    host_clip(c, 0, 0, 960, h);
    c->fill(c, 0, 0, 960, h, DV_C_MUTED);
    set->page = BUSINESS_MAIN;
    host_num(business_do(set, s, BUSINESS_LINKS), BUSINESS_READ, "the links");
    memset(&link, 0, sizeof(link));
    strcpy(link.link, "https://t.me/m/AbCd1234");
    strcpy(link.text, "Hello! I would like to book a table.");
    strcpy(link.name, "Visiting card");
    link.views = 12UL;
    tg_gui_session_chat_link_sample(&link);
    host_business_page(c, set, s, 0, h);
    host_same(host_business_row(set, 100)->text, "Visiting card", "its name");
    host_num(business_do(set, s, 1), BUSINESS_FORM, "a new one");
    host_num(business_form()->count, 2, "a text and a name");
    host_same(business_form()->text[0], "", "both empty");
    host_num(business_do(set, s, 100), BUSINESS_PAGE, "one of them");
    host_business_page(c, set, s, 1, h);
    host_num(business_do(set, s, 2), BUSINESS_COPY, "copied");
    host_same(business_copied(), link.link, "whole");
    host_num(business_do(set, s, 4), BUSINESS_FORM, "its text");
    host_same(business_form()->text[0], link.text, "as it is");
    typed[0] = typed[1] = link.text;
    host_num(business_typed(set, s, typed) == 0, 1, "left so: not sent");
    host_num(business_do(set, s, 5), BUSINESS_ASK, "deleting asks");
    host_num(business_back(set->page), BUSINESS_LINKS, "back to all");
    strcpy(link.text, "one\ntwo");
    tg_gui_session_chat_link_sample(&link);
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 4) == 0, 1, "lines are not for a field");
    tg_gui_session_chat_link_sample(0);
    settings_rows(set, s, 0);
    host_num(host_business_row(set, 5) == 0, 1, "it has gone");

    memset(&b->intro, 0, sizeof(b->intro));
    set->page = BUSINESS_MAIN;
    host_num(business_do(set, s, BUSINESS_INTRO), BUSINESS_PAGE, "the intro");
    host_num(business_changed(set->page), 0, "as it is");
    host_num(business_do(set, s, 3), BUSINESS_FORM, "its two texts");
    typed[0] = "Flowers and more";
    typed[1] = "Write to me what you need, I answer within the hour.";
    host_num(business_typed(set, s, typed) == 0, 1, "written");
    host_num(business_changed(set->page), 1, "changed");
    host_business_page(c, set, s, 2, h);
    host_same(host_business_row(set, 3)->value, typed[0], "the title");
    (void)business_do(set, s, 7);
    host_num(business_changed(set->page), 0, "none again");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-links.png");
}

/* Telegram Business, as an account that has it all would see it. */
static void host_business(dv_canvas *c, int h)
{
    static settings set;
    static tg_gui_state s;
    tg_business *b = (tg_business *)tg_gui_session_business();

    settings_rows(&set, &s, 0);
    host_num(host_business_row(&set, BUSINESS_MAIN) != 0, 1,
             "the row of Telegram Business");
    host_num(settings_do(&set, &s, BUSINESS_MAIN), SETTINGS_READ, "its page");
    host_num(set.page == BUSINESS_MAIN && business_back(set.page) == 0, 1,
             "and back");
    host_clip(c, 0, 0, 960, h);
    c->fill(c, 0, 0, 960, h, DV_C_MUTED);
    host_business_page(c, &set, &s, 0, h);
    b->hours.there = b->hours.open_now = 1;
    b->place.there = b->hello.there = b->intro.there = 1;
    strcpy(b->place.address, "Via Roma 1, 20121 Milano, Italia");
    strcpy(b->intro.title, "Bottega Rossi");
    host_business_page(c, &set, &s, 1, h);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-business.png");
    host_hours();
    host_business_hours(c, &set, &s, b, h);
    host_business_place(c, &set, &s, b, h);
    host_replies(c, &set, &s, h);
    host_autos(c, &set, &s, b, h);
    host_chat_links(c, &set, &s, b, h);
    memset(b, 0, sizeof(*b));
}

/* The account's pages before anything was read, and the boxes they open. */
static void host_account(dv_canvas *c, int h)
{
    static settings set;
    static dv_menu me;
    static tg_gui_state s;
    dv_form f;
    int again = 0;
    int k;

    host_birthday("", 0, 0, 0, 0);
    host_birthday("  ", 0, 0, 0, 0);
    host_birthday("7.3.1985", 1, 7, 3, 1985);
    host_birthday(" 07/03/1985 ", 1, 7, 3, 1985);
    host_birthday("29.02", 1, 29, 2, 0);
    host_birthday("29.02.2024", 1, 29, 2, 2024);
    host_birthday("24.12.2026", 1, 24, 12, 2026);
    host_birthday("29.02.2023", -1, 0, 0, 0);
    host_birthday("25.12.2026", -1, 0, 0, 0);
    host_birthday("31.04", -1, 0, 0, 0);
    host_birthday("0.5", -1, 0, 0, 0);
    host_birthday("5.13", -1, 0, 0, 0);
    host_birthday("5", -1, 0, 0, 0);
    host_birthday("5.3.", -1, 0, 0, 0);
    host_birthday("5.3.85", -1, 0, 0, 0);
    host_birthday("5.3.19855", -1, 0, 0, 0);
    host_birthday("5.3.1985x", -1, 0, 0, 0);
    host_birthday("a.b", -1, 0, 0, 0);

    strcpy(me.name, "Anna Rossi");
    strcpy(me.initials, "AR");
    set.page = ACCOUNT_PRIVACY;
    settings_rows(&set, &s, &me);
    for (k = 0; k < set.info.count; ++k) {
        again += set.info.row[k].id == ACCOUNT_VANISH ||
                 set.info.row[k].id == ACCOUNT_OFTEN ||
                 terms_is(set.info.row[k].id);
    }
    host_num(again, 0, "rows that may be pressed before they are read");
    host_num(settings_do(&set, &s, TERMS_WRITE), SETTINGS_CHOOSE,
             "who may write");
    host_num(set.choices == 2 && set.now == 0, 1, "everybody or fewer");
    for (k = 0; k < 5; ++k) { /* the password forgotten */
        static const char *const is[5] = {0, "Forgot password?",
                                          "Forgot password?",
                                          "Password reset", "Password reset"};
        static const char *const left[5] = {"", "", "", "in 3 days",
                                            "ready"};
        static const char *const first[5] = {"", "Reset", "Email", "Cancel",
                                             "Reset"};
        int at = -1;
        int i;

        secret_known(k > 0, k == 2, k == 3 ? 172801L : k == 4 ? 0L : -1L,
                     k == 1 ? "a***@b***.org" : "");
        settings_rows(&set, &s, &me);
        again = 0;
        for (i = 0; i < set.info.count; ++i) {
            at = set.info.row[i].id == SECRET_FORGOT ? i : at;
            again += set.info.row[i].id == SECRET_MAIL &&
                     strcmp(set.info.row[i].value, "a***@b***.org") == 0;
        }
        host_num(again, k == 1, "the login email is there or not");
        host_num(at >= 0, k > 0, "a password to forget");
        if (at >= 0) {
            host_num(strcmp(set.info.row[at].text, is[k]), 0, is[k]);
            host_num(strcmp(set.info.row[at].value, left[k]), 0, left[k]);
            host_num(settings_do(&set, &s, SECRET_FORGOT), SETTINGS_ASK,
                     "it asks first");
            host_num(strncmp(set.answers, first[k], strlen(first[k])), 0,
                     first[k]);
        }
    }
    host_num(settings_do(&set, &s, SECRET_MAIL), SETTINGS_MAIL,
             "the login email's box");
    host_num(secret_mailed() == 0, 1, "no code was sent");
    secret_known(0, 0, -1L, "");
    host_num(settings_do(&set, &s, ACCOUNT_PAYMENT), SETTINGS_PAYMENT,
             "the payment info's box");
    host_num(settings_do(&set, &s, ACCOUNT_FACELESS), SETTINGS_ASK,
             "the photo goes after a question");
    host_num(settings_do(&set, &s, ACCOUNT_NAMED), SETTINGS_DEVICE,
             "the device's box");
    host_num(settings_do(&set, &s, ACCOUNT_VANISH), SETTINGS_CHOOSE,
             "auto-delete has a menu");
    host_num(set.choices == 5 && set.now == 4, 1, "its choices");
    settings_choose(&set, &s, 4);
    host_num(account_days_wanted() == 1 && account_days_wanted() == 0, 1,
             "another time is asked, once");
    host_num(terms_days_typed(" 45 ") == 45UL * 86400UL &&
                 terms_days_typed("365") == 365UL * 86400UL &&
                 terms_days_typed("366") == 0UL &&
                 terms_days_typed("0") == 0UL &&
                 terms_days_typed("") == 0UL &&
                 terms_days_typed("4d") == 0UL &&
                 terms_days_typed("4294967297") == 0UL,
             1, "the days typed");
    host_clip(c, 0, 0, 1100, h);
    c->fill(c, 0, 0, 1100, h, DV_C_MUTED);
    (void)dv_info_layout(c, &set.info, 319);
    dv_info_top_paint(c, settings_title(&set), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set.info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);

    memset(&f, 0, sizeof(f));
    f.title = "My profile";
    f.pick = TG_STR(MSG_W_PF_CHANNEL);
    f.picked = "Amiga News, every day";
    f.cancel = TG_STR(MSG_W_CANCEL);
    f.go = TG_STR(MSG_W_SAVE);
    k = dv_form_top_h(c, &f, DV_SEND_W);
    dv_form_top_paint(c, &f, 340, 20, DV_SEND_W, k);
    dv_form_foot_paint(c, &f, 340, 20 + k, DV_SEND_W, 0);
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60, 20), DV_FORM_PICK,
             "the row with a menu");
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 5, 20), 0, "beside it");
    f.title = TG_STR(MSG_X_PAYMENT);
    f.note = TG_STR(MSG_X_PAYMENT_NOTE);
    f.check[0] = TG_STR(MSG_X_PAYMENT_CARDS);
    f.check[1] = TG_STR(MSG_X_PAYMENT_PLACES);
    f.on[0] = f.on[1] = 1;
    f.checks = 2;
    f.go = TG_STR(MSG_X_CLEAR);
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60, 8 + 45),
             DV_FORM_CHECK, "the switch under a menu's row");
    f.pick = 0;
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60, 8 + 45),
             DV_FORM_CHECK + 1, "the second switch with no such row");
    k = dv_form_top_h(c, &f, DV_SEND_W);
    dv_form_top_paint(c, &f, 340, 260, DV_SEND_W, k);
    dv_form_foot_paint(c, &f, 340, 260 + k, DV_SEND_W, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-account.png");
    host_terms(c, &set, &s, h);
}

static void host_finder(dv_canvas *c, int h)
{
    static const char json[] =
        "[{\"place_id\":81,\"licence\":\"Data \\u00a9 [x] {y}\",\"lat\":"
        "\"41.8909421\",\"lon\":\"12.4919030\",\"place_rank\":26,"
        "\"importance\":0.58,\"name\":\"Colosseo\",\"display_name\":"
        "\"Colosseo, Celio, Municipio Roma I, Roma, Lazio, 00184, "
        "Italia\",\"boundingbox\":[\"41.88\",\"41.89\"]},"
        "{\"lat\":\"-33.85\",\"lon\":\"151.2\",\"name\":\"\","
        "\"display_name\":\"Caff\\u00e8 \\\"Uno\\\" \\ud83c\\udf0d, "
        "Sydney\"},{\"lat\":\"95\",\"lon\":\"1\",\"name\":\"no\"},"
        "{\"address\":{\"lat\":\"1\"},\"lat\":\"45.4\",\"lon\":\"9.1\","
        "\"name\":\"Perch\303\251\",\"display_name\":\"Milano\"}]";
    static char head[] = "HTTP/1.0 200 OK\r\nA: b\r\n\r\nbody";
    static char gone[] = "HTTP/1.1 429 No\r\n\r\nbody";
    static place p[PLACES_MAX];
    static char said[PLACES_MAX][2][200];
    char path[700];
    dv_form f;
    int k;
    int n;

    host_num((int)web_body(head, (unsigned long)strlen(head)) == 4 &&
                 strcmp(head, "body") == 0,
             1, "the page under its header");
    host_num((int)web_body(gone, (unsigned long)strlen(gone)),
             (int)WEB_REFUSED, "a page that is refused");
    host_num(places_path(path, sizeof(path), "Caff\303\250 & co", "italiano") &&
                 strstr(path, "language=it&q=Caff%C3%A8%20%26%20co") != 0,
             1, "the words of a search");
    host_num(places_path(path, 60UL, "Caff\303\250 & co", "italiano"), 0,
             "too many words");
    for (k = 0; k < (int)sizeof(json) - 1; ++k) {
        host_num(places_read(json, (unsigned long)k, p, PLACES_MAX), -1,
                 "an answer that was cut");
    }
    host_num(places_read("[]", 2UL, p, PLACES_MAX), 0, "nothing found");
    host_num(places_read("{\"error\":1}", 11UL, p, PLACES_MAX), -1,
             "an error");
    host_num(places_read(json, sizeof(json) - 1UL, p, 1), 1, "one of them");
    n = places_read(json, sizeof(json) - 1UL, p, PLACES_MAX);
    host_num(n, 3, "the places found");
    host_num(p[0].lat == 41890942L && p[1].lon == 151200000L &&
                 p[2].lat == 45400000L,
             1, "where they are");
    host_num(strcmp(p[0].where, "Celio, Municipio Roma I, Roma, Lazio, "
                                "00184, Italia") == 0 &&
                 strcmp(p[1].name, "Caff\303\250 \"Uno\" "
                                   "\360\237\214\215") == 0 &&
                 strcmp(p[1].where, "Sydney") == 0 &&
                 strcmp(p[2].name, "Perch\303\251") == 0,
             1, "their names");
    memset(&f, 0, sizeof(f));
    f.title = TG_STR(MSG_W_SEND_A_LOCATION);
    f.note = TG_STR(MSG_W_PLACE_NOTE);
    f.cancel = TG_STR(MSG_W_CANCEL);
    f.go = TG_STR(MSG_W_LOG_FIND);
    f.credit = PLACES_CREDIT;
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60, 20), 0, "no rows yet");
    for (k = 0; k < n; ++k) {
        tg_gui_driver_text_from_utf8(said[k][0], sizeof(said[k][0]),
                                     p[k].name);
        tg_gui_driver_text_from_utf8(said[k][1], sizeof(said[k][1]),
                                     p[k].where);
        f.row[k] = said[k][0];
        f.under[k] = said[k][1];
    }
    f.rows = n;
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60, 8 + 50), DV_FORM_ROW + 1,
             "the second place");
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60, 8 + 3 * 48 + 9),
             DV_FORM_CREDIT, "who found them");
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, DV_SEND_W - 40,
                             dv_form_foot_h(&f) - 28),
             DV_SEND_GO, "the button under them");
    host_clip(c, 0, 0, 420, h);
    c->fill(c, 0, 0, 420, h, DV_C_MUTED);
    k = dv_form_top_h(c, &f, DV_SEND_W);
    dv_form_top_paint(c, &f, 20, 20, DV_SEND_W, k);
    dv_form_foot_paint(c, &f, 20, 20 + k, DV_SEND_W, DV_FORM_ROW + 1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-places.png");
}

/* A picture whose pixels say where they are. */
static unsigned char *host_crop_picture(int w, int h)
{
    unsigned char *rgb = (unsigned char *)malloc((size_t)w * (size_t)h * 3U);
    int x;
    int y;

    for (y = 0; rgb != 0 && y < h; ++y) {
        for (x = 0; x < w; ++x) {
            unsigned char *p =
                rgb + ((size_t)y * (size_t)w + (size_t)x) * 3U;

            p[0] = (unsigned char)(x * 255 / w);
            p[1] = (unsigned char)(y * 255 / h);
            p[2] = (unsigned char)((x / 40 + y / 40) % 2 != 0 ? 90 : 170);
        }
    }
    return rgb;
}

static void host_crop_is(const dv_crop *v, int x, int y, int side,
                         const char *what)
{
    host_num(v->x, x, what);
    host_num(v->y, y, what);
    host_num(v->side, side, what);
}

static void host_crop(dv_canvas *c, int h)
{
    static const short odd[][2] = {{4096, 9}, {9, 4096}, {1, 1}, {100, 60}};
    dv_crop v;
    unsigned char *cut;
    int side = 0;
    int bad = 0;
    int k;

    if (dv_crop_begin(&v, host_crop_picture(1040, 780), 1040, 780) != 0) {
        host_num(1, 0, "no memory for a picture to cut");
        return;
    }
    v.cancel = TG_STR(MSG_W_CANCEL);
    v.go = TG_STR(MSG_X_DONE);
    /* 416 x 312 shown: 2.5 of its pixels to one */
    host_num(v.at.w * 1000 + v.at.h, 416312, "the picture as it is shown");
    host_crop_is(&v, 130, 0, 780, "the largest square, in the middle");
    host_num(dv_crop_at(c, &v, 220, 168), DV_CROP_MOVE, "inside the square");
    host_num(dv_crop_at(c, &v, 30, 168), 0, "outside it");
    host_num(dv_crop_at(c, &v, 65, 13), DV_CROP_CORNER, "the first corner");
    host_num(dv_crop_at(c, &v, 375, 322), DV_CROP_CORNER + 3,
             "the last corner");
    host_num(dv_crop_at(c, &v, 400, v.at.y + v.at.h + 28), DV_SEND_GO,
             "the button that is done");
    dv_crop_hold(&v, DV_CROP_MOVE, 220, 168);
    host_num(dv_crop_drag(&v, 220, 100), 0, "nowhere to go up");
    host_num(dv_crop_drag(&v, 240, 168), 1, "moved");
    host_crop_is(&v, 180, 0, 780, "the square moved by 20");
    (void)dv_crop_drag(&v, 4000, 168);
    host_crop_is(&v, 260, 0, 780, "as far as the picture goes");
    dv_crop_hold(&v, DV_CROP_CORNER, 116, 12);
    (void)dv_crop_drag(&v, 156, 20);
    host_crop_is(&v, 280, 20, 760, "a corner: the nearer edge counts");
    (void)dv_crop_drag(&v, 3000, 3000);
    host_crop_is(&v, 880, 620, 160, "no smaller than Telegram takes");
    (void)dv_crop_drag(&v, -3000, -3000);
    host_crop_is(&v, 260, 0, 780, "nor larger than the picture");
    dv_crop_hold(&v, DV_CROP_CORNER + 1, 428, 12);
    (void)dv_crop_drag(&v, 268, 172);
    host_crop_is(&v, 260, 400, 380, "the corner across stays");
    host_clip(c, 0, 0, 1100, h);
    c->fill(c, 0, 0, 1100, h, DV_C_MUTED);
    dv_crop_paint(c, &v, 20, 20, DV_SEND_GO, 0);
    host_num(v.lit[0] < v.shown[0] + 1 && v.lit[2] < v.shown[2], 1,
             "darker outside the square");
    host_num(v.lit[((size_t)(232 * 416 + 180)) * 3U + 2U],
             v.shown[((size_t)(232 * 416 + 180)) * 3U + 2U],
             "as it is in the middle of it");
    cut = dv_crop_cut(&v, 640, &side);
    host_num(side, 380, "the square cut out");
    host_num(cut != 0 && cut[0] == 260 * 255 / 1040 &&
                 cut[1] == 400 * 255 / 780 &&
                 cut[380 * 380 * 3 - 3] == 639 * 255 / 1040 &&
                 cut[380 * 380 * 3 - 2] == 779 * 255 / 780,
             1, "its first and last pixels");
    free(cut);
    dv_crop_end(&v);

    if (dv_crop_begin(&v, host_crop_picture(700, 900), 700, 900) == 0) {
        v.cancel = TG_STR(MSG_W_CANCEL);
        v.go = TG_STR(MSG_X_DONE);
        dv_crop_paint(c, &v, 480, 20, 0, 0);
        cut = dv_crop_cut(&v, 640, &side);
        host_num(cut != 0 && side == 640, 1, "a larger square made smaller");
        free(cut);
        dv_crop_end(&v);
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-crop.png");
    /* hardly pictures: every corner pulled everywhere stays inside */
    for (k = 0; k < 4; ++k) {
        int w = odd[k][0];
        int high = odd[k][1];
        int what;

        if (dv_crop_begin(&v, host_crop_picture(w, high), w, high) != 0) {
            ++bad;
            continue;
        }
        v.cancel = v.go = "";
        for (what = DV_CROP_MOVE; what < DV_CROP_CORNER + 4; ++what) {
            int step;

            for (step = -600; step <= 600; step += 97) {
                dv_crop_hold(&v, what, 200, 100);
                (void)dv_crop_drag(&v, 200 + step, 100 - step / 2);
                bad += v.x < 0 || v.y < 0 || v.side < v.least ||
                       v.x + v.side > w || v.y + v.side > high;
                dv_crop_paint(c, &v, 0, 0, 0, 1);
            }
        }
        cut = dv_crop_cut(&v, 640, &side);
        bad += cut == 0 || side < 1;
        free(cut);
        dv_crop_end(&v);
    }
    host_num(bad, 0, "squares out of pictures long and thin");
}

static dv_info_row *host_find(dv_info *info, int id)
{
    int k;

    for (k = 0; k < info->count; ++k) {
        if (info->row[k].id == id) {
            return &info->row[k];
        }
    }
    return 0;
}

/* The first page again, as the settings are now. */
static const dv_info_row *host_managed(settings *set, int id)
{
    set->info.count = 0;
    manage_rows(set, set->page);
    return host_find(&set->info, id);
}

/* Who sees which switches of a group. */
static void host_manage_switches(dv_canvas *c, int h)
{
    static settings set;
    static tg_gui_state s;
    tg_mtproto_chat_settings *now =
        (tg_mtproto_chat_settings *)tg_gui_session_chat_settings_now();
    tg_mtproto_chat_settings was = *now;
    const dv_info_row *row;

    memset(now, 0, sizeof(*now));
    manage_begin(&set, 0UL);
    manage_known(0);
    now->channel = now->full_known = now->chat_known = now->creator = 1;
    now->hidden_history = now->closed = 1;
    now->members = 99UL;
    row = host_managed(&set, MANAGE_HISTORY);
    host_num(row != 0 && strcmp(row->value, "Hidden") == 0, 1,
             "what who comes in finds");
    row = host_managed(&set, MANAGE_CLOSED);
    host_num(row != 0 && row->on == 1, 1, "nothing is saved");
    host_num(host_managed(&set, MANAGE_APPROVE) != 0 &&
                 host_managed(&set, MANAGE_JOIN_SEND) == 0,
             1, "a group that is nobody's discussion");
    (void)dv_info_layout(c, &set.info, 319);
    host_clip(c, 0, 0, 319, h);
    dv_info_top_paint(c, manage_title(set.page), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set.info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-manage-group.png");
    now->has_linked = 1;
    host_num(host_managed(&set, MANAGE_APPROVE) == 0 &&
                 host_managed(&set, MANAGE_JOIN_SEND) != 0 &&
                 host_managed(&set, MANAGE_HISTORY) == 0,
             1, "a channel's discussion");
    set.page = MANAGE_TALK;
    (void)host_managed(&set, MANAGE_NO_TALK);
    host_num(strcmp(set.info.row[0].sub, TG_STR(MSG_X_LINKED_ABOUT)), 0,
             "what a linked channel does");
    host_num(host_managed(&set, MANAGE_NO_TALK) != 0 &&
                 host_managed(&set, MANAGE_NEW_TALK) == 0 &&
                 manage_do(&set, &s, MANAGE_NO_TALK) == MANAGE_ASK &&
                 strcmp(set.ask, TG_STR(MSG_X_UNLINK_ASK)) == 0,
             1, "the channel is let go");
    now->creator = 0;
    host_num(host_managed(&set, MANAGE_NO_TALK) == 0, 1,
             "not by who may not pin");
    now->creator = 1;
    now->has_linked = 0;
    manage_known(2);
    host_num(host_managed(&set, MANAGE_NEW_TALK) != 0 &&
                 manage_do(&set, &s, MANAGE_NEW_TALK) == MANAGE_FORM,
             1, "a new group for a channel");
    manage_known(0);
    now->has_linked = 1;
    set.page = MANAGE_MAIN;
    host_num(manage_do(&set, &s, MANAGE_ANTISPAM) == MANAGE_DONE &&
                 strcmp(s.status, TG_STR(MSG_ST_X_FEW_MEMBERS)) == 0,
             1, "too small for the filter");
    now->lists_members = 1;
    row = host_managed(&set, MANAGE_MEMBERS);
    host_num(row != 0 && strcmp(row->value, "99") == 0, 1,
             "as many members");
    set.page = MANAGE_MEMBERS;
    host_num(host_managed(&set, MANAGE_HIDE) == 0 &&
                 host_managed(&set, MANAGE_SEEK) != 0 &&
                 host_managed(&set, MANAGE_ADDING) != 0,
             1, "too few to hide them");
    now->members = 100UL;
    host_num(host_managed(&set, MANAGE_HIDE) != 0, 1, "enough of them");
    manage_known(2);
    host_num(host_managed(&set, MANAGE_HIDE) == 0 &&
                 strcmp(manage_title(set.page),
                        TG_STR(MSG_X_SUBSCRIBERS)) == 0,
             1, "a channel's");
    manage_known(0);
    set.page = MANAGE_MAIN;
    now->has_linked = now->creator = 0;
    host_num(host_managed(&set, MANAGE_HISTORY) == 0 &&
                 host_managed(&set, MANAGE_CLOSED) == 0,
             1, "an admin without the right");
    now->my_rights = TG_MTPROTO_ADMIN_BAN_USERS;
    host_num(host_managed(&set, MANAGE_HISTORY) != 0 &&
                 host_managed(&set, MANAGE_CLOSED) == 0,
             1, "an admin who may ban");
    set.page = MANAGE_RESTRICTED;
    host_num(host_managed(&set, MANAGE_LIMIT_NEW) != 0 &&
                 manage_do(&set, &s, MANAGE_LIMIT_NEW) == MANAGE_READ &&
                 set.page == MANAGE_PICK &&
                 strcmp(manage_title(set.page), TG_STR(MSG_X_LIMIT_NEW)) ==
                     0 &&
                 manage_back(set.page) == MANAGE_RESTRICTED &&
                 host_managed(&set, MANAGE_SEEK) != 0,
             1, "someone else to restrict");
    host_num(manage_do(&set, &s, MANAGE_PICK) == MANAGE_READ &&
                 manage_back(set.page) == MANAGE_ADMINS,
             1, "or to make an admin of");
    set.page = MANAGE_MAIN;
    manage_known(1);
    now->channel = 0;
    host_num(host_managed(&set, MANAGE_NAME) == 0 &&
                 host_managed(&set, MANAGE_TOPICS) == 0,
             1, "a basic group's admin");
    now->creator = 1;
    row = host_managed(&set, MANAGE_HISTORY);
    host_num(row != 0 && strcmp(row->value, "Hidden") == 0 &&
                 host_managed(&set, MANAGE_NAME) != 0 &&
                 host_managed(&set, MANAGE_TOPICS) != 0 &&
                 host_managed(&set, MANAGE_SLOW) != 0 &&
                 host_managed(&set, MANAGE_ADMINS) == 0,
             1, "and its owner");
    host_num(manage_do(&set, &s, MANAGE_TOPICS) == MANAGE_ASK &&
                 set.id == MANAGE_GROW &&
                 manage_yes(&set, &s, 0) == MANAGE_DONE,
             1, "it is asked first");
    *now = was;
}

/* The rights of an admin. */
static void host_manage_admin(dv_canvas *c, int h)
{
    static settings set;

    manage_begin(&set, 0UL);
    manage_known(0);
    manage_admin_page(&set, 0x7fffffffUL, 0UL, 1, 0, 1);
    host_num(host_managed(&set, MANAGE_SWITCH + 13) != 0 &&
                 host_managed(&set, MANAGE_SWITCH + 14) == 0,
             1, "a forum's rights");
    host_num(host_managed(&set, MANAGE_SWITCH + 13)->on, 0, "not the last");
    host_num(host_managed(&set, MANAGE_SWITCH + 12)->on, 0, "nor hidden");
    host_num(host_managed(&set, MANAGE_SWITCH + 11)->on, 1, "the tags");
    host_num(strcmp(host_managed(&set, MANAGE_SWITCH + 5)->text,
                    TG_STR(MSG_W_A_TOPICS)),
             0, "the topics");
    host_num(manage_back(set.page), 0, "asked in the column");
    host_num(manage_cancel(&set), MANAGE_LEAVE, "and left");
    set.page = MANAGE_ADMIN;
    (void)host_managed(&set, 0);
    (void)dv_info_layout(c, &set.info, 319);
    host_clip(c, 0, 0, 319, h);
    dv_info_top_paint(c, manage_title(set.page), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set.info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-manage-admin.png");
    manage_admin_page(&set, TG_MTPROTO_ADMIN_POST_MESSAGES |
                                TG_MTPROTO_ADMIN_MANAGE_DIRECT,
                      TG_MTPROTO_ADMIN_MANAGE_DIRECT, 0, 1, 0);
    host_num(host_managed(&set, MANAGE_SWITCH)->on == 0 &&
                 host_managed(&set, MANAGE_SWITCH + 1)->on == 1 &&
                 host_managed(&set, MANAGE_SWITCH + 2) == 0,
             1, "only what one has oneself");
}

/* A new invite link, its limits typed. */
static void host_manage_link(dv_canvas *c, int h)
{
    static settings set;
    static tg_gui_state s;
    const char *label;
    const char *text;
    const dv_info_row *row;
    int most;

    manage_begin(&set, 0UL);
    host_num(manage_do(&set, &s, MANAGE_NEW_LINK) == MANAGE_PAGE &&
                 strcmp(manage_go(set.page), TG_STR(MSG_W_CREATE)) == 0,
             1, "a new link");
    host_num(manage_do(&set, &s, MANAGE_LINK_NAME), MANAGE_FORM, "its name");
    (void)manage_form(&label, &text, &most);
    host_num(most == 32 && manage_typed(&set, &s, "For the club") ==
                               MANAGE_PAGE,
             1, "typed");
    row = host_managed(&set, MANAGE_LINK_NAME);
    host_num(row != 0 && strcmp(row->value, "For the club") == 0, 1,
             "and shown");
    host_num(manage_do(&set, &s, MANAGE_MOST) == MANAGE_CHOOSE &&
                 set.choices == 5 && set.now == 0 &&
                 strcmp(set.choice[4], TG_STR(MSG_X_OTHER_NUMBER)) == 0,
             1, "how many may come");
    host_num(manage_choose(&set, &s, 4), MANAGE_FORM, "another number");
    (void)manage_typed(&set, &s, "0");
    host_num(strcmp(s.status, TG_STR(MSG_ST_X_HOW_MANY)), 0, "not none");
    (void)manage_typed(&set, &s, "250");
    row = host_managed(&set, MANAGE_MOST);
    host_num(s.status[0] == '\0' && row != 0 &&
                 strcmp(row->value, "250") == 0,
             1, "250 of them");
    host_num(manage_do(&set, &s, MANAGE_FOR) == MANAGE_CHOOSE &&
                 set.choices == 5 && manage_choose(&set, &s, 4) == MANAGE_FORM,
             1, "a date");
    (void)manage_typed(&set, &s, "tomorrow");
    host_num(strcmp(s.status, TG_STR(MSG_ST_WRITE_THE_TIME_AS)), 0,
             "not written so");
    (void)dv_info_layout(c, &set.info, 319);
    host_clip(c, 0, 0, 319, h);
    dv_info_top_paint(c, manage_title(set.page), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set.info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-manage-link.png");
    (void)manage_do(&set, &s, MANAGE_FIRST);
    host_num(host_managed(&set, MANAGE_MOST) == 0, 1,
             "who is approved is not counted");
    host_num(manage_back(MANAGE_JOINED), MANAGE_INVITES, "who came, back");
    host_num(manage_again(MANAGE_REVOKED) && !manage_again(MANAGE_JOINED), 1,
             "the links are read again");
}

/* The reactions of a channel, as if its settings had been read. */
static void host_manage(dv_canvas *c, int h)
{
    static settings set;
    static tg_gui_state s;
    tg_mtproto_chat_settings *now =
        (tg_mtproto_chat_settings *)tg_gui_session_chat_settings_now();
    tg_mtproto_chat_settings was = *now;
    const dv_info_row *row;

    now->broadcast = 1;
    now->reactions.mode = TG_REACTIONS_ALLOW_ALL;
    now->reactions.most = 3;
    now->reactions.paid = 1;
    manage_begin(&set, 0UL);
    host_num(manage_do(&set, &s, MANAGE_REACTIONS), MANAGE_PAGE,
             "a channel's reactions");
    manage_rows(&set, set.page);
    row = host_find(&set.info, MANAGE_REACTS);
    host_num(row != 0 && strcmp(row->value, "3") == 0, 1,
             "how many on a post");
    row = host_find(&set.info, MANAGE_PAID);
    host_num(row != 0 && row->on == 0, 1, "none paid");
    host_num(manage_do(&set, &s, MANAGE_REACTS), MANAGE_CHOOSE,
             "how many to choose from");
    host_num(set.choices == 11 && set.now == 2 &&
                 strcmp(set.choice[10], "11") == 0,
             1, "from 1 to 11");
    host_num(manage_choose(&set, &s, 6), MANAGE_DONE, "seven");
    host_num(manage_do(&set, &s, MANAGE_PAID), MANAGE_DONE, "paid ones");
    set.info.count = 0;
    manage_rows(&set, set.page);
    row = host_find(&set.info, MANAGE_REACTS);
    host_num(row != 0 && strcmp(row->value, "7") == 0, 1, "seven on a post");
    row = host_find(&set.info, MANAGE_PAID);
    host_num(row != 0 && row->on == 1, 1, "and paid ones");
    (void)dv_info_layout(c, &set.info, 319);
    host_clip(c, 0, 0, 319, h);
    dv_info_top_paint(c, manage_title(set.page), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set.info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-manage.png");
    (void)manage_do(&set, &s, MANAGE_ALLOW + TG_REACTIONS_ALLOW_NONE);
    set.info.count = 0;
    manage_rows(&set, set.page);
    host_num(host_find(&set.info, MANAGE_REACTS) == 0, 1,
             "no reactions, no number of them");
    now->broadcast = 0; /* a group has neither */
    (void)manage_do(&set, &s, MANAGE_ALLOW + TG_REACTIONS_ALLOW_ALL);
    set.info.count = 0;
    manage_rows(&set, set.page);
    host_num(host_find(&set.info, MANAGE_PAID) == 0, 1,
             "a group's reactions");
    host_num(manage_give_words(&set, "PASSWORD_TOO_FRESH_86400") &&
                 strcmp(set.ask, TG_STR(MSG_X_GIVE_WHEN)) == 0 &&
                 manage_give_words(&set, "PASSWORD_MISSING") &&
                 manage_give_words(&set, "SESSION_TOO_FRESH_60"),
             1, "why a group cannot be given away yet");
    host_num(manage_give_words(&set, "USER_PRIVACY_RESTRICTED"), 0,
             "another reason");
    host_num(manage_do(&set, &s, MANAGE_GIVE), MANAGE_ASK,
             "asked before the password");
    host_num(manage_yes(&set, &s, 0), MANAGE_DONE, "and it was no");
    *now = was;
}

static dv_info_row *host_row(dv_info *info, int kind, int icon,
                                  const char *text, const char *value)
{
    dv_info_row *row = &info->row[info->count++];

    memset(row, 0, sizeof(*row));
    row->kind = kind;
    row->icon = icon;
    row->id = kind == DV_INFO_COVER || kind == DV_INFO_GAP ||
                      kind == DV_INFO_TITLE || kind == DV_INFO_FIELD
                  ? 0
                  : info->count;
    row->text = text;
    row->sub = "";
    strcpy(row->value, value);
    return row;
}

/* What the rows of the files and the links say, and two of them. */
static void host_plain(const char *from, const char *want)
{
    char line[96];

    strcpy(line, from);
    dv_plain_label(line);
    if (strcmp(line, want) != 0) {
        printf("preview: \"%s\" said as \"%s\"\n", from, line);
        host_failed = 1;
    }
}

static void host_grouped(const char *from, const char *want)
{
    char line[24];

    strcpy(line, from);
    column_grouped(line, sizeof(line));
    if (strcmp(line, want) != 0) {
        printf("preview: \"%s\" written as \"%s\"\n", from, line);
        host_failed = 1;
    }
}

/* An MP3 of `n` frames of silence after a tag and some bytes that are
   nothing, looked at as it arrives, `step` bytes at a time. */
static unsigned long host_mp3(unsigned long step, unsigned long version,
                              int numbers, int cut)
{
    static unsigned char file[60000];
    static mp3_index x;
    unsigned long at = 0UL;
    unsigned long k;
    unsigned long len;
    unsigned long first;
    unsigned long bad = 0UL;

    memset(file, 0, sizeof(file));
    memcpy(file, "ID3\3\0\0\0\0\2\54", 10U); /* 300 bytes of it */
    memcpy(file + 40, "\377\373\220\144", 4U); /* a frame in a picture */
    at = 310UL;
    memcpy(file + at, "\377\373\0\0ab", 6U); /* no frame at all */
    at += 6UL;
    first = at;
    for (k = 0UL; k < 40UL; ++k) {
        /* 128 kbit/s at 44100 Hz, or 64 at 22050; every third is padded */
        file[at] = 0xffU;
        file[at + 1UL] = version == 1UL ? 0xfbU : 0xf3U;
        file[at + 2UL] = (unsigned char)((version == 1UL ? 0x90U : 0x80U) |
                                         (k % 3UL == 0UL ? 2U : 0U));
        file[at + 3UL] = 0xc4U; /* one channel */
        if (k == 0UL && numbers) {
            memcpy(file + at + (version == 1UL ? 21UL : 13UL),
                   "Xing\0\0\0\1\0\0\0\47", 12U);
        }
        at += (version == 1UL ? 417UL : 208UL) + (k % 3UL == 0UL ? 1UL : 0UL);
    }
    len = at;
    if (cut) {
        len -= 100UL;
    } else {
        memcpy(file + len, "TAG", 3U);
        len += 128UL;
    }
    for (k = step; k < len; k += step) {
        unsigned long was = x.count;

        mp3_more(&x, file, k, 0);
        bad += x.count < was || (x.count > 0UL && x.at > k);
    }
    mp3_more(&x, file, len, 1);
    bad += x.bad || x.samples != (version == 1UL ? 1152 : 576) ||
           x.channels != 1 || x.rate != (version == 1UL ? 44100UL : 22050UL) ||
           (!numbers && x.place[0] != first) ||
           x.told != (numbers ? 39UL : 0UL);
    k = bad != 0UL ? 0UL : x.count;
    mp3_free(&x);
    return k;
}

/* An Ogg page with one packet of `len` bytes that begins with `head`. */
static unsigned long host_ogg(unsigned char *p, int first, const char *head,
                              unsigned long len, unsigned long granule)
{
    unsigned long n = 0UL;
    unsigned long k;

    memset(p, 0, 27U);
    memcpy(p, "OggS", 4U);
    p[5] = first ? 2U : 0U;
    p[6] = (unsigned char)(granule & 255UL);
    p[7] = (unsigned char)(granule >> 8);
    p[14] = 9U;
    for (k = len; k >= 255UL; k -= 255UL) {
        p[27UL + n++] = 255U;
    }
    p[27UL + n++] = (unsigned char)k;
    p[26] = (unsigned char)n;
    memset(p + 27 + n, 7, (size_t)len);
    memcpy(p + 27 + n, head, 8U);
    return 27UL + n + len;
}

static void host_vorbis(void)
{
    static unsigned char file[4000];
    static song s;
    unsigned char *buf = 0;
    unsigned char *id;
    unsigned long room = 0UL;
    unsigned long end = 0UL;
    unsigned long len = 0UL;
    unsigned long k;
    song_read r;

    len += host_ogg(file, 1, "\1vorbis\0", 30UL, 0UL);
    id = file + 28 + 11;
    memcpy(id, "\2\104\254\0\0", 5U); /* two channels, 44100 */
    len += host_ogg(file + len, 0, "\3vorbis\0", 300UL, 0UL);
    len += host_ogg(file + len, 0, "\5vorbis\0", 600UL, 0UL);
    len += host_ogg(file + len, 0, "music 1 ", 200UL, 1000UL);
    len += host_ogg(file + len, 0, "music 2 ", 510UL, 3000UL);
    len += host_ogg(file + len, 0, "music 3 ", 20UL, 3500UL);
    for (k = 1UL; k < len; k += 7UL) {
        song_more(&s, file, k, 0);
    }
    song_more(&s, file, len, 1);
    host_num(!s.bad && s.count == 3UL && s.have == 3500UL &&
                 s.rate == 44100UL && s.channels == 2 &&
                 s.head_len == 4UL + 930UL,
             1, "an Ogg file as it comes");
    host_num(song_from(&s, file, 3100UL, &r), 0, "a place in it");
    host_num((long)song_next(&s, file, &r, &buf, &room, 8UL, &end), 510,
             "the packet before");
    host_num((long)end, 3000, "where it ends");
    (void)song_next(&s, file, &r, &buf, &room, 8UL, &end);
    host_num(memcmp(buf, "music 3 ", 8U) == 0 && end == 3500UL, 1,
             "the packet there");
    host_num((long)song_next(&s, file, &r, &buf, &room, 8UL, &end), 0,
             "no packet more");
    song_free(&s);
    memcpy(file + 28, "OpusHead", 8U);
    song_more(&s, file, len, 0);
    host_num(s.bad, 1, "an Ogg file of another kind");
    song_free(&s);
    free(buf);
}

static void host_songs(void)
{
    static unsigned char none[70000];
    mp3_index x;

    host_num((int)host_mp3(1UL, 1UL, 1, 0), 39, "an MP3 byte by byte");
    host_num((int)host_mp3(4096UL, 1UL, 0, 0), 40, "an MP3 without numbers");
    host_num((int)host_mp3(100000UL, 2UL, 1, 0), 39, "an MP3 at once");
    host_num((int)host_mp3(777UL, 2UL, 0, 1), 39, "an MP3 cut short");
    memset(&x, 0, sizeof(x));
    mp3_more(&x, none, sizeof(none), 0);
    host_num(x.bad, 1, "no MP3");
    mp3_free(&x);
    mp3_more(&x, none, 5UL, 0);
    host_num(x.bad, 0, "a file that has just begun");
    mp3_more(&x, none, 5UL, 1);
    host_num(x.bad, 1, "a file of five bytes");
    mp3_free(&x);
    host_vorbis();
}

static void host_plains(void)
{
    host_grouped("8906248 people", "8,906,248 people");
    host_grouped("1234, 100000 on", "1,234, 100,000 on");
    host_grouped("999 people", "999 people");
    host_grouped("123456789012345678901", "123,456,789012345678901");
    host_plain("Anna: [Checklist: a [b] c] [ ] bread [x] milk",
               "Anna: Checklist: a [b] c");
    host_plain("[Checklist: Friday]", "Checklist: Friday");
    host_plain("[Photo]", "Photo");
    host_plain("Anna: [Photo] al mare", "Anna: al mare");
    host_plain("[GIF 0:08 480x640 (1 MB)]", "GIF");
    host_plain("You: [Video 1:32 640x360 (3 MB)]\nguarda", "You: guarda");
    host_plain("[File: a (b) [c].lha (1 MB)]", "a (b) [c].lha");
    host_plain("[File: nota.txt (450 B)] ecco", "nota.txt, ecco");
    host_plain("[Voice 0:12 (30 KB)]", "Voice");
    host_plain("[Sticker x]", "Sticker x");
    host_plain("[Video 1:32 64", "Video");
    host_plain("[File: lungo nome che non fi", "lungo nome che non fi");
    host_plain("con didascalia [File: a (b).txt (60 B)]",
               "a (b).txt, con didascalia");
    host_plain("Anna: al mare\n[Photo]", "Anna: al mare");
    host_plain("Anna: ecco [File: a.txt (6 B)]", "Anna: a.txt, ecco");
    host_plain("vedi b.org [Link: B - Un titolo] parole", "vedi b.org");
    host_plain("vedi b.org\n[Link: B - Un ti", "vedi b.org");
    host_plain("vedi [Photo] qui", "vedi [Photo] qui");
    host_plain("a: [File: b.txt (6 B)]", "a: b.txt");
    host_plain("[ecco] niente", "[ecco] niente");
    host_plain("[Videogame] bello", "[Videogame] bello");
}

static void host_tiles(dv_info *info)
{
    static char text[5][80] = {
        "Tre file [ecco] insieme [File: nota di prova.txt (450 B)]",
        "[File: a (b) [c].lha (1 MB)]", "niente (450 B)", "[Photo]",
        "[File: vuoto]"};
    static char title[96];
    static char url[96];
    const char *name = "";
    const char *size = "";
    dv_info_row *row;

    host_num(column_file(text[0], &name, &size), 1, "a file");
    host_num(strcmp(name, "nota di prova.txt"), 0, "its name");
    host_num(strcmp(size, "450 B"), 0, "its size");
    host_num(column_file(text[1], &name, &size), 1, "a file with brackets");
    host_num(strcmp(name, "a (b) [c].lha"), 0, "its name with brackets");
    host_num(strcmp(size, "1 MB"), 0, "its size after brackets");
    host_num(column_file(text[2], &name, &size), 0, "no file");
    host_num(column_file(text[3], &name, &size), 0, "no name");
    host_num(column_file(text[4], &name, &size), 1, "a file without a size");
    host_num(strcmp(name, "vuoto"), 0, "its name alone");
    host_num(column_link("vedi https://www.a.org/x?y ok", title, url,
                         sizeof(url)), 1, "a link");
    host_num(strcmp(title, "a.org"), 0, "its site");
    host_num(strcmp(url, "https://www.a.org/x?y"), 0, "its address");
    host_num(column_link("e poi... 3.14 basta", title, url, sizeof(url)), 0,
             "no link");
    host_num(column_link("b.org [Link: B - Un titolo - due] parole", title,
                         url, sizeof(url)), 1, "a link with a preview");
    host_num(strcmp(title, "Un titolo - due"), 0, "its title");
    row = host_row(info, DV_INFO_TILE, -1, "nota di prova.lha", "23/12");
    row->sub = "450 B";
    strcpy(row->tile, "lha");
    row->color = 1;
    row->file = 1 + DV_FILE_THERE;
    row = host_row(info, DV_INFO_TILE, -1, "in arrivo.lha", "23/12");
    row->sub = "1.2 MB / 3 MB";
    row->file = 1 + DV_FILE_MOVES;
    row->percent = 40;
    row = host_row(info, DV_INFO_TILE, -1, "Anna", "22/12");
    row->sub = "[Voice 0:05]";
    row->file = 1 + DV_FILE_HERE;
    row->sound = 1;
    row = host_row(info, DV_INFO_TILE, -1, title, "18/09");
    row->sub = url;
    strcpy(row->tile, "B");
}

/* The rows of the files say where each one is. */
static void host_hit_files(column *col, const tg_gui_state *s)
{
    static column kept;
    const dv_info_row *row = 0;
    int k;

    kept = *col;
    strcpy(col->hits[0].preview, "[File: prova.lha (3 MB)]");
    col->view = COLUMN_FILES;
    col->file[0] = DV_FILE_MOVES;
    col->file_percent = 40;
    strcpy(col->file_done, "1.2 MB");
    column_rows(col, s);
    for (k = 0; k < col->info.count; ++k) {
        row = col->info.row[k].id == COLUMN_DO_HIT ? &col->info.row[k] : row;
    }
    host_num(row != 0 && row->file == 1 + DV_FILE_MOVES &&
                 row->percent == 40 && row->sound == 0 &&
                 strcmp(row->sub, "1.2 MB / 3 MB") == 0,
             1, "a file on its way");
    col->view = COLUMN_VOICE;
    col->file[0] = DV_FILE_HERE;
    col->heard = col->hits[0].index;
    column_rows(col, s);
    for (k = 0; k < col->info.count; ++k) {
        row = col->info.row[k].id == COLUMN_DO_HIT ? &col->info.row[k] : row;
    }
    host_num(row->kind == DV_INFO_TILE && row->sound == 2 &&
                 row->file == 1 + DV_FILE_HERE,
             1, "a voice message being heard");
    host_num(column_title_icon(col), DV_ICON_MIC, "the title's icon");
    col->view = COLUMN_LINKS;
    host_num(column_title_icon(col), DV_ICON_LINK, "the links' icon");
    host_num(dv_info_top_at(DV_INFO_WITH_BACK | DV_INFO_WITH_ICON(DV_ICON_LINK),
                            320, 320 - 70), 0, "an icon is not to press");
    column_rows(col, s);
    for (k = 0; k < col->info.count; ++k) {
        host_num(col->info.row[k].file, 0, "a link has no file");
    }
    *col = kept;
}

static void host_column(dv_canvas *c, int x, int w, int h)
{
    static dv_info info;
    static const char *const names[5] = {"Anna Rossi", "Henry Out", "Lallo",
                                         "Marco", "Paul Bossi"};
    static const char *const initials[5] = {"AR", "HO", "L", "M", "PB"};
    static dv_info_shot shots[11];
    dv_info_row *row;
    int k;

    row = host_row(&info, DV_INFO_COVER, -1, "Amiga Italia", "");
    row->sub = "128 members, 14 online";
    strcpy(row->initials, "AI");
    row->color = 3;
    (void)host_row(&info, DV_INFO_GAP, -1, "", "");
    host_row(&info, DV_INFO_FIELD, DV_ICON_INFO,
                  "Il gruppo di chi usa ancora l'Amiga ogni giorno: "
                  "programmi, prove e https://example.org/regole", "")
        ->sub = "Description";
    host_row(&info, DV_INFO_FIELD, -1, "t.me/esempio", "")->sub = "Link";
    host_row(&info, DV_INFO_SWITCH, DV_ICON_BELL, "Notifications", "")
        ->on = 1;
    (void)host_row(&info, DV_INFO_GAP, -1, "", "");
    (void)host_row(&info, DV_INFO_LINE, DV_ICON_PHOTO, "Photos", "214");
    (void)host_row(&info, DV_INFO_LINE, DV_ICON_VIDEO, "Videos", "12");
    (void)host_row(&info, DV_INFO_LINE, DV_ICON_FILE, "Files", "87");
    (void)host_row(&info, DV_INFO_LINE, DV_ICON_MUSIC, "Music", "3");
    (void)host_row(&info, DV_INFO_LINE, DV_ICON_LINK, "Links", "140");
    (void)host_row(&info, DV_INFO_LINE, DV_ICON_MIC, "Voice messages",
                        "31");
    (void)host_row(&info, DV_INFO_LINE, DV_ICON_GIF, "GIFs", "9");
    (void)host_row(&info, DV_INFO_GAP, -1, "", "");
    (void)host_row(&info, DV_INFO_TITLE, DV_ICON_PEOPLE, "Members", "");
    for (k = 0; k < 5; ++k) {
        row = host_row(&info, DV_INFO_PERSON, -1, names[k], "");
        row->sub = k == 1 ? "owner" : k == 3 ? "admin" : "";
        strcpy(row->initials, initials[k]);
        row->color = k;
    }
    (void)host_row(&info, DV_INFO_GAP, -1, "", "");
    (void)host_row(&info, DV_INFO_DANGER, DV_ICON_LEAVE, "Leave", "");
    host_clip(c, x, 0, w, h);
    c->fill(c, x, 0, 1, h, DV_C_LINE);
    dv_info_top_paint(c, "Group info", 0, x + 1, 0, w - 1, 0);
    (void)dv_info_layout(c, &info, w - 1);
    host_clip(c, x + 1, DV_TOP_H, w - 1, h - DV_TOP_H);
    dv_info_paint(c, &info, x + 1, DV_TOP_H, w - 1, h - DV_TOP_H, 0,
                  7 * DV_INFO_SHOTS_MAX);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-info.png");
    dv_info_top_paint(c, "Photos", 1, x + 1, 0, w - 1, DV_INFO_TOP_BACK);
    dv_info_paint(c, &info, x + 1, DV_TOP_H, w - 1, h - DV_TOP_H,
                  info.total - (h - DV_TOP_H), -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-info2.png");
    memset(shots, 0, sizeof(shots));
    info.count = 0;
    for (k = 0; k < 11; ++k) {
        shots[k].id = 100 + k;
        shots[k].w = shots[k].h = k == 4 ? 0 : 200;
        strcpy(shots[k].label, k == 1 ? "0:08" : k == 5 ? "12:34" : "");
    }
    for (k = 0; k < 11; k += DV_INFO_SHOTS_MAX) {
        row = host_row(&info, DV_INFO_SHOTS, -1, "", "");
        row->id = 0;
        row->shot = &shots[k];
        row->shots = 11 - k < DV_INFO_SHOTS_MAX ? 11 - k : DV_INFO_SHOTS_MAX;
    }
    (void)host_row(&info, DV_INFO_MORE, -1, "More results...", "");
    host_tiles(&info);
    host_plains();
    host_songs();
    host_num(waves_self_test(), 0, "the waves");
    host_num(carry_self_test(), 0, "what goes with a message");
    (void)dv_info_layout(c, &info, w - 1);
    host_clip(c, x, 0, w, h);
    dv_info_top_paint(c, "Photos",
                      DV_INFO_WITH_BACK | DV_INFO_WITH_ICON(DV_ICON_PHOTO),
                      x + 1, 0, w - 1, 0);
    host_clip(c, x + 1, DV_TOP_H, w - 1, h - DV_TOP_H);
    dv_info_paint(c, &info, x + 1, DV_TOP_H, w - 1, h - DV_TOP_H, 0,
                  dv_info_at(&info, w - 1, w / 2, 5));
    host_num(dv_info_id(&info, dv_info_at(&info, w - 1, w / 2, 5)), 101,
             "the picture in the middle");
    host_num(dv_info_id(&info, dv_info_at(&info, w - 1, w - 9,
                                          info.row[1].y + 9)),
             105, "the last picture of the second row");
    host_num(dv_info_at(&info, w - 1, w - 9, info.row[3].y + 9), -1,
             "where there is no picture");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-shots.png");
    host_months(c, x, h);
    host_settings(c, h);
    host_manage_switches(c, h);
    host_manage_link(c, h);
    host_manage_admin(c, h);
    host_manage(c, h);
}

/* The stories left on a page: the line that says how many, their pictures
   from the newest on, and the one that is clicked. */
static void host_kept(dv_canvas *c, column *col, const tg_gui_state *s, int x,
                      int h)
{
    static tg_mtproto_story one;
    static tales_watch w;
    tg_mtproto_story_peer who;
    tales_person *copy;
    dv_info *info = &col->info;
    int line = 0;
    int k;

    memset(&who, 0, sizeof(who));
    who.constructor = TG_MTPROTO_PEER_USER_CONSTRUCTOR;
    who.id_lo = 77UL;
    col->kept = tales_person_new(&who, "Anna Rossi");
    col->kept->kept = 1;
    for (k = 0; k < 5; ++k) {
        memset(&one, 0, sizeof(one));
        one.what = k == 3 ? TG_MTPROTO_STORY_VIDEO : TG_MTPROTO_STORY_PHOTO;
        one.id = 10UL + (unsigned long)k;
        one.date = 1000UL;
        one.expires = 2000UL;
        one.seconds = k == 3 ? 75UL : 0UL;
        strcpy(one.caption, "Una");
        one.photo.has_photo = 1;
        one.photo.id_lo = 500UL + (unsigned long)k;
        one.photo.width = 450UL;
        one.photo.height = 800UL;
        (void)tales_put(col->kept, &one);
    }
    col->has_stories = 1;
    col->stories = 12UL;
    col->view = COLUMN_PAGE;
    column_rows(col, s);
    for (k = 0; k < info->count; ++k) {
        line += info->row[k].id == COLUMN_DO_VIEW + COLUMN_STORIES &&
                strcmp(info->row[k].text, "12 stories") == 0;
    }
    host_num(line, 1, "how many stories");
    column_stories_shots(col);
    col->view = COLUMN_STORIES;
    column_rows(col, s);
    host_num(info->count, 2, "five stories, three in a row");
    host_num(info->row[1].shots, 2, "the last two");
    host_num(strcmp(column_title(col), "Stories"), 0, "its title");
    host_num(strcmp(col->shots[1].label, "1:15"), 0, "a video's length");
    (void)dv_info_layout(c, info, DV_INFO_W);
    host_num(info->row[0].h > DV_INFO_W / 3 + 20, 1, "higher than wide");
    host_num(dv_info_id(info, dv_info_seen_at(info, DV_INFO_W, 9,
                                              info->row[1].y + 9, 0)),
             COLUMN_DO_HIT + 3, "the fourth one");
    host_clip(c, x, 0, DV_INFO_W, h);
    dv_info_paint(c, info, x, 0, DV_INFO_W, h, 0, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-kept.png");
    copy = tales_person_copy(col->kept);
    column_forget(col, col->peer); /* what is watched stays */
    host_num(tales_watch_alone(&w, s, copy, 3), 1, "it is watched");
    host_num((long)tales_now(&w)->id, 11, "the newest one came first");
    host_num(strcmp(w.look.caption, "Una"), 0, "with its words");
    host_num(tales_go(&w, 1) && !tales_go(&w, 1), 1, "to the oldest");
    w.whole = 1;
    w.look.rgb_w = 450;
    tales_shown(&w, 1500UL);
    host_num(w.seen, TALES_TELL_VIEW, "a view, not read");
    tales_watch_end(&w);
}

/* Some of what is listed is chosen, and then deleted. */
static void host_chosen(column *col, const tg_gui_state *s)
{
    static column kept;
    int n = col->hit_count - (col->more != 0);
    int on = 0;
    int k;

    kept = *col;
    col->view = COLUMN_FILES;
    col->counts[COLUMN_FILES] = 100UL;
    host_num(col->pick_count, 0, "nothing chosen");
    for (k = 0; k < n; ++k) {
        column_pick(col, k);
    }
    column_pick(col, 1);
    column_pick(col, n); /* the line that leads to more, or none */
    host_num(col->pick_count, n - 1, "all but one");
    for (k = 1; k < col->pick_count; ++k) {
        host_num(col->picks[k - 1] < col->picks[k], 1, "oldest first");
    }
    column_rows(col, s);
    for (k = 0; k < col->info.count; ++k) {
        on += col->info.row[k].on != 0;
    }
    host_num(on, n - 1, "a tick on each");
    host_num(dv_info_top_at(DV_INFO_WITH_PICKS, 320, 320 - 70),
             DV_INFO_TOP_DELETE, "the bin");
    host_num(dv_info_top_at(DV_INFO_WITH_PICKS, 320, 320 - 110),
             DV_INFO_TOP_FORWARD, "the arrow");
    column_picks_gone(col);
    host_num(col->hit_count - (col->more != 0), 1, "one is left");
    host_num((long)col->hits[0].index, (long)kept.hits[1].index, "that one");
    host_num(col->shots[0].id, COLUMN_DO_HIT, "with its new number");
    host_num((long)col->counts[COLUMN_FILES], 101 - n, "counted out");
    host_num(col->pick_count, 0, "nothing chosen any more");
    *col = kept;
}

/* What a page says of a person and of their shop. */
static void host_person(column *col, tg_gui_state *s)
{
    static const unsigned short open[7][2] = {
        {540, 780}, {840, 1080},   /* Monday, with a pause */
        {1980, 2220}, {2280, 2520}, /* Tuesday, the same */
        {3960, 4440},              /* Wednesday until two at night */
        {8640, 10080},             /* all Sunday */
        {7560, 8280}               /* Saturday */
    };
    tg_gui_page *p = &col->page;
    char text[900];
    int was_page = col->has_page;
    int before;

    col->has_page = 1;
    memset(p, 0, sizeof(*p));
    p->kind = TG_GUI_PAGE_PERSON;
    col->view = COLUMN_PAGE;
    column_rows(col, s);
    before = col->info.count;
    p->day = 12;
    p->month = 5;
    host_num(person_born(text, sizeof(text), p, dv_date_day(2026, 5, 12)), 1,
             "their birthday");
    host_same(text, "12 May", "without the year");
    p->year = 1990;
    host_num(person_born(text, sizeof(text), p, dv_date_day(2026, 5, 11)), 0,
             "the day before");
    host_same(text, "12 May 1990 (35 years old)", "how old");
    host_num(person_born(text, 20UL, p, dv_date_day(2026, 5, 12)), 1,
             "in little room");
    host_same(text, "12 May 1990", "the date alone");
    memcpy(p->open, open, sizeof(open));
    p->hours = 7;
    person_hours(text, sizeof(text), p);
    host_same(text,
             "Closed now\n"
             "Mon - Tue: 09:00 - 13:00, 14:00 - 18:00\n"
             "Wed: 18:00 - 02:00\n"
             "Thu - Fri: closed\n"
             "Sat: 06:00 - 18:00\n"
             "Sun: open 24 hours",
             "the week");
    p->hours = 1;
    p->open[0][0] = 0;
    p->open[0][1] = 10080;
    p->open_now = 1;
    person_hours(text, sizeof(text), p);
    host_same(text, "Open now\nMon - Sun: open 24 hours", "always open");
    person_hours(text, 12UL, p);
    host_same(text, "Open now", "no room for the days");
    strcpy(p->channel, "Giardino");
    strcpy(p->channel_name, "giardino");
    strcpy(p->also, "@ada_due");
    strcpy(p->place, "Via Roma 1");
    strcpy(p->note, "Paga tardi");
    column_rows(col, s);
    host_num(col->info.count, before + 6, "a row for each of them");
    strcpy(p->username, "ada");
    strcpy(col->link, "@ada");
    column_rows(col, s);
    host_num(col->info.count, before + 8, "the user name and its code");
    host_num(column_open_view(col, s, COLUMN_QR), 0, "the code");
    column_rows(col, s);
    host_num(col->info.count, 2, "it and the link");
    host_same(col->info.row[0].text, "https://t.me/ada", "what it says");
    col->link[0] = '\0';
    col->view = COLUMN_PAGE;
    memset(p, 0, sizeof(*p));
    col->has_page = was_page;
}

/* The group's people alone, with a glass over them. */
static void host_seek(column *col, const tg_gui_state *s)
{
    dv_info *info = &col->info;
    int hits = col->hit_count;
    int more = col->more;
    int k;

    col->has_page = 1;
    col->page.kind = TG_GUI_PAGE_GROUP;
    col->has_members = 1;
    col->members_kept = 1;
    for (k = 0; k < COLUMN_PEOPLE; ++k) {
        char name[24];

        sprintf(name, "Persona %d", k);
        column_named(&col->people[k], name, k);
    }
    col->people_count = COLUMN_PEOPLE;
    col->view = COLUMN_PAGE;
    column_rows(col, s);
    host_num(info->count < DV_INFO_ROWS, 1, "room for all the people");
    for (k = 0; k < info->count && info->row[k].kind != DV_INFO_TITLE; ++k) {
        ;
    }
    host_num(info->row[k].id, COLUMN_DO_VIEW + COLUMN_MEMBERS,
             "their title leads to them");
    host_num(column_seeks(col), 0, "no field on the page");
    col->view = COLUMN_MEMBERS;
    column_rows(col, s);
    host_num(info->count, COLUMN_PEOPLE, "the people alone");
    host_num(info->row[COLUMN_PEOPLE - 1].id < COLUMN_DO_HIT, 1,
             "their numbers are not the messages'");
    host_num(column_seeks(col), 1, "a field for them");
    host_num(dv_info_top_at(DV_INFO_WITH_BACK | DV_INFO_WITH_FIND, 320, 250),
             DV_INFO_TOP_FIND, "the glass");
    host_num(dv_info_top_at(DV_INFO_WITH_BACK, 320, 250), 0, "none there");
    host_num(dv_info_top_at(DV_INFO_WITH_FIND, 320, 10), 0, "no way back");
    col->people_count = 0;
    column_rows(col, s);
    host_num(info->count, 1, "nobody has that name");
    col->view = COLUMN_PINS;
    host_num(column_seeks(col), 0, "no field for the pinned messages");
    col->view = COLUMN_PHOTOS;
    host_num(column_seeks(col), 1, "one for the pictures");
    col->hit_count = 0;
    col->more = 0;
    column_rows(col, s);
    host_num(info->count, 0, "no picture");
    strcpy(col->words, "mare");
    column_rows(col, s);
    host_num(info->count, 1, "none with that word");
    col->words[0] = '\0';
    col->hit_count = hits;
    col->more = more;
    col->has_members = 0;
    col->members_kept = 0;
}

/* What was found, by month: a heading over each, the one that is read at
   the top, and what is under it not pressed through it. */
static void host_months(dv_canvas *c, int x, int h)
{
    static const int at[7][3] = {{2026, 12, 24}, {2026, 12, 3}, {2026, 12, 1},
                                 {2026, 12, 1},  {2026, 11, 30},
                                 {2025, 11, 30}, {2025, 11, 2}};
    static column col;
    static tg_gui_state s;
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    tg_chat_message_row row;
    dv_info *info = &col.info;
    int like = 0;
    int month;
    int k;

    memset(&s, 0, sizeof(s));
    memset(&col, 0, sizeof(col));
    strcpy(s.title, "Retro");
    tg_gui_search_driver_bind(&gui, &s, &driver);
    for (k = 6; k >= 0; --k) { /* as they come, the newest last */
        memset(&row, 0, sizeof(row));
        row.id = 100UL - (unsigned long)k;
        row.sender = "Anna";
        row.text = "ok";
        row.has_time = 1;
        row.local_epoch =
            (dv_date_day(at[k][0], at[k][1], at[k][2]) - 1UL) *
            TG_GUI_DAY_SECONDS;
        driver.on_message(driver.ctx, &row);
    }
    memcpy(col.hits, s.chats, sizeof(col.hits));
    col.hit_count = s.chat_count;
    col.peer = 5UL;
    for (k = 0; k < 7; ++k) {
        col.shots[k].id = COLUMN_DO_HIT + k;
    }
    col.view = COLUMN_PHOTOS;
    column_rows(&col, &s);
    /* December 3 + 1, November 1, the year before 2 */
    host_num(info->count, 7, "the photos of three months");
    host_num(info->row[2].shots, 1, "the fourth photo of a month");
    host_num(strcmp(info->row[3].value, info->row[5].value) != 0, 1,
             "a November of another year");
    host_num(info->row[6].shots, 2, "the last month's photos");
    (void)dv_info_layout(c, info, DV_INFO_W);
    month = info->row[0].h;
    host_num(dv_info_seen_at(info, DV_INFO_W, 9, month + 3, 0),
             DV_INFO_SHOTS_MAX, "the first photo, not scrolled");
    host_num(dv_info_seen_at(info, DV_INFO_W, 9, 3, month + 9), -1,
             "a photo under the month");
    host_num(dv_info_seen_at(info, DV_INFO_W, 9, 3, info->row[3].y - 4),
             -1, "a month on its way out");
    host_num(dv_info_id(info, dv_info_seen_at(info, DV_INFO_W, 9, month + 3,
                                              month + 9)),
             COLUMN_DO_HIT, "the photo beside it");
    col.view = COLUMN_FILES;
    column_rows(&col, &s);
    host_num(info->count, 10, "seven files, and three months");
    col.view = COLUMN_PINS;
    column_rows(&col, &s);
    host_num(info->count, 7, "what is pinned has no months");
    col.view = COLUMN_PAGE; /* a bot's page, with those like it */
    col.has_page = 1;
    col.page.kind = TG_GUI_PAGE_PERSON;
    col.has_similar = 1;
    col.similar = 12;
    column_rows(&col, &s);
    for (k = 0; k < info->count; ++k) {
        like += info->row[k].id == COLUMN_DO_VIEW + COLUMN_SIMILAR &&
                strcmp(info->row[k].value, "12") == 0;
    }
    host_num(like, 1, "the bots like it");
    col.page.kind = TG_GUI_PAGE_CHANNEL;
    col.view = COLUMN_SIMILAR;
    host_same(column_title(&col), "Similar channels", "a channel's");
    col.view = COLUMN_PAGE;
    col.page.kind = TG_GUI_PAGE_PERSON;
    host_person(&col, &s);
    host_seek(&col, &s);
    host_chosen(&col, &s);
    host_hit_files(&col, &s);
    col.view = COLUMN_FILES;
    column_rows(&col, &s);
    (void)dv_info_layout(c, info, DV_INFO_W);
    host_clip(c, x, 0, DV_INFO_W, h);
    dv_info_paint(c, info, x, 0, DV_INFO_W, h, month + 20, -1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-months.png");
    host_kept(c, &col, &s, x, h);
}

/* ---- The composer, checked ---- */


static void host_is(const tg_gui_state *s, const char *want, int caret,
                    const char *what)
{
    if (strcmp(s->input, want) != 0 || s->input_caret != caret) {
        printf("composer: %s: \"%s\" at %d, not \"%s\" at %d\n", what,
               s->input, s->input_caret, want, caret);
        ++host_failed;
    }
}

static void host_type(compose *u, tg_gui_state *s, const char *text)
{
    for (; *text != '\0'; ++text) {
        compose_type(u, s, *text);
    }
}

static void host_num(long got, long want, const char *what)
{
    if (got != want) {
        printf("composer: %s: %ld, not %ld\n", what, got, want);
        ++host_failed;
    }
}

static void host_same(const char *got, const char *want, const char *what)
{
    host_num(got != 0 && strcmp(got, want) == 0, 1, what);
}

/* What typing, erasing, selecting and undoing leave, and where the lines
   are cut. */
/* The languages the text can be put into, and back out of one. */
static void host_abroad(void)
{
    static tg_gui_state s;
    static compose u;
    char why[48];
    int likely = 0;
    int seen = 0;
    int k;
    int to;

    host_num(abroad_order(&s, 0, &likely), 0, "as they are named");
    host_num(likely, 0, "none of them likely");
    strcpy(s.input, "Ciao, come va? Non ho capito che cosa hai detto");
    host_part(&s, "Ich habe das nicht verstanden, aber wir sind da", 0, 0UL,
              0UL, 0UL);
    host_part(&s, "Wir kommen auch mit dem Zug, wenn es nicht regnet", 0, 0UL,
              0UL, 0UL);
    host_num(strcmp(tongue_code(abroad_order(&s, 0, &likely)), "de"), 0,
             "the one the others write in");
    host_num(likely, 1, "said to be so");
    for (k = 0; (to = abroad_order(&s, k, &likely)) >= 0; ++k) {
        seen |= 1 << to;
    }
    host_num(k == TONGUES && seen == (1 << TONGUES) - 1, 1, "each once");
    host_num(abroad_go(&u, &s, 1, why, sizeof(why)), 2, "nobody to ask");
    host_num(strncmp(s.input, "Ciao", 4U) == 0 && !abroad_there(&u, &s), 1,
             "and the text stays");
    host_num(abroad_back(&u, &s), 0, "no way back from nowhere");
    compose_forget(&u);
}

/* Ctrl+S: a text waits in each chat, with what it answers. */
static void host_aside(void)
{
    static tg_gui_state s;

    s.open_chat_valid = 1;
    s.open_chat.peer_id_lo = 5UL;
    host_num(aside_press(&s), ASIDE_NOTHING, "nothing to put aside");
    strcpy(s.input, "for Anna");
    s.reply_to_id = 31UL;
    strcpy(s.reply_sender, "Anna");
    strcpy(s.reply_snippet, "When?");
    host_num(aside_press(&s), ASIDE_PUT, "a text aside");
    host_num(s.input[0] == '\0' && s.reply_to_id == 0UL &&
                 s.reply_sender[0] == '\0',
             1, "the composer is empty");
    s.open_chat.is_group = 1; /* a group may have a person's number */
    host_num(aside_press(&s), ASIDE_NOTHING, "not of this chat");
    strcpy(s.input, "for the group");
    host_num(aside_press(&s), ASIDE_PUT, "one more, of the group");
    s.topic_open = 3UL;
    host_num(aside_press(&s), ASIDE_NOTHING, "nor of its topic");
    s.topic_open = 0UL;
    host_num(aside_count(), 2, "one each");
    s.open_chat.is_group = 0;
    strcpy(s.input, "something else");
    host_num(aside_press(&s), ASIDE_SWAPPED, "none is lost");
    host_num(strcmp(s.input, "for Anna"), 0, "the first is back");
    host_num(s.reply_to_id == 31UL && strcmp(s.reply_sender, "Anna") == 0 &&
                 strcmp(s.reply_snippet, "When?") == 0,
             1, "with what it answers");
    s.input[0] = '\0';
    host_num(aside_press(&s), ASIDE_BACK, "and the other");
    host_num(strcmp(s.input, "something else"), 0, "as it was");
    host_num(aside_count(), 1, "the group's still waits");
    aside_free();
    host_num(aside_count(), 0, "gone with the program");
}

static void host_compose(dv_canvas *c, tg_gui_state *s)
{
    static compose u;
    static dv_compose v;
    static char big[TG_GUI_INPUT_MAX + 64];
    static char paste_back[128];
    char pair[3];
    char want[64];
    char paste[] = "a\r\nb\rc\td\033e";
    unsigned long from = 0UL;
    unsigned long to = 0UL;
    unsigned long at;
    int k;

    s->emoji_enabled = 1;
    s->emoticon_replace = 1;
    s->input[0] = '\0';
    s->input_caret = 0;
    s->in_sel_active = 0;
    host_type(&u, s, "one");
    compose_quote(&u, s);
    host_is(s, "> one", 5, "a line quoted");
    compose_quote(&u, s);
    host_is(s, "one", 3, "and not any more");
    strcpy(s->input, "a\n**b** c\nd");
    s->in_sel_anchor = 2;
    s->input_caret = 7;
    s->in_sel_active = 1;
    compose_quote(&u, s);
    host_is(s, "a\n> **b** c\nd", 11, "a line of three quoted");
    s->in_sel_active = 0;
    host_num(tg_gui_markdown_display(s->input, big, sizeof(big)), 1,
             "a quote as it shows");
    host_num(strcmp(big, "a\n\026\034b\034 c\026\nd"), 0, "with its marks");
    k = s->markdown;
    s->markdown = 1;
    host_num(tg_gui_edit_text(s, big, paste_back, sizeof(paste_back)), 1,
             "a quote to be changed");
    s->markdown = k;
    host_num(strcmp(paste_back, s->input), 0, "as it was written");
    host_num(compose_plain(&u, s), 1, "the marks taken off");
    s->in_sel_active = 0;
    host_is(s, "a\nb c\nd", 7, "plain words");
    host_num(compose_plain(&u, s), 0, "no marks to take off");
    s->input[0] = '\0';
    s->input_caret = 0;
    s->in_sel_active = 0;
    compose_forget(&u);
    host_type(&u, s, "one two");
    host_is(s, "one two", 7, "typed");
    (void)compose_erase(&u, s, -1, 1);
    host_is(s, "one ", 4, "a word erased");
    (void)compose_undo(&u, s);
    host_is(s, "one two", 7, "undone");
    (void)compose_undo(&u, s);
    host_is(s, "one ", 4, "undone by words");
    (void)compose_undo(&u, s);
    host_is(s, "", 0, "undone to the start");
    host_num(compose_undo(&u, s), 0, "nothing more to undo");
    (void)compose_redo(&u, s);
    (void)compose_redo(&u, s);
    (void)compose_redo(&u, s);
    host_is(s, "one ", 4, "redone to the end");
    host_num(compose_redo(&u, s), 0, "nothing more to redo");
    host_type(&u, s, ":) ");
    (void)tg_gui_emoji_encode(
        (unsigned long)tg_gui_emoji_index_of(0x1f642UL), pair);
    pair[2] = '\0';
    sprintf(want, "one %s ", pair);
    host_is(s, want, 7, "an emoticon");
    compose_move(s, 6UL, 0);
    host_num((long)compose_step(s, 6UL, -1, 0), 4L, "over an emoji, back");
    host_num((long)compose_step(s, 4UL, 1, 0), 6L, "over an emoji, on");
    compose_move(s, 7UL, 0);
    (void)compose_erase(&u, s, -1, 0);
    host_is(s, "one :) ", 7, "the emoticon back");
    compose_select_word(s, 1UL);
    host_num(compose_selected(s, &from, &to) && from == 0UL && to == 3UL, 1,
             "a word selected");
    host_type(&u, s, "x");
    host_is(s, "x :) ", 1, "typed over a selection");
    (void)compose_undo(&u, s);
    host_is(s, "one :) ", 3, "and undone");
    compose_select_all(s);
    host_num((long)compose_copy(s, big, sizeof(big)), 7L, "copied");
    (void)compose_erase(&u, s, 1, 0);
    host_is(s, "", 0, "all of it erased");
    host_num((long)compose_clean(paste, sizeof(paste) - 1UL), 8L,
             "a paste cleaned");
    host_num(strcmp(paste, "a\nb\nc de"), 0, "its text");
    /* more than there is room for, an emoji at the edge */
    memset(big, 'w', sizeof(big));
    big[sizeof(s->input) - 2U] = pair[0];
    big[sizeof(s->input) - 1U] = pair[1];
    at = compose_insert(&u, s, big, sizeof(s->input) + 8UL, COMPOSE_WHOLE);
    host_num((long)at, (long)sizeof(s->input) - 2L, "cut before an emoji");
    host_num((long)strlen(s->input), (long)sizeof(s->input) - 2L, "in all");
    host_num(compose_emoji(&u, s, 3UL), 0, "no room for an emoji");
    /* every line starts where the one before ends, and is not too wide */
    host_num(dv_compose_layout(c, &v, s->input, 200) > 100, 1, "many lines");
    for (k = 0; k < 90; ++k) {
        compose_type(&u, s, '\n'); /* a full text, a long undo list */
        (void)compose_erase(&u, s, -1, 0);
    }
    while (compose_undo(&u, s)) {
    }
    compose_forget(&u);
    strcpy(s->input, "The quick brown fox jumps over the lazy dog.  \n\n"
                     "Averyveryveryveryveryveryveryverylongwordhere end\n");
    dv_compose_layout(c, &v, s->input, 120);
    host_num(v.from[v.count], (long)strlen(s->input), "the last line's end");
    for (k = 0; k < v.count; ++k) {
        unsigned long n = (unsigned long)(v.from[k + 1] - v.from[k]);
        const char *line = s->input + v.from[k];

        while (n > 0UL && (line[n - 1UL] == ' ' || line[n - 1UL] == '\n')) {
            --n;
        }
        host_num(dv_text_width(c, DV_FONT_TEXT, line, n) <= 120, 1,
                 "a line's width");
        host_num(k + 1 < v.count && v.from[k + 1] <= v.from[k], 0,
                 "a line of nothing");
        /* a click where the caret shows gives the caret back */
        for (at = (unsigned long)v.from[k];
             at < (unsigned long)v.from[k + 1]; ++at) {
            int x = dv_compose_x(c, &v, s->input, at);

            if (x < 120) {
                host_num((long)dv_compose_at(c, &v, s->input, x, k),
                         (long)at, "a click on the caret");
            }
        }
    }
    s->input[0] = '\0';
    s->input_caret = 0;
    puts(host_failed ? "composer: FAILED" : "composer: ok");
}

/* The panel, with every point of it asked what is there: each cell and
   each set is found, and nothing that is not. */
/* Every emoji: written out, read back as itself, its picture there. */
/* A ring in place of a custom emoji, in the colour of the words. */
static const unsigned char *host_own(dv_canvas *c, int slot, int size,
                                     int *inked)
{
    static unsigned char argb[4 * DV_EMOJI_LARGEST * DV_EMOJI_LARGEST];
    int k;

    (void)c;
    (void)slot;
    for (k = 0; k < size * size; ++k) {
        int x = 2 * (k % size) - size;
        int y = 2 * (k / size) - size;
        int d = x * x + y * y;

        argb[4 * k] = d < size * size && d > size * size / 3 ? 255 : 0;
    }
    *inked = 1;
    return argb;
}

static void host_emojis(dv_canvas *c)
{
    static const char *const mixed[][2] = {
        /* what a text has, how many emoji and other bytes are made of it */
        {"\xf0\x9f\x91\x8d\xf0\x9f\x8f\xbd", "e"}, /* a skin tone */
        {"\xe2\x9d\xa4", "e"},                      /* no selector */
        {"\xe2\x9d\xa4\xef\xb8\x8f!", "e!"},
        {"\xc2\xa9 2026", "\xa9 2026"},
        {"\xc2\xa9\xef\xb8\x8f", "e"},
        {"1\xef\xb8\x8f\xe2\x83\xa3 1", "e 1"},
        {"\xf0\x9f\x87\xae\xf0\x9f\x87\xb9\xf0\x9f\x87\xa9"
         "\xf0\x9f\x87\xaa", "ee"}, /* two flags */
        /* a scientist, and one whose second half is not there */
        {"\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x94\xac", "e"},
        {"\xf0\x9f\x91\xa9\xe2\x80\x8d.", "e."},
        {"\xe4\xbd", ""}}; /* cut in the middle */
    char utf8[64];
    char text[64];
    int k;

    for (k = 0; k < emojis_count(); ++k) {
        unsigned long index = emojis_index(k);
        unsigned long used = 0UL;
        unsigned long n = tg_gui_more_utf8(index, utf8, sizeof(utf8));

        strcpy(utf8 + n, "x");
        host_num(tg_gui_more_match(utf8, &used), (int)index, "an emoji");
        host_num((int)used, (int)n, "an emoji's bytes");
        host_num(emojis_place(index), k, "an emoji's place");
        tg_gui_driver_text_from_utf8(text, sizeof(text), utf8);
        host_num((int)strlen(text), 3, "an emoji's pair");
        host_num(tg_gui_emoji_pair_at(text, 3UL, 0UL, &used) &&
                     used == index,
                 1, "an emoji's number");
        host_num(emojis_picture(k, DV_EMOJI_SIZE) != 0, 1, "its picture");
    }
    for (k = 0; k < (int)(sizeof(mixed) / sizeof(mixed[0])); ++k) {
        unsigned long i = 0UL;
        int n = 0;

        tg_gui_driver_text_from_utf8(text, sizeof(text), mixed[k][0]);
        while (text[i] != '\0') {
            int pair = tg_gui_emoji_pair_at(text, strlen(text), i, 0);

            utf8[n++] = pair ? 'e' : text[i];
            i += pair ? 2UL : 1UL;
        }
        utf8[n] = '\0';
        host_num(strcmp(utf8, mixed[k][1]), 0, mixed[k][0]);
    }
    { /* a custom one: a pair of its own, sent as what it stands for */
        static const char fire[] = "\xf0\x9f\x94\xa5";
        int slot = tg_mtproto_own_emoji_slot(9UL, 9UL, fire, 4UL);
        unsigned long used = 0UL;

        utf8[0] = 'a';
        utf8[1 + tg_charset_utf8_put(TG_MTPROTO_OWN_EMOJI_CP +
                                         (unsigned long)slot, utf8 + 1)] = '\0';
        tg_gui_driver_text_from_utf8(text, sizeof(text), utf8);
        host_num((int)strlen(text), 3, "a custom emoji's pair");
        host_num(tg_gui_emoji_pair_at(text, 3UL, 1UL, &used), 1,
                 "a custom emoji");
        host_num((int)used, (int)TG_GUI_OWN_BASE + slot,
                 "a custom emoji's number");
        host_num((int)tg_gui_more_utf8(used, utf8, sizeof(utf8)), 4,
                 "a custom emoji's bytes");
        host_num(strcmp(utf8, fire), 0, "what a custom emoji stands for");
        dv_emoji_nth(c, used, 660, 330, DV_EMOJI_SIZE);
        (void)dv_text(c, DV_FONT_TEXT, 0x2060c0UL, 700, 346, text, 3UL);
    }
    { /* with a skin tone: a pair of its own, sent as it came */
        static const char *const toned[][2] = {
            {"\xf0\x9f\x91\x8d\xf0\x9f\x8f\xbd", "\xf0\x9f\x91\x8d"},
            {"\xf0\x9f\x91\xa9\xf0\x9f\x8f\xbf\xe2\x80\x8d"
             "\xf0\x9f\x94\xac",
             "\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x94\xac"},
            {"\xe2\x98\x9d\xf0\x9f\x8f\xbb", "\xe2\x98\x9d"}};
        static const int tone[] = {3, 5, 1};
        int takes = 0;
        unsigned long used = 0UL;

        for (k = 0; k < 3; ++k) {
            char back[64];
            int place;

            sprintf(utf8, "a%sb", toned[k][0]);
            tg_gui_driver_text_from_utf8(text, sizeof(text), utf8);
            host_num((int)strlen(text), 4, "a toned emoji's pair");
            host_num(tg_gui_emoji_pair_at(text, 4UL, 1UL, &used), 1,
                     "a toned emoji");
            host_num(emojis_tone(used), tone[k], "its tone");
            host_num((int)tg_gui_more_utf8(used, back, sizeof(back)),
                     (int)strlen(toned[k][0]), "its bytes");
            host_num(strcmp(back, toned[k][0]), 0, "sent as it came");
            place = emojis_place(used);
            host_num((int)tg_gui_more_plain(used), (int)emojis_index(place),
                     "without its tone");
            host_num(tg_gui_more_match(toned[k][0], 0),
                     (int)emojis_index(place), "looked for without it");
            host_num(emojis_takes(place), 1, "it takes a tone");
            host_num((int)emojis_toned(place, tone[k]), (int)used,
                     "made here");
            host_num(emojis_toned_picture(place, tone[k], 24) != 0 &&
                         memcmp(emojis_toned_picture(place, tone[k], 24),
                                emojis_picture(place, 24), 24 * 24 * 4) != 0,
                     1, "another picture");
        }
        for (k = 0; k < emojis_count(); ++k) {
            char back[64];
            int t;

            takes += emojis_takes(k);
            for (t = 1; emojis_takes(k) && k % 40 == 0 && t <= 5; ++t) {
                unsigned long is = emojis_toned(k, t);

                (void)tg_gui_more_utf8(is, back, sizeof(back));
                host_num(tg_gui_more_toned(back, 0), (int)is, "read again");
            }
        }
        host_num(takes, 324, "the emoji that take one");
        host_num(tg_gui_more_toned("\xf0\x9f\x91\x8d", 0), -1, "none");
        host_num(emojis_takes(emojis_place_cp(0x1f600UL)), 0, "a smile");
    }
    for (k = 0; k < 160; ++k) { /* to look at */
        dv_emoji_nth(c, emojis_index(k * 27 % emojis_count()),
                     10 + k % 20 * 40, 10 + k / 20 * 40,
                     k < 60 ? DV_EMOJI_SIZE : k < 120 ? DV_EMOJI_LARGE : 36);
    }
}

static int host_spots;

static void host_spot_count(dv_canvas *c, int own, unsigned long id_hi,
                            unsigned long id_lo, int x, int y, int w, int h,
                            long ink)
{
    (void)own;
    (void)id_hi;
    (void)id_lo;
    (void)ink;
    host_spots += dv_seen(c, x, y, w, h);
}

/* Of the stickers and custom emoji in the panel the one under the mouse
   moves, and no other. */
static void host_tray_moves(dv_canvas *c, dv_tray *t, int x, int y, int pw,
                            int ph)
{
    int over = t->over;

    c->spot = host_spot_count;
    host_spots = 0;
    t->over = -1;
    dv_tray_paint(c, t, x, y, pw, ph);
    host_num(host_spots, 0, "none under the mouse, none moves");
    t->over = 0;
    dv_tray_paint(c, t, x, y, pw, ph);
    host_num(host_spots,
             t->cells > 0 && t->tab == DV_TRAY_STICKERS && t->cell[0].w > 0,
             "the one under the mouse moves");
    c->spot = 0;
    t->over = over;
}

static void host_tray(dv_canvas *c, dv_tray *t, int x, int y, int pw, int ph)
{
    static unsigned char seen[DV_TRAY_AT_ROW + DV_TRAY_ROWS];
    int most;
    int top;
    int h;
    int px;
    int py;
    int k;

    dv_tray_frame(c, t, x, y, pw, ph);
    dv_tray_view(t, ph, &top, &h);
    host_clip(c, x + 1, y + top, pw - 2, h);
    if (t->tab == DV_TRAY_STICKERS || t->tab == DV_TRAY_GIFS) {
        host_tray_moves(c, t, x, y, pw, ph);
    }
    dv_tray_paint(c, t, x, y, pw, ph);
    memset(seen, 0, sizeof(seen));
    dv_tray_strip_move(t, pw, -99);
    for (most = 0; most < 2; ++most) {
        (void)dv_tray_scroll(t, ph, most ? 99999 : 0);
        dv_tray_strip_move(t, pw, most ? 99 : 0);
        for (py = -2; py < ph + 2; ++py) {
            for (px = -2; px < pw + 2; ++px) {
                k = dv_tray_at(t, pw, ph, px, py);
                if (k >= (int)sizeof(seen)) {
                    host_num(k, 0, "a place that is not in the panel");
                    k = -1;
                }
                if (k >= 0) {
                    seen[k] = 1;
                }
            }
        }
    }
    for (k = 0; k < DV_TRAY_TABS; ++k) {
        host_num(seen[DV_TRAY_AT_TAB + k], 1, "a tab of the panel");
    }
    host_num(seen[DV_TRAY_AT_FIND], 1, "the field to look for something");
    host_num(seen[DV_TRAY_AT_CLEAR], t->find[0] != '\0', "its cross");
    host_num(seen[DV_TRAY_AT_GEAR],
             t->tab == DV_TRAY_STICKERS ||
                 (t->tab == DV_TRAY_EMOJI && t->packs > 0),
             "the gear of the sets");
    for (k = 0; (t->tab != DV_TRAY_EMOJI || t->pack > 0 ||
                 t->find[0] != '\0') &&
                k < DV_TRAY_CELLS;
         ++k) {
        host_num(seen[k], k < t->cells, "a cell of the panel");
    }
    for (k = 0; k <= DV_TRAY_SETS; ++k) {
        host_num(seen[DV_TRAY_AT_SET + k],
                 t->tab == DV_TRAY_STICKERS
                     ? k <= t->sets
                     : t->tab == DV_TRAY_EMOJI &&
                           k < DV_EMOJI_PARTS + t->packs,
                 "a set in the strip");
    }
    (void)dv_tray_scroll(t, ph, 0);
    t->first = 0;
    t->pack_first = 0;
}

/* The field of the panel: what is typed in it, and what it finds. */
static void host_tray_find(dv_canvas *c, dv_tray *t, int x, int y, int pw,
                           int ph)
{
    char pair[3];
    int k;

    (void)tg_gui_emoji_encode(9UL, pair);
    host_num(dv_tray_type(t, 0), 0, "an empty field has nothing to lose");
    host_num(dv_tray_type(t, 'a') + dv_tray_type(t, (unsigned char)pair[0]) +
                 dv_tray_type(t, (unsigned char)pair[1]),
             3, "letters in the field");
    host_num(dv_tray_type(t, 0) == 1 && strcmp(t->find, "a") == 0, 1,
             "an emoji goes away whole");
    for (k = 0; k < 2 * DV_TRAY_FIND; ++k) {
        (void)dv_tray_type(t, 'M');
    }
    host_num((int)strlen(t->find), DV_TRAY_FIND - 1, "the field is full");
    t->finding = 1;
    host_clip(c, x, y, pw, ph);
    host_tray(c, t, x, y, pw, ph);
    host_num(dv_tray_type(t, -1) == 1 && t->find[0] == '\0', 1,
             "the field emptied");
    strcpy(t->find, "gatti");
    t->cells = 30;
    host_num(dv_tray_ends(t, ph), 0, "the end is far away");
    (void)dv_tray_scroll(t, ph, 99999);
    host_num(dv_tray_ends(t, ph), 1, "the end is in view");
    t->cells = 11;
    (void)dv_tray_scroll(t, ph, 0);
    host_clip(c, x, y, pw, ph);
    host_tray(c, t, x, y, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-find.png");
    /* the sets over the stickers */
    t->tab = DV_TRAY_STICKERS;
    t->rows = 3;
    for (k = 0; k < t->rows; ++k) {
        strcpy(t->row[k].title, k == 0 ? "Gatti di casa" : "Cats");
        strcpy(t->row[k].line, "Stickers: 24");
        t->row[k].set = k == 0;
        t->row[k].found = k;
        t->row[k].icon = t->cell[k];
    }
    host_num(dv_tray_at(t, pw, ph, 40, 90), DV_TRAY_AT_ROW, "a set found");
    host_num(dv_tray_at(t, pw, ph, 40, 84 + 2 * 48), DV_TRAY_AT_ROW + 2,
             "the third of them");
    host_num(dv_tray_at(t, pw, ph, 40, 84 + 3 * 48 + 4), 0,
             "the first sticker is under them");
    t->over = DV_TRAY_AT_ROW + 1;
    host_clip(c, x, y, pw, ph);
    host_tray(c, t, x, y, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-find2.png");
    t->rows = 0;
    /* emoji by a word: cells of their own, whatever their number */
    t->tab = DV_TRAY_EMOJI;
    t->pack = 0;
    t->over = 1;
    for (k = 0; k < 11; ++k) {
        memset(&t->cell[k], 0, sizeof(t->cell[k]));
        (void)tg_gui_emoji_encode(emojis_index(k * 90), t->cell[k].label);
    }
    host_num(dv_tray_at(t, pw, ph, 40, 100), 0, "an emoji found");
    host_clip(c, x, y, pw, ph);
    host_tray(c, t, x, y, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-find3.png");
    t->tab = DV_TRAY_GIFS;
    t->find[0] = '\0';
    t->finding = 0;
}

/* The strip of an emoji's skin tones: each can be pointed at, wherever the
   emoji is, and it lies in the panel. */
static void host_tones(dv_canvas *c, dv_tray *t, int x, int y, int pw, int ph)
{
    int top;
    int h;
    int k;

    dv_tray_view(t, ph, &top, &h);
    for (k = emojis_count() - 1; k >= 0; --k) {
        int seen = 0;
        int px;
        int py;

        if (!emojis_takes(k) || k % 7 != 0) {
            continue;
        }
        t->emoji.tones = t->emoji.recents + k + 1;
        host_num((int)dv_emoji_panel_index(&t->emoji, t->emoji.tones - 1),
                 (int)emojis_index(k), "the emoji of the tones");
        (void)dv_tray_scroll(t, ph, 0);
        for (py = 0; dv_emoji_panel_total(&t->emoji) > py; py += h / 2) {
            int in = 0;

            t->emoji.scroll = py;
            for (px = 0; px < pw * 2; ++px) {
                int at = dv_tray_at(t, pw, ph, px / 2,
                                    top + (px * 37) % h);

                in |= at == t->emoji.tones - 1;
            }
            if (in) {
                break;
            }
        }
        for (px = 0; px < pw; ++px) {
            for (py = top; py < top + h; py += 3) {
                int at = dv_tray_at(t, pw, ph, px, py) - DV_EMOJI_AT_TONE;

                if (at >= 0 && at <= EMOJIS_TONES) {
                    seen |= 1 << at;
                }
            }
        }
        host_num(seen, 63, "the six tones");
    }
    emojis_choose(emojis_place_cp(0x1f44bUL), 4);
    host_num(emojis_chosen(emojis_place_cp(0x1f44bUL)), 4, "one is kept");
    host_num(emojis_chosen(emojis_place_cp(0x1f44dUL)), -1, "one is not");
    t->emoji.tones =
        t->emoji.recents + emojis_place_cp(0x1f44dUL) + 1;
    (void)dv_tray_scroll(t, ph, (emojis_place_cp(0x1f44dUL) / DV_EMOJI_COLS -
                                 3) * DV_EMOJI_CELL);
    t->emoji.over = DV_EMOJI_AT_TONE + 3;
    host_clip(c, x, y, pw, ph);
    dv_tray_frame(c, t, x, y, pw, ph);
    host_clip(c, x + 1, y + top, pw - 2, h);
    dv_tray_paint(c, t, x, y, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-tones.png");
    t->emoji.tones = 0;
    t->emoji.over = 5;
    (void)dv_tray_scroll(t, ph, 0);
}

/* The lines that are a person, a place or a die, and what is none. */
static void host_cards(void)
{
    static tg_gui_message m;
    static const struct {
        const char *text;
        int kind;
        const char *name;
        const char *line;
    } said[] = {
        {"[Contact: Ada Lovelace, +3912]", DV_CARD_PERSON, "Ada Lovelace",
         "+3912"},
        {"[Contact: Rossi, Anna, +39]", DV_CARD_PERSON, "Rossi, Anna", "+39"},
        {"[Contact: , ]", DV_CARD_NONE, 0, 0},
        {"[Location 41.90282, 12.49639]", DV_CARD_PLACE, "Location",
         "41.90282, 12.49639"},
        {"[Location of the key]", DV_CARD_NONE, 0, 0},
        {"[Live location 41.90282, 12.49639]", DV_CARD_PLACE,
         "Live location", "41.90282, 12.49639"},
        {"[Location 41.90282, 12.49639]\nBar Roma\nVia Po 1", DV_CARD_PLACE,
         "Bar Roma", "Via Po 1"},
        {"[Location 41.90282, 12.49639]\nBar Roma", DV_CARD_PLACE,
         "Bar Roma", ""},
        {"[Location 41.90282, 12.49639]\na\nb\nc", DV_CARD_NONE, 0, 0},
        {"[Checklist: Spesa]\n[ ] pane\n[x] latte", DV_CARD_TODO, "Spesa",
         "1 of 2 completed"},
        {"[Checklist: Spesa]\n[ ] pane\nlatte", DV_CARD_NONE, 0, 0},
        {"[Dice: 6]", DV_CARD_DIE, "Dice", "6"},
        {"[Dice: 7]", DV_CARD_NONE, 0, 0},
        {"[Darts: 3]", DV_CARD_NONE, 0, 0},
        {"[Dice: 2] again", DV_CARD_NONE, 0, 0},
        {"[", DV_CARD_NONE, 0, 0},
        {"", DV_CARD_NONE, 0, 0}};
    dv_card card;
    char url[DV_URL_MAX];
    int k;

    for (k = 0; k < (int)(sizeof(said) / sizeof(said[0])); ++k) {
        memset(&m, 0, sizeof(m));
        strcpy(m.text, said[k].text);
        host_num(dv_card_read(&m, &card), said[k].kind, said[k].text);
        if (said[k].kind != DV_CARD_NONE) {
            host_num(strcmp(card.name, said[k].name), 0, said[k].name);
            host_num(strcmp(card.line, said[k].line), 0, said[k].line);
        }
        if (said[k].kind == DV_CARD_PLACE) {
            dv_card_url(&card, url);
            host_num(strcmp(url, "https://maps.google.com/maps?q="
                                 "41.90282,12.49639&z=16"),
                     0, "a place's map");
        }
    }
    memset(&m, 0, sizeof(m));
    strcpy(m.text, "[Story]");
    host_num(dv_card_read(&m, &card), DV_CARD_NONE, "a word of someone's");
    m.story_id = 8UL;
    host_num(dv_card_read(&m, &card), DV_CARD_STORY, "a story");
    host_num(strcmp(card.name, "Story"), 0, card.name);
    host_num(strcmp(card.line, "View story"), 0, card.line);
}

/* What a bot found: lines, then pictures side by side. */
static void host_finds(dv_canvas *c, int x, int y, int w, int h)
{
    static dv_finds f;
    int cols;
    int k;

    host_num(dv_finds_h(&f, w, h), 0, "nothing found, no list");
    for (k = 0; k < 40; ++k) {
        strcpy(f.one[k].title, k % 3 == 2 ? "" : "Amiga");
        strcpy(f.one[k].line, "A family of personal computers sold by "
                              "Commodore from 1985 on, and what came after");
        if (k % 2 == 1) {
            f.one[k].still.id_lo = 7UL;
            f.one[k].still.w = 320;
            f.one[k].still.h = 200;
        }
    }
    f.count = 3;
    f.on = 0;
    host_num(dv_finds_at(&f, w, h, 5, h - 1), 2, "the last thing found");
    host_num(dv_finds_at(&f, w, h, 5, h - dv_finds_h(&f, w, h) - 1), -1,
             "over what was found");
    host_num(dv_finds_ends(&f, w, h), 1, "all of it in view");
    strcpy(f.button, "Sign in to look for more");
    host_num(dv_finds_at(&f, w, h, 5, h - dv_finds_h(&f, w, h)),
             DV_FINDS_BUTTON, "the bot's button");
    dv_finds_paint(c, &f, x, y, w, h);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-finds.png");
    f.button[0] = '\0';
    f.gallery = 1;
    f.count = 40;
    cols = w / 120;
    host_num(dv_finds_ends(&f, w, h), 0, "there are more under them");
    dv_finds_step(&f, w, h, 1, 0);
    dv_finds_step(&f, w, h, 0, 1);
    host_num(f.on, cols + 1, "one to the right and one down");
    dv_finds_step(&f, w, h, 0, 99);
    host_num(f.on, 39, "no further than the last");
    host_num(dv_finds_at(&f, w, h, w - 1, h - 1), 39, "beside the last");
    host_num(dv_finds_ends(&f, w, h), 1, "the end of them");
    dv_finds_step(&f, w, h, -99, 0);
    host_num(f.top, 0, "back at the top");
    host_num(dv_finds_scroll(&f, w, h, -1), 0, "no higher");
    host_num(dv_finds_scroll(&f, w, h, 1), 1, "a row down");
    f.on = cols + 1;
    dv_finds_paint(c, &f, x, y, w, h);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-finds2.png");
}

/* The people of an "@": the keys go round them with the row in view. */
static void host_people(dv_canvas *c, int x, int y, int w, int h)
{
    static const char *said[] = {
        "Anna Verdi @annaverdi", "@solo_nome_utente", "Bruno",
        "Un nome molto lungo che non ci sta di certo @conunnomelungo",
        "Carla @ casa @carla", "Dino", "Elena Rossi @elena"};
    static dv_people p;
    int k;

    for (k = 0; k < 7; ++k) {
        dv_people_set(&p, k, said[k], 0UL, 0UL, k);
    }
    host_cards();
    p.count = 7;
    host_num(strcmp(p.row[0].name, "Anna Verdi"), 0, "a person's name");
    host_num(strcmp(p.row[0].user, "@annaverdi"), 0, "a person's username");
    host_num(strcmp(p.row[0].initials, "AV"), 0, "a person's initials");
    host_num(p.row[1].name[0], 0, "no name");
    host_num(strcmp(p.row[1].initials, "s"), 0, "a username's initial");
    host_num(p.row[2].user[0], 0, "no username");
    host_num(strcmp(p.row[4].name, "Carla @ casa"), 0, "a name with an @");
    for (k = 0; k < 9; ++k) {
        host_num(p.on, k % 7, "the person the keys are on");
        host_num(p.on >= p.top &&
                     p.on < p.top + dv_people_h(&p, h) / DV_PEOPLE_ROW,
                 1, "that person in view");
        dv_people_step(&p, h, 1);
    }
    dv_people_step(&p, h, -3);
    host_num(p.on, 6, "back round the top");
    host_num(dv_people_at(&p, w, h, 5, h - 1), 6, "the last row");
    host_num(dv_people_at(&p, w, h, 5, h - dv_people_h(&p, h) - 1), -1,
             "over the list");
    (void)dv_people_scroll(&p, h, -9);
    p.on = 1;
    dv_people_paint(c, &p, x, y, w, h);
    {
        static const struct {
            const char *text;
            int n;
            int at;
        } word[] = {{":ab", 2, 0},     {"so :gatto", 5, 3}, {":a", -1, 0},
                    {"http:ab", -1, 0}, {"12:ab", -1, 0},    {"(:ab", 2, 1},
                    {":)", -1, 0},      {"ab", -1, 0}};
        int at;

        for (k = 0; k < (int)(sizeof(word) / sizeof(word[0])); ++k) {
            at = 0;
            host_num(dv_people_smile(word[k].text, (int)strlen(word[k].text),
                                     &at),
                     word[k].n, "a word for an emoji");
            host_num(at, word[k].at, "where it begins");
        }
        (void)remove("build/hashtags.txt");
        hashes_load("build/hashtags.txt");
        hashes_note("#1985 #amiga, x#no (#MorphOS) #a_b/#c # #amiga");
        host_num(hashes_typed("so #am", 6, &at), 2, "a hashtag's letters");
        host_num(at, 3, "where its sign is");
        host_num(hashes_typed("so #am", 5, &at), -1, "in the middle of one");
        host_num(hashes_typed("a#am", 4, &at), -1, "a sign in a word");
        host_num(hashes_typed("#", 1, &at), 0, "the sign alone");
        memset(&p, 0, sizeof(p));
        hashes_load("build/hashtags.txt");
        p.count = hashes_rows(&p, "");
        host_num(p.count, 3, "the hashtags kept");
        host_num(strcmp(p.row[0].name, "#amiga"), 0, "the last one first");
        host_num(hashes_rows(&p, "amiga"), 0, "it is all there");
        p.count = hashes_rows(&p, "");
        p.plain = p.tags = 1;
        p.on = -1;
        dv_people_step(&p, h, 1);
        host_num(p.on, 0, "down to the first");
        host_num(dv_people_drop_at(&p, w, w - 20), 1, "its x");
        dv_people_paint(c, &p, x, y, w, h);
        host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-hashtags.png");
        hashes_drop("#amiga");
        host_num(hashes_rows(&p, ""), 2, "one less");
        (void)remove("build/hashtags.txt");
        memset(&p, 0, sizeof(p));
        p.strip = 1;
        p.count = dv_people_strip(w);
        p.count = p.count > 9 ? 9 : p.count;
        for (k = 0; k < p.count; ++k) {
            (void)tg_gui_emoji_encode((unsigned long)k * 7UL, p.row[k].name);
        }
        dv_people_step(&p, h, -1);
        host_num(p.on, p.count - 1, "back round the strip");
        dv_people_step(&p, h, 3);
        host_num(dv_people_h(&p, h), DV_PEOPLE_ROW, "the strip's height");
        host_num(dv_people_at(&p, w, h, 8 + 2 * DV_PEOPLE_ROW + 5, h - 5), 2,
                 "the third emoji");
        host_num(dv_people_at(&p, w, h, w - 1, h - 5), -1, "past the last");
        dv_people_paint(c, &p, x, y, w, h);
        host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-smiles.png");
    }
}

/* The composer with a long text, the emoji panel, the box of files. */
static void host_send(dv_canvas *c, tg_gui_state *s, int x, int w, int h)
{
    static dv_compose v;
    static const unsigned short recent[] = {4, 9, 30, 77};
    static const dv_send_file files[] = {{"Amigram-1.0-MorphOS.lha", 812345UL},
                                         {"Leggimi.txt", 812UL},
                                         {"schermata.png", 3355443UL}};
    static dv_tray t;
    dv_send b;
    compose u;
    char pair[3];
    int lines;
    int lh = c->height[DV_FONT_TEXT];
    int ch;
    int px;
    int py;
    int pw;
    int ph;
    int over;

    memset(&u, 0, sizeof(u));
    (void)tg_gui_emoji_encode(9UL, pair);
    pair[2] = '\0';
    strcpy(s->input, "A long message that goes on by itself to the next line "
                     "of the composer, as in Telegram Desktop ");
    strcat(s->input, pair);
    strcat(s->input, "\nand one of its own.");
    lines = dv_compose_layout(c, &v, s->input, w - 138);
    ch = DV_COMPOSE_H + (lines - 1) * lh;
    host_clip(c, x, h - ch, w, ch);
    c->fill(c, x, h - ch, w, ch, DV_C_BG);
    dv_icon(c, DV_ICON_CLIP, x + 12, h - 34, DV_C_ICON);
    dv_icon(c, DV_ICON_SMILE, x + w - 76, h - 34, DV_C_ICON);
    dv_icon(c, DV_ICON_SEND, x + w - 36, h - 35, DV_C_ACTIVE);
    dv_compose_paint(c, &v, s->input, "", x + 47,
                     h - ch + (DV_COMPOSE_H - lh) / 2, 7UL, 70UL, 70L);
    host_clip(c, x, h - ch - DV_BAR_H, w, DV_BAR_H);
    dv_bar_paint(c, DV_ICON_FILE, "Amigram-1.0-MorphOS.lha", "42%  310 KB/s",
                 x, h - ch - DV_BAR_H, w, 0);
    dv_bar_done(c, 42, x, h - ch - DV_BAR_H, w);
    memset(&t, 0, sizeof(t));
    t.name[0] = "Emoji";
    t.name[1] = "Stickers";
    t.name[2] = "GIFs";
    t.emoji.recent = recent;
    t.emoji.recents = 4;
    t.emoji.title[0] = "Recently used";
    t.emoji.title[1] = "Smileys and people";
    for (over = 2; over < DV_EMOJI_PARTS; ++over) {
        t.emoji.title[over] = "Another kind";
    }
    t.emoji.over = 5;
    t.over = 5;
    t.hint = "Search";
    h -= ch + DV_BAR_H;
    host_clip(c, x, 0, w, h);
    (void)dv_tray_box(w, h, &px, &py, &pw, &ph);
    host_tray(c, &t, x + px, py, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-emoji.png");
    host_tones(c, &t, x + px, py, pw, ph);
    host_clip(c, x, 0, w, h);
    for (lines = 0; lines < 23; ++lines) {
        t.cell[lines].w = t.cell[lines].h = lines == 7 ? 0 : 128;
        strcpy(t.cell[lines].label, ":)");
    }
    t.cells = 23;
    t.sets = 13; /* as many as there is room for beside the gear */
    t.set = 2;
    t.icon[2] = t.cell[0];
    for (lines = 1; lines <= 14; ++lines) {
        strcpy(t.icon[lines].label, "Ho");
    }
    strcpy(t.title, "Hot Cherry");
    t.tab = DV_TRAY_STICKERS;
    host_clip(c, x, 0, w, h);
    host_tray(c, &t, x + px, py, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-tray.png");
    t.add = "Add stickers"; /* one met in a chat */
    t.set = TG_GUI_STICKER_TAB_SEEN;
    dv_tray_strip_show(&t, pw);
    host_num(t.first, 0, "a set met in a chat is not in the strip");
    host_num(dv_tray_at(&t, pw, ph, pw - 40, 97), DV_TRAY_AT_ADD,
             "the words that add a set");
    host_num(dv_tray_at(&t, pw, ph, 20, 97), -1, "its title is no button");
    host_clip(c, x, 0, w, h);
    host_tray(c, &t, x + px, py, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-set.png");
    t.add = 0;
    t.set = 2;
    t.tab = DV_TRAY_EMOJI;
    t.packs = 5;
    t.pack = 3;
    t.cell[4].inked = 1;
    for (lines = 1; lines <= t.packs; ++lines) {
        t.pack_icon[lines] = t.cell[lines == 2 ? 7 : lines];
    }
    host_clip(c, x, 0, w, h);
    host_tray(c, &t, x + px, py, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-pack.png");
    t.only = 1;
    host_num(dv_tray_at(&t, pw, ph, pw - 5, 5), DV_TRAY_AT_TAB,
             "no other tab when it is for a reaction");
    t.only = 0;
    dv_tray_strip_show(&t, pw);
    host_num(t.pack_first, 3, "the pack on show is in view");
    t.pack = -1;
    t.pack_first = 0;
    dv_tray_strip_show(&t, pw);
    host_num(t.pack_first, 0, "a topic's icons are not in the strip");
    host_num(dv_tray_at(&t, pw, ph, 20, 120), 0, "the first of them");
    t.pack = 0;
    t.pack_first = 0;
    t.tab = DV_TRAY_GIFS;
    t.cells = 8;
    host_clip(c, x, 0, w, h);
    host_tray(c, &t, x + px, py, pw, ph);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-gifs.png");
    host_tray_find(c, &t, x + px, py, pw, ph);
    host_clip(c, x, 0, w, h);
    host_people(c, x, 0, w, h - ch);
    host_finds(c, x, 0, w, h - ch);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-people.png");
    memset(&b, 0, sizeof(b));
    b.title = "Send files";
    b.file = files;
    b.count = 3;
    b.compress = "Compress the images";
    b.on = 1;
    b.group = "Group the files";
    b.group_on = 1;
    b.cover = "Hide until clicked";
    b.over = "Caption over the picture";
    b.over_on = 1;
    b.timer = "Destroys itself: View once";
    b.timer_on = 1;
    b.remove = 1;
    b.cancel = "Cancel";
    b.go = "Send";
    ch = dv_send_top_h(&b);
    host_num(dv_send_foot(&b), 5 * DV_SEND_SWITCH_H, "five switches");
    host_num(dv_send_top_at(&b, DV_SEND_W, ch, 60, ch - 1, 0), DV_SEND_TIMER,
             "the last switch");
    host_num(dv_send_top_at(&b, DV_SEND_W, ch, 60, ch - DV_SEND_SWITCH_H - 1,
                            0),
             DV_SEND_OVER, "the one before");
    host_num(dv_send_top_at(&b, DV_SEND_W, ch, DV_SEND_W - DV_SEND_PAD - 10,
                            DV_SEND_TITLE_H + DV_SEND_ROW_H + 9, 0),
             DV_SEND_REMOVE + 1, "the second file's cross");
    host_num(dv_send_top_at(&b, DV_SEND_W, ch, 60, DV_SEND_TITLE_H + 9, 0), 0,
             "a file's name");
    host_clip(c, 60, 60, DV_SEND_W, ch + 50 + DV_SEND_BUTTONS_H);
    dv_send_top_paint(c, &b, 60, 60, DV_SEND_W, ch, 0);
    dv_compose_layout(c, &v, "", DV_SEND_W - 2 * DV_SEND_PAD);
    c->fill(c, 60, 60 + ch, DV_SEND_W, 50, DV_C_BG);
    dv_compose_paint(c, &v, "", "Add a caption...", 60 + DV_SEND_PAD,
                     60 + ch + (DV_COMPOSE_H - lh) / 2, 0UL, 0UL, 0L);
    c->fill(c, 60 + DV_SEND_PAD, 60 + ch + 44, DV_SEND_W - 2 * DV_SEND_PAD, 2,
            DV_C_ACTIVE);
    for (over = DV_SEND_W; over > 0; --over) { /* the right button's place */
        if (dv_send_buttons_at(c, &b, DV_SEND_W, over, 20) == DV_SEND_GO) {
            break;
        }
    }
    host_num(over > 0, 1, "the button to send");
    dv_send_buttons_paint(c, &b, 60, 60 + ch + 50, DV_SEND_W, DV_SEND_GO);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-send.png");
    s->input[0] = '\0';
}

/* Where a video and what plays it are, and what a click there does. */
static void host_cine(void)
{
    dv_cine v;

    memset(&v, 0, sizeof(v));
    v.film_w = 848;
    v.film_h = 480;
    v.length = 8000UL;
    v.now = 4000UL;
    v.volume = 60;
    dv_cine_place(&v, 1920, 1080);
    host_num(v.at.w == 848 && v.at.h == 480, 1, "a video as large as it is");
    host_num(v.bar.y > v.at.y + v.at.h, 1, "its box is under it");
    host_num(dv_cine_at(&v, 1920, 1080, 960, 500), DV_CINE_HOLD, "held");
    host_num(dv_cine_at(&v, 1920, 1080, 20, 500), DV_CINE_CLOSE, "beside it");
    host_num(dv_cine_at(&v, 1920, 1080, 1900, 20), DV_CINE_CLOSE, "the cross");
    host_num(dv_cine_at(&v, 1920, 1080, v.bar.x + v.bar.w / 2,
                        v.bar.y + 20),
             DV_CINE_LINE, "its time");
    host_num(dv_cine_when(&v, 0) == 0UL && dv_cine_when(&v, 1900) == 8000UL,
             1, "from its beginning to its end");
    host_num(dv_cine_part(&v) > 0, 1, "half of its line");
    host_num(dv_cine_at(&v, 1920, 1080, v.bar.x + v.bar.w - 110,
                        v.bar.y + 20),
             DV_CINE_SOUND, "its speaker");
    host_num(dv_cine_at(&v, 1920, 1080, v.bar.x + v.bar.w - 40,
                        v.bar.y + 20),
             DV_CINE_LOUD, "how loud");
    host_num(dv_cine_loud(&v, 0), 0, "silence");
    host_num(dv_cine_loud(&v, 1900), 100, "all of it");
    v.next = 1;
    host_num(dv_cine_at(&v, 1920, 1080, 1890, 500), DV_CINE_NEXT, "next");
    host_num(dv_cine_at(&v, 1920, 1080, 20, 500), DV_CINE_CLOSE, "the first");
    v.film_w = 1080;
    v.film_h = 1920;
    dv_cine_place(&v, 800, 600);
    host_num(v.at.w < v.at.h && v.at.y >= 0 && v.at.y + v.at.h <= v.bar.y, 1,
             "a tall one fits");
}

/* A film's picture, 4 x 2: one colour, then turned, then half as large. */
static void host_film(void)
{
    static const unsigned char l[8] = {81, 81, 145, 145, 81, 81, 145, 145};
    static const unsigned char u[2] = {90, 54};
    static const unsigned char v[2] = {240, 34};
    unsigned char out[4 * 2 * 3];
    dv_yuv y;

    memset(&y, 0, sizeof(y));
    y.plane[0] = l;
    y.plane[1] = u;
    y.plane[2] = v;
    y.stride[0] = 4L;
    y.stride[1] = 2L;
    y.stride[2] = 2L;
    y.w = 4;
    y.h = 2;
    host_num(dv_film(out, 4, 2, &y), 1, "a picture of a film");
    host_num(out[0] > 250 && out[1] < 4 && out[2] < 4, 1, "its red");
    host_num(out[9] < 4 && out[10] > 250 && out[11] < 4, 1, "its green");
    y.turn = 90;
    (void)dv_film(out, 2, 4, &y);
    host_num(out[0] > 250 && out[21] < 4, 1, "turned, the left is on top");
    y.turn = 270;
    (void)dv_film(out, 2, 4, &y);
    host_num(out[0] < 4 && out[21] > 250, 1, "and at the bottom");
    y.turn = 180;
    (void)dv_film(out, 2, 1, &y);
    host_num(out[0] < 4 && out[3] > 250, 1, "upside down, half as large");
}

/* The pictures someone has had: pages joined, none twice, what is said of
   each. */
static void host_portraits(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    static dv_view v;
    static column col;
    portraits *p = portraits_new(5UL, "Anna Rossi");
    tg_mtproto_portrait *room = portraits_room(p);
    int k;

    memset(room, 0, 3U * sizeof(*room));
    for (k = 0; k < 3; ++k) {
        room[k].photo.has_photo = 1;
        room[k].photo.id_lo = 900UL - (unsigned long)k;
        room[k].date = 1766600000UL;
    }
    host_num(portraits_took(p, 3, 4UL), 3, "the first page of pictures");
    host_num(p->ended, 0, "there are more");
    room = portraits_room(p);
    memset(room, 0, 2U * sizeof(*room));
    room[0].photo.id_lo = 898UL;
    room[1].photo.id_lo = 20UL;
    host_num(portraits_took(p, 2, 4UL), 1, "one of them is new");
    host_num(p->ended && p->total == 4UL && p->of[3].photo.id_lo == 20UL, 1,
             "that was the last");
    portraits_look(p, s, &v);
    host_num(v.next && !v.prev && v.plain, 1, "the newest one first");
    host_num(strstr(v.when, "Photo 1 of 4") != 0, 1, "which of how many");
    p->at = 3;
    portraits_look(p, s, &v);
    host_num(strcmp(v.when, "Photo 4 of 4"), 0, "the last has no date");
    host_num(portraits_beside(p, 1), -1, "and none after it");
    host_num(portraits_beside(p, -1), 2, "but one before");
    host_num(dv_view_at(&v, w, h, w - 20, h - 20), DV_VIEW_SAVE,
             "saving it, where a message is sent on");
    host_num(dv_view_at(&v, w, h, w - 70, h - 20), DV_VIEW_TURN,
             "and turning it beside that");
    host_num(dv_view_at(&v, w, h, w - 70, 20), DV_VIEW_COPY,
             "no message of it to go to");
    portraits_free(p);
    memset(&col, 0, sizeof(col));
    col.peer = 5UL;
    col.has_page = 1;
    col.page.photo = 1;
    column_rows(&col, s);
    (void)dv_info_layout(c, &col.info, DV_INFO_W);
    host_num(dv_info_id(&col.info, dv_info_at(&col.info, DV_INFO_W, 50, 50)),
             COLUMN_DO_FACE, "the page's picture");
    host_num(dv_info_at(&col.info, DV_INFO_W, 200, 50), -1,
             "not the name beside it");
}

/* A photo on the whole screen: sizes, places, and what each of them does. */
static void host_view(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    static dv_view v;
    static unsigned char sum[7 * 5 * 3];
    static unsigned char part[4 * 4 * 3];
    tg_gui_message *m = &s->messages[0];
    int k;
    int x;
    int y;

    s->message_count = 0;
    for (k = 0; k < 5; ++k) {
        m = host_part(s, "[Photo]", 0, 1UL, 1280UL, 800UL);
        v.part[k] = k;
    }
    strcpy(v.name, "Lallo");
    strcpy(v.when, "December 23, 10:02");
    strcpy(v.caption, "Cinque foto \034della fiera\034 di Bologna, le altre "
                      "domani su https://example.org appena le ho scelte");
    v.natural_w = 1280;
    v.natural_h = 800;
    v.rgb_w = 1280;
    v.rgb_h = 800;
    v.rgb = host_photo(c, m, 1280, 800);
    v.serial = 1;
    v.percent = 40;
    v.prev = 1;
    v.next = 1;
    v.parts = 5;
    v.part_at = 2;
    {
        unsigned char *own = (unsigned char *)malloc(1280U * 800U * 3U);

        memcpy(own, v.rgb, 1280U * 800U * 3U); /* the thumbs take its place */
        v.rgb = own;
        host_clip(c, 0, 0, w, h);
        dv_view_paint(c, &v, s, 0, 0, w, h, DV_VIEW_NEXT);
        host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-view.png");
        host_num(v.at.h, h - 96, "a photo over its album's strip");
        host_num(v.at.w * 800 / 1280 - v.at.h <= 1, 1, "its shape");
        host_num(dv_view_at(&v, w, h, w - 20, 20), DV_VIEW_CLOSE, "close");
        host_num(dv_view_at(&v, w, h, 20, h / 2), DV_VIEW_PREV, "previous");
        host_num(dv_view_at(&v, w, h, w - 20, h / 2), DV_VIEW_NEXT, "next");
        host_num(dv_view_at(&v, w, h, w - 20, h - 20), DV_VIEW_FORWARD,
                 "forward");
        host_num(dv_view_at(&v, w, h, w - 70, h - 20), DV_VIEW_SAVE, "save");
        host_num(dv_view_at(&v, w, h, w / 2, h / 2), DV_VIEW_PHOTO, "photo");
        host_num(dv_view_at(&v, w, h, -1, h / 2), 0, "outside");
        for (k = 0; k < v.parts; ++k) {
            host_num(dv_view_at(&v, w, h, v.cell[k].x + 2, v.cell[k].y + 2),
                     DV_VIEW_PART + k, "a part of the album");
            host_num(k == 0 || v.cell[k].x >= v.cell[k - 1].x +
                                                  v.cell[k - 1].w,
                     1, "parts beside each other");
        }
        host_num(v.cell[2].x + v.cell[2].w / 2, w / 2, "the middle one");
        v.film = 1;
        host_num(dv_view_at(&v, w, h, w / 2, h / 2), DV_VIEW_PLAY, "a video");
        v.film = 0;
        v.prev = 0;
        host_num(dv_view_at(&v, w, h, 20, h / 2), DV_VIEW_PHOTO, "the first");
        host_num(dv_view_moves(&v, w, h), 0, "all of it does not move");
        dv_view_zoom(&v, -1);
        host_num(v.zoom, 0, "not smaller than all of it");
        dv_view_zoom(&v, 1); /* its own size, larger than the screen */
        host_num(dv_view_moves(&v, w, h), 1, "its own size moves");
        v.pan_x = 99999;
        v.pan_y = -99999;
        v.percent = -1;
        dv_view_paint(c, &v, s, 0, 0, w, h, 0);
        host_num(v.pan_x, (1280 - w + 1) / 2, "not past its edge");
        host_num(v.pan_y, -((800 - h + 1) / 2), "nor the other");
        host_num(v.at.w == w && v.at.h == h, 1, "it fills the screen");
        host_num(memcmp(v.shown, own + (1280 - w) * 3, (size_t)w * 3U), 0,
                 "its corner, pixel by pixel");
        for (k = 0; k < 9; ++k) {
            dv_view_zoom(&v, 1);
        }
        host_num(v.zoom, DV_VIEW_ZOOM, "the largest");
        dv_view_paint(c, &v, s, 0, 0, w, h, 0);
        dv_view_zoom(&v, 0);
        host_num(v.pan_x == 0 && v.pan_y == 0, 1, "in the middle again");
        /* a small one by itself, in a narrow window */
        v.parts = 0;
        v.natural_w = 200;
        v.natural_h = 100;
        dv_view_paint(c, &v, s, 0, 0, 640, 400, 0);
        host_num(v.at.w == 200 && v.at.h == 100, 1, "no larger than it is");
        host_num(v.at.x == 220 && v.at.y == 150, 1, "in the middle");
        dv_view_zoom(&v, 1);
        dv_view_paint(c, &v, s, 0, 0, 640, 400, 0);
        host_num(v.at.w, 400, "twice as large");
        v.rgb = 0; /* nothing yet, no size either */
        v.natural_w = 0;
        ++v.serial;
        dv_view_paint(c, &v, s, 0, 0, 640, 400, 0);
        host_num(v.at.w, 0, "nothing to draw");
        free(own);
        free(v.shown);
        v.shown = 0;
    }
    /* a part of a picture is the same as that part of all of it */
    for (k = 0; k < (int)sizeof(sum); ++k) {
        sum[k] = (unsigned char)(k * 37);
    }
    for (k = 0; k < 2; ++k) {
        static unsigned char all[21 * 15 * 3];

        dv_picture_part(all, 21, 15, sum, 7, 5, 21, 15, 0, 0, k);
        dv_picture_part(part, 4, 4, sum, 7, 5, 21, 15, 9, 6, k);
        for (y = 0; y < 4; ++y) {
            for (x = 0; x < 12; ++x) {
                host_num(part[y * 12 + x], all[(y + 6) * 63 + 27 + x],
                         "a part of a picture");
            }
        }
        host_num(all[(1 * 21 + 1) * 3], sum[0], "a pixel's middle");
    }
    host_film();
    host_cine();
    host_num(tg_mp4_self_test(), 0, "the MP4 reader");
    host_clip(c, 0, 0, w, h);
}

static int host_wave(unsigned long message_id, unsigned char *bars, int count)
{
    int k;

    for (k = 0; k < count; ++k) {
        bars[k] = (unsigned char)((k * 7 + k * k / 5) % 32);
    }
    return message_id != 0UL;
}

static int host_day_asked; /* the pictures asked for, and at which sizes */
static int host_day_sizes;

static const unsigned char *host_day_picture(dv_canvas *c, unsigned long day,
                                             int size)
{
    ++host_day_asked;
    host_day_sizes += size;
    return day % 3UL != 0UL ? host_photo(c, 0, size, size) : 0;
}

/* The month: its days are where they are clicked, the time turns round, and
   only days that may be chosen can be. */
static void host_calendar(dv_canvas *c, int x, int y)
{
    dv_calendar m;
    unsigned long day;
    int year;
    int month;
    int mday;
    int px;
    int py;
    int seen;

    host_num((int)dv_date_day(1970, 1, 1), 1, "1 January 1970");
    host_num((int)dv_date_day(2026, 12, 24), 20812, "24 December 2026");
    for (day = 1UL; day < 60000UL; ++day) {
        dv_date_of(day, &year, &month, &mday);
        if (dv_date_day(year, month, mday) != day || mday < 1 ||
            mday > tg_gui_month_days(year, month)) {
            host_num((int)day, 0, "a day and back");
            break;
        }
    }
    memset(&m, 0, sizeof(m));
    m.title = "Send later";
    m.cancel = "Cancel";
    m.go = "Send";
    m.today = m.first = dv_date_day(2026, 12, 24);
    m.last = m.first + 365UL;
    m.timed = 1;
    m.hour = 23;
    m.minute = 58;
    dv_calendar_day(&m, m.first + 2UL);
    for (seen = 0, py = 0; py < dv_calendar_h(&m); ++py) {
        for (px = 0; px < DV_CAL_W; ++px) {
            int at = dv_calendar_at(c, &m, px, py);

            if (at > DV_CAL_DAY) {
                seen |= at - DV_CAL_DAY < 24 ? 256 : 0;
            } else if (at > 0) {
                seen |= 1 << (at - 1);
            }
        }
    }
    host_num(seen, 255, "what the calendar has to click");
    (void)dv_calendar_do(&m, DV_CAL_MINUTE_UP, 0);
    host_num(m.minute, 0, "the minutes after 58");
    (void)dv_calendar_do(&m, DV_CAL_MINUTE_DOWN, 0);
    host_num(m.minute, 55, "the minutes before 0");
    (void)dv_calendar_do(&m, DV_CAL_HOUR_UP, 0);
    host_num(m.hour, 0, "the hour after 23");
    dv_calendar_digit(&m, 2);
    dv_calendar_digit(&m, 9); /* no such hour */
    dv_calendar_digit(&m, 1);
    dv_calendar_digit(&m, 3);
    dv_calendar_digit(&m, 0);
    host_num(m.hour * 100 + m.minute, 2130, "a time typed");
    (void)dv_calendar_do(&m, DV_CAL_PREV, 0);
    host_num(m.month, 12, "no month before the first day's");
    dv_calendar_step(&m, 30);
    host_num(m.year * 100 + m.month, 202701, "the month after");
    dv_calendar_step(&m, -900);
    host_num(m.day == m.first, 1, "no day before the first");
    dv_calendar_day(&m, m.first + 2UL);
    host_clip(c, x, y, DV_CAL_W + 2, dv_calendar_h(&m) + 2);
    c->fill(c, x, y, DV_CAL_W + 2, dv_calendar_h(&m) + 2, DV_C_EDGE);
    dv_calendar_paint(c, &m, x + 1, y + 1, DV_CAL_DAY + 30);
    /* a chat's, with pictures: none is asked for a day that cannot be */
    x -= DV_CAL_W + 20;
    days_open(&m);
    host_num(m.picture == days_picture, 1, "the calendar's pictures");
    host_num(days_step(&m, stdout), 0, "no pictures without a session");
    host_num(days_picture(c, m.day, 34) == 0, 1, "nor a day's");
    days_close();
    m.title = "Go to a day";
    m.go = 0;
    m.timed = 0;
    m.first = dv_date_day(2013, 8, 14);
    m.last = m.today;
    m.picture = host_day_picture;
    dv_calendar_day(&m, m.today - 2UL);
    host_clip(c, x, y, DV_CAL_W + 2, dv_calendar_h(&m) + 2);
    c->fill(c, x, y, DV_CAL_W + 2, dv_calendar_h(&m) + 2, DV_C_EDGE);
    dv_calendar_paint(c, &m, x + 1, y + 1, DV_CAL_DAY + 9);
    host_num(host_day_asked, 24, "the days with a picture");
    host_num(host_day_sizes, 23 * 34 + 28, "the chosen one's is smaller");
}

/* Messages selected: the bar's three buttons, side by side, and the message
   whose stripe a click beside the bubbles is in. */
static void host_picks(dv_canvas *c, tg_gui_state *s, const dv_chat *v,
                       int x, int w, int h)
{
    int last = s->message_count - 1;
    int seen = 0;
    int was = 0;
    int row = -1;
    int k;

    tg_gui_pick_begin(s, last);
    host_num(tg_gui_pick_count(s), 1, "one message selected");
    dv_header_paint(c, s, x, 0, w, 0, DV_HEADER_DELETE);
    for (k = 0; k < w; ++k) {
        int at = dv_header_at(s, w, k);

        if (at != 0 && at != was) {
            host_num(at, DV_HEADER_FORWARD + seen, "a button of the bar");
            ++seen;
        }
        was = at;
    }
    host_num(seen, 3, "the bar's buttons");
    for (k = 0; k < h; ++k) {
        int at = dv_chat_row(v, s, h, 0, k);

        if (at < row || at < 0 || s->messages[at].is_system) {
            host_num(at, row, "the message beside a click");
            break;
        }
        row = at;
    }
    host_num(row, v->box[last].parts == 0 ? row : last, "the last message");
    tg_gui_pick_end(s);
}

/* No ARexx here: the settings switch its port. */
void tg_gui_rexx_open(void)
{
}

void tg_gui_rexx_close(void)
{
}

/* One row of each kind, and the ticks of the ones that end with ours. */
static int host_forums; /* the rows of forums are drawn as such */

static int host_forum(const tg_gui_chat *chat)
{
    return host_forums && chat->index != TG_GUI_SAVED_PEER_INDEX &&
           chat->index % 8UL == 0UL;
}

static int host_custom(unsigned long hi, unsigned long lo)
{
    return hi != 0UL || lo == 0UL ? -1
           : lo == 1UL            ? tg_gui_emoji_index_of(0x1f4e3UL)
                                  : tg_gui_emoji_index_of(0x1f3aeUL);
}

static int host_topic(unsigned long topic)
{
    return host_custom(0UL, topic % 3UL);
}

static int host_tagged; /* the rows show their folders */

static int host_tags(const tg_gui_chat *chat, tg_gui_folder_tag *out, int max)
{
    static const tg_gui_folder_tag tags[4] = {{5, "Amiga"},
                                              {3, "Citt\xc3\xa0"},
                                              {0, "Sviluppatori"},
                                              {2, "Quelli del gioved\xc3\xac"}};
    int n = host_tagged ? (int)(chat->index % 5UL) : 0;
    int k;

    n = n > max ? max : n;
    for (k = 0; k < n && out != 0; ++k) {
        out[k] = tags[k];
    }
    return n;
}

static int host_smalls = 0; /* a small picture in every row, some a video's */

static void host_look(const tg_gui_chat *chat, tg_gui_row_look *out)
{
    static const tg_gui_row_topic topics[4] = {
        {1UL, 0UL, 1, "General", 0UL, 0UL},
        {5UL, 0x6fb9f0UL, 1, "News", 0UL, 1UL},
        {9UL, 0xff93b2UL, 0, "Games", 0UL, 2UL},
        {12UL, 0x8eee98UL, 0, "Applications and more", 0UL, 0UL}};
    static const int what[8] = {TG_GUI_ROW_FORUM, TG_GUI_ROW_PERSON,
                                TG_GUI_ROW_CHANNEL, TG_GUI_ROW_PERSON,
                                TG_GUI_ROW_BOT, TG_GUI_ROW_GROUP,
                                TG_GUI_ROW_PERSON, TG_GUI_ROW_GROUP};
    unsigned long k = chat->index % 8UL;

    memset(out, 0, sizeof(*out));
    if (chat->index == TG_GUI_SAVED_PEER_INDEX) {
        return;
    }
    if (k == 0UL || k == 3UL || host_smalls) { /* a sunset */
        static unsigned char small[TG_GUI_ROW_SMALL * TG_GUI_ROW_SMALL * 3];
        int i;

        for (i = 0; i < TG_GUI_ROW_SMALL * TG_GUI_ROW_SMALL; ++i) {
            small[i * 3] = (unsigned char)(255 - i / 4);
            small[i * 3 + 1] = (unsigned char)(150 - i / 3);
            small[i * 3 + 2] = (unsigned char)(60 + i / 3);
        }
        out->small = small;
        out->small_film = host_smalls && (k == 1UL || k == 2UL);
    }
    out->what = what[k];
    out->topics = topics;
    out->topic_count = k == 0UL ? 4 : 0;
    out->topics_unread = 2;
    out->verified = k == 2UL || k == 4UL || k == 0UL;
    out->mention = k == 1UL || k == 2UL;
    out->sent = chat->draft || k == 2UL ? 0 : k == 0UL ? 2 : 1;
    out->when = (20809UL - (k > 2UL ? (k - 2UL) * 2UL : 0UL)) *
                TG_GUI_DAY_SECONDS;
}

/* Rows whose last message is a picture: with a name before it and without,
   one's own in a chat of two, a video's, the chosen row and the one under
   the pointer; a draft shows none. */
static void host_small_rows(dv_canvas *c, tg_gui_state *s, int h)
{
    static const char *const says[4] = {
        "Anna: Sunset from the balcony", "[Video 0:12, 3.1 MB]",
        "Giulia: [Video 0:40, 8 MB]", "still to be sent"};
    static tg_gui_chat keep[5];
    int k;

    memcpy(keep, s->chats, sizeof(keep));
    for (k = 0; k < 4; ++k) {
        strcpy(s->chats[k].preview, says[k]);
    }
    sprintf(s->chats[4].preview, "%.40s: [Photo]", TG_STR(MSG_S_YOU));
    host_smalls = 1;
    dv_list_paint(c, s, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h - DV_TOP_H, 0, 1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-smalls.png");
    host_smalls = 0;
    memcpy(s->chats, keep, sizeof(keep));
}

/* A forum's topics in the list, with the chats as pictures beside them. */
static void host_topics(dv_canvas *c, tg_gui_state *s, int h)
{
    static const char *const names[6] = {"General", "Software | Utils",
                                         "PPC and what runs on it", "Games",
                                         "AmigaOS 3.2.x", "Hardware"};
    static tg_chat_topic_row rows[6];
    static tg_gui_state beside;
    static tg_gui_state keep;
    int x = DV_RAIL_W + DV_BESIDE_W;
    int w = DV_LIST_W - DV_BESIDE_W + 40;
    int bad = 0;
    int k;

    memcpy(&keep, s, sizeof(keep));
    memcpy(&beside, s, sizeof(beside));
    memset(rows, 0, sizeof(rows));
    for (k = 0; k < 6; ++k) {
        rows[k].id = (unsigned long)(k * k + 1);
        rows[k].title = names[k];
        rows[k].color = k % 2 ? 0x6fb9f0UL : 0xff93b2UL;
        rows[k].unread = k == 2 ? 12UL : 0UL;
        rows[k].pinned = k < 2;
        rows[k].closed = k == 5;
        rows[k].last.text = "The last words written there, longer than it";
        rows[k].last.sender = "Anna";
    }
    tg_gui_driver_show_topics(s, rows, 6);
    s->selected_chat = 2;
    beside.selected_chat = 2;
    beside.chats[1].unread = 2;
    beside.chats[3].unread = 1234;
    beside.chats[4].muted = 1;
    beside.chats[4].unread = 77;
    host_num(dv_list_height(s), 6 * DV_ROW_H, "the way back has no row");
    for (k = 0; k < dv_list_height(s); ++k) {
        bad += dv_list_row_at(s, k) != 1 + k / DV_ROW_H;
    }
    host_num(bad, 0, "topics out of place");
    bad = 0;
    for (k = 0; k < dv_beside_height(&beside); ++k) {
        int first = dv_beside_height(&beside) - beside.chat_count * DV_ROW_H;

        bad += dv_beside_at(&beside, k) !=
               (k < first ? DV_BESIDE_ARCHIVE : (k - first) / DV_ROW_H);
    }
    host_num(bad, 0, "pictures out of place");
    host_num(dv_beside_at(&beside, dv_beside_height(&beside)), -1,
             "nothing under the last picture");
    host_num(dv_forum_at(w, 10) == DV_FORUM_BACK &&
                 dv_forum_at(w, 90) == DV_FORUM_NAME &&
                 dv_forum_at(w, w - 10) == DV_FORUM_DOTS &&
                 dv_forum_at(w, w) == 0,
             1, "what is over the topics");
    host_clip(c, DV_RAIL_W, 0, DV_BESIDE_W + w, h);
    dv_beside_top_paint(c, DV_ICON_SEARCH, DV_RAIL_W, 0, DV_BESIDE_W, 0);
    dv_beside_paint(c, &beside, DV_RAIL_W, DV_TOP_H, DV_BESIDE_W, h - DV_TOP_H,
                   0, -1);
    dv_forum_paint(c, "AmigaOS", "371 members", x, 0, w, 0);
    dv_list_paint(c, s, x, DV_TOP_H, w, h - DV_TOP_H, 0, 3);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-topics.png");
    memcpy(s, &keep, sizeof(keep));
}

static void host_name_look(int is_user, unsigned long id, int premium,
                           int color, unsigned long doc)
{
    tg_mtproto_name_look look;

    memset(&look, 0, sizeof(look));
    look.premium = premium;
    look.has_color = color >= 0;
    look.color = color >= 0 ? (unsigned long)color : 0UL;
    look.status_lo = doc;
    tg_mtproto_name_look_note(is_user, 0UL, id, &look);
}

static int host_own_count(void)
{
    int n = 0;

    while (tg_mtproto_own_emoji(n, 0, 0) != 0) {
        ++n;
    }
    return n;
}

/* A chat of made-up messages written to files, both ways: what is in them
   is read again. */
static int host_file_has(const char *path, const char *what)
{
    static char all[400000];
    FILE *f = fopen(path, "rb");
    size_t n;

    if (f == 0) {
        return 0;
    }
    n = fread(all, 1, sizeof(all) - 1U, f);
    all[n] = '\0';
    fclose(f);
    return strstr(all, what) != 0;
}

/* An admin deletes someone's message. */
static void host_moderate(dv_canvas *c)
{
    char all[96];
    char ban[96];
    dv_form f;
    int k;

    memset(&f, 0, sizeof(f));
    f.title = TG_STR(MSG_RQ_DELETE_MESSAGE);
    f.note = TG_STR(MSG_RQ_DELETE_THIS_MESSAGE_FOR_EVERYONE);
    tg_locale_format(all, sizeof(all), TG_STR(MSG_X_DELETE_ALL_FROM_S),
                     "Ada Lovelace");
    tg_locale_format(ban, sizeof(ban), TG_STR(MSG_X_BAN_S), "Ada Lovelace");
    f.check[0] = TG_STR(MSG_X_REPORT_SPAM);
    f.check[1] = all;
    f.check[2] = ban;
    f.on[1] = 1;
    f.checks = 3;
    f.cancel = TG_STR(MSG_W_CANCEL);
    f.go = TG_STR(MSG_G_DELETE);
    host_clip(c, 0, 0, 420, 320);
    c->fill(c, 0, 0, 420, 320, DV_C_MUTED);
    k = dv_form_top_h(c, &f, DV_SEND_W);
    dv_form_top_paint(c, &f, 20, 20, DV_SEND_W, k);
    dv_form_foot_paint(c, &f, 20, 20 + k, DV_SEND_W, 0);
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60,
                             8 + 2 * DV_SEND_SWITCH_H + 5),
             DV_FORM_CHECK + 2, "the ban");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-moderate.png");
}

static void host_export(dv_canvas *c)
{
    static const char *const dirs[2] = {"build/preview-export-html",
                                        "build/preview-export-json"};
    static export_book book;
    static tg_mtproto_message_text m;
    static tg_gui_export_names who;
    static tg_gui_export_chat chat;
    char path[80];
    char name[64];
    dv_form f;
    int json;
    int k;

    memset(&f, 0, sizeof(f));
    f.title = TG_STR(MSG_M_EXPORT);
    f.pick = TG_STR(MSG_M_EXPORT_FORMAT);
    f.picked = TG_STR(MSG_M_EXPORT_JSON);
    f.check[0] = TG_STR(MSG_W_R_PHOTOS);
    f.check[1] = TG_STR(MSG_W_R_VIDEOS);
    f.check[2] = TG_STR(MSG_W_KIND_VOICE);
    f.check[3] = TG_STR(MSG_W_R_FILES);
    f.on[0] = 1;
    f.checks = 4;
    f.cancel = TG_STR(MSG_W_CANCEL);
    f.go = TG_STR(MSG_W_SAVE);
    host_clip(c, 0, 0, 420, 380);
    c->fill(c, 0, 0, 420, 380, DV_C_MUTED);
    k = dv_form_top_h(c, &f, DV_SEND_W);
    dv_form_top_paint(c, &f, 20, 20, DV_SEND_W, k);
    dv_form_foot_paint(c, &f, 20, 20 + k, DV_SEND_W, 0);
    host_num(dv_form_foot_at(c, &f, DV_SEND_W, 60, 8 + 4 * DV_SEND_SWITCH_H +
                                                      5),
             DV_FORM_CHECK + 3, "the last switch of an export");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-export.png");

    strcpy(chat.title, "Amici & \"Amighe\" <1985>");
    chat.kind = TG_GUI_EXPORT_SUPERGROUP;
    chat.constructor = TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR;
    chat.id_hi = 1UL;
    chat.id_lo = 5UL; /* 4294967301 */
    memset(&m, 0, sizeof(m));
    m.document.has_document = 1;
    m.document.kind = TG_MTPROTO_DOC_KIND_FILE;
    m.id = 77UL;
    strcpy(m.document.file_name,
           "A very long: name/of a \xc3\xa8 file indeed.tar.lha");
    export_file_name(&m, name, sizeof(name));
    host_num(strcmp(name, "files/77_A_very_long__name_of_a_.lha") == 0 ||
                 (puts(name), 0),
             1, "a file's safe name");
    host_num((long)strlen(strchr(name, '/') + 1), 30, "its length");
    for (json = 0; json < 2; ++json) {
        (void)mkdir(dirs[json], 0777);
        host_num(export_book_open(&book, &chat, dirs[json], json), 0,
                 "an export begun");
        for (k = 1; k <= 1003; ++k) {
            memset(&m, 0, sizeof(m));
            memset(&who, 0, sizeof(who));
            m.id = (unsigned long)k;
            m.date = 1800000000UL + (unsigned long)k * 600UL;
            strcpy(who.from, k % 2 ? "Anna <b>" : "Bruno \\ \"B\"");
            who.constructor = TG_MTPROTO_PEER_USER_CONSTRUCTOR;
            who.id_hi = k % 2 ? 2UL : 0UL;
            who.id_lo = 99UL;
            sprintf(m.text, "Message %d", k);
            name[0] = '\0';
            if (k == 1) {
                strcpy(m.text,
                       "Plain \034bold \035both\035\034, \036x < y\036 and "
                       "\030the site\030[1], \032hid\032 & \027u\027 "
                       "\037s\037 https://example.org/a?b=1&c=2.\n"
                       "\036c\031\nif (a < b) {\n}\036\n"
                       "\031[1] https://example.com/\"q\"");
            } else if (k == 2) {
                strcpy(m.text, "A caption\n[Photo]");
                m.added = 8UL;
                m.photo.has_photo = 1;
                m.photo.width = 640UL;
                m.photo.height = 480UL;
                m.photo.size = 5000UL;
                export_file_name(&m, name, sizeof(name));
            } else if (k == 3) {
                strcpy(m.text, "[File]");
                m.added = 6UL;
                m.document.has_document = 1;
                strcpy(m.document.file_name, "Read <me>.txt");
                strcpy(m.document.mime, "text/plain");
                m.document.size_hi = 1UL;
            } else if (k == 4) {
                strcpy(m.text, "[Place] 45.46, 9.19");
                m.added = 19UL;
            } else if (k == 5) {
                strcpy(m.text, "bad \xff\xc3 bytes \xf0\x9f\x98\x80 \001");
                m.is_forward = 1;
                strcpy(who.first, "Carla & co");
            } else if (k == 6) {
                m.service_action = 0x94bd38edUL;
                m.has_reply = 1;
                m.reply_to_msg_id = 5UL;
            } else if (k == 7) {
                strcpy(m.text, "click");
                strcpy(m.text, "\030click\030[1]\n\031[1] javascript:x()");
            } else if (k == 1002) {
                m.has_reply = 1;
                m.reply_to_msg_id = 3UL;
                strcpy(m.reply_quote, "Read <me>");
                m.edited = 1;
            }
            export_book_message(&book, &m, &who, name);
        }
        host_num(export_book_close(&book), 0, "an export ended");
    }
    host_num((long)book.count, 1003, "the messages of an export");
    sprintf(path, "%s/messages.html", dirs[0]);
    host_num(host_file_has(path, "<b>bold </b><b><i>both</i></b>, "
                                 "<code>x &lt; y</code> and "
                                 "<a href=\"https://example.com/&quot;q"),
             1, "an export's styles");
    host_num(host_file_has(path, "javascript"), 0, "a page that runs code");
    host_num(host_file_has(path, "messages2.html"), 1, "the next page");
    sprintf(path, "%s/messages2.html", dirs[0]);
    host_num(host_file_has(path, "messages.html#message3"), 1,
             "a reply to another page");
    sprintf(path, "%s/result.json", dirs[1]);
    host_num(host_file_has(path, "\"id\": 4294967301"), 1,
             "a chat's number of 64 bits");
    host_num(host_file_has(path, "\"date\": \"2027-01-15T"), 1,
             "the day of a message, from its seconds");
}

/* A question: every answer is where it is drawn, once, and stands for what
   requesters say; too long for a row, they are one under the other. */
/* The PNG reader: every filter, a picture in two parts, one with a table of
   colours, and ones cut short or made up. */
static void host_png_read(void)
{
    static const unsigned char four[165] = {
        0x89U, 0x50U, 0x4eU, 0x47U, 0x0dU, 0x0aU, 0x1aU, 0x0aU, 0x00U,
        0x00U, 0x00U, 0x0dU, 0x49U, 0x48U, 0x44U, 0x52U, 0x00U, 0x00U,
        0x00U, 0x04U, 0x00U, 0x00U, 0x00U, 0x05U, 0x08U, 0x06U, 0x00U,
        0x00U, 0x00U, 0x62U, 0xadU, 0x4dU, 0xdbU, 0x00U, 0x00U, 0x00U,
        0x14U, 0x49U, 0x44U, 0x41U, 0x54U, 0x78U, 0xdaU, 0x01U, 0x55U,
        0x00U, 0xaaU, 0xffU, 0x00U, 0x82U, 0xb7U, 0x0eU, 0x80U, 0xeeU,
        0x7fU, 0x1aU, 0xffU, 0x50U, 0x39U, 0xbeU, 0xffU, 0x56U, 0x30U,
        0xcfU, 0x61U, 0x00U, 0x00U, 0x00U, 0x4cU, 0x49U, 0x44U, 0x41U,
        0x54U, 0xf0U, 0x7eU, 0xc2U, 0xffU, 0x01U, 0x34U, 0x7fU, 0x06U,
        0x80U, 0x3aU, 0x51U, 0x89U, 0x7fU, 0xefU, 0xf7U, 0xc2U, 0x00U,
        0xc7U, 0x80U, 0x92U, 0x00U, 0x02U, 0x0cU, 0xc4U, 0xfaU, 0x00U,
        0x94U, 0x9bU, 0xdfU, 0x00U, 0xf7U, 0x8eU, 0x43U, 0x00U, 0x7cU,
        0x1eU, 0x85U, 0x00U, 0x03U, 0x3dU, 0x43U, 0xc4U, 0x40U, 0x69U,
        0xa4U, 0x1fU, 0x40U, 0x5eU, 0x24U, 0xa4U, 0x00U, 0xcdU, 0xc5U,
        0x50U, 0x00U, 0x04U, 0x3dU, 0x9dU, 0xe9U, 0x00U, 0x87U, 0x9dU,
        0x08U, 0x00U, 0x04U, 0x58U, 0x57U, 0x00U, 0xd7U, 0x00U, 0x48U,
        0x00U, 0x80U, 0x19U, 0x22U, 0x92U, 0x2bU, 0xa4U, 0xcbU, 0xcfU,
        0x00U, 0x00U, 0x00U, 0x00U, 0x49U, 0x45U, 0x4eU, 0x44U, 0xaeU,
        0x42U, 0x60U, 0x82U};
    static const unsigned char want[60] = {
        0xc0U, 0xdaU, 0x86U, 0xeeU, 0x7fU, 0x1aU, 0x50U, 0x39U, 0xbeU,
        0xf0U, 0x7eU, 0xc2U, 0x99U, 0xbeU, 0x82U, 0x6eU, 0xd0U, 0x8fU,
        0x5dU, 0xc7U, 0x51U, 0x24U, 0x47U, 0xe3U, 0x9fU, 0xa0U, 0x7fU,
        0x02U, 0x6bU, 0x6eU, 0x54U, 0x55U, 0x94U, 0xa0U, 0x65U, 0x68U,
        0xadU, 0xb1U, 0xe1U, 0x98U, 0x0bU, 0xb8U, 0xd4U, 0x54U, 0x4aU,
        0x87U, 0x21U, 0xa9U, 0xccU, 0x7fU, 0xd5U, 0x21U, 0x9eU, 0xb5U,
        0x9cU, 0xf6U, 0xa1U, 0x5eU, 0xf6U, 0xf1U};
    static const unsigned char table[118] = {
        0x89U, 0x50U, 0x4eU, 0x47U, 0x0dU, 0x0aU, 0x1aU, 0x0aU, 0x00U,
        0x00U, 0x00U, 0x0dU, 0x49U, 0x48U, 0x44U, 0x52U, 0x00U, 0x00U,
        0x00U, 0x04U, 0x00U, 0x00U, 0x00U, 0x05U, 0x08U, 0x03U, 0x00U,
        0x00U, 0x00U, 0x55U, 0x73U, 0xbdU, 0xe9U, 0x00U, 0x00U, 0x00U,
        0x09U, 0x50U, 0x4cU, 0x54U, 0x45U, 0x01U, 0x02U, 0x03U, 0x28U,
        0x32U, 0x3cU, 0xc8U, 0xd2U, 0xdcU, 0xceU, 0xe1U, 0x35U, 0x5dU,
        0x00U, 0x00U, 0x00U, 0x14U, 0x49U, 0x44U, 0x41U, 0x54U, 0x78U,
        0xdaU, 0x63U, 0x60U, 0x60U, 0x64U, 0x62U, 0x60U, 0x64U, 0x64U,
        0xfcU, 0xc7U, 0xc8U, 0x04U, 0xc4U, 0x8cU, 0xccU, 0xffU, 0x81U,
        0x4cU, 0xc5U, 0x98U, 0x22U, 0x7aU, 0x00U, 0x00U, 0x00U, 0x08U,
        0x49U, 0x44U, 0x41U, 0x54U, 0x16U, 0x10U, 0x17U, 0x00U, 0x2fU,
        0xdcU, 0x05U, 0x10U, 0x31U, 0x93U, 0x5cU, 0xdbU, 0x00U, 0x00U,
        0x00U, 0x00U, 0x49U, 0x45U, 0x4eU, 0x44U, 0xaeU, 0x42U, 0x60U,
        0x82U};
    unsigned char cut[sizeof(four)];
    unsigned char *rgb;
    unsigned long n;
    int w = 0;
    int h = 0;
    int ok;

    rgb = png_rgb(four, sizeof(four), &w, &h);
    ok = rgb != 0 && w == 4 && h == 5 &&
         memcmp(rgb, want, sizeof(want)) == 0;
    free(rgb);
    rgb = png_rgb(table, sizeof(table), &w, &h);
    ok = ok && rgb != 0 && rgb[0] == 1U && rgb[3] == 40U && rgb[8] == 220U &&
         rgb[12] == 40U;
    free(rgb);
    for (n = 0UL; n < sizeof(four) - 12UL; ++n) {
        rgb = png_rgb(four, n, &w, &h);
        ok = ok && rgb == 0;
        free(rgb);
    }
    for (n = 8UL; n < sizeof(four); ++n) { /* only not to fall over */
        memcpy(cut, four, sizeof(four));
        cut[n] ^= 0x55U;
        free(png_rgb(cut, sizeof(cut), &w, &h));
    }
    if (!ok) {
        puts("preview: a PNG read wrong");
        host_failed = 1;
    }
}

/* "Support development", in a light theme and in a dark one. */
static void host_love(dv_canvas *c)
{
    static const char text[] =
        "Support my work on Patreon or GitHub Sponsors,\nor with a one-time "
        "tip on Ko-fi.\n\nContributions are voluntary; no subscription\nis "
        "required to use this software.\n\nwww.patreon.com/c/kaffeine1\n"
        "github.com/sponsors/kaffeine1\nko-fi.com/kaffeine1";
    dv_ask a;
    int k;

    dv_love_set(&a, "Support development", text,
                "Patreon|GitHub|Ko-fi|Close", "Open");
    host_num(strcmp(a.said[0], "Support my work on Patreon or GitHub "
                               "Sponsors, or with a one-time tip on Ko-fi."),
             0, "what the support window asks");
    host_num(strcmp(a.said[1], "Contributions are voluntary; no "
                               "subscription is required to use this "
                               "software."),
             0, "what it adds");
    for (k = 0; k < 4; ++k) {
        dv_cell at;

        dv_love_place(c, &a, k, &at);
        host_num(dv_ask_at(c, &a, at.x + 5, at.y + at.h / 2), k + 1,
                 "a card of the support window");
        host_num(dv_ask_said(&a, k + 1), k == 3 ? 0 : k + 1,
                 "the place it stands for");
    }
    host_num(dv_ask_at(c, &a, 200, 60), 0, "its head, not to be clicked");
    host_clip(c, 0, 0, 920, 520);
    c->fill(c, 0, 0, 920, 520, DV_C_MUTED);
    dv_ask_paint(c, &a, 10, 10, 2);
    dv_theme(getenv("DV_NIGHT") != 0 ? DV_DAY : DV_NIGHT);
    dv_ask_paint(c, &a, 470, 10, 0);
    dv_theme(getenv("DV_THEME") != 0 ? atoi(getenv("DV_THEME"))
                                     : getenv("DV_NIGHT") != 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-love.png");
}

/* "About", as it is and with a newer version out. */
static void host_about(dv_canvas *c)
{
    static char body[1400];
    dv_ask a;
    dv_cell at;
    int k;
    int high;

    dv_about_text(body, sizeof(body), TG_STR(MSG_ABOUT_BODY),
                  TG_STR(MSG_X_ABOUT_THANKS));
    host_num(strstr(body, "Carlo Spadoni") != 0, 0, "the other icons");
    host_num(strstr(body, "CIP") > strstr(body, "Enrico Vidale"), 1,
             "one more thanked");
    host_num(dv_about_set(&a, "Amigram", "beta", 0, "One\n\ntwo", "Open|OK"),
             0, "an unknown text, asked plainly");
    host_clip(c, 0, 0, 960, 640);
    c->fill(c, 0, 0, 960, 640, DV_C_MUTED);
    for (k = 0; k < 2; ++k) {
        int n;

        host_num(dv_about_set(&a, "Amigram for MorphOS",
                              "beta 0.95 (2026-12-26)",
                              k ? "Amigram 0.96 is out: you have 0.95." : 0,
                              body, k ? "Open|Update|OK" : "Open|OK"),
                 1, "the About text");
        host_num(dv_ask_said(&a, a.enter), k ? 2 : 0,
                 "what Return does in About");
        for (n = 0; n < a.count; ++n) {
            dv_about_place(c, &a, n, &at);
            host_num(dv_ask_at(c, &a, at.x + 5, at.y + at.h / 2), n + 1,
                     "a button of About");
        }
        high = dv_ask_h(c, &a);
        if (getenv("DV_TALL") != 0) {
            printf("about %d\n", high);
        }
        host_num(high < 728, 1, "About on a screen 768 high");
        /* the head of one, the foot of the other */
        dv_ask_paint(c, &a, k ? 436 : -90, k ? 630 - high : 10, k ? 2 : 0);
        dv_theme(getenv("DV_NIGHT") != 0 ? DV_DAY : DV_NIGHT);
    }
    dv_theme(getenv("DV_THEME") != 0 ? atoi(getenv("DV_THEME"))
                                     : getenv("DV_NIGHT") != 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-about.png");
}

static void host_ask(dv_canvas *c)
{
    static const char *const answers[4] = {
        "Delete|Cancel", "OK", "A day|A week|A month|Cancel",
        "Restrict them for a whole day|Restrict them for a week|Cancel"};
    static const int said[4][4] = {
        {1, 0, 0, 0}, {1, 0, 0, 0}, {1, 2, 3, 0}, {1, 2, 0, 0}};
    int y = 10;
    int k;

    host_clip(c, 0, 0, 420, 700);
    c->fill(c, 0, 0, 420, 700, DV_C_MUTED);
    for (k = 0; k < 4; ++k) {
        dv_ask a;
        int seen = 0;
        int last = 0;
        int n;
        int px;
        int py;

        dv_ask_set(&a, "Amiga Lovers",
                   k == 1 ? "Done."
                          : "Delete this chat with all its messages? This "
                            "cannot be undone.",
                   answers[k], k == 0);
        for (py = 0; py < dv_ask_h(c, &a); py += 4) {
            for (px = 0; px < a.w; px += 4) {
                n = dv_ask_at(c, &a, px, py);
                seen |= n > 0 ? 1 << n : 0;
                last = n > last ? n : last;
            }
        }
        host_num(seen, (2 << a.count) - 2, "answers that can be clicked");
        host_num(last, a.count, "how many answers");
        for (n = 1; n <= a.count; ++n) {
            host_num(dv_ask_said(&a, n), said[k][n - 1],
                     "what an answer stands for");
        }
        host_num(dv_ask_said(&a, 0), 0, "no answer");
        dv_ask_paint(c, &a, 20, y, 1);
        y += dv_ask_h(c, &a) + 10;
    }
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-ask.png");
    host_love(c);
    host_about(c);
}

/* Made-up statistics: each kind of graph, one that is still to come, and
   what is under the pointer. */
static void host_graph(stats_page *p, int which, const char *type,
                       const char *more, int lines, int rows, long base)
{
    static char json[60000];
    char *to = json;
    int k;
    int i;

    to += sprintf(to, "{\"columns\":[[\"x\"");
    for (i = 0; i < rows; ++i) {
        to += rows == 24
                  ? sprintf(to, ",%d", i)
                  : sprintf(to, ",%lu000",
                            1766448000UL + (unsigned long)i * 86400UL);
    }
    for (k = 0; k < lines; ++k) {
        to += sprintf(to, "],[\"y%d\"", k);
        for (i = 0; i < rows; ++i) {
            to += sprintf(to, ",%ld",
                          base / (k + 1) + base / 9 * ((i * 7 + k * 5) % 11) /
                                               (k + 2) +
                              base / 40 * i);
        }
    }
    to += sprintf(to, "]],\"types\":{\"x\":\"x\"");
    for (k = 0; k < lines; ++k) {
        to += sprintf(to, ",\"y%d\":\"%s\"", k, type);
    }
    to += sprintf(to, "},\"names\":{\"y0\":\"Joined\",\"y1\":\"Left\","
                      "\"y2\":\"Espa\\u00f1ol\",\"y3\":\"Search\","
                      "\"y4\":\"\\ud83d\\udc4d\"},\"colors\":{\"y0\":"
                      "\"BLUE#3896E8\",\"y1\":\"RED#E05356\",\"y2\":"
                      "\"GREEN#58A65C\",\"y3\":\"YELLOW#E9B73A\",\"y4\":"
                      "\"PURPLE#9F79E8\"}%s}",
                  more);
    stats_told_graph(p, which, TG_MTPROTO_GRAPH_JSON, json,
                     (unsigned long)(to - json));
    host_num(p->graph[which].c.rows, rows, "the rows of a graph");
}

static void host_article(dv_canvas *c, int w, int h)
{
    static article_page p;
    static tg_mtproto_photo_meta photo;
    tg_mtproto_article_sink s;
    char url[DV_URL_MAX];
    int x;
    int y;
    int k;

    article_open(&p, 1UL, "https://telegra.ph/Amiga-12-24", "Instant View");
    host_clip(c, 0, 0, w, h);
    (void)article_layout(c, &p, w);
    article_paint(c, &p, 0, 0, w, h, 0); /* on its way */
    article_sink(&p, &s);
    s.piece(s.data, TG_MTPROTO_ARTICLE_TITLE, "Forty years of a computer", 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_AUTHOR, "Ada", 1766448000UL);
    s.picture(s.data, 0UL, 77UL, 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_CAPTION, "A desk in 1985", 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_TEXT,
            "It could \034play music\034, draw and speak at the same time, "
            "when others \035could only beep\035. More about it is on "
            "\030this page\030[1], and people still write programs for it "
            "every day.\n\031[1] https://amigaos.net/", 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_HEAD, "What it had inside", 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_QUOTE,
            "Only Amiga makes it possible.", 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_CODE,
            "\036MOVE.L 4.W,A6\nJSR -132(A6)\036", 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_LINE, "", 0);
    s.piece(s.data, TG_MTPROTO_ARTICLE_TEXT, "\267 A first thing\n"
            "\267 A second one", 0);
    memset(&photo, 0, sizeof(photo));
    photo.has_photo = 1;
    photo.id_lo = 77UL;
    photo.width = 800UL;
    photo.height = 300UL;
    s.photo(s.data, &photo);
    p.state = ARTICLE_HERE;
    k = article_layout(c, &p, w);
    host_num(k > 500 && p.count == 10, 1, "the article's height");
    host_num(p.piece[2].photo != 0 && p.piece[2].h > 100, 1,
             "the article's picture");
    article_paint(c, &p, 0, 0, w, h, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-article.png");
    k = 0;
    for (y = p.piece[4].y; y < p.piece[4].y + p.piece[4].h && k == 0; y += 4) {
        for (x = 0; x < w && k == 0; x += 6) {
            k = article_at(c, &p, w, x, y, url);
        }
    }
    host_num(k != 0 && strcmp(url, "https://amigaos.net/") == 0, 1,
             "a link of the article");
    for (k = 0, y = p.piece[4].y; y < p.piece[4].y + p.piece[4].h; ++y) {
        int there = 0;

        for (x = 0; x < w; x += 6) {
            there |= article_at(c, &p, w, x, y, url);
        }
        k += there;
    }
    host_num(k, c->height[DV_FONT_TEXT], "it is in one line only");
    host_num(article_at(c, &p, w, w / 2, p.piece[0].y + 4, url), 0,
             "no link in its title");
    article_close(&p);
    host_num(p.count, 0, "the article is closed");
}

static void host_stats(dv_canvas *c, int w, int h)
{
    static stats_page p;
    int over;
    int k;

    stats_open(&p, 1UL, 0UL, "Amiga News");
    host_clip(c, 0, 0, w, h);
    (void)stats_layout(c, &p, w);
    stats_paint(c, &p, 0, 0, w, h, 0); /* on its way */
    p.state = STATS_HERE;
    p.period[0] = 1766448000UL;
    p.period[1] = 1769040000UL;
    stats_told_value(&p, 0, 0, 12345.0, 12001.0);
    stats_told_value(&p, 1, 0, 830.0, 1250.0);
    stats_told_value(&p, 2, 0, 2.5, 2.5);
    stats_told_value(&p, 7, 1, 5432.0, 12345.0);
    host_graph(&p, 0, "line", "", 1, 60, 12000L);
    host_graph(&p, 1, "line", "", 2, 30, 300L);
    host_graph(&p, 4, "line", ",\"y_scaled\":true", 2, 30, 90000L);
    host_graph(&p, 6, "bar", ",\"stacked\":true", 5, 30, 40L);
    host_graph(&p, 8, "area", ",\"stacked\":true,\"percentage\":true", 5,
               30, 900L);
    host_graph(&p, 3, "step", "", 2, 24, 5000L);
    stats_told_graph(&p, 9, TG_MTPROTO_GRAPH_LATER, "token", 5UL);
    host_num(stats_waits(&p), 9, "the graph that comes later");
    k = stats_layout(c, &p, w);
    host_num(k > 6 * 250, 1, "the page's height");
    stats_paint(c, &p, 0, 0, w, h, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-stats1.png");
    /* the pointer in the second graph, which stands at the page's middle */
    over = p.graph[6].y;
    host_num(stats_move(c, &p, w / 2, over + 100), 1, "a row is under it");
    host_num(p.over == 6 && p.row >= 13 && p.row <= 17, 1, "which row");
    host_num(stats_move(c, &p, w / 2, over + 100), 0, "the same row");
    stats_paint(c, &p, 0, 0, w, h, over - 20);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-stats2.png");
    over = p.graph[8].y;
    k = p.graph[8].legend_y + 5;
    host_num(stats_press(c, &p, w / 2 - (w - 48 > 760 ? 760 : w - 48) / 2 +
                                    46 + 20, k),
             1, "a line's button");
    host_num(p.graph[8].c.line[0].off, 1, "its line hidden");
    (void)stats_move(c, &p, w - 150, over + 100);
    stats_paint(c, &p, 0, 0, w, h, over - 20);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-stats3.png");
    over = p.graph[3].y;
    (void)stats_move(c, &p, w / 2, over + 100);
    stats_paint(c, &p, 0, 0, w, h, over - 20);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-stats4.png");
    host_num(stats_move(c, &p, -1, 0), 1, "the pointer left");
    stats_close(&p);
    host_num(stats_self_test(), 0, "the graphs' self-test");
}

/* What goes with a name, everywhere it is written: the star, an emoji, the
   seal beside or in place of them, the colours chosen and their stripes. */
static void host_names(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    static const unsigned char colors[] = { /* 12: two; 14: three */
        0,    0,    0,    0,    0x15, 0xc4, 0xb5, 0x1c, 2,    0,    0,    0,
        0xbe, 0x6e, 0xec, 0xad, 6,    0,    0,    0,    12,   0,    0,    0,
        0x58, 0x9a, 0x21, 0x26, 0x15, 0xc4, 0xb5, 0x1c, 2,    0,    0,    0,
        0xd4, 0x91, 0x33, 0,    0x20, 0xb0, 0xf0, 0,
        0x58, 0x9a, 0x21, 0x26, 0x15, 0xc4, 0xb5, 0x1c, 2,    0,    0,    0,
        0xff, 0xbf, 0x52, 0,    0x20, 0x70, 0xb0, 0,
        0xbe, 0x6e, 0xec, 0xad, 2,    0,    0,    0,    14,   0,    0,    0,
        0x58, 0x9a, 0x21, 0x26, 0x15, 0xc4, 0xb5, 0x1c, 3,    0,    0,    0,
        0x30, 0x90, 0x24, 0,    0x20, 0x30, 0xd0, 0,    0xc0, 0xb0, 0x20, 0};
    static const char *const who[5] = {"Anna Rossi", "Henry Out", "Lallo",
                                       "Paul", "Retro channel"};
    static const char *const title[5] = {
        "With a star", "With an emoji", "Verified, with an emoji",
        "Verified, with Premium", "A name too long for the row it has"};
    static tg_gui_state keep;
    static dv_chat v;
    static dv_info info;
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    tg_chat_message_row row;
    dv_info_row *line;
    dv_marks marks;
    unsigned long rgb[3];
    int before;
    int wide;
    int k;

    keep = *s;
    host_num(tg_mtproto_name_colors_take(colors, sizeof(colors)), 2,
             "the colours past the basic ones");
    for (k = 0; k < 5; ++k) {
        tg_gui_chat *chat = &s->chats[k];

        chat->index = k < 2 ? 9UL + 8UL * (unsigned long)k
                            : 4UL + 8UL * (unsigned long)k; /* verified */
        if (k == 4) {
            chat->index = 17UL + 8UL;
        }
        chat->is_group = 0;
        chat->draft = 0;
        chat->muted = k == 4;
        chat->peer_id_hi = 0UL;
        chat->peer_id_lo = 7001UL + (unsigned long)k;
        strcpy(chat->name, title[k]);
        host_name_look(1, chat->peer_id_lo, 1, -1,
                       k == 1 || k == 2 ? 501UL + (unsigned long)k : 0UL);
    }
    before = host_own_count();
    memset(&marks, 0, sizeof(marks));
    marks.is_user = 1;
    marks.id_lo = 7002UL;
    wide = dv_marks_paint(c, &marks, 0, 0, 0);
    host_num(wide, DV_EMOJI_SIZE + 3, "an emoji's room");
    marks.verified = 1;
    host_num(dv_marks_paint(c, &marks, 0, 0, 0), wide,
             "an emoji in the seal's place");
    marks.both = 1;
    host_num(dv_marks_paint(c, &marks, 0, 0, 0),
             wide + dv_icon_size(DV_ICON_SEAL) + 3, "an emoji and the seal");
    marks.id_lo = 7001UL;
    host_num(dv_marks_paint(c, &marks, 0, 0, 0),
             dv_icon_size(DV_ICON_SEAL) + 3, "the seal and no star");
    marks.is_user = 0;
    marks.verified = 0;
    host_num(dv_marks_paint(c, &marks, 0, 0, 0), 0,
             "a channel with a person's number");
    host_clip(c, 0, 0, w, h);
    c->fill(c, 0, 0, w, h, DV_C_BG);
    s->archive_band = 0;
    dv_list_paint(c, s, 0, 0, DV_LIST_W, 2 * DV_ROW_H, 0, -1);
    host_num(host_own_count() > before, 1, "an emoji drawn has its place");
    s->selected_chat = 2;
    host_clip(c, 0, 0, DV_LIST_W, 5 * DV_ROW_H);
    dv_list_paint(c, s, 0, 0, DV_LIST_W, 5 * DV_ROW_H, 0, -1);

    /* a group: everyone writes, then answers the one before */
    s->open_chat = s->chats[2];
    s->open_chat.is_group = 1;
    s->open_chat.peer_id_lo = 7100UL;
    strcpy(s->title, "A group with an emoji");
    host_name_look(0, 7100UL, 0, 2, 510UL);
    host_name_look(1, 7201UL, 1, 12, 520UL);
    host_name_look(1, 7202UL, 1, 14, 0UL);
    host_name_look(1, 7203UL, 0, 3, 0UL);
    host_name_look(0, 7205UL, 0, 6, 530UL);
    s->message_count = 0;
    tg_gui_chat_driver_bind(&gui, s, &driver);
    for (k = 0; k < 6; ++k) {
        memset(&row, 0, sizeof(row));
        row.is_group = 1;
        row.id = 3001UL + (unsigned long)k;
        row.text = k == 5 ? "My own answer stays green" : "ok";
        row.sender = k == 5 ? 0 : who[k];
        row.own_label = "Me";
        row.is_out = k == 5;
        row.from_user = k < 4;
        row.from_id_lo = k == 5 ? 0UL : 7201UL + (unsigned long)k;
        row.reply_to_id = k > 0 ? 3000UL + (unsigned long)k : 0UL;
        driver.on_message(driver.ctx, &row);
    }
    host_num(s->messages[1].reply_by, TG_GUI_BY_PERSON, "answers a person");
    host_num((long)s->messages[1].reply_by_lo, 7201, "...that one");
    host_num(s->messages[5].reply_by, TG_GUI_BY_CHANNEL, "answers a channel");
    s->messages[1].reply_to_id = 2999UL; /* not here: read on its own */
    s->messages[1].reply_by = 0;
    s->messages[1].reply_pending = 1U;
    tg_gui_reply_driver_bind(&gui, s, &driver);
    memset(&row, 0, sizeof(row));
    row.id = 2999UL;
    row.sender = "Anna Rossi";
    row.text = "an older one";
    row.from_user = 1;
    row.from_id_lo = 7201UL;
    driver.on_message(driver.ctx, &row);
    host_num((long)s->messages[1].reply_by_lo, 7201,
             "who wrote what was read on its own");
    tg_gui_chat_driver_bind(&gui, s, &driver);
    for (k = 0; k < 4; ++k) { /* some words quoted, of whom? */
        static const char *const is[4] = {"Anna Rossi: Note: these",
                                          "Note: these", "Lea: Note: these",
                                          "An older one: Note: these"};
        tg_gui_message *m;

        memset(&row, 0, sizeof(row));
        row.is_group = 1;
        if (k == 3) { /* the one the second answers */
            s->message_count = 2;
            row.id = 2500UL;
            row.text = "Note: these and others";
            row.sender = "An older one";
            row.from_user = 1;
            row.from_id_lo = 7202UL;
            driver.on_message(driver.ctx, &row);
            m = &s->messages[1];
        } else {
            row.id = 3010UL + (unsigned long)k;
            row.text = "a quote";
            row.sender = "Paul";
            row.reply_quote = "Note: these";
            row.reply_to_id = k == 0 ? 3001UL : k == 1 ? 2500UL : 0UL;
            row.reply_name = k == 2 ? "Lea" : 0;
            row.reply_who_user = 1;
            row.reply_who_lo = k == 2 ? 7203UL : 0UL;
            if (k == 1) {
                s->message_count = 1;
            }
            driver.on_message(driver.ctx, &row);
            m = &s->messages[s->message_count - 1];
        }
        host_num(strcmp(m->reply_text, is[k]), 0, is[k]);
        host_num(m->reply_named, k != 1, "the name of the quote");
        host_num((long)m->reply_by_lo,
                 k == 0   ? 7201L
                 : k == 1 ? 0L
                 : k == 2 ? 7203L
                          : 7202L,
                 "who wrote the quoted words");
    }
    s->message_count = 0;
    for (k = 0; k < 6; ++k) { /* as before */
        memset(&row, 0, sizeof(row));
        row.is_group = 1;
        row.id = 3001UL + (unsigned long)k;
        row.text = k == 5 ? "My own answer stays green" : "ok";
        row.sender = k == 5 ? 0 : who[k];
        row.own_label = "Me";
        row.is_out = k == 5;
        row.from_user = k < 4;
        row.from_id_lo = k == 5 ? 0UL : 7201UL + (unsigned long)k;
        row.reply_to_id = k > 0 ? 3000UL + (unsigned long)k : 0UL;
        driver.on_message(driver.ctx, &row);
    }
    host_num(dv_name_colors(1, 0, 0UL, 7201UL, rgb), 2, "two colours");
    host_num(dv_name_colors(1, 0, 0UL, 7202UL, rgb), 3, "three colours");
    host_num(dv_name_colors(1, 0, 0UL, 7203UL, rgb), 1, "a basic colour");
    host_num((long)rgb[0], (long)dv_peer_color(0, 0UL, 3UL), "...that one");
    host_num(dv_name_colors(1, 0, 0UL, 7204UL, rgb), 1, "no colour chosen");
    host_num((long)rgb[0], (long)dv_peer_color(0, 0UL, 7204UL),
             "...the one of the id");
    host_clip(c, DV_LIST_W, 0, 330, h);
    c->fill(c, DV_LIST_W, 0, 330, h, DV_C_BG);
    dv_header_paint(c, s, DV_LIST_W, 0, 330, 0, 0);
    host_clip(c, DV_LIST_W, DV_TOP_H, 330, h - DV_TOP_H);
    memset(&v, 0, sizeof(v));
    dv_chat_paint(c, &v, s, DV_LIST_W, DV_TOP_H, 330, h - DV_TOP_H, 0);
    wide = v.box[0].bw;
    host_name_look(1, 7201UL, 0, 12, 0UL);
    dv_chat_layout(c, &v, s, 330);
    host_num(v.box[0].bw < wide, 1, "a bubble as wide as its name's emoji");
    host_name_look(1, 7201UL, 1, 12, 520UL);
    {
        char tag[32];

        wide = v.box[0].bw;
        tg_mtproto_rank_note(0UL, 0UL, 0UL, 7201UL, TG_MTPROTO_ROLE_ADMIN,
                             "Tesoriera", 0UL);
        tg_mtproto_rank_note(0UL, 0UL, 0UL, 7202UL, -1, "Nuovo", 5UL);
        dv_chat_layout(c, &v, s, 330);
        host_num(v.box[0].bw > wide, 1, "a bubble as wide as its tag");
        host_num(tg_gui_session_name_tag(0UL, 7201UL, tag, sizeof(tag)), 2,
                 "an admin's tag");
        host_num(strcmp(tag, "Tesoriera"), 0, "what it says");
        host_num(tg_gui_session_name_tag(0UL, 7202UL, tag, sizeof(tag)), 0,
                 "a member's");
        host_num(tg_gui_session_name_tag(0UL, 7203UL, tag, sizeof(tag)), -1,
                 "nobody's");
        host_clip(c, DV_LIST_W, DV_TOP_H, 330, h - DV_TOP_H);
        dv_chat_paint(c, &v, s, DV_LIST_W, DV_TOP_H, 330, h - DV_TOP_H, 0);
        host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-ranks.png");
        tg_mtproto_rank_note(0UL, 0UL, 0UL, 7201UL, 0, "", 0UL);
        tg_mtproto_rank_note(0UL, 0UL, 0UL, 7202UL, 0, "", 0UL);
    }

    line = host_row(&info, DV_INFO_COVER, -1, "Verified, emoji", "");
    line->sub = "online";
    strcpy(line->initials, "V");
    line->who = DV_WHO_PERSON;
    line->id_lo = 7003UL;
    line->on = 1;
    for (k = 0; k < 3; ++k) {
        line = host_row(&info, DV_INFO_PERSON, -1, who[k], "");
        line->sub = "last seen recently";
        strcpy(line->initials, "P");
        line->who = DV_WHO_PERSON;
        line->id_lo = 7201UL + (unsigned long)k;
        if (k == 0) {
            strcpy(line->value, "owner");
            line->role = 1;
        }
    }
    host_clip(c, DV_LIST_W + 331, 0, w - DV_LIST_W - 331, h);
    (void)dv_info_layout(c, &info, w - DV_LIST_W - 331);
    dv_info_paint(c, &info, DV_LIST_W + 331, 0, w - DV_LIST_W - 331, h, 0, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-names.png");
    for (k = 0; k < 5; ++k) {
        host_name_look(1, 7001UL + (unsigned long)k, 0, -1, 0UL);
        host_name_look(1, 7201UL + (unsigned long)k, 0, -1, 0UL);
    }
    host_name_look(0, 7100UL, 0, -1, 0UL);
    host_name_look(0, 7205UL, 0, -1, 0UL);
    *s = keep;
}

/* A photo and what a link leads to, as always and then on a slow line:
   they wait, the photo till it is clicked; then without previews. */
static void host_slow(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    static dv_chat v[3];
    const unsigned char *(*photo)(dv_canvas *, const tg_gui_message *, int,
                                  int) = c->photo;
    const tg_gui_message *m = s->messages;
    int tall[3];
    int k;

    s->message_count = 0;
    host_part(s, "[Photo]", 0, 0UL, 1280UL, 720UL)->photo_id_lo = 71UL;
    host_part(s, "https://example.org/nota\n"
                 "[Link: Example - Una nota]\nLe prime parole della nota.",
              0, 0UL, 640UL, 360UL)
        ->photo_id_lo = 72UL;
    s->messages[0].id = 71UL;
    s->messages[1].id = 72UL;
    host_num(dv_pictures_waits(&m[0]), 0, "a photo that comes by itself");
    for (k = 0; k < 3; ++k) {
        dv_pictures_rules(1, k == 0);
        dv_pages_show(k < 2);
        c->photo = k == 0 ? photo : dv_pictures_photo;
        host_clip(c, k * w, 0, w, h);
        dv_chat_paint(c, &v[k], s, k * w, 0, w, h, 0);
        tall[k] = v[k].total;
    }
    host_num(tall[1] < tall[0] && tall[2] < tall[1], 1,
             "less and less under a link");
    host_num(dv_pictures_waits(&m[0]) && dv_pictures_waits(&m[1]), 1,
             "photos that wait");
    dv_pictures_want(0UL, 71UL);
    host_num(!dv_pictures_waits(&m[0]) && dv_pictures_waits(&m[1]), 1,
             "the one that was clicked");
    c->photo = photo;
    dv_pictures_rules(1, 1);
    dv_pages_show(1);
    host_num(dv_pictures_waits(&m[1]), 0, "none waits any more");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-slow.png");
}

/* The words under a picture and the page of a link under the words; and by
   their side the same the other way round. */
static void host_above(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    static dv_chat v[2];
    tg_gui_message *m;
    dv_cell at[2][5];
    int i;
    int k;

    s->message_count = 0;
    (void)host_part(s, "[Photo] Una didascalia che va a capo almeno una volta "
                       "e sta sopra.", 0, 0UL, 1280UL, 720UL);
    m = host_part(s, "[Photo] Con una reazione", 1, 0UL, 1280UL, 720UL);
    m->reactions.count = 1;
    tg_reaction_set(&m->reactions.items[0], 0x2764UL, 3UL, 0);
    (void)host_part(s, "[Photo] Due insieme", 0, 77UL, 800UL, 600UL);
    (void)host_part(s, "[Photo]", 0, 77UL, 600UL, 800UL);
    (void)host_part(s, "guarda https://example.org/nota\n"
                       "[Link: Example - Una nota]\nLe prime parole.",
                    0, 0UL, 640UL, 360UL);
    for (i = 0; i < s->message_count; ++i) {
        s->messages[i].id = 81UL + (unsigned long)i;
    }
    for (k = 0; k < 2; ++k) {
        for (i = 0; i < s->message_count; ++i) {
            s->messages[i].above = (unsigned char)k;
        }
        host_clip(c, k * w, 0, w, h);
        dv_chat_paint(c, &v[k], s, k * w, 0, w, h, 0);
        for (i = 0; i < 5; ++i) {
            host_num(dv_chat_media(&v[k], h, 0, i, &at[k][i]), 1,
                     "a place to click");
        }
    }
    for (i = 0; i < 4; ++i) {
        host_num(at[1][i].y - v[1].box[i].y > at[0][i].y - v[0].box[i].y, 1,
                 "a picture under its words");
        host_num(at[1][i].h, at[0][i].h, "as high as over them");
    }
    host_num(at[1][4].y - v[1].box[4].y < at[0][4].y - v[0].box[4].y, 1,
             "a page over the words");
    host_num(v[1].box[0].bh < v[0].box[0].bh, 1, "the time on the picture");
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-above.png");
}

/* The chats opened from a search, with the search field empty. */
static void host_recent(dv_canvas *c, const tg_gui_state *from, int h)
{
    static const char path[] = "build/preview-recent.txt";
    static tg_gui_state s;
    dv_list_head head;
    int k;

    s = *from;
    for (k = 0; k < s.chat_count; ++k) {
        s.chats[k].peer_id_hi = 0UL;
        s.chats[k].peer_id_lo = 501UL + (unsigned long)k;
    }
    (void)remove(path);
    recent_load(path);
    for (k = 0; k < RECENT_MAX + 5; ++k) {
        recent_add(1UL, 9000UL + (unsigned long)k); /* not known here */
    }
    host_num(recent_count(), RECENT_MAX, "as many as are kept");
    recent_add(0UL, 502UL);
    recent_add(0UL, 504UL);
    recent_add(0UL, 0UL);
    recent_add(0UL, 502UL); /* again: it goes first */
    recent_load(path);
    host_num(recent_count(), RECENT_MAX, "as many are read back");
    host_num(recent_rows(&s), 2, "those that are known here");
    host_num(s.chats[0].peer_id_lo == 502UL && s.chats[1].peer_id_lo == 504UL,
             1, "the last one opened is the first");
    head.row = 0;
    head.text = TG_STR(MSG_X_RECENT);
    head.more = TG_STR(MSG_X_CLEAR);
    s.in_search = 1;
    dv_list_heads(&head, 1);
    host_num(dv_list_head_at(&s, 5), 0, "what clears them");
    host_num(dv_list_row_at(&s, DV_LIST_HEAD_H + 1), 0, "the first of them");
    dv_list_paint(c, &s, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h - DV_TOP_H, 0, 1);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-recent.png");
    host_num(often_ask(), 0, "nobody to ask");
    {
        static dv_teller who[6];
        static dv_strip strip;

        for (k = 0; k < 6; ++k) {
            strcpy(who[k].name, k % 2 ? "Anna" : "Mario Rossi");
            strcpy(who[k].initials, k % 2 ? "A" : "MR");
            who[k].color = k;
        }
        strip.of = who;
        strip.count = 6;
        strip.plain = 1;
        strip.over = 1;
        dv_list_often(&strip);
        host_num(dv_list_row_at(&s, 10), DV_LIST_STORIES, "over the chats");
        host_num(dv_list_row_at(&s, DV_STRIP_H + DV_LIST_HEAD_H + 1), 0,
                 "the first of the chats");
        host_num(dv_list_head_at(&s, DV_STRIP_H + 5), 0, "their name");
        dv_list_paint(c, &s, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h - DV_TOP_H, 0,
                      1);
        host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-often.png");
        dv_list_often(0);
    }
    dv_list_heads(0, 0);
    recent_clear();
    host_num(recent_count(), 0, "none after a clear");
    recent_load(path);
    host_num(recent_count(), 0, "nor in the file");
}

/* A story as Telegram tells it: `what` BARE has its dates only. */
static void host_tale(tales_person *p, unsigned long id, int what,
                      const char *caption)
{
    static tg_mtproto_story one;

    memset(&one, 0, sizeof(one));
    one.what = what;
    one.id = id;
    one.date = 1000UL * id;
    one.expires = 1000UL * id + 86400UL;
    one.seconds = what == TG_MTPROTO_STORY_VIDEO ? 12UL : 0UL;
    strcpy(one.caption, caption);
    if (what == TG_MTPROTO_STORY_PHOTO || what == TG_MTPROTO_STORY_VIDEO) {
        one.photo.has_photo = 1;
        one.photo.id_lo = 0x700UL + id;
        one.film.has_document = what == TG_MTPROTO_STORY_VIDEO;
        one.film.id_lo = 0x900UL + id;
    }
    (void)tales_put(p, &one);
}

/* Seven who have stories: this account in the third place, before they are
   put in order. */
static void host_tellers(tales *t)
{
    static const char *const names[7] = {"Anna Rossi", "Bo", "Me",
                                         "Amiga Users Group", "Dora", "Emil",
                                         "Fabrizio"};
    int k;

    for (k = 0; k < 7; ++k) {
        tg_mtproto_story_peer who;

        memset(&who, 0, sizeof(who));
        who.constructor = k == 2 ? TG_MTPROTO_PEER_SELF_CONSTRUCTOR
                                 : TG_MTPROTO_PEER_USER_CONSTRUCTOR;
        who.id_lo = 100UL + (unsigned long)k;
        t->person[k] = tales_person_new(&who, names[k]);
        host_tale(t->person[k], 9UL, TG_MTPROTO_STORY_BARE, "");
        host_tale(t->person[k], 7UL, TG_MTPROTO_STORY_PHOTO, "Sette");
        host_tale(t->person[k], 8UL, TG_MTPROTO_STORY_VIDEO, "");
        t->person[k]->read = k == 0 || k == 4 ? 9UL : 7UL;
    }
    t->count = 7;
    tales_sort(t);
}

static void host_strip(dv_canvas *c, tg_gui_state *s, int x, int y, int w,
                       int h)
{
    static tales t;
    tales_person *p;
    int first = dv_list_row_y(s, 0);
    int k;

    host_tellers(&t);
    host_num(t.person[0]->own && t.person[1]->who.id_lo == 101UL &&
                 t.person[5]->who.id_lo == 100UL &&
                 t.person[6]->who.id_lo == 104UL,
             1, "this account, who has something new, the others");
    host_num(t.row[1].unseen && !t.row[5].unseen, 1, "the colour of a ring");
    p = t.person[1];
    host_num(p->count == 3 && p->of[0].id == 7UL && p->of[2].id == 9UL, 1,
             "stories by their number");
    host_num(p->of[0].photo != 0 && p->of[1].film != 0 && p->of[2].photo == 0,
             1, "what is known of them");
    host_tale(p, 7UL, TG_MTPROTO_STORY_BARE, "");
    host_num(p->of[0].photo != 0 && p->of[0].caption != 0, 1,
             "dates alone take nothing away");
    host_tale(p, 9UL, TG_MTPROTO_STORY_PHOTO, "Nove");
    host_num(p->count == 3 && p->of[2].photo != 0 &&
                 strcmp(p->of[2].caption, "Nove") == 0,
             1, "the rest comes later");
    host_num(tales_prune(p, 7000UL + 86400UL), 2, "one that is over");
    host_num((long)p->of[0].id, 8, "the ones left");
    for (k = 10; k < 60; ++k) {
        host_tale(p, (unsigned long)k, TG_MTPROTO_STORY_BARE, "");
    }
    host_num(p->count, TALES_EACH, "no more than that");
    t.strip.over = 1;
    dv_list_told(&t.strip);
    host_num(dv_list_row_y(s, 0), first + DV_STRIP_H, "the chats under it");
    host_num(dv_list_row_at(s, 10), DV_LIST_STORIES, "the row of stories");
    host_num(dv_list_row_at(s, DV_STRIP_H), DV_LIST_ARCHIVE,
             "the Archive's row under it");
    host_num(dv_strip_at(&t.strip, w, 80, 20), 1, "the second of them");
    host_num(dv_strip_at(&t.strip, w, w - 4, 20), DV_STRIP_ON,
             "there are more");
    host_num(dv_strip_at(&t.strip, w, 4, 20), -1, "and none before");
    dv_list_paint(c, s, x, y, w, h, 0, DV_LIST_STORIES);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-stories.png");
    host_num(dv_strip_move(&t.strip, w, 9999), 1, "to the end of the row");
    host_num(dv_strip_move(&t.strip, w, 72), 0, "not past it");
    host_num(dv_strip_at(&t.strip, w, 4, 20), DV_STRIP_BACK, "the way back");
    host_num(dv_strip_at(&t.strip, w, w - 20, 20), 6, "the last of them");
    s->in_search = 1;
    host_num(dv_list_row_at(s, 10), 0, "none over what is searched");
    s->in_search = 0;
    s->archive_view = 1;
    host_num(dv_list_row_y(s, 0), DV_LIST_BACK_H, "nor in the Archive");
    s->archive_view = 0;
    dv_list_told(0);
    host_num(dv_list_row_y(s, 0), first, "no row for a folder");
    tales_free(&t);
    host_num(t.count, 0, "and all of it given back");
}

/* Which of the person's is shown, and how far one gets with the arrows. */
static void host_watch(tg_gui_state *s)
{
    static tales t;
    static tales_watch w;
    char path[64];
    int k;

    host_tellers(&t);
    host_num(tales_watch_row(&w, s, &t, 1), 1, "someone's stories");
    host_num((long)tales_now(&w)->id, 8, "from the first not seen");
    host_num(w.film, TALES_FILM_WANT, "a video is fetched");
    host_num(tales_film_path(tales_now(&w), path), 0, "it is not here");
    {
        unsigned long hi;
        unsigned long lo;

        host_num(store_kind(path + 7, &hi, &lo), STORE_FILM,
                 "a name the disk's cleaning knows");
    }
    host_num(tales_watch_tick(&w, 1000UL), 0, "its time is the film's");
    host_num(tales_film_again(&w, stdout), 0, "no answer: no film");
    host_num(w.film, TALES_FILM_BAD, "its still has to do");
    host_num(tales_go(&w, -1) && tales_now(&w)->id == 7UL, 1, "back");
    host_num(strcmp(w.look.caption, "Sette"), 0, "its words");
    tales_shown(&w, 8000UL);
    host_num(w.seen, 0, "not seen before it is here");
    w.whole = 1; /* as if its photo were here */
    w.look.rgb_w = 450;
    tales_shown(&w, 8000UL);
    host_num(w.seen, TALES_TOLD, "it was seen already");
    w.seen = 0;
    tales_shown(&w, 7000UL + 86400UL);
    host_num(w.seen, TALES_TELL_VIEW, "one of another day");
    w.seen = 0;
    t.person[1]->read = 5UL;
    tales_shown(&w, 8000UL);
    host_num(w.seen == TALES_TELL_READ && t.person[1]->read == 7UL, 1,
             "read, up to this one");
    for (k = 0; k < 3; ++k) { /* there is no session here */
        host_num(tales_tell(&w, stdout), 1, "Telegram is told");
    }
    host_num(tales_tell(&w, stdout), 0, "not without end");
    host_num(tales_heart(&w, path, sizeof(path), stdout) == 2 &&
                 !tales_now(&w)->sent,
             1, "no answer: no heart");
    host_num(tales_watch_tick(&w, 5000UL), 0, "it begins");
    for (k = 0; k < 5; ++k) {
        (void)tales_watch_tick(&w, 6000UL + 1000UL * (unsigned long)k);
    }
    host_num(w.look.part, 833, "five seconds of six");
    w.look.held = 1;
    host_num(tales_watch_tick(&w, 11000UL), 0, "held");
    w.look.held = 0;
    host_num(tales_watch_tick(&w, 12000UL), 2, "and over");
    host_num(tales_go(&w, 1) && tales_go(&w, 1) && tales_now(&w)->id == 9UL,
             1, "to the last one");
    host_num(w.look.percent, 0, "of which nothing is known");
    host_num(tales_go(&w, 1) && w.person == 2, 1, "then the next person");
    host_num(tales_go_person(&w, -1) && tales_go_person(&w, -1) &&
                 w.person == 0,
             1, "to who is before");
    host_num(w.look.answers, 0, "no reply to oneself");
    host_num(tales_go_person(&w, -1), 0, "nobody before the first");
    host_num(tales_go_person(&w, 1) && tales_go(&w, -1) &&
                 tales_go(&w, -1) && w.person == 0,
             1, "back to the one before");
    host_num(tales_watch_row(&w, s, &t, 6) && tales_go(&w, 1) &&
                 tales_go(&w, 1) && tales_go(&w, 1) == 0,
             1, "the end of them all");
    t.person[6]->read = 9UL;
    tales_learn(&t, &w);
    host_num(t.row[6].unseen, 0, "their ring is grey then");
    tales_watch_end(&w);
    tales_free(&t);
}

static void host_story(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    static dv_story v;
    static const char *const names[3] = {"Anna Rossi", "Bo Lindqvist",
                                         "Amiga Users Group"};
    static const int size[3][2] = {{270, 480}, {270, 480}, {450, 800}};
    unsigned char *rgb[3];
    dv_teller *who[3];
    int k;
    int y;
    int bad = 0;

    host_watch(s);
    memset(&v, 0, sizeof(v));
    who[0] = &v.side[0].who;
    who[1] = &v.side[1].who;
    who[2] = &v.who;
    for (k = 0; k < 3; ++k) {
        const unsigned char *made =
            host_photo(c, host_part(s, "[Photo]", 0, 1UL, 450UL, 800UL),
                       size[k][0], size[k][1]);
        size_t all = (size_t)size[k][0] * (size_t)size[k][1] * 3U;

        rgb[k] = (unsigned char *)malloc(all);
        memcpy(rgb[k], made, all);
        strcpy(who[k]->name, names[k]);
        tg_gui_driver_initials(who[k]->initials, sizeof(who[k]->initials),
                               names[k]);
        who[k]->color = k + 1;
    }
    v.side[0].rgb = rgb[0];
    v.side[0].rgb_w = 270;
    v.side[0].rgb_h = 480;
    v.side[1].who.unseen = 1;
    v.rgb = rgb[2];
    v.rgb_w = 450;
    v.rgb_h = 800;
    v.serial = 1;
    strcpy(v.when, "5 minutes ago");
    v.caption = "Tre giorni alla fiera, e il banco dell'Amiga era il pi\371 "
                "affollato di tutti. Domani metto le altre, quelle del "
                "concorso di grafica e quelle della cena, che sono venute "
                "meglio di quanto pensassi: la luce era poca e la macchina "
                "\350 di vent'anni fa.";
    v.count = 5;
    v.now = 1;
    v.part = 400;
    v.percent = -1;
    v.volume = -1;
    v.answers = 1;
    v.prev = 1;
    v.next = 1;
    host_clip(c, 0, 0, w, h);
    dv_story_paint(c, &v, 0, 0, w, h, DV_STORY_NEXT);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-story.png");
    host_num(v.at.w, v.at.h * 9 / 16, "the shape of the frame");
    host_num(v.more, 1, "a long text is cut");
    host_num(v.side[0].at.w > 0 && v.side[1].at.w > 0, 1, "both sides");
    k = v.at.y + v.at.h / 2;
    host_num(dv_story_at(&v, w, h, v.at.x + 10, k), DV_STORY_PREV, "back");
    host_num(dv_story_at(&v, w, h, v.at.x + v.at.w - 10, k), DV_STORY_NEXT,
             "on");
    host_num(dv_story_at(&v, w, h, v.at.x - 20, k), DV_STORY_PREV,
             "the arrow beside it");
    host_num(dv_story_at(&v, w, h, v.side[0].at.x + 4, k), DV_STORY_BACK,
             "who is before");
    host_num(dv_story_at(&v, w, h, v.side[1].at.x + 4, k), DV_STORY_ON,
             "who is after");
    host_num(dv_story_at(&v, w, h, v.at.x + 40, v.at.y + v.at.h - 20),
             DV_STORY_WORDS, "its words");
    host_num(dv_story_at(&v, w, h, v.at.x + v.at.w - 20, v.at.y + 30),
             DV_STORY_HOLD, "pause");
    host_num(dv_story_at(&v, w, h, v.at.x + v.at.w - 60, v.at.y + 30),
             DV_STORY_NEXT, "a photo has no sound");
    v.volume = 100;
    host_num(dv_story_at(&v, w, h, v.at.x + v.at.w - 60, v.at.y + 30),
             DV_STORY_SOUND, "a video has");
    y = v.at.y + v.at.h + 30;
    host_num(dv_story_at(&v, w, h, v.at.x + 40, y), DV_STORY_REPLY, "reply");
    host_num(dv_story_at(&v, w, h, v.at.x + v.at.w - 10, y), DV_STORY_HEART,
             "the heart");
    host_num(dv_story_at(&v, w, h, w - 20, 20), DV_STORY_CLOSE, "close");
    host_num(dv_story_at(&v, w, h, -1, 20), 0, "outside");
    host_num(dv_story_part(&v), (v.at.w - 24 - 12) / 5 * 2 / 5, "its bar");
    v.wide = 1;
    v.hearted = 1;
    k = v.cut_h;
    dv_story_paint(c, &v, 0, 0, w, h, DV_STORY_HEART);
    host_num(v.cut_h > k && !v.more, 1, "all of its words");
    /* a wide one is not cut at its sides, a film covers the frame */
    dv_story_fit(&v, 1280, 720, &k, &y);
    host_num(k == v.at.w && y < v.at.h / 2, 1, "a wide picture is whole");
    dv_story_fit(&v, 720, 1300, &k, &y);
    host_num(k >= v.at.w && y >= v.at.h, 1, "a long one covers it");
    v.rgb = 0;
    v.caption = 0;
    v.now = 2;
    {
        unsigned char *film =
            (unsigned char *)malloc((size_t)k * (size_t)y * 3U);

        memset(film, 200, (size_t)k * (size_t)y * 3U);
        host_num(dv_story_put(c, &v, film, k, y), 1, "a film's picture");
        free(film);
    }
    for (k = 0; k < v.at.w * v.at.h * 3; ++k) {
        bad += v.shown[k] > 200 || v.shown[k] < 90;
    }
    host_num(bad, 0, "darker at its top alone");
    host_num(v.shown[v.at.w * (v.at.h - 1) * 3], 200, "as it is below");
    v.percent = 40;
    v.side[1].who.name[0] = '\0';
    v.answers = 0;
    dv_story_paint(c, &v, 0, 0, w, h, 0);
    host_png(((host_ctx *)c->ctx)->cg, "build/dv-preview-story2.png");
    host_num(v.side[1].at.w, 0, "nobody after the last");
    for (k = 0; k < 3; ++k) {
        free(rgb[k]);
    }
    dv_story_free(&v);
}

/* host_media.c */
int host_media(dv_canvas *c, tg_gui_state *s, int h,
               void (*png)(const char *path));
static CGContextRef host_media_cg;
static void host_media_png(const char *path)
{
    host_png(host_media_cg, path);
}

int tg_gui_run_window(tg_gui_state *s)
{
    static dv_chat chat;
    static const char *const names[DV_FONTS] = {"Verdana", "Verdana-Bold",
                                                "Verdana-Italic", "Menlo",
                                                "Verdana-Bold",
                                                "Verdana-Bold"};
    host_ctx h;
    dv_canvas c;
    CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    static dv_folders folders;
    int w = 960;
    int lw = DV_RAIL_W + DV_LIST_W;
    int k;

    host_demo(s);
    dv_list_looks(host_look, host_forum);
    dv_list_icons(host_custom, host_topic);
    dv_list_tags(host_tags);
    memset(&c, 0, sizeof(c));
    h.h = 640;
    h.cg = CGBitmapContextCreate(0, (size_t)w, (size_t)h.h, 8, 0, space,
                                 (CGBitmapInfo)kCGImageAlphaNoneSkipFirst);
    CGContextSetShouldSmoothFonts(h.cg, false);
    c.ctx = &h;
    c.fill = host_fill;
    c.argb = host_argb;
    c.rgb = host_rgb;
    c.text = host_text;
    c.width = host_width;
    c.photo = host_photo;
    c.sticker = host_sticker;
    c.own = host_own;
    c.wave = host_wave;
    for (k = 0; k < DV_FONTS; ++k) {
        CFStringRef name = CFStringCreateWithCString(
            0, names[k], kCFStringEncodingISOLatin1);

        h.font[k] = CTFontCreateWithName(name,
                                         k == DV_FONT_SMALL   ? 11
                                         : k == DV_FONT_TITLE ? 17
                                                              : 12,
                                         0);
        c.ascent[k] = (int)(CTFontGetAscent(h.font[k]) + 0.99);
        c.height[k] = c.ascent[k] +
                      (int)(CTFontGetDescent(h.font[k]) + 0.99) + 2;
        CFRelease(name);
    }
    CGContextSaveGState(h.cg);
    /* the list, its search box over it */
    folders.count = 3;
    folders.unread[0] = 9;
    folders.unread[1] = 2;
    folders.loud[0] = 1;
    strcpy(folders.title[1], "Amiga");
    strcpy(folders.title[2], "Sviluppatori");
    dv_theme(getenv("DV_THEME") != 0 ? atoi(getenv("DV_THEME"))
                                     : getenv("DV_NIGHT") != 0);
    host_themes(getenv("DV_THEME") != 0 ? atoi(getenv("DV_THEME"))
                                        : getenv("DV_NIGHT") != 0);
    host_num(dv_tint(0x40a7e3UL, 0), 0x40a7e3UL, "a colour left as it is");
    host_num(dv_tint(0x999999UL, 5), 0x999999UL, "a grey, whatever it is");
    if (getenv("DV_TINT") != 0) {
        dv_accent(atoi(getenv("DV_TINT")));
    }
    host_clip(&c, 0, 0, DV_RAIL_W, h.h);
    dv_folders_paint(&c, &folders, 0, 0, DV_RAIL_W, h.h, 2);
    /* a chat on its way to a folder */
    folders.carry = 1;
    folders.has[1] = 1;
    folders.held = &s->chats[0];
    host_num(dv_folders_drop_at(&folders, 20), -1, "a chat over the menu");
    host_num(dv_folders_drop_at(&folders, folders.foot[0] - 5), -1,
             "a chat over all of them");
    host_num(dv_folders_drop_at(&folders, folders.foot[1] - 5), -1,
             "a chat over the folder it is in");
    host_num(dv_folders_drop_at(&folders, folders.foot[2] - 5), 2,
             "a chat over another folder");
    host_num(dv_folders_drop_at(&folders, folders.foot[2] + 5),
             DV_RAIL_EDIT, "a chat over the new folder");
    folders.drop = 2;
    folders.carry_x = 34;
    folders.carry_y = folders.foot[2] - 30;
    dv_folders_paint(&c, &folders, 0, 0, DV_RAIL_W, h.h, 2);
    host_png(h.cg, "build/dv-preview-carry.png");
    folders.carry = folders.has[1] = 0;
    /* the Archive under them, its chats on show: no folder is then */
    host_num(dv_folders_at(&folders, folders.foot[2] + 5), DV_RAIL_EDIT,
             "no Archive, no button");
    folders.away = folders.away_on = 1;
    dv_folders_paint(&c, &folders, 0, 0, DV_RAIL_W, h.h, 2);
    host_png(h.cg, "build/dv-preview-away.png");
    host_num(dv_folders_at(&folders, folders.foot[2] + 5), DV_RAIL_ARCHIVE,
             "the Archive's button");
    host_num(dv_folders_at(&folders, folders.away_foot + 5), DV_RAIL_EDIT,
             "the folders' own, under it");
    host_num(dv_folders_drop_at(&folders, folders.foot[2] + 5), -1,
             "a chat over the Archive it is in");
    folders.away_on = 0;
    folders.away_unread = 14;
    host_num(dv_folders_drop_at(&folders, folders.foot[2] + 5),
             DV_RAIL_ARCHIVE, "a chat over the Archive");
    dv_folders_paint(&c, &folders, 0, 0, DV_RAIL_W, h.h, 2);
    if (getenv("DV_WALL") != 0) {
        dv_paper wall;

        memset(&wall, 0, sizeof(wall));
        wall.w = 320;
        wall.h = 200;
        wall.pixels = (unsigned char *)malloc(320U * 200U * 3U);
        for (k = 0; wall.pixels != 0 && k < 320 * 200; ++k) {
            wall.pixels[3 * k] = (unsigned char)(200 - k / 640);
            wall.pixels[3 * k + 1] = (unsigned char)(120 + k % 320 / 4);
            wall.pixels[3 * k + 2] = 150;
        }
        dv_wall_set(0, &wall);
    }
    host_clip(&c, DV_RAIL_W, 0, DV_LIST_W, h.h);
    c.fill(&c, DV_RAIL_W, 0, DV_LIST_W, h.h, DV_C_BG);
    dv_round(&c, DV_RAIL_W + 10, 9, DV_LIST_W - 20, 35, 18, 18, 18, 18,
             DV_C_OVER, 255);
    (void)dv_text(&c, DV_FONT_TEXT, DV_C_SUB, DV_RAIL_W + 24,
                  18 + c.ascent[0], "Search", 6UL);
    host_clip(&c, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h.h - DV_TOP_H);
    host_num(dv_list_row_at(s, 0), 0, "the first chat's row");
    s->archive_view = 1;
    host_num(dv_list_row_at(s, DV_LIST_BACK_H), 0, "the first archived row");
    s->archive_view = 0;
    s->archive_band = 1;
    s->archive_unread = 3UL;
    strcpy(s->archive_names, "Old club, Spare parts");
    host_num(dv_list_row_at(s, 0), DV_LIST_ARCHIVE, "the Archive's row");
    host_num(dv_list_row_at(s, DV_ROW_H), 0, "the row under the Archive's");
    s->archive_away = 1;
    host_num(dv_list_row_at(s, 0), 0, "the Archive in the menu alone");
    s->archive_away = 0;
    {
        char slug[16];

        host_num(sharing_gift("https://t.me/giftcode/aB3-x?y", slug,
                              sizeof(slug)) &&
                     strcmp(slug, "aB3-x") == 0 &&
                     !sharing_gift("https://t.me/giftcode/", slug,
                                   sizeof(slug)) &&
                     !sharing_gift("t.me/addlist/aB3", slug, sizeof(slug)) &&
                     sharing_slug("t.me/addlist/aB3", slug, sizeof(slug)),
                 1, "the link of a gift");
    }
    {
        dv_jump b;
        int at[4];

        b.down = 1;
        b.news = 12;
        b.named = 3;
        b.loved = 1;
        b.voted = 0;
        at[0] = dv_jump_at(&b, 400, 300, 370, 270);
        at[1] = dv_jump_at(&b, 400, 300, 370, 210);
        at[2] = dv_jump_at(&b, 400, 300, 200, 270);
        b.down = 0;
        at[3] = dv_jump_at(&b, 400, 300, 370, 270);
        host_num(at[0], DV_JUMP_DOWN, "the button to the end");
        host_num(at[1], DV_JUMP_NAMED, "the button of the mentions");
        host_num(at[2], 0, "beside the buttons");
        host_num(at[3], DV_JUMP_NAMED, "the mentions alone");
        host_num(dv_jump_at(&b, 400, 300, 370, 210), DV_JUMP_LOVED,
                 "the button of the reactions");
        b.voted = 2;
        host_num(dv_jump_at(&b, 400, 300, 370, 150), DV_JUMP_VOTED,
                 "the button of the votes");
        b.down = 1;
        c.fill(&c, 0, 0, 200, 260, 0x88b884UL);
        dv_jump_paint(&c, &b, 0, 0, 200, 260, DV_JUMP_NAMED);
        host_png(h.cg, "build/dv-preview-corner.png");
    }
    {
        static const dv_list_head heads[2] = {
            {2, "Global search results", "Show more"}, {3, "Messages", 0}};
        int y;
        int k;
        int bad = 0;
        int last = -1;

        s->in_search = 1;
        dv_list_heads(heads, 2);
        for (y = 0; y < dv_list_height(s); ++y) {
            k = dv_list_row_at(s, y);
            bad += k >= 0 && (k < last || k > last + 1 ||
                              y < dv_list_row_y(s, k) ||
                              y >= dv_list_row_y(s, k) + DV_ROW_H);
            last = k >= 0 ? k : last;
        }
        host_num(bad, 0, "rows of a search out of place");
        host_num(last, s->chat_count - 1, "the last row of a search");
        host_num(dv_list_row_at(s, 2 * DV_ROW_H + 3), -1,
                 "a strip between the rows");
        host_num(dv_list_row_at(s, 2 * DV_ROW_H + DV_LIST_HEAD_H), 2,
                 "the row under it");
        dv_list_paint(&c, s, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h.h - DV_TOP_H,
                      0, 3);
        host_png(h.cg, "build/dv-preview-found.png");
        s->in_search = 0;
        dv_list_heads(0, 0);
        host_recent(&c, s, h.h);
        host_forums = 1;
        bad = 0;
        last = -1;
        for (y = dv_list_row_y(s, 0); y < dv_list_height(s); ++y) {
            k = dv_list_row_at(s, y);
            bad += k < last || k > last + 1 || y < dv_list_row_y(s, k) ||
                   y >= dv_list_row_y(s, k) + dv_list_row_h(s, k);
            last = k;
        }
        host_num(bad, 0, "rows out of place with a forum among them");
        host_num(last, s->chat_count - 1, "the last row under a forum");
        host_num(dv_list_height(s) >
                     dv_list_row_y(s, 0) + s->chat_count * DV_ROW_H,
                 1, "a forum's row is higher");
        host_tagged = 1;
        bad = 0;
        last = -1;
        for (y = dv_list_row_y(s, 0); y < dv_list_height(s); ++y) {
            k = dv_list_row_at(s, y);
            bad += k < last || k > last + 1 || y < dv_list_row_y(s, k) ||
                   y >= dv_list_row_y(s, k) + dv_list_row_h(s, k);
            last = k;
        }
        host_num(bad, 0, "rows out of place with the folders' tags");
        dv_list_paint(&c, s, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h.h - DV_TOP_H,
                      0, 1);
        host_png(h.cg, "build/dv-preview-tags.png");
        host_tagged = 0;
    }
    host_topics(&c, s, h.h);
    host_clip(&c, 0, 0, w, h.h);
    host_small_rows(&c, s, h.h);
    host_strip(&c, s, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h.h - DV_TOP_H);
    dv_list_paint(&c, s, DV_RAIL_W, DV_TOP_H, DV_LIST_W, h.h - DV_TOP_H, 0,
                  1);
    k = dv_list_row_y(s, 0) + DV_ROW_TOPICS_Y + 5;
    host_num((long)dv_list_topic_at(s, DV_ROW_TEXT_X + 5, k), 1,
             "the first topic of a forum's row");
    host_num((long)dv_list_topic_at(s, DV_ROW_TEXT_X + 80, k), 5,
             "the second one");
    host_num((long)dv_list_topic_at(s, DV_ROW_TEXT_X + 5, k + 22), 0,
             "the message under them");
    /* the chat */
    host_clip(&c, lw, 0, w - lw, h.h);
    c.fill(&c, lw, 0, 1, h.h, DV_C_LINE);
    if (getenv("DV_PICK") != 0) {
        tg_gui_pick_begin(s, s->message_count - 1);
        (void)tg_gui_pick_toggle(s, s->message_count - 4, 0);
    }
    dv_header_paint(&c, s, lw + 1, 0, w - lw - 1, 1, DV_HEADER_SEARCH);
    host_clip(&c, lw + 1, DV_TOP_H, w - lw - 1,
              h.h - DV_TOP_H - DV_COMPOSE_H);
    if (getenv("DV_UNREAD") != 0) {
        chat.unread = s->messages[s->message_count - 1].id;
        chat.dated = 1;
    }
    dv_chat_paint(&c, &chat, s, lw + 1, DV_TOP_H, w - lw - 1,
                  h.h - DV_TOP_H - DV_COMPOSE_H, 0);
    host_clip(&c, lw + 1, h.h - DV_COMPOSE_H, w - lw - 1, DV_COMPOSE_H);
    c.fill(&c, lw + 1, h.h - DV_COMPOSE_H, w - lw - 1, DV_COMPOSE_H, DV_C_BG);
    dv_icon(&c, DV_ICON_CLIP, lw + 12, h.h - 34, DV_C_ICON);
    (void)dv_text(&c, DV_FONT_TEXT, DV_C_SUB, lw + 47,
                  h.h - DV_COMPOSE_H + 14 + c.ascent[0], "Write a message...",
                  18UL);
    dv_icon(&c, DV_ICON_SMILE, w - 76, h.h - 34, DV_C_ICON);
    dv_icon(&c, DV_ICON_SEND, w - 36, h.h - 35, DV_C_ACTIVE);
    host_png(h.cg, "build/dv-preview.png");
    tg_gui_pick_end(s);
    host_dressed(&c, s, &chat, lw + 1, w - lw - 1,
                 h.h - DV_TOP_H - DV_COMPOSE_H);
    host_picks(&c, s, &chat, lw + 1, w - lw - 1,
               h.h - DV_TOP_H - DV_COMPOSE_H);
    host_aside();
    host_abroad();
    host_compose(&c, s);
    host_cells();
    host_send(&c, s, lw + 1, w - lw - 1, h.h);
    host_clip(&c, 0, 0, w, h.h);
    c.fill(&c, 0, 0, w, h.h, DV_C_BG);
    host_emojis(&c);
    host_png(h.cg, "build/dv-preview-emojis.png");
    host_popup(&c, lw + 1, 0, w - lw - 1, h.h);
    host_png(h.cg, "build/dv-preview-popup.png");
    host_swap(&c, lw + 1, h.h - 6 * DV_BAR_H, w - lw - 1);
    host_png(h.cg, "build/dv-preview-swap.png");
    host_calendar(&c, lw + 40, 60);
    host_png(h.cg, "build/dv-preview-dates.png");
    host_column(&c, w - 330, 330, h.h);
    host_menu(&c, h.h);
    host_accounts();
    host_png(h.cg, "build/dv-preview-menu.png");
    host_login(&c, w, h.h);
    host_png(h.cg, "build/dv-preview-login.png");
    host_clip(&c, 0, 0, w, h.h);
    c.fill(&c, 0, 0, w, h.h, DV_C_OVER);
    host_proxies(&c, h.h);
    host_albums(&c, s, 0, 600, h.h);
    host_stranger(&c, s, 0, 560, h.h);
    host_offer(&c, s, 0, 560, h.h);
    host_gifts(&c, s, 0, h.h);
    host_cites(&c, s, 0, 560, h.h);
    host_stickers(&c, s, 0, 560, h.h);
    host_moves(&c, s, 0, 560, h.h);
    host_effects(&c, s, 0, 560, h.h);
    host_links(&c, s, 0, 560, h.h);
    host_above(&c, s, 320, h.h);
    host_slow(&c, s, 320, h.h);
    host_polls(&c, s, 0, 560, h.h);
    host_channel(&c, s, 0, 560, h.h);
    host_pages(&c, s, 0, 560, h.h);
    host_view(&c, s, w, h.h);
    host_portraits(&c, s, w, h.h);
    host_story(&c, s, w, h.h);
    host_storied(&c, s, 560, h.h);
    host_account(&c, h.h);
    host_business(&c, h.h);
    host_finder(&c, h.h);
    host_crop(&c, h.h);
    host_names(&c, s, w, h.h);
    host_moderate(&c);
    host_export(&c);
    host_ask(&c);
    host_png_read();
    host_stats(&c, w, h.h);
    host_article(&c, w, h.h);
    host_media_cg = h.cg;
    host_failed += host_media(&c, s, h.h, host_media_png);
    puts(host_failed ? "preview: FAILED" : "preview: ok");
    CGContextRestoreGState(h.cg);
    for (k = 0; k < DV_FONTS; ++k) {
        CFRelease(h.font[k]);
    }
    CGContextRelease(h.cg);
    CGColorSpaceRelease(space);
    dv_backdrop_free(&chat.backdrop);
    puts("wrote build/dv-preview.png");
    return host_failed;
}

/* ---- The rest of what a front end provides ---- */

void tg_gui_window_set_startup(int (*task)(tg_gui_state *state))
{
    (void)task;
}

void tg_gui_window_startup_status(const char *text)
{
    (void)text;
}

void tg_gui_window_start_iconified(int on)
{
    (void)on;
}

int tg_gui_window_after_update_wait(void)
{
    return 1;
}

void tg_gui_window_avatar_invalidate(unsigned long id_hi, unsigned long id_lo)
{
    (void)id_hi;
    (void)id_lo;
}

void tg_gui_window_photo_cache_file_changed(const char *path)
{
    (void)path;
}

void tg_gui_window_photo_cache_file_removed(const char *path)
{
    (void)path;
}

void tg_gui_window_photo_cache_file_used(const char *path)
{
    (void)path;
}

int tg_gui_window_picture_in_sight(const char *name)
{
    (void)name;
    return 0;
}

void tg_gui_window_clear_drawer(const char *drawer)
{
    (void)drawer;
}
