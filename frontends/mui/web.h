/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * One page of the web over an encrypted connection, with the system's own
 * openssl3.library: opened when it is needed the first time, and nothing is
 * read from a server whose certificate is not good.
 */
#ifndef AMIGRAM_MUI_WEB_H
#define AMIGRAM_MUI_WEB_H

#define WEB_NO_WAY (-1L)  /* this system cannot do it */
#define WEB_SILENT (-2L)  /* not reached, or its certificate is not good */
#define WEB_REFUSED (-3L) /* it answered something else, or too much */

/* https://host/path into out, with a 0 after it: its length, or one of the
   above. */
long web_get(const char *host, const char *path, char *out,
             unsigned long size);
/* What follows the header of an answer so long, brought to its beginning:
   its length, or WEB_REFUSED. */
long web_body(char *answer, unsigned long len);

#endif
