/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * More of host_preview.c: links that open here, and what messages, pictures
 * and stories show. Not part of any release.
 */

#include "dv.h"
#include "dv_pictures.h"
#include "heard.h"
#include "ilbm.h"
#include "invites.h"
#include "pace.h"
#include "settings.h"

#include "tg_locale.h"
#include "tg_strings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int host_media(dv_canvas *c, tg_gui_state *s, int h,
               void (*png)(const char *path));

static int media_failed;

static void media_is(long got, long want, const char *what)
{
    if (got != want) {
        printf("media: %s: %ld, not %ld\n", what, got, want);
        ++media_failed;
    }
}

static void media_clip(dv_canvas *c, int x, int y, int w, int h)
{
    c->clip_x = x;
    c->clip_y = y;
    c->clip_w = w;
    c->clip_h = h;
}

/* ---- Links ---- */

static void media_link(const char *url, int kind, const char *word,
                       unsigned long lo, unsigned long message)
{
    invites_link is;

    media_is(invites_read(url, &is), kind, url);
    media_is(strcmp(is.word, word), 0, url);
    media_is((long)is.id_lo, (long)lo, url);
    media_is((long)is.message, (long)message, url);
}

static void media_invites(dv_canvas *c, tg_gui_state *s, int h,
                          void (*png)(const char *path))
{
    static settings set;
    static tg_gui_invite is;
    invites_link link;

    media_link("https://t.me/+AbCd_12-x", INVITES_CHAT, "AbCd_12-x", 0UL,
               0UL);
    media_link("t.me/joinchat/AbCd", INVITES_CHAT, "AbCd", 0UL, 0UL);
    media_link("tg://join?invite=AbCd", INVITES_CHAT, "AbCd", 0UL, 0UL);
    media_link("https://T.me/addstickers/Cats_by?x=1", INVITES_SET,
               "Cats_by", 0UL, 0UL);
    media_link("https://t.me/addemoji/Faces", INVITES_EMOJI, "Faces", 0UL,
               0UL);
    media_link("https://t.me/c/1234567/89", INVITES_POST, "", 1234567UL,
               89UL);
    media_link("https://t.me/c/1234567/5/89?single", INVITES_POST, "",
               1234567UL, 89UL);
    media_link("tg://privatepost?channel=1234567&post=89", INVITES_POST, "",
               1234567UL, 89UL);
    media_is(invites_read("https://t.me/c/6000000000/1", &link),
             INVITES_POST, "a large id");
    media_is(link.id_hi == 1UL && link.id_lo == 1705032704UL, 1,
             "in two halves");
    media_is(invites_read("https://t.me/+393331234567", &link), INVITES_NOT,
             "a phone number");
    media_is(invites_read("https://t.me/boost/durov", &link) ==
                     INVITES_BOOST && strcmp(link.word, "durov") == 0 &&
                 invites_read("t.me/durov?boost", &link) == INVITES_BOOST &&
                 strcmp(link.word, "durov") == 0 &&
                 invites_read("tg://boost?domain=durov", &link) ==
                     INVITES_BOOST && strcmp(link.word, "durov") == 0 &&
                 invites_read("https://t.me/boost?c=77", &link) ==
                     INVITES_BOOST && link.id_lo == 77UL &&
                 invites_read("https://t.me/c/77?boost", &link) ==
                     INVITES_BOOST && link.id_lo == 77UL &&
                 invites_read("tg://boost?channel=77", &link) ==
                     INVITES_BOOST && link.word[0] == '\0' &&
                 link.id_lo == 77UL &&
                 invites_read("t.me/durov?boosted", &link) == INVITES_NOT &&
                 invites_read("t.me/c/77/5", &link) == INVITES_POST,
             1, "the links to boost");
    media_is(invites_read("https://t.me/durov/12", &link), INVITES_NOT,
             "a public name");
    media_is(invites_read("https://t.me/c/x", &link), INVITES_NOT, "no id");
    media_is(invites_read("https://example.org/+AbC", &link), INVITES_NOT,
             "another site");

    strcpy(is.title, "Amiga Notizie");
    strcpy(is.about, "Quel che succede nel mondo Amiga, ogni giorno.");
    is.members = 1234UL;
    is.channel = is.request = is.verified = 1;
    invites_show(&is);
    set.page = INVITES_PAGE;
    settings_rows(&set, s, 0);
    media_is(set.info.count, 3, "the card's rows");
    media_is(invites_go() != 0, 1, "its button");
    (void)dv_info_layout(c, &set.info, 319);
    media_clip(c, 0, 0, 319, h);
    dv_info_top_paint(c, settings_title(&set), 1, 0, 0, 319, 0);
    dv_info_paint(c, &set.info, 0, DV_TOP_H, 319, h - DV_TOP_H, 0, -1);
    png("build/dv-preview-invite.png");
    is.paid = 1;
    invites_show(&is);
    media_is(invites_go() == 0, 1, "nothing to press when it is to be paid");
}

/* ---- Messages ---- */

static dv_chat media_chat;

static tg_gui_message *media_message(tg_gui_state *s, unsigned long id,
                                     const char *sender, const char *text,
                                     int own)
{
    tg_gui_message *m = &s->messages[s->message_count++];

    memset(m, 0, sizeof(*m));
    m->id = id;
    m->is_own = own;
    m->read_state = own ? TG_GUI_READ_SEEN : TG_GUI_READ_NONE;
    m->from_id_lo = 5UL;
    strcpy(m->sender, sender);
    strcpy(m->text, text);
    strcpy(m->time, "10:02");
    strcpy(m->clock, "10:02");
    m->day = s->today;
    return m;
}

static void media_begin(tg_gui_state *s)
{
    s->message_count = 0;
    s->channel = 0;
    dv_backdrop_free(&media_chat.backdrop);
    memset(&media_chat, 0, sizeof(media_chat));
}

static void media_paint(dv_canvas *c, tg_gui_state *s, int w, int h)
{
    media_clip(c, 0, 0, w, h);
    dv_chat_paint(c, &media_chat, s, 0, 0, w, h, 0);
}

/* How many places of a chat 2 pixels apart have `kind`. */
static long media_spots(dv_canvas *c, tg_gui_state *s, int w, int h, int kind)
{
    static dv_spot at;
    long n = 0L;
    int x;
    int y;

    for (y = 0; y < h; y += 2) {
        for (x = 0; x < w; x += 2) {
            n += dv_chat_spot(c, &media_chat, s, w, h, 0, x, y, &at) &&
                 at.kind == kind;
        }
    }
    return n;
}

static void media_signed(dv_canvas *c, tg_gui_state *s, int w, int h,
                         void (*png)(const char *path))
{
    tg_gui_message *m;
    int wide;

    media_begin(s);
    m = media_message(s, 1UL, "Amiga Notizie", "Un post.", 0);
    m->is_post = m->has_views = 1U;
    m->views = 1234UL;
    strcpy(m->time, "1.2K  10:02");
    media_paint(c, s, w, h);
    wide = media_chat.box[0].bw;
    strcpy(m->author, "Ada");
    media_paint(c, s, w, h);
    media_is(media_chat.box[0].bw > wide, 1, "who signed it is by the time");
    media_is(dv_time_views_at(c, m, 60) ||
                 dv_time_views_at(c, m, 75), 1, "the views have a place");
    media_is(dv_time_views_at(c, m, 5), 0, "not on the time");
    strcpy(m->author, "Un nome che non finisce mai, e poi mai, no");
    media_paint(c, s, w, h);
    media_is(media_chat.box[0].bw < 310, 1, "a long name is cut");
    media_is(media_spots(c, s, w, h, DV_SPOT_VIA), 0, "by no bot");
    m = media_message(s, 2UL, "Lallo", "Trovato con un bot.", 0);
    m->is_post = 1U;
    strcpy(m->via, "wiki");
    m = media_message(s, 3UL, "", "Anche questo.", 1);
    strcpy(m->via, "wiki");
    media_paint(c, s, w, h);
    media_is(media_spots(c, s, w, h, DV_SPOT_VIA) > 100L, 1,
             "the bot can be clicked");
    png("build/dv-preview-signed.png");
}

/* How many round corners were drawn in a colour. */
static unsigned long media_rgb;
static long media_seen;
static void (*media_real)(dv_canvas *c, int x, int y, int w, int h,
                          const unsigned char *pixels, int stride);
static void media_argb(dv_canvas *c, int x, int y, int w, int h,
                       const unsigned char *pixels, int stride)
{
    media_seen += (((unsigned long)pixels[1] << 16) |
                   ((unsigned long)pixels[2] << 8) | pixels[3]) == media_rgb;
    media_real(c, x, y, w, h, pixels, stride);
}

static long media_count(dv_canvas *c, tg_gui_state *s, int w, int h,
                        unsigned long rgb)
{
    media_rgb = rgb;
    media_seen = 0L;
    media_real = c->argb;
    c->argb = media_argb;
    media_paint(c, s, w, h);
    c->argb = media_real;
    return media_seen;
}

static void media_unheard(dv_canvas *c, tg_gui_state *s, int w, int h,
                          void (*png)(const char *path))
{
    tg_gui_message *m;
    long was;

    media_begin(s);
    m = media_message(s, 1UL, "Lallo", "[Voice 0:07 (24 KB)]", 0);
    m->has_document = 1;
    m->playable = 2;
    was = media_count(c, s, w, h, DV_C_ACTIVE);
    m->unheard = 1U;
    media_is(media_count(c, s, w, h, DV_C_ACTIVE) > was, 1,
             "the dot of a voice nobody played");
    png("build/dv-preview-unheard.png");
}

/* A video message: a circle on nothing, how long it is and that nobody has
   seen it; with something to answer it is in a bubble. */
static void media_round(dv_canvas *c, tg_gui_state *s, int w, int h,
                        void (*png)(const char *path))
{
    static dv_canvas bare;
    tg_gui_message *m;
    dv_cell at;
    int k;

    bare = *c;
    media_begin(s);
    s->inline_photos = 1;
    for (k = 0; k < 2; ++k) {
        m = media_message(s, (unsigned long)k + 1UL, "Lallo",
                          "[Video 0:12 384x384 (900 KB)]", k);
        m->has_document = 1;
        m->playable = 1;
        m->round = 1U;
        m->unheard = 1U;
        m->has_photo = 1;
        m->photo_id_lo = 1UL;
        m->photo_width = 384UL;
        m->photo_height = 384UL;
        if (k == 1) {
            strcpy(m->reply_text, "Lallo: ci sei?");
        }
    }
    media_paint(c, s, w, h);
    png("build/dv-preview-round.png");
    media_is(dv_chat_media(&media_chat, h, 0, 0, &at), 1, "it can be played");
    media_is(at.w == 240 && at.h == 240, 1, "as wide as high");
    *c = bare;
}

/* What can be seen once: a veil and a note, then only a line. */
static void media_once(dv_canvas *c, tg_gui_state *s, int w, int h,
                       void (*png)(const char *path))
{
    const char *labels[TG_GUI_CTX_ITEMS_MAX];
    int ids[TG_GUI_CTX_ITEMS_MAX];
    tg_gui_message *m;
    int bad = 0;
    int n;
    int k;

    media_begin(s);
    s->inline_photos = 1;
    for (k = 0; k < 4; ++k) {
        m = media_message(s, (unsigned long)k + 1UL, "Lallo",
                          k == 0   ? "[Photo]"
                          : k == 1 ? "[Video 0:12 640x360 (900 KB)]"
                          : k == 2 ? "[Voice 0:07 (24 KB)]"
                                   : "[Photo]",
                          0);
        m->has_photo = k != 2;
        m->photo_only = k == 0 || k == 3;
        m->has_document = k == 1 || k == 2;
        m->playable = k == 1 ? 1 : k == 2 ? 2 : 0;
        m->photo_hidden = k != 2;
        m->photo_id_lo = k != 2;
        m->photo_width = 320UL;
        m->photo_height = 150UL;
        m->unheard = 1U;
        m->ttl = k == 1 ? 30UL : 0x7fffffffUL;
    }
    tg_gui_message_gone(&s->messages[3], 0);
    media_is(strcmp(s->messages[3].text, TG_STR(MSG_M_GONE_PHOTO)) == 0 &&
                 s->messages[3].is_system && !s->messages[3].has_photo,
             1, "a photo that was seen is a line");
    media_paint(c, s, w, h);
    png("build/dv-preview-once.png");
    s->ctx_msg = 0;
    n = tg_gui_context_items(s, labels, ids);
    for (k = 0; k < n; ++k) {
        bad += ids[k] == TG_GUI_CTX_SAVE_PHOTO ||
               ids[k] == TG_GUI_CTX_FORWARD_TO;
    }
    media_is(bad, 0, "it is neither kept nor sent on");
}

/* Any part of a picture, cut out and turned, and the box that has it. */
static void media_crop(dv_canvas *c, int h, void (*png)(const char *path))
{
    static dv_crop v;
    static dv_send b;
    static unsigned char small[96 * 64 * 3];
    unsigned char *rgb = (unsigned char *)malloc(400U * 200U * 3U);
    const unsigned char *got;
    int bad = 0;
    int what;
    int step;
    int w;
    int tall;
    int k;

    for (k = 0; rgb != 0 && k < 400 * 200; ++k) { /* where each pixel is */
        rgb[k * 3] = (unsigned char)(k % 400 / 2);
        rgb[k * 3 + 1] = (unsigned char)(k / 400);
        rgb[k * 3 + 2] = 128U;
    }
    if (rgb == 0 || dv_crop_begin_any(&v, rgb, 400, 200) != 0) {
        media_is(1, 0, "no memory for a picture to cut");
        return;
    }
    v.cancel = TG_STR(MSG_W_CANCEL);
    v.go = TG_STR(MSG_X_DONE);
    media_is(v.at.w * 1000 + v.at.h, 416208, "a picture of 400 x 200");
    media_is(v.side * 1000 + v.tall, 400200, "all of it at first");
    media_is(dv_crop_at(c, &v, 12 + 415, 12 + 104), DV_CROP_SIDE + 2,
             "its right side");
    media_is(dv_crop_at(c, &v, 12 + 200, 12 + 1), DV_CROP_SIDE + 1,
             "its top");
    media_is(dv_crop_at(c, &v, 20, 12 + 208 + 28), DV_CROP_TURN,
             "the button that turns it");
    dv_crop_hold(&v, DV_CROP_SIDE + 2, 12 + 416, 100);
    (void)dv_crop_drag(&v, 12 + 208, 30); /* only across */
    media_is(v.side * 1000 + v.tall, 200200, "half of it");
    dv_crop_hold(&v, DV_CROP_CORNER, 12, 12);
    (void)dv_crop_drag(&v, 12 + 104, 12 + 52);
    media_is(v.x * 1000 + v.y, 100050, "its first corner moved");
    media_is(v.side * 1000 + v.tall, 100150, "and the others stay");
    media_clip(c, 0, 0, 900, h);
    c->fill(c, 0, 0, 900, h, DV_C_MUTED);
    dv_crop_paint(c, &v, 10, 10, DV_CROP_TURN, 0);
    media_is(dv_crop_turn(&v), 0, "a quarter to the left");
    media_is(v.w * 1000 + v.h, 200400, "as wide as it was high");
    media_is(v.x * 1000 + v.y, 50200, "the part went with it");
    media_is(v.side * 1000 + v.tall, 150100, "turned as well");
    got = dv_crop_taken(&v, &w, &tall);
    media_is(w * 1000 + tall, 150100, "the part, cut out");
    /* the first was at the top of the right side: 199, 50 */
    media_is(got[0] == 99 && got[1] == 50 &&
                 got[(150 * 100 - 1) * 3] == 50 &&
                 got[(150 * 100 - 1) * 3 + 1] == 199,
             1, "its first and last pixels");
    dv_crop_end(&v);
    rgb = (unsigned char *)calloc(1, 90U * 40U * 3U);
    if (rgb != 0 && dv_crop_begin_any(&v, rgb, 90, 40) == 0) {
        v.cancel = v.go = "";
        for (what = DV_CROP_MOVE; what < DV_CROP_SIDE + 4; ++what) {
            for (step = -600; step <= 600; step += 97) {
                dv_crop_hold(&v, what, 200, 100);
                (void)dv_crop_drag(&v, 200 + step, 100 - step / 2);
                bad += v.x < 0 || v.y < 0 || v.side < v.least ||
                       v.tall < v.least || v.x + v.side > v.w ||
                       v.y + v.tall > v.h;
                bad += what == DV_CROP_MOVE && dv_crop_turn(&v) != 0;
            }
        }
        dv_crop_end(&v);
    }
    media_is(bad, 0, "parts out of the picture");
    memset(small, 90, sizeof(small));
    memset(&b, 0, sizeof(b));
    b.title = TG_STR(MSG_W_SEND_PHOTO);
    b.rgb = small;
    b.w = 96;
    b.h = 64;
    b.edits = 1;
    b.compress = TG_STR(MSG_M_COMPRESS);
    dv_send_top_paint(c, &b, 480, 10, DV_SEND_W, dv_send_top_h(&b), 0);
    media_is(dv_send_top_at(&b, DV_SEND_W, dv_send_top_h(&b), 180, 80, 0),
             DV_SEND_EDIT,
             "the picture is changed with a click");
    media_is(dv_send_top_at(&b, DV_SEND_W, dv_send_top_h(&b), 180,
                            dv_send_top_h(&b) - 10, 0),
             DV_SEND_SWITCH, "the switch is still there");
    png("build/dv-preview-croppart.png");
}

/* What a link leads to is a video: its picture plays it. */
static void media_page_film(dv_canvas *c, tg_gui_state *s, int w, int h,
                            void (*png)(const char *path))
{
    tg_gui_message *m;

    media_begin(s);
    s->inline_photos = 1;
    m = media_message(s, 1UL, "Lallo",
                      "http://a.example/v\n[Link: Example - A film]\nWords.",
                      0);
    m->has_photo = 1;
    m->photo_is_link = 1;
    m->photo_id_lo = 1UL;
    m->photo_width = 640UL;
    m->photo_height = 360UL;
    media_paint(c, s, w, h);
    media_is(media_spots(c, s, w, h, DV_SPOT_PAGE_FILM), 0,
             "no video, no button");
    m->page_film = 1U;
    m->page_secs = 72UL;
    media_paint(c, s, w, h);
    png("build/dv-preview-pagefilm.png");
    media_is(media_spots(c, s, w, h, DV_SPOT_PAGE_FILM) > 0, 1,
             "the page's video is played");
}

/* A message with a fact check has a line to read it; what was given, with
   its words and code, is all on the pill. */
static void media_told(dv_canvas *c, tg_gui_state *s, int w, int h,
                       void (*png)(const char *path))
{
    tg_gui_message *m;

    media_begin(s);
    m = media_message(s, 1UL, "", "Zoe sent a gift: Telegram Premium for "
                                  "3 months\nHappy birthday!\n"
                                  "t.me/giftcode/abcdef", 0);
    m->is_system = 1;
    m = media_message(s, 2UL, "Lallo", "The moon is made of cheese.", 0);
    media_paint(c, s, w, h);
    media_is(media_spots(c, s, w, h, DV_SPOT_FACT), 0, "nothing to check");
    m->fact = 1U;
    media_paint(c, s, w, h);
    png("build/dv-preview-told.png");
    media_is(media_spots(c, s, w, h, DV_SPOT_FACT) > 0, 1,
             "a fact check can be read");
}

/* The viewer's buttons, a picture turned, and one for the clipboard. */
static void media_viewer(dv_canvas *c, tg_gui_state *s, int w, int h,
                         void (*png)(const char *path))
{
    static dv_view v;
    static const unsigned char three[] = {1, 0, 0, 2, 0, 0, 3, 0, 0,
                                          4, 0, 0, 5, 0, 0, 6, 0, 0};
    static const int does[] = {DV_VIEW_DELETE, DV_VIEW_COPY, DV_VIEW_GO};
    unsigned long size = 0UL;
    unsigned char *out = dv_picture_quarter(three, 3, 2);
    int k;

    media_is(out != 0 && out[0] == 3 && out[3] == 6 && out[6] == 2 &&
                 out[15] == 4,
             1, "a quarter to the left");
    free(out);
    out = ilbm_make(three, 3, 2, &size);
    media_is(size == 48UL + 2UL * 24UL * 2UL && out != 0 &&
                 memcmp(out, "FORM", 4U) == 0 && out[7] == size - 8UL &&
                 out[28] == 24U,
             1, "a picture for the clipboard");
    /* 1, 2, 3: the lowest plane of red, then the next */
    media_is(out != 0 && out[48] == 0xa0U && out[50] == 0x60U &&
                 out[48 + 48] == 0x40U && out[48 + 48 + 4] == 0xe0U,
             1, "its planes");
    free(out);
    memset(&v, 0, sizeof(v));
    strcpy(v.name, "Lallo");
    v.natural_w = 400;
    v.natural_h = 300;
    v.percent = -1;
    v.mine = 1;
    media_clip(c, 0, 0, w, h);
    dv_view_paint(c, &v, s, 0, 0, w, h, DV_VIEW_TURN);
    png("build/dv-preview-view-does.png");
    for (k = 0; k < 3; ++k) {
        media_is(dv_view_at(&v, w, h, w - 6 - 8 - (3 - k) * 46 - 20, 30),
                 does[k], "a button beside the cross");
    }
    media_is(dv_view_at(&v, w, h, w - 116, h - 30), DV_VIEW_TURN, "turn");
    media_is(dv_view_at(&v, w, h, 28, 28), DV_VIEW_PHOTO, "one size");
    v.sizes = 1;
    media_is(dv_view_at(&v, w, h, 28, 28), DV_VIEW_PHOTO, "no choice of it");
    v.sizes = 3;
    v.size_at = 1;
    dv_view_paint(c, &v, s, 0, 0, w, h, DV_VIEW_SIZE + 2);
    png("build/dv-preview-view-sizes.png");
    for (k = 0; k < 3; ++k) {
        media_is(dv_view_at(&v, w, h, 28 + k * 46, 28), DV_VIEW_SIZE + k,
                 "a size it comes in");
    }
    media_is(dv_view_at(&v, w, h, 28 + 3 * 46, 28), DV_VIEW_PHOTO,
             "and no more");
    for (k = 0; k < DV_THEMES; ++k) { /* the bar is told from its ground */
        dv_theme(k);
        media_is(dv_dark_is(DV_C_BG), k == DV_NIGHT || k == 3,
                 "which themes are dark");
        media_is(dv_dark_is(dv_wall_ground()), k == DV_NIGHT || k == 3,
                 "and so is what is behind their messages");
    }
    dv_theme(DV_DAY);
    v.film = 1;
    media_is(dv_view_at(&v, w, h, w - 116, h - 30) == DV_VIEW_TURN, 0,
             "a video is not turned");
    media_is(dv_view_at(&v, w, h, 28, 28) < DV_VIEW_SIZE, 1,
             "a video has one size");
    media_is(dv_view_at(&v, w, h, w - 120, 30), DV_VIEW_DELETE,
             "but deleted");
}

/* ---- What is heard ---- */

/* A tone, as many samples as are left of it. */
typedef struct media_tone {
    long at;
    long all;
    int channels;
} media_tone;

static long media_pull(void *from, short *pcm, long n)
{
    media_tone *t = (media_tone *)from;
    long k;
    int ch;

    n = n > 700L ? 700L : n; /* never all that is asked for */
    n = n > t->all - t->at ? t->all - t->at : n;
    for (k = 0L; k < n; ++k) {
        long in = (t->at + k) % 73L; /* a triangle, 73 samples long */
        long v = (in < 37L ? in : 73L - in) * 500L - 9000L;

        for (ch = 0; ch < t->channels; ++ch) {
            *pcm++ = (short)(ch != 0 ? -v : v);
        }
    }
    t->at += n;
    return n;
}

static void media_pace(int percent, int channels)
{
    static short got[2 * 1000];
    media_tone t;
    pace *p = pace_new(32000UL, channels, percent);
    long all = 0L;
    long turns = 0L;
    long worst = 0L;
    long n;
    long k;
    int was = 0;

    t.at = 0L;
    t.all = 64000L;
    t.channels = channels;
    if (p == 0) {
        media_is(0, 1, "a pace");
        return;
    }
    while ((n = pace_pull(p, media_pull, &t, got, 1000L)) > 0L) {
        for (k = 0L; k < n; ++k) {
            int v = got[k * channels];

            turns += v >= 0 && was < 0;
            worst = labs((long)v - was) > worst && all + k > 0L
                        ? labs((long)v - was)
                        : worst;
            was = v;
            if (channels == 2 && got[2 * k + 1] != -v &&
                labs((long)got[2 * k + 1] + v) > 1L) {
                worst = 99999L;
            }
        }
        all += n;
    }
    k = 64000L * 100L / percent;
    media_is(all > k - 1000L && all < k + 1500L, 1, "how long it is");
    k = all / 73L; /* as high as it was */
    media_is(turns > k - k / 50L - 2L && turns < k + k / 50L + 2L, 1,
             "how high it is");
    media_is(worst < 1200L, 1, "without a click");
    pace_again(p);
    media_is(pace_pull(p, media_pull, &t, got, 1000L), 0, "nothing more");
    pace_free(p);
}

/* The songs of a chat, one after the other: messages 2, 4 and 5 of five. */
static void media_songs(dv_canvas *c, tg_gui_state *s, int w, int h,
                        void (*png)(const char *path))
{
    static dv_hear v = {"Lotus II - Theme", "AmigaIta", "1:07", "1x", 0, 0,
                        380,                1,          0,      1,    2, 1};
    unsigned long seen = 0UL;
    int at;
    int k;

    media_begin(s);
    for (k = 1; k <= 5; ++k) {
        tg_gui_message *m = media_message(s, (unsigned long)k, "Lallo",
                                          "[Audio]", 0);

        m->playable = k == 2 || k == 4 || k == 5 ? 3 : 0;
    }
    media_is(heard_read("heard=100 100 0 0"), 1, "one after the other");
    media_is(heard_beside(s, 2UL, 1, 0), 3, "the next song");
    media_is(heard_beside(s, 4UL, -1, 0), 1, "the one before");
    media_is(heard_beside(s, 5UL, 1, 1), -1, "the last one");
    media_is(heard_beside(s, 77UL, 1, 1), -1, "from another place");
    heard_repeat_next();
    media_is(heard_beside(s, 5UL, 1, 1), 1, "the first again");
    media_is(heard_beside(s, 2UL, -1, 0), 4, "and the last");
    heard_repeat_next();
    media_is(heard_beside(s, 4UL, 1, 1), 3, "the same again");
    media_is(heard_beside(s, 4UL, 1, 0), 4, "unless asked");
    heard_repeat_next();
    heard_shuffle_turn();
    heard_begins(4UL);
    at = 3;
    for (k = 0; k < 2 && at >= 0; ++k) {
        at = heard_beside(s, s->messages[at].id, 1, 1);
        if (at >= 0) {
            seen |= 1UL << at;
            heard_begins(s->messages[at].id);
        }
    }
    media_is((long)seen, (1L << 1) | (1L << 4), "each of the others once");
    media_is(at >= 0 && heard_beside(s, s->messages[at].id, 1, 1) == -1, 1,
             "then no more");
    media_is(at >= 0 && heard_beside(s, s->messages[at].id, -1, 0) ==
                            (at == 1 ? 4 : 1),
             1, "back to what was heard");
    media_is(heard_read("heard=100 100 0 0"), 1, "as it was");
    media_clip(c, 0, 0, w, h);
    dv_hear_paint(c, &v, 0, 0, w, DV_HEAR_SHUFFLE);
    media_clip(c, 0, 60, w, DV_HEAR_H);
    dv_hear_paint(c, &v, 0, 60, 300, 0);
    png("build/dv-preview-songs.png");
    media_is(dv_hear_at(&v, w, 10), DV_HEAR_PREV, "back");
    media_is(dv_hear_at(&v, w, 50), DV_HEAR_HOLD, "hold");
    media_is(dv_hear_at(&v, w, 80), DV_HEAR_NEXT, "on");
    media_is(dv_hear_at(&v, w, 130), DV_HEAR_SHOW, "its message");
    media_is(dv_hear_at(&v, w, w - 5), DV_HEAR_END, "over");
    for (at = 0, k = 0; k < w; ++k) {
        int what = dv_hear_at(&v, w, k);

        at |= 1 << what;
    }
    media_is(at, 0x37e, "each has its place");
    v.song = 0;
    media_is(dv_hear_at(&v, w, 10), DV_HEAR_HOLD, "a voice has none");
}

/* A story while its reply is typed, and one's own; and a picture made into
   one. */
static void media_story(dv_canvas *c, int w, int h,
                        void (*png)(const char *path))
{
    static dv_story v;
    static const unsigned char red[3 * 2 * 3] = {255, 0, 0, 255, 0, 0, 255, 0,
                                                 0,   255, 0, 0, 255, 0, 0,
                                                 255, 0, 0};
    unsigned char *page;
    int x;
    int y;

    memset(&v, 0, sizeof(v));
    strcpy(v.who.name, "Ada");
    strcpy(v.who.initials, "A");
    strcpy(v.when, "1 hour ago");
    v.count = 2;
    v.percent = -1;
    v.volume = -1;
    v.answers = 1;
    v.link = 1;
    v.views = -1L;
    v.typed = "";
    v.note = "...";
    media_clip(c, 0, 0, w, h);
    dv_story_paint(c, &v, 0, 0, w, h, DV_STORY_REACT + 2);
    x = v.at.x + v.at.w - 10;
    y = v.at.y + v.at.h + 30;
    media_is(dv_story_at(&v, w, h, x, y), DV_STORY_HEART, "nothing typed");
    v.typed = "What a view, and what a long answer it gets from here";
    dv_story_paint(c, &v, 0, 0, w, h, DV_STORY_REACT + 2);
    png("build/dv-preview-story-reply.png");
    media_is(dv_story_at(&v, w, h, x, y), DV_STORY_SEND, "send the reply");
    media_is(dv_story_at(&v, w, h, v.at.x + 40, y), DV_STORY_REPLY,
             "its field");
    media_is(dv_story_at(&v, w, h, v.at.x + v.at.w / 2,
                         v.at.y + v.at.h - 30),
             DV_STORY_REACT + DV_STORY_REACTS / 2, "a reaction");
    media_is(dv_story_at(&v, w, h, v.at.x + 40, v.at.y + 200), DV_STORY_STOP,
             "enough typed");
    v.typed = 0;
    media_is(dv_story_at(&v, w, h, v.at.x + v.at.w - 60, v.at.y + 30),
             DV_STORY_LINK, "its address");
    v.volume = 100;
    media_is(dv_story_at(&v, w, h, v.at.x + v.at.w - 60, v.at.y + 30) * 100 +
                 dv_story_at(&v, w, h, v.at.x + v.at.w - 90, v.at.y + 30),
             DV_STORY_LINK * 100 + DV_STORY_SOUND, "beside the sound");
    v.answers = 0;
    v.views = 12L;
    v.loved = 3L;
    dv_story_paint(c, &v, 0, 0, w, h, DV_STORY_VIEWS);
    png("build/dv-preview-story-own.png");
    media_is(dv_story_at(&v, w, h, x, y), DV_STORY_VIEWS, "who saw it");
    dv_story_free(&v);
    page = dv_story_page(red, 3, 2, 72, 128);
    media_is(page != 0 && page[0] < 40 && page[(64 * 72 + 36) * 3] == 255, 1,
             "a wide picture in the middle of one");
    free(page);
}

static void media_heard(void)
{
    char line[HEARD_LINE];

    media_pace(150, 1);
    media_pace(200, 1);
    media_pace(200, 2);
    heard_pace_next(1);
    media_is(heard_pace(1) == 150 && heard_pace(0) == 100, 1, "its pace");
    heard_write(line);
    heard_pace_next(1);
    heard_pace_next(1);
    media_is(heard_pace(1), 100, "as it is again");
    media_is(heard_read(line) && heard_pace(1) == 150, 1, "remembered");
    media_is(heard_read("heard=77 200") && heard_pace(0) == 100 &&
                 heard_pace(1) == 200,
             1, "no other pace");
    media_is(heard_read("theme=1"), 0, "another's line");
}

int host_media(dv_canvas *c, tg_gui_state *s, int h,
               void (*png)(const char *path))
{
    media_failed = 0;
    media_invites(c, s, h, png);
    media_signed(c, s, 560, h, png);
    media_unheard(c, s, 560, h, png);
    media_round(c, s, 560, h, png);
    media_told(c, s, 560, h, png);
    media_page_film(c, s, 560, h, png);
    media_crop(c, h, png);
    media_once(c, s, 560, h, png);
    media_viewer(c, s, 640, h, png);
    media_heard();
    media_songs(c, s, 560, h, png);
    media_story(c, 560, h, png);
    return media_failed;
}
