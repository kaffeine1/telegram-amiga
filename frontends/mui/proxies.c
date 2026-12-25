/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "proxies.h"

#include "tg_locale.h"

#include <stdio.h>
#include <string.h>

/* The rows' words live as long as the rows. */
static char proxies_sub[TG_PROXY_MAX][64];

int proxies_is_page(int page)
{
    return page == PROXIES_PAGE;
}

const char *proxies_title(void)
{
    return TG_STR(MSG_M_PROXY);
}

const char *proxies_kind(int kind)
{
    return kind == TG_PROXY_SOCKS5 ? "SOCKS5"
           : kind == TG_PROXY_HTTP ? "HTTP"
                                   : "MTProto";
}

void proxies_name(const tg_proxy *p, char *out, unsigned long size)
{
    char port[8];
    unsigned long n;

    sprintf(port, ":%u", p->port & 0xffffU);
    tg_locale_format(out, size, "%s", p->host);
    n = (unsigned long)strlen(out);
    if (n + sizeof(port) > size) {
        n = size - sizeof(port);
    }
    strcpy(out + n, port);
}

static const char *proxies_why(int why)
{
    switch (why) {
    case TG_PROXY_WHY_NAME: return TG_STR(MSG_ST_PROXY_WHY_NAME);
    case TG_PROXY_WHY_AWAY: return TG_STR(MSG_ST_PROXY_WHY_AWAY);
    case TG_PROXY_WHY_PASSWORD: return TG_STR(MSG_ST_PROXY_WHY_PASSWORD);
    case TG_PROXY_WHY_REFUSED: return TG_STR(MSG_ST_PROXY_WHY_REFUSED);
    case TG_PROXY_WHY_OTHER: return TG_STR(MSG_ST_PROXY_WHY_OTHER);
    case TG_PROXY_WHY_SILENT: return TG_STR(MSG_ST_PROXY_WHY_SILENT);
    default: return TG_STR(MSG_ST_PROXY_STOPPED);
    }
}

const char *proxies_line(void)
{
    int why;
    int state = tg_proxy_state(&why);

    return state == TG_PROXY_FAILED   ? proxies_why(why)
           : state == TG_PROXY_TRYING ? TG_STR(MSG_ST_PROXY_CONNECTING)
                                      : "";
}

/* What there is to say of the k-th; 1 = it answers. */
static int proxies_state(int k)
{
    char *out = proxies_sub[k];
    unsigned long size = sizeof(proxies_sub[0]);
    unsigned long ms = 0UL;
    int state = tg_proxy_checked(k, &ms);
    int why = 0;
    int own = k == tg_proxy_in_use() ? tg_proxy_state(&why) : TG_PROXY_OFF;

    if (own == TG_PROXY_FAILED) { /* why is worth more than that */
        tg_locale_format(out, size, "%s", proxies_why(why));
        return 0;
    }
    if (state == TG_PROXY_ONLINE) {
        tg_locale_format(out, size, TG_STR(MSG_M_PROXY_ONLINE), ms);
        return 1;
    }
    if (own == TG_PROXY_ONLINE) {
        tg_locale_format(out, size, "%s", TG_STR(MSG_G_SEEN_ONLINE));
        return 1;
    }
    tg_locale_format(out, size, "%s",
                     state == TG_PROXY_FAILED ? TG_STR(MSG_M_PROXY_AWAY)
                                              : TG_STR(MSG_M_PROXY_TRYING));
    return 0;
}

void proxies_rows(settings *set)
{
    char name[64];
    dv_info_row *row;
    int n = tg_proxy_count();
    int k;

    row = settings_add(set, DV_INFO_SWITCH, PROXIES_USE, DV_ICON_SHIELD,
                       TG_STR(MSG_M_PROXY_USE));
    row->on = tg_proxy_in_use() >= 0;
    (void)settings_add(set, DV_INFO_MORE, PROXIES_ADD, DV_ICON_LINK,
                       TG_STR(MSG_M_PROXY_ADD));
    if (n == 0) {
        return;
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; k < n; ++k) {
        const tg_proxy *p = tg_proxy_at(k);

        proxies_name(p, name, sizeof(name));
        row = settings_add(set, DV_INFO_PERSON, 1 + k,
                           k == tg_proxy_in_use() ? DV_ICON_CHECK
                                                  : DV_ICON_SHIELD,
                           name);
        row->online = proxies_state(k);
        row->sub = proxies_sub[k];
        strcpy(row->value, proxies_kind(p->kind));
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    row = settings_add(set, DV_INFO_FIELD, 0, -1, "");
    row->text = TG_STR(MSG_M_PROXY_HINT); /* longer than a row's copy */
}

int proxies_do(int id)
{
    if (id == PROXIES_ADD || (id == PROXIES_USE && tg_proxy_count() == 0)) {
        return PROXIES_KINDS;
    }
    if (id == PROXIES_USE) {
        tg_proxy_use(tg_proxy_in_use() >= 0 ? -1 : tg_proxy_chosen());
        return PROXIES_NEW;
    }
    if (id < 1 || id > tg_proxy_count()) {
        return PROXIES_DONE;
    }
    if (id - 1 == tg_proxy_in_use() &&
        tg_proxy_state(0) != TG_PROXY_FAILED) {
        return PROXIES_DONE;
    }
    tg_proxy_use(id - 1); /* or once more, without the wait */
    return PROXIES_NEW;
}

int proxies_link(const char *url, tg_proxy *p, char *ask, unsigned long size)
{
    char name[TG_PROXY_TEXT_MAX + 8];
    char what[TG_PROXY_TEXT_MAX + 24];
    int rc = tg_proxy_from_link(url, p);

    if (rc == TG_PROXY_NO) {
        return 0;
    }
    if (rc != TG_PROXY_GOOD) {
        tg_locale_format(ask, size, "%s",
                         rc == TG_PROXY_HIDDEN
                             ? TG_STR(MSG_ST_PROXY_HIDDEN)
                             : TG_STR(MSG_ST_PROXY_BAD_LINK));
        return -1;
    }
    proxies_name(p, name, sizeof(name));
    sprintf(what, "%s (%s)", name, proxies_kind(p->kind));
    tg_locale_format(ask, size, TG_STR(MSG_M_PROXY_ASK), what);
    return 1;
}

/* A word as it was typed, whole or not at all. */
static int proxies_copy(char out[TG_PROXY_TEXT_MAX], const char *text)
{
    if (strlen(text) >= TG_PROXY_TEXT_MAX) {
        return 0;
    }
    strcpy(out, text);
    return 1;
}

const char *proxies_typed(tg_proxy *p, int kind, const char *server,
                          const char *port, const char *a, const char *b)
{
    unsigned long n = 0UL;
    int rc;

    memset(p, 0, sizeof(*p));
    p->kind = kind;
    while (*port >= '0' && *port <= '9' && n < 65536UL) {
        n = n * 10UL + (unsigned long)(*port++ - '0');
    }
    while (*port == ' ') {
        ++port;
    }
    if (*port != '\0' || n == 0UL || n > 65535UL ||
        !proxies_copy(p->host, server)) {
        return TG_STR(MSG_ST_PROXY_SERVER);
    }
    p->port = (unsigned int)n;
    n = (unsigned long)strlen(p->host);
    while (n > 0UL && p->host[n - 1UL] == ' ') {
        p->host[--n] = '\0';
    }
    if (!tg_proxy_good_host(p->host)) {
        return TG_STR(MSG_ST_PROXY_SERVER);
    }
    if (kind == TG_PROXY_MTPROTO) {
        rc = tg_proxy_read_secret(a, p);
        return rc == TG_PROXY_GOOD     ? 0
               : rc == TG_PROXY_HIDDEN ? TG_STR(MSG_ST_PROXY_HIDDEN)
                                       : TG_STR(MSG_ST_PROXY_SECRET);
    }
    return proxies_copy(p->user, a) && proxies_copy(p->pass, b)
               ? 0
               : TG_STR(MSG_ST_PROXY_WHY_PASSWORD);
}
