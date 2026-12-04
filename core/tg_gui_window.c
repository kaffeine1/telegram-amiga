/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Phase 5b milestone 0: the native window backend behind tg_gui_backend.
 * One file, two branches -- the OS4 interface model and the classic shared
 * base model (OS3 / MorphOS / AROS) differ only in how libraries are opened;
 * every draw call (RectFill, Text, TextLength) is source-identical because the
 * portable renderer in tg_gui.c does all the layout. The host build (no Amiga
 * platform macro) compiles only the stub at the bottom.
 *
 * The window is painted entirely by tg_gui_paint(); this file is the thin
 * backend (window + RastPort + theme pens + event loop) plus a redraw-time and
 * footprint measurement, which is the whole point of milestone 0 on a 68k.
 */

#include "tg_gui.h"
#include "tg_qr.h"
#include "tg_locale.h"
#include "tg_charset.h"
#include "tg_file.h"
#include "tg_gui_session.h"
#include "tg_gui_driver.h"
#if defined(TG_DIAG_XFER)
#include "tg_net.h"
#endif
#include "tg_avatar.h"
#include "tg_emoji_sheet.h"
#include "tg_mtproto_login.h"
#include "tg_platform.h"
#include "tg_version.h"

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#if defined(__amigaos3__) || defined(__amigaos4__) || defined(__MORPHOS__) || \
    defined(__AROS__)
#define TG_GUI_AMIGA 1
#endif

/* While the composer is focused, defer the (blocking) live network poll until
   typing has paused this many seconds, so a quiet recv never stalls active
   keystrokes -- yet live messages and the "is typing" header still arrive as
   soon as you pause. Without this the poll was skipped for the whole time the
   composer was focused, and "keep composer focus after send" leaves it focused,
   so reception + the typing header silently stopped until a chat switch. */
#define TG_GUI_COMPOSE_IDLE_POLL_SECONDS 3UL
/* While keys are flowing, drain at most one already-queued MTProto frame each
   second. This path sends no RPC and therefore cannot leave a reply pending. */
#define TG_GUI_COMPOSE_RECEIVE_SECONDS 1UL
/* A network-driven full repaint (a new message, someone typing, a photo step)
   that took longer than this waits, while keys are flowing, until typing has
   paused TG_GUI_COMPOSE_PAINT_IDLE_SECONDS, plus a second for every second
   the last full paint took, up to TG_GUI_COMPOSE_PAINT_IDLE_MAX: in a busy
   group on a stock A1200 a repaint took 12 s, and a two-second pause in the
   typing handed the keyboard to it. Fast systems repaint well under the
   threshold and never wait. */
#define TG_GUI_COMPOSE_PAINT_DEFER_MS 300UL
#define TG_GUI_COMPOSE_PAINT_IDLE_SECONDS 2UL
#define TG_GUI_COMPOSE_PAINT_IDLE_MAX 10UL
/* While a file transfer is pumping, the FULL live tick (a blocking
   getHistory, ~half a second on a 68080) is throttled to this cadence and
   the light receive_pending drain covers incoming pushes in between --
   otherwise the 2s tick stole ~25% of the transfer AND froze the UI in
   half-second bites (the "slow while downloading" Vampire report). */
#define TG_GUI_TRANSFER_POLL_SECONDS 10UL

#if defined(TG_GUI_AMIGA)

/* AmigaOS4: make the library calls expand to interface inlines (IGraphics->...,
   IIntuition->...) instead of unresolved external symbols, exactly as the OS4
   platform file does. Harmless on the classic-base targets. */
#ifndef __USE_INLINE__
#define __USE_INLINE__
#endif

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <intuition/intuition.h>
#include <devices/timer.h>
#include <devices/clipboard.h>
#if defined(__amigaos4__)
#include <exec/exectags.h>
#endif
#include <libraries/asl.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <rexx/storage.h>
#include <rexx/rxslib.h>
#include <proto/wb.h>
#include <proto/rexxsyslib.h>
#include <proto/icon.h>
#include <proto/asl.h>
#include <proto/diskfont.h>
#if defined(__amigaos3__)
#include <clib/alib_protos.h>
#include <datatypes/datatypes.h>
#include <proto/datatypes.h>
#endif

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

/* timer.device request, papering over the OS4 SDK rename (TimeRequest with
   Request/Time.Seconds vs the classic timerequest with tr_node/tr_time). */
#if defined(__amigaos4__)
typedef struct TimeRequest tg_gui_timereq;
#define TG_GUI_TR_NODE(t) ((t)->Request)
#define TG_GUI_TR_SECS(t) ((t)->Time.Seconds)
#define TG_GUI_TR_MICRO(t) ((t)->Time.Microseconds)
#else
typedef struct timerequest tg_gui_timereq;
#define TG_GUI_TR_NODE(t) ((t)->tr_node)
#define TG_GUI_TR_SECS(t) ((t)->tr_time.tv_secs)
#define TG_GUI_TR_MICRO(t) ((t)->tr_time.tv_micro)
#endif
/* Heartbeat period: half the fastest watch cadence so a poll window is never
   missed by more than one beat. */
#define TG_GUI_HEARTBEAT_SECS 2UL
#define TG_GUI_PHOTO_FAST_WAKE_US 150000UL
#include <intuition/screens.h>
#include <libraries/gadtools.h>
#include <graphics/gfx.h>
#include <graphics/text.h>
#include <graphics/view.h>
#include <utility/tagitem.h>
#include <dos/dos.h>
#include <dos/dostags.h>

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>
#include <proto/dos.h>

/* OS4 keeps the FileInfoBlock API behind explicit OBSOLETE* interface
   entries. Its own <dos/obsolete.h> maps the classic names onto them, which
   beats redefining them here (javierdlr, PR #12); the other lanes expose the
   original names directly and need no header at all. */
#if defined(__amigaos4__)
#include <dos/obsolete.h>
#endif
#define TG_GUI_DOS_EXAMINE(lock, fib) Examine((lock), (fib))
#define TG_GUI_DOS_EXNEXT(lock, fib) ExNext((lock), (fib))

/* The modern lanes ship cybergraphics.library headers as part of their SDK.
   Classic OS3 deliberately stays vendor-header-free, but uses the same
   optional RGB888 path through the documented m68k library vectors below. */
#if defined(__amigaos3__)
#define TG_GUI_HAVE_CYBERGRAPHICS 1
#define TG_GUI_CGX_CLASSIC_RUNTIME 1
#define CYBERGFXNAME "cybergraphics.library"
#define CYBRMATTR_DEPTH 0x80000007UL
#define CYBRMATTR_ISCYBERGFX 0x80000008UL
#define RECTFMT_RGB 0UL
#elif defined(__amigaos4__) || defined(__MORPHOS__) || \
    defined(__MORPHOS) || defined(__AROS__)
#include <cybergraphx/cybergraphics.h>
#include <proto/cybergraphics.h>
#define TG_GUI_HAVE_CYBERGRAPHICS 1
#endif

/* TagItem ti_Data is pointer-sized. Only AROS needs IPTR (64-bit on AROS
   x86_64, where a ULONG cast would truncate the pointer); the 32-bit targets
   (OS3, MorphOS, OS4 PPC) hold a pointer in a ULONG and do not all expose
   IPTR here. */
#if defined(__AROS__)
#define TG_GUI_TAG(p) ((IPTR)(p))
#else
#define TG_GUI_TAG(p) ((ULONG)(p))
#endif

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

#if defined(TG_DIAG_FREEZE)
/* Freeze diagnostic build (an OS4 report, 2026-11-18): after hours the
   window stopped answering, Ctrl-C included, and the log just ended. In this
   build the log is always on and the loop leaves a trail: a ring of the
   last phases it entered, each with its turn and time. On OS4 a watchdog
   process reads it when the loop has not turned for a while, with the main
   task's state, the layer locks, the input task and both stack traces, and
   writes it all into the same log. Every normal build compiles none of it:
   TG_GUI_PHASE() is nothing there. */
#include <graphics/displayinfo.h>
#include <graphics/clip.h>
#include <graphics/layers.h>
#include <utility/hooks.h>

#define TG_GUI_DIAG_RING 32U
#define TG_GUI_DIAG_ALIVE_SECONDS 300UL

typedef struct tg_gui_diag_mark {
    const char *phase;
    unsigned long turn;
    unsigned long secs; /* time(0), as the log's own stamps */
} tg_gui_diag_mark;

static tg_gui_diag_mark tg_gui_diag_ring[TG_GUI_DIAG_RING];
static volatile unsigned int tg_gui_diag_pos = 0U;
static volatile unsigned long tg_gui_diag_turns = 0UL;
static volatile int tg_gui_diag_armed = 0; /* the window loop is running */
static volatile unsigned long tg_gui_diag_class = 0UL; /* last IDCMP class */
static volatile unsigned long tg_gui_diag_code = 0UL;  /* its code, 0 for keys */
static struct Window *volatile tg_gui_diag_window = 0;
static struct Window *volatile tg_gui_diag_popup = 0;
static volatile int tg_gui_diag_sig_window = -1;
static volatile int tg_gui_diag_sig_timer = -1;
static unsigned long tg_gui_diag_beat = 0UL;
static int tg_gui_diag_was_active = -1;

static void tg_gui_diag_phase(const char *phase)
{
    unsigned int i = tg_gui_diag_pos % TG_GUI_DIAG_RING;

    tg_gui_diag_ring[i].phase = 0; /* a reader skips a mark half written */
    tg_gui_diag_ring[i].turn = tg_gui_diag_turns;
    tg_gui_diag_ring[i].secs = (unsigned long)time(0);
    tg_gui_diag_ring[i].phase = phase;
    tg_gui_diag_pos = (i + 1U) % TG_GUI_DIAG_RING;
}
#define TG_GUI_PHASE(p) tg_gui_diag_phase(p)

static unsigned long tg_gui_diag_lib_version(const char *name,
                                             unsigned long *revision)
{
    struct Library *lib = OpenLibrary((CONST_STRPTR)name, 0);
    unsigned long version = 0UL;

    *revision = 0UL;
    if (lib != 0) {
        version = (unsigned long)lib->lib_Version;
        *revision = (unsigned long)lib->lib_Revision;
        CloseLibrary(lib);
    }
    return version;
}

/* Once, at the first window: the system the log comes from. */
static void tg_gui_diag_system(void)
{
    static const char *const libs[] = {
        "exec", "intuition", "graphics", "layers", "dos", "datatypes"
    };
    static int done;
    char line[256];
    unsigned int n = 0U;
    unsigned int i;

    if (done) {
        return;
    }
    done = 1;
    n = (unsigned int)sprintf(line, "diag: freeze build of %s %s (%s),",
                              TG_APP_NAME, TG_VERSION, __DATE__);
    for (i = 0U; i < sizeof(libs) / sizeof(libs[0]); ++i) {
        char name[24];
        unsigned long rev;
        unsigned long ver;

        sprintf(name, "%.10s.library", libs[i]);
        ver = tg_gui_diag_lib_version(name, &rev);
        n += (unsigned int)sprintf(line + n, " %.10s %lu.%lu", libs[i],
                                   ver % 1000UL, rev % 100000UL);
    }
    tg_gui_log(line);
    sprintf(line, "diag: free memory %lu KB, largest block %lu KB",
            (unsigned long)AvailMem(MEMF_ANY) / 1024UL,
            (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST) / 1024UL);
    tg_gui_log(line);
}

/* A screen as the log needs it: is it the Workbench, the default public
   screen, how big, and how much of it the display shows (a screen larger
   than the display scrolls, and a corner of it can be out of sight). */
static void tg_gui_diag_screen(const char *who, struct Screen *scr, int own)
{
    char line[320];
    struct Screen *wb;
    struct Screen *def;
    struct DimensionInfo dims;
    ULONG mode;
    int show_w = -1;
    int show_h = -1;
    unsigned long depth = 0UL;

    if (scr == 0) {
        return;
    }
    wb = LockPubScreen((CONST_STRPTR)"Workbench");
    def = LockPubScreen(0);
    mode = GetVPModeID(&scr->ViewPort);
    if (mode != (ULONG)INVALID_ID &&
        GetDisplayInfoData(0, (UBYTE *)&dims, sizeof(dims), DTAG_DIMS,
                           mode) > 0) {
        show_w = (int)dims.Nominal.MaxX - (int)dims.Nominal.MinX + 1;
        show_h = (int)dims.Nominal.MaxY - (int)dims.Nominal.MinY + 1;
    }
    if (scr->RastPort.BitMap != 0) {
        depth = (unsigned long)GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    }
    sprintf(line,
            "diag: %.16s screen %dx%d depth %lu at %d,%d, bar %d, %s%s%s, "
            "mode 0x%08lx nominal %dx%d, viewport %dx%d offset %d,%d",
            who, (int)scr->Width, (int)scr->Height, depth % 100UL,
            (int)scr->LeftEdge, (int)scr->TopEdge, (int)scr->BarHeight,
            scr == wb ? "the Workbench" : "not the Workbench",
            scr == def ? ", default public" : ", NOT the default public",
            own ? ", own screen" : "", (unsigned long)mode, show_w, show_h,
            (int)scr->ViewPort.DWidth, (int)scr->ViewPort.DHeight,
            (int)scr->ViewPort.DxOffset, (int)scr->ViewPort.DyOffset);
    tg_gui_log(line);
    if (def != 0 && def != scr) {
        sprintf(line, "diag: the default public screen is another one, %dx%d",
                (int)def->Width, (int)def->Height);
        tg_gui_log(line);
    }
    if (def != 0) {
        UnlockPubScreen(0, def);
    }
    if (wb != 0) {
        UnlockPubScreen(0, wb);
    }
}

static void tg_gui_diag_window_line(const char *who, struct Window *win)
{
    char line[200];

    if (win == 0) {
        return;
    }
    sprintf(line,
            "diag: %.16s window at %d,%d size %dx%d, flags 0x%08lx, idcmp "
            "0x%08lx, signal bit %d",
            who, (int)win->LeftEdge, (int)win->TopEdge, (int)win->Width,
            (int)win->Height, (unsigned long)win->Flags,
            (unsigned long)win->IDCMPFlags,
            win->UserPort != 0 ? (int)win->UserPort->mp_SigBit : -1);
    tg_gui_log(line);
}

/* Every five minutes: memory, stack and signals, so a slow leak shows. */
static void tg_gui_diag_alive(void)
{
    char line[200];
    struct Task *me = FindTask(0);
    unsigned long stack_free = 0UL;
    char here;

    if (me != 0 && me->tc_SPLower != 0 &&
        (char *)&here > (char *)me->tc_SPLower) {
        stack_free = (unsigned long)((char *)&here - (char *)me->tc_SPLower);
    }
    sprintf(line,
            "diag: alive, turn %lu, free memory %lu KB (largest %lu KB), "
            "stack free %lu, signals in use 0x%08lx",
            tg_gui_diag_turns, (unsigned long)AvailMem(MEMF_ANY) / 1024UL,
            (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST) / 1024UL,
            stack_free, me != 0 ? (unsigned long)me->tc_SigAlloc : 0UL);
    tg_gui_log(line);
}

/* The top of each loop turn. */
static void tg_gui_diag_turn(struct Window *win)
{
    time_t now = time(0);
    int active;

    tg_gui_diag_turns += 1UL;
    tg_gui_diag_window = win;
    tg_gui_diag_armed = 1;
    TG_GUI_PHASE("turn");
    active = win != 0 && (win->Flags & WFLG_WINDOWACTIVE) != 0UL;
    if (active != tg_gui_diag_was_active) {
        tg_gui_log(active ? "diag: window active" : "diag: window not active");
        tg_gui_diag_was_active = active;
    }
    if (now != (time_t)-1 &&
        (unsigned long)now - tg_gui_diag_beat >= TG_GUI_DIAG_ALIVE_SECONDS) {
        tg_gui_diag_beat = (unsigned long)now;
        tg_gui_diag_alive();
    }
}

/* A stall on purpose, to see the watchdog's report: the ARexx command
   DIAGSTALL (asleep in Delay), DIAGSTALL LAYER (asleep holding the window's
   layer lock, as a paint stuck in its blit would) or DIAGSTALL SPIN (busy,
   never waiting), each for a minute. Only in this build. */
#define TG_GUI_DIAG_REXX_STALL 900
#define TG_GUI_DIAG_REXX_POPUP 901 /* DIAGPOPUP: the pop-up, with the last news */
#define TG_GUI_DIAG_REXX_CHIME 902 /* DIAGCHIME: the notification chime */

static void tg_gui_diag_stall(const char *how, struct Window *win)
{
    int layer = how[0] == 'l' || how[0] == 'L';
    int spin = how[0] == 's' || how[0] == 'S';
    struct Layer *l = win != 0 ? win->WLayer : 0;

    tg_gui_log(layer  ? "diag: test stall, 60 s holding the window layer"
               : spin ? "diag: test stall, 60 s busy"
                      : "diag: test stall, 60 s asleep");
    TG_GUI_PHASE(layer  ? "test stall: layer locked"
                 : spin ? "test stall: busy"
                        : "test stall: asleep");
    if (layer && l != 0) {
        LockLayerRom(l);
    }
    if (spin) {
        time_t end = time(0) + 60;
        volatile unsigned long count = 0UL;

        while (time(0) < end) {
            ++count;
        }
    } else {
        Delay(60 * TICKS_PER_SECOND);
    }
    if (layer && l != 0) {
        UnlockLayerRom(l);
    }
    tg_gui_log("diag: test stall over");
}

/* The loop left: the window closes, or parks on its AppIcon. */
static void tg_gui_diag_leave(void)
{
    tg_gui_diag_armed = 0;
    tg_gui_diag_window = 0;
    tg_gui_diag_was_active = -1;
    TG_GUI_PHASE("loop left");
}

#if defined(__amigaos4__)
#include <exec/debug.h>

#define TG_GUI_DIAG_FIRST_HALVES 80UL /* first report after 40 s still */
#define TG_GUI_DIAG_FRAMES 24U

static struct Task *tg_gui_diag_main = 0;
static volatile int tg_gui_diag_dog_quit = 0;
static volatile int tg_gui_diag_dog_done = 1;
static struct SignalSemaphore tg_gui_diag_sem;
static int tg_gui_diag_sem_ready = 0;
static char tg_gui_diag_log_path[320];
static char tg_gui_diag_dog_path[320];
static long tg_gui_diag_epoch = 0L; /* time(0) minus DateStamp seconds */

/* tg_gui_log takes this around each line: the watchdog writes to the same
   file and must not cut into a line, nor wait for a writer that hangs. */
void tg_gui_diag_log_lock(void)
{
    if (tg_gui_diag_sem_ready) {
        ObtainSemaphore(&tg_gui_diag_sem);
    }
}

void tg_gui_diag_log_unlock(void)
{
    if (tg_gui_diag_sem_ready) {
        ReleaseSemaphore(&tg_gui_diag_sem);
    }
}

/* The watchdog's own text: no C library in that process, exec and dos
   only, and a line it builds by hand. */
typedef struct tg_gui_diag_buf {
    char s[480];
    unsigned int n;
} tg_gui_diag_buf;

static void tg_gui_diag_s(tg_gui_diag_buf *b, const char *t)
{
    while (t != 0 && *t != '\0' && b->n + 1U < sizeof(b->s)) {
        b->s[b->n++] = *t++;
    }
    b->s[b->n] = '\0';
}

static void tg_gui_diag_u(tg_gui_diag_buf *b, unsigned long v)
{
    char d[12];
    int i = 0;

    do {
        d[i++] = (char)('0' + (int)(v % 10UL));
        v /= 10UL;
    } while (v != 0UL && i < 11);
    while (i > 0 && b->n + 1U < sizeof(b->s)) {
        b->s[b->n++] = d[--i];
    }
    b->s[b->n] = '\0';
}

static void tg_gui_diag_i(tg_gui_diag_buf *b, long v)
{
    if (v < 0L) {
        tg_gui_diag_s(b, "-");
        tg_gui_diag_u(b, (unsigned long)(-v));
    } else {
        tg_gui_diag_u(b, (unsigned long)v);
    }
}

static void tg_gui_diag_x(tg_gui_diag_buf *b, unsigned long v)
{
    static const char hex[] = "0123456789abcdef";
    char d[11];
    int i;

    d[0] = '0';
    d[1] = 'x';
    for (i = 0; i < 8; ++i) {
        d[2 + i] = hex[(v >> (28 - 4 * i)) & 15UL];
    }
    d[10] = '\0';
    tg_gui_diag_s(b, d);
}

static void tg_gui_diag_reset(tg_gui_diag_buf *b)
{
    b->n = 0U;
    b->s[0] = '\0';
}

static unsigned long tg_gui_diag_dog_secs(void)
{
    struct DateStamp ds;

    DateStamp(&ds);
    return (unsigned long)ds.ds_Days * 86400UL +
           (unsigned long)ds.ds_Minute * 60UL +
           (unsigned long)ds.ds_Tick / (unsigned long)TICKS_PER_SECOND;
}

/* One line into the log (the second file when the log is held: a writer
   stuck in it is news too), and into the kernel debug buffer, which
   DumpDebugBuffer shows even when no file can be written. */
static void tg_gui_diag_dog_line(const char *text)
{
    tg_gui_diag_buf b;
    unsigned long t = (unsigned long)((long)tg_gui_diag_dog_secs() +
                                      tg_gui_diag_epoch) % 100000UL;
    unsigned long div;
    const char *path = tg_gui_diag_log_path;
    int locked;
    int tries;
    BPTR fh;

    tg_gui_diag_reset(&b);
    tg_gui_diag_s(&b, "[");
    for (div = 10000UL; div > 1UL && t < div; div /= 10UL) {
        tg_gui_diag_s(&b, "0"); /* the log's [%05lu] */
    }
    tg_gui_diag_u(&b, t);
    tg_gui_diag_s(&b, "] watchdog: ");
    tg_gui_diag_s(&b, text);
    tg_gui_diag_s(&b, "\n");
    DebugPrintF("Amigram %s", b.s);
    /* A line being written takes a moment; a writer still at it after a
       second is stuck, and then the line goes to the second file. */
    for (tries = 0, locked = 0; tg_gui_diag_sem_ready && !locked && tries < 10;
         ++tries) {
        locked = AttemptSemaphore(&tg_gui_diag_sem) != 0;
        if (!locked) {
            Delay(TICKS_PER_SECOND / 10);
        }
    }
    if (!locked) {
        path = tg_gui_diag_dog_path;
    }
    fh = Open((CONST_STRPTR)path, MODE_READWRITE);
    if (fh != 0) {
        (void)ChangeFilePosition(fh, 0, OFFSET_END);
        (void)Write(fh, b.s, (LONG)b.n);
        Close(fh);
    }
    if (locked) {
        ReleaseSemaphore(&tg_gui_diag_sem);
    }
}

static const char *tg_gui_diag_state_name(unsigned int state)
{
    switch (state) {
    case TS_RUN:
        return "running";
    case TS_READY:
        return "ready (busy, not waiting)";
    case TS_WAIT:
        return "waiting";
    case TS_EXCEPT:
        return "in an exception";
    case TS_REMOVED:
        return "removed";
    case TS_CRASHED:
        return "crashed";
    case TS_SUSPENDED:
        return "suspended";
    default:
        return "other";
    }
}

/* Which signals a task waits for, by name where they have one. */
static void tg_gui_diag_sigs(tg_gui_diag_buf *b, unsigned long sigs)
{
    tg_gui_diag_x(b, sigs);
    if ((sigs & SIGF_SINGLE) != 0UL) {
        tg_gui_diag_s(b, " semaphore/blitter");
    }
    if ((sigs & SIGF_INTUITION) != 0UL) {
        tg_gui_diag_s(b, " intuition");
    }
    if ((sigs & SIGF_DOS) != 0UL) {
        tg_gui_diag_s(b, " dos-packet");
    }
    if ((sigs & SIGF_NET) != 0UL) {
        tg_gui_diag_s(b, " net");
    }
    if ((sigs & SIGBREAKF_CTRL_C) != 0UL) {
        tg_gui_diag_s(b, " ctrl-c");
    }
    if (tg_gui_diag_sig_window >= 0 &&
        (sigs & (1UL << tg_gui_diag_sig_window)) != 0UL) {
        tg_gui_diag_s(b, " window");
    }
    if (tg_gui_diag_sig_timer >= 0 &&
        (sigs & (1UL << tg_gui_diag_sig_timer)) != 0UL) {
        tg_gui_diag_s(b, " timer");
    }
}

/* Everything the report reads from shared structures, taken in one go
   under Forbid() so that nothing moves or closes meanwhile. */
typedef struct tg_gui_diag_lock_info {
    int present;
    char owner[48];
    int nest;
    int queue;
} tg_gui_diag_lock_info;

typedef struct tg_gui_diag_snap {
    unsigned long turn;
    tg_gui_diag_mark ring[TG_GUI_DIAG_RING];
    unsigned int pos;
    unsigned long cls;
    unsigned long code;
    unsigned int m_state;
    unsigned long m_wait;
    unsigned long m_recvd;
    unsigned long m_alloc;
    int m_pri;
    int in_found;
    unsigned int in_state;
    unsigned long in_wait;
    struct Task *input;
    tg_gui_diag_lock_info win_lock;
    tg_gui_diag_lock_info screen_lock;
    tg_gui_diag_lock_info popup_lock;
    int active;    /* 0 none, 1 ours, 2 our pop-up, 3 another program's */
    int front;     /* 1 when the front screen is the window's */
} tg_gui_diag_snap;

static void tg_gui_diag_copy_name(char *out, unsigned int size,
                                  const char *name)
{
    unsigned int i = 0U;

    while (name != 0 && name[i] != '\0' && i + 1U < size) {
        out[i] = name[i];
        ++i;
    }
    out[i] = '\0';
}

static void tg_gui_diag_lock_take(tg_gui_diag_lock_info *info,
                                  struct SignalSemaphore *sem,
                                  struct Task *input)
{
    struct Task *owner = sem->ss_Owner;

    info->present = 1;
    info->nest = (int)sem->ss_NestCount;
    info->queue = (int)sem->ss_QueueCount;
    if (owner == 0) {
        tg_gui_diag_copy_name(info->owner, sizeof(info->owner), "free");
    } else if (owner == tg_gui_diag_main) {
        tg_gui_diag_copy_name(info->owner, sizeof(info->owner),
                              "held by Amigram");
    } else if (owner == input) {
        tg_gui_diag_copy_name(info->owner, sizeof(info->owner),
                              "held by input.device");
    } else {
        tg_gui_diag_copy_name(info->owner, 9U, "held by ");
        tg_gui_diag_copy_name(info->owner + 8, sizeof(info->owner) - 8U,
                              owner->tc_Node.ln_Name);
    }
}

static void tg_gui_diag_snapshot(tg_gui_diag_snap *s)
{
    struct Window *win;
    struct Window *pop;
    struct Window *act;
    struct IntuitionBase *ib = (struct IntuitionBase *)IntuitionBase;
    unsigned int i;

    s->win_lock.present = 0;
    s->screen_lock.present = 0;
    s->popup_lock.present = 0;
    Forbid();
    s->turn = tg_gui_diag_turns;
    for (i = 0U; i < TG_GUI_DIAG_RING; ++i) {
        s->ring[i] = tg_gui_diag_ring[i];
    }
    s->pos = tg_gui_diag_pos;
    s->cls = tg_gui_diag_class;
    s->code = tg_gui_diag_code;
    s->m_state = (unsigned int)tg_gui_diag_main->tc_State;
    s->m_wait = (unsigned long)tg_gui_diag_main->tc_SigWait;
    s->m_recvd = (unsigned long)tg_gui_diag_main->tc_SigRecvd;
    s->m_alloc = (unsigned long)tg_gui_diag_main->tc_SigAlloc;
    s->m_pri = (int)tg_gui_diag_main->tc_Node.ln_Pri;
    s->input = FindTask((CONST_STRPTR)"input.device");
    s->in_found = s->input != 0;
    s->in_state = 0U;
    s->in_wait = 0UL;
    if (s->input != 0) {
        s->in_state = (unsigned int)s->input->tc_State;
        s->in_wait = (unsigned long)s->input->tc_SigWait;
    }
    win = tg_gui_diag_window;
    pop = tg_gui_diag_popup;
    if (win != 0 && tg_gui_diag_armed) {
        if (win->WLayer != 0) {
            tg_gui_diag_lock_take(&s->win_lock, &win->WLayer->Lock, s->input);
        }
        if (win->WScreen != 0) {
            tg_gui_diag_lock_take(&s->screen_lock,
                                  &win->WScreen->LayerInfo.Lock, s->input);
        }
    }
    if (pop != 0 && pop->WLayer != 0) {
        tg_gui_diag_lock_take(&s->popup_lock, &pop->WLayer->Lock, s->input);
    }
    act = ib != 0 ? ib->ActiveWindow : 0;
    s->active = act == 0 ? 0 : act == win ? 1 : act == pop ? 2 : 3;
    s->front = ib != 0 && win != 0 && ib->FirstScreen == win->WScreen;
    Permit();
}

static void tg_gui_diag_lock_line(const char *what,
                                  const tg_gui_diag_lock_info *info)
{
    tg_gui_diag_buf b;

    if (!info->present) {
        return;
    }
    tg_gui_diag_reset(&b);
    tg_gui_diag_s(&b, what);
    tg_gui_diag_s(&b, " lock ");
    tg_gui_diag_s(&b, info->owner);
    tg_gui_diag_s(&b, ", nest ");
    tg_gui_diag_i(&b, (long)info->nest);
    tg_gui_diag_s(&b, ", queue ");
    tg_gui_diag_i(&b, (long)info->queue);
    tg_gui_diag_dog_line(b.s);
}

/* The stack trace: return addresses gathered under Forbid() (the hook only
   stores them), names looked up afterwards, when symbol loading may do
   disk I/O. */
typedef struct tg_gui_diag_frames {
    CONST_APTR at[TG_GUI_DIAG_FRAMES];
    unsigned int n;
    unsigned int stopped; /* the walk's state when it gave up, 0 if not */
} tg_gui_diag_frames;

static uint32 tg_gui_diag_frame(struct Hook *hook, struct Task *task,
                                struct StackFrameMsg *frame)
{
    tg_gui_diag_frames *f = (tg_gui_diag_frames *)hook->h_Data;

    (void)task;
    if (frame->State == STACK_FRAME_DECODED) {
        if (f->n < TG_GUI_DIAG_FRAMES) {
            f->at[f->n++] = frame->MemoryAddress;
        }
    } else {
        f->stopped = (unsigned int)frame->State;
    }
    return 0;
}

static void tg_gui_diag_trace(struct DebugIFace *dbg, struct Task *task,
                              const char *who)
{
    tg_gui_diag_frames fr;
    struct Hook hook;
    tg_gui_diag_buf b;
    unsigned int i;

    if (dbg == 0 || task == 0) {
        return;
    }
    fr.n = 0U;
    fr.stopped = 0U;
    hook.h_MinNode.mln_Succ = 0;
    hook.h_MinNode.mln_Pred = 0;
    hook.h_Entry = (HOOKFUNC)tg_gui_diag_frame;
    hook.h_SubEntry = 0;
    hook.h_Data = &fr;
    Forbid();
    /* An OS4 interface call passes the interface itself; the brackets
       keep a __USE_INLINE__ macro of the same name out of it. */
    (void)(dbg->StackTrace)(task, &hook);
    Permit();
    for (i = 0U; i < fr.n; ++i) {
        struct DebugSymbol *sym =
            (dbg->ObtainDebugSymbol)(fr.at[i], 0);

        tg_gui_diag_reset(&b);
        tg_gui_diag_s(&b, who);
        tg_gui_diag_s(&b, " #");
        tg_gui_diag_u(&b, (unsigned long)i);
        tg_gui_diag_s(&b, " ");
        tg_gui_diag_x(&b, (unsigned long)fr.at[i]);
        if (sym != 0) {
            tg_gui_diag_s(&b, " ");
            tg_gui_diag_s(&b, sym->Name != 0 ? (const char *)sym->Name : "?");
            tg_gui_diag_s(&b, "+");
            tg_gui_diag_x(&b, (unsigned long)sym->Offset);
            tg_gui_diag_s(&b, " seg ");
            tg_gui_diag_u(&b, (unsigned long)sym->SegmentNumber);
            tg_gui_diag_s(&b, "+");
            tg_gui_diag_x(&b, (unsigned long)sym->SegmentOffset);
            if (sym->SourceFunctionName != 0) {
                tg_gui_diag_s(&b, " ");
                tg_gui_diag_s(&b, (const char *)sym->SourceFunctionName);
            }
            if (sym->SourceFileName != 0) {
                tg_gui_diag_s(&b, " (");
                tg_gui_diag_s(&b, (const char *)sym->SourceFileName);
                tg_gui_diag_s(&b, ":");
                tg_gui_diag_u(&b, (unsigned long)sym->SourceLineNumber);
                tg_gui_diag_s(&b, ")");
            }
            (dbg->ReleaseDebugSymbol)(sym);
        }
        tg_gui_diag_dog_line(b.s);
    }
    tg_gui_diag_reset(&b);
    tg_gui_diag_s(&b, who);
    tg_gui_diag_s(&b, ": ");
    tg_gui_diag_u(&b, (unsigned long)fr.n);
    tg_gui_diag_s(&b, " frames");
    if (fr.stopped != 0U) {
        tg_gui_diag_s(&b, ", walk stopped with state ");
        tg_gui_diag_u(&b, (unsigned long)fr.stopped);
    }
    tg_gui_diag_dog_line(b.s);
}

static void tg_gui_diag_report(struct DebugIFace *dbg, unsigned long still)
{
    tg_gui_diag_snap s;
    tg_gui_diag_buf b;
    unsigned long now = (unsigned long)((long)tg_gui_diag_dog_secs() +
                                        tg_gui_diag_epoch);
    unsigned int i;
    unsigned int shown = 0U;

    tg_gui_diag_snapshot(&s);
    tg_gui_diag_reset(&b);
    tg_gui_diag_s(&b, "no loop turn for ");
    tg_gui_diag_u(&b, still);
    tg_gui_diag_s(&b, " s, last turn ");
    tg_gui_diag_u(&b, s.turn);
    tg_gui_diag_s(&b, ", last event class ");
    tg_gui_diag_x(&b, s.cls);
    tg_gui_diag_s(&b, " code ");
    tg_gui_diag_u(&b, s.code);
    tg_gui_diag_dog_line(b.s);
    /* The trail, oldest first, four marks a line. */
    tg_gui_diag_reset(&b);
    for (i = 0U; i < TG_GUI_DIAG_RING; ++i) {
        const tg_gui_diag_mark *m = &s.ring[(s.pos + i) % TG_GUI_DIAG_RING];

        if (m->phase == 0) {
            continue;
        }
        if (b.n == 0U) {
            tg_gui_diag_s(&b, "trail:");
        }
        tg_gui_diag_s(&b, " [");
        tg_gui_diag_s(&b, m->phase);
        tg_gui_diag_s(&b, " t");
        tg_gui_diag_u(&b, m->turn);
        tg_gui_diag_s(&b, " -");
        tg_gui_diag_u(&b, now >= m->secs ? now - m->secs : 0UL);
        tg_gui_diag_s(&b, "s]");
        if (++shown % 4U == 0U) {
            tg_gui_diag_dog_line(b.s);
            tg_gui_diag_reset(&b);
        }
    }
    if (b.n != 0U) {
        tg_gui_diag_dog_line(b.s);
    }
    tg_gui_diag_reset(&b);
    tg_gui_diag_s(&b, "main task ");
    tg_gui_diag_s(&b, tg_gui_diag_state_name(s.m_state));
    tg_gui_diag_s(&b, ", waits for ");
    tg_gui_diag_sigs(&b, s.m_wait);
    tg_gui_diag_s(&b, ", received ");
    tg_gui_diag_x(&b, s.m_recvd);
    tg_gui_diag_s(&b, ", in use ");
    tg_gui_diag_x(&b, s.m_alloc);
    tg_gui_diag_s(&b, ", priority ");
    tg_gui_diag_i(&b, (long)s.m_pri);
    tg_gui_diag_dog_line(b.s);
    tg_gui_diag_reset(&b);
    if (s.in_found) {
        tg_gui_diag_s(&b, "input.device ");
        tg_gui_diag_s(&b, tg_gui_diag_state_name(s.in_state));
        tg_gui_diag_s(&b, ", waits for ");
        tg_gui_diag_sigs(&b, s.in_wait);
    } else {
        tg_gui_diag_s(&b, "input.device task not found");
    }
    tg_gui_diag_dog_line(b.s);
    tg_gui_diag_lock_line("window layer", &s.win_lock);
    tg_gui_diag_lock_line("screen layers", &s.screen_lock);
    tg_gui_diag_lock_line("pop-up layer", &s.popup_lock);
    tg_gui_diag_reset(&b);
    tg_gui_diag_s(&b, "active window: ");
    tg_gui_diag_s(&b, s.active == 0   ? "none"
                      : s.active == 1 ? "ours"
                      : s.active == 2 ? "our pop-up"
                                      : "another program's");
    tg_gui_diag_s(&b, s.front ? ", our screen in front"
                              : ", another screen in front");
    tg_gui_diag_s(&b, ", free memory ");
    tg_gui_diag_u(&b, (unsigned long)AvailMem(MEMF_ANY) / 1024UL);
    tg_gui_diag_s(&b, " KB");
    tg_gui_diag_dog_line(b.s);
    tg_gui_diag_trace(dbg, tg_gui_diag_main, "main");
    /* input.device only while it sleeps: if it runs, its stack moves under
       the walk. */
    if (s.in_found && s.in_state == TS_WAIT) {
        tg_gui_diag_trace(dbg, s.input, "input");
    }
}

static int32 tg_gui_diag_dog(STRPTR args, int32 length,
                             struct ExecBase *sysbase)
{
    struct DebugIFace *dbg;
    unsigned long last;
    unsigned long still = 0UL;
    unsigned long next = TG_GUI_DIAG_FIRST_HALVES;
    unsigned long reports = 0UL;

    (void)args;
    (void)length;
    dbg = (struct DebugIFace *)GetInterface(
        (struct Library *)(sysbase != 0 ? (void *)sysbase
                                        : (void *)IExec->Data.LibBase),
        (CONST_STRPTR)"debug", 1, 0);
    tg_gui_diag_dog_line(dbg != 0 ? "started, stack traces on"
                                  : "started, no debug interface: no traces");
    last = tg_gui_diag_turns;
    while (!tg_gui_diag_dog_quit) {
        Delay(TICKS_PER_SECOND / 2);
        if (!tg_gui_diag_armed || tg_gui_diag_turns != last) {
            if (reports != 0UL) {
                tg_gui_diag_buf b;

                tg_gui_diag_reset(&b);
                tg_gui_diag_s(&b, tg_gui_diag_armed
                                      ? "the loop turns again, after "
                                      : "the loop left, after ");
                tg_gui_diag_u(&b, still / 2UL);
                tg_gui_diag_s(&b, " s");
                tg_gui_diag_dog_line(b.s);
            }
            last = tg_gui_diag_turns;
            still = 0UL;
            next = TG_GUI_DIAG_FIRST_HALVES;
            reports = 0UL;
            continue;
        }
        ++still;
        if (still >= next) {
            tg_gui_diag_report(dbg, still / 2UL);
            ++reports;
            next *= 4UL; /* 40 s, then 160, 640, 2560: a few, not a flood */
        }
    }
    if (dbg != 0) {
        DropInterface((struct Interface *)dbg);
    }
    tg_gui_diag_dog_line("stopped");
    Forbid(); /* broken only when this process is gone */
    tg_gui_diag_dog_done = 1;
    return 0;
}

static void tg_gui_diag_stop(void)
{
    int waited = 0;

    if (tg_gui_diag_dog_done) {
        return;
    }
    tg_gui_diag_armed = 0;
    tg_gui_diag_dog_quit = 1;
    /* Its code is in this program: it must be gone before we are. */
    while (!tg_gui_diag_dog_done) {
        Delay(TICKS_PER_SECOND / 10);
        if (++waited == 200) {
            tg_gui_log("diag: still waiting for the watchdog to stop");
        }
    }
}

static void tg_gui_diag_atexit(void)
{
    tg_gui_diag_stop();
}

static void tg_gui_diag_start(void)
{
    static int registered;
    BPTR home = GetProgramDir();
    struct Process *dog;
    char dir[256];
    char line[96];

    if (!tg_gui_diag_dog_done) {
        return;
    }
    tg_gui_diag_main = FindTask(0);
    if (!tg_gui_diag_sem_ready) {
        InitSemaphore(&tg_gui_diag_sem);
        tg_gui_diag_sem_ready = 1;
    }
    tg_gui_diag_epoch = (long)time(0) - (long)tg_gui_diag_dog_secs();
    strcpy(tg_gui_diag_log_path, "PROGDIR:tg-gui-debug.log");
    strcpy(tg_gui_diag_dog_path, "PROGDIR:tg-gui-watchdog.log");
    if (home != 0 && NameFromLock(home, (STRPTR)dir, (LONG)sizeof(dir)) != 0) {
        strcpy(tg_gui_diag_log_path, dir);
        strcpy(tg_gui_diag_dog_path, dir);
        (void)AddPart((STRPTR)tg_gui_diag_log_path,
                      (CONST_STRPTR)"tg-gui-debug.log",
                      (ULONG)sizeof(tg_gui_diag_log_path));
        (void)AddPart((STRPTR)tg_gui_diag_dog_path,
                      (CONST_STRPTR)"tg-gui-watchdog.log",
                      (ULONG)sizeof(tg_gui_diag_dog_path));
    }
    if (!registered) {
        registered = atexit(tg_gui_diag_atexit) == 0;
    }
    tg_gui_diag_dog_quit = 0;
    tg_gui_diag_dog_done = 0;
    dog = CreateNewProcTags(
        NP_Entry, (ULONG)tg_gui_diag_dog, NP_Name,
        (ULONG)"Amigram watchdog", NP_Priority,
        (LONG)tg_gui_diag_main->tc_Node.ln_Pri + 1L, NP_StackSize,
        65536UL, TAG_END);
    if (dog == 0) {
        tg_gui_diag_dog_done = 1;
    }
    sprintf(line, "diag: watchdog %s, priority %d",
            dog != 0 ? "started" : "DID NOT START",
            (int)tg_gui_diag_main->tc_Node.ln_Pri + 1);
    tg_gui_log(line);
}
#else
/* Elsewhere the trail and the log lines only, no watchdog yet. */
static void tg_gui_diag_start(void)
{
}

static void tg_gui_diag_stop(void)
{
}
#endif /* __amigaos4__ */
#else
#define TG_GUI_PHASE(p) ((void)0)
#endif /* TG_DIAG_FREEZE */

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

static int tg_gui_amiga_open_cybergraphics(void)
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

static void tg_gui_amiga_close_cybergraphics(void)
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
static int tg_gui_amiga_open_cybergraphics(void)
{
    return 0;
}

static void tg_gui_amiga_close_cybergraphics(void)
{
}
#endif

/* Avatars decode inside a paint only while that paint has spent less than
   this on them; the rest wait for a background turn (avatar_step) and show
   their initials meanwhile. A 68k below the 68040 gets no paint budget at
   all: a 160 px avatar took about 4 s on a stock A1200, and a first paint
   with 14 of them kept the window off the screen for a minute. */
#define TG_GUI_AV_PAINT_BUDGET_MS 300UL
#define TG_GUI_AV_STEPS_PER_PAINT 4
/* Seconds without any input before a background avatar build may start: one
   build blocks the loop (seconds on a stock A1200), so it must not land in
   the middle of typing or of a menu. */
#define TG_GUI_AV_IDLE_SECONDS 2UL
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
static int tg_gui_window_av_quick_start(time_t session_boot,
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
static void tg_gui_window_resolve_graphics_defaults(tg_gui_state *state,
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
static void tg_gui_amiga_close_core_libs(void)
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

static int tg_gui_amiga_open_core_libs(void)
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

static void tg_gui_timer_arm(tg_gui_timereq *request, int fast)
{
    TG_GUI_TR_NODE(request).io_Command = TR_ADDREQUEST;
    TG_GUI_TR_SECS(request) = fast ? 0UL : TG_GUI_HEARTBEAT_SECS;
    TG_GUI_TR_MICRO(request) = fast ? TG_GUI_PHOTO_FAST_WAKE_US : 0UL;
    SendIO((struct IORequest *)request);
}

/* AfA_OS 4.8 replaces both graphics and diskfont internals. Their combined
   Text() path can freeze when a font is rendered into a layerless off-screen
   RastPort, although the same font strike and BltTemplate() remain sound.
   Inspect the loaded library list only: OpenLibrary() would create a false
   positive on systems where AfA is installed but not active. */
static int tg_gui_amiga_afa_text_compat(void)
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

/* Menu item ids (GadTools NM_USERDATA), decoded on IDCMP_MENUPICK. */
#define TG_MENU_ABOUT  1
#define TG_MENU_HELP   2
#define TG_MENU_QUIT   3
#define TG_MENU_REMOVE 4
#define TG_MENU_SENDFILE 5
#define TG_MENU_ICONIFY 6
#define TG_MENU_OWNSCREEN 7
#define TG_MENU_COPY 8
#define TG_MENU_PASTE 9
#define TG_MENU_CUT 10
#define TG_MENU_RELOAD 11
#define TG_MENU_DLDIR 12
#define TG_MENU_SENDPHOTO 13
#define TG_MENU_INLINEPHOTOS 14
#define TG_MENU_DITHER_FULL 15
#define TG_MENU_DITHER_LIGHT 16
#define TG_MENU_DITHER_OFF 17
#define TG_MENU_CACHE_10 18
#define TG_MENU_CACHE_50 19
#define TG_MENU_CACHE_200 20
#define TG_MENU_CACHE_UNLIMITED 21
#define TG_MENU_CACHE_CLEAR 22
#define TG_MENU_EMOJI 23
#define TG_MENU_ENABLEEMOJI 24
#define TG_MENU_FULLPHOTOS 25
#define TG_MENU_AVATARS 26
#define TG_MENU_NOTIFY_OFF 27
#define TG_MENU_NOTIFY_TITLE 28
#define TG_MENU_NOTIFY_POPUP 29
#define TG_MENU_NOTIFY_TEXT 30
#define TG_MENU_NOTIFY_BEEP 31
#define TG_MENU_EMOTICONS 32
#define TG_MENU_NOTIFY_SOUND 33
#define TG_MENU_NOTIFY_CHIME 34
#define TG_MENU_SUPPORT 35
#define TG_MENU_FINDCHAT 36
#define TG_MENU_FINDALL 37
#define TG_MENU_ARCHIVE 38
#define TG_MENU_SETTINGS 39
#define TG_MENU_POLL 40
/* not in a menu: what the "Sticker pictures" line of the settings asks for
   on a system with no WEBP datatype */
#define TG_MENU_WEBP_DT 41
/* not in a menu either: the media player line of the settings */
#define TG_MENU_PLAYER 42
#define TG_MENU_TOPIC_NEW 43
#define TG_MENU_LOGOUT 44
#define TG_MENU_DEVICES 45
#define TG_MENU_CONTACTS 46
#define TG_MENU_PROFILE 47
#define TG_MENU_AREXX_NEWS 48 /* the settings' "Script for new messages..." */
#define TG_MENU_LANGUAGE 49   /* the settings' "Language..." */
#define TG_MENU_FOLDER_NEXT 50
#define TG_MENU_FOLDER_PREV 51

/* Dark-theme palette: one RGB triplet per pen role and per avatar tint. The
   backend resolves the renderer's pen indices to obtained pens here; a future
   light / AmIRC theme is just another table. */
typedef struct tg_gui_rgb {
    unsigned char r;
    unsigned char g;
    unsigned char b;
} tg_gui_rgb;

static const tg_gui_rgb tg_gui_dark_pens[TG_GUI_PEN_COUNT] = {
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

static const tg_gui_rgb tg_gui_avatar_rgb[TG_GUI_AVATAR_COLORS] = {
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
static const tg_gui_rgb tg_gui_name_rgb[TG_GUI_AVATAR_COLORS] = {
    {0x77, 0xb6, 0xa4}, /* teal */
    {0xd6, 0x93, 0x80}, /* coral */
    {0x9e, 0x97, 0xdb}, /* purple */
    {0xd5, 0x8e, 0xab}, /* pink */
    {0xcb, 0xa8, 0x6d}, /* amber */
    {0x75, 0xa9, 0xd0}  /* blue */
};

#define TG_GUI_PHOTO_DIRECT_OPS 24
#define TG_GUI_POPUP_AREAS 3 /* context menu, mentions, emoji */

struct tg_gui_photo_slot;

typedef struct tg_gui_photo_direct_op {
    struct tg_gui_photo_slot *slot;
    tg_gui_rect rect;
    int x0;
    int y0;
    int x1;
    int y1;
} tg_gui_photo_direct_op;

typedef struct tg_gui_amiga_ctx {
    struct Window *window;
    const tg_gui_state *state; /* live preference shared with viewer/popups */
    struct RastPort *rport;
    int origin_x;
    int origin_y;
    int inner_w;
    int inner_h;
    int line_h;
    LONG pens[TG_GUI_PEN_COUNT];               /* usable draw pen (fallback if obtain failed) */
    LONG pens_obtained[TG_GUI_PEN_COUNT];       /* raw ObtainBestPenA result, -1 if failed */
    LONG avatar_pens[TG_GUI_AVATAR_COLORS];
    LONG avatar_obtained[TG_GUI_AVATAR_COLORS];
    LONG name_pens[TG_GUI_AVATAR_COLORS];
    LONG name_obtained[TG_GUI_AVATAR_COLORS];
    int pens_held;
    /* Off-screen double-buffer (flicker-free paint). buf_ok==0 => direct render. */
    struct BitMap *buf_bm;   /* friend of window->RPort->BitMap; 0 if none */
    struct RastPort buf_rp;  /* layerless RastPort over buf_bm */
    int buf_w;               /* allocated buffer width  (== inner_w when valid) */
    int buf_h;               /* allocated buffer height (== inner_h when valid) */
    int buf_ok;              /* 1 iff buf_bm and buf_rp.Font are valid */
    tg_gui_rect popup_areas[TG_GUI_POPUP_AREAS];
    int popup_count;         /* opaque regions composed into the current buffer */
    int bitmap_text_compat;  /* bypass AfA Text() in buffers and client dialogs */
    int photo_truecolor;      /* optional cybergraphics RGB888 row replay */
    int photo_cgx_checked;    /* destination bitmap passed the RGB write/read test */
    int photo_cgx_usable;
    int photo_window_cgx_checked;
    int photo_window_cgx_usable;
    int photo_cgx_failed;     /* permanent pen fallback for this window session */
    int photo_viewer_scope;   /* fallback must not mutate transcript cache slots */
    int photo_resize_active;  /* no photo cache/replay work while buffer geometry moves */
    int photo_dither;         /* TG_GUI_PHOTO_DITHER_* for the pen-grid path */
    tg_gui_photo_direct_op photo_direct_ops[TG_GUI_PHOTO_DIRECT_OPS];
    int photo_direct_count;
    int photo_direct_logged;
    int photo_direct_report; /* 1 pass / -1 fallback; log only outside layer lock */
    unsigned int afa_profile_paints; /* bounded --gui-live-debug paint samples */
    int strike; /* the style in force strikes its text through */
    int spoiler; /* the style in force covers its text with a bar */
} tg_gui_amiga_ctx;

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
static int tg_gui_amiga_bitmap_text_width(const struct RastPort *rp,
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

static void tg_gui_amiga_emoji_pens(void)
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
        memchr(text, (int)TG_GUI_EMOJI_PREFIX1, (size_t)length) == 0) {
        return tg_gui_amiga_run_width(ctx, text, length);
    }
    while (i < length) {
        if (tg_gui_emoji_pair_at(text, length, i, &index)) {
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
static struct ColorMap *tg_gui_av_cmap;
static int tg_gui_av_rich;
static ULONG tg_gui_amiga_rgb32(unsigned char component);

/* A truecolour screen has pens to spare, so there a colour of ours is asked
   for exactly. With the default precision the system may hand out an
   existing pen that is merely near: on the OS4 16-bit Workbench the window
   and surface colours both got one (32,36,32) pen, and the bubbles and the
   chat column vanished into the background. Paletted screens keep the
   default, where sharing a near pen leaves pens for everything else. */
static LONG tg_gui_amiga_obtain_rgb(struct ColorMap *cmap, const tg_gui_rgb *c,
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
/* Pen budget for the shared avatar pool, chosen at RUNTIME from the screen
   depth when the pool is armed at window open: paletted screens (<= 8 bit)
   get the lean profile (pens are scarce and shared with Workbench), truecolor
   RTG screens the rich one. This used to be a compile-time m68k gate, which
   kept avatars needlessly dull on truecolor RTG under OS3 (e.g. a Vampire):
   the machine is m68k but its screen affords the fine profile. Arrays are
   sized for the rich cap; the lean profile just uses less of them. */
#define TG_GUI_AV_POOL_MAX 160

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
static struct ColorMap *tg_gui_av_cmap = 0;
static LONG tg_gui_av_pool_pen[TG_GUI_AV_POOL_MAX];
static unsigned char tg_gui_av_pool_rgb[TG_GUI_AV_POOL_MAX][3];
static int tg_gui_av_pool_n = 0;
/* Runtime profile (set where the cmap is armed; lean defaults are the safe
   fallback if the depth probe ever fails). */
static int tg_gui_av_pool_cap = 48;   /* 48 paletted / 160 truecolor */
static long tg_gui_av_share_d = 192L; /* 192 paletted / 48 truecolor */
static int tg_gui_av_rich = 0;        /* seed: cube+greys vs greys only */
static int tg_gui_av_depth = 8;       /* the screen's planes: pens < 1<<depth */

/* Message photos share the avatar pen pool but keep only a few CANONICAL pen
   grids. A slot is keyed only by Telegram photo id: bubble geometry never
   invalidates it, and every later paint is disk/decode/remap-free. */
#if defined(__m68k__)
#define TG_GUI_PHOTO_SLOTS 4
#define TG_GUI_PHOTO_JPEG_MAX (192UL * 1024UL)
#define TG_GUI_PHOTO_CANONICAL_CAP 256
#define TG_GUI_PHOTO_DECODE_CAP 512
#define TG_GUI_PHOTO_WORK_MIN 4UL
#define TG_GUI_PHOTO_WORK_INITIAL 12UL
#define TG_GUI_PHOTO_WORK_MAX 256UL
#define TG_GUI_PHOTO_MAX_DEFER_TICKS 6
/* A saturated event loop must not starve the photo pipeline for good: after
   MAX_DEFER_TICKS deferred turns the background turn is forced even with
   window events queued. Without this a paint heavy enough to keep a tick
   always pending stopped inline photos dead on 68k (Vampire field log:
   requests offered, nothing ever fetched or decoded). */
#define TG_GUI_PHOTO_FORCE_QUEUED_EVENTS 1
#define TG_GUI_PHOTO_VIEWER_JPEG_MAX (768UL * 1024UL)
#define TG_GUI_PHOTO_VIEWER_CANONICAL_CAP 512
#define TG_GUI_PHOTO_VIEWER_DECODE_CAP 768
/* "Full-size photos": the viewer draws up to the screen, at most this edge,
   from the largest copy the decoder can read, decoded at up to twice that
   edge and scaled down block by block (no full-size frame is ever held). */
#define TG_GUI_PHOTO_FULL_JPEG_MAX (4UL * 1024UL * 1024UL)
#define TG_GUI_PHOTO_FULL_CANONICAL_CAP 1024
#define TG_GUI_PHOTO_FULL_DECODE_CAP 2048
#define TG_GUI_PHOTO_PREVIEW_CAP 128
#define TG_GUI_PHOTO_VIEWER_PREVIEW_CAP 160
#define TG_GUI_PHOTO_CACHE_MIN (16UL * 1024UL)
#define TG_GUI_PHOTO_CACHE_INITIAL (16UL * 1024UL)
#define TG_GUI_PHOTO_CACHE_MAX (1024UL * 1024UL)
#else
#define TG_GUI_PHOTO_SLOTS 6
#define TG_GUI_PHOTO_JPEG_MAX (1024UL * 1024UL)
#define TG_GUI_PHOTO_CANONICAL_CAP 448
#define TG_GUI_PHOTO_DECODE_CAP 768
#define TG_GUI_PHOTO_WORK_MIN 64UL
#define TG_GUI_PHOTO_WORK_INITIAL 192UL
#define TG_GUI_PHOTO_WORK_MAX 1024UL
#define TG_GUI_PHOTO_MAX_DEFER_TICKS 1
#define TG_GUI_PHOTO_FORCE_QUEUED_EVENTS 1
#define TG_GUI_PHOTO_VIEWER_JPEG_MAX (2UL * 1024UL * 1024UL)
#define TG_GUI_PHOTO_VIEWER_CANONICAL_CAP 768
#define TG_GUI_PHOTO_VIEWER_DECODE_CAP 1024
#define TG_GUI_PHOTO_FULL_JPEG_MAX (16UL * 1024UL * 1024UL)
#define TG_GUI_PHOTO_FULL_CANONICAL_CAP 2048
#define TG_GUI_PHOTO_FULL_DECODE_CAP 4096
#define TG_GUI_PHOTO_PREVIEW_CAP 192
#define TG_GUI_PHOTO_VIEWER_PREVIEW_CAP 256
#define TG_GUI_PHOTO_CACHE_MIN (384UL * 1024UL)
#define TG_GUI_PHOTO_CACHE_INITIAL (384UL * 1024UL)
#define TG_GUI_PHOTO_CACHE_MAX (3UL * 1024UL * 1024UL)
#endif
#define TG_GUI_PHOTO_REPLAY_CAP TG_GUI_PHOTO_VIEWER_CANONICAL_CAP
#define TG_GUI_PHOTO_REQUESTS 24
#define TG_GUI_PHOTO_VISIBLE_MAX 24
#define TG_GUI_PHOTO_PACE_TARGET_MS 120UL
#define TG_GUI_PHOTO_LOCAL_STEPS_MAX 32
#define TG_GUI_PHOTO_CACHE_SCAN_PER_TICK 16
#define TG_GUI_PHOTO_CACHE_DELETE_PER_TICK 8
#define TG_GUI_PHOTO_CACHE_NAME_MAX 108

#define TG_GUI_PHOTO_WORK_NONE 0
#define TG_GUI_PHOTO_WORK_DECODE 1
#define TG_GUI_PHOTO_WORK_CACHE 2
#define TG_GUI_PHOTO_WORK_REPLAY 3

#define TG_GUI_PHOTO_SCOPE_INLINE 0
#define TG_GUI_PHOTO_SCOPE_VIEWER 1

#define TG_GUI_PHOTO_STALL_NONE 0
#define TG_GUI_PHOTO_STALL_INTERACTIVE 1
#define TG_GUI_PHOTO_STALL_RESIZE 2
#define TG_GUI_PHOTO_STALL_TRANSFER 3
#define TG_GUI_PHOTO_STALL_QUEUED_EVENT 4
#define TG_GUI_PHOTO_STALL_RESUME 5

typedef struct tg_gui_photo_slot {
    unsigned long id_hi;
    unsigned long id_lo;
    int w;
    int h;
    int state; /* 0 free, 1 complete, 2 decode/map in progress, -1 rejected */
    int ready_rows;       /* displayed RGB rows: either 0 or h */
    int pen_rows;         /* displayed pen rows: either 0 or h */
    int stage_ready_rows; /* current hidden quality pass */
    int stage_pen_rows;
    int decode_done;      /* current hidden pass entropy is complete */
    int quality_done;     /* final pass was committed */
    int preview_only;     /* stripped-thumb frame; replace when JPEG arrives */
    int pass_scale;
    int final_scale;
    int decode_w;         /* hidden quality-pass geometry */
    int decode_h;
    int render_logged;
    unsigned long last_use;
    FILE *canonical_file;
    unsigned long canonical_size;
    unsigned long canonical_loaded;
    int canonical_large;
    int canonical_from_disk;
    unsigned char *jpeg;
    unsigned long jpeg_len;
    tg_image_jpeg_decoder *decoder;
    unsigned char *pen;
    unsigned char *rgb;
    unsigned char *stage_pen;
    unsigned char *stage_rgb;
    unsigned long pen_gen;  /* bumped whenever pen[] changes */
    /* The pen frame already drawn at the size the transcript shows. On a
       palette screen a repaint copies it with one blit instead of a RectFill
       for every run of equal pens, which on a 14 MHz A1200 cost seconds per
       photo at every repaint. Rebuilt when the size, the depth or the pens
       change. */
    struct BitMap *pen_bm;
    int pen_bm_w;
    int pen_bm_h;
    unsigned long pen_bm_depth;
    unsigned long pen_bm_gen;
} tg_gui_photo_slot;

typedef struct tg_gui_photo_request {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long source_w;
    unsigned long source_h;
} tg_gui_photo_request;

typedef struct tg_gui_photo_visible {
    unsigned long id_hi;
    unsigned long id_lo;
} tg_gui_photo_visible;

/* The popup owns one dedicated canonical image. It never participates in the
   transcript LRU, so opening a large photo cannot evict an inline one. */
typedef struct tg_gui_photo_viewer {
    tg_gui_amiga_ctx ctx;
    tg_gui_photo_slot slot;
    unsigned long source_w;
    unsigned long source_h;
    char title[TG_GUI_NAME_MAX];
    int kind; /* TG_GUI_PHOTO_KIND_LARGE, or _FULL with full-size photos */
} tg_gui_photo_viewer;

/* The viewer's kind for the canonical cache it writes, which happens deep in
   the shared quality pipeline where only "viewer or inline" is known. One
   viewer exists at a time. */
static int tg_gui_photo_viewer_cache_kind = TG_GUI_PHOTO_KIND_LARGE;

static int tg_gui_photo_viewer_cap(const tg_gui_photo_viewer *viewer)
{
    return viewer != 0 && viewer->kind == TG_GUI_PHOTO_KIND_FULL
               ? TG_GUI_PHOTO_FULL_CANONICAL_CAP
               : TG_GUI_PHOTO_VIEWER_CANONICAL_CAP;
}

static int tg_gui_photo_viewer_decode_cap(const tg_gui_photo_viewer *viewer)
{
    return viewer != 0 && viewer->kind == TG_GUI_PHOTO_KIND_FULL
               ? TG_GUI_PHOTO_FULL_DECODE_CAP
               : TG_GUI_PHOTO_VIEWER_DECODE_CAP;
}

typedef struct tg_gui_photo_save_job {
    int pending;
    int last_percent;
    unsigned long id_hi;
    unsigned long id_lo;
    int kind; /* the TG_GUI_PHOTO_KIND_* being fetched for the save */
} tg_gui_photo_save_job;

static tg_gui_photo_slot tg_gui_photo_slots[TG_GUI_PHOTO_SLOTS];
static unsigned long tg_gui_photo_use_clock;
static tg_gui_photo_request tg_gui_photo_requests[TG_GUI_PHOTO_REQUESTS];
static int tg_gui_photo_request_count;
static tg_gui_photo_visible tg_gui_photo_visible_ids[TG_GUI_PHOTO_VISIBLE_MAX];
static int tg_gui_photo_visible_count;
static tg_gui_photo_decode_gate tg_gui_photo_decode_pipeline;

static void tg_gui_window_copy(char *dest, unsigned long size,
                               const char *src);

static void tg_gui_photo_diag(const char *message)
{
    if (tg_gui_log_is_enabled()) {
        tg_gui_log(message);
    }
}

/* DateStamp is available on every native lane and has 20 ms granularity on
   standard systems. Unsigned subtraction keeps short intervals correct across
   midnight and the 32-bit millisecond wrap. */
static unsigned long tg_gui_photo_now_ms(void)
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

static unsigned long tg_gui_photo_elapsed_ms(unsigned long start,
                                             unsigned long end)
{
    return end - start;
}

static void tg_gui_photo_pace_observe_log(const char *phase,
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

static int tg_gui_photo_pipeline_acquire(tg_gui_photo_slot *slot, int scope)
{
    return slot != 0 && tg_gui_photo_decode_gate_acquire(
        &tg_gui_photo_decode_pipeline, slot, slot->id_hi, slot->id_lo, scope);
}

static int tg_gui_photo_pipeline_owns(const tg_gui_photo_slot *slot, int scope)
{
    return slot != 0 && tg_gui_photo_decode_gate_owns(
        &tg_gui_photo_decode_pipeline, slot, slot->id_hi, slot->id_lo, scope);
}

static tg_gui_photo_slot *tg_gui_photo_pipeline_owner(int scope)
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

static void tg_gui_photo_pipeline_release(tg_gui_photo_slot *slot)
{
    tg_gui_photo_decode_gate_release(&tg_gui_photo_decode_pipeline, slot);
}

static void tg_gui_photo_stall_diag(int reason)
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

static void tg_gui_photo_slot_clear(tg_gui_photo_slot *slot)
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

static void tg_gui_photo_slots_reset(void)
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
static void tg_gui_av_slots_clear(void)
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
}

/* Drops the cached pen grid for one peer so the next paint rebuilds it from
   the freshest source (called after a successful avatar download). */
void tg_gui_window_avatar_invalidate(unsigned long id_hi, unsigned long id_lo)
{
    int i;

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
static int tg_gui_window_quiet_for(time_t since, unsigned long seconds)
{
    time_t now = time(0);

    return now != (time_t)-1 && now >= since &&
           (unsigned long)(now - since) >= seconds;
}

/* Avatars left to build after a paint ran out of budget. */
static int tg_gui_window_avatar_pending(void)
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
static int tg_gui_window_avatar_step(void)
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
static void tg_gui_photo_frame_begin(void)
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

/* The disk cache is catalogued once, incrementally, after the GUI starts. The
   policy array is portable and host-tested; filenames/Telegram ids live in a
   parallel native array so pruning can use the exact same planner without a
   second full-sized copy on memory-constrained machines. */
typedef struct tg_gui_photo_cache_meta {
    char name[TG_GUI_PHOTO_CACHE_NAME_MAX];
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned char delete_failures;
} tg_gui_photo_cache_meta;

typedef struct tg_gui_photo_cache_manager {
    BPTR directory;
    struct FileInfoBlock fib;
    tg_gui_photo_cache_item *items;
    tg_gui_photo_cache_meta *meta;
    int count;
    int capacity;
    int active;
    int scan_complete;
    int scan_failed;
    int prune_pending;
    int clear_pending;
    unsigned long long limit_bytes;
    unsigned long long total_bytes;
    unsigned long clear_files;
    unsigned long long clear_bytes;
} tg_gui_photo_cache_manager;

static tg_gui_photo_cache_manager tg_gui_photo_disk_cache;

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

static int tg_gui_photo_cache_upsert(const char *name, unsigned long bytes,
                                     const struct DateStamp *stamp)
{
    int at;
    tg_gui_photo_cache_item *item;
    tg_gui_photo_cache_meta *meta;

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
    item->bytes = bytes;
    item->days = stamp != 0 ? (unsigned long)stamp->ds_Days : 0UL;
    item->minutes = stamp != 0 ? (unsigned long)stamp->ds_Minute : 0UL;
    item->ticks = stamp != 0 ? (unsigned long)stamp->ds_Tick : 0UL;
    item->protected_entry = 0;
    item->remove = 0;
    meta->delete_failures = 0;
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

static void tg_gui_photo_cache_begin(unsigned long limit_mb)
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
}

static void tg_gui_photo_cache_end(void)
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

static int tg_gui_photo_cache_pending(void)
{
    return tg_gui_photo_disk_cache.active &&
           (!tg_gui_photo_disk_cache.scan_complete ||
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
    sprintf(path, "photos/%s", tg_gui_photo_disk_cache.meta[at].name);
    if (remove(path) == 0) {
        return 1;
    }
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

static void tg_gui_photo_cache_request_clear(tg_gui_state *state,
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

    if (!tg_gui_photo_disk_cache.clear_pending ||
        !tg_gui_photo_disk_cache.scan_complete) {
        return 0;
    }
    deleted = 0;
    i = 0;
    while (i < tg_gui_photo_disk_cache.count &&
           deleted < TG_GUI_PHOTO_CACHE_DELETE_PER_TICK) {
        unsigned long bytes;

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
        if (tg_gui_photo_disk_cache.meta[i].delete_failures < 3U) {
            retryable = 1;
            break;
        }
    }
    if (tg_gui_photo_disk_cache.count == 0 || !retryable) {
        char line[64];

        if (tg_gui_photo_disk_cache.scan_failed) {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_PHOTO_CACHE_CLEAR_INCOMPLETE_DIRECTORY));
        } else if (tg_gui_photo_disk_cache.count == 0) {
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
                    tg_gui_photo_disk_cache.count);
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

static int tg_gui_photo_cache_maintenance_tick(
    tg_gui_state *state, const tg_gui_photo_viewer *viewer)
{
    int status_changed;

    status_changed = 0;
    if (!tg_gui_photo_disk_cache.scan_complete) {
        (void)tg_gui_photo_cache_scan_tick();
    }
    if (tg_gui_photo_disk_cache.clear_pending) {
        status_changed = tg_gui_photo_cache_clear_tick(state);
    } else {
        (void)tg_gui_photo_cache_prune_tick(viewer);
    }
    return status_changed;
}

static void tg_gui_photo_cache_set_limit(unsigned long limit_mb)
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
static void tg_gui_photo_reoffer_visible(void)
{
    int i;

    for (i = 0; i < tg_gui_photo_visible_count; ++i) {
        (void)tg_gui_session_request_inline_photo(
            tg_gui_photo_visible_ids[i].id_hi,
            tg_gui_photo_visible_ids[i].id_lo);
    }
}

static int tg_gui_photo_decode_pending(const tg_gui_photo_viewer *viewer)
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

static int tg_gui_photo_begin_quality_sequence(tg_gui_photo_slot *slot,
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

static int tg_gui_photo_canonical_load_start(tg_gui_photo_slot *slot,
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
static int tg_gui_photo_quality_tick(tg_gui_amiga_ctx *ctx,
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

static int tg_gui_photo_preview_start(tg_gui_amiga_ctx *ctx,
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

static int tg_gui_photo_preview_ensure(tg_gui_amiga_ctx *ctx,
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

static int tg_gui_photo_preview_drain_visible(tg_gui_amiga_ctx *ctx)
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
static int tg_gui_photo_decode_tick(tg_gui_amiga_ctx *ctx,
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

static void tg_gui_photo_direct_begin(tg_gui_amiga_ctx *ctx)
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
static int tg_gui_photo_direct_replay(tg_gui_amiga_ctx *ctx,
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

static void tg_gui_photo_direct_report(tg_gui_amiga_ctx *ctx)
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
static int tg_gui_photo_draw_slot(tg_gui_amiga_ctx *ctx,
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
static UWORD tg_gui_afa_template[TG_GUI_AFA_TEMPLATE_BYTES / sizeof(UWORD)];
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

static void tg_gui_amiga_blt_text(struct RastPort *rp, int x, int baseline,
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
        if (tg_gui_emoji_pair_at(text, length, i, &index)) {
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

static void tg_gui_amiga_release_pens(tg_gui_amiga_ctx *ctx,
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

static void tg_gui_amiga_measure_geometry(tg_gui_amiga_ctx *ctx)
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
static void tg_gui_window_apply_selection(tg_gui_state *state)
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
static void tg_gui_amiga_buffer_free(tg_gui_amiga_ctx *ctx)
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
static void tg_gui_amiga_resize_blank(tg_gui_amiga_ctx *ctx)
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
static void tg_gui_amiga_buffer_alloc(tg_gui_amiga_ctx *ctx)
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

/* Up to this many slow paints a session get a line in the debug log; slow
   means TG_GUI_SLOW_PAINT_MS or more (a measurement build may lower it). */
#ifndef TG_GUI_SLOW_PAINT_MS
#define TG_GUI_SLOW_PAINT_MS 1000UL
#endif
static int tg_gui_slow_paints_logged;

/* A full paint, timed: with --gui-live-debug one that takes a second or
   more says where its work went (how much text was measured and drawn), so a
   field log can tell layout from drawing. */
static void tg_gui_window_paint(const tg_gui_state *state,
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
static void tg_gui_window_paint_status(const tg_gui_state *state,
                                       tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_status_bar);
}

/* The context menu's own box: opening it and moving its hover only change
   the menu, which is opaque and drawn last. A full repaint for every item the
   pointer crossed cost about three seconds each on a stock A1200 and made the
   menu hard to aim at. */
static void tg_gui_window_paint_context_menu(const tg_gui_state *state,
                                             tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_context_menu_area);
}

/* The chat list alone, after avatars built in the background: a full paint
   per batch cost about three seconds on a stock A1200. */
static void tg_gui_window_paint_sidebar(const tg_gui_state *state,
                                        tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_sidebar_area);
}

/* The chat header alone, when only its typing line changed: in a busy group
   that happens every few seconds, and each whole repaint for it cost about
   two seconds on a stock A1200. */
static void tg_gui_window_paint_header(const tg_gui_state *state,
                                       tg_gui_backend *backend)
{
    tg_gui_window_paint_area(state, backend, tg_gui_paint_header_area);
}

/* A session call reported a change: a typing line alone asks only for the
   header, anything else (or a change it did not name) for a full paint. */
static void tg_gui_window_session_changed(int *full, int *header)
{
    if (tg_gui_session_take_changes() == TG_GUI_SESSION_CHANGE_HEADER) {
        *header = 1;
    } else {
        *full = 1;
    }
}

/* The one-shot startup task (tg_gui.h) and, while it runs, the window it
   reports to. */
static int (*tg_gui_startup_task)(tg_gui_state *state) = 0;
static tg_gui_state *tg_gui_startup_state = 0;
static tg_gui_backend *tg_gui_startup_backend = 0;

void tg_gui_window_set_startup(int (*task)(tg_gui_state *state))
{
    tg_gui_startup_task = task;
}

/* ICONIFY: the first window, once connected, gives way to the AppIcon. */
static int tg_gui_start_iconified = 0;

void tg_gui_window_start_iconified(int on)
{
    tg_gui_start_iconified = on != 0;
}

void tg_gui_window_startup_status(const char *text)
{
    if (tg_gui_startup_state == 0 || tg_gui_startup_backend == 0 ||
        text == 0) {
        return;
    }
    tg_gui_window_copy(tg_gui_startup_state->status,
                       sizeof(tg_gui_startup_state->status), text);
    tg_gui_window_paint_status(tg_gui_startup_state, tg_gui_startup_backend);
}

static void tg_gui_window_paint_caret(const tg_gui_state *state,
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
            !state->emoji_active) {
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

static void tg_gui_window_paint_composer_edit(tg_gui_state *state,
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

/* How many extra older pages the open may auto-pull to make the backlog overflow
   the window (so a scrollbar appears) when the first page kept only a few text
   rows. Bounded per platform: MorphOS smallest (bsdsocket freeze risk on many
   replies), m68k modest, PPC/AROS a bit more. */
#if defined(__MORPHOS__) || defined(__MORPHOS)
#define TG_GUI_TOPUP_MAX 1
#elif defined(__m68k__)
#define TG_GUI_TOPUP_MAX 2
#else
#define TG_GUI_TOPUP_MAX 3
#endif

/* The user has opened a chat, or typed or clicked in the open one, since
   the program started. Until then the chat the program opens by itself at
   start is not marked as read on Telegram: nobody chose to look at it. */
static int tg_gui_chat_touched = 0;

/* A row of a forum's topic list was chosen (a click, ENTER, an F-key):
   "All chats" puts the chats back in the sidebar, a topic opens in the
   transcript. reload = open it even when it is the one already open (the
   jump to the newest after deep paging). */
static void tg_gui_window_topic_pick(tg_gui_state *state, int row,
                                     tg_gui_backend *backend, int reload)
{
    unsigned long id;

    if (row < 0 || row >= state->chat_count) {
        tg_gui_window_paint(state, backend);
        return;
    }
    id = state->chats[row].index;
    if (id == TG_GUI_TOPIC_BACK_INDEX) {
        tg_gui_session_topics_leave();
        state->nav_chat = -1;
        state->chat_scroll = 0;
        state->chat_scroll_to_sel = 1;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (!reload && id == state->topic_open) {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_chat_touched = 1; /* a topic opened on purpose is one to read */
    if (state->open_chat_valid) {
        /* the forum's news are being looked at: off the title's count */
        tg_gui_notify_seen(state, state->open_chat.peer_id_hi,
                           state->open_chat.peer_id_lo);
    }
    state->selected_chat = row;
    state->nav_chat = -1;
    state->selected_msg = -1;
    state->transcript_scroll = 0;
    state->chats[row].unread = 0;
    state->chats[row].flash = 0;
    state->reply_to_id = 0UL; /* a reply belongs to the topic it was in */
    state->reply_sender[0] = '\0';
    state->reply_snippet[0] = '\0';
    state->message_count = 0;
    state->msg_gen++;
    tg_gui_window_paint(state, backend);
    if (tg_gui_session_is_open()) {
        int topup;

        (void)tg_gui_session_topic_open(id, stdout);
        tg_gui_window_paint(state, backend);
        /* As a chat that opens on few rows: older pages until a
           scrollbar shows (see tg_gui_window_open_selection). */
        for (topup = 0; topup < TG_GUI_TOPUP_MAX; ++topup) {
            if (state->sb_tr_max > 0 ||
                tg_gui_session_load_older(stdout, 0) <= 0) {
                break;
            }
            tg_gui_window_paint(state, backend);
        }
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       state->topic_open != 0UL
                           ? TG_STR(MSG_ST_TOPIC_OPEN_ENTER_WRITES_IN)
                           : TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
    tg_gui_window_paint(state, backend);
}

static int tg_gui_window_text_dialog(tg_gui_amiga_ctx *main_ctx,
                                     struct Window *parent, const char *title,
                                     const char *info, const char *field,
                                     const char *ok, char *text,
                                     unsigned long text_size);
/* A topic's name as typed: Telegram takes up to 128 characters. */
#define TG_GUI_TOPIC_NAME_MAX 129

/* Chats > New topic...: a topic made in the open forum, after its name is
   asked, then opened. */
static void tg_gui_window_topic_new(tg_gui_state *state,
                                    tg_gui_amiga_ctx *ctx,
                                    tg_gui_backend *backend)
{
    char name[TG_GUI_TOPIC_NAME_MAX];
    char line[96];
    unsigned long id = 0UL;
    int rc;
    int k;

    if (!tg_gui_session_is_open() || !tg_gui_session_forum_open()) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_GROUP_WITH_TOPICS));
        tg_gui_window_paint(state, backend);
        return;
    }
    name[0] = '\0';
    if (!tg_gui_window_text_dialog(ctx, ctx->window, TG_STR(MSG_W_NEW_TOPIC),
                                   TG_STR(MSG_W_A_NEW_TOPIC_IN_THIS),
                                   TG_STR(MSG_W_TOPIC_NAME), TG_STR(MSG_W_CREATE), name,
                                   sizeof(name)) ||
        name[0] == '\0') {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_MAKING_THE_TOPIC));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_topic_create(name, &id, stdout);
    if (rc == 1) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TELEGRAM_REFUSED_48S),
                tg_gui_session_topic_refusal());
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else if (rc != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_MAKE_THE_TOPIC));
    } else {
        for (k = 1; k < state->chat_count && tg_gui_topics_listed(state);
             ++k) {
            if (state->chats[k].index == id) {
                tg_gui_window_topic_pick(state, k, backend, 0);
                break;
            }
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_TOPIC_MADE_ENTER_WRITES_IN));
    }
    tg_gui_window_paint(state, backend);
}

/* A topic row's menu: Rename topic... (close = 0, its name asked) or
   Close topic / Reopen topic (close = 1). shown_closed is what the menu
   said when it opened (Reopen = 1): that is what is done, even if the
   topic changed while the menu was up. Asking again here once closed a
   topic picked as "Reopen topic": a late answer had opened it meanwhile. */
static void tg_gui_window_topic_change(tg_gui_state *state,
                                       tg_gui_amiga_ctx *ctx,
                                       tg_gui_backend *backend,
                                       unsigned long topic, int close,
                                       int shown_closed)
{
    char name[TG_GUI_TOPIC_NAME_MAX];
    char line[96];
    int closed = -1;
    int rc;
    int k;

    name[0] = '\0';
    if (close) {
        closed = shown_closed ? 0 : 1;
    } else {
        /* the menu off the window first: the box opens over the list */
        tg_gui_window_paint(state, backend);
        for (k = 1; k < state->chat_count; ++k) {
            if (state->chats[k].index == topic) {
                tg_gui_window_copy(name, sizeof(name), state->chats[k].name);
                break;
            }
        }
        if (!tg_gui_window_text_dialog(ctx, ctx->window, TG_STR(MSG_W_RENAME_TOPIC),
                                       TG_STR(MSG_W_A_NEW_NAME_FOR_THE),
                                       TG_STR(MSG_W_TOPIC_NAME), TG_STR(MSG_W_RENAME), name,
                                       sizeof(name)) ||
            name[0] == '\0') {
            tg_gui_window_paint(state, backend);
            return;
        }
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       close ? (closed ? TG_STR(MSG_ST_CLOSING_THE_TOPIC)
                                       : TG_STR(MSG_ST_OPENING_THE_TOPIC_AGAIN))
                             : TG_STR(MSG_ST_RENAMING_THE_TOPIC));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_topic_edit(topic, close ? 0 : name, closed, stdout);
    if (rc == 1) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TELEGRAM_REFUSED_48S),
                tg_gui_session_topic_refusal());
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else if (rc != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_CHANGE_THE_TOPIC));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           !close ? TG_STR(MSG_ST_TOPIC_RENAMED)
                           : closed ? TG_STR(MSG_ST_TOPIC_CLOSED_ONLY_ADMINS_WRITE)
                                    : TG_STR(MSG_ST_TOPIC_OPEN_AGAIN));
    }
    tg_gui_window_paint(state, backend);
}

/* A forum open with no topic chosen takes nothing to send: says so. 1 =
   stopped here. */
static int tg_gui_window_topic_needed(tg_gui_state *state,
                                      tg_gui_backend *backend)
{
    if (state->forum_open && state->topic_open == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_CHOOSE_A_TOPIC_IN_THE));
        tg_gui_window_paint(state, backend);
        return 1;
    }
    return 0;
}

/* Switch to chat `sel`: show its header + an empty transcript at once, then
   fetch the history. The instant first paint keeps the switch responsive on a
   slow link instead of the window appearing frozen on the old chat until the
   load finishes. */
static void tg_gui_window_archive_more(tg_gui_state *state,
                                       tg_gui_backend *backend, int next);
static void tg_gui_window_archive_more_from(tg_gui_state *state,
                                            tg_gui_backend *backend,
                                            int next, int paint_first);

static void tg_gui_window_open_selection(tg_gui_state *state, int sel,
                                         tg_gui_backend *backend)
{
    /* Hard bounds guard: with a reprojected (possibly emptied) sidebar a
       stale sel would read garbage from chats[] and open a nonexistent peer
       -- the silent half of the "remove leaves the app stuck" report. */
    if (sel < 0 || sel >= state->chat_count) {
        tg_gui_window_paint(state, backend);
        return;
    }
    if (tg_gui_topics_listed(state)) {
        /* the rows are a forum's topics, not chats */
        tg_gui_window_topic_pick(state, sel, backend, 1);
        return;
    }
    if (state->chats[sel].index == TG_GUI_ARCHIVE_MORE_INDEX) {
        /* the last row of a large Archive: the rest of it */
        tg_gui_window_archive_more(state, backend, 0);
        return;
    }
    tg_gui_chat_touched = 1; /* a chat opened on purpose is one to read */
    state->selected_chat = sel;
    state->nav_chat = -1;     /* the arrow focus is consumed by the open */
    state->selected_msg = -1; /* new chat: no message highlighted yet */
    state->transcript_scroll = 0; /* a freshly opened chat pins to the newest */
    state->chat_scroll_to_sel = 1; /* scroll the sidebar so the row is visible */
    /* Opening a chat clears its unread badge / flash -- you are now reading it. */
    state->chats[sel].unread = 0;
    state->chats[sel].flash = 0;
    tg_gui_notify_seen(state, state->chats[sel].peer_id_hi,
                       state->chats[sel].peer_id_lo);
    tg_gui_window_apply_selection(state);
    if (tg_gui_session_is_open()) {
        state->message_count = 0;
        state->msg_gen++;
        tg_gui_window_paint(state, backend);
        tg_gui_log("open_selection: open_chat begin");
        (void)tg_gui_session_open_chat(state->chats[sel].index, stdout);
    }
    tg_gui_window_paint(state, backend);
    /* Auto-top-up: some chats keep only a few text rows at open (service/empty
       messages dropped, or a media-tail aborting the parse), so the backlog fits
       the window and no scrollbar is drawn -- the user then can't tell there is
       more history. While the content fits (sb_tr_max==0) and the chat start is
       not reached, pull older pages via the proven load_older path (newest stays
       on screen, so allow_drop=0) until it overflows and a scrollbar appears;
       normal scroll/wheel paging takes over from there. Bounded per platform.
       transcript_scroll stays 0 so the newest message remains pinned at bottom. */
    if (tg_gui_session_is_open()) {
        int topup;

        for (topup = 0; topup < TG_GUI_TOPUP_MAX; ++topup) {
            if (state->sb_tr_max > 0) {
                break; /* already overflows -> a scrollbar is present */
            }
            if (tg_gui_session_load_older(stdout, 0) <= 0) {
                break; /* chat start reached (0) or transient fetch failure (<0) */
            }
            tg_gui_window_paint(state, backend);
        }
    }
    /* The unread badge was just cleared (you are reading this chat) -- persist it
       so it does not snap back to the snapshot count after a restart. */
    tg_gui_session_persist_unread();
}

/* Jump the open transcript to the true newest message (Telegram's down-arrow).
   If the ring-bottom is STALE (newest_dropped: a load-older paging evicted the
   true-newest tail), the only way back is to RELOAD via open_selection -- it
   re-fetches the newest history, exactly what re-entering the chat does, and
   tg_gui_session_open_chat then clears the flags centrally. Otherwise the newest
   is already in the ring, so just re-pin (transcript_scroll = 0). */
static void tg_gui_window_jump_to_bottom(tg_gui_state *state,
                                         tg_gui_backend *backend,
                                         int *older_exhausted,
                                         int *older_cooldown)
{
    if (state == 0) {
        return;
    }
    if (state->newest_dropped && state->in_search &&
        tg_gui_session_is_open() &&
        tg_gui_session_current_peer_index() != 0UL) {
        /* The sidebar shows search hits, not the chat's row: reload the open
           chat by its own index. */
        (void)tg_gui_session_open_chat(tg_gui_session_current_peer_index(),
                                       stdout);
        state->transcript_scroll = 0;
        if (older_exhausted != 0) {
            *older_exhausted = 0;
        }
        if (older_cooldown != 0) {
            *older_cooldown = 0;
        }
        tg_gui_window_paint(state, backend);
    } else if (state->newest_dropped && state->selected_chat >= 0 &&
        state->selected_chat < state->chat_count && tg_gui_session_is_open()) {
        /* Reload path. open_selection on the SAME chat does not change
           selected_chat, so the loop's open-time re-arm of the paging latches
           would not fire -- reset them here. */
        tg_gui_window_open_selection(state, state->selected_chat, backend);
        if (older_exhausted != 0) {
            *older_exhausted = 0;
        }
        if (older_cooldown != 0) {
            *older_cooldown = 0;
        }
    } else {
        state->transcript_scroll = 0;
        state->unread_below = 0;
        state->newest_dropped = 0;
        tg_gui_window_paint(state, backend);
    }
}

/* Bounded copy into a fixed UI buffer (status/title) -- never overflows even if
   a future string grows past the field. */
static void tg_gui_window_copy(char *dest, unsigned long size, const char *src)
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

/* Push a just-sent line into the composer recall ring (UP/DOWN). Skips empty and
   consecutive duplicates, shifts the ring when full, resets the recall cursor.
   Mirrors the TUI's tg_chat_history_add. A text longer than a slot is left
   out rather than kept cut short, where ENTER would send it as if whole:
   the slots held 255 characters until 0.5, though they had room for a
   message. */
static void tg_gui_history_add(tg_gui_state *state, const char *text)
{
    int i;

    state->history_pos = -1;
    if (text == 0 || text[0] == '\0' ||
        strlen(text) >= sizeof(state->history[0])) {
        return;
    }
    if (state->history_count > 0 &&
        strcmp(state->history[state->history_count - 1], text) == 0) {
        return;
    }
    if (state->history_count >= TG_GUI_HISTORY_MAX) {
        for (i = 1; i < TG_GUI_HISTORY_MAX; ++i) {
            tg_gui_window_copy(state->history[i - 1],
                               sizeof(state->history[0]),
                               state->history[i]);
        }
        state->history_count = TG_GUI_HISTORY_MAX - 1;
    }
    tg_gui_window_copy(state->history[state->history_count],
                       sizeof(state->history[0]), text);
    ++state->history_count;
}

/* Sends what the composer holds: one message, or several when the text is
   longer than one message holds (a long paste, issue #14), each part cut
   where a line or a word ends, as the desktop client does. The parts go one
   after another, the reply with the first, a name picked from the "@" list
   with whichever part holds it. At the first part that does not go, the
   parts still to go stay in the composer and the status line says why.
   0 = all sent; otherwise tg_gui_session_send's answer. */
static int tg_gui_window_send_parts(tg_gui_state *state);

/* The message just sent went without a sound for the others: the status
   line says it once, in the place of the composer's usual line. */
static int tg_gui_sent_quietly = 0;

/* ...and without a sound for the others when `quiet` (Alt+ENTER, or Shift
   held on the Send button). */
static int tg_gui_window_send_input(tg_gui_state *state, int quiet)
{
    int rc;

    tg_gui_session_send_silent(quiet);
    rc = tg_gui_window_send_parts(state);
    tg_gui_session_send_silent(0);
    tg_gui_sent_quietly = rc == 0 && quiet;
    return rc;
}

/* The status line of a composer that keeps the focus after a send. */
static void tg_gui_window_sent_status(tg_gui_state *state);

/* An empty chat with a bot: /start goes to it, as the Start button of the
   other clients does. Not sent, it stays in the composer and the status
   line says why. */
static void tg_gui_window_bot_start(tg_gui_state *state,
                                    tg_gui_backend *backend)
{
    strcpy(state->input, "/start");
    state->input_caret = 6;
    state->composing = 1;
    state->cursor_on = 1;
    if (tg_gui_window_send_input(state, 0) == 0) {
        state->input[0] = '\0';
        state->input_caret = 0;
        state->history_pos = -1;
        state->history_draft[0] = '\0';
        tg_gui_window_sent_status(state);
    }
    tg_gui_window_paint(state, backend);
}

static void tg_gui_window_sent_status(tg_gui_state *state)
{
    tg_gui_window_copy(state->status, sizeof(state->status),
                       tg_gui_session_send_quote_dropped()
                           ? TG_STR(MSG_ST_SENT_WITHOUT_THE_QUOTE)
                       : tg_gui_sent_quietly
                           ? TG_STR(MSG_ST_SENT_WITHOUT_SOUND)
                           : TG_STR(MSG_ST_TYPE_ENTER_SENDS_ESC_CANCELS));
    tg_gui_sent_quietly = 0;
}

static int tg_gui_window_send_parts(tg_gui_state *state)
{
    static char part[TG_GUI_MSG_TEXT_MAX];
    unsigned long total = (unsigned long)strlen(state->input);
    unsigned long parts =
        tg_gui_message_parts(state->input, sizeof(part) - 1UL);
    unsigned long at = 0UL;
    unsigned long done = 0UL;

    /* the quote of a reply, its part of the message (the first part) */
    tg_gui_session_send_quote(tg_gui_reply_quote_for_send(state));
    if (total < sizeof(part)) {
        /* one message, sent as it always was */
        int sent = tg_gui_session_send(state->input, state->reply_to_id,
                                       stdout);

        tg_gui_session_send_quote(0);

        if (sent != 0) {
            char line[80];

            tg_gui_send_failure_line(sent, tg_gui_session_send_refusal(),
                                     line, sizeof(line));
            tg_gui_window_copy(state->status, sizeof(state->status), line);
            return sent;
        }
        state->reply_to_id = 0UL;
        state->reply_sender[0] = '\0';
        state->reply_snippet[0] = '\0';
        tg_gui_history_add(state, state->input);
        return 0;
    }
    while (at < total) {
        unsigned long next;
        unsigned long len = tg_gui_message_part(
            state->input + at, total - at, sizeof(part) - 1UL, &next);
        int sent;

        if (tg_gui_message_part_blank(state->input + at, len)) {
            at += next;
            continue;
        }
        memcpy(part, state->input + at, len);
        part[len] = '\0';
        tg_gui_session_send_more(done + 1UL < parts);
        sent = tg_gui_session_send(part,
                                   done == 0UL ? state->reply_to_id : 0UL,
                                   stdout);
        tg_gui_session_send_quote(0);
        if (sent != 0) {
            char line[80];

            tg_gui_session_send_more(0);
            if (done > 0UL) {
                /* what went is in the chat; the rest waits here */
                memmove(state->input, state->input + at, total - at + 1UL);
                state->input_caret = (int)strlen(state->input);
                state->in_sel_active = 0;
            }
            tg_gui_send_failure_line(sent, tg_gui_session_send_refusal(),
                                     line, sizeof(line));
            tg_gui_window_copy(state->status, sizeof(state->status), line);
            return sent;
        }
        if (done == 0UL) {
            /* the reply went with the first part */
            state->reply_to_id = 0UL;
            state->reply_sender[0] = '\0';
            state->reply_snippet[0] = '\0';
        }
        ++done;
        at += next;
    }
    tg_gui_session_send_more(0);
    tg_gui_history_add(state, state->input);
    return 0;
}

/* Brings the window live after a successful login: opens the session over the
   freshly-written auth.bin (activate flips state->mode to chat + opens the first
   chat). If the re-open fails, the login itself still succeeded (auth.bin is
   written), so drop to chat mode offline rather than trapping the user back in
   the login screen -- where login.active is now cleared and every retry would
   just error. A relaunch will connect. */
static void tg_gui_window_login_finish(tg_gui_state *state)
{
    if (tg_gui_session_login_activate(state, stdout) == 0) {
        return;
    }
    state->mode = TG_GUI_MODE_CHAT;
    state->composing = 0;
    state->input_masked = 0;
    state->input[0] = '\0';
    tg_gui_window_copy(state->title, sizeof(state->title), TG_APP_TITLE);
    state->open_chat_valid = 0;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_LOGGED_IN_RELAUNCH_TO_CONNECT));
}

/* Handles one key while a login screen is shown (state->mode != CHAT). ESC
   aborts the window; printable keys edit the field; RETURN submits the field
   to the matching auth step and advances the screen (or shows an error). The
   network round-trip blocks, so a "Connessione..." status is painted first. */

/* The login code prompt, with Telegram's own answer about where it sent the
   code (inside the app, SMS, a call) and how many digits it has when the
   server said so. */
static void tg_gui_window_login_code_prompt(tg_gui_state *state)
{
    const char *hint = tg_mtproto_sent_code_hint();
    unsigned long digits = tg_mtproto_sent_code_length();
    char line[TG_GUI_NAME_MAX + 16];

    /* The status line is short: keep the hint inside it and only add the
       digit count when there is room for it. */
    if (digits > 0UL && digits < 100UL) {
        /* 35, not 34: "Code sent in Telegram on your phone" is 35 characters
           and the old limit showed it as "...your phon (5 digits)". With two
           digits at most the line is 47 characters, inside the status. */
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_35S_LU_DIGITS), hint, digits);
    } else {
        sprintf(line, "%.46s", hint);
    }
    tg_gui_window_copy(state->status, sizeof(state->status), line);
}

/* A login step failed: what happened over the field, in words, and what to
   do under it. fallback stands in when the step left no reason. */
static void tg_gui_window_login_failed(tg_gui_state *state,
                                       const char *fallback)
{
    const char *e = tg_gui_session_login_last_error();
    const char *h = tg_gui_session_login_last_hint();

    tg_gui_window_copy(state->status, sizeof(state->status),
                       (e != 0 && e[0] != '\0') ? e : fallback);
    tg_gui_window_copy(state->status_hint, sizeof(state->status_hint),
                       h != 0 ? h : "");
}

static LONG tg_gui_amiga_easyreq_args(struct Window *win,
                                      struct EasyStruct *es);

/* The password screen's own line under the field: how to get a code
   when the password is forgotten. A failure's hint keeps the line. */
static void tg_gui_window_login_2fa_hint(tg_gui_state *state)
{
    if (state->status_hint[0] == '\0') {
        tg_gui_window_copy(state->status_hint, sizeof(state->status_hint),
                           TG_STR(MSG_G_FORGOT_IT_TAB_MAILS_A));
    }
}

/* TAB on the password screen: Telegram mails a code to the recovery email
   and the field takes that code; TAB again goes back to the password. */
static void tg_gui_window_login_recovery(tg_gui_state *state,
                                         tg_gui_backend *backend)
{
    char pattern[64];
    char line[TG_GUI_NAME_MAX];
    int rc;

    memset(state->input, 0, sizeof(state->input));
    state->status_hint[0] = '\0';
    if (state->login_recovery) {
        state->login_recovery = 0;
        state->input_masked = 1;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_2FA_PASSWORD_ENTER_IF_YOU));
        tg_gui_window_login_2fa_hint(state);
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_FOR_A_RECOVERY_CODE));
    state->cursor_on = 0;
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_login_recovery_request(pattern, sizeof(pattern),
                                               stdout);
    if (rc == TG_GUI_LOGIN_OK) {
        state->login_recovery = 1;
        state->input_masked = 0;
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_CODE_SENT_TO_S),
                         pattern);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_copy(state->status_hint, sizeof(state->status_hint),
                           TG_STR(MSG_G_THE_PASSWORD_GOES_TAB_BACK));
    } else if (rc == TG_GUI_LOGIN_NO_RECOVERY) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_NO_RECOVERY_EMAIL));
        tg_gui_window_copy(state->status_hint, sizeof(state->status_hint),
                           TG_STR(MSG_G_ONLY_TELEGRAM_S_APPS_RESET));
    } else {
        tg_gui_window_login_failed(state,
                                   TG_STR(MSG_W_NO_ANSWER_FROM_TELEGRAM));
    }
    state->cursor_on = 1;
    tg_gui_window_paint(state, backend);
}

/* The code expired, and retyping it cannot help: back to the number, already
   in the field, so ENTER asks Telegram for a new code. */
static void tg_gui_window_login_code_expired(tg_gui_state *state)
{
    state->mode = TG_GUI_MODE_LOGIN_PHONE;
    tg_gui_window_login_failed(state, TG_STR(MSG_W_THAT_CODE_HAS_EXPIRED));
    tg_gui_window_copy(state->input, sizeof(state->input),
                       tg_gui_session_login_phone());
}

/* The QR screen asks Telegram every few seconds whether the phone has
   scanned the code: the same token comes back until it expires, then a new
   one, which is drawn at once. The first ask makes the key, the slow part
   on a 68k, under a line that says so. */
static time_t tg_gui_window_qr_next;

static void tg_gui_window_login_qr_poll(tg_gui_state *state,
                                        tg_gui_backend *backend)
{
    time_t now = time(0);
    const char *link;
    int first;
    int rc;

    if (now == (time_t)-1 || now < tg_gui_window_qr_next) {
        return;
    }
    first = tg_gui_session_login_qr_link()[0] == '\0';
    if (first) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_GETTING_A_CODE_FROM_TELEGRAM));
        state->status_hint[0] = '\0';
        tg_gui_window_paint(state, backend);
    }
    rc = tg_gui_session_login_qr_step(stdout);
    now = time(0);
    tg_gui_window_qr_next = now + (rc == TG_GUI_LOGIN_QR_WAIT ? 5 : 10);
    if (rc == TG_GUI_LOGIN_QR_WAIT) {
        link = tg_gui_session_login_qr_link();
        if (first || strcmp(link, state->login_qr) != 0) {
            tg_gui_window_copy(state->login_qr, sizeof(state->login_qr),
                               link);
            state->status_hint[0] = '\0';
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_QR_SCAN));
            tg_gui_window_paint(state, backend);
        }
    } else if (rc == TG_GUI_LOGIN_OK) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_SIGNED_IN_OPENING_YOUR_CHATS));
        tg_gui_window_paint(state, backend);
        tg_gui_window_login_finish(state);
        tg_gui_window_paint(state, backend);
    } else if (rc == TG_GUI_LOGIN_NEED_2FA) {
        state->mode = TG_GUI_MODE_LOGIN_2FA;
        state->input[0] = '\0';
        state->input_masked = 1;
        state->login_recovery = 0;
        state->status_hint[0] = '\0';
        tg_gui_window_login_2fa_hint(state);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_SCANNED_NOW_YOUR_CLOUD_PASSWORD));
        state->cursor_on = 1;
        tg_gui_window_paint(state, backend);
    } else {
        /* The code stays (or the screen keeps waiting for one) and the
           next ask comes in a few seconds. */
        tg_gui_window_login_failed(state, TG_STR(MSG_W_NO_ANSWER_FROM_TELEGRAM));
        tg_gui_window_paint(state, backend);
    }
}

static void tg_gui_window_login_key(tg_gui_state *state, UWORD code,
                                    tg_gui_backend *backend, int *done,
                                    int *caret_ticks)
{
    if (code == 27) { /* ESC: give up on logging in */
        memset(state->input, 0, sizeof(state->input)); /* wipe any typed secret */
        state->input_masked = 0;
        *done = 1;
        return;
    }
    if (state->mode == TG_GUI_MODE_LOGIN_QR) {
        /* The code is on screen; P turns to the number and the code
           Telegram sends, the way that does not need a phone signed in. */
        if (code == 'p' || code == 'P') {
            state->mode = TG_GUI_MODE_LOGIN_PHONE;
            state->input[0] = '\0';
            state->status_hint[0] = '\0';
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_ENTER_YOUR_PHONE_NUMBER));
            state->cursor_on = 1;
            *caret_ticks = 0;
            tg_gui_window_paint(state, backend);
        }
        return;
    }
    if (state->mode == TG_GUI_MODE_LOGIN_2FA && code == 9) {
        /* TAB: the password is forgotten, or remembered again */
        tg_gui_window_login_recovery(state, backend);
        *caret_ticks = 0;
        return;
    }
    if (code == 8 || code == 127) { /* BACKSPACE */
        unsigned long n;

        n = (unsigned long)strlen(state->input);
        if (n > 0UL) {
            state->input[n - 1UL] = '\0';
            state->cursor_on = 1;
            *caret_ticks = 0;
            tg_gui_window_paint_caret(state, backend);
        }
        return;
    }
    if (state->mode == TG_GUI_MODE_LOGIN_CODE &&
        (code == 's' || code == 'S')) {
        /* A code is digits only, so S is free: the in-app code never came,
           ask Telegram for its next route (auth.resendCode), the "send it by
           SMS" the official apps offer after a wait. */
        const char *route = tg_mtproto_sent_code_next_route();
        unsigned long wait = tg_mtproto_sent_code_resend_wait();
        char line[TG_GUI_NAME_MAX];

        state->status_hint[0] = '\0';
        if (route == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_TELEGRAM_OFFERS_NO_OTHER_WAY));
            tg_gui_window_copy(state->status_hint,
                               sizeof(state->status_hint),
                               TG_STR(MSG_ST_LOOK_FOR_THE_CODE_IN));
        } else if (wait > 0UL) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_WAIT_LU_S_THEN_PRESS),
                    wait > 9999UL ? 9999UL : wait);
            tg_gui_window_copy(state->status, sizeof(state->status), line);
        } else {
            int rc;

            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_ASKING_TELEGRAM_TO_RESEND));
            state->cursor_on = 0;
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_login_resend_code(stdout);
            state->input[0] = '\0';
            if (rc == TG_GUI_LOGIN_OK) {
                tg_gui_window_login_code_prompt(state); /* the new route */
            } else if (rc == TG_GUI_LOGIN_CODE_EXPIRED) {
                tg_gui_window_login_code_expired(state);
            } else {
                tg_gui_window_login_failed(state, TG_STR(MSG_W_RESEND_FAILED_TRY_AGAIN));
            }
        }
        state->cursor_on = 1;
        *caret_ticks = 0;
        tg_gui_window_paint(state, backend);
        return;
    }
    if (code != 13 && code != 10) { /* a printable character */
        if (code >= 32 && code < 256) {
            unsigned long n;

            n = (unsigned long)strlen(state->input);
            if (n + 1UL < (unsigned long)sizeof(state->input)) {
                state->input[n] = (char)code;
                state->input[n + 1UL] = '\0';
                state->cursor_on = 1;
                *caret_ticks = 0;
                tg_gui_window_paint_caret(state, backend);
            }
        }
        return;
    }

    /* Never submit an EMPTY phone/code field. sendCode/signIn block for several
       seconds, during which a held/auto-repeating RETURN queues a second submit;
       once the step has advanced to the code, that stray RETURN fired signIn with
       an empty code -> a cryptic "query-build-failed" before the user could type
       it (the code had already arrived on the phone). Re-prompt instead.
       LOGIN_2FA is DELIBERATELY excluded: an empty submit there is the legitimate
       way to finish login on an account with no 2FA password -- check_password
       asks the server (account.getPassword) and the "no password required"
       shortcut completes the login. Blocking it traps such users in a re-prompt
       loop if they ever land on the 2FA screen. A real 2FA account just gets a
       harmless "password-invalid" and re-prompts. */
    if ((state->mode == TG_GUI_MODE_LOGIN_PHONE ||
         state->mode == TG_GUI_MODE_LOGIN_CODE) &&
        state->input[0] == '\0') {
        if (state->mode == TG_GUI_MODE_LOGIN_PHONE) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_ENTER_YOUR_PHONE_COUNTRY_CODE));
        } else {
            tg_gui_window_login_code_prompt(state);
        }
        state->cursor_on = 1;
        *caret_ticks = 0;
        tg_gui_window_paint(state, backend);
        return;
    }

    /* RETURN: submit the current field. Show progress first -- the DH/RPC round
       trip blocks the window for several seconds on a slow link. */
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CONNECTING_TO_TELEGRAM));
    state->status_hint[0] = '\0';
    state->cursor_on = 0;
    tg_gui_window_paint(state, backend);

    if (state->mode == TG_GUI_MODE_LOGIN_PHONE) {
        int rc;

        rc = tg_gui_session_login_send_code(state->input, stdout);
        state->input[0] = '\0';
        if (rc == TG_GUI_LOGIN_OK) {
            state->mode = TG_GUI_MODE_LOGIN_CODE;
            /* Say WHERE the code went. Telegram sends it inside the app when
               another device is signed in, and someone waiting for an SMS
               concludes this client is broken (field question). */
            tg_gui_window_login_code_prompt(state);
        } else if (rc == TG_GUI_LOGIN_SIGNED_IN) {
            /* An earlier login on this computer left a future auth token,
               and Telegram took it instead of a code. */
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_NO_CODE_NEEDED_OPENING_YOUR));
            tg_gui_window_paint(state, backend);
            tg_gui_window_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_NEED_2FA) {
            state->mode = TG_GUI_MODE_LOGIN_2FA;
            state->input_masked = 1;
            state->login_recovery = 0;
            tg_gui_window_login_2fa_hint(state);
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_NO_CODE_NEEDED_YOUR_CLOUD));
        } else {
            tg_gui_window_login_failed(state, TG_STR(MSG_W_THAT_NUMBER_WAS_NOT_ACCEPTED));
        }
    } else if (state->mode == TG_GUI_MODE_LOGIN_CODE) {
        int rc;

        rc = tg_gui_session_login_sign_in(state->input, stdout);
        state->input[0] = '\0';
        if (rc == TG_GUI_LOGIN_OK) {
            tg_gui_window_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_NEED_2FA) {
            state->mode = TG_GUI_MODE_LOGIN_2FA;
            state->input_masked = 1;
            state->login_recovery = 0;
            tg_gui_window_login_2fa_hint(state);
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_2FA_PASSWORD_ENTER_IF_YOU));
        } else if (rc == TG_GUI_LOGIN_CODE_EXPIRED) {
            tg_gui_window_login_code_expired(state);
        } else if (rc == TG_GUI_LOGIN_BAD_CODE) {
            tg_gui_window_login_failed(state, TG_STR(MSG_W_WRONG_CODE_TRY_AGAIN));
            state->mode = TG_GUI_MODE_LOGIN_CODE;
        } else {
            tg_gui_window_login_failed(state, TG_STR(MSG_W_ERROR_TRY_THE_CODE_AGAIN));
        }
    } else if (state->login_recovery) {
        /* the code from the recovery email */
        int rc;

        rc = tg_gui_session_login_recover(state->input, stdout);
        memset(state->input, 0, sizeof(state->input));
        if (rc == TG_GUI_LOGIN_OK) {
            const tg_gui_amiga_ctx *actx =
                (const tg_gui_amiga_ctx *)backend->context;
            struct EasyStruct es;

            state->login_recovery = 0;
            state->input_masked = 0;
            es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
            es.es_Flags = 0UL;
            /* APTR: the fields are STRPTR on some systems, UBYTE * on
               others. */
            es.es_Title = (APTR)TG_STR(MSG_RQ_CLOUD_PASSWORD);
            es.es_TextFormat = (APTR)TG_STR(MSG_W_SIGNED_IN_THE_CLOUD_PASSWORD);
            es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_OK);
            (void)tg_gui_amiga_easyreq_args(actx != 0 ? actx->window : 0,
                                            &es);
            tg_gui_window_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_BAD_CODE) {
            tg_gui_window_login_failed(state,
                                       TG_STR(MSG_W_WRONG_OR_EXPIRED_CODE));
        } else {
            tg_gui_window_login_failed(state,
                                       TG_STR(MSG_W_ERROR_TRY_THE_CODE_AGAIN));
        }
    } else { /* TG_GUI_MODE_LOGIN_2FA */
        int rc;

        rc = tg_gui_session_login_check_password(state->input, stdout);
        memset(state->input, 0, sizeof(state->input)); /* wipe the password */
        if (rc == TG_GUI_LOGIN_OK) {
            state->input_masked = 0;
            tg_gui_window_login_finish(state);
        } else if (rc == TG_GUI_LOGIN_BAD_PASSWORD) {
            tg_gui_window_login_failed(state, TG_STR(MSG_W_WRONG_PASSWORD_TRY_AGAIN));
            tg_gui_window_login_2fa_hint(state);
        } else {
            tg_gui_window_login_failed(state,
                                       TG_STR(MSG_W_ERROR_TRY_THE_PASSWORD_AGAIN));
        }
    }
    state->cursor_on = 1;
    *caret_ticks = 0;
    tg_gui_window_paint(state, backend);
}

/* The right-button menu strip (laid out by GadTools so the metrics follow the
   screen font). Quit also gets the standard Right-Amiga+Q shortcut. */
/* ---- clipboard.device, zero-dep IFF-FTXT ---------------------------------
   Copy/paste for issue #5. The IFF is built and parsed BY HAND (FORM/FTXT/
   CHRS) with explicit big-endian 32-bit sizes: IFF is big-endian on the
   clipboard while the AROS lanes are little-endian CPUs. Unit 0, the one
   every Amiga clipboard tool shares. */
#if defined(TG_GUI_AMIGA)
static void tg_gui_clip_u32be(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static unsigned long tg_gui_clip_u32be_read(const unsigned char *p)
{
    return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) |
           ((unsigned long)p[2] << 8) | (unsigned long)p[3];
}

static struct IOClipReq *tg_gui_clip_open(struct MsgPort **port_out)
{
    struct MsgPort *port;
    struct IOClipReq *io;

    port = CreateMsgPort();
    if (port == 0) {
        return 0;
    }
    io = (struct IOClipReq *)CreateIORequest(port, sizeof(struct IOClipReq));
    if (io == 0 ||
        OpenDevice((CONST_STRPTR)"clipboard.device", 0,
                   (struct IORequest *)io, 0) != 0) {
        if (io != 0) {
            DeleteIORequest((struct IORequest *)io);
        }
        DeleteMsgPort(port);
        return 0;
    }
    *port_out = port;
    return io;
}

static void tg_gui_clip_close(struct IOClipReq *io, struct MsgPort *port)
{
    CloseDevice((struct IORequest *)io);
    DeleteIORequest((struct IORequest *)io);
    DeleteMsgPort(port);
}

/* Writes `text` to clip unit 0 as FORM FTXT / CHRS. 1 = ok. */
/* The clipboard gets plain text: emoji become emoticons and internal style
   markers are removed, which is what any other Amiga program can show. */
/* A whole composer goes: a Cut that cleared the input line after copying
   only one message's worth of it would lose the rest. 0 when the text,
   its emoji spelled out, does not fit, so nothing is cut then. */
static int tg_gui_clip_write_text_raw(const char *text);
static int tg_gui_clip_write_text(const char *text)
{
    static char expanded[TG_GUI_INPUT_MAX + 512];

    if (text == 0) {
        return 0;
    }
    tg_gui_emoji_expand_pairs(expanded, sizeof(expanded), text);
    if (strlen(expanded) + 1UL >= sizeof(expanded)) {
        return 0; /* it may have been cut short */
    }
    return tg_gui_clip_write_text_raw(expanded);
}

/* The header, the text and the pad byte go as three writes, as in the ROM
   Kernel Manual's clipboard example: the device moves io_Offset on after
   each one, and no second copy of the text is needed. */
static int tg_gui_clip_write_text_raw(const char *text)
{
    static char pad[1];
    unsigned char head[20];
    struct MsgPort *port;
    struct IOClipReq *io;
    unsigned long tlen, even;
    int ok;

    if (text == 0 || text[0] == '\0') {
        return 0;
    }
    tlen = (unsigned long)strlen(text);
    even = tlen + (tlen & 1UL);
    memcpy(head, "FORM", 4);
    tg_gui_clip_u32be(head + 4, 4UL + 8UL + even); /* FTXT + CHRS hdr + data */
    memcpy(head + 8, "FTXT", 4);
    memcpy(head + 12, "CHRS", 4);
    tg_gui_clip_u32be(head + 16, tlen);
    io = tg_gui_clip_open(&port);
    if (io == 0) {
        return 0;
    }
    io->io_Offset = 0;
    io->io_ClipID = 0;
    io->io_Command = CMD_WRITE;
    io->io_Data = (STRPTR)head;
    io->io_Length = (LONG)sizeof(head);
    ok = DoIO((struct IORequest *)io) == 0;
    if (ok) {
        io->io_Command = CMD_WRITE;
        io->io_Data = (STRPTR)text;
        io->io_Length = (LONG)tlen;
        ok = DoIO((struct IORequest *)io) == 0;
    }
    if (ok && (tlen & 1UL) != 0UL) {
        io->io_Command = CMD_WRITE;
        io->io_Data = (STRPTR)pad; /* IFF pad byte */
        io->io_Length = 1;
        ok = DoIO((struct IORequest *)io) == 0;
    }
    /* the update ends the write either way */
    io->io_Command = CMD_UPDATE;
    if (DoIO((struct IORequest *)io) != 0) {
        ok = 0;
    }
    tg_gui_clip_close(io, port);
    return ok;
}

/* Copy, Cut and Paste of the menu take turns with this one buffer: a whole
   composer, which is four messages. */
static char tg_gui_window_clip_text[TG_GUI_INPUT_MAX];

/* One positioned CMD_READ helper; the device advances io_Offset itself. */
static long tg_gui_clip_read(struct IOClipReq *io, void *buf,
                             unsigned long len)
{
    io->io_Command = CMD_READ;
    io->io_Data = (STRPTR)buf;
    io->io_Length = (LONG)len;
    if (DoIO((struct IORequest *)io) != 0) {
        return -1;
    }
    return (long)io->io_Actual;
}

/* Reads the first CHRS chunk of a FORM FTXT clip into out (NUL-terminated).
   Returns the number of bytes copied (0 = empty clip / not text). */
static unsigned long tg_gui_clip_read_text(char *out, unsigned long out_size)
{
    struct MsgPort *port;
    struct IOClipReq *io;
    unsigned char hdr[12];
    unsigned long copied = 0;

    if (out == 0 || out_size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    io = tg_gui_clip_open(&port);
    if (io == 0) {
        return 0;
    }
    io->io_Offset = 0;
    io->io_ClipID = 0;
    if (tg_gui_clip_read(io, hdr, 12UL) == 12L &&
        memcmp(hdr, "FORM", 4) == 0 && memcmp(hdr + 8, "FTXT", 4) == 0) {
        for (;;) {
            unsigned char chdr[8];
            unsigned long clen;

            if (tg_gui_clip_read(io, chdr, 8UL) != 8L) {
                break;
            }
            clen = tg_gui_clip_u32be_read(chdr + 4);
            if (memcmp(chdr, "CHRS", 4) == 0 && copied == 0UL) {
                unsigned long want = clen;

                if (want > out_size - 1UL) {
                    want = out_size - 1UL;
                }
                if (want > 0UL &&
                    tg_gui_clip_read(io, out, want) == (long)want) {
                    copied = want;
                }
                out[copied] = '\0';
                break; /* first text chunk is all we paste */
            }
            /* skip a foreign chunk (+ IFF pad) by dummy reads */
            {
                static unsigned char sink[256];
                unsigned long skip = clen + (clen & 1UL);

                while (skip > 0UL) {
                    unsigned long step = skip > sizeof(sink) ? sizeof(sink)
                                                             : skip;

                    if (tg_gui_clip_read(io, sink, step) <= 0L) {
                        skip = 0UL;
                        break;
                    }
                    skip -= step;
                }
            }
        }
    }
    /* drain to the end so the device releases the clip */
    {
        static unsigned char sink[256];

        while (tg_gui_clip_read(io, sink, sizeof(sink)) > 0L) {
        }
    }
    tg_gui_clip_close(io, port);
    return copied;
}
#endif /* TG_GUI_AMIGA */

/* Cut/copy/paste live in their own Edit menu per the AmigaOS UI Style Guide
   (an issue #5 follow-up); the MENUPICK handler keys off GTMENUITEM_USERDATA,
   so item positions are free to move. The first menu had grown to fifteen
   lines: what concerns the chat list and the open chat has a menu of its
   own, Chats, after Edit as the Style Guide orders them (issue #20). */
static struct NewMenu tg_gui_newmenu[] = {
/* Project */
    { NM_TITLE, (STRPTR)TG_APP_NAME, 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Iconify", (STRPTR)"I", 0, 0,
      (APTR)TG_MENU_ICONIFY },
    { NM_ITEM,  (STRPTR)"Settings...", (STRPTR)"T", 0, 0,
      (APTR)TG_MENU_SETTINGS },
    { NM_ITEM,  (STRPTR)"About...", 0, 0, 0,
      (APTR)TG_MENU_ABOUT },
    { NM_ITEM,  (STRPTR)"Help...",  0, 0, 0,
      (APTR)TG_MENU_HELP },
    { NM_ITEM,  (STRPTR)"Support development...", 0, 0, 0,
      (APTR)TG_MENU_SUPPORT },
    { NM_ITEM,  NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"My profile...", 0, 0, 0,
      (APTR)TG_MENU_PROFILE },
    { NM_ITEM,  (STRPTR)"Devices...", 0, 0, 0,
      (APTR)TG_MENU_DEVICES },
    { NM_ITEM,  (STRPTR)"Log out...", 0, 0, 0,
      (APTR)TG_MENU_LOGOUT },
    { NM_ITEM,  (STRPTR)"Quit", (STRPTR)"Q", 0, 0,
      (APTR)TG_MENU_QUIT },
/* Edit */
    { NM_TITLE, (STRPTR)"Edit", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Cut", (STRPTR)"X", 0, 0,
      (APTR)TG_MENU_CUT },
    { NM_ITEM,  (STRPTR)"Copy", (STRPTR)"C", 0, 0,
      (APTR)TG_MENU_COPY },
    { NM_ITEM,  (STRPTR)"Paste", (STRPTR)"V", 0, 0,
      (APTR)TG_MENU_PASTE },
    { NM_ITEM,  NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Find in chat...", (STRPTR)"S", 0, 0,
      (APTR)TG_MENU_FINDCHAT },
    { NM_ITEM,  (STRPTR)"Find in all chats...", (STRPTR)"G", 0, 0,
      (APTR)TG_MENU_FINDALL },
/* Chats: the list first, then what is sent to the open chat */
    { NM_TITLE, (STRPTR)"Chats", 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Remove chat from list", (STRPTR)"R", 0, 0,
      (APTR)TG_MENU_REMOVE },
    { NM_ITEM,  (STRPTR)"Reload chat list", 0, 0, 0,
      (APTR)TG_MENU_RELOAD },
    { NM_ITEM,  (STRPTR)"Archived chats", (STRPTR)"A", 0, 0,
      (APTR)TG_MENU_ARCHIVE },
    { NM_ITEM,  (STRPTR)"Next folder", (STRPTR)".", 0, 0,
      (APTR)TG_MENU_FOLDER_NEXT },
    { NM_ITEM,  (STRPTR)"Previous folder", (STRPTR)",", 0, 0,
      (APTR)TG_MENU_FOLDER_PREV },
    { NM_ITEM,  (STRPTR)"Contacts...", 0, 0, 0,
      (APTR)TG_MENU_CONTACTS },
    { NM_ITEM,  (STRPTR)"New topic...", 0, 0, 0,
      (APTR)TG_MENU_TOPIC_NEW },
    { NM_ITEM,  NM_BARLABEL, 0, 0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Send file...", (STRPTR)"F", 0, 0,
      (APTR)TG_MENU_SENDFILE },
    { NM_ITEM,  (STRPTR)"Send photo...", (STRPTR)"P", 0, 0,
      (APTR)TG_MENU_SENDPHOTO },
    { NM_ITEM,  (STRPTR)"Create poll...", 0, 0, 0,
      (APTR)TG_MENU_POLL },
    { NM_ITEM,  (STRPTR)"Insert emoji...", (STRPTR)"E", 0, 0,
      (APTR)TG_MENU_EMOJI },
    { NM_END,   0, 0, 0, 0, 0 }
};

/* The menu in the user's language (tg_locale.h): each English label of the
   table above takes its catalog text, once, before the strip is made; the
   shortcuts stay the same in every language. */
static void tg_gui_window_localize_menu(void)
{
    static const struct {
        const char *english;
        long id;
    } labels[] = {
        { MSG_MENU_ICONIFY_STR, MSG_MENU_ICONIFY },
        { MSG_MENU_SETTINGS_STR, MSG_MENU_SETTINGS },
        { MSG_MENU_ABOUT_STR, MSG_MENU_ABOUT },
        { MSG_MENU_HELP_STR, MSG_MENU_HELP },
        { MSG_MENU_SUPPORT_STR, MSG_MENU_SUPPORT },
        { MSG_MENU_PROFILE_STR, MSG_MENU_PROFILE },
        { MSG_MENU_DEVICES_STR, MSG_MENU_DEVICES },
        { MSG_MENU_LOGOUT_STR, MSG_MENU_LOGOUT },
        { MSG_MENU_QUIT_STR, MSG_MENU_QUIT },
        { MSG_MENU_EDIT_STR, MSG_MENU_EDIT },
        { MSG_MENU_CUT_STR, MSG_MENU_CUT },
        { MSG_MENU_COPY_STR, MSG_MENU_COPY },
        { MSG_MENU_PASTE_STR, MSG_MENU_PASTE },
        { MSG_MENU_FINDCHAT_STR, MSG_MENU_FINDCHAT },
        { MSG_MENU_FINDALL_STR, MSG_MENU_FINDALL },
        { MSG_MENU_CHATS_STR, MSG_MENU_CHATS },
        { MSG_MENU_REMOVE_STR, MSG_MENU_REMOVE },
        { MSG_MENU_RELOAD_STR, MSG_MENU_RELOAD },
        { MSG_MENU_ARCHIVE_STR, MSG_MENU_ARCHIVE },
        { MSG_MENU_FOLDER_NEXT_STR, MSG_MENU_FOLDER_NEXT },
        { MSG_MENU_FOLDER_PREV_STR, MSG_MENU_FOLDER_PREV },
        { MSG_MENU_CONTACTS_STR, MSG_MENU_CONTACTS },
        { MSG_MENU_TOPIC_NEW_STR, MSG_MENU_TOPIC_NEW },
        { MSG_MENU_SENDFILE_STR, MSG_MENU_SENDFILE },
        { MSG_MENU_SENDPHOTO_STR, MSG_MENU_SENDPHOTO },
        { MSG_MENU_POLL_STR, MSG_MENU_POLL },
        { MSG_MENU_EMOJI_STR, MSG_MENU_EMOJI }
    };
    static int done = 0;
    struct NewMenu *nm;
    unsigned int i;

    if (done) {
        return;
    }
    done = 1;
    for (nm = tg_gui_newmenu; nm->nm_Type != NM_END; ++nm) {
        if (nm->nm_Label == 0 || nm->nm_Label == NM_BARLABEL) {
            continue;
        }
        for (i = 0U; i < sizeof(labels) / sizeof(labels[0]); ++i) {
            if (strcmp((const char *)nm->nm_Label, labels[i].english) == 0) {
                nm->nm_Label = (STRPTR)tg_str(labels[i].id,
                                              labels[i].english);
                break;
            }
        }
    }
}

static struct MenuItem *tg_gui_menu_find_userdata(struct Menu *menu, APTR data)
{
    struct Menu *m;

    for (m = menu; m != 0; m = m->NextMenu) {
        struct MenuItem *item;

        for (item = m->FirstItem; item != 0; item = item->NextItem) {
            struct MenuItem *sub;

            if (GTMENUITEM_USERDATA(item) == data) {
                return item;
            }
            for (sub = item->SubItem; sub != 0; sub = sub->NextItem) {
                if (GTMENUITEM_USERDATA(sub) == data) {
                    return sub;
                }
            }
        }
    }
    return 0;
}

/* The emoticon switch shows its own state, usable only with emoji on. */
static void tg_gui_menu_set_emoticons(struct Menu *menu, int replace,
                                      int emoji_enabled)
{
    struct MenuItem *item;

    item = tg_gui_menu_find_userdata(menu, (APTR)TG_MENU_EMOTICONS);
    if (item == 0) {
        return;
    }
    if (replace) {
        item->Flags |= CHECKED;
    } else {
        item->Flags &= (UWORD)~CHECKED;
    }
    if (emoji_enabled) {
        item->Flags |= ITEMENABLED;
    } else {
        item->Flags &= (UWORD)~ITEMENABLED;
    }
}

static void tg_gui_menu_set_emoji(struct Menu *menu, int enabled)
{
    struct MenuItem *item;

    item = tg_gui_menu_find_userdata(menu, (APTR)TG_MENU_ENABLEEMOJI);
    if (item != 0) {
        if (enabled) {
            item->Flags |= CHECKED;
        } else {
            item->Flags &= (UWORD)~CHECKED;
        }
    }
    item = tg_gui_menu_find_userdata(menu, (APTR)TG_MENU_EMOJI);
    if (item != 0) {
        if (enabled) {
            item->Flags |= ITEMENABLED;
        } else {
            item->Flags &= (UWORD)~ITEMENABLED;
        }
    }
}

static void tg_gui_menu_set_notify(struct Menu *menu, int mode, int beep)
{
    static APTR const ids[4] = {
        (APTR)TG_MENU_NOTIFY_OFF, (APTR)TG_MENU_NOTIFY_TITLE,
        (APTR)TG_MENU_NOTIFY_POPUP, (APTR)TG_MENU_NOTIFY_TEXT
    };
    struct MenuItem *item;
    int i;

    for (i = 0; i < 4; ++i) {
        item = tg_gui_menu_find_userdata(menu, ids[i]);
        if (item != 0) {
            if (i == mode) {
                item->Flags |= CHECKED;
            } else {
                item->Flags &= (UWORD)~CHECKED;
            }
        }
    }
    item = tg_gui_menu_find_userdata(menu, (APTR)TG_MENU_NOTIFY_BEEP);
    if (item != 0) {
        if (beep) {
            item->Flags |= CHECKED;
        } else {
            item->Flags &= (UWORD)~CHECKED;
        }
    }
}

static void tg_gui_menu_set_photo_dither(struct Menu *menu, int dither)
{
    static APTR const ids[3] = {
        (APTR)TG_MENU_DITHER_FULL, (APTR)TG_MENU_DITHER_LIGHT,
        (APTR)TG_MENU_DITHER_OFF
    };
    int selected;
    int i;

    selected = dither == TG_GUI_PHOTO_DITHER_LIGHT ? 1 :
               dither == TG_GUI_PHOTO_DITHER_OFF ? 2 : 0;
    for (i = 0; i < 3; ++i) {
        struct MenuItem *item;

        item = tg_gui_menu_find_userdata(menu, ids[i]);
        if (item != 0) {
            if (i == selected) {
                item->Flags |= CHECKED;
            } else {
                item->Flags &= (UWORD)~CHECKED;
            }
        }
    }
}

static void tg_gui_menu_set_photo_cache_limit(struct Menu *menu,
                                               unsigned long limit_mb)
{
    static APTR const ids[4] = {
        (APTR)TG_MENU_CACHE_10, (APTR)TG_MENU_CACHE_50,
        (APTR)TG_MENU_CACHE_200, (APTR)TG_MENU_CACHE_UNLIMITED
    };
    int selected;
    int i;

    selected = limit_mb == 10UL ? 0 : limit_mb == 200UL ? 2 :
               limit_mb == TG_GUI_PHOTO_CACHE_UNLIMITED_MB ? 3 : 1;
    for (i = 0; i < 4; ++i) {
        struct MenuItem *item;

        item = tg_gui_menu_find_userdata(menu, ids[i]);
        if (item != 0) {
            if (i == selected) {
                item->Flags |= CHECKED;
            } else {
                item->Flags &= (UWORD)~CHECKED;
            }
        }
    }
}

/* The top of About, the same in every language; the rest is the catalog's
   MSG_ABOUT_BODY. */
#define TG_GUI_ABOUT_HEAD \
    TG_APP_TITLE "\n" TG_VERSION_CHANNEL " " TG_VERSION \
    "  (built " __DATE__ ")\n\n"

#define TG_GUI_SUPPORT_URL "https://www.patreon.com/c/kaffeine1"
#define TG_GUI_SUPPORT_KOFI_URL "https://ko-fi.com/kaffeine1"

/* A catalog text printed with up to three strings (a text with fewer
   conversions ignores the rest). One too long for dst falls back to the
   built-in English text, which fits wherever it is used. */
static const char *tg_gui_window_format3(char *dst, size_t size,
                                         const char *fmt,
                                         const char *builtin,
                                         const char *a, const char *b,
                                         const char *c)
{
    size_t need = strlen(a) + strlen(b) + strlen(c) + 1U;

    if (strlen(fmt) + need > size) {
        fmt = builtin;
    }
    if (strlen(fmt) + need > size) {
        dst[0] = '\0';
        return dst;
    }
    sprintf(dst, fmt, a, b, c);
    return dst;
}

/* EasyRequest reads es_TextFormat and es_GadgetFormat as formats of its
   own: the text of a requester goes in with each % doubled, so that a name
   or a translation with a % in it shows as written. */
static const char *tg_gui_window_req_text(char *dst, size_t size,
                                          const char *src)
{
    size_t n = 0U;

    while (*src != '\0' && n + 2U < size) {
        if (*src == '%') {
            dst[n++] = '%';
        }
        dst[n++] = *src++;
    }
    dst[n] = '\0';
    return dst;
}

/* Every requester's texts are final text, not formats: what was printed
   into them (a name, a version, a translation) may hold a %. The copies
   live until the next requester, which is after this one has closed. */
static void tg_gui_amiga_req_final(struct EasyStruct *es)
{
    static char text[4096];
    static char gadgets[512];

    if (es->es_TextFormat != 0 &&
        (const char *)es->es_TextFormat != text) {
        es->es_TextFormat = (APTR)tg_gui_window_req_text(
            text, sizeof(text), (const char *)es->es_TextFormat);
    }
    if (es->es_GadgetFormat != 0 &&
        (const char *)es->es_GadgetFormat != gadgets) {
        es->es_GadgetFormat = (APTR)tg_gui_window_req_text(
            gadgets, sizeof(gadgets), (const char *)es->es_GadgetFormat);
    }
}

/* EasyRequest runs its OWN modal input loop and never answers our
   IDCMP_MENUVERIFY handshake, so a right-click while it is up would stall every
   app's menus on the whole screen (RKRM: drop the verify bits around a
   requester). Bracket the call with ModifyIDCMP and restore the original flags
   after. */
static LONG tg_gui_amiga_easyreq_args(struct Window *win, struct EasyStruct *es)
{
    ULONG saved = win->IDCMPFlags;
    LONG result;

    tg_gui_amiga_req_final(es);

    if ((saved & IDCMP_MENUVERIFY) != 0UL) {
        ModifyIDCMP(win, saved & ~(ULONG)IDCMP_MENUVERIFY);
    }
    TG_GUI_PHASE("requester");
    result = EasyRequestArgs(win, es, 0, 0);
    if ((saved & IDCMP_MENUVERIFY) != 0UL) {
        ModifyIDCMP(win, saved);
    }
    return result;
}

/* EasyRequestArgs does not map ESC to its rightmost gadget. This small
   requester loop preserves the standard gadget return values while making
   raw ESC an explicit zero (Cancel) on every Intuition-compatible target. */
static LONG tg_gui_amiga_easyreq_cancel_args(struct Window *win,
                                             struct EasyStruct *es)
{
    ULONG saved;
    struct Window *requester;
    LONG result;

    tg_gui_amiga_req_final(es);

    saved = win->IDCMPFlags;
    if ((saved & IDCMP_MENUVERIFY) != 0UL) {
        ModifyIDCMP(win, saved & ~(ULONG)IDCMP_MENUVERIFY);
    }
    TG_GUI_PHASE("requester");
    requester = BuildEasyRequestArgs(win, es, IDCMP_RAWKEY, 0);
    result = requester == (struct Window *)1 ? 1L : 0L;
    if (requester != 0 && requester != (struct Window *)1) {
        /* SysReqHandler owns the gadget mapping. Reading it ourselves (from
           the gadget id, then from the button geometry) sent MorphOS photos
           out as files: only the system knows how ITS requester gadgets are
           laid out and numbered. The documented return is the classic
           1,2,...,N left to right with the rightmost 0 -- exactly what the
           callers expect. -1 means our IDCMP_RAWKEY arrived without
           satisfying the requester: a key press, ESC among them, so it
           cancels (the sole reason this loop exists instead of a plain
           EasyRequestArgs). */
        ULONG idcmp;

        for (;;) {
            idcmp = IDCMP_RAWKEY;
            result = SysReqHandler(requester, &idcmp, TRUE);
            if (result >= 0L) {
                break;
            }
            if (result == -1L) {
                result = 0L; /* keystroke -> cancel */
                break;
            }
            /* -2: input that did not satisfy the requester; keep waiting. */
        }
        if (tg_gui_log_is_enabled()) {
            char line[48];

            sprintf(line, "req: result %ld", (long)result);
            tg_gui_log(line);
        }
    }
    FreeSysRequest(requester);
    if ((saved & IDCMP_MENUVERIFY) != 0UL) {
        ModifyIDCMP(win, saved);
    }
    return result;
}

/* Shows a one-button info requester (About / Help); the text is shown as
   written (tg_gui_amiga_req_final). */
static void tg_gui_amiga_easyreq(struct Window *win, const char *title,
                                 const char *body)
{
    struct EasyStruct es;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)title;
    es.es_TextFormat = (STRPTR)body;
    es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_OK);
    (void)tg_gui_amiga_easyreq_args(win, &es);
}

/* About, with one more line on top when the update notice knows of a
   version newer than this one. */
/* 1 = the user chose Update in it (the caller offers the update). */
static int tg_gui_window_about(struct Window *win)
{
    static char text[2048];
    const char *newer = tg_gui_session_update_newer();
    int offer = newer[0] != '\0' && tg_gui_session_update_can_install();
    struct EasyStruct es;
    size_t n;

    text[0] = '\0';
    if (newer[0] != '\0') {
        tg_locale_format(text, sizeof(text),
                         offer ? TG_STR(MSG_ABOUT_NEWER_UPDATE)
                               : TG_STR(MSG_ABOUT_NEWER_GET),
                         newer, TG_VERSION);
    }
    n = strlen(text);
    tg_gui_window_copy(text + n, sizeof(text) - n, TG_GUI_ABOUT_HEAD);
    n = strlen(text);
    tg_gui_window_copy(text + n, sizeof(text) - n, TG_STR(MSG_ABOUT_BODY));
    if (!offer) {
        tg_gui_amiga_easyreq(win, TG_STR(MSG_ABOUT_TITLE), text);
        return 0;
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_ABOUT_TITLE);
    es.es_TextFormat = (APTR)text;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_UPDATE_OK);
    return tg_gui_amiga_easyreq_args(win, &es) == 1L;
}

/* The menu's "Support development...": the chosen link (Patreon or Ko-fi)
   opens the way a link in a message does, or lands on the clipboard when no
   OpenURL/URLOpen is there. Only on request, never at start-up. */
static void tg_gui_window_support(tg_gui_state *state, struct Window *win)
{
    struct EasyStruct es;
    const char *url;
    LONG choice;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)TG_STR(MSG_RQ_SUPPORT_DEVELOPMENT);
    es.es_TextFormat = (STRPTR)TG_STR(MSG_SUPPORT_TEXT);
    es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_PATREON_KO_FI_CLOSE);
    choice = tg_gui_amiga_easyreq_cancel_args(win, &es);
    if (choice == 1L) {
        url = TG_GUI_SUPPORT_URL;
    } else if (choice == 2L) {
        url = TG_GUI_SUPPORT_KOFI_URL;
    } else {
        return;
    }
    if (tg_platform_open_url(url) == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPENING_URL_IN_THE_BROWSER));
    } else if (tg_gui_clip_write_text(url)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_URL_COPIED_NO_OPENURL_COMMAND));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_OPEN_THE_URL));
    }
}

/* Two-button confirm for removing a chat. Returns 1 = Remove, 0 = Cancel. The
   chat name is baked into the body with any '%' dropped, so EasyRequest (which
   treats es_TextFormat as a printf format) never reads phantom args -- safer than
   passing the name as a pointer arg, which would also be size-fragile on 64-bit
   AROS. */
static int tg_gui_amiga_confirm_remove(struct Window *win, const char *name)
{
    struct EasyStruct es;
    char shown[3 * TG_GUI_NAME_MAX]; /* an emoticon outgrows its pair */
    char body[sizeof(shown) + 80];
    const char *pre = TG_STR(MSG_W_REMOVE_THIS_CHAT_FROM_THE);
    const char *post = TG_STR(MSG_W_RE_ADD_IT_LATER_VIA);
    const char *p;
    int n;

    n = 0;
    for (p = pre; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
        body[n++] = *p;
    }
    if (name != 0) {
        tg_gui_emoji_expand_pairs(shown, sizeof(shown), name);
        for (p = shown; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
            if (*p != '%') {
                body[n++] = *p;
            }
        }
    }
    for (p = post; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
        body[n++] = *p;
    }
    body[n] = '\0';

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)TG_STR(MSG_RQ_REMOVE_CHAT);
    es.es_TextFormat = (STRPTR)body;
    es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_REMOVE_CANCEL);
    return (int)tg_gui_amiga_easyreq_args(win, &es);
}

/* Asks before a chat leaves the account on Telegram, which no other device
   brings back. kind: 0 a private chat (its history is deleted), 1 a basic
   group, 2 a channel or a supergroup. 0 = cancelled, 1 = go ahead; for a
   private chat 1 = for the other person too, 2 = for this account only. */
static int tg_gui_amiga_confirm_leave(struct Window *win, const char *name,
                                      int kind)
{
    struct EasyStruct es;
    char shown[3 * TG_GUI_NAME_MAX]; /* an emoticon outgrows its pair */
    char body[sizeof(shown) + 240];
    char who[24];
    char gadgets[64];
    const char *pre;
    const char *post;
    const char *p;
    int n;

    if (kind == 0) {
        pre = TG_STR(MSG_W_DELETE_THIS_CHAT_ON_TELEGRAM);
        post = TG_STR(MSG_W_ITS_MESSAGES_ARE_DELETED_ON);
    } else if (kind == 1) {
        pre = TG_STR(MSG_W_LEAVE_THIS_GROUP);
        post = TG_STR(MSG_W_YOU_LEAVE_IT_ON_TELEGRAM);
    } else {
        pre = TG_STR(MSG_W_LEAVE_THIS_GROUP_OR_CHANNEL);
        post = TG_STR(MSG_W_YOU_LEAVE_IT_ON_TELEGRAM_2);
    }
    n = 0;
    for (p = pre; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
        body[n++] = *p;
    }
    if (name != 0) {
        tg_gui_emoji_expand_pairs(shown, sizeof(shown), name);
        for (p = shown; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
            if (*p != '%') {
                body[n++] = *p;
            }
        }
    }
    for (p = post; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
        body[n++] = *p;
    }
    body[n] = '\0';

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)(kind == 0 ? TG_STR(MSG_RQ_DELETE_CHAT) : TG_STR(MSG_RQ_LEAVE));
    es.es_TextFormat = (STRPTR)body;
    if (kind == 0) {
        /* The first button deletes for both, the second here only. */
        tg_gui_requester_name(who, sizeof(who), name);
        tg_locale_format(gadgets, sizeof(gadgets), TG_STR(MSG_ST_FOR_ME_AND_S_FOR), who);
        es.es_GadgetFormat = (APTR)gadgets;
    } else {
        es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_LEAVE_CANCEL);
    }
    return (int)tg_gui_amiga_easyreq_args(win, &es);
}

/* Asks before a person is blocked on Telegram; with `already` set, says
   that they are blocked already and offers to unblock them. 1 = go ahead,
   0 = cancelled. The name is baked into the body, as for Remove chat. */
static int tg_gui_amiga_confirm_block(struct Window *win, const char *name,
                                      int already)
{
    struct EasyStruct es;
    char shown[3 * TG_GUI_NAME_MAX]; /* an emoticon outgrows its pair */
    char body[sizeof(shown) + 240];
    const char *pre = already ? TG_STR(MSG_W_ALREADY_BLOCKED)
                              : TG_STR(MSG_W_BLOCK_THIS_PERSON);
    const char *post = already ? TG_STR(MSG_W_UNBLOCK_THEM)
                               : TG_STR(MSG_W_BLOCKED_CANNOT_WRITE);
    const char *p;
    int n;

    n = 0;
    for (p = pre; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
        body[n++] = *p;
    }
    if (name != 0) {
        tg_gui_emoji_expand_pairs(shown, sizeof(shown), name);
        for (p = shown; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
            if (*p != '%') {
                body[n++] = *p;
            }
        }
    }
    for (p = post; *p != '\0' && n < (int)sizeof(body) - 1; ++p) {
        body[n++] = *p;
    }
    body[n] = '\0';

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_BLOCK);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)(already ? TG_STR(MSG_RQ_UNBLOCK_CANCEL)
                                        : TG_STR(MSG_RQ_BLOCK_CANCEL));
    return (int)tg_gui_amiga_easyreq_args(win, &es) == 1;
}

/* One-line confirm before deleting a message for everyone. 1 = Delete. */
/* own_chat: Saved Messages, where there is no "everyone" to speak of. */
static int tg_gui_amiga_confirm_delete(struct Window *win, int own_chat)
{
    struct EasyStruct es;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)TG_STR(MSG_RQ_DELETE_MESSAGE);
    es.es_TextFormat = own_chat
        ? (STRPTR)TG_STR(MSG_RQ_DELETE_THIS_MESSAGE)
        : (STRPTR)TG_STR(MSG_RQ_DELETE_THIS_MESSAGE_FOR_EVERYONE);
    es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_DELETE_CANCEL);
    return (int)tg_gui_amiga_easyreq_args(win, &es);
}

/* A question with the choice a chat with one person allows: the first
   button acts for both sides, the second for this account alone.
   1 = for both, 0 = for me only, -1 = cancelled. */
static int tg_gui_amiga_ask_both_sides(struct Window *win, const char *title,
                                       const char *body, const char *name)
{
    struct EasyStruct es;
    char who[24];
    char gadgets[64];
    LONG choice;

    tg_gui_requester_name(who, sizeof(who), name);
    tg_locale_format(gadgets, sizeof(gadgets), TG_STR(MSG_ST_FOR_ME_AND_S_FOR), who);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)title;
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)gadgets;
    choice = tg_gui_amiga_easyreq_args(win, &es);
    return choice == 1 ? 1 : (choice == 2 ? 0 : -1);
}

/* 1 when the open chat is a chat with one person (not a group, not a
   channel, not Saved Messages), and then *name is that person's. */
static int tg_gui_window_chat_is_private(const tg_gui_state *state,
                                         const char **name)
{
    const tg_gui_chat *row = tg_gui_open_chat_row(state);

    if (row == 0 || row->is_group || row->index == TG_GUI_SAVED_PEER_INDEX) {
        return 0;
    }
    if (name != 0) {
        *name = row->name;
    }
    return 1;
}

/* Save requesters never replace an existing photo without an explicit yes. */
static int tg_gui_amiga_confirm_photo_overwrite(struct Window *win)
{
    struct EasyStruct es;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)TG_STR(MSG_RQ_REPLACE_PHOTO);
    es.es_TextFormat = (STRPTR)TG_STR(MSG_RQ_THAT_FILE_ALREADY_EXISTS_REPLACE);
    es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_REPLACE_CANCEL);
    return (int)tg_gui_amiga_easyreq_cancel_args(win, &es);
}

/* Cache clear is destructive only for reproducible thumbnails/canonical files;
   ESC maps to No through the same requester loop used by JPEG drop choices. */
static int tg_gui_amiga_confirm_clear_photo_cache(struct Window *win)
{
    struct EasyStruct es;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)TG_STR(MSG_RQ_CLEAR_PHOTO_CACHE);
    es.es_TextFormat =
        (STRPTR)TG_STR(MSG_RQ_DELETE_DOWNLOADED_PHOTOS_AVATARS_ARE);
    es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_YES_NO);
    return (int)tg_gui_amiga_easyreq_cancel_args(win, &es);
}

/* Send-photo dialog (0.0.91 field feedback): the composer-as-caption
   question was invisible until you knew the trick. This mirrors the desktop
   client instead: one small window with the photo's preview, a caption line
   prefilled with the composer draft (the desktop moves the draft into its
   media box the same way), and Photo / File / Cancel as explicit actions.
   Preview pixels need a validated RGB target (the same check the photo
   pipeline uses); anywhere else the box shows the file's name, dimensions
   and size instead, which still beats a bare Yes/No requester. Modal by
   design, exactly like the ASL requester that preceded it in the flow.
   Returns 0 cancel, 1 send as photo, 2 send as file; fills caption. */

typedef struct tg_gui_sendphoto_ui {
    struct Window *win;
    tg_gui_amiga_ctx *main_ctx;
    const char *name;          /* bare filename for the info line */
    unsigned long bytes;       /* file size for the info line */
    char *caption;
    unsigned long caption_size;
    unsigned long caption_len;
    int iw, ih;                /* window inner size */
    int cap_y;                 /* caption box top (inner coords) */
    int btn_y;                 /* buttons row top */
    int btn_x[3], btn_w[3];    /* Photo / File / Cancel boxes */
    int cursor_on;
    int tick_count;            /* caret cadence: toggle every 5 ticks, like
                                  the composer and the search box */
    int many;                  /* several photos picked together: the
                                  actions are Album / Files / Cancel */
    /* The same box asking for a line of text (a topic's name): the info
       line, the box's label and the buttons, when set. */
    const char *info;          /* instead of the file's name and size */
    const char *field;         /* "Caption:" when 0 */
    const char *btn_label[3];  /* the photo's buttons when [0] is 0 */
    int buttons;               /* 2 or 3 (3 when 0); the last is Cancel */
} tg_gui_sendphoto_ui;


static void tg_gui_sendphoto_text(tg_gui_sendphoto_ui *ui, int pen, int x,
                                  int baseline, const char *text,
                                  unsigned long len)
{
    struct RastPort *rp = ui->win->RPort;

    SetAPen(rp, ui->main_ctx->pens[pen]);
    SetBPen(rp, ui->main_ctx->pens[TG_GUI_PEN_WINDOW]);
    SetDrMd(rp, JAM1);
    Move(rp, ui->win->BorderLeft + x, ui->win->BorderTop + baseline);
    if (ui->main_ctx->bitmap_text_compat) {
        tg_gui_amiga_blt_text(rp, ui->win->BorderLeft + x,
                              ui->win->BorderTop + baseline, text, len);
    } else {
        Text(rp, (STRPTR)text, (UWORD)len);
    }
}

/* The caption, caret and button hit boxes must use the same font strike as
   the compatible painter. AfA's native text path can freeze this dialog
   too, even before the first upload part is sent. */
static int tg_gui_sendphoto_text_width(tg_gui_sendphoto_ui *ui,
                                       const char *text, unsigned long len)
{
    if (ui->main_ctx->bitmap_text_compat) {
        return tg_gui_amiga_bitmap_text_width(ui->win->RPort, text, len);
    }
    return (int)TextLength(ui->win->RPort, (STRPTR)text, (UWORD)len);
}

static void tg_gui_sendphoto_box(tg_gui_sendphoto_ui *ui, int pen, int x,
                                 int y, int w, int h)
{
    struct RastPort *rp = ui->win->RPort;

    SetAPen(rp, ui->main_ctx->pens[pen]);
    RectFill(rp, ui->win->BorderLeft + x, ui->win->BorderTop + y,
             ui->win->BorderLeft + x + w - 1, ui->win->BorderTop + y + h - 1);
}

/* The caption row: box, the tail of the text that fits, the caret. */
static void tg_gui_sendphoto_caption_row(tg_gui_sendphoto_ui *ui)
{
    struct RastPort *rp = ui->win->RPort;
    int lh = ui->main_ctx->line_h;
    int box_w = ui->iw - 16;
    unsigned long start;
    int ascent;

    tg_gui_sendphoto_box(ui, TG_GUI_PEN_SURFACE, 8, ui->cap_y, box_w, lh + 6);
    start = 0UL;
    while (start < ui->caption_len &&
           tg_gui_sendphoto_text_width(ui, ui->caption + start,
                                       ui->caption_len - start) > box_w - 14) {
        ++start; /* keep the END visible while typing */
    }
    ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    if (ui->caption_len > start) {
        tg_gui_sendphoto_text(ui, TG_GUI_PEN_TEXT, 12,
                              ui->cap_y + 3 + ascent, ui->caption + start,
                              ui->caption_len - start);
    }
    if (ui->cursor_on) {
        int cx = 12 + tg_gui_sendphoto_text_width(
                          ui, ui->caption + start, ui->caption_len - start) + 1;

        tg_gui_sendphoto_box(ui, TG_GUI_PEN_TEXT, cx, ui->cap_y + 3, 2, lh);
    }
}

static void tg_gui_sendphoto_paint(tg_gui_sendphoto_ui *ui)
{
    struct RastPort *rp = ui->win->RPort;
    int lh = ui->main_ctx->line_h;
    static const char *labels[3];
    int nb = ui->buttons == 2 ? 2 : 3;
    int i;

    labels[0] = ui->many ? TG_STR(MSG_W_BTN_ALBUM) : TG_STR(MSG_W_BTN_PHOTO);
    labels[1] = ui->many ? TG_STR(MSG_W_BTN_FILES) : TG_STR(MSG_W_BTN_FILE);
    labels[2] = TG_STR(MSG_W_CANCEL);
    if (ui->btn_label[0] != 0) {
        for (i = 0; i < nb; ++i) {
            labels[i] = ui->btn_label[i];
        }
    }
    tg_gui_sendphoto_box(ui, TG_GUI_PEN_WINDOW, 0, 0, ui->iw, ui->ih);
    /* One info line: which file, how big. The pixel preview comes back once
       the decode path can feed it properly (see ROADMAP: send-photo dialog
       preview); a wrong picture was worse than none. */
    if (ui->info != 0) {
        tg_gui_sendphoto_text(ui, TG_GUI_PEN_TEXT, 8, 8 + lh, ui->info,
                              (unsigned long)strlen(ui->info));
    } else {
        char info[96];
        unsigned long nlen = (unsigned long)strlen(ui->name);

        if (nlen > 34UL) {
            nlen = 34UL;
        }
        memcpy(info, ui->name, nlen);
        sprintf(info + nlen, " (%lu KB)", (ui->bytes + 512UL) / 1024UL);
        tg_gui_sendphoto_text(ui, TG_GUI_PEN_TEXT, 8, 8 + lh,
                              info, (unsigned long)strlen(info));
    }
    {
        const char *field = ui->field != 0 ? ui->field : "Caption:";

        tg_gui_sendphoto_text(ui, TG_GUI_PEN_TEXT_DIM, 8, ui->cap_y - 4,
                              field, (unsigned long)strlen(field));
    }
    tg_gui_sendphoto_caption_row(ui);
    /* Buttons, right-aligned: [Photo] [File] [Cancel]. */
    {
        int x = ui->iw - 8;

        for (i = nb - 1; i >= 0; --i) {
            int tw = tg_gui_sendphoto_text_width(
                ui, labels[i], (unsigned long)strlen(labels[i]));

            ui->btn_w[i] = tw + 16;
            x -= ui->btn_w[i];
            ui->btn_x[i] = x;
            x -= 6;
        }
        for (i = 0; i < nb; ++i) {
            int fill = (i == 0) ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_SURFACE;
            int ink = (i == 0) ? TG_GUI_PEN_ACCENT_TEXT : TG_GUI_PEN_TEXT;
            int tw = ui->btn_w[i] - 16;
            int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline
                                         : lh - 2;

            tg_gui_sendphoto_box(ui, fill, ui->btn_x[i], ui->btn_y,
                                 ui->btn_w[i], lh + 8);
            tg_gui_sendphoto_text(ui, ink, ui->btn_x[i] + 8 +
                                   ((ui->btn_w[i] - 16 - tw) / 2),
                                  ui->btn_y + 4 + ascent, labels[i],
                                  (unsigned long)strlen(labels[i]));
        }
    }
}

/* The box of the photo dialog, opened over the window, until a button,
   Return (1), Esc or the close gadget (0): the first button answers 1, the
   second (of three) 2. ui holds what it shows and the text being typed. */
static int tg_gui_window_box_dialog(tg_gui_sendphoto_ui *ui,
                                    tg_gui_amiga_ctx *main_ctx,
                                    struct Window *parent, const char *title)
{
    struct TagItem tags[16];
    struct Screen *screen;
    int lh;
    int i;
    int nb = ui->buttons == 2 ? 2 : 3;
    int result = 0;
    int done = 0;

    lh = main_ctx->line_h;
    screen = parent->WScreen;
    ui->iw = 300;
    /* wide enough for the line above the field (drawn at x 8 in the
       window's font): "Latitude, longitude in degrees (...)" did not fit */
    if (ui->info != 0 && ui->info[0] != '\0' && main_ctx->rport != 0 &&
        main_ctx->rport->Font != 0) {
        unsigned long n = (unsigned long)strlen(ui->info);
        int w = main_ctx->bitmap_text_compat
                    ? tg_gui_amiga_bitmap_text_width(main_ctx->rport,
                                                     ui->info, n)
                    : (int)TextLength(main_ctx->rport, (STRPTR)ui->info,
                                      (UWORD)n);

        if (w + 16 > ui->iw) {
            ui->iw = w + 16;
        }
    }
    if (screen != 0 && ui->iw > (int)screen->Width - 60) {
        ui->iw = (int)screen->Width - 60;
    }
    ui->cap_y = 8 + lh + 6 + lh + 2;
    ui->btn_y = ui->cap_y + lh + 6 + 10;
    ui->ih = ui->btn_y + lh + 8 + 8;
    {
        int bor_l = (screen != 0) ? (int)screen->WBorLeft
                                  : (int)parent->BorderLeft;
        int bor_r = (screen != 0) ? (int)screen->WBorRight
                                  : (int)parent->BorderRight;
        int bor_t = (screen != 0)
            ? (int)screen->WBorTop +
              ((screen->Font != 0) ? (int)screen->Font->ta_YSize + 1 : 11)
            : (int)parent->BorderTop;
        int bor_b = (screen != 0) ? (int)screen->WBorBottom
                                  : (int)parent->BorderBottom;
        int est_w = ui->iw + bor_l + bor_r;
        int est_h = ui->ih + bor_t + bor_b;
        int init_l = (int)parent->LeftEdge + (((int)parent->Width - est_w) / 2);
        int init_t = (int)parent->TopEdge + (((int)parent->Height - est_h) / 2);

        if (screen != 0) {
            if (init_l + est_w > (int)screen->Width) {
                init_l = (int)screen->Width - est_w;
            }
            if (init_t + est_h > (int)screen->Height) {
                init_t = (int)screen->Height - est_h;
            }
        }
        if (init_l < 0) {
            init_l = 0;
        }
        if (init_t < 0) {
            init_t = 0;
        }
        i = 0;
        tags[i].ti_Tag = WA_Title;
        tags[i++].ti_Data = TG_GUI_TAG(title);
        tags[i].ti_Tag = WA_InnerWidth;
        tags[i++].ti_Data = (ULONG)ui->iw;
        tags[i].ti_Tag = WA_InnerHeight;
        tags[i++].ti_Data = (ULONG)ui->ih;
        tags[i].ti_Tag = WA_Left;
        tags[i++].ti_Data = (ULONG)init_l;
        tags[i].ti_Tag = WA_Top;
        tags[i++].ti_Data = (ULONG)init_t;
        tags[i].ti_Tag = WA_DragBar;
        tags[i++].ti_Data = TRUE;
        tags[i].ti_Tag = WA_DepthGadget;
        tags[i++].ti_Data = TRUE;
        tags[i].ti_Tag = WA_CloseGadget;
        tags[i++].ti_Data = TRUE;
        tags[i].ti_Tag = WA_Activate;
        tags[i++].ti_Data = FALSE;
        tags[i].ti_Tag = WA_SmartRefresh;
        tags[i++].ti_Data = TRUE;
        tags[i].ti_Tag = WA_AutoAdjust;
        tags[i++].ti_Data = TRUE;
        tags[i].ti_Tag = WA_IDCMP;
        tags[i++].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY |
                            IDCMP_MOUSEBUTTONS | IDCMP_REFRESHWINDOW |
                            IDCMP_INTUITICKS;
        tags[i].ti_Tag = WA_CustomScreen;
        tags[i++].ti_Data = TG_GUI_TAG(screen);
        tags[i].ti_Tag = TAG_END;
        tags[i++].ti_Data = 0;
    }
    ui->win = OpenWindowTagList(0, tags);
    if (ui->win == 0) {
        return 0;
    }
    if (main_ctx->rport != 0 && main_ctx->rport->Font != 0) {
        SetFont(ui->win->RPort, main_ctx->rport->Font);
    }
    /* Fine-adjust only if the dialog's border metrics differed from screen's. */
    {
        struct Screen *scr = ui->win->WScreen;
        int nl = (int)parent->LeftEdge +
                 (((int)parent->Width - (int)ui->win->Width) / 2);
        int nt = (int)parent->TopEdge +
                 (((int)parent->Height - (int)ui->win->Height) / 2);

        if (scr != 0) {
            if (nl + (int)ui->win->Width > (int)scr->Width) {
                nl = (int)scr->Width - (int)ui->win->Width;
            }
            if (nt + (int)ui->win->Height > (int)scr->Height) {
                nt = (int)scr->Height - (int)ui->win->Height;
            }
        }
        if (nl < 0) {
            nl = 0;
        }
        if (nt < 0) {
            nt = 0;
        }
        if (nl != (int)ui->win->LeftEdge || nt != (int)ui->win->TopEdge) {
            MoveWindow(ui->win, (WORD)(nl - (int)ui->win->LeftEdge),
                       (WORD)(nt - (int)ui->win->TopEdge));
        }
    }
    if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
        LockLayerRom(ui->win->RPort->Layer);
    }
    tg_gui_sendphoto_paint(ui);
    if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
        UnlockLayerRom(ui->win->RPort->Layer);
    }
    ActivateWindow(ui->win);
    while (!done) {
        struct IntuiMessage *msg;

        TG_GUI_PHASE("dialog wait");
        Wait(1UL << ui->win->UserPort->mp_SigBit);
        while ((msg = (struct IntuiMessage *)GetMsg(ui->win->UserPort)) != 0) {
            ULONG cls = msg->Class;
            UWORD code = msg->Code;
            WORD mx = msg->MouseX;
            WORD my = msg->MouseY;

            ReplyMsg((struct Message *)msg);
            if (cls == IDCMP_CLOSEWINDOW) {
                result = 0;
                done = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                BeginRefresh(ui->win);
                tg_gui_sendphoto_paint(ui);
                EndRefresh(ui->win, TRUE);
            } else if (cls == IDCMP_INTUITICKS) {
                /* Same cadence as the composer and the search box: the
                   ticks come ~10 a second, the caret flips every fifth. */
                if (++ui->tick_count >= 5) {
                    ui->tick_count = 0;
                    ui->cursor_on = !ui->cursor_on;
                    if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
                        LockLayerRom(ui->win->RPort->Layer);
                    }
                    tg_gui_sendphoto_caption_row(ui);
                    if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
                        UnlockLayerRom(ui->win->RPort->Layer);
                    }
                }
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code == 13U) {
                    result = 1;
                    done = 1;
                } else if (code == 27U) {
                    result = 0;
                    done = 1;
                } else if (code == 8U) {
                    if (ui->caption_len > 0UL) {
                        --ui->caption_len;
                        ui->caption[ui->caption_len] = '\0';
                        ui->cursor_on = 1;
                        if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
                            LockLayerRom(ui->win->RPort->Layer);
                        }
                        tg_gui_sendphoto_caption_row(ui);
                        if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
                            UnlockLayerRom(ui->win->RPort->Layer);
                        }
                    }
                } else if (code >= 32U && code != 127U &&
                           ui->caption_len + 1UL < ui->caption_size) {
                    ui->caption[ui->caption_len++] = (char)code;
                    ui->caption[ui->caption_len] = '\0';
                    ui->cursor_on = 1;
                    if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
                        LockLayerRom(ui->win->RPort->Layer);
                    }
                    tg_gui_sendphoto_caption_row(ui);
                    if (ui->win->RPort != 0 && ui->win->RPort->Layer != 0) {
                        UnlockLayerRom(ui->win->RPort->Layer);
                    }
                }
            } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                int ix = (int)mx - (int)ui->win->BorderLeft;
                int iy = (int)my - (int)ui->win->BorderTop;

                if (iy >= ui->btn_y && iy < ui->btn_y + lh + 8) {
                    for (i = 0; i < nb; ++i) {
                        if (ix >= ui->btn_x[i] &&
                            ix < ui->btn_x[i] + ui->btn_w[i]) {
                            /* the last button is Cancel */
                            result = (i == nb - 1) ? 0 : i + 1;
                            done = 1;
                        }
                    }
                }
            }
        }
    }
    CloseWindow(ui->win);
    return result;
}

/* count > 1: several photos picked together. The info line then says how
   many and how big in all (total_bytes), and the answers mean 1 = one album,
   2 = separate files. */
static int tg_gui_window_send_photos_dialog(tg_gui_state *state,
                                            tg_gui_amiga_ctx *main_ctx,
                                            struct Window *parent,
                                            const char *path, int count,
                                            unsigned long total_bytes,
                                            char *caption,
                                            unsigned long caption_size)
{
    tg_gui_sendphoto_ui ui;
    char many_name[24];
    const char *name;
    const char *pp;
    int i;

    if (state == 0 || main_ctx == 0 || parent == 0 || path == 0 ||
        caption == 0 || caption_size < 2UL) {
        return 0;
    }
    memset(&ui, 0, sizeof(ui));
    ui.main_ctx = main_ctx;
    ui.caption = caption;
    ui.caption_size = caption_size;
    ui.cursor_on = 1;
    /* Desktop behaviour: the composer draft moves into the caption box. */
    caption[0] = '\0';
    ui.caption_len = 0UL;
    for (i = 0; state->input[i] != '\0' &&
                ui.caption_len + 1UL < caption_size; ++i) {
        caption[ui.caption_len++] = state->input[i];
    }
    caption[ui.caption_len] = '\0';
    name = path;
    for (pp = path; *pp != '\0'; ++pp) {
        if (*pp == '/' || *pp == ':') {
            name = pp + 1;
        }
    }
    ui.name = name;
    if (count > 1) {
        tg_locale_format(many_name, sizeof(many_name), TG_STR(MSG_ST_D_PHOTOS), count);
        ui.name = many_name;
        ui.many = 1;
        ui.bytes = total_bytes;
    } else
    /* Only the size is read from the file: the dialog shows name and KB
       while the pixel preview waits for a decode path that deserves it. */
    {
        FILE *f = fopen(path, "rb");

        if (f != 0) {
            long fsz;

            if (fseek(f, 0L, SEEK_END) == 0 && (fsz = ftell(f)) > 0L) {
                ui.bytes = (unsigned long)fsz;
            }
            fclose(f);
        }
    }
    return tg_gui_window_box_dialog(&ui, main_ctx, parent,
                                    count > 1 ? TG_STR(MSG_W_SEND_PHOTOS) : TG_STR(MSG_W_SEND_PHOTO));
}

static int tg_gui_window_send_photo_dialog(tg_gui_state *state,
                                           tg_gui_amiga_ctx *main_ctx,
                                           struct Window *parent,
                                           const char *path, char *caption,
                                           unsigned long caption_size)
{
    return tg_gui_window_send_photos_dialog(state, main_ctx, parent, path, 1,
                                            0UL, caption, caption_size);
}

/* The same box asking for one line of text: info is the line over the
   box, field its label, ok the first button (Cancel the other). text comes
   in with what the box starts with and goes out with what was typed.
   1 = ok (Return or the button), 0 = cancelled. */
static int tg_gui_window_text_dialog(tg_gui_amiga_ctx *main_ctx,
                                     struct Window *parent, const char *title,
                                     const char *info, const char *field,
                                     const char *ok, char *text,
                                     unsigned long text_size)
{
    tg_gui_sendphoto_ui ui;

    if (main_ctx == 0 || parent == 0 || text == 0 || text_size < 2UL) {
        return 0;
    }
    memset(&ui, 0, sizeof(ui));
    ui.main_ctx = main_ctx;
    ui.caption = text;
    ui.caption_size = text_size;
    text[text_size - 1UL] = '\0';
    ui.caption_len = (unsigned long)strlen(text);
    ui.cursor_on = 1;
    ui.name = "";
    ui.info = info != 0 ? info : "";
    ui.field = field;
    ui.btn_label[0] = ok;
    ui.btn_label[1] = TG_STR(MSG_W_CANCEL);
    ui.buttons = 2;
    return tg_gui_window_box_dialog(&ui, main_ctx, parent, title);
}

/* Dynamic right-button trap: over a chat row or real transcript bubble the
   window claims the right button (WFLG_RMBTRAP -> MENUDOWN comes
   in as a normal MOUSEBUTTONS event for OUR context menu); anywhere else the
   flag is dropped so the right button opens the standard Intuition menu bar.
   Flag poking under Forbid() is the documented classic idiom and works on
   every lane. This replaces IDCMP_MENUVERIFY, whose reply handshake blocked
   input.device system-wide whenever this task was busy in a slow network
   poll -- the "right-click freezes the whole Amiga" report. */
static void tg_gui_amiga_set_rmbtrap(struct Window *win, int on)
{
    if (win == 0) {
        return;
    }
    if (((win->Flags & WFLG_RMBTRAP) != 0UL) == (on != 0)) {
        return; /* already in the wanted state */
    }
    Forbid();
    if (on) {
        win->Flags |= WFLG_RMBTRAP;
    } else {
        win->Flags &= ~(ULONG)WFLG_RMBTRAP;
    }
    Permit();
}

/* Recompute the dynamic right-button trap from the current pointer position:
   claim it over a chat row or message bubble, release it elsewhere so the menu
   bar opens. Driven from BOTH the MOUSEMOVE and the ~10/s INTUITICKS handlers.
   The tick pass matters: the OS4 emulated mouse coalesces/drops moves, so a
   move-only update could leave the trap set after the pointer had already
   left the content, swallowing the press meant for Intuition's menu bar.
   The periodic re-check makes the trap self-heal within
   ~100 ms regardless of how moves are delivered. No-op while our own context
   menu is up (its clicks must keep reaching us). */
static void tg_gui_window_track_rmbtrap(tg_gui_state *state,
                                        const tg_gui_amiga_ctx *ctx,
                                        int mouse_x, int mouse_y)
{
    int hx;
    int hy;
    int hit;
    int over_msg;

    if (state == 0 || ctx == 0 || ctx->window == 0 ||
        state->mode != TG_GUI_MODE_CHAT || state->ctx_visible) {
        return;
    }
    hx = mouse_x - ctx->origin_x;
    hy = mouse_y - ctx->origin_y;
    if (hx < 0 || hy < 0 || hx >= ctx->inner_w || hy >= ctx->inner_h) {
        /* Pointer OUTSIDE our content: release the trap so a right-click
           out there gets Intuition's classic menu bar for this (still
           active) window. The hit test does not bound-check, so without
           this a pointer just past the edge could still map onto a bubble
           and keep the trap armed -- the menu bar then never appeared. */
        tg_gui_amiga_set_rmbtrap(ctx->window, 0);
        return;
    }
    hit = tg_gui_hit_test(state, ctx->inner_w, ctx->inner_h, ctx->line_h,
                          hx, hy);
    /* a row of the address book has its menu too, search or not */
    over_msg = !state->in_filter && !state->forward_pick_active &&
               hit >= 0 && hit < state->chat_count &&
               (!state->in_search || state->chats[hit].contact_row);
    if (hit <= TG_GUI_HIT_MESSAGE_BASE) {
        int mi = hit <= TG_GUI_HIT_PHOTO_BASE
            ? TG_GUI_HIT_PHOTO_BASE - hit
            : TG_GUI_HIT_MESSAGE_BASE - hit;

        over_msg = (mi >= 0 && mi < state->message_count &&
                    !state->messages[mi].is_system &&
                    state->messages[mi].id != 0UL);
    }
    tg_gui_amiga_set_rmbtrap(ctx->window, over_msg);
}

/* Name of the file being uploaded, shown inside the progress line so the
   feedback lasts the whole transfer. Set by both upload entry points (the
   ASL picker and a Workbench drop); cleared when the transfer ends. */
static char tg_gui_xfer_name[24];

static void tg_gui_window_set_transfer_name(const char *name)
{
    unsigned long n = 0UL;

    if (name != 0) {
        while (name[n] != '\0' && n + 1UL < sizeof(tg_gui_xfer_name)) {
            tg_gui_xfer_name[n] = name[n];
            ++n;
        }
    }
    tg_gui_xfer_name[n] = '\0';
}

/* Final status line for a finished non-blocking transfer (trc is the rc from
   tg_gui_session_transfer_end; same codes the blocking calls used). dir: 1 =
   download (`saved` holds the path on 0, the reason otherwise), 2 = upload.
   0.0.8 punto 1b: the old blocking progress hooks (and their UserPort drain)
   are gone -- the event loop itself pumps the transfer now, so input is
   handled where it always is and cancel is a real event, not a drain. */
static void tg_gui_window_transfer_finished(tg_gui_state *state,
                                            tg_gui_backend *backend,
                                            int dir, int trc,
                                            const char *saved)
{
    char line[192];
    int requested_photo;
    int photo_fallback;

    if (saved == 0) {
        saved = "";
    }
    requested_photo = dir == 2 &&
                      tg_gui_session_transfer_requested_photo();
    photo_fallback = requested_photo &&
                     tg_gui_session_transfer_photo_fallback();
    if (dir == 2) {
        if (trc == 0) {
            if (photo_fallback) {
                tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_SENT_PHOTO_WAS_OVER));
            } else if (requested_photo) {
                tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_PHOTO_SENT));
            } else {
                tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_SENT));
            }
        } else if (trc == 2) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_FILE_TOO_BIG_LU_MIB),
                    tg_gui_session_upload_limit_mib());
        } else if (trc == 3) {
            tg_gui_window_copy(line, sizeof(line), requested_photo ? TG_STR(MSG_ST_COULD_NOT_READ_THAT_PHOTO)
                                         : TG_STR(MSG_ST_COULD_NOT_READ_THAT_FILE));
        } else if (trc == 5) {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_THAT_FILE_IS_EMPTY_0));
        } else if (trc == 6) {
            tg_gui_window_copy(line, sizeof(line), requested_photo ? TG_STR(MSG_ST_PHOTO_UPLOAD_CANCELLED)
                                         : TG_STR(MSG_ST_UPLOAD_CANCELLED));
        } else if (trc == 7) {
            const char *why = tg_gui_session_last_transfer_error();

            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_NOT_SENT_AS_A_PHOTO),
                    (why != 0 && why[0] != '\0') ? why
                                                  : TG_STR(MSG_ST_NOT_A_VALID_JPEG_OR));
        } else {
            const char *why = tg_gui_session_last_transfer_error();

            if (why != 0 && why[0] != '\0') {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_UPLOAD_FAILED_100S), why);
            } else {
                tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_UPLOAD_FAILED));
            }
        }
    } else {
        if (trc == 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SAVED_TO_160S), saved);
        } else if (trc == 2) {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_IS_ON_ANOTHER_SERVER));
        } else if (trc == 3) {
            /* "RAM: is full, stopped at ... KB" when the volume ran out */
            if (saved[0] != '\0') {
                sprintf(line, "%.170s", saved);
            } else {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_COULD_NOT_WRITE_TO_28S),
                        tg_gui_session_download_dir());
            }
        } else if (trc == 6) {
            /* refused before the first byte: "Need ... KB, only ... free" */
            if (saved[0] != '\0') {
                sprintf(line, "%.170s", saved);
            } else {
                tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_NOT_ENOUGH_ROOM_FOR_THAT));
            }
        } else if (trc == 5) {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_DOWNLOAD_CANCELLED));
        } else if (trc == 4) {
            if (saved[0] != '\0') {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TRANSFER_FAILED_160S), saved);
            } else {
                tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_TRANSFER_FAILED_SERVER_ERROR));
            }
        } else {
            if (saved[0] != '\0') {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_NOT_FOUND_170S), saved);
            } else {
                tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_FILE_NOT_FOUND_OR_REFERENCE));
            }
        }
    }
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
}

/* Reuse ASL's native path joining, and reject a long name rather than save
   a truncated path that could name a different file. Cancel keeps the choice.
   `title` names what is picked: a sound, or the media player. */
static int tg_gui_window_pick_file(tg_gui_state *state, struct Window *win,
                                   const char *title, char *path,
                                   unsigned long size)
{
    struct FileRequester *req;
    char chosen[TG_NOTIFY_SOUND_MAX];
    unsigned long n;
    int selected = 0;

    AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 38L);
    if (AslBase == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_ASL_LIBRARY_V38_NOT_FOUND));
        return 0;
    }
#if defined(__amigaos4__)
    IAsl = (struct AslIFace *)GetInterface(AslBase, "main", 1L, 0);
    if (IAsl == 0) {
        CloseLibrary(AslBase);
        AslBase = 0;
        return 0;
    }
#endif
    req = (struct FileRequester *)AllocAslRequestTags(
        ASL_FileRequest, ASLFR_Window, TG_GUI_TAG(win), ASLFR_TitleText,
        TG_GUI_TAG(title), TAG_DONE);
    if (req != 0 && AslRequestTags(req, TAG_DONE) && req->fr_File != 0 &&
        req->fr_File[0] != '\0') {
        n = req->fr_Drawer != 0 ?
            (unsigned long)strlen((const char *)req->fr_Drawer) : 0UL;
        if (n < sizeof(chosen)) {
            if (n != 0UL) {
                memcpy(chosen, req->fr_Drawer, n);
            }
            chosen[n] = '\0';
            if (AddPart((STRPTR)chosen, req->fr_File, sizeof(chosen)) &&
                strlen(chosen) < size && strpbrk(chosen, "\r\n") == 0) {
                memcpy(path, chosen, strlen(chosen) + 1U);
                selected = 1;
            }
        }
        if (!selected) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_NAME_TOO_LONG_OR_INVALID));
        }
    }
    if (req != 0) {
        FreeAslRequest(req);
    }
#if defined(__amigaos4__)
    DropInterface((struct Interface *)IAsl);
    IAsl = 0;
#endif
    CloseLibrary(AslBase);
    AslBase = 0;
    return selected;
}

/* "Download drawer...": ASL drawer requester -> where downloads land from
   now on (0.0.8; a tester on a slow disk wanted them in RAM:). The choice is
   written to data/telegram-downloads.txt, so it survives the next run. */
static void tg_gui_window_pick_download_dir(tg_gui_state *state,
                                            struct Window *win,
                                            tg_gui_backend *backend)
{
    struct FileRequester *req;
    char dir[128];

    AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 38L);
    if (AslBase == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_ASL_LIBRARY_V38_NOT_FOUND));
        tg_gui_window_paint(state, backend);
        return;
    }
#if defined(__amigaos4__)
    IAsl = (struct AslIFace *)GetInterface(AslBase, "main", 1L, 0);
    if (IAsl == 0) {
        CloseLibrary(AslBase);
        AslBase = 0;
        return;
    }
#endif
    req = (struct FileRequester *)AllocAslRequestTags(
        ASL_FileRequest, ASLFR_Window, TG_GUI_TAG(win), ASLFR_TitleText,
        TG_GUI_TAG(TG_STR(MSG_W_WHERE_SHOULD_DOWNLOADS_GO)), ASLFR_DrawersOnly, TRUE,
        ASLFR_InitialDrawer,
        TG_GUI_TAG(tg_gui_session_download_dir()), TAG_DONE);
    dir[0] = '\0';
    if (req != 0 && AslRequestTags(req, TAG_DONE)) {
        unsigned long n = 0UL;
        const char *p;

        for (p = (const char *)req->fr_Drawer; p != 0 && *p != '\0' &&
             n + 1UL < sizeof(dir); ++p) {
            dir[n++] = *p;
        }
        dir[n] = '\0';
    }
    if (req != 0) {
        FreeAslRequest(req);
    }
#if defined(__amigaos4__)
    DropInterface((struct Interface *)IAsl);
    IAsl = 0;
#endif
    CloseLibrary(AslBase);
    AslBase = 0;
    if (dir[0] == '\0') {
        return; /* cancelled */
    }
    {
        int src = tg_gui_session_set_download_dir(dir);
        char line[80];

        if (src == 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_DOWNLOADS_GO_TO_30S),
                    tg_gui_session_download_dir());
        } else if (src == 2) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_DOWNLOADS_24S_THIS_RUN_ONLY),
                    tg_gui_session_download_dir());
        } else {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_THAT_DRAWER_NAME_IS_NOT));
        }
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint(state, backend);
    }
}

static int tg_gui_photo_file_exists(const char *path)
{
    FILE *file;

    if (path == 0 || path[0] == '\0') {
        return 0;
    }
    file = fopen(path, "rb");
    if (file == 0) {
        return 0;
    }
    fclose(file);
    return 1;
}

static int tg_gui_photo_cached_image(char *path, unsigned long path_size,
                                    unsigned long id_hi,
                                    unsigned long id_lo, int large_only)
{
    if (tg_gui_session_photo_cache_path(path, path_size, id_hi, id_lo, 1) ==
            0 &&
        tg_gui_photo_file_exists(path)) {
        return 1;
    }
    if (!large_only &&
        tg_gui_session_photo_cache_path(path, path_size, id_hi, id_lo, 0) ==
            0 &&
        tg_gui_photo_file_exists(path)) {
        return 1;
    }
    path[0] = '\0';
    return 0;
}

/* The cached JPEG a save of this kind can copy. The viewer's kind keeps the
   old rule, any cached copy will do unless `large_only`; the full-size kinds
   want exactly their own file. */
static int tg_gui_photo_kind_cached(char *path, unsigned long path_size,
                                    unsigned long id_hi, unsigned long id_lo,
                                    int kind, int large_only)
{
    if (kind == TG_GUI_PHOTO_KIND_LARGE) {
        return tg_gui_photo_cached_image(path, path_size, id_hi, id_lo,
                                         large_only);
    }
    if (tg_gui_session_photo_cache_path(path, path_size, id_hi, id_lo,
                                        kind) == 0 &&
        tg_gui_photo_file_exists(path)) {
        return 1;
    }
    path[0] = '\0';
    return 0;
}

/* Copy through a sibling temporary file. When replacing, keep a backup until
   the final rename succeeds so a disk error cannot destroy the old file. */
static int tg_gui_photo_copy_atomic(const char *source,
                                    const char *destination)
{
    FILE *in;
    FILE *out;
    unsigned char *buffer;
    char part[272];
    char backup[272];
    unsigned long destination_len;
    int existed;
    int moved_old;
    int failed;

    if (source == 0 || destination == 0 || source[0] == '\0' ||
        destination[0] == '\0') {
        return 1;
    }
    if (strcmp(source, destination) == 0) {
        return 0;
    }
    destination_len = (unsigned long)strlen(destination);
    if (destination_len > 255UL) {
        return 1;
    }
    sprintf(part, "%.255s.part", destination);
    sprintf(backup, "%.255s.bak", destination);
    in = fopen(source, "rb");
    if (in == 0) {
        return 1;
    }
    out = tg_file_fopen_replace(part, "wb");
    if (out == 0) {
        fclose(in);
        return 1;
    }
    buffer = (unsigned char *)malloc(8192U);
    failed = buffer == 0;
    while (!failed) {
        size_t got;

        got = fread(buffer, 1, 8192U, in);
        if (got == 0U) {
            if (ferror(in)) {
                failed = 1;
            }
            break;
        }
        if (fwrite(buffer, 1, got, out) != got) {
            failed = 1;
        }
    }
    free(buffer);
    if (fclose(in) != 0) {
        failed = 1;
    }
    if (fclose(out) != 0) {
        failed = 1;
    }
    if (failed) {
        (void)remove(part);
        return 1;
    }
    existed = tg_gui_photo_file_exists(destination);
    moved_old = 0;
    if (existed) {
        (void)remove(backup);
        if (rename(destination, backup) != 0) {
            (void)remove(part);
            return 1;
        }
        moved_old = 1;
    }
    if (rename(part, destination) != 0) {
        if (moved_old) {
            (void)rename(backup, destination);
        }
        (void)remove(part);
        return 1;
    }
    if (moved_old) {
        (void)remove(backup);
    }
    return 0;
}

/* 1 selected, 0 cancelled, -1 requester/path failure, -2 unknown format. */
static int tg_gui_photo_pick_destination(struct Window *win,
                                         unsigned long id_hi,
                                         unsigned long id_lo,
                                         const char *source,
                                         char *destination,
                                         unsigned long destination_size)
{
    struct FileRequester *req;
    char name[40];
    int selected;
    int result;

    destination[0] = '\0';
    if (tg_gui_photo_default_filename(name, sizeof(name), id_hi, id_lo,
                                      source) != 0) {
        return -2;
    }
    /* The requester opens in the download drawer, which a document download
       creates but nothing else does: before the first download a save there
       failed with "Could not save that photo". Make it here the same way,
       icon included (EEXIST is the norm). */
    (void)mkdir(tg_gui_session_download_dir(), 0777);
    tg_platform_ensure_drawer_icon(tg_gui_session_download_dir());
    AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 38L);
    if (AslBase == 0) {
        return -1;
    }
#if defined(__amigaos4__)
    IAsl = (struct AslIFace *)GetInterface(AslBase, "main", 1L, 0);
    if (IAsl == 0) {
        CloseLibrary(AslBase);
        AslBase = 0;
        return -1;
    }
#endif
    req = (struct FileRequester *)AllocAslRequestTags(
        ASL_FileRequest, ASLFR_Window, TG_GUI_TAG(win), ASLFR_TitleText,
        TG_GUI_TAG(TG_STR(MSG_W_SAVE_PHOTO_AS)), ASLFR_DoSaveMode, TRUE,
        ASLFR_InitialDrawer, TG_GUI_TAG(tg_gui_session_download_dir()),
        ASLFR_InitialFile, TG_GUI_TAG(name),
        /* List both supported formats; the suggestion follows the bytes. */
        ASLFR_DoPatterns, TRUE,
        ASLFR_InitialPattern, TG_GUI_TAG("#?.(jpg|jpeg|png)"), TAG_DONE);
    selected = req != 0 && AslRequestTags(req, TAG_DONE);
    result = 0;
    if (selected) {
        if (tg_gui_photo_build_destination(
                destination, destination_size,
                (const char *)req->fr_Drawer,
                (const char *)req->fr_File) != 0) {
            result = -1;
        } else if (tg_gui_photo_file_exists(destination) &&
                   !tg_gui_photo_save_allowed(
                       1, tg_gui_amiga_confirm_photo_overwrite(win) == 1)) {
            destination[0] = '\0';
            result = 0;
        } else {
            result = 1;
        }
    }
    if (req != 0) {
        FreeAslRequest(req);
    }
#if defined(__amigaos4__)
    DropInterface((struct Interface *)IAsl);
    IAsl = 0;
#endif
    CloseLibrary(AslBase);
    AslBase = 0;
    return result;
}

static void tg_gui_photo_save_status(tg_gui_state *state,
                                     tg_gui_backend *backend,
                                     const char *text)
{
    tg_gui_window_copy(state->status, sizeof(state->status), text);
    tg_gui_window_paint(state, backend);
}

/* The image must be present before opening ASL so an uncached PNG gets the
   same correct extension as a cached one. Copy it unchanged in either case. */
static void tg_gui_photo_save_ready(tg_gui_state *state,
                                    struct Window *win,
                                    tg_gui_backend *backend,
                                    const char *source,
                                    unsigned long id_hi,
                                    unsigned long id_lo)
{
    char destination[256];
    char line[192];
    int picked;

    picked = tg_gui_photo_pick_destination(
        win, id_hi, id_lo, source, destination, sizeof(destination));
    if (picked == 0) {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_PHOTO_SAVE_CANCELLED));
    } else if (picked == -2) {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_COULD_NOT_READ_THAT_PHOTO_2));
    } else if (picked < 0) {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_COULD_NOT_OPEN_THE_SAVE));
    } else if (tg_gui_photo_copy_atomic(source, destination) == 0) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SAVED_180S), destination);
    } else {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_COULD_NOT_SAVE_THAT_PHOTO));
    }
    tg_gui_photo_save_status(state, backend, line);
}

static void tg_gui_photo_save_begin(tg_gui_state *state,
                                    struct Window *win,
                                    tg_gui_backend *backend,
                                    tg_gui_photo_save_job *job,
                                    unsigned long id_hi,
                                    unsigned long id_lo)
{
    char source[64];
    int kind;

    if (job->pending) {
        tg_gui_photo_save_status(state, backend,
                                 TG_STR(MSG_W_A_PHOTO_SAVE_IS_ALREADY));
        return;
    }
    if (tg_gui_session_transfer_busy()) {
        tg_gui_photo_save_status(state, backend,
                                 TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
        return;
    }
    kind = tg_gui_session_save_photo_kind(id_hi, id_lo);
    if (tg_gui_photo_kind_cached(source, sizeof(source), id_hi, id_lo, kind,
                                 0)) {
        tg_gui_photo_save_ready(state, win, backend, source, id_hi, id_lo);
        return;
    }
    if (tg_gui_session_request_photo_jpeg(id_hi, id_lo, kind) == 0) {
        tg_gui_photo_save_status(state, backend,
                                 TG_STR(MSG_W_THAT_PHOTO_IS_NOT_AVAILABLE));
        return;
    }
    job->pending = 1;
    job->last_percent = -1;
    job->id_hi = id_hi;
    job->id_lo = id_lo;
    job->kind = kind;
    tg_gui_photo_save_status(state, backend,
                             TG_STR(MSG_W_FETCHING_PHOTO_ESC_CANCELS));
}

static int tg_gui_photo_save_tick(tg_gui_state *state,
                                  struct Window *win,
                                  tg_gui_backend *backend,
                                  tg_gui_photo_save_job *job)
{
    char source[64];
    char line[192];
    unsigned long done;
    unsigned long total;
    unsigned long percent;
    int pending;

    if (!job->pending) {
        return 0;
    }
    if (tg_gui_photo_kind_cached(source, sizeof(source), job->id_hi,
                                 job->id_lo, job->kind, 1)) {
        tg_gui_photo_save_ready(state, win, backend, source, job->id_hi,
                                job->id_lo);
        memset(job, 0, sizeof(*job));
        return 1;
    }
    pending = tg_gui_session_request_photo_jpeg(job->id_hi, job->id_lo,
                                                job->kind);
    if (pending == 0) {
        memset(job, 0, sizeof(*job));
        tg_gui_photo_save_status(state, backend,
                                 TG_STR(MSG_W_THAT_PHOTO_IS_NOT_AVAILABLE));
        return 1;
    }
    done = total = 0UL;
    if (tg_gui_session_photo_fetch_progress(
            job->id_hi, job->id_lo, job->kind, &done, &total) &&
        total != 0UL) {
        if (total > 42949672UL) {
            percent = done / (total / 100UL);
        } else {
            percent = (done * 100UL) / total;
        }
        if (percent > 100UL) {
            percent = 100UL;
        }
        if ((int)percent != job->last_percent) {
            job->last_percent = (int)percent;
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_FETCHING_PHOTO_LU_ESC_CANCELS), percent);
            tg_gui_photo_save_status(state, backend, line);
            return 1;
        }
    }
    return 0;
}

static void tg_gui_photo_save_cancel(tg_gui_state *state,
                                     tg_gui_backend *backend,
                                     tg_gui_photo_save_job *job)
{
    if (!job->pending) {
        return;
    }
    memset(job, 0, sizeof(*job));
    tg_gui_photo_save_status(state, backend, TG_STR(MSG_ST_PHOTO_SAVE_CANCELLED));
}

/* --- Several files picked in the requester at once, or dropped together. --
   Their paths wait here and go up one at a time through the one transfer
   the session has: the event loop starts the next as each ends. They
   leave as albums of up to ten, one message each, the caption on the first
   item of the first: photos as an album of photos, anything else (and
   photos sent as files) as an album of files, as the official clients
   group them. All of them land in the chat that was open when they were
   picked (the session reads it once, as the batch begins). */
#define TG_GUI_SENDQ_MAX 30   /* three albums */
#define TG_GUI_SENDQ_ALBUM 10 /* what one album holds (Telegram's limit) */
#define TG_GUI_SENDQ_PATH 256

typedef struct tg_gui_sendq_state {
    int count;   /* files picked; 0 = no queue */
    int next;    /* the next one to start */
    int album;   /* 1: albums of photos, 2: albums of files, 0: one message
                    a file */
    int sent;    /* gone up so far */
    int skipped; /* unreadable, empty, too big, or not a photo */
    int caption_used;
    int albums;       /* albums sent so far */
    int album_photos; /* the photos or files in them */
    char caption[512];
    char path[TG_GUI_SENDQ_MAX][TG_GUI_SENDQ_PATH];
} tg_gui_sendq_state;

static tg_gui_sendq_state tg_gui_sendq;

/* Drawer and name the AmigaDOS way: a '/' between them only when the drawer
   does not already end in ':' or '/'. 0 when the path did not fit. */
static int tg_gui_window_join_path(char *out, unsigned long size,
                                   const char *drawer, const char *name)
{
    unsigned long n = 0UL;
    const char *p;
    int whole = 1;

    for (p = drawer; p != 0 && *p != '\0'; ++p) {
        if (n + 2UL < size) {
            out[n++] = *p;
        } else {
            whole = 0;
        }
    }
    if (n > 0UL && out[n - 1UL] != ':' && out[n - 1UL] != '/') {
        out[n++] = '/';
    }
    for (p = name; p != 0 && *p != '\0'; ++p) {
        if (n + 1UL < size) {
            out[n++] = *p;
        } else {
            whole = 0;
        }
    }
    out[n] = '\0';
    return whole;
}

static const char *tg_gui_window_bare_name(const char *path)
{
    const char *name = path;
    const char *p;

    for (p = path; *p != '\0'; ++p) {
        if (*p == '/' || *p == ':') {
            name = p + 1;
        }
    }
    return name;
}

static unsigned long tg_gui_window_file_bytes(const char *path)
{
    FILE *f = fopen(path, "rb");
    unsigned long bytes = 0UL;
    long size;

    if (f != 0) {
        if (fseek(f, 0L, SEEK_END) == 0 && (size = ftell(f)) > 0L) {
            bytes = (unsigned long)size;
        }
        fclose(f);
    }
    return bytes;
}

static void tg_gui_window_sendq_close(void)
{
    tg_gui_sendq.count = 0;
    tg_gui_sendq.next = 0;
    tg_gui_session_batch_end();
}

/* What is up so far leaves as one album (the caption goes with the first
   album only): 0 = sent or none to send, 1 = it did not go. */
static int tg_gui_window_sendq_album(tg_gui_state *state,
                                     tg_gui_backend *backend)
{
    int photos = tg_gui_session_batch_photos();
    char line[48];

    if (photos <= 0) {
        return 0;
    }
    if (tg_gui_sendq.albums > 0 || tg_gui_sendq.count > TG_GUI_SENDQ_ALBUM) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SENDING_ALBUM_D), tg_gui_sendq.albums + 1);
    } else {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_SENDING_THE_ALBUM));
    }
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint_status(state, backend);
    if (tg_gui_session_batch_send_album(
            tg_gui_sendq.albums == 0 ? tg_gui_sendq.caption : "", stdout) !=
        0) {
        return 1;
    }
    ++tg_gui_sendq.albums;
    tg_gui_sendq.album_photos += photos;
    return 0;
}

/* The queue is over: what happened, in one status line. */
static void tg_gui_window_sendq_report(tg_gui_state *state,
                                       tg_gui_backend *backend)
{
    char line[96];

    if (tg_gui_sendq.album) {
        if (tg_gui_window_sendq_album(state, backend) != 0) {
            const char *why = tg_gui_session_last_transfer_error();

            if (tg_gui_sendq.albums > 0) {
                tg_locale_format(line, sizeof(line),
                                 tg_gui_sendq.albums == 1
                                     ? TG_STR(MSG_ST_ALBUM_SENT_LAST_NOT_1)
                                     : TG_STR(MSG_ST_ALBUMS_SENT_LAST_NOT),
                                 tg_gui_sendq.albums,
                                 (why != 0 && why[0] != '\0')
                                     ? why : TG_STR(MSG_ST_NO_REPLY));
            } else {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_ALBUM_NOT_SENT_30S),
                        (why != 0 && why[0] != '\0') ? why : TG_STR(MSG_ST_NO_REPLY));
            }
        } else if (tg_gui_sendq.albums > 0) {
            int photos = tg_gui_sendq.album == 1;
            int one = tg_gui_sendq.album_photos == 1;

            if (tg_gui_sendq.albums == 1) {
                tg_locale_format(line, sizeof(line),
                                 photos ? (one ? TG_STR(MSG_ST_ALBUM_SENT_PHOTO_1)
                                               : TG_STR(MSG_ST_ALBUM_SENT_PHOTOS))
                                        : (one ? TG_STR(MSG_ST_ALBUM_SENT_FILE_1)
                                               : TG_STR(MSG_ST_ALBUM_SENT_FILES)),
                                 tg_gui_sendq.album_photos);
            } else {
                tg_locale_format(line, sizeof(line),
                                 photos ? TG_STR(MSG_ST_ALBUMS_SENT_PHOTOS)
                                        : TG_STR(MSG_ST_ALBUMS_SENT_FILES),
                                 tg_gui_sendq.albums,
                                 tg_gui_sendq.album_photos);
            }
            if (tg_gui_sendq.skipped > 0) {
                tg_locale_format(line + strlen(line),
                                 sizeof(line) - strlen(line),
                                 TG_STR(MSG_ST_SKIPPED), tg_gui_sendq.skipped);
            }
        } else {
            const char *why = tg_gui_session_last_transfer_error();

            tg_locale_format(line, sizeof(line),
                             tg_gui_sendq.album == 1
                                 ? TG_STR(MSG_ST_NO_PHOTO_SENT)
                                 : TG_STR(MSG_ST_NO_FILE_SENT),
                             (why != 0 && why[0] != '\0')
                                 ? why : TG_STR(MSG_ST_NONE_WAS_READABLE));
        }
    } else if (tg_gui_sendq.sent > 0) {
        tg_locale_format(line, sizeof(line),
                         tg_gui_sendq.sent == 1 ? TG_STR(MSG_ST_FILES_SENT_1)
                                                : TG_STR(MSG_ST_FILES_SENT),
                         tg_gui_sendq.sent);
        if (tg_gui_sendq.skipped > 0) {
            tg_locale_format(line + strlen(line), sizeof(line) - strlen(line),
                             TG_STR(MSG_ST_SKIPPED), tg_gui_sendq.skipped);
        }
    } else {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_NO_FILE_COULD_BE_SENT));
    }
    tg_gui_window_sendq_close();
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
}

/* Starts the next file that can start: 1 = a transfer is running again,
   0 = the queue is over and its closing line is in the status. A file that
   cannot start (unreadable, empty, too big, not a photo) is left out and
   the others still go. */
static int tg_gui_window_sendq_next(tg_gui_state *state,
                                    tg_gui_backend *backend)
{
    while (tg_gui_sendq.next < tg_gui_sendq.count) {
        int item = tg_gui_sendq.next++;
        const char *path = tg_gui_sendq.path[item];
        char name[48]; /* the progress line shows its first 20 */
        int rc;

        if (tg_gui_sendq.album == 1) {
            rc = tg_gui_session_transfer_start_batch_photo(path, stdout);
        } else if (tg_gui_sendq.album == 2) {
            rc = tg_gui_session_transfer_start_batch_doc(path, stdout);
        } else {
            rc = tg_gui_session_transfer_start_batch_file(
                path, tg_gui_sendq.caption_used ? 0 : tg_gui_sendq.caption,
                stdout);
        }
        if (rc == 0) {
            tg_gui_sendq.caption_used = 1;
            /* "2/5 name" in the progress line, for the whole transfer */
            sprintf(name, "%d/%d %.16s", item + 1, tg_gui_sendq.count,
                    tg_gui_window_bare_name(path));
            tg_gui_window_set_transfer_name(name);
            return 1;
        }
        ++tg_gui_sendq.skipped;
        {
            char sl[96];

            sprintf(sl, "sendq: file %d of %d left out, rc=%d (%.40s)",
                    item + 1, tg_gui_sendq.count, rc,
                    tg_gui_session_last_transfer_error());
            tg_gui_log(sl);
        }
    }
    tg_gui_window_sendq_report(state, backend);
    return 0;
}

/* One file of the queue ended with trc (tg_gui_session_transfer_end): on to
   the next, or the whole queue stops. A cancel stops everything; so does a
   file that failed on its way up, since what broke it (the network) would
   break the others, one long wait each. */
static void tg_gui_window_sendq_ended(tg_gui_state *state,
                                      tg_gui_backend *backend, int trc)
{
    char line[96];

    if (trc == 0) {
        ++tg_gui_sendq.sent;
        /* ten photos up: they leave as an album before the next ones */
        if (tg_gui_sendq.album &&
            tg_gui_session_batch_photos() >= TG_GUI_SENDQ_ALBUM &&
            tg_gui_sendq.next < tg_gui_sendq.count &&
            tg_gui_window_sendq_album(state, backend) != 0) {
            const char *why = tg_gui_session_last_transfer_error();

            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_ALBUM_D_NOT_SENT_30S),
                    tg_gui_sendq.albums + 1,
                    (why != 0 && why[0] != '\0') ? why : TG_STR(MSG_ST_NO_REPLY));
            tg_gui_window_sendq_close();
            tg_gui_window_copy(state->status, sizeof(state->status), line);
            tg_gui_window_paint(state, backend);
            return;
        }
        (void)tg_gui_window_sendq_next(state, backend);
        return;
    }
    if (trc == 6) {
        if (tg_gui_sendq.album) {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_ALBUM_CANCELLED));
        } else if (tg_gui_sendq.sent > 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_CANCELLED_D_OF_D_FILES),
                    tg_gui_sendq.sent, tg_gui_sendq.count);
        } else {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_UPLOAD_CANCELLED));
        }
    } else {
        const char *why = tg_gui_session_last_transfer_error();

        if (why == 0 || why[0] == '\0') {
            why = TG_STR(MSG_W_UPLOAD_FAILED);
        }
        if (tg_gui_sendq.album) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_ALBUM_NOT_SENT_30S), why);
        } else {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_STOPPED_AT_FILE_D_OF),
                    tg_gui_sendq.next, tg_gui_sendq.count, why);
        }
    }
    tg_gui_window_sendq_close();
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
}

/* The icons of one drop into the queue: the first, the one more already
   read, then all the others. Returns how many there were (more than the
   queue holds: the queue is left empty). */
static int tg_gui_window_drop_queue(const char *first, const char *second)
{
    char more_path[TG_GUI_SENDQ_PATH];
    int n = 2;

    tg_gui_sendq.count = 0;
    strcpy(tg_gui_sendq.path[0], first);
    strcpy(tg_gui_sendq.path[1], second);
    while (tg_platform_console_drop_more(more_path, sizeof(more_path))) {
        if (n < TG_GUI_SENDQ_MAX) {
            strcpy(tg_gui_sendq.path[n], more_path);
        }
        ++n;
    }
    if (n <= TG_GUI_SENDQ_MAX) {
        tg_gui_sendq.count = n;
    }
    return n;
}

/* 1 when every file in the queue is a photo (they go as albums). */
static int tg_gui_window_drop_all_photos(void)
{
    int i;

    for (i = 0; i < tg_gui_sendq.count; ++i) {
        if (!tg_gui_attachment_is_photo(tg_gui_sendq.path[i])) {
            return 0;
        }
    }
    return tg_gui_sendq.count > 0;
}

/* Several files came back from the requester (their paths are in the queue
   already): photos as albums after the caption dialog, the rest as files.
   mode as in tg_gui_window_send_file_mode. */
static void tg_gui_window_sendq_begin(tg_gui_state *state, struct Window *win,
                                      tg_gui_backend *backend, int mode)
{
    int album = mode == 1; /* photos: the photo dialog asks first */
    int i;

    tg_gui_sendq.album = album ? 1 : 2;
    tg_gui_sendq.next = 0;
    tg_gui_sendq.sent = 0;
    tg_gui_sendq.skipped = 0;
    tg_gui_sendq.caption_used = 0;
    tg_gui_sendq.albums = 0;
    tg_gui_sendq.album_photos = 0;
    tg_gui_sendq.caption[0] = '\0';
    if (album) {
        unsigned long total = 0UL;
        int drc;

        for (i = 0; i < tg_gui_sendq.count; ++i) {
            total += tg_gui_window_file_bytes(tg_gui_sendq.path[i]);
        }
        drc = tg_gui_window_send_photos_dialog(
            state, (tg_gui_amiga_ctx *)backend->context, win,
            tg_gui_sendq.path[0], tg_gui_sendq.count, total,
            tg_gui_sendq.caption, sizeof(tg_gui_sendq.caption));
        if (drc == 0) {
            tg_gui_sendq.count = 0;
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_SEND_CANCELLED));
            tg_gui_window_paint(state, backend);
            return;
        }
        /* as photos, or as files: then an album of files */
        tg_gui_sendq.album = drc == 1 ? 1 : 2;
    }
    if (tg_gui_session_batch_begin(stdout) != 0) {
        tg_gui_sendq.count = 0;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_START_THE_UPLOAD));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (album) {
        /* The draft moved into the dialog and leaves with the send. */
        state->input[0] = '\0';
        state->input_caret = 0;
    }
    if (tg_gui_window_sendq_next(state, backend)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           tg_gui_sendq.album == 1
                               ? TG_STR(MSG_ST_SENDING_PHOTOS_ESC_CANCELS)
                               : TG_STR(MSG_ST_SENDING_FILES_ESC_CANCELS));
        tg_gui_window_paint(state, backend);
    }
}

/* ASL file requester -> non-blocking upload on the open chat.
   The requester is synchronous and system-rendered (safe while we are the
   caller); the upload is only ARMED here -- the event loop pumps it one part
   per turn, so the window keeps living during the transfer (0.0.8 1b). */
static void tg_gui_window_send_file_mode(tg_gui_state *state,
                                         struct Window *win,
                                         tg_gui_backend *backend,
                                         int mode) /* 0 file, 1 photo */
{
    struct FileRequester *req;
    char path[256];
    int rc;
    int as_photo = mode == 1;
    int picked = 0; /* files picked together, when more than one */

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->chat_count <= 0) {
        return;
    }
    if (tg_gui_window_topic_needed(state, backend)) {
        return;
    }
    if (tg_gui_session_transfer_busy()) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
        tg_gui_window_paint(state, backend);
        return;
    }
    AslBase = OpenLibrary((CONST_STRPTR)"asl.library", 38L);
    if (AslBase == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_ASL_LIBRARY_V38_NOT_FOUND));
        tg_gui_window_paint(state, backend);
        return;
    }
#if defined(__amigaos4__)
    IAsl = (struct AslIFace *)GetInterface(AslBase, "main", 1L, 0);
    if (IAsl == 0) {
        CloseLibrary(AslBase);
        AslBase = 0;
        return;
    }
#endif
    if (as_photo) {
        req = (struct FileRequester *)AllocAslRequestTags(
            ASL_FileRequest, ASLFR_Window, TG_GUI_TAG(win),
            ASLFR_TitleText, TG_GUI_TAG(TG_STR(MSG_W_SEND_PHOTO_TO_THIS_CHAT)),
            /* Every file is listed: an Amiga picture needs no extension,
               and what was picked is known by its content afterwards. The
               pattern gadget stays (issue #13 asked for it to show), so a
               crowded drawer can be narrowed by hand, say to #?.jpg. */
            ASLFR_DoPatterns, TRUE, ASLFR_InitialPattern,
            TG_GUI_TAG("#?"),
            /* several photos picked together leave as one album */
            ASLFR_DoMultiSelect, TRUE, TAG_DONE);
    } else {
        req = (struct FileRequester *)AllocAslRequestTags(
            ASL_FileRequest, ASLFR_Window, TG_GUI_TAG(win),
            ASLFR_TitleText, TG_GUI_TAG(TG_STR(MSG_W_SEND_FILE_TO_THIS_CHAT)),
            ASLFR_DoMultiSelect, TRUE, TAG_DONE);
    }
    path[0] = '\0';
    if (req != 0 && AslRequestTags(req, TAG_DONE)) {
        const char *drawer = (const char *)req->fr_Drawer;

        if (req->fr_NumArgs > 1L && req->fr_ArgList != 0) {
            /* Several picked: every name is relative to the drawer. */
            long k;

            picked = (int)req->fr_NumArgs;
            for (k = 0L; k < req->fr_NumArgs && k < TG_GUI_SENDQ_MAX; ++k) {
                if (!tg_gui_window_join_path(
                        tg_gui_sendq.path[k], TG_GUI_SENDQ_PATH, drawer,
                        (const char *)req->fr_ArgList[k].wa_Name)) {
                    /* a cut path could name another file: never sent */
                    tg_gui_sendq.path[k][0] = '\0';
                }
            }
        } else if (req->fr_NumArgs == 1L && req->fr_ArgList != 0 &&
                   req->fr_ArgList[0].wa_Name != 0 &&
                   req->fr_ArgList[0].wa_Name[0] != '\0') {
            (void)tg_gui_window_join_path(
                path, sizeof(path), drawer,
                (const char *)req->fr_ArgList[0].wa_Name);
        } else {
            (void)tg_gui_window_join_path(path, sizeof(path), drawer,
                                          (const char *)req->fr_File);
        }
    }
    if (req != 0) {
        FreeAslRequest(req);
    }
#if defined(__amigaos4__)
    DropInterface((struct Interface *)IAsl);
    IAsl = 0;
#endif
    CloseLibrary(AslBase);
    AslBase = 0;
    if (picked > TG_GUI_SENDQ_MAX) {
        char line[48];

        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_PICK_AT_MOST_D_FILES), TG_GUI_SENDQ_MAX);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint(state, backend);
        return;
    }
    if (picked > 1) {
        tg_gui_sendq.count = picked;
        tg_gui_window_sendq_begin(state, win, backend, mode);
        return;
    }
    if (path[0] == '\0') {
        return; /* cancelled */
    }
    if (as_photo) {
        char dcaption[512];
        int drc;

        drc = tg_gui_window_send_photo_dialog(
            state, (tg_gui_amiga_ctx *)backend->context, win, path, dcaption,
            sizeof(dcaption));
        if (drc == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_SEND_CANCELLED));
            tg_gui_window_paint(state, backend);
            return;
        }
        as_photo = (drc == 1);
        rc = as_photo
                 ? tg_gui_session_transfer_start_photo(path, dcaption, stdout)
                 : tg_gui_session_transfer_start_upload(path, dcaption,
                                                        stdout);
        if (rc == 0) {
            /* The draft moved into the dialog and left with the send. */
            state->input[0] = '\0';
            state->input_caret = 0;
        }
    } else {
        rc = tg_gui_session_transfer_start_upload(path, 0, stdout);
    }
    if (rc == 0) {
        const char *pn = path;
        const char *pp;

        for (pp = path; *pp != '\0'; ++pp) {
            if (*pp == '/' || *pp == ':') {
                pn = pp + 1;
            }
        }
        tg_gui_window_set_transfer_name(pn); /* shown in the progress line */
    }
    if (rc != 0) {
        /* Failed before the first part (unreadable, too big, empty...):
           same final lines as ever. rc 6 cannot happen at start. */
        tg_gui_window_transfer_finished(state, backend, 2, rc, "");
        return;
    }
    if (as_photo && tg_gui_session_transfer_photo_fallback()) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_PHOTO_OVER_10_MIB_SENDING));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           as_photo ? TG_STR(MSG_ST_SENDING_PHOTO_ESC_CANCELS)
                                    : TG_STR(MSG_ST_UPLOADING_ESC_CANCELS));
    }
    tg_gui_window_paint(state, backend);
}

/* --- Create poll (0.2). ---------------------------------------------------
   A small window like the send-photo one, drawn the same way: a question,
   up to ten answers, three switches (several answers, public votes,
   quiz), Create and Cancel. A quiz has one right answer, picked with the
   arrows beside the switch, with its number typed on the switch, or with
   a click on the answer's label; where the screen has the room it also
   has a line for the explanation. TAB or the cursor keys move between
   the lines (Shift+TAB back), ENTER goes to the next line and, on Create,
   sends; a click picks a line. The texts are plain, as typed: no emoji
   picker in here. On a low screen fewer answer lines are shown. */
typedef struct tg_gui_pollnew_ui {
    tg_gui_sendphoto_ui base; /* the window, the font, the drawing helpers */
    tg_gui_poll_draft *draft;
    int rows;      /* answer lines shown */
    int why;       /* there is room for the explanation line */
    int focus;     /* 0 the question, 1..rows an answer, then the three
                      switches, the explanation, Create: the F_ ids below */
    int field_x;
    int field_w;
    int row_h;
    int sw_y;      /* several answers | public votes */
    int sw_x;      /* where the first of the two starts */
    int sw_x2;     /* and the second */
    int quiz_y;    /* the quiz switch and its right answer */
    int ra_x[2];   /* the arrows that move the right answer */
    int ra_w[2];
    int why_y;
    int btn_y;
    int btn_x[2];
    int btn_w[2];  /* Create, Cancel */
    const char *note; /* what is missing, said beside the buttons */
} tg_gui_pollnew_ui;

#define TG_POLLNEW_F_MULTI(ui) ((ui)->rows + 1)
#define TG_POLLNEW_F_PUBLIC(ui) ((ui)->rows + 2)
#define TG_POLLNEW_F_QUIZ(ui) ((ui)->rows + 3)
#define TG_POLLNEW_F_WHY(ui) ((ui)->rows + 4)
#define TG_POLLNEW_F_GO(ui) ((ui)->rows + 5)

/* The explanation is typed only in a quiz, and only where it has a line. */
static int tg_gui_pollnew_has_why(const tg_gui_pollnew_ui *ui)
{
    return ui->why && ui->draft->quiz;
}

/* A line where text is typed: the question, an answer, the explanation. */
static int tg_gui_pollnew_is_text(const tg_gui_pollnew_ui *ui, int line)
{
    return (line >= 0 && line <= ui->rows) ||
           (line == TG_POLLNEW_F_WHY(ui) && tg_gui_pollnew_has_why(ui));
}

static char *tg_gui_pollnew_text(tg_gui_pollnew_ui *ui, int line,
                                 unsigned long *limit)
{
    if (line == 0) {
        *limit = TG_GUI_POLL_NEW_QUESTION - 1UL;
        return ui->draft->question;
    }
    if (line == TG_POLLNEW_F_WHY(ui)) {
        *limit = TG_GUI_POLL_NEW_WHY - 1UL;
        return ui->draft->why;
    }
    *limit = TG_GUI_POLL_NEW_ANSWER - 1UL;
    return ui->draft->answers[line - 1];
}

/* One text line: its label, its box, the end of the text that fits, and
   the caret when the line has the keyboard. */
static void tg_gui_pollnew_line(tg_gui_pollnew_ui *ui, int line)
{
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int y = line == TG_POLLNEW_F_WHY(ui) ? ui->why_y : 8 + line * ui->row_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    int right = ui->draft->quiz && line >= 1 && line <= ui->rows &&
                line - 1 == ui->draft->correct;
    unsigned long limit;
    char *text = tg_gui_pollnew_text(ui, line, &limit);
    unsigned long len = (unsigned long)strlen(text);
    unsigned long start = 0UL;
    char label[24];

    if (line == 0) {
        tg_gui_window_copy(label, sizeof(label), TG_STR(MSG_ST_QUESTION));
    } else if (line == TG_POLLNEW_F_WHY(ui)) {
        tg_gui_window_copy(label, sizeof(label), TG_STR(MSG_ST_WHY));
    } else {
        tg_locale_format(label, sizeof(label),
                         right ? TG_STR(MSG_W_POLL_RIGHT)
                               : TG_STR(MSG_W_POLL_ANSWER),
                         line);
    }
    tg_gui_sendphoto_box(b, TG_GUI_PEN_WINDOW, 0, y, ui->field_x, lh + 6);
    tg_gui_sendphoto_text(b, right ? TG_GUI_PEN_TEXT : TG_GUI_PEN_TEXT_DIM, 8,
                          y + 3 + ascent, label,
                          (unsigned long)strlen(label));
    tg_gui_sendphoto_box(b, TG_GUI_PEN_SURFACE, ui->field_x, y, ui->field_w,
                         lh + 6);
    if (ui->focus == line) { /* the line being typed in: underlined */
        tg_gui_sendphoto_box(b, TG_GUI_PEN_ACCENT, ui->field_x, y + lh + 4,
                             ui->field_w, 2);
    }
    while (start < len &&
           tg_gui_sendphoto_text_width(b, text + start, len - start) >
               ui->field_w - 14) {
        ++start; /* keep the END visible while typing */
    }
    if (len > start) {
        tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT, ui->field_x + 4,
                              y + 3 + ascent, text + start, len - start);
    }
    if (ui->focus == line && b->cursor_on) {
        int cx = ui->field_x + 4 +
                 tg_gui_sendphoto_text_width(b, text + start, len - start) +
                 1;

        tg_gui_sendphoto_box(b, TG_GUI_PEN_TEXT, cx, y + 3, 2, lh);
    }
}

/* One switch: a square, filled when on, its text beside it. Returns the
   x where what follows it may start. */
static int tg_gui_pollnew_switch(tg_gui_pollnew_ui *ui, int x, int y, int on,
                                 int focused, const char *text)
{
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    int box = lh - 2;
    unsigned long len = (unsigned long)strlen(text);

    tg_gui_sendphoto_box(b, focused ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_TEXT_DIM,
                         x, y + 3, box, box);
    tg_gui_sendphoto_box(b, TG_GUI_PEN_SURFACE, x + 2, y + 5, box - 4,
                         box - 4);
    if (on) {
        tg_gui_sendphoto_box(b, TG_GUI_PEN_TEXT, x + 4, y + 7, box - 8,
                             box - 8);
    }
    tg_gui_sendphoto_text(b, focused ? TG_GUI_PEN_TEXT : TG_GUI_PEN_TEXT_DIM,
                          x + box + 8, y + 3 + ascent, text, len);
    return x + box + 8 + tg_gui_sendphoto_text_width(b, text, len);
}

/* The switches, the quiz's right answer and explanation, the note and
   the two buttons. */
static void tg_gui_pollnew_foot(tg_gui_pollnew_ui *ui)
{
    const char *labels[2];
    const char *multi_text = TG_STR(MSG_W_SEVERAL_ANSWERS);
    const char *public_text = TG_STR(MSG_W_PUBLIC_VOTES);
    static const char *arrows[2] = { "<", ">" };
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    int go_focus = ui->focus == TG_POLLNEW_F_GO(ui);
    const char *note = ui->note;
    int x;
    int i;

    labels[0] = TG_STR(MSG_W_CREATE);
    labels[1] = TG_STR(MSG_W_CANCEL);
    tg_gui_sendphoto_box(b, TG_GUI_PEN_WINDOW, 0, ui->sw_y, b->iw,
                         b->ih - ui->sw_y);
    x = tg_gui_pollnew_switch(ui, ui->sw_x, ui->sw_y, ui->draft->multiple,
                              ui->focus == TG_POLLNEW_F_MULTI(ui),
                              multi_text);
    ui->sw_x2 = x + 16;
    (void)tg_gui_pollnew_switch(ui, ui->sw_x2, ui->sw_y,
                                ui->draft->public_votes,
                                ui->focus == TG_POLLNEW_F_PUBLIC(ui),
                                public_text);
    x = tg_gui_pollnew_switch(ui, ui->sw_x, ui->quiz_y, ui->draft->quiz,
                              ui->focus == TG_POLLNEW_F_QUIZ(ui),
                              TG_STR(MSG_W_QUIZ));
    ui->ra_w[0] = 0;
    ui->ra_w[1] = 0;
    if (ui->draft->quiz) {
        /* the right answer: its number between two arrows */
        const char *ra_text = TG_STR(MSG_W_RIGHT_ANSWER);
        char number[16];
        int aw = tg_gui_sendphoto_text_width(b, "<", 1UL) + 10;

        x += 16;
        tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT_DIM, x,
                              ui->quiz_y + 3 + ascent, ra_text,
                              (unsigned long)strlen(ra_text));
        x += tg_gui_sendphoto_text_width(
                 b, ra_text, (unsigned long)strlen(ra_text)) + 8;
        sprintf(number, "%d", ui->draft->correct + 1);
        for (i = 0; i < 2; ++i) {
            ui->ra_x[i] = x;
            ui->ra_w[i] = aw;
            tg_gui_sendphoto_box(b, TG_GUI_PEN_SURFACE, x, ui->quiz_y + 1,
                                 aw, lh + 4);
            tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT, x + 5,
                                  ui->quiz_y + 3 + ascent, arrows[i], 1UL);
            x += aw + 6;
            if (i == 0) {
                tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT, x,
                                      ui->quiz_y + 3 + ascent, number,
                                      (unsigned long)strlen(number));
                x += tg_gui_sendphoto_text_width(b, "10", 2UL) + 6;
            }
        }
        if (ui->why) {
            tg_gui_pollnew_line(ui, TG_POLLNEW_F_WHY(ui));
        }
        if (note == 0 && ui->focus == TG_POLLNEW_F_QUIZ(ui)) {
            note = TG_STR(MSG_W_TYPE_THE_RIGHT_ANSWER_S);
        }
    }
    /* buttons, right-aligned: [Create] [Cancel] */
    x = b->iw - 8;
    for (i = 1; i >= 0; --i) {
        int tw = tg_gui_sendphoto_text_width(
            b, labels[i], (unsigned long)strlen(labels[i]));

        ui->btn_w[i] = tw + 16;
        x -= ui->btn_w[i];
        ui->btn_x[i] = x;
        x -= 6;
    }
    for (i = 0; i < 2; ++i) {
        int fill = (i == 0) ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_SURFACE;
        int ink = (i == 0) ? TG_GUI_PEN_ACCENT_TEXT : TG_GUI_PEN_TEXT;

        tg_gui_sendphoto_box(b, fill, ui->btn_x[i], ui->btn_y, ui->btn_w[i],
                             lh + 8);
        tg_gui_sendphoto_text(b, ink, ui->btn_x[i] + 8,
                              ui->btn_y + 4 + ascent, labels[i],
                              (unsigned long)strlen(labels[i]));
    }
    if (go_focus) { /* ENTER sends from here: underlined */
        tg_gui_sendphoto_box(b, TG_GUI_PEN_TEXT, ui->btn_x[0],
                             ui->btn_y + lh + 8, ui->btn_w[0], 2);
    }
    if (note != 0) {
        tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT, 8, ui->btn_y + 4 + ascent,
                              note, (unsigned long)strlen(note));
    }
}

static void tg_gui_pollnew_paint(tg_gui_pollnew_ui *ui)
{
    int i;

    tg_gui_sendphoto_box(&ui->base, TG_GUI_PEN_WINDOW, 0, 0, ui->base.iw,
                         ui->base.ih);
    for (i = 0; i <= ui->rows; ++i) {
        tg_gui_pollnew_line(ui, i);
    }
    tg_gui_pollnew_foot(ui);
}

/* The whole window again, under the layer lock like every draw outside a
   refresh in this file: after a change that touches several lines. */
static void tg_gui_pollnew_repaint(tg_gui_pollnew_ui *ui)
{
    struct Window *win = ui->base.win;

    if (win->RPort != 0 && win->RPort->Layer != 0) {
        LockLayerRom(win->RPort->Layer);
    }
    tg_gui_pollnew_paint(ui);
    if (win->RPort != 0 && win->RPort->Layer != 0) {
        UnlockLayerRom(win->RPort->Layer);
    }
}

/* Redraws what a change of line touches, under the layer lock too. */
static void tg_gui_pollnew_redraw(tg_gui_pollnew_ui *ui, int line_a,
                                  int line_b)
{
    struct Window *win = ui->base.win;
    int foot = 0;
    int k;

    if (win->RPort != 0 && win->RPort->Layer != 0) {
        LockLayerRom(win->RPort->Layer);
    }
    for (k = 0; k < 2; ++k) {
        int line = k == 0 ? line_a : line_b;

        if (k == 1 && line_b == line_a) {
            break;
        }
        if (tg_gui_pollnew_is_text(ui, line)) {
            tg_gui_pollnew_line(ui, line);
        } else {
            foot = 1; /* a switch, a button, or the note */
        }
    }
    if (foot) {
        tg_gui_pollnew_foot(ui);
    }
    if (win->RPort != 0 && win->RPort->Layer != 0) {
        UnlockLayerRom(win->RPort->Layer);
    }
}

static void tg_gui_pollnew_focus(tg_gui_pollnew_ui *ui, int to)
{
    int last = TG_POLLNEW_F_GO(ui);
    int from = ui->focus;

    if (to == TG_POLLNEW_F_WHY(ui) && !tg_gui_pollnew_has_why(ui)) {
        to += to > from ? 1 : -1; /* no explanation to type: past it */
    }
    if (to < 0) {
        to = last;
    } else if (to > last) {
        to = 0;
    }
    ui->focus = to;
    ui->base.cursor_on = 1;
    tg_gui_pollnew_redraw(ui, from, to);
}

/* The three switches. A quiz has one right answer, so it and "several
   answers" turn each other off. */
static void tg_gui_pollnew_toggle(tg_gui_pollnew_ui *ui, int which)
{
    tg_gui_poll_draft *d = ui->draft;

    if (which == TG_POLLNEW_F_MULTI(ui)) {
        d->multiple = !d->multiple;
        if (d->multiple) {
            d->quiz = 0;
        }
    } else if (which == TG_POLLNEW_F_PUBLIC(ui)) {
        d->public_votes = !d->public_votes;
    } else if (which == TG_POLLNEW_F_QUIZ(ui)) {
        d->quiz = !d->quiz;
        if (d->quiz) {
            d->multiple = 0;
        }
    }
    if (d->correct < 0 || d->correct >= ui->rows) {
        d->correct = 0;
    }
    ui->note = 0;
    ui->focus = which;
    tg_gui_pollnew_repaint(ui); /* the answers' labels follow the quiz */
}

/* The quiz's right answer: line `to` of the answers shown (0 = the
   first), going round at the ends. */
static void tg_gui_pollnew_right(tg_gui_pollnew_ui *ui, int to)
{
    if (to < 0) {
        to = ui->rows - 1;
    } else if (to >= ui->rows) {
        to = 0;
    }
    ui->draft->correct = to;
    ui->note = 0;
    tg_gui_pollnew_repaint(ui);
}

/* 1 = Create (the draft is tidy and good to send), 0 = cancelled. */
static int tg_gui_window_poll_dialog(tg_gui_amiga_ctx *main_ctx,
                                     struct Window *parent,
                                     tg_gui_poll_draft *draft)
{
    tg_gui_pollnew_ui ui;
    struct TagItem tags[16];
    struct Screen *screen;
    int lh;
    int i;
    int result = 0;
    int done = 0;
    int bor_w;
    int bor_h;
    int init_l;
    int init_t;

    if (main_ctx == 0 || parent == 0 || draft == 0) {
        return 0;
    }
    memset(&ui, 0, sizeof(ui));
    ui.base.main_ctx = main_ctx;
    ui.base.cursor_on = 1;
    ui.draft = draft;
    lh = main_ctx->line_h;
    screen = parent->WScreen;
    ui.row_h = lh + 10;
    ui.base.iw = 440;
    if (screen != 0 && ui.base.iw > (int)screen->Width - 40) {
        ui.base.iw = (int)screen->Width - 40;
    }
    bor_w = (screen != 0) ? (int)screen->WBorLeft + (int)screen->WBorRight
                          : (int)parent->BorderLeft + (int)parent->BorderRight;
    bor_h = (screen != 0)
        ? (int)screen->WBorTop + (int)screen->WBorBottom +
          ((screen->Font != 0) ? (int)screen->Font->ta_YSize + 1 : 11)
        : (int)parent->BorderTop + (int)parent->BorderBottom;
    /* As many answer lines as the screen has room for, ten at most. The
       explanation's line comes only where six answers still fit with it:
       on a low screen the answers matter more. */
    ui.rows = TG_GUI_POLL_NEW_ANSWERS;
    ui.why = 1;
    if (screen != 0) {
        int room = (int)screen->Height - bor_h - 8 /* top */ -
                   (3 * ui.row_h) /* question, two rows of switches */ -
                   (lh + 8 + 14) /* buttons */;
        int lines = room / ui.row_h;

        ui.why = lines >= 7;
        if (lines - ui.why < ui.rows) {
            ui.rows = lines - ui.why;
        }
    }
    if (ui.rows < 2) {
        return 0; /* no room for a poll's two answers */
    }
    if (draft->correct < 0 || draft->correct >= ui.rows) {
        draft->correct = 0;
    }
    ui.sw_y = 8 + (ui.rows + 1) * ui.row_h;
    ui.quiz_y = ui.sw_y + ui.row_h;
    ui.why_y = ui.quiz_y + ui.row_h;
    ui.btn_y = (ui.why ? ui.why_y : ui.quiz_y) + ui.row_h + 4;
    ui.base.ih = ui.btn_y + lh + 8 + 10;
    {
        int est_w = ui.base.iw + bor_w;
        int est_h = ui.base.ih + bor_h;

        init_l = (int)parent->LeftEdge + (((int)parent->Width - est_w) / 2);
        init_t = (int)parent->TopEdge + (((int)parent->Height - est_h) / 2);
        if (screen != 0) {
            if (init_l + est_w > (int)screen->Width) {
                init_l = (int)screen->Width - est_w;
            }
            if (init_t + est_h > (int)screen->Height) {
                init_t = (int)screen->Height - est_h;
            }
        }
        if (init_l < 0) {
            init_l = 0;
        }
        if (init_t < 0) {
            init_t = 0;
        }
    }
    i = 0;
    tags[i].ti_Tag = WA_Title;
    tags[i++].ti_Data = TG_GUI_TAG(TG_STR(MSG_W_CREATE_POLL));
    tags[i].ti_Tag = WA_InnerWidth;
    tags[i++].ti_Data = (ULONG)ui.base.iw;
    tags[i].ti_Tag = WA_InnerHeight;
    tags[i++].ti_Data = (ULONG)ui.base.ih;
    tags[i].ti_Tag = WA_Left;
    tags[i++].ti_Data = (ULONG)init_l;
    tags[i].ti_Tag = WA_Top;
    tags[i++].ti_Data = (ULONG)init_t;
    tags[i].ti_Tag = WA_DragBar;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_DepthGadget;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_CloseGadget;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_Activate;
    tags[i++].ti_Data = FALSE;
    tags[i].ti_Tag = WA_SmartRefresh;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_AutoAdjust;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_IDCMP;
    tags[i++].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY | IDCMP_RAWKEY |
                        IDCMP_MOUSEBUTTONS | IDCMP_REFRESHWINDOW |
                        IDCMP_INTUITICKS;
    tags[i].ti_Tag = WA_CustomScreen;
    tags[i++].ti_Data = TG_GUI_TAG(screen);
    tags[i].ti_Tag = TAG_END;
    tags[i++].ti_Data = 0;
    ui.base.win = OpenWindowTagList(0, tags);
    if (ui.base.win == 0) {
        return 0;
    }
    if (main_ctx->rport != 0 && main_ctx->rport->Font != 0) {
        SetFont(ui.base.win->RPort, main_ctx->rport->Font);
    }
    /* the labels' column is as wide as the widest label in this font
       (and in this language) */
    {
        char label[24];
        int widest = 0;
        int k;

        for (k = 0; k < 4; ++k) {
            int w;

            if (k < 2) {
                tg_locale_format(label, sizeof(label),
                                 k == 0 ? TG_STR(MSG_W_POLL_ANSWER)
                                        : TG_STR(MSG_W_POLL_RIGHT),
                                 10);
            } else {
                tg_gui_window_copy(label, sizeof(label),
                                   k == 2 ? TG_STR(MSG_ST_QUESTION)
                                          : TG_STR(MSG_ST_WHY));
            }
            w = tg_gui_sendphoto_text_width(&ui.base, label,
                                            (unsigned long)strlen(label));
            if (w > widest) {
                widest = w;
            }
        }
        ui.field_x = 8 + widest + 8;
    }
    ui.field_w = ui.base.iw - ui.field_x - 8;
    /* The switches start under the fields; in a font too wide for the two
       of the first row side by side, at the window's left edge. */
    ui.sw_x = ui.field_x;
    if (ui.sw_x + (2 * (lh + 6)) + 16 +
            tg_gui_sendphoto_text_width(
                &ui.base, TG_STR(MSG_W_SEVERAL_ANSWERS),
                (unsigned long)strlen(TG_STR(MSG_W_SEVERAL_ANSWERS))) +
            tg_gui_sendphoto_text_width(
                &ui.base, TG_STR(MSG_W_PUBLIC_VOTES),
                (unsigned long)strlen(TG_STR(MSG_W_PUBLIC_VOTES))) >
        ui.base.iw - 8) {
        ui.sw_x = 8;
    }
    tg_gui_pollnew_repaint(&ui);
    ActivateWindow(ui.base.win);
    while (!done) {
        struct IntuiMessage *msg;

        TG_GUI_PHASE("panel wait");
        Wait(1UL << ui.base.win->UserPort->mp_SigBit);
        while ((msg = (struct IntuiMessage *)GetMsg(
                    ui.base.win->UserPort)) != 0) {
            ULONG cls = msg->Class;
            UWORD code = msg->Code;
            UWORD qual = msg->Qualifier;
            WORD mx = msg->MouseX;
            WORD my = msg->MouseY;
            int on_switch = ui.focus == TG_POLLNEW_F_MULTI(&ui) ||
                            ui.focus == TG_POLLNEW_F_PUBLIC(&ui) ||
                            ui.focus == TG_POLLNEW_F_QUIZ(&ui);
            int on_quiz = ui.focus == TG_POLLNEW_F_QUIZ(&ui) && draft->quiz;
            int create = 0;

            ReplyMsg((struct Message *)msg);
            if (cls == IDCMP_CLOSEWINDOW) {
                done = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                BeginRefresh(ui.base.win);
                tg_gui_pollnew_paint(&ui);
                EndRefresh(ui.base.win, TRUE);
            } else if (cls == IDCMP_INTUITICKS) {
                /* the caret, at the cadence of the composer's */
                if (++ui.base.tick_count >= 5 &&
                    tg_gui_pollnew_is_text(&ui, ui.focus)) {
                    ui.base.tick_count = 0;
                    ui.base.cursor_on = !ui.base.cursor_on;
                    tg_gui_pollnew_redraw(&ui, ui.focus, ui.focus);
                }
            } else if (cls == IDCMP_RAWKEY) {
                if (code == 0x4cU) { /* cursor up */
                    tg_gui_pollnew_focus(&ui, ui.focus - 1);
                } else if (code == 0x4dU) { /* cursor down */
                    tg_gui_pollnew_focus(&ui, ui.focus + 1);
                } else if (on_quiz && code == 0x4fU) { /* cursor left */
                    tg_gui_pollnew_right(&ui, draft->correct - 1);
                } else if (on_quiz && code == 0x4eU) { /* cursor right */
                    tg_gui_pollnew_right(&ui, draft->correct + 1);
                }
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code == 27U) {
                    done = 1;
                } else if (code == 9U) {
                    tg_gui_pollnew_focus(
                        &ui, ui.focus +
                             ((qual & (IEQUALIFIER_LSHIFT |
                                       IEQUALIFIER_RSHIFT)) != 0 ? -1 : 1));
                } else if (ui.focus == TG_POLLNEW_F_GO(&ui)) {
                    if (code == 13U || code == 32U) {
                        create = 1;
                    }
                } else if (on_switch) {
                    if (code == 32U) {
                        tg_gui_pollnew_toggle(&ui, ui.focus);
                    } else if (code == 13U) {
                        tg_gui_pollnew_focus(&ui, ui.focus + 1);
                    } else if (on_quiz && code >= '0' && code <= '9') {
                        /* the right answer by its number, 0 for the tenth */
                        int to = code == '0' ? 9 : (int)code - '1';

                        if (to < ui.rows) {
                            tg_gui_pollnew_right(&ui, to);
                        }
                    }
                } else if (code == 13U) {
                    tg_gui_pollnew_focus(&ui, ui.focus + 1);
                } else {
                    unsigned long limit;
                    char *text = tg_gui_pollnew_text(&ui, ui.focus, &limit);
                    unsigned long len = (unsigned long)strlen(text);

                    if (code == 8U) {
                        if (len > 0UL) {
                            text[len - 1UL] = '\0';
                        }
                    } else if (code >= 32U && code != 127U && len < limit) {
                        text[len] = (char)code;
                        text[len + 1UL] = '\0';
                    }
                    ui.base.cursor_on = 1;
                    if (ui.note != 0) {
                        ui.note = 0; /* being put right */
                        tg_gui_pollnew_redraw(&ui, ui.focus,
                                              TG_POLLNEW_F_GO(&ui));
                    } else {
                        tg_gui_pollnew_redraw(&ui, ui.focus, ui.focus);
                    }
                }
            } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                int ix = (int)mx - (int)ui.base.win->BorderLeft;
                int iy = (int)my - (int)ui.base.win->BorderTop;

                if (iy >= ui.btn_y && iy < ui.btn_y + lh + 8) {
                    if (ix >= ui.btn_x[0] && ix < ui.btn_x[0] + ui.btn_w[0]) {
                        create = 1;
                    } else if (ix >= ui.btn_x[1] &&
                               ix < ui.btn_x[1] + ui.btn_w[1]) {
                        done = 1;
                    }
                } else if (iy >= ui.sw_y && iy < ui.sw_y + ui.row_h) {
                    tg_gui_pollnew_toggle(&ui,
                                          ix < ui.sw_x2 - 8
                                              ? TG_POLLNEW_F_MULTI(&ui)
                                              : TG_POLLNEW_F_PUBLIC(&ui));
                } else if (iy >= ui.quiz_y && iy < ui.quiz_y + ui.row_h) {
                    if (draft->quiz && ix >= ui.ra_x[0] &&
                        ix < ui.ra_x[0] + ui.ra_w[0]) {
                        ui.focus = TG_POLLNEW_F_QUIZ(&ui);
                        tg_gui_pollnew_right(&ui, draft->correct - 1);
                    } else if (draft->quiz && ix >= ui.ra_x[1] &&
                               ix < ui.ra_x[1] + ui.ra_w[1]) {
                        ui.focus = TG_POLLNEW_F_QUIZ(&ui);
                        tg_gui_pollnew_right(&ui, draft->correct + 1);
                    } else {
                        tg_gui_pollnew_toggle(&ui, TG_POLLNEW_F_QUIZ(&ui));
                    }
                } else if (tg_gui_pollnew_has_why(&ui) && iy >= ui.why_y &&
                           iy < ui.why_y + ui.row_h) {
                    tg_gui_pollnew_focus(&ui, TG_POLLNEW_F_WHY(&ui));
                } else if (iy >= 8 && iy < 8 + (ui.rows + 1) * ui.row_h) {
                    int line = (iy - 8) / ui.row_h;

                    if (draft->quiz && line >= 1 && ix < ui.field_x) {
                        /* a click on an answer's label: the right one */
                        ui.focus = line;
                        tg_gui_pollnew_right(&ui, line - 1);
                    } else {
                        tg_gui_pollnew_focus(&ui, line);
                    }
                }
            }
            if (create) {
                int n = tg_gui_poll_draft_tidy(draft);

                if (n >= 2) {
                    result = 1;
                    done = 1;
                } else {
                    /* say what is missing, go to where it is put right */
                    ui.note = n == -1 ? TG_STR(MSG_W_A_POLL_NEEDS_A_QUESTION)
                              : n == -2 ? TG_STR(MSG_W_A_POLL_NEEDS_TWO_ANSWERS)
                                        : TG_STR(MSG_W_PICK_THE_QUIZ_S_RIGHT);
                    ui.focus = n == -1 ? 0
                               : n == -3 ? TG_POLLNEW_F_QUIZ(&ui)
                               : (draft->answers[0][0] != '\0' ? 2 : 1);
                    if (n == -2 && ui.focus > ui.rows) {
                        ui.focus = ui.rows;
                    }
                    if (draft->correct < 0 || draft->correct >= ui.rows) {
                        draft->correct = 0; /* its line is not shown */
                    }
                    ui.base.cursor_on = 1;
                    tg_gui_pollnew_repaint(&ui);
                }
            }
        }
    }
    CloseWindow(ui.base.win);
    return result;
}

/* "Create poll...": the dialog, then the poll into the open chat. What was
   typed is kept when Telegram refuses or cannot be reached, so that it can
   be sent again; it is cleared once sent or cancelled. 1 = sent. */
static int tg_gui_window_create_poll(tg_gui_state *state, struct Window *win,
                                     tg_gui_backend *backend)
{
    static tg_gui_poll_draft draft;
    static int keep = 0;
    const char *answers[TG_GUI_POLL_NEW_ANSWERS];
    char why[48];
    char line[96];
    unsigned long idx;
    int count;
    int rc;
    int k;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->chat_count <= 0 || state->selected_chat < 0 ||
        state->selected_chat >= state->chat_count) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
        tg_gui_window_paint(state, backend);
        return 0;
    }
    if (tg_gui_window_topic_needed(state, backend)) {
        return 0;
    }
    idx = tg_gui_open_chat_row(state) != 0 ? tg_gui_open_chat_row(state)->index
                                           : 0UL;
    /* Telegram takes polls in groups and channels (and in Saved Messages),
       not in a chat with one person. */
    if (idx != TG_GUI_SAVED_PEER_INDEX && tg_gui_session_chat_kind(idx) == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_POLLS_ARE_FOR_GROUPS_AND));
        tg_gui_window_paint(state, backend);
        return 0;
    }
    if (!keep) {
        memset(&draft, 0, sizeof(draft));
    }
    keep = 0;
    if (!tg_gui_window_poll_dialog((tg_gui_amiga_ctx *)backend->context, win,
                                   &draft)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_POLL_CANCELLED));
        tg_gui_window_paint(state, backend);
        return 0;
    }
    count = tg_gui_poll_draft_tidy(&draft);
    if (count < 2) {
        return 0; /* the dialog only says Create for a poll that is whole */
    }
    for (k = 0; k < count; ++k) {
        answers[k] = draft.answers[k];
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_SENDING_THE_POLL));
    tg_gui_window_paint_status(state, backend);
    why[0] = '\0';
    rc = tg_gui_session_poll_create(
        draft.question, answers, count,
        (draft.multiple ? TG_MTPROTO_POLL_NEW_MULTIPLE : 0U) |
            (draft.public_votes ? TG_MTPROTO_POLL_NEW_PUBLIC : 0U) |
            (draft.quiz ? TG_MTPROTO_POLL_NEW_QUIZ : 0U),
        draft.quiz ? draft.correct : -1, draft.why, why, sizeof(why), stdout);
    if (rc == 0) {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_POLL_SENT));
    } else {
        keep = 1; /* the menu item opens on the same texts */
        if (rc == 1 && why[0] != '\0') {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_POLL_NOT_SENT_30S), why);
        } else {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_POLL_NOT_SENT_CREATE_POLL));
        }
    }
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
    return rc == 0;
}

static void tg_gui_window_send_file(tg_gui_state *state, struct Window *win,
                                    tg_gui_backend *backend)
{
    tg_gui_window_send_file_mode(state, win, backend, 0);
}

static void tg_gui_window_send_photo(tg_gui_state *state, struct Window *win,
                                     tg_gui_backend *backend)
{
    tg_gui_window_send_file_mode(state, win, backend, 1);
}

/* Row menu, menubar and Del share the removal path. Removing a different row
   must leave the open conversation and its draft in front of the user. */
static void tg_gui_window_remove_chat(tg_gui_state *state,
                                       struct Window *win, int sel,
                                       tg_gui_backend *backend)
{
    unsigned long idx;
    int was_open;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open()) {
        return;
    }
    if (sel < 0 || sel >= state->chat_count) {
        return;
    }
    if (state->in_search || tg_gui_topics_listed(state)) {
        /* The rows are search results (a message id or a result number)
           or a forum's topics, not chats of the list. */
        return;
    }
    idx = state->chats[sel].index;
    was_open = sel == state->selected_chat;
    if (idx == 0UL) {
        tg_gui_log("remove: idx 0, ignored");
        return;
    }
    if (idx == TG_GUI_SAVED_PEER_INDEX) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_SAVED_MESSAGES_IS_ALWAYS_AVAILABLE));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_log("remove: begin (showing confirm)");
    if (tg_gui_amiga_confirm_remove(win, state->chats[sel].name) != 1) {
        return; /* cancelled */
    }
    if (tg_gui_session_remove_chat(idx, stdout) != 0) {
        /* Silent no-ops read as "stuck": say it and repaint instead. */
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REMOVE_THIS_CHAT));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (!was_open) {
        tg_gui_window_paint(state, backend);
        return;
    }
    /* remove_chat reprojected the sidebar (chat_count updated). Open a neighbour
       so the user is never left on the now-gone chat. */
    if (state->chat_count > 0) {
        int nsel = (sel < state->chat_count) ? sel : (state->chat_count - 1);
        tg_gui_window_open_selection(state, nsel, backend);
    } else {
        state->selected_chat = 0;
        state->message_count = 0;
        state->msg_gen++;
        state->title[0] = '\0';
        state->subtitle[0] = '\0';
        state->open_chat_valid = 0;
        tg_gui_window_paint(state, backend);
    }
}

/* Mute or Unmute from a chat's menu. The mute goes to Telegram, so the
   other devices follow and it holds after the chat list is read again;
   this machine's own mute (value->choice, kept in the notify file) is only
   what is left when Telegram cannot be reached, and what an older version
   set. A mute sent to Telegram asks for how long first: an hour, eight,
   or until it is taken back. Unmute clears both and asks nothing. Returns
   whether *value changed and wants saving. */
static int tg_gui_window_toggle_mute(tg_gui_state *state, struct Window *win,
                                     tg_gui_backend *backend,
                                     const tg_gui_chat *chat,
                                     tg_gui_notify_override *value)
{
    int here = value->choice == TG_GUI_NOTIFY_MUTE;
    int want = !(state->ctx_muted || here);
    int sent = 0;
    LONG how = 3L; /* 1 an hour, 2 eight hours, 3 for good */

    if (chat->index != TG_GUI_SAVED_PEER_INDEX && tg_gui_session_is_open()) {
        if (want) {
            struct EasyStruct es;

            /* The menu leaves the screen before the question. */
            tg_gui_window_paint(state, backend);
            es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
            es.es_Flags = 0UL;
            /* APTR: STRPTR on some systems, UBYTE * on others. */
            es.es_Title = (APTR)TG_STR(MSG_RQ_MUTE);
            es.es_TextFormat = (APTR)TG_STR(MSG_RQ_MUTE_THIS_CHAT_ON_EVERY);
            es.es_GadgetFormat =
                (APTR)TG_STR(MSG_RQ_FOR_1_HOUR_FOR_8);
            how = tg_gui_amiga_easyreq_args(win, &es);
            if (how == 0L) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_NOT_MUTED));
                return 0;
            }
            sent = (how == 3L
                        ? tg_gui_session_set_muted(chat->index, 1, stdout)
                        : tg_gui_session_mute_for(
                              chat->index, how == 1L ? 3600UL : 28800UL,
                              stdout)) == 0;
        } else {
            sent = tg_gui_session_set_muted(chat->index, 0, stdout) == 0;
        }
    }
    if (want) {
        if (sent) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               how == 1L ? TG_STR(MSG_ST_MUTED_FOR_1_HOUR_ON)
                               : how == 2L
                                     ? TG_STR(MSG_ST_MUTED_FOR_8_HOURS_ON)
                                     : TG_STR(MSG_ST_MUTED_ON_EVERY_DEVICE));
            return 0;
        }
        value->choice = TG_GUI_NOTIFY_MUTE;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           chat->index == TG_GUI_SAVED_PEER_INDEX
                               ? TG_STR(MSG_ST_MUTED)
                               : TG_STR(MSG_ST_MUTED_ON_THIS_MACHINE_ONLY));
        return 1;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       sent || chat->index == TG_GUI_SAVED_PEER_INDEX
                           ? TG_STR(MSG_ST_UNMUTED)
                           : (state->ctx_muted
                                  ? TG_STR(MSG_ST_COULD_NOT_UNMUTE_ON_TELEGRAM)
                                  : TG_STR(MSG_ST_UNMUTED)));
    if (here) {
        value->choice = TG_GUI_NOTIFY_DEFAULT;
        return 1;
    }
    return 0;
}

/* "Leave..." / "Delete chat..." of a chat's menu: takes the chat off the
   account on Telegram after asking, then off the list here. When it was the
   open chat a neighbour is opened, as after Remove chat. */
static void tg_gui_window_leave_chat(tg_gui_state *state, struct Window *win,
                                     int sel, tg_gui_backend *backend)
{
    char name[TG_GUI_NAME_MAX];
    unsigned long idx;
    int was_open;
    int kind;
    int choice;
    int both;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->in_search || sel < 0 || sel >= state->chat_count ||
        tg_gui_topics_listed(state)) {
        return;
    }
    idx = state->chats[sel].index;
    was_open = sel == state->selected_chat;
    if (idx == 0UL || idx == TG_GUI_SAVED_PEER_INDEX) {
        return;
    }
    tg_gui_window_copy(name, sizeof(name), state->chats[sel].name);
    kind = tg_gui_session_chat_kind(idx);
    if (kind < 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_READ_THIS_CHAT));
        tg_gui_window_paint(state, backend);
        return;
    }
    /* The menu this came from is closed: draw the window without it
       before the requester holds everything. */
    tg_gui_window_paint(state, backend);
    choice = tg_gui_amiga_confirm_leave(win, name, kind);
    if (choice == 0) {
        return; /* cancelled */
    }
    both = kind == 0 && choice == 1;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       kind == 0 ? TG_STR(MSG_ST_DELETING_THE_CHAT) : TG_STR(MSG_ST_LEAVING));
    tg_gui_window_paint(state, backend);
    if (tg_gui_session_leave_chat(idx, both, stdout) != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           kind == 0 ? TG_STR(MSG_ST_COULD_NOT_DELETE_IT_NETWORK)
                                     : TG_STR(MSG_ST_COULD_NOT_LEAVE_NETWORK));
        tg_gui_window_paint(state, backend);
        return;
    }
    state->nav_chat = -1;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       kind == 0 ? (both ? TG_STR(MSG_ST_CHAT_DELETED_FOR_BOTH)
                                         : TG_STR(MSG_ST_CHAT_DELETED_FOR_YOU_ONLY))
                                 : TG_STR(MSG_ST_LEFT));
    if (!was_open) {
        tg_gui_window_paint(state, backend);
        return;
    }
    if (state->chat_count > 0) {
        int nsel = (sel < state->chat_count) ? sel : (state->chat_count - 1);
        tg_gui_window_open_selection(state, nsel, backend);
    } else {
        state->selected_chat = 0;
        state->message_count = 0;
        state->msg_gen++;
        state->title[0] = '\0';
        state->subtitle[0] = '\0';
        state->open_chat_valid = 0;
        tg_gui_window_paint(state, backend);
    }
}

/* "Block..." / "Unblock" of a person's row menu. Telegram is asked first
   whether they are blocked, when the session does not know: the menu's
   word may be older than a block made on another device. Blocking is
   asked about; unblocking someone the menu named blocked is not. */
static void tg_gui_window_block_chat(tg_gui_state *state, struct Window *win,
                                     int sel, tg_gui_backend *backend)
{
    char name[TG_GUI_NAME_MAX];
    unsigned long idx;
    int offered_unblock = state->ctx_blocked;
    int blocked;
    int want;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->in_search || sel < 0 || sel >= state->chat_count ||
        tg_gui_topics_listed(state)) {
        return;
    }
    idx = state->chats[sel].index;
    if (idx == 0UL || idx == TG_GUI_SAVED_PEER_INDEX) {
        return;
    }
    tg_gui_window_copy(name, sizeof(name), state->chats[sel].name);
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_TELEGRAM));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    blocked = tg_gui_session_user_blocked(idx, 1, stdout);
    if (blocked < 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    want = !blocked;
    if (!(blocked && offered_unblock) &&
        !tg_gui_amiga_confirm_block(win, name, blocked)) {
        return; /* cancelled */
    }
    if (tg_gui_session_block_user(idx, want, stdout) != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           want ? TG_STR(MSG_ST_COULD_NOT_BLOCK)
                                : TG_STR(MSG_ST_COULD_NOT_UNBLOCK));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           want ? TG_STR(MSG_ST_BLOCKED_ON_TELEGRAM)
                                : TG_STR(MSG_ST_UNBLOCKED_ON_TELEGRAM));
    }
    tg_gui_window_paint(state, backend);
}

/* "Reload chat list", from the Chats menu: pages
   the dialog list again from the server. Blocking but bounded. */
static void tg_gui_window_reload_list(tg_gui_state *state,
                                      tg_gui_backend *backend)
{
    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open()) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_RELOADING_CHAT_LIST));
    tg_gui_window_paint(state, backend);
    if (tg_gui_session_reload_chat_list(stdout) == 0) {
        char rl[64];

        tg_locale_format(rl, sizeof(rl), TG_STR(MSG_ST_CHAT_LIST_RELOADED_D_CHATS), state->chat_count);
        tg_gui_window_copy(state->status, sizeof(state->status), rl);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_RELOAD_FAILED));
    }
    tg_gui_window_paint(state, backend);
}

/* Persist the last window GEOMETRY (size + position) to a small file next to
   the binary (Work:TGh, which survives a reboot) so a reopen restores the
   window exactly where the user left it -- the "pin the window" testers asked
   for. Format: "w h x y"; older files hold just "w h" and still load (position
   stays -1 = let Intuition place it), and older binaries reading a new file
   simply ignore the trailing x y. A roomier default on first run than the old
   600x380. The saved size is the inner one: a window dragged down to its
   320x200 minimum keeps a little less than that inside its borders, so the
   floor for a saved size sits below the minimum (it used to be 320x200 too,
   and the smallest window was never remembered). */
#define TG_GUI_GEOM_MIN_W 280
#define TG_GUI_GEOM_MIN_H 160
static void tg_gui_window_load_geom(int *w, int *h, int *x, int *y, int *own)
{
    FILE *f;
    int rw;
    int rh;
    int rx;
    int ry;
    int got;
    char tok[16];

    *w = 820;
    *h = 560;
    *x = -1; /* -1 = no saved position: Intuition picks the spot */
    *y = -1;
    *own = 0; /* opt-in: append " own" to the geometry line for an own screen */
    rw = 0;
    rh = 0;
    rx = -1;
    ry = -1;
    f = fopen("data/telegram-gui-win.txt", "r");
    if (f != 0) {
        got = fscanf(f, "%d %d %d %d", &rw, &rh, &rx, &ry);
        if (got >= 2 && rw >= TG_GUI_GEOM_MIN_W && rh >= TG_GUI_GEOM_MIN_H &&
            rw <= 4096 && rh <= 4096) {
            *w = rw;
            *h = rh;
            if (got == 4 && rx >= 0 && ry >= 0 && rx <= 8192 && ry <= 8192) {
                *x = rx;
                *y = ry;
            }
        }
        /* Optional trailing token: "own" = open on an own (private, cloned
           from Workbench) screen. The save path re-writes it, so the user's
           hand-added toggle survives; old binaries just never read this far. */
        if (fscanf(f, "%15s", tok) == 1 &&
            (strcmp(tok, "own") == 0 || strcmp(tok, "OWN") == 0)) {
            *own = 1;
        }
        fclose(f);
    }
}

static void tg_gui_window_save_geom(int w, int h, int x, int y, int own)
{
    FILE *f;

    if (w < TG_GUI_GEOM_MIN_W || h < TG_GUI_GEOM_MIN_H) {
        return;
    }
    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    (void)mkdir("data", 0777); /* best-effort; normally the launcher made it */
    f = tg_file_fopen_replace("data/telegram-gui-win.txt", "w");
    if (f != 0) {
        fprintf(f, "%d %d %d %d%s\n", w, h, x, y, own ? " own" : "");
        fclose(f);
    }
}

/* The file's icon selected in the drawer that opens: AmigaOS 3.5 and
   later and AmigaOS 4. The workbench.library of MorphOS (Ambient, 51.2)
   and of AROS (Wanderer) has ChangeWorkbenchSelectionA, but it only
   answers FALSE, even for a drawer already open: there the drawer opens
   as it is, without the wait for an answer that never comes. */
#if !defined(__MORPHOS__) && !defined(__AROS__)
#define TG_GUI_WB_SELECTS 1
#endif

#if defined(TG_GUI_WB_SELECTS)
/* Two names of the same file, as the file system takes them: letters in
   either case. */
static int tg_gui_wb_same_name(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; ++a, ++b) {
        char x = *a;
        char y = *b;

        if (x >= 'A' && x <= 'Z') {
            x = (char)(x + 32);
        }
        if (y >= 'A' && y <= 'Z') {
            y = (char)(y + 32);
        }
        if (x != y) {
            return 0;
        }
    }
    return *a == *b;
}

/* ChangeWorkbenchSelectionA asks this for every icon of the drawer: the
   file's (its name in h_Data) is selected, the others are not, as the
   desktop clients leave a folder they open on a file. */
static ULONG tg_gui_wb_pick(struct Hook *hook, APTR reserved,
                            struct IconSelectMsg *ism)
{
    const char *want = hook != 0 ? (const char *)hook->h_Data : 0;

    (void)reserved;
    if (want == 0 || ism == 0 || ism->ism_Name == 0) {
        return ISMACTION_Ignore;
    }
    return tg_gui_wb_same_name((const char *)ism->ism_Name, want)
               ? ISMACTION_Select
               : ISMACTION_Unselect;
}

/* The file's icon selected in its drawer, which the Workbench has just
   been asked to open (ChangeWorkbenchSelectionA, workbench.library 44).
   The window may take a moment to come: a few tries, a fifth of a second
   apart. A Workbench that cannot do it leaves the drawer open as it is. */
static void tg_gui_amiga_wb_select(const char *drawer, const char *name)
{
    struct Hook hook;
    int tries;
    int ok = 0;

    memset(&hook, 0, sizeof(hook));
#if defined(__amigaos3__)
    hook.h_Entry = (HOOKFUNC)HookEntry; /* registers in, C arguments out */
    hook.h_SubEntry = (HOOKFUNC)tg_gui_wb_pick;
#else
    hook.h_Entry = (HOOKFUNC)tg_gui_wb_pick; /* OS4: a C call */
#endif
    hook.h_Data = (APTR)name;
    for (tries = 0; tries < 5 && !ok; ++tries) {
        if (tries > 0) {
            Delay(10L);
        }
        ok = ChangeWorkbenchSelectionA((STRPTR)drawer, &hook, 0) ? 1 : 0;
    }
    tg_gui_log(ok ? "wb open: the file's icon selected"
                  : "wb open: no selection in the drawer");
}
#endif

#if defined(__amigaos3__)
/* What MultiView can show, for a Workbench too old to open files (3.0 and
   3.1): a file a datatype knows, other than a program or plain binary. */
static int tg_gui_amiga_multiview_shows(const char *path)
{
    struct DataType *dt;
    BPTR lock;
    int opened = 0;
    int shows = 0;

    if (DataTypesBase == 0) {
        DataTypesBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 39L);
        opened = DataTypesBase != 0;
    }
    if (DataTypesBase == 0) {
        return 0;
    }
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock != 0) {
        dt = ObtainDataTypeA(DTST_FILE, (APTR)lock, 0);
        if (dt != 0) {
            shows = dt->dtn_Header->dth_GroupID != GID_SYSTEM;
            ReleaseDataType(dt);
        }
        UnLock(lock);
    }
    if (opened) {
        CloseLibrary(DataTypesBase);
        DataTypesBase = 0;
    }
    return shows;
}
#endif

/* Hands a file to the Workbench as a double click on its icon would, or
   with `parent` its drawer, which opens as a window (workbench.library
   44, OpenWorkbenchObjectA: AmigaOS 3.5 and later, AmigaOS 4, MorphOS,
   AROS) with the file's icon selected where the Workbench does that
   (ChangeWorkbenchSelectionA: AmigaOS 3.5 and later, AmigaOS 4).
   The name goes as an absolute path: the Workbench does not share this
   program's current directory. The library base is the one this file
   shares with the drop support and the iconified wait: used as it is when
   one of them holds it, opened and closed here when not. 1 = the
   Workbench took it, -1 = a Workbench older than 44 (3.0, 3.1), 0 = it
   refused; the log says where it stopped. */
static int tg_gui_amiga_wb_open(const char *path, int parent)
{
    char full[256];
    char name[108];
    BPTR lock;
    int opened = 0;
    int ok = 0;
    /* A file without an icon shows only in a drawer that shows all its
       files (WBOPENA_Show, workbench.library 45; ignored before). */
    struct TagItem show_all[2];

    if (path == 0 || path[0] == '\0') {
        return 0;
    }
    tg_gui_window_copy(name, sizeof(name), (const char *)FilePart(
                                               (CONST_STRPTR)path));
    show_all[0].ti_Tag = TAG_DONE;
    show_all[0].ti_Data = 0;
    show_all[1].ti_Tag = TAG_DONE;
    show_all[1].ti_Data = 0;
#if defined(WBOPENA_Show) && defined(DDFLAGS_SHOWALL)
    if (parent && strlen(path) + 6U < sizeof(full)) {
        BPTR icon;

        sprintf(full, "%s.info", path);
        icon = Lock((CONST_STRPTR)full, ACCESS_READ);
        if (icon != 0) {
            UnLock(icon);
        } else {
            show_all[0].ti_Tag = WBOPENA_Show;
            show_all[0].ti_Data = DDFLAGS_SHOWALL;
        }
    }
#endif
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock == 0) {
        tg_gui_log("wb open: no lock on the file");
        return 0;
    }
    if (parent) {
        BPTR dir = ParentDir(lock);

        UnLock(lock);
        lock = dir;
        if (lock == 0) {
            tg_gui_log("wb open: the file has no drawer");
            return 0;
        }
    }
    if (!NameFromLock(lock, (STRPTR)full, (LONG)sizeof(full))) {
        UnLock(lock);
        tg_gui_log("wb open: path too long");
        return 0;
    }
    UnLock(lock);
    if (WorkbenchBase == 0) {
        WorkbenchBase = OpenLibrary((CONST_STRPTR)"workbench.library", 44L);
        opened = WorkbenchBase != 0;
    }
    if (WorkbenchBase == 0 || WorkbenchBase->lib_Version < 44) {
        tg_gui_log("wb open: workbench.library older than 44");
        ok = -1;
    } else {
#if defined(__amigaos4__)
        int got = 0;

        if (IWorkbench == 0) {
            IWorkbench = (struct WorkbenchIFace *)GetInterface(
                WorkbenchBase, "main", 1L, 0);
            got = IWorkbench != 0;
        }
        if (IWorkbench != 0) {
            ok = OpenWorkbenchObjectA((APTR)full, show_all) ? 1 : 0;
            if (ok && parent && name[0] != '\0') {
                tg_gui_amiga_wb_select(full, name);
            }
        }
        if (got) {
            DropInterface((struct Interface *)IWorkbench);
            IWorkbench = 0;
        }
#else
        ok = OpenWorkbenchObjectA((APTR)full, show_all) ? 1 : 0;
#if defined(TG_GUI_WB_SELECTS)
        if (ok && parent && name[0] != '\0') {
            tg_gui_amiga_wb_select(full, name);
        }
#endif
#endif
        tg_gui_log(ok ? "wb open: the Workbench took it"
                      : "wb open: the Workbench refused");
    }
    if (opened) {
        CloseLibrary(WorkbenchBase);
        WorkbenchBase = 0;
    }
    return ok;
}

/* "Saved in <path>" for the status line, which is short: the end of the
   path is what tells the file. */
static void tg_gui_window_status_saved_in(tg_gui_state *state,
                                          const char *path)
{
    char line[64];
    unsigned long n = (unsigned long)strlen(path);

    tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SAVED_IN_S_35S), n > 35UL ? "..." : "",
            n > 35UL ? path + (n - 35UL) : path);
    tg_gui_window_copy(state->status, sizeof(state->status), line);
}

static int tg_gui_window_run_player(const char *player, const char *path);

/* A file to open on a Workbench older than 44 (3.0, 3.1), which cannot open
   things for us: MultiView takes what a datatype shows. 1 = it started. */
static int tg_gui_window_multiview(const char *path)
{
#if defined(__amigaos3__)
    if (tg_gui_amiga_multiview_shows(path)) {
        return tg_gui_window_run_player("SYS:Utilities/MultiView", path);
    }
#else
    (void)path;
#endif
    return 0;
}

/* Open, or Show in drawer, on a message whose file a download from here
   saved. Opening runs a program, so one is opened only after asking; a
   Workbench that cannot open things for us gets told where the file is. */
static void tg_gui_window_file_open(tg_gui_state *state, struct Window *win,
                                    tg_gui_backend *backend,
                                    unsigned long message_id, int show)
{
    char path[200];
    int rc;

    if (!tg_gui_session_saved_path(message_id, path, sizeof(path))) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_THAT_FILE_IS_NO_LONGER));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (!show && tg_gui_session_file_is_program(path)) {
        struct EasyStruct es;
        LONG pick;

        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_RQ_OPEN_FILE);
        es.es_TextFormat =
            (APTR)TG_STR(MSG_RQ_THIS_FILE_IS_A_PROGRAM);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_RUN_SHOW_IN_DRAWER_CANCEL);
        pick = tg_gui_amiga_easyreq_args(win, &es);
        if (pick == 0) {
            tg_gui_window_paint(state, backend);
            return;
        }
        show = pick == 2;
    }
    rc = tg_gui_amiga_wb_open(path, show);
    if (rc == 1) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           show ? TG_STR(MSG_ST_ITS_DRAWER_IS_OPEN_ON)
                                : TG_STR(MSG_ST_HANDED_TO_THE_WORKBENCH));
    } else if (rc < 0 && !show && tg_gui_window_multiview(path)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_HANDED_TO_MULTIVIEW));
    } else {
        /* No Workbench that opens things (3.0, 3.1) and nothing MultiView
           shows, or the Workbench refused. */
        tg_gui_window_status_saved_in(state, path);
    }
    tg_gui_window_paint(state, backend);
}

/* The video waiting for its download to end before Play hands it on (its
   message id; 0 = none). One transfer runs at a time, so the download that
   ends is the one Play started. */
static unsigned long tg_gui_play_after = 0UL;

/* Hands `path` to the media player of the settings as a process of its own,
   so the window goes on while it plays; what the player prints goes to
   NIL:. 1 = it started. */
static int tg_gui_window_run_player(const char *player, const char *path)
{
    char cmd[(2 * TG_NOTIFY_SOUND_MAX) + 16];
    BPTR nil_in;
    BPTR nil_out;
    LONG rc;

    if (!tg_gui_player_command(cmd, sizeof(cmd), player, path)) {
        tg_gui_log("play: no command line for that player and file");
        return 0;
    }
    nil_in = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    nil_out = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    if (nil_in == 0 || nil_out == 0) {
        if (nil_in != 0) {
            Close(nil_in);
        }
        if (nil_out != 0) {
            Close(nil_out);
        }
        return 0;
    }
    /* Asynchronous: the system closes the two handles when the player
       ends; only a start that failed leaves them to us. */
    rc = SystemTags((STRPTR)cmd, SYS_Input, TG_GUI_TAG(nil_in), SYS_Output,
                    TG_GUI_TAG(nil_out), SYS_Asynch, TG_GUI_TAG(TRUE),
                    NP_StackSize, TG_GUI_TAG(262144L), TAG_DONE);
    if (rc == -1) {
        Close(nil_in);
        Close(nil_out);
        tg_gui_log("play: the player did not start");
        return 0;
    }
    tg_gui_log("play: handed to the player");
    return 1;
}

/* Play on a video or a sound that is here: to the player of the settings,
   or to the Workbench, which opens it with what the system has for it. A
   file that is in fact a program is not run. */
static void tg_gui_window_play_path(tg_gui_state *state,
                                    tg_gui_backend *backend, const char *path)
{
    if (tg_gui_session_file_is_program(path)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_THAT_FILE_IS_A_PROGRAM));
    } else if (state->video_player[0] != '\0') {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           tg_gui_window_run_player(state->video_player, path)
                               ? TG_STR(MSG_ST_HANDED_TO_THE_MEDIA_PLAYER)
                               : TG_STR(MSG_ST_THE_MEDIA_PLAYER_DID_NOT));
    } else {
        int rc = tg_gui_amiga_wb_open(path, 0);

        if (rc == 1) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_HANDED_TO_THE_WORKBENCH));
        } else if (rc < 0 && tg_gui_window_multiview(path)) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_HANDED_TO_MULTIVIEW));
        } else {
            /* No Workbench that opens things (3.0, 3.1) and nothing
               MultiView shows, or the Workbench refused. */
            tg_gui_window_status_saved_in(state, path);
        }
    }
    tg_gui_window_paint(state, backend);
}

/* Play on a video, voice or audio message: at once when its file is here,
   else after the download it starts now. */
static void tg_gui_window_video_play(tg_gui_state *state,
                                     tg_gui_backend *backend,
                                     unsigned long message_id)
{
    char path[200];
    int drc;

    if (tg_gui_session_saved_path(message_id, path, sizeof(path))) {
        tg_gui_window_play_path(state, backend, path);
    } else if (tg_gui_session_transfer_busy()) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
        tg_gui_window_paint(state, backend);
    } else if ((drc = tg_gui_session_transfer_start_download(message_id,
                                                             stdout)) == 0) {
        tg_gui_play_after = message_id;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_DOWNLOADING_TO_PLAY_ESC_CANCELS));
        tg_gui_window_paint(state, backend);
    } else {
        tg_gui_window_transfer_finished(state, backend, 1, drc,
                                        tg_gui_session_last_transfer_error());
    }
}

/* Sends the vote on the poll of message `m` of the open chat (the answers
   in `mask`; none takes the vote back) and says how it went. The message
   shows the result: Telegram's answer carries the votes. */
static void tg_gui_window_poll_vote(tg_gui_state *state,
                                    tg_gui_backend *backend,
                                    const tg_gui_message *m,
                                    unsigned long mask)
{
    char why[48];
    int rc;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       mask != 0UL ? TG_STR(MSG_ST_VOTING) : TG_STR(MSG_ST_TAKING_THE_VOTE_BACK));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_poll_vote(m->id, m->poll_id_hi, m->poll_id_lo, mask,
                                  why, sizeof(why), stdout);
    if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           mask != 0UL ? TG_STR(MSG_ST_VOTED) : TG_STR(MSG_ST_VOTE_TAKEN_BACK));
    } else if (rc == 1) {
        char line[96]; /* the status line is shorter: cut on the copy */

        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_VOTE_REFUSED_32S),
                why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
    tg_gui_window_paint(state, backend);
}

/* ENTER or Send on an edit. 1 = the edit is over: saved, or the text is
   what the composer was given, and then nothing is sent (Telegram would
   refuse it as not modified). 0 = Telegram did not take it: the caller
   leaves the text in the composer and the edit open, so that nothing
   typed is lost. */
static int tg_gui_window_save_edit(tg_gui_state *state)
{
    static char before[TG_GUI_MSG_TEXT_MAX];
    int i;

    if (strlen(state->input) >= sizeof(before)) {
        return 0; /* an edit stays one message: Telegram would refuse it */
    }
    for (i = 0; i < state->message_count; ++i) {
        if (state->messages[i].id == state->edit_to_id) {
            (void)tg_gui_edit_text(state, state->messages[i].text, before,
                                   sizeof(before));
            if (strcmp(before, state->input) == 0) {
                return 1;
            }
            break;
        }
    }
    return tg_gui_session_edit(state->input, state->edit_to_id, stdout) == 0;
}

/* What the status line says when an edit was not saved. */
static const char *tg_gui_window_edit_refused(const tg_gui_state *state)
{
    return strlen(state->input) >= TG_GUI_MSG_TEXT_MAX
               ? TG_STR(MSG_ST_EDIT_TOO_LONG)
               : TG_STR(MSG_ST_EDIT_NOT_SAVED);
}

/* Stop poll: asked first, since a stopped poll stays stopped. */
/* "Who voted..." on a poll with public votes: Telegram is asked for the
   voters, and a requester lists them under each answer. */
static void tg_gui_window_poll_voters(tg_gui_state *state, struct Window *win,
                                      tg_gui_backend *backend,
                                      const tg_gui_message *m)
{
    static char got[TG_MTPROTO_POLL_QUESTION_MAX + 2 +
                    TG_MTPROTO_POLL_VOTERS_TEXT_MAX];
    static char body[sizeof(got) + 320]; /* an emoticon outgrows its pair */
    struct EasyStruct es;
    char why[48];
    int max_lines;
    int rc;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_WHO_VOTED));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    rc = tg_gui_session_poll_voters(m->id, m->poll_id_hi, m->poll_id_lo,
                                    56UL, got, sizeof(got), why, sizeof(why),
                                    stdout);
    if (rc != 0) {
        char line[96]; /* the status line is shorter: cut on the copy */

        if (rc == 1 && strcmp(why, "POLL_VOTE_REQUIRED") == 0) {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_VOTE_FIRST_THEN_TELEGRAM_SAYS));
        } else if (rc == 1) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                    why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
        } else {
            tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        }
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint(state, backend);
        return;
    }
    /* As many lines as the screen can hold under a title and over a
       button, with room to spare. */
    max_lines = 12;
    if (win->WScreen != 0 && win->WScreen->RastPort.TxHeight > 0) {
        max_lines = ((int)win->WScreen->Height /
                     (int)win->WScreen->RastPort.TxHeight) - 8;
    }
    if (max_lines < 6) {
        max_lines = 6;
    }
    tg_gui_requester_text(body, sizeof(body), got, max_lines);
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_WHO_VOTED);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_OK);
    (void)tg_gui_amiga_easyreq_args(win, &es);
}

/* Translate: Telegram puts someone else's message in the language this
   client speaks, and a requester shows it. */
static void tg_gui_window_translate(tg_gui_state *state, struct Window *win,
                                    tg_gui_backend *backend,
                                    const tg_gui_message *m)
{
    static char got[TG_GUI_MSG_TEXT_MAX];
    static char lines[sizeof(got) + 256];
    static char body[sizeof(lines) + 512];
    struct EasyStruct es;
    char why[48];
    int max_lines;
    int rc;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_TRANSLATING));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    rc = tg_gui_session_translate(m->id, got, sizeof(got), why, sizeof(why),
                                  stdout);
    if (rc != 0) {
        char line[96]; /* the status line is shorter: cut on the copy */

        if (rc == 1 && why[0] != '\0') {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
        } else {
            tg_gui_window_copy(line, sizeof(line),
                               TG_STR(MSG_ST_COULD_NOT_TRANSLATE));
        }
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint(state, backend);
        return;
    }
    max_lines = 12;
    if (win->WScreen != 0 && win->WScreen->RastPort.TxHeight > 0) {
        max_lines = ((int)win->WScreen->Height /
                     (int)win->WScreen->RastPort.TxHeight) - 8;
    }
    if (max_lines < 6) {
        max_lines = 6;
    }
    tg_gui_wrap_text(lines, sizeof(lines), got, 60);
    tg_gui_requester_text(body, sizeof(body), lines, max_lines);
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_TRANSLATION);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_OK);
    (void)tg_gui_amiga_easyreq_args(win, &es);
}

/* A click on a link to a public chat on Telegram opens that chat here, at
   the message the link names. 1 = opened here; 0 = no such link, or
   Telegram did not find the chat: the browser gets the link then. */
static int tg_gui_window_open_tme(tg_gui_state *state,
                                  tg_gui_backend *backend, const char *url)
{
    char name[40];
    unsigned long message_id = 0UL;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        !tg_gui_tme_link(url, name, sizeof(name), &message_id)) {
        return 0;
    }
    tg_gui_chat_touched = 1;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_OPENING_THE_CHAT));
    tg_gui_window_paint(state, backend);
    if (tg_gui_session_open_username(name, message_id, stdout) != 0) {
        return 0;
    }
    state->nav_chat = -1;
    if (message_id == 0UL) {
        state->selected_msg = -1;
        state->transcript_scroll = 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
    return 1;
}

/* Comments...: the comments of a channel's post take the transcript, and
   what is written there is a comment. ESC comes back to the post. */
static void tg_gui_window_open_comments(tg_gui_state *state,
                                        tg_gui_backend *backend,
                                        unsigned long message_id)
{
    char why[48];
    int rc;

    tg_gui_chat_touched = 1;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_OPENING_THE_COMMENTS));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    rc = tg_gui_session_open_comments(message_id, why, sizeof(why), stdout);
    if (rc == 0) {
        state->nav_chat = -1;
        state->selected_msg = -1;
        state->transcript_scroll = 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       rc == 0 ? TG_STR(MSG_ST_COMMENTS_ESC_GOES_BACK)
                               : (rc == 1
                                      ? TG_STR(MSG_ST_THIS_POST_TAKES_NO_COMMENTS)
                                      : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK)));
    tg_gui_window_paint(state, backend);
}

static void tg_gui_window_comments_back(tg_gui_state *state,
                                        tg_gui_backend *backend)
{
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_BACK_TO_THE_CHANNEL));
    tg_gui_window_paint(state, backend);
    if (tg_gui_session_comments_back(stdout) > 0) {
        state->nav_chat = -1;
        state->transcript_scroll = 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
    tg_gui_window_paint(state, backend);
}

/* A bot's button chosen from the menu: pressed, and what comes of it
   shown. The bot's word goes on the status line, or in a requester when
   the bot wants it read; a link is opened after a question, because the
   button's label does not say where it leads; a text goes to the
   clipboard. */
static void tg_gui_window_key_press(tg_gui_state *state, struct Window *win,
                                    tg_gui_backend *backend, int index)
{
    static char got[768];
    static char lines[sizeof(got) + 32];
    static char body[sizeof(lines) + 400];
    struct EasyStruct es;
    unsigned long i;
    unsigned long o;
    unsigned long n;
    int what;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_THE_BOT));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    what = tg_gui_session_key_press(index, got, sizeof(got), stdout);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    if (what == TG_GUI_KEY_ALERT) {
        tg_gui_requester_text(body, sizeof(body), got, 12);
        tg_gui_window_copy(state->status, sizeof(state->status), "");
        tg_gui_window_paint(state, backend);
        /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
        es.es_Title = (APTR)TG_STR(MSG_RQ_THE_BOT_SAYS);
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_OK);
        (void)tg_gui_amiga_easyreq_args(win, &es);
        return;
    }
    if (what == TG_GUI_KEY_LINK && tg_gui_window_open_tme(state, backend, got)) {
        /* a chat or a post on Telegram: opened here */
        tg_gui_window_paint(state, backend);
        return;
    }
    if (what == TG_GUI_KEY_LINK && tg_gui_link_app_only(got)) {
        /* tg://...: the browser would not know it */
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_ONLY_TELEGRAM_S_APPS_OPEN));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (what == TG_GUI_KEY_LINK) {
        /* the link, sixty letters a line: a requester does not wrap */
        o = 0UL;
        for (i = 0UL; got[i] != '\0' && o + 2UL < sizeof(lines); ++i) {
            if (i != 0UL && i % 60UL == 0UL) {
                lines[o++] = '\n';
            }
            lines[o++] = got[i];
        }
        lines[o] = '\0';
        tg_gui_window_copy(body, sizeof(body),
                           TG_STR(MSG_W_THE_BUTTON_OPENS_THIS_LINK));
        n = (unsigned long)strlen(body);
        tg_gui_requester_text(body + n, sizeof(body) - n, lines, 8);
        tg_gui_window_copy(state->status, sizeof(state->status), "");
        tg_gui_window_paint(state, backend);
        es.es_Title = (APTR)TG_STR(MSG_RQ_OPEN_LINK);
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_OPEN_CANCEL);
        if (tg_gui_amiga_easyreq_args(win, &es) != 1L) {
            return; /* cancelled */
        }
        /* as a link in a message: the browser, or the clipboard when no
           OpenURL/URLOpen command is around */
        if (tg_platform_open_url(got) == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_OPENING_URL_IN_THE_BROWSER));
        } else if (tg_gui_clip_write_text(got)) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_URL_COPIED_NO_OPENURL_COMMAND));
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_COULD_NOT_OPEN_THE_URL));
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    if (what == TG_GUI_KEY_SAY) {
        tg_gui_window_copy(state->status, sizeof(state->status), got);
    } else if (what == TG_GUI_KEY_COPY) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           tg_gui_clip_write_text(got)
                               ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                               : TG_STR(MSG_ST_COPY_FAILED));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           what == TG_GUI_KEY_DONE
                               ? TG_STR(MSG_ST_BUTTON_PRESSED)
                           : what == TG_GUI_KEY_UNSERVED
                               ? TG_STR(MSG_ST_BUTTON_NEEDS_TELEGRAM_APP)
                               : TG_STR(MSG_ST_THE_BOT_DID_NOT_ANSWER));
    }
    tg_gui_window_paint(state, backend);
}

/* My profile...: one's own names and bio as Telegram has them, and a
   way to change either; what Telegram says goes on the status line. */
static void tg_gui_window_profile(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                  tg_gui_backend *backend)
{
    static char first[96];
    static char last[96];
    static char about[256];
    static char body[640];
    static char shown_about[300];
    static char shown_first[200];
    static char shown_last[200];
    struct EasyStruct es;
    LONG r;
    int rc;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open()) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_YOUR_PROFILE));
    tg_gui_window_paint(state, backend);
    if (tg_gui_session_profile(first, sizeof(first), last, sizeof(last),
                               about, sizeof(about), stdout) != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    /* every text through the helper: a '%' in a name too is doubled */
    tg_gui_requester_text(shown_first, sizeof(shown_first), first, 1);
    tg_gui_requester_text(shown_last, sizeof(shown_last), last, 1);
    tg_gui_requester_text(shown_about, sizeof(shown_about), about, 4);
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_PROFILE_NAME_S_S_BIO_S),
                     shown_first, shown_last, shown_about);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_MY_PROFILE);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_NAME_BIO_CLOSE);
    r = tg_gui_amiga_easyreq_args(ctx->window, &es);
    if (r == 1L) {
        if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_RQ_MY_PROFILE),
                                       TG_STR(MSG_W_YOUR_NAME_AS_OTHERS_SEE),
                                       TG_STR(MSG_W_FIRST_NAME),
                                       TG_STR(MSG_W_CHANGE), first,
                                       64UL) ||
            first[0] == '\0' ||
            !tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_RQ_MY_PROFILE),
                                       TG_STR(MSG_W_YOUR_NAME_AS_OTHERS_SEE),
                                       TG_STR(MSG_W_LAST_NAME),
                                       TG_STR(MSG_W_CHANGE), last, 64UL)) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_set_profile(first, last, 0, stdout);
    } else if (r == 2L) {
        if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_RQ_MY_PROFILE),
                                       TG_STR(MSG_W_A_FEW_WORDS_ABOUT_YOU),
                                       TG_STR(MSG_W_BIO), TG_STR(MSG_W_CHANGE),
                                       about, 141UL)) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_set_profile(0, 0, about, stdout);
    } else {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       rc == 0 ? TG_STR(MSG_ST_PROFILE_CHANGED)
                       : rc == 3 ? TG_STR(MSG_ST_THE_BIO_IS_TOO_LONG)
                                 : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    tg_gui_window_paint(state, backend);
}

/* "Contact..." of a person's row menu: Telegram says whether they are in
   this account's contacts. One who is can be renamed there or taken out;
   one who is not is put in, under the names Telegram has for them unless
   others are typed, after a question about seeing this account's number
   (no, unless the answer is yes). */
static void tg_gui_window_contact_chat(tg_gui_state *state,
                                       tg_gui_amiga_ctx *ctx, int sel,
                                       tg_gui_backend *backend)
{
    static char first[96];
    static char last[96];
    static char shown[200];
    static char body[320];
    char why[48];
    char line[80];
    struct EasyStruct es;
    unsigned long idx;
    LONG r;
    int contact;
    int share = 0;
    int rc;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->in_search || sel < 0 || sel >= state->chat_count ||
        tg_gui_topics_listed(state)) {
        return;
    }
    idx = state->chats[sel].index;
    if (idx == 0UL || idx == TG_GUI_SAVED_PEER_INDEX) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_TELEGRAM));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    contact = tg_gui_session_contact_get(idx, first, sizeof(first), last,
                                         sizeof(last), stdout);
    if (contact < 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    /* the name as the list shows it, a '%' doubled for the requester */
    tg_gui_requester_text(shown, sizeof(shown), state->chats[sel].name, 1);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_CONTACT);
    if (contact) {
        tg_locale_format(body, sizeof(body),
                         TG_STR(MSG_W_S_IS_IN_YOUR_CONTACTS), shown);
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_RENAME_REMOVE_CANCEL);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        if (r == 2L) {
            rc = tg_gui_session_contact_set(idx, 0, 0, 0, why, sizeof(why),
                                            stdout);
            if (rc == 1) {
                tg_locale_format(line, sizeof(line),
                                 TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
            }
            tg_gui_window_copy(
                state->status, sizeof(state->status),
                rc == 0 ? TG_STR(MSG_ST_NO_LONGER_IN_YOUR_CONTACTS)
                : rc == 1 ? line : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
            tg_gui_window_paint(state, backend);
            return;
        }
        if (r != 1L) {
            return; /* cancelled */
        }
    }
    if (!tg_gui_window_text_dialog(ctx, ctx->window, TG_STR(MSG_RQ_CONTACT),
                                   TG_STR(MSG_W_THE_NAME_IN_YOUR_CONTACTS),
                                   TG_STR(MSG_W_FIRST_NAME),
                                   contact ? TG_STR(MSG_W_RENAME)
                                           : TG_STR(MSG_W_ADD),
                                   first, 64UL) ||
        first[0] == '\0' ||
        !tg_gui_window_text_dialog(ctx, ctx->window, TG_STR(MSG_RQ_CONTACT),
                                   TG_STR(MSG_W_THE_NAME_IN_YOUR_CONTACTS),
                                   TG_STR(MSG_W_LAST_NAME),
                                   contact ? TG_STR(MSG_W_RENAME)
                                           : TG_STR(MSG_W_ADD),
                                   last, 64UL)) {
        tg_gui_window_paint(state, backend);
        return;
    }
    if (!contact) {
        tg_locale_format(body, sizeof(body),
                         TG_STR(MSG_W_LET_S_SEE_YOUR_PHONE), shown);
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_YES_NO);
        share = tg_gui_amiga_easyreq_args(ctx->window, &es) == 1L;
    }
    rc = tg_gui_session_contact_set(idx, first, last, share, why, sizeof(why),
                                    stdout);
    if (rc == 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       rc == 0 ? (contact
                                      ? TG_STR(MSG_ST_RENAMED_IN_YOUR_CONTACTS)
                                      : TG_STR(MSG_ST_NOW_IN_YOUR_CONTACTS))
                       : rc == 1 ? line
                                 : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    tg_gui_window_paint(state, backend);
}

static void tg_gui_window_load_search_results(tg_gui_state *state);

/* Contacts...: the account's address book in the sidebar, by name, the
   way the results of a search stand there: a click opens the chat, ESC
   goes back to the chats. */
static void tg_gui_window_contacts(tg_gui_state *state,
                                   tg_gui_backend *backend)
{
    int n;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->forward_pick_active) {
        return;
    }
    if (state->archive_view) {
        /* the address book is no part of the Archive: out of it first, or
           a contact opened from here would leave the Archive on show */
        tg_gui_session_set_archive_view(0);
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_YOUR_CONTACTS));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_contacts_run(stdout);
    if (n <= 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                                 : TG_STR(MSG_ST_THIS_ACCOUNT_HAS_NO));
        tg_gui_window_paint(state, backend);
        return;
    }
    state->in_filter = 0;
    state->search_active = 1; /* ESC goes back, as from a search */
    state->msg_search_active = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    tg_gui_window_load_search_results(state);
    for (n = 0; n < state->chat_count; ++n) {
        state->chats[n].contact_row = 1; /* their own menu */
    }
    if (tg_gui_session_contacts_total() > (unsigned long)state->chat_count) {
        /* a big address book: the first ones by name, and how many */
        char line[96];

        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_FIRST_D_OF_LU_CONTACTS),
                         state->chat_count, tg_gui_session_contacts_total());
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_YOUR_CONTACTS_CLICK_ONE));
    }
    tg_gui_window_paint(state, backend);
}

/* A row of the address book, its menu: Open chat opens it as a click
   does; Contact... and Block... first put the person in the chat cache
   (which draws the chat list again: the address book's rows come back),
   then work as on a chat's row. After Contact... the address book is read
   again, the status line kept. */
static void tg_gui_window_contact_row(tg_gui_state *state,
                                      tg_gui_amiga_ctx *ctx, int ci, int it,
                                      tg_gui_backend *backend)
{
    char said[sizeof(((tg_gui_state *)0)->status)];
    unsigned long idx = 0UL;
    int k;

    if (ci < 0 || ci >= state->chat_count || !state->in_search) {
        return;
    }
    if (it == TG_GUI_CTX_CONTACT_OPEN) {
        state->in_search = 0;
        state->search_active = 0;
        state->msg_search_active = 0;
        state->search_query[0] = '\0';
        tg_gui_chat_touched = 1;
        (void)tg_gui_session_search_open_result(ci, stdout);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (tg_gui_session_search_cache_result(ci, &idx, stdout) != 0 ||
        idx == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        tg_gui_window_paint(state, backend);
        return;
    }
    /* the chat list was drawn over the address book: its rows back */
    tg_gui_window_load_search_results(state);
    for (k = 0; k < state->chat_count; ++k) {
        state->chats[k].contact_row = 1;
    }
    if (ci >= state->chat_count) {
        return;
    }
    state->chats[ci].index = idx; /* the chat's number, for the moment */
    state->in_search = 0;
    if (it == TG_GUI_CTX_CHAT_CONTACT) {
        tg_gui_window_contact_chat(state, ctx, ci, backend);
    } else {
        tg_gui_window_block_chat(state, ctx->window, ci, backend);
    }
    state->in_search = 1;
    state->chats[ci].index = (unsigned long)(ci + 1);
    if (it == TG_GUI_CTX_CHAT_CONTACT) {
        memcpy(said, state->status, sizeof(said));
        tg_gui_window_contacts(state, backend);
        memcpy(state->status, said, sizeof(said));
    }
    tg_gui_window_paint(state, backend);
}

/* Send later...: the composer's text waits on Telegram until a time typed
   in a box ("21:30", "28/11 21:30", "28/11/2026 21:30"). A time that
   cannot be read, or has passed, is said on the status line and the text
   stays in the composer. */
static void tg_gui_window_send_later(tg_gui_state *state,
                                     tg_gui_amiga_ctx *ctx,
                                     tg_gui_backend *backend)
{
    static char typed[32];
    char shown[24];
    char line[96];
    unsigned long when = 0UL;
    int r;

    if (state->input[0] == '\0') {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_WRITE_THE_MESSAGE_THEN_SEND));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_session_later_suggest(typed, sizeof(typed));
    if (!tg_gui_window_text_dialog(ctx, ctx->window, TG_STR(MSG_W_SEND_LATER),
                                   TG_STR(MSG_W_WHEN_IT_GOES),
                                   TG_STR(MSG_W_TIME), TG_STR(MSG_G_SEND),
                                   typed, sizeof(typed)) ||
        typed[0] == '\0') {
        tg_gui_window_paint(state, backend);
        return;
    }
    r = tg_gui_session_later_when(typed, &when, shown, sizeof(shown));
    if (r != 1) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           r == 0 ? TG_STR(MSG_ST_WRITE_THE_TIME_AS)
                                  : TG_STR(MSG_ST_THAT_TIME_HAS_PASSED));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_session_send_at(when);
    r = tg_gui_window_send_input(state, 0);
    tg_gui_session_send_at(0UL);
    if (r == 0) {
        state->input[0] = '\0';
        state->input_caret = 0;
        state->history_pos = -1;
        state->history_draft[0] = '\0';
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SCHEDULED_FOR_S),
                         shown);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    }
    tg_gui_window_paint(state, backend);
}

/* Scheduled...: the open chat's messages that wait for their time take
   the paperclip's menu; none, or no answer, is said on the status line. */
static void tg_gui_window_scheduled(tg_gui_state *state,
                                    tg_gui_backend *backend, int lh)
{
    int n;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_THE_SCHEDULED));
    tg_gui_window_paint(state, backend);
    state->poll_mask = 0UL;
    state->poll_multiple = 0;
    n = tg_gui_session_later_list(&state->poll_items[0][0],
                                  TG_GUI_POLL_ITEM_LEN, TG_GUI_POLL_ITEMS_MAX,
                                  stdout);
    if (n > 0) {
        state->poll_item_count = n;
        tg_gui_scheduled_menu_open(state, lh);
        state->ctx_w = tg_gui_context_menu_measure(state, backend);
        tg_gui_window_copy(state->status, sizeof(state->status), "");
    } else {
        state->poll_item_count = 0;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n == 0 ? TG_STR(MSG_ST_NO_SCHEDULED_MESSAGES)
                                  : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

/* Sticker... (gifs 0) and GIF... (gifs 1): what Telegram keeps for the
   account, read now, takes the paperclip's menu; the GIFs end with From a
   file..., which opens the file requester (a .gif goes as a GIF). */
static void tg_gui_window_media(tg_gui_state *state, tg_gui_backend *backend,
                                int lh, int gifs)
{
    static char label[TG_GUI_POLL_ITEM_LEN * 3];
    char latin[TG_GUI_POLL_ITEM_LEN * 2];
    int max = gifs ? TG_GUI_POLL_ITEMS_MAX - 1 : TG_GUI_POLL_ITEMS_MAX;
    int n;
    int k;

    if (!tg_gui_session_is_open() ||
        tg_gui_session_current_peer_index() == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       gifs ? TG_STR(MSG_ST_READING_GIFS)
                            : TG_STR(MSG_ST_READING_STICKERS));
    tg_gui_window_paint(state, backend);
    state->poll_mask = 0UL;
    state->poll_multiple = 0;
    state->poll_item_count = 0;
    n = tg_gui_session_media_list(gifs, stdout);
    if ((n < 0 && !gifs) || (n == 0 && !gifs)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n == -2 ? TG_STR(MSG_ST_LIST_TOO_BIG)
                           : n < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                                   : TG_STR(MSG_ST_NO_STICKERS));
        return;
    }
    /* GIFs whose list did not come still have From a file... */
    for (k = 0; k < n && k < max; ++k) {
        tg_gui_session_media_label(k, gifs, label, sizeof(label));
        tg_gui_driver_text_from_utf8(latin, sizeof(latin), label);
        /* the menu draws text: an emoji pair becomes its emoticon */
        tg_gui_emoji_expand_pairs(state->poll_items[k], TG_GUI_POLL_ITEM_LEN,
                                  latin);
    }
    if (gifs) {
        tg_gui_window_copy(state->poll_items[k], TG_GUI_POLL_ITEM_LEN,
                           TG_STR(MSG_G_GIF_FROM_FILE));
        ++k;
    }
    state->poll_item_count = k;
    tg_gui_media_menu_open(state, lh, gifs ? 6 : 5);
    state->ctx_w = tg_gui_context_menu_measure(state, backend);
    tg_gui_window_copy(state->status, sizeof(state->status),
                       n == -2 ? TG_STR(MSG_ST_LIST_TOO_BIG)
                       : n < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                               : "");
}

/* One of them picked: it goes to the open chat. 1 = sent (the chat reads
   it back). */
static int tg_gui_window_media_pick(tg_gui_state *state,
                                    struct Window *win,
                                    tg_gui_backend *backend, int index,
                                    int gifs)
{
    char why[48];
    char line[96];
    int rc;

    if (index < 0 || index >= state->poll_item_count) {
        return 0;
    }
    if (gifs && index == state->poll_item_count - 1) {
        tg_gui_window_paint(state, backend);
        tg_gui_window_send_file(state, win, backend);
        return 0;
    }
    rc = tg_gui_session_media_send(index, why, sizeof(why), stdout);
    if (rc == 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc != 0 ? TG_STR(MSG_ST_COULD_NOT_SEND_IT)
                           : gifs  ? TG_STR(MSG_ST_GIF_SENT)
                                   : TG_STR(MSG_ST_STICKER_SENT));
    }
    return rc == 0;
}

/* Location...: a place typed as "latitude, longitude" in degrees goes to
   the open chat as a point on Telegram's map. 1 = sent. */
static int tg_gui_window_location(tg_gui_state *state, tg_gui_amiga_ctx *ctx)
{
    static char typed[48];
    char why[48];
    char line[96];
    long lat = 0L;
    long lon = 0L;
    int rc;

    if (!tg_gui_session_is_open() ||
        tg_gui_session_current_peer_index() == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
        return 0;
    }
    if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                   TG_STR(MSG_W_SEND_A_LOCATION),
                                   TG_STR(MSG_W_LOCATION_PROMPT),
                                   TG_STR(MSG_W_PLACE), TG_STR(MSG_G_SEND),
                                   typed, sizeof(typed)) ||
        typed[0] == '\0') {
        return 0;
    }
    if (!tg_mtproto_parse_coordinates(typed, &lat, &lon)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_WRITE_COORDINATES));
        return 0;
    }
    rc = tg_gui_session_send_location(lat, lon, why, sizeof(why), stdout);
    if (rc == 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc != 0 ? TG_STR(MSG_ST_COULD_NOT_SEND_IT)
                                   : TG_STR(MSG_ST_LOCATION_SENT));
    }
    return rc == 0;
}

/* Send this sticker / Send this GIF: the received one goes again from
   this account, a copy without "Forwarded from". 1 = sent. */
static int tg_gui_window_resend(tg_gui_state *state,
                                const tg_gui_message *m)
{
    char line[96];
    int rc = tg_gui_session_resend(m->id, stdout);

    if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           m->resend_kind == 1 ? TG_STR(MSG_ST_STICKER_SENT)
                                               : TG_STR(MSG_ST_GIF_SENT));
    } else {
        const char *why = tg_gui_session_last_action_error();

        if (why != 0 && why[0] != '\0') {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
            tg_gui_window_copy(state->status, sizeof(state->status), line);
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_COULD_NOT_SEND_IT));
        }
    }
    return rc == 0;
}

/* One scheduled message picked from that menu: sent at once, deleted, or
   left as it is. */
static void tg_gui_window_scheduled_pick(tg_gui_state *state,
                                         struct Window *win,
                                         tg_gui_backend *backend, int index)
{
    static char body[TG_GUI_POLL_ITEM_LEN * 2];
    struct EasyStruct es;
    LONG r;
    int rc;

    if (index < 0 || index >= state->poll_item_count) {
        return;
    }
    tg_gui_requester_text(body, sizeof(body), state->poll_items[index], 4);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_SCHEDULED_MESSAGE);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_SEND_NOW_DELETE_CANCEL);
    r = tg_gui_amiga_easyreq_args(win, &es);
    if (r != 1L && r != 2L) {
        return; /* left as it is */
    }
    rc = tg_gui_session_later_act(index, r == 1L, stdout);
    tg_gui_window_copy(state->status, sizeof(state->status),
                       rc != 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                       : r == 1L ? TG_STR(MSG_ST_SCHEDULED_SENT_NOW)
                                 : TG_STR(MSG_ST_SCHEDULED_DELETED));
    tg_gui_window_paint(state, backend);
}

/* Who read...: asks Telegram who read this message of the user's own and
   shows the answer, or says on the status line why there is none. */
static void tg_gui_window_who_read(tg_gui_state *state, struct Window *win,
                                   tg_gui_backend *backend,
                                   const tg_gui_message *m)
{
    static char got[1024];
    static char body[sizeof(got) + 320]; /* an emoticon outgrows its pair */
    struct EasyStruct es;
    char why[48];
    int max_lines;
    int rc;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_WHO_READ));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    rc = tg_gui_session_who_read(m->id, got, sizeof(got), why, sizeof(why),
                                 stdout);
    if (rc != 0) {
        char line[96]; /* the status line is shorter: cut on the copy */

        if (rc == 1 && strcmp(why, "CHAT_TOO_BIG") == 0) {
            tg_gui_window_copy(line, sizeof(line),
                               TG_STR(MSG_ST_WHO_READ_SMALL_GROUPS));
        } else if (rc == 1 && (strcmp(why, "MSG_TOO_OLD") == 0 ||
                               strcmp(why, "MESSAGE_TOO_OLD") == 0)) {
            tg_gui_window_copy(line, sizeof(line),
                               TG_STR(MSG_ST_WHO_READ_ONE_WEEK));
        } else if (rc == 1) {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                             why[0] != '\0' ? why
                                            : TG_STR(MSG_ST_NO_REASON_GIVEN));
        } else {
            tg_gui_window_copy(line, sizeof(line),
                               TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        }
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint(state, backend);
        return;
    }
    max_lines = 12;
    if (win->WScreen != 0 && win->WScreen->RastPort.TxHeight > 0) {
        max_lines = ((int)win->WScreen->Height /
                     (int)win->WScreen->RastPort.TxHeight) - 8;
    }
    if (max_lines < 6) {
        max_lines = 6;
    }
    tg_gui_requester_text(body, sizeof(body), got, max_lines);
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_WHO_READ);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_OK);
    (void)tg_gui_amiga_easyreq_args(win, &es);
}

/* 1 when this build can offer its WEBP datatype to this system: the
   release pinned its files, the system is one the datatype is built for
   (AROS has a webp.datatype of its own) and its picture.datatype can hand
   a true-colour picture to this program. */
static int tg_gui_window_webp_offer_ready(void)
{
#if defined(__AROS__)
    return 0;
#else
    return sizeof(TG_WEBP_DT_SHA256) == 65U &&
           sizeof(TG_WEBP_DT_DESC_SHA256) == 65U && tg_image_dt_truecolor();
#endif
}

/* The WEBP datatype, fetched from the channel and installed: asked for
   with the "Sticker pictures" line of the settings on a system that has
   none. The requester says what is written where before anything is
   fetched; what happens after is all or none (see
   tg_gui_session_install_channel_files). */
static void tg_gui_window_webp_install(tg_gui_state *state,
                                       struct Window *win,
                                       tg_gui_backend *backend)
{
    static const tg_gui_channel_install items[2] = {
        { TG_WEBP_DT_NAME, TG_WEBP_DT_SIZE, TG_WEBP_DT_SHA256,
          "data/webp-datatype.tmp", "SYS:Classes/DataTypes/webp.datatype" },
        { TG_WEBP_DT_DESC_NAME, TG_WEBP_DT_DESC_SIZE, TG_WEBP_DT_DESC_SHA256,
          "data/webp-descriptor.tmp", "DEVS:DataTypes/WebP" }
    };
    static char body[768];
    const char *channel = TG_WEBP_DT_CHANNEL;
    struct EasyStruct es;
    char from[96];
    char why[96];
    char line[96]; /* the status line is shorter: cut on the copy */
    int rc;

    if (channel[0] != '\0') {
        tg_locale_format(from, sizeof(from), TG_STR(MSG_RQ_WEBP_FROM_CHANNEL),
                         channel);
    } else {
        tg_gui_window_copy(from, sizeof(from), TG_STR(MSG_ST_THIS_ACCOUNT_S_SAVED_MESSAGES));
    }
    tg_locale_format(body, sizeof(body), TG_STR(MSG_RQ_WEBP_OFFER),
                     ((unsigned long)TG_WEBP_DT_SIZE + 1023UL) / 1024UL, from,
                     items[0].target, items[1].target);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_STICKER_PICTURES);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_INSTALL_CANCEL);
    if (tg_gui_amiga_easyreq_cancel_args(win, &es) != 1L) {
        tg_gui_log("webp: the datatype was offered and declined");
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_FETCHING_THE_WEBP_DATATYPE));
    tg_gui_window_paint(state, backend);
    (void)mkdir("data", 0777);
    rc = tg_gui_session_install_channel_files(channel, items, 2U, why,
                                              sizeof(why), stdout);
    if (rc == 0) {
        (void)tg_image_dt_refresh();
        state->sticker_can = tg_image_dt_reads_webp();
        tg_mtproto_set_sticker_stills(state->stickers && state->sticker_can);
        tg_gui_log(state->sticker_can
                       ? "webp: datatype installed, it reads WEBP"
                       : "webp: datatype installed, not seen yet");
        tg_gui_window_copy(line, sizeof(line), state->sticker_can
                         ? TG_STR(MSG_ST_WEBP_DATATYPE_INSTALLED_STICKERS_ARE)
                         : TG_STR(MSG_ST_DATATYPE_INSTALLED_RESTART_TO_SEE));
    } else if (rc == TG_GUI_INSTALL_EXISTS || rc == TG_GUI_INSTALL_WRITE) {
        tg_locale_format(body, sizeof(body),
                         rc == TG_GUI_INSTALL_EXISTS
                             ? TG_STR(MSG_RQ_WEBP_EXISTS)
                             : TG_STR(MSG_RQ_WEBP_UNWRITABLE),
                         why);
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_THE_WEBP_DATATYPE_WAS_NOT));
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint(state, backend);
        tg_gui_amiga_easyreq(win, TG_STR(MSG_RQ_STICKER_PICTURES), body);
    } else if (rc == 1) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
    } else if (rc == 3) {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_THE_WEBP_DATATYPE_IS_NOT));
    } else if (rc == 4) {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_NOT_THE_FILE_EXPECTED_NOTHING));
    } else {
        tg_gui_window_copy(line, sizeof(line), TG_STR(MSG_ST_COULD_NOT_FETCH_THE_WEBP));
    }
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
}

/* The translation into the language of the Locale preferences, fetched
   from the update channel (the "Language..." line of the settings): the
   requester says where it comes from and where it goes before anything is
   fetched; the catalog shows from the next start, since the menus and the
   panels took their texts when the window opened. */
static void tg_gui_window_language_fetch(tg_gui_state *state,
                                         struct Window *win,
                                         tg_gui_backend *backend)
{
    static char body[512];
    struct EasyStruct es;
    char want[48];
    char language[32];
    char why[96];
    char line[96]; /* the status line is shorter: cut on the copy */
    int rc;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_LANGUAGE);
    if (!tg_locale_wanted(0, want, sizeof(want))) {
        tg_gui_amiga_easyreq(win, TG_STR(MSG_RQ_LANGUAGE),
                             TG_STR(MSG_RQ_LANG_CHOOSE_IN_LOCALE));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_locale_format(body, sizeof(body), TG_STR(MSG_RQ_LANG_FETCH),
                     "@" TG_UPDATE_FILES_CHANNEL);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_INSTALL_CANCEL);
    if (tg_gui_amiga_easyreq_cancel_args(win, &es) != 1L) {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_FETCHING_THE_TRANSLATION));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_language_fetch(language, why, sizeof(why), stdout);
    if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status), "");
        tg_gui_window_paint(state, backend);
        tg_locale_format(body, sizeof(body), TG_STR(MSG_RQ_LANG_INSTALLED),
                         language);
        tg_gui_amiga_easyreq(win, TG_STR(MSG_RQ_LANGUAGE), body);
        tg_gui_window_paint(state, backend);
        return;
    }
    if (rc == 7) {
        tg_gui_window_copy(line, sizeof(line), "");
        tg_gui_amiga_easyreq(win, TG_STR(MSG_RQ_LANGUAGE),
                             TG_STR(MSG_RQ_LANG_CHOOSE_IN_LOCALE));
    } else if (rc == 3) {
        tg_gui_window_copy(line, sizeof(line),
                           TG_STR(MSG_ST_NO_TRANSLATION_INTO_YOUR_LANGUAGE));
    } else if (rc == 1) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
    } else if (why[0] != '\0') {
        tg_gui_window_copy(line, sizeof(line), why);
    } else {
        tg_gui_window_copy(line, sizeof(line),
                           TG_STR(MSG_ST_THE_TRANSLATION_WAS_NOT_INSTALLED));
    }
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
}

static void tg_gui_window_poll_stop(tg_gui_state *state, struct Window *win,
                                    tg_gui_backend *backend,
                                    const tg_gui_message *m)
{
    struct EasyStruct es;
    unsigned long message_id = m->id;
    unsigned long poll_hi = m->poll_id_hi;
    unsigned long poll_lo = m->poll_id_lo;
    char why[48];
    int rc;

    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_STOP_POLL);
    es.es_TextFormat = (APTR)TG_STR(MSG_RQ_STOP_THIS_POLL_NOBODY_CAN);
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_STOP_POLL_CANCEL);
    if (tg_gui_amiga_easyreq_args(win, &es) != 1) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_STOPPING_THE_POLL));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_poll_stop(message_id, poll_hi, poll_lo, why,
                                  sizeof(why), stdout);
    if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_POLL_STOPPED));
    } else if (rc == 1) {
        char line[96]; /* the status line is shorter: cut on the copy */

        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_NOT_STOPPED_32S),
                why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
    tg_gui_window_paint(state, backend);
}

/* Recompute the '@' mention popup after a composer edit or caret move: token
   under the caret (tg_gui_mention_token) -> the people of the open group it
   begins (the session knows them). Selection resets to the top match on every
   refresh so the popup always answers "what will ENTER insert" at a glance. */
static void tg_gui_window_mention_refresh(tg_gui_state *state)
{
    int start = 0;
    int plen;
    char prefix[TG_GUI_MENTION_LEN];

    state->mention_active = 0;
    state->mention_count = 0;
    state->mention_sel = 0;
    state->mention_top = 0;
    if (state->input[0] == '\0') {
        /* Nothing left of what was written: nor of who was named in it. */
        tg_gui_session_mentions_forget();
    }
    if (!state->composing || state->mode != TG_GUI_MODE_CHAT ||
        !tg_gui_session_is_open()) {
        return;
    }
    plen = tg_gui_mention_token(state->input, state->input_caret, &start);
    if (plen < 0 || plen >= (int)sizeof(prefix)) {
        return;
    }
    memcpy(prefix, state->input + start + 1, (unsigned long)plen);
    prefix[plen] = '\0';
    state->mention_count = tg_gui_session_mention_candidates(
        prefix, &state->mention_items[0][0], TG_GUI_MENTION_LEN,
        TG_GUI_MENTION_MAX, stdout);
    if (state->mention_count > 0) {
        state->mention_active = 1;
        state->mention_start = start;
    }
}

/* Replace the '@'-token under the caret with what mentions the person
   picked, "@username " or their first name when they have no username (the
   session ties the name to them when the message goes), and place the caret
   after the space; closes the popup. Bounded by the input buffer. */
static void tg_gui_window_mention_complete(tg_gui_state *state)
{
    static char out[TG_GUI_INPUT_MAX]; /* the whole composer: off the stack */
    char ins[TG_GUI_MENTION_LEN];
    unsigned long o = 0UL;
    unsigned long caret;
    int i;
    const char *u;

    if (!state->mention_active || state->mention_sel < 0 ||
        state->mention_sel >= state->mention_count ||
        !tg_gui_session_mention_pick(state->mention_sel, ins, sizeof(ins))) {
        return;
    }
    /* head, up to the '@' */
    for (i = 0; i < state->mention_start && o + 1UL < sizeof(out); ++i) {
        out[o++] = state->input[i];
    }
    u = ins;
    while (*u != '\0' && o + 1UL < sizeof(out)) {
        out[o++] = *u++;
    }
    if (o + 1UL < sizeof(out)) {
        out[o++] = ' ';
    }
    caret = o;
    /* tail: whatever followed the caret */
    u = state->input + state->input_caret;
    while (*u != '\0' && o + 1UL < sizeof(out)) {
        out[o++] = *u++;
    }
    out[o] = '\0';
    tg_gui_window_copy(state->input, sizeof(state->input), out);
    if (caret > (unsigned long)strlen(state->input)) {
        caret = (unsigned long)strlen(state->input);
    }
    state->input_caret = (int)caret;
    state->in_sel_active = 0; /* the rebuilt input invalidates a selection */
    state->mention_active = 0;
    state->mention_count = 0;
}

/* Deletes the composer's selected range, moving the caret to its start.
   1 = a selection was consumed (callers repaint / then insert); 0 = none. */
static int tg_gui_window_input_delete_sel(tg_gui_state *state)
{
    unsigned long n;
    long a;
    long b;
    long lo;
    long hi;

    if (!state->in_sel_active) {
        return 0;
    }
    state->in_sel_active = 0;
    n = (unsigned long)strlen(state->input);
    a = (long)state->in_sel_anchor;
    b = (long)state->input_caret;
    lo = a < b ? a : b;
    hi = a > b ? a : b;
    if (lo < 0) {
        lo = 0;
    }
    if (hi > (long)n) {
        hi = (long)n;
    }
    if (hi <= lo) {
        return 0;
    }
    memmove(&state->input[lo], &state->input[hi],
            n - (unsigned long)hi + 1UL);
    state->input_caret = (int)lo;
    return 1;
}

/* Load the last online search's openable results into the sidebar list so the
   existing renderer + click hit-test present them as a picker. chats[] is
   restored from the cache (tg_gui_session_refresh_chats) on cancel/open. */
static void tg_gui_window_load_search_results(tg_gui_state *state)
{
    int n;
    int k;

    n = tg_gui_session_search_count();
    if (n > TG_GUI_MAX_CHATS) {
        n = TG_GUI_MAX_CHATS;
    }
    for (k = 0; k < n; ++k) {
        /* the row from scratch: it was a chat's, and that chat's pin or
           mute mark is not the result's */
        tg_gui_chat_set_search_result(&state->chats[k],
                                      tg_gui_session_search_name(k), k);
        (void)tg_gui_session_search_peer(k, &state->chats[k].avatar_hi,
                                         &state->chats[k].avatar_lo);
    }
    state->chat_count = n;
    state->selected_chat = 0;
    state->in_search = 1;
}

/* Case-insensitive substring match, ASCII folding only: chat names are
   Latin-1 here and the query comes from the same keyboard. */
static int tg_gui_window_name_matches(const char *name, const char *q)
{
    unsigned long nl = (unsigned long)strlen(name);
    unsigned long ql = (unsigned long)strlen(q);
    unsigned long i;
    unsigned long j;

    if (ql == 0UL) {
        return 1;
    }
    if (ql > nl) {
        return 0;
    }
    for (i = 0UL; i + ql <= nl; ++i) {
        for (j = 0UL; j < ql; ++j) {
            char a = name[i + j];
            char b = q[j];

            if (a >= 'A' && a <= 'Z') {
                a = (char)(a + 32);
            }
            if (b >= 'A' && b <= 'Z') {
                b = (char)(b + 32);
            }
            if (a != b) {
                break;
            }
        }
        if (j == ql) {
            return 1;
        }
    }
    return 0;
}

/* Local-FIRST search (asked twice by the community): every keystroke filters
   the sidebar from the local cache -- instant even on a 68030, no network.
   The final row ("Search Telegram...", index 0 = not a real chat) is the
   explicit gateway to the online contacts.search. */
static void tg_gui_window_filter_chats(tg_gui_state *state,
                                       tg_gui_backend *backend)
{
    int i;
    int k;
    int local_count;

    if (state->search_query[0] == '\0') {
        if (state->in_filter || state->in_search) {
            state->in_filter = 0;
            state->in_search = 0;
            tg_gui_session_refresh_chats();
        }
        /* Empty box: full local list, plus a "Browse all chats..." row ON TOP
           (0.0.8) -- ENTER right away lists every dialog from the server,
           hidden chats included: the way back when the exact name escapes
           you. With a query the online row sits at the BOTTOM as before. */
        if (state->search_active && state->chat_count < TG_GUI_MAX_CHATS) {
            tg_gui_chat *row;
            int m;

            for (m = state->chat_count; m > 0; --m) {
                state->chats[m] = state->chats[m - 1];
            }
            row = &state->chats[0];
            memset(row, 0, sizeof(*row));
            tg_gui_window_copy(row->name, sizeof(row->name),
                               TG_STR(MSG_W_BROWSE_ALL_CHATS));
            row->initials[0] = '>';
            row->initials[1] = '\0';
            row->index = 0UL; /* the marker: not a chat, go online */
            state->chat_count += 1;
            state->selected_chat = 0;
            state->nav_chat = -1;
            state->chat_scroll = 0;
            state->in_filter = 1;
            tg_gui_window_copy(
                state->status, sizeof(state->status),
                state->forward_pick_active
                    ? TG_STR(MSG_ST_CHOOSE_A_CHAT_TYPE_OR)
                    : TG_STR(MSG_ST_ENTER_LISTS_ALL_YOUR_CHATS));
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    state->in_search = 0;
    /* The filter sees the complete cache, including rows hidden from the normal
       sidebar. Hidden names carry a local marker supplied by the session. */
    tg_gui_session_show_filterable_chats();
    k = 0;
    for (i = 0; i < state->chat_count; ++i) {
        if (tg_gui_window_name_matches(state->chats[i].name,
                                       state->search_query)) {
            if (k != i) {
                state->chats[k] = state->chats[i];
            }
            ++k;
        }
    }
    local_count = k;
    if (k < TG_GUI_MAX_CHATS) {
        tg_gui_chat *row = &state->chats[k];

        memset(row, 0, sizeof(*row));
        tg_gui_window_copy(row->name, sizeof(row->name),
                           TG_STR(MSG_W_SEARCH_TELEGRAM));
        row->initials[0] = '>';
        row->initials[1] = '\0';
        row->index = 0UL; /* the marker: not a chat, go online */
        ++k;
    }
    state->chat_count = k;
    state->selected_chat = 0; /* first match (or the online row) */
    state->nav_chat = -1;
    state->chat_scroll = 0;
    state->in_filter = 1;
    {
        char st[64];

        if (state->forward_pick_active) {
            tg_locale_format(st, sizeof(st), TG_STR(MSG_ST_D_LOCAL_ENTER_FORWARDS_LAST),
                    local_count);
        } else {
            tg_locale_format(st, sizeof(st), TG_STR(MSG_ST_D_LOCAL_ARROWS_ENTER_LAST),
                    local_count);
        }
        tg_gui_window_copy(state->status, sizeof(state->status), st);
    }
    tg_gui_window_paint(state, backend);
}

/* Leave the search UI, restore the real list and open the chat whose
   peer-cache index is `want` (the filtered rows keep their real index). */
static void tg_gui_window_open_by_index(tg_gui_state *state,
                                        tg_gui_backend *backend,
                                        unsigned long want)
{
    int i;

    state->in_filter = 0;
    state->in_search = 0;
    state->search_active = 0;
    state->msg_search_active = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    tg_gui_session_topics_leave(); /* a chat, not a forum's topic */
    (void)tg_gui_session_unhide_chat(want, stdout);
    tg_gui_session_refresh_chats();
    for (i = 0; i < state->chat_count; ++i) {
        if (state->chats[i].index == want) {
            tg_gui_window_open_selection(state, i, backend);
            return;
        }
    }
    tg_gui_window_paint(state, backend); /* gone from cache: plain list */
}

/* Put the real sidebar back after the temporary forward-destination picker.
   The MTProto session and transcript never left the source peer; reselect its
   public cache row because refreshing the projection resets selected_chat. */
static void tg_gui_window_forward_restore(tg_gui_state *state)
{
    unsigned long source_index;
    int i;

    source_index = state->forward_source_index;
    state->forward_pick_active = 0;
    state->forward_many = 0;
    state->forward_message_id = 0UL;
    state->forward_source_index = 0UL;
    state->in_filter = 0;
    state->in_search = 0;
    state->search_active = 0;
    state->msg_search_active = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    state->nav_chat = -1;
    tg_gui_session_refresh_chats();
    for (i = 0; i < state->chat_count; ++i) {
        if (state->chats[i].index == source_index) {
            state->selected_chat = i;
            state->chat_scroll_to_sel = 1;
            break;
        }
    }
}

/* Complete a destination choice while the source chat remains open. */
static void tg_gui_window_forward_to_index(tg_gui_state *state,
                                           tg_gui_backend *backend,
                                           unsigned long destination_index,
                                           const char *destination_name)
{
    char name[TG_GUI_NAME_MAX];
    unsigned long message_id;
    int rc;

    tg_gui_window_copy(name, sizeof(name), destination_name);
    message_id = state->forward_message_id;
    if (state->forward_many) {
        /* The selected messages, oldest first, in one request. */
        static unsigned long many[TG_GUI_MAX_MESSAGES];
        int n = tg_gui_pick_ids(state, many, TG_GUI_MAX_MESSAGES,
                                TG_GUI_PICK_ALL);

        rc = n > 0 ? tg_gui_session_forward_list(many, n, destination_index,
                                                 stdout)
                   : 2;
        tg_gui_window_forward_restore(state);
        if (rc == 0) {
            char line[96]; /* the status line is shorter: cut on the copy */

            tg_gui_pick_end(state);
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_FORWARDED_D_TO_32S), n, name);
            tg_gui_window_copy(state->status, sizeof(state->status), line);
            tg_gui_window_paint(state, backend);
            return;
        }
    } else {
        rc = tg_gui_session_forward(message_id, destination_index, stdout);
        tg_gui_window_forward_restore(state);
    }
    if (rc == 0) {
        tg_locale_format(state->status, sizeof(state->status), TG_STR(MSG_ST_FORWARDED_TO_32S), name);
    } else {
        const char *why = tg_gui_session_last_action_error();

        if (why != 0 && why[0] != '\0') {
            tg_locale_format(state->status, sizeof(state->status), TG_STR(MSG_ST_FORWARD_FAILED_30S), why);
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_COULD_NOT_FORWARD_MESSAGE));
        }
    }
    tg_gui_window_paint(state, backend);
}

static void tg_gui_window_forward_online_result(tg_gui_state *state,
                                                tg_gui_backend *backend,
                                                int result_index)
{
    char name[TG_GUI_NAME_MAX];
    unsigned long destination_index;
    const char *found_name;

    found_name = tg_gui_session_search_name(result_index);
    tg_gui_window_copy(name, sizeof(name), found_name);
    destination_index = 0UL;
    if (tg_gui_session_search_cache_result(result_index, &destination_index,
                                           stdout) != 0 ||
        destination_index == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_USE_THAT_DESTINATION));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_forward_to_index(state, backend, destination_index, name);
}

static void tg_gui_window_begin_forward_pick(tg_gui_state *state,
                                             tg_gui_backend *backend,
                                             unsigned long message_id)
{
    unsigned long source_index;

    source_index = tg_gui_session_current_peer_index();
    if (source_index == 0UL || message_id == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_START_FORWARDING));
        tg_gui_window_paint(state, backend);
        return;
    }
    state->forward_pick_active = 1;
    state->forward_many = 0;
    state->forward_message_id = message_id;
    state->forward_source_index = source_index;
    state->composing = 0;
    state->in_filter = 0;
    state->in_search = 0;
    state->search_active = 1;
    state->msg_search_active = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    state->nav_chat = -1;
    state->cursor_on = 1;
    tg_gui_session_refresh_chats();
    tg_gui_window_filter_chats(state, backend);
}

/* The selected messages are to be forwarded: the usual destination picker,
   which then sends them all. */
static void tg_gui_window_pick_forward(tg_gui_state *state,
                                       tg_gui_backend *backend)
{
    static unsigned long many[TG_GUI_MAX_MESSAGES];
    int n = tg_gui_pick_ids(state, many, TG_GUI_MAX_MESSAGES,
                            TG_GUI_PICK_ALL);

    if (n <= 0) {
        return;
    }
    tg_gui_window_begin_forward_pick(state, backend, many[0]);
    if (state->forward_pick_active) {
        state->forward_many = 1;
    }
}

/* The selected messages are to be deleted, after one confirmation for
   them all. This account's own go for everyone, as Delete does for one.
   Someone else's go from this account only in a private chat, and in a
   group are hidden here, as Hide message does for one: Telegram lets
   nobody delete them for the others. */
static void tg_gui_window_pick_delete(tg_gui_state *state, struct Window *win,
                                      tg_gui_backend *backend)
{
    static unsigned long own[TG_GUI_MAX_MESSAGES];
    static unsigned long others[TG_GUI_MAX_MESSAGES];
    struct EasyStruct es;
    char body[400];
    int n_own = tg_gui_pick_ids(state, own, TG_GUI_MAX_MESSAGES,
                                TG_GUI_PICK_OWN);
    int n_others = tg_gui_pick_ids(state, others, TG_GUI_MAX_MESSAGES,
                                   TG_GUI_PICK_OTHERS);
    int is_group =
        tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) > 0;
    const char *other = 0;
    int failed = 0;
    int k;

    if (n_own + n_others <= 0) {
        return;
    }
    if (tg_gui_window_chat_is_private(state, &other)) {
        /* A chat with one person: all of them the same way, for both or
           for this account alone, in one request. */
        static unsigned long all[TG_GUI_MAX_MESSAGES];
        int n_all = tg_gui_pick_ids(state, all, TG_GUI_MAX_MESSAGES,
                                    TG_GUI_PICK_ALL);
        int both;

        tg_locale_format(body, sizeof(body),
                         n_all == 1 ? TG_STR(MSG_RQ_DELETE_MESSAGES_ASK_1)
                                    : TG_STR(MSG_RQ_DELETE_MESSAGES_ASK),
                         n_all);
        both = tg_gui_amiga_ask_both_sides(win, TG_STR(MSG_RQ_DELETE_MESSAGES),
                                           body, other);
        if (both < 0) {
            return; /* the selection stays as it was */
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_DELETING));
        tg_gui_window_paint(state, backend);
        failed = tg_gui_session_delete_list(all, n_all, both, stdout) != 0;
        tg_gui_pick_end(state);
        if (failed) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_THE_MESSAGES_COULD_NOT_BE));
        } else {
            tg_locale_format(state->status, sizeof(state->status),
                             n_all == 1
                                 ? (both ? TG_STR(MSG_ST_MESSAGE_DELETED_BOTH_1)
                                         : TG_STR(MSG_ST_MESSAGE_DELETED_1))
                                 : (both ? TG_STR(MSG_ST_MESSAGES_DELETED_BOTH)
                                         : TG_STR(MSG_ST_MESSAGES_DELETED)),
                             n_all);
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    if (n_others == 0) {
        tg_locale_format(body, sizeof(body),
                         n_own == 1 ? TG_STR(MSG_RQ_DELETE_FOR_EVERYONE_1)
                                    : TG_STR(MSG_RQ_DELETE_FOR_EVERYONE),
                         n_own);
    } else if (is_group && n_own == 0) {
        tg_locale_format(body, sizeof(body),
                         n_others == 1 ? TG_STR(MSG_RQ_HIDE_OTHERS_1)
                                       : TG_STR(MSG_RQ_HIDE_OTHERS),
                         n_others);
    } else if (is_group) {
        tg_locale_format(body, sizeof(body), TG_STR(MSG_ST_DELETE_D_OF_YOUR_MESSAGES),
                n_own, n_others);
    } else {
        tg_locale_format(body, sizeof(body),
                         n_own + n_others == 1 ? TG_STR(MSG_RQ_DELETE_MIXED_1)
                                               : TG_STR(MSG_RQ_DELETE_MIXED),
                         n_own + n_others);
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems and UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_DELETE_MESSAGES);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_DELETE_CANCEL);
    if (tg_gui_amiga_easyreq_args(win, &es) == 0) {
        return; /* the selection stays as it was */
    }
    tg_gui_window_copy(state->status, sizeof(state->status), TG_STR(MSG_ST_DELETING));
    tg_gui_window_paint(state, backend);
    if (n_own > 0 && tg_gui_session_delete_list(own, n_own, 1, stdout) != 0) {
        failed = 1;
    }
    if (n_others > 0 && is_group) {
        for (k = 0; k < n_others; ++k) {
            if (tg_gui_session_hide(others[k], stdout) != 0) {
                failed = 1;
            }
        }
    } else if (n_others > 0 &&
               tg_gui_session_delete_list(others, n_others, 0, stdout) != 0) {
        failed = 1;
    }
    tg_gui_pick_end(state);
    if (failed) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_SOME_MESSAGES_COULD_NOT_BE));
    } else {
        tg_locale_format(state->status, sizeof(state->status),
                         n_own + n_others == 1 ? TG_STR(MSG_ST_MESSAGE_DELETED_1)
                                               : TG_STR(MSG_ST_MESSAGES_DELETED),
                         n_own + n_others);
    }
    tg_gui_window_paint(state, backend);
}

/* Run an online search for the current query and show the matches in the sidebar
   as a picker (click one to open). With auto_open_single, a lone match opens
   straight away -- that is what ENTER wants; the as-you-type debounce passes 0 so
   it never opens behind the user's back while typing. Restores the real chat list
   when the query is empty or yields nothing. */
static void tg_gui_window_run_search(tg_gui_state *state, tg_gui_backend *backend,
                                     int auto_open_single)
{
    int cnt;

    state->in_filter = 0; /* the sidebar is about to show ONLINE results */
    /* An empty query is no longer a no-op: it is the browse mode (list ALL
       my dialogs from the server, hidden ones included). */
    tg_gui_window_copy(
        state->status, sizeof(state->status),
        state->forward_pick_active
            ? (state->search_query[0] == '\0' ? TG_STR(MSG_ST_LISTING_DESTINATIONS)
                                               : TG_STR(MSG_ST_SEARCHING_DESTINATIONS))
            : (state->search_query[0] == '\0' ? TG_STR(MSG_ST_LISTING_YOUR_CHATS)
                                               : TG_STR(MSG_ST_SEARCHING_TELEGRAM)));
    tg_gui_window_paint(state, backend);
    cnt = tg_gui_session_search_run(state->search_query, stdout);
    if (cnt == 1 && auto_open_single) {
        if (state->forward_pick_active) {
            tg_gui_window_forward_online_result(state, backend, 0);
            return;
        } else {
            /* Out of the search before the chat opens, as a click on a
               result does: a forum found this way puts its topics in the
               sidebar only once the sidebar no longer holds the hits. */
            state->in_search = 0;
            state->search_active = 0;
            state->msg_search_active = 0;
            state->search_query[0] = '\0';
            (void)tg_gui_session_search_open_result(0, stdout);
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
        }
    } else if (cnt >= 1) {
        /* Show the matches in the sidebar; keep the search box focused so ESC
           cancels and more typing refines. The user clicks a result to open it. */
        tg_gui_window_load_search_results(state);
        tg_gui_window_copy(
            state->status, sizeof(state->status),
            state->forward_pick_active
                ? TG_STR(MSG_ST_CHOOSE_DESTINATION_ESC_CANCELS)
                : TG_STR(MSG_ST_PICK_A_RESULT_CLICK_IT));
    } else {
        /* None / error: restore the local filter so the user can edit the query
           and retry instead of being stranded on an empty online picker. */
        state->in_search = 0;
        tg_gui_window_filter_chats(state, backend);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           cnt < 0 ? TG_STR(MSG_ST_SEARCH_FAILED_NETWORK)
                                   : (state->search_query[0] == '\0'
                                          ? TG_STR(MSG_ST_NO_CHATS_FOUND)
                                          : TG_STR(MSG_ST_NO_MATCH_TRY_A_NAME)));
    }
    tg_gui_window_paint(state, backend);
}

/* --- The Archive ---------------------------------------------------------- */

/* The k-th chat folder (wrapping round, for Next and Previous folder)
   filters the list; the status line names it. Out of the Archive first,
   which no folder filters. */
static void tg_gui_window_show_archive(tg_gui_state *state,
                                       tg_gui_backend *backend, int on);

static void tg_gui_window_folder_pick(tg_gui_state *state,
                                      tg_gui_backend *backend, int k)
{
    char line[96];
    int n = tg_gui_session_folder_count();

    if (!tg_gui_session_is_open() || state->in_search || state->in_filter ||
        state->forward_pick_active) {
        return;
    }
    if (n == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_NO_CHAT_FOLDERS));
        tg_gui_window_paint(state, backend);
        return;
    }
    k = ((k % n) + n) % n;
    if (state->archive_view) {
        tg_gui_window_show_archive(state, backend, 0);
    }
    tg_gui_session_folder_select(k);
    tg_locale_format(line, sizeof(line), TG_STR(MSG_G_FOLDER_BAND),
                     state->folder_label[0] != '\0'
                         ? state->folder_label
                         : TG_STR(MSG_G_ALL_CHATS));
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
}

/* A click on the folder band: the folders in a menu under it, the one on
   show marked. */
static void tg_gui_window_folder_menu(tg_gui_state *state,
                                      tg_gui_backend *backend, int lh)
{
    int n = tg_gui_session_folder_count();
    int current = tg_gui_session_folder_current();
    int k;

    if (n <= 0) {
        return;
    }
    if (n > TG_GUI_POLL_ITEMS_MAX) {
        n = TG_GUI_POLL_ITEMS_MAX;
    }
    for (k = 0; k < n; ++k) {
        const char *title = tg_gui_session_folder_title(k);
        char *item = state->poll_items[k];

        item[0] = k == current ? '>' : ' ';
        item[1] = ' ';
        if (title[0] != '\0') {
            tg_gui_driver_text_from_utf8(item + 2, TG_GUI_POLL_ITEM_LEN - 2,
                                         title);
        } else {
            tg_gui_window_copy(item + 2, TG_GUI_POLL_ITEM_LEN - 2,
                               TG_STR(MSG_G_ALL_CHATS));
        }
    }
    state->poll_item_count = n;
    state->poll_mask = 0UL;
    state->poll_multiple = 0;
    tg_gui_folder_menu_open(state, lh);
    state->ctx_w = tg_gui_context_menu_measure(state, backend);
    tg_gui_window_paint(state, backend);
}

/* Show Telegram's Archive in the sidebar (on = 1) or go back to the main
   list (0). Entering reads the Archive from the server first; when that
   fails the archived chats already known are shown. The open chat stays
   open: it may then be in neither list, with no row highlighted. */
static void tg_gui_window_show_archive(tg_gui_state *state,
                                       tg_gui_backend *backend, int on)
{
    char line[TG_GUI_NAME_MAX];

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->forward_pick_active) {
        return;
    }
    /* The search box and its result lists give way first. */
    state->search_active = 0;
    state->msg_search_active = 0;
    state->msg_search_global = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    state->in_search = 0;
    state->in_filter = 0;
    state->nav_chat = -1;
    state->chat_scroll = 0;
    state->archive_whole = 0;
    if (on) {
        int n;
        int fresh;

        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_READING_THE_ARCHIVE));
        tg_gui_window_paint(state, backend);
        n = tg_gui_session_archive_refresh(stdout);
        fresh = n >= 0;
        if (!fresh) {
            n = tg_gui_session_archived_count();
        }
        if (n <= 0) {
            tg_gui_session_set_archive_view(0);
            tg_gui_window_copy(state->status, sizeof(state->status),
                               fresh ? TG_STR(MSG_ST_THE_ARCHIVE_IS_EMPTY)
                                     : TG_STR(MSG_ST_COULD_NOT_READ_THE_ARCHIVE));
        } else {
            int held = 0;
            int k;

            tg_gui_session_set_archive_view(1);
            for (k = 0; k < state->chat_count; ++k) {
                if (state->chats[k].index != TG_GUI_ARCHIVE_MORE_INDEX) {
                    ++held;
                }
            }
            if (fresh && held < n && held < 8) {
                /* A full list (64 chats on a 68k) holds a few archived
                   chats only, or none: the Archive is shown whole, as
                   "More archived chats..." shows it, at once. The few are
                   not painted while the whole is read: they flashed by for
                   a second before the long list took their place. */
                tg_gui_window_archive_more_from(state, backend, 0, 0);
                state->archive_whole = state->in_search;
                return;
            }
            /* A large Archive shows its most recent chats only. */
            if (!fresh) {
                tg_locale_format(line, sizeof(line),
                                 state->chat_count == 1
                                     ? TG_STR(MSG_ST_ARCHIVE_OFFLINE_1)
                                     : TG_STR(MSG_ST_ARCHIVE_OFFLINE),
                                 state->chat_count % 10000);
            } else if (tg_gui_session_archive_partial() ||
                       state->chat_count < n) {
                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_ARCHIVE_NEWEST_D_CHATS_ESC),
                        state->chat_count % 10000);
            } else {
                tg_locale_format(line, sizeof(line),
                                 state->chat_count == 1
                                     ? TG_STR(MSG_ST_ARCHIVE_CHATS_1)
                                     : TG_STR(MSG_ST_ARCHIVE_CHATS),
                                 state->chat_count % 10000);
            }
            tg_gui_window_copy(state->status, sizeof(state->status), line);
        }
    } else {
        tg_gui_session_set_archive_view(0);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
    }
    state->chat_scroll_to_sel = 1;
    tg_gui_window_paint(state, backend);
}

/* The rest of an Archive larger than its view ("More archived chats...",
   next = 0), or the chats after the ones listed (the same row at the end of
   that list, next = 1): read from Telegram and listed like the results of
   an online search, the search box focused, so a click or ENTER opens one
   and ESC goes back to the Archive. */
static void tg_gui_window_archive_more(tg_gui_state *state,
                                       tg_gui_backend *backend, int next)
{
    tg_gui_window_archive_more_from(state, backend, next, 1);
}

/* paint_first = 0: the window goes on showing what it shows (the chat list,
   with "Reading the Archive..." below) until the list is read. */
static void tg_gui_window_archive_more_from(tg_gui_state *state,
                                            tg_gui_backend *backend,
                                            int next, int paint_first)
{
    char line[TG_GUI_NAME_MAX];
    int n;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_THE_ARCHIVE));
    if (paint_first) {
        tg_gui_window_paint(state, backend);
    }
    n = tg_gui_session_archive_more(next, stdout);
    if (n <= 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n < 0 ? TG_STR(MSG_ST_COULD_NOT_READ_THE_ARCHIVE)
                                 : TG_STR(MSG_ST_NO_MORE_ARCHIVED_CHATS));
        tg_gui_window_paint(state, backend);
        return;
    }
    state->search_active = 1; /* ESC goes back, as from a search */
    state->msg_search_active = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    tg_gui_window_load_search_results(state);
    if (tg_gui_session_archive_more_left() &&
        state->chat_count < TG_GUI_MAX_CHATS) {
        tg_gui_chat *row = &state->chats[state->chat_count];

        memset(row, 0, sizeof(*row));
        tg_gui_window_copy(row->name, sizeof(row->name),
                           TG_STR(MSG_W_MORE_ARCHIVED_CHATS));
        row->initials[0] = '>';
        row->initials[1] = '\0';
        row->index = TG_GUI_ARCHIVE_MORE_INDEX;
        state->chat_count += 1;
    }
    state->nav_chat = -1;
    state->chat_scroll = 0;
    state->chat_scroll_to_sel = 1;
    tg_locale_format(line, sizeof(line),
                     n == 1 ? TG_STR(MSG_ST_ARCHIVE_CLICK_1)
                            : TG_STR(MSG_ST_ARCHIVE_CLICK),
                     n % 10000);
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
}

/* --- Find in chat (messages.search) ----------------------------------- */

/* Find in chat: the sidebar search box searches the open chat's messages.
   Typing only edits the query (each search is a server round trip, so it
   waits for ENTER); the hits replace the chat list, newest first, and a
   click or ENTER shows the chat around that message. ESC ends it. */
static const char *tg_gui_window_msg_search_prompt(const tg_gui_state *state)
{
    return state->msg_search_global
               ? TG_STR(MSG_ST_FIND_ALL_PROMPT)
               : TG_STR(MSG_ST_FIND_CHAT_PROMPT);
}

/* global = 0 searches the open chat, 1 every chat of the account. */
static void tg_gui_window_begin_msg_search(tg_gui_state *state,
                                           tg_gui_backend *backend,
                                           int global)
{
    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->forward_pick_active ||
        (!global && tg_gui_session_current_peer_index() == 0UL)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           global ? TG_STR(MSG_ST_NOT_CONNECTED_NO_SEARCH_YET)
                                  : TG_STR(MSG_ST_OPEN_A_CHAT_FIRST_THEN));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (state->in_search || state->in_filter) {
        state->in_search = 0;
        state->in_filter = 0;
        tg_gui_session_refresh_chats();
    }
    state->composing = 0;
    state->msg_search_active = 1;
    state->msg_search_global = global ? 1 : 0;
    state->search_active = 1;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    state->nav_chat = -1;
    state->cursor_on = 1;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       tg_gui_window_msg_search_prompt(state));
    tg_gui_window_paint(state, backend);
}

static void tg_gui_window_end_msg_search(tg_gui_state *state)
{
    state->msg_search_active = 0;
    state->msg_search_global = 0;
    state->search_active = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    if (state->in_search) {
        state->in_search = 0;
        tg_gui_session_refresh_chats();
        /* The rebuilt list starts at the top: bring the open chat back
           into view (on a long list it sat below the fold). */
        state->nav_chat = -1;
        state->chat_scroll_to_sel = 1;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
}

static void tg_gui_window_run_msg_search(tg_gui_state *state,
                                         tg_gui_backend *backend)
{
    int n;

    if (state->search_query[0] == '\0') {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_TYPE_THE_WORDS_TO_FIND));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       state->msg_search_global ? TG_STR(MSG_ST_SEARCHING_ALL_CHATS)
                                                : TG_STR(MSG_ST_SEARCHING_THIS_CHAT));
    tg_gui_window_paint(state, backend);
    n = state->msg_search_global
            ? tg_gui_session_search_global(state->search_query, stdout)
            : tg_gui_session_search_messages(state->search_query, stdout);
    if (n > 0) {
        char line[64];

        state->in_search = 1;
        state->selected_chat = 0;
        state->nav_chat = -1;
        state->chat_scroll = 0;
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_D_FOUND_CLICK_ONE_OR),
                n % 1000);
        if (state->chat_count > n) {
            /* a full page: the last row offers the older ones */
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_D_FOUND_MORE_BELOW_CLICK), n % 1000);
        }
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        /* The fetch emptied the list: put the chats back. */
        state->in_search = 0;
        tg_gui_session_refresh_chats();
        state->nav_chat = -1;
        state->chat_scroll_to_sel = 1;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n < 0 ? TG_STR(MSG_ST_SEARCH_FAILED_NETWORK)
                                 : TG_STR(MSG_ST_NO_MESSAGE_FOUND_EDIT_AND));
    }
    tg_gui_window_paint(state, backend);
}

/* Show the chat around the hit in sidebar row `row`. The paging latches are
   the event loop's; a fresh window of history re-arms them. */
static void tg_gui_window_open_msg_hit(tg_gui_state *state,
                                       tg_gui_backend *backend, int row,
                                       int *older_exhausted,
                                       int *older_cooldown)
{
    int rc;

    if (row < 0 || row >= state->chat_count ||
        state->chats[row].index == 0UL) {
        return;
    }
    if (state->chats[row].index == TG_GUI_MORE_HITS_INDEX) {
        /* "More results...": the older hits take this row's place, in the
           open chat's search and in the one across chats alike. */
        char line[64];
        int more;

        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_SEARCHING_FURTHER_BACK));
        tg_gui_window_paint(state, backend);
        more = state->msg_search_global
                   ? tg_gui_session_search_global_more(stdout)
                   : tg_gui_session_search_messages_more(stdout);
        if (more > 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_D_MORE_FOUND_CLICK_ONE), more % 1000);
        } else {
            tg_gui_window_copy(line, sizeof(line), more == 0 ? TG_STR(MSG_ST_NO_OLDER_MESSAGE_MATCHES)
                                   : (more == -1 ? TG_STR(MSG_ST_SEARCH_FAILED_NETWORK)
                                                 : TG_STR(MSG_ST_SEARCH_AGAIN_ENTER)));
        }
        if (state->chat_count > 0 && row >= state->chat_count) {
            row = state->chat_count - 1;
        }
        state->selected_chat = row; /* the first of the new ones */
        state->nav_chat = -1;
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_chat_touched = 1;
    state->selected_chat = row;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_LOADING_THE_MESSAGE));
    tg_gui_window_paint(state, backend);
    if (state->msg_search_global) {
        /* The hit's chat is opened first when it is not the open one; the
           session puts the hits back in the sidebar afterwards. */
        rc = tg_gui_session_search_global_open(state->chats[row].index,
                                               stdout);
        state->nav_chat = -1;
        state->transcript_scroll = 0;
        tg_gui_notify_seen(state, state->open_chat.peer_id_hi,
                           state->open_chat.peer_id_lo);
    } else {
        rc = tg_gui_session_jump_to_message(state->chats[row].index, stdout);
    }
    if (older_exhausted != 0) {
        *older_exhausted = 0;
    }
    if (older_cooldown != 0) {
        *older_cooldown = 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       rc > 0 ? TG_STR(MSG_ST_FOUND_ANOTHER_HIT_OR_ESC)
                              : (rc == 0 ? TG_STR(MSG_ST_THAT_MESSAGE_IS_NO_LONGER)
                                         : (rc == -2
                                                ? TG_STR(MSG_ST_SEARCH_AGAIN_ENTER)
                                                : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK))));
    tg_gui_window_paint(state, backend);
}

/* A date typed in Find in chat: the chat is shown from that day on, and
   the search gives way to it. */
static void tg_gui_window_go_to_date(tg_gui_state *state,
                                     tg_gui_backend *backend, int year,
                                     int month, int day,
                                     int *older_exhausted,
                                     int *older_cooldown)
{
    int rc;

    tg_gui_chat_touched = 1;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_GOING_TO_THAT_DAY));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_jump_to_date(year, month, day, stdout);
    if (older_exhausted != 0) {
        *older_exhausted = 0;
    }
    if (older_cooldown != 0) {
        *older_cooldown = 0;
    }
    if (rc > 0) {
        tg_gui_window_end_msg_search(state);
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       rc > 0 ? TG_STR(MSG_ST_THE_CHAT_FROM_THAT_DAY)
                              : (rc == 0
                                     ? TG_STR(MSG_ST_NO_MESSAGE_FROM_THAT_DAY)
                                     : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK)));
    tg_gui_window_paint(state, backend);
}

/* The search box's keys in Find in chat. */
static void tg_gui_window_msg_search_key(tg_gui_state *state,
                                         tg_gui_backend *backend,
                                         unsigned int code,
                                         int *older_exhausted,
                                         int *older_cooldown)
{
    unsigned long n = (unsigned long)strlen(state->search_query);
    int sc = state->search_caret;

    if (sc < 0 || sc > (int)n) {
        sc = (int)n;
    }
    if (code == 27) { /* ESC */
        tg_gui_window_end_msg_search(state);
    } else if (code == 13 || code == 10) { /* ENTER */
        if (state->in_search && state->selected_chat >= 0 &&
            state->selected_chat < state->chat_count) {
            tg_gui_window_open_msg_hit(state, backend, state->selected_chat,
                                       older_exhausted, older_cooldown);
            return;
        }
        {
            int year;
            int month;
            int day;

            /* a date is a day to go to, in the open chat, not words */
            if (!state->msg_search_global &&
                tg_gui_parse_date(state->search_query, &year, &month,
                                  &day)) {
                tg_gui_window_go_to_date(state, backend, year, month, day,
                                         older_exhausted, older_cooldown);
                return;
            }
        }
        tg_gui_window_run_msg_search(state, backend);
        return;
    } else if (code == 8) { /* BACKSPACE */
        if (sc > 0) {
            memmove(state->search_query + sc - 1, state->search_query + sc,
                    n - (unsigned long)sc + 1UL);
            state->search_caret = sc - 1;
        }
    } else if (code == 127) { /* Del */
        if (sc < (int)n) {
            memmove(state->search_query + sc, state->search_query + sc + 1,
                    n - (unsigned long)sc);
        }
    } else if (code >= 32 && code < 256) {
        if (n + 1UL < sizeof(state->search_query)) {
            memmove(state->search_query + sc + 1, state->search_query + sc,
                    n - (unsigned long)sc + 1UL);
            state->search_query[sc] = (char)code;
            state->search_caret = sc + 1;
        }
    } else {
        return;
    }
    /* A changed query no longer matches the hits on show: the next ENTER
       searches again instead of opening a stale hit. */
    if (code != 27 && state->in_search) {
        state->in_search = 0;
        tg_gui_session_refresh_chats();
        tg_gui_window_copy(state->status, sizeof(state->status),
                           tg_gui_window_msg_search_prompt(state));
    }
    state->cursor_on = 1;
    tg_gui_window_paint(state, backend);
}

static void tg_gui_photo_viewer_fit(unsigned long source_w,
                                    unsigned long source_h,
                                    int max_w, int max_h,
                                    int *out_w, int *out_h)
{
    int cap;
    int w;
    int h;

    if (source_w == 0UL || source_h == 0UL) {
        source_w = 320UL;
        source_h = 240UL;
    }
    if (max_w < 1) {
        max_w = 1;
    }
    if (max_h < 1) {
        max_h = 1;
    }
    cap = max_w > max_h ? max_w : max_h;
    w = h = 1;
    if (tg_image_canonical_size(source_w, source_h, cap, &w, &h) != 0) {
        w = h = 1;
    }
    if (w > max_w) {
        h = (h * max_w) / w;
        w = max_w;
    }
    if (h > max_h) {
        w = (w * max_h) / h;
        h = max_h;
    }
    if (w < 1) {
        w = 1;
    }
    if (h < 1) {
        h = 1;
    }
    *out_w = w;
    *out_h = h;
}

static tg_gui_rect tg_gui_photo_viewer_rect(const tg_gui_photo_viewer *viewer)
{
    tg_gui_rect rect;
    unsigned long source_w;
    unsigned long source_h;
    int max_w;
    int max_h;

    rect.x = rect.y = 8;
    rect.w = rect.h = 1;
    if (viewer == 0 || viewer->ctx.window == 0) {
        return rect;
    }
    max_w = viewer->ctx.inner_w - 16;
    max_h = viewer->ctx.inner_h - 16;
    source_w = viewer->slot.w > 0 ? (unsigned long)viewer->slot.w
                                  : viewer->source_w;
    source_h = viewer->slot.h > 0 ? (unsigned long)viewer->slot.h
                                  : viewer->source_h;
    tg_gui_photo_viewer_fit(source_w, source_h, max_w, max_h,
                            &rect.w, &rect.h);
    rect.x = (viewer->ctx.inner_w - rect.w) / 2;
    rect.y = (viewer->ctx.inner_h - rect.h) / 2;
    return rect;
}

static void tg_gui_photo_viewer_render_target(tg_gui_photo_viewer *viewer)
{
    tg_gui_amiga_ctx *ctx;
    tg_gui_rect rect;
    tg_gui_rect clip;

    if (viewer == 0 || viewer->ctx.rport == 0) {
        return;
    }
    ctx = &viewer->ctx;
    SetAPen(ctx->rport, ctx->pens[TG_GUI_PEN_WINDOW]);
    RectFill(ctx->rport, ctx->origin_x, ctx->origin_y,
             ctx->origin_x + ctx->inner_w - 1,
             ctx->origin_y + ctx->inner_h - 1);
    rect = tg_gui_photo_viewer_rect(viewer);
    SetAPen(ctx->rport, ctx->pens[TG_GUI_PEN_SURFACE]);
    RectFill(ctx->rport, ctx->origin_x + rect.x,
             ctx->origin_y + rect.y,
             ctx->origin_x + rect.x + rect.w - 1,
             ctx->origin_y + rect.y + rect.h - 1);
    clip.x = 0;
    clip.y = 0;
    clip.w = ctx->inner_w;
    clip.h = ctx->inner_h;
    (void)tg_gui_photo_draw_slot(ctx, &viewer->slot, rect, clip);
}

static void tg_gui_photo_viewer_paint(tg_gui_photo_viewer *viewer)
{
    tg_gui_amiga_ctx *ctx;
    struct Layer *layer;

    if (viewer == 0 || viewer->ctx.window == 0 || viewer->ctx.rport == 0) {
        return;
    }
    ctx = &viewer->ctx;
    layer = ctx->rport->Layer;
    if (ctx->buf_ok && ctx->buf_bm != 0 &&
        ctx->buf_w == ctx->inner_w && ctx->buf_h == ctx->inner_h) {
        struct RastPort *saved_rport;
        int saved_ox;
        int saved_oy;

        WaitBlit();
        saved_rport = ctx->rport;
        saved_ox = ctx->origin_x;
        saved_oy = ctx->origin_y;
        tg_gui_photo_direct_begin(ctx);
        ctx->rport = &ctx->buf_rp;
        ctx->origin_x = 0;
        ctx->origin_y = 0;
        tg_gui_photo_viewer_render_target(viewer);
        ctx->rport = saved_rport;
        ctx->origin_x = saved_ox;
        ctx->origin_y = saved_oy;
        if (layer != 0) {
            LockLayerRom(layer);
        }
        BltBitMapRastPort(ctx->buf_bm, 0, 0, ctx->rport,
                          ctx->origin_x, ctx->origin_y,
                          ctx->inner_w, ctx->inner_h, 0xC0);
        (void)tg_gui_photo_direct_replay(ctx, 0, 0,
                                         ctx->inner_w, ctx->inner_h);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        tg_gui_photo_direct_report(ctx);
    } else {
        if (layer != 0) {
            LockLayerRom(layer);
        }
        tg_gui_photo_viewer_render_target(viewer);
        if (layer != 0) {
            UnlockLayerRom(layer);
        }
        tg_gui_photo_direct_report(ctx);
    }
}

static void tg_gui_photo_viewer_refresh(tg_gui_photo_viewer *viewer)
{
    tg_gui_amiga_ctx *ctx;

    if (viewer == 0 || viewer->ctx.window == 0) {
        return;
    }
    ctx = &viewer->ctx;
    BeginRefresh(ctx->window);
    tg_gui_amiga_measure_geometry(ctx);
    if (ctx->buf_ok && ctx->buf_bm != 0 &&
        ctx->buf_w == ctx->inner_w && ctx->buf_h == ctx->inner_h) {
        BltBitMapRastPort(ctx->buf_bm, 0, 0, ctx->rport,
                          ctx->origin_x, ctx->origin_y,
                          ctx->inner_w, ctx->inner_h, 0xC0);
        (void)tg_gui_photo_direct_replay(ctx, 0, 0,
                                         ctx->inner_w, ctx->inner_h);
    } else {
        tg_gui_photo_viewer_render_target(viewer);
    }
    EndRefresh(ctx->window, TRUE);
    tg_gui_photo_direct_report(ctx);
}

static void tg_gui_photo_viewer_close(tg_gui_photo_viewer *viewer)
{
    struct IntuiMessage *msg;

    if (viewer == 0) {
        return;
    }
    if (viewer->ctx.window != 0) {
        while ((msg = (struct IntuiMessage *)GetMsg(
                    viewer->ctx.window->UserPort)) != 0) {
            ReplyMsg((struct Message *)msg);
        }
        tg_gui_amiga_buffer_free(&viewer->ctx);
        CloseWindow(viewer->ctx.window);
    }
    tg_gui_photo_slot_clear(&viewer->slot);
    memset(viewer, 0, sizeof(*viewer));
}

static int tg_gui_photo_viewer_open_window(tg_gui_photo_viewer *viewer,
                                           const tg_gui_amiga_ctx *main_ctx)
{
    struct TagItem tags[16];
    struct Screen *screen;
    int max_w;
    int max_h;
    int image_w;
    int image_h;
    int inner_w;
    int inner_h;
    int left;
    int top;
    int i;

    if (viewer == 0 || main_ctx == 0 || main_ctx->window == 0) {
        return 1;
    }
    screen = main_ctx->window->WScreen;
    max_w = (int)screen->Width - 48;
    max_h = (int)screen->Height - 64;
    if (max_w > tg_gui_photo_viewer_cap(viewer)) {
        max_w = tg_gui_photo_viewer_cap(viewer);
    }
    if (max_h > tg_gui_photo_viewer_cap(viewer)) {
        max_h = tg_gui_photo_viewer_cap(viewer);
    }
    if (max_w < 80) {
        max_w = 80;
    }
    if (max_h < 60) {
        max_h = 60;
    }
    tg_gui_photo_viewer_fit(viewer->source_w, viewer->source_h,
                            max_w, max_h, &image_w, &image_h);
    inner_w = image_w + 16;
    inner_h = image_h + 16;
    if (inner_w < 176) {
        inner_w = 176;
    }
    if (inner_h < 136) {
        inner_h = 136;
    }
    if (inner_w > (int)screen->Width - 16) {
        inner_w = (int)screen->Width - 16;
    }
    if (inner_h > (int)screen->Height - 32) {
        inner_h = (int)screen->Height - 32;
    }
    left = ((int)screen->Width - inner_w) / 2;
    top = ((int)screen->Height - inner_h) / 2;
    if (left < 0) {
        left = 0;
    }
    if (top < 0) {
        top = 0;
    }
    i = 0;
    tags[i].ti_Tag = WA_Title;
    tags[i++].ti_Data = TG_GUI_TAG(viewer->title);
    tags[i].ti_Tag = WA_Left;
    tags[i++].ti_Data = (ULONG)left;
    tags[i].ti_Tag = WA_Top;
    tags[i++].ti_Data = (ULONG)top;
    tags[i].ti_Tag = WA_InnerWidth;
    tags[i++].ti_Data = (ULONG)inner_w;
    tags[i].ti_Tag = WA_InnerHeight;
    tags[i++].ti_Data = (ULONG)inner_h;
    tags[i].ti_Tag = WA_DragBar;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_DepthGadget;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_CloseGadget;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_Activate;
    tags[i++].ti_Data = FALSE;
    tags[i].ti_Tag = WA_SmartRefresh;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_NewLookMenus;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_AutoAdjust;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_IDCMP;
    tags[i++].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY |
                        IDCMP_RAWKEY | IDCMP_REFRESHWINDOW | IDCMP_INTUITICKS;
    tags[i].ti_Tag = WA_CustomScreen;
    tags[i++].ti_Data = TG_GUI_TAG(screen);
    tags[i].ti_Tag = TAG_END;
    tags[i++].ti_Data = 0;

    viewer->ctx.window = OpenWindowTagList(0, tags);
    if (viewer->ctx.window == 0) {
        return 1;
    }
    viewer->ctx.rport = viewer->ctx.window->RPort;
    if (main_ctx->rport != 0 && main_ctx->rport->Font != 0) {
        SetFont(viewer->ctx.rport, main_ctx->rport->Font);
    }
    viewer->ctx.line_h = main_ctx->line_h;
    viewer->ctx.state = main_ctx->state;
    memcpy(viewer->ctx.pens, main_ctx->pens, sizeof(viewer->ctx.pens));
    memcpy(viewer->ctx.avatar_pens, main_ctx->avatar_pens,
           sizeof(viewer->ctx.avatar_pens));
    memcpy(viewer->ctx.name_pens, main_ctx->name_pens,
           sizeof(viewer->ctx.name_pens));
    viewer->ctx.bitmap_text_compat = main_ctx->bitmap_text_compat;
    viewer->ctx.photo_truecolor = main_ctx->photo_truecolor;
    viewer->ctx.photo_cgx_failed = main_ctx->photo_cgx_failed;
    viewer->ctx.photo_viewer_scope = 1;
    viewer->ctx.photo_dither = main_ctx->photo_dither;
    tg_gui_amiga_measure_geometry(&viewer->ctx);
    tg_gui_amiga_buffer_alloc(&viewer->ctx);
    tg_gui_photo_viewer_paint(viewer);
    ActivateWindow(viewer->ctx.window);
    return 0;
}

static int tg_gui_photo_viewer_prepare_preview(tg_gui_photo_viewer *viewer)
{
    int changed;

    if (viewer == 0 ||
        (viewer->slot.id_hi == 0UL && viewer->slot.id_lo == 0UL)) {
        return 0;
    }
    changed = 0;
    (void)tg_gui_photo_preview_ensure(
        &viewer->ctx, &viewer->slot, viewer->source_w, viewer->source_h,
        TG_GUI_PHOTO_VIEWER_PREVIEW_CAP, 1, &changed);
    return changed;
}

static int tg_gui_photo_viewer_show(tg_gui_photo_viewer *viewer,
                                    const tg_gui_amiga_ctx *main_ctx,
                                    const tg_gui_message *message)
{
    int same;

    if (viewer == 0 || main_ctx == 0 || message == 0 || !message->has_photo ||
        (message->photo_id_hi == 0UL && message->photo_id_lo == 0UL)) {
        return 1;
    }
    same = viewer->slot.id_hi == message->photo_id_hi &&
           viewer->slot.id_lo == message->photo_id_lo &&
           viewer->kind == tg_gui_session_viewer_photo_kind();
    if (!same) {
        tg_gui_photo_slot_clear(&viewer->slot);
        viewer->slot.id_hi = message->photo_id_hi;
        viewer->slot.id_lo = message->photo_id_lo;
        viewer->source_w = message->photo_width;
        viewer->source_h = message->photo_height;
        viewer->kind = tg_gui_session_viewer_photo_kind();
    }
    tg_gui_photo_viewer_cache_kind = viewer->kind;
    tg_gui_emoji_expand_pairs(viewer->title, sizeof(viewer->title),
                              message->sender[0] != '\0' ? message->sender
                                                         : "Photo");
    if (tg_gui_session_request_viewer_photo(
            message->photo_id_hi, message->photo_id_lo,
            &viewer->source_w, &viewer->source_h) != 0) {
        return 1;
    }
    /* Pass zero is local and tiny. Prepare it before opening/painting the
       viewer, even when inline photos are disabled and quality work is queued. */
    viewer->ctx.photo_truecolor = main_ctx->photo_truecolor;
    viewer->ctx.photo_dither = main_ctx->photo_dither;
    (void)tg_gui_photo_viewer_prepare_preview(viewer);
    if (viewer->ctx.window == 0 &&
        tg_gui_photo_viewer_open_window(viewer, main_ctx) != 0) {
        return 1;
    }
    SetWindowTitles(viewer->ctx.window, (CONST_STRPTR)viewer->title,
                    (CONST_STRPTR)-1L);
    tg_gui_photo_viewer_paint(viewer);
    WindowToFront(viewer->ctx.window);
    ActivateWindow(viewer->ctx.window);
    return 0;
}

static void tg_gui_photo_viewer_reject(tg_gui_photo_viewer *viewer,
                                       int decode_rc, int bad_cache)
{
    unsigned long id_hi;
    unsigned long id_lo;
    char line[72];

    if (viewer == 0) {
        return;
    }
    id_hi = viewer->slot.id_hi;
    id_lo = viewer->slot.id_lo;
    if (bad_cache) {
        tg_gui_session_photo_decode_failed_variant(id_hi, id_lo,
                                                   viewer->kind);
    }
    if (tg_gui_log_is_enabled()) {
        sprintf(line, "photo: viewer decode fail rc=%d", decode_rc);
        tg_gui_log(line);
    }
    if (viewer->slot.preview_only &&
        (viewer->slot.rgb != 0 || viewer->slot.pen != 0)) {
        tg_image_jpeg_decoder_destroy(viewer->slot.decoder);
        viewer->slot.decoder = 0;
        free(viewer->slot.jpeg);
        viewer->slot.jpeg = 0;
        viewer->slot.jpeg_len = 0UL;
        free(viewer->slot.stage_pen);
        viewer->slot.stage_pen = 0;
        free(viewer->slot.stage_rgb);
        viewer->slot.stage_rgb = 0;
        viewer->slot.stage_ready_rows = 0;
        viewer->slot.stage_pen_rows = 0;
        viewer->slot.decode_done = 0;
        viewer->slot.decode_w = 0;
        viewer->slot.decode_h = 0;
        viewer->slot.state = 1;
        tg_gui_photo_pipeline_release(&viewer->slot);
        return;
    }
    tg_gui_photo_slot_clear(&viewer->slot);
    viewer->slot.id_hi = id_hi;
    viewer->slot.id_lo = id_lo;
    viewer->slot.state = -1;
}

static int tg_gui_photo_viewer_decode_start(tg_gui_photo_viewer *viewer)
{
    FILE *file;
    char path[64];
    long flen;
    unsigned long got;
    int canonical_w;
    int canonical_h;
    int decode_rc;

    if (viewer == 0 || viewer->ctx.window == 0 ||
        (viewer->slot.state != 0 &&
         !(viewer->slot.preview_only && viewer->slot.state == 1)) ||
        (viewer->slot.id_hi == 0UL && viewer->slot.id_lo == 0UL)) {
        return 0;
    }
    canonical_w = canonical_h = 0;
    if (tg_image_canonical_size(viewer->source_w, viewer->source_h,
                                tg_gui_photo_viewer_cap(viewer),
                                &canonical_w, &canonical_h) != 0) {
        tg_gui_photo_diag("photo: viewer cache geometry failed");
        return 0;
    }
    if (!tg_gui_photo_pipeline_acquire(
            &viewer->slot, TG_GUI_PHOTO_SCOPE_VIEWER)) {
        return 0;
    }
    if (tg_gui_photo_canonical_load_start(
            &viewer->slot, canonical_w, canonical_h, viewer->kind)) {
        return 1;
    }
    if (tg_gui_session_photo_cache_path(
            path, sizeof(path), viewer->slot.id_hi,
            viewer->slot.id_lo, viewer->kind) != 0) {
        tg_gui_photo_pipeline_release(&viewer->slot);
        return 0;
    }
    file = fopen(path, "rb");
    if (file == 0) {
        int preview_ready;

        /* Keep the foreground request alive if a bounded queue overflow or a
           transient fetch failure removed its previous entry. */
        (void)tg_gui_session_request_viewer_photo(
            viewer->slot.id_hi, viewer->slot.id_lo,
            &viewer->source_w, &viewer->source_h);
        preview_ready = 0;
        if (viewer->slot.state == 0) {
            preview_ready = tg_gui_photo_preview_start(
                &viewer->ctx, &viewer->slot,
                viewer->source_w, viewer->source_h,
                TG_GUI_PHOTO_VIEWER_PREVIEW_CAP, 1);
        }
        tg_gui_photo_pipeline_release(&viewer->slot);
        return preview_ready; /* foreground fetch is still in progress */
    }
    if (fseek(file, 0L, SEEK_END) != 0) {
        fclose(file);
        tg_gui_photo_viewer_reject(viewer, 1, 1);
        return 0;
    }
    flen = ftell(file);
    if (flen <= 0L ||
        (unsigned long)flen > (viewer->kind == TG_GUI_PHOTO_KIND_FULL
                                   ? TG_GUI_PHOTO_FULL_JPEG_MAX
                                   : TG_GUI_PHOTO_VIEWER_JPEG_MAX) ||
        fseek(file, 0L, SEEK_SET) != 0) {
        fclose(file);
        tg_gui_photo_viewer_reject(viewer, 2, 1);
        return 0;
    }
    viewer->slot.jpeg = (unsigned char *)malloc((size_t)flen);
    if (viewer->slot.jpeg == 0) {
        fclose(file);
        tg_gui_photo_viewer_reject(viewer, 4, 0);
        return 0;
    }
    got = (unsigned long)fread(viewer->slot.jpeg, 1, (size_t)flen, file);
    fclose(file);
    if (got != (unsigned long)flen) {
        tg_gui_photo_viewer_reject(viewer, 5, 0);
        return 0;
    }
    viewer->slot.jpeg_len = got;
    viewer->slot.decode_w = canonical_w;
    viewer->slot.decode_h = canonical_h;
    viewer->slot.state = 2;
    if (!tg_gui_photo_begin_quality_sequence(
            &viewer->slot, tg_gui_photo_viewer_decode_cap(viewer),
            &decode_rc)) {
        tg_gui_photo_viewer_reject(viewer, decode_rc, 1);
        return 0;
    }
    if (tg_gui_log_is_enabled()) {
        char line[72];

        sprintf(line, "photo: viewer decode begin at 1/%d",
                1 << viewer->slot.pass_scale);
        tg_gui_log(line);
    }
    return 1;
}

static int tg_gui_photo_viewer_decode_tick(tg_gui_photo_viewer *viewer,
                                           unsigned int mcu_budget,
                                           int pen_row_budget,
                                           unsigned long cache_budget,
                                           int *used_turn,
                                           int *work_kind)
{
    tg_gui_photo_slot *slot;
    tg_gui_photo_slot *owner;
    int decode_rc;
    int changed;
    int started;

    if (used_turn != 0) {
        *used_turn = 0;
    }
    if (work_kind != 0) {
        *work_kind = TG_GUI_PHOTO_WORK_NONE;
    }
    if (viewer == 0 || viewer->ctx.window == 0 ||
        viewer->ctx.photo_resize_active) {
        return 0;
    }
    slot = &viewer->slot;
    started = 0;
    owner = tg_gui_photo_pipeline_owner(TG_GUI_PHOTO_SCOPE_VIEWER);
    if (tg_gui_photo_decode_pipeline.owner != 0 && owner != slot) {
        return 0;
    }
    if (owner == 0) {
        if (slot->state == 2) {
            if (!tg_gui_photo_pipeline_acquire(
                    slot, TG_GUI_PHOTO_SCOPE_VIEWER)) {
                return 0;
            }
        } else if (slot->state == 0 ||
                   (slot->preview_only && slot->state == 1)) {
            if (!tg_gui_photo_viewer_decode_start(viewer)) {
                return 0;
            }
            started = 1;
        }
        owner = tg_gui_photo_pipeline_owner(TG_GUI_PHOTO_SCOPE_VIEWER);
    }
    if (owner != slot || slot->state != 2 ||
        !tg_gui_photo_pipeline_owns(slot, TG_GUI_PHOTO_SCOPE_VIEWER)) {
        return 0;
    }
    if (used_turn != 0) {
        *used_turn = 1;
    }
    if (started) {
        if (work_kind != 0) {
            *work_kind = TG_GUI_PHOTO_WORK_CACHE;
        }
        return 0;
    }
    changed = tg_gui_photo_quality_tick(
        &viewer->ctx, slot, mcu_budget, pen_row_budget, cache_budget,
        tg_gui_photo_viewer_decode_cap(viewer), 1, &decode_rc, work_kind);
    if (changed < 0) {
        tg_gui_photo_viewer_reject(viewer, decode_rc, 1);
        return 1;
    }
    return changed;
}

static void tg_gui_photo_viewer_drain(tg_gui_photo_viewer *viewer,
                                      int *photo_tick,
                                      int *interactive_event,
                                      int *save_requested)
{
    struct IntuiMessage *msg;
    int close_requested;

    if (viewer == 0 || viewer->ctx.window == 0) {
        return;
    }
    close_requested = 0;
    while ((msg = (struct IntuiMessage *)GetMsg(
                viewer->ctx.window->UserPort)) != 0) {
        ULONG msg_class;
        UWORD msg_code;

        msg_class = msg->Class;
        msg_code = msg->Code;
        ReplyMsg((struct Message *)msg);
        if (msg_class == IDCMP_INTUITICKS) {
            if (photo_tick != 0) {
                *photo_tick = 1;
            }
        } else if (interactive_event != 0) {
            *interactive_event = 1;
        }
        if (msg_class == IDCMP_CLOSEWINDOW ||
            (msg_class == IDCMP_VANILLAKEY && msg_code == 27U) ||
            (msg_class == IDCMP_RAWKEY && msg_code == 0x45U)) {
            close_requested = 1;
        } else if (msg_class == IDCMP_VANILLAKEY &&
                   (msg_code == 's' || msg_code == 'S')) {
            if (save_requested != 0) {
                *save_requested = 1;
            }
        } else if (msg_class == IDCMP_REFRESHWINDOW) {
            tg_gui_photo_viewer_refresh(viewer);
        }
    }
    if (close_requested) {
        tg_gui_photo_viewer_close(viewer);
    }
}

static int tg_gui_window_user_events_pending(
    const tg_gui_amiga_ctx *ctx, const tg_gui_photo_viewer *viewer)
{
    ULONG mask;

    if (ctx == 0 || ctx->window == 0 || ctx->window->UserPort == 0) {
        return 0;
    }
    mask = 1UL << ctx->window->UserPort->mp_SigBit;
    if (viewer != 0 && viewer->ctx.window != 0 &&
        viewer->ctx.window->UserPort != 0) {
        mask |= 1UL << viewer->ctx.window->UserPort->mp_SigBit;
    }
    return (SetSignal(0UL, 0UL) & mask) != 0UL;
}

/* --- Workbench resets ------------------------------------------------------
   Changing the Workbench's screen mode or colours makes Intuition close and
   reopen the Workbench screen, and the close fails while a program keeps a
   window there: the prefs program asks to close all windows except drawers.
   Where the system warns first, the window closes before the reset and opens
   again on the new screen after it. OS4 and AROS warn through Intuition's
   screen notification, MorphOS and AmigaOS 3 through screennotify.library,
   part of MorphOS and a free add-on for AmigaOS 3 (Aminet
   util/libs/ScreenNotify10). Without either nothing changes. */
#include <intuition/intuitionbase.h>
#if defined(__amigaos4__)
#include <intuition/notify.h>
#elif defined(__MORPHOS__) || defined(__MORPHOS)
#include <proto/screennotify.h>
#elif defined(__amigaos3__)
#include <inline/macros.h>
#endif

#if defined(__amigaos3__) || defined(__MORPHOS__) || defined(__MORPHOS)
#define TG_GUI_WBN_SCREENNOTIFY 1
/* Opened by hand, so a missing library only means no warning. */
struct Library *ScreenNotifyBase = 0;
#if defined(__amigaos3__)
#define TG_GUI_WBN_ADD(port) \
    LP2(0x36, APTR, AddWorkbenchClient, struct MsgPort *, (port), a0, \
        LONG, 0L, d0, , ScreenNotifyBase)
#define TG_GUI_WBN_REM(handle) \
    LP1(0x3c, BOOL, RemWorkbenchClient, APTR, (handle), a0, , ScreenNotifyBase)
#else
#define TG_GUI_WBN_ADD(port) AddWorkbenchClient((port), 0)
#define TG_GUI_WBN_REM(handle) RemWorkbenchClient(handle)
#endif
/* screennotify.library's message: type 3 is the Workbench, value FALSE
   "about to close", TRUE "open again". */
typedef struct tg_gui_wbn_msg {
    struct Message msg;
    ULONG type;
    APTR value;
} tg_gui_wbn_msg;
#elif defined(__amigaos4__) || defined(__AROS__)
#define TG_GUI_WBN_INTUITION 1
#if defined(__AROS__) && defined(SNA_Notify)
/* The names come with struct ScreenNotifyMessage, checked below. */
#define TG_GUI_WBN_AROS_SDK 1
#elif defined(__AROS__)
/* This SDK has the calls but not the names; AROS keeps OS4's values. */
#define SNA_Notify (TAG_USER + 0x02)
#define SNA_MsgPort (TAG_USER + 0x06)
#define SNA_Priority (TAG_USER + 0x07)
#define SNOTIFY_AFTER_OPENWB (1 << 2)
#define SNOTIFY_BEFORE_CLOSEWB (1 << 3)
#define SNOTIFY_WAIT_REPLY (1 << 15)
#endif
/* The head of Intuition's ScreenNotifyMessage: the class says which. */
#if defined(__AROS__)
/* AROS heads it with a MagicMessage, a Message with two more ULONGs: read
   with the OS4 head, the class came from mn_Magic, so every notice looked
   unknown and was replied at once with our window still open. Spelled out
   because not every SDK defines it, and nested like the original: on 64
   bit the whole head pads to 8 bytes. */
typedef struct tg_gui_wbn_head {
    struct Node node;
    struct MsgPort *reply_port;
    UWORD length;
    ULONG magic;
    ULONG version;
} tg_gui_wbn_head;
typedef struct tg_gui_wbn_msg {
    tg_gui_wbn_head head;
    ULONG notify_class;
} tg_gui_wbn_msg;
#if defined(TG_GUI_WBN_AROS_SDK)
/* Where the SDK has the real struct, a layout slip stops the build. */
typedef char tg_gui_wbn_layout_check[
    (offsetof(tg_gui_wbn_msg, notify_class) ==
     offsetof(struct ScreenNotifyMessage, snm_Class)) ? 1 : -1];
#endif
#else
typedef struct tg_gui_wbn_msg {
    struct Message msg;
    ULONG notify_class;
} tg_gui_wbn_msg;
#endif
#endif

static struct MsgPort *tg_gui_wbn_port = 0;
static APTR tg_gui_wbn_handle = 0;

/* 1 = the Workbench is about to close, 2 = it is open again, 0 = other. */
static int tg_gui_wbn_kind(const struct Message *m)
{
#if defined(TG_GUI_WBN_SCREENNOTIFY)
    const tg_gui_wbn_msg *w = (const tg_gui_wbn_msg *)m;

    if (w->type == 3UL) {
        return w->value != 0 ? 2 : 1;
    }
#elif defined(TG_GUI_WBN_INTUITION)
    const tg_gui_wbn_msg *w = (const tg_gui_wbn_msg *)m;

    if (w->notify_class == (ULONG)SNOTIFY_BEFORE_CLOSEWB) {
        return 1;
    }
    if (w->notify_class == (ULONG)SNOTIFY_AFTER_OPENWB) {
        return 2;
    }
#else
    (void)m;
#endif
    return 0;
}

static void tg_gui_wbn_end(void)
{
    struct Message *m;
    int tries;

    if (tg_gui_wbn_handle != 0) {
        /* The removal refuses while a round of notices is out: answer and
           retry. The port must outlive its registration, so if the round
           never ends (another client that never answers) the port and the
           library stay behind instead of leaving a dead port on the list. */
        for (tries = 0; tries < 500; ++tries) {
            BOOL gone = TRUE;

            while (tg_gui_wbn_port != 0 &&
                   (m = GetMsg(tg_gui_wbn_port)) != 0) {
                ReplyMsg(m);
            }
#if defined(TG_GUI_WBN_SCREENNOTIFY)
            gone = TG_GUI_WBN_REM(tg_gui_wbn_handle);
#elif defined(TG_GUI_WBN_INTUITION)
            gone = EndScreenNotify(tg_gui_wbn_handle);
#endif
            if (gone) {
                tg_gui_wbn_handle = 0;
                break;
            }
            Delay(2);
        }
        if (tg_gui_wbn_handle != 0) {
            tg_gui_log("window: Workbench notices still busy, port left open");
            tg_gui_wbn_handle = 0;
            tg_gui_wbn_port = 0;
#if defined(TG_GUI_WBN_SCREENNOTIFY)
            ScreenNotifyBase = 0;
#endif
            return;
        }
    }
    if (tg_gui_wbn_port != 0) {
        while ((m = GetMsg(tg_gui_wbn_port)) != 0) {
            ReplyMsg(m);
        }
        DeleteMsgPort(tg_gui_wbn_port);
        tg_gui_wbn_port = 0;
    }
#if defined(TG_GUI_WBN_SCREENNOTIFY)
    if (ScreenNotifyBase != 0) {
        CloseLibrary(ScreenNotifyBase);
        ScreenNotifyBase = 0;
    }
#endif
}

/* Ask to hear about Workbench resets while this window lives. Returns the
   signal to wait on, 0 when this system cannot tell. */
static ULONG tg_gui_wbn_begin(void)
{
#if defined(TG_GUI_WBN_SCREENNOTIFY) || defined(TG_GUI_WBN_INTUITION)
    tg_gui_wbn_port = CreateMsgPort();
    if (tg_gui_wbn_port == 0) {
        return 0UL;
    }
#if defined(TG_GUI_WBN_SCREENNOTIFY)
    ScreenNotifyBase = OpenLibrary((CONST_STRPTR)"screennotify.library", 1L);
    if (ScreenNotifyBase != 0) {
        tg_gui_wbn_handle = TG_GUI_WBN_ADD(tg_gui_wbn_port);
    }
#else
    {
        struct TagItem tags[4];

        tags[0].ti_Tag = SNA_Notify;
        tags[0].ti_Data = (ULONG)(SNOTIFY_WAIT_REPLY | SNOTIFY_BEFORE_CLOSEWB |
                                  SNOTIFY_AFTER_OPENWB);
        tags[1].ti_Tag = SNA_MsgPort;
        tags[1].ti_Data = TG_GUI_TAG(tg_gui_wbn_port);
        tags[2].ti_Tag = SNA_Priority;
        tags[2].ti_Data = 0;
        tags[3].ti_Tag = TAG_END;
        tags[3].ti_Data = 0;
        tg_gui_wbn_handle = StartScreenNotifyTagList(tags);
    }
#endif
    if (tg_gui_wbn_handle == 0) {
        tg_gui_wbn_end();
        return 0UL;
    }
    tg_gui_log("window: Workbench reset warning armed");
    return 1UL << tg_gui_wbn_port->mp_SigBit;
#else
    return 0UL;
#endif
}

/* True while IPrefs has a window of its own open: the requester that names
   the windows holding a Workbench reset back. IPrefs 47 calls its process
   "<< IPrefs >>" (with Latin-1 guillemets); under a name not listed here
   this never sees it. */
static int tg_gui_wbn_iprefs_asking(void)
{
    struct Task *iprefs;
    struct Screen *scr;
    ULONG ilock;
    int asking = 0;

    iprefs = FindTask((CONST_STRPTR)"\xab IPrefs \xbb");
    if (iprefs == 0) {
        iprefs = FindTask((CONST_STRPTR)"IPrefs");
    }
    if (iprefs == 0) {
        return 0;
    }
    ilock = LockIBase(0UL);
    for (scr = ((struct IntuitionBase *)IntuitionBase)->FirstScreen;
         scr != 0 && !asking; scr = scr->NextScreen) {
        struct Window *w;

        for (w = scr->FirstWindow; w != 0; w = w->NextWindow) {
            if (w->UserPort != 0 &&
                (void *)w->UserPort->mp_SigTask == (void *)iprefs) {
                asking = 1;
                break;
            }
        }
    }
    UnlockIBase(ilock);
    return asking;
}

/* After the window closed for a reset: every later notice is answered at
   once (nothing waits for a window here), and the window comes back when the
   Workbench has settled: open again, then three calm seconds with no notice
   and no IPrefs requester. A Shell or another program can hold the reset
   back; IPrefs then names it and retries whenever a window comes or goes, so
   coming back while it asks would only make it try again. With no notice at
   all for 20 s, or after 5 minutes, the window comes back anyway. */
static void tg_gui_wbn_park(void)
{
    unsigned int ticks;
    unsigned int calm = 0;
    int open_seen = 0;
    int asking_said = 0;

#if defined(TG_DIAG_FREEZE)
    tg_gui_diag_leave(); /* parked: no loop turns to watch */
#endif

    for (ticks = 0; ticks < 1200U && tg_gui_wbn_port != 0; ++ticks) {
        struct Message *m;
        int heard = 0;

        while ((m = GetMsg(tg_gui_wbn_port)) != 0) {
            int kind = tg_gui_wbn_kind(m);

            ReplyMsg(m);
            if (kind != 0) {
                heard = 1;
                if (kind == 2) {
                    open_seen = 1;
                }
            }
        }
        if ((SetSignal(0L, 0L) & SIGBREAKF_CTRL_C) != 0UL) {
            return;
        }
        if (heard) {
            calm = 0;
        } else if (tg_gui_wbn_iprefs_asking()) {
            calm = 0;
            if (!asking_said) {
                tg_gui_log("window: IPrefs asks to close other windows, "
                           "waiting");
                asking_said = 1;
            }
        } else if (++calm >= (open_seen ? 12U : 80U)) {
            tg_gui_log(open_seen ? "window: Workbench open again"
                                 : "window: no Workbench reopen notice, "
                                   "reopening anyway");
            return;
        }
        Delay(12); /* a quarter of a second */
    }
    tg_gui_log("window: Workbench reset still pending, reopening anyway");
}

/* The window the network break check looks at, 0 while there is none. */
static struct Window *tg_gui_break_window = 0;

/* For tg_net_set_break_check(): a Workbench reset warning, or a click on the
   close gadget, is waiting in our queues. On a dead link a network wait used
   to keep both waiting for minutes. Only looks, under Forbid() since the
   senders append to the same lists: the main loop takes the messages. */
static int tg_gui_window_break_check(void)
{
    struct Node *n;
    int found = 0;

    Forbid();
    if (tg_gui_wbn_port != 0 &&
        tg_gui_wbn_port->mp_MsgList.lh_Head->ln_Succ != 0) {
        found = 1;
    }
    if (!found && tg_gui_break_window != 0 &&
        tg_gui_break_window->UserPort != 0) {
        for (n = tg_gui_break_window->UserPort->mp_MsgList.lh_Head;
             n->ln_Succ != 0; n = n->ln_Succ) {
            if (((struct IntuiMessage *)n)->Class == IDCMP_CLOSEWINDOW) {
                found = 1;
                break;
            }
        }
    }
    Permit();
    return found;
}

/* Seconds the next network tick waits after ticks that lost the link: none
   after one failure, then 5 s, doubling up to a minute, so a dead link costs
   the window a stall now and then instead of one after another. */
static unsigned long tg_gui_tick_backoff_seconds(void)
{
    unsigned long n = tg_gui_session_link_failures();
    unsigned long s = 5UL;

    if (n < 2UL) {
        return 0UL;
    }
    while (n > 2UL && s < 60UL) {
        s *= 2UL;
        --n;
    }
    return s < 60UL ? s : 60UL;
}

/* After a network tick: when it lost the link, the next one is counted from
   now (the tick itself may have taken a minute) and the log says when. */
static void tg_gui_tick_after(time_t *last_poll, unsigned long interval)
{
    unsigned long fails = tg_gui_session_link_failures();

    if (fails != 0UL) {
        char line[80];
        unsigned long next = tg_gui_tick_backoff_seconds();

        if (next < interval) {
            next = interval;
        }
        *last_poll = time(0);
        sprintf(line, "tick: link lost %lu in a row, next try in %lu s",
                fails > 999UL ? 999UL : fails, next > 999UL ? 999UL : next);
        tg_gui_log(line);
    }
}


/* When the update notice is next offered a look (0 = at the first chance). */
static time_t tg_gui_update_next = (time_t)0;
/* The notice has just named a newer version: the main loop offers to
   install it, once. */
static int tg_gui_update_offer = 0;

/* Telegram has closed the session for good (tg_gui_session_closed_reason):
   once, a requester says so and offers the new login, which puts the auth
   file aside and quits, so the next start asks for the phone number.
   "Later" (or ESC) leaves the file where it is; the next start asks again
   at its first request. 1 = quit now. */
static int tg_gui_window_session_closed(struct Window *win, tg_gui_state *state)
{
    static char body[480];
    struct EasyStruct es;
    LONG pick;

    tg_locale_format(body, sizeof(body), TG_STR(MSG_ST_TELEGRAM_HAS_CLOSED_THIS_SESSION),
            tg_gui_session_closed_reason());
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_SESSION_CLOSED);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_LOG_IN_AGAIN_LATER);
    pick = tg_gui_amiga_easyreq_cancel_args(win, &es);
    if (pick == 1L) {
        if (tg_gui_session_closed_put_aside() == 0) {
            return 1;
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_MOVE_TELEGRAM_AUTH_BIN_AWAY));
        return 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_SESSION_CLOSED_RESTART_AMIGRAM_TO));
    return 0;
}

/* The update (tg_update.h): Amigram <newer> is offered; Update fetches the
   signed manifest and this platform's program from the update channel and
   puts it in place of this one, kept as Amigram.old. Offered once when the
   notice names the version, and from About while it holds. With ask 0
   ("Install updates by themselves") the question is skipped: the same
   signed install, then the same "Quit|Later". 1 = quit now (installed,
   and the user chose to start again). */
static int tg_gui_window_update_offer(struct Window *win, tg_gui_state *state,
                                      tg_gui_backend *backend, int ask)
{
    static char text[700];
    struct EasyStruct es;
    const char *newer = tg_gui_session_update_newer();
    char emsg[96];
    LONG pick;
    int rc;

    if (newer[0] == '\0' || !tg_gui_session_update_can_install() ||
        state->mode != TG_GUI_MODE_CHAT) {
        return 0;
    }
    tg_gui_window_format3(text, sizeof(text), TG_STR(MSG_UPDATE_OFFER),
                          MSG_UPDATE_OFFER_STR, newer, TG_VERSION,
                          TG_UPDATE_FILES_CHANNEL);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_UPDATE_TITLE);
    es.es_TextFormat = (APTR)text;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_UPDATE_BUTTONS);
    if (ask) {
        pick = tg_gui_amiga_easyreq_cancel_args(win, &es);
        if (pick != 1L) {
            return 0;
        }
    } else {
        tg_gui_log("update: installing by itself (switched on)");
    }
    tg_gui_window_format3(text, sizeof(text), TG_STR(MSG_UPDATE_FETCHING),
                          MSG_UPDATE_FETCHING_STR, newer, "", "");
    tg_gui_window_copy(state->status, sizeof(state->status), text);
    state->status_hint[0] = '\0';
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_update_install(newer, emsg, sizeof(emsg), stdout);
    if (rc != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           emsg[0] != '\0' ? emsg
                                            : TG_STR(MSG_UPDATE_FAILED));
        return 0;
    }
    tg_gui_window_format3(text, sizeof(text), TG_STR(MSG_UPDATE_INSTALLED),
                          MSG_UPDATE_INSTALLED_STR, newer, "", "");
    es.es_TextFormat = (APTR)text;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_UPDATE_INSTALLED_BUTTONS);
    pick = tg_gui_amiga_easyreq_cancel_args(win, &es);
    tg_gui_window_format3(text, sizeof(text),
                          TG_STR(MSG_UPDATE_INSTALLED_STATUS),
                          MSG_UPDATE_INSTALLED_STATUS_STR, newer, "", "");
    tg_gui_window_copy(state->status, sizeof(state->status), text);
    return pick == 1L;
}

/* Devices... (the Amigram menu): where the account is logged in, in a
   requester, which offers to log every other device out; that is asked
   once more before it is done. */
static void tg_gui_window_devices(struct Window *win, tg_gui_state *state,
                                  tg_gui_backend *backend)
{
    static char got[TG_MTPROTO_DEVICES_MAX * 200];
    static char body[sizeof(got) + 400];
    struct EasyStruct es;
    unsigned long n;
    int max_lines;
    int count;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open()) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_THE_DEVICES));
    tg_gui_window_paint(state, backend);
    count = tg_gui_session_devices(got, sizeof(got), stdout);
    if (count <= 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        tg_gui_window_paint(state, backend);
        return;
    }
    max_lines = 12;
    if (win->WScreen != 0 && win->WScreen->RastPort.TxHeight > 0) {
        max_lines = ((int)win->WScreen->Height /
                     (int)win->WScreen->RastPort.TxHeight) - 8;
    }
    if (max_lines < 6) {
        max_lines = 6;
    }
    tg_gui_window_copy(body, sizeof(body),
                       TG_STR(MSG_W_THIS_ACCOUNT_IS_OPEN_HERE));
    n = (unsigned long)strlen(body);
    tg_gui_requester_text(body + n, sizeof(body) - n, got, max_lines);
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_DEVICES);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)(count > 1 ? TG_STR(MSG_RQ_END_THE_OTHERS_CLOSE)
                                          : TG_STR(MSG_RQ_OK));
    if (count < 2) {
        /* this device alone: nothing to end */
        (void)tg_gui_amiga_easyreq_args(win, &es);
        return;
    }
    if (tg_gui_amiga_easyreq_args(win, &es) != 1L) {
        return; /* closed */
    }
    es.es_TextFormat = (APTR)TG_STR(MSG_W_END_EVERY_OTHER_SESSION);
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_END_THEM_CANCEL);
    if (tg_gui_amiga_easyreq_args(win, &es) != 1L) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       tg_gui_session_devices_end_others(stdout) == 0
                           ? TG_STR(MSG_ST_OTHER_SESSIONS_ENDED)
                           : TG_STR(MSG_ST_COULD_NOT_END_THEM));
    tg_gui_window_paint(state, backend);
}

/* Log out (the Amigram menu): a requester first, then auth.logOut. Once it
   has gone through the window quits, and the closing of the session
   removes the account's files: the next start shows the login. 1 = quit
   now. */
static int tg_gui_window_log_out(struct Window *win, tg_gui_state *state,
                                 tg_gui_backend *backend)
{
    struct EasyStruct es;
    LONG pick;

    if (state->mode != TG_GUI_MODE_CHAT) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_LOGOUT_NOT_LOGGED_IN));
        return 0;
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_LOGOUT_TITLE);
    es.es_TextFormat = (APTR)TG_STR(MSG_LOGOUT_BODY);
    es.es_GadgetFormat = (APTR)TG_STR(MSG_LOGOUT_BUTTONS);
    pick = tg_gui_amiga_easyreq_cancel_args(win, &es);
    if (pick != 1L) {
        return 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_LOGOUT_LOGGING_OUT));
    state->status_hint[0] = '\0';
    tg_gui_window_paint(state, backend);
    if (tg_gui_session_log_out(stdout) == 0) {
        return 1;
    }
    /* Telegram not reached, or a session that never opened (an offline
       start): the files can still go from this computer. */
    es.es_TextFormat = (APTR)TG_STR(MSG_LOGOUT_OFFLINE_BODY);
    es.es_GadgetFormat = (APTR)TG_STR(MSG_LOGOUT_OFFLINE_BUTTONS);
    pick = tg_gui_amiga_easyreq_cancel_args(win, &es);
    if (pick == 1L) {
        tg_gui_session_log_out_local();
        return 1;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_LOGOUT_FAILED));
    return 0;
}

static void tg_gui_window_poll_session(const tg_gui_state *state,
                                       time_t session_boot,
                                       unsigned long watch_seconds,
                                       unsigned long watch_boot_seconds,
                                       unsigned long watch_boot_grace,
                                       time_t last_key_time,
                                       time_t *last_receive_drain,
                                       time_t *last_session_poll,
                                       int *session_dirty,
                                       int *header_dirty)
{
    time_t now = time(0);
    unsigned long eff = watch_seconds;
    unsigned long today;

    if (now == (time_t)-1) {
        return;
    }
    /* The transcript's day lines call today by the clock of the message
       times; past midnight they repaint with the new day. */
    today = tg_gui_session_display_now() / TG_GUI_DAY_SECONDS + 1UL;
    if (state->today != today) {
        ((tg_gui_state *)state)->today = today;
        tg_gui_window_session_changed(session_dirty, header_dirty);
    }
    /* Online while the window (or its photo viewer) is in front, as the
       official apps do: Telegram sends "is typing" only to an account that
       is online. A request goes only when that changes or every three
       minutes while it lasts. */
    TG_GUI_PHASE("poll: presence");
    if (state->mode == TG_GUI_MODE_CHAT) {
        (void)tg_gui_session_presence(!state->notify_away, stdout);
    }
    TG_GUI_PHASE("poll: pinned");
    /* The pinned bar of a chat just opened: asked here, a moment after the
       chat is on screen, not at the next poll some seconds away. */
    if (tg_gui_session_pinned_step(stdout)) {
        tg_gui_window_session_changed(session_dirty, header_dirty);
    }
    /* Which chats are muted, for their marks in the list: learnt a chat at
       a time while nothing else is going on, and not under an open menu. */
    TG_GUI_PHASE("poll: mutes");
    if (!state->composing && !state->ctx_visible && !state->settings_open &&
        tg_gui_session_mutes_step(stdout)) {
        *session_dirty = 1;
    }
    /* A chat in front of the user is read, on Telegram too: the window is
       the active one, the chat shows its newest messages, and the user has
       opened a chat or touched the open one since the program started (the
       chat it opens by itself at start is not read behind the user's
       back). */
    TG_GUI_PHASE("poll: read");
    if (tg_gui_chat_touched && !state->notify_away &&
        state->mode == TG_GUI_MODE_CHAT && state->transcript_scroll == 0 &&
        !state->newest_dropped && tg_gui_session_read_step(stdout)) {
        tg_gui_window_session_changed(session_dirty, header_dirty);
    }
    /* The update notice: a look a minute after the start at the earliest,
       never while the user types or a transfer runs. The session goes
       round its channels once a day at most, one at each look; here it is
       only offered the chance now and then (soon again while channels wait
       their turn, sooner than usual when one could not be asked). */
    TG_GUI_PHASE("poll: update");
    if (state->update_can && state->update_check && !state->composing &&
        !tg_gui_session_transfer_busy() && session_boot != (time_t)-1 &&
        now >= session_boot && (unsigned long)(now - session_boot) >= 60UL &&
        now >= tg_gui_update_next) {
        char uline[TG_GUI_NAME_MAX];
        int urc = tg_gui_session_update_look(uline, sizeof(uline), stdout);

        tg_gui_update_next =
            now + (time_t)(urc < 0 ? 600 : urc == 2 ? 20 : 3600);
        if (urc == 1) {
            tg_gui_window_copy(((tg_gui_state *)state)->status,
                               sizeof(state->status), uline);
            *session_dirty = 1;
            tg_gui_update_offer = 1; /* the main loop offers to install */
        }
    }
    /* The others see "is typing..." while the user writes in the open
       chat: said again every few seconds, as long as the text changes. */
    if (state->typing_send && state->composing &&
        state->mode == TG_GUI_MODE_CHAT && state->input[0] != '\0' &&
        !tg_gui_session_transfer_busy()) {
        TG_GUI_PHASE("poll: typing");
        (void)tg_gui_session_typing_step(stdout);
    }
    if ((state->composing || tg_gui_session_transfer_busy()) &&
        now >= *last_receive_drain &&
        (unsigned long)(now - *last_receive_drain) >=
            TG_GUI_COMPOSE_RECEIVE_SECONDS) {
        *last_receive_drain = now;
        TG_GUI_PHASE("poll: receive");
        if (tg_gui_session_receive_pending(stdout)) {
            (void)tg_gui_context_follow((tg_gui_state *)state);
            tg_gui_window_session_changed(session_dirty, header_dirty);
        }
    }
    if (watch_boot_grace && session_boot != (time_t)-1 &&
        (unsigned long)(now - session_boot) < watch_boot_grace) {
        eff = watch_boot_seconds;
    }
    if (tg_gui_session_transfer_busy() &&
        eff < TG_GUI_TRANSFER_POLL_SECONDS) {
        eff = TG_GUI_TRANSFER_POLL_SECONDS;
    }
    if (eff < tg_gui_tick_backoff_seconds()) {
        eff = tg_gui_tick_backoff_seconds();
    }
    if ((unsigned long)(now - *last_session_poll) >= eff &&
        (!state->composing ||
         (unsigned long)(now - last_key_time) >=
             TG_GUI_COMPOSE_IDLE_POLL_SECONDS)) {
        *last_session_poll = now;
        TG_GUI_PHASE("poll: tick");
        if (tg_gui_session_tick(stdout)) {
            /* New messages shift the transcript under an open menu. */
            (void)tg_gui_context_follow((tg_gui_state *)state);
            tg_gui_window_session_changed(session_dirty, header_dirty);
        }
        {
            /* The interval counts from the END of a look. One that took as
               long as the interval itself (a 14 MHz 68020 on a slow link,
               seen on a real A1200: 2.5 s each) was followed at once by
               the next, for as long as they stayed that slow. */
            time_t ended = time(0);

            if (ended != (time_t)-1 && ended > *last_session_poll) {
                *last_session_poll = ended;
            }
        }
        tg_gui_tick_after(last_session_poll, eff);
    }
    TG_GUI_PHASE("poll: done");
}

/* Every window open starts fresh: no keyboard focus in the composer, no
   arrow-key focus, the transcript at its newest message. A window reopened
   after a Workbench reset or an AppIcon used to paint its first frame from the
   state of the window that closed and only then reset it: the composer still
   looked focused, the status line still said ENTER sends, and the Q and ESC
   typed into it quit the program. The sidebar showed one scroll position and
   took clicks for another. So this runs before the first paint. A draft in
   the composer stays; ENTER picks it up again. */
static void tg_gui_window_fresh_state(tg_gui_state *state)
{
    if (state->composing) {
        state->composing = 0;
        state->in_sel_active = 0;
        state->mention_active = 0;
        state->mention_count = 0;
        tg_gui_emoji_close(state);
        if (state->mode == TG_GUI_MODE_CHAT) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
        }
    }
    state->nav_chat = -1;   /* no arrow-key focus yet (0 would tint row 0) */
    state->in_filter = 0;
    state->forward_pick_active = 0;
    state->forward_message_id = 0UL;
    state->forward_source_index = 0UL;
    state->history_count = 0;
    state->history_pos = -1;
    state->history_draft[0] = '\0';
    state->chat_scroll = 0;
    state->chat_scroll_to_sel = 1; /* the open chat stays in view */
    state->transcript_scroll = 0;
    state->sb_drag = 0;
    state->drag_src = -1; /* no row-reorder drag armed */
    state->drag_active = 0;
    /* A login screen shows its caret from the first frame. */
    state->cursor_on = (state->mode != TG_GUI_MODE_CHAT) ? 1 : 0;
}

/* Our own new-message pop-up, the same on every lane: nothing to install,
   nothing linked (Ringhio, MagicBeacon and Herald each live on one system
   only, and AROS has none). A small borderless window in the top right
   corner of a screen, drawn like an incoming bubble of the chat: flat, in
   the bubble's dark grey with its rounded corners, the chat's name in a
   light shade of its avatar tint, the text white. It opens inactive so whoever types elsewhere keeps typing, and its first
   drawing is under the layer lock: the Send photo discipline, since a
   window drawn while it becomes active once froze MorphOS. It goes by
   itself after a few seconds; a click opens the chat. One at a time: the
   next news takes its place. */
#define TG_GUI_POPUP_SECONDS 10UL /* six were too few on a G5 */
#define TG_GUI_POPUP_PAD_X 8
#define TG_GUI_POPUP_PAD_Y 5
#define TG_GUI_POPUP_RADIUS 3 /* the bubbles' corner step (3,1,1) */

/* Its colours, slots of pens[]. */
#define TG_GUI_POPUP_BUBBLE 0
#define TG_GUI_POPUP_TEXT 1
#define TG_GUI_POPUP_NAME 2
#define TG_GUI_POPUP_DIM 3
#define TG_GUI_POPUP_PENS 4

/* Its text one step brighter than the chat's, since it is read at a glance
   from the corner of the eye (asked after the first look on a G5): white
   for the message, a light grey for the count, and the name's tint mixed
   this much toward white, the avatar tints being made for the circles
   behind white initials, too dark for letters on the bubble. */
#define TG_GUI_POPUP_NAME_LIGHTEN 45 /* percent */
static const tg_gui_rgb tg_gui_popup_text_rgb = {0xff, 0xff, 0xff};
static const tg_gui_rgb tg_gui_popup_dim_rgb = {0xc2, 0xc8, 0xd2};

typedef struct tg_gui_popup {
    struct Window *window;
    unsigned long peer_hi;  /* the chat it shows */
    unsigned long peer_lo;
    time_t shown;           /* when its latest news came */
    int compat;             /* AfA: glyphs through BltTemplate, not Text() */
    struct ColorMap *cmap;  /* its screen's, which holds the pens below */
    LONG pens[TG_GUI_POPUP_PENS];
    int obtained[TG_GUI_POPUP_PENS]; /* ours to give back */
    int exact;              /* a deep screen: exact colours */
    LONG name_fallback;     /* the system pen for the name, if no tint */
    int name_tint;          /* avatar tint the name pen holds: -1 the link
                               blue, -2 none yet */
    int want_tint;          /* the tint of the chat to show */
    int body_dim;           /* the second line is a count, not the text */
    struct BitMap *corners; /* what lay behind the four corners */
    struct TextFont *font;  /* its larger font, 0 when on the screen's */
    char head[TG_GUI_NAME_MAX + 16];
    char body[TG_GUI_NOTIFY_TEXT_MAX];
} tg_gui_popup;

#if defined(__AROS__) && defined(TG_DIAG_POPUP)
/* Keep the last completed resource operation in the log. Addresses are only
   printed, never followed: damaged resources may be what we are looking for. */
static void tg_gui_popup_diag(const tg_gui_popup *popup, const char *phase)
{
    char line[224];

    sprintf(line, "notify: %.24s win=%p font=%p corners=%p cmap=%p", phase,
            (void *)popup->window, (void *)popup->font,
            (void *)popup->corners, (void *)popup->cmap);
    tg_gui_log(line);
}
#define TG_GUI_POPUP_DIAG(popup, phase) tg_gui_popup_diag(popup, phase)
#define TG_GUI_POPUP_TRACE(phase) tg_gui_log("notify: " phase)
#else
#define TG_GUI_POPUP_DIAG(popup, phase) ((void)0)
#define TG_GUI_POPUP_TRACE(phase) ((void)0)
#endif

static int tg_gui_popup_width(tg_gui_popup *popup, struct RastPort *rp,
                              const char *text, unsigned long length)
{
    if (length == 0UL) {
        return 0;
    }
    if (popup->compat) {
        return tg_gui_amiga_bitmap_text_width(rp, text, length);
    }
    return (int)TextLength(rp, (STRPTR)text, (UWORD)length);
}

/* One line, cut with "..." where it does not fit. */
static void tg_gui_popup_line(tg_gui_popup *popup, int x, int baseline,
                              int max_w, const char *text)
{
    struct RastPort *rp = popup->window->RPort;
    unsigned long length = (unsigned long)strlen(text);
    unsigned long fit = length;
    int dots = 0;

    if (length == 0UL || max_w <= 0) {
        return;
    }
    if (tg_gui_popup_width(popup, rp, text, length) > max_w) {
        dots = tg_gui_popup_width(popup, rp, "...", 3UL);
        while (fit > 0UL &&
               tg_gui_popup_width(popup, rp, text, fit) + dots > max_w) {
            --fit;
        }
    }
    if (popup->compat) {
        tg_gui_amiga_blt_text(rp, x, baseline, text, fit);
        if (fit < length) {
            tg_gui_amiga_blt_text(rp, x + tg_gui_popup_width(popup, rp, text,
                                                             fit),
                                  baseline, "...", 3UL);
        }
        return;
    }
    Move(rp, x, baseline);
    if (fit > 0UL) {
        Text(rp, (STRPTR)text, (UWORD)fit);
    }
    if (fit < length) {
        Text(rp, (STRPTR)"...", 3);
    }
}

/* A bubble of the chat: what was behind the window in its corners, then
   the fill with the chat's corner step over it, the name, the line. */
static void tg_gui_popup_paint(tg_gui_popup *popup)
{
    struct Window *win = popup->window;
    struct RastPort *rp = win->RPort;
    int w = (int)win->Width;
    int h = (int)win->Height;
    int lh = (int)rp->TxHeight;
    int base = (int)rp->TxBaseline;
    int r = TG_GUI_POPUP_RADIUS;
    int i;

    SetDrMd(rp, JAM1);
    SetAPen(rp, (ULONG)popup->pens[TG_GUI_POPUP_BUBBLE]);
    if (popup->corners != 0) {
        for (i = 0; i < 4; ++i) {
            BltBitMapRastPort(popup->corners, i * r, 0, rp,
                              (i & 1) ? w - r : 0, (i & 2) ? h - r : 0, r, r,
                              0xC0);
        }
        RectFill(rp, r, 0, w - 1 - r, 0);
        RectFill(rp, 1, 1, w - 2, r - 1);
        RectFill(rp, 0, r, w - 1, h - 1 - r);
        RectFill(rp, 1, h - r, w - 2, h - 2);
        RectFill(rp, r, h - 1, w - 1 - r, h - 1);
    } else {
        RectFill(rp, 0, 0, w - 1, h - 1); /* square rather than wrong */
    }
    SetAPen(rp, (ULONG)popup->pens[TG_GUI_POPUP_NAME]);
    tg_gui_popup_line(popup, TG_GUI_POPUP_PAD_X, TG_GUI_POPUP_PAD_Y + base,
                      w - 2 * TG_GUI_POPUP_PAD_X, popup->head);
    SetAPen(rp, (ULONG)popup->pens[popup->body_dim ? TG_GUI_POPUP_DIM
                                                   : TG_GUI_POPUP_TEXT]);
    tg_gui_popup_line(popup, TG_GUI_POPUP_PAD_X,
                      TG_GUI_POPUP_PAD_Y + lh + 2 + base,
                      w - 2 * TG_GUI_POPUP_PAD_X, popup->body);
}

/* A repaint of an open pop-up, outside a refresh: under the layer lock. */
static void tg_gui_popup_repaint(tg_gui_popup *popup)
{
    struct Layer *layer = popup->window->RPort->Layer;

    if (layer != 0) {
        LockLayerRom(layer);
    }
    tg_gui_popup_paint(popup);
    if (layer != 0) {
        UnlockLayerRom(layer);
    }
}

/* One colour of the bubble on the pop-up's screen: the nearest the screen
   has, the exact one on a deep screen, else the system pen given. */
static void tg_gui_popup_pen(tg_gui_popup *popup, int slot,
                             const tg_gui_rgb *rgb, LONG fallback)
{
    LONG pen = -1;

    if (popup->obtained[slot] && popup->cmap != 0) {
        ReleasePen(popup->cmap, (ULONG)popup->pens[slot]);
    }
    if (popup->cmap != 0) {
        pen = tg_gui_amiga_obtain_rgb(popup->cmap, rgb, popup->exact);
    }
    popup->obtained[slot] = pen != -1;
    popup->pens[slot] = pen != -1 ? pen : fallback;
}

/* The name in a light shade of the chat's avatar tint. */
static void tg_gui_popup_name_pen(tg_gui_popup *popup)
{
    const tg_gui_rgb *base;
    tg_gui_rgb shade;
    int tint = popup->want_tint;

    if (tint == popup->name_tint) {
        return;
    }
    base = tint >= 0 ? &tg_gui_avatar_rgb[tint]
                     : &tg_gui_dark_pens[TG_GUI_PEN_LINK];
    shade.r = (unsigned char)(base->r + ((0xff - base->r) *
                                         TG_GUI_POPUP_NAME_LIGHTEN) / 100);
    shade.g = (unsigned char)(base->g + ((0xff - base->g) *
                                         TG_GUI_POPUP_NAME_LIGHTEN) / 100);
    shade.b = (unsigned char)(base->b + ((0xff - base->b) *
                                         TG_GUI_POPUP_NAME_LIGHTEN) / 100);
    tg_gui_popup_pen(popup, TG_GUI_POPUP_NAME, &shade, popup->name_fallback);
    popup->name_tint = tint;
}

static void tg_gui_popup_release_pens(tg_gui_popup *popup)
{
    int i;

    for (i = 0; i < TG_GUI_POPUP_PENS; ++i) {
        if (popup->obtained[i] && popup->cmap != 0) {
            ReleasePen(popup->cmap, (ULONG)popup->pens[i]);
        }
        popup->obtained[i] = 0;
    }
    popup->name_tint = -2;
}

static void tg_gui_popup_close_diskfont(void)
{
#if defined(__amigaos4__)
    if (IDiskfont != 0) {
        DropInterface((struct Interface *)IDiskfont);
        IDiskfont = 0;
    }
#endif
    if (DiskfontBase != 0) {
        TG_GUI_POPUP_TRACE("diskfont CloseLibrary begin");
        CloseLibrary(DiskfontBase);
        DiskfontBase = 0;
        TG_GUI_POPUP_TRACE("diskfont CloseLibrary end");
    }
}

/* Accepts a font only between `smallest` and `largest` points: a designed
   size asked for may come back as the nearest one the font has, which can
   be smaller than wanted (topaz 9 from the ROM for a topaz 10). */
static struct TextFont *tg_gui_popup_try_font(struct TextAttr *ta,
                                              UWORD smallest, UWORD largest)
{
    struct TextFont *font;

#if defined(__AROS__) && defined(TG_DIAG_POPUP)
    {
        char line[160];

        sprintf(line, "notify: OpenDiskFont %.63s size=%u flags=%u begin",
                ta->ta_Name, (unsigned int)ta->ta_YSize,
                (unsigned int)ta->ta_Flags);
        tg_gui_log(line);
    }
#endif
    font = OpenDiskFont(ta);
#if defined(__AROS__) && defined(TG_DIAG_POPUP)
    if (font != 0) {
        char line[160];

        sprintf(line, "notify: OpenDiskFont end font=%p size=%u flags=%u "
                      "style=%u refs=%u ext=%p", (void *)font,
                (unsigned int)font->tf_YSize, (unsigned int)font->tf_Flags,
                (unsigned int)font->tf_Style,
                (unsigned int)font->tf_Accessors, (void *)font->tf_Extension);
        tg_gui_log(line);
    } else {
        TG_GUI_POPUP_TRACE("OpenDiskFont end, no font");
    }
#endif

    if (font != 0 && (font->tf_YSize < smallest || font->tf_YSize > largest)) {
        TG_GUI_POPUP_TRACE("rejected font CloseFont begin");
        CloseFont(font);
        font = 0;
        TG_GUI_POPUP_TRACE("rejected font CloseFont end");
    }
    return font;
}

/* The pop-up's font: the screen's own, larger since it is read at a glance
   (the G5 test asked for bigger letters), and larger still on a tall screen
   (tg_gui_popup_font_size). A size its designer drew comes first, then one
   the system scales; the screen's font as it is when neither opens.
   diskfont.library stays open with it. */
static struct TextFont *tg_gui_popup_open_font(const struct TextFont *base,
                                               UWORD screen_height)
{
    struct TextAttr ta;
    struct TextFont *font = 0;
    UWORD want;
    UWORD size;

    if (base == 0 || base->tf_Message.mn_Node.ln_Name == 0 ||
        base->tf_YSize == 0) {
        return 0;
    }
    DiskfontBase = OpenLibrary((CONST_STRPTR)"diskfont.library", 36);
    if (DiskfontBase == 0) {
        return 0;
    }
#if defined(__amigaos4__)
    IDiskfont = (struct DiskfontIFace *)GetInterface(
        DiskfontBase, (CONST_STRPTR)"main", 1, 0);
    if (IDiskfont == 0) {
        tg_gui_popup_close_diskfont();
        return 0;
    }
#endif
    want = (UWORD)tg_gui_popup_font_size(base->tf_YSize, screen_height);
    ta.ta_Name = (STRPTR)base->tf_Message.mn_Node.ln_Name;
    ta.ta_Style = FS_NORMAL;
    for (size = want; font == 0 && size <= want + 2U; ++size) {
        ta.ta_YSize = size;
        ta.ta_Flags = FPF_DESIGNED; /* drawn at that size, not scaled */
        font = tg_gui_popup_try_font(&ta, want, want + 3U);
    }
    if (font == 0) {
        ta.ta_YSize = want;
        ta.ta_Flags = 0;
        font = tg_gui_popup_try_font(&ta, (UWORD)(base->tf_YSize + 1U),
                                     want + 3U);
    }
    if (font == 0) {
        tg_gui_popup_close_diskfont();
    }
    return font;
}

#if defined(TG_DIAG_FREEZE)
/* Where a pop-up is and what covers it: the tester never saw one that the
   log says opened. The layers in front of it are named by the task behind
   their window (no window titles: they can carry a document's name). */
static void tg_gui_diag_popup_line(const tg_gui_popup *popup, const char *what)
{
    struct Window *win = popup->window;
    struct Layer *l;
    char who[112];
    char line[320];
    unsigned int used = 0U;
    int n = 0;
    ULONG ilock;
    time_t now = time(0);

    if (win == 0) {
        return;
    }
    who[0] = '\0';
    ilock = LockIBase(0UL);
    for (l = win->WLayer != 0 ? win->WLayer->front : 0; l != 0 && n < 3;
         l = l->front, ++n) {
        struct Window *w;
        const char *name = "a layer without a window";
        char task_name[48];

        if (l == win->WScreen->BarLayer) {
            name = "the screen title bar";
        } else {
            for (w = win->WScreen->FirstWindow; w != 0; w = w->NextWindow) {
                if (w->WLayer == l) {
                    struct Task *t = w->UserPort != 0
                                         ? (struct Task *)w->UserPort->mp_SigTask
                                         : 0;

                    name = "a window without a port";
                    if (t != 0 && t->tc_Node.ln_Name != 0) {
                        sprintf(task_name, "a window of %.30s",
                                t->tc_Node.ln_Name);
                        name = task_name;
                    }
                    break;
                }
            }
        }
        if (used + strlen(name) + 3U < sizeof(who)) {
            used += (unsigned int)sprintf(who + used, "%s%s",
                                          n > 0 ? ", " : "", name);
        }
    }
    UnlockIBase(ilock); /* before the log: no disk I/O under that lock */
    sprintf(line,
            "diag: pop-up %.12s at %d,%d size %dx%d, %s%s, pens bubble %ld "
            "text %ld name %ld dim %ld%s, up %lu s",
            what, (int)win->LeftEdge, (int)win->TopEdge, (int)win->Width,
            (int)win->Height, n == 0 ? "in front of everything" : "behind ",
            who, (long)popup->pens[TG_GUI_POPUP_BUBBLE],
            (long)popup->pens[TG_GUI_POPUP_TEXT],
            (long)popup->pens[TG_GUI_POPUP_NAME],
            (long)popup->pens[TG_GUI_POPUP_DIM],
            popup->exact ? ", exact colours" : "",
            now != (time_t)-1 && now >= popup->shown
                ? (unsigned long)(now - popup->shown) % 100000UL
                : 0UL);
    tg_gui_log(line);
}
#endif

static void tg_gui_popup_close(tg_gui_popup *popup)
{
    if (popup == 0) {
        return;
    }
    if (popup->window != 0) {
        TG_GUI_PHASE("pop-up: close");
#if defined(TG_DIAG_FREEZE)
        tg_gui_diag_popup_line(popup, "closing");
        tg_gui_diag_popup = 0;
#endif
        TG_GUI_POPUP_DIAG(popup, "ReleasePen begin");
        tg_gui_popup_release_pens(popup); /* while its screen surely lives */
        TG_GUI_POPUP_DIAG(popup, "CloseWindow begin");
        CloseWindow(popup->window);
        popup->window = 0;
        TG_GUI_POPUP_DIAG(popup, "CloseWindow end");
    }
    if (popup->font != 0) {
        TG_GUI_POPUP_DIAG(popup, "CloseFont begin");
        CloseFont(popup->font);
        popup->font = 0;
        TG_GUI_POPUP_DIAG(popup, "CloseFont end");
        tg_gui_popup_close_diskfont();
    }
    if (popup->corners != 0) {
        TG_GUI_POPUP_DIAG(popup, "FreeBitMap begin");
        FreeBitMap(popup->corners);
        popup->corners = 0;
        TG_GUI_POPUP_DIAG(popup, "FreeBitMap end");
    }
}

/* What lies behind the four corners, read before the window covers it:
   the window is square and the bubble is not, and these systems have no
   shaped windows, so the corners get the screen's own pixels back. Should
   the screen change behind the pop-up in its few seconds, a corner shows a
   stale pixel or two. */
static struct BitMap *tg_gui_popup_corners(struct Screen *screen, int left,
                                           int top, int w, int h)
{
    struct BitMap *src = screen->RastPort.BitMap;
    struct BitMap *bm = 0;
    ULONG depth;
    int r = TG_GUI_POPUP_RADIUS;
    int i;

    if (src == 0 || left < 0 || top < 0 || w < 2 * r || h < 2 * r ||
        left + w > (int)screen->Width || top + h > (int)screen->Height) {
        return 0;
    }
    depth = GetBitMapAttr(src, BMA_DEPTH);
#if defined(__MORPHOS__) || defined(__MORPHOS)
    /* Without it MorphOS hands out a bitmap that is not the card's format
       (the inline photos' lesson, 1867123). */
    if (depth > 8UL) {
        bm = AllocBitMap((ULONG)(4 * r), (ULONG)r, depth, BMF_MINPLANES, src);
    }
#endif
    if (bm == 0) {
        bm = AllocBitMap((ULONG)(4 * r), (ULONG)r, depth, 0UL, src);
    }
    if (bm == 0) {
        return 0;
    }
    for (i = 0; i < 4; ++i) {
        BltBitMap(src, (i & 1) ? left + w - r : left,
                  (i & 2) ? top + h - r : top, bm, i * r, 0, r, r, 0xC0, 0xFF,
                  0);
    }
    return bm;
}

static int tg_gui_popup_open(tg_gui_popup *popup, struct Screen *screen,
                             int public_screen)
{
    /* Only measured, never shown: it sets the pop-up's width, tuned in
       0.0.97 on these 30 characters. It must not follow the program's name,
       or the rename to a shorter one narrows every pop-up. */
    static const char sample[] = "Telegram Amiga, a new message!";
    struct TagItem tags[16];
    struct RastPort *srp = &screen->RastPort;
    struct RastPort mrp; /* measures with the pop-up's own font */
    struct TextFont *font;
    struct DrawInfo *dri;
    struct Window *win;
    LONG dark = 1;  /* the system pens, should the screen give no colour */
    LONG light = 2;
    int lh;
    int w;
    int h;
    int left;
    int top;
    int i;

    popup->compat = tg_gui_amiga_afa_text_compat();
    TG_GUI_POPUP_DIAG(popup, "font open begin");
    popup->font = tg_gui_popup_open_font(srp->Font,
                                         (UWORD)screen->Height);
    TG_GUI_POPUP_DIAG(popup, "measure begin");
    font = popup->font != 0 ? popup->font : srp->Font;
    InitRastPort(&mrp);
    if (font != 0) {
        SetFont(&mrp, font);
    }
    lh = (font != 0) ? (int)font->tf_YSize : 8;
    if (lh < 6) {
        lh = 8;
    }
    w = (font != 0)
            ? tg_gui_popup_width(popup, &mrp, sample,
                                 (unsigned long)(sizeof(sample) - 1U))
            : 0;
#if defined(__AROS__) && defined(TG_DIAG_POPUP)
    {
        char line[96];

        /* These calls leave RP_Extra empty in the reference AROS tree.
           Check the running graphics.library without guessing an SDK LVO. */
        sprintf(line, "notify: measure end rp_extra=%p", (void *)mrp.RP_Extra);
        tg_gui_log(line);
    }
#endif
    w += 2 * TG_GUI_POPUP_PAD_X;
    if (w < (int)screen->Width / 5) {
        w = (int)screen->Width / 5; /* room for the text on a wide screen */
    }
    if (w < 160) {
        w = 160;
    }
    if (w > (int)screen->Width - 16) {
        w = (int)screen->Width - 16;
    }
    h = 2 * TG_GUI_POPUP_PAD_Y + 2 * lh + 2;
    left = (int)screen->Width - w - 8;
    top = (int)screen->BarHeight + 1 + 6;
    if (left < 0) {
        left = 0;
    }
    if (top + h > (int)screen->Height) {
        top = 0;
    }
    TG_GUI_POPUP_DIAG(popup, "corners begin");
    TG_GUI_PHASE("pop-up: corners");
    popup->corners = tg_gui_popup_corners(screen, left, top, w, h);
    TG_GUI_POPUP_DIAG(popup, "corners end");
    i = 0;
    tags[i].ti_Tag = WA_Left;
    tags[i++].ti_Data = (ULONG)left;
    tags[i].ti_Tag = WA_Top;
    tags[i++].ti_Data = (ULONG)top;
    tags[i].ti_Tag = WA_Width;
    tags[i++].ti_Data = (ULONG)w;
    tags[i].ti_Tag = WA_Height;
    tags[i++].ti_Data = (ULONG)h;
    tags[i].ti_Tag = WA_Borderless;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_Activate;
    tags[i++].ti_Data = FALSE;
    tags[i].ti_Tag = WA_SmartRefresh;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_RMBTrap;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_IDCMP;
    tags[i++].ti_Data = IDCMP_MOUSEBUTTONS | IDCMP_ACTIVEWINDOW |
                        IDCMP_REFRESHWINDOW;
    tags[i].ti_Tag = public_screen ? WA_PubScreen : WA_CustomScreen;
    tags[i++].ti_Data = TG_GUI_TAG(screen);
    tags[i].ti_Tag = TAG_END;
    tags[i++].ti_Data = 0;
    TG_GUI_POPUP_DIAG(popup, "OpenWindow begin");
    TG_GUI_PHASE("pop-up: OpenWindow");
    win = OpenWindowTagList(0, tags);
    TG_GUI_POPUP_TRACE("OpenWindow end");
    if (win == 0) {
        tg_gui_popup_close(popup); /* the corners */
        return 1;
    }
    if (font != 0) {
        SetFont(win->RPort, font); /* the font it was measured with */
    }
    dri = GetScreenDrawInfo(win->WScreen);
    if (dri != 0) {
        if ((int)dri->dri_NumPens > SHADOWPEN) {
            dark = dri->dri_Pens[SHADOWPEN];
            light = dri->dri_Pens[SHINEPEN];
        }
        FreeScreenDrawInfo(win->WScreen, dri);
    }
    popup->window = win;
    popup->cmap = win->WScreen->ViewPort.ColorMap;
    popup->exact = win->WScreen->RastPort.BitMap != 0 &&
                   GetBitMapAttr(win->WScreen->RastPort.BitMap, BMA_DEPTH) >
                       8UL;
    popup->name_fallback = light;
    popup->name_tint = -2;
    TG_GUI_POPUP_DIAG(popup, "pens begin");
    tg_gui_popup_pen(popup, TG_GUI_POPUP_BUBBLE,
                     &tg_gui_dark_pens[TG_GUI_PEN_SURFACE], dark);
    tg_gui_popup_pen(popup, TG_GUI_POPUP_TEXT, &tg_gui_popup_text_rgb, light);
    tg_gui_popup_pen(popup, TG_GUI_POPUP_DIM, &tg_gui_popup_dim_rgb, light);
    tg_gui_popup_name_pen(popup);
    TG_GUI_POPUP_DIAG(popup, "paint begin");
    TG_GUI_PHASE("pop-up: paint");
    tg_gui_popup_repaint(popup);
    TG_GUI_POPUP_DIAG(popup, "paint end");
    {
        char line[128];

        sprintf(line, "notify: pop-up %dx%d at %d,%d, font %d%s%s", w, h,
                left, top, lh, popup->font != 0 ? "" : " (screen's)",
                popup->corners != 0 ? "" : ", square");
        tg_gui_log(line);
    }
#if defined(TG_DIAG_FREEZE)
    {
        static struct Screen *said = 0;

        tg_gui_diag_popup = win;
        if (said != win->WScreen) {
            said = win->WScreen;
            tg_gui_diag_screen("pop-up", win->WScreen, 0);
        }
        tg_gui_diag_popup_line(popup, "opened");
    }
#endif
    return 0;
}

/* The latest news into the pop-up, opening it when needed. `screen` 0 means
   the default public screen (the Workbench, as a rule): that is where the
   user is when the client sits on its own screen or on its AppIcon. */
static void tg_gui_popup_show(tg_gui_popup *popup, const tg_gui_state *state,
                              struct Screen *screen)
{
    struct Screen *pub = 0;
    int i;

    if (popup == 0 || state == 0) {
        return;
    }
    tg_gui_notify_popup_text(state, popup->head, sizeof(popup->head),
                             popup->body, sizeof(popup->body));
    popup->peer_hi = state->notify_last_peer_hi;
    popup->peer_lo = state->notify_last_peer_lo;
    popup->shown = time(0);
    popup->body_dim = state->notify_mode != TG_GUI_NOTIFY_POPUP_TEXT ||
                      state->notify_last_text[0] == '\0';
    popup->want_tint = -1;
    for (i = 0; i < state->chat_count; ++i) {
        if (state->chats[i].peer_id_hi == popup->peer_hi &&
            state->chats[i].peer_id_lo == popup->peer_lo) {
            if (state->chats[i].avatar_color >= 0) {
                popup->want_tint =
                    state->chats[i].avatar_color % TG_GUI_AVATAR_COLORS;
            }
            break;
        }
    }
    if (screen == 0) {
        pub = LockPubScreen(0);
        if (pub == 0) {
            return;
        }
        screen = pub;
    }
    if (popup->window != 0 && popup->window->WScreen != screen) {
        tg_gui_popup_close(popup);
    }
    if (popup->window != 0) {
        TG_GUI_PHASE("pop-up: repaint");
        TG_GUI_POPUP_DIAG(popup, "repaint begin");
        tg_gui_popup_name_pen(popup);
        tg_gui_popup_repaint(popup);
        TG_GUI_POPUP_DIAG(popup, "repaint end");
    } else if (tg_gui_popup_open(popup, screen, pub != 0) != 0) {
        tg_gui_log("notify: pop-up did not open");
    }
    if (pub != 0) {
        UnlockPubScreen(0, pub); /* the open window holds the screen now */
    }
}

/* Its messages: 1 when it was clicked, so the chat opens. The window never
   activates itself, so becoming active with the pointer on it is a click
   too: MorphOS spends the first click on an inactive window on activating
   it and delivers no button. */
static int tg_gui_popup_drain(tg_gui_popup *popup)
{
    struct IntuiMessage *msg;
    int action = 0;

    if (popup == 0 || popup->window == 0) {
        return 0;
    }
    while ((msg = (struct IntuiMessage *)GetMsg(popup->window->UserPort)) !=
           0) {
        ULONG cls = msg->Class;
        UWORD code = msg->Code;

        ReplyMsg((struct Message *)msg);
        if (cls == IDCMP_REFRESHWINDOW) {
            BeginRefresh(popup->window);
            tg_gui_popup_paint(popup);
            EndRefresh(popup->window, TRUE);
        } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
            tg_gui_log("notify: pop-up clicked");
            action = 1;
        } else if (cls == IDCMP_ACTIVEWINDOW) {
            /* The window's own pointer position, relative to it on every
               system (a message's may not be, for this class). */
            WORD mx = popup->window->MouseX;
            WORD my = popup->window->MouseY;
            char line[64];

            sprintf(line, "notify: pop-up active, pointer %d,%d", (int)mx,
                    (int)my);
            tg_gui_log(line);
            if (mx >= 0 && my >= 0 && mx < popup->window->Width &&
                my < popup->window->Height) {
                action = 1;
            }
        }
    }
    return action;
}

static ULONG tg_gui_popup_sigmask(const tg_gui_popup *popup)
{
    if (popup == 0 || popup->window == 0 || popup->window->UserPort == 0) {
        return 0UL;
    }
    return 1UL << popup->window->UserPort->mp_SigBit;
}

/* Gone after its few seconds, or when the setting no longer wants it. */
static void tg_gui_popup_expire(tg_gui_popup *popup, const tg_gui_state *state)
{
    time_t now;

    if (popup == 0 || popup->window == 0) {
        return;
    }
    now = time(0);
    if (state->notify_mode < TG_GUI_NOTIFY_POPUP || now == (time_t)-1 ||
        now < popup->shown ||
        (unsigned long)(now - popup->shown) >= TG_GUI_POPUP_SECONDS) {
        tg_gui_popup_close(popup);
    }
}

/* New-message notification, window open or parked. */
typedef struct tg_gui_notify_ui {
    unsigned long seen_seq; /* state->notify_seq already handled */
    tg_gui_popup popup;
} tg_gui_notify_ui;

/* Intuition keeps the title pointer, so the text lives here. */
static char tg_gui_notify_title_text[96];

static void tg_gui_window_notify_title(struct Window *window,
                                       const tg_gui_state *state)
{
    char want[sizeof(tg_gui_notify_title_text)];

    if (window == 0) {
        return;
    }
    tg_gui_notify_title(state, want, sizeof(want));
    if (window->Title != 0 &&
        strcmp((const char *)window->Title, want) == 0) {
        return; /* already showing it: no title bar redraw */
    }
    TG_GUI_POPUP_TRACE("title begin");
    TG_GUI_PHASE("notify: SetWindowTitles");
    memcpy(tg_gui_notify_title_text, want, sizeof(want));
    SetWindowTitles(window, (CONST_STRPTR)tg_gui_notify_title_text,
                    (CONST_STRPTR)~0UL);
    TG_GUI_POPUP_TRACE("title end");
}

/* Plays a notification sound and says in the debug log what was heard. */
static void tg_gui_notify_sound(const char *path)
{
    char line[TG_NOTIFY_SOUND_MAX + 128]; /* 367 at most */
    int heard = tg_notify_sound_play(path);

    if (heard == TG_NOTIFY_HEARD_NOTHING) {
        return;
    }
    if (heard == TG_NOTIFY_HEARD_FILE) {
        sprintf(line, "notify: sound file %.255s", path);
    } else if (path[0] != '\0') {
        sprintf(line, "notify: sound file %.255s not played (%.48s), %s",
                path, tg_notify_sound_why(),
                heard == TG_NOTIFY_HEARD_CHIME ? "chime through AHI or Paula"
                                               : "no sound device, DisplayBeep");
    } else if (heard == TG_NOTIFY_HEARD_CHIME) {
        sprintf(line, "notify: chime through AHI or Paula");
    } else {
        const char *why = tg_notify_sound_why();

        sprintf(line, "notify: no chime (%.64s), DisplayBeep",
                why[0] != '\0' ? why : "no sound device");
    }
    tg_gui_log(line);
}

static void tg_gui_rexx_news_script(const tg_gui_state *state);

/* Pending chats ring independently; pop-ups still require the user away.
   `popup_screen` 0 is the default public screen. */
static void tg_gui_notify_news(tg_gui_notify_ui *ui, tg_gui_state *state,
                               int away,
                               struct Screen *popup_screen)
{
    time_t now;
    unsigned long server_now;
    char sound[TG_NOTIFY_SOUND_MAX];

    tg_notify_sound_poll();
    {
        const char *news = tg_notify_sound_news();

        if (news != 0) {
            char line[128];

            sprintf(line, "notify: %.100s", news);
            tg_gui_log(line);
        }
    }
    if (state->notify_seq == ui->seen_seq) {
        return;
    }
    ui->seen_seq = state->notify_seq;
    /* the script news runs, when one is chosen (Settings > ARexx) */
    tg_gui_rexx_news_script(state);
    TG_GUI_POPUP_TRACE("news begin");
    /* tg_notify_sound_play owns loading, playback and the fallback chime. */
    now = time(0);
    server_now = tg_gui_session_server_time();
    TG_GUI_PHASE("notify: sound");
    while (tg_gui_notify_ring_take_sound(state, server_now,
                now == (time_t)-1 ? 0UL : (unsigned long)now,
                sound, sizeof(sound))) {
        tg_gui_notify_sound(sound);
    }
    if (away && state->notify_mode >= TG_GUI_NOTIFY_POPUP) {
        TG_GUI_PHASE("notify: pop-up");
        tg_gui_popup_show(&ui->popup, state, popup_screen);
    }
    TG_GUI_POPUP_TRACE("news end");
}

static void tg_gui_window_notify_turn(tg_gui_notify_ui *ui,
                                      tg_gui_state *state,
                                      struct Window *window,
                                      struct Window *viewer_window,
                                      int own_screen)
{
    int here;

    if (ui == 0 || state == 0 || window == 0) {
        return;
    }
    here = (window->Flags & WFLG_WINDOWACTIVE) != 0UL ||
           (viewer_window != 0 &&
            (viewer_window->Flags & WFLG_WINDOWACTIVE) != 0UL);
    if (here) {
        int sel = state->selected_chat;

        /* Back at the window: what came in the open chat meanwhile is in
           front of the user now, and the pop-up has done its job. */
        if (state->mode == TG_GUI_MODE_CHAT && !state->in_search &&
            sel >= 0 && sel < state->chat_count &&
            tg_gui_notify_count_for(state, state->chats[sel].peer_id_hi,
                                    state->chats[sel].peer_id_lo) > 0) {
            tg_gui_notify_seen(state, state->chats[sel].peer_id_hi,
                               state->chats[sel].peer_id_lo);
        }
        tg_gui_popup_close(&ui->popup);
    }
    state->notify_away = !here;
    /* On its own screen the window is not where the user is: the beep goes
       to every screen and the pop-up to the Workbench. */
    TG_GUI_PHASE("notify: news");
    tg_gui_notify_news(ui, state, !here,
                       own_screen ? 0 : window->WScreen);
    TG_GUI_PHASE("notify: expire");
    tg_gui_popup_expire(&ui->popup, state);
    TG_GUI_PHASE("notify: title");
    tg_gui_window_notify_title(window, state);
}

/* A click on the pop-up, or the AppIcon double-clicked with news waiting:
   the chat with the news opens. Not over a draft in the composer, which
   would then go to the other chat, nor over a search or a forward pick: the
   window comes forward and the badge shows the way. */
static void tg_gui_window_notify_open(tg_gui_state *state,
                                      tg_gui_backend *backend,
                                      unsigned long peer_hi,
                                      unsigned long peer_lo)
{
    int i;

    if (state->mode != TG_GUI_MODE_CHAT || state->in_search ||
        state->search_active || state->forward_pick_active ||
        (state->composing && state->input[0] != '\0')) {
        return;
    }
    for (i = 0; i < state->chat_count; ++i) {
        if (state->chats[i].peer_id_hi == peer_hi &&
            state->chats[i].peer_id_lo == peer_lo) {
            if (i == state->selected_chat) {
                tg_gui_notify_seen(state, peer_hi, peer_lo);
                return; /* already open: the news are in the transcript */
            }
            if (state->composing) {
                state->composing = 0;
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
            }
            tg_gui_window_open_selection(state, i, backend);
            return;
        }
    }
}

/* --- the ARexx port --------------------------------------------------------
   A public message port, AMIGRAM (AMIGRAM.1 and so on when a copy already
   runs), that takes ARexx commands from scripts and from the Shell:
       rx "address AMIGRAM 'SHOW'"
   SHOW brings the window up (from its AppIcon too), HIDE parks it on the
   AppIcon, OPEN <name> opens a chat by its name, QUIT ends the program.
   The result code is 0, 5 when OPEN finds no such chat (or the chat list
   is showing something else), 10 for a command it does not know.
   rexxsyslib.library is not needed: a command is a message whose first
   argument is the line, answered with a number. The port lives from the
   first window to the end of the program, across the AppIcon. */
static struct MsgPort *tg_gui_rexx_port = 0;
static char tg_gui_rexx_port_name[16];
/* A command line: SEND carries a chat's name and a message. */
#define TG_GUI_REXX_ARG_MAX 1024
/* rexxsyslib.library, only for the commands that answer with a text: the
   answer is an argstring, and only the library can make one. Opened the
   first time one is asked for; without it those commands fail and the
   others are not touched. */
#if defined(__amigaos4__) || defined(__MORPHOS__) || defined(__MORPHOS)
struct Library *RexxSysBase = 0;
#else
struct RxsLib *RexxSysBase = 0;
#endif
#if defined(__amigaos4__)
struct RexxSysIFace *IRexxSys = 0;
#endif
/* The second result of a message is a pointer-sized field on AROS and a
   LONG everywhere else. */
#if defined(__AROS__)
typedef IPTR tg_gui_rexx_result2;
#else
typedef LONG tg_gui_rexx_result2;
#endif

static int tg_gui_rexx_lib_open(void)
{
    if (RexxSysBase == 0) {
        RexxSysBase = (void *)OpenLibrary((CONST_STRPTR)"rexxsyslib.library",
                                          0L);
#if defined(__amigaos4__)
        if (RexxSysBase != 0) {
            IRexxSys = (struct RexxSysIFace *)GetInterface(
                (struct Library *)RexxSysBase, "main", 1L, 0);
            if (IRexxSys == 0) {
                CloseLibrary((struct Library *)RexxSysBase);
                RexxSysBase = 0;
            }
        }
#endif
    }
    return RexxSysBase != 0;
}

static void tg_gui_rexx_lib_close(void)
{
#if defined(__amigaos4__)
    if (IRexxSys != 0) {
        DropInterface((struct Interface *)IRexxSys);
        IRexxSys = 0;
    }
#endif
    if (RexxSysBase != 0) {
        CloseLibrary((struct Library *)RexxSysBase);
        RexxSysBase = 0;
    }
}

static void tg_gui_rexx_open(void)
{
    struct MsgPort *port;
    int n;

    if (tg_gui_rexx_port != 0) {
        return;
    }
    port = CreateMsgPort();
    if (port == 0) {
        return;
    }
    /* The name is looked for and taken in one breath. */
    Forbid();
    for (n = 0; n < 9; ++n) {
        if (n == 0) {
            strcpy(tg_gui_rexx_port_name, "AMIGRAM");
        } else {
            sprintf(tg_gui_rexx_port_name, "AMIGRAM.%d", n);
        }
        if (FindPort((STRPTR)tg_gui_rexx_port_name) == 0) {
            break;
        }
    }
    if (n < 9) {
        port->mp_Node.ln_Name = (char *)tg_gui_rexx_port_name;
        port->mp_Node.ln_Pri = 0;
        AddPort(port);
        tg_gui_rexx_port = port;
    }
    Permit();
    if (tg_gui_rexx_port == 0) {
        DeleteMsgPort(port);
        return;
    }
    tg_gui_log("arexx: port open");
}

/* Answers a command: its result code and, for the ones that answer with
   a text, the text (0 = none). The text reaches the script only when it
   asked for results ("options results") and the library is there; a text
   that cannot be handed over turns a success into an error. */
static void tg_gui_rexx_reply_text(struct Message *m, long rc,
                                   const char *text)
{
    if (m->mn_Length >= sizeof(struct RexxMsg)) {
        struct RexxMsg *rm = (struct RexxMsg *)m;

        rm->rm_Result2 = 0;
        if (rc == 0L && text != 0 && (rm->rm_Action & RXFF_RESULT) != 0) {
            if (tg_gui_rexx_lib_open()) {
                rm->rm_Result2 = (tg_gui_rexx_result2)CreateArgstring(
                    (CONST_STRPTR)text, (ULONG)strlen(text));
            }
            if (rm->rm_Result2 == 0) {
                rc = 20L;
            }
        }
        rm->rm_Result1 = (LONG)rc;
    }
    ReplyMsg(m);
}

static void tg_gui_rexx_reply(struct Message *m, long rc)
{
    tg_gui_rexx_reply_text(m, rc, 0);
}

/* The script news runs (Settings > ARexx): handed to ARexx at its REXX
   port as a function with the chat's name as its one argument, its host
   this port, so that ADDRESS AMIGRAM is in place and NEWS reads the rest.
   It runs on its own; its message comes back here when it ends, and is
   only counted and freed. Without ARexx running, or with a few still
   running, none is started. rm_Args is a pointer-sized integer on AROS. */
#if defined(__AROS__)
#define TG_GUI_REXX_ARG(p) ((IPTR)(p))
#else
#define TG_GUI_REXX_ARG(p) ((STRPTR)(p))
#endif
#define TG_GUI_REXX_NEWS_RUNNING_MAX 3
static struct RexxMsg *tg_gui_rexx_news_msgs[TG_GUI_REXX_NEWS_RUNNING_MAX];
static int tg_gui_rexx_news_out = 0;

static void tg_gui_rexx_news_script(const tg_gui_state *state)
{
    static char name[TG_GUI_NAME_MAX * 2];
    struct RexxMsg *rm;
    struct MsgPort *rexx;
    int slot;

    if (state == 0 || state->arexx_news[0] == '\0' ||
        tg_gui_rexx_port == 0) {
        return;
    }
    for (slot = 0; slot < TG_GUI_REXX_NEWS_RUNNING_MAX; ++slot) {
        if (tg_gui_rexx_news_msgs[slot] == 0) {
            break;
        }
    }
    if (slot == TG_GUI_REXX_NEWS_RUNNING_MAX) {
        tg_gui_log("arexx: news scripts still running, none started");
        return;
    }
    if (!tg_gui_rexx_lib_open()) {
        tg_gui_log("arexx: no rexxsyslib.library, news script not started");
        return;
    }
    /* the chat's name, its emoji as text and no style marks */
    tg_gui_emoji_expand_pairs(name, sizeof(name), state->notify_last_name);
    /* STRPTR: the strings are CONST_STRPTR on some systems, not on AROS */
    rm = CreateRexxMsg(tg_gui_rexx_port, (STRPTR)"rexx",
                       (STRPTR)tg_gui_rexx_port_name);
    if (rm == 0) {
        return;
    }
    rm->rm_Args[0] = TG_GUI_REXX_ARG(CreateArgstring(
        (CONST_STRPTR)state->arexx_news, (ULONG)strlen(state->arexx_news)));
    rm->rm_Args[1] = TG_GUI_REXX_ARG(CreateArgstring(
        (CONST_STRPTR)name, (ULONG)strlen(name)));
    if (rm->rm_Args[0] == 0 || rm->rm_Args[1] == 0) {
        ClearRexxMsg(rm, 2UL);
        DeleteRexxMsg(rm);
        return;
    }
    rm->rm_Action = RXFUNC | 1UL;
    Forbid();
    rexx = FindPort((STRPTR)"REXX");
    if (rexx != 0) {
        PutMsg(rexx, (struct Message *)rm);
    }
    Permit();
    if (rexx == 0) {
        tg_gui_log("arexx: ARexx is not running, news script not started");
        ClearRexxMsg(rm, 2UL);
        DeleteRexxMsg(rm);
        return;
    }
    tg_gui_rexx_news_msgs[slot] = rm;
    ++tg_gui_rexx_news_out;
    tg_gui_log("arexx: news script started");
}

/* A message come back to the port: one of the news scripts, ended, is
   counted and freed (1); anything else is not ours to touch (0). */
static int tg_gui_rexx_news_back(struct Message *m)
{
    struct RexxMsg *rm = (struct RexxMsg *)m;
    char line[80];
    int slot;

    for (slot = 0; slot < TG_GUI_REXX_NEWS_RUNNING_MAX; ++slot) {
        if (tg_gui_rexx_news_msgs[slot] == rm) {
            break;
        }
    }
    if (slot == TG_GUI_REXX_NEWS_RUNNING_MAX) {
        return 0;
    }
    tg_gui_rexx_news_msgs[slot] = 0;
    --tg_gui_rexx_news_out;
    if (rm->rm_Result1 != 0) {
        /* 5 with error 1 when the script was not found, for one */
        sprintf(line, "arexx: news script ended with %ld (error %ld)",
                (long)rm->rm_Result1, (long)rm->rm_Result2);
        tg_gui_log(line);
    } else {
        tg_gui_log("arexx: news script ended");
    }
    /* no RXFF_RESULT asked: no result string to free */
    ClearRexxMsg(rm, 2UL);
    DeleteRexxMsg(rm);
    return 1;
}

/* The commands that need no window: the three that answer with a text and
   SEND. 1 = this was one of them and it is answered (*sent says a message
   went out, so the window shows it); 0 = it is for the caller. */
static int tg_gui_rexx_common(tg_gui_state *state, struct Message *m,
                              int code, char *arg, int *sent)
{
    char text[TG_GUI_NAME_MAX + 16];

    *sent = 0;
    if (code == TG_GUI_REXX_UNREAD) {
        sprintf(text, "%lu", tg_gui_unread_total(state));
        tg_gui_rexx_reply_text(m, 0L, text);
        return 1;
    }
    if (code == TG_GUI_REXX_CHAT) {
        /* The open chat's name, its emoji as text; empty with none open. */
        if (state->mode == TG_GUI_MODE_CHAT && state->open_chat_valid) {
            tg_gui_emoji_expand_pairs(text, sizeof(text),
                                      state->open_chat.name);
        } else {
            text[0] = '\0';
        }
        tg_gui_rexx_reply_text(m, 0L, text);
        return 1;
    }
    if (code == TG_GUI_REXX_VERSION) {
        tg_gui_rexx_reply_text(m, 0L, TG_APP_NAME " " TG_VERSION);
        return 1;
    }
    if (code == TG_GUI_REXX_CHATS) {
        /* the list as it stands: 5 while it holds something else */
        static char list[TG_GUI_MAX_CHATS * 48];

        if (tg_gui_rexx_chats_text(state, list, sizeof(list)) < 0) {
            tg_gui_rexx_reply(m, 5L);
        } else {
            tg_gui_rexx_reply_text(m, 0L, list);
        }
        return 1;
    }
    if (code == TG_GUI_REXX_LAST) {
        static char last[TG_GUI_MSG_TEXT_MAX + TG_GUI_NAME_MAX];

        (void)tg_gui_rexx_last_text(state, last, sizeof(last));
        tg_gui_rexx_reply_text(m, 0L, last);
        return 1;
    }
    if (code == TG_GUI_REXX_NEWS) {
        static char news[TG_GUI_NOTIFY_TEXT_MAX * 2 + TG_GUI_NAME_MAX * 2];

        (void)tg_gui_rexx_news_text(state, news, sizeof(news));
        tg_gui_rexx_reply_text(m, 0L, news);
        return 1;
    }
    if (code == TG_GUI_REXX_SEND) {
        const char *chat = 0;
        const char *body = 0;
        long rc = 0L;
        int row;

        if (!state->arexx_send) {
            /* Off unless the user switched it on: any program on the
               machine could otherwise write as the user. */
            tg_gui_log("arexx: send asked, but it is switched off");
            rc = 10L;
        } else if (!tg_gui_rexx_split_send(arg, &chat, &body)) {
            rc = 10L;
        } else if (state->mode != TG_GUI_MODE_CHAT || state->in_search ||
                   state->in_filter || state->forward_pick_active ||
                   !tg_gui_session_is_open() ||
                   (row = tg_gui_chat_named(state, chat)) < 0) {
            rc = 5L; /* no chat of exactly that name in the list */
        } else if (tg_gui_session_send_to(state->chats[row].index, body,
                                          stdout) != 0) {
            rc = 20L;
        } else {
            *sent = 1;
        }
        tg_gui_rexx_reply(m, rc);
        return 1;
    }
    return 0;
}

static void tg_gui_rexx_close(void)
{
    struct Message *m;
    int tries;

    if (tg_gui_rexx_port == 0) {
        return;
    }
    RemPort(tg_gui_rexx_port); /* nobody finds it from here on */
    /* News scripts still running answer here: a few seconds for them. */
    for (tries = 0; tries < 50; ++tries) {
        while ((m = GetMsg(tg_gui_rexx_port)) != 0) {
            if (m->mn_Node.ln_Type == NT_REPLYMSG) {
                (void)tg_gui_rexx_news_back(m);
            } else {
                tg_gui_rexx_reply(m, 20L); /* the program is going */
            }
        }
        if (tg_gui_rexx_news_out <= 0) {
            break;
        }
        Delay(5L);
    }
    if (tg_gui_rexx_news_out > 0) {
        /* One that does not end would answer into freed memory: the port
           stays, deaf, and its few bytes with it. */
        tg_gui_rexx_port->mp_Flags = PA_IGNORE;
        memset(tg_gui_rexx_news_msgs, 0, sizeof(tg_gui_rexx_news_msgs));
        tg_gui_rexx_news_out = 0;
        tg_gui_log("arexx: a news script still runs: its port stays");
    } else {
        DeleteMsgPort(tg_gui_rexx_port);
    }
    tg_gui_rexx_port = 0;
    tg_gui_rexx_lib_close();
}

static ULONG tg_gui_rexx_sigmask(void)
{
    return tg_gui_rexx_port != 0 ? (1UL << tg_gui_rexx_port->mp_SigBit)
                                 : 0UL;
}

/* The next command waiting at the port: its code (TG_GUI_REXX_*) and, for
   OPEN, the chat's name. The message comes back to be answered with
   tg_gui_rexx_reply once the command is done; 0 = nothing waiting. */
static struct Message *tg_gui_rexx_get(int *code, char *arg,
                                       unsigned long arg_size)
{
    struct Message *m;
    static char line[TG_GUI_REXX_ARG_MAX + 16];
    const char *rest = "";
    const char *text = 0;
    unsigned long i;

    *code = TG_GUI_REXX_UNKNOWN;
    arg[0] = '\0';
    if (tg_gui_rexx_port == 0) {
        return 0;
    }
    /* A news script's message back is no command: freed, and the next. */
    while ((m = GetMsg(tg_gui_rexx_port)) != 0 &&
           m->mn_Node.ln_Type == NT_REPLYMSG) {
        (void)tg_gui_rexx_news_back(m);
    }
    if (m == 0) {
        return 0;
    }
    /* Anyone can send anything to a public port: only a message the size
       of an ARexx one, carrying a command, is read as one. */
    if (m->mn_Length >= sizeof(struct RexxMsg) &&
        (((struct RexxMsg *)m)->rm_Action & 0xff000000UL) == RXCOMM) {
        text = (const char *)((struct RexxMsg *)m)->rm_Args[0];
    }
    if (text == 0) {
        return m;
    }
    for (i = 0UL; i + 1UL < sizeof(line) && text[i] != '\0'; ++i) {
        line[i] = text[i];
    }
    line[i] = '\0';
#if defined(TG_DIAG_FREEZE)
    if (strncmp(line, "DIAGSTALL", 9) == 0) {
        rest = line + 9;
        while (*rest == ' ') {
            ++rest;
        }
        *code = TG_GUI_DIAG_REXX_STALL;
    } else if (strncmp(line, "DIAGPOPUP", 9) == 0) {
        *code = TG_GUI_DIAG_REXX_POPUP;
    } else if (strncmp(line, "DIAGCHIME", 9) == 0) {
        *code = TG_GUI_DIAG_REXX_CHIME;
    } else
#endif
    *code = tg_gui_rexx_command(line, &rest);
    for (i = 0UL; i + 1UL < arg_size && rest[i] != '\0'; ++i) {
        arg[i] = rest[i];
    }
    arg[i] = '\0';
    return m;
}

/* What a line of the settings panel does: the menu action that sets it
   (the handlers the Settings menu had are still the one place each
   preference is set and saved), 0 when it was done here. dir steps a
   choice on (+1) or back (-1). */
static APTR tg_gui_window_settings_action(tg_gui_state *state, int id,
                                          int dir)
{
    static const int notify_modes[4] = {
        TG_GUI_NOTIFY_OFF, TG_GUI_NOTIFY_TITLE, TG_GUI_NOTIFY_POPUP,
        TG_GUI_NOTIFY_POPUP_TEXT
    };
    static const long notify_ids[4] = {
        TG_MENU_NOTIFY_OFF, TG_MENU_NOTIFY_TITLE, TG_MENU_NOTIFY_POPUP,
        TG_MENU_NOTIFY_TEXT
    };
    static const int dither_modes[3] = {
        TG_GUI_PHOTO_DITHER_FULL, TG_GUI_PHOTO_DITHER_LIGHT,
        TG_GUI_PHOTO_DITHER_OFF
    };
    static const long dither_ids[3] = {
        TG_MENU_DITHER_FULL, TG_MENU_DITHER_LIGHT, TG_MENU_DITHER_OFF
    };
    static const unsigned long cache_sizes[4] = {
        10UL, 50UL, 200UL, TG_GUI_PHOTO_CACHE_UNLIMITED_MB
    };
    static const long cache_ids[4] = {
        TG_MENU_CACHE_10, TG_MENU_CACHE_50, TG_MENU_CACHE_200,
        TG_MENU_CACHE_UNLIMITED
    };
    int at = 0;
    int k;

    switch (id) {
    case TG_GUI_SET_NOTIFY:
        for (k = 0; k < 4; ++k) {
            if (notify_modes[k] == state->notify_mode) {
                at = k;
            }
        }
        return (APTR)notify_ids[(at + (dir < 0 ? 3 : 1)) % 4];
    case TG_GUI_SET_DITHER:
        for (k = 0; k < 3; ++k) {
            if (dither_modes[k] == state->photo_dither) {
                at = k;
            }
        }
        return (APTR)dither_ids[(at + (dir < 0 ? 2 : 1)) % 3];
    case TG_GUI_SET_CACHE:
        at = 1; /* 50 MB, the default, for a value not in the list */
        for (k = 0; k < 4; ++k) {
            if (cache_sizes[k] == state->photo_cache_limit_mb) {
                at = k;
            }
        }
        return (APTR)cache_ids[(at + (dir < 0 ? 3 : 1)) % 4];
    case TG_GUI_SET_BEEP: return (APTR)TG_MENU_NOTIFY_BEEP;
    case TG_GUI_SET_QUIET: {
        /* How long a chat that rang stays quiet. A number from the file
           that is not on the list steps to its neighbour on the list. */
        static const unsigned long pauses[5] = { 0UL, 5UL, 10UL, 30UL, 60UL };
        static const long names[5] = {
            MSG_ST_PAUSE_OFF, MSG_ST_PAUSE_5S, MSG_ST_PAUSE_10S,
            MSG_ST_PAUSE_30S, MSG_ST_PAUSE_1MIN
        };
        static const char *const names_en[5] = {
            MSG_ST_PAUSE_OFF_STR, MSG_ST_PAUSE_5S_STR, MSG_ST_PAUSE_10S_STR,
            MSG_ST_PAUSE_30S_STR, MSG_ST_PAUSE_1MIN_STR
        };

        at = 0;
        for (k = 0; k < 5; ++k) {
            if (pauses[k] <= state->notify_quiet) {
                at = k;
            }
        }
        if (dir < 0) {
            at = pauses[at] < state->notify_quiet ? at : (at + 4) % 5;
        } else {
            at = (at + 1) % 5;
        }
        state->notify_quiet = pauses[at];
        (void)mkdir("data", 0777);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           tg_gui_notify_preferences_save(
                               TG_NOTIFY_FILE, state->notify_mode,
                               state->notify_beep, state->notify_explicit,
                               state->notify_sound,
                               state->notify_quiet) == 0
                               ? tg_str(names[at], names_en[at])
                               : TG_STR(MSG_ST_COULD_NOT_SAVE_THE_PAUSE));
        return 0;
    }
    case TG_GUI_SET_SOUND_FILE: return (APTR)TG_MENU_NOTIFY_SOUND;
    case TG_GUI_SET_CHIME: return (APTR)TG_MENU_NOTIFY_CHIME;
    case TG_GUI_SET_INLINE: return (APTR)TG_MENU_INLINEPHOTOS;
    case TG_GUI_SET_FULLSIZE: return (APTR)TG_MENU_FULLPHOTOS;
    case TG_GUI_SET_CACHE_CLEAR: return (APTR)TG_MENU_CACHE_CLEAR;
    case TG_GUI_SET_EMOJI: return (APTR)TG_MENU_ENABLEEMOJI;
    case TG_GUI_SET_EMOTICONS: return (APTR)TG_MENU_EMOTICONS;
    case TG_GUI_SET_AVATARS: return (APTR)TG_MENU_AVATARS;
    case TG_GUI_SET_OWN_SCREEN: return (APTR)TG_MENU_OWNSCREEN;
    case TG_GUI_SET_DOWNLOAD: return (APTR)TG_MENU_DLDIR;
    case TG_GUI_SET_PLAYER: return (APTR)TG_MENU_PLAYER;
    case TG_GUI_SET_AREXX_NEWS: return (APTR)TG_MENU_AREXX_NEWS;
    case TG_GUI_SET_LANGUAGE: return (APTR)TG_MENU_LANGUAGE;
    case TG_GUI_SET_CHARSET:
        /* automatic, then every set, round; read once, at the next start */
        at = state->charset_choice < 0 ? -1 : state->charset_choice;
        at = (at + 1 + (dir < 0 ? TG_CHARSET_COUNT : 1)) %
                 (TG_CHARSET_COUNT + 1) - 1;
        (void)mkdir("data", 0777);
        if (tg_locale_charset_save(at) == 0) {
            state->charset_choice = at;
            tg_locale_format(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_CHARSET_NEXT_START),
                             at < 0 ? TG_STR(MSG_SETV_AUTOMATIC)
                                    : tg_charset_name(at));
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_COULD_NOT_SAVE_CHARSET));
        }
        return 0;
    case TG_GUI_SET_UPDATES:
        /* Kept by the session, with what it knows of the channel. */
        state->update_check = !state->update_check;
        tg_gui_session_update_set_enabled(state->update_check);
        tg_gui_update_next = (time_t)0;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           state->update_check
                               ? TG_STR(MSG_ST_UPDATES_A_LOOK_ONCE_A)
                               : TG_STR(MSG_ST_UPDATES_NOT_LOOKED_FOR));
        return 0;
    case TG_GUI_SET_UPDATE_AUTO:
        state->update_auto = !state->update_auto;
        tg_gui_session_update_set_auto(state->update_auto);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           state->update_auto
                               ? TG_STR(MSG_ST_UPDATES_INSTALL_BY_THEMSELVES)
                               : TG_STR(MSG_ST_UPDATES_ARE_OFFERED_FIRST));
        return 0;
    case TG_GUI_SET_STICKERS: {
        /* Read when a chat's messages are: the stickers already on screen
           stay as they are until their chat is opened again. */
        int offer = 0;

        tg_gui_set_stickers(state, tg_gui_stickers_pressed(state));
        if (state->stickers) {
            /* Asked again, not remembered: a datatype installed from
               outside since the last answer (Aminet, Easy2Install, its
               Install script) is seen without restarting. */
            tg_image_dt_forget_webp();
            state->sticker_can = tg_image_dt_reads_webp();
            /* no datatype: this program's own is offered, where it can be */
            offer = !state->sticker_can && tg_gui_window_webp_offer_ready();
        }
        tg_mtproto_set_sticker_stills(state->stickers && state->sticker_can);
        (void)mkdir("data", 0777);
        tg_gui_window_copy(
            state->status, sizeof(state->status),
            tg_gui_emoji_preferences_save_choice(
                    TG_GUI_STICKERS_FILE, state->stickers,
                    state->stickers_explicit) != 0
                ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_STICKER)
                : !state->stickers ? TG_STR(MSG_ST_STICKERS_SHOWN_AS_THEIR_EMOJI)
                : state->sticker_can
                      ? TG_STR(MSG_ST_STICKERS_PICTURES_FROM_THE_NEXT)
                : tg_image_dt_truecolor()
                      ? TG_STR(MSG_ST_NO_WEBP_DATATYPE_HERE_STICKERS)
                      : TG_STR(MSG_ST_STICKER_PICTURES_NEED_PICTURE_DATATYPE));
        return offer ? (APTR)TG_MENU_WEBP_DT : 0;
    }
    case TG_GUI_SET_MARKDOWN:
        /* Read by the session when a message leaves. */
        state->markdown = !state->markdown;
        (void)mkdir("data", 0777);
        tg_gui_window_copy(
            state->status, sizeof(state->status),
            tg_gui_emoji_preferences_save(TG_GUI_MARKDOWN_FILE,
                                          state->markdown) != 0
                ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_MARKDOWN)
                : state->markdown ? TG_STR(MSG_ST_MARKDOWN_BOLD_IS_SENT_AS)
                                  : TG_STR(MSG_ST_MARKDOWN_SENT_AS_TYPED));
        return 0;
    case TG_GUI_SET_TYPING:
        /* Read by the poll while the user writes. */
        state->typing_send = !state->typing_send;
        (void)mkdir("data", 0777);
        tg_gui_window_copy(
            state->status, sizeof(state->status),
            tg_gui_emoji_preferences_save(TG_GUI_TYPING_FILE,
                                          state->typing_send) != 0
                ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_TYPING)
                : state->typing_send ? TG_STR(MSG_ST_TYPING_SHOWN)
                                     : TG_STR(MSG_ST_TYPING_NOT_SHOWN));
        return 0;
    case TG_GUI_SET_PREVIEWS:
        /* The session keeps the lines, or forgets them and their file. */
        state->list_previews = !state->list_previews;
        tg_gui_session_set_previews(state->list_previews);
        (void)mkdir("data", 0777);
        tg_gui_window_copy(
            state->status, sizeof(state->status),
            tg_gui_emoji_preferences_save(TG_GUI_PREVIEWS_FILE,
                                          state->list_previews) != 0
                ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_PREVIEWS)
                : state->list_previews ? TG_STR(MSG_ST_PREVIEWS_SHOWN)
                                       : TG_STR(MSG_ST_PREVIEWS_HIDDEN));
        return 0;
    case TG_GUI_SET_AREXX_PORT:
    case TG_GUI_SET_AREXX_SEND:
        /* The two ARexx switches never had a menu item: set here. The
           port opens or closes at once. */
        if (id == TG_GUI_SET_AREXX_PORT) {
            state->arexx_port = !state->arexx_port;
            if (state->arexx_port) {
                tg_gui_rexx_open();
            } else {
                tg_gui_rexx_close();
            }
        } else {
            state->arexx_send = !state->arexx_send;
        }
        (void)mkdir("data", 0777);
        tg_gui_window_copy(
            state->status, sizeof(state->status),
            tg_gui_arexx_preferences_save(TG_GUI_AREXX_FILE,
                                          state->arexx_port,
                                          state->arexx_send) != 0
                ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_AREXX)
                : id == TG_GUI_SET_AREXX_PORT
                      ? (state->arexx_port ? TG_STR(MSG_ST_AREXX_PORT_AMIGRAM_OPEN)
                                           : TG_STR(MSG_ST_AREXX_PORT_CLOSED))
                      : (state->arexx_send
                             ? TG_STR(MSG_ST_AREXX_SCRIPTS_MAY_SEND_MESSAGES)
                             : TG_STR(MSG_ST_AREXX_SCRIPTS_CANNOT_SEND_MESSAGES)));
        return 0;
    default:
        return 0;
    }
}

static int tg_gui_run_window_once(tg_gui_state *state)
{
    tg_gui_amiga_ctx ctx;
    tg_gui_photo_viewer viewer;
    tg_gui_notify_ui notify_ui;
    tg_gui_photo_save_job photo_save;
    tg_gui_backend backend;
    int init_w;
    int init_h;
    int init_x;
    int init_y;
    int init_own;
    int want_own; /* own-screen preference, toggled live by the menu */
    struct Screen *own_scr;
    struct TagItem tags[24];
    struct ColorMap *cmap;
    struct TextFont *font;
    APTR vi;
    struct Menu *menu;
    unsigned long mem_before;
    unsigned long mem_after;
    unsigned long footprint;
    int i;
    int done;
    struct MsgPort *timer_port = 0; /* live-reception heartbeat (timer.device) */
    tg_gui_timereq *timer_req = 0;
    int timer_ok = 0;
    int timer_pending = 0;
    int timer_fast = 0;
    int caret_ticks;
    int closed_asked = 0; /* the session-closed requester came once */
    time_t xfer_mark;          /* rate window start (transfer progress) */
    unsigned long xfer_bytes;  /* bytes at xfer_mark */
    unsigned long xfer_kbs;    /* last computed KB/s, 0 = not yet known */
    int older_exhausted;   /* load-older confirmed the chat start; re-armed off-top / on open */
    int older_cooldown;    /* wakes to wait before another load-older (slow-link breather) */
    int prev_selected;     /* last selected_chat: a change means a (re)opened chat -> re-arm */
    /* Double-click reply: a plain click selects/highlights a bubble; a second
       click on the SAME bubble within the system double-click interval opens
       the reply. dbl_last_id is the previous click's target MESSAGE ID (not a
       row index -- indexes are reused when the chat changes) plus its press
       time; dbl_press_* carries this click's press time from SELECTDOWN to the
       SELECTUP where the gesture is decided. */
    unsigned long dbl_last_secs = 0;
    unsigned long dbl_last_micros = 0;
    unsigned long dbl_last_id = 0;
    unsigned long dbl_press_secs = 0;
    unsigned long dbl_press_micros = 0;
    /* When a click on a SEARCH RESULT opens a chat, the sidebar is replaced
       by the real list underneath: the second click of a natural double
       click then lands on a different row and opens the chat below it (a
       tester hit this every time on OS4). These carry the opening click's
       time so the very next click on the sidebar can be ignored if it falls
       within the system double-click interval. */
    unsigned long picked_secs = 0;
    unsigned long picked_micros = 0;
    unsigned long watch_seconds;
    unsigned long watch_boot_seconds;
    unsigned long watch_boot_grace;
    time_t session_boot;
    time_t last_session_poll;
    time_t last_receive_drain;
    time_t last_key_time;
    int paint_deferred;          /* a network repaint waits for a typing pause */
    unsigned long full_paint_ms; /* how long the last such repaint took */
    int avatars_unpainted;       /* built in the background, not shown yet */
    time_t last_input_time;      /* last real window event (not a tick) */
    time_t last_avatar_prefetch; /* last list-avatar download (quiet turns) */
    unsigned long last_avatar_ms; /* how long it took, 0 = none yet */
    int last_avatar_none; /* the last look found nothing to fetch */
    ULONG wbn_mask;              /* Workbench reset warnings, 0 = none */
    struct Message *wbn_close;   /* a close warning answered after CloseWindow */
    int resize_pending;
    int resize_settle_ticks;
    int photo_defer_ticks;
    int photo_stall_reason;
    int photo_fast_wake;
    tg_gui_photo_pace photo_decode_pace;
    tg_gui_photo_pace photo_cache_pace;
    tg_gui_photo_pace photo_replay_pace;

    if (state == 0) {
        return 2;
    }

    if (!tg_gui_amiga_open_core_libs()) {
        puts("gui window: cannot open core GUI libraries");
        return 2;
    }

    memset(&ctx, 0, sizeof(ctx));
    ctx.state = state;
    memset(&viewer, 0, sizeof(viewer));
    memset(&notify_ui, 0, sizeof(notify_ui));
    memset(&photo_save, 0, sizeof(photo_save));
    ctx.photo_dither = state->photo_dither;
    own_scr = 0;
    tg_gui_window_load_geom(&init_w, &init_h, &init_x, &init_y, &init_own);
    want_own = init_own;
    /* Own-screen mode (opt-in " own" token in telegram-gui-win.txt): a PRIVATE
       screen cloned from Workbench (SA_LikeWorkbench, V39 on every lane). The
       testers' "move to another page" gadget is MUI-only, so an app screen is
       the one way to give them a dedicated page. Key tags: SA_SharePens=TRUE
       (without it a paletted OS3 clone holds pens exclusive and every
       ObtainBestPen fails), SA_Pens={~0} (full new-look with the user's pen
       preferences), SA_Behind (the screen surfaces only after the first locked
       paint -- same anti-race discipline as WA_Activate=FALSE). Any open
       failure (no chip RAM on a stock A1200, unknown mode...) falls back to
       the normal Workbench-window path -- never a hard failure. */
    if (init_own) {
        ULONG oserr = 0;
        static UWORD own_pens[] = { (UWORD)~0 };
        struct TagItem stags[9];
        int s = 0;

        stags[s].ti_Tag = SA_LikeWorkbench;
        stags[s++].ti_Data = TRUE;
        stags[s].ti_Tag = SA_Title;
        stags[s++].ti_Data = TG_GUI_TAG(TG_APP_TITLE);
        stags[s].ti_Tag = SA_Pens;
        stags[s++].ti_Data = TG_GUI_TAG(own_pens);
        stags[s].ti_Tag = SA_SharePens;
        stags[s++].ti_Data = TRUE;
        stags[s].ti_Tag = SA_SysFont;
        stags[s++].ti_Data = 1;
        stags[s].ti_Tag = SA_ShowTitle;
        stags[s++].ti_Data = TRUE;
        stags[s].ti_Tag = SA_Behind;
        stags[s++].ti_Data = TRUE;
        stags[s].ti_Tag = SA_ErrorCode;
        stags[s++].ti_Data = TG_GUI_TAG(&oserr);
        stags[s].ti_Tag = TAG_END;
        stags[s++].ti_Data = 0;
        own_scr = OpenScreenTagList(0, stags);
        if (own_scr == 0) {
            printf("gui window: own screen failed (err %lu) - using default\n",
                   (unsigned long)oserr);
        } else {
            /* The saved geometry may exceed the clone (the Workbench mode may
               have shrunk since the save): clamp so the window open cannot
               fail for a stale size. */
            if (init_w > (int)own_scr->Width - 8) {
                init_w = (int)own_scr->Width - 8;
            }
            if (init_h > (int)own_scr->Height - 32) {
                init_h = (int)own_scr->Height - 32;
            }
        }
    }
    i = 0;
    /* Saved position first (when any): if this exact spot no longer fits the
       screen, OpenWindowTagList FAILS -- the open call below retries once with
       these two tags neutralised, falling back to Intuition's own placement. */
    if (init_x >= 0 && init_y >= 0) {
        tags[i].ti_Tag = WA_Left;
        tags[i++].ti_Data = (ULONG)init_x;
        tags[i].ti_Tag = WA_Top;
        tags[i++].ti_Data = (ULONG)init_y;
    }
    tags[i].ti_Tag = WA_Title;
    tags[i++].ti_Data = TG_GUI_TAG(TG_APP_TITLE);
    tags[i].ti_Tag = WA_InnerWidth;
    tags[i++].ti_Data = (ULONG)init_w;
    tags[i].ti_Tag = WA_InnerHeight;
    tags[i++].ti_Data = (ULONG)init_h;
    tags[i].ti_Tag = WA_DragBar;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_DepthGadget;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_CloseGadget;
    tags[i++].ti_Data = TRUE;
#if defined(__amigaos4__)
    /* OS4 titlebar iconify gadget (like OWB's): a click sends IDCMP_CLOSEWINDOW
       with Code == 1, which we route to the same AppIcon park as the menu. */
    tags[i].ti_Tag = WA_IconifyGadget;
    tags[i++].ti_Data = TRUE;
#endif
    tags[i].ti_Tag = WA_SizeGadget;
    tags[i++].ti_Data = TRUE;
    /* Open INACTIVE: activation is what makes the input.device/intuition task
       build this window's layer/ClipRect list, and an immediate paint that races
       that build is what freezes MorphOS inside layers3d. We paint the first
       frame under LockLayerRom() and only then ActivateWindow() (see below). */
    tags[i].ti_Tag = WA_Activate;
    tags[i++].ti_Data = FALSE;
    tags[i].ti_Tag = WA_SmartRefresh;
    tags[i++].ti_Data = TRUE;
    /* New-look menus (white, system pens): without this tag the menubar
       renders in the 1.x old look, white-on-black (a 0.0.7 field report). */
    tags[i].ti_Tag = WA_NewLookMenus;
    tags[i++].ti_Data = TRUE;
    tags[i].ti_Tag = WA_MinWidth;
    tags[i++].ti_Data = 320;
    tags[i].ti_Tag = WA_MinHeight;
    tags[i++].ti_Data = 200;
    tags[i].ti_Tag = WA_MaxWidth;
    tags[i++].ti_Data = 0xffff;
    tags[i].ti_Tag = WA_MaxHeight;
    tags[i++].ti_Data = 0xffff;
    tags[i].ti_Tag = WA_IDCMP;
    tags[i++].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY | IDCMP_RAWKEY |
                        IDCMP_NEWSIZE | IDCMP_REFRESHWINDOW | IDCMP_INTUITICKS |
                        IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_MENUPICK
                        /* NO IDCMP_MENUVERIFY, ever: input.device blocks the
                           WHOLE SYSTEM until the verify is replied, and this
                           task can be tens of seconds deep in a network poll
                           (heavy channels) -- a right-click then froze all of
                           OS3. The context menu uses a dynamic WFLG_RMBTRAP
                           instead (see the MOUSEMOVE handler). */
#if defined(__amigaos4__)
                        /* OS4: the wheel arrives as IDCMP_EXTENDEDMOUSE -- the only
                           form QEMU's emulated mouse emits. Real hardware and the
                           other platforms also send the NewMouse RAWKEY 0x7A/0x7B. */
                        | IDCMP_EXTENDEDMOUSE
#endif
                        ;
    /* MOUSEMOVE is only delivered with REPORTMOUSE (or a follow-mouse gadget),
       so the scrollbar knob-drag needs this. The handler ignores moves unless a
       knob is grabbed, so the extra reports cost nothing when idle. */
    tags[i].ti_Tag = WA_ReportMouse;
    tags[i++].ti_Data = TRUE;
    if (own_scr != 0) {
        /* OWNER window on our private screen (WA_CustomScreen, not a visitor):
           CloseScreen at teardown stays deterministically under our control. */
        tags[i].ti_Tag = WA_CustomScreen;
        tags[i++].ti_Data = TG_GUI_TAG(own_scr);
    }
    tags[i].ti_Tag = TAG_END;
    tags[i++].ti_Data = 0;

    /* Sample free memory now -- after the libraries are open -- so the
       footprint delta isolates the window, RastPort and pens, not the resident
       cost of opening intuition/graphics. */
    mem_before = (unsigned long)AvailMem(MEMF_ANY);

    ctx.window = OpenWindowTagList(0, tags);
    if (ctx.window == 0 && init_x >= 0 && init_y >= 0) {
        /* The remembered position no longer fits (smaller screen/mode since the
           save). Neutralise WA_Left/WA_Top -- they are tags[0]/tags[1] when a
           position was loaded -- and let Intuition place the window instead. */
        tags[0].ti_Tag = TAG_IGNORE;
        tags[1].ti_Tag = TAG_IGNORE;
        ctx.window = OpenWindowTagList(0, tags);
    }
    if (ctx.window == 0 && own_scr != 0) {
        /* Still no window on the own screen: give the screen up and retry on
           the default public screen (the WA_CustomScreen pair is the one right
           before TAG_END). Degraded > dead. */
        tags[i - 2].ti_Tag = TAG_IGNORE;
        CloseScreen(own_scr);
        own_scr = 0;
        ctx.window = OpenWindowTagList(0, tags);
    }
    if (ctx.window == 0) {
        puts("gui window: cannot open window");
        tg_gui_amiga_close_core_libs();
        return 2;
    }

    ctx.rport = ctx.window->RPort;
    {
        unsigned long mode = 0UL;

        state->pixel_ratio10 = tg_qr_screen_ratio(ctx.window->WScreen, &mode);
        if (tg_gui_log_is_enabled()) {
            char line[64];

            sprintf(line, "window: mode %08lx, pixel ratio %d/10", mode,
                    state->pixel_ratio10);
            tg_gui_log(line);
        }
    }
    tg_gui_window_resolve_graphics_defaults(state, ctx.window);
    tg_gui_session_set_avatars(state->avatars_enabled);
    if (own_scr != 0 && own_scr->RastPort.Font != 0) {
        /* SA_SysFont sets the SCREEN font, but a window RastPort still comes up
           with the fixed-width DefaultFont (autodoc caveat) -- adopt the screen
           font so text metrics match the Workbench-window mode exactly. */
        SetFont(ctx.rport, own_scr->RastPort.Font);
    }
    font = ctx.rport->Font;
    ctx.line_h = tg_gui_font_line_height(state,
                                         font != 0 ? (int)font->tf_YSize : 8);
    ctx.bitmap_text_compat = tg_gui_amiga_afa_text_compat();
    if (ctx.bitmap_text_compat) {
        tg_gui_log("window: AfA bitmap-text compatibility active");
    }
    cmap = ctx.window->WScreen->ViewPort.ColorMap;
    tg_gui_amiga_obtain_pens(&ctx, cmap);
    /* With too few colours the row tint can share the background's pen; the
       sidebar then frames the arrow focus, which is a tint alone elsewhere. */
    state->focus_tint_unseen =
        ctx.pens[TG_GUI_PEN_SELECT] == ctx.pens[TG_GUI_PEN_WINDOW];
    tg_gui_av_reset();          /* pens are per-screen: drop stale avatar pens */
    tg_gui_av_cmap = cmap;      /* arms the real-avatar path */
    {
        /* Avatar pen profile from THIS screen's depth: truecolor RTG affords
           the rich budget even on m68k (Vampire); paletted stays lean. */
        ULONG av_depth = GetBitMapAttr(ctx.window->WScreen->RastPort.BitMap,
                                       BMA_DEPTH);

        tg_gui_av_rich = av_depth > 8UL;
        tg_gui_av_depth = (int)av_depth;
        tg_gui_av_pool_cap = tg_gui_av_rich ? TG_GUI_AV_POOL_MAX : 48;
        tg_gui_av_share_d = tg_gui_av_rich ? 48L : 192L;
        ctx.photo_truecolor =
            tg_gui_av_rich && tg_gui_amiga_open_cybergraphics();
        if (ctx.photo_truecolor) {
            tg_gui_log("window: RGB888 inline-photo replay active");
        }
    }
    tg_gui_amiga_measure_geometry(&ctx);
    tg_gui_amiga_buffer_alloc(&ctx); /* off-screen double-buffer (flicker-free) */
    /* 0.0.8 punto 1e: an icon dropped on the window uploads the file to the
       open chat. Best-effort: a failed arm just means no drag-and-drop. */
    tg_gui_log(tg_platform_gui_drop_arm(ctx.window) == 0
                   ? "window: drag-and-drop armed"
                   : "window: drag-and-drop NOT armed");

    /* Right-button menu via GadTools (optional: a missing gadtools.library or a
       layout failure just leaves the window menu-less). */
    vi = 0;
    menu = 0;
    if (GadToolsBase != 0) {
        vi = GetVisualInfoA(ctx.window->WScreen, 0);
        if (vi != 0) {
            /* GTMN_NewLookMenus matches WA_NewLookMenus above: both are
               needed or the items keep the old black look on OS3. */
            struct TagItem lmtags[2];

            lmtags[0].ti_Tag = GTMN_NewLookMenus;
            lmtags[0].ti_Data = TRUE;
            lmtags[1].ti_Tag = TAG_DONE;
            lmtags[1].ti_Data = 0;
            tg_gui_window_localize_menu();
            menu = CreateMenusA(tg_gui_newmenu, 0);
            if (menu != 0 && LayoutMenusA(menu, vi, lmtags)) {
                /* The settings panel shows the own-screen mode too, and it
                   may be open across the reopen that the switch causes. */
                state->settings_own_screen = want_own;
                /* Reflect the current own-screen mode in the toggle's tick. */
                if (want_own) {
                    struct MenuItem *it2 = tg_gui_menu_find_userdata(
                        menu, (APTR)TG_MENU_OWNSCREEN);

                    if (it2 != 0) {
                        it2->Flags |= CHECKED;
                    }
                }
                if (state->inline_photos) {
                    struct MenuItem *it2 = tg_gui_menu_find_userdata(
                        menu, (APTR)TG_MENU_INLINEPHOTOS);

                    if (it2 != 0) {
                        it2->Flags |= CHECKED;
                    }
                }
                if (state->photo_full_size) {
                    struct MenuItem *it2 = tg_gui_menu_find_userdata(
                        menu, (APTR)TG_MENU_FULLPHOTOS);

                    if (it2 != 0) {
                        it2->Flags |= CHECKED;
                    }
                }
                if (state->avatars_enabled) {
                    struct MenuItem *it2 = tg_gui_menu_find_userdata(
                        menu, (APTR)TG_MENU_AVATARS);

                    if (it2 != 0) {
                        it2->Flags |= CHECKED;
                    }
                }
                tg_gui_menu_set_photo_dither(menu, state->photo_dither);
                tg_gui_menu_set_notify(menu, state->notify_mode,
                                       state->notify_beep);
                tg_gui_menu_set_emoji(menu, state->emoji_enabled);
                tg_gui_menu_set_emoticons(menu, state->emoticon_replace,
                                          state->emoji_enabled);
                tg_gui_menu_set_photo_cache_limit(
                    menu, state->photo_cache_limit_mb);
                SetMenuStrip(ctx.window, menu);
            }
        }
    }

    tg_gui_log("window: setup done");
    backend.context = &ctx;
    backend.width = tg_gui_amiga_width;
    backend.height = tg_gui_amiga_height;
    backend.line_height = tg_gui_amiga_line_height;
    backend.font_ascent = tg_gui_amiga_font_ascent;
    backend.font_height = tg_gui_amiga_font_height;
    backend.text_width = tg_gui_amiga_text_width;
    backend.fill_rect = tg_gui_amiga_fill_rect;
    backend.avatar_fill = tg_gui_amiga_avatar_fill;
    backend.avatar_image = tg_gui_amiga_avatar_image;
    backend.glyph_image = tg_gui_amiga_glyph_image;
    backend.photo_image = tg_gui_amiga_photo_image;
    backend.draw_text = tg_gui_amiga_draw_text;
    backend.set_style = tg_gui_amiga_set_style;
    backend.fill_pill = tg_gui_amiga_fill_pill;
    backend.popup_area = tg_gui_amiga_popup_area;
    backend.round_bg = TG_GUI_PEN_WINDOW;

    mem_after = (unsigned long)AvailMem(MEMF_ANY);
    footprint = (mem_before > mem_after) ? (mem_before - mem_after) : 0UL;

    /* Paint the initial content ONCE, under the layer lock. The window was opened
       INACTIVE (WA_Activate=FALSE) precisely so this first paint does not race the
       input.device/intuition task that builds the layer/ClipRect list at
       activation: a former 60x "benchmark" burst here mutated the same cliprect
       chain that the input task was building, which then walked a corrupted node
       and wrote through it inside layers3d, freezing the whole machine (DSI store
       to protected memory -- the "lists a few chats then the system freezes"
       report). OpenWindowTagList only guarantees a non-NULL Window; it does NOT
       guarantee when the layer is safe to draw, so tg_gui_window_paint() takes
       LockLayerRom() -- the one layers primitive sanctioned for Intuition windows,
       which blocks Intuition's window machinery from touching this layer while we
       render -- around every direct paint. We activate the window only AFTER this
       first locked paint settles (ActivateWindow must NOT be called while a layer
       is locked, so it goes here, after the wrapper has unlocked). Later repaints
       are IDCMP-driven and the IDCMP_REFRESHWINDOW path is bracketed by
       BeginRefresh/EndRefresh, which carries its own layer lock. */
    /* On a paletted screen the emoji claim their pens before anything else
       can: the avatars and photos that follow share what is left. */
    if (state->emoji_enabled && !tg_gui_av_rich) {
        tg_gui_amiga_emoji_pens();
    }
    tg_gui_window_fresh_state(state);
    tg_gui_window_paint(state, &backend);
    tg_gui_log("window: first paint done");
    if (own_scr != 0) {
        /* The screen opened BEHIND (SA_Behind) so nobody saw the pre-paint
           window; surface it only now that the first locked paint settled --
           and never while a layer lock is held. */
        ScreenToFront(own_scr);
    }
    tg_gui_log("window: activating");
    ActivateWindow(ctx.window);
    /* The font name belongs in this line: the window draws with whatever the
       screen hands it, and which face that is decides what a name written in
       Polish or Czech can even look like. Reading it from a log beats guessing
       from a screenshot. */
    {
        const char *font_name = "?";

        if (ctx.rport != 0 && ctx.rport->Font != 0 &&
            ctx.rport->Font->tf_Message.mn_Node.ln_Name != 0) {
            font_name = (const char *)ctx.rport->Font->tf_Message.mn_Node.ln_Name;
        }
        printf("gui window: open %dx%d, font %s %dpx, %lu pens; window "
               "footprint ~%lu KB\n",
               ctx.inner_w, ctx.inner_h, font_name, ctx.line_h,
               (unsigned long)(TG_GUI_PEN_NAME_BASE + TG_GUI_AVATAR_COLORS),
               footprint / 1024UL);
    }
    fflush(stdout);

    puts("gui window: close gadget, Amiga+Q or Ctrl-C to quit.");
    fflush(stdout);
    tg_gui_log("window: opened");
#if defined(TG_DIAG_FREEZE)
    tg_gui_diag_system();
    tg_gui_diag_screen("window", ctx.window->WScreen, own_scr != 0);
    tg_gui_diag_window_line("main", ctx.window);
    tg_gui_diag_sig_window = ctx.window->UserPort != 0
                                 ? (int)ctx.window->UserPort->mp_SigBit
                                 : -1;
#endif

    /* From here a stalled network wait gives way to a close or a Workbench
       reset warning (tg_gui_window_break_check), the first connect included. */
    tg_gui_break_window = ctx.window;
    tg_net_set_break_check(tg_gui_window_break_check);

    /* The live client connects only now, behind a window that already shows
       the cached chats and "Connecting to Telegram...": before, a slow link
       or a slow machine left the screen empty for minutes, which from
       Workbench looked like a program that does not start. The task runs
       once; a window reopened from its AppIcon does not connect again. */
    if (tg_gui_startup_task != 0) {
        int (*task)(tg_gui_state *s) = tg_gui_startup_task;

        tg_gui_startup_task = 0;
        tg_gui_startup_state = state;
        tg_gui_startup_backend = &backend;
        tg_gui_log("window: startup task begin");
        (void)task(state);
        tg_gui_log("window: startup task end");
        tg_gui_startup_state = 0;
        tg_gui_startup_backend = 0;
        tg_gui_window_paint(state, &backend);
    }
    /* Back from the AppIcon, or from a click on a pop-up while parked: the
       window opens on the chat with the news. */
    if (state->notify_open_pending) {
        state->notify_open_pending = 0;
        tg_gui_window_notify_open(state, &backend, state->notify_open_hi,
                                  state->notify_open_lo);
    }

    /* When a live session is attached (--gui-live), IDCMP_INTUITICKS (~10/s
       while the window is active) drives the network poll: throttle the actual
       tick to the per-platform watch interval so a slow link is not hammered
       (MorphOS especially), and coalesce into a single repaint per wake-up. The
       tick is a no-op when no session is open (demo/--gui-chats). */
#if defined(__MORPHOS__) || defined(__MORPHOS)
    /* ADAPTIVE RAMP on MorphOS: slow for the first WATCH_BOOT_GRACE seconds after
       the window opens, then faster steady-state. The 2026-06-20 boot freeze at a
       flat 1s was the PPC STACK OVERFLOW (Background CLI hit 32756/32756 bytes of
       the libnix default ~32KB task stack) -- now CURED by `__stack = 1MB` in
       platforms/morphos/tg_platform_morphos.c. With the stack fixed, the only
       remaining caution is the startup network burst (session open = DH + first
       connect + push-backlog drain): keep the FIRST few seconds at the proven 6s
       so that settles undisturbed, then drop to 3s steady-state -- halving the
       reception latency (the poll interval IS the latency for the open chat) while
       staying boot-safe. The per-tick getDifference is throttled to a backstop;
       pushes carry the live cross-chat stream. */
    watch_seconds = 3UL;
    watch_boot_seconds = 6UL;
    watch_boot_grace = 12UL;
#else
    watch_seconds = 2UL;
    watch_boot_seconds = 2UL;
    watch_boot_grace = 0UL;
#endif
    session_boot = time(0);
    last_session_poll = time(0);
    last_receive_drain = time(0);
    last_key_time = time(0);
    paint_deferred = 0;
    full_paint_ms = 0UL;
    avatars_unpainted = 0;
    last_input_time = time(0);
    last_avatar_prefetch = last_input_time;
    last_avatar_ms = 0UL;
    last_avatar_none = 0;
    done = 0;
    if (tg_gui_start_iconified) {
        /* Asked once, of the first window: the one that comes back from
           the AppIcon stays. */
        tg_gui_start_iconified = 0;
        if (tg_gui_may_start_iconified(state->mode,
                                       tg_gui_session_is_open())) {
            tg_gui_log("window: starting iconified");
            done = 2;
        }
    }
    caret_ticks = 0;
    xfer_mark = (time_t)0;
    xfer_bytes = 0UL;
    xfer_kbs = 0UL;
    older_exhausted = 0;
    older_cooldown = 0;
    prev_selected = state->selected_chat;
    resize_pending = 0;
    resize_settle_ticks = 0;
    photo_defer_ticks = 0;
    photo_stall_reason = TG_GUI_PHOTO_STALL_NONE;
    photo_fast_wake = 0;
    tg_gui_photo_pace_init(&photo_decode_pace,
                           TG_GUI_PHOTO_WORK_MIN,
                           TG_GUI_PHOTO_WORK_INITIAL,
                           TG_GUI_PHOTO_WORK_MAX,
                           TG_GUI_PHOTO_PACE_TARGET_MS);
    tg_gui_photo_pace_init(&photo_cache_pace,
                           TG_GUI_PHOTO_CACHE_MIN,
                           TG_GUI_PHOTO_CACHE_INITIAL,
                           TG_GUI_PHOTO_CACHE_MAX,
                           TG_GUI_PHOTO_PACE_TARGET_MS);
    tg_gui_photo_pace_init(&photo_replay_pace,
                           TG_GUI_PHOTO_WORK_MIN,
                           TG_GUI_PHOTO_WORK_INITIAL,
                           TG_GUI_PHOTO_WORK_MAX,
                           TG_GUI_PHOTO_PACE_TARGET_MS);
    /* Live-reception heartbeat. INTUITICKS are delivered ONLY to the ACTIVE
       window, so with the window deactivated the loop slept in Wait() and the
       network poll never ran -- incoming messages stalled until the user came
       back and clicked around (A4000/Roadshow report). A timer.device VBLANK
       request on the same Wait() wakes the loop every TG_GUI_HEARTBEAT_SECS
       regardless of activation; the poll keeps its own cadence/composing
       guards, so an ACTIVE window behaves exactly as before. If any setup step
       fails we simply keep the old active-only behavior. */
    timer_port = CreateMsgPort();
    if (timer_port != 0) {
        timer_req = (tg_gui_timereq *)CreateIORequest(timer_port,
                                                      sizeof(tg_gui_timereq));
    }
    if (timer_req != 0 &&
        OpenDevice((CONST_STRPTR)"timer.device", UNIT_VBLANK,
                   (struct IORequest *)timer_req, 0) == 0) {
        timer_ok = 1;
#if defined(TG_DIAG_FREEZE)
        tg_gui_diag_sig_timer = (int)timer_port->mp_SigBit;
#endif
        tg_gui_timer_arm(timer_req, 0);
        timer_pending = 1;
    }
    state->today = tg_gui_session_display_now() / TG_GUI_DAY_SECONDS + 1UL;
    wbn_mask = tg_gui_wbn_begin();
    wbn_close = 0;
    /* News that came before the window opened are in the title already;
       only what arrives from here on beeps. */
    notify_ui.seen_seq = state->notify_seq;
    while (!done) {
        struct IntuiMessage *msg;
        int session_dirty;
        int header_dirty;   /* only the chat header's typing line changed */
        int scroll_dirty;
        int want_older;     /* a transcript scroll-up reached the top this wake */
        int reveal_older;   /* a fits-window load happened: scroll to show it */
        int photo_tick;
        int interactive_event;
        int photo_resume_turn;
        int photo_background_turn;
        int viewer_dirty;
        int viewer_save_requested;
        int tick_polled; /* the session was looked at in this turn */
        ULONG wake_signals;

        session_dirty = 0;
        header_dirty = 0;
        scroll_dirty = 0;
        want_older = 0;
        reveal_older = 0;
        photo_tick = 0;
        interactive_event = 0;
        photo_resume_turn = 0;
        photo_background_turn = 0;
        viewer_dirty = 0;
        viewer_save_requested = 0;
        tick_polled = 0;
        wake_signals = 0UL;
#if defined(TG_DIAG_FREEZE)
        tg_gui_diag_turn(ctx.window);
#endif
        if (older_cooldown > 0) {
            older_cooldown -= 1;
        }
        /* 0.0.95: a first contact with a datacenter that open_chat left for
           the window (the open chat's avatar lives there, and the key
           exchange takes about a minute on a 14 MHz 68030). Everything up
           to here is on screen, so say what is coming and run it; it
           blocks like the login does, and the avatar shows once it is
           through. */
        TG_GUI_PHASE("deferred contact?");
        if (tg_gui_session_deferred_contact() != 0UL) {
            char contact_saved[sizeof(state->status)];

            memcpy(contact_saved, state->status, sizeof(contact_saved));
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_SETTING_UP_PICTURES_ONCE_MAY));
            tg_gui_window_paint_status(state, &backend);
            tg_gui_session_run_deferred_contact(stdout);
            memcpy(state->status, contact_saved, sizeof(contact_saved));
            tg_gui_window_paint(state, &backend); /* the avatar, if it came */
        }
        {
            ULONG wait_mask = (1UL << ctx.window->UserPort->mp_SigBit) |
                              SIGBREAKF_CTRL_C;

            if (timer_ok) {
                wait_mask |= 1UL << timer_port->mp_SigBit;
            }
            if (viewer.ctx.window != 0 &&
                viewer.ctx.window->UserPort != 0) {
                wait_mask |= 1UL << viewer.ctx.window->UserPort->mp_SigBit;
            }
            wait_mask |= tg_gui_popup_sigmask(&notify_ui.popup);
            wait_mask |= (ULONG)tg_platform_gui_drop_sigmask();
            wait_mask |= wbn_mask;
            wait_mask |= tg_gui_rexx_sigmask();
            /* 0.0.8 1b: while a transfer is active the loop must not sleep --
               each turn drains events, then pumps ONE chunk/part below. The
               network RPC inside the step paces the loop, so this is not a
               busy spin. */
            if (!tg_gui_session_transfer_busy()) {
                TG_GUI_PHASE("wait");
                wake_signals = Wait(wait_mask);
                TG_GUI_PHASE("woke");
            }
            /* INTUITICKS stop when a window is inactive. The existing VBLANK
               heartbeat must schedule photo work too, not only message polls. */
            if (timer_ok &&
                (wake_signals & (1UL << timer_port->mp_SigBit)) != 0UL) {
                photo_tick = 1;
            }
        }
        TG_GUI_PHASE("arexx");
        /* ARexx commands, the window open. */
        {
            struct Message *rxm;
            static char rx_arg[TG_GUI_REXX_ARG_MAX];
            int rx_code;

            while (!done && (rxm = tg_gui_rexx_get(&rx_code, rx_arg,
                                                   sizeof(rx_arg))) != 0) {
                long rx_rc = 0L;
                int rx_sent = 0;

#if defined(TG_DIAG_FREEZE)
                if (rx_code == TG_GUI_DIAG_REXX_STALL) {
                    tg_gui_rexx_reply(rxm, 0L); /* rx goes back at once */
                    tg_gui_diag_stall(rx_arg, ctx.window);
                    continue;
                }
                if (rx_code == TG_GUI_DIAG_REXX_POPUP) {
                    tg_gui_rexx_reply(rxm, 0L);
                    tg_gui_log("diag: test pop-up");
                    tg_gui_popup_show(&notify_ui.popup, state,
                                      own_scr != 0 ? 0 : ctx.window->WScreen);
                    continue;
                }
                if (rx_code == TG_GUI_DIAG_REXX_CHIME) {
                    tg_gui_rexx_reply(rxm, 0L);
                    tg_gui_log("diag: test chime");
                    tg_gui_notify_sound("");
                    continue;
                }
#endif
                if (tg_gui_rexx_common(state, rxm, rx_code, rx_arg,
                                       &rx_sent)) {
                    if (rx_sent) {
                        tg_gui_window_paint(state, &backend);
                    }
                    continue;
                }
                if (rx_code == TG_GUI_REXX_SHOW) {
                    ScreenToFront(ctx.window->WScreen);
                    WindowToFront(ctx.window);
                    ActivateWindow(ctx.window);
                } else if (rx_code == TG_GUI_REXX_HIDE) {
                    tg_gui_log("arexx: hide");
                    done = 2; /* park on the AppIcon, as the menu item */
                } else if (rx_code == TG_GUI_REXX_QUIT) {
                    tg_gui_log("arexx: quit");
                    done = 1;
                } else if (rx_code == TG_GUI_REXX_OPEN) {
                    /* Only from the chat list itself: search results and
                       the forward picker are other rows; a forum's topics
                       give the chats back first. */
                    int row;

                    if (tg_gui_topics_listed(state)) {
                        tg_gui_session_topics_leave();
                    }
                    row = (state->mode == TG_GUI_MODE_CHAT &&
                               !state->in_search && !state->in_filter &&
                               !state->forward_pick_active &&
                               tg_gui_session_is_open())
                                  ? tg_gui_chat_by_name(state, rx_arg) : -1;

                    if (row < 0) {
                        rx_rc = 5L;
                    } else if (row != state->selected_chat) {
                        state->composing = 0;
                        state->search_active = 0;
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                        tg_gui_window_open_selection(state, row, &backend);
                    }
                } else {
                    rx_rc = 10L;
                }
                tg_gui_rexx_reply(rxm, rx_rc);
            }
        }
        /* A Workbench reset coming: on the Workbench screen the window
           closes, and the warning is answered only after CloseWindow, so the
           reset waits for it. Our own screen is not affected. */
        if (wbn_mask != 0UL) {
            struct Message *wm;

            TG_GUI_PHASE("wb notify");
            while ((wm = GetMsg(tg_gui_wbn_port)) != 0) {
                if (tg_gui_wbn_kind(wm) == 1 && own_scr == 0 &&
                    wbn_close == 0 && done == 0) {
                    tg_gui_log("window: Workbench about to close, closing");
                    wbn_close = wm;
                    done = 4;
                } else {
                    ReplyMsg(wm);
                }
            }
        }
        /* Ctrl-C (Break from a Shell) quits like Amiga+Q. The C library
           leaves the signal to us (tg_gui_run_window), a network wait cut
           short by it leaves it set, and while a transfer keeps the loop
           awake it is taken here. Nothing else runs this turn; a reset
           warning held above is still answered after CloseWindow, with no
           coming back. */
        if ((wake_signals & SIGBREAKF_CTRL_C) != 0UL ||
            (SetSignal(0L, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0UL) {
            tg_gui_log("window: Ctrl-C");
            done = 1;
            continue;
        }
        if (done == 4) {
            /* Close straight away: a click still queued could open a chat,
               and on a stalled link that kept the reset waiting minutes. */
            continue;
        }
        TG_GUI_PHASE("viewer drain");
        tg_gui_photo_viewer_drain(&viewer, &photo_tick,
                                  &interactive_event,
                                  &viewer_save_requested);
        if (viewer_save_requested && viewer.ctx.window != 0 &&
            (viewer.slot.id_hi != 0UL || viewer.slot.id_lo != 0UL)) {
            tg_gui_photo_save_begin(state, viewer.ctx.window, &backend,
                                    &photo_save, viewer.slot.id_hi,
                                    viewer.slot.id_lo);
        }
        /* A click on the pop-up brings the window forward on that chat:
           the user's own gesture, never ours. */
        if (tg_gui_popup_drain(&notify_ui.popup)) {
            unsigned long popup_hi = notify_ui.popup.peer_hi;
            unsigned long popup_lo = notify_ui.popup.peer_lo;

            tg_gui_popup_close(&notify_ui.popup);
            interactive_event = 1;
            if (own_scr != 0) {
                ScreenToFront(own_scr);
            }
            WindowToFront(ctx.window);
            ActivateWindow(ctx.window);
            tg_gui_window_notify_open(state, &backend, popup_hi, popup_lo);
        }
        while ((msg = (struct IntuiMessage *)GetMsg(ctx.window->UserPort)) !=
               0) {
            ULONG msg_class;
            UWORD msg_code;
            UWORD msg_qual;
            WORD mouse_x;
            WORD mouse_y;
            ULONG msg_secs;   /* IntuiMessage timestamp, for double-click detect */
            ULONG msg_micros;
            APTR key_menu_action = 0; /* Amiga+key mapped to a menu action */
#if defined(__amigaos4__)
            WORD wheel_y = 0;
#endif

            msg_class = msg->Class;
            msg_code = msg->Code;
            msg_qual = msg->Qualifier;
            mouse_x = msg->MouseX;
            mouse_y = msg->MouseY;
            msg_secs = msg->Seconds;
            msg_micros = msg->Micros;
#if defined(TG_DIAG_FREEZE)
            /* The class always, the code only where it is not a key. */
            tg_gui_diag_class = (unsigned long)msg_class;
            tg_gui_diag_code = (msg_class == IDCMP_RAWKEY ||
                                msg_class == IDCMP_VANILLAKEY)
                                   ? 0UL
                                   : (unsigned long)msg_code;
            TG_GUI_PHASE("event");
            if (msg_class == IDCMP_MOUSEBUTTONS ||
                msg_class == IDCMP_CLOSEWINDOW ||
                msg_class == IDCMP_NEWSIZE) {
                char dline[80];

                sprintf(dline, "diag: event 0x%08lx code 0x%04x at %d,%d",
                        (unsigned long)msg_class, (unsigned int)msg_code,
                        (int)mouse_x, (int)mouse_y);
                tg_gui_log(dline);
            }
#endif
            if (msg_class == IDCMP_INTUITICKS) {
                photo_tick = 1;
            } else {
                /* Any real queued event wins over background image work. */
                interactive_event = 1;
                last_input_time = time(0);
            }
            /* Feed REAL user input (keys, clicks, pointer motion) into the
               platform entropy ring -- the DRBG absorbs it on every generate.
               This is what makes the first-run auth-key DH benefit from the
               human at the keyboard even on the GUI-only path (the console
               already fed its stdin bytes). INTUITICKS et al. are skipped so
               the ring stays input-dominated. O(1), no hashing here. */
            if (msg_class == IDCMP_RAWKEY || msg_class == IDCMP_VANILLAKEY ||
                msg_class == IDCMP_MOUSEBUTTONS ||
                msg_class == IDCMP_MOUSEMOVE
#if defined(__amigaos4__)
                || msg_class == IDCMP_EXTENDEDMOUSE
#endif
                ) {
                tg_platform_note_input_event(
                    ((unsigned long)msg_class << 8) ^ (unsigned long)msg_code ^
                        ((unsigned long)msg_qual << 20),
                    ((unsigned long)(unsigned short)mouse_x << 16) |
                        (unsigned long)(unsigned short)mouse_y);
            }
#if defined(__amigaos4__)
            /* Read the wheel delta BEFORE ReplyMsg: the IntuiWheelData behind
               IAddress is only guaranteed valid until the message is replied. */
            if (msg_class == IDCMP_EXTENDEDMOUSE &&
                msg_code == IMSGCODE_INTUIWHEELDATA && msg->IAddress != 0) {
                wheel_y = ((struct IntuiWheelData *)msg->IAddress)->WheelY;
            }
#endif
            ReplyMsg((struct Message *)msg);

            /* Remember the last keystroke so the live poll can defer the
               (blocking) tick while you are actively typing -- see the
               IDCMP_INTUITICKS handler below. */
            if (msg_class == IDCMP_VANILLAKEY || msg_class == IDCMP_RAWKEY) {
                last_key_time = time(0);
            }
            /* A key typed, or a press inside the chat itself: the user is
               at the open chat. A press on the chat list is not: it is
               about to leave it. */
            if (msg_class == IDCMP_VANILLAKEY ||
                (msg_class == IDCMP_MOUSEBUTTONS && msg_code == SELECTDOWN &&
                 (int)mouse_x - ctx.origin_x >=
                     tg_gui_sidebar_w(ctx.inner_w))) {
                tg_gui_chat_touched = 1;
            }
            /* Amiga+<key> is a menu shortcut, NEVER text. Intuition only turns
               it into a MENUPICK for the RIGHT Amiga and only while the menu
               strip is attached; otherwise it arrives as a plain VANILLAKEY and
               the composer was inserting it as a letter (OS3 field report:
               Amiga+C typed "c", Amiga+V typed "v"). Map it to the same action
               ids the menu uses, accept either Amiga key, and swallow the rest
               so no qualified key can ever be typed. */
            if (msg_class == IDCMP_VANILLAKEY &&
                (msg_qual & (IEQUALIFIER_LCOMMAND |
                             IEQUALIFIER_RCOMMAND)) != 0) {
                UWORD k = msg_code;

                if (k >= 'a' && k <= 'z') {
                    k = (UWORD)(k - 32); /* fold to the menu's upper-case key */
                }
                switch (k) {
                case 'C': key_menu_action = (APTR)TG_MENU_COPY; break;
                case 'V': key_menu_action = (APTR)TG_MENU_PASTE; break;
                case 'X': key_menu_action = (APTR)TG_MENU_CUT; break;
                case 'R': key_menu_action = (APTR)TG_MENU_REMOVE; break;
                case 'F': key_menu_action = (APTR)TG_MENU_SENDFILE; break;
                case 'P': key_menu_action = (APTR)TG_MENU_SENDPHOTO; break;
                case 'E': key_menu_action = (APTR)TG_MENU_EMOJI; break;
                case 'I': key_menu_action = (APTR)TG_MENU_ICONIFY; break;
                case 'Q': key_menu_action = (APTR)TG_MENU_QUIT; break;
                case 'S': key_menu_action = (APTR)TG_MENU_FINDCHAT; break;
                case 'G': key_menu_action = (APTR)TG_MENU_FINDALL; break;
                case 'A': key_menu_action = (APTR)TG_MENU_ARCHIVE; break;
                case '.': key_menu_action = (APTR)TG_MENU_FOLDER_NEXT; break;
                case ',': key_menu_action = (APTR)TG_MENU_FOLDER_PREV; break;
                case 'T': key_menu_action = (APTR)TG_MENU_SETTINGS; break;
                default: break; /* unknown shortcut: swallowed, never typed */
                }
                msg_class = 0; /* consumed: keep it out of every text field */
            }
            /* The settings panel has the keyboard and the mouse while it is
               open: Up/Down move, SPACE, ENTER or a click change the line
               (LEFT and RIGHT step a choice back and on), ESC, the Close
               button or a press beside the panel closes it. A line's change
               goes through the action its menu item used to send, so one
               place sets each preference. Nothing else gets the event:
               no typing, no chat switching under the panel. */
            if (state->settings_open && state->mode == TG_GUI_MODE_CHAT &&
                key_menu_action == 0 &&
                (msg_class == IDCMP_VANILLAKEY || msg_class == IDCMP_RAWKEY ||
                 msg_class == IDCMP_MOUSEBUTTONS)) {
                int set_id = 0;
                int set_dir = 1;
                int set_dirty = 0;

                state->settings_own_screen = want_own;
                if (msg_class == IDCMP_VANILLAKEY) {
                    if (msg_code == 27) {
                        tg_gui_settings_show(state, 0);
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                        set_dirty = 1;
                    } else if (msg_code == 13 || msg_code == 10 ||
                               msg_code == ' ') {
                        set_id = tg_gui_settings_selected(state);
                    }
                } else if (msg_class == IDCMP_RAWKEY) {
                    if ((msg_code & 0x80U) == 0U) { /* a key going down */
                        if (msg_code == 0x4C || msg_code == 0x7A) {
                            set_dirty = tg_gui_settings_move(state, -1);
                        } else if (msg_code == 0x4D || msg_code == 0x7B) {
                            set_dirty = tg_gui_settings_move(state, 1);
                        } else if (msg_code == 0x4E || msg_code == 0x4F) {
                            /* RIGHT and LEFT step a choice; a switch has
                               no direction. */
                            set_id = tg_gui_settings_selected(state);
                            set_dir = msg_code == 0x4E ? 1 : -1;
                            if (tg_gui_settings_kind(set_id) !=
                                TG_GUI_SET_KIND_CHOICE) {
                                set_id = 0;
                            }
                        }
                    }
                } else if (msg_code == SELECTDOWN) {
                    int set_hit = tg_gui_settings_hit(
                        state, (int)mouse_x - ctx.origin_x,
                        (int)mouse_y - ctx.origin_y);

                    if (set_hit == TG_GUI_SET_HIT_OUTSIDE ||
                        set_hit == TG_GUI_SET_HIT_CLOSE) {
                        tg_gui_settings_show(state, 0);
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                        set_dirty = 1;
                    } else if (set_hit == TG_GUI_SET_HIT_UP) {
                        set_dirty = tg_gui_settings_page(state, -1);
                    } else if (set_hit == TG_GUI_SET_HIT_DOWN) {
                        set_dirty = tg_gui_settings_page(state, 1);
                    } else if (set_hit >= 0) {
                        state->settings_sel = set_hit;
                        set_id = tg_gui_settings_line_id(set_hit);
                        set_dirty = 1;
                    }
                }
                msg_class = 0; /* the panel's: nothing below sees it */
                if (set_id != 0 && !tg_gui_settings_disabled(state, set_id)) {
                    key_menu_action =
                        tg_gui_window_settings_action(state, set_id, set_dir);
                    set_dirty = 1;
                }
                if (set_dirty && key_menu_action == 0) {
                    tg_gui_window_paint(state, &backend);
                }
            }
            /* Several messages are being selected: a click on a message
               turns its mark (Shift takes the range), the bar's buttons
               act on them all, ESC leaves. No typing meanwhile (and ESC
               must not reach what closes the program), no message menu.
               The wheel, the scrollbar and the chat list go on as usual;
               picking another chat leaves the selection behind. */
            if (state->pick_mode && tg_gui_pick_count(state) == 0) {
                tg_gui_pick_end(state); /* its messages are gone */
            }
            if (state->pick_mode && state->mode == TG_GUI_MODE_CHAT &&
                !state->settings_open && !state->forward_pick_active &&
                key_menu_action == 0) {
                if (msg_class == IDCMP_VANILLAKEY) {
                    if (msg_code == 27) {
                        tg_gui_pick_end(state);
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                        tg_gui_window_paint(state, &backend);
                    }
                    msg_class = 0;
                } else if (msg_class == IDCMP_MOUSEBUTTONS &&
                           msg_code == MENUDOWN) {
                    msg_class = 0;
                } else if (msg_class == IDCMP_MOUSEBUTTONS &&
                           msg_code == SELECTDOWN) {
                    int pick_hit = tg_gui_hit_test(
                        state, ctx.inner_w, ctx.inner_h, ctx.line_h,
                        (int)mouse_x - ctx.origin_x,
                        (int)mouse_y - ctx.origin_y);

                    if (pick_hit <= TG_GUI_HIT_MESSAGE_BASE) {
                        int pick_mi = pick_hit <= TG_GUI_HIT_PHOTO_BASE
                            ? TG_GUI_HIT_PHOTO_BASE - pick_hit
                            : TG_GUI_HIT_MESSAGE_BASE - pick_hit;

                        if (tg_gui_pick_toggle(
                                state, pick_mi,
                                (msg_qual & (IEQUALIFIER_LSHIFT |
                                             IEQUALIFIER_RSHIFT)) != 0) ==
                            0) {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                        }
                        tg_gui_window_paint(state, &backend);
                        msg_class = 0;
                    } else if (pick_hit == TG_GUI_HIT_PICK_CANCEL) {
                        tg_gui_pick_end(state);
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                        tg_gui_window_paint(state, &backend);
                        msg_class = 0;
                    } else if (pick_hit == TG_GUI_HIT_PICK_DELETE) {
                        tg_gui_window_pick_delete(state, ctx.window,
                                                  &backend);
                        msg_class = 0;
                    } else if (pick_hit == TG_GUI_HIT_PICK_FORWARD) {
                        tg_gui_window_pick_forward(state, &backend);
                        msg_class = 0;
                    } else if (pick_hit >= 0 ||
                               pick_hit == TG_GUI_HIT_SEARCH) {
                        /* Another chat, or the search box: the selection
                           is left, and the click does what it does. */
                        tg_gui_pick_end(state);
                    }
                }
            }
#if defined(__amigaos4__)
            /* QEMU's emulated OS4 mouse delivers the wheel only as
               IDCMP_EXTENDEDMOUSE, not the NewMouse RAWKEY 0x7A/0x7B that real
               hardware + the other platforms send (iBrowse handles
               IDCMP_EXTENDEDMOUSE, which is why it scrolls under QEMU and we did
               not). Translate it into those RAWKEY codes so the wheel handler
               below reuses all its panel/scroll logic unchanged. */
            if (msg_class == IDCMP_EXTENDEDMOUSE && wheel_y != 0) {
                msg_class = IDCMP_RAWKEY;
                msg_code = (wheel_y < 0) ? (UWORD)0x7A : (UWORD)0x7B;
            }
#endif

            /* A keystroke (or wheel, already mapped to RAWKEY above) while the
               context menu is open simply closes it and is consumed -- standard
               menu behaviour, and it avoids ESC also quitting the app. */
            if (state->ctx_visible &&
                (msg_class == IDCMP_VANILLAKEY || msg_class == IDCMP_RAWKEY)) {
                state->ctx_visible = 0;
                state->ctx_attach = 0;
                tg_gui_window_paint(state, &backend);
                continue;
            }

            if (msg_class == IDCMP_CLOSEWINDOW) {
#if defined(__amigaos4__)
                if (msg_code == 1) { /* the iconify gadget, not a real close */
                    tg_gui_log("window: iconify gadget");
                    done = 2; /* park on the AppIcon, same as the menu item */
                } else
#endif
                if (tg_gui_session_transfer_busy()) {
                    /* First close = cancel the running transfer, not quit;
                       the pump unwinds it and reports "cancelled". A second
                       close then quits as usual. */
                    tg_gui_log("window: close gadget = cancel transfer");
                    tg_gui_session_transfer_cancel();
                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_CANCELLING));
                    tg_gui_window_paint(state, &backend);
                } else if (photo_save.pending) {
                    tg_gui_log("window: close gadget = cancel photo save");
                    tg_gui_photo_save_cancel(state, &backend, &photo_save);
                } else {
                    tg_gui_log("window: close gadget");
                    done = 1;
                }
            } else if (msg_class == IDCMP_VANILLAKEY && msg_code == 27 &&
                       tg_gui_session_transfer_busy()) {
                /* ESC during a transfer = cancel it (everywhere: composer,
                   search and chat ESC meanings resume once it is idle). */
                tg_gui_session_transfer_cancel();
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_CANCELLING));
                tg_gui_window_paint(state, &backend);
            } else if (msg_class == IDCMP_VANILLAKEY && msg_code == 27 &&
                       photo_save.pending) {
                tg_gui_photo_save_cancel(state, &backend, &photo_save);
            } else if (msg_class == IDCMP_VANILLAKEY &&
                       state->mode != TG_GUI_MODE_CHAT) {
                /* A login screen owns the keyboard until the session opens. */
                tg_gui_window_login_key(state, msg_code, &backend, &done,
                                        &caret_ticks);
            } else if (msg_class == IDCMP_VANILLAKEY && state->search_active &&
                       state->msg_search_active) {
                tg_gui_window_msg_search_key(state, &backend, msg_code,
                                             &older_exhausted, &older_cooldown);
                last_key_time = time(0);
            } else if (msg_class == IDCMP_VANILLAKEY && state->search_active) {
                /* The sidebar search box owns the keyboard while focused: type a
                   name, ENTER runs an online search and opens the top match,
                   ESC cancels, BACKSPACE deletes. */
                if (msg_code == 27) { /* ESC */
                    if (state->forward_pick_active) {
                        tg_gui_window_forward_restore(state);
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_FORWARD_CANCELLED));
                    } else if (state->archive_view && state->archive_whole &&
                               state->in_search) {
                        /* the Archive opened on its whole list: back to the
                           chats at once, as "Back to chats" leads */
                        tg_gui_window_show_archive(state, &backend, 0);
                    } else {
                        state->search_active = 0;
                        state->msg_search_active = 0;
                        state->search_query[0] = '\0';
                        state->search_caret = 0;
                        if (state->in_search || state->in_filter) {
                            state->in_search = 0; /* picker or local filter: */
                            state->in_filter = 0; /* restore the real chats  */
                            tg_gui_session_refresh_chats();
                        }
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           state->archive_view
                                               ? TG_STR(MSG_ST_ARCHIVE_ESC_GOES_BACK)
                                               : TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                    }
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == 8) { /* BACKSPACE: delete BEFORE the caret */
                    unsigned long n;
                    int sc;

                    n = (unsigned long)strlen(state->search_query);
                    sc = state->search_caret;
                    if (sc < 0 || sc > (int)n) {
                        sc = (int)n;
                    }
                    if (sc > 0) { /* delete the char BEFORE the caret */
                        memmove(state->search_query + sc - 1,
                                state->search_query + sc, n - (unsigned long)sc
                                + 1UL);
                        state->search_caret = sc - 1;
                        last_key_time = time(0);
                        tg_gui_window_filter_chats(state, &backend);
                    }
                } else if (msg_code == 127) { /* Canc/Del: delete AT the caret */
                    unsigned long n;
                    int sc;

                    n = (unsigned long)strlen(state->search_query);
                    sc = state->search_caret;
                    if (sc < 0 || sc > (int)n) {
                        sc = (int)n;
                    }
                    if (sc < (int)n) { /* forward-delete: pull the tail one left */
                        memmove(state->search_query + sc,
                                state->search_query + sc + 1,
                                n - (unsigned long)sc);
                        last_key_time = time(0);
                        tg_gui_window_filter_chats(state, &backend);
                    }
                } else if (msg_code == 13 || msg_code == 10) { /* ENTER: search */
                    if (state->in_search && state->chat_count > 0 &&
                        state->selected_chat >= 0 &&
                        state->selected_chat < state->chat_count) {
                        /* The online picker already contains concrete results:
                           ENTER chooses the highlighted row instead of rerunning
                           the same network search. */
                        if (state->chats[state->selected_chat].index ==
                            TG_GUI_ARCHIVE_MORE_INDEX) {
                            tg_gui_window_archive_more(state, &backend, 1);
                        } else if (state->forward_pick_active) {
                            tg_gui_window_forward_online_result(
                                state, &backend, state->selected_chat);
                        } else {
                            int result_index = state->selected_chat;

                            state->in_search = 0;
                            state->search_active = 0;
                            state->msg_search_active = 0;
                            state->search_query[0] = '\0';
                            (void)tg_gui_session_search_open_result(result_index,
                                                                    stdout);
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                            tg_gui_window_paint(state, &backend);
                        }
                    } else if (state->in_filter && state->chat_count > 0 &&
                        state->selected_chat >= 0 &&
                        state->selected_chat < state->chat_count &&
                        state->chats[state->selected_chat].index != 0UL) {
                        /* Open or choose the highlighted LOCAL match. */
                        if (state->forward_pick_active) {
                            tg_gui_window_forward_to_index(
                                state, &backend,
                                state->chats[state->selected_chat].index,
                                state->chats[state->selected_chat].name);
                        } else {
                            tg_gui_window_open_by_index(
                                state, &backend,
                                state->chats[state->selected_chat].index);
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                            tg_gui_window_paint(state, &backend);
                        }
                    } else {
                        /* The "Search Telegram..." row (or no local match):
                           the online search, exactly as before. */
                        tg_gui_window_run_search(state, &backend, 1);
                    }
                } else if (msg_code >= 32 && msg_code < 256) { /* printable */
                    unsigned long n;
                    int sc;

                    n = (unsigned long)strlen(state->search_query);
                    sc = state->search_caret;
                    if (sc < 0 || sc > (int)n) {
                        sc = (int)n;
                    }
                    if (n + 1UL < sizeof(state->search_query)) {
                        memmove(state->search_query + sc + 1,
                                state->search_query + sc,
                                n - (unsigned long)sc + 1UL);
                        state->search_query[sc] = (char)msg_code;
                        state->search_caret = sc + 1;
                        last_key_time = time(0);
                        tg_gui_window_filter_chats(state, &backend);
                    }
                }
            } else if (msg_class == IDCMP_VANILLAKEY && state->composing) {
                int old_input_h;
                int old_mention_active;
                int emoticon_undo;

                old_input_h = tg_gui_input_layout_height(state, &backend);
                old_mention_active = state->mention_active;
                /* An emoticon that just became an emoji can come back with
                   the very next key only, if that key is Backspace. */
                emoticon_undo = state->emoticon_undo_at;
                state->emoticon_undo_at = -1;
                /* Composing: keys edit the input line; RETURN sends, ESC
                   cancels, BACKSPACE deletes. While the '@' mention popup is
                   up, RETURN/TAB insert the highlighted username instead (the
                   NEXT return sends) and ESC only closes the popup. */
                if (state->emoji_active && !state->emoji_keyed &&
                    (msg_code == 13 || msg_code == 10) &&
                    (msg_qual &
                     (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) == 0) {
                    /* No cell highlighted (a click picks, or nothing was
                       chosen yet): ENTER sends as usual, as in the official
                       clients, and the panel goes away. It inserted the
                       last glyph again before, and a tester took that for a
                       send that did nothing. */
                    tg_gui_emoji_close(state);
                }
                if (state->emoji_active &&
                    (msg_code == 27 ||
                     ((msg_code == 13 || msg_code == 10) &&
                      state->emoji_keyed))) {
                    /* The emoji picker owns ESC while it is up, and ENTER
                       once the arrows have shown the highlight: ENTER
                       inserts that glyph and keeps the panel open (the
                       next ENTER sends), ESC closes it. The arrows are raw
                       keys and are taken in the raw key chain below. */
                    if (msg_code == 27) {
                        tg_gui_emoji_close(state);
                    } else {
                        (void)tg_gui_emoji_pick(state);
                    }
                    tg_gui_window_paint(state, &backend);
                } else if ((msg_code == 13 || msg_code == 10 || msg_code == 9) &&
                    state->mention_active) {
                    tg_gui_window_mention_complete(state);
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == 27 && state->mention_active) {
                    state->mention_active = 0;
                    state->mention_count = 0;
                    tg_gui_window_paint(state, &backend);
                } else if ((msg_code == 13 || msg_code == 10) &&
                           (msg_qual &
                            (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0) {
                    /* Shift+RETURN starts a new line instead of sending, as
                       in the official clients (issue #18). The composer
                       already wraps on a LF, which Paste has kept since
                       issue #5, and Telegram carries it as a newline. */
                    unsigned long n;
                    unsigned long c;

                    (void)tg_gui_window_input_delete_sel(state);
                    n = (unsigned long)strlen(state->input);
                    c = (unsigned long)state->input_caret;
                    if (c > n) {
                        c = n;
                    }
                    if (n + 1UL < (unsigned long)sizeof(state->input)) {
                        /* the word before the break closes, as with a space
                           (and Backspace right after still undoes it) */
                        (void)tg_gui_composer_emoticon(state, c);
                        n = (unsigned long)strlen(state->input);
                        c = (unsigned long)state->input_caret;
                        if (c > n) {
                            c = n;
                        }
                        memmove(&state->input[c + 1UL], &state->input[c],
                                n - c + 1UL);
                        state->input[c] = '\n';
                        state->input_caret = (int)(c + 1UL);
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    }
                } else if (msg_code == 13 || msg_code == 10) {
                    /* An emoticon ending the message goes as its emoji. */
                    (void)tg_gui_composer_emoticon(
                        state, (unsigned long)strlen(state->input));
                    state->emoticon_undo_at = -1;
                    if (state->input[0] == '\0' && state->bot_start &&
                        state->edit_to_id == 0UL) {
                        /* ENTER on an empty line starts the bot */
                        tg_gui_window_bot_start(state, &backend);
                        continue;
                    }
                    if (state->input[0] != '\0') {
                        if (state->edit_to_id != 0UL) {
                            state->in_sel_active = 0;
                            /* Edit mode: save the edit, then leave edit mode (the
                               bubble is updated in place by the session call). */
                            if (!tg_gui_window_save_edit(state)) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    tg_gui_window_edit_refused(state));
                                tg_gui_window_paint(state, &backend);
                                continue;
                            }
                            state->edit_to_id = 0UL;
                        } else {
                            if (tg_gui_window_send_input(
                                    state,
                                    (msg_qual & (IEQUALIFIER_LALT |
                                                 IEQUALIFIER_RALT)) != 0) !=
                                0) {
                                /* Not sent: the text, or what is left of a
                                   long one, stays in the composer and the
                                   status line says why. */
                                tg_gui_window_paint(state, &backend);
                                continue;
                            }
                            state->in_sel_active = 0;
                            tg_gui_window_jump_to_bottom(state, &backend,
                                                         &older_exhausted,
                                                         &older_cooldown);
                        }
                        state->input[0] = '\0';
                    }
                    state->input_caret = 0;
                    state->history_pos = -1;
                    state->history_draft[0] = '\0';
                    /* Keep focus in the composer so the next message can be
                       typed without re-clicking; re-prime the caret blink. */
                    state->composing = 1;
                    state->cursor_on = 1;
                    caret_ticks = 0;
                    tg_gui_window_sent_status(state);
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == 27) {
                    state->input[0] = '\0';
                    state->input_caret = 0;
                    state->history_pos = -1;
                    state->composing = 0;
                    /* Leaving the composer drops any pending reply/edit too. */
                    state->reply_to_id = 0UL;
                    state->reply_sender[0] = '\0';
                    state->reply_snippet[0] = '\0';
                    state->edit_to_id = 0UL;
                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == 8) { /* BACKSPACE: delete BEFORE the caret */
                    unsigned long n;
                    unsigned long c;

                    state->emoticon_undo_at = emoticon_undo;
                    if (tg_gui_composer_emoticon_undo(state)) {
                        /* the emoji just made goes back to what was typed */
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    } else if (tg_gui_window_input_delete_sel(state)) {
                        /* a selection consumes the keypress whole */
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    } else {
                    n = (unsigned long)strlen(state->input);
                    c = (unsigned long)state->input_caret;
                    if (c > n) {
                        c = n;
                    }
                    if (c > 0UL) {
                        /* delete the unit before the caret, keeping the NUL:
                           one byte, or the two of an emoji pair */
                        unsigned long del = 1UL;

                        if (c >= 2UL &&
                            tg_gui_emoji_pair_at(state->input, n, c - 2UL, 0)) {
                            del = 2UL;
                        }
                        memmove(&state->input[c - del], &state->input[c],
                                n - c + 1UL);
                        state->input_caret = (int)(c - del);
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    }
                    }
                } else if (msg_code == 127) { /* Canc/Del: delete AT the caret */
                    unsigned long n;
                    unsigned long c;

                    if (tg_gui_window_input_delete_sel(state)) {
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    } else {
                    n = (unsigned long)strlen(state->input);
                    c = (unsigned long)state->input_caret;
                    if (c < n) {
                        /* forward-delete: pull the tail (incl. NUL) one left,
                           the caret stays put. Backspace (0x08) deletes left;
                           this splits the two so Canc is not folded into it. */
                        {
                            unsigned long unit =
                                tg_gui_text_unit_len(state->input, n, c);

                            memmove(&state->input[c], &state->input[c + unit],
                                    n - (c + unit) + 1UL); /* tail + NUL */
                        }
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    }
                    }
                } else if (msg_code >= 32 && msg_code < 256) {
                    unsigned long n;
                    unsigned long c;

                    /* typing REPLACES an active selection (classic field) */
                    (void)tg_gui_window_input_delete_sel(state);
                    n = (unsigned long)strlen(state->input);
                    c = (unsigned long)state->input_caret;
                    if (c > n) {
                        c = n;
                    }
                    if (n + 1UL < (unsigned long)sizeof(state->input)) {
                        /* insert at the caret, shifting the tail (incl. NUL) */
                        memmove(&state->input[c + 1UL], &state->input[c],
                                n - c + 1UL);
                        state->input[c] = (char)msg_code;
                        state->input_caret = (int)(c + 1UL);
                        if (msg_code == ' ') {
                            /* a space closes the word before it */
                            (void)tg_gui_composer_emoticon(state, c);
                        }
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    }
                }
            } else if (msg_class == IDCMP_VANILLAKEY) {
                /* Quitting is Amiga+Q (the menu action, mapped above) or the
                   close gadget, as everywhere on the Amiga. A plain Q here
                   closed the program as soon as a word was typed before
                   clicking the text field, and ESC after the ESC that
                   cancels typing closed it too. */
                if (msg_code == 27 && tg_gui_topics_listed(state)) {
                    /* ESC with nothing else to cancel: from a forum's
                       topics back to the chats. */
                    tg_gui_window_topic_pick(state, 0, &backend, 0);
                } else if (msg_code == 27 && tg_gui_session_in_comments()) {
                    /* ESC with nothing else to cancel, in the comments of
                       a post: back to the channel, at the post. */
                    tg_gui_window_comments_back(state, &backend);
                } else if (msg_code == 27 && state->archive_view) {
                    /* ESC with nothing else to cancel: back from the
                       Archive to the main list. */
                    tg_gui_window_show_archive(state, &backend, 0);
                } else if ((msg_code == 13 || msg_code == 10) &&
                           state->nav_chat >= 0 &&
                           state->nav_chat != state->selected_chat &&
                           state->nav_chat < state->chat_count &&
                           tg_gui_session_is_open()) {
                    /* RETURN opens the arrow-focused chat. */
                    tg_gui_window_open_selection(state, state->nav_chat,
                                                 &backend);
                } else if ((msg_code == 13 || msg_code == 10) &&
                           tg_gui_session_is_open() && state->bot_start &&
                           state->input[0] == '\0') {
                    /* RETURN in an empty chat with a bot starts the bot. */
                    tg_gui_window_bot_start(state, &backend);
                } else if ((msg_code == 13 || msg_code == 10) &&
                           tg_gui_session_is_open()) {
                    /* RETURN starts composing a message for the open chat. */
                    state->composing = 1;
                    state->input_caret = (int)strlen(state->input);
                    state->cursor_on = 1;
                    caret_ticks = 0;
                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_TYPE_ENTER_SENDS_ESC_CANCELS));
                    tg_gui_window_paint(state, &backend);
                }
                /* Chat selection is on the function keys now (IDCMP_RAWKEY). */
            } else if (msg_class == IDCMP_RAWKEY &&
                       (msg_code == 0x7A || msg_code == 0x7B) &&
                       state->mode == TG_GUI_MODE_CHAT && state->composing &&
                       state->mention_active) {
                /* The wheel with the '@' popup up walks its list, a person
                   at a time, and stops at the ends. */
                if (tg_gui_mention_move(state, msg_code == 0x7A ? -1 : 1,
                                        0)) {
                    tg_gui_window_paint_caret(state, &backend);
                }
            } else if (msg_class == IDCMP_RAWKEY &&
                       (msg_code == 0x7A || msg_code == 0x7B) &&
                       state->mode == TG_GUI_MODE_CHAT) {
                /* Mouse wheel (NewMouse RAWKEY 0x7A up / 0x7B down): scroll the
                   panel under the pointer. The up-transition arrives as
                   0xFA/0xFB and is ignored by the strict == tests (fires once).
                   Works while composing too (no gate). */
                int sw;
                int hx;

                sw = tg_gui_sidebar_w(ctx.inner_w);
                hx = (int)mouse_x - ctx.origin_x;
                if (hx < sw) {
                    state->chat_scroll += (msg_code == 0x7A) ? -3 : 3;
                    if (state->chat_scroll < 0) {
                        state->chat_scroll = 0;
                    }
                } else {
                    /* 0x7A reveals older history (scroll up), 0x7B newer. */
                    state->transcript_scroll += (msg_code == 0x7A) ? (3 * ctx.line_h) : (-3 * ctx.line_h);
                    if (state->transcript_scroll < 0) {
                        state->transcript_scroll = 0;
                    }
                    if (msg_code == 0x7A) {
                        want_older = 1; /* may have reached the top: paged below */
                    }
                }
                scroll_dirty = 1;
            } else if (msg_class == IDCMP_RAWKEY && state->search_active &&
                       (msg_code == 0x4C || msg_code == 0x4D) &&
                       (state->in_filter || state->in_search) &&
                       state->chat_count > 0) {
                /* Arrows walk the result list (local filter or online
                   picker); ENTER opens the highlighted row. */
                int sel = state->selected_chat;

                sel += (msg_code == 0x4D) ? 1 : -1;
                if (sel < 0) {
                    sel = 0;
                }
                if (sel >= state->chat_count) {
                    sel = state->chat_count - 1;
                }
                state->selected_chat = sel;
                state->chat_scroll_to_sel = 1;
                tg_gui_window_paint(state, &backend);
            } else if (msg_class == IDCMP_RAWKEY && state->search_active &&
                       (msg_code == 0x4F || msg_code == 0x4E)) {
                /* F8: arrows move the search caret (insert point). */
                int n = (int)strlen(state->search_query);
                int sc = state->search_caret;

                if (sc < 0 || sc > n) {
                    sc = n;
                }
                if (msg_code == 0x4F && sc > 0) {
                    --sc;
                } else if (msg_code == 0x4E && sc < n) {
                    ++sc;
                }
                state->search_caret = sc;
                state->cursor_on = 1;
                caret_ticks = 0;
                tg_gui_window_paint_caret(state, &backend);
            } else if (msg_class == IDCMP_RAWKEY && state->composing &&
                       state->mode == TG_GUI_MODE_CHAT) {
                int old_input_h;
                int old_mention_active;

                old_input_h = tg_gui_input_layout_height(state, &backend);
                old_mention_active = state->mention_active;
                /* While composing, LEFT/RIGHT move the caret within the input.
                   The key-up event arrives as code|0x80, so the strict == tests
                   fire exactly once per press. With the '@' mention popup up,
                   UP/DOWN move its highlight instead of recalling history. */
                if ((msg_code == 0x4C || msg_code == 0x4D) &&
                    state->mention_active) {
                    /* Round the ends; a list longer than the popup scrolls
                       under the highlight. */
                    (void)tg_gui_mention_move(state,
                                              msg_code == 0x4C ? -1 : 1, 1);
                    tg_gui_window_paint_caret(state, &backend);
                } else if (state->emoji_active &&
                           (msg_code == 0x4C || msg_code == 0x4D ||
                            msg_code == 0x4E || msg_code == 0x4F)) {
                    /* The emoji panel walks its grid with the arrows. */
                    tg_gui_emoji_move(state,
                                      msg_code == 0x4F ? -1 : msg_code == 0x4E ? 1 : 0,
                                      msg_code == 0x4C ? -1 : msg_code == 0x4D ? 1 : 0);
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == 0x4F || msg_code == 0x4E) {
                    /* cursor left/right; with SHIFT they grow/shrink the
                       composer selection anchored where Shift was first
                       pressed (the classic text-field gesture). */
                    int shifted =
                        (msg_qual &
                         (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
                    int changed = 0;

                    if (shifted && !state->in_sel_active) {
                        state->in_sel_active = 1;
                        state->in_sel_anchor = state->input_caret;
                    } else if (!shifted && state->in_sel_active) {
                        state->in_sel_active = 0;
                        changed = 1;
                    }
                    if (msg_code == 0x4F && state->input_caret > 0) {
                        state->input_caret--;
                        if (state->input_caret > 0 &&
                            tg_gui_emoji_pair_at(state->input,
                                                 strlen(state->input),
                                                 (unsigned long)state->input_caret - 1UL, 0)) {
                            state->input_caret--; /* over the whole pair */
                        }
                        changed = 1;
                    } else if (msg_code == 0x4E &&
                               state->input_caret <
                                   (int)strlen(state->input)) {
                        state->input_caret +=
                            (int)tg_gui_text_unit_len(state->input,
                                                      strlen(state->input),
                                                      (unsigned long)state->input_caret);
                        changed = 1;
                    }
                    if (shifted &&
                        state->input_caret == state->in_sel_anchor) {
                        state->in_sel_active = 0; /* collapsed back */
                    }
                    if (changed) {
                        tg_gui_window_mention_refresh(state);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    }
                } else if (msg_code == 0x4C) { /* cursor up: older sent line */
                    if (state->history_count > 0) {
                        int hidx;

                        if (state->history_pos < 0) {
                            /* entering recall: stash the live draft */
                            tg_gui_window_copy(state->history_draft,
                                               sizeof(state->history_draft),
                                               state->input);
                            hidx = state->history_count - 1;
                        } else if (state->history_pos > 0) {
                            hidx = state->history_pos - 1;
                        } else {
                            hidx = 0;
                        }
                        state->history_pos = hidx;
                        tg_gui_window_copy(state->input, sizeof(state->input),
                                           state->history[hidx]);
                        state->input_caret = (int)strlen(state->input);
                        state->in_sel_active = 0;
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    }
                } else if (msg_code == 0x4D) { /* cursor down: newer sent line */
                    state->in_sel_active = 0; /* input is about to be rebuilt */
                    if (state->history_pos >= 0) {
                        int hidx;

                        hidx = state->history_pos + 1;
                        if (hidx >= state->history_count) {
                            /* past the newest: restore the live draft */
                            tg_gui_window_copy(state->input,
                                               sizeof(state->input),
                                               state->history_draft);
                            state->history_pos = -1;
                        } else {
                            state->history_pos = hidx;
                            tg_gui_window_copy(state->input,
                                               sizeof(state->input),
                                               state->history[hidx]);
                        }
                        state->input_caret = (int)strlen(state->input);
                        tg_gui_window_paint_composer_edit(
                            state, &backend, old_input_h, old_mention_active);
                    }
                }
            } else if (msg_class == IDCMP_RAWKEY && !state->composing &&
                       !state->search_active && state->mode == TG_GUI_MODE_CHAT) {
                /* F1..F10 (rawkey 0x50..0x59) pick chats 1..10; Shift adds 10
                   for 11..20 -- matching the console's F-key selection. (Disabled
                   while either local or online search is up: those rows are a
                   projection, so an F-key could change the forwarding source or
                   open a bogus chat and strand the picker.) */
                if (msg_code >= 0x50 && msg_code <= 0x59 &&
                    state->chat_count > 0) {
                    int idx;

                    idx = (int)(msg_code - 0x50);
                    if ((msg_qual &
                         (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0) {
                        idx += 10;
                    }
                    if (idx < state->chat_count &&
                        idx != state->selected_chat) {
                        tg_gui_window_open_selection(state, idx, &backend);
                    } else if (idx == state->selected_chat &&
                               state->forum_open &&
                               !tg_gui_topics_listed(state)) {
                        (void)tg_gui_session_topics_show(stdout);
                        tg_gui_window_paint(state, &backend);
                    }
                } else if (msg_code == 0x4C || msg_code == 0x4D) {
                    /* Cursor up/down act on the PANEL UNDER THE POINTER --
                       the same rule the NewMouse wheel already follows.
                       This matters beyond taste: many setups deliver the
                       wheel AS these cursor rawkeys, so binding them to the
                       chat list unconditionally made wheel-scrolling the
                       transcript drag the sidebar focus along (regression
                       report). Sidebar side: walk the chat list, ENTER
                       opens. Transcript side: scroll the messages. */
                    int over_sidebar =
                        ((int)mouse_x - ctx.origin_x) <
                        tg_gui_sidebar_w(ctx.inner_w);

                    if (over_sidebar && state->chat_count > 0) {
                        int nv = (state->nav_chat >= 0)
                                     ? state->nav_chat
                                     : state->selected_chat;

                        nv += (msg_code == 0x4D) ? 1 : -1;
                        if (nv < 0) {
                            nv = 0;
                        }
                        if (nv >= state->chat_count) {
                            nv = state->chat_count - 1;
                        }
                        state->nav_chat = nv;
                        state->chat_scroll_to_sel = 1;
                        tg_gui_window_paint(state, &backend);
                    } else {
                        if (msg_code == 0x4C) { /* up: older messages */
                            state->transcript_scroll += 3 * ctx.line_h;
                            want_older = 1;
                        } else {                /* down: newer messages */
                            state->transcript_scroll -= 3 * ctx.line_h;
                            if (state->transcript_scroll < 0) {
                                state->transcript_scroll = 0;
                            }
                        }
                        scroll_dirty = 1;
                    }
                } else if (msg_code == 0x46) { /* Del: remove selected chat (confirm) */
                    tg_gui_window_remove_chat(state, ctx.window,
                                               state->selected_chat, &backend);
                }
            } else if (msg_class == IDCMP_MENUPICK || key_menu_action != 0) {
                TG_GUI_PHASE("menu");
                UWORD mnum;

                tg_gui_log("menu: pick");
                mnum = msg_code;
                for (;;) {
                    struct MenuItem *item = 0;
                    UWORD next_mnum = MENUNULL;

                    {
                        APTR ud;

                        if (key_menu_action != 0) {
                            /* keyboard path: one action, no NextSelect chain */
                            ud = key_menu_action;
                            key_menu_action = 0;
                        } else {
                            if (mnum == MENUNULL) {
                                break;
                            }
                            item = ItemAddress(menu, mnum);
                            if (item == 0) {
                                break;
                            }
                            /* Settings can detach/reset the strip below. */
                            next_mnum = item->NextSelect;
                            ud = GTMENUITEM_USERDATA(item);
                        }
                        if (ud == (APTR)TG_MENU_ABOUT) {
                            if (tg_gui_window_about(ctx.window) &&
                                tg_gui_window_update_offer(ctx.window, state,
                                                           &backend, 1)) {
                                done = 1;
                            }
                        } else if (ud == (APTR)TG_MENU_SUPPORT) {
                            tg_gui_window_support(state, ctx.window);
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_HELP) {
                            tg_gui_amiga_easyreq(ctx.window,
                                                 TG_STR(MSG_HELP_TITLE),
                                                 TG_STR(MSG_HELP_TEXT));
                        } else if (ud == (APTR)TG_MENU_REMOVE) {
                            tg_gui_window_remove_chat(state, ctx.window,
                                                       state->selected_chat,
                                                       &backend);
                        } else if (ud == (APTR)TG_MENU_FINDCHAT) {
                            tg_gui_window_begin_msg_search(state, &backend, 0);
                        } else if (ud == (APTR)TG_MENU_FINDALL) {
                            tg_gui_window_begin_msg_search(state, &backend, 1);
                        } else if (ud == (APTR)TG_MENU_ARCHIVE) {
                            tg_gui_window_show_archive(
                                state, &backend, !state->archive_view);
                        } else if (ud == (APTR)TG_MENU_FOLDER_NEXT ||
                                   ud == (APTR)TG_MENU_FOLDER_PREV) {
                            tg_gui_window_folder_pick(
                                state, &backend,
                                tg_gui_session_folder_current() +
                                    (ud == (APTR)TG_MENU_FOLDER_NEXT ? 1
                                                                      : -1));
                        } else if (ud == (APTR)TG_MENU_TOPIC_NEW) {
                            tg_gui_window_topic_new(state, &ctx, &backend);
                        } else if (ud == (APTR)TG_MENU_SENDFILE) {
                            tg_gui_window_send_file(state, ctx.window,
                                                    &backend);
                        } else if (ud == (APTR)TG_MENU_EMOJI) {
                            if (state->emoji_active) {
                                tg_gui_emoji_close(state);
                            } else {
                                tg_gui_emoji_open(state);
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_SENDPHOTO) {
                            tg_gui_window_send_photo(state, ctx.window,
                                                     &backend);
                        } else if (ud == (APTR)TG_MENU_POLL) {
                            if (tg_gui_window_create_poll(state, ctx.window,
                                                          &backend)) {
                                session_dirty = 1; /* the poll shows it */
                            }
                        } else if (ud == (APTR)TG_MENU_WEBP_DT) {
                            tg_gui_window_webp_install(state, ctx.window,
                                                       &backend);
                        } else if (ud == (APTR)TG_MENU_LANGUAGE) {
                            tg_gui_window_language_fetch(state, ctx.window,
                                                         &backend);
                        } else if (ud == (APTR)TG_MENU_COPY) {
                            /* Copy the highlighted message's text (issue #5).
                               Selection = the row the user last right-clicked
                               or picked; without one, say what to do. */
                            char *selbuf = tg_gui_window_clip_text;
                            int sel = state->selected_msg;
                            const char *src = 0;

                            if (state->composing && state->in_sel_active) {
                                /* composer selection: copy [anchor..caret] */
                                long a = (long)state->in_sel_anchor;
                                long b = (long)state->input_caret;
                                long lo = a < b ? a : b;
                                long hi = a > b ? a : b;
                                long tl = (long)strlen(state->input);

                                if (lo < 0) {
                                    lo = 0;
                                }
                                if (hi > tl) {
                                    hi = tl;
                                }
                                if (hi > lo &&
                                    (unsigned long)(hi - lo) <
                                        sizeof(tg_gui_window_clip_text)) {
                                    memcpy(selbuf, state->input + lo,
                                           (unsigned long)(hi - lo));
                                    selbuf[hi - lo] = '\0';
                                    src = selbuf;
                                }
                            }
                            if (src == 0 &&
                                tg_gui_selection_get(
                                    state, selbuf,
                                    sizeof(tg_gui_window_clip_text))) {
                                src = selbuf; /* the dragged range wins */
                            } else if (src == 0 && sel >= 0 &&
                                       sel < state->message_count &&
                                       state->messages[sel].text[0] !=
                                           '\0') {
                                src = state->messages[sel].text;
                            }
                            if (src != 0 && tg_gui_clip_write_text(src)) {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_COPIED_TO_CLIPBOARD));
                            } else {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   sel < 0
                                                       ? TG_STR(MSG_ST_RIGHT_CLICK_A_MESSAGE_FIRST)
                                                       : TG_STR(MSG_ST_NOTHING_TO_COPY));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_CUT) {
                            /* Cut the focused input line to the clipboard:
                               the search box when active, else the composer.
                               Completes the cut/copy/paste trio (issue #5). */
                            char *field = state->search_active
                                              ? state->search_query
                                              : state->input;

                            if (!state->search_active && state->composing &&
                                state->in_sel_active) {
                                /* cut ONLY the selected composer range */
                                char *cutbuf = tg_gui_window_clip_text;
                                long a = (long)state->in_sel_anchor;
                                long b = (long)state->input_caret;
                                long lo = a < b ? a : b;
                                long hi = a > b ? a : b;
                                long tl = (long)strlen(state->input);

                                if (lo < 0) {
                                    lo = 0;
                                }
                                if (hi > tl) {
                                    hi = tl;
                                }
                                if (hi > lo &&
                                    (unsigned long)(hi - lo) <
                                        sizeof(tg_gui_window_clip_text)) {
                                    memcpy(cutbuf, state->input + lo,
                                           (unsigned long)(hi - lo));
                                    cutbuf[hi - lo] = '\0';
                                    if (tg_gui_clip_write_text(cutbuf)) {
                                        (void)
                                        tg_gui_window_input_delete_sel(state);
                                        tg_gui_window_mention_refresh(state);
                                        tg_gui_window_copy(
                                            state->status,
                                            sizeof(state->status),
                                            TG_STR(MSG_ST_CUT_TO_CLIPBOARD));
                                    } else {
                                        tg_gui_window_copy(
                                            state->status,
                                            sizeof(state->status),
                                            TG_STR(MSG_ST_COPY_FAILED));
                                    }
                                } else {
                                    tg_gui_window_copy(state->status,
                                                       sizeof(state->status),
                                                       TG_STR(MSG_ST_NOTHING_TO_CUT));
                                }
                                tg_gui_window_paint(state, &backend);
                            } else if (field[0] != '\0' &&
                                tg_gui_clip_write_text(field)) {
                                field[0] = '\0';
                                if (state->search_active) {
                                    state->search_caret = 0;
                                    /* Refilter like every typing path does:
                                       the sidebar kept the old matches until
                                       the next keystroke. */
                                    tg_gui_window_filter_chats(state, &backend);
                                } else {
                                    state->input_caret = 0;
                                    tg_gui_window_mention_refresh(state);
                                }
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_CUT_TO_CLIPBOARD));
                            } else {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_NOTHING_TO_CUT));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_PASTE) {
                            /* Paste the clipboard's FTXT at the caret: into
                               the search box when it is active, else into the
                               composer. LINE BREAKS ARE KEPT (a pasted text
                               file used to arrive as one paragraph, which
                               only looked right here because our renderer
                               re-wraps it -- other clients showed the
                               original line structure gone): CR / CRLF are
                               normalised to LF, which the composer wraps on
                               and Telegram carries as a real newline. Tabs
                               become spaces, other control bytes are
                               dropped, and the single-line search box
                               flattens what is left below. */
                            char *clip = tg_gui_window_clip_text;
                            unsigned long got = tg_gui_clip_read_text(
                                clip, sizeof(tg_gui_window_clip_text));
                            unsigned long src, dst = 0UL;

                            for (src = 0UL; src < got; ++src) {
                                unsigned char cch = (unsigned char)clip[src];

                                if (cch == '\r') {
                                    /* CRLF counts once. */
                                    if (src + 1UL < got &&
                                        clip[src + 1UL] == '\n') {
                                        continue;
                                    }
                                    clip[dst++] = '\n';
                                } else if (cch == '\n') {
                                    clip[dst++] = '\n';
                                } else if (cch == '\t') {
                                    clip[dst++] = ' ';
                                } else if (cch >= 32) {
                                    clip[dst++] = (char)cch;
                                }
                            }
                            if (state->search_active) {
                                /* One-line field: no breaks in there. */
                                unsigned long f;

                                for (f = 0UL; f < dst; ++f) {
                                    if (clip[f] == '\n') {
                                        clip[f] = ' ';
                                    }
                                }
                            }
                            got = dst;
                            clip[got] = '\0';
                            if (got == 0UL) {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_CLIPBOARD_IS_EMPTY));
                                tg_gui_window_paint(state, &backend);
                            } else if (state->search_active) {
                                unsigned long n = (unsigned long)strlen(
                                    state->search_query);
                                unsigned long c =
                                    (unsigned long)state->search_caret;
                                unsigned long room =
                                    sizeof(state->search_query) - 1UL - n;
                                unsigned long p = got > room ? room : got;

                                if (c > n) {
                                    c = n;
                                }
                                memmove(&state->search_query[c + p],
                                        &state->search_query[c], n - c + 1UL);
                                memcpy(&state->search_query[c], clip, p);
                                state->search_caret = (int)(c + p);
                                /* Filter now (and let it write the status):
                                   nothing runs a search on a pause any more,
                                   so the pasted text used to sit over a
                                   sidebar that had not moved. */
                                tg_gui_window_filter_chats(state, &backend);
                            } else if (tg_gui_session_is_open() &&
                                       state->mode == TG_GUI_MODE_CHAT) {
                                unsigned long n;
                                unsigned long c;
                                unsigned long room;
                                unsigned long p;

                                (void)tg_gui_window_input_delete_sel(state);
                                n = (unsigned long)strlen(state->input);
                                c = (unsigned long)state->input_caret;
                                room = sizeof(state->input) - 1UL - n;
                                p = got > room ? room : got;

                                if (c > n) {
                                    c = n;
                                }
                                memmove(&state->input[c + p],
                                        &state->input[c], n - c + 1UL);
                                memcpy(&state->input[c], clip, p);
                                state->input_caret = (int)(c + p);
                                state->composing = 1;
                                state->cursor_on = 1;
                                caret_ticks = 0;
                                tg_gui_window_mention_refresh(state);
                                if (p < got) {
                                    /* The composer took what it could hold.
                                       Saying so beats dropping the rest in
                                       silence, which read as a broken paste
                                       (issue #14). Sized for two 64-bit
                                       counts. */
                                    char cut[80];

                                    tg_locale_format(cut, sizeof(cut), TG_STR(MSG_ST_PASTED_LU_OF_LU_CHARACTERS),
                                            (unsigned long)p,
                                            (unsigned long)got);
                                    tg_gui_window_copy(state->status,
                                                       sizeof(state->status),
                                                       cut);
                                } else {
                                    /* longer than one message: it will go
                                       as several, and saying so now beats
                                       a surprise after ENTER */
                                    unsigned long parts =
                                        tg_gui_message_parts(
                                            state->input,
                                            TG_GUI_MSG_TEXT_MAX - 1);
                                    char note[48];

                                    if (parts > 1UL) {
                                        tg_locale_format(note, sizeof(note), TG_STR(MSG_ST_PASTED_ENTER_SENDS_LU_MESSAGES),
                                                parts % 100UL);
                                    } else {
                                        tg_gui_window_copy(note, sizeof(note), TG_STR(MSG_ST_PASTED));
                                    }
                                    tg_gui_window_copy(state->status,
                                                       sizeof(state->status),
                                                       note);
                                }
                                tg_gui_window_paint(state, &backend);
                            } else {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
                                tg_gui_window_paint(state, &backend);
                            }
                        } else if (ud == (APTR)TG_MENU_SETTINGS) {
                            /* The panel over the chat; the same item (or
                               Amiga+T) closes it again. */
                            if (state->settings_open) {
                                tg_gui_settings_show(state, 0);
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                            } else if (state->mode == TG_GUI_MODE_CHAT) {
                                state->composing = 0;
                                state->search_active = 0;
                                state->ctx_visible = 0;
                                state->ctx_attach = 0;
                                tg_gui_emoji_close(state);
                                tg_gui_settings_show(state, 1);
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_SETTINGS_ESC_CLOSES));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_ICONIFY) {
                            /* Tear down window (and own screen) via the normal
                               path; the outer loop parks on an AppIcon. */
                            done = 2;
                        } else if (ud == (APTR)TG_MENU_DLDIR) {
                            tg_gui_window_pick_download_dir(state, ctx.window,
                                                            &backend);
                        } else if (ud == (APTR)TG_MENU_EMOTICONS) {
                            state->emoticon_replace = !state->emoticon_replace;
                            state->emoticon_undo_at = -1;
                            if (menu != 0) {
                                ClearMenuStrip(ctx.window);
                                tg_gui_menu_set_emoticons(
                                    menu, state->emoticon_replace,
                                    state->emoji_enabled);
                                SetMenuStrip(ctx.window, menu);
                            }
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                tg_gui_emoji_preferences_save_choice(
                                    TG_GUI_EMOTICON_FILE,
                                    state->emoticon_replace, 1) != 0
                                    ? TG_STR(MSG_ST_COULD_NOT_SAVE_EMOTICON_SETTING)
                                    : state->emoticon_replace
                                          ? TG_STR(MSG_ST_EMOTICONS_BECOME_EMOJI)
                                          : TG_STR(MSG_ST_EMOTICONS_STAY_TEXT));
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_ENABLEEMOJI) {
                            tg_gui_set_emoji_enabled(state, !state->emoji_enabled);
                            ctx.line_h = tg_gui_font_line_height(
                                state, ctx.rport->Font != 0
                                           ? (int)ctx.rport->Font->tf_YSize : 8);
                            viewer.ctx.line_h = ctx.line_h;
                            if (menu != 0) {
                                ClearMenuStrip(ctx.window);
                                tg_gui_menu_set_emoji(menu, state->emoji_enabled);
                                tg_gui_menu_set_emoticons(
                                    menu, state->emoticon_replace,
                                    state->emoji_enabled);
                                SetMenuStrip(ctx.window, menu);
                            }
                            if (tg_gui_emoji_preferences_save_choice(
                                    "data/telegram-emoji.txt",
                                    state->emoji_enabled,
                                    state->emoji_explicit) != 0) {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_COULD_NOT_SAVE_EMOJI_SETTING));
                            } else {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   state->emoji_enabled
                                                       ? TG_STR(MSG_ST_EMOJI_ENABLED)
                                                       : TG_STR(MSG_ST_EMOJI_DISABLED));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_AVATARS) {
                            tg_gui_set_avatars_enabled(state,
                                                       !state->avatars_enabled);
                            tg_gui_session_set_avatars(state->avatars_enabled);
                            if (!state->avatars_enabled) {
                                tg_gui_av_slots_clear();
                            }
                            if (tg_gui_avatar_preferences_save_choice(
                                    "data/telegram-avatars.txt",
                                    state->avatars_enabled,
                                    state->avatars_explicit) != 0) {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_COULD_NOT_SAVE_AVATAR_SETTING));
                            } else {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    state->avatars_enabled
                                        ? TG_STR(MSG_ST_AVATARS_SHOWN)
                                        : TG_STR(MSG_ST_AVATARS_OFF_INITIALS_ONLY_NOTHING));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_FULLPHOTOS) {
                            state->photo_full_size = !state->photo_full_size;
                            tg_gui_session_set_photo_full_size(
                                state->photo_full_size);
                            if (tg_gui_photo_preferences_save_full(
                                    "data/telegram-photos.txt",
                                    state->inline_photos,
                                    state->inline_photos_explicit,
                                    state->photo_dither,
                                    state->photo_cache_limit_mb,
                                    state->photo_full_size) != 0) {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_COULD_NOT_SAVE_PHOTO_SETTING));
                            } else {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    state->photo_full_size
                                        ? TG_STR(MSG_ST_FULL_SIZE_PHOTOS_ON_THE)
                                        : TG_STR(MSG_ST_FULL_SIZE_PHOTOS_OFF));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_INLINEPHOTOS) {
                            tg_gui_set_inline_photos(state,
                                                     !state->inline_photos);
                            tg_gui_session_set_inline_photos(
                                state->inline_photos);
                            tg_gui_photo_slots_reset();
                            if (tg_gui_photo_preferences_save(
                                    "data/telegram-photos.txt",
                                    state->inline_photos,
                                    state->inline_photos_explicit,
                                    state->photo_dither,
                                    state->photo_cache_limit_mb) != 0) {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_COULD_NOT_SAVE_PHOTO_SETTING));
                            } else {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    state->inline_photos
                                        ? TG_STR(MSG_ST_INLINE_PHOTOS_ENABLED)
                                        : TG_STR(MSG_ST_INLINE_PHOTOS_DISABLED));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_PLAYER) {
                            /* The program Play hands media to, or none:
                               then the Workbench opens it with whatever
                               the system has for it. With one chosen, the
                               line asks which of the two. */
                            int changed = 0;
                            LONG pick = 1;

                            if (state->video_player[0] != '\0') {
                                struct EasyStruct es;
                                char text[2 * TG_NOTIFY_SOUND_MAX + 32];
                                char shown[2 * TG_NOTIFY_SOUND_MAX];

                                /* the path as text, its '%' doubled: the
                                   requester reads its text as a format */
                                tg_gui_requester_text(shown, sizeof(shown),
                                                      state->video_player, 2);
                                tg_locale_format(text, sizeof(text), TG_STR(MSG_ST_PLAY_HANDS_VIDEOS_AND_SOUNDS),
                                        shown);
                                es.es_StructSize = (ULONG)sizeof(es);
                                es.es_Flags = 0UL;
                                es.es_Title = (APTR)TG_STR(MSG_RQ_MEDIA_PLAYER);
                                es.es_TextFormat = (APTR)text;
                                es.es_GadgetFormat =
                                    (APTR)TG_STR(MSG_RQ_CHOOSE_ANOTHER_USE_THE_WORKBENCH);
                                pick = tg_gui_amiga_easyreq_args(ctx.window,
                                                                 &es);
                            }
                            if (pick == 2) {
                                state->video_player[0] = '\0';
                                changed = 1;
                            } else if (pick == 1) {
                                changed = tg_gui_window_pick_file(state,
                                    ctx.window, TG_STR(MSG_RQ_MEDIA_PLAYER),
                                    state->video_player,
                                    sizeof(state->video_player));
                            }
                            if (changed) {
                                (void)mkdir("data", 0777);
                                tg_gui_window_copy(state->status,
                                    sizeof(state->status),
                                    tg_gui_player_save(TG_GUI_PLAYER_FILE,
                                        state->video_player) != 0
                                        ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_MEDIA)
                                        : state->video_player[0] != '\0'
                                              ? TG_STR(MSG_ST_PLAY_MEDIA_GO_TO_THAT)
                                              : TG_STR(MSG_ST_PLAY_THE_WORKBENCH_DECIDES));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_AREXX_NEWS) {
                            /* The ARexx script news runs, or none. With
                               one chosen, the line asks which. */
                            int changed = 0;
                            LONG pick = 1;

                            if (state->arexx_news[0] != '\0') {
                                struct EasyStruct es;
                                char text[2 * TG_NOTIFY_SOUND_MAX + 32];
                                char shown[2 * TG_NOTIFY_SOUND_MAX];

                                tg_gui_requester_text(shown, sizeof(shown),
                                                      state->arexx_news, 2);
                                tg_locale_format(text, sizeof(text),
                                    TG_STR(MSG_W_NEW_MESSAGES_RUN_S), shown);
                                es.es_StructSize = (ULONG)sizeof(es);
                                es.es_Flags = 0UL;
                                es.es_Title =
                                    (APTR)TG_STR(MSG_RQ_SCRIPT_FOR_NEW_MESSAGES);
                                es.es_TextFormat = (APTR)text;
                                es.es_GadgetFormat =
                                    (APTR)TG_STR(MSG_RQ_CHOOSE_ANOTHER_NONE_CANCEL);
                                pick = tg_gui_amiga_easyreq_args(ctx.window,
                                                                 &es);
                            }
                            if (pick == 2) {
                                state->arexx_news[0] = '\0';
                                changed = 1;
                            } else if (pick == 1) {
                                changed = tg_gui_window_pick_file(state,
                                    ctx.window,
                                    TG_STR(MSG_RQ_SCRIPT_FOR_NEW_MESSAGES),
                                    state->arexx_news,
                                    sizeof(state->arexx_news));
                            }
                            if (changed) {
                                (void)mkdir("data", 0777);
                                tg_gui_window_copy(state->status,
                                    sizeof(state->status),
                                    tg_gui_player_save(TG_GUI_AREXX_NEWS_FILE,
                                        state->arexx_news) != 0
                                        ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_SCRIPT)
                                        : state->arexx_news[0] != '\0'
                                              ? TG_STR(MSG_ST_NEW_MESSAGES_RUN_THAT_SCRIPT)
                                              : TG_STR(MSG_ST_NO_SCRIPT_FOR_NEW_MESSAGES));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_NOTIFY_SOUND ||
                                   ud == (APTR)TG_MENU_NOTIFY_CHIME) {
                            int changed;

                            changed = ud == (APTR)TG_MENU_NOTIFY_CHIME;
                            if (changed) {
                                state->notify_sound[0] = '\0';
                            } else {
                                changed = tg_gui_window_pick_file(state,
                                    ctx.window, TG_STR(MSG_W_NOTIFICATION_SOUND),
                                    state->notify_sound,
                                    sizeof(state->notify_sound));
                            }
                            if (changed) {
                                (void)mkdir("data", 0777);
                                tg_gui_window_copy(state->status,
                                    sizeof(state->status),
                                    tg_gui_notify_preferences_save(
                                        TG_NOTIFY_FILE, state->notify_mode,
                                        state->notify_beep,
                                        state->notify_explicit,
                                        state->notify_sound,
                                        state->notify_quiet) == 0 ?
                                    TG_STR(MSG_ST_NOTIFICATION_SOUND_SAVED) :
                                    TG_STR(MSG_ST_COULD_NOT_SAVE_THE_NOTIFICATION));
                                tg_gui_notify_sound(state->notify_sound);
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_NOTIFY_OFF ||
                                   ud == (APTR)TG_MENU_NOTIFY_TITLE ||
                                   ud == (APTR)TG_MENU_NOTIFY_POPUP ||
                                   ud == (APTR)TG_MENU_NOTIFY_TEXT ||
                                   ud == (APTR)TG_MENU_NOTIFY_BEEP) {
                            static const long notify_names[4] = {
                                MSG_ST_NEW_MESSAGES_OFF,
                                MSG_ST_NEW_MESSAGES_TITLE,
                                MSG_ST_NEW_MESSAGES_POPUP,
                                MSG_ST_NEW_MESSAGES_TEXT
                            };
                            static const char *const notify_names_en[4] = {
                                MSG_ST_NEW_MESSAGES_OFF_STR,
                                MSG_ST_NEW_MESSAGES_TITLE_STR,
                                MSG_ST_NEW_MESSAGES_POPUP_STR,
                                MSG_ST_NEW_MESSAGES_TEXT_STR
                            };

                            if (ud == (APTR)TG_MENU_NOTIFY_BEEP) {
                                state->notify_beep = !state->notify_beep;
                            } else {
                                /* the user's own choice: it stays */
                                state->notify_explicit = 1;
                                state->notify_mode =
                                    ud == (APTR)TG_MENU_NOTIFY_OFF
                                        ? TG_GUI_NOTIFY_OFF
                                        : ud == (APTR)TG_MENU_NOTIFY_POPUP
                                              ? TG_GUI_NOTIFY_POPUP
                                              : ud == (APTR)TG_MENU_NOTIFY_TEXT
                                                    ? TG_GUI_NOTIFY_POPUP_TEXT
                                                    : TG_GUI_NOTIFY_TITLE;
                            }
                            tg_gui_menu_set_notify(menu, state->notify_mode,
                                                   state->notify_beep);
                            if (tg_gui_notify_preferences_save(
                                    TG_NOTIFY_FILE,
                                    state->notify_mode, state->notify_beep,
                                    state->notify_explicit,
                                    state->notify_sound,
                                    state->notify_quiet) != 0) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_COULD_NOT_SAVE_THE_NEW));
                            } else if (ud == (APTR)TG_MENU_NOTIFY_BEEP) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    state->notify_beep
                                        ? TG_STR(MSG_ST_BEEP_ON_NEW_MESSAGES_ON)
                                        : TG_STR(MSG_ST_BEEP_ON_NEW_MESSAGES_OFF));
                            } else {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    tg_str(notify_names[state->notify_mode],
                                           notify_names_en[state->notify_mode]));
                            }
                            tg_gui_window_notify_title(ctx.window, state);
                            tg_gui_window_paint_status(state, &backend);
                            if (ud == (APTR)TG_MENU_NOTIFY_BEEP &&
                                state->notify_beep) {
                                tg_gui_notify_sound(state->notify_sound);
                            }
                        } else if (ud == (APTR)TG_MENU_DITHER_FULL ||
                                   ud == (APTR)TG_MENU_DITHER_LIGHT ||
                                   ud == (APTR)TG_MENU_DITHER_OFF) {
                            unsigned long viewer_hi;
                            unsigned long viewer_lo;

                            state->photo_dither =
                                ud == (APTR)TG_MENU_DITHER_LIGHT
                                    ? TG_GUI_PHOTO_DITHER_LIGHT
                                    : ud == (APTR)TG_MENU_DITHER_OFF
                                          ? TG_GUI_PHOTO_DITHER_OFF
                                          : TG_GUI_PHOTO_DITHER_FULL;
                            ctx.photo_dither = state->photo_dither;
                            viewer.ctx.photo_dither = state->photo_dither;
                            viewer_hi = viewer.slot.id_hi;
                            viewer_lo = viewer.slot.id_lo;
                            tg_gui_photo_slots_reset();
                            if (viewer.ctx.window != 0 &&
                                (viewer_hi != 0UL || viewer_lo != 0UL)) {
                                tg_gui_photo_slot_clear(&viewer.slot);
                                viewer.slot.id_hi = viewer_hi;
                                viewer.slot.id_lo = viewer_lo;
                                tg_gui_photo_viewer_paint(&viewer);
                            }
                            tg_gui_menu_set_photo_dither(
                                menu, state->photo_dither);
                            if (tg_gui_photo_preferences_save(
                                    "data/telegram-photos.txt",
                                    state->inline_photos,
                                    state->inline_photos_explicit,
                                    state->photo_dither,
                                    state->photo_cache_limit_mb) != 0) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_COULD_NOT_SAVE_PHOTO_SETTING));
                            } else {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    state->photo_dither ==
                                            TG_GUI_PHOTO_DITHER_LIGHT
                                        ? TG_STR(MSG_ST_PHOTO_DITHERING_LIGHT)
                                        : state->photo_dither ==
                                                  TG_GUI_PHOTO_DITHER_OFF
                                              ? TG_STR(MSG_ST_PHOTO_DITHERING_OFF)
                                              : TG_STR(MSG_ST_PHOTO_DITHERING_FULL));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_CACHE_10 ||
                                   ud == (APTR)TG_MENU_CACHE_50 ||
                                   ud == (APTR)TG_MENU_CACHE_200 ||
                                   ud == (APTR)TG_MENU_CACHE_UNLIMITED) {
                            state->photo_cache_limit_mb =
                                ud == (APTR)TG_MENU_CACHE_10 ? 10UL :
                                ud == (APTR)TG_MENU_CACHE_200 ? 200UL :
                                ud == (APTR)TG_MENU_CACHE_UNLIMITED
                                    ? TG_GUI_PHOTO_CACHE_UNLIMITED_MB : 50UL;
                            tg_gui_photo_cache_set_limit(
                                state->photo_cache_limit_mb);
                            tg_gui_menu_set_photo_cache_limit(
                                menu, state->photo_cache_limit_mb);
                            if (tg_gui_photo_preferences_save(
                                    "data/telegram-photos.txt",
                                    state->inline_photos,
                                    state->inline_photos_explicit,
                                    state->photo_dither,
                                    state->photo_cache_limit_mb) != 0) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_COULD_NOT_SAVE_PHOTO_SETTING));
                            } else if (state->photo_cache_limit_mb ==
                                       TG_GUI_PHOTO_CACHE_UNLIMITED_MB) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_PHOTO_CACHE_LIMIT_UNLIMITED));
                            } else {
                                char line[48];

                                tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_PHOTO_CACHE_LIMIT_LU_MB),
                                        state->photo_cache_limit_mb);
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status), line);
                            }
                            if (tg_gui_photo_cache_pending()) {
                                photo_fast_wake = 1;
                            }
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_CACHE_CLEAR) {
                            if (tg_gui_amiga_confirm_clear_photo_cache(
                                    ctx.window) == 1) {
                                tg_gui_photo_cache_request_clear(
                                    state, &viewer);
                                photo_fast_wake = 1;
                                tg_gui_window_paint(state, &backend);
                            }
                        } else if (ud == (APTR)TG_MENU_RELOAD) {
                            /* Re-page the dialog list on demand (start-up
                               no longer refetches). */
                            tg_gui_window_reload_list(state, &backend);
                        } else if (ud == (APTR)TG_MENU_OWNSCREEN) {
                            /* Flip own-screen mode and reopen: persist the new
                               flag now so the reopen (which reloads geometry)
                               honours it, then leave via the reopen path. */
                            want_own = !want_own;
                            tg_gui_window_save_geom(ctx.inner_w, ctx.inner_h,
                                                    (int)ctx.window->LeftEdge,
                                                    (int)ctx.window->TopEdge,
                                                    want_own);
                            done = 3; /* reopen (no AppIcon) */
                        } else if (ud == (APTR)TG_MENU_PROFILE) {
                            tg_gui_window_profile(state, &ctx, &backend);
                        } else if (ud == (APTR)TG_MENU_CONTACTS) {
                            tg_gui_window_contacts(state, &backend);
                        } else if (ud == (APTR)TG_MENU_DEVICES) {
                            tg_gui_window_devices(ctx.window, state,
                                                  &backend);
                        } else if (ud == (APTR)TG_MENU_LOGOUT) {
                            if (tg_gui_window_log_out(ctx.window, state,
                                                      &backend)) {
                                done = 1;
                            } else {
                                tg_gui_window_paint(state, &backend);
                            }
                        } else if (ud == (APTR)TG_MENU_QUIT) {
                            done = 1;
                        }
                        /* The panel shows what the action just changed:
                           some actions repaint only the status line. */
                        if (state->settings_open && !done) {
                            state->settings_own_screen = want_own;
                            tg_gui_window_copy(
                                state->settings_download,
                                sizeof(state->settings_download),
                                tg_gui_session_download_dir());
                            tg_gui_window_paint(state, &backend);
                        }
                    }
                    if (item == 0) {
                        break; /* keyboard path: a single action */
                    }
                    mnum = next_mnum;
                }
            } else if (msg_class == IDCMP_NEWSIZE) {
                int first_resize;

                first_resize = !resize_pending;
                if (first_resize) {
                    tg_gui_log("resize: begin");
                    resize_pending = 1;
                    ctx.photo_resize_active = 1;
                }
                tg_gui_amiga_measure_geometry(&ctx);
                if (first_resize && ctx.bitmap_text_compat) {
                    tg_gui_amiga_resize_blank(&ctx);
                }
                /* A live size drag can queue many NEWSIZE/REFRESH pairs. Do not
                   free, allocate and repaint for every intermediate geometry:
                   drain the queue first, then rebuild once for the newest size
                   below, outside every BeginRefresh bracket. */
                resize_pending = 1;
                resize_settle_ticks = 1;
                ctx.photo_resize_active = 1;
            } else if (msg_class == IDCMP_REFRESHWINDOW) {
                /* BeginRefresh() already holds this window's layer locked for the
                   whole bracket, so no LockLayerRom here. With the buffer -- and
                   only while it still matches the current size -- copy it into the
                   exposed clip region (BltBitMapRastPort honours the ClipRects, so
                   just the damaged area is touched). Otherwise re-render raw,
                   except while the deferred resize rebuild below is pending. */
                BeginRefresh(ctx.window);
                tg_gui_amiga_measure_geometry(&ctx);
                if (!resize_pending && ctx.buf_ok && ctx.buf_bm != 0 &&
                    ctx.buf_w == ctx.inner_w && ctx.buf_h == ctx.inner_h) {
                    BltBitMapRastPort(ctx.buf_bm, 0, 0, ctx.rport,
                                      ctx.origin_x, ctx.origin_y,
                                      ctx.inner_w, ctx.inner_h, 0xC0);
                    (void)tg_gui_photo_direct_replay(
                        &ctx, 0, 0, ctx.inner_w, ctx.inner_h);
                } else if (!resize_pending) {
                    tg_gui_photo_frame_begin();
                    tg_gui_paint(state, &backend);
                } else {
                    /* Live/opaque resize implementations (notably AfA_OS) ask
                       for intermediate refreshes while the pointer is moving.
                       Show only the stable background during that burst; the
                       coalesced path below rebuilds the complete frame once. */
                    SetAPen(ctx.rport, ctx.pens[TG_GUI_PEN_WINDOW]);
                    RectFill(ctx.rport, ctx.origin_x, ctx.origin_y,
                             ctx.origin_x + ctx.inner_w - 1,
                             ctx.origin_y + ctx.inner_h - 1);
                }
                EndRefresh(ctx.window, TRUE);
                tg_gui_photo_direct_report(&ctx);
            } else if (msg_class == IDCMP_INTUITICKS) {
                if (state->mode == TG_GUI_MODE_LOGIN_QR) {
                    tg_gui_window_login_qr_poll(state, &backend);
                } else if (state->mode != TG_GUI_MODE_CHAT) {
                    /* A login screen owns the keyboard: blink the caret (~2 Hz);
                       no network poll until the session opens. */
                    if (++caret_ticks >= 5) {
                        caret_ticks = 0;
                        state->cursor_on = !state->cursor_on;
                        /* Repaint ONLY the login input box, not the whole window
                           -- a full repaint twice a second was a visible refresh
                           on OS3. */
                        tg_gui_window_paint_caret(state, &backend);
                    }
                } else {
                    /* Self-heal the right-button trap from the current pointer
                       position, in case the MOUSEMOVE that should have released
                       it (over the sidebar/menu-bar area) was dropped by the
                       OS4 emulated mouse -- otherwise the sidebar right-click
                       had no menu. mouse_x/mouse_y hold this tick's position. */
                    tg_gui_window_track_rmbtrap(state, &ctx, (int)mouse_x,
                                                (int)mouse_y);

                    /* Blink the composer caret (~2 Hz) while typing. */
                    if ((state->composing || state->search_active) &&
                        ++caret_ticks >= 5) {
                        caret_ticks = 0;
                        state->cursor_on = !state->cursor_on;
                        /* Repaint ONLY the focused input strip (composer row or
                           the sidebar search box), not the whole window -- a full
                           repaint twice a second flickered on slow OS3 displays. */
                        tg_gui_window_paint_caret(state, &backend);
                    }

                    /* Live poll on the watch interval -- now runs even while the
                       composer is focused (keep-focus-after-send leaves
                       composing=1, and pausing the poll there silently stopped
                       reception + the "is typing" header). To keep typing smooth,
                       defer the (blocking) tick until the composer has been idle
                       for TG_GUI_COMPOSE_IDLE_POLL_SECONDS; skip it entirely when
                       a close/quit is already queued this drain. Once in a
                       turn: Intuition sends the next tick as soon as this
                       one is answered, so a look that takes longer than a
                       tick finds another waiting when it comes back, and a
                       second look here kept this loop from ever ending:
                       nothing after it ran (the repaint of what arrived,
                       ARexx, the pop-up, the photo work) until a key or a
                       click broke the run. */
                    if (!done && !tick_polled) {
                        tick_polled = 1;
                        tg_gui_window_poll_session(
                            state, session_boot, watch_seconds,
                            watch_boot_seconds, watch_boot_grace,
                            last_key_time, &last_receive_drain,
                            &last_session_poll, &session_dirty, &header_dirty);
                    }
                }
            } else if (msg_class == IDCMP_MOUSEBUTTONS &&
                       state->mode == TG_GUI_MODE_CHAT) {
                int hx;
                int hy;

                hx = (int)mouse_x - ctx.origin_x;
                hy = (int)mouse_y - ctx.origin_y;
                if (msg_code == MENUDOWN && !state->forward_pick_active) {
                    /* Right press with RMBTRAP held: open our context menu on
                       the row or bubble under the pointer. (Without the trap the
                       press never reaches us -- Intuition runs the menu bar.) */
                    int hit = tg_gui_hit_test(state, ctx.inner_w, ctx.inner_h,
                                              ctx.line_h, hx, hy);

                    if (hit >= 0 && hit < state->chat_count &&
                        (!state->in_search || state->chats[hit].contact_row) &&
                        !state->in_filter &&
                        !tg_gui_topics_listed(state) &&
                        state->chats[hit].index !=
                            TG_GUI_ARCHIVE_MORE_INDEX) {
                        tg_gui_notify_override value;
                        const tg_gui_chat *chat = &state->chats[hit];

                        tg_gui_notify_override_get(state->notify_override_path,
                            chat->peer_id_hi, chat->peer_id_lo, &value);
                        state->ctx_react = 0;
                        state->ctx_poll = 0;
                        state->ctx_attach = 0;
                        state->ctx_topic = 0UL;
                        state->ctx_chat = hit + 1;
                        state->ctx_notify_choice = value.choice;
                        /* a contact's row holds a place in the address book,
                           not a chat's number: nothing to ask about it */
                        state->ctx_muted =
                            !chat->contact_row &&
                            tg_gui_session_chat_muted(chat->index,
                                                      stdout) == 1;
                        {
                            /* what the session knows: Telegram is asked
                               only when Block is chosen */
                            int known = (chat->is_group || chat->contact_row)
                                ? -1
                                : tg_gui_session_user_blocked(chat->index,
                                                              0, stdout);

                            state->ctx_can_block = known >= 0;
                            state->ctx_blocked = known == 1;
                        }
                        state->ctx_hidden_count = chat->is_group
                            ? tg_gui_session_hidden_count(chat->peer_id_hi,
                                                          chat->peer_id_lo)
                            : 0UL;
                        state->ctx_msg = -1;
                        state->ctx_msg_id = 0UL;
                        state->ctx_visible = 1;
                        state->ctx_x = hx;
                        state->ctx_y = hy;
                        state->ctx_hover = -1;
                        state->ctx_w = tg_gui_context_menu_measure(state,
                                                                   &backend);
                        tg_gui_window_paint(state, &backend);
                    } else if (hit >= 1 && hit < state->chat_count &&
                               !state->in_search && !state->in_filter &&
                               tg_gui_topics_listed(state)) {
                        /* A forum topic's row: its own menu, to rename it
                           and to close or reopen it. */
                        state->ctx_react = 0;
                        state->ctx_poll = 0;
                        state->ctx_attach = 0;
                        state->ctx_chat = 0;
                        state->ctx_topic = state->chats[hit].index;
                        state->ctx_topic_closed =
                            tg_gui_session_topic_closed(state->ctx_topic) ==
                            1;
                        state->ctx_msg = -1;
                        state->ctx_msg_id = 0UL;
                        state->ctx_visible = 1;
                        state->ctx_x = hx;
                        state->ctx_y = hy;
                        state->ctx_hover = -1;
                        state->ctx_w = tg_gui_context_menu_measure(state,
                                                                   &backend);
                        tg_gui_window_paint(state, &backend);
                    } else if (hit <= TG_GUI_HIT_MESSAGE_BASE) {
                        int mi = hit <= TG_GUI_HIT_PHOTO_BASE
                            ? TG_GUI_HIT_PHOTO_BASE - hit
                            : TG_GUI_HIT_MESSAGE_BASE - hit;

                        if (mi >= 0 && mi < state->message_count &&
                            !state->messages[mi].is_system &&
                            state->messages[mi].id != 0UL) {
                            /* A menu still open elsewhere must be erased:
                               that takes the full paint. */
                            int was_open = state->ctx_visible;

                            state->ctx_visible = 1;
                            state->ctx_react = 0;
                            state->ctx_poll = 0;
                            state->ctx_attach = 0;
                            state->ctx_chat = 0;
                            state->ctx_topic = 0UL;
                            state->ctx_msg = mi;
                            state->ctx_msg_id = state->messages[mi].id;
                            /* "Message <name>", where there is someone. */
                            tg_gui_context_sender_label(state);
                            state->ctx_msg_pinned =
                                tg_gui_session_message_pinned(
                                    state->messages[mi].id);
                            /* A file that a download from here saved, and
                               that is still there: Open and Show in
                               drawer take Download's place. */
                            state->ctx_file_saved =
                                state->messages[mi].has_document &&
                                tg_gui_session_saved_path(
                                    state->messages[mi].id, 0, 0UL);
                            /* A poll: Vote... while it is open and not
                               voted, Take back vote once it is (a quiz
                               answer stays). */
                            state->ctx_poll_open = 0;
                            state->ctx_poll_voted = 0;
                            state->ctx_poll_live = 0;
                            state->ctx_poll_names = 0;
                            if (state->messages[mi].poll_id_hi != 0UL ||
                                state->messages[mi].poll_id_lo != 0UL) {
                                int p_closed = 0;
                                int p_voted = 0;
                                int p_quiz = 0;
                                int p_names = 0;

                                if (tg_gui_session_poll_state(
                                        state->messages[mi].poll_id_hi,
                                        state->messages[mi].poll_id_lo,
                                        &p_closed, &p_voted, 0, &p_quiz,
                                        &p_names)) {
                                    /* who voted is told to who can
                                       see the results */
                                    state->ctx_poll_names =
                                        p_names &&
                                        (p_voted || p_closed ||
                                         state->messages[mi].is_own ||
                                         tg_gui_open_chat_is_self(state));
                                    state->ctx_poll_open =
                                        !p_closed && !p_voted;
                                    state->ctx_poll_voted =
                                        !p_closed && p_voted && !p_quiz;
                                    state->ctx_poll_live = !p_closed;
                                }
                            }
                            state->ctx_x = hx;
                            state->ctx_y = hy;
                            state->ctx_hover = -1;
                            /* AFTER ctx_msg: the item list (and so the widest
                               label) depends on the clicked message. */
                            state->ctx_w =
                                tg_gui_context_menu_measure(state, &backend);
                            if (was_open) {
                                tg_gui_window_paint(state, &backend);
                            } else {
                                tg_gui_window_paint_context_menu(state,
                                                                 &backend);
                            }
                        }
                    }
                } else if (msg_code == SELECTDOWN &&
                           (state->sel_press_armed = 0, 0)) {
                    /* never taken: clears a stale press latch before ANY other
                       SELECTDOWN branch runs (ctx menu, sidebar, gadgets...);
                       the bubble branch below re-arms it deliberately. */
                } else if (msg_code == SELECTDOWN && state->composing &&
                           state->mention_active &&
                           tg_gui_mention_click(state, &backend, hx, hy) >= 0) {
                    /* Click a candidate in the '@' popup: select it and insert,
                       exactly like ENTER/TAB on the keyboard-highlighted row. */
                    state->mention_sel =
                        tg_gui_mention_click(state, &backend, hx, hy);
                    tg_gui_window_mention_complete(state);
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == SELECTDOWN && state->ctx_visible &&
                           !tg_gui_context_follow(state)) {
                    /* The menu's message left the transcript while the menu
                       was open: act on nothing rather than on whatever
                       message took its place. */
                    tg_gui_window_copy(state->status, sizeof(state->status),
                        TG_STR(MSG_ST_THAT_MESSAGE_IS_NO_LONGER_2));
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == SELECTDOWN && state->ctx_visible) {
                    /* A left click while the context menu is open: run the item
                       under the pointer, or dismiss when the click is outside.
                       tg_gui_context_follow just pointed ctx_msg at the message
                       the menu opened on, wherever new messages moved it. */
                    int it = tg_gui_context_menu_hit(state, ctx.inner_w,
                                                     ctx.inner_h, ctx.line_h,
                                                     hx, hy);
                    int mi = state->ctx_msg;
                    int ci = state->ctx_chat - 1;
                    const tg_gui_message *m =
                        (mi >= 0 && mi < state->message_count)
                            ? &state->messages[mi]
                            : 0;
                    /* The menu listed a poll's answers (it is closed, or
                       opened again, below). */
                    int was_poll = state->ctx_poll;
                    unsigned long menu_topic = state->ctx_topic;

                    state->ctx_visible = 0;
                    state->ctx_poll = 0;
                    state->ctx_attach = 0;
                    state->ctx_topic = 0UL;
                    if (menu_topic != 0UL &&
                        (it == TG_GUI_CTX_TOPIC_RENAME ||
                         it == TG_GUI_CTX_TOPIC_CLOSE)) {
                        tg_gui_window_topic_change(state, &ctx, &backend,
                                                   menu_topic,
                                                   it == TG_GUI_CTX_TOPIC_CLOSE,
                                                   state->ctx_topic_closed);
                    } else if (ci >= 0 && ci < state->chat_count &&
                        it == TG_GUI_CTX_CHAT_REMOVE) {
                        tg_gui_window_remove_chat(state, ctx.window, ci,
                                                       &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_SHOW_HIDDEN) {
                        (void)tg_gui_session_show_hidden(
                            state->chats[ci].peer_id_hi,
                            state->chats[ci].peer_id_lo);
                        if (ci == state->selected_chat) {
                            /* Reloaded from the server: hidden messages
                               were only ever left out of the transcript. */
                            tg_gui_window_open_selection(state, ci, &backend);
                        }
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_HIDDEN_MESSAGES_SHOWN_AGAIN));
                    } else if (it == TG_GUI_CTX_LIST_ARCHIVE) {
                        /* Back to chats, in the Archive's row menu. */
                        tg_gui_window_show_archive(state, &backend,
                                                   !state->archive_view);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               state->chats[ci].contact_row &&
                               (it == TG_GUI_CTX_CONTACT_OPEN ||
                                it == TG_GUI_CTX_CHAT_CONTACT ||
                                it == TG_GUI_CTX_CHAT_BLOCK)) {
                        tg_gui_window_contact_row(state, &ctx, ci, it,
                                                  &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_LEAVE) {
                        tg_gui_window_leave_chat(state, ctx.window, ci,
                                                 &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_BLOCK) {
                        tg_gui_window_block_chat(state, ctx.window, ci,
                                                 &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_CONTACT) {
                        tg_gui_window_contact_chat(state, &ctx, ci,
                                                   &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_READ) {
                        int want_unread = !(state->chats[ci].unread > 0 ||
                                            state->chats[ci].unread_mark);
                        int mrc;

                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_MARKING));
                        tg_gui_window_paint(state, &backend);
                        mrc = tg_gui_session_mark_unread(
                            state->chats[ci].index, want_unread, stdout);
                        state->nav_chat = -1;
                        tg_gui_window_copy(
                            state->status, sizeof(state->status),
                            mrc != 0 ? TG_STR(MSG_ST_COULD_NOT_CHANGE_IT_NETWORK)
                                     : (want_unread ? TG_STR(MSG_ST_MARKED_AS_UNREAD)
                                                    : TG_STR(MSG_ST_MARKED_AS_READ)));
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_ARCHIVE) {
                        int want = state->archive_view ? 0 : 1;
                        int arc;

                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           want ? TG_STR(MSG_ST_ARCHIVING)
                                                : TG_STR(MSG_ST_BRINGING_IT_BACK));
                        tg_gui_window_paint(state, &backend);
                        arc = tg_gui_session_set_archived(
                            state->chats[ci].index, want, stdout);
                        state->nav_chat = -1;
                        if (arc != 0) {
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_COULD_NOT_MOVE_THE_CHAT));
                        } else if (!want &&
                                   tg_gui_session_archived_count() == 0) {
                            /* The last one left the Archive: nothing to
                               show there any more. */
                            tg_gui_window_show_archive(state, &backend, 0);
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_BACK_IN_YOUR_CHATS));
                        } else {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                want ? TG_STR(MSG_ST_ARCHIVED_CHATS_MENU_ARCHIVED_CHATS)
                                     : TG_STR(MSG_ST_BACK_IN_YOUR_CHATS));
                        }
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_PIN) {
                        int want = state->chats[ci].pinned ? 0 : 1;
                        int prc;

                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           want ? TG_STR(MSG_ST_PINNING) : TG_STR(MSG_ST_UNPINNING));
                        tg_gui_window_paint(state, &backend);
                        prc = tg_gui_session_set_pinned(state->chats[ci].index,
                                                        want, stdout);
                        tg_gui_window_copy(
                            state->status, sizeof(state->status),
                            prc == 0 ? (want ? TG_STR(MSG_ST_PINNED_TO_THE_TOP)
                                             : TG_STR(MSG_ST_UNPINNED))
                                     : (prc == 1
                                            ? TG_STR(MSG_ST_TOO_MANY_PINNED_CHATS_UNPIN)
                                            : TG_STR(MSG_ST_COULD_NOT_CHANGE_THE_PIN)));
                        state->chat_scroll_to_sel = 1;
                    } else if (ci >= 0 && ci < state->chat_count &&
                               (it == TG_GUI_CTX_CHAT_MUTE ||
                                it == TG_GUI_CTX_CHAT_RING ||
                                it == TG_GUI_CTX_CHAT_SOUND ||
                                it == TG_GUI_CTX_CHAT_DEFAULT_SOUND)) {
                        tg_gui_notify_override value;
                        const tg_gui_chat *chat = &state->chats[ci];
                        int changed = 1;

                        tg_gui_notify_override_get(state->notify_override_path,
                            chat->peer_id_hi, chat->peer_id_lo, &value);
                        if (it == TG_GUI_CTX_CHAT_MUTE) {
                            changed = tg_gui_window_toggle_mute(
                                state, ctx.window, &backend, chat, &value);
                        } else if (it == TG_GUI_CTX_CHAT_RING && chat->is_group) {
                            value.choice = value.choice == TG_GUI_NOTIFY_RING ?
                                TG_GUI_NOTIFY_DEFAULT : TG_GUI_NOTIFY_RING;
                        } else if (it == TG_GUI_CTX_CHAT_SOUND) {
                            changed = tg_gui_window_pick_file(state,
                                ctx.window, TG_STR(MSG_W_NOTIFICATION_SOUND), value.sound,
                                sizeof(value.sound));
                        } else if (it == TG_GUI_CTX_CHAT_DEFAULT_SOUND) {
                            value.sound[0] = '\0';
                        }
                        (void)mkdir("data", 0777);
                        if (changed && tg_gui_notify_override_set(
                                state->notify_override_path, chat->peer_id_hi,
                                chat->peer_id_lo, &value) != 0) {
                            tg_gui_window_copy(state->status,
                                sizeof(state->status),
                                TG_STR(MSG_ST_COULD_NOT_SAVE_THIS_CHAT));
                        }
                        if (changed && it == TG_GUI_CTX_CHAT_SOUND) {
                            tg_gui_notify_sound(value.sound);
                        }
                    } else if (it == TG_GUI_CTX_FILE_PLAY && m != 0 &&
                               m->has_document && m->playable &&
                               m->id != 0UL) {
                        tg_gui_window_video_play(state, &backend, m->id);
                    } else if ((it == TG_GUI_CTX_FILE_OPEN ||
                                it == TG_GUI_CTX_FILE_SHOW) &&
                               m != 0 && m->has_document && m->id != 0UL) {
                        tg_gui_window_file_open(state, ctx.window, &backend,
                                                m->id,
                                                it == TG_GUI_CTX_FILE_SHOW);
                    } else if (it == TG_GUI_CTX_SELECT && m != 0 &&
                               !m->is_system && m->id != 0UL) {
                        /* Select: this message is the first chosen; the
                           clicks that follow choose the others. */
                        tg_gui_pick_begin(state, mi);
                        tg_gui_window_copy(state->status,
                            sizeof(state->status),
                            TG_STR(MSG_ST_CLICK_TO_SELECT_SHIFT_CLICK));
                    } else if (it == TG_GUI_CTX_TRANSLATE && m != 0 &&
                               m->id != 0UL) {
                        tg_gui_window_translate(state, ctx.window, &backend,
                                                m);
                    } else if (it == TG_GUI_CTX_COMMENTS && m != 0 &&
                               m->id != 0UL) {
                        tg_gui_window_open_comments(state, &backend, m->id);
                    } else if (it == TG_GUI_CTX_KEYS && m != 0 &&
                               m->id != 0UL) {
                        /* Buttons...: the bot's buttons take the menu,
                           read from Telegram as they are now. */
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_READING_THE_BUTTONS));
                        tg_gui_window_paint(state, &backend);
                        state->poll_mask = 0UL;
                        state->poll_multiple = 0;
                        state->poll_item_count = tg_gui_session_keys(
                            m->id, &state->poll_items[0][0],
                            TG_GUI_POLL_ITEM_LEN, TG_GUI_POLL_ITEMS_MAX,
                            stdout);
                        if (state->poll_item_count > 0) {
                            state->ctx_react = 0;
                            state->ctx_poll = 2;
                            state->ctx_visible = 1;
                            state->ctx_hover = -1;
                            state->ctx_w = tg_gui_context_menu_measure(
                                state, &backend);
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status), "");
                        } else {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                state->poll_item_count == 0
                                    ? TG_STR(MSG_ST_NO_BUTTONS_ANY_MORE)
                                    : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                            state->poll_item_count = 0;
                        }
                    } else if (was_poll == 2 && m != 0 && m->id != 0UL &&
                               it >= TG_GUI_CTX_POLL_FIRST &&
                               it < TG_GUI_CTX_POLL_FIRST +
                                        state->poll_item_count) {
                        tg_gui_window_key_press(state, ctx.window, &backend,
                                                it - TG_GUI_CTX_POLL_FIRST);
                    } else if (it == TG_GUI_CTX_POLL && m != 0 &&
                               m->id != 0UL) {
                        /* Vote...: the poll's answers take the menu. */
                        int multiple = 0;

                        state->poll_mask = 0UL;
                        state->poll_item_count = tg_gui_session_poll_choices(
                            m->poll_id_hi, m->poll_id_lo, 0UL, &multiple,
                            &state->poll_items[0][0], TG_GUI_POLL_ITEM_LEN,
                            TG_GUI_POLL_ITEMS_MAX);
                        state->poll_multiple = multiple;
                        if (state->poll_item_count > 0) {
                            state->ctx_react = 0;
                            state->ctx_poll = 1;
                            state->ctx_visible = 1;
                            state->ctx_hover = -1;
                            state->ctx_w = tg_gui_context_menu_measure(
                                state, &backend);
                        } else {
                            tg_gui_window_copy(state->status,
                                sizeof(state->status),
                                TG_STR(MSG_ST_OPEN_THE_CHAT_AGAIN_TO));
                        }
                    } else if (was_poll == 1 && m != 0 && m->id != 0UL &&
                               it >= TG_GUI_CTX_POLL_FIRST &&
                               it < TG_GUI_CTX_POLL_FIRST +
                                        state->poll_item_count) {
                        unsigned long bit =
                            1UL << (it - TG_GUI_CTX_POLL_FIRST);

                        if (state->poll_multiple) {
                            /* Several answers: the mark turns, the menu
                               stays for the next one and for Send vote. */
                            int multiple = 0;

                            state->poll_mask ^= bit;
                            state->poll_item_count =
                                tg_gui_session_poll_choices(
                                    m->poll_id_hi, m->poll_id_lo,
                                    state->poll_mask, &multiple,
                                    &state->poll_items[0][0],
                                    TG_GUI_POLL_ITEM_LEN,
                                    TG_GUI_POLL_ITEMS_MAX);
                            if (state->poll_item_count > 0) {
                                state->ctx_poll = 1;
                                state->ctx_visible = 1;
                            }
                        } else {
                            tg_gui_window_poll_vote(state, &backend, m, bit);
                        }
                    } else if (was_poll == 1 && m != 0 && m->id != 0UL &&
                               it == TG_GUI_CTX_POLL_SEND) {
                        if (state->poll_mask == 0UL) {
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_CHOOSE_AT_LEAST_ONE_ANSWER));
                            state->ctx_poll = 1;
                            state->ctx_visible = 1;
                        } else {
                            tg_gui_window_poll_vote(state, &backend, m,
                                                    state->poll_mask);
                        }
                    } else if (it == TG_GUI_CTX_POLL_RETRACT && m != 0 &&
                               m->id != 0UL) {
                        tg_gui_window_poll_vote(state, &backend, m, 0UL);
                    } else if (it == TG_GUI_CTX_MSG_SENDER && m != 0 &&
                               m->id != 0UL) {
                        /* A private chat with who wrote this message. */
                        char why[48];
                        int src;

                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_OPENING_THE_CHAT));
                        tg_gui_window_paint(state, &backend);
                        tg_gui_chat_touched = 1;
                        src = tg_gui_session_message_sender(m->id, why,
                                                            sizeof(why),
                                                            stdout);
                        if (src == 0) {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                        } else if (src == 1) {
                            char line[96]; /* cut on the copy */

                            tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                                    why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status), line);
                        } else {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                src == 3 ? TG_STR(MSG_ST_THERE_IS_NOBODY_TO_WRITE)
                                         : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                        }
                    } else if (it == TG_GUI_CTX_POLL_STOP && m != 0 &&
                               m->id != 0UL &&
                               (m->poll_id_hi != 0UL ||
                                m->poll_id_lo != 0UL)) {
                        tg_gui_window_poll_stop(state, ctx.window, &backend,
                                                m);
                    } else if (it == TG_GUI_CTX_POLL_VOTERS && m != 0 &&
                               m->id != 0UL &&
                               (m->poll_id_hi != 0UL ||
                                m->poll_id_lo != 0UL)) {
                        tg_gui_window_poll_voters(state, ctx.window,
                                                  &backend, m);
                    } else if (it == TG_GUI_CTX_REACT && m != 0 &&
                               !m->is_system && m->id != 0UL) {
                        /* A group or a channel may allow only some
                           reactions: offer those (asked once per chat). */
                        tg_reactions_allowed allowed;
                        int choices;

                        (void)tg_gui_session_allowed_reactions(&allowed,
                                                               stdout);
                        choices = tg_gui_react_set_choices(state, &allowed);
                        if (choices == TG_GUI_REACT_CHOICES_OK) {
                            state->ctx_react = 1;
                            state->ctx_visible = 1;
                            state->ctx_hover = -1;
                            state->ctx_w = tg_gui_context_menu_measure(
                                state, &backend);
                        } else {
                            tg_gui_window_copy(state->status,
                                sizeof(state->status),
                                choices == TG_GUI_REACT_CHOICES_NONE
                                    ? TG_STR(MSG_ST_THIS_CHAT_DOES_NOT_ALLOW)
                                    : TG_STR(MSG_ST_THIS_CHAT_ALLOWS_ONLY_REACTIONS));
                        }
                    } else if (it == TG_GUI_CTX_REACT_MORE && m != 0 &&
                               !m->is_system && m->id != 0UL) {
                        /* The arrow: the same chooser, now with every
                           reaction the chat allows. */
                        state->react_all = 1;
                        state->ctx_react = 1;
                        state->ctx_visible = 1;
                        state->ctx_hover = -1;
                        state->ctx_w = tg_gui_context_menu_measure(state,
                                                                   &backend);
                    } else if (it >= TG_GUI_CTX_REACTION_FIRST &&
                               tg_gui_react_choice_at(state,
                                   it - TG_GUI_CTX_REACTION_FIRST) != 0UL &&
                               m != 0 && !m->is_system && m->id != 0UL) {
                        state->ctx_react = 0;
                        (void)tg_gui_session_react(m->id,
                            tg_gui_react_choice_at(state,
                                it - TG_GUI_CTX_REACTION_FIRST), stdout);
                    } else if (it == TG_GUI_CTX_REPLY && m != 0 && !m->is_system &&
                        m->id != 0UL) {
                        state->in_sel_active = 0;
                        state->reply_to_id = m->id;
                        tg_gui_window_copy(state->reply_sender,
                                           sizeof(state->reply_sender),
                                           m->sender);
                        /* A selection dragged in THIS message: the reply
                           quotes it, and the bar shows the part quoted. */
                        (void)tg_gui_reply_quote_take(state, mi);
                        tg_gui_strip_markers(state->reply_snippet,
                                           sizeof(state->reply_snippet),
                                           state->reply_quote_id != 0UL
                                               ? state->reply_quote
                                               : m->text);
                        state->edit_to_id = 0UL;
                        state->search_active = 0;
                        state->msg_search_active = 0;
                        state->composing = 1;
                        state->input_caret = (int)strlen(state->input);
                        state->cursor_on = 1;
                        caret_ticks = 0;
                        tg_gui_window_copy(state->status, sizeof(state->status),
                                           state->reply_quote_id != 0UL
                                               ? TG_STR(MSG_ST_REPLY_QUOTING_ENTER_SENDS)
                                               : TG_STR(MSG_ST_REPLY_ENTER_SENDS_ESC_CANCELS));
                    } else if (it == TG_GUI_CTX_EDIT && m != 0 &&
                               (state->in_sel_active = 0, 1) &&
                               (m->is_own ||
                                tg_gui_open_chat_is_self(state)) &&
                               m->id != 0UL) {
                        /* Edit mode: pre-fill the composer with the message text;
                           the next ENTER routes to editMessage (edit_to_id).
                           The people it names by name are read first, so
                           that the edit names them again as theirs. */
                        (void)tg_gui_session_edit_begin(m->id, stdout);
                        state->edit_to_id = m->id;
                        state->reply_to_id = 0UL;
                        state->reply_sender[0] = '\0';
                        state->reply_snippet[0] = '\0';
                        /* With its markers, so that the styles are sent
                           again; plain when they cannot be. */
                        tg_gui_window_copy(
                            state->status, sizeof(state->status),
                            tg_gui_edit_text(state, m->text, state->input,
                                             sizeof(state->input))
                                ? TG_STR(MSG_ST_EDITING_ENTER_SAVES_ESC_CANCELS)
                                : TG_STR(MSG_ST_EDITING_SAVING_CHANGES_THE_FORMATTING));
                        state->search_active = 0;
                        state->msg_search_active = 0;
                        state->composing = 1;
                        state->input_caret = (int)strlen(state->input);
                        state->cursor_on = 1;
                        caret_ticks = 0;
                    } else if (it == TG_GUI_CTX_WHO_READ && m != 0 &&
                               m->id != 0UL) {
                        tg_gui_window_who_read(state, ctx.window, &backend,
                                               m);
                    } else if (it == TG_GUI_CTX_DELETE && m != 0 &&
                               !m->is_system && m->id != 0UL) {
                        unsigned long del_id = m->id;
                        const char *other = 0;

                        /* The menu leaves the screen before the question. */
                        tg_gui_window_paint(state, &backend);
                        if (tg_gui_window_chat_is_private(state, &other)) {
                            /* A chat with one person: any message of it,
                               for both or for this account alone. */
                            int both = tg_gui_amiga_ask_both_sides(
                                ctx.window, TG_STR(MSG_RQ_DELETE_MESSAGE),
                                TG_STR(MSG_RQ_DELETE_THIS_MESSAGE), other);

                            if (both >= 0 &&
                                tg_gui_session_delete_list(&del_id, 1, both,
                                                           stdout) != 0) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_COULD_NOT_DELETE_THIS_MESSAGE));
                            }
                        } else if ((m->is_own ||
                                    tg_gui_open_chat_is_self(state)) &&
                                   tg_gui_amiga_confirm_delete(
                                       ctx.window,
                                       tg_gui_open_chat_is_self(state)) !=
                                       0) {
                            (void)tg_gui_session_delete(del_id, stdout);
                        }
                    } else if (it == TG_GUI_CTX_HIDE && m != 0 &&
                               !m->is_own && !m->is_system && m->id != 0UL) {
                        tg_gui_window_copy(state->status,
                            sizeof(state->status),
                            tg_gui_session_hide(m->id, stdout) == 0
                                ? TG_STR(MSG_ST_MESSAGE_HIDDEN_THE_CHAT_S)
                                : TG_STR(MSG_ST_COULD_NOT_HIDE_THIS_MESSAGE));
                    } else if (it == TG_GUI_CTX_DOWNLOAD && m != 0 &&
                               m->has_document && m->id != 0UL) {
                        unsigned long dl_id = m->id;
                        int drc;

                        /* 0.0.8 1b: ARM the download and return to the loop;
                           the pump below moves one chunk per turn, so the
                           window keeps living (type, switch chats, receive)
                           while the file streams in. */
                        if (tg_gui_session_transfer_busy()) {
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
                            tg_gui_window_paint(state, &backend);
                        } else if ((drc = tg_gui_session_transfer_start_download(
                                        dl_id, stdout)) == 0) {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                TG_STR(MSG_ST_DOWNLOADING_ESC_CANCELS));
                            tg_gui_window_paint(state, &backend);
                        } else {
                            /* Failed before the first chunk (not in cache,
                               foreign DC, downloads/ not writable): the same
                               final lines as ever, reason via the session. */
                            tg_gui_window_transfer_finished(
                                state, &backend, 1, drc,
                                tg_gui_session_last_transfer_error());
                        }
                    } else if (it == TG_GUI_CTX_SAVE_PHOTO && m != 0 &&
                               m->has_photo &&
                               (m->photo_id_hi != 0UL ||
                                m->photo_id_lo != 0UL)) {
                        tg_gui_photo_save_begin(
                            state, ctx.window, &backend, &photo_save,
                            m->photo_id_hi, m->photo_id_lo);
                    } else if (it == TG_GUI_CTX_MSG_PIN && m != 0 &&
                               !m->is_system && m->id != 0UL) {
                        char why[48];
                        int want = !state->ctx_msg_pinned;
                        int kind = tg_gui_session_chat_kind(
                            tg_gui_session_current_peer_index());
                        const char *other = 0;
                        int wide = 0;
                        int prc = 0;

                        /* How to pin: in a chat with one person for both
                           or for this account alone, in a group or a
                           channel with or without telling the members.
                           Unpinning, and Saved Messages, ask nothing. */
                        if (want &&
                            tg_gui_window_chat_is_private(state, &other)) {
                            tg_gui_window_paint(state, &backend);
                            wide = tg_gui_amiga_ask_both_sides(
                                ctx.window, TG_STR(MSG_RQ_PIN_MESSAGE),
                                TG_STR(MSG_W_PIN_THIS_MESSAGE), other);
                        } else if (want && kind > 0) {
                            struct EasyStruct pes;
                            LONG pick;

                            tg_gui_window_paint(state, &backend);
                            pes.es_StructSize =
                                (ULONG)sizeof(struct EasyStruct);
                            pes.es_Flags = 0UL;
                            pes.es_Title = (APTR)TG_STR(MSG_RQ_PIN_MESSAGE);
                            pes.es_TextFormat =
                                (APTR)TG_STR(MSG_RQ_PIN_THIS_MESSAGE_FOR_EVERYONE);
                            pes.es_GadgetFormat =
                                (APTR)TG_STR(MSG_RQ_PIN_AND_NOTIFY_PIN_QUIETLY);
                            pick = tg_gui_amiga_easyreq_args(ctx.window,
                                                             &pes);
                            wide = pick == 1 ? 1 : (pick == 2 ? 0 : -1);
                        }
                        if (wide < 0) {
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_NOT_PINNED));
                            tg_gui_window_paint(state, &backend);
                            prc = -1;
                        } else {
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               want ? TG_STR(MSG_ST_PINNING)
                                                    : TG_STR(MSG_ST_UNPINNING));
                            tg_gui_window_paint(state, &backend);
                            prc = tg_gui_session_pin_message_as(
                                m->id, want, wide, why, sizeof(why), stdout);
                        }
                        if (prc < 0) {
                            /* cancelled: said above */
                        } else if (prc == 0) {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                !want ? TG_STR(MSG_ST_UNPINNED)
                                      : (kind == 0
                                             ? (wide ? TG_STR(MSG_ST_PINNED_FOR_BOTH)
                                                     : TG_STR(MSG_ST_PINNED_FOR_YOU_ONLY))
                                             : (wide
                                                    ? TG_STR(MSG_ST_PINNED_MEMBERS_NOTIFIED)
                                                    : TG_STR(MSG_ST_PINNED_FOR_EVERYONE))));
                        } else if (prc == 1) {
                            /* CHAT_ADMIN_REQUIRED and its kin: only who
                               may pin here can. */
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                want ? TG_STR(MSG_ST_TELEGRAM_REFUSED_YOU_CANNOT_PIN)
                                     : TG_STR(MSG_ST_TELEGRAM_REFUSED_YOU_CANNOT_UNPIN));
                        } else {
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                        }
                        /* The bar has the message already (or has let go
                           of it): shown now, not at the next answer. */
                        tg_gui_window_paint(state, &backend);
                    } else if (it == TG_GUI_CTX_COPY && m != 0 &&
                               m->text[0] != '\0') {
                        static char ctxsel[TG_GUI_MSG_TEXT_MAX];
                        const char *src = m->text;

                        /* A dragged selection in THIS message wins over the
                           whole text. */
                        if (state->sel_active && state->sel_msg == mi &&
                            tg_gui_selection_get(state, ctxsel,
                                                 sizeof(ctxsel))) {
                            src = ctxsel;
                        }
                        state->selected_msg = mi; /* keep the row highlighted */
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           tg_gui_clip_write_text(src)
                                               ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                                               : TG_STR(MSG_ST_COPY_FAILED));
                        tg_gui_window_paint(state, &backend);
                    } else if (it == TG_GUI_CTX_FORWARD_SAVED && m != 0 &&
                               !m->is_system && m->id != 0UL) {
                        unsigned long forward_id = m->id;
                        int frc = tg_gui_session_forward(
                            forward_id, TG_GUI_SAVED_PEER_INDEX, stdout);

                        if (frc == 0) {
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                TG_STR(MSG_ST_FORWARDED_TO_SAVED_MESSAGES));
                        } else {
                            const char *why =
                                tg_gui_session_last_action_error();
                            if (why != 0 && why[0] != '\0') {
                                tg_locale_format(state->status, sizeof(state->status), TG_STR(MSG_ST_FORWARD_FAILED_30S), why);
                            } else {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_COULD_NOT_FORWARD_MESSAGE));
                            }
                        }
                        tg_gui_window_paint(state, &backend);
                    } else if (it == TG_GUI_CTX_FORWARD_TO && m != 0 &&
                               !m->is_system && m->id != 0UL) {
                        tg_gui_window_begin_forward_pick(state, &backend,
                                                         m->id);
                    } else if (it == TG_GUI_CTX_SENDFILE) {
                        /* Chat-level action (not tied to the clicked message):
                           send a file to the open chat, same as the menubar
                           "Send file..." item. The menu leaves the screen
                           before the requester opens. */
                        tg_gui_window_paint(state, &backend);
                        tg_gui_window_send_file(state, ctx.window, &backend);
                    } else if (it == TG_GUI_CTX_SENDPHOTO) {
                        /* Its photo twin, so both ways of sending sit where
                           the conversation is instead of only in the menus. */
                        tg_gui_window_paint(state, &backend);
                        tg_gui_window_send_photo(state, ctx.window, &backend);
                    } else if (it == TG_GUI_CTX_POLL_NEW) {
                        /* The paperclip's third item. */
                        tg_gui_window_paint(state, &backend);
                        if (tg_gui_window_create_poll(state, ctx.window,
                                                      &backend)) {
                            session_dirty = 1; /* the poll shows it */
                        }
                    } else if (it == TG_GUI_CTX_SEND_LATER) {
                        tg_gui_window_paint(state, &backend);
                        tg_gui_window_send_later(state, &ctx, &backend);
                    } else if (it == TG_GUI_CTX_SCHEDULED) {
                        tg_gui_window_scheduled(state, &backend, ctx.line_h);
                    } else if (it == TG_GUI_CTX_STICKER ||
                               it == TG_GUI_CTX_GIF) {
                        tg_gui_window_media(state, &backend, ctx.line_h,
                                            it == TG_GUI_CTX_GIF);
                    } else if (it == TG_GUI_CTX_LOCATION) {
                        tg_gui_window_paint(state, &backend);
                        if (tg_gui_window_location(state, &ctx)) {
                            session_dirty = 1;
                        }
                    } else if (it == TG_GUI_CTX_RESEND && m != 0 &&
                               m->id != 0UL) {
                        if (tg_gui_window_resend(state, m)) {
                            session_dirty = 1;
                        }
                    } else if ((was_poll == 5 || was_poll == 6) &&
                               it >= TG_GUI_CTX_POLL_FIRST &&
                               it < TG_GUI_CTX_POLL_FIRST +
                                        state->poll_item_count) {
                        if (tg_gui_window_media_pick(
                                state, ctx.window, &backend,
                                it - TG_GUI_CTX_POLL_FIRST, was_poll == 6)) {
                            session_dirty = 1;
                        }
                    } else if (was_poll == 4 &&
                               it >= TG_GUI_CTX_POLL_FIRST &&
                               it < TG_GUI_CTX_POLL_FIRST +
                                        state->poll_item_count) {
                        tg_gui_window_folder_pick(state, &backend,
                                                  it - TG_GUI_CTX_POLL_FIRST);
                    } else if (was_poll == 3 &&
                               it >= TG_GUI_CTX_POLL_FIRST &&
                               it < TG_GUI_CTX_POLL_FIRST +
                                        state->poll_item_count) {
                        tg_gui_window_paint(state, &backend);
                        tg_gui_window_scheduled_pick(
                            state, ctx.window, &backend,
                            it - TG_GUI_CTX_POLL_FIRST);
                    }
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == SELECTUP) {
                    state->in_drag_armed = 0;
                    if (state->sel_press_armed) {
                        state->sel_press_armed = 0;
                        if (!state->sel_active &&
                            tg_gui_session_is_open() && !state->in_search &&
                            !state->forward_pick_active) {
                            /* Plain click (never dragged). A single click just
                               SELECTS/highlights the bubble; a second click on
                               the SAME bubble within the system double-click
                               interval opens the reply. The press-time ID must
                               match, so a transcript shift between press and
                               release cannot aim the gesture at another
                               message. */
                            int mi = state->sel_press_msg;

                            if (mi >= 0 && mi < state->message_count) {
                                const tg_gui_message *m = &state->messages[mi];

                                if (!m->is_system && m->id != 0UL &&
                                    m->id == state->sel_press_id) {
                                    char clicked_url[256];
                                    int dbl = (dbl_last_id != 0UL &&
                                               dbl_last_id == m->id &&
                                               DoubleClick(dbl_last_secs,
                                                           dbl_last_micros,
                                                           dbl_press_secs,
                                                           dbl_press_micros));

                                    /* A click on a message whose spoiler
                                       is covered opens the spoiler, and is
                                       nothing else. */
                                    if (tg_gui_message_reveal_spoiler(
                                            &state->messages[mi])) {
                                        dbl_last_id = 0UL; /* never a reply */
                                        tg_gui_window_copy(
                                            state->status,
                                            sizeof(state->status),
                                            TG_STR(MSG_ST_SPOILER_SHOWN));
                                        tg_gui_window_paint(state, &backend);
                                        continue;
                                    }
                                    /* A click ON A LINK beats select/reply:
                                       open it in the browser, or copy it to
                                       the clipboard when no OpenURL/URLOpen
                                       command is around (0.0.8). */
                                    if (state->sel_press_char >= 0 &&
                                        tg_gui_url_at(m,
                                                      state->sel_press_char,
                                                      clicked_url,
                                                      sizeof(clicked_url))) {
                                        dbl_last_id = 0UL; /* never a reply */
                                        if (tg_gui_window_open_tme(
                                                state, &backend,
                                                clicked_url)) {
                                            /* a chat on Telegram: opened
                                               here, not in the browser */
                                        } else if (tg_gui_link_app_only(
                                                       clicked_url)) {
                                            tg_gui_window_copy(
                                                state->status,
                                                sizeof(state->status),
                                                TG_STR(MSG_ST_ONLY_TELEGRAM_S_APPS_OPEN));
                                        } else if (tg_platform_open_url(
                                                clicked_url) == 0) {
                                            tg_gui_window_copy(
                                                state->status,
                                                sizeof(state->status),
                                                TG_STR(MSG_ST_OPENING_URL_IN_THE_BROWSER));
                                        } else if (tg_gui_clip_write_text(
                                                       clicked_url)) {
                                            tg_gui_window_copy(
                                                state->status,
                                                sizeof(state->status),
                                                TG_STR(MSG_ST_URL_COPIED_NO_OPENURL_COMMAND));
                                        } else {
                                            tg_gui_window_copy(
                                                state->status,
                                                sizeof(state->status),
                                                TG_STR(MSG_ST_COULD_NOT_OPEN_THE_URL));
                                        }
                                        tg_gui_window_paint(state, &backend);
                                        continue;
                                    }
                                    if (dbl) {
                                        /* Double-click = reply to this bubble. */
                                        dbl_last_id = 0UL; /* consume the pair */
                                        state->in_sel_active = 0;
                                        state->selected_msg = mi;
                                        state->reply_to_id = m->id;
                                        tg_gui_window_copy(
                                            state->reply_sender,
                                            sizeof(state->reply_sender),
                                            m->sender);
                                        tg_gui_strip_markers(
                                            state->reply_snippet,
                                            sizeof(state->reply_snippet),
                                            m->text);
                                        state->search_active = 0;
                                        state->msg_search_active = 0;
                                        state->composing = 1;
                                        state->input_caret =
                                            (int)strlen(state->input);
                                        state->cursor_on = 1;
                                        caret_ticks = 0;
                                        tg_gui_window_copy(
                                            state->status,
                                            sizeof(state->status),
                                            TG_STR(MSG_ST_REPLY_ENTER_SENDS_ESC_CANCELS));
                                        tg_gui_window_paint(state, &backend);
                                    } else {
                                        /* Single click = select/highlight;
                                           record it so the next click can pair
                                           into a double-click. */
                                        dbl_last_secs = dbl_press_secs;
                                        dbl_last_micros = dbl_press_micros;
                                        dbl_last_id = m->id;
                                        state->selected_msg = mi;
                                        tg_gui_window_copy(
                                            state->status,
                                            sizeof(state->status),
                                            TG_STR(MSG_ST_SELECTED_DOUBLE_CLICK_TO_REPLY));
                                        tg_gui_window_paint(state, &backend);
                                    }
                                }
                            }
                        } else {
                            /* Drag finished: keep the text selection, tell how
                               to use it. Not a click -> break any double-click
                               pairing. */
                            dbl_last_id = 0UL;
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_SELECTED_A_C_COPIES));
                            tg_gui_window_paint(state, &backend);
                        }
                    }
                    state->sb_drag = 0;
                    if (state->drag_src >= 0) {
                        if (!state->drag_active) {
                            /* CLICK (never crossed the threshold): open the chat,
                               same logic that used to run on SELECTDOWN. */
                            int hit = state->drag_src;

                            state->search_active = 0;
                            state->msg_search_active = 0;
                            if (state->composing) {
                                /* The text stays: it becomes the draft of
                                   the chat being left (the session saves
                                   it when another chat opens). */
                                state->composing = 0;
                                state->history_pos = -1;
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                            }
                            if (hit >= 0 && hit < state->chat_count &&
                                hit != state->selected_chat) {
                                tg_gui_window_open_selection(state, hit, &backend);
                            } else if (hit >= 0 && hit == state->selected_chat &&
                                       state->forum_open &&
                                       !tg_gui_topics_listed(state)) {
                                /* the open forum's row again: its topics
                                   come back, the topic stays open */
                                (void)tg_gui_session_topics_show(stdout);
                                tg_gui_window_paint(state, &backend);
                            } else {
                                tg_gui_window_paint(state, &backend);
                            }
                        } else {
                            /* DRAG: reorder. Map the cursor to an insert-before
                               target, convert to a final 0-based destination row,
                               persist + reproject if it actually moves. */
                            int target = tg_gui_chat_drop_target(
                                state, ctx.line_h, state->drag_cur_y);
                            int src = state->drag_src;
                            int dest = (target > src) ? (target - 1) : target;

                            /* The drag ends HERE, before the repaint: painted
                               with it still armed, the row that took the
                               dragged one's place kept the "lifted" tint next
                               to the open chat, two rows lit after the drop. */
                            state->drag_src = -1;
                            state->drag_active = 0;
                            if (dest < 0) {
                                dest = 0;
                            }
                            if (dest >= state->chat_count) {
                                dest = state->chat_count - 1;
                            }
                            if (dest != src && state->chats[src].pinned &&
                                state->chats[dest].pinned &&
                                !state->archive_view) {
                                /* Among the pins (the drop target keeps a
                                   pin there): the order is Telegram's. */
                                int mrc = tg_gui_session_move_pin(src,
                                                                  dest);

                                state->nav_chat = -1;
                                if (mrc == 0) {
                                    /* the new order at once, then Telegram */
                                    tg_gui_window_copy(state->status,
                                                       sizeof(state->status),
                                                       TG_STR(MSG_ST_MOVING_THE_PIN));
                                    tg_gui_window_paint(state, &backend);
                                    mrc = tg_gui_session_send_pins(stdout);
                                }
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    mrc == 2 ? TG_STR(MSG_ST_COULD_NOT_MOVE_THE_PIN)
                                             : TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                            } else if (dest != src &&
                                !state->chats[src].pinned &&
                                !state->chats[dest].pinned &&
                                state->chats[src].index !=
                                    TG_GUI_SAVED_PEER_INDEX &&
                                state->chats[dest].index !=
                                    TG_GUI_SAVED_PEER_INDEX &&
                                state->chats[src].index !=
                                    TG_GUI_ARCHIVE_MORE_INDEX &&
                                state->chats[dest].index !=
                                    TG_GUI_ARCHIVE_MORE_INDEX) {
                                /* Hidden rows are absent from the sidebar, so
                                   use each visible row's stable cache index. */
                                (void)tg_gui_session_reorder_chat(
                                    state->chats[src].index,
                                    state->chats[dest].index, stdout);
                                /* The rows were renumbered: an arrow focus
                                   would now sit on another chat. */
                                state->nav_chat = -1;
                            }
                            tg_gui_window_paint(state, &backend);
                        }
                        state->drag_src = -1;
                        state->drag_active = 0;
                    }
                } else if (msg_code == SELECTDOWN && state->mb_w > 0 &&
                           hx >= state->mb_x &&
                           hx < state->mb_x + state->mb_w &&
                           hy >= state->mb_y &&
                           hy < state->mb_y + state->mb_h &&
                           tg_gui_session_is_open() &&
                           !state->ctx_visible && !state->emoji_active) {
                    /* The "@" button: the oldest unread message that
                       mentions the user, shown as a search hit is. */
                    int mrc;

                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_LOADING_THE_MENTION));
                    tg_gui_window_paint(state, &backend);
                    mrc = tg_gui_session_next_mention(stdout);
                    older_exhausted = 0;
                    older_cooldown = 0;
                    tg_gui_window_copy(
                        state->status, sizeof(state->status),
                        mrc > 0 ? (state->unread_mentions > 0
                                       ? TG_STR(MSG_ST_A_MENTION_CLICK_FOR_THE)
                                       : TG_STR(MSG_ST_THE_LAST_UNREAD_MENTION))
                                : (mrc == 0 ? TG_STR(MSG_ST_NO_UNREAD_MENTIONS_LEFT)
                                            : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK)));
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == SELECTDOWN && state->pin_h > 0 &&
                           state->pinned_id != 0UL &&
                           hx >= state->pin_x &&
                           hx < state->pin_x + state->pin_w &&
                           hy >= state->pin_y &&
                           hy < state->pin_y + state->pin_h &&
                           tg_gui_session_is_open() &&
                           !state->ctx_visible && !state->emoji_active) {
                    /* The pinned bar: show the chat around that message,
                       highlighted, as a search hit is shown. */
                    int prc;

                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_LOADING_THE_PINNED_MESSAGE));
                    tg_gui_window_paint(state, &backend);
                    prc = tg_gui_session_jump_to_message(state->pinned_id,
                                                         stdout);
                    older_exhausted = 0;
                    older_cooldown = 0;
                    if (prc > 0 && state->pinned_count > 1 &&
                        state->pinned_count < 100) {
                        char pline[64];

                        tg_locale_format(pline, sizeof(pline), TG_STR(MSG_ST_PINNED_D_OF_D_CLICK),
                                state->pinned_index, state->pinned_count);
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status), pline);
                    } else {
                        tg_gui_window_copy(
                            state->status, sizeof(state->status),
                            prc > 0 ? TG_STR(MSG_ST_THE_PINNED_MESSAGE)
                                    : (prc == 0
                                           ? TG_STR(MSG_ST_THAT_MESSAGE_IS_NO_LONGER)
                                           : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK)));
                    }
                    /* The bar moves on to the one pinned before it. */
                    (void)tg_gui_session_pinned_next();
                    tg_gui_window_paint(state, &backend);
                } else if (msg_code == SELECTDOWN && state->jb_w > 0 &&
                           hx >= state->jb_x &&
                           hx < state->jb_x + state->jb_w &&
                           hy >= state->jb_y &&
                           hy < state->jb_y + state->jb_h) {
                    /* Floating scroll-to-bottom button: jump to the true newest.
                       jb_w == 0 when the painter did not draw it this frame, so a
                       click in that area then falls through to the normal hits. */
                    tg_gui_window_jump_to_bottom(state, &backend,
                                                 &older_exhausted, &older_cooldown);
                } else if (msg_code == SELECTDOWN && state->sb_tr_max > 0 &&
                           hx >= state->sb_tr_x &&
                           hx < state->sb_tr_x + TG_GUI_SCROLLBAR_W &&
                           hy >= state->sb_tr_ty &&
                           hy < state->sb_tr_ty + state->sb_tr_th) {
                    if (hy >= state->sb_tr_ky &&
                        hy < state->sb_tr_ky + state->sb_tr_kh) {
                        state->sb_drag = 2;
                        state->sb_grab_dy = hy - state->sb_tr_ky;
                    } else {
                        int page = state->sb_tr_th;

                        if (page < 1) {
                            page = 1;
                        }
                        if (hy < state->sb_tr_ky) {
                            state->transcript_scroll += page;
                            want_older = 1;
                        } else {
                            state->transcript_scroll -= page;
                            if (state->transcript_scroll < 0) {
                                state->transcript_scroll = 0;
                            }
                        }
                        scroll_dirty = 1;
                    }
                } else if (msg_code == SELECTDOWN && state->sb_list_max > 0 &&
                           hx >= state->sb_list_x &&
                           hx < state->sb_list_x + TG_GUI_SCROLLBAR_W &&
                           hy >= state->sb_list_ty &&
                           hy < state->sb_list_ty + state->sb_list_th) {
                    if (hy >= state->sb_list_ky &&
                        hy < state->sb_list_ky + state->sb_list_kh) {
                        state->sb_drag = 1;
                        state->sb_grab_dy = hy - state->sb_list_ky;
                    } else {
                        int page = state->chat_count - state->sb_list_max;

                        if (page < 1) {
                            page = 1;
                        }
                        if (hy < state->sb_list_ky) {
                            state->chat_scroll -= page;
                            if (state->chat_scroll < 0) {
                                state->chat_scroll = 0;
                            }
                        } else {
                            state->chat_scroll += page;
                        }
                        scroll_dirty = 1;
                    }
                } else if (msg_code == SELECTDOWN) {
                    int hit;

                    if (picked_secs != 0UL &&
                        DoubleClick(picked_secs, picked_micros, msg_secs,
                                    msg_micros)) {
                        /* Second half of a double click on a search result:
                           the list under the pointer is a different one now,
                           so acting on it would open the wrong chat. */
                        picked_secs = 0UL;
                        continue;
                    }
                    picked_secs = 0UL;
                    hit = tg_gui_hit_test(state, ctx.inner_w, ctx.inner_h,
                                          ctx.line_h, hx, hy);
                    /* The emoji panel and its button come first: the cell ids
                       are positive and would otherwise read as chat rows (the
                       0.0.93 field round: the smiley and the cells answered
                       only the right button, this code sat in the MENUDOWN
                       branch). */
                    if (hit >= TG_GUI_HIT_EMOJI_BASE) {
                        /* A cell of the panel: insert that glyph and keep
                           the panel open for the next one. */
                        state->emoji_sel = hit - TG_GUI_HIT_EMOJI_BASE;
                        (void)tg_gui_emoji_pick(state);
                        last_key_time = time(0);
                        state->cursor_on = 1;
                        caret_ticks = 0;
                        tg_gui_window_paint(state, &backend);
                        continue;
                    } else if (hit == TG_GUI_HIT_EMOJI_BUTTON) {
                        /* The smiley between the input and Send toggles the
                           panel; opening it focuses the composer. */
                        if (state->emoji_active) {
                            tg_gui_emoji_close(state);
                        } else {
                            tg_gui_emoji_open(state);
                            state->search_active = 0;
                            state->msg_search_active = 0;
                            state->in_sel_active = 0;
                        }
                        last_key_time = time(0);
                        state->cursor_on = 1;
                        caret_ticks = 0;
                        tg_gui_window_paint(state, &backend);
                        continue;
                    } else if (hit == TG_GUI_HIT_ATTACH_BUTTON) {
                        /* The paperclip opens its menu: Photo, File and,
                           where Telegram takes one, Poll. */
                        tg_gui_emoji_close(state);
                        state->mention_active = 0;
                        if (state->mode == TG_GUI_MODE_CHAT &&
                            tg_gui_session_is_open() &&
                            state->chat_count > 0 &&
                            !tg_gui_window_topic_needed(state, &backend)) {
                            tg_gui_attach_menu_open(state, hx, hy,
                                                    ctx.line_h);
                            state->ctx_w = tg_gui_context_menu_measure(
                                state, &backend);
                        }
                        tg_gui_window_paint(state, &backend);
                        continue;
                    } else if (state->emoji_active &&
                               hit != TG_GUI_HIT_INPUT) {
                        /* Any other press puts the panel away and then acts
                           as usual (a caret click keeps it). */
                        tg_gui_emoji_close(state);
                    }
                    if (hit <= TG_GUI_HIT_PHOTO_BASE) {
                        int mi = TG_GUI_HIT_PHOTO_BASE - hit;

                        if (mi >= 0 && mi < state->message_count &&
                            state->messages[mi].has_photo) {
                            char page_url[256];

                            /* The picture of a link preview stands for the
                               page: the click opens the link, as on the
                               other clients. With no browser to hand it
                               to, it shows the picture as before. */
                            if (state->messages[mi].photo_is_link &&
                                tg_gui_first_url(&state->messages[mi],
                                                 page_url,
                                                 sizeof(page_url)) &&
                                tg_platform_open_url(page_url) == 0) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_OPENING_URL_IN_THE_BROWSER));
                                tg_gui_window_paint(state, &backend);
                                continue;
                            }
                            if (tg_gui_message_is_sticker_still(
                                    &state->messages[mi])) {
                                /* a sticker is its small picture: there
                                   is no larger one for the viewer */
                                continue;
                            }
                            if (tg_gui_photo_viewer_show(
                                    &viewer, &ctx, &state->messages[mi]) == 0) {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_PHOTO_VIEWER_OPEN));
                            } else {
                                tg_gui_window_copy(state->status,
                                                   sizeof(state->status),
                                                   TG_STR(MSG_ST_COULD_NOT_OPEN_THAT_PHOTO));
                            }
                            tg_gui_window_paint(state, &backend);
                        }
                        continue;
                    } else if (hit >= 0 && hit < state->chat_count &&
                               tg_gui_topics_listed(state) &&
                               !state->forward_pick_active) {
                        /* A forum's topic list: a click opens the topic
                           (no reorder drag: the order is Telegram's). */
                        state->search_active = 0;
                        if (state->composing && state->input[0] == '\0') {
                            state->composing = 0;
                        }
                        tg_gui_window_topic_pick(state, hit, &backend, 0);
                        older_exhausted = 0;
                        older_cooldown = 0;
                        picked_secs = msg_secs;   /* swallow the second click */
                        picked_micros = msg_micros;
                    } else if (hit >= 0 && state->in_search &&
                               state->msg_search_active) {
                        tg_gui_window_open_msg_hit(state, &backend, hit,
                                                   &older_exhausted,
                                                   &older_cooldown);
                        picked_secs = msg_secs;   /* swallow the second click */
                        picked_micros = msg_micros;
                    } else if (hit >= 0 && state->in_search) {
                        /* Picker: a normal search opens the result; forwarding
                           caches it as a destination without opening/unhiding. */
                        if (hit < state->chat_count &&
                            state->chats[hit].index ==
                                TG_GUI_ARCHIVE_MORE_INDEX) {
                            tg_gui_window_archive_more(state, &backend, 1);
                        } else if (state->forward_pick_active) {
                            tg_gui_window_forward_online_result(state, &backend,
                                                                hit);
                        } else {
                            state->in_search = 0;
                            state->search_active = 0;
                            state->msg_search_active = 0;
                            state->search_query[0] = '\0';
                            tg_gui_chat_touched = 1;
                            (void)tg_gui_session_search_open_result(hit, stdout);
                            tg_gui_window_copy(
                                state->status, sizeof(state->status),
                                TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                            tg_gui_window_paint(state, &backend);
                        }
                        picked_secs = msg_secs;   /* swallow the second click */
                        picked_micros = msg_micros;
                    } else if (hit >= 0 && state->in_filter &&
                               hit < state->chat_count) {
                        /* Local filter: a click opens the row right away (no
                           reorder drag on a filtered list -- the row order
                           is not the cache order). Index 0 = go online. */
                        if (state->chats[hit].index == 0UL) {
                            tg_gui_window_run_search(state, &backend, 1);
                        } else if (state->forward_pick_active) {
                            tg_gui_window_forward_to_index(
                                state, &backend, state->chats[hit].index,
                                state->chats[hit].name);
                            picked_secs = msg_secs;
                            picked_micros = msg_micros;
                        } else {
                            tg_gui_window_open_by_index(
                                state, &backend, state->chats[hit].index);
                            picked_secs = msg_secs; /* swallow the second click */
                            picked_micros = msg_micros;
                            tg_gui_window_copy(state->status,
                                               sizeof(state->status),
                                               TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
                            tg_gui_window_paint(state, &backend);
                        }
                    } else if (hit >= 0) {
                        /* Press on a chat row: ARM a reorder drag. The open is
                           deferred to SELECTUP -- a press that never crosses the
                           drag threshold opens the chat (click), a press that does
                           reorders the list (drag). drag_src doubles as the flag. */
                        state->drag_src = hit;
                        state->drag_active = 0;
                        state->drag_press_y = hy;
                        state->drag_cur_y = hy;
                    } else if (hit == TG_GUI_HIT_FOLDER) {
                        tg_gui_window_folder_menu(state, &backend,
                                                  ctx.line_h);
                        picked_secs = msg_secs; /* swallow the second click */
                        picked_micros = msg_micros;
                    } else if (hit == TG_GUI_HIT_ARCHIVE) {
                        /* The band: "Archived chats" opens the Archive, as
                           Amiga+A does; over the Archive, "Back to chats"
                           leads back. */
                        tg_gui_window_show_archive(state, &backend,
                                                   !state->archive_view);
                        picked_secs = msg_secs; /* swallow the second click */
                        picked_micros = msg_micros;
                    } else if (hit == TG_GUI_HIT_SEARCH &&
                               tg_gui_session_is_open()) {
                        /* Click the sidebar search box to focus it for typing;
                           F8: the caret lands where you clicked. */
                        int sc;

                        state->composing = 0;
                        state->search_active = 1;
                        last_key_time = time(0);
                        state->cursor_on = 1;
                        caret_ticks = 0;
                        sc = tg_gui_search_click_caret(state, &backend, hx, hy);
                        state->search_caret =
                            (sc >= 0) ? sc : (int)strlen(state->search_query);
                        state->nav_chat = -1; /* the box owns the arrows now */
                        if (state->msg_search_active) {
                            /* Find in chat: back to editing the query. */
                            tg_gui_window_paint(state, &backend);
                        } else {
                        tg_gui_window_copy(
                            state->status, sizeof(state->status),
                            TG_STR(MSG_ST_SEARCH_TYPE_TO_FILTER_YOUR));
                        /* Surfaces the "Browse all chats..." top row right away
                           when the box opens empty (it paints either way). */
                        tg_gui_window_filter_chats(state, &backend);
                        }
                    } else if (hit == TG_GUI_HIT_SEND && state->bot_start &&
                               state->input[0] == '\0' &&
                               state->edit_to_id == 0UL) {
                        /* Send in an empty chat with a bot starts it. */
                        tg_gui_window_bot_start(state, &backend);
                    } else if (hit == TG_GUI_HIT_SEND && state->composing) {
                        state->in_sel_active = 0; /* input is consumed below */
                        if (state->input[0] != '\0') {
                            if (state->edit_to_id != 0UL) {
                                if (!tg_gui_window_save_edit(state)) {
                                    tg_gui_window_copy(
                                        state->status, sizeof(state->status),
                                        tg_gui_window_edit_refused(state));
                                    tg_gui_window_paint(state, &backend);
                                    continue;
                                }
                                state->edit_to_id = 0UL;
                            } else {
                                if (tg_gui_window_send_input(
                                        state,
                                        (msg_qual & (IEQUALIFIER_LSHIFT |
                                                     IEQUALIFIER_RSHIFT)) !=
                                            0) != 0) {
                                    /* Not sent: the text, or what is left
                                       of a long one, stays, and the status
                                       line says why. */
                                    tg_gui_window_paint(state, &backend);
                                    continue;
                                }
                                tg_gui_window_jump_to_bottom(state, &backend,
                                                             &older_exhausted,
                                                             &older_cooldown);
                            }
                            state->input[0] = '\0';
                        }
                        state->input_caret = 0;
                        state->history_pos = -1;
                        state->history_draft[0] = '\0';
                        /* Keep focus in the composer so the next message can be
                           typed without re-clicking; re-prime the caret blink. */
                        state->composing = 1;
                        state->cursor_on = 1;
                        caret_ticks = 0;
                        tg_gui_window_sent_status(state);
                        tg_gui_window_paint(state, &backend);
                    } else if (hit == TG_GUI_HIT_INPUT && state->composing) {
                        /* F8: click places the caret in the composer text.
                           Clicking the composer also drops any transcript
                           message highlight (an active reply keeps its own
                           header). */
                        int cc = tg_gui_input_click_caret(state, &backend, hx,
                                                          hy);
                        int had_sel = (state->selected_msg >= 0);

                        state->selected_msg = -1;
                        dbl_last_id = 0UL;
                        if (cc >= 0) {
                            state->in_sel_active = 0;
                            state->in_drag_armed = 1;
                            state->in_drag_anchor = cc;
                            state->input_caret = cc;
                            state->cursor_on = 1;
                            caret_ticks = 0;
                            tg_gui_window_mention_refresh(state);
                            tg_gui_window_paint(state, &backend);
                        } else if (had_sel) {
                            tg_gui_window_paint(state, &backend);
                        }
                    } else if ((hit == TG_GUI_HIT_INPUT ||
                                hit == TG_GUI_HIT_SEND) &&
                               !state->composing && tg_gui_session_is_open()) {
                        /* Click the input field (or Send) to start composing --
                           leave the search box so only one caret is focused. */
                        state->search_active = 0;
                        state->msg_search_active = 0;
                        state->search_query[0] = '\0';
                        if (state->forward_pick_active) {
                            tg_gui_window_forward_restore(state);
                        } else if (state->in_search || state->in_filter) {
                            /* Abandon the search picker/filter, restore chats. */
                            state->in_search = 0;
                            state->in_filter = 0;
                            tg_gui_session_refresh_chats();
                        }
                        state->composing = 1;
                        state->in_sel_active = 0; /* fresh focus, no ghosts */
                        state->selected_msg = -1; /* clicking to type deselects */
                        dbl_last_id = 0UL;
                        state->input_caret = (int)strlen(state->input);
                        if (hit == TG_GUI_HIT_INPUT) { /* F8: caret at click */
                            int cc = tg_gui_input_click_caret(state, &backend,
                                                              hx, hy);

                            if (cc >= 0) {
                                state->in_sel_active = 0;
                                state->in_drag_armed = 1;
                                state->in_drag_anchor = cc;
                                state->input_caret = cc;
                            }
                        }
                        state->cursor_on = 1;
                        caret_ticks = 0;
                        tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_TYPE_ENTER_SENDS_ESC_CANCELS));
                        tg_gui_window_paint(state, &backend);
                    } else if (hit == TG_GUI_HIT_REPLY_CANCEL) {
                        /* The composer's reply header "X": drop the reply target
                           (composer shrinks, transcript grows back). */
                        state->reply_to_id = 0UL;
                        state->reply_sender[0] = '\0';
                        state->reply_snippet[0] = '\0';
                        tg_gui_window_paint(state, &backend);
                    } else if (hit <= TG_GUI_HIT_MESSAGE_BASE &&
                               hit > TG_GUI_HIT_PHOTO_BASE &&
                               tg_gui_session_is_open() && !state->in_search &&
                               !state->forward_pick_active) {
                        /* Press on a bubble: LATCH it. A drag past the
                           threshold becomes a text selection; a click that
                           never drags keeps the old gesture (reply), executed
                           on SELECTUP -- same defer pattern as the sidebar. */
                        int mi = TG_GUI_HIT_MESSAGE_BASE - hit;

                        if (mi >= 0 && mi < state->message_count &&
                            tg_gui_pick_gutter(state, mi, hx)) {
                            /* In the gutter left of the bubble: Select, as
                               from the message's menu. */
                            state->sel_active = 0;
                            state->sel_press_armed = 0;
                            tg_gui_pick_begin(state, mi);
                            tg_gui_window_copy(state->status,
                                sizeof(state->status),
                                TG_STR(MSG_ST_CLICK_TO_SELECT_SHIFT_CLICK));
                            tg_gui_window_paint(state, &backend);
                        } else if (mi >= 0 && mi < state->message_count) {
                            const tg_gui_message *m = &state->messages[mi];

                            if (!m->is_system && m->id != 0UL) {
                                int repaint = state->sel_active;

                                state->sel_active = 0; /* new press resets */
                                state->sel_press_armed = 1;
                                state->sel_press_msg = mi;
                                state->sel_press_id = m->id;
                                state->sel_press_gen = state->msg_gen;
                                state->sel_press_x = hx;
                                state->sel_press_y = hy;
                                /* Remember this press's time; SELECTUP compares
                                   it with the previous click to spot a double-
                                   click (= reply). */
                                dbl_press_secs = msg_secs;
                                dbl_press_micros = msg_micros;
                                state->sel_press_char =
                                    tg_gui_transcript_char_at(state, &backend,
                                                              ctx.line_h, mi,
                                                              hx, hy);
                                if (repaint) {
                                    tg_gui_window_paint(state, &backend);
                                }
                            }
                        }
                    }
                }
            } else if (msg_class == IDCMP_MOUSEMOVE) {
                if (state->mode == TG_GUI_MODE_CHAT && state->in_drag_armed &&
                    state->composing) {
                    /* Drag inside the input box: grow the composer selection
                       from the press anchor to the char under the pointer. */
                    int hx = (int)mouse_x - ctx.origin_x;
                    int hy = (int)mouse_y - ctx.origin_y;
                    int cc = tg_gui_input_click_caret(state, &backend, hx, hy);

                    if (cc >= 0) {
                        if (!state->in_sel_active &&
                            cc != state->in_drag_anchor) {
                            state->in_sel_active = 1;
                            state->in_sel_anchor = state->in_drag_anchor;
                        }
                        if (state->in_sel_active &&
                            cc == state->in_sel_anchor &&
                            cc == state->input_caret) {
                            state->in_sel_active = 0; /* collapsed on anchor */
                            tg_gui_window_paint(state, &backend);
                        } else if (state->in_sel_active &&
                            cc != state->input_caret) {
                            state->input_caret = cc;
                            if (cc == state->in_sel_anchor) {
                                state->in_sel_active = 0;
                            }
                            tg_gui_window_paint(state, &backend);
                        }
                    }
                }
                if (state->mode == TG_GUI_MODE_CHAT && state->sel_press_armed) {
                    /* Latched press: past a small threshold it becomes a text
                       selection anchored at the press char; every further move
                       extends it (clamped inside the SAME message by the
                       char-at helper). */
                    int hx = (int)mouse_x - ctx.origin_x;
                    int hy = (int)mouse_y - ctx.origin_y;

                    if (!state->sel_active && state->sel_press_char >= 0 &&
                        state->msg_gen == state->sel_press_gen) {
                        int dx = hx - state->sel_press_x;
                        int dy = hy - state->sel_press_y;

                        if (dx > 2 || dx < -2 || dy > 2 || dy < -2) {
                            state->sel_active = 1;
                            state->sel_msg = state->sel_press_msg;
                            state->sel_a = state->sel_press_char;
                            state->sel_b = state->sel_press_char;
                            state->sel_gen_snap = state->msg_gen;
                        }
                    }
                    if (state->sel_active) {
                        long c = tg_gui_transcript_char_at(
                            state, &backend, ctx.line_h, state->sel_msg, hx,
                            hy);

                        if (c >= 0 && c != state->sel_b) {
                            state->sel_b = c;
                            tg_gui_window_paint(state, &backend);
                        }
                    }
                }
                /* Right-button trap follows the pointer: claimed over a real
                   bubble (our context menu), released elsewhere (menu bar).
                   The INTUITICKS handler runs the same check so a dropped move
                   cannot leave it stuck (see tg_gui_window_track_rmbtrap). */
                tg_gui_window_track_rmbtrap(state, &ctx, (int)mouse_x,
                                            (int)mouse_y);
                /* Context-menu hover: highlight the item under the pointer so the
                   user sees which of Reply/Edit/Delete the click will pick.
                   REPORTMOUSE floods moves, so repaint ONLY when the highlighted
                   item actually changes (crossing an item boundary). */
                if (state->ctx_visible) {
                    int hx = (int)mouse_x - ctx.origin_x;
                    int hy = (int)mouse_y - ctx.origin_y;
                    int hv = tg_gui_context_menu_index(state, ctx.inner_w,
                                                       ctx.inner_h, ctx.line_h,
                                                       hx, hy);

                    if (hv != state->ctx_hover) {
                        state->ctx_hover = hv;
                        tg_gui_window_paint_context_menu(state, &backend);
                    }
                }
                /* Scrollbar knob drag: Intuition reports moves while a button is
                   held. Map the cursor to a scroll offset; the painter re-clamps
                   and redraws the knob to match. */
                if (state->sb_drag != 0) {
                    int hy;
                    int nky;
                    int span;

                    hy = (int)mouse_y - ctx.origin_y;
                    if (state->sb_drag == 2) {
                        span = state->sb_tr_th - state->sb_tr_kh;
                        nky = hy - state->sb_grab_dy;
                        if (nky < state->sb_tr_ty) {
                            nky = state->sb_tr_ty;
                        }
                        if (nky > state->sb_tr_ty + span) {
                            nky = state->sb_tr_ty + span;
                        }
                        if (span > 0) {
                            int off_top;

                            off_top = (nky - state->sb_tr_ty) *
                                      state->sb_tr_max / span;
                            state->transcript_scroll =
                                state->sb_tr_max - off_top;
                            if (state->transcript_scroll < 0) {
                                state->transcript_scroll = 0;
                            }
                            /* Dragged the knob to the very top -> page older
                               (the handler gates on transcript_scroll >= max). */
                            want_older = 1;
                        }
                    } else {
                        span = state->sb_list_th - state->sb_list_kh;
                        nky = hy - state->sb_grab_dy;
                        if (nky < state->sb_list_ty) {
                            nky = state->sb_list_ty;
                        }
                        if (nky > state->sb_list_ty + span) {
                            nky = state->sb_list_ty + span;
                        }
                        if (span > 0) {
                            state->chat_scroll = (nky - state->sb_list_ty) *
                                                 state->sb_list_max / span;
                        }
                    }
                    scroll_dirty = 1;
                } else if (state->drag_src >= 0) {
                    /* Row-reorder drag: promote once the gesture passes the
                       click/drag threshold (row_h/2), then track the cursor so the
                       painter redraws the insertion line. Gated on drag_src>=0 so
                       idle pointer motion (REPORTMOUSE is on) never reorders. */
                    int hy = (int)mouse_y - ctx.origin_y;
                    int thresh = tg_gui_navigation_line_height(state, ctx.line_h) + 6;

                    state->drag_cur_y = hy;
                    if (!state->drag_active) {
                        int dy = hy - state->drag_press_y;

                        if (dy < 0) {
                            dy = -dy;
                        }
                        /* Not inside a folder: its order and its pins are
                           the folder's, not the list's. */
                        if (dy >= thresh && state->folder_label[0] == '\0') {
                            state->drag_active = 1;
                        }
                    }
                    if (state->drag_active) {
                        scroll_dirty = 1;
                    }
                }
            }
        }
        TG_GUI_PHASE("after events");
        if (resize_pending && !done && photo_tick && !interactive_event &&
            !tg_gui_window_user_events_pending(&ctx, &viewer)) {
            if (resize_settle_ticks > 0) {
                resize_settle_ticks -= 1;
            }
        }
        if (resize_pending && !done && resize_settle_ticks <= 0) {
            tg_gui_log("resize: rebuild begin");
            tg_gui_amiga_measure_geometry(&ctx);
            tg_gui_amiga_buffer_alloc(&ctx);
            /* The first quiet tick marks release of the live-resize burst.
               Re-enable replay before this one final composition, then keep
               network/decode work out of the same turn. */
            ctx.photo_resize_active = 0;
            photo_resume_turn = 1;
            tg_gui_log("resize: repaint begin");
            tg_gui_window_paint(state, &backend);
            WaitBlit();
            tg_gui_log("resize: repaint done");
            /* NEWSIZE/REFRESH bursts can leave themed AfA/RTG borders with an
               exposed strip even though the client area is current. Ask
               Intuition to redraw its frame once, after the final geometry. */
            RefreshWindowFrame(ctx.window);
            resize_pending = 0;
            tg_gui_log("resize: end");
        }
        /* 0.0.8 punto 1e: Workbench drops. An icon dropped on the window
           arms an upload to the open chat, exactly like Send file... did;
           the pump below then moves it one part per turn. */
        {
            char dropped[TG_GUI_SENDQ_PATH];
            char more_path[TG_GUI_SENDQ_PATH];

            if (tg_platform_console_drop_poll(dropped, sizeof(dropped)) &&
                dropped[0] != '\0') {
                if (state->mode != TG_GUI_MODE_CHAT ||
                    !tg_gui_session_is_open() || state->chat_count <= 0) {
                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_OPEN_A_CHAT_FIRST_THEN_2));
                    tg_gui_window_paint(state, &backend);
                } else if (tg_gui_window_topic_needed(state, &backend)) {
                    /* a forum with no topic open: said in the status line */
                } else if (tg_gui_session_transfer_busy()) {
                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
                    tg_gui_window_paint(state, &backend);
                } else if (tg_platform_console_drop_more(more_path,
                                                         sizeof(more_path))) {
                    /* Several icons dropped together: as if picked together
                       in the requester, photos as albums (after the photo
                       dialog), anything else as albums of files. */
                    int dn = tg_gui_window_drop_queue(dropped, more_path);

                    if (dn > TG_GUI_SENDQ_MAX) {
                        char line[48];

                        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_DROP_AT_MOST_D_FILES),
                                TG_GUI_SENDQ_MAX);
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status), line);
                        tg_gui_window_paint(state, &backend);
                    } else {
                        tg_gui_window_sendq_begin(
                            state, ctx.window, &backend,
                            tg_gui_window_drop_all_photos() ? 1 : 0);
                    }
                } else {
                    int urc;
                    int jpeg_mode;
                    int as_photo;
                    const char *dname = dropped;
                    const char *dp;

                    /* Name the dropped file the moment it lands: a drop on
                       Workbench gives no feedback of its own, so without
                       this the upload started silently and the gesture
                       looked ignored. */
                    for (dp = dropped; *dp != '\0'; ++dp) {
                        if (*dp == '/' || *dp == ':') {
                            dname = dp + 1;
                        }
                    }
                    if (tg_gui_attachment_is_photo(dropped)) {
                        char dropcap[512];

                        jpeg_mode = tg_gui_window_send_photo_dialog(
                            state, &ctx, ctx.window, dropped, dropcap,
                            sizeof(dropcap));
                        if (jpeg_mode != 0) {
                            as_photo = jpeg_mode == 1;
                            urc = as_photo
                                ? tg_gui_session_transfer_start_photo(
                                      dropped, dropcap, stdout)
                                : tg_gui_session_transfer_start_upload(
                                      dropped, dropcap, stdout);
                            if (urc == 0) {
                                state->input[0] = '\0';
                                state->input_caret = 0;
                            }
                        }
                    } else {
                        jpeg_mode = 2;
                        as_photo = 0;
                        urc = tg_gui_session_transfer_start_upload(dropped, 0,
                                                                   stdout);
                    }
                    if (jpeg_mode == 0) {
                        tg_gui_window_copy(state->status,
                                           sizeof(state->status),
                                           TG_STR(MSG_ST_SEND_CANCELLED));
                        tg_gui_window_paint(state, &backend);
                    } else {
                        if (urc == 0) {
                            /* The progress line below carries the name for the
                               whole transfer -- a one-off "Sending X..." here
                               was overwritten by the first pumped step a
                               millisecond later, so the drop still looked
                               ignored (field report). */
                            tg_gui_window_set_transfer_name(dname);
                            if (as_photo &&
                                tg_gui_session_transfer_photo_fallback()) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_PHOTO_OVER_10_MIB_SENDING));
                            } else {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    as_photo ? TG_STR(MSG_ST_SENDING_PHOTO_ESC_CANCELS)
                                             : TG_STR(MSG_ST_SENDING_ESC_CANCELS));
                            }
                            tg_gui_window_paint(state, &backend);
                        } else {
                            /* Same final lines the picker path shows on a
                               failed start (unreadable, too big, empty...). */
                            tg_gui_window_transfer_finished(
                                state, &backend, 2, urc, "");
                        }
                    }
                }
            }
        }
        /* 0.0.8 punto 1b: transfer pump. One bounded step (a single getFile
           chunk or saveFilePart) per loop turn; the Wait() above is skipped
           while a transfer is active, so typing, chat switches and the live
           tick below all interleave with the chunks. The status line tracks
           the percentage (repaint only when the line actually changes, which
           also restores it after a tick overwrote it). */
        if (tg_gui_session_transfer_busy()) {
            int tdir = tg_gui_session_transfer_busy();
            unsigned long tdone = 0UL;
            unsigned long ttotal = 0UL;

            TG_XFER_STOP(TG_XFER_LOOP_US);
            TG_GUI_PHASE("transfer step");
            if (tg_gui_session_transfer_step(&tdone, &ttotal)) {
                TG_XFER_START(TG_XFER_LOOP_US);
                /* Percentage WITHOUT overflowing 32 bits: bytes*100 wraps
                   past 42.9 MB on every 32-bit lane, which sent the figure
                   back to 0 mid-file and climbing again (seen on an 82 MB
                   download). Below that the exact form keeps full
                   precision; above it, divide first. */
                unsigned long percent =
                    (ttotal == 0UL) ? 0UL
                    : (tdone <= 42949672UL) ? (tdone * 100UL) / ttotal
                                            : tdone / (ttotal / 100UL);
                char tline[96];
                time_t xnow = time(0);

                if (percent > 100UL) {
                    percent = 100UL; /* size meta can undercount */
                }
                /* Transfer rate over a rolling window: start the window on
                   the first pumped step, then recompute every 3s so the
                   figure is steady instead of jittering per chunk. */
                if (xfer_mark == (time_t)0 && xnow != (time_t)-1) {
                    xfer_mark = xnow;
                    xfer_bytes = tg_gui_session_transfer_bytes();
                } else if (xnow != (time_t)-1 && xnow > xfer_mark &&
                           (unsigned long)(xnow - xfer_mark) >= 3UL) {
                    unsigned long now_bytes =
                        tg_gui_session_transfer_bytes();

                    if (now_bytes > xfer_bytes) {
                        xfer_kbs = (now_bytes - xfer_bytes) /
                                   ((unsigned long)(xnow - xfer_mark) *
                                    1024UL);
                    }
                    xfer_mark = xnow;
                    xfer_bytes = now_bytes;
                }
                /* status is 48 bytes: keep the line short enough that the
                   rate always fits (the hint loses its "close or"). */
                if (tdir == 2 && tg_gui_xfer_name[0] != '\0') {
                    /* Uploads name the file: that IS the drop feedback, and
                       it stays up for the whole transfer. */
                    if (xfer_kbs > 0UL) {
                        tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_SENDING_20S_LU_LU_KB),
                                tg_gui_xfer_name, percent, xfer_kbs);
                    } else {
                        tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_SENDING_20S_LU_ESC_CANCELS),
                                tg_gui_xfer_name, percent);
                    }
                } else if (xfer_kbs > 0UL) {
                    tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_S_LU_LU_KB_S),
                            tdir == 2 ? TG_STR(MSG_ST_UPLOADING) : TG_STR(MSG_ST_DOWNLOADING), percent,
                            xfer_kbs);
                } else {
                    tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_S_LU_ESC_CANCELS),
                            tdir == 2 ? TG_STR(MSG_ST_UPLOADING) : TG_STR(MSG_ST_DOWNLOADING), percent);
                }
                if (strcmp(state->status, tline) != 0) {
                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       tline);
                    tg_gui_window_paint_status(state, &backend);
                }
            } else {
                char saved[160];
                int trc = tg_gui_session_transfer_end(saved, sizeof(saved));

                xfer_mark = (time_t)0; /* next transfer starts a new window */
                xfer_kbs = 0UL;
                tg_gui_xfer_name[0] = '\0';

                if (tdir == 2 && tg_gui_sendq.count > 0) {
                    /* one of several picked together: the next one starts,
                       or the queue says how it went */
                    tg_gui_window_sendq_ended(state, &backend, trc);
                    session_dirty = 1; /* the poll shows what was sent */
                } else {
                    tg_gui_window_transfer_finished(state, &backend, tdir,
                                                    trc, saved);
                    if (tdir == 2 && trc == 0) {
                        session_dirty = 1; /* the poll shows the sent file */
                    }
                    if (tdir != 2 && tg_gui_play_after != 0UL) {
                        /* the download Play started: now it plays */
                        tg_gui_play_after = 0UL;
                        if (trc == 0 && saved[0] != '\0') {
                            tg_gui_window_play_path(state, &backend, saved);
                        }
                    }
                }
            }
        }
        /* Re-offer visible placeholders before deciding whether work exists.
           This heals a transient network failure without waiting for an
           unrelated repaint. m68k keeps its conservative input deferral;
           faster targets run a full bounded slice immediately even under a
           continuous VNC pointer stream. */
        TG_GUI_PHASE("photo work");
        if (photo_tick) {
            int pending;
            int events_pending;
            int reason;

            tg_gui_photo_reoffer_visible();
            /* Stripped thumbnails are the cheap pass zero, not part of the
               serialized network/JPEG-quality pipe. Drain every visible one
               before choosing whether this tick may spend a background turn. */
            if (!resize_pending && !ctx.photo_resize_active) {
                if (tg_gui_photo_preview_drain_visible(&ctx)) {
                    /* Publish the whole preview tier before a cache/network
                       step can block this event-loop turn. The repaint rebuilds
                       the request list for the quality tier below. */
                    tg_gui_window_paint(state, &backend);
                }
                if (tg_gui_photo_viewer_prepare_preview(&viewer) &&
                    viewer.ctx.window != 0) {
                    tg_gui_photo_viewer_paint(&viewer);
                }
            }
            pending = tg_gui_session_photo_pending() ||
                      tg_gui_photo_decode_pending(&viewer) ||
                      tg_gui_photo_cache_pending() ||
                      tg_gui_window_avatar_pending();
            events_pending = tg_gui_window_user_events_pending(&ctx, &viewer);
            reason = TG_GUI_PHOTO_STALL_NONE;
            if (pending && !done) {
                if (resize_pending || ctx.photo_resize_active) {
                    reason = TG_GUI_PHOTO_STALL_RESIZE;
                } else if (tg_gui_session_transfer_busy()) {
                    reason = TG_GUI_PHOTO_STALL_TRANSFER;
                } else if (photo_resume_turn) {
                    reason = TG_GUI_PHOTO_STALL_RESUME;
                } else if (events_pending) {
                    reason = TG_GUI_PHOTO_STALL_QUEUED_EVENT;
                } else if (interactive_event) {
                    reason = TG_GUI_PHOTO_STALL_INTERACTIVE;
                }
                if (reason == TG_GUI_PHOTO_STALL_NONE ||
                    ((reason == TG_GUI_PHOTO_STALL_INTERACTIVE ||
                      (TG_GUI_PHOTO_FORCE_QUEUED_EVENTS &&
                       reason == TG_GUI_PHOTO_STALL_QUEUED_EVENT)) &&
                     photo_defer_ticks >=
                         TG_GUI_PHOTO_MAX_DEFER_TICKS - 1)) {
                    if (photo_defer_ticks > 0 &&
                        (reason == TG_GUI_PHOTO_STALL_INTERACTIVE ||
                         reason == TG_GUI_PHOTO_STALL_QUEUED_EVENT) &&
                        photo_stall_reason != reason) {
                        tg_gui_photo_stall_diag(reason);
                    }
                    photo_background_turn = 1;
                    photo_defer_ticks = 0;
                    photo_stall_reason = TG_GUI_PHOTO_STALL_NONE;
                } else {
                    if (photo_defer_ticks < TG_GUI_PHOTO_MAX_DEFER_TICKS) {
                        ++photo_defer_ticks;
                    }
                    if (photo_defer_ticks >= TG_GUI_PHOTO_MAX_DEFER_TICKS &&
                        photo_stall_reason != reason) {
                        tg_gui_photo_stall_diag(reason);
                        photo_stall_reason = reason;
                    }
                }
            } else if (!pending) {
                photo_defer_ticks = 0;
                photo_stall_reason = TG_GUI_PHOTO_STALL_NONE;
            }
        }
        /* Avatars a paint had no budget for come first, one per turn, but
           only after TG_GUI_AV_IDLE_SECONDS without input and with no menu or
           popup open: a build holds the loop, and on a stock A1200 typing or
           a context menu stalled behind one. A few at a time, only the chat
           list repaints; once the queue is done, one full paint (which waits
           for a typing pause) shows an avatar in the open chat's header. */
        if (photo_background_turn && tg_gui_window_avatar_pending() &&
            !state->ctx_visible && !state->emoji_active &&
            !state->mention_active && !state->search_active &&
            tg_gui_window_quiet_for(last_input_time,
                                    TG_GUI_AV_IDLE_SECONDS)) {
            if (tg_gui_window_avatar_step()) {
                ++avatars_unpainted;
            }
            if (avatars_unpainted > 0 &&
                (!tg_gui_window_avatar_pending() ||
                 avatars_unpainted >= TG_GUI_AV_STEPS_PER_PAINT)) {
                avatars_unpainted = 0;
                tg_gui_window_paint_sidebar(state, &backend);
                if (!tg_gui_window_avatar_pending()) {
                    session_dirty = 1;
                }
            }
        }
        /* Chats never opened: one avatar JPEG per quiet spell, a few seconds
           apart, so the list trades its blurred thumbs for pictures without
           every chat being opened; the build step above then draws them.
           Not tied to photo_background_turn, which only comes while photo
           or avatar work is queued: this runs when there is none. It waits
           for quiet, no queued input, no menu or typing, and a link that
           answered its last poll. */
        if (!interactive_event && !resize_pending &&
            !ctx.photo_resize_active && !tg_gui_window_avatar_pending() &&
            state->mode == TG_GUI_MODE_CHAT && !state->composing &&
            !state->ctx_visible && !state->emoji_active &&
            !state->mention_active && !state->search_active &&
            tg_gui_session_link_failures() == 0UL &&
            tg_gui_window_quiet_for(last_input_time,
                                    TG_GUI_AV_IDLE_SECONDS) &&
            tg_gui_window_quiet_for(
                last_avatar_prefetch,
                last_avatar_none
                    ? TG_GUI_AV_PREFETCH_GAP_SECONDS
                    : tg_gui_avatar_prefetch_gap(
                          last_avatar_ms,
                          tg_gui_window_av_quick_start(session_boot,
                                                       watch_boot_grace))) &&
            !tg_gui_window_user_events_pending(&ctx, &viewer)) {
            unsigned long av_start = tg_gui_photo_now_ms();
            int av_quick = tg_gui_avatar_prefetch_gap(
                               last_avatar_ms,
                               tg_gui_window_av_quick_start(
                                   session_boot, watch_boot_grace)) == 0UL;

            last_avatar_prefetch = time(0);
            if (tg_gui_session_prefetch_list_avatar(av_quick, stdout)) {
                /* the download dropped the row's old grid: repaint the list
                   so it is built again from the JPEG */
                tg_gui_window_paint_sidebar(state, &backend);
                /* what this one cost, download and drawing: a blink lets
                   the next follow at once, anything more brings the
                   breathing space back */
                last_avatar_ms = tg_gui_photo_elapsed_ms(
                    av_start, tg_gui_photo_now_ms());
                if (last_avatar_ms == 0UL) {
                    last_avatar_ms = 1UL;
                }
                last_avatar_none = 0;
            } else {
                /* nothing to fetch now (the chats' pictures are not known
                   yet, or all are here): look again after the pause, not
                   at every turn of the loop. What the last one cost stays
                   as it was: an empty look says nothing about the speed. */
                last_avatar_none = 1;
            }
        }
        /* Explicit user transfers still win. Otherwise move one bounded cache
           chunk per permitted background turn. */
        if (photo_background_turn &&
            tg_gui_photo_cache_maintenance_tick(state, &viewer)) {
            session_dirty = 1;
        }
        if (photo_background_turn &&
            !tg_gui_photo_disk_cache.clear_pending &&
            tg_gui_session_photo_step(stdout)) {
            session_dirty = 1;
            viewer_dirty = 1;
        }
        if (tg_gui_photo_save_tick(state, ctx.window, &backend, &photo_save)) {
            session_dirty = 1;
        }
        /* Decode only on a permitted background turn. The budget begins at the
           old conservative slice and adapts from measured DateStamp time. A
           fast target may drain several local cache/decode stages inside the
           same ~120 ms envelope; queued input still stops the loop immediately. */
        if (photo_background_turn &&
            !tg_gui_photo_disk_cache.clear_pending) {
            unsigned long turn_start;
            int local_steps;

            turn_start = tg_gui_photo_now_ms();
            local_steps = 0;
            do {
                unsigned long slice_start;
                unsigned long slice_end;
                unsigned long slice_ms;
                unsigned long work_budget;
                unsigned long cache_budget;
                int viewer_used;
                int inline_used;
                int work_kind;

                work_budget = photo_decode_pace.budget;
                cache_budget = photo_cache_pace.budget;
                viewer_used = 0;
                inline_used = 0;
                work_kind = TG_GUI_PHOTO_WORK_NONE;
                slice_start = tg_gui_photo_now_ms();
                if (tg_gui_photo_viewer_decode_tick(
                        &viewer, (unsigned int)work_budget,
                        (int)photo_replay_pace.budget, cache_budget,
                        &viewer_used, &work_kind)) {
                    viewer_dirty = 1;
                }
                if (!viewer_used &&
                    tg_gui_photo_decode_tick(
                        &ctx, (unsigned int)work_budget,
                        (int)photo_replay_pace.budget, cache_budget,
                        &inline_used, &work_kind)) {
                    session_dirty = 1;
                }
                if (!viewer_used && !inline_used) {
                    break;
                }
                slice_end = tg_gui_photo_now_ms();
                slice_ms = tg_gui_photo_elapsed_ms(slice_start, slice_end);
                if (work_kind == TG_GUI_PHOTO_WORK_CACHE) {
                    tg_gui_photo_pace_observe_log(
                        "cache", &photo_cache_pace, slice_ms);
                    photo_fast_wake =
                        photo_cache_pace.budget > photo_cache_pace.minimum ||
                        slice_ms < photo_cache_pace.target_ms;
                } else if (work_kind == TG_GUI_PHOTO_WORK_DECODE) {
                    tg_gui_photo_pace_observe_log(
                        "decode", &photo_decode_pace, slice_ms);
                    photo_fast_wake =
                        photo_decode_pace.budget > photo_decode_pace.minimum ||
                        slice_ms < photo_decode_pace.target_ms;
                } else if (work_kind == TG_GUI_PHOTO_WORK_REPLAY) {
                    tg_gui_photo_pace_observe_log(
                        "replay", &photo_replay_pace, slice_ms);
                    photo_fast_wake =
                        photo_replay_pace.budget > photo_replay_pace.minimum ||
                        slice_ms < photo_replay_pace.target_ms;
                }
                ++local_steps;
                if (!tg_gui_photo_decode_pending(&viewer) ||
                    tg_gui_window_user_events_pending(&ctx, &viewer)) {
                    break;
                }
            } while (local_steps < TG_GUI_PHOTO_LOCAL_STEPS_MAX &&
                     tg_gui_photo_elapsed_ms(turn_start,
                                             tg_gui_photo_now_ms()) <
                         TG_GUI_PHOTO_PACE_TARGET_MS);
        }
        /* Load-older paging: a scroll-up reached the top of the transcript. "Top"
           INCLUDES the case where the whole backlog FITS the window (sb_tr_max==0,
           no scrollbar drawn): a wheel/cursor up there still means "load older",
           otherwise those chats could never page back (the reported bug -- the
           user had to shrink the window to make a scrollbar appear). The post-drain
           transcript_scroll is used so a drag/wheel that lands at the top fires in
           one gesture; the painter clamps it to sb_tr_max, so the >= test means
           "at the top". Synchronous fetch, like open_chat; a small cooldown keeps a
           fast wheel from hammering a slow link. */
        {
            int was_fits = (state->sb_tr_max == 0);
            int at_top = was_fits || (state->transcript_scroll >= state->sb_tr_max);
            if (want_older && !older_exhausted && older_cooldown == 0 && at_top &&
                tg_gui_session_is_open()) {
                /* Let the ring drop its newest tail ONLY when the newest is
                   off-screen (a scrollable transcript scrolled to the top); when
                   everything fits, the newest rows are visible -- never evict
                   them (would also lose their read-receipt state). */
                int got;

                TG_GUI_PHASE("load older");
                got = tg_gui_session_load_older(stdout, state->sb_tr_max > 0);
                if (got > 0) {
                    scroll_dirty = 1;     /* new rows above -> repaint with them */
                    older_cooldown = 2;   /* breather before the next page */
                    if (was_fits) {
                        reveal_older = 1; /* fits-case: scroll to show the older */
                    }
                } else if (got == 0) {
                    older_exhausted = 1;  /* confirmed chat start / buffer full */
                    state->more_above = 0; /* nothing older -> drop the forced bar */
                }
                /* got < 0: transient fetch failure -> do NOT latch; retry later. */
            }
        }
        /* Heartbeat fired? Run the SAME poll the INTUITICKS path runs (same
           cadence guard via last_session_poll, same composing-idle deferral).
           The scheduler below re-arms it at the heartbeat or photo-work rate.
           This is what keeps reception alive while the window is
           inactive; when it is active the shared time guard prevents any
           double-polling. */
        TG_GUI_PHASE("heartbeat");
        if (timer_ok && timer_pending &&
            CheckIO((struct IORequest *)timer_req) != 0) {
            (void)WaitIO((struct IORequest *)timer_req);
            timer_pending = 0;
            if (!done && state->mode == TG_GUI_MODE_CHAT) {
                tg_gui_window_poll_session(
                    state, session_boot, watch_seconds,
                    watch_boot_seconds, watch_boot_grace,
                    last_key_time, &last_receive_drain,
                    &last_session_poll, &session_dirty, &header_dirty);
            }
        }
        /* Telegram closed the session for good: said once, with the new
           login on offer. */
        if (!done && !closed_asked && state->mode == TG_GUI_MODE_CHAT &&
            tg_gui_session_closed_reason()[0] != '\0') {
            closed_asked = 1;
            if (tg_gui_window_session_closed(ctx.window, state)) {
                done = 1;
            } else {
                session_dirty = 1;
            }
        }
        /* The notice named a newer version: the update is offered once,
           when the user is not typing. */
        if (!done && tg_gui_update_offer && !state->composing &&
            state->mode == TG_GUI_MODE_CHAT) {
            tg_gui_update_offer = 0;
            if (tg_gui_window_update_offer(ctx.window, state, &backend,
                                           !state->update_auto)) {
                done = 1;
            } else {
                session_dirty = 1;
            }
        }
        /* While keys are flowing, a slow network-driven repaint waits for a
           typing pause (TG_GUI_COMPOSE_PAINT_DEFER_MS); a scroll, like every
           direct user action, still paints at once. */
        {
            int typing_now = 0;

            if (state->composing &&
                full_paint_ms > TG_GUI_COMPOSE_PAINT_DEFER_MS) {
                time_t pnow = time(0);
                unsigned long pause = TG_GUI_COMPOSE_PAINT_IDLE_SECONDS +
                                      full_paint_ms / 1000UL;

                if (pause > TG_GUI_COMPOSE_PAINT_IDLE_MAX) {
                    pause = TG_GUI_COMPOSE_PAINT_IDLE_MAX;
                }
                typing_now = pnow != (time_t)-1 && pnow >= last_key_time &&
                             (unsigned long)(pnow - last_key_time) < pause;
            }
            TG_GUI_PHASE("paint decide");
            if (session_dirty && !scroll_dirty && typing_now) {
                paint_deferred = 1;
            } else if (session_dirty || scroll_dirty ||
                       (paint_deferred && !typing_now)) {
                unsigned long paint_start = tg_gui_photo_now_ms();

                tg_gui_window_paint(state, &backend);
                full_paint_ms = tg_gui_photo_elapsed_ms(
                    paint_start, tg_gui_photo_now_ms());
                paint_deferred = 0;
                header_dirty = 0; /* the full paint drew the header too */
            }
            /* A typing line alone redraws just the header, at once even while
               keys flow: it costs next to nothing. */
            if (header_dirty) {
                tg_gui_window_paint_header(state, &backend);
            }
        }
        if (viewer_dirty && viewer.ctx.window != 0) {
            tg_gui_photo_viewer_paint(&viewer);
        }
        /* New-message notification: the title counts the news from other
           chats, and the first of a run beeps while the window is behind. */
        tg_gui_window_notify_turn(&notify_ui, state, ctx.window,
                                  viewer.ctx.window, own_scr != 0);
        TG_GUI_PHASE("turn end");
        /* A fits-window load left the older rows above the pinned-newest view: if
           it now overflows, scroll to the top to reveal them (the paint above
           refreshed sb_tr_max). If it still fits, they are already on screen. */
        if (reveal_older && state->sb_tr_max > 0) {
            state->transcript_scroll = state->sb_tr_max;
            tg_gui_window_paint(state, &backend);
        }
        /* Re-arm paging once the user scrolls back off the top of a SCROLLABLE
           transcript. When everything fits (sb_tr_max==0) there is no off-top to
           return to, so the latch persists until the chat is reopened -- correct,
           because with the tri-state return only a real chat-start sets it (a
           transient fetch failure returns < 0 and never latches). */
        if (state->sb_tr_max > 0 &&
            state->transcript_scroll < state->sb_tr_max) {
            older_exhausted = 0;
        }
        /* A (re)opened chat -- every open path moves selected_chat (F-keys, a row
           click, a search result) -- starts paging fresh, including the fits-case
           where the off-top re-arm above can never fire. */
        if (state->selected_chat != prev_selected) {
            older_exhausted = 0;
            older_cooldown = 0;
            prev_selected = state->selected_chat;
        }
        /* Fast measured slices keep a 150 ms wake while local photo work is
           pending. Once a slow machine settles at the conservative floor, or
           the queue empties, return to the original two-second heartbeat. */
        if (timer_ok) {
            int photo_pending_now;
            int want_fast_timer;

            photo_pending_now = tg_gui_session_photo_pending() ||
                                tg_gui_photo_decode_pending(&viewer) ||
                                tg_gui_photo_cache_pending();
            if (!photo_pending_now) {
                photo_fast_wake = 0;
            }
            want_fast_timer = tg_gui_photo_cache_pending() ||
                              (photo_pending_now && photo_fast_wake);
            if (timer_pending && timer_fast != want_fast_timer) {
                AbortIO((struct IORequest *)timer_req);
                (void)WaitIO((struct IORequest *)timer_req);
                timer_pending = 0;
            }
            if (!timer_pending) {
                TG_GUI_PHASE("timer arm");
                tg_gui_timer_arm(timer_req, want_fast_timer);
                timer_pending = 1;
                timer_fast = want_fast_timer;
            }
        }
    }

#if defined(TG_DIAG_FREEZE)
    tg_gui_diag_leave();
#endif
    tg_net_set_break_check(0); /* it looks at this window's queue */
    tg_gui_break_window = 0;
    tg_platform_gui_drop_disarm(); /* before the window goes away */
    /* The viewer is a visitor on the same screen. Close it before releasing
       shared pens, the CyberGraphX interface or a private application screen. */
    tg_gui_photo_viewer_close(&viewer);
    tg_gui_popup_close(&notify_ui.popup);
    /* Window going away with a transfer still running (menu Quit, iconify,
       Amiga+Q): cancel and unwind it -- end() closes the file (removing a
       partial download) so session_close finds the engine idle. */
    if (tg_gui_session_transfer_busy()) {
        tg_gui_session_transfer_cancel();
        (void)tg_gui_session_transfer_end(0, 0UL);
        tg_gui_play_after = 0UL;
    }
    tg_gui_window_sendq_close(); /* and the files still waiting their turn */
    /* Quit or iconify: the account is no longer online from here. */
    if (tg_gui_session_presence_online()) {
        (void)tg_gui_session_presence(0, stdout);
    }
    /* Detach + free the menu strip before the window goes away. */
    if (menu != 0) {
        ClearMenuStrip(ctx.window);
        FreeMenus(menu);
        menu = 0;
    }
    if (vi != 0) {
        FreeVisualInfo(vi);
        vi = 0;
    }
    /* Heartbeat teardown: abort any in-flight request BEFORE freeing (a
       firing request after DeleteIORequest is a guaranteed crash). */
    if (timer_ok) {
        if (timer_pending) {
            AbortIO((struct IORequest *)timer_req);
            (void)WaitIO((struct IORequest *)timer_req);
            timer_pending = 0;
        }
        CloseDevice((struct IORequest *)timer_req);
        timer_ok = 0;
    }
    if (timer_req != 0) {
        DeleteIORequest((struct IORequest *)timer_req);
        timer_req = 0;
    }
    if (timer_port != 0) {
        DeleteMsgPort(timer_port);
        timer_port = 0;
    }
    tg_gui_amiga_buffer_free(&ctx); /* free the off-screen double-buffer */
    tg_gui_log("window: releasing pens");
    tg_gui_amiga_release_pens(&ctx, cmap);
    tg_gui_amiga_close_cybergraphics();
    tg_gui_window_save_geom(ctx.inner_w, ctx.inner_h,
                            (int)ctx.window->LeftEdge,
                            (int)ctx.window->TopEdge, want_own);
    tg_gui_log("window: CloseWindow");
    CloseWindow(ctx.window);
    ctx.window = 0;
    if (own_scr != 0) {
        /* Private screen, our window was the only one -> CloseScreen succeeds
           deterministically; the bounded retry is purely defensive (leak
           rather than hang if something impossible keeps it open). */
        int scr_tries = 0;

        while (CloseScreen(own_scr) == FALSE && scr_tries < 10) {
            Delay(10);
            ++scr_tries;
        }
        if (scr_tries >= 10) {
            puts("gui window: own screen close blocked (leaked)");
        }
        own_scr = 0;
    }
    if (wbn_close != 0) {
        /* the window is gone: let the reset go ahead, and come back after
           (after Ctrl-C the program ends here instead) */
        ReplyMsg(wbn_close);
        wbn_close = 0;
        if (done == 4) {
            tg_gui_wbn_park(); /* gives way to Ctrl-C too */
            if ((SetSignal(0L, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0UL) {
                tg_gui_log("window: Ctrl-C while the Workbench was away");
                done = 1;
            }
        }
    }
    tg_gui_wbn_end();
    tg_gui_amiga_close_core_libs();
    tg_gui_log("window: libraries closed");
    /* 2 = iconified (park on AppIcon), 3 = reopen (own-screen toggle, or
       after a Workbench reset). */
    return (done == 2) ? 2 : (done == 3 || done == 4) ? 3 : 0;
}

/* While parked, pushes are read on every heartbeat, at most this many
   frames each; the full network tick (the open chat, read receipts, the
   getDifference backstop) runs less often than with the window open. */
#define TG_GUI_PARK_FRAMES 4
#define TG_GUI_PARK_TICK_SECONDS 10UL

/* AddAppIcon's label: a const char * on AROS, a UBYTE * on MorphOS, a
   STRPTR elsewhere. */
#if defined(__AROS__)
#define TG_GUI_APPICON_TEXT(text) ((const char *)(text))
#elif defined(__MORPHOS__) || defined(__MORPHOS)
#define TG_GUI_APPICON_TEXT(text) ((UBYTE *)(text))
#else
#define TG_GUI_APPICON_TEXT(text) ((STRPTR)(text))
#endif

/* A new label for the parked AppIcon: Workbench takes a new text only with
   the icon added again. `shown` holds the label and stays valid while the
   icon lives (AROS keeps the pointer). Returns the icon now showing, 0 when
   none could be added; a double-click on the old one sets *clicked. */
static struct AppIcon *tg_gui_appicon_relabel(struct AppIcon *icon,
                                              struct MsgPort *port,
                                              struct DiskObject *dobj,
                                              char *shown, int *clicked)
{
    struct AppIcon *fresh;
    struct Message *m;

    TG_GUI_POPUP_TRACE("AppIcon relabel begin");
#if defined(__AROS__)
    /* Wanderer knows an AppIcon by its address and keeps the label it read
       first, and one removed and added again comes back at the same
       address: the new one goes in before the old one goes. */
    fresh = AddAppIcon(0UL, 0UL, TG_GUI_APPICON_TEXT(shown), port, 0, dobj,
                       TAG_DONE);
    if (fresh == 0) {
        TG_GUI_POPUP_TRACE("AppIcon relabel failed");
        return icon; /* the old label stays */
    }
    RemoveAppIcon(icon);
#else
    /* Removed first, so the new one takes the old one's place. */
    RemoveAppIcon(icon);
    fresh = AddAppIcon(0UL, 0UL, TG_GUI_APPICON_TEXT(shown), port, 0, dobj,
                       TAG_DONE);
#endif
    while ((m = GetMsg(port)) != 0) {
        ReplyMsg(m); /* a double-click on the old one still counts */
        *clicked = 1;
    }
    TG_GUI_POPUP_TRACE("AppIcon relabel end");
    return fresh;
}

/* Iconified park: an AppIcon on Workbench (our own shipped icon when
   loadable, the default tool icon otherwise); a double-click -- or a
   Ctrl-C break -- wakes us. Returns 1 to reopen the window, 0 to quit.
   Everything is opened lazily and torn down before returning. Unless the
   new-message setting is Off the client keeps reading the network while
   parked: the label counts the news, "Amigram (3)", the beep and the
   pop-up come as with the window open, and a double-click or a click on the
   pop-up reopens the window on the chat with the news. With the setting Off
   the park stays what it was: this task, its stack and the AppIcon, asleep. */
static int tg_gui_window_iconify_wait(tg_gui_state *state)
{
    struct MsgPort *port = 0;
    struct DiskObject *dobj = 0;
    struct AppIcon *icon = 0;
    struct Message *m;
    struct MsgPort *timer_port = 0;
    tg_gui_timereq *timer_req = 0;
    tg_gui_notify_ui ui;
    char label[40];
    char shown[40];
    time_t last_tick;
    int timer_ok = 0;
    int timer_pending = 0;
    int core_libs = 0;
    int live = 0;
    int done = 0;
    int reopen = 0;

    memset(&ui, 0, sizeof(ui));
    WorkbenchBase = OpenLibrary((CONST_STRPTR)"workbench.library", 36L);
    IconBase = OpenLibrary((CONST_STRPTR)"icon.library", 36L);
#if defined(__amigaos4__)
    if (WorkbenchBase != 0) {
        IWorkbench = (struct WorkbenchIFace *)GetInterface(WorkbenchBase,
                                                           "main", 1L, 0);
    }
    if (IconBase != 0) {
        IIcon = (struct IconIFace *)GetInterface(IconBase, "main", 1L, 0);
    }
    if (IWorkbench == 0 || IIcon == 0) {
        goto out;
    }
#endif
    if (WorkbenchBase == 0 || IconBase == 0) {
        goto out;
    }
    port = CreateMsgPort();
    if (port == 0) {
        goto out;
    }
    /* Our own program icon (Amigram.info) so the AppIcon shows the
       Telegram image, not a generic tool icon. The pre-0.0.6 name was
       "TelegramGUI"; after the rename that file no longer ships, so this used to
       miss and fall through to GetDefDiskObject (the generic icon seen on OS4). */
    dobj = GetDiskObject((STRPTR)"PROGDIR:" TG_APP_NAME);
    if (dobj == 0) {
        dobj = GetDefDiskObject(WBTOOL);
    }
    if (dobj == 0) {
        goto out;
    }
    dobj->do_CurrentX = NO_ICON_POSITION;
    dobj->do_CurrentY = NO_ICON_POSITION;
    /* Reading on while parked wants Intuition for the beep and the pop-up,
       and the heartbeat; any of them missing leaves the old quiet park. */
    if (state != 0 && state->notify_mode != TG_GUI_NOTIFY_OFF &&
        state->mode == TG_GUI_MODE_CHAT && tg_gui_session_is_open()) {
        core_libs = tg_gui_amiga_open_core_libs();
        timer_port = CreateMsgPort();
        if (timer_port != 0) {
            timer_req = (tg_gui_timereq *)CreateIORequest(
                timer_port, sizeof(tg_gui_timereq));
        }
        if (core_libs && timer_req != 0 &&
            OpenDevice((CONST_STRPTR)"timer.device", UNIT_VBLANK,
                       (struct IORequest *)timer_req, 0) == 0) {
            timer_ok = 1;
            live = 1;
        }
    }
    if (live) {
        tg_gui_timer_arm(timer_req, 0);
        timer_pending = 1;
        ui.seen_seq = state->notify_seq;
        state->notify_away = 1;
        tg_gui_notify_icon_label(state, label, sizeof(label));
        tg_gui_log("window: parked, reading on");
    } else {
        tg_gui_window_copy(label, sizeof(label), TG_APP_NAME);
    }
    memcpy(shown, label, sizeof(shown));
    icon = AddAppIcon(0UL, 0UL, TG_GUI_APPICON_TEXT(shown), port, 0, dobj,
                      TAG_DONE);
    last_tick = time(0);
    while (icon != 0 && !done) {
        ULONG wait_mask = (1UL << port->mp_SigBit) | SIGBREAKF_CTRL_C;
        ULONG sigs;

        if (timer_ok) {
            wait_mask |= 1UL << timer_port->mp_SigBit;
        }
        wait_mask |= tg_gui_popup_sigmask(&ui.popup);
        wait_mask |= tg_gui_rexx_sigmask();
        sigs = Wait(wait_mask);
        if ((sigs & SIGBREAKF_CTRL_C) != 0UL) {
            break; /* a clean quit */
        }
        /* ARexx commands, the window parked: SHOW and OPEN bring it back. */
        {
            struct Message *rxm;
            static char rx_arg[TG_GUI_REXX_ARG_MAX];
            int rx_code;
            int rx_quit = 0;

            while ((rxm = tg_gui_rexx_get(&rx_code, rx_arg,
                                          sizeof(rx_arg))) != 0) {
                long rx_rc = 0L;
                int rx_sent = 0;

                if (state != 0 && tg_gui_rexx_common(state, rxm, rx_code,
                                                     rx_arg, &rx_sent)) {
                    continue;
                }
                if (rx_code == TG_GUI_REXX_SHOW) {
                    reopen = 1;
                    done = 1;
                } else if (rx_code == TG_GUI_REXX_OPEN) {
                    int row = (state != 0 && state->mode == TG_GUI_MODE_CHAT)
                                  ? tg_gui_chat_by_name(state, rx_arg) : -1;

                    if (row < 0) {
                        rx_rc = 5L;
                    } else {
                        /* The window opens that chat as it comes up, the
                           way a click on a pop-up does. */
                        state->notify_open_pending = 1;
                        state->notify_open_hi = state->chats[row].peer_id_hi;
                        state->notify_open_lo = state->chats[row].peer_id_lo;
                        reopen = 1;
                        done = 1;
                    }
                } else if (rx_code == TG_GUI_REXX_QUIT) {
                    rx_quit = 1;
                } else if (rx_code != TG_GUI_REXX_HIDE) {
                    rx_rc = 10L;
                }
                tg_gui_rexx_reply(rxm, rx_rc);
            }
            if (rx_quit) {
                tg_gui_log("arexx: quit");
                break; /* a clean quit, as Ctrl-C */
            }
        }
        while ((m = GetMsg(port)) != 0) {
            ReplyMsg(m); /* the double-click */
            reopen = 1;
            done = 1;
        }
        if (tg_gui_popup_drain(&ui.popup) && !done) {
            state->notify_open_pending = 1;
            state->notify_open_hi = ui.popup.peer_hi;
            state->notify_open_lo = ui.popup.peer_lo;
            reopen = 1;
            done = 1;
        }
        if (done || !timer_ok || !timer_pending ||
            CheckIO((struct IORequest *)timer_req) == 0) {
            continue;
        }
        (void)WaitIO((struct IORequest *)timer_req);
        timer_pending = 0;
        {
            unsigned long interval = TG_GUI_PARK_TICK_SECONDS;
            time_t now;
            int frames;

            for (frames = 0; frames < TG_GUI_PARK_FRAMES; ++frames) {
                if (!tg_gui_session_receive_pending(stdout)) {
                    break;
                }
            }
            if (interval < tg_gui_tick_backoff_seconds()) {
                interval = tg_gui_tick_backoff_seconds();
            }
            now = time(0);
            if (now != (time_t)-1 &&
                (now < last_tick ||
                 (unsigned long)(now - last_tick) >= interval)) {
                last_tick = now;
                (void)tg_gui_session_tick(stdout);
                tg_gui_tick_after(&last_tick, interval);
            }
        }
        /* Parked, the user can be on any screen: the beep flashes them all,
           the pop-up goes to the Workbench where the AppIcon is. */
        tg_gui_notify_news(&ui, state, 1, 0);
        tg_gui_popup_expire(&ui.popup, state);
        /* The label counts the news. */
        tg_gui_notify_icon_label(state, label, sizeof(label));
        if (strcmp(label, shown) != 0) {
            int clicked = 0;

            memcpy(shown, label, sizeof(shown));
            icon = tg_gui_appicon_relabel(icon, port, dobj, shown, &clicked);
            if (clicked) {
                reopen = 1;
                done = 1;
            }
            if (icon == 0) {
                /* No AppIcon any more: the window beats a lost client. */
                tg_gui_log("window: AppIcon label update failed, reopening");
                reopen = 1;
                done = 1;
            }
        }
        if (!done) {
            tg_gui_timer_arm(timer_req, 0);
            timer_pending = 1;
        }
    }
    /* A double-click with news waiting brings the window back on them. */
    if (reopen && state != 0 && state->notify_mode != TG_GUI_NOTIFY_OFF &&
        !state->notify_open_pending &&
        tg_gui_notify_pick(state, &state->notify_open_hi,
                           &state->notify_open_lo)) {
        state->notify_open_pending = 1;
    }
    tg_gui_popup_close(&ui.popup);
    if (icon != 0) {
        RemoveAppIcon(icon);
        while ((m = GetMsg(port)) != 0) {
            ReplyMsg(m);
        }
    }
    if (timer_ok) {
        if (timer_pending) {
            AbortIO((struct IORequest *)timer_req);
            (void)WaitIO((struct IORequest *)timer_req);
        }
        CloseDevice((struct IORequest *)timer_req);
    }
    if (timer_req != 0) {
        DeleteIORequest((struct IORequest *)timer_req);
    }
    if (timer_port != 0) {
        DeleteMsgPort(timer_port);
    }
    if (core_libs) {
        tg_gui_amiga_close_core_libs();
    }
    if (state != 0) {
        state->notify_away = 0; /* the window decides again once it is up */
    }
out:
    if (dobj != 0) {
        FreeDiskObject(dobj);
    }
    if (port != 0) {
        DeleteMsgPort(port);
    }
#if defined(__amigaos4__)
    if (IIcon != 0) {
        DropInterface((struct Interface *)IIcon);
        IIcon = 0;
    }
    if (IWorkbench != 0) {
        DropInterface((struct Interface *)IWorkbench);
        IWorkbench = 0;
    }
#endif
    if (IconBase != 0) {
        CloseLibrary(IconBase);
        IconBase = 0;
    }
    if (WorkbenchBase != 0) {
        CloseLibrary(WorkbenchBase);
        WorkbenchBase = 0;
    }
    return reopen;
}

int tg_gui_run_window(tg_gui_state *state)
{
    if (state == 0) {
        return 2;
    }
    state->notify_override_path = TG_GUI_NOTIFY_OVERRIDE_FILE;
    /* Ctrl-C is ours from here: the window loops quit on it with the full
       teardown. The C library's own check ended the program from inside a
       stdio call and left the window on the screen with nobody behind it. */
    tg_platform_break_own();
    tg_gui_emoji_preferences_load("data/telegram-emoji.txt",
                                  &state->emoji_enabled, &state->emoji_explicit);
    {
        int emoticons_explicit = 0;

        state->emoticon_replace = 1;
        tg_gui_emoji_preferences_load(TG_GUI_EMOTICON_FILE,
                                      &state->emoticon_replace,
                                      &emoticons_explicit);
        state->emoticon_undo_at = -1;
    }
    {
        int markdown_explicit = 0;

        state->markdown = 1;
        tg_gui_emoji_preferences_load(TG_GUI_MARKDOWN_FILE, &state->markdown,
                                      &markdown_explicit);
    }
    {
        /* "is typing..." for the others is a small request every few
           seconds of writing: on by default where that costs nothing, off
           on a 68k, where each one holds the keyboard for a moment. */
        int typing_explicit = 0;

#if defined(__m68k__)
        state->typing_send = 0;
#else
        state->typing_send = 1;
#endif
        tg_gui_emoji_preferences_load(TG_GUI_TYPING_FILE, &state->typing_send,
                                      &typing_explicit);
    }
    {
        int previews_explicit = 0;

        state->list_previews = 1;
        tg_gui_emoji_preferences_load(TG_GUI_PREVIEWS_FILE,
                                      &state->list_previews,
                                      &previews_explicit);
        tg_gui_session_set_previews(state->list_previews);
    }
    /* Sticker pictures: the choice saved, when there is one. The
       machine's own default (off below the 68040) and the look for a WEBP
       datatype wait for the window, with the other adaptive defaults. */
    state->stickers = 1;
    tg_gui_emoji_preferences_load(TG_GUI_STICKERS_FILE, &state->stickers,
                                  &state->stickers_explicit);
    state->stickers_default_resolved = 0;
    state->sticker_can = 0;
    tg_mtproto_set_sticker_stills(0);
    state->emoji_default_resolved = 0;
    tg_gui_avatar_preferences_load("data/telegram-avatars.txt",
                                   &state->avatars_enabled,
                                   &state->avatars_explicit);
    state->avatars_default_resolved = 0;
    tg_gui_notify_preferences_load(TG_NOTIFY_FILE,
                                   &state->notify_mode, &state->notify_beep,
                                   &state->notify_explicit, state->notify_sound,
                                   sizeof(state->notify_sound),
                                   &state->notify_quiet);
    state->notify_default_resolved = 0;
    tg_gui_player_load(TG_GUI_PLAYER_FILE, state->video_player,
                       sizeof(state->video_player));
    tg_gui_player_load(TG_GUI_AREXX_NEWS_FILE, state->arexx_news,
                       sizeof(state->arexx_news));
    if (state->photo_cache_limit_mb != TG_GUI_PHOTO_CACHE_UNLIMITED_MB &&
        state->photo_cache_limit_mb != 10UL &&
        state->photo_cache_limit_mb != 50UL &&
        state->photo_cache_limit_mb != 200UL) {
        state->photo_cache_limit_mb = TG_GUI_PHOTO_CACHE_DEFAULT_MB;
    }
    tg_gui_photo_cache_begin(state->photo_cache_limit_mb);
    tg_gui_arexx_preferences_load(TG_GUI_AREXX_FILE, &state->arexx_port,
                                  &state->arexx_send);
    if (state->arexx_port) {
        tg_gui_rexx_open();
    }
    state->update_can = tg_gui_session_update_possible();
    state->update_check = tg_gui_session_update_enabled();
    state->update_auto = tg_gui_session_update_auto();
#if defined(TG_DIAG_FREEZE)
    tg_gui_diag_start();
#endif
    for (;;) {
        int rc = tg_gui_run_window_once(state);

        if (rc == 3) {
            continue; /* own-screen toggle: reopen immediately, no AppIcon */
        }
        if (rc != 2) {
            tg_gui_rexx_close();
            tg_gui_photo_cache_end();
#if defined(TG_DIAG_FREEZE)
            tg_gui_diag_stop();
#endif
            return rc;
        }
        if (!tg_gui_window_iconify_wait(state)) {
            tg_gui_rexx_close();
            tg_gui_photo_cache_end();
#if defined(TG_DIAG_FREEZE)
            tg_gui_diag_stop();
#endif
            return 0; /* AppIcon failed or Ctrl-C: a clean quit */
        }
        /* Double-click: fall through and reopen the window fresh. */
    }
}

#else /* !TG_GUI_AMIGA: host build */

int tg_gui_run_window(tg_gui_state *state)
{
    (void)state;
    puts("gui window: native window not available on this build; "
         "use --gui-self-test for the layout check.");
    return 0;
}

void tg_gui_window_avatar_invalidate(unsigned long id_hi, unsigned long id_lo)
{
    (void)id_hi; /* no native window: nothing cached to drop */
    (void)id_lo;
}

void tg_gui_window_photo_cache_file_changed(const char *path)
{
    (void)path;
}

void tg_gui_window_photo_cache_file_removed(const char *path)
{
    (void)path;
}

void tg_gui_window_clear_drawer(const char *drawer)
{
    (void)drawer; /* the host build keeps no avatars or photos */
}

void tg_gui_window_set_startup(int (*task)(tg_gui_state *state))
{
    (void)task; /* no window to run it in */
}

void tg_gui_window_start_iconified(int on)
{
    (void)on; /* no window, no AppIcon */
}

void tg_gui_window_startup_status(const char *text)
{
    (void)text;
}

#endif
