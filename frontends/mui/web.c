/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * One page of the web over an encrypted connection.
 */

#include "web.h"

#include <stdio.h>
#include <string.h>

#include "tg_net.h"
#include "tg_version.h"

long web_body(char *answer, unsigned long len)
{
    unsigned long k;

    answer[len] = '\0';
    if (len < 12UL || strncmp(answer, "HTTP/1.", 7) != 0 ||
        strncmp(answer + 8, " 200", 4) != 0) {
        return WEB_REFUSED;
    }
    for (k = 12UL; k + 3UL < len; ++k) {
        if (memcmp(answer + k, "\r\n\r\n", 4U) == 0) {
            len -= k + 4UL;
            memmove(answer, answer + k + 4UL, (size_t)len + 1U);
            return (long)len;
        }
    }
    return WEB_REFUSED;
}

#if defined(__MORPHOS__)

#include <netdb.h>
#include <openssl/ssl.h>
#include <proto/exec.h>
#include <proto/socket.h>

#define WEB_CERTIFICATES "MOSSYS:Data/SSL/curl-ca-bundle.crt"
#define WEB_SECONDS 10UL
#define WEB_CHUNK 4096

typedef struct web_line {
    tg_net_connection net;
    SSL *ssl;
    BIO *in; /* what came, still encrypted */
    BIO *out;
} web_line;

/* The library's stubs end the program when it is not there: a look first. */
static int web_ready(void)
{
    static int is = -1;

    if (is < 0) {
        struct Library *lib =
            OpenLibrary((CONST_STRPTR) "openssl3.library", 0);

        is = lib != 0;
        if (lib != 0) {
            CloseLibrary(lib);
        }
    }
    return is;
}

static int web_flush(web_line *w)
{
    char bytes[WEB_CHUNK];
    unsigned long sent;
    int n;

    while ((n = BIO_read(w->out, bytes, sizeof(bytes))) > 0) {
        if (tg_net_send(&w->net, bytes, (unsigned long)n, &sent, 0, 0UL) !=
                TG_NET_OK ||
            sent != (unsigned long)n) {
            return 0;
        }
    }
    return 1;
}

/* What the last answer of the library asks for: 1 = go on. */
static int web_more(web_line *w, int answer)
{
    char bytes[WEB_CHUNK];
    unsigned long got = 0UL;
    int why = SSL_get_error(w->ssl, answer);

    if (!web_flush(w) || why != SSL_ERROR_WANT_READ ||
        tg_net_recv(&w->net, bytes, sizeof(bytes), &got, 0, 0UL) !=
            TG_NET_OK || got == 0UL) {
        return 0;
    }
    return BIO_write(w->in, bytes, (int)got) == (int)got;
}

static long web_talk(web_line *w, const char *host, const char *path,
                     char *out, unsigned long size)
{
    char ask[1024];
    unsigned long len = 0UL;
    int n;

    if (strlen(host) + strlen(path) + 224U > sizeof(ask)) {
        return WEB_REFUSED;
    }
    while ((n = SSL_do_handshake(w->ssl)) != 1) {
        if (!web_more(w, n)) {
            return WEB_SILENT;
        }
    }
    if (SSL_get_verify_result(w->ssl) != X509_V_OK) {
        return WEB_SILENT;
    }
    sprintf(ask, "GET %s HTTP/1.0\r\nHost: %s\r\n"
                 "User-Agent: " TG_APP_NAME "/" TG_VERSION " (MorphOS; "
                 "+https://github.com/kaffeine1/telegram-amiga)\r\n"
                 "Accept-Encoding: identity\r\nConnection: close\r\n\r\n",
            path, host);
    if (SSL_write(w->ssl, ask, (int)strlen(ask)) != (int)strlen(ask) ||
        !web_flush(w)) {
        return WEB_SILENT;
    }
    while (len + 1UL < size) {
        n = SSL_read(w->ssl, out + len, (int)(size - 1UL - len));
        if (n > 0) {
            len += (unsigned long)n;
        } else if (!web_more(w, n)) {
            return len == 0UL ? WEB_SILENT : web_body(out, len);
        }
    }
    return WEB_REFUSED; /* more than there is room for */
}

static long web_secure(web_line *w, const char *host, const char *path,
                       char *out, unsigned long size)
{
    SSL_CTX *all = SSL_CTX_new(TLS_client_method());
    long got = WEB_NO_WAY;

    if (all == 0) {
        return got;
    }
    SSL_CTX_set_verify(all, SSL_VERIFY_PEER, 0);
    if (SSL_CTX_load_verify_locations(all, WEB_CERTIFICATES, 0) == 1 &&
        (w->ssl = SSL_new(all)) != 0) {
        w->in = BIO_new(BIO_s_mem());
        w->out = BIO_new(BIO_s_mem());
        if (w->in != 0 && w->out != 0) {
            SSL_set_bio(w->ssl, w->in, w->out); /* they are its own now */
            SSL_set_connect_state(w->ssl);
            if (SSL_set_tlsext_host_name(w->ssl, host) == 1 &&
                SSL_set1_host(w->ssl, host) == 1) {
                got = web_talk(w, host, path, out, size);
            }
        } else {
            BIO_free(w->in);
            BIO_free(w->out);
        }
        SSL_free(w->ssl);
    }
    SSL_CTX_free(all);
    return got;
}

long web_get(const char *host, const char *path, char *out,
             unsigned long size)
{
    unsigned long patience = tg_net_connect_timeout_seconds();
    struct hostent *there;
    char address[16];
    web_line w;
    long got = WEB_SILENT;

    if (!web_ready()) {
        return WEB_NO_WAY;
    }
    memset(&w, 0, sizeof(w));
    /* by its number: a name would not go through the proxy */
    there = gethostbyname((void *)host);
    if (there == 0 || there->h_length != 4 || there->h_addr_list[0] == 0) {
        return WEB_SILENT;
    }
    sprintf(address, "%u.%u.%u.%u",
            (unsigned int)(unsigned char)there->h_addr_list[0][0],
            (unsigned int)(unsigned char)there->h_addr_list[0][1],
            (unsigned int)(unsigned char)there->h_addr_list[0][2],
            (unsigned int)(unsigned char)there->h_addr_list[0][3]);
    tg_net_set_connect_timeout_seconds(WEB_SECONDS);
    if (tg_net_connect(&w.net, address, "443", 0, 0UL) == TG_NET_OK) {
        got = web_secure(&w, host, path, out, size);
        tg_net_close(&w.net);
    }
    tg_net_set_connect_timeout_seconds(patience);
    return got;
}

#else

long web_get(const char *host, const char *path, char *out,
             unsigned long size)
{
    (void)host;
    (void)path;
    (void)out;
    (void)size;
    return WEB_NO_WAY;
}

#endif
