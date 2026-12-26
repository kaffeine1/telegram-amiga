/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * GUI chat driver: projects chat-engine rows into tg_gui_state. See
 * tg_gui_driver.h. The console driver prints a row; this one appends it to the
 * GUI message model.
 */

#include "tg_gui_driver.h"
#include "tg_locale.h"
#include "tg_charset.h"
#include "tg_mtproto_probe.h"
#include "tg_gui_session.h"
#include "tg_text_style.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

static void tg_gui_driver_copy(char *dest, unsigned long size, const char *src)
{
    unsigned long i;

    if (dest == 0 || size == 0UL) {
        return;
    }
    if (src == 0) {
        dest[0] = '\0';
        return;
    }
    for (i = 0UL; i + 1UL < size && src[i] != '\0'; ++i) {
        dest[i] = src[i];
    }
    dest[i] = '\0';
}

#if defined(TG_GUI_DEVICES_APART)
/* The custom emoji whose character the text begins with, as a pair's index;
   -1 = none. */
static int tg_gui_own_match(const char *utf8, unsigned long *used)
{
    const unsigned char *p = (const unsigned char *)utf8;
    unsigned long cp;

    if (p[0] != 0xf3U || (p[1] & 0xc0U) != 0x80U ||
        (p[2] & 0xc0U) != 0x80U || (p[3] & 0xc0U) != 0x80U) {
        return -1;
    }
    cp = (3UL << 18) | ((unsigned long)(p[1] & 0x3fU) << 12) |
         ((unsigned long)(p[2] & 0x3fU) << 6) | (unsigned long)(p[3] & 0x3fU);
    if (cp < TG_MTPROTO_OWN_EMOJI_CP ||
        tg_mtproto_own_emoji((int)(cp - TG_MTPROTO_OWN_EMOJI_CP), 0, 0) == 0) {
        return -1;
    }
    *used = 4UL;
    return (int)(TG_GUI_OWN_BASE + cp - TG_MTPROTO_OWN_EMOJI_CP);
}
#endif

/* Engine rows carry raw UTF-8 (the console transcodes at print time). The GUI
   draws with the Amiga font (Latin-1), so copy text with a UTF-8 -> Latin-1
   transcode: codepoints < 256 map 1:1 (Italian accents render correctly),
   entity markers pass unchanged, other control bytes flatten to a space,
   and anything higher (emoji, dashes, ...)
   routes through tg_mtproto_display_codepoint_to_latin1, which renders the
   common emoji as their ASCII emoticons (":)" etc.) and omits anything with no
   readable rendition rather than drawing a '?'. Invalid UTF-8 bytes are
   skipped. */
static void tg_gui_driver_copy_latin1(char *dest, unsigned long size,
                                      const char *src)
{
    unsigned long i;
    unsigned long o;

    if (dest == 0 || size == 0UL) {
        return;
    }
    i = 0UL;
    o = 0UL;
    while (src != 0 && src[i] != '\0' && o + 1UL < size) {
        unsigned char c;
        unsigned long cp;
        int extra;
        int skip;

        skip = 0;
#if defined(TG_GUI_DEVICES_APART)
        /* The longest emoji that begins here: the first byte says whether
           one can, a digit only before its key's frame. */
        c = (unsigned char)src[i];
        if (c >= 0xe2U || (c == 0xc2U && src[i + 1UL] != '\0' &&
                           (unsigned char)src[i + 2UL] == 0xefU) ||
            (c < 0x3aU && c >= 0x23U &&
             (unsigned char)src[i + 1UL] >= 0xe2U)) {
            unsigned long used = 0UL;
            int index = tg_gui_own_match(src + i, &used);
            char two[2];

            if (index < 0) {
                index = tg_gui_more_toned(src + i, &used);
            }
            if (index < 0) {
                index = tg_gui_more_match(src + i, &used);
            }

            if (index >= 0 &&
                tg_gui_emoji_encode((unsigned long)index, two)) {
                if (o + 2UL >= size) {
                    break;
                }
                dest[o++] = two[0];
                dest[o++] = two[1];
                i += used;
                continue;
            }
        }
#endif
        c = (unsigned char)src[i++];
        if (c < 0x80U) {
            cp = c;
            extra = 0;
        } else if ((c & 0xE0U) == 0xC0U) {
            cp = (unsigned long)(c & 0x1FU);
            extra = 1;
        } else if ((c & 0xF0U) == 0xE0U) {
            cp = (unsigned long)(c & 0x0FU);
            extra = 2;
        } else if ((c & 0xF8U) == 0xF0U) {
            cp = (unsigned long)(c & 0x07U);
            extra = 3;
        } else {
            cp = 0UL; /* stray continuation / invalid lead byte -> omit */
            extra = 0;
            skip = 1;
        }
        while (extra > 0) {
            unsigned char cc;

            cc = (unsigned char)src[i];
            if ((cc & 0xC0U) != 0x80U) {
                skip = 1; /* truncated sequence -> omit */
                break;
            }
            cp = (cp << 6) | (unsigned long)(cc & 0x3FU);
            ++i;
            --extra;
        }
        if (skip) {
            continue;
        }
        if (cp == 0x0AUL) {
            dest[o++] = '\n'; /* keep real line breaks (lists, paragraphs) */
        } else if (cp == 0x0DUL) {
            continue; /* drop CR: a CRLF becomes a single '\n' */
        } else if (c < 0x80U && TG_TEXT_IS_MARKER(cp)) {
            /* Only a raw marker passes, never an overlong UTF-8 encoding. */
            dest[o++] = (char)cp;
        } else if (cp < 0x20UL || (cp >= 0x7FUL && cp < 0xA0UL)) {
            /* other control bytes -> space; a C1 one passed through would
               read as the first byte of an emoji pair */
            dest[o++] = ' ';
        } else if (cp < 0xA0UL ||
                   (cp < 0x100UL && tg_charset_from_unicode(cp) == (int)cp)) {
            /* where the text's character set has the letter in its Latin-1
               place (tg_charset.h) */
            dest[o++] = (char)cp;
        } else {
            char tmp[8];
            unsigned long n;
            unsigned long k;

            /* A codepoint the glyph sheet knows becomes an emoji pair, the
               same two bytes the picker inserts, so a received face and a
               sent one are one thing on screen; the backend decides at draw
               time whether the cell is big enough for the picture or draws
               the text emoticon instead. Everything else keeps the text path. */
            {
                int gi = tg_gui_emoji_index_of(cp);

                if (gi >= 0 && tg_gui_emoji_encode((unsigned long)gi, tmp)) {
                    /* Both bytes or neither: the first byte alone at the
                       end of a cut line draws as a box. */
                    if (o + 2UL >= size) {
                        break;
                    }
                    dest[o++] = tmp[0];
                    dest[o++] = tmp[1];
                    continue;
                }
            }
            /* A Cyrillic letter the text's set lacks, with the window's
               Cyrillic font open: a pair the font draws. */
            if (tg_gui_cyr_pairs && tg_charset_from_unicode(cp) < 0 &&
                tg_gui_cyr_encode(cp, tmp)) {
                if (o + 2UL >= size) {
                    break;
                }
                dest[o++] = tmp[0];
                dest[o++] = tmp[1];
                continue;
            }
            n = tg_mtproto_display_codepoint_to_latin1(cp, tmp, sizeof(tmp));
            if (n == 0UL && o > 0UL && dest[o - 1UL] == ' ' &&
                !tg_mtproto_display_codepoint_is_invisible(cp)) {
                /* A symbol with no Latin-1 shape leaves nothing behind, and
                   the space that introduced it would read as a hole: "ciao
                   <brick> mondo" became "ciao  mondo", "[Sticker <brick>]"
                   became "[Sticker ]". Take the space with it. Modifiers are
                   exempt: they attach to the character before them. Plenty of
                   emoji DO have a rendition (112 are mapped by hand, and the
                   party popper is one of them); those keep their space. */
                --o;
            }
            for (k = 0UL; k < n && o + 1UL < size; ++k) {
                dest[o++] = tmp[k];
            }
        }
    }
    dest[o] = '\0';
}

int tg_gui_driver_color_for(const char *name)
{
    unsigned long hash;
    unsigned long i;

    if (name == 0 || name[0] == '\0') {
        return 0;
    }
    hash = 5381UL;
    for (i = 0UL; name[i] != '\0'; ++i) {
        hash = ((hash << 5) + hash) + (unsigned long)(unsigned char)name[i];
    }
    return (int)(hash % (unsigned long)TG_GUI_AVATAR_COLORS);
}

/* The bubble's HH:MM, from the row's local epoch when it has one. */
/* A count as the official clients write it: 987, 1.2K, 45K, 1.2M, with the
   decimal mark of the user's language. */
static void tg_gui_driver_count_text(unsigned long n, char *out)
{
    const char *mark = TG_STR(MSG_G_DECIMAL_MARK);
    char unit = 'K';
    unsigned long whole;
    unsigned long tenth;

    if (n < 1000UL) {
        sprintf(out, "%lu", n);
        return;
    }
    if (n >= 1000000UL) {
        unit = 'M';
        n /= 1000UL;
    }
    whole = n / 1000UL;
    tenth = (n % 1000UL) / 100UL;
    if (whole >= 10UL || tenth == 0UL) {
        sprintf(out, "%lu%c", whole % 100000UL, unit);
    } else {
        sprintf(out, "%lu%c%lu%c", whole % 10UL,
                mark[0] != '\0' ? mark[0] : '.', tenth % 10UL, unit);
    }
}

/* The message's time row, written from its parts: the count of views of a
   channel's post (the painter draws an eye before it), how many comments
   it has, "edited", the time. Nothing while the message has no time yet
   (the echo of a message just sent). */
static void tg_gui_driver_compose_time(tg_gui_message *message)
{
    char views[16];
    char talk[24];
    char word[20];

    if (message->clock[0] == '\0') {
        message->time[0] = '\0';
        return;
    }
    views[0] = '\0';
    talk[0] = '\0';
    word[0] = '\0';
    if (message->has_views) {
        tg_gui_driver_count_text(message->views, views);
        strcat(views, "  ");
    }
    if (message->has_comments && message->comments > 0UL) {
        if (message->comments == 1UL) {
            tg_locale_format(talk, sizeof(talk) - 2UL, "%s",
                             TG_STR(MSG_G_1_COMMENT));
        } else {
            tg_locale_format(talk, sizeof(talk) - 2UL,
                             TG_STR(MSG_G_D_COMMENTS),
                             message->comments % 1000000UL);
        }
        strcat(talk, "  ");
    }
    if (message->edited) {
        sprintf(word, "%.16s ", TG_STR(MSG_S_EDITED));
    }
    sprintf(message->time, "%.13s%.23s%.18s%.5s", views, talk, word,
            message->clock);
}

static void tg_gui_driver_set_time(tg_gui_message *message,
                                   const tg_chat_message_row *row)
{
    time_t when;
    struct tm *parts;

    if (!row->has_time) {
        return;
    }
    when = (time_t)row->local_epoch;
    parts = gmtime(&when);
    if (parts != 0) {
        sprintf(message->clock, "%02u:%02u",
                (unsigned int)parts->tm_hour % 24U,
                (unsigned int)parts->tm_min % 60U);
        message->day = row->local_epoch / TG_GUI_DAY_SECONDS + 1UL;
        tg_gui_driver_compose_time(message);
    }
}

/* What the row says of the message besides its text: edited, seen by so
   many. 1 = the time row changed. */
static int tg_gui_driver_take_marks(tg_gui_message *message,
                                    const tg_chat_message_row *row)
{
    unsigned char edited = row->edited ? 1U : 0U;
    unsigned char has_views = row->has_views ? 1U : 0U;
    unsigned char has_comments = row->has_comments ? 1U : 0U;

    if (message->edited == edited && message->has_views == has_views &&
        (!has_views || message->views == row->views) &&
        message->has_comments == has_comments &&
        (!has_comments || message->comments == row->comments)) {
        return 0;
    }
    message->edited = edited;
    message->has_views = has_views;
    message->views = has_views ? row->views : 0UL;
    message->has_comments = has_comments;
    message->comments = has_comments ? row->comments : 0UL;
    tg_gui_driver_compose_time(message);
    return 1;
}

/* A forwarded message says where it is from on a line of its own, in
   italics, before its text: `fwd_len` letters of the text are that line. */
static void tg_gui_driver_forward_text(tg_gui_message *message,
                                       const tg_chat_message_row *row)
{
    char head[96];
    unsigned long n;

    message->fwd_len = 0U;
    tg_gui_driver_copy_latin1(head, sizeof(head), row->forward);
    tg_gui_strip_markers(head, sizeof(head), head);
    n = (unsigned long)strlen(head);
    if (n == 0UL || n + 4UL >= sizeof(message->text)) {
        return;
    }
    message->text[0] = TG_TEXT_MARKER_ITALIC;
    memcpy(message->text + 1, head, n);
    message->text[n + 1UL] = TG_TEXT_MARKER_ITALIC;
    message->text[n + 2UL] = '\n';
    message->fwd_len = (unsigned char)(n + 3UL);
    tg_gui_driver_copy_latin1(message->text + n + 3UL,
                              sizeof(message->text) - (n + 3UL), row->text);
}

/* A reply whose header carries no quote names its target only by id (the
   usual case, and always when the target is a photo): show the target's
   sender and opening text, as the official clients do. */
#define TG_GUI_REPLY_UNSEEN TG_STR(MSG_G_REPLY_TO_AN_EARLIER_MESSAGE)

#if defined(TG_GUI_DEVICES_APART)
int tg_gui_message_by(const tg_gui_message *m)
{
    return (m->from_id_hi | m->from_id_lo) != 0UL && !m->is_own
               ? m->from_user ? TG_GUI_BY_PERSON : TG_GUI_BY_CHANNEL
           : m->is_own && !m->is_post ? TG_GUI_BY_ME
                                      : TG_GUI_BY_CHAT;
}
#endif

#if defined(TG_GUI_DEVICES_APART)
static void tg_gui_driver_reply_name(tg_gui_message *reply,
                                     const char *name);
#endif

/* `chat` is the open chat's name: who a channel's post is of. */
static void tg_gui_driver_reply_from(tg_gui_message *reply,
                                     const tg_gui_message *target,
                                     const char *chat)
{
    char body[TG_GUI_REPLY_MAX];
    const char *sender = target->sender;
    unsigned long n;
    unsigned long i;

#if defined(TG_GUI_DEVICES_APART)
    if (tg_gui_message_by(target) == TG_GUI_BY_CHAT &&
        (sender[0] == '\0' || target->is_post)) {
        sender = chat;
    }
    if (reply->reply_pending == 2U) { /* its words are there */
        reply->reply_pending = 0U;
        if (!target->is_system) {
            tg_gui_driver_reply_name(reply, sender);
        }
        reply->reply_by = tg_gui_message_by(target);
        reply->reply_by_hi = target->from_id_hi;
        reply->reply_by_lo = target->from_id_lo;
        return;
    }
#else
    (void)chat;
#endif
    tg_gui_strip_to_line(body, sizeof(body), target->text + target->fwd_len);
    for (i = 0UL; body[i] != '\0'; ++i) {
        if (body[i] == '\n' || body[i] == '\r' || body[i] == '\t') {
            body[i] = ' ';
        }
    }
    n = 0UL;
    reply->reply_text[0] = '\0';
    if (sender[0] != '\0' && !target->is_system) {
        /* Half the line at most for the name; unit-safe cut. */
        tg_gui_strip_markers(reply->reply_text, sizeof(reply->reply_text) / 2UL,
                             sender);
        n = (unsigned long)strlen(reply->reply_text);
        if (body[0] != '\0' && n + 3UL < sizeof(reply->reply_text)) {
            reply->reply_text[n++] = ':';
            reply->reply_text[n++] = ' ';
            reply->reply_text[n] = '\0';
#if defined(TG_GUI_DEVICES_APART)
            reply->reply_named = 1U;
#endif
        }
    }
    tg_gui_strip_markers(reply->reply_text + n, sizeof(reply->reply_text) - n,
                         body);
    if (reply->reply_text[0] == '\0') {
        tg_gui_driver_copy(reply->reply_text, sizeof(reply->reply_text),
                           TG_GUI_REPLY_UNSEEN);
    }
    reply->reply_pending = 0U;
    reply->layout_key = 0UL;
#if defined(TG_GUI_DEVICES_APART)
    reply->reply_by = tg_gui_message_by(target);
    reply->reply_by_hi = target->from_id_hi;
    reply->reply_by_lo = target->from_id_lo;
#endif
}

#if defined(TG_GUI_DEVICES_APART)
/* "Anna: " (in the window's letters) before the words that are quoted, half
   the line at most. */
static void tg_gui_driver_reply_name(tg_gui_message *reply, const char *name)
{
    char words[TG_GUI_REPLY_MAX];
    unsigned long n;

    if (name[0] == '\0' || reply->reply_named) {
        return;
    }
    tg_gui_driver_copy(words, sizeof(words), reply->reply_text);
    tg_gui_strip_to_line(reply->reply_text, sizeof(reply->reply_text) / 2UL,
                         name);
    n = (unsigned long)strlen(reply->reply_text);
    if (n == 0UL) {
        tg_gui_driver_copy(reply->reply_text, sizeof(reply->reply_text),
                           words);
        return;
    }
    strcpy(reply->reply_text + n, ": ");
    tg_gui_strip_markers(reply->reply_text + n + 2UL,
                         sizeof(reply->reply_text) - n - 2UL, words);
    reply->reply_named = 1U;
    reply->layout_key = 0UL;
}

/* A reply that quotes some words has only those: who wrote them, as the row
   says, else as the message says that is answered, now or when it comes. */
static void tg_gui_driver_reply_quoted(tg_gui_state *state,
                                       tg_gui_message *reply,
                                       const tg_chat_message_row *row)
{
    int i;

    if (row->reply_name != 0) {
        char name[TG_GUI_NAME_MAX];

        tg_gui_driver_copy_latin1(name, sizeof(name), row->reply_name);
        tg_gui_driver_reply_name(reply, name);
        reply->reply_by = (row->reply_who_hi | row->reply_who_lo) == 0UL ? 0
                          : row->reply_who_user ? TG_GUI_BY_PERSON
                                                : TG_GUI_BY_CHANNEL;
        reply->reply_by_hi = row->reply_who_hi;
        reply->reply_by_lo = row->reply_who_lo;
        return;
    }
    if (reply->reply_to_id == 0UL) {
        return;
    }
    reply->reply_pending = 2U;
    for (i = 0; i < state->message_count; ++i) {
        if (&state->messages[i] != reply &&
            state->messages[i].id == reply->reply_to_id) {
            tg_gui_driver_reply_from(reply, &state->messages[i],
                                     state->title);
            return;
        }
    }
}
#endif

/* Fill a new reply from a target already in the transcript, or leave the
   stand-in for the target to fill when it arrives (load-older paging brings
   targets after their replies). */
static void tg_gui_driver_resolve_reply(tg_gui_state *state,
                                        tg_gui_message *reply)
{
    int i;

    for (i = 0; i < state->message_count; ++i) {
        tg_gui_message *m = &state->messages[i];

        if (m != reply && m->id != 0UL && m->id == reply->reply_to_id) {
            tg_gui_driver_reply_from(reply, m, state->title);
            return;
        }
    }
    tg_gui_driver_copy(reply->reply_text, sizeof(reply->reply_text),
                       TG_GUI_REPLY_UNSEEN);
    reply->reply_pending = 1U;
}

static void tg_gui_driver_fill_pending_replies(tg_gui_state *state,
                                               const tg_gui_message *target)
{
    int i;

    if (target->id == 0UL) {
        return;
    }
    for (i = 0; i < state->message_count; ++i) {
        tg_gui_message *m = &state->messages[i];

        if (m != target && m->reply_pending && m->reply_to_id == target->id) {
            tg_gui_driver_reply_from(m, target, state->title);
            state->msg_gen++;
        }
    }
}

static void tg_gui_driver_fill_row(tg_gui_state *state,
                                   tg_gui_message *message,
                                   const tg_chat_message_row *row);

static void tg_gui_driver_on_message(void *ctx, const tg_chat_message_row *row)
{
    /* any outcome below mutates or may mutate the transcript layout */

    tg_gui_chat_driver *gui;
    tg_gui_state *state;
    tg_gui_message *message;

    gui = (tg_gui_chat_driver *)ctx;
    if (gui == 0 || gui->state == 0 || row == 0) {
        return;
    }
    state = gui->state;

    /* Multi-device dedup/reconcile: the open-chat poll now includes outgoing, so
       a message sent from ANOTHER session/device of this account shows up here.
       But our own just-sent message is already on screen as the optimistic echo,
       so never let it double:
         - server-id already present  -> it's a re-fetch, skip;
         - outgoing row matching an own echo that has no server id yet (sent_id
           was 0, e.g. a group/channel send whose response carried no
           updateShortSentMessage) -> adopt the id onto that echo;
         - otherwise fall through and append (a genuinely new message, e.g. one
           sent from the other device).
       Text is compared in the stored Latin-1 form (both the echo and the row end
       up Latin-1), so it matches regardless of the wire UTF-8. */
    if (row->id != 0UL) {
        char row_latin1[TG_GUI_MSG_TEXT_MAX];
        int have_l1 = 0;
        int di;

        for (di = 0; di < state->message_count; ++di) {
            tg_gui_message *m = &state->messages[di];

            if (m->id == row->id) {
                if (row->reactions != 0)
                    (void)tg_gui_driver_update_reactions(gui, row->id,
                                                         row->reactions);
                if (row->pending_webpage_hi != 0UL || row->pending_webpage_lo != 0UL) {
                    tg_gui_driver_copy_latin1(row_latin1, sizeof(row_latin1), row->text);
                    have_l1 = 1;
                    if (strcmp(m->text, row_latin1) == 0) {
                        m->pending_webpage_hi = row->pending_webpage_hi;
                        m->pending_webpage_lo = row->pending_webpage_lo;
                    }
                }
                /* The echo of a message sent from here takes its id from the
                   send reply, so the next poll lands here: without this it
                   kept no time until the chat was opened again. */
                if (m->time[0] == '\0' && row->has_time) {
                    tg_gui_driver_set_time(m, row);
                    state->msg_gen++;
                }
#if defined(TG_GUI_DEVICES_APART)
                tg_gui_driver_set_above(gui, row->id, row->above);
#endif
                /* edited since, or seen by more */
                if (tg_gui_driver_take_marks(m, row)) {
                    state->msg_gen++;
                }
                /* the buttons a bot has on it now: what its menu offers */
                m->buttons = row->buttons > 255 ? 255U
                                                : (unsigned char)row->buttons;
                /* the mention as Telegram has it now: read elsewhere, the
                   mark goes */
                m->mention_unread =
                    row->mention_unread && !row->is_out && !m->is_own ? 1U
                                                                      : 0U;
                return; /* already shown (server id match) */
            }
            if (row->is_out && !row->is_service && m->is_own &&
                m->id == 0UL &&
                m->read_state != TG_GUI_READ_WAITING) {
                if (!have_l1) {
                    tg_gui_driver_copy_latin1(row_latin1, sizeof(row_latin1),
                                              row->text);
                    have_l1 = 1;
                }
                if (strcmp(m->text, row_latin1) == 0) {
                    m->id = row->id; /* the echo finally learns its server id */
                    if (row->reactions != 0) m->reactions = *row->reactions;
                    m->pending_webpage_hi = row->pending_webpage_hi;
                    m->pending_webpage_lo = row->pending_webpage_lo;
                    if (m->id <= state->open_read_outbox_max) {
                        m->read_state = TG_GUI_READ_SEEN;
                    }
                    if (m->time[0] == '\0' && row->has_time) {
                        tg_gui_driver_set_time(m, row); /* and its time */
                    }
                    state->msg_gen++;
                    return;
                }
            }
        }
    }

    if (gui->prepend_at >= 0) {
        /* Load-older paging: insert this (older) row at prepend_at, shifting the
           existing block down one, then advance. The batch is routed oldest-first
           so successive inserts at 0,1,2,... land in order above the transcript.
           When the ring is full, drop the NEWEST (tail) to make room for older
           content -- the user is scrolling up, and reopening re-pins the newest. */
        int at = gui->prepend_at;
        int i;

        if (state->message_count >= TG_GUI_MAX_MESSAGES) {
            if (!gui->prepend_allow_drop) {
                /* Ring full and the newest rows are on-screen: refuse rather than
                   evict them. prepend_at does not advance, so load_older sees the
                   batch stop here and reports how many actually fit. */
                return;
            }
            state->message_count = TG_GUI_MAX_MESSAGES - 1; /* drop newest tail */
            state->newest_dropped = 1; /* ring-bottom now stale -> jump must reload */
            state->msg_gen++;
        }
        if (at > state->message_count) {
            at = state->message_count;
        }
        state->msg_gen++;
        for (i = state->message_count; i > at; --i) {
            state->messages[i] = state->messages[i - 1];
        }
        message = &state->messages[at];
        gui->prepend_at = at + 1;
        state->message_count += 1;
        state->msg_gen++;
    } else {
        /* The ring holds an older stretch of the chat (deep paging, a jump
           to a search hit): a live message belongs after the newest, which
           is not loaded, so appending it here would glue it to an old one.
           Count it for the jump button, whose reload brings it. */
        if (state->newest_dropped) {
            state->unread_below += 1;
            state->msg_gen++;
            return;
        }
        /* Keep the most recent TG_GUI_MAX_MESSAGES: drop the oldest when full. */
        if (state->message_count >= TG_GUI_MAX_MESSAGES) {
            int i;

            for (i = 1; i < TG_GUI_MAX_MESSAGES; ++i) {
                state->messages[i - 1] = state->messages[i];
            }
            state->message_count = TG_GUI_MAX_MESSAGES - 1;
        }
        message = &state->messages[state->message_count];
        state->message_count += 1;
        state->msg_gen++;
        /* A live message arrived while the user is NOT at the true newest: count
           it for the scroll-to-bottom button's badge. (Own sends jump to the
           bottom, so they are never "unread"; the painter resets this on a jump
           and tg_gui_session_open_chat clears it on any reload.) */
        if (state->transcript_scroll > 0 || state->newest_dropped) {
            state->unread_below += 1;
        }
    }
    tg_gui_driver_fill_row(state, message, row);
    /* message_count was advanced by the prepend/append prologue above. */
}

/* The transcript's row for this message. */
#if defined(TG_GUI_DEVICES_APART)
void tg_gui_message_gone(tg_gui_message *m, int kind)
{
    if (kind == 0) {
        kind = m->round           ? 4
               : m->playable >= 2 ? 3
               : m->has_document  ? 2
                                  : 1;
    }
    tg_gui_driver_copy(m->text, sizeof(m->text),
                       kind == 1   ? TG_STR(MSG_M_GONE_PHOTO)
                       : kind == 2 ? TG_STR(MSG_M_GONE_VIDEO)
                       : kind == 3 ? TG_STR(MSG_M_GONE_VOICE)
                                   : TG_STR(MSG_M_GONE_ROUND));
    m->is_system = 1;
    m->has_document = 0;
    m->playable = 0;
    m->resend_kind = 0;
    m->has_photo = 0;
    m->photo_only = 0;
    m->photo_hidden = 0;
    m->reply_to_id = 0UL;
    m->reply_text[0] = '\0';
    m->round = 0U;
    m->unheard = 0U;
    m->ttl = 0UL;
}
#endif

static void tg_gui_driver_fill_row(tg_gui_state *state,
                                   tg_gui_message *message,
                                   const tg_chat_message_row *row)
{
    const char *who;

    memset(message, 0, sizeof(*message));

    /* A service line ("Anna added Marco") stands centred for everyone, the
       user's own actions included. */
    message->is_own = (row->is_out && !row->is_service) ? 1 : 0;
    message->is_system = row->is_service ? 1 : 0;
    message->has_document = row->has_document; /* F9: gates the Download item */
    message->playable = row->playable;
    message->resend_kind = row->resend_kind;
    message->has_photo = row->has_photo;
    message->photo_ready = row->photo_ready;
    message->photo_only = row->photo_only;
    message->photo_hidden = row->photo_hidden;
    message->photo_is_link = row->photo_is_link;
    message->photo_id_hi = row->photo_id_hi;
    message->photo_id_lo = row->photo_id_lo;
    message->photo_width = row->photo_width;
    message->photo_height = row->photo_height;
    message->pending_webpage_hi = row->pending_webpage_hi;
    message->pending_webpage_lo = row->pending_webpage_lo;
    message->poll_id_hi = row->poll_id_hi;
    message->poll_id_lo = row->poll_id_lo;
    message->album_hi = row->album_hi;
    message->album_lo = row->album_lo;

    /* Sender label: own name when outgoing; the resolved sender otherwise; the
       1:1 peer name as the fallback; empty for an unresolved group author (the
       GUI shows the bubble without a name rather than a "?:" marker). */
    if (row->is_service) {
        who = ""; /* the line names who acted */
    } else if (row->is_out) {
        who = (row->own_label != 0 && row->own_label[0] != '\0') ? row->own_label
                                                                 : "";
    } else if (row->sender != 0) {
        who = row->sender;
    } else if (!row->is_group && row->peer_label != 0 &&
               row->peer_label[0] != '\0') {
        who = row->peer_label;
    } else {
        who = "";
    }
    tg_gui_driver_copy_latin1(message->sender, sizeof(message->sender), who);
    tg_gui_strip_markers(message->sender, sizeof(message->sender),
                         message->sender);
    message->sender_color = tg_gui_driver_color_for(who);
    tg_gui_driver_copy_latin1(message->text, sizeof(message->text), row->text);
    if (row->is_service) {
        tg_gui_strip_markers(message->text, sizeof(message->text),
                             message->text);
    } else if (row->forward != 0 && row->forward[0] != '\0') {
        tg_gui_driver_forward_text(message, row);
    }
    message->edited = row->edited ? 1U : 0U;
    message->has_views = row->has_views ? 1U : 0U;
    message->views = row->has_views ? row->views : 0UL;
    message->buttons = row->buttons > 255 ? 255U
                                          : (unsigned char)row->buttons;
    message->has_comments = row->has_comments ? 1U : 0U;
    message->comments = row->has_comments ? row->comments : 0UL;
    message->is_post = row->is_post ? 1U : 0U;
    if (row->reply_quote != 0 && row->reply_quote[0] != '\0') {
        tg_gui_driver_copy_latin1(message->reply_text,
                                  sizeof(message->reply_text), row->reply_quote);
        tg_gui_strip_to_line(message->reply_text, sizeof(message->reply_text),
                             message->reply_text);
    }
    message->id = row->id;
    message->reply_to_id = row->reply_to_id;
    if (message->reply_text[0] == '\0' && message->reply_to_id != 0UL &&
        !message->is_system) {
        tg_gui_driver_resolve_reply(state, message);
    }
#if defined(TG_GUI_DEVICES_APART)
    if (row->reply_quote != 0 && message->reply_text[0] != '\0' &&
        !message->is_system) {
        tg_gui_driver_reply_quoted(state, message, row);
    }
    message->from_id_hi = row->from_id_hi; /* the replies take them */
    message->from_id_lo = row->from_id_lo;
    message->from_user = row->from_user;
    message->story_id = row->story_id;
    message->story_peer = row->story_peer;
    message->story_hi = row->story_hi;
    message->story_lo = row->story_lo;
    message->effect_hi = row->effect_hi;
    message->effect_lo = row->effect_lo;
    message->instant = row->instant;
    if (row->via != 0) {
        tg_gui_driver_copy_latin1(message->via, sizeof(message->via),
                                  row->via);
    }
    if (row->author != 0) {
        tg_gui_driver_copy_latin1(message->author, sizeof(message->author),
                                  row->author);
        tg_gui_strip_markers(message->author, sizeof(message->author),
                             message->author);
    }
    if (row->is_service && row->has_photo && row->is_out) {
        message->is_system = 2;
    }
    message->has_forwards = row->has_forwards != 0;
    message->forwards = row->forwards;
    message->unheard = row->unheard != 0;
    message->round = row->round != 0;
    message->fact = row->fact != 0;
    message->summary = row->summary != 0;
    message->above = row->above != 0;
    message->page_film = (unsigned char)row->page_film;
    message->page_secs = row->page_secs;
    message->ttl = row->ttl;
    if (row->gone) {
        tg_gui_message_gone(message, row->gone);
    }
#endif
    tg_gui_driver_fill_pending_replies(state, message);
    if (row->reactions != 0) message->reactions = *row->reactions;
    message->reactions_unknown = row->reactions == 0 && row->reactions_unknown
                                     ? 1U : 0U;
    message->from_id_hi = row->from_id_hi;
    message->from_id_lo = row->from_id_lo;
    message->from_user = row->from_user;
    message->mention_unread = row->mention_unread && !message->is_own ? 1U
                                                                      : 0U;
    if (message->is_own) {
        message->read_state =
            (message->id != 0UL &&
             message->id <= state->open_read_outbox_max)
                ? TG_GUI_READ_SEEN
                : TG_GUI_READ_SENT;
    }

    tg_gui_driver_set_time(message, row);
}

int tg_gui_driver_update_reactions(tg_gui_chat_driver *gui,
                                    unsigned long message_id,
                                    const tg_reactions *reactions)
{
    tg_reactions next;
    tg_gui_message *message;
    int i;
    int j;
    int k;

    if (gui == 0 || gui->state == 0 || reactions == 0 || message_id == 0UL)
        return 0;
    next = *reactions;
    if (next.count > TG_REACTION_MAX) next.count = TG_REACTION_MAX;
    for (i = 0; i < gui->state->message_count; ++i) {
        message = &gui->state->messages[i];
        if (message->id != message_id) continue;
        message->reactions_unknown = 0U;
        /* A min update omits chosen_order. Preserve known ownership for the
           displayed ordinary emoji instead of making our highlight blink. */
        if ((next.min & TG_REACTIONS_MIN) != 0U) {
            for (j = 0; j < next.count; ++j) {
                unsigned long cp = tg_reaction_codepoint(&next.items[j]);

                for (k = 0; cp != 0UL && k < message->reactions.count &&
                            k < TG_REACTION_MAX; ++k) {
                    if (cp == tg_reaction_codepoint(&message->reactions.items[k]))
                        next.items[j].chosen = message->reactions.items[k].chosen;
                }
#if defined(TG_GUI_DEVICES_APART)
                for (k = 0; cp == 0UL && k < message->reactions.count &&
                            k < TG_REACTION_MAX; ++k) {
                    if (tg_reaction_same(&next.items[j],
                                         &message->reactions.items[k])) {
                        next.items[j].chosen =
                            message->reactions.items[k].chosen;
                    }
                }
#endif
            }
        }
        if (memcmp(&message->reactions, &next, sizeof(next)) == 0) return 0;
        message->reactions = next;
        message->layout_key = 0UL;
        ++gui->state->msg_gen;
        return 1;
    }
    return 0;
}

void tg_gui_driver_stamp_own(tg_gui_chat_driver *gui,
                             unsigned long local_epoch)
{
    tg_chat_message_row row;
    tg_gui_message *m;

    if (gui == 0 || gui->state == 0 || gui->state->message_count <= 0) {
        return;
    }
    m = &gui->state->messages[gui->state->message_count - 1];
    if (m->is_own && m->clock[0] == '\0') {
        memset(&row, 0, sizeof(row));
        row.has_time = 1;
        row.local_epoch = local_epoch;
        tg_gui_driver_set_time(m, &row);
    }
}

#if defined(TG_GUI_DEVICES_APART)
void tg_gui_driver_effect_own(tg_gui_chat_driver *gui, unsigned long id,
                              unsigned long effect_hi,
                              unsigned long effect_lo)
{
    int at = tg_gui_driver_index_of(gui, id);

    if (at >= 0) {
        gui->state->messages[at].effect_hi = effect_hi;
        gui->state->messages[at].effect_lo = effect_lo;
    }
}
#endif

void tg_gui_driver_drop_waiting(tg_gui_chat_driver *gui)
{
    tg_gui_state *state = gui != 0 ? gui->state : 0;
    int i;

    for (i = state != 0 ? state->message_count - 1 : -1; i >= 0; --i) {
        if (state->messages[i].read_state == TG_GUI_READ_WAITING) {
            --state->message_count;
            memmove(&state->messages[i], &state->messages[i + 1],
                    sizeof(state->messages[0]) *
                        (size_t)(state->message_count - i));
            state->msg_gen++;
        }
    }
}

void tg_gui_driver_append_own(tg_gui_chat_driver *gui, const char *text,
                              const char *own_label, const char *reply_snippet,
                              unsigned long sent_id)
{
    tg_gui_state *state;
    tg_gui_message *message;

    if (gui == 0 || gui->state == 0 || text == 0) {
        return;
    }
    state = gui->state;
    state->msg_gen++;
    if (state->message_count >= TG_GUI_MAX_MESSAGES) {
        int i;

        for (i = 1; i < TG_GUI_MAX_MESSAGES; ++i) {
            state->messages[i - 1] = state->messages[i];
        }
        state->message_count = TG_GUI_MAX_MESSAGES - 1;
    }
    message = &state->messages[state->message_count];
    memset(message, 0, sizeof(*message));
    message->is_own = 1;
    /* The composed text was typed via VANILLAKEY -- already Latin-1, so copy it
       verbatim (no UTF-8 transcode). The own label comes from the cache. */
    tg_gui_driver_copy(message->text, sizeof(message->text), text);
    tg_gui_driver_copy_latin1(message->sender, sizeof(message->sender),
                              (own_label != 0) ? own_label : "");
    message->sender_color =
        tg_gui_driver_color_for((own_label != 0) ? own_label : "");
    /* Optimistic echo: delivered ("sent"). messages.sendMessage returned the
       server message id (sent_id), so stamp it here -- that lets the read-cursor
       poll promote this echo to "seen" (the azure double-check) IN PLACE the
       moment the peer reads it, instead of only after a chat re-open re-fetches
       the row. 0 only if the send response carried no id (older fallback). */
    message->read_state = TG_GUI_READ_SENT;
    message->id = sent_id;
    /* Mirror the reply quote locally so the sent message shows its "> ..." line
       (own messages are never re-fetched, so the echo is the only local copy). */
    if (reply_snippet != 0 && reply_snippet[0] != '\0') {
        tg_gui_driver_copy(message->reply_text, sizeof(message->reply_text),
                           reply_snippet);
#if defined(TG_GUI_DEVICES_APART)
        tg_gui_driver_reply_name(message, state->reply_sender);
        message->reply_to_id = state->reply_to_id;
#endif
    }
    /* No time yet (memset left it empty): the send's answer has it, see
       tg_gui_driver_set_sent_time, else the next poll. */
    state->message_count += 1;
}

void tg_gui_driver_set_sent_time(tg_gui_chat_driver *gui,
                                 unsigned long sent_id,
                                 unsigned long local_epoch)
{
    tg_chat_message_row row;
    int at;

    if (gui == 0 || gui->state == 0 || sent_id == 0UL) {
        return;
    }
    at = tg_gui_driver_index_of(gui, sent_id);
    if (at < 0) {
        return;
    }
    memset(&row, 0, sizeof(row));
    row.has_time = 1;
    row.local_epoch = local_epoch;
    tg_gui_driver_set_time(&gui->state->messages[at], &row);
    gui->state->msg_gen++;
}

int tg_gui_driver_set_read_outbox_max(tg_gui_chat_driver *gui,
                                      unsigned long read_outbox_max)
{
    tg_gui_state *state;
    int changed;
    int i;

    if (gui == 0 || gui->state == 0) {
        return 0;
    }
    state = gui->state;
    if (read_outbox_max <= state->open_read_outbox_max) {
        return 0; /* the read cursor only advances within a chat */
    }
    state->open_read_outbox_max = read_outbox_max;
    /* Promote already-shown own messages the peer has now read. */
    changed = 0;
    for (i = 0; i < state->message_count; ++i) {
        tg_gui_message *message;

        message = &state->messages[i];
        if (message->is_own && message->id != 0UL &&
            message->id <= read_outbox_max &&
            message->read_state == TG_GUI_READ_SENT) {
            message->read_state = TG_GUI_READ_SEEN;
            changed = 1;
        }
    }
    return changed;
}

unsigned int tg_gui_driver_reaction_poll_ids(const tg_gui_chat_driver *gui,
                                             unsigned long *ids,
                                             unsigned int max)
{
    const tg_gui_state *state;
    unsigned long below; /* pixels of rows under the view's bottom edge */
    unsigned int n = 0U;
    int i;

    if (gui == 0 || gui->state == 0 || ids == 0) return 0U;
    state = gui->state;
    below = state->transcript_scroll > 0
                ? (unsigned long)state->transcript_scroll : 0UL;
    for (i = state->message_count - 1; i >= 0 && n < max; --i) {
        const tg_gui_message *message = &state->messages[i];
        unsigned long h = message->layout_h > 0
                              ? (unsigned long)message->layout_h : 0UL;

        if (below > 0UL && h > 0UL) {
            if (h <= below) {
                below -= h;
                continue;
            }
            below = 0UL; /* this row reaches into the view */
        }
        if (message->id == 0UL ||
            (!message->reactions_unknown &&
             (message->is_own || message->reactions.count == 0)))
            continue;
        ids[n++] = message->id;
    }
    return n;
}

void tg_gui_driver_reactions_asked(tg_gui_chat_driver *gui,
                                   const unsigned long *ids, unsigned int n)
{
    unsigned int k;
    int i;

    if (gui == 0 || gui->state == 0 || ids == 0) return;
    for (k = 0U; k < n; ++k) {
        for (i = 0; i < gui->state->message_count; ++i) {
            if (gui->state->messages[i].id == ids[k]) {
                gui->state->messages[i].reactions_unknown = 0U;
                break;
            }
        }
    }
}

void tg_gui_driver_reset_read_outbox(tg_gui_chat_driver *gui)
{
    if (gui != 0 && gui->state != 0) {
        gui->state->open_read_outbox_max = 0UL; /* new chat: cursor restarts */
    }
}

int tg_gui_driver_has_unseen_own(const tg_gui_chat_driver *gui)
{
    int i;

    if (gui == 0 || gui->state == 0) {
        return 0;
    }
    for (i = 0; i < gui->state->message_count; ++i) {
        const tg_gui_message *message = &gui->state->messages[i];

        if (message->is_own && message->id != 0UL &&
            message->read_state == TG_GUI_READ_SENT) {
            return 1; /* an own message still awaiting the peer's read receipt */
        }
    }
    return 0;
}

int tg_gui_driver_update_text(tg_gui_chat_driver *gui, unsigned long message_id,
                              const char *text)
{
    int i;

    if (gui == 0 || gui->state == 0 || text == 0 || message_id == 0UL) {
        return 0;
    }
    for (i = 0; i < gui->state->message_count; ++i) {
        if (gui->state->messages[i].id == message_id) {
            /* Latin-1 verbatim (the composer text is already Latin-1, like the
               optimistic echo); the bubble re-wraps on the next paint. */
            tg_gui_message *m = &gui->state->messages[i];

            /* the line that says where it was forwarded from stays */
            if (strcmp(m->text + m->fwd_len, text) != 0) {
                tg_gui_driver_copy(m->text + m->fwd_len,
                                   sizeof(m->text) - m->fwd_len, text);
                /* a photo given a caption shows it, one that lost its own
                   does not show the label in its place */
                m->photo_only = m->has_photo && !m->photo_is_link &&
                                strcmp(text, TG_STR(MSG_S_LBL_PHOTO)) == 0;
                gui->state->msg_gen++;
            }
            return 1;
        }
    }
    return 0;
}

#if defined(TG_GUI_DEVICES_APART)
void tg_gui_driver_set_above(tg_gui_chat_driver *gui,
                             unsigned long message_id, int above)
{
    int i;

    for (i = 0; gui->state != 0 && i < gui->state->message_count; ++i) {
        tg_gui_message *m = &gui->state->messages[i];

        if (m->id == message_id && m->above != (above != 0)) {
            m->above = above != 0;
            gui->state->msg_gen++;
        }
    }
}
#endif

int tg_gui_driver_mark_edited(tg_gui_chat_driver *gui,
                              unsigned long message_id)
{
    int i;

    if (gui == 0 || gui->state == 0 || message_id == 0UL) {
        return 0;
    }
    for (i = 0; i < gui->state->message_count; ++i) {
        tg_gui_message *m = &gui->state->messages[i];

        if (m->id == message_id) {
            if (m->edited) {
                return 0;
            }
            m->edited = 1U;
            tg_gui_driver_compose_time(m);
            gui->state->msg_gen++;
            return 1;
        }
    }
    return 0;
}

int tg_gui_driver_update_text_utf8(tg_gui_chat_driver *gui,
                                   unsigned long message_id,
                                   const char *text)
{
    static char latin1[TG_GUI_MSG_TEXT_MAX];

    if (text == 0) {
        return 0;
    }
    tg_gui_driver_copy_latin1(latin1, sizeof(latin1), text);
    return tg_gui_driver_update_text(gui, message_id, latin1);
}

void tg_gui_driver_set_pending_webpage(tg_gui_chat_driver *gui,
                                       unsigned long message_id,
                                       unsigned long id_hi,
                                       unsigned long id_lo)
{
    int i;

    if (gui == 0 || gui->state == 0 || message_id == 0UL) {
        return;
    }
    for (i = 0; i < gui->state->message_count; ++i) {
        tg_gui_message *m = &gui->state->messages[i];

        if (m->id == message_id) {
            m->pending_webpage_hi = id_hi;
            m->pending_webpage_lo = id_lo;
            return;
        }
    }
}

void tg_gui_driver_set_page_picture(tg_gui_chat_driver *gui,
                                    unsigned long message_id,
                                    const tg_mtproto_photo_meta *photo,
                                    int photo_ready, int is_link, int instant,
                                    int film, unsigned long secs)
{
    int i;

    for (i = 0; gui->state != 0 && message_id != 0UL &&
                i < gui->state->message_count; ++i) {
        tg_gui_message *m = &gui->state->messages[i];

        if (m->id != message_id) {
            continue;
        }
        m->has_photo = photo->has_photo;
        m->photo_ready = photo->has_photo && photo_ready;
        m->photo_only = 0;
        m->photo_is_link = photo->has_photo ? is_link : 0;
#if defined(TG_GUI_DEVICES_APART)
        m->instant = instant;
        m->page_film = (unsigned char)film;
        m->page_secs = secs;
#else
        (void)instant;
        (void)film;
        (void)secs;
#endif
        m->photo_id_hi = photo->has_photo ? photo->id_hi : 0UL;
        m->photo_id_lo = photo->has_photo ? photo->id_lo : 0UL;
        m->photo_width = photo->has_photo ? photo->width : 0UL;
        m->photo_height = photo->has_photo ? photo->height : 0UL;
        gui->state->msg_gen++;
        return;
    }
}

int tg_gui_driver_apply_webpage(tg_gui_chat_driver *gui,
                                const tg_mtproto_web_page *page,
                                int photo_ready)
{
    static char text[TG_GUI_MSG_TEXT_MAX];
    char wire[TG_MTPROTO_WEBPAGE_SUFFIX_MAX];
    char suffix[TG_MTPROTO_WEBPAGE_SUFFIX_MAX];
    unsigned long n;
    int dirty;
    int shows_url;
    int i;

    if (gui == 0 || gui->state == 0 || page == 0 || page->pending ||
        (page->id_hi == 0UL && page->id_lo == 0UL)) {
        return 0;
    }
    dirty = 0;
    for (i = 0; i < gui->state->message_count; ++i) {
        tg_gui_message *m = &gui->state->messages[i];

        if (m->pending_webpage_hi != page->id_hi ||
            m->pending_webpage_lo != page->id_lo) {
            continue;
        }
        tg_gui_driver_copy(text, sizeof(text), m->text);
        n = (unsigned long)strlen(text);
        /* The same lines the history gives this message when read again:
           the label, and the address when the text does not show it. */
        shows_url = tg_mtproto_web_page_suffix(page, text, sizeof(text) - n,
                                               wire, sizeof(wire));
        tg_gui_driver_copy_latin1(suffix, sizeof(suffix), wire);
        if (suffix[0] != '\0' && n + 1UL < sizeof(text)) {
            if (n != 0UL) text[n++] = '\n';
            tg_gui_driver_copy(text + n, sizeof(text) - n, suffix);
            (void)tg_gui_driver_update_text(gui, m->id, text);
        }
        m->pending_webpage_hi = 0UL;
        m->pending_webpage_lo = 0UL;
        m->has_photo = page->photo.has_photo;
        m->photo_ready = photo_ready;
        m->photo_only = 0;
        m->photo_is_link = shows_url && page->photo.has_photo &&
                           page->opens_link;
#if defined(TG_GUI_DEVICES_APART)
        m->instant = page->instant;
        m->page_film = (unsigned char)page->film;
        m->page_secs = page->film_secs;
#endif
        m->photo_id_hi = page->photo.id_hi;
        m->photo_id_lo = page->photo.id_lo;
        m->photo_width = page->photo.width;
        m->photo_height = page->photo.height;
        gui->state->msg_gen++;
        dirty = 1;
    }
    return dirty;
}

int tg_gui_driver_remove_by_id(tg_gui_chat_driver *gui, unsigned long message_id)
{
    int i;
    int j;

    if (gui == 0 || gui->state == 0 || message_id == 0UL) {
        return 0;
    }
    for (i = 0; i < gui->state->message_count; ++i) {
        if (gui->state->messages[i].id == message_id) {
            for (j = i + 1; j < gui->state->message_count; ++j) {
                gui->state->messages[j - 1] = gui->state->messages[j];
            }
            gui->state->message_count -= 1;
            gui->state->msg_gen++;
            /* The highlighted row is an index: keep it on its message, or
               drop it with this one. A reply to this message has nothing
               left to quote. (An open context menu follows its message by
               id on its own.) */
            if (gui->state->selected_msg == i) {
                gui->state->selected_msg = -1;
            } else if (gui->state->selected_msg > i) {
                gui->state->selected_msg -= 1;
            }
            if (gui->state->reply_to_id == message_id) {
                gui->state->reply_to_id = 0UL;
                gui->state->reply_sender[0] = '\0';
                gui->state->reply_snippet[0] = '\0';
            }
            return 1;
        }
    }
    return 0;
}

int tg_gui_driver_mark_photo_ready(tg_gui_chat_driver *gui,
                                   unsigned long photo_id_hi,
                                   unsigned long photo_id_lo)
{
    int i;
    int changed;

    if (gui == 0 || gui->state == 0 ||
        (photo_id_hi == 0UL && photo_id_lo == 0UL)) {
        return 0;
    }
    changed = 0;
    for (i = 0; i < gui->state->message_count; ++i) {
        tg_gui_message *message;

        message = &gui->state->messages[i];
        if (message->has_photo && !message->photo_ready &&
            message->photo_id_hi == photo_id_hi &&
            message->photo_id_lo == photo_id_lo) {
            message->photo_ready = 1;
            changed = 1;
        }
    }
    if (changed) {
        gui->state->msg_gen++;
    }
    return changed;
}

/* One letter for an avatar: past blanks and emoji pairs, a Cyrillic pair
   (1.0) by the first letter of its Latin spelling, upper case; `none`
   when the name has no letter to give. */
static char tg_gui_driver_initial1(const char *name, char none)
{
    unsigned long len = name != 0 ? (unsigned long)strlen(name) : 0UL;
    unsigned long i = 0UL;
    char c = none;

    while (i < len) {
        unsigned long pair;

        if (name[i] == ' ' || name[i] == '\t') {
            ++i;
        } else if (tg_gui_emoji_pair_at(name, len, i, &pair)) {
            if (tg_gui_cyr_codepoint(pair) != 0UL &&
                tg_gui_session_emoji_text(pair)[0] != '\0') {
                c = tg_gui_session_emoji_text(pair)[0];
                break;
            }
            i += 2UL; /* an emoji: the next letter */
        } else if (TG_GUI_PAIR_PREFIX(name[i])) {
            ++i; /* a pair cut short */
        } else {
            c = name[i];
            break;
        }
    }
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    return c;
}

/* Derives 1-2 uppercase initials from a display name, as the official
   clients do: the first letter of the first word and of the last one, past
   signs and emoji. "Mario Rossi" -> "MR", "The Amiga Club" -> "TC", "Anna"
   -> "A", "" -> "?". */
void tg_gui_driver_initials(char *dest, unsigned long size,
                                   const char *name)
{
    unsigned long len = name != 0 ? (unsigned long)strlen(name) : 0UL;
    unsigned long out = 0UL;
    unsigned long i;
    int in_word = 0;

    if (dest == 0 || size == 0UL) {
        return;
    }
    for (i = 0UL; i < len; ++i) {
        unsigned char c = (unsigned char)name[i];
        unsigned long pair;

        if (c == ' ' || c == '\t') {
            in_word = 0;
            continue;
        }
        if (tg_gui_emoji_pair_at(name, len, i, &pair)) {
            ++i;
            if (tg_gui_cyr_codepoint(pair) == 0UL) {
                continue; /* an emoji: the word's letter is after it */
            }
            c = (unsigned char)tg_gui_session_emoji_text(pair)[0];
        }
        if (in_word || !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                         (c >= 'a' && c <= 'z') || c >= 0xc0U)) {
            continue;
        }
        in_word = 1;
        if (c >= 'a' && c <= 'z') {
            c = (unsigned char)(c - 'a' + 'A');
        } else if (c >= 0xe0U && c != 0xf7U && c != 0xffU) {
            c = (unsigned char)(c - 0x20U); /* the same of Latin-1 */
        }
        if (out == 2UL) {
            dest[1] = (char)c; /* a later word: the last one stays */
        } else if (out + 1UL < size) {
            dest[out++] = (char)c;
        }
    }
    if (out == 0UL && size > 1UL) { /* signs only: the first of them */
        dest[out++] = tg_gui_driver_initial1(name, '?');
    }
    dest[out] = '\0';
}

void tg_gui_driver_text_from_utf8(char *dest, unsigned long size,
                                  const char *utf8)
{
    tg_gui_driver_copy_latin1(dest, size, utf8);
}

/* A draft on the one line a chat row has for it: line breaks and tabs
   become spaces, the cut never splits an emoji pair. */
static void tg_gui_driver_draft_preview(char *dest, unsigned long size,
                                        const char *draft)
{
    unsigned long i = 0UL;
    unsigned long o = 0UL;

    if (dest == 0 || size == 0UL) {
        return;
    }
    while (draft != 0 && draft[i] != '\0' && o + 1UL < size) {
        unsigned char c = (unsigned char)draft[i];
        unsigned long emoji;

        if (TG_GUI_PAIR_PREFIX(c) && draft[i + 1UL] != '\0' &&
            tg_gui_emoji_pair_at(draft, i + 2UL, i, &emoji)) {
            if (o + 2UL >= size) {
                break;
            }
            dest[o++] = draft[i++];
            dest[o++] = draft[i++];
            continue;
        }
        dest[o++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : (char)c;
        ++i;
    }
    dest[o] = '\0';
}

/* A row's second line and its time from the newest message of what the
   row stands for (a chat, a forum's topic): "Anna: the text" in one line,
   "You: " before one's own, a service line as it is; the time is HH:MM
   today and the date otherwise. */
static void tg_gui_driver_row_preview(const tg_gui_state *state,
                                      tg_gui_chat *row,
                                      const tg_chat_message_row *m)
{
    char line[TG_GUI_TEXT_MAX];
    char who[TG_GUI_NAME_MAX];
    unsigned long i;

    row->preview[0] = '\0';
    row->time[0] = '\0';
    if (m == 0 || m->text == 0) {
        return;
    }
    who[0] = '\0';
    if (m->is_service) {
        who[0] = '\0';
    } else if (m->is_out) {
        sprintf(who, "%.40s", TG_STR(MSG_S_YOU));
    } else if (m->sender != 0) {
        tg_gui_driver_copy_latin1(who, sizeof(who), m->sender);
        tg_gui_strip_markers(who, sizeof(who), who);
    }
    tg_gui_driver_copy_latin1(line, sizeof(line), m->text);
    if (who[0] != '\0') {
        char joined[TG_GUI_TEXT_MAX];
        unsigned long j;

        sprintf(joined, "%.40s: ", who);
        i = (unsigned long)strlen(joined);
        for (j = 0UL; line[j] != '\0' && i + 1UL < sizeof(joined); ++j) {
            joined[i++] = line[j];
        }
        joined[i] = '\0';
        tg_gui_strip_to_line(row->preview, sizeof(row->preview), joined);
    } else {
        tg_gui_strip_to_line(row->preview, sizeof(row->preview), line);
    }
    for (i = 0UL; row->preview[i] != '\0'; ++i) {
        if (row->preview[i] == '\n' || row->preview[i] == '\r' ||
            row->preview[i] == '\t') {
            row->preview[i] = ' ';
        }
    }
    if (m->has_time) {
        time_t when = (time_t)m->local_epoch;
        struct tm *parts = gmtime(&when);
        unsigned long day = m->local_epoch / TG_GUI_DAY_SECONDS + 1UL;

        if (parts != 0) {
            if (state != 0 && state->today != 0UL && day == state->today) {
                sprintf(row->time, "%02d:%02d", parts->tm_hour % 24,
                        parts->tm_min % 60);
            } else {
                sprintf(row->time, "%02d/%02d", parts->tm_mday % 32,
                        (parts->tm_mon + 1) % 13);
            }
        }
    }
}

/* The newest message of a chat's row, asked of the session: 1 when the row
   has one now. A row that holds a draft keeps it. */
static int tg_gui_driver_chat_last(const tg_gui_chat_driver *gui,
                                   const tg_gui_state *state,
                                   tg_gui_chat *chat)
{
    tg_chat_message_row last;
    int known;

    if (gui->last_row == 0 || chat->draft || chat->index == 0UL ||
        chat->index == TG_GUI_ARCHIVE_MORE_INDEX ||
        TG_GUI_IS_COMMUNITY_PEER_ROW(chat->index) ||
        (TG_GUI_IS_COMMUNITY_ROW(chat->index) && chat->lead_hi == 0UL &&
         chat->lead_lo == 0UL)) {
        return 0;
    }
    memset(&last, 0, sizeof(last));
    known = chat->index == TG_GUI_SAVED_PEER_INDEX
                ? gui->last_row(1, 0UL, 0UL, &last)
            : TG_GUI_IS_COMMUNITY_ROW(chat->index)
                /* a community: the last message of its newest chat */
                ? gui->last_row(chat->lead_is_user, chat->lead_hi,
                                chat->lead_lo, &last)
                : gui->last_row(chat->is_group ? 0 : 1, chat->peer_id_hi,
                                chat->peer_id_lo, &last);
    if (!known || last.text == 0 || last.text[0] == '\0') {
        chat->preview[0] = '\0';
        chat->time[0] = '\0';
        return 0;
    }
    tg_gui_driver_row_preview(state, chat, &last);
    return 1;
}

int tg_gui_driver_refresh_previews(tg_gui_chat_driver *gui)
{
    tg_gui_state *state;
    int changed = 0;
    int k;

    if (gui == 0 || gui->state == 0 || gui->last_row == 0) {
        return 0;
    }
    state = gui->state;
    if (state->in_search || state->in_filter || state->forward_pick_active ||
        state->topic_view) {
        return 0;
    }
    for (k = 0; k < state->chat_count; ++k) {
        tg_gui_chat *chat = &state->chats[k];
        char was[TG_GUI_TEXT_MAX];
        char was_time[TG_GUI_TIME_MAX];

        if (chat->draft || chat->index == 0UL ||
            chat->index == TG_GUI_ARCHIVE_MORE_INDEX ||
            TG_GUI_IS_COMMUNITY_PEER_ROW(chat->index)) {
            continue;
        }
        memcpy(was, chat->preview, sizeof(was));
        memcpy(was_time, chat->time, sizeof(was_time));
        (void)tg_gui_driver_chat_last(gui, state, chat);
        if (strcmp(was, chat->preview) != 0 ||
            strcmp(was_time, chat->time) != 0) {
            changed = 1;
        }
    }
    return changed;
}

static void tg_gui_driver_on_chat_list_changed(void *ctx,
                                               const tg_chat_list_row *rows,
                                               int count)
{
    tg_gui_chat_driver *gui;
    tg_gui_state *state;
    int i;
    int n;

    gui = (tg_gui_chat_driver *)ctx;
    if (gui == 0 || gui->state == 0 || rows == 0) {
        return;
    }
    state = gui->state;
    n = count;
    if (state->ctx_chat > 0) {
        state->ctx_visible = 0; /* the row indices are about to change */
        state->ctx_chat = 0;
    }
    if (n > TG_GUI_MAX_CHATS) {
        n = TG_GUI_MAX_CHATS;
    }
    state->chat_count = 0;
    state->selected_chat = 0;
    state->topic_view = 0; /* the chats, not a forum's topics */
    for (i = 0; i < n; ++i) {
        tg_gui_chat *chat;
        char display[TG_GUI_NAME_MAX];

        chat = &state->chats[state->chat_count];
        memset(chat, 0, sizeof(*chat));
        /* The display name keeps the "@" for username-only chats; the peer
           cache has no last-message preview, so preview/time stay empty. */
        if (rows[i].name_is_username && rows[i].name[0] != '\0') {
            display[0] = '@';
            tg_gui_driver_copy(display + 1, sizeof(display) - 1U, rows[i].name);
        } else {
            tg_gui_driver_copy(display, sizeof(display), rows[i].name);
        }
        tg_gui_driver_copy_latin1(chat->name, sizeof(chat->name), display);
        if (chat->name[0] == '\0' && rows[i].is_user &&
            (!TG_GUI_IS_NOT_A_CHAT_ROW(rows[i].index) ||
             TG_GUI_IS_ARCHIVE_EXTRA_ROW(rows[i].index))) {
            /* a person with no name and no username: an account deleted */
            tg_gui_driver_copy(chat->name, sizeof(chat->name),
                               TG_STR(MSG_G_DELETED_ACCOUNT));
        }
        tg_gui_driver_initials(chat->initials, sizeof(chat->initials),
                               chat->name);
        if (rows[i].index == TG_GUI_ARCHIVE_MORE_INDEX) {
            /* not a chat: the mark of the rows that go further */
            chat->initials[0] = '>';
            chat->initials[1] = '\0';
        }
        chat->avatar_color = tg_gui_driver_color_for(chat->name);
        chat->unread = (rows[i].unread > 0UL) ? (int)rows[i].unread : 0;
        chat->index = rows[i].index;
        chat->peer_id_hi = rows[i].peer_id_hi;
        chat->peer_id_lo = rows[i].peer_id_lo;
        /* a search result's picture must not stay on a row that is a chat
           again (Saved Messages has no peer id of its own) */
        chat->avatar_hi = 0UL;
        chat->avatar_lo = 0UL;
        chat->is_group = !rows[i].is_user;
        chat->lead_is_user = rows[i].lead_is_user;
        chat->lead_hi = rows[i].lead_hi;
        chat->lead_lo = rows[i].lead_lo;
        chat->is_bot = rows[i].is_bot;
        chat->kind = rows[i].kind;
        chat->flash = 0;
        chat->pinned = rows[i].pinned ? 1 : 0;
        chat->unread_mark = rows[i].unread_mark ? 1 : 0;
        chat->muted = rows[i].muted ? 1 : 0;
        /* Saved Messages asks as user 0 0: the session knows it so. */
        if (gui->draft_text != 0) {
            const char *draft =
                rows[i].index == TG_GUI_SAVED_PEER_INDEX
                    ? gui->draft_text(1, 0UL, 0UL)
                    : gui->draft_text(rows[i].is_user ? 1 : 0,
                                      rows[i].peer_id_hi, rows[i].peer_id_lo);

            if (draft != 0 && draft[0] != '\0') {
                tg_gui_driver_draft_preview(chat->preview,
                                            sizeof(chat->preview), draft);
                chat->draft = chat->preview[0] != '\0';
            }
        }
        /* ...and the chat's newest message otherwise, when it is known. */
        (void)tg_gui_driver_chat_last(gui, state, chat);
        if (TG_GUI_IS_COMMUNITY_PEER_ROW(rows[i].index)) {
            /* a community's chat the list does not hold */
            tg_gui_driver_copy(chat->preview, sizeof(chat->preview),
                               TG_STR(MSG_G_NOT_A_MEMBER));
        }
        if (rows[i].is_current) {
            state->selected_chat = state->chat_count;
        }
        state->chat_count += 1;
    }
}

/* Keep at least 62 of the 95 display bytes for the message, after ": ". The
   cap is in Latin-1 bytes, with two-byte emoji kept whole. */
#define TG_GUI_NOTIFY_SENDER_MAX 31UL

static void tg_gui_driver_notify_text(tg_gui_state *state,
                                       const tg_chat_notify_entry *entry)
{
    char name[TG_GUI_NAME_MAX];
    unsigned long length;
    unsigned long keep;
    unsigned long prefix;

    prefix = 0UL;
    if (entry->is_chat && entry->sender_name[0] != '\0') {
        tg_gui_driver_copy_latin1(name, sizeof(name), entry->sender_name);
        length = (unsigned long)strlen(name);
        keep = length;
        if (keep > TG_GUI_NOTIFY_SENDER_MAX) {
            keep = TG_GUI_NOTIFY_SENDER_MAX;
            if (tg_gui_emoji_pair_at(name, length, keep - 1UL, 0)) {
                --keep;
            }
        }
        if (keep > 0UL) {
            memcpy(state->notify_last_text, name, keep);
            state->notify_last_text[keep] = ':';
            state->notify_last_text[keep + 1UL] = ' ';
            prefix = keep + 2UL;
        }
    }
    tg_gui_driver_copy_latin1(state->notify_last_text + prefix,
                              sizeof(state->notify_last_text) - prefix,
                              entry->text);
    /* no marks, and what is hidden in the chat is hidden here as well */
    tg_gui_strip_to_line(state->notify_last_text + prefix,
                         sizeof(state->notify_last_text) - prefix,
                         state->notify_last_text + prefix);
}

/* News that is not being read, told: counted for the title, and, unless
   its chat is muted, for the chime and the pop-up, under the chat's name.
   Muted news still count in the title and on the row. Only mute_until or
   local mute hides the pop-up; Telegram's per-chat silent setting silences
   the chime alone. */
static void tg_gui_driver_notify_tell(tg_gui_state *state,
                                      const tg_chat_notify_entry *entry,
                                      const char *name,
                                      unsigned long server_now)
{
    tg_mtproto_peer_notify_settings settings;
    tg_gui_notify_override value;
    time_t now;

    tg_gui_notify_count(state, entry->peer_id_hi, entry->peer_id_lo);
    tg_mtproto_peer_notify_get(entry->peer_constructor, entry->peer_id_hi,
                               entry->peer_id_lo, &settings);
#if defined(TG_GUI_DEVICES_APART)
    if (entry->peer_constructor == TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR) {
        /* the topic's own mute, if it has one, in the place of the chat's */
        (void)tg_mtproto_topic_mute(entry->peer_id_hi, entry->peer_id_lo,
                                    entry->topic_id != 0UL
                                        ? entry->topic_id
                                        : TG_MTPROTO_TOPIC_GENERAL,
                                    &settings.mute_until);
    }
#endif
    tg_gui_notify_override_get(state->notify_override_path,
                               entry->peer_id_hi, entry->peer_id_lo, &value);
    if ((settings.mute_until > server_now &&
         /* asked to ring here: only a mute of its own silences it */
         (value.choice != TG_GUI_NOTIFY_RING || (settings.own & 1U) != 0U)) ||
        value.choice == TG_GUI_NOTIFY_MUTE) {
        return;
    }
    now = time(0);
    tg_gui_notify_ring_note(state, entry->peer_constructor,
                            entry->peer_id_hi, entry->peer_id_lo,
                            entry->silent, entry->is_out,
                            now == (time_t)-1 ? 0UL : (unsigned long)now);
    state->notify_last_peer_hi = entry->peer_id_hi;
    state->notify_last_peer_lo = entry->peer_id_lo;
    tg_gui_driver_copy(state->notify_last_name,
                       sizeof(state->notify_last_name), name);
    tg_gui_driver_notify_text(state, entry);
    state->notify_seq += 1UL;
}

/* The topic a message of a forum is in: General when it names none. */
static unsigned long tg_gui_driver_entry_topic(
    const tg_chat_notify_entry *entry)
{
    return entry->topic_id != 0UL ? entry->topic_id
                                  : TG_MTPROTO_TOPIC_GENERAL;
}

/* A cross-chat notification: find the sidebar row whose peer id matches and
   bump its unread badge + flag it to blink. Peer ids in one cache are unique
   per chat, so the id alone disambiguates. The currently open chat does not
   flash (you are already reading it). A chat with no row on show (the
   folder leaves it out) is counted by the session for when its row is back.
   A forum is read one topic at a time: a message in another of its topics
   is news like any other chat's. While its topics stand in the sidebar the
   topic's row takes the count (and the list is read again soon, for the
   row's newest message), and the other chats, which have no row on show,
   are counted by the session for when the chat list comes back. */
static void tg_gui_driver_notify_at(void *ctx,
                                     const tg_chat_notify_entry *entry,
                                     unsigned long server_now)
{
    tg_gui_chat_driver *gui;
    tg_gui_state *state;
    int i;

    gui = (tg_gui_chat_driver *)ctx;
    if (gui == 0 || gui->state == 0 || entry == 0) {
        return;
    }
    state = gui->state;
    if (entry->is_out) {
        return;
    }
    /* While the search picker is up, state->chats[] holds transient search
       results (peer id 0), not the real sidebar -- nothing to badge here. */
    if (state->in_search) {
        return;
    }
    if (tg_gui_topics_listed(state)) {
        char name[TG_GUI_NAME_MAX];

        if (state->open_chat_valid &&
            state->open_chat.peer_id_hi == entry->peer_id_hi &&
            state->open_chat.peer_id_lo == entry->peer_id_lo) {
            unsigned long topic = tg_gui_driver_entry_topic(entry);
            int reading = topic == state->topic_open;

            if (reading && !state->notify_away) {
                return; /* it is in the transcript */
            }
            if (!reading) {
                for (i = 1; i < state->chat_count; ++i) {
                    if (state->chats[i].index == topic) {
                        state->chats[i].unread += 1;
                        state->chats[i].flash = 1;
                        break;
                    }
                }
                state->topics_stale = 1;
            }
            tg_gui_driver_notify_tell(state, entry, state->open_chat.name,
                                      server_now);
            return;
        }
        name[0] = '\0';
        if (gui->offlist_news != 0 &&
            gui->offlist_news(entry, name, sizeof(name))) {
            tg_gui_driver_notify_tell(state, entry, name, server_now);
        }
        return;
    }
    for (i = 0; i < state->chat_count; ++i) {
        tg_gui_chat *chat;

        chat = &state->chats[i];
        if (chat->peer_id_hi == entry->peer_id_hi &&
            chat->peer_id_lo == entry->peer_id_lo) {
            /* Only count/flash what you are NOT reading: the open chat's incoming
               messages are already shown in the transcript, so its badge must not
               grow while you look at it (in a forum, the open topic's). With
               the window behind or parked the open chat is not in front of
               you either: its news count for the title and the pop-up, still
               without a badge on the row. */
            int reading = i == state->selected_chat &&
                          !(state->forum_open &&
                            tg_gui_driver_entry_topic(entry) !=
                                state->topic_open);

            if (!reading || state->notify_away) {
                if (!reading) {
                    chat->unread += 1;
                    chat->flash = 1;
                }
                tg_gui_driver_notify_tell(state, entry, chat->name,
                                          server_now);
            }
            return;
        }
    }
    if (gui->offlist_news != 0) {
        char name[TG_GUI_NAME_MAX];

        /* The open chat may be one the folder leaves out. */
        if (state->open_chat_valid &&
            state->open_chat.peer_id_hi == entry->peer_id_hi &&
            state->open_chat.peer_id_lo == entry->peer_id_lo &&
            !(state->forum_open &&
              tg_gui_driver_entry_topic(entry) != state->topic_open)) {
            if (state->notify_away) {
                tg_gui_driver_notify_tell(state, entry, state->open_chat.name,
                                          server_now);
            }
            return;
        }
        name[0] = '\0';
        if (gui->offlist_news(entry, name, sizeof(name))) {
            tg_gui_driver_notify_tell(state, entry, name, server_now);
        }
    }
}

static void tg_gui_driver_on_notification(void *ctx,
                                          const tg_chat_notify_entry *entry)
{
    tg_gui_driver_notify_at(ctx, entry, tg_gui_session_server_time());
}

void tg_gui_chat_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                             tg_chat_driver *chat_driver)
{
    if (gui == 0 || chat_driver == 0) {
        return;
    }
    gui->state = state;
    gui->prepend_at = -1; /* append by default; load-older flips it transiently */
    gui->prepend_allow_drop = 0;
    gui->draft_text = 0;
    gui->offlist_news = 0;
    gui->last_row = 0;
    chat_driver->ctx = gui;
    chat_driver->on_message = tg_gui_driver_on_message;
    chat_driver->on_chat_list_changed = tg_gui_driver_on_chat_list_changed;
    chat_driver->on_notification = tg_gui_driver_on_notification;
}

/* --- message search hits ------------------------------------------------ */

/* One search hit per row, newest first in the sidebar: the fetch hands rows
   oldest first, so each lands on top and pushes the rest down (the oldest
   falls off a full list). A later page of hits (prepend_at >= 0) goes under
   the rows already listed, from that row on, and stops at a full list. */
static void tg_gui_search_driver_on_message(void *ctx,
                                            const tg_chat_message_row *row)
{
    tg_gui_chat_driver *gui;
    tg_gui_state *state;
    tg_gui_chat *hit;
    const char *who;
    char line[TG_GUI_TEXT_MAX];
    unsigned long i;
    int base;
    int k;

    gui = (tg_gui_chat_driver *)ctx;
    if (gui == 0 || gui->state == 0 || row == 0 || row->id == 0UL ||
        row->is_service) {
        return;
    }
    state = gui->state;
    if (state->chat_count < 0) {
        state->chat_count = 0;
    }
    base = (gui->prepend_at > 0 && gui->prepend_at <= state->chat_count)
               ? gui->prepend_at : 0;
    if (state->chat_count >= TG_GUI_MAX_CHATS) {
        if (base > 0) {
            return; /* no room under the hits already listed */
        }
        state->chat_count = TG_GUI_MAX_CHATS - 1;
    }
    for (k = state->chat_count; k > base; --k) {
        state->chats[k] = state->chats[k - 1];
    }
    state->chat_count += 1;
    hit = &state->chats[base];
    memset(hit, 0, sizeof(*hit));
    if (row->is_out) {
        who = (row->own_label != 0) ? row->own_label : "";
    } else if (row->sender != 0) {
        who = row->sender;
    } else if (!row->is_group && row->peer_label != 0) {
        who = row->peer_label;
    } else {
        who = "";
    }
    tg_gui_driver_copy_latin1(hit->name, sizeof(hit->name), who);
    tg_gui_strip_markers(hit->name, sizeof(hit->name), hit->name);
    tg_gui_driver_copy_latin1(line, sizeof(line), row->text);
    tg_gui_strip_to_line(hit->preview, sizeof(hit->preview), line);
    for (i = 0UL; hit->preview[i] != '\0'; ++i) {
        if (hit->preview[i] == '\n' || hit->preview[i] == '\r' ||
            hit->preview[i] == '\t') {
            hit->preview[i] = ' ';
        }
    }
    if (row->has_time) {
        time_t when = (time_t)row->local_epoch;
        struct tm *parts = gmtime(&when);
        unsigned long day = row->local_epoch / TG_GUI_DAY_SECONDS + 1UL;

#if defined(TG_GUI_DEVICES_APART)
        hit->day = day;
#endif
        if (parts != 0) {
            if (state->today != 0UL && day == state->today) {
                sprintf(hit->time, "%02d:%02d", parts->tm_hour % 24,
                        parts->tm_min % 60);
            } else {
                sprintf(hit->time, "%02d/%02d", parts->tm_mday % 32,
                        (parts->tm_mon + 1) % 13);
            }
        }
    }
    hit->initials[0] = tg_gui_driver_initial1(hit->name, '?');
    hit->initials[1] = '\0';
    hit->avatar_color = tg_gui_driver_color_for(who);
    hit->index = row->id; /* a message id here, never a peer */
    if (row->has_photo) {
        hit->lead_hi = row->photo_id_hi;
        hit->lead_lo = row->photo_id_lo;
    }
}

/* --- topics of a forum (0.5) -------------------------------------------- */

int tg_gui_driver_topic_color(unsigned long rgb)
{
    /* Telegram's topic colours and the tint each takes: blue, yellow,
       violet, green, rose, red -> blue, amber, purple, teal, pink, coral. */
    static const unsigned long topic_rgb[6] = {
        0x6fb9f0UL, 0xffd67eUL, 0xcb86dbUL, 0x8eee98UL, 0xff93b2UL, 0xfb6f5fUL
    };
    static const int tint[6] = { 5, 4, 2, 0, 3, 1 };
    unsigned long best = 0xffffffffUL;
    int pick = 5;
    int k;

    for (k = 0; k < 6; ++k) {
        long dr = (long)((rgb >> 16) & 0xffUL) -
                  (long)((topic_rgb[k] >> 16) & 0xffUL);
        long dg = (long)((rgb >> 8) & 0xffUL) -
                  (long)((topic_rgb[k] >> 8) & 0xffUL);
        long db = (long)(rgb & 0xffUL) - (long)(topic_rgb[k] & 0xffUL);
        unsigned long d = (unsigned long)(dr * dr + dg * dg + db * db);

        if (d < best) {
            best = d;
            pick = tint[k];
        }
    }
    return pick % TG_GUI_AVATAR_COLORS;
}

void tg_gui_driver_show_topics(tg_gui_state *state,
                               const tg_chat_topic_row *rows, int count)
{
    tg_gui_chat *row;
    int k;

    if (state == 0) {
        return;
    }
    if (state->ctx_chat > 0) {
        state->ctx_visible = 0; /* the row indices are about to change */
        state->ctx_chat = 0;
    }
    state->chat_count = 0;
    state->topic_view = 1;
    row = &state->chats[state->chat_count++];
    memset(row, 0, sizeof(*row));
    sprintf(row->name, "%.31s", TG_STR(MSG_S_ALL_CHATS));
    sprintf(row->preview, "%.47s", TG_STR(MSG_S_BACK_TO_LIST));
    row->initials[0] = '<';
    row->index = TG_GUI_TOPIC_BACK_INDEX;
    for (k = 0; rows != 0 && k < count && state->chat_count < TG_GUI_MAX_CHATS;
         ++k) {
        const tg_chat_topic_row *t = &rows[k];
        const tg_chat_message_row *m = &t->last;

        row = &state->chats[state->chat_count++];
        memset(row, 0, sizeof(*row));
        tg_gui_driver_copy_latin1(row->name, sizeof(row->name),
                                  t->title != 0 ? t->title : "");
        tg_gui_strip_markers(row->name, sizeof(row->name), row->name);
        if (row->name[0] == '\0') {
            tg_locale_format(row->name, sizeof(row->name),
                             TG_STR(MSG_S_TOPIC_NUMBER), t->id % 1000000UL);
        }
        if (m->text != 0) {
            tg_gui_driver_row_preview(state, row, m);
        } else if (t->closed) {
            sprintf(row->preview, "%.47s", TG_STR(MSG_S_TOPIC_CLOSED));
        }
        /* A topic that holds a draft shows it, as a chat's row does; the
           time stays the newest message's. */
        if (t->draft != 0 && t->draft[0] != '\0') {
            tg_gui_driver_draft_preview(row->preview, sizeof(row->preview),
                                        t->draft);
            row->draft = row->preview[0] != '\0';
        }
        {
            /* one letter, past an emoji (its two-byte pair) or a blank */
            row->initials[0] = tg_gui_driver_initial1(row->name, '#');
        }
        row->avatar_color = tg_gui_driver_topic_color(t->color);
        row->unread = (int)(t->unread > 9999UL ? 9999UL : t->unread);
        row->pinned = t->pinned;
#if defined(TG_GUI_DEVICES_APART)
        row->muted = t->muted ? 1 : 0;
#endif
        row->is_group = 1;
        row->index = t->id;
    }
}

void tg_gui_search_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                               tg_chat_driver *chat_driver)
{
    if (gui == 0 || chat_driver == 0) {
        return;
    }
    gui->state = state;
    gui->prepend_at = -1;
    gui->prepend_allow_drop = 0;
    chat_driver->ctx = gui;
    chat_driver->on_message = tg_gui_search_driver_on_message;
    chat_driver->on_chat_list_changed = 0;
    chat_driver->on_notification = 0;
}

#if defined(TG_GUI_DEVICES_APART)
/* The message as it is now, in the row it has. */
static void tg_gui_renew_driver_on_message(void *ctx,
                                           const tg_chat_message_row *row)
{
    tg_gui_chat_driver *gui = (tg_gui_chat_driver *)ctx;
    int at = row != 0 ? tg_gui_driver_index_of(gui, row->id) : -1;
    unsigned char picked;

    if (at < 0) {
        return;
    }
    picked = gui->state->messages[at].picked;
    tg_gui_driver_fill_row(gui->state, &gui->state->messages[at], row);
    gui->state->messages[at].picked = picked;
    gui->state->msg_gen++;
}

void tg_gui_renew_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                              tg_chat_driver *chat_driver)
{
    tg_gui_search_driver_bind(gui, state, chat_driver);
    chat_driver->on_message = tg_gui_renew_driver_on_message;
}
#endif

static void tg_gui_reply_driver_on_message(void *ctx,
                                           const tg_chat_message_row *row)
{
    static tg_gui_message target; /* only what a reply is filled from */
    tg_gui_chat_driver *gui = (tg_gui_chat_driver *)ctx;
    const char *who = "";

    if (gui == 0 || gui->state == 0 || row == 0 || row->id == 0UL) {
        return;
    }
    if (row->is_out) {
        who = row->own_label != 0 ? row->own_label : "";
    } else if (row->sender != 0) {
        who = row->sender;
    } else if (!row->is_group && row->peer_label != 0) {
        who = row->peer_label;
    }
    target.id = row->id;
    target.is_system = row->is_service;
#if defined(TG_GUI_DEVICES_APART)
    target.is_own = row->is_out;
    target.is_post = row->is_post ? 1U : 0U;
    target.from_id_hi = row->from_id_hi;
    target.from_id_lo = row->from_id_lo;
    target.from_user = row->from_user;
#endif
    tg_gui_driver_copy_latin1(target.sender, sizeof(target.sender), who);
    tg_gui_driver_copy_latin1(target.text, sizeof(target.text), row->text);
    tg_gui_driver_fill_pending_replies(gui->state, &target);
}

void tg_gui_reply_driver_bind(tg_gui_chat_driver *gui, tg_gui_state *state,
                              tg_chat_driver *chat_driver)
{
    tg_gui_search_driver_bind(gui, state, chat_driver);
    if (gui != 0 && chat_driver != 0) {
        chat_driver->on_message = tg_gui_reply_driver_on_message;
    }
}

int tg_gui_driver_index_of(const tg_gui_chat_driver *gui,
                           unsigned long message_id)
{
    int i;

    if (gui == 0 || gui->state == 0 || message_id == 0UL) {
        return -1;
    }
    for (i = 0; i < gui->state->message_count; ++i) {
        if (gui->state->messages[i].id == message_id) {
            return i;
        }
    }
    return -1;
}

/* --- self-test ---------------------------------------------------------- */

#if !defined(TG_NO_SELFTEST)


static void tg_gui_driver_emit(tg_chat_driver *driver, unsigned long epoch,
                               int has_time, int is_out, int is_group,
                               const char *peer_label, const char *own_label,
                               const char *sender, const char *text)
{
    tg_chat_message_row row;

    memset(&row, 0, sizeof(row)); /* id / reply_quote default to none */
    row.text = text;
    row.local_epoch = epoch;
    row.has_time = has_time;
    row.is_out = is_out;
    row.is_group = is_group;
    row.peer_label = peer_label;
    row.own_label = own_label;
    row.sender = sender;
    driver->on_message(driver->ctx, &row);
}

/* A line of the webpage self-test in the catalog's words: "[Link: " is
   built with MSG_S_W_LINK, which a translation changes ("[Lien: "). A ring
   of four, for the few lines one check compares at once. */
static const char *tg_gui_driver_link_text_in(const char *english,
                                              int latin1)
{
    static char ring[4][256];
    static int next;
    const char *at = strstr(english, "[Link: ");
    char *out = ring[next];

    next = (next + 1) % 4;
    if (at == 0) {
        return english;
    }
    sprintf(out, "%.*s[%.40s: %.180s", (int)(at - english), english,
            latin1 ? TG_STR(MSG_S_W_LINK) : TG_STR_U8(MSG_S_W_LINK), at + 7);
    return out;
}

/* as the window's message shows it (Latin-1), and as the parser hands it
   over (UTF-8) */
#define tg_gui_driver_link_text(e) tg_gui_driver_link_text_in((e), 1)
#define tg_gui_driver_link_text_u8(e) tg_gui_driver_link_text_in((e), 0)

static int tg_gui_driver_webpage_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    static tg_mtproto_message_text message;
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    tg_chat_message_row row;
    tg_mtproto_tl_writer w;
    tg_mtproto_tl_reader r;
    tg_mtproto_updates_summary sent;
    unsigned char wire[1024];
    unsigned char pending[256];
    unsigned long pending_len;
    unsigned long gen;
    unsigned long hi = 0x12345678UL;
    unsigned long lo = 0x87654321UL;
    int ok = 1;
    int pass;

#define W32(v) (ok = ok && tg_mtproto_tl_write_u32(&w, (v)) == TG_MTPROTO_TL_OK)
#define W64(h,l) (ok = ok && tg_mtproto_tl_write_u64(&w, (h), (l)) == TG_MTPROTO_TL_OK)
#define WSTR(s) (ok = ok && tg_mtproto_tl_write_bytes(&w, (const unsigned char *)(s), sizeof(s)-1UL) == TG_MTPROTO_TL_OK)
    memset(state, 0, sizeof(*state));
    tg_gui_chat_driver_bind(&gui, state, &driver);
    /* A received Message with webPagePending (including flags.0 url). */
    tg_mtproto_tl_writer_init(&w, pending, sizeof(pending));
    W32(0x9815cec8UL); W32(512UL); W32(0UL); W32(700UL);
    W32(0x59511722UL); W64(0UL, 99UL); W32(1700000000UL);
    WSTR("https://example.invalid/late"); W32(0xddf10c3bUL); W32(0UL);
    W32(0xb0d13e47UL); W32(1UL); W64(hi, lo);
    WSTR("https://example.invalid/late"); W32(1700000000UL);
    pending_len = w.length;
    tg_mtproto_tl_reader_init(&r, pending, pending_len);
    if (!ok || tg_mtproto_read_update_message_text(&r, &message, 0) !=
            TG_MTPROTO_TL_OK || message.pending_webpage_hi != hi ||
        message.pending_webpage_lo != lo) return 0;
    memset(&row, 0, sizeof(row));
    row.id = message.id;
    row.text = message.text;
    row.sender = "Test sender";
    row.reply_quote = "Test reply";
    row.pending_webpage_hi = message.pending_webpage_hi;
    row.pending_webpage_lo = message.pending_webpage_lo;
    driver.on_message(driver.ctx, &row);

    /* A short send response keeps the pending id for the optimistic echo. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    W32(512UL | 2UL); W32(701UL); W32(10UL); W32(1UL); W32(1700000000UL);
    W32(0xddf10c3bUL); W32(0UL); W32(0xb0d13e47UL); W32(0UL);
    W64(hi,lo); W32(1700000000UL);
    if (!ok || tg_mtproto_parse_updates_summary(0x9015e101UL, wire, w.length,
            &sent) != TG_MTPROTO_TL_OK || !sent.has_sent_message ||
        !sent.webpage.pending || sent.webpage.id_hi != hi || sent.webpage.id_lo != lo) return 0;
    tg_gui_driver_append_own(&gui, "Own link", "Me", "Own reply", sent.id);
    tg_gui_driver_set_pending_webpage(&gui, sent.id, sent.webpage.id_hi, sent.webpage.id_lo);

    /* Saved Messages uses rich Updates and may clear Message.out. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    W32(0x1cb5c415UL); W32(2UL); W32(0x4e90bfd6UL); W32(700UL); W64(0UL,1UL);
    W32(0x1f2b0afdUL);
    if (w.length + pending_len > sizeof(wire)) return 0;
    memcpy(wire + w.length, pending, pending_len); w.length += pending_len;
    W32(10UL); W32(1UL);
    if (!ok || tg_mtproto_parse_updates_summary(0x74ae4240UL, wire, w.length,
            &sent) != TG_MTPROTO_TL_OK || sent.id != 700UL ||
        !sent.webpage.pending || sent.webpage.id_hi != hi || sent.webpage.id_lo != lo) return 0;

    for (pass = 0; pass < 5; ++pass) {
        unsigned long page_hi = pass == 0 ? hi + 1UL : hi;

        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        if (pass >= 3) {
            /* Behind an unrelated update, exercising the envelope scan. */
            W32(0x74ae4240UL); W32(0x1cb5c415UL); W32(2UL);
            W32(0x1bfbd823UL); W32(0UL); /* updatePtsChanged + opaque field */
        } else W32(0x78d4dec1UL);
        W32(pass == 2 || pass == 4 ? 0x2f2ba99fUL : 0x7f891213UL);
        if (pass == 2 || pass == 4) W64(0UL, 99UL);
        W32(0xe89c45b2UL); W32(15UL | 16UL); W64(page_hi,lo);
        WSTR("https://example.invalid/late"); WSTR("example.invalid"); W32(0UL);
        WSTR("article"); WSTR("Test site"); WSTR("Late title");
        WSTR("First description.\nIgnored second paragraph.");
        /* Photo with a small JPEG size, through the existing photo parser. */
        W32(0xfb197a65UL); W32(0UL); W64(0UL,42UL); W64(0UL,43UL);
        WSTR("r"); W32(1700000000UL); W32(0x1cb5c415UL); W32(1UL);
        W32(0x75c78e60UL); WSTR("m"); W32(320UL); W32(200UL); W32(4096UL);
        W32(2UL); W32(12UL); W32(1UL); W32(1700000000UL);
        gen = state->msg_gen;
        if (!ok) return 0;
        if (pass <= 2) {
            /* Unknown high id, truncated photo, and wrong channel are inert. */
            unsigned long len = pass == 1 ? w.length - 24UL : w.length;
            if (tg_mtproto_test_webpage_update(&gui, wire, len, 0UL,0UL) ||
                state->msg_gen != gen || state->message_count != 2) return 0;
        } else {
            if (pass == 4) {
                tg_gui_driver_set_pending_webpage(&gui, 700UL, hi,lo);
                strcpy(state->messages[0].text, "Channel link");
            }
            if (!tg_mtproto_test_webpage_update(&gui, wire, w.length, 0UL,
                                                pass == 4 ? 99UL : 0UL) ||
                state->message_count != 2 || state->msg_gen == gen ||
                !strstr(state->messages[0].text, tg_gui_driver_link_text("\n[Link: Test site - Late title]\nFirst description.")) ||
                strstr(state->messages[0].text, "Ignored") ||
                strcmp(state->messages[0].sender, "Test sender") ||
                strcmp(state->messages[0].reply_text, "Test reply") ||
                !state->messages[0].has_photo || state->messages[0].photo_id_lo != 42UL ||
                /* An article's picture opens its link; the message that
                   shows the address itself (pass 3) does not get it twice. */
                !state->messages[0].photo_is_link ||
                (pass == 3 &&
                 strcmp(state->messages[0].text,
                        tg_gui_driver_link_text("https://example.invalid/late\n"
                        "[Link: Test site - Late title]\nFirst description.")) != 0) ||
                (pass == 4 &&
                 strcmp(state->messages[0].text,
                        tg_gui_driver_link_text("Channel link\n"
                        "[Link: Test site - Late title]\nFirst description.\n"
                        "https://example.invalid/late")) != 0) ||
                state->messages[0].photo_width != 320UL || state->inline_photos != 0 ||
                !state->messages[1].is_own || state->messages[1].read_state != TG_GUI_READ_SENT ||
                strcmp(state->messages[1].reply_text, "Own reply") ||
                !strstr(state->messages[1].text, "Late title")) return 0;
            gen = state->msg_gen;
            if (tg_mtproto_test_webpage_update(&gui, wire, w.length, 0UL,
                                               pass == 4 ? 99UL : 0UL) ||
                state->msg_gen != gen) return 0;
        }
    }
    /* An edit, made here or elsewhere: with another link the preview and
       its picture are the new ones, without a link both are gone. */
    for (pass = 0; pass < 2; ++pass) {
        const tg_gui_message *m = &state->messages[0];

        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        W32(0x74ae4240UL); W32(0x1cb5c415UL); W32(1UL); W32(0xe40370a3UL);
        W32(0x9815cec8UL); W32(32768UL | (pass == 0 ? 512UL : 0UL));
        W32(0UL); W32(700UL); W32(0x59511722UL); W64(0UL, 99UL);
        W32(1700000000UL);
        if (pass == 0) {
            WSTR("https://example.invalid/new");
            W32(0xddf10c3bUL); W32(0UL);
            W32(0xe89c45b2UL); W32(6UL | 16UL); W64(1UL, 2UL);
            WSTR("https://example.invalid/new"); WSTR("example.invalid");
            W32(0UL); WSTR("New site"); WSTR("New title");
            W32(0xfb197a65UL); W32(0UL); W64(0UL,77UL); W64(0UL,78UL);
            WSTR("r"); W32(1700000000UL); W32(0x1cb5c415UL); W32(1UL);
            W32(0x75c78e60UL); WSTR("m"); W32(300UL); W32(100UL);
            W32(4096UL); W32(2UL);
        } else {
            WSTR("only words");
        }
        W32(1700000100UL); W32(12UL); W32(1UL);
        if (!ok ||
            !tg_mtproto_test_webpage_update(&gui, wire, w.length, 0UL, 0UL) ||
            strcmp(m->text,
                   pass == 0 ? tg_gui_driver_link_text(
                                   "https://example.invalid/new\n"
                                   "[Link: New site - New title]")
                             : "only words") != 0 ||
            !m->edited || m->has_photo != (pass == 0) ||
            m->photo_id_lo != (pass == 0 ? 77UL : 0UL) ||
            m->photo_width != (pass == 0 ? 300UL : 0UL) ||
            (pass == 1 && m->photo_is_link)) {
            return 0;
        }
    }
    /* 0.0.94: a link Telegram already had cached comes back COMPLETE inside
       the send answer, and no updateWebPage follows. Both answer shapes must
       hand the page to the echo at once: updateShortSentMessage (a private
       chat) and the full Updates that Saved Messages, groups and channels
       return, which used to keep only a pending id, so the sent message had
       no preview until the next reload (AROS x86_64 round, 2026-09-12). */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    W32(512UL | 2UL); W32(702UL); W32(11UL); W32(1UL); W32(1700000000UL);
    W32(0xddf10c3bUL); W32(0UL); W32(0xe89c45b2UL); W32(15UL); W64(hi, lo + 1UL);
    WSTR("https://example.invalid/cached"); WSTR("example.invalid"); W32(0UL);
    WSTR("article"); WSTR("Test site"); WSTR("Cached title");
    WSTR("Cached description.\nIgnored second paragraph.");
    if (!ok || tg_mtproto_parse_updates_summary(0x9015e101UL, wire, w.length,
            &sent) != TG_MTPROTO_TL_OK || sent.id != 702UL || sent.webpage.pending ||
        sent.webpage.id_hi != hi || sent.webpage.id_lo != lo + 1UL ||
        strcmp(sent.webpage.text, tg_gui_driver_link_text_u8("[Link: Test site - Cached title]\nCached description.")) != 0) return 0;
    tg_gui_driver_append_own(&gui, "Cached link", "Me", 0, sent.id);
    tg_gui_driver_set_pending_webpage(&gui, sent.id, sent.webpage.id_hi, sent.webpage.id_lo);
    gen = state->msg_gen;
    if (!tg_gui_driver_apply_webpage(&gui, &sent.webpage, 0) || state->msg_gen == gen ||
        state->message_count != 3 || state->messages[2].has_photo ||
        state->messages[2].pending_webpage_hi != 0UL || state->messages[2].pending_webpage_lo != 0UL ||
        /* The text does not show the address: it goes under the label,
           so that there is something to click. No picture, no link on it. */
        strcmp(state->messages[2].text,
               tg_gui_driver_link_text("Cached link\n[Link: Test site - Cached title]\nCached description."
               "\nhttps://example.invalid/cached")) != 0 ||
        state->messages[2].photo_is_link) return 0;

    /* Saved Messages: the same cached page inside the Message of a full Updates. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    W32(0x1cb5c415UL); W32(2UL); W32(0x4e90bfd6UL); W32(703UL); W64(0UL, 2UL);
    W32(0x1f2b0afdUL); W32(0x9815cec8UL); W32(512UL); W32(0UL); W32(703UL);
    W32(0x59511722UL); W64(0UL, 99UL); W32(1700000000UL);
    WSTR("https://example.invalid/cached"); W32(0xddf10c3bUL); W32(0UL);
    W32(0xe89c45b2UL); W32(15UL); W64(hi, lo + 2UL);
    WSTR("https://example.invalid/cached"); WSTR("example.invalid"); W32(0UL);
    WSTR("article"); WSTR("Test site"); WSTR("Cached title"); WSTR("Cached description.");
    W32(12UL); W32(1UL);
    if (!ok || tg_mtproto_parse_updates_summary(0x74ae4240UL, wire, w.length,
            &sent) != TG_MTPROTO_TL_OK || sent.id != 703UL || sent.webpage.pending ||
        sent.webpage.id_hi != hi || sent.webpage.id_lo != lo + 2UL ||
        strcmp(sent.webpage.text, tg_gui_driver_link_text_u8("[Link: Test site - Cached title]\nCached description.")) != 0) return 0;
    tg_gui_driver_append_own(&gui, "Saved link", "Me", 0, sent.id);
    tg_gui_driver_set_pending_webpage(&gui, sent.id, sent.webpage.id_hi, sent.webpage.id_lo);
    if (!tg_gui_driver_apply_webpage(&gui, &sent.webpage, 0) || state->message_count != 4 ||
        strcmp(state->messages[3].text,
               tg_gui_driver_link_text("Saved link\n[Link: Test site - Cached title]\nCached description."
               "\nhttps://example.invalid/cached")) != 0) return 0;

    /* A page read off ANOTHER message of the same Updates must not leak onto
       ours (no Message matches the sent id here), and a plain message hands
       over nothing at all. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    W32(0x1cb5c415UL); W32(2UL); W32(0x4e90bfd6UL); W32(706UL); W64(0UL, 3UL);
    W32(0x1f2b0afdUL); W32(0x9815cec8UL); W32(512UL); W32(0UL); W32(707UL);
    W32(0x59511722UL); W64(0UL, 99UL); W32(1700000000UL);
    WSTR("https://example.invalid/cached"); W32(0xddf10c3bUL); W32(0UL);
    W32(0xe89c45b2UL); W32(15UL); W64(hi, lo + 3UL);
    WSTR("https://example.invalid/cached"); WSTR("example.invalid"); W32(0UL);
    WSTR("article"); WSTR("Test site"); WSTR("Cached title"); WSTR("Cached description.");
    W32(13UL); W32(1UL);
    if (!ok || tg_mtproto_parse_updates_summary(0x74ae4240UL, wire, w.length,
            &sent) != TG_MTPROTO_TL_OK || sent.id != 706UL || sent.webpage.pending ||
        sent.webpage.id_hi != 0UL || sent.webpage.id_lo != 0UL ||
        sent.webpage.text[0] != '\0') return 0;
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    W32(0x1cb5c415UL); W32(2UL); W32(0x4e90bfd6UL); W32(708UL); W64(0UL, 4UL);
    W32(0x1f2b0afdUL); W32(0x9815cec8UL); W32(0UL); W32(0UL); W32(708UL);
    W32(0x59511722UL); W64(0UL, 99UL); W32(1700000000UL); WSTR("plain");
    W32(14UL); W32(1UL);
    if (!ok || tg_mtproto_parse_updates_summary(0x74ae4240UL, wire, w.length,
            &sent) != TG_MTPROTO_TL_OK || sent.id != 708UL || sent.webpage.pending ||
        sent.webpage.id_hi != 0UL || sent.webpage.id_lo != 0UL ||
        sent.webpage.text[0] != '\0') return 0;
#undef W32
#undef W64
#undef WSTR
    return 1;
}

static int tg_gui_driver_notify_mute_self_test(void)
{
    /* The dialog and peerDialogs constructors/field order are the same as
       the notify fixture in tg_mtproto_login.c. Only the notify fields vary,
       and every case runs again with the layer-236 dialog#fc89f7f3, which
       has unread_poll_votes_count after unread_reactions_count. */
    static const unsigned long words[] = {
        0x1cb5c415UL, 1UL, 0xd58a08c6UL, 0UL,
        TG_MTPROTO_PEER_USER_CONSTRUCTOR, 7UL, 6UL,
        1UL, 0UL, 0UL, 1UL, 0UL, 0UL, 0x99622c0cUL, 6UL,
        0xbc799737UL, 0UL
    };
    static const struct {
        unsigned long mute_until, server_now;
        int silent, choice, popup, ring, away;
    } cases[] = {
        { 1500UL, 1000UL, 0, TG_GUI_NOTIFY_DEFAULT, 0, 0, 1 },
        { 1500UL, 2000UL, 0, TG_GUI_NOTIFY_DEFAULT, 1, 1, 0 },
        { 1500UL, 1500UL, 0, TG_GUI_NOTIFY_DEFAULT, 1, 1, 1 },
        { 0UL, 1000UL, 1, TG_GUI_NOTIFY_DEFAULT, 1, 0, 1 },
        { 0UL, 1000UL, 0, TG_GUI_NOTIFY_MUTE, 0, 0, 1 },
        { 1500UL, 2000UL, 0, TG_GUI_NOTIFY_MUTE, 0, 0, 1 },
        { 1500UL, 1000UL, 0, TG_GUI_NOTIFY_RING, 0, 0, 1 }
    };
    const char *path = "tg-gui-driver-mute-self-test.tmp";
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    tg_chat_notify_entry note;
    tg_gui_notify_override value;
    tg_mtproto_dialog_peer_list list;
    tg_mtproto_tl_writer writer;
    unsigned char body[96];
    unsigned long i;
    unsigned long j;
    unsigned long word;
    int l236;
    int ok;

    ok = 1;
    (void)remove(path);
    for (l236 = 0; l236 < 2 && ok; ++l236) {
        for (i = 0UL; i < sizeof(cases) / sizeof(cases[0]) && ok; ++i) {
            tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
            for (j = 0UL; j < sizeof(words) / sizeof(words[0]); ++j) {
                word = j == 15UL ?
                    (cases[i].silent ? 0x997275b5UL : 0xbc799737UL) :
                    j == 16UL ? cases[i].mute_until : words[j];
                if (l236 && j == 2UL) {
                    word = 0xfc89f7f3UL;
                }
                if (tg_mtproto_tl_write_u32(&writer, word) !=
                        TG_MTPROTO_TL_OK ||
                    (l236 && j == 12UL && /* unread_poll_votes_count */
                     tg_mtproto_tl_write_u32(&writer, 4UL) !=
                         TG_MTPROTO_TL_OK)) {
                    ok = 0;
                }
            }
            memset(state, 0, sizeof(*state));
            tg_gui_chat_driver_bind(&gui, state, &driver);
            memset(&value, 0, sizeof(value));
            value.choice = cases[i].choice;
            ok = ok && tg_mtproto_parse_dialog_peer_list(0x3371c354UL, body,
                           writer.length, &list) == TG_MTPROTO_TL_OK &&
                 list.count == 1UL &&
                 tg_gui_notify_override_set(path, 6UL, 7UL, &value) == 0;
            state->notify_override_path = path;
            state->notify_mode = TG_GUI_NOTIFY_POPUP_TEXT;
            state->notify_beep = 1;
            state->notify_away = cases[i].away;
            state->chat_count = 2;
            state->chats[1].peer_id_hi = 6UL;
            state->chats[1].peer_id_lo = 7UL;
            strcpy(state->chats[1].name, "Fixture chat");
            /* A muted arrival must leave every field of an earlier pop-up
               alone. */
            state->notify_seq = 7UL;
            state->notify_last_peer_hi = 12UL;
            state->notify_last_peer_lo = 34UL;
            strcpy(state->notify_last_name, "Previous chat");
            strcpy(state->notify_last_text, "Previous text");
            memset(&note, 0, sizeof(note));
            note.peer_constructor = TG_MTPROTO_PEER_USER_CONSTRUCTOR;
            note.peer_id_hi = 6UL;
            note.peer_id_lo = 7UL;
            strcpy(note.text, "New text");
            /* A fixed server clock makes future/expired mute cases
               independent of the host date, including a local clock far
               ahead of the server. */
            tg_gui_driver_notify_at(&gui, &note, cases[i].server_now);
            ok = ok && tg_gui_notify_total(state) == 1 &&
                 state->chats[1].unread == 1 && state->chats[1].flash == 1 &&
                 state->notify_seq == 7UL + (unsigned long)cases[i].popup;
            if (cases[i].popup) {
                ok = ok && state->notify_last_peer_hi == 6UL &&
                     state->notify_last_peer_lo == 7UL &&
                     strcmp(state->notify_last_name, "Fixture chat") == 0 &&
                     strcmp(state->notify_last_text, "New text") == 0;
            } else {
                ok = ok && state->notify_last_peer_hi == 12UL &&
                     state->notify_last_peer_lo == 34UL &&
                     strcmp(state->notify_last_name, "Previous chat") == 0 &&
                     strcmp(state->notify_last_text, "Previous text") == 0;
            }
            ok = ok && tg_gui_notify_ring_take(state, cases[i].server_now,
                                                100UL) == cases[i].ring;
            if (!ok) {
                printf("gui driver self-test: popup mute case %lu (layer %s) "
                       "failed\n", i, l236 ? "236" : "214");
            }
        }
    }
    (void)remove(path);
    return ok;
}

static int tg_gui_driver_notify_sender_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    tg_chat_notify_entry note;
    char pair[2];
    unsigned long i;

    memset(state, 0, sizeof(*state));
    tg_gui_chat_driver_bind(&gui, state, &driver);
    state->selected_chat = -1;
    state->chat_count = 1;
    state->chats[0].peer_id_lo = 0xabc123UL;
    state->chats[0].is_group = 1;
    strcpy(state->chats[0].name, "Group");
    memset(&note, 0, sizeof(note));
    note.peer_constructor = TG_MTPROTO_PEER_CHAT_CONSTRUCTOR;
    note.peer_id_lo = state->chats[0].peer_id_lo;
    note.is_chat = 1;
    strcpy(note.sender_name, "Name");
    strcpy(note.text, "text");
    driver.on_notification(driver.ctx, &note);
    if (strcmp(state->notify_last_text, "Name: text") != 0 ||
        strcmp(state->notify_last_name, "Group") != 0) {
        puts("gui driver self-test: group notification sender missing");
        return 0;
    }
    note.sender_name[0] = '\0';
    driver.on_notification(driver.ctx, &note);
    if (strcmp(state->notify_last_text, "text") != 0) {
        puts("gui driver self-test: unnamed notification gained a prefix");
        return 0;
    }
    strcpy(note.sender_name, "Name");
    note.is_chat = 0;
    note.peer_constructor = TG_MTPROTO_PEER_USER_CONSTRUCTOR;
    driver.on_notification(driver.ctx, &note);
    if (strcmp(state->notify_last_text, "text") != 0) {
        puts("gui driver self-test: direct notification gained a prefix");
        return 0;
    }
    note.is_chat = 1;
    note.peer_constructor = TG_MTPROTO_PEER_CHAT_CONSTRUCTOR;
    strcpy(note.sender_name, "Andr\xc3\xa9");
    memset(note.text, 'x', sizeof(note.text) - 1U);
    note.text[sizeof(note.text) - 1U] = '\0';
    driver.on_notification(driver.ctx, &note);
    if (strlen(state->notify_last_text) != TG_GUI_NOTIFY_TEXT_MAX - 1UL ||
        strncmp(state->notify_last_text, "Andr\xe9: ", 7U) != 0) {
        puts("gui driver self-test: long notification lost its sender or bound");
        return 0;
    }
    for (i = 7UL; i < TG_GUI_NOTIFY_TEXT_MAX - 1UL; ++i) {
        if (state->notify_last_text[i] != 'x') {
            puts("gui driver self-test: long notification text changed");
            return 0;
        }
    }
    memset(note.sender_name, 'A', sizeof(note.sender_name) - 1U);
    note.sender_name[sizeof(note.sender_name) - 1U] = '\0';
    strcpy(note.text, "text");
    driver.on_notification(driver.ctx, &note);
    if (strlen(state->notify_last_text) != 37UL ||
        strcmp(state->notify_last_text + 31, ": text") != 0) {
        puts("gui driver self-test: long sender left no notification text");
        return 0;
    }
    /* U+1F600 becomes a two-byte GUI pair: one exactly fits the name cap,
       the next case would cross it and must be omitted whole. */
    if (!tg_gui_emoji_encode((unsigned long)tg_gui_emoji_index_of(0x1f600UL),
                              pair)) {
        puts("gui driver self-test: notification emoji fixture unavailable");
        return 0;
    }
    memset(note.sender_name, 'A', 29U);
    strcpy(note.sender_name + 29, "\xf0\x9f\x98\x80 end");
    driver.on_notification(driver.ctx, &note);
    if (memcmp(state->notify_last_text + 29, pair, 2U) != 0 ||
        strcmp(state->notify_last_text + 31, ": text") != 0) {
        puts("gui driver self-test: notification sender emoji pair lost");
        return 0;
    }
    memset(note.sender_name, 'A', 30U);
    strcpy(note.sender_name + 30, "\xf0\x9f\x98\x80 end");
    driver.on_notification(driver.ctx, &note);
    if (strcmp(state->notify_last_text + 30, ": text") != 0) {
        puts("gui driver self-test: notification sender emoji pair split");
        return 0;
    }
    return 1;
}

static int tg_gui_driver_reactions_self_test(void)
{
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    tg_chat_message_row row;
    tg_reactions reactions;
    unsigned long generation;
    int ok;

    memset(&row, 0, sizeof(row));
    memset(&reactions, 0, sizeof(reactions));
    reactions.count = 1;
    tg_reaction_set(&reactions.items[0], 0x1f44dUL, 3UL, 1);
    row.id = 42UL;
    row.text = "hello";
    row.reactions = &reactions;
    tg_gui_chat_driver_bind(&gui, state, &driver);
    driver.on_message(driver.ctx, &row);
    ok = state->message_count == 1 && state->messages[0].reactions.count == 1 &&
         state->messages[0].reactions.items[0].chosen;
    state->messages[0].layout_key = 123UL;
    generation = state->msg_gen;
    reactions.min = 1;
    tg_reaction_set(&reactions.items[0], 0x1f44dUL, 9UL, 0);
    driver.on_message(driver.ctx, &row); /* a history re-fetch updates the row */
    ok = ok && state->message_count == 1 && state->msg_gen > generation &&
         state->messages[0].layout_key == 0UL &&
         state->messages[0].reactions.items[0].chosen &&
         tg_reaction_count(&state->messages[0].reactions.items[0]) == 9UL &&
         !tg_gui_driver_update_reactions(&gui, 99UL, &reactions) &&
         !tg_gui_driver_update_reactions(&gui, 42UL, &reactions);
    /* A re-fetch read short of the reactions field (a photo) knows none:
       it must leave the shown reactions alone, not wipe them. */
    row.reactions = 0;
    row.reactions_unknown = 1;
    driver.on_message(driver.ctx, &row);
    ok = ok && state->message_count == 1 &&
         state->messages[0].reactions.count == 1 &&
         tg_reaction_count(&state->messages[0].reactions.items[0]) == 9UL;
    row.reactions = &reactions;
    row.reactions_unknown = 0;
    memset(&reactions, 0, sizeof(reactions));
    ok = ok && tg_gui_driver_update_reactions(&gui, 42UL, &reactions) &&
         state->messages[0].reactions.count == 0;
    if (!ok) puts("gui driver self-test: reaction projection/update failed");
    if (ok) {
        /* Telegram's unread mention mark comes along, never on one's own,
           and a re-fetch that no longer has it takes it away. */
        row.mention_unread = 1;
        driver.on_message(driver.ctx, &row);
        ok = state->messages[0].mention_unread == 1U;
        row.is_out = 1;
        driver.on_message(driver.ctx, &row);
        ok = ok && state->messages[0].mention_unread == 0U;
        row.is_out = 0;
        row.mention_unread = 0;
        driver.on_message(driver.ctx, &row);
        ok = ok && state->messages[0].mention_unread == 0U;
        /* a new message that comes with it, and one's own that cannot */
        row.id = 43UL;
        row.mention_unread = 1;
        driver.on_message(driver.ctx, &row);
        row.id = 44UL;
        row.is_out = 1;
        driver.on_message(driver.ctx, &row);
        ok = ok && state->message_count == 3 &&
             state->messages[1].mention_unread == 1U &&
             state->messages[2].mention_unread == 0U;
        row.id = 42UL;
        row.is_out = 0;
        row.mention_unread = 0;
        if (!ok) puts("gui driver self-test: the unread mention mark");
    }
    {
        /* The poll's choice: own rows, rows without reactions and rows
           scrolled out below the view stay out; newest first, capped. */
        unsigned long ids[4];
        unsigned int n;
        int i;

        state->message_count = 6;
        for (i = 0; i < 6; ++i) {
            memset(&state->messages[i], 0, sizeof(state->messages[i]));
            state->messages[i].id = 10UL + (unsigned long)i;
            state->messages[i].layout_h = 40;
            state->messages[i].reactions.count = 1;
        }
        state->messages[3].is_own = 1;
        state->messages[2].reactions.count = 0;
        state->transcript_scroll = 0;
        n = tg_gui_driver_reaction_poll_ids(&gui, ids, 4U);
        ok = ok && n == 4U && ids[0] == 15UL && ids[1] == 14UL &&
             ids[2] == 11UL && ids[3] == 10UL;
        n = tg_gui_driver_reaction_poll_ids(&gui, ids, 2U);
        ok = ok && n == 2U && ids[0] == 15UL && ids[1] == 14UL;
        state->transcript_scroll = 80; /* the two newest are below the view */
        n = tg_gui_driver_reaction_poll_ids(&gui, ids, 4U);
        ok = ok && n == 2U && ids[0] == 11UL && ids[1] == 10UL;
        state->transcript_scroll = 0;
        /* Reactions history could not read are asked once, own or not. */
        state->messages[2].reactions_unknown = 1U;
        state->messages[3].reactions_unknown = 1U;
        n = tg_gui_driver_reaction_poll_ids(&gui, ids, 4U);
        ok = ok && n == 4U && ids[0] == 15UL && ids[1] == 14UL &&
             ids[2] == 13UL && ids[3] == 12UL;
        tg_gui_driver_reactions_asked(&gui, ids, n);
        n = tg_gui_driver_reaction_poll_ids(&gui, ids, 4U);
        ok = ok && n == 4U && ids[2] == 11UL && ids[3] == 10UL;
        if (!ok) puts("gui driver self-test: reaction poll choice failed");
    }
    return ok;
}

/* The drafts of the self-test: user 0x200 holds one, of two lines. */
static const char *tg_gui_driver_test_draft(int is_user,
                                            unsigned long peer_id_hi,
                                            unsigned long peer_id_lo)
{
    if (is_user && peer_id_hi == 0UL && peer_id_lo == 0x200UL) {
        return "due righe\n\x80! fine";
    }
    if (!is_user && peer_id_lo == 0x300UL) {
        return "not Anna's: a group with her id";
    }
    return 0;
}

/* The newest messages of the self-test: the group 0x100 has Anna's, of two
   lines and of "today" (day 101); user 0x200 has one of the account's own
   (and a draft, in the drafts above); user 0x300 one of the account's own,
   of an older day; user 0x400 a service line. */
static int tg_gui_driver_test_last_gone = 0;
static int tg_gui_driver_test_last(int is_user, unsigned long peer_id_hi,
                                   unsigned long peer_id_lo,
                                   tg_chat_message_row *out)
{
    memset(out, 0, sizeof(*out));
    if (peer_id_hi != 0UL) {
        return 0;
    }
    if (!is_user && peer_id_lo == 0x100UL) {
        if (tg_gui_driver_test_last_gone) {
            return 0;
        }
        out->text = "ciao\na tutti";
        out->sender = "Anna B";
        out->has_time = 1;
        out->local_epoch = 100UL * 86400UL + 9UL * 3600UL + 5UL * 60UL;
        return 1;
    }
    if (is_user && peer_id_lo == 0x200UL) {
        out->text = "from me";
        out->is_out = 1;
        return 1;
    }
    if (is_user && peer_id_lo == 0x300UL) {
        out->text = "mine \xc3\xa8";
        out->is_out = 1;
        out->has_time = 1;
        out->local_epoch = 40UL * 86400UL;
        return 1;
    }
    if (is_user && peer_id_lo == 0x400UL) {
        out->text = "Carla joined Telegram";
        out->sender = "Carla";
        out->is_service = 1;
        return 1;
    }
    return 0;
}

static int tg_gui_driver_test_offlist_no(const tg_chat_notify_entry *entry,
                                         char *name, unsigned long size)
{
    (void)entry;
    if (size > 0UL) {
        name[0] = '\0';
    }
    return 0;
}

static int tg_gui_driver_test_offlist_yes(const tg_chat_notify_entry *entry,
                                          char *name, unsigned long size)
{
    (void)entry;
    if (size > 3UL) {
        strcpy(name, "Bob");
    }
    return 1;
}

/* A forum's topics in the sidebar: the row back to the chats first, then
   each topic with its title, newest message and who wrote it, its time,
   unread count, pin and colour; a list of chats drawn after them ends the
   topic view. News while they are on show. */
/* What a message says of itself besides its text: where it was forwarded
   from, that it was edited, how many saw it. */
static int tg_gui_driver_marks_self_test(void)
{
    static const struct {
        unsigned long n;
        const char *whole; /* before the decimal mark, or all of it */
        const char *rest;  /* after it, "" when there is none */
    } counts[] = {
        { 0UL, "0", "" }, { 999UL, "999", "" }, { 1000UL, "1K", "" },
        { 1234UL, "1", "2K" }, { 9999UL, "9", "9K" }, { 10000UL, "10K", "" },
        { 999999UL, "999K", "" }, { 1000000UL, "1M", "" },
        { 1234567UL, "1", "2M" }, { 12345678UL, "12M", "" }
    };
    tg_gui_state *state = tg_gui_test_scratch_state();
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    tg_chat_message_row row;
    const char *mark = TG_STR(MSG_G_DECIMAL_MARK);
    char want[96];
    char got[16];
    unsigned long generation;
    unsigned int c;
    int ok = 1;

    for (c = 0U; c < sizeof(counts) / sizeof(counts[0]); ++c) {
        tg_gui_driver_count_text(counts[c].n, got);
        if (counts[c].rest[0] != '\0') {
            sprintf(want, "%s%c%s", counts[c].whole, mark[0],
                    counts[c].rest);
        } else {
            strcpy(want, counts[c].whole);
        }
        if (strcmp(got, want) != 0) {
            printf("gui driver self-test: count %lu is \"%s\"\n",
                   counts[c].n, got);
            return 0;
        }
    }
    memset(state, 0, sizeof(*state));
    tg_gui_chat_driver_bind(&gui, state, &driver);
    /* A forwarded message opens with where it is from, in italics, on a
       line of its own; an edit changes the text under the line. */
    memset(&row, 0, sizeof(row));
    row.id = 10UL;
    row.text = "the body \xc3\xa8";
    row.forward = "Forwarded from Anna \xc3\xa8";
    row.has_time = 1;
    row.local_epoch = 9UL * 3600UL + 5UL * 60UL;
    driver.on_message(driver.ctx, &row);
    ok = state->message_count == 1 &&
         state->messages[0].fwd_len == 24U &&
         strcmp(state->messages[0].text,
                "\035" "Forwarded from Anna \xe8" "\035" "\n"
                "the body \xe8") == 0 &&
         strcmp(state->messages[0].time, "09:05") == 0 &&
         !state->messages[0].edited && !state->messages[0].has_views &&
         tg_gui_driver_update_text(&gui, 10UL, "new body") == 1 &&
         strcmp(state->messages[0].text,
                "\035" "Forwarded from Anna \xe8" "\035" "\n"
                "new body") == 0;
    /* An update says it was edited: the time row says so, once. */
    sprintf(want, "%.16s 09:05", TG_STR(MSG_S_EDITED));
    generation = state->msg_gen;
    ok = ok && tg_gui_driver_mark_edited(&gui, 10UL) == 1 &&
         strcmp(state->messages[0].time, want) == 0 &&
         state->msg_gen > generation &&
         tg_gui_driver_mark_edited(&gui, 10UL) == 0 &&
         tg_gui_driver_mark_edited(&gui, 99UL) == 0 &&
         tg_gui_driver_mark_edited(0, 10UL) == 0;
    /* A reply to it quotes its text, not the line it opens with. */
    memset(&row, 0, sizeof(row));
    row.id = 11UL;
    row.text = "re";
    row.reply_to_id = 10UL;
    driver.on_message(driver.ctx, &row);
    ok = ok && state->message_count == 2 &&
         strstr(state->messages[1].reply_text, "new body") != 0 &&
         strstr(state->messages[1].reply_text, "Forwarded") == 0 &&
         state->messages[1].fwd_len == 0U;
    /* A channel's post: how many saw it, written short, then "edited",
       then the time; read again with more views, the row follows. */
    memset(&row, 0, sizeof(row));
    row.id = 12UL;
    row.text = "post";
    row.has_time = 1;
    row.local_epoch = 9UL * 3600UL + 5UL * 60UL;
    row.has_views = 1;
    row.views = 1234UL;
    row.edited = 1;
    driver.on_message(driver.ctx, &row);
    sprintf(want, "1%c2K  %.16s 09:05", mark[0], TG_STR(MSG_S_EDITED));
    ok = ok && state->message_count == 3 &&
         state->messages[2].has_views == 1U &&
         state->messages[2].views == 1234UL &&
         strcmp(state->messages[2].time, want) == 0;
    row.views = 15000UL;
    generation = state->msg_gen;
    driver.on_message(driver.ctx, &row);
    sprintf(want, "15K  %.16s 09:05", TG_STR(MSG_S_EDITED));
    ok = ok && state->message_count == 3 &&
         strcmp(state->messages[2].time, want) == 0 &&
         state->msg_gen > generation;
    generation = state->msg_gen;
    driver.on_message(driver.ctx, &row); /* the same again: nothing moves */
    ok = ok && state->msg_gen == generation;
    /* The post takes comments: none yet says nothing, one and several are
       said after the views, and a new comment moves the row. */
    row.has_comments = 1;
    row.comments = 0UL;
    driver.on_message(driver.ctx, &row);
    ok = ok && state->messages[2].has_comments == 1U &&
         strcmp(state->messages[2].time, want) == 0;
    row.comments = 1UL;
    generation = state->msg_gen;
    driver.on_message(driver.ctx, &row);
    sprintf(want, "15K  %s  %.16s 09:05", TG_STR(MSG_G_1_COMMENT),
            TG_STR(MSG_S_EDITED));
    ok = ok && strcmp(state->messages[2].time, want) == 0 &&
         state->msg_gen > generation;
    row.comments = 12UL;
    driver.on_message(driver.ctx, &row);
    {
        char said[24];

        tg_locale_format(said, sizeof(said), TG_STR(MSG_G_D_COMMENTS), 12UL);
        sprintf(want, "15K  %s  %.16s 09:05", said, TG_STR(MSG_S_EDITED));
    }
    ok = ok && state->messages[2].comments == 12UL &&
         strcmp(state->messages[2].time, want) == 0;
    /* A forwarded photo with no caption: the line, then its label, which
       the painter gives up for the picture; a service line takes no such
       line. */
    memset(&row, 0, sizeof(row));
    row.id = 13UL;
    row.text = "[Photo]";
    row.photo_only = 1;
    row.has_photo = 1;
    row.forward = "Forwarded message";
    driver.on_message(driver.ctx, &row);
    ok = ok && state->message_count == 4 &&
         state->messages[3].photo_only == 1 &&
         state->messages[3].fwd_len == 20U &&
         strcmp(state->messages[3].text,
                "\035" "Forwarded message" "\035" "\n" "[Photo]") == 0;
    memset(&row, 0, sizeof(row));
    row.id = 14UL;
    row.text = "Anna joined";
    row.is_service = 1;
    row.forward = "Forwarded message";
    driver.on_message(driver.ctx, &row);
    ok = ok && state->message_count == 5 &&
         state->messages[4].fwd_len == 0U &&
         strcmp(state->messages[4].text, "Anna joined") == 0;
    memset(state, 0, sizeof(*state));
    if (!ok) {
        puts("gui driver self-test: forwarded, edited or views wrong");
    }
    return ok;
}

static int tg_gui_driver_topics_self_test(void)
{
    static tg_gui_state state;
    static const unsigned long tints[6][2] = {
        { 0x6fb9f0UL, 5UL }, { 0xffd67eUL, 4UL }, { 0xcb86dbUL, 2UL },
        { 0x8eee98UL, 0UL }, { 0xff93b2UL, 3UL }, { 0xfb6f5fUL, 1UL }
    };
    tg_chat_topic_row rows[4];
    tg_chat_list_row chat;
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    char title[8];
    char topic_name[48];
    char own_line[64];
    int k;

    for (k = 0; k < 6; ++k) {
        if (tg_gui_driver_topic_color(tints[k][0]) != (int)tints[k][1]) {
            printf("gui driver self-test: topic colour %06lx\n", tints[k][0]);
            return 0;
        }
    }
    if (tg_gui_driver_topic_color(0x6ab0e8UL) != 5 ||
        tg_gui_driver_topic_color(0xf06a5aUL) != 1) {
        puts("gui driver self-test: a colour near a topic one");
        return 0;
    }
    memset(&state, 0, sizeof(state));
    memset(rows, 0, sizeof(rows));
    state.today = 1700000000UL / TG_GUI_DAY_SECONDS + 1UL;
    rows[0].id = 1UL;
    rows[0].title = "General";
    rows[0].color = 0x6fb9f0UL;
    rows[0].unread = 3UL;
    rows[0].last.text = "hi\nall";
    rows[0].last.sender = "Ann";
    rows[0].last.has_time = 1;
    rows[0].last.local_epoch = 1700000000UL; /* today, 22:13 */
    rows[1].id = 40UL;
    rows[1].title = "news";
    rows[1].color = 0xfb6f5fUL;
    rows[1].pinned = 1;
    rows[1].last.text = "\034mine\034";
    rows[1].last.is_out = 1;
    rows[1].last.sender = "Me";
    rows[1].last.has_time = 1;
    rows[1].last.local_epoch = 1699000000UL; /* an earlier day */
    /* an emoji before the word (U+1F600, which the sheet draws) */
    title[0] = (char)0xf0;
    title[1] = (char)0x9f;
    title[2] = (char)0x98;
    title[3] = (char)0x80;
    title[4] = ' ';
    title[5] = 'x';
    title[6] = '\0';
    rows[2].id = 41UL;
    rows[2].title = title;
    rows[2].closed = 1;
    rows[3].id = 42UL;
    rows[3].title = "";
    rows[3].last.text = "Ann created the topic";
    rows[3].last.sender = "Ann";
    rows[3].last.is_service = 1;
    tg_gui_driver_show_topics(&state, rows, 4);
    if (state.chat_count != 5 || !state.topic_view ||
        !tg_gui_topics_listed(&state) ||
        state.chats[0].index != TG_GUI_TOPIC_BACK_INDEX ||
        strcmp(state.chats[0].name, TG_STR(MSG_S_ALL_CHATS)) != 0) {
        puts("gui driver self-test: topic list head");
        return 0;
    }
    if (state.chats[1].index != 1UL ||
        strcmp(state.chats[1].name, "General") != 0 ||
        strcmp(state.chats[1].preview, "Ann: hi all") != 0 ||
        strcmp(state.chats[1].time, "22:13") != 0 ||
        state.chats[1].unread != 3 || state.chats[1].avatar_color != 5 ||
        strcmp(state.chats[1].initials, "G") != 0) {
        printf("gui driver self-test: topic row [%s] [%s] [%s] %d %d [%s]\n",
               state.chats[1].name, state.chats[1].preview,
               state.chats[1].time, state.chats[1].unread,
               state.chats[1].avatar_color, state.chats[1].initials);
        return 0;
    }
    tg_locale_format(own_line, sizeof(own_line), "%s: mine",
                     TG_STR(MSG_S_YOU));
    if (state.chats[2].index != 40UL ||
        strcmp(state.chats[2].preview, own_line) != 0 ||
        strcmp(state.chats[2].time, "03/11") != 0 || !state.chats[2].pinned ||
        state.chats[2].avatar_color != 1 ||
        strcmp(state.chats[2].initials, "N") != 0) {
        printf("gui driver self-test: own topic row [%s] [%s] %d\n",
               state.chats[2].preview, state.chats[2].time,
               state.chats[2].avatar_color);
        return 0;
    }
    if (((unsigned char)state.chats[3].name[0] != 0x80U &&
         (unsigned char)state.chats[3].name[0] != 0x81U) ||
        strcmp(state.chats[3].initials, "X") != 0 ||
        strcmp(state.chats[3].preview, TG_STR(MSG_S_TOPIC_CLOSED)) != 0 ||
        strcmp(state.chats[4].name,
               tg_locale_format(topic_name, sizeof(topic_name),
                                TG_STR(MSG_S_TOPIC_NUMBER), 42UL)) != 0 ||
        strcmp(state.chats[4].preview, "Ann created the topic") != 0) {
        printf("gui driver self-test: topic rows [%s] [%s] [%s] [%s]\n",
               state.chats[3].initials, state.chats[3].preview,
               state.chats[4].name, state.chats[4].preview);
        return 0;
    }
    /* A topic holding a draft shows it in place of its newest message (a
       closed one too), its time kept; an empty draft is none. */
    rows[1].draft = "";
    rows[2].draft = "half\ttyped";
#if defined(TG_GUI_DEVICES_APART)
    rows[2].muted = 1;
#endif
    tg_gui_driver_show_topics(&state, rows, 4);
#if defined(TG_GUI_DEVICES_APART)
    if (!state.chats[3].muted || state.chats[2].muted) {
        puts("gui driver self-test: a muted topic");
        return 0;
    }
#endif
    rows[1].draft = 0;
    rows[2].draft = 0;
    if (state.chats[2].draft ||
        strcmp(state.chats[2].preview, own_line) != 0 ||
        !state.chats[3].draft ||
        strcmp(state.chats[3].preview, "half typed") != 0 ||
        state.chats[1].draft || state.chats[4].draft) {
        printf("gui driver self-test: topic drafts [%s] %d [%s] %d\n",
               state.chats[2].preview, state.chats[2].draft,
               state.chats[3].preview, state.chats[3].draft);
        return 0;
    }
    tg_gui_driver_show_topics(&state, rows, 4);
    if (state.chats[3].draft ||
        strcmp(state.chats[3].preview, TG_STR(MSG_S_TOPIC_CLOSED)) != 0) {
        puts("gui driver self-test: a topic's draft outlives it");
        return 0;
    }
    /* the chats drawn again: no topic list any more */
    tg_gui_chat_driver_bind(&gui, &state, &driver);
    memset(&chat, 0, sizeof(chat));
    chat.index = 7UL;
    strcpy(chat.name, "Bob");
    chat.is_user = 1;
    driver.on_chat_list_changed(driver.ctx, &chat, 1);
    if (state.topic_view || tg_gui_topics_listed(&state) ||
        state.chat_count != 1) {
        puts("gui driver self-test: the topic view outlives the chats");
        return 0;
    }
    /* a list whose first row is not "All chats" is not the topics */
    tg_gui_driver_show_topics(&state, rows, 1);
    state.chats[0].index = 3UL;
    if (tg_gui_topics_listed(&state)) {
        puts("gui driver self-test: other rows taken for the topics");
        return 0;
    }

    /* News while the topics are on show. The open forum is chat 0x1234,
       its topic 40 is open: a message there is being read; one in another
       topic counts on that topic's row and asks for the list again; one of
       another chat is counted by the session, which names the chat. */
    {
        tg_chat_notify_entry note;
        unsigned long seq;

        memset(&state, 0, sizeof(state));
        tg_gui_chat_driver_bind(&gui, &state, &driver);
        state.notify_override_path = "tg-gui-driver-topics-self-test.tmp";
        (void)remove(state.notify_override_path);
        tg_gui_driver_show_topics(&state, rows, 2);
        state.open_chat_valid = 1;
        state.open_chat.peer_id_lo = 0x1234UL;
        strcpy(state.open_chat.name, "Forum");
        state.forum_open = 1;
        state.topic_open = 40UL;
        state.chats[1].unread = 0;
        state.chats[2].unread = 0;
        memset(&note, 0, sizeof(note));
        note.is_chat = 1;
        note.peer_constructor = TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR;
        note.peer_id_lo = 0x1234UL;
        strcpy(note.text, "hi");
        note.topic_id = 40UL;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        if (state.notify_seq != 0UL || state.topics_stale ||
            state.chats[1].unread != 0 || state.chats[2].unread != 0) {
            puts("gui driver self-test: the open topic's message is news");
            return 0;
        }
        note.topic_id = 0UL; /* General, row 1 */
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        if (state.notify_seq != 1UL || !state.topics_stale ||
            state.chats[1].unread != 1 || !state.chats[1].flash ||
            state.chats[2].unread != 0 ||
            strcmp(state.notify_last_name, "Forum") != 0) {
            printf("gui driver self-test: another topic's message: seq %lu "
                   "stale %d rows %d %d [%s]\n", state.notify_seq,
                   state.topics_stale, state.chats[1].unread,
                   state.chats[2].unread, state.notify_last_name);
            return 0;
        }
        /* the window behind: the open topic's message is told too, with no
           count on its row */
        state.topics_stale = 0;
        state.notify_away = 1;
        note.topic_id = 40UL;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        state.notify_away = 0;
        if (state.notify_seq != 2UL || state.chats[2].unread != 0 ||
            state.topics_stale) {
            puts("gui driver self-test: the open topic's message, away");
            return 0;
        }
        /* another chat: no row for it here */
        note.is_chat = 0;
        note.peer_constructor = TG_MTPROTO_PEER_USER_CONSTRUCTOR;
        note.peer_id_lo = 0x999UL;
        note.topic_id = 0UL;
        seq = state.notify_seq;
        tg_gui_driver_notify_at(&gui, &note, 1000UL); /* no session */
        gui.offlist_news = tg_gui_driver_test_offlist_no;
        tg_gui_driver_notify_at(&gui, &note, 1000UL); /* not a listed chat */
        if (state.notify_seq != seq) {
            puts("gui driver self-test: an unlisted chat's news is told");
            return 0;
        }
        gui.offlist_news = tg_gui_driver_test_offlist_yes;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        if (state.notify_seq != seq + 1UL ||
            strcmp(state.notify_last_name, "Bob") != 0 ||
            state.notify_last_peer_lo != 0x999UL) {
            puts("gui driver self-test: another chat's news is lost while "
                 "the topics are on show");
            return 0;
        }
        /* the chat list on show, the forum's row the open one: a message
           in another topic counts on it, one in the open topic does not;
           an ordinary open chat's message never does */
        memset(&chat, 0, sizeof(chat));
        chat.index = 5UL;
        strcpy(chat.name, "Forum");
        chat.peer_id_lo = 0x1234UL;
        chat.is_current = 1;
        driver.on_chat_list_changed(driver.ctx, &chat, 1);
        note.is_chat = 1;
        note.peer_constructor = TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR;
        note.peer_id_lo = 0x1234UL;
        note.topic_id = 41UL;
        seq = state.notify_seq;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        note.topic_id = 40UL;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        if (state.selected_chat != 0 || state.chats[0].unread != 1 ||
            state.notify_seq != seq + 1UL) {
            printf("gui driver self-test: the forum's row: unread %d seq "
                   "%lu\n", state.chats[0].unread, state.notify_seq - seq);
            return 0;
        }
        state.forum_open = 0;
        state.topic_open = 0UL;
        note.topic_id = 0UL;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        if (state.chats[0].unread != 1 || state.notify_seq != seq + 1UL) {
            puts("gui driver self-test: the open chat's message is news");
            return 0;
        }
        /* a folder on show leaves out the open chat and another one: the
           other's message is told, the open one's only with the window
           behind */
        chat.index = 6UL;
        strcpy(chat.name, "Listed");
        chat.peer_id_lo = 0x777UL;
        chat.is_current = 0;
        driver.on_chat_list_changed(driver.ctx, &chat, 1);
        gui.offlist_news = tg_gui_driver_test_offlist_yes;
        state.open_chat_valid = 1;
        state.open_chat.peer_id_hi = 0UL;
        state.open_chat.peer_id_lo = 0x1234UL;
        strcpy(state.open_chat.name, "Forum");
        seq = state.notify_seq;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        if (state.notify_seq != seq) {
            puts("gui driver self-test: the open chat out of the folder");
            return 0;
        }
        state.notify_away = 1;
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        state.notify_away = 0;
        note.peer_id_lo = 0x999UL;
        if (state.notify_seq != seq + 1UL ||
            strcmp(state.notify_last_name, "Forum") != 0) {
            puts("gui driver self-test: the open chat, away, untold");
            return 0;
        }
        tg_gui_driver_notify_at(&gui, &note, 1000UL);
        if (state.notify_seq != seq + 2UL || state.chats[0].unread != 0 ||
            strcmp(state.notify_last_name, "Bob") != 0) {
            puts("gui driver self-test: a chat out of the folder untold");
            return 0;
        }
        (void)remove(state.notify_override_path);
    }
    return 1;
}

int tg_gui_driver_self_test(void)
{
    static tg_gui_state state; /* over half a megabyte on a 64-bit build: not on the stack */
    tg_gui_chat_driver gui;
    tg_chat_driver driver;
    int i;

    if (!tg_gui_driver_reactions_self_test()) return 2;
    if (!tg_gui_driver_marks_self_test()) return 2;
    if (!tg_gui_driver_topics_self_test()) return 2;
    if (!tg_gui_driver_notify_mute_self_test()) {
        return 2;
    }
    if (!tg_gui_driver_notify_sender_self_test()) {
        return 2;
    }
    if (!tg_gui_driver_webpage_self_test()) {
        puts("gui driver self-test: delayed webpage replay failed");
        return 2;
    }

    memset(&state, 0, sizeof(state));
    tg_gui_chat_driver_bind(&gui, &state, &driver);

    /* Only the four reserved C0 bytes survive the UTF-8 display copy.
       Newline and CR keep their existing line-break policy. */
    {
        char input[3];
        char out[64];
        tg_chat_message_row row;

        input[1] = 'x';
        input[2] = '\0';
        for (i = 1; i < 32; ++i) {
            input[0] = (char)i;
            tg_gui_driver_copy_latin1(out, sizeof(out), input);
            if ((i == '\r' && strcmp(out, "x") != 0) ||
                (i != '\r' &&
                 (out[0] != ((i == '\n' || TG_TEXT_IS_MARKER(i))
                                 ? (char)i : ' ') ||
                  out[1] != 'x' || out[2] != '\0'))) {
                puts("gui driver self-test: control-byte display copy changed");
                return 2;
            }
        }
        tg_gui_driver_copy_latin1(out, sizeof(out),
                                  "\xc0\x9c\xc0\x9d\xc0\x9e\xc0\x9f");
        if (strcmp(out, "    ") != 0) {
            puts("gui driver self-test: overlong UTF-8 forged style markers");
            return 2;
        }
        tg_gui_driver_copy_latin1(out, sizeof(out), "\177\xc2\x9f");
        if (strcmp(out, "  ") != 0) {
            puts("gui driver self-test: DEL or C1 control survived display copy");
            return 2;
        }
        memset(&row, 0, sizeof(row));
        row.text = "\034*\034 \035_\035 \036`\036 \037~\037";
        row.sender = "\034Name\034";
        row.reply_quote = row.text;
        driver.on_message(driver.ctx, &row);
        if (state.message_count != 1 ||
            strcmp(state.messages[0].text, row.text) != 0 ||
            strcmp(state.messages[0].sender, "Name") != 0 ||
            strcmp(state.messages[0].reply_text, "* _ ` ~") != 0) {
            puts("gui driver self-test: body or plain reply markers changed");
            return 2;
        }
        memset(&state, 0, sizeof(state));
    }

    /* 0.0.92: a symbol with no Latin-1 shape takes its leading space with it,
       so it leaves a sentence rather than a hole. Modifiers do not: they hang
       off the character before them, which is not a space. */
    {
        char out[64];

        tg_gui_driver_copy_latin1(out, sizeof(out),
                                  "ciao \xf0\x9f\xa7\xb1 mondo");
        if (strcmp(out, "ciao mondo") != 0) {
            printf("gui driver self-test: omitted symbol left \"%s\"\n", out);
            return 2;
        }
        tg_gui_driver_copy_latin1(out, sizeof(out),
                                  "[Sticker \xf0\x9f\xa7\xb1]");
        if (strcmp(out, "[Sticker]") != 0) {
            printf("gui driver self-test: sticker fallback left \"%s\"\n", out);
            return 2;
        }
        /* 0.0.95: symbols with a plain rendition (the euro, a bullet) */
        tg_gui_driver_copy_latin1(out, sizeof(out),
                                  "10\xe2\x82\xac \xe2\x80\xa2 x");
        if (strcmp(out, "10EUR \xb7 x") != 0) {
            printf("gui driver self-test: symbol fold left \"%s\"\n", out);
            return 2;
        }
        /* One the glyph sheet knows keeps its space and becomes the two byte
           pair the picker inserts (0.0.93), so a received face and a sent
           one are one thing on screen; the backend draws it as a picture or
           as the emoticon depending on the cell size. */
        tg_gui_driver_copy_latin1(out, sizeof(out),
                                  "[Sticker \xf0\x9f\x98\x80]");
        {
            unsigned long idx = 0UL;
            int want = tg_gui_emoji_index_of(0x1f600UL);

            if (want < 0 || strlen(out) != 12UL || out[8] != ' ' ||
                !tg_gui_emoji_pair_at(out, 12UL, 9UL, &idx) ||
                idx != (unsigned long)want || out[11] != ']') {
                printf("gui driver self-test: sheet emoji left \"%s\"\n", out);
                return 2;
            }
        }
        /* 0.0.94: letters outside Latin-1 fold to their base letter instead
           of vanishing. Reported from AROS on ARM: Polish text arrived with
           holes where its own letters were. The fold is a fallback, not a
           translation, and the wire stays UTF-8. */
        tg_gui_driver_copy_latin1(out, sizeof(out),
                                  "Cze\xc5\x9b\xc4\x87, \xc5\x81\xc3\xb3" "d\xc5\xba");
        if (strcmp(out, "Czesc, L\xf3" "dz") != 0) {
            printf("gui driver self-test: latin fold left \"%s\"\n", out);
            return 2;
        }
        /* The two ligatures widen to two letters, and a Latin-1 accent is
           untouched: it has a shape of its own. */
        tg_gui_driver_copy_latin1(out, sizeof(out),
                                  "\xc5\x92uf \xc3\xa8 \xc8\x99i");
        if (strcmp(out, "OEuf \xe8 si") != 0) {
            printf("gui driver self-test: fold widths left \"%s\"\n", out);
            return 2;
        }
        /* A variation selector after a space must not eat it. */
        tg_gui_driver_copy_latin1(out, sizeof(out), "a \xef\xb8\x8f" "b");
        if (strcmp(out, "a b") != 0) {
            printf("gui driver self-test: modifier ate a space (\"%s\")\n", out);
            return 2;
        }
        /* An emoji pair that does not fit whole is left out, not cut in
           half, and a C1 control never stands in for the pair's first byte. */
        {
            char small[4];

            tg_gui_driver_copy_latin1(small, sizeof(small),
                                      "ab\xf0\x9f\x98\x80");
            if (strcmp(small, "ab") != 0) {
                puts("gui driver self-test: emoji pair cut in half");
                return 2;
            }
        }
        tg_gui_driver_copy_latin1(out, sizeof(out), "x\xc2\x80" "Ay");
        if (strcmp(out, "x Ay") != 0) {
            printf("gui driver self-test: C1 control left \"%s\"\n", out);
            return 2;
        }
    }

    /* Incoming 1:1 (peer fallback), outgoing (own label), group (resolved
       sender), group unknown (no name), and a no-time row. */
    tg_gui_driver_emit(&driver, 1700000000UL, 1, 0, 0, "Mario", "Io", 0, "Ciao");
    tg_gui_driver_emit(&driver, 1700000300UL, 1, 1, 0, "Mario", "Io", 0,
                       "Tutto bene?");
    tg_gui_driver_emit(&driver, 1700003600UL, 1, 0, 1, "Sviluppo", "Io", "Alice",
                       "Salve");
    tg_gui_driver_emit(&driver, 1700003900UL, 1, 0, 1, "Sviluppo", "Io", 0,
                       "boh");
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "Mario", "Io", 0, "senza data");

    if (state.message_count != 5) {
        printf("gui driver self-test: count %d != 5\n", state.message_count);
        return 2;
    }
    if (state.messages[0].is_own != 0 ||
        strcmp(state.messages[0].sender, "Mario") != 0 ||
        strcmp(state.messages[0].text, "Ciao") != 0 ||
        strcmp(state.messages[0].time, "22:13") != 0) {
        puts("gui driver self-test: incoming 1:1 row wrong");
        return 2;
    }
    if (state.messages[1].is_own != 1 ||
        strcmp(state.messages[1].sender, "Io") != 0 ||
        strcmp(state.messages[1].text, "Tutto bene?") != 0) {
        puts("gui driver self-test: outgoing row wrong");
        return 2;
    }
    if (state.messages[2].is_own != 0 ||
        strcmp(state.messages[2].sender, "Alice") != 0 ||
        strcmp(state.messages[2].time, "23:13") != 0) {
        puts("gui driver self-test: group resolved-sender row wrong");
        return 2;
    }

    /* Inline-photo metadata stays compact across the engine/GUI boundary and
       completion flips every matching bubble exactly once. */
    {
        tg_gui_state *ps = tg_gui_test_scratch_state();
        tg_gui_chat_driver pg;
        tg_chat_driver pd;
        tg_chat_message_row prow;

        memset(ps, 0, sizeof(*ps));
        tg_gui_chat_driver_bind(&pg, ps, &pd);
        memset(&prow, 0, sizeof(prow));
        prow.text = "[Photo]";
        prow.sender = "Mario";
        prow.has_photo = 1;
        prow.photo_only = 1;
        prow.photo_id_hi = 0x12UL;
        prow.photo_id_lo = 0x34UL;
        prow.photo_width = 320UL;
        prow.photo_height = 180UL;
        pd.on_message(pd.ctx, &prow);
        if (ps->message_count != 1 || !ps->messages[0].has_photo ||
            ps->messages[0].photo_ready || !ps->messages[0].photo_only ||
            ps->messages[0].photo_width != 320UL ||
            tg_gui_driver_mark_photo_ready(&pg, 0x12UL, 0x34UL) != 1 ||
            !ps->messages[0].photo_ready ||
            tg_gui_driver_mark_photo_ready(&pg, 0x12UL, 0x34UL) != 0) {
            puts("gui driver self-test: inline photo projection mismatch");
            return 2;
        }
        /* A service row is a centred system line: no name over it and never
           the user's own bubble, though the action was the user's. */
        memset(ps, 0, sizeof(*ps));
        tg_gui_chat_driver_bind(&pg, ps, &pd);
        memset(&prow, 0, sizeof(prow));
        prow.id = 900UL;
        prow.text = "You added Marco";
        prow.is_out = 1;
        prow.is_group = 1;
        prow.own_label = "Io";
        prow.is_service = 1;
        pd.on_message(pd.ctx, &prow);
        if (ps->message_count != 1 || !ps->messages[0].is_system ||
            ps->messages[0].is_own || ps->messages[0].sender[0] != '\0' ||
            strcmp(ps->messages[0].text, "You added Marco") != 0) {
            puts("gui driver self-test: service row is not a system line");
            return 2;
        }
    }
    if (state.messages[3].sender[0] != '\0') {
        puts("gui driver self-test: unknown group author should have no name");
        return 2;
    }
    if (state.messages[4].time[0] != '\0') {
        puts("gui driver self-test: no-date row should have empty time");
        return 2;
    }
    /* Stable, in-range avatar colours; same name -> same colour. */
    if (state.messages[0].sender_color < 0 ||
        state.messages[0].sender_color >= TG_GUI_AVATAR_COLORS) {
        puts("gui driver self-test: avatar colour out of range");
        return 2;
    }
    if (tg_gui_driver_color_for("Alice") != tg_gui_driver_color_for("Alice")) {
        puts("gui driver self-test: colour mapping not stable");
        return 2;
    }

    /* UTF-8 -> Latin-1 transcode: Italian accents map 1:1; an emoji the
       glyph sheet knows becomes the two byte pair (0.0.93), which the
       backend draws as a picture or as the ":)" emoticon by cell size.
       "cia\xC3\xB2 \xF0\x9F\x99\x82" = "cia(o-grave) (slight-smile)". */
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "Mario", "Io", 0,
                       "cia\xC3\xB2 \xF0\x9F\x99\x82");
    {
        char want[8];
        int gi = tg_gui_emoji_index_of(0x1f642UL);

        strcpy(want, "cia\xF2 ");
        if (gi < 0 || !tg_gui_emoji_encode((unsigned long)gi, want + 5)) {
            puts("gui driver self-test: slight smile missing from the sheet");
            return 2;
        }
        want[7] = '\0';
        if (strcmp(state.messages[state.message_count - 1].text, want) != 0) {
        printf("gui driver self-test: utf8->latin1 wrong (%s)\n",
               state.messages[state.message_count - 1].text);
        return 2;
        }
    }

    /* Unmapped symbol (U+1F4E6 package, no readable rendition) is OMITTED, not
       '?'. (U+1F4A9 now maps to "(poo)", so it is no longer an unmapped case.) */
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "Mario", "Io", 0,
                       "\xF0\x9F\x93\xA6");
    if (state.messages[state.message_count - 1].text[0] != '\0') {
        printf("gui driver self-test: unmapped symbol not omitted (%s)\n",
               state.messages[state.message_count - 1].text);
        return 2;
    }

    /* Ring overflow: push well past capacity, count caps and the oldest drops. */
    for (i = 0; i < TG_GUI_MAX_MESSAGES + 10; ++i) {
        tg_gui_driver_emit(&driver, 1700000000UL, 1, 0, 0, "Mario", "Io", 0,
                           "flood");
    }
    if (state.message_count != TG_GUI_MAX_MESSAGES) {
        printf("gui driver self-test: ring not capped (%d)\n",
               state.message_count);
        return 2;
    }
    if (strcmp(state.messages[TG_GUI_MAX_MESSAGES - 1].text, "flood") != 0) {
        puts("gui driver self-test: newest not retained after overflow");
        return 2;
    }

    /* Load-older PREPEND path. (1) Non-full ring: a batch routed oldest-first
       (O1 then O2) lands in order ABOVE the existing rows. */
    memset(&state, 0, sizeof(state));
    tg_gui_chat_driver_bind(&gui, &state, &driver);
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "A");
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "B");
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "C");
    gui.prepend_at = 0;
    gui.prepend_allow_drop = 0;
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "O1");
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "O2");
    gui.prepend_at = -1;
    if (state.message_count != 5 ||
        strcmp(state.messages[0].text, "O1") != 0 ||
        strcmp(state.messages[1].text, "O2") != 0 ||
        strcmp(state.messages[2].text, "A") != 0 ||
        strcmp(state.messages[4].text, "C") != 0) {
        puts("gui driver self-test: prepend order wrong");
        return 2;
    }
    /* (2) FULL ring, allow_drop=0: the insert is REFUSED so the on-screen newest
       is never evicted, and prepend_at does not advance. */
    memset(&state, 0, sizeof(state));
    tg_gui_chat_driver_bind(&gui, &state, &driver);
    for (i = 0; i < TG_GUI_MAX_MESSAGES - 1; ++i) {
        tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "old");
    }
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "NEWEST");
    gui.prepend_at = 0;
    gui.prepend_allow_drop = 0;
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "refused");
    if (state.message_count != TG_GUI_MAX_MESSAGES || gui.prepend_at != 0 ||
        strcmp(state.messages[TG_GUI_MAX_MESSAGES - 1].text, "NEWEST") != 0) {
        puts("gui driver self-test: full-ring prepend must refuse (keep newest)");
        return 2;
    }
    /* (3) Same FULL ring, allow_drop=1: the older row leads the buffer and the
       newest tail is evicted to make room. */
    gui.prepend_at = 0;
    gui.prepend_allow_drop = 1;
    tg_gui_driver_emit(&driver, 0UL, 0, 0, 0, "P", "Io", 0, "OLDEST");
    if (state.message_count != TG_GUI_MAX_MESSAGES || gui.prepend_at != 1 ||
        strcmp(state.messages[0].text, "OLDEST") != 0 ||
        strcmp(state.messages[TG_GUI_MAX_MESSAGES - 1].text, "NEWEST") == 0) {
        puts("gui driver self-test: full-ring prepend (drop newest) wrong");
        return 2;
    }
    gui.prepend_at = -1;
    gui.prepend_allow_drop = 0;

    /* A person with no name left (a deleted account): named so, not "?". */
    {
        tg_chat_list_row one;

        memset(&one, 0, sizeof(one));
        one.index = 5UL;
        one.is_user = 1;
        one.peer_id_lo = 0x500UL;
        driver.on_chat_list_changed(driver.ctx, &one, 1);
        if (state.chat_count != 1 ||
            strcmp(state.chats[0].name, TG_STR(MSG_G_DELETED_ACCOUNT)) != 0) {
            puts("gui driver self-test: a nameless person shows no name");
            return 2;
        }
    }

    /* Chat-list projection: rows -> tg_gui_state.chats (the sidebar). */
    {
        tg_chat_list_row list[4];

        memset(list, 0, sizeof(list));
        list[0].index = 1UL;
        strcpy(list[0].name, "Sviluppo AmigaIta");
        list[0].is_user = 0;
        list[0].is_current = 1;
        list[0].peer_id_lo = 0x100UL;
        list[1].index = 2UL;
        strcpy(list[1].name, "Mario Rossi");
        list[1].is_user = 1;
        list[1].unread = 2UL;
        list[1].peer_id_lo = 0x200UL;
        list[2].index = 3UL;
        strcpy(list[2].name, "Anna");
        list[2].is_user = 1;
        list[2].peer_id_lo = 0x300UL;
        list[3].index = 4UL;
        strcpy(list[3].name, "carla");
        list[3].name_is_username = 1;
        list[3].is_user = 1;
        list[3].peer_id_lo = 0x400UL;

        driver.on_chat_list_changed(driver.ctx, list, 4);

        if (state.chat_count != 4) {
            printf("gui driver self-test: chat_count %d != 4\n",
                   state.chat_count);
            return 2;
        }
        if (strcmp(state.chats[0].name, "Sviluppo AmigaIta") != 0 ||
            strcmp(state.chats[0].initials, "SA") != 0 ||
            state.selected_chat != 0) {
            puts("gui driver self-test: chat[0] (group/current) wrong");
            return 2;
        }
        if (state.chats[1].unread != 2 ||
            strcmp(state.chats[1].initials, "MR") != 0) {
            puts("gui driver self-test: chat[1] (unread/initials) wrong");
            return 2;
        }
        if (strcmp(state.chats[2].initials, "A") != 0) {
            puts("gui driver self-test: chat[2] single-word initials wrong");
            return 2;
        }
        if (strcmp(state.chats[3].name, "@carla") != 0 ||
            strcmp(state.chats[3].initials, "C") != 0) {
            puts("gui driver self-test: chat[3] @username projection wrong");
            return 2;
        }
        {
            static const char *const names[][2] = {
                {"The Amiga Club", "TC"}, {"\x80! Rossi \x80!", "R"},
                {"[AMIGA] cats & dogs", "AD"}, {"\xe9 vero", "\xc9V"},
                {"-- 4 --", "4"}, {"**", "*"}, {"", "?"}};
            char two[TG_GUI_INITIALS_MAX];
            int k;

            for (k = 0; k < (int)(sizeof(names) / sizeof(names[0])); ++k) {
                tg_gui_driver_initials(two, sizeof(two), names[k][0]);
                if (strcmp(two, names[k][1]) != 0) {
                    printf("gui driver self-test: initials, case %d: %s\n",
                           k, two);
                    return 2;
                }
            }
        }
        if (state.chats[0].avatar_color < 0 ||
            state.chats[0].avatar_color >= TG_GUI_AVATAR_COLORS) {
            puts("gui driver self-test: chat avatar colour out of range");
            return 2;
        }
        if (state.chats[1].draft || state.chats[1].preview[0] != '\0') {
            puts("gui driver self-test: a draft with no drafts to ask");
            return 2;
        }
        /* A chat that holds a draft shows it on one line under its name;
           a group with the same id as a user is another chat. */
        gui.draft_text = tg_gui_driver_test_draft;
        driver.on_chat_list_changed(driver.ctx, list, 4);
        gui.draft_text = 0;
        if (!state.chats[1].draft ||
            strcmp(state.chats[1].preview, "due righe \x80! fine") != 0 ||
            state.chats[0].draft || state.chats[2].draft ||
            state.chats[2].preview[0] != '\0') {
            puts("gui driver self-test: draft in the chat list wrong");
            return 2;
        }
        {
            char cut[6];

            /* The cut keeps an emoji pair whole. */
            tg_gui_driver_draft_preview(cut, sizeof(cut), "abcd\x80!");
            if (strcmp(cut, "abcd") != 0) {
                puts("gui driver self-test: draft cut split an emoji pair");
                return 2;
            }
            tg_gui_driver_text_from_utf8(cut, sizeof(cut), "perch\xc3\xa9");
            if (strcmp(cut, "perch") != 0) {
                puts("gui driver self-test: text_from_utf8 cut wrong");
                return 2;
            }
        }
        {
            /* A chat whose newest message is known shows it under its
               name: who wrote in a group, "You" before one's own, a
               service line as it is, the time of today or the date. A
               draft goes before it, and a line no longer known goes
               away when the previews are read again. */
            char own_line[64];
            unsigned long keep_today = state.today;

            tg_locale_format(own_line, sizeof(own_line), "%s: mine \xe8",
                             TG_STR(MSG_S_YOU));
            state.today = 101UL;
            gui.draft_text = tg_gui_driver_test_draft;
            gui.last_row = tg_gui_driver_test_last;
            driver.on_chat_list_changed(driver.ctx, list, 4);
            if (strcmp(state.chats[0].preview, "Anna B: ciao a tutti") != 0 ||
                strcmp(state.chats[0].time, "09:05") != 0 ||
                !state.chats[1].draft ||
                strcmp(state.chats[1].preview, "due righe \x80! fine") != 0 ||
                strcmp(state.chats[2].preview, own_line) != 0 ||
                strcmp(state.chats[2].time, "10/02") != 0 ||
                state.chats[2].draft ||
                strcmp(state.chats[3].preview, "Carla joined Telegram") != 0 ||
                state.chats[3].time[0] != '\0') {
                printf("gui driver self-test: newest message in the chat "
                       "list [%s] [%s] [%s] [%s] [%s] [%s]\n",
                       state.chats[0].preview, state.chats[0].time,
                       state.chats[1].preview, state.chats[2].preview,
                       state.chats[2].time, state.chats[3].preview);
                return 2;
            }
            if (tg_gui_driver_refresh_previews(&gui) != 0) {
                puts("gui driver self-test: previews changed by themselves");
                return 2;
            }
            tg_gui_driver_test_last_gone = 1;
            if (tg_gui_driver_refresh_previews(&gui) != 1 ||
                state.chats[0].preview[0] != '\0' ||
                state.chats[0].time[0] != '\0' || !state.chats[1].draft ||
                strcmp(state.chats[2].preview, own_line) != 0 ||
                tg_gui_driver_refresh_previews(&gui) != 0) {
                puts("gui driver self-test: a line that went stayed");
                return 2;
            }
            tg_gui_driver_test_last_gone = 0;
            /* not while the rows are something else */
            state.in_search = 1;
            if (tg_gui_driver_refresh_previews(&gui) != 0 ||
                state.chats[0].preview[0] != '\0') {
                puts("gui driver self-test: previews read under a search");
                return 2;
            }
            state.in_search = 0;
            if (tg_gui_driver_refresh_previews(&gui) != 1 ||
                strcmp(state.chats[0].preview, "Anna B: ciao a tutti") != 0) {
                puts("gui driver self-test: a line that came back missing");
                return 2;
            }
            gui.last_row = 0;
            gui.draft_text = 0;
            state.today = keep_today;
        }
        driver.on_chat_list_changed(driver.ctx, list, 4);

        /* Notifications bump the matching row's badge and flash it (unless it
           is the open chat); unknown peers are ignored. */
        {
            tg_chat_notify_entry note;

            memset(&note, 0, sizeof(note));
            note.peer_id_lo = 0x200UL; /* Mario Rossi, not selected */
            strcpy(note.text, "ciao \xc3\xa8 qui");
            driver.on_notification(driver.ctx, &note);
            if (state.chats[1].unread != 3 || state.chats[1].flash != 1) {
                puts("gui driver self-test: notification did not flash row");
                return 2;
            }
            /* The same message counts for the title and the pop-up. */
            if (tg_gui_notify_total(&state) != 1 || state.notify_seq != 1UL ||
                state.notify_last_peer_lo != 0x200UL ||
                strcmp(state.notify_last_name, state.chats[1].name) != 0 ||
                strcmp(state.notify_last_text, "ciao \xe8 qui") != 0) {
                puts("gui driver self-test: notification not counted for the title");
                return 2;
            }
            note.peer_id_lo = 0x100UL; /* the selected/open chat: no bump, no flash */
            driver.on_notification(driver.ctx, &note);
            if (state.chats[0].unread != 0 || state.chats[0].flash != 0 ||
                tg_gui_notify_total(&state) != 1 || state.notify_seq != 1UL) {
                puts("gui driver self-test: open chat must not bump unread/flash");
                return 2;
            }
            note.peer_id_lo = 0x999UL; /* not in the sidebar: ignored */
            driver.on_notification(driver.ctx, &note);
            if (state.chats[2].unread != 0 || state.chats[2].flash != 0 ||
                state.chats[3].unread != 0 || state.chats[3].flash != 0 ||
                tg_gui_notify_total(&state) != 1) {
                puts("gui driver self-test: unknown peer must not touch rows");
                return 2;
            }
            /* The window behind: the open chat counts, still no badge. */
            state.notify_away = 1;
            note.peer_id_lo = 0x100UL;
            driver.on_notification(driver.ctx, &note);
            state.notify_away = 0;
            if (state.chats[0].unread != 0 || state.chats[0].flash != 0 ||
                tg_gui_notify_count_for(&state, 0UL, 0x100UL) != 1 ||
                state.notify_seq != 2UL) {
                puts("gui driver self-test: open chat behind not counted");
                return 2;
            }
        }
    }

    /* Sound policy receives every message in a drain, including a silent
       message after one that rings. Neither silent news nor local sound
       choices change the existing title/badge counts. */
    {
        tg_gui_state *ns = tg_gui_test_scratch_state();
        tg_gui_chat_driver ng;
        tg_chat_driver nd;
        tg_chat_list_row rows[2];
        tg_chat_notify_entry note;

        memset(rows, 0, sizeof(rows));
        rows[0].peer_id_hi = 5UL;
        rows[0].peer_id_lo = 1UL;
        rows[0].is_user = 1;
        rows[1].peer_id_hi = 5UL;
        rows[1].peer_id_lo = 2UL;
        tg_gui_chat_driver_bind(&ng, ns, &nd);
        nd.on_chat_list_changed(nd.ctx, rows, 2);
        if (ns->chats[0].is_group || !ns->chats[1].is_group) {
            puts("gui driver self-test: chat sound kinds lost");
            return 2;
        }
        ns->notify_beep = 1;
        ns->notify_mode = TG_GUI_NOTIFY_TITLE;
        ns->notify_away = 1;
        memset(&note, 0, sizeof(note));
        note.peer_constructor = TG_MTPROTO_PEER_USER_CONSTRUCTOR;
        note.peer_id_hi = 5UL;
        note.peer_id_lo = 1UL;
        nd.on_notification(nd.ctx, &note);
        note.silent = 1;
        nd.on_notification(nd.ctx, &note);
        if (tg_gui_notify_total(ns) != 2 ||
            !tg_gui_notify_ring_take(ns, 100UL, 100UL) ||
            tg_gui_notify_ring_take(ns, 100UL, 100UL)) {
            puts("gui driver self-test: mixed burst lost its chime or count");
            return 2;
        }
        note.silent = 0;
        note.is_out = 1;
        nd.on_notification(nd.ctx, &note);
        if (tg_gui_notify_total(ns) != 2 || ns->notify_seq != 2UL ||
            tg_gui_notify_ring_take(ns, 200UL, 200UL)) {
            puts("gui driver self-test: own message notified");
            return 2;
        }
        note.is_out = 0;
        note.silent = 1;
        nd.on_notification(nd.ctx, &note);
        if (tg_gui_notify_total(ns) != 3 ||
            tg_gui_notify_ring_take(ns, 200UL, 200UL)) {
            puts("gui driver self-test: silent message rang or lost its count");
            return 2;
        }
        note.silent = 0;
        note.peer_constructor = TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR;
        note.peer_id_lo = 2UL;
        nd.on_notification(nd.ctx, &note);
        if (tg_gui_notify_total(ns) != 4 ||
            tg_gui_notify_ring_take(ns, 200UL, 200UL)) {
            puts("gui driver self-test: default channel rang or lost its count");
            return 2;
        }
        ns->ctx_visible = 1;
        ns->ctx_chat = 2;
        nd.on_chat_list_changed(nd.ctx, rows, 2);
        if (ns->ctx_visible || ns->ctx_chat != 0) {
            puts("gui driver self-test: chat menu retained stale row indices");
            return 2;
        }
    }

    /* Read receipts: own messages flip "sent" -> "seen" as the peer's read
       cursor advances (monotonically); incoming and unsent rows carry no mark. */
    {
        tg_gui_state *rs = tg_gui_test_scratch_state();
        tg_gui_chat_driver rg;
        tg_chat_driver rd;
        tg_chat_message_row row;

        memset(rs, 0, sizeof(*rs));
        tg_gui_chat_driver_bind(&rg, rs, &rd);

        memset(&row, 0, sizeof(row));
        row.has_time = 1;
        row.local_epoch = 1700000000UL;
        row.own_label = "Io";
        row.is_out = 1;
        row.id = 100UL;
        row.text = "primo";
        rd.on_message(rd.ctx, &row);
        row.id = 200UL;
        row.text = "secondo";
        rd.on_message(rd.ctx, &row);
        row.is_out = 0;
        row.id = 150UL;
        row.sender = "Mario";
        row.text = "in arrivo";
        rd.on_message(rd.ctx, &row);

        if (rs->messages[0].read_state != TG_GUI_READ_SENT ||
            rs->messages[1].read_state != TG_GUI_READ_SENT ||
            rs->messages[2].read_state != TG_GUI_READ_NONE) {
            puts("gui driver self-test: initial read_state wrong");
            return 2;
        }
        /* Peer reads up to #100: only own #100 becomes "seen". */
        if (tg_gui_driver_set_read_outbox_max(&rg, 100UL) == 0 ||
            rs->messages[0].read_state != TG_GUI_READ_SEEN ||
            rs->messages[1].read_state != TG_GUI_READ_SENT ||
            rs->messages[2].read_state != TG_GUI_READ_NONE) {
            puts("gui driver self-test: read cursor 100 wrong");
            return 2;
        }
        /* The cursor only advances: a stale lower value changes nothing. */
        if (tg_gui_driver_set_read_outbox_max(&rg, 50UL) != 0) {
            puts("gui driver self-test: read cursor must not regress");
            return 2;
        }
        /* Peer reads up to #250: own #200 also becomes "seen". */
        if (tg_gui_driver_set_read_outbox_max(&rg, 250UL) == 0 ||
            rs->messages[1].read_state != TG_GUI_READ_SEEN) {
            puts("gui driver self-test: read cursor 250 wrong");
            return 2;
        }
        /* Re-applying the same cursor reports no change (no spurious repaint). */
        if (tg_gui_driver_set_read_outbox_max(&rg, 250UL) != 0) {
            puts("gui driver self-test: idempotent cursor must report no change");
            return 2;
        }
        /* Switching chats resets the cursor so a smaller value can take hold. */
        tg_gui_driver_reset_read_outbox(&rg);
        if (rs->open_read_outbox_max != 0UL) {
            puts("gui driver self-test: reset must clear the read cursor");
            return 2;
        }
        /* The optimistic echo now carries the server id returned by
           messages.sendMessage, so it starts "sent" with a real id. */
        tg_gui_driver_append_own(&rg, "eco", "Io", 0, 400UL);
        if (rs->messages[rs->message_count - 1].read_state != TG_GUI_READ_SENT ||
            rs->messages[rs->message_count - 1].id != 400UL) {
            puts("gui driver self-test: optimistic echo state wrong");
            return 2;
        }
        if (!tg_gui_driver_has_unseen_own(&rg)) {
            puts("gui driver self-test: echo must count as unseen-own");
            return 2;
        }
        /* Peer reads up to the echo's id -> it promotes to "seen" IN PLACE (the
           0.0.4 real-time double-check; previously id==0 blocked this). */
        if (tg_gui_driver_set_read_outbox_max(&rg, 400UL) == 0 ||
            rs->messages[rs->message_count - 1].read_state != TG_GUI_READ_SEEN) {
            puts("gui driver self-test: echo must promote to seen via sent_id");
            return 2;
        }
        if (tg_gui_driver_has_unseen_own(&rg)) {
            puts("gui driver self-test: no unseen-own after read");
            return 2;
        }
    }

    /* A reply without a server quote shows its target's sender and text;
       a target not yet loaded leaves a stand-in it fills when it arrives. */
    {
        tg_gui_state *rs = tg_gui_test_scratch_state();
        tg_gui_chat_driver rg;
        tg_chat_driver rd;
        tg_chat_message_row row;

        memset(rs, 0, sizeof(*rs));
        tg_gui_chat_driver_bind(&rg, rs, &rd);
        memset(&row, 0, sizeof(row));
        row.is_group = 1;
        row.sender = "Anna";
        row.id = 100UL;
        row.text = "[Photo]";
        rd.on_message(rd.ctx, &row);
        row.sender = "Marco";
        row.id = 101UL;
        row.text = "bella";
        row.reply_to_id = 100UL;
        rd.on_message(rd.ctx, &row);
        if (rs->message_count != 2 ||
            strcmp(rs->messages[1].reply_text, "Anna: [Photo]") != 0 ||
            rs->messages[1].reply_pending) {
            puts("gui driver self-test: a reply to a photo must name it");
            return 2;
        }
        row.id = 102UL;
        row.text = "e questa?";
        row.reply_to_id = 50UL;
        rd.on_message(rd.ctx, &row);
        if (strcmp(rs->messages[2].reply_text, TG_GUI_REPLY_UNSEEN) != 0 ||
            !rs->messages[2].reply_pending) {
            puts("gui driver self-test: an unseen target needs the stand-in");
            return 2;
        }
        {   /* read on its own it fills the reply and is not shown */
            tg_gui_chat_driver fg;
            tg_chat_driver fd;
            tg_chat_message_row found;

            memset(&found, 0, sizeof(found));
            found.is_group = 1;
            found.sender = "Carla";
            found.id = 50UL;
            found.text = "prima\ncosa";
            tg_gui_reply_driver_bind(&fg, rs, &fd);
            fd.on_message(fd.ctx, &found);
            if (rs->message_count != 3 || rs->messages[2].reply_pending ||
                strcmp(rs->messages[2].reply_text, "Carla: prima cosa") != 0) {
                puts("gui driver self-test: a quoted message read alone");
                return 2;
            }
            rs->messages[2].reply_pending = 1U; /* for what follows */
        }
        rg.prepend_at = 0;
        rg.prepend_allow_drop = 1;
        row.sender = "Anna";
        row.id = 50UL;
        row.text = "riga\nvecchia";
        row.reply_to_id = 0UL;
        rd.on_message(rd.ctx, &row);
        rg.prepend_at = -1;
        if (rs->message_count != 4 ||
            strcmp(rs->messages[3].reply_text, "Anna: riga vecchia") != 0 ||
            rs->messages[3].reply_pending) {
            puts("gui driver self-test: an older target must fill its reply");
            return 2;
        }
        row.id = 103UL;
        row.text = "citata";
        row.reply_to_id = 100UL;
        row.reply_quote = "solo questo";
        rd.on_message(rd.ctx, &row);
        if (strcmp(rs->messages[4].reply_text, "solo questo") != 0) {
            puts("gui driver self-test: a server quote wins over the target");
            return 2;
        }
    }

    /* Find in chat: hits land in the sidebar newest first, on one line, the
       row's index being the message id; service rows are left out. */
    {
        tg_gui_state *ss = tg_gui_test_scratch_state();
        tg_gui_chat_driver sg;
        tg_chat_driver sd;
        tg_chat_message_row row;

        memset(ss, 0, sizeof(*ss));
        ss->today = 1700000000UL / TG_GUI_DAY_SECONDS + 1UL;
        tg_gui_search_driver_bind(&sg, ss, &sd);
        memset(&row, 0, sizeof(row));
        row.is_group = 1;
        row.sender = "anna";
        row.id = 300UL;
        row.text = "prima\nriga";
        row.has_time = 1;
        row.local_epoch = 1700000000UL - 3UL * TG_GUI_DAY_SECONDS;
        sd.on_message(sd.ctx, &row);
        row.is_service = 1;
        row.id = 305UL;
        row.text = "Anna joined";
        sd.on_message(sd.ctx, &row);
        row.is_service = 0;
        row.is_out = 1;
        row.own_label = "Io";
        row.id = 310UL;
        row.text = "\034ciao\034";
        row.local_epoch = 1700000000UL; /* today, 22:13 */
        sd.on_message(sd.ctx, &row);
        if (ss->chat_count != 2 || ss->chats[0].index != 310UL ||
            ss->chats[1].index != 300UL ||
            strcmp(ss->chats[0].name, "Io") != 0 ||
            strcmp(ss->chats[0].preview, "ciao") != 0 ||
            strcmp(ss->chats[0].time, "22:13") != 0 ||
            strcmp(ss->chats[1].name, "anna") != 0 ||
            strcmp(ss->chats[1].preview, "prima riga") != 0 ||
            strcmp(ss->chats[1].time, "11/11") != 0 ||
            ss->chats[1].initials[0] != 'A') {
            puts("gui driver self-test: search hits newest first, one line");
            return 2;
        }
        if (tg_gui_driver_index_of(&sg, 300UL) != -1) {
            puts("gui driver self-test: hits are not transcript messages");
            return 2;
        }
        /* A later page of hits goes under the ones listed, its newest
           first; a full list takes no more and loses none. */
        sg.prepend_at = 2;
        row.is_out = 0;
        row.sender = "bea";
        row.id = 200UL;
        row.text = "vecchio";
        sd.on_message(sd.ctx, &row);
        row.id = 250UL;
        row.text = "meno vecchio";
        sd.on_message(sd.ctx, &row);
        if (ss->chat_count != 4 || ss->chats[0].index != 310UL ||
            ss->chats[1].index != 300UL || ss->chats[2].index != 250UL ||
            ss->chats[3].index != 200UL ||
            strcmp(ss->chats[3].preview, "vecchio") != 0) {
            puts("gui driver self-test: a later page of hits is misplaced");
            return 2;
        }
        ss->chat_count = TG_GUI_MAX_CHATS;
        row.id = 100UL;
        sd.on_message(sd.ctx, &row);
        if (ss->chat_count != TG_GUI_MAX_CHATS ||
            ss->chats[2].index != 250UL || ss->chats[0].index != 310UL) {
            puts("gui driver self-test: a full hit list took another page");
            return 2;
        }
        ss->chat_count = 4;
        sg.prepend_at = -1;
    }

    /* A live message while the ring holds an older stretch (after a jump to
       a hit) is counted for the jump button, not glued to the old page. */
    {
        tg_gui_state *ls = tg_gui_test_scratch_state();
        tg_gui_chat_driver lg;
        tg_chat_driver ld;
        tg_chat_message_row row;

        memset(ls, 0, sizeof(*ls));
        tg_gui_chat_driver_bind(&lg, ls, &ld);
        memset(&row, 0, sizeof(row));
        row.sender = "Anna";
        row.id = 40UL;
        row.text = "vecchio";
        ld.on_message(ld.ctx, &row);
        ls->newest_dropped = 1;
        row.id = 900UL;
        row.text = "nuovo";
        ld.on_message(ld.ctx, &row);
        if (ls->message_count != 1 || ls->unread_below != 1 ||
            tg_gui_driver_index_of(&lg, 40UL) != 0) {
            puts("gui driver self-test: no live message on a stale ring");
            return 2;
        }
    }

    /* Multi-device dedup/reconcile: with include_outgoing the open-chat poll
       re-delivers our own messages; the driver must not double them. */
    {
        tg_gui_state *ds = tg_gui_test_scratch_state();
        tg_gui_chat_driver dg;
        tg_chat_driver dd;
        tg_chat_message_row row;

        memset(ds, 0, sizeof(*ds));
        tg_gui_chat_driver_bind(&dg, ds, &dd);

        /* Echo of a 1:1 send (server id known) + a re-fetch of it via the poll. */
        tg_gui_driver_append_own(&dg, "ciao", "Io", 0, 500UL);
        if (ds->messages[0].time[0] != '\0') {
            puts("gui driver self-test: an echo starts without a time");
            return 2;
        }
        memset(&row, 0, sizeof(row));
        row.own_label = "Io";
        row.is_out = 1;
        row.id = 500UL;
        row.text = "ciao";
        row.has_time = 1;
        row.local_epoch = 1700000000UL; /* 22:13 */
        dd.on_message(dd.ctx, &row); /* same id -> deduped */
        if (ds->message_count != 1) {
            puts("gui driver self-test: re-fetched own echo must dedup by id");
            return 2;
        }
        if (strcmp(ds->messages[0].time, "22:13") != 0) {
            puts("gui driver self-test: the re-fetch must give the echo its time");
            return 2;
        }
        /* the send's own answer gives it at once, before any poll */
        tg_gui_driver_append_own(&dg, "subito", "Io", 0, 501UL);
        tg_gui_driver_set_sent_time(&dg, 501UL, 1700000000UL);
        tg_gui_driver_set_sent_time(&dg, 0UL, 1700003600UL);
        if (ds->message_count != 2 ||
            strcmp(ds->messages[1].time, "22:13") != 0 ||
            ds->messages[1].day != ds->messages[0].day) {
            puts("gui driver self-test: the time of a message just sent");
            return 2;
        }
        ds->message_count = 1;
        /* A message sent from ANOTHER session (unknown id) -> appended. */
        row.id = 600UL;
        row.text = "da altro device";
        dd.on_message(dd.ctx, &row);
        if (ds->message_count != 2 || ds->messages[1].id != 600UL) {
            puts("gui driver self-test: other-session outgoing must append");
            return 2;
        }
        /* Group-send fallback: echo with no server id yet (sent_id 0), then the
           poll brings the real id -> reconcile onto the echo, no duplicate. */
        tg_gui_driver_append_own(&dg, "gruppo", "Io", 0, 0UL);
        if (ds->message_count != 3 || ds->messages[2].id != 0UL) {
            puts("gui driver self-test: id-less echo setup wrong");
            return 2;
        }
        row.id = 700UL;
        row.text = "gruppo";
        dd.on_message(dd.ctx, &row);
        if (ds->message_count != 3 || ds->messages[2].id != 700UL) {
            puts("gui driver self-test: id-less echo must reconcile by text");
            return 2;
        }
        if (strcmp(ds->messages[2].time, "22:13") != 0) {
            puts("gui driver self-test: a reconciled echo must take its time");
            return 2;
        }
        /* Edit: update a shown message's text by id (ds has ids 500,600,700).
           Transcript mutations must invalidate any drag-selection snapshot. */
        {
            unsigned long gen;

            gen = ds->msg_gen;
            if (tg_gui_driver_update_text(&dg, 600UL, "modificato") != 1 ||
                strcmp(ds->messages[1].text, "modificato") != 0 ||
                ds->msg_gen != gen + 1UL ||
                tg_gui_driver_update_text(&dg, 999UL, "x") != 0) {
                puts("gui driver self-test: edit update_text wrong");
                return 2;
            }
            gen = ds->msg_gen;
            if (tg_gui_driver_update_text_utf8(
                    &dg, 600UL, "pi\xc3\xb9 recente") != 1 ||
                strcmp(ds->messages[1].text, "pi\xf9 recente") != 0 ||
                ds->msg_gen != gen + 1UL) {
                puts("gui driver self-test: UTF-8 edit conversion wrong");
                return 2;
            }
        }
        /* Delete: drop by id, shifting the tail up; the highlighted row
           stays on its message and a reply to the gone one is dropped. */
        {
            unsigned long gen;

            gen = ds->msg_gen;
            ds->selected_msg = 2; /* 700 */
            ds->reply_to_id = 500UL;
            strcpy(ds->reply_sender, "Ada");
            strcpy(ds->reply_snippet, "ciao");
            if (tg_gui_driver_remove_by_id(&dg, 500UL) != 1 ||
                ds->message_count != 2 || ds->messages[0].id != 600UL ||
                ds->msg_gen != gen + 1UL ||
                tg_gui_driver_remove_by_id(&dg, 999UL) != 0) {
                puts("gui driver self-test: delete remove_by_id wrong");
                return 2;
            }
            if (ds->selected_msg != 1 || ds->reply_to_id != 0UL ||
                ds->reply_sender[0] != '\0' || ds->reply_snippet[0] != '\0') {
                puts("gui driver self-test: delete left selection or reply");
                return 2;
            }
            ds->selected_msg = 0; /* 600 */
            if (tg_gui_driver_remove_by_id(&dg, 600UL) != 1 ||
                ds->message_count != 1 || ds->messages[0].id != 700UL ||
                ds->selected_msg != -1) {
                puts("gui driver self-test: deleting the highlighted row");
                return 2;
            }
        }
    }

    /* The text's character set (tg_charset.h): Polish in Latin-2,
       Russian in Amiga-1251, a letter the set lacks without its accent or
       in Latin letters, and Latin-1 as before. */
    {
        int saved = tg_charset_current();
        char out[64];
        int ok;

        tg_charset_select(TG_CHARSET_LATIN2);
        tg_gui_driver_text_from_utf8(out, sizeof(out),
                                     "Za\xc5\xbc\xc3\xb3\xc5\x82\xc4\x87 "
                                     "\xc3\xa0");
        ok = strcmp(out, "Za\xbf\xf3\xb3\xe6 a") == 0;
        tg_charset_select(TG_CHARSET_AMIGA1251);
        tg_gui_driver_text_from_utf8(out, sizeof(out),
                                     "\xd0\x9f\xd1\x80\xd0\xb8 \xc3\xa9");
        ok = ok && strcmp(out, "\xcf\xf0\xe8 e") == 0;
        tg_charset_select(TG_CHARSET_LATIN1);
        tg_gui_driver_text_from_utf8(out, sizeof(out),
                                     "\xc5\x82\xc3\xa0 \xd0\x9f\xd1\x80\xd0\xb8");
        ok = ok && strcmp(out, "l\xe0 Pri") == 0;
        tg_charset_select(saved);
        if (!ok) {
            printf("gui driver self-test: a letter in the wrong set [%s]\n",
                   out);
            return 2;
        }
    }

    puts("gui driver self-test: ok (messages + chat list + receipts)");
    return 0;
}
#endif /* !TG_NO_SELFTEST */
