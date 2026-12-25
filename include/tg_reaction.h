/* Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef TG_REACTION_H
#define TG_REACTION_H

#define TG_REACTION_MAX 4
#define TG_REACTION_DEFAULTS 10

/* Byte fields avoid long alignment in the replicated message arrays. Only
   the displayed scalar survives; custom, paid and compound emoji use '*'. */
typedef struct tg_reaction {
    unsigned char emoji[3];
    unsigned char count[4];
    unsigned char chosen;
#if defined(TG_GUI_DEVICES_APART)
    unsigned char custom[8]; /* the document of a custom one, high first */
#endif
} tg_reaction;

/* Who reacted lately (messageReactions' recent_reactions), at most three,
   as the official clients draw no more faces than that: each one's peer id
   (eight bytes, high word first) and the chip (items[]) it belongs to. */
#define TG_REACTION_RECENT_MAX 3

typedef struct tg_reactions {
    unsigned char count;
    unsigned char min; /* TG_REACTIONS_MIN | TG_REACTIONS_NAMED */
    tg_reaction items[TG_REACTION_MAX];
    unsigned char recent_count;
    unsigned char recent_item[TG_REACTION_RECENT_MAX];
    unsigned char recent_id[TG_REACTION_RECENT_MAX][8];
} tg_reactions;

/* min's bits: a min update (no chosen order), and Telegram names who
   reacted (can_see_list: getMessageReactionsList may be asked). */
#define TG_REACTIONS_MIN 1U
#define TG_REACTIONS_NAMED 2U
#define TG_REACTIONS_TAGS 4U /* they are the tags of a saved message */

unsigned long tg_reaction_codepoint(const tg_reaction *reaction);
unsigned long tg_reaction_count(const tg_reaction *reaction);
void tg_reaction_set(tg_reaction *reaction, unsigned long cp,
                     unsigned long count, int chosen);
#if defined(TG_GUI_DEVICES_APART)
/* The custom emoji it is, 0 = it is a plain one. */
/* The one paid for with Stars has this for both halves of its number. */
#define TG_REACTION_PAID_ID 0xffffffffUL
int tg_reaction_paid(const tg_reaction *reaction);
int tg_reaction_custom(const tg_reaction *reaction, unsigned long *id_hi,
                       unsigned long *id_lo);
void tg_reaction_custom_set(tg_reaction *reaction, unsigned long id_hi,
                            unsigned long id_lo);
/* The same emoji, however many times. Two unknown ones are not. */
int tg_reaction_same(const tg_reaction *a, const tg_reaction *b);
/* An account with Premium gives up to three: `what` goes among the user's
   own of a message, or comes off them; the oldest leaves for a fourth. How
   many there are in out (room for three), and whether it was taken off. */
#define TG_REACTION_OWN_MAX 3
int tg_reaction_own_with(const tg_reactions *reactions,
                         const tg_reaction *what, int most, tg_reaction *out,
                         int *off);
#endif
#if defined(TG_GUI_DEVICES_APART)
/* A tag of Saved Messages, its name in UTF-8. */
#define TG_MTPROTO_SAVED_TAGS_MAX 48
typedef struct tg_mtproto_saved_tag {
    tg_reaction what;
    char title[52]; /* 12 letters at the most */
} tg_mtproto_saved_tag;
#endif
unsigned long tg_reaction_parse_emoji(const char *text);
unsigned long tg_reaction_default(int index);
const char *tg_reaction_name(int index);
const char *tg_reaction_utf8(int index);
int tg_reaction_choice(const tg_reactions *reactions, int index);
/* The standard reactions, the only plain emoji Telegram accepts: entry i's
   codepoint and short name (0 and "" past the end), and the codepoint of a
   name, 0 when no reaction has it. */
#define TG_REACTION_STANDARD 69
unsigned long tg_reaction_standard(int index);
const char *tg_reaction_standard_name(int index);
unsigned long tg_reaction_standard_find(const char *name);
/* Who reacted: note peer (hi, lo) on the chip whose codepoint is cp
   (0 when it was not shown or no room is left); read entry k back, its chip
   in *item (0 past the end). */
int tg_reactions_add_recent(tg_reactions *reactions, unsigned long cp,
                            unsigned long id_hi, unsigned long id_lo);
int tg_reactions_recent(const tg_reactions *reactions, int k, int *item,
                        unsigned long *id_hi, unsigned long *id_lo);
/* 1 when the faces can stand for the counts, as on the official clients:
   three reactions at most on the message, and every one of them known. */
int tg_reactions_faces(const tg_reactions *reactions);
/* The codepoint to send for `cp` on a message: 0 (take it back) when it is
   already the user's own reaction there. */
unsigned long tg_reaction_choice_cp(const tg_reactions *reactions,
                                    unsigned long cp);
/* UTF-8 of a reaction codepoint into out (at least 5 bytes), as Telegram
   lists them: bare, no variation selector. 0 when cp is not encodable. */
int tg_reaction_encode(unsigned long cp, char *out);

/* The reactions a chat allows (its full chat's available_reactions). */
#define TG_REACTIONS_ALLOW_ALL 0
#define TG_REACTIONS_ALLOW_NONE 1
#define TG_REACTIONS_ALLOW_SOME 2
#define TG_REACTION_ALLOWED_MAX 72
typedef struct tg_reactions_allowed {
    int mode;
    int count;
    unsigned long cps[TG_REACTION_ALLOWED_MAX];
#if defined(TG_GUI_DEVICES_APART)
    int most; /* different ones a post may have, 0 = not said */
    int paid; /* those paid with Stars: 1 no, 2 yes; 0 = left as it is */
#endif
} tg_reactions_allowed;
#if defined(TG_GUI_DEVICES_APART)
#define TG_REACTION_POST_MAX 11 /* as many as Telegram ever takes */
#endif

#endif
