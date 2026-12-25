/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See svg.h. The shapes are told again as a drawing of lottie.h, which
 * draws them: paths and the simple figures, filled or with a line, in
 * groups that move and fade; no text, no gradients, no clipping.
 */

#include "svg.h"

#include "lottie.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SVG_DEEP 32       /* groups in groups */
#define SVG_CLASSES 64
#define SVG_NAME 32
#define SVG_LAYER 4000    /* points drawn together */
#define SVG_JSON_MAX (7UL * 1024UL * 1024UL)
#define SVG_FAR 1e7 /* no number is larger */
#define SVG_PI 3.14159265358979

/* How a shape is drawn; a group's goes to what is in it. */
typedef struct svg_pen {
    float m[6]; /* x' = m0 x + m2 y + m4, y' = m1 x + m3 y + m5 */
    float width;
    float all;    /* opacity, */
    float inside; /* of the filling, of the line */
    float line;
    int fill;
    int stroke;
    int evenodd;
    int cap;  /* as Lottie counts them: 1 butt, 2 round, 3 square */
    int join; /* 1 miter, 2 round, 3 bevel */
    int hidden;
} svg_pen;

typedef struct svg_text {
    const char *at;
    unsigned long len;
} svg_text;

static struct {
    char *json;
    unsigned long used;
    unsigned long room;
    int bad;
    int points; /* of the layer under way, -1 = there is none */
    int layers;
    /* the outline under way */
    float *v; /* x, y, the handle before it and the one after it */
    int n;
    int most;
    int outlines;
    svg_pen pen[SVG_DEEP];
    int deep;
    struct {
        char name[SVG_NAME];
        svg_text is;
    } class_[SVG_CLASSES];
    int classes;
} svg;

static void svg_put(const char *s)
{
    unsigned long n = (unsigned long)strlen(s);

    if (svg.bad) {
        return;
    }
    if (svg.used + n + 1UL > svg.room) {
        unsigned long room = svg.room == 0UL ? 65536UL : svg.room * 2UL;
        char *more = room > SVG_JSON_MAX * 2UL
                         ? 0
                         : (char *)realloc(svg.json, (size_t)room);

        if (more == 0) {
            svg.bad = 1;
            return;
        }
        svg.json = more;
        svg.room = room;
    }
    memcpy(svg.json + svg.used, s, (size_t)n + 1U);
    svg.used += n;
}

/* A number with two decimals; printf's may have a comma. */
static void svg_number(double v)
{
    char out[24];
    int at = (int)sizeof(out);
    int minus = v < 0.0;
    unsigned long n;
    int k = 0;

    v = minus ? -v : v;
    n = v < SVG_FAR ? (unsigned long)(v * 100.0 + 0.5) : 0UL;
    out[--at] = '\0';
    do {
        out[--at] = (char)('0' + n % 10UL);
        n /= 10UL;
        if (++k == 2) {
            out[--at] = '.';
        }
    } while (n > 0UL || k < 3);
    if (minus) {
        out[--at] = '-';
    }
    svg_put(out + at);
}

static void svg_pair(double x, double y)
{
    svg_put("[");
    svg_number(x);
    svg_put(",");
    svg_number(y);
    svg_put("]");
}

/* ---- Outlines ---- */

static void svg_place(const float *m, double x, double y, float *out)
{
    out[0] = (float)(m[0] * x + m[2] * y + m[4]);
    out[1] = (float)(m[1] * x + m[3] * y + m[5]);
}

/* One more point, both its handles on it. */
static void svg_point(double x, double y)
{
    float *p;

    if (svg.n == svg.most) {
        int most = svg.most == 0 ? 256 : svg.most * 2;
        float *more = most > 20000
                          ? 0
                          : (float *)realloc(svg.v, (size_t)most * 6U *
                                                        sizeof(*svg.v));

        if (more == 0) {
            svg.bad = 1;
            return;
        }
        svg.v = more;
        svg.most = most;
    }
    p = svg.v + 6 * svg.n++;
    svg_place(svg.pen[svg.deep].m, x, y, p);
    p[2] = p[4] = p[0];
    p[3] = p[5] = p[1];
}

static void svg_curve(double x1, double y1, double x2, double y2, double x,
                      double y)
{
    const float *m = svg.pen[svg.deep].m;

    if (svg.n > 0) {
        svg_place(m, x1, y1, svg.v + 6 * (svg.n - 1) + 4);
    }
    svg_point(x, y);
    if (!svg.bad) {
        svg_place(m, x2, y2, svg.v + 6 * (svg.n - 1) + 2);
    }
}

/* The outline ends here: into the drawing. */
static void svg_outline(int closed)
{
    int k;
    int of;

    if (svg.n > 1 && !svg.bad) {
        svg_put(svg.outlines++ > 0 ? ",{\"ty\":\"sh\",\"ks\":{\"a\":0,\"k\":{"
                                   : "{\"ty\":\"sh\",\"ks\":{\"a\":0,\"k\":{");
        for (of = 0; of < 3; ++of) {
            svg_put(of == 0 ? "\"v\":[" : of == 1 ? "],\"i\":[" : "],\"o\":[");
            for (k = 0; k < svg.n; ++k) {
                const float *p = svg.v + 6 * k;

                if (k > 0) {
                    svg_put(",");
                }
                svg_pair(p[2 * of] - (of > 0 ? p[0] : 0.0F),
                         p[2 * of + 1] - (of > 0 ? p[1] : 0.0F));
            }
        }
        svg_put(closed ? "],\"c\":true}}}" : "],\"c\":false}}}");
        svg.points += svg.n;
    }
    svg.n = 0;
}

/* A shape begins: its outlines follow. */
static void svg_shape(void)
{
    if (svg.points < 0 || svg.points > SVG_LAYER) {
        if (svg.points >= 0) {
            svg_put("]}");
        }
        svg_put(svg.layers++ > 0 ? "," : "");
        svg_put("{\"ty\":4,\"ip\":0,\"op\":1,\"st\":0,\"ks\":{},\"shapes\":["
                "{\"ty\":\"gr\",\"it\":[");
        svg.points = 0;
    } else {
        svg_put(",{\"ty\":\"gr\",\"it\":[");
    }
    svg.outlines = 0;
}

static void svg_ink(const char *kind, double part)
{
    svg_put(",{\"ty\":\"");
    svg_put(kind);
    svg_put("\",\"c\":{\"a\":0,\"k\":[0,0,0,1]},\"o\":{\"a\":0,\"k\":");
    svg_number(part * 100.0);
    svg_put("}");
}

static void svg_shape_end(void)
{
    static const char *const sort[4] = {"1", "1", "2", "3"};
    const svg_pen *p = &svg.pen[svg.deep];
    const float *m = p->m;

    if (svg.outlines == 0) { /* a group may not be empty: a dot, unseen */
        svg_put("{\"ty\":\"tr\"}]}");
        return;
    }
    if (p->fill) {
        svg_ink("fl", p->all * p->inside);
        svg_put(p->evenodd ? ",\"r\":2}" : ",\"r\":1}");
    }
    if (p->stroke && p->width > 0.0F) {
        svg_ink("st", p->all * p->line);
        svg_put(",\"w\":{\"a\":0,\"k\":");
        svg_number(p->width *
                   sqrt(fabs((double)m[0] * m[3] - (double)m[1] * m[2])));
        svg_put("},\"ml\":4,\"lc\":");
        svg_put(sort[p->cap]);
        svg_put(",\"lj\":");
        svg_put(sort[p->join]);
        svg_put("}");
    }
    svg_put(",{\"ty\":\"tr\"}]}");
}

/* ---- Numbers and paths ---- */

typedef struct svg_reader {
    const char *at;
    const char *end;
} svg_reader;

static void svg_space(svg_reader *r)
{
    while (r->at < r->end && (isspace((unsigned char)*r->at) ||
                              *r->at == ',')) {
        ++r->at;
    }
}

/* The next number, 0 = something else comes. */
static int svg_next(svg_reader *r, double *v)
{
    double n = 0.0;
    double part = 1.0;
    int minus = 0;
    int digits = 0;
    const char *p;

    svg_space(r);
    p = r->at;
    if (p < r->end && (*p == '-' || *p == '+')) {
        minus = *p++ == '-';
    }
    for (; p < r->end && isdigit((unsigned char)*p); ++p, ++digits) {
        n = n * 10.0 + (*p - '0');
    }
    if (p < r->end && *p == '.') {
        for (++p; p < r->end && isdigit((unsigned char)*p); ++p, ++digits) {
            part /= 10.0;
            n += part * (*p - '0');
        }
    }
    if (digits == 0) {
        return 0;
    }
    if (p + 1 < r->end && (*p == 'e' || *p == 'E') &&
        (isdigit((unsigned char)p[1]) || p[1] == '-' || p[1] == '+')) {
        int down = p[1] == '-';
        int times = 0;

        p += isdigit((unsigned char)p[1]) ? 1 : 2;
        for (; p < r->end && isdigit((unsigned char)*p); ++p) {
            times = times < 100 ? times * 10 + (*p - '0') : times;
        }
        for (; times > 0; --times) {
            n = down ? n / 10.0 : n * 10.0;
        }
    }
    n = n > SVG_FAR ? SVG_FAR : n;
    r->at = p;
    *v = minus ? -n : n;
    return 1;
}

static int svg_some(svg_reader *r, double *v, int count)
{
    int k;

    for (k = 0; k < count; ++k) {
        if (!svg_next(r, &v[k])) {
            return 0;
        }
    }
    return 1;
}

/* An arc of an ellipse from (x0, y0), its two flags one digit each: as
   curves of a quarter at the most. */
static void svg_arc(double x0, double y0, double rx, double ry, double tilt,
                    int large, int sweep, double x, double y)
{
    double c = cos(tilt * SVG_PI / 180.0);
    double s = sin(tilt * SVG_PI / 180.0);
    double hx = (x0 - x) / 2.0;
    double hy = (y0 - y) / 2.0;
    double px = c * hx + s * hy;
    double py = c * hy - s * hx;
    double over;
    double k;
    double cx;
    double cy;
    double from;
    double turn;
    int parts;
    int i;

    rx = fabs(rx);
    ry = fabs(ry);
    if (rx < 1e-6 || ry < 1e-6 || (hx == 0.0 && hy == 0.0)) {
        svg_point(x, y);
        return;
    }
    over = px * px / (rx * rx) + py * py / (ry * ry);
    if (over > 1.0) {
        rx *= sqrt(over);
        ry *= sqrt(over);
        over = 1.0;
    }
    k = sqrt((1.0 - over) / over) * (large == sweep ? -1.0 : 1.0);
    cx = k * rx * py / ry;
    cy = -k * ry * px / rx;
    from = atan2((py - cy) / ry, (px - cx) / rx);
    turn = atan2((-py - cy) / ry, (-px - cx) / rx) - from;
    if (sweep && turn < 0.0) {
        turn += 2.0 * SVG_PI;
    } else if (!sweep && turn > 0.0) {
        turn -= 2.0 * SVG_PI;
    }
    px = c * cx - s * cy + (x0 + x) / 2.0;
    py = s * cx + c * cy + (y0 + y) / 2.0;
    parts = (int)(fabs(turn) / (SVG_PI / 2.0) + 0.999);
    parts = parts < 1 ? 1 : parts;
    turn /= parts;
    k = 4.0 / 3.0 * tan(turn / 4.0);
    for (i = 0; i < parts; ++i) {
        double a = from + turn * i;
        double b = a + turn;
        double p[6];
        double q[6];
        int j;

        p[0] = cos(a) - k * sin(a);
        p[1] = sin(a) + k * cos(a);
        p[2] = cos(b) + k * sin(b);
        p[3] = sin(b) - k * cos(b);
        p[4] = cos(b);
        p[5] = sin(b);
        for (j = 0; j < 6; j += 2) {
            q[j] = c * rx * p[j] - s * ry * p[j + 1] + px;
            q[j + 1] = s * rx * p[j] + c * ry * p[j + 1] + py;
        }
        svg_curve(q[0], q[1], q[2], q[3], q[4], q[5]);
    }
}

/* How many numbers a command takes. */
static int svg_takes(int what)
{
    switch (what) {
    case 'M':
    case 'L':
    case 'T': return 2;
    case 'H':
    case 'V': return 1;
    case 'S':
    case 'Q': return 4;
    case 'C': return 6;
    case 'A': return 3; /* and what svg_path reads by itself */
    default: return 0;
    }
}

static void svg_path(svg_text d)
{
    svg_reader r;
    double x = 0.0; /* where it is, */
    double y = 0.0;
    double sx = 0.0; /* where the outline began, */
    double sy = 0.0;
    double hx = 0.0; /* and the last handle, for S and T */
    double hy = 0.0;
    int what = 0;
    int last = 0;

    r.at = d.at;
    r.end = d.at + d.len;
    for (; !svg.bad; last = toupper(what)) {
        double v[7];
        double ox;
        double oy;
        int k;

        svg_space(&r);
        if (r.at >= r.end) {
            break;
        }
        if (isalpha((unsigned char)*r.at)) {
            what = *r.at++;
        } else if (what == 'M' || what == 'm') {
            what = what == 'M' ? 'L' : 'l';
        } else if (what == 0 || what == 'z' || what == 'Z') {
            break;
        }
        if (toupper(what) == 'Z') {
            svg_outline(1);
            x = sx;
            y = sy;
            continue;
        }
        if (svg_takes(toupper(what)) == 0 ||
            !svg_some(&r, v, svg_takes(toupper(what)))) {
            break;
        }
        ox = islower(what) ? x : 0.0;
        oy = islower(what) ? y : 0.0;
        if (toupper(what) == 'M') {
            svg_outline(0);
            x = sx = v[0] + ox;
            y = sy = v[1] + oy;
            svg_point(x, y);
            continue;
        }
        if (svg.n == 0) { /* on from where the last one was closed */
            svg_point(x, y);
        }
        if (toupper(what) == 'A') {
            int flag[2];

            for (k = 0; k < 2; ++k) {
                svg_space(&r);
                if (r.at >= r.end || (*r.at != '0' && *r.at != '1')) {
                    svg_outline(0);
                    return;
                }
                flag[k] = *r.at++ == '1';
            }
            if (!svg_some(&r, v + 3, 2)) {
                break;
            }
            svg_arc(x, y, v[0], v[1], v[2], flag[0], flag[1], v[3] + ox,
                    v[4] + oy);
            x = v[3] + ox;
            y = v[4] + oy;
            continue;
        }
        if (toupper(what) == 'H' || toupper(what) == 'V') {
            x = toupper(what) == 'H' ? v[0] + ox : x;
            y = toupper(what) == 'V' ? v[0] + oy : y;
            svg_point(x, y);
            continue;
        }
        for (k = 0; k < svg_takes(toupper(what)); k += 2) {
            v[k] += ox;
            v[k + 1] += oy;
        }
        switch (toupper(what)) {
        case 'C':
            svg_curve(v[0], v[1], v[2], v[3], v[4], v[5]);
            hx = v[2];
            hy = v[3];
            x = v[4];
            y = v[5];
            break;
        case 'S':
            svg_curve(last == 'C' || last == 'S' ? 2.0 * x - hx : x,
                      last == 'C' || last == 'S' ? 2.0 * y - hy : y, v[0],
                      v[1], v[2], v[3]);
            hx = v[0];
            hy = v[1];
            x = v[2];
            y = v[3];
            break;
        case 'Q':
        case 'T':
            if (toupper(what) == 'Q') {
                hx = v[0];
                hy = v[1];
                v[0] = v[2];
                v[1] = v[3];
            } else {
                hx = last == 'Q' || last == 'T' ? 2.0 * x - hx : x;
                hy = last == 'Q' || last == 'T' ? 2.0 * y - hy : y;
            }
            svg_curve(x + (hx - x) * 2.0 / 3.0, y + (hy - y) * 2.0 / 3.0,
                      v[0] + (hx - v[0]) * 2.0 / 3.0,
                      v[1] + (hy - v[1]) * 2.0 / 3.0, v[0], v[1]);
            x = v[0];
            y = v[1];
            break;
        default:
            x = v[0];
            y = v[1];
            svg_point(x, y);
            break;
        }
    }
    svg_outline(0);
}

/* ---- What is written in a tag ---- */

static int svg_same(svg_text t, const char *word)
{
    return t.len == (unsigned long)strlen(word) &&
           memcmp(t.at, word, (size_t)t.len) == 0;
}

static svg_text svg_trim(svg_text t)
{
    while (t.len > 0UL && isspace((unsigned char)*t.at)) {
        ++t.at;
        --t.len;
    }
    while (t.len > 0UL && isspace((unsigned char)t.at[t.len - 1UL])) {
        --t.len;
    }
    return t;
}

static double svg_value(svg_text t, double usual)
{
    svg_reader r;
    double v;

    r.at = t.at;
    r.end = t.at + t.len;
    if (!svg_next(&r, &v)) {
        return usual;
    }
    return r.at < r.end && *r.at == '%' ? v / 100.0 : v;
}

/* m becomes m after n. */
static void svg_times(float *m, const double *n)
{
    float was[6];

    memcpy(was, m, sizeof(was));
    m[0] = (float)(was[0] * n[0] + was[2] * n[1]);
    m[1] = (float)(was[1] * n[0] + was[3] * n[1]);
    m[2] = (float)(was[0] * n[2] + was[2] * n[3]);
    m[3] = (float)(was[1] * n[2] + was[3] * n[3]);
    m[4] = (float)(was[0] * n[4] + was[2] * n[5] + was[4]);
    m[5] = (float)(was[1] * n[4] + was[3] * n[5] + was[5]);
}

/* transform="translate(1 2) rotate(45)..." */
static void svg_moved(float *m, svg_text t)
{
    const char *end = t.at + t.len;

    while (t.at < end) {
        const char *open = (const char *)memchr(t.at, '(',
                                                (size_t)(end - t.at));
        svg_text name;
        svg_reader r;
        double v[6];
        double n[6];
        int count = 0;

        if (open == 0) {
            return;
        }
        name.at = t.at;
        name.len = (unsigned long)(open - t.at);
        while (name.len > 0UL && !isalpha((unsigned char)*name.at)) {
            ++name.at;
            --name.len;
        }
        name = svg_trim(name);
        r.at = open + 1;
        r.end = end;
        while (count < 6 && svg_next(&r, &v[count])) {
            ++count;
        }
        t.at = (const char *)memchr(r.at, ')', (size_t)(end - r.at));
        if (t.at == 0) {
            return;
        }
        ++t.at;
        n[0] = n[3] = 1.0;
        n[1] = n[2] = n[4] = n[5] = 0.0;
        if (svg_same(name, "matrix") && count == 6) {
            memcpy(n, v, sizeof(n));
        } else if (svg_same(name, "translate") && count > 0) {
            n[4] = v[0];
            n[5] = count > 1 ? v[1] : 0.0;
        } else if (svg_same(name, "scale") && count > 0) {
            n[0] = v[0];
            n[3] = count > 1 ? v[1] : v[0];
        } else if (svg_same(name, "rotate") && count > 0) {
            double c = cos(v[0] * SVG_PI / 180.0);
            double s = sin(v[0] * SVG_PI / 180.0);

            n[0] = n[3] = c;
            n[1] = s;
            n[2] = -s;
            if (count > 2) {
                n[4] = v[1] - c * v[1] + s * v[2];
                n[5] = v[2] - s * v[1] - c * v[2];
            }
        }
        svg_times(m, n);
    }
}

static void svg_said(svg_pen *p, svg_text name, svg_text is)
{
    name = svg_trim(name);
    is = svg_trim(is);
    if (svg_same(name, "fill")) {
        p->fill = !svg_same(is, "none");
    } else if (svg_same(name, "stroke")) {
        p->stroke = !svg_same(is, "none");
    } else if (svg_same(name, "stroke-width")) {
        p->width = (float)svg_value(is, 1.0);
    } else if (svg_same(name, "opacity")) {
        p->all *= (float)svg_value(is, 1.0);
    } else if (svg_same(name, "fill-opacity")) {
        p->inside = (float)svg_value(is, 1.0);
    } else if (svg_same(name, "stroke-opacity")) {
        p->line = (float)svg_value(is, 1.0);
    } else if (svg_same(name, "fill-rule")) {
        p->evenodd = svg_same(is, "evenodd");
    } else if (svg_same(name, "stroke-linecap")) {
        p->cap = svg_same(is, "round") ? 2 : svg_same(is, "square") ? 3 : 1;
    } else if (svg_same(name, "stroke-linejoin")) {
        p->join = svg_same(is, "round") ? 2 : svg_same(is, "bevel") ? 3 : 1;
    } else if (svg_same(name, "transform")) {
        svg_moved(p->m, is);
    } else if (svg_same(name, "display")) {
        p->hidden |= svg_same(is, "none");
    }
}

/* "fill:none;stroke:#000" */
static void svg_styled(svg_pen *p, svg_text t)
{
    const char *end = t.at + t.len;

    while (t.at < end) {
        const char *stop = (const char *)memchr(t.at, ';',
                                                (size_t)(end - t.at));
        const char *colon;
        svg_text name;
        svg_text is;

        stop = stop == 0 ? end : stop;
        colon = (const char *)memchr(t.at, ':', (size_t)(stop - t.at));
        if (colon != 0) {
            name.at = t.at;
            name.len = (unsigned long)(colon - t.at);
            is.at = colon + 1;
            is.len = (unsigned long)(stop - colon - 1);
            svg_said(p, name, is);
        }
        t.at = stop + 1;
    }
}

/* ".a,.b{fill:none}" and more of them. */
static void svg_classes(svg_text t)
{
    const char *end = t.at + t.len;

    while (t.at < end) {
        const char *open = (const char *)memchr(t.at, '{',
                                                (size_t)(end - t.at));
        const char *shut = open == 0
                               ? 0
                               : (const char *)memchr(open, '}',
                                                      (size_t)(end - open));
        const char *p = t.at;

        if (shut == 0) {
            return;
        }
        for (; p < open; ++p) {
            unsigned long n = 0UL;

            if (*p != '.') {
                continue;
            }
            while (p + 1 + n < open && p[1 + n] != ',' && p[1 + n] != '.' &&
                   !isspace((unsigned char)p[1 + n])) {
                ++n;
            }
            if (n > 0UL && n < SVG_NAME && svg.classes < SVG_CLASSES) {
                memcpy(svg.class_[svg.classes].name, p + 1, (size_t)n);
                svg.class_[svg.classes].name[n] = '\0';
                svg.class_[svg.classes].is.at = open + 1;
                svg.class_[svg.classes++].is.len =
                    (unsigned long)(shut - open - 1);
            }
            p += n;
        }
        t.at = shut + 1;
    }
}

/* What the tag says of `name`; len 0 = nothing. */
static svg_text svg_attr(svg_text tag, const char *name)
{
    const char *p = tag.at;
    const char *end = tag.at + tag.len;
    svg_text key;
    svg_text is;

    while (p < end) {
        char mark;

        while (p < end && isspace((unsigned char)*p)) {
            ++p;
        }
        key.at = p;
        while (p < end && *p != '=' && !isspace((unsigned char)*p)) {
            ++p;
        }
        key.len = (unsigned long)(p - key.at);
        while (p < end && *p != '"' && *p != '\'') {
            ++p;
        }
        if (p >= end) {
            break;
        }
        mark = *p++;
        is.at = p;
        while (p < end && *p != mark) {
            ++p;
        }
        is.len = (unsigned long)(p - is.at);
        ++p;
        if (svg_same(key, name)) {
            return is;
        }
    }
    is.at = tag.at;
    is.len = 0UL;
    return is;
}

/* The pen of what this tag has, or is. */
static void svg_pen_of(svg_pen *p, svg_text tag)
{
    static const char *const names[] = {
        "fill", "stroke", "stroke-width", "opacity", "fill-opacity",
        "stroke-opacity", "fill-rule", "stroke-linecap", "stroke-linejoin",
        "transform", "display"
    };
    svg_text t;
    int k;

    for (k = 0; k < (int)(sizeof(names) / sizeof(names[0])); ++k) {
        svg_text name;

        t = svg_attr(tag, names[k]);
        name.at = names[k];
        name.len = (unsigned long)strlen(names[k]);
        if (t.len > 0UL) {
            svg_said(p, name, t);
        }
    }
    t = svg_attr(tag, "class");
    for (k = 0; t.len > 0UL && k < svg.classes; ++k) {
        unsigned long n = (unsigned long)strlen(svg.class_[k].name);
        unsigned long at;

        for (at = 0UL; at + n <= t.len; ++at) {
            if ((at == 0UL || isspace((unsigned char)t.at[at - 1UL])) &&
                memcmp(t.at + at, svg.class_[k].name, (size_t)n) == 0 &&
                (at + n == t.len || isspace((unsigned char)t.at[at + n]))) {
                svg_styled(p, svg.class_[k].is);
                break;
            }
        }
    }
    svg_styled(p, svg_attr(tag, "style"));
}

static double svg_said_is(svg_text tag, const char *name)
{
    return svg_value(svg_attr(tag, name), 0.0);
}

static void svg_ellipse(double cx, double cy, double rx, double ry)
{
    if (rx > 0.0 && ry > 0.0) {
        svg_point(cx + rx, cy);
        svg_arc(cx + rx, cy, rx, ry, 0.0, 0, 1, cx - rx, cy);
        svg_arc(cx - rx, cy, rx, ry, 0.0, 0, 1, cx + rx, cy);
        svg_outline(1);
    }
}

static void svg_rect(double x, double y, double w, double h, double rx,
                     double ry)
{
    rx = rx <= 0.0 ? ry : rx;
    ry = ry <= 0.0 ? rx : ry;
    rx = rx > w / 2.0 ? w / 2.0 : rx;
    ry = ry > h / 2.0 ? h / 2.0 : ry;
    if (w <= 0.0 || h <= 0.0) {
        return;
    }
    svg_point(x + rx, y);
    svg_point(x + w - rx, y);
    if (rx > 0.0) {
        svg_arc(x + w - rx, y, rx, ry, 0.0, 0, 1, x + w, y + ry);
    }
    svg_point(x + w, y + h - ry);
    if (rx > 0.0) {
        svg_arc(x + w, y + h - ry, rx, ry, 0.0, 0, 1, x + w - rx, y + h);
    }
    svg_point(x + rx, y + h);
    if (rx > 0.0) {
        svg_arc(x + rx, y + h, rx, ry, 0.0, 0, 1, x, y + h - ry);
    }
    svg_point(x, y + ry);
    if (rx > 0.0) {
        svg_arc(x, y + ry, rx, ry, 0.0, 0, 1, x + rx, y);
    }
    svg_outline(1);
}

/* One of the figures; 0 = this tag is none. */
static int svg_figure(svg_text name, svg_text tag, int draw)
{
    static const char *const names[7] = {"path", "circle", "ellipse", "rect",
                                         "line", "polygon", "polyline"};
    svg_reader r;
    double v[2];
    int k = 0;

    while (k < 7 && !svg_same(name, names[k])) {
        ++k;
    }
    if (k == 7 || !draw) {
        return k < 7;
    }
    svg_shape();
    switch (k) {
    case 0:
        svg_path(svg_attr(tag, "d"));
        break;
    case 1:
        v[0] = svg_said_is(tag, "r");
        svg_ellipse(svg_said_is(tag, "cx"), svg_said_is(tag, "cy"), v[0],
                    v[0]);
        break;
    case 2:
        svg_ellipse(svg_said_is(tag, "cx"), svg_said_is(tag, "cy"),
                    svg_said_is(tag, "rx"), svg_said_is(tag, "ry"));
        break;
    case 3:
        svg_rect(svg_said_is(tag, "x"), svg_said_is(tag, "y"),
                 svg_said_is(tag, "width"), svg_said_is(tag, "height"),
                 svg_said_is(tag, "rx"), svg_said_is(tag, "ry"));
        break;
    case 4:
        svg_point(svg_said_is(tag, "x1"), svg_said_is(tag, "y1"));
        svg_point(svg_said_is(tag, "x2"), svg_said_is(tag, "y2"));
        svg_outline(0);
        break;
    default:
        tag = svg_attr(tag, "points");
        r.at = tag.at;
        r.end = tag.at + tag.len;
        while (!svg.bad && svg_some(&r, v, 2)) {
            svg_point(v[0], v[1]);
        }
        svg_outline(k == 5);
        break;
    }
    svg_shape_end();
    return 1;
}

/* Where the drawing is in its own measures: x, y, w, h. */
static int svg_box(svg_text tag, double *box)
{
    svg_text t = svg_attr(tag, "viewBox");
    svg_reader r;

    r.at = t.at;
    r.end = t.at + t.len;
    if (!svg_some(&r, box, 4)) {
        box[0] = box[1] = 0.0;
        box[2] = svg_said_is(tag, "width");
        box[3] = svg_said_is(tag, "height");
    }
    return box[2] >= 1.0 && box[3] >= 1.0 && box[2] <= 20000.0 &&
           box[3] <= 20000.0;
}

/* The end of the tag at p, a ">" within quotes not counted. */
static const char *svg_tag_end(const char *p, const char *end)
{
    char mark = '\0';

    for (; p < end; ++p) {
        if (mark != '\0') {
            mark = *p == mark ? '\0' : mark;
        } else if (*p == '"' || *p == '\'') {
            mark = *p;
        } else if (*p == '>') {
            return p;
        }
    }
    return 0;
}

static const char *svg_after(const char *p, const char *end, const char *word)
{
    unsigned long n = (unsigned long)strlen(word);

    for (; (unsigned long)(end - p) >= n; ++p) {
        if (memcmp(p, word, (size_t)n) == 0) {
            return p + n;
        }
    }
    return end;
}

/* All of it as the shapes of a Lottie drawing `h` high: its width, 0 = it
   cannot be read. */
static int svg_tell(const char *p, const char *end, int h)
{
    static const char *const unseen[] = {"defs", "clipPath", "mask", "symbol",
                                         "pattern", "marker", "text"};
    double box[4];
    int w = 0;

    while (!svg.bad && p < end &&
           (p = (const char *)memchr(p, '<', (size_t)(end - p))) != 0) {
        const char *stop;
        svg_text name;
        svg_text tag;
        int alone;
        int k;

        ++p;
        if (end - p > 3 && memcmp(p, "!--", 3U) == 0) {
            p = svg_after(p, end, "-->");
            continue;
        }
        stop = svg_tag_end(p, end);
        if (stop == 0) {
            break;
        }
        if (*p == '/') {
            svg.deep -= svg.deep > 0;
            p = stop + 1;
            continue;
        }
        if (*p == '?' || *p == '!') {
            p = stop + 1;
            continue;
        }
        name.at = p;
        while (p < stop && !isspace((unsigned char)*p) && *p != '/') {
            ++p;
        }
        name.len = (unsigned long)(p - name.at);
        alone = stop[-1] == '/';
        tag.at = p;
        tag.len = (unsigned long)(stop - p) - (alone && stop > p ? 1UL : 0UL);
        p = stop + 1;
        if (svg_same(name, "style") && !alone) {
            tag.at = p;
            p = svg_after(p, end, "</style>");
            tag.len = (unsigned long)(p - tag.at);
            svg_classes(tag);
            continue;
        }
        if (svg.deep + 1 >= SVG_DEEP) {
            return 0;
        }
        svg.pen[svg.deep + 1] = svg.pen[svg.deep];
        ++svg.deep;
        svg_pen_of(&svg.pen[svg.deep], tag);
        for (k = 0; k < (int)(sizeof(unseen) / sizeof(unseen[0])); ++k) {
            svg.pen[svg.deep].hidden |= svg_same(name, unseen[k]);
        }
        if (w == 0) {
            double n[6];

            if (!svg_same(name, "svg") || !svg_box(tag, box)) {
                return 0;
            }
            w = (int)(box[2] * h / box[3] + 0.5);
            if (w < 1 || w > 2048) {
                return 0;
            }
            n[0] = n[3] = h / box[3];
            n[1] = n[2] = 0.0;
            n[4] = -box[0] * n[0];
            n[5] = -box[1] * n[0];
            svg_times(svg.pen[svg.deep].m, n);
        } else {
            (void)svg_figure(name, tag, !svg.pen[svg.deep].hidden);
        }
        svg.deep -= alone;
    }
    return svg.bad ? 0 : w;
}

/* Everything svg_mask needed for a while. */
static void svg_end(void)
{
    free(svg.json);
    free(svg.v);
    memset(&svg, 0, sizeof(svg));
}

unsigned char *svg_mask(const char *text, unsigned long len, int h, int *w)
{
    static const char head[] = "{\"v\":\"5.5.2\",\"fr\":30,\"ip\":0,\"op\":1,"
                               "\"w\":";
    unsigned char *mask = 0;
    unsigned char *argb;
    lottie *l;
    unsigned long k;
    unsigned long n;

    if (h < 1 || h > 2048) {
        return 0;
    }
    memset(&svg, 0, sizeof(svg));
    svg.points = -1;
    svg.pen[0].m[0] = svg.pen[0].m[3] = 1.0F;
    svg.pen[0].width = svg.pen[0].all = 1.0F;
    svg.pen[0].inside = svg.pen[0].line = 1.0F;
    svg.pen[0].fill = svg.pen[0].cap = svg.pen[0].join = 1;
    /* the width is not known before the end: room for it */
    svg_put(head);
    n = svg.used;
    svg_put("       ,\"h\":");
    svg_number((double)h);
    svg_put(",\"layers\":[");
    *w = svg_tell(text, text + len, h);
    svg_put(svg.points >= 0 ? "]}]}" : "]}");
    if (*w == 0 || svg.bad || svg.layers == 0) {
        svg_end();
        return 0;
    }
    for (k = 0UL; k < 4UL; ++k) {
        svg.json[n + 3UL - k] =
            (char)('0' + *w / (k == 0UL   ? 1
                               : k == 1UL ? 10
                               : k == 2UL ? 100
                                          : 1000) %
                             10);
    }
    for (k = 0UL; k < 3UL && svg.json[n + k] == '0'; ++k) {
        svg.json[n + k] = ' '; /* no number begins with a 0 */
    }
    l = lottie_open((const unsigned char *)svg.json, svg.used);
    svg_end();
    if (l == 0) {
        return 0;
    }
    n = (unsigned long)*w * (unsigned long)h;
    argb = (unsigned char *)malloc((size_t)n * 4U);
    if (argb != 0 && lottie_draw(l, 0UL, *w, h, argb)) {
        /* in the same memory, then no more of it than it takes */
        for (k = 0UL; k < n; ++k) {
            argb[k] = argb[k * 4UL];
        }
        mask = (unsigned char *)realloc(argb, (size_t)n);
        argb = mask != 0 ? 0 : argb;
    }
    free(argb);
    lottie_close(l);
    return mask;
}
