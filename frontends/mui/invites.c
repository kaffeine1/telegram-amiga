/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See invites.h.
 */

#include "invites.h"

#include "column.h"
#include "tg_gui_driver.h"
#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

static struct {
    char hash[INVITES_WORD];
    char sub[TG_GUI_NAME_MAX];
    tg_gui_invite is;
} invites;

/* What follows `start` in `url`, whatever the case of its letters; 0 = it
   does not begin so. */
static const char *invites_after(const char *url, const char *start)
{
    for (; *start != '\0'; ++start, ++url) {
        char c = *url;

        if (c >= 'A' && c <= 'Z') {
            c = (char)(c - 'A' + 'a');
        }
        if (c != *start) {
            return 0;
        }
    }
    return url;
}

/* The value of `key` in "a=1&b=2", 0 = it has none. */
static const char *invites_value(const char *query, const char *key)
{
    unsigned long n = (unsigned long)strlen(key);

    while (query != 0 && *query != '\0') {
        if (strncmp(query, key, (size_t)n) == 0 && query[n] == '=') {
            return query + n + 1UL;
        }
        query = strchr(query, '&');
        query = query != 0 ? query + 1 : 0;
    }
    return 0;
}

/* Letters, digits, '_' and '-' up to the link's end: 1 = that is all it is. */
static int invites_word(char *out, const char *from)
{
    unsigned long n = 0UL;

    while (from != 0 && n + 1UL < INVITES_WORD &&
           ((*from >= '0' && *from <= '9') || (*from >= 'a' && *from <= 'z') ||
            (*from >= 'A' && *from <= 'Z') || *from == '_' ||
            *from == '-')) {
        out[n++] = *from++;
    }
    out[n] = '\0';
    return n > 0UL && (*from == '\0' || *from == '?' || *from == '&' ||
                       *from == '#' || (*from == '/' && from[1] == '\0'));
}

/* A number of 63 bits at the most; what is after it, 0 = there is none. */
static const char *invites_number(const char *p, unsigned long *hi,
                                  unsigned long *lo)
{
    int digits = 0;

    *hi = *lo = 0UL;
    while (p != 0 && *p >= '0' && *p <= '9' && digits < 18) {
        unsigned long low = (*lo & 0xffffUL) * 10UL +
                            (unsigned long)(*p - '0');
        unsigned long mid = (*lo >> 16) * 10UL + (low >> 16);

        *hi = (*hi * 10UL + (mid >> 16)) & 0xffffffffUL;
        *lo = ((mid & 0xffffUL) << 16) | (low & 0xffffUL);
        ++digits;
        ++p;
    }
    return digits > 0 ? p : 0;
}

/* t.me/c/<chat>/<message>, or <chat>/<topic>/<message>. */
static int invites_post(const char *p, invites_link *out)
{
    unsigned long hi;
    unsigned long lo;
    int k;

    p = invites_number(p, &out->id_hi, &out->id_lo);
    for (k = 0; k < 2 && p != 0 && *p == '/' && p[1] >= '0' && p[1] <= '9';
         ++k) {
        p = invites_number(p + 1, &hi, &lo);
        out->message = hi == 0UL && lo <= 0x7fffffffUL ? lo : 0UL;
    }
    return p != 0 && (out->id_hi | out->id_lo) != 0UL &&
           (*p == '\0' || *p == '?' || *p == '#' || *p == '/');
}

/* A chat's id, all there is of it: 1 = that is what it was. */
static int invites_id(const char *p, invites_link *out)
{
    p = invites_number(p, &out->id_hi, &out->id_lo);
    return p != 0 && (*p == '\0' || *p == '&' || *p == '#' || *p == '?') &&
           (out->id_hi | out->id_lo) != 0UL;
}

/* 1 = the word is in "a&b=2" by itself. */
static int invites_has(const char *query, const char *word)
{
    unsigned long n = (unsigned long)strlen(word);

    while (query != 0) {
        if (strncmp(query, word, (size_t)n) == 0 &&
            (query[n] == '\0' || query[n] == '&' || query[n] == '#' ||
             query[n] == '=')) {
            return 1;
        }
        query = strchr(query, '&');
        query = query != 0 ? query + 1 : 0;
    }
    return 0;
}

/* tg://boost?domain=name or ?channel=1; t.me/boost/name, t.me/boost?c=1,
   t.me/name?boost, t.me/c/1?boost. */
static int invites_boost(const char *p, int app, invites_link *out)
{
    const char *q = invites_after(p, app ? "boost?" : "boost");

    if (app) {
        return q != 0 && (invites_id(invites_value(q, "channel"), out) ||
                          invites_word(out->word, invites_value(q, "domain")));
    }
    if (q != 0 && *q == '/' && q[1] != '\0' && q[1] != '?') {
        return invites_word(out->word, q + 1);
    }
    if (q != 0 && (*q == '?' || (*q == '/' && q[1] == '?'))) {
        return invites_id(invites_value(strchr(q, '?') + 1, "c"), out);
    }
    q = strchr(p, '?');
    if (q == 0 || !invites_has(q + 1, "boost")) {
        return 0;
    }
    q = invites_after(p, "c/");
    return q != 0 ? invites_id(q, out) : invites_word(out->word, p);
}

int invites_read(const char *url, invites_link *out)
{
    static const char *const host[] = {"t.me/", "telegram.me/",
                                       "telegram.dog/"};
    static const struct {
        const char *path;
        const char *app; /* after tg:// */
        const char *key;
        int kind;
    } form[] = {{"+", "join?", "invite", INVITES_CHAT},
                {"joinchat/", "join?", "invite", INVITES_CHAT},
                {"addstickers/", "addstickers?", "set", INVITES_SET},
                {"addemoji/", "addemoji?", "set", INVITES_EMOJI}};
    const char *p = invites_after(url, "tg://");
    const char *q;
    int app = p != 0;
    int k;

    memset(out, 0, sizeof(*out));
    if (!app) {
        q = invites_after(url, "https://");
        q = q != 0 ? q : invites_after(url, "http://");
        q = q != 0 ? q : url;
        for (k = 0; k < 3 && p == 0; ++k) {
            p = invites_after(q, host[k]);
        }
    }
    if (p == 0) {
        return INVITES_NOT;
    }
    if (invites_boost(p, app, out)) {
        return out->kind = INVITES_BOOST;
    }
    memset(out, 0, sizeof(*out));
    for (k = 0; k < 4; ++k) {
        q = invites_after(p, app ? form[k].app : form[k].path);
        if (q == 0) {
            continue;
        }
        if (!invites_word(out->word,
                          app ? invites_value(q, form[k].key) : q)) {
            return INVITES_NOT;
        }
        if (form[k].kind == INVITES_CHAT && !app && *p == '+' &&
            strspn(out->word, "0123456789") == strlen(out->word)) {
            return INVITES_NOT; /* a phone number: t.me/+39... */
        }
        return out->kind = form[k].kind;
    }
    if (app) {
        q = invites_after(p, "privatepost?");
        p = invites_number(invites_value(q, "channel"), &out->id_hi,
                           &out->id_lo);
        if (p == 0 || (out->id_hi | out->id_lo) == 0UL) {
            return INVITES_NOT;
        }
        if (invites_number(invites_value(q, "post"), &out->message,
                           &out->message) == 0 ||
            out->message > 0x7fffffffUL) {
            out->message = 0UL;
        }
        return out->kind = INVITES_POST;
    }
    q = invites_after(p, "c/");
    if (q != 0 && invites_post(q, out)) {
        return out->kind = INVITES_POST;
    }
    return INVITES_NOT;
}

/* Why Telegram did not. */
static void invites_said(tg_gui_state *state, int rc, const char *why)
{
    char *out = state->status;
    unsigned long size = sizeof(state->status);

    if (rc != -2) {
        column_plain(out, size, TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else if (strncmp(why, "INVITE_HASH_", 12) == 0) {
        column_plain(out, size, TG_STR(MSG_ST_M_INVITE_DEAD));
    } else if (strcmp(why, "CHANNELS_TOO_MUCH") == 0 ||
               strcmp(why, "USERS_TOO_MUCH") == 0) {
        column_plain(out, size, TG_STR(MSG_ST_M_NO_MORE));
    } else {
        tg_locale_format(out, size, TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                         why[0] != '\0' ? why
                                        : TG_STR(MSG_ST_NO_REASON_GIVEN));
    }
}

void invites_show(const tg_gui_invite *invite)
{
    invites.is = *invite;
    if (invite->members == 0UL) {
        invites.sub[0] = '\0';
    } else if (invite->members == 1UL) {
        tg_locale_format(invites.sub, sizeof(invites.sub), "%s",
                         invite->channel ? TG_STR(MSG_M_SUBSCRIBER_ONE)
                                         : TG_STR(MSG_M_MEMBER_ONE));
    } else {
        tg_locale_format(invites.sub, sizeof(invites.sub),
                         invite->channel ? TG_STR(MSG_M_SUBSCRIBERS)
                                         : TG_STR(MSG_M_MEMBERS),
                         invite->members);
    }
}

int invites_open(settings *set, tg_gui_state *state, const char *hash)
{
    static tg_gui_invite is;
    char why[48];
    int rc = tg_gui_session_invite_look(hash, &is, why, sizeof(why), stdout);

    if (rc != 0) {
        invites_said(state, rc, why);
        return 0;
    }
    if (is.already) {
        if (tg_gui_session_invite_open(stdout) == 0) {
            return 2;
        }
        invites_said(state, -1, "");
        return 0;
    }
    strcpy(invites.hash, hash);
    invites_show(&is);
    set->page = INVITES_PAGE;
    return 1;
}

const char *invites_title(void)
{
    return TG_STR(MSG_W_INVITE_LINK);
}

const char *invites_go(void)
{
    return invites.is.paid      ? 0
           : invites.is.request ? TG_STR(MSG_M_ASK_TO_JOIN)
                                : TG_STR(MSG_G_JOIN);
}

void invites_rows(settings *set)
{
    const tg_gui_invite *is = &invites.is;
    const char *name = is->title[0] != '\0' ? is->title : "?";
    dv_info_row *row = settings_add(set, DV_INFO_COVER, 0, -1, name);

    row->sub = invites.sub;
    row->color = is->color;
    row->id_hi = is->id_hi;
    row->id_lo = is->id_lo;
    row->on = is->verified;
    tg_gui_driver_initials(row->initials, sizeof(row->initials), name);
    if (is->about[0] != '\0') {
        settings_add(set, DV_INFO_FIELD, 0, DV_INFO_NO_ICON, "")->text =
            is->about;
    }
    if (is->paid || is->request) {
        settings_add(set, DV_INFO_FIELD, 0, DV_ICON_INFO, "")->text =
            is->paid      ? TG_STR(MSG_M_INVITE_PAID)
            : is->channel ? TG_STR(MSG_M_INVITE_CHANNEL_ASKS)
                          : TG_STR(MSG_M_INVITE_GROUP_ASKS);
    }
}

int invites_join(tg_gui_state *state)
{
    char why[48];
    int rc;

    state->status[0] = '\0';
    rc = tg_gui_session_invite_join(invites.hash, why, sizeof(why), stdout);
    if (rc < 0) {
        invites_said(state, rc, why);
    }
    return rc == 0 ? 1 : rc == 1 ? 2 : 0;
}
