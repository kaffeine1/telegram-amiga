/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A chat written to files (export.h).
 */

#include "export.h"

#include "dv.h"
#include "tg_charset.h"
#include "tg_file.h"
#include "tg_locale.h"
#include "tg_text_style.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* ---- Letters ---- */

/* The bytes of the letter at p, 0 = no whole letter of UTF-8 is there. */
static int exp_letter(const unsigned char *p, unsigned long left,
                      unsigned long *cp)
{
    unsigned long v;
    int n;
    int k;

    if (p[0] < 0x80U) {
        *cp = p[0];
        return 1;
    }
    n = p[0] >= 0xc2U && p[0] < 0xe0U   ? 2
        : p[0] >= 0xe0U && p[0] < 0xf0U ? 3
        : p[0] >= 0xf0U && p[0] < 0xf5U ? 4
                                        : 0;
    if (n == 0 || (unsigned long)n > left) {
        return 0;
    }
    v = p[0] & (0xffU >> (n + 1));
    for (k = 1; k < n; ++k) {
        if ((p[k] & 0xc0U) != 0x80U) {
            return 0;
        }
        v = v << 6 | (p[k] & 0x3fU);
    }
    if ((n == 3 && (v < 0x800UL || (v >= 0xd800UL && v < 0xe000UL))) ||
        (n == 4 && (v < 0x10000UL || v > 0x10ffffUL))) {
        return 0;
    }
    *cp = v;
    return n;
}

static void exp_plain(FILE *f, int json, unsigned long c)
{
    if (json) {
        if (c == '"' || c == '\\') {
            fprintf(f, "\\%c", (int)c);
        } else if (c == '\n') {
            fputs("\\n", f);
        } else if (c < 0x20UL || c == 0x7fUL) {
            fprintf(f, "\\u%04lx", c);
        } else {
            fputc((int)c, f);
        }
    } else if (c == '<') {
        fputs("&lt;", f);
    } else if (c == '>') {
        fputs("&gt;", f);
    } else if (c == '&') {
        fputs("&amp;", f);
    } else if (c == '"') {
        fputs("&quot;", f);
    } else if (c == '\n') {
        fputs("<br>\n", f);
    } else if (c >= 0x20UL && c != 0x7fUL) {
        fputc((int)c, f);
    } else {
        fputc(' ', f);
    }
}

/* Telegram's text made safe for the file it goes to; a custom emoji as the
   plain one it stands for. */
static void exp_text(FILE *f, int json, const char *text, unsigned long len)
{
    const unsigned char *p = (const unsigned char *)text;
    unsigned long hi;
    unsigned long lo;
    unsigned long cp;
    const char *own;
    int n;

    while (len > 0UL) {
        n = exp_letter(p, len, &cp);
        if (n == 0) {
            exp_plain(f, json, '?');
            n = 1;
        } else if (n == 1) {
            if (!TG_TEXT_IS_MARKER((char)cp)) {
                exp_plain(f, json, cp);
            }
        } else if (cp >= TG_MTPROTO_OWN_EMOJI_CP &&
                   cp < TG_MTPROTO_OWN_EMOJI_CP + TG_MTPROTO_OWN_EMOJI_MAX) {
            own = tg_mtproto_own_emoji((int)(cp - TG_MTPROTO_OWN_EMOJI_CP),
                                       &hi, &lo);
            if (own != 0) {
                fputs(own, f);
            }
        } else {
            fwrite(p, 1, (size_t)n, f);
        }
        p += n;
        len -= (unsigned long)n;
    }
}

static void exp_string(FILE *f, int json, const char *text)
{
    exp_text(f, json, text, (unsigned long)strlen(text));
}

/* A number of 64 bits, sixteen at a time. */
static const char *exp_number(unsigned long hi, unsigned long lo)
{
    static char out[24];
    unsigned long part[4];
    unsigned long rest;
    int at = (int)sizeof(out) - 1;
    int k;

    part[0] = (hi >> 16) & 0xffffUL;
    part[1] = hi & 0xffffUL;
    part[2] = (lo >> 16) & 0xffffUL;
    part[3] = lo & 0xffffUL;
    out[at] = '\0';
    do {
        rest = 0UL;
        for (k = 0; k < 4; ++k) {
            rest = rest << 16 | part[k];
            part[k] = rest / 10UL;
            rest %= 10UL;
        }
        out[--at] = (char)('0' + (int)rest);
    } while ((part[0] | part[1] | part[2] | part[3]) != 0UL && at > 0);
    return out + at;
}

/* ---- The styles of a text ---- */

#define EXP_BOLD 1
#define EXP_ITALIC 2
#define EXP_UNDER 4
#define EXP_STRIKE 8
#define EXP_SPOILER 16
#define EXP_CODE 32
#define EXP_BLOCK 64 /* code of several lines */
#define EXP_LINK 128 /* an address written out */
#define EXP_QUOTE 256

/* Words of one style; href: the address behind them, lang: a block's. */
typedef struct exp_run {
    int bits;
    const char *text;
    unsigned long len;
    const char *href;
    unsigned long href_len;
    const char *lang;
    unsigned long lang_len;
} exp_run;
typedef void (*exp_run_fn)(void *data, const exp_run *run);

/* Where a text's own words end: the addresses of its links follow. */
static unsigned long exp_words(const char *text, unsigned long len)
{
    unsigned long k;

    for (k = 1UL; k + 1UL < len; ++k) {
        if (text[k] == TG_TEXT_MARKER_NOTE && text[k + 1UL] == '[' &&
            text[k - 1UL] == '\n') {
            return k - 1UL;
        }
    }
    return len;
}

/* Address number n ('1'..'9') of that list. */
static const char *exp_address(const char *text, unsigned long at,
                               unsigned long len, char n, unsigned long *out)
{
    unsigned long k;

    *out = 0UL;
    while (at < len && text[at] == '\n') {
        ++at;
        if (at < len && text[at] == TG_TEXT_MARKER_NOTE) {
            ++at;
        }
        for (k = at; k < len && text[k] != '\n'; ++k) {
        }
        if (k - at > 4UL && text[at] == '[' && text[at + 1UL] == n &&
            text[at + 2UL] == ']') {
            *out = k - at - 4UL;
            return text + at + 4UL;
        }
        at = k;
    }
    return 0;
}

static int exp_is_address(const char *p, unsigned long left)
{
    return (left > 8UL && strncmp(p, "https://", 8U) == 0) ||
           (left > 7UL && strncmp(p, "http://", 7U) == 0);
}

/* A run told, the addresses in plain words apart. */
static void exp_tell(exp_run *run, exp_run_fn fn, void *data)
{
    exp_run part = *run;
    unsigned long at = 0UL;
    unsigned long from = 0UL;
    unsigned long n;

    if (run->href == 0 && (run->bits & EXP_CODE) == 0) {
        while (at < run->len) {
            if (!exp_is_address(run->text + at, run->len - at)) {
                ++at;
                continue;
            }
            for (n = 0UL; at + n < run->len &&
                          (unsigned char)run->text[at + n] > ' '; ++n) {
            }
            while (n > 0UL && strchr(".,;:!?)'\"", run->text[at + n - 1UL])) {
                --n;
            }
            if (at > from) {
                part.text = run->text + from;
                part.len = at - from;
                part.bits = run->bits;
                fn(data, &part);
            }
            part.text = run->text + at;
            part.len = n;
            part.bits = run->bits | EXP_LINK;
            fn(data, &part);
            at += n;
            from = at;
        }
    }
    if (run->len > from) {
        part.text = run->text + from;
        part.len = run->len - from;
        part.bits = run->bits;
        fn(data, &part);
    }
}

static int exp_bit(char c)
{
    return c == TG_TEXT_MARKER_BOLD      ? EXP_BOLD
           : c == TG_TEXT_MARKER_ITALIC  ? EXP_ITALIC
           : c == TG_TEXT_MARKER_UNDERLINE ? EXP_UNDER
           : c == TG_TEXT_MARKER_STRIKE  ? EXP_STRIKE
           : c == TG_TEXT_MARKER_SPOILER ? EXP_SPOILER
           : c == TG_TEXT_MARKER_CODE    ? EXP_CODE
           : c == TG_TEXT_MARKER_QUOTE   ? EXP_QUOTE
                                         : 0;
}

static void exp_runs(const char *text, unsigned long len, exp_run_fn fn,
                     void *data)
{
    unsigned long words = exp_words(text, len);
    unsigned long at = 0UL;
    unsigned long k;
    exp_run run;
    int linked = 0;

    memset(&run, 0, sizeof(run));
    run.text = text;
    while (at <= words) {
        if (at < words && !TG_TEXT_IS_MARKER(text[at])) {
            ++at;
            continue;
        }
        run.len = (unsigned long)(text + at - run.text);
        if (run.len > 0UL) {
            exp_tell(&run, fn, data);
        }
        if (at == words) {
            break;
        }
        if (text[at] == TG_TEXT_MARKER_LINK) {
            linked = !linked;
            run.href = 0;
            if (!linked) { /* the words end, and "[1]" with them */
                at += at + 3UL < words && text[at + 1UL] == '[' &&
                              text[at + 3UL] == ']'
                          ? 3UL
                          : 0UL;
            } else {
                for (k = at + 1UL;
                     k < words && text[k] != TG_TEXT_MARKER_LINK; ++k) {
                }
                if (k + 3UL < len && text[k + 1UL] == '[') {
                    run.href = exp_address(text, words, len, text[k + 2UL],
                                           &run.href_len);
                }
            }
        } else if (exp_bit(text[at]) == EXP_CODE &&
                   (run.bits & EXP_CODE) == 0) {
            run.bits |= EXP_CODE;
            for (k = at + 1UL; k < words && text[k] != '\n' &&
                               !TG_TEXT_IS_MARKER(text[k]); ++k) {
            }
            if (k + 1UL < words && text[k] == TG_TEXT_MARKER_NOTE &&
                text[k + 1UL] == '\n') {
                run.lang = text + at + 1UL;
                run.lang_len = k - at - 1UL;
                run.bits |= EXP_BLOCK;
                at = k + 1UL;
            }
            for (k = at + 1UL;
                 k < words && text[k] != TG_TEXT_MARKER_CODE; ++k) {
                run.bits |= text[k] == '\n' ? EXP_BLOCK : 0;
            }
        } else if (exp_bit(text[at]) == EXP_CODE) {
            run.bits &= ~(EXP_CODE | EXP_BLOCK);
            run.lang = 0;
        } else {
            run.bits ^= exp_bit(text[at]);
        }
        ++at;
        run.text = text + at;
    }
}

/* ---- A message, in either form ---- */

static int exp_has_photo(const tg_mtproto_message_text *m)
{
    return m->photo.has_photo && !m->photo_is_link &&
           !m->photo.from_document && !m->document.has_document &&
           m->service_action == 0UL;
}

int export_media(const tg_mtproto_message_text *m)
{
    if (m->service_action != 0UL) {
        return -1;
    }
    if (m->document.has_document) {
        switch (m->document.kind) {
        case TG_MTPROTO_DOC_KIND_GIF:
        case TG_MTPROTO_DOC_KIND_VIDEO:
            return EXPORT_VIDEOS;
        case TG_MTPROTO_DOC_KIND_VOICE:
            return EXPORT_VOICE;
        default:
            return EXPORT_FILES;
        }
    }
    return exp_has_photo(m) ? EXPORT_PHOTOS : -1;
}

static const char *const exp_drawers[EXPORT_KINDS] = {
    "photos", "video_files", "voice_messages", "files"};

/* What a file with no name of its own ends in. */
static const char *exp_ending(const char *mime)
{
    static const char *const known[][2] = {
        {"video/mp4", "mp4"},       {"video/webm", "webm"},
        {"video/quicktime", "mov"}, {"audio/ogg", "ogg"},
        {"audio/mpeg", "mp3"},      {"audio/mp4", "m4a"},
        {"image/webp", "webp"},     {"image/jpeg", "jpg"},
        {"image/png", "png"},       {"image/gif", "gif"},
        {"application/x-tgsticker", "tgs"},
        {"application/pdf", "pdf"}};
    int k;

    for (k = 0; k < (int)(sizeof(known) / sizeof(known[0])); ++k) {
        if (strcmp(mime, known[k][0]) == 0) {
            return known[k][1];
        }
    }
    return "bin";
}

static int exp_safe(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.';
}

void export_file_name(const tg_mtproto_message_text *m, char *out,
                      unsigned long size)
{
    static const char *const kinds[EXPORT_KINDS] = {"photo", "video",
                                                    "voice", "file"};
    char name[EXPORT_FILE_NAME];
    const char *own = m->document.file_name;
    const char *dot;
    const char *p;
    int what = export_media(m);
    int most;
    int n;
    int e;

    out[0] = '\0';
    if (what < 0) {
        return;
    }
    if (what == EXPORT_PHOTOS || own[0] == '\0') {
        sprintf(name, "%s_%lu.%s", kinds[what], m->id & 0xffffffffUL,
                what == EXPORT_PHOTOS ? "jpg"
                                      : exp_ending(m->document.mime));
    } else { /* its number makes it the only one; its ending stays */
        dot = strrchr(own, '.');
        e = dot != 0 && dot != own ? (int)strlen(dot) : 0;
        e = e > 8 ? 0 : e;
        n = sprintf(name, "%lu_", m->id & 0xffffffffUL);
        most = EXPORT_FILE_NAME - 1 - e;
        for (p = own; *p != '\0' && n < most && (e == 0 || p < dot); ++p) {
            if (((unsigned char)*p & 0xc0U) != 0x80U) { /* one a letter */
                name[n++] = exp_safe(*p) ? *p : '_';
            }
        }
        for (; e > 0; --e, ++dot) {
            name[n++] = exp_safe(*dot) ? *dot : '_';
        }
        name[n] = '\0';
    }
    sprintf(out, "%.*s", (int)size - 1, exp_drawers[what]);
    if ((unsigned long)(strlen(out) + strlen(name) + 1U) < size) {
        strcat(out, "/");
        strcat(out, name);
    }
}

/* What the sender wrote, or what the message holds when that is all there
   is to say of it: a place, a contact, a poll. */
static unsigned long exp_said(const tg_mtproto_message_text *m)
{
    unsigned long len = (unsigned long)strlen(m->text);
    unsigned long own = m->added < len ? len - m->added : 0UL;

    if (own == 0UL && export_media(m) < 0 &&
        !(m->photo_only || m->photo.has_photo)) {
        return len;
    }
    return own;
}

static const char *exp_two(int v, char *out)
{
    out[0] = (char)('0' + (v / 10) % 10);
    out[1] = (char)('0' + v % 10);
    out[2] = '\0';
    return out;
}

/* "2026-12-24T10:00:00", on the user's clock. */
static void exp_when(char out[24], unsigned long date)
{
    unsigned long at = tg_gui_session_display_time(date);
    unsigned long s = at % 86400UL;
    char part[5][3];
    int y;
    int mo;
    int d;

    dv_date_of(DV_DAY_OF(at), &y, &mo, &d);
    sprintf(out, "%04d-%s-%sT%s:%s:%s", y % 10000, exp_two(mo, part[0]),
            exp_two(d, part[1]), exp_two((int)(s / 3600UL), part[2]),
            exp_two((int)(s / 60UL % 60UL), part[3]),
            exp_two((int)(s % 60UL), part[4]));
}

static const char *exp_line(const tg_mtproto_message_text *m,
                            const tg_gui_export_names *who)
{
    static char line[512];

    tg_mtproto_service_text(m, who->from[0] != '\0' ? who->from : 0,
                            who->own, who->whom[0] != '\0' ? who->whom : 0,
                            line, sizeof(line));
    return line;
}

/* ---- Pages to read ---- */

static const char exp_css[] =
    "body { margin: 0; background: #eef1f4; color: #1c2126;\n"
    "       font: 15px/1.45 sans-serif; }\n"
    "a { color: #2a72b5; text-decoration: none; }\n"
    "a:hover { text-decoration: underline; }\n"
    ".book { max-width: 640px; margin: 0 auto; background: #fff;\n"
    "        min-height: 100vh; }\n"
    ".top { padding: 16px 24px; border-bottom: 1px solid #dde2e7;\n"
    "       font-size: 19px; font-weight: bold; }\n"
    ".turn { padding: 12px 24px; text-align: center; font-size: 19px; }\n"
    ".turn a { padding: 0 16px; }\n"
    ".m { padding: 7px 24px; }\n"
    ".m:target { background: #fff6d8; }\n"
    ".who { font-weight: bold; color: #35658c; }\n"
    ".when { float: right; font-weight: normal; font-size: 12px;\n"
    "        color: #8b949c; }\n"
    ".said { overflow-wrap: break-word; }\n"
    ".re, .fwd { font-size: 13px; color: #6d7780; padding-left: 9px;\n"
    "            border-left: 3px solid #a9c5dc; margin: 2px 0; }\n"
    ".media { margin: 4px 0; }\n"
    ".media img { max-width: 100%; max-height: 420px; display: block;\n"
    "             border-radius: 6px; }\n"
    ".out { font-size: 13px; color: #8b949c; }\n"
    ".act, .day { padding: 7px 24px; text-align: center; font-size: 13px;\n"
    "             color: #6d7780; }\n"
    ".day { font-weight: bold; }\n"
    "pre { background: #f2f4f6; padding: 8px 10px; margin: 4px 0;\n"
    "      overflow-x: auto; }\n"
    ".hid { background: #c9ced3; color: transparent; cursor: pointer; }\n"
    ".hid:hover { background: none; color: inherit; }\n"
    ".cite { background: #e8f1fa; box-shadow: -3px 0 #4a90d0; }\n";

static void exp_path(char *out, unsigned long size, const char *drawer,
                     const char *name)
{
    unsigned long n = (unsigned long)strlen(drawer);

    sprintf(out, "%.*s", (int)size - 1, drawer);
    if (n > 0UL && n + 1UL < size && drawer[n - 1UL] != ':' &&
        drawer[n - 1UL] != '/') {
        strcat(out, "/");
        ++n;
    }
    if (n + (unsigned long)strlen(name) < size) {
        strcat(out, name);
    }
}

static const char *exp_page_name(int page)
{
    static char name[24];

    if (page <= 1) {
        return "messages.html";
    }
    sprintf(name, "messages%d.html", page % 1000000);
    return name;
}

static int exp_page_open(export_book *b)
{
    char path[EXPORT_PATH + 32];

    ++b->page;
    b->day = 0UL;
    exp_path(path, sizeof(path), b->drawer, exp_page_name(b->page));
    b->f = tg_file_fopen_replace(path, "w");
    if (b->f == 0) {
        b->bad = 1;
        return 0;
    }
    fputs("<!DOCTYPE html>\n<html>\n<head>\n<meta charset=\"utf-8\">\n"
          "<meta name=\"viewport\" content=\"width=device-width\">\n"
          "<title>", b->f);
    exp_string(b->f, 0, b->chat.title);
    fputs("</title>\n<link rel=\"stylesheet\" href=\"css/style.css\">\n"
          "</head>\n<body>\n<div class=\"book\">\n<div class=\"top\">",
          b->f);
    exp_string(b->f, 0, b->chat.title);
    fputs("</div>\n", b->f);
    if (b->page > 1) {
        fprintf(b->f, "<div class=\"turn\"><a href=\"%s\">&larr;</a></div>\n",
                exp_page_name(b->page - 1));
    }
    return 1;
}

static void exp_page_close(export_book *b, int more)
{
    if (b->f == 0) {
        return;
    }
    if (more) {
        fprintf(b->f, "<div class=\"turn\"><a href=\"%s\">&rarr;</a></div>\n",
                exp_page_name(b->page + 1));
    }
    fputs("</div>\n</body>\n</html>\n", b->f);
    b->bad |= ferror(b->f) != 0;
    b->bad |= fclose(b->f) != 0;
    b->f = 0;
}

static const char *const exp_tags[6] = {"b", "i", "u", "s", 0, "code"};

static void exp_html_run(void *data, const exp_run *run)
{
    FILE *f = ((export_book *)data)->f;
    int block = (run->bits & EXP_BLOCK) != 0;
    int k;

    if ((run->bits & EXP_QUOTE) != 0) {
        fputs("<span class=\"cite\">", f);
    }
    if (run->href != 0 || (run->bits & EXP_LINK) != 0) {
        fputs("<a href=\"", f);
        if (run->href == 0) {
            exp_text(f, 0, run->text, run->len);
        } else if (exp_is_address(run->href, run->href_len) ||
                   (run->href_len > 5UL &&
                    strncmp(run->href, "tg://", 5U) == 0) ||
                   (run->href_len > 7UL &&
                    strncmp(run->href, "mailto:", 7U) == 0)) {
            exp_text(f, 0, run->href, run->href_len);
        } else { /* nothing that a page could run */
            fputc('#', f);
        }
        fputs("\">", f);
    }
    if (block) {
        fputs("<pre>", f);
    }
    if ((run->bits & EXP_SPOILER) != 0) {
        fputs("<span class=\"hid\">", f);
    }
    for (k = 0; k < 6 && !block; ++k) {
        if ((run->bits & 1 << k) != 0 && exp_tags[k] != 0) {
            fprintf(f, "<%s>", exp_tags[k]);
        }
    }
    exp_text(f, 0, run->text, run->len);
    for (k = 5; k >= 0 && !block; --k) {
        if ((run->bits & 1 << k) != 0 && exp_tags[k] != 0) {
            fprintf(f, "</%s>", exp_tags[k]);
        }
    }
    if ((run->bits & EXP_SPOILER) != 0) {
        fputs("</span>", f);
    }
    if (block) {
        fputs("</pre>", f);
    }
    if (run->href != 0 || (run->bits & EXP_LINK) != 0) {
        fputs("</a>", f);
    }
    if ((run->bits & EXP_QUOTE) != 0) {
        fputs("</span>", f);
    }
}

/* A link to a message written before, in whichever page it is. */
static void exp_html_reply(export_book *b, const tg_mtproto_message_text *m)
{
    int page = b->page < EXPORT_PAGES ? b->page : EXPORT_PAGES;

    while (page > 1 && b->first[page - 1] > m->reply_to_msg_id) {
        --page;
    }
    fputs("<div class=\"re\">", b->f);
    if (m->reply_to_msg_id != 0UL && b->first[0] <= m->reply_to_msg_id) {
        fprintf(b->f, "<a href=\"%s#message%lu\">",
                page == b->page ? "" : exp_page_name(page),
                m->reply_to_msg_id);
        exp_string(b->f, 0, TG_STR_U8(MSG_S_EXPORT_REPLY));
        fputs("</a>", b->f);
    } else {
        exp_string(b->f, 0, TG_STR_U8(MSG_S_EXPORT_REPLY));
    }
    if (m->reply_quote[0] != '\0') {
        fputs("<br>", b->f);
        exp_string(b->f, 0, m->reply_quote);
    }
    fputs("</div>\n", b->f);
}

static void exp_html_media(export_book *b, const tg_mtproto_message_text *m,
                           const char *file)
{
    const tg_mtproto_document_meta *d = &m->document;
    int what = export_media(m);
    const char *name = d->file_name;

    if (what < 0) {
        return;
    }
    if (name[0] == '\0' || what == EXPORT_PHOTOS) {
        name = what == EXPORT_PHOTOS   ? TG_STR_U8(MSG_W_BTN_PHOTO)
               : what == EXPORT_VIDEOS ? TG_STR_U8(MSG_S_W_VIDEO)
               : what == EXPORT_VOICE  ? TG_STR_U8(MSG_S_W_VOICE)
               : d->kind == TG_MTPROTO_DOC_KIND_STICKER
                   ? TG_STR_U8(MSG_S_W_STICKER)
                   : TG_STR_U8(MSG_S_W_FILE);
    }
    fputs("<div class=\"media\">", b->f);
    if (file == 0 || file[0] == '\0') {
        fputs("<span class=\"out\">", b->f);
        exp_string(b->f, 0, name);
        fputs(" (", b->f);
        exp_string(b->f, 0, TG_STR_U8(MSG_S_EXPORT_LEFT_OUT));
        fputs(")</span>", b->f);
    } else {
        fprintf(b->f, "<a href=\"%s\">", file);
        if (what == EXPORT_PHOTOS || strcmp(d->mime, "image/webp") == 0) {
            fprintf(b->f, "<img src=\"%s\" alt=\"", file);
            exp_string(b->f, 0, name);
            fputs("\" loading=\"lazy\">", b->f);
        } else {
            exp_string(b->f, 0, name);
        }
        fputs("</a>", b->f);
    }
    if (d->has_document && d->duration > 0UL) {
        fprintf(b->f, " <span class=\"out\">%lu:%02lu</span>",
                d->duration / 60UL, d->duration % 60UL);
    }
    if (d->has_document && d->alt[0] != '\0') {
        fputc(' ', b->f);
        exp_string(b->f, 0, d->alt);
    }
    fputs("</div>\n", b->f);
}

static void exp_html_message(export_book *b, const tg_mtproto_message_text *m,
                             const tg_gui_export_names *who,
                             const char *file)
{
    char when[24];
    unsigned long day = tg_gui_session_display_time(m->date) / 86400UL;
    unsigned long said;

    exp_when(when, m->date);
    if (day != b->day) {
        fprintf(b->f, "<div class=\"day\">%.2s.%.2s.%.4s</div>\n", when + 8,
                when + 5, when);
        b->day = day;
    }
    if (m->service_action != 0UL) {
        fprintf(b->f, "<div class=\"act\" id=\"message%lu\">", m->id);
        exp_string(b->f, 0, exp_line(m, who));
        fputs("</div>\n", b->f);
        return;
    }
    fprintf(b->f, "<div class=\"m\" id=\"message%lu\">\n<div class=\"who\">"
                  "<span class=\"when\">",
            m->id);
    if (m->edited) {
        exp_string(b->f, 0, TG_STR_U8(MSG_S_EDITED));
        fputc(' ', b->f);
    }
    fprintf(b->f, "%.5s</span>", when + 11);
    exp_string(b->f, 0, who->from[0] != '\0' ? who->from
                        : who->own            ? TG_STR_U8(MSG_S_YOU)
                                              : "?");
    fputs("</div>\n", b->f);
    if (m->is_forward) {
        static char line[TG_GUI_EXPORT_NAME + 64];

        tg_locale_format(line, sizeof(line),
                         TG_STR_U8(MSG_S_FORWARDED_FROM), who->first);
        fputs("<div class=\"fwd\">", b->f);
        exp_string(b->f, 0, who->first[0] != '\0'
                                ? line
                                : TG_STR_U8(MSG_S_FORWARDED));
        fputs("</div>\n", b->f);
    }
    if (m->has_reply) {
        exp_html_reply(b, m);
    }
    exp_html_media(b, m, file);
    said = exp_said(m);
    if (said > 0UL) {
        fputs("<div class=\"said\">", b->f);
        exp_runs(m->text, said, exp_html_run, b);
        fputs("</div>\n", b->f);
    }
    fputs("</div>\n", b->f);
}

/* ---- For programs, with the names Telegram Desktop gives the fields ---- */

static void exp_field(export_book *b, const char *name)
{
    fprintf(b->f, ",\n   \"%s\": ", name);
}

static void exp_field_text(export_book *b, const char *name,
                           const char *text)
{
    exp_field(b, name);
    fputc('"', b->f);
    exp_string(b->f, 1, text);
    fputc('"', b->f);
}

static void exp_field_number(export_book *b, const char *name,
                             unsigned long v)
{
    exp_field(b, name);
    fprintf(b->f, "%lu", v);
}

static void exp_field_peer(export_book *b, const char *name,
                           unsigned long constructor, unsigned long hi,
                           unsigned long lo)
{
    exp_field(b, name);
    fprintf(b->f, "\"%s%s\"",
            constructor == TG_MTPROTO_PEER_USER_CONSTRUCTOR   ? "user"
            : constructor == TG_MTPROTO_PEER_CHAT_CONSTRUCTOR ? "chat"
                                                              : "channel",
            exp_number(hi, lo));
}

typedef struct exp_list {
    FILE *f;
    int entities; /* every run as an object; else the plain ones as text */
    int count;
    int styled;
} exp_list;

static const char *exp_type(const exp_run *run)
{
    return run->href != 0                    ? "text_link"
           : (run->bits & EXP_LINK) != 0     ? "link"
           : (run->bits & EXP_BLOCK) != 0    ? "pre"
           : (run->bits & EXP_CODE) != 0     ? "code"
           : (run->bits & EXP_SPOILER) != 0  ? "spoiler"
           : (run->bits & EXP_BOLD) != 0     ? "bold"
           : (run->bits & EXP_ITALIC) != 0   ? "italic"
           : (run->bits & EXP_UNDER) != 0    ? "underline"
           : (run->bits & EXP_STRIKE) != 0   ? "strikethrough"
           : (run->bits & EXP_QUOTE) != 0    ? "blockquote"
                                             : "plain";
}

static void exp_json_count(void *data, const exp_run *run)
{
    exp_list *l = (exp_list *)data;

    ++l->count;
    l->styled |= run->href != 0 || run->bits != 0;
}

static void exp_json_run(void *data, const exp_run *run)
{
    exp_list *l = (exp_list *)data;
    int plain = run->href == 0 && run->bits == 0;

    fputs(l->count++ > 0 ? ",\n    " : "\n    ", l->f);
    if (!plain || l->entities) {
        fprintf(l->f, "{ \"type\": \"%s\", \"text\": ", exp_type(run));
    }
    fputc('"', l->f);
    exp_text(l->f, 1, run->text, run->len);
    fputc('"', l->f);
    if (plain && !l->entities) {
        return;
    }
    if (run->href != 0) {
        fputs(", \"href\": \"", l->f);
        exp_text(l->f, 1, run->href, run->href_len);
        fputc('"', l->f);
    } else if ((run->bits & EXP_BLOCK) != 0) {
        fputs(", \"language\": \"", l->f);
        if (run->lang != 0) {
            exp_text(l->f, 1, run->lang, run->lang_len);
        }
        fputc('"', l->f);
    }
    fputs(" }", l->f);
}

static void exp_json_text(export_book *b, const char *text,
                          unsigned long len)
{
    exp_list l;

    memset(&l, 0, sizeof(l));
    l.f = b->f;
    exp_runs(text, len, exp_json_count, &l);
    exp_field(b, "text");
    if (!l.styled) {
        fputc('"', b->f);
        exp_text(b->f, 1, text, len);
        fputc('"', b->f);
    } else {
        fputc('[', b->f);
        l.count = 0;
        exp_runs(text, len, exp_json_run, &l);
        fputs("\n   ]", b->f);
    }
    exp_field(b, "text_entities");
    fputc('[', b->f);
    l.count = 0;
    l.entities = 1;
    exp_runs(text, len, exp_json_run, &l);
    fputs(l.count > 0 ? "\n   ]" : "]", b->f);
}

static void exp_json_media(export_book *b, const tg_mtproto_message_text *m,
                           const char *file)
{
    static const char out[] = "(File not included. "
                              "Change data exporting settings to download.)";
    static const char *const kinds[6] = {
        0, "sticker", "animation", "video_file", "voice_message",
        "audio_file"};
    const tg_mtproto_document_meta *d = &m->document;
    const tg_mtproto_photo_meta *p = &m->photo;
    int what = export_media(m);
    int best;

    if (what < 0) {
        return;
    }
    exp_field_text(b, what == EXPORT_PHOTOS ? "photo" : "file",
                   file != 0 && file[0] != '\0' ? file : out);
    if (what == EXPORT_PHOTOS) {
        best = tg_gui_session_photo_largest(p);
        exp_field_number(b, "photo_file_size",
                         best < 0 ? p->size : p->variants[best].size);
        exp_field_number(b, "width",
                         best < 0 ? p->width : p->variants[best].width);
        exp_field_number(b, "height",
                         best < 0 ? p->height : p->variants[best].height);
        return;
    }
    if (d->file_name[0] != '\0') {
        exp_field_text(b, "file_name", d->file_name);
    }
    exp_field(b, "file_size");
    fputs(exp_number(d->size_hi, d->size_lo), b->f);
    if (d->kind < 6 && kinds[d->kind] != 0) {
        exp_field_text(b, "media_type", kinds[d->kind]);
    }
    if (d->alt[0] != '\0') {
        exp_field_text(b, "sticker_emoji", d->alt);
    }
    exp_field_text(b, "mime_type", d->mime);
    if (d->duration > 0UL) {
        exp_field_number(b, "duration_seconds", d->duration);
    }
    if (d->width > 0UL && d->height > 0UL) {
        exp_field_number(b, "width", d->width);
        exp_field_number(b, "height", d->height);
    }
}

static void exp_json_poll(export_book *b, const tg_mtproto_poll *p)
{
    int k;

    exp_field(b, "poll");
    fputs("{\n    \"question\": \"", b->f);
    exp_string(b->f, 1, p->question);
    fprintf(b->f, "\",\n    \"closed\": %s,\n    \"total_voters\": %lu,\n"
                  "    \"answers\": [",
            p->closed ? "true" : "false", p->total_voters);
    for (k = 0; k < p->answer_count && k < TG_MTPROTO_POLL_ANSWERS_MAX;
         ++k) {
        fputs(k > 0 ? ",\n     { \"text\": \"" : "\n     { \"text\": \"",
              b->f);
        exp_string(b->f, 1, p->answers[k].text);
        fprintf(b->f, "\", \"voters\": %lu, \"chosen\": %s }",
                p->answers[k].voters,
                p->answers[k].chosen ? "true" : "false");
    }
    fputs("\n    ]\n   }", b->f);
}

/* The names of the actions, their constructors from the schema:
   messageActionChatCreate#bd47cbad messageActionChatEditTitle#b5a1ce5a
   messageActionChatEditPhoto#7fcb13a8 messageActionChatDeletePhoto#95e3fbef
   messageActionChatAddUser#15cefd00 messageActionChatDeleteUser#a43f30cc
   messageActionChatJoinedByLink#31224c3 messageActionChannelCreate#95d2ac92
   messageActionChatMigrateTo#e1037f92 messageActionChannelMigrateFrom
   #ea3948e9 messageActionPinMessage#94bd38ed messageActionHistoryClear
   #9fbab604 messageActionPhoneCall#80e11a7f messageActionScreenshotTaken
   #4792929b messageActionContactSignUp#f3f25f76 messageActionGroupCall
   #7a0d7f42 messageActionSetMessagesTTL#3c134d7b
   messageActionChatJoinedByRequest#ebbca3cb messageActionTopicCreate
   #d999256 messageActionTopicEdit#c0944820 */
static const char *exp_action(unsigned long c)
{
    switch (c) {
    case 0xbd47cbadUL: return "create_group";
    case 0xb5a1ce5aUL: return "edit_group_title";
    case 0x7fcb13a8UL: return "edit_group_photo";
    case 0x95e3fbefUL: return "delete_group_photo";
    case 0x15cefd00UL: return "invite_members";
    case 0xa43f30ccUL: return "remove_members";
    case 0x031224c3UL: return "join_group_by_link";
    case 0x95d2ac92UL: return "create_channel";
    case 0xe1037f92UL: return "migrate_to_supergroup";
    case 0xea3948e9UL: return "migrate_from_group";
    case 0x94bd38edUL: return "pin_message";
    case 0x9fbab604UL: return "clear_history";
    case 0x80e11a7fUL: return "phone_call";
    case 0x4792929bUL: return "take_screenshot";
    case 0xf3f25f76UL: return "joined_telegram";
    case 0x7a0d7f42UL: return "group_call";
    case 0x3c134d7bUL: return "set_messages_ttl";
    case 0xebbca3cbUL: return "join_group_by_request";
    case 0x0d999256UL: return "topic_created";
    case 0xc0944820UL: return "topic_edit";
    default: return "service";
    }
}

static void exp_json_message(export_book *b, const tg_mtproto_message_text *m,
                             const tg_gui_export_names *who,
                             const char *file)
{
    int service = m->service_action != 0UL;
    const tg_mtproto_poll *poll =
        m->poll_id_hi != 0UL || m->poll_id_lo != 0UL
            ? tg_mtproto_poll_find(m->poll_id_hi, m->poll_id_lo)
            : 0;
    const char *line;
    char when[24];

    exp_when(when, m->date);
    fprintf(b->f, "%s\n  {\n   \"id\": %lu,\n   \"type\": \"%s\",\n"
                  "   \"date\": \"%s\",\n   \"date_unixtime\": \"%lu\"",
            b->count > 0UL ? "," : "", m->id,
            service ? "service" : "message", when, m->date);
    exp_field_text(b, service ? "actor" : "from", who->from);
    if (who->constructor != 0UL) {
        exp_field_peer(b, service ? "actor_id" : "from_id", who->constructor,
                       who->id_hi, who->id_lo);
    }
    if (service) {
        exp_field_text(b, "action", exp_action(m->service_action));
        if (who->whom[0] != '\0') {
            exp_field(b, "members");
            fputs("[ \"", b->f);
            exp_string(b->f, 1, who->whom);
            fputs("\" ]", b->f);
        }
        if (m->has_reply && m->reply_to_msg_id != 0UL) {
            exp_field_number(b, "message_id", m->reply_to_msg_id);
        }
        line = exp_line(m, who);
        exp_json_text(b, line, (unsigned long)strlen(line));
        fputs("\n  }", b->f);
        return;
    }
    if (m->is_forward) {
        exp_field_text(b, "forwarded_from", who->first);
        if (m->fwd_constructor != 0UL) {
            exp_field_peer(b, "forwarded_from_id", m->fwd_constructor,
                           m->fwd_id_hi, m->fwd_id_lo);
        }
    }
    if (m->has_reply && m->reply_to_msg_id != 0UL) {
        exp_field_number(b, "reply_to_message_id", m->reply_to_msg_id);
    }
    exp_json_media(b, m, file);
    if (poll != 0) {
        exp_json_poll(b, poll);
    }
    exp_json_text(b, m->text, poll != 0 ? 0UL : exp_said(m));
    fputs("\n  }", b->f);
}

/* ---- The book ---- */

int export_book_open(export_book *b, const tg_gui_export_chat *chat,
                     const char *drawer, int json)
{
    static const char *const types[6][2] = {
        {"saved_messages", "saved_messages"},
        {"personal_chat", "personal_chat"},
        {"bot_chat", "bot_chat"},
        {"private_group", "private_group"},
        {"private_supergroup", "public_supergroup"},
        {"private_channel", "public_channel"}};
    char path[EXPORT_PATH + 32];
    FILE *f;

    memset(b, 0, sizeof(*b));
    b->chat = *chat;
    b->json = json;
    sprintf(b->drawer, "%.*s", EXPORT_PATH - 1, drawer);
    if (!json) {
        exp_path(path, sizeof(path), drawer, "css");
        (void)mkdir(path, 0777);
        exp_path(path, sizeof(path), drawer, "css/style.css");
        f = tg_file_fopen_replace(path, "w");
        if (f == 0) {
            return 1;
        }
        fputs(exp_css, f);
        if (ferror(f) | fclose(f)) {
            return 1;
        }
        return !exp_page_open(b);
    }
    exp_path(path, sizeof(path), drawer, "result.json");
    b->f = tg_file_fopen_replace(path, "w");
    if (b->f == 0) {
        return 1;
    }
    fputs("{\n \"name\": \"", b->f);
    exp_string(b->f, 1, chat->title);
    fprintf(b->f, "\",\n \"type\": \"%s\",\n \"id\": %s,\n \"messages\": [",
            types[chat->kind][chat->open != 0],
            exp_number(chat->id_hi, chat->id_lo));
    return ferror(b->f) != 0;
}

void export_book_message(export_book *b, const tg_mtproto_message_text *m,
                         const tg_gui_export_names *who, const char *file)
{
    if (b->f == 0) {
        return;
    }
    if (b->json) {
        exp_json_message(b, m, who, file);
    } else {
        if (b->count > 0UL && b->count % EXPORT_PAGE == 0UL) {
            exp_page_close(b, 1);
            if (!exp_page_open(b)) {
                return;
            }
        }
        if (b->count % EXPORT_PAGE == 0UL && b->page <= EXPORT_PAGES) {
            b->first[b->page - 1] = m->id;
        }
        exp_html_message(b, m, who, file);
    }
    ++b->count;
    b->bad |= ferror(b->f) != 0;
}

int export_book_close(export_book *b)
{
    if (b->f == 0) {
        return b->bad;
    }
    if (b->json) {
        fputs(b->count > 0UL ? "\n ]\n}\n" : "]\n}\n", b->f);
        b->bad |= ferror(b->f) != 0;
        b->bad |= fclose(b->f) != 0;
        b->f = 0;
    } else {
        exp_page_close(b, 0);
    }
    return b->bad;
}

/* ---- The work, a step at a time ---- */

#define EXP_TRIES 12  /* questions with no answer, one after the other */
#define EXP_WAIT 5UL  /* seconds between them */
/* messages in a page of the server, as the session asks for them */
#define EXP_ASKED (TG_MTPROTO_MESSAGE_TEXT_LIST_MAX < 50U ? 32UL : 50UL)
#define EXP_HUGE (512UL * 1048576UL) /* more than a transfer takes */

static struct {
    int on;
    int moves;
    export_want want;
    export_book book;
    char drawer[EXPORT_PATH];
    tg_mtproto_message_text_list *list;
    tg_gui_export_names *names;
    int at;              /* the message of the list to write next, -1 none */
    unsigned long after; /* the page at hand came after this one */
    unsigned long latest; /* the last message written */
    unsigned long from;  /* the first one's date */
    unsigned long now;   /* the latest one's */
    unsigned long wait;  /* no question before this moment */
    int tries;
    int skips;
    int renewed; /* the page was read again for this message's file */
    int made;    /* the drawers made, a bit each */
    char file[64];
} exp_job;

int export_on(void)
{
    return exp_job.on;
}

int export_moves(void)
{
    return exp_job.on && exp_job.moves;
}

unsigned long export_count(void)
{
    return exp_job.book.count;
}

const char *export_drawer(void)
{
    return exp_job.drawer;
}

int export_percent(void)
{
    unsigned long end = exp_job.want.until != 0UL
                            ? exp_job.want.until
                            : tg_gui_session_server_time();
    unsigned long all;
    unsigned long done;

    if (exp_job.from == 0UL || end <= exp_job.from ||
        exp_job.now <= exp_job.from) {
        return 0;
    }
    all = end - exp_job.from;
    done = exp_job.now - exp_job.from;
    return done >= all ? 100 : (int)(done / (all / 100UL + 1UL));
}

int export_begin(const tg_gui_export_chat *chat, const export_want *want,
                 const char *in)
{
    char name[40];
    char day[24];
    int k;

    (void)export_end();
    memset(&exp_job, 0, sizeof(exp_job));
    if (strlen(in) + 32U > sizeof(exp_job.drawer)) {
        return 1; /* no room for what goes in it */
    }
    exp_when(day, tg_gui_session_server_time());
    for (k = 0; k < 100; ++k) {
        sprintf(name, k == 0 ? "ChatExport_%.10s" : "ChatExport_%.10s_%d",
                day, k);
        exp_path(exp_job.drawer, sizeof(exp_job.drawer), in, name);
        if (mkdir(exp_job.drawer, 0777) == 0) {
            break;
        }
    }
    if (k == 100) {
        return 1;
    }
    exp_job.list = (tg_mtproto_message_text_list *)malloc(
        sizeof(*exp_job.list));
    exp_job.names = (tg_gui_export_names *)malloc(
        TG_MTPROTO_MESSAGE_TEXT_LIST_MAX * sizeof(*exp_job.names));
    exp_job.want = *want;
    exp_job.at = -1;
    if (exp_job.list == 0 || exp_job.names == 0 ||
        export_book_open(&exp_job.book, chat, exp_job.drawer, want->json) !=
            0) {
        k = exp_job.list == 0 || exp_job.names == 0 ? 2 : 1;
        (void)export_end();
        return k;
    }
    exp_job.on = 1;
    return 0;
}

int export_end(void)
{
    (void)export_book_close(&exp_job.book);
    free(exp_job.list);
    free(exp_job.names);
    exp_job.list = 0;
    exp_job.names = 0;
    exp_job.on = 0;
    exp_job.moves = 0;
    return exp_job.book.bad;
}

void export_file_again(void)
{
    exp_job.moves = 0;
}

/* How long Telegram asks to wait, 0 = it said something else. */
unsigned long export_flood(const char *why)
{
    const char *p = strstr(why, "FLOOD_WAIT_");
    unsigned long v = 0UL;

    for (p = p != 0 ? p + 11 : ""; *p >= '0' && *p <= '9' && v < 100000UL;
         ++p) {
        v = v * 10UL + (unsigned long)(*p - '0');
    }
    return v;
}

/* A page read. The list has the newest first: written from its end. */
static int exp_page(unsigned long now, FILE *stream)
{
    char why[64];
    unsigned long wait;
    int rc;

    rc = tg_gui_session_export_page(
        &exp_job.book.chat, exp_job.after,
        exp_job.after == 0UL ? exp_job.want.since : 0UL, exp_job.list,
        exp_job.names, why, sizeof(why), stream);
    if (rc != 0) {
        wait = rc == 1 ? export_flood(why) : 0UL;
        if (rc == 1 && wait == 0UL) {
            return EXPORT_CUT;
        }
        exp_job.tries = wait != 0UL ? exp_job.tries : exp_job.tries + 1;
        exp_job.wait = now + (wait != 0UL ? wait + 1UL : EXP_WAIT);
        return exp_job.tries > EXP_TRIES ? EXPORT_CUT : EXPORT_RUNS;
    }
    exp_job.tries = 0;
    exp_job.at = (int)exp_job.list->count - 1;
    /* what came again is written already; a date's page may begin early */
    while (exp_job.at >= 0 &&
           (exp_job.list->messages[exp_job.at].id <= exp_job.latest ||
            exp_job.list->messages[exp_job.at].date < exp_job.want.since)) {
        --exp_job.at;
    }
    if (exp_job.at < 0 && exp_job.list->page_count >= EXP_ASKED &&
        exp_job.after != 0UL && ++exp_job.skips < EXP_TRIES) {
        /* a whole page that could not be read: over it */
        exp_job.after += EXP_ASKED << exp_job.skips;
        return EXPORT_RUNS;
    }
    return exp_job.at < 0 ? EXPORT_DONE : EXPORT_RUNS;
}

/* Whether a message's file is one of those wanted. */
static int exp_wanted(const tg_mtproto_message_text *m)
{
    int what = export_media(m);
    int best;
    unsigned long size;

    if (what < 0 || !exp_job.want.media[what] || m->photo_timed ||
        (m->flags & (1UL << 26)) != 0UL) { /* noforwards */
        return 0;
    }
    if (what == EXPORT_PHOTOS) {
        best = tg_gui_session_photo_largest(&m->photo);
        size = best < 0 ? m->photo.size : m->photo.variants[best].size;
    } else {
        size = m->document.size_hi != 0UL ? EXP_HUGE : m->document.size_lo;
    }
    return size < EXP_HUGE &&
           (exp_job.want.most == 0UL || size <= exp_job.want.most);
}

/* The message at hand written, with its file or without. */
static void exp_write(const char *file)
{
    const tg_mtproto_message_text *m = &exp_job.list->messages[exp_job.at];

    export_book_message(&exp_job.book, m, &exp_job.names[exp_job.at], file);
    exp_job.from = exp_job.from == 0UL ? m->date : exp_job.from;
    exp_job.now = m->date;
    exp_job.latest = m->id;
    exp_job.renewed = 0;
    exp_job.skips = 0;
    if (--exp_job.at < 0) {
        exp_job.after = exp_job.latest;
    }
}

int export_step(unsigned long now, FILE *stream)
{
    const tg_mtproto_message_text *m;
    char path[EXPORT_PATH + 64];
    int bit;
    int rc;

    if (!exp_job.on) {
        return EXPORT_IDLE;
    }
    if (exp_job.moves) {
        return EXPORT_MOVES;
    }
    if (exp_job.book.bad) {
        return EXPORT_FAILED;
    }
    if (exp_job.wait != 0UL && now < exp_job.wait &&
        exp_job.wait - now < 100001UL) {
        return EXPORT_RUNS;
    }
    exp_job.wait = 0UL;
    if (exp_job.at < 0) {
        return exp_page(now, stream);
    }
    while (exp_job.at >= 0) {
        m = &exp_job.list->messages[exp_job.at];
        if (exp_job.want.until != 0UL && m->date >= exp_job.want.until) {
            return EXPORT_DONE;
        }
        if (!exp_wanted(m)) {
            exp_write("");
            continue;
        }
        if (tg_gui_session_transfer_busy() != 0) {
            return EXPORT_RUNS; /* after the user's own */
        }
        bit = 1 << export_media(m);
        if ((exp_job.made & bit) == 0) {
            exp_path(path, sizeof(path), exp_job.drawer,
                     exp_drawers[export_media(m)]);
            (void)mkdir(path, 0777);
            exp_job.made |= bit;
        }
        export_file_name(m, exp_job.file, sizeof(exp_job.file));
        exp_path(path, sizeof(path), exp_job.drawer, exp_job.file);
        rc = tg_gui_session_export_file(
            m->document.has_document ? 0 : &m->photo,
            m->document.has_document ? &m->document : 0, path, stream);
        if (rc == 0) {
            exp_job.moves = 1;
            return EXPORT_MOVES;
        }
        if (rc == 3) {
            return EXPORT_FAILED;
        }
        exp_write("");
    }
    return EXPORT_RUNS;
}

void export_file_over(int rc, const char *why)
{
    unsigned long wait;

    if (!export_moves()) {
        return;
    }
    exp_job.moves = 0;
    if (rc == 0) {
        exp_write(exp_job.file);
        return;
    }
    if (rc == 3) { /* the volume is full */
        exp_job.book.bad = 1;
        return;
    }
    wait = export_flood(why);
    if (wait != 0UL) { /* the same file again, later */
        exp_job.wait = (unsigned long)time(0) + wait + 1UL;
    } else if (strstr(why, "FILE_REFERENCE") != 0 && !exp_job.renewed) {
        exp_job.renewed = 1;
        exp_job.at = -1; /* the page again, for a new one */
    } else {
        exp_write("");
    }
}
