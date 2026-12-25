/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Drawing on an Amiga RastPort for any window client: see tg_gui_draw.h. One
 * source for every system; AmigaOS 4 differs only in how libraries are
 * opened, and every draw call is source-identical because the portable
 * renderer in tg_gui.c does all the layout.
 */

#include "tg_gui_draw.h"

#if defined(TG_GUI_AMIGA)

#include "tg_avatar.h"
#include "tg_charset.h"
#include "tg_emoji_sheet.h"
#include "tg_file.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_platform.h"
#include "tg_rare_heap.h"

#include <proto/asl.h>
#include <proto/diskfont.h>
#include <proto/icon.h>
#include <proto/wb.h>

#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* graphics.library is not opened by the C startup or by any platform file, so
   this translation unit defines and owns its base. intuition.library's global
   is defined by the platform file, but this window owner holds its open
   reference for the GUI lifetime. OS4 pairs each base with an interface. */
#if defined(__amigaos4__)
struct Library *GfxBase = 0;
struct GraphicsIFace *IGraphics = 0;
struct Library *GadToolsBase = 0;
struct GadToolsIFace *IGadTools = 0;
#else
struct GfxBase *GfxBase = 0;
struct Library *GadToolsBase = 0;
#endif

/* Here too, for whichever front end is linked: the bases of the libraries
   that the front end opens when it needs them and the platform files share
   (the AppIcon, the tooltypes, a file dropped on the window). */
/* asl.library is opened lazily around the file requester (Send file...) so
   startup stays untouched and a system without it just skips the feature. */
struct Library *AslBase = 0;
/* workbench.library + icon.library open lazily around the iconified wait. */
struct Library *WorkbenchBase = 0;
struct Library *IconBase = 0;
/* diskfont.library opens only while a new-message pop-up holds its font. */
struct Library *DiskfontBase = 0;
#if defined(__amigaos4__)
struct WorkbenchIFace *IWorkbench = 0;
struct IconIFace *IIcon = 0;
struct AslIFace *IAsl = 0;
struct DiskfontIFace *IDiskfont = 0;
#endif

#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
struct Library *CyberGfxBase = 0;
static int tg_gui_cgx_open_attempted;
#if defined(__amigaos4__)
struct CyberGfxIFace *ICyberGfx = 0;
#endif

#if defined(TG_GUI_CGX_CLASSIC_RUNTIME)
/* CGraphX-DevKit FD/inline ABI, verified from the official developer archive:
   GetCyberMapAttr -0x60 (a0,d0), ReadPixelArray -0x78 and
   WritePixelArray -0x7e (a0,d0,d1,d2,a1,d3,d4,d5,d6,d7). */
static __inline ULONG tg_gui_cgx_get_map_attr(struct BitMap *bitmap,
                                               ULONG tag)
{
    register void *a6 __asm("a6") = CyberGfxBase;
    register struct BitMap *a0 __asm("a0") = bitmap;
    register ULONG d0 __asm("d0") = tag;

    /* d0/d1/a0/a1 are ABI scratch: the callee may trash them, so every one
       used as an argument must be in-out or the compiler will reuse a dead
       register after the call. */
    __asm __volatile("jsr a6@(-0x60)"
                     : "+r"(d0), "+r"(a0)
                     : "r"(a6)
                     : "d1", "a1", "cc", "memory");
    return d0;
}

static __inline ULONG tg_gui_cgx_read_pixel_array(
    APTR pixels, UWORD src_x, UWORD src_y, UWORD modulo,
    struct RastPort *rport, UWORD dst_x, UWORD dst_y,
    UWORD width, UWORD height, UBYTE format)
{
    register void *a6 __asm("a6") = CyberGfxBase;
    register APTR a0 __asm("a0") = pixels;
    register ULONG d0 __asm("d0") = src_x;
    register ULONG d1 __asm("d1") = src_y;
    register ULONG d2 __asm("d2") = modulo;
    register struct RastPort *a1 __asm("a1") = rport;
    register ULONG d3 __asm("d3") = dst_x;
    register ULONG d4 __asm("d4") = dst_y;
    register ULONG d5 __asm("d5") = width;
    register ULONG d6 __asm("d6") = height;
    register ULONG d7 __asm("d7") = format;

    __asm __volatile("jsr a6@(-0x78)"
                     : "+r"(d0), "+r"(d1), "+r"(a0), "+r"(a1)
                     : "r"(a6), "r"(d2),
                       "r"(d3), "r"(d4), "r"(d5), "r"(d6), "r"(d7)
                     : "cc", "memory");
    return d0;
}

static __inline ULONG tg_gui_cgx_write_pixel_array(
    APTR pixels, UWORD src_x, UWORD src_y, UWORD modulo,
    struct RastPort *rport, UWORD dst_x, UWORD dst_y,
    UWORD width, UWORD height, UBYTE format)
{
    register void *a6 __asm("a6") = CyberGfxBase;
    register APTR a0 __asm("a0") = pixels;
    register ULONG d0 __asm("d0") = src_x;
    register ULONG d1 __asm("d1") = src_y;
    register ULONG d2 __asm("d2") = modulo;
    register struct RastPort *a1 __asm("a1") = rport;
    register ULONG d3 __asm("d3") = dst_x;
    register ULONG d4 __asm("d4") = dst_y;
    register ULONG d5 __asm("d5") = width;
    register ULONG d6 __asm("d6") = height;
    register ULONG d7 __asm("d7") = format;

    __asm __volatile("jsr a6@(-0x7e)"
                     : "+r"(d0), "+r"(d1), "+r"(a0), "+r"(a1)
                     : "r"(a6), "r"(d2),
                       "r"(d3), "r"(d4), "r"(d5), "r"(d6), "r"(d7)
                     : "cc", "memory");
    return d0;
}
#else
#define tg_gui_cgx_get_map_attr GetCyberMapAttr
#define tg_gui_cgx_read_pixel_array ReadPixelArray
#define tg_gui_cgx_write_pixel_array WritePixelArray
#endif

int tg_gui_amiga_open_cybergraphics(void)
{
    if (CyberGfxBase != 0) {
        return 1;
    }
    if (tg_gui_cgx_open_attempted) {
        return 0;
    }
    tg_gui_cgx_open_attempted = 1;
    CyberGfxBase = OpenLibrary((CONST_STRPTR)CYBERGFXNAME, 40);
#if defined(__amigaos4__)
    if (CyberGfxBase != 0) {
        ICyberGfx = (struct CyberGfxIFace *)GetInterface(
            CyberGfxBase, (CONST_STRPTR)"main", 1, 0);
        if (ICyberGfx == 0) {
            CloseLibrary(CyberGfxBase);
            CyberGfxBase = 0;
        }
    }
#endif
    return CyberGfxBase != 0;
}

void tg_gui_amiga_close_cybergraphics(void)
{
#if defined(__amigaos4__)
    if (ICyberGfx != 0) {
        DropInterface((struct Interface *)ICyberGfx);
        ICyberGfx = 0;
    }
#endif
    if (CyberGfxBase != 0) {
        CloseLibrary(CyberGfxBase);
        CyberGfxBase = 0;
    }
    /* One try per window, not per run: every exit closes the library,
       the iconify and the own-screen switch too, and the window they open
       again must try once more. With the flag left set it never did, and
       drew every photo through palette pens on a truecolor screen (field
       report, MorphOS after the own-screen switch). */
    tg_gui_cgx_open_attempted = 0;
}
#else
int tg_gui_amiga_open_cybergraphics(void)
{
    return 0;
}

static void tg_gui_amiga_close_cybergraphics(void)
{
}
#endif

/* The pause between two avatar downloads for chats never opened is
   tg_gui_avatar_prefetch_gap() (tg_gui.h): none on a machine and a link
   that do one in a blink, a few seconds elsewhere. A build for anything
   but a 68k starts quick; a 68k earns it download by download. */
#if defined(__m68k__)
#define TG_GUI_AV_QUICK_MACHINE 0
#else
#define TG_GUI_AV_QUICK_MACHINE 1
#endif

/* A quick machine starts the walk without the pause, but not while the
   program is still settling after its start (the slow first looks of
   MorphOS, watch_boot_grace): until then the first one waits like any. */
int tg_gui_window_av_quick_start(time_t session_boot,
                                 unsigned long boot_grace)
{
    time_t now;

    if (!TG_GUI_AV_QUICK_MACHINE) {
        return 0;
    }
    if (boot_grace == 0UL || session_boot == (time_t)-1) {
        return 1;
    }
    now = time(0);
    return now != (time_t)-1 && now >= session_boot &&
           (unsigned long)(now - session_boot) >= boot_grace;
}
static unsigned long tg_gui_av_paint_budget_ms = TG_GUI_AV_PAINT_BUDGET_MS;
static unsigned long tg_gui_av_paint_spent_ms = 0UL;
static void tg_gui_av_set_lean(int lean); /* with the avatar grid below */

/* Resolve both adaptive defaults only after Intuition selected the screen.
   A library installed on an AGA/ECS/OCS screen is not proof of RTG. */
void tg_gui_window_resolve_graphics_defaults(tg_gui_state *state,
                                             struct Window *window)
{
    int classic_amiga = 0;
    int cpu_at_least_040 = 1;
    int has_rtg = 1;
#if defined(__amigaos3__) || defined(__amigaos4__)
    struct BitMap *bitmap;
#endif

    if (state == 0 || window == 0 ||
        (state->inline_photos_default_resolved &&
         state->emoji_default_resolved && state->avatars_default_resolved &&
         state->notify_default_resolved &&
         state->stickers_default_resolved)) {
        return;
    }
#if defined(__amigaos3__) || defined(__amigaos4__)
    classic_amiga = 1;
    bitmap = window->WScreen->RastPort.BitMap;
#if defined(__amigaos3__)
    cpu_at_least_040 =
        SysBase != 0 &&
        (SysBase->AttnFlags & (AFF_68040 | AFF_68060)) != 0;
#endif
    /* OS4 can also run on a classic machine's AGA screen. Its PPC passes
       the CPU threshold, but the actual screen still needs to be RTG. */
    has_rtg = bitmap != 0 &&
        (GetBitMapAttr(bitmap, BMA_DEPTH) > 8UL ||
         (tg_gui_amiga_open_cybergraphics() &&
          tg_gui_cgx_get_map_attr(bitmap, CYBRMATTR_ISCYBERGFX) != 0UL));
    tg_gui_log(has_rtg ? "graphics: RTG screen" : "graphics: native screen");
    tg_gui_log(cpu_at_least_040 ? "graphics: cpu >= 040" : "graphics: cpu < 040");
#endif
    tg_gui_av_set_lean(classic_amiga && !cpu_at_least_040);
    tg_gui_graphics_preferences_resolve(state, classic_amiga,
                                       cpu_at_least_040, has_rtg);
    tg_gui_session_set_inline_photos(state->inline_photos);
    /* Sticker pictures, now that their default is known: the datatype is
       looked for only where they are wanted, and a sticker's still is
       offered to the photo pipeline only where one reads it. */
    state->sticker_can = state->stickers ? tg_image_dt_reads_webp() : 0;
    tg_mtproto_set_sticker_stills(state->stickers && state->sticker_can);
    if (!state->stickers_explicit && !state->stickers) {
        tg_gui_log("stickers: default off (cpu < 040)");
    } else if (state->stickers) {
        tg_gui_log(state->sticker_can ? "stickers: a datatype reads WEBP"
                                      : "stickers: no WEBP datatype");
    }
    if (!state->inline_photos_explicit && !state->inline_photos) {
        if (!has_rtg && !cpu_at_least_040) {
            tg_gui_log("photo: inline default off (no RTG / cpu < 040)");
        } else if (!has_rtg) {
            tg_gui_log("photo: inline default off (no RTG)");
        } else {
            tg_gui_log("photo: inline default off (cpu < 040)");
        }
    }
    if (!state->emoji_explicit && !state->emoji_enabled) {
        tg_gui_log("emoji: default off (native screen or cpu < 040)");
    }
    if (!state->avatars_explicit && !state->avatars_enabled) {
        tg_gui_log("avatars: default off (native screen or cpu < 040)");
    }
    if (!state->notify_explicit) {
        tg_gui_log(state->notify_mode == TG_GUI_NOTIFY_POPUP_TEXT
                       ? "notify: default pop-up with the text"
                       : "notify: default count in title (native screen or "
                         "cpu < 040)");
    }
}

/* Core GUI libraries share the window lifetime. Keep the required
   Intuition/Graphics pair and the optional GadTools menu in one symmetric
   owner so every OS4 interface is dropped before its base is closed. ASL and
   Workbench/Icon deliberately remain scoped to the requester and iconified
   wait: holding them here would increase the parked footprint. */
void tg_gui_amiga_close_core_libs(void)
{
#if defined(__amigaos4__)
    if (IGadTools != 0) {
        DropInterface((struct Interface *)IGadTools);
        IGadTools = 0;
    }
#endif
    if (GadToolsBase != 0) {
        CloseLibrary(GadToolsBase);
        GadToolsBase = 0;
    }
#if defined(__amigaos4__)
    if (IGraphics != 0) {
        DropInterface((struct Interface *)IGraphics);
        IGraphics = 0;
    }
#endif
    if (GfxBase != 0) {
        CloseLibrary((struct Library *)GfxBase);
        GfxBase = 0;
    }
#if defined(__amigaos4__)
    if (IIntuition != 0) {
        DropInterface((struct Interface *)IIntuition);
        IIntuition = 0;
    }
#endif
    if (IntuitionBase != 0) {
        CloseLibrary((struct Library *)IntuitionBase);
        IntuitionBase = 0;
    }
}

int tg_gui_amiga_open_core_libs(void)
{
#if defined(__amigaos4__)
    IntuitionBase = OpenLibrary((CONST_STRPTR)"intuition.library", 39L);
#else
    IntuitionBase = (struct IntuitionBase *)OpenLibrary(
        (CONST_STRPTR)"intuition.library", 39L);
#endif
    if (IntuitionBase == 0) {
        return 0;
    }
#if defined(__amigaos4__)
    IIntuition = (struct IntuitionIFace *)GetInterface(
        (struct Library *)IntuitionBase, "main", 1L, 0);
    if (IIntuition == 0) {
        tg_gui_amiga_close_core_libs();
        return 0;
    }
    GfxBase = OpenLibrary((CONST_STRPTR)"graphics.library", 39L);
    if (GfxBase != 0) {
        IGraphics = (struct GraphicsIFace *)GetInterface(GfxBase, "main", 1L,
                                                         0);
        if (IGraphics == 0) {
            CloseLibrary(GfxBase);
            GfxBase = 0;
        }
    }
#else
    GfxBase = (struct GfxBase *)OpenLibrary(
        (CONST_STRPTR)"graphics.library", 39L);
#endif
    if (GfxBase == 0) {
        tg_gui_amiga_close_core_libs();
        return 0;
    }

    /* A missing GadTools library only removes the menu, as before. */
    GadToolsBase = OpenLibrary((CONST_STRPTR)"gadtools.library", 39L);
#if defined(__amigaos4__)
    if (GadToolsBase != 0) {
        IGadTools = (struct GadToolsIFace *)GetInterface(GadToolsBase, "main",
                                                         1L, 0);
        if (IGadTools == 0) {
            CloseLibrary(GadToolsBase);
            GadToolsBase = 0;
        }
    }
#endif
    return 1;
}
/* AfA_OS 4.8 replaces both graphics and diskfont internals. Their combined
   Text() path can freeze when a font is rendered into a layerless off-screen
   RastPort, although the same font strike and BltTemplate() remain sound.
   Inspect the loaded library list only: OpenLibrary() would create a false
   positive on systems where AfA is installed but not active. */
int tg_gui_amiga_afa_text_compat(void)
{
#if defined(__amigaos3__)
    struct Node *node;

    Forbid();
    node = FindName(&SysBase->LibList,
                    (CONST_STRPTR)"afa_system.library");
    Permit();
    return node != 0;
#else
    return 0;
#endif
}


tg_gui_rgb tg_gui_dark_pens[TG_GUI_PEN_COUNT] = {
    {0x12, 0x14, 0x1a}, /* WINDOW */
    {0x26, 0x2b, 0x37}, /* SURFACE */
    {0xe6, 0xea, 0xf0}, /* TEXT */
    {0x93, 0x9a, 0xa6}, /* TEXT_DIM */
    {0x2a, 0x6e, 0xb4}, /* ACCENT */
    {0xf0, 0xf6, 0xff}, /* ACCENT_TEXT */
    {0x2b, 0x52, 0x78}, /* SELECT - the desktop's selection blue */
    {0x2d, 0x78, 0xc2}, /* BADGE */
    {0xff, 0xff, 0xff}, /* BADGE_TEXT */
    {0x8f, 0xdc, 0xff}, /* READ - read-receipt double check, pops on the blue bubble */
    /* MENU_*: fallbacks only -- the real values come from the screen's
       DrawInfo in obtain_pens below (classic WB grey/black/blue here). */
    {0xaa, 0xaa, 0xaa}, /* MENU_BACK */
    {0x00, 0x00, 0x00}, /* MENU_TEXT */
    {0x00, 0x55, 0xaa}, /* MENU_FILL */
    {0xff, 0xff, 0xff}, /* MENU_FILLTEXT */
    {0x00, 0x00, 0x00}, /* MENU_FRAME */
    {0x6f, 0xb8, 0xff}  /* LINK - light blue, readable on the dark surface */
};

tg_gui_rgb tg_gui_avatar_rgb[TG_GUI_AVATAR_COLORS] = {
    {0x2f, 0x8f, 0x74}, /* teal */
    {0xc0, 0x5a, 0x3c}, /* coral */
    {0x6a, 0x5f, 0xc8}, /* purple */
    {0xbf, 0x52, 0x7e}, /* pink */
    {0xb0, 0x7a, 0x1f}, /* amber */
    {0x2c, 0x7c, 0xb8}  /* blue */
};

/* Sender names in groups: a lighter shade of each avatar tint, the way the
   desktop does it at night, so the name reads on the incoming bubble (all
   above 5:1 on SURFACE). Same order as tg_gui_avatar_rgb. */
static tg_gui_rgb tg_gui_name_rgb[TG_GUI_AVATAR_COLORS] = {
    {0x77, 0xb6, 0xa4}, /* teal */
    {0xd6, 0x93, 0x80}, /* coral */
    {0x9e, 0x97, 0xdb}, /* purple */
    {0xd5, 0x8e, 0xab}, /* pink */
    {0xcb, 0xa8, 0x6d}, /* amber */
    {0x75, 0xa9, 0xd0}  /* blue */
};

/* 0.9 step 11: the tables above hold the skin in use. The window loads
   it at each opening from data/telegram-skin.txt: a built-in's key or the
   name of a file in the Skins drawer. The screen's skin keeps no table:
   obtain_pens takes the screen's own pens. */
#define TG_GUI_SKIN_FILE "data/telegram-skin.txt"
#define TG_GUI_SKINS_DRAWER "Skins"
static int tg_gui_skin_screen;

static void tg_gui_skin_store(const unsigned char *rgb)
{
    int i;

    for (i = 0; i < TG_GUI_PEN_COUNT; ++i) {
        tg_gui_dark_pens[i].r = rgb[i * 3];
        tg_gui_dark_pens[i].g = rgb[i * 3 + 1];
        tg_gui_dark_pens[i].b = rgb[i * 3 + 2];
    }
    for (i = 0; i < TG_GUI_AVATAR_COLORS; ++i) {
        const unsigned char *a = rgb + (TG_GUI_PEN_COUNT + i) * 3;
        const unsigned char *n =
            rgb + (TG_GUI_PEN_COUNT + TG_GUI_AVATAR_COLORS + i) * 3;

        tg_gui_avatar_rgb[i].r = a[0];
        tg_gui_avatar_rgb[i].g = a[1];
        tg_gui_avatar_rgb[i].b = a[2];
        tg_gui_name_rgb[i].r = n[0];
        tg_gui_name_rgb[i].g = n[1];
        tg_gui_name_rgb[i].b = n[2];
    }
}

/* One line of a preference file of data/, without its end; "" if none. */
void tg_gui_pref_line(const char *path, char *out, unsigned long size)
{
    FILE *f = fopen(path, "r");
    unsigned long n;

    out[0] = '\0';
    if (f == 0) {
        return;
    }
    if (fgets(out, (int)size, f) == 0) {
        out[0] = '\0';
    }
    fclose(f);
    n = (unsigned long)strlen(out);
    while (n > 0UL && (out[n - 1UL] == '\n' || out[n - 1UL] == '\r' ||
                       out[n - 1UL] == ' ')) {
        out[--n] = '\0';
    }
}

/* The skin named in data/ into the tables (the dark one when none, or
   when its file is missing or not understood: then 0, and the state's
   status says so). Also the font named there into the state. */
int tg_gui_skin_load(tg_gui_state *state)
{
    static unsigned char rgb[TG_GUI_SKIN_COLORS * 3];
    static char text[4096];
    char path[80];
    char line[64];
    int k;
    int ok = 1;

    tg_gui_pref_line(TG_GUI_SKIN_FILE, state->skin, sizeof(state->skin));
    tg_gui_pref_line(TG_GUI_FONT_FILE, line, sizeof(line));
    state->font_name[0] = '\0';
    state->font_size = 0;
    if (line[0] != '\0') {
        char *sp = strrchr(line, ' ');

        if (sp != 0 && atoi(sp + 1) > 0 && sp - line < 39) {
            *sp = '\0';
            tg_gui_window_copy(state->font_name, sizeof(state->font_name),
                               line);
            state->font_size = atoi(sp + 1);
        }
    }
    tg_gui_pref_line(TG_GUI_CYR_FONT_FILE, line, sizeof(line));
    state->cyr_font_name[0] = '\0';
    if (line[0] != '\0' && strlen(line) < sizeof(state->cyr_font_name)) {
        tg_gui_window_copy(state->cyr_font_name,
                           sizeof(state->cyr_font_name), line);
    }
    tg_gui_skin_builtin(0, rgb);
    k = tg_gui_skin_builtin_index(state->skin);
    tg_gui_skin_screen = k == TG_GUI_SKIN_SCREEN;
    if (k > 0 && k < TG_GUI_SKIN_SCREEN) {
        tg_gui_skin_builtin(k, rgb);
    } else if (k < 0 && state->skin[0] != '\0' &&
               strpbrk(state->skin, "/:") == 0) {
        FILE *f;
        unsigned long n = 0UL;

        sprintf(path, "%s/%.60s", TG_GUI_SKINS_DRAWER, state->skin);
        f = fopen(path, "r");
        if (f != 0) {
            n = (unsigned long)fread(text, 1, sizeof(text) - 1U, f);
            fclose(f);
        }
        text[n] = '\0';
        if (f == 0 || tg_gui_skin_parse(text, rgb) < 0) {
            tg_gui_skin_builtin(0, rgb);
            tg_locale_format(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_SKIN_NOT_READ_S), state->skin);
            ok = 0;
        }
    }
    tg_gui_skin_store(rgb);
    return ok;
}

/* The skins one may choose: the built-ins, then the files of the Skins
   drawer (the first 24). Returns how many, names into names[]. */
#define TG_GUI_SKIN_LIST_MAX (TG_GUI_SKIN_BUILTINS + 24)
static int tg_gui_skin_list(char names[][40])
{
    struct FileInfoBlock *fib;
    BPTR lock;
    int n;

    for (n = 0; n < TG_GUI_SKIN_BUILTINS; ++n) {
        tg_gui_window_copy(names[n], 40UL, tg_gui_skin_builtin_key(n));
    }
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, 0);
    lock = fib != 0 ? Lock((CONST_STRPTR)TG_GUI_SKINS_DRAWER, ACCESS_READ)
                    : (BPTR)0;
    if (lock != (BPTR)0) {
        if (TG_GUI_DOS_EXAMINE(lock, fib) && fib->fib_DirEntryType >= 0) {
            while (n < TG_GUI_SKIN_LIST_MAX &&
                   TG_GUI_DOS_EXNEXT(lock, fib)) {
                const char *fn = (const char *)fib->fib_FileName;
                unsigned long len = (unsigned long)strlen(fn);

                if (fib->fib_DirEntryType < 0 && len > 5UL && len < 40UL &&
                    strcmp(fn + len - 5UL, ".skin") == 0) {
                    tg_gui_window_copy(names[n++], 40UL, fn);
                }
            }
        }
        UnLock(lock);
    }
    if (fib != 0) {
        FreeDosObject(DOS_FIB, fib);
    }
    return n;
}

/* The Skin line stepped on (+1) or back (-1): the next skin saved, for
   the window to open again in it. 1 = saved. */
/* 1.0, the settings' Public screen line: the default public screen, then
   the public screens open now, in the system's order, round. The choice
   is kept in data/ and read when the window opens: 1 = changed. */
#define TG_GUI_PUBSCREENS_MAX 16
int tg_gui_pubscreen_step(tg_gui_state *state, int dir)
{
    static char names[TG_GUI_PUBSCREENS_MAX][40];
    struct List *list;
    struct Node *node;
    int count = 1; /* names[0]: the default one */
    int at = 0;
    int k;
    FILE *f;

    names[0][0] = '\0';
    list = LockPubScreenList();
    if (list != 0) {
        for (node = list->lh_Head; node->ln_Succ != 0 &&
                                   count < TG_GUI_PUBSCREENS_MAX;
             node = node->ln_Succ) {
            const char *name = (const char *)node->ln_Name;

            if (name != 0 && name[0] != '\0' &&
                strlen(name) < sizeof(names[0])) {
                tg_gui_window_copy(names[count], sizeof(names[0]), name);
                ++count;
            }
        }
        UnlockPubScreenList();
    }
    for (k = 1; k < count; ++k) {
        if (strcmp(names[k], state->pub_screen) == 0) {
            at = k;
        }
    }
    at = (at + (dir < 0 ? count - 1 : 1)) % count;
    if (strcmp(names[at], state->pub_screen) == 0) {
        return 0; /* the only one there is */
    }
    tg_gui_window_copy(state->pub_screen, sizeof(state->pub_screen),
                       names[at]);
    if (names[at][0] == '\0') {
        remove(TG_GUI_PUBSCREEN_FILE);
        return 1;
    }
    (void)mkdir("data", 0777);
    f = fopen(TG_GUI_PUBSCREEN_FILE, "w");
    if (f != 0) {
        fprintf(f, "%s\n", names[at]);
        (void)fclose(f);
    }
    return 1;
}

int tg_gui_skin_step(tg_gui_state *state, int dir)
{
    static char names[TG_GUI_SKIN_LIST_MAX][40];
    FILE *f;
    int n = tg_gui_skin_list(names);
    int at = 0;
    int k;

    for (k = 0; k < n; ++k) {
        if (strcmp(names[k], state->skin) == 0) {
            at = k;
        }
    }
    at = (at + (dir < 0 ? n - 1 : 1)) % n;
    (void)mkdir("data", 0777);
    f = fopen(TG_GUI_SKIN_FILE, "w");
    if (f == 0) {
        return 0;
    }
    fprintf(f, "%s\n", names[at]);
    if (fclose(f) != 0) {
        return 0;
    }
    tg_gui_window_copy(state->skin, sizeof(state->skin), names[at]);
    return 1;
}

static int tg_gui_amiga_width(tg_gui_backend *backend)
{
    return ((tg_gui_amiga_ctx *)backend->context)->inner_w;
}

static int tg_gui_amiga_height(tg_gui_backend *backend)
{
    return ((tg_gui_amiga_ctx *)backend->context)->inner_h;
}

static int tg_gui_amiga_line_height(tg_gui_backend *backend)
{
    return ((tg_gui_amiga_ctx *)backend->context)->line_h;
}

static int tg_gui_amiga_font_height(tg_gui_backend *backend)
{
    const tg_gui_amiga_ctx *ctx = (const tg_gui_amiga_ctx *)backend->context;

    return ctx != 0 && ctx->rport != 0 && ctx->rport->Font != 0
               ? (int)ctx->rport->Font->tf_YSize : 8;
}

/* The font stays native; its baseline is centred in a taller layout cell
   when small-font text shares a line with a graphical emoji. */
static int tg_gui_amiga_font_ascent(tg_gui_backend *backend)
{
    const tg_gui_amiga_ctx *ctx = (const tg_gui_amiga_ctx *)backend->context;

    if (ctx == 0 || ctx->rport == 0 || ctx->rport->Font == 0) {
        return 0; /* renderer falls back to its own approximation */
    }
    return tg_gui_font_cell_ascent(ctx->state,
                                   (int)ctx->rport->Font->tf_YSize,
                                   (int)ctx->rport->Font->tf_Baseline);
}

static unsigned long tg_gui_amiga_font_char_index(const struct TextFont *font,
                                                   unsigned int c)
{
    if (c < (unsigned int)font->tf_LoChar ||
        c > (unsigned int)font->tf_HiChar) {
        return (unsigned long)font->tf_HiChar -
               (unsigned long)font->tf_LoChar + 1UL;
    }
    return (unsigned long)c - (unsigned long)font->tf_LoChar;
}

/* Pixel advance used by tg_gui_amiga_blt_text(). AfA's TextLength() reports
   the native text engine's metrics, which can differ from the font-strike
   spacing used by our layerless-buffer fallback. Layout, click hit-testing and
   caret placement must use the exact same advance as the visible glyphs. */
int tg_gui_amiga_bitmap_text_width(const struct RastPort *rp,
                                   const char *text,
                                   unsigned long length)
{
    const struct TextFont *font;
    unsigned long i;
    int width;
    int spacing;

    font = rp->Font;
    if (font == 0) {
        return 0;
    }
    spacing = (int)rp->TxSpacing;
    width = 0;
    for (i = 0UL; i < length; ++i) {
        unsigned long index;

        index = tg_gui_amiga_font_char_index(
            font, (unsigned int)(unsigned char)text[i]);
        if (font->tf_CharSpace != 0) {
            width += (int)((WORD *)font->tf_CharSpace)[index];
        } else {
            width += (int)font->tf_XSize;
        }
        width += spacing;
    }
    return width;
}

/* Width of a plain run: TextLength, or the bitmap path on compat screens. */
static int tg_gui_amiga_run_width(tg_gui_amiga_ctx *ctx, const char *text,
                                  unsigned long length)
{
    if (length == 0UL) {
        return 0;
    }
    if (length > 0x7fffUL) {
        length = 0x7fffUL; /* TextLength count is 16-bit; clamp defensively */
    }
    if (ctx->bitmap_text_compat) {
        return tg_gui_amiga_bitmap_text_width(
            ctx->buf_rp.Font != 0 ? &ctx->buf_rp : ctx->rport, text, length);
    }
    return (int)TextLength(ctx->rport, (STRPTR)text, (UWORD)length);
}

/* Width, paint and line metrics share a minimum readable emoji cell. Zero
   selects text emoticons only when the feature is disabled. */
static int tg_gui_amiga_emoji_cell(const tg_gui_amiga_ctx *ctx)
{
    int h = ctx->rport != 0 && ctx->rport->Font != 0
                ? (int)ctx->rport->Font->tf_YSize : 8;

    return tg_gui_emoji_inline_size(ctx->state, h);
}

/* The truecolour painters for emoji and avatars (defined with the photo
   replay, whose cybergraphics check they share): 1 when they drew. */
static int tg_gui_emoji_draw_rgb(tg_gui_amiga_ctx *ctx,
                                 const unsigned char *glyph, int x, int y_top,
                                 int size);
struct tg_gui_av_slot;
static int tg_gui_av_draw_rgb(tg_gui_amiga_ctx *ctx,
                              const struct tg_gui_av_slot *slot,
                              tg_gui_rect rect);

/* Pens for the sheet palette, resolved once per session. Entry 0 is never
   drawn (transparent). A truecolour screen sends every colour through the
   avatar matching; a paletted one (AGA, ECS) gets them planned by
   tg_gui_emoji_pens_lean, where a colour may be drawn as a checkerboard of
   two pens. */
static LONG tg_gui_av_pen_for(const unsigned char *rgb); /* defined with the avatars */
static int tg_gui_emoji_pens_lean(void); /* likewise; 1 when it planned them */
static unsigned char tg_gui_emoji_pen[256];
static unsigned char tg_gui_emoji_pen_b[256];  /* second pen of a dithered one */
static unsigned char tg_gui_emoji_dither[256]; /* 1: checkerboard pen + pen_b */
static LONG tg_gui_emoji_held[256]; /* screen pens the lean plan holds */
static int tg_gui_emoji_held_n;
static int tg_gui_emoji_pen_ready;

void tg_gui_amiga_emoji_pens(void)
{
    int k;

    if (tg_gui_emoji_pen_ready) {
        return;
    }
    memset(tg_gui_emoji_dither, 0, sizeof(tg_gui_emoji_dither));
    if (!tg_gui_emoji_pens_lean()) {
        for (k = 0; k < 255; ++k) {
            LONG p = tg_gui_av_pen_for(tg_emoji_sheet_palette[k]);

            tg_gui_emoji_pen[k + 1] = (unsigned char)(p < 0 ? 0 : p);
        }
    }
    tg_gui_emoji_pen_ready = 1;
}

/* Draws sheet glyph `index` into the size x size square at (x, y_top), rows
   of equal pens merged into one RectFill like the avatar painter, index 0
   skipped so the background shows through. */
static int tg_gui_amiga_glyph_image(tg_gui_backend *backend,
                                    unsigned long index, int x, int y_top,
                                    int size)
{
    tg_gui_amiga_ctx *ctx = (tg_gui_amiga_ctx *)backend->context;
    const unsigned char *px;
    int y;

    if (ctx->state == 0 || !ctx->state->emoji_enabled ||
        index >= tg_emoji_sheet_count || size <= 0 || ctx->rport == 0) {
        return 0;
    }
    px = tg_emoji_sheet_pixels[index];
    if (tg_gui_emoji_draw_rgb(ctx, px, x, y_top, size)) {
        return 1;
    }
    tg_gui_amiga_emoji_pens();
    SetDrMd(ctx->rport, JAM1);
    for (y = 0; y < size; ++y) {
        int sy = (y * TG_EMOJI_GLYPH_SIZE) / size;
        int xx = 0;

        while (xx < size) {
            int sx = (xx * TG_EMOJI_GLYPH_SIZE) / size;
            unsigned char v = px[sy * TG_EMOJI_GLYPH_SIZE + sx];
            int run = xx + 1;

            if (v == 0U) {
                ++xx;
                continue;
            }
            while (run < size &&
                   px[sy * TG_EMOJI_GLYPH_SIZE +
                      ((run * TG_EMOJI_GLYPH_SIZE) / size)] == v) {
                ++run;
            }
            if (tg_gui_emoji_dither[v]) {
                /* checkerboard on screen coordinates, so neighbouring runs
                   and glyphs keep one regular pattern */
                int ay = ctx->origin_y + y_top + y;
                int dx;

                for (dx = xx; dx < run; ++dx) {
                    int ax = ctx->origin_x + x + dx;

                    SetAPen(ctx->rport, (LONG)(((ax + ay) & 1)
                                                   ? tg_gui_emoji_pen_b[v]
                                                   : tg_gui_emoji_pen[v]));
                    WritePixel(ctx->rport, ax, ay);
                }
            } else {
                SetAPen(ctx->rport, (LONG)tg_gui_emoji_pen[v]);
                RectFill(ctx->rport, ctx->origin_x + x + xx,
                         ctx->origin_y + y_top + y,
                         ctx->origin_x + x + run - 1,
                         ctx->origin_y + y_top + y);
            }
            xx = run;
        }
    }
    return 1;
}

/* 1.0: the second font, for Cyrillic beside Latin (0 when none is set or
   it did not open). A Cyrillic pair of the text is drawn with it, from
   its Amiga-1251 byte; a letter it has no byte for, or no font at all,
   reads in Latin letters. */
struct TextFont *tg_gui_cyr_font;

static unsigned char tg_gui_cyr_byte(unsigned long index)
{
    unsigned long cp = tg_gui_cyr_codepoint(index);
    int b = cp != 0UL ? tg_charset_from_unicode_in(TG_CHARSET_AMIGA1251, cp)
                      : -1;

    return b >= 0xA0 ? (unsigned char)b : 0U;
}

/* From text[i], the Cyrillic pairs in a row the second font has, as its
   bytes in out (cap of them at most): the bytes of text they took, 0 for
   none. */
static unsigned long tg_gui_cyr_run(const char *text, unsigned long length,
                                    unsigned long i, char *out,
                                    unsigned long cap, unsigned long *n)
{
    unsigned long start = i;
    unsigned long index;

    *n = 0UL;
    while (tg_gui_cyr_font != 0 && *n < cap &&
           tg_gui_emoji_pair_at(text, length, i, &index) &&
           index >= TG_GUI_CYR_BASE) {
        unsigned char b = tg_gui_cyr_byte(index);

        if (b == 0U) {
            break;
        }
        out[(*n)++] = (char)b;
        i += 2UL;
    }
    return i - start;
}

static int tg_gui_amiga_run_width(tg_gui_amiga_ctx *ctx, const char *text,
                                  unsigned long length);
static void tg_gui_amiga_draw_run(tg_gui_amiga_ctx *ctx, int pen, int x,
                                  int baseline, const char *text,
                                  unsigned long length);

/* A run of the second font's bytes: drawn at (x, baseline) when draw,
   and its width either way. The text's soft style goes with it. */
static int tg_gui_amiga_cyr_text(tg_gui_amiga_ctx *ctx, int draw, int pen,
                                 int x, int baseline, const char *bytes,
                                 unsigned long n)
{
    struct TextFont *old = ctx->rport->Font;
    struct TextFont *old_buf = ctx->buf_rp.Font;
    UBYTE style = ctx->rport->AlgoStyle;
    int other = ctx->bitmap_text_compat && old_buf != 0 &&
                &ctx->buf_rp != ctx->rport;
    int w;

    SetFont(ctx->rport, tg_gui_cyr_font);
    ctx->rport->AlgoStyle = style;
    if (other) {
        SetFont(&ctx->buf_rp, tg_gui_cyr_font);
        ctx->buf_rp.AlgoStyle = style;
    }
    w = tg_gui_amiga_run_width(ctx, bytes, n);
    if (draw) {
        tg_gui_amiga_draw_run(ctx, pen, x, baseline, bytes, n);
    }
    SetFont(ctx->rport, old);
    ctx->rport->AlgoStyle = style;
    if (other) {
        SetFont(&ctx->buf_rp, old_buf);
        ctx->buf_rp.AlgoStyle = style;
    }
    return w;
}

/* What one paint asked of the font, for the slow-paint line of the debug
   log: measurements and drawn texts, each with its characters. */
static unsigned long tg_gui_paint_meas_calls;
static unsigned long tg_gui_paint_meas_chars;
static unsigned long tg_gui_paint_text_calls;
static unsigned long tg_gui_paint_text_chars;

static int tg_gui_amiga_text_width(tg_gui_backend *backend, const char *text,
                                   unsigned long length)
{
    tg_gui_amiga_ctx *ctx = (tg_gui_amiga_ctx *)backend->context;
    unsigned long i = 0UL;
    unsigned long run_start = 0UL;
    unsigned long index;
    int w = 0;
    int cell = 0;

    ++tg_gui_paint_meas_calls;
    tg_gui_paint_meas_chars += length;
    /* Most text holds no emoji pair, and a pair starts with one of two
       prefix bytes: without one it is a single TextLength, not a function
       call per byte. memchr does the looking: this file is built -O0 on the
       68k, where a loop of our own over every measured byte cost more than
       the measuring. */
    if (memchr(text, (int)TG_GUI_EMOJI_PREFIX0, (size_t)length) == 0 &&
        memchr(text, (int)TG_GUI_EMOJI_PREFIX1, (size_t)length) == 0 &&
        memchr(text, (int)TG_GUI_CYR_PREFIX0, (size_t)length) == 0 &&
        memchr(text, (int)TG_GUI_CYR_PREFIX1, (size_t)length) == 0) {
        return tg_gui_amiga_run_width(ctx, text, length);
    }
    while (i < length) {
        if (tg_gui_emoji_pair_at(text, length, i, &index) &&
            index >= TG_GUI_CYR_BASE) {
            char bytes[64];
            unsigned long n;
            unsigned long took = tg_gui_cyr_run(text, length, i, bytes,
                                                sizeof(bytes), &n);

            w += tg_gui_amiga_run_width(ctx, text + run_start, i - run_start);
            if (took > 0UL) {
                w += tg_gui_amiga_cyr_text(ctx, 0, 0, 0, 0, bytes, n);
                i += took;
            } else {
                const char *t = tg_gui_session_emoji_text(index);

                w += tg_gui_amiga_run_width(ctx, t, (unsigned long)strlen(t));
                i += 2UL;
            }
            run_start = i;
        } else if (tg_gui_emoji_pair_at(text, length, i, &index)) {
            if (cell == 0) {
                cell = tg_gui_amiga_emoji_cell(ctx);
            }
            w += tg_gui_amiga_run_width(ctx, text + run_start, i - run_start);
            if (cell > 0) {
                w += cell;
            } else {
                const char *t = tg_gui_session_emoji_text(index);

                w += tg_gui_amiga_run_width(ctx, t, (unsigned long)strlen(t));
            }
            i += 2UL;
            run_start = i;
        } else {
            ++i;
        }
    }
    return w + tg_gui_amiga_run_width(ctx, text + run_start, i - run_start);
}

static LONG tg_gui_amiga_resolve_pen(tg_gui_amiga_ctx *ctx, int pen)
{
    if (pen >= TG_GUI_PEN_NAME_BASE) {
        int tint;

        tint = pen - TG_GUI_PEN_NAME_BASE;
        if (tint >= TG_GUI_AVATAR_COLORS) {
            tint = 0;
        }
        return ctx->name_pens[tint];
    }
    if (pen >= TG_GUI_PEN_COUNT) {
        int avatar;

        avatar = pen - TG_GUI_PEN_COUNT;
        if (avatar < 0 || avatar >= TG_GUI_AVATAR_COLORS) {
            avatar = 0;
        }
        return ctx->avatar_pens[avatar];
    }
    if (pen < 0 || pen >= TG_GUI_PEN_COUNT) {
        pen = TG_GUI_PEN_TEXT;
    }
    return ctx->pens[pen];
}

/* Primitive-level trail (--gui-live-debug) for the FIRST off-screen paint
   only: one line BEFORE each backend call, so a crash inside a graphics
   primitive leaves its name and geometry as the log's last line (the AmiKit /
   PiStorm depth-24 hunt). Armed around the first buffered render -- never on
   the direct path, whose painter runs under LockLayerRom where this DOS I/O
   is forbidden. Text probes log position and LENGTH only, never content. */
static int tg_gui_prim_trail;
static int tg_gui_prim_n;
static int tg_gui_profile_active;
static unsigned long tg_gui_profile_prims;
static unsigned long tg_gui_profile_photo_rgb_rows;
static unsigned long tg_gui_profile_photo_pen_runs;
static unsigned long tg_gui_profile_afa_fallback_blits;

static void tg_gui_prim_log(const char *kind, int x, int y, int w, int h)
{
    char line[80];

    if (tg_gui_profile_active) {
        ++tg_gui_profile_prims;
    }
    if (!tg_gui_prim_trail) {
        return;
    }
    ++tg_gui_prim_n;
    sprintf(line, "prim %d: %s %d,%d %dx%d", tg_gui_prim_n, kind, x, y, w, h);
    tg_gui_log(line);
}

static void tg_gui_amiga_fill_rect(tg_gui_backend *backend, int pen,
                                   tg_gui_rect rect)
{
    tg_gui_amiga_ctx *ctx;
    int x0;
    int y0;
    int x1;
    int y1;

    ctx = (tg_gui_amiga_ctx *)backend->context;
    if (rect.w <= 0 || rect.h <= 0) {
        return;
    }
    x0 = ctx->origin_x + rect.x;
    y0 = ctx->origin_y + rect.y;
    x1 = x0 + rect.w - 1;
    y1 = y0 + rect.h - 1;
    tg_gui_prim_log("fill", x0, y0, rect.w, rect.h);
    SetAPen(ctx->rport, tg_gui_amiga_resolve_pen(ctx, pen));
    RectFill(ctx->rport, x0, y0, x1, y1);
}

/* Left inset of a disc of diameter h at pixel row y (doubled coordinates,
   tiny integer square root). Twin of the renderer's tg_gui_round_inset; the
   backend keeps its own copy because the renderer's is a different module's
   static. Avatars draw as discs with it, both the initials fallback and the
   decoded image, so the corners show the row background exactly like the
   desktop client's round avatars. */
static int tg_gui_amiga_disc_inset(int y, int h)
{
    int dy = (2 * y + 1) - h;
    int rr = (h * h) - (dy * dy);
    int dx = 0;

    if (rr <= 0) {
        return h / 2;
    }
    while ((dx + 1) * (dx + 1) <= rr) {
        ++dx;
    }
    return (h - dx) / 2;
}

/* Edge smoothing for the round chrome (0.0.91 field feedback: the circles
   looked stair-stepped). A one-pixel ring in the colour halfway between the
   shape and its background is exactly the anti-aliasing a hard-edged display
   can afford: the ring follows the true silhouette, the solid shape sits one
   pixel inside it. Blend pens are obtained lazily against the screen's
   colormap and cached; on paletted screens (no exact pens, tight budget) the
   cache stays empty and every shape keeps its hard edge, which is also what
   those screens' dithered look expects. */
#define TG_GUI_BLEND_PENS 64
static struct {
    ULONG rgb;
    LONG pen;
} tg_gui_blend_pens[TG_GUI_BLEND_PENS];
static int tg_gui_blend_count;
/* Defined with the avatar pen pool below; the blends share its colormap and
   its truecolor gate. */
static ULONG tg_gui_amiga_rgb32(unsigned char component);

/* A truecolour screen has pens to spare, so there a colour of ours is asked
   for exactly. With the default precision the system may hand out an
   existing pen that is merely near: on the OS4 16-bit Workbench the window
   and surface colours both got one (32,36,32) pen, and the bubbles and the
   chat column vanished into the background. Paletted screens keep the
   default, where sharing a near pen leaves pens for everything else. */
LONG tg_gui_amiga_obtain_rgb(struct ColorMap *cmap, const tg_gui_rgb *c,
                             int exact)
{
    struct TagItem tags[2];

    tags[0].ti_Tag = OBP_Precision;
    /* No (ULONG) cast: on 64-bit AROS ti_Data is 64 bits wide and (ULONG)-1
       is 0xFFFFFFFF there, which AROS does not take for PRECISION_EXACT.
       Every colour then fell to the nearest pen the screen had, black, and
       the whole window came out black on x86_64 and aarch64 in 0.0.96. */
    tags[0].ti_Data = PRECISION_EXACT;
    tags[1].ti_Tag = TAG_END;
    tags[1].ti_Data = 0;
    return ObtainBestPenA(cmap, tg_gui_amiga_rgb32(c->r),
                          tg_gui_amiga_rgb32(c->g), tg_gui_amiga_rgb32(c->b),
                          exact ? tags : 0);
}

/* The colour `quarters` fourths of the way from bg to fg (1..3). */
static LONG tg_gui_amiga_blend_pen_q(const tg_gui_rgb *fg, const tg_gui_rgb *bg,
                                     int quarters)
{
    ULONG key;
    tg_gui_rgb mix;
    int i;
    LONG p;

    if (!tg_gui_av_rich || tg_gui_av_cmap == 0 || fg == 0 || bg == 0) {
        return -1;
    }
    mix.r = (unsigned char)((int)bg->r +
                            (((int)fg->r - (int)bg->r) * quarters) / 4);
    mix.g = (unsigned char)((int)bg->g +
                            (((int)fg->g - (int)bg->g) * quarters) / 4);
    mix.b = (unsigned char)((int)bg->b +
                            (((int)fg->b - (int)bg->b) * quarters) / 4);
    key = ((ULONG)mix.r << 16) | ((ULONG)mix.g << 8) | (ULONG)mix.b;
    for (i = 0; i < tg_gui_blend_count; ++i) {
        if (tg_gui_blend_pens[i].rgb == key) {
            return tg_gui_blend_pens[i].pen;
        }
    }
    if (tg_gui_blend_count >= TG_GUI_BLEND_PENS) {
        return -1;
    }
    p = tg_gui_amiga_obtain_rgb(tg_gui_av_cmap, &mix, 1); /* truecolour only */
    if (p == -1) {
        return -1;
    }
    tg_gui_blend_pens[tg_gui_blend_count].rgb = key;
    tg_gui_blend_pens[tg_gui_blend_count].pen = p;
    ++tg_gui_blend_count;
    return p;
}

static LONG tg_gui_amiga_blend_pen(const tg_gui_rgb *fg, const tg_gui_rgb *bg)
{
    return tg_gui_amiga_blend_pen_q(fg, bg, 2);
}

static void tg_gui_amiga_blend_release(struct ColorMap *cmap)
{
    int i;

    for (i = 0; i < tg_gui_blend_count; ++i) {
        ReleasePen(cmap, tg_gui_blend_pens[i].pen);
    }
    tg_gui_blend_count = 0;
}

/* One RectFill per row, clipped to the pill silhouette (cap radius = h/2;
   with w == h it is a disc). Shared by the smoothed and the plain paths. */
static void tg_gui_amiga_pill_rows(tg_gui_amiga_ctx *ctx, LONG rawpen, int x,
                                   int y, int w, int h)
{
    int row;

    if (w <= 0 || h <= 0) {
        return;
    }
    SetAPen(ctx->rport, rawpen);
    /* Bands, not rows: consecutive rows share an inset (the body is one tall
       band), so a disc costs a handful of RectFills instead of one per row.
       On a 68k every primitive is real event-loop time, and a paint heavy
       enough to keep the port busy starves the photo pipeline. */
    row = 0;
    while (row < h) {
        int inset = tg_gui_amiga_disc_inset(row, h);
        int rw = w - (2 * inset);
        int last = row;

        while (last + 1 < h &&
               tg_gui_amiga_disc_inset(last + 1, h) == inset) {
            ++last;
        }
        if (rw > 0) {
            RectFill(ctx->rport, x + inset, y + row, x + inset + rw - 1,
                     y + last);
        }
        row = last + 1;
    }
}

/* Anti-aliased round shape (0.0.99: the reaction chips' one-pixel ring
   still looked stepped). Each pixel of a cap gets the share of it the true
   circle covers, from 4x4 samples, rounded to quarters: a quarter, a half
   or three quarters of the way to the shape's colour, or the colour
   itself. The shares depend only on the height, so a few heights are kept
   worked out. Needs three blend pens per colour pair; without them the
   caller falls back to the ring. */
#define TG_GUI_AA_MAX_H 48
#define TG_GUI_AA_HALF (TG_GUI_AA_MAX_H / 2 + 1)
#define TG_GUI_AA_SLOTS 4
static struct {
    int h;
    unsigned char level[TG_GUI_AA_MAX_H][TG_GUI_AA_HALF]; /* 0..4 quarters */
} tg_gui_aa_cache[TG_GUI_AA_SLOTS];
static int tg_gui_aa_next;

static int tg_gui_amiga_aa_slot(int h)
{
    int slot;
    int half = (h + 1) / 2;
    long c8 = 4L * (long)h; /* centre and radius in eighths of a pixel */
    int x;
    int y;

    for (slot = 0; slot < TG_GUI_AA_SLOTS; ++slot) {
        if (tg_gui_aa_cache[slot].h == h) {
            return slot;
        }
    }
    slot = tg_gui_aa_next;
    tg_gui_aa_next = (tg_gui_aa_next + 1) % TG_GUI_AA_SLOTS;
    for (y = 0; y < h; ++y) {
        for (x = 0; x < half; ++x) {
            int count = 0;
            int i;
            int j;

            for (j = 0; j < 4; ++j) {
                long dy = 8L * y + 2L * j + 1L - c8;

                for (i = 0; i < 4; ++i) {
                    long dx = 8L * x + 2L * i + 1L - c8;

                    if (dx * dx + dy * dy <= c8 * c8) {
                        ++count;
                    }
                }
            }
            tg_gui_aa_cache[slot].level[y][x] =
                (unsigned char)((count * 4 + 8) / 16);
        }
    }
    tg_gui_aa_cache[slot].h = h;
    return slot;
}

/* Returns 0 when drawn, -1 when the shape is out of range or the blend
   pens are not to be had (nothing drawn then). */
static int tg_gui_amiga_aa_shape(tg_gui_amiga_ctx *ctx, LONG solid,
                                 const tg_gui_rgb *fg, const tg_gui_rgb *bg,
                                 int x0, int y0, int w, int h)
{
    LONG blends[4];
    int half;
    int slot;
    int row;
    int k;

    if (h < 6 || h > TG_GUI_AA_MAX_H || w < h) {
        return -1;
    }
    for (k = 1; k <= 3; ++k) {
        blends[k] = tg_gui_amiga_blend_pen_q(fg, bg, k);
        if (blends[k] == -1) {
            return -1;
        }
    }
    blends[0] = -1;
    half = (h + 1) / 2;
    slot = tg_gui_amiga_aa_slot(h);
    /* The solid body in bands of rows that start at the same column. */
    SetAPen(ctx->rport, solid);
    row = 0;
    while (row < h) {
        int s = 0;
        int last = row;

        while (s < half && tg_gui_aa_cache[slot].level[row][s] < 4) {
            ++s;
        }
        while (last + 1 < h) {
            int t = 0;

            while (t < half && tg_gui_aa_cache[slot].level[last + 1][t] < 4) {
                ++t;
            }
            if (t != s) {
                break;
            }
            ++last;
        }
        if (w - 2 * s > 0) {
            RectFill(ctx->rport, x0 + s, y0 + row, x0 + w - 1 - s, y0 + last);
        }
        row = last + 1;
    }
    /* The edge: runs of equal share left of the body, mirrored right. */
    for (row = 0; row < h; ++row) {
        const unsigned char *lv = tg_gui_aa_cache[slot].level[row];
        int x = 0;

        while (x < half && lv[x] < 4) {
            int end = x;

            while (end + 1 < half && lv[end + 1] == lv[x]) {
                ++end;
            }
            if (lv[x] > 0) {
                SetAPen(ctx->rport, blends[lv[x]]);
                RectFill(ctx->rport, x0 + x, y0 + row, x0 + end, y0 + row);
                RectFill(ctx->rport, x0 + w - 1 - end, y0 + row,
                         x0 + w - 1 - x, y0 + row);
            }
            x = end + 1;
        }
    }
    return 0;
}

/* Backend pill fill: the blend ring under a one-pixel-inset solid shape when
   the screen affords exact pens, plain hard rows otherwise. round_bg (set by
   the renderer before the call) names what the ring blends toward. */
static void tg_gui_amiga_fill_pill(tg_gui_backend *backend, int pen,
                                   tg_gui_rect rect)
{
    tg_gui_amiga_ctx *ctx;
    int x0;
    int y0;
    int bg;
    LONG blend;

    ctx = (tg_gui_amiga_ctx *)backend->context;
    if (rect.w <= 0 || rect.h <= 0) {
        return;
    }
    if (pen < 0 || pen >= TG_GUI_PEN_COUNT) {
        pen = 0;
    }
    if (rect.w < rect.h) { /* degenerate: the renderer's plain-box rule */
        tg_gui_amiga_fill_rect(backend, pen, rect);
        return;
    }
    x0 = ctx->origin_x + rect.x;
    y0 = ctx->origin_y + rect.y;
    tg_gui_prim_log("pill", x0, y0, rect.w, rect.h);
    bg = backend->round_bg;
    if (bg < 0 || bg >= TG_GUI_PEN_COUNT) {
        bg = TG_GUI_PEN_WINDOW;
    }
    if (tg_gui_amiga_aa_shape(ctx, ctx->pens[pen], &tg_gui_dark_pens[pen],
                              &tg_gui_dark_pens[bg], x0, y0, rect.w,
                              rect.h) == 0) {
        return;
    }
    blend = (rect.h >= 6)
                ? tg_gui_amiga_blend_pen(&tg_gui_dark_pens[pen],
                                         &tg_gui_dark_pens[bg])
                : -1;
    if (blend != -1) {
        tg_gui_amiga_pill_rows(ctx, blend, x0, y0, rect.w, rect.h);
        tg_gui_amiga_pill_rows(ctx, ctx->pens[pen], x0 + 1, y0 + 1,
                               rect.w - 2, rect.h - 2);
    } else {
        tg_gui_amiga_pill_rows(ctx, ctx->pens[pen], x0, y0, rect.w, rect.h);
    }
}

static void tg_gui_amiga_avatar_fill(tg_gui_backend *backend, int color_index,
                                     tg_gui_rect rect)
{
    tg_gui_amiga_ctx *ctx;
    int x0;
    int y0;
    int bg;
    LONG blend;

    ctx = (tg_gui_amiga_ctx *)backend->context;
    if (rect.w <= 0 || rect.h <= 0) {
        return;
    }
    if (color_index < 0 || color_index >= TG_GUI_AVATAR_COLORS) {
        color_index = 0;
    }
    x0 = ctx->origin_x + rect.x;
    y0 = ctx->origin_y + rect.y;
    tg_gui_prim_log("afill", x0, y0, rect.w, rect.h);
    bg = backend->round_bg;
    if (bg < 0 || bg >= TG_GUI_PEN_COUNT) {
        bg = TG_GUI_PEN_WINDOW;
    }
    /* Rows clipped to the disc: the corners keep whatever the row painted
       underneath. The blend ring smooths the silhouette on exact-pen
       screens; the initials still fit, the solid disc only loses one pixel
       of radius under the ring. */
    if (tg_gui_amiga_aa_shape(ctx, ctx->avatar_pens[color_index],
                              &tg_gui_avatar_rgb[color_index],
                              &tg_gui_dark_pens[bg], x0, y0, rect.w,
                              rect.h) == 0) {
        return;
    }
    blend = (rect.h >= 6)
                ? tg_gui_amiga_blend_pen(&tg_gui_avatar_rgb[color_index],
                                         &tg_gui_dark_pens[bg])
                : -1;
    if (blend != -1) {
        tg_gui_amiga_pill_rows(ctx, blend, x0, y0, rect.w, rect.h);
        tg_gui_amiga_pill_rows(ctx, ctx->avatar_pens[color_index], x0 + 1,
                               y0 + 1, rect.w - 2, rect.h - 2);
    } else {
        tg_gui_amiga_pill_rows(ctx, ctx->avatar_pens[color_index], x0, y0,
                               rect.w, rect.h);
    }
}

/* --- real avatars (decoded stripped thumbs) ------------------------------
   Each avatar is decoded ONCE to a TG_GUI_AV_SZ^2 grid of RESOLVED PENS
   (1 byte/pixel) and cached by peer id; repaints replay the pen grid with
   run-length RectFills into the current (buffered) RastPort. Pens come from
   a small pool shared across ALL avatars (ObtainBestPenA, nearest-match once
   full, released with the other pens at teardown). Any failure returns 0 and
   the renderer falls back to the classic initials square. */
static ULONG tg_gui_amiga_rgb32(unsigned char component);

#define TG_GUI_AV_SZ 32
/* Must comfortably exceed the visible sidebar rows: negative slots live here
   too, and an eviction churn would bring back the per-repaint disk probing
   this cache exists to kill. ~1KB per slot. */
#if defined(__m68k__)
#define TG_GUI_AV_SLOTS 24
#else
#define TG_GUI_AV_SLOTS 32
#endif

typedef struct tg_gui_av_slot {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long gen; /* store generation the slot was built at (retry gate) */
    int state; /* 0 free, 1 pens ready, -1 nothing/undecodable (initials),
                  2 waiting for its decode (initials meanwhile) */
    int grid;  /* side of the pen grid it was built at (tg_gui_av_grid) */
    int pens_ok; /* pen[] holds the grid (on truecolour only on demand) */
    int rgb_ok;  /* rgb holds the grid, for the truecolour path */
    unsigned char *rgb; /* allocated once per slot on a truecolour screen */
    unsigned char pen[TG_GUI_AV_SZ * TG_GUI_AV_SZ];
} tg_gui_av_slot;
static tg_gui_av_slot tg_gui_av_slots[TG_GUI_AV_SLOTS];
static unsigned long tg_gui_av_evict = 0UL;
/* The pen grid each avatar is built at. A 68k below the 68040 builds 20x20,
   the size its chat list draws them at: 400 colour lookups instead of 1024,
   and the JPEG decoded at 1/8 (block averages, no IDCT). */
#define TG_GUI_AV_SZ_LEAN 20
static int tg_gui_av_grid = TG_GUI_AV_SZ;

static void tg_gui_av_set_lean(int lean)
{
    tg_gui_av_paint_budget_ms = lean ? 0UL : TG_GUI_AV_PAINT_BUDGET_MS;
    tg_gui_av_grid = lean ? TG_GUI_AV_SZ_LEAN : TG_GUI_AV_SZ;
}
struct ColorMap *tg_gui_av_cmap = 0;
static LONG tg_gui_av_pool_pen[TG_GUI_AV_POOL_MAX];
static unsigned char tg_gui_av_pool_rgb[TG_GUI_AV_POOL_MAX][3];
static int tg_gui_av_pool_n = 0;
/* Runtime profile (set where the cmap is armed; lean defaults are the safe
   fallback if the depth probe ever fails). */
static int tg_gui_av_pool_cap = 48;   /* 48 paletted / 160 truecolor */
static long tg_gui_av_share_d = 192L; /* 192 paletted / 48 truecolor */
int tg_gui_av_rich = 0;        /* seed: cube+greys vs greys only */
static int tg_gui_av_depth = 8;       /* the screen's planes: pens < 1<<depth */


/* The viewer's kind for the canonical cache it writes, which happens deep in
   the shared quality pipeline where only "viewer or inline" is known. One
   viewer exists at a time. */
int tg_gui_photo_viewer_cache_kind = TG_GUI_PHOTO_KIND_LARGE;

int tg_gui_photo_viewer_cap(const tg_gui_photo_viewer *viewer)
{
    return viewer != 0 && viewer->kind == TG_GUI_PHOTO_KIND_FULL
               ? TG_GUI_PHOTO_FULL_CANONICAL_CAP
               : TG_GUI_PHOTO_VIEWER_CANONICAL_CAP;
}

int tg_gui_photo_viewer_decode_cap(const tg_gui_photo_viewer *viewer)
{
    return viewer != 0 && viewer->kind == TG_GUI_PHOTO_KIND_FULL
               ? TG_GUI_PHOTO_FULL_DECODE_CAP
               : TG_GUI_PHOTO_VIEWER_DECODE_CAP;
}


static tg_gui_photo_slot tg_gui_photo_slots[TG_GUI_PHOTO_SLOTS];
static unsigned long tg_gui_photo_use_clock;
static tg_gui_photo_request tg_gui_photo_requests[TG_GUI_PHOTO_REQUESTS];
static int tg_gui_photo_request_count;
static tg_gui_photo_visible tg_gui_photo_visible_ids[TG_GUI_PHOTO_VISIBLE_MAX];
static int tg_gui_photo_visible_count;
tg_gui_photo_decode_gate tg_gui_photo_decode_pipeline;


void tg_gui_photo_diag(const char *message)
{
    if (tg_gui_log_is_enabled()) {
        tg_gui_log(message);
    }
}

/* DateStamp is available on every native lane and has 20 ms granularity on
   standard systems. Unsigned subtraction keeps short intervals correct across
   midnight and the 32-bit millisecond wrap. */
unsigned long tg_gui_photo_now_ms(void)
{
    struct DateStamp stamp;
    unsigned long minutes;

    DateStamp(&stamp);
    minutes = (unsigned long)stamp.ds_Days * 24UL * 60UL +
              (unsigned long)stamp.ds_Minute;
    return minutes * 60UL * 1000UL +
           ((unsigned long)stamp.ds_Tick * 1000UL) /
               (unsigned long)TICKS_PER_SECOND;
}

unsigned long tg_gui_photo_elapsed_ms(unsigned long start,
                                      unsigned long end)
{
    return end - start;
}

void tg_gui_photo_pace_observe_log(const char *phase,
                                   tg_gui_photo_pace *pace,
                                   unsigned long elapsed_ms)
{
    if (tg_gui_photo_pace_observe(pace, elapsed_ms) &&
        tg_gui_log_is_enabled()) {
        char line[96];

        sprintf(line, "photo: pace %s budget %lu (slice %lums)",
                phase != 0 ? phase : "unknown", pace->budget, elapsed_ms);
        tg_gui_log(line);
    }
}

int tg_gui_photo_pipeline_acquire(tg_gui_photo_slot *slot, int scope)
{
    return slot != 0 && tg_gui_photo_decode_gate_acquire(
        &tg_gui_photo_decode_pipeline, slot, slot->id_hi, slot->id_lo, scope);
}

int tg_gui_photo_pipeline_owns(const tg_gui_photo_slot *slot, int scope)
{
    return slot != 0 && tg_gui_photo_decode_gate_owns(
        &tg_gui_photo_decode_pipeline, slot, slot->id_hi, slot->id_lo, scope);
}

tg_gui_photo_slot *tg_gui_photo_pipeline_owner(int scope)
{
    tg_gui_photo_slot *slot;

    if (tg_gui_photo_decode_pipeline.owner == 0 ||
        tg_gui_photo_decode_pipeline.scope != scope) {
        return 0;
    }
    slot = (tg_gui_photo_slot *)tg_gui_photo_decode_pipeline.owner;
    if (!tg_gui_photo_pipeline_owns(slot, scope)) {
        tg_gui_photo_diag("photo: decode owner mismatch");
        tg_gui_photo_decode_gate_reset(&tg_gui_photo_decode_pipeline);
        return 0;
    }
    return slot;
}

void tg_gui_photo_pipeline_release(tg_gui_photo_slot *slot)
{
    tg_gui_photo_decode_gate_release(&tg_gui_photo_decode_pipeline, slot);
}

void tg_gui_photo_stall_diag(int reason)
{
    if (reason == TG_GUI_PHOTO_STALL_INTERACTIVE) {
        tg_gui_photo_diag("photo: queue stalled (interactive events)");
    } else if (reason == TG_GUI_PHOTO_STALL_RESIZE) {
        tg_gui_photo_diag("photo: queue stalled (resize)");
    } else if (reason == TG_GUI_PHOTO_STALL_TRANSFER) {
        tg_gui_photo_diag("photo: queue stalled (manual transfer)");
    } else if (reason == TG_GUI_PHOTO_STALL_QUEUED_EVENT) {
        tg_gui_photo_diag("photo: queue stalled (queued window event)");
    } else if (reason == TG_GUI_PHOTO_STALL_RESUME) {
        tg_gui_photo_diag("photo: queue stalled (resize resume)");
    }
}

static void tg_gui_photo_pen_bm_free(tg_gui_photo_slot *slot)
{
    if (slot != 0 && slot->pen_bm != 0) {
        WaitBlit(); /* the last paint's copy may still be reading it */
        FreeBitMap(slot->pen_bm);
        slot->pen_bm = 0;
    }
}

void tg_gui_photo_slot_clear(tg_gui_photo_slot *slot)
{
    if (slot == 0) {
        return;
    }
    tg_gui_photo_pen_bm_free(slot);
    tg_gui_photo_pipeline_release(slot);
    if (slot->canonical_file != 0) {
        fclose(slot->canonical_file);
    }
    tg_image_jpeg_decoder_destroy(slot->decoder);
    free(slot->jpeg);
    free(slot->pen);
    free(slot->rgb);
    free(slot->stage_pen);
    free(slot->stage_rgb);
    memset(slot, 0, sizeof(*slot));
}

void tg_gui_photo_slots_reset(void)
{
    int i;

    for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
        tg_gui_photo_slot_clear(&tg_gui_photo_slots[i]);
    }
    tg_gui_photo_use_clock = 0UL;
    tg_gui_photo_request_count = 0;
    tg_gui_photo_visible_count = 0;
    tg_gui_photo_decode_gate_reset(&tg_gui_photo_decode_pipeline);
}

static void tg_gui_av_reset(void)
{
    int i;

    for (i = 0; i < TG_GUI_AV_SLOTS; ++i) {
        tg_gui_av_slots[i].state = 0;
    }
    tg_gui_av_pool_n = 0;
    /* The emoji palette is resolved through this same pool, so its pen
       numbers die with it: after an iconify (or a screen switch) the pool
       is released and refilled with different pens, and a cache kept alive
       here drew every glyph in whatever colours those old numbers had come
       to mean (field report, AROS x86_64 at 24 bits). */
    tg_gui_emoji_pen_ready = 0;
    tg_gui_av_evict = 0UL;
    tg_gui_photo_slots_reset();
}

/* The avatars setting went off: forget the built grids and the queue. The
   shared pen pool stays, the emoji draw from it too. */
void tg_gui_av_slots_clear(void)
{
    int i;

    for (i = 0; i < TG_GUI_AV_SLOTS; ++i) {
        tg_gui_av_slots[i].state = 0;
    }
    tg_gui_av_evict = 0UL;
}


static void tg_gui_av_release_pool(struct ColorMap *cmap)
{
    int i;

    for (i = 0; i < tg_gui_emoji_held_n; ++i) {
        ReleasePen(cmap, tg_gui_emoji_held[i]);
    }
    tg_gui_emoji_held_n = 0;
    for (i = 0; i < tg_gui_av_pool_n; ++i) {
        ReleasePen(cmap, tg_gui_av_pool_pen[i]);
    }
    tg_gui_av_pool_n = 0;
    tg_gui_av_cmap = 0;
    tg_gui_av_reset();
    /* their pens were from this pool: made again from the disk cache */
    tg_gui_stk_free_all();
}

/* Drops the cached pen grid for one peer so the next paint rebuilds it from
   the freshest source (called after a successful avatar download). */
unsigned long tg_gui_draw_pictures_gen = 0UL;
unsigned long tg_gui_draw_avatars_hi[TG_GUI_DRAW_AVATARS];
unsigned long tg_gui_draw_avatars_lo[TG_GUI_DRAW_AVATARS];
unsigned long tg_gui_draw_avatars_gen = 0UL;

void tg_gui_window_avatar_invalidate(unsigned long id_hi, unsigned long id_lo)
{
    int i;

    i = (int)(tg_gui_draw_avatars_gen % TG_GUI_DRAW_AVATARS);
    tg_gui_draw_avatars_hi[i] = id_hi;
    tg_gui_draw_avatars_lo[i] = id_lo;
    ++tg_gui_draw_avatars_gen;
    for (i = 0; i < TG_GUI_AV_SLOTS; ++i) {
        if (tg_gui_av_slots[i].state != 0 &&
            tg_gui_av_slots[i].id_hi == id_hi &&
            tg_gui_av_slots[i].id_lo == id_lo) {
            tg_gui_av_slots[i].state = 0;
        }
    }
}

/* Obtain one pool pen for an exact RGB (used by the seeder; the miss path in
   pen_for keeps its own inline copy because it needs the pen value back).
   Skips silently when the pool is full or the obtain fails. */
static void tg_gui_av_pool_add(unsigned char r, unsigned char g,
                               unsigned char b)
{
    LONG p;

    if (tg_gui_av_pool_n >= tg_gui_av_pool_cap || tg_gui_av_cmap == 0) {
        return;
    }
    p = ObtainBestPenA(tg_gui_av_cmap, tg_gui_amiga_rgb32(r),
                       tg_gui_amiga_rgb32(g), tg_gui_amiga_rgb32(b), 0);
    if (p != -1) {
        tg_gui_av_pool_pen[tg_gui_av_pool_n] = p;
        tg_gui_av_pool_rgb[tg_gui_av_pool_n][0] = r;
        tg_gui_av_pool_rgb[tg_gui_av_pool_n][1] = g;
        tg_gui_av_pool_rgb[tg_gui_av_pool_n][2] = b;
        ++tg_gui_av_pool_n;
    }
}

/* Pre-seed the shared pool with a neutral colour lattice. Without this the
   first 2-3 avatars filled the pool with THEIR shades and, once full, every
   later colour snapped to the nearest of those with no bound: whites picked
   up a pink or blue cast depending on which avatars happened to paint first
   (tester reports: pinkish whites on MorphOS, blueish on OS4 -- same code,
   different chat lists). A fixed 4x4x4 RGB cube plus a grey ramp bounds the
   full-pool fallback error and keeps neutrals neutral; the remaining slots
   stay dynamic for frequent exact colours. Paletted screens (lean profile,
   any CPU) seed greys only: pens are scarce there and the coarse share step
   already merges shades. */
static void tg_gui_av_seed_pool(void)
{
    static const unsigned char lv[4] = { 0U, 85U, 170U, 255U };
    int r;
    int g;
    int b;
    int i;

    if (tg_gui_av_rich) { /* truecolor: cube + greys, then dynamic colours */
        for (r = 0; r < 4; ++r) {
            for (g = 0; g < 4; ++g) {
                for (b = 0; b < 4; ++b) {
                    tg_gui_av_pool_add(lv[r], lv[g], lv[b]);
                }
            }
        }
        for (i = 17; i < 255; i += 17) {
            if ((i % 85) != 0) { /* skip the greys already in the cube */
                tg_gui_av_pool_add((unsigned char)i, (unsigned char)i,
                                   (unsigned char)i);
            }
        }
    } else { /* paletted: 6 greys keep whites neutral on a lean budget */
        for (i = 0; i <= 255; i += 51) {
            tg_gui_av_pool_add((unsigned char)i, (unsigned char)i,
                               (unsigned char)i);
        }
    }
}

/* Pool pen for an RGB pixel: reuse a close pool entry, else obtain a new one
   (PRECISION-default like the theme pens), else nearest of what we have. */
static LONG tg_gui_av_pen_for(const unsigned char *rgb)
{
    int best;
    long best_d;

    if (tg_gui_av_pool_n == 0) {
        tg_gui_av_seed_pool(); /* once per screen (reset drops the pool) */
    }
    best = tg_avatar_nearest(&tg_gui_av_pool_rgb[0][0], tg_gui_av_pool_n, rgb,
                             &best_d);
    if (best >= 0 && best_d <= tg_gui_av_share_d) {
        return tg_gui_av_pool_pen[best]; /* close enough: share */
    }
    if (tg_gui_av_pool_n < tg_gui_av_pool_cap && tg_gui_av_cmap != 0) {
        LONG p = ObtainBestPenA(tg_gui_av_cmap, tg_gui_amiga_rgb32(rgb[0]),
                                tg_gui_amiga_rgb32(rgb[1]),
                                tg_gui_amiga_rgb32(rgb[2]), 0);

        if (p != -1) {
            tg_gui_av_pool_pen[tg_gui_av_pool_n] = p;
            tg_gui_av_pool_rgb[tg_gui_av_pool_n][0] = rgb[0];
            tg_gui_av_pool_rgb[tg_gui_av_pool_n][1] = rgb[1];
            tg_gui_av_pool_rgb[tg_gui_av_pool_n][2] = rgb[2];
            ++tg_gui_av_pool_n;
            return p;
        }
    }
    return (best >= 0) ? tg_gui_av_pool_pen[best] : -1;
}

/* --- Emoji on a paletted screen --------------------------------------------
   The sheet uses 228 colours, the anti-aliased shades of the Noto artwork.
   Asked one by one in palette order through the avatar pool, they found a
   64-colour AGA Workbench, colour icons and all, out of pens, and the face
   yellow came out brown. Here the shades are grouped by tint and weighed by
   the pixels they cover; the heaviest groups claim pens of their own while
   the screen has any to give; then every colour takes the screen pen nearest
   in tint, read from the real palette, or a checkerboard of two pens when
   that mix is much closer. Truecolour screens keep the avatar path. */
#define TG_GUI_EMOJI_CLAIM_MAX 16
#define TG_GUI_EMOJI_SAME_TINT 1600L
#define TG_GUI_EMOJI_DITHER_FAR 1200L

/* A share of `pen` for the emoji, once; 0 when another program holds it
   exclusively (its colour may change under us). */
static int tg_gui_emoji_hold(LONG pen)
{
    int i;

    for (i = 0; i < tg_gui_emoji_held_n; ++i) {
        if (tg_gui_emoji_held[i] == pen) {
            return 1;
        }
    }
    if (tg_gui_emoji_held_n >= 256 ||
        (LONG)ObtainPen(tg_gui_av_cmap, (ULONG)pen, 0UL, 0UL, 0UL,
                        PEN_NO_SETCOLOR) != pen) {
        return 0;
    }
    tg_gui_emoji_held[tg_gui_emoji_held_n++] = pen;
    return 1;
}

/* Free pens left on a screen, for the debug log: borrow each exclusively
   without touching its colour, count them, give them all back. */
static int tg_gui_count_free_pens(struct ColorMap *cmap)
{
    LONG got[256];
    int n = 0;
    int i;

    while (n < 256) {
        LONG p = (LONG)ObtainPen(cmap, (ULONG)-1L, 0UL, 0UL, 0UL,
                                 PEN_EXCLUSIVE | PEN_NO_SETCOLOR);

        if (p == -1) {
            break;
        }
        got[n++] = p;
    }
    for (i = 0; i < n; ++i) {
        ReleasePen(cmap, got[i]);
    }
    return n;
}

static int tg_gui_emoji_pens_lean(void)
{
    static unsigned long weight[255];
    static int group_of[255];
    static unsigned char group_rgb[64 * 3];
    static unsigned long group_weight[64];
    static ULONG table[256 * 3];
    static unsigned char scr[256 * 3];
    static unsigned char usable[256];
    struct TagItem tags[3];
    unsigned long total = 0UL;
    int free_pens = -1;
    int claimed = 0;
    int groups;
    int ncol;
    int k;
    int i;

    if (tg_gui_av_cmap == 0 || tg_gui_av_rich) {
        return 0;
    }
    /* only the pens this screen can show: an AGA colour map may hold more
       entries than its planes reach, and pen 200 on a 64-colour screen would
       draw as pen 8 */
    ncol = (int)tg_gui_av_cmap->Count;
    if (tg_gui_av_depth >= 1 && tg_gui_av_depth <= 8 &&
        ncol > (1 << tg_gui_av_depth)) {
        ncol = 1 << tg_gui_av_depth;
    }
    if (ncol > 256) {
        ncol = 256;
    }
    if (ncol < 2) {
        return 0;
    }
    /* how many pixels of the sheet each colour covers */
    memset(weight, 0, sizeof(weight));
    for (k = 0; k < (int)tg_emoji_sheet_count; ++k) {
        const unsigned char *px = tg_emoji_sheet_pixels[k];

        for (i = 0; i < TG_EMOJI_GLYPH_SIZE * TG_EMOJI_GLYPH_SIZE; ++i) {
            if (px[i] != 0U) {
                ++weight[px[i] - 1U];
                ++total;
            }
        }
    }
    groups = tg_avatar_tint_groups(&tg_emoji_sheet_palette[0][0], weight,
                                   255, TG_GUI_EMOJI_SAME_TINT, 64, group_of,
                                   group_rgb, group_weight);
    if (tg_gui_log_is_enabled()) {
        free_pens = tg_gui_count_free_pens(tg_gui_av_cmap);
    }
    /* the heaviest groups claim a close pen of their own, or nothing */
    tags[0].ti_Tag = OBP_Precision;
    tags[0].ti_Data = (ULONG)PRECISION_IMAGE;
    tags[1].ti_Tag = OBP_FailIfBad;
    tags[1].ti_Data = TRUE;
    tags[2].ti_Tag = TAG_END;
    tags[2].ti_Data = 0;
    for (k = 0; k < groups && claimed < TG_GUI_EMOJI_CLAIM_MAX; ++k) {
        LONG p = ObtainBestPenA(tg_gui_av_cmap,
                                tg_gui_amiga_rgb32(group_rgb[k * 3 + 0]),
                                tg_gui_amiga_rgb32(group_rgb[k * 3 + 1]),
                                tg_gui_amiga_rgb32(group_rgb[k * 3 + 2]),
                                tags);

        if (p == -1) {
            continue;
        }
        for (i = 0; i < tg_gui_emoji_held_n; ++i) {
            if (tg_gui_emoji_held[i] == p) {
                break;
            }
        }
        if (i < tg_gui_emoji_held_n || tg_gui_emoji_held_n >= 256) {
            ReleasePen(tg_gui_av_cmap, p); /* one share per pen is enough */
        } else {
            tg_gui_emoji_held[tg_gui_emoji_held_n++] = p;
            ++claimed;
        }
    }
    /* the real palette, claims included */
    GetRGB32(tg_gui_av_cmap, 0UL, (ULONG)ncol, table);
    for (i = 0; i < ncol; ++i) {
        scr[i * 3 + 0] = (unsigned char)(table[i * 3 + 0] >> 24);
        scr[i * 3 + 1] = (unsigned char)(table[i * 3 + 1] >> 24);
        scr[i * 3 + 2] = (unsigned char)(table[i * 3 + 2] >> 24);
        usable[i] = 1U;
    }
    for (k = 0; k < 255; ++k) {
        long d1 = 0L;
        int best = -1;

        tg_gui_emoji_pen[k + 1] = 1U; /* unused colours are never drawn */
        tg_gui_emoji_dither[k + 1] = 0U;
        if (weight[k] == 0UL) {
            continue;
        }
        for (;;) {
            best = tg_avatar_nearest_tint(scr, usable, ncol,
                                          tg_emoji_sheet_palette[k], &d1);
            if (best < 0 || tg_gui_emoji_hold((LONG)best)) {
                break;
            }
            usable[best] = 0U; /* held exclusively elsewhere */
        }
        if (best < 0) {
            continue;
        }
        tg_gui_emoji_pen[k + 1] = (unsigned char)best;
        if (d1 > TG_GUI_EMOJI_DITHER_FAR) {
            int pa = -1;
            int pb = -1;
            long dp = tg_avatar_best_tint_pair(scr, usable, ncol,
                                               tg_emoji_sheet_palette[k], 8,
                                               &pa, &pb);

            if (dp >= 0L && dp * 10L < d1 * 6L &&
                tg_gui_emoji_hold((LONG)pa) && tg_gui_emoji_hold((LONG)pb)) {
                tg_gui_emoji_pen[k + 1] = (unsigned char)pa;
                tg_gui_emoji_pen_b[k + 1] = (unsigned char)pb;
                tg_gui_emoji_dither[k + 1] = 1U;
            }
        }
    }
    if (tg_gui_log_is_enabled()) {
        char line[192];
        int used = 0;

        for (k = 0; k < 255; ++k) {
            if (weight[k] != 0UL) {
                ++used;
            }
        }
        sprintf(line, "emoji: %d colours on screen, %d free; %d shades in "
                "%d groups, %d pens claimed", ncol, free_pens, used, groups,
                claimed);
        tg_gui_log(line);
        /* the three heaviest groups: what their heaviest shade became */
        for (i = 0; i < groups && i < 3; ++i) {
            int top = -1;
            int pa;

            for (k = 0; k < 255; ++k) {
                if (group_of[k] == i &&
                    (top < 0 || weight[k] > weight[top])) {
                    top = k;
                }
            }
            if (top < 0) {
                continue;
            }
            pa = tg_gui_emoji_pen[top + 1];
            if (tg_gui_emoji_dither[top + 1]) {
                int pb = tg_gui_emoji_pen_b[top + 1];

                sprintf(line, "emoji: group %d (%u,%u,%u) %lu%% -> pens %d+%d "
                        "(%u,%u,%u)+(%u,%u,%u) dithered", i + 1,
                        (unsigned)group_rgb[i * 3], (unsigned)group_rgb[i * 3 + 1],
                        (unsigned)group_rgb[i * 3 + 2],
                        (group_weight[i] * 100UL) / (total > 0UL ? total : 1UL),
                        pa, pb, (unsigned)scr[pa * 3], (unsigned)scr[pa * 3 + 1],
                        (unsigned)scr[pa * 3 + 2], (unsigned)scr[pb * 3],
                        (unsigned)scr[pb * 3 + 1], (unsigned)scr[pb * 3 + 2]);
            } else {
                sprintf(line, "emoji: group %d (%u,%u,%u) %lu%% -> pen %d "
                        "(%u,%u,%u)", i + 1, (unsigned)group_rgb[i * 3],
                        (unsigned)group_rgb[i * 3 + 1],
                        (unsigned)group_rgb[i * 3 + 2],
                        (group_weight[i] * 100UL) / (total > 0UL ? total : 1UL),
                        pa, (unsigned)scr[pa * 3], (unsigned)scr[pa * 3 + 1],
                        (unsigned)scr[pa * 3 + 2]);
            }
            tg_gui_log(line);
        }
    }
    return 1;
}

/* Configurable Bayer 4x4 ordered dither for the pen-grid fallback. Truecolor
   replay never calls this path. It runs while a canonical slot is built, not
   during repaint, so changing the preference deliberately rebuilds the slot. */
static LONG tg_gui_photo_pen_for(const tg_gui_amiga_ctx *ctx,
                                 const unsigned char *rgb, int x, int y)
{
    unsigned char adjusted[3];
    int amplitude;

    amplitude = 4;
    if (ctx != 0 && ctx->photo_dither == TG_GUI_PHOTO_DITHER_LIGHT) {
        amplitude = 2;
    } else if (ctx != 0 &&
               ctx->photo_dither == TG_GUI_PHOTO_DITHER_OFF) {
        amplitude = 0;
    }
    tg_image_ordered_dither_rgb_level(rgb, x, y, amplitude, adjusted);
    return tg_gui_av_pen_for(adjusted);
}

/* The processed 32x32 avatar is kept next to its JPEG, so a later start
   skips the decode: avatars/tgav<id>.rgb holds "TGA1", the JPEG's length and
   FNV-1a hash, the grid size, then the RGB. A new JPEG for the peer simply
   stops matching and is decoded (and kept) again. */
#define TG_GUI_AV_CACHE_HEAD 16UL

static unsigned long tg_gui_av_hash(const unsigned char *data, unsigned long n)
{
    unsigned long h = 2166136261UL;
    unsigned long i;

    for (i = 0UL; i < n; ++i) {
        h ^= (unsigned long)data[i];
        h = (h * 16777619UL) & 0xFFFFFFFFUL;
    }
    return h;
}

static void tg_gui_av_cache_head(unsigned char *head, unsigned long len,
                                 unsigned long hash, int grid)
{
    int i;

    memcpy(head, "TGA1", 4);
    for (i = 0; i < 4; ++i) {
        head[4 + i] = (unsigned char)((len >> (24 - 8 * i)) & 0xFFUL);
        head[8 + i] = (unsigned char)((hash >> (24 - 8 * i)) & 0xFFUL);
    }
    head[12] = (unsigned char)grid; /* a grid of another size is a miss */
    head[13] = 0U;
    head[14] = 0U;
    head[15] = 0U;
}

static int tg_gui_av_cache_read(const char *name, unsigned long len,
                                unsigned long hash, int grid,
                                unsigned char *rgb)
{
    unsigned char want[TG_GUI_AV_CACHE_HEAD];
    unsigned char got[TG_GUI_AV_CACHE_HEAD];
    size_t bytes = (size_t)grid * (size_t)grid * 3U;
    FILE *f;
    int ok;

    f = fopen(name, "rb");
    if (f == 0) {
        return 0;
    }
    tg_gui_av_cache_head(want, len, hash, grid);
    ok = fread(got, 1, (size_t)TG_GUI_AV_CACHE_HEAD, f) ==
             (size_t)TG_GUI_AV_CACHE_HEAD &&
         memcmp(got, want, (size_t)TG_GUI_AV_CACHE_HEAD) == 0 &&
         fread(rgb, 1, bytes, f) == bytes;
    fclose(f);
    return ok;
}

static void tg_gui_av_cache_write(const char *name, unsigned long len,
                                  unsigned long hash, int grid,
                                  const unsigned char *rgb)
{
    unsigned char head[TG_GUI_AV_CACHE_HEAD];
    size_t bytes = (size_t)grid * (size_t)grid * 3U;
    FILE *f;
    int failed;

    f = tg_file_fopen_replace(name, "wb");
    if (f == 0) {
        return; /* a read-only or full volume just decodes next time too */
    }
    tg_gui_av_cache_head(head, len, hash, grid);
    failed = fwrite(head, 1, (size_t)TG_GUI_AV_CACHE_HEAD, f) !=
                 (size_t)TG_GUI_AV_CACHE_HEAD ||
             fwrite(rgb, 1, bytes, f) != bytes;
    if (fclose(f) != 0) {
        failed = 1;
    }
    if (failed) {
        (void)remove(name); /* a half file is worse than none */
    }
}

/* Build one slot's pen grid from the best source there is: the processed
   RGB kept on disk, the downloaded 160 px JPEG (whose result is then kept),
   else the blurred stripped thumb. Ends with state 1 (pens) or -1 (initials,
   no re-probe until new thumbs arrive). With --gui-live-debug the first
   builds log where their time went. */
static void tg_gui_av_build(tg_gui_av_slot *slot)
{
    static unsigned char rgb[TG_GUI_AV_SZ * TG_GUI_AV_SZ * 3];
    static unsigned char jpeg[24576];
    static int timing_lines;
    int grid = tg_gui_av_grid;
    const char *source;
    unsigned long t_start;
    unsigned long t_read;
    unsigned long t_decode;
    unsigned long px;
    char name[48];
    FILE *f;
    int have_rgb;

    have_rgb = 0;
    source = "none";
    t_start = tg_gui_photo_now_ms();
    t_read = t_start;
    t_decode = t_start;
    sprintf(name, "avatars/tgav%08lx%08lx.jpg", slot->id_hi, slot->id_lo);
    f = fopen(name, "rb");
    if (f != 0) {
        unsigned long n = (unsigned long)fread(jpeg, 1, sizeof(jpeg), f);

        fclose(f);
        if (n > 0UL && n < sizeof(jpeg)) {
            unsigned long hash = tg_gui_av_hash(jpeg, n);

            sprintf(name, "avatars/tgav%08lx%08lx.rgb", slot->id_hi,
                    slot->id_lo);
            t_read = tg_gui_photo_now_ms();
            if (tg_gui_av_cache_read(name, n, hash, grid, rgb)) {
                have_rgb = 1;
                source = "disk";
            } else if (tg_avatar_decode_jpeg(jpeg, n, rgb, grid, grid) == 0) {
                have_rgb = 1;
                source = "jpeg";
                tg_gui_av_cache_write(name, n, hash, grid, rgb);
            }
            t_decode = tg_gui_photo_now_ms();
        }
    }
    if (!have_rgb) {
        const unsigned char *thumb;
        unsigned long thumb_len;

        if (tg_mtproto_avatar_thumb_lookup(slot->id_hi, slot->id_lo, &thumb,
                                           &thumb_len) &&
            thumb != 0 &&
            tg_avatar_decode_stripped(thumb, thumb_len, rgb, grid, grid) ==
                0) {
            have_rgb = 1;
            source = "thumb";
        }
        t_read = t_start;
        t_decode = tg_gui_photo_now_ms();
    }
    slot->gen = tg_mtproto_avatar_store_generation();
    if (!have_rgb) {
        slot->state = -1; /* nothing/undecodable: initials, no re-probe */
        return;
    }
    slot->grid = grid;
    slot->pens_ok = 0;
    slot->rgb_ok = 0;
    /* A truecolour screen draws the colours themselves (tg_gui_av_draw_rgb):
       keep them, and leave the pens for when that path is not there. */
    if (tg_gui_av_rich) {
        if (slot->rgb == 0) {
            slot->rgb = (unsigned char *)malloc(
                (size_t)(TG_GUI_AV_SZ * TG_GUI_AV_SZ * 3));
        }
        if (slot->rgb != 0) {
            memcpy(slot->rgb, rgb,
                   (size_t)grid * (size_t)grid * 3U);
            slot->rgb_ok = 1;
        }
    }
    if (!slot->rgb_ok) {
        for (px = 0UL; px < (unsigned long)grid * (unsigned long)grid; ++px) {
            LONG p = tg_gui_av_pen_for(rgb + px * 3UL);

            if (p == -1) { /* pen system exhausted: give up cleanly */
                slot->state = -1;
                return;
            }
            slot->pen[px] = (unsigned char)p;
        }
        slot->pens_ok = 1;
    }
    slot->state = 1;
    if (timing_lines < 32 && tg_gui_log_is_enabled()) {
        char line[128];
        unsigned long t_end = tg_gui_photo_now_ms();

        ++timing_lines;
        sprintf(line, "avatar: %.5s read %lu ms, decode %lu ms, pens %lu ms",
                source, tg_gui_photo_elapsed_ms(t_start, t_read),
                tg_gui_photo_elapsed_ms(t_read, t_decode),
                tg_gui_photo_elapsed_ms(t_decode, t_end));
        tg_gui_log(line);
    }
}

static int tg_gui_amiga_avatar_image(tg_gui_backend *backend,
                                     unsigned long id_hi, unsigned long id_lo,
                                     tg_gui_rect rect)
{
    tg_gui_amiga_ctx *ctx;
    tg_gui_av_slot *slot;
    int i;
    int y;

    ctx = (tg_gui_amiga_ctx *)backend->context;
    if (rect.w <= 0 || rect.h <= 0 || (id_hi == 0UL && id_lo == 0UL) ||
        tg_gui_av_cmap == 0) {
        return 0;
    }
    tg_gui_prim_log("aimg", rect.x, rect.y, rect.w, rect.h);
    slot = 0;
    for (i = 0; i < TG_GUI_AV_SLOTS; ++i) {
        if (tg_gui_av_slots[i].state != 0 &&
            tg_gui_av_slots[i].id_hi == id_hi &&
            tg_gui_av_slots[i].id_lo == id_lo) {
            slot = &tg_gui_av_slots[i];
            /* A negative slot only retries when NEW thumbs arrived since it
               was cached; otherwise repaints must stay I/O-free. */
            if (slot->state == -1 &&
                slot->gen != tg_mtproto_avatar_store_generation()) {
                slot->state = 0;
                slot = 0;
            }
            break;
        }
    }
    if (slot == 0) {
        for (i = 0; i < TG_GUI_AV_SLOTS; ++i) {
            if (tg_gui_av_slots[i].state == 0) {
                slot = &tg_gui_av_slots[i];
                break;
            }
        }
        if (slot == 0) {
            slot = &tg_gui_av_slots[tg_gui_av_evict % TG_GUI_AV_SLOTS];
            ++tg_gui_av_evict;
        }
        slot->id_hi = id_hi;
        slot->id_lo = id_lo;
        slot->gen = tg_mtproto_avatar_store_generation();
        slot->state = 2; /* initials until it is built */
    }
    /* Build it here only within this paint's budget; otherwise a background
       turn does (tg_gui_window_avatar_step) and the next paint shows it. */
    if (slot->state == 2 &&
        tg_gui_av_paint_spent_ms < tg_gui_av_paint_budget_ms) {
        unsigned long start = tg_gui_photo_now_ms();

        tg_gui_av_build(slot);
        tg_gui_av_paint_spent_ms +=
            tg_gui_photo_elapsed_ms(start, tg_gui_photo_now_ms());
    }
    if (slot->state != 1) {
        return 0;
    }
    if (slot->rgb_ok && tg_gui_av_draw_rgb(ctx, slot, rect)) {
        return 1;
    }
    if (!slot->pens_ok) {
        /* A truecolour build whose frame cybergraphics would not take:
           the pens after all, once. */
        unsigned long px;
        unsigned long n = (unsigned long)slot->grid * (unsigned long)slot->grid;

        if (!slot->rgb_ok) {
            return 0;
        }
        for (px = 0UL; px < n; ++px) {
            LONG p = tg_gui_av_pen_for(slot->rgb + px * 3UL);

            if (p == -1) {
                return 0;
            }
            slot->pen[px] = (unsigned char)p;
        }
        slot->pens_ok = 1;
    }
    /* Replay the pen grid scaled to rect (nearest), row by row with
       run-length RectFills into the current (buffered) RastPort, each row
       clipped to the disc so the avatar comes out round. */
    for (y = 0; y < rect.h; ++y) {
        int grid = slot->grid;
        int sy = (y * grid) / rect.h;
        int row_inset = tg_gui_amiga_disc_inset(y, rect.h);
        int row_end = rect.w - row_inset;
        int x = row_inset;

        if (row_end <= x) {
            continue;
        }
        while (x < row_end) {
            int sx = (x * grid) / rect.w;
            unsigned char p = slot->pen[sy * grid + sx];
            int run = x + 1;

            while (run < row_end &&
                   slot->pen[sy * grid + ((run * grid) / rect.w)] == p) {
                ++run;
            }
            SetAPen(ctx->rport, (LONG)p);
            RectFill(ctx->rport, ctx->origin_x + rect.x + x,
                     ctx->origin_y + rect.y + y,
                     ctx->origin_x + rect.x + run - 1,
                     ctx->origin_y + rect.y + y);
            x = run;
        }
    }
    return 1;
}

/* At least `seconds` since `since` (a time(0) stamp), on a clock that may
   also fail or step back. */
int tg_gui_window_quiet_for(time_t since, unsigned long seconds)
{
    time_t now = time(0);

    return now != (time_t)-1 && now >= since &&
           (unsigned long)(now - since) >= seconds;
}

/* Avatars left to build after a paint ran out of budget. */
int tg_gui_window_avatar_pending(void)
{
    int i;

    if (tg_gui_av_cmap == 0) {
        return 0;
    }
    for (i = 0; i < TG_GUI_AV_SLOTS; ++i) {
        if (tg_gui_av_slots[i].state == 2) {
            return 1;
        }
    }
    return 0;
}

/* One of them per background turn, in the order the paint met them (the
   free slots fill top down). Returns 1 when it got a pen grid, so the
   caller repaints to show it. */
int tg_gui_window_avatar_step(void)
{
    int i;

    if (tg_gui_av_cmap == 0) {
        return 0;
    }
    for (i = 0; i < TG_GUI_AV_SLOTS; ++i) {
        if (tg_gui_av_slots[i].state == 2) {
            tg_gui_av_build(&tg_gui_av_slots[i]);
            return tg_gui_av_slots[i].state == 1;
        }
    }
    return 0;
}

/* A full paint rebuilds visibility in transcript order (top to bottom). It also
   rebuilds the pending queue: active partial decoders keep their slots, while
   every still-missing visible photo is offered again by photo_image(). */
void tg_gui_photo_frame_begin(void)
{
    tg_gui_photo_visible_count = 0;
    tg_gui_photo_request_count = 0;
}

static int tg_gui_photo_visible_priority(unsigned long id_hi,
                                         unsigned long id_lo)
{
    int i;

    for (i = 0; i < tg_gui_photo_visible_count; ++i) {
        if (tg_gui_photo_visible_ids[i].id_hi == id_hi &&
            tg_gui_photo_visible_ids[i].id_lo == id_lo) {
            return i;
        }
    }
    return -1;
}

static int tg_gui_photo_visible_mark(unsigned long id_hi,
                                     unsigned long id_lo)
{
    int priority;

    priority = tg_gui_photo_visible_priority(id_hi, id_lo);
    if (priority >= 0) {
        return priority;
    }
    if (tg_gui_photo_visible_count >= TG_GUI_PHOTO_VISIBLE_MAX) {
        return TG_GUI_PHOTO_VISIBLE_MAX;
    }
    priority = tg_gui_photo_visible_count;
    tg_gui_photo_visible_ids[priority].id_hi = id_hi;
    tg_gui_photo_visible_ids[priority].id_lo = id_lo;
    ++tg_gui_photo_visible_count;
    return priority;
}


tg_gui_photo_cache_manager tg_gui_photo_disk_cache;
#if defined(TG_GUI_DEVICES_APART)
#define TG_GUI_PHOTO_CACHE_STAYS(i) \
    tg_gui_window_picture_in_sight(tg_gui_photo_disk_cache.meta[i].name)
#define TG_GUI_PHOTO_CACHE_DATES_PER_TICK 4
#endif

static int tg_gui_photo_cache_hex8(const char *text, unsigned long *value)
{
    unsigned long out;
    int i;

    if (text == 0 || value == 0) {
        return 0;
    }
    out = 0UL;
    for (i = 0; i < 8; ++i) {
        unsigned long digit;
        char c;

        c = text[i];
        if (c >= '0' && c <= '9') {
            digit = (unsigned long)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = (unsigned long)(c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            digit = (unsigned long)(c - 'A' + 10);
        } else {
            return 0;
        }
        out = (out << 4) | digit;
    }
    *value = out;
    return 1;
}

static void tg_gui_photo_cache_parse_id(const char *name,
                                        unsigned long *id_hi,
                                        unsigned long *id_lo)
{
    unsigned long hi;
    unsigned long lo;

    if (id_hi != 0) {
        *id_hi = 0UL;
    }
    if (id_lo != 0) {
        *id_lo = 0UL;
    }
    if (name == 0 || strlen(name) < 20UL ||
        strncmp(name, "tgph", 4UL) != 0 ||
        !tg_gui_photo_cache_hex8(name + 4, &hi) ||
        !tg_gui_photo_cache_hex8(name + 12, &lo)) {
        return;
    }
    if (id_hi != 0) {
        *id_hi = hi;
    }
    if (id_lo != 0) {
        *id_lo = lo;
    }
}

static const char *tg_gui_photo_cache_basename(const char *path)
{
    const char *base;
    const char *p;

    base = path;
    if (path == 0) {
        return "";
    }
    for (p = path; *p != '\0'; ++p) {
        if (*p == '/' || *p == ':') {
            base = p + 1;
        }
    }
    return base;
}

static int tg_gui_photo_cache_find(const char *name)
{
    int i;

    for (i = 0; i < tg_gui_photo_disk_cache.count; ++i) {
        if (strcmp(tg_gui_photo_disk_cache.meta[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static int tg_gui_photo_cache_reserve(int need)
{
    tg_gui_photo_cache_item *new_items;
    tg_gui_photo_cache_meta *new_meta;
    int capacity;

    if (need <= tg_gui_photo_disk_cache.capacity) {
        return 1;
    }
    capacity = tg_gui_photo_disk_cache.capacity > 0
                   ? tg_gui_photo_disk_cache.capacity * 2 : 32;
    while (capacity < need) {
        capacity *= 2;
    }
    new_items = (tg_gui_photo_cache_item *)malloc(
        (size_t)capacity * sizeof(*new_items));
    new_meta = (tg_gui_photo_cache_meta *)malloc(
        (size_t)capacity * sizeof(*new_meta));
    if (new_items == 0 || new_meta == 0) {
        free(new_items);
        free(new_meta);
        return 0;
    }
    if (tg_gui_photo_disk_cache.count > 0) {
        memcpy(new_items, tg_gui_photo_disk_cache.items,
               (size_t)tg_gui_photo_disk_cache.count * sizeof(*new_items));
        memcpy(new_meta, tg_gui_photo_disk_cache.meta,
               (size_t)tg_gui_photo_disk_cache.count * sizeof(*new_meta));
    }
    free(tg_gui_photo_disk_cache.items);
    free(tg_gui_photo_disk_cache.meta);
    tg_gui_photo_disk_cache.items = new_items;
    tg_gui_photo_disk_cache.meta = new_meta;
    tg_gui_photo_disk_cache.capacity = capacity;
    return 1;
}

#if defined(TG_GUI_DEVICES_APART)
/* Used now. The file is told too, a little later, so that the next run
   knows; once a day is enough. */
static void tg_gui_photo_cache_date(int at, unsigned long file_days)
{
    tg_gui_photo_cache_item *item = &tg_gui_photo_disk_cache.items[at];
    struct DateStamp now;

    DateStamp(&now);
    item->days = (unsigned long)now.ds_Days;
    item->minutes = (unsigned long)now.ds_Minute;
    item->ticks = (unsigned long)now.ds_Tick;
    if (file_days < item->days) {
        tg_gui_photo_disk_cache.meta[at].dated = 1;
        tg_gui_photo_disk_cache.dates = 1;
    }
}
#endif

static int tg_gui_photo_cache_upsert(const char *name, unsigned long bytes,
                                     const struct DateStamp *stamp)
{
    int at;
    tg_gui_photo_cache_item *item;
    tg_gui_photo_cache_meta *meta;
#if defined(TG_GUI_DEVICES_APART)
    int early = 0; /* it was shown before the scan came to it */

    if (name != 0 && tg_gui_window_picture_drawer(name) == 0) {
        return 1; /* somebody else's: not counted, never deleted */
    }
#endif

    if (name == 0 || name[0] == '\0' ||
        strlen(name) >= TG_GUI_PHOTO_CACHE_NAME_MAX) {
        return 0;
    }
    at = tg_gui_photo_cache_find(name);
    if (at < 0) {
        if (!tg_gui_photo_cache_reserve(tg_gui_photo_disk_cache.count + 1)) {
            return 0;
        }
        at = tg_gui_photo_disk_cache.count++;
        memset(&tg_gui_photo_disk_cache.items[at], 0,
               sizeof(tg_gui_photo_disk_cache.items[at]));
        memset(&tg_gui_photo_disk_cache.meta[at], 0,
               sizeof(tg_gui_photo_disk_cache.meta[at]));
        strcpy(tg_gui_photo_disk_cache.meta[at].name, name);
        tg_gui_photo_cache_parse_id(
            name, &tg_gui_photo_disk_cache.meta[at].id_hi,
            &tg_gui_photo_disk_cache.meta[at].id_lo);
    } else if (tg_gui_photo_disk_cache.items[at].bytes <=
               tg_gui_photo_disk_cache.total_bytes) {
        tg_gui_photo_disk_cache.total_bytes -=
            (unsigned long long)tg_gui_photo_disk_cache.items[at].bytes;
    } else {
        tg_gui_photo_disk_cache.total_bytes = 0ULL;
    }
    item = &tg_gui_photo_disk_cache.items[at];
    meta = &tg_gui_photo_disk_cache.meta[at];
#if defined(TG_GUI_DEVICES_APART)
    early = item->bytes == 0UL && item->days != 0UL;
#endif
    item->bytes = bytes;
    item->days = stamp != 0 ? (unsigned long)stamp->ds_Days : 0UL;
    item->minutes = stamp != 0 ? (unsigned long)stamp->ds_Minute : 0UL;
    item->ticks = stamp != 0 ? (unsigned long)stamp->ds_Tick : 0UL;
    item->protected_entry = 0;
    item->remove = 0;
    meta->delete_failures = 0;
#if defined(TG_GUI_DEVICES_APART)
    if (early) {
        tg_gui_photo_cache_date(at, item->days);
    }
#endif
    tg_gui_photo_disk_cache.total_bytes += (unsigned long long)bytes;
    if (tg_gui_photo_disk_cache.scan_complete &&
        tg_gui_photo_disk_cache.limit_bytes != 0ULL &&
        tg_gui_photo_disk_cache.total_bytes >
            tg_gui_photo_disk_cache.limit_bytes) {
        tg_gui_photo_disk_cache.prune_pending = 1;
    }
    return 1;
}

static void tg_gui_photo_cache_remove_at(int at)
{
    if (at < 0 || at >= tg_gui_photo_disk_cache.count) {
        return;
    }
    if (tg_gui_photo_disk_cache.items[at].bytes <=
        tg_gui_photo_disk_cache.total_bytes) {
        tg_gui_photo_disk_cache.total_bytes -=
            (unsigned long long)tg_gui_photo_disk_cache.items[at].bytes;
    } else {
        tg_gui_photo_disk_cache.total_bytes = 0ULL;
    }
    if (at + 1 < tg_gui_photo_disk_cache.count) {
        memmove(&tg_gui_photo_disk_cache.items[at],
                &tg_gui_photo_disk_cache.items[at + 1],
                (size_t)(tg_gui_photo_disk_cache.count - at - 1) *
                    sizeof(tg_gui_photo_disk_cache.items[0]));
        memmove(&tg_gui_photo_disk_cache.meta[at],
                &tg_gui_photo_disk_cache.meta[at + 1],
                (size_t)(tg_gui_photo_disk_cache.count - at - 1) *
                    sizeof(tg_gui_photo_disk_cache.meta[0]));
    }
    --tg_gui_photo_disk_cache.count;
}

static void tg_gui_photo_cache_scan_finish(void)
{
    if (tg_gui_photo_disk_cache.directory != (BPTR)0) {
        UnLock(tg_gui_photo_disk_cache.directory);
        tg_gui_photo_disk_cache.directory = (BPTR)0;
    }
#if defined(TG_GUI_DEVICES_APART)
    if (!tg_gui_photo_disk_cache.avatars &&
        !tg_gui_photo_disk_cache.scan_failed) {
        tg_gui_photo_disk_cache.avatars = 1;
        tg_gui_photo_disk_cache.directory =
            Lock((CONST_STRPTR)"avatars", ACCESS_READ);
        if (tg_gui_photo_disk_cache.directory != (BPTR)0) {
            if (TG_GUI_DOS_EXAMINE(tg_gui_photo_disk_cache.directory,
                                   &tg_gui_photo_disk_cache.fib) &&
                tg_gui_photo_disk_cache.fib.fib_DirEntryType >= 0) {
                return; /* the next ticks read it */
            }
            UnLock(tg_gui_photo_disk_cache.directory);
            tg_gui_photo_disk_cache.directory = (BPTR)0;
            tg_gui_photo_disk_cache.scan_failed = 1;
        }
    }
#endif
    tg_gui_photo_disk_cache.scan_complete = 1;
    if (!tg_gui_photo_disk_cache.scan_failed &&
        tg_gui_photo_disk_cache.limit_bytes != 0ULL &&
        tg_gui_photo_disk_cache.total_bytes >
            tg_gui_photo_disk_cache.limit_bytes) {
        tg_gui_photo_disk_cache.prune_pending = 1;
    }
    if (tg_gui_log_is_enabled()) {
        char line[96];

        sprintf(line, "photo cache: scan done files=%d MB=%lu%s",
                tg_gui_photo_disk_cache.count,
                (unsigned long)(tg_gui_photo_disk_cache.total_bytes /
                                (1024ULL * 1024ULL)),
                tg_gui_photo_disk_cache.scan_failed ? " incomplete" : "");
        tg_gui_log(line);
    }
}

void tg_gui_photo_cache_begin(unsigned long limit_mb)
{
    memset(&tg_gui_photo_disk_cache, 0, sizeof(tg_gui_photo_disk_cache));
    tg_gui_photo_disk_cache.active = 1;
    tg_gui_photo_disk_cache.limit_bytes =
        limit_mb == TG_GUI_PHOTO_CACHE_UNLIMITED_MB
            ? 0ULL
            : (unsigned long long)limit_mb * 1024ULL * 1024ULL;
    tg_gui_photo_disk_cache.directory =
        Lock((CONST_STRPTR)"photos", ACCESS_READ);
    if (tg_gui_photo_disk_cache.directory == (BPTR)0) {
        tg_gui_photo_cache_scan_finish();
    } else if (!TG_GUI_DOS_EXAMINE(tg_gui_photo_disk_cache.directory,
                                   &tg_gui_photo_disk_cache.fib) ||
               tg_gui_photo_disk_cache.fib.fib_DirEntryType < 0) {
        tg_gui_photo_disk_cache.scan_failed = 1;
        tg_gui_photo_cache_scan_finish();
    }
}

/* Log out: the files of a cache drawer removed, the drawer kept. The names
   are gathered a batch at a time and deleted after the scan, since a
   directory is not to change under ExNext; files that would not go
   (protected, in use) are passed over in the next scans, which go on to
   the rest. */
void tg_gui_window_clear_drawer(const char *drawer)
{
    static char names[16][120];
    struct FileInfoBlock *fib;
    int rounds;
    int skip = 0;

    if (drawer == 0 || drawer[0] == '\0' || strlen(drawer) > 8U) {
        return;
    }
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, 0);
    if (fib == 0) {
        return;
    }
    for (rounds = 0; rounds < 1000; ++rounds) {
        BPTR lock = Lock((CONST_STRPTR)drawer, ACCESS_READ);
        int count = 0;
        int deleted = 0;
        int i;

        if (lock == (BPTR)0) {
            break;
        }
        if (TG_GUI_DOS_EXAMINE(lock, fib) && fib->fib_DirEntryType >= 0) {
            int seen = 0;

            while (count < 16 && TG_GUI_DOS_EXNEXT(lock, fib)) {
                if (fib->fib_DirEntryType < 0 && seen++ >= skip) {
                    sprintf(names[count++], "%s/%.107s", drawer,
                            (const char *)fib->fib_FileName);
                }
            }
        }
        UnLock(lock);
        for (i = 0; i < count; ++i) {
            if (remove(names[i]) == 0) {
                ++deleted;
            }
        }
        skip += count - deleted; /* those stay first in the next scans */
        if (count < 16) {
            break;
        }
    }
    FreeDosObject(DOS_FIB, fib);
#if defined(TG_GUI_DEVICES_APART)
    for (rounds = tg_gui_photo_disk_cache.count - 1; rounds >= 0; --rounds) {
        const char *of = tg_gui_window_picture_drawer(
            tg_gui_photo_disk_cache.meta[rounds].name);

        if (of != 0 && strcmp(of, drawer) == 0) {
            tg_gui_photo_cache_remove_at(rounds);
        }
    }
#endif
}

void tg_gui_photo_cache_end(void)
{
    if (tg_gui_photo_disk_cache.clear_pending) {
        tg_gui_session_photo_cache_clear_finish();
    }
    if (tg_gui_photo_disk_cache.directory != (BPTR)0) {
        UnLock(tg_gui_photo_disk_cache.directory);
    }
    free(tg_gui_photo_disk_cache.items);
    free(tg_gui_photo_disk_cache.meta);
    memset(&tg_gui_photo_disk_cache, 0, sizeof(tg_gui_photo_disk_cache));
}

void tg_gui_window_photo_cache_file_changed(const char *path)
{
    BPTR lock;
    struct FileInfoBlock fib;
    const char *name;

#if defined(TG_GUI_DEVICES_APART)
    if (path == 0 || strncmp(path, "avatars/", 8UL) != 0) {
        ++tg_gui_draw_pictures_gen; /* the avatars have their own */
    }
#else
    ++tg_gui_draw_pictures_gen;
#endif
    if (!tg_gui_photo_disk_cache.active || path == 0) {
        return;
    }
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock == (BPTR)0) {
        tg_gui_window_photo_cache_file_removed(path);
        return;
    }
    memset(&fib, 0, sizeof(fib));
    if (TG_GUI_DOS_EXAMINE(lock, &fib) && fib.fib_DirEntryType < 0) {
        name = tg_gui_photo_cache_basename(path);
        (void)tg_gui_photo_cache_upsert(
            name, fib.fib_Size > 0 ? (unsigned long)fib.fib_Size : 0UL,
            &fib.fib_Date);
    }
    UnLock(lock);
}

void tg_gui_window_photo_cache_file_removed(const char *path)
{
    int at;

    if (!tg_gui_photo_disk_cache.active || path == 0) {
        return;
    }
    at = tg_gui_photo_cache_find(tg_gui_photo_cache_basename(path));
    if (at >= 0) {
        tg_gui_photo_cache_remove_at(at);
    }
}

#if defined(TG_GUI_DEVICES_APART)
void tg_gui_window_photo_cache_file_used(const char *path)
{
    static struct DateStamp none;
    const char *name;
    const char *drawer;
    int at;

    if (!tg_gui_photo_disk_cache.active || path == 0) {
        return;
    }
    name = tg_gui_photo_cache_basename(path);
    drawer = tg_gui_window_picture_drawer(name);
    if (drawer == 0 || strncmp(path, drawer, strlen(drawer)) != 0 ||
        path[strlen(drawer)] != '/') {
        return; /* a file of the user's own */
    }
    at = tg_gui_photo_cache_find(name);
    if (at < 0) {
        if (tg_gui_photo_disk_cache.scan_complete ||
            !tg_gui_photo_cache_upsert(name, 0UL, &none) ||
            (at = tg_gui_photo_cache_find(name)) < 0) {
            return;
        }
        tg_gui_photo_disk_cache.items[at].days = ~0UL; /* not known yet */
    }
    tg_gui_photo_cache_date(at, tg_gui_photo_disk_cache.items[at].days);
}

/* A few files a turn get the date they were used. */
static void tg_gui_photo_cache_dates_tick(void)
{
    int done = 0;
    int i;

    for (i = 0; i < tg_gui_photo_disk_cache.count; ++i) {
        tg_gui_photo_cache_meta *meta = &tg_gui_photo_disk_cache.meta[i];
        const tg_gui_photo_cache_item *item =
            &tg_gui_photo_disk_cache.items[i];
        struct DateStamp stamp;
        char path[144];

        if (!meta->dated) {
            continue;
        }
        if (done == TG_GUI_PHOTO_CACHE_DATES_PER_TICK) {
            return;
        }
        ++done;
        meta->dated = 0;
        stamp.ds_Days = (LONG)item->days;
        stamp.ds_Minute = (LONG)item->minutes;
        stamp.ds_Tick = (LONG)item->ticks;
        sprintf(path, "%s/%s", tg_gui_window_picture_drawer(meta->name),
                meta->name);
        (void)SetFileDate((CONST_STRPTR)path, &stamp);
    }
    tg_gui_photo_disk_cache.dates = 0;
}

int tg_gui_photo_cache_used_kb(unsigned long *kb)
{
    *kb = (unsigned long)(tg_gui_photo_disk_cache.total_bytes / 1024ULL);
    return tg_gui_photo_disk_cache.active &&
           tg_gui_photo_disk_cache.scan_complete &&
           !tg_gui_photo_disk_cache.scan_failed;
}
#endif

static void tg_gui_photo_cache_visibility_changed(void)
{
    if (tg_gui_photo_disk_cache.active &&
        tg_gui_photo_disk_cache.scan_complete &&
        !tg_gui_photo_disk_cache.scan_failed &&
        !tg_gui_photo_disk_cache.clear_pending &&
        tg_gui_photo_disk_cache.limit_bytes != 0ULL &&
        tg_gui_photo_disk_cache.total_bytes >
            tg_gui_photo_disk_cache.limit_bytes) {
        tg_gui_photo_disk_cache.prune_pending = 1;
    }
}

int tg_gui_photo_cache_pending(void)
{
    return tg_gui_photo_disk_cache.active &&
           (!tg_gui_photo_disk_cache.scan_complete ||
#if defined(TG_GUI_DEVICES_APART)
            tg_gui_photo_disk_cache.dates ||
#endif
            tg_gui_photo_disk_cache.prune_pending ||
            tg_gui_photo_disk_cache.clear_pending);
}

static void tg_gui_photo_cache_update_protection(
    const tg_gui_photo_viewer *viewer)
{
    int i;

    for (i = 0; i < tg_gui_photo_disk_cache.count; ++i) {
        tg_gui_photo_cache_meta *meta;
        int protect;

        meta = &tg_gui_photo_disk_cache.meta[i];
        protect = meta->delete_failures >= 3U;
        if (!protect && (meta->id_hi != 0UL || meta->id_lo != 0UL)) {
            protect = tg_gui_photo_visible_priority(meta->id_hi,
                                                    meta->id_lo) >= 0;
            if (!protect && viewer != 0 && viewer->ctx.window != 0) {
                protect = viewer->slot.id_hi == meta->id_hi &&
                          viewer->slot.id_lo == meta->id_lo;
            }
        }
        tg_gui_photo_disk_cache.items[i].protected_entry = protect;
    }
}

static int tg_gui_photo_cache_delete_entry(int at)
{
    char path[144];

    if (at < 0 || at >= tg_gui_photo_disk_cache.count) {
        return 0;
    }
#if defined(TG_GUI_DEVICES_APART)
    {
        const char *name = tg_gui_photo_disk_cache.meta[at].name;
        const char *drawer = tg_gui_window_picture_drawer(name);
        unsigned long hi;
        unsigned long lo;

        if (drawer == 0) {
            return 1;
        }
        sprintf(path, "%s/%s", drawer, name);
        if (remove(path) == 0) {
            if (strcmp(drawer, "avatars") == 0 &&
                strcmp(name + strlen(name) - 4U, ".jpg") == 0 &&
                tg_gui_photo_cache_hex8(name + 4, &hi) &&
                tg_gui_photo_cache_hex8(name + 12, &lo)) {
                strcpy(path + strlen(path) - 4U, ".pid"); /* its number */
                (void)remove(path);
                tg_gui_session_avatar_gone(hi, lo);
            }
            return 1;
        }
    }
#else
    sprintf(path, "photos/%s", tg_gui_photo_disk_cache.meta[at].name);
    if (remove(path) == 0) {
        return 1;
    }
#endif
    /* A file may have disappeared outside the client after the one startup
       scan. Treat that as already removed instead of retaining stale bytes. */
    {
        FILE *probe;

        probe = fopen(path, "rb");
        if (probe == 0) {
            return 1;
        }
        fclose(probe);
    }
    if (tg_gui_photo_disk_cache.meta[at].delete_failures < 255U) {
        ++tg_gui_photo_disk_cache.meta[at].delete_failures;
    }
    return 0;
}

static int tg_gui_photo_cache_scan_tick(void)
{
    int steps;

    if (tg_gui_photo_disk_cache.scan_complete) {
        return 0;
    }
    steps = 0;
    while (steps < TG_GUI_PHOTO_CACHE_SCAN_PER_TICK) {
        if (!TG_GUI_DOS_EXNEXT(tg_gui_photo_disk_cache.directory,
                               &tg_gui_photo_disk_cache.fib)) {
            tg_gui_photo_cache_scan_finish();
            break;
        }
        if (tg_gui_photo_disk_cache.fib.fib_DirEntryType < 0 &&
            !tg_gui_photo_cache_upsert(
                (const char *)tg_gui_photo_disk_cache.fib.fib_FileName,
                tg_gui_photo_disk_cache.fib.fib_Size > 0
                    ? (unsigned long)tg_gui_photo_disk_cache.fib.fib_Size
                    : 0UL,
                &tg_gui_photo_disk_cache.fib.fib_Date)) {
            tg_gui_photo_disk_cache.scan_failed = 1;
            tg_gui_photo_cache_scan_finish();
            break;
        }
        ++steps;
    }
    return steps > 0;
}

static int tg_gui_photo_cache_prune_tick(const tg_gui_photo_viewer *viewer)
{
    unsigned long planned;
    int deleted;
    int i;

    if (!tg_gui_photo_disk_cache.scan_complete ||
        !tg_gui_photo_disk_cache.prune_pending ||
        tg_gui_photo_disk_cache.clear_pending) {
        return 0;
    }
    tg_gui_photo_cache_update_protection(viewer);
    (void)tg_gui_photo_cache_prune_plan(
        tg_gui_photo_disk_cache.items, tg_gui_photo_disk_cache.count,
        tg_gui_photo_disk_cache.limit_bytes,
        TG_GUI_PHOTO_CACHE_DELETE_PER_TICK, &planned);
#if defined(TG_GUI_DEVICES_APART)
    /* only those chosen are looked for in the window; another plan without
       the ones that stay */
    for (i = 0; i < tg_gui_photo_disk_cache.count; ++i) {
        if (tg_gui_photo_disk_cache.items[i].remove &&
            TG_GUI_PHOTO_CACHE_STAYS(i)) {
            tg_gui_photo_disk_cache.items[i].protected_entry = 1;
            (void)tg_gui_photo_cache_prune_plan(
                tg_gui_photo_disk_cache.items, tg_gui_photo_disk_cache.count,
                tg_gui_photo_disk_cache.limit_bytes,
                TG_GUI_PHOTO_CACHE_DELETE_PER_TICK, &planned);
            i = -1;
        }
    }
#endif
    if (planned == 0UL) {
        tg_gui_photo_disk_cache.prune_pending = 0;
        return 0;
    }
    deleted = 0;
    i = 0;
    while (i < tg_gui_photo_disk_cache.count &&
           deleted < TG_GUI_PHOTO_CACHE_DELETE_PER_TICK) {
        if (!tg_gui_photo_disk_cache.items[i].remove) {
            ++i;
            continue;
        }
        if (tg_gui_photo_cache_delete_entry(i)) {
            tg_gui_photo_cache_remove_at(i);
            ++deleted;
        } else {
            tg_gui_photo_disk_cache.items[i].remove = 0;
            ++i;
        }
    }
    tg_gui_photo_disk_cache.prune_pending =
        tg_gui_photo_disk_cache.limit_bytes != 0ULL &&
        tg_gui_photo_disk_cache.total_bytes >
            tg_gui_photo_disk_cache.limit_bytes;
    return deleted > 0;
}

static void tg_gui_photo_cache_cancel_slot_work(tg_gui_photo_slot *slot,
                                                int keep_frame)
{
    int has_frame;

    if (slot == 0) {
        return;
    }
    has_frame = slot->w > 0 && slot->h > 0 &&
                ((slot->rgb != 0 && slot->ready_rows >= slot->h) ||
                 (slot->pen != 0 && slot->pen_rows >= slot->h));
    if (!keep_frame || !has_frame) {
        tg_gui_photo_slot_clear(slot);
        return;
    }
    if (slot->canonical_file != 0) {
        fclose(slot->canonical_file);
        slot->canonical_file = 0;
    }
    tg_image_jpeg_decoder_destroy(slot->decoder);
    slot->decoder = 0;
    free(slot->jpeg);
    slot->jpeg = 0;
    slot->jpeg_len = 0UL;
    free(slot->stage_pen);
    slot->stage_pen = 0;
    free(slot->stage_rgb);
    slot->stage_rgb = 0;
    slot->stage_ready_rows = 0;
    slot->stage_pen_rows = 0;
    slot->decode_done = 0;
    slot->canonical_size = 0UL;
    slot->canonical_loaded = 0UL;
    slot->canonical_from_disk = 0;
    slot->state = 1;
    tg_gui_photo_pipeline_release(slot);
}

static void tg_gui_photo_cache_prepare_slots_for_clear(
    tg_gui_photo_viewer *viewer)
{
    int i;

    for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
        tg_gui_photo_slot *slot;
        int visible;

        slot = &tg_gui_photo_slots[i];
        visible = slot->state != 0 &&
                  tg_gui_photo_visible_priority(slot->id_hi,
                                                slot->id_lo) >= 0;
        if (!visible) {
            tg_gui_photo_slot_clear(slot);
        } else if (slot->state == 2) {
            tg_gui_photo_cache_cancel_slot_work(slot, 1);
        }
    }
    tg_gui_photo_request_count = 0;
    if (viewer != 0 && viewer->ctx.window != 0 && viewer->slot.state == 2) {
        unsigned long id_hi;
        unsigned long id_lo;

        id_hi = viewer->slot.id_hi;
        id_lo = viewer->slot.id_lo;
        tg_gui_photo_cache_cancel_slot_work(&viewer->slot, 1);
        if (viewer->slot.state == 0) {
            viewer->slot.id_hi = id_hi;
            viewer->slot.id_lo = id_lo;
        }
    }
    tg_gui_photo_decode_gate_reset(&tg_gui_photo_decode_pipeline);
}

void tg_gui_photo_cache_request_clear(tg_gui_state *state,
                                      tg_gui_photo_viewer *viewer)
{
    int i;

    if (!tg_gui_photo_disk_cache.active ||
        tg_gui_photo_disk_cache.clear_pending) {
        return;
    }
    tg_gui_session_photo_cache_clear_prepare();
    tg_gui_photo_cache_prepare_slots_for_clear(viewer);
    for (i = 0; i < tg_gui_photo_disk_cache.count; ++i) {
        tg_gui_photo_disk_cache.meta[i].delete_failures = 0;
    }
    tg_gui_photo_disk_cache.clear_pending = 1;
    tg_gui_photo_disk_cache.prune_pending = 0;
    tg_gui_photo_disk_cache.clear_files = 0UL;
    tg_gui_photo_disk_cache.clear_bytes = 0ULL;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CLEARING_PHOTO_CACHE));
}

static int tg_gui_photo_cache_clear_tick(tg_gui_state *state)
{
    int deleted;
    int i;
    int retryable;
#if defined(TG_GUI_DEVICES_APART)
    int left = 0;
#else
#define left tg_gui_photo_disk_cache.count
#endif

    if (!tg_gui_photo_disk_cache.clear_pending ||
        !tg_gui_photo_disk_cache.scan_complete) {
        return 0;
    }
    deleted = 0;
    i = 0;
    while (i < tg_gui_photo_disk_cache.count &&
           deleted < TG_GUI_PHOTO_CACHE_DELETE_PER_TICK) {
        unsigned long bytes;

#if defined(TG_GUI_DEVICES_APART)
        if (TG_GUI_PHOTO_CACHE_STAYS(i)) {
            ++i;
            continue;
        }
#endif
        bytes = tg_gui_photo_disk_cache.items[i].bytes;
        if (tg_gui_photo_cache_delete_entry(i)) {
            ++tg_gui_photo_disk_cache.clear_files;
            tg_gui_photo_disk_cache.clear_bytes +=
                (unsigned long long)bytes;
            tg_gui_photo_cache_remove_at(i);
            ++deleted;
        } else {
            ++i;
        }
    }
    retryable = 0;
    for (i = 0; i < tg_gui_photo_disk_cache.count; ++i) {
#if defined(TG_GUI_DEVICES_APART)
        if (TG_GUI_PHOTO_CACHE_STAYS(i)) {
            continue;
        }
        ++left;
#endif
        if (tg_gui_photo_disk_cache.meta[i].delete_failures < 3U) {
            retryable = 1;
            break;
        }
    }
    if (left == 0 || !retryable) {
        char line[64];

        if (tg_gui_photo_disk_cache.scan_failed) {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_PHOTO_CACHE_CLEAR_INCOMPLETE_DIRECTORY));
        } else if (left == 0) {
            unsigned long mb;
            unsigned long tenth;
            unsigned long long remain;

            mb = (unsigned long)(tg_gui_photo_disk_cache.clear_bytes /
                                 (1024ULL * 1024ULL));
            remain = tg_gui_photo_disk_cache.clear_bytes %
                     (1024ULL * 1024ULL);
            tenth = (unsigned long)((remain * 10ULL + 512ULL * 1024ULL) /
                                    (1024ULL * 1024ULL));
            if (tenth >= 10UL) {
                ++mb;
                tenth = 0UL;
            }
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_PHOTO_CACHE_CLEARED_LU_FILES),
                    tg_gui_photo_disk_cache.clear_files, mb, tenth);
        } else {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_PHOTO_CACHE_CLEAR_INCOMPLETE_D),
                    left);
        }
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_photo_disk_cache.clear_pending = 0;
        tg_gui_photo_disk_cache.prune_pending =
            !tg_gui_photo_disk_cache.scan_failed &&
            tg_gui_photo_disk_cache.limit_bytes != 0ULL &&
            tg_gui_photo_disk_cache.total_bytes >
                tg_gui_photo_disk_cache.limit_bytes;
        tg_gui_session_photo_cache_clear_finish();
        return 1;
    }
    return 0;
}
#if !defined(TG_GUI_DEVICES_APART)
#undef left
#endif

int tg_gui_photo_cache_maintenance_tick(
    tg_gui_state *state, const tg_gui_photo_viewer *viewer)
{
    int status_changed;

    status_changed = 0;
    if (!tg_gui_photo_disk_cache.scan_complete) {
        (void)tg_gui_photo_cache_scan_tick();
    }
#if defined(TG_GUI_DEVICES_APART)
    if (tg_gui_photo_disk_cache.dates) {
        tg_gui_photo_cache_dates_tick();
    }
#endif
    if (tg_gui_photo_disk_cache.clear_pending) {
        status_changed = tg_gui_photo_cache_clear_tick(state);
    } else {
        (void)tg_gui_photo_cache_prune_tick(viewer);
    }
    return status_changed;
}

void tg_gui_photo_cache_set_limit(unsigned long limit_mb)
{
    tg_gui_photo_disk_cache.limit_bytes =
        limit_mb == TG_GUI_PHOTO_CACHE_UNLIMITED_MB
            ? 0ULL
            : (unsigned long long)limit_mb * 1024ULL * 1024ULL;
    tg_gui_photo_disk_cache.prune_pending =
        tg_gui_photo_disk_cache.scan_complete &&
        !tg_gui_photo_disk_cache.scan_failed &&
        tg_gui_photo_disk_cache.limit_bytes != 0ULL &&
        tg_gui_photo_disk_cache.total_bytes >
            tg_gui_photo_disk_cache.limit_bytes;
}

/* A transient fetch failure clears the session queue but must not leave the
   already painted placeholder inert forever. Re-offer current viewport demand
   on later photo ticks; duplicate/active/cache checks keep this O(visible). */
void tg_gui_photo_reoffer_visible(void)
{
    int i;

    for (i = 0; i < tg_gui_photo_visible_count; ++i) {
        (void)tg_gui_session_request_inline_photo(
            tg_gui_photo_visible_ids[i].id_hi,
            tg_gui_photo_visible_ids[i].id_lo);
    }
}

int tg_gui_photo_decode_pending(const tg_gui_photo_viewer *viewer)
{
    int i;

    if (tg_gui_photo_request_count > 0) {
        return 1;
    }
    for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
        if (tg_gui_photo_slots[i].state == 2) {
            return 1;
        }
    }
    return viewer != 0 && viewer->ctx.window != 0 &&
           (viewer->slot.id_hi != 0UL || viewer->slot.id_lo != 0UL) &&
           (viewer->slot.state == 0 || viewer->slot.state == 2 ||
            viewer->slot.preview_only);
}

static void tg_gui_photo_slot_touch(tg_gui_photo_slot *slot)
{
    if (slot == 0) {
        return;
    }
    ++tg_gui_photo_use_clock;
    if (tg_gui_photo_use_clock == 0UL) {
        tg_gui_photo_use_clock = 1UL;
    }
    slot->last_use = tg_gui_photo_use_clock;
}

static tg_gui_photo_slot *tg_gui_photo_slot_claim(unsigned long id_hi,
                                                  unsigned long id_lo)
{
    tg_gui_photo_slot *slot;
    int states[TG_GUI_PHOTO_SLOTS];
    unsigned char visible[TG_GUI_PHOTO_SLOTS];
    unsigned long last_use[TG_GUI_PHOTO_SLOTS];
    int i;
    int chosen;

    slot = 0;
    for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
        if (tg_gui_photo_slots[i].state != 0 &&
            tg_gui_photo_slots[i].id_hi == id_hi &&
            tg_gui_photo_slots[i].id_lo == id_lo) {
            tg_gui_photo_slot_touch(&tg_gui_photo_slots[i]);
            return &tg_gui_photo_slots[i];
        }
    }
    for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
        states[i] = tg_gui_photo_slots[i].state;
        visible[i] = (unsigned char)(
            states[i] > 0 &&
            tg_gui_photo_visible_priority(tg_gui_photo_slots[i].id_hi,
                                          tg_gui_photo_slots[i].id_lo) >= 0);
        last_use[i] = tg_gui_photo_slots[i].last_use;
    }
    chosen = tg_gui_photo_cache_choose_slot(states, visible, last_use,
                                            TG_GUI_PHOTO_SLOTS);
    if (chosen < 0) {
        return 0;
    }
    slot = &tg_gui_photo_slots[chosen];
    tg_gui_photo_slot_clear(slot);
    slot->id_hi = id_hi;
    slot->id_lo = id_lo;
    tg_gui_photo_slot_touch(slot);
    return slot;
}

static tg_gui_photo_slot *tg_gui_photo_slot_find(unsigned long id_hi,
                                                 unsigned long id_lo)
{
    int i;

    for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
        if (tg_gui_photo_slots[i].state != 0 &&
            tg_gui_photo_slots[i].id_hi == id_hi &&
            tg_gui_photo_slots[i].id_lo == id_lo) {
            return &tg_gui_photo_slots[i];
        }
    }
    return 0;
}

static void tg_gui_photo_request_offer(unsigned long id_hi,
                                       unsigned long id_lo,
                                       unsigned long source_w,
                                       unsigned long source_h)
{
    tg_gui_photo_slot *existing;
    int i;

    existing = tg_gui_photo_slot_find(id_hi, id_lo);
    if ((id_hi == 0UL && id_lo == 0UL) || source_w == 0UL || source_h == 0UL ||
        (existing != 0 && !existing->preview_only)) {
        return;
    }
    for (i = 0; i < tg_gui_photo_request_count; ++i) {
        if (tg_gui_photo_requests[i].id_hi == id_hi &&
            tg_gui_photo_requests[i].id_lo == id_lo) {
            tg_gui_photo_requests[i].source_w = source_w;
            tg_gui_photo_requests[i].source_h = source_h;
            return;
        }
    }
    if (tg_gui_photo_request_count >= TG_GUI_PHOTO_REQUESTS) {
        for (i = 1; i < TG_GUI_PHOTO_REQUESTS; ++i) {
            tg_gui_photo_requests[i - 1] = tg_gui_photo_requests[i];
        }
        tg_gui_photo_request_count = TG_GUI_PHOTO_REQUESTS - 1;
    }
    tg_gui_photo_requests[tg_gui_photo_request_count].id_hi = id_hi;
    tg_gui_photo_requests[tg_gui_photo_request_count].id_lo = id_lo;
    tg_gui_photo_requests[tg_gui_photo_request_count].source_w = source_w;
    tg_gui_photo_requests[tg_gui_photo_request_count].source_h = source_h;
    ++tg_gui_photo_request_count;
}

static void tg_gui_photo_request_remove_first(void)
{
    int i;

    if (tg_gui_photo_request_count <= 0) {
        return;
    }
    for (i = 1; i < tg_gui_photo_request_count; ++i) {
        tg_gui_photo_requests[i - 1] = tg_gui_photo_requests[i];
    }
    --tg_gui_photo_request_count;
}

static int tg_gui_photo_map_pen_rows(tg_gui_amiga_ctx *ctx,
                                     tg_gui_photo_slot *slot,
                                     const unsigned char *rgb,
                                     int width,
                                     int height,
                                     unsigned char **pen_grid,
                                     int ready_rows,
                                     int *mapped_rows,
                                     int max_rows)
{
    int end_row;
    int y;

    if (slot == 0 || rgb == 0 || pen_grid == 0 || mapped_rows == 0 ||
        width <= 0 || height <= 0 || max_rows <= 0) {
        return 0;
    }
    if (*pen_grid == 0) {
        unsigned long pixels;

        pixels = (unsigned long)width * (unsigned long)height;
        *pen_grid = (unsigned char *)malloc((size_t)pixels);
        if (*pen_grid == 0) {
            tg_gui_photo_diag("photo: pen map wait (no memory)");
            return 0;
        }
    }
    end_row = ready_rows;
    if (end_row > height) {
        end_row = height;
    }
    if (end_row > *mapped_rows + max_rows) {
        end_row = *mapped_rows + max_rows;
    }
    if (pen_grid == &slot->pen && end_row > *mapped_rows) {
        ++slot->pen_gen; /* the frame drawn from these pens is stale */
    }
    for (y = *mapped_rows; y < end_row; ++y) {
        int x;

        for (x = 0; x < width; ++x) {
            LONG p;

            p = tg_gui_photo_pen_for(
                ctx,
                rgb + ((((unsigned long)y * (unsigned long)width) +
                        (unsigned long)x) * 3UL), x, y);
            if (p == -1) {
                tg_gui_photo_diag("photo: pen map fail");
                return 0;
            }
            (*pen_grid)[(unsigned long)y * (unsigned long)width +
                        (unsigned long)x] = (unsigned char)p;
        }
    }
    if (end_row > *mapped_rows) {
        *mapped_rows = end_row;
        return 1;
    }
    return 0;
}

static int tg_gui_photo_next_quality_scale(const tg_gui_photo_slot *slot)
{
    if (slot == 0 || slot->pass_scale <= slot->final_scale) {
        return TG_IMAGE_JPEG_SCALE_AUTO;
    }
    if (slot->pass_scale == 3 && slot->final_scale < 2) {
        return 2; /* 1/8 -> 1/4 before the finest useful scale */
    }
    return slot->final_scale;
}

static int tg_gui_photo_begin_quality_pass(tg_gui_photo_slot *slot,
                                           int decode_cap,
                                           int requested_scale,
                                           int bilinear_upscale,
                                           int *actual_scale,
                                           int *decode_rc)
{
    unsigned long pixels;

    if (slot == 0 || slot->jpeg == 0 ||
        slot->decode_w <= 0 || slot->decode_h <= 0) {
        return 0;
    }
    pixels = (unsigned long)slot->decode_w * (unsigned long)slot->decode_h;
    free(slot->stage_pen);
    slot->stage_pen = 0;
    slot->stage_pen_rows = 0;
    slot->stage_ready_rows = 0;
    slot->decode_done = 0;
    if (slot->stage_rgb == 0) {
        slot->stage_rgb = (unsigned char *)calloc((size_t)pixels, 3U);
    } else {
        memset(slot->stage_rgb, 0, (size_t)pixels * 3U);
    }
    if (slot->stage_rgb == 0) {
        if (decode_rc != 0) {
            *decode_rc = 2;
        }
        return 0;
    }
    slot->decoder = bilinear_upscale
        ? tg_image_jpeg_decoder_begin_scale_bilinear(
              slot->jpeg, slot->jpeg_len, slot->stage_rgb,
              slot->decode_w, slot->decode_h, decode_cap, requested_scale,
              actual_scale, decode_rc)
        : tg_image_jpeg_decoder_begin_scale(
              slot->jpeg, slot->jpeg_len, slot->stage_rgb,
              slot->decode_w, slot->decode_h, decode_cap, requested_scale,
              actual_scale, decode_rc);
    return slot->decoder != 0;
}

int tg_gui_photo_begin_quality_sequence(tg_gui_photo_slot *slot,
                                        int decode_cap,
                                        int *decode_rc)
{
    int actual_scale;

    actual_scale = TG_IMAGE_JPEG_SCALE_AUTO;
    if (!tg_gui_photo_begin_quality_pass(
            slot, decode_cap, TG_IMAGE_JPEG_SCALE_AUTO,
            1, &actual_scale, decode_rc)) {
        return 0;
    }
    slot->final_scale = actual_scale;
    slot->pass_scale = actual_scale;
    if (actual_scale < 3) {
        tg_image_jpeg_decoder_destroy(slot->decoder);
        slot->decoder = 0;
        if (!tg_gui_photo_begin_quality_pass(slot, decode_cap, 3, 0,
                                             &actual_scale, decode_rc)) {
            return 0;
        }
        slot->pass_scale = actual_scale;
    }
    return 1;
}

static int tg_gui_photo_finish_quality_sequence(tg_gui_photo_slot *slot,
                                                int viewer_scope)
{
    int scope;

    scope = viewer_scope ? TG_GUI_PHOTO_SCOPE_VIEWER
                         : TG_GUI_PHOTO_SCOPE_INLINE;
    if (slot == 0 || !tg_gui_photo_pipeline_owns(slot, scope)) {
        return 0;
    }
    slot->quality_done = 1;
    slot->state = 1;
    free(slot->jpeg);
    slot->jpeg = 0;
    slot->jpeg_len = 0UL;
    tg_gui_photo_pipeline_release(slot);
    return 1;
}

static void tg_gui_photo_canonical_load_abort(tg_gui_photo_slot *slot)
{
    unsigned long id_hi;
    unsigned long id_lo;
    char path[64];
    int large;

    if (slot == 0) {
        return;
    }
    id_hi = slot->id_hi;
    id_lo = slot->id_lo;
    large = slot->canonical_large;
    if (slot->canonical_file != 0) {
        fclose(slot->canonical_file);
        slot->canonical_file = 0;
    }
    if (tg_gui_session_photo_canonical_cache_path(
            path, sizeof(path), id_hi, id_lo, large) == 0) {
        (void)remove(path);
        tg_gui_window_photo_cache_file_removed(path);
    }
    free(slot->stage_rgb);
    slot->stage_rgb = 0;
    free(slot->stage_pen);
    slot->stage_pen = 0;
    slot->stage_ready_rows = 0;
    slot->stage_pen_rows = 0;
    slot->decode_done = 0;
    slot->decode_w = 0;
    slot->decode_h = 0;
    slot->canonical_size = 0UL;
    slot->canonical_loaded = 0UL;
    slot->canonical_from_disk = 0;
    if (slot->preview_only && (slot->rgb != 0 || slot->pen != 0)) {
        slot->state = 1;
        tg_gui_photo_pipeline_release(slot);
    } else {
        tg_gui_photo_slot_clear(slot);
        slot->id_hi = id_hi;
        slot->id_lo = id_lo;
    }
    tg_gui_photo_diag("photo: canonical cache rejected");
}

int tg_gui_photo_canonical_load_start(tg_gui_photo_slot *slot,
                                      int width, int height,
                                      int large)
{
    FILE *file;
    unsigned long payload_size;
    char path[64];

    if (slot == 0 || width <= 0 || height <= 0 ||
        (slot->state != 0 &&
         !(slot->preview_only && slot->state == 1)) ||
        tg_gui_session_photo_canonical_cache_path(
            path, sizeof(path), slot->id_hi, slot->id_lo, large) != 0) {
        return 0;
    }
    file = fopen(path, "rb");
    if (file == 0) {
        return 0;
    }
    if (tg_image_canonical_cache_prepare(
            file, width, height, &payload_size) != 0) {
        fclose(file);
        (void)remove(path);
        tg_gui_window_photo_cache_file_removed(path);
        tg_gui_photo_diag("photo: stale canonical cache removed");
        return 0;
    }
    free(slot->stage_rgb);
    slot->stage_rgb = (unsigned char *)malloc((size_t)payload_size);
    if (slot->stage_rgb == 0) {
        fclose(file);
        tg_gui_photo_diag("photo: canonical cache wait (no memory)");
        return 0;
    }
    free(slot->stage_pen);
    slot->stage_pen = 0;
    slot->stage_pen_rows = 0;
    slot->stage_ready_rows = 0;
    slot->decode_done = 0;
    slot->decode_w = width;
    slot->decode_h = height;
    slot->canonical_file = file;
    slot->canonical_size = payload_size;
    slot->canonical_loaded = 0UL;
    slot->canonical_large = large;
    slot->canonical_from_disk = 1;
    slot->pass_scale = 0;
    slot->final_scale = 0;
    slot->state = 2;
    tg_gui_photo_diag(large
        ? "photo: viewer canonical cache load begin"
        : "photo: canonical cache load begin");
    return 1;
}

static int tg_gui_photo_canonical_load_tick(tg_gui_photo_slot *slot,
                                            unsigned long cache_budget)
{
    unsigned long remain;
    unsigned long chunk;
    unsigned long got;

    if (slot == 0 || slot->canonical_file == 0 || slot->stage_rgb == 0 ||
        slot->canonical_loaded > slot->canonical_size || cache_budget == 0UL) {
        return -1;
    }
    remain = slot->canonical_size - slot->canonical_loaded;
    chunk = remain > cache_budget ? cache_budget : remain;
    got = (unsigned long)fread(
        slot->stage_rgb + slot->canonical_loaded, 1, (size_t)chunk,
        slot->canonical_file);
    if (got != chunk) {
        return -1;
    }
    slot->canonical_loaded += got;
    if (slot->canonical_loaded < slot->canonical_size) {
        return 0;
    }
    fclose(slot->canonical_file);
    slot->canonical_file = 0;
    slot->stage_ready_rows = slot->decode_h;
    slot->decode_done = 1;
    return 1;
}

/* Publish a complete pass atomically. The previous quality remains drawable
   while entropy decode and pen mapping prepare the next hidden frame. */
static int tg_gui_photo_commit_quality_pass(tg_gui_amiga_ctx *ctx,
                                            tg_gui_photo_slot *slot,
                                            int decode_cap,
                                            int viewer_scope)
{
    int next_scale;
    int actual_scale;
    int decode_rc;
    char line[80];

    int scope;

    scope = viewer_scope ? TG_GUI_PHOTO_SCOPE_VIEWER
                         : TG_GUI_PHOTO_SCOPE_INLINE;
    if (ctx == 0 || slot == 0 || slot->stage_rgb == 0 ||
        !tg_gui_photo_pipeline_owns(slot, scope)) {
        return 0;
    }
    next_scale = tg_gui_photo_next_quality_scale(slot);
    if (next_scale == TG_IMAGE_JPEG_SCALE_AUTO &&
        !slot->canonical_from_disk) {
        char cache_path[64];

        if (tg_gui_session_photo_canonical_cache_path(
                cache_path, sizeof(cache_path), slot->id_hi, slot->id_lo,
                viewer_scope ? tg_gui_photo_viewer_cache_kind
                             : TG_GUI_PHOTO_KIND_INLINE) == 0) {
            if (tg_image_canonical_cache_write(
                    cache_path, slot->stage_rgb,
                    slot->decode_w, slot->decode_h) == 0) {
                tg_gui_window_photo_cache_file_changed(cache_path);
                tg_gui_photo_diag(viewer_scope
                    ? "photo: viewer canonical cache saved"
                    : "photo: canonical cache saved");
            } else {
                /* The writer may already have removed an older target before
                   its final rename failed. Re-stat so the byte catalog follows
                   the filesystem in both failure modes. */
                tg_gui_window_photo_cache_file_changed(cache_path);
                tg_gui_photo_diag("photo: canonical cache write failed");
            }
        }
    }
    if (ctx->photo_truecolor) {
        free(slot->rgb);
        slot->rgb = slot->stage_rgb;
        slot->stage_rgb = 0;
        slot->ready_rows = slot->decode_h;
        free(slot->pen);
        slot->pen = 0;
        slot->pen_rows = 0;
        ++slot->pen_gen;
        tg_gui_photo_pen_bm_free(slot);
    } else {
        if (slot->stage_pen == 0 ||
            slot->stage_pen_rows < slot->decode_h) {
            return 0;
        }
        free(slot->pen);
        slot->pen = slot->stage_pen;
        slot->stage_pen = 0;
        slot->pen_rows = slot->decode_h;
        ++slot->pen_gen;
        free(slot->rgb);
        slot->rgb = 0;
        slot->ready_rows = 0;
        free(slot->stage_rgb);
        slot->stage_rgb = 0;
    }
    slot->w = slot->decode_w;
    slot->h = slot->decode_h;
    slot->preview_only = 0;
    slot->canonical_from_disk = 0;
    slot->canonical_size = 0UL;
    slot->canonical_loaded = 0UL;
    slot->stage_ready_rows = 0;
    slot->stage_pen_rows = 0;
    slot->decode_done = 0;
    slot->render_logged = 0;
    if (tg_gui_log_is_enabled()) {
        sprintf(line, "photo: %squality pass 1/%d",
                viewer_scope ? "viewer " : "", 1 << slot->pass_scale);
        tg_gui_log(line);
    }
    if (next_scale != TG_IMAGE_JPEG_SCALE_AUTO) {
        actual_scale = TG_IMAGE_JPEG_SCALE_AUTO;
        if (tg_gui_photo_begin_quality_pass(
                slot, decode_cap, next_scale,
                next_scale == slot->final_scale,
                                            &actual_scale, &decode_rc)) {
            slot->pass_scale = actual_scale;
            slot->state = 2;
            return 1;
        }
        tg_gui_photo_diag(viewer_scope
            ? "photo: viewer detail pass skipped"
            : "photo: detail pass skipped");
    }
    tg_gui_photo_finish_quality_sequence(slot, viewer_scope);
    tg_gui_photo_diag(viewer_scope
        ? "photo: viewer decode done"
        : "photo: decode done");
    return 1;
}

/* Advance one hidden quality pass. A positive return means a whole frame was
   published, zero means more bounded work is pending, and -1 is JPEG failure. */
int tg_gui_photo_quality_tick(tg_gui_amiga_ctx *ctx,
                              tg_gui_photo_slot *slot,
                              unsigned int mcu_budget,
                              int pen_row_budget,
                              unsigned long cache_budget,
                              int decode_cap,
                              int viewer_scope,
                              int *decode_rc,
                              int *work_kind)
{
    int ready_rows;
    int step_rc;

    int scope;

    if (work_kind != 0) {
        *work_kind = TG_GUI_PHOTO_WORK_NONE;
    }
    scope = viewer_scope ? TG_GUI_PHOTO_SCOPE_VIEWER
                         : TG_GUI_PHOTO_SCOPE_INLINE;
    if (ctx == 0 || slot == 0 || mcu_budget == 0U || pen_row_budget <= 0 ||
        !tg_gui_photo_pipeline_owns(slot, scope)) {
        return 0;
    }
    /* CyberGraphX may fail its runtime self-check after the coarse RGB pass.
       Convert that already visible pass fully before exposing any pen rows. */
    if (!ctx->photo_truecolor && slot->rgb != 0 &&
        slot->pen_rows < slot->h) {
        int display_pen_budget;

        if (work_kind != 0) {
            *work_kind = TG_GUI_PHOTO_WORK_REPLAY;
        }
        display_pen_budget = pen_row_budget;
        if (slot->preview_only && display_pen_budget < slot->h) {
            /* The stripped frame is deliberately small: map it in one idle
               turn so paletted systems get the same immediate first frame as
               truecolor systems. Full JPEG passes remain sliced. */
            display_pen_budget = slot->h;
        }
        (void)tg_gui_photo_map_pen_rows(
            ctx, slot, slot->rgb, slot->w, slot->h,
            &slot->pen, slot->h,
            &slot->pen_rows, display_pen_budget);
        if (slot->pen_rows >= slot->h) {
            free(slot->rgb);
            slot->rgb = 0;
            slot->ready_rows = 0;
            slot->render_logged = 0;
            if (slot->quality_done || slot->preview_only) {
                slot->state = 1;
                tg_gui_photo_pipeline_release(slot);
            }
            return 1;
        }
        return 0;
    }
    if (slot->canonical_file != 0) {
        if (work_kind != 0) {
            *work_kind = TG_GUI_PHOTO_WORK_CACHE;
        }
        step_rc = tg_gui_photo_canonical_load_tick(slot, cache_budget);
        if (step_rc < 0) {
            tg_gui_photo_canonical_load_abort(slot);
            return 1;
        }
        if (step_rc == 0) {
            return 0;
        }
        /* Publish/map on a separate measured turn. A completed disk read must
           never make the replay controller look like cache I/O, or vice versa. */
        return 0;
    }
    if (slot->decoder != 0) {
        if (work_kind != 0) {
            *work_kind = TG_GUI_PHOTO_WORK_DECODE;
        }
        ready_rows = slot->stage_ready_rows;
        step_rc = tg_image_jpeg_decoder_step(
            slot->decoder, mcu_budget, &ready_rows, decode_rc);
        if (step_rc < 0) {
            return -1;
        }
        slot->stage_ready_rows = ready_rows;
        if (step_rc == 1) {
            tg_image_jpeg_decoder_destroy(slot->decoder);
            slot->decoder = 0;
            slot->stage_ready_rows = slot->decode_h;
            slot->decode_done = 1;
        }
        /* Mapping and atomic publish have their own pace controller. Even a
           decoder that completed this slice yields before either cost. */
        return 0;
    }
    if (slot->decode_done && !ctx->photo_truecolor) {
        if (work_kind != 0) {
            *work_kind = TG_GUI_PHOTO_WORK_REPLAY;
        }
        (void)tg_gui_photo_map_pen_rows(
            ctx, slot, slot->stage_rgb,
            slot->decode_w, slot->decode_h, &slot->stage_pen,
            slot->stage_ready_rows, &slot->stage_pen_rows,
            pen_row_budget);
    }
    if (slot->decode_done &&
        (ctx->photo_truecolor ||
         slot->stage_pen_rows >= slot->decode_h)) {
        if (work_kind != 0) {
            *work_kind = TG_GUI_PHOTO_WORK_REPLAY;
        }
        return tg_gui_photo_commit_quality_pass(
            ctx, slot, decode_cap, viewer_scope);
    }
    return 0;
}

static void tg_gui_photo_decode_reject(tg_gui_photo_slot *slot, int decode_rc)
{
    unsigned long id_hi;
    unsigned long id_lo;
    char line[64];

    if (slot == 0) {
        return;
    }
    id_hi = slot->id_hi;
    id_lo = slot->id_lo;
    if (tg_gui_log_is_enabled()) {
        sprintf(line, "photo: decode fail rc=%d", decode_rc);
        tg_gui_log(line);
    }
    tg_gui_session_photo_decode_failed(id_hi, id_lo);
    if (slot->preview_only && (slot->rgb != 0 || slot->pen != 0)) {
        tg_image_jpeg_decoder_destroy(slot->decoder);
        slot->decoder = 0;
        free(slot->jpeg);
        slot->jpeg = 0;
        slot->jpeg_len = 0UL;
        free(slot->stage_pen);
        slot->stage_pen = 0;
        free(slot->stage_rgb);
        slot->stage_rgb = 0;
        slot->stage_ready_rows = 0;
        slot->stage_pen_rows = 0;
        slot->decode_done = 0;
        slot->decode_w = 0;
        slot->decode_h = 0;
        slot->state = 1;
        tg_gui_photo_pipeline_release(slot);
        return;
    }
    tg_gui_photo_slot_clear(slot);
    slot->id_hi = id_hi;
    slot->id_lo = id_lo;
    slot->state = -1;
}

int tg_gui_photo_preview_start(tg_gui_amiga_ctx *ctx,
                               tg_gui_photo_slot *slot,
                               unsigned long source_w,
                               unsigned long source_h,
                               int edge_cap,
                               int viewer_scope)
{
    unsigned char jpeg[900];
    unsigned char *rgb;
    FILE *file;
    char path[64];
    long flen;
    unsigned long got;
    unsigned long pixels;
    int w;
    int h;

    if (ctx == 0 || slot == 0 || slot->state != 0 || source_w == 0UL ||
        source_h == 0UL || edge_cap <= 0 ||
        tg_gui_session_photo_thumb_cache_path(
            path, sizeof(path), slot->id_hi, slot->id_lo) != 0) {
        return 0;
    }
    file = fopen(path, "rb");
    if (file == 0 || fseek(file, 0L, SEEK_END) != 0) {
        if (file != 0) {
            fclose(file);
        }
        return 0;
    }
    flen = ftell(file);
    if (flen <= 0L || (unsigned long)flen > sizeof(jpeg) ||
        fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        (void)remove(path);
        tg_gui_window_photo_cache_file_removed(path);
        return 0;
    }
    got = (unsigned long)fread(jpeg, 1, (size_t)flen, file);
    fclose(file);
    if (got != (unsigned long)flen ||
        tg_image_canonical_size(source_w, source_h, edge_cap, &w, &h) != 0) {
        (void)remove(path);
        tg_gui_window_photo_cache_file_removed(path);
        return 0;
    }
    pixels = (unsigned long)w * (unsigned long)h;
    rgb = (unsigned char *)malloc((size_t)pixels * 3U);
    if (rgb == 0) {
        return 0;
    }
    if (tg_avatar_decode_jpeg(jpeg, got, rgb, w, h) != 0) {
        free(rgb);
        (void)remove(path);
        tg_gui_window_photo_cache_file_removed(path);
        tg_gui_photo_diag("photo: stripped preview decode failed");
        return 0;
    }
    slot->rgb = rgb;
    slot->w = w;
    slot->h = h;
    slot->ready_rows = h;
    slot->preview_only = 1;
    slot->quality_done = 0;
    slot->state = ctx->photo_truecolor ? 1 : 2;
    slot->render_logged = 0;
    tg_gui_photo_diag(viewer_scope
        ? "photo: viewer stripped preview ready"
        : "photo: stripped preview ready");
    return 1;
}

int tg_gui_photo_preview_ensure(tg_gui_amiga_ctx *ctx,
                                tg_gui_photo_slot *slot,
                                unsigned long source_w,
                                unsigned long source_h,
                                int edge_cap,
                                int viewer_scope,
                                int *changed)
{
    if (changed != 0) {
        *changed = 0;
    }
    if (ctx == 0 || slot == 0) {
        return 0;
    }
    if (slot->state == 0) {
        if (!tg_gui_photo_preview_start(
                ctx, slot, source_w, source_h, edge_cap, viewer_scope)) {
            return 0;
        }
        if (changed != 0) {
            *changed = 1;
        }
    }
    if (!slot->preview_only) {
        return 0;
    }
    if (!ctx->photo_truecolor && slot->rgb != 0 &&
        slot->pen_rows < slot->h) {
        (void)tg_gui_photo_map_pen_rows(
            ctx, slot, slot->rgb, slot->w, slot->h,
            &slot->pen, slot->h, &slot->pen_rows, slot->h);
        if (slot->pen_rows >= slot->h) {
            free(slot->rgb);
            slot->rgb = 0;
            slot->ready_rows = 0;
            slot->state = 1;
            slot->render_logged = 0;
            if (changed != 0) {
                *changed = 1;
            }
        }
    }
    return ctx->photo_truecolor
        ? slot->state == 1 && slot->rgb != 0 && slot->ready_rows >= slot->h
        : slot->state == 1 && slot->pen != 0 && slot->pen_rows >= slot->h;
}

typedef struct tg_gui_photo_preview_drain {
    tg_gui_amiga_ctx *ctx;
    int changed;
} tg_gui_photo_preview_drain;

static int tg_gui_photo_preview_prepare_request(void *context, int index)
{
    tg_gui_photo_preview_drain *drain;
    tg_gui_photo_request *request;
    tg_gui_photo_slot *slot;
    int changed;
    int ready;

    drain = (tg_gui_photo_preview_drain *)context;
    if (drain == 0 || drain->ctx == 0 || index < 0 ||
        index >= tg_gui_photo_request_count) {
        return 0;
    }
    request = &tg_gui_photo_requests[index];
    slot = tg_gui_photo_slot_find(request->id_hi, request->id_lo);
    if (slot == 0) {
        slot = tg_gui_photo_slot_claim(request->id_hi, request->id_lo);
    }
    if (slot == 0) {
        return 0;
    }
    changed = 0;
    ready = tg_gui_photo_preview_ensure(
        drain->ctx, slot, request->source_w, request->source_h,
        TG_GUI_PHOTO_PREVIEW_CAP, 0, &changed);
    if (changed) {
        drain->changed = 1;
    }
    return ready;
}

int tg_gui_photo_preview_drain_visible(tg_gui_amiga_ctx *ctx)
{
    tg_gui_photo_preview_drain drain;

    if (ctx == 0 || ctx->photo_resize_active ||
        tg_gui_photo_request_count <= 0) {
        return 0;
    }
    drain.ctx = ctx;
    drain.changed = 0;
    (void)tg_gui_photo_preview_prepare_all(
        tg_gui_photo_request_count,
        tg_gui_photo_preview_prepare_request, &drain);
    return drain.changed;
}

/* A sticker's still is a WEBP, which this program does not decode: the
   system's datatype reads the cached file, once, and what it gives is
   kept as the photo's canonical copy, sized like any other. From there on
   the sticker is a photo like the others. Its transparent parts take the
   colour of the chat's background, where a sticker stands without a
   bubble. 1 = the canonical copy is written. */
static int tg_gui_photo_webp_canonical(const char *path, unsigned long id_hi,
                                       unsigned long id_lo, int width,
                                       int height)
{
    const tg_gui_rgb *back = &tg_gui_dark_pens[TG_GUI_PEN_WINDOW];
    unsigned char *rgb = 0;
    unsigned char *fit = 0;
    char cache_path[64];
    int w = 0;
    int h = 0;
    int rc;
    int ok = 0;

    rc = tg_image_dt_decode_rgb(path,
                                ((unsigned long)back->r << 16) |
                                    ((unsigned long)back->g << 8) |
                                    (unsigned long)back->b,
                                &rgb, &w, &h);
    if (rc != 0) {
        if (tg_gui_log_is_enabled()) {
            char line[64];

            sprintf(line, "photo: sticker not read by a datatype rc=%d", rc);
            tg_gui_log(line);
        }
        return 0;
    }
    if (w == width && h == height) {
        fit = rgb;
    } else {
        fit = (unsigned char *)malloc((size_t)width * (size_t)height * 3U);
        if (fit != 0 &&
            tg_image_scale_rgb_bilinear(rgb, w, h, fit, width, height) != 0) {
            free(fit);
            fit = 0;
        }
    }
    if (fit != 0 &&
        tg_gui_session_photo_canonical_cache_path(
            cache_path, sizeof(cache_path), id_hi, id_lo,
            TG_GUI_PHOTO_KIND_INLINE) == 0) {
        ok = tg_image_canonical_cache_write(cache_path, fit, width,
                                            height) == 0;
        tg_gui_window_photo_cache_file_changed(cache_path);
    }
    if (fit != rgb) {
        free(fit);
    }
    free(rgb);
    tg_gui_photo_diag(ok ? "photo: sticker read by a datatype"
                         : "photo: sticker could not be kept");
    return ok;
}

static int tg_gui_photo_decode_start(tg_gui_amiga_ctx *ctx)
{
    tg_gui_photo_request request;
    tg_gui_photo_slot *slot;
    FILE *f;
    char path[64];
    long flen;
    unsigned long got;
    int canonical_w;
    int canonical_h;
    int decode_rc;
    int preview_ready;
    if (tg_gui_photo_request_count <= 0 ||
        tg_gui_photo_decode_pipeline.owner != 0) {
        return 0;
    }
    request = tg_gui_photo_requests[0];
    canonical_w = canonical_h = 0;
    if (tg_image_canonical_size(request.source_w, request.source_h,
                                TG_GUI_PHOTO_CANONICAL_CAP,
                                &canonical_w, &canonical_h) != 0) {
        tg_gui_photo_request_remove_first();
        tg_gui_photo_diag("photo: decode fail geometry");
        return 0;
    }
    slot = tg_gui_photo_slot_find(request.id_hi, request.id_lo);
    if (slot != 0 && slot->preview_only && slot->state != 1) {
        return 0;
    }
    if (slot == 0) {
        slot = tg_gui_photo_slot_claim(request.id_hi, request.id_lo);
    }
    if (slot == 0) {
        return 0;
    }
    if (!tg_gui_photo_pipeline_acquire(slot, TG_GUI_PHOTO_SCOPE_INLINE)) {
        return 0;
    }
    tg_gui_photo_request_remove_first();
    if (tg_gui_photo_canonical_load_start(
            slot, canonical_w, canonical_h, 0)) {
        return 1;
    }
    sprintf(path, "photos/tgph%08lx%08lx.jpg", request.id_hi, request.id_lo);
    f = fopen(path, "rb");
    if (f == 0 || fseek(f, 0L, SEEK_END) != 0) {
        if (f != 0) {
            fclose(f);
        }
        preview_ready = 0;
        if (slot->state == 0) {
            preview_ready = tg_gui_photo_preview_start(
                ctx, slot, request.source_w, request.source_h,
                TG_GUI_PHOTO_PREVIEW_CAP, 0);
            if (!preview_ready) {
                tg_gui_photo_slot_clear(slot);
            }
        }
        tg_gui_photo_diag("photo: decode wait cache missing");
        tg_gui_photo_pipeline_release(slot);
        return preview_ready;
    }
    flen = ftell(f);
    if (flen <= 0L || (unsigned long)flen > TG_GUI_PHOTO_JPEG_MAX ||
        fseek(f, 0L, SEEK_SET) != 0) {
        fclose(f);
        tg_gui_photo_diag("photo: decode fail cache size");
        tg_gui_photo_pipeline_release(slot);
        return 0;
    }
    slot->jpeg = (unsigned char *)malloc((size_t)flen);
    if (slot->jpeg == 0) {
        fclose(f);
        tg_gui_photo_diag("photo: decode wait (no memory)");
        tg_gui_photo_pipeline_release(slot);
        tg_gui_photo_request_offer(request.id_hi, request.id_lo,
                                   request.source_w, request.source_h);
        return 0;
    }
    got = (unsigned long)fread(slot->jpeg, 1, (size_t)flen, f);
    fclose(f);
    if (got != (unsigned long)flen) {
        tg_gui_photo_diag("photo: decode wait cache read");
        free(slot->jpeg);
        slot->jpeg = 0;
        tg_gui_photo_pipeline_release(slot);
        tg_gui_photo_request_offer(request.id_hi, request.id_lo,
                                   request.source_w, request.source_h);
        return 0;
    }
    if (got >= 12UL && memcmp(slot->jpeg, "RIFF", 4U) == 0 &&
        memcmp(slot->jpeg + 8, "WEBP", 4U) == 0) {
        /* a sticker's still: the system reads it, not this program */
        free(slot->jpeg);
        slot->jpeg = 0;
        if (tg_gui_photo_webp_canonical(path, request.id_hi, request.id_lo,
                                        canonical_w, canonical_h) &&
            tg_gui_photo_canonical_load_start(slot, canonical_w, canonical_h,
                                              0)) {
            return 1;
        }
        tg_gui_photo_decode_reject(slot, -1);
        return 0;
    }
    slot->jpeg_len = got;
    slot->decode_w = canonical_w;
    slot->decode_h = canonical_h;
    slot->state = 2;
    if (!tg_gui_photo_begin_quality_sequence(
            slot, TG_GUI_PHOTO_DECODE_CAP, &decode_rc)) {
        tg_gui_photo_decode_reject(slot, decode_rc);
        return 0;
    }
    if (tg_gui_log_is_enabled()) {
        char line[80];

        sprintf(line, "photo: decode begin %dx%d at 1/%d",
                slot->decode_w, slot->decode_h, 1 << slot->pass_scale);
        tg_gui_log(line);
    }
    return 1;
}

/* One bounded idle slice. JPEG entropy, cache I/O and palette replay all stay
   outside paint/NEWSIZE and are reported as distinct work kinds. A return of
   1 means a complete quality pass became drawable (or a failure changed the
   placeholder state). */
int tg_gui_photo_decode_tick(tg_gui_amiga_ctx *ctx,
                             unsigned int mcu_budget,
                             int pen_row_budget,
                             unsigned long cache_budget,
                             int *used_turn,
                             int *work_kind)
{
    tg_gui_photo_slot *slot;
    tg_gui_photo_slot *offscreen_active;
    int i;
    int best_priority;
    int decode_rc;
    int changed;

    if (used_turn != 0) {
        *used_turn = 0;
    }
    if (work_kind != 0) {
        *work_kind = TG_GUI_PHOTO_WORK_NONE;
    }
    if (ctx == 0 || ctx->photo_resize_active || mcu_budget == 0U ||
        pen_row_budget <= 0) {
        return 0;
    }
    slot = tg_gui_photo_pipeline_owner(TG_GUI_PHOTO_SCOPE_INLINE);
    if (tg_gui_photo_decode_pipeline.owner != 0 && slot == 0) {
        /* The viewer owns the shared quality pipe. Inline requests stay queued
           until its complete frame has committed. */
        return 0;
    }
    if (slot != 0 && slot->state != 2) {
        tg_gui_photo_pipeline_release(slot);
        slot = 0;
    }
    if (slot == 0) {
        offscreen_active = 0;
        best_priority = TG_GUI_PHOTO_VISIBLE_MAX + 1;
        for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
            if (tg_gui_photo_slots[i].state == 2) {
                int priority;

                priority = tg_gui_photo_visible_priority(
                    tg_gui_photo_slots[i].id_hi,
                    tg_gui_photo_slots[i].id_lo);
                if (priority >= 0 && priority < best_priority) {
                    slot = &tg_gui_photo_slots[i];
                    best_priority = priority;
                } else if (priority < 0 &&
                           (offscreen_active == 0 ||
                            tg_gui_photo_slots[i].last_use <
                                offscreen_active->last_use)) {
                    offscreen_active = &tg_gui_photo_slots[i];
                }
            }
        }
        if (slot == 0) {
            slot = offscreen_active;
        }
        if (slot != 0 &&
            !tg_gui_photo_pipeline_acquire(slot, TG_GUI_PHOTO_SCOPE_INLINE)) {
            return 0;
        }
    }
    if (slot == 0 && tg_gui_photo_request_count > 0) {
        if (!tg_gui_photo_decode_start(ctx)) {
            return 0;
        }
        slot = tg_gui_photo_pipeline_owner(TG_GUI_PHOTO_SCOPE_INLINE);
        if (slot != 0) {
            if (used_turn != 0) {
                *used_turn = 1;
            }
            if (work_kind != 0) {
                *work_kind = TG_GUI_PHOTO_WORK_CACHE;
            }
        }
        /* File open/read and decoder setup are a cache/setup turn. Entropy
           work begins on the next local step and gets an uncontaminated time. */
        return 0;
    }
    if (slot == 0 || slot->state != 2 ||
        !tg_gui_photo_pipeline_owns(slot, TG_GUI_PHOTO_SCOPE_INLINE)) {
        return 0;
    }
    if (used_turn != 0) {
        *used_turn = 1;
    }
    changed = tg_gui_photo_quality_tick(
        ctx, slot, mcu_budget, pen_row_budget, cache_budget,
        TG_GUI_PHOTO_DECODE_CAP, 0, &decode_rc, work_kind);
    if (changed < 0) {
        tg_gui_photo_decode_reject(slot, decode_rc);
        return 1;
    }
    return changed;
}

static void tg_gui_photo_queue_pen_fallback(tg_gui_amiga_ctx *ctx)
{
    int i;

    if (ctx == 0) {
        return;
    }
    ctx->photo_truecolor = 0;
    ctx->photo_cgx_failed = 1;
    ctx->photo_direct_count = 0;
    if (ctx->photo_viewer_scope) {
        return;
    }
    for (i = 0; i < TG_GUI_PHOTO_SLOTS; ++i) {
        if (tg_gui_photo_slots[i].state > 0 &&
            tg_gui_photo_slots[i].rgb != 0 &&
            tg_gui_photo_slots[i].pen == 0) {
            tg_gui_photo_slots[i].render_logged = 0;
            tg_gui_photo_slots[i].state = 2;
        }
    }
}

/* A cybergraphics library can be present while the layerless friend bitmap is
   not a CyberGraphX bitmap. Track the buffer and the real window separately:
   MorphOS commonly rejects the friend bitmap while accepting the window RP. */
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
static int tg_gui_photo_cgx_target_possible(struct RastPort *rport)
{
    return rport != 0 && rport->BitMap != 0 && CyberGfxBase != 0 &&
           tg_gui_cgx_get_map_attr(
               rport->BitMap, CYBRMATTR_ISCYBERGFX) != 0UL &&
           tg_gui_cgx_get_map_attr(rport->BitMap, CYBRMATTR_DEPTH) > 8UL;
}

static int tg_gui_photo_cgx_self_check(tg_gui_amiga_ctx *ctx,
                                       struct RastPort *target,
                                       int origin_x, int origin_y,
                                       int x, int y)
{
    unsigned char expected[6] = { 255U, 0U, 0U, 0U, 255U, 0U };
    unsigned char actual[6];
    unsigned char saved[6];
    int is_window;
    int *checked;
    int *usable;
    int test_x;
    int test_y;

    if (ctx == 0 || ctx->photo_cgx_failed || !ctx->photo_truecolor ||
        target == 0 || target->BitMap == 0 || CyberGfxBase == 0) {
        return 0;
    }
    is_window = ctx->window != 0 && target == ctx->window->RPort;
    checked = is_window ? &ctx->photo_window_cgx_checked
                        : &ctx->photo_cgx_checked;
    usable = is_window ? &ctx->photo_window_cgx_usable
                       : &ctx->photo_cgx_usable;
    if (*checked) {
        return *usable;
    }
    *checked = 1;
    *usable = 0;
    if (!tg_gui_photo_cgx_target_possible(target) ||
        ctx->inner_w < 2 || ctx->inner_h < 1) {
        return 0;
    }
    test_x = x;
    test_y = y;
    if (test_x < 0) {
        test_x = 0;
    } else if (test_x + 1 >= ctx->inner_w) {
        test_x = ctx->inner_w - 2;
    }
    if (test_y < 0) {
        test_y = 0;
    } else if (test_y >= ctx->inner_h) {
        test_y = ctx->inner_h - 1;
    }
    memset(actual, 0, sizeof(actual));
    /* The two test pixels go back as they were: an avatar or an emoji,
       unlike a photo, does not cover all of the place it is checked at. */
    if (tg_gui_cgx_read_pixel_array(
            saved, 0, 0, 6, target,
            (UWORD)(origin_x + test_x), (UWORD)(origin_y + test_y),
            2, 1, RECTFMT_RGB) == 0UL ||
        tg_gui_cgx_write_pixel_array(
            expected, 0, 0, 6, target,
            (UWORD)(origin_x + test_x), (UWORD)(origin_y + test_y),
            2, 1, RECTFMT_RGB) == 0UL ||
        tg_gui_cgx_read_pixel_array(
            actual, 0, 0, 6, target,
            (UWORD)(origin_x + test_x), (UWORD)(origin_y + test_y),
            2, 1, RECTFMT_RGB) == 0UL ||
        actual[0] < 200U || actual[1] > 55U || actual[2] > 55U ||
        actual[3] > 55U || actual[4] < 200U || actual[5] > 55U) {
        (void)tg_gui_cgx_write_pixel_array(
            saved, 0, 0, 6, target,
            (UWORD)(origin_x + test_x), (UWORD)(origin_y + test_y),
            2, 1, RECTFMT_RGB);
        if (is_window) {
            ctx->photo_direct_report = -1;
        } else {
            tg_gui_photo_diag("photo: buffer cgx self-check failed");
        }
        return 0;
    }
    (void)tg_gui_cgx_write_pixel_array(
        saved, 0, 0, 6, target,
        (UWORD)(origin_x + test_x), (UWORD)(origin_y + test_y),
        2, 1, RECTFMT_RGB);
    *usable = 1;
    if (is_window) {
        if (ctx->photo_direct_report == 0) {
            ctx->photo_direct_report = 1;
        }
    } else {
        tg_gui_photo_diag("photo: buffer cgx self-check passed");
    }
    return 1;
}
#endif

/* Avatars and emoji on a truecolour screen (0.0.98). Through pens they came
   out in whatever colours the screen's 256 pens had left near the wanted
   ones: avatars share a pool of 160, the emoji's 228 shades went through it
   too, and the window's exact colours and every other program take theirs
   first. Where the frame is one cybergraphics writes (the photos' check),
   they are composed in RGB on the background read from the frame: the
   avatar scaled bilinearly from its 32x32 grid with a soft disc edge, the
   emoji sampled nearest like its pen painter, in its exact colours. Pens stay
   for paletted screens, slow 68k machines and frames cybergraphics will
   not take. */
#define TG_GUI_RGB_BLOCK_W 256
#define TG_GUI_RGB_BLOCK_ROWS 16

typedef void (*tg_gui_rgb_shade_fn)(const void *data, int w, int h, int x,
                                    int y, unsigned char *px);

/* Reads the frame under rect in blocks of rows, lets shade() change each
   pixel (it gets the background and leaves the result) and writes the
   block back. Clipped to the window's inner area. 1 when drawn. */
static int tg_gui_amiga_rgb_compose(tg_gui_amiga_ctx *ctx, tg_gui_rect rect,
                                    tg_gui_rgb_shade_fn shade,
                                    const void *data)
{
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
    static unsigned char block[TG_GUI_RGB_BLOCK_W * TG_GUI_RGB_BLOCK_ROWS * 3];
    int x0;
    int y0;
    int x1;
    int y1;
    int w;
    int y;

    if (ctx == 0 || ctx->rport == 0 || !ctx->photo_truecolor ||
        ctx->photo_cgx_failed || tg_gui_av_paint_budget_ms == 0UL ||
        rect.w <= 0 || rect.h <= 0 || CyberGfxBase == 0) {
        return 0;
    }
    x0 = rect.x < 0 ? 0 : rect.x;
    y0 = rect.y < 0 ? 0 : rect.y;
    x1 = rect.x + rect.w;
    y1 = rect.y + rect.h;
    if (x1 > ctx->inner_w) {
        x1 = ctx->inner_w;
    }
    if (y1 > ctx->inner_h) {
        y1 = ctx->inner_h;
    }
    if (x1 <= x0 || y1 <= y0) {
        return 1; /* nothing of it in the window */
    }
    w = x1 - x0;
    if (w > TG_GUI_RGB_BLOCK_W ||
        !tg_gui_photo_cgx_self_check(ctx, ctx->rport, ctx->origin_x,
                                     ctx->origin_y, x0, y0)) {
        return 0;
    }
    for (y = y0; y < y1; y += TG_GUI_RGB_BLOCK_ROWS) {
        int rows = y1 - y;
        int r;

        if (rows > TG_GUI_RGB_BLOCK_ROWS) {
            rows = TG_GUI_RGB_BLOCK_ROWS;
        }
        if (tg_gui_cgx_read_pixel_array(
                block, 0, 0, (UWORD)(w * 3), ctx->rport,
                (UWORD)(ctx->origin_x + x0), (UWORD)(ctx->origin_y + y),
                (UWORD)w, (UWORD)rows, RECTFMT_RGB) == 0UL) {
            return 0;
        }
        for (r = 0; r < rows; ++r) {
            int c;

            for (c = 0; c < w; ++c) {
                shade(data, rect.w, rect.h, x0 + c - rect.x,
                      y + r - rect.y,
                      block + ((unsigned long)r * (unsigned long)w +
                               (unsigned long)c) * 3UL);
            }
        }
        if (tg_gui_cgx_write_pixel_array(
                block, 0, 0, (UWORD)(w * 3), ctx->rport,
                (UWORD)(ctx->origin_x + x0), (UWORD)(ctx->origin_y + y),
                (UWORD)w, (UWORD)rows, RECTFMT_RGB) == 0UL) {
            return 0;
        }
    }
    return 1;
#else
    (void)ctx;
    (void)rect;
    (void)shade;
    (void)data;
    return 0;
#endif
}

typedef struct tg_gui_av_rgb_src {
    const unsigned char *rgb;
    int grid;
} tg_gui_av_rgb_src;

static void tg_gui_av_shade(const void *data, int w, int h, int x, int y,
                            unsigned char *px)
{
    const tg_gui_av_rgb_src *src = (const tg_gui_av_rgb_src *)data;

    tg_gui_rgb_avatar_pixel(src->rgb, src->grid, w, h, x, y, px);
}

static int tg_gui_av_draw_rgb(tg_gui_amiga_ctx *ctx,
                              const struct tg_gui_av_slot *slot,
                              tg_gui_rect rect)
{
    tg_gui_av_rgb_src src;

    if (slot == 0 || !slot->rgb_ok || slot->rgb == 0 || slot->grid <= 0) {
        return 0;
    }
    src.rgb = slot->rgb;
    src.grid = slot->grid;
    return tg_gui_amiga_rgb_compose(ctx, rect, tg_gui_av_shade, &src);
}

/* An emoji, sampled nearest, is either a colour or transparent at each
   pixel, so it needs no background: each row's runs of colour are written
   as they are, and nothing is read back from the frame. Reading the frame
   is what costs on a machine whose video memory is far from the CPU (a
   Sam460), and the input row with its emoji is drawn again at every key. */
static int tg_gui_emoji_draw_rgb(tg_gui_amiga_ctx *ctx,
                                 const unsigned char *glyph, int x, int y_top,
                                 int size)
{
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
    unsigned char row[TG_GUI_RGB_BLOCK_W * 3];
    int x0;
    int x1;
    int y;

    if (ctx == 0 || ctx->rport == 0 || !ctx->photo_truecolor ||
        ctx->photo_cgx_failed || tg_gui_av_paint_budget_ms == 0UL ||
        size <= 0 || size > TG_GUI_RGB_BLOCK_W || CyberGfxBase == 0) {
        return 0;
    }
    x0 = x < 0 ? 0 : x;
    x1 = x + size > ctx->inner_w ? ctx->inner_w : x + size;
    if (x1 <= x0 || y_top >= ctx->inner_h || y_top + size <= 0) {
        return 1; /* nothing of it in the window */
    }
    if (!tg_gui_photo_cgx_self_check(ctx, ctx->rport, ctx->origin_x,
                                     ctx->origin_y, x0,
                                     y_top < 0 ? 0 : y_top)) {
        return 0;
    }
    for (y = 0; y < size; ++y) {
        int sy = (y * TG_EMOJI_GLYPH_SIZE) / size;
        int c = x0;

        if (y_top + y < 0 || y_top + y >= ctx->inner_h) {
            continue;
        }
        while (c < x1) {
            int start;

            while (c < x1 &&
                   glyph[sy * TG_EMOJI_GLYPH_SIZE +
                         ((c - x) * TG_EMOJI_GLYPH_SIZE) / size] == 0U) {
                ++c;
            }
            start = c;
            while (c < x1) {
                unsigned char v = glyph[sy * TG_EMOJI_GLYPH_SIZE +
                                        ((c - x) * TG_EMOJI_GLYPH_SIZE) / size];
                const unsigned char *rgb;

                if (v == 0U) {
                    break;
                }
                rgb = tg_emoji_sheet_palette[v - 1U];
                row[(c - start) * 3] = rgb[0];
                row[(c - start) * 3 + 1] = rgb[1];
                row[(c - start) * 3 + 2] = rgb[2];
                ++c;
            }
            if (c > start &&
                tg_gui_cgx_write_pixel_array(
                    row, 0, 0, (UWORD)((c - start) * 3), ctx->rport,
                    (UWORD)(ctx->origin_x + start),
                    (UWORD)(ctx->origin_y + y_top + y),
                    (UWORD)(c - start), 1, RECTFMT_RGB) == 0UL) {
                return 0;
            }
        }
    }
    return 1;
#else
    (void)ctx;
    (void)glyph;
    (void)x;
    (void)y_top;
    (void)size;
    return 0;
#endif
}

/* How many scaled rows are staged before handing them to cybergraphics in one
   call. One row per call cost 220-820 ms per slice on a 68k with P96/AfA (the
   library overhead dwarfed the pixel work, field report 2026-08-07): the
   photo crawled and the pacer, seeing slow slices, shrank its budget on top.
   A block of rows turns that into one call per block. The 68k started with
   blocks of 8, and AfA_OS still showed a tail of slow slices (180-620 ms),
   so it stages 16 like the other lines: 24 KB of buffer there. */
#define TG_GUI_PHOTO_REPLAY_ROWS 16

/* Replay canonical RGB888 through cybergraphics in blocks of scaled rows.
   Horizontal/vertical nearest scaling is CPU-cheap and never touches JPEG or
   the pen allocator. The target can be either the friend bitmap or the real
   window RastPort. */
static int tg_gui_photo_draw_truecolor_target(
    tg_gui_amiga_ctx *ctx, struct RastPort *target,
    int origin_x, int origin_y, const tg_gui_photo_slot *slot,
    tg_gui_rect rect, int x0, int y0, int x1, int y1)
{
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
    static unsigned char rows[TG_GUI_PHOTO_REPLAY_CAP * 3 *
                              TG_GUI_PHOTO_REPLAY_ROWS];
    int y;
    int chunk_x;

    if (!ctx->photo_truecolor || slot->rgb == 0 || CyberGfxBase == 0 ||
        !tg_gui_photo_cgx_self_check(ctx, target, origin_x, origin_y,
                                     x0, y0)) {
        return 0;
    }
    if (x1 <= x0) {
        return 0;
    }
    for (chunk_x = x0; chunk_x < x1; chunk_x += TG_GUI_PHOTO_REPLAY_CAP) {
        int width;

        width = x1 - chunk_x;
        if (width > TG_GUI_PHOTO_REPLAY_CAP) {
            width = TG_GUI_PHOTO_REPLAY_CAP;
        }
        for (y = y0; y < y1; y += TG_GUI_PHOTO_REPLAY_ROWS) {
            int block;
            int i;

            block = y1 - y;
            if (block > TG_GUI_PHOTO_REPLAY_ROWS) {
                block = TG_GUI_PHOTO_REPLAY_ROWS;
            }
            for (i = 0; i < block; ++i) {
                unsigned char *dst;
                int sy;
                int x;

                sy = (((y + i) - rect.y) * slot->h) / rect.h;
                dst = rows + ((unsigned long)i * (unsigned long)width * 3UL);
                for (x = 0; x < width; ++x) {
                    int sx;
                    const unsigned char *src;

                    sx = (((chunk_x + x) - rect.x) * slot->w) / rect.w;
                    src = slot->rgb +
                          (((unsigned long)sy * (unsigned long)slot->w +
                            (unsigned long)sx) * 3UL);
                    dst[x * 3] = src[0];
                    dst[x * 3 + 1] = src[1];
                    dst[x * 3 + 2] = src[2];
                }
                if (tg_gui_profile_active) {
                    ++tg_gui_profile_photo_rgb_rows;
                }
            }
            if (tg_gui_cgx_write_pixel_array(
                    rows, 0, 0, (UWORD)(width * 3), target,
                    (UWORD)(origin_x + chunk_x), (UWORD)(origin_y + y),
                    (UWORD)width, (UWORD)block, RECTFMT_RGB) == 0UL) {
                return 0;
            }
        }
    }
    return 1;
#else
    (void)ctx;
    (void)target;
    (void)origin_x;
    (void)origin_y;
    (void)slot;
    (void)rect;
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    return 0;
#endif
}

void tg_gui_photo_direct_begin(tg_gui_amiga_ctx *ctx)
{
    if (ctx != 0) {
        ctx->photo_direct_count = 0;
    }
}

static int tg_gui_photo_direct_queue(tg_gui_amiga_ctx *ctx,
                                     tg_gui_photo_slot *slot,
                                     tg_gui_rect rect,
                                     int x0, int y0, int x1, int y1)
{
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
    tg_gui_photo_direct_op *op;

    if (ctx == 0 || slot == 0 || ctx->window == 0 ||
        ctx->rport == ctx->window->RPort ||
        ctx->photo_direct_count >= TG_GUI_PHOTO_DIRECT_OPS ||
        !tg_gui_photo_cgx_target_possible(ctx->window->RPort)) {
        return 0;
    }
    op = &ctx->photo_direct_ops[ctx->photo_direct_count++];
    op->slot = slot;
    op->rect = rect;
    op->x0 = x0;
    op->y0 = y0;
    op->x1 = x1;
    op->y1 = y1;
    if (!ctx->photo_direct_logged) {
        tg_gui_photo_diag("photo: window cgx path");
        ctx->photo_direct_logged = 1;
    }
    return 1;
#else
    (void)ctx;
    (void)slot;
    (void)rect;
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    return 0;
#endif
}

static void tg_gui_amiga_popup_area(tg_gui_backend *backend, tg_gui_rect rect)
{
    tg_gui_amiga_ctx *ctx = (tg_gui_amiga_ctx *)backend->context;

    if (ctx->rport == &ctx->buf_rp && ctx->popup_count < TG_GUI_POPUP_AREAS) {
        ctx->popup_areas[ctx->popup_count++] = rect;
    }
}

/* Popup text and glyphs are already in the buffer. Copy their opaque regions
   back after RGB photo replay; never call the text renderer under the layer
   lock. That bypassed the AfA bitmap-text path and froze the whole system.
   Restore whole popups: a photo intersecting a dirty strip may be replayed
   beyond that strip. The caller owns the window/BeginRefresh layer lock. */
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
static void tg_gui_window_restore_popups(tg_gui_amiga_ctx *ctx)
{
    int i;

    if (!ctx->buf_ok || ctx->buf_bm == 0 || ctx->popup_count <= 0 ||
        ctx->buf_w != ctx->inner_w || ctx->buf_h != ctx->inner_h) {
        return;
    }
    for (i = 0; i < ctx->popup_count; ++i) {
        tg_gui_rect r = ctx->popup_areas[i];
        int x1 = r.x + r.w;
        int y1 = r.y + r.h;

        if (r.x < 0) {
            r.x = 0;
        }
        if (r.y < 0) {
            r.y = 0;
        }
        if (x1 > ctx->buf_w) {
            x1 = ctx->buf_w;
        }
        if (y1 > ctx->buf_h) {
            y1 = ctx->buf_h;
        }
        if (x1 > r.x && y1 > r.y) {
            BltBitMapRastPort(ctx->buf_bm, r.x, r.y, ctx->rport,
                              ctx->origin_x + r.x, ctx->origin_y + r.y,
                              x1 - r.x, y1 - r.y, 0xC0);
        }
    }
}
#endif

/* A full off-screen paint records the RGB photo rectangles when its friend
   bitmap is not CGX. Replay only the rectangles touched by the following
   window blit; the layer/BeginRefresh lock is owned by the caller. */
int tg_gui_photo_direct_replay(tg_gui_amiga_ctx *ctx,
                               int dirty_x, int dirty_y,
                               int dirty_w, int dirty_h)
{
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
    int i;
    int any;

    if (ctx == 0 || ctx->window == 0 || ctx->photo_direct_count <= 0 ||
        dirty_w <= 0 || dirty_h <= 0) {
        return 1;
    }
    any = 0;
    for (i = 0; i < ctx->photo_direct_count; ++i) {
        tg_gui_photo_direct_op *op = &ctx->photo_direct_ops[i];

        if (op->x1 > dirty_x && op->x0 < dirty_x + dirty_w &&
            op->y1 > dirty_y && op->y0 < dirty_y + dirty_h) {
            any = 1;
            break;
        }
    }
    if (!any) {
        return 1;
    }
    /* BltBitMapRastPort can still own the destination after returning. */
    WaitBlit();
    for (i = 0; i < ctx->photo_direct_count; ++i) {
        tg_gui_photo_direct_op *op = &ctx->photo_direct_ops[i];
        tg_gui_photo_slot *slot = op->slot;

        if (op->x1 <= dirty_x || op->x0 >= dirty_x + dirty_w ||
            op->y1 <= dirty_y || op->y0 >= dirty_y + dirty_h) {
            continue;
        }
        if (slot == 0 || slot->rgb == 0 || slot->state <= 0 ||
            !tg_gui_photo_draw_truecolor_target(
                ctx, ctx->window->RPort, ctx->origin_x, ctx->origin_y,
                slot, op->rect, op->x0, op->y0, op->x1, op->y1)) {
            ctx->photo_direct_report = -1;
            tg_gui_photo_queue_pen_fallback(ctx);
            if (ctx->photo_viewer_scope && slot != 0 && slot->rgb != 0 &&
                slot->pen == 0) {
                slot->state = 2;
                slot->render_logged = 0;
            }
            tg_gui_window_restore_popups(ctx);
            return 0;
        }
    }
    tg_gui_window_restore_popups(ctx);
    return 1;
#else
    (void)ctx;
    (void)dirty_x;
    (void)dirty_y;
    (void)dirty_w;
    (void)dirty_h;
    return 1;
#endif
}

void tg_gui_photo_direct_report(tg_gui_amiga_ctx *ctx)
{
    int report;

    if (ctx == 0) {
        return;
    }
    report = ctx->photo_direct_report;
    ctx->photo_direct_report = 0;
    if (report < 0) {
        tg_gui_photo_diag("photo: window cgx replay failed, pen fallback");
    } else if (report > 0) {
        tg_gui_photo_diag("photo: window cgx self-check passed");
    }
}

static int tg_gui_photo_draw_truecolor(tg_gui_amiga_ctx *ctx,
                                       tg_gui_photo_slot *slot,
                                       tg_gui_rect rect,
                                       int x0, int y0, int x1, int y1)
{
    if (tg_gui_photo_draw_truecolor_target(
            ctx, ctx->rport, ctx->origin_x, ctx->origin_y,
            slot, rect, x0, y0, x1, y1)) {
        return 1;
    }
    return tg_gui_photo_direct_queue(ctx, slot, rect, x0, y0, x1, y1);
}

/* Chip memory a pen frame must leave free on a planar screen. */
#define TG_GUI_PHOTO_PEN_BM_CHIP_RESERVE 262144UL

/* Make slot->pen_bm hold the pen grid scaled to rect, as a bitmap of the
   target's own format, so the caller can copy it with one blit. Returns 0
   when there is none (no memory, a screen deeper than byte pens), and the
   caller then draws the runs as before. Built at most once per size, depth
   and pen generation; WriteChunkyPixels (graphics V40) writes each row in
   one call, older graphics gets the same runs, drawn once into the frame. */
static int tg_gui_photo_pen_bm_ensure(tg_gui_amiga_ctx *ctx,
                                      tg_gui_photo_slot *slot,
                                      tg_gui_rect rect)
{
    struct BitMap *friend_bm;
    struct RastPort rp;
    unsigned long depth;
    unsigned char *row;
    unsigned short *xmap;
    unsigned long start;
    int chunky;
    int x;
    int y;

    friend_bm = ctx->rport != 0 ? ctx->rport->BitMap : 0;
    if (friend_bm == 0 || slot->pen == 0 || slot->w <= 0 || slot->h <= 0 ||
        rect.w > 4096 || rect.h > 4096) {
        return 0;
    }
    depth = (unsigned long)GetBitMapAttr(friend_bm, BMA_DEPTH);
    if (depth == 0UL || depth > 8UL) {
        return 0;
    }
    if (slot->pen_bm != 0 && slot->pen_bm_w == rect.w &&
        slot->pen_bm_h == rect.h && slot->pen_bm_depth == depth &&
        slot->pen_bm_gen == slot->pen_gen) {
        return 1;
    }
    tg_gui_photo_pen_bm_free(slot);
    if ((GetBitMapAttr(friend_bm, BMA_FLAGS) & BMF_STANDARD) != 0 &&
        (unsigned long)AvailMem(MEMF_CHIP | MEMF_LARGEST) <
            (unsigned long)RASSIZE(rect.w, rect.h) * depth +
                TG_GUI_PHOTO_PEN_BM_CHIP_RESERVE) {
        return 0;
    }
    /* one row of pens, then (at an even offset) the source column of each x */
    row = (unsigned char *)malloc((size_t)rect.w * (1U + sizeof(*xmap)) + 2U);
    if (row == 0) {
        return 0;
    }
    xmap = (unsigned short *)(void *)(row + ((rect.w + 1) & ~1));
    slot->pen_bm = AllocBitMap((ULONG)rect.w, (ULONG)rect.h, (ULONG)depth,
                               0UL, friend_bm);
    if (slot->pen_bm == 0) {
        free(row);
        return 0;
    }
    start = tg_gui_photo_now_ms();
    for (x = 0; x < rect.w; ++x) {
        xmap[x] = (unsigned short)((x * slot->w) / rect.w);
    }
    InitRastPort(&rp);
    rp.BitMap = slot->pen_bm;
    chunky = ((struct Library *)GfxBase)->lib_Version >= 40;
    if (chunky && rect.w == slot->w && rect.h == slot->h) {
        /* shown at its own size: the grid goes in as it is, in one call */
        WriteChunkyPixels(&rp, 0UL, 0UL, (ULONG)(rect.w - 1),
                          (ULONG)(rect.h - 1), slot->pen, (LONG)slot->w);
        y = rect.h;
    } else {
        y = 0;
    }
    for (; y < rect.h; ++y) {
        const unsigned char *src;

        src = slot->pen +
              (unsigned long)((y * slot->h) / rect.h) * (unsigned long)slot->w;
        for (x = 0; x < rect.w; ++x) {
            row[x] = src[xmap[x]];
        }
        if (chunky) {
            WriteChunkyPixels(&rp, 0UL, (ULONG)y, (ULONG)(rect.w - 1),
                              (ULONG)y, row, (LONG)rect.w);
            continue;
        }
        x = 0;
        while (x < rect.w) {
            int run = x + 1;

            while (run < rect.w && row[run] == row[x]) {
                ++run;
            }
            SetAPen(&rp, (LONG)row[x]);
            RectFill(&rp, x, y, run - 1, y);
            x = run;
        }
    }
    free(row);
#if defined(TG_GUI_PEN_FRAME_VERIFY)
    /* measurement build only: the same grid through the old runs, pixel by
       pixel against the frame */
    if (chunky && tg_gui_log_is_enabled() &&
        (ctx->window == 0 || ctx->rport != ctx->window->RPort)) {
        struct BitMap *check = AllocBitMap((ULONG)rect.w, (ULONG)rect.h,
                                           (ULONG)depth, 0UL, friend_bm);

        if (check != 0) {
            struct RastPort crp;
            long differ = 0L;
            char vline[96];

            InitRastPort(&crp);
            crp.BitMap = check;
            for (y = 0; y < rect.h; ++y) {
                const unsigned char *src =
                    slot->pen +
                    (unsigned long)((y * slot->h) / rect.h) *
                        (unsigned long)slot->w;

                x = 0;
                while (x < rect.w) {
                    unsigned char p = src[(x * slot->w) / rect.w];
                    int run = x + 1;

                    while (run < rect.w &&
                           src[(run * slot->w) / rect.w] == p) {
                        ++run;
                    }
                    SetAPen(&crp, (LONG)p);
                    RectFill(&crp, x, y, run - 1, y);
                    x = run;
                }
            }
            WaitBlit();
            for (y = 0; y < rect.h; ++y) {
                for (x = 0; x < rect.w; ++x) {
                    if (ReadPixel(&rp, x, y) != ReadPixel(&crp, x, y)) {
                        ++differ;
                    }
                }
            }
            sprintf(vline, "photo: pen frame verify %dx%d: %ld pixels differ",
                    rect.w, rect.h, differ);
            tg_gui_photo_diag(vline);
            WaitBlit();
            FreeBitMap(check);
        }
    }
#endif
    slot->pen_bm_w = rect.w;
    slot->pen_bm_h = rect.h;
    slot->pen_bm_depth = depth;
    slot->pen_bm_gen = slot->pen_gen;
    /* Not on the direct path: it paints under LockLayerRom, where DOS I/O
       can deadlock Intuition. */
    if (tg_gui_log_is_enabled() &&
        (ctx->window == 0 || ctx->rport != ctx->window->RPort)) {
        char line[96];

        sprintf(line, "photo: pen frame %dx%d depth %lu in %lu ms (%s)",
                rect.w, rect.h, depth,
                tg_gui_photo_elapsed_ms(start, tg_gui_photo_now_ms()),
                chunky ? "chunky" : "runs");
        tg_gui_photo_diag(line);
    }
    return 1;
}

/* Replay one complete canonical quality pass into a clipped rectangle. The
   transcript and popup viewer share this path and runtime CGX fallback, but
   keep separate slot ownership. Hidden decode buffers never reach paint. */
int tg_gui_photo_draw_slot(tg_gui_amiga_ctx *ctx,
                           tg_gui_photo_slot *slot,
                           tg_gui_rect rect,
                           tg_gui_rect clip)
{
    int x0;
    int y0;
    int x1;
    int y1;
    int y;
    int display_ready;

    if (ctx == 0 || slot == 0 || rect.w <= 0 || rect.h <= 0 ||
        tg_gui_av_cmap == 0 || ctx->photo_resize_active || slot->state < 0 ||
        slot->w <= 0 || slot->h <= 0) {
        return 0;
    }
    display_ready = ctx->photo_truecolor
        ? slot->rgb != 0 && slot->ready_rows >= slot->h
        : slot->pen != 0 && slot->pen_rows >= slot->h;
    if (!display_ready) {
        return 0;
    }
    x0 = rect.x > clip.x ? rect.x : clip.x;
    y0 = rect.y > clip.y ? rect.y : clip.y;
    x1 = rect.x + rect.w;
    if (x1 > clip.x + clip.w) {
        x1 = clip.x + clip.w;
    }
    y1 = rect.y + rect.h;
    if (y1 > clip.y + clip.h) {
        y1 = clip.y + clip.h;
    }
    if (x1 <= x0 || y1 <= y0) {
        return 0;
    }
    tg_gui_prim_log("pimg", x0, y0, x1 - x0, y1 - y0);
    if (ctx->photo_truecolor && slot->rgb != 0) {
        if (!slot->render_logged) {
            tg_gui_photo_diag("photo: cgx path");
            slot->render_logged = 1;
        }
        if (tg_gui_photo_draw_truecolor(ctx, slot, rect, x0, y0, x1, y1)) {
            return 1;
        }
        if (!ctx->photo_cgx_failed) {
            /* A later driver failure gets the same permanent portable path as
               a failed self-check. Never quantize inside paint. */
            if (ctx->window != 0 && ctx->rport == ctx->window->RPort) {
                ctx->photo_direct_report = -1;
            } else {
                tg_gui_photo_diag("photo: cgx replay failed, pen fallback");
            }
            tg_gui_photo_queue_pen_fallback(ctx);
        }
        /* The viewer slot is outside the transcript cache array. Queue its own
           palette mapping after a failed RGB self-check/replay. */
        if (!ctx->photo_truecolor && slot->rgb != 0 && slot->pen == 0) {
            slot->state = 2;
            slot->render_logged = 0;
        }
        return 0;
    }
    if (slot->pen == 0) {
        return 0;
    }
    if (!slot->render_logged) {
        tg_gui_photo_diag("photo: pen path");
        slot->render_logged = 1;
    }
    if (tg_gui_photo_pen_bm_ensure(ctx, slot, rect)) {
        BltBitMapRastPort(slot->pen_bm, x0 - rect.x, y0 - rect.y, ctx->rport,
                          ctx->origin_x + x0, ctx->origin_y + y0,
                          x1 - x0, y1 - y0, 0xC0);
        return 1;
    }
    for (y = y0; y < y1; ++y) {
        int sy;
        int x;

        sy = ((y - rect.y) * slot->h) / rect.h;
        x = x0;
        while (x < x1) {
            int sx;
            unsigned char p;
            int run;

            sx = ((x - rect.x) * slot->w) / rect.w;
            p = slot->pen[sy * slot->w + sx];
            run = x + 1;
            while (run < x1 &&
                   slot->pen[sy * slot->w +
                             (((run - rect.x) * slot->w) / rect.w)] == p) {
                ++run;
            }
            SetAPen(ctx->rport, (LONG)p);
            RectFill(ctx->rport, ctx->origin_x + x, ctx->origin_y + y,
                     ctx->origin_x + run - 1, ctx->origin_y + y);
            if (tg_gui_profile_active) {
                ++tg_gui_profile_photo_pen_runs;
            }
            x = run;
        }
    }
    return 1;
}

/* 0.9 step 11: the chat's background picture. Read when the window opens
   (data/telegram-backdrop.txt names it), at most 1024 pixels a side (512
   on a 68k). One of 256 pixels a side or less is repeated; a larger one
   covers the messages' area, cut to it. It is drawn into a bitmap of the
   screen's own kind when the size it needs changes, then copied with a
   blit at each repaint: never by the photos' direct path to the window,
   which comes after the rest and would cover the messages. */
#define TG_GUI_BACKDROP_TILE 256
static tg_gui_photo_slot tg_gui_bd_slot;
static struct BitMap *tg_gui_bd_bm; /* truecolour: the picture as drawn */
static int tg_gui_bd_bw;
static int tg_gui_bd_bh;
static int tg_gui_bd_off; /* it could not be shown: the plain colour */

void tg_gui_backdrop_free(void)
{
    if (tg_gui_bd_bm != 0) {
        WaitBlit(); /* the last repaint's copy may still read it */
        FreeBitMap(tg_gui_bd_bm);
        tg_gui_bd_bm = 0;
    }
    tg_gui_photo_slot_clear(&tg_gui_bd_slot);
    tg_gui_bd_bw = 0;
    tg_gui_bd_bh = 0;
    tg_gui_bd_off = 0;
}

void tg_gui_backdrop_load(tg_gui_state *state, tg_gui_amiga_ctx *ctx)
{
    unsigned char *rgb = 0;
    int w = 0;
    int h = 0;
#if defined(__m68k__)
    const int cap = 512;
#else
    const int cap = 1024;
#endif

    tg_gui_backdrop_free();
    tg_gui_pref_line(TG_GUI_BACKDROP_FILE, state->backdrop,
                     sizeof(state->backdrop));
    if (state->backdrop[0] == '\0') {
        return;
    }
    if (tg_image_dt_decode_rgb_max(state->backdrop, 0UL,
                                   TG_IMAGE_DT_PICTURE_EDGE_MAX, &rgb, &w,
                                   &h) != 0 ||
        rgb == 0 || w <= 0 || h <= 0) {
        free(rgb);
        tg_gui_log("window: backdrop not read");
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_BACKGROUND_NOT_SHOWN));
        return;
    }
    if (w > cap || h > cap) {
        int dw = w >= h ? cap : (int)(((long)w * cap) / h);
        int dh = w >= h ? (int)(((long)h * cap) / w) : cap;
        unsigned char *small;

        dw = dw < 1 ? 1 : dw;
        dh = dh < 1 ? 1 : dh;
        small = (unsigned char *)malloc((size_t)dw * (size_t)dh * 3U);
        if (small == 0 ||
            tg_image_scale_rgb_bilinear(rgb, w, h, small, dw, dh) != 0) {
            free(small);
            free(rgb);
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_BACKGROUND_NOT_SHOWN));
            return;
        }
        free(rgb);
        rgb = small;
        w = dw;
        h = dh;
    }
    tg_gui_bd_slot.rgb = rgb;
    tg_gui_bd_slot.w = w;
    tg_gui_bd_slot.h = h;
    tg_gui_bd_slot.ready_rows = h;
    tg_gui_bd_slot.state = 1;
    {
        char line[64];

        sprintf(line, "window: backdrop %dx%d", w, h);
        tg_gui_log(line);
    }
    if (!ctx->photo_truecolor &&
        !tg_gui_photo_map_pen_rows(ctx, &tg_gui_bd_slot, rgb, w, h,
                                   &tg_gui_bd_slot.pen, h,
                                   &tg_gui_bd_slot.pen_rows, h)) {
        tg_gui_backdrop_free();
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_BACKGROUND_NOT_SHOWN));
    }
}

/* Truecolour: the picture scaled (bilinear) to bw x bh into a bitmap that
   is a friend of the window's, checked by reading one pixel back. */
static int tg_gui_backdrop_render_rgb(tg_gui_amiga_ctx *ctx, int bw, int bh)
{
#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
    const tg_gui_photo_slot *slot = &tg_gui_bd_slot;
    struct BitMap *friend_bm;
    struct BitMap *bm = 0;
    struct RastPort rp;
    unsigned char *row;
    unsigned char back[3];
    unsigned long depth;
    int x;
    int y;

    friend_bm = ctx->window != 0 ? ctx->window->RPort->BitMap : 0;
    if (friend_bm == 0 || CyberGfxBase == 0 || slot->rgb == 0 || bw < 1 ||
        bh < 1 || bw > 4096 || bh > 4096) {
        return 0;
    }
    if (tg_gui_bd_bm != 0) {
        WaitBlit();
        FreeBitMap(tg_gui_bd_bm);
        tg_gui_bd_bm = 0;
    }
    depth = (unsigned long)GetBitMapAttr(friend_bm, BMA_DEPTH);
#if defined(__MORPHOS__) || defined(__MORPHOS)
    bm = AllocBitMap((ULONG)bw, (ULONG)bh, (ULONG)depth, BMF_MINPLANES,
                     friend_bm); /* the buffer's own call, see there */
#endif
    if (bm == 0) {
        bm = AllocBitMap((ULONG)bw, (ULONG)bh, (ULONG)depth, 0UL, friend_bm);
    }
    row = (unsigned char *)malloc((size_t)bw * 3U);
    if (bm == 0 || row == 0) {
        free(row);
        if (bm != 0) {
            FreeBitMap(bm);
        }
        return 0;
    }
    InitRastPort(&rp);
    rp.BitMap = bm;
    for (y = 0; y < bh; ++y) {
        /* source position in 1/256 of a pixel, edges held */
        long fy = bh > 1 ? ((long)y * (slot->h - 1) * 256L) / (bh - 1) : 0L;
        int y0 = (int)(fy >> 8);
        int y1 = y0 + 1 < slot->h ? y0 + 1 : y0;
        int wy = (int)(fy & 255L);
        const unsigned char *r0 = slot->rgb + (unsigned long)y0 * slot->w * 3UL;
        const unsigned char *r1 = slot->rgb + (unsigned long)y1 * slot->w * 3UL;

        for (x = 0; x < bw; ++x) {
            long fx = bw > 1 ? ((long)x * (slot->w - 1) * 256L) / (bw - 1)
                             : 0L;
            int x0 = (int)(fx >> 8);
            int x1 = x0 + 1 < slot->w ? x0 + 1 : x0;
            int wx = (int)(fx & 255L);
            int c;

            for (c = 0; c < 3; ++c) {
                int top = r0[x0 * 3 + c] * (256 - wx) + r0[x1 * 3 + c] * wx;
                int bot = r1[x0 * 3 + c] * (256 - wx) + r1[x1 * 3 + c] * wx;

                row[x * 3 + c] =
                    (unsigned char)((top * (256 - wy) + bot * wy) >> 16);
            }
        }
        if (tg_gui_cgx_write_pixel_array(row, 0, 0, (UWORD)(bw * 3), &rp, 0,
                                         (UWORD)y, (UWORD)bw, 1,
                                         RECTFMT_RGB) == 0UL) {
            break;
        }
        if (y == bh - 1) {
            memset(back, 0, sizeof(back));
            (void)tg_gui_cgx_read_pixel_array(back, 0, 0, 3, &rp, 0,
                                              (UWORD)y, 1, 1, RECTFMT_RGB);
        }
    }
    if (y < bh || back[0] + 24 < row[0] || back[0] > row[0] + 24 ||
        back[1] + 24 < row[1] || back[1] > row[1] + 24 ||
        back[2] + 24 < row[2] || back[2] > row[2] + 24) {
        free(row);
        FreeBitMap(bm);
        return 0; /* this screen's bitmaps do not take RGB rows */
    }
    free(row);
    tg_gui_bd_bm = bm;
    return 1;
#else
    (void)ctx;
    (void)bw;
    (void)bh;
    return 0;
#endif
}

static int tg_gui_amiga_backdrop(tg_gui_backend *backend, tg_gui_rect area)
{
    tg_gui_amiga_ctx *ctx = (tg_gui_amiga_ctx *)backend->context;
    tg_gui_photo_slot *slot = &tg_gui_bd_slot;
    struct BitMap *src;
    tg_gui_rect r;
    int tile;
    int bw;
    int bh;
    int x;
    int y;

    if (tg_gui_bd_off || slot->state != 1 || area.w <= 0 || area.h <= 0 ||
        ctx == 0 || ctx->rport == 0) {
        return 0;
    }
    tile = slot->w <= TG_GUI_BACKDROP_TILE && slot->h <= TG_GUI_BACKDROP_TILE;
    if (tile) {
        bw = slot->w;
        bh = slot->h;
    } else if ((long)area.w * slot->h >= (long)area.h * slot->w) {
        bw = area.w; /* as wide as the area, the top and bottom cut */
        bh = (int)(((long)slot->h * area.w) / slot->w);
        bh = bh < area.h ? area.h : bh;
    } else {
        bh = area.h;
        bw = (int)(((long)slot->w * area.h) / slot->h);
        bw = bw < area.w ? area.w : bw;
    }
    if (ctx->photo_truecolor && slot->rgb != 0) {
        if (tg_gui_bd_bm == 0 || tg_gui_bd_bw != bw || tg_gui_bd_bh != bh) {
            if (!tg_gui_backdrop_render_rgb(ctx, bw, bh)) {
                tg_gui_log("window: backdrop RGB bitmap refused");
                tg_gui_bd_off = 1;
                return 0;
            }
            tg_gui_bd_bw = bw;
            tg_gui_bd_bh = bh;
        }
        src = tg_gui_bd_bm;
    } else if (slot->pen != 0 && (r.x = 0, r.y = 0, r.w = bw, r.h = bh,
                                  tg_gui_photo_pen_bm_ensure(ctx, slot, r))) {
        src = slot->pen_bm;
    } else {
        tg_gui_log("window: backdrop pen bitmap refused");
        tg_gui_bd_off = 1; /* no memory for it (chip, on a planar screen) */
        return 0;
    }
    if (!tile) {
        BltBitMapRastPort(src, (bw - area.w) / 2, (bh - area.h) / 2,
                          ctx->rport, ctx->origin_x + area.x,
                          ctx->origin_y + area.y, area.w, area.h, 0xC0);
        return 1;
    }
    for (y = 0; y < area.h; y += bh) {
        for (x = 0; x < area.w; x += bw) {
            BltBitMapRastPort(src, 0, 0, ctx->rport, ctx->origin_x + area.x + x,
                              ctx->origin_y + area.y + y,
                              area.w - x < bw ? area.w - x : bw,
                              area.h - y < bh ? area.h - y : bh, 0xC0);
        }
    }
    return 1;
}

static int tg_gui_amiga_photo_image(tg_gui_backend *backend,
                                    unsigned long id_hi,
                                    unsigned long id_lo,
                                    unsigned long source_w,
                                    unsigned long source_h,
                                    tg_gui_rect rect,
                                    tg_gui_rect clip)
{
    tg_gui_amiga_ctx *ctx;
    tg_gui_photo_slot *slot;
    int cache_state;

    ctx = (tg_gui_amiga_ctx *)backend->context;
    if (rect.w <= 0 || rect.h <= 0 || (id_hi == 0UL && id_lo == 0UL) ||
        tg_gui_av_cmap == 0 || ctx->photo_resize_active) {
        return 0;
    }
    (void)tg_gui_photo_visible_mark(id_hi, id_lo);
    slot = tg_gui_photo_slot_find(id_hi, id_lo);
    cache_state = tg_gui_session_request_inline_photo(id_hi, id_lo);
    if (slot == 0) {
        /* Paint is I/O-free: it only queues visible cache entries. INTUITICKS
           advance hidden quality passes and publish only complete frames. */
        if (cache_state != 0) {
            tg_gui_photo_request_offer(id_hi, id_lo, source_w, source_h);
        }
        return 0;
    }
    if (slot->preview_only && slot->state == 1 && cache_state == 2) {
        tg_gui_photo_request_offer(id_hi, id_lo, source_w, source_h);
    }
    tg_gui_photo_slot_touch(slot);
    return tg_gui_photo_draw_slot(ctx, slot, rect, clip);
}

/* Render bitmap-font text without AfA's layerless Text() path. The old
   workaround issued one BltTemplate per glyph (and per row for italic), which
   made a full RTG repaint disproportionately expensive. Compose a whole run in
   a reusable 1-bit template, then submit it in one blit. */
#define TG_GUI_AFA_TEMPLATE_BYTES 16384U
#define TG_GUI_AFA_RUN_CHARS 512UL
#if TG_RARE_ON_HEAP
/* only AfA OS draws this way: the other 68k systems never take it */
static UWORD *tg_gui_afa_template = 0;
#else
static UWORD tg_gui_afa_template[TG_GUI_AFA_TEMPLATE_BYTES / sizeof(UWORD)];
#endif
static unsigned long tg_gui_afa_template_blits;
static unsigned long tg_gui_afa_template_chars;

static int tg_gui_amiga_char_advance(const struct TextFont *font,
                                     const struct RastPort *rp,
                                     unsigned long index)
{
    int advance;

    if (font->tf_CharSpace != 0) {
        advance = (int)((WORD *)font->tf_CharSpace)[index];
    } else {
        advance = (int)font->tf_XSize;
    }
    return advance + (int)rp->TxSpacing;
}

static void tg_gui_amiga_italic_bounds(const struct TextFont *font,
                                       ULONG style,
                                       int *out_min, int *out_max)
{
    int row;
    int check;
    int shift;
    int min_shift;
    int max_shift;

    min_shift = max_shift = 0;
    if ((style & FSF_ITALIC) != 0) {
        check = (int)font->tf_Baseline;
        shift = check / 2;
        min_shift = max_shift = shift;
        for (row = 0; row < (int)font->tf_YSize; ++row) {
            if (shift < min_shift) {
                min_shift = shift;
            }
            if (shift > max_shift) {
                max_shift = shift;
            }
            --check;
            if ((check & 1) != 0) {
                --shift;
            }
        }
    }
    *out_min = min_shift;
    *out_max = max_shift;
}

static int tg_gui_amiga_blt_text_run(struct RastPort *rp, int x,
                                     int baseline, const char *text,
                                     unsigned long length,
                                     int *out_advance)
{
    struct TextFont *font;
    unsigned long i;
    int cursor;
    int min_x;
    int max_x;
    int italic_min;
    int italic_max;
    int bold_max;
    int width;
    int row_bytes;
    unsigned long template_bytes;
    UBYTE *template_data;

    font = rp->Font;
    if (font == 0 || font->tf_CharData == 0 || font->tf_CharLoc == 0 ||
        font->tf_YSize == 0 || length == 0UL) {
        return 0;
    }
    tg_gui_amiga_italic_bounds(font, rp->AlgoStyle,
                               &italic_min, &italic_max);
    bold_max = ((rp->AlgoStyle & FSF_BOLD) != 0)
                   ? (int)font->tf_BoldSmear : 0;
    cursor = 0;
    min_x = 0;
    max_x = 0;
    for (i = 0UL; i < length; ++i) {
        unsigned long index;
        ULONG charloc;
        int glyph_x;
        int glyph_width;
        int left;
        int right;

        index = tg_gui_amiga_font_char_index(
            font, (unsigned int)(unsigned char)text[i]);
        charloc = ((ULONG *)font->tf_CharLoc)[index];
        glyph_width = (int)(UWORD)(charloc & 0xffffUL);
        glyph_x = cursor;
        if (font->tf_CharKern != 0) {
            glyph_x += (int)((WORD *)font->tf_CharKern)[index];
        }
        left = glyph_x + italic_min;
        right = glyph_x + glyph_width + italic_max + bold_max;
        if (left < min_x) {
            min_x = left;
        }
        if (right > max_x) {
            max_x = right;
        }
        cursor += tg_gui_amiga_char_advance(font, rp, index);
        if (cursor > max_x) {
            max_x = cursor;
        }
    }
    width = max_x - min_x;
    row_bytes = ((width + 15) / 16) * 2;
    template_bytes = (unsigned long)row_bytes * (unsigned long)font->tf_YSize;
    if (width <= 0 || row_bytes <= 0 ||
        template_bytes > TG_GUI_AFA_TEMPLATE_BYTES) {
        return 0;
    }
#if TG_RARE_ON_HEAP
    if (tg_gui_afa_template == 0) {
        tg_gui_afa_template =
            (UWORD *)malloc((size_t)TG_GUI_AFA_TEMPLATE_BYTES);
        if (tg_gui_afa_template == 0) {
            return 0;
        }
    }
#endif
    template_data = (UBYTE *)tg_gui_afa_template;
    memset(template_data, 0, (size_t)template_bytes);
    cursor = 0;
    for (i = 0UL; i < length; ++i) {
        unsigned long index;
        ULONG charloc;
        UWORD glyph_pos;
        UWORD glyph_width;
        int glyph_x;
        int row;
        int italic_check;
        int italic_shift;

        index = tg_gui_amiga_font_char_index(
            font, (unsigned int)(unsigned char)text[i]);
        charloc = ((ULONG *)font->tf_CharLoc)[index];
        glyph_pos = (UWORD)(charloc >> 16);
        glyph_width = (UWORD)(charloc & 0xffffUL);
        glyph_x = cursor;
        if (font->tf_CharKern != 0) {
            glyph_x += (int)((WORD *)font->tf_CharKern)[index];
        }
        italic_check = (int)font->tf_Baseline;
        italic_shift = ((rp->AlgoStyle & FSF_ITALIC) != 0)
                           ? italic_check / 2 : 0;
        for (row = 0; row < (int)font->tf_YSize; ++row) {
            UBYTE *dst_row;
            const UBYTE *src_row;
            int col;

            dst_row = template_data + (unsigned long)row * row_bytes;
            src_row = (const UBYTE *)font->tf_CharData +
                      (unsigned long)row * font->tf_Modulo;
            for (col = 0; col < (int)glyph_width; ++col) {
                unsigned int source_bit;

                source_bit = (unsigned int)glyph_pos + (unsigned int)col;
                if ((src_row[source_bit >> 3] &
                     (UBYTE)(0x80U >> (source_bit & 7U))) != 0) {
                    int passes;
                    int pass;

                    passes = ((rp->AlgoStyle & FSF_BOLD) != 0) ? 2 : 1;
                    for (pass = 0; pass < passes; ++pass) {
                        int dx;

                        dx = glyph_x + col + italic_shift - min_x;
                        if (pass != 0) {
                            dx += (int)font->tf_BoldSmear;
                        }
                        if (dx >= 0 && dx < width) {
                            dst_row[dx >> 3] |=
                                (UBYTE)(0x80U >> ((unsigned int)dx & 7U));
                        }
                    }
                }
            }
            if ((rp->AlgoStyle & FSF_ITALIC) != 0) {
                --italic_check;
                if ((italic_check & 1) != 0) {
                    --italic_shift;
                }
            }
        }
        cursor += tg_gui_amiga_char_advance(font, rp, index);
    }
    BltTemplate((PLANEPTR)template_data, 0L, (LONG)row_bytes, rp,
                (LONG)(x + min_x),
                (LONG)(baseline - (int)font->tf_Baseline),
                (LONG)width, (LONG)font->tf_YSize);
    ++tg_gui_afa_template_blits;
    tg_gui_afa_template_chars += length;
    *out_advance = cursor;
    return 1;
}

/* A single-glyph fallback for an unusually large font/run that cannot fit the
   bounded scratch template. Normal UI fonts never take this path. */
static int tg_gui_amiga_blt_text_glyph(struct RastPort *rp, int x,
                                       int baseline, unsigned char c)
{
    struct TextFont *font;
    unsigned long index;
    ULONG charloc;
    UWORD glyph_pos;
    UWORD glyph_width;
    int glyph_x;
    int bold_pass;
    int bold_passes;

    font = rp->Font;
    index = tg_gui_amiga_font_char_index(font, (unsigned int)c);
    charloc = ((ULONG *)font->tf_CharLoc)[index];
    glyph_pos = (UWORD)(charloc >> 16);
    glyph_width = (UWORD)(charloc & 0xffffUL);
    glyph_x = x;
    if (font->tf_CharKern != 0) {
        glyph_x += (int)((WORD *)font->tf_CharKern)[index];
    }
    bold_passes = ((rp->AlgoStyle & FSF_BOLD) != 0) ? 2 : 1;
    for (bold_pass = 0; bold_pass < bold_passes; ++bold_pass) {
        int bold_x;

        bold_x = bold_pass ? (int)font->tf_BoldSmear : 0;
        if ((rp->AlgoStyle & FSF_ITALIC) != 0) {
            int row;
            int italic_check;
            int italic_shift;

            italic_check = (int)font->tf_Baseline;
            italic_shift = italic_check / 2;
            for (row = 0; row < (int)font->tf_YSize; ++row) {
                BltTemplate(
                    (PLANEPTR)((UBYTE *)font->tf_CharData +
                               ((unsigned long)row * font->tf_Modulo) +
                               (glyph_pos >> 3)),
                    (LONG)(glyph_pos & 7U), (LONG)font->tf_Modulo, rp,
                    (LONG)(glyph_x + bold_x + italic_shift),
                    (LONG)(baseline - (int)font->tf_Baseline + row),
                    (LONG)glyph_width, 1L);
                ++tg_gui_afa_template_blits;
                if (tg_gui_profile_active) {
                    ++tg_gui_profile_afa_fallback_blits;
                }
                --italic_check;
                if ((italic_check & 1) != 0) {
                    --italic_shift;
                }
            }
        } else {
            BltTemplate((PLANEPTR)((UBYTE *)font->tf_CharData +
                                   (glyph_pos >> 3)),
                        (LONG)(glyph_pos & 7U), (LONG)font->tf_Modulo, rp,
                        (LONG)(glyph_x + bold_x),
                        (LONG)(baseline - (int)font->tf_Baseline),
                        (LONG)glyph_width, (LONG)font->tf_YSize);
            ++tg_gui_afa_template_blits;
            if (tg_gui_profile_active) {
                ++tg_gui_profile_afa_fallback_blits;
            }
        }
    }
    ++tg_gui_afa_template_chars;
    return tg_gui_amiga_char_advance(font, rp, index);
}

void tg_gui_amiga_blt_text(struct RastPort *rp, int x, int baseline,
                           const char *text, unsigned long length)
{
    unsigned long pos;
    int cursor;

    if (rp == 0 || text == 0 || length == 0UL || rp->Font == 0 ||
        rp->Font->tf_CharData == 0 || rp->Font->tf_CharLoc == 0) {
        return;
    }
    pos = 0UL;
    cursor = x;
    while (pos < length) {
        unsigned long chunk;
        int advance;

        chunk = length - pos;
        if (chunk > TG_GUI_AFA_RUN_CHARS) {
            chunk = TG_GUI_AFA_RUN_CHARS;
        }
        advance = 0;
        while (chunk > 1UL &&
               !tg_gui_amiga_blt_text_run(rp, cursor, baseline,
                                           text + pos, chunk, &advance)) {
            chunk /= 2UL;
        }
        if (chunk == 1UL &&
            !tg_gui_amiga_blt_text_run(rp, cursor, baseline,
                                        text + pos, 1UL, &advance)) {
            advance = tg_gui_amiga_blt_text_glyph(
                rp, cursor, baseline, (unsigned char)text[pos]);
        }
        cursor += advance;
        pos += chunk;
    }
    if ((rp->AlgoStyle & FSF_UNDERLINED) != 0 && cursor > x) {
        RectFill(rp, (LONG)x, (LONG)(baseline + 1), (LONG)(cursor - 1),
                 (LONG)(baseline + 1));
    }
    Move(rp, (LONG)cursor, (LONG)baseline);
}

/* One plain run of text at (x, baseline). */
static void tg_gui_amiga_draw_run(tg_gui_amiga_ctx *ctx, int pen, int x,
                                  int baseline, const char *text,
                                  unsigned long length)
{
    if (length == 0UL || ctx->spoiler) {
        return; /* a covered spoiler draws no letters: its bar comes after */
    }
    if (length > 0x7fffUL) {
        length = 0x7fffUL; /* Text count is 16-bit; clamp defensively */
    }
    /* Trail: position and LENGTH only -- chat content never reaches the log. */
    tg_gui_prim_log("text", x, baseline, (int)length, 0);
    SetAPen(ctx->rport, tg_gui_amiga_resolve_pen(ctx, pen));
    SetDrMd(ctx->rport, JAM1);
    Move(ctx->rport, ctx->origin_x + x, ctx->origin_y + baseline);
    if (ctx->bitmap_text_compat) {
        tg_gui_amiga_blt_text(ctx->rport, ctx->origin_x + x,
                              ctx->origin_y + baseline, text, length);
    } else {
        Text(ctx->rport, (STRPTR)text, (UWORD)length);
    }
}

/* Text with emoji pairs: plain runs go through the font, each pair is a
   glyph cell of the font height whose bottom sits on the descender line,
   so a face lines up with the letters beside it. */
static void tg_gui_amiga_draw_text(tg_gui_backend *backend, int pen, int x,
                                   int baseline, const char *text,
                                   unsigned long length)
{
    tg_gui_amiga_ctx *ctx = (tg_gui_amiga_ctx *)backend->context;
    unsigned long i = 0UL;
    unsigned long run_start = 0UL;
    unsigned long index;
    int cell = 0;
    int x0 = x;

    ++tg_gui_paint_text_calls;
    tg_gui_paint_text_chars += length;

    while (i < length) {
        if (tg_gui_emoji_pair_at(text, length, i, &index) &&
            index >= TG_GUI_CYR_BASE) {
            char bytes[64];
            unsigned long n;
            unsigned long took = tg_gui_cyr_run(text, length, i, bytes,
                                                sizeof(bytes), &n);

            tg_gui_amiga_draw_run(ctx, pen, x, baseline, text + run_start,
                                  i - run_start);
            x += tg_gui_amiga_run_width(ctx, text + run_start, i - run_start);
            if (took > 0UL) {
                x += tg_gui_amiga_cyr_text(ctx, 1, pen, x, baseline, bytes, n);
                i += took;
            } else {
                const char *t = tg_gui_session_emoji_text(index);
                unsigned long tl = (unsigned long)strlen(t);

                tg_gui_amiga_draw_run(ctx, pen, x, baseline, t, tl);
                x += tg_gui_amiga_run_width(ctx, t, tl);
                i += 2UL;
            }
            run_start = i;
        } else if (tg_gui_emoji_pair_at(text, length, i, &index)) {
            int ascent;

            if (cell == 0) {
                cell = tg_gui_amiga_emoji_cell(ctx);
            }
            tg_gui_amiga_draw_run(ctx, pen, x, baseline, text + run_start,
                                  i - run_start);
            x += tg_gui_amiga_run_width(ctx, text + run_start, i - run_start);
            if (cell > 0) {
                ascent = tg_gui_amiga_font_ascent(backend);
                if (!ctx->spoiler) {
                    tg_gui_amiga_glyph_image(backend, index, x,
                                             baseline - ascent,
                                             cell);
                }
                x += cell;
            } else {
                const char *t = tg_gui_session_emoji_text(index);
                unsigned long tl = (unsigned long)strlen(t);

                tg_gui_amiga_draw_run(ctx, pen, x, baseline, t, tl);
                x += tg_gui_amiga_run_width(ctx, t, tl);
            }
            i += 2UL;
            run_start = i;
        } else {
            ++i;
        }
    }
    tg_gui_amiga_draw_run(ctx, pen, x, baseline, text + run_start,
                          i - run_start);
    if (ctx->strike || ctx->spoiler) {
        x += tg_gui_amiga_run_width(ctx, text + run_start, i - run_start);
        if (x > x0) {
            int ascent = tg_gui_amiga_font_ascent(backend);
            int y = baseline - (ascent + 1) / 3;
            int y2 = y;

            if (ctx->spoiler) {
                /* A covered spoiler: a bar in the text's pen where the
                   letters would be, from their tops to the baseline. */
                y = baseline - ascent + 1;
                y2 = baseline;
            }
            /* Struck through: a line one pixel thick across the small
               letters, a third of the ascent above the baseline. */
            SetAPen(ctx->rport, tg_gui_amiga_resolve_pen(ctx, pen));
            SetDrMd(ctx->rport, JAM1);
            RectFill(ctx->rport, ctx->origin_x + x0, ctx->origin_y + y,
                     ctx->origin_x + x - 1, ctx->origin_y + y2);
        }
    }
}

/* Map the renderer's style bitmask to graphics.library soft styles. Bold and
   italic are the algorithmic font styles; code reuses underline. No soft
   strikethrough exists: draw_text rules a line through such text itself.
   The OS clamps to what the font supports. */
static void tg_gui_amiga_set_style(tg_gui_backend *backend, int style)
{
    tg_gui_amiga_ctx *ctx;
    ULONG soft;

    ctx = (tg_gui_amiga_ctx *)backend->context;
    soft = 0UL;
    if ((style & TG_GUI_STYLE_BOLD) != 0) {
        soft |= FSF_BOLD;
    }
    if ((style & TG_GUI_STYLE_ITALIC) != 0) {
        soft |= FSF_ITALIC;
    }
    if ((style & (TG_GUI_STYLE_CODE | TG_GUI_STYLE_UNDERLINE)) != 0) {
        soft |= FSF_UNDERLINED;
    }
    ctx->strike = (style & TG_GUI_STYLE_STRIKE) != 0;
    ctx->spoiler = (style & TG_GUI_STYLE_SPOILER) != 0;
    SetSoftStyle(ctx->rport, soft, FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED);
}

static ULONG tg_gui_amiga_rgb32(unsigned char component)
{
    ULONG c;

    c = (ULONG)component;
    return (c << 24) | (c << 16) | (c << 8) | c;
}

/* The own screen opens with SA_SharePens: Intuition holds the DrawInfo
   pens shared and leaves every other pen free. On a dressed-up Workbench
   (AmiKit) the window frames and the screen's bar are drawn by patches
   with pens of their own, held on the Workbench but free on the clone,
   and the first exact ObtainBestPen for a new colour (an avatar, an
   emoji, a blend) took one and set it: the borders went yellow and the
   bar purple while pictures arrived. So the clone holds, shared and with
   its colour untouched, every pen the Workbench has in use: found by
   asking each one there exclusively for an instant, without its colour
   changed, and giving it straight back. ObtainBestPen can still share
   a held pen when its colour is the one wanted. */
static UBYTE tg_gui_own_screen_pens[256];
static int tg_gui_own_screen_pen_count;

void tg_gui_own_screen_hold_pens(struct Screen *scr)
{
    struct ColorMap *cmap = scr->ViewPort.ColorMap;
    struct Screen *wb = LockPubScreen((CONST_STRPTR)"Workbench");
    struct ColorMap *wbmap;
    int count;
    int i;

    tg_gui_own_screen_pen_count = 0;
    if (wb == 0) {
        return;
    }
    wbmap = wb->ViewPort.ColorMap;
    count = cmap != 0 && wbmap != 0 ? (int)cmap->Count : 0;
    if (wbmap != 0 && (int)wbmap->Count < count) {
        count = (int)wbmap->Count;
    }
    if (count > 256) {
        count = 256;
    }
    /* The clone takes the Workbench's pen numbers but not its colours:
       past the few of the Palette preferences it came up with the system's
       default table (a purple bar, yellow frames on AmiKit). The whole
       palette is copied first, before the screen is shown or drawn on. */
    if (count > 0) {
        static ULONG table[256 * 3 + 2];

        GetRGB32(wbmap, 0UL, (ULONG)count, table + 1);
        table[0] = ((ULONG)count << 16) | 0UL;
        table[(ULONG)count * 3UL + 1UL] = 0UL;
        LoadRGB32(&scr->ViewPort, table);
    }
    /* at least 64 left free for the window's own colours: the low pens,
       where frames and bars live, are held first */
    for (i = 0; i < count && tg_gui_own_screen_pen_count < count - 64; ++i) {
        LONG probe = (LONG)ObtainPen(wbmap, (ULONG)i, 0UL, 0UL, 0UL,
                                     PEN_EXCLUSIVE | PEN_NO_SETCOLOR);

        if (probe == (LONG)i) {
            ReleasePen(wbmap, (ULONG)i); /* free on the Workbench */
            continue;
        }
        if ((LONG)ObtainPen(cmap, (ULONG)i, 0UL, 0UL, 0UL,
                            PEN_NO_SETCOLOR) == (LONG)i) {
            tg_gui_own_screen_pens[tg_gui_own_screen_pen_count++] =
                (UBYTE)i;
        }
    }
    UnlockPubScreen(0, wb);
    if (tg_gui_log_is_enabled()) {
        char line[64];

        sprintf(line, "window: own screen holds %d Workbench pens of %d",
                tg_gui_own_screen_pen_count, count);
        tg_gui_log(line);
    }
}

void tg_gui_own_screen_release_pens(struct Screen *scr)
{
    while (tg_gui_own_screen_pen_count > 0) {
        ReleasePen(scr->ViewPort.ColorMap,
                   (ULONG)tg_gui_own_screen_pens[--tg_gui_own_screen_pen_count]);
    }
}

static void tg_gui_amiga_obtain_pens(tg_gui_amiga_ctx *ctx,
                                     struct ColorMap *cmap)
{
    struct DrawInfo *dri;
    int exact;
    int i;

    ctx->pens_held = 0;
    exact = GetBitMapAttr(ctx->window->WScreen->RastPort.BitMap, BMA_DEPTH) >
            8UL;
    /* The MENU_* pens track the SCREEN's own menu colours (same DrawInfo the
       new-look menubar uses), so the context popup matches the user's theme
       on every lane -- OS4.1 dark menus stay dark, classic grey stays grey.
       The pens belong to the system: obtained stays -1, never ReleasePen'd.
       No DrawInfo (or a missing pen) falls back to the table RGB below. */
    dri = GetScreenDrawInfo(ctx->window->WScreen);
    for (i = 0; i < TG_GUI_PEN_COUNT; ++i) {
        if (dri != 0 && i >= TG_GUI_PEN_MENU_BACK &&
            i <= TG_GUI_PEN_MENU_FRAME && /* MENU pens only: PEN_LINK sits
                                             above them and must keep its
                                             own blue, not the system
                                             shadow the fallback picked */
            (int)dri->dri_NumPens > BACKGROUNDPEN) { /* highest index used */
            UWORD *p = dri->dri_Pens;

            ctx->pens_obtained[i] = -1;
            ctx->pens[i] =
                (i == TG_GUI_PEN_MENU_BACK)     ? (LONG)p[BACKGROUNDPEN]
                : (i == TG_GUI_PEN_MENU_TEXT)   ? (LONG)p[TEXTPEN]
                : (i == TG_GUI_PEN_MENU_FILL)   ? (LONG)p[FILLPEN]
                : (i == TG_GUI_PEN_MENU_FILLTEXT) ? (LONG)p[FILLTEXTPEN]
                                                  : (LONG)p[SHADOWPEN];
            continue;
        }
        if (tg_gui_skin_screen && dri != 0 &&
            (int)dri->dri_NumPens > BACKGROUNDPEN) {
            /* 0.9 step 11, the screen's skin: each role on one of the
               screen's own pens, its colour read back for the smoothing */
            UWORD *p = dri->dri_Pens;
            ULONG c[3];
            LONG pen;

            pen = i == TG_GUI_PEN_WINDOW        ? (LONG)p[BACKGROUNDPEN]
                  : i == TG_GUI_PEN_SURFACE     ? (LONG)p[SHINEPEN]
                  : i == TG_GUI_PEN_TEXT        ? (LONG)p[TEXTPEN]
                  : i == TG_GUI_PEN_TEXT_DIM    ? (LONG)p[SHADOWPEN]
                  : i == TG_GUI_PEN_ACCENT      ? (LONG)p[FILLPEN]
                  : i == TG_GUI_PEN_ACCENT_TEXT ? (LONG)p[FILLTEXTPEN]
                  : i == TG_GUI_PEN_SELECT      ? (LONG)p[FILLPEN]
                  : i == TG_GUI_PEN_BADGE       ? (LONG)p[FILLPEN]
                  : i == TG_GUI_PEN_BADGE_TEXT  ? (LONG)p[FILLTEXTPEN]
                  : i == TG_GUI_PEN_READ        ? (LONG)p[SHINEPEN]
                  : (int)dri->dri_NumPens > HIGHLIGHTTEXTPEN
                      ? (LONG)p[HIGHLIGHTTEXTPEN] /* LINK */
                      : (LONG)p[FILLPEN];
            ctx->pens_obtained[i] = -1;
            ctx->pens[i] = pen;
            GetRGB32(cmap, (ULONG)pen, 1UL, c);
            tg_gui_dark_pens[i].r = (unsigned char)(c[0] >> 24);
            tg_gui_dark_pens[i].g = (unsigned char)(c[1] >> 24);
            tg_gui_dark_pens[i].b = (unsigned char)(c[2] >> 24);
            continue;
        }
        /* Keep the raw result so release frees ONLY what was really obtained;
           the drawing value falls back to a stock pen when obtain fails, but
           that fallback must never be passed to ReleasePen. */
        ctx->pens_obtained[i] =
            tg_gui_amiga_obtain_rgb(cmap, &tg_gui_dark_pens[i], exact);
        ctx->pens[i] = (ctx->pens_obtained[i] == -1)
                           ? ((i == TG_GUI_PEN_WINDOW) ? 0L : 1L)
                           : ctx->pens_obtained[i];
    }
    if (dri != 0) {
        FreeScreenDrawInfo(ctx->window->WScreen, dri); /* pen NUMBERS copied */
    }
    for (i = 0; i < TG_GUI_AVATAR_COLORS; ++i) {
        ctx->avatar_obtained[i] =
            tg_gui_amiga_obtain_rgb(cmap, &tg_gui_avatar_rgb[i], exact);
        ctx->avatar_pens[i] =
            (ctx->avatar_obtained[i] == -1) ? 1L : ctx->avatar_obtained[i];
        /* A name that finds no pen of its own keeps the avatar's. */
        ctx->name_obtained[i] =
            tg_gui_amiga_obtain_rgb(cmap, &tg_gui_name_rgb[i], exact);
        ctx->name_pens[i] = (ctx->name_obtained[i] == -1)
                                ? ctx->avatar_pens[i]
                                : ctx->name_obtained[i];
    }
    ctx->pens_held = 1;
    if (tg_gui_log_is_enabled()) {
        char line[128];

        /* Two roles on one pen flatten the window: say so in the log. */
        sprintf(line, "window: %s pens, window %ld surface %ld select %ld",
                exact ? "exact" : "shared", (long)ctx->pens[TG_GUI_PEN_WINDOW],
                (long)ctx->pens[TG_GUI_PEN_SURFACE],
                (long)ctx->pens[TG_GUI_PEN_SELECT]);
        tg_gui_log(line);
    }
}

void tg_gui_amiga_release_pens(tg_gui_amiga_ctx *ctx,
                               struct ColorMap *cmap)
{
    int i;

    if (!ctx->pens_held) {
        return;
    }
    for (i = 0; i < TG_GUI_PEN_COUNT; ++i) {
        if (ctx->pens_obtained[i] != -1) {
            ReleasePen(cmap, ctx->pens_obtained[i]);
        }
    }
    for (i = 0; i < TG_GUI_AVATAR_COLORS; ++i) {
        if (ctx->avatar_obtained[i] != -1) {
            ReleasePen(cmap, ctx->avatar_obtained[i]);
        }
        if (ctx->name_obtained[i] != -1) {
            ReleasePen(cmap, ctx->name_obtained[i]);
        }
    }
    tg_gui_av_release_pool(cmap); /* the shared real-avatar pen pool */
    tg_gui_amiga_blend_release(cmap); /* the round-chrome edge blends */
    ctx->pens_held = 0;
}

void tg_gui_amiga_measure_geometry(tg_gui_amiga_ctx *ctx)
{
    struct Window *w;

    w = ctx->window;
    ctx->origin_x = w->BorderLeft;
    ctx->origin_y = w->BorderTop;
    ctx->inner_w = (int)w->Width - w->BorderLeft - w->BorderRight;
    ctx->inner_h = (int)w->Height - w->BorderTop - w->BorderBottom;
    if (ctx->inner_w < 1) {
        ctx->inner_w = 1;
    }
    if (ctx->inner_h < 1) {
        ctx->inner_h = 1;
    }
}

/* Mirrors the selected chat's name into the header title so the title line
   tracks the highlighted sidebar row as the user navigates. */
void tg_gui_window_apply_selection(tg_gui_state *state)
{
    const char *name;
    unsigned long i;

    if (state == 0 || state->chat_count <= 0) {
        return;
    }
    if (state->selected_chat < 0) {
        state->selected_chat = 0;
    }
    if (state->selected_chat >= state->chat_count) {
        state->selected_chat = state->chat_count - 1;
    }
    name = state->chats[state->selected_chat].name;
    for (i = 0UL; i + 1UL < (unsigned long)sizeof(state->title) &&
                  name[i] != '\0'; ++i) {
        state->title[i] = name[i];
    }
    state->title[i] = '\0';
    tg_gui_note_open_chat(state);
}

/* Serialize every direct render against Intuition's layer machinery.
   OpenWindowTagList guarantees only a non-NULL Window -- NOT when the layer is
   safe to draw -- and the input.device/intuition task edits this window's
   ClipRect list at activation, sizing and dragging. An unserialized RastPort
   write while it does so corrupts the cliprect chain and, on MorphOS, freezes
   the whole box inside layers3d (DSI). LockLayerRom()/UnlockLayerRom() (the only
   layers.library pair the autodocs sanction for Intuition windows; reached here
   through graphics.library / GfxBase, already open, so no extra library) blocks
   Intuition from touching the layer while we render. The bracket is short (one
   full renderer paint of pure graphics ops -- no Intuition calls inside, which
   the LockLayer autodoc forbids) and rport->Layer is the window's layer for our
   non-GIMMEZEROZERO window. The IDCMP_REFRESHWINDOW path does NOT use these: it
   already runs inside BeginRefresh()'s own layer lock. */
/* Free the off-screen double-buffer if present. Safe when buf_bm==0. */
void tg_gui_amiga_buffer_free(tg_gui_amiga_ctx *ctx)
{
    if (ctx->buf_bm != 0) {
        /* BltBitMapRastPort() may return while the source bitmap is still in
           use. NEWSIZE reaches here soon after the last frame; freeing that
           source early corrupts RTG/blitter state and can freeze the machine. */
        WaitBlit();
        FreeBitMap(ctx->buf_bm);
        ctx->buf_bm = 0;
    }
    ctx->buf_ok = 0;
    ctx->buf_w = 0;
    ctx->buf_h = 0;
    ctx->popup_count = 0;
}

/* AfA_OS performs opaque resize by stretching the window's current pixels
   before it asks the application for intermediate refreshes. Blank the client
   area once at the first NEWSIZE so it stretches only a stable background,
   not stale chat rows. Native systems do not need the extra fill. */
void tg_gui_amiga_resize_blank(tg_gui_amiga_ctx *ctx)
{
    struct Layer *layer;

    if (ctx == 0 || ctx->rport == 0 || ctx->window == 0 ||
        ctx->inner_w <= 0 || ctx->inner_h <= 0) {
        return;
    }
    tg_gui_log("resize: blank begin");
    WaitBlit();
    layer = ctx->rport->Layer;
    if (layer != 0) {
        LockLayerRom(layer);
    }
    SetAPen(ctx->rport, ctx->pens[TG_GUI_PEN_WINDOW]);
    RectFill(ctx->rport, ctx->origin_x, ctx->origin_y,
             ctx->origin_x + ctx->inner_w - 1,
             ctx->origin_y + ctx->inner_h - 1);
    if (layer != 0) {
        UnlockLayerRom(layer);
    }
    WaitBlit();
    tg_gui_log("resize: blank done");
}

/* (Re)allocate the off-screen buffer to the CURRENT inner_w/inner_h as a friend
   of the window bitmap, so depth/format/placement match (chunky on a gfx card,
   planar on AGA) and the blit is native. Frees any old buffer first. On any
   failure leaves buf_ok==0 so the paint path falls back to direct rendering.
   MUST run after tg_gui_amiga_measure_geometry() so the geometry is current. */
void tg_gui_amiga_buffer_alloc(tg_gui_amiga_ctx *ctx)
{
    struct BitMap *src;
    struct BitMap *bm;
    int w;
    int h;
    unsigned long depth;
    int minplanes;

    tg_gui_amiga_buffer_free(ctx);
    if (ctx->window == 0 || ctx->rport == 0 || ctx->rport->BitMap == 0) {
        return;
    }
    src = ctx->rport->BitMap;
    w = ctx->inner_w;
    h = ctx->inner_h;
    if (w < 8 || h < 8) {
        return; /* below the window minimum: skip buffering */
    }
    depth = (unsigned long)GetBitMapAttr(src, BMA_DEPTH);
    /* On a truecolour screen the buffer has to share the screen's pixel
       format, or cybergraphics will not write the inline photos into it: they
       were then drawn on the window after the copy, so every full repaint
       showed their place empty for a moment. On MorphOS the friend bitmap
       passes on its format only with BMF_MINPLANES (checked: the log went
       from "window cgx path" to "buffer cgx self-check passed"). AROS already
       gets it without the flag; the other lanes keep the old call until a
       field log shows "rtg 0" on a truecolour screen there. */
    bm = 0;
    minplanes = 0;
#if defined(__MORPHOS__) || defined(__MORPHOS)
    if (depth > 8UL) {
        bm = AllocBitMap((ULONG)w, (ULONG)h, (ULONG)depth, BMF_MINPLANES,
                         src);
        minplanes = bm != 0;
    }
#endif
    if (bm == 0) {
        bm = AllocBitMap((ULONG)w, (ULONG)h, (ULONG)depth, 0UL, src);
    }
    if (bm == 0) {
        tg_gui_log("window: double-buffer alloc failed, direct render");
        return;
    }
    {
        /* Sized + depth line for the field log: an RTG setup that dies in the
           first paint tells us here what pixel format it was running, and
           whether cybergraphics sees the buffer as one of its bitmaps. */
        char line[128];
        unsigned long rtg = 0UL;

#if defined(TG_GUI_HAVE_CYBERGRAPHICS)
        if (CyberGfxBase != 0) {
            rtg = tg_gui_cgx_get_map_attr(bm, CYBRMATTR_ISCYBERGFX) != 0UL;
        }
#endif
        sprintf(line, "window: double-buffer %dx%d depth %lu minplanes %d rtg %lu",
                w, h, depth, minplanes, rtg);
        tg_gui_log(line);
    }
    InitRastPort(&ctx->buf_rp);
    ctx->buf_rp.BitMap = bm;
    /* InitRastPort does NOT inherit a font; text_width()/draw_text() read it from
       ctx->rport (== &buf_rp during the off-screen pass), so set it now. */
    SetFont(&ctx->buf_rp, ctx->rport->Font);
    if (ctx->buf_rp.Font == 0) {
        FreeBitMap(bm);
        tg_gui_log("window: double-buffer has no font, direct render");
        return;
    }
    ctx->buf_bm = bm;
    ctx->buf_w = w;
    ctx->buf_h = h;
    ctx->buf_ok = 1;
    if (!ctx->photo_cgx_failed) {
        ctx->photo_cgx_checked = 0;
        ctx->photo_cgx_usable = 0;
    }
}

/* Full-window paint. With the off-screen buffer, render the whole frame INTO it
   (no layer, no lock), then copy it to the window in ONE BltBitMapRastPort under
   the same LockLayerRom discipline the direct path used -- the window only ever
   shows complete frames, so the clear-then-draw flicker is gone. Falls back to
   the direct render when no buffer is available (alloc failed / window too
   small). */
static void tg_gui_window_paint_body(const tg_gui_state *state,
                                     tg_gui_backend *backend)
{
    tg_gui_amiga_ctx *c = (tg_gui_amiga_ctx *)backend->context;
    struct Layer *layer;
    /* One-shot trail (--gui-live-debug) around the FIRST full paint: an AmiKit
       12/13 field setup dies between "setup done" and "opened", and this names
       the killer half -- the off-screen render (no lock held) or the blit.
       tg_gui_log does DOS I/O, so the blit probes stay OUTSIDE LockLayerRom. */
    static int first_logged;

    if (c == 0 || c->rport == 0) {
        return;
    }
    tg_gui_av_paint_spent_ms = 0UL; /* each paint gets its avatar budget */
    tg_gui_photo_frame_begin();
    tg_gui_photo_direct_begin(c);
    layer = c->rport->Layer;
    if (c->buf_ok && c->buf_bm != 0 &&
        c->buf_w == c->inner_w && c->buf_h == c->inner_h) {
        struct RastPort *saved_rport = c->rport;
        int saved_ox = c->origin_x;
        int saved_oy = c->origin_y;
        int profile_paint;
        clock_t profile_start;
        clock_t profile_render_done;
        clock_t profile_blit_done;

        profile_paint = c->bitmap_text_compat && tg_gui_log_is_enabled() &&
                        c->afa_profile_paints < 24U;
        profile_start = (clock_t)-1;
        profile_render_done = (clock_t)-1;
        profile_blit_done = (clock_t)-1;

        /* The previous frame copy may still be reading this bitmap. Do not
           modify its pixels until the blitter has finished with the source. */
        WaitBlit();
        if (profile_paint) {
            tg_gui_profile_prims = 0UL;
            tg_gui_profile_photo_rgb_rows = 0UL;
            tg_gui_profile_photo_pen_runs = 0UL;
            tg_gui_profile_afa_fallback_blits = 0UL;
            tg_gui_afa_template_blits = 0UL;
            tg_gui_afa_template_chars = 0UL;
            profile_start = clock();
            tg_gui_profile_active = 1;
        }
        if (!first_logged) {
            tg_gui_log("paint1: off-screen render start");
            /* First buffered render only: one line per primitive, so a crash
               inside a graphics call names it. No lock is held here. */
            tg_gui_prim_trail = 1;
            if (c->bitmap_text_compat) {
                tg_gui_afa_template_blits = 0UL;
                tg_gui_afa_template_chars = 0UL;
            }
        }
        c->rport = &c->buf_rp;
        c->origin_x = 0;
        c->origin_y = 0;
        c->popup_count = 0;
        TG_GUI_PHASE("paint: render");
        tg_gui_paint(state, backend);
        if (profile_paint) {
            tg_gui_profile_active = 0;
            profile_render_done = clock();
        }
        tg_gui_prim_trail = 0;
        c->rport = saved_rport;
        c->origin_x = saved_ox;
        c->origin_y = saved_oy;

        if (!first_logged && c->bitmap_text_compat &&
            tg_gui_log_is_enabled()) {
            char line[96];

            sprintf(line, "paint1: afa templates %lu for %lu chars",
                    tg_gui_afa_template_blits, tg_gui_afa_template_chars);
            tg_gui_log(line);
        }

        if (!first_logged) {
            tg_gui_log("paint1: blit start");
        }
        TG_GUI_PHASE("paint: blit, layer locked");
        if (layer != 0) {
            LockLayerRom(layer);
        }
        BltBitMapRastPort(c->buf_bm, 0, 0, c->rport, saved_ox, saved_oy,
                          c->inner_w, c->inner_h, 0xC0);
        (void)tg_gui_photo_direct_replay(c, 0, 0,
                                         c->inner_w, c->inner_h);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        tg_gui_photo_direct_report(c);
        if (profile_paint) {
            char line[160];
            unsigned long render_ticks;
            unsigned long blit_ticks;

            /* Complete the debug sample before reading the clock. This wait is
               gated by --gui-live-debug and never burdens normal painting. */
            WaitBlit();
            profile_blit_done = clock();
            render_ticks = (profile_start != (clock_t)-1 &&
                            profile_render_done != (clock_t)-1 &&
                            profile_render_done >= profile_start)
                ? (unsigned long)(profile_render_done - profile_start) : 0UL;
            blit_ticks = (profile_render_done != (clock_t)-1 &&
                          profile_blit_done != (clock_t)-1 &&
                          profile_blit_done >= profile_render_done)
                ? (unsigned long)(profile_blit_done - profile_render_done) : 0UL;
            sprintf(line, "paint: afa ticks render=%lu blit=%lu hz=%lu prim=%lu",
                    render_ticks, blit_ticks, (unsigned long)CLOCKS_PER_SEC,
                    tg_gui_profile_prims);
            tg_gui_log(line);
            sprintf(line,
                    "paint: afa text blits=%lu chars=%lu fallback=%lu photo rgbrows=%lu penruns=%lu",
                    tg_gui_afa_template_blits, tg_gui_afa_template_chars,
                    tg_gui_profile_afa_fallback_blits,
                    tg_gui_profile_photo_rgb_rows,
                    tg_gui_profile_photo_pen_runs);
            tg_gui_log(line);
            ++c->afa_profile_paints;
        }
        if (!first_logged) {
            tg_gui_log("paint1: blit done");
            first_logged = 1;
        }
    } else {
        if (!first_logged) {
            tg_gui_log("paint1: direct render start (no buffer)");
        }
        /* The renderer's own trail would write to disk INSIDE the lock: off. */
        tg_gui_paint_trail_off();
        TG_GUI_PHASE("paint: direct, layer locked");
        if (layer != 0) {
            LockLayerRom(layer);
        }
        tg_gui_paint(state, backend);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        tg_gui_photo_direct_report(c);
        if (!first_logged) {
            tg_gui_log("paint1: direct render done");
            first_logged = 1;
        }
    }
    tg_gui_photo_cache_visibility_changed();
}

static int tg_gui_slow_paints_logged;

/* A full paint, timed: with --gui-live-debug one that takes a second or
   more says where its work went (how much text was measured and drawn), so a
   field log can tell layout from drawing. */
void tg_gui_window_paint(const tg_gui_state *state,
                         tg_gui_backend *backend)
{
    unsigned long start;
    unsigned long spent;

    tg_gui_paint_meas_calls = 0UL;
    tg_gui_paint_meas_chars = 0UL;
    tg_gui_paint_text_calls = 0UL;
    tg_gui_paint_text_chars = 0UL;
    start = tg_gui_photo_now_ms();
    TG_GUI_PHASE("paint");
    tg_gui_window_paint_body(state, backend);
    TG_GUI_PHASE("paint done");
    spent = tg_gui_photo_elapsed_ms(start, tg_gui_photo_now_ms());
    if (spent >= TG_GUI_SLOW_PAINT_MS && tg_gui_log_is_enabled() &&
        tg_gui_slow_paints_logged < 40) {
        char line[160];

        ++tg_gui_slow_paints_logged;
        sprintf(line,
                "paint: %lu ms, measured %lu texts (%lu chars), drew %lu "
                "(%lu chars)",
                spent, tg_gui_paint_meas_calls, tg_gui_paint_meas_chars,
                tg_gui_paint_text_calls, tg_gui_paint_text_chars);
        tg_gui_log(line);
    }
}

/* Caret-only blink repaint. With the buffer, re-render just the focused strip
   into it (tg_gui_paint_caret touches only that strip), then blit the whole
   already-current buffer -- correct and flicker-free; the blink only runs while a
   field is focused, so the 2 Hz full copy is cheap. */
/* A painter that fills one region on its own and returns its rect, or
   declines (0) when something else may cover it. */
typedef int (*tg_gui_area_painter)(const tg_gui_state *state,
                                   tg_gui_backend *backend,
                                   tg_gui_rect *out_rect);

/* Repaint just that region: render it into the off-screen buffer and copy
   only its rect to the window, or fall back to the full paint when the
   painter declines. */
static void tg_gui_window_paint_area(const tg_gui_state *state,
                                     tg_gui_backend *backend,
                                     tg_gui_area_painter area)
{
    tg_gui_amiga_ctx *c = (tg_gui_amiga_ctx *)backend->context;
    struct Layer *layer;
    tg_gui_rect r;
    int ok;

    if (c == 0 || c->rport == 0) {
        return;
    }
    layer = c->rport->Layer;
    if (c->buf_ok && c->buf_bm != 0 &&
        c->buf_w == c->inner_w && c->buf_h == c->inner_h) {
        struct RastPort *saved_rport = c->rport;
        int saved_ox = c->origin_x;
        int saved_oy = c->origin_y;

        TG_GUI_PHASE("paint area");
        WaitBlit(); /* the last copy may still be reading the buffer */
        c->rport = &c->buf_rp;
        c->origin_x = 0;
        c->origin_y = 0;
        ok = area(state, backend, &r);
        c->rport = saved_rport;
        c->origin_x = saved_ox;
        c->origin_y = saved_oy;
        if (!ok) {
            tg_gui_window_paint(state, backend);
            return;
        }
        if (r.x < 0) {
            r.w += r.x;
            r.x = 0;
        }
        if (r.y < 0) {
            r.h += r.y;
            r.y = 0;
        }
        if (r.x + r.w > c->inner_w) {
            r.w = c->inner_w - r.x;
        }
        if (r.y + r.h > c->inner_h) {
            r.h = c->inner_h - r.y;
        }
        if (r.w <= 0 || r.h <= 0) {
            return;
        }
        TG_GUI_PHASE("paint area: blit, layer locked");
        if (layer != 0) {
            LockLayerRom(layer);
        }
        BltBitMapRastPort(c->buf_bm, r.x, r.y, c->rport, saved_ox + r.x,
                          saved_oy + r.y, r.w, r.h, 0xC0);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        TG_GUI_PHASE("paint area done");
    } else {
        TG_GUI_PHASE("paint area: direct, layer locked");
        if (layer != 0) {
            LockLayerRom(layer);
        }
        ok = area(state, backend, &r);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        TG_GUI_PHASE("paint area done");
        if (!ok) {
            tg_gui_window_paint(state, backend);
        }
    }
}

/* Transfer progress: the status bar alone, rendered in the off-screen buffer
   and copied to the window as one strip. The full paint replays every inline
   photo straight onto the window after its copy, so repainting everything for
   each new percentage made the photos flash several times a second on a
   Vampire, and cost 260 ms a part. Without a buffer the strip is drawn in
   place; whenever the bar is not the whole story (a menu open) the full
   paint runs as before. */
void tg_gui_window_paint_status(const tg_gui_state *state,
                                tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_status_bar);
}

/* The context menu's own box: opening it and moving its hover only change
   the menu, which is opaque and drawn last. A full repaint for every item the
   pointer crossed cost about three seconds each on a stock A1200 and made the
   menu hard to aim at. */
void tg_gui_window_paint_context_menu(const tg_gui_state *state,
                                      tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_context_menu_area);
}

/* The chat list alone, after avatars built in the background: a full paint
   per batch cost about three seconds on a stock A1200. */
void tg_gui_window_paint_sidebar(const tg_gui_state *state,
                                 tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_sidebar_area);
}

/* The chat header alone, when only its typing line changed: in a busy group
   that happens every few seconds, and each whole repaint for it cost about
   two seconds on a stock A1200. */
void tg_gui_window_paint_header(const tg_gui_state *state,
                                tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_header_area);
}

/* A session call reported a change: a typing line alone asks only for the
   header, anything else (or a change it did not name) for a full paint. */
void tg_gui_window_paint_caret(const tg_gui_state *state,
                               tg_gui_backend *backend)
{
    tg_gui_amiga_ctx *c = (tg_gui_amiga_ctx *)backend->context;
    struct Layer *layer;

    if (c == 0 || c->rport == 0) {
        return;
    }
    layer = c->rport->Layer;
    if (c->buf_ok && c->buf_bm != 0 &&
        c->buf_w == c->inner_w && c->buf_h == c->inner_h) {
        struct RastPort *saved_rport = c->rport;
        int saved_ox = c->origin_x;
        int saved_oy = c->origin_y;
        int blit_x = 0;
        int blit_y = 0;
        int blit_w = c->inner_w;
        int blit_h = c->inner_h;

        WaitBlit();
        c->rport = &c->buf_rp;
        c->origin_x = 0;
        c->origin_y = 0;
        /* Search/login caret paints retain the rest of the buffer. Only the
           composer painter rebuilds its popup areas along with the input. */
        if (state->mode == TG_GUI_MODE_CHAT && !state->search_active) {
            c->popup_count = 0;
        }
        tg_gui_paint_caret(state, backend);
        c->rport = saved_rport;
        c->origin_x = saved_ox;
        c->origin_y = saved_oy;

        /* An ordinary composer edit or caret blink touches only the bottom
           input strip. Copying the complete RTG bitmap for every key made a
           PiStorm feel like a slow 030, and on a stock A1200 every full copy
           moves 200 KB of Chip RAM. Keep the full copy for popups and other
           modes whose dirty geometry is wider. */
        if (state->mode == TG_GUI_MODE_CHAT && !state->search_active &&
            !state->mention_active && !state->ctx_visible &&
            !state->emoji_active && !state->sticker_active) {
            int input_h;
            int sidebar_w;
            int content_h;

            input_h = tg_gui_input_layout_height(state, backend);
            sidebar_w = tg_gui_sidebar_w(c->inner_w);
            content_h = c->inner_h - (c->line_h + 6);
            blit_x = sidebar_w + 8;
            blit_y = content_h - input_h;
            blit_w = c->inner_w - blit_x - 8;
            blit_h = input_h;
        } else if (state->mode == TG_GUI_MODE_CHAT && state->search_active &&
                   !state->ctx_visible) {
            blit_x = 0;
            blit_y = 0;
            blit_w = tg_gui_sidebar_w(c->inner_w);
            blit_h = c->line_h + 10;
        } else if (state->mode != TG_GUI_MODE_CHAT) {
            tg_gui_rect box = tg_gui_login_input_rect(c->inner_w, c->inner_h,
                                                      c->line_h);

            blit_x = box.x;
            blit_y = box.y;
            blit_w = box.w;
            blit_h = box.h;
        }
        if (blit_x < 0 || blit_y < 0 || blit_w <= 0 || blit_h <= 0 ||
            blit_x + blit_w > c->inner_w ||
            blit_y + blit_h > c->inner_h) {
            blit_x = 0;
            blit_y = 0;
            blit_w = c->inner_w;
            blit_h = c->inner_h;
        }
        if (layer != 0) {
            LockLayerRom(layer);
        }
        BltBitMapRastPort(c->buf_bm, blit_x, blit_y, c->rport,
                          saved_ox + blit_x, saved_oy + blit_y,
                          blit_w, blit_h, 0xC0);
        (void)tg_gui_photo_direct_replay(c, blit_x, blit_y,
                                         blit_w, blit_h);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        tg_gui_photo_direct_report(c);
    } else {
        if (layer != 0) {
            LockLayerRom(layer);
        }
        tg_gui_paint_caret(state, backend);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        tg_gui_photo_direct_report(c);
    }
}

/* During ordinary composer edits, redraw only the input strip when its height
   and popup footprint did not change, on every system. A full paint per key
   took about 3 s on a stock A1200, where the renderer runs at -O0 on a
   14 MHz 68020, and AfA's bitmap-font fallback made it slow on fast 68k
   machines too. The caret blink has always redrawn the input row this way. */
/* Up to this many slow key repaints a session get a line in the debug log. */
static int tg_gui_slow_keys_logged;

void tg_gui_window_paint_composer_edit(tg_gui_state *state,
                                        tg_gui_backend *backend,
                                        int old_input_h,
                                        int old_mention_active)
{
    tg_gui_amiga_ctx *ctx;
    int new_input_h;
    int strip;
    unsigned long start;
    unsigned long spent;

    start = tg_gui_photo_now_ms();
    ctx = (tg_gui_amiga_ctx *)backend->context;
    new_input_h = tg_gui_input_layout_height(state, backend);
    strip = ctx != 0 && !old_mention_active && !state->mention_active &&
            old_input_h > 0 && old_input_h == new_input_h;
    if (strip) {
        tg_gui_window_paint_caret(state, backend);
    } else {
        tg_gui_window_paint(state, backend);
    }
    /* With --gui-live-debug, a key that took a fifth of a second or more to
       show says so, and whether the input row alone was redrawn. */
    spent = tg_gui_photo_elapsed_ms(start, tg_gui_photo_now_ms());
    if (spent >= 200UL && tg_gui_log_is_enabled() &&
        tg_gui_slow_keys_logged < 40) {
        char line[64];

        ++tg_gui_slow_keys_logged;
        sprintf(line, "key paint: %lu ms (%s)", spent,
                strip ? "input row" : "whole window");
        tg_gui_log(line);
    }
}
/* Bounded copy into a fixed UI buffer (status/title) -- never overflows even if
   a future string grows past the field. */
void tg_gui_window_copy(char *dest, unsigned long size, const char *src)
{
    unsigned long i;

    if (dest == 0 || size == 0UL) {
        return;
    }
    for (i = 0UL; i + 1UL < size && src != 0 && src[i] != '\0'; ++i) {
        dest[i] = src[i];
    }
    dest[i] = '\0';
}

/* The panel's pictures (where "Sticker pictures" is on and a WEBP datatype
   reads them): each sticker's still, fetched by the photo pipeline into
   its usual cache on disk, read by the datatype and reduced to the cell
   once, kept here as RGB (and pens on a screen of 256 colours or fewer).
   The photo pipeline's own slots are a handful, for the chat's photos; a
   panel shows dozens at once, so they live here, a slot each, made one at
   a time at quiet moments, the cells in view first, and freed when the
   panel closes (the disk cache makes the next opening fast). */
#if defined(__m68k__)
#define TG_GUI_STK_SLOTS 40
#else
#define TG_GUI_STK_SLOTS 120
#endif
#define TG_GUI_STK_GRID_MAX 72
typedef struct tg_gui_stk_slot {
    unsigned long id_hi;
    unsigned long id_lo;
    int state; /* 0 free, 1 ready, -1 could not be read */
    int grid;
    int pens_ok;
    unsigned char *rgb; /* grid * grid * 3 */
    unsigned char *pen; /* grid * grid, on demand */
    unsigned long used;
} tg_gui_stk_slot;
static tg_gui_stk_slot tg_gui_stk_slots[TG_GUI_STK_SLOTS];
static unsigned long tg_gui_stk_clock;
static int tg_gui_stk_grid;    /* the cell's picture side, as last painted */
int tg_gui_stk_waiting; /* a painted cell had no picture yet */
int tg_gui_stk_any;     /* a slot was used since the last free */
/* when each cell's still was first asked for; one that has not come after
   this long is given up, so the rest are not held behind it */
#define TG_GUI_STK_WAIT_SECONDS 30UL
time_t tg_gui_stk_asked_at[TG_GUI_STICKER_CELLS_MAX];

void tg_gui_stk_free_all(void)
{
    int i;

    for (i = 0; i < TG_GUI_STK_SLOTS; ++i) {
        free(tg_gui_stk_slots[i].rgb);
        free(tg_gui_stk_slots[i].pen);
        memset(&tg_gui_stk_slots[i], 0, sizeof(tg_gui_stk_slots[i]));
    }
    tg_gui_stk_waiting = 0;
    tg_gui_stk_any = 0;
}

static tg_gui_stk_slot *tg_gui_stk_find(unsigned long id_hi,
                                        unsigned long id_lo)
{
    int i;

    for (i = 0; i < TG_GUI_STK_SLOTS; ++i) {
        if (tg_gui_stk_slots[i].state != 0 &&
            tg_gui_stk_slots[i].id_hi == id_hi &&
            tg_gui_stk_slots[i].id_lo == id_lo) {
            return &tg_gui_stk_slots[i];
        }
    }
    return 0;
}

typedef struct tg_gui_stk_src {
    const unsigned char *rgb;
    int grid;
} tg_gui_stk_src;

static void tg_gui_stk_shade(const void *data, int w, int h, int x, int y,
                             unsigned char *px)
{
    const tg_gui_stk_src *src = (const tg_gui_stk_src *)data;
    const unsigned char *p =
        src->rgb + (((y * src->grid) / h) * src->grid + (x * src->grid) / w) *
                       3;

    px[0] = p[0];
    px[1] = p[1];
    px[2] = p[2];
}

static int tg_gui_amiga_sticker_image(tg_gui_backend *backend,
                                      unsigned long id_hi,
                                      unsigned long id_lo, tg_gui_rect rect)
{
    tg_gui_amiga_ctx *ctx = (tg_gui_amiga_ctx *)backend->context;
    tg_gui_stk_slot *slot;
    tg_gui_stk_src src;
    int x;
    int y;

    if (ctx == 0 || rect.w <= 0 || rect.h <= 0 || tg_gui_av_cmap == 0) {
        return 0;
    }
    tg_gui_stk_grid = rect.w > TG_GUI_STK_GRID_MAX ? TG_GUI_STK_GRID_MAX
                                                   : rect.w;
    slot = tg_gui_stk_find(id_hi, id_lo);
    if (slot == 0) {
        tg_gui_stk_waiting = 1; /* the background turn makes it */
        return 0;
    }
    if (slot->state != 1) {
        return 0; /* could not be read: the emoji */
    }
    slot->used = ++tg_gui_stk_clock;
    src.rgb = slot->rgb;
    src.grid = slot->grid;
    if (ctx->photo_truecolor &&
        tg_gui_amiga_rgb_compose(ctx, rect, tg_gui_stk_shade, &src)) {
        return 1;
    }
    if (!slot->pens_ok) {
        unsigned long n = (unsigned long)slot->grid * (unsigned long)slot->grid;
        unsigned long px;

        if (slot->pen == 0) {
            slot->pen = (unsigned char *)malloc((size_t)n);
            if (slot->pen == 0) {
                return 0;
            }
        }
        for (px = 0UL; px < n; ++px) {
            LONG p = tg_gui_av_pen_for(slot->rgb + px * 3UL);

            if (p == -1) {
                return 0;
            }
            slot->pen[px] = (unsigned char)p;
        }
        slot->pens_ok = 1;
    }
    for (y = 0; y < rect.h; ++y) {
        int grid = slot->grid;
        int sy = (y * grid) / rect.h;

        x = 0;
        while (x < rect.w) {
            unsigned char p = slot->pen[sy * grid + (x * grid) / rect.w];
            int run = x + 1;

            while (run < rect.w &&
                   slot->pen[sy * grid + ((run * grid) / rect.w)] == p) {
                ++run;
            }
            SetAPen(ctx->rport, (LONG)p);
            RectFill(ctx->rport, ctx->origin_x + rect.x + x,
                     ctx->origin_y + rect.y + y,
                     ctx->origin_x + rect.x + run - 1,
                     ctx->origin_y + rect.y + y);
            x = run;
        }
    }
    return 1;
}

/* A slot for a picture: a free one, else the one least recently drawn. */
static tg_gui_stk_slot *tg_gui_stk_claim(void)
{
    tg_gui_stk_slot *best = 0;
    int i;

    for (i = 0; i < TG_GUI_STK_SLOTS; ++i) {
        if (tg_gui_stk_slots[i].state == 0) {
            return &tg_gui_stk_slots[i];
        }
        if (best == 0 || tg_gui_stk_slots[i].used < best->used) {
            best = &tg_gui_stk_slots[i];
        }
    }
    free(best->rgb);
    free(best->pen);
    memset(best, 0, sizeof(*best));
    return best;
}

/* One step of the panel's pictures, from a background turn: the first
   cell in view without one asks the photo pipeline for its still (which
   fetches it at its own pace) and, once the file is there, has it read
   and reduced. 1 = a picture became ready (the panel is to be painted). */
int tg_gui_window_sticker_step(tg_gui_state *state)
{
    const tg_gui_rgb *back = &tg_gui_dark_pens[TG_GUI_PEN_SURFACE];
    char path[96];
    unsigned char *rgb = 0;
    tg_gui_stk_slot *slot;
    int first;
    int last;
    int k;
    int w = 0;
    int h = 0;
    int grid = tg_gui_stk_grid;
    int asked = 0;

    if (!state->sticker_active || !state->sticker_pictures ||
        !tg_gui_stk_waiting || grid <= 0) {
        return 0;
    }
    /* the cells in view first, then the rest of the tab */
    first = state->sticker_top *
            (tg_gui_sticker_geom_cols > 0 ? tg_gui_sticker_geom_cols : 1);
    if (first >= state->sticker_count) {
        first = 0;
    }
    last = state->sticker_count;
    /* no more cells than slots: past them (60 stickers, 40 slots on a
       68k) each still would push out one read before and the walk would
       never end; the rest come when they scroll into view */
    for (k = 0; k < state->sticker_count && k < TG_GUI_STK_SLOTS; ++k) {
        int cell = (first + k) % last;
        unsigned long hi = state->sticker_id_hi[cell];
        unsigned long lo = state->sticker_id_lo[cell];
        int rc;

        if ((hi == 0UL && lo == 0UL) || tg_gui_stk_find(hi, lo) != 0) {
            continue;
        }
        rc = tg_gui_session_request_inline_photo(hi, lo);
        if (rc != 2 && tg_gui_stk_asked_at[cell] == (time_t)0) {
            tg_gui_stk_asked_at[cell] = time(0);
        }
        if (rc != 2 && tg_gui_stk_asked_at[cell] != (time_t)-1 &&
            tg_gui_window_quiet_for(tg_gui_stk_asked_at[cell],
                                    TG_GUI_STK_WAIT_SECONDS)) {
            /* it does not come (no network, an error): the emoji */
            state->sticker_id_hi[cell] = 0UL;
            state->sticker_id_lo[cell] = 0UL;
            continue;
        }
        if (rc != 2) {
            /* on its way: the pipeline fetches it; a few are asked for
               at once, so one that never comes does not hold the rest */
            if (++asked >= 4) {
                return 0;
            }
            continue;
        }
        slot = tg_gui_stk_claim();
        tg_gui_stk_any = 1;
        slot->id_hi = hi;
        slot->id_lo = lo;
        slot->used = ++tg_gui_stk_clock;
        slot->state = -1;
        if (tg_gui_session_photo_cache_path(path, sizeof(path), hi, lo, 0) ==
                0 &&
            tg_image_dt_decode_rgb(path,
                                   ((unsigned long)back->r << 16) |
                                       ((unsigned long)back->g << 8) |
                                       (unsigned long)back->b,
                                   &rgb, &w, &h) == 0 &&
            w > 0 && h > 0) {
            slot->rgb = (unsigned char *)malloc((size_t)grid * (size_t)grid *
                                                3U);
            if (slot->rgb != 0) {
                /* the whole picture fitted in the square, its sides
                   filled with the panel's colour */
                int fw = w >= h ? grid : (w * grid) / h;
                int fh = h >= w ? grid : (h * grid) / w;
                unsigned char *fit;
                int x;
                int y;

                fw = fw < 1 ? 1 : fw;
                fh = fh < 1 ? 1 : fh;
                for (x = 0; x < grid * grid; ++x) {
                    slot->rgb[x * 3] = back->r;
                    slot->rgb[x * 3 + 1] = back->g;
                    slot->rgb[x * 3 + 2] = back->b;
                }
                fit = (unsigned char *)malloc((size_t)fw * (size_t)fh * 3U);
                if (fit != 0 &&
                    tg_image_scale_rgb_bilinear(rgb, w, h, fit, fw, fh) == 0) {
                    for (y = 0; y < fh; ++y) {
                        memcpy(slot->rgb + (((grid - fh) / 2 + y) * grid +
                                            (grid - fw) / 2) * 3,
                               fit + y * fw * 3, (size_t)fw * 3U);
                    }
                    slot->grid = grid;
                    slot->state = 1;
                }
                free(fit);
            }
        }
        free(rgb);
        if (slot->state != 1) {
            free(slot->rgb);
            slot->rgb = 0;
            tg_gui_log("stickers: a still was not read");
        }
        return slot->state == 1;
    }
    if (asked == 0) {
        tg_gui_stk_waiting = 0; /* every cell has its picture, or tried */
    }
    return 0;
}

/* The window's colours: the pens, then the profile of the avatar pool, which
   the emoji and the photos share. */
void tg_gui_draw_arm_colors(tg_gui_amiga_ctx *ctx, tg_gui_state *state,
                            struct ColorMap *cmap)
{
    tg_gui_amiga_obtain_pens(ctx, cmap);
    /* With too few colours the row tint can share the background's pen; the
       sidebar then frames the arrow focus, which is a tint alone elsewhere. */
    state->focus_tint_unseen =
        ctx->pens[TG_GUI_PEN_SELECT] == ctx->pens[TG_GUI_PEN_WINDOW];
    tg_gui_av_reset();          /* pens are per-screen: drop stale avatar pens */
    tg_gui_av_cmap = cmap;      /* arms the real-avatar path */
    {
        /* Avatar pen profile from THIS screen's depth: truecolor RTG affords
           the rich budget even on m68k (Vampire); paletted stays lean. */
        ULONG av_depth = GetBitMapAttr(ctx->window->WScreen->RastPort.BitMap,
                                       BMA_DEPTH);

        tg_gui_av_rich = av_depth > 8UL;
        tg_gui_av_depth = (int)av_depth;
        tg_gui_av_pool_cap = tg_gui_av_rich ? TG_GUI_AV_POOL_MAX : 48;
        tg_gui_av_share_d = tg_gui_av_rich ? 48L : 192L;
        ctx->photo_truecolor =
            tg_gui_av_rich && tg_gui_amiga_open_cybergraphics();
        if (ctx->photo_truecolor) {
            tg_gui_log("window: RGB888 inline-photo replay active");
        }
    }
}

void tg_gui_draw_backend_init(tg_gui_backend *backend, tg_gui_amiga_ctx *ctx)
{
    backend->context = ctx;
    backend->width = tg_gui_amiga_width;
    backend->height = tg_gui_amiga_height;
    backend->line_height = tg_gui_amiga_line_height;
    backend->font_ascent = tg_gui_amiga_font_ascent;
    backend->font_height = tg_gui_amiga_font_height;
    backend->text_width = tg_gui_amiga_text_width;
    backend->fill_rect = tg_gui_amiga_fill_rect;
    backend->avatar_fill = tg_gui_amiga_avatar_fill;
    backend->avatar_image = tg_gui_amiga_avatar_image;
    backend->glyph_image = tg_gui_amiga_glyph_image;
    backend->photo_image = tg_gui_amiga_photo_image;
    backend->draw_text = tg_gui_amiga_draw_text;
    backend->set_style = tg_gui_amiga_set_style;
    backend->fill_pill = tg_gui_amiga_fill_pill;
    backend->popup_area = tg_gui_amiga_popup_area;
    backend->backdrop = tg_gui_amiga_backdrop;
    backend->sticker_image = tg_gui_amiga_sticker_image;
    backend->round_bg = TG_GUI_PEN_WINDOW;
}

#endif /* TG_GUI_AMIGA */
