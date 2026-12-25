/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A place looked for by its name or address, with OpenStreetMap's search.
 */

#include "places.h"

#include <stdio.h>
#include <string.h>

#include "tg_mtproto_login.h"
#include "web.h"

#define PLACES_HOST "nominatim.openstreetmap.org"
#define PLACES_ANSWER 24576

/* A catalog's name and the language's code. */
static const char *places_code(const char *language)
{
    static const char *const codes[11][2] = {
        {"dansk", "da"},      {"deutsch", "de"},   {"espanol", "es"},
        {"francais", "fr"},   {"italiano", "it"},  {"nederlands", "nl"},
        {"norsk", "no"},      {"polski", "pl"},    {"portugues", "pt"},
        {"suomi", "fi"},      {"svenska", "sv"}};
    int k;

    for (k = 0; k < 11; ++k) {
        if (strcmp(language, codes[k][0]) == 0) {
            return codes[k][1];
        }
    }
    return "en";
}

int places_path(char *out, unsigned long size, const char *words,
                const char *language)
{
    unsigned long n;

    sprintf(out, "/search?format=jsonv2&limit=%d&accept-language=%s&q=",
            PLACES_MAX, places_code(language));
    n = (unsigned long)strlen(out);
    for (; *words != '\0'; ++words) {
        unsigned char c = (unsigned char)*words;

        if (n + 4UL > size) {
            return 0;
        }
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z')) {
            out[n++] = (char)c;
        } else {
            sprintf(out + n, "%%%02X", (unsigned int)c);
            n += 3UL;
        }
    }
    out[n] = '\0';
    return 1;
}

static unsigned long places_hex(const char *p)
{
    unsigned long v = 0UL;
    int k;

    for (k = 0; k < 4; ++k) {
        char c = p[k];

        v = v * 16UL + (unsigned long)(c >= '0' && c <= '9'   ? c - '0'
                                       : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                       : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                              : 0);
    }
    return v;
}

/* One character more, whole or not at all. */
static void places_put(char *out, unsigned long size, unsigned long *n,
                       unsigned long c)
{
    char u[4];
    int k = 0;

    if (c < 0x80UL) {
        u[k++] = (char)(c < 32UL ? 32UL : c);
    } else if (c < 0x800UL) {
        u[k++] = (char)(0xc0UL | (c >> 6));
        u[k++] = (char)(0x80UL | (c & 63UL));
    } else if (c < 0x10000UL) {
        u[k++] = (char)(0xe0UL | (c >> 12));
        u[k++] = (char)(0x80UL | ((c >> 6) & 63UL));
        u[k++] = (char)(0x80UL | (c & 63UL));
    } else {
        u[k++] = (char)(0xf0UL | ((c >> 18) & 7UL));
        u[k++] = (char)(0x80UL | ((c >> 12) & 63UL));
        u[k++] = (char)(0x80UL | ((c >> 6) & 63UL));
        u[k++] = (char)(0x80UL | (c & 63UL));
    }
    if (*n + (unsigned long)k < size) {
        memcpy(out + *n, u, (size_t)k);
        *n += (unsigned long)k;
        out[*n] = '\0';
    }
}

/* The text whose quote is at p: what follows it, 0 = it does not end. Its
   UTF-8 is cut between two characters where there is no more room. */
static const char *places_text(const char *p, const char *end, char *out,
                               unsigned long size)
{
    unsigned long n = 0UL;

    out[0] = '\0';
    for (++p; p < end && *p != '"';) {
        unsigned long c = (unsigned char)*p;
        int more = c >= 0xf0UL ? 3 : c >= 0xe0UL ? 2 : c >= 0xc0UL ? 1 : 0;

        if (c == '\\') {
            if (end - p < 2) {
                return 0;
            }
            c = (unsigned char)p[1];
            p += 2;
            if (c == 'u') {
                if (end - p < 4) {
                    return 0;
                }
                c = places_hex(p);
                p += 4;
                if (c >= 0xd800UL && c < 0xdc00UL && end - p >= 6 &&
                    p[0] == '\\' && p[1] == 'u') {
                    c = 0x10000UL + ((c - 0xd800UL) << 10) +
                        ((places_hex(p + 2) - 0xdc00UL) & 0x3ffUL);
                    p += 6;
                }
            } else if (c == 'n' || c == 't' || c == 'r' || c == 'b' ||
                       c == 'f') {
                c = ' ';
            }
            places_put(out, size, &n, c);
            continue;
        }
        if (more > 0) {
            if (end - p <= more) {
                return 0;
            }
            c &= more == 3 ? 7UL : more == 2 ? 15UL : 31UL;
            while (more-- > 0) {
                c = (c << 6) | ((unsigned char)*++p & 63UL);
            }
        }
        places_put(out, size, &n, c);
        ++p;
    }
    return p < end ? p + 1 : 0;
}

/* What was read of one of them, made ready: 1 = it is a place. */
static int places_ready(place *p, const char *lat, const char *lon,
                        const char *whole)
{
    char both[64];
    unsigned long n = (unsigned long)strlen(p->name);
    const char *rest = whole;

    if (strlen(lat) + strlen(lon) + 2U > sizeof(both)) {
        return 0;
    }
    sprintf(both, "%s,%s", lat, lon);
    if (!tg_mtproto_parse_coordinates(both, &p->lat, &p->lon)) {
        return 0;
    }
    if (n == 0UL) { /* an address: its first part */
        const char *comma = strchr(whole, ',');

        n = comma != 0 ? (unsigned long)(comma - whole)
                       : (unsigned long)strlen(whole);
        if (n == 0UL || n >= sizeof(p->name)) {
            return 0;
        }
        memcpy(p->name, whole, (size_t)n);
        p->name[n] = '\0';
    }
    if (strncmp(whole, p->name, (size_t)n) == 0) {
        rest = whole + n;
        while (*rest == ',' || *rest == ' ') {
            ++rest;
        }
    }
    n = (unsigned long)strlen(rest);
    if (n >= sizeof(p->where)) { /* whole parts of it */
        n = sizeof(p->where) - 1UL;
        while (n > 0UL && rest[n] != ',') {
            --n;
        }
    }
    memcpy(p->where, rest, (size_t)n);
    p->where[n] = '\0';
    return 1;
}

int places_read(const char *json, unsigned long len, place *out, int most)
{
    const char *p = json;
    const char *end = json + len;
    char key[32];
    char lat[32];
    char lon[32];
    char whole[400];
    char other[4];
    int depth = 0;
    int count = 0;

    while (p < end && (*p == ' ' || *p == '\n' || *p == '\r')) {
        ++p;
    }
    if (p == end || *p != '[') {
        return -1;
    }
    while (p < end && count < most) {
        if (*p == '"') {
            if (depth != 2) {
                p = places_text(p, end, other, sizeof(other));
            } else {
                p = places_text(p, end, key, sizeof(key));
                while (p != 0 && p < end && (*p == ' ' || *p == ':')) {
                    ++p;
                }
                if (p != 0 && p < end && *p == '"') {
                    p = strcmp(key, "lat") == 0
                            ? places_text(p, end, lat, sizeof(lat))
                        : strcmp(key, "lon") == 0
                            ? places_text(p, end, lon, sizeof(lon))
                        : strcmp(key, "name") == 0
                            ? places_text(p, end, out[count].name,
                                          sizeof(out[count].name))
                        : strcmp(key, "display_name") == 0
                            ? places_text(p, end, whole, sizeof(whole))
                            : places_text(p, end, other, sizeof(other));
                }
            }
            if (p == 0) {
                return -1;
            }
            continue;
        }
        if (*p == '[' || *p == '{') {
            if (++depth == 2) {
                memset(&out[count], 0, sizeof(out[count]));
                lat[0] = lon[0] = whole[0] = '\0';
            }
        } else if (*p == ']' || *p == '}') {
            if (depth-- == 2) {
                count += places_ready(&out[count], lat, lon, whole);
            }
            if (depth <= 0) {
                return depth == 0 ? count : -1;
            }
        }
        ++p;
    }
    return count == most ? count : -1; /* it was cut */
}

int places_find(const char *words, const char *language, place *out,
                int most)
{
    static char answer[PLACES_ANSWER];
    static char asked[700]; /* the same words are not asked twice */
    static long held = 0L;
    char path[700];
    long got;
    int n;

    if (!places_path(path, sizeof(path), words, language)) {
        return (int)WEB_REFUSED;
    }
    got = held;
    if (held == 0L || strcmp(path, asked) != 0) {
        held = 0L;
        got = web_get(PLACES_HOST, path, answer, sizeof(answer));
        if (got < 0L) {
            return (int)got;
        }
        strcpy(asked, path);
        held = got;
    }
    n = places_read(answer, (unsigned long)got, out, most);
    return n < 0 ? (int)WEB_REFUSED : n;
}
