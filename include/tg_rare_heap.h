/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TG_RARE_HEAP_H
#define TG_RARE_HEAP_H

/* Big buffers that a function needs only now and then (reading a photo's
   head, an upload, the TUI's scrollback, the crypto bench). On the 68k they
   come from the heap while they are in use: held from load time they made
   the GUI too big for an A1200 with 8 MB of fast. The other lanes have the
   memory and keep them static, as they were. The host build can turn the
   68k way on (-DTG_RARE_ON_HEAP=1) so ASan watches those buffers too. */
#ifndef TG_RARE_ON_HEAP
#if defined(__m68k__)
#define TG_RARE_ON_HEAP 1
#else
#define TG_RARE_ON_HEAP 0
#endif
#endif

#endif /* TG_RARE_HEAP_H */
