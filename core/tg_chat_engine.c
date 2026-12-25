/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Driver-agnostic chat-session model. See tg_chat_engine.h. Owns the updates
 * cursor, the /diff flag and the cross-chat notification queue (collected by
 * the MTProto parsers in tg_mtproto_probe.c, consumed by the renderer). The
 * notification ops live here, generic and NULL-safe, so they can be unit-tested
 * on the host independently of the wire parsers.
 */

#include "tg_chat_engine.h"

#include <stdio.h>
#include <string.h>

unsigned long tg_reaction_codepoint(const tg_reaction *reaction)
{
    return (unsigned long)reaction->emoji[0] |
           ((unsigned long)reaction->emoji[1] << 8) |
           ((unsigned long)reaction->emoji[2] << 16);
}

unsigned long tg_reaction_count(const tg_reaction *reaction)
{
    return (unsigned long)reaction->count[0] |
           ((unsigned long)reaction->count[1] << 8) |
           ((unsigned long)reaction->count[2] << 16) |
           ((unsigned long)reaction->count[3] << 24);
}

void tg_reaction_set(tg_reaction *reaction, unsigned long cp,
                     unsigned long count, int chosen)
{
    int i;

    if (cp > 0x10ffffUL) cp = 0UL;
    if (count > 2147483647UL) count = 2147483647UL;
    for (i = 0; i < 4; ++i) {
        reaction->count[i] = (unsigned char)(count & 255UL);
        count >>= 8;
        if (i < 3) {
            reaction->emoji[i] = (unsigned char)(cp & 255UL);
            cp >>= 8;
        }
    }
    reaction->chosen = (unsigned char)(chosen != 0);
}

#if defined(TG_GUI_DEVICES_APART)
int tg_reaction_custom(const tg_reaction *reaction, unsigned long *id_hi,
                       unsigned long *id_lo)
{
    unsigned long id[2] = {0UL, 0UL};
    int i;

    for (i = 0; i < 8; ++i) {
        id[i / 4] = (id[i / 4] << 8) | (unsigned long)reaction->custom[i];
    }
    if (id_hi != 0) *id_hi = id[0];
    if (id_lo != 0) *id_lo = id[1];
    return id[0] != 0UL || id[1] != 0UL;
}

int tg_reaction_paid(const tg_reaction *reaction)
{
    unsigned long hi;
    unsigned long lo;

    return tg_reaction_custom(reaction, &hi, &lo) &&
           hi == TG_REACTION_PAID_ID && lo == TG_REACTION_PAID_ID;
}

void tg_reaction_custom_set(tg_reaction *reaction, unsigned long id_hi,
                            unsigned long id_lo)
{
    int i;

    for (i = 3; i >= 0; --i) {
        reaction->custom[i] = (unsigned char)(id_hi & 255UL);
        reaction->custom[i + 4] = (unsigned char)(id_lo & 255UL);
        id_hi >>= 8;
        id_lo >>= 8;
    }
}

int tg_reaction_same(const tg_reaction *a, const tg_reaction *b)
{
    return memcmp(a->emoji, b->emoji, sizeof(a->emoji)) == 0 &&
           memcmp(a->custom, b->custom, sizeof(a->custom)) == 0 &&
           (tg_reaction_codepoint(a) != 0UL || tg_reaction_custom(a, 0, 0));
}

int tg_reaction_own_with(const tg_reactions *reactions,
                         const tg_reaction *what, int most, tg_reaction *out,
                         int *off)
{
    int n = 0;
    int i;

    *off = 0;
    for (i = 0; i < (int)reactions->count && i < TG_REACTION_MAX; ++i) {
        const tg_reaction *r = &reactions->items[i];

        if (!r->chosen) continue;
        if (tg_reaction_same(r, what)) {
            *off = 1;
        } else if (n < TG_REACTION_OWN_MAX &&
                   tg_reaction_same(r, r) && !tg_reaction_paid(r)) {
            /* one it can name */
            out[n++] = *r;
        }
    }
    if (!*off) {
        while (n > 0 && n >= most) {
            --n;
            memmove(out, out + 1, (size_t)n * sizeof(*out));
        }
        out[n++] = *what;
    } else if (most == 1) {
        n = 0; /* there was but the one */
    }
    return n;
}
#endif

/* The sheet has single scalars. Accept their optional presentation selector,
   but never turn half of a compound emoji into a different reaction. */
unsigned long tg_reaction_parse_emoji(const char *text)
{
    const unsigned char *s = (const unsigned char *)text;
    unsigned long cp;
    int n;
    int i;

    if (s[0] < 0x80U) { cp = s[0]; n = 1; }
    else if (s[0] >= 0xc2U && s[0] < 0xe0U) { cp = s[0] & 31U; n = 2; }
    else if (s[0] < 0xf0U && s[0] >= 0xe0U) { cp = s[0] & 15U; n = 3; }
    else if (s[0] >= 0xf0U && s[0] <= 0xf4U) { cp = s[0] & 7U; n = 4; }
    else return 0UL;
    if (cp == 0UL && n == 1) return 0UL;
    for (i = 1; i < n; ++i) {
        if ((s[i] & 0xc0U) != 0x80U) return 0UL;
        cp = (cp << 6) | (s[i] & 63U);
    }
    if ((n == 2 && cp < 0x80UL) || (n == 3 && cp < 0x800UL) ||
        (n == 4 && cp < 0x10000UL) || cp > 0x10ffffUL ||
        (cp >= 0xd800UL && cp <= 0xdfffUL)) return 0UL;
    if (s[n] != 0U && strcmp((const char *)s + n, "\xef\xb8\x8f") != 0)
        return 0UL;
    return cp;
}

int tg_reaction_encode(unsigned long cp, char *out)
{
    if (out == 0) return 0;
    if (cp >= 0x80UL && cp < 0x800UL) {
        out[0] = (char)(0xc0UL | (cp >> 6));
        out[1] = (char)(0x80UL | (cp & 0x3fUL));
        out[2] = '\0';
    } else if (cp >= 0x800UL && cp < 0x10000UL &&
               (cp < 0xd800UL || cp > 0xdfffUL)) {
        out[0] = (char)(0xe0UL | (cp >> 12));
        out[1] = (char)(0x80UL | ((cp >> 6) & 0x3fUL));
        out[2] = (char)(0x80UL | (cp & 0x3fUL));
        out[3] = '\0';
    } else if (cp >= 0x10000UL && cp <= 0x10ffffUL) {
        out[0] = (char)(0xf0UL | (cp >> 18));
        out[1] = (char)(0x80UL | ((cp >> 12) & 0x3fUL));
        out[2] = (char)(0x80UL | ((cp >> 6) & 0x3fUL));
        out[3] = (char)(0x80UL | (cp & 0x3fUL));
        out[4] = '\0';
    } else {
        out[0] = '\0';
        return 0;
    }
    return 1;
}

unsigned long tg_reaction_choice_cp(const tg_reactions *reactions,
                                    unsigned long cp)
{
    int i;

    if (reactions == 0) return cp;
    for (i = 0; i < reactions->count && i < TG_REACTION_MAX; ++i) {
        if (reactions->items[i].chosen &&
            tg_reaction_codepoint(&reactions->items[i]) == cp)
            return 0UL;
    }
    return cp;
}

int tg_reactions_add_recent(tg_reactions *reactions, unsigned long cp,
                            unsigned long id_hi, unsigned long id_lo)
{
    int found = -1;
    int i;
    int k;

    if (reactions == 0 || (id_hi == 0UL && id_lo == 0UL) ||
        reactions->recent_count >= TG_REACTION_RECENT_MAX)
        return 0;
    for (i = 0; i < reactions->count && i < TG_REACTION_MAX; ++i) {
        if (tg_reaction_codepoint(&reactions->items[i]) != cp) continue;
        /* two custom emoji share codepoint 0: whose chip is unknown */
        if (found >= 0) return 0;
        found = i;
    }
    if (found < 0) return 0;
    k = reactions->recent_count++;
    reactions->recent_item[k] = (unsigned char)found;
    for (i = 0; i < 4; ++i) {
        reactions->recent_id[k][i] =
            (unsigned char)((id_hi >> (24 - 8 * i)) & 255UL);
        reactions->recent_id[k][4 + i] =
            (unsigned char)((id_lo >> (24 - 8 * i)) & 255UL);
    }
    return 1;
}

int tg_reactions_recent(const tg_reactions *reactions, int k, int *item,
                        unsigned long *id_hi, unsigned long *id_lo)
{
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    int i;

    if (reactions == 0 || k < 0 || k >= reactions->recent_count ||
        k >= TG_REACTION_RECENT_MAX)
        return 0;
    for (i = 0; i < 4; ++i) {
        hi = (hi << 8) | reactions->recent_id[k][i];
        lo = (lo << 8) | reactions->recent_id[k][4 + i];
    }
    if (item != 0) *item = reactions->recent_item[k];
    if (id_hi != 0) *id_hi = hi;
    if (id_lo != 0) *id_lo = lo;
    return 1;
}

int tg_reactions_faces(const tg_reactions *reactions)
{
    unsigned long total = 0UL;
    int i;

    if (reactions == 0 || reactions->count == 0 ||
        reactions->recent_count == 0)
        return 0;
    for (i = 0; i < reactions->count && i < TG_REACTION_MAX; ++i)
        total += tg_reaction_count(&reactions->items[i]);
    if (total > TG_REACTION_RECENT_MAX ||
        total != (unsigned long)reactions->recent_count)
        return 0;
    /* each chip holds as many faces as its count */
    for (i = 0; i < reactions->count && i < TG_REACTION_MAX; ++i) {
        unsigned long n = 0UL;
        int k;

        for (k = 0; k < reactions->recent_count; ++k)
            if (reactions->recent_item[k] == (unsigned char)i) ++n;
        if (n != tg_reaction_count(&reactions->items[i])) return 0;
    }
    return 1;
}

unsigned long tg_reaction_default(int index)
{
    static const unsigned long cps[TG_REACTION_DEFAULTS] = {
        0x1f44dUL, 0x2764UL, 0x1f525UL, 0x1f923UL, 0x1f631UL,
        0x1f622UL, 0x1f389UL, 0x1f64fUL, 0x1f44fUL, 0x1f44cUL
    };
    return index >= 0 && index < TG_REACTION_DEFAULTS ? cps[index] : 0UL;
}

const char *tg_reaction_name(int index)
{
    static const char *const names[TG_REACTION_DEFAULTS] = {
        "Thumbs up", "Heart", "Fire", "Laughing", "Shocked",
        "Sad", "Party", "Pray", "Clap", "OK"
    };
    return index >= 0 && index < TG_REACTION_DEFAULTS ? names[index] : "";
}

const char *tg_reaction_utf8(int index)
{
    static const char *const emoji[TG_REACTION_DEFAULTS] = {
        "\xf0\x9f\x91\x8d", "\xe2\x9d\xa4", "\xf0\x9f\x94\xa5",
        "\xf0\x9f\xa4\xa3", "\xf0\x9f\x98\xb1", "\xf0\x9f\x98\xa2",
        "\xf0\x9f\x8e\x89", "\xf0\x9f\x99\x8f", "\xf0\x9f\x91\x8f",
        "\xf0\x9f\x91\x8c"
    };
    return index >= 0 && index < TG_REACTION_DEFAULTS ? emoji[index] : "";
}

/* The single-codepoint standard reactions, as the Bot API lists them under
   ReactionTypeEmoji (core.telegram.org/bots/api, 2026-10-26), in its order.
   Anything else is REACTION_INVALID in every chat: tears of joy and an open
   mouth were, before this list. The names are what the text client's
   /react reads; the defaults keep the names they had there. */
static const struct {
    unsigned long cp;
    const char *name;
} tg_reaction_standard_table[TG_REACTION_STANDARD] = {
    {0x2764UL, "heart"}, {0x1f44dUL, "up"}, {0x1f44eUL, "down"},
    {0x1f525UL, "fire"}, {0x1f970UL, "love"}, {0x1f44fUL, "clap"},
    {0x1f601UL, "grin"}, {0x1f914UL, "think"}, {0x1f92fUL, "mindblown"},
    {0x1f631UL, "surprise"}, {0x1f92cUL, "swear"}, {0x1f622UL, "sad"},
    {0x1f389UL, "party"}, {0x1f929UL, "starstruck"}, {0x1f92eUL, "vomit"},
    {0x1f4a9UL, "poo"}, {0x1f64fUL, "pray"}, {0x1f44cUL, "ok"},
    {0x1f54aUL, "dove"}, {0x1f921UL, "clown"}, {0x1f971UL, "yawn"},
    {0x1f974UL, "woozy"}, {0x1f60dUL, "hearteyes"}, {0x1f433UL, "whale"},
    {0x1f31aUL, "moon"}, {0x1f32dUL, "hotdog"}, {0x1f4afUL, "hundred"},
    {0x1f923UL, "laugh"}, {0x26a1UL, "zap"}, {0x1f34cUL, "banana"},
    {0x1f3c6UL, "trophy"}, {0x1f494UL, "broken"}, {0x1f928UL, "eyebrow"},
    {0x1f610UL, "neutral"}, {0x1f353UL, "strawberry"},
    {0x1f37eUL, "champagne"}, {0x1f48bUL, "kiss"}, {0x1f595UL, "finger"},
    {0x1f608UL, "devil"}, {0x1f634UL, "sleep"}, {0x1f62dUL, "cry"},
    {0x1f913UL, "nerd"}, {0x1f47bUL, "ghost"}, {0x1f440UL, "eyes"},
    {0x1f383UL, "pumpkin"}, {0x1f648UL, "seenoevil"}, {0x1f607UL, "angel"},
    {0x1f628UL, "fear"}, {0x1f91dUL, "handshake"}, {0x270dUL, "write"},
    {0x1f917UL, "hug"}, {0x1fae1UL, "salute"}, {0x1f385UL, "santa"},
    {0x1f384UL, "tree"}, {0x2603UL, "snowman"}, {0x1f485UL, "nails"},
    {0x1f92aUL, "zany"}, {0x1f5ffUL, "moai"}, {0x1f192UL, "cool"},
    {0x1f498UL, "cupid"}, {0x1f649UL, "hearnoevil"}, {0x1f984UL, "unicorn"},
    {0x1f618UL, "blowkiss"}, {0x1f48aUL, "pill"}, {0x1f64aUL, "speaknoevil"},
    {0x1f60eUL, "sunglasses"}, {0x1f47eUL, "alien"}, {0x1f937UL, "shrug"},
    {0x1f621UL, "angry"}
};

unsigned long tg_reaction_standard(int index)
{
    return index >= 0 && index < TG_REACTION_STANDARD
               ? tg_reaction_standard_table[index].cp : 0UL;
}

const char *tg_reaction_standard_name(int index)
{
    return index >= 0 && index < TG_REACTION_STANDARD
               ? tg_reaction_standard_table[index].name : "";
}

unsigned long tg_reaction_standard_find(const char *name)
{
    int i;

    if (name == 0) return 0UL;
    for (i = 0; i < TG_REACTION_STANDARD; ++i) {
        if (strcmp(name, tg_reaction_standard_table[i].name) == 0)
            return tg_reaction_standard_table[i].cp;
    }
    return 0UL;
}

int tg_reaction_choice(const tg_reactions *reactions, int index)
{
    int i;

    if (index < 0 || index >= TG_REACTION_DEFAULTS) return -2;
    for (i = 0; i < reactions->count && i < TG_REACTION_MAX; ++i) {
        if (reactions->items[i].chosen &&
            tg_reaction_codepoint(&reactions->items[i]) == tg_reaction_default(index))
            return -1;
    }
    return index;
}

void tg_chat_notify_reset(tg_chat_notify *notify, int armed)
{
    unsigned long i;

    if (notify == 0) {
        return;
    }
    notify->count = 0UL;
    notify->dropped = 0UL;
    notify->recent_pos = 0UL;
    for (i = 0UL; i < TG_CHAT_NOTIFY_RECENT; ++i) {
        notify->recent_ids[i] = 0UL;
    }
    notify->armed = armed;
}

int tg_chat_notify_seen(tg_chat_notify *notify, unsigned long message_id)
{
    unsigned long i;

    if (notify == 0) {
        return 1; /* no queue: tell the caller to skip */
    }
    if (message_id == 0UL) {
        return 0;
    }
    for (i = 0UL; i < TG_CHAT_NOTIFY_RECENT; ++i) {
        if (notify->recent_ids[i] == message_id) {
            return 1;
        }
    }
    notify->recent_ids[notify->recent_pos] = message_id;
    notify->recent_pos = (notify->recent_pos + 1UL) % TG_CHAT_NOTIFY_RECENT;
    return 0;
}

tg_chat_notify_entry *tg_chat_notify_claim(tg_chat_notify *notify)
{
    tg_chat_notify_entry *entry;

    if (notify == 0) {
        return 0;
    }
    if (notify->count >= TG_CHAT_NOTIFY_MAX) {
        ++notify->dropped;
        return 0;
    }
    entry = &notify->queue[notify->count];
    /* A reused slot must not keep the preceding message's sender, nor its
       forum topic. */
    entry->sender_name[0] = '\0';
    entry->topic_id = 0UL;
    ++notify->count;
    return entry;
}

void tg_chat_engine_init(tg_chat_engine *engine)
{
    if (engine == 0) {
        return;
    }
    memset(&engine->updates_state, 0, sizeof(engine->updates_state));
    engine->diff_enabled = 1;
    tg_chat_notify_reset(&engine->notify, 0);
}

#if !defined(TG_NO_SELFTEST)
int tg_chat_engine_self_test(void)
{
    tg_chat_engine engine;
    tg_chat_notify_entry *entry;
    unsigned int i;
    tg_reactions reactions;

    memset(&reactions, 0, sizeof(reactions));
    reactions.count = 1;
    tg_reaction_set(&reactions.items[0], 0x1f44dUL, 2147483647UL, 1);
    if (sizeof(reactions) != 62U ||
        tg_reaction_count(&reactions.items[0]) != 2147483647UL ||
        tg_reaction_choice(&reactions, 0) != -1 ||
        tg_reaction_choice(&reactions, 1) != 1) {
        puts("chat engine self-test: reaction count/toggle failed");
        return 2;
    }
    {
        /* who reacted: faces only when they stand for every count */
        tg_reactions r;
        unsigned long hi;
        unsigned long lo;
        int item;

        memset(&r, 0, sizeof(r));
        r.count = 2;
        tg_reaction_set(&r.items[0], 0x1f44dUL, 2UL, 0);
        tg_reaction_set(&r.items[1], 0x2764UL, 1UL, 1);
        if (tg_reactions_faces(&r) ||
            !tg_reactions_add_recent(&r, 0x2764UL, 0x1UL, 0x2345678aUL) ||
            !tg_reactions_add_recent(&r, 0x1f44dUL, 0UL, 77UL) ||
            tg_reactions_add_recent(&r, 0x1f525UL, 0UL, 78UL) ||
            tg_reactions_add_recent(&r, 0x1f44dUL, 0UL, 0UL) ||
            tg_reactions_faces(&r) ||
            !tg_reactions_add_recent(&r, 0x1f44dUL, 0UL, 79UL) ||
            !tg_reactions_faces(&r) ||
            tg_reactions_add_recent(&r, 0x1f44dUL, 0UL, 80UL) ||
            !tg_reactions_recent(&r, 0, &item, &hi, &lo) || item != 1 ||
            hi != 0x1UL || lo != 0x2345678aUL ||
            !tg_reactions_recent(&r, 2, &item, &hi, &lo) || item != 0 ||
            lo != 79UL || tg_reactions_recent(&r, 3, &item, &hi, &lo)) {
            puts("chat engine self-test: recent reactors failed");
            return 2;
        }
        /* one more reaction than faces, or a face on the wrong chip */
        tg_reaction_set(&r.items[0], 0x1f44dUL, 3UL, 0);
        if (tg_reactions_faces(&r)) {
            puts("chat engine self-test: faces past three");
            return 2;
        }
        tg_reaction_set(&r.items[0], 0x1f44dUL, 1UL, 0);
        tg_reaction_set(&r.items[1], 0x2764UL, 2UL, 1);
        if (tg_reactions_faces(&r)) {
            puts("chat engine self-test: faces on the wrong chip");
            return 2;
        }
        /* two custom emoji (codepoint 0): nobody's chip is known */
        memset(&r, 0, sizeof(r));
        r.count = 2;
        tg_reaction_set(&r.items[0], 0UL, 1UL, 0);
        tg_reaction_set(&r.items[1], 0UL, 1UL, 0);
        if (tg_reactions_add_recent(&r, 0UL, 0UL, 5UL)) {
            puts("chat engine self-test: custom emoji face");
            return 2;
        }
    }
    reactions.items[0].chosen = 0;
    if (tg_reaction_choice(&reactions, 0) != 0 ||
        tg_reaction_parse_emoji("\xe2\x9d\xa4\xef\xb8\x8f") != 0x2764UL ||
        tg_reaction_parse_emoji("\xf0\x9f\x91\x8d\xf0\x9f\x8f\xbb") != 0UL ||
        tg_reaction_parse_emoji("\xe2") != 0UL ||
        tg_reaction_parse_emoji("\xe0\x80\x80") != 0UL) {
        puts("chat engine self-test: reaction emoji/toggle failed");
        return 2;
    }
    {
        char utf8[8];

        reactions.items[0].chosen = 1;
        if (!tg_reaction_encode(0x2764UL, utf8) ||
            strcmp(utf8, "\xe2\x9d\xa4") != 0 ||
            !tg_reaction_encode(0x1f923UL, utf8) ||
            strcmp(utf8, "\xf0\x9f\xa4\xa3") != 0 ||
            tg_reaction_encode(0xd800UL, utf8) ||
            tg_reaction_choice_cp(&reactions,
                tg_reaction_codepoint(&reactions.items[0])) != 0UL ||
            tg_reaction_choice_cp(&reactions, 0x1f525UL) != 0x1f525UL) {
            puts("chat engine self-test: reaction encode/choice failed");
            return 2;
        }
        reactions.items[0].chosen = 0;
    }
    for (i = 0; i < TG_REACTION_DEFAULTS; ++i) {
        int listed = 0;
        int k;

        for (k = 0; k < TG_REACTION_STANDARD; ++k) {
            if (tg_reaction_standard(k) == tg_reaction_default((int)i)) {
                listed = 1;
            }
        }
        if (!listed ||
            tg_reaction_parse_emoji(tg_reaction_utf8((int)i)) !=
            tg_reaction_default((int)i) || tg_reaction_name((int)i)[0] == '\0') {
            puts("chat engine self-test: reaction defaults failed");
            return 2;
        }
    }
    {
        /* Every standard reaction has one short name, unique, that the
           text client's /react can read back; "none" is taken. */
        int k;
        int j;

        for (k = 0; k < TG_REACTION_STANDARD; ++k) {
            const char *name = tg_reaction_standard_name(k);

            if (tg_reaction_standard(k) == 0UL || name[0] == '\0' ||
                strlen(name) > 15U || strcmp(name, "none") == 0 ||
                tg_reaction_standard_find(name) != tg_reaction_standard(k)) {
                puts("chat engine self-test: standard reactions failed");
                return 2;
            }
            for (j = 0; j < k; ++j) {
                if (tg_reaction_standard(j) == tg_reaction_standard(k) ||
                    strcmp(tg_reaction_standard_name(j), name) == 0) {
                    puts("chat engine self-test: standard reactions repeat");
                    return 2;
                }
            }
        }
        if (tg_reaction_standard(TG_REACTION_STANDARD) != 0UL ||
            tg_reaction_standard_find("unknown") != 0UL) {
            puts("chat engine self-test: standard reactions bounds failed");
            return 2;
        }
    }

    /* Poison, then init must produce a clean session. */
    memset(&engine, 0xa5, sizeof(engine));
    engine.diff_enabled = 0;
    engine.updates_state.pts = 12345UL;
    engine.updates_state.qts = 6789UL;
    engine.updates_state.date = 1111UL;
    engine.updates_state.seq = 2222UL;

    tg_chat_engine_init(&engine);

    if (engine.diff_enabled != 1) {
        puts("chat engine self-test: diff flag default wrong");
        return 2;
    }
    if (engine.updates_state.pts != 0UL || engine.updates_state.qts != 0UL ||
        engine.updates_state.date != 0UL || engine.updates_state.seq != 0UL) {
        puts("chat engine self-test: cursor not zeroed");
        return 2;
    }
    if (engine.notify.count != 0UL || engine.notify.dropped != 0UL ||
        engine.notify.armed != 0) {
        puts("chat engine self-test: notify not clean after init");
        return 2;
    }

    /* Dedupe ring: first sight new, second sight a duplicate; id 0 never dedup. */
    if (tg_chat_notify_seen(&engine.notify, 100UL) != 0) {
        puts("chat engine self-test: first id reported as seen");
        return 2;
    }
    if (tg_chat_notify_seen(&engine.notify, 100UL) != 1) {
        puts("chat engine self-test: duplicate id not deduped");
        return 2;
    }
    if (tg_chat_notify_seen(&engine.notify, 0UL) != 0 ||
        tg_chat_notify_seen(&engine.notify, 0UL) != 0) {
        puts("chat engine self-test: id 0 wrongly deduped");
        return 2;
    }

    /* Overflow: claim exactly MAX entries, then the next claim drops. */
    for (i = 0U; i < TG_CHAT_NOTIFY_MAX; ++i) {
        entry = tg_chat_notify_claim(&engine.notify);
        if (entry == 0) {
            puts("chat engine self-test: claim failed before full");
            return 2;
        }
        if (entry->sender_name[0] != '\0') {
            puts("chat engine self-test: claimed slot kept its sender");
            return 2;
        }
        strcpy(entry->sender_name, "Previous sender");
        entry->is_chat = 0;
    }
    if (tg_chat_notify_claim(&engine.notify) != 0) {
        puts("chat engine self-test: claim past full did not drop");
        return 2;
    }
    if (engine.notify.count != TG_CHAT_NOTIFY_MAX || engine.notify.dropped != 1UL) {
        puts("chat engine self-test: overflow counters wrong");
        return 2;
    }
    tg_chat_notify_reset(&engine.notify, 1);
    entry = tg_chat_notify_claim(&engine.notify);
    if (entry == 0 || entry->sender_name[0] != '\0') {
        puts("chat engine self-test: reset then claim kept its sender");
        return 2;
    }

    /* NULL-safety. */
    tg_chat_notify_reset(0, 1);
    if (tg_chat_notify_seen(0, 5UL) != 1 || tg_chat_notify_claim(0) != 0) {
        puts("chat engine self-test: NULL queue not handled");
        return 2;
    }

    puts("chat engine self-test: ok (cursor, diff, notify dedupe + overflow)");
    return 0;
}
#endif /* !TG_NO_SELFTEST */
