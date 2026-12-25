/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TG_CHARSET_H
#define TG_CHARSET_H

/* The 8-bit character set Amigram keeps its text in, one byte a letter:
   the one the screen's font draws. Telegram's text is UTF-8; each letter
   becomes the byte of this set that stands for it, or, where the set has
   none, the folds that were there before (a letter without its accent,
   Cyrillic and Greek in Latin letters). What goes out is UTF-8 again.
   Latin-1 by default; the system names its own where it can (AmigaOS 4,
   MorphOS, AROS), the catalog's code set otherwise, and the Settings can
   choose one. Only bytes 0xA0-0xFF are letters of a set: 0x80-0x9F stay
   free for the emoji pairs (tg_gui.h). */

#define TG_CHARSET_LATIN1 0       /* ISO-8859-1, Western Europe */
#define TG_CHARSET_LATIN2 1       /* ISO-8859-2, Central Europe: Polish */
#define TG_CHARSET_LATIN9 2       /* ISO-8859-15, Latin-1 with the euro */
#define TG_CHARSET_TURKISH 3      /* ISO-8859-9 */
#define TG_CHARSET_GREEK 4        /* ISO-8859-7 */
#define TG_CHARSET_CYRILLIC_ISO 5 /* ISO-8859-5 */
#define TG_CHARSET_AMIGA1251 6    /* Amiga-1251, Cyrillic of OS4/MorphOS */
#define TG_CHARSET_WINDOWS1251 7  /* windows-1251, from 0xA0 */
#define TG_CHARSET_KOI8R 8        /* KOI8-R, from 0xA0 */
#define TG_CHARSET_AMIGAPL 9      /* AmigaPL: Polish fonts of OS 3.1 and 3.9 */
#define TG_CHARSET_COUNT 10

int tg_charset_current(void);
/* An id out of range leaves the set as it is. */
void tg_charset_select(int id);

/* The set's IANA name ("ISO-8859-2"), "" out of range. */
const char *tg_charset_name(int id);
/* The id for an IANA MIBenum (4, 5, 2104...) or a name, case ignored,
   with the usual aliases ("latin2", "cp1251"); -1 when not known. */
int tg_charset_from_mib(unsigned long mib);
int tg_charset_from_name(const char *name);

/* What a byte of the current set stands for: ASCII as it is, 0xA0-0xFF
   from the set's table, 0x80-0x9F as the C1 control. 0 for none. */
unsigned long tg_charset_to_unicode(unsigned char byte);
/* The same in the set `id` (0 out of range). */
unsigned long tg_charset_to_unicode_in(int id, unsigned char byte);
/* The byte of the current set for a code point, -1 when it has none.
   Below 0xA0 only ASCII and the C1 controls, as they are. */
int tg_charset_from_unicode(unsigned long cp);
/* The same in the set `id`, whichever is current. */
int tg_charset_from_unicode_in(int id, unsigned long cp);
/* A letter of Latin-1 (0xC0-0xFF) or of Latin Extended-A (0x100-0x17F)
   without its accent, for a set that does not have it ('a' for a grave
   a, 'l' for the Polish one); 0 for the rest, ligatures too. */
int tg_charset_plain_latin1(unsigned long cp);

/* A code point in lower case: ASCII, Latin-1, Latin Extended-A, Greek,
   Cyrillic; the rest as it is. */
unsigned long tg_charset_lower(unsigned long cp);
/* A byte of the current set in lower case, in the same set. */
unsigned char tg_charset_lower_byte(unsigned char byte);

/* Up to 4 bytes of UTF-8 for cp into out (cap >= 5, NUL-terminated);
   the number of bytes, 0 for an invalid code point. */
unsigned long tg_charset_utf8_put(unsigned long cp, char *out);

int tg_charset_self_test(void);

#endif
