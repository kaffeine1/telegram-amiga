/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Amigram's texts in the user's language (tg_locale.h): locale.library's
   catalog on the Amiga, a catalog file read by hand on the host. */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tg_locale.h"
#include "tg_charset.h"
#include "tg_version.h"

#if defined(__amigaos3__) || defined(__amigaos4__) || defined(__MORPHOS__) || \
    defined(__AROS__)
#define TG_LOCALE_AMIGA 1
#endif

/* A catalog read by hand: the host's way for the self-tests, and the
   Amiga's when locale.library does not find the catalog in the program's
   drawer (AmigaOS 3.2's locale.library 47 looks in LOCALE:Catalogs only:
   on a Vampire the window stayed English with Catalogs/italiano/ beside
   the program, where AmigaOS 4 and MorphOS find it). The table is made
   when a catalog is read, so a system without one spends nothing. */
#define TG_LOCALE_TEXTS_MAX (TG_STRINGS_ID_MAX + 1)

static unsigned char *tg_locale_data = 0;
static const char **tg_locale_texts = 0;
static char tg_locale_lang[32];
/* The code set the catalog read by hand names in its CSET chunk (an IANA
   MIBenum, 4 = Latin-1), 0 when it names none. */
static unsigned long tg_locale_hand_codeset = 0UL;
/* Its version from the FVER chunk (tg_locale_version_of), 0 for none. */
static unsigned long tg_locale_hand_version = 0UL;

static unsigned long tg_locale_be32(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

/* "0.8", or a catalog's "$VER: amigram.catalog 0.8 (08.12.2026)", as
   version * 65536 + revision, so that 0.7 < 0.8 < 0.10 < 1.0; 0 when it
   holds no number. */
static unsigned long tg_locale_version_of(const char *s)
{
    unsigned long v = 0UL;
    unsigned long r = 0UL;

    if (s == 0) {
        return 0UL;
    }
    if (strncmp(s, "$VER:", 5U) == 0) {
        s += 5;
        while (*s == ' ') {
            ++s;
        }
        while (*s != '\0' && *s != ' ') {
            ++s; /* the catalog's name */
        }
        while (*s == ' ') {
            ++s;
        }
    }
    if (*s < '0' || *s > '9') {
        return 0UL;
    }
    while (*s >= '0' && *s <= '9' && v < 65535UL) {
        v = v * 10UL + (unsigned long)(*s++ - '0');
    }
    if (*s == '.') {
        ++s;
        while (*s >= '0' && *s <= '9' && r < 65535UL) {
            r = r * 10UL + (unsigned long)(*s++ - '0');
        }
    }
    return (v << 16) | (r & 0xFFFFUL);
}

/* An older catalog than the program, from locale.library, gives way to
   the one in the program's drawer when that one is newer and in the same
   language. locale.library takes any amigram.catalog: a copy left in
   LOCALE:Catalogs by an older install, or the old catalog it still holds
   in memory after an update without a reboot, stood before the new one,
   and the texts added since stayed English ("Folder: All chats" in an
   Italian window, seen on a 0.8 with the 0.7 catalog). */
#if defined(TG_LOCALE_AMIGA) || !defined(TG_NO_SELFTEST)
static int tg_locale_prefer_hand(unsigned long have, const char *have_lang,
                                 unsigned long hand, const char *hand_lang)
{
    char a[48];
    char b[48];

    if (have >= tg_locale_version_of(TG_CATALOG_VERSION) || hand <= have) {
        return 0;
    }
    tg_locale_fold(have_lang != 0 ? have_lang : "", a, sizeof(a));
    tg_locale_fold(hand_lang != 0 ? hand_lang : "", b, sizeof(b));
    return a[0] != '\0' && strcmp(a, b) == 0;
}
#endif

static void tg_locale_hand_free(void)
{
    tg_locale_hand_codeset = 0UL;
    tg_locale_hand_version = 0UL;
    free((void *)tg_locale_texts);
    tg_locale_texts = 0;
    free(tg_locale_data);
    tg_locale_data = 0;
}

/* Reads the IFF CTLG at path into the table; 0 = read. */
static int tg_locale_load(const char *path)
{
    FILE *f = fopen(path, "rb");
    long size;
    unsigned long end;
    unsigned long i;

    if (f == 0) {
        return 2;
    }
    if (fseek(f, 0L, SEEK_END) != 0 || (size = ftell(f)) < 12L ||
        size > 1048576L || fseek(f, 0L, SEEK_SET) != 0) {
        fclose(f);
        return 2;
    }
    tg_locale_data = (unsigned char *)malloc((size_t)size + 1U);
    tg_locale_texts = (const char **)calloc((size_t)TG_LOCALE_TEXTS_MAX,
                                            sizeof(const char *));
    if (tg_locale_data == 0 || tg_locale_texts == 0 ||
        fread(tg_locale_data, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        tg_locale_hand_free();
        return 2;
    }
    fclose(f);
    tg_locale_data[size] = 0;
    if (memcmp(tg_locale_data, "FORM", 4U) != 0 ||
        memcmp(tg_locale_data + 8, "CTLG", 4U) != 0) {
        tg_locale_hand_free();
        return 2;
    }
    end = 8UL + tg_locale_be32(tg_locale_data + 4);
    if (end > (unsigned long)size) {
        end = (unsigned long)size;
    }
    i = 12UL;
    while (i + 8UL <= end) {
        unsigned long len = tg_locale_be32(tg_locale_data + i + 4);
        const unsigned char *body = tg_locale_data + i + 8;

        if (i + 8UL + len > end) {
            break;
        }
        if (memcmp(tg_locale_data + i, "CSET", 4U) == 0 && len >= 4UL) {
            tg_locale_hand_codeset = tg_locale_be32(body);
        } else if (memcmp(tg_locale_data + i, "FVER", 4U) == 0 &&
                   len > 0UL) {
            char ver[64];
            unsigned long n = len < sizeof(ver) - 1U ? len : sizeof(ver) - 1U;

            memcpy(ver, body, (size_t)n);
            ver[n] = '\0';
            tg_locale_hand_version = tg_locale_version_of(ver);
        } else if (memcmp(tg_locale_data + i, "LANG", 4U) == 0 &&
                   len > 0UL) {
            unsigned long n = len < sizeof(tg_locale_lang) - 1U
                                  ? len
                                  : sizeof(tg_locale_lang) - 1U;

            memcpy(tg_locale_lang, body, (size_t)n);
            tg_locale_lang[n] = '\0';
        } else if (memcmp(tg_locale_data + i, "STRS", 4U) == 0) {
            unsigned long j = 0UL;

            while (j + 8UL <= len) {
                unsigned long id = tg_locale_be32(body + j);
                unsigned long n = tg_locale_be32(body + j + 4);

                if (j + 8UL + n > len) {
                    break;
                }
                if (id < TG_LOCALE_TEXTS_MAX && n > 0UL &&
                    body[j + 8UL + n - 1UL] == 0) {
                    tg_locale_texts[id] = (const char *)(body + j + 8);
                }
                j += 8UL + ((n + 3UL) & ~3UL);
            }
        }
        i += 8UL + len + (len & 1UL);
    }
    return 0;
}

static const char *tg_locale_hand_str(long id)
{
    if (tg_locale_texts != 0 && id >= 0L && id < TG_LOCALE_TEXTS_MAX) {
        return tg_locale_texts[id];
    }
    return 0;
}

/* --- the character set of the text (tg_charset.h) ----------------------
   data/telegram-charset.txt holds the user's choice from the Settings: a
   set's name, or "auto" (the same as no file). Automatic is the set the
   system names (the Locale's code set; ENV:CHARSET on AROS), else the
   catalog's code set, else Latin-1. A catalog read by hand in another
   set than the chosen one has its letters moved into it. */
#define TG_LOCALE_CHARSET_FILE "data/telegram-charset.txt"

static int tg_locale_charset_explicit = 0;

/* The set the file names, -1 for automatic. */
static int tg_locale_charset_file(void)
{
    FILE *f = fopen(TG_LOCALE_CHARSET_FILE, "r");
    char line[32];
    int id = -1;

    if (f == 0) {
        return -1;
    }
    if (fgets(line, sizeof(line), f) != 0) {
        id = tg_charset_from_name(line);
    }
    fclose(f);
    return id;
}

int tg_locale_charset_choice(void)
{
    return tg_locale_charset_file();
}

int tg_locale_charset_save(int id)
{
    FILE *f = fopen(TG_LOCALE_CHARSET_FILE, "w");

    if (f == 0) {
        return 2;
    }
    fprintf(f, "%s\n", id >= 0 ? tg_charset_name(id) : "auto");
    return fclose(f) == 0 ? 0 : 2;
}

/* The chosen set, before the catalog: the file's, else the system's. */
static void tg_locale_charset_begin(unsigned long system_mib,
                                    const char *system_name)
{
    int id = tg_locale_charset_file();

    tg_locale_charset_explicit = id >= 0;
    if (id < 0 && system_mib != 0UL) {
        id = tg_charset_from_mib(system_mib);
    }
    if (id < 0 && system_name != 0 && system_name[0] != '\0') {
        id = tg_charset_from_name(system_name);
    }
    tg_charset_select(id >= 0 ? id : TG_CHARSET_LATIN1);
}

/* After the catalog: with the set automatic and the system silent, the
   catalog's own set; then a catalog read by hand in another set has its
   letters moved into the chosen one (a letter the set lacks loses its
   accent, or becomes '?'). */
static void tg_locale_charset_end(int system_named, unsigned long cat_mib)
{
    int cat_id;
    unsigned long k;

    cat_id = cat_mib != 0UL ? tg_charset_from_mib(cat_mib) : -1;
    if (!tg_locale_charset_explicit && !system_named && cat_id >= 0) {
        tg_charset_select(cat_id);
    }
    if (tg_locale_texts == 0 || cat_id < 0 ||
        cat_id == tg_charset_current()) {
        return;
    }
    for (k = 0UL; k < (unsigned long)TG_LOCALE_TEXTS_MAX; ++k) {
        unsigned char *t = (unsigned char *)tg_locale_texts[k];

        for (; t != 0 && *t != '\0'; ++t) {
            unsigned long cp;
            int b;

            if (*t < 0xA0U) {
                continue;
            }
            cp = tg_charset_to_unicode_in(cat_id, *t);
            b = tg_charset_from_unicode(cp);
            if (b < 0) {
                b = tg_charset_plain_latin1(cp);
            }
            *t = (unsigned char)(b > 0 ? b : '?');
        }
    }
}

#if defined(TG_LOCALE_AMIGA)

#if defined(__amigaos4__)
#ifndef __USE_INLINE__
#define __USE_INLINE__
#endif
#endif
#include <exec/types.h>
#include <libraries/locale.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/locale.h>
#if defined(__AROS__)
#include <dos/var.h>
#include <proto/dos.h>
#endif
#if defined(__amigaos4__)
#include <diskfont/diskfonttag.h>
#include <proto/diskfont.h>
#endif
#if defined(__MORPHOS__)
#include <proto/charsets.h>
#endif

/* The system's character set where the Locale does not name one: OS4's
   diskfont keeps the default the Locale preferences set, MorphOS asks
   charsets.library. 0 when nothing says. (OS 3.2's diskfont has the same
   control, but what it answers there is not known: the catalog decides
   on OS 3.x.) */
static unsigned long tg_locale_system_charset(char *name, unsigned long size)
{
    unsigned long mib = 0UL;
#if defined(__amigaos4__)
    struct Library *DiskfontBase =
        OpenLibrary((CONST_STRPTR)"diskfont.library", 50L);
    struct DiskfontIFace *IDiskfont = 0;

    (void)name;
    (void)size;
    if (DiskfontBase != 0) {
        IDiskfont = (struct DiskfontIFace *)GetInterface(
            DiskfontBase, (CONST_STRPTR)"main", 1L, 0);
        if (IDiskfont != 0) {
            mib = (unsigned long)GetDiskFontCtrl(DFCTRL_CHARSET);
            DropInterface((struct Interface *)IDiskfont);
        }
        CloseLibrary(DiskfontBase);
    }
#elif defined(__MORPHOS__)
    struct Library *CharsetsBase =
        OpenLibrary((CONST_STRPTR)"charsets.library", 0L);

    if (CharsetsBase != 0) {
        LONG n = GetSystemCharset((STRPTR)name, (ULONG)size);

        mib = n > 0 ? (unsigned long)n : 0UL;
        CloseLibrary(CharsetsBase);
    }
#else
    (void)name;
    (void)size;
#endif
    return mib;
}

#if defined(TG_GUI_DEVICES_APART) && defined(__MORPHOS__)
#include <dos/var.h>
#include <proto/dos.h>
#endif

/* The base the SDK declares, of the type it declares it with (it differs
   from one system to the next). */
__typeof__(LocaleBase) LocaleBase = 0;
#if defined(__amigaos4__)
struct LocaleIFace *ILocale = 0;
#endif

static struct Catalog *tg_locale_catalog = 0;
static int tg_locale_system_named = 0;

#if defined(TG_GUI_DEVICES_APART) && defined(__MORPHOS__)
/* ENV:AmigramLanguage, the drawer of a language under Catalogs/ or
   "english": the program in another language than the system's. */
static char tg_locale_told[32] = "";

static int tg_locale_env(char *out, unsigned long size)
{
    unsigned long n;

    if (GetVar((CONST_STRPTR)"AmigramLanguage", (STRPTR)out, (LONG)size,
               GVF_GLOBAL_ONLY) <= 0) {
        out[0] = '\0';
        return 0;
    }
    for (n = 0UL; out[n] >= 'a' && out[n] <= 'z'; ++n) {
    }
    out[n] = '\0';
    return n > 0UL;
}
#endif

/* No catalog from locale.library: the program's own drawer, by hand, in
   the user's languages in their order, English ending the search. Each
   language under its own name ("fran\xe7ais") and then without accents
   ("francais"), the name the packages and the update give its drawer:
   an archive made on another system cannot carry the accent right. */
static void tg_locale_open_by_hand(void)
{
    struct Locale *loc = OpenLocale(0);
    char path[96];
    char folded[48];
    int i;

    if (loc == 0) {
        return;
    }
    for (i = 0; i < 10 && loc->loc_PrefLanguages[i] != 0; ++i) {
        const char *lang = (const char *)loc->loc_PrefLanguages[i];

        if (strcmp(lang, "english") == 0 || strlen(lang) > 40U) {
            break;
        }
        sprintf(path, "PROGDIR:Catalogs/%s/amigram.catalog", lang);
        if (tg_locale_load(path) == 0) {
            break;
        }
        tg_locale_fold(lang, folded, sizeof(folded));
        if (folded[0] != '\0' && strcmp(folded, lang) != 0) {
            sprintf(path, "PROGDIR:Catalogs/%s/amigram.catalog", folded);
            if (tg_locale_load(path) == 0) {
                break;
            }
        }
    }
    CloseLocale(loc);
}

void tg_locale_open(void)
{
    struct TagItem tags[2];

    if (tg_locale_catalog != 0 || tg_locale_texts != 0) {
        return;
    }
#if defined(__amigaos4__)
    LocaleBase = OpenLibrary("locale.library", 50L);
    if (LocaleBase == 0) {
        return;
    }
    ILocale = (struct LocaleIFace *)GetInterface(LocaleBase, "main", 1L, 0);
    if (ILocale == 0) {
        CloseLibrary(LocaleBase);
        LocaleBase = 0;
        return;
    }
#else
    LocaleBase = (__typeof__(LocaleBase))OpenLibrary(
        (CONST_STRPTR)"locale.library", 38L);
    if (LocaleBase == 0) {
        return;
    }
#endif
    {
        struct Locale *loc = OpenLocale(0);
        unsigned long mib = 0UL;
        char name[32];

        name[0] = '\0';
        if (loc != 0) {
            mib = (unsigned long)loc->loc_CodeSet;
            CloseLocale(loc);
        }
        if (tg_charset_from_mib(mib) < 0) {
            mib = tg_locale_system_charset(name, sizeof(name));
        }
#if defined(__AROS__)
        /* AROS keeps it in the Locale preferences' ENV:CHARSET */
        if (GetVar((CONST_STRPTR)"CHARSET", (STRPTR)name, sizeof(name),
                   GVF_GLOBAL_ONLY) <= 0) {
            name[0] = '\0';
        }
#endif
        tg_locale_system_named = tg_charset_from_mib(mib) >= 0 ||
                                 tg_charset_from_name(name) >= 0;
        tg_locale_charset_begin(mib, name);
    }
#if defined(TG_GUI_DEVICES_APART) && defined(__MORPHOS__)
    if (tg_locale_env(tg_locale_told, sizeof(tg_locale_told))) {
        char path[96];

        tg_locale_lang[0] = '\0';
        sprintf(path, "PROGDIR:Catalogs/%s/amigram.catalog", tg_locale_told);
        (void)tg_locale_load(path); /* none for "english" */
        tg_locale_charset_end(tg_locale_system_named,
                              tg_locale_hand_codeset);
        return;
    }
#endif
    tags[0].ti_Tag = OC_BuiltInLanguage;
#if defined(__AROS__)
    tags[0].ti_Data = (IPTR)"english";
#else
    tags[0].ti_Data = (ULONG)"english";
#endif
    tags[1].ti_Tag = TAG_DONE;
    tags[1].ti_Data = 0;
    tg_locale_catalog = OpenCatalogA(0, (CONST_STRPTR)"amigram.catalog",
                                     tags);
    tg_locale_lang[0] = '\0';
    if (tg_locale_catalog != 0) {
        unsigned long have =
            ((unsigned long)tg_locale_catalog->cat_Version << 16) |
            (unsigned long)tg_locale_catalog->cat_Revision;
        char lang[32];

        lang[0] = '\0';
        if (tg_locale_catalog->cat_Language != 0) {
            strncpy(lang, (const char *)tg_locale_catalog->cat_Language,
                    sizeof(lang) - 1U);
            lang[sizeof(lang) - 1U] = '\0';
        }
        if (have < tg_locale_version_of(TG_CATALOG_VERSION)) {
            tg_locale_open_by_hand();
            if (tg_locale_texts != 0 &&
                tg_locale_prefer_hand(have, lang, tg_locale_hand_version,
                                      tg_locale_lang)) {
                CloseCatalog(tg_locale_catalog);
                tg_locale_catalog = 0;
            } else {
                tg_locale_hand_free();
            }
        }
        if (tg_locale_catalog != 0) {
            strcpy(tg_locale_lang, lang);
        }
    } else {
        tg_locale_open_by_hand();
    }
    tg_locale_charset_end(tg_locale_system_named,
                          tg_locale_catalog != 0
                              ? (unsigned long)tg_locale_catalog->cat_CodeSet
                              : tg_locale_hand_codeset);
}

void tg_locale_close(void)
{
    if (tg_locale_catalog != 0) {
        CloseCatalog(tg_locale_catalog);
        tg_locale_catalog = 0;
    }
    tg_locale_hand_free();
#if defined(__amigaos4__)
    if (ILocale != 0) {
        DropInterface((struct Interface *)ILocale);
        ILocale = 0;
    }
#endif
    if (LocaleBase != 0) {
        CloseLibrary((struct Library *)LocaleBase);
        LocaleBase = 0;
    }
    tg_locale_lang[0] = '\0';
}

const char *tg_str(long id, const char *builtin)
{
    const char *s;

    if (tg_locale_catalog == 0) {
        s = tg_locale_hand_str(id);
        return s != 0 ? s : builtin;
    }
    s = (const char *)GetCatalogStr(tg_locale_catalog, (LONG)id,
                                    (CONST_STRPTR)builtin);
    return s != 0 ? s : builtin;
}

#else /* the host: the catalog TG_CATALOG names, for the self-tests */

void tg_locale_open(void)
{
    const char *path = getenv("TG_CATALOG");
    const char *system = getenv("TG_CHARSET"); /* the system's, on the host */

    tg_locale_charset_begin(0UL, system);
    if (tg_locale_data == 0 && path != 0 && path[0] != '\0') {
        (void)tg_locale_load(path);
    }
    tg_locale_charset_end(system != 0 && tg_charset_from_name(system) >= 0,
                          tg_locale_hand_codeset);
}

void tg_locale_close(void)
{
    tg_locale_hand_free();
    tg_locale_lang[0] = '\0';
}

const char *tg_str(long id, const char *builtin)
{
    const char *s = tg_locale_hand_str(id);

    return s != 0 ? s : builtin;
}

#endif

void tg_locale_fold(const char *name, char *out, unsigned long size)
{
    /* 0xc0-0xff without their accents; 0 for the two signs among them */
    static const char plain[65] =
        "aaaaaaaceeeeiiiidnooooo\0ouuuuyts"
        "aaaaaaaceeeeiiiidnooooo\0ouuuuyty";
    const unsigned char *p = (const unsigned char *)name;
    unsigned long n = 0UL;

    if (out == 0 || size == 0UL) {
        return;
    }
    while (p != 0 && *p != '\0' && n + 1UL < size) {
        unsigned char c = *p++;

        if (c == 0xc3U && *p >= 0x80U && *p < 0xc0U) {
            c = (unsigned char)(*p++ + 0x40U); /* UTF-8, U+00C0..U+00FF */
        }
        if (c >= 'A' && c <= 'Z') {
            c = (unsigned char)(c - 'A' + 'a');
        }
        if (c >= 0xc0U) {
            c = (unsigned char)plain[c - 0xc0U];
        }
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out[n++] = (char)c;
        }
    }
    out[n] = '\0';
}

#if defined(TG_LOCALE_AMIGA)
int tg_locale_wanted(int index, char *out, unsigned long size)
{
    struct Locale *loc;
    int i;
    int k = 0;
    int found = 0;

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
#if defined(TG_GUI_DEVICES_APART) && defined(__MORPHOS__)
    if (tg_locale_told[0] != '\0') {
        if (index != 0 || strcmp(tg_locale_told, "english") == 0) {
            return 0;
        }
        sprintf(out, "%.*s", (int)(size - 1UL), tg_locale_told);
        return 1;
    }
#endif
    if (LocaleBase == 0 || index < 0 || (loc = OpenLocale(0)) == 0) {
        return 0;
    }
    for (i = 0; i < 10 && loc->loc_PrefLanguages[i] != 0; ++i) {
        const char *lang = (const char *)loc->loc_PrefLanguages[i];

        if (strcmp(lang, "english") == 0) {
            break;
        }
        tg_locale_fold(lang, out, size);
        if (out[0] != '\0' && k++ == index) {
            found = 1;
            break;
        }
    }
    CloseLocale(loc);
    if (!found) {
        out[0] = '\0';
    }
    return found;
}
#else
int tg_locale_wanted(int index, char *out, unsigned long size)
{
    const char *p = getenv("TG_LANGUAGES");
    char one[48];
    int k = 0;

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    while (p != 0 && *p != '\0' && index >= 0) {
        unsigned long n = 0UL;

        while (*p == ',' || *p == ' ') {
            ++p;
        }
        while (p[n] != '\0' && p[n] != ',' && n + 1UL < sizeof(one)) {
            one[n] = p[n];
            ++n;
        }
        one[n] = '\0';
        p += n;
        while (*p != '\0' && *p != ',') {
            ++p; /* a name too long for one: its tail passed over */
        }
        if (strcmp(one, "english") == 0) {
            break;
        }
        tg_locale_fold(one, out, size);
        if (out[0] != '\0' && k++ == index) {
            return 1;
        }
    }
    out[0] = '\0';
    return 0;
}
#endif

const char *tg_locale_language(void)
{
    return tg_locale_lang;
}

const char *tg_locale_utf8(const char *latin1)
{
    static char ring[4][TG_LOCALE_UTF8_MAX];
    static int next;
    const unsigned char *p = (const unsigned char *)latin1;
    char *out;
    size_t n = 0U;

    if (latin1 == 0) {
        return "";
    }
    while (*p != '\0' && *p < 0x80U) {
        ++p;
    }
    if (*p == '\0') {
        return latin1; /* plain ASCII is the same in both */
    }
    out = ring[next];
    next = (next + 1) % 4;
    for (p = (const unsigned char *)latin1; *p != '\0'; ++p) {
        if (*p < 0x80U) {
            if (n + 1U >= (size_t)TG_LOCALE_UTF8_MAX) {
                break;
            }
            out[n++] = (char)*p;
        } else {
            /* a letter of the text's character set (tg_charset.h) */
            char u[8];
            size_t k = (size_t)tg_charset_utf8_put(
                tg_charset_to_unicode(*p), u);

            if (n + k >= (size_t)TG_LOCALE_UTF8_MAX) {
                break; /* never half a letter */
            }
            memcpy(out + n, u, k);
            n += k;
        }
    }
    out[n] = '\0';
    return out;
}

/* tg_locale_format: sprintf bounded by size, for the texts of a catalog,
   which may be longer than the English ones a buffer was sized for. Ours,
   since snprintf is not on every system's C library alike: %s %c %d %i %u
   %x %X %%, with -, 0, width, .precision and l. What does not fit is cut. */
static void tg_locale_put(char *dst, size_t size, size_t *n, const char *s,
                          size_t len)
{
    for (; len > 0U; --len, ++s, ++*n) { /* counted also when cut */
        if (*n + 1U < size) {
            dst[*n] = *s;
        }
    }
}

/* `whole` = no text is cut at its precision. How long it all is. */
static size_t tg_locale_put_all(char *dst, size_t size, int whole,
                                const char *fmt, va_list ap)
{
    size_t n = 0U;

    while (*fmt != '\0') {
        char spec[16];
        char tmp[48];
        size_t k = 0U;
        int left = 0;
        int width = 0;
        int prec = -1;
        int is_long = 0;
        char conv;

        if (*fmt != '%') {
            tg_locale_put(dst, size, &n, fmt, 1U);
            ++fmt;
            continue;
        }
        spec[k++] = *fmt++;
        while ((*fmt == '-' || *fmt == '0') && k < 4U) {
            if (*fmt == '-') {
                left = 1;
            }
            spec[k++] = *fmt++;
        }
        while (*fmt >= '0' && *fmt <= '9') {
            if (width < 40) {
                width = width * 10 + (*fmt - '0');
            }
            ++fmt;
        }
        if (width > 40) {
            width = 40;
        }
        if (width > 0) {
            if (width >= 10) {
                spec[k++] = (char)('0' + width / 10);
            }
            spec[k++] = (char)('0' + width % 10);
        }
        if (*fmt == '.') {
            ++fmt;
            prec = 0;
            while (*fmt >= '0' && *fmt <= '9') {
                if (prec < 10000) {
                    prec = prec * 10 + (*fmt - '0');
                }
                ++fmt;
            }
        }
        if (*fmt == 'l') {
            is_long = 1;
            spec[k++] = *fmt++;
        } else if (*fmt == 'h') {
            ++fmt;
        }
        conv = *fmt;
        if (conv == '\0') {
            break;
        }
        ++fmt;
        spec[k++] = conv;
        spec[k] = '\0';
        if (conv == '%') {
            tg_locale_put(dst, size, &n, "%", 1U);
        } else if (conv == 's') {
            const char *str = va_arg(ap, const char *);
            size_t len;
            int pad;

            if (str == 0) {
                str = "";
            }
            len = strlen(str);
            if (!whole && prec >= 0 && len > (size_t)prec) {
                len = (size_t)prec;
            }
            pad = width > (int)len ? width - (int)len : 0;
            while (!left && pad-- > 0) {
                tg_locale_put(dst, size, &n, " ", 1U);
            }
            tg_locale_put(dst, size, &n, str, len);
            while (left && pad-- > 0) {
                tg_locale_put(dst, size, &n, " ", 1U);
            }
        } else if (conv == 'c') {
            tmp[0] = (char)va_arg(ap, int);
            tg_locale_put(dst, size, &n, tmp, 1U);
        } else if (conv == 'd' || conv == 'i') {
            if (is_long) {
                sprintf(tmp, spec, va_arg(ap, long));
            } else {
                sprintf(tmp, spec, va_arg(ap, int));
            }
            tg_locale_put(dst, size, &n, tmp, strlen(tmp));
        } else if (conv == 'u' || conv == 'x' || conv == 'X') {
            if (is_long) {
                sprintf(tmp, spec, va_arg(ap, unsigned long));
            } else {
                sprintf(tmp, spec, va_arg(ap, unsigned int));
            }
            tg_locale_put(dst, size, &n, tmp, strlen(tmp));
        } else {
            /* a conversion of no catalog's (scripts/catalog.py refuses
               them): shown as written, nothing taken */
            tg_locale_put(dst, size, &n, spec, k);
        }
    }
    dst[n < size ? n : size - 1U] = '\0';
    return n;
}

const char *tg_locale_format(char *dst, size_t size, const char *fmt, ...)
{
    va_list ap;

    if (dst == 0 || size == 0U) {
        return dst;
    }
#if defined(TG_GUI_DEVICES_APART)
    /* The precisions in the texts are for a status line of 47 characters;
       this frontend shows several lines: a name or a path is cut only when
       there is no room for all of it. */
    va_start(ap, fmt);
    if (tg_locale_put_all(dst, size, 1, fmt, ap) < size) {
        va_end(ap);
        return dst;
    }
    va_end(ap);
#endif
    va_start(ap, fmt);
    (void)tg_locale_put_all(dst, size, 0, fmt, ap);
    va_end(ap);
    return dst;
}

#if !defined(TG_NO_SELFTEST)
/* Without a catalog every text is its English one. */
int tg_locale_self_test(void)
{
    if (strcmp(TG_STR(MSG_MENU_QUIT), MSG_MENU_QUIT_STR) != 0 &&
        tg_locale_language()[0] == '\0') {
        puts("locale self-test: a text changed without a catalog");
        return 2;
    }
    if (tg_str(999999L, "fallback") == 0 ||
        strcmp(tg_str(999999L, "fallback"), "fallback") != 0) {
        puts("locale self-test: an unknown id lost its fallback");
        return 2;
    }
    /* catalog versions in order, and an older catalog gives way only to
       a newer one in its own language */
    {
        unsigned long v07 = tg_locale_version_of("0.7");
        unsigned long v08 =
            tg_locale_version_of("$VER: amigram.catalog 0.8 (08.12.2026)");
        unsigned long now = tg_locale_version_of(TG_CATALOG_VERSION);

        if (v07 == 0UL || v07 >= v08 || v08 >= tg_locale_version_of("0.10") ||
            tg_locale_version_of("0.10") >= tg_locale_version_of("1.0") ||
            tg_locale_version_of("$VER: amigram.catalog") != 0UL ||
            tg_locale_version_of("") != 0UL || now == 0UL) {
            puts("locale self-test: catalog versions out of order");
            return 2;
        }
        if (!tg_locale_prefer_hand(0UL, "italiano", now, "italiano") ||
            !tg_locale_prefer_hand(now - 1UL, "fran\xe7" "ais", now,
                                   "francais") ||
            tg_locale_prefer_hand(now, "italiano", now + 1UL, "italiano") ||
            tg_locale_prefer_hand(now - 1UL, "italiano", now - 1UL,
                                  "italiano") ||
            tg_locale_prefer_hand(now - 1UL, "deutsch", now, "italiano") ||
            tg_locale_prefer_hand(now - 1UL, "", now, "")) {
            puts("locale self-test: an older catalog chose wrong");
            return 2;
        }
    }
    /* a catalog text as UTF-8 follows the text's character set */
    {
        int saved = tg_charset_current();
        int ok;

        tg_charset_select(TG_CHARSET_LATIN2);
        ok = strcmp(tg_locale_utf8("\xb3\xf3" "d\xbc"),
                    "\xc5\x82\xc3\xb3" "d\xc5\xba") == 0;
        tg_charset_select(TG_CHARSET_AMIGA1251);
        ok = ok && strcmp(tg_locale_utf8("\xcf\xf0\xe8"),
                          "\xd0\x9f\xd1\x80\xd0\xb8") == 0;
        tg_charset_select(saved);
        if (!ok) {
            puts("locale self-test: a catalog text in the wrong set");
            return 2;
        }
    }
    /* a language's name as the update channel names its translation */
    {
        static const char *const in[6] = {
            "fran\xe7" "ais", "fran\xc3\xa7" "ais", "Espa\xf1ol",
            "portugu\xeas", "polski", "\xe6\xf7x9"
        };
        static const char *const want[6] = {
            "francais", "francais", "espanol", "portugues", "polski", "ax9"
        };
        char out[16];
        char tiny[4];
        int i;

        for (i = 0; i < 6; ++i) {
            tg_locale_fold(in[i], out, sizeof(out));
            if (strcmp(out, want[i]) != 0) {
                printf("locale self-test: \"%s\" folded to \"%s\"\n",
                       want[i], out);
                return 2;
            }
        }
        tg_locale_fold("deutsch", tiny, sizeof(tiny));
        if (strcmp(tiny, "deu") != 0) {
            puts("locale self-test: a folded name ran past its buffer");
            return 2;
        }
    }
    /* the bounded formatter: as sprintf where it fits, cut where not */
    {
        char a[96];
        char b[96];
        char small[8];
#if defined(TG_GUI_DEVICES_APART)
        const char *cut = "ghijk"; /* there is room for all of it */
#else
        const char *cut = "ghi";
#endif

        sprintf(a, "%d %s|%-6s|%5s|%s %lu %05d %x %X %ld%% %c %u",
                -42, "ab", "cd", "ef", cut, 4000000000UL, 42, 255U, 255U,
                -7L, 'z', 7U);
        tg_locale_format(b, sizeof(b),
                         "%d %s|%-6s|%5s|%.3s %lu %05d %x %X %ld%% %c %u",
                         -42, "ab", "cd", "ef", "ghijk", 4000000000UL, 42,
                         255U, 255U, -7L, 'z', 7U);
        if (strcmp(a, b) != 0) {
            printf("locale self-test: format gave \"%s\", not \"%s\"\n",
                   b, a);
            return 2;
        }
        tg_locale_format(small, sizeof(small), "%.4s: %s", "abcdefgh", "i");
        if (strcmp(small, "abcd: i") != 0) {
            printf("locale self-test: a full buffer gave \"%s\"\n", small);
            return 2;
        }
        tg_locale_format(small, sizeof(small), "%s and %d", "abcdef", 12345);
        if (strcmp(small, "abcdef ") != 0) {
            printf("locale self-test: a cut format gave \"%s\"\n", small);
            return 2;
        }
        {
            /* volatile: the compiler's printf check would refuse a
               visible null, which is just what this tries */
            const char *volatile none = 0;

            tg_locale_format(small, sizeof(small), "%s", none);
        }
        if (small[0] != '\0') {
            puts("locale self-test: a null string was not empty");
            return 2;
        }
    }
    /* Latin-1 to UTF-8: ASCII untouched and not copied, a letter above
       127 as two bytes, a long text cut between letters */
    {
        static const char plain[] = "Photo";
        char longer[TG_LOCALE_UTF8_MAX + 40];
        const char *u;
        size_t i;

        if (tg_locale_utf8(plain) != plain || tg_locale_utf8(0)[0] != '\0') {
            puts("locale self-test: an ASCII text was not passed through");
            return 2;
        }
        u = tg_locale_utf8("perch\xe9 pi\xf9");
        if (strcmp(u, "perch\xc3\xa9 pi\xc3\xb9") != 0) {
            puts("locale self-test: Latin-1 did not become UTF-8");
            return 2;
        }
        for (i = 0U; i + 1U < sizeof(longer); ++i) {
            longer[i] = (char)0xe8;
        }
        longer[i] = '\0';
        u = tg_locale_utf8(longer);
        i = strlen(u);
        if (i >= (size_t)TG_LOCALE_UTF8_MAX || (i % 2U) != 0U ||
            (unsigned char)u[i - 1U] != 0xa8U) {
            puts("locale self-test: a long UTF-8 text was cut in a letter");
            return 2;
        }
    }
    return 0;
}

#endif
