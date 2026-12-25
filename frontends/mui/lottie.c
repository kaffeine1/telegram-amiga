/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The animated stickers: see lottie.h.
 *
 * The JSON is read once into small structs. For each picture the values are
 * worked out, the curves become short lines, the lines leave in a grid how
 * much of each pixel they cover, and a sweep over the grid paints it. The
 * files come from strangers: whatever is counted in them has a limit here.
 */

#include "lottie.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define JSON_MAX (8UL * 1024UL * 1024UL)
#define KEPT_MAX (12UL * 1024UL * 1024UL) /* what one sticker is read into */
#define BLOCK_SIZE 8000UL
#define SIDE_MAX 2048
#define COMPS_MAX 1024
#define LAYERS_MAX 4096    /* in all */
#define ITEMS_MAX 40000    /* groups, paths and paints, in all */
#define TRIMS_MAX 1000
#define SCANNED_MAX (32UL * 1024UL * 1024UL) /* groups told again */
#define VERTICES_MAX 20000 /* of one path */
#define GROUPS_DEEP 24     /* groups in groups */
#define COMPS_DEEP 8       /* compositions in compositions */
#define PARENTS_DEEP 64
#define SHEETS 12          /* pictures under way at the same time */
#define COPIES_MAX 64      /* that a repeater makes */
#define STOPS_MAX 384      /* numbers of a gradient */
#define DASHES_MAX 8
#define SPOTS_MAX 60000   /* points of the paths of one layer */
/* What one picture may cost, about a pixel each: this much and as many times
   its size. Those met so far need less than a tenth of it. */
#define WORK_MAX 4000000L
#define WORK_TIMES 40L
#define CURVE_STEPS 64
#define TOLERANCE 0.1f     /* how far a line may be from its curve */
#define FAR 1000000.0f

#define PI 3.14159265358979f

/* A pixel is 0xAARRGGBB with the colours multiplied by alpha. */
typedef unsigned int pixel;

typedef struct {
    float a; /* x' = a x + c y + e */
    float b; /* y' = b x + d y + f */
    float c;
    float d;
    float e;
    float f;
} mat;

typedef struct {
    int x0;
    int y0;
    int x1;
    int y1;
} rect;

/* Where the long arrays and objects of the JSON begin and end, in the order
   they begin in: what is in them is passed over many times. */
typedef struct {
    const unsigned char *begin;
    const unsigned char *end;
} stretch;

typedef struct {
    stretch *list;
    long count;
} stretches;

/* A value in the JSON: at its first character. at = 0: there is none. */
typedef struct {
    const unsigned char *at;
    const unsigned char *end;
    const stretches *known;
} js;

/* From s at t to e at the time of the next key. The values of a path are the
   number of its points, 1 if it is closed, and for each point x, y, the same
   for the handle after it and for the one before it. */
typedef struct {
    float t;
    const float *s;
    const float *e;
    const float *bend; /* handles of a curved way, 0 = straight */
    const float *ease; /* ox oy ix iy for each part, 0 = even */
    unsigned char eases;
    unsigned char hold;
} key;

typedef struct {
    const float *fixed; /* when it has no keys */
    const key *keys;
    int count;
    int dims;
} prop;

typedef struct {
    prop anchor;
    prop place;
    prop place_y; /* when x and y have keys of their own */
    prop scale;
    prop turn;
    prop skew;
    prop axis;
    prop opacity;
    int split;
    int still; /* m is good for ever */
    mat m;
} transform;

typedef struct {
    prop copies;
    prop offset;
    prop from; /* opacity of the first and of the last one */
    prop to;
    transform tf;
} repeater;

typedef struct group {
    struct group *next; /* a group comes after the one it is in */
    struct group *up;
    transform tf;
    const repeater *repeat; /* it is the copy number `copy` of one */
    int copy;
    int paints; /* in it, and in the groups in it */
    /* of the picture under way */
    mat m;
    float alpha;
    float apart; /* it is drawn apart, then put down with this opacity */
    int nest;
} group;

#define PATH_FREE 0
#define PATH_ELLIPSE 1
#define PATH_RECT 2
#define PATH_STAR 3

typedef struct path {
    struct path *next;
    group *in;
    int kind;
    int back;     /* drawn the other way round */
    int polygon;
    int cut;      /* something trims it */
    const prop *v; /* PATH_FREE: 1, ELLIPSE: 2, RECT: 3, STAR: 7 */
    int run;      /* of the picture under way: its pieces in runs[] */
    int runs;
} path;

/* The paths since a group began. */
typedef struct {
    const path *before; /* the last one before them, 0 = none */
    int count;
} since;

typedef struct trim {
    struct trim *next;
    prop from;
    prop to;
    prop offset;
    int one_long; /* its paths count as one, end to end */
    since on;     /* the paths it trims */
} trim;

#define PAINT_FILL 0
#define PAINT_STROKE 1

typedef struct {
    int radial;
    int stops;
    prop from;
    prop to;
    prop focus;
    prop angle;
    prop ramp;
} gradient;

typedef struct {
    int count;
    prop length[DASHES_MAX];
    prop offset;
} dashes;

typedef struct paint {
    struct paint *next; /* the one drawn after it, so above it */
    group *in;
    int kind;
    int evenodd;
    int cap;
    int join;
    float miter;
    prop colour;
    prop opacity;
    prop width;
    const gradient *grad;
    const dashes *dash;
    since on; /* the paths it paints */
} paint;

typedef struct mask {
    struct mask *next;
    int mode; /* 'a', 's' or 'i' */
    int inverted;
    prop shape;
    prop opacity;
} mask;

struct comp;

typedef struct layer {
    int hidden;
    int index; /* the names layers have for each other */
    int parent_index;
    struct layer *parent;
    float ip;
    float op;
    float st;
    float sr;
    transform tf;
    struct comp *ref; /* it shows this one, w x h */
    float w;
    float h;
    prop remap;
    int has_remap;
    group *groups;
    path *paths;
    int path_count;
    trim *trims;
    paint *paints;
    const mask *masks;
    int matte; /* 1, 2: the layer before it says where it shows, or not */
    int is_matte;
    mat m; /* of the picture under way: without its parents */
    unsigned long stamp;
} layer;

typedef struct comp {
    js id; /* only while the file is read */
    layer *layers;
    int count;
    int busy;
} comp;

typedef struct block {
    struct block *next;
    unsigned long used;
    unsigned long size;
    unsigned long spare; /* so that what follows is aligned */
} block;

typedef struct {
    float x;
    float y;
    int soft; /* amid a curve: no corner */
} spot;

typedef struct {
    int at;
    int count;
    int closed;
} run;

/* A piece of a line that is to become as wide as a pen. */
typedef struct {
    float x;
    float y;
    float dx; /* its direction */
    float dy;
    float len;
    int soft;
} leg;

typedef struct {
    pixel *px;
    unsigned long have; /* pixels */
    rect used; /* all others are 0 */
} sheet;

struct lottie {
    block *blocks;
    unsigned long kept;
    int items; /* these four have a limit while the file is read */
    int layers;
    int trims;
    unsigned long scanned;
    int no_memory;
    int w;
    int h;
    float ip;
    float op;
    float rate;
    comp *comps; /* the last one is the drawing itself */
    int comp_count;
    unsigned long stamps;
    long work;
    /* the picture under way */
    int width;
    int height;
    sheet sheets[SHEETS]; /* the first one is the caller's */
    int sheet_own;
    int *cells; /* how the cover changes from a pixel to the next */
    unsigned long cells_have;
    unsigned int *marks; /* a bit for each cell that is not 0 */
    unsigned long marks_have;
    int stride;
    int words;
    int ink_top;
    int ink_bottom;
    rect clip;
    spot *spots;
    unsigned long spots_have;
    int spot_count;
    run *runs;
    unsigned long runs_have;
    int run_count;
    leg *legs;
    unsigned long legs_have;
    float *shape; /* a path between two keys */
    unsigned long shape_have;
    pixel ramp[256];
    unsigned int whole[256]; /* 255 / alpha, 16 bits after the point */
};

static const float zeros[4] = {0.0f, 0.0f, 0.0f, 0.0f};
static const float ones[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
static const float hundreds[4] = {100.0f, 100.0f, 100.0f, 100.0f};
static const mat unmoved = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};

/* ---- memory ---- */

/* Zeroed memory that stays until the sticker is closed. */
static void *keep(lottie *l, unsigned long size)
{
    block *b = l->blocks;
    void *p;

    size = (size + 7UL) & ~7UL;
    if (b == 0 || b->size - b->used < size) {
        unsigned long whole = size > BLOCK_SIZE / 4UL ? size : BLOCK_SIZE;

        if (l->kept + whole > KEPT_MAX) {
            return 0;
        }
        b = (block *)malloc(sizeof(block) + (size_t)whole);
        if (b == 0) {
            return 0;
        }
        l->kept += whole + (unsigned long)sizeof(block);
        b->used = 0UL;
        b->size = whole;
        if (whole == size && l->blocks != 0) { /* the first has room yet */
            b->next = l->blocks->next;
            l->blocks->next = b;
        } else {
            b->next = l->blocks;
            l->blocks = b;
        }
    }
    p = (unsigned char *)(b + 1) + b->used;
    b->used += size;
    memset(p, 0, (size_t)size);
    return p;
}

/* Another one of the things there may be ITEMS_MAX of. */
static void *keep_item(lottie *l, unsigned long size)
{
    return ++l->items > ITEMS_MAX ? 0 : keep(l, size);
}

/* Room for `want` things, what is there stays. */
static int grow(lottie *l, void **p, unsigned long *have, unsigned long want,
                unsigned long size)
{
    void *more;

    if (want <= *have) {
        return 1;
    }
    if (*have > 0UL) {
        want += want / 2UL + 32UL;
    }
    more = realloc(*p, (size_t)(want * size));
    if (more == 0) {
        l->no_memory = 1;
        return 0;
    }
    *p = more;
    *have = want;
    return 1;
}

/* ---- numbers ---- */

static float limited(float v, float low, float high)
{
    return v > low ? (v < high ? v : high) : low; /* not a number: low */
}

/* 1 / root(v), for v > 0. */
static float unroot(float v)
{
#if defined(__GNUC__) && (defined(__PPC__) || defined(__powerpc__))
    double guess; /* the G4 has no square root, but a guess at this */
    double half = 0.5 * (double)v;

    __asm__("frsqrte %0,%1" : "=f"(guess) : "f"((double)v));
    guess *= 1.5 - half * guess * guess; /* 1/32 off, then 1/700 */
    guess *= 1.5 - half * guess * guess; /* 1/300000 */
    return (float)guess;
#else
    return 1.0f / (float)sqrt((double)v);
#endif
}

static float root(float v)
{
#if defined(__GNUC__) && (defined(__PPC__) || defined(__powerpc__))
    return v > 0.0f ? v * unroot(v) : 0.0f;
#else
    return v > 0.0f ? (float)sqrt((double)v) : 0.0f;
#endif
}

/* First n, then m. */
static mat mat_times(const mat *m, const mat *n)
{
    mat r;

    r.a = m->a * n->a + m->c * n->b;
    r.b = m->b * n->a + m->d * n->b;
    r.c = m->a * n->c + m->c * n->d;
    r.d = m->b * n->c + m->d * n->d;
    r.e = m->a * n->e + m->c * n->f + m->e;
    r.f = m->b * n->e + m->d * n->f + m->f;
    return r;
}

/* 0 = it cannot be undone. */
static int mat_undo(const mat *m, mat *r)
{
    float det = m->a * m->d - m->b * m->c;

    if (!(det > 1e-9f || det < -1e-9f) || !(det < 1e12f && det > -1e12f)) {
        return 0;
    }
    det = 1.0f / det;
    r->a = m->d * det;
    r->b = -m->b * det;
    r->c = -m->c * det;
    r->d = m->a * det;
    r->e = -(r->a * m->e + r->c * m->f);
    r->f = -(r->b * m->e + r->d * m->f);
    return 1;
}

/* ---- the JSON ---- */

static void js_space(js *v)
{
    while (v->at < v->end && *v->at <= ' ') {
        ++v->at;
    }
}

/* Past a string that begins here. */
static void js_string(js *v)
{
    const unsigned char *p = v->at + 1;

    while (p < v->end && *p != '"') {
        p += *p == '\\' && v->end - p > 1 ? 2 : 1;
    }
    v->at = p < v->end ? p + 1 : v->end;
}

/* Past the array or object here if it is a long one; 0 = it is not. */
static int js_leap(js *v)
{
    long low = 0L;
    long high = v->known->count;

    while (low < high) {
        long mid = (low + high) / 2L;
        const stretch *s = &v->known->list[mid];

        if (s->begin == v->at) {
            v->at = s->end;
            return 1;
        }
        if (s->begin < v->at) {
            low = mid + 1L;
        } else {
            high = mid;
        }
    }
    return 0;
}

/* Past the value that begins here, however deep it is. */
static void js_pass(js *v)
{
    long deep = 0L;

    js_space(v);
    if (v->at < v->end && (*v->at == '{' || *v->at == '[') && js_leap(v)) {
        return;
    }
    while (v->at < v->end) {
        unsigned char c = *v->at;

        if (c >= '-' && c <= ':') { /* most are of numbers */
            ++v->at;
        } else if (c == '"') {
            js_string(v);
            if (deep == 0L) {
                return;
            }
        } else if (c == '{' || c == '[') {
            ++deep;
            ++v->at;
        } else if (c == '}' || c == ']') {
            if (deep == 0L) {
                return; /* there was no value */
            }
            ++v->at;
            if (--deep == 0L) {
                return;
            }
        } else if (deep == 0L && c == ',') {
            return;
        } else {
            ++v->at;
        }
    }
}

#define STRETCH_LONG 128
#define STRETCHES_MAX 100000L

/* Finds the long ones. One that is short is taken off the list when it ends:
   those in it are shorter and were taken off before it. */
static void js_stretches(js v, stretches *k)
{
    long most = (long)(v.end - v.at) / STRETCH_LONG * 2L + 1000L;
    long open = -1L; /* the innermost one that has not ended */
    long *up;        /* for each one, the one it is in */

    most = most < STRETCHES_MAX ? most : STRETCHES_MAX;
    k->count = 0L;
    k->list = (stretch *)malloc((size_t)most * sizeof(stretch));
    up = (long *)malloc((size_t)most * sizeof(long));
    while (v.at < v.end && k->list != 0 && up != 0) {
        unsigned char c = *v.at;

        if (c == '"') {
            js_string(&v);
            continue;
        }
        if (c == '{' || c == '[') {
            if (k->count == most) { /* then none is known */
                k->count = 0L;
                break;
            }
            k->list[k->count].begin = v.at;
            k->list[k->count].end = v.end;
            up[k->count] = open;
            open = k->count++;
        } else if ((c == '}' || c == ']') && open >= 0L) {
            k->list[open].end = v.at + 1;
            if (v.at - k->list[open].begin < STRETCH_LONG) {
                k->count = open;
            }
            open = up[open];
        }
        ++v.at;
    }
    free(up);
}

static int js_is(const js *v, int what)
{
    js s = *v;

    if (s.at == 0) {
        return 0;
    }
    js_space(&s);
    return s.at < s.end && *s.at == what;
}

/* Into an array or an object. */
static int js_into(js *v, int what)
{
    if (!js_is(v, what)) {
        return 0;
    }
    js_space(v);
    ++v->at;
    return 1;
}

/* At the next thing of an array or an object. */
static int js_more(js *v)
{
    js_space(v);
    while (v->at < v->end && *v->at == ',') {
        ++v->at;
        js_space(v);
    }
    return v->at < v->end && *v->at != ']' && *v->at != '}';
}

static int js_count(js v)
{
    int n = 0;

    if (js_into(&v, '[')) {
        while (js_more(&v)) {
            js_pass(&v);
            ++n;
        }
    }
    return n;
}

/* The values with these names, separated by blanks, of an object. */
static void js_fields(js v, const char *names, js *out, int count)
{
    int i;

    for (i = 0; i < count; ++i) {
        out[i].at = 0;
        out[i].end = v.end;
        out[i].known = v.known;
    }
    if (!js_into(&v, '{')) {
        return;
    }
    while (js_more(&v)) {
        const unsigned char *name = v.at + 1;
        const char *n = names;
        size_t len;

        if (*v.at != '"') {
            js_pass(&v);
            continue;
        }
        js_string(&v);
        len = (size_t)(v.at - name) - (v.at > name ? 1U : 0U);
        js_space(&v);
        if (v.at < v.end && *v.at == ':') {
            ++v.at;
        }
        for (i = 0; i < count; ++i) {
            const char *stop = strchr(n, ' ');
            size_t its = stop != 0 ? (size_t)(stop - n) : strlen(n);

            if (its == len && memcmp(n, name, len) == 0) {
                out[i].at = v.at;
                break;
            }
            n += its + (stop != 0 ? 1U : 0U);
        }
        js_pass(&v);
    }
}

/* The number here, 0 if it is none, and past it. */
static float js_number(js *v)
{
    double n = 0.0;
    double part = 1.0;
    int minus = 0;
    int power = 0;
    int down = 0;
    const unsigned char *p;

    js_space(v);
    p = v->at;
    if (p >= v->end || (*p != '-' && *p != '.' && (*p < '0' || *p > '9'))) {
        n = p < v->end && *p == 't' ? 1.0 : 0.0; /* true */
        js_pass(v);
        return (float)n;
    }
    if (*p == '-') {
        minus = 1;
        ++p;
    }
    while (p < v->end && *p >= '0' && *p <= '9') {
        n = n < 1e12 ? n * 10.0 + (double)(*p - '0') : n;
        ++p;
    }
    if (p < v->end && *p == '.') {
        ++p;
        while (p < v->end && *p >= '0' && *p <= '9') {
            if (part < 1e12) {
                part *= 10.0;
                n = n * 10.0 + (double)(*p - '0');
            }
            ++p;
        }
        n /= part;
    }
    if (p < v->end && (*p == 'e' || *p == 'E')) {
        ++p;
        if (p < v->end && (*p == '-' || *p == '+')) {
            down = *p == '-';
            ++p;
        }
        while (p < v->end && *p >= '0' && *p <= '9') {
            power = power < 100 ? power * 10 + (*p - '0') : power;
            ++p;
        }
        power = power < 40 ? power : 40;
        while (power-- > 0) {
            n = down ? n / 10.0 : n * 10.0;
        }
    }
    n = n < 1e9 ? n : 1e9;
    v->at = p;
    js_pass(v); /* what is left of something that was no number */
    return (float)(minus ? -n : n);
}

static float js_float(js v, float usual)
{
    return v.at != 0 ? js_number(&v) : usual;
}

static int js_int(js v, int usual)
{
    return v.at != 0 ? (int)js_number(&v) : usual;
}

/* Up to `most` numbers, of an array or a single one; returns how many. */
static int js_floats(js v, float *out, int most)
{
    int n = 0;

    if (v.at == 0) {
        return 0;
    }
    if (!js_is(&v, '[')) {
        out[0] = js_number(&v);
        return 1;
    }
    (void)js_into(&v, '[');
    while (n < most && js_more(&v)) {
        out[n++] = js_number(&v);
    }
    return n;
}

/* The first two letters of a string, as one number. */
static int js_kind(js v)
{
    int kind = 0;
    int i;

    if (!js_into(&v, '"')) {
        return 0;
    }
    for (i = 0; i < 2 && v.at < v.end && *v.at != '"'; ++i) {
        kind = kind * 256 + *v.at++;
    }
    return kind;
}

#define KIND(a, b) ((a) * 256 + (b))

static int js_same(js a, js b)
{
    js x = a;
    js y = b;

    if (!js_is(&a, '"') || !js_is(&b, '"')) {
        return 0;
    }
    js_space(&a);
    js_space(&b);
    x = a;
    y = b;
    js_string(&x);
    js_string(&y);
    return x.at - a.at == y.at - b.at &&
           memcmp(a.at, b.at, (size_t)(x.at - a.at)) == 0;
}

/* ---- values that change, read ---- */

/* `dims` numbers, those that are missing as in `usual`. */
static const float *floats_read(lottie *l, js v, int dims, const float *usual)
{
    float *f = (float *)keep(l, (unsigned long)dims * sizeof(float));
    int n;

    if (f == 0) {
        return 0;
    }
    for (n = js_floats(v, f, dims); n < dims; ++n) {
        f[n] = n < 4 ? usual[n] : 0.0f;
    }
    return f;
}

/* Pairs of numbers, each into its own place of six. */
static void pairs_read(js v, float *out, int count)
{
    if (!js_into(&v, '[')) {
        return;
    }
    while (count-- > 0 && js_more(&v)) {
        (void)js_floats(v, out, 2);
        js_pass(&v);
        out += 6;
    }
}

static const float *path_read(lottie *l, js v)
{
    js f[4]; /* v i o c */
    float *p;
    int count;
    int i;

    if (js_is(&v, '[')) { /* the keys have it in an array */
        (void)js_into(&v, '[');
    }
    js_fields(v, "v i o c", f, 4);
    count = js_count(f[0]);
    if (count > VERTICES_MAX) {
        return 0;
    }
    p = (float *)keep(l, (2UL + 6UL * (unsigned long)count) * sizeof(float));
    if (p == 0) {
        return 0;
    }
    p[0] = (float)count;
    p[1] = js_float(f[3], 0.0f);
    pairs_read(f[0], p + 2, count);
    pairs_read(f[2], p + 4, count);
    pairs_read(f[1], p + 6, count);
    for (i = 0; i < count; ++i) { /* the handles are told from the point */
        float *q = p + 2 + 6 * i;

        q[2] += q[0];
        q[3] += q[1];
        q[4] += q[0];
        q[5] += q[1];
    }
    return p;
}

/* dims = 0: a path. */
static const float *value_read(lottie *l, js v, int dims, const float *usual)
{
    return dims == 0 ? path_read(l, v) : floats_read(l, v, dims, usual);
}

/* 0 = no memory. */
static int ease_read(lottie *l, key *k, js in, js out, int dims)
{
    js i[2];
    js o[2];
    float v[4][4];
    int most = 1;
    int even = 1;
    int n;
    int c;
    float *e;

    js_fields(in, "x y", i, 2);
    js_fields(out, "x y", o, 2);
    if (i[0].at == 0 || o[0].at == 0) {
        return 1;
    }
    for (c = 0; c < 4; ++c) {
        n = js_floats((c & 2) == 0 ? o[c & 1] : i[c & 1], v[c], 4);
        most = n > most ? n : most;
        for (; n < 4; ++n) {
            v[c][n] = n > 0 ? v[c][n - 1] : 0.0f;
        }
    }
    most = most > dims ? (dims > 0 ? dims : 1) : most;
    for (n = 0; n < most; ++n) {
        even = even && v[0][n] == v[1][n] && v[2][n] == v[3][n];
    }
    if (even) {
        return 1;
    }
    e = (float *)keep(l, (unsigned long)most * 4UL * sizeof(float));
    if (e == 0) {
        return 0;
    }
    for (n = 0; n < most; ++n) {
        for (c = 0; c < 4; ++c) {
            e[4 * n + c] = (c & 1) == 0 ? limited(v[c][n], 0.0f, 1.0f)
                                        : v[c][n];
        }
    }
    k->ease = e;
    k->eases = (unsigned char)most;
    return 1;
}

/* The handles of a curved way, from the points they belong to. */
static int bend_read(lottie *l, key *k, js to, js ti)
{
    float v[4];
    float *b;

    v[0] = v[1] = v[2] = v[3] = 0.0f;
    (void)js_floats(to, v, 2);
    (void)js_floats(ti, v + 2, 2);
    if (v[0] == 0.0f && v[1] == 0.0f && v[2] == 0.0f && v[3] == 0.0f) {
        return 1;
    }
    b = (float *)keep(l, sizeof(v));
    if (b == 0) {
        return 0;
    }
    memcpy(b, v, sizeof(v));
    k->bend = b;
    return 1;
}

static int keys_read(lottie *l, js v, prop *p, const float *usual)
{
    int count = js_count(v);
    key *keys = (key *)keep(l, (unsigned long)count * sizeof(key));
    int i;

    if (keys == 0) {
        return 0;
    }
    (void)js_into(&v, '[');
    for (i = 0; i < count && js_more(&v); ++i) {
        key *k = &keys[i];
        js f[8];

        js_fields(v, "t s e i o h to ti", f, 8);
        js_pass(&v);
        k->t = js_float(f[0], 0.0f);
        if (i > 0 && k->t < keys[i - 1].t) {
            k->t = keys[i - 1].t;
        }
        k->hold = (unsigned char)(js_float(f[5], 0.0f) != 0.0f);
        if (f[1].at != 0) {
            k->s = value_read(l, f[1], p->dims, usual);
            if (k->s == 0) {
                return 0;
            }
        } else if (i > 0) { /* the old form: the last one has only a time */
            k->s = keys[i - 1].e;
        }
        if (f[2].at != 0) {
            k->e = value_read(l, f[2], p->dims, usual);
            if (k->e == 0) {
                return 0;
            }
        }
        if (!ease_read(l, k, f[3], f[4], p->dims) ||
            (p->dims == 2 && !bend_read(l, k, f[6], f[7]))) {
            return 0;
        }
    }
    p->count = i;
    for (i = p->count - 1; i >= 0; --i) { /* the new form has no ends */
        if (keys[i].s == 0) {
            keys[i].s = i + 1 < p->count ? keys[i + 1].s : p->fixed;
        }
        if (keys[i].e == 0) {
            keys[i].e = i + 1 < p->count ? keys[i + 1].s : keys[i].s;
        }
    }
    p->keys = keys;
    return 1;
}

/* `usual` is what it is when it is missing; dims = 0: a path. 0 = no
   memory. */
static int prop_read(lottie *l, js v, prop *p, int dims, const float *usual)
{
    js k = v;
    js inside;

    p->fixed = dims == 0 ? zeros : usual;
    p->keys = 0;
    p->count = 0;
    p->dims = dims;
    if (js_is(&v, '{')) {
        js_fields(v, "k", &k, 1);
    }
    if (k.at == 0) {
        return 1;
    }
    inside = k;
    if (js_into(&inside, '[') && js_is(&inside, '{')) {
        js t[1];

        js_fields(inside, "t", t, 1);
        if (t[0].at != 0) {
            return keys_read(l, k, p, usual);
        }
    }
    p->fixed = value_read(l, k, dims, usual);
    return p->fixed != 0;
}

/* ---- values that change, at a time ---- */

/* How far along y the curve is where it is `x` along x. */
static float ease_at(const float *e, float x)
{
    float cx = 3.0f * e[0];
    float bx = 3.0f * (e[2] - e[0]) - cx;
    float ax = 1.0f - cx - bx;
    float cy = 3.0f * e[1];
    float by = 3.0f * (e[3] - e[1]) - cy;
    float ay = 1.0f - cy - by;
    float low = 0.0f;
    float high = 1.0f;
    float t = x;
    int i;

    for (i = 0; i < 16; ++i) {
        float off = ((ax * t + bx) * t + cx) * t - x;
        float slope = (3.0f * ax * t + 2.0f * bx) * t + cx;
        float next;

        if (off < 0.0005f && off > -0.0005f) {
            break;
        }
        if (off > 0.0f) {
            high = t;
        } else {
            low = t;
        }
        next = slope > 0.01f ? t - off / slope : -1.0f;
        t = next > low && next < high ? next : (low + high) * 0.5f;
    }
    return ((ay * t + by) * t + cy) * t;
}

/* The key it is at, and how much of the way to the next one is done. */
static const key *prop_key(const prop *p, float t, float *part)
{
    int low = 0;
    int high = p->count; /* the key is before it */
    const key *k;

    while (high - low > 1) {
        int mid = (low + high) / 2;

        if (p->keys[mid].t <= t) {
            low = mid;
        } else {
            high = mid;
        }
    }
    k = &p->keys[low];
    *part = 0.0f;
    if (!k->hold && low + 1 < p->count && t > k->t) {
        *part = limited((t - k->t) / (k[1].t - k->t), 0.0f, 1.0f);
    }
    return k;
}

static float key_part(const key *k, int dim, float part)
{
    if (k->ease == 0 || part <= 0.0f || part >= 1.0f) {
        return part;
    }
    return ease_at(k->ease + 4 * (dim < k->eases ? dim : k->eases - 1), part);
}

#define WAY_STEPS 16

/* The place on a curved way, as much of its length done as told. */
static void way_at(const key *k, float part, float *out)
{
    float at[WAY_STEPS + 1];
    float x[WAY_STEPS + 1];
    float y[WAY_STEPS + 1];
    float x1 = k->s[0] + k->bend[0];
    float y1 = k->s[1] + k->bend[1];
    float x2 = k->e[0] + k->bend[2];
    float y2 = k->e[1] + k->bend[3];
    int i;

    at[0] = 0.0f;
    for (i = 0; i <= WAY_STEPS; ++i) {
        float t = (float)i / (float)WAY_STEPS;
        float u = 1.0f - t;
        float a = u * u * u;
        float b = 3.0f * u * u * t;
        float c = 3.0f * u * t * t;
        float d = t * t * t;

        x[i] = a * k->s[0] + b * x1 + c * x2 + d * k->e[0];
        y[i] = a * k->s[1] + b * y1 + c * y2 + d * k->e[1];
        if (i > 0) {
            float dx = x[i] - x[i - 1];
            float dy = y[i] - y[i - 1];

            at[i] = at[i - 1] + root(dx * dx + dy * dy);
        }
    }
    part *= at[WAY_STEPS];
    for (i = 1; i < WAY_STEPS && at[i] < part; ++i) {
    }
    part = at[i] > at[i - 1] ? (part - at[i - 1]) / (at[i] - at[i - 1])
                             : 0.0f; /* may be out of 0..1: it goes past */
    out[0] = x[i - 1] + (x[i] - x[i - 1]) * part;
    out[1] = y[i - 1] + (y[i] - y[i - 1]) * part;
}

static void prop_at(const prop *p, float t, float *out)
{
    const key *k;
    float part;
    float eased = 0.0f;
    int i;

    if (p->count == 0) {
        for (i = 0; i < p->dims; ++i) {
            out[i] = p->fixed[i];
        }
        return;
    }
    k = prop_key(p, t, &part);
    if (k->bend != 0 && part > 0.0f) {
        way_at(k, key_part(k, 0, part), out);
        return;
    }
    for (i = 0; i < p->dims; ++i) {
        if (i == 0 || i < k->eases) {
            eased = key_part(k, i, part);
        }
        out[i] = k->s[i] + (k->e[i] - k->s[i]) * eased;
    }
}

static float prop_one(const prop *p, float t)
{
    float v;

    if (p->count == 0) {
        return p->fixed[0];
    }
    prop_at(p, t, &v); /* it has one part */
    return v;
}

static float opacity_at(const prop *p, float t)
{
    return limited(prop_one(p, t) * 0.01f, 0.0f, 1.0f);
}

/* A path at a time; the one that changes is in l->shape. 0 = none. */
static const float *path_at(lottie *l, const prop *p, float t)
{
    const key *k;
    const float *s;
    const float *e;
    float part;
    int count;
    int i;

    if (p->count == 0) {
        return p->fixed;
    }
    k = prop_key(p, t, &part);
    s = k->s;
    e = k->e;
    if (part <= 0.0f || s[0] != e[0]) {
        return s;
    }
    part = key_part(k, 0, part);
    count = 2 + 6 * (int)s[0];
    if (!grow(l, (void **)&l->shape, &l->shape_have, (unsigned long)count,
              sizeof(float))) {
        return 0;
    }
    l->shape[0] = s[0];
    l->shape[1] = s[1];
    for (i = 2; i < count; ++i) {
        l->shape[i] = s[i] + (e[i] - s[i]) * part;
    }
    return l->shape;
}

/* ---- transforms ---- */

/* Copy `times` of what a repeater makes, 1 = as it is told. */
static mat transform_at(const transform *tf, float t, float times)
{
    mat m;
    mat n;
    float anchor[2];
    float place[2];
    float scale[2];
    float turn = prop_one(&tf->turn, t) * times;
    float skew = prop_one(&tf->skew, t);
    float c = 1.0f;
    float s = 0.0f;

    prop_at(&tf->anchor, t, anchor);
    if (tf->split) {
        place[0] = prop_one(&tf->place, t);
        place[1] = prop_one(&tf->place_y, t);
    } else {
        prop_at(&tf->place, t, place);
    }
    prop_at(&tf->scale, t, scale);
    scale[0] *= 0.01f;
    scale[1] *= 0.01f;
    if (times != 1.0f) {
        scale[0] = (float)pow(fabs((double)scale[0]), (double)times);
        scale[1] = (float)pow(fabs((double)scale[1]), (double)times);
        place[0] = place[0] * times + anchor[0]; /* about its anchor */
        place[1] = place[1] * times + anchor[1];
    }
    if (turn != 0.0f) {
        double way = (double)(turn * (PI / 180.0f));

        c = (float)cos(way);
        s = (float)sin(way);
    }
    m.a = c;
    m.b = s;
    m.c = -s;
    m.d = c;
    m.e = place[0];
    m.f = place[1];
    if (skew != 0.0f) { /* turned to the axis, pushed over, turned back */
        double way = (double)(prop_one(&tf->axis, t) * (PI / 180.0f));
        float push = -(float)tan((double)(limited(skew, -85.0f, 85.0f) *
                                          (PI / 180.0f)));

        c = (float)cos(way);
        s = (float)sin(way);
        n.a = 1.0f + push * c * s;
        n.b = -push * s * s;
        n.c = push * c * c;
        n.d = 1.0f - push * c * s;
        n.e = 0.0f;
        n.f = 0.0f;
        m = mat_times(&m, &n);
    }
    m.a *= scale[0];
    m.b *= scale[0];
    m.c *= scale[1];
    m.d *= scale[1];
    m.e -= m.a * anchor[0] + m.c * anchor[1];
    m.f -= m.b * anchor[0] + m.d * anchor[1];
    return m;
}

/* The members a, p, s, r, sk, sa, o and rz of `v`. 0 = no memory. */
static int transform_read(lottie *l, js v, transform *tf)
{
    js f[8];
    js place[3];

    js_fields(v, "a p s r sk sa o rz", f, 8);
    js_fields(f[1], "s x y", place, 3);
    tf->split = place[1].at != 0 && place[2].at != 0;
    if (tf->split) {
        if (!prop_read(l, place[1], &tf->place, 1, zeros) ||
            !prop_read(l, place[2], &tf->place_y, 1, zeros)) {
            return 0;
        }
    } else if (!prop_read(l, f[1], &tf->place, 2, zeros)) {
        return 0;
    }
    if (!prop_read(l, f[0], &tf->anchor, 2, zeros) ||
        !prop_read(l, f[2], &tf->scale, 2, hundreds) ||
        !prop_read(l, f[3].at != 0 ? f[3] : f[7], &tf->turn, 1, zeros) ||
        !prop_read(l, f[4], &tf->skew, 1, zeros) ||
        !prop_read(l, f[5], &tf->axis, 1, zeros) ||
        !prop_read(l, f[6], &tf->opacity, 1, hundreds)) {
        return 0;
    }
    tf->still = tf->anchor.count == 0 && tf->place.count == 0 &&
                tf->place_y.count == 0 && tf->scale.count == 0 &&
                tf->turn.count == 0 && tf->skew.count == 0 &&
                tf->axis.count == 0;
    if (tf->still) {
        tf->m = transform_at(tf, 0.0f, 1.0f);
    }
    return 1;
}

/* ---- shapes, read ---- */

/* The layer being read, and the ends of its lists. */
typedef struct {
    lottie *l;
    layer *to;
    group *last_group;
    path *last_path;
    trim *last_trim;
} reader;

static group *group_add(reader *r, group *up)
{
    group *g = (group *)keep_item(r->l, sizeof(group));

    if (g == 0) {
        return 0;
    }
    g->up = up;
    g->tf.still = 1;
    g->tf.m = unmoved;
    g->tf.opacity.fixed = hundreds;
    g->tf.opacity.dims = 1;
    if (r->last_group != 0) {
        r->last_group->next = g;
    } else {
        r->to->groups = g;
    }
    r->last_group = g;
    return g;
}

static path *path_add(reader *r, group *in, int kind, int parts)
{
    path *p = (path *)keep_item(r->l, sizeof(path));
    prop *v = (prop *)keep(r->l, (unsigned long)parts * sizeof(prop));

    if (p == 0 || v == 0) {
        return 0;
    }
    p->in = in;
    p->kind = kind;
    p->v = v;
    if (r->last_path != 0) {
        r->last_path->next = p;
    } else {
        r->to->paths = p;
    }
    r->last_path = p;
    ++r->to->path_count;
    return p;
}

static int path_item(reader *r, js v, group *g, int kind)
{
    js f[11];
    path *p;
    prop *q;

    js_fields(v, "ks p s r d pt or os ir is sy", f, 11);
    p = path_add(r, g, kind, kind == PATH_FREE ? 1 : kind == PATH_STAR ? 7
                                                                     : 3);
    if (p == 0) {
        return 0;
    }
    q = (prop *)p->v;
    if (kind == PATH_FREE) {
        return prop_read(r->l, f[0], q, 0, zeros);
    }
    p->back = js_int(f[4], 1) == 3;
    if (!prop_read(r->l, f[1], &q[0], 2, zeros)) {
        return 0;
    }
    if (kind != PATH_STAR) {
        return prop_read(r->l, f[2], &q[1], 2, zeros) &&
               prop_read(r->l, f[3], &q[2], 1, zeros);
    }
    p->polygon = js_int(f[10], 1) == 2;
    return prop_read(r->l, f[5], &q[1], 1, zeros) &&
           prop_read(r->l, f[3], &q[2], 1, zeros) &&
           prop_read(r->l, f[6], &q[3], 1, zeros) &&
           prop_read(r->l, f[8], &q[4], 1, zeros) &&
           prop_read(r->l, f[7], &q[5], 1, zeros) &&
           prop_read(r->l, f[9], &q[6], 1, zeros);
}

static int trim_item(reader *r, js v, const since *on)
{
    js f[4];
    trim *m = (trim *)keep_item(r->l, sizeof(trim));
    path *p;

    js_fields(v, "s e o m", f, 4);
    if (m == 0 || ++r->l->trims > TRIMS_MAX ||
        !prop_read(r->l, f[0], &m->from, 1, zeros) ||
        !prop_read(r->l, f[1], &m->to, 1, hundreds) ||
        !prop_read(r->l, f[2], &m->offset, 1, zeros)) {
        return 0;
    }
    m->one_long = js_int(f[3], 1) == 2;
    m->on = *on;
    m->on.count = r->to->path_count - on->count;
    p = on->before != 0 ? on->before->next : r->to->paths;
    for (; p != 0; p = p->next) {
        p->cut = 1;
    }
    if (r->last_trim != 0) {
        r->last_trim->next = m;
    } else {
        r->to->trims = m;
    }
    r->last_trim = m;
    return 1;
}

/* How many numbers a value has, at its first key if it has keys. */
static int js_width(js v)
{
    js k;
    js inside;

    js_fields(v, "k", &k, 1);
    inside = k;
    if (js_into(&inside, '[') && js_is(&inside, '{')) {
        js_fields(inside, "s", &k, 1);
    }
    return js_count(k);
}

static const gradient *gradient_read(lottie *l, js v)
{
    js f[7];
    js in[2];
    gradient *g = (gradient *)keep(l, sizeof(gradient));
    const float *usual;
    int count;

    js_fields(v, "t s e h a g", f, 6);
    js_fields(f[5], "p k", in, 2);
    count = js_width(in[1]);
    count = count > STOPS_MAX ? STOPS_MAX : count < 4 ? 4 : count;
    usual = (const float *)keep(l, (unsigned long)count * sizeof(float));
    if (g == 0 || usual == 0 || !prop_read(l, f[1], &g->from, 2, zeros) ||
        !prop_read(l, f[2], &g->to, 2, zeros) ||
        !prop_read(l, f[3], &g->focus, 1, zeros) ||
        !prop_read(l, f[4], &g->angle, 1, zeros) ||
        !prop_read(l, in[1], &g->ramp, count, usual)) {
        return 0;
    }
    g->radial = js_int(f[0], 1) == 2;
    g->stops = js_int(in[0], count / 4);
    if (g->stops < 1 || g->stops > count / 4) {
        g->stops = count / 4;
    }
    return g;
}

/* 0 = no memory. */
static int dashes_read(lottie *l, js v, paint *p)
{
    dashes *d;

    if (!js_into(&v, '[') || !js_is(&v, '{')) {
        return 1;
    }
    d = (dashes *)keep(l, sizeof(dashes));
    if (d == 0) {
        return 0;
    }
    d->offset.fixed = zeros;
    d->offset.dims = 1;
    while (js_more(&v)) {
        js f[2];
        prop *to = &d->offset;

        js_fields(v, "n v", f, 2);
        js_pass(&v);
        if (js_kind(f[0]) != 'o') {
            if (d->count == DASHES_MAX) {
                continue;
            }
            to = &d->length[d->count++];
        }
        if (!prop_read(l, f[1], to, 1, zeros)) {
            return 0;
        }
    }
    p->dash = d->count > 0 ? d : 0;
    return 1;
}

static paint *paint_add(reader *r, group *g, const since *on)
{
    paint *p = (paint *)keep_item(r->l, sizeof(paint));

    if (p == 0) {
        return 0;
    }
    p->in = g;
    p->on = *on;
    p->on.count = r->to->path_count - on->count;
    p->colour.fixed = black;
    p->colour.dims = 3;
    p->opacity.fixed = hundreds;
    p->opacity.dims = 1;
    p->next = r->to->paints; /* the first one told is on top */
    r->to->paints = p;
    for (; g != 0; g = g->up) {
        ++g->paints;
    }
    return p;
}

static int paint_item(reader *r, js v, group *g, const since *on, int stroke,
                      int graded)
{
    js f[8];
    paint *p = paint_add(r, g, on);

    if (p == 0) {
        return 0;
    }
    js_fields(v, "c o w lc lj ml r d", f, 8);
    if (graded) {
        p->grad = gradient_read(r->l, v);
        if (p->grad == 0) {
            return 0;
        }
    } else if (!prop_read(r->l, f[0], &p->colour, 3, black)) {
        return 0;
    }
    if (!prop_read(r->l, f[1], &p->opacity, 1, hundreds)) {
        return 0;
    }
    if (!stroke) {
        p->evenodd = js_int(f[6], 1) == 2;
        return 1;
    }
    p->kind = PAINT_STROKE;
    p->cap = js_int(f[3], 1);
    p->join = js_int(f[4], 1);
    p->miter = js_float(f[5], 4.0f);
    return prop_read(r->l, f[2], &p->width, 1, zeros) &&
           dashes_read(r->l, f[7], p);
}

static int items_read(reader *r, js v, int count, group *g, int deep);

/* The `count` things before it, as many times as it says. */
static int repeater_item(reader *r, js v, js items, int count, group *g,
                         int deep)
{
    js f[4];
    js o[2];
    repeater *p = (repeater *)keep_item(r->l, sizeof(repeater));
    float most;
    int copies;
    int i;

    js_fields(v, "c o tr m", f, 4);
    js_fields(f[2], "so eo", o, 2);
    if (p == 0 || !prop_read(r->l, f[0], &p->copies, 1, zeros) ||
        !prop_read(r->l, f[1], &p->offset, 1, zeros) ||
        !prop_read(r->l, o[0], &p->from, 1, hundreds) ||
        !prop_read(r->l, o[1], &p->to, 1, hundreds) ||
        !transform_read(r->l, f[2], &p->tf)) {
        return 0;
    }
    most = p->copies.count == 0 ? p->copies.fixed[0] : 0.0f;
    for (i = 0; i < p->copies.count; ++i) {
        most = p->copies.keys[i].s[0] > most ? p->copies.keys[i].s[0] : most;
    }
    copies = (int)limited(most + 0.99f, 0.0f, (float)COPIES_MAX);
    for (i = 0; i < copies; ++i) {
        group *copy = group_add(r, g);

        if (copy == 0) {
            return 0;
        }
        copy->repeat = p;
        copy->copy = js_int(f[3], 1) == 1 ? copies - 1 - i : i;
        if (!items_read(r, items, count, copy, deep + 1)) {
            return 0;
        }
    }
    return 1;
}

/* One thing of a group. 0 = no memory, or too much of something. */
static int item_read(reader *r, js v, int kind, group *g, const since *on,
                     int deep)
{
    js it;
    group *in;

    switch (kind) {
    case KIND('g', 'r'):
        js_fields(v, "it", &it, 1);
        in = group_add(r, g);
        return in != 0 && items_read(r, it, js_count(it), in, deep + 1);
    case KIND('t', 'r'):
        return transform_read(r->l, v, &g->tf);
    case KIND('s', 'h'):
        return path_item(r, v, g, PATH_FREE);
    case KIND('e', 'l'):
        return path_item(r, v, g, PATH_ELLIPSE);
    case KIND('r', 'c'):
        return path_item(r, v, g, PATH_RECT);
    case KIND('s', 'r'):
        return path_item(r, v, g, PATH_STAR);
    case KIND('t', 'm'):
        return trim_item(r, v, on);
    case KIND('f', 'l'):
        return paint_item(r, v, g, on, 0, 0);
    case KIND('g', 'f'):
        return paint_item(r, v, g, on, 0, 1);
    case KIND('s', 't'):
        return paint_item(r, v, g, on, 1, 0);
    case KIND('g', 's'):
        return paint_item(r, v, g, on, 1, 1);
    default:
        return 1;
    }
}

/* The first `count` things of the array `v`, into g. */
static int items_read(reader *r, js v, int count, group *g, int deep)
{
    js items = v;
    js after = v;
    since on;
    int repeated = 0; /* so many things were read as a repeater's copies */
    int i;

    if (deep > GROUPS_DEEP || !js_into(&v, '[')) {
        return 1;
    }
    for (i = 0; i < count && js_more(&v); ++i) { /* the last repeater */
        js f[2];

        js_fields(v, "ty hd", f, 2);
        js_pass(&v);
        if (js_kind(f[0]) == KIND('r', 'p') && js_float(f[1], 0.0f) == 0.0f) {
            repeated = i + 1;
        }
    }
    r->l->scanned += (unsigned long)(v.at - items.at);
    if (r->l->scanned > SCANNED_MAX) { /* copies of copies of a lot */
        return 0;
    }
    on.before = r->last_path;
    on.count = r->to->path_count; /* those before, as yet */
    (void)js_into(&after, '[');
    for (i = 0; i < count && js_more(&after); ++i) {
        js at = after;
        js f[2];
        int ok = 1;

        js_pass(&after);
        js_fields(at, "ty hd", f, 2);
        if (i + 1 == repeated) {
            ok = repeater_item(r, at, items, i, g, deep);
        } else if (i >= repeated && js_float(f[1], 0.0f) == 0.0f) {
            ok = item_read(r, at, js_kind(f[0]), g, &on, deep);
        }
        if (!ok) {
            return 0;
        }
    }
    return 1;
}

/* ---- layers, read ---- */

static int masks_read(lottie *l, js v, layer *to)
{
    const mask **last = &to->masks;

    if (!js_into(&v, '[')) {
        return 1;
    }
    while (js_more(&v)) {
        js f[4];
        mask *m;
        int mode;

        js_fields(v, "mode inv pt o", f, 4);
        js_pass(&v);
        mode = js_kind(f[0]);
        if (mode == 'n' || !js_is(&f[2], '{')) {
            continue;
        }
        m = (mask *)keep_item(l, sizeof(mask));
        if (m == 0 || !prop_read(l, f[2], &m->shape, 0, zeros) ||
            !prop_read(l, f[3], &m->opacity, 1, hundreds)) {
            return 0;
        }
        m->mode = mode == 's' || mode == 'i' ? mode : 'a';
        m->inverted = js_float(f[1], 0.0f) != 0.0f;
        *last = m;
        last = (const mask **)&m->next;
    }
    return 1;
}

/* A layer that is one colour all over: "#rrggbb". */
static int solid_read(reader *r, js w, js h, js sc, group *g)
{
    static const since all = {0, 0};
    path *p = path_add(r, g, PATH_RECT, 3);
    paint *q = paint_add(r, g, &all);
    float *v = (float *)keep(r->l, 8UL * sizeof(float));
    prop *to;
    int i;

    if (p == 0 || q == 0 || v == 0) {
        return 0;
    }
    v[0] = js_float(w, 0.0f);
    v[1] = js_float(h, 0.0f);
    v[2] = v[0] * 0.5f;
    v[3] = v[1] * 0.5f;
    if (js_into(&sc, '"') && sc.end - sc.at > 6 && *sc.at == '#') {
        for (i = 0; i < 6; ++i) {
            int c = sc.at[1 + i];

            c = c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0';
            v[4 + i / 2] += (float)(c & 15) * (i % 2 == 0 ? 16.0f : 1.0f) /
                            255.0f;
        }
    }
    to = (prop *)p->v;
    to[0].fixed = v + 2;
    to[0].dims = 2;
    to[1].fixed = v;
    to[1].dims = 2;
    to[2].fixed = zeros;
    to[2].dims = 1;
    q->colour.fixed = v + 4;
    return 1;
}

static struct comp *comp_named(lottie *l, js id)
{
    int i;

    for (i = 0; id.at != 0 && i + 1 < l->comp_count; ++i) {
        if (js_same(l->comps[i].id, id)) {
            return &l->comps[i];
        }
    }
    return 0;
}

static int layer_shapes(lottie *l, layer *y, js shapes, int solid,
                        const js *f)
{
    reader r;
    group *g;

    r.l = l;
    r.to = y;
    r.last_group = 0;
    r.last_path = 0;
    r.last_trim = 0;
    g = group_add(&r, 0);
    if (g == 0) {
        return 0;
    }
    if (solid) {
        return solid_read(&r, f[0], f[1], f[2], g);
    }
    return items_read(&r, shapes, js_count(shapes), g, 0);
}

static int layer_read(lottie *l, js v, layer *y)
{
    js f[20];
    int kind;

    js_fields(v, "sw sh sc ty ks shapes refId ip op st sr ind parent hd w h "
                 "tt td tm masksProperties", f, 20);
    kind = js_int(f[3], -1);
    y->ip = js_float(f[7], 0.0f);
    y->op = js_float(f[8], 1e9f);
    y->st = js_float(f[9], 0.0f);
    y->sr = js_float(f[10], 1.0f);
    y->sr = y->sr > 0.001f ? y->sr : 1.0f;
    y->index = js_int(f[11], -1);
    y->parent_index = f[12].at != 0 ? js_int(f[12], -1) : -1;
    y->hidden = js_float(f[13], 0.0f) != 0.0f;
    y->w = js_float(f[14], 0.0f);
    y->h = js_float(f[15], 0.0f);
    y->matte = js_int(f[16], 0);
    y->matte = y->matte == 1 || y->matte == 2 ? y->matte : 0;
    y->is_matte = js_float(f[17], 0.0f) != 0.0f;
    if (!transform_read(l, f[4], &y->tf) || !masks_read(l, f[19], y)) {
        return 0;
    }
    if (kind == 0) {
        y->ref = comp_named(l, f[6]);
        y->has_remap = js_is(&f[18], '{');
        return prop_read(l, f[18], &y->remap, 1, zeros);
    }
    if (kind == 4 || kind == 1) {
        return layer_shapes(l, y, f[5], kind == 1, f);
    }
    return 1;
}

static void layers_link(comp *c)
{
    int i;
    int k;

    for (i = 0; i < c->count; ++i) {
        layer *y = &c->layers[i];

        for (k = 0; y->parent_index >= 0 && k < c->count; ++k) {
            if (c->layers[k].index == y->parent_index && k != i) {
                y->parent = &c->layers[k];
                break;
            }
        }
        if (y->matte != 0 && i > 0) {
            c->layers[i - 1].is_matte = 1;
        } else {
            y->matte = 0;
        }
    }
}

static int comp_read(lottie *l, js layers, comp *c)
{
    int count = js_count(layers);
    int i;

    l->layers += count;
    if (l->layers > LAYERS_MAX) {
        return 0;
    }
    c->layers = (layer *)keep(l, (unsigned long)count * sizeof(layer));
    if (c->layers == 0) {
        return 0;
    }
    if (js_into(&layers, '[')) {
        for (i = 0; i < count && js_more(&layers); ++i) {
            if (!layer_read(l, layers, &c->layers[i])) {
                return 0;
            }
            js_pass(&layers);
        }
    }
    c->count = count;
    layers_link(c);
    return 1;
}

static int comps_read(lottie *l, js assets, js layers)
{
    int count = js_count(assets);
    js v = assets;
    js f[2];
    int i;

    if (count >= COMPS_MAX) {
        return 0;
    }
    l->comp_count = count + 1;
    l->comps = (comp *)keep(l, (unsigned long)l->comp_count * sizeof(comp));
    if (l->comps == 0) {
        return 0;
    }
    (void)js_into(&v, '['); /* all names first: any may show any other */
    for (i = 0; i < count && js_more(&v); ++i) {
        js_fields(v, "id", &l->comps[i].id, 1);
        js_pass(&v);
    }
    v = assets;
    (void)js_into(&v, '[');
    for (i = 0; i < count && js_more(&v); ++i) {
        js_fields(v, "id layers", f, 2);
        js_pass(&v);
        if (!comp_read(l, f[1], &l->comps[i])) {
            return 0;
        }
    }
    return comp_read(l, layers, &l->comps[count]);
}

static int drawing_read(lottie *l, js v)
{
    js f[7];

    js_fields(v, "w h ip op fr assets layers", f, 7);
    l->w = (int)limited(js_float(f[0], 512.0f), 0.0f, 16384.0f);
    l->h = (int)limited(js_float(f[1], 512.0f), 0.0f, 16384.0f);
    l->ip = js_float(f[2], 0.0f);
    l->op = js_float(f[3], 0.0f);
    l->rate = limited(js_float(f[4], 60.0f), 1.0f, 120.0f);
    if (l->w < 1 || l->h < 1 || !(l->op > l->ip) ||
        l->op - l->ip > 100000.0f || !js_is(&f[6], '[')) {
        return 0;
    }
    return comps_read(l, f[5], f[6]);
}

lottie *lottie_open(const unsigned char *json, unsigned long length)
{
    lottie *l;
    js v;
    stretches known;
    int ok;
    int i;

    if (json == 0 || length == 0UL || length > JSON_MAX) {
        return 0;
    }
    l = (lottie *)calloc(1U, sizeof(lottie));
    if (l == 0) {
        return 0;
    }
    v.at = json;
    v.end = json + length;
    v.known = &known;
    js_stretches(v, &known);
    ok = drawing_read(l, v);
    free(known.list);
    if (!ok) {
        lottie_close(l);
        return 0;
    }
    for (i = 1; i < 256; ++i) {
        l->whole[i] = (unsigned int)((255UL * 65536UL + (unsigned long)i / 2UL)
                                     / (unsigned long)i);
    }
    return l;
}

void lottie_close(lottie *l)
{
    int i;

    if (l == 0) {
        return;
    }
    while (l->blocks != 0) {
        block *b = l->blocks;

        l->blocks = b->next;
        free(b);
    }
    for (i = l->sheet_own ? 0 : 1; i < SHEETS; ++i) {
        free(l->sheets[i].px);
    }
    free(l->cells);
    free(l->marks);
    free(l->spots);
    free(l->runs);
    free(l->legs);
    free(l->shape);
    free(l);
}

void lottie_size(const lottie *l, int *w, int *h)
{
    *w = l->w;
    *h = l->h;
}

unsigned long lottie_frames(const lottie *l)
{
    float count = l->op - l->ip;

    return count < 1.0f ? 1UL : (unsigned long)(count + 0.001f);
}

unsigned long lottie_rate(const lottie *l)
{
    return (unsigned long)(l->rate + 0.5f);
}

/* ---- the grid ---- */

/* A pixel's number in the grid is what its cover differs by from that of the
   pixel before it: a whole one is 256 x 512. The edges of a shape add to it
   on their own, in any order. */

/* An edge in one row, from xa to xb (xa <= xb, 1/256 pixels), `high` tall. */
static void ink_row(int *cells, unsigned int *marks, int xa, int xb, int high,
                    int sign)
{
    int x = xa >> 8;
    int last = xb >> 8;
    int fa = xa & 255;
    int fb = xb & 255;
    int wide;
    int part;
    int rest;
    int each = 0;
    int left = 0;
    int over;
    int area;

    marks[x >> 5] |= 0x80000000U >> (x & 31);
    if (x == last) {
        area = high * (fa + fb) * sign;
        cells[x] = (int)((unsigned int)cells[x] +
                         (unsigned int)(high * 512 * sign - area));
        cells[x + 1] = (int)((unsigned int)cells[x + 1] + (unsigned int)area);
        ++x;
        marks[x >> 5] |= 0x80000000U >> (x & 31);
        return;
    }
    wide = xb - xa;
    part = (256 - fa) * high / wide;
    rest = (256 - fa) * high % wide;
    if (last - x > 1) {
        each = 256 * high / wide;
        left = 256 * high % wide;
    }
    over = 0; /* what the cell before it hands on */
    area = part * (fa + 256);
    for (;;) {
        cells[x] = (int)((unsigned int)cells[x] +
                         (unsigned int)((part * 512 - area + over) * sign));
        over = area;
        high -= part;
        ++x;
        marks[x >> 5] |= 0x80000000U >> (x & 31);
        if (x == last) {
            break;
        }
        part = each;
        rest += left;
        if (rest >= wide) {
            rest -= wide;
            ++part;
        }
        area = part * 256;
    }
    area = high * fb;
    cells[x] = (int)((unsigned int)cells[x] +
                     (unsigned int)((high * 512 - area + over) * sign));
    ++x;
    cells[x] = (int)((unsigned int)cells[x] + (unsigned int)(area * sign));
    marks[x >> 5] |= 0x80000000U >> (x & 31);
}

/* An edge inside the grid, in 1/256 pixels. */
static void ink_line(lottie *l, int x0, int y0, int x1, int y1)
{
    int sign = 1;
    int row;
    int last;
    int high;
    int tall;
    int x;
    int wide;
    int each;
    int left;
    int rest;
    int *cells;
    unsigned int *marks;

    if (y0 == y1) {
        return;
    }
    if (y0 > y1) {
        int swap = y0;

        y0 = y1;
        y1 = swap;
        swap = x0;
        x0 = x1;
        x1 = swap;
        sign = -1;
    }
    row = y0 >> 8;
    last = (y1 - 1) >> 8;
    l->work -= (long)(last - row) + 2L;
    l->ink_top = row < l->ink_top ? row : l->ink_top;
    l->ink_bottom = last >= l->ink_bottom ? last + 1 : l->ink_bottom;
    cells = l->cells + row * l->stride;
    marks = l->marks + row * l->words;
    tall = y1 - y0;
    if (row == last) {
        ink_row(cells, marks, x0 < x1 ? x0 : x1, x0 < x1 ? x1 : x0, tall,
                sign);
        return;
    }
    wide = x1 - x0;
    high = 256 - (y0 & 255);
    x = high * wide / tall;
    rest = high * wide % tall;
    each = 256 * wide / tall;
    left = 256 * wide % tall;
    if (rest < 0) {
        rest += tall;
        --x;
    }
    if (left < 0) {
        left += tall;
        --each;
    }
    x += x0;
    ink_row(cells, marks, x0 < x ? x0 : x, x0 < x ? x : x0, high, sign);
    for (;;) {
        int from = x;

        cells += l->stride;
        marks += l->words;
        if (++row == last) {
            break;
        }
        x += each;
        rest += left;
        if (rest >= tall) {
            rest -= tall;
            ++x;
        }
        ink_row(cells, marks, from < x ? from : x, from < x ? x : from, 256,
                sign);
    }
    high = y1 - (last << 8);
    ink_row(cells, marks, x < x1 ? x : x1, x < x1 ? x1 : x, high, sign);
}

/* An edge whose rows are all in the clip. What is left of it counts as at
   its border, what is right of it does not count. */
static void ink_across(lottie *l, float x0, float y0, float x1, float y1)
{
    float left = (float)l->clip.x0;
    float right = (float)l->clip.x1;
    float y;

    if (x0 >= right && x1 >= right) {
        return;
    }
    if (x0 <= left && x1 <= left) {
        x0 = left;
        x1 = left;
    } else if ((x0 < left) != (x1 < left)) {
        y = y0 + (y1 - y0) * (left - x0) / (x1 - x0);
        if (x0 < left) {
            ink_line(l, l->clip.x0 * 256, (int)(y0 * 256.0f + 0.5f),
                     l->clip.x0 * 256, (int)(y * 256.0f + 0.5f));
            x0 = left;
            y0 = y;
        } else {
            ink_line(l, l->clip.x0 * 256, (int)(y * 256.0f + 0.5f),
                     l->clip.x0 * 256, (int)(y1 * 256.0f + 0.5f));
            x1 = left;
            y1 = y;
        }
    }
    if ((x0 > right) != (x1 > right)) {
        y = y0 + (y1 - y0) * (right - x0) / (x1 - x0);
        if (x0 > right) {
            x0 = right;
            y0 = y;
        } else {
            x1 = right;
            y1 = y;
        }
    }
    ink_line(l, (int)(x0 * 256.0f + 0.5f), (int)(y0 * 256.0f + 0.5f),
             (int)(x1 * 256.0f + 0.5f), (int)(y1 * 256.0f + 0.5f));
}

static void ink_edge(lottie *l, float x0, float y0, float x1, float y1)
{
    float top = (float)l->clip.y0;
    float bottom = (float)l->clip.y1;

    if ((y0 <= top && y1 <= top) || (y0 >= bottom && y1 >= bottom)) {
        return;
    }
    if (y0 < top) {
        x0 += (x1 - x0) * (top - y0) / (y1 - y0);
        y0 = top;
    } else if (y1 < top) {
        x1 = x0 + (x1 - x0) * (top - y0) / (y1 - y0);
        y1 = top;
    }
    if (y0 > bottom) {
        x0 += (x1 - x0) * (bottom - y0) / (y1 - y0);
        y0 = bottom;
    } else if (y1 > bottom) {
        x1 = x0 + (x1 - x0) * (bottom - y0) / (y1 - y0);
        y1 = bottom;
    }
    ink_across(l, x0, y0, x1, y1);
}

static int inside(const rect *r, float x, float y)
{
    return x >= (float)r->x0 && x <= (float)r->x1 && y >= (float)r->y0 &&
           y <= (float)r->y1;
}

/* The outline of a piece of a path, closed in any case. */
static void ink_run(lottie *l, const run *r)
{
    const spot *s = l->spots + r->at;
    const spot *stop = s + r->count;
    const spot *before = stop - 1;
    int in;
    int ix;
    int iy;

    if (r->count < 2) {
        return;
    }
    in = inside(&l->clip, before->x, before->y);
    ix = in ? (int)(before->x * 256.0f + 0.5f) : 0;
    iy = in ? (int)(before->y * 256.0f + 0.5f) : 0;
    for (; s < stop; before = s++) {
        int was = in;
        int x = ix;
        int y = iy;

        in = inside(&l->clip, s->x, s->y);
        if (in) {
            ix = (int)(s->x * 256.0f + 0.5f);
            iy = (int)(s->y * 256.0f + 0.5f);
        }
        if (in && was) {
            ink_line(l, x, y, ix, iy);
        } else {
            ink_edge(l, before->x, before->y, s->x, s->y);
        }
    }
}

/* ---- painting ---- */

#define BRUSH_PLAIN 0
#define BRUSH_LINEAR 1
#define BRUSH_RADIAL 2
#define BRUSH_RUBBER 3 /* takes away what is there */

typedef struct {
    int kind;
    int evenodd;
    int inverted; /* paints all that is not in the shape */
    pixel colour;
    int strength; /* of the rubber, 256 = all */
    const pixel *ramp;
    float dx; /* linear: how far along it is, 0 to 1, at a pixel */
    float dy;
    float d0;
    mat back; /* radial: from a pixel to what follows */
    float fx; /* the focus, seen from the centre */
    float fy;
    float room; /* radius squared less that of the focus */
} brush;

/* `part` of 256. */
static pixel some(pixel p, unsigned int part)
{
    return (((p & 0xff00ffU) * part >> 8) & 0xff00ffU) |
           (((p >> 8) & 0xff00ffU) * part & 0xff00ff00U);
}

/* 256 - alpha never lets a part go above 255. */
static pixel over(pixel top, pixel under)
{
    return top + some(under, 256U - (top >> 24));
}

static void span_plain(pixel *p, int count, pixel colour, unsigned int cover)
{
    pixel rest;

    if (cover < 256U) {
        colour = some(colour, cover);
    }
    if (colour >> 24 == 255U) {
        while (count-- > 0) {
            *p++ = colour;
        }
        return;
    }
    rest = 256U - (colour >> 24);
    for (; count-- > 0; ++p) {
        *p = colour + some(*p, rest);
    }
}

static void span_ramp(pixel *p, pixel colour, unsigned int cover)
{
    if (cover < 256U) {
        colour = some(colour, cover);
    }
    *p = colour >> 24 == 255U ? colour : over(colour, *p);
}

static void span_linear(const brush *b, pixel *p, int x, int y, int count,
                        unsigned int cover)
{
    float at = b->dx * ((float)x + 0.5f) + b->dy * ((float)y + 0.5f) + b->d0;
    float end = at + b->dx * (float)count;
    float low = b->dx < 0.0f ? end : at;
    float high = b->dx < 0.0f ? at : end;
    int v;
    int step;

    if (low >= 1.0f || high <= 0.0f || high - low < 0.002f) { /* one colour */
        int i = (int)(limited(at, 0.0f, 1.0f) * 255.0f + 0.5f);

        span_plain(p, count, b->ramp[i], cover);
        return;
    }
    if (!(high - low <= 100.0f)) { /* too steep for the steps below */
        for (; count-- > 0; at += b->dx) {
            span_ramp(p++, b->ramp[at < 0.5f ? 0 : 255], cover);
        }
        return;
    }
    v = (int)(limited(at, -110.0f, 110.0f) * 255.0f * 65536.0f) + 32768;
    step = (int)(b->dx * 255.0f * 65536.0f);
    for (; count-- > 0; v += step) {
        int i = v < 0 ? 0 : v >> 16;

        span_ramp(p++, b->ramp[i > 255 ? 255 : i], cover);
    }
}

/* Rays go from the focus to the circle: how far along its ray is a pixel. */
static void span_radial(const brush *b, pixel *p, int x, int y, int count,
                        unsigned int cover)
{
    float px = (float)x + 0.5f;
    float py = (float)y + 0.5f;
    float dx = b->back.a * px + b->back.c * py + b->back.e;
    float dy = b->back.b * px + b->back.d * py + b->back.f;
    float scale = 255.0f / b->room;

    for (; count-- > 0; dx += b->back.a, dy += b->back.b) {
        float along = b->fx * dx + b->fy * dy;
        float at = (along + root(along * along +
                                 b->room * (dx * dx + dy * dy))) * scale;

        at = limited(at, 0.0f, 255.0f);
        span_ramp(p++, b->ramp[(int)(at + 0.5f)], cover);
    }
}

static void span(const brush *b, pixel *row, int x0, int x1, int y,
                 unsigned int cover)
{
    pixel *p = row + x0;
    int count = x1 - x0;

    switch (b->kind) {
    case BRUSH_PLAIN:
        span_plain(p, count, b->colour, cover);
        break;
    case BRUSH_LINEAR:
        span_linear(b, p, x0, y, count, cover);
        break;
    case BRUSH_RADIAL:
        span_radial(b, p, x0, y, count, cover);
        break;
    default:
        cover = 256U - (cover * (unsigned int)b->strength >> 8);
        for (; count-- > 0; ++p) {
            *p = some(*p, cover);
        }
    }
}

/* 0 to 256. */
static unsigned int cover_of(const brush *b, int sum)
{
    unsigned int c = (unsigned int)(sum < 0 ? -(sum + 1) + 1 : sum) >> 9;

    if (b->evenodd) {
        c &= 511U;
        c = c > 256U ? 512U - c : c;
    } else if (c > 256U) {
        c = 256U;
    }
    return b->inverted ? 256U - c : c;
}

static int first_bit(unsigned int bits)
{
#if defined(__GNUC__)
    return __builtin_clz(bits);
#else
    int i = 0;

    while ((bits & 0x80000000U) == 0U) {
        bits <<= 1;
        ++i;
    }
    return i;
#endif
}

/* One row of the grid, which is empty again after it. */
static void sweep_row(lottie *l, sheet *to, const brush *b, int y)
{
    int *cells = l->cells + y * l->stride;
    unsigned int *marks = l->marks + y * l->words;
    pixel *row = to->px + y * l->width;
    unsigned int sum = 0U;
    unsigned int cover = b->inverted ? 256U : 0U;
    int from = l->clip.x0;
    int stop = l->clip.x1;
    int least = stop;
    int most = from;
    int i;

    for (i = from >> 5; i < l->words; ++i) {
        unsigned int bits = marks[i];

        if (bits == 0U) {
            continue;
        }
        marks[i] = 0U;
        do {
            int bit = first_bit(bits);
            int x = i * 32 + bit;

            bits &= ~(0x80000000U >> bit);
            if (cells[x] == 0) {
                continue;
            }
            if (cover != 0U && x > from) {
                int end = x < stop ? x : stop;

                if (end > from) {
                    span(b, row, from, end, y, cover);
                    least = from < least ? from : least;
                    most = end;
                }
            }
            sum += (unsigned int)cells[x];
            cells[x] = 0;
            cover = cover_of(b, (int)sum);
            from = x > from ? x : from;
        } while (bits != 0U);
    }
    if (cover != 0U && from < stop) {
        span(b, row, from, stop, y, cover);
        least = from < least ? from : least;
        most = stop;
    }
    if (b->kind != BRUSH_RUBBER && least < most) {
        to->used.x0 = least < to->used.x0 ? least : to->used.x0;
        to->used.x1 = most > to->used.x1 ? most : to->used.x1;
        to->used.y0 = y < to->used.y0 ? y : to->used.y0;
        to->used.y1 = y >= to->used.y1 ? y + 1 : to->used.y1;
    }
}

/* Paints what the edges in the grid enclose. */
static void sweep(lottie *l, sheet *to, const brush *b)
{
    int y = b->inverted ? l->clip.y0 : l->ink_top;
    int stop = b->inverted ? l->clip.y1 : l->ink_bottom;

    if (stop > y) {
        l->work -= (long)(stop - y) * (l->clip.x1 - l->clip.x0) / 2L;
    }
    for (; y < stop; ++y) {
        sweep_row(l, to, b, y);
    }
    l->ink_top = l->height;
    l->ink_bottom = 0;
}

/* ---- sheets ---- */

static void sheet_empty(lottie *l, sheet *s)
{
    s->used.x0 = l->width;
    s->used.y0 = l->height;
    s->used.x1 = 0;
    s->used.y1 = 0;
}

/* The empty sheet number i, 0 = no memory. */
static sheet *sheet_ready(lottie *l, int i)
{
    unsigned long want = (unsigned long)l->width * (unsigned long)l->height;
    sheet *s = &l->sheets[i];

    if (s->have < want) {
        free(s->px);
        s->have = 0UL;
        s->px = (pixel *)calloc((size_t)want, sizeof(pixel));
        if (s->px == 0) {
            l->no_memory = 1;
            return 0;
        }
        s->have = want;
    }
    sheet_empty(l, s);
    return s;
}

/* Puts `top` down on `to` and empties it. */
static void sheet_down(lottie *l, sheet *top, sheet *to, float opacity)
{
    unsigned int part = (unsigned int)(opacity * 256.0f + 0.5f);
    const rect *u = &top->used;
    int x;
    int y;

    if (u->x0 < u->x1) {
        to->used.x0 = u->x0 < to->used.x0 ? u->x0 : to->used.x0;
        to->used.y0 = u->y0 < to->used.y0 ? u->y0 : to->used.y0;
        to->used.x1 = u->x1 > to->used.x1 ? u->x1 : to->used.x1;
        to->used.y1 = u->y1 > to->used.y1 ? u->y1 : to->used.y1;
        l->work -= (long)(u->y1 - u->y0) * (u->x1 - u->x0);
    }
    for (y = u->y0; y < u->y1; ++y) {
        pixel *from = top->px + y * l->width;
        pixel *p = to->px + y * l->width;

        for (x = u->x0; x < u->x1; ++x) {
            if (from[x] != 0U) {
                p[x] = over(some(from[x], part), p[x]);
                from[x] = 0U;
            }
        }
    }
    sheet_empty(l, top);
}

/* Leaves of `s` as much as `by` has there, or the rest; empties `by`. */
static void sheet_through(lottie *l, sheet *s, sheet *by, int inverted)
{
    int x;
    int y;

    for (y = s->used.y0; y < s->used.y1; ++y) {
        pixel *p = s->px + y * l->width;
        const pixel *q = by->px + y * l->width;

        for (x = s->used.x0; x < s->used.x1; ++x) {
            unsigned int a = q[x] >> 24;

            a = inverted ? 255U - a : a;
            p[x] = some(p[x], a + (a >> 7));
        }
    }
    for (y = by->used.y0; y < by->used.y1; ++y) {
        memset(by->px + y * l->width + by->used.x0, 0,
               (size_t)(by->used.x1 - by->used.x0) * sizeof(pixel));
    }
    sheet_empty(l, by);
}

/* ---- paths ---- */

/* 1 = the line p0 to p3 will do. */
static int straight(const float *p)
{
    float ax = p[2] - p[0];
    float ay = p[3] - p[1];
    float bx = p[4] - p[6];
    float by = p[5] - p[7];

    return ax < 0.02f && ax > -0.02f && ay < 0.02f && ay > -0.02f &&
           bx < 0.02f && bx > -0.02f && by < 0.02f && by > -0.02f;
}

/* The points after the first one of a curve: p has its four points. `zoom`
   is how large a unit is in pixels. */
static void curve_add(lottie *l, const float *p, float zoom)
{
    spot *s = l->spots + l->spot_count;
    float ax = p[0] - 2.0f * p[2] + p[4];
    float ay = p[1] - 2.0f * p[3] + p[5];
    float bx = p[2] - 2.0f * p[4] + p[6];
    float by = p[3] - 2.0f * p[5] + p[7];
    float a = ax * ax + ay * ay;
    float b = bx * bx + by * by;
    float n = 1.0f;
    float h;
    float x = p[0];
    float y = p[1];
    float d[6];
    int i;
    int steps = 1;

    /* a line of a curve cut in n is off by 6 a / 8 n^2 at most */
    a = (a > b ? a : b) * zoom * zoom * (0.5625f / (TOLERANCE * TOLERANCE));
    if (!straight(p)) {
        while (steps < CURVE_STEPS && n * n * n * n < a) {
            n += 1.0f;
            ++steps;
        }
    }
    if (steps > 1) { /* each point from the one before, by additions */
        h = 1.0f / n;
        ax *= 3.0f;
        ay *= 3.0f;
        bx = p[6] - p[0] - 3.0f * (p[4] - p[2]);
        by = p[7] - p[1] - 3.0f * (p[5] - p[3]);
        d[0] = ((bx * h + ax) * h + 3.0f * (p[2] - p[0])) * h;
        d[1] = ((by * h + ay) * h + 3.0f * (p[3] - p[1])) * h;
        d[4] = 6.0f * bx * h * h * h;
        d[5] = 6.0f * by * h * h * h;
        d[2] = d[4] + 2.0f * ax * h * h;
        d[3] = d[5] + 2.0f * ay * h * h;
        for (i = 1; i < steps; ++i, ++s) {
            x += d[0];
            y += d[1];
            d[0] += d[2];
            d[1] += d[3];
            d[2] += d[4];
            d[3] += d[5];
            s->x = x;
            s->y = y;
            s->soft = 1;
        }
    }
    s->x = p[6];
    s->y = p[7];
    s->soft = 0;
    l->spot_count += steps;
}

static void put(const mat *m, float x, float y, float *out)
{
    out[0] = limited(m->a * x + m->c * y + m->e, -FAR, FAR);
    out[1] = limited(m->b * x + m->d * y + m->f, -FAR, FAR);
}

static int run_add(lottie *l, int at, int count, int closed)
{
    run *r;

    if (!grow(l, (void **)&l->runs, &l->runs_have,
              (unsigned long)l->run_count + 1UL, sizeof(run))) {
        return 0;
    }
    r = &l->runs[l->run_count++];
    r->at = at;
    r->count = count;
    r->closed = closed;
    return 1;
}

/* A path (see `key`) as lines, moved by m. */
static void path_lines(lottie *l, const float *v, const mat *m, float zoom)
{
    int count = (int)v[0];
    int closed = v[1] != 0.0f;
    int at = l->spot_count;
    int i;
    float p[8];
    float first[4]; /* the first point, and the handle before it */

    if (count < 1 || l->work < 0L || at > SPOTS_MAX) {
        return;
    }
    put(m, v[2], v[3], p);
    put(m, v[4], v[5], p + 2);
    put(m, v[6], v[7], first + 2);
    first[0] = p[0];
    first[1] = p[1];
    if (!grow(l, (void **)&l->spots, &l->spots_have,
              (unsigned long)l->spot_count + 1UL, sizeof(spot))) {
        return;
    }
    l->spots[at].x = p[0];
    l->spots[at].y = p[1];
    l->spots[at].soft = 0;
    ++l->spot_count;
    for (i = 1; i < count + closed; ++i) {
        const float *q = v + 2 + 6 * i;

        if (!grow(l, (void **)&l->spots, &l->spots_have,
                  (unsigned long)l->spot_count + CURVE_STEPS, sizeof(spot))) {
            return;
        }
        if (i < count) {
            put(m, q[4], q[5], p + 4);
            put(m, q[0], q[1], p + 6);
        } else {
            p[4] = first[2];
            p[5] = first[3];
            p[6] = first[0];
            p[7] = first[1];
        }
        curve_add(l, p, zoom);
        p[0] = p[6];
        p[1] = p[7];
        if (i < count) {
            put(m, q[2], q[3], p + 2);
        }
        if (l->spot_count > SPOTS_MAX) {
            break;
        }
    }
    l->work -= l->spot_count - at;
    (void)run_add(l, at, l->spot_count - at, closed);
}

/* Room for the values of a path of `count` points; 0 = no memory. */
static float *shape_room(lottie *l, int count)
{
    if (!grow(l, (void **)&l->shape, &l->shape_have,
              2UL + 6UL * (unsigned long)count, sizeof(float))) {
        return 0;
    }
    l->shape[0] = (float)count;
    l->shape[1] = 1.0f;
    return l->shape + 2;
}

static float *point_set(float *q, float x, float y, float ox, float oy,
                        float ix, float iy)
{
    q[0] = x;
    q[1] = y;
    q[2] = x + ox;
    q[3] = y + oy;
    q[4] = x + ix;
    q[5] = y + iy;
    return q + 6;
}

/* How far a handle is for a quarter of a circle of radius 1. */
#define QUARTER 0.5523f

static const float *ellipse_at(lottie *l, const path *p, float t)
{
    float c[2];
    float s[2];
    float *q = shape_room(l, 4);
    float hx;
    float hy;

    if (q == 0) {
        return 0;
    }
    prop_at(&p->v[0], t, c);
    prop_at(&p->v[1], t, s);
    s[0] *= 0.5f;
    s[1] *= 0.5f;
    hx = s[0] * QUARTER;
    hy = s[1] * QUARTER;
    q = point_set(q, c[0], c[1] - s[1], hx, 0.0f, -hx, 0.0f);
    q = point_set(q, c[0] + s[0], c[1], 0.0f, hy, 0.0f, -hy);
    q = point_set(q, c[0], c[1] + s[1], -hx, 0.0f, hx, 0.0f);
    (void)point_set(q, c[0] - s[0], c[1], 0.0f, -hy, 0.0f, hy);
    return l->shape;
}

static const float *rect_at(lottie *l, const path *p, float t)
{
    float c[2];
    float s[2];
    float r = prop_one(&p->v[2], t);
    float *q;
    float h;
    float x0;
    float y0;
    float x1;
    float y1;

    prop_at(&p->v[0], t, c);
    prop_at(&p->v[1], t, s);
    s[0] = (float)fabs((double)s[0]) * 0.5f;
    s[1] = (float)fabs((double)s[1]) * 0.5f;
    r = limited(r, 0.0f, s[0] < s[1] ? s[0] : s[1]);
    q = shape_room(l, r > 0.0f ? 8 : 4);
    if (q == 0) {
        return 0;
    }
    x0 = c[0] - s[0];
    y0 = c[1] - s[1];
    x1 = c[0] + s[0];
    y1 = c[1] + s[1];
    if (r <= 0.0f) {
        q = point_set(q, x1, y0, 0.0f, 0.0f, 0.0f, 0.0f);
        q = point_set(q, x1, y1, 0.0f, 0.0f, 0.0f, 0.0f);
        q = point_set(q, x0, y1, 0.0f, 0.0f, 0.0f, 0.0f);
        (void)point_set(q, x0, y0, 0.0f, 0.0f, 0.0f, 0.0f);
        return l->shape;
    }
    h = r * QUARTER;
    q = point_set(q, x1, y0 + r, 0.0f, 0.0f, 0.0f, -h);
    q = point_set(q, x1, y1 - r, 0.0f, h, 0.0f, 0.0f);
    q = point_set(q, x1 - r, y1, 0.0f, 0.0f, h, 0.0f);
    q = point_set(q, x0 + r, y1, -h, 0.0f, 0.0f, 0.0f);
    q = point_set(q, x0, y1 - r, 0.0f, 0.0f, 0.0f, h);
    q = point_set(q, x0, y0 + r, 0.0f, -h, 0.0f, 0.0f);
    q = point_set(q, x0 + r, y0, 0.0f, 0.0f, -h, 0.0f);
    (void)point_set(q, x1 - r, y0, h, 0.0f, 0.0f, 0.0f);
    return l->shape;
}

#define STAR_POINTS 200

static const float *star_at(lottie *l, const path *p, float t)
{
    float c[2];
    float v[7];
    float *q;
    int count;
    int i;

    prop_at(&p->v[0], t, c);
    for (i = 1; i < 7; ++i) {
        v[i] = prop_one(&p->v[i], t); /* points turn or ir os is */
    }
    count = (int)limited(v[1], 0.0f, (float)STAR_POINTS);
    count = p->polygon ? count : 2 * count;
    q = shape_room(l, count);
    if (q == 0) {
        return 0;
    }
    for (i = 0; i < count; ++i) {
        int in = !p->polygon && (i & 1) != 0;
        float r = in ? v[4] : v[3];
        float way = v[2] * (PI / 180.0f) +
                    2.0f * PI * (float)i / (float)count;
        float x = (float)sin((double)way); /* the first one is at the top */
        float y = -(float)cos((double)way);
        float h = (in ? v[6] : v[5]) * 0.01f * r * PI * 0.5f / (float)count;

        h = p->polygon ? h : 2.0f * h;
        q = point_set(q, c[0] + r * x, c[1] + r * y, -y * h, x * h, y * h,
                      -x * h);
    }
    return l->shape;
}

/* The other way round, from the same point. */
static void shape_back(float *v)
{
    int count = (int)v[0];
    int i;
    int k;

    for (i = 1; i < count - i; ++i) {
        float *p = v + 2 + 6 * i;
        float *q = v + 2 + 6 * (count - i);

        for (k = 0; k < 6; ++k) {
            float swap = p[k];

            p[k] = q[k];
            q[k] = swap;
        }
    }
    for (i = 0; i < count; ++i) {
        float *p = v + 2 + 6 * i;

        for (k = 2; k < 4; ++k) {
            float swap = p[k];

            p[k] = p[k + 2];
            p[k + 2] = swap;
        }
    }
}

static const float *outline_at(lottie *l, const path *p, float t)
{
    const float *v;

    if (p->kind == PATH_FREE) {
        return path_at(l, &p->v[0], t);
    }
    v = p->kind == PATH_ELLIPSE ? ellipse_at(l, p, t)
        : p->kind == PATH_RECT  ? rect_at(l, p, t)
                                : star_at(l, p, t);
    if (v != 0 && p->back) {
        shape_back(l->shape);
    }
    return v;
}

/* How large a unit is, in pixels. */
static float zoom_of(const mat *m)
{
    float x = m->a * m->a + m->b * m->b;
    float y = m->c * m->c + m->d * m->d;

    return limited(root(x > y ? x : y), 0.0f, FAR);
}

/* ---- trims ---- */

static float run_length(const lottie *l, const run *r)
{
    const spot *s = l->spots + r->at;
    float length = 0.0f;
    int i;

    for (i = 1; i < r->count; ++i) {
        float dx = s[i].x - s[i - 1].x;
        float dy = s[i].y - s[i - 1].y;

        length += root(dx * dx + dy * dy);
    }
    return length;
}

static int spot_add(lottie *l, float x, float y, int soft)
{
    spot *s;

    if (l->spot_count > SPOTS_MAX ||
        !grow(l, (void **)&l->spots, &l->spots_have,
              (unsigned long)l->spot_count + 1UL, sizeof(spot))) {
        return 0;
    }
    s = &l->spots[l->spot_count++];
    s->x = x;
    s->y = y;
    s->soft = soft;
    return 1;
}

/* The points of r from one length to another, at the end of the spots. */
static void piece_add(lottie *l, const run *r, float from, float to)
{
    float at = 0.0f;
    int began = 0;
    int i;

    for (i = 1; i < r->count; ++i) {
        spot a = l->spots[r->at + i - 1];
        spot b = l->spots[r->at + i];
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float len = root(dx * dx + dy * dy);
        float end = at + len;

        if (end < from || len <= 0.0f) {
            at = end;
            continue;
        }
        if (!began) {
            float part = limited((from - at) / len, 0.0f, 1.0f);

            began = 1;
            if (!spot_add(l, a.x + dx * part, a.y + dy * part, 0)) {
                return;
            }
        }
        if (end >= to) {
            float part = limited((to - at) / len, 0.0f, 1.0f);

            (void)spot_add(l, a.x + dx * part, a.y + dy * part, 0);
            return;
        }
        if (!spot_add(l, b.x, b.y, b.soft)) {
            return;
        }
        at = end;
    }
}

/* What stays of the paths' pieces, one after the other from `at` on: from
   `from` to `to`, and what of that is past `total` at the beginning. */
static void path_cut(lottie *l, path *p, float at, float from, float to,
                     float total)
{
    int old = p->run;
    int stop = p->run + p->runs;

    p->run = l->run_count;
    for (; old < stop; ++old) {
        run r = l->runs[old];
        float len = run_length(l, &r);
        float a = from - at;
        float b = to - at;
        int begin = l->spot_count;
        int first = a < len && b > 0.0f;

        if (first) {
            if (a <= 0.0f && b >= len) { /* all of it */
                (void)run_add(l, r.at, r.count, r.closed);
                at += len;
                continue;
            }
            piece_add(l, &r, a, b);
        }
        a -= total;
        b -= total;
        if (a < len && b > 0.0f) {
            if (first && !(r.closed && b + total >= len)) {
                (void)run_add(l, begin, l->spot_count - begin, 0);
                begin = l->spot_count;
            } /* else a closed one goes on where it began */
            piece_add(l, &r, a, b);
        }
        if (l->spot_count > begin) {
            (void)run_add(l, begin, l->spot_count - begin, 0);
        }
        at += len;
    }
    p->runs = l->run_count - p->run;
}

static float path_length(const lottie *l, const path *p)
{
    float length = 0.0f;
    int i;

    for (i = 0; i < p->runs; ++i) {
        length += run_length(l, &l->runs[p->run + i]);
    }
    return length;
}

static path *first_of(const layer *y, const since *on)
{
    return on->before != 0 ? on->before->next : y->paths;
}

static void trim_apply(lottie *l, const layer *y, const trim *m, float t)
{
    float from = opacity_at(&m->from, t);
    float to = opacity_at(&m->to, t);
    float offset = prop_one(&m->offset, t) / 360.0f;
    path *p = first_of(y, &m->on);
    float total = 0.0f;
    float at = 0.0f;
    int i;

    if (from > to) {
        float swap = from;

        from = to;
        to = swap;
    }
    if (to - from > 0.9999f) {
        return;
    }
    offset -= (float)floor((double)offset);
    from += offset;
    to += offset;
    if (from >= 1.0f) {
        from -= 1.0f;
        to -= 1.0f;
    }
    if (m->one_long) {
        path *q = p;

        for (i = 0; i < m->on.count; ++i, q = q->next) {
            total += path_length(l, q);
        }
    }
    for (i = 0; i < m->on.count; ++i, p = p->next) {
        float len = path_length(l, p);

        if (to <= from) {
            p->runs = 0;
        } else if (m->one_long) {
            path_cut(l, p, at, from * total, to * total, total);
            at += len;
        } else {
            path_cut(l, p, 0.0f, from * len, to * len, len);
        }
    }
    l->work -= m->on.count;
}

/* ---- strokes ---- */

/* Both sides of a line under way. Side A is on the left and is followed,
   side B on the right and is followed back: together an outline. */
typedef struct {
    lottie *l;
    const mat *m; /* from its own units to pixels, 0 = they are */
    float half;   /* half as wide as it is */
    float fine;   /* TOLERANCE in its units */
    float flat;   /* two sides whose sum is this long need no arc */
    float tiny;   /* points as near as this, squared, are one */
    int cap;
    int join;
    float miter;
    float x[2]; /* where the sides are */
    float y[2];
} pen;

static void pen_edge(const pen *p, float x0, float y0, float x1, float y1)
{
    if (p->m != 0) {
        float a[2];
        float b[2];

        put(p->m, x0, y0, a);
        put(p->m, x1, y1, b);
        ink_edge(p->l, a[0], a[1], b[0], b[1]);
    } else {
        ink_edge(p->l, x0, y0, x1, y1);
    }
}

static void side_to(pen *p, int side, float x, float y)
{
    if (side == 0) {
        pen_edge(p, p->x[0], p->y[0], x, y);
    } else {
        pen_edge(p, x, y, p->x[1], p->y[1]);
    }
    p->x[side] = x;
    p->y[side] = y;
}

/* Round (x, y), from the direction u, where the side is, to v. */
static void side_round(pen *p, int side, float x, float y, float ux, float uy,
                       float vx, float vy, int deep)
{
    float mx = ux + vx;
    float my = uy + vy;
    float len = mx * mx + my * my;

    if (deep < 6 && len < p->flat && len > 0.0001f) {
        len = unroot(len);
        mx *= len;
        my *= len;
        side_round(p, side, x, y, ux, uy, mx, my, deep + 1);
        side_round(p, side, x, y, mx, my, vx, vy, deep + 1);
        return;
    }
    side_to(p, side, x + vx * p->half, y + vy * p->half);
}

/* Side A round the end (x, y) from u to the other side; d is ahead. */
static void pen_cap(pen *p, float x, float y, float ux, float uy, float dx,
                    float dy)
{
    float h = p->half;

    if (p->cap == 2) {
        side_round(p, 0, x, y, ux, uy, dx, dy, 0);
        side_round(p, 0, x, y, dx, dy, -ux, -uy, 0);
        return;
    }
    if (p->cap == 3) {
        side_to(p, 0, x + (ux + dx) * h, y + (uy + dy) * h);
        side_to(p, 0, x + (dx - ux) * h, y + (dy - uy) * h);
    }
    side_to(p, 0, x - ux * h, y - uy * h);
}

/* The corner where a ends and b begins. */
static void pen_join(pen *p, const leg *a, const leg *b)
{
    float cross = a->dx * b->dy - a->dy * b->dx;
    float k = 1.0f + a->dx * b->dx + a->dy * b->dy;
    float h = p->half;
    int out = cross > 0.0f ? 0 : 1; /* the side that is outside */
    float s = out == 0 ? 1.0f : -1.0f;
    float ux = a->dy * s; /* to it, before and after the corner */
    float uy = -a->dx * s;
    float vx = b->dy * s;
    float vy = -b->dx * s;
    float mx = 0.0f; /* to where the lines beside meet */
    float my = 0.0f;
    float bent = 0.0f;
    int fits = 0;

    if (k > 0.01f) {
        bent = (cross < 0.0f ? -cross : cross) / k;
        fits = bent * h <= a->len && bent * h <= b->len;
        mx = (ux + vx) * h / k;
        my = (uy + vy) * h / k;
    }
    if (fits) {
        side_to(p, 1 - out, b->x - mx, b->y - my);
    } else { /* by the corner itself: never the other way round it */
        side_to(p, 1 - out, b->x - ux * h, b->y - uy * h);
        side_to(p, 1 - out, b->x, b->y);
        side_to(p, 1 - out, b->x - vx * h, b->y - vy * h);
    }
    if (k > 0.01f &&
        (bent * bent * h * 0.5f < p->fine ||
         (p->join == 1 && !b->soft && 2.0f <= p->miter * p->miter * k))) {
        side_to(p, out, b->x + mx, b->y + my);
        return;
    }
    side_to(p, out, b->x + ux * h, b->y + uy * h);
    if (p->join != 2 && !b->soft) {
        side_to(p, out, b->x + vx * h, b->y + vy * h);
    } else if (k > 0.01f) {
        side_round(p, out, b->x, b->y, ux, uy, vx, vy, 0);
    } else {
        side_round(p, out, b->x, b->y, ux, uy, a->dx, a->dy, 0);
        side_round(p, out, b->x, b->y, a->dx, a->dy, vx, vy, 0);
    }
}

/* What a line without length leaves. */
static void pen_dot(pen *p, float x, float y)
{
    if (p->cap == 2 || p->cap == 3) {
        p->x[0] = x;
        p->y[0] = y - p->half;
        pen_cap(p, x, y, 0.0f, -1.0f, 1.0f, 0.0f);
        pen_cap(p, x, y, 0.0f, 1.0f, -1.0f, 0.0f);
    }
}

/* The points of a run that are apart, and the ways between them, in legs[];
   returns how many points. */
static int legs_make(lottie *l, const run *r, float tiny)
{
    const spot *s = l->spots + r->at;
    leg *q;
    int n = 0;
    int i;

    if (!grow(l, (void **)&l->legs, &l->legs_have, (unsigned long)r->count,
              sizeof(leg)) ||
        r->count < 1) {
        return 0;
    }
    q = l->legs;
    q[0].x = s[0].x;
    q[0].y = s[0].y;
    q[0].soft = 0;
    for (i = 1; i <= r->count; ++i) {
        float dx;
        float dy;
        float len;
        float one;

        if (i == r->count && !r->closed) {
            break;
        } /* a closed one also goes back to its first point */
        dx = (i < r->count ? s[i].x : q[0].x) - q[n].x;
        dy = (i < r->count ? s[i].y : q[0].y) - q[n].y;
        len = dx * dx + dy * dy;
        if (!(len > tiny)) {
            if (i < r->count) {
                q[n].soft &= s[i].soft;
            }
            continue;
        }
        one = unroot(len);
        q[n].dx = dx * one;
        q[n].dy = dy * one;
        q[n].len = len * one;
        ++n;
        if (i < r->count) {
            q[n].x = s[i].x;
            q[n].y = s[i].y;
            q[n].soft = s[i].soft;
        }
    }
    if (!r->closed) {
        return n + 1;
    }
    return n > 0 ? n : 1;
}

static void stroke_run(pen *p, const run *r)
{
    int count = legs_make(p->l, r, p->tiny);
    int ways = r->closed ? count : count - 1;
    const leg *q = p->l->legs;
    float h = p->half;
    int i;

    if (count < 1) {
        return;
    }
    if (count == 1 || ways < 1) {
        pen_dot(p, q[0].x, q[0].y);
        return;
    }
    p->x[0] = p->x[1] = q[0].x - q[0].dy * h;
    p->y[0] = p->y[1] = q[0].y + q[0].dx * h;
    if (r->closed) {
        p->x[0] = q[0].x + q[0].dy * h;
        p->y[0] = q[0].y - q[0].dx * h;
    } else {
        pen_cap(p, q[0].x, q[0].y, -q[0].dy, q[0].dx, -q[0].dx, -q[0].dy);
    }
    for (i = 1; i < ways; ++i) {
        pen_join(p, &q[i - 1], &q[i]);
    }
    if (r->closed) {
        pen_join(p, &q[ways - 1], &q[0]);
        side_to(p, 0, q[0].x + q[0].dy * h, q[0].y - q[0].dx * h);
        side_to(p, 1, q[0].x - q[0].dy * h, q[0].y + q[0].dx * h);
    } else {
        const leg *e = &q[ways - 1];
        float x = q[ways].x;
        float y = q[ways].y;

        side_to(p, 0, x + e->dy * h, y - e->dx * h);
        side_to(p, 1, x - e->dy * h, y + e->dx * h);
        pen_cap(p, x, y, e->dy, -e->dx, e->dx, e->dy);
    }
}

#define DASHES_RUN 2000 /* on one piece of a path; more look like a line */

static void stroke_dashed(pen *p, const run *r, const float *length, int count,
                          float phase)
{
    lottie *l = p->l;
    int keep_spots = l->spot_count;
    float all = 0.0f;
    float left;
    int which = 0;
    int i;
    run piece;

    for (i = 0; i < count; ++i) {
        all += length[i];
    }
    if (!(all > 0.0f) ||
        run_length(l, r) / all * (float)count > (float)DASHES_RUN) {
        stroke_run(p, r);
        return;
    }
    all *= (count & 1) != 0 ? 2.0f : 1.0f; /* until it is the same again */
    phase -= all * (float)floor((double)(phase / all));
    while (phase >= length[which % count] && which < 2 * count) {
        phase -= length[which++ % count];
    }
    left = length[which % count] - phase;
    piece.at = keep_spots;
    piece.closed = 0;
    if (!spot_add(l, l->spots[r->at].x, l->spots[r->at].y, 0)) {
        return;
    }
    for (i = 1; i < r->count; ++i) {
        spot a = l->spots[r->at + i - 1];
        spot b = l->spots[r->at + i];
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float len = root(dx * dx + dy * dy);
        float at = 0.0f;

        while (len - at > left) {
            at += left;
            a.x = b.x - dx * (1.0f - at / len);
            a.y = b.y - dy * (1.0f - at / len);
            if ((which & 1) == 0 && spot_add(l, a.x, a.y, 0)) {
                piece.count = l->spot_count - keep_spots;
                stroke_run(p, &piece);
            }
            l->spot_count = keep_spots;
            if (!spot_add(l, a.x, a.y, 0)) {
                return;
            }
            ++which;
            left = length[which % count];
            if (--l->work < 0L) {
                return;
            }
        }
        left -= len - at;
        if ((which & 1) == 0 && !spot_add(l, b.x, b.y, b.soft)) {
            break;
        }
    }
    piece.count = l->spot_count - keep_spots;
    if ((which & 1) == 0 && piece.count > 1) {
        stroke_run(p, &piece);
    }
    l->spot_count = keep_spots;
}

/* The same points, moved by m, at the end of the spots. */
static int run_moved(lottie *l, run *r, const mat *m)
{
    int at = l->spot_count;
    int i;

    for (i = 0; i < r->count; ++i) {
        spot s = l->spots[r->at + i];

        if (!spot_add(l, m->a * s.x + m->c * s.y + m->e,
                      m->b * s.x + m->d * s.y + m->f, s.soft)) {
            return 0;
        }
    }
    r->at = at;
    return 1;
}

/* A pen for strokes in the units of m; 0 = nothing would be seen. When they
   are as wide as high the points can stay as they are, in pixels. */
static int pen_ready(lottie *l, pen *p, const paint *k, const mat *m,
                     mat *back, float width)
{
    float x = m->a * m->a + m->b * m->b;
    float y = m->c * m->c + m->d * m->d;
    float across = m->a * m->c + m->b * m->d;
    float most = x > y ? x : y;
    float zoom = zoom_of(m);
    float f;

    if (!(width > 0.0f) || !(zoom > 0.0001f)) {
        return 0;
    }
    p->l = l;
    p->m = 0;
    if (x - y > most * 0.02f || y - x > most * 0.02f ||
        across > most * 0.02f || across < most * -0.02f) {
        if (!mat_undo(m, back)) {
            return 0;
        }
        p->m = m;
        p->half = width * 0.5f;
        p->fine = TOLERANCE / zoom;
        p->tiny = 0.0001f / (zoom * zoom);
    } else {
        p->half = width * 0.5f * zoom;
        p->fine = TOLERANCE;
        p->tiny = 0.0001f;
    }
    p->half = limited(p->half, 0.0f, FAR);
    f = p->fine < p->half * 0.3f ? p->fine / p->half : 0.3f;
    p->flat = 4.0f * (1.0f - f) * (1.0f - f);
    p->cap = k->cap;
    p->join = k->join;
    p->miter = limited(k->miter, 1.0f, 1000.0f);
    return 1;
}

static void ink_stroke(lottie *l, const layer *y, const paint *k, float t)
{
    pen p;
    mat back;
    const mat *m = &k->in->m;
    const path *q = first_of(y, &k->on);
    float length[DASHES_MAX];
    float phase = 0.0f;
    float scale;
    int count = k->dash != 0 ? k->dash->count : 0;
    int i;
    int j;

    if (!pen_ready(l, &p, k, m, &back, prop_one(&k->width, t))) {
        return;
    }
    scale = p.m != 0 ? 1.0f : zoom_of(m);
    for (i = 0; i < count; ++i) {
        length[i] = limited(prop_one(&k->dash->length[i], t), 0.0f, FAR) *
                    scale;
    }
    if (count > 0) {
        phase = limited(prop_one(&k->dash->offset, t), -FAR, FAR) * scale;
    }
    for (i = 0; i < k->on.count && l->work > 0L; ++i, q = q->next) {
        for (j = 0; j < q->runs; ++j) {
            run r = l->runs[q->run + j];
            int spots = l->spot_count;

            l->work -= r.count;
            if (p.m == 0 || run_moved(l, &r, &back)) {
                if (count > 0) {
                    stroke_dashed(&p, &r, length, count, phase);
                } else {
                    stroke_run(&p, &r);
                }
            }
            l->spot_count = spots;
        }
    }
}

/* ---- colours ---- */

static pixel pixel_of(const float *c, float alpha)
{
    unsigned int p = (unsigned int)(alpha * 255.0f + 0.5f);
    int i;

    for (i = 0; i < 3; ++i) {
        p = p << 8 | (unsigned int)(limited(c[i], 0.0f, 1.0f) * alpha *
                                    255.0f + 0.5f);
    }
    return p;
}

/* The value at `at` among `count` stops of `size` numbers, the first of them
   its place; `*i` is the stop before it, kept from one call to the next. */
static void stop_at(const float *v, int count, int size, float at, int *i,
                    float *out)
{
    const float *a;
    const float *b;
    float part;
    int k;

    while (*i + 1 < count && v[(*i + 1) * size] <= at) {
        ++*i;
    }
    a = v + *i * size;
    b = *i + 1 < count ? a + size : a;
    part = b[0] > a[0] ? limited((at - a[0]) / (b[0] - a[0]), 0.0f, 1.0f)
                       : 0.0f;
    for (k = 1; k < size; ++k) {
        out[k - 1] = a[k] + (b[k] - a[k]) * part;
    }
}

static void ramp_make(lottie *l, const gradient *g, float alpha, float t)
{
    float v[STOPS_MAX];
    float c[3];
    float a = 1.0f;
    int clear = (g->ramp.dims - 4 * g->stops) / 2; /* stops of alpha */
    int at_colour = 0;
    int at_alpha = 0;
    int i;

    prop_at(&g->ramp, t, v);
    for (i = 0; i < 256; ++i) {
        float at = (float)i * (1.0f / 255.0f);

        stop_at(v, g->stops, 4, at, &at_colour, c);
        if (clear > 0) {
            stop_at(v + 4 * g->stops, clear, 2, at, &at_alpha, &a);
        }
        l->ramp[i] = pixel_of(c, limited(a, 0.0f, 1.0f) * alpha);
    }
}

/* 0 = it cannot be seen. */
static int brush_graded(lottie *l, brush *b, const gradient *g, const mat *m,
                        float alpha, float t)
{
    mat back;
    float from[2];
    float to[2];
    float x;
    float y;
    float len;

    if (!mat_undo(m, &back)) {
        return 0;
    }
    prop_at(&g->from, t, from);
    prop_at(&g->to, t, to);
    x = to[0] - from[0];
    y = to[1] - from[1];
    len = x * x + y * y;
    ramp_make(l, g, alpha, t);
    if (!(len > 1e-6f)) { /* all is past its end */
        b->kind = BRUSH_PLAIN;
        b->colour = l->ramp[255];
        return 1;
    }
    b->ramp = l->ramp;
    if (!g->radial) {
        x /= len;
        y /= len;
        b->kind = BRUSH_LINEAR;
        b->dx = back.a * x + back.b * y;
        b->dy = back.c * x + back.d * y;
        b->d0 = (back.e - from[0]) * x + (back.f - from[1]) * y;
        return 1;
    }
    b->kind = BRUSH_RADIAL;
    b->fx = 0.0f;
    b->fy = 0.0f;
    b->room = len;
    if (g->focus.count > 0 || g->focus.fixed[0] != 0.0f) {
        float far = limited(prop_one(&g->focus, t) * 0.01f, -0.99f, 0.99f);
        double way = (double)(prop_one(&g->angle, t) * (PI / 180.0f));
        float c = (float)cos(way) * far;
        float s = (float)sin(way) * far;

        b->fx = x * c - y * s;
        b->fy = x * s + y * c;
        b->room = len * (1.0f - far * far);
    }
    b->back = back;
    b->back.e -= from[0] + b->fx;
    b->back.f -= from[1] + b->fy;
    return 1;
}

/* ---- the shapes of a layer ---- */

static void paint_do(lottie *l, sheet *to, const layer *y, const paint *k,
                     float t)
{
    float alpha = k->in->alpha * opacity_at(&k->opacity, t);
    const path *p = first_of(y, &k->on);
    brush b;
    int i;
    int j;

    if (alpha < 0.002f || k->on.count == 0) {
        return;
    }
    memset(&b, 0, sizeof(b));
    if (k->grad != 0) {
        if (!brush_graded(l, &b, k->grad, &k->in->m, alpha, t)) {
            return;
        }
    } else {
        float c[3];

        prop_at(&k->colour, t, c);
        if (c[0] > 2.0f || c[1] > 2.0f || c[2] > 2.0f) { /* 0 to 255 */
            for (i = 0; i < 3; ++i) {
                c[i] /= 255.0f;
            }
        }
        b.colour = pixel_of(c, alpha);
    }
    if (k->kind == PAINT_STROKE) {
        ink_stroke(l, y, k, t);
    } else {
        b.evenodd = k->evenodd;
        for (i = 0; i < k->on.count && l->work > 0L; ++i, p = p->next) {
            l->work -= 1L;
            for (j = 0; j < p->runs; ++j) {
                l->work -= l->runs[p->run + j].count;
                ink_run(l, &l->runs[p->run + j]);
            }
        }
    }
    sweep(l, to, &b);
}

/* Where the groups are and how much of them is seen. Those that several
   things are painted in, half clear, need a sheet of their own. */
static void groups_set(const layer *y, const mat *world, float alpha, float t,
                       int spare)
{
    group *g;

    for (g = y->groups; g != 0; g = g->next) {
        mat m = g->up != 0 ? g->up->m : *world;
        float all = g->up != 0 ? g->up->alpha : alpha;

        if (g->repeat != 0) {
            const repeater *r = g->repeat;
            float copies = prop_one(&r->copies, t);
            float part = copies > 1.0f ? (float)g->copy / (copies - 1.0f)
                                       : 0.0f;
            float first = opacity_at(&r->from, t);
            mat n = transform_at(&r->tf, t, limited((float)g->copy +
                                                    prop_one(&r->offset, t),
                                                    -1000.0f, 1000.0f));

            m = mat_times(&m, &n);
            all *= (float)g->copy < copies
                       ? first + (opacity_at(&r->to, t) - first) *
                                     limited(part, 0.0f, 1.0f)
                       : 0.0f;
        }
        if (g->tf.still) {
            g->m = mat_times(&m, &g->tf.m);
        } else {
            mat n = transform_at(&g->tf, t, 1.0f);

            g->m = mat_times(&m, &n);
        }
        all *= opacity_at(&g->tf.opacity, t);
        g->nest = g->up != 0 ? g->up->nest : 0;
        g->apart = 0.0f;
        if (all > 0.0f && all < 0.998f && g->paints > 1 && g->nest < spare) {
            g->apart = all;
            all = 1.0f;
            ++g->nest;
        }
        g->alpha = all;
    }
}

static void paths_set(lottie *l, const layer *y, float t)
{
    path *p;
    const trim *m;
    int i;

    l->spot_count = 0;
    l->run_count = 0;
    for (p = y->paths; p != 0; p = p->next) {
        const float *v = l->work > 0L ? outline_at(l, p, t) : 0;

        p->run = l->run_count;
        if (v != 0) { /* what is trimmed is measured in its own units */
            path_lines(l, v, p->cut ? &unmoved : &p->in->m,
                       p->cut ? zoom_of(&p->in->m) : 1.0f);
        }
        p->runs = l->run_count - p->run;
        l->work -= 4L;
    }
    if (y->trims == 0) {
        return;
    }
    for (m = y->trims; m != 0; m = m->next) {
        trim_apply(l, y, m, t);
    }
    for (p = y->paths; p != 0; p = p->next) {
        for (i = p->runs - 1; p->cut && i >= 0; --i) {
            run *r = &l->runs[p->run + i];

            (void)run_moved(l, r, &p->in->m);
        }
    }
}

/* 1 = g is `in` or is in it. */
static int group_in(const group *g, const group *in)
{
    while (g != 0 && g != in) {
        g = g->up;
    }
    return g != 0;
}

static void shapes_draw(lottie *l, layer *y, const mat *world, float alpha,
                        float t, int level)
{
    const group *open[SHEETS + 1]; /* those with a sheet of their own */
    int depth = 0;
    const paint *k;

    groups_set(y, world, alpha, t, SHEETS - 1 - level);
    paths_set(l, y, t);
    for (k = y->paints; k != 0 && l->work > 0L && !l->no_memory;
         k = k->next) {
        const group *g;
        int want = k->in->nest;

        while (depth > 0 && !group_in(k->in, open[depth - 1])) {
            --depth;
            sheet_down(l, &l->sheets[level + depth + 1],
                       &l->sheets[level + depth], open[depth]->apart);
        }
        for (g = k->in; g != 0 && want > depth; g = g->up) {
            if (g->apart > 0.0f) {
                open[--want] = g;
            }
        }
        while (depth < k->in->nest) {
            if (sheet_ready(l, level + depth + 1) == 0) {
                break;
            }
            ++depth;
        }
        if (!l->no_memory) {
            paint_do(l, &l->sheets[level + depth], y, k, t);
        }
    }
    while (depth > 0) {
        --depth;
        sheet_down(l, &l->sheets[level + depth + 1],
                   &l->sheets[level + depth], open[depth]->apart);
    }
}

/* ---- layers ---- */

/* Where a layer is, with those it hangs on. */
static mat layer_place(layer *y, float t, unsigned long stamp)
{
    mat m = unmoved;
    int first = 1;
    int i;

    for (i = 0; y != 0 && i < PARENTS_DEEP; y = y->parent, ++i) {
        if (y->stamp != stamp) {
            y->m = y->tf.still ? y->tf.m : transform_at(&y->tf, t, 1.0f);
            y->stamp = stamp;
        }
        m = first ? y->m : mat_times(&y->m, &m);
        first = 0;
    }
    return m;
}

/* A composition shows only what is in its w x h. 1 = the rest has to be
   taken away after it is drawn, 0 = the clip leaves it out. */
static int comp_clip(lottie *l, const layer *y, const mat *m)
{
    float x[2];
    float p[2];
    rect *c = &l->clip;
    mat back;
    int i;

    if (!(y->w > 0.0f) || !(y->h > 0.0f)) {
        return 0;
    }
    if ((m->b == 0.0f && m->c == 0.0f) || (m->a == 0.0f && m->d == 0.0f)) {
        put(m, 0.0f, 0.0f, x);
        put(m, y->w, y->h, p);
        for (i = 0; i < 2; ++i) {
            float low = x[i] < p[i] ? x[i] : p[i];
            float high = x[i] < p[i] ? p[i] : x[i];
            int from = (int)floor((double)low + 0.01);
            int to = (int)ceil((double)high - 0.01);

            if (i == 0) {
                c->x0 = from > c->x0 ? from : c->x0;
                c->x1 = to < c->x1 ? to : c->x1;
            } else {
                c->y0 = from > c->y0 ? from : c->y0;
                c->y1 = to < c->y1 ? to : c->y1;
            }
        }
        return 0;
    }
    if (!mat_undo(m, &back)) {
        c->x1 = c->x0;
        return 0;
    }
    for (i = 0; i < 4; ++i) { /* it may be all over the picture */
        put(&back, (float)(i & 1 ? c->x1 : c->x0),
            (float)(i & 2 ? c->y1 : c->y0), p);
        if (p[0] < 0.0f || p[1] < 0.0f || p[0] > y->w || p[1] > y->h) {
            return 1;
        }
    }
    return 0;
}

/* Paints the outline v on the sheet, or takes it away. */
static void outline_do(lottie *l, sheet *to, const float *v, const mat *m,
                       int inverted, int rub, float opacity)
{
    brush b;

    memset(&b, 0, sizeof(b));
    b.kind = rub ? BRUSH_RUBBER : BRUSH_PLAIN;
    b.strength = (int)(opacity * 256.0f + 0.5f);
    b.colour = pixel_of(ones, opacity);
    b.inverted = inverted;
    l->spot_count = 0;
    l->run_count = 0;
    if (v != 0) {
        path_lines(l, v, m, 1.0f);
        if (l->run_count > 0) {
            ink_run(l, &l->runs[0]);
        }
    }
    sweep(l, to, &b);
}

static void comp_clip_late(lottie *l, sheet *s, const layer *y, const mat *m)
{
    float *q = shape_room(l, 4);

    if (q != 0) {
        q = point_set(q, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        q = point_set(q, y->w, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        q = point_set(q, y->w, y->h, 0.0f, 0.0f, 0.0f, 0.0f);
        (void)point_set(q, 0.0f, y->h, 0.0f, 0.0f, 0.0f, 0.0f);
        outline_do(l, s, l->shape, m, 1, 1, 1.0f);
    }
}

/* What the masks of a layer let through, on the sheet `to`. */
static void masks_draw(lottie *l, sheet *to, const layer *y, const mat *m,
                       float t)
{
    const mask *k;

    if (y->masks->mode != 'a') { /* it begins with all of it */
        outline_do(l, to, 0, m, 1, 0, 1.0f);
    }
    for (k = y->masks; k != 0 && l->work > 0L; k = k->next) {
        const float *v = path_at(l, &k->shape, t);
        float opacity = opacity_at(&k->opacity, t);

        if (k->mode == 'i') { /* takes away what is not in it */
            outline_do(l, to, v, m, !k->inverted, 1, 1.0f);
        } else {
            outline_do(l, to, v, m, k->inverted, k->mode == 's', opacity);
        }
    }
}

static void comp_draw(lottie *l, comp *c, const mat *m, float t, int level,
                      int deep);

static void layer_content(lottie *l, layer *y, const mat *m, float alpha,
                          float t, int level, int deep)
{
    if (y->ref == 0) {
        shapes_draw(l, y, m, alpha, t, level);
        return;
    }
    t = y->has_remap ? prop_one(&y->remap, t) * l->rate
                     : (t - y->st) / y->sr;
    comp_draw(l, y->ref, m, t, level, deep + 1);
}

/* 1 = there is something to draw at t. */
static int layer_shows(const layer *y, float t)
{
    return !y->hidden && t >= y->ip && t < y->op &&
           (y->paints != 0 || y->ref != 0);
}

/* A layer that is painted as a whole on a sheet of its own first. */
static void layer_apart(lottie *l, layer *y, const mat *m, float t, int level,
                        int deep, int late)
{
    sheet *s = sheet_ready(l, level);

    if (s == 0) {
        return;
    }
    layer_content(l, y, m, 1.0f, t, level, deep);
    if (late) {
        comp_clip_late(l, s, y, m);
    }
    if (y->masks != 0 && level + 1 < SHEETS) {
        sheet *by = sheet_ready(l, level + 1);

        if (by != 0) {
            masks_draw(l, by, y, m, t);
            sheet_through(l, s, by, 0);
        }
    }
}

static void layer_draw(lottie *l, const mat *base, layer *y, float t,
                       int level, int deep, unsigned long stamp)
{
    float alpha = opacity_at(&y->tf.opacity, t);
    rect clip = l->clip;
    layer *by = y->matte != 0 ? y - 1 : 0; /* there is one: layers_link() */
    mat m;
    int late;

    if (alpha < 0.002f) {
        return;
    }
    m = layer_place(y, t, stamp);
    m = mat_times(base, &m);
    late = y->ref != 0 ? comp_clip(l, y, &m) : 0;
    if (l->clip.x0 < l->clip.x1 && l->clip.y0 < l->clip.y1) {
        if (level + 1 < SHEETS &&
            (late || by != 0 || y->masks != 0 ||
             (y->ref != 0 && alpha < 0.998f))) {
            layer_apart(l, y, &m, t, level + 1, deep, late);
            l->clip = clip;
            if (by != 0 && level + 2 < SHEETS &&
                sheet_ready(l, level + 2) != 0) {
                if (layer_shows(by, t)) {
                    mat n = layer_place(by, t, stamp);

                    n = mat_times(base, &n);
                    (void)(by->ref != 0 ? comp_clip(l, by, &n) : 0);
                    layer_content(l, by, &n, opacity_at(&by->tf.opacity, t),
                                  t, level + 2, deep);
                    l->clip = clip;
                }
                sheet_through(l, &l->sheets[level + 1], &l->sheets[level + 2],
                              y->matte == 2);
            }
            if (l->sheets[level + 1].px != 0) {
                sheet_down(l, &l->sheets[level + 1], &l->sheets[level],
                           alpha);
            }
        } else {
            layer_content(l, y, &m, alpha, t, level, deep);
        }
    }
    l->clip = clip;
}

static void comp_draw(lottie *l, comp *c, const mat *m, float t, int level,
                      int deep)
{
    unsigned long stamp = ++l->stamps;
    int i;

    if (c->busy || deep > COMPS_DEEP) { /* it shows itself */
        return;
    }
    c->busy = 1;
    for (i = c->count - 1; i >= 0; --i) { /* the first one is on top */
        layer *y = &c->layers[i];

        if (l->work < 0L || l->no_memory) {
            break;
        }
        l->work -= 20L;
        if (!y->is_matte && layer_shows(y, t)) {
            layer_draw(l, m, y, t, level, deep, stamp);
        }
    }
    c->busy = 0;
}

/* ---- a picture ---- */

/* Room for the grid and the first sheet, which are all empty then. */
static int picture_ready(lottie *l, int w, int h, unsigned char *argb)
{
    unsigned long have;
    sheet *s = &l->sheets[0];

    l->width = w;
    l->height = h;
    l->stride = w + 2;
    l->words = (w + 2 + 31) / 32;
    have = l->cells_have;
    if (!grow(l, (void **)&l->cells, &l->cells_have,
              (unsigned long)l->stride * (unsigned long)h, sizeof(int))) {
        return 0;
    }
    if (l->cells_have != have) {
        memset(l->cells + have, 0,
               (size_t)(l->cells_have - have) * sizeof(int));
    }
    have = l->marks_have;
    if (!grow(l, (void **)&l->marks, &l->marks_have,
              (unsigned long)l->words * (unsigned long)h, sizeof(int))) {
        return 0;
    }
    if (l->marks_have != have) {
        memset(l->marks + have, 0,
               (size_t)(l->marks_have - have) * sizeof(int));
    }
    l->ink_top = h;
    l->ink_bottom = 0;
    l->clip.x0 = 0;
    l->clip.y0 = 0;
    l->clip.x1 = w;
    l->clip.y1 = h;
    if (((size_t)argb & (sizeof(pixel) - 1U)) == 0U) { /* it can be there */
        if (l->sheet_own) {
            free(s->px);
            l->sheet_own = 0;
        }
        s->px = (pixel *)(void *)argb;
        s->have = (unsigned long)w * (unsigned long)h;
        memset(argb, 0, (size_t)w * (size_t)h * 4U);
        sheet_empty(l, s);
        return 1;
    }
    if (!l->sheet_own) {
        s->px = 0;
        s->have = 0UL;
        l->sheet_own = 1;
    }
    return sheet_ready(l, 0) != 0;
}

/* The colours are no longer multiplied by alpha, the bytes are A R G B. */
static void picture_give(lottie *l, unsigned char *argb)
{
    const sheet *s = &l->sheets[0];
    static const pixel one = 1U;
    int same = *(const unsigned char *)&one == 0U && !l->sheet_own;
    int x;
    int y;

    if (l->sheet_own) {
        memset(argb, 0, (size_t)l->width * (size_t)l->height * 4U);
    }
    for (y = s->used.y0; y < s->used.y1; ++y) {
        pixel *p = s->px + y * l->width + s->used.x0;
        unsigned char *q = argb + 4 * (y * l->width + s->used.x0);

        for (x = s->used.x0; x < s->used.x1; ++x, ++p, q += 4) {
            pixel v = *p;
            unsigned int a = v >> 24;
            unsigned int r = (v >> 16) & 255U;
            unsigned int g = (v >> 8) & 255U;
            unsigned int b = v & 255U;

            if (same && (a == 255U || a == 0U)) {
                continue; /* it is A R G B already, on a PowerPC */
            }
            if (a != 255U && a != 0U) {
                unsigned int k = l->whole[a];

                r = (r * k + 32768U) >> 16;
                g = (g * k + 32768U) >> 16;
                b = (b * k + 32768U) >> 16;
            }
            q[0] = (unsigned char)a;
            q[1] = (unsigned char)(r > 255U ? 255U : r);
            q[2] = (unsigned char)(g > 255U ? 255U : g);
            q[3] = (unsigned char)(b > 255U ? 255U : b);
            if (l->sheet_own) {
                *p = 0U;
            }
        }
    }
}

int lottie_draw(lottie *l, unsigned long frame, int w, int h,
                unsigned char *argb)
{
    unsigned long frames = lottie_frames(l);
    mat m = unmoved;

    if (w < 1 || h < 1 || w > SIDE_MAX || h > SIDE_MAX) {
        return 0;
    }
    l->no_memory = 0;
    if (!picture_ready(l, w, h, argb)) {
        return 0;
    }
    l->work = WORK_MAX + WORK_TIMES * (long)w * (long)h;
    frame = frame < frames ? frame : frames - 1UL;
    m.a = (float)w / (float)l->w;
    m.d = (float)h / (float)l->h;
    comp_draw(l, &l->comps[l->comp_count - 1], &m, l->ip + (float)frame, 0,
              0);
    picture_give(l, argb);
    if (!l->sheet_own) { /* the caller's */
        l->sheets[0].px = 0;
        l->sheets[0].have = 0UL;
    }
    return !l->no_memory;
}

unsigned long lottie_memory(const lottie *l)
{
    unsigned long n = (unsigned long)sizeof(lottie) + l->kept +
                      (l->cells_have + l->marks_have + l->shape_have) * 4UL +
                      l->spots_have * (unsigned long)sizeof(spot) +
                      l->runs_have * (unsigned long)sizeof(run) +
                      l->legs_have * (unsigned long)sizeof(leg);
    int i;

    for (i = 0; i < SHEETS; ++i) {
        n += l->sheets[i].have * 4UL;
    }
    return n;
}
