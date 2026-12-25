/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The Intuition/GadTools window client: the window, its menus, its dialogs and
 * its event loop, one source for every Amiga system. It is one front end
 * among those tg_gui_frontend.h makes room for (docs/FRONTENDS.md): what any
 * of them would need too lives elsewhere, the drawing in tg_gui_draw.c, the
 * clipboard in tg_gui_clip.c, the layout in tg_gui.c.
 */

#if defined(__AROS__) && defined(__aarch64__) && defined(__GNUC__) && \
    __GNUC__ < 7
/* The ARM lane's gcc 6 runs out of memory on this file at -O2 on the
   build bench, whose processes may hold 200 MB at most: global common
   subexpression elimination is what takes it over. Without it the file
   compiles well inside the limit, and the drawing code loses nothing a
   person would see. */
#pragma GCC optimize("no-gcse")
#endif

#include "tg_gui_draw.h" /* first: it sets up the Amiga headers */
#include "tg_gui.h"
#include "tg_gui_clip.h"
#include "tg_gui_frontend.h"
#include "tg_gui_open.h"
#include "tg_gui_rexx.h"
#include "tg_qr.h"
#include "tg_locale.h"
#include "tg_rare_heap.h"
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

#if !defined(TG_GUI_AMIGA)
#error "This front end needs an Amiga system: see tg_gui_frontend_none.c"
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

#include <devices/timer.h>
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

void tg_gui_diag_phase(const char *phase)
{
    unsigned int i = tg_gui_diag_pos % TG_GUI_DIAG_RING;

    tg_gui_diag_ring[i].phase = 0; /* a reader skips a mark half written */
    tg_gui_diag_ring[i].turn = tg_gui_diag_turns;
    tg_gui_diag_ring[i].secs = (unsigned long)time(0);
    tg_gui_diag_ring[i].phase = phase;
    tg_gui_diag_pos = (i + 1U) % TG_GUI_DIAG_RING;
}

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
#endif /* TG_DIAG_FREEZE */

static void tg_gui_timer_arm(tg_gui_timereq *request, int fast)
{
    TG_GUI_TR_NODE(request).io_Command = TR_ADDREQUEST;
    TG_GUI_TR_SECS(request) = fast ? 0UL : TG_GUI_HEARTBEAT_SECS;
    TG_GUI_TR_MICRO(request) = fast ? TG_GUI_PHOTO_FAST_WAKE_US : 0UL;
    SendIO((struct IORequest *)request);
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
#define TG_MENU_NEW_GROUP 52   /* 0.9 step 7 */
#define TG_MENU_NEW_CHANNEL 53
#define TG_MENU_PRIVACY 54     /* 0.9 step 8 */
#define TG_MENU_SECURITY 55    /* 0.9 step 9 */
#define TG_MENU_SKIN_NEXT 56   /* 0.9 step 11: the settings' Skin line */
#define TG_MENU_SKIN_PREV 57
#define TG_MENU_FONT 58        /* the settings' Font line */
#define TG_MENU_BACKDROP 59    /* the settings' Chat background line */
#define TG_MENU_MEDIA 60       /* 0.9 step 12: a chat's messages by kind */
#define TG_MENU_PINNED_LIST 61
#define TG_MENU_CALLS 62       /* 0.9 step 12: the account's calls */
#define TG_MENU_GO_TO_DATE 63  /* 0.9 step 12: the calendar */
#define TG_MENU_SAVED_FROM 64  /* 0.9 step 12: Saved Messages by origin */
#define TG_MENU_KEYS 65        /* 0.9 step 12: the settings' Menu keys line */
#define TG_MENU_CYR_FONT 66    /* 1.0: the settings' Cyrillic font line */
#define TG_MENU_PUBSCREEN_NEXT 67 /* 1.0: the settings' Public screen line */
#define TG_MENU_PUBSCREEN_PREV 68
#define TG_MENU_AREXX_START 69 /* the settings' "Script at start..." */
#define TG_MENU_AREXX_QUIT 70  /* ...at quit */
#define TG_MENU_AREXX_ONLINE 71 /* ...when back online */
#define TG_MENU_AREXX_OFFLINE 72 /* ...and when offline */

typedef struct tg_gui_photo_save_job {
    int pending;
    int last_percent;
    unsigned long id_hi;
    unsigned long id_lo;
    int kind; /* the TG_GUI_PHOTO_KIND_* being fetched for the save */
} tg_gui_photo_save_job;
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
static void tg_gui_window_show_community(tg_gui_state *state,
                                         tg_gui_backend *backend, int slot1);
static void tg_gui_window_community_peer(tg_gui_state *state, int sel,
                                         tg_gui_backend *backend, int how);
static void tg_gui_window_community_collapse(tg_gui_state *state,
                                             tg_gui_backend *backend,
                                             int slot, int on);
static void tg_gui_window_community_link(tg_gui_state *state, int ci,
                                         tg_gui_backend *backend, int it);
static void tg_gui_window_community_add(tg_gui_state *state, int ci,
                                        tg_gui_backend *backend);
static void tg_gui_window_community_requests(tg_gui_state *state,
                                             tg_gui_backend *backend);
static void tg_gui_window_community_ban(tg_gui_state *state, int ci,
                                        tg_gui_backend *backend);
static void tg_gui_window_community_create(tg_gui_state *state,
                                           tg_gui_amiga_ctx *ctx, int ci,
                                           tg_gui_backend *backend);
static void tg_gui_window_archive_more(tg_gui_state *state,
                                       tg_gui_backend *backend, int next);
static void tg_gui_window_archive_more_from(tg_gui_state *state,
                                            tg_gui_backend *backend,
                                            int next, int paint_first);
static void tg_gui_window_archive_extend(tg_gui_state *state,
                                         tg_gui_backend *backend,
                                         int paint_first);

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
        /* the last row of a large Archive: the rest of it under the chats
           the list holds, and past what the view takes, the chats after
           those like the results of a search */
        if (tg_gui_session_archive_extended()) {
            tg_gui_window_archive_more(state, backend, 1);
        } else {
            tg_gui_window_archive_extend(state, backend, 1);
        }
        return;
    }
    if (TG_GUI_IS_ARCHIVE_EXTRA_ROW(state->chats[sel].index)) {
        /* an archived chat past what the list holds: into it, and open */
        tg_gui_chat_touched = 1;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPENING_THE_CHAT));
        tg_gui_window_paint(state, backend);
        state->message_count = 0;
        state->msg_gen++;
        state->selected_msg = -1;
        state->transcript_scroll = 0;
        if (tg_gui_session_archive_extra_open(state->chats[sel].index,
                                              stdout) != 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    if (TG_GUI_IS_COMMUNITY_ROW(state->chats[sel].index)) {
        /* a community gathered in one row: its chats */
        tg_gui_window_show_community(
            state, backend,
            (int)(state->chats[sel].index - TG_GUI_COMMUNITY_ROW) + 1);
        return;
    }
    if (TG_GUI_IS_COMMUNITY_PEER_ROW(state->chats[sel].index)) {
        /* a community's chat the list does not hold: join or read it */
        tg_gui_window_community_peer(state, sel, backend, -1);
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

/* The message just sent went without a sound for the others: the status
   line says it once, in the place of the composer's usual line. */
static int tg_gui_sent_quietly = 0;

/* ...and without a sound for the others when `quiet` (Alt+ENTER, or Shift
   held on the Send button). */
static int tg_gui_window_send_input(tg_gui_state *state, int quiet)
{
    int rc;

    tg_gui_session_send_silent(quiet);
    rc = tg_gui_frontend_send_input(state);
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

/* The login's steps (tg_gui_frontend.c) paint and ask through these. */
static LONG tg_gui_amiga_easyreq_args(struct Window *win,
                                      struct EasyStruct *es);
static LONG tg_gui_amiga_easyreq_cancel_args(struct Window *win,
                                             struct EasyStruct *es);

static void tg_gui_window_front_show(tg_gui_frontend_ui *ui,
                                     tg_gui_state *state)
{
    tg_gui_window_paint(state, (tg_gui_backend *)ui->context);
}

static int tg_gui_window_front_ask(tg_gui_frontend_ui *ui, const char *title,
                                   const char *text, const char *buttons)
{
    const tg_gui_amiga_ctx *actx =
        (const tg_gui_amiga_ctx *)((tg_gui_backend *)ui->context)->context;
    struct Window *window = actx != 0 ? actx->window : 0;
    struct EasyStruct es;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)title;
    es.es_TextFormat = (APTR)text;
    es.es_GadgetFormat = (APTR)buttons;
    if (strchr(buttons, '|') == 0) {
        (void)tg_gui_amiga_easyreq_args(window, &es);
        return 1;
    }
    return (int)tg_gui_amiga_easyreq_cancel_args(window, &es);
}

static void tg_gui_window_front_ui(tg_gui_frontend_ui *ui,
                                   tg_gui_backend *backend)
{
    ui->context = backend;
    ui->show = tg_gui_window_front_show;
    ui->ask = tg_gui_window_front_ask;
}

/* Handles one key while a login screen is shown (state->mode != CHAT). ESC
   aborts the window; printable keys edit the field; RETURN submits the field
   to the matching auth step and advances the screen (or shows an error). The
   network round-trip blocks, so a "Connessione..." status is painted first. */
static void tg_gui_window_login_key(tg_gui_state *state, UWORD code,
                                    tg_gui_backend *backend, int *done,
                                    int *caret_ticks)
{
    tg_gui_frontend_ui ui;

    tg_gui_window_front_ui(&ui, backend);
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
            tg_gui_frontend_login_by_phone(state, &ui);
            *caret_ticks = 0;
        }
        return;
    }
    if (state->mode == TG_GUI_MODE_LOGIN_2FA && code == 9) {
        /* TAB: the password is forgotten, or remembered again */
        tg_gui_frontend_login_recovery(state, &ui);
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
        /* A code is digits only, so S is free. */
        tg_gui_frontend_login_resend(state, &ui);
        *caret_ticks = 0;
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
    tg_gui_frontend_login_submit(state, &ui);
    *caret_ticks = 0;
}

/* The right-button menu strip (laid out by GadTools so the metrics follow the
   screen font). Quit also gets the standard Right-Amiga+Q shortcut. */
/* Copy, Cut and Paste of the menu take turns with this one buffer: a whole
   composer, which is four messages. */
static char tg_gui_window_clip_text[TG_GUI_INPUT_MAX];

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
    { NM_ITEM,  (STRPTR)"Privacy...", 0, 0, 0,
      (APTR)TG_MENU_PRIVACY },
    { NM_ITEM,  (STRPTR)"Security...", 0, 0, 0,
      (APTR)TG_MENU_SECURITY },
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
    { NM_ITEM,  (STRPTR)"Go to date...", 0, 0, 0,
      (APTR)TG_MENU_GO_TO_DATE },
    { NM_ITEM,  (STRPTR)"Media of the chat...", 0, 0, 0,
      (APTR)TG_MENU_MEDIA },
    { NM_ITEM,  (STRPTR)"Pinned messages", 0, 0, 0,
      (APTR)TG_MENU_PINNED_LIST },
    { NM_ITEM,  (STRPTR)"Saved by origin...", 0, 0, 0,
      (APTR)TG_MENU_SAVED_FROM },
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
    { NM_ITEM,  (STRPTR)"Calls", 0, 0, 0,
      (APTR)TG_MENU_CALLS },
    { NM_ITEM,  (STRPTR)"New group...", 0, 0, 0,
      (APTR)TG_MENU_NEW_GROUP },
    { NM_ITEM,  (STRPTR)"New channel...", 0, 0, 0,
      (APTR)TG_MENU_NEW_CHANNEL },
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
        { MSG_W_MENU_PRIVACY_STR, MSG_W_MENU_PRIVACY },
        { MSG_W_MENU_SECURITY_STR, MSG_W_MENU_SECURITY },
        { MSG_MENU_LOGOUT_STR, MSG_MENU_LOGOUT },
        { MSG_MENU_QUIT_STR, MSG_MENU_QUIT },
        { MSG_MENU_EDIT_STR, MSG_MENU_EDIT },
        { MSG_MENU_CUT_STR, MSG_MENU_CUT },
        { MSG_MENU_COPY_STR, MSG_MENU_COPY },
        { MSG_MENU_PASTE_STR, MSG_MENU_PASTE },
        { MSG_MENU_FINDCHAT_STR, MSG_MENU_FINDCHAT },
        { MSG_MENU_FINDALL_STR, MSG_MENU_FINDALL },
        { MSG_W_MENU_GO_TO_DATE_STR, MSG_W_MENU_GO_TO_DATE },
        { MSG_W_MENU_MEDIA_STR, MSG_W_MENU_MEDIA },
        { MSG_W_MENU_PINNED_LIST_STR, MSG_W_MENU_PINNED_LIST },
        { MSG_W_MENU_SAVED_FROM_STR, MSG_W_MENU_SAVED_FROM },
        { MSG_MENU_CHATS_STR, MSG_MENU_CHATS },
        { MSG_MENU_REMOVE_STR, MSG_MENU_REMOVE },
        { MSG_MENU_RELOAD_STR, MSG_MENU_RELOAD },
        { MSG_MENU_ARCHIVE_STR, MSG_MENU_ARCHIVE },
        { MSG_MENU_FOLDER_NEXT_STR, MSG_MENU_FOLDER_NEXT },
        { MSG_MENU_FOLDER_PREV_STR, MSG_MENU_FOLDER_PREV },
        { MSG_MENU_CONTACTS_STR, MSG_MENU_CONTACTS },
        { MSG_W_MENU_CALLS_STR, MSG_W_MENU_CALLS },
        { MSG_MENU_NEW_GROUP_STR, MSG_MENU_NEW_GROUP },
        { MSG_MENU_NEW_CHANNEL_STR, MSG_MENU_NEW_CHANNEL },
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

/* 0.9 step 12, keys of one's own: data/telegram-keys.txt gives menu items
   (by their TG_MENU_ number) an Amiga key of one's choosing, or none. The
   table above keeps the keys they came with, read once; a chosen key takes
   its letter from any item that came with it. */
#define TG_GUI_KEYS_FILE "data/telegram-keys.txt"
#define TG_GUI_NEWMENU_COUNT \
    ((int)(sizeof(tg_gui_newmenu) / sizeof(tg_gui_newmenu[0])))
static char tg_gui_menu_key_default[TG_GUI_NEWMENU_COUNT];
static char tg_gui_menu_key_text[TG_GUI_NEWMENU_COUNT][2];
static int tg_gui_menu_keys_read = 0;

static long tg_gui_menu_item_id(const struct NewMenu *nm)
{
    return nm->nm_Type == NM_ITEM && nm->nm_Label != 0 &&
                   nm->nm_Label != NM_BARLABEL
               ? (long)(unsigned long)nm->nm_UserData
               : 0L;
}

static void tg_gui_window_load_keys(tg_gui_keymap *map)
{
    char text[1024];
    size_t n = 0;
    FILE *f = fopen(TG_GUI_KEYS_FILE, "r");

    if (f != 0) {
        n = fread(text, 1, sizeof(text) - 1U, f);
        fclose(f);
    }
    text[n] = '\0';
    (void)tg_gui_keymap_parse(text, map);
}

/* The keys into the table, before the strip is made: how many items have
   another key than the one they came with. */
static int tg_gui_window_apply_keys(const tg_gui_keymap *map)
{
    long ids[TG_GUI_NEWMENU_COUNT];
    char keys[TG_GUI_NEWMENU_COUNT];
    int changed = 0;
    int i;

    if (!tg_gui_menu_keys_read) {
        tg_gui_menu_keys_read = 1;
        for (i = 0; i < TG_GUI_NEWMENU_COUNT; ++i) {
            tg_gui_menu_key_default[i] =
                tg_gui_newmenu[i].nm_CommKey != 0
                    ? tg_gui_keymap_key(
                          (unsigned char)tg_gui_newmenu[i].nm_CommKey[0])
                    : (char)0;
        }
    }
    for (i = 0; i < TG_GUI_NEWMENU_COUNT; ++i) {
        ids[i] = tg_gui_menu_item_id(&tg_gui_newmenu[i]);
    }
    tg_gui_keymap_resolve(map, ids, tg_gui_menu_key_default,
                          TG_GUI_NEWMENU_COUNT, keys);
    for (i = 0; i < TG_GUI_NEWMENU_COUNT; ++i) {
        if (ids[i] == 0L) {
            continue;
        }
        tg_gui_menu_key_text[i][0] = keys[i];
        tg_gui_menu_key_text[i][1] = '\0';
        tg_gui_newmenu[i].nm_CommKey =
            keys[i] != 0 ? (STRPTR)tg_gui_menu_key_text[i] : 0;
        if (keys[i] != tg_gui_menu_key_default[i]) {
            ++changed;
        }
    }
    return changed;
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
    TG_APP_TITLE "\n" TG_VERSION_SHOWN \
    "  (built " __DATE__ ")\n\n"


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
   live until the next requester, which is after this one has closed; the
   callers put the caller's own texts back afterwards, so an EasyStruct used
   again shows what was printed into its buffer since, not the old copy. */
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
    struct EasyStruct own = *es; /* the caller's texts, put back after */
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
    es->es_TextFormat = own.es_TextFormat;
    es->es_GadgetFormat = own.es_GadgetFormat;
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
    struct EasyStruct own = *es; /* the caller's texts, put back after */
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
    es->es_TextFormat = own.es_TextFormat;
    es->es_GadgetFormat = own.es_GadgetFormat;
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

static int tg_gui_window_about_box(tg_gui_amiga_ctx *main_ctx,
                                   struct Window *parent, const char *text,
                                   int offer);

/* About, with one more line on top when the update notice knows of a
   version newer than this one: in a box of our own with the logo beside
   the text, or in the system's requester where the box does not fit the
   screen. */
/* 1 = the user chose Update in it (the caller offers the update). */
static int tg_gui_window_about(tg_gui_amiga_ctx *main_ctx, struct Window *win)
{
    static char text[2048];
    const char *newer = tg_gui_session_update_newer();
    int offer = newer[0] != '\0' && tg_gui_session_update_can_install();
    struct EasyStruct es;
    size_t n;
    int boxed;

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
    boxed = tg_gui_window_about_box(main_ctx, win, text, offer);
    if (boxed >= 0) {
        return boxed;
    }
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

/* The menu's "Support development...": the chosen link (Patreon, GitHub
   Sponsors or Ko-fi) opens the way a link in a message does, or lands on
   the clipboard when no OpenURL/URLOpen is there. Only on request, never
   at start-up. */
static void tg_gui_window_support(tg_gui_state *state, struct Window *win)
{
    struct EasyStruct es;
    const char *url;
    const char *b;
    LONG choice;
    int bars = 0;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (STRPTR)TG_STR(MSG_RQ_SUPPORT_DEVELOPMENT);
    es.es_TextFormat = (STRPTR)TG_STR(MSG_SUPPORT_TEXT);
    es.es_GadgetFormat = (STRPTR)TG_STR(MSG_RQ_PATREON_KO_FI_CLOSE);
    for (b = (const char *)es.es_GadgetFormat; *b != '\0'; ++b) {
        bars += *b == '|';
    }
    choice = tg_gui_amiga_easyreq_cancel_args(win, &es);
    if (bars < 3 && choice == 2L) {
        /* a catalog older than 1.0: Patreon|Ko-fi|Close, no GitHub */
        choice = 3L;
    }
    if (choice == 1L) {
        url = TG_GUI_SUPPORT_URL;
    } else if (choice == 2L) {
        url = TG_GUI_SUPPORT_GITHUB_URL;
    } else if (choice == 3L) {
        url = TG_GUI_SUPPORT_KOFI_URL;
    } else {
        return;
    }
    tg_gui_open_web(state, url);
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
    int masked;                /* a password: stars instead of letters */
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
    static char stars[256];
    const char *shown = ui->caption;
    unsigned long len = ui->caption_len;

    if (ui->masked) {
        /* a password: as many stars as letters */
        len = len < sizeof(stars) - 1U ? len : sizeof(stars) - 1U;
        memset(stars, '*', (size_t)len);
        stars[len] = '\0';
        shown = stars;
    }
    tg_gui_sendphoto_box(ui, TG_GUI_PEN_SURFACE, 8, ui->cap_y, box_w, lh + 6);
    start = 0UL;
    while (start < len &&
           tg_gui_sendphoto_text_width(ui, shown + start, len - start) >
               box_w - 14) {
        ++start; /* keep the END visible while typing */
    }
    ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    if (len > start) {
        tg_gui_sendphoto_text(ui, TG_GUI_PEN_TEXT, 12,
                              ui->cap_y + 3 + ascent, shown + start,
                              len - start);
    }
    if (ui->cursor_on) {
        int cx = 12 + tg_gui_sendphoto_text_width(ui, shown + start,
                                                  len - start) + 1;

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

/* About in a box of its own: the logo on the left, drawn with the text
   colour as ink on the window's background in the shades the screen has
   (five on a truecolour screen, the window's own two or three, dithered,
   on a paletted one), and halved in height where the screen's pixels are
   twice as tall as wide (640x256); the text on the right, the buttons
   under it. -1 when the box does not fit the screen even without the logo
   (the caller then shows the system's requester), else 1 for Update and
   0 for OK, Return, Esc or the close gadget. */
#define TG_GUI_ABOUT_LINES 48
#define TG_GUI_ABOUT_SHADES 9

typedef struct tg_gui_about_ui {
    tg_gui_sendphoto_ui base; /* the window, the font, the drawing helpers */
    const char *line[TG_GUI_ABOUT_LINES];
    unsigned long line_len[TG_GUI_ABOUT_LINES];
    int lines;
    int step;          /* from one line of text to the next */
    int text_x;
    int logo_w;        /* 0: no logo */
    int logo_h;
    unsigned char *logo_shade; /* logo_w * logo_h indexes into shade_pen */
    LONG shade_pen[TG_GUI_ABOUT_SHADES];
    LONG own_pen[TG_GUI_ABOUT_SHADES]; /* obtained here, released at close */
    int own_pens;
    int buttons;       /* 1 (OK) or 2 (Update, OK) */
    char label[2][40];
} tg_gui_about_ui;

static void tg_gui_about_paint(tg_gui_about_ui *ui)
{
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    int i;

    tg_gui_sendphoto_box(b, TG_GUI_PEN_WINDOW, 0, 0, b->iw, b->ih);
    if (ui->logo_w > 0 && ui->logo_shade != 0) {
        int y;

        for (y = 0; y < ui->logo_h; ++y) {
            const unsigned char *row =
                ui->logo_shade + (unsigned long)y * (unsigned long)ui->logo_w;
            int x = 0;

            while (x < ui->logo_w) {
                int run = x + 1;

                while (run < ui->logo_w && row[run] == row[x]) {
                    ++run;
                }
                if (row[x] != 0) { /* 0 is the background, already there */
                    SetAPen(rp, ui->shade_pen[row[x]]);
                    RectFill(rp, b->win->BorderLeft + 12 + x,
                             b->win->BorderTop + 10 + y,
                             b->win->BorderLeft + 12 + run - 1,
                             b->win->BorderTop + 10 + y);
                }
                x = run;
            }
        }
    }
    for (i = 0; i < ui->lines; ++i) {
        if (ui->line_len[i] > 0UL) {
            tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT, ui->text_x,
                                  10 + ascent + i * ui->step, ui->line[i],
                                  ui->line_len[i]);
        }
    }
    for (i = 0; i < ui->buttons; ++i) {
        int last = i == ui->buttons - 1;
        int fill = last ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_SURFACE;
        int ink = last ? TG_GUI_PEN_ACCENT_TEXT : TG_GUI_PEN_TEXT;
        unsigned long n = (unsigned long)strlen(ui->label[i]);
        int tw = tg_gui_sendphoto_text_width(b, ui->label[i], n);

        tg_gui_sendphoto_box(b, fill, b->btn_x[i], b->btn_y, b->btn_w[i],
                             lh + 8);
        tg_gui_sendphoto_text(b, ink, b->btn_x[i] + (b->btn_w[i] - tw) / 2,
                              b->btn_y + 4 + ascent, ui->label[i], n);
    }
}

/* The text width in the main window's font, before the box is open. */
static int tg_gui_about_width(tg_gui_amiga_ctx *main_ctx, const char *text,
                              unsigned long len)
{
    if (main_ctx->bitmap_text_compat) {
        return tg_gui_amiga_bitmap_text_width(main_ctx->rport, text, len);
    }
    return (int)TextLength(main_ctx->rport, (STRPTR)text, (UWORD)len);
}

/* The logo's shades: the window's background and the text colour, with
   seven between them asked for exactly on a truecolour screen (kept in
   ui->own_pen, released when the box closes), else the dim text colour
   where it is a pen of its own. Fills the pens and their levels (0..255),
   returns how many. */
static int tg_gui_about_shades(tg_gui_amiga_ctx *main_ctx,
                               tg_gui_about_ui *ui, unsigned char *levels)
{
    const tg_gui_rgb *bg = &tg_gui_dark_pens[TG_GUI_PEN_WINDOW];
    const tg_gui_rgb *fg = &tg_gui_dark_pens[TG_GUI_PEN_TEXT];
    const tg_gui_rgb *dim = &tg_gui_dark_pens[TG_GUI_PEN_TEXT_DIM];
    LONG *pens = ui->shade_pen;
    int n = 0;

    pens[n] = main_ctx->pens[TG_GUI_PEN_WINDOW];
    levels[n++] = 0;
    ui->own_pens = 0;
    if (tg_gui_av_rich && tg_gui_av_cmap != 0) {
        int k;

        for (k = 1; k <= TG_GUI_ABOUT_SHADES - 2; ++k) {
            tg_gui_rgb mix;
            int den = TG_GUI_ABOUT_SHADES - 1;
            LONG p;

            mix.r = (unsigned char)((int)bg->r +
                                    (((int)fg->r - (int)bg->r) * k) / den);
            mix.g = (unsigned char)((int)bg->g +
                                    (((int)fg->g - (int)bg->g) * k) / den);
            mix.b = (unsigned char)((int)bg->b +
                                    (((int)fg->b - (int)bg->b) * k) / den);
            p = tg_gui_amiga_obtain_rgb(tg_gui_av_cmap, &mix, 1);
            if (p == -1) {
                break;
            }
            ui->own_pen[ui->own_pens++] = p;
            pens[n] = p;
            levels[n++] = (unsigned char)((k * 255 + den / 2) / den);
        }
        if (ui->own_pens < TG_GUI_ABOUT_SHADES - 2) {
            while (ui->own_pens > 0) { /* all of them or none */
                ReleasePen(tg_gui_av_cmap, ui->own_pen[--ui->own_pens]);
            }
            n = 1;
        }
    }
    if (n == 1 && main_ctx->pens[TG_GUI_PEN_TEXT_DIM] !=
                      main_ctx->pens[TG_GUI_PEN_WINDOW] &&
        main_ctx->pens[TG_GUI_PEN_TEXT_DIM] !=
            main_ctx->pens[TG_GUI_PEN_TEXT]) {
        long lb = 2L * bg->r + 5L * bg->g + bg->b;
        long lf = 2L * fg->r + 5L * fg->g + fg->b;
        long ld = 2L * dim->r + 5L * dim->g + dim->b;

        if (lf > lb && ld > lb && ld < lf) {
            pens[n] = main_ctx->pens[TG_GUI_PEN_TEXT_DIM];
            levels[n++] = (unsigned char)(((ld - lb) * 255L) / (lf - lb));
        }
    }
    pens[n] = main_ctx->pens[TG_GUI_PEN_TEXT];
    levels[n++] = 255;
    return n;
}

static void tg_gui_about_release(tg_gui_about_ui *ui)
{
    while (ui->own_pens > 0 && tg_gui_av_cmap != 0) {
        ReleasePen(tg_gui_av_cmap, ui->own_pen[--ui->own_pens]);
    }
    ui->own_pens = 0;
    free(ui->logo_shade);
    ui->logo_shade = 0;
}

static int tg_gui_window_about_box(tg_gui_amiga_ctx *main_ctx,
                                   struct Window *parent, const char *text,
                                   int offer)
{
    static tg_gui_about_ui ui;
    struct Screen *screen = parent != 0 ? parent->WScreen : 0;
    struct TagItem tags[16];
    unsigned char levels[TG_GUI_ABOUT_SHADES];
    const char *p;
    int lh;
    int fh;
    int maxw = 0;
    int btn_total = 0;
    int bor_w;
    int bor_h;
    int content_h;
    int result = 0;
    int done = 0;
    ULONG saved;
    int i;

    if (main_ctx == 0 || screen == 0 || text == 0 || main_ctx->rport == 0 ||
        main_ctx->rport->Font == 0) {
        return -1;
    }
    memset(&ui, 0, sizeof(ui));
    ui.base.main_ctx = main_ctx;
    lh = main_ctx->line_h;
    fh = (int)main_ctx->rport->Font->tf_YSize;
    /* the lines and the widest of them */
    p = text;
    while (*p != '\0' && ui.lines < TG_GUI_ABOUT_LINES) {
        const char *e = strchr(p, '\n');
        unsigned long n = e != 0 ? (unsigned long)(e - p)
                                 : (unsigned long)strlen(p);
        int w;

        ui.line[ui.lines] = p;
        ui.line_len[ui.lines] = n;
        w = n > 0UL ? tg_gui_about_width(main_ctx, p, n) : 0;
        if (w > maxw) {
            maxw = w;
        }
        ++ui.lines;
        if (e == 0) {
            break;
        }
        p = e + 1;
    }
    while (ui.lines > 0 && ui.line_len[ui.lines - 1] == 0UL) {
        --ui.lines; /* no empty rows under the text */
    }
    /* the buttons: OK, or Update and OK as the requester had them */
    if (offer) {
        const char *bar = strchr(TG_STR(MSG_RQ_UPDATE_OK), '|');
        unsigned long n = bar != 0
            ? (unsigned long)(bar - TG_STR(MSG_RQ_UPDATE_OK)) : 0UL;

        if (bar == 0 || n == 0UL || n >= sizeof(ui.label[0]) ||
            strlen(bar + 1) >= sizeof(ui.label[1])) {
            return -1;
        }
        memcpy(ui.label[0], TG_STR(MSG_RQ_UPDATE_OK), (size_t)n);
        ui.label[0][n] = '\0';
        strcpy(ui.label[1], bar + 1);
        ui.buttons = 2;
    } else {
        if (strlen(TG_STR(MSG_RQ_OK)) >= sizeof(ui.label[0])) {
            return -1;
        }
        strcpy(ui.label[0], TG_STR(MSG_RQ_OK));
        ui.buttons = 1;
    }
    for (i = 0; i < ui.buttons; ++i) {
        ui.base.btn_w[i] = tg_gui_about_width(
                               main_ctx, ui.label[i],
                               (unsigned long)strlen(ui.label[i])) + 24;
        if (ui.base.btn_w[i] < 64) {
            ui.base.btn_w[i] = 64;
        }
        btn_total += ui.base.btn_w[i] + 6;
    }
    /* the logo: 96 rows on a tall screen, 64 on a small one, halved where
       the pixels are tall */
    {
        int tall = (int)screen->Height >= 600 ? 96 : 64;

        ui.logo_w = (tg_gui_logo_width() * tall + tg_gui_logo_height() / 2) /
                    tg_gui_logo_height();
        ui.logo_h = (int)screen->Width * 10 >= (int)screen->Height * 22
                        ? tall / 2 : tall;
    }
    bor_w = (int)screen->WBorLeft + (int)screen->WBorRight;
    bor_h = (int)screen->WBorTop + (int)screen->WBorBottom +
            ((screen->Font != 0) ? (int)screen->Font->ta_YSize + 1 : 11);
    ui.step = fh + 1;
    if (10 + ui.lines * ui.step + 10 + lh + 16 + bor_h >
        (int)screen->Height) {
        ui.step = fh; /* tight, as the system's requester sets it */
    }
    content_h = ui.lines * ui.step;
    ui.text_x = 12 + ui.logo_w + 14;
    ui.base.iw = ui.text_x + maxw + 12;
    if (ui.base.iw + bor_w > (int)screen->Width) {
        ui.logo_w = 0; /* the text first: no logo where it does not fit */
        ui.text_x = 12;
        ui.base.iw = ui.text_x + maxw + 12;
    }
    if (ui.base.iw < btn_total + 16) {
        ui.base.iw = btn_total + 16;
    }
    if (ui.logo_w > 0 && ui.logo_h > content_h) {
        content_h = ui.logo_h;
    }
    ui.base.btn_y = 10 + content_h + 10;
    ui.base.ih = ui.base.btn_y + lh + 8 + 8;
    if (ui.base.iw + bor_w > (int)screen->Width ||
        ui.base.ih + bor_h > (int)screen->Height) {
        return -1;
    }
    {
        int x = ui.base.iw - 12;

        for (i = ui.buttons - 1; i >= 0; --i) {
            x -= ui.base.btn_w[i];
            ui.base.btn_x[i] = x;
            x -= 6;
        }
    }
    /* each logo pixel's shade, worked out once */
    if (ui.logo_w > 0) {
        int nshades = tg_gui_about_shades(main_ctx, &ui, levels);

        ui.logo_shade = (unsigned char *)malloc(
            (size_t)ui.logo_w * (size_t)ui.logo_h);
        if (ui.logo_shade == 0) {
            ui.logo_w = 0;
        } else {
            int x;
            int y;

            for (y = 0; y < ui.logo_h; ++y) {
                for (x = 0; x < ui.logo_w; ++x) {
                    ui.logo_shade[(unsigned long)y * (unsigned long)ui.logo_w +
                                  (unsigned long)x] =
                        (unsigned char)tg_gui_logo_pick(
                            levels, nshades,
                            tg_gui_logo_sample(ui.logo_w, ui.logo_h, x, y),
                            x, y);
                }
            }
        }
    }
    {
        int est_w = ui.base.iw + bor_w;
        int est_h = ui.base.ih + bor_h;
        int init_l = (int)parent->LeftEdge + (((int)parent->Width - est_w) / 2);
        int init_t = (int)parent->TopEdge +
                     (((int)parent->Height - est_h) / 2);

        if (init_l + est_w > (int)screen->Width) {
            init_l = (int)screen->Width - est_w;
        }
        if (init_t + est_h > (int)screen->Height) {
            init_t = (int)screen->Height - est_h;
        }
        if (init_l < 0) {
            init_l = 0;
        }
        if (init_t < 0) {
            init_t = 0;
        }
        i = 0;
        tags[i].ti_Tag = WA_Title;
        tags[i++].ti_Data = TG_GUI_TAG(TG_STR(MSG_ABOUT_TITLE));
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
        tags[i++].ti_Data = IDCMP_CLOSEWINDOW | IDCMP_VANILLAKEY |
                            IDCMP_MOUSEBUTTONS | IDCMP_REFRESHWINDOW;
        tags[i].ti_Tag = WA_CustomScreen;
        tags[i++].ti_Data = TG_GUI_TAG(screen);
        tags[i].ti_Tag = TAG_END;
        tags[i++].ti_Data = 0;
    }
    ui.base.win = OpenWindowTagList(0, tags);
    if (ui.base.win == 0) {
        tg_gui_about_release(&ui);
        return -1;
    }
    /* the box answers no MENUVERIFY: the main window's waits are off while
       it is up, as around the system's requester */
    saved = parent->IDCMPFlags;
    if ((saved & IDCMP_MENUVERIFY) != 0UL) {
        ModifyIDCMP(parent, saved & ~(ULONG)IDCMP_MENUVERIFY);
    }
    SetFont(ui.base.win->RPort, main_ctx->rport->Font);
    if (ui.base.win->RPort->Layer != 0) {
        LockLayerRom(ui.base.win->RPort->Layer);
    }
    tg_gui_about_paint(&ui);
    if (ui.base.win->RPort->Layer != 0) {
        UnlockLayerRom(ui.base.win->RPort->Layer);
    }
    ActivateWindow(ui.base.win);
    while (!done) {
        struct IntuiMessage *msg;

        TG_GUI_PHASE("about wait");
        Wait(1UL << ui.base.win->UserPort->mp_SigBit);
        while ((msg = (struct IntuiMessage *)GetMsg(
                    ui.base.win->UserPort)) != 0) {
            ULONG cls = msg->Class;
            UWORD code = msg->Code;
            WORD mx = msg->MouseX;
            WORD my = msg->MouseY;

            ReplyMsg((struct Message *)msg);
            if (cls == IDCMP_CLOSEWINDOW) {
                done = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                BeginRefresh(ui.base.win);
                tg_gui_about_paint(&ui);
                EndRefresh(ui.base.win, TRUE);
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code == 13U || code == 27U) {
                    done = 1; /* never Update by a key */
                }
            } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                int ix = (int)mx - (int)ui.base.win->BorderLeft;
                int iy = (int)my - (int)ui.base.win->BorderTop;

                if (iy >= ui.base.btn_y && iy < ui.base.btn_y + lh + 8) {
                    for (i = 0; i < ui.buttons; ++i) {
                        if (ix >= ui.base.btn_x[i] &&
                            ix < ui.base.btn_x[i] + ui.base.btn_w[i]) {
                            result = (ui.buttons == 2 && i == 0) ? 1 : 0;
                            done = 1;
                        }
                    }
                }
            }
        }
    }
    CloseWindow(ui.base.win);
    ui.base.win = 0;
    if ((saved & IDCMP_MENUVERIFY) != 0UL) {
        ModifyIDCMP(parent, saved);
    }
    tg_gui_about_release(&ui);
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

/* The final status line of a transfer (tg_gui_frontend_transfer_line's). */
static void tg_gui_window_transfer_finished(tg_gui_state *state,
                                            tg_gui_backend *backend,
                                            int dir, int trc,
                                            const char *saved)
{
    tg_gui_frontend_transfer_line(state, dir, trc, saved);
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

static int tg_gui_window_choice_dialog(tg_gui_amiga_ctx *ctx,
                                       const char *title, const char *info,
                                       const char *const *labels, int count,
                                       int current);

/* 0.9 step 12, the settings' Menu keys line: a menu, one of its items,
   then its key, again until a choice is cancelled. Saved at each change;
   1 = something changed and the strip has to be made again. */
static int tg_gui_window_pick_keys(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                   tg_gui_backend *backend)
{
    static char rows[16][96];
    static int last_menu = 0;
    const char *labels[16];
    const char *menus[8];
    int menu_at[8];
    int item_at[16];
    tg_gui_keymap map;
    char text[1024];
    char info[256];
    char typed[8];
    int menus_n = 0;
    int changed = 0;
    int i;

    tg_gui_window_load_keys(&map);
    for (i = 0; i < TG_GUI_NEWMENU_COUNT && menus_n < 8; ++i) {
        if (tg_gui_newmenu[i].nm_Type == NM_TITLE) {
            menus[menus_n] = (const char *)tg_gui_newmenu[i].nm_Label;
            menu_at[menus_n++] = i;
        }
    }
    for (;;) {
        int m;
        int k;
        int n = 0;
        int at;
        int key;
        long id;
        unsigned long len;
        FILE *f;

        m = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_MENU_KEYS),
                                        TG_STR(MSG_W_KEYS_WHICH_MENU), menus,
                                        menus_n, last_menu);
        if (m < 0) {
            break;
        }
        last_menu = m;
        for (i = menu_at[m] + 1; i < TG_GUI_NEWMENU_COUNT && n < 16 &&
                                 tg_gui_newmenu[i].nm_Type != NM_TITLE &&
                                 tg_gui_newmenu[i].nm_Type != NM_END;
             ++i) {
            if (tg_gui_menu_item_id(&tg_gui_newmenu[i]) == 0L) {
                continue;
            }
            if (tg_gui_newmenu[i].nm_CommKey != 0) {
                tg_locale_format(rows[n], sizeof(rows[n]), "%s   Amiga+%s",
                                 (const char *)tg_gui_newmenu[i].nm_Label,
                                 (const char *)tg_gui_newmenu[i].nm_CommKey);
            } else {
                tg_gui_window_copy(rows[n], sizeof(rows[n]),
                                   (const char *)tg_gui_newmenu[i].nm_Label);
            }
            labels[n] = rows[n];
            item_at[n++] = i;
        }
        k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_MENU_KEYS),
                                        TG_STR(MSG_W_KEYS_WHICH_ITEM), labels,
                                        n, 0);
        if (k < 0) {
            continue;
        }
        at = item_at[k];
        tg_gui_window_copy(typed, sizeof(typed),
                           tg_gui_newmenu[at].nm_CommKey != 0
                               ? (const char *)tg_gui_newmenu[at].nm_CommKey
                               : "");
        tg_locale_format(info, sizeof(info), TG_STR(MSG_W_KEYS_ASK),
                         (const char *)tg_gui_newmenu[at].nm_Label);
        if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_RQ_MENU_KEYS), info,
                                       TG_STR(MSG_W_KEYS_FIELD),
                                       TG_STR(MSG_W_SAVE), typed,
                                       sizeof(typed))) {
            continue;
        }
        len = (unsigned long)strlen(typed);
        while (len > 0UL && typed[len - 1UL] == ' ') {
            typed[--len] = '\0';
        }
        i = 0;
        while (typed[i] == ' ') {
            ++i;
        }
        if (typed[i] == '\0') {
            key = 0;
        } else if (typed[i] == '*' && typed[i + 1] == '\0') {
            key = -1;
        } else if (typed[i + 1] == '\0' &&
                   tg_gui_keymap_key((unsigned char)typed[i]) != 0) {
            key = (unsigned char)tg_gui_keymap_key((unsigned char)typed[i]);
            if (key == (unsigned char)tg_gui_menu_key_default[at]) {
                key = -1; /* its own: nothing to keep */
            }
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_KEYS_NOT_A_KEY));
            tg_gui_window_paint_status(state, backend);
            continue;
        }
        id = tg_gui_menu_item_id(&tg_gui_newmenu[at]);
        state->status[0] = '\0';
        if (key > 0) {
            /* An item that had the key: a chosen one gives it up for
               good, one that came with it gets it back when it is free. */
            for (i = 0; i < TG_GUI_NEWMENU_COUNT; ++i) {
                if (i != at && tg_gui_newmenu[i].nm_CommKey != 0 &&
                    tg_gui_newmenu[i].nm_CommKey[0] == (char)key) {
                    long other = tg_gui_menu_item_id(&tg_gui_newmenu[i]);
                    char keyname[2];

                    if (tg_gui_menu_key_default[i] != (char)key) {
                        tg_gui_keymap_set(&map, other, 0);
                    }
                    keyname[0] = (char)key;
                    keyname[1] = '\0';
                    tg_locale_format(state->status, sizeof(state->status),
                                     TG_STR(MSG_ST_KEYS_TAKEN),
                                     (const char *)tg_gui_newmenu[i].nm_Label,
                                     keyname);
                }
            }
        }
        tg_gui_keymap_set(&map, id, key);
        state->menu_keys = tg_gui_window_apply_keys(&map);
        changed = 1;
        (void)mkdir("data", 0777);
        f = 0;
        if (tg_gui_keymap_format(&map, text, sizeof(text)) == 0) {
            f = fopen(TG_GUI_KEYS_FILE, "w");
        }
        if (f == 0 || fputs(text, f) < 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_KEYS_NOT_SAVED));
        } else if (state->status[0] == '\0') {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_KEYS_SAVED));
        }
        if (f != 0) {
            fclose(f);
        }
        tg_gui_window_paint_status(state, backend);
    }
    return changed;
}

/* 0.9 step 11, the settings' Font line: the font of the window's lists
   and messages, from the system's font requester, or the screen's again.
   Saved in data/ for the window to open again in it: 1 = changed. */
static int tg_gui_window_pick_font(tg_gui_state *state, struct Window *win)
{
    struct FontRequester *req;
    struct EasyStruct es;
    FILE *f;
    int changed = 0;

    if (state->font_name[0] != '\0') {
        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_SET_FONT);
        es.es_TextFormat = (APTR)TG_STR(MSG_W_FONT_FOR_AMIGRAM);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_CHOOSE_SCREEN_FONT_CANCEL);
        switch (tg_gui_amiga_easyreq_args(win, &es)) {
        case 1L:
            break;
        case 2L:
            remove(TG_GUI_FONT_FILE);
            state->font_name[0] = '\0';
            state->font_size = 0;
            return 1;
        default:
            return 0;
        }
    }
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
    req = (struct FontRequester *)AllocAslRequestTags(
        ASL_FontRequest, ASLFO_Window, TG_GUI_TAG(win), ASLFO_TitleText,
        TG_GUI_TAG(TG_STR(MSG_W_FONT_FOR_AMIGRAM)), ASLFO_MinHeight, 6UL,
        ASLFO_MaxHeight, 48UL, TAG_DONE);
    if (req != 0 && AslRequestTags(req, TAG_DONE) &&
        req->fo_Attr.ta_Name != 0 && req->fo_Attr.ta_YSize > 0 &&
        strlen((const char *)req->fo_Attr.ta_Name) < 39U) {
        (void)mkdir("data", 0777);
        f = fopen(TG_GUI_FONT_FILE, "w");
        if (f != 0) {
            fprintf(f, "%s %u\n", (const char *)req->fo_Attr.ta_Name,
                    (unsigned int)req->fo_Attr.ta_YSize);
            changed = fclose(f) == 0;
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
    return changed;
}

/* A font from the disk by name and size, through a diskfont base of its
   own for this call (the pop-up keeps its own): 0 when it did not open. */
static struct TextFont *tg_gui_window_open_font(const char *name, int size)
{
    struct TextAttr ta;
    struct TextFont *font;
    struct Library *old_base = DiskfontBase;
#if defined(__amigaos4__)
    struct DiskfontIFace *old_iface = IDiskfont;
#endif

    memset(&ta, 0, sizeof(ta));
    ta.ta_Name = (STRPTR)name;
    ta.ta_YSize = (UWORD)size;
    DiskfontBase = OpenLibrary((CONST_STRPTR)"diskfont.library", 36);
#if defined(__amigaos4__)
    IDiskfont = DiskfontBase != 0
                    ? (struct DiskfontIFace *)GetInterface(
                          DiskfontBase, (CONST_STRPTR)"main", 1, 0)
                    : 0;
    font = IDiskfont != 0 ? OpenDiskFont(&ta) : 0;
    if (IDiskfont != 0) {
        DropInterface((struct Interface *)IDiskfont);
    }
    IDiskfont = old_iface;
#else
    font = DiskfontBase != 0 ? OpenDiskFont(&ta) : 0;
#endif
    if (DiskfontBase != 0) {
        CloseLibrary(DiskfontBase);
    }
    DiskfontBase = old_base;
    return font;
}

/* 1.0, the settings' Cyrillic font line: a second font, in Amiga-1251,
   for the Cyrillic letters beside the Latin ones, or none again (they
   read in Latin letters). Only its name is kept: it opens at the size of
   the window's font. 1 = changed (the window opens again with it). */
static int tg_gui_window_pick_cyr_font(tg_gui_state *state,
                                       struct Window *win)
{
    struct FontRequester *req;
    struct EasyStruct es;
    FILE *f;
    int changed = 0;

    if (state->cyr_font_name[0] != '\0') {
        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_SET_CYRILLIC_FONT);
        es.es_TextFormat = (APTR)TG_STR(MSG_W_A_FONT_FOR_CYRILLIC);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_CHOOSE_NONE_CANCEL);
        switch (tg_gui_amiga_easyreq_args(win, &es)) {
        case 1L:
            break;
        case 2L:
            remove(TG_GUI_CYR_FONT_FILE);
            state->cyr_font_name[0] = '\0';
            /* Type in Cyrillic goes with the font: its switch is greyed
               without one, so it must not come back on by itself */
            remove(TG_GUI_CYR_KEYS_FILE);
            state->cyr_keys = 0;
            return 1;
        default:
            return 0;
        }
    }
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
    req = (struct FontRequester *)AllocAslRequestTags(
        ASL_FontRequest, ASLFO_Window, TG_GUI_TAG(win), ASLFO_TitleText,
        TG_GUI_TAG(TG_STR(MSG_W_A_FONT_FOR_CYRILLIC)), ASLFO_MinHeight, 6UL,
        ASLFO_MaxHeight, 48UL, TAG_DONE);
    if (req != 0 && AslRequestTags(req, TAG_DONE) &&
        req->fo_Attr.ta_Name != 0 &&
        strlen((const char *)req->fo_Attr.ta_Name) < 39U) {
        (void)mkdir("data", 0777);
        f = fopen(TG_GUI_CYR_FONT_FILE, "w");
        if (f != 0) {
            fprintf(f, "%s\n", (const char *)req->fo_Attr.ta_Name);
            changed = fclose(f) == 0;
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
    return changed;
}

/* 0.9 step 11, the settings' Chat background line: a picture of any format
   the datatypes read, or none again. 1 = changed (the window opens again
   to take it). */
static int tg_gui_window_pick_backdrop(tg_gui_state *state,
                                       struct Window *win)
{
    static char path[TG_NOTIFY_SOUND_MAX];
    struct EasyStruct es;
    FILE *f;

    if (state->backdrop[0] != '\0') {
        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_SET_CHAT_BACKGROUND);
        es.es_TextFormat = (APTR)TG_STR(MSG_W_A_PICTURE_FOR_THE_CHATS);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_CHOOSE_NONE_CANCEL);
        switch (tg_gui_amiga_easyreq_args(win, &es)) {
        case 1L:
            break;
        case 2L:
            remove(TG_GUI_BACKDROP_FILE);
            state->backdrop[0] = '\0';
            return 1;
        default:
            return 0;
        }
    }
    if (!tg_gui_window_pick_file(state, win,
                                 TG_STR(MSG_W_A_PICTURE_FOR_THE_CHATS), path,
                                 sizeof(path))) {
        return 0;
    }
    (void)mkdir("data", 0777);
    f = fopen(TG_GUI_BACKDROP_FILE, "w");
    if (f == 0) {
        return 0;
    }
    fprintf(f, "%s\n", path);
    return fclose(f) == 0;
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

static int tg_gui_photo_cached_image(char *path, unsigned long path_size,
                                    unsigned long id_hi,
                                    unsigned long id_lo, int large_only)
{
    if (tg_gui_session_photo_cache_path(path, path_size, id_hi, id_lo, 1) ==
            0 &&
        tg_gui_photo_file_here(path)) {
        return 1;
    }
    if (!large_only &&
        tg_gui_session_photo_cache_path(path, path_size, id_hi, id_lo, 0) ==
            0 &&
        tg_gui_photo_file_here(path)) {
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
        tg_gui_photo_file_here(path)) {
        return 1;
    }
    path[0] = '\0';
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
        } else if (tg_gui_photo_file_here(destination) &&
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
    } else if (tg_gui_photo_copy(source, destination) == 0) {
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

/* Several files came back from the requester (their paths are in the queue
   already): photos as albums after the caption dialog, the rest as files.
   mode as in tg_gui_window_send_file_mode. */
static void tg_gui_window_sendq_begin(tg_gui_state *state, struct Window *win,
                                      tg_gui_backend *backend, int mode)
{
    int album = mode == 1; /* photos: the photo dialog asks first */
    tg_gui_frontend_ui ui;
    int i;

    tg_gui_frontend_sendq_ready(album ? 1 : 2);
    if (album) {
        unsigned long total = 0UL;
        int drc;

        for (i = 0; i < tg_gui_sendq.count; ++i) {
            total += tg_gui_frontend_file_bytes(tg_gui_sendq.path[i]);
        }
        drc = tg_gui_window_send_photos_dialog(
            state, (tg_gui_amiga_ctx *)backend->context, win,
            tg_gui_sendq.path[0], tg_gui_sendq.count, total,
            tg_gui_sendq.caption, 512UL); /* the dialog's own limit */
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
    tg_gui_window_front_ui(&ui, backend);
    if (tg_gui_frontend_sendq_begin(state, &ui)) {
        if (album) {
            /* The draft moved into the dialog and leaves with the send. */
            state->input[0] = '\0';
            state->input_caret = 0;
        }
        tg_gui_window_paint(state, backend);
    }
}

/* ASL file requester -> non-blocking upload on the open chat.
   The requester is synchronous and system-rendered (safe while we are the
   caller); the upload is only ARMED here -- the event loop pumps it one part
   per turn, so the window keeps living during the transfer (0.0.8 1b). */
/* A file chosen (or a picture pasted, 0.9 step 12) on its way: a photo
   through the send-photo window, with its caption, a file as it is. */
static void tg_gui_window_send_chosen(tg_gui_state *state, struct Window *win,
                                      tg_gui_backend *backend,
                                      const char *path, int as_photo)
{
    int rc;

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
        tg_gui_frontend_transfer_name_set(pn); /* shown in the progress line */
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

/* 0.9 step 12: a picture on the clipboard, read by the system's datatypes,
   written as a JPEG in data/ and sent like a photo picked from a drawer. */
static void tg_gui_window_paste_picture(tg_gui_state *state,
                                        struct Window *win,
                                        tg_gui_backend *backend)
{
    static const char path[] = "data/tg-pasted.jpg";
    unsigned char *rgb = 0;
    int w = 0;
    int h = 0;
    int rc;

    if (tg_gui_window_topic_needed(state, backend)) {
        return;
    }
    if (tg_gui_session_transfer_busy()) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_PREPARING_THE_PICTURE));
    tg_gui_window_paint(state, backend);
    rc = tg_image_dt_clip_rgb(TG_IMAGE_DT_PICTURE_EDGE_MAX, &rgb, &w, &h);
    if (rc == 0 && rgb != 0) {
        rc = tg_jpeg_write_file(path, rgb, w, h, 90) != 0
                 ? TG_IMAGE_DT_NO_MEMORY
                 : 0;
    } else if (rc == 0) {
        rc = TG_IMAGE_DT_FAILED;
    }
    free(rgb);
    if (rc != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc == TG_IMAGE_DT_NO_MEMORY
                               ? TG_STR(MSG_ST_NOT_ENOUGH_MEMORY)
                               : TG_STR(MSG_ST_NO_DATATYPE_READS_IT));
        tg_gui_window_paint(state, backend);
        return;
    }
    state->status[0] = '\0';
    tg_gui_window_send_chosen(state, win, backend, path, 1);
}

static void tg_gui_window_send_file_mode(tg_gui_state *state,
                                         struct Window *win,
                                         tg_gui_backend *backend,
                                         int mode) /* 0 file, 1 photo */
{
    struct FileRequester *req;
    char path[256];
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
                if (!tg_gui_frontend_join_path(
                        tg_gui_sendq.path[k], TG_GUI_SENDQ_PATH, drawer,
                        (const char *)req->fr_ArgList[k].wa_Name)) {
                    /* a cut path could name another file: never sent */
                    tg_gui_sendq.path[k][0] = '\0';
                }
            }
        } else if (req->fr_NumArgs == 1L && req->fr_ArgList != 0 &&
                   req->fr_ArgList[0].wa_Name != 0 &&
                   req->fr_ArgList[0].wa_Name[0] != '\0') {
            (void)tg_gui_frontend_join_path(
                path, sizeof(path), drawer,
                (const char *)req->fr_ArgList[0].wa_Name);
        } else {
            (void)tg_gui_frontend_join_path(path, sizeof(path), drawer,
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
    tg_gui_window_send_chosen(state, win, backend, path, as_photo);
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

/* 0.9: switches one a line in a box over the window, with an info line
   above and Save / Cancel under them: what a restricted member may send,
   what an admin may do. on[] says each switch's state, in and out. */
typedef struct tg_gui_check_ui {
    tg_gui_sendphoto_ui base; /* the window, the font, the drawing helpers */
    const char *info;
    const char *const *labels;
    int *on;
    int count;
    int focus;     /* a switch, or count: Save */
    int row_h;
    int top;       /* the first switch's line */
    int btn_y;
    int btn_x[2];
    int btn_w[2];  /* Save, Cancel */
} tg_gui_check_ui;

/* 1 while the box is a choice: one switch on, the others off. */
static int tg_gui_check_radio;

static void tg_gui_check_row(tg_gui_check_ui *ui, int k);

static void tg_gui_check_toggle(tg_gui_check_ui *ui, int k)
{
    int j;

    if (!tg_gui_check_radio) {
        ui->on[k] = !ui->on[k];
        return;
    }
    for (j = 0; j < ui->count; ++j) {
        if (j != k && ui->on[j]) {
            ui->on[j] = 0;
            tg_gui_check_row(ui, j);
        }
    }
    ui->on[k] = 1;
}

static void tg_gui_check_row(tg_gui_check_ui *ui, int k)
{
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    int box = lh - 2;
    int y = ui->top + k * ui->row_h;
    int focused = ui->focus == k;
    const char *text = ui->labels[k];
    unsigned long len = (unsigned long)strlen(text);

    tg_gui_sendphoto_box(b, TG_GUI_PEN_WINDOW, 0, y, b->iw, ui->row_h);
    y += (ui->row_h - (lh + 6)) / 2;
    tg_gui_sendphoto_box(b, focused ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_TEXT_DIM,
                         12, y + 3, box, box);
    tg_gui_sendphoto_box(b, TG_GUI_PEN_SURFACE, 14, y + 5, box - 4, box - 4);
    if (ui->on[k]) {
        tg_gui_sendphoto_box(b, TG_GUI_PEN_TEXT, 16, y + 7, box - 8,
                             box - 8);
    }
    tg_gui_sendphoto_text(b, focused ? TG_GUI_PEN_TEXT : TG_GUI_PEN_TEXT_DIM,
                          12 + box + 8, y + 3 + ascent, text, len);
}

static void tg_gui_check_buttons(tg_gui_check_ui *ui)
{
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    const char *labels[2];
    int x;
    int i;

    /* a choice among several picks one: nothing is saved by it */
    labels[0] = tg_gui_check_radio ? TG_STR(MSG_W_CHOOSE) : TG_STR(MSG_W_SAVE);
    labels[1] = TG_STR(MSG_W_CANCEL);
    tg_gui_sendphoto_box(b, TG_GUI_PEN_WINDOW, 0, ui->btn_y, b->iw,
                         b->ih - ui->btn_y);
    x = b->iw - 8;
    for (i = 1; i >= 0; --i) {
        ui->btn_w[i] = tg_gui_sendphoto_text_width(
                           b, labels[i], (unsigned long)strlen(labels[i])) +
                       16;
        x -= ui->btn_w[i];
        ui->btn_x[i] = x;
        x -= 6;
    }
    for (i = 0; i < 2; ++i) {
        tg_gui_sendphoto_box(b, i == 0 ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_SURFACE,
                             ui->btn_x[i], ui->btn_y, ui->btn_w[i], lh + 8);
        tg_gui_sendphoto_text(b, i == 0 ? TG_GUI_PEN_ACCENT_TEXT
                                        : TG_GUI_PEN_TEXT,
                              ui->btn_x[i] + 8, ui->btn_y + 4 + ascent,
                              labels[i], (unsigned long)strlen(labels[i]));
    }
    if (ui->focus == ui->count) { /* Return saves from here: underlined */
        tg_gui_sendphoto_box(b, TG_GUI_PEN_TEXT, ui->btn_x[0],
                             ui->btn_y + lh + 8, ui->btn_w[0], 2);
    }
}

static void tg_gui_check_paint(tg_gui_check_ui *ui)
{
    int k;

    tg_gui_sendphoto_box(&ui->base, TG_GUI_PEN_WINDOW, 0, 0, ui->base.iw,
                         ui->base.ih);
    tg_gui_sendphoto_text(&ui->base, TG_GUI_PEN_TEXT, 8,
                          8 + ui->base.main_ctx->line_h, ui->info,
                          (unsigned long)strlen(ui->info));
    for (k = 0; k < ui->count; ++k) {
        tg_gui_check_row(ui, k);
    }
    tg_gui_check_buttons(ui);
}

/* The focus moved from one line to another: those two drawn again. */
static void tg_gui_check_focus(tg_gui_check_ui *ui, int to)
{
    int from = ui->focus;

    if (to < 0) {
        to = ui->count;
    } else if (to > ui->count) {
        to = 0;
    }
    ui->focus = to;
    if (from < ui->count) {
        tg_gui_check_row(ui, from);
    } else {
        tg_gui_check_buttons(ui);
    }
    if (to < ui->count) {
        tg_gui_check_row(ui, to);
    } else {
        tg_gui_check_buttons(ui);
    }
}

/* The box of switches over the window until Save or Return (1), Cancel,
   Esc or the close gadget (0). */
static int tg_gui_window_check_dialog(tg_gui_amiga_ctx *main_ctx,
                                      struct Window *parent,
                                      const char *title, const char *info,
                                      const char *const *labels, int *on,
                                      int count)
{
    tg_gui_check_ui ui;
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

    if (main_ctx == 0 || parent == 0 || labels == 0 || on == 0 ||
        count <= 0) {
        return 0;
    }
    memset(&ui, 0, sizeof(ui));
    ui.base.main_ctx = main_ctx;
    ui.info = info != 0 ? info : "";
    ui.labels = labels;
    ui.on = on;
    ui.count = count;
    lh = main_ctx->line_h;
    screen = parent->WScreen;
    bor_w = (screen != 0) ? (int)screen->WBorLeft + (int)screen->WBorRight
                          : (int)parent->BorderLeft + (int)parent->BorderRight;
    bor_h = (screen != 0)
        ? (int)screen->WBorTop + (int)screen->WBorBottom +
          ((screen->Font != 0) ? (int)screen->Font->ta_YSize + 1 : 11)
        : (int)parent->BorderTop + (int)parent->BorderBottom;
    ui.row_h = lh + 8;
    ui.top = 8 + lh + 8;
    if (screen != 0 &&
        ui.top + count * ui.row_h + 6 + lh + 8 + 10 + bor_h >
            (int)screen->Height) {
        ui.row_h = lh + 6; /* a low screen: the lines closer together */
        ui.top = 6 + lh + 4;
    }
    ui.btn_y = ui.top + count * ui.row_h + 6;
    ui.base.ih = ui.btn_y + lh + 8 + 10;
    ui.base.iw = 360;
    i = 0;
    tags[i].ti_Tag = WA_Title;
    tags[i++].ti_Data = TG_GUI_TAG(title);
    tags[i].ti_Tag = WA_InnerWidth;
    tags[i++].ti_Data = (ULONG)ui.base.iw;
    tags[i].ti_Tag = WA_InnerHeight;
    tags[i++].ti_Data = (ULONG)ui.base.ih;
    tags[i].ti_Tag = WA_Left;
    tags[i++].ti_Data = (ULONG)0;
    tags[i].ti_Tag = WA_Top;
    tags[i++].ti_Data = (ULONG)0;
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
                        IDCMP_MOUSEBUTTONS | IDCMP_REFRESHWINDOW;
    tags[i].ti_Tag = WA_CustomScreen;
    tags[i++].ti_Data = TG_GUI_TAG(screen);
    tags[i].ti_Tag = TAG_END;
    tags[i++].ti_Data = 0;
    /* The width wants the font: measured on the parent's rastport, which
       has it, then the box centred over the window. */
    {
        struct RastPort *rp = main_ctx->rport != 0 ? main_ctx->rport
                                                   : parent->RPort;
        int widest = 0;
        int k;

        for (k = 0; k <= count; ++k) {
            const char *t = k < count ? labels[k] : ui.info;
            unsigned long len = (unsigned long)strlen(t);
            int w = (main_ctx->bitmap_text_compat
                         ? tg_gui_amiga_bitmap_text_width(rp, t, len)
                         : (int)TextLength(rp, (STRPTR)t, (UWORD)len)) +
                    (k < count ? 12 + lh + 6 + 16 : 16);

            if (w > widest) {
                widest = w;
            }
        }
        if (widest > ui.base.iw) {
            ui.base.iw = widest;
        }
        if (screen != 0 && ui.base.iw > (int)screen->Width - 40) {
            ui.base.iw = (int)screen->Width - 40;
        }
        tags[1].ti_Data = (ULONG)ui.base.iw;
        init_l = (int)parent->LeftEdge +
                 (((int)parent->Width - (ui.base.iw + bor_w)) / 2);
        init_t = (int)parent->TopEdge +
                 (((int)parent->Height - (ui.base.ih + bor_h)) / 2);
        if (screen != 0) {
            if (init_l + ui.base.iw + bor_w > (int)screen->Width) {
                init_l = (int)screen->Width - (ui.base.iw + bor_w);
            }
            if (init_t + ui.base.ih + bor_h > (int)screen->Height) {
                init_t = (int)screen->Height - (ui.base.ih + bor_h);
            }
        }
        tags[3].ti_Data = (ULONG)(init_l < 0 ? 0 : init_l);
        tags[4].ti_Data = (ULONG)(init_t < 0 ? 0 : init_t);
    }
    ui.base.win = OpenWindowTagList(0, tags);
    if (ui.base.win == 0) {
        return 0;
    }
    if (main_ctx->rport != 0 && main_ctx->rport->Font != 0) {
        SetFont(ui.base.win->RPort, main_ctx->rport->Font);
    }
    tg_gui_check_paint(&ui);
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
            int ix = (int)msg->MouseX - (int)ui.base.win->BorderLeft;
            int iy = (int)msg->MouseY - (int)ui.base.win->BorderTop;

            ReplyMsg((struct Message *)msg);
            if (cls == IDCMP_CLOSEWINDOW) {
                done = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                BeginRefresh(ui.base.win);
                tg_gui_check_paint(&ui);
                EndRefresh(ui.base.win, TRUE);
            } else if (cls == IDCMP_RAWKEY) {
                if (code == 0x4cU) { /* cursor up */
                    tg_gui_check_focus(&ui, ui.focus - 1);
                } else if (code == 0x4dU) { /* cursor down */
                    tg_gui_check_focus(&ui, ui.focus + 1);
                }
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code == 27U) {
                    done = 1;
                } else if (code == 13U) {
                    result = 1;
                    done = 1;
                } else if (code == 9U) {
                    tg_gui_check_focus(
                        &ui, ui.focus +
                             ((qual & (IEQUALIFIER_LSHIFT |
                                       IEQUALIFIER_RSHIFT)) != 0 ? -1 : 1));
                } else if (code == 32U) {
                    if (ui.focus < ui.count) {
                        tg_gui_check_toggle(&ui, ui.focus);
                        tg_gui_check_row(&ui, ui.focus);
                    } else {
                        result = 1;
                        done = 1;
                    }
                }
            } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                if (iy >= ui.btn_y && iy < ui.btn_y + lh + 8) {
                    if (ix >= ui.btn_x[0] && ix < ui.btn_x[0] + ui.btn_w[0]) {
                        result = 1;
                        done = 1;
                    } else if (ix >= ui.btn_x[1] &&
                               ix < ui.btn_x[1] + ui.btn_w[1]) {
                        done = 1;
                    }
                } else if (iy >= ui.top &&
                           iy < ui.top + ui.count * ui.row_h) {
                    int k = (iy - ui.top) / ui.row_h;

                    tg_gui_check_toggle(&ui, k);
                    tg_gui_check_focus(&ui, k);
                    tg_gui_check_row(&ui, k);
                }
            }
        }
    }
    CloseWindow(ui.base.win);
    return result;
}

/* 0.9 step 12: the calendar of Go to date. A month in a grid, Monday
   first, the arrows of its title line for the months around it; a click
   on a day chooses it, the cursor keys move the day (up and down a week),
   "<" and ">" the month, Return chooses, Esc gives up. */
typedef struct tg_gui_cal_ui {
    tg_gui_sendphoto_ui base;
    int year;
    int month;
    int day;           /* the one with the focus */
    int today_y;
    int today_m;
    int today_d;
    int cell_w;
    int cell_h;
    int grid_y;        /* the first week's line */
    int head_h;        /* the title line */
} tg_gui_cal_ui;

static void tg_gui_cal_paint(tg_gui_cal_ui *ui)
{
    static const long months[12] = {
        MSG_G_JANUARY, MSG_G_FEBRUARY, MSG_G_MARCH, MSG_G_APRIL, MSG_G_MAY,
        MSG_G_JUNE, MSG_G_JULY, MSG_G_AUGUST, MSG_G_SEPTEMBER, MSG_G_OCTOBER,
        MSG_G_NOVEMBER, MSG_G_DECEMBER
    };
    static const char *const months_en[12] = {
        MSG_G_JANUARY_STR, MSG_G_FEBRUARY_STR, MSG_G_MARCH_STR,
        MSG_G_APRIL_STR, MSG_G_MAY_STR, MSG_G_JUNE_STR, MSG_G_JULY_STR,
        MSG_G_AUGUST_STR, MSG_G_SEPTEMBER_STR, MSG_G_OCTOBER_STR,
        MSG_G_NOVEMBER_STR, MSG_G_DECEMBER_STR
    };
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    const char *wd = TG_STR(MSG_W_CAL_WEEKDAYS);
    char title[40];
    char num[12];
    int first = tg_gui_month_first_weekday(ui->year, ui->month);
    int days = tg_gui_month_days(ui->year, ui->month);
    int k;
    int w;

    tg_gui_sendphoto_box(b, TG_GUI_PEN_WINDOW, 0, 0, b->iw, b->ih);
    /* "<   December 2026   >" */
    sprintf(title, "%.20s %d",
            tg_str(months[ui->month - 1], months_en[ui->month - 1]),
            ui->year % 10000);
    w = tg_gui_sendphoto_text_width(b, title, (unsigned long)strlen(title));
    tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT, (b->iw - w) / 2,
                          6 + ascent, title, (unsigned long)strlen(title));
    tg_gui_sendphoto_box(b, TG_GUI_PEN_SURFACE, 6, 4, ui->cell_w, lh + 4);
    tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT,
                          6 + (ui->cell_w -
                               tg_gui_sendphoto_text_width(b, "<", 1UL)) / 2,
                          6 + ascent, "<", 1UL);
    tg_gui_sendphoto_box(b, TG_GUI_PEN_SURFACE, b->iw - 6 - ui->cell_w, 4,
                         ui->cell_w, lh + 4);
    tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT,
                          b->iw - 6 - ui->cell_w +
                              (ui->cell_w -
                               tg_gui_sendphoto_text_width(b, ">", 1UL)) / 2,
                          6 + ascent, ">", 1UL);
    /* the weekdays: the catalog's seven words, a space between */
    for (k = 0; k < 7; ++k) {
        const char *p = wd;
        unsigned long len = 0UL;
        int j;

        for (j = 0; j < k && *p != '\0'; ++j) {
            while (*p != '\0' && *p != ' ') {
                ++p;
            }
            while (*p == ' ') {
                ++p;
            }
        }
        while (p[len] != '\0' && p[len] != ' ') {
            ++len;
        }
        w = tg_gui_sendphoto_text_width(b, p, len);
        tg_gui_sendphoto_text(b, k >= 5 ? TG_GUI_PEN_ACCENT
                                        : TG_GUI_PEN_TEXT_DIM,
                              8 + k * ui->cell_w + (ui->cell_w - w) / 2,
                              ui->head_h + 4 + ascent, p, len);
    }
    for (k = 1; k <= days; ++k) {
        int at = first + k - 1;
        int x = 8 + (at % 7) * ui->cell_w;
        int y = ui->grid_y + (at / 7) * ui->cell_h;
        int focus = k == ui->day;
        int today = ui->year == ui->today_y && ui->month == ui->today_m &&
                    k == ui->today_d;

        if (focus) {
            tg_gui_sendphoto_box(b, TG_GUI_PEN_ACCENT, x + 1, y + 1,
                                 ui->cell_w - 2, ui->cell_h - 2);
        }
        sprintf(num, "%d", k);
        w = tg_gui_sendphoto_text_width(b, num, (unsigned long)strlen(num));
        tg_gui_sendphoto_text(b, focus   ? TG_GUI_PEN_ACCENT_TEXT
                                 : today ? TG_GUI_PEN_ACCENT
                                         : TG_GUI_PEN_TEXT,
                              x + (ui->cell_w - w) / 2,
                              y + (ui->cell_h - lh) / 2 + ascent, num,
                              (unsigned long)strlen(num));
        if (today) { /* today underlined */
            tg_gui_sendphoto_box(b, focus ? TG_GUI_PEN_ACCENT_TEXT
                                          : TG_GUI_PEN_ACCENT,
                                 x + (ui->cell_w - w) / 2,
                                 y + (ui->cell_h - lh) / 2 + lh, w, 2);
        }
    }
}

/* The month moved by `by` (one back or on), the day kept where it can be. */
static void tg_gui_cal_month(tg_gui_cal_ui *ui, int by)
{
    ui->month += by;
    if (ui->month < 1) {
        ui->month = 12;
        --ui->year;
    } else if (ui->month > 12) {
        ui->month = 1;
        ++ui->year;
    }
    if (ui->day > tg_gui_month_days(ui->year, ui->month)) {
        ui->day = tg_gui_month_days(ui->year, ui->month);
    }
}

/* The focus moved by `by` days, into the months around when it leaves. */
static void tg_gui_cal_step(tg_gui_cal_ui *ui, int by)
{
    ui->day += by;
    while (ui->day < 1) {
        tg_gui_cal_month(ui, -1);
        ui->day += tg_gui_month_days(ui->year, ui->month);
    }
    while (ui->day > tg_gui_month_days(ui->year, ui->month)) {
        ui->day -= tg_gui_month_days(ui->year, ui->month);
        tg_gui_cal_month(ui, 1);
    }
}

/* Shows the calendar over the window; 1 and the day chosen, 0 given up. */
static int tg_gui_window_calendar(tg_gui_amiga_ctx *main_ctx,
                                  struct Window *parent, unsigned long today,
                                  int *year, int *month, int *day)
{
    tg_gui_cal_ui ui;
    struct TagItem tags[16];
    struct Screen *screen;
    struct RastPort *mrp;
    int lh;
    int i;
    int result = 0;
    int done = 0;
    int bor_w;
    int bor_h;
    int init_l;
    int init_t;

    if (main_ctx == 0 || parent == 0) {
        return 0;
    }
    memset(&ui, 0, sizeof(ui));
    ui.base.main_ctx = main_ctx;
    /* today, from the day count the chat's dates use (days since 1970,
       from 1); unknown: the first of January 2025 */
    ui.today_y = 2025;
    ui.today_m = 1;
    ui.today_d = 1;
    if (today != 0UL) {
        unsigned long z = today - 1UL + 719468UL;
        unsigned long era = z / 146097UL;
        unsigned long doe = z - era * 146097UL;
        unsigned long yoe = (doe - doe / 1460UL + doe / 36524UL -
                             doe / 146096UL) / 365UL;
        unsigned long doy = doe - (365UL * yoe + yoe / 4UL - yoe / 100UL);
        unsigned long mp = (5UL * doy + 2UL) / 153UL;

        ui.today_d = (int)(doy - (153UL * mp + 2UL) / 5UL + 1UL);
        ui.today_m = (int)(mp < 10UL ? mp + 3UL : mp - 9UL);
        ui.today_y = (int)(yoe + era * 400UL) + (ui.today_m <= 2 ? 1 : 0);
    }
    ui.year = ui.today_y;
    ui.month = ui.today_m;
    ui.day = ui.today_d;
    lh = main_ctx->line_h;
    mrp = main_ctx->rport != 0 ? main_ctx->rport : parent->RPort;
    ui.cell_w = (main_ctx->bitmap_text_compat
                     ? tg_gui_amiga_bitmap_text_width(mrp, "88", 2UL)
                     : (int)TextLength(mrp, (STRPTR) "88", 2)) + 14;
    if (ui.cell_w < lh + 8) {
        ui.cell_w = lh + 8;
    }
    ui.cell_h = lh + 6;
    ui.head_h = lh + 12;
    ui.grid_y = ui.head_h + lh + 8;
    ui.base.iw = 7 * ui.cell_w + 16;
    ui.base.ih = ui.grid_y + 6 * ui.cell_h + 8;
    screen = parent->WScreen;
    bor_w = (screen != 0) ? (int)screen->WBorLeft + (int)screen->WBorRight
                          : (int)parent->BorderLeft + (int)parent->BorderRight;
    bor_h = (screen != 0)
        ? (int)screen->WBorTop + (int)screen->WBorBottom +
          ((screen->Font != 0) ? (int)screen->Font->ta_YSize + 1 : 11)
        : (int)parent->BorderTop + (int)parent->BorderBottom;
    init_l = (int)parent->LeftEdge +
             (((int)parent->Width - (ui.base.iw + bor_w)) / 2);
    init_t = (int)parent->TopEdge +
             (((int)parent->Height - (ui.base.ih + bor_h)) / 2);
    i = 0;
    tags[i].ti_Tag = WA_Title;
    tags[i++].ti_Data = TG_GUI_TAG(TG_STR(MSG_W_CAL_TITLE));
    tags[i].ti_Tag = WA_InnerWidth;
    tags[i++].ti_Data = (ULONG)ui.base.iw;
    tags[i].ti_Tag = WA_InnerHeight;
    tags[i++].ti_Data = (ULONG)ui.base.ih;
    tags[i].ti_Tag = WA_Left;
    tags[i++].ti_Data = (ULONG)(init_l < 0 ? 0 : init_l);
    tags[i].ti_Tag = WA_Top;
    tags[i++].ti_Data = (ULONG)(init_t < 0 ? 0 : init_t);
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
                        IDCMP_MOUSEBUTTONS | IDCMP_REFRESHWINDOW;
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
    tg_gui_cal_paint(&ui);
    ActivateWindow(ui.base.win);
    while (!done) {
        struct IntuiMessage *msg;

        TG_GUI_PHASE("calendar wait");
        Wait(1UL << ui.base.win->UserPort->mp_SigBit);
        while ((msg = (struct IntuiMessage *)GetMsg(
                    ui.base.win->UserPort)) != 0) {
            ULONG cls = msg->Class;
            UWORD code = msg->Code;
            int ix = (int)msg->MouseX - (int)ui.base.win->BorderLeft;
            int iy = (int)msg->MouseY - (int)ui.base.win->BorderTop;
            int redraw = 0;

            ReplyMsg((struct Message *)msg);
            if (done) {
                continue;
            }
            if (cls == IDCMP_CLOSEWINDOW) {
                done = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                BeginRefresh(ui.base.win);
                tg_gui_cal_paint(&ui);
                EndRefresh(ui.base.win, TRUE);
            } else if (cls == IDCMP_RAWKEY) {
                if (code == 0x4fU || code == 0x4eU) { /* left, right */
                    tg_gui_cal_step(&ui, code == 0x4fU ? -1 : 1);
                    redraw = 1;
                } else if (code == 0x4cU || code == 0x4dU) { /* up, down */
                    tg_gui_cal_step(&ui, code == 0x4cU ? -7 : 7);
                    redraw = 1;
                }
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code == 27U) {
                    done = 1;
                } else if (code == 13U || code == 32U) {
                    result = 1;
                    done = 1;
                } else if (code == '<' || code == ',') {
                    tg_gui_cal_month(&ui, -1);
                    redraw = 1;
                } else if (code == '>' || code == '.') {
                    tg_gui_cal_month(&ui, 1);
                    redraw = 1;
                }
            } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                if (iy >= 4 && iy < 8 + lh) {
                    if (ix >= 6 && ix < 6 + ui.cell_w) {
                        tg_gui_cal_month(&ui, -1);
                        redraw = 1;
                    } else if (ix >= ui.base.iw - 6 - ui.cell_w &&
                               ix < ui.base.iw - 6) {
                        tg_gui_cal_month(&ui, 1);
                        redraw = 1;
                    }
                } else if (iy >= ui.grid_y && ix >= 8 &&
                           ix < 8 + 7 * ui.cell_w) {
                    int at = ((iy - ui.grid_y) / ui.cell_h) * 7 +
                             (ix - 8) / ui.cell_w;
                    int d = at - tg_gui_month_first_weekday(ui.year,
                                                            ui.month) + 1;

                    if (d >= 1 &&
                        d <= tg_gui_month_days(ui.year, ui.month)) {
                        ui.day = d;
                        result = 1;
                        done = 1;
                    }
                }
            }
            if (redraw && !done) {
                tg_gui_cal_paint(&ui);
            }
        }
    }
    CloseWindow(ui.base.win);
    if (result) {
        *year = ui.year;
        *month = ui.month;
        *day = ui.day;
    }
    return result;
}

/* 0.9 step 5: an invite link as a QR code, the link under it, Copy and
   Close. The code on white with the darkest pen, as the login screen. */
typedef struct tg_gui_qrbox_ui {
    tg_gui_sendphoto_ui base;
    const char *link;
    tg_qr_code *code;
    int ready;
    int mw, mh, quiet, cells;
    int qr_x, qr_y;
    int link_y;
    int btn_y;
    int btn_x[2];
    int btn_w[2]; /* Copy, Close */
} tg_gui_qrbox_ui;

static void tg_gui_qrbox_paint(tg_gui_qrbox_ui *ui)
{
    tg_gui_sendphoto_ui *b = &ui->base;
    struct RastPort *rp = b->win->RPort;
    int lh = b->main_ctx->line_h;
    int ascent = (rp->Font != 0) ? (int)rp->Font->tf_Baseline : lh - 2;
    const char *labels[2];
    unsigned long len;
    int x;
    int y;
    int i;

    tg_gui_sendphoto_box(b, TG_GUI_PEN_WINDOW, 0, 0, b->iw, b->ih);
    if (ui->ready) {
        tg_gui_sendphoto_box(b, TG_GUI_PEN_BADGE_TEXT, ui->qr_x, ui->qr_y,
                             ui->cells * ui->mw, ui->cells * ui->mh);
        for (y = 0; y < ui->code->size; ++y) {
            x = 0;
            while (x < ui->code->size) {
                int run = 0;

                while (x + run < ui->code->size &&
                       tg_qr_dark(ui->code, x + run, y)) {
                    ++run;
                }
                if (run > 0) {
                    tg_gui_sendphoto_box(
                        b, TG_GUI_PEN_WINDOW,
                        ui->qr_x + (x + ui->quiet) * ui->mw,
                        ui->qr_y + (y + ui->quiet) * ui->mh, run * ui->mw,
                        ui->mh);
                    x += run;
                } else {
                    ++x;
                }
            }
        }
    }
    /* the link, its tail cut when the box is narrow */
    len = (unsigned long)strlen(ui->link);
    while (len > 0UL &&
           tg_gui_sendphoto_text_width(b, ui->link, len) > b->iw - 16) {
        --len;
    }
    x = (b->iw - tg_gui_sendphoto_text_width(b, ui->link, len)) / 2;
    tg_gui_sendphoto_text(b, TG_GUI_PEN_TEXT, x < 8 ? 8 : x,
                          ui->link_y + ascent, ui->link, len);
    labels[0] = TG_STR(MSG_W_COPY);
    labels[1] = TG_STR(MSG_W_CLOSE);
    x = b->iw - 8;
    for (i = 1; i >= 0; --i) {
        ui->btn_w[i] = tg_gui_sendphoto_text_width(
                           b, labels[i], (unsigned long)strlen(labels[i])) +
                       16;
        x -= ui->btn_w[i];
        ui->btn_x[i] = x;
        x -= 6;
    }
    for (i = 0; i < 2; ++i) {
        tg_gui_sendphoto_box(b, i == 0 ? TG_GUI_PEN_ACCENT : TG_GUI_PEN_SURFACE,
                             ui->btn_x[i], ui->btn_y, ui->btn_w[i], lh + 8);
        tg_gui_sendphoto_text(b, i == 0 ? TG_GUI_PEN_ACCENT_TEXT
                                        : TG_GUI_PEN_TEXT,
                              ui->btn_x[i] + 8, ui->btn_y + 4 + ascent,
                              labels[i], (unsigned long)strlen(labels[i]));
    }
}

/* The box over the window until Close, Esc or the close gadget; Copy (or
   Return, or C) puts the link on the clipboard: 1 when it was copied. */
static int tg_gui_window_qr_dialog(tg_gui_amiga_ctx *main_ctx,
                                   struct Window *parent, const char *link)
{
    static tg_qr_code code;
    tg_gui_qrbox_ui ui;
    struct TagItem tags[16];
    struct Screen *screen;
    struct RastPort *mrp;
    unsigned long len;
    int lh;
    int i;
    int copied = 0;
    int done = 0;
    int bor_w;
    int bor_h;
    int init_l;
    int init_t;
    int room_w;
    int room_h;
    int text_w;

    if (main_ctx == 0 || parent == 0 || link == 0 || link[0] == '\0') {
        return 0;
    }
    memset(&ui, 0, sizeof(ui));
    ui.base.main_ctx = main_ctx;
    ui.link = link;
    ui.code = &code;
    len = (unsigned long)strlen(link);
    ui.ready = tg_qr_encode((const unsigned char *)link, len, -1, &code) == 0;
    lh = main_ctx->line_h;
    screen = parent->WScreen;
    bor_w = (screen != 0) ? (int)screen->WBorLeft + (int)screen->WBorRight
                          : (int)parent->BorderLeft + (int)parent->BorderRight;
    bor_h = (screen != 0)
        ? (int)screen->WBorTop + (int)screen->WBorBottom +
          ((screen->Font != 0) ? (int)screen->Font->ta_YSize + 1 : 11)
        : (int)parent->BorderTop + (int)parent->BorderBottom;
    ui.quiet = 4;
    ui.cells = (ui.ready ? code.size : 29) + 2 * ui.quiet;
    room_w = (screen != 0 ? (int)screen->Width : 640) - bor_w - 40;
    room_h = (screen != 0 ? (int)screen->Height : 256) - bor_h -
             (2 * lh + 40);
    if (room_w > 6 * ui.cells) {
        room_w = 6 * ui.cells; /* big enough for a phone, no bigger */
    }
    tg_qr_module_size(room_w, room_h, ui.cells, tg_qr_screen_ratio(screen, 0),
                      1, &ui.mw, &ui.mh);
    if (!ui.ready) {
        ui.mw = ui.mh = 0;
    }
    mrp = main_ctx->rport != 0 ? main_ctx->rport : parent->RPort;
    text_w = (main_ctx->bitmap_text_compat
                  ? tg_gui_amiga_bitmap_text_width(mrp, link, len)
                  : (int)TextLength(mrp, (STRPTR)link, (UWORD)len)) +
             32; /* 16 a side: at 16 the link touched the border on OS4 */
    ui.base.iw = ui.cells * ui.mw + 16;
    if (text_w > ui.base.iw) {
        ui.base.iw = text_w;
    }
    if (ui.base.iw < 240) {
        ui.base.iw = 240;
    }
    if (screen != 0 && ui.base.iw > (int)screen->Width - bor_w - 8) {
        ui.base.iw = (int)screen->Width - bor_w - 8;
    }
    ui.qr_x = (ui.base.iw - ui.cells * ui.mw) / 2;
    ui.qr_y = 8;
    ui.link_y = ui.qr_y + ui.cells * ui.mh + 8;
    ui.btn_y = ui.link_y + lh + 8;
    ui.base.ih = ui.btn_y + lh + 8 + 8;
    init_l = (int)parent->LeftEdge +
             (((int)parent->Width - (ui.base.iw + bor_w)) / 2);
    init_t = (int)parent->TopEdge +
             (((int)parent->Height - (ui.base.ih + bor_h)) / 2);
    if (screen != 0) {
        if (init_l + ui.base.iw + bor_w > (int)screen->Width) {
            init_l = (int)screen->Width - (ui.base.iw + bor_w);
        }
        if (init_t + ui.base.ih + bor_h > (int)screen->Height) {
            init_t = (int)screen->Height - (ui.base.ih + bor_h);
        }
    }
    i = 0;
    tags[i].ti_Tag = WA_Title;
    tags[i++].ti_Data = TG_GUI_TAG(TG_STR(MSG_W_INVITE_LINK));
    tags[i].ti_Tag = WA_InnerWidth;
    tags[i++].ti_Data = (ULONG)ui.base.iw;
    tags[i].ti_Tag = WA_InnerHeight;
    tags[i++].ti_Data = (ULONG)ui.base.ih;
    tags[i].ti_Tag = WA_Left;
    tags[i++].ti_Data = (ULONG)(init_l < 0 ? 0 : init_l);
    tags[i].ti_Tag = WA_Top;
    tags[i++].ti_Data = (ULONG)(init_t < 0 ? 0 : init_t);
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
                        IDCMP_MOUSEBUTTONS | IDCMP_REFRESHWINDOW;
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
    tg_gui_qrbox_paint(&ui);
    ActivateWindow(ui.base.win);
    while (!done) {
        struct IntuiMessage *msg;

        TG_GUI_PHASE("qr wait");
        Wait(1UL << ui.base.win->UserPort->mp_SigBit);
        while ((msg = (struct IntuiMessage *)GetMsg(
                    ui.base.win->UserPort)) != 0) {
            ULONG cls = msg->Class;
            UWORD code_key = msg->Code;
            int ix = (int)msg->MouseX - (int)ui.base.win->BorderLeft;
            int iy = (int)msg->MouseY - (int)ui.base.win->BorderTop;
            int copy = 0;

            ReplyMsg((struct Message *)msg);
            if (cls == IDCMP_CLOSEWINDOW) {
                done = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                BeginRefresh(ui.base.win);
                tg_gui_qrbox_paint(&ui);
                EndRefresh(ui.base.win, TRUE);
            } else if (cls == IDCMP_VANILLAKEY) {
                if (code_key == 27U) {
                    done = 1;
                } else if (code_key == 13U || code_key == 'c' ||
                           code_key == 'C') {
                    copy = 1;
                }
            } else if (cls == IDCMP_MOUSEBUTTONS && code_key == SELECTDOWN &&
                       iy >= ui.btn_y && iy < ui.btn_y + lh + 8) {
                if (ix >= ui.btn_x[0] && ix < ui.btn_x[0] + ui.btn_w[0]) {
                    copy = 1;
                } else if (ix >= ui.btn_x[1] &&
                           ix < ui.btn_x[1] + ui.btn_w[1]) {
                    done = 1;
                }
            }
            if (copy && tg_gui_clip_write_text(link)) {
                copied = 1;
                done = 1;
            }
        }
    }
    CloseWindow(ui.base.win);
    return copied;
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
static int tg_gui_window_toggle_mute(tg_gui_state *state,
                                     tg_gui_backend *backend,
                                     const tg_gui_chat *chat,
                                     tg_gui_notify_override *value)
{
    int here = value->choice == TG_GUI_NOTIFY_MUTE;
    int want = !(state->ctx_muted || here);
    int done = -1; /* Telegram was not asked, or did not answer */

    if (chat->index != TG_GUI_SAVED_PEER_INDEX && tg_gui_session_is_open()) {
        tg_gui_frontend_ui ui;

        tg_gui_window_front_ui(&ui, backend);
        done = tg_gui_frontend_mute(state, chat->index, want, &ui);
        if (done == 0 || (want && done > 0)) {
            return 0; /* cancelled, or muted on every device */
        }
    }
    if (want) {
        value->choice = TG_GUI_NOTIFY_MUTE;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           chat->index == TG_GUI_SAVED_PEER_INDEX
                               ? TG_STR(MSG_ST_MUTED)
                               : TG_STR(MSG_ST_MUTED_ON_THIS_MACHINE_ONLY));
        return 1;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       done > 0 || chat->index == TG_GUI_SAVED_PEER_INDEX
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
static void tg_gui_window_leave_chat(tg_gui_state *state, int sel,
                                     tg_gui_backend *backend)
{
    tg_gui_frontend_ui ui;
    char name[TG_GUI_NAME_MAX];
    unsigned long idx;
    int was_open;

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
    tg_gui_window_front_ui(&ui, backend);
    if (!tg_gui_frontend_leave(state, idx, name, &ui)) {
        return; /* cancelled, or refused: the status line says so */
    }
    state->nav_chat = -1;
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
static void tg_gui_window_block_chat(tg_gui_state *state, int sel,
                                     tg_gui_backend *backend)
{
    tg_gui_frontend_ui ui;
    char name[TG_GUI_NAME_MAX];
    unsigned long idx;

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
    tg_gui_window_front_ui(&ui, backend);
    (void)tg_gui_frontend_block(state, idx, name, state->ctx_blocked, &ui);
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

/* Open, or Show in drawer, on a message whose file a download from here
   saved. */
static void tg_gui_window_file_open(tg_gui_state *state,
                                    tg_gui_backend *backend,
                                    unsigned long message_id, int show)
{
    tg_gui_frontend_ui ui;

    tg_gui_window_front_ui(&ui, backend);
    tg_gui_open_saved(state, message_id, show, &ui);
    tg_gui_window_paint(state, backend);
}

/* The video waiting for its download to end before Play hands it on (its
   message id; 0 = none). One transfer runs at a time, so the download that
   ends is the one Play started. */
static unsigned long tg_gui_play_after = 0UL;

/* 1.0: Help shows the keys, and opens the AmigaGuide manual beside the
   program when it is there: the Italian one when the Locale puts Italian
   first, the English one otherwise, in MultiView. */
static void tg_gui_window_help(struct Window *win)
{
    struct EasyStruct es;
    const char *guide = 0;
    char want[48];
    BPTR lock;

    if (tg_locale_wanted(0, want, sizeof(want)) &&
        (strcmp(want, "italiano") == 0 || strcmp(want, "italian") == 0)) {
        lock = Lock((CONST_STRPTR)"Manuale-IT.guide", SHARED_LOCK);
        if (lock != 0) {
            UnLock(lock);
            guide = "Manuale-IT.guide";
        }
    }
    if (guide == 0) {
        lock = Lock((CONST_STRPTR)"Manual-EN.guide", SHARED_LOCK);
        if (lock != 0) {
            UnLock(lock);
            guide = "Manual-EN.guide";
        }
    }
    if (guide == 0) {
        tg_gui_amiga_easyreq(win, TG_STR(MSG_HELP_TITLE),
                             TG_STR(MSG_HELP_TEXT));
        return;
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_HELP_TITLE);
    es.es_TextFormat = (APTR)TG_STR(MSG_HELP_TEXT);
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_MANUAL_OK);
    if (tg_gui_amiga_easyreq_args(win, &es) == 1L) {
        (void)tg_gui_open_player("SYS:Utilities/MultiView", guide);
    }
}

/* ---- Play while the video downloads ---------------------------------- */
/* A video Telegram marks streamable (its index first) need not wait for
   the end of its download: the player of the settings reads it from
   PIPE:Amigram-<id> while the pieces arrive. The window writes them into
   the pipe with DOS packets it does not wait for, one at a time, their
   reply on a port of its own that wakes the loop, so the window goes on
   at the player's pace or the line's, whichever is slower. The player
   starts once, at the speed measured so far, the rest of the file will be
   here before the player gets to it. Pieces wait in memory up to a bound;
   past it (the line faster than the film) the rest comes from the file
   once the download has closed it. One stream at a time. */
#if defined(__mc68000__) || defined(__m68k__)
#define TG_STREAM_QUEUE_MAX (2UL * 1048576UL)
#else
#define TG_STREAM_QUEUE_MAX (8UL * 1048576UL)
#endif
#define TG_STREAM_PREBUFFER 196608UL /* never on less than this */
#define TG_STREAM_BLOCK 65536UL      /* read from the file after the end */
#define TG_STREAM_WAIT_SECS 2UL      /* and never before this much time */

#if defined(__AROS__)
#define TG_STREAM_ARG(x) ((SIPTR)(x))
#else
#define TG_STREAM_ARG(x) ((LONG)(x))
#endif

typedef struct tg_stream_piece {
    struct tg_stream_piece *next;
    unsigned long len;
    unsigned char data[1];
} tg_stream_piece;

static struct {
    int armed;            /* Play chose a streamable video, it downloads */
    int playing;          /* the player was started on the pipe */
    int dead;             /* the player stopped reading: nothing more */
    int done;             /* the download ended */
    int overflow;         /* the rest comes from the file after the end */
    int in_flight;        /* a write packet is with the pipe */
    unsigned long msg_id;
    unsigned long size;
    unsigned long duration;
    unsigned long next;   /* first byte of the video not yet taken */
    unsigned long queued; /* bytes waiting in memory */
    unsigned long fed;    /* bytes the pipe took */
    time_t start;
    tg_stream_piece *head;
    tg_stream_piece *tail;
    tg_stream_piece *sent;    /* the piece the packet carries */
    unsigned char *block;     /* or the block read from the file */
    BPTR pipe;
    BPTR file;
    struct MsgPort *port;
    struct DosPacket *pkt;
    char name[40];
} tg_stream;

/* The video a stream gave to the player: its download's end plays
   nothing more, even when the player was closed before it. */
static unsigned long tg_stream_played_id = 0UL;

static ULONG tg_stream_sigmask(void)
{
    return tg_stream.port != 0 ? 1UL << tg_stream.port->mp_SigBit : 0UL;
}

static void tg_stream_free_queue(void)
{
    while (tg_stream.head != 0) {
        tg_stream_piece *p = tg_stream.head;

        tg_stream.head = p->next;
        FreeVec(p);
    }
    tg_stream.tail = 0;
    tg_stream.queued = 0UL;
}

/* Everything back to rest. Only with no packet in flight. */
static void tg_stream_reset(void)
{
    tg_stream_free_queue();
    if (tg_stream.sent != 0) {
        FreeVec(tg_stream.sent);
    }
    if (tg_stream.block != 0) {
        FreeVec(tg_stream.block);
    }
    if (tg_stream.pipe != 0) {
        Close(tg_stream.pipe); /* the player reads the end of the film */
    }
    if (tg_stream.file != 0) {
        Close(tg_stream.file);
    }
    if (tg_stream.pkt != 0) {
        FreeDosObject(DOS_STDPKT, tg_stream.pkt);
    }
    if (tg_stream.port != 0) {
        DeleteMsgPort(tg_stream.port);
    }
    memset(&tg_stream, 0, sizeof(tg_stream));
    tg_gui_session_transfer_set_tap(0);
}

/* A piece of the download, from the download step: kept for the pipe. */
static void tg_stream_tap(unsigned long at, const unsigned char *bytes,
                          unsigned long len)
{
    tg_stream_piece *p;
    unsigned long skip;

    if (!tg_stream.armed || tg_stream.dead || tg_stream.overflow ||
        at + len <= tg_stream.next) {
        return; /* or already taken: a reference refetched starts at 0 */
    }
    if (at > tg_stream.next) {
        tg_stream.overflow = 1; /* a hole: the file fills it */
        return;
    }
    skip = tg_stream.next - at;
    bytes += skip;
    len -= skip;
    p = 0;
    if (tg_stream.queued + len <= TG_STREAM_QUEUE_MAX) {
        p = (tg_stream_piece *)AllocVec(
            (ULONG)(sizeof(tg_stream_piece) + len), MEMF_ANY);
    }
    if (p == 0) {
        tg_stream.overflow = 1;
        return;
    }
    p->next = 0;
    p->len = len;
    memcpy(p->data, bytes, (size_t)len);
    if (tg_stream.tail != 0) {
        tg_stream.tail->next = p;
    } else {
        tg_stream.head = p;
    }
    tg_stream.tail = p;
    tg_stream.queued += len;
    tg_stream.next += len;
}

/* Play on message `message_id` started its download: arm the stream when
   it is a streamable video, a player is set and the system has a PIPE:. */
static void tg_stream_arm(const tg_gui_state *state,
                          unsigned long message_id)
{
    struct DosList *dl;
    int have_pipe;

    if (tg_stream.armed || tg_stream.in_flight || tg_stream.pipe != 0 ||
        state->video_player[0] == '\0' ||
        !tg_gui_session_transfer_streamable(&tg_stream.size,
                                            &tg_stream.duration)) {
        return;
    }
    dl = LockDosList(LDF_DEVICES | LDF_READ);
    have_pipe = FindDosEntry(dl, (CONST_STRPTR)"PIPE", LDF_DEVICES) != 0;
    UnLockDosList(LDF_DEVICES | LDF_READ);
    if (!have_pipe) {
        tg_gui_log("stream: no PIPE: here, the video plays after its download");
        return;
    }
    tg_stream.armed = 1;
    tg_stream.msg_id = message_id;
    tg_stream.start = time(0);
    tg_gui_session_transfer_set_tap(tg_stream_tap);
    tg_gui_log("stream: armed");
}

/* The next write to the pipe: a queued piece, or after the end a block of
   the file. 0 = nothing to send now. */
static int tg_stream_send(void)
{
    struct FileHandle *fh = (struct FileHandle *)BADDR(tg_stream.pipe);
    struct MsgPort *handler;
    unsigned char *data;
    LONG len;

    if (tg_stream.head != 0) {
        tg_stream.sent = tg_stream.head;
        tg_stream.head = tg_stream.head->next;
        if (tg_stream.head == 0) {
            tg_stream.tail = 0;
        }
        tg_stream.queued -= tg_stream.sent->len;
        data = tg_stream.sent->data;
        len = (LONG)tg_stream.sent->len;
    } else if (tg_stream.file != 0) {
        len = Read(tg_stream.file, tg_stream.block, (LONG)TG_STREAM_BLOCK);
        if (len <= 0) {
            return 0;
        }
        data = tg_stream.block;
    } else {
        return 0;
    }
#if defined(__amigaos4__)
    handler = fh->fh_MsgPort;
#else
    handler = fh->fh_Type;
#endif
    tg_stream.pkt->dp_Type = ACTION_WRITE;
    tg_stream.pkt->dp_Arg1 = fh->fh_Arg1;
    tg_stream.pkt->dp_Arg2 = TG_STREAM_ARG(data);
    tg_stream.pkt->dp_Arg3 = TG_STREAM_ARG(len);
    tg_stream.pkt->dp_Res1 = 0;
    SendPkt(tg_stream.pkt, handler, tg_stream.port);
    tg_stream.in_flight = (int)len;
    return 1;
}

/* One turn of the stream: the reply of the write in flight, then the next
   one, and at the very end the pipe closed. */
static void tg_stream_pump(void)
{
    if (!tg_stream.playing) {
        return;
    }
    if (tg_stream.in_flight != 0) {
        LONG wrote;

        if (GetMsg(tg_stream.port) == 0) {
            return; /* the player has not taken it yet */
        }
        wrote = (LONG)tg_stream.pkt->dp_Res1;
        if (wrote != (LONG)tg_stream.in_flight) {
            tg_stream.dead = 1; /* the player is gone */
            tg_gui_log("stream: the player stopped reading");
        } else {
            tg_stream.fed += (unsigned long)wrote;
        }
        tg_stream.in_flight = 0;
        if (tg_stream.sent != 0) {
            FreeVec(tg_stream.sent);
            tg_stream.sent = 0;
        }
    }
    if (tg_stream.dead) {
        tg_stream_reset();
        return;
    }
    if (!tg_stream_send() && tg_stream.done) {
        char line[80];

        sprintf(line, "stream: %lu bytes to the player, the end", tg_stream.fed);
        tg_gui_log(line);
        tg_stream_reset();
    }
}

/* After a step of its download: start the player once the rest of the
   file will be here before the player needs it. */
static void tg_stream_check(tg_gui_state *state, unsigned long got)
{
    time_t now = time(0);
    unsigned long secs;
    unsigned long rate;
    unsigned long need;
    char cmd[(2 * TG_NOTIFY_SOUND_MAX) + 16];

    if (!tg_stream.armed || tg_stream.playing || tg_stream.overflow ||
        got < TG_STREAM_PREBUFFER || now == (time_t)-1 ||
        now < tg_stream.start) {
        return;
    }
    secs = (unsigned long)(now - tg_stream.start);
    if (secs < TG_STREAM_WAIT_SECS || got > tg_stream.size) {
        return;
    }
    rate = got / secs;
    need = (tg_stream.size - got) / tg_stream.duration; /* bytes a second */
    if (need > rate / 10UL * 8UL) {
        return; /* the player would catch the download up */
    }
    sprintf(tg_stream.name, "PIPE:Amigram-%lu", tg_stream.msg_id);
    tg_stream.port = CreateMsgPort();
    tg_stream.pkt = (struct DosPacket *)AllocDosObject(DOS_STDPKT, 0);
    tg_stream.block = (unsigned char *)AllocVec(TG_STREAM_BLOCK, MEMF_ANY);
    if (tg_stream.port == 0 || tg_stream.pkt == 0 || tg_stream.block == 0 ||
        !tg_gui_player_command(cmd, sizeof(cmd), state->video_player,
                               tg_stream.name)) {
        tg_gui_log("stream: no room to start it");
        tg_stream_reset(); /* it plays after the download, as before */
        return;
    }
    /* The pipe first: MorphOS refuses a writer once a reader has the name
       ("object in use", seen on the G5), and the opening does not wait
       for a reader anywhere, the pipe keeps what comes until one does. */
    tg_stream.pipe = Open((CONST_STRPTR)tg_stream.name, MODE_NEWFILE);
    if (tg_stream.pipe == 0) {
        tg_gui_log("stream: the pipe did not open");
        tg_stream_reset(); /* it plays after the download, as before */
        return;
    }
    if (!tg_gui_open_player(state->video_player, tg_stream.name)) {
        tg_stream_reset();
        return;
    }
    tg_stream.playing = 1;
    tg_stream_played_id = tg_stream.msg_id;
    {
        char line[160];

        sprintf(line, "stream: player started at %lu of %lu bytes, %lu B/s "
                "for %lu B/s", got, tg_stream.size, rate, need);
        tg_gui_log(line);
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_HANDED_TO_THE_MEDIA_PLAYER));
    tg_stream_pump();
}

/* The download of message `played` ended (`trc` 0 = whole, saved at
   `path`). 1 = the stream gave it to the player already, Play has nothing
   more to do. */
static int tg_stream_download_ended(unsigned long played, int trc,
                                    const char *path)
{
    if (played != 0UL && played == tg_stream_played_id) {
        tg_stream_played_id = 0UL;
        if (!tg_stream.armed) {
            return 1; /* the player was closed early: not again */
        }
    } else if (!tg_stream.armed) {
        return 0;
    }
    if (played != tg_stream.msg_id) {
        /* another video's download, while the stream still feeds the
           first one's player: that stream is not its, Play plays it */
        return 0;
    }
    tg_gui_session_transfer_set_tap(0);
    if (!tg_stream.playing) {
        tg_stream_reset(); /* never started: Play plays the file */
        return 0;
    }
    tg_stream.done = 1;
    if (trc != 0) {
        tg_stream_free_queue(); /* cut short: the player gets an early end */
        tg_stream.overflow = 0;
    } else if (tg_stream.overflow && path != 0 && path[0] != '\0') {
        tg_stream.file = Open((CONST_STRPTR)path, MODE_OLDFILE);
        if (tg_stream.file != 0 &&
            Seek(tg_stream.file, (LONG)tg_stream.next, OFFSET_BEGINNING) ==
                -1) {
            Close(tg_stream.file);
            tg_stream.file = 0;
        }
    }
    tg_stream_pump();
    return 1;
}

/* The window goes away: the player gets what it has. A write the player
   never takes is waited for a few seconds, then left where it is. */
static void tg_stream_shutdown(void)
{
    int waited = 0;

    if (!tg_stream.armed && tg_stream.port == 0) {
        return;
    }
    tg_gui_session_transfer_set_tap(0);
    while (tg_stream.in_flight != 0 && waited < 30) {
        if (GetMsg(tg_stream.port) != 0) {
            tg_stream.in_flight = 0;
            break;
        }
        Delay(TICKS_PER_SECOND / 10);
        ++waited;
    }
    if (tg_stream.in_flight != 0) {
        tg_gui_log("stream: the player holds a write, left to it");
        memset(&tg_stream, 0, sizeof(tg_stream)); /* leaked on purpose */
        return;
    }
    tg_stream_reset();
}

/* Play on a video or a sound that is here: to the player of the settings,
   or to the Workbench, which opens it with what the system has for it. A
   file that is in fact a program is not run. */
/* 1.0: the voice message about to go to the Workbench is Opus on a
   MorphOS whose Reggae has no decoder for it: the status line says so,
   or the hand-over would look like sound that never comes */
static int tg_gui_voice_no_opus = 0;

static void tg_gui_window_play_path(tg_gui_state *state,
                                    tg_gui_backend *backend, const char *path)
{
    int no_opus = tg_gui_voice_no_opus;

    tg_gui_voice_no_opus = 0;
    tg_gui_open_play(state, path, no_opus);
    tg_gui_window_paint(state, backend);
}

/* 1.0: the voice message Play started at its download's end goes to the
   window's own player, not to the media player. */
static int tg_gui_play_voice = 0;
/* the chat it was started in: opening another one stops it */
static unsigned long tg_gui_voice_peer_hi = 0UL;
static unsigned long tg_gui_voice_peer_lo = 0UL;
static int tg_gui_voice_shown = -1; /* what the status line last said */
/* 1.0: what Play started is music (MorphOS, through Reggae): the status
   line does not call it a voice message */
static int tg_gui_play_music = 0;

/* A voice message heard in the window (tg_voice_*): 1 = it started, or
   the status line says why not; 0 = there is no opusfile.library or no
   AHI here, and the caller hands the file to the media player. */
static int tg_gui_window_voice_begin(tg_gui_state *state,
                                     tg_gui_backend *backend,
                                     const char *path,
                                     unsigned long message_id)
{
    int rc = tg_voice_start(path, message_id);
    char line[96];

    if (rc == TG_VOICE_NO_LIBRARY || rc == TG_VOICE_NO_AHI) {
        tg_gui_log(rc == TG_VOICE_NO_AHI ? "voice: no ahi.device"
                                         : "voice: no opusfile.library");
#if defined(__MORPHOS__)
        tg_gui_voice_no_opus = rc == TG_VOICE_NO_LIBRARY &&
                               tg_voice_file_is_opus(path);
#endif
        return 0;
    }
    if (rc == TG_VOICE_OK) {
        state->voice_playing_id = message_id;
        tg_gui_voice_peer_hi = state->open_chat_valid
                                   ? state->open_chat.peer_id_hi : 0UL;
        tg_gui_voice_peer_lo = state->open_chat_valid
                                   ? state->open_chat.peer_id_lo : 0UL;
        tg_gui_voice_shown = 0;
        if (tg_gui_play_music) {
            tg_gui_window_copy(line, sizeof(line),
                               TG_STR(MSG_ST_MUSIC_PLAYING));
            tg_gui_voice_shown = 1000;
        } else {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_VOICE_DECODING_LU), 0UL);
        }
        tg_gui_log("voice: started");
    } else {
        tg_gui_window_copy(line, sizeof(line),
                           tg_gui_play_music
                               ? TG_STR(MSG_ST_MUSIC_NOT_READ)
                           : rc == TG_VOICE_NO_MEMORY
                               ? TG_STR(MSG_ST_VOICE_NO_MEMORY)
                               : rc == TG_VOICE_TOO_BIG
                                     ? TG_STR(MSG_ST_VOICE_TOO_LONG)
                                     : TG_STR(MSG_ST_VOICE_NOT_READ));
    }
    tg_gui_window_copy(state->status, sizeof(state->status), line);
    tg_gui_window_paint(state, backend);
    return 1;
}

static void tg_gui_window_voice_end(tg_gui_state *state)
{
    tg_voice_stop();
    (void)tg_voice_poll(); /* the news of the stop is not told */
    state->voice_playing_id = 0UL;
    tg_gui_voice_shown = -1;
}

/* One turn of the voice message: a slice of decoding, the blocks to the
   sound device, and the status line when it says something new. */
static void tg_gui_window_voice_step(tg_gui_state *state,
                                     tg_gui_backend *backend)
{
    char line[96];
    int r;

    if (state->open_chat_valid &&
        (state->open_chat.peer_id_hi != tg_gui_voice_peer_hi ||
         state->open_chat.peer_id_lo != tg_gui_voice_peer_lo)) {
        tg_gui_window_voice_end(state); /* another chat was opened */
        return;
    }
    r = tg_voice_poll();
    line[0] = '\0';
    if (r == TG_VOICE_DECODING) {
        int pct = tg_voice_percent();

        if (tg_gui_voice_shown >= 0 && pct >= tg_gui_voice_shown + 5) {
            tg_gui_voice_shown = pct;
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_VOICE_DECODING_LU),
                             (unsigned long)pct);
        }
    } else if (r == TG_VOICE_PLAYING) {
        if (tg_gui_voice_shown != 1000) {
            tg_gui_voice_shown = 1000;
            tg_gui_window_copy(line, sizeof(line),
                               TG_STR(MSG_ST_VOICE_PLAYING));
        }
    } else if (r == TG_VOICE_IDLE) {
        state->voice_playing_id = 0UL; /* stopped elsewhere */
        tg_gui_voice_shown = -1;
    } else {
        tg_gui_window_copy(line, sizeof(line),
                           tg_gui_play_music
                               ? (r == TG_VOICE_FAILED
                                      ? TG_STR(MSG_ST_MUSIC_NOT_READ)
                                      : TG_STR(MSG_ST_MUSIC_ENDED))
                           : r == TG_VOICE_FAILED
                               ? TG_STR(MSG_ST_VOICE_NOT_READ)
                               : TG_STR(MSG_ST_VOICE_ENDED));
        tg_gui_log(r == TG_VOICE_FAILED ? "voice: not decoded"
                                        : "voice: played");
        state->voice_playing_id = 0UL;
        tg_gui_voice_shown = -1;
    }
    if (line[0] != '\0') {
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        tg_gui_window_paint_status(state, backend);
    }
}

/* Play on a video, voice or audio message: at once when its file is here,
   else after the download it starts now. A voice message (`voice`) plays
   in the window where it can; Play on the one playing stops it. */
static void tg_gui_window_video_play(tg_gui_state *state,
                                     tg_gui_backend *backend,
                                     unsigned long message_id, int voice)
{
    char path[200];
    int drc;

    if (voice && message_id == state->voice_playing_id) {
        tg_gui_window_voice_end(state);
        state->status[0] = '\0';
        tg_gui_window_paint(state, backend);
        return;
    }
    voice = voice && tg_voice_available();
    if (tg_gui_session_saved_path(message_id, path, sizeof(path))) {
        if (!voice ||
            !tg_gui_window_voice_begin(state, backend, path, message_id)) {
            tg_gui_window_play_path(state, backend, path);
        }
    } else if (tg_gui_session_transfer_busy()) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
        tg_gui_window_paint(state, backend);
    } else if ((drc = tg_gui_session_transfer_start_download(message_id,
                                                             stdout)) == 0) {
        tg_gui_play_after = message_id;
        tg_gui_play_voice = voice;
        if (!voice) {
            tg_stream_arm(state, message_id);
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_DOWNLOADING_TO_PLAY_ESC_CANCELS));
        tg_gui_window_paint(state, backend);
    } else {
        tg_gui_window_transfer_finished(state, backend, 1, drc,
                                        tg_gui_session_last_transfer_error());
    }
}

/* The vote on message m's poll: `mask`, none takes it back. */
static void tg_gui_window_poll_vote(tg_gui_state *state,
                                    tg_gui_backend *backend,
                                    const tg_gui_message *m,
                                    unsigned long mask)
{
    tg_gui_frontend_ui ui;

    tg_gui_window_front_ui(&ui, backend);
    (void)tg_gui_frontend_poll_vote(state, (int)(m - state->messages), mask,
                                    &ui);
    tg_gui_window_paint(state, backend);
}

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

/* Who reacted...: Telegram is asked who left the reactions of this
   message, and a requester lists them under each reaction, the way Who
   voted... does. */
static void tg_gui_window_who_reacted(tg_gui_state *state,
                                      struct Window *win,
                                      tg_gui_backend *backend,
                                      const tg_gui_message *m)
{
    static char got[2048];
    static char body[sizeof(got) + 320]; /* an emoticon outgrows its pair */
    struct EasyStruct es;
    char why[48];
    int max_lines;
    int rc;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_WHO_REACTED));
    tg_gui_window_paint(state, backend); /* the menu leaves the screen */
    rc = tg_gui_session_reactors(m->id, 56UL, got, sizeof(got), why,
                                 sizeof(why), stdout);
    if (rc != 0) {
        char line[96]; /* the status line is shorter: cut on the copy */

        if (rc == 1) {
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
    es.es_Title = (APTR)TG_STR(MSG_RQ_WHO_REACTED);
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

/* The open chat is another one, opened at message_id (0 = its end). */
static void tg_gui_window_went_to(tg_gui_state *state,
                                  unsigned long message_id)
{
    tg_gui_chat_touched = 1;
    state->nav_chat = -1;
    if (message_id == 0UL) {
        state->selected_msg = -1;
        state->transcript_scroll = 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
}

/* A click on a link to a public chat on Telegram opens that chat here, at
   the message the link names. 1 = opened here; 0 = no such link, or
   Telegram did not find the chat: the browser gets the link then. */
static int tg_gui_window_open_tme(tg_gui_state *state,
                                  tg_gui_backend *backend, const char *url)
{
    tg_gui_frontend_ui ui;
    unsigned long message_id;

    tg_gui_window_front_ui(&ui, backend);
    if (!tg_gui_open_tme(state, url, &message_id, &ui)) {
        return 0;
    }
    tg_gui_window_went_to(state, message_id);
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

/* One of a bot's buttons pressed, picked from its message's menu. */
static void tg_gui_window_key_press(tg_gui_state *state,
                                    tg_gui_backend *backend, int index)
{
    tg_gui_frontend_ui ui;
    unsigned long id;

    tg_gui_window_front_ui(&ui, backend);
    if (tg_gui_open_key(state, index, &id, &ui)) {
        tg_gui_window_went_to(state, id);
    }
    tg_gui_window_paint(state, backend);
}

static int tg_gui_window_choice_dialog(tg_gui_amiga_ctx *ctx,
                                       const char *title, const char *info,
                                       const char *const *labels, int count,
                                       int current);

/* A refusal of a profile change on the status line: Telegram's reason
   as it gave it. */
static void tg_gui_window_profile_refused(tg_gui_state *state, int rc,
                                          const char *why)
{
    if (rc == 1 && why != 0 && why[0] != '\0') {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

/* Picture... of My profile: a picture from disk, read through the
   datatypes, cut square at the part chosen, made 640 pixels a side at
   most (512 on a 68k) and sent as a JPEG written in data/. */
static void tg_gui_window_profile_picture(tg_gui_state *state,
                                          tg_gui_amiga_ctx *ctx,
                                          tg_gui_backend *backend)
{
    static char path[TG_NOTIFY_SOUND_MAX];
    static const char out_path[] = "data/telegram-profile.jpg";
    struct EasyStruct es;
    unsigned char *rgb = 0;
    unsigned char *cut = 0;
    LONG r;
    int w = 0;
    int h = 0;
    int side = 0;
    int where = 1;
    int rc;

    if (!tg_gui_window_pick_file(state, ctx->window,
                                 TG_STR(MSG_W_A_PICTURE_OF_YOU), path,
                                 sizeof(path))) {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_PREPARING_THE_PICTURE));
    tg_gui_window_paint(state, backend);
    rc = tg_image_dt_decode_rgb_max(path, 0xffffffUL,
                                    TG_IMAGE_DT_PICTURE_EDGE_MAX, &rgb, &w,
                                    &h);
    if (rc != 0 || rgb == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc == TG_IMAGE_DT_NO_MEMORY
                               ? TG_STR(MSG_ST_NOT_ENOUGH_MEMORY)
                               : TG_STR(MSG_ST_NO_DATATYPE_READS_IT));
        tg_gui_window_paint(state, backend);
        return;
    }
    if (w != h) {
        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_RQ_MY_PROFILE);
        es.es_TextFormat = (APTR)TG_STR(MSG_W_CUT_SQUARE);
        es.es_GadgetFormat =
            (APTR)(w > h ? TG_STR(MSG_RQ_LEFT_MIDDLE_RIGHT_CANCEL)
                         : TG_STR(MSG_RQ_TOP_MIDDLE_BOTTOM_CANCEL));
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        if (r == 0L) {
            free(rgb);
            tg_gui_window_copy(state->status, sizeof(state->status), "");
            tg_gui_window_paint(state, backend);
            return;
        }
        where = (int)r - 1;
    }
#if defined(__m68k__)
    rc = tg_image_square_cut(rgb, w, h, where, 512, &cut, &side);
#else
    rc = tg_image_square_cut(rgb, w, h, where, 640, &cut, &side);
#endif
    free(rgb);
    if (rc != 0 || tg_jpeg_write_file(out_path, cut, side, side, 87) != 0) {
        free(cut);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        tg_gui_window_paint(state, backend);
        return;
    }
    free(cut);
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_SENDING_THE_PICTURE));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_profile_photo(out_path, stdout);
    remove(out_path);
    if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_PICTURE_CHANGED));
    } else if (rc == 7) {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_NOT_A_PICTURE_S),
                         tg_gui_session_last_transfer_error());
    } else {
        const char *e = tg_gui_session_last_transfer_error();

        tg_gui_window_profile_refused(state, e != 0 && e[0] != '\0' ? 1 : 2,
                                      e);
    }
    tg_gui_window_paint(state, backend);
}

/* My profile...: one's own names, bio, username, birthday and personal
   channel as Telegram has them; Change... picks one of them (or the
   colour of the name) to change, Picture... sends a new picture. What
   Telegram says goes on the status line. */
static void tg_gui_window_profile(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                  tg_gui_backend *backend)
{
    static char first[96];
    static char last[96];
    static char about[256];
    static char body[960];
    static char more[320];
    static char shown_about[300];
    static char shown_first[200];
    static char shown_last[200];
    static char user[48];
    static char shown_user[96];
    static char birthday[24];
    static char channel[TG_GUI_NAME_MAX];
    static char shown_channel[TG_GUI_NAME_MAX * 2];
    static char field[64];
    static char why[64];
    static unsigned long chan_index[15];
    const char *labels[16];
    const struct tg_mtproto_profile_more *pm;
    struct EasyStruct es;
    LONG r;
    int rc;
    int k;
    int n;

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
    pm = tg_gui_session_profile_more();
    tg_gui_window_copy(state->status, sizeof(state->status), "");
    tg_gui_window_paint(state, backend);
    if (pm->username[0] != '\0') {
        sprintf(user, "@%.38s", pm->username);
    } else {
        tg_gui_window_copy(user, sizeof(user), TG_STR(MSG_W_PROFILE_NONE));
    }
    if (!pm->birthday_known) {
        tg_gui_window_copy(birthday, sizeof(birthday),
                           TG_STR(MSG_W_PROFILE_UNREAD));
    } else if (pm->day == 0) {
        tg_gui_window_copy(birthday, sizeof(birthday),
                           TG_STR(MSG_W_PROFILE_NONE));
    } else if (pm->year != 0) {
        sprintf(birthday, "%d/%d/%d", pm->day, pm->month, pm->year);
    } else {
        sprintf(birthday, "%d/%d", pm->day, pm->month);
    }
    if (!pm->channel_known) {
        tg_gui_window_copy(channel, sizeof(channel),
                           TG_STR(MSG_W_PROFILE_UNREAD));
    } else if (pm->channel_hi == 0UL && pm->channel_lo == 0UL) {
        tg_gui_window_copy(channel, sizeof(channel),
                           TG_STR(MSG_W_PROFILE_NONE));
    } else {
        tg_gui_window_copy(channel, sizeof(channel),
                           TG_STR(MSG_W_PROFILE_OTHER_CHANNEL));
        for (k = 0; k < state->chat_count; ++k) {
            if (state->chats[k].peer_id_hi == pm->channel_hi &&
                state->chats[k].peer_id_lo == pm->channel_lo) {
                tg_gui_window_copy(channel, sizeof(channel),
                                   state->chats[k].name);
                break;
            }
        }
    }
    /* every text through the helper: a '%' in a name too is doubled */
    tg_gui_requester_text(shown_first, sizeof(shown_first), first, 1);
    tg_gui_requester_text(shown_last, sizeof(shown_last), last, 1);
    tg_gui_requester_text(shown_about, sizeof(shown_about), about, 4);
    tg_gui_requester_text(shown_user, sizeof(shown_user), user, 1);
    tg_gui_requester_text(shown_channel, sizeof(shown_channel), channel, 1);
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_PROFILE_NAME_S_S_BIO_S),
                     shown_first, shown_last, shown_about);
    tg_locale_format(more, sizeof(more), TG_STR(MSG_W_PROFILE_MORE_S_S_S),
                     shown_user, birthday, shown_channel);
    if (strlen(body) + strlen(more) + 2U < sizeof(body)) {
        strcat(body, "\n");
        strcat(body, more);
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_MY_PROFILE);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_CHANGE_PICTURE_CLOSE);
    r = tg_gui_amiga_easyreq_args(ctx->window, &es);
    if (r == 2L) {
        tg_gui_window_profile_picture(state, ctx, backend);
        return;
    }
    if (r != 1L) {
        return;
    }
    labels[0] = TG_STR(MSG_W_PF_NAME);
    labels[1] = TG_STR(MSG_W_PF_BIO);
    labels[2] = TG_STR(MSG_W_PF_USERNAME);
    labels[3] = TG_STR(MSG_W_PF_BIRTHDAY);
    labels[4] = TG_STR(MSG_W_PF_CHANNEL);
    labels[5] = TG_STR(MSG_W_PF_COLOR);
    k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_MY_PROFILE),
                                    TG_STR(MSG_W_WHAT_TO_CHANGE), labels, 6,
                                    -1);
    why[0] = '\0';
    if (k == 0) {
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
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc == 0 ? TG_STR(MSG_ST_PROFILE_CHANGED)
                                   : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else if (k == 1) {
        if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_RQ_MY_PROFILE),
                                       TG_STR(MSG_W_A_FEW_WORDS_ABOUT_YOU),
                                       TG_STR(MSG_W_BIO), TG_STR(MSG_W_CHANGE),
                                       about, 141UL)) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_set_profile(0, 0, about, stdout);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc == 0 ? TG_STR(MSG_ST_PROFILE_CHANGED)
                           : rc == 3 ? TG_STR(MSG_ST_THE_BIO_IS_TOO_LONG)
                                     : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else if (k == 2) {
        tg_gui_window_copy(field, sizeof(field), pm->username);
        if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_RQ_MY_PROFILE),
                                       TG_STR(MSG_W_USERNAME_INFO),
                                       TG_STR(MSG_W_PF_USERNAME),
                                       TG_STR(MSG_W_CHANGE), field, 33UL)) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_profile_change(TG_GUI_PROFILE_USERNAME, 0UL, 0, 0,
                                           field[0] == '@' ? field + 1
                                                           : field,
                                           why, sizeof(why), stdout);
        if (rc == 0 || strcmp(why, "USERNAME_NOT_MODIFIED") == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_USERNAME_CHANGED));
        } else if (strcmp(why, "USERNAME_OCCUPIED") == 0 ||
                   strcmp(why, "USERNAME_PURCHASE_AVAILABLE") == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_USERNAME_TAKEN));
        } else if (strcmp(why, "USERNAME_INVALID") == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_USERNAME_INVALID));
        } else {
            tg_gui_window_profile_refused(state, rc, why);
        }
    } else if (k == 3) {
        int d = 0;
        int m = 0;
        int y = 0;

        tg_gui_window_copy(field, sizeof(field),
                           pm->birthday_known && pm->day != 0 ? birthday
                                                              : "");
        if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_RQ_MY_PROFILE),
                                       TG_STR(MSG_W_BIRTHDAY_INFO),
                                       TG_STR(MSG_W_BIRTHDAY_FIELD),
                                       TG_STR(MSG_W_CHANGE), field, 16UL)) {
            tg_gui_window_paint(state, backend);
            return;
        }
        n = field[0] == '\0' ? 0 : sscanf(field, "%d/%d/%d", &d, &m, &y);
        if (field[0] != '\0' &&
            (n < 2 || d < 1 || d > 31 || m < 1 || m > 12 ||
             (n == 3 && (y < 1900 || y > 2100)))) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_BIRTHDAY_INVALID));
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_profile_change(
            TG_GUI_PROFILE_BIRTHDAY, (unsigned long)d, m, n == 3 ? y : 0, 0,
            why, sizeof(why), stdout);
        if (rc == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_BIRTHDAY_CHANGED));
        } else if (strcmp(why, "BIRTHDAY_INVALID") == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_BIRTHDAY_INVALID));
        } else {
            tg_gui_window_profile_refused(state, rc, why);
        }
    } else if (k == 4) {
        /* the channels of the list this account may change */
        labels[0] = TG_STR(MSG_W_PROFILE_NONE);
        n = 0;
        for (k = 0; k < state->chat_count && n < 15; ++k) {
            int ce = state->chats[k].index != 0UL
                         ? tg_gui_session_chat_can_edit(
                               state->chats[k].index, 0, 0UL)
                         : 0;

            if (ce == 2 || ce == 4) { /* a channel, or one never asked */
                chan_index[n] = state->chats[k].index;
                labels[n + 1] = state->chats[k].name;
                ++n;
            }
        }
        if (n == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_NO_CHANNEL_OF_YOURS));
            tg_gui_window_paint(state, backend);
            return;
        }
        k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_MY_PROFILE),
                                        TG_STR(MSG_W_CHANNEL_INFO), labels,
                                        n + 1, -1);
        if (k < 0) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_profile_change(
            TG_GUI_PROFILE_CHANNEL, k == 0 ? 0UL : chan_index[k - 1], 0, 0,
            0, why, sizeof(why), stdout);
        if (rc == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_CHANNEL_CHANGED));
        } else {
            tg_gui_window_profile_refused(state, rc, why);
        }
    } else if (k == 5) {
        labels[0] = TG_STR(MSG_W_COL_RED);
        labels[1] = TG_STR(MSG_W_COL_ORANGE);
        labels[2] = TG_STR(MSG_W_COL_VIOLET);
        labels[3] = TG_STR(MSG_W_COL_GREEN);
        labels[4] = TG_STR(MSG_W_COL_CYAN);
        labels[5] = TG_STR(MSG_W_COL_BLUE);
        labels[6] = TG_STR(MSG_W_COL_PINK);
        k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_MY_PROFILE),
                                        TG_STR(MSG_W_COLOR_INFO), labels, 7,
                                        -1);
        if (k < 0) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_profile_change(TG_GUI_PROFILE_COLOR,
                                           (unsigned long)k, 0, 0, 0, why,
                                           sizeof(why), stdout);
        if (rc == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_COLOR_CHANGED));
        } else {
            tg_gui_window_profile_refused(state, rc, why);
        }
    } else {
        tg_gui_window_paint(state, backend);
        return;
    }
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

/* What stands in the sidebar in a search's place, so a row's Contact...
   can read it again: the address book, a group's members (0.9, with the
   group's number, the filter and the name looked for) or the groups in
   common with a person. */
#define TG_GUI_SIDE_CONTACTS 0
#define TG_GUI_SIDE_MEMBERS 1
#define TG_GUI_SIDE_COMMON 2
static int tg_gui_side_kind = TG_GUI_SIDE_CONTACTS;
static unsigned long tg_gui_side_peer;
static int tg_gui_side_filter;
static char tg_gui_side_query[64];
static char tg_gui_side_title[96]; /* the group's name, for requesters */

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
    tg_gui_side_kind = TG_GUI_SIDE_CONTACTS;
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

/* 0.9: a list of people or groups read into the search's place: the
   rows shown, the status line telling what they are, or why there are
   none. n is what the session said (rows, -1 no answer, -2 refused). */
static void tg_gui_window_side_list(tg_gui_state *state,
                                    tg_gui_backend *backend, int n,
                                    const char *why, int people,
                                    const char *none, const char *some,
                                    const char *first)
{
    char line[96];
    int k;

    state->add_to_on = 0; /* members or groups here, not the address book */

    if (n <= 0) {
        if (n == -2 && strcmp(why, "CHAT_ADMIN_REQUIRED") == 0) {
            /* the removed, asked by one who is no admin */
            tg_gui_window_copy(line, sizeof(line),
                               TG_STR(MSG_ST_ONLY_AN_ADMIN_SEES_THAT));
        } else if (n == -2) {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n == -2 ? line
                           : n < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                                   : none);
        tg_gui_window_paint(state, backend);
        return;
    }
    state->in_filter = 0;
    state->search_active = 1; /* ESC goes back, as from a search */
    state->msg_search_active = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    tg_gui_window_load_search_results(state);
    for (k = 0; k < state->chat_count; ++k) {
        state->chats[k].contact_row = people; /* a person's own menu */
        state->chats[k].member_can =
            people && tg_gui_side_kind == TG_GUI_SIDE_MEMBERS
                ? tg_gui_session_member_can(k)
                : 0;
        if (people) {
            /* under the name, where a long name leaves it room */
            tg_gui_window_copy(state->chats[k].preview,
                               sizeof(state->chats[k].preview),
                               tg_gui_session_search_role(k));
        }
    }
    if (first != 0 &&
        tg_gui_session_contacts_total() > (unsigned long)state->chat_count) {
        tg_locale_format(line, sizeof(line), first, state->chat_count,
                         tg_gui_session_contacts_total());
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status), some);
    }
    tg_gui_window_paint(state, backend);
}

/* The members list as last chosen, read (again). */
static void tg_gui_window_members_load(tg_gui_state *state,
                                       tg_gui_backend *backend)
{
    char why[48];
    int n;

    int asking = tg_gui_side_filter == TG_MTPROTO_MEMBERS_REQUESTS;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       asking ? TG_STR(MSG_ST_READING_THE_REQUESTS)
                              : TG_STR(MSG_ST_READING_THE_MEMBERS));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_members_run(tg_gui_side_peer, tg_gui_side_filter,
                                   tg_gui_side_query, why, sizeof(why),
                                   stdout);
    tg_gui_side_kind = TG_GUI_SIDE_MEMBERS;
    if (asking) {
        if (n == 0 && state->in_search) {
            /* the last one answered: the sidebar empty, ESC goes back */
            tg_gui_window_load_search_results(state);
        }
        tg_gui_window_side_list(state, backend, n, why, 1,
                                TG_STR(MSG_ST_NO_JOIN_REQUESTS),
                                TG_STR(MSG_ST_REQUESTS_CLICK_ONE), 0);
        return;
    }
    tg_gui_window_side_list(state, backend, n, why, 1,
                            TG_STR(MSG_ST_NOBODY_THERE),
                            TG_STR(MSG_ST_MEMBERS_CLICK_ONE),
                            TG_STR(MSG_ST_FIRST_D_OF_LU_MEMBERS));
}

/* Members... of a group's or channel's row: which of them (everyone, the
   admins, the removed, a name looked for), then they stand in the
   sidebar as the address book does, with the same menu: a click opens a
   chat with one, ESC goes back to the chats. */
static void tg_gui_window_members(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                  int sel, tg_gui_backend *backend)
{
    static char shown[200];
    static char body[320];
    static char name[64];
    struct EasyStruct es;
    unsigned long idx;
    LONG r;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->in_search || state->forward_pick_active || sel < 0 ||
        sel >= state->chat_count || !state->chats[sel].is_group) {
        return;
    }
    idx = state->chats[sel].index;
    tg_gui_requester_text(shown, sizeof(shown), state->chats[sel].name, 1);
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_WHICH_MEMBERS_OF_S),
                     shown);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    /* APTR: the fields are STRPTR on some systems, UBYTE * on others. */
    es.es_Title = (APTR)TG_STR(MSG_RQ_MEMBERS);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_ALL_ADMINS_REMOVED_FIND_CANCEL);
    /* The menu this came from is closed: draw the window without it
       before the requester holds everything. */
    tg_gui_window_paint(state, backend);
    r = tg_gui_amiga_easyreq_args(ctx->window, &es);
    if (r < 1L || r > 4L) {
        tg_gui_window_paint(state, backend);
        return; /* Cancel */
    }
    name[0] = '\0';
    if (r == 4L &&
        (!tg_gui_window_text_dialog(ctx, ctx->window, TG_STR(MSG_RQ_MEMBERS),
                                    TG_STR(MSG_W_PART_OF_A_NAME_OR_USERNAME),
                                    TG_STR(MSG_W_NAME_FIELD),
                                    TG_STR(MSG_W_FIND), name,
                                    sizeof(name)) ||
         name[0] == '\0')) {
        tg_gui_window_paint(state, backend);
        return;
    }
    if (state->archive_view) {
        /* the members are no part of the Archive (see Contacts...) */
        tg_gui_session_set_archive_view(0);
    }
    tg_gui_side_peer = idx;
    tg_gui_window_copy(tg_gui_side_title, sizeof(tg_gui_side_title),
                       state->chats[sel].name);
    tg_gui_side_filter = r == 1L ? TG_MTPROTO_MEMBERS_RECENT
                       : r == 2L ? TG_MTPROTO_MEMBERS_ADMINS
                       : r == 3L ? TG_MTPROTO_MEMBERS_REMOVED
                                 : TG_MTPROTO_MEMBERS_SEARCH;
    tg_gui_window_copy(tg_gui_side_query, sizeof(tg_gui_side_query), name);
    tg_gui_window_members_load(state, backend);
}

/* Groups in common... of a person's row: the groups and channels this
   account shares with them, in the sidebar; a click opens one. */
static void tg_gui_window_common(tg_gui_state *state, int sel,
                                 tg_gui_backend *backend)
{
    char why[48];
    int n;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->in_search || state->forward_pick_active || sel < 0 ||
        sel >= state->chat_count || state->chats[sel].is_group) {
        return;
    }
    if (state->archive_view) {
        tg_gui_session_set_archive_view(0);
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_TELEGRAM));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_common_run(state->chats[sel].index, why, sizeof(why),
                                  stdout);
    tg_gui_side_kind = TG_GUI_SIDE_COMMON;
    tg_gui_window_side_list(state, backend, n, why, 0,
                            TG_STR(MSG_ST_NO_GROUPS_IN_COMMON),
                            TG_STR(MSG_ST_GROUPS_IN_COMMON_CLICK_ONE), 0);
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
        if (tg_gui_side_kind == TG_GUI_SIDE_MEMBERS) {
            state->chats[k].member_can = tg_gui_session_member_can(k);
            tg_gui_window_copy(state->chats[k].preview,
                               sizeof(state->chats[k].preview),
                               tg_gui_session_search_role(k));
        }
    }
    if (ci >= state->chat_count) {
        return;
    }
    state->chats[ci].index = idx; /* the chat's number, for the moment */
    state->in_search = 0;
    if (it == TG_GUI_CTX_CHAT_CONTACT) {
        tg_gui_window_contact_chat(state, ctx, ci, backend);
    } else {
        tg_gui_window_block_chat(state, ci, backend);
    }
    state->in_search = 1;
    state->chats[ci].index = (unsigned long)(ci + 1);
    if (it == TG_GUI_CTX_CHAT_CONTACT) {
        memcpy(said, state->status, sizeof(said));
        if (tg_gui_side_kind == TG_GUI_SIDE_MEMBERS) {
            tg_gui_window_members_load(state, backend);
        } else {
            tg_gui_window_contacts(state, backend);
        }
        memcpy(state->status, said, sizeof(said));
    }
    tg_gui_window_paint(state, backend);
}

/* "Restrict...": the switches set from what the member has lost, then
   what they lose. 1 = chosen, the rights to take away in *rights. */
static int tg_gui_window_restrict_dialog(tg_gui_amiga_ctx *ctx,
                                         const char *who,
                                         unsigned long *rights)
{
    static const char *labels[8];
    static int on[8];
    static char info[160];
    unsigned long lost = *rights;
    int k;

    for (k = 0; k < 8; ++k) {
        labels[k] = tg_gui_frontend_right_name(k);
    }
    (void)tg_gui_frontend_rights_on(lost, 8, on);
    tg_locale_format(info, sizeof(info), TG_STR(MSG_W_WHAT_S_MAY_SEND), who);
    if (!tg_gui_window_check_dialog(ctx, ctx->window, TG_STR(MSG_W_RESTRICT),
                                    info, labels, on, 8)) {
        return 0;
    }
    *rights = tg_gui_frontend_rights_lost(on, 8, 0UL);
    return 1;
}

/* "Make admin..." / "Admin rights...": the switches of the rights this
   account itself holds, set from the member's (or, for a new admin, from
   what Telegram's apps give one), then the rights. The ones not shown
   are kept as they were. 1 = chosen. */
static int tg_gui_window_admin_dialog(tg_gui_amiga_ctx *ctx, const char *who,
                                      int already, unsigned long *rights)
{
    static const char *labels[10];
    static unsigned long bits[10];
    static int on[10];
    static char info[160];
    int channel = tg_gui_session_members_broadcast();
    unsigned long mine = tg_gui_session_members_my_rights();
    unsigned long shown = 0UL;
    unsigned long cur = *rights;
    int n = 0;
    int k;

#define TG_ADMIN_ITEM(flag, text) \
    if ((mine & (flag)) != 0UL) { \
        bits[n] = (flag); \
        labels[n++] = (text); \
    }
    TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_CHANGE_INFO, TG_STR(MSG_W_A_INFO));
    if (channel) {
        TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_POST_MESSAGES, TG_STR(MSG_W_A_POST));
        TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_EDIT_MESSAGES, TG_STR(MSG_W_A_EDIT));
    }
    TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_DELETE_MESSAGES, TG_STR(MSG_W_A_DELETE));
    if (!channel) {
        TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_BAN_USERS, TG_STR(MSG_W_A_BAN));
    }
    TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_INVITE_USERS, TG_STR(MSG_W_A_INVITE));
    if (!channel) {
        TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_PIN_MESSAGES, TG_STR(MSG_W_A_PIN));
    }
    TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_MANAGE_CALL, TG_STR(MSG_W_A_CALLS));
    if (!channel) {
        TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_ANONYMOUS, TG_STR(MSG_W_A_ANON));
    }
    TG_ADMIN_ITEM(TG_MTPROTO_ADMIN_ADD_ADMINS, TG_STR(MSG_W_A_ADMINS));
#undef TG_ADMIN_ITEM
    if (n == 0) {
        return 0;
    }
    if (!already) {
        cur = channel ? TG_MTPROTO_ADMIN_CHANGE_INFO |
                            TG_MTPROTO_ADMIN_POST_MESSAGES |
                            TG_MTPROTO_ADMIN_EDIT_MESSAGES |
                            TG_MTPROTO_ADMIN_DELETE_MESSAGES |
                            TG_MTPROTO_ADMIN_INVITE_USERS |
                            TG_MTPROTO_ADMIN_MANAGE_CALL |
                            0x1c000UL /* the stories' three */
                      : TG_MTPROTO_ADMIN_CHANGE_INFO |
                            TG_MTPROTO_ADMIN_DELETE_MESSAGES |
                            TG_MTPROTO_ADMIN_BAN_USERS |
                            TG_MTPROTO_ADMIN_INVITE_USERS |
                            TG_MTPROTO_ADMIN_PIN_MESSAGES |
                            TG_MTPROTO_ADMIN_MANAGE_CALL;
        cur = (cur & mine) | TG_MTPROTO_ADMIN_OTHER;
    }
    for (k = 0; k < n; ++k) {
        on[k] = (cur & bits[k]) != 0UL;
        shown |= bits[k];
    }
    tg_locale_format(info, sizeof(info), TG_STR(MSG_W_WHAT_S_MAY_DO), who);
    if (!tg_gui_window_check_dialog(ctx, ctx->window,
                                    TG_STR(MSG_W_ADMIN_RIGHTS), info, labels,
                                    on, n)) {
        return 0;
    }
    *rights = (cur & ~shown) | TG_MTPROTO_ADMIN_OTHER;
    for (k = 0; k < n; ++k) {
        if (on[k]) {
            *rights |= bits[k];
        }
    }
    return 1;
}

/* A member's row of a members list, the lines of an admin: Remove...,
   Keep out for a time..., Restrict..., Let back in / Lift restrictions,
   Make admin... / Admin rights..., Dismiss admin... Each asks first
   (Let back in excepted: it undoes), then the list is read again and the
   status line says what changed. */
static void tg_gui_window_member_act(tg_gui_state *state,
                                     tg_gui_amiga_ctx *ctx, int ci, int it,
                                     tg_gui_backend *backend)
{
    static char who[200];
    static char group[200];
    static char body[480];
    static char rank[17]; /* sixteen letters, Telegram's limit */
    static char rank_read[64];
    static char name[sizeof(((tg_gui_chat *)0)->name)];
    char why[48];
    char said[sizeof(((tg_gui_state *)0)->status)];
    struct EasyStruct es;
    unsigned long rights = 0UL;
    unsigned long seconds = 0UL;
    const char *done_text = 0;
    int can;
    int what = 0;
    int rc;
    LONG r;

    if (ci < 0 || ci >= state->chat_count || !state->in_search ||
        tg_gui_side_kind != TG_GUI_SIDE_MEMBERS) {
        return;
    }
    can = state->chats[ci].member_can;
    tg_gui_window_copy(name, sizeof(name), state->chats[ci].name);
    tg_gui_requester_text(who, sizeof(who), name, 1);
    tg_gui_requester_text(group, sizeof(group), tg_gui_side_title, 1);
    rank[0] = '\0';
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_MEMBERS);
    es.es_TextFormat = (APTR)body;
    /* the menu is closed: the window without it under the requester */
    tg_gui_window_paint(state, backend);
    switch (it) {
    case TG_GUI_CTX_MEMBER_REMOVE:
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_REMOVE_S_FROM_S),
                         who, group);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_REMOVE_CANCEL);
        if (tg_gui_amiga_easyreq_args(ctx->window, &es) != 1L) {
            break;
        }
        what = TG_GUI_MEMBER_REMOVE;
        done_text = TG_STR(MSG_ST_S_IS_OUT);
        break;
    case TG_GUI_CTX_MEMBER_BAN:
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_KEEP_S_OUT_OF_S),
                         who, group);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_DAY_WEEK_MONTH_CANCEL);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        if (r < 1L || r > 3L) {
            break;
        }
        seconds = r == 1L ? 86400UL : r == 2L ? 7UL * 86400UL
                                              : 30UL * 86400UL;
        what = TG_GUI_MEMBER_BAN;
        done_text = TG_STR(MSG_ST_S_IS_OUT);
        break;
    case TG_GUI_CTX_MEMBER_RESTRICT:
        if (tg_gui_session_member_rights(ci, &rights, rank_read,
                                         sizeof(rank_read), stdout) != 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
            break;
        }
        if (!tg_gui_window_restrict_dialog(ctx, name, &rights)) {
            break;
        }
        tg_gui_window_paint(state, backend);
        if (rights == 0UL) {
            if ((can & TG_GUI_MEMBER_UNBAN) != 0) {
                what = TG_GUI_MEMBER_UNBAN; /* everything allowed again */
                done_text = TG_STR(MSG_ST_S_HAS_NO_LIMITS);
            }
            break;
        }
        tg_locale_format(body, sizeof(body),
                         TG_STR(MSG_W_HOW_LONG_DO_THE_LIMITS), who);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_DAY_WEEK_EVER_CANCEL);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        if (r < 1L || r > 3L) {
            break;
        }
        seconds = r == 1L ? 86400UL : r == 2L ? 7UL * 86400UL : 0UL;
        what = TG_GUI_MEMBER_RESTRICT;
        done_text = TG_STR(MSG_ST_S_IS_RESTRICTED);
        break;
    case TG_GUI_CTX_MEMBER_UNBAN:
        what = TG_GUI_MEMBER_UNBAN;
        done_text = (can & TG_GUI_MEMBER_REMOVE) != 0
                        ? TG_STR(MSG_ST_S_HAS_NO_LIMITS)
                        : TG_STR(MSG_ST_S_MAY_COME_BACK);
        break;
    case TG_GUI_CTX_MEMBER_PROMOTE:
        if (tg_gui_session_chat_kind(tg_gui_side_peer) == 1) {
            /* a basic group's admins have no rights to choose */
            tg_locale_format(body, sizeof(body),
                             TG_STR(MSG_W_MAKE_S_ADMIN_OF_S), who, group);
            es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_MAKE_ADMIN_CANCEL);
            if (tg_gui_amiga_easyreq_args(ctx->window, &es) != 1L) {
                break;
            }
        } else {
            if (tg_gui_session_member_rights(ci, &rights, rank_read,
                                             sizeof(rank_read),
                                             stdout) != 0) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                break;
            }
            if (!tg_gui_window_admin_dialog(
                    ctx, name, (can & TG_GUI_MEMBER_DISMISS) != 0,
                    &rights)) {
                break;
            }
            tg_gui_window_copy(rank, sizeof(rank), rank_read);
            if (!tg_gui_session_members_broadcast() &&
                !tg_gui_window_text_dialog(ctx, ctx->window,
                                           TG_STR(MSG_W_ADMIN_RIGHTS),
                                           TG_STR(MSG_W_ADMIN_TITLE_INFO),
                                           TG_STR(MSG_W_TITLE_FIELD),
                                           TG_STR(MSG_W_SAVE), rank,
                                           sizeof(rank))) {
                break; /* a group's admin has a title beside the name */
            }
        }
        what = TG_GUI_MEMBER_PROMOTE;
        done_text = TG_STR(MSG_ST_S_IS_AN_ADMIN);
        break;
    case TG_GUI_CTX_MEMBER_DISMISS:
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_TAKE_ADMIN_FROM_S),
                         who);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_DISMISS_CANCEL);
        if (tg_gui_amiga_easyreq_args(ctx->window, &es) != 1L) {
            break;
        }
        what = TG_GUI_MEMBER_DISMISS;
        done_text = TG_STR(MSG_ST_S_IS_NO_ADMIN);
        break;
    case TG_GUI_CTX_MEMBER_ACCEPT:
        what = TG_GUI_MEMBER_ACCEPT; /* the person asked: no question */
        done_text = TG_STR(MSG_ST_S_IS_IN);
        break;
    case TG_GUI_CTX_MEMBER_DECLINE:
        what = TG_GUI_MEMBER_DECLINE;
        done_text = TG_STR(MSG_ST_S_TURNED_AWAY);
        break;
    default:
        break;
    }
    if (what == 0 || (can & what) == 0) {
        tg_gui_window_paint(state, backend);
        return; /* cancelled, or nothing this account may do */
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CHANGING_THE_RIGHTS));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_member_act(ci, what, rights, seconds, rank, why,
                                   sizeof(why), stdout);
    if (rc == 0) {
        tg_locale_format(said, sizeof(said), done_text, name);
    } else if (rc == -2 && strcmp(why, "RIGHT_FORBIDDEN") == 0) {
        tg_gui_window_copy(said, sizeof(said),
                           TG_STR(MSG_ST_YOU_CANNOT_GIVE_THAT));
    } else if (rc == -2) {
        tg_locale_format(said, sizeof(said),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
    } else {
        tg_gui_window_copy(said, sizeof(said),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
    if (rc == 0) {
        tg_gui_window_members_load(state, backend); /* as it is now */
    }
    tg_gui_window_copy(state->status, sizeof(state->status), said);
    tg_gui_window_paint(state, backend);
}

/* --- 0.9 step 4: a group's or channel's settings ------------------------ */

/* "Permissions": the switches, then the rights taken from every member.
   The rights no switch shows are kept. 1 = chosen. */
static int tg_gui_window_permissions_dialog(tg_gui_amiga_ctx *ctx,
                                            const char *who, int forum,
                                            unsigned long *rights)
{
    static const char *labels[12];
    static int on[12];
    static char info[200];
    unsigned long lost = *rights;
    int n = forum ? 12 : 11;
    int k;

    for (k = 0; k < n; ++k) {
        labels[k] = tg_gui_frontend_right_name(k);
    }
    (void)tg_gui_frontend_rights_on(lost, n, on);
    tg_locale_format(info, sizeof(info), TG_STR(MSG_W_WHAT_MEMBERS_OF_S_MAY),
                     who);
    if (!tg_gui_window_check_dialog(ctx, ctx->window,
                                    TG_STR(MSG_W_PERMISSIONS), info, labels,
                                    on, n)) {
        return 0;
    }
    *rights = tg_gui_frontend_rights_lost(on, n, lost);
    return 1;
}

/* "Some...": the reactions allowed now, then the usual ones, as
   switches; 1 = chosen, -1 = none ticked, 0 = cancelled. */
static int tg_gui_window_reactions_dialog(tg_gui_amiga_ctx *ctx,
                                          const char *who,
                                          tg_reactions_allowed *ra)
{
#define TG_GUI_REACT_PICK_MAX 24
    static unsigned long cps[TG_GUI_REACT_PICK_MAX];
    static const char *labels[TG_GUI_REACT_PICK_MAX];
    static int on[TG_GUI_REACT_PICK_MAX];
    static char info[200];
    int some = ra->mode == TG_REACTIONS_ALLOW_SOME;
    int n = 0;
    int k;
    int i;

    for (k = 0; some && k < ra->count && n < TG_GUI_REACT_PICK_MAX; ++k) {
        cps[n] = ra->cps[k];
        on[n++] = 1;
    }
    for (k = 0; k < TG_REACTION_DEFAULTS && n < TG_GUI_REACT_PICK_MAX; ++k) {
        unsigned long cp = tg_reaction_default(k);

        for (i = 0; i < n && cps[i] != cp; ++i) {
        }
        if (i == n) {
            cps[n] = cp;
            on[n++] = !some;
        }
    }
    for (k = 0; k < n; ++k) {
        labels[k] = "";
        for (i = 0; i < TG_REACTION_DEFAULTS; ++i) {
            if (tg_reaction_default(i) == cps[k]) {
                labels[k] = tg_reaction_name(i);
            }
        }
        for (i = 0; labels[k][0] == '\0' && i < TG_REACTION_STANDARD; ++i) {
            if (tg_reaction_standard(i) == cps[k]) {
                labels[k] = tg_reaction_standard_name(i);
            }
        }
    }
    tg_locale_format(info, sizeof(info),
                     TG_STR(MSG_W_REACTIONS_ALLOWED_IN_S), who);
    if (!tg_gui_window_check_dialog(ctx, ctx->window,
                                    TG_STR(MSG_RQ_REACTIONS), info, labels,
                                    on, n)) {
        return 0;
    }
    ra->mode = TG_REACTIONS_ALLOW_SOME;
    ra->count = 0;
    for (k = 0; k < n; ++k) {
        if (on[k]) {
            ra->cps[ra->count++] = cps[k];
        }
    }
    return ra->count > 0 ? 1 : -1;
#undef TG_GUI_REACT_PICK_MAX
}

/* One of the choices, as switches of which only one is on: its number,
   -1 when cancelled. */
static int tg_gui_window_choice_dialog(tg_gui_amiga_ctx *ctx,
                                       const char *title, const char *info,
                                       const char *const *labels, int count,
                                       int current)
{
    static int on[16];
    int k;
    int ok;

    if (count > 16) {
        count = 16;
    }
    for (k = 0; k < count; ++k) {
        on[k] = k == current;
    }
    tg_gui_check_radio = 1;
    ok = tg_gui_window_check_dialog(ctx, ctx->window, title, info, labels,
                                    on, count);
    tg_gui_check_radio = 0;
    for (k = 0; ok && k < count; ++k) {
        if (on[k]) {
            return k;
        }
    }
    return -1;
}

/* A line of the settings: "\n" and the text, kept inside the body. */
static void tg_gui_settings_line(char *body, unsigned long size,
                                 const char *line)
{
    unsigned long len = (unsigned long)strlen(body);

    if (len + 2UL + (unsigned long)strlen(line) < size) {
        body[len] = '\n';
        strcpy(body + len + 1UL, line);
    }
}

/* Settings... of Edit group / Edit channel: what the group or channel is
   set to, read from Telegram, in a requester with a button for each
   setting; each one asks for the new value, sends it, and the requester
   comes back with what Telegram says now, until Done. A supergroup: link,
   permissions, slow mode, reactions, auto-delete; a basic group:
   permissions, reactions, auto-delete; a channel: link, reactions,
   auto-delete, discussion group, signatures. */
static void tg_gui_window_chat_settings(tg_gui_state *state,
                                        tg_gui_amiga_ctx *ctx,
                                        unsigned long index, const char *who,
                                        tg_gui_backend *backend)
{
    static char body[1200];
    static char line[240];
    static char val[96];
    static char text[48];
    static char info[320];
    static const char *labels[16];
    static tg_reactions_allowed ra;
    static const unsigned long slow[7] = { 0UL, 10UL, 30UL, 60UL,
                                           300UL, 900UL, 3600UL };
    static const unsigned long ttl[4] = { 0UL, 86400UL, 604800UL,
                                          2678400UL };
    const struct tg_mtproto_chat_settings *s;
    char why[48];
    char said[sizeof(((tg_gui_state *)0)->status)];
    struct EasyStruct es;
    unsigned long value;
    int reread = 1;
    int kind = 0; /* 0 supergroup, 1 basic group, 2 channel */
    int act;
    int rc;
    int k;
    int n;
    LONG r;

    said[0] = '\0';
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    for (;;) {
        if (reread) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_READING_THE_SETTINGS));
            tg_gui_window_paint(state, backend);
            if (tg_gui_session_chat_settings_read(index, stdout) != 0) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                tg_gui_window_paint(state, backend);
                return;
            }
            reread = 0;
        }
        tg_gui_window_copy(state->status, sizeof(state->status), said);
        tg_gui_window_paint(state, backend);
        s = tg_gui_session_chat_settings_now();
        kind = !s->channel ? 1 : s->broadcast ? 2 : 0;
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_SETTINGS_OF_S),
                         who);
        if (kind != 1) {
            if (s->username[0] != '\0') {
                tg_locale_format(line, sizeof(line),
                                 TG_STR(MSG_W_SET_PUBLIC_S), s->username);
            } else {
                tg_gui_window_copy(line, sizeof(line),
                                   TG_STR(MSG_W_SET_PRIVATE));
            }
            tg_gui_settings_line(body, sizeof(body), line);
        }
        if (kind != 2) {
            static int on[12];
            int allowed = 0;

            n = tg_gui_frontend_rights_on(s->default_rights,
                                          s->forum ? 12 : 11, on);
            for (k = 0; k < n; ++k) {
                allowed += on[k];
            }
            if (s->default_known) {
                tg_locale_format(line, sizeof(line),
                                 TG_STR(MSG_W_SET_PERMISSIONS_D_D), allowed,
                                 n);
                tg_gui_settings_line(body, sizeof(body), line);
            }
        }
        if (kind == 0) {
            if (s->full_known) {
                tg_gui_frontend_seconds(val, sizeof(val),
                                           s->slowmode_seconds);
            } else {
                tg_gui_window_copy(val, sizeof(val),
                                   TG_STR(MSG_W_V_NOT_KNOWN));
            }
            tg_locale_format(line, sizeof(line), TG_STR(MSG_W_SET_SLOW_S),
                             val);
            tg_gui_settings_line(body, sizeof(body), line);
        }
        if (!s->reactions_known) {
            tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_NOT_KNOWN));
        } else if (s->reactions.mode == TG_REACTIONS_ALLOW_ALL) {
            tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_ALL));
        } else if (s->reactions.mode == TG_REACTIONS_ALLOW_NONE) {
            tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_NONE));
        } else {
            tg_locale_format(val, sizeof(val), TG_STR(MSG_W_V_D_CHOSEN),
                             s->reactions.count);
        }
        tg_locale_format(line, sizeof(line), TG_STR(MSG_W_SET_REACTIONS_S),
                         val);
        tg_gui_settings_line(body, sizeof(body), line);
        if (s->full_known) {
            tg_gui_frontend_seconds(val, sizeof(val), s->ttl_period);
        } else {
            tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_NOT_KNOWN));
        }
        tg_locale_format(line, sizeof(line), TG_STR(MSG_W_SET_TTL_S), val);
        tg_gui_settings_line(body, sizeof(body), line);
        if (kind == 2) {
            if (!s->full_known) {
                tg_gui_window_copy(val, sizeof(val),
                                   TG_STR(MSG_W_V_NOT_KNOWN));
            } else if (!s->has_linked) {
                tg_gui_window_copy(val, sizeof(val),
                                   TG_STR(MSG_W_V_NO_GROUP));
            } else {
                tg_gui_requester_text(val, sizeof(val),
                                      tg_gui_session_chat_linked_title()[0]
                                          ? tg_gui_session_chat_linked_title()
                                          : TG_STR(MSG_W_V_NOT_KNOWN),
                                      1);
            }
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_W_SET_DISCUSSION_S), val);
            tg_gui_settings_line(body, sizeof(body), line);
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_W_SET_SIGNATURES_S),
                             !s->signatures ? TG_STR(MSG_W_V_OFF)
                             : s->signature_profiles
                                 ? TG_STR(MSG_W_V_ON_PROFILES)
                                 : TG_STR(MSG_W_V_ON));
            tg_gui_settings_line(body, sizeof(body), line);
        }
        es.es_Title = (APTR)(kind == 2 ? TG_STR(MSG_RQ_CHANNEL_SETTINGS)
                                       : TG_STR(MSG_RQ_GROUP_SETTINGS));
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat =
            (APTR)(kind == 0   ? TG_STR(MSG_RQ_SET_SUPERGROUP)
                   : kind == 1 ? TG_STR(MSG_RQ_SET_BASIC_GROUP)
                               : TG_STR(MSG_RQ_SET_CHANNEL));
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        /* 1 link, 2 permissions, 3 slow mode, 4 reactions, 5 auto-delete,
           6 discussion, 7 signatures; 0 done */
        if (kind == 0) {
            act = r >= 1L && r <= 5L ? (int)r : 0;
        } else if (kind == 1) {
            act = r >= 1L && r <= 3L ? (int)r + 1 : 0;
            if (act == 3) {
                act = 4;
            } else if (act == 4) {
                act = 5;
            }
        } else {
            act = r == 1L ? 1 : r == 2L ? 4 : r == 3L ? 5 : r == 4L ? 6
                  : r == 5L ? 7 : 0;
        }
        if (act == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status), said);
            tg_gui_window_paint(state, backend);
            return;
        }
        said[0] = '\0';
        rc = 99; /* nothing sent */
        value = 0UL;
        text[0] = '\0';
        if (act == 1) {
            const char *t;

            tg_gui_window_copy(text, sizeof(text), s->username);
            if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                           TG_STR(MSG_W_PUBLIC_LINK),
                                           TG_STR(MSG_W_PUBLIC_LINK_INFO),
                                           TG_STR(MSG_W_PUBLIC_LINK_FIELD),
                                           TG_STR(MSG_W_SAVE), text, 33UL)) {
                continue;
            }
            /* t.me/name, @name or the name */
            t = text;
            if (strncmp(t, "https://", 8) == 0) {
                t += 8;
            }
            if (strncmp(t, "t.me/", 5) == 0) {
                t += 5;
            }
            if (*t == '@') {
                ++t;
            }
            memmove(text, t, strlen(t) + 1U);
            if (strcmp(text, s->username) == 0) {
                continue;
            }
            rc = TG_GUI_SET_USERNAME;
        } else if (act == 2) {
            value = s->default_rights;
            if (!tg_gui_window_permissions_dialog(ctx, who, s->forum,
                                                  &value) ||
                value == s->default_rights) {
                continue;
            }
            rc = TG_GUI_SET_RIGHTS;
        } else if (act == 3 || act == 5) {
            int is_slow = act == 3;
            unsigned long now = is_slow ? s->slowmode_seconds : s->ttl_period;

            tg_gui_frontend_seconds(val, sizeof(val), now);
            tg_locale_format(info, sizeof(info),
                             is_slow ? TG_STR(MSG_W_SLOW_MODE_OF_S)
                                     : TG_STR(MSG_W_AUTO_DELETE_OF_S),
                             who, val);
            es.es_Title = (APTR)(is_slow ? TG_STR(MSG_RQ_SLOW_MODE)
                                         : TG_STR(MSG_RQ_AUTO_DELETE));
            es.es_TextFormat = (APTR)info;
            es.es_GadgetFormat =
                (APTR)(is_slow ? TG_STR(MSG_RQ_SLOW_MODE_CHOICES)
                               : TG_STR(MSG_RQ_AUTO_DELETE_CHOICES));
            r = tg_gui_amiga_easyreq_args(ctx->window, &es);
            tg_gui_window_paint(state, backend);
            if (r < 1L || r > (is_slow ? 7L : 4L)) {
                continue;
            }
            value = is_slow ? slow[r - 1L] : ttl[r - 1L];
            if (value == now) {
                continue;
            }
            rc = is_slow ? TG_GUI_SET_SLOW : TG_GUI_SET_TTL;
        } else if (act == 4) {
            if (!s->reactions_known) {
                tg_gui_window_copy(val, sizeof(val),
                                   TG_STR(MSG_W_V_NOT_KNOWN));
            } else if (s->reactions.mode == TG_REACTIONS_ALLOW_ALL) {
                tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_ALL));
            } else if (s->reactions.mode == TG_REACTIONS_ALLOW_NONE) {
                tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_NONE));
            } else {
                tg_locale_format(val, sizeof(val), TG_STR(MSG_W_V_D_CHOSEN),
                                 s->reactions.count);
            }
            tg_locale_format(info, sizeof(info),
                             TG_STR(MSG_W_REACTIONS_OF_S), who, val);
            es.es_Title = (APTR)TG_STR(MSG_RQ_REACTIONS);
            es.es_TextFormat = (APTR)info;
            es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_REACTIONS_CHOICES);
            r = tg_gui_amiga_easyreq_args(ctx->window, &es);
            tg_gui_window_paint(state, backend);
            if (r < 1L || r > 3L) {
                continue;
            }
            ra = s->reactions;
            if (r == 1L) {
                ra.mode = TG_REACTIONS_ALLOW_ALL;
            } else if (r == 3L) {
                ra.mode = TG_REACTIONS_ALLOW_NONE;
            } else {
                k = tg_gui_window_reactions_dialog(ctx, who, &ra);
                if (k < 0) {
                    tg_gui_window_copy(said, sizeof(said),
                                       TG_STR(MSG_ST_PICK_ONE_REACTION));
                }
                if (k <= 0) {
                    continue;
                }
            }
            value = kind != 2; /* custom emoji, in groups */
            rc = TG_GUI_SET_REACTIONS;
        } else if (act == 6) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_ASKING_TELEGRAM));
            tg_gui_window_paint(state, backend);
            n = tg_gui_session_discussion_groups(why, sizeof(why), stdout);
            if (n < 0) {
                tg_gui_frontend_setting_refusal(said, sizeof(said), n, why);
                continue;
            }
            if (n == 0 && !s->has_linked) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_NO_GROUP_TO_LINK));
                continue;
            }
            if (n > 15) {
                n = 15;
            }
            labels[0] = TG_STR(MSG_W_V_NO_GROUP);
            for (k = 0; k < n; ++k) {
                labels[k + 1] = tg_gui_session_discussion_title(k);
            }
            k = tg_gui_session_discussion_current();
            tg_locale_format(info, sizeof(info),
                             TG_STR(MSG_W_DISCUSSION_OF_S), who);
            tg_gui_window_copy(state->status, sizeof(state->status), "");
            tg_gui_window_paint(state, backend);
            k = tg_gui_window_choice_dialog(
                ctx, TG_STR(MSG_W_DISCUSSION), info, labels, n + 1,
                !s->has_linked ? 0 : k >= 0 ? k + 1 : -1);
            if (k < 0 || (k == 0 && !s->has_linked) ||
                (k > 0 && k - 1 == tg_gui_session_discussion_current())) {
                continue;
            }
            value = (unsigned long)k;
            rc = TG_GUI_SET_DISCUSSION;
        } else {
            static int on[2];

            labels[0] = TG_STR(MSG_W_SIGN_POSTS);
            labels[1] = TG_STR(MSG_W_SIGN_PROFILES);
            on[0] = s->signatures;
            on[1] = s->signature_profiles;
            tg_locale_format(info, sizeof(info),
                             TG_STR(MSG_W_SIGNATURES_OF_S), who);
            if (!tg_gui_window_check_dialog(ctx, ctx->window,
                                            TG_STR(MSG_W_SIGNATURES), info,
                                            labels, on, 2) ||
                (on[0] == s->signatures &&
                 (on[1] == s->signature_profiles || !on[0]))) {
                continue;
            }
            value = (on[0] ? 1UL : 0UL) | (on[0] && on[1] ? 2UL : 0UL);
            rc = TG_GUI_SET_SIGNATURES;
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_CHANGING_THE_SETTING));
        tg_gui_window_paint(state, backend);
        rc = tg_gui_session_chat_settings_set(index, rc, value, text, &ra, why,
                                              sizeof(why), stdout);
        if (rc == 0) {
            tg_gui_window_copy(said, sizeof(said),
                               TG_STR(MSG_ST_SETTING_CHANGED));
            reread = 1;
        } else {
            tg_gui_frontend_setting_refusal(said, sizeof(said), rc, why);
        }
    }
}

/* --- 1.0 step 6: a supergroup's or channel's look ------------------------ */

#define TG_GUI_LOOK_LABELS 72
#define TG_GUI_LOOK_LABEL_MAX 48

/* One of many choices, sixteen to a page: the last switch of a full page
   turns it. The choice's number, -1 when cancelled. */
static int tg_gui_window_choice_long(tg_gui_amiga_ctx *ctx, const char *title,
                                     const char *info,
                                     const char *const *labels, int count,
                                     int current)
{
    static const char *page[16];
    int start = 0;
    int shown;
    int more;
    int k;

    for (;;) {
        more = count - start > 16;
        shown = more ? 15 : count - start;
        for (k = 0; k < shown; ++k) {
            page[k] = labels[start + k];
        }
        if (more) {
            page[15] = TG_STR(MSG_W_MORE_CHOICES);
        }
        k = tg_gui_window_choice_dialog(
            ctx, title, info, page, more ? 16 : shown,
            current >= start && current < start + shown ? current - start
                                                        : -1);
        if (k < 0) {
            return -1;
        }
        if (more && k == 15) {
            start += 15;
            continue;
        }
        return start + k;
    }
}

/* A colour's name, by its hue. */
static const char *tg_gui_look_hue(unsigned long rgb)
{
    long r = (long)((rgb >> 16) & 255UL);
    long g = (long)((rgb >> 8) & 255UL);
    long b = (long)(rgb & 255UL);
    long mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    long mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    long h;

    if (mx - mn < 40L) {
        return TG_STR(MSG_W_COL_GREY);
    }
    if (mx == r) {
        h = 60L * (g - b) / (mx - mn);
        if (h < 0L) {
            h += 360L;
        }
    } else if (mx == g) {
        h = 120L + 60L * (b - r) / (mx - mn);
    } else {
        h = 240L + 60L * (r - g) / (mx - mn);
    }
    return h < 15L    ? TG_STR(MSG_W_COL_RED)
           : h < 42L  ? TG_STR(MSG_W_COL_ORANGE)
           : h < 70L  ? TG_STR(MSG_W_COL_YELLOW)
           : h < 165L ? TG_STR(MSG_W_COL_GREEN)
           : h < 200L ? TG_STR(MSG_W_COL_CYAN)
           : h < 255L ? TG_STR(MSG_W_COL_BLUE)
           : h < 290L ? TG_STR(MSG_W_COL_VIOLET)
           : h < 345L ? TG_STR(MSG_W_COL_PINK)
                      : TG_STR(MSG_W_COL_RED);
}

/* A colour of the list as the choices name it: the seven of old by their
   number, the others by their first colour and how many they have; with
   the boost level it wants when annotate and this chat's is lower. */
static void tg_gui_look_color_label(char *out, unsigned long size,
                                    const struct tg_mtproto_look_color *c,
                                    int channel, unsigned long level,
                                    int annotate)
{
    const char *base[7];
    char name[TG_GUI_LOOK_LABEL_MAX];
    unsigned long need = channel ? c->channel_level : c->group_level;

    /* Telegram's seven of old, in its order (TG_STR wants the name) */
    base[0] = TG_STR(MSG_W_COL_RED);
    base[1] = TG_STR(MSG_W_COL_ORANGE);
    base[2] = TG_STR(MSG_W_COL_VIOLET);
    base[3] = TG_STR(MSG_W_COL_GREEN);
    base[4] = TG_STR(MSG_W_COL_CYAN);
    base[5] = TG_STR(MSG_W_COL_BLUE);
    base[6] = TG_STR(MSG_W_COL_PINK);
    if (c->rgb_count == 0 && c->id < 7UL) {
        tg_gui_window_copy(name, sizeof(name), base[c->id]);
    } else if (c->rgb_count >= 3) {
        tg_locale_format(name, sizeof(name), TG_STR(MSG_W_COL_S_THREE),
                         tg_gui_look_hue(c->rgb[0]));
    } else if (c->rgb_count == 2) {
        tg_locale_format(name, sizeof(name), TG_STR(MSG_W_COL_S_TWO),
                         tg_gui_look_hue(c->rgb[0]));
    } else {
        tg_gui_window_copy(name, sizeof(name),
                           c->rgb_count == 1 ? tg_gui_look_hue(c->rgb[0])
                                             : TG_STR(MSG_W_V_NOT_KNOWN));
    }
    if (annotate && need > level) {
        tg_locale_format(out, size, TG_STR(MSG_W_S_LEVEL_LU), name, need);
    } else {
        tg_gui_window_copy(out, size, name);
    }
}

/* A colour now set, by its id: as the list names it. */
static void tg_gui_look_color_now(char *out, unsigned long size, int profile,
                                  int set, unsigned long id)
{
    int n = tg_gui_session_look_colors(profile, 0);
    int k;

    if (!set) {
        tg_gui_window_copy(out, size, TG_STR(MSG_W_V_DEFAULT));
        return;
    }
    for (k = 0; k < n; ++k) {
        const struct tg_mtproto_look_color *c =
            tg_gui_session_look_color(profile, k);

        if (c->id == id) {
            tg_gui_look_color_label(out, size, c, 1, 0UL, 0);
            return;
        }
    }
    tg_gui_window_copy(out, size,
                       id == TG_MTPROTO_COLOR_GIFT ? TG_STR(MSG_W_V_A_GIFT)
                                                   : TG_STR(MSG_W_V_NOT_KNOWN));
}

/* The k-th emoji of a list (statuses or patterns) as the choices name it:
   "3. wave", or "emoji 3". */
static void tg_gui_look_emoji_label(char *out, unsigned long size, int list,
                                    int k)
{
    char name[24];

    tg_gui_session_look_emoji_name(list, k, name, sizeof(name));
    if (name[0] != '\0') {
        sprintf(out, "%d. %.30s", k + 1, name);
    } else {
        tg_locale_format(out, size, TG_STR(MSG_W_V_EMOJI_LU),
                         (unsigned long)(k + 1));
    }
}

/* The plain colours a wallpaper may be: soft ones, as Telegram's are. */
static const unsigned long tg_gui_look_walls[9] = {
    0xf4c7c3UL, 0xf9dcb4UL, 0xf6efb0UL, 0xc9e8bfUL, 0xbfe6ecUL,
    0xbfd6f2UL, 0xd2bdf2UL, 0xf2c6dcUL, 0xd6dadfUL
};

/* What a refused change of the look means on the status line. */
static void tg_gui_look_refusal(char *said, unsigned long size, int rc,
                                const char *why)
{
    if (rc == -2 && (strcmp(why, "BOOSTS_REQUIRED") == 0 ||
                     strncmp(why, "BOOST", 5) == 0)) {
        tg_gui_window_copy(said, size, TG_STR(MSG_ST_BOOSTS_REQUIRED));
    } else if (rc == -2 && strcmp(why, "PARTICIPANTS_TOO_FEW") == 0) {
        tg_gui_window_copy(said, size, TG_STR(MSG_ST_TOO_FEW_FOR_STICKERS));
    } else if (rc == -2 && strcmp(why, "STICKERSET_INVALID") == 0) {
        tg_gui_window_copy(said, size, TG_STR(MSG_ST_NO_SUCH_PACK));
    } else {
        tg_gui_frontend_chat_refusal(said, size, rc, why);
    }
}

/* Look... of Edit group / Edit channel: its colours, emoji status,
   wallpaper and packs as Telegram has them, in a requester with a button
   for each; each one offers the choices, sends the one taken, and the
   requester comes back with what Telegram says now, until Done. A channel:
   name colour, profile colour, status, wallpaper, emoji pack; a
   supergroup: profile colour, status, wallpaper, emoji pack, sticker pack
   (a group's name keeps the members' colours). Most of it wants boosts:
   Telegram says so, and the status line passes it on. */
static void tg_gui_window_chat_look(tg_gui_state *state,
                                    tg_gui_amiga_ctx *ctx,
                                    unsigned long index, const char *who,
                                    tg_gui_backend *backend)
{
    static char body[900];
    static char line[160];
    static char val[96];
    static char text[64];
    static char path[TG_NOTIFY_SOUND_MAX];
    static char store[TG_GUI_LOOK_LABELS][TG_GUI_LOOK_LABEL_MAX];
    static const char *labels[TG_GUI_LOOK_LABELS];
    static unsigned long ids[TG_GUI_LOOK_LABELS];
    const struct tg_mtproto_chat_settings *s;
    const struct tg_mtproto_chat_look *lk;
    char utf8[TG_GUI_LOOK_LABEL_MAX * 2];
    char why[48];
    char said[sizeof(((tg_gui_state *)0)->status)];
    struct EasyStruct es;
    int channel;
    int reread = 1;
    int act;
    int rc;
    int k;
    int n;
    int ne;
    int np;
    long a;
    long b;
    LONG r;

    said[0] = '\0';
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    for (k = 0; k < TG_GUI_LOOK_LABELS; ++k) {
        labels[k] = store[k];
    }
    /* what Telegram offers, once a session */
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_WHAT_TELEGRAM_OFFERS));
    tg_gui_window_paint(state, backend);
    (void)tg_gui_session_look_colors(0, stdout);
    (void)tg_gui_session_look_colors(1, stdout);
    ne = tg_gui_session_look_emoji(TG_GUI_LOOK_LIST_STATUSES, stdout);
    if (ne < 0) {
        ne = 0;
    }
    np = tg_gui_session_look_emoji(TG_GUI_LOOK_LIST_PATTERNS, stdout);
    if (np < 0) {
        np = 0;
    }
    for (;;) {
        if (reread) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_READING_THE_SETTINGS));
            tg_gui_window_paint(state, backend);
            if (tg_gui_session_chat_settings_read(index, stdout) != 0) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                tg_gui_window_paint(state, backend);
                return;
            }
            reread = 0;
        }
        tg_gui_window_copy(state->status, sizeof(state->status), said);
        tg_gui_window_paint(state, backend);
        s = tg_gui_session_chat_settings_now();
        lk = tg_gui_session_chat_look();
        if (!s->channel) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_A_BASIC_GROUP_HAS_NO_LOOK));
            tg_gui_window_paint(state, backend);
            return;
        }
        channel = s->broadcast;
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_LOOK_OF_S_LU), who,
                         lk->level);
        if (channel) {
            tg_gui_look_color_now(val, sizeof(val), 0, lk->color_set,
                                  lk->color);
            if (lk->color_set && lk->color_emoji) {
                tg_locale_format(line, sizeof(line),
                                 TG_STR(MSG_W_V_S_WITH_PATTERN), val);
                tg_gui_window_copy(val, sizeof(val), line);
            }
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_W_LOOK_NAME_COLOR_S), val);
            tg_gui_settings_line(body, sizeof(body), line);
        }
        tg_gui_look_color_now(val, sizeof(val), 1, lk->profile_set,
                              lk->profile);
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_W_LOOK_PROFILE_COLOR_S), val);
        tg_gui_settings_line(body, sizeof(body), line);
        if (!lk->status_set) {
            tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_LOOK_NONE));
        } else if ((k = tg_gui_session_look_emoji_find(
                        TG_GUI_LOOK_LIST_STATUSES, lk->status_hi,
                        lk->status_lo)) >= 0) {
            tg_gui_look_emoji_label(val, sizeof(val),
                                    TG_GUI_LOOK_LIST_STATUSES, k);
        } else {
            tg_gui_window_copy(val, sizeof(val), TG_STR(MSG_W_V_AN_EMOJI));
        }
        tg_locale_format(line, sizeof(line), TG_STR(MSG_W_LOOK_STATUS_S),
                         val);
        tg_gui_settings_line(body, sizeof(body), line);
        tg_gui_window_copy(val, sizeof(val),
                           lk->wallpaper == 2   ? TG_STR(MSG_W_V_A_PICTURE)
                           : lk->wallpaper == 1 ? tg_gui_look_hue(
                                                      lk->wallpaper_rgb)
                                                : TG_STR(MSG_W_V_LOOK_NONE));
        tg_locale_format(line, sizeof(line), TG_STR(MSG_W_LOOK_WALLPAPER_S),
                         val);
        tg_gui_settings_line(body, sizeof(body), line);
        /* the packs are a group's: Telegram refuses them on a channel
           (CHAT_ID_INVALID) */
        if (!channel) {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_W_LOOK_EMOJI_PACK_S),
                             lk->emoji_pack[0] != '\0'
                                 ? lk->emoji_pack
                                 : TG_STR(MSG_W_V_LOOK_NONE));
            tg_gui_settings_line(body, sizeof(body), line);
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_W_LOOK_STICKER_PACK_S),
                             lk->sticker_pack[0] != '\0'
                                 ? lk->sticker_pack
                                 : TG_STR(MSG_W_V_LOOK_NONE));
            tg_gui_settings_line(body, sizeof(body), line);
        }
        es.es_Title = (APTR)TG_STR(MSG_RQ_LOOK);
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat = (APTR)(channel ? TG_STR(MSG_RQ_LOOK_CHANNEL)
                                            : TG_STR(MSG_RQ_LOOK_GROUP));
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        /* 1 name colour, 2 profile colour, 3 status, 4 wallpaper,
           5 emoji pack, 6 sticker pack; 0 done */
        if (channel) {
            act = r >= 1L && r <= 4L ? (int)r : 0;
        } else {
            act = r >= 1L && r <= 5L ? (int)r + 1 : 0;
        }
        if (act == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status), said);
            tg_gui_window_paint(state, backend);
            return;
        }
        said[0] = '\0';
        rc = 99; /* nothing sent */
        a = -1L;
        b = -1L;
        if (act == 1 || act == 2) {
            int profile = act == 2;
            int nc = tg_gui_session_look_colors(profile, stdout);

            if (nc < 0) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
                continue;
            }
            tg_gui_window_copy(store[0], TG_GUI_LOOK_LABEL_MAX,
                               TG_STR(MSG_W_V_DEFAULT));
            n = 1;
            for (k = 0; k < nc && n < TG_GUI_LOOK_LABELS; ++k) {
                const struct tg_mtproto_look_color *c =
                    tg_gui_session_look_color(profile, k);

                tg_gui_look_color_label(store[n], TG_GUI_LOOK_LABEL_MAX, c,
                                        channel, lk->level, 1);
                ids[n] = c->id;
                ++n;
            }
            k = tg_gui_window_choice_long(
                ctx, TG_STR(MSG_RQ_LOOK),
                profile ? TG_STR(MSG_W_LOOK_PROFILE_INFO)
                        : TG_STR(MSG_W_LOOK_COLOR_INFO),
                labels, n, -1);
            if (k < 0) {
                continue;
            }
            a = k == 0 ? -1L : (long)ids[k];
            b = -1L;
            if (a >= 0L && np > 0) {
                /* the pattern: none, the one it has, or one of the emoji
                   Telegram offers for patterns */
                int keep = !profile && lk->color_emoji;

                tg_gui_window_copy(store[0], TG_GUI_LOOK_LABEL_MAX,
                                   TG_STR(MSG_W_V_NONE));
                n = 1;
                if (keep) {
                    tg_gui_window_copy(store[1], TG_GUI_LOOK_LABEL_MAX,
                                       TG_STR(MSG_W_KEEP_PATTERN));
                    n = 2;
                }
                for (k = 0; k < np && n < TG_GUI_LOOK_LABELS; ++k) {
                    tg_gui_look_emoji_label(store[n], TG_GUI_LOOK_LABEL_MAX,
                                            TG_GUI_LOOK_LIST_PATTERNS, k);
                    ++n;
                }
                k = tg_gui_window_choice_long(
                    ctx, TG_STR(MSG_RQ_LOOK), TG_STR(MSG_W_LOOK_PATTERN_INFO),
                    labels, n, keep ? 1 : 0);
                if (k < 0) {
                    continue;
                }
                b = k == 0 ? -1L : keep && k == 1 ? -2L
                                                  : (long)(k - (keep ? 2 : 1));
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_CHANGING_THE_LOOK));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_look_set(
                index,
                profile ? TG_GUI_LOOK_PROFILE_COLOR : TG_GUI_LOOK_NAME_COLOR,
                a, b, 0, why, sizeof(why), stdout);
        } else if (act == 3) {
            tg_gui_window_copy(store[0], TG_GUI_LOOK_LABEL_MAX,
                               TG_STR(MSG_W_V_NONE));
            n = 1;
            for (k = 0; k < ne && n < TG_GUI_LOOK_LABELS; ++k) {
                tg_gui_look_emoji_label(store[n], TG_GUI_LOOK_LABEL_MAX,
                                        TG_GUI_LOOK_LIST_STATUSES, k);
                ++n;
            }
            k = tg_gui_window_choice_long(ctx, TG_STR(MSG_RQ_LOOK),
                                          TG_STR(MSG_W_LOOK_STATUS_INFO),
                                          labels, n, -1);
            if (k < 0) {
                continue;
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_CHANGING_THE_LOOK));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_look_set(index, TG_GUI_LOOK_STATUS,
                                              (long)k - 1L, 0L, 0, why,
                                              sizeof(why), stdout);
        } else if (act == 4) {
            /* the names of tg_gui_look_walls, by their hues */
            tg_gui_window_copy(store[0], TG_GUI_LOOK_LABEL_MAX,
                               TG_STR(MSG_W_V_NONE));
            for (k = 0; k < 9; ++k) {
                tg_gui_window_copy(store[k + 1], TG_GUI_LOOK_LABEL_MAX,
                                   tg_gui_look_hue(tg_gui_look_walls[k]));
            }
            tg_gui_window_copy(store[10], TG_GUI_LOOK_LABEL_MAX,
                               TG_STR(MSG_W_A_PICTURE_CHOICE));
            k = tg_gui_window_choice_long(ctx, TG_STR(MSG_RQ_LOOK),
                                          TG_STR(MSG_W_LOOK_WALL_INFO),
                                          labels, 11, -1);
            if (k < 0) {
                continue;
            }
            if (k == 10) {
                tg_locale_format(line, sizeof(line),
                                 TG_STR(MSG_W_A_WALLPAPER_FOR_S), who);
                if (!tg_gui_window_pick_file(state, ctx->window, line, path,
                                             sizeof(path))) {
                    continue;
                }
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_SENDING_THE_PICTURE));
                tg_gui_window_paint(state, backend);
                rc = tg_gui_session_chat_wallpaper_picture(index, path,
                                                           stdout);
                if (rc == 2) {
                    tg_gui_window_copy(said, sizeof(said),
                                       TG_STR(MSG_ST_PICTURE_TOO_BIG));
                } else if (rc == 3) {
                    tg_gui_window_copy(said, sizeof(said),
                                       TG_STR(MSG_ST_COULD_NOT_READ_THAT_FILE));
                } else if (rc == 7) {
                    tg_locale_format(said, sizeof(said),
                                     TG_STR(MSG_ST_NOT_A_PICTURE_S),
                                     tg_gui_session_last_transfer_error());
                } else if (rc != 0) {
                    const char *e = tg_gui_session_last_transfer_error();

                    tg_gui_window_copy(why, sizeof(why), e != 0 ? e : "");
                    tg_gui_look_refusal(said, sizeof(said),
                                        why[0] != '\0' ? -2 : -1, why);
                } else {
                    tg_gui_window_copy(said, sizeof(said),
                                       TG_STR(MSG_ST_LOOK_CHANGED));
                }
                reread = 1;
                continue;
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_CHANGING_THE_LOOK));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_look_set(
                index, TG_GUI_LOOK_WALLPAPER,
                k == 0 ? -1L : (long)tg_gui_look_walls[k - 1], 0L, 0, why,
                sizeof(why), stdout);
        } else {
            int emoji = act == 5;
            int sets;

            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_READING_WHAT_TELEGRAM_OFFERS));
            tg_gui_window_paint(state, backend);
            sets = emoji ? tg_gui_session_look_emoji_sets(stdout)
                         : tg_gui_session_sticker_sets(stdout);
            tg_gui_window_copy(state->status, sizeof(state->status), "");
            tg_gui_window_paint(state, backend);
            tg_gui_window_copy(store[0], TG_GUI_LOOK_LABEL_MAX,
                               TG_STR(MSG_W_V_NONE));
            tg_gui_window_copy(store[1], TG_GUI_LOOK_LABEL_MAX,
                               TG_STR(MSG_W_BY_NAME_OR_LINK));
            n = 2;
            for (k = 0; k < sets && n < TG_GUI_LOOK_LABELS; ++k) {
                if (emoji) {
                    tg_gui_session_look_emoji_set_title(k, utf8,
                                                        sizeof(utf8));
                } else {
                    tg_gui_session_sticker_set_title(k, utf8, sizeof(utf8));
                }
                tg_gui_driver_text_from_utf8(val, sizeof(val), utf8);
                tg_gui_requester_text(store[n], TG_GUI_LOOK_LABEL_MAX, val,
                                      1);
                ++n;
            }
            k = tg_gui_window_choice_long(
                ctx, TG_STR(MSG_RQ_LOOK),
                emoji ? TG_STR(MSG_W_LOOK_EMOJI_INFO)
                      : TG_STR(MSG_W_LOOK_STICKER_INFO),
                labels, n, -1);
            if (k < 0) {
                continue;
            }
            text[0] = '\0';
            if (k == 1) {
                tg_gui_window_copy(text, sizeof(text),
                                   emoji ? lk->emoji_pack : lk->sticker_pack);
                if (!tg_gui_window_text_dialog(
                        ctx, ctx->window, TG_STR(MSG_RQ_LOOK),
                        TG_STR(MSG_W_PACK_NAME_INFO), TG_STR(MSG_W_PACK_FIELD),
                        TG_STR(MSG_W_SAVE), text, sizeof(text)) ||
                    text[0] == '\0') {
                    continue;
                }
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_CHANGING_THE_LOOK));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_look_set(
                index,
                emoji ? TG_GUI_LOOK_EMOJI_PACK : TG_GUI_LOOK_STICKER_PACK,
                k == 0 ? -1L : (long)k - 2L, 0L, k == 1 ? text : 0, why,
                sizeof(why), stdout);
        }
        if (rc == 0) {
            tg_gui_window_copy(said, sizeof(said),
                               TG_STR(MSG_ST_LOOK_CHANGED));
            reread = 1;
        } else if (rc != 99) {
            tg_gui_look_refusal(said, sizeof(said), rc, why);
        }
    }
}

/* The description as typed: Telegram takes 255 characters. */
#define TG_GUI_CHAT_ABOUT_MAX 256

/* text after what out holds, cut to fit */
static void tg_gui_window_append(char *out, unsigned long size,
                                 const char *text)
{
    unsigned long len = (unsigned long)strlen(out);

    if (len + 1UL < size) {
        tg_gui_window_copy(out + len, size - len, text);
    }
}

/* 0.9 step 5: what Telegram said no to about links or requests, on the
   status line. */
static void tg_gui_invite_refusal(tg_gui_state *state, int rc,
                                  const char *why)
{
    if (rc == -2 && (strcmp(why, "CHAT_ADMIN_REQUIRED") == 0 ||
                     strcmp(why, "RIGHT_FORBIDDEN") == 0)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_ONLY_AN_ADMIN_SEES_THAT));
    } else if (rc == -2) {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S), why);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

/* A link of the list as one line: the link, then what sets it apart
   (permanent, how many came in of how many, until when, asks first,
   how many are asking). */
static void tg_gui_invite_line(char *out, unsigned long size,
                               const tg_mtproto_invite *inv)
{
    static char part[64];
    char when[20];
    int first = 1;

    tg_gui_requester_text(out, size, inv->link, 1);
#define TG_GUI_INVITE_PART(text)                                            \
    do {                                                                    \
        tg_gui_window_append(out, size, first ? "  (" : ", ");              \
        tg_gui_window_append(out, size, (text));                            \
        first = 0;                                                          \
    } while (0)
    if (inv->title[0] != '\0') {
        tg_gui_requester_text(part, sizeof(part), inv->title, 1);
        TG_GUI_INVITE_PART(part);
    }
    if (inv->permanent) {
        TG_GUI_INVITE_PART(TG_STR(MSG_W_INV_PERMANENT));
    }
    if (inv->usage_limit != 0UL) {
        tg_locale_format(part, sizeof(part), TG_STR(MSG_W_INV_JOINED_LU_OF_LU),
                         inv->usage, inv->usage_limit);
        TG_GUI_INVITE_PART(part);
    } else if (inv->usage != 0UL) {
        tg_locale_format(part, sizeof(part), TG_STR(MSG_W_INV_JOINED_LU),
                         inv->usage);
        TG_GUI_INVITE_PART(part);
    }
    if (inv->expire_date != 0UL) {
        tg_gui_session_when_text(inv->expire_date, when);
        tg_locale_format(part, sizeof(part), TG_STR(MSG_W_INV_UNTIL_S), when);
        TG_GUI_INVITE_PART(part);
    }
    if (inv->request_needed) {
        TG_GUI_INVITE_PART(TG_STR(MSG_W_INV_ASKS_FIRST));
    }
    if (inv->requested != 0UL) {
        tg_locale_format(part, sizeof(part), TG_STR(MSG_W_INV_LU_ASKING),
                         inv->requested);
        TG_GUI_INVITE_PART(part);
    }
#undef TG_GUI_INVITE_PART
    if (!first) {
        tg_gui_window_append(out, size, ")");
    }
}

/* Requests... of the invite links: who asks to come in, read; then all
   let in or turned away at once, or the people in the sidebar, where a
   row's menu answers one. */
static void tg_gui_window_join_requests(tg_gui_state *state,
                                        tg_gui_amiga_ctx *ctx,
                                        unsigned long index, const char *name,
                                        const char *who,
                                        tg_gui_backend *backend)
{
    static char body[900];
    static char line[120];
    char why[48];
    struct EasyStruct es;
    int n;
    int k;
    int rc;
    LONG r;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_THE_REQUESTS));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_members_run(index, TG_MTPROTO_MEMBERS_REQUESTS, "",
                                   why, sizeof(why), stdout);
    if (n <= 0) {
        if (n == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_NO_JOIN_REQUESTS));
        } else {
            tg_gui_invite_refusal(state, n, why);
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_JOIN_REQUESTS_OF_S),
                     who);
    tg_gui_window_append(body, sizeof(body), "\n");
    for (k = 0; k < n && k < 8; ++k) {
        tg_gui_requester_text(line, sizeof(line),
                              tg_gui_session_search_name(k), 1);
        tg_gui_window_append(body, sizeof(body), "\n");
        tg_gui_window_append(body, sizeof(body), line);
    }
    if (n > 8) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_W_AND_LU_MORE),
                         (unsigned long)(n - 8));
        tg_gui_window_append(body, sizeof(body), "\n");
        tg_gui_window_append(body, sizeof(body), line);
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_JOIN_REQUESTS);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_JOIN_CHOICES);
    r = tg_gui_amiga_easyreq_args(ctx->window, &es);
    tg_gui_window_paint(state, backend);
    if (r == 1L) {
        /* the people stand in the sidebar, as Members... puts them */
        if (state->archive_view) {
            tg_gui_session_set_archive_view(0);
        }
        tg_gui_side_peer = index;
        tg_gui_window_copy(tg_gui_side_title, sizeof(tg_gui_side_title),
                           name);
        tg_gui_side_filter = TG_MTPROTO_MEMBERS_REQUESTS;
        tg_gui_side_query[0] = '\0';
        tg_gui_side_kind = TG_GUI_SIDE_MEMBERS;
        tg_gui_window_side_list(state, backend, n, why, 1,
                                TG_STR(MSG_ST_NO_JOIN_REQUESTS),
                                TG_STR(MSG_ST_REQUESTS_CLICK_ONE), 0);
        return;
    }
    if (r != 2L && r != 3L) {
        return;
    }
    tg_locale_format(body, sizeof(body),
                     r == 2L ? TG_STR(MSG_W_ACCEPT_ALL_S)
                             : TG_STR(MSG_W_DECLINE_ALL_S),
                     who);
    es.es_GadgetFormat = r == 2L ? (APTR)TG_STR(MSG_RQ_ACCEPT_ALL_CANCEL)
                                 : (APTR)TG_STR(MSG_RQ_DECLINE_ALL_CANCEL);
    if (tg_gui_amiga_easyreq_args(ctx->window, &es) != 1L) {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_TELEGRAM));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_invite_act(index,
                                   r == 2L ? TG_GUI_INVITE_ACCEPT_ALL
                                           : TG_GUI_INVITE_DECLINE_ALL,
                                   0, 0UL, 0UL, 0, why, sizeof(why), stdout);
    if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           r == 2L ? TG_STR(MSG_ST_ALL_ACCEPTED)
                                   : TG_STR(MSG_ST_ALL_DECLINED));
    } else {
        tg_gui_invite_refusal(state, rc, why);
    }
    tg_gui_window_paint(state, backend);
}

/* Which link of the list: the only one, or the one picked; -1 none. */
static int tg_gui_window_invite_pick(tg_gui_amiga_ctx *ctx, int n)
{
    static const char *labels[16];
    int k;

    if (n == 1) {
        return 0;
    }
    for (k = 0; k < n && k < 16; ++k) {
        const tg_mtproto_invite *inv = tg_gui_session_invite(k);

        labels[k] = inv != 0 ? inv->link : "";
    }
    return tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_INVITE_LINKS),
                                       TG_STR(MSG_W_WHICH_LINK), labels,
                                       n < 16 ? n : 16, 0);
}

/* Invites... of Edit group / Edit channel: this account's working links
   in a requester, again after each change: New... (how long, straight in
   or asking first, for how many; then its QR code), Show... (a link's QR
   code, Copy puts it on the clipboard), Revoke..., Requests... */
static void tg_gui_window_invites(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                  unsigned long index, const char *name,
                                  const char *who, tg_gui_backend *backend)
{
    static char body[1400];
    static char line[240];
    static char link[sizeof(((tg_mtproto_invite *)0)->link)];
    char why[48];
    struct EasyStruct es;
    const tg_mtproto_invite *inv;
    unsigned long seconds;
    unsigned long limit;
    int request;
    int n;
    int k;
    int rc;
    LONG r;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_INVITE_LINKS);
    es.es_TextFormat = (APTR)body;
    for (;;) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_READING_INVITE_LINKS));
        tg_gui_window_paint(state, backend);
        n = tg_gui_session_invite_act(index, TG_GUI_INVITE_LIST, 0, 0UL, 0UL,
                                      0, why, sizeof(why), stdout);
        if (n < 0) {
            tg_gui_invite_refusal(state, n, why);
            tg_gui_window_paint(state, backend);
            return;
        }
        state->status[0] = '\0';
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_INVITE_LINKS_OF_S),
                         who);
        tg_gui_window_append(body, sizeof(body), "\n");
        if (n == 0) {
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body),
                                 TG_STR(MSG_W_NO_INVITE_LINKS));
        }
        for (k = 0; k < n && k < 8; ++k) {
            inv = tg_gui_session_invite(k);
            if (inv != 0) {
                tg_gui_invite_line(line, sizeof(line), inv);
                tg_gui_window_append(body, sizeof(body), "\n");
                tg_gui_window_append(body, sizeof(body), line);
            }
        }
        if (tg_gui_session_invites_total() > 8UL &&
            tg_gui_session_invites_total() >= (unsigned long)k) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_W_AND_LU_MORE),
                             tg_gui_session_invites_total() -
                                 (unsigned long)k);
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body), line);
        }
        es.es_GadgetFormat = n > 0 ? (APTR)TG_STR(MSG_RQ_INVITES_BUTTONS)
                                   : (APTR)TG_STR(MSG_RQ_INVITES_BUTTONS_NONE);
        tg_gui_window_paint(state, backend);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (n == 0 && r == 2L) {
            r = 4L; /* New...|Requests...|Done: the second is Requests */
        }
        if (r == 1L) { /* New... */
            tg_locale_format(body, sizeof(body),
                             TG_STR(MSG_W_NEW_LINK_HOW_LONG_S), who);
            es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_INVITE_EXPIRY_CHOICES);
            r = tg_gui_amiga_easyreq_args(ctx->window, &es);
            if (r < 1L || r > 4L) {
                continue;
            }
            seconds = r == 2L ? 86400UL : r == 3L ? 7UL * 86400UL
                    : r == 4L ? 30UL * 86400UL : 0UL;
            tg_gui_window_copy(body, sizeof(body), TG_STR(MSG_W_NEW_LINK_WHO));
            es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_INVITE_WHO_CHOICES);
            r = tg_gui_amiga_easyreq_args(ctx->window, &es);
            if (r != 1L && r != 2L) {
                continue;
            }
            request = r == 2L;
            limit = 0UL;
            if (!request) {
                /* Telegram takes no limit on a link that asks first */
                tg_gui_window_copy(body, sizeof(body),
                                   TG_STR(MSG_W_NEW_LINK_LIMIT));
                es.es_GadgetFormat =
                    (APTR)TG_STR(MSG_RQ_INVITE_LIMIT_CHOICES);
                r = tg_gui_amiga_easyreq_args(ctx->window, &es);
                if (r < 1L || r > 4L) {
                    continue;
                }
                limit = r == 2L ? 1UL : r == 3L ? 10UL : r == 4L ? 100UL
                                                               : 0UL;
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_MAKING_THE_LINK));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_invite_act(index, TG_GUI_INVITE_NEW, 0,
                                           seconds, limit, request, why,
                                           sizeof(why), stdout);
            inv = tg_gui_session_invite(-1);
            if (rc != 0 || inv == 0) {
                tg_gui_invite_refusal(state, rc != 0 ? rc : -1, why);
                tg_gui_window_paint(state, backend);
                return;
            }
            tg_gui_window_copy(link, sizeof(link), inv->link);
            state->status[0] = '\0';
            tg_gui_window_paint(state, backend);
            if (tg_gui_window_qr_dialog(ctx, ctx->window, link)) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_LINK_COPIED));
                tg_gui_window_paint(state, backend);
                return;
            }
        } else if (r == 2L) { /* Show... */
            k = tg_gui_window_invite_pick(ctx, n);
            inv = tg_gui_session_invite(k);
            if (inv == 0) {
                continue;
            }
            tg_gui_window_copy(link, sizeof(link), inv->link);
            tg_gui_window_paint(state, backend);
            if (tg_gui_window_qr_dialog(ctx, ctx->window, link)) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_LINK_COPIED));
                tg_gui_window_paint(state, backend);
                return;
            }
        } else if (r == 3L) { /* Revoke... */
            k = tg_gui_window_invite_pick(ctx, n);
            inv = tg_gui_session_invite(k);
            if (inv == 0) {
                continue;
            }
            tg_gui_window_paint(state, backend);
            tg_gui_requester_text(line, sizeof(line), inv->link, 1);
            tg_locale_format(body, sizeof(body), TG_STR(MSG_W_REVOKE_S),
                             line);
            es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_REVOKE_CANCEL);
            if (tg_gui_amiga_easyreq_args(ctx->window, &es) != 1L) {
                continue;
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_ASKING_TELEGRAM));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_invite_act(index, TG_GUI_INVITE_REVOKE, k,
                                           0UL, 0UL, 0, why, sizeof(why),
                                           stdout);
            if (rc != 0) {
                tg_gui_invite_refusal(state, rc, why);
                tg_gui_window_paint(state, backend);
                return;
            }
        } else if (r == 4L) { /* Requests... */
            tg_gui_window_join_requests(state, ctx, index, name, who,
                                        backend);
            return;
        } else {
            return; /* Done */
        }
    }
}

/* --- 0.9 step 6: recent actions (the admin log) ------------------------ */

/* One event as a line: when, who, what. */
static void tg_gui_log_line(char *out, unsigned long size,
                            const tg_mtproto_admin_event *e)
{
    static char who[64];
    static char what[200];
    char when[24];

    tg_gui_session_when_text(e->date, when);
    tg_gui_frontend_log_name(who, sizeof(who), e->actor_hi, e->actor_lo);
    tg_gui_frontend_log_what(what, sizeof(what), e);
    tg_gui_window_copy(out, size, when);
    tg_gui_window_append(out, size, "  ");
    tg_gui_window_append(out, size, who);
    tg_gui_window_append(out, size, ": ");
    tg_gui_window_append(out, size, what);
    if (strlen(out) > 110U) {
        strcpy(out + 107, "...");
    }
}

/* Recent actions... of a supergroup's or channel's row: a page of its
   admin log at a time, newest first, with Older, Filters... (the kinds
   shown), Search... (words in it) and Close. */
static void tg_gui_window_admin_log(tg_gui_state *state,
                                    tg_gui_amiga_ctx *ctx, int ci,
                                    tg_gui_backend *backend)
{
    static char body[2600];
    static char line[240];
    static char shown[240];
    static char who[200];
    static char query[64];
    static char typed[64];
    static char info[120];
    static int on[TG_GUI_LOG_FILTERS];
    static const char *labels[TG_GUI_LOG_FILTERS];
    static unsigned long bits[TG_GUI_LOG_FILTERS];
    char why[48];
    struct EasyStruct es;
    const tg_mtproto_admin_event *e;
    unsigned long index;
    unsigned long filter = 0UL;
    unsigned long before_hi = 0UL;
    unsigned long before_lo = 0UL;
    unsigned long stop_hi;
    unsigned long stop_lo;
    int partial;
    int paged = 0;
    int more;
    int n;
    int k;
    LONG r;

    if (ci < 0 || ci >= state->chat_count || !state->chats[ci].is_group) {
        return;
    }
    index = state->chats[ci].index;
    tg_gui_requester_text(who, sizeof(who), state->chats[ci].name, 1);
    query[0] = '\0';
    for (k = 0; k < TG_GUI_LOG_FILTERS; ++k) {
        on[k] = 1;
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_RECENT_ACTIONS);
    es.es_TextFormat = (APTR)body;
    for (;;) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_READING_RECENT_ACTIONS));
        tg_gui_window_paint(state, backend);
        n = tg_gui_session_admin_log_run(index, filter, query, before_hi,
                                         before_lo, why, sizeof(why), stdout);
        if (n < 0) {
            tg_gui_invite_refusal(state, n, why);
            tg_gui_window_paint(state, backend);
            return;
        }
        state->status[0] = '\0';
        partial = tg_gui_session_admin_log_partial(&stop_hi, &stop_lo);
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_RECENT_ACTIONS_IN_S),
                         who);
        if (filter != 0UL) {
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body),
                                 TG_STR(MSG_W_LOG_ONLY_SOME));
        }
        if (query[0] != '\0') {
            tg_gui_requester_text(shown, sizeof(shown), query, 1);
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_W_LOG_LOOKING_FOR_S), shown);
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body), line);
        }
        tg_gui_window_append(body, sizeof(body), "\n");
        if (n == 0 && !partial) {
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body),
                                 paged ? TG_STR(MSG_W_NO_OLDER_ACTIONS)
                                       : TG_STR(MSG_W_NO_RECENT_ACTIONS));
        }
        for (k = 0; k < n; ++k) {
            e = tg_gui_session_admin_event(k);
            if (e == 0) {
                break;
            }
            tg_gui_log_line(shown, sizeof(shown), e);
            tg_gui_requester_text(line, sizeof(line), shown, 1);
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body), line);
        }
        if (partial && (stop_hi != 0UL || stop_lo != 0UL)) {
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body),
                                 TG_STR(MSG_W_LOG_UNREADABLE));
        }
        /* a page full, or one that stopped short: there is more */
        more = partial || n >= TG_MTPROTO_ADMIN_LOG_MAX - 1;
        es.es_GadgetFormat = more ? (APTR)TG_STR(MSG_RQ_LOG_BUTTONS_MORE)
                             : paged ? (APTR)TG_STR(MSG_RQ_LOG_BUTTONS_START)
                                     : (APTR)TG_STR(MSG_RQ_LOG_BUTTONS);
        tg_gui_window_paint(state, backend);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (!more && !paged && r != 0L) {
            ++r; /* Filters...|Search...|Close: no first button */
        }
        if (r == 0L) {
            return;
        }
        if (r == 1L) {
            if (more) {
                if (partial && (stop_hi != 0UL || stop_lo != 0UL)) {
                    before_hi = stop_hi; /* past the one not shown */
                    before_lo = stop_lo;
                } else if (n > 0) {
                    e = tg_gui_session_admin_event(n - 1);
                    before_hi = e->id_hi;
                    before_lo = e->id_lo;
                }
                paged = 1;
            } else {
                before_hi = before_lo = 0UL;
                paged = 0;
            }
        } else if (r == 2L) {
            for (k = 0; k < TG_GUI_LOG_FILTERS; ++k) {
                labels[k] = tg_gui_frontend_log_filter(k, &bits[k]);
            }
            tg_gui_window_copy(info, sizeof(info),
                               TG_STR(MSG_W_LOG_SHOW_WHICH));
            if (tg_gui_window_check_dialog(ctx, ctx->window,
                                           TG_STR(MSG_W_LOG_FILTERS), info,
                                           labels, on, TG_GUI_LOG_FILTERS)) {
                filter = 0UL;
                for (k = 0; k < TG_GUI_LOG_FILTERS; ++k) {
                    if (on[k]) {
                        filter |= bits[k];
                    }
                }
                if (filter == 0x7ffffUL || filter == 0UL) {
                    /* all of them (none would show nothing): no filter */
                    filter = 0UL;
                    for (k = 0; k < TG_GUI_LOG_FILTERS; ++k) {
                        on[k] = 1;
                    }
                }
                before_hi = before_lo = 0UL;
                paged = 0;
            }
        } else if (r == 3L) {
            tg_gui_window_copy(typed, sizeof(typed), query);
            if (tg_gui_window_text_dialog(ctx, ctx->window,
                                          TG_STR(MSG_W_LOG_SEARCH),
                                          TG_STR(MSG_W_LOG_SEARCH_INFO),
                                          TG_STR(MSG_W_LOG_WORDS),
                                          TG_STR(MSG_W_LOG_FIND), typed,
                                          sizeof(typed))) {
                tg_gui_window_copy(query, sizeof(query), typed);
                before_hi = before_lo = 0UL;
                paged = 0;
            }
        }
    }
}

/* --- 0.9 step 7: new groups and channels, and their members --------- */

static void tg_gui_privacy_refusal(tg_gui_state *state, int rc,
                                   const char *why); /* step 8, below */

/* The address book in the left column, each contact's menu starting
   with "Add to <name>" for the group or channel peer_index, until ESC
   takes the address book away. */
static void tg_gui_window_add_members(tg_gui_state *state,
                                      tg_gui_backend *backend,
                                      unsigned long peer_index,
                                      const char *name)
{
    static char who[64];

    state->add_to_on = 0;
    tg_gui_window_contacts(state, backend);
    if (state->chat_count <= 0 || !state->chats[0].contact_row) {
        return; /* no address book: the status line says why */
    }
    tg_gui_requester_text(who, sizeof(who), name, 1);
    if (strlen(who) > 40U) {
        strcpy(who + 37, "...");
    }
    tg_locale_format(state->add_to_label, sizeof(state->add_to_label),
                     TG_STR(MSG_G_ADD_TO_S), who);
    state->add_to_on = 1;
    state->add_to_kind = 0;
    state->add_to_index = peer_index;
    tg_locale_format(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_ADD_TO_S_HOW), who);
    tg_gui_window_paint(state, backend);
}

/* New group... and New channel... of the Chats menu: a name (and for a
   channel a description), the group made on Telegram as a supergroup of
   this account, opened, and its first members picked from the address
   book. */
static void tg_gui_window_new_chat(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                   tg_gui_backend *backend, int broadcast)
{
    static char name[128];
    static char about[256];
    char why[48];
    int rc;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->forward_pick_active) {
        return;
    }
    name[0] = '\0';
    if (!tg_gui_window_text_dialog(
            ctx, ctx->window,
            broadcast ? TG_STR(MSG_W_NEW_CHANNEL) : TG_STR(MSG_W_NEW_GROUP),
            broadcast ? TG_STR(MSG_W_NEW_CHANNEL_INFO)
                      : TG_STR(MSG_W_NEW_GROUP_INFO),
            TG_STR(MSG_W_NAME_FIELD), TG_STR(MSG_W_CREATE), name,
            sizeof(name)) ||
        name[0] == '\0') {
        tg_gui_window_paint(state, backend);
        return;
    }
    about[0] = '\0';
    if (broadcast &&
        !tg_gui_window_text_dialog(ctx, ctx->window,
                                   TG_STR(MSG_W_NEW_CHANNEL),
                                   TG_STR(MSG_W_NEW_CHANNEL_ABOUT),
                                   TG_STR(MSG_W_ABOUT_FIELD),
                                   TG_STR(MSG_W_CREATE), about,
                                   sizeof(about))) {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       broadcast ? TG_STR(MSG_ST_MAKING_THE_CHANNEL)
                                 : TG_STR(MSG_ST_MAKING_THE_GROUP));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_chat_create(broadcast, name, about, why, sizeof(why),
                                    stdout);
    if (rc < 0) {
        if (rc == -2 && strcmp(why, "CHANNELS_TOO_MUCH") == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_TOO_MANY_GROUPS));
        } else {
            tg_gui_invite_refusal(state, rc, why);
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    if (rc != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_MADE_NOT_OPENED));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_add_members(state, backend,
                              tg_gui_session_current_peer_index(), name);
}

/* "Add to <group>" on a contact's row: that person into the group, and
   what came of it on the status line; the address book stays for the
   next one. */
static void tg_gui_window_contact_add(tg_gui_state *state, int ci,
                                      tg_gui_backend *backend)
{
    static char who[64];
    char why[48];
    const char *said = 0;
    int rc;

    tg_gui_requester_text(who, sizeof(who), state->chats[ci].name, 1);
    if (state->add_to_kind != 0) {
        /* an exception of a privacy key: always let in, or never */
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_READING_PRIVACY));
        tg_gui_window_paint(state, backend);
        rc = tg_gui_session_privacy_add(state->add_to_key,
                                        state->add_to_kind == 1, ci, why,
                                        sizeof(why), stdout);
        if (rc == 0) {
            tg_locale_format(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_PRIVACY_S_SAVED), who);
        } else if (rc == 4) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_PRIVACY_FULL));
        } else {
            tg_gui_privacy_refusal(state, rc, why);
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_locale_format(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_ADDING_S), who);
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_chat_add_member(state->add_to_index, ci, why,
                                        sizeof(why), stdout);
    if (rc == 0) {
        said = TG_STR(MSG_ST_S_ADDED);
    } else if (rc == 3 ||
               (rc == -2 && strcmp(why, "USER_PRIVACY_RESTRICTED") == 0)) {
        said = TG_STR(MSG_ST_S_PRIVACY_NO_ADD);
    } else if (rc == -2 && strcmp(why, "USER_ALREADY_PARTICIPANT") == 0) {
        said = TG_STR(MSG_ST_S_ALREADY_IN);
    } else if (rc == -2 && strcmp(why, "USER_NOT_MUTUAL_CONTACT") == 0) {
        said = TG_STR(MSG_ST_S_NOT_MUTUAL);
    }
    if (said != 0) {
        tg_locale_format(state->status, sizeof(state->status), said, who);
    } else if (rc == -2 && (strcmp(why, "USERS_TOO_MUCH") == 0 ||
                            strcmp(why, "CHAT_MEMBER_ADD_FAILED") == 0)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_GROUP_FULL));
    } else if (rc == -2 && (strcmp(why, "PEER_FLOOD") == 0 ||
                            strncmp(why, "FLOOD", 5U) == 0)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_TOO_MANY_ADDED));
    } else {
        tg_gui_invite_refusal(state, rc, why);
    }
    tg_gui_window_paint(state, backend);
}

/* --- 0.9 step 8: privacy, the blocked list, connected websites -------- */

/* The keys' names, in the session's order, and the account's deletion. */
static const char *tg_gui_privacy_label(int k)
{
    switch (k) {
    case 0: return TG_STR(MSG_W_PK_PHONE);
    case 1: return TG_STR(MSG_W_PK_FIND);
    case 2: return TG_STR(MSG_W_PK_SEEN);
    case 3: return TG_STR(MSG_W_PK_PHOTO);
    case 4: return TG_STR(MSG_W_PK_BIO);
    case 5: return TG_STR(MSG_W_PK_BIRTHDAY);
    case 6: return TG_STR(MSG_W_PK_FORWARDS);
    case 7: return TG_STR(MSG_W_PK_CALLS);
    case 8: return TG_STR(MSG_W_PK_P2P);
    case 9: return TG_STR(MSG_W_PK_INVITES);
    case 10: return TG_STR(MSG_W_PK_VOICE);
    default: return TG_STR(MSG_W_PK_TTL);
    }
}

static const char *tg_gui_privacy_value(int base)
{
    switch (base) {
    case TG_MTPROTO_PRIVACY_ALL: return TG_STR(MSG_W_PV_ALL);
    case TG_MTPROTO_PRIVACY_CONTACTS: return TG_STR(MSG_W_PV_CONTACTS);
    case TG_MTPROTO_PRIVACY_NOBODY: return TG_STR(MSG_W_PV_NOBODY);
    default: return TG_STR(MSG_W_PV_CLOSE);
    }
}

/* Days as the months the apps offer (30 a month, 365 a year). */
static void tg_gui_ttl_text(char *out, unsigned long size, long days)
{
    unsigned long months = ((unsigned long)days * 10UL + 152UL) / 304UL;

    if (months <= 1UL) {
        tg_gui_window_copy(out, size, TG_STR(MSG_W_V_ONE_MONTH));
    } else {
        tg_locale_format(out, size, TG_STR(MSG_W_V_LU_MONTHS), months);
    }
}

/* What Telegram said no to, on the status line. */
static void tg_gui_privacy_refusal(tg_gui_state *state, int rc,
                                   const char *why)
{
    if (rc == -2 && strncmp(why, "PREMIUM", 7U) == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_PRIVACY_PREMIUM));
    } else {
        tg_gui_invite_refusal(state, rc, why);
    }
}

/* The exceptions of key k: who is always let in, who never, and the
   buttons to add some (from the address book) or take them all away. */
static void tg_gui_window_privacy_exceptions(tg_gui_state *state,
                                             tg_gui_amiga_ctx *ctx, int k,
                                             tg_gui_backend *backend)
{
    static char body[2200];
    static char line[200];
    static char name[64];
    struct EasyStruct es;
    const tg_mtproto_privacy *p = tg_gui_session_privacy(k);
    char why[48];
    int side;
    int i;
    int rc;
    LONG r;

    if (p == 0) {
        return;
    }
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_EXC_HEAD_S_S),
                     tg_gui_privacy_label(k), tg_gui_privacy_value(p->base));
    for (side = 0; side < 2; ++side) {
        int n = side == 0 ? p->allow_count : p->deny_count;
        int groups = side == 0 ? p->allow_chat_count : p->deny_chat_count;

        if ((side == 0 && p->base == TG_MTPROTO_PRIVACY_ALL) ||
            (side == 1 && p->base == TG_MTPROTO_PRIVACY_NOBODY)) {
            continue; /* everybody let in, or nobody: no such exceptions */
        }
        tg_gui_window_append(body, sizeof(body), "\n\n");
        tg_gui_window_append(body, sizeof(body),
                             side == 0 ? TG_STR(MSG_W_EXC_ALWAYS)
                                       : TG_STR(MSG_W_EXC_NEVER));
        if (n == 0 && groups == 0) {
            tg_gui_window_append(body, sizeof(body), " ");
            tg_gui_window_append(body, sizeof(body), TG_STR(MSG_W_EXC_NONE));
        }
        for (i = 0; i < n && i < 10; ++i) {
            const char *w = tg_gui_session_privacy_who(side == 0, i);

            if (w[0] == '\0') {
                tg_gui_window_copy(name, sizeof(name), "?");
            } else {
                tg_gui_driver_text_from_utf8(name, sizeof(name), w);
            }
            tg_gui_requester_text(line, sizeof(line), name, 1);
            tg_gui_window_append(body, sizeof(body), "\n  ");
            tg_gui_window_append(body, sizeof(body), line);
        }
        if (n > 10) {
            tg_gui_window_append(body, sizeof(body), "\n  ...");
        }
        if (groups > 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_W_EXC_GROUPS_D),
                             groups);
            tg_gui_window_append(body, sizeof(body), "\n  ");
            tg_gui_window_append(body, sizeof(body), line);
        }
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_EXCEPTIONS);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat =
        p->base == TG_MTPROTO_PRIVACY_ALL
            ? (APTR)TG_STR(MSG_RQ_EXC_BUTTONS_ALL)
            : p->base == TG_MTPROTO_PRIVACY_NOBODY
                  ? (APTR)TG_STR(MSG_RQ_EXC_BUTTONS_NOBODY)
                  : (APTR)TG_STR(MSG_RQ_EXC_BUTTONS);
    r = tg_gui_amiga_easyreq_args(ctx->window, &es);
    tg_gui_window_paint(state, backend);
    if (r == 0L) {
        return;
    }
    /* the buttons by what they do: 1 allow, 2 never, 3 remove them */
    if (p->base == TG_MTPROTO_PRIVACY_ALL) {
        r = r == 1L ? 2L : 3L;
    } else if (p->base == TG_MTPROTO_PRIVACY_NOBODY) {
        r = r == 1L ? 1L : 3L;
    }
    if (r == 3L) {
        rc = tg_gui_session_privacy_set(k, p->base, 1, why, sizeof(why),
                                        stdout);
        if (rc == 0) {
            tg_locale_format(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_PRIVACY_S_SAVED),
                             tg_gui_privacy_label(k));
        } else {
            tg_gui_privacy_refusal(state, rc, why);
        }
        tg_gui_window_paint(state, backend);
        return;
    }
    /* Allow... or Never allow...: the address book, each contact's menu
       starting with "Allow: <key>" or "Never: <key>" */
    state->add_to_on = 0;
    tg_gui_window_contacts(state, backend);
    if (state->chat_count <= 0 || !state->chats[0].contact_row) {
        return;
    }
    tg_locale_format(state->add_to_label, sizeof(state->add_to_label),
                     r == 1L ? TG_STR(MSG_G_ALLOW_S) : TG_STR(MSG_G_NEVER_S),
                     tg_gui_privacy_label(k));
    state->add_to_on = 1;
    state->add_to_kind = r == 1L ? 1 : 2;
    state->add_to_key = k;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       r == 1L ? TG_STR(MSG_ST_PICK_ALLOW)
                               : TG_STR(MSG_ST_PICK_NEVER));
    tg_gui_window_paint(state, backend);
}

/* The blocked list: who, and Unblock... for one of the first. */
static void tg_gui_window_blocked(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                  tg_gui_backend *backend)
{
    static char body[1600];
    static char line[120];
    static char names[16][48];
    static const char *labels[16];
    struct EasyStruct es;
    char why[48];
    int n;
    int k;
    int shown;
    int rc;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_PRIVACY));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_blocked_run(why, sizeof(why), stdout);
    state->status[0] = '\0';
    tg_gui_window_paint(state, backend);
    if (n < 0) {
        tg_gui_privacy_refusal(state, n, why);
        tg_gui_window_paint(state, backend);
        return;
    }
    shown = n < 16 ? n : 16;
    if (n == 0) {
        tg_gui_window_copy(body, sizeof(body), TG_STR(MSG_W_BLOCKED_NONE));
    } else {
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_BLOCKED_D),
                         (int)tg_gui_session_blocked_total());
        if ((unsigned long)shown < tg_gui_session_blocked_total()) {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_W_BLOCKED_FIRST_D), shown);
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body), line);
        }
        tg_gui_window_append(body, sizeof(body), "\n");
    }
    for (k = 0; k < shown; ++k) {
        const char *w = tg_gui_session_blocked_name(k);

        if (w[0] == '\0') {
            tg_gui_window_copy(line, sizeof(line), "?");
        } else {
            tg_gui_driver_text_from_utf8(line, sizeof(line), w);
        }
        tg_gui_requester_text(names[k], sizeof(names[k]), line, 1);
        labels[k] = names[k];
        tg_gui_window_append(body, sizeof(body), "\n");
        tg_gui_window_append(body, sizeof(body), names[k]);
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_BLOCKED);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = n > 0 ? (APTR)TG_STR(MSG_RQ_UNBLOCK_CLOSE)
                               : (APTR)TG_STR(MSG_RQ_OK);
    if (tg_gui_amiga_easyreq_args(ctx->window, &es) != 1L || n == 0) {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_paint(state, backend);
    k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_BLOCKED),
                                    TG_STR(MSG_W_UNBLOCK_WHO), labels, shown,
                                    0);
    if (k < 0) {
        tg_gui_window_paint(state, backend);
        return;
    }
    rc = tg_gui_session_unblock(k, why, sizeof(why), stdout);
    if (rc == 0) {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_S_UNBLOCKED), names[k]);
    } else {
        tg_gui_privacy_refusal(state, rc, why);
    }
    tg_gui_window_paint(state, backend);
}

/* The websites this account logged in to: Log out... of one, Log out
   all. */
static void tg_gui_window_websites(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                   tg_gui_backend *backend)
{
    static char body[2000];
    static char line[240];
    static char part[120];
    static char domains[TG_GUI_WEBSITES_MAX][64];
    static const char *labels[TG_GUI_WEBSITES_MAX];
    struct EasyStruct es;
    const tg_mtproto_web_site *s;
    char why[48];
    char when[24];
    int n;
    int k;
    int rc;
    LONG r;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_PRIVACY));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_websites(0, 0, why, sizeof(why), stdout);
    state->status[0] = '\0';
    tg_gui_window_paint(state, backend);
    if (n < 0) {
        tg_gui_privacy_refusal(state, n, why);
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(body, sizeof(body),
                       n == 0 ? TG_STR(MSG_W_WEBSITES_NONE)
                              : TG_STR(MSG_W_WEBSITES_HEAD));
    for (k = 0; k < n; ++k) {
        s = tg_gui_session_website(k);
        if (s == 0) {
            break;
        }
        tg_gui_driver_text_from_utf8(part, sizeof(part), s->domain);
        tg_gui_requester_text(domains[k], sizeof(domains[k]), part, 1);
        labels[k] = domains[k];
        tg_gui_session_when_text(s->date_active, when);
        tg_gui_window_copy(line, sizeof(line), domains[k]);
        tg_gui_window_append(line, sizeof(line), ": ");
        tg_gui_driver_text_from_utf8(part, sizeof(part), s->browser);
        tg_gui_window_append(line, sizeof(line), part);
        tg_gui_window_append(line, sizeof(line), ", ");
        tg_gui_driver_text_from_utf8(part, sizeof(part), s->platform);
        tg_gui_window_append(line, sizeof(line), part);
        if (s->region[0] != '\0') {
            tg_gui_window_append(line, sizeof(line), ", ");
            tg_gui_driver_text_from_utf8(part, sizeof(part), s->region);
            tg_gui_window_append(line, sizeof(line), part);
        }
        tg_gui_window_append(line, sizeof(line), ", ");
        tg_gui_window_append(line, sizeof(line), when);
        tg_gui_requester_text(part, sizeof(part), line, 1);
        tg_gui_window_append(body, sizeof(body), "\n");
        tg_gui_window_append(body, sizeof(body), part);
    }
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_WEBSITES);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = n > 0 ? (APTR)TG_STR(MSG_RQ_WEBSITES_BUTTONS)
                               : (APTR)TG_STR(MSG_RQ_OK);
    r = tg_gui_amiga_easyreq_args(ctx->window, &es);
    tg_gui_window_paint(state, backend);
    if (n == 0 || r == 0L) {
        return;
    }
    if (r == 1L) {
        k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_WEBSITES),
                                        TG_STR(MSG_W_WEBSITE_WHICH), labels, n,
                                        0);
        tg_gui_window_paint(state, backend);
        if (k < 0) {
            return;
        }
        rc = tg_gui_session_websites(1, k, why, sizeof(why), stdout);
    } else {
        es.es_TextFormat = (APTR)TG_STR(MSG_W_WEBSITES_ALL_Q);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_LOG_OUT_ALL_CANCEL);
        if (tg_gui_amiga_easyreq_args(ctx->window, &es) != 1L) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_session_websites(2, 0, why, sizeof(why), stdout);
    }
    if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           r == 1L ? TG_STR(MSG_ST_WEBSITE_ENDED)
                                   : TG_STR(MSG_ST_WEBSITES_ENDED));
    } else {
        tg_gui_privacy_refusal(state, rc, why);
    }
    tg_gui_window_paint(state, backend);
}

/* --- 0.9 step 9: two-step verification and the passcode --------------- */

/* The text box with its letters shown as stars: passwords, the
   passcode. 1 = ok, 0 = cancelled. The caller wipes text after use. */
static int tg_gui_window_secret_dialog(tg_gui_amiga_ctx *main_ctx,
                                       struct Window *parent,
                                       const char *title, const char *info,
                                       const char *field, const char *ok,
                                       char *text, unsigned long text_size)
{
    tg_gui_sendphoto_ui ui;
    int r;

    if (main_ctx == 0 || parent == 0 || text == 0 || text_size < 2UL) {
        return 0;
    }
    memset(&ui, 0, sizeof(ui));
    ui.main_ctx = main_ctx;
    ui.caption = text;
    ui.caption_size = text_size;
    text[0] = '\0';
    ui.caption_len = 0UL;
    ui.cursor_on = 1;
    ui.masked = 1;
    ui.name = "";
    ui.info = info != 0 ? info : "";
    ui.field = field;
    ui.btn_label[0] = ok;
    ui.btn_label[1] = TG_STR(MSG_W_CANCEL);
    ui.buttons = 2;
    r = tg_gui_window_box_dialog(&ui, main_ctx, parent, title);
    if (!r) {
        memset(text, 0, text_size);
    }
    return r;
}

#define TG_GUI_SECRET_MAX 128

/* A new password or passcode typed twice. 1 = the two match (in out),
   0 = cancelled, -1 = they differ. */
static int tg_gui_window_secret_twice(tg_gui_amiga_ctx *ctx,
                                      const char *title, const char *first,
                                      const char *again, const char *field,
                                      char *out)
{
    static char other[TG_GUI_SECRET_MAX];
    int same;

    if (!tg_gui_window_secret_dialog(ctx, ctx->window, title, first, field,
                                     TG_STR(MSG_W_OK_WORD), out,
                                     TG_GUI_SECRET_MAX) ||
        out[0] == '\0') {
        memset(out, 0, TG_GUI_SECRET_MAX);
        return 0;
    }
    if (!tg_gui_window_secret_dialog(ctx, ctx->window, title, again, field,
                                     TG_STR(MSG_W_OK_WORD), other,
                                     sizeof(other))) {
        memset(out, 0, TG_GUI_SECRET_MAX);
        return 0;
    }
    same = strcmp(out, other) == 0;
    memset(other, 0, sizeof(other));
    if (!same) {
        memset(out, 0, TG_GUI_SECRET_MAX);
        return -1;
    }
    return 1;
}

/* Password... of Security: set one, or change it, add a recovery email,
   take it away; the code mailed to a new email asked for at once. */
static void tg_gui_window_password(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                   tg_gui_backend *backend)
{
    static char current[TG_GUI_SECRET_MAX];
    static char fresh[TG_GUI_SECRET_MAX];
    static char hint[96];
    static char email[96];
    static char code[16];
    struct EasyStruct es;
    const tg_mtproto_password_more *pm = tg_gui_session_password();
    const char *done_text;
    char why[48];
    int had;
    int what; /* 1 set or change, 2 email only, 3 take away */
    int rc;
    LONG r;

    if (pm == 0) {
        return;
    }
    had = pm->has_password;
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_PASSWORD);
    if (!had) {
        es.es_TextFormat = (APTR)TG_STR(MSG_W_2FA_ASK_SET);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_SET_CANCEL);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        what = r == 1L ? 1 : 0;
    } else {
        es.es_TextFormat = (APTR)TG_STR(MSG_W_2FA_ASK_CHANGE);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_2FA_BUTTONS);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        what = r == 1L ? 1 : r == 2L ? 2 : r == 3L ? 3 : 0;
    }
    tg_gui_window_paint(state, backend);
    if (what == 0) {
        return;
    }
    if (what == 3) {
        es.es_TextFormat = (APTR)TG_STR(MSG_W_2FA_TAKE_AWAY_Q);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_TAKE_AWAY_CANCEL);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (r != 1L) {
            return;
        }
    }
    current[0] = '\0';
    fresh[0] = '\0';
    hint[0] = '\0';
    email[0] = '\0';
    if (had && !tg_gui_window_secret_dialog(
                   ctx, ctx->window, TG_STR(MSG_RQ_PASSWORD),
                   TG_STR(MSG_W_2FA_CURRENT), TG_STR(MSG_W_FIELD_PASSWORD),
                   TG_STR(MSG_W_OK_WORD), current, sizeof(current))) {
        tg_gui_window_paint(state, backend);
        return;
    }
    if (what == 1) {
        rc = tg_gui_window_secret_twice(
            ctx, TG_STR(MSG_RQ_PASSWORD), TG_STR(MSG_W_2FA_NEW),
            TG_STR(MSG_W_2FA_REPEAT), TG_STR(MSG_W_FIELD_PASSWORD), fresh);
        if (rc <= 0) {
            memset(current, 0, sizeof(current));
            if (rc < 0) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_2FA_MISMATCH));
            }
            tg_gui_window_paint(state, backend);
            return;
        }
        (void)tg_gui_window_text_dialog(
            ctx, ctx->window, TG_STR(MSG_RQ_PASSWORD),
            TG_STR(MSG_W_2FA_HINT_ASK), TG_STR(MSG_W_FIELD_HINT),
            TG_STR(MSG_W_OK_WORD), hint, sizeof(hint));
        if (!had) {
            (void)tg_gui_window_text_dialog(
                ctx, ctx->window, TG_STR(MSG_RQ_PASSWORD),
                TG_STR(MSG_W_2FA_EMAIL_ASK), TG_STR(MSG_W_FIELD_EMAIL),
                TG_STR(MSG_W_OK_WORD), email, sizeof(email));
        }
    } else if (what == 2) {
        if (!tg_gui_window_text_dialog(
                ctx, ctx->window, TG_STR(MSG_RQ_PASSWORD),
                TG_STR(MSG_W_2FA_EMAIL_ONLY), TG_STR(MSG_W_FIELD_EMAIL),
                TG_STR(MSG_W_OK_WORD), email, sizeof(email)) ||
            email[0] == '\0') {
            memset(current, 0, sizeof(current));
            tg_gui_window_paint(state, backend);
            return;
        }
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_2FA_DERIVING));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_password_change(had ? current : 0,
                                        what == 1 ? fresh : 0, hint,
                                        what == 3 ? 0 : email, why,
                                        sizeof(why), stdout);
    memset(current, 0, sizeof(current));
    memset(fresh, 0, sizeof(fresh));
    done_text = what == 3   ? TG_STR(MSG_ST_2FA_REMOVED)
                : what == 2 ? TG_STR(MSG_ST_2FA_EMAIL_SET)
                : had       ? TG_STR(MSG_ST_2FA_CHANGED)
                            : TG_STR(MSG_ST_2FA_SET);
    if (rc == 2) {
        /* done, but the new address waits for the code mailed to it */
        code[0] = '\0';
        if (tg_gui_window_text_dialog(
                ctx, ctx->window, TG_STR(MSG_RQ_PASSWORD),
                TG_STR(MSG_W_2FA_EMAIL_CODE), TG_STR(MSG_W_FIELD_CODE),
                TG_STR(MSG_W_OK_WORD), code, sizeof(code)) &&
            code[0] != '\0') {
            rc = tg_gui_session_password_confirm(code, why, sizeof(why),
                                                 stdout);
            if (rc == 1) {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_2FA_CODE_WRONG));
            } else if (rc != 0) {
                tg_gui_privacy_refusal(state, rc, why);
            } else {
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   done_text);
            }
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_2FA_EMAIL_LATER));
        }
    } else if (rc == 0) {
        tg_gui_window_copy(state->status, sizeof(state->status), done_text);
    } else if (rc == 1) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_2FA_WRONG));
    } else if (rc == 3) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_2FA_UNKNOWN));
    } else {
        tg_gui_privacy_refusal(state, rc, why);
    }
    tg_gui_window_paint(state, backend);
}

/* Passcode... of Security: set one, or change it or take it away after
   the current one is typed. */
static void tg_gui_window_passcode(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                   tg_gui_backend *backend)
{
    static char code[TG_GUI_SECRET_MAX];
    struct EasyStruct es;
    int rc;
    LONG r;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_PASSCODE);
    if (tg_gui_passcode_is_set()) {
        es.es_TextFormat = (APTR)TG_STR(MSG_W_PASSCODE_ASK_CHANGE);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_PASSCODE_BUTTONS);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (r == 0L) {
            return;
        }
        if (!tg_gui_window_secret_dialog(
                ctx, ctx->window, TG_STR(MSG_RQ_PASSCODE),
                TG_STR(MSG_W_PASSCODE_CURRENT), TG_STR(MSG_W_FIELD_PASSCODE),
                TG_STR(MSG_W_OK_WORD), code, sizeof(code))) {
            tg_gui_window_paint(state, backend);
            return;
        }
        rc = tg_gui_passcode_check(code);
        memset(code, 0, sizeof(code));
        if (!rc) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_PASSCODE_WRONG));
            tg_gui_window_paint(state, backend);
            return;
        }
        if (r == 2L) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               tg_gui_passcode_set(0) == 0
                                   ? TG_STR(MSG_ST_PASSCODE_REMOVED)
                                   : TG_STR(MSG_ST_PASSCODE_NOT_SAVED));
            tg_gui_window_paint(state, backend);
            return;
        }
    } else {
        es.es_TextFormat = (APTR)TG_STR(MSG_W_PASSCODE_ASK_SET);
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_SET_CANCEL);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (r != 1L) {
            return;
        }
    }
    rc = tg_gui_window_secret_twice(ctx, TG_STR(MSG_RQ_PASSCODE),
                                    TG_STR(MSG_W_PASSCODE_NEW),
                                    TG_STR(MSG_W_PASSCODE_REPEAT),
                                    TG_STR(MSG_W_FIELD_PASSCODE), code);
    if (rc > 0) {
        rc = tg_gui_passcode_set(code);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc == 0 ? TG_STR(MSG_ST_PASSCODE_SET)
                                   : TG_STR(MSG_ST_PASSCODE_NOT_SAVED));
    } else if (rc < 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_PASSCODE_MISMATCH));
    }
    memset(code, 0, sizeof(code));
    tg_gui_window_paint(state, backend);
}

/* Security... of the Amigram menu: the two-step password as Telegram
   has it and the passcode, with Password... and Passcode... */
static void tg_gui_window_security(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                   tg_gui_backend *backend)
{
    static char body[900];
    static char line[200];
    static char part[120];
    struct EasyStruct es;
    const tg_mtproto_password_more *pm;
    char why[48];
    LONG r;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open()) {
        return;
    }
    for (;;) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_READING_PRIVACY));
        tg_gui_window_paint(state, backend);
        (void)tg_gui_session_password_read(why, sizeof(why), stdout);
        state->status[0] = '\0';
        tg_gui_window_paint(state, backend);
        pm = tg_gui_session_password();
        if (pm == 0) {
            tg_gui_window_copy(body, sizeof(body), TG_STR(MSG_W_2FA_UNREAD));
        } else {
            tg_gui_window_copy(body, sizeof(body),
                               pm->has_password ? TG_STR(MSG_W_2FA_ON)
                                                : TG_STR(MSG_W_2FA_OFF));
            if (pm->has_password && pm->hint[0] != '\0') {
                tg_gui_driver_text_from_utf8(part, sizeof(part), pm->hint);
                tg_gui_requester_text(line, sizeof(line), part, 1);
                tg_gui_window_append(body, sizeof(body), "\n");
                tg_locale_format(part, sizeof(part), TG_STR(MSG_W_2FA_HINT_S),
                                 line);
                tg_gui_window_append(body, sizeof(body), part);
            }
            if (pm->has_password) {
                tg_gui_window_append(body, sizeof(body), "\n");
                tg_gui_window_append(body, sizeof(body),
                                     pm->has_recovery
                                         ? TG_STR(MSG_W_2FA_RECOVERY_YES)
                                         : TG_STR(MSG_W_2FA_RECOVERY_NO));
            }
            if (pm->email_pattern[0] != '\0') {
                tg_gui_driver_text_from_utf8(part, sizeof(part),
                                             pm->email_pattern);
                tg_gui_requester_text(line, sizeof(line), part, 1);
                tg_gui_window_append(body, sizeof(body), "\n");
                tg_locale_format(part, sizeof(part),
                                 TG_STR(MSG_W_2FA_EMAIL_WAITS_S), line);
                tg_gui_window_append(body, sizeof(body), part);
            }
            if (pm->pending_reset_date != 0UL) {
                tg_gui_window_append(body, sizeof(body), "\n");
                tg_gui_window_append(body, sizeof(body),
                                     TG_STR(MSG_W_2FA_RESET));
            }
        }
        tg_gui_window_append(body, sizeof(body), "\n\n");
        tg_gui_window_append(body, sizeof(body),
                             tg_gui_passcode_is_set()
                                 ? TG_STR(MSG_W_PASSCODE_ON)
                                 : TG_STR(MSG_W_PASSCODE_OFF));
        tg_gui_window_append(body, sizeof(body), "\n");
        tg_gui_window_append(body, sizeof(body), TG_STR(MSG_W_PASSCODE_NOTE));
        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_RQ_SECURITY);
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_SECURITY_BUTTONS);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (r == 1L && pm != 0) {
            tg_gui_window_password(state, ctx, backend);
        } else if (r == 2L) {
            tg_gui_window_passcode(state, ctx, backend);
        } else {
            return;
        }
    }
}

/* At start, when a passcode is set: the window stays empty until it is
   typed. 1 = unlocked, 0 = given up (the window closes). */
static int tg_gui_window_unlock(tg_gui_amiga_ctx *ctx)
{
    static char code[TG_GUI_SECRET_MAX];
    const char *info = TG_STR(MSG_W_UNLOCK_INFO);
    int right;

    for (;;) {
        if (!tg_gui_window_secret_dialog(ctx, ctx->window, "Amigram", info,
                                         TG_STR(MSG_W_FIELD_PASSCODE),
                                         TG_STR(MSG_W_UNLOCK_OPEN), code,
                                         sizeof(code))) {
            return 0;
        }
        right = tg_gui_passcode_check(code);
        memset(code, 0, sizeof(code));
        if (right) {
            return 1;
        }
        Delay(50); /* a second for each wrong try */
        info = TG_STR(MSG_W_UNLOCK_WRONG);
    }
}

/* Privacy... of the Amigram menu: every key read and shown with who it
   is for and how many exceptions, and after how long an unused account
   is deleted; Change... one of them, Blocked..., Websites... */
static void tg_gui_window_privacy(tg_gui_state *state, tg_gui_amiga_ctx *ctx,
                                  tg_gui_backend *backend)
{
    static char body[2400];
    static char line[200];
    static char value[80];
    static char ttl_labels[6][24];
    static const char *labels[TG_GUI_PRIVACY_KEYS + 1];
    static const unsigned long ttl_days[6] = { 30UL, 90UL, 180UL,
                                               365UL, 548UL, 730UL };
    struct EasyStruct es;
    const tg_mtproto_privacy *p;
    char why[48];
    long ttl;
    int k;
    int rc;
    int pick;
    int current;
    LONG r;

    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open()) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_PRIVACY));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_privacy_read(0, why, sizeof(why), stdout);
    if (rc == -1) {
        tg_gui_privacy_refusal(state, rc, why);
        tg_gui_window_paint(state, backend);
        return;
    }
    for (k = 1; k < TG_GUI_PRIVACY_KEYS; ++k) {
        (void)tg_gui_session_privacy_read(k, why, sizeof(why), stdout);
    }
    ttl = tg_gui_session_account_ttl(0UL, why, sizeof(why), stdout);
    state->status[0] = '\0';
    for (;;) {
        tg_gui_window_copy(body, sizeof(body), TG_STR(MSG_W_PRIVACY_HEAD));
        tg_gui_window_append(body, sizeof(body), "\n");
        for (k = 0; k < TG_GUI_PRIVACY_KEYS; ++k) {
            p = tg_gui_session_privacy(k);
            tg_gui_window_copy(line, sizeof(line), tg_gui_privacy_label(k));
            tg_gui_window_append(line, sizeof(line), ": ");
            tg_gui_window_append(line, sizeof(line),
                                 p != 0 ? tg_gui_privacy_value(p->base)
                                        : TG_STR(MSG_W_PV_UNREAD));
            if (p != 0) {
                /* as the apps write it: "Nobody (+8)", "Everybody (-1)" */
                int plus = p->allow_count + p->allow_chat_count;
                int minus = p->deny_count + p->deny_chat_count;

                value[0] = '\0';
                if (plus > 0 && minus > 0) {
                    tg_locale_format(value, sizeof(value),
                                     TG_STR(MSG_W_PV_EXC_D_D), minus, plus);
                } else if (plus > 0) {
                    sprintf(value, " (+%d)", plus);
                } else if (minus > 0) {
                    sprintf(value, " (-%d)", minus);
                }
                tg_gui_window_append(line, sizeof(line), value);
            }
            tg_gui_window_append(body, sizeof(body), "\n");
            tg_gui_window_append(body, sizeof(body), line);
        }
        if (ttl > 0L) {
            tg_gui_ttl_text(value, sizeof(value), ttl);
            tg_locale_format(line, sizeof(line), TG_STR(MSG_W_TTL_LINE_S),
                             value);
            tg_gui_window_append(body, sizeof(body), "\n\n");
            tg_gui_window_append(body, sizeof(body), line);
        }
        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_RQ_PRIVACY);
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_PRIVACY_BUTTONS);
        tg_gui_window_paint(state, backend);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (r == 0L) {
            return;
        }
        if (r == 2L) {
            tg_gui_window_blocked(state, ctx, backend);
            continue;
        }
        if (r == 3L) {
            tg_gui_window_websites(state, ctx, backend);
            continue;
        }
        for (k = 0; k <= TG_GUI_PRIVACY_KEYS; ++k) {
            labels[k] = tg_gui_privacy_label(k);
        }
        pick = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_PRIVACY),
                                           TG_STR(MSG_W_PRIVACY_WHICH),
                                           labels, TG_GUI_PRIVACY_KEYS + 1, 0);
        tg_gui_window_paint(state, backend);
        if (pick < 0) {
            continue;
        }
        if (pick == TG_GUI_PRIVACY_KEYS) {
            /* after how long an unused account is deleted */
            current = 0;
            for (k = 0; k < 6; ++k) {
                tg_gui_ttl_text(ttl_labels[k], sizeof(ttl_labels[k]),
                                (long)ttl_days[k]);
                labels[k] = ttl_labels[k];
                if ((unsigned long)ttl >= ttl_days[k]) {
                    current = k;
                }
            }
            k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_PRIVACY),
                                            TG_STR(MSG_W_TTL_WHICH), labels,
                                            6, current);
            tg_gui_window_paint(state, backend);
            if (k < 0 || (unsigned long)ttl == ttl_days[k]) {
                continue;
            }
            if (tg_gui_session_account_ttl(ttl_days[k], why, sizeof(why),
                                           stdout) > 0L) {
                ttl = (long)ttl_days[k];
                tg_gui_window_copy(state->status, sizeof(state->status),
                                   TG_STR(MSG_ST_PRIVACY_SAVED));
            } else {
                tg_gui_privacy_refusal(state, -2, why);
            }
            continue;
        }
        p = tg_gui_session_privacy(pick);
        if (p == 0) {
            rc = tg_gui_session_privacy_read(pick, why, sizeof(why), stdout);
            p = tg_gui_session_privacy(pick);
            if (p == 0) {
                tg_gui_privacy_refusal(state, rc, why);
                continue;
            }
        } else {
            /* fresh, and with the names of its exceptions */
            (void)tg_gui_session_privacy_read(pick, why, sizeof(why),
                                              stdout);
            p = tg_gui_session_privacy(pick);
            if (p == 0) {
                continue;
            }
        }
        if (p->partial) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_PRIVACY_TOO_MANY));
            continue;
        }
        labels[0] = TG_STR(MSG_W_PV_ALL);
        labels[1] = TG_STR(MSG_W_PV_CONTACTS);
        labels[2] = TG_STR(MSG_W_PV_NOBODY);
        tg_locale_format(line, sizeof(line), TG_STR(MSG_W_PRIVACY_WHO_S),
                         tg_gui_privacy_label(pick));
        current = p->base == TG_MTPROTO_PRIVACY_CLOSE ? 1 : p->base;
        k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_RQ_PRIVACY), line,
                                        labels, pick == 1 ? 2 : 3, current);
        tg_gui_window_paint(state, backend);
        if (k < 0) {
            continue;
        }
        if (k != p->base) {
            rc = tg_gui_session_privacy_set(pick, k, 0, why, sizeof(why),
                                            stdout);
            if (rc != 0) {
                tg_gui_privacy_refusal(state, rc, why);
                continue;
            }
            tg_locale_format(state->status, sizeof(state->status),
                             TG_STR(MSG_ST_PRIVACY_S_SAVED),
                             tg_gui_privacy_label(pick));
        }
        if (pick == 1) {
            continue; /* who finds the number: no exceptions */
        }
        tg_gui_window_privacy_exceptions(state, ctx, pick, backend);
        if (state->add_to_on) {
            return; /* the address book is up: exceptions are picked there */
        }
    }
}

/* Edit group... / Edit channel...: its name, its description or its
   picture, chosen in a requester, asked in the window's own boxes (the
   picture with the file requester), sent, and said on the status line.
   Offered only where the chat list says this account may. */
static void tg_gui_window_chat_edit(tg_gui_state *state,
                                    tg_gui_amiga_ctx *ctx, int ci,
                                    tg_gui_backend *backend)
{
    static char name[TG_GUI_CHAT_ABOUT_MAX];
    static char who[400];
    static char body[480];
    static char info[400];
    static char text[TG_GUI_CHAT_ABOUT_MAX];
    static char before[TG_GUI_CHAT_ABOUT_MAX];
    static char path[TG_NOTIFY_SOUND_MAX];
    char why[48];
    char said[sizeof(((tg_gui_state *)0)->status)];
    struct EasyStruct es;
    unsigned long index;
    int channel;
    int rc;
    LONG r;

    if (ci < 0 || ci >= state->chat_count || !state->chats[ci].is_group ||
        state->chats[ci].contact_row) {
        return;
    }
    index = state->chats[ci].index;
    rc = tg_gui_session_chat_can_edit(index, name, sizeof(name));
    if (rc > 2) {
        /* a peers file of an older version: Telegram says, once */
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_ASKING_WHETHER_YOU_MAY));
        tg_gui_window_paint(state, backend);
        r = tg_gui_session_chat_edit_check(index, stdout);
        tg_gui_window_copy(state->status, sizeof(state->status),
                           r > 0 ? ""
                           : r == 0 ? TG_STR(MSG_ST_ONLY_AN_ADMIN_MAY_CHANGE)
                                    : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        tg_gui_window_paint(state, backend);
        if (r <= 0) {
            return;
        }
        rc -= 2;
    }
    channel = rc == 2;
    if (name[0] == '\0') {
        tg_gui_window_copy(name, sizeof(name), state->chats[ci].name);
    }
    tg_gui_requester_text(who, sizeof(who), name, 1);
    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)(channel ? TG_STR(MSG_RQ_EDIT_CHANNEL)
                                 : TG_STR(MSG_RQ_EDIT_GROUP));
    es.es_TextFormat = (APTR)body;
    tg_locale_format(body, sizeof(body), TG_STR(MSG_W_CHANGE_WHAT_OF_S), who);
    es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_EDIT_GROUP_BUTTONS2);
    /* the menu is closed: the window without it under the requester */
    tg_gui_window_paint(state, backend);
    r = tg_gui_amiga_easyreq_args(ctx->window, &es);
    tg_gui_window_paint(state, backend);
    said[0] = '\0';
    if (r == 4L) {
        tg_gui_window_chat_settings(state, ctx, index, who, backend);
        return;
    }
    if (r == 5L) {
        tg_gui_window_chat_look(state, ctx, index, who, backend);
        return;
    }
    if (r == 6L) {
        tg_gui_window_invites(state, ctx, index, name, who, backend);
        return;
    }
    if (r == 1L) {
        tg_gui_window_copy(text, sizeof(text), name);
        tg_gui_window_copy(before, sizeof(before), name);
        tg_locale_format(info, sizeof(info), TG_STR(MSG_W_A_NEW_NAME_FOR_S),
                         name);
        if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                       TG_STR(MSG_W_CHAT_NAME), info,
                                       TG_STR(MSG_W_CHAT_NAME_FIELD),
                                       TG_STR(MSG_W_SAVE), text,
                                       129UL) ||
            text[0] == '\0' || strcmp(text, before) == 0) {
            tg_gui_window_paint(state, backend);
            return;
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_CHANGING_THE_NAME));
        tg_gui_window_paint(state, backend);
        rc = tg_gui_session_chat_edit(index, 1, text, why, sizeof(why),
                                      stdout);
        if (rc == 0) {
            tg_gui_window_copy(said, sizeof(said),
                               TG_STR(MSG_ST_NAME_CHANGED));
        } else {
            tg_gui_frontend_chat_refusal(said, sizeof(said), rc, why);
        }
    } else if (r == 2L) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_READING_THE_DESCRIPTION));
        tg_gui_window_paint(state, backend);
        if (tg_gui_session_chat_about(index, text, sizeof(text),
                                      stdout) != 0) {
            tg_gui_window_copy(said, sizeof(said),
                               TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        } else {
            tg_gui_window_copy(before, sizeof(before), text);
            tg_gui_window_copy(state->status, sizeof(state->status), "");
            tg_gui_window_paint(state, backend);
            if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                           TG_STR(MSG_W_DESCRIPTION),
                                           TG_STR(MSG_W_DESCRIPTION_INFO),
                                           TG_STR(MSG_W_DESCRIPTION_FIELD),
                                           TG_STR(MSG_W_SAVE), text,
                                           sizeof(text)) ||
                strcmp(text, before) == 0) {
                tg_gui_window_paint(state, backend);
                return;
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_CHANGING_THE_DESCRIPTION));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_edit(index, 2, text, why, sizeof(why),
                                          stdout);
            if (rc == 0) {
                tg_gui_window_copy(said, sizeof(said),
                                   text[0] != '\0'
                                       ? TG_STR(MSG_ST_DESCRIPTION_CHANGED)
                                       : TG_STR(MSG_ST_DESCRIPTION_TAKEN_AWAY));
            } else {
                tg_gui_frontend_chat_refusal(said, sizeof(said), rc, why);
            }
        }
    } else if (r == 3L) {
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_PICTURE_OF_S),
                         who);
        /* the first requester left es pointing at its own final copy */
        es.es_TextFormat = (APTR)body;
        es.es_GadgetFormat =
            (APTR)TG_STR(MSG_RQ_NEW_BEFORE_TAKE_AWAY_CANCEL);
        r = tg_gui_amiga_easyreq_args(ctx->window, &es);
        tg_gui_window_paint(state, backend);
        if (r == 1L) {
            tg_locale_format(info, sizeof(info),
                             TG_STR(MSG_W_A_PICTURE_FOR_S), name);
            if (!tg_gui_window_pick_file(state, ctx->window, info, path,
                                         sizeof(path))) {
                tg_gui_window_paint(state, backend);
                return;
            }
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_SENDING_THE_PICTURE));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_photo(index, path, stdout);
            if (rc == 0) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_PICTURE_CHANGED));
            } else if (rc == 2) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_PICTURE_TOO_BIG));
            } else if (rc == 3) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_COULD_NOT_READ_THAT_FILE));
            } else if (rc == 7) {
                tg_locale_format(said, sizeof(said),
                                 TG_STR(MSG_ST_NOT_A_PICTURE_S),
                                 tg_gui_session_last_transfer_error());
            } else {
                const char *e = tg_gui_session_last_transfer_error();

                tg_gui_window_copy(why, sizeof(why), e != 0 ? e : "");
                tg_gui_frontend_chat_refusal(said, sizeof(said),
                                         why[0] != '\0' ? -2 : -1, why);
            }
        } else if (r == 2L) {
            /* the newest of its pictures that is not the current one */
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_PUTTING_THE_PICTURE_BACK));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_photo_before(index, why, sizeof(why),
                                                  stdout);
            if (rc == 0) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_PICTURE_PUT_BACK));
            } else if (rc == 4) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_NO_PICTURE_BEFORE));
            } else {
                tg_gui_frontend_chat_refusal(said, sizeof(said), rc, why);
            }
        } else if (r == 3L) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_TAKING_THE_PICTURE_AWAY));
            tg_gui_window_paint(state, backend);
            rc = tg_gui_session_chat_edit(index, 3, 0, why, sizeof(why),
                                          stdout);
            if (rc == 0) {
                tg_gui_window_copy(said, sizeof(said),
                                   TG_STR(MSG_ST_PICTURE_TAKEN_AWAY));
            } else {
                tg_gui_frontend_chat_refusal(said, sizeof(said), rc, why);
            }
        }
    }
    if (said[0] != '\0') {
        tg_gui_window_copy(state->status, sizeof(state->status), said);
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

/* The sticker panel (1.0), opened by the paperclip's Sticker...: the
   favourite and recent stickers first, then each of the account's sets,
   a tab at a time, read when the tab is shown. The tab last looked at is
   the one the panel opens on next time. */
static int tg_gui_window_sticker_last_tab;

/* 1 when (x, y), in the window's inner coordinates, is over the sticker
   panel as last painted (its band included) */
static int tg_gui_window_point_in_sticker_panel(const tg_gui_state *state,
                                                const tg_gui_amiga_ctx *c,
                                                tg_gui_backend *backend,
                                                int x, int y)
{
    int sidebar_w;

    if (!state->sticker_active) {
        return 0;
    }
    sidebar_w = tg_gui_sidebar_w(c->inner_w);
    return x >= sidebar_w && y >= tg_gui_sticker_geom_y &&
           y < c->inner_h - (c->line_h + 6) -
                   tg_gui_input_layout_height(state, backend);
}

static void tg_gui_window_sticker_load(tg_gui_state *state,
                                       tg_gui_backend *backend, int tab)
{
    static char utf8[TG_GUI_NAME_MAX * 2];
    unsigned long total = 0UL;
    int n;
    int k;

    state->sticker_tab = tab;
    state->sticker_pictures = 0;
    state->sticker_count = 0;
    state->sticker_total = 0UL;
    state->sticker_sel = 0;
    state->sticker_keyed = 0;
    state->sticker_top = 0;
    if (tab == 0) {
        tg_gui_window_copy(state->sticker_title, sizeof(state->sticker_title),
                           TG_STR(MSG_G_STICKERS_RECENT));
    } else {
        tg_gui_session_sticker_set_title(tab - 1, utf8, sizeof(utf8));
        tg_gui_driver_text_from_utf8(state->sticker_title,
                                     sizeof(state->sticker_title), utf8);
    }
    tg_gui_window_copy(state->sticker_note, sizeof(state->sticker_note),
                       TG_STR(MSG_ST_READING_STICKERS));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_sticker_page(tab, &total, stdout);
    if (n <= 0) {
        tg_gui_window_copy(state->sticker_note, sizeof(state->sticker_note),
                           n == -2  ? TG_STR(MSG_ST_LIST_TOO_BIG)
                           : n < 0  ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                           : tab == 0 ? TG_STR(MSG_ST_NO_STICKERS)
                                      : TG_STR(MSG_G_STICKERS_NONE));
        return;
    }
    if (n > TG_GUI_STICKER_CELLS_MAX) {
        n = TG_GUI_STICKER_CELLS_MAX;
    }
    state->sticker_pictures = 0;
    memset(tg_gui_stk_asked_at, 0, sizeof(tg_gui_stk_asked_at));
    for (k = 0; k < n; ++k) {
        unsigned long sw;
        unsigned long sh;

        tg_gui_session_sticker_alt(k, utf8, sizeof(utf8));
        tg_gui_sticker_set_label(state, k, utf8);
        state->sticker_id_hi[k] = 0UL;
        state->sticker_id_lo[k] = 0UL;
        if (tg_gui_session_sticker_still(k, &state->sticker_id_hi[k],
                                         &state->sticker_id_lo[k], &sw,
                                         &sh)) {
            state->sticker_pictures = 1;
        }
    }
    tg_gui_stk_waiting = state->sticker_pictures;
    state->sticker_count = n;
    state->sticker_total = total;
    state->sticker_note[0] = '\0';
}

static void tg_gui_window_sticker_open(tg_gui_state *state,
                                       tg_gui_backend *backend)
{
    int sets;

    if (!tg_gui_session_is_open() ||
        tg_gui_session_current_peer_index() == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
        return;
    }
    tg_gui_sticker_open(state);
    state->search_active = 0;
    state->msg_search_active = 0;
    state->in_sel_active = 0;
    state->sticker_tabs = 1;
    state->sticker_count = 0;
    state->sticker_title[0] = '\0';
    tg_gui_window_copy(state->sticker_note, sizeof(state->sticker_note),
                       TG_STR(MSG_ST_READING_STICKERS));
    tg_gui_window_paint(state, backend);
    sets = tg_gui_session_sticker_sets(stdout);
    state->sticker_tabs = 1 + (sets > 0 ? sets : 0);
    if (tg_gui_window_sticker_last_tab >= state->sticker_tabs) {
        tg_gui_window_sticker_last_tab = 0;
    }
    tg_gui_window_sticker_load(state, backend,
                               tg_gui_window_sticker_last_tab);
}

/* the previous (-1) or the next (1) tab, round the ends */
static void tg_gui_window_sticker_tab(tg_gui_state *state,
                                      tg_gui_backend *backend, int delta)
{
    int tabs = state->sticker_tabs > 0 ? state->sticker_tabs : 1;

    if (tabs < 2) {
        return;
    }
    tg_gui_window_sticker_last_tab =
        ((state->sticker_tab + delta) % tabs + tabs) % tabs;
    tg_gui_window_sticker_load(state, backend,
                               tg_gui_window_sticker_last_tab);
}

/* The sticker in cell k goes to the open chat and the panel goes away so
   the chat shows it. 1 = sent. */
static int tg_gui_window_sticker_send(tg_gui_state *state,
                                      tg_gui_backend *backend, int k)
{
    char why[48];
    char line[96];
    int rc;

    if (k < 0 || k >= state->sticker_count) {
        return 0;
    }
    rc = tg_gui_session_sticker_send(k, why, sizeof(why), stdout);
    if (tg_gui_session_sticker_page_reread() && rc != 0) {
        /* the tab was read again under the panel (an expired file
           reference) and not sent: its cells read anew, so the next
           click sends the sticker it shows */
        tg_gui_window_sticker_load(state, backend, state->sticker_tab);
    }
    if (rc == 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
        return 0;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       rc != 0 ? TG_STR(MSG_ST_COULD_NOT_SEND_IT)
                               : TG_STR(MSG_ST_STICKER_SENT));
    if (rc == 0) {
        tg_gui_sticker_close(state);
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

/* 0.9 step 12, Dice...: a throw Telegram makes in the open chat (dice,
   darts, basketball, football, bowling, slot machine), chosen from a
   list. 1 = sent. */
static int tg_gui_window_dice(tg_gui_state *state, tg_gui_amiga_ctx *ctx)
{
    static const char *const emo[6] = {
        "\xf0\x9f\x8e\xb2", "\xf0\x9f\x8e\xaf", "\xf0\x9f\x8f\x80",
        "\xe2\x9a\xbd", "\xf0\x9f\x8e\xb3", "\xf0\x9f\x8e\xb0"};
    const char *labels[6];
    char why[48];
    char line[96];
    int k;
    int rc;

    if (!tg_gui_session_is_open() ||
        tg_gui_session_current_peer_index() == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
        return 0;
    }
    labels[0] = TG_STR(MSG_W_DICE_DICE);
    labels[1] = TG_STR(MSG_W_DICE_DARTS);
    labels[2] = TG_STR(MSG_W_DICE_BASKET);
    labels[3] = TG_STR(MSG_W_DICE_FOOTBALL);
    labels[4] = TG_STR(MSG_W_DICE_BOWLING);
    labels[5] = TG_STR(MSG_W_DICE_SLOT);
    k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_W_DICE_TITLE),
                                    TG_STR(MSG_W_DICE_INFO), labels, 6, 0);
    if (k < 0 || k >= 6) {
        return 0;
    }
    rc = tg_gui_session_send_dice(emo[k], why, sizeof(why), stdout);
    if (rc == 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc != 0 ? TG_STR(MSG_ST_COULD_NOT_SEND_IT)
                                   : TG_STR(MSG_ST_THROWN));
    }
    return rc == 0;
}

/* 0.9 step 12, Contact...: a person's card (the name, then the number with
   its country code) to the open chat. 1 = sent. */
static int tg_gui_window_send_contact(tg_gui_state *state,
                                      tg_gui_amiga_ctx *ctx)
{
    static char name[TG_GUI_INPUT_NAME_MAX * 2 + 2];
    static char phone[24];
    char first[TG_GUI_INPUT_NAME_MAX + 1];
    char why[48];
    char line[96];
    const char *last;
    char *sp;
    int digits = 0;
    int k;
    int rc;

    if (!tg_gui_session_is_open() ||
        tg_gui_session_current_peer_index() == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
        return 0;
    }
    if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                   TG_STR(MSG_W_SEND_A_CONTACT),
                                   TG_STR(MSG_W_CONTACT_NAME_PROMPT),
                                   TG_STR(MSG_W_NAME), TG_STR(MSG_W_OK_WORD),
                                   name, sizeof(name)) ||
        name[0] == '\0') {
        return 0;
    }
    if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                   TG_STR(MSG_W_SEND_A_CONTACT),
                                   TG_STR(MSG_W_CONTACT_PHONE_PROMPT),
                                   TG_STR(MSG_W_NUMBER), TG_STR(MSG_G_SEND),
                                   phone, sizeof(phone)) ||
        phone[0] == '\0') {
        return 0;
    }
    /* "+39 333 1234567": a plus first, then digits; spaces are dropped */
    for (k = 0, sp = phone; phone[k] != '\0'; ++k) {
        if (phone[k] >= '0' && phone[k] <= '9') {
            *sp++ = phone[k];
            ++digits;
        } else if (phone[k] == '+' && sp == phone) {
            *sp++ = '+';
        } else if (phone[k] != ' ' && phone[k] != '-') {
            digits = -100;
        }
    }
    *sp = '\0';
    if (digits < 5) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_WRITE_A_PHONE));
        return 0;
    }
    /* the first word is the first name, the rest the last name */
    sp = name;
    while (*sp == ' ') {
        ++sp;
    }
    for (k = 0; sp[k] != '\0' && sp[k] != ' ' && k < TG_GUI_INPUT_NAME_MAX;
         ++k) {
        first[k] = sp[k];
    }
    first[k] = '\0';
    last = sp + k;
    while (*last == ' ') {
        ++last;
    }
    if (first[0] == '\0' || strlen(last) > TG_GUI_INPUT_NAME_MAX) {
        return 0;
    }
    rc = tg_gui_session_send_contact(phone, first, last, why, sizeof(why),
                                     stdout);
    if (rc == 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           rc != 0 ? TG_STR(MSG_ST_COULD_NOT_SEND_IT)
                                   : TG_STR(MSG_ST_CONTACT_SENT));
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
    if (tg_gui_session_update_by_packages()) {
        /* the catalogs are the package's files too */
        tg_gui_amiga_easyreq(win, TG_STR(MSG_RQ_LANGUAGE),
                             TG_STR(MSG_UPDATE_PKGMANAGER_LINE));
        tg_gui_window_paint(state, backend);
        return;
    }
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
    /* 1.0: a match outside the folder on show: All chats, then open it */
    if (tg_gui_session_show_all_chats()) {
        for (i = 0; i < state->chat_count; ++i) {
            if (state->chats[i].index == want) {
                tg_gui_session_show_all_chats_done(1);
                tg_gui_window_open_selection(state, i, backend);
                return;
            }
        }
        tg_gui_session_show_all_chats_done(0); /* the folder back */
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
                   chats only, or none: the rest of the Archive is read at
                   once and listed under them, as "More archived chats..."
                   does. The few are not painted while it is read: they
                   flashed by for a second before the long list came. */
                tg_gui_window_archive_extend(state, backend, 0);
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

/* 1.0 step 5: a community's chats in the sidebar (slot1 = its slot + 1),
   or the chats again (0). The open chat stays open. */
static void tg_gui_window_show_community(tg_gui_state *state,
                                         tg_gui_backend *backend, int slot1)
{
    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        state->forward_pick_active) {
        return;
    }
    state->search_active = 0;
    state->msg_search_active = 0;
    state->msg_search_global = 0;
    state->search_query[0] = '\0';
    state->search_caret = 0;
    state->in_search = 0;
    state->in_filter = 0;
    state->nav_chat = -1;
    state->chat_scroll = 0;
    tg_gui_session_set_community_view(slot1);
    tg_gui_window_copy(state->status, sizeof(state->status),
                       slot1 > 0 ? TG_STR(MSG_ST_COMMUNITY_ESC_GOES_BACK)
                                 : TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
    state->chat_scroll_to_sel = 1;
    tg_gui_window_paint(state, backend);
}

/* A row of a community's list that is no chat of the list: asked whether
   to join it (or read it, where Telegram lets members read it without
   joining), then opened. how: -1 ask, 0 read, 1 join. */
static void tg_gui_window_community_peer(tg_gui_state *state, int sel,
                                         tg_gui_backend *backend, int how)
{
    const tg_gui_amiga_ctx *actx =
        (const tg_gui_amiga_ctx *)backend->context;
    char text[160];
    char why[48];
    unsigned long idx;
    int can_join = 0;
    int can_view = 0;
    int rc;

    if (sel < 0 || sel >= state->chat_count) {
        return;
    }
    idx = state->chats[sel].index;
    if (!tg_gui_session_community_peer_info(idx, &can_join, &can_view)) {
        return;
    }
    if (how < 0 && can_join) {
        struct EasyStruct es;
        LONG pick;

        es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)TG_STR(MSG_RQ_COMMUNITY);
        tg_locale_format(text, sizeof(text), TG_STR(MSG_RQ_NOT_IN_CHAT_S),
                         state->chats[sel].name);
        es.es_TextFormat = (APTR)text;
        es.es_GadgetFormat = can_view ? (APTR)TG_STR(MSG_RQ_JOIN_READ_CANCEL)
                                      : (APTR)TG_STR(MSG_RQ_JOIN_CANCEL);
        pick = tg_gui_amiga_easyreq_cancel_args(
            actx != 0 ? actx->window : 0, &es);
        if (pick == 1L) {
            how = 1;
        } else if (pick == 2L && can_view) {
            how = 0;
        } else {
            tg_gui_window_paint(state, backend);
            return;
        }
    } else if (how < 0) {
        how = 0;
    }
    if (how == 0 && !can_view) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COMMUNITY_CHAT_CLOSED));
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CONNECTING));
    tg_gui_window_paint(state, backend);
    tg_gui_chat_touched = 1;
    state->message_count = 0;
    state->msg_gen++;
    rc = tg_gui_session_community_peer_open(idx, how, why, sizeof(why),
                                            stdout);
    if (rc == 1) {
        tg_locale_format(text, sizeof(text),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                         why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
        tg_gui_window_copy(state->status, sizeof(state->status), text);
    } else if (rc != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COMMUNITY_ESC_GOES_BACK));
    }
    tg_gui_window_paint(state, backend);
}

/* A community's row, Show chats apart; a chat of a community shown apart,
   Gather in <community>: asked of Telegram, other devices follow. */
static void tg_gui_window_community_collapse(tg_gui_state *state,
                                             tg_gui_backend *backend,
                                             int slot, int on)
{
    char text[96];
    char why[48];
    int rc;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CONNECTING));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_community_set_collapsed(slot, on, why, sizeof(why),
                                                stdout);
    if (rc == 1) {
        tg_locale_format(text, sizeof(text),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                         why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
        tg_gui_window_copy(state->status, sizeof(state->status), text);
    } else if (rc != 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_LIVE_F1_F10_CHATS_AMIGA));
    }
    state->chat_scroll_to_sel = 1;
    tg_gui_window_paint(state, backend);
}

/* 1.0 step 5, a community's admins: the status line after a change, done
   (done formatted with a and b), refused or not reached. */
static void tg_gui_window_community_said(tg_gui_state *state, int rc,
                                         const char *why, const char *done,
                                         const char *a, const char *b)
{
    char text[160];

    if (rc == 1 && strstr(why, "NOT_MODIFIED") != 0) {
        /* already so, or not for this chat (the one the community was
           made around stays shown) */
        tg_gui_window_copy(text, sizeof(text),
                           TG_STR(MSG_ST_NOTHING_CHANGED));
    } else if (rc == 1) {
        tg_locale_format(text, sizeof(text),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                         why[0] != '\0' ? why : TG_STR(MSG_ST_NO_REASON_GIVEN));
    } else if (rc != 0) {
        tg_gui_window_copy(text, sizeof(text),
                           TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    } else {
        tg_locale_format(text, sizeof(text), done, a, b);
    }
    tg_gui_window_copy(state->status, sizeof(state->status), text);
}

/* A requester over the window, its title Community: the button picked
   (1 the first, 0 the last), as EasyRequest numbers them. */
static LONG tg_gui_window_community_ask(tg_gui_backend *backend,
                                        const char *body,
                                        const char *buttons)
{
    const tg_gui_amiga_ctx *actx =
        (const tg_gui_amiga_ctx *)backend->context;
    struct EasyStruct es;

    es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
    es.es_Flags = 0UL;
    es.es_Title = (APTR)TG_STR(MSG_RQ_COMMUNITY);
    es.es_TextFormat = (APTR)body;
    es.es_GadgetFormat = (APTR)buttons;
    return tg_gui_amiga_easyreq_cancel_args(actx != 0 ? actx->window : 0,
                                            &es);
}

/* A chat of the community on show: shown to every member or hidden from
   them (it = TG_GUI_CTX_COMMUNITY_SHOWN), or out of the community, asked
   first (TG_GUI_CTX_COMMUNITY_REMOVE). */
static void tg_gui_window_community_link(tg_gui_state *state, int ci,
                                         tg_gui_backend *backend, int it)
{
    static char who[200];
    static char where[200];
    static char body[480];
    char name[sizeof(((tg_gui_chat *)0)->name)];
    char why[48];
    const char *done;
    int now;
    int how;
    int rc;

    if (ci < 0 || ci >= state->chat_count) {
        return;
    }
    now = tg_gui_session_community_link_state(!state->chats[ci].is_group,
                                              state->chats[ci].peer_id_hi,
                                              state->chats[ci].peer_id_lo);
    if (now == 0) {
        return;
    }
    tg_gui_window_copy(name, sizeof(name), state->chats[ci].name);
    tg_gui_window_paint(state, backend); /* the menu gone */
    if (it == TG_GUI_CTX_COMMUNITY_REMOVE) {
        tg_gui_requester_text(who, sizeof(who), name, 1);
        tg_gui_requester_text(where, sizeof(where), state->community_title,
                              1);
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_TAKE_S_OUT_OF_S),
                         who, where);
        if (tg_gui_window_community_ask(backend, body,
                                        TG_STR(MSG_RQ_REMOVE_CANCEL)) !=
            1L) {
            tg_gui_window_paint(state, backend);
            return;
        }
        how = TG_GUI_COMMUNITY_REMOVE;
        done = TG_STR(MSG_ST_S_OUT_OF_COMMUNITY);
    } else if (now == 1) {
        how = TG_GUI_COMMUNITY_HIDE;
        done = TG_STR(MSG_ST_S_HIDDEN_FROM_COMMUNITY);
    } else {
        how = TG_GUI_COMMUNITY_SHOW;
        done = TG_STR(MSG_ST_S_SHOWN_IN_COMMUNITY);
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CONNECTING));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_community_link(
        !state->chats[ci].is_group, state->chats[ci].peer_id_hi,
        state->chats[ci].peer_id_lo, how, why, sizeof(why), stdout);
    tg_gui_window_community_said(state, rc, why, done, name, "");
    tg_gui_window_paint(state, backend);
}

/* A community's title for a requester's button: no bar, no percent. */
static void tg_gui_window_community_button(char *out, unsigned long size,
                                           int slot)
{
    unsigned long i;

    tg_gui_driver_text_from_utf8(out, size,
                                 tg_gui_session_community_title(slot));
    for (i = 0UL; out[i] != '\0'; ++i) {
        if (out[i] == '|' || out[i] == '%') {
            out[i] = ' ';
        }
    }
}

/* A group or channel this account runs, into a community it runs: the
   one there is, or the one picked when there are more. */
static void tg_gui_window_community_add(tg_gui_state *state, int ci,
                                        tg_gui_backend *backend)
{
    static char who[200];
    static char body[480];
    static char buttons[4 * 66 + 48];
    char name[sizeof(((tg_gui_chat *)0)->name)];
    char title[64];
    char why[48];
    int slots[4];
    int count = 0;
    int more = 0;
    int slot;
    int k;
    int rc;

    if (ci < 0 || ci >= state->chat_count) {
        return;
    }
    slot = tg_gui_session_community_add_target(state->chats[ci].index,
                                               &more) - 1;
    if (slot < 0) {
        return;
    }
    tg_gui_window_copy(name, sizeof(name), state->chats[ci].name);
    tg_gui_window_paint(state, backend);
    if (more > 1) {
        LONG pick;

        buttons[0] = '\0';
        for (k = 0; k < tg_gui_session_community_count() && count < 4;
             ++k) {
            if (!tg_gui_session_community_manageable(k)) {
                continue;
            }
            tg_gui_window_community_button(title, sizeof(title), k);
            strcat(buttons, title);
            strcat(buttons, "|");
            slots[count++] = k;
        }
        tg_gui_window_copy(buttons + strlen(buttons),
                           sizeof(buttons) - strlen(buttons),
                           TG_STR(MSG_W_CANCEL));
        tg_gui_requester_text(who, sizeof(who), name, 1);
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_ADD_S_TO_WHICH),
                         who);
        pick = tg_gui_window_community_ask(backend, body, buttons);
        if (pick < 1L || pick > (LONG)count) {
            tg_gui_window_paint(state, backend);
            return;
        }
        slot = slots[pick - 1L];
    }
    tg_gui_driver_text_from_utf8(title, sizeof(title),
                                 tg_gui_session_community_title(slot));
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CONNECTING));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_community_add(slot, state->chats[ci].index, why,
                                      sizeof(why), stdout);
    tg_gui_window_community_said(state, rc, why, TG_STR(MSG_ST_S_IN_S_NOW),
                                 name, title);
    tg_gui_window_paint(state, backend);
}

/* The chats asking to join the community on show, one requester each:
   let in, turn down, let every one in, or leave them for later. */
static void tg_gui_window_community_requests(tg_gui_state *state,
                                             tg_gui_backend *backend)
{
    static char who[200];
    static char where[200];
    static char body[480];
    char name[TG_MTPROTO_COMMUNITY_TITLE_MAX];
    char why[48];
    int n;
    int k;
    int rc = 0;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CONNECTING));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_community_requests_load(why, sizeof(why), stdout);
    if (n < 0) {
        tg_gui_window_community_said(state, why[0] != '\0' ? 1 : 2, why,
                                     "", "", "");
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_requester_text(where, sizeof(where), state->community_title, 1);
    for (k = 0; k < n; ++k) {
        LONG pick;

        tg_gui_driver_text_from_utf8(
            name, sizeof(name), tg_gui_session_community_request_title(k));
        tg_gui_requester_text(who, sizeof(who), name, 1);
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_S_ASKS_TO_JOIN_S),
                         who, where);
        pick = tg_gui_window_community_ask(
            backend, body, TG_STR(MSG_RQ_LET_IN_TURN_DOWN_ALL_LATER));
        if (pick < 1L || pick > 3L) {
            break; /* later */
        }
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_CONNECTING));
        tg_gui_window_paint(state, backend);
        rc = tg_gui_session_community_request_answer(
            pick == 3L ? -1 : k, pick == 2L, why, sizeof(why), stdout);
        if (rc != 0 || pick == 3L) {
            break;
        }
    }
    if (rc != 0) {
        tg_gui_window_community_said(state, rc, why, "", "", "");
    } else if (tg_gui_session_community_requests_pending() == 0UL) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_NO_REQUESTS_TO_JOIN));
    } else {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_COMMUNITY_ESC_GOES_BACK));
    }
    tg_gui_window_paint(state, backend);
}

/* A member of a listed group whose community this account runs: kept out
   of every chat of the community (asked first), or let back. */
static void tg_gui_window_community_ban(tg_gui_state *state, int ci,
                                        tg_gui_backend *backend)
{
    static char who[200];
    static char where[200];
    static char body[480];
    char name[sizeof(((tg_gui_chat *)0)->name)];
    char title[64];
    char why[48];
    int slot = tg_gui_session_member_community();
    int unban = state->ctx_community_ban == 2;
    int rc;

    if (ci < 0 || ci >= state->chat_count || slot <= 0 ||
        state->ctx_community_ban == 0) {
        return;
    }
    tg_gui_window_copy(name, sizeof(name), state->chats[ci].name);
    tg_gui_driver_text_from_utf8(title, sizeof(title),
                                 tg_gui_session_community_title(slot - 1));
    tg_gui_window_paint(state, backend);
    if (!unban) {
        tg_gui_requester_text(who, sizeof(who), name, 1);
        tg_gui_requester_text(where, sizeof(where), title, 1);
        tg_locale_format(body, sizeof(body),
                         TG_STR(MSG_W_KEEP_S_OUT_OF_COMMUNITY_S), who, where);
        if (tg_gui_window_community_ask(backend, body,
                                        TG_STR(MSG_RQ_BAN_CANCEL)) != 1L) {
            tg_gui_window_paint(state, backend);
            return;
        }
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_CHANGING_THE_RIGHTS));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_member_community_ban(ci, unban, why, sizeof(why),
                                             stdout);
    tg_gui_window_community_said(state, rc, why,
                                 unban ? TG_STR(MSG_ST_S_MAY_COME_BACK)
                                       : TG_STR(MSG_ST_S_OUT_OF_EVERY_CHAT),
                                 name, "");
    if (rc == 0) {
        tg_gui_window_members_load(state, backend); /* as it is now */
    }
    tg_gui_window_paint(state, backend);
}

/* A group or channel this account runs, in no community: a community made
   around it, after its name (the chat's own to begin with). */
static void tg_gui_window_community_create(tg_gui_state *state,
                                           tg_gui_amiga_ctx *ctx, int ci,
                                           tg_gui_backend *backend)
{
    static char name[128];
    char why[48];
    int rc;

    if (ci < 0 || ci >= state->chat_count ||
        !tg_gui_session_community_create_target(state->chats[ci].index)) {
        return;
    }
    tg_gui_window_copy(name, sizeof(name), state->chats[ci].name);
    tg_gui_window_paint(state, backend);
    if (!tg_gui_window_text_dialog(ctx, ctx->window,
                                   TG_STR(MSG_W_NEW_COMMUNITY),
                                   TG_STR(MSG_W_NEW_COMMUNITY_INFO),
                                   TG_STR(MSG_W_NAME_FIELD),
                                   TG_STR(MSG_W_CREATE), name,
                                   sizeof(name)) ||
        name[0] == '\0') {
        tg_gui_window_paint(state, backend);
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_MAKING_THE_COMMUNITY));
    tg_gui_window_paint(state, backend);
    rc = tg_gui_session_community_create(state->chats[ci].index, name, why,
                                         sizeof(why), stdout);
    tg_gui_window_community_said(state, rc, why,
                                 TG_STR(MSG_ST_COMMUNITY_S_MADE), name, "");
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

/* 1.0 step 8: "More archived chats..." in the Archive view: the rest of
   the Archive read from Telegram and listed under the chats the list
   holds, as rows of the same view (paint_first = 0: the window goes on
   showing what it shows until the list is read). */
static void tg_gui_window_archive_extend(tg_gui_state *state,
                                         tg_gui_backend *backend,
                                         int paint_first)
{
    char line[TG_GUI_NAME_MAX];
    int n;

    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_READING_THE_ARCHIVE));
    if (paint_first) {
        tg_gui_window_paint(state, backend);
    }
    n = tg_gui_session_archive_extend(stdout);
    if (n <= 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n < 0 ? TG_STR(MSG_ST_COULD_NOT_READ_THE_ARCHIVE)
                                 : TG_STR(MSG_ST_NO_MORE_ARCHIVED_CHATS));
        tg_gui_window_paint(state, backend);
        return;
    }
    state->nav_chat = -1;
    state->chat_scroll_to_sel = 1;
    tg_locale_format(line, sizeof(line),
                     n == 1 ? TG_STR(MSG_ST_ARCHIVE_EXTENDED_1)
                            : TG_STR(MSG_ST_ARCHIVE_EXTENDED),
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

/* 0.9 step 12: the open chat's photos, videos, files, links, voice
   messages, music or GIFs (chosen from a list), or its pinned messages
   (kind 7), as the hits of a search: the rows say who and when, a click
   shows the chat around the message, ESC brings the chats back. */
/* 0.9 step 12: a bot's "/" button. Its commands, as the bot lists them,
   offered as a choice; the one picked goes to the bot at once, as Telegram
   sends them, and the composer keeps what was being written. */
static void tg_gui_window_bot_menu(tg_gui_state *state,
                                   tg_gui_amiga_ctx *ctx,
                                   tg_gui_backend *backend)
{
    static char rows[TG_MTPROTO_BOT_COMMANDS_MAX][80];
    static char utf8[160];
    static char draft[sizeof(state->input)];
    const char *labels[TG_MTPROTO_BOT_COMMANDS_MAX];
    int draft_caret;
    int n;
    int k;

    if (!tg_gui_session_is_open() || !state->open_chat_valid ||
        !state->bot_menu) {
        return;
    }
    tg_gui_window_copy(state->status, sizeof(state->status),
                       TG_STR(MSG_ST_ASKING_TELEGRAM));
    tg_gui_window_paint(state, backend);
    n = tg_gui_session_bot_commands(state->open_chat.index, stdout);
    if (n <= 0) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n == 0 ? TG_STR(MSG_ST_BOT_NO_COMMANDS)
                                  : TG_STR(MSG_W_NO_ANSWER_FROM_TELEGRAM));
        tg_gui_window_paint(state, backend);
        return;
    }
    for (k = 0; k < n && k < TG_MTPROTO_BOT_COMMANDS_MAX; ++k) {
        sprintf(utf8, "/%.32s  %.100s", tg_gui_session_bot_command(k, 0),
                tg_gui_session_bot_command(k, 1));
        tg_gui_driver_text_from_utf8(rows[k], sizeof(rows[k]), utf8);
        labels[k] = rows[k];
    }
    state->status[0] = '\0';
    k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_W_BOT_MENU_TITLE),
                                    TG_STR(MSG_W_BOT_MENU_INFO), labels, n,
                                    -1);
    if (k < 0 || k >= n) {
        tg_gui_window_paint(state, backend);
        return;
    }
    /* the draft stands aside while the command goes */
    memcpy(draft, state->input, sizeof(draft));
    draft_caret = state->input_caret;
    sprintf(utf8, "/%.32s", tg_gui_session_bot_command(k, 0));
    tg_gui_driver_text_from_utf8(state->input, sizeof(state->input), utf8);
    state->input_caret = (int)strlen(state->input);
    if (tg_gui_window_send_input(state, 0) == 0) {
        tg_gui_window_sent_status(state);
    }
    memcpy(state->input, draft, sizeof(draft));
    state->input_caret = draft_caret;
    tg_gui_window_paint(state, backend);
}

static void tg_gui_window_media_search(tg_gui_state *state,
                                       tg_gui_amiga_ctx *ctx,
                                       tg_gui_backend *backend, int kind)
{
    static const int kinds[7] = {1, 2, 3, 4, 5, 6, 8};
    static char origins[16][48];
    const char *labels[16];
    const char *name;
    char line[64];
    int origin = 0;
    int n;

    if (kind == 9) {
        /* the calls are the account's, not the open chat's */
        if (!tg_gui_session_is_open()) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_NOT_CONNECTED_NO_SEARCH_YET));
            tg_gui_window_paint(state, backend);
            return;
        }
        if (state->in_search || state->in_filter) {
            state->in_search = 0;
            state->in_filter = 0;
            tg_gui_session_refresh_chats();
        }
    } else if (!tg_gui_session_is_open() || state->selected_chat < 0 ||
        state->in_search) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
        tg_gui_window_paint(state, backend);
        return;
    } else if (kind == 10 && (state->selected_chat >= state->chat_count ||
                              state->chats[state->selected_chat].index !=
                                  TG_GUI_SAVED_PEER_INDEX)) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_ONLY_IN_SAVED));
        tg_gui_window_paint(state, backend);
        return;
    }
    labels[0] = TG_STR(MSG_W_KIND_PHOTOS);
    labels[1] = TG_STR(MSG_W_KIND_VIDEOS);
    labels[2] = TG_STR(MSG_W_KIND_FILES);
    labels[3] = TG_STR(MSG_W_KIND_LINKS);
    labels[4] = TG_STR(MSG_W_KIND_VOICE);
    labels[5] = TG_STR(MSG_W_KIND_MUSIC);
    labels[6] = TG_STR(MSG_W_KIND_GIFS);
    if (kind == 7) {
        name = TG_STR(MSG_W_MENU_PINNED_LIST);
    } else if (kind == 9) {
        name = TG_STR(MSG_W_MENU_CALLS);
    } else if (kind == 10) {
        /* Saved Messages by origin: the chats Telegram names, newest first */
        char why[96];
        int count;
        int k;

        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_SEARCHING_THIS_CHAT));
        tg_gui_window_paint(state, backend);
        count = tg_gui_session_saved_origins_read(why, sizeof(why), stdout);
        if (count <= 0) {
            tg_gui_window_copy(
                state->status, sizeof(state->status),
                count == 0 ? TG_STR(MSG_ST_NOTHING_SAVED_FROM)
                : count == -2 && why[0] != '\0'
                    ? why
                    : TG_STR(MSG_ST_SEARCH_FAILED_NETWORK));
            tg_gui_window_paint(state, backend);
            return;
        }
        for (k = 0; k < count && k < 16; ++k) {
            tg_gui_driver_text_from_utf8(origins[k], sizeof(origins[k]),
                                         tg_gui_session_saved_origin_name(k));
            if (origins[k][0] == '\0') {
                tg_gui_window_copy(origins[k], sizeof(origins[k]), "?");
            }
            labels[k] = origins[k];
        }
        state->status[0] = '\0';
        origin = tg_gui_window_choice_dialog(
            ctx, TG_STR(MSG_W_SAVED_FROM_TITLE),
            TG_STR(MSG_W_SAVED_FROM_INFO), labels, k, -1);
        if (origin < 0 || origin >= k) {
            tg_gui_window_paint(state, backend);
            return;
        }
        name = labels[origin];
    } else {
        int k = tg_gui_window_choice_dialog(ctx, TG_STR(MSG_W_MEDIA_TITLE),
                                            TG_STR(MSG_W_MEDIA_INFO), labels,
                                            7, -1);

        if (k < 0 || k >= 7) {
            tg_gui_window_paint(state, backend);
            return;
        }
        kind = kinds[k];
        name = labels[k];
    }
    state->composing = 0;
    tg_gui_window_copy(state->status, sizeof(state->status),
                       kind == 9 ? TG_STR(MSG_ST_SEARCHING_ALL_CHATS)
                                 : TG_STR(MSG_ST_SEARCHING_THIS_CHAT));
    tg_gui_window_paint(state, backend);
    n = kind == 9    ? tg_gui_session_search_calls(stdout)
        : kind == 10 ? tg_gui_session_search_saved_from(origin, stdout)
                     : tg_gui_session_search_messages_kind(kind, stdout);
    if (n > 0) {
        /* the rows are hits: the search box shows what they are, and ESC
           ends them as it ends a search; a call opens as a hit across
           chats does */
        state->msg_search_active = 1;
        state->msg_search_global = kind == 9 ? 1 : 0;
        state->search_active = 1;
        tg_gui_window_copy(state->search_query, sizeof(state->search_query),
                           name);
        state->search_caret = (int)strlen(state->search_query);
        state->in_search = 1;
        state->selected_chat = 0;
        state->nav_chat = -1;
        state->chat_scroll = 0;
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_LISTING_S), name);
        tg_gui_window_copy(state->status, sizeof(state->status), line);
    } else {
        state->in_search = 0;
        tg_gui_session_refresh_chats();
        state->nav_chat = -1;
        state->chat_scroll_to_sel = 1;
        tg_gui_window_copy(state->status, sizeof(state->status),
                           n < 0 ? TG_STR(MSG_ST_SEARCH_FAILED_NETWORK)
                           : kind == 9 ? TG_STR(MSG_ST_NO_CALLS)
                                       : TG_STR(MSG_ST_NONE_OF_THOSE));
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

/* For tg_net_set_break_check(): a Workbench reset warning, a click on the
   close gadget, or ESC during a transfer, is waiting in our queues. On a
   dead link a network wait used to keep them waiting for minutes. Only
   looks, under Forbid() since the senders append to the same lists: the
   main loop takes the messages. */
/* Set while tg_gui_window_poll_session runs. Its looks (new messages, the
   online status, read marks, mutes, the update notice) can all wait for a
   later turn, so there the user's own input may cut a quiet wait short. */
static int tg_gui_background_net = 0;

/* Seconds without a byte from the network before a key, a click or a drop
   cuts a background look short. A link that answers, however slowly, keeps
   sending something within this; a dead one held the window 50 s and more
   at every look (Sam460, 0.8). */
#define TG_GUI_INPUT_BREAK_QUIET 5UL

/* 1 when the network has delivered nothing for TG_GUI_INPUT_BREAK_QUIET
   seconds of one wait. Called at every break check of a background look:
   the network waits ask about once a second, so a gap of more than a few
   seconds between calls means a new wait, counted from now. */
static int tg_gui_window_link_quiet(void)
{
    static unsigned long rx_seen = 0UL;
    static time_t since = (time_t)0;
    static time_t last_call = (time_t)0;
    unsigned long rx = tg_gui_session_rx_bytes();
    time_t now = time(0);
    int fresh;

    if (now == (time_t)-1) {
        return 0;
    }
    fresh = rx != rx_seen || last_call == (time_t)0 || now < last_call ||
            (unsigned long)(now - last_call) > TG_GUI_INPUT_BREAK_QUIET;
    if (fresh) {
        rx_seen = rx;
        since = now;
    }
    last_call = now;
    return now >= since &&
           (unsigned long)(now - since) >= TG_GUI_INPUT_BREAK_QUIET;
}

/* A message that is the user doing something: a key going down (not a
   qualifier on its own), a button pressed, a gadget, a menu pick. */
static int tg_gui_window_user_input(const struct IntuiMessage *m)
{
    switch (m->Class) {
    case IDCMP_VANILLAKEY:
    case IDCMP_GADGETDOWN:
    case IDCMP_GADGETUP:
    case IDCMP_MENUPICK:
        return 1;
    case IDCMP_RAWKEY:
        return (m->Code & IECODE_UP_PREFIX) == 0U &&
               (m->Code < 0x60U || m->Code > 0x67U);
    case IDCMP_MOUSEBUTTONS:
        return m->Code == SELECTDOWN || m->Code == MENUDOWN ||
               m->Code == MIDDLEDOWN;
    default:
        return 0;
    }
}

static int tg_gui_window_break_check(void)
{
    struct Node *n;
    int found = 0;
    int transfer = tg_gui_session_transfer_busy() != 0;
    /* Outside a transfer, any input ends a background look on a quiet
       link; a transfer stops only on ESC or the close gadget. */
    int input = tg_gui_background_net && !transfer &&
                tg_gui_window_link_quiet();

    if (input && (SetSignal(0L, 0L) & tg_platform_gui_drop_sigmask()) != 0UL) {
        return 1; /* an icon dropped on the window waits */
    }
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
            /* ESC cancels a transfer: on a dead link the part and its
               retries waited minutes before the main loop read it, and the
               window looked frozen (OS4 field report, 0.8). */
            if (transfer &&
                ((struct IntuiMessage *)n)->Class == IDCMP_VANILLAKEY &&
                ((struct IntuiMessage *)n)->Code == 27U) {
                found = 1;
                break;
            }
            if (input && tg_gui_window_user_input((struct IntuiMessage *)n)) {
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

/* 0.9 step 12: Amigram starting again after an update. The one that
   installed it holds a public port of this name until its very end (an
   atexit handler, after the session's files are written), starts the new
   one through a little script in data/ (the stack the program needs, its
   drawer, the program with --after-update) and quits; the new one waits
   for the port to go before it reads anything. Never two Amigrams on one
   session at once. */
#define TG_GUI_RESTART_PORT "Amigram restart"
#define TG_GUI_RESTART_SCRIPT "data/telegram-restart.txt"
static struct MsgPort *tg_gui_restart_port = 0;

static void tg_gui_restart_port_release(void)
{
    if (tg_gui_restart_port != 0) {
        RemPort(tg_gui_restart_port);
        DeleteMsgPort(tg_gui_restart_port);
        tg_gui_restart_port = 0;
    }
}

static int tg_gui_restart_port_present(void)
{
    struct MsgPort *port;

    Forbid();
    port = FindPort((CONST_STRPTR)TG_GUI_RESTART_PORT);
    Permit();
    return port != 0;
}

/* 1 = the new Amigram is on its way; it waits for this one to end. */
static int tg_gui_window_restart_launch(void)
{
    static int registered = 0;
    char dir[256];
    char cmd[320];
    const char *sep;
    BPTR lock;
    BPTR nil_in;
    BPTR nil_out;
    FILE *f;
    LONG rc;
    int ok;

    lock = Lock((CONST_STRPTR)"", ACCESS_READ);
    if (lock == 0) {
        return 0;
    }
    ok = NameFromLock(lock, (STRPTR)dir, (LONG)sizeof(dir)) != 0;
    UnLock(lock);
    if (!ok || strchr(dir, '"') != 0 || strlen(dir) > 200U) {
        return 0;
    }
    sep = dir[0] != '\0' && dir[strlen(dir) - 1U] == ':' ? "" : "/";
    f = fopen(TG_GUI_RESTART_SCRIPT, "w");
    if (f == 0) {
        return 0;
    }
    fprintf(f, "Stack %lu\nCD \"%s\"\n\"%s%sAmigram\" --after-update "
               "--gui-live data/telegram-peers.txt\n",
            (unsigned long)TG_PLATFORM_SAFE_STACK_SIZE, dir, dir, sep);
    ok = !ferror(f);
    ok = (fclose(f) == 0) && ok;
    if (!ok) {
        return 0;
    }
    if (tg_gui_restart_port == 0) {
        tg_gui_restart_port = CreateMsgPort();
        if (tg_gui_restart_port == 0) {
            return 0;
        }
        tg_gui_restart_port->mp_Node.ln_Name = (char *)TG_GUI_RESTART_PORT;
        tg_gui_restart_port->mp_Node.ln_Pri = 0;
        AddPort(tg_gui_restart_port);
        if (!registered) {
            registered = 1;
            (void)atexit(tg_gui_restart_port_release);
        }
    }
    sprintf(cmd, "Execute \"%s%s%s\"", dir, sep, TG_GUI_RESTART_SCRIPT);
    nil_in = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    nil_out = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    rc = -1;
    if (nil_in != 0 && nil_out != 0) {
        /* asynchronous: the system closes the handles when it ends */
        rc = SystemTags((STRPTR)cmd, SYS_Input, TG_GUI_TAG(nil_in),
                        SYS_Output, TG_GUI_TAG(nil_out), SYS_Asynch,
                        TG_GUI_TAG(TRUE), NP_StackSize, TG_GUI_TAG(65536L),
                        TAG_DONE);
    }
    if (rc == -1) {
        if (nil_in != 0) {
            Close(nil_in);
        }
        if (nil_out != 0) {
            Close(nil_out);
        }
        tg_gui_restart_port_release();
        tg_gui_log("update: the new Amigram did not start");
        return 0;
    }
    tg_gui_log("update: the new Amigram started, waiting for this one");
    return 1;
}

int tg_gui_window_after_update_wait(void)
{
    struct EasyStruct es;
    int ticks = 0;

    for (;;) {
        LONG pick = 2L;

        while (tg_gui_restart_port_present() && ticks < 60) {
            Delay(25L); /* half a second, at most 30 s at a time */
            ++ticks;
        }
        if (!tg_gui_restart_port_present()) {
            return 1;
        }
        tg_gui_log("update: the Amigram before has not ended yet");
        if (tg_gui_amiga_open_core_libs()) {
            es.es_StructSize = (ULONG)sizeof(struct EasyStruct);
            es.es_Flags = 0UL;
            es.es_Title = (APTR)TG_STR(MSG_UPDATE_TITLE);
            es.es_TextFormat = (APTR)TG_STR(MSG_RQ_RESTART_STILL_OPEN);
            es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_RESTART_WAIT_QUIT);
            pick = EasyRequestArgs(0, &es, 0, 0);
            tg_gui_amiga_close_core_libs();
        }
        if (pick != 1L) {
            return 0;
        }
        ticks = 0;
    }
}

/* The update (tg_update.h): Amigram <newer> is offered; Update fetches the
   signed manifest and this platform's program from the update channel and
   puts it in place of this one, kept as Amigram.old. Offered once when the
   notice names the version, and from About while it holds. With ask 0
   ("Install updates by themselves") the question is skipped: the same
   signed install, then the same "Restart|Later" (0.9 step 12: Restart
   starts the new one, which waits for this one to end). 1 = quit now. */
static int tg_gui_window_update_offer(struct Window *win, tg_gui_state *state,
                                      tg_gui_backend *backend, int ask)
{
    static char text[700];
    struct EasyStruct es;
    const char *newer = tg_gui_session_update_newer();
    char emsg[96];
    LONG pick;
    int rc;

    if (newer[0] != '\0' && ask && tg_gui_session_update_by_packages() &&
        state->mode == TG_GUI_MODE_CHAT) {
        /* 1.0: PkgManager installed it, PkgManager updates it */
        tg_gui_window_format3(text, sizeof(text),
                              TG_STR(MSG_UPDATE_PKGMANAGER),
                              MSG_UPDATE_PKGMANAGER_STR, newer, TG_VERSION,
                              "");
        tg_gui_amiga_easyreq(win, TG_STR(MSG_UPDATE_TITLE), text);
        return 0;
    }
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
    tg_gui_window_format3(text, sizeof(text),
                          TG_STR(MSG_UPDATE_RESTART_TEXT),
                          MSG_UPDATE_RESTART_TEXT_STR, newer, "", "");
    es.es_TextFormat = (APTR)text;
    es.es_GadgetFormat = (APTR)TG_STR(MSG_UPDATE_RESTART_BUTTONS);
    pick = tg_gui_amiga_easyreq_cancel_args(win, &es);
    tg_gui_window_format3(text, sizeof(text),
                          TG_STR(MSG_UPDATE_INSTALLED_STATUS),
                          MSG_UPDATE_INSTALLED_STATUS_STR, newer, "", "");
    tg_gui_window_copy(state->status, sizeof(state->status), text);
    if (pick != 1L) {
        return 0;
    }
    if (!tg_gui_window_restart_launch()) {
        tg_gui_window_copy(state->status, sizeof(state->status),
                           TG_STR(MSG_ST_UPDATE_RESTART_FAILED));
        return 0;
    }
    return 1;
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
    int xfer_retrying;
    int link_ok;

    if (now == (time_t)-1) {
        return;
    }
    tg_gui_background_net = 1;
    /* A transfer trying a part again is on a link that just failed, and it
       tries the link itself: a look of our own there waited another 50 s
       with the window deaf (OS4 field report, 0.8). */
    xfer_retrying = tg_gui_session_transfer_busy() &&
                    tg_gui_session_transfer_retrying();
    /* After a tick that lost the link, only the ticks try it again (spaced
       out by their backoff): every other look waited its own timeout on the
       dead link, one after another (Sam460, 0.8). They catch up once a tick
       finds the link. */
    link_ok = !xfer_retrying && tg_gui_session_link_failures() == 0UL;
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
    if (link_ok && tg_gui_session_pinned_step(stdout)) {
        tg_gui_window_session_changed(session_dirty, header_dirty);
    }
    /* Which chats are muted, for their marks in the list: learnt a chat at
       a time while nothing else is going on, and not under an open menu. */
    TG_GUI_PHASE("poll: mutes");
    if (link_ok && !state->composing && !state->ctx_visible &&
        !state->settings_open && tg_gui_session_mutes_step(stdout)) {
        *session_dirty = 1;
    }
    /* A chat in front of the user is read, on Telegram too: the window is
       the active one, the chat shows its newest messages, and the user has
       opened a chat or touched the open one since the program started (the
       chat it opens by itself at start is not read behind the user's
       back). */
    TG_GUI_PHASE("poll: read");
    if (link_ok && tg_gui_chat_touched && !state->notify_away &&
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
    if (link_ok && state->update_can && state->update_check &&
        !state->composing &&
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
    if (link_ok && state->typing_send && state->composing &&
        state->mode == TG_GUI_MODE_CHAT && state->input[0] != '\0' &&
        !tg_gui_session_transfer_busy()) {
        TG_GUI_PHASE("poll: typing");
        (void)tg_gui_session_typing_step(stdout);
    }
    if (!xfer_retrying &&
        (state->composing || tg_gui_session_transfer_busy()) &&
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
    if (!xfer_retrying &&
        (unsigned long)(now - *last_session_poll) >= eff &&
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
    tg_gui_background_net = 0;
    TG_GUI_PHASE("poll: done");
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

/* The ARexx script news runs (event -1), or the one of TG_GUI_AREXX_START
   and on, or none. With one chosen, the line asks which. */
static void tg_gui_window_choose_script(tg_gui_state *state,
                                        struct Window *window, int event)
{
    char *script = event < 0 ? state->arexx_news : state->arexx_event[event];
    const char *title = event < 0 ? TG_STR(MSG_RQ_SCRIPT_FOR_NEW_MESSAGES)
                                  : TG_STR(MSG_RQ_AREXX_SCRIPT);
    LONG pick = 1;

    if (script[0] != '\0') {
        struct EasyStruct es;
        char text[2 * TG_NOTIFY_SOUND_MAX + 32];
        char shown[2 * TG_NOTIFY_SOUND_MAX];

        tg_gui_requester_text(shown, sizeof(shown), script, 2);
        tg_locale_format(text, sizeof(text),
                         event < 0 ? TG_STR(MSG_W_NEW_MESSAGES_RUN_S)
                                   : TG_STR(MSG_W_SCRIPT_CHOSEN_S),
                         shown);
        es.es_StructSize = (ULONG)sizeof(es);
        es.es_Flags = 0UL;
        es.es_Title = (APTR)title;
        es.es_TextFormat = (APTR)text;
        es.es_GadgetFormat = (APTR)TG_STR(MSG_RQ_CHOOSE_ANOTHER_NONE_CANCEL);
        pick = tg_gui_amiga_easyreq_args(window, &es);
    }
    if (pick == 2) {
        script[0] = '\0';
    } else if (pick != 1 ||
               !tg_gui_window_pick_file(state, window, title, script,
                                        TG_NOTIFY_SOUND_MAX)) {
        return;
    }
    (void)mkdir("data", 0777);
    tg_gui_window_copy(
        state->status, sizeof(state->status),
        tg_gui_player_save(event < 0 ? TG_GUI_AREXX_NEWS_FILE
                                     : tg_gui_arexx_event_file(event),
                           script) != 0
            ? TG_STR(MSG_ST_COULD_NOT_SAVE_THE_SCRIPT)
        : script[0] != '\0'
            ? (event < 0 ? TG_STR(MSG_ST_NEW_MESSAGES_RUN_THAT_SCRIPT)
                         : TG_STR(MSG_ST_THAT_SCRIPT_WILL_RUN))
            : (event < 0 ? TG_STR(MSG_ST_NO_SCRIPT_FOR_NEW_MESSAGES)
                         : TG_STR(MSG_ST_NO_SCRIPT_WILL_RUN)));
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
    case TG_GUI_SET_AREXX_START: return (APTR)TG_MENU_AREXX_START;
    case TG_GUI_SET_AREXX_QUIT: return (APTR)TG_MENU_AREXX_QUIT;
    case TG_GUI_SET_AREXX_ONLINE: return (APTR)TG_MENU_AREXX_ONLINE;
    case TG_GUI_SET_AREXX_OFFLINE: return (APTR)TG_MENU_AREXX_OFFLINE;
    case TG_GUI_SET_LANGUAGE: return (APTR)TG_MENU_LANGUAGE;
    case TG_GUI_SET_SKIN:
        return (APTR)(dir < 0 ? TG_MENU_SKIN_PREV : TG_MENU_SKIN_NEXT);
    case TG_GUI_SET_FONT: return (APTR)TG_MENU_FONT;
    case TG_GUI_SET_BACKDROP: return (APTR)TG_MENU_BACKDROP;
    case TG_GUI_SET_KEYS: return (APTR)TG_MENU_KEYS;
    case TG_GUI_SET_CYR_FONT: return (APTR)TG_MENU_CYR_FONT;
    case TG_GUI_SET_PUBSCREEN:
        return (APTR)(dir < 0 ? TG_MENU_PUBSCREEN_PREV
                              : TG_MENU_PUBSCREEN_NEXT);
    case TG_GUI_SET_CYR_KEYS:
        /* Read as each key comes: the letters 0xC0-0xFF of the keymap
           become Cyrillic pairs, Amiga-1251's letters there. */
        state->cyr_keys = !state->cyr_keys;
        (void)mkdir("data", 0777);
        (void)tg_gui_emoji_preferences_save(TG_GUI_CYR_KEYS_FILE,
                                            state->cyr_keys);
        return 0;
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
    struct TextFont *user_font = 0; /* 0.9 step 11: the font chosen */
    APTR vi;
    struct Menu *menu;
    unsigned long mem_before;
    unsigned long mem_after;
    unsigned long footprint;
    int i;
    int done;
    int locked_out;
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
            tg_gui_own_screen_hold_pens(own_scr);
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
    } else {
        /* 1.0: a visitor on the public screen chosen in the settings (a
           Directory Opus or IBrowse screen, say); when it is not open the
           default one, as before */
        tg_gui_pref_line(TG_GUI_PUBSCREEN_FILE, state->pub_screen,
                         sizeof(state->pub_screen));
        if (state->pub_screen[0] != '\0') {
            tags[i].ti_Tag = WA_PubScreenName;
            tags[i++].ti_Data = TG_GUI_TAG(state->pub_screen);
            tags[i].ti_Tag = WA_PubScreenFallBack;
            tags[i++].ti_Data = TRUE;
        }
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
        tg_gui_own_screen_release_pens(own_scr);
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
    (void)tg_gui_skin_load(state); /* 0.9 step 11: skin and font */
    if (state->font_name[0] != '\0' && state->font_size > 0) {
        user_font = tg_gui_window_open_font(state->font_name,
                                            state->font_size);
        if (user_font != 0) {
            SetFont(ctx.rport, user_font);
        } else {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_FONT_NOT_OPENED));
        }
    }
    /* 1.0: the second font, for Cyrillic, at the size of the first */
    if (tg_gui_cyr_font != 0) {
        CloseFont(tg_gui_cyr_font);
        tg_gui_cyr_font = 0;
    }
    if (state->cyr_font_name[0] != '\0') {
        tg_gui_cyr_font = tg_gui_window_open_font(
            state->cyr_font_name,
            ctx.rport->Font != 0 ? (int)ctx.rport->Font->tf_YSize : 8);
        if (tg_gui_cyr_font == 0) {
            tg_gui_window_copy(state->status, sizeof(state->status),
                               TG_STR(MSG_ST_FONT_NOT_OPENED));
        }
    }
    tg_gui_cyr_pairs = tg_gui_cyr_font != 0;
    font = ctx.rport->Font;
    ctx.line_h = tg_gui_font_line_height(state,
                                         font != 0 ? (int)font->tf_YSize : 8);
    ctx.bitmap_text_compat = tg_gui_amiga_afa_text_compat();
    if (ctx.bitmap_text_compat) {
        tg_gui_log("window: AfA bitmap-text compatibility active");
    }
    cmap = ctx.window->WScreen->ViewPort.ColorMap;
    tg_gui_draw_arm_colors(&ctx, state, cmap);
    tg_gui_amiga_measure_geometry(&ctx);
    tg_gui_amiga_buffer_alloc(&ctx); /* off-screen double-buffer (flicker-free) */
    tg_gui_backdrop_load(state, &ctx); /* 0.9 step 11: the chat's picture */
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
            {
                tg_gui_keymap keymap;

                tg_gui_window_load_keys(&keymap);
                state->menu_keys = tg_gui_window_apply_keys(&keymap);
            }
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
    tg_gui_draw_backend_init(&backend, &ctx);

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
    tg_gui_frontend_fresh_state(state);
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
    /* 0.9 step 9: a passcode is asked for before anything else; given up,
       the window closes (the chats were not read in: tg_app.c) */
    locked_out = 0;
    if (tg_gui_startup_task != 0 && tg_gui_passcode_is_set()) {
        static char was[sizeof(state->status)];

        /* nothing said about the connection until it may start */
        memcpy(was, state->status, sizeof(was));
        state->status[0] = '\0';
        tg_gui_window_paint(state, &backend);
        if (!tg_gui_window_unlock(&ctx)) {
            locked_out = 1;
            tg_gui_startup_task = 0;
        }
        memcpy(state->status, was, sizeof(was));
        tg_gui_window_paint(state, &backend);
    }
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
    done = locked_out ? 1 : 0;
    if (tg_gui_start_iconified && !locked_out) {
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
            wait_mask |= tg_voice_sigmask(); /* a voice block was heard */
            wait_mask |= tg_stream_sigmask(); /* the player took a piece */
            /* 0.0.8 1b: while a transfer is active the loop must not sleep --
               each turn drains events, then pumps ONE chunk/part below. The
               network RPC inside the step paces the loop, so this is not a
               busy spin. */
            if (!tg_gui_session_transfer_busy() && !tg_voice_wants_cpu()) {
                TG_GUI_PHASE("wait");
                wake_signals = Wait(wait_mask);
                TG_GUI_PHASE("woke");
                tg_voice_woke((unsigned long)wake_signals);
            }
            /* INTUITICKS stop when a window is inactive. The existing VBLANK
               heartbeat must schedule photo work too, not only message polls. */
            if (timer_ok &&
                (wake_signals & (1UL << timer_port->mp_SigBit)) != 0UL) {
                photo_tick = 1;
            }
        }
        if (state->voice_playing_id != 0UL) {
            tg_gui_window_voice_step(state, &backend);
        }
        tg_stream_pump();
        TG_GUI_PHASE("arexx");
        tg_gui_rexx_event_turn(state);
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
                /* the item that has the key now (Settings > Menu keys);
                   a key no item has is swallowed, never typed */
                {
                    int mi;

                    for (mi = 0; mi < TG_GUI_NEWMENU_COUNT; ++mi) {
                        if (tg_gui_menu_item_id(&tg_gui_newmenu[mi]) != 0L &&
                            tg_gui_newmenu[mi].nm_CommKey != 0 &&
                            (UWORD)(unsigned char)
                                    tg_gui_newmenu[mi].nm_CommKey[0] == k) {
                            key_menu_action = tg_gui_newmenu[mi].nm_UserData;
                            break;
                        }
                    }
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
                        tg_gui_frontend_ui ui;

                        tg_gui_window_front_ui(&ui, &backend);
                        tg_gui_frontend_delete_picked(state, &ui);
                        tg_gui_window_paint(state, &backend);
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
            } else if (msg_class == IDCMP_VANILLAKEY && msg_code == 9 &&
                       (msg_qual & IEQUALIFIER_CONTROL) != 0 &&
                       !state->search_active && tg_gui_session_is_open() &&
                       state->chat_count > 1) {
                /* 0.9 step 12: Ctrl+Tab opens the next chat of the list,
                   Ctrl+Shift+Tab the one before, round at the ends, as in
                   the official clients. */
                int n = state->chat_count;
                int at = state->selected_chat;

                if ((msg_qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) !=
                    0) {
                    at = at <= 0 ? n - 1 : at - 1;
                } else {
                    at = at < 0 || at + 1 >= n ? 0 : at + 1;
                }
                tg_gui_window_open_selection(state, at, &backend);
            } else if (msg_class == IDCMP_VANILLAKEY && msg_code == 0x13 &&
                       (msg_qual & IEQUALIFIER_CONTROL) != 0 &&
                       !state->search_active && tg_gui_session_is_open()) {
                /* 0.9 step 12: Ctrl+S puts the text being written aside
                   and brings it back, in this chat or another one: the
                   two are swapped. One text is kept, until quitting. */
                static char aside[TG_GUI_INPUT_MAX];
                static char swap[TG_GUI_INPUT_MAX];
                int had_input = state->input[0] != '\0';
                int had_aside = aside[0] != '\0';

                if (!had_input && !had_aside) {
                    tg_gui_window_copy(state->status, sizeof(state->status),
                                       TG_STR(MSG_ST_NOTHING_PUT_ASIDE));
                } else {
                    tg_gui_window_copy(swap, sizeof(swap), state->input);
                    tg_gui_window_copy(state->input, sizeof(state->input),
                                       aside);
                    tg_gui_window_copy(aside, sizeof(aside), swap);
                    state->input_caret = (int)strlen(state->input);
                    state->in_sel_active = 0;
                    tg_gui_window_mention_refresh(state);
                    if (state->input[0] != '\0') {
                        state->composing = 1;
                        state->cursor_on = 1;
                        caret_ticks = 0;
                    }
                    tg_gui_window_copy(
                        state->status, sizeof(state->status),
                        had_input && had_aside ? TG_STR(MSG_ST_TEXTS_SWAPPED)
                        : had_input            ? TG_STR(MSG_ST_TEXT_PUT_ASIDE)
                                               : TG_STR(MSG_ST_TEXT_BACK));
                }
                tg_gui_window_paint(state, &backend);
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
                if (state->sticker_active &&
                    (msg_code == 27 || msg_code == 9 ||
                     ((msg_code == 13 || msg_code == 10) &&
                      state->sticker_keyed))) {
                    /* The sticker panel owns ESC (it closes), TAB (the
                       next set, Shift the previous) and, once the arrows
                       have shown the highlight, ENTER (that sticker goes);
                       without a highlight ENTER sends the text as usual. */
                    if (msg_code == 27) {
                        tg_gui_sticker_close(state);
                    } else if (msg_code == 9) {
                        tg_gui_window_sticker_tab(
                            state, &backend,
                            (msg_qual & (IEQUALIFIER_LSHIFT |
                                         IEQUALIFIER_RSHIFT)) != 0 ? -1 : 1);
                    } else if (tg_gui_window_sticker_send(
                                   state, &backend, state->sticker_sel)) {
                        session_dirty = 1;
                    }
                    tg_gui_window_paint(state, &backend);
                    continue;
                }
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
                            if (!tg_gui_frontend_save_edit(state)) {
                                tg_gui_window_paint(state, &backend);
                                continue;
                            }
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
                    {
                        /* 1.0: with Cyrillic typing on, a letter of the
                           keymap's 0xC0-0xFF is Amiga-1251's: a pair, or
                           the byte of the text's own set when it has it */
                        char pair[2];
                        unsigned long cp =
                            state->cyr_keys && tg_gui_cyr_font != 0 &&
                                    msg_code >= 0xC0
                                ? tg_charset_to_unicode_in(
                                      TG_CHARSET_AMIGA1251,
                                      (unsigned char)msg_code)
                                : 0UL;
                        int own = cp != 0UL ? tg_charset_from_unicode(cp) : -1;

                        if (own >= 0xA0) {
                            msg_code = (UWORD)own;
                        } else if (cp != 0UL && tg_gui_cyr_encode(cp, pair)) {
                            if (n + 2UL < (unsigned long)sizeof(state->input)) {
                                memmove(&state->input[c + 2UL],
                                        &state->input[c], n - c + 1UL);
                                state->input[c] = pair[0];
                                state->input[c + 1UL] = pair[1];
                                state->input_caret = (int)(c + 2UL);
                                tg_gui_window_mention_refresh(state);
                                tg_gui_window_paint_composer_edit(
                                    state, &backend, old_input_h,
                                    old_mention_active);
                            }
                            n = (unsigned long)sizeof(state->input);
                        }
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
                } else if (msg_code == 27 && state->community_view) {
                    /* ...and from a community's chats */
                    tg_gui_window_show_community(state, &backend, 0);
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
                       state->mode == TG_GUI_MODE_CHAT &&
                       state->sticker_active &&
                       tg_gui_window_point_in_sticker_panel(
                           state, &ctx, &backend, (int)mouse_x - ctx.origin_x,
                           (int)mouse_y - ctx.origin_y)) {
                /* The wheel over the sticker panel scrolls its rows. */
                tg_gui_sticker_scroll(state, msg_code == 0x7A ? -1 : 1);
                tg_gui_window_paint(state, &backend);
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
                } else if (state->sticker_active &&
                           (msg_code == 0x4C || msg_code == 0x4D ||
                            msg_code == 0x4E || msg_code == 0x4F)) {
                    /* The sticker panel walks its grid with the arrows. */
                    tg_gui_sticker_move(state,
                                        msg_code == 0x4F ? -1 : msg_code == 0x4E ? 1 : 0,
                                        msg_code == 0x4C ? -1 : msg_code == 0x4D ? 1 : 0);
                    tg_gui_window_paint(state, &backend);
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
                            if (tg_gui_window_about(&ctx, ctx.window) &&
                                tg_gui_window_update_offer(ctx.window, state,
                                                           &backend, 1)) {
                                done = 1;
                            }
                        } else if (ud == (APTR)TG_MENU_SUPPORT) {
                            tg_gui_window_support(state, ctx.window);
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_HELP) {
                            tg_gui_window_help(ctx.window);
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
                        } else if (ud == (APTR)TG_MENU_PASTE &&
                                   !state->search_active &&
                                   tg_gui_session_is_open() &&
                                   state->mode == TG_GUI_MODE_CHAT &&
                                   tg_gui_clip_has_picture()) {
                            tg_gui_window_paste_picture(state, ctx.window,
                                                        &backend);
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
                            unsigned long left = tg_gui_clip_text_left();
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
                                if (p < got || left > 0UL) {
                                    /* The composer took what it could hold,
                                       and so did the buffer the clipboard
                                       was read into. Saying so beats
                                       dropping the rest in silence, which
                                       read as a broken paste (issue #14).
                                       Sized for two 64-bit counts. */
                                    char cut[80];

                                    tg_locale_format(cut, sizeof(cut), TG_STR(MSG_ST_PASTED_LU_OF_LU_CHARACTERS),
                                            (unsigned long)p,
                                            (unsigned long)(got + left));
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
                            tg_gui_window_choose_script(state, ctx.window,
                                                        -1);
                            tg_gui_window_paint(state, &backend);
                        } else if (ud == (APTR)TG_MENU_AREXX_START ||
                                   ud == (APTR)TG_MENU_AREXX_QUIT ||
                                   ud == (APTR)TG_MENU_AREXX_ONLINE ||
                                   ud == (APTR)TG_MENU_AREXX_OFFLINE) {
                            tg_gui_window_choose_script(
                                state, ctx.window,
                                ud == (APTR)TG_MENU_AREXX_START
                                    ? TG_GUI_AREXX_START
                                : ud == (APTR)TG_MENU_AREXX_QUIT
                                    ? TG_GUI_AREXX_QUIT
                                : ud == (APTR)TG_MENU_AREXX_ONLINE
                                    ? TG_GUI_AREXX_ONLINE
                                    : TG_GUI_AREXX_OFFLINE);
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
                        } else if (ud == (APTR)TG_MENU_PUBSCREEN_NEXT ||
                                   ud == (APTR)TG_MENU_PUBSCREEN_PREV) {
                            /* 1.0: the window moves to the next public
                               screen, or back to the default one */
                            if (tg_gui_pubscreen_step(
                                    state, ud == (APTR)TG_MENU_PUBSCREEN_PREV
                                               ? -1 : 1)) {
                                done = 3;
                            }
                        } else if (ud == (APTR)TG_MENU_SKIN_NEXT ||
                                   ud == (APTR)TG_MENU_SKIN_PREV) {
                            /* 0.9 step 11: the window opens again in the
                               next skin, its pens obtained anew */
                            if (tg_gui_skin_step(
                                    state,
                                    ud == (APTR)TG_MENU_SKIN_PREV ? -1 : 1)) {
                                done = 3;
                            }
                        } else if (ud == (APTR)TG_MENU_GO_TO_DATE) {
                            int cy;
                            int cm;
                            int cd;

                            if (!tg_gui_session_is_open() ||
                                tg_gui_session_current_peer_index() == 0UL) {
                                tg_gui_window_copy(
                                    state->status, sizeof(state->status),
                                    TG_STR(MSG_ST_OPEN_A_CHAT_FIRST));
                                tg_gui_window_paint(state, &backend);
                            } else if (tg_gui_window_calendar(
                                           &ctx, ctx.window, state->today,
                                           &cy, &cm, &cd)) {
                                if (state->msg_search_active ||
                                    state->in_search) {
                                    tg_gui_window_end_msg_search(state);
                                }
                                tg_gui_window_go_to_date(
                                    state, &backend, cy, cm, cd,
                                    &older_exhausted, &older_cooldown);
                            } else {
                                tg_gui_window_paint(state, &backend);
                            }
                        } else if (ud == (APTR)TG_MENU_MEDIA ||
                                   ud == (APTR)TG_MENU_PINNED_LIST ||
                                   ud == (APTR)TG_MENU_CALLS ||
                                   ud == (APTR)TG_MENU_SAVED_FROM) {
                            tg_gui_window_media_search(
                                state, &ctx, &backend,
                                ud == (APTR)TG_MENU_PINNED_LIST ? 7
                                : ud == (APTR)TG_MENU_CALLS     ? 9
                                : ud == (APTR)TG_MENU_SAVED_FROM ? 10
                                                                : 0);
                        } else if (ud == (APTR)TG_MENU_BACKDROP) {
                            if (tg_gui_window_pick_backdrop(state,
                                                            ctx.window)) {
                                done = 3; /* opens again with it */
                            } else {
                                tg_gui_window_paint(state, &backend);
                            }
                        } else if (ud == (APTR)TG_MENU_KEYS) {
                            if (tg_gui_window_pick_keys(state, &ctx, &backend)) {
                                done = 3; /* the strip is made again */
                            } else {
                                tg_gui_window_paint(state, &backend);
                            }
                        } else if (ud == (APTR)TG_MENU_FONT) {
                            if (tg_gui_window_pick_font(state, ctx.window)) {
                                done = 3; /* opens again in that font */
                            } else {
                                tg_gui_window_paint(state, &backend);
                            }
                        } else if (ud == (APTR)TG_MENU_CYR_FONT) {
                            if (tg_gui_window_pick_cyr_font(state,
                                                            ctx.window)) {
                                done = 3; /* opens again with it */
                            } else {
                                tg_gui_window_paint(state, &backend);
                            }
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
                            state->add_to_on = 0;
                            tg_gui_window_contacts(state, &backend);
                        } else if (ud == (APTR)TG_MENU_NEW_GROUP ||
                                   ud == (APTR)TG_MENU_NEW_CHANNEL) {
                            tg_gui_window_new_chat(
                                state, &ctx, &backend,
                                ud == (APTR)TG_MENU_NEW_CHANNEL);
                        } else if (ud == (APTR)TG_MENU_PRIVACY) {
                            tg_gui_window_privacy(state, &ctx, &backend);
                        } else if (ud == (APTR)TG_MENU_SECURITY) {
                            tg_gui_window_security(state, &ctx, &backend);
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
                    tg_gui_frontend_ui login_ui;

                    tg_gui_window_front_ui(&login_ui, &backend);
                    tg_gui_frontend_login_qr_poll(state, &login_ui);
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
                            TG_GUI_ARCHIVE_MORE_INDEX &&
                        /* an archived chat past the list: a click opens
                           it, and then its menu is the usual one */
                        !TG_GUI_IS_ARCHIVE_EXTRA_ROW(
                            state->chats[hit].index)) {
                        tg_gui_notify_override value;
                        const tg_gui_chat *chat = &state->chats[hit];

                        /* a community's row, or one of its chats the list
                           does not hold: no chat of the list, only its own
                           items, nothing to ask about it */
                        int notchat = TG_GUI_IS_NOT_A_CHAT_ROW(chat->index);

                        state->ctx_community = 0;
                        state->ctx_community_link = 0;
                        state->ctx_community_add = 0;
                        state->ctx_community_ban = 0;
                        state->ctx_community_create = 0;
                        /* a community's admins: its chats on show shown or
                           hidden and out; the chats asking to join it */
                        if (state->community_view && !chat->contact_row &&
                            !TG_GUI_IS_COMMUNITY_ROW(chat->index)) {
                            state->ctx_community_link =
                                tg_gui_session_community_link_state(
                                    !chat->is_group, chat->peer_id_hi,
                                    chat->peer_id_lo);
                        }
                        if (state->community_view &&
                            state->community_requests > 0UL) {
                            tg_locale_format(
                                state->ctx_community_req_label,
                                sizeof(state->ctx_community_req_label),
                                TG_STR(MSG_G_REQUESTS_TO_JOIN_LU),
                                state->community_requests);
                        }
                        /* a member of a listed group in a community this
                           account runs: out of all its chats, or back */
                        if (chat->contact_row &&
                            tg_gui_side_kind == TG_GUI_SIDE_MEMBERS &&
                            tg_gui_session_member_community() > 0) {
                            if ((chat->member_can &
                                 (TG_GUI_MEMBER_REMOVE | TG_GUI_MEMBER_BAN)) !=
                                0) {
                                state->ctx_community_ban = 1;
                            } else if ((chat->member_can &
                                        TG_GUI_MEMBER_UNBAN) != 0) {
                                state->ctx_community_ban = 2;
                            }
                        }
                        memset(&value, 0, sizeof(value));
                        if (!notchat) {
                            int cs =
                                chat->contact_row
                                    ? -1
                                    : tg_gui_session_community_of_chat(
                                          !chat->is_group, chat->peer_id_hi,
                                          chat->peer_id_lo);

                            if (cs >= 0 &&
                                !tg_gui_session_community_collapsed(cs)) {
                                char name[64];

                                tg_gui_driver_text_from_utf8(
                                    name, sizeof(name),
                                    tg_gui_session_community_title(cs));
                                tg_locale_format(
                                    state->ctx_community_label,
                                    sizeof(state->ctx_community_label),
                                    TG_STR(MSG_G_GATHER_IN_S), name);
                                state->ctx_community = cs + 1;
                            } else if (cs < 0 && !chat->contact_row &&
                                       chat->is_group &&
                                       !state->community_view &&
                                       !state->archive_view) {
                                /* a chat this account runs, in none */
                                int more = 0;
                                int add = tg_gui_session_community_add_target(
                                    chat->index, &more);

                                /* a chat it can add is one it can build a
                                   community around: no second read of the
                                   peer file for it */
                                state->ctx_community_create =
                                    add > 0 ||
                                    tg_gui_session_community_create_target(
                                        chat->index);

                                if (add > 0 && more > 1) {
                                    tg_gui_window_copy(
                                        state->ctx_community_label,
                                        sizeof(state->ctx_community_label),
                                        TG_STR(MSG_G_ADD_TO_COMMUNITY));
                                    state->ctx_community_add = add;
                                } else if (add > 0) {
                                    char name[64];

                                    tg_gui_driver_text_from_utf8(
                                        name, sizeof(name),
                                        tg_gui_session_community_title(
                                            add - 1));
                                    tg_locale_format(
                                        state->ctx_community_label,
                                        sizeof(state->ctx_community_label),
                                        TG_STR(MSG_G_ADD_TO_S), name);
                                    state->ctx_community_add = add;
                                }
                            }
                        }
                        if (!notchat) {
                            tg_gui_notify_override_get(
                                state->notify_override_path,
                                chat->peer_id_hi, chat->peer_id_lo, &value);
                        }
                        state->ctx_react = 0;
                        state->ctx_poll = 0;
                        state->ctx_attach = 0;
                        state->ctx_topic = 0UL;
                        state->ctx_chat = hit + 1;
                        state->ctx_notify_choice = value.choice;
                        /* a contact's row holds a place in the address book,
                           not a chat's number: nothing to ask about it */
                        state->ctx_muted =
                            !chat->contact_row && !notchat &&
                            tg_gui_session_chat_muted(chat->index,
                                                      stdout) == 1;
                        {
                            /* what the session knows: Telegram is asked
                               only when Block is chosen */
                            int known = (chat->is_group || chat->contact_row ||
                                         notchat)
                                ? -1
                                : tg_gui_session_user_blocked(chat->index,
                                                              0, stdout);

                            state->ctx_can_block = known >= 0;
                            state->ctx_blocked = known == 1;
                        }
                        state->ctx_hidden_count = chat->is_group && !notchat
                            ? tg_gui_session_hidden_count(chat->peer_id_hi,
                                                          chat->peer_id_lo)
                            : 0UL;
                        /* 1 Edit group..., 2 Edit channel...; not read
                           yet (3, 4) is offered too and asked on a click */
                        state->ctx_can_edit =
                            chat->is_group && !chat->contact_row && !notchat
                                ? tg_gui_session_chat_can_edit(chat->index,
                                                               0, 0UL)
                                : 0;
                        if (state->ctx_can_edit > 2) {
                            state->ctx_can_edit -= 2;
                        }
                        state->ctx_can_log =
                            chat->is_group && !chat->contact_row && !notchat
                                ? tg_gui_session_chat_admin_log(chat->index)
                                : 0;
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

                            (void)tg_gui_frontend_message_menu(state, mi);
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
                    } else if (it == TG_GUI_CTX_COMMUNITY_BACK) {
                        tg_gui_window_show_community(state, &backend, 0);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_COMMUNITY_APART &&
                               TG_GUI_IS_COMMUNITY_ROW(
                                   state->chats[ci].index)) {
                        tg_gui_window_community_collapse(
                            state, &backend,
                            (int)(state->chats[ci].index -
                                  TG_GUI_COMMUNITY_ROW),
                            0);
                    } else if (it == TG_GUI_CTX_COMMUNITY_GATHER &&
                               state->ctx_community > 0) {
                        tg_gui_window_community_collapse(
                            state, &backend, state->ctx_community - 1, 1);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_COMMUNITY_JOIN) {
                        tg_gui_window_community_peer(state, ci, &backend, 1);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               (it == TG_GUI_CTX_COMMUNITY_SHOWN ||
                                it == TG_GUI_CTX_COMMUNITY_REMOVE)) {
                        tg_gui_window_community_link(state, ci, &backend,
                                                     it);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_COMMUNITY_ADD) {
                        tg_gui_window_community_add(state, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_COMMUNITY_CREATE) {
                        tg_gui_window_community_create(state, &ctx, ci,
                                                       &backend);
                    } else if (it == TG_GUI_CTX_COMMUNITY_REQUESTS) {
                        tg_gui_window_community_requests(state, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               state->chats[ci].contact_row &&
                               it == TG_GUI_CTX_COMMUNITY_BAN) {
                        tg_gui_window_community_ban(state, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               state->chats[ci].contact_row &&
                               it == TG_GUI_CTX_CONTACT_ADD &&
                               state->add_to_on) {
                        tg_gui_window_contact_add(state, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               state->chats[ci].contact_row &&
                               (it == TG_GUI_CTX_CONTACT_OPEN ||
                                it == TG_GUI_CTX_CHAT_CONTACT ||
                                it == TG_GUI_CTX_CHAT_BLOCK)) {
                        tg_gui_window_contact_row(state, &ctx, ci, it,
                                                  &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               state->chats[ci].contact_row &&
                               ((it >= TG_GUI_CTX_MEMBER_REMOVE &&
                                 it <= TG_GUI_CTX_MEMBER_DISMISS) ||
                                it == TG_GUI_CTX_MEMBER_ACCEPT ||
                                it == TG_GUI_CTX_MEMBER_DECLINE)) {
                        tg_gui_window_member_act(state, &ctx, ci, it,
                                                 &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               !state->chats[ci].contact_row &&
                               it == TG_GUI_CTX_CHAT_MEMBERS) {
                        tg_gui_window_members(state, &ctx, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               !state->chats[ci].contact_row &&
                               it == TG_GUI_CTX_CHAT_EDIT) {
                        tg_gui_window_chat_edit(state, &ctx, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               !state->chats[ci].contact_row &&
                               it == TG_GUI_CTX_CHAT_ADMIN_LOG) {
                        tg_gui_window_admin_log(state, &ctx, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               !state->chats[ci].contact_row &&
                               it == TG_GUI_CTX_CHAT_ADD_MEMBERS) {
                        tg_gui_window_add_members(state, &backend,
                                                  state->chats[ci].index,
                                                  state->chats[ci].name);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               !state->chats[ci].contact_row &&
                               it == TG_GUI_CTX_CHAT_COMMON) {
                        tg_gui_window_common(state, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_LEAVE) {
                        tg_gui_window_leave_chat(state, ci, &backend);
                    } else if (ci >= 0 && ci < state->chat_count &&
                               it == TG_GUI_CTX_CHAT_BLOCK) {
                        tg_gui_window_block_chat(state, ci, &backend);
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
                                state, &backend, chat, &value);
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
                        tg_gui_play_music = m->playable == 3;
                        tg_gui_window_video_play(state, &backend, m->id,
                                                 m->playable >= 2);
                    } else if ((it == TG_GUI_CTX_FILE_OPEN ||
                                it == TG_GUI_CTX_FILE_SHOW) &&
                               m != 0 && m->has_document && m->id != 0UL) {
                        tg_gui_window_file_open(state, &backend,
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
                        tg_gui_window_key_press(state, &backend,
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
                        tg_gui_frontend_ui ui;

                        tg_gui_window_front_ui(&ui, &backend);
                        tg_gui_window_paint(state, &backend); /* no menu */
                        tg_gui_frontend_poll_stop(
                            state, (int)(m - state->messages), &ui);
                        tg_gui_window_paint(state, &backend);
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
                    } else if (it == TG_GUI_CTX_REPLY ||
                               it == TG_GUI_CTX_EDIT) {
                        /* The composer with the message answered over it,
                           or with its text to change. */
                        state->in_sel_active = 0;
                        if (it == TG_GUI_CTX_REPLY) {
                            tg_gui_frontend_reply(state, mi);
                        } else {
                            tg_gui_frontend_edit(state, mi);
                        }
                        state->search_active = 0;
                        state->msg_search_active = 0;
                        state->composing = 1;
                        state->input_caret = (int)strlen(state->input);
                        state->cursor_on = 1;
                        caret_ticks = 0;
                    } else if (it == TG_GUI_CTX_WHO_REACTED && m != 0 &&
                               m->id != 0UL) {
                        tg_gui_window_who_reacted(state, ctx.window,
                                                  &backend, m);
                    } else if (it == TG_GUI_CTX_WHO_READ && m != 0 &&
                               m->id != 0UL) {
                        tg_gui_window_who_read(state, ctx.window, &backend,
                                               m);
                    } else if (it == TG_GUI_CTX_DELETE ||
                               it == TG_GUI_CTX_MSG_PIN) {
                        tg_gui_frontend_ui ui;

                        tg_gui_window_front_ui(&ui, &backend);
                        /* The menu leaves the screen before the question. */
                        tg_gui_window_paint(state, &backend);
                        if (it == TG_GUI_CTX_DELETE) {
                            tg_gui_frontend_delete(state, mi, &ui);
                        } else {
                            tg_gui_frontend_pin(state, mi, &ui);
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
                    } else if (it == TG_GUI_CTX_COPY && m != 0 &&
                               m->text[0] != '\0') {
                        static char ctxsel[TG_GUI_MSG_TEXT_MAX];
                        const char *src = ctxsel;

                        /* A dragged selection in THIS message wins over the
                           whole text, which goes without its file's label. */
                        if (!state->sel_active || state->sel_msg != mi ||
                            !tg_gui_selection_get(state, ctxsel,
                                                  sizeof(ctxsel))) {
                            tg_gui_message_words(m, ctxsel, sizeof(ctxsel));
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
                        (void)tg_gui_frontend_forward(
                            state, m->id, TG_GUI_SAVED_PEER_INDEX, "");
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
                    } else if (it == TG_GUI_CTX_STICKER) {
                        /* 1.0: the panel with the sets, over the composer */
                        tg_gui_window_sticker_open(state, &backend);
                    } else if (it == TG_GUI_CTX_GIF) {
                        tg_gui_window_media(state, &backend, ctx.line_h, 1);
                    } else if (it == TG_GUI_CTX_LOCATION) {
                        tg_gui_window_paint(state, &backend);
                        if (tg_gui_window_location(state, &ctx)) {
                            session_dirty = 1;
                        }
                    } else if (it == TG_GUI_CTX_DICE ||
                               it == TG_GUI_CTX_SEND_CONTACT) {
                        tg_gui_window_paint(state, &backend);
                        if (it == TG_GUI_CTX_DICE
                                ? tg_gui_window_dice(state, &ctx)
                                : tg_gui_window_send_contact(state, &ctx)) {
                            session_dirty = 1;
                        }
                    } else if (it == TG_GUI_CTX_RESEND && m != 0 &&
                               m->id != 0UL) {
                        if (tg_gui_frontend_resend(
                                state, (int)(m - state->messages))) {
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
                                        } else {
                                            tg_gui_open_web(state,
                                                            clicked_url);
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
                                        tg_gui_strip_to_line(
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
                                !TG_GUI_IS_NOT_A_CHAT_ROW(
                                    state->chats[src].index) &&
                                !TG_GUI_IS_NOT_A_CHAT_ROW(
                                    state->chats[dest].index)) {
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
                } else if (msg_code == SELECTDOWN &&
                           tg_gui_session_is_open() &&
                           !state->ctx_visible && !state->emoji_active &&
                           !state->sticker_active && !state->pick_mode &&
                           !state->forward_pick_active &&
                           tg_gui_share_hit(state, hx, hy) >= 0) {
                    /* 0.9 step 12: a channel post's share button picks
                       where to forward it, as Forward to... does. */
                    int si = tg_gui_share_hit(state, hx, hy);

                    tg_gui_emoji_close(state);
                    state->mention_active = 0;
                    tg_gui_window_begin_forward_pick(state, &backend,
                                                     state->messages[si].id);
                } else if (msg_code == SELECTDOWN && state->mb_w > 0 &&
                           hx >= state->mb_x &&
                           hx < state->mb_x + state->mb_w &&
                           hy >= state->mb_y &&
                           hy < state->mb_y + state->mb_h &&
                           tg_gui_session_is_open() &&
                           !state->ctx_visible && !state->emoji_active &&
                           !state->sticker_active) {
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
                           !state->ctx_visible && !state->emoji_active &&
                           !state->sticker_active) {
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
                    if (hit >= TG_GUI_HIT_STICKER_PREV) {
                        /* The sticker panel: a band arrow changes the tab,
                           a cell sends its sticker. */
                        if (hit == TG_GUI_HIT_STICKER_PREV ||
                            hit == TG_GUI_HIT_STICKER_NEXT) {
                            tg_gui_window_sticker_tab(
                                state, &backend,
                                hit == TG_GUI_HIT_STICKER_PREV ? -1 : 1);
                        } else {
                            state->sticker_sel = hit - TG_GUI_HIT_STICKER_BASE;
                            if (tg_gui_window_sticker_send(
                                    state, &backend, state->sticker_sel)) {
                                session_dirty = 1;
                            }
                        }
                        last_key_time = time(0);
                        tg_gui_window_paint(state, &backend);
                        continue;
                    } else if (hit >= TG_GUI_HIT_EMOJI_BASE) {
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
                    } else if (hit == TG_GUI_HIT_BOT_MENU) {
                        /* 0.9 step 12: a bot's commands */
                        tg_gui_emoji_close(state);
                        state->mention_active = 0;
                        if (state->mode == TG_GUI_MODE_CHAT) {
                            tg_gui_window_bot_menu(state, &ctx, &backend);
                        }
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
                    if (state->sticker_active && hit != TG_GUI_HIT_INPUT &&
                        tg_gui_window_point_in_sticker_panel(
                            state, &ctx, &backend, hx, hy) == 0) {
                        tg_gui_sticker_close(state); /* the same */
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
                    } else if (hit == TG_GUI_HIT_ARCHIVE &&
                               state->community_view) {
                        /* over a community's chats the band is its name,
                           the way back to the chats */
                        tg_gui_window_show_community(state, &backend, 0);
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
                                if (!tg_gui_frontend_save_edit(state)) {
                                    tg_gui_window_paint(state, &backend);
                                    continue;
                                }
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
                            tg_gui_frontend_sendq_all_photos() ? 1 : 0);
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
                            tg_gui_frontend_transfer_name_set(dname);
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
                if (tdir == 1) {
                    tg_stream_check(state, tdone);
                }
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
                if (tdir == 2 && tg_gui_frontend_transfer_name()[0] != '\0') {
                    /* Uploads name the file: that IS the drop feedback, and
                       it stays up for the whole transfer. */
                    if (xfer_kbs > 0UL) {
                        tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_SENDING_20S_LU_LU_KB),
                                tg_gui_frontend_transfer_name(), percent, xfer_kbs);
                    } else {
                        tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_SENDING_20S_LU_ESC_CANCELS),
                                tg_gui_frontend_transfer_name(), percent);
                    }
                } else if (xfer_kbs > 0UL) {
                    tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_S_LU_LU_KB_S),
                            tdir == 2 ? TG_STR(MSG_ST_UPLOADING) : TG_STR(MSG_ST_DOWNLOADING), percent,
                            xfer_kbs);
                } else {
                    tg_locale_format(tline, sizeof(tline), TG_STR(MSG_ST_S_LU_ESC_CANCELS),
                            tdir == 2 ? TG_STR(MSG_ST_UPLOADING) : TG_STR(MSG_ST_DOWNLOADING), percent);
                }
                if (tg_gui_session_transfer_retrying()) {
                    /* The part failed and goes again: on a dead link each
                       try waits half a minute, and a percentage standing
                       still read as a frozen program (OS4 field report). */
                    tg_gui_window_copy(tline, sizeof(tline),
                                       TG_STR(MSG_ST_LINK_RETRY));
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
                tg_gui_frontend_transfer_name_set("");

                if (tdir == 2 && tg_gui_rexx_file_ended(trc)) {
                    session_dirty = 1; /* a script's, perhaps for here */
                } else if (tdir == 2 && tg_gui_sendq.count > 0) {
                    /* one of several picked together: the next one starts,
                       or the queue says how it went */
                    tg_gui_frontend_ui ui;

                    tg_gui_window_front_ui(&ui, &backend);
                    tg_gui_frontend_sendq_ended(state, trc, &ui);
                    session_dirty = 1; /* the poll shows what was sent */
                } else {
                    tg_gui_window_transfer_finished(state, &backend, tdir,
                                                    trc, saved);
                    if (tdir == 2 && trc == 0) {
                        session_dirty = 1; /* the poll shows the sent file */
                    }
                    if (tdir != 2 && tg_gui_play_after != 0UL) {
                        /* the download Play started: now it plays */
                        unsigned long played = tg_gui_play_after;

                        tg_gui_play_after = 0UL;
                        if (tg_stream_download_ended(played, trc, saved)) {
                            /* the player has it, from the pipe */
                        } else if (trc == 0 && saved[0] != '\0' &&
                            (!tg_gui_play_voice ||
                             !tg_gui_window_voice_begin(state, &backend,
                                                        saved, played))) {
                            tg_gui_window_play_path(state, &backend, saved);
                        }
                        tg_gui_play_voice = 0;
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
                      tg_gui_window_avatar_pending() ||
                      (state->sticker_active && state->sticker_pictures &&
                       tg_gui_stk_waiting);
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
        /* 1.0: the sticker panel's pictures, one at a time when nothing
           is being typed; freed once the panel is closed */
        if (state->sticker_active) {
            if (photo_background_turn &&
                tg_gui_window_quiet_for(last_input_time, 1UL) &&
                tg_gui_window_sticker_step(state)) {
                tg_gui_window_paint(state, &backend);
            }
        } else if (tg_gui_stk_any) {
            tg_gui_stk_free_all();
        }
        if (photo_background_turn && tg_gui_window_avatar_pending() &&
            !state->ctx_visible && !state->emoji_active &&
            !state->sticker_active && !state->mention_active &&
            !state->search_active &&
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
            !state->sticker_active && !state->mention_active &&
            !state->search_active &&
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
    tg_stream_shutdown(); /* the player keeps what it has */
    tg_gui_frontend_sendq_close(); /* and the files still waiting their turn */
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
    tg_gui_backdrop_free(); /* its bitmap is a friend of the window's */
    tg_gui_log("window: CloseWindow");
    CloseWindow(ctx.window);
    ctx.window = 0;
    if (user_font != 0) {
        CloseFont(user_font);
        user_font = 0;
    }
    if (tg_gui_cyr_font != 0) {
        CloseFont(tg_gui_cyr_font);
        tg_gui_cyr_font = 0;
    }
    if (own_scr != 0) {
        /* Private screen, our window was the only one -> CloseScreen succeeds
           deterministically; the bounded retry is purely defensive (leak
           rather than hang if something impossible keeps it open). */
        int scr_tries = 0;

        tg_gui_own_screen_release_pens(own_scr);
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
        tg_gui_rexx_event_turn(state);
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
    /* Ctrl-C is ours from here: the window loops quit on it with the full
       teardown. The C library's own check ended the program from inside a
       stdio call and left the window on the screen with nobody behind it. */
    tg_platform_break_own();
    tg_gui_frontend_load_prefs(state);
    tg_gui_photo_cache_begin(state->photo_cache_limit_mb);
    if (state->arexx_port) {
        tg_gui_rexx_open();
    }
#if defined(TG_DIAG_FREEZE)
    tg_gui_diag_start();
#endif
    for (;;) {
        int rc = tg_gui_run_window_once(state);

        if (rc == 3) {
            continue; /* own-screen toggle: reopen immediately, no AppIcon */
        }
        if (rc != 2) {
            tg_gui_rexx_quit_script(state);
            tg_gui_rexx_close();
            tg_gui_photo_cache_end();
#if defined(TG_DIAG_FREEZE)
            tg_gui_diag_stop();
#endif
            return rc;
        }
        if (!tg_gui_window_iconify_wait(state)) {
            tg_gui_rexx_quit_script(state);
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
