/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A voice message recorded: see rec.h. The device serves one read at a time:
 * two waiting together share the samples between them (seen on a G5), so
 * each is asked for as soon as the one before is there, from its offset on.
 */

#include "rec.h"

#include <devices/ahi.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tg_opus.h"

#define REC_RATE 48000L
#define REC_READ 2400L                /* samples: 50 ms */
#define REC_RING (REC_READ * 20L * 8L) /* eight seconds */
#define REC_QUIET 12 /* steps without a sample: it does not record */
#define REC_PEAK 480L                 /* the samples of a step of the wave */
#define REC_PEAKS 90000L              /* fifteen minutes of them */

/* What the two processes share. The reader moves `put`, the window `got`;
   both only grow, by whole reads, and the ring holds a whole number of
   them. At 48 kHz they go round after a day. */
static struct {
    struct Task *owner;
    struct Process *reader;
    ULONG sigs; /* the reader began, or it is gone */
    volatile int begun;
    volatile int gone;
    volatile int error;
    volatile int stop;
    volatile unsigned long put;
    volatile unsigned long got;
    short *ring;
} rec_line;

static struct {
    int on;
    BYTE sig;
    tg_opus_writer *writer;
    unsigned short *peaks;
    long samples;
    int level;
    int quiet; /* steps since the last sample came */
    int paused;
} rec;

static void rec_reader(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct AHIRequest *io = 0;
    short *buf = (short *)AllocVec((ULONG)REC_READ * 2UL, MEMF_PUBLIC);
    int open = 0;

    if (port != 0) {
        io = (struct AHIRequest *)CreateIORequest(port,
                                                  sizeof(struct AHIRequest));
    }
    if (io != 0 && buf != 0) {
        io->ahir_Version = 4;
        open = OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT,
                          (struct IORequest *)io, 0) == 0;
    }
    rec_line.error = !open;
    if (open) {
        io->ahir_Std.io_Offset = 0;
        rec_line.begun = 1;
        Signal(rec_line.owner, rec_line.sigs);
    }
    while (open && !rec_line.stop) {
        unsigned long at = rec_line.put;

        io->ahir_Std.io_Command = CMD_READ;
        io->ahir_Std.io_Data = (APTR)buf;
        io->ahir_Std.io_Length = (ULONG)REC_READ * 2UL;
        io->ahir_Type = AHIST_M16S;
        io->ahir_Frequency = (ULONG)REC_RATE;
        io->ahir_Volume = 0x10000;
        io->ahir_Position = 0x8000;
        io->ahir_Link = 0;
        SendIO((struct IORequest *)io);
        while (CheckIO((struct IORequest *)io) == 0 && !rec_line.stop) {
            (void)Wait((1UL << port->mp_SigBit) | SIGBREAKF_CTRL_C);
        }
        if (CheckIO((struct IORequest *)io) == 0) {
            AbortIO((struct IORequest *)io);
            (void)WaitIO((struct IORequest *)io);
            break;
        }
        if (WaitIO((struct IORequest *)io) != 0) {
            rec_line.error = 1;
            break;
        }
        if (at - rec_line.got + (unsigned long)REC_READ <=
            (unsigned long)REC_RING) { /* else the window is stuck */
            CopyMem(buf, rec_line.ring + at % (unsigned long)REC_RING,
                    (ULONG)REC_READ * 2UL);
            rec_line.put = at + (unsigned long)REC_READ;
        }
    }
    if (open) {
        CloseDevice((struct IORequest *)io);
    }
    if (io != 0) {
        DeleteIORequest((struct IORequest *)io);
    }
    if (port != 0) {
        DeleteMsgPort(port);
    }
    FreeVec(buf);
    Forbid(); /* its code stays until it is really gone */
    rec_line.gone = 1;
    Signal(rec_line.owner, rec_line.sigs);
}

static void rec_wait_gone(void)
{
    Forbid();
    rec_line.stop = 1;
    if (!rec_line.gone) {
        Signal(&rec_line.reader->pr_Task, SIGBREAKF_CTRL_C);
    }
    Permit();
    while (!rec_line.gone) {
        (void)Wait(rec_line.sigs);
    }
}

void rec_drop(void)
{
    if (!rec.on) {
        return;
    }
    rec_wait_gone();
    FreeSignal(rec.sig);
    FreeVec(rec_line.ring);
    tg_opus_free(rec.writer);
    free(rec.peaks);
    memset(&rec, 0, sizeof(rec));
    memset(&rec_line, 0, sizeof(rec_line));
}

int rec_begin(void)
{
    rec_drop();
    memset(&rec_line, 0, sizeof(rec_line));
    rec.sig = AllocSignal(-1);
    if (rec.sig < 0) {
        return REC_NO_MEMORY;
    }
    rec.on = 1;
    rec_line.gone = 1; /* there is none yet */
    rec_line.owner = FindTask(0);
    rec_line.sigs = 1UL << rec.sig;
    rec_line.ring = (short *)AllocVec((ULONG)REC_RING * 2UL, MEMF_PUBLIC);
    rec.peaks =
        (unsigned short *)calloc((size_t)REC_PEAKS, sizeof(rec.peaks[0]));
    rec.writer = tg_opus_begin(REC_RATE);
    if (rec_line.ring == 0 || rec.peaks == 0 || rec.writer == 0) {
        rec_drop();
        return REC_NO_MEMORY;
    }
    rec_line.gone = 0;
    rec_line.reader = CreateNewProcTags(
        NP_CodeType, CODETYPE_PPC, NP_Entry, (ULONG)rec_reader, NP_Name,
        (ULONG) "Amigram voice", NP_Priority, 5, NP_PPCStackSize, 65536,
        TAG_DONE);
    if (rec_line.reader == 0) {
        rec_line.gone = 1;
        rec_drop();
        return REC_NO_MEMORY;
    }
    while (!rec_line.begun && !rec_line.gone) {
        (void)Wait(rec_line.sigs);
    }
    if (rec_line.gone) {
        rec_drop();
        return REC_NO_AHI;
    }
    return REC_OK;
}

void rec_pause(int on)
{
    if (rec.on) { /* what came before it is still said */
        (void)rec_step();
    }
    rec.paused = rec.on && on;
}

int rec_paused(void)
{
    return rec.paused;
}

int rec_step(void)
{
    long loud = 0L;

    if (!rec.on) {
        return REC_OK;
    }
    rec.quiet = rec_line.got != rec_line.put ? 0 : rec.quiet + 1;
    if (rec.paused) { /* the device goes on: it is thrown away */
        rec_line.got = rec_line.put;
    }
    while (rec_line.got != rec_line.put &&
           rec.samples < REC_PEAKS * REC_PEAK) {
        const short *pcm =
            rec_line.ring + rec_line.got % (unsigned long)REC_RING;
        long k;

        for (k = 0L; k < REC_READ; ++k) {
            long v = pcm[k] < 0 ? -(long)pcm[k] : (long)pcm[k];
            unsigned short *peak = &rec.peaks[(rec.samples + k) / REC_PEAK];

            v = v > 32767L ? 32767L : v;
            loud = v > loud ? v : loud;
            *peak = v > (long)*peak ? (unsigned short)v : *peak;
        }
        if (!tg_opus_write(rec.writer, pcm, REC_READ)) {
            rec_drop();
            return REC_NO_MEMORY;
        }
        rec.samples += REC_READ;
        rec_line.got += (unsigned long)REC_READ;
    }
    rec.level = (int)(loud * 100L / 32767L);
    if (rec_line.error || rec.quiet > REC_QUIET) {
        rec_drop();
        return REC_NO_AHI;
    }
    return REC_OK;
}

int rec_on(void)
{
    return rec.on;
}

unsigned long rec_tenths(void)
{
    return (unsigned long)(rec.samples / (REC_RATE / 10L));
}

int rec_level(void)
{
    return rec.level;
}

int rec_end(const char *path, unsigned char *wave, unsigned long *wave_len)
{
    const unsigned char *data;
    unsigned long len = 0UL;
    FILE *f;
    int rc;

    if (!rec.on) {
        return REC_SHORT;
    }
    rec_wait_gone();
    rc = rec_step(); /* the last of it */
    if (rc != REC_OK) {
        return rc;
    }
    if (rec.samples < REC_RATE) {
        rec_drop();
        return REC_SHORT;
    }
    *wave_len =
        waves_make(rec.peaks, (int)(rec.samples / REC_PEAK), wave);
    data = tg_opus_end(rec.writer, &len);
    rc = data == 0 ? REC_NO_MEMORY : REC_NOT_WRITTEN;
    f = data != 0 ? fopen(path, "wb") : 0;
    if (f != 0) {
        if (fwrite(data, 1U, (size_t)len, f) == (size_t)len) {
            rc = REC_OK;
        }
        if (fclose(f) != 0) {
            rc = REC_NOT_WRITTEN;
        }
    }
    rec_drop();
    return rc;
}
