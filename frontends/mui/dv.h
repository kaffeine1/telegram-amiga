/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The desktop view: the chat list, the header and the messages drawn with
 * the measures and the colours of Telegram Desktop's day theme, on any
 * truecolour surface. It knows no toolkit: the caller gives a canvas (five
 * calls), a rectangle and a scroll position. The MUI client's classes use
 * it on the Amiga; host_preview.c uses it on a Mac, to compare the two
 * programs side by side.
 */

#ifndef DV_H
#define DV_H

#include "tg_gui.h"
#include "tg_gui_session.h"

/* ---- Measures, in pixels at 100% ---- */

#define DV_LIST_W 300 /* the chat list as the window opens; 260 at least */
#define DV_LIST_MIN_W 260
#define DV_CHAT_MIN_W 380
#define DV_TOP_H 54 /* the header, and the search box's strip */
#define DV_COMPOSE_H 46
#define DV_ROW_H 62
#define DV_ROW_FORUM_H 80 /* with the line of its topics */
#define DV_ROW_TAGS_H 18  /* and this much more with its folders' tags */
#define DV_ROW_TAG_H 15
#define DV_ROW_PAD_X 10
#define DV_ROW_PAD_Y 8
#define DV_ROW_PHOTO 46
#define DV_ROW_TEXT_X 68
#define DV_ROW_NAME_Y 10
#define DV_ROW_TEXT_Y 34
#define DV_ROW_TOPICS_Y 32
#define DV_ROW_FORUM_TEXT_Y 54
#define DV_LIST_BACK_H 44    /* over the Archive: the way back */
#define DV_LIST_ARCHIVE (-2) /* the row over the chats, not one of them */
#define DV_LIST_STORIES (-3) /* and the one over that */
#define DV_BADGE_H 19
#define DV_BADGE_PAD 5
#define DV_BUBBLE_R 16
#define DV_BUBBLE_R_SMALL 6
#define DV_MSG_PAD_X 11
#define DV_MSG_PAD_Y 8
#define DV_MSG_MAX_W 430
#define DV_MSG_SIDE 16      /* the bubble from its side of the window */
#define DV_MSG_FAR 56       /* ...and from the other side */
#define DV_MSG_PHOTO 33     /* the sender's picture in a group */
#define DV_MSG_PHOTO_X 14
#define DV_MSG_PHOTO_SKIP 40
#define DV_SCROLL_W 12

/* ---- Colours ---- */

/* As Telegram Desktop's own two palettes have them, or in the colours of
   Workbench 3.1 (grey) and 1.3 (blue). */
extern unsigned long dv_color[];
#define DV_DAY 0
#define DV_NIGHT 1
#define DV_GREY 2
#define DV_BLUE 3
#define DV_THEMES 4
void dv_theme(int theme);
/* Three colours that tell it from the others: the ground, others' bubbles
   and one's own. */
void dv_theme_swatch(int theme, unsigned long *rgb);
/* What is blue in the first two, in another colour: 0 = as it is. */
#define DV_TINTS 8
unsigned long dv_tint_rgb(int k);
unsigned long dv_tint(unsigned long color, int tint);
void dv_accent(int tint);
#define DV_C_BG dv_color[0]
#define DV_C_FG dv_color[1]
#define DV_C_SUB dv_color[2]
#define DV_C_OVER dv_color[3]
#define DV_C_ACTIVE dv_color[4]
#define DV_C_ACTIVE_TEXT dv_color[5]
#define DV_C_BOLD dv_color[6]
#define DV_C_LINE dv_color[7] /* a line of shadow over the ground */
#define DV_C_ROW_ACTIVE dv_color[8]
#define DV_C_MUTED dv_color[9]
#define DV_C_SENT dv_color[10]
#define DV_C_DRAFT dv_color[11]
#define DV_C_IN dv_color[12]
#define DV_C_OUT dv_color[13]
#define DV_C_IN_DATE dv_color[14]
#define DV_C_OUT_DATE dv_color[15]
#define DV_C_IN_SHADOW dv_color[16]
#define DV_C_OUT_SHADOW dv_color[17]
#define DV_C_OUT_SERVICE dv_color[18]
#define DV_C_OUT_LINK dv_color[19]
#define DV_C_IN_REPLY dv_color[20]
#define DV_C_OUT_REPLY dv_color[21]
#define DV_C_IN_MONO dv_color[22]
#define DV_C_OUT_MONO dv_color[23]
#define DV_C_SERVICE dv_color[24] /* with DV_A_SERVICE */
#define DV_C_ICON dv_color[25]
#define DV_C_SELECTED dv_color[26] /* behind a selected text */
#define DV_C_OUT_FILE dv_color[27] /* a file's round button, a voice's bars */
#define DV_C_OUT_WAVE dv_color[28] /* the ones not heard yet */
#define DV_C_IN_WAVE dv_color[29]
#define DV_C_HOLE dv_color[30] /* a photo on its way */
#define DV_C_EDGE dv_color[31] /* round a menu or a box */
#define DV_C_BUTTON_OVER dv_color[32]
#define DV_C_LIT dv_color[33] /* where a file may be dropped */
#define DV_C_RAIL dv_color[34] /* the folders, at the left */
#define DV_C_RAIL_ACTIVE dv_color[35]
#define DV_C_RAIL_OVER dv_color[36]
#define DV_C_RAIL_FG dv_color[37]
#define DV_C_RAIL_FG_ACTIVE dv_color[38]
#define DV_C_RAIL_ICON dv_color[39]
#define DV_C_WALL_1 dv_color[40] /* the chat's own ground: four that melt */
#define DV_C_WALL_2 dv_color[41]
#define DV_C_WALL_3 dv_color[42]
#define DV_C_WALL_4 dv_color[43]
#define DV_C_UNREAD dv_color[44] /* the line over the new messages */
#define DV_C_UNREAD_FG dv_color[45]
#define DV_C_ON dv_color[46] /* what is written on DV_C_ACTIVE */
#define DV_C_ROW_FG dv_color[47] /* the same on DV_C_ROW_ACTIVE */
#define DV_C_RAIL_ON dv_color[48] /* in the badges of the folders */
#define DV_COLORS 49
#define DV_A_SERVICE 127
int dv_dark(void); /* the ground is */
int dv_dark_is(unsigned long rgb);

/* The colours of one chat's messages (dv_dress.c): what is worn is that of
   the open chat. Between begin and end the table above has them, for a
   message of one's own or not, `at` of `of` from the top. */
typedef struct dv_dress {
    int is; /* 0 = the window's own */
    unsigned long accent; /* what is blue */
    unsigned long own;    /* the same in one's own messages, */
    int colors;           /* these behind them, from the top down */
    unsigned long color[4];
} dv_dress;
void dv_dress_wear(const dv_dress *d); /* 0 = none */
const dv_dress *dv_dress_worn(void);
void dv_dress_begin(const dv_dress *d, int own, int at, int of);
void dv_dress_end(void);

/* ---- The canvas ---- */

#define DV_FONT_TEXT 0
#define DV_FONT_BOLD 1
#define DV_FONT_ITALIC 2
#define DV_FONT_MONO 3
#define DV_FONT_SMALL 4 /* the unread badge */
#define DV_FONT_TITLE 5 /* larger: the login's titles */
#define DV_FONTS 6

typedef struct dv_canvas dv_canvas;
struct dv_canvas {
    void *ctx;
    void (*fill)(dv_canvas *c, int x, int y, int w, int h, unsigned long rgb);
    /* four bytes a pixel, alpha first and not multiplied in, over what is
       there */
    void (*argb)(dv_canvas *c, int x, int y, int w, int h,
                 const unsigned char *pixels, int stride);
    void (*rgb)(dv_canvas *c, int x, int y, int w, int h,
                const unsigned char *pixels, int stride);
    void (*text)(dv_canvas *c, int font, unsigned long rgb, int x,
                 int baseline, const char *text, unsigned long len);
    int (*width)(dv_canvas *c, int font, const char *text,
                 unsigned long len);
    /* What pictures there are, size x size (or w x h) tight RGB; 0 = none
       yet. Either call may be missing. */
    const unsigned char *(*avatar)(dv_canvas *c, unsigned long id_hi,
                                   unsigned long id_lo, int size);
    const unsigned char *(*photo)(dv_canvas *c, const tg_gui_message *m,
                                  int w, int h);
    /* the same for a sticker, four bytes a pixel as argb takes them */
    const unsigned char *(*sticker)(dv_canvas *c, const tg_gui_message *m,
                                    int w, int h);
    /* a GIF as it is now, that fills w x h, four bytes a pixel; 0 = none
       yet. May be missing. */
    const unsigned char *(*gif)(dv_canvas *c, unsigned long id_hi,
                                unsigned long id_lo, int w, int h);
    /* a custom emoji by its slot, size x size, four bytes a pixel; *inked =
       only its shape counts, in the colour of the text */
    const unsigned char *(*own)(dv_canvas *c, int slot, int size, int *inked);
    /* 1 = this emoji, alone in a message, is a drawing that moves: its
       document. May be missing. */
    int (*face)(dv_canvas *c, unsigned long index, unsigned long *id_hi,
                unsigned long *id_lo);
    /* Told where a sticker (or, own = 1, a custom emoji; 2, an emoji alone
       in a message, which moves once) was painted: it may move there; ink = its colour when only its shape counts, or -1. May be
       missing. */
    void (*spot)(dv_canvas *c, int own, unsigned long id_hi,
                 unsigned long id_lo, int x, int y, int w, int h, long ink);
    int flat; /* every sticker in the colours given, whatever it is */
    /* a voice message's wave as `count` bars from 0 to 31; 0 = not known */
    int (*wave)(unsigned long message_id, unsigned char *bars, int count);
    int ascent[DV_FONTS];
    int height[DV_FONTS];
    /* Nothing outside shows: the backend cuts there, the views skip what
       falls wholly outside. */
    int clip_x;
    int clip_y;
    int clip_w;
    int clip_h;
};

/* ---- Shapes and text (dv_draw.c) ---- */

int dv_seen(const dv_canvas *c, int x, int y, int w, int h);
void dv_blend(dv_canvas *c, int x, int y, int w, int h, unsigned long rgb,
              int alpha);
/* Smooth corners: their radii from the top left one, clockwise. */
void dv_round(dv_canvas *c, int x, int y, int w, int h, int r0, int r1,
              int r2, int r3, unsigned long rgb, int alpha);
void dv_picture_round(dv_canvas *c, int x, int y, int w, int h, int r0,
                      int r1, int r2, int r3, const unsigned char *rgb);
#define DV_DISC_MAX 240
void dv_picture_disc(dv_canvas *c, int x, int y, int d,
                     const unsigned char *rgb);
/* The point of a bubble at its bottom corner (x, y), to the left (-1) or to
   the right (1). */
void dv_tail(dv_canvas *c, int x, int y, int side, unsigned long rgb);
void dv_userpic(dv_canvas *c, int x, int y, int size, int color,
                const char *initials, unsigned long id_hi,
                unsigned long id_lo);
/* The same, a rounded square: a group with topics. */
/* The dot of someone online, on the round picture at (x, y). */
void dv_online(dv_canvas *c, int x, int y, int size, unsigned long ground);
void dv_userpic_square(dv_canvas *c, int x, int y, int size, int color,
                       const char *initials, unsigned long id_hi,
                       unsigned long id_lo);
/* The colour of a name: from the id as every official client has it, and
   `color` for who has no id. */
unsigned long dv_peer_color(int color, unsigned long id_hi,
                            unsigned long id_lo);
/* The same of a person (is_user) or of a channel or a group, with the colour
   they chose when they have one: rgb[0] is the name's, the others, three in
   all at the most, go into the bar of a reply. Returns how many. */
int dv_name_colors(int is_user, int color, unsigned long id_hi,
                   unsigned long id_lo, unsigned long *rgb);
/* What an owner (1) or an admin (2) of a group is called, by the name. */
unsigned long dv_role_color(int role);
/* What stands after a name that ends at x, round the line `middle`: the
   emoji chosen, or the star of Premium, in rgb, and the seal of who is
   `verified`, in seal with its tick in `tick`; the emoji takes the seal's
   place unless there is room for `both`. Returns the width, which has the
   gap before it; draws when `draw` is set. */
typedef struct dv_marks {
    int is_user;
    unsigned long id_hi;
    unsigned long id_lo;
    int verified;
    int both;
    unsigned long rgb;
    unsigned long seal;
    unsigned long tick;
} dv_marks;
/* What someone is in the group, or their tag, at the end of the line of
   their name that starts at y: on a pill for the owner (role 1) and the
   staff (2), else in `rgb`. No wider than `most`; returns how much of the
   line it takes, 0 for "". */
int dv_role_paint(dv_canvas *c, const char *text, int role, unsigned long rgb,
                  int right, int y, int most, int draw);
int dv_marks_paint(dv_canvas *c, const dv_marks *m, int x, int middle,
                   int draw);

#define DV_ICON_SEARCH 0
#define DV_ICON_MENU 1
#define DV_ICON_DOTS 2
#define DV_ICON_CLIP 3
#define DV_ICON_SMILE 4
#define DV_ICON_SEND 5
#define DV_ICON_MIC 6
#define DV_ICON_CHECK 7
#define DV_ICON_CHECKS 8
#define DV_ICON_PIN 9
#define DV_ICON_MUTE 10
#define DV_ICON_DOWN 11
#define DV_ICON_CLOSE 12
#define DV_ICON_CLOCK 13
#define DV_ICON_CHATS 14
#define DV_ICON_FOLDER 15
#define DV_ICON_BACK 16
#define DV_ICON_PERSON 17
#define DV_ICON_BOOKMARK 18
#define DV_ICON_ARCHIVE 19
#define DV_ICON_INFO 20
#define DV_ICON_LEAVE 21
#define DV_ICON_REPLY 22
#define DV_ICON_EDIT 23
#define DV_ICON_COPY 24
#define DV_ICON_FORWARD 25
#define DV_ICON_DELETE 26
#define DV_ICON_HIDE 27
#define DV_ICON_TRANSLATE 28
#define DV_ICON_SMILES 29 /* who reacted */
#define DV_ICON_UNPIN 30
#define DV_ICON_COLUMN 31 /* the third column, there or not */
#define DV_ICON_BELL 32
#define DV_ICON_PHOTO 33
#define DV_ICON_VIDEO 34
#define DV_ICON_FILE 35
#define DV_ICON_LINK 36
#define DV_ICON_MUSIC 37
#define DV_ICON_GIF 38
#define DV_ICON_PEOPLE 39
#define DV_ICON_BLOCK 40
#define DV_ICON_PLAY 41
#define DV_ICON_SAVE 42 /* an arrow down: not here yet */
#define DV_ICON_LEFT 43
#define DV_ICON_RIGHT 44
#define DV_ICON_EYE 45     /* how many saw a post */
#define DV_ICON_COMMENTS 46
#define DV_ICON_GEAR 47
#define DV_ICON_PAUSE 48
#define DV_ICON_SOUND 49
#define DV_ICON_SILENT 50
#define DV_ICON_MOON 51
#define DV_ICON_CALENDAR 52
#define DV_ICON_LATER 53  /* a clock as large as a menu's icons */
#define DV_ICON_SELECT 54
#define DV_ICON_NAMED 55
#define DV_ICON_CHANNEL 56
#define DV_ICON_POLL 57
#define DV_ICON_PLACE 58
#define DV_ICON_DICE 59
#define DV_ICON_LOCK 60
#define DV_ICON_DEVICES 61
#define DV_ICON_SLIDERS 62
/* the folder column's own, solid */
#define DV_ICON_CHATS_FULL 63
#define DV_ICON_FOLDER_FULL 64
#define DV_ICON_PHONE 65
#define DV_ICON_SHIELD 66
/* the chat list's, small and solid */
#define DV_ICON_IS_GROUP 67
#define DV_ICON_IS_FORUM 68
#define DV_ICON_IS_CHANNEL 69
#define DV_ICON_IS_BOT 70
#define DV_ICON_PIN_FULL 71
#define DV_ICON_SEAL 72 /* verified: the seal, and the tick on it */
#define DV_ICON_SEAL_TICK 73
#define DV_ICON_STAR 74 /* someone with Premium */
#define DV_ICON_HEART 75
#define DV_ICON_BOOK 76
#define DV_ICON_TURN 77 /* a quarter to the left */
#define DV_ICON_SKIP 78
#define DV_ICON_SKIP_BACK 79
#define DV_ICON_REPEAT 80
#define DV_ICON_SHUFFLE 81
#define DV_ICON_ARCHIVE_FULL 82 /* the folder column's, solid */
/* An icon in a box of its own size (dv_icon_size) at (x, y). */
int dv_icon_size(int icon);
void dv_icon(dv_canvas *c, int icon, int x, int y, unsigned long rgb);

/* How far something is, as an arc of a ring in a box `size` square. */
void dv_arc(dv_canvas *c, int x, int y, int size, int percent,
            unsigned long rgb);

/* Text with emoji pairs, one line; an emoji is DV_EMOJI_SIZE square, that
   much of it over the baseline, and takes DV_EMOJI_W. */
#define DV_EMOJI_SIZE 18
#define DV_EMOJI_UP 14
#define DV_EMOJI_W 20
int dv_text_width(dv_canvas *c, int font, const char *text,
                  unsigned long len);
int dv_text(dv_canvas *c, int font, unsigned long rgb, int x, int baseline,
            const char *text, unsigned long len);
/* Text on as many lines as `w` asks for, from the top at y; an address in
   it is drawn in `link`. Returns its height, drawing only with `draw`. */
int dv_text_block(dv_canvas *c, unsigned long rgb, unsigned long link, int x,
                  int y, int w, const char *text, int draw);
/* The same all in one font; DV_FONT_TEXT = as its styles say. */
int dv_text_block_in(dv_canvas *c, int font, unsigned long rgb,
                     unsigned long link, int x, int y, int w,
                     const char *text, int draw);
/* How wide its longest line is then. */
int dv_text_block_width(dv_canvas *c, int w, const char *text);
/* The length of a text without the addresses of links that have words of
   their own. */
unsigned long dv_shown_len(const char *text);
/* The same cut to `max` pixels, "..." standing for the rest. */
int dv_text_cut(dv_canvas *c, int font, unsigned long rgb, int x,
                int baseline, const char *text, int max);

/* One emoji by its codepoint or its index, `size` square. */
#define DV_EMOJI_LARGE 24
#define DV_EMOJI_LARGEST 40 /* any emoji there is */
void dv_emoji_at(dv_canvas *c, unsigned long codepoint, int x, int y,
                 int size);
void dv_emoji_nth(dv_canvas *c, unsigned long index, int x, int y, int size);
/* A reaction as a text has it: the bytes put into out (2, or 1 for a star). */
int dv_reaction_pair(const tg_reaction *r, char *out);

/* The chat's background, made once for a size. */
typedef struct dv_backdrop {
    unsigned char *rgb;
    int w;
    int h;
} dv_backdrop;
void dv_backdrop_paint(dv_canvas *c, dv_backdrop *b, int x, int y, int w,
                       int h);
void dv_backdrop_free(dv_backdrop *b);
/* What may be behind them (dv_paper.c): one to four colours, a picture, or
   a pattern over the colours. */
typedef struct dv_paper {
    int colors;
    unsigned long color[4];
    int turn;     /* two melt in this direction: degrees, 0 = downwards */
    int pattern;  /* `pixels` are one: a byte each, how much of it is there */
    int strength; /* of it, 0 to 100; below 0 it shows the colours on black */
    unsigned char *pixels; /* from malloc; a picture's are tight RGB */
    int w;
    int h;
} dv_paper;
int dv_paper_is(const dv_paper *p); /* 0 = there is nothing in it */
void dv_paper_draw(unsigned char *out, int w, int h, const dv_paper *p);
/* A picture out of focus. 0 = no memory, it stays as it was. */
int dv_paper_blur(dv_paper *p);
void dv_paper_free(dv_paper *p);
/* That one in the place of the theme's four colours: of all chats, or
   (chat 1) of the open one, which goes before it. What it points to is
   kept; 0 = none. */
void dv_wall_set(int chat, const dv_paper *p);

/* The thin bar over the right edge of a box w x h that shows `h` pixels of
   `total` from `top`. thumb: where its handle is; 0 = all of it shows. */
int dv_scroll_thumb(int h, int total, int top, int *y, int *size);
/* `ground` is what it lies on: it is lighter than a dark one. */
void dv_scroll_paint(dv_canvas *c, int x, int y, int w, int h, int total,
                     int top, int held, unsigned long ground);
/* The colour behind the messages, by and large. */
unsigned long dv_wall_ground(void);

/* ---- The chat list (dv_list.c) ---- */

/* What parts the rows of a search: a grey strip with its name before a row.
   They are used while state->in_search; count 0 = none. */
#define DV_LIST_HEAD_H 28
#define DV_LIST_SAVED 1 /* a row's initials[0]: it is of Saved Messages */
typedef struct dv_list_head {
    int row;
    const char *text;
    const char *more; /* at its right, to be clicked; 0 = nothing */
} dv_list_head;
/* Who tells the tags of the folders a row is in; out 0 = is there any. */
void dv_list_tags(int (*tags)(const tg_gui_chat *chat, tg_gui_folder_tag *out,
                              int max));
void dv_list_looks(void (*look)(const tg_gui_chat *chat,
                                tg_gui_row_look *out),
                   int (*forum)(const tg_gui_chat *chat));
/* Who knows the emoji a custom one stands for, and an open forum's topic:
   its number as pairs have it, -1 = its letter is drawn. */
void dv_list_icons(int (*custom)(unsigned long hi, unsigned long lo),
                   int (*topic)(unsigned long topic));
void dv_list_heads(const dv_list_head *heads, int count);
/* Who has stories, over all the chats: 0, or none of them = no such row. */
struct dv_strip;
void dv_list_told(const struct dv_strip *strip);
/* The people written to most, in the same place over the chats opened from
   a search before; 0 = something else was looked for. */
void dv_list_often(const struct dv_strip *strip);
/* The strip with something to click at y, -1 = none. */
int dv_list_head_at(const tg_gui_state *state, int y);
/* The top of a row, from the top of the list. */
int dv_list_row_y(const tg_gui_state *state, int row);
int dv_list_row_h(const tg_gui_state *state, int row);
/* The topic named at x, y (as dv_list_row_at) in a forum's row, 0 = none. */
unsigned long dv_list_topic_at(const tg_gui_state *state, int x, int y);
int dv_list_height(const tg_gui_state *state);
/* The row at y (from the top of the first one), -1 = none, or
   DV_LIST_ARCHIVE, DV_LIST_STORIES. */
int dv_list_row_at(const tg_gui_state *state, int y);
void dv_list_paint(dv_canvas *c, const tg_gui_state *state, int x, int y,
                   int w, int h, int scroll, int over);

/* While the list has a forum's topics: the chats as pictures alone, in a
   narrow column beside them, with a button over it, and over the topics
   the way back, the forum's name and its menu. `state` has the chats. */
#define DV_BESIDE_W 66
#define DV_BESIDE_ARCHIVE (-2)
#define DV_TOPIC_TEXT_X 39
#define DV_TOPIC_ICON 20
int dv_beside_height(const tg_gui_state *state);
/* The chat at y (from the top of the first one), DV_BESIDE_ARCHIVE, or -1. */
int dv_beside_at(const tg_gui_state *state, int y);
void dv_beside_paint(dv_canvas *c, const tg_gui_state *state, int x, int y,
                    int w, int h, int scroll, int over);
void dv_beside_top_paint(dv_canvas *c, int icon, int x, int y, int w, int over);
#define DV_FORUM_BACK 1
#define DV_FORUM_NAME 2
#define DV_FORUM_DOTS 3
int dv_forum_at(int w, int x);
void dv_forum_paint(dv_canvas *c, const char *name, const char *sub, int x,
                    int y, int w, int over);

/* The chat folders in their column at the left (dv_folders.c): the menu's
   button, then one 62-pixel button each. */
#define DV_RAIL_W 72
#define DV_RAIL_H 62
#define DV_RAIL_MENU (-2)
#define DV_RAIL_EDIT (-3) /* the last button: the folders themselves */
#define DV_RAIL_ARCHIVE (-4) /* under the folders: the Archive */
#define DV_RAIL_LINE 14   /* a name's second line */
#define DV_FOLDERS_MAX 40
typedef struct dv_folders {
    char title[DV_FOLDERS_MAX][TG_GUI_NAME_MAX]; /* "" = all the chats */
    int unread[DV_FOLDERS_MAX]; /* 0 = no badge */
    int loud[DV_FOLDERS_MAX];   /* not only muted chats: the badge is blue */
    int foot[DV_FOLDERS_MAX];   /* where its button ends, as last painted */
    int count;
    int current;
    /* The Archive, under the folders: its button is there, its chats are the
       ones on show (then no folder is), its badge, and where it ends. */
    int away;
    int away_on;
    int away_unread;
    int away_loud;
    int away_foot;
    /* A chat the mouse carries: where it may be dropped is seen, the last
       button makes a folder of it, and over the column its picture goes
       with the mouse. */
    int carry;
    int has[DV_FOLDERS_MAX]; /* it is there already */
    int drop; /* where it would go: a folder, DV_RAIL_EDIT, DV_RAIL_ARCHIVE */
    int carry_x;             /* the mouse in the column, below 0 = outside */
    int carry_y;
    tg_gui_chat *held;
} dv_folders;
/* What the mouse at y would drop a carried chat on, -1 = nothing. */
int dv_folders_drop_at(const dv_folders *f, int y);
/* The button at y: a folder, DV_RAIL_MENU, DV_RAIL_ARCHIVE, DV_RAIL_EDIT, or
   -1. */
int dv_folders_at(const dv_folders *f, int y);
void dv_folders_paint(dv_canvas *c, dv_folders *f, int x, int y, int w,
                      int h, int over);

/* Something that is on or off (dv_info.c). */
void dv_switch(dv_canvas *c, int x, int y, int on);

/* The main menu, over the list (dv_menu.c). */
#define DV_MENU_MAX 24
#define DV_MENU_HEAD 100 /* dv_menu_at's: who is signed in */
typedef struct dv_menu_item {
    int id;    /* the caller's */
    int icon;
    int apart; /* a line over it */
    int turns; /* it is on or off */
    int on;
    int love; /* red, with a heart: not to be missed */
    int face; /* an account: these letters on this colour, and a tick if on */
    int color;
    char initials[3];
    char text[48];
    unsigned long id_hi; /* in a popup: whose picture is over the letters */
    unsigned long id_lo;
} dv_menu_item;
typedef struct dv_menu {
    char name[TG_GUI_NAME_MAX];
    char initials[3];
    int color;
    unsigned long id_hi;
    unsigned long id_lo;
    int open; /* the accounts are listed under the name */
    int row;  /* how high an item was last drawn */
    dv_menu_item item[DV_MENU_MAX];
    int count;
} dv_menu;
/* How high the whole menu is with `h` for it: more than that when it has to
   be scrolled. The item at y, counted from its top, -1 = none. */
int dv_menu_height(const dv_menu *m, int h);
int dv_menu_at(const dv_menu *m, int y);
void dv_menu_paint(dv_canvas *c, dv_menu *m, int x, int y, int w, int h,
                   int scroll, int over);

/* A message that came while the user was elsewhere: a card in the corner of
   the screen. */
#define DV_NOTICE_W 320
#define DV_NOTICE_H 80
#define DV_NOTICE_PHOTO 62
typedef struct dv_notice {
    char head[TG_GUI_NAME_MAX];
    char body[TG_GUI_TEXT_MAX];
    int dim; /* how many there are, not what one says */
    int color;
    char initials[TG_GUI_INITIALS_MAX];
    unsigned long id_hi; /* whose picture */
    unsigned long id_lo;
} dv_notice;
#define DV_NOTICE_AWAY 1 /* dv_notice_at: the cross */
#define DV_NOTICE_OPEN 2
int dv_notice_at(int x, int y);
void dv_notice_paint(dv_canvas *c, const dv_notice *n, int x, int y,
                     int over);

/* The menu of a message, in a window of its own: a strip of reactions, then
   an icon and a name for each thing to do. */
#define DV_POPUP_MAX 20
#define DV_POPUP_REACT 100 /* what dv_popup_at returns for reaction 0 */
#define DV_POPUP_OWN 1UL /* leads to the custom emoji */
#define DV_POPUP_SHUT 2  /* `chosen`: with a small lock, not to be had */
typedef struct dv_popup {
    dv_menu_item item[DV_POPUP_MAX];
    int count;
    unsigned long react[TG_GUI_REACT_CHOICES_MAX]; /* 0: the arrow, or
                                                      DV_POPUP_OWN */
    unsigned char chosen[TG_GUI_REACT_CHOICES_MAX]; /* one's own already;
                                                       DV_POPUP_SHUT */
    int reacts;
    int w; /* dv_popup_measure's */
    int h;
} dv_popup;
void dv_popup_measure(dv_canvas *c, dv_popup *p);
int dv_popup_at(const dv_popup *p, int x, int y);
void dv_popup_paint(dv_canvas *c, const dv_popup *p, int x, int y, int over);

/* A strip that says what the next message, or the next click, is for: an
   icon, a title, a line, and a cross (over it: over = 1). */
#define DV_BAR_H 49
#define DV_BAR_CROSS_W 48
/* The pinned message under the header, number `at` (from 1, the last one
   pinned) of `count`: as high as the other strips. */
/* In the composer's place while a voice message is recorded: how long it is,
   how loud (0 to 100), and a way out. */
typedef struct dv_record {
    unsigned long tenths;
    int level;
    int paused;
    int may_once; /* the button is there, */
    int once;     /* and pressed: heard once */
} dv_record;
void dv_record_paint(dv_canvas *c, const dv_record *r, int over, int x, int y,
                     int w, int h);
#define DV_RECORD_CANCEL 1
#define DV_RECORD_PAUSE 2
#define DV_RECORD_ONCE 3
int dv_record_at(int w, int x, int may_once); /* 0 = nothing there */
/* What is heard, under the header: who, how much of it, a way to hold it and
   one to end it. */
#define DV_HEAR_H 38
#define DV_HEAR_HOLD 1 /* or goes on */
#define DV_HEAR_SHOW 2 /* its message */
#define DV_HEAR_END 3
#define DV_HEAR_PACE 4
#define DV_HEAR_PREV 5 /* a song's own: */
#define DV_HEAR_NEXT 6
#define DV_HEAR_REPEAT 8
#define DV_HEAR_SHUFFLE 9
#define DV_HEAR_LINE 7 /* The strip that translates a chat, as high as DV_HEAR_H; over: 1 = the
   mouse is on it, 2 = on its cross. */
void dv_tongue_paint(dv_canvas *c, const char *text, int x, int y, int w,
                     int over);
/* The line under the chats, DV_HEAR_H high, while a proxy is in use and
   Telegram is not reached through it. */
void dv_proxy_paint(dv_canvas *c, const char *text, int x, int y, int w,
                    int over);
/* its foot shows how far it is, and leads there */
typedef struct dv_hear {
    const char *who;
    const char *where;
    const char *time;
    const char *pace; /* "1x"; "" = it cannot be changed */
    int fast;         /* it is not 1x */
    int paused;
    int permille;
    int song; /* 1 = with these: */
    int prev; /* there is one to go to */
    int next;
    int repeat; /* 1 = all of them, 2 = this one */
    int shuffle;
} dv_hear;
void dv_hear_paint(dv_canvas *c, const dv_hear *v, int x, int y, int w,
                   int over);
int dv_hear_at(const dv_hear *v, int w, int x);
void dv_pin_paint(dv_canvas *c, const char *title, const char *text, int at,
                  int count, int x, int y, int w, int over);
void dv_bar_paint(dv_canvas *c, int icon, const char *title,
                  const char *text, int x, int y, int w, int over);

/* The strip of a message being changed whose file another one can replace
   (dv_swap.c): over its icon goes the message's small picture, with a
   pencil. What it holds: nothing to replace, a file, or a photo or video. */
#define DV_SWAP_NOT 0
#define DV_SWAP_FILE 1
#define DV_SWAP_SEEN 2
int dv_swap_can(const tg_gui_message *m);
int dv_swap_at(int x);
void dv_swap_paint(dv_canvas *c, const tg_gui_message *m, int x, int y,
                   int over);

/* The same for something under way: how much of it is done, in a line at its
   foot. */
void dv_bar_done(dv_canvas *c, int percent, int x, int y, int w);

/* A bot's button, before the composer: `text` on a pill, or "" and the
   three lines of a menu. */
int dv_bot_button_w(dv_canvas *c, const char *text);
/* In its place in a group: as whom one writes there. */
#define DV_SENDER_W 46
void dv_sender_paint(dv_canvas *c, const dv_menu_item *who, int x, int y,
                     int h, int over);
void dv_bot_button_paint(dv_canvas *c, const char *text, int x, int y, int w,
                         int h, int over);
/* What there is to do in a chat where one does not write, in the
   composer's place. */
void dv_wide_paint(dv_canvas *c, const char *text, int x, int y, int w, int h,
                   int over);

/* A few words over the bottom of a view, for a moment. */
void dv_toast_paint(dv_canvas *c, const char *text, int x, int y, int w,
                    int h);

/* The round buttons at the chat's lower right corner: to its end, with how
   many messages are new there, and over it the messages that name you. */
#define DV_JUMP_DOWN 1
#define DV_JUMP_NAMED 2
#define DV_JUMP_LOVED 3 /* the messages of yours somebody reacted to */
#define DV_JUMP_VOTED 4 /* the polls of yours somebody voted in */
typedef struct dv_jump {
    int down;   /* it is there */
    int news;
    int named;  /* how many: 0 = no such button */
    int loved;  /* likewise */
    int voted;
} dv_jump;
int dv_jump_at(const dv_jump *b, int w, int h, int x, int y);
void dv_jump_paint(dv_canvas *c, const dv_jump *b, int x, int y, int w,
                     int h, int over);

/* ---- The composer (dv_compose.c) ---- */

typedef struct dv_compose {
    int from[TG_GUI_INPUT_MAX + 2]; /* where each line starts, and the end */
    int count;
    int w;
    unsigned long len;
    unsigned long key;
} dv_compose;

/* The text's lines for a width; their number, 1 at least. */
int dv_compose_layout(dv_canvas *c, dv_compose *v, const char *text, int w);
/* The line, and the place on it, of the caret at `at`. */
int dv_compose_line(const dv_compose *v, unsigned long at);
int dv_compose_x(dv_canvas *c, const dv_compose *v, const char *text,
                 unsigned long at);
/* The caret's place nearest to x of a line. */
unsigned long dv_compose_at(dv_canvas *c, const dv_compose *v,
                            const char *text, int x, int line);
/* The caret's last place on a line. */
int dv_compose_line_end(const dv_compose *v, const char *text, int line);
/* The first line's top at y. caret -1 = not there now. */
void dv_compose_paint(dv_canvas *c, const dv_compose *v, const char *text,
                      const char *hint, int x, int y, unsigned long sel_from,
                      unsigned long sel_to, long caret);

/* ---- The emoji panel (dv_emoji.c), over the chat's corner ---- */

#define DV_EMOJI_COLS 9
#define DV_EMOJI_CELL 36
#define DV_EMOJI_PANEL_W (DV_EMOJI_COLS * DV_EMOJI_CELL + 26)
#define DV_EMOJI_PANEL_H 392

typedef struct dv_emoji_panel {
    const unsigned short *recent; /* as pairs number them */
    int recents;
    const char *title[8]; /* DV_EMOJI_PARTS */
    int scroll;
    int over; /* dv_emoji_panel_at's, -1 = none */
    int bare; /* without skin tones: one is to be a reaction */
    int tones; /* the cell whose tones are on show, and one; 0 = none */
} dv_emoji_panel;

/* Its box in a view w x h: 0 = no room for one. */
int dv_emoji_panel_box(int w, int h, int *x, int *y, int *pw, int *ph);
int dv_emoji_panel_total(const dv_emoji_panel *p);
/* Its parts: the ones used last, then the kinds of emojis.h. Where one
   begins; the one at the top now. */
#define DV_EMOJI_PARTS 8
int dv_emoji_panel_part_y(const dv_emoji_panel *p, int part);
int dv_emoji_panel_part(const dv_emoji_panel *p);
/* The cell at (x, y) of the box, -1 = none, or DV_EMOJI_AT_TONE and the
   skin tone; which emoji a cell is, without its tone. */
#define DV_EMOJI_AT_TONE 9000
int dv_emoji_panel_at(const dv_emoji_panel *p, int ph, int x, int y);
unsigned long dv_emoji_panel_index(const dv_emoji_panel *p, int cell);
/* The box itself, and what is in it: the second is cut to the box by the
   caller. */
void dv_emoji_panel_frame(dv_canvas *c, int x, int y, int pw, int ph);
void dv_emoji_panel_paint(dv_canvas *c, const dv_emoji_panel *p, int x,
                          int y, int pw, int ph);

/* ---- The panel with the emoji, the stickers and the GIFs (dv_tray.c) ---- */

#define DV_TRAY_EMOJI 0
#define DV_TRAY_STICKERS 1
#define DV_TRAY_GIFS 2
#define DV_TRAY_TABS 3
#define DV_TRAY_CELLS 200 /* TG_MTPROTO_STICKER_PAGE_MAX */
#define DV_TRAY_SETS 64   /* TG_MTPROTO_STICKER_SETS_MAX */
#define DV_TRAY_FIND 48   /* letters to look for */
#define DV_TRAY_ROWS 40

typedef struct dv_tray_cell {
    unsigned long id_hi; /* its still's */
    unsigned long id_lo;
    int w; /* the still's size, 0 = there is none */
    int h;
    int inked;     /* the still is a shape, in the text's colour */
    int gif;       /* it moves, with a still or without */
    unsigned long own; /* without one: a custom emoji, as a pair's index */
    char label[8];     /* stands for it */
} dv_tray_cell;

typedef struct dv_tray_row { /* a set that was found */
    char title[48];
    char line[32];
    int set;           /* the account's: its picture is in `icon` */
    int found;         /* else Telegram's: which one */
    dv_tray_cell icon;
} dv_tray_row;

typedef struct dv_tray {
    int tab;
    const char *name[DV_TRAY_TABS];
    int only; /* the emoji and nothing else: one is to be a reaction */
    dv_emoji_panel emoji;
    char title[64]; /* of the set */
    char say[96];   /* in the middle, when there is nothing to show */
    dv_tray_cell cell[DV_TRAY_CELLS];
    int cells;
    int scroll;
    int sets;
    int set;                             /* 0 = the ones used last */
    const char *add; /* the set is not the account's: the words that make it
                        so, beside its title; else 0 */
    int first;                           /* of the strip's cells */
    dv_tray_cell icon[DV_TRAY_SETS + 1]; /* by set */
    /* the packs of custom emoji: after the kinds in the strip of the emoji,
       and one of them in place of all those */
    int packs;
    int pack; /* 0 = the emoji everybody has, -1 = what a topic may have */
    int pack_first;
    dv_tray_cell pack_icon[DV_TRAY_SETS + 1]; /* by pack, from 1 */
    /* the field under the tabs: with something in it the cells are what was
       found, in every tab */
    char find[DV_TRAY_FIND];
    const char *hint; /* in it when it is empty */
    int finding;      /* the keys go there */
    dv_tray_row row[DV_TRAY_ROWS]; /* and these over the cells */
    int rows;
    int over;                            /* dv_tray_at's */
} dv_tray;

/* A sticker's still in a box `edge` on a side, or what stands for it; a
   picture as a tile, `over` = the mouse is there. */
void dv_tray_still(dv_canvas *c, const dv_tray_cell *cell, int x, int y,
                   int edge);
void dv_tray_tile(dv_canvas *c, const dv_tray_cell *cell, int x, int y,
                  int w, int h, int over);
int dv_tray_box(int w, int h, int *x, int *y, int *pw, int *ph);
int dv_tray_total(const dv_tray *t);
/* What is at (x, y) of the panel: a cell of the tab (0 up; for the emoji
   dv_emoji_panel_at's), or one of these; -1 = nothing. */
#define DV_TRAY_AT_BAR 10000
#define DV_TRAY_AT_TAB 10010 /* and the tab */
#define DV_TRAY_AT_ADD 10020 /* `add` */
#define DV_TRAY_AT_FIND 10021  /* the field */
#define DV_TRAY_AT_CLEAR 10022 /* the cross that empties it */
#define DV_TRAY_AT_GEAR 10023  /* the lists of the sets */
#define DV_TRAY_AT_ROW 10200 /* and the row */
#define DV_TRAY_AT_SET 10100 /* and the set, or the emoji's part, or
                                DV_EMOJI_PARTS - 1 and the pack */
int dv_tray_at(const dv_tray *t, int pw, int ph, int x, int y);
/* Scrolled to `to`, or as far as it goes. 1 = it moved. */
int dv_tray_scroll(dv_tray *t, int ph, int to);
int dv_tray_scrolled(const dv_tray *t);
int dv_tray_bar(dv_tray *t, int ph, int y);
/* A letter at the end of the field, or (0) its last one gone, or (-1) all
   of them. 1 = there is something else in it now. */
int dv_tray_type(dv_tray *t, int letter);
/* 1 = the last cells are in view, or nearly. */
int dv_tray_ends(const dv_tray *t, int ph);
void dv_tray_strip_move(dv_tray *t, int pw, int by);
void dv_tray_strip_show(dv_tray *t, int pw);
/* A pack, or a set, in view that has only its name in the strip, 0 =
   none. */
int dv_tray_faceless(const dv_tray *t, int pw);
/* The panel but for what scrolls, then that: the caller cuts it to the part
   dv_tray_view gives. */
void dv_tray_view(const dv_tray *t, int ph, int *top, int *h);
void dv_tray_frame(dv_canvas *c, const dv_tray *t, int x, int y, int pw,
                   int ph);
void dv_tray_paint(dv_canvas *c, const dv_tray *t, int x, int y, int pw,
                   int ph);

/* ---- The people an "@" may mean (dv_people.c) ---- */

#define DV_PEOPLE_ROW 40

typedef struct dv_person {
    char name[TG_GUI_MENTION_LEN];
    char user[TG_GUI_MENTION_LEN]; /* with its "@" */
    char initials[4];
    int color;
    unsigned long id_hi;
    unsigned long id_lo;
} dv_person;

typedef struct dv_people {
    dv_person row[TG_GUI_MENTION_MAX];
    int count; /* 0 = the list is not there */
    int on;    /* the row ENTER takes */
    int top;
    int plain; /* a bot's commands: what each does, and no picture */
    int strip; /* emoji for a word, side by side: each a row's name */
    int tags;  /* hashtags: ENTER takes none till one is chosen (on -1), and
                  the one under the mouse can go (dv_people_drop_at) */
} dv_people;

/* Where the ":word" that ends at the caret begins, for the emoji it may
   mean: how long the word is, -1 = there is none. */
int dv_people_smile(const char *input, int caret, int *start);
/* How many of those there is room for. */
int dv_people_strip(int w);

/* Row k from what the session says of a person. */
void dv_people_set(dv_people *p, int k, const char *said,
                   unsigned long id_hi, unsigned long id_lo, int color);
/* Its height at the bottom of a chat h high. */
int dv_people_h(const dv_people *p, int h);
/* 1 = it moved. */
int dv_people_scroll(dv_people *p, int h, int by);
/* The next one, or the one before, round the ends and in view. */
void dv_people_step(dv_people *p, int h, int by);
int dv_people_at(const dv_people *p, int w, int h, int x, int y);
int dv_people_drop_at(const dv_people *p, int w, int x);
void dv_people_paint(dv_canvas *c, const dv_people *p, int x, int y, int w,
                     int h);

/* What a bot found for "@bot words" in the composer, in the same place:
   pictures side by side, or lines. */
#define DV_FINDS_MAX 200 /* TG_MTPROTO_INLINE_MAX */
#define DV_FINDS_BUTTON DV_FINDS_MAX /* dv_finds_at's: the bot's button */

typedef struct dv_find {
    dv_tray_cell still;
    int sticker; /* the picture has a shape of its own */
    char title[64];
    char line[112];
} dv_find;

typedef struct dv_finds {
    dv_find one[DV_FINDS_MAX];
    int count;
    int gallery;
    int on;          /* the one ENTER takes, -1 = none */
    int top;         /* the first row in view */
    char button[64]; /* "" = none; over the others */
} dv_finds;

/* Its height at the bottom of a chat w x h; 0 = there is nothing. */
int dv_finds_h(const dv_finds *f, int w, int h);
/* 1 = it moved, by so many rows. */
int dv_finds_scroll(dv_finds *f, int w, int h, int by);
/* The one so many places or rows away, and in view. */
void dv_finds_step(dv_finds *f, int w, int h, int by, int rows);
/* 1 = the last row is in view, or nearly. */
int dv_finds_ends(const dv_finds *f, int w, int h);
int dv_finds_at(const dv_finds *f, int w, int h, int x, int y);
void dv_finds_paint(dv_canvas *c, const dv_finds *f, int x, int y, int w,
                    int h);

/* ---- Files to send (dv_send.c) ---- */

#define DV_SEND_W 364
#define DV_SEND_PAD 22
#define DV_SEND_ROW_H 54
#define DV_SEND_TITLE_H 54
#define DV_SEND_SWITCH_H 40
#define DV_SEND_BUTTONS_H 56
#define DV_SEND_PREVIEW_H 300
#define DV_SEND_SWITCH 1 /* what dv_send_*_at return; 0 = nothing */
#define DV_SEND_CANCEL 2
#define DV_SEND_GO 3
#define DV_SEND_GROUP 4  /* the other switches: all in one message, */
#define DV_SEND_COVER 5  /* and covered until they are clicked */
#define DV_SEND_TIMER 6  /* and gone once it was seen: a menu */
#define DV_SEND_OVER 7   /* and the caption over them */
#define DV_SEND_REMOVE 100 /* + a file, not to be sent after all */
#define DV_SEND_EDIT 9 /* the picture, to be cut or turned */

typedef struct dv_send_file {
    const char *name;
    unsigned long bytes;
} dv_send_file;

typedef struct dv_send {
    const char *title;
    const dv_send_file *file;
    int count;
    const unsigned char *rgb; /* one picture, w x h; 0 = the rows */
    int w;
    int h;
    const char *compress; /* the switch's text, 0 = no switch */
    int on;
    const char *group; /* two more, as that one */
    int group_on;
    const char *cover;
    int cover_on;
    const char *over;
    int over_on;
    const char *timer;
    int timer_on;
    int remove; /* the rows have a cross */
    int edits; /* a click on the picture changes it */
    const char *cancel;
    const char *go;
} dv_send;

/* How high the pictures or rows are; the whole top part has the title over
   them and the switch under. */
int dv_send_body(const dv_send *b);
int dv_send_top_h(const dv_send *b);
int dv_send_foot(const dv_send *b); /* the switches', or the edge */
int dv_send_top_at(const dv_send *b, int w, int h, int x, int y,
                   int scroll);
void dv_send_top_paint(dv_canvas *c, const dv_send *b, int x, int y, int w,
                       int h, int scroll);
int dv_send_buttons_at(dv_canvas *c, const dv_send *b, int w, int x, int y);
void dv_send_buttons_paint(dv_canvas *c, const dv_send *b, int x, int y,
                           int w, int over);
/* "812 B", "46.5 KB", "3.2 MB". */
void dv_send_size(char *out, unsigned long bytes);

/* ---- A day, and a time (dv_calendar.c) ---- */

#define DV_CAL_W 322
#define DV_CAL_CANCEL 1 /* what dv_calendar_at returns; 0 = nothing */
#define DV_CAL_GO 2
#define DV_CAL_PREV 3
#define DV_CAL_NEXT 4
#define DV_CAL_HOUR_DOWN 5
#define DV_CAL_HOUR_UP 6
#define DV_CAL_MINUTE_DOWN 7
#define DV_CAL_MINUTE_UP 8
#define DV_CAL_DAY 100 /* + the day of the month shown */

typedef struct dv_calendar {
    const char *title; /* 0 = none */
    const char *cancel;
    const char *go;    /* 0 = a click on a day is enough */
    char note[80];     /* in the title's place: what was wrong */
    unsigned long today; /* days as tg_gui_message's */
    unsigned long first; /* the days there are to choose */
    unsigned long last;
    unsigned long day; /* the one chosen */
    int year;          /* the month shown */
    int month;
    int timed;
    int hour;
    int minute;
    int digits;        /* of the time, typed so far */
    /* 0 = none; the picture of a day, size x size, or 0 */
    const unsigned char *(*picture)(struct dv_canvas *c, unsigned long day,
                                    int size);
} dv_calendar;

unsigned long dv_date_day(int year, int month, int day);
void dv_date_of(unsigned long day, int *year, int *month, int *mday);
/* The same for a time in seconds: days count from 1. */
#define DV_DAY_OF(seconds) ((seconds) / 86400UL + 1UL)
/* "December 2026". */
#define DV_MONTH_TEXT 48
void dv_month_text(char out[DV_MONTH_TEXT], int year, int month);
/* That day chosen, or `by` days from the one that is, and its month shown. */
void dv_calendar_day(dv_calendar *m, unsigned long day);
void dv_calendar_step(dv_calendar *m, int by);
void dv_calendar_digit(dv_calendar *m, int digit);
int dv_calendar_h(const dv_calendar *m);
int dv_calendar_at(dv_canvas *c, const dv_calendar *m, int x, int y);
/* What was clicked is done; fine: the minutes go one by one. 1 = the day is
   chosen, -1 = given up, 0 = it is to be painted again. */
int dv_calendar_do(dv_calendar *m, int what, int fine);
void dv_calendar_paint(dv_canvas *c, dv_calendar *m, int x, int y, int over);

/* ---- An album (dv_album.c) ---- */

#define DV_ALBUM_MAX 10 /* Telegram's own */
#define DV_ALBUM_GAP 4

typedef struct dv_cell {
    int x;
    int y;
    int w;
    int h;
} dv_cell;

/* w and h hold each picture's size, and come back with x and y as its place
   in a block `w` wide. Returns the block's height. */
int dv_album_layout(dv_cell *cell, int n, int w);

/* ---- The open chat (dv_chat.c) ---- */

typedef struct dv_box {
    int y;       /* from the top of the history */
    int h;       /* what it takes, the space over it too */
    int day_h;   /* of which the date over it, and the line of the unread */
    int bar_h;   /* of which that line */
    int bx;      /* the bubble */
    int by;
    int bw;
    int bh;
    unsigned char joined_prev; /* same sender, shortly before / after */
    unsigned char joined_next;
    /* An album is one bubble: its first message has the number of them, and
       every one has the same place above and a part of the bubble. */
    int parts;
    int captioned; /* the message under a click outside the parts */
    dv_cell cell;  /* from the bubble's corner; nothing for a lone message */
    dv_cell media; /* where its file or its picture is; nothing for none */
    dv_cell quote; /* what it answers */
    int keys_h;    /* a bot's buttons, under the bubble */
} dv_box;

/* The films that play in the chat, and where the last painting had each. */
#define DV_FILMS 3
typedef struct dv_film_spot {
    unsigned long id; /* the message, 0 = none */
    int held;         /* it stands still */
    int there;        /* it was painted */
    int x;            /* as given to dv_chat_paint */
    int y;
    int w;
    int h;
} dv_film_spot;
extern dv_film_spot dv_films[DV_FILMS];

#define DV_COMMENTS_H 36 /* the strip under a channel's post */

/* ---- A person, a place, a die sent as a message (dv_card.c) ---- */

#define DV_CARD_NONE 0
#define DV_CARD_PERSON 1
#define DV_CARD_PLACE 2
#define DV_CARD_DIE 3
#define DV_CARD_TODO 4 /* a checklist: dv_todo_item has its lines */
#define DV_CARD_STORY 5
#define DV_DIE_SIZE 96
typedef struct dv_card {
    char name[136];
    char line[136]; /* the phone number, where it is, what came up, how
                       many of a list are done */
    char where[48]; /* a place's coordinates */
    int lines;      /* what is said over its map: 0 nothing, 1 the name, 2
                       the line under it too */
} dv_card;
/* A place that comes with the map around it: message m has one to show. */
int dv_card_mapped(const tg_gui_message *m);
/* Its lines over the map; returns their height, *w = the width they want. */
int dv_card_over(dv_canvas *c, const dv_card *card, int own, int x, int y,
                 int inner, int draw, int *w);
/* The mark in the middle of a map in w x h at (x, y). */
void dv_card_mark(dv_canvas *c, int x, int y, int w, int h);
/* Item k of a checklist's text into out: 1 = it is done, 0 = not yet, -1 =
   there is none. */
int dv_todo_item(const tg_gui_message *m, int k, char *out,
                 unsigned long size);
int dv_card_read(const tg_gui_message *m, dv_card *card); /* DV_CARD_* */
/* The page with the map of a place; out has DV_URL_MAX letters. */
void dv_card_url(const dv_card *card, char *out);
/* As a poll in a bubble: the height, *w and *last. */
int dv_card_paint(dv_canvas *c, int kind, const dv_card *card, int own, int x,
                  int y, int inner, int draw, int *w, int *last);
void dv_die_paint(dv_canvas *c, int value, int x, int y, int size);

/* The polls of the chat, as polls.c finds them. */
#define DV_POLLS 8
#define DV_POLL_ANSWERS 12
typedef struct dv_poll {
    unsigned long id_hi;
    unsigned long id_lo;
    int open;     /* this account may vote */
    int results;  /* each answer's share is known */
    int multiple;
    int quiz;
    int names;    /* who voted can be asked */
    int count;
    unsigned long mask; /* marked so far, where several may be chosen; or
                           what was voted, with the results not told yet */
    int adds;     /* an answer may be added */
    char question[320];
    char kind[120];
    char foot[80];
    char why[480]; /* a quiz's explanation, "" = none */
    struct {
        char text[128];
        int percent;
        unsigned char chosen;
        unsigned char correct;
        unsigned char place; /* which it is for Telegram */
    } answer[DV_POLL_ANSWERS];
} dv_poll;
typedef struct dv_polls {
    int count;
    char send[40]; /* the words that send several answers */
    char add[48];  /* and those that add one */
    dv_poll poll[DV_POLLS];
} dv_polls;

/* What a click in the words of a message is on. */
#define DV_SPOT_NONE 0
#define DV_SPOT_LINK 1    /* `url`: "@name" as t.me/name, or "#word" and
                             a bot's "/word" as they are */
#define DV_SPOT_QUOTE 2   /* the message it answers */
#define DV_SPOT_SPOILER 3 /* words still covered */
#define DV_SPOT_ANSWER 4  /* a poll's, number `from` */
#define DV_SPOT_VOTE 5    /* the line that sends the answers marked */
#define DV_SPOT_VOTERS 6  /* the line that says how many voted */
#define DV_SPOT_ADD_ANSWER 15
#define DV_SPOT_KEY 7     /* a bot's button, number `from` */
#define DV_SPOT_COMMENTS 8 /* the strip under a channel's post */
#define DV_SPOT_REACT 10   /* a reaction: item `from` % 16 of the part of the
                              album / 16 */
#define DV_SPOT_ITEM 11    /* a checklist's, number `from` */
#define DV_SPOT_STORY 12   /* the story it holds */
#define DV_SPOT_EFFECT 13  /* the emoji of the effect it came with */
#define DV_SPOT_PAGE_FILM 32 /* the video a link leads to */
#define DV_SPOT_FACT 33 /* "Fact check" under a message */
#define DV_SPOT_ARTICLE 14 /* the Instant View of what it leads to */
#define DV_SPOT_VIA 31     /* the bot it came by */
#define DV_SPOT_DAY 9      /* a date between the messages: day `from` */
#define DV_URL_MAX 512
typedef struct dv_spot {
    int kind;
    int mi;            /* the message */
    unsigned long id;  /* and its number */
    unsigned long from; /* the link, in its text */
    unsigned long to;
    char url[DV_URL_MAX];
} dv_spot;

/* The address of the link at (at_x, at_y) of a text drawn there; 0 = none. */
int dv_text_block_link(dv_canvas *c, int font, int x, int y, int w,
                       const char *text, int at_x, int at_y,
                       char url[DV_URL_MAX]);

/* Where the file of each message is. */
#define DV_FILE_THERE 0 /* with Telegram */
#define DV_FILE_HERE 1  /* saved */
#define DV_FILE_WAITS 2 /* asked for, others come first */
#define DV_FILE_MOVES 3 /* coming down */
typedef struct dv_files {
    unsigned char state[TG_GUI_MAX_MESSAGES];
    int percent;   /* of the one coming down */
    char done[24]; /* "1.2 MB" of it */
    unsigned long voice; /* the voice message being heard, 0 = none */
    int voice_paused;
    int voice_at;              /* in thousandths of it */
    unsigned long voice_secs;  /* heard so far */
} dv_files;

struct dv_stranger;
typedef struct dv_chat {
    dv_box box[TG_GUI_MAX_MESSAGES];
    int count;
    int w;       /* the width it was laid out for */
    int total;   /* its height */
    unsigned long key;
    unsigned long lit; /* a message with a light behind it, 0 = none */
    unsigned long unread; /* the first new one when it was opened, 0 = none */
    int dated;            /* it moves: the day on show is written over it */
    dv_spot hot;       /* under the mouse: a link there has a line under it */
    unsigned long sel_id; /* the message with words selected, 0 = none */
    unsigned long sel_from; /* bytes of its text, */
    unsigned long sel_to;   /* the mouse's end: it may be before the other */
    dv_files files;
    dv_polls polls;
    dv_backdrop backdrop;
    const struct dv_stranger *card; /* over the first message, 0 = none */
    int card_h;
} dv_chat;

/* Works out every message's place for a width; quick when nothing changed. */
void dv_chat_layout(dv_canvas *c, dv_chat *v, const tg_gui_state *state,
                    int w);
/* scroll: pixels up from the newest message. */
void dv_chat_paint(dv_canvas *c, dv_chat *v, const tg_gui_state *state,
                   int x, int y, int w, int h, int scroll);
/* The message at (x, y) of that rectangle, -1 = none. */
int dv_chat_hit(const dv_chat *v, int w, int h, int scroll, int x, int y);
/* 1 = (x, y) is on the card, where it leads to the groups in common. */
int dv_chat_card_at(dv_canvas *c, const dv_chat *v, int w, int h, int scroll,
                    int x, int y);
/* The message whose stripe of the chat y is in, beside its bubble too; the
   first one of an album. Above or below them all, the nearest. -1 = there
   is none that can be selected. */
int dv_chat_row(const dv_chat *v, const tg_gui_state *state, int h,
                int scroll, int y);
/* What a bot's button says, as its message's text has it; "" = none. */
void dv_key_label(const tg_gui_message *m, int no, char *out,
                  unsigned long size);
/* What is there of a message's words, after a layout for that width. 1 =
   something to click. */
int dv_chat_spot(dv_canvas *c, dv_chat *v, const tg_gui_state *state, int w,
                 int h, int scroll, int x, int y, dv_spot *out);
/* The place in a message's words nearest to (x, y): *id = 0 wants words there
   and says whose, else only that message's count. 0 = none. */
int dv_chat_words(dv_canvas *c, dv_chat *v, const tg_gui_state *state, int w,
                  int h, int scroll, int x, int y, unsigned long *id,
                  unsigned long *at);
/* The word around a place. */
void dv_word_at(const char *text, unsigned long at, unsigned long *from,
                unsigned long *to);
/* What is selected, without its styles; the bytes in `out`, 0 = nothing. */
unsigned long dv_chat_selected(const dv_chat *v, const tg_gui_state *state,
                               char *out, unsigned long size);
/* The same as far as a click goes. */
int dv_spot_same(const dv_spot *a, const dv_spot *b);
/* 1 when message m shows what a link leads to, in a box; the address to `out`
   where the message has it on a line of its own ("" = the first one in its
   words). */
int dv_page_link(const tg_gui_message *m, char *out, unsigned long size);
/* Whether what a link leads to is shown under the words; 1 at first. */
void dv_pages_show(int on);
/* How long its video or song is, in ms, as it says; 0 = it does not. */
unsigned long dv_chat_length(const tg_gui_message *m);
/* The message whose file or picture is there, -1 = none. */
int dv_chat_media_at(const dv_chat *v, int h, int scroll, int x, int y);
/* Where a link's page begins in a message's text, -1 = it has none. */
long dv_message_page_at(const tg_gui_message *m);
/* Who tells of a voice message's words: 0 = no button for them, 1 = they
   can be had, 2 = they come, 3 = they are shown. The message whose button is
   at (x, y), -1 = none. */
void dv_chat_says(int (*state)(const tg_gui_message *m));
int dv_chat_say_at(const dv_chat *v, const tg_gui_state *state, int h,
                   int scroll, int x, int y);
/* The wave of the voice message being heard, or the line of the song: where
   to click for another place in it; 0 = none is in this chat. */
int dv_chat_heard(const dv_chat *v, const tg_gui_state *state, int h,
                  int scroll, dv_cell *at);
/* How far x is along a line w wide, in thousandths. */
int dv_line_at(int x, int w);
/* "[Video 1:32 640x360 (3 MB)] words" for a line that only tells of the
   message: the words, or what it is ("Video", a file's name), in place. */
void dv_plain_label(char *line);
/* 0 = an emoji alone in a message is as small as the others. */
void dv_faces_large(int on);
int dv_todo_label(char *at); /* a checklist in a line: its title alone */
/* The name of the message's file, for the strip of what is heard. */
void dv_file_name(const tg_gui_message *m, char *out, unsigned long size);
int dv_is_file(const tg_gui_message *m); /* it has one with a name */
/* How large it is, in whole megabytes, -1 = it does not say. */
long dv_file_mb(const tg_gui_message *m);
/* The bubble message i is in, as it was laid out. 0 = there is none. */
int dv_chat_bubble(const dv_chat *v, int h, int scroll, int i, dv_cell *at);
/* Who tells the emoji of the effect a message came with, a codepoint, 0 =
   none: it stands before the time. */
void dv_chat_effects(unsigned long (*face)(const tg_gui_message *m));
/* `back` pixels before the end of a time row the count of views stands. */
int dv_time_views_at(dv_canvas *c, const tg_gui_message *m, int back);
/* Where message i's picture is in that rectangle; 0 = it has none. */
int dv_chat_media(const dv_chat *v, int h, int scroll, int i, dv_cell *at);

/* ---- The login (dv_login.c) ---- */

#define DV_LOGIN_W 300 /* the field, the button */
#define DV_LOGIN_TOP 0
#define DV_LOGIN_BOTTOM 1
#define DV_LOGIN_QR 2
/* what the mouse is over; 0 = nothing to press */
#define DV_LOGIN_NEXT 1
#define DV_LOGIN_LINK 2
#define DV_LOGIN_BACK 3
#define DV_LOGIN_SHIELD 4

typedef struct dv_login {
    char title[64];
    char text[TG_GUI_NAME_MAX];
    char note[96];
    char link[96];
    const char *button;
    const char *step[3]; /* the QR page's */
    char qr[256];        /* the link in the code, "" = not here yet */
    int link_on;
    int back;            /* an arrow in the corner */
    int shield;          /* one in the other: 2 = a proxy is in use */
    const char *line;    /* beside it, how that gets on; may be 0 */
    int bad;             /* the text is about something that went wrong */
    int busy;            /* Telegram is being asked */
    /* dv_login_qr's own */
    char qr_for[256];
    int modules;
    int title_h;
    int line_h;
} dv_login;

/* Over the field, which goes in the middle, DV_LOGIN_W wide: the title and
   the text; under it the line, the note, the button and the link. */
void dv_login_top(dv_canvas *c, const dv_login *l, int x, int y, int w, int h,
                  int over);
void dv_login_bottom(dv_canvas *c, const dv_login *l, int x, int y, int w,
                     int h, int over);
/* The page with the QR code, whole. */
void dv_login_qr(dv_canvas *c, dv_login *l, int x, int y, int w, int h,
                 int over);
/* What is at (x, y) of a part w x h: DV_LOGIN_NEXT..., 0 = nothing. */
int dv_login_at(const dv_login *l, int part, int w, int h, int x, int y);

/* The strip over the chat. What there is at x: the name (a click shows the
   third column), or one of its buttons; 0 = no chat is open. */
#define DV_HEADER_NAME 1
#define DV_HEADER_SEARCH 2
#define DV_HEADER_COLUMN 3
#define DV_HEADER_DOTS 4
#define DV_HEADER_BACK 5 /* out of the comments */
/* while messages are being selected, in the place of all that */
#define DV_HEADER_FORWARD 6
#define DV_HEADER_DELETE 7
#define DV_HEADER_CANCEL 8
int dv_header_at(const tg_gui_state *state, int w, int x);
/* Whether Telegram verified the open chat, and its seal at x round the line
   `middle`. */
int dv_open_verified(const tg_gui_state *state);
/* What stands after the open chat's name, nothing for the saved messages. */
void dv_open_marks(const tg_gui_state *state, dv_marks *m);
void dv_seal(dv_canvas *c, int x, int middle, unsigned long rgb,
             unsigned long tick);
/* column: the third column is on show. */
void dv_header_paint(dv_canvas *c, const tg_gui_state *state, int x, int y,
                     int w, int column, int over);

/* ---- The third column (dv_info.c) ---- */

#define DV_INFO_MIN_W 292
#define DV_INFO_W 320
#define DV_INFO_MAX_W 392
#define DV_INFO_ROWS (32 + 3 * TG_GUI_MAX_CHATS) /* messages by the month */

#define DV_INFO_COVER 0  /* the picture, the name, and `sub` under it */
#define DV_INFO_GAP 1    /* a grey bar between two parts */
#define DV_INFO_FIELD 2  /* a text, and in grey what it is */
#define DV_INFO_LINE 3   /* an icon, a text, and `value` at the right */
#define DV_INFO_SWITCH 4 /* the same with a switch, `on` or not */
#define DV_INFO_DANGER 5 /* a line in red */
#define DV_INFO_MORE 6   /* a line in blue */
#define DV_INFO_SHOTS 10 /* up to three pictures */
#define DV_INFO_TILE 11  /* a file or a link: a tile and two lines */
#define DV_INFO_QR 12    /* the text as a code for a phone to read */
#define DV_INFO_GIFTS 14 /* up to three gifts */
#define DV_INFO_MONTH 13 /* `value` over what is of that month: it stays at
                            the top while its rows go by */
#define DV_INFO_TABS 16  /* the lists of a page: their names in `text`, a
                            line each; `id` + which, `on` is on show */
#define DV_INFO_PAPER 15 /* shot[0] large, with two messages before it:
                            `text` and `sub` */
#define DV_INFO_TITLE 7  /* over a list of people; with an id, a glass at
                            its right */
#define DV_INFO_PERSON 8
#define DV_INFO_HIT 9    /* a message: who, how it starts, when */

/* A picture of a row of them; at most three. */
#define DV_INFO_SHOTS_MAX 3
typedef struct dv_info_shot {
    int id; /* the caller's */
    unsigned long id_hi;
    unsigned long id_lo;
    int w; /* its size, 0 = there is no picture */
    int h;
    char label[8]; /* how long a video is */
    int on;        /* chosen */
    int sticker;   /* of a tile: it is a sticker's still */
    const dv_paper *paper; /* these colours, the picture their pattern; or
                              its own pixels */
    const dv_dress *dress; /* a chat's look: two messages in its colours */
    const char *words;     /* in the middle, or under those messages */
} dv_info_shot;

/* A gift of a row of them, as many as the pictures. */
typedef struct dv_gift {
    int id; /* the caller's */
    unsigned long id_hi; /* its sticker's */
    unsigned long id_lo;
    int w; /* and its size, 0 = there is none */
    int h;
    int unique;
    unsigned long center; /* a unique one's colours */
    unsigned long edge;
    int from;             /* 1 = who gave it is known: */
    int color;
    unsigned long from_hi;
    unsigned long from_lo;
    char initials[TG_GUI_INITIALS_MAX];
    char title[64];
    char line[16];  /* the price, or a unique one's number */
    char badge[32]; /* in its corner */
} dv_gift;

/* One that wide; its height. */
int dv_gift_h(int edge);
void dv_gift_paint(dv_canvas *c, const dv_gift *g, int x, int y, int w,
                   int over);

#define DV_INFO_NO_ICON -2 /* none, its room left empty */
#define DV_WHO_PERSON 1
#define DV_WHO_CHANNEL 2 /* or a group */
typedef struct dv_info_row {
    int kind;
    int id;            /* the caller's; 0 = nothing to press */
    int icon;          /* -1 = none, or DV_INFO_NO_ICON */
    int on;            /* of a line: its value is one to press; of a
                          person, a message or a tile: chosen */
    const char *text;  /* the caller's, there as long as the row is */
    const char *sub;
    char value[64];
    char initials[TG_GUI_INITIALS_MAX];
    int color;
    unsigned long id_hi;
    unsigned long id_lo;
    char tile[6];             /* what a tile says... */
    const dv_info_shot *shot; /* of a row of pictures, or the tile's */
    const dv_gift *gift;      /* of a row of gifts, */
    int shots;                /* and how many there are */
    int tall;             /* and they are higher than wide: stories */
    int online;           /* a person: here now */
    int role;             /* what `value` says is: 1 the owner, 2 staff */
    int who;              /* whose id it is: DV_WHO_*, for what goes with
                             the name */
    unsigned long rgb[3]; /* a colour for a person's picture: one, */
    int rgbs;             /* or two or three of them */
    int act;              /* of a tile, the id of what is at its right to
                             press: `value` on a button, or a cross */
    int act_w;            /* dv_info_layout's: how wide that is */
    int file;             /* of a tile: 1 + DV_FILE_*, 0 = no file */
    int percent;          /* of the one coming down */
    int sound;            /* the file is to be heard: 1, or 2 = it is now */
    int y; /* dv_info_layout's */
    int h;
} dv_info_row;

typedef struct dv_info {
    dv_info_row row[DV_INFO_ROWS];
    int count;
    int total;
} dv_info;

/* Every row's place for a width; returns the height of them all. */
int dv_info_layout(dv_canvas *c, dv_info *info, int w);
/* The place to press at (x, y) from the top of the first row, w wide:
   -1 = none; and the id of what is there. */
int dv_info_at(const dv_info *info, int w, int x, int y);
int dv_info_id(const dv_info *info, int place);
/* The same at y from the top of what is seen, scrolled so far: there may
   be a month over the row. */
int dv_info_seen_at(const dv_info *info, int w, int x, int y, int scroll);
void dv_info_paint(dv_canvas *c, const dv_info *info, int x, int y, int w,
                   int h, int scroll, int over);

/* The strip over it, DV_TOP_H high. `back`: what is there beside the title
   and the cross. */
#define DV_INFO_WITH_BACK 1
#define DV_INFO_WITH_FIND 2 /* a glass */
#define DV_INFO_WITH_PICKS 4 /* what to do with what is chosen */
#define DV_INFO_WITH_ICON(icon) (((icon) + 1) << 4) /* before the title */
#define DV_INFO_FIND_W 40
#define DV_INFO_BACK_W 54
#define DV_INFO_CLOSE_W 54
#define DV_INFO_TOP_BACK 1
#define DV_INFO_TOP_CLOSE 2
#define DV_INFO_TOP_FIND 3
#define DV_INFO_TOP_FORWARD 4
#define DV_INFO_TOP_DELETE 5
int dv_info_top_at(int back, int w, int x);
void dv_info_top_paint(dv_canvas *c, const char *title, int back, int x,
                       int y, int w, int over);

/* ---- A photo on the whole screen (dv_view.c) ---- */

#define DV_VIEW_PARTS 10 /* an album has no more */
#define DV_VIEW_ZOOM 4

/* What a click does there. */
#define DV_VIEW_CLOSE 1
#define DV_VIEW_PREV 2
#define DV_VIEW_NEXT 3
#define DV_VIEW_SAVE 4
#define DV_VIEW_FORWARD 5
#define DV_VIEW_PHOTO 6 /* the photo itself, and what is round it */
#define DV_VIEW_PLAY 7
#define DV_VIEW_TURN 8 /* a quarter to the left */
#define DV_VIEW_COPY 9
#define DV_VIEW_GO 10 /* to its message */
#define DV_VIEW_DELETE 11
#define DV_VIEW_PART 16 /* + which of its album */
#define DV_VIEW_SIZE 32 /* + which of the sizes it comes in */
#define DV_VIEW_SIZES 4

typedef struct dv_view {
    char name[TG_GUI_NAME_MAX];
    char when[64];
    char caption[TG_GUI_MSG_TEXT_MAX];
    const unsigned char *rgb; /* tight; 0 = nothing yet */
    int rgb_w;
    int rgb_h;
    int serial;    /* another number for another picture */
    int natural_w; /* the size it has, whatever rgb is until it is here */
    int natural_h;
    int percent;   /* on its way; -1 = here */
    int film;      /* a video's picture: DV_VIEW_PLAY plays it */
    int film_percent; /* on its way; -1 = it is not */
    int plain;     /* no message has it: nothing to send on */
    int mine;      /* its message can be deleted */
    int once;      /* seen once: it is neither kept nor sent on */
    int prev;      /* there is one before it, or after it */
    int next;
    int parts;     /* its album, as places in the messages; 0 = none */
    int part_at;
    int part[DV_VIEW_PARTS];
    int sizes;     /* how many it comes in, the smallest first */
    int size_at;   /* the one shown */
    int zoom;      /* 0 = all of it, in the screen */
    int pan_x;     /* how far the screen's middle is from the photo's */
    int pan_y;
    int rough;     /* being moved: quick rather than smooth */
    /* what the painting leaves here */
    dv_cell at;
    dv_cell cell[DV_VIEW_PARTS];
    unsigned char *shown; /* the caller frees it in the end */
    int shown_key[10];
} dv_view;

/* A video there instead (dv_cine.c); the film itself is painted apart. */
#define DV_CINE_HOLD 1 /* it stands still, or goes on */
#define DV_CINE_LINE 2 /* its time: dv_cine_when() */
#define DV_CINE_CLOSE 3
#define DV_CINE_NONE 4
#define DV_CINE_SOUND 5 /* on or off */
#define DV_CINE_LOUD 6  /* its little line */
#define DV_CINE_PREV 7
#define DV_CINE_NEXT 8
typedef struct dv_cine {
    char name[TG_GUI_NAME_MAX];
    char when[64];
    int film_w;
    int film_h;
    unsigned long now; /* milliseconds */
    unsigned long length;
    unsigned long until; /* what is before this is here */
    int held;
    int volume; /* of 100; -1 = it has no sound */
    int prev;   /* there is one before it, or after it */
    int next;
    /* dv_cine_place() leaves here where the film and its box are */
    dv_cell at;
    dv_cell bar;
} dv_cine;
void dv_cine_place(dv_cine *v, int w, int h);
/* How much of its line is behind it, in pixels. */
int dv_cine_part(const dv_cine *v);
void dv_cine_paint(dv_canvas *c, const dv_cine *v, int x, int y, int w,
                   int h, int over);
int dv_cine_at(const dv_cine *v, int w, int h, int x, int y);
/* The time under x, and how loud. */
unsigned long dv_cine_when(const dv_cine *v, int x);
int dv_cine_loud(const dv_cine *v, int x);

void dv_view_paint(dv_canvas *c, dv_view *v, const tg_gui_state *state, int x,
                   int y, int w, int h, int over);
/* The round button of the page before, or after, on a screen w x h. */
void dv_view_nav(dv_canvas *c, int next, int x, int y, int w, int h, int over);
#define DV_VIEW_NAV_W 90 /* either side, where a click turns the page */
/* DV_VIEW_..., 0 = outside. */
int dv_view_at(const dv_view *v, int w, int h, int x, int y);
/* It is larger than the screen: the mouse can move it. */
int dv_view_moves(const dv_view *v, int w, int h);
/* In (1), out (-1), or back to all of it (0). */
void dv_view_zoom(dv_view *v, int step);

/* ---- Stories (dv_story.c) ---- */

/* Someone who has some, in the row over the chats. */
typedef struct dv_teller {
    char name[TG_GUI_NAME_MAX];
    char initials[TG_GUI_INITIALS_MAX];
    int color;
    unsigned long id_hi;
    unsigned long id_lo;
    int unseen; /* at least one of them */
} dv_teller;

typedef struct dv_strip {
    const dv_teller *of;
    int count;
    int x;    /* how far it was moved, in pixels */
    int over; /* dv_strip_at's */
    int plain; /* people, without the rings of the stories */
} dv_strip;

#define DV_STRIP_H 88
#define DV_STRIP_CELL 72
#define DV_STRIP_BACK (-2) /* the little arrows at its ends */
#define DV_STRIP_ON (-3)

void dv_strip_paint(dv_canvas *c, const dv_strip *s, int x, int y, int w);
/* Which of them is at (x, y) of a row w wide, or an arrow; -1 = nothing. */
int dv_strip_at(const dv_strip *s, int w, int x, int y);
/* Moved by so many pixels, as far as there are any. 1 = it did. */
int dv_strip_move(dv_strip *s, int w, int by);
/* The ring round a picture of 46 pixels, 56 wide. */
void dv_story_ring(dv_canvas *c, int x, int y, int unseen);

/* One of them being watched, on the whole screen. What a click does: */
#define DV_STORY_CLOSE 1
#define DV_STORY_PREV 2 /* the one before, by the frame's left side */
#define DV_STORY_NEXT 3
#define DV_STORY_HOLD 4
#define DV_STORY_SOUND 5
#define DV_STORY_HEART 6
#define DV_STORY_REPLY 7
#define DV_STORY_WORDS 8 /* all of a long text, or its beginning again */
#define DV_STORY_BACK 9  /* whoever is before this one, */
#define DV_STORY_ON 10   /* or after */
#define DV_STORY_VIEWS 11 /* who saw it, one's own */
#define DV_STORY_LINK 12
#define DV_STORY_SEND 13 /* what was typed */
#define DV_STORY_STOP 14 /* no more typing: anywhere else */
#define DV_STORY_REACT 20 /* + which of the reactions, while one types */
#define DV_STORY_REACTS 7

#define DV_STORY_TOP 88 /* the bars and who it is: their shade */
#define DV_STORY_BARS 16
#define DV_STORY_FOOT 60 /* under the frame: the reply and the heart */
#define DV_STORY_BG 0x181818UL

typedef struct dv_story_side { /* who is before or after */
    dv_teller who; /* no name = nobody */
    const unsigned char *rgb; /* their story, if it is known already */
    int rgb_w;
    int rgb_h;
    int serial;
    dv_cell at;           /* left by the painting, as the next ones */
    unsigned char *shown; /* the caller frees it in the end */
    int shown_key[3];
} dv_story_side;

typedef struct dv_story {
    dv_teller who;
    char when[64];
    const char *caption; /* 0 = none */
    const char *note;    /* why there is nothing to see, 0 = there is */
    int count; /* a bar each */
    int now;
    int part;    /* how much of this one is over, in thousandths */
    int held;
    int percent; /* it is on its way; -1 = it is here */
    int volume;  /* of 100; -1 = it has no sound */
    int answers; /* it takes a reply and a heart: not one's own */
    int hearted;
    int link;    /* its address may be asked for */
    const char *typed; /* the reply as far as it is written, 0 = none is */
    long views;  /* who saw it, how many: one's own; -1 = not one's own */
    long loved;
    int wide;    /* all of the caption */
    int prev;
    int next;
    const unsigned char *rgb; /* tight; 0 = nothing yet, or a film */
    int rgb_w;
    int rgb_h;
    int serial;
    dv_story_side side[2];
    /* what the painting leaves here */
    dv_cell at;    /* the frame */
    dv_cell words;
    int more;      /* not all of the caption is there */
    char cut[1028];
    int cut_h;
    int cut_key[4];
    unsigned char *shown; /* the caller frees it in the end */
    int shown_key[5];
} dv_story;

/* Where everything is on a screen w x h. */
void dv_story_place(dv_story *v, int w, int h);
/* The size a picture w x h is shown at: it covers the frame if it is about
   as long and narrow, else all of it is in there. */
void dv_story_fit(const dv_story *v, int w, int h, int *to_w, int *to_h);
/* A film's next picture, at that size. 0 = no memory. */
int dv_story_put(dv_canvas *c, dv_story *v, const unsigned char *rgb, int w,
                 int h);
void dv_story_paint(dv_canvas *c, dv_story *v, int x, int y, int w, int h,
                    int over);
/* The frame alone, its corner at (x, y). */
void dv_story_frame(dv_canvas *c, dv_story *v, int x, int y, int over);
/* What is under it alone, as wide and DV_STORY_FOOT high. */
void dv_story_foot(dv_canvas *c, const dv_story *v, int x, int y, int over);
/* A picture as a story w x h: all of it, or its sides cut a little, with
   what is missing dark. The caller frees it; 0 = no memory. */
unsigned char *dv_story_page(const unsigned char *rgb, int w, int h, int fw,
                             int fh);
/* DV_STORY_..., 0 = outside. */
int dv_story_at(const dv_story *v, int w, int h, int x, int y);
/* How much of its bar is behind it, in pixels. */
int dv_story_part(const dv_story *v);
void dv_story_free(dv_story *v);

/* ---- The square, or any part, of a picture (dv_crop.c) ---- */

#define DV_CROP_W 440     /* the whole of it, */
#define DV_CROP_H 400     /* and the highest a picture is shown */
#define DV_CROP_LEAST 160 /* pixels a side; less only if it has not so many */
#define DV_CROP_MOVE 10   /* what dv_crop_at returns besides DV_SEND_... */
#define DV_CROP_CORNER 11 /* + 1 at the right, + 2 at the bottom */
#define DV_CROP_SIDE 15   /* + 0 left, 1 top, 2 right, 3 bottom */
#define DV_CROP_TURN 5    /* the button that turns it, for any part */
#define DV_CROP_PART 32   /* as DV_CROP_LEAST, for any part */

typedef struct dv_crop {
    unsigned char *rgb; /* the picture, w x h; freed at the end */
    int w;
    int h;
    int x; /* the square, in its pixels */
    int y;
    int side;
    int tall; /* side x tall; a square's is as its side */
    int any;  /* 1 = any part of it, 0 = a square */
    int least;
    dv_cell at;           /* where the picture is shown, */
    unsigned char *shown; /* as large as that, */
    unsigned char *lit;   /* and with the square drawn */
    int hold; /* what the mouse has, and where it took it */
    int grab_x;
    int grab_y;
    const char *cancel;
    const char *go;
} dv_crop;

/* The largest square, in the middle. The picture is the crop's from here on,
   whatever comes of it. 0 = done, 1 = no memory. */
int dv_crop_begin(dv_crop *v, unsigned char *rgb, int w, int h);
/* The same for any part of it, which can be turned as well: all of it. */
int dv_crop_begin_any(dv_crop *v, unsigned char *rgb, int w, int h);
/* A quarter to the left, the part with it; 1 = no memory, it is as it was. */
int dv_crop_turn(dv_crop *v);
void dv_crop_end(dv_crop *v);
int dv_crop_h(const dv_crop *v);
/* What is there: DV_SEND_CANCEL, DV_SEND_GO, DV_CROP_..., 0 = nothing. */
int dv_crop_at(dv_canvas *c, const dv_crop *v, int x, int y);
/* It is taken there; the mouse went there with it: 1 = the square is
   another. */
void dv_crop_hold(dv_crop *v, int what, int x, int y);
int dv_crop_drag(dv_crop *v, int x, int y);
/* `only` = the picture alone, the rest is there. */
void dv_crop_paint(dv_canvas *c, const dv_crop *v, int x, int y, int over,
                   int only);
/* The square cut out, `most` pixels a side at the most, for the caller to
   free: 0 = no memory. The picture is spent. */
unsigned char *dv_crop_cut(dv_crop *v, int most, int *side);
/* The part cut out, w x h, in the crop's own memory. The picture is spent. */
const unsigned char *dv_crop_taken(dv_crop *v, int *w, int *h);

/* ---- A box with fields to fill (dv_form.c) ---- */

#define DV_FORM_CHECKS 4
#define DV_FORM_PICK 9   /* the row with a menu */
#define DV_FORM_CHECK 10 /* + which switch; the buttons are DV_SEND_... */
#define DV_FORM_ROWS 6
#define DV_FORM_ROW 20   /* + which of the rows that may be taken */
#define DV_FORM_CREDIT 30
#define DV_FORM_ROW_H 42 /* a field, its line under it */
#define DV_FORM_RING_W 30

typedef struct dv_form {
    const char *title;
    const char *note; /* what it is for, 0 = nothing */
    const char *pick; /* what a menu chooses, 0 = no such row... */
    const char *picked; /* ...and what is chosen */
    const char *check[DV_FORM_CHECKS];
    int on[DV_FORM_CHECKS];
    int checks;
    const char *row[DV_FORM_ROWS]; /* what was found: its name, and more */
    const char *under[DV_FORM_ROWS];
    int rows;
    const char *credit; /* who found them, a link; there with the rows */
    const char *bad; /* what is wrong with what is there, 0 = nothing */
    const char *cancel;
    const char *go;
} dv_form;

/* Text over several lines, broken at the spaces; paint 0 = only count.
   Centred lines when `centre` is set. The number of lines. */
int dv_wrapped(dv_canvas *c, int font, unsigned long rgb, int x, int y, int w,
             const char *text, int centre, int paint);
/* A tick in its square, or the empty square, and its words: a row
   DV_SEND_SWITCH_H high. */
void dv_tick(dv_canvas *c, const char *text, int on, int x, int y, int w);
int dv_form_top_h(dv_canvas *c, const dv_form *f, int w);
void dv_form_top_paint(dv_canvas *c, const dv_form *f, int x, int y, int w,
                       int h);
int dv_form_foot_h(const dv_form *f);
int dv_form_foot_at(dv_canvas *c, const dv_form *f, int w, int x, int y);
void dv_form_foot_paint(dv_canvas *c, const dv_form *f, int x, int y, int w,
                        int over);
/* Before a field: whether it is the one chosen of them. */
void dv_form_ring(dv_canvas *c, int on, int x, int y, int w, int h);

/* A question and its answers (dv_ask.c). */
#define DV_ASK_ANSWERS 5
#define DV_ASK_LOVE 1  /* "Support development" (dv_love.c) */
#define DV_ASK_ABOUT 2 /* dv_about.c */
typedef struct dv_ask {
    const char *title;
    const char *text;
    const char *answer[DV_ASK_ANSWERS]; /* the way out is the last */
    int count;
    int gone; /* the answers take something away: they are red */
    int w;
    char words[200];
    int look;  /* DV_ASK_..., 0 = a plain question */
    int enter; /* the answer Return gives */
    const char *open; /* DV_ASK_LOVE: on the buttons, and its two texts */
    char said[2][260];
} dv_ask;
void dv_ask_set(dv_ask *a, const char *title, const char *text,
                const char *answers, int gone);
int dv_ask_h(dv_canvas *c, const dv_ask *a);
int dv_ask_at(dv_canvas *c, const dv_ask *a, int x, int y);
int dv_ask_said(const dv_ask *a, int k);
void dv_ask_paint(dv_canvas *c, const dv_ask *a, int x, int y, int over);

/* "Support development" (dv_love.c): Patreon, GitHub, Ko-fi and the way out.
   dv_ask's own calls take it from there. */
#define DV_LOVE_PLACES 3
void dv_love_set(dv_ask *a, const char *title, const char *text,
                 const char *answers, const char *open);
int dv_love_h(dv_canvas *c, const dv_ask *a);
void dv_love_place(dv_canvas *c, const dv_ask *a, int k, dv_cell *at);
void dv_love_paint(dv_canvas *c, const dv_ask *a, int x, int y, int over);
/* From colour a to colour b, `at` of `of` steps on the way. */
unsigned long dv_between(unsigned long a, unsigned long b, int at, int of);
/* A place to go to: its name, its address under it (0 = none, and the name
   may take two lines) and its button; the sign at the left is the caller's. */
void dv_place_card(dv_canvas *c, const dv_cell *at, unsigned long rgb,
                   const char *name, const char *address, const char *button,
                   int over);

/* "About" (dv_about.c), and the icon in it, a PNG (crest.c). */
/* What it says: `body` without the line about icons this program has not,
   and `thanks` after the others'. */
void dv_about_text(char *out, unsigned long size, const char *body,
                   const char *thanks);
int dv_about_set(dv_ask *a, const char *title, const char *version,
                 const char *newer, const char *text, const char *answers);
int dv_about_h(dv_canvas *c, const dv_ask *a);
void dv_about_place(dv_canvas *c, const dv_ask *a, int k, dv_cell *at);
void dv_about_paint(dv_canvas *c, const dv_ask *a, int x, int y, int over);
extern const unsigned long dv_crest_size;
extern const unsigned char dv_crest[];

#endif
