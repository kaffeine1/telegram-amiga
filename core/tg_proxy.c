/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See tg_proxy.h. Where the facts are from:
 * SOCKS5: RFC 1928, its names and passwords RFC 1929;
 * HTTP CONNECT: RFC 9110 9.3.6, Basic authorization RFC 7617;
 * Telegram's kind: core.telegram.org/mtproto/mtproto-transports, "Padded
 * intermediate" and "Transport obfuscation";
 * the links: core.telegram.org/api/links, "MTProxy links", "Socks5 proxy
 * links".
 *
 * The rest of the program speaks the abridged transport. Telegram's kind of
 * proxy may ask for the padded one, so what goes and comes through it is
 * put into the other's packets here, and nobody else knows.
 */

#if defined(TG_GUI_DEVICES_APART)

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

#include "tg_mtproto_crypto.h"
#include "tg_mtproto_dc.h"
#include "tg_mtproto_message_id.h"
#include "tg_mtproto_probe.h"
#include "tg_platform.h"
#include "tg_proxy.h"

#define PROXY_SECONDS 10 /* for the proxy to answer, and Telegram after it */
#define PROXY_STOPPED_SECONDS 30
#define PROXY_CHECKS 3     /* asked at once */
#define PROXY_LOOK_MS 250UL /* a check waits that long for a good measure */
#define PROXY_BUFFER 4096U
#define PROXY_PACKET_MAX 0x1000000UL

/* What a connection through a proxy has with it. */
typedef struct tg_proxy_link {
    int mtproto; /* what follows `since` is only used then */
    int asked;
    int answered;
    unsigned long turn;
    time_t since; /* asked */
    int broken;
    int over; /* the other end closed it */
    tg_mtproto_ctr out_ctr;
    tg_mtproto_ctr in_ctr;
    unsigned long dice;
    /* what goes: an abridged stream, read as it comes */
    unsigned char out[PROXY_BUFFER];
    unsigned int out_at;
    unsigned int out_size;
    unsigned long owed; /* the caller's bytes in `out`, not told yet */
    int begun;          /* the 0xef that starts it is gone */
    unsigned char head[4];
    unsigned int head_size;
    unsigned long left; /* of the packet */
    unsigned int pad;
    int fresh; /* only its length is in `out` */
    /* what comes, deciphered */
    unsigned char in[PROXY_BUFFER];
    unsigned int in_at;
    unsigned int in_size;
    unsigned char peek[28];
    unsigned int peeked;
    unsigned char front[28]; /* to give first: the length, how it starts */
    unsigned int front_at;
    unsigned int front_size;
    unsigned long in_left;
    unsigned long in_pad;
} tg_proxy_link;

/* What is said before the connection is ours. */
#define TALK_CONNECT 0
#define TALK_HELLO 1
#define TALK_LOGIN 2
#define TALK_REPLY 3
#define TALK_REST 4
#define TALK_HTTP 5
#define TALK_DONE 6

typedef struct tg_proxy_talk {
    tg_proxy to;
    unsigned char target[4];
    unsigned int port;
    int dc;
    tg_net_connection net;
    int step;
    int why;
    time_t since;
    unsigned char out[1024];
    unsigned int out_at;
    unsigned int out_size;
    unsigned char in[272];
    unsigned int in_size;
    unsigned int want;
    unsigned long read; /* of an HTTP answer */
} tg_proxy_talk;

typedef struct tg_proxy_test {
    tg_proxy_talk talk;
    int asked;
    unsigned long at; /* ms */
    unsigned char nonce[16];
    unsigned char in[64];
    unsigned int in_size;
} tg_proxy_test;

typedef struct tg_proxy_entry {
    tg_proxy p;
    unsigned char address[4];
    int known; /* `address` is its */
    int checked;
    unsigned long ms;
    tg_proxy_test *test;
} tg_proxy_entry;

static struct {
    tg_proxy_entry list[TG_PROXY_MAX];
    int count;
    int chosen;
    int on;
    char path[64];
    int state;
    int why;
    unsigned int fails;
    time_t again; /* not before then */
    unsigned long turn;
    int (*wait)(void);
} proxy;

/* ---- Texts ---- */

static int proxy_hex(int c)
{
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

/* A field of a link up to `end` or '&', its %XX undone: 1 = it fits, and
   has nothing in it that cannot be typed. */
static int proxy_field(const char *at, const char *end, char *out,
                       unsigned long size)
{
    unsigned long n = 0UL;

    while (at < end && *at != '&') {
        int c = (unsigned char)*at++;

        if (c == '%') {
            if (end - at < 2 || proxy_hex(at[0]) < 0 ||
                proxy_hex(at[1]) < 0) {
                return 0;
            }
            c = proxy_hex(at[0]) * 16 + proxy_hex(at[1]);
            at += 2;
        }
        if (c < 0x20 || c == 0x7f || n + 1UL >= size) {
            return 0;
        }
        out[n++] = (char)c;
    }
    out[n] = '\0';
    return 1;
}

/* The other way; adds it at the end of `out`, when it fits. */
static int proxy_escape(char *out, unsigned long size, const char *text)
{
    static const char hex[] = "0123456789ABCDEF";
    unsigned long n = (unsigned long)strlen(out);

    for (; *text != '\0'; ++text) {
        int c = (unsigned char)*text;

        if (n + 4UL > size) {
            return 0;
        }
        if ((c < 0x80 && isalnum(c)) || c == '.' || c == '_' || c == '-') {
            out[n++] = (char)c;
        } else {
            out[n++] = '%';
            out[n++] = hex[c >> 4];
            out[n++] = hex[c & 15];
        }
        out[n] = '\0';
    }
    return 1;
}

static int proxy_base64_value(int c)
{
    return c >= 'A' && c <= 'Z'   ? c - 'A'
           : c >= 'a' && c <= 'z' ? c - 'a' + 26
           : c >= '0' && c <= '9' ? c - '0' + 52
           : c == '+' || c == '-' ? 62
           : c == '/' || c == '_' ? 63
                                  : -1;
}

int tg_proxy_read_secret(const char *text, tg_proxy *p)
{
    unsigned char raw[TG_PROXY_TEXT_MAX];
    unsigned long length = (unsigned long)strlen(text);
    unsigned int n = 0U;
    unsigned long k;

    if (length == 0UL || length >= 2UL * TG_PROXY_TEXT_MAX) {
        return TG_PROXY_BAD;
    }
    for (k = 0UL; k < length && proxy_hex(text[k]) >= 0; ++k) {
    }
    if (k == length && length % 2UL == 0UL) {
        for (k = 0UL; k < length; k += 2UL) {
            raw[n++] = (unsigned char)(proxy_hex(text[k]) * 16 +
                                       proxy_hex(text[k + 1UL]));
        }
    } else {
        unsigned long bits = 0UL;
        unsigned int have = 0U;

        while (length > 0UL && text[length - 1UL] == '=') {
            --length;
        }
        for (k = 0UL; k < length; ++k) {
            int v = proxy_base64_value(text[k]);

            if (v < 0 || n >= sizeof(raw)) {
                return TG_PROXY_BAD;
            }
            bits = ((bits << 6) | (unsigned long)v) & 0xffffffUL;
            have += 6U;
            if (have >= 8U) {
                have -= 8U;
                raw[n++] = (unsigned char)(bits >> have);
            }
        }
    }
    if (n > 17U && raw[0] == 0xeeU) {
        return TG_PROXY_HIDDEN;
    }
    if (n != 16U && (n != 17U || raw[0] != 0xddU)) {
        return TG_PROXY_BAD;
    }
    memcpy(p->secret, raw, n);
    p->secret_size = n;
    return TG_PROXY_GOOD;
}

void tg_proxy_write_secret(const tg_proxy *p, char out[35])
{
    unsigned int k;

    out[0] = '\0';
    for (k = 0U; k < p->secret_size && k < 17U; ++k) {
        sprintf(out + 2U * k, "%02x", (unsigned int)p->secret[k]);
    }
}

int tg_proxy_good_host(const char *host)
{
    unsigned long k;

    for (k = 0UL; host[k] != '\0'; ++k) {
        int c = (unsigned char)host[k];

        if (c >= 0x80 || (!isalnum(c) && c != '.' && c != '-' && c != '_')) {
            return 0;
        }
    }
    return k > 0UL && k < TG_PROXY_TEXT_MAX;
}

static int proxy_port(const char *text)
{
    long port = 0L;
    int k;

    for (k = 0; text[k] >= '0' && text[k] <= '9' && k < 5; ++k) {
        port = port * 10L + (text[k] - '0');
    }
    return k > 0 && text[k] == '\0' && port <= 65535L ? (int)port : 0;
}

/* `at` begins with `word`, in any case: what is after it, else 0. */
static const char *proxy_after(const char *at, const char *word)
{
    for (; *word != '\0'; ++word, ++at) {
        if (tolower((unsigned char)*at) != *word) {
            return 0;
        }
    }
    return at;
}

int tg_proxy_from_link(const char *url, tg_proxy *p)
{
    static const char *const hosts[3] = {"t.me/", "telegram.me/",
                                         "telegram.dog/"};
    static char text[2 * TG_PROXY_TEXT_MAX];
    const char *at = proxy_after(url, "tg://");
    const char *next;
    const char *end;
    int secret = 0;
    int k;

    memset(p, 0, sizeof(*p));
    if (at == 0) {
        next = proxy_after(url, "https://");
        if (next == 0) {
            next = proxy_after(url, "http://");
        }
        next = next != 0 ? next : url;
        for (k = 0; k < 3 && at == 0; ++k) {
            at = proxy_after(next, hosts[k]);
        }
        if (at == 0) {
            return TG_PROXY_NO;
        }
    }
    next = proxy_after(at, "proxy");
    p->kind = next != 0 ? TG_PROXY_MTPROTO : TG_PROXY_SOCKS5;
    if (next == 0) {
        next = proxy_after(at, "socks");
    }
    if (next != 0 && *next == '/') {
        ++next;
    }
    if (next == 0 || *next != '?') {
        return TG_PROXY_NO;
    }
    end = next + strcspn(next, "#");
    while (next < end) {
        ++next; /* the ? or the & */
        at = next;
        if ((at = proxy_after(next, "server=")) != 0) {
            if (!proxy_field(at, end, p->host, sizeof(p->host))) {
                return TG_PROXY_BAD;
            }
        } else if ((at = proxy_after(next, "port=")) != 0) {
            if (!proxy_field(at, end, text, sizeof(text))) {
                return TG_PROXY_BAD;
            }
            p->port = (unsigned int)proxy_port(text);
        } else if ((at = proxy_after(next, "user=")) != 0) {
            if (!proxy_field(at, end, p->user, sizeof(p->user))) {
                return TG_PROXY_BAD;
            }
        } else if ((at = proxy_after(next, "pass=")) != 0) {
            if (!proxy_field(at, end, p->pass, sizeof(p->pass))) {
                return TG_PROXY_BAD;
            }
        } else if ((at = proxy_after(next, "secret=")) != 0) {
            if (!proxy_field(at, end, text, sizeof(text))) {
                return TG_PROXY_BAD;
            }
            secret = tg_proxy_read_secret(text, p);
        }
        while (next < end && *next != '&') {
            ++next;
        }
    }
    if (!tg_proxy_good_host(p->host) || p->port == 0U) {
        return TG_PROXY_BAD;
    }
    if (p->kind == TG_PROXY_MTPROTO) {
        p->user[0] = '\0';
        p->pass[0] = '\0';
        return secret == TG_PROXY_NO ? TG_PROXY_BAD : secret;
    }
    p->secret_size = 0U;
    return TG_PROXY_GOOD;
}

int tg_proxy_to_link(const tg_proxy *p, char *out, unsigned long size)
{
    char secret[35];
    unsigned long n;

    if (p->kind == TG_PROXY_HTTP || size < 300UL) {
        return 0; /* there is none for these */
    }
    sprintf(out, "https://t.me/%s?server=%.127s&port=%u",
            p->kind == TG_PROXY_MTPROTO ? "proxy" : "socks", p->host,
            p->port);
    n = (unsigned long)strlen(out);
    if (p->kind == TG_PROXY_MTPROTO) {
        tg_proxy_write_secret(p, secret);
        sprintf(out + n, "&secret=%s", secret);
        return 1;
    }
    if (p->user[0] == '\0' && p->pass[0] == '\0') {
        return 1;
    }
    strcpy(out + n, "&user=");
    if (!proxy_escape(out, size - 6UL, p->user)) {
        return 0;
    }
    strcat(out, "&pass=");
    return proxy_escape(out, size, p->pass);
}

/* ---- The list and its file ---- */

static int proxy_same(const tg_proxy *a, const tg_proxy *b)
{
    return a->kind == b->kind && a->port == b->port &&
           strcmp(a->host, b->host) == 0 && strcmp(a->user, b->user) == 0 &&
           strcmp(a->pass, b->pass) == 0 &&
           a->secret_size == b->secret_size &&
           memcmp(a->secret, b->secret, a->secret_size) == 0;
}

static const char *const proxy_kinds[4] = {"", "socks5", "http", "mtproto"};

/* "socks5 host port user pass", "mtproto host port secret": the fields as
   in a link, "-" = empty. */
static int proxy_write_line(const tg_proxy *p, char *out, unsigned long size)
{
    const char *const field[2] = {p->user, p->pass};
    int k;

    sprintf(out, "%s %.127s %u ", proxy_kinds[p->kind], p->host, p->port);
    if (p->kind == TG_PROXY_MTPROTO) {
        tg_proxy_write_secret(p, out + strlen(out));
        return 1;
    }
    for (k = 0; k < 2; ++k) {
        if (k == 1) {
            strcat(out, " ");
        }
        if (field[k][0] == '\0' || strcmp(field[k], "-") == 0) {
            strcat(out, field[k][0] == '\0' ? "-" : "%2D");
        } else if (!proxy_escape(out, size - 6UL, field[k])) {
            return 0;
        }
    }
    return 1;
}

static int proxy_read_line(const char *line, tg_proxy *p)
{
    static char part[5][3 * TG_PROXY_TEXT_MAX];
    int parts = 0;
    int k;

    memset(p, 0, sizeof(*p));
    while (parts < 5) {
        unsigned long n;

        line += strspn(line, " \t\r\n");
        n = (unsigned long)strcspn(line, " \t\r\n");
        if (n == 0UL || n >= sizeof(part[0])) {
            break;
        }
        memcpy(part[parts], line, n);
        part[parts++][n] = '\0';
        line += n;
    }
    for (k = 1; k < 4 && parts >= 4; ++k) {
        if (strcmp(part[0], proxy_kinds[k]) == 0) {
            p->kind = k;
        }
    }
    if (p->kind == 0 || !tg_proxy_good_host(part[1])) {
        return 0;
    }
    strcpy(p->host, part[1]);
    p->port = (unsigned int)proxy_port(part[2]);
    if (p->port == 0U) {
        return 0;
    }
    if (p->kind == TG_PROXY_MTPROTO) {
        return tg_proxy_read_secret(part[3], p) == TG_PROXY_GOOD;
    }
    return parts == 5 &&
           (strcmp(part[3], "-") == 0 ||
            proxy_field(part[3], part[3] + strlen(part[3]), p->user,
                        sizeof(p->user))) &&
           (strcmp(part[4], "-") == 0 ||
            proxy_field(part[4], part[4] + strlen(part[4]), p->pass,
                        sizeof(p->pass)));
}

static void proxy_save(void)
{
    static char line[TG_PROXY_LINK_MAX];
    char fresh[70];
    FILE *f;
    int bad = 0;
    int k;

    if (proxy.path[0] == '\0') {
        return;
    }
    (void)mkdir("data", 0777);
    sprintf(fresh, "%s.new", proxy.path);
    f = fopen(fresh, "w");
    if (f == 0) {
        return;
    }
    bad |= fprintf(f, "use %d %d\n", proxy.on, proxy.chosen) < 0;
    for (k = 0; k < proxy.count; ++k) {
        if (proxy_write_line(&proxy.list[k].p, line, sizeof(line))) {
            bad |= fprintf(f, "%s\n", line) < 0;
        }
    }
    bad |= fclose(f) != 0;
    if (!bad) {
        (void)remove(proxy.path);
        bad = rename(fresh, proxy.path) != 0;
    }
    if (bad) {
        (void)remove(fresh);
    }
}

void tg_proxy_load(const char *path)
{
    static char line[TG_PROXY_LINK_MAX];
    FILE *f = fopen(path, "r");
    int on = 0;
    int chosen = -1;

    tg_proxy_check_end();
    memset(proxy.list, 0, sizeof(proxy.list));
    proxy.count = 0;
    sprintf(proxy.path, "%.63s", path);
    if (f != 0) {
        while (fgets(line, sizeof(line), f) != 0) {
            if (sscanf(line, "use %d %d", &on, &chosen) == 2) {
                continue;
            }
            if (proxy.count < TG_PROXY_MAX &&
                proxy_read_line(line, &proxy.list[proxy.count].p)) {
                ++proxy.count;
            }
        }
        (void)fclose(f);
    }
    proxy.chosen = chosen >= 0 && chosen < proxy.count ? chosen : 0;
    proxy.on = on == 1 && chosen >= 0 && chosen < proxy.count;
    tg_proxy_again();
}

int tg_proxy_count(void)
{
    return proxy.count;
}

const tg_proxy *tg_proxy_at(int k)
{
    return k >= 0 && k < proxy.count ? &proxy.list[k].p : 0;
}

int tg_proxy_in_use(void)
{
    return proxy.on ? proxy.chosen : -1;
}

int tg_proxy_chosen(void)
{
    return proxy.count > 0 ? proxy.chosen : -1;
}

void tg_proxy_use(int k)
{
    proxy.on = k >= 0 && k < proxy.count;
    if (proxy.on) {
        proxy.chosen = k;
    }
    tg_proxy_again();
    proxy_save();
}

static void proxy_test_end(tg_proxy_entry *e)
{
    if (e->test != 0) {
        tg_proxy_closed(&e->test->talk.net);
        tg_platform_tcp_close(&e->test->talk.net);
        free(e->test);
        e->test = 0;
    }
}

int tg_proxy_put(int k, const tg_proxy *p)
{
    int other;

    for (other = 0; other < proxy.count; ++other) {
        if (other != k && proxy_same(&proxy.list[other].p, p)) {
            break;
        }
    }
    if (other < proxy.count) { /* there already */
        if (k >= 0 && k < proxy.count) {
            int used = tg_proxy_in_use() == k;

            tg_proxy_drop(k);
            other -= other > k;
            if (used) {
                tg_proxy_use(other);
            }
        }
        return other;
    }
    if (k < 0 || k >= proxy.count) {
        if (proxy.count == TG_PROXY_MAX) {
            return -1;
        }
        k = proxy.count++;
    }
    proxy_test_end(&proxy.list[k]);
    memset(&proxy.list[k], 0, sizeof(proxy.list[k]));
    proxy.list[k].p = *p;
    if (proxy.count == 1) {
        proxy.chosen = k;
    }
    if (tg_proxy_in_use() == k) {
        tg_proxy_again();
    }
    proxy_save();
    return k;
}

void tg_proxy_drop(int k)
{
    if (k < 0 || k >= proxy.count) {
        return;
    }
    proxy_test_end(&proxy.list[k]);
    --proxy.count;
    memmove(&proxy.list[k], &proxy.list[k + 1],
            (size_t)(proxy.count - k) * sizeof(proxy.list[0]));
    memset(&proxy.list[proxy.count], 0, sizeof(proxy.list[0]));
    if (proxy.chosen == k) {
        proxy.on = 0;
        proxy.chosen = 0;
        tg_proxy_again();
    } else if (proxy.chosen > k) {
        --proxy.chosen;
    }
    proxy_save();
}

/* ---- How it gets on ---- */

int tg_proxy_state(int *why)
{
    if (why != 0) {
        *why = proxy.why;
    }
    return proxy.on ? proxy.state : TG_PROXY_OFF;
}

void tg_proxy_again(void)
{
    ++proxy.turn; /* what an older connection does is no matter now */
    proxy.state = proxy.on ? TG_PROXY_TRYING : TG_PROXY_OFF;
    proxy.why = 0;
    proxy.fails = 0U;
    proxy.again = 0;
}

int tg_proxy_due(void)
{
    time_t now = time(0);

    /* a clock set back must not hold it for ever */
    return proxy.on && proxy.state == TG_PROXY_FAILED &&
           (now >= proxy.again || proxy.again - now > 60);
}

/* Each time it fails it is left alone a little longer, and whoever asks for
   a connection meanwhile is told so at once. */
static void proxy_failed(int why)
{
    static const unsigned char rest[5] = {3, 5, 10, 20, 30};

    proxy.state = TG_PROXY_FAILED;
    proxy.why = why;
    proxy.again = time(0) + (why == TG_PROXY_WHY_STOPPED
                                 ? PROXY_STOPPED_SECONDS
                                 : rest[proxy.fails]);
    if (proxy.fails < 4U) {
        ++proxy.fails;
    }
}

static void proxy_answers(void)
{
    proxy.state = TG_PROXY_ONLINE;
    proxy.why = 0;
    proxy.fails = 0U;
}

void tg_proxy_set_wait(int (*wait)(void))
{
    proxy.wait = wait;
}

int tg_proxy_wait(void)
{
    if (proxy.wait != 0 && proxy.wait() != 0) {
        proxy_failed(TG_PROXY_WHY_STOPPED);
        return 1;
    }
    return 0;
}

static unsigned long proxy_ms(void)
{
    struct timeval now;

    return gettimeofday(&now, 0) != 0
               ? 0UL
               : (unsigned long)now.tv_sec * 1000UL +
                     (unsigned long)now.tv_usec / 1000UL;
}

/* More seconds than it may take since then; or the clock was set back. */
static int proxy_late(time_t since)
{
    time_t now = time(0);

    return now < since || now - since >= PROXY_SECONDS;
}

/* ---- Telegram's kind: the stream inside ---- */

static unsigned long proxy_u32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

/* The 64 bytes such a connection starts with, from 64 random ones: the tag
   of the padded intermediate transport at 56, the datacenter at 60. The keys
   are its bytes 8-39, their counters 40-55, and for what comes the same of
   its bytes backwards; each key goes through SHA-256 with the 16 bytes of
   the secret. All 64 are ciphered, only the last 8 are sent so. */
static void proxy_start(tg_proxy_link *l, unsigned char start[64], int dc,
                        const tg_proxy *p)
{
    unsigned char back[64];
    unsigned char mix[48];
    unsigned char key[32];
    unsigned char kept[56];
    int k;

    memset(start + 56, 0xdd, 4);
    start[60] = (unsigned char)(dc & 0xff);
    start[61] = (unsigned char)((dc >> 8) & 0xff);
    for (k = 0; k < 64; ++k) {
        back[k] = start[63 - k];
    }
    memcpy(mix + 32, p->secret + (p->secret_size == 17U), 16);
    memcpy(mix, start + 8, 32);
    tg_mtproto_sha256(mix, sizeof(mix), key);
    tg_mtproto_ctr_begin(&l->out_ctr, key, start + 40);
    memcpy(mix, back + 8, 32);
    tg_mtproto_sha256(mix, sizeof(mix), key);
    tg_mtproto_ctr_begin(&l->in_ctr, key, back + 40);
    l->dice = proxy_u32(start + 1) | 1UL;
    memcpy(kept, start, sizeof(kept));
    tg_mtproto_ctr_crypt(&l->out_ctr, start, 64UL);
    memcpy(start, kept, sizeof(kept));
    l->mtproto = 1;
}

/* What the first bytes must not be: another transport's, or a request of
   HTTP or TLS. */
static int proxy_start_good(const unsigned char *p)
{
    static const unsigned char no[7][4] = {
        {0xdd, 0xdd, 0xdd, 0xdd}, {0xee, 0xee, 0xee, 0xee},
        {'P', 'O', 'S', 'T'},     {'G', 'E', 'T', ' '},
        {'H', 'E', 'A', 'D'},     {'O', 'P', 'T', 'I'},
        {0x16, 0x03, 0x01, 0x02}};
    int k;

    for (k = 0; k < 7; ++k) {
        if (memcmp(p, no[k], 4) == 0) {
            return 0;
        }
    }
    return p[0] != 0xefU && proxy_u32(p + 4) != 0UL;
}

static unsigned int proxy_dice(tg_proxy_link *l)
{
    l->dice ^= (l->dice << 13) & 0xffffffffUL;
    l->dice ^= l->dice >> 17;
    l->dice ^= (l->dice << 5) & 0xffffffffUL;
    return (unsigned int)(l->dice >> 8) & 0xffU;
}

static void proxy_put_out(tg_proxy_link *l, const unsigned char *data,
                          unsigned int n)
{
    memcpy(l->out + l->out_size, data, n);
    tg_mtproto_ctr_crypt(&l->out_ctr, l->out + l->out_size, n);
    l->out_size += n;
}

/* Takes what it can of an abridged stream into `out`: a packet's length
   there is 4 bytes, and up to 15 more follow the packet. */
static unsigned long proxy_pack(tg_proxy_link *l, const unsigned char *data,
                                unsigned long n)
{
    unsigned long done = 0UL;

    while (done < n && l->out_size + 32U <= sizeof(l->out)) {
        unsigned char b[16];
        unsigned int k;

        if (l->left == 0UL) {
            if (!l->begun) {
                l->begun = 1;
                if (data[done] == 0xefU) {
                    ++done;
                    continue;
                }
            }
            l->head[l->head_size++] = data[done++];
            if (l->head[0] >= 0x7fU && l->head_size < 4U) {
                continue;
            }
            l->left = 4UL * (l->head[0] < 0x7fU ? l->head[0]
                                                : proxy_u32(l->head) >> 8);
            l->head_size = 0U;
            if (l->left != 0UL) {
                unsigned long all;

                l->pad = proxy_dice(l) & 15U;
                all = l->left + l->pad;
                for (k = 0U; k < 4U; ++k) {
                    b[k] = (unsigned char)((all >> (8U * k)) & 0xffUL);
                }
                proxy_put_out(l, b, 4U);
                l->fresh = 1;
            }
        } else {
            unsigned long take = sizeof(l->out) - l->out_size - 16UL;

            take = take > l->left ? l->left : take;
            take = take > n - done ? n - done : take;
            proxy_put_out(l, data + done, (unsigned int)take);
            done += take;
            l->left -= take;
            l->fresh = 0;
            if (l->left == 0UL) {
                for (k = 0U; k < l->pad; ++k) {
                    b[k] = (unsigned char)proxy_dice(l);
                }
                proxy_put_out(l, b, l->pad);
            }
        }
    }
    return done;
}

/* How much of a packet of `size` is Telegram's and not padding, from how it
   starts: the length in a message without a key, whole blocks of 16 after
   the 24 bytes of one with a key, or the 4 of an error. 0 = it is none. */
static unsigned long proxy_payload(const unsigned char *p, unsigned long size)
{
    if (size < 20UL) {
        return size >= 4UL ? 4UL : 0UL;
    }
    if (proxy_u32(p) == 0UL && proxy_u32(p + 4) == 0UL) {
        unsigned long n = proxy_u32(p + 16);

        return n <= size - 20UL && n % 4UL == 0UL ? 20UL + n : 0UL;
    }
    return size >= 40UL ? 24UL + (size - 24UL) / 16UL * 16UL : 0UL;
}

/* Reads on in `in`: 1 = there is something to give, 0 = more has to come,
   -1 = it makes no sense. */
static int proxy_unpack(tg_proxy_link *l)
{
    for (;;) {
        unsigned long size = 0UL;
        unsigned long whole;
        unsigned int need = 4U;
        unsigned int got;
        unsigned int part;

        if (l->front_at < l->front_size) {
            return 1;
        }
        if (l->in_left > 0UL) {
            return l->in_at < l->in_size;
        }
        if (l->in_pad > 0UL) {
            unsigned long skip = l->in_size - l->in_at;

            skip = skip > l->in_pad ? l->in_pad : skip;
            l->in_at += (unsigned int)skip;
            l->in_pad -= skip;
            if (l->in_pad > 0UL) {
                return 0;
            }
        }
        if (l->peeked >= 4U) {
            size = proxy_u32(l->peek);
            if (size == 0UL || size > PROXY_PACKET_MAX) {
                return -1;
            }
            need = size > 24UL ? 28U : 4U + (unsigned int)size;
        }
        while (l->peeked < need && l->in_at < l->in_size) {
            l->peek[l->peeked++] = l->in[l->in_at++];
        }
        if (l->peeked < need) {
            return 0;
        }
        if (need == 4U) {
            continue; /* now it is known how long it is */
        }
        whole = proxy_payload(l->peek + 4, size);
        if (whole == 0UL) {
            return -1;
        }
        l->front_at = 0U;
        if (whole / 4UL < 0x7fUL) {
            l->front[0] = (unsigned char)(whole / 4UL);
            l->front_size = 1U;
        } else {
            l->front[0] = 0x7fU;
            l->front[1] = (unsigned char)((whole / 4UL) & 0xffUL);
            l->front[2] = (unsigned char)((whole / 1024UL) & 0xffUL);
            l->front[3] = (unsigned char)((whole / 262144UL) & 0xffUL);
            l->front_size = 4U;
        }
        got = need - 4U;
        part = whole < got ? (unsigned int)whole : got;
        memcpy(l->front + l->front_size, l->peek + 4, part);
        l->front_size += part;
        l->in_left = whole - part;
        l->in_pad = size - whole - (got - part);
        l->peeked = 0U;
    }
}

static unsigned long proxy_give(tg_proxy_link *l, unsigned char *out,
                                unsigned long size)
{
    unsigned long n;

    if (l->front_at < l->front_size) {
        n = l->front_size - l->front_at;
        n = n > size ? size : n;
        memcpy(out, l->front + l->front_at, n);
        l->front_at += (unsigned int)n;
        return n;
    }
    n = l->in_size - l->in_at;
    n = n > l->in_left ? l->in_left : n;
    n = n > size ? size : n;
    memcpy(out, l->in + l->in_at, n);
    l->in_at += (unsigned int)n;
    l->in_left -= n;
    return n;
}

/* ---- A connection's bytes ---- */

static tg_net_status proxy_flush(tg_net_connection *c, char *error,
                                 unsigned long error_size)
{
    tg_proxy_link *l = c->link;

    while (l->out_at < l->out_size) {
        unsigned long sent = 0UL;
        tg_net_status st = tg_platform_tcp_send(
            c, l->out + l->out_at, l->out_size - l->out_at, &sent, error,
            error_size);

        if (st != TG_NET_OK) {
            return st;
        }
        l->out_at += (unsigned int)sent;
    }
    l->out_at = 0U;
    l->out_size = 0U;
    return TG_NET_OK;
}

tg_net_status tg_proxy_send(tg_net_connection *connection, const void *data,
                            unsigned long byte_count,
                            unsigned long *bytes_sent, char *error_buffer,
                            unsigned long error_buffer_size)
{
    tg_proxy_link *l = connection->link;
    tg_net_status st;

    if (!l->asked) {
        l->asked = 1;
        l->since = time(0);
    }
    if (!l->mtproto) {
        return tg_platform_tcp_send(connection, data, byte_count, bytes_sent,
                                    error_buffer, error_buffer_size);
    }
    if (l->owed == 0UL) { /* else the same bytes again, after a timeout */
        l->owed = proxy_pack(l, (const unsigned char *)data, byte_count);
    }
    st = l->fresh ? TG_NET_OK /* the length waits for its packet */
                  : proxy_flush(connection, error_buffer, error_buffer_size);
    if (st == TG_NET_OK) {
        if (bytes_sent != 0) {
            *bytes_sent = l->owed;
        }
        l->owed = 0UL;
    }
    return st;
}

/* A connection that is no use any more: 1 = it is to be given up. */
static int proxy_lost(tg_proxy_link *l)
{
    return l->broken || (l->turn == proxy.turn && !l->answered && l->asked &&
                         (proxy_late(l->since) ||
                          (proxy.state == TG_PROXY_FAILED &&
                           proxy.why == TG_PROXY_WHY_STOPPED)));
}

static tg_net_status proxy_fill(tg_net_connection *c, char *error,
                                unsigned long error_size)
{
    tg_proxy_link *l = c->link;
    unsigned long got = 0UL;
    tg_net_status st = tg_platform_tcp_recv(c, l->in, sizeof(l->in), &got,
                                            error, error_size);

    if (st == TG_NET_OK) {
        tg_mtproto_ctr_crypt(&l->in_ctr, l->in, got);
        l->in_at = 0U;
        l->in_size = (unsigned int)got;
    } else if (st == TG_NET_CLOSED) {
        l->over = 1;
    }
    return st;
}

static void proxy_heard(tg_proxy_link *l)
{
    l->answered = 1;
    if (l->turn == proxy.turn) {
        proxy_answers();
    }
}

tg_net_status tg_proxy_recv(tg_net_connection *connection, void *buffer,
                            unsigned long buffer_size,
                            unsigned long *bytes_received,
                            char *error_buffer,
                            unsigned long error_buffer_size)
{
    tg_proxy_link *l = connection->link;
    tg_net_status st;
    int ready;

    if (proxy_lost(l)) {
        if (error_buffer != 0 && error_buffer_size > 32UL) {
            strcpy(error_buffer, "nothing comes from the proxy");
        }
        return TG_NET_RECV_FAILED;
    }
    if (!l->mtproto) {
        st = tg_platform_tcp_recv(connection, buffer, buffer_size,
                                  bytes_received, error_buffer,
                                  error_buffer_size);
        if (st == TG_NET_OK) {
            proxy_heard(l);
        }
        return st;
    }
    while ((ready = proxy_unpack(l)) == 0) {
        if (l->over) {
            return TG_NET_CLOSED;
        }
        st = proxy_fill(connection, error_buffer, error_buffer_size);
        if (st != TG_NET_OK) {
            return st;
        }
    }
    if (ready < 0) {
        l->broken = 1;
        return TG_NET_RECV_FAILED;
    }
    proxy_heard(l);
    if (bytes_received != 0) {
        *bytes_received =
            proxy_give(l, (unsigned char *)buffer, buffer_size);
    }
    return TG_NET_OK;
}

int tg_proxy_poll(tg_net_connection *connection, char *error_buffer,
                  unsigned long error_buffer_size)
{
    tg_proxy_link *l = connection->link;

    if (proxy_lost(l)) {
        return 1; /* the reading says so */
    }
    while (l->mtproto) {
        int ready = proxy_unpack(l);
        int more;

        if (ready != 0 || l->over) {
            return 1;
        }
        more = tg_platform_tcp_poll_readable(connection, error_buffer,
                                             error_buffer_size);
        if (more <= 0) {
            return more;
        }
        if (proxy_fill(connection, error_buffer, error_buffer_size) !=
                TG_NET_OK &&
            !l->over) {
            return -1;
        }
    }
    return tg_platform_tcp_poll_readable(connection, error_buffer,
                                         error_buffer_size);
}

int tg_proxy_unanswered(const tg_net_connection *connection)
{
    const tg_proxy_link *l = connection->link;

    return l != 0 && !l->answered && l->turn == proxy.turn &&
           proxy.wait != 0;
}

void tg_proxy_closed(tg_net_connection *connection)
{
    tg_proxy_link *l = connection->link;

    if (l == 0) {
        return;
    }
    if (l->asked && !l->answered && l->turn == proxy.turn &&
        proxy.state != TG_PROXY_FAILED) {
        proxy_failed(TG_PROXY_WHY_SILENT);
    }
    free(l);
    connection->link = 0;
}

/* ---- The talk with the proxy ---- */

static void talk_say(tg_proxy_talk *t, const void *data, unsigned int n)
{
    if (t->out_size + n <= sizeof(t->out)) {
        memcpy(t->out + t->out_size, data, n);
        t->out_size += n;
    }
}

static void talk_byte(tg_proxy_talk *t, unsigned int b)
{
    unsigned char c = (unsigned char)b;

    talk_say(t, &c, 1U);
}

static void talk_next(tg_proxy_talk *t, int step, unsigned int want)
{
    t->step = step;
    t->want = want;
    t->in_size = 0U;
}

/* The whole of name:password in base64. */
static void talk_base64(tg_proxy_talk *t, const char *text)
{
    static const char digit[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                "abcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned long n = (unsigned long)strlen(text);

    for (; n > 0UL; text += 3) {
        unsigned long v = (unsigned long)(unsigned char)text[0] << 16;
        int have = n > 2UL ? 3 : (int)n;
        int k;

        v |= have > 1 ? (unsigned long)(unsigned char)text[1] << 8 : 0UL;
        v |= have > 2 ? (unsigned long)(unsigned char)text[2] : 0UL;
        for (k = 0; k < 4; ++k) {
            talk_byte(t, k <= have ? (unsigned int)digit[(v >> (18 - 6 * k)) &
                                                         63UL]
                                   : (unsigned int)'=');
        }
        n -= (unsigned long)have;
        if (n == 0UL) {
            break;
        }
    }
}

/* CONNECT, version, reserved, an IPv4 address (RFC 1928, 4). */
static void talk_connect(tg_proxy_talk *t)
{
    talk_say(t, "\005\001\000\001", 4U);
    talk_say(t, t->target, 4U);
    talk_byte(t, t->port >> 8);
    talk_byte(t, t->port & 0xffU);
    talk_next(t, TALK_REPLY, 5U);
}

/* The connection is there: the first word is ours. */
static void talk_hello(tg_proxy_talk *t)
{
    const tg_proxy *p = &t->to;
    int named = p->user[0] != '\0' || p->pass[0] != '\0';

    if (p->kind == TG_PROXY_SOCKS5) {
        talk_say(t, named ? "\005\002\000\002" : "\005\001\000",
                 named ? 4U : 3U);
        talk_next(t, TALK_HELLO, 2U);
    } else if (p->kind == TG_PROXY_HTTP) {
        static char text[2 * TG_PROXY_TEXT_MAX + 2];

        sprintf(text,
                "CONNECT %u.%u.%u.%u:%u HTTP/1.1\r\n"
                "Host: %u.%u.%u.%u:%u\r\n",
                (unsigned int)t->target[0], (unsigned int)t->target[1],
                (unsigned int)t->target[2], (unsigned int)t->target[3],
                t->port, (unsigned int)t->target[0],
                (unsigned int)t->target[1], (unsigned int)t->target[2],
                (unsigned int)t->target[3], t->port);
        talk_say(t, text, (unsigned int)strlen(text));
        if (named) {
            talk_say(t, "Proxy-Authorization: Basic ", 27U);
            sprintf(text, "%s:%s", p->user, p->pass);
            talk_base64(t, text);
            talk_say(t, "\r\n", 2U);
            memset(text, 0, sizeof(text));
        }
        talk_say(t, "\r\n", 2U);
        talk_next(t, TALK_HTTP, 1U);
        t->read = 0UL;
    } else {
        talk_next(t, TALK_DONE, 0U);
    }
}

static int talk_bad(tg_proxy_talk *t, int why)
{
    t->why = why;
    return -1;
}

/* What was wanted is in t->in: 0 = it goes on, -1 = it is over. */
static int talk_heard(tg_proxy_talk *t)
{
    const unsigned char *in = t->in;

    switch (t->step) {
    case TALK_HELLO:
        if (in[0] != 5U) {
            return talk_bad(t, TG_PROXY_WHY_OTHER);
        }
        if (in[1] == 2U) { /* RFC 1929 */
            unsigned int user = (unsigned int)strlen(t->to.user);
            unsigned int pass = (unsigned int)strlen(t->to.pass);

            if (user + pass == 0U) { /* it was not offered */
                return talk_bad(t, TG_PROXY_WHY_PASSWORD);
            }
            talk_byte(t, 1U);
            talk_byte(t, user);
            talk_say(t, t->to.user, user);
            talk_byte(t, pass);
            talk_say(t, t->to.pass, pass);
            talk_next(t, TALK_LOGIN, 2U);
        } else if (in[1] == 0U) {
            talk_connect(t);
        } else {
            return talk_bad(t, TG_PROXY_WHY_PASSWORD);
        }
        return 0;
    case TALK_LOGIN:
        if (in[1] != 0U) {
            return talk_bad(t, TG_PROXY_WHY_PASSWORD);
        }
        talk_connect(t);
        return 0;
    case TALK_REPLY: /* and as much more as its address is long */
        if (in[0] != 5U) {
            return talk_bad(t, TG_PROXY_WHY_OTHER);
        }
        if (in[1] != 0U) {
            return talk_bad(t, TG_PROXY_WHY_REFUSED);
        }
        if (in[3] != 1U && in[3] != 3U && in[3] != 4U) {
            return talk_bad(t, TG_PROXY_WHY_OTHER);
        }
        talk_next(t, TALK_REST,
                  in[3] == 1U ? 5U : in[3] == 4U ? 17U : in[4] + 2U);
        return 0;
    case TALK_REST:
        t->step = TALK_DONE;
        return 0;
    default:
        break;
    }
    /* a byte of HTTP's answer: nothing after its empty line is ours to
       read, and of the lines only the start of the first is kept */
    if (++t->read > 8192UL) {
        return talk_bad(t, TG_PROXY_WHY_OTHER);
    }
    if (t->in_size == sizeof(t->in)) {
        memmove(t->in + 16, t->in + sizeof(t->in) - 4, 4);
        t->in_size = 20U;
    }
    t->want = t->in_size + 1U;
    if (t->in_size == 12U && memcmp(in, "HTTP/1.", 7) != 0) {
        return talk_bad(t, TG_PROXY_WHY_OTHER);
    }
    if (t->in_size >= 16U &&
        memcmp(in + t->in_size - 4U, "\r\n\r\n", 4) == 0) {
        if (memcmp(in + 9, "407", 3) == 0) {
            return talk_bad(t, TG_PROXY_WHY_PASSWORD);
        }
        if (in[9] != '2') {
            return talk_bad(t, TG_PROXY_WHY_REFUSED);
        }
        t->step = TALK_DONE;
    }
    return 0;
}

/* `known`: the address is there already; else its name is asked for, and
   that waits. */
static int talk_begin(tg_proxy_talk *t, tg_proxy_entry *e,
                      const unsigned char target[4], unsigned int port,
                      int dc)
{
    memset(t, 0, sizeof(*t));
    tg_net_connection_init(&t->net);
    t->to = e->p;
    memcpy(t->target, target, 4);
    t->port = port;
    t->dc = dc;
    if (!e->known && !tg_platform_tcp_resolve(e->p.host, e->address)) {
        return talk_bad(t, TG_PROXY_WHY_NAME);
    }
    e->known = 1;
    t->since = time(0);
    return tg_platform_tcp_start(&t->net, e->address, e->p.port) == TG_NET_OK
               ? 0
               : talk_bad(t, TG_PROXY_WHY_AWAY);
}

/* Telegram's own kind has nothing to say but its 64 bytes. */
static int talk_link(tg_proxy_talk *t)
{
    tg_proxy_link *l = (tg_proxy_link *)calloc(1, sizeof(*l));
    unsigned char start[64];

    if (l == 0) {
        return talk_bad(t, TG_PROXY_WHY_AWAY);
    }
    l->turn = proxy.turn;
    t->net.link = l;
    if (t->to.kind != TG_PROXY_MTPROTO) {
        return 1;
    }
    do {
        if (!tg_platform_random_bytes(start, sizeof(start))) {
            return talk_bad(t, TG_PROXY_WHY_AWAY);
        }
    } while (!proxy_start_good(start));
    proxy_start(l, start, t->dc, &t->to);
    memcpy(l->out, start, sizeof(start));
    l->out_size = sizeof(start);
    return proxy_flush(&t->net, 0, 0UL) == TG_NET_OK
               ? 1
               : talk_bad(t, TG_PROXY_WHY_AWAY);
}

/* Gets on with it, waiting up to that many milliseconds: 1 = the connection
   is ours, 0 = not yet, -1 = it failed. */
static int talk_step(tg_proxy_talk *t, unsigned long wait)
{
    if (proxy_late(t->since)) {
        return talk_bad(t, TG_PROXY_WHY_AWAY);
    }
    if (t->step == TALK_CONNECT) {
        int made = tg_platform_tcp_started(&t->net, wait);

        if (made <= 0) {
            return made == 0 ? 0 : talk_bad(t, TG_PROXY_WHY_AWAY);
        }
        talk_hello(t);
    }
    while (t->step != TALK_DONE) {
        unsigned long n = 0UL;

        if (t->out_at < t->out_size) {
            if (tg_platform_tcp_send(&t->net, t->out + t->out_at,
                                     t->out_size - t->out_at, &n, 0,
                                     0UL) != TG_NET_OK) {
                return talk_bad(t, TG_PROXY_WHY_AWAY);
            }
            t->out_at += (unsigned int)n;
            continue;
        }
        memset(t->out, 0, t->out_size); /* a password was in it */
        t->out_at = 0U;
        t->out_size = 0U;
        if (!tg_platform_tcp_wait(&t->net, wait)) {
            return 0;
        }
        if (t->want > sizeof(t->in)) {
            return talk_bad(t, TG_PROXY_WHY_OTHER);
        }
        if (tg_platform_tcp_recv(&t->net, t->in + t->in_size,
                                 t->want - t->in_size, &n, 0,
                                 0UL) != TG_NET_OK) {
            return talk_bad(t, TG_PROXY_WHY_OTHER);
        }
        t->in_size += (unsigned int)n;
        if (t->in_size == t->want && talk_heard(t) < 0) {
            return -1;
        }
    }
    return talk_link(t);
}

static void talk_end(tg_proxy_talk *t)
{
    free(t->net.link);
    t->net.link = 0;
    tg_platform_tcp_close(&t->net);
    memset(&t->to, 0, sizeof(t->to));
}

/* ---- The connections of the program ---- */

static int proxy_ipv4(const char *text, unsigned char out[4])
{
    unsigned int n[4];
    char more;
    int k;

    if (sscanf(text, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3],
               &more) != 4) {
        return 0;
    }
    for (k = 0; k < 4; ++k) {
        if (n[k] > 255U) {
            return 0;
        }
        out[k] = (unsigned char)n[k];
    }
    return 1;
}

int tg_proxy_for(const char *host)
{
    unsigned char address[4];

    return proxy.on && proxy_ipv4(host, address);
}

static int proxy_dc(const char *host)
{
    int id;

    for (id = 1; tg_mtproto_dc_by_id(id) != 0; ++id) {
        if (strcmp(tg_mtproto_dc_by_id(id)->mt_ip, host) == 0) {
            return id;
        }
    }
    return 0;
}

tg_net_status tg_proxy_connect(tg_net_connection *connection,
                               const char *host, const char *port,
                               char *error_buffer,
                               unsigned long error_buffer_size)
{
    static const char *const words[8] = {
        "no proxy",
        "the proxy's name is not known",
        "the proxy does not answer",
        "the proxy wants another password",
        "the proxy does not reach Telegram",
        "no such proxy is there",
        "nothing comes from the proxy",
        "stopped by the user"};
    static tg_proxy_talk talk;
    tg_proxy_entry *e = &proxy.list[proxy.chosen];
    unsigned long turn = proxy.turn;
    unsigned char target[4];
    int dc = proxy_dc(host);
    int made = -1;

    if (proxy.state == TG_PROXY_FAILED && !tg_proxy_due()) {
        made = -2; /* it had its chance just now */
    } else if (!proxy_ipv4(host, target) ||
               (dc == 0 && e->p.kind == TG_PROXY_MTPROTO)) {
        proxy_failed(TG_PROXY_WHY_REFUSED);
    } else {
        proxy.state = TG_PROXY_TRYING;
        proxy.why = 0;
        made = talk_begin(&talk, e, target,
                          (unsigned int)proxy_port(port), dc);
        while (made == 0) {
            made = talk_step(&talk, proxy.wait != 0 ? 0UL : 50UL);
            if (made == 0 && tg_proxy_wait()) {
                talk.why = TG_PROXY_WHY_STOPPED;
                made = -1;
            } else if (made == 0 && tg_net_break_requested()) {
                talk.why = TG_PROXY_WHY_STOPPED;
                made = -1;
            }
        }
        if (made > 0 && turn == proxy.turn) {
            *connection = talk.net;
            memset(&talk, 0, sizeof(talk));
            return TG_NET_OK;
        }
        if (talk.why == TG_PROXY_WHY_AWAY) {
            e->known = 0; /* it may have moved */
        }
        if (turn == proxy.turn) {
            proxy_failed(talk.why);
        }
        talk_end(&talk);
    }
    if (error_buffer != 0 && error_buffer_size > 40UL) {
        strcpy(error_buffer, words[proxy.why]);
    }
    return TG_NET_CONNECT_FAILED;
}

/* ---- The checks ---- */

void tg_proxy_check(int k)
{
    if (k >= 0 && k < proxy.count) {
        proxy_test_end(&proxy.list[k]);
        proxy.list[k].checked = TG_PROXY_TRYING;
    }
}

void tg_proxy_check_all(void)
{
    int k;

    for (k = 0; k < proxy.count; ++k) {
        tg_proxy_check(k);
    }
}

void tg_proxy_check_end(void)
{
    int k;

    for (k = 0; k < proxy.count; ++k) {
        proxy_test_end(&proxy.list[k]);
        if (proxy.list[k].checked == TG_PROXY_TRYING) {
            proxy.list[k].checked = TG_PROXY_OFF;
        }
    }
}

int tg_proxy_checked(int k, unsigned long *ms)
{
    if (k < 0 || k >= proxy.count) {
        return TG_PROXY_OFF;
    }
    if (ms != 0) {
        *ms = proxy.list[k].ms;
    }
    return proxy.list[k].checked;
}

/* The question every key starts with; anyone may ask it. */
static int test_ask(tg_proxy_test *c)
{
    static unsigned char packet[64];
    tg_mtproto_message_id id;
    tg_mtproto_tl_writer w;
    unsigned long at = 0UL;

    if (!tg_platform_random_bytes(c->nonce, sizeof(c->nonce))) {
        return 0;
    }
    tg_mtproto_client_message_id((unsigned long)time(0), 4UL, 0, &id);
    packet[0] = 0xefU; /* the abridged transport, and 10 words */
    packet[1] = 10U;
    tg_mtproto_tl_writer_init(&w, packet + 2, sizeof(packet) - 2UL);
    if (tg_mtproto_build_req_pq_multi(&w, id.hi, id.lo, c->nonce) !=
            TG_MTPROTO_TL_OK ||
        w.length != 40UL) {
        return 0;
    }
    c->talk.net.link->turn = proxy.turn - 1UL; /* not the one in use */
    c->at = proxy_ms();
    while (at < 42UL) {
        unsigned long n = 0UL;

        if (tg_proxy_send(&c->talk.net, packet + at, 42UL - at, &n, 0,
                          0UL) != TG_NET_OK) {
            return 0;
        }
        at += n;
    }
    c->asked = 1;
    return 1;
}

/* resPQ#05162463 nonce:int128 server_nonce:int128 ... after the length, no
   key, the id and the length: 1 = it is there, -1 = it is something else. */
static int test_heard(tg_proxy_test *c)
{
    while (c->in_size < 41U) {
        unsigned long n = 0UL;

        if (tg_proxy_poll(&c->talk.net, 0, 0UL) == 0) {
            return 0;
        }
        if (tg_proxy_recv(&c->talk.net, c->in + c->in_size, 41U - c->in_size,
                          &n, 0, 0UL) != TG_NET_OK) {
            return -1;
        }
        c->in_size += (unsigned int)n;
    }
    return proxy_u32(c->in + 21) == 0x05162463UL &&
                   memcmp(c->in + 25, c->nonce, 16) == 0
               ? 1
               : -1;
}

/* `wait`: it may stay a moment for the answer, for the measure's sake. */
static int test_step(tg_proxy_entry *e, int *wait)
{
    tg_proxy_test *c = e->test;
    int done;

    if (c == 0) {
        unsigned char target[4];

        c = (tg_proxy_test *)calloc(1, sizeof(*c));
        e->test = c;
        if (c == 0 || !proxy_ipv4(tg_mtproto_dc_by_id(2)->mt_ip, target)) {
            return -1;
        }
        return talk_begin(&c->talk, e, target, 443U, 2);
    }
    if (!c->asked) {
        done = talk_step(&c->talk, 0UL);
        if (done <= 0) {
            return done;
        }
        if (!test_ask(c)) {
            return -1;
        }
        c->talk.since = time(0);
    }
    done = test_heard(c);
    while (done == 0 && *wait && proxy_ms() - c->at < PROXY_LOOK_MS) {
        (void)tg_platform_tcp_wait(&c->talk.net, 50UL);
        done = test_heard(c);
    }
    *wait = 0;
    if (done > 0) {
        e->ms = proxy_ms() - c->at;
        e->ms = e->ms == 0UL ? 1UL : e->ms;
    } else if (done == 0 && proxy_late(c->talk.since)) {
        done = -1;
    }
    return done;
}

int tg_proxy_check_step(void)
{
    int changed = 0;
    int begun = 0;
    int wait = 1;
    int k;

    for (k = 0; k < proxy.count; ++k) {
        begun += proxy.list[k].test != 0;
    }
    for (k = 0; k < proxy.count; ++k) {
        tg_proxy_entry *e = &proxy.list[k];
        int done;

        if (e->checked != TG_PROXY_TRYING ||
            (e->test == 0 && begun >= PROXY_CHECKS)) {
            continue;
        }
        begun += e->test == 0;
        done = test_step(e, &wait);
        if (done != 0) {
            e->checked = done > 0 ? TG_PROXY_ONLINE : TG_PROXY_FAILED;
            e->known = done > 0 && e->known;
            proxy_test_end(e);
            changed = 1;
        }
    }
    return changed;
}

#if !defined(TG_NO_SELFTEST)
#include "tg_proxy_test.inc"
#endif

#else
typedef int tg_proxy_not_here; /* a file has to have something in it */
#endif /* TG_GUI_DEVICES_APART */
