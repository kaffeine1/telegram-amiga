/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Reaching Telegram through a proxy: SOCKS5, HTTP CONNECT, and Telegram's
 * own kind. The list of them, their file and their links; how a connection
 * is made through the one in use; and the checks that say which answer.
 *
 * tg_net.c asks here for every connection to an address, as Telegram's
 * are. One to a name (a web page, an update) does not go this way.
 */
#ifndef TG_PROXY_H
#define TG_PROXY_H

#include "tg_net.h"

#if defined(TG_GUI_DEVICES_APART)

#define TG_PROXY_FILE "data/telegram-proxy.txt" /* passwords: private */
#define TG_PROXY_MAX 12

#define TG_PROXY_SOCKS5 1
#define TG_PROXY_HTTP 2
#define TG_PROXY_MTPROTO 3

#define TG_PROXY_TEXT_MAX 128
#define TG_PROXY_LINK_MAX 1200

typedef struct tg_proxy {
    int kind;
    unsigned int port;
    char host[TG_PROXY_TEXT_MAX];
    char user[TG_PROXY_TEXT_MAX];
    char pass[TG_PROXY_TEXT_MAX];
    unsigned char secret[17]; /* of Telegram's kind */
    unsigned int secret_size; /* 16, or 17 with 0xdd before them */
} tg_proxy;

/* ---- The list ---- */

/* `path` is where every change of it is written from then on. */
void tg_proxy_load(const char *path);
int tg_proxy_count(void);
const tg_proxy *tg_proxy_at(int k); /* 0 = there is no such one */
/* Which one is in use, -1 = none; and which one would be. */
int tg_proxy_in_use(void);
int tg_proxy_chosen(void);
/* Uses it (-1 = none). The caller closes the connections there are. */
void tg_proxy_use(int k);
/* Puts it in place of the k-th, or adds it with -1, unless it is there
   already: its place, or -1 when there is no room. */
int tg_proxy_put(int k, const tg_proxy *p);
void tg_proxy_drop(int k);

/* ---- Texts ---- */

#define TG_PROXY_GOOD 1
#define TG_PROXY_NO 0        /* no link to a proxy at all */
#define TG_PROXY_BAD (-1)    /* one with something wrong in it */
#define TG_PROXY_HIDDEN (-2) /* a secret that starts with "ee": TLS in looks */

/* tg://proxy, tg://socks, https://t.me/proxy and /socks. */
int tg_proxy_from_link(const char *url, tg_proxy *p);
/* 0 = there is no link for its kind. */
int tg_proxy_to_link(const tg_proxy *p, char *out, unsigned long size);
/* As it is typed, in hexadecimal or base64. */
int tg_proxy_read_secret(const char *text, tg_proxy *p);
void tg_proxy_write_secret(const tg_proxy *p, char out[35]);
int tg_proxy_good_host(const char *host);

/* ---- How it gets on ---- */

#define TG_PROXY_OFF 0
#define TG_PROXY_TRYING 1
#define TG_PROXY_ONLINE 2
#define TG_PROXY_FAILED 3

#define TG_PROXY_WHY_NAME 1     /* its name is not known */
#define TG_PROXY_WHY_AWAY 2     /* it does not answer */
#define TG_PROXY_WHY_PASSWORD 3 /* the name or the password is wrong */
#define TG_PROXY_WHY_REFUSED 4  /* it does not let us reach Telegram */
#define TG_PROXY_WHY_OTHER 5    /* it answers, but is no such proxy */
#define TG_PROXY_WHY_SILENT 6   /* nothing comes through it */
#define TG_PROXY_WHY_STOPPED 7  /* the user did not want to wait */

/* The one in use, and why when it failed. */
int tg_proxy_state(int *why);
/* It is tried again at once, whatever happened before. */
void tg_proxy_again(void);
/* Failed, and the time to try it again has come. */
int tg_proxy_due(void);

/* Called over and over while a proxy is waited for (0 removes it), so that
   the window lives on. As tg_net_set_idle()'s, but what it returns, when
   not zero, ends the wait. */
void tg_proxy_set_wait(int (*wait)(void));

/* Asks the k-th for Telegram; no more than a few are asked at once, the
   others wait their turn. step gets on with it without waiting: 1 =
   something changed. */
void tg_proxy_check(int k);
void tg_proxy_check_all(void);
int tg_proxy_check_step(void);
void tg_proxy_check_end(void);
/* TG_PROXY_OFF = not asked yet; `ms` is how long it took. */
int tg_proxy_checked(int k, unsigned long *ms);

/* ---- For tg_net.c ---- */

int tg_proxy_for(const char *host);
tg_net_status tg_proxy_connect(tg_net_connection *connection,
                               const char *host, const char *port,
                               char *error_buffer,
                               unsigned long error_buffer_size);
tg_net_status tg_proxy_send(tg_net_connection *connection, const void *data,
                            unsigned long byte_count,
                            unsigned long *bytes_sent, char *error_buffer,
                            unsigned long error_buffer_size);
tg_net_status tg_proxy_recv(tg_net_connection *connection, void *buffer,
                            unsigned long buffer_size,
                            unsigned long *bytes_received,
                            char *error_buffer,
                            unsigned long error_buffer_size);
int tg_proxy_poll(tg_net_connection *connection, char *error_buffer,
                  unsigned long error_buffer_size);
/* Nothing came through it so far: the wait is the proxy's. */
int tg_proxy_unanswered(const tg_net_connection *connection);
/* The wait's turn: 1 = it is to end. */
int tg_proxy_wait(void);
void tg_proxy_closed(tg_net_connection *connection);

int tg_proxy_self_test(void);

#endif /* TG_GUI_DEVICES_APART */

#endif
