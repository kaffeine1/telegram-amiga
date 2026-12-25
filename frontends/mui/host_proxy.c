/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Tries core/tg_proxy.c through tg_net.c, as the program uses them, against
 * the proxies of scripts/proxy-test.py. Host only: scripts/proxy-test.sh.
 */
#undef main /* the program's own is another name in this build */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "tg_net.h"
#include "tg_platform.h"
#include "tg_proxy.h"

#define DC2 "149.154.167.50" /* asked of our proxies, never of the network */

enum { P_SOCKS, P_NAMED, P_REFUSES, P_HTTP, P_MTPROTO, P_SILENT, P_OTHER,
       P_CLOSED, PORTS };

void tg_gui_frontend_home(int leave); /* accounts.c is not here */
void tg_gui_frontend_home(int leave)
{
    (void)leave;
}

static unsigned int port[PORTS];
static int bad;
static int waits;      /* how often the window had its turn */
static int stop_after; /* the user's click, 0 = never */

static void check(const char *what, int good)
{
    printf("%s: %s\n", what, good ? "ok" : "FAILED");
    bad += !good;
}

static int waiting(void)
{
    struct timespec t;

    t.tv_sec = 0;
    t.tv_nsec = 5000000L;
    (void)nanosleep(&t, 0);
    return ++waits == stop_after;
}

static void use(int kind, int at, const char *user, const char *pass,
                const char *secret)
{
    static tg_proxy p;

    while (tg_proxy_count() > 0) {
        tg_proxy_drop(0);
    }
    memset(&p, 0, sizeof(p));
    p.kind = kind;
    p.port = port[at];
    strcpy(p.host, "127.0.0.1");
    strcpy(p.user, user);
    strcpy(p.pass, pass);
    if (secret[0] != '\0') {
        (void)tg_proxy_read_secret(secret, &p);
    }
    tg_proxy_use(tg_proxy_put(-1, &p));
}

static int all(tg_net_connection *c, int out, unsigned char *data,
               unsigned long n)
{
    unsigned long at = 0UL;

    while (at < n) {
        unsigned long part = 0UL;
        tg_net_status st =
            out ? tg_net_send(c, data + at, n - at, &part, 0, 0UL)
                : tg_net_recv(c, data + at, n - at, &part, 0, 0UL);

        if (st != TG_NET_OK) {
            return 0;
        }
        at += part;
    }
    return 1;
}

/* Packets of many sizes, out and back, on one connection. */
static int echo(void)
{
    static const unsigned long size[7] = {40UL,   56UL,    504UL,  520UL,
                                          4104UL, 40008UL, 88UL};
    static unsigned char out[40100];
    static unsigned char in[40100];
    tg_net_connection c;
    unsigned char head[4];
    unsigned long k;
    int n;

    if (tg_net_connect(&c, DC2, "443", 0, 0UL) != TG_NET_OK) {
        return 0;
    }
    head[0] = 0xefU;
    if (!all(&c, 1, head, 1UL)) {
        return 0;
    }
    for (n = 0; n < 7; ++n) {
        unsigned long words = size[n] / 4UL;
        unsigned long h = words < 0x7fUL ? 1UL : 4UL;

        for (k = 0UL; k < size[n]; ++k) {
            out[4 + k] = (unsigned char)(k * 31UL + 1UL + (unsigned long)n);
        }
        out[4UL - h] = (unsigned char)(h == 1UL ? words : 0x7fUL);
        if (h == 4UL) {
            out[1] = (unsigned char)(words & 0xffUL);
            out[2] = (unsigned char)((words >> 8) & 0xffUL);
            out[3] = (unsigned char)(words >> 16);
        }
        if (!all(&c, 1, out + 4 - h, size[n] + h) ||
            !all(&c, 0, in + 4 - h, size[n] + h) ||
            memcmp(in + 4 - h, out + 4 - h, size[n] + h) != 0) {
            tg_net_close(&c);
            return 0;
        }
    }
    /* an error is four bytes and no message */
    memset(out, 0, 24);
    out[0] = 6U;
    out[17] = 4U;
    memset(out + 21, 0xff, 4);
    n = all(&c, 1, out, 25UL) && all(&c, 0, in, 5UL) && in[0] == 1U &&
        in[1] == 0x6cU && in[2] == 0xfeU && in[3] == 0xffU &&
        tg_net_poll_readable(&c, 0, 0UL) == 0;
    tg_net_close(&c);
    return n && tg_proxy_state(0) == TG_PROXY_ONLINE;
}

/* It does not work: why, in how many seconds, and the next one at once. */
static int fails(int why, int least, int most)
{
    time_t since = time(0);
    tg_net_connection c;
    unsigned char b[2];
    int now;
    int took;

    if (tg_net_connect(&c, DC2, "443", 0, 0UL) == TG_NET_OK) {
        b[0] = 0xefU;
        (void)all(&c, 1, b, 1UL);
        if (all(&c, 0, b, 1UL)) {
            return 0;
        }
        tg_net_close(&c);
    }
    took = (int)(time(0) - since);
    if (tg_proxy_state(&now) != TG_PROXY_FAILED || now != why ||
        took < least || took > most) {
        printf("  state %d, why %d, %d s\n", tg_proxy_state(0), now, took);
        return 0;
    }
    since = time(0);
    return !tg_proxy_due() &&
           tg_net_connect(&c, DC2, "443", 0, 0UL) != TG_NET_OK &&
           time(0) - since <= 1;
}

static void checks(void)
{
    static const int kind[4] = {TG_PROXY_SOCKS5, TG_PROXY_MTPROTO,
                                TG_PROXY_SOCKS5, TG_PROXY_HTTP};
    static const int at[4] = {P_SOCKS, P_MTPROTO, P_CLOSED, P_SILENT};
    static tg_proxy p;
    time_t since = time(0);
    int turns = 0;
    int k;
    int good = 1;

    while (tg_proxy_count() > 0) {
        tg_proxy_drop(0);
    }
    for (k = 0; k < 4; ++k) {
        memset(&p, 0, sizeof(p));
        p.kind = kind[k];
        p.port = port[at[k]];
        strcpy(p.host, "127.0.0.1");
        (void)tg_proxy_read_secret("dd000102030405060708090a0b0c0d0e0f", &p);
        if (kind[k] != TG_PROXY_MTPROTO) {
            p.secret_size = 0U;
        }
        (void)tg_proxy_put(-1, &p);
    }
    tg_proxy_check_all();
    while (time(0) - since < 14 && tg_proxy_checked(3, 0) == TG_PROXY_TRYING) {
        ++turns;
        (void)tg_proxy_check_step();
        (void)waiting();
    }
    for (k = 0; k < 4; ++k) {
        unsigned long ms = 0UL;
        int state = tg_proxy_checked(k, &ms);

        printf("  %d: %s, %lu ms\n", k,
               state == TG_PROXY_ONLINE ? "online" : "not available", ms);
        good &= state == (k < 2 ? TG_PROXY_ONLINE : TG_PROXY_FAILED) &&
                (k >= 2 || (ms > 0UL && ms < 2000UL));
    }
    check("the checks of a list", good && turns > 100);
    tg_proxy_check_end();
}

int main(int argc, char **argv)
{
    static const char secret[] = "000102030405060708090a0b0c0d0e0f";
    tg_net_connection c;
    time_t since;
    int k;

    if (argc != PORTS + 1) {
        return 2;
    }
    for (k = 0; k < PORTS; ++k) {
        port[k] = (unsigned int)atoi(argv[k + 1]);
    }
    tg_net_set_connect_timeout_seconds(12UL);
    for (k = 0; k < 2; ++k) { /* without a window, and with one */
        printf(k == 0 ? "no window\n" : "with a window\n");
        use(TG_PROXY_SOCKS5, P_SOCKS, "", "", "");
        check("SOCKS5", echo());
        use(TG_PROXY_SOCKS5, P_NAMED, "a user", "p:ss/%&", "");
        check("SOCKS5 with a password, a byte at a time", echo());
        use(TG_PROXY_HTTP, P_HTTP, "a user", "p:ss/%&", "");
        check("HTTP CONNECT with a password", echo());
        use(TG_PROXY_MTPROTO, P_MTPROTO, "", "", secret);
        check("MTProto", echo());
        tg_proxy_set_wait(waiting);
    }
    use(TG_PROXY_SOCKS5, P_NAMED, "a user", "wrong", "");
    check("a wrong password (SOCKS5)", fails(TG_PROXY_WHY_PASSWORD, 0, 1));
    use(TG_PROXY_SOCKS5, P_NAMED, "", "", "");
    check("no password (SOCKS5)", fails(TG_PROXY_WHY_PASSWORD, 0, 1));
    use(TG_PROXY_HTTP, P_HTTP, "a user", "wrong", "");
    check("a wrong password (HTTP)", fails(TG_PROXY_WHY_PASSWORD, 0, 1));
    use(TG_PROXY_SOCKS5, P_REFUSES, "", "", "");
    check("one that does not reach it", fails(TG_PROXY_WHY_REFUSED, 0, 1));
    use(TG_PROXY_SOCKS5, P_OTHER, "", "", "");
    check("something else", fails(TG_PROXY_WHY_OTHER, 0, 1));
    use(TG_PROXY_SOCKS5, P_CLOSED, "", "", "");
    check("nobody there", fails(TG_PROXY_WHY_AWAY, 0, 1));
    use(TG_PROXY_HTTP, P_SILENT, "", "", "");
    waits = 0;
    check("one that is silent", fails(TG_PROXY_WHY_AWAY, 9, 11));
    check("the window's turns meanwhile", waits > 500);
    use(TG_PROXY_MTPROTO, P_MTPROTO, "", "",
        "ff0102030405060708090a0b0c0d0e0f");
    waits = 0;
    check("another secret", fails(TG_PROXY_WHY_SILENT, 9, 11));
    check("the window's turns meanwhile", waits > 500);
    use(TG_PROXY_SOCKS5, P_SILENT, "", "", "");
    waits = 0;
    stop_after = 50;
    check("a click ends the wait", fails(TG_PROXY_WHY_STOPPED, 0, 1));
    use(TG_PROXY_MTPROTO, P_MTPROTO, "", "",
        "ff0102030405060708090a0b0c0d0e0f");
    waits = 0;
    check("and the one for an answer", fails(TG_PROXY_WHY_STOPPED, 0, 1));
    stop_after = 0;
    use(TG_PROXY_SOCKS5, P_SOCKS, "", "", "");
    check("another one works at once", echo());
    tg_proxy_use(-1);
    since = time(0);
    k = tg_proxy_for(DC2);
    check("none in use", !k && tg_proxy_state(0) == TG_PROXY_OFF);
    /* and without one the connection is plain, to a port of ours */
    {
        char text[8];

        sprintf(text, "%u", port[P_SILENT]);
        k = tg_net_connect(&c, "127.0.0.1", text, 0, 0UL) == TG_NET_OK &&
            c.link == 0;
        tg_net_close(&c);
        check("a plain connection", k && time(0) - since <= 1);
    }
    checks();
    puts(bad ? "proxy test: FAILED" : "proxy test: ok");
    return bad != 0;
}
