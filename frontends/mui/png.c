/* The pictures that come as PNG: Telegram's maps. Eight bits a channel, not
   interlaced; anything else is left to the system. */
#include "png.h"

#include "puff.h"

#include <stdlib.h>
#include <string.h>

#define PNG_SIDE_MAX 2048UL

static unsigned long png_u32(const unsigned char *p)
{
    return (unsigned long)p[0] << 24 | (unsigned long)p[1] << 16 |
           (unsigned long)p[2] << 8 | (unsigned long)p[3];
}

int png_is(const unsigned char *file, unsigned long len)
{
    static const unsigned char head[8] = {0x89U, 0x50U, 0x4eU, 0x47U,
                                          0x0dU, 0x0aU, 0x1aU, 0x0aU};

    return len > 45UL && memcmp(file, head, 8U) == 0;
}

/* A row as the filter of its first byte left it, made whole again. */
static int png_row(unsigned char *row, const unsigned char *over,
                   unsigned long n, unsigned long step, int filter)
{
    unsigned long i;

    if (filter > 4) {
        return 0;
    }
    for (i = 0UL; i < n && filter != 0; ++i) {
        int a = i >= step ? row[i - step] : 0;
        int b = over != 0 ? over[i] : 0;
        int c = over != 0 && i >= step ? over[i - step] : 0;
        int add = filter == 1 ? a : filter == 2 ? b : (a + b) / 2;

        if (filter == 4) {
            int pa = b > c ? b - c : c - b;
            int pb = a > c ? a - c : c - a;
            int pc = a + b - 2 * c;

            pc = pc < 0 ? -pc : pc;
            add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
        }
        row[i] = (unsigned char)(row[i] + add);
    }
    return 1;
}

unsigned char *png_rgb(const unsigned char *file, unsigned long len, int *w,
                       int *h)
{
    return png_over(file, len, 255, w, h);
}

unsigned char *png_over(const unsigned char *file, unsigned long len,
                        int ground, int *w, int *h)
{
    static const unsigned char steps[7] = {1, 0, 3, 1, 2, 0, 4};
    const unsigned char *table = 0;
    const unsigned char *through = 0; /* how much of each of its colours */
    unsigned long colors = 0UL;
    unsigned long throughs = 0UL;
    unsigned long wide;
    unsigned long high;
    unsigned long step;
    unsigned long at;
    unsigned long packed = 0UL;
    unsigned long bytes;
    unsigned long got;
    unsigned char *zip = 0;
    unsigned char *raw = 0;
    unsigned char *rgb = 0;
    unsigned long x;
    unsigned long y;
    int kind;
    int ok = 0;

    if (!png_is(file, len) || png_u32(file + 8) != 13UL ||
        memcmp(file + 12, "IHDR", 4U) != 0) {
        return 0;
    }
    wide = png_u32(file + 16);
    high = png_u32(file + 20);
    kind = file[25];
    if (wide == 0UL || high == 0UL || wide > PNG_SIDE_MAX ||
        high > PNG_SIDE_MAX || file[24] != 8U || kind > 6 ||
        steps[kind] == 0U || file[28] != 0U) {
        return 0;
    }
    step = steps[kind];
    zip = (unsigned char *)malloc((size_t)len);
    for (at = 33UL; zip != 0 && at + 12UL <= len;) {
        unsigned long n = png_u32(file + at);
        const unsigned char *what = file + at + 4UL;

        if (n > len - at - 12UL) {
            break;
        }
        if (memcmp(what, "IDAT", 4U) == 0) {
            memcpy(zip + packed, what + 4, (size_t)n);
            packed += n;
        } else if (memcmp(what, "PLTE", 4U) == 0) {
            table = what + 4;
            colors = n / 3UL;
        } else if (memcmp(what, "tRNS", 4U) == 0) {
            through = what + 4;
            throughs = n;
        } else if (memcmp(what, "IEND", 4U) == 0) {
            break;
        }
        at += n + 12UL;
    }
    bytes = (wide * step + 1UL) * high;
    got = bytes;
    if (packed > 6UL && (kind != 3 || table != 0)) {
        raw = (unsigned char *)malloc((size_t)bytes);
        rgb = (unsigned char *)malloc((size_t)wide * (size_t)high * 3U);
    }
    if (raw != 0 && rgb != 0) {
        packed -= 2UL; /* past zlib's own two bytes */
        ok = puff(raw, &got, zip + 2, &packed) == 0 && got == bytes;
    }
    for (y = 0UL; ok && y < high; ++y) {
        unsigned char *row = raw + y * (wide * step + 1UL) + 1UL;
        unsigned char *to = rgb + y * wide * 3UL;

        ok = png_row(row, y > 0UL ? row - (wide * step + 1UL) : 0,
                     wide * step, step, row[-1]);
        for (x = 0UL; ok && x < wide; ++x, row += step, to += 3) {
            const unsigned char *from = row;
            int a = kind == 4 ? row[1] : kind == 6 ? row[3] : 255;
            int k;

            if (kind == 3) {
                if (row[0] >= colors) {
                    ok = 0;
                    break;
                }
                from = table + 3UL * row[0];
                a = row[0] < throughs ? through[row[0]] : 255;
            }
            for (k = 0; k < 3; ++k) {
                int v = from[kind == 0 || kind == 4 ? 0 : k];

                to[k] = (unsigned char)((v * a + ground * (255 - a)) / 255);
            }
        }
    }
    free(zip);
    free(raw);
    if (!ok) {
        free(rgb);
        return 0;
    }
    *w = (int)wide;
    *h = (int)high;
    return rgb;
}
