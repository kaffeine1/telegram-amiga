/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Tries lottie.c on the host (scripts/lottie-test.sh); it is not a part of
 * the program.
 *
 *   host_lottie test                      drawings whose pixels are known
 *   host_lottie harm                      drawings that ask for too much
 *   host_lottie strip OUT.ppm SIDE COUNT FILE.json...
 *                                         COUNT pictures of each, a row each
 *   host_lottie frame OUT.ppm SIDE FRAME FILE.json
 *   host_lottie time SIDE FILE.json...    how long each picture takes
 *   host_lottie fuzz RUNS SEED FILE.json... damaged files, small pictures
 */

#include "lottie.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static unsigned char *file_read(const char *name, unsigned long *length)
{
    FILE *f = fopen(name, "rb");
    unsigned char *p = 0;
    long size;

    if (f == 0) {
        return 0;
    }
    if (fseek(f, 0L, SEEK_END) == 0 && (size = ftell(f)) > 0L &&
        fseek(f, 0L, SEEK_SET) == 0) {
        p = (unsigned char *)malloc((size_t)size);
        if (p != 0 && fread(p, 1U, (size_t)size, f) != (size_t)size) {
            free(p);
            p = 0;
        }
        *length = (unsigned long)size;
    }
    fclose(f);
    return p;
}

static lottie *file_open(const char *name)
{
    unsigned long length = 0UL;
    unsigned char *json = file_read(name, &length);
    lottie *l = json != 0 ? lottie_open(json, length) : 0;

    free(json);
    if (l == 0) {
        fprintf(stderr, "%s cannot be read\n", name);
    }
    return l;
}

/* ---- pictures ---- */

/* On a pale blue, so that white and holes are seen. */
static void put_down(const unsigned char *argb, int side, unsigned char *rgb,
                     int stride)
{
    static const int under[3] = {190, 210, 230};
    int x;
    int y;
    int c;

    for (y = 0; y < side; ++y) {
        for (x = 0; x < side; ++x) {
            const unsigned char *p = argb + 4 * (y * side + x);

            for (c = 0; c < 3; ++c) {
                rgb[3 * (y * stride + x) + c] = (unsigned char)(
                    (p[1 + c] * p[0] + under[c] * (255 - p[0])) / 255);
            }
        }
    }
}

static int strip(int argc, char **argv)
{
    int side = atoi(argv[1]);
    int count = atoi(argv[2]);
    int files = argc - 3;
    unsigned char *argb;
    unsigned char *rgb;
    FILE *f;
    int i;
    int k;

    if (side < 1 || side > 2048 || count < 1 || count > 100 || files < 1) {
        return 1;
    }
    argb = (unsigned char *)malloc((size_t)(4 * side * side));
    rgb = (unsigned char *)calloc((size_t)(3 * side * side),
                                  (size_t)(count * files));
    if (argb == 0 || rgb == 0) {
        return 1;
    }
    for (i = 0; i < files; ++i) {
        lottie *l = file_open(argv[3 + i]);

        for (k = 0; l != 0 && k < count; ++k) {
            if (lottie_draw(l, lottie_frames(l) * (unsigned long)k /
                                   (unsigned long)count,
                            side, side, argb)) {
                put_down(argb, side,
                         rgb + 3 * (i * side * count * side + k * side),
                         count * side);
            }
        }
        lottie_close(l);
    }
    f = fopen(argv[0], "wb");
    if (f == 0) {
        return 1;
    }
    fprintf(f, "P6\n%d %d\n255\n", side * count, side * files);
    fwrite(rgb, 1U, (size_t)(3 * side * side) * (size_t)(count * files), f);
    fclose(f);
    free(argb);
    free(rgb);
    return 0;
}

static int one_frame(char **argv)
{
    int side = atoi(argv[1]);
    lottie *l = file_open(argv[3]);
    unsigned char *argb = (unsigned char *)malloc((size_t)(4 * side * side));
    unsigned char *rgb = (unsigned char *)malloc((size_t)(3 * side * side));
    FILE *f = fopen(argv[0], "wb");

    if (l == 0 || argb == 0 || rgb == 0 || f == 0 ||
        !lottie_draw(l, strtoul(argv[2], 0, 10), side, side, argb)) {
        return 1;
    }
    put_down(argb, side, rgb, side);
    fprintf(f, "P6\n%d %d\n255\n", side, side);
    fwrite(rgb, 3U, (size_t)(side * side), f);
    fclose(f);
    free(argb);
    free(rgb);
    lottie_close(l);
    return 0;
}

/* ---- times ---- */

static double now(void)
{
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

/* The best of a few rounds: other programs run too. */
static void time_one(const char *name, int side, unsigned char *argb,
                     double *sum, double *worst_of_all)
{
    unsigned long length = 0UL;
    unsigned char *json = file_read(name, &length);
    lottie *l = 0;
    const char *shown = strrchr(name, '/');
    double open_ms;
    double all = 1e9;
    double worst = 0.0;
    unsigned long worst_at = 0UL;
    unsigned long i;
    int k;

    open_ms = now();
    for (k = 0; k < 10; ++k) {
        lottie_close(l);
        l = json != 0 ? lottie_open(json, length) : 0;
    }
    open_ms = (now() - open_ms) / 10.0;
    free(json);
    if (l == 0) {
        printf("%s cannot be read\n", name);
        return;
    }
    for (k = 0; k < 5; ++k) {
        double begin = now();

        for (i = 0UL; i < lottie_frames(l); ++i) {
            (void)lottie_draw(l, i, side, side, argb);
        }
        begin = (now() - begin) / (double)lottie_frames(l);
        all = begin < all ? begin : all;
    }
    for (i = 0UL; i < lottie_frames(l); ++i) {
        double least = 1e9;

        for (k = 0; k < 5; ++k) {
            double begin = now();

            (void)lottie_draw(l, i, side, side, argb);
            begin = now() - begin;
            least = begin < least ? begin : least;
        }
        if (least > worst) {
            worst = least;
            worst_at = i;
        }
    }
    printf("%-22s open %6.3f  frame %6.3f  worst %6.3f (%lu)  %4lu KB\n",
           shown != 0 ? shown + 1 : name, open_ms, all, worst, worst_at,
           lottie_memory(l) / 1024UL);
    *sum += all;
    *worst_of_all = worst > *worst_of_all ? worst : *worst_of_all;
    lottie_close(l);
}

static int times(int argc, char **argv)
{
    int side = atoi(argv[0]);
    unsigned char *argb = (unsigned char *)malloc((size_t)(4 * side * side));
    double sum = 0.0;
    double worst = 0.0;
    int i;

    if (argb == 0) {
        return 1;
    }
    for (i = 1; i < argc; ++i) {
        time_one(argv[i], side, argb, &sum, &worst);
    }
    printf("%d x %d: %.3f ms a frame on average, %.3f the worst\n", side,
           side, sum / (double)(argc - 1), worst);
    free(argb);
    return 0;
}

/* ---- damaged files ---- */

#define JSON_ROOM 8192

/* The JSON of one of the drawings below, malloc'd. */
static unsigned char *drawing_json(int i, unsigned long *length);
static int drawing_count(void);

static unsigned long dice = 1UL;

static unsigned long roll(unsigned long sides)
{
    dice = (dice * 1103515245UL + 12345UL) & 0x7fffffffUL;
    return (dice >> 8) % sides;
}

/* Another number in the place of one of the file, as long as it was. */
static void number_change(unsigned char *p, unsigned long length)
{
    static const char *const odd[] = {"-1", "0", "1e39", "-9e9", "99999999",
                                      "1e-30", "2", "255", "-0", "null", "[",
                                      "{}", "4", "3", "0.5"};
    unsigned long at = roll(length);
    const char *with = odd[roll(15UL)];

    while (at < length && (p[at] < '0' || p[at] > '9')) {
        ++at;
    }
    while (at > 0UL && ((p[at - 1UL] >= '0' && p[at - 1UL] <= '9') ||
                        p[at - 1UL] == '.' || p[at - 1UL] == '-')) {
        --at;
    }
    while (at < length && ((p[at] >= '0' && p[at] <= '9') || p[at] == '.' ||
                           p[at] == '-')) {
        p[at++] = (unsigned char)(*with != '\0' ? *with++ : ' ');
    }
}

static unsigned long damage(unsigned char *p, unsigned long length)
{
    unsigned long kind = roll(4UL);
    unsigned long i;

    if (kind == 0UL) {
        return 1UL + roll(length);
    }
    for (i = roll(kind == 1UL ? 12UL : 60UL) + 1UL; i > 0UL; --i) {
        if (kind == 1UL) {
            p[roll(length)] = (unsigned char)roll(256UL);
        } else if (kind == 2UL) {
            number_change(p, length);
        } else { /* a piece from elsewhere */
            unsigned long n = 1UL + roll(length > 400UL ? 200UL : 2UL);

            if (n < length) {
                memmove(p + roll(length - n), p + roll(length - n),
                        (size_t)n);
            }
        }
    }
    return length;
}

/* One in four times it is one of the drawings below, which have what the
   stickers have not. */
static int fuzz(int argc, char **argv)
{
    long runs = atol(argv[0]);
    static const int sides[] = {1, 7, 32, 40, 64, 100, 33, 90};
    unsigned char *argb = (unsigned char *)malloc(4U * 100U * 100U + 1U);
    long opened = 0L;
    double worst_open = 0.0;
    double worst = 0.0;
    unsigned long most = 0UL;
    long i;

    dice = strtoul(argv[1], 0, 10);
    for (i = 0L; i < runs && argb != 0; ++i) {
        unsigned long length = 0UL;
        const char *name = argv[2UL + roll((unsigned long)(argc - 2))];
        unsigned char *whole =
            roll(4UL) == 0UL
                ? drawing_json((int)roll((unsigned long)drawing_count()),
                               &length)
                : file_read(name, &length);
        unsigned char *json;
        lottie *l;
        double begin = now();
        int k;

        if (whole == 0) {
            return 1;
        }
        length = damage(whole, length);
        json = (unsigned char *)malloc((size_t)length); /* no byte more */
        if (json == 0) {
            return 1;
        }
        memcpy(json, whole, (size_t)length);
        free(whole);
        l = lottie_open(json, length);
        free(json);
        begin = now() - begin;
        worst_open = begin > worst_open ? begin : worst_open;
        opened += l != 0;
        for (k = 0; l != 0 && k < 4; ++k) {
            int w = sides[roll(8UL)];
            int h = roll(3UL) != 0UL ? w : sides[roll(8UL)];
            unsigned long at = roll(lottie_frames(l) + 5UL);

            begin = now();
            (void)lottie_draw(l, at, w, h, argb + roll(2UL));
            begin = now() - begin;
            if (begin > worst) {
                worst = begin;
            }
        }
        if (l != 0 && lottie_memory(l) > most) {
            most = lottie_memory(l);
        }
        lottie_close(l);
    }
    printf("%ld damaged files, %ld opened; the worst: open %.1f ms, "
           "picture %.1f ms, %lu KB\n",
           runs, opened, worst_open, worst, most / 1024UL);
    free(argb);
    return 0;
}

/* ---- drawings whose pixels are known ---- */

#define SIDE 100

typedef struct {
    int frame;
    int x;
    int y;
    int argb[4]; /* -1: any */
} known;

typedef struct {
    const char *name;
    const char *layers; /* of a drawing of 100 x 100 and 60 pictures */
    const char *assets;
    known at[6]; /* up to one of frame -1 */
} drawing;

#define END {-1, 0, 0, {0, 0, 0, 0}}
#define NOTHING {0, 0, 0, 0}
#define RED {255, 255, 0, 0}
#define GREEN {255, 0, 255, 0}
#define BLUE {255, 0, 0, 255}

#define FL_RED "{\"ty\":\"fl\",\"c\":{\"k\":[1,0,0,1]}}"
#define FL_GREEN "{\"ty\":\"fl\",\"c\":{\"k\":[0,1,0,1]}}"
#define FL_BLUE "{\"ty\":\"fl\",\"c\":{\"k\":[0,0,1]},\"o\":{\"k\":100}}"
#define RC(x, y, w, h)                                                       \
    "{\"ty\":\"rc\",\"p\":{\"k\":[" #x "," #y "]},\"s\":{\"k\":[" #w "," #h  \
    "]},\"r\":{\"k\":0}}"
#define SQUARE(a, b)                                                         \
    "{\"ty\":\"sh\",\"ks\":{\"a\":0,\"k\":{\"i\":[[0,0],[0,0],[0,0],[0,0]"   \
    "],\"o\":[[0,0],[0,0],[0,0],[0,0]],\"v\":[[" #a "," #a "],[" #b "," #a   \
    "],[" #b "," #b "],[" #a "," #b "]],\"c\":true}}}"
#define LINE                                                                 \
    "{\"ty\":\"sh\",\"ks\":{\"k\":{\"i\":[[0,0],[0,0]],\"o\":[[0,0],[0,0]]," \
    "\"v\":[[20,50],[80,50]],\"c\":false}}}"
#define ST(w, more)                                                          \
    "{\"ty\":\"st\",\"c\":{\"k\":[0,0,1,1]},\"o\":{\"k\":100},\"w\":{\"k\":" \
    #w "}" more "}"
#define SHAPES "\"ty\":4,\"ip\":0,\"op\":60,\"shapes\":"

static const drawing drawings[] = {
    {"square", "{" SHAPES "[" SQUARE(20, 80) "," FL_RED "]}", 0,
     {{0, 50, 50, RED}, {0, 20, 20, RED}, {0, 19, 50, NOTHING},
      {0, 79, 79, RED}, {0, 80, 50, NOTHING}, END}},
    {"half a pixel", "{" SHAPES "[" RC(50, 50, 41, 40) "," FL_RED "]}", 0,
     {{0, 29, 50, {128, 255, 0, 0}}, {0, 30, 50, RED},
      {0, 70, 50, {128, 255, 0, 0}}, {0, 71, 50, NOTHING}, END}},
    {"circle", "{" SHAPES "[{\"ty\":\"el\",\"p\":{\"k\":[50,50]},\"s\":{"
     "\"k\":[60,60]}}," FL_GREEN "]}", 0,
     {{0, 50, 50, GREEN}, {0, 21, 50, GREEN}, {0, 50, 78, GREEN},
      {0, 27, 27, NOTHING}, {0, 30, 30, GREEN}, END}},
    {"order", "{" SHAPES "[" SQUARE(20, 50) "," FL_RED "]},{" SHAPES
     "[{\"ty\":\"gr\",\"it\":[" SQUARE(30, 60) "," FL_GREEN "]},{\"ty\":\"gr"
     "\",\"it\":[" SQUARE(40, 80) "," FL_BLUE "]}]}", 0,
     {{0, 45, 45, RED}, {0, 55, 55, GREEN}, {0, 70, 70, BLUE}, END}},
    {"stroke", "{" SHAPES "[" LINE "," ST(10, ",\"lc\":1,\"lj\":1") "]}", 0,
     {{0, 50, 46, BLUE}, {0, 50, 44, NOTHING}, {0, 50, 54, BLUE},
      {0, 18, 50, NOTHING}, {0, 81, 50, NOTHING}, END}},
    {"round cap", "{" SHAPES "[" LINE "," ST(20, ",\"lc\":2") "]}", 0,
     {{0, 12, 50, BLUE}, {0, 11, 41, NOTHING}, {0, 88, 50, BLUE},
      {0, 9, 50, NOTHING}, END}},
    {"square cap", "{" SHAPES "[" LINE "," ST(20, ",\"lc\":3") "]}", 0,
     {{0, 10, 41, BLUE}, {0, 89, 59, BLUE}, {0, 9, 50, NOTHING}, END}},
    {"mitred corner", "{" SHAPES "[" SQUARE(30, 70) "," ST(20, ",\"lj\":1")
     "]}", 0,
     {{0, 20, 20, BLUE}, {0, 79, 79, BLUE}, {0, 50, 50, NOTHING},
      {0, 41, 41, NOTHING}, {0, 39, 39, BLUE}, END}},
    {"round corner", "{" SHAPES "[" SQUARE(30, 70) "," ST(20, ",\"lj\":2")
     "]}", 0,
     {{0, 21, 21, NOTHING}, {0, 25, 25, BLUE}, {0, 20, 50, BLUE}, END}},
    {"bevelled corner", "{" SHAPES "[" SQUARE(30, 70) ","
     ST(20, ",\"lj\":3") "]}", 0,
     {{0, 23, 23, NOTHING}, {0, 26, 26, BLUE}, {0, 20, 50, BLUE}, END}},
    {"wide stroke on a small circle", "{" SHAPES "[{\"ty\":\"el\",\"p\":{"
     "\"k\":[50,50]},\"s\":{\"k\":[20,20]}}," ST(50, "") "]}", 0,
     {{0, 50, 50, BLUE}, {0, 45, 52, BLUE}, {0, 17, 50, BLUE},
      {0, 13, 50, NOTHING}, END}},
    {"stroke scaled one way", "{\"ks\":{\"s\":{\"k\":[100,200]}}," SHAPES
     "[{\"ty\":\"sh\",\"ks\":{\"k\":{\"i\":[[0,0],[0,0],[0,0]],\"o\":[[0,0],"
     "[0,0],[0,0]],\"v\":[[20,40],[20,20],[80,20]],\"c\":false}}},"
     ST(10, "") "]}", 0,
     {{0, 50, 31, BLUE}, {0, 50, 28, NOTHING}, {0, 16, 60, BLUE},
      {0, 14, 60, NOTHING}, {0, 26, 60, NOTHING}, END}},
    {"dashes", "{" SHAPES "[" LINE "," ST(10, ",\"d\":[{\"n\":\"d\",\"v\":{"
     "\"k\":10}},{\"n\":\"g\",\"v\":{\"k\":20}},{\"n\":\"o\",\"v\":{\"k\":5}"
     "}]") "]}", 0,
     {{0, 22, 50, BLUE}, {0, 27, 50, NOTHING}, {0, 43, 50, NOTHING},
      {0, 46, 50, BLUE}, {0, 56, 50, NOTHING}, END}},
    {"linear gradient", "{" SHAPES "[" SQUARE(0, 100) ",{\"ty\":\"gf\",\"t\""
     ":1,\"s\":{\"k\":[0,0]},\"e\":{\"k\":[100,0]},\"g\":{\"p\":2,\"k\":{"
     "\"k\":[0,1,0,0,1,0,0,1]}}}]}", 0,
     {{0, 0, 50, {255, 254, 0, 1}}, {0, 50, 9, {255, 126, 0, 129}},
      {0, 99, 50, {255, 1, 0, 254}}, {0, 25, 9, {255, 190, 0, 65}}, END}},
    {"gradient that fades", "{" SHAPES "[" SQUARE(0, 100) ",{\"ty\":\"gf\","
     "\"t\":1,\"s\":{\"k\":[0,20]},\"e\":{\"k\":[0,80]},\"g\":{\"p\":2,\"k\""
     ":{\"k\":[0,1,0,0,1,1,0,0,0,1,1,0]}}}]}", 0,
     {{0, 5, 10, RED}, {0, 50, 50, {126, 255, 0, 0}},
      {0, 50, 90, NOTHING}, END}},
    {"radial gradient", "{" SHAPES "[" SQUARE(0, 100) ",{\"ty\":\"gf\",\"t\""
     ":2,\"s\":{\"k\":[50,50]},\"e\":{\"k\":[90,50]},\"g\":{\"p\":3,\"k\":{"
     "\"k\":[0,1,0,0,0.5,0,1,0,1,0,0,1]}}}]}", 0,
     {{0, 50, 50, {255, 248, 7, 0}}, {0, 50, 70, {255, 0, 248, 7}},
      {0, 69, 50, {255, 6, 249, 0}}, {0, 5, 5, BLUE}, END}},
    {"gradient with a focus", "{" SHAPES "[" SQUARE(0, 100) ",{\"ty\":\"gf\""
     ",\"t\":2,\"s\":{\"k\":[50,50]},\"e\":{\"k\":[90,50]},\"h\":{\"k\":50},"
     "\"a\":{\"k\":90},\"g\":{\"p\":2,\"k\":{\"k\":[0,1,0,0,1,0,0,1]}}}]}",
     0,
     {{0, 50, 70, {255, 249, 0, 6}}, {0, 50, 80, {255, 121, 0, 134}},
      {0, 50, 40, {255, 129, 0, 126}}, {0, 50, 95, BLUE}, END}},
    {"trim", "{" SHAPES "[" LINE "," ST(10, "") ",{\"ty\":\"tm\",\"s\":{"
     "\"k\":25},\"e\":{\"k\":50},\"o\":{\"k\":0}}]}", 0,
     {{0, 36, 50, BLUE}, {0, 48, 50, BLUE}, {0, 33, 50, NOTHING},
      {0, 51, 50, NOTHING}, END}},
    {"trim that wraps", "{" SHAPES "[" SQUARE(20, 80) ",{\"ty\":\"tm\",\"s\""
     ":{\"k\":0},\"e\":{\"k\":25},\"o\":{\"k\":-45}}," ST(10, ",\"lj\":1")
     "]}", 0,
     {{0, 20, 40, BLUE}, {0, 40, 20, BLUE}, {0, 60, 20, NOTHING},
      {0, 16, 16, BLUE}, {0, 20, 60, NOTHING}, END}},
    {"trim of paths end to end", "{" SHAPES "[{\"ty\":\"gr\",\"it\":[" LINE
     "]},{\"ty\":\"gr\",\"it\":[" LINE ",{\"ty\":\"tr\",\"p\":{\"k\":[0,30]"
     "}}]},{\"ty\":\"tm\",\"m\":2,\"s\":{\"k\":25},\"e\":{\"k\":75}},"
     ST(10, "") "]}", 0,
     {{0, 45, 50, NOTHING}, {0, 55, 50, BLUE}, {0, 45, 80, BLUE},
      {0, 55, 80, NOTHING}, END}},
    {"easing", "{\"ks\":{\"p\":{\"a\":1,\"k\":[{\"t\":0,\"s\":[0,0,0],\"e\":"
     "[50,0,0],\"i\":{\"x\":0.58,\"y\":1},\"o\":{\"x\":0.42,\"y\":0}},{\"t\""
     ":40}]}}," SHAPES "[" SQUARE(0, 40) "," FL_RED "]}", 0,
     {{20, 25, 9, RED}, {20, 24, 9, NOTHING}, {10, 7, 9, RED},
      {10, 5, 9, NOTHING}, {45, 51, 9, RED}, END}},
    {"easing of each part", "{\"ks\":{\"s\":{\"a\":1,\"k\":[{\"t\":0,\"s\":["
     "0,0],\"i\":{\"x\":[1,0],\"y\":[1,1]},\"o\":{\"x\":[1,0],\"y\":[0,1]}},"
     "{\"t\":40,\"s\":[100,100]}]}}," SHAPES "[" SQUARE(0, 80) "," FL_RED
     "]}", 0,
     {{20, 5, 70, RED}, {20, 20, 20, NOTHING}, {40, 78, 78, RED}, END}},
    {"hold", "{\"ks\":{\"p\":{\"a\":1,\"k\":[{\"t\":0,\"s\":[0,0],\"h\":1},{"
     "\"t\":30,\"s\":[50,0]}]}}," SHAPES "[" SQUARE(0, 40) "," FL_RED "]}",
     0,
     {{29, 9, 9, RED}, {29, 60, 9, NOTHING}, {30, 60, 9, RED},
      {30, 9, 9, NOTHING}, END}},
    {"curved way", "{\"ks\":{\"p\":{\"a\":1,\"k\":[{\"t\":0,\"s\":[10,50],"
     "\"to\":[0,-50],\"ti\":[0,-50],\"i\":{\"x\":1,\"y\":1},\"o\":{\"x\":0,"
     "\"y\":0}},{\"t\":40,\"s\":[90,50]}]}}," SHAPES "[" RC(0, 0, 10, 10) ","
     FL_RED "]}", 0,
     {{20, 50, 12, RED}, {20, 50, 50, NOTHING}, {0, 10, 50, RED}, END}},
    {"split place", "{\"ks\":{\"p\":{\"s\":true,\"x\":{\"a\":1,\"k\":[{\"t\""
     ":0,\"s\":[0]},{\"t\":50,\"s\":[50]}]},\"y\":{\"k\":30}}}," SHAPES "["
     SQUARE(0, 20) "," FL_RED "]}", 0,
     {{0, 5, 35, RED}, {50, 55, 35, RED}, {50, 5, 35, NOTHING}, END}},
    {"parent", "{\"ty\":3,\"ind\":7,\"ip\":0,\"op\":1,\"ks\":{\"p\":{\"k\":["
     "50,50]},\"r\":{\"k\":90},\"o\":{\"k\":0}}},{\"ind\":8,\"parent\":7,"
     SHAPES "[" RC(20, 0, 20, 10) "," FL_RED "]}", 0,
     {{20, 50, 70, RED}, {20, 50, 62, RED}, {20, 70, 50, NOTHING},
      {20, 58, 70, NOTHING}, END}},
    {"composition", "{\"ty\":0,\"refId\":\"a\",\"ip\":10,\"op\":60,\"st\":10"
     ",\"w\":30,\"h\":30,\"ks\":{\"p\":{\"k\":[40,40]},\"o\":{\"k\":50}}}",
     "{\"id\":\"b\",\"layers\":[]},{\"id\":\"a\",\"layers\":[{\"ty\":4,\"ip"
     "\":5,\"op\":60,\"shapes\":[" SQUARE(0, 50) "," FL_RED "]},{\"ty\":4,"
     "\"ip\":5,\"op\":60,\"shapes\":[" SQUARE(0, 50) "," FL_BLUE "]}]}",
     {{14, 50, 50, NOTHING}, {15, 50, 50, {128, 255, 0, 0}},
      {15, 39, 50, NOTHING}, {15, 71, 50, NOTHING}, END}},
    {"turned composition", "{\"ty\":0,\"refId\":\"a\",\"ip\":0,\"op\":60,"
     "\"w\":40,\"h\":40,\"ks\":{\"p\":{\"k\":[50,50]},\"a\":{\"k\":[20,20]},"
     "\"r\":{\"k\":45}}}",
     "{\"id\":\"a\",\"layers\":[{\"ty\":4,\"ip\":0,\"op\":60,\"shapes\":["
     SQUARE(-100, 100) "," FL_RED "]}]}",
     {{0, 50, 50, RED}, {0, 50, 24, RED}, {0, 32, 32, NOTHING},
      {0, 50, 20, NOTHING}, END}},
    {"opacity of a whole layer", "{\"ks\":{\"o\":{\"k\":50}}," SHAPES "["
     "{\"ty\":\"gr\",\"it\":[" SQUARE(20, 60) "," FL_RED "]},{\"ty\":\"gr\","
     "\"it\":[" SQUARE(40, 80) "," FL_BLUE "]}]}", 0,
     {{0, 50, 50, {128, 255, 0, 0}}, {0, 70, 70, {128, 0, 0, 255}},
      {0, 90, 90, NOTHING}, END}},
    {"opacity of a group", "{" SHAPES "[{\"ty\":\"gr\",\"it\":["
     SQUARE(20, 60) "," FL_RED ",{\"ty\":\"tr\",\"o\":{\"k\":25}}]}]}", 0,
     {{0, 50, 50, {64, 255, 0, 0}}, {0, 70, 70, NOTHING}, END}},
    {"hole", "{" SHAPES "[" SQUARE(20, 80) "," SQUARE(40, 60) ",{\"ty\":\"fl"
     "\",\"r\":2,\"c\":{\"k\":[1,0,0]}}]}", 0,
     {{0, 30, 50, RED}, {0, 50, 50, NOTHING}, {0, 60, 60, RED}, END}},
    {"no hole", "{" SHAPES "[" SQUARE(20, 80) "," SQUARE(40, 60) ","
     "{\"ty\":\"fl\",\"r\":1,\"c\":{\"k\":[1,0,0]}}]}", 0,
     {{0, 30, 50, RED}, {0, 50, 50, RED}, END}},
    {"mask", "{\"masksProperties\":[{\"mode\":\"a\",\"pt\":{\"k\":{\"i\":[[0,"
     "0],[0,0],[0,0]],\"o\":[[0,0],[0,0],[0,0]],\"v\":[[0,0],[100,0],[0,100]"
     "],\"c\":true}},\"o\":{\"k\":100}},{\"mode\":\"s\",\"pt\":{\"k\":{\"i\""
     ":[[0,0],[0,0],[0,0]],\"o\":[[0,0],[0,0],[0,0]],\"v\":[[0,0],[40,0],[0,"
     "40]],\"c\":true}},\"o\":{\"k\":100}}]," SHAPES "[" SQUARE(0, 100) ","
     FL_RED "]}", 0,
     {{0, 30, 30, RED}, {0, 10, 10, NOTHING}, {0, 60, 60, NOTHING}, END}},
    {"matte", "{\"td\":1," SHAPES "[" SQUARE(20, 50) "," FL_GREEN "]},{\"tt\""
     ":1," SHAPES "[" SQUARE(0, 100) "," FL_RED "]}", 0,
     {{0, 30, 30, RED}, {0, 60, 60, NOTHING}, END}},
    {"inverted matte", "{\"td\":1," SHAPES "[" SQUARE(20, 50) "," FL_GREEN
     "]},{\"tt\":2," SHAPES "[" SQUARE(0, 100) "," FL_RED "]}", 0,
     {{0, 30, 30, NOTHING}, {0, 60, 60, RED}, END}},
    {"repeater", "{" SHAPES "[" SQUARE(0, 10) "," FL_RED ",{\"ty\":\"rp\","
     "\"c\":{\"k\":3},\"o\":{\"k\":1},\"tr\":{\"p\":{\"k\":[20,0]},\"so\":{"
     "\"k\":100},\"eo\":{\"k\":0}}}]}", 0,
     {{0, 5, 5, NOTHING}, {0, 25, 5, RED}, {0, 45, 5, {128, 255, 0, 0}},
      {0, 65, 5, NOTHING}, END}},
    {"star", "{" SHAPES "[{\"ty\":\"sr\",\"sy\":1,\"pt\":{\"k\":4},\"p\":{"
     "\"k\":[50,50]},\"or\":{\"k\":40},\"ir\":{\"k\":10}}," FL_RED "]}", 0,
     {{0, 50, 22, RED}, {0, 78, 50, RED}, {0, 65, 35, NOTHING}, END}},
    {"solid", "{\"ty\":1,\"sw\":40,\"sh\":20,\"sc\":\"#00Ff00\",\"ip\":0,"
     "\"op\":60}", 0,
     {{0, 39, 19, GREEN}, {0, 41, 10, NOTHING}, END}},
    {"skew", "{\"ks\":{\"sk\":{\"k\":45}}," SHAPES "[" RC(50, 50, 20, 40) ","
     FL_RED "]}", 0,
     {{0, 10, 40, RED}, {0, 50, 50, NOTHING}, {0, 0, 50, RED}, END}},
    {"a composition in itself", "{\"ty\":0,\"refId\":\"a\",\"ip\":0,\"op\":"
     "60}", "{\"id\":\"a\",\"layers\":[{\"ty\":0,\"refId\":\"a\",\"ip\":0,"
     "\"op\":60},{\"ty\":4,\"ip\":0,\"op\":60,\"shapes\":[" SQUARE(0, 50) ","
     FL_RED "]}]}",
     {{0, 30, 30, RED}, END}},
    {"parents in a ring", "{\"ind\":1,\"parent\":2,\"ty\":3},{\"ind\":2,"
     "\"parent\":1," SHAPES "[" SQUARE(0, 50) "," FL_RED "]}", 0,
     {{0, 30, 30, RED}, END}}};

static int pixel_wrong(const char *name, const known *k,
                       const unsigned char *argb)
{
    const unsigned char *p = argb + 4 * (k->y * SIDE + k->x);
    int c;

    for (c = 0; c < 4; ++c) {
        int off = (int)p[c] - k->argb[c];

        if (off > 3 || off < -3) {
            printf("%s, picture %d at %d,%d: %d %d %d %d, not %d %d %d %d\n",
                   name, k->frame, k->x, k->y, p[0], p[1], p[2], p[3],
                   k->argb[0], k->argb[1], k->argb[2], k->argb[3]);
            return 1;
        }
    }
    return 0;
}

/* Files that must be refused, or drawn without harm. */
static int odd_files(void)
{
    static const char *const refused[] = {
        "", "{", "[]", "{}", "null", "{\"w\":512}", "{\"layers\":[]}",
        "{\"op\":60,\"w\":0,\"layers\":[]}",
        "{\"op\":-1,\"layers\":[]}"};
    static const char empty[] = "{\"op\":60,\"layers\":[]}";
    static unsigned char argb[4 * 9 + 1];
    int wrong = 0;
    size_t i;
    lottie *l;

    for (i = 0U; i < sizeof(refused) / sizeof(refused[0]); ++i) {
        l = lottie_open((const unsigned char *)refused[i],
                        (unsigned long)strlen(refused[i]));
        if (l != 0) {
            printf("not refused: %s\n", refused[i]);
            lottie_close(l);
            ++wrong;
        }
    }
    l = lottie_open((const unsigned char *)empty,
                    (unsigned long)strlen(empty));
    memset(argb, 7, sizeof(argb));
    if (l == 0 || !lottie_draw(l, 1000UL, 3, 3, argb + 1) || argb[1] != 0U ||
        argb[36] != 0U || argb[0] != 7U || lottie_draw(l, 0UL, 0, 3, argb) ||
        lottie_draw(l, 0UL, 3, 5000, argb)) {
        printf("an empty drawing is wrong\n");
        ++wrong;
    }
    lottie_close(l);
    lottie_close(0);
    return wrong;
}

static int drawing_count(void)
{
    return (int)(sizeof(drawings) / sizeof(drawings[0]));
}

static unsigned char *drawing_json(int i, unsigned long *length)
{
    const drawing *d = &drawings[i];
    char *json = (char *)malloc(JSON_ROOM);

    if (json != 0) {
        sprintf(json,
                "{\"fr\":60,\"ip\":0,\"op\":60,\"w\":100,\"h\":100,"
                "\"layers\":[%s],\"assets\":[%s]}",
                d->layers, d->assets != 0 ? d->assets : "");
        *length = (unsigned long)strlen(json);
    }
    return (unsigned char *)json;
}

/* ---- drawings meant to do harm ---- */

typedef struct {
    char *at;
    char *end;
} text;

static void add(text *t, const char *what, int times)
{
    size_t len = strlen(what);

    while (times-- > 0 && (size_t)(t->end - t->at) > len) {
        memcpy(t->at, what, len);
        t->at += len;
    }
}

#define HARMS 9

static const char *harm(int kind, text *t)
{
    char s[200];
    int i;

    add(t, "{\"fr\":60,\"op\":60,\"layers\":[", 1);
    switch (kind) {
    case 0:
        add(t, "[", 3000000);
        return "brackets without end";
    case 1:
        add(t, "{" SHAPES "[", 1);
        add(t, "{\"ty\":\"gr\",\"it\":[", 100000);
        return "groups in groups";
    case 2:
        add(t, "{\"ty\":0,\"refId\":\"0\",\"op\":60}],\"assets\":[", 1);
        for (i = 0; i < 30; ++i) {
            sprintf(s, "{\"id\":\"%d\",\"layers\":[", i);
            add(t, s, 1);
            sprintf(s, "{\"ty\":0,\"refId\":\"%d\",\"op\":60},", i + 1);
            add(t, s, 60);
            add(t, "{" SHAPES "[" SQUARE(0, 512) "," FL_RED "]}]},", 1);
        }
        return "compositions, sixty times in each other";
    case 3:
        add(t, "{" SHAPES "[", 1);
        for (i = 0; i < 20; ++i) {
            add(t, "{\"ty\":\"gr\",\"it\":[", 1);
        }
        add(t, SQUARE(0, 512) "," FL_RED, 1);
        for (i = 0; i < 20; ++i) {
            add(t, "]},{\"ty\":\"rp\",\"c\":{\"k\":60}}", 1);
        }
        return "copies of copies";
    case 4:
        add(t, "{" SHAPES "[", 1);
        for (i = 0; i < 9000; ++i) {
            add(t, SQUARE(0, 512) "," FL_RED ",", 1);
        }
        return "all paths painted by all";
    case 5:
        add(t, "{" SHAPES "[{\"ty\":\"sh\",\"ks\":{\"k\":{\"c\":true,"
               "\"v\":[", 1);
        add(t, "[0,0],[512,512],[0,512],[512,0],", 4900);
        add(t, "],\"i\":[", 1);
        add(t, "[900,0],", 19600);
        add(t, "],\"o\":[", 1);
        add(t, "[0,900],", 19600);
        add(t, "]}}},", 1);
        for (i = 0; i < 300; ++i) {
            add(t, ST(3, ",\"lj\":2,\"d\":[{\"n\":\"d\",\"v\":{\"k\":1}"
                         "}]") ",", 1);
        }
        return "long dashed lines";
    case 6:
        add(t, "{" SHAPES "[", 1);
        for (i = 0; i < 9000; ++i) {
            add(t, "{\"ty\":\"gr\",\"it\":[" SQUARE(-900, 900) "," FL_BLUE
                   "," FL_RED ",{\"ty\":\"tr\",\"o\":{\"k\":50}}]},", 1);
        }
        return "large sheets put down";
    case 7:
        add(t, "{" SHAPES "[" LINE ",", 1);
        for (i = 0; i < 40000; ++i) {
            add(t, "{\"ty\":\"tm\",\"e\":{\"k\":50}},", 1);
        }
        return "trims";
    default:
        add(t, "{" SHAPES "[", 1);
        for (i = 0; i < 400; ++i) {
            add(t, "{\"ty\":\"gr\",\"it\":[" SQUARE(-900, 900) ",{\"ty\":"
                   "\"gf\",\"t\":2,\"s\":{\"k\":[9,9]},\"e\":{\"k\":[900,9]}"
                   ",\"h\":{\"k\":50},\"g\":{\"p\":2,\"k\":{\"k\":[0,1,0,0,"
                   "1,0,1,0,0,0,1,0]}}}]},", 1);
        }
        return "large gradients";
    }
}

/* None of them may take long, nor much memory. */
static int harms(void)
{
    const size_t room = 7000000U;
    unsigned char *argb = (unsigned char *)malloc(4U * 200U * 200U);
    char *json = (char *)malloc(room);
    int i;

    if (argb == 0 || json == 0) {
        return 1;
    }
    for (i = 0; i < HARMS; ++i) {
        text t;
        const char *name;
        double begin;
        double open_ms;
        unsigned long most;
        lottie *l;

        t.at = json;
        t.end = json + room;
        name = harm(i, &t);
        begin = now();
        l = lottie_open((unsigned char *)json, (unsigned long)(t.at - json));
        open_ms = now() - begin;
        begin = now();
        if (l != 0) {
            (void)lottie_draw(l, 1UL, 200, 200, argb);
        }
        most = l != 0 ? lottie_memory(l) / 1024UL : 0UL;
        printf("%-40s %4lu KB: %s %6.1f ms, picture %6.1f ms, %5lu KB\n",
               name, (unsigned long)(t.at - json) / 1024UL,
               l != 0 ? "opened " : "refused", open_ms, now() - begin, most);
        lottie_close(l);
    }
    free(argb);
    free(json);
    return 0;
}

static int self_test(void)
{
    static unsigned char argb[4 * SIDE * SIDE + 1];
    int count = drawing_count();
    int wrong = odd_files();
    int i;
    int k;

    for (i = 0; i < count; ++i) {
        const drawing *d = &drawings[i];
        unsigned long length = 0UL;
        unsigned char *json = drawing_json(i, &length);
        lottie *l = lottie_open(json, length);

        free(json);
        if (l == 0 || lottie_frames(l) != 60UL || lottie_rate(l) != 60UL) {
            printf("%s: cannot be read\n", d->name);
            ++wrong;
        }
        for (k = 0; l != 0 && d->at[k].frame >= 0; ++k) {
            unsigned char *to = argb + (k & 1); /* aligned and not */

            if (!lottie_draw(l, (unsigned long)d->at[k].frame, SIDE, SIDE,
                             to)) {
                ++wrong;
            }
            wrong += pixel_wrong(d->name, &d->at[k], to);
        }
        lottie_close(l);
    }
    printf("%d drawings, %d wrong\n", count, wrong);
    return wrong != 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "test") == 0) {
        return self_test();
    }
    if (argc > 1 && strcmp(argv[1], "harm") == 0) {
        return harms();
    }
    if (argc > 5 && strcmp(argv[1], "strip") == 0) {
        return strip(argc - 2, argv + 2);
    }
    if (argc > 5 && strcmp(argv[1], "frame") == 0) {
        return one_frame(argv + 2);
    }
    if (argc > 3 && strcmp(argv[1], "time") == 0) {
        return times(argc - 2, argv + 2);
    }
    if (argc > 4 && strcmp(argv[1], "fuzz") == 0) {
        return fuzz(argc - 2, argv + 2);
    }
    fprintf(stderr, "see the beginning of host_lottie.c\n");
    return 2;
}
