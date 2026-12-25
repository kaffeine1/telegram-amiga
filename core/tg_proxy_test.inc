/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The checks of tg_proxy.c, part of it. The bytes are those that another
 * program (Python, with an AES of its own) made from the same public
 * description.
 */

/* AES-256-CTR: the key of NIST SP 800-38A F.5.5, a counter about to run
   over, and the bytes 0 to 39. */
static const unsigned char proxy_vec_ctr[40] = {
    0x4f, 0x9c, 0xb5, 0x41, 0x11, 0x5f, 0xc3, 0x05, 0xca, 0xa7, 0x22, 0x09,
    0x37, 0x3e, 0x38, 0xeb, 0x2b, 0x2d, 0x3b, 0x32, 0xdc, 0x4f, 0x32, 0xc9,
    0x82, 0xdf, 0x1c, 0xd5, 0x71, 0x00, 0x7e, 0xd3, 0xc5, 0x49, 0xd4, 0xa2,
    0xb0, 0xea, 0x50, 0xf1};
/* The secret 00..0f, 64 bytes 3, 10, 17... to start from, datacenter -4:
   the last eight bytes as they are sent, then 48 more of that stream; and
   what comes the other way: a message without a key, one with, an error,
   each with its padding. */
static const unsigned char proxy_vec_start[8] = {
    0xe9, 0x09, 0xa1, 0x00, 0xa8, 0x93, 0x51, 0x0a};
static const unsigned char proxy_vec_out_stream[48] = {
    0x12, 0x04, 0xd1, 0xdd, 0x04, 0xcd, 0xa3, 0x0c, 0xd0, 0x1a, 0xed, 0x19,
    0x02, 0x3f, 0xb2, 0x2c, 0xbb, 0x3d, 0xa9, 0xc6, 0x64, 0x0b, 0xa2, 0x91,
    0x37, 0x0f, 0x74, 0xfe, 0x67, 0x9b, 0x2f, 0xf5, 0x23, 0x58, 0x41, 0x28,
    0xb0, 0xc5, 0x45, 0x0b, 0xfb, 0xbe, 0x6f, 0x22, 0xcd, 0xe5, 0xd0, 0x95};
static const unsigned char proxy_vec_in[139] = {
    0x1c, 0x42, 0xba, 0xc7, 0xe2, 0xbe, 0x50, 0xb4, 0xdd, 0xf8, 0x12, 0xf2,
    0x85, 0x9f, 0xb6, 0x70, 0x33, 0x90, 0x2f, 0x8f, 0x5d, 0x97, 0x58, 0xab,
    0x5d, 0xc3, 0x4d, 0x57, 0x56, 0x17, 0xb9, 0xe5, 0x57, 0x2a, 0x8e, 0xc9,
    0xf8, 0xc1, 0xd9, 0x5d, 0xfc, 0xe0, 0xb1, 0x93, 0x23, 0x19, 0x85, 0x4b,
    0xf5, 0xea, 0xf8, 0x4f, 0x58, 0xe6, 0x46, 0x93, 0x6e, 0x92, 0xf7, 0x81,
    0xd2, 0xb0, 0x35, 0x1e, 0x6c, 0x52, 0x93, 0x50, 0x86, 0x41, 0x0a, 0x28,
    0x5c, 0x71, 0xf6, 0x0b, 0x27, 0x70, 0x84, 0x62, 0xa6, 0xd5, 0xb1, 0x8c,
    0x2e, 0xd7, 0xa6, 0x39, 0x8a, 0xf8, 0xcd, 0x57, 0x82, 0x3f, 0xda, 0x8b,
    0x82, 0x53, 0x11, 0xc3, 0x26, 0xf1, 0xa5, 0xad, 0x15, 0x73, 0xfe, 0x6e,
    0x0a, 0xe5, 0x5f, 0x49, 0xc4, 0xae, 0x0d, 0xb4, 0x58, 0xd4, 0x33, 0xfb,
    0x94, 0x60, 0x41, 0xc6, 0x6c, 0x5e, 0x35, 0xee, 0xf1, 0x9f, 0xa3, 0xf7,
    0x6d, 0xbe, 0x4a, 0x82, 0xc6, 0x9b, 0xa7};

static int proxy_test_ctr(void)
{
    static const unsigned char key[32] = {
        0x60, 0x3d, 0xeb, 0x10, 0x15, 0xca, 0x71, 0xbe, 0x2b, 0x73, 0xae,
        0xf0, 0x85, 0x7d, 0x77, 0x81, 0x1f, 0x35, 0x2c, 0x07, 0x3b, 0x61,
        0x08, 0xd7, 0x2d, 0x98, 0x10, 0xa3, 0x09, 0x14, 0xdf, 0xf4};
    static tg_mtproto_ctr ctr;
    unsigned char iv[16];
    unsigned char data[40];
    int k;

    memset(iv, 0xff, sizeof(iv));
    iv[15] = 0xfe;
    for (k = 0; k < 40; ++k) {
        data[k] = (unsigned char)k;
    }
    tg_mtproto_ctr_begin(&ctr, key, iv);
    tg_mtproto_ctr_crypt(&ctr, data, 5UL); /* in pieces, as it comes */
    tg_mtproto_ctr_crypt(&ctr, data + 5, 30UL);
    tg_mtproto_ctr_crypt(&ctr, data + 35, 5UL);
    return memcmp(data, proxy_vec_ctr, 40) != 0;
}

/* What the abridged reader is to get of proxy_vec_in: 1 + 44, 1 + 56 and
   1 + 4 bytes. */
static int proxy_test_heard(const unsigned char *got, unsigned long n)
{
    int k;

    if (n != 107UL || got[0] != 11U || got[45] != 14U || got[102] != 1U) {
        return 1;
    }
    for (k = 0; k < 24; ++k) {
        if (got[1 + 20 + k] != k) {
            return 1;
        }
    }
    for (k = 0; k < 56; ++k) {
        if (got[46 + k] != k + 1) {
            return 1;
        }
    }
    return proxy_u32(got + 103) != 0xfffffe6cUL; /* -404 */
}

static int proxy_test_stream(void)
{
    static tg_proxy_link l;
    static tg_proxy p;
    static unsigned char start[64];
    static unsigned char got[160];
    static const unsigned char packet[14] = {0xef, 3, 1, 2, 3, 4, 5,
                                             6,    7, 8, 9, 10, 11, 12};
    unsigned long n;
    unsigned long at;
    unsigned int pad;
    unsigned int step;
    unsigned int k;

    p.secret_size = 16U;
    for (k = 0U; k < 16U; ++k) {
        p.secret[k] = (unsigned char)k;
    }
    for (step = 1U; step <= 139U; step += 23U) { /* in pieces of any size */
        memset(&l, 0, sizeof(l));
        for (k = 0U; k < 64U; ++k) {
            start[k] = (unsigned char)(k * 7U + 3U);
        }
        proxy_start(&l, start, -4, &p);
        if (memcmp(start + 56, proxy_vec_start, 8) != 0 || start[0] != 3U ||
            start[55] != 0x84U) {
            return 1;
        }
        n = 0UL;
        for (at = 0UL; at < sizeof(proxy_vec_in); at += l.in_size) {
            l.in_at = 0U;
            l.in_size = (unsigned int)(sizeof(proxy_vec_in) - at);
            l.in_size = l.in_size > step ? step : l.in_size;
            memcpy(l.in, proxy_vec_in + at, l.in_size);
            tg_mtproto_ctr_crypt(&l.in_ctr, l.in, l.in_size);
            while (proxy_unpack(&l) > 0) {
                n += proxy_give(&l, got + n, sizeof(got) - n);
            }
        }
        if (proxy_test_heard(got, n)) {
            return 1;
        }
    }
    /* three words out: the length and its padding, then the packet */
    if (proxy_pack(&l, packet, 2UL) != 2UL || !l.fresh ||
        proxy_pack(&l, packet + 2, 12UL) != 12UL || l.fresh ||
        l.left != 0UL) {
        return 1;
    }
    for (k = 0U; k < l.out_size; ++k) {
        l.out[k] ^= proxy_vec_out_stream[k];
    }
    pad = l.out[0] - 12U;
    return pad > 15U || l.out_size != 16U + pad || l.out[1] != 0U ||
           l.out[2] != 0U || l.out[3] != 0U ||
           memcmp(l.out + 4, packet + 2, 12) != 0;
}

static int proxy_test_nonsense(void)
{
    static tg_proxy_link l;
    unsigned char p[24];

    memset(p, 0, sizeof(p));
    p[16] = 0xff; /* longer than its packet */
    if (proxy_payload(p, 60UL) != 0UL || proxy_payload(p, 3UL) != 0UL) {
        return 1;
    }
    p[0] = 1; /* a key, and no whole block */
    if (proxy_payload(p, 39UL) != 0UL || proxy_payload(p, 55UL) != 40UL) {
        return 1;
    }
    l.in_size = 4U; /* a length of nothing */
    return proxy_unpack(&l) != -1;
}

static int proxy_test_links(void)
{
    static const struct {
        const char *url;
        int is;
    } link[14] = {
        {"tg://proxy?server=a.example&port=443&secret="
         "dd000102030405060708090a0b0c0d0e0f", TG_PROXY_GOOD},
        {"https://t.me/proxy?server=1.2.3.4&port=8888&secret="
         "AAECAwQFBgcICQoLDA0ODw", TG_PROXY_GOOD},
        {"T.me/socks?server=h&port=1080&user=a%20b&pass=c%26d#x",
         TG_PROXY_GOOD},
        {"http://telegram.me/socks?port=1080&server=h", TG_PROXY_GOOD},
        {"tg://proxy?server=a&port=443&secret=ee000102030405060708090a0b0c0d"
         "0e0f676f6f676c652e636f6d", TG_PROXY_HIDDEN},
        {"tg://proxy?server=a&port=443", TG_PROXY_BAD},
        {"tg://proxy?server=a&port=443&secret=0011", TG_PROXY_BAD},
        {"tg://socks?server=a&port=70000", TG_PROXY_BAD},
        {"tg://socks?server=a%0ab&port=80", TG_PROXY_BAD},
        {"tg://socks?server=a&port=80&user=%4", TG_PROXY_BAD},
        {"tg://socks?server=a/b&port=80", TG_PROXY_BAD},
        {"https://t.me/proxyfan", TG_PROXY_NO},
        {"https://t.me/socks", TG_PROXY_NO},
        {"https://example.com/proxy?server=a&port=1", TG_PROXY_NO}};
    static char text[TG_PROXY_LINK_MAX];
    static tg_proxy p;
    static tg_proxy again;
    int k;

    for (k = 0; k < 14; ++k) {
        if (tg_proxy_from_link(link[k].url, &p) != link[k].is) {
            return 1;
        }
        if (link[k].is != TG_PROXY_GOOD) {
            continue;
        }
        /* to a link and back, and to the file and back */
        if (!tg_proxy_to_link(&p, text, sizeof(text)) ||
            tg_proxy_from_link(text, &again) != TG_PROXY_GOOD ||
            !proxy_same(&p, &again) ||
            !proxy_write_line(&p, text, sizeof(text)) ||
            !proxy_read_line(text, &again) || !proxy_same(&p, &again)) {
            return 1;
        }
    }
    (void)tg_proxy_from_link(link[2].url, &p);
    if (strcmp(p.user, "a b") != 0 || strcmp(p.pass, "c&d") != 0) {
        return 1;
    }
    strcpy(p.user, "-");
    memset(p.pass, '%', sizeof(p.pass) - 1U); /* the longest there is */
    if (!proxy_write_line(&p, text, sizeof(text)) ||
        !proxy_read_line(text, &again) || !proxy_same(&p, &again) ||
        !tg_proxy_to_link(&p, text, sizeof(text))) {
        return 1;
    }
    return proxy_read_line("socks5 h 0 - -", &p) ||
           proxy_read_line("mtproto h 1 zz", &p) ||
           proxy_read_line("ftp h 21 - -", &p) || proxy_read_line("", &p);
}

/* One answer of a proxy, byte by byte: how the talk stands then. */
static int proxy_test_answer(tg_proxy_talk *t, const char *text,
                             unsigned int n)
{
    int bad = 0;

    t->out_size = 0U;
    for (; n > 0U && bad == 0 && t->step != TALK_DONE; --n) {
        t->in[t->in_size++] = (unsigned char)*text++;
        bad = t->in_size == t->want ? talk_heard(t) : 0;
    }
    return bad;
}

static int proxy_test_talk(void)
{
    static tg_proxy_talk t;
    static const char want[] = "CONNECT 1.2.3.4:443 HTTP/1.1\r\n"
                               "Host: 1.2.3.4:443\r\n"
                               "Proxy-Authorization: Basic "
                               "QWxhZGRpbjpvcGVuIHNlc2FtZQ==\r\n\r\n";

    memcpy(t.target, "\001\002\003\004", 4);
    t.port = 443U;
    t.to.kind = TG_PROXY_SOCKS5;
    talk_hello(&t);
    if (t.out_size != 3U || memcmp(t.out, "\005\001\000", 3) != 0 ||
        proxy_test_answer(&t, "\005\000", 2U) != 0 || t.out_size != 10U ||
        memcmp(t.out, "\005\001\000\001\001\002\003\004\001\273", 10) !=
            0 ||
        proxy_test_answer(&t, "\005\000\000\003\002ab\000\001", 9U) != 0 ||
        t.step != TALK_DONE) {
        return 1;
    }
    strcpy(t.to.user, "Aladdin"); /* the example of RFC 7617 */
    strcpy(t.to.pass, "open sesame");
    t.out_size = 0U;
    talk_hello(&t);
    if (memcmp(t.out, "\005\002\000\002", 4) != 0 ||
        proxy_test_answer(&t, "\005\002", 2U) != 0 || t.out_size != 21U ||
        memcmp(t.out, "\001\007Aladdin\013open sesame", 21) != 0 ||
        proxy_test_answer(&t, "\001\001", 2U) != -1 ||
        t.why != TG_PROXY_WHY_PASSWORD) {
        return 1;
    }
    t.to.kind = TG_PROXY_HTTP;
    t.out_size = 0U;
    talk_hello(&t);
    if (t.out_size != sizeof(want) - 1U ||
        memcmp(t.out, want, t.out_size) != 0 ||
        proxy_test_answer(&t, "HTTP/1.1 200 OK\r\nA: b\r\n\r\n", 25U) != 0 ||
        t.step != TALK_DONE) {
        return 1;
    }
    talk_hello(&t);
    if (proxy_test_answer(&t, "HTTP/1.0 407 No\r\n\r\n", 19U) != -1 ||
        t.why != TG_PROXY_WHY_PASSWORD) {
        return 1;
    }
    talk_hello(&t);
    return proxy_test_answer(&t, "SSH-2.0-other", 13U) != -1 ||
           t.why != TG_PROXY_WHY_OTHER;
}

int tg_proxy_self_test(void)
{
    return proxy_test_ctr() || proxy_test_stream() ||
           proxy_test_nonsense() || proxy_test_links() || proxy_test_talk();
}
