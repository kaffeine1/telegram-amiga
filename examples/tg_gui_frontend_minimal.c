/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The smallest front end that shows a live Telegram: a plain Intuition window
 * over the shared drawing (tg_gui_draw.h) and the session (tg_gui_session.h).
 * It lists the chats, opens the one clicked and shows new messages as they
 * come. No typing, no menus, no login: a starting point to read next to
 * docs/FRONTENDS.md, not a client to ship. Build it in place of ours:
 *
 *     make -f Makefile.<system> \
 *         GUI_FRONTEND_SRC=examples/tg_gui_frontend_minimal.c
 *
 * Amigram --gui-window shows it on made-up chats, with no network.
 */

#include "tg_gui_draw.h" /* first: it sets up the Amiga headers */

#if !defined(TG_GUI_AMIGA)
#error "This front end needs an Amiga system"
#endif

#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_platform.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

/* Seconds between two looks at the network. */
#define MINIMAL_POLL_SECONDS 3

static int (*minimal_task)(tg_gui_state *state) = 0;
static tg_gui_state *minimal_state = 0;     /* while the task runs */
static tg_gui_backend *minimal_backend = 0;

void tg_gui_window_set_startup(int (*task)(tg_gui_state *state))
{
    minimal_task = task;
}

void tg_gui_window_startup_status(const char *text)
{
    if (minimal_state != 0 && text != 0) {
        tg_gui_window_copy(minimal_state->status,
                           sizeof(minimal_state->status), text);
        tg_gui_window_paint_status(minimal_state, minimal_backend);
    }
}

void tg_gui_window_start_iconified(int on)
{
    (void)on; /* no AppIcon here */
}

int tg_gui_window_after_update_wait(void)
{
    return 1; /* it never installs an update */
}

static void minimal_open_chat(tg_gui_state *state, tg_gui_backend *backend,
                              int row)
{
    /* Rows that are not chats (a forum's topics, the Archive's "more")
       have indexes of their own: tg_gui.h names them. */
    if (row < 0 || row >= state->chat_count || !tg_gui_session_is_open() ||
        tg_gui_topics_listed(state)) {
        return;
    }
    state->selected_chat = row;
    state->nav_chat = -1;
    state->selected_msg = -1;
    state->transcript_scroll = 0;
    state->message_count = 0;
    state->msg_gen++;
    tg_gui_window_apply_selection(state); /* the title */
    tg_gui_window_paint(state, backend);
    (void)tg_gui_session_open_chat(state->chats[row].index, stdout);
    tg_gui_window_paint(state, backend);
}

/* The part of the window uncovered, from the frame kept off screen. */
static void minimal_refresh(tg_gui_state *state, tg_gui_backend *backend,
                            tg_gui_amiga_ctx *ctx)
{
    BeginRefresh(ctx->window); /* holds the layer: no LockLayerRom here */
    if (ctx->buf_ok) {
        BltBitMapRastPort(ctx->buf_bm, 0, 0, ctx->rport, ctx->origin_x,
                          ctx->origin_y, ctx->buf_w, ctx->buf_h, 0xC0);
        tg_gui_photo_direct_replay(ctx, 0, 0, ctx->buf_w, ctx->buf_h);
    } else {
        tg_gui_photo_frame_begin();
        tg_gui_paint(state, backend);
    }
    EndRefresh(ctx->window, TRUE);
}

static void minimal_loop(tg_gui_state *state, tg_gui_backend *backend,
                         tg_gui_amiga_ctx *ctx)
{
    time_t polled = time(0);
    int done = 0;

    while (!done) {
        struct IntuiMessage *msg;
        int resized = 0;
        int click = 0;
        int x = 0;
        int y = 0;

        if ((Wait((1UL << ctx->window->UserPort->mp_SigBit) |
                  SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) != 0UL) {
            break;
        }
        while ((msg = (struct IntuiMessage *)GetMsg(
                    ctx->window->UserPort)) != 0) {
            ULONG cls = msg->Class;
            UWORD code = msg->Code;

            x = msg->MouseX - ctx->origin_x;
            y = msg->MouseY - ctx->origin_y;
            ReplyMsg((struct Message *)msg);
            if (cls == IDCMP_CLOSEWINDOW) {
                done = 1;
            } else if (cls == IDCMP_NEWSIZE) {
                resized = 1;
            } else if (cls == IDCMP_REFRESHWINDOW) {
                minimal_refresh(state, backend, ctx);
            } else if (cls == IDCMP_MOUSEBUTTONS && code == SELECTDOWN) {
                click = 1;
                break; /* its place is in x, y */
            }
        }
        if (done) {
            break;
        }
        if (resized) {
            tg_gui_amiga_measure_geometry(ctx);
            tg_gui_amiga_buffer_alloc(ctx);
            tg_gui_window_paint(state, backend);
        }
        if (click) {
            minimal_open_chat(state, backend,
                              tg_gui_hit_test(state, ctx->inner_w,
                                              ctx->inner_h, ctx->line_h, x,
                                              y));
        }
        /* INTUITICKS wake the loop while the window is active; a real client
           uses timer.device, which also wakes it when it is not. */
        if (time(0) - polled >= MINIMAL_POLL_SECONDS) {
            state->today =
                tg_gui_session_display_now() / TG_GUI_DAY_SECONDS + 1UL;
            if (tg_gui_session_tick(stdout)) {
                tg_gui_window_paint(state, backend);
            }
            polled = time(0);
        }
    }
}

int tg_gui_run_window(tg_gui_state *state)
{
    static tg_gui_amiga_ctx ctx; /* large: not on the stack */
    tg_gui_backend backend;
    struct ColorMap *cmap;
    struct TagItem tags[12];
    int n = 0;

    if (state == 0) {
        return 2;
    }
    if (state->mode != TG_GUI_MODE_CHAT || tg_gui_passcode_is_set()) {
        /* The chats stay behind the passcode: a front end that cannot ask
           for it must not run the startup task. */
        puts("The minimal front end has no login and no passcode screen.");
        return 2;
    }
    if (!tg_gui_amiga_open_core_libs()) {
        return 2;
    }
    tg_platform_break_own();
    tg_gui_frontend_load_prefs(state);
    tg_gui_frontend_fresh_state(state);
    memset(&ctx, 0, sizeof(ctx));
    ctx.state = state;
    ctx.photo_dither = state->photo_dither;

#define MINIMAL_TAG(t, d) (tags[n].ti_Tag = (t), tags[n++].ti_Data = (d))
    MINIMAL_TAG(WA_Title, TG_GUI_TAG("Amigram, minimal front end"));
    MINIMAL_TAG(WA_InnerWidth, 600);
    MINIMAL_TAG(WA_InnerHeight, 360);
    MINIMAL_TAG(WA_MinWidth, 320);
    MINIMAL_TAG(WA_MinHeight, 180);
    MINIMAL_TAG(WA_MaxWidth, (ULONG)~0);
    MINIMAL_TAG(WA_MaxHeight, (ULONG)~0);
    MINIMAL_TAG(WA_Flags, WFLG_CLOSEGADGET | WFLG_DRAGBAR | WFLG_DEPTHGADGET |
                              WFLG_SIZEGADGET | WFLG_SIZEBBOTTOM |
                              WFLG_SMART_REFRESH);
    MINIMAL_TAG(WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_NEWSIZE |
                              IDCMP_REFRESHWINDOW | IDCMP_MOUSEBUTTONS |
                              IDCMP_INTUITICKS);
    /* Not active until it has been painted: on MorphOS drawing while
       Intuition activates a window can freeze the machine. */
    MINIMAL_TAG(WA_Activate, FALSE);
    MINIMAL_TAG(TAG_DONE, 0);
#undef MINIMAL_TAG
    ctx.window = OpenWindowTagList(0, tags);
    if (ctx.window == 0) {
        tg_gui_amiga_close_core_libs();
        return 2;
    }
    ctx.rport = ctx.window->RPort;
    cmap = ctx.window->WScreen->ViewPort.ColorMap;
    tg_gui_photo_cache_begin(state->photo_cache_limit_mb);
    tg_gui_window_resolve_graphics_defaults(state, ctx.window);
    tg_gui_session_set_avatars(state->avatars_enabled);
    (void)tg_gui_skin_load(state);
    ctx.line_h = tg_gui_font_line_height(state,
                                         (int)ctx.rport->Font->tf_YSize);
    ctx.bitmap_text_compat = tg_gui_amiga_afa_text_compat();
    tg_gui_draw_arm_colors(&ctx, state, cmap);
    tg_gui_amiga_measure_geometry(&ctx);
    tg_gui_amiga_buffer_alloc(&ctx);
    tg_gui_backdrop_load(state, &ctx);
    tg_gui_draw_backend_init(&backend, &ctx);

    /* "Today" and "Yesterday", and the hour in the list for today's chats:
       our window looks again at every poll. */
    state->today = tg_gui_session_display_now() / TG_GUI_DAY_SECONDS + 1UL;
    tg_gui_window_paint(state, &backend);
    ActivateWindow(ctx.window);
    if (minimal_task != 0) {
        int (*task)(tg_gui_state *s) = minimal_task;

        minimal_task = 0;
        minimal_state = state;
        minimal_backend = &backend;
        (void)task(state); /* connects */
        minimal_state = 0;
        minimal_backend = 0;
        tg_gui_window_paint(state, &backend);
    }

    minimal_loop(state, &backend, &ctx);

    /* The bitmaps before the window they are friends of; the pens before the
       screen may go. */
    tg_gui_amiga_buffer_free(&ctx);
    tg_gui_amiga_release_pens(&ctx, cmap);
    tg_gui_amiga_close_cybergraphics();
    tg_gui_backdrop_free();
    CloseWindow(ctx.window);
    tg_gui_photo_cache_end();
    tg_gui_amiga_close_core_libs();
    return 0;
}
