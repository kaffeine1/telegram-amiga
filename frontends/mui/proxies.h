/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The page of the settings about how Telegram is reached: through a proxy
 * or not, and which there are. The proxies themselves are in tg_proxy.h.
 * No toolkit here.
 */
#ifndef PROXIES_H
#define PROXIES_H

#include "settings.h"
#include "tg_proxy.h"

/* The page (settings.page) and its rows; the k-th proxy's is 1 + k. The
   numbers after the page's may be a chat's on another page: only the page
   on show says whose they are. */
#define PROXIES_PAGE 7330
#define PROXIES_USE 7331
#define PROXIES_ADD 7332

/* What is left to the window after proxies_do. */
#define PROXIES_DONE 0
#define PROXIES_NEW 1   /* Telegram is reached another way now */
#define PROXIES_KINDS 2 /* which kind to add, in a menu */

int proxies_is_page(int page);
const char *proxies_title(void);
void proxies_rows(settings *set);
int proxies_do(int id);

/* "example.org:443" */
void proxies_name(const tg_proxy *p, char *out, unsigned long size);
const char *proxies_kind(int kind);
/* What is wrong with the one in use, or that it is being tried; "" = there
   is nothing to say. */
const char *proxies_line(void);

/* A link: 0 = it leads to no proxy; 1 = `p` is the one it leads to, and
   `ask` the question before it is used; -1 = `ask` says what is wrong. */
int proxies_link(const char *url, tg_proxy *p, char *ask,
                 unsigned long size);
/* What was typed for a proxy of this kind: 0 = it is good, or what is wrong.
   `a` and `b` are the name and the password, or the secret. */
const char *proxies_typed(tg_proxy *p, int kind, const char *server,
                          const char *port, const char *a, const char *b);

#endif
