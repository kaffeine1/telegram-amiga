/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Amigram native GUI (Phase 5b). Portable model + renderer over a thin
 * per-platform backend (Intuition/RastPort). The console/TUI is a separate
 * front-end; both share the MTProto core and notification helpers. See
 * docs/GUI_ARCHITECTURE.md.
 */

#ifndef TG_GUI_H
#define TG_GUI_H

#include "tg_reaction.h"
#include "tg_notify.h"

/* Themes are skins over the same pen roles below; the renderer is theme-blind. */
#define TG_GUI_THEME_DARK 0  /* default modern theme */
#define TG_GUI_THEME_LIGHT 1 /* follow Workbench pens */
#define TG_GUI_THEME_AMIRC 2 /* future classic skin */

/* Ordered-dither strength for photos rendered through the pen-grid fallback.
   FULL is zero so a memset-initialized GUI state keeps the historical default. */
#define TG_GUI_PHOTO_DITHER_FULL 0
#define TG_GUI_PHOTO_DITHER_LIGHT 1
#define TG_GUI_PHOTO_DITHER_OFF 2

/* Colour roles. The backend resolves these to pens/RGB for the active theme so
   the portable renderer never hard-codes a colour. */
#define TG_GUI_PEN_WINDOW 0      /* window background */
#define TG_GUI_PEN_SURFACE 1     /* sidebar, panels, incoming bubble */
#define TG_GUI_PEN_TEXT 2        /* primary text */
#define TG_GUI_PEN_TEXT_DIM 3    /* secondary text, timestamps */
#define TG_GUI_PEN_ACCENT 4      /* selection, own bubble, send button */
#define TG_GUI_PEN_ACCENT_TEXT 5 /* text on an accent fill */
#define TG_GUI_PEN_SELECT 6      /* selected chat-row tint */
#define TG_GUI_PEN_BADGE 7       /* unread badge fill */
#define TG_GUI_PEN_BADGE_TEXT 8  /* unread badge number */
#define TG_GUI_PEN_READ 9        /* read-receipt double check (azure on own bubble) */
/* Context-popup pens: SYSTEM colours (0.0.8, matches the new-look menubar).
   The Amiga backend resolves these from the screen's DrawInfo (BACKGROUND/
   TEXT/FILL/FILLTEXT/SHADOW), so the popup follows the user's own menu
   theme; the table RGB values are only the no-DrawInfo fallback. */
#define TG_GUI_PEN_MENU_BACK 10     /* popup surface (system background) */
#define TG_GUI_PEN_MENU_TEXT 11     /* popup item text (system text) */
#define TG_GUI_PEN_MENU_FILL 12     /* hovered item fill (system fill) */
#define TG_GUI_PEN_MENU_FILLTEXT 13 /* hovered item text (system fill text) */
#define TG_GUI_PEN_MENU_FRAME 14    /* popup outline (system shadow) */
#define TG_GUI_PEN_LINK 15          /* clickable URL in an incoming bubble */
#define TG_GUI_PEN_COUNT 16

/* The React chooser's longest list: every standard reaction. */
#define TG_GUI_REACT_CHOICES_MAX TG_REACTION_ALLOWED_MAX

/* Distinct avatar / sender tints, resolved by the backend like the pens. */
#define TG_GUI_AVATAR_COLORS 6
/* Sender names in groups: a lighter shade of each avatar tint, one pen per
   tint from this index on. */
#define TG_GUI_PEN_NAME_BASE (TG_GUI_PEN_COUNT + TG_GUI_AVATAR_COLORS)

typedef struct tg_gui_rect {
    int x;
    int y;
    int w;
    int h;
} tg_gui_rect;

/* Inline text styling, a bitmask the renderer derives from the internal
   entity markers in tg_text_style.h, inserted at parse time,
   and applies through the backend's set_style hook before drawing each run. */
#define TG_GUI_STYLE_BOLD   1
#define TG_GUI_STYLE_ITALIC 2
#define TG_GUI_STYLE_CODE   4
#define TG_GUI_STYLE_STRIKE 8
#define TG_GUI_STYLE_UNDERLINE 16 /* clickable URLs (0.0.8) */
#define TG_GUI_STYLE_SPOILER 32 /* hidden text: a bar until it is clicked */
#define TG_GUI_STYLE_NOTE 64 /* the addresses after the text: drawn as text */
#define TG_GUI_STYLE_ULINE 128 /* underlined words, not a link: the backend
                                  draws them as TG_GUI_STYLE_UNDERLINE in the
                                  text's own pen */

/* Per-platform drawing shim. The portable renderer owns all layout and only
   calls these. The host build supplies a recording backend for the self-test. */
typedef struct tg_gui_backend tg_gui_backend;
struct tg_gui_backend {
    void *context;
    int (*width)(tg_gui_backend *backend);
    int (*height)(tg_gui_backend *backend);
    int (*line_height)(tg_gui_backend *backend);
    int (*text_width)(tg_gui_backend *backend, const char *text,
                      unsigned long length);
    void (*fill_rect)(tg_gui_backend *backend, int pen, tg_gui_rect rect);
    void (*avatar_fill)(tg_gui_backend *backend, int color_index,
                        tg_gui_rect rect);
    void (*draw_text)(tg_gui_backend *backend, int pen, int x, int baseline,
                      const char *text, unsigned long length);
    /* Apply a TG_GUI_STYLE_* bitmask to subsequent draw_text calls. NULL on
       backends that render plain (the renderer then just skips the markers). */
    void (*set_style)(tg_gui_backend *backend, int style);
    /* OPTIONAL: baseline to top of the layout cell. A small font may sit
       centred inside a taller emoji cell; caret/selection use that same cell.
       NULL falls back to the old approximation. */
    int (*font_ascent)(tg_gui_backend *backend);
    /* OPTIONAL: native font height, without emoji padding. Avatar dimensions
       follow this metric so changing text spacing does not resize them.
       NULL falls back to line_height minus the normal two-pixel leading. */
    int (*font_height)(tg_gui_backend *backend);
    /* OPTIONAL: draw the peer's real avatar (decoded stripped thumb) into rect.
       Returns 1 when it drew, 0 to make the renderer fall back to the classic
       initials square. NULL on backends without image support (host tests). */
    int (*avatar_image)(tg_gui_backend *backend, unsigned long peer_id_hi,
                        unsigned long peer_id_lo, tg_gui_rect rect);
    /* OPTIONAL: draw sheet glyph `index` scaled into the size x size square
       at (x, y_top), index 0 of the palette left untouched. A backend whose
       draw_text handles emoji pairs itself needs no caller to use this; it
       is here for the picker grid. Returns 1 when drawn. */
    int (*glyph_image)(tg_gui_backend *backend, unsigned long index, int x,
                       int y_top, int size);
    /* OPTIONAL: replay a cached message photo into rect, clipped to the
       transcript viewport. Returns 1 when drawn, 0 for the text fallback. */
    int (*photo_image)(tg_gui_backend *backend, unsigned long photo_id_hi,
                       unsigned long photo_id_lo,
                       unsigned long source_w, unsigned long source_h,
                       tg_gui_rect rect, tg_gui_rect clip);
    /* OPTIONAL: pill/disc fill (cap radius = h/2) drawn by the backend so it
       can smooth the edge where the screen affords exact colours. NULL makes
       the renderer fall back to its own one-run-per-row fill (host
       recorders). round_bg names the pen role painted UNDER the round shape;
       the renderer sets it before every round-chrome call, avatars included,
       so the smoothed edge blends toward the right background. */
    void (*fill_pill)(tg_gui_backend *backend, int pen, tg_gui_rect rect);
    /* OPTIONAL: opaque popup bounds, including the frame. A buffered backend
       can restore these pixels after direct photo replay without drawing text
       or allocating glyphs while the window's layer is locked. */
    void (*popup_area)(tg_gui_backend *backend, tg_gui_rect rect);
    /* OPTIONAL (0.9 step 11): the chat's background picture drawn over the
       window colour of the messages' area; 0 = none drawn. */
    int (*backdrop)(tg_gui_backend *backend, tg_gui_rect area);
    int round_bg;
    /* OPTIONAL (1.0): a sticker panel cell's still, by the sticker's
       document id, scaled into rect; 0 = not ready (the backend may then
       start making it), and the cell shows the emoji. */
    int (*sticker_image)(tg_gui_backend *backend, unsigned long id_hi,
                         unsigned long id_lo, tg_gui_rect rect);
};

/* Sidebar capacity. Raised from 32 so a congested account shows far more of its
   chats at once; m68k stays lower for its tighter RAM box. Must stay <=
   TG_CHAT_LIST_MAX and TG_MTPROTO_PEER_CACHE_MAX (the display is their min). */
#ifndef TG_GUI_MAX_CHATS /* overridable: host ASan runs can force the m68k
                            profile (see TG_MTPROTO_MESSAGE_TEXT_LIST_MAX) */
#if defined(__m68k__)
#define TG_GUI_MAX_CHATS 64
#elif defined(TG_GUI_DEVICES_APART)
#define TG_GUI_MAX_CHATS 512
#else
#define TG_GUI_MAX_CHATS 128
#endif
#endif
#ifndef TG_GUI_MAX_MESSAGES /* overridable: the 68000 LOWMEM build shrinks the
                               backlog to fit a 4 MB fast-RAM machine */
#define TG_GUI_MAX_MESSAGES 100 /* deeper backlog at open (was 64); the open
                                   getHistory loads ~90, leaving room for live ones */
#endif
#define TG_GUI_NAME_MAX 48
/* What the status says: one short line under the chat, or, where the
   frontend shows it over several (TG_GUI_DEVICES_APART), all of it. The
   buffer a sentence of n characters is put together in goes with it. */
#if defined(TG_GUI_DEVICES_APART)
#define TG_GUI_STATUS_MAX 256
#define TG_GUI_STATUS_LINE(n) TG_GUI_STATUS_MAX
#else
#define TG_GUI_STATUS_MAX TG_GUI_NAME_MAX
#define TG_GUI_STATUS_LINE(n) (n)
#endif
#define TG_GUI_TEXT_MAX 256

/* Emoji in Latin-1 text. An Amiga keyboard produces Latin-1, so an emoji in
   the composer is a two byte escape: a prefix byte from the C1 control range,
   which no keymap emits, followed by an index byte from 0x21..0x7E with '@'
   left out (it would wake the mention popup). 93 slots per prefix, two
   prefixes, 186 addressable glyphs, against 147 in the sheet today. The
   backends measure and draw a pair as one square cell of the line height
   showing the sheet glyph; the wrap never splits one; the send path expands
   it to the codepoint's UTF-8. Reception can use the same pairs later, so a
   received emoji and a sent one are the same thing on screen. */
#define TG_GUI_EMOJI_PREFIX0 0x80U
#define TG_GUI_EMOJI_PREFIX1 0x81U
#define TG_GUI_EMOJI_INDEX_MIN 0x21U
#define TG_GUI_EMOJI_INDEX_MAX 0x7EU
#define TG_GUI_EMOJI_PER_PREFIX 93UL /* 0x21..0x7E minus '@' */
#define TG_GUI_EMOJI_MAX (2UL * TG_GUI_EMOJI_PER_PREFIX)
/* Cyrillic beside Latin (1.0): with a second font for Cyrillic set, a
   Cyrillic letter the text's own character set lacks travels as a pair
   too, prefix 0x82 or 0x83 and the same index bytes, so measuring, the
   wrap, the composer and the cursor keep one byte stream and Latin
   accents and Cyrillic sit in one message. Its index, as tg_gui_emoji_
   pair_at gives it, runs on from the emoji's: TG_GUI_CYR_BASE + the
   letter's place among U+0400..U+045F, then U+0490 and U+0491. The
   window draws it with the second font; text for the system (a
   requester, a menu) spells it in Latin letters, as before. */
#define TG_GUI_CYR_PREFIX0 0x82U
#define TG_GUI_CYR_PREFIX1 0x83U
#define TG_GUI_CYR_BASE TG_GUI_EMOJI_MAX
#define TG_GUI_CYR_MAX 98UL
#if defined(TG_GUI_DEVICES_APART)
/* A front end that knows every emoji: the ones the sheet lacks run on from
   the Cyrillic letters, TG_GUI_MORE_BASE + the emoji's place among them all,
   and take the C1 bytes from there up. The front end gives the two calls. */
#define TG_GUI_MORE_BASE (TG_GUI_CYR_BASE + TG_GUI_CYR_MAX)
#define TG_GUI_MORE_MAX 2200UL
/* and after those the custom ones, by slot (tg_mtproto_own_emoji) */
#define TG_GUI_OWN_BASE (TG_GUI_MORE_BASE + TG_GUI_MORE_MAX)
#define TG_GUI_OWN_MAX 480UL
#define TG_GUI_PAIR_LAST 0x9FU
#define TG_GUI_WIRE_TIMES 6 /* a pair can stand for a family of four */
#define TG_GUI_PAIR_END (TG_GUI_OWN_BASE + TG_GUI_OWN_MAX)
/* The index of the longest emoji the text begins with, -1 = with none;
   *used = its bytes. */
int tg_gui_more_match(const char *utf8, unsigned long *used);
/* The same when it has a skin tone, which the call above passes over: such
   an emoji has a slot among the custom ones, and is sent as it is. And what
   an index is of without its tone; itself when it has none. */
int tg_gui_more_toned(const char *utf8, unsigned long *used);
unsigned long tg_gui_more_plain(unsigned long index);
/* An emoji's UTF-8, any of them: its length, 0 = no such index or no room. */
unsigned long tg_gui_more_utf8(unsigned long index, char *out,
                               unsigned long size);
#else
#define TG_GUI_PAIR_LAST TG_GUI_CYR_PREFIX1
#define TG_GUI_WIRE_TIMES 2 /* the text on its way, in UTF-8 */
#define TG_GUI_PAIR_END (TG_GUI_CYR_BASE + TG_GUI_CYR_MAX)
#endif
#define TG_GUI_PAIR_PREFIX(c) \
    ((unsigned char)(c) >= TG_GUI_EMOJI_PREFIX0 && \
     (unsigned char)(c) <= TG_GUI_PAIR_LAST)
/* 1 while the window has its Cyrillic font open: received text then
   makes Cyrillic pairs; 0 keeps the Latin spelling. */
extern int tg_gui_cyr_pairs;
/* The codepoint of a pair's index when it is a Cyrillic letter, else 0. */
unsigned long tg_gui_cyr_codepoint(unsigned long index);
/* The two bytes of a Cyrillic codepoint into out[2]; 0 when not one. */
int tg_gui_cyr_encode(unsigned long codepoint, char *out);
#define TG_GUI_EMOJI_RECENT_MAX 12
/* The sticker panel (1.0): the stickers of one tab at most (the session's
   page holds as many, fewer on the 68k), and each cell's label: its emoji
   as the window draws text (an emoji pair when the sheet has the glyph,
   else an emoticon). */
#define TG_GUI_STICKER_CELLS_MAX 120
#define TG_GUI_STICKER_LABEL_MAX 8
/* 1 when a pair starts at text[i] (i < len), with its glyph index in *index
   (an emoji below TG_GUI_CYR_BASE, a Cyrillic letter from it). */
int tg_gui_emoji_pair_at(const char *text, unsigned long len, unsigned long i,
                         unsigned long *index);
/* Writes the two bytes for glyph `index` into out[2]; 0 when out of range. */
int tg_gui_emoji_encode(unsigned long index, char *out);
/* A composer text longer than one message goes as several (issue #14).
   The part that goes first, out of text[0..len): all of it when it fits in
   `limit` bytes, else up to the last line break within them, or the last
   space when no line break falls in their second half; one long word is cut
   at `limit`, before an emoji pair rather than inside it. Returns the part's
   length, the line breaks and spaces it was cut on left out; *next is where
   the following part begins, past them. */
unsigned long tg_gui_message_part(const char *text, unsigned long len,
                                  unsigned long limit, unsigned long *next);
/* How many messages the composer text makes at `limit` bytes each, parts
   of nothing but spaces and line breaks left out. */
unsigned long tg_gui_message_parts(const char *text, unsigned long limit);
/* 1 when text[0..len) holds nothing but spaces and line breaks. */
int tg_gui_message_part_blank(const char *text, unsigned long len);
/* Bytes of the text unit starting at text[i]: 2 for a pair, else 1. */
unsigned long tg_gui_text_unit_len(const char *text, unsigned long len,
                                   unsigned long i);
/* Plain GUI text and the composer keep emoji pairs but drop style markers.
   dest may equal src. */
void tg_gui_strip_markers(char *dest, unsigned long size, const char *src);
/* The same for a place with one line, where the numbers and the addresses
   of links with a text of their own only take room: without them. */
void tg_gui_strip_to_line(char *dest, unsigned long size, const char *src);
/* Width of the pinned chat's pin mark for this line height. */
int tg_gui_pin_mark_width(int lh);
/* Only our own painter draws a pair as a glyph: any font shows its prefix
   byte as a box. Text that leaves the painter (the pop-up, a requester, a
   window title, the clipboard) is copied with each pair turned into its text
   emoticon, cut before an emoticon that would not fit. Internal entity
   markers are stripped too. */
/* The logo of About (include/tg_logo_data.h, scripts/make-logo.py): its
   size as stored, and its ink at (x, y) of a w x h copy, 0 (none) to 255,
   the average of the stored pixels that cell covers. */
int tg_gui_logo_width(void);
int tg_gui_logo_height(void);
unsigned int tg_gui_logo_sample(int w, int h, int x, int y);
/* Which of n shades draws ink v at (x, y): levels[] climbs from 0 to 255,
   and an ink between two of them is a 4x4 ordered dither of the two, so
   five shades on a truecolour screen and two or three on a paletted one
   both show the logo's greys. */
int tg_gui_logo_pick(const unsigned char *levels, int n, unsigned int v,
                     int x, int y);
/* One pixel of an avatar drawn in RGB: rgb is its grid x grid source,
   (x, y) a pixel of the w x h place, px the background in and the result
   out (bilinear source, soft disc edge). */
void tg_gui_rgb_avatar_pixel(const unsigned char *rgb, int grid, int w, int h,
                             int x, int y, unsigned char *px);
/* The same for an emoji glyph of the sheet: nearest, index 0 transparent.
   The Amiga backend follows this rule but writes each row's runs of colour
   straight to the frame, with no background to read. */
void tg_gui_rgb_emoji_pixel(const unsigned char *glyph, int w, int h, int x,
                            int y, unsigned char *px);
void tg_gui_emoji_expand_pairs(char *dest, unsigned long size,
                               const char *src);
/* A text for a system requester, from one in the display's characters:
   the emoji as the emoticons the system font can draw, the style marks
   dropped, every '%' doubled (a requester reads its text as a format),
   and at most `max_lines` lines, a last "..." standing for the rest. */
void tg_gui_requester_text(char *dest, unsigned long size, const char *src,
                           int max_lines);
/* '@' mention autocomplete popup (composer). */
/* A poll's answers as its menu lists them: what the protocol keeps, a mark
   and the text each. */
#define TG_GUI_POLL_ITEMS_MAX 12
#define TG_GUI_POLL_ITEM_LEN 56
/* How many people the popup holds at a time (what is typed narrows them),
   and how many of them it shows: the list scrolls under the highlight. */
#if defined(__m68k__)
#define TG_GUI_MENTION_MAX 12
#else
#define TG_GUI_MENTION_MAX 64 /* the members asked for, all in one list */
#endif
#define TG_GUI_MENTION_ROWS 8
#define TG_GUI_MENTION_LEN 56
/* Wide enough for "Name Surname @username"; narrower in a narrow window. */
#define TG_GUI_MENTION_POPUP_W 300
/* Received-message body buffer, decoupled from the 256-byte preview/input/name
   size so long messages are not truncated at ingestion. It holds the GUI's own
   form of the text, Latin-1 with two-byte emoji pairs, about a byte a
   character: PPC/AROS keep 4096 for Telegram's 4096 characters (the UTF-8 the
   MTProto parse hands over, TG_MTPROTO_MESSAGE_TEXT_MAX, is 8 KB); m68k is
   capped lower for its 2 MB box. 64 of these live in tg_gui_state, which
   the gui-live path keeps STATIC (off the stack). */
#ifndef TG_GUI_MSG_TEXT_MAX /* overridable: host ASan runs can force the m68k
                               profile (see TG_MTPROTO_MESSAGE_TEXT_LIST_MAX) */
#if defined(__m68k__)
#define TG_GUI_MSG_TEXT_MAX 2048
#else
#define TG_GUI_MSG_TEXT_MAX 4096
#endif
#endif
/* The composer holds four messages: a longer text, a long paste above all,
   leaves as several messages, each cut where a line or a word ends
   (tg_gui_message_part; issue #14). */
#define TG_GUI_INPUT_MAX (TG_GUI_MSG_TEXT_MAX * 4)
#define TG_GUI_HISTORY_MAX 16
#define TG_GUI_TIME_MAX 8
#define TG_GUI_DAY_SECONDS 86400UL /* tg_gui_message.day counts these */
#define TG_GUI_INITIALS_MAX 4
#define TG_GUI_REPLY_MAX 96
#define TG_GUI_QUOTE_MAX 512 /* a quoted part, Latin-1 (UTF-8 up to 1024) */
#define TG_GUI_SEARCH_MAX 64

/* Width of the custom-drawn vertical scrollbars; shared with the event loop so
   a click maps to the same strip the painter drew. */
#define TG_GUI_SCROLLBAR_W 14

/* Sidebar row index sentinel for the pinned "Saved Messages" (self chat) row.
   Canonical home (tg_gui_session.h re-exports it via this header): the UI layer
   needs it too, e.g. to offer Edit/Delete on every message of the self chat,
   where the server clears the out flag (Telegram semantics: nothing in Saved
   Messages is "outgoing", yet everything there is yours to edit/delete). */
#define TG_GUI_SAVED_PEER_INDEX 0xfffffffeUL

/* Sidebar row index of "More archived chats...", the last row of the Archive
   view when the Archive is larger than the view: not a chat, a click lists
   the rest (tg_gui_session_archive_more). */
#define TG_GUI_ARCHIVE_MORE_INDEX 0xfffffffdUL

/* 1.0 step 5: the row of a community the list gathers in one
   (TG_GUI_COMMUNITY_ROW + its slot), and in a community's own list a chat
   of it that the chat list does not hold, mostly one this account is not
   in (TG_GUI_COMMUNITY_PEER_ROW + its place among the community's chats).
   Neither is a peer of the cache: a click opens the community, or asks to
   join or read that chat. */
#define TG_GUI_COMMUNITY_ROW 0xfffff000UL
#define TG_GUI_COMMUNITY_PEER_ROW 0xffffe000UL
#define TG_GUI_IS_COMMUNITY_ROW(i) \
    ((i) >= TG_GUI_COMMUNITY_ROW && (i) < TG_GUI_COMMUNITY_ROW + 0x100UL)
#define TG_GUI_IS_COMMUNITY_PEER_ROW(i) \
    ((i) >= TG_GUI_COMMUNITY_PEER_ROW && \
     (i) < TG_GUI_COMMUNITY_PEER_ROW + 0x100UL)
/* 1.0 step 8: in the Archive view, an archived chat past the ones the
   chat list holds (TG_GUI_ARCHIVE_EXTRA_ROW + its place among them), read
   with "More archived chats...": a click adds it to the list and opens it
   (tg_gui_session_archive_extra_open). */
#define TG_GUI_ARCHIVE_EXTRA_ROW 0xffffd000UL
#define TG_GUI_IS_ARCHIVE_EXTRA_ROW(i) \
    ((i) >= TG_GUI_ARCHIVE_EXTRA_ROW && \
     (i) < TG_GUI_ARCHIVE_EXTRA_ROW + 0x100UL)
/* any row that stands for no chat of the cache */
#define TG_GUI_IS_NOT_A_CHAT_ROW(i) \
    ((i) == TG_GUI_ARCHIVE_MORE_INDEX || TG_GUI_IS_COMMUNITY_ROW(i) || \
     TG_GUI_IS_COMMUNITY_PEER_ROW(i) || TG_GUI_IS_ARCHIVE_EXTRA_ROW(i))

/* New-message notifications: what tells the user about a message in a chat
   other than the open one. Each mode includes the ones before it. */
#define TG_GUI_NOTIFY_OFF TG_NOTIFY_OFF
#define TG_GUI_NOTIFY_TITLE TG_NOTIFY_TITLE
#define TG_GUI_NOTIFY_POPUP TG_NOTIFY_POPUP
#define TG_GUI_NOTIFY_POPUP_TEXT TG_NOTIFY_POPUP_TEXT
#define TG_GUI_NOTIFY_PEERS 32
#define TG_GUI_RING_PEERS TG_GUI_MAX_CHATS
#define TG_GUI_NOTIFY_TEXT_MAX 96
#define TG_GUI_NOTIFY_OVERRIDE_FILE TG_NOTIFY_OVERRIDE_FILE
#define TG_GUI_EMOTICON_FILE "data/telegram-emoticons.txt"
#define TG_GUI_NOTIFY_DEFAULT TG_NOTIFY_DEFAULT
#define TG_GUI_NOTIFY_MUTE TG_NOTIFY_MUTE
#define TG_GUI_NOTIFY_RING TG_NOTIFY_RING

typedef tg_notify_override tg_gui_notify_override;
typedef tg_notify_ring_peer tg_gui_ring_peer;

typedef struct tg_gui_notify_peer {
    unsigned long peer_hi;
    unsigned long peer_lo;
    int count;
} tg_gui_notify_peer;

/* What this account is in a channel or a supergroup (tg_gui_state's
   channel, tg_gui_session_open_channel). */
#define TG_GUI_CHANNEL_KNOWN 1
#define TG_GUI_CHANNEL_LEFT 2      /* not a member: it may join */
#define TG_GUI_CHANNEL_BROADCAST 4 /* only its staff writes there */
#define TG_GUI_CHANNEL_STAFF 8     /* its owner or an admin */
#define TG_GUI_CHANNEL_COMMENTS 16 /* alone: the comments of a post */

typedef struct tg_gui_chat {
    char name[TG_GUI_NAME_MAX];
    char preview[TG_GUI_TEXT_MAX];
    char time[TG_GUI_TIME_MAX];
    char initials[TG_GUI_INITIALS_MAX];
    int avatar_color;
    int unread;
    unsigned long index;      /* 1-based peer-cache number, to open this chat */
    unsigned long peer_id_hi; /* matches a notification to this row */
    unsigned long peer_id_lo;
    int is_group;             /* basic groups and channels start quiet */
    int flash;                /* a notification landed since last opened: blink the badge */
    int pinned;               /* pinned on Telegram: first in the list, pin mark */
    int contact_row;          /* a row of the address book (Contacts...) */
    int member_can;           /* 0.9, a members list's row: what this
                                 account may do to them (TG_GUI_MEMBER_*) */
    int unread_mark;          /* marked as unread: an empty badge when unread is 0 */
    int draft;                /* preview is this chat's draft: "Draft:" before it */
    int muted;                /* muted on Telegram: a dim badge, or the mute mark */
    unsigned long avatar_hi;  /* a search result's peer, for its picture */
    unsigned long avatar_lo;  /* only: no notification is matched to it */
    /* 1.0 step 5, a community's row: its newest chat (the row shows its
       last message), as the session's list row gives it. Of a message
       found by a search, lead_hi and lead_lo are its picture's id */
    int lead_is_user;
    unsigned long lead_hi;
    unsigned long lead_lo;
    int is_bot;
    int kind; /* TG_MTPROTO_PEER_KIND_*, 0 unknown */
#if defined(TG_GUI_DEVICES_APART)
    unsigned long day; /* of a message found, as tg_gui_message.day */
#endif
} tg_gui_chat;

/* A poll being written in the Create poll dialog: the question and up to
   ten answers as typed (the keyboard's charset), and whether several
   answers may be chosen. Telegram takes a question of 255 characters and
   answers of 100. */
#define TG_GUI_POLL_NEW_ANSWERS 10
#define TG_GUI_POLL_NEW_QUESTION 256
#define TG_GUI_POLL_NEW_ANSWER 101
#define TG_GUI_POLL_NEW_WHY 201 /* a quiz's explanation: 200 characters */

typedef struct tg_gui_poll_draft {
    char question[TG_GUI_POLL_NEW_QUESTION];
    char answers[TG_GUI_POLL_NEW_ANSWERS][TG_GUI_POLL_NEW_ANSWER];
    int multiple;
    int public_votes; /* who voted what can be seen */
    int quiz;         /* one answer is the right one: `correct` */
    int correct;      /* which answer line, 0 = the first */
    char why[TG_GUI_POLL_NEW_WHY]; /* a quiz may explain its answer */
} tg_gui_poll_draft;

/* Tidies a poll before it is sent: blanks at the ends of each text go, the
   answers left empty are dropped and the others move up in their order,
   the right answer of a quiz with them. A quiz allows one answer, and
   only a quiz keeps an explanation. Returns how many answers are left; -1
   when there is no question, -2 with fewer than two answers, -3 when a
   quiz's right answer is not one of them. The draft is tidied in every
   case. */
int tg_gui_poll_draft_tidy(tg_gui_poll_draft *draft);

/* --- Formatting typed in the composer (0.2) -----------------------------
   **bold**, __italic__, `code`, ```block```, ~~strike~~ and ||spoiler||,
   in the manner of the other clients. A marker counts only where it can
   hardly be anything else. It opens at the start of the text or after a
   blank, an opening bracket or quote, or another marker, and right before
   a character that is not a blank. It closes right after such a
   character, and before the end, a blank, closing punctuation or another
   marker; a dot counts only when no word goes on after it ("__init__.py"
   is a file name). A style of one line ends on that line; a block may
   span several, and loses the line break after its opening and the one
   before its closing. Nothing inside code or a block is a marker. */
#define TG_GUI_MD_BOLD 1
#define TG_GUI_MD_ITALIC 2
#define TG_GUI_MD_CODE 3
#define TG_GUI_MD_PRE 4
#define TG_GUI_MD_STRIKE 5
#define TG_GUI_MD_SPOILER 6
#define TG_GUI_MD_LINK 7 /* [words](http://address): the words are a link */
#define TG_GUI_MD_UNDERLINE 8 /* ++words++ */
#if defined(TG_GUI_DEVICES_APART)
#define TG_GUI_MD_QUOTE 9 /* lines that begin with "> " */
#endif
#define TG_GUI_MD_SPANS_MAX 16
#define TG_GUI_MD_LANG_MAX 20
#define TG_GUI_MD_URL_MAX 255
typedef struct tg_gui_md_span {
    int kind;           /* TG_GUI_MD_* */
    unsigned long from; /* bytes into the text written out */
    unsigned long to;   /* one past its last byte */
    const char *arg;    /* a link's address, a block's language: bytes of */
    unsigned long arg_len; /* the text read, not ended by a NUL; 0 = none */
} tg_gui_md_span;

/* Reads the markers of `in` and writes the text without the ones it
   understood to `out` (`size` bytes, not overlapping `in`), with where
   each styled stretch is, in the order they open. Blanks at the start
   are left out, as Telegram drops them. Returns how many stretches;
   0 = none (or the text does not fit), and then `out` is not to be used:
   the text goes as typed. The rules read ASCII only, so they give the
   same answer on Latin-1 and on UTF-8. */
int tg_gui_markdown_parse(const char *in, char *out, unsigned long size,
                          tg_gui_md_span *spans, int max);

/* The same text as the transcript shows it: the stretches between the
   internal style marks (a spoiler shows as plain text). `in` is text as
   the composer holds it, where an emoji is a pair of bytes: a pair is
   one character here, whatever its second byte looks like, as the emoji
   is one in the text that is sent. 1 = `out` holds it; 0 = nothing to
   format, or it does not fit: show the text as typed. */
int tg_gui_markdown_display(const char *in, char *out, unsigned long size);

/* "Markdown formatting" of the settings, one on/off line like the emoji
   files. */
#define TG_GUI_MARKDOWN_FILE "data/telegram-markdown.txt"
#define TG_GUI_PREVIEWS_FILE "data/telegram-previews.txt"
#define TG_GUI_TYPING_FILE "data/telegram-typing.txt"
#define TG_GUI_CYR_FONT_FILE "data/telegram-cyrfont.txt"
#define TG_GUI_CYR_KEYS_FILE "data/telegram-cyrkeys.txt"
#define TG_GUI_PUBSCREEN_FILE "data/telegram-pubscreen.txt"
/* "Sticker pictures" of the settings, the same kind of line. On by
   default except on a classic Amiga below the 68040, where a datatype
   takes seconds for each sticker: the processor decides, not the screen
   (tg_gui_graphics_preferences_resolve). A choice equal to the machine's
   own is saved as "auto", like the photos'. */
#define TG_GUI_STICKERS_FILE "data/telegram-stickers.txt"
/* "Media player..." of the settings: the program Play hands a video, a
   voice message or an audio file to,
   one line with its path; no file or an empty line = the Workbench. */
#define TG_GUI_PLAYER_FILE "data/telegram-player.txt"
/* "Script for new messages..." of the settings: the ARexx script that news
   runs (TG_GUI_REXX_NEWS reads it), one line with its path, as the
   player's file; no file or an empty line = none. */
#define TG_GUI_AREXX_NEWS_FILE "data/telegram-arexx-news.txt"
/* The scripts for what happens to the program itself, chosen and kept the
   same way, each in a file of its own: when it has started, when it quits,
   when the connection is back after it was lost, and when it is lost. The
   word is the script's one argument: START, QUIT, ONLINE or OFFLINE. */
#define TG_GUI_AREXX_START 0
#define TG_GUI_AREXX_QUIT 1
#define TG_GUI_AREXX_ONLINE 2
#define TG_GUI_AREXX_OFFLINE 3
#define TG_GUI_AREXX_EVENTS 4
const char *tg_gui_arexx_event_file(int event);
const char *tg_gui_arexx_event_word(int event);
/* What has just happened, TG_GUI_AREXX_START, _ONLINE or _OFFLINE, or -1.
   Asked on every turn of the window, with whether the chats are on show, whether
   the session is open and how many looks in a row lost the link; *watch, 0
   at the start of the program, is its memory. One look lost is no lost
   connection: Telegram closes a quiet one now and then. */
int tg_gui_arexx_event_due(int *watch, int in_chats, int session_open,
                           unsigned long link_failures);

/* A chat's name for a requester's button ("For me and Anna"): '|' and '%'
   would break the requester apart and are replaced, a name longer than
   the buffer ends in two dots, an empty one reads "them". */
void tg_gui_requester_name(char *out, unsigned long size, const char *name);

/* A muted chat in the list, as the official clients show it: its unread
   badge is dim instead of the badge colour, and with nothing unread a small
   crossed loudspeaker sits where the badge would be (left of the pin mark
   when the chat is pinned too). The pens of a row's badge and of its
   number (on the dim fill the number takes the window's own colour, the
   one the dim pen is made to be read against), and the mark's width for
   this line height. */
int tg_gui_chat_badge_pen(const tg_gui_chat *chat);
int tg_gui_chat_badge_text_pen(const tg_gui_chat *chat);
/* Makes a sidebar row one result of the online search (k = 0 the first):
   its name and letter, and none of the marks of the chat that was there. */
void tg_gui_chat_set_search_result(tg_gui_chat *row, const char *name, int k);
int tg_gui_mute_mark_width(int lh);

/* Window mode: the normal chat UI, or one of the first-login screens shown when
   there is no saved session yet. The login screens reuse the input buffer +
   caret; the renderer paints a centered panel instead of the chat layout. */
#define TG_GUI_MODE_CHAT        0
#define TG_GUI_MODE_LOGIN_PHONE 1 /* enter phone number */
#define TG_GUI_MODE_LOGIN_CODE  2 /* enter the login code */
#define TG_GUI_MODE_LOGIN_2FA   3 /* enter the 2FA password (masked) */
#define TG_GUI_MODE_LOGIN_QR    4 /* scan a QR code with the phone */
#define TG_GUI_MODE_LOGIN_NAME  5 /* a new account: its first name */
#define TG_GUI_MODE_LOGIN_SURNAME 6 /* a new account: its last name */

/* Outgoing read state for the receipt mark; 0/none on incoming messages. */
#define TG_GUI_READ_NONE 0
#define TG_GUI_READ_SENT 1 /* delivered, not yet read by the peer */
#define TG_GUI_READ_WAITING 3 /* on its way: Telegram has not taken it yet */
#define TG_GUI_READ_SEEN 2 /* the peer has read it (id <= read_outbox_max) */

/* What stands in a message's time row: the count of views of a channel's
   post, "edited", the time. */
#define TG_GUI_MSG_TIME_MAX 60
typedef struct tg_gui_message {
    char sender[TG_GUI_NAME_MAX];
    char text[TG_GUI_MSG_TEXT_MAX];
    char time[TG_GUI_MSG_TIME_MAX];
    char clock[6];                     /* "HH:MM" alone, to write `time` again */
    unsigned char edited;              /* changed after it was sent */
    unsigned char has_views;           /* a channel's post: `views` saw it */
    unsigned char fwd_len;             /* letters of `text` that are the line
                                          "Forwarded from ...", 0 = none */
    unsigned char buttons;             /* a bot's buttons, listed under the
                                          text: its menu offers them */
    unsigned char has_comments;        /* a channel's post that takes
                                          comments: its menu opens them */
    unsigned char is_post;             /* a channel's post: it has a
                                          share button */
    unsigned long comments;            /* how many, said in the time row */
    unsigned long views;
    unsigned long day;   /* day of the shown time, + 1; 0 = no date */
    int sender_color;
    int is_own;
    int is_system; /* 2 = with a picture that went out from here */
    char reply_text[TG_GUI_REPLY_MAX]; /* quoted reference; "" when not a reply */
    unsigned long reply_to_id;         /* replied-to message id, 0 if not a reply */
    unsigned char reply_pending;       /* reply_text is the stand-in: target unseen
                                          (2 = asked for, and not to be had) */
    unsigned long id;                  /* server message id (0 = optimistic echo) */
    int read_state;                    /* TG_GUI_READ_* (own messages only) */
    unsigned long from_id_hi;          /* sender user id, to name a live typing peer */
    unsigned long from_id_lo;
    int from_user;                     /* the sender is a person: can be written to */
    int has_document;                  /* F9: a document is attached (Download) */
    int resend_kind;                   /* 0.8: 1 a sticker, 2 a GIF: its
                                          menu offers Send this sticker /
                                          Send this GIF */
    int playable;                      /* a video, an animation, a voice
                                          message or an audio file: its
                                          menu offers Play (2: a voice
                                          message, which a 68k with
                                          opusfile.library plays itself) */
    int has_photo;                     /* 0.0.9: inline photo metadata present */
    int photo_ready;                   /* cached JPEG is ready for the backend */
    int photo_hidden;                  /* sent covered: spoiler_open shows it */
    int photo_only;                    /* hide the synthetic label once drawn */
    int photo_is_link;                 /* a link preview's picture: a click
                                          opens the link, not the viewer */
    unsigned long photo_id_hi;
    unsigned long photo_id_lo;
    unsigned long photo_width;
    unsigned long photo_height;
    unsigned long pending_webpage_hi;
    unsigned long pending_webpage_lo;
    /* The poll the message carries (0, 0 = none): its text is the poll
       written out, and its menu offers the vote. */
    unsigned long poll_id_hi;
    unsigned long poll_id_lo;
    /* The album the message is part of (0, 0 = none): the photos or files
       sent together carry the same id, and are drawn as one block. */
    unsigned long album_hi;
    unsigned long album_lo;
    /* Chosen while several messages are being selected (pick_mode). */
    unsigned char picked;
    unsigned char spoiler_open; /* its hidden text was clicked open */
    /* It mentions this account and Telegram still counts the mention as
       unread (tg_chat_message_row.mention_unread); cleared once read. */
    unsigned char mention_unread;
    /* The renderer's own: the height it worked out for this message and a
       key of everything that height depends on (0 = none yet). */
    unsigned long layout_key;
    int layout_h;
    tg_reactions reactions;
    /* History could not read this message's reactions (the reader stops at
       a media): the reactions poll asks for them once. */
    unsigned char reactions_unknown;
#if defined(TG_GUI_DEVICES_APART)
    /* who wrote what it answers, for their colour: TG_GUI_BY_*, 0 = not
       known, and of a person or a channel the id */
    int reply_by;
    unsigned char reply_named; /* reply_text begins with their name and ": " */
    unsigned long reply_by_hi;
    unsigned long reply_by_lo;
    /* the story it holds, 0 = none, and whose: a peer's constructor, its id */
    unsigned long story_id;
    unsigned long story_peer;
    unsigned long story_hi;
    unsigned long story_lo;
    unsigned long effect_hi; /* the effect it came with, 0 = none */
    unsigned long effect_lo;
    int instant; /* its link has an Instant View */
    char via[34];                 /* the bot it came by, "" = none */
    char author[TG_GUI_NAME_MAX]; /* who signed a channel's post */
    unsigned char has_forwards;   /* sent on `forwards` times */
    unsigned long forwards;
    unsigned char unheard; /* a voice or a round video not played yet */
    unsigned char round;   /* a video message */
    unsigned char fact;    /* it has a fact check */
    unsigned char summary; /* Telegram can say it in few words */
    unsigned char above;   /* the words over the picture, or the preview of
                              a link over the words */
    unsigned char page_film; /* its link's preview is 1 = a video, 2 = a
                                GIF, that can be played */
    unsigned long page_secs; /* and lasts so long */
    unsigned long ttl;     /* seconds it lasts once seen, 0 = it stays,
                              0x7fffffff = seen once */
#endif
} tg_gui_message;
#if defined(TG_GUI_DEVICES_APART)
/* What could be seen once, or for some seconds, is not there any more: only
   a line that says so. kind: 1 = a photo, 2 = a video, 3 = a voice message,
   4 = a video message, 0 = as the message still says. */
void tg_gui_message_gone(tg_gui_message *m, int kind);
#endif
#if defined(TG_GUI_DEVICES_APART)
#define TG_GUI_BY_PERSON 1
#define TG_GUI_BY_CHANNEL 2
#define TG_GUI_BY_ME 3
#define TG_GUI_BY_CHAT 4 /* the chat itself: the other one, or the channel */
int tg_gui_message_by(const tg_gui_message *m);
#endif

typedef struct tg_gui_state {
    tg_gui_chat chats[TG_GUI_MAX_CHATS];
    int chat_count;
    int selected_chat;
    char title[TG_GUI_NAME_MAX];
    char subtitle[TG_GUI_NAME_MAX];
    /* The open chat is a bot's and holds no message yet: the composer
       says that ENTER starts the bot, and ENTER on an empty line (or a
       click on Send) sends it /start. The session sets it. */
    int bot_start;
    /* Kept by the front end: it opens no chat by itself when it starts, and
       the title is empty until one is chosen. */
    int start_empty;
    /* Kept by the front end: the chat with the newest message comes first
       under the pinned ones, and a row moves up when one arrives. */
    int newest_first;
    /* 0.9 step 12: the open chat is a bot's: a "/" button beside the
       paperclip lists its commands. The session sets it. */
    int bot_menu;
    /* The chat open in the transcript, as its sidebar row was when it was
       opened (tg_gui_note_open_chat). While the sidebar shows other rows (the
       local filter, online results, a forward picker) chats[selected_chat] is
       the highlighted one, so the header draws its avatar from here. */
    tg_gui_chat open_chat;
    int open_chat_valid;
    tg_gui_message messages[TG_GUI_MAX_MESSAGES];
    int message_count;
    int chat_scroll;       /* first visible chat row in the sidebar (0 = top) */
    int chat_scroll_to_sel; /* one-shot: next paint scrolls the list to selected_chat */
    int msg_scroll_to_sel;  /* one-shot: next paint centres selected_msg */
    /* The message a jump centred, held in the middle while what is under
       it grows (pictures that arrive later) and until the reader scrolls:
       its id, and the scroll the painter left (a different one = the
       reader moved). 0 = nothing held. */
    unsigned long jump_msg_id;
    int jump_scroll;
    int transcript_scroll; /* PIXELS scrolled up from the newest-pinned bottom (0 = newest) */
    int input_h;           /* composer box height (px), cached by the painter for the hit-test */
    int nav_lh;            /* native font + leading, cached for sidebar mouse geometry */
    int inline_photos;     /* resolved GUI preference for this run */
    int inline_photos_explicit; /* user saved an on/off choice */
    int inline_photos_default_resolved; /* hardware default sampled this run */
    int emoji_enabled;    /* picker and graphical emoji; off keeps text emoticons */
    int emoticon_replace; /* a typed :) becomes its emoji (on by default) */
    int markdown; /* **bold** and its kin are formatting when sent (on) */
    int list_previews; /* the chat list shows each chat's newest message (on) */
    int typing_send;   /* the others see "is typing..." while the user writes */
    int stickers;    /* a sticker shows its picture, not its emoji */
    int sticker_can; /* this machine has a datatype that reads WEBP */
    int stickers_explicit; /* user saved an on/off choice */
    int stickers_default_resolved;
    int stickers_auto;     /* what this machine picks on its own: 0 not
                              sampled yet, 1 off, 2 on */
    int emoticon_undo_at; /* where the last one went in, for Backspace; -1 */
    char emoticon_undo[8]; /* the characters typed for it */
    int emoji_explicit;   /* user saved an on/off choice */
    int emoji_default_resolved;
    int avatars_enabled;  /* profile pictures in the chat list; off keeps
                             the coloured initials and fetches nothing */
    int avatars_explicit; /* user saved an on/off choice */
    int avatars_default_resolved;
    int graphics_auto;    /* what this machine picks for all three on its
                             own: 0 not sampled yet, 1 off, 2 on */
    int photo_dither;      /* TG_GUI_PHOTO_DITHER_*; default full */
    unsigned long photo_cache_limit_mb; /* 0 unlimited; default 50 MiB */
    int photo_full_size;   /* viewer and Save photo as... take the largest
                              copy; off by default */
    /* New-message notifications (0.0.97). The counts live apart from the
       sidebar rows, which a search or a list reload rewrites: one slot per
       chat with news this session, cleared when that chat is opened. */
    int notify_mode;       /* TG_GUI_NOTIFY_*, from data/telegram-notify.txt */
    int notify_beep;       /* sound on eligible news */
    unsigned long notify_quiet; /* seconds a chat that rang stays quiet */
    char notify_sound[TG_NOTIFY_SOUND_MAX];
    /* The program Play hands media to ("" = the Workbench decides), kept
       in TG_GUI_PLAYER_FILE. */
    char video_player[TG_NOTIFY_SOUND_MAX];
    /* The ARexx script news runs ("" = none), in TG_GUI_AREXX_NEWS_FILE. */
    char arexx_news[TG_NOTIFY_SOUND_MAX];
    /* ...and the ones of TG_GUI_AREXX_START and on. */
    char arexx_event[TG_GUI_AREXX_EVENTS][TG_NOTIFY_SOUND_MAX];
    int notify_explicit;   /* the user picked the mode (else "auto") */
    int notify_default_resolved; /* hardware default sampled this run */
    tg_gui_notify_peer notify_peers[TG_GUI_NOTIFY_PEERS];
    int notify_peer_count;
    int notify_overflow;   /* news from more chats than the table holds */
    const char *notify_override_path; /* the window's path; NULL uses defaults */
    tg_gui_ring_peer notify_rings[TG_GUI_RING_PEERS];
    unsigned long notify_seq; /* bumps for news eligible for a pop-up */
    unsigned long notify_last_peer_hi; /* the last unmuted notification */
    unsigned long notify_last_peer_lo;
    char notify_last_name[TG_GUI_NAME_MAX];
    char notify_last_text[TG_GUI_NOTIFY_TEXT_MAX]; /* Latin-1 */
    int notify_away;       /* the window is behind or parked: the open
                              chat's news count as well */
    int notify_open_pending; /* reopen on the chat with the news */
    unsigned long notify_open_hi;
    unsigned long notify_open_lo;
    /* Scrollbar geometry the painter caches each frame for the event loop's
       knob-drag / track-click (only the painter has the backend to size the
       transcript). *_max == 0 means no bar / nothing to drag. */
    int sb_list_x, sb_list_ty, sb_list_th, sb_list_ky, sb_list_kh, sb_list_max;
    int sb_tr_x, sb_tr_ty, sb_tr_th, sb_tr_ky, sb_tr_kh, sb_tr_max;
    int sb_drag;    /* 0 none, 1 chat list, 2 transcript -- a knob being dragged */
    int sb_grab_dy; /* cursor y within the knob when the drag began */
    /* Drag-and-drop reorder of the sidebar chat list. drag_src = the armed source
       row (chats[] index, >= 0); -1 = idle (doubles as the armed flag). drag_active
       flips on once the gesture passes the click/drag threshold (then the painter
       draws the insertion line + dims the source row). drag_press_y / drag_cur_y
       are window-inner-relative cursor Y (mouse_y - origin_y) at press and now. */
    int drag_src;
    int drag_active;
    int drag_press_y;
    int drag_cur_y;
    char input[TG_GUI_INPUT_MAX];
    char status[TG_GUI_STATUS_MAX];
    /* Login screen: what to do about the line in status, under the field
       ("Type it with the country code, e.g. +39 3331234567"); "" = none. */
    char status_hint[96];
    int theme;
    int composing;  /* the input field is focused */
    int input_caret; /* caret byte offset into input[] (0..strlen); chat composer */
    int cursor_on;  /* caret blink phase, toggled by the window's tick */
    unsigned long open_read_outbox_max; /* peer read our msgs up to this id */
    char typing[TG_GUI_NAME_MAX]; /* "...sta scrivendo" for the open chat; "" = none */
    int mode;          /* TG_GUI_MODE_* (chat vs a first-login screen) */
    int input_masked;  /* render `input` as '*' (the 2FA password field) */
    int login_recovery; /* the password screen takes the email's recovery
                           code instead of the password */
    char login_qr[256]; /* the link the login QR code carries, "" = none yet */
    char login_first_name[72]; /* a new account's first name, kept while
                                  the last name is typed */
    /* How much taller than wide the screen's pixels are, times ten: 20 on a
       hires screen without interlace (PAL 640x256), 10 or 0 = square. The
       QR code draws its modules that much lower, so it shows square. */
    int pixel_ratio10;
    /* Sent-message history for UP/DOWN recall in the composer (like the TUI). */
    char history[TG_GUI_HISTORY_MAX][TG_GUI_MSG_TEXT_MAX];
    int history_count;
    int history_pos;   /* -1 = not recalling; else index into history[] */
    char history_draft[TG_GUI_INPUT_MAX]; /* live text stashed on first UP */
    /* Chat search (the sidebar "Search chats..." box). search_active = the box is
       focused (typing); in_search = the sidebar currently shows online search
       results instead of the cached chat list (ESC restores it). */
    int search_active;
    int search_caret;
    char search_query[TG_GUI_SEARCH_MAX];
    int in_search;
    int in_filter;   /* sidebar shows the LOCAL search filter; the final row
                        (index 0) is "Search Telegram..." = go online */
    /* Find in chat: the search box searches the open chat's messages
       (ENTER runs messages.search). in_search then marks the sidebar as
       showing the hits, whose index is a message id, not a peer. */
    int msg_search_active;
    /* The same box searching every chat (messages.searchGlobal): a hit's
       index is then its number in the session's hit list, from 1. Read
       only while msg_search_active is set. */
    int msg_search_global;
    /* The sidebar lists Telegram's Archive instead of the main list (set by
       the session whenever it projects the list). The open chat may then be
       in neither: selected_chat is -1 and no row is highlighted. */
    int archive_view;
    /* The thin "Archived chats" band at the top of the main list, set by
       the session when it projects the list: shown while the Archive has
       chats, with how many of them have something unread and whether one
       of those is not muted (then the badge has the unread colour, else
       the muted grey). A click opens the Archive, as Amiga+A does. The
       band is no row: F1-F10, clicks and drags count rows below it. */
    int archive_band;
    int archive_away; /* the main menu alone leads to it: set by the UI */
    unsigned long archive_unread;
    int archive_unread_loud;
    char archive_names[TG_GUI_NAME_MAX]; /* its chats known here, by name */
    /* The thin folder band above it, set likewise: there when the account
       has chat folders (Telegram's own), with the name of the one on show
       ("" = All chats). A click opens the list of folders. */
    int folder_band;
    char folder_label[48];
    /* 1.0 step 5: the sidebar lists the chats of a community (its slot
       + 1, set by the session when it projects the list), with its name
       in the band over them, the way back to the chats */
    int community_view;
    char community_title[64]; /* in the display's characters */
    /* chats asking to join it, for its admins: the band's number */
    unsigned long community_requests;
    int focus_tint_unseen; /* the screen gave the row tint the background's
                              own pen (too few colours): the arrow focus gets
                              a frame, as the tint alone would not show */
    int nav_chat;    /* arrow-key focus row in the sidebar (-1 = none);
                        ENTER opens it. Distinct from selected_chat, which
                        is the chat actually OPEN in the transcript. */
    /* Forward-destination picker: the open MTProto peer and transcript stay on
       the source chat while the sidebar is temporarily reused for selection. */
    int forward_pick_active;
    unsigned long forward_message_id;
    unsigned long forward_source_index;
    int forward_many; /* the destination is for every selected message */
    /* The open chat has older history beyond what is loaded (server total > shown).
       When the loaded rows fit the window (no real scrollbar), the painter still
       draws a short scrollbar so the user has a handle to drag up / wheel up and
       pull the previous page -- needed for media-heavy chats the server returns a
       few messages at a time. Cleared once the chat start is reached. */
    int more_above;

    /* Scroll-to-bottom button (Telegram's floating down-arrow), Amiga-adapted.
       newest_dropped: set by the driver when a load-older prepend EVICTS the
       true-newest tail from the full ring -- transcript_scroll==0 is then NOT the
       real newest, so a jump must RELOAD. Cleared centrally in
       tg_gui_session_open_chat (every newest-reload path funnels through it).
       unread_below: live messages appended while NOT at the true bottom (the
       button's badge). jb_*: button rect the painter caches each frame for the
       event-loop hit-test (jb_w == 0 means no button this frame). */
    int newest_dropped;
    int unread_below;
    int jb_x, jb_y, jb_w, jb_h;
    /* The open chat's pinned message, shown on a bar under the header: its
       id (0 = none, no bar) and how it starts, on one line. Set by the
       session. pin_*: the bar's rect as the painter drew it, for the click
       that jumps to the message (pin_h == 0: no bar this frame). */
    unsigned long pinned_id;
    char pinned_text[TG_GUI_TEXT_MAX];
    /* With several pinned messages the bar shows one at a time: which one
       (from 1, the latest pin) of how many. A click shows it and moves the
       bar to the one pinned before it. */
    int pinned_index;
    int pinned_count;
    int pin_x, pin_y, pin_w, pin_h;
    /* Unread messages of the open chat that mention this account (0 = none,
       no button). The "@" button over the jump button shows the oldest one;
       mb_*: its rect as painted (mb_w == 0: not drawn this frame). */
    int unread_mentions;
    int mb_x, mb_y, mb_w, mb_h;
#if defined(TG_GUI_DEVICES_APART)
    int unread_reactions; /* its own with reactions not seen, likewise */
    int unread_votes;     /* and its own polls with votes not seen */
#endif

    /* Reply compose: which message the next send threads to (0 = no reply).
       Invariant: reply_to_id==0 <=> reply_sender[0]=='\0' && reply_snippet[0]=='\0'.
       msg_top[] caches each rendered row's y-top (newest-first hit-test), valid
       only when msg_cached == message_count for the frame just painted. */
    unsigned long reply_to_id;
    char reply_sender[TG_GUI_NAME_MAX];
    char reply_snippet[TG_GUI_REPLY_MAX];
    /* The part of it the reply quotes (a selection dragged in it when Reply
       was chosen), for the message reply_quote_id only. */
    unsigned long reply_quote_id;
    char reply_quote[TG_GUI_QUOTE_MAX];
    int msg_top[TG_GUI_MAX_MESSAGES];
    int msg_cached;
    unsigned long today;   /* the same day count for now, 0 = unknown */
    /* Clickable photo rectangle cached by the last paint. A rectangle is kept
       even when inline photos are disabled, where it covers the [Photo] label
       and opens the on-demand viewer without starting background work. */
    int photo_x[TG_GUI_MAX_MESSAGES];
    int photo_y[TG_GUI_MAX_MESSAGES];
    int photo_w[TG_GUI_MAX_MESSAGES];
    int photo_h[TG_GUI_MAX_MESSAGES];
    /* Where each bubble starts, x of the last paint (0 = not painted, or a
       service line): a click left of it, in its gutter, selects it. */
    int msg_left[TG_GUI_MAX_MESSAGES];
    /* 0.9 step 12: a channel post's share button beside its bubble, top
       left of it as last painted (share_w 0 = none for that row). */
    int share_x[TG_GUI_MAX_MESSAGES];
    int share_y[TG_GUI_MAX_MESSAGES];
    unsigned char share_w[TG_GUI_MAX_MESSAGES];
    /* transcript area of the last paint (for the char-level hit test) */
    int tr_area_x;
    int tr_area_w;
    /* mouse text selection inside ONE transcript message (issue #5 part two):
       press latched on SELECTDOWN, becomes a selection when the pointer drags
       past a small threshold. A click-without-drag selects/highlights the
       bubble; a double-click on it opens the reply (both on SELECTUP).
       sel_a/sel_b are unordered char indexes. */
    int sel_active;
    int sel_msg;
    long sel_a;
    long sel_b;
    unsigned long sel_gen_snap;  /* msg_gen when made: any shift invalidates */
    int sel_press_armed;
    int sel_press_msg;
    long sel_press_char;
    unsigned long sel_press_id;  /* the message ID latched at press: the
                                    deferred reply verifies it at release */
    unsigned long sel_press_gen;
    int sel_press_x;
    int sel_press_y;
    /* Composer text selection: live range = [in_sel_anchor .. input_caret]
       while active; extended by Shift+cursor or a mouse drag in the input
       box. Cleared by plain moves, edits consume it (delete/replace). */
    int in_sel_active;
    int in_sel_anchor;
    int in_drag_armed;   /* mouse press latched inside the input box */
    int in_drag_anchor;

    /* Transcript GENERATION: bumped on EVERY mutation of messages[] (append,
       own echo, load-older prepend, reload, chat switch). A count snapshot is
       NOT enough: a full ring shifts every index at constant count. */
    unsigned long msg_gen;

    /* Right-click context menu: a small popup at the pointer over a message
       bubble. ctx_visible gates the paint + hit-test; ctx_msg is the target
       message index captured when the menu opened; ctx_x/ctx_y is the pointer
       (window-inner coords) the box anchors to (clamped into the window).
       ctx_hover is the 0-based item index under the pointer (-1 = none), so the
       popup highlights the entry the click will pick. ctx_w is the box width
       MEASURED from the item labels when the menu opened (issue #11: the old
       fixed width truncated "Download drawer..." on wider fonts); 0 falls back
       to the TG_GUI_CTX_W minimum, so the paint and the backend-free hit-test
       agree without re-measuring. */
    int ctx_visible;
    int ctx_msg;
    /* The id of the message ctx_msg named when the menu opened: new
       messages shift the transcript under an open menu, so the index is
       found again by this id before the menu acts (tg_gui_context_follow). */
    unsigned long ctx_msg_id;
    int ctx_chat;  /* sidebar target + 1, 0 for a transcript menu */
    /* A forum topic's row: its menu is about that topic (its id), and
       says Reopen when the topic is closed. 0 for any other menu. */
    unsigned long ctx_topic;
    int ctx_topic_closed;
    int ctx_notify_choice;
    /* ARexx: the port is open, and SEND is allowed through it. */
    int arexx_port;
    int arexx_send;
    /* The update notice: this build has a channel to look at, and the user
       lets it look. The window sets both from the session. */
    int update_can;
    int update_check;
    int update_auto;       /* it installs by itself (still only signed) */
    int charset_choice;    /* data/telegram-charset.txt: -1 automatic */
    /* 0.9 step 11: the skin (a built-in's key or a file of Skins/) and
       the window's font ("" = the screen's), shown by the settings */
    char skin[40];
    char font_name[40];
    int font_size;
    /* 1.0: the second font, for Cyrillic beside Latin ("" none), and
       whether the keyboard's letters 0xC0-0xFF type Cyrillic (Amiga-1251)
       instead of Latin accents. */
    char cyr_font_name[40];
    int cyr_keys;
    /* 1.0: the public screen the window visits ("" the default one) */
    char pub_screen[40];
    char backdrop[TG_NOTIFY_SOUND_MAX]; /* the picture's path, "" = none */
    int menu_keys; /* menu items whose Amiga key is not the one they came with */
    /* The settings panel, drawn over the chat while it is open: the line
       the keyboard is on, how far the lines are scrolled when they do not
       all fit, and two values only the window knows (it sets them when it
       opens the panel): whether it is on its own screen, and the download
       drawer. set_*: the panel's geometry as last painted, for the clicks. */
    int settings_open;
    int settings_sel;
    int settings_scroll;
    int settings_own_screen;
    char settings_download[TG_GUI_NAME_MAX];
    int set_x, set_y, set_w, set_row_h, set_rows, set_hint_y;
    int set_close_x, set_close_w; /* the Close button, in the title row */
    int ctx_muted; /* Telegram holds the menu's chat muted: it offers Unmute */
    /* The menu's chat is another person's, who can be blocked; and the
       session knows them blocked: the menu then offers Unblock. */
    int ctx_can_block;
    int ctx_blocked;
    /* The menu's chat is a group (1) or channel (2) whose name, description
       and picture this account may change: Edit group... / channel... */
    int ctx_can_edit;
    int ctx_can_log; /* 0.9: it has an admin log this account may read */
    /* 1.0 step 5: the menu's chat is in a community whose chats the list
       shows apart (its slot + 1): "Gather in <community>" */
    int ctx_community;
    char ctx_community_label[96];
    /* 1.0 step 5, a community's admins: the menu's chat in the community
       on show, 1 shown to every member, 2 to its own members only; Add to
       <community> (its slot + 1, the label in ctx_community_label) for a
       chat this account runs in none; a listed member of a group in a
       community it runs, 1 Ban from it, 2 Let back; and the chats asking
       to join, "Requests to join (n)..." */
    int ctx_community_link;
    int ctx_community_add;
    int ctx_community_ban;
    int ctx_community_create; /* Make a community from it... */
    char ctx_community_req_label[64];
    /* 0.9 step 7: members being added from the address book: to which
       group (its peer index) and the contacts' menu item that says so */
    int add_to_on;
    int add_to_kind; /* 0 members, 1 privacy: allow, 2 privacy: never */
    int add_to_key;  /* the privacy key, for kinds 1 and 2 */
    unsigned long add_to_index;
    char add_to_label[96];
    int ctx_msg_pinned; /* the menu's message is pinned: it offers Unpin */
    /* The menu's message carries a file that a download from here saved
       and that is still on disk: Open and Show in drawer, not Download. */
    int ctx_file_saved;
    /* 1.0: the voice message playing in the window (0 = none): its menu
       offers Stop in Play's place */
    unsigned long voice_playing_id;
    unsigned long ctx_hidden_count; /* the chat's hidden messages */
    int ctx_react; /* the React chooser replaces the message menu */
    /* Several messages are being selected, to delete or forward them
       together: a click on a message turns its mark, the composer gives
       way to a bar with how many are chosen and Forward, Delete, Cancel
       (their places, as the painter put them, are the pick_* fields).
       pick_anchor_id is the message last clicked, where a Shift+click
       starts its range. */
    int pick_mode;
    unsigned long pick_anchor_id;
    int pick_fw_x, pick_fw_w, pick_del_x, pick_del_w, pick_can_x, pick_can_w;
    /* The menu's message carries a poll. ctx_poll_open: it can be voted
       ("Vote..."); ctx_poll_voted: this account's vote can be taken back.
       ctx_poll: the poll's answers replace the message menu, one a line
       (poll_items, as the session wrote them); with poll_multiple each
       has a mark, poll_mask says which are chosen, and a last line sends
       the vote. */
    int ctx_poll_open;
    int ctx_poll_voted;
    /* The poll is held and not closed: who made it may stop it. */
    int ctx_poll_live;
    /* Its votes are public and this account may ask who voted. */
    int ctx_poll_names;
    /* The menu is the paperclip's: what can be attached to the open chat
       (tg_gui_attach_menu_open). */
    int ctx_attach;
    int ctx_open_y; /* where the paperclip's menu was opened (its bottom) */
    /* "Message <name>" of the message menu, "" when there is nobody to
       write to (tg_gui_context_sender_label). */
    char ctx_sender[64];
    int ctx_poll; /* 1 a poll's answers; 2 a bot's buttons, the same way */
    int poll_multiple;
    unsigned long poll_mask;
    int poll_item_count;
    char poll_items[TG_GUI_POLL_ITEMS_MAX][TG_GUI_POLL_ITEM_LEN];
    /* What the chooser offers: every reaction the open chat allows that
       the emoji sheet draws, in the chat's order (or Telegram's, when the
       chat allows all). The first grid shows the ten defaults when
       react_defaults is set, else the start of this list, and ends in an
       arrow to the whole of it (react_all) when there is more. With
       react_choice_count 0 the grid is the defaults alone. */
    unsigned long react_choices[TG_GUI_REACT_CHOICES_MAX];
    int react_choice_count;
    int react_defaults;
    int react_all;
    int ctx_x, ctx_y;
    int ctx_hover;
    int ctx_w;
    int selected_msg; /* transcript row highlighted by a click (-1 = none) */

    /* '@' mention autocomplete over the composer: while the caret sits in an
       "@prefix" token, mention_items holds up to TG_GUI_MENTION_MAX people
       of the open group, each as the popup shows it ("Name @username").
       mention_active gates paint + key routing (Up/Down pick, ENTER/TAB
       complete, ESC closes); mention_start is the byte offset of the '@'. */
    int mention_active;
    int mention_count;
    int mention_sel;
    int mention_top; /* the first person in view; the painter keeps the
                        highlighted one inside the lines it shows */
    /* Emoji picker (see tg_gui_emoji_open). Recents hold sheet indexes. */
    int emoji_active;
    int emoji_sel;        /* highlighted cell: recents first, then the sheet */
    /* The arrows have shown the highlight since the panel opened or since
       the last pick: ENTER inserts that glyph. Otherwise no cell is
       highlighted and ENTER sends, as in the official clients; a click
       inserts without it. */
    int emoji_keyed;
    int emoji_recent_count;
    unsigned short emoji_recent[12];
    /* The sticker panel (see tg_gui_sticker_open), where the emoji panel
       sits, the two never open together. sticker_tab 0 = favourite and
       recent stickers, k = the account's set k - 1, of sticker_tabs;
       sticker_count cells, the set sticker_total long (more when the page
       was cut); sticker_top the first row in view; sticker_note what the
       band says instead of the grid while it is being read or could not
       be (empty = the grid). Filled by the window from the session. */
    int sticker_active;
    int sticker_tab;
    int sticker_tabs;
    int sticker_count;
    unsigned long sticker_total;
    int sticker_sel;
    int sticker_keyed;
    int sticker_top;
    char sticker_title[TG_GUI_NAME_MAX];
    char sticker_note[TG_GUI_NAME_MAX];
    char sticker_label[TG_GUI_STICKER_CELLS_MAX][TG_GUI_STICKER_LABEL_MAX];
    /* where the panel shows pictures: each cell's document id (0 0 = no
       still, the emoji then), and sticker_pictures set when any cell has
       one, which makes the cells larger */
    int sticker_pictures;
    unsigned long sticker_id_hi[TG_GUI_STICKER_CELLS_MAX];
    unsigned long sticker_id_lo[TG_GUI_STICKER_CELLS_MAX];
    int mention_start;
    char mention_items[TG_GUI_MENTION_MAX][TG_GUI_MENTION_LEN];

    /* Composer is editing this own message in place (0 = composing a new one).
       Set when "Edit" is picked from the context menu; the next send routes to
       messages.editMessage instead of sendMessage. */
    unsigned long edit_to_id;
    /* Forum groups (0.5). topic_view: the sidebar lists the open forum's
       topics (a row's index is a topic, TG_GUI_TOPIC_BACK_INDEX goes back
       to the chats). topic_open: the topic the transcript shows, 0 = none
       (a forum opened shows no messages until a topic is chosen);
       topic_title its title, for the header. Set by the session. */
    int topic_view;
    unsigned long topic_open;
    char topic_title[TG_GUI_NAME_MAX];
    int channel;    /* what this account is in the open channel, as
                       tg_gui_session_open_channel says it: 0 = no channel.
                       Kept by the front ends that show it. */
    int forum_open; /* the open chat is a forum: with no topic open there
                       is nothing to write into */
    int topics_stale; /* a message came in a topic that is not the open
                         one: the list is to be read again soon */
} tg_gui_state;

/* Fills state with the demo conversation the GUI design was signed off on; used
   by --gui-test (real window, later) and by the self-test. */
void tg_gui_demo_state(tg_gui_state *state);

/* The shared renderer: paints the whole window for the backend's current
   geometry by issuing backend calls. Amiga backends draw to a RastPort; the
   host backend records the calls for the self-test. */
void tg_gui_paint(const tg_gui_state *state, tg_gui_backend *backend);
/* The status bar alone, for a line that changes while nothing else does (a
   transfer's percentage): a full repaint for it redraws every photo too, which
   a slow RTG display shows as a flash several times a second. Returns 0 and
   draws nothing when the bar is not the whole story (another screen, a
   context menu open): the caller then paints everything. out_rect, when
   given, receives the strip that was drawn. */
int tg_gui_paint_status_bar(const tg_gui_state *state,
                            tg_gui_backend *backend, tg_gui_rect *out_rect);

/* Disables the renderer's one-shot first-paint log trail (--gui-live-debug).
   The window backend MUST call this before running the painter under
   LockLayerRom (the direct, non-buffered path): the trail writes to disk, and
   DOS I/O under a layer lock can deadlock Intuition. */
void tg_gui_paint_trail_off(void);

/* Inserts glyph `index` at the composer caret (two bytes). 0 if full. */
int tg_gui_composer_insert_emoji(tg_gui_state *state, unsigned long index);

/* The emoji picker: a panel above the composer, the recently used row first,
   then the whole sheet in a grid walked with the arrow keys or clicked.
   ENTER (or a click) inserts the highlighted glyph at the caret and moves it
   to the front of the recent row; ESC leaves. Recents persist in
   data/telegram-emoji-recent.txt like the other preferences. */
void tg_gui_emoji_open(tg_gui_state *state);
void tg_gui_emoji_close(tg_gui_state *state);
void tg_gui_emoji_move(tg_gui_state *state, int dx, int dy);
/* Inserts the highlighted glyph; returns 1 when something went in. */
int tg_gui_emoji_pick(tg_gui_state *state);
/* Glyph `index` at the caret, and first among the recent ones: for a panel
   of another shape. 1 = it went in. */
int tg_gui_emoji_take(tg_gui_state *state, unsigned long index);
/* Cell under (x, y) in the panel's own coordinates, or -1. */
int tg_gui_emoji_cell_at(const tg_gui_state *state, int width, int lh,
                         int x, int y);
/* The sticker panel: open and close it (opening closes the emoji panel),
   move the highlight (the first arrow only shows it, as in the emoji
   panel; the rows in view follow it), scroll by rows (the wheel), and the
   cell, or a band arrow (TG_GUI_HIT_STICKER_PREV / _NEXT), under (x, y) as
   last painted: TG_GUI_HIT_STICKER_BASE + cell, or -1. set_label fills
   cell k from the sticker's emoji in UTF-8. */
void tg_gui_sticker_open(tg_gui_state *state);
void tg_gui_sticker_close(tg_gui_state *state);
void tg_gui_sticker_move(tg_gui_state *state, int dx, int dy);
void tg_gui_sticker_scroll(tg_gui_state *state, int rows);
int tg_gui_sticker_hit(const tg_gui_state *state, int x, int y);
void tg_gui_sticker_set_label(tg_gui_state *state, int k,
                              const char *alt_utf8);
extern int tg_gui_sticker_geom_y; /* panel top as last painted */
extern int tg_gui_sticker_geom_cols; /* its columns */
void tg_gui_emoji_recent_load(tg_gui_state *state);
void tg_gui_emoji_recent_save(const tg_gui_state *state);
extern int tg_gui_emoji_geom_y; /* panel top as last painted (tests, hit checks) */
/* Sheet index of a codepoint, or -1 when the sheet has no glyph for it. */
int tg_gui_emoji_index_of(unsigned long codepoint);
/* Fills the React chooser from the chat's allowed reactions: OK (the list,
   or the defaults and then every standard reaction when all are allowed),
   NONE (the chat allows none) or UNDRAWN (it allows only emoji the sheet
   cannot draw). The chooser opens on its first grid. */
#define TG_GUI_REACT_CHOICES_OK 0
#define TG_GUI_REACT_CHOICES_NONE 1
#define TG_GUI_REACT_CHOICES_UNDRAWN 2
int tg_gui_react_set_choices(tg_gui_state *state,
                             const tg_reactions_allowed *allowed);
/* The codepoint of chooser entry i, 0 past the end and for the arrow that
   opens the whole list. */
unsigned long tg_gui_react_choice_at(const tg_gui_state *state, int i);
/* Repaints ONLY the active caret region (composer input row in chat mode, login
   input box otherwise). Lets the ~2 Hz caret blink avoid a full-window repaint,
   which was visible as a constant refresh on slow OS3 planar displays. */
void tg_gui_paint_caret(const tg_gui_state *state, tg_gui_backend *backend);

/* Geometry of the centred login input field for the given window dimensions
   and line height, shared by the login painter and the partial caret blit. */
tg_gui_rect tg_gui_login_input_rect(int width, int height, int lh);

/* Current composer footprint for this state/backend geometry. The native
   event loop compares it before/after a text edit so it can repaint only the
   input strip when wrapping did not change the transcript layout. */
int tg_gui_input_layout_height(const tg_gui_state *state,
                               tg_gui_backend *backend);

/* Maps a click at renderer-space (x, y) to an actionable region, so a mouse
   can drive the same things the keyboard does. Returns a chat-row index
   (0..chat_count-1) to open that chat, or one of the negative codes below. */
#define TG_GUI_HIT_NONE (-1)
#define TG_GUI_HIT_INPUT (-2) /* the message input field: start composing */
#define TG_GUI_HIT_SEND (-3)  /* the Send button */
#define TG_GUI_HIT_SEARCH (-4) /* the sidebar search box: focus it */
#define TG_GUI_HIT_JUMP_BOTTOM (-5) /* the floating scroll-to-bottom button */
#define TG_GUI_HIT_REPLY_CANCEL (-6) /* the "Replying to ..." composer header */
/* The smiley button in the composer row that toggles the emoji picker. */
#define TG_GUI_HIT_EMOJI_BUTTON (-7)
#define TG_GUI_HIT_ATTACH_BUTTON (-8) /* paperclip opens the attachment picker */
/* The bar that takes the composer's place while messages are selected. */
#define TG_GUI_HIT_PICK_FORWARD (-9)
#define TG_GUI_HIT_PICK_DELETE (-10)
#define TG_GUI_HIT_PICK_CANCEL (-11)
/* The "Archived chats" band between the search box and the chat list. */
#define TG_GUI_HIT_ARCHIVE (-12)
/* The folder band above it ("Folder: Work"): opens the list of folders. */
#define TG_GUI_HIT_FOLDER (-13)
/* 0.9 step 12: the "/" beside the paperclip in a bot's chat */
#define TG_GUI_HIT_BOT_MENU (-14)
/* Emoji picker cells: TG_GUI_HIT_EMOJI_BASE + cell. Positive on purpose: the
   message and photo ranges are negative and their dispatch tests "<=". */
#define TG_GUI_HIT_EMOJI_BASE 1000
/* The sticker panel: its band's arrows (the previous and the next tab)
   and its cells, TG_GUI_HIT_STICKER_BASE + cell; above every emoji cell. */
#define TG_GUI_HIT_STICKER_PREV 4998
#define TG_GUI_HIT_STICKER_NEXT 4999
#define TG_GUI_HIT_STICKER_BASE 5000
/* Transcript message pick: message i -> (TG_GUI_HIT_MESSAGE_BASE - i). */
#define TG_GUI_HIT_MESSAGE_BASE (-100)
/* Photo pick: message i -> (TG_GUI_HIT_PHOTO_BASE - i). */
#define TG_GUI_HIT_PHOTO_BASE (-1000)
int tg_gui_hit_test(const tg_gui_state *state, int width, int height, int lh,
                    int x, int y);
/* 0.9 step 12: the message whose share button is at x,y, or -1. */
int tg_gui_share_hit(const tg_gui_state *state, int x, int y);

/* What the line over a day's first message says: "Today", "Yesterday" or
   the date. day is tg_gui_message.day; size 24 at least. */
void tg_gui_day_label(const tg_gui_state *state, unsigned long day,
                      char *out, unsigned long size);

/* Persistent photo preferences. The first line is "on"/"off" after an
   explicit user toggle, or "auto" while the hardware-sensitive default has
   never been overridden. Older builds treat "auto" as their historical ON.
   Newer key=value lines follow. Missing or malformed values use ON + FULL
   dithering and a 50 MiB photo-cache limit. A zero cache limit means
   unlimited. */
#define TG_GUI_PHOTO_CACHE_DEFAULT_MB 50UL
#define TG_GUI_PHOTO_CACHE_UNLIMITED_MB 0UL
void tg_gui_photo_preferences_load(const char *path, int *inline_photos,
                                   int *inline_photos_explicit,
                                   int *photo_dither,
                                   unsigned long *photo_cache_limit_mb);
int tg_gui_photo_preferences_save(const char *path, int inline_photos,
                                  int inline_photos_explicit,
                                  int photo_dither,
                                  unsigned long photo_cache_limit_mb);
/* The same with "full_size=on|off" (0.0.95). The plain save keeps the value
   the file already holds, so changing another photo setting never turns
   full-size photos off. */
void tg_gui_photo_preferences_load_full(const char *path, int *inline_photos,
                                        int *inline_photos_explicit,
                                        int *photo_dither,
                                        unsigned long *photo_cache_limit_mb,
                                        int *photo_full_size);
int tg_gui_photo_preferences_save_full(const char *path, int inline_photos,
                                       int inline_photos_explicit,
                                       int photo_dither,
                                       unsigned long photo_cache_limit_mb,
                                       int photo_full_size);
/* Shared photo/emoji/avatar policy: explicit user choice wins. Otherwise
   classic Amiga hardware needs a 68040-class CPU (or PPC) and an actual RTG
   screen. */
int tg_gui_graphics_resolve(int explicit_choice, int explicit_value,
                            int classic_amiga, int cpu_at_least_040, int has_rtg);
void tg_gui_graphics_preferences_resolve(tg_gui_state *state, int classic_amiga,
                                        int cpu_at_least_040, int has_rtg);
/* Separate from photos: missing/auto uses the hardware default. */
void tg_gui_emoji_preferences_load(const char *path, int *enabled,
                                   int *explicit_choice);
int tg_gui_emoji_preferences_save(const char *path, int enabled);
/* explicit_choice 0 writes "auto". */
/* The media player's path from `path` into out ("" when none); writing ""
   removes the file. Save returns 0 when done. */
void tg_gui_player_load(const char *path, char *out, unsigned long size);
int tg_gui_player_save(const char *path, const char *player);
/* The command line that hands `file` to `player`: both quoted, as one line
   for SystemTags. 0 when a name holds a quote or a line break (it could
   end the quoting), or the line does not fit. */
int tg_gui_player_command(char *out, unsigned long size, const char *player,
                          const char *file);
int tg_gui_emoji_preferences_save_choice(const char *path, int enabled,
                                         int explicit_choice);
/* The avatar choice, in its own file with the same on/off/auto line. */
void tg_gui_avatar_preferences_load(const char *path, int *enabled,
                                    int *explicit_choice);
int tg_gui_avatar_preferences_save_choice(const char *path, int enabled,
                                          int explicit_choice);
/* The new-message pop-up's font size, in points, for a screen font of
   `base` points on a screen `height` pixels tall: a quarter above the
   screen font, more on a tall screen (about 1.9% of its height, 20 points
   at 1080 lines), never past twice the screen font nor 40 points. */
unsigned int tg_gui_popup_font_size(unsigned int base, unsigned int height);

/* The beep: a short chime made here, no file: A5 then E6, each with a
   quick rise and a bell-like fade, 8-bit signed mono. `out` takes
   TG_GUI_CHIME_LENGTH bytes. */
/* Phase 1 GUI names remain aliases of the shared notification helpers. */
#define TG_GUI_CHIME_RATE TG_NOTIFY_CHIME_RATE
#define TG_GUI_CHIME_NOTE TG_NOTIFY_CHIME_NOTE
#define TG_GUI_CHIME_LENGTH TG_NOTIFY_CHIME_LENGTH
#define tg_gui_chime_render tg_notify_chime_render
#define tg_gui_notify_preferences_load tg_notify_preferences_load
#define tg_gui_notify_preferences_save tg_notify_preferences_save
#define tg_gui_notify_override_get tg_notify_override_get
#define tg_gui_notify_override_set tg_notify_override_set
#define tg_gui_notify_should_ring tg_notify_should_ring
void tg_gui_notify_ring_note(tg_gui_state *state, unsigned long constructor,
                              unsigned long peer_hi, unsigned long peer_lo,
                              int silent, int is_out, unsigned long now);
/* Consumes pending chats, returning 1 for each permitted chime. The history
   survives reading the news and closing/reopening the native window. */
int tg_gui_notify_ring_take(tg_gui_state *state, unsigned long server_now,
                             unsigned long local_now);
int tg_gui_notify_ring_take_sound(tg_gui_state *state, unsigned long server_now,
                                   unsigned long local_now, char *sound,
                                   unsigned long sound_size);
/* Counts one new message in the chat (hi, lo); the caller already skipped
   the chat open in front of the user. */
void tg_gui_notify_count(tg_gui_state *state, unsigned long peer_hi,
                         unsigned long peer_lo);
/* The chat (hi, lo) was opened: its news are seen. */
void tg_gui_notify_seen(tg_gui_state *state, unsigned long peer_hi,
                        unsigned long peer_lo);
/* The chat (hi, lo) was read on another device and `unread` of its
   messages are left: its news count no more than that, and none when
   nothing is left. The news of the other chats stay. 1 = it changed. */
int tg_gui_notify_cap(tg_gui_state *state, unsigned long peer_hi,
                      unsigned long peer_lo, int unread);
int tg_gui_notify_total(const tg_gui_state *state);
int tg_gui_notify_count_for(const tg_gui_state *state, unsigned long peer_hi,
                            unsigned long peer_lo);
/* "Amigram (3 new)" while there is news and the mode
   shows it, the plain title otherwise. */
void tg_gui_notify_title(const tg_gui_state *state, char *out,
                         unsigned long size);
/* The AppIcon label while parked: "Amigram (3)" or "Amigram". */
void tg_gui_notify_icon_label(const tg_gui_state *state, char *out,
                              unsigned long size);
/* The pop-up's two lines for the last news: the chat, then the count or,
   with the text mode, the start of the message. */
void tg_gui_notify_popup_text(const tg_gui_state *state, char *head,
                              unsigned long head_size, char *body,
                              unsigned long body_size);
/* The chat to open for the news: the last one with some, else any other.
   Returns 0 when nothing waits. */
int tg_gui_notify_pick(const tg_gui_state *state, unsigned long *peer_hi,
                       unsigned long *peer_lo);
/* Menu toggles: a choice equal to the sampled machine default is "auto". */
void tg_gui_set_inline_photos(tg_gui_state *state, int enabled);
void tg_gui_set_emoji_enabled(tg_gui_state *state, int enabled);
/* A typed emoticon (":)", "<3" ...) standing alone and ending at `end`
   becomes its emoji pair; the typed characters are kept for Backspace.
   Returns 1 when it replaced one. */
int tg_gui_composer_emoticon(tg_gui_state *state, unsigned long end);
/* Backspace straight after a replacement: the typed characters come back.
   Returns 1 when it undid one; it never undoes twice. */
int tg_gui_composer_emoticon_undo(tg_gui_state *state);
void tg_gui_set_avatars_enabled(tg_gui_state *state, int enabled);
/* The same for "Sticker pictures", whose default is the processor's alone. */
void tg_gui_set_stickers(tg_gui_state *state, int enabled);
/* What pressing the "Sticker pictures" line asks for. The line shows them
   on only where a datatype reads WEBP, so a line that shows off asks for
   them, whatever was wanted before: 1 = pictures, 0 = the emoji. */
int tg_gui_stickers_pressed(const tg_gui_state *state);
/* Zero means emoji disabled; otherwise a square of at least 16px. Line
   height and ascent reserve that cell while keeping the actual font intact. */
int tg_gui_emoji_inline_size(const tg_gui_state *state, int font_height);
int tg_gui_font_line_height(const tg_gui_state *state, int font_height);
int tg_gui_font_cell_ascent(const tg_gui_state *state, int font_height,
                            int font_baseline);
/* Compatibility wrappers for callers interested only in the first line. */
int tg_gui_inline_photos_load(const char *path);
int tg_gui_inline_photos_save(const char *path, int enabled);

/* Portable policy used by the native incremental disk-cache manager. DateStamp
   fields are kept separate so host self-tests exercise the same oldest-first
   ordering as AmigaDOS without depending on native headers. */
typedef struct tg_gui_photo_cache_item {
    unsigned long bytes;
    unsigned long days;
    unsigned long minutes;
    unsigned long ticks;
    int protected_entry;
    int remove;
} tg_gui_photo_cache_item;

/* Marks oldest unprotected entries until total bytes fit `limit_bytes` or
   max_remove entries have been selected. A zero limit means unlimited and a
   zero max_remove means no selection cap. Returns planned remaining bytes. */
unsigned long long tg_gui_photo_cache_prune_plan(
    tg_gui_photo_cache_item *items, int count,
    unsigned long long limit_bytes,
    unsigned long max_remove,
    unsigned long *remove_count);
/* Removes an explicit list and reports only successfully removed files/bytes.
   The native manager uses the same semantics incrementally between UI ticks. */
int tg_gui_photo_cache_clear_files(const char *const *paths, int count,
                                   unsigned long *removed_files,
                                   unsigned long *removed_bytes);

/* Right-click context-menu geometry/items. MINIMUM box width: the real width
   is measured from the item labels when the menu opens (state->ctx_w, see
   tg_gui_context_menu_measure) because label pixels depend on each platform's
   font -- the old fixed 108 truncated "Download drawer..." (issue #11). The
   hit-test stays backend-free by reading the stored width. */
#define TG_GUI_CTX_W 108

/* Measures the popup width for the CURRENT target message's items with the
   backend's font: widest label + margins, never below TG_GUI_CTX_W. Call when
   opening the menu (backend at hand) and store into state->ctx_w. */
int tg_gui_context_menu_measure(const tg_gui_state *state,
                                tg_gui_backend *backend);
/* Item ids returned by tg_gui_context_menu_hit. Which items the popup shows
   depends on the target message: Reply always; Edit + Delete only on an own
   message that has a server id (you can only edit/delete your own). Send file is
   chat-level (not tied to the clicked message) and mirrors the menubar item. */
#define TG_GUI_CTX_REPLY 0
#define TG_GUI_CTX_EDIT 1
#define TG_GUI_CTX_DELETE 2
#define TG_GUI_CTX_DOWNLOAD 3
#define TG_GUI_CTX_SENDFILE 4
#define TG_GUI_CTX_COPY 5
#define TG_GUI_CTX_FORWARD_SAVED 6
#define TG_GUI_CTX_FORWARD_TO 7
#define TG_GUI_CTX_SAVE_PHOTO 8
#define TG_GUI_CTX_SENDPHOTO 9
#define TG_GUI_CTX_CHAT_REMOVE 10
#define TG_GUI_CTX_CHAT_MUTE 11
#define TG_GUI_CTX_CHAT_RING 12
#define TG_GUI_CTX_REACT 13
#define TG_GUI_CTX_HIDE 14 /* someone else's message in a group */
#define TG_GUI_CTX_CHAT_SHOW_HIDDEN 15
#define TG_GUI_CTX_POLL_VOTERS 16 /* Who voted...: a poll with public votes */
#define TG_GUI_CTX_WHO_READ 20 /* Who read...: one's own message in a group */
#define TG_GUI_CTX_CHAT_BLOCK 21 /* Block... / Unblock: a person's row */
#define TG_GUI_CTX_KEYS 22 /* Buttons...: a bot's buttons take the menu */
#define TG_GUI_CTX_COMMENTS 23 /* Comments...: the comments of a post */
#define TG_GUI_CTX_TRANSLATE 24 /* Translate: someone else's text */
#define TG_GUI_CTX_SEND_LATER 25 /* the paperclip's menu: Send later... */
#define TG_GUI_CTX_SCHEDULED 26
#define TG_GUI_CTX_CHAT_CONTACT 27 /* Contact...: a person's row */
#define TG_GUI_CTX_CONTACT_OPEN 28 /* Open chat: a row of the address book */ /* ...and Scheduled...: the chat's messages
                                   waiting for their time take the menu */
#define TG_GUI_CTX_CHAT_SOUND 32
#define TG_GUI_CTX_CHAT_DEFAULT_SOUND 33
#define TG_GUI_CTX_REACT_MORE 34 /* the arrow that opens every reaction */
#define TG_GUI_CTX_CHAT_PIN 35 /* Pin / Unpin the chat on Telegram */
/* 0.8, under the paperclip: the account's stickers, its saved GIFs (and a
   GIF from a file), a place on the map; and Send this sticker / GIF on a
   received one (a copy, without "Forwarded from"). */
#define TG_GUI_CTX_STICKER 29
#define TG_GUI_CTX_GIF 30
#define TG_GUI_CTX_LOCATION 31
#define TG_GUI_CTX_RESEND 36
#define TG_GUI_CTX_CHAT_ARCHIVE 37 /* Archive, or Unarchive in the Archive */
#define TG_GUI_CTX_CHAT_READ 38 /* Mark as read / Mark as unread */
#define TG_GUI_CTX_CHAT_LEAVE 39 /* Leave a group or channel, delete a chat */
#define TG_GUI_CTX_LIST_ARCHIVE 40 /* in the Archive: back to the chats */
#define TG_GUI_CTX_MSG_PIN 42 /* Pin / Unpin the message in its chat */
#define TG_GUI_CTX_POLL 43 /* Vote...: the poll's answers take the menu */
#define TG_GUI_CTX_POLL_RETRACT 44 /* Take back vote */
#define TG_GUI_CTX_POLL_SEND 45 /* several answers chosen: send them */
#define TG_GUI_CTX_SELECT 46 /* Select: start choosing several messages */
#define TG_GUI_CTX_FILE_OPEN 47 /* Open the file a download saved */
#define TG_GUI_CTX_FILE_SHOW 60 /* Show that file's drawer */
#define TG_GUI_CTX_FILE_PLAY 17 /* Play a video: downloaded first if needed */
#define TG_GUI_CTX_TOPIC_RENAME 18 /* a forum topic's row: Rename topic... */
#define TG_GUI_CTX_TOPIC_CLOSE 19 /* ...and Close topic, or Reopen topic */
#define TG_GUI_CTX_POLL_STOP 61 /* Stop poll: one's own, for good */
#define TG_GUI_CTX_POLL_NEW 62 /* the paperclip's menu: Poll... */
#define TG_GUI_CTX_MSG_SENDER 63 /* Message <name>: a chat with the sender */
/* 0.9: Members... on a group's or channel's row, Groups in common... on a
   person's. Ids above the reactions' range (41 is free below it). */
#define TG_GUI_CTX_CHAT_MEMBERS 41
#define TG_GUI_CTX_CHAT_COMMON \
    (TG_GUI_CTX_REACTION_FIRST + TG_GUI_REACT_CHOICES_MAX)
/* 0.9, a member's row of a members list, by what this account may do:
   Remove..., Ban for a time..., Restrict..., Let back in / Lift
   restrictions, Make admin... / Admin rights..., Dismiss admin. */
#define TG_GUI_CTX_MEMBER_REMOVE (TG_GUI_CTX_CHAT_COMMON + 1)
#define TG_GUI_CTX_MEMBER_BAN (TG_GUI_CTX_CHAT_COMMON + 2)
#define TG_GUI_CTX_MEMBER_RESTRICT (TG_GUI_CTX_CHAT_COMMON + 3)
#define TG_GUI_CTX_MEMBER_UNBAN (TG_GUI_CTX_CHAT_COMMON + 4)
#define TG_GUI_CTX_MEMBER_PROMOTE (TG_GUI_CTX_CHAT_COMMON + 5)
#define TG_GUI_CTX_MEMBER_DISMISS (TG_GUI_CTX_CHAT_COMMON + 6)
/* 0.9: Edit group... / Edit channel... on its row, where this account may
   change its name, description and picture. */
#define TG_GUI_CTX_CHAT_EDIT (TG_GUI_CTX_CHAT_COMMON + 7)
/* 0.9 step 5: a join request's row of the requests list. */
#define TG_GUI_CTX_MEMBER_ACCEPT (TG_GUI_CTX_CHAT_COMMON + 8)
#define TG_GUI_CTX_MEMBER_DECLINE (TG_GUI_CTX_CHAT_COMMON + 9)
/* 0.9 step 6: Recent actions... on a supergroup's or channel's row */
#define TG_GUI_CTX_CHAT_ADMIN_LOG (TG_GUI_CTX_CHAT_COMMON + 10)
/* 0.9 step 7: Add members... on a group's row, and Add to <group> on a
   contact's row while members are being added */
#define TG_GUI_CTX_CHAT_ADD_MEMBERS (TG_GUI_CTX_CHAT_COMMON + 11)
#define TG_GUI_CTX_CONTACT_ADD (TG_GUI_CTX_CHAT_COMMON + 12)
/* 0.9 step 12, under the paperclip: a throw (dice, darts, ...) and a
   contact card */
#define TG_GUI_CTX_DICE (TG_GUI_CTX_CHAT_COMMON + 13)
/* 0.9 step 12, the calendar of Go to date: the days of a month (1..12)
   and the weekday of its first, 0 = Monday .. 6 = Sunday. */
int tg_gui_month_days(int year, int month);
int tg_gui_month_first_weekday(int year, int month);
#define TG_GUI_CTX_SEND_CONTACT (TG_GUI_CTX_CHAT_COMMON + 14)
/* 0.9: Who reacted...: a message with reactions, where Telegram names
   who left them */
#define TG_GUI_CTX_WHO_REACTED (TG_GUI_CTX_CHAT_COMMON + 15)
/* 1.0 step 5: a community's row, Show chats apart; a chat of a community
   shown apart, Gather in <community>; a community's chat this account is
   not in, Join; and the way back from a community's list */
#define TG_GUI_CTX_COMMUNITY_APART (TG_GUI_CTX_CHAT_COMMON + 16)
#define TG_GUI_CTX_COMMUNITY_GATHER (TG_GUI_CTX_CHAT_COMMON + 17)
#define TG_GUI_CTX_COMMUNITY_JOIN (TG_GUI_CTX_CHAT_COMMON + 18)
#define TG_GUI_CTX_COMMUNITY_BACK (TG_GUI_CTX_CHAT_COMMON + 19)
/* its admins: Hide from members / Show to members, Remove from the
   community, Add to <community>, Requests to join..., Ban from the
   community / Let back into the community */
#define TG_GUI_CTX_COMMUNITY_SHOWN (TG_GUI_CTX_CHAT_COMMON + 20)
#define TG_GUI_CTX_COMMUNITY_REMOVE (TG_GUI_CTX_CHAT_COMMON + 21)
#define TG_GUI_CTX_COMMUNITY_ADD (TG_GUI_CTX_CHAT_COMMON + 22)
#define TG_GUI_CTX_COMMUNITY_REQUESTS (TG_GUI_CTX_CHAT_COMMON + 23)
#define TG_GUI_CTX_COMMUNITY_BAN (TG_GUI_CTX_CHAT_COMMON + 24)
/* a group or channel this account runs, in no community: one made
   around it */
#define TG_GUI_CTX_COMMUNITY_CREATE (TG_GUI_CTX_CHAT_COMMON + 25)
/* The index of the sidebar row "More results...", under the hits of a
   search inside a chat: no message has this id. */
#define TG_GUI_MORE_HITS_INDEX 0xfffffffeUL
/* The first row of a forum's topic list, "All chats": back to the chat
   list. No topic has this id. */
#define TG_GUI_TOPIC_BACK_INDEX 0xfffffffdUL
/* Answer i of the poll is TG_GUI_CTX_POLL_FIRST + i, under the reactions. */
#define TG_GUI_CTX_POLL_FIRST 48
/* Chooser entry i is TG_GUI_CTX_REACTION_FIRST + i, above every other id. */
#define TG_GUI_CTX_REACTION_FIRST 64
/* "Download drawer..." remains menu-only (issue #11): a preference, not a
   message action. TG_MENU_DLDIR carries that separate command. */
#define TG_GUI_CTX_MENU_ITEMS 13 /* the longest message menu */
#define TG_GUI_CTX_ITEMS_MAX TG_GUI_REACT_CHOICES_MAX /* the whole chooser */

/* Attachment chooser: a file whose first bytes are a JPEG's or a PNG's gets
   the Photo/File dialog, whatever its name (an Amiga picture needs no
   extension). The whole file is still checked by the upload gate.
   tg_gui_file_photo_kind: 1 a JPEG, 2 a PNG, 0 neither. */
int tg_gui_file_photo_kind(const unsigned char *head, unsigned long count);
int tg_gui_attachment_is_photo(const char *path);

/* The settings panel. Every preference has one line in it: a switch, a
   choice that a click or SPACE moves on (LEFT moves it back), or an action
   that opens a requester. The ids name what a line sets; a line with id 0
   is a group's heading. The window acts on the id; the labels, the values
   shown, the selection and the drawing are here. */
#define TG_GUI_SET_NOTIFY 1       /* choice: off, title, pop-up, pop-up + text */
#define TG_GUI_SET_BEEP 2
#define TG_GUI_SET_SOUND_FILE 3   /* action: pick a sound file */
#define TG_GUI_SET_CHIME 4        /* action: back to the built-in chime */
#define TG_GUI_SET_INLINE 5
#define TG_GUI_SET_FULLSIZE 6
#define TG_GUI_SET_DITHER 7       /* choice: full, light, off */
#define TG_GUI_SET_CACHE 8        /* choice: 10, 50, 200 MB, unlimited */
#define TG_GUI_SET_CACHE_CLEAR 9  /* action */
#define TG_GUI_SET_EMOJI 10
#define TG_GUI_SET_EMOTICONS 11
#define TG_GUI_SET_AVATARS 12
#define TG_GUI_SET_OWN_SCREEN 13
#define TG_GUI_SET_DOWNLOAD 14    /* action: pick the download drawer */
#define TG_GUI_SET_AREXX_PORT 15
#define TG_GUI_SET_AREXX_SEND 16
#define TG_GUI_SET_UPDATES 17     /* look for a newer version once a day */
#define TG_GUI_SET_MARKDOWN 18    /* **bold** and its kin when sending */
#define TG_GUI_SET_STICKERS 19    /* a sticker's picture, through a datatype */
#define TG_GUI_SET_PLAYER 20      /* action: the program Play uses, or none */
#define TG_GUI_SET_QUIET 21       /* choice: off, 5, 10, 30 s, 1 min */
#define TG_GUI_SET_PREVIEWS 22    /* each chat's newest message in the list */
#define TG_GUI_SET_TYPING 23      /* the others see "is typing..." */
#define TG_GUI_SET_AREXX_NEWS 24  /* action: the script news runs, or none */
#define TG_GUI_SET_UPDATE_AUTO 25 /* a newer version installs by itself */
#define TG_GUI_SET_LANGUAGE 26    /* action: fetch the Locale language's catalog */
#define TG_GUI_SET_CHARSET 27     /* choice: automatic or a character set */
#define TG_GUI_SET_SKIN 28        /* choice: the built-in skins, then files */
#define TG_GUI_SET_FONT 29        /* action: the window's font, or the screen's */
#define TG_GUI_SET_BACKDROP 30    /* action: a picture behind the messages */
#define TG_GUI_SET_KEYS 31        /* action: the menus' Amiga keys */
#define TG_GUI_SET_CYR_FONT 32    /* action: a second font for Cyrillic */
#define TG_GUI_SET_CYR_KEYS 33    /* the keyboard types Cyrillic */
#define TG_GUI_SET_PUBSCREEN 34   /* choice: the default public screen or one */
#define TG_GUI_SET_AREXX_START 35 /* actions: the scripts at start, */
#define TG_GUI_SET_AREXX_QUIT 36  /* at quit */
#define TG_GUI_SET_AREXX_ONLINE 37 /* when back online */
#define TG_GUI_SET_AREXX_OFFLINE 38 /* and when offline, or none */
/* which of the four (TG_GUI_AREXX_START...) a line sets, -1 = none */
#define TG_GUI_SET_AREXX_EVENT(id) \
    ((id) >= TG_GUI_SET_AREXX_START && (id) <= TG_GUI_SET_AREXX_OFFLINE \
         ? (id) - TG_GUI_SET_AREXX_START : -1)
#define TG_GUI_SET_KIND_HEADING 0
#define TG_GUI_SET_KIND_SWITCH 1
#define TG_GUI_SET_KIND_CHOICE 2
#define TG_GUI_SET_KIND_ACTION 3
/* 0.9 step 11: skins. A skin's colours, TG_GUI_SKIN_COLORS RGB triples:
   the pen roles, then the avatar tints, then the sender names. Built-ins
   0 dark, 1 light, 2 workbench, 3 magicwb, 4 screen (the screen's pens:
   no table). parse reads a skin file's text over rgb: the colours it
   names (-1 when a line is not understood). */
#define TG_GUI_SKIN_COLORS (TG_GUI_PEN_COUNT + 2 * TG_GUI_AVATAR_COLORS)
#define TG_GUI_SKIN_BUILTINS 5
#define TG_GUI_SKIN_SCREEN 4
const char *tg_gui_skin_builtin_key(int k);
int tg_gui_skin_builtin_index(const char *key);
const char *tg_gui_skin_builtin_name(int k);
int tg_gui_skin_builtin(int k, unsigned char *rgb);
int tg_gui_skin_parse(const char *text, unsigned char *rgb);
int tg_gui_settings_lines(void);
int tg_gui_settings_line_id(int line);
const char *tg_gui_settings_line_label(int line);
int tg_gui_settings_kind(int id);

/* 0.9 step 12: keys of one's own. A menu item's Amiga key chosen in
   Settings, kept by the item's number in data/telegram-keys.txt ("id key"
   a line, "-" for none). key 0 = no key. */
#define TG_GUI_KEYMAP_MAX 48
typedef struct tg_gui_keymap {
    int count;
    long id[TG_GUI_KEYMAP_MAX];
    char key[TG_GUI_KEYMAP_MAX];
} tg_gui_keymap;
/* A key as it may be given: a printable sign, letters upper case; 0 when
   it is none of those. */
char tg_gui_keymap_key(int c);
int tg_gui_keymap_parse(const char *text, tg_gui_keymap *map);
/* key 0 = none, -1 = the one the item came with (the entry goes). */
void tg_gui_keymap_set(tg_gui_keymap *map, long id, int key);
int tg_gui_keymap_format(const tg_gui_keymap *map, char *out,
                         unsigned long size);
/* The keys n menu items get: the chosen ones first, then those they came
   with, where no chosen key took it already. */
void tg_gui_keymap_resolve(const tg_gui_keymap *map, const long *ids,
                           const char *defaults, int n, char *out);
/* What the line shows at its right: "[x]", "< Full >", a file's name. */
void tg_gui_settings_value(const tg_gui_state *state, int id, char *out,
                           unsigned long out_size);
/* A line that cannot be changed right now (emoticons with emoji off, SEND
   with the port off): shown dim, and a click on it does nothing. */
int tg_gui_settings_disabled(const tg_gui_state *state, int id);
void tg_gui_settings_show(tg_gui_state *state, int open);
/* The id of the line the keyboard is on (0 when the panel is closed). */
int tg_gui_settings_selected(const tg_gui_state *state);
/* Moves the selection up (-1) or down (+1), over the headings; 1 = moved. */
int tg_gui_settings_move(tg_gui_state *state, int delta);
/* A page up (-1) or down (+1) when the lines do not all fit; 1 = moved. */
int tg_gui_settings_page(tg_gui_state *state, int dir);
/* What a press at this point of the window means, by the geometry of the
   last paint: a line's number, or one of these. */
#define TG_GUI_SET_HIT_NOTHING (-1) /* in the panel, on no line */
#define TG_GUI_SET_HIT_OUTSIDE (-2) /* beside the panel: it closes */
#define TG_GUI_SET_HIT_UP (-3)      /* the title row: a page up */
#define TG_GUI_SET_HIT_DOWN (-4)    /* the hint row: a page down */
#define TG_GUI_SET_HIT_CLOSE (-5)   /* the Close button: it closes */
int tg_gui_settings_hit(const tg_gui_state *state, int x, int y);

/* The ARexx port's commands (the port is the window's; this is the part
   that needs no Amiga): what a command line asks, and the chat a name
   means. SHOW brings the window up, HIDE parks it on its AppIcon, OPEN
   <name> opens a chat, QUIT ends the program; UNREAD, CHAT and VERSION
   answer with a text (how many unread messages, in all or in the chat
   named, the open chat's name, the program's version); SEND <chat>
   <text> sends a message, when the user has allowed it. The command word
   may be in any case. The one name of OPEN, MARKREAD and UNREAD comes
   back in *arg without the quotes around it if it had any, the arguments
   of SEND and MESSAGES as written (the split functions part them); arg
   points into text, which is cut there. */
#define TG_GUI_REXX_UNKNOWN 0
#define TG_GUI_REXX_SHOW 1
#define TG_GUI_REXX_HIDE 2
#define TG_GUI_REXX_OPEN 3
#define TG_GUI_REXX_QUIT 4
#define TG_GUI_REXX_SEND 5
#define TG_GUI_REXX_UNREAD 6
#define TG_GUI_REXX_CHAT 7
#define TG_GUI_REXX_VERSION 8
#define TG_GUI_REXX_CHATS 9 /* the chat list: "name<TAB>unread" a line */
#define TG_GUI_REXX_LAST 10 /* the open chat's newest message */
#define TG_GUI_REXX_NEWS 11 /* the last news told: "chat<TAB>text" */
#define TG_GUI_REXX_HELP 12 /* the commands, one a line */
#define TG_GUI_REXX_STATUS 13 /* ONLINE, OFFLINE or LOGIN */
#define TG_GUI_REXX_MARKREAD 14 /* <chat>: read, without opening it */
#define TG_GUI_REXX_MESSAGES 15 /* [chat] [n]: the newest, 10 if unsaid */
#define TG_GUI_REXX_SENDFILE 16 /* <chat> <file>, as SEND */
#define TG_GUI_REXX_CONTACTS 17 /* the account's contacts, a name a line */
int tg_gui_rexx_command(char *text, const char **arg);
/* SEND's argument in its two parts: the chat, one word or a name between
   quotes, and the text after it. 1 = both are there. rest is cut. */
int tg_gui_rexx_split_send(char *rest, const char **chat, const char **text);
/* What follows the chat in SENDFILE: the file, between quotes or not, then
   DOCUMENT and CAPTION <text> (the rest) if they are there. 1 = there is a
   file; *caption is "" without one. rest is cut. */
int tg_gui_rexx_split_file(char *rest, const char **path, int *document,
                           const char **caption);
/* MESSAGES' argument: a chat, one word or a name between quotes, and how
   many, either or both left out. A number alone is how many. *chat is ""
   for the open one, *many 10 when unsaid; 0 = wrong. rest is cut. */
int tg_gui_rexx_split_messages(char *rest, const char **chat, int *many);
/* The row of the chat with exactly this name (letters in either case),
   -1 when there is none: a message is never sent on a near match, nor to
   a row that is no chat (a forum's topics, a community). */
int tg_gui_chat_named(const tg_gui_state *state, const char *name);
/* Unread messages over the whole chat list, as its badges count them. */
unsigned long tg_gui_unread_total(const tg_gui_state *state);
/* What CHATS and LAST answer: the chat list a line a chat, its name (the
   emoji as text), a TAB and its unread count; and the open chat's newest
   message as its sender (the catalog's "You" for one's own), a TAB and its
   text on one line, both empty when there is none. The count of lines, or
   -1 while the list holds something else (search results, a filter, a
   forum's topics, the forward picker). out is always a string. */
int tg_gui_rexx_chats_text(const tg_gui_state *state, char *out,
                           unsigned long size);
int tg_gui_rexx_last_text(const tg_gui_state *state, char *out,
                          unsigned long size);
/* What MESSAGES answers: the newest `many` messages of the open chat that
   are in the window, the oldest first, each as LAST has it; as many as fit
   in out, the newest being the ones that stay. Returns how many. */
int tg_gui_rexx_messages_text(const tg_gui_state *state, int many, char *out,
                              unsigned long size);
/* The same for a chat that is not in the window, a message at a time, the
   oldest first: added to out, whose oldest lines go to keep `many` at most
   and to make room. */
void tg_gui_rexx_messages_add(char *out, unsigned long size, int many,
                              const char *who, const char *text);
/* What CONTACTS answers, a name at a time (the emoji as text): 1 = added on
   a line of its own, 0 = no room for the whole of it. */
int tg_gui_rexx_names_add(char *out, unsigned long size, const char *name);
/* What HELP answers: the commands, one a line. */
void tg_gui_rexx_help_text(char *out, unsigned long size);
/* What NEWS answers: the last news told (the chat a pop-up would name and
   its text, "Sender: text" in a group), the chat's name, a TAB and the
   text on one line, both with their emoji as text. 1 = there is some, 0 =
   none yet (out empty). */
int tg_gui_rexx_news_text(const tg_gui_state *state, char *out,
                          unsigned long size);
/* What ARexx may do, kept in data/telegram-arexx.txt: the port itself (on
   unless switched off) and sending messages through it (off unless
   switched on: any program on the machine could write as the user). */
#define TG_GUI_AREXX_FILE "data/telegram-arexx.txt"
void tg_gui_arexx_preferences_load(const char *path, int *port_on,
                                   int *send_on);
int tg_gui_arexx_preferences_save(const char *path, int port_on,
                                  int send_on);
/* The row of the chat a name means, -1 when none: the chat with exactly
   that name first, then the first whose name starts with it, then the
   first that contains it. Letters match in either case. */
int tg_gui_chat_by_name(const tg_gui_state *state, const char *name);
/* Save-as helpers shared by the native requester and host self-test. The
   suggested extension follows the cached file's JPEG/PNG signature. */
int tg_gui_photo_default_filename(char *out, unsigned long out_size,
                                  unsigned long photo_id_hi,
                                  unsigned long photo_id_lo,
                                  const char *source_path);
int tg_gui_photo_build_destination(char *out, unsigned long out_size,
                                   const char *drawer, const char *name);
int tg_gui_photo_save_allowed(int destination_exists,
                              int overwrite_confirmed);

/* The chat list row of the open chat, 0 when no chat is open or its row
   is not in the list shown. */
const tg_gui_chat *tg_gui_open_chat_row(const tg_gui_state *state);

/* Where the lines of a bot's buttons, "[Yes] [No]", begin in the message's
   text; its length when there are none. */
unsigned long tg_gui_buttons_at(const tg_gui_message *message);
/* A message about to be edited, as the composer takes it: `shown` is its
   text as the transcript holds it, internal style marks included. With
   the formatting setting on, the marks become the markers that stand for
   them, so that saving the edit sends the styles again. Returns 1 when
   what is saved as it stands shows as the message does now; 0 when it
   would not (a style where no marker is understood, such as bold inside
   a word; the setting off on a styled message; typed markers that were
   sent as text and would now count): the composer then gets the plain
   text, and the caller says that saving changes the formatting. `out`
   is always filled. */
int tg_gui_edit_text(const tg_gui_state *state, const char *shown, char *out,
                     unsigned long size);
/* The words of a message without the label that stands for its photo or its
   file ("[Photo]", "[File: name (3 MB)]" on a line of its own): what an
   edit is made of. */
void tg_gui_message_words(const tg_gui_message *message, char *out,
                          unsigned long size);
/* Where that label of a file is in the message's text: the last line, or
   the last one before the addresses of the links. 1 = found. */
int tg_gui_message_label(const tg_gui_message *message, unsigned long *from,
                         unsigned long *to);
/* New words for a message, with the label of the file it carries. */
void tg_gui_message_labelled(const tg_gui_message *message, const char *words,
                             char *out, unsigned long size);

/* A message that did not leave, in words for the status line (47
   characters at most). rc is what the session's send returned: 3 = no
   confirmation came, so it may have gone all the same; anything else =
   not sent. refusal is Telegram's own error text, "" when it gave none. */
/* The sidebar lists an open forum's topics (topic_view, with its first row
   "All chats" still there: a search or the filter puts other rows in
   their place). */
int tg_gui_topics_listed(const tg_gui_state *state);

/* The avatars of the chats never opened are fetched in the background, one
   at a time. On a slow machine or a slow link each fetch is followed by a
   breathing space (TG_GUI_AV_PREFETCH_GAP_SECONDS), so the list fills in
   without crowding the link or holding the window; where one is fetched and
   drawn in a blink (TG_GUI_AV_QUICK_MS at most) the next follows at once.
   last_ms = how long the last one took, 0 = none fetched yet: then the
   machine's kind decides (quick_machine: every build but the 68k ones).
   Returns the seconds to wait before the next. */
#define TG_GUI_AV_PREFETCH_GAP_SECONDS 4UL
#define TG_GUI_AV_QUICK_MS 500UL
unsigned long tg_gui_avatar_prefetch_gap(unsigned long last_ms,
                                         int quick_machine);

void tg_gui_send_failure_line(int rc, const char *refusal, char *out,
                              unsigned long size);

/* Writes the label of "Message <name>" for the message the menu is on
   (ctx_msg), or "" when there is nobody to write to in private: not a
   group, one's own message, a service line, a sender that is not a
   person (a channel writing as itself, an anonymous admin). The window
   calls it when the message menu opens. */
void tg_gui_context_sender_label(tg_gui_state *state);

/* Opens the paperclip's menu: Photo..., File... and, where Telegram takes
   polls (a group, a channel, Saved Messages), Poll... It sits above the
   click at (x, y), so that it never covers the input line; lh is the
   line height. The caller measures its width and paints. */
void tg_gui_attach_menu_open(tg_gui_state *state, int x, int y, int lh);
/* The open chat's scheduled messages (poll_items, poll_item_count) take
   the paperclip's menu, at the place it opened: ctx_poll 3, item i =
   TG_GUI_CTX_POLL_FIRST + i. */
void tg_gui_scheduled_menu_open(tg_gui_state *state, int lh);
/* The chat folders (poll_items, poll_item_count, as the window wrote
   them) in a menu under the folder band: ctx_poll 4, item i =
   TG_GUI_CTX_POLL_FIRST + i. */
void tg_gui_folder_menu_open(tg_gui_state *state, int lh);
/* The account's stickers (kind 5) or saved GIFs (kind 6), as the window
   wrote them in poll_items, take the paperclip's menu like Scheduled...;
   for the GIFs the last item is From a file.... */
void tg_gui_media_menu_open(tg_gui_state *state, int lh, int kind);
/* 1 when the currently selected sidebar row is the pinned Saved Messages
   (self) chat -- the row whose index carries TG_GUI_SAVED_PEER_INDEX. There
   the server clears the out flag on every message (nothing in Saved Messages
   is "outgoing"), yet everything is yours: Edit/Delete gate on this too. */
int tg_gui_open_chat_is_self(const tg_gui_state *state);
/* A sticker whose picture is being shown: it stands on the chat's own
   background, with no bubble around it. */
int tg_gui_message_is_sticker_still(const tg_gui_message *message);
#define TG_GUI_STICKER_MAX_W 160 /* as wide as a sticker is drawn */

/* 1 when a click at x on message mi falls in the gutter left of its bubble,
   as the last paint drew it: what Select does from the menu, at once. */
int tg_gui_pick_gutter(const tg_gui_state *state, int mi, int x);

/* Selecting several messages. begin: the mode starts with message `mi`
   chosen (a reply or an edit under way is dropped). toggle: a click on
   message `mi` turns its mark, or with `extend` (Shift) chooses every
   message from the one last clicked to it; the mode ends when the last
   mark goes. count: how many are chosen, 0 outside the mode. ids: the
   chosen ones' ids, oldest first, all of them or only this account's own
   or only the others' (in Saved Messages every message is one's own);
   returns how many. end: leaves the mode. */
#define TG_GUI_PICK_ALL 0
#define TG_GUI_PICK_OWN 1
#define TG_GUI_PICK_OTHERS 2
void tg_gui_pick_begin(tg_gui_state *state, int mi);
int tg_gui_pick_toggle(tg_gui_state *state, int mi, int extend);
int tg_gui_pick_count(const tg_gui_state *state);
int tg_gui_pick_ids(const tg_gui_state *state, unsigned long *ids, int max,
                    int which);
void tg_gui_pick_end(tg_gui_state *state);
/* Remembers chats[selected_chat] as the chat open in the transcript, for the
   header; called wherever a chat is opened and its title set. */
void tg_gui_note_open_chat(tg_gui_state *state);
/* Maps a click at renderer-space (x, y) to a context-menu item id
   (TG_GUI_CTX_REPLY/EDIT/DELETE) when the popup is open, or -1 when the click is
   outside it (the caller then dismisses the menu). */
/* Points ctx_msg at the message the open menu was opened on again, after
   new or deleted messages moved it; closes the menu when that message is no
   longer loaded. Returns 1 while the menu still has its message. */
int tg_gui_context_follow(tg_gui_state *state);
/* What the menu that is open offers: a label and an id (TG_GUI_CTX_...) for
   each line, in `labels` and `ids` with room for TG_GUI_CTX_ITEMS_MAX.
   Returns how many. */
int tg_gui_context_items(const tg_gui_state *state, const char **labels,
                         int *ids);

int tg_gui_context_menu_hit(const tg_gui_state *state, int width, int height,
                            int lh, int x, int y);
/* Maps a pointer at renderer-space (x, y) to the 0-based context-menu item INDEX
   under it (for hover highlighting), or -1 when the pointer is outside the popup.
   Same geometry as tg_gui_context_menu_hit, which returns the item id instead. */
/* Paints only the chat list and returns its rect; 0 and nothing painted
   with a context menu open (the full paint draws it over everything). */
int tg_gui_paint_sidebar_area(const tg_gui_state *state,
                              tg_gui_backend *backend, tg_gui_rect *out_rect);
/* Paints only the chat header (avatar, title, subtitle or typing line) and
   returns its rect; 0 and nothing painted while a context menu, the emoji
   picker or the mention list is open. */
int tg_gui_paint_header_area(const tg_gui_state *state,
                             tg_gui_backend *backend, tg_gui_rect *out_rect);
/* Paints only the open context menu and returns its box (the frame
   included); 0 and nothing painted when no menu is open. */
int tg_gui_paint_context_menu_area(const tg_gui_state *state,
                                   tg_gui_backend *backend,
                                   tg_gui_rect *out_rect);
int tg_gui_context_menu_index(const tg_gui_state *state, int width, int height,
                              int lh, int x, int y);

/* Locates the '@'-token the caret sits in: scans back from `caret` for an '@'
   that starts the line or follows whitespace, with no whitespace between it and
   the caret. Returns the prefix length (bytes after the '@', may be 0) and sets
   *start to the '@' byte offset; returns -1 when the caret is in no such token.
   Pure text logic (self-tested); the window layer feeds the popup with it. */
int tg_gui_mention_token(const char *input, int caret, int *start);

/* F8 click-to-caret: map a click at renderer coords to a byte offset in the
   composer input / the sidebar search query. -1 = outside the field. */
/* Char index inside message `msg_index` for a click at inner (x,y), clamped
   to the message's text (above/left -> 0 side, below/right -> line/text end);
   -1 when the cached layout is stale or the message has no text geometry.
   Uses the SAME wrap + bubble geometry as the painter. */
long tg_gui_transcript_char_at(const tg_gui_state *state,
                               tg_gui_backend *backend, int lh, int msg_index,
                               int x, int y);

/* Copies the selected substring into out (NUL-terminated). 1 = a non-empty
   selection was copied, 0 = no live selection. */
/* A click on a message whose spoiler is still covered opens it: 1 when
   the message had one and now shows it, 0 when there was nothing to open
   (the click is then a click like any other). */
int tg_gui_message_reveal_spoiler(tg_gui_message *m);
/* The first address in the message's text, the one its link preview is
   for: 1 and the address in out, 0 when the text holds none. */
int tg_gui_first_url(const tg_gui_message *m, char *out,
                     unsigned long out_size);
int tg_gui_url_at(const tg_gui_message *m, long ch, char *out,
                  unsigned long out_size);
/* The address of the link with a text of its own under the character at
   `ch` of a message's text (its words, or the number after them). */
int tg_gui_link_note_at(const char *text, long ch, char *out,
                        unsigned long out_size);
int tg_gui_selection_get(const tg_gui_state *state, char *out,
                         unsigned long out_size);
/* Reply chosen on message `mi`: a selection dragged in THAT message becomes
   the reply's quote (its style marks out), kept for that message's id;
   none otherwise. 1 = there is one. And the quote of the reply being
   written, 0 when it has none (or it was taken for another message). */
int tg_gui_reply_quote_take(tg_gui_state *state, int mi);
const char *tg_gui_reply_quote_for_send(const tg_gui_state *state);

int tg_gui_input_click_caret(const tg_gui_state *state,
                             tg_gui_backend *backend, int x, int y);
int tg_gui_search_click_caret(const tg_gui_state *state,
                              tg_gui_backend *backend, int x, int y);

/* Click over the '@' mention popup -> candidate index, or -1 if outside/absent.
   Lets the mouse pick a mention the way the cursor keys already do. */
/* Moves the popup's highlight by `delta` people: round the ends when
   `wrap` (the cursor keys), stopping at them when not (the wheel).
   1 = it moved. */
int tg_gui_mention_move(tg_gui_state *state, int delta, int wrap);
int tg_gui_mention_click(const tg_gui_state *state, tg_gui_backend *backend,
                         int x, int y);

/* Portable inline-photo cache policy. Returns a free slot first, otherwise the
   least-recently-used completed/rejected slot that is neither active nor
   visible. Returns -1 when every slot is protected. Kept public so host CI can
   exercise the exact eviction policy used by the Amiga window backend. */
int tg_gui_photo_cache_choose_slot(const int *states,
                                   const unsigned char *visible,
                                   const unsigned long *last_use,
                                   int count);

/* One JPEG-quality pipeline is shared by transcript photos and the viewer.
   The owner token and Telegram photo id travel together so a queued fetch can
   never advance or commit another slot's decoder. Public for the host self-test
   and used unchanged by the native window backend. */
typedef struct tg_gui_photo_decode_gate {
    const void *owner;
    unsigned long id_hi;
    unsigned long id_lo;
    int scope;
} tg_gui_photo_decode_gate;

void tg_gui_photo_decode_gate_reset(tg_gui_photo_decode_gate *gate);
int tg_gui_photo_decode_gate_acquire(tg_gui_photo_decode_gate *gate,
                                     const void *owner,
                                     unsigned long id_hi,
                                     unsigned long id_lo,
                                     int scope);
int tg_gui_photo_decode_gate_owns(const tg_gui_photo_decode_gate *gate,
                                  const void *owner,
                                  unsigned long id_hi,
                                  unsigned long id_lo,
                                  int scope);
void tg_gui_photo_decode_gate_release(tg_gui_photo_decode_gate *gate,
                                      const void *owner);

/* Adaptive budget used by the native photo scheduler. The minimum is the
   conservative slow-machine slice; observations may grow or shrink the current
   budget without ever moving that floor. Kept portable so host CI can drive it
   with a fake clock. */
typedef struct tg_gui_photo_pace {
    unsigned long minimum;
    unsigned long maximum;
    unsigned long budget;
    unsigned long target_ms;
} tg_gui_photo_pace;

void tg_gui_photo_pace_init(tg_gui_photo_pace *pace,
                            unsigned long minimum,
                            unsigned long initial,
                            unsigned long maximum,
                            unsigned long target_ms);
/* Returns nonzero only when the budget changed. Fast slices grow it, slices
   above the target shrink it; values remain clamped to [minimum, maximum]. */
int tg_gui_photo_pace_observe(tg_gui_photo_pace *pace,
                              unsigned long elapsed_ms);

/* Runs the cheap stripped-preview tier for every queued item before the
   serialized network/quality tier starts. The callback returns nonzero when
   that item has a drawable preview. Public so host CI exercises the exact
   all-items scheduling rule used by the native window backend. */
typedef int (*tg_gui_photo_preview_prepare_fn)(void *context, int index);
int tg_gui_photo_preview_prepare_all(int count,
                                     tg_gui_photo_preview_prepare_fn prepare,
                                     void *context);

/* Maps a cursor Y (window-inner-relative) to a drag-and-drop INSERT-BEFORE target
   in [0, chat_count] for the sidebar list (chat_count == drop at the end). Uses
   the same search_h/row_h/chat_scroll geometry the painter uses, rounded to the
   nearest gap. Shared by the event loop (on drop) and the painter (insertion line)
   so they never disagree. */
int tg_gui_chat_drop_target(const tg_gui_state *state, int lh, int y);

/* Sidebar/header metric from the last paint, independent of emoji message
   spacing. Before the first paint, use the caller's line-height fallback. */
int tg_gui_navigation_line_height(const tg_gui_state *state, int fallback);

/* The sidebar (chat-list) width for a window width -- shared with the event
   loop so a mouse-wheel can tell which panel the pointer is over. */
int tg_gui_sidebar_w(int width);

/* Toggles the leading full-window background clear in tg_gui_paint (default
   on). Turn it off for an in-place repaint of unchanged, opaque content -- the
   redraw-time measurement uses this so its repeated repaints do not flash the
   window. */
void tg_gui_set_background_clear(int enabled);

/* Portable layout self-test: paints the demo state into a recording backend and
   checks the invariants (something drawn, nothing outside the window). Prints a
   one-line result and returns 0 on success. Host-CI runnable. */
int tg_gui_self_test(void);

/* Whether a window in this mode, with the session open or not, may do
   so. */
int tg_gui_may_start_iconified(int mode, int session_open);
/* A text broken into lines of at most `width` letters, at the spaces
   where there are any (a longer word is cut): for a system requester,
   which does not wrap. The line breaks of the text stay. */
void tg_gui_wrap_text(char *dest, unsigned long size, const char *src,
                      int width);
/* A link to a public chat on Telegram: t.me/name, https://t.me/name/123,
   telegram.me/name, t.me/s/name. 1 = it is one: `name` holds the chat's
   public name and *message_id the message the link names, 0 when it
   names none. An invitation, a sticker set, a share, the link of a
   private chat (t.me/c/...) or of a bot's web app are not: 0. */
int tg_gui_tme_link(const char *url, char *name, unsigned long name_size,
                    unsigned long *message_id);
/* A link only Telegram's own apps open (tg:...), where tg_gui_tme_link
   did not find a chat: 1 = do not hand it to the browser. */
int tg_gui_link_app_only(const char *url);
/* A date typed where words are searched: day, month and year in that
   order with '/', '.' or '-' between them (12/11/2026, 12.11.26), or the
   year first (2026-11-12). 1 = a day that exists, from 2013 on; anything
   else is words. */
int tg_gui_parse_date(const char *text, int *year, int *month, int *day);

#if !defined(TG_NO_SELFTEST)
/* One zeroed scratch model for the self-tests of the GUI and of its chat
   driver: over half a megabyte on a 64-bit build, so never on the stack and
   never one static copy per test block. */
tg_gui_state *tg_gui_test_scratch_state(void);
#endif

#endif
