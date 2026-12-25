/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* The version, the name and the channel of the MUI program for MorphOS
   (frontends/mui), which is released apart from the others. tg_version.h
   takes this first when it is that program that is built. */
#ifndef TG_VERSION_MUI_H
#define TG_VERSION_MUI_H

#define TG_VERSION "0.9.2"
#define TG_VERSION_DATE "25.12.2026"
#define TG_VERSION_CHANNEL "beta"
#define TG_VERSION_SHOWN "beta " TG_VERSION
/* Its catalogs have many more texts under the same name: they count from
   1.90, one more at each beta, so that they win over the others. */
#define TG_CATALOG_VERSION "1.92"

/* Its file and its drawer: MorphOS-Storage wants both, the archive and the
   $VER tag to say the same name, with no system in it. */
#define TG_VER_NAME "Amigram-MUI"

/* The name in its window. Its ARexx port stays AMIGRAM. */
#define TG_APP_TITLE "Amigram for MorphOS"
/* Its releases are announced where the others are, in posts that say
   "Amigram for MorphOS 0.9.2": the others read "Amigram 1.0" there, and
   neither takes the other's number for its own. Such a post must also say
   "Amigram 1.0", the newest of the others: they look at the last five
   posts with the name, and the files of an update are more than that. */
#ifndef TG_UPDATE_WORD
#define TG_UPDATE_WORD TG_APP_TITLE
#endif

#endif
