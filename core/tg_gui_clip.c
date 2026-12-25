/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The system clipboard for the window client: see tg_gui_clip.h.
 */

#include "tg_gui_draw.h" /* the Amiga headers, set up for every system */

#if defined(TG_GUI_AMIGA)

#include <devices/clipboard.h>

#include <stdlib.h>
#include <string.h>

#include "tg_gui_clip.h"

/* ---- clipboard.device, zero-dep IFF-FTXT ---------------------------------
   Copy/paste for issue #5. The IFF is built and parsed BY HAND (FORM/FTXT/
   CHRS) with explicit big-endian 32-bit sizes: IFF is big-endian on the
   clipboard while the AROS lanes are little-endian CPUs. Unit 0, the one
   every Amiga clipboard tool shares. */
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
int tg_gui_clip_write_text(const char *text)
{
    static char expanded[TG_GUI_INPUT_MAX + 512];
    unsigned long size;
    char *large;
    int ok = 0;

    if (text == 0) {
        return 0;
    }
    tg_gui_emoji_expand_pairs(expanded, sizeof(expanded), text);
    if (strlen(expanded) + 1UL < sizeof(expanded)) {
        return tg_gui_clip_write_text_raw(expanded);
    }
    /* it may have been cut short: several messages copied together */
    size = (unsigned long)strlen(text) * 2UL + 2048UL;
    large = (char *)malloc((size_t)size);
    if (large != 0) {
        tg_gui_emoji_expand_pairs(large, size, text);
        ok = strlen(large) + 1UL < size && tg_gui_clip_write_text_raw(large);
        free(large);
    }
    return ok;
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

#if defined(TG_GUI_DEVICES_APART)
int tg_gui_clip_write_form(const unsigned char *form, unsigned long size)
{
    struct MsgPort *port;
    struct IOClipReq *io = tg_gui_clip_open(&port);
    int ok;

    if (io == 0) {
        return 0;
    }
    io->io_Offset = 0;
    io->io_ClipID = 0;
    io->io_Command = CMD_WRITE;
    io->io_Data = (STRPTR)form;
    io->io_Length = (LONG)size;
    ok = DoIO((struct IORequest *)io) == 0;
    io->io_Command = CMD_UPDATE;
    ok = DoIO((struct IORequest *)io) == 0 && ok;
    tg_gui_clip_close(io, port);
    return ok;
}
#endif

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

/* 0.9 step 12: 1 when the clipboard holds a picture (FORM ILBM). */
int tg_gui_clip_has_picture(void)
{
    static unsigned char sink[512];
    struct MsgPort *port;
    struct IOClipReq *io;
    unsigned char hdr[12];
    int picture = 0;

    io = tg_gui_clip_open(&port);
    if (io == 0) {
        return 0;
    }
    io->io_Offset = 0;
    io->io_ClipID = 0;
    if (tg_gui_clip_read(io, hdr, 12UL) == 12L &&
        memcmp(hdr, "FORM", 4) == 0 && memcmp(hdr + 8, "ILBM", 4) == 0) {
        picture = 1;
    }
    /* a read past the end tells the device the clip is let go */
    io->io_Offset = 0x7ffffff0L;
    while (tg_gui_clip_read(io, sink, sizeof(sink)) > 0L) {
    }
    tg_gui_clip_close(io, port);
    return picture;
}

static unsigned long tg_gui_clip_left = 0UL;

unsigned long tg_gui_clip_text_left(void)
{
    return tg_gui_clip_left;
}

/* Reads the first CHRS chunk of a FORM FTXT clip into out (NUL-terminated).
   Returns the number of bytes copied (0 = empty clip / not text). */
unsigned long tg_gui_clip_read_text(char *out, unsigned long out_size)
{
    struct MsgPort *port;
    struct IOClipReq *io;
    unsigned char hdr[12];
    unsigned long copied = 0;

    tg_gui_clip_left = 0UL;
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
                    tg_gui_clip_left = clen - want;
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
