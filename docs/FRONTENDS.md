<!--
Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
Author: Michele Dipace (@kaffeine1)
SPDX-License-Identifier: GPL-3.0-or-later
-->

# Writing another front end

The window client is built on Intuition and GadTools, on purpose: it needs
nothing installed and runs on every Amiga system. The MUI client for
MorphOS stands beside it (see the end of this page), and one on ReAction
or another toolkit can too, on the same Telegram code.
This page says where the cut is and what you get for free.

## The pieces

| Piece | Files | Yours to write? |
|---|---|---|
| Telegram: protocol, session, chat list, transfers | `tg_gui_session.h` | no |
| The model: what is on show | `tg_gui_state` in `tg_gui.h` | no |
| Layout, hit testing, scrolling, text wrap | `tg_gui.c` | no |
| Drawing on a RastPort: text, emoji, avatars, photos, stickers, skins | `tg_gui_draw.c`, `tg_gui_draw.h` | no |
| Clipboard | `tg_gui_clip.c`, `tg_gui_clip.h` | no |
| Opening a saved file, playing it, keeping a photo | `tg_gui_open.c`, `tg_gui_open.h` | no |
| Settings read from `data/` | `tg_gui_frontend_load_prefs()` | no |
| Window, menus, dialogs, keyboard, event loop | your file | **yes** |

Our own front end is `core/tg_gui_window.c`. The smallest one that shows a
live Telegram is `examples/tg_gui_frontend_minimal.c`: read that first.

## Choosing one

One front end is linked in. The makefiles take its source from
`GUI_FRONTEND_SRC`:

```sh
make -f Makefile.amigaos4 GUI_FRONTEND_SRC=examples/tg_gui_frontend_minimal.c
```

Several files, with a space between them, work too.

## What it provides

The functions of `include/tg_gui_frontend.h`, five of them:

- `tg_gui_run_window()`: opens the window, runs it, closes it;
- `tg_gui_window_set_startup()`: keeps the task that connects, to run once
  after the first paint;
- `tg_gui_window_startup_status()`: shows how that task is getting on;
- `tg_gui_window_start_iconified()`: starts on the AppIcon (may do nothing);
- `tg_gui_window_after_update_wait()`: waits for the program that installed
  an update (return 1 if yours installs none).

The header lists four more, about the caches. `tg_gui_draw.c` has them, so
they are yours only if you draw everything yourself.

## The order of things

1. `tg_gui_amiga_open_core_libs()`, `tg_platform_break_own()`,
   `tg_gui_frontend_load_prefs()`, `tg_gui_frontend_fresh_state()`.
2. Open the window, **not active**. On MorphOS, drawing while Intuition
   activates a window can freeze the machine.
3. `tg_gui_photo_cache_begin()`, `tg_gui_window_resolve_graphics_defaults()`
   and `tg_gui_skin_load()`; then the font, and `ctx.line_h` from it.
4. `tg_gui_draw_arm_colors()`, the area to paint,
   `tg_gui_amiga_buffer_alloc()`, `tg_gui_draw_backend_init()`.
5. `state->today` from `tg_gui_session_display_now()`, so that the dates can
   say "Today"; `tg_gui_window_paint()`, then activate the window.
6. The startup task. **With a passcode set (`tg_gui_passcode_is_set()`), ask
   for it before this step**, or do not go on: the task reads the chats.
7. The event loop. Call `tg_gui_session_tick()` every two or three seconds
   from a timer, and repaint when it returns 1.
8. On the way out: buffer, pens, cybergraphics, background, window, photo
   cache, libraries, in that order.

## Inside a gadget

The drawing goes to one rectangle of a window: `ctx.origin_x`,
`ctx.origin_y`, `ctx.inner_w` and `ctx.inner_h`. Set them from the box of a
ReAction `space.gadget`, or from the inner box of a MUI custom class,
instead of calling `tg_gui_amiga_measure_geometry()`, and call
`tg_gui_amiga_buffer_alloc()` again when the box changes size. Take
`origin_x` and `origin_y` off the mouse position before
`tg_gui_hit_test()`.

The paint functions lock the window's layer themselves. Where the toolkit
calls you with the layer locked already (a refresh between `BeginRefresh()`
and `EndRefresh()`), copy the buffer to the window instead, as the minimal
front end does.

Today the renderer paints the whole client: chat list, messages, composer
and status bar. To put a native list or text field in place of one of
them, that part has to be left out of `tg_gui_paint()`. This has not been
done yet. Say what you need in an issue before you copy the renderer.

## Working with us

A front end lives best in this repository, beside ours: it then gets every
protocol fix and new Telegram feature with no porting. Work in a fork and
send pull requests to `main`.

1. **Open an issue first.** Say which toolkit and systems you aim at, and
   which parts you want native: the chat list, the text field, the menus,
   the settings.
2. **Keep to a directory of your own**, such as `frontends/reaction/`, and
   touch `core/` as little as you can.
3. **Start small.** A good first pull request is a window that lists the
   chats and shows the messages, like the minimal example. Then one pull
   request for each feature.
4. **Ask for the shared parts.** When you need something that is still in
   our window (see below), say so in the issue and we will move it out.
   Doing it in your fork would clash with our own work on that file.

The Intuition client stays the standard one and needs nothing installed; a
front end on a toolkit is a program built beside it. While it is young it
is not part of our release packages. Its files carry their author's name.

To run it you need an `api_id` and an `api_hash` of your own, free from
<https://my.telegram.org>. Put them in `data/telegram-api.txt`, the id on
the first line and the hash on the second. Never commit that file, nor
`telegram-auth.bin`, which is the key to the account. A second Telegram
account for the tests is a good idea.

[CONTRIBUTING.md](../CONTRIBUTING.md) has the commands for the fork and the
pull request, step by step, and the checks to run before you send one.

## Still in our window

Some of `core/tg_gui_window.c` is not about Intuition and will move out
when a second front end needs it: the login steps, the queue of files to
send, playing voice messages, the ARexx port, the photo viewer, the notices
and the actions behind the settings. For now, read them there.

## Rules

- `tg_gui_state` is large, and so is `tg_gui_amiga_ctx`: never on the stack.
- One thread. The session, the caches and the pens are not reentrant.
- Paint only what changed. The window has to stay usable on a 68k.
- The program is under the GNU GPL, version 3 or later, and so is a front
  end linked into it.
- If you publish your own client, give it a name of its own, so that
  reports reach the right place.

## The MUI client

`frontends/mui` is Amigram for MorphOS, a program of its own. It takes the
Telegram side from `tg_gui_session.h` and nothing of the shared layout and
drawing: it draws by itself in one MUI class (`amui.c`), and the files
beside it know nothing of MUI, so that `host_preview.c` can test and draw
them on a PC.

What only it needs in the shared code is compiled with
`TG_GUI_DEVICES_APART` and `TG_GUI_SEARCH_APART`; without them nothing of
it is in the other programs. Its version is in `include/tg_version_mui.h`,
and its texts stand between `;;mui` and `;;all` in `locale/amigram.cd`.

```sh
sh scripts/mui-ffmpeg.sh    # FFmpeg's decoders, once
sh scripts/mui-morphos.sh   # build/amui/Amigram, for MorphOS
sh scripts/mui-preview.sh   # the tests and the pictures, on a PC
sh scripts/mui-package.sh   # the drawer and the archive
```
