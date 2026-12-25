/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Drawing on an Amiga RastPort, for any window client: the tg_gui_backend the
 * portable renderer (tg_gui.c) paints through, with the pens, the skins, the
 * emoji, the avatars, the inline photos, the stickers and the chat's
 * background. Nothing here knows about menus, gadgets or the event loop, so
 * a client on another toolkit links core/tg_gui_draw.c as it is.
 *
 * The least a client does (docs/FRONTENDS.md has the whole order):
 *
 *     tg_gui_amiga_open_core_libs();
 *     memset(&ctx, 0, sizeof(ctx));
 *     ctx.state = state;
 *     ctx.window = window;
 *     ctx.rport = window->RPort;
 *     tg_gui_skin_load(state);
 *     ctx.line_h = tg_gui_font_line_height(state, font height);
 *     tg_gui_draw_arm_colors(&ctx, state, colormap);
 *     origin_x, origin_y, inner_w and inner_h: the area to paint, in the
 *         window; tg_gui_amiga_measure_geometry() takes all of the window
 *         inside its borders
 *     tg_gui_amiga_buffer_alloc(&ctx);
 *     tg_gui_draw_backend_init(&backend, &ctx);
 *     tg_gui_window_paint(state, &backend);
 *
 * One window at a time: the pens and the caches are the file's own. Not for
 * the host build, which has no RastPort.
 */

#ifndef TG_GUI_DRAW_H
#define TG_GUI_DRAW_H

#include "tg_gui_frontend.h" /* TG_GUI_AMIGA */

#if defined(TG_GUI_AMIGA)

/* AmigaOS4: make the library calls expand to interface inlines (IGraphics->...,
   IIntuition->...) instead of unresolved external symbols, exactly as the OS4
   platform file does. Harmless on the classic-base targets. Include this
   header before any proto/ header, so that they all see it. */
#ifndef __USE_INLINE__
#define __USE_INLINE__
#endif

#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/gadtools.h>
#include <graphics/gfx.h>
#include <graphics/text.h>
#include <graphics/view.h>
#include <utility/tagitem.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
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

#include <stdio.h>
#include <time.h>

#include "tg_avatar.h"
#include "tg_gui.h"

#if defined(TG_DIAG_FREEZE)
/* The freeze diagnostic build's trail (tg_gui_window.c). */
void tg_gui_diag_phase(const char *phase);
#define TG_GUI_PHASE(p) tg_gui_diag_phase(p)
#else
#define TG_GUI_PHASE(p) ((void)0)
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

/* Dark-theme palette: one RGB triplet per pen role and per avatar tint. The
   backend resolves the renderer's pen indices to obtained pens here; a future
   light / AmIRC theme is just another table. */
typedef struct tg_gui_rgb {
    unsigned char r;
    unsigned char g;
    unsigned char b;
} tg_gui_rgb;

#define TG_GUI_FONT_FILE "data/telegram-font.txt"
#define TG_GUI_BACKDROP_FILE "data/telegram-backdrop.txt"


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

/* Pen budget for the shared avatar pool, chosen at RUNTIME from the screen
   depth when the pool is armed at window open: paletted screens (<= 8 bit)
   get the lean profile (pens are scarce and shared with Workbench), truecolor
   RTG screens the rich one. This used to be a compile-time m68k gate, which
   kept avatars needlessly dull on truecolor RTG under OS3 (e.g. a Vampire):
   the machine is m68k but its screen affords the fine profile. Arrays are
   sized for the rich cap; the lean profile just uses less of them. */
#define TG_GUI_AV_POOL_MAX 160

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

/* The disk cache is catalogued once, incrementally, after the GUI starts. The
   policy array is portable and host-tested; filenames/Telegram ids live in a
   parallel native array so pruning can use the exact same planner without a
   second full-sized copy on memory-constrained machines. */
typedef struct tg_gui_photo_cache_meta {
    char name[TG_GUI_PHOTO_CACHE_NAME_MAX];
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned char delete_failures;
#if defined(TG_GUI_DEVICES_APART)
    unsigned char dated; /* used today, and the disk has an older date */
#endif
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
#if defined(TG_GUI_DEVICES_APART)
    int avatars; /* photos/ is done, this one is being read */
    int dates;   /* some are `dated` */
#endif
} tg_gui_photo_cache_manager;

/* Up to this many slow paints a session get a line in the debug log; slow
   means TG_GUI_SLOW_PAINT_MS or more (a measurement build may lower it). */
#ifndef TG_GUI_SLOW_PAINT_MS
#define TG_GUI_SLOW_PAINT_MS 1000UL
#endif

/* ---- Setting up and taking down ---- */

/* intuition, graphics and gadtools for the life of the window. 1 = open (a
   missing gadtools.library only costs the menu). */
int tg_gui_amiga_open_core_libs(void);
void tg_gui_amiga_close_core_libs(void);
/* 1 = open; tg_gui_draw_arm_colors() does it for the shared drawing. */
int tg_gui_amiga_open_cybergraphics(void);
void tg_gui_amiga_close_cybergraphics(void);
/* The defaults that depend on the screen and the processor (photos, emoji,
   avatars, notices, stickers), once the window is on its screen. */
void tg_gui_window_resolve_graphics_defaults(tg_gui_state *state,
                                             struct Window *window);
/* The pens of the skin in use and the colour budget of the avatars, emoji
   and photos, from the window's screen. Needs ctx->window; release_pens
   gives them back, before the window closes. */
void tg_gui_draw_arm_colors(tg_gui_amiga_ctx *ctx, tg_gui_state *state,
                            struct ColorMap *cmap);
void tg_gui_amiga_release_pens(tg_gui_amiga_ctx *ctx,
                               struct ColorMap *cmap);
/* Every call of the backend, set to this file's painters over `ctx`. */
void tg_gui_draw_backend_init(tg_gui_backend *backend, tg_gui_amiga_ctx *ctx);
void tg_gui_amiga_measure_geometry(tg_gui_amiga_ctx *ctx);
void tg_gui_amiga_buffer_alloc(tg_gui_amiga_ctx *ctx);
void tg_gui_amiga_buffer_free(tg_gui_amiga_ctx *ctx);
void tg_gui_amiga_resize_blank(tg_gui_amiga_ctx *ctx);
void tg_gui_amiga_emoji_pens(void);
int tg_gui_amiga_afa_text_compat(void);
void tg_gui_own_screen_hold_pens(struct Screen *scr);
void tg_gui_own_screen_release_pens(struct Screen *scr);

/* ---- Painting ---- */

/* All of it, or one region where only that changed (docs/GUI_ARCHITECTURE.md:
   the window has to stay usable on a 68k). They fall back to all of it when
   something else may cover the region. */
void tg_gui_window_paint(const tg_gui_state *state,
                         tg_gui_backend *backend);
void tg_gui_window_paint_status(const tg_gui_state *state,
                                tg_gui_backend *backend);
void tg_gui_window_paint_context_menu(const tg_gui_state *state,
                                      tg_gui_backend *backend);
void tg_gui_window_paint_sidebar(const tg_gui_state *state,
                                 tg_gui_backend *backend);
void tg_gui_window_paint_header(const tg_gui_state *state,
                                tg_gui_backend *backend);
void tg_gui_window_paint_caret(const tg_gui_state *state,
                               tg_gui_backend *backend);
void tg_gui_window_paint_composer_edit(tg_gui_state *state,
                                        tg_gui_backend *backend,
                                        int old_input_h,
                                        int old_mention_active);
/* Text outside the renderer, in a dialog or a pop-up of the client. */
void tg_gui_amiga_blt_text(struct RastPort *rp, int x, int baseline,
                           const char *text, unsigned long length);
int tg_gui_amiga_bitmap_text_width(const struct RastPort *rp,
                                   const char *text,
                                   unsigned long length);
LONG tg_gui_amiga_obtain_rgb(struct ColorMap *cmap, const tg_gui_rgb *c,
                             int exact);

/* ---- Skins, the public screen, the background ---- */

extern tg_gui_rgb tg_gui_dark_pens[TG_GUI_PEN_COUNT];
extern tg_gui_rgb tg_gui_avatar_rgb[TG_GUI_AVATAR_COLORS];
/* The second font, for Cyrillic; the client opens and closes it. */
extern struct TextFont *tg_gui_cyr_font;
int tg_gui_skin_load(tg_gui_state *state);
int tg_gui_skin_step(tg_gui_state *state, int dir);
int tg_gui_pubscreen_step(tg_gui_state *state, int dir);
void tg_gui_backdrop_load(tg_gui_state *state, tg_gui_amiga_ctx *ctx);
void tg_gui_backdrop_free(void);

/* ---- Avatars and stickers, built at quiet moments ---- */

extern struct ColorMap *tg_gui_av_cmap;
extern int tg_gui_av_rich;
extern int tg_gui_stk_waiting;
extern int tg_gui_stk_any;
extern time_t tg_gui_stk_asked_at[TG_GUI_STICKER_CELLS_MAX];
int tg_gui_window_av_quick_start(time_t session_boot,
                                 unsigned long boot_grace);
int tg_gui_window_quiet_for(time_t since, unsigned long seconds);
int tg_gui_window_avatar_pending(void);
int tg_gui_window_avatar_step(void);
void tg_gui_av_slots_clear(void);
int tg_gui_window_sticker_step(tg_gui_state *state);
void tg_gui_stk_free_all(void);

/* ---- Photos: the decoding turns and the cache on disk ---- */

extern int tg_gui_photo_viewer_cache_kind;
extern tg_gui_photo_decode_gate tg_gui_photo_decode_pipeline;
extern tg_gui_photo_cache_manager tg_gui_photo_disk_cache;
int tg_gui_photo_viewer_cap(const tg_gui_photo_viewer *viewer);
int tg_gui_photo_viewer_decode_cap(const tg_gui_photo_viewer *viewer);
void tg_gui_photo_diag(const char *message);
unsigned long tg_gui_photo_now_ms(void);
unsigned long tg_gui_photo_elapsed_ms(unsigned long start,
                                      unsigned long end);
void tg_gui_photo_pace_observe_log(const char *phase,
                                   tg_gui_photo_pace *pace,
                                   unsigned long elapsed_ms);
int tg_gui_photo_pipeline_acquire(tg_gui_photo_slot *slot, int scope);
int tg_gui_photo_pipeline_owns(const tg_gui_photo_slot *slot, int scope);
tg_gui_photo_slot *tg_gui_photo_pipeline_owner(int scope);
void tg_gui_photo_pipeline_release(tg_gui_photo_slot *slot);
void tg_gui_photo_stall_diag(int reason);
void tg_gui_photo_slot_clear(tg_gui_photo_slot *slot);
void tg_gui_photo_slots_reset(void);
void tg_gui_photo_frame_begin(void);
void tg_gui_photo_cache_begin(unsigned long limit_mb);
void tg_gui_photo_cache_end(void);
int tg_gui_photo_cache_pending(void);
void tg_gui_photo_cache_request_clear(tg_gui_state *state,
                                      tg_gui_photo_viewer *viewer);
int tg_gui_photo_cache_maintenance_tick(
    tg_gui_state *state, const tg_gui_photo_viewer *viewer);
void tg_gui_photo_cache_set_limit(unsigned long limit_mb);
#if defined(TG_GUI_DEVICES_APART)
/* What the pictures on the disk take: 0 = they are still being counted. */
int tg_gui_photo_cache_used_kb(unsigned long *kb);
#endif
void tg_gui_photo_reoffer_visible(void);
int tg_gui_photo_decode_pending(const tg_gui_photo_viewer *viewer);
int tg_gui_photo_begin_quality_sequence(tg_gui_photo_slot *slot,
                                        int decode_cap,
                                        int *decode_rc);
int tg_gui_photo_canonical_load_start(tg_gui_photo_slot *slot,
                                      int width, int height,
                                      int large);
int tg_gui_photo_quality_tick(tg_gui_amiga_ctx *ctx,
                              tg_gui_photo_slot *slot,
                              unsigned int mcu_budget,
                              int pen_row_budget,
                              unsigned long cache_budget,
                              int decode_cap,
                              int viewer_scope,
                              int *decode_rc,
                              int *work_kind);
int tg_gui_photo_preview_start(tg_gui_amiga_ctx *ctx,
                               tg_gui_photo_slot *slot,
                               unsigned long source_w,
                               unsigned long source_h,
                               int edge_cap,
                               int viewer_scope);
int tg_gui_photo_preview_ensure(tg_gui_amiga_ctx *ctx,
                                tg_gui_photo_slot *slot,
                                unsigned long source_w,
                                unsigned long source_h,
                                int edge_cap,
                                int viewer_scope,
                                int *changed);
int tg_gui_photo_preview_drain_visible(tg_gui_amiga_ctx *ctx);
int tg_gui_photo_decode_tick(tg_gui_amiga_ctx *ctx,
                             unsigned int mcu_budget,
                             int pen_row_budget,
                             unsigned long cache_budget,
                             int *used_turn,
                             int *work_kind);
void tg_gui_photo_direct_begin(tg_gui_amiga_ctx *ctx);
int tg_gui_photo_direct_replay(tg_gui_amiga_ctx *ctx,
                               int dirty_x, int dirty_y,
                               int dirty_w, int dirty_h);
void tg_gui_photo_direct_report(tg_gui_amiga_ctx *ctx);
int tg_gui_photo_draw_slot(tg_gui_amiga_ctx *ctx,
                           tg_gui_photo_slot *slot,
                           tg_gui_rect rect,
                           tg_gui_rect clip);

/* ---- Small helpers ---- */

/* Moves on when a photo arrives on disk: for a client that keeps decoded
   pictures of its own. */
extern unsigned long tg_gui_draw_pictures_gen;
/* The same for the avatars, and whose: number n of them (from 0) is at
   n % TG_GUI_DRAW_AVATARS until as many more have come. */
#define TG_GUI_DRAW_AVATARS 64
extern unsigned long tg_gui_draw_avatars_hi[TG_GUI_DRAW_AVATARS];
extern unsigned long tg_gui_draw_avatars_lo[TG_GUI_DRAW_AVATARS];
extern unsigned long tg_gui_draw_avatars_gen;

void tg_gui_window_apply_selection(tg_gui_state *state);
void tg_gui_window_copy(char *dest, unsigned long size, const char *src);
void tg_gui_pref_line(const char *path, char *out, unsigned long size);

#endif /* TG_GUI_AMIGA */

#endif
