/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "tg_notify.h"
#include "tg_platform.h"
#include <stdio.h>
#include <string.h>

/* ---- 1.0: a voice message heard in the window (see tg_notify.h) ----
   The ring is plain C, the same on every system, so the host's self-test
   runs it: the Opus decoder's 48 kHz frames come in, downmixed to mono
   and halved to 24 kHz by averaging each pair, and go out in blocks of
   `block` samples, at most `queue_max` of them with the sound device. A
   block is, in order from `head`: with the device (`queued`), decoded
   (`ready`), then the one being filled. */
#define TG_VOICE_RATE 24000UL
#define TG_VOICE_BLOCK 12000 /* samples of 24 kHz: half a second */
/* What a real Amiga uses: two seconds a block, two blocks with ahi.device,
   one linked to the other (AHI's double buffering: a longer chain of
   linked requests stopped dead on a Vampire). Four seconds of sound in
   hand, more than the window's loop is away during a slow repaint (2.9 s
   seen on a Vampire with a large window). */
#define TG_VOICE_BLOCK_LONG 48000
#define TG_VOICE_BLOCKS_MAX 64
#define TG_VOICE_QUEUE_MAX 2

/* 1 when the file is Ogg Opus (its first page names OpusHead): what a
   Telegram voice message is, and what Reggae on MorphOS has no decoder
   for. */
int tg_voice_file_is_opus(const char *path)
{
    unsigned char b[128];
    size_t n;
    size_t i;
    FILE *f;

    if (path == 0 || (f = fopen(path, "rb")) == 0) {
        return 0;
    }
    n = fread(b, 1U, sizeof(b), f);
    fclose(f);
    if (n < 36U || memcmp(b, "OggS", 4U) != 0) {
        return 0;
    }
    for (i = 0U; i + 8U <= n; ++i) {
        if (memcmp(b + i, "OpusHead", 8U) == 0) {
            return 1;
        }
    }
    return 0;
}

/* The ring serves AmigaOS 3's player (below) and the self-test; a build
   with neither leaves it out, and a build without self-tests leaves out
   the test's 100 KB of samples. */
#if !defined(TG_NO_SELFTEST) || \
    (defined(__amigaos3__) && !defined(TG_LOWMEM))
#define TG_VOICE_RING 1
#endif

#if defined(TG_VOICE_RING)
typedef struct tg_voice_ring {
    short *pcm; /* blocks * block samples */
    long block; /* samples of a block */
    int blocks;
    int len[TG_VOICE_BLOCKS_MAX];
    int head;
    int queued;
    int ready;
    int fill_pos;  /* samples in the block being filled */
    int prebuffer; /* decoded blocks wanted before the sound starts */
    int queue_max; /* blocks with the device at once */
    int started;
    int done;      /* the decoder has given all it has */
    int odd;       /* a 48 kHz sample waits for its pair */
    long odd_sum;
} tg_voice_ring;

static void tg_voice_ring_init(tg_voice_ring *r, short *pcm, int blocks,
                               int prebuffer)
{
    memset(r, 0, sizeof(*r));
    r->pcm = pcm;
    r->blocks = blocks;
    r->prebuffer = prebuffer < 1 ? 1 : (prebuffer > blocks ? blocks
                                                            : prebuffer);
    r->queue_max = 2;
    r->block = TG_VOICE_BLOCK;
}

/* How many 48 kHz frames the ring still takes. */
static long tg_voice_ring_room48(const tg_voice_ring *r)
{
    long samples = (long)(r->blocks - r->queued - r->ready) *
                       r->block -
                   (long)r->fill_pos;

    return samples <= 0L ? 0L : samples * 2L - (long)r->odd;
}

/* `frames` frames of `channels` interleaved samples; the caller keeps
   within tg_voice_ring_room48. */
static void tg_voice_ring_push(tg_voice_ring *r, const short *in,
                               long frames, int channels)
{
    long i;

    for (i = 0L; i < frames; ++i) {
        long v = (long)in[i * (long)channels];
        int fb;

        if (channels > 1) {
            v = (v + (long)in[i * (long)channels + 1L]) / 2L;
        }
        if (!r->odd) {
            r->odd_sum = v;
            r->odd = 1;
            continue;
        }
        r->odd = 0;
        if (r->queued + r->ready >= r->blocks) {
            return; /* full: never past the block the device plays */
        }
        fb = (r->head + r->queued + r->ready) % r->blocks;
        r->pcm[(long)fb * r->block + r->fill_pos] =
            (short)((r->odd_sum + v) / 2L);
        if (++r->fill_pos == r->block) {
            r->len[fb] = (int)r->block;
            ++r->ready;
            r->fill_pos = 0;
        }
    }
}

/* The decoder has no more: the part block counts as decoded. */
static void tg_voice_ring_finish(tg_voice_ring *r)
{
    if (r->fill_pos > 0 && r->queued + r->ready < r->blocks) {
        int fb = (r->head + r->queued + r->ready) % r->blocks;

        r->len[fb] = r->fill_pos;
        ++r->ready;
    }
    r->fill_pos = 0;
    r->odd = 0;
    r->done = 1;
}

/* The next block for the sound device, or -1: none decoded, the device
   has enough, or the sound waits for the ring to fill (at the start, and
   again when the decoder fell behind). */
static int tg_voice_ring_take(tg_voice_ring *r)
{
    int b;

    if (r->ready == 0 || r->queued >= r->queue_max) {
        return -1;
    }
    if (!r->started) {
        if (!r->done && r->ready < r->prebuffer) {
            return -1; /* the prebuffer is at most the ring: it fills */
        }
        r->started = 1;
    }
    b = (r->head + r->queued) % r->blocks;
    --r->ready;
    ++r->queued;
    return b;
}

/* The oldest block with the device has been heard. */
static void tg_voice_ring_played(tg_voice_ring *r)
{
    if (r->queued <= 0) {
        return;
    }
    --r->queued;
    r->head = (r->head + 1) % r->blocks;
    if (r->queued == 0 && r->ready == 0 && !r->done) {
        r->started = 0; /* ran dry: fill again before the sound goes on */
    }
}

static int tg_voice_ring_over(const tg_voice_ring *r)
{
    return r->done && r->queued == 0 && r->ready == 0;
}
#endif /* TG_VOICE_RING */

#if !defined(TG_NO_SELFTEST)

/* Feeds `frames` 48 kHz frames of a ramp (sample i of the message is i,
   both channels) as a decoder would, as far as the ring takes them. */
static long tg_voice_test_feed(tg_voice_ring *r, long *next, long frames,
                               int channels)
{
    static short chunk[2 * 960];
    long fed = 0L;

    while (fed < frames) {
        long n = frames - fed;
        long room = tg_voice_ring_room48(r);
        long i;

        if (n > 960L) {
            n = 960L;
        }
        if (n > room) {
            n = room;
        }
        if (n <= 0L) {
            break;
        }
        for (i = 0L; i < n; ++i) {
            short v = (short)((*next + i) % 30000L);

            chunk[i * channels] = v;
            if (channels > 1) {
                chunk[i * channels + 1] = v;
            }
        }
        tg_voice_ring_push(r, chunk, n, channels);
        *next += n;
        fed += n;
    }
    return fed;
}

int tg_voice_self_test(void)
{
    static short pcm[4 * TG_VOICE_BLOCK];
    tg_voice_ring r;
    long next = 0L;
    long fed;
    int b;

    /* A block of another length is filled and closed at its length. */
    tg_voice_ring_init(&r, pcm, 4, 4);
    r.block = 100L;
    (void)tg_voice_test_feed(&r, &next, 300L, 1);
    if (r.ready != 1 || r.len[0] != 100 || r.fill_pos != 50 ||
        tg_voice_ring_room48(&r) != 2L * (3L * 100L - 50L)) {
        puts("voice self-test: a block of 100 samples");
        return 2;
    }
    next = 0L;

    /* A 68020: the whole ring first. 3.5 blocks of stereo: nothing goes
       before the end, then the blocks in order, two at a time, the last
       one half long, each sample the mean of its pair. */
    tg_voice_ring_init(&r, pcm, 4, 4);
    fed = tg_voice_test_feed(&r, &next, 7L * TG_VOICE_BLOCK, 2);
    if (fed != 7L * TG_VOICE_BLOCK || r.ready != 3 ||
        r.fill_pos != TG_VOICE_BLOCK / 2 || tg_voice_ring_take(&r) != -1) {
        puts("voice self-test: the ring before the end");
        return 2;
    }
    tg_voice_ring_finish(&r);
    if (r.ready != 4 || r.len[3] != TG_VOICE_BLOCK / 2 ||
        tg_voice_ring_room48(&r) != 0L ||
        pcm[5] != (short)((10 + 11) / 2) ||
        pcm[TG_VOICE_BLOCK + 1] !=
            (short)(((2L * TG_VOICE_BLOCK + 2L) +
                     (2L * TG_VOICE_BLOCK + 3L)) / 2L)) {
        puts("voice self-test: the ring's samples");
        return 2;
    }
    if (tg_voice_ring_take(&r) != 0 || tg_voice_ring_take(&r) != 1 ||
        tg_voice_ring_take(&r) != -1) {
        puts("voice self-test: two blocks with the device");
        return 2;
    }
    tg_voice_ring_played(&r);
    if (tg_voice_ring_take(&r) != 2 || tg_voice_ring_over(&r)) {
        puts("voice self-test: the next block after one heard");
        return 2;
    }
    tg_voice_ring_played(&r);
    tg_voice_ring_played(&r);
    if (tg_voice_ring_take(&r) != 3) {
        puts("voice self-test: the last block");
        return 2;
    }
    tg_voice_ring_played(&r);
    if (!tg_voice_ring_over(&r)) {
        puts("voice self-test: the end not seen");
        return 2;
    }

    /* A 68040: one second in, then the sound; a decoder that falls behind
       stops it until a second is there again, and a mono stream fills
       the ring as a stereo one does. */
    next = 0L;
    tg_voice_ring_init(&r, pcm, 4, 2);
    (void)tg_voice_test_feed(&r, &next, 2L * TG_VOICE_BLOCK, 1);
    if (tg_voice_ring_take(&r) != -1) {
        puts("voice self-test: started before a second was there");
        return 2;
    }
    (void)tg_voice_test_feed(&r, &next, 2L * TG_VOICE_BLOCK, 1);
    if ((b = tg_voice_ring_take(&r)) != 0 || tg_voice_ring_take(&r) != 1) {
        puts("voice self-test: not started after a second");
        return 2;
    }
    tg_voice_ring_played(&r);
    tg_voice_ring_played(&r);
    if (r.started || tg_voice_ring_room48(&r) != 8L * TG_VOICE_BLOCK) {
        puts("voice self-test: a dry ring did not wait");
        return 2;
    }
    (void)tg_voice_test_feed(&r, &next, 2L * TG_VOICE_BLOCK, 1);
    if (tg_voice_ring_take(&r) != -1) {
        puts("voice self-test: went on with half a second");
        return 2;
    }
    (void)tg_voice_test_feed(&r, &next, 2L * TG_VOICE_BLOCK, 1);
    if (tg_voice_ring_take(&r) != 2) {
        puts("voice self-test: did not go on after a second");
        return 2;
    }
    /* a deeper queue takes as many blocks as it allows */
    r.queue_max = 3;
    (void)tg_voice_test_feed(&r, &next, 2L * TG_VOICE_BLOCK, 1);
    if (tg_voice_ring_take(&r) != 3 || tg_voice_ring_take(&r) != 0 ||
        tg_voice_ring_take(&r) != -1 || r.queued != 3) {
        puts("voice self-test: a queue of three");
        return 2;
    }
    tg_voice_ring_played(&r);
    tg_voice_ring_played(&r);
    tg_voice_ring_played(&r);
    r.queue_max = 2;
    next = 0L;
    tg_voice_ring_init(&r, pcm, 4, 2);
    (void)tg_voice_test_feed(&r, &next, 4L * TG_VOICE_BLOCK, 1);
    (void)tg_voice_ring_take(&r);
    /* full: the block with the device is never written over */
    fed = tg_voice_test_feed(&r, &next, 20L * TG_VOICE_BLOCK, 1);
    if (r.queued + r.ready != 4 || tg_voice_ring_room48(&r) != 0L ||
        fed != 2L * 2L * TG_VOICE_BLOCK) {
        printf("voice self-test: a full ring took %ld frames\n", fed);
        return 2;
    }
    /* a decoder that ignores the room still never writes over the
       block the device plays */
    {
        static short loud[2 * 960];
        short heard = pcm[(long)r.head * TG_VOICE_BLOCK + 7L];
        int k;

        for (k = 0; k < 2 * 960; ++k) {
            loud[k] = 31000;
        }
        tg_voice_ring_push(&r, loud, 960L, 2);
        if (pcm[(long)r.head * TG_VOICE_BLOCK + 7L] != heard ||
            r.queued + r.ready != 4 || r.fill_pos != 0) {
            puts("voice self-test: wrote over the block being heard");
            return 2;
        }
    }
    return 0;
}
#endif /* !TG_NO_SELFTEST */

#if (defined(__amigaos3__) || defined(__amigaos4__) || \
     defined(__MORPHOS__) || defined(__AROS__)) && !defined(TG_LOWMEM)

#ifndef __USE_INLINE__
#define __USE_INLINE__
#endif
#include <exec/types.h>
#include <exec/io.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <utility/tagitem.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/soundclass.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/datatypes.h>
#if defined(__amigaos3__)
#include <devices/audio.h>
#include <clib/alib_protos.h>
#endif
#if defined(__amigaos4__)
#include <exec/exectags.h>
#include <dos/obsolete.h>
#endif
#if defined(__MORPHOS__)
#include <exec/system.h>
#endif
#if defined(__AROS__)
#include <datatypes/soundclassext.h>
#define TG_NOTIFY_TAG(p) ((IPTR)(p))
#else
#define TG_NOTIFY_TAG(p) ((ULONG)(p))
#endif

/* Why a file was not heard, or the chime, for the debug log. */
static const char *tg_notify_sound_reason = "";

/* Opened only while a sound file plays (tg_notify_sound_start/stop). */
struct Library *DataTypesBase = 0;
#if defined(__amigaos4__)
struct DataTypesIFace *IDataTypes = 0;
#endif

#if defined(__has_include)
#if __has_include(<devices/ahi.h>)
#define TG_NOTIFY_HAVE_AHI_H 1
#endif
#endif
#if defined(TG_NOTIFY_HAVE_AHI_H)
#include <devices/ahi.h>
#else
/* No AHI header in this SDK (the AmigaOS 3 NDK, the Raspberry Pi AROS):
   the request as devices/ahi.h defines it, for the systems where AHI is
   installed all the same. */
#define AHINAME "ahi.device"
#define AHI_DEFAULT_UNIT 0U
#define AHIST_M8S 0UL
#define AHIST_M16S 1UL
#define AHIST_S8S 2UL
#define AHIST_S16S 3UL
typedef LONG Fixed;
struct AHIRequest {
    struct IOStdReq ahir_Std;
    UWORD ahir_Version;
    UWORD ahir_Pad1;
#if defined(__AROS__)
    IPTR ahir_Private[2];
#else
    ULONG ahir_Private[2];
#endif
    ULONG ahir_Type;
    ULONG ahir_Frequency;
    Fixed ahir_Volume;
    Fixed ahir_Position;
    struct AHIRequest *ahir_Link;
};
#endif
static struct MsgPort *tg_notify_chime_port(void)
{
#if defined(__amigaos4__)
    return (struct MsgPort *)AllocSysObjectTags(ASOT_PORT, TAG_END);
#else
    return CreateMsgPort();
#endif
}

static void tg_notify_chime_port_free(struct MsgPort *port)
{
#if defined(__amigaos4__)
    FreeSysObject(ASOT_PORT, port);
#else
    DeleteMsgPort(port);
#endif
}

static struct IORequest *tg_notify_chime_request(struct MsgPort *port,
                                              ULONG size)
{
#if defined(__amigaos4__)
    return (struct IORequest *)AllocSysObjectTags(
        ASOT_IOREQUEST, ASOIOR_Size, size, ASOIOR_ReplyPort, port, TAG_END);
#else
    return CreateIORequest(port, size);
#endif
}

static void tg_notify_chime_request_free(struct IORequest *io)
{
#if defined(__amigaos4__)
    FreeSysObject(ASOT_IOREQUEST, io);
#else
    DeleteIORequest(io);
#endif
}

/* The chime is sent, never waited for. On an AmigaOS 4 machine ahi.device
   once kept a chime for good, and the DoIO that played it froze the whole
   window with it, Ctrl-C included, until the reboot (2026-11-19, found by
   the freeze build's watchdog). Now the request is reaped by
   tg_notify_sound_poll as soon as it is back; after a few seconds it is
   aborted, and one the device never gives back is left to it rather than
   waited for. */
#define TG_NOTIFY_CHIME_GIVE_UP 150L /* ticks: three seconds at 50 Hz */

typedef struct tg_notify_chime_io {
    struct MsgPort *port;
    struct IORequest *io; /* 0: no chime out */
    signed char *wave;
    int chip;             /* the wave is chip RAM from AllocMem (Paula) */
    int aborted;
    struct DateStamp sent;
} tg_notify_chime_io;

static tg_notify_chime_io tg_notify_chime_out;
static const char *tg_notify_chime_news = 0; /* one line for the log */

static long tg_notify_ticks_since(const struct DateStamp *then)
{
    struct DateStamp now;

    DateStamp(&now);
    return (now.ds_Days - then->ds_Days) * 24L * 60L * 60L *
               TICKS_PER_SECOND +
           (now.ds_Minute - then->ds_Minute) * 60L * TICKS_PER_SECOND +
           (now.ds_Tick - then->ds_Tick);
}

static void tg_notify_chime_wave_free(signed char *wave, int chip)
{
    if (wave == 0) {
        return;
    }
#if defined(__amigaos3__)
    if (chip) {
        FreeMem(wave, (ULONG)TG_NOTIFY_CHIME_LENGTH);
        return;
    }
#else
    (void)chip;
#endif
    FreeVec(wave);
}

/* The chime came back: the device, the request and the wave go. */
static void tg_notify_chime_release(void)
{
    tg_notify_chime_io *c = &tg_notify_chime_out;

    (void)WaitIO(c->io); /* already back: returns at once */
    CloseDevice(c->io);
    tg_notify_chime_request_free(c->io);
    tg_notify_chime_port_free(c->port);
    tg_notify_chime_wave_free(c->wave, c->chip);
    memset(c, 0, sizeof(*c));
}

/* Collects a chime that is back, aborts one held too long. At the exit it
   waits a second at most; a request still out after that stays with the
   device, with its port, its wave and the device open: freeing them under
   the device would be worse than the few bytes left behind, and the port
   no longer signals this task, which is going. */
static void tg_notify_chime_reap(int at_exit)
{
    tg_notify_chime_io *c = &tg_notify_chime_out;
    int i;

    if (c->io == 0) {
        return;
    }
    if (CheckIO(c->io) != 0) {
        tg_notify_chime_release();
        return;
    }
    if (!c->aborted &&
        (at_exit || tg_notify_ticks_since(&c->sent) >= TG_NOTIFY_CHIME_GIVE_UP ||
         tg_notify_ticks_since(&c->sent) < 0L)) {
        AbortIO(c->io);
        c->aborted = 1;
        tg_notify_chime_news =
            "chime still with the sound device after 3 s: aborted, not "
            "waited for";
    }
    if (!at_exit) {
        return;
    }
    for (i = 0; i < 10 && CheckIO(c->io) == 0; ++i) {
        Delay(TICKS_PER_SECOND / 10);
    }
    if (CheckIO(c->io) != 0) {
        tg_notify_chime_release();
        return;
    }
    c->port->mp_Flags = PA_IGNORE;
    memset(c, 0, sizeof(*c));
}

/* 1 when the chime went to ahi.device; the request then owns the wave. */
static int tg_notify_chime_ahi(signed char *wave)
{
    struct MsgPort *port;
    struct AHIRequest *ahi;

    port = tg_notify_chime_port();
    if (port == 0) {
        return 0;
    }
    ahi = (struct AHIRequest *)tg_notify_chime_request(
        port, (ULONG)sizeof(struct AHIRequest));
    if (ahi == 0) {
        tg_notify_chime_port_free(port);
        return 0;
    }
    ahi->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT,
                   (struct IORequest *)ahi, 0) != 0) {
        tg_notify_chime_request_free((struct IORequest *)ahi);
        tg_notify_chime_port_free(port);
        return 0;
    }
    ahi->ahir_Std.io_Command = CMD_WRITE;
    ahi->ahir_Std.io_Data = (APTR)wave;
    ahi->ahir_Std.io_Length = (ULONG)TG_NOTIFY_CHIME_LENGTH;
    ahi->ahir_Std.io_Offset = 0;
    ahi->ahir_Type = AHIST_M8S;
    ahi->ahir_Frequency = (ULONG)TG_NOTIFY_CHIME_RATE;
    ahi->ahir_Volume = 0xC000;   /* three quarters */
    ahi->ahir_Position = 0x8000; /* centre */
    ahi->ahir_Link = 0;
    SendIO((struct IORequest *)ahi);
    tg_notify_chime_out.port = port;
    tg_notify_chime_out.io = (struct IORequest *)ahi;
    tg_notify_chime_out.wave = wave;
    tg_notify_chime_out.chip = 0;
    tg_notify_chime_out.aborted = 0;
    DateStamp(&tg_notify_chime_out.sent);
    return 1;
}

#if defined(__amigaos3__)
/* Paula: one free channel of any side, the wave in chip RAM. No waiting
   for a channel either: with all four taken the open fails at once
   (ADIOF_NOWAIT) and the caller beeps instead. */
static int tg_notify_chime_paula(signed char *wave)
{
    static UBYTE channels[] = { 1, 8, 2, 4 };
    struct MsgPort *port;
    struct IOAudio *audio;

    port = tg_notify_chime_port();
    if (port == 0) {
        return 0;
    }
    audio = (struct IOAudio *)tg_notify_chime_request(
        port, (ULONG)sizeof(struct IOAudio));
    if (audio == 0) {
        tg_notify_chime_port_free(port);
        return 0;
    }
    audio->ioa_Request.io_Message.mn_Node.ln_Pri = 0;
    audio->ioa_Request.io_Flags = ADIOF_NOWAIT;
    audio->ioa_Data = channels; /* the open allocates a channel */
    audio->ioa_Length = (ULONG)sizeof(channels);
    if (OpenDevice((CONST_STRPTR)AUDIONAME, 0,
                   (struct IORequest *)audio, 0) != 0) {
        tg_notify_chime_request_free((struct IORequest *)audio);
        tg_notify_chime_port_free(port);
        return 0;
    }
    audio->ioa_Request.io_Command = CMD_WRITE;
    audio->ioa_Request.io_Flags = ADIOF_PERVOL;
    audio->ioa_Data = (UBYTE *)wave;
    audio->ioa_Length = (ULONG)TG_NOTIFY_CHIME_LENGTH;
    audio->ioa_Period = 161; /* 3546895 Hz / 161 = 22 kHz (PAL) */
    audio->ioa_Volume = 48;
    audio->ioa_Cycles = 1;
    /* BeginIO, not DoIO or SendIO: those set io_Flags themselves, and
       without ADIOF_PERVOL the channel keeps a period and a volume of
       nought, silent though the request succeeds. */
    BeginIO((struct IORequest *)audio);
    tg_notify_chime_out.port = port;
    tg_notify_chime_out.io = (struct IORequest *)audio;
    tg_notify_chime_out.wave = wave;
    tg_notify_chime_out.chip = 1;
    tg_notify_chime_out.aborted = 0;
    DateStamp(&tg_notify_chime_out.sent);
    return 1;
}
#endif

/* 1 when a chime is on its way. Two messages close together get one: a
   chime still out covers the second. One the device has not given back
   even after the abort means the device is stuck: the caller beeps. */
static int tg_notify_chime_play(void)
{
    signed char *wave;

    tg_notify_chime_reap(0);
    if (tg_notify_chime_out.io != 0) {
        if (!tg_notify_chime_out.aborted) {
            return 1;
        }
        tg_notify_sound_reason = "the last chime is still with the sound device";
        return 0;
    }
    wave = (signed char *)AllocVec((ULONG)TG_NOTIFY_CHIME_LENGTH, MEMF_PUBLIC);
    if (wave != 0) {
        tg_notify_chime_render(wave);
        if (tg_notify_chime_ahi(wave)) {
            return 1;
        }
        FreeVec(wave);
    }
#if defined(__amigaos3__)
    wave = (signed char *)AllocMem((ULONG)TG_NOTIFY_CHIME_LENGTH, MEMF_CHIP);
    if (wave != 0) {
        tg_notify_chime_render(wave);
        if (tg_notify_chime_paula(wave)) {
            return 1;
        }
        FreeMem(wave, (ULONG)TG_NOTIFY_CHIME_LENGTH);
    }
#endif
    return 0;
}

/* A size limit avoids loading a music track just to announce a message;
   the load runs in the caller's task, so it also bounds that pause. */
#define TG_NOTIFY_SOUND_FILE_MAX 1048576L
#define TG_NOTIFY_SOUND_TICKS 150UL /* three seconds at DOS's 50 Hz */

static int tg_notify_sound_file_small(const char *path)
{
    struct FileInfoBlock *fib;
    BPTR lock;
    int ok = 0;

    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, 0);
    if (fib == 0) {
        return 0;
    }
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock != 0) {
        ok = Examine(lock, fib) && fib->fib_DirEntryType < 0 &&
             fib->fib_Size > 0 && fib->fib_Size <= TG_NOTIFY_SOUND_FILE_MAX;
        UnLock(lock);
    }
    FreeDosObject(DOS_FIB, fib);
    return ok;
}

/* The sound.datatype plays on its own once triggered, so the file is
   loaded here, in the caller's task (small, capped, no requesters), and
   tg_notify_sound_poll lets the object go when its end signal arrives or
   three seconds have passed. No second process: DOS packets and the C
   library stay with the one task that already owns them. */
static Object *tg_notify_sound_object = 0;
static BYTE tg_notify_sound_bit = -1;
static struct DateStamp tg_notify_sound_started;

#if defined(__AROS__)
/* AROS's sound.datatype plays through a mode of its own choosing
   (AHI_BestAudioID), which on a Raspberry Pi is I2S rather than the HDMI
   picked in Prefs/AHI, so there even MultiView is silent. On AROS the
   datatype only reads the file and ahi.device, the unit Prefs/AHI set up,
   plays its sample, as it plays the chime. */
static struct MsgPort *tg_notify_sound_port = 0;
static struct AHIRequest *tg_notify_sound_ahi = 0;

/* 0 when the request did not come back within a second of its abort: it
   stays with the device, and so does the sample it is reading (the
   caller must not dispose of the object that holds it), like a stuck
   chime. */
static int tg_notify_sound_ahi_stop(void)
{
    struct IORequest *io = (struct IORequest *)tg_notify_sound_ahi;
    int i;

    if (io != 0) {
        if (CheckIO(io) == 0) {
            AbortIO(io);
        }
        for (i = 0; i < 10 && CheckIO(io) == 0; ++i) {
            Delay(TICKS_PER_SECOND / 10);
        }
        tg_notify_sound_ahi = 0;
        if (CheckIO(io) == 0) {
            tg_notify_sound_port->mp_Flags = PA_IGNORE;
            tg_notify_sound_port = 0;
            tg_notify_chime_news =
                "sound file still with the sound device after its abort: "
                "left to it";
            return 0;
        }
        (void)WaitIO(io);
        CloseDevice(io);
        tg_notify_chime_request_free(io);
    }
    if (tg_notify_sound_port != 0) {
        tg_notify_chime_port_free(tg_notify_sound_port);
        tg_notify_sound_port = 0;
    }
    return 1;
}

/* 1 when the object's sample went to ahi.device. */
static int tg_notify_sound_ahi_start(Object *object)
{
    static const ULONG types[4] = { AHIST_M8S, AHIST_S8S, AHIST_M16S,
                                    AHIST_S16S };
    APTR sample = 0;
    IPTR length = 0;
    IPTR rate = 0;
    IPTR type = SDTST_M8S;
    struct AHIRequest *ahi;

    (void)GetDTAttrs(object, SDTA_Sample, (IPTR)&sample,
                     SDTA_SampleLength, (IPTR)&length,
                     SDTA_SamplesPerSec, (IPTR)&rate,
                     SDTA_SampleType, (IPTR)&type, TAG_DONE);
    if (sample == 0 || length == 0 || rate == 0 || type > SDTST_S16S ||
        length > (IPTR)TG_NOTIFY_SOUND_FILE_MAX * 2U) {
        return 0;
    }
    tg_notify_sound_port = tg_notify_chime_port();
    if (tg_notify_sound_port == 0) {
        return 0;
    }
    ahi = (struct AHIRequest *)tg_notify_chime_request(
        tg_notify_sound_port, (ULONG)sizeof(struct AHIRequest));
    if (ahi == 0) {
        (void)tg_notify_sound_ahi_stop();
        return 0;
    }
    ahi->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT,
                   (struct IORequest *)ahi, 0) != 0) {
        tg_notify_chime_request_free((struct IORequest *)ahi);
        (void)tg_notify_sound_ahi_stop();
        return 0;
    }
    ahi->ahir_Std.io_Command = CMD_WRITE;
    ahi->ahir_Std.io_Data = sample;
    ahi->ahir_Std.io_Length = (ULONG)(length * SDTM_BYTESPERPOINT(type));
    ahi->ahir_Std.io_Offset = 0;
    ahi->ahir_Type = types[type];
    ahi->ahir_Frequency = (ULONG)rate;
    ahi->ahir_Volume = 0xC000;   /* as loud as the chime */
    ahi->ahir_Position = 0x8000; /* centre */
    ahi->ahir_Link = 0;
    SendIO((struct IORequest *)ahi);
    tg_notify_sound_ahi = ahi;
    return 1;
}
#endif

static void tg_notify_sound_stop(void)
{
    struct dtTrigger trigger;

#if defined(__AROS__)
    /* Before the object that owns the sample; a request the device kept
       keeps the object too. */
    if (!tg_notify_sound_ahi_stop()) {
        tg_notify_sound_object = 0;
    }
#endif
    if (tg_notify_sound_object != 0) {
        trigger.MethodID = DTM_TRIGGER;
        trigger.dtt_GInfo = 0;
        trigger.dtt_Function = STM_STOP;
        trigger.dtt_Data = 0;
        (void)DoDTMethodA(tg_notify_sound_object, 0, 0, (Msg)&trigger);
        DisposeDTObject(tg_notify_sound_object);
        tg_notify_sound_object = 0;
    }
    if (tg_notify_sound_bit >= 0) {
        FreeSignal(tg_notify_sound_bit);
        tg_notify_sound_bit = -1;
    }
#if defined(__amigaos4__)
    if (IDataTypes != 0) {
        DropInterface((struct Interface *)IDataTypes);
        IDataTypes = 0;
    }
#endif
    if (DataTypesBase != 0) {
        CloseLibrary(DataTypesBase);
        DataTypesBase = 0;
    }
}

/* 1 when the file started playing. */
static int tg_notify_sound_start(const char *path)
{
    struct Process *self;
    APTR window;
    struct TagItem tags[6];
#if !defined(__AROS__)
    struct dtTrigger trigger;
#endif
    int played = 0;

    self = (struct Process *)FindTask(0);
    window = self->pr_WindowPtr;
    self->pr_WindowPtr = (APTR)-1; /* no insert-volume requesters */
    if (!tg_notify_sound_file_small(path)) {
        self->pr_WindowPtr = window;
        tg_notify_sound_reason = "missing, a drawer or over 1 MB";
        return 0;
    }
    tg_notify_sound_reason = "datatypes.library V39 did not open";
    DataTypesBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 39L);
#if defined(__amigaos4__)
    if (DataTypesBase != 0) {
        IDataTypes = (struct DataTypesIFace *)GetInterface(
            DataTypesBase, "main", 1L, 0);
    }
    if (IDataTypes != 0)
#else
    if (DataTypesBase != 0)
#endif
    {
        tg_notify_sound_bit = AllocSignal(-1);
    }
    if (tg_notify_sound_bit >= 0) {
        (void)SetSignal(0UL, 1UL << (unsigned int)tg_notify_sound_bit);
        tags[0].ti_Tag = DTA_SourceType;
        tags[0].ti_Data = DTST_FILE;
        tags[1].ti_Tag = DTA_GroupID;
        tags[1].ti_Data = GID_SOUND;
        tags[2].ti_Tag = SDTA_SignalTask;
        tags[2].ti_Data = TG_NOTIFY_TAG(self);
        /* A mask, despite the name: sound.datatype V40 shipped it that way
           and every system kept it (SDTA_SignalBitMask in newer headers). */
        tags[3].ti_Tag = SDTA_SignalBit;
        tags[3].ti_Data = 1UL << (unsigned int)tg_notify_sound_bit;
        tags[4].ti_Tag = SDTA_Cycles;
        tags[4].ti_Data = 1UL;
        tags[5].ti_Tag = TAG_DONE;
        tags[5].ti_Data = 0UL;
        tg_notify_sound_reason = "no sound datatype reads it";
        tg_notify_sound_object = NewDTObjectA((APTR)path, tags);
        if (tg_notify_sound_object != 0) {
#if defined(__AROS__)
            tg_notify_sound_reason = "ahi.device would not play it";
            played = tg_notify_sound_ahi_start(tg_notify_sound_object);
#else
            tg_notify_sound_reason = "the datatype would not play it";
            trigger.MethodID = DTM_TRIGGER;
            trigger.dtt_GInfo = 0;
            trigger.dtt_Function = STM_PLAY;
            trigger.dtt_Data = 0;
            played = DoDTMethodA(tg_notify_sound_object, 0, 0,
                                 (Msg)&trigger) != 0UL;
#endif
        }
    }
    self->pr_WindowPtr = window;
    if (played) {
        DateStamp(&tg_notify_sound_started);
    } else {
        tg_notify_sound_stop();
    }
    return played;
}

void tg_notify_sound_poll(void)
{
    ULONG mask;
    long ticks;

    tg_notify_chime_reap(0);
    if (tg_notify_sound_object == 0) {
        return;
    }
#if defined(__AROS__)
    if (tg_notify_sound_ahi != 0 &&
        CheckIO((struct IORequest *)tg_notify_sound_ahi)) {
        tg_notify_sound_stop();
        return;
    }
#endif
    mask = 1UL << (unsigned int)tg_notify_sound_bit;
    if ((SetSignal(0UL, 0UL) & mask) != 0UL) {
        (void)SetSignal(0UL, mask);
        tg_notify_sound_stop();
        return;
    }
    ticks = tg_notify_ticks_since(&tg_notify_sound_started);
    if (ticks < 0L || ticks >= (long)TG_NOTIFY_SOUND_TICKS) {
        tg_notify_sound_stop();
    }
}

int tg_notify_sound_play(const char *path)
{
    if (path == 0) {
        return TG_NOTIFY_HEARD_NOTHING;
    }
    tg_notify_sound_stop(); /* a new message cuts the last sound short */
    tg_notify_sound_reason = "";
    if (path[0] != '\0' && tg_notify_sound_start(path)) {
        return TG_NOTIFY_HEARD_FILE;
    }
    if (tg_notify_chime_play()) {
        return TG_NOTIFY_HEARD_CHIME;
    }
    tg_platform_display_beep();
    return TG_NOTIFY_HEARD_BEEP;
}

const char *tg_notify_sound_why(void)
{
    return tg_notify_sound_reason;
}

const char *tg_notify_sound_news(void)
{
    const char *news = tg_notify_chime_news;

    tg_notify_chime_news = 0;
    return news;
}

void tg_notify_sound_shutdown(void)
{
    tg_voice_shutdown();
    tg_notify_sound_stop();
    tg_notify_chime_reap(1);
}

#if defined(__amigaos3__)
/* The voice player of a 68k: opusfile.library, opened when it is there
   (version 1, 3-clause BSD, by its own author on Aminet), called through
   the register macros of the NDK; the offsets are its SFD's (bias 30). */
#include <exec/execbase.h>
#include <inline/macros.h>

struct Library *OpusFileBase = 0;

#define TG_OP_OPEN_MEMORY(d, n, e) \
    LP3(0x24, void *, op_open_memory, const unsigned char *, d, a0, \
        unsigned long, n, d0, int *, e, a1, struct Library *, OpusFileBase)
#define TG_OP_FREE(f) \
    LP1NR(0x48, op_free, void *, f, a0, struct Library *, OpusFileBase)
#define TG_OP_PCM_TOTAL(f, l, r) \
    LP3NR(0x9c, op_pcm_total_ptr, void *, f, a0, int, l, d0, \
          unsigned long *, r, a1, struct Library *, OpusFileBase)
#define TG_OP_READ_STEREO(f, p, n) \
    LP3(0xd2, int, op_read_stereo, void *, f, a0, short *, p, a1, int, n, \
        d0, struct Library *, OpusFileBase)
#define TG_OP_HOLE (-3)

/* A voice message is about 2 KB a second: this is half an hour. */
#define TG_VOICE_FILE_MAX (4UL * 1024UL * 1024UL)
#define TG_VOICE_READ_FRAMES 5760L /* 120 ms: the most one read gives */

static struct {
    unsigned long id; /* 0: nothing playing */
    unsigned char *file;
    void *of;
    tg_voice_ring ring;
    short *buf; /* one read, stereo */
    struct MsgPort *port;
    struct AHIRequest *io[TG_VOICE_QUEUE_MAX];
    int oldest;   /* the request that went first */
    unsigned long total48;
    unsigned long decoded48;
    int news;     /* TG_VOICE_ENDED or _FAILED, told once */
} tg_voice;

int tg_voice_available(void)
{
    if (OpusFileBase == 0) {
        /* asked again each time: it may have been installed since */
        OpusFileBase = OpenLibrary((CONST_STRPTR)"opusfile.library", 1);
    }
    return OpusFileBase != 0;
}

void tg_voice_stop(void)
{
    int i;

    for (i = 0; i < TG_VOICE_QUEUE_MAX; ++i) {
        int k = (tg_voice.oldest + i) % TG_VOICE_QUEUE_MAX;

        if (i < tg_voice.ring.queued && tg_voice.io[k] != 0) {
            AbortIO((struct IORequest *)tg_voice.io[k]);
            (void)WaitIO((struct IORequest *)tg_voice.io[k]);
        }
    }
    if (tg_voice.io[0] != 0) {
        if (tg_voice.io[0]->ahir_Std.io_Device != 0) {
            CloseDevice((struct IORequest *)tg_voice.io[0]);
        }
        tg_notify_chime_request_free((struct IORequest *)tg_voice.io[0]);
    }
    for (i = 1; i < TG_VOICE_QUEUE_MAX; ++i) {
        if (tg_voice.io[i] != 0) {
            FreeVec(tg_voice.io[i]); /* copies of the first */
        }
    }
    if (tg_voice.port != 0) {
        tg_notify_chime_port_free(tg_voice.port);
    }
    if (tg_voice.of != 0) {
        TG_OP_FREE(tg_voice.of);
    }
    if (tg_voice.file != 0) {
        FreeVec(tg_voice.file);
    }
    if (tg_voice.ring.pcm != 0) {
        FreeVec(tg_voice.ring.pcm);
    }
    if (tg_voice.buf != 0) {
        FreeVec(tg_voice.buf);
    }
    i = tg_voice.news;
    memset(&tg_voice, 0, sizeof(tg_voice));
    tg_voice.news = i;
}

/* The whole file in memory, as op_open_memory wants it. */
static int tg_voice_load(const char *path, unsigned long *len_out)
{
    BPTR fh = Open((CONST_STRPTR)path, MODE_OLDFILE);
    LONG len;

    if (fh == 0) {
        return TG_VOICE_BAD_FILE;
    }
    (void)Seek(fh, 0, OFFSET_END);
    len = Seek(fh, 0, OFFSET_BEGINNING);
    if (len <= 0L) {
        Close(fh);
        return TG_VOICE_BAD_FILE;
    }
    if ((unsigned long)len > TG_VOICE_FILE_MAX) {
        Close(fh);
        return TG_VOICE_TOO_BIG;
    }
    tg_voice.file = (unsigned char *)AllocVec((ULONG)len, MEMF_ANY);
    if (tg_voice.file == 0) {
        Close(fh);
        return TG_VOICE_NO_MEMORY;
    }
    if (Read(fh, tg_voice.file, len) != len) {
        Close(fh);
        return TG_VOICE_BAD_FILE;
    }
    Close(fh);
    *len_out = (unsigned long)len;
    return TG_VOICE_OK;
}

int tg_voice_start(const char *path, unsigned long message_id)
{
    unsigned long len = 0UL;
    unsigned long total[2];
    unsigned long need;
    int err = 0;
    int fast;
    int blocks;
    int rc;

    tg_voice_stop();
    tg_voice.news = TG_VOICE_IDLE;
    if (!tg_voice_available()) {
        return TG_VOICE_NO_LIBRARY;
    }
    rc = tg_voice_load(path, &len);
    if (rc != TG_VOICE_OK) {
        tg_voice_stop();
        return rc;
    }
    tg_voice.of = TG_OP_OPEN_MEMORY(tg_voice.file, len, &err);
    if (tg_voice.of == 0) {
        tg_voice_stop();
        return TG_VOICE_BAD_FILE;
    }
    total[0] = total[1] = 0UL;
    TG_OP_PCM_TOTAL(tg_voice.of, -1, total);
    tg_voice.total48 = total[0] == 0UL ? total[1] : 0xFFFFFFFFUL;
    /* A 68040 or faster decodes while it plays: four seconds of ring.
       Slower ones decode before they play, as much as a quarter of the
       largest free block holds, and play a longer message in parts. */
    fast = (SysBase->AttnFlags & (AFF_68040 | AFF_68060)) != 0;
    if (fast) {
        blocks = 6; /* twelve seconds decoded ahead */
    } else {
        unsigned long largest = AvailMem(MEMF_ANY | MEMF_LARGEST);

        blocks = (int)(largest / 4UL / (2UL * TG_VOICE_BLOCK_LONG));
        if (blocks > TG_VOICE_BLOCKS_MAX) {
            blocks = TG_VOICE_BLOCKS_MAX;
        }
    }
    need = tg_voice.total48 / 2UL / (unsigned long)TG_VOICE_BLOCK_LONG + 1UL;
    if (tg_voice.total48 != 0UL && (unsigned long)blocks > need) {
        blocks = (int)need; /* a short message takes what it needs */
    }
    if (blocks < 3) {
        blocks = 3;
    }
    tg_voice.ring.pcm = (short *)AllocVec(
        (ULONG)blocks * (ULONG)TG_VOICE_BLOCK_LONG * 2UL, MEMF_PUBLIC);
    tg_voice.buf = (short *)AllocVec((ULONG)TG_VOICE_READ_FRAMES * 4UL,
                                     MEMF_ANY);
    if (tg_voice.ring.pcm == 0 || tg_voice.buf == 0) {
        tg_voice_stop();
        return TG_VOICE_NO_MEMORY;
    }
    tg_voice_ring_init(&tg_voice.ring, tg_voice.ring.pcm, blocks,
                       fast ? 1 : blocks);
    tg_voice.ring.block = TG_VOICE_BLOCK_LONG;
    tg_voice.port = tg_notify_chime_port();
    if (tg_voice.port != 0) {
        tg_voice.io[0] = (struct AHIRequest *)tg_notify_chime_request(
            tg_voice.port, (ULONG)sizeof(struct AHIRequest));
    }
    if (tg_voice.io[0] == 0) {
        tg_voice_stop();
        return TG_VOICE_NO_MEMORY;
    }
    tg_voice.io[0]->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, AHI_DEFAULT_UNIT,
                   (struct IORequest *)tg_voice.io[0], 0) != 0) {
        tg_voice.io[0]->ahir_Std.io_Device = 0;
        tg_voice_stop();
        return TG_VOICE_NO_AHI;
    }
    for (rc = 1; rc < TG_VOICE_QUEUE_MAX; ++rc) {
        tg_voice.io[rc] = (struct AHIRequest *)AllocVec(
            (ULONG)sizeof(struct AHIRequest), MEMF_PUBLIC);
        if (tg_voice.io[rc] == 0) {
            tg_voice_stop();
            return TG_VOICE_NO_MEMORY;
        }
        CopyMem(tg_voice.io[0], tg_voice.io[rc],
                (ULONG)sizeof(struct AHIRequest));
    }
    tg_voice.id = message_id;
    return TG_VOICE_OK;
}

/* Decodes for about two ticks, or until the ring is full. */
static void tg_voice_decode_some(void)
{
    struct DateStamp begin;

    DateStamp(&begin);
    while (!tg_voice.ring.done) {
        long room = tg_voice_ring_room48(&tg_voice.ring);
        int n;

        if (room <= 0L) {
            break;
        }
        if (room > TG_VOICE_READ_FRAMES) {
            room = TG_VOICE_READ_FRAMES;
        }
        n = TG_OP_READ_STEREO(tg_voice.of, tg_voice.buf, (int)room * 2);
        if (n == TG_OP_HOLE) {
            continue; /* a gap in the stream: the decoder goes on */
        }
        if (n <= 0) {
            if (n < 0 && tg_voice.decoded48 == 0UL) {
                tg_voice.news = TG_VOICE_FAILED;
            }
            tg_voice_ring_finish(&tg_voice.ring);
            break;
        }
        tg_voice_ring_push(&tg_voice.ring, tg_voice.buf, (long)n, 2);
        tg_voice.decoded48 += (unsigned long)n;
        if (tg_notify_ticks_since(&begin) >= 2L ||
            tg_notify_ticks_since(&begin) < 0L) {
            break;
        }
    }
}

int tg_voice_poll(void)
{
    int b;

    if (tg_voice.id == 0UL) {
        b = tg_voice.news;
        tg_voice.news = TG_VOICE_IDLE;
        return b;
    }
    while (tg_voice.ring.queued > 0 &&
           CheckIO((struct IORequest *)tg_voice.io[tg_voice.oldest]) != 0) {
        (void)WaitIO((struct IORequest *)tg_voice.io[tg_voice.oldest]);
        tg_voice_ring_played(&tg_voice.ring);
        tg_voice.oldest = (tg_voice.oldest + 1) % TG_VOICE_QUEUE_MAX;
    }
    if (tg_voice.news == TG_VOICE_FAILED) {
        tg_voice_stop();
        return tg_voice_poll();
    }
    tg_voice_decode_some();
    for (;;) {
        int slot = (tg_voice.oldest + tg_voice.ring.queued) %
                   TG_VOICE_QUEUE_MAX;
        struct AHIRequest *io = tg_voice.io[slot];

        b = tg_voice_ring_take(&tg_voice.ring);
        if (b < 0) {
            break;
        }
        io->ahir_Std.io_Command = CMD_WRITE;
        io->ahir_Std.io_Data = (APTR)(tg_voice.ring.pcm +
                                      (long)b * TG_VOICE_BLOCK_LONG);
        io->ahir_Std.io_Length = (ULONG)tg_voice.ring.len[b] * 2UL;
        io->ahir_Std.io_Offset = 0;
        io->ahir_Type = AHIST_M16S;
        io->ahir_Frequency = TG_VOICE_RATE;
        io->ahir_Volume = 0x10000;
        io->ahir_Position = 0x8000;
        /* the second follows the first without a gap */
        io->ahir_Link = tg_voice.ring.queued > 1
                            ? tg_voice.io[(slot + TG_VOICE_QUEUE_MAX - 1) %
                                          TG_VOICE_QUEUE_MAX]
                            : 0;
        SendIO((struct IORequest *)io);
    }
    if (tg_voice_ring_over(&tg_voice.ring)) {
        if (tg_voice.news != TG_VOICE_FAILED) {
            tg_voice.news = TG_VOICE_ENDED;
        }
        tg_voice_stop();
        return tg_voice_poll();
    }
    return tg_voice.ring.started ? TG_VOICE_PLAYING : TG_VOICE_DECODING;
}

unsigned long tg_voice_message(void)
{
    return tg_voice.id;
}

int tg_voice_percent(void)
{
    unsigned long per = tg_voice.total48 / 100UL + 1UL;
    unsigned long p = tg_voice.decoded48 / per;

    return tg_voice.ring.done ? 100 : (int)(p > 99UL ? 99UL : p);
}

int tg_voice_wants_cpu(void)
{
    return tg_voice.id != 0UL && !tg_voice.ring.done &&
           tg_voice_ring_room48(&tg_voice.ring) > 0L;
}

unsigned long tg_voice_sigmask(void)
{
    return tg_voice.port != 0 ? 1UL << tg_voice.port->mp_SigBit : 0UL;
}

void tg_voice_woke(unsigned long signals)
{
    (void)signals; /* the replies stay on the port: CheckIO sees them */
}

int tg_voice_cli(const char *path, FILE *out)
{
    static const char *why[] = {
        "", "no opusfile.library (Aminet util/libs/opusfile.lha)",
        "no ahi.device", "not enough memory", "not an Ogg Opus file",
        "too big"
    };
    struct DateStamp begin;
    long first = -1L;
    int rc;
    int r;

    DateStamp(&begin);
    rc = tg_voice_start(path, 1UL);
    if (rc != TG_VOICE_OK) {
        fprintf(out, "voice: %s\n", why[rc]);
        tg_voice_shutdown();
        return 1;
    }
    fprintf(out, "voice: %lu samples at 48 kHz, %d blocks of %ld s, %s\n",
            tg_voice.total48, tg_voice.ring.blocks,
            tg_voice.ring.block / (long)TG_VOICE_RATE,
            tg_voice.ring.prebuffer < tg_voice.ring.blocks
                ? "decoded while it plays" : "decoded first");
    for (;;) {
        r = tg_voice_poll();
        if (r == TG_VOICE_PLAYING && first < 0L) {
            first = tg_notify_ticks_since(&begin);
            fprintf(out, "voice: first sound after %ld ms\n", first * 20L);
        }
        if (r != TG_VOICE_DECODING && r != TG_VOICE_PLAYING) {
            break;
        }
        if (!tg_voice_wants_cpu()) {
            if ((Wait(tg_voice_sigmask() | SIGBREAKF_CTRL_C) &
                 SIGBREAKF_CTRL_C) != 0UL) {
                fprintf(out, "voice: stopped\n");
                tg_voice_shutdown();
                return 1;
            }
        } else if ((SetSignal(0UL, SIGBREAKF_CTRL_C) &
                    SIGBREAKF_CTRL_C) != 0UL) {
            fprintf(out, "voice: stopped\n");
            tg_voice_shutdown();
            return 1;
        }
    }
    fprintf(out, "voice: %s after %ld ms\n",
            r == TG_VOICE_FAILED ? "not decoded" : "played",
            tg_notify_ticks_since(&begin) * 20L);
    tg_voice_shutdown();
    return r == TG_VOICE_FAILED ? 1 : 0;
}

void tg_voice_shutdown(void)
{
    tg_voice_stop();
    if (OpusFileBase != 0) {
        CloseLibrary(OpusFileBase);
        OpusFileBase = 0;
    }
}
#endif /* __amigaos3__ */

#else

/* The 68000 text build has no datatype state or sample buffer. */
int tg_notify_sound_play(const char *path)
{
    if (path == 0) {
        return TG_NOTIFY_HEARD_NOTHING;
    }
    tg_platform_display_beep();
    return TG_NOTIFY_HEARD_BEEP;
}

const char *tg_notify_sound_why(void)
{
    return "";
}

const char *tg_notify_sound_news(void)
{
    return 0;
}

void tg_notify_sound_poll(void)
{
}

void tg_notify_sound_shutdown(void)
{
}

#endif

#if defined(__MORPHOS__)
/* 1.0: on MorphOS Play plays music (MP3, FLAC, Ogg Vorbis) and voice
   messages in the window through Reggae: MediaNewObject builds the chain
   of stream, demuxer and decoder for the file, audio.output plays it in
   a task of its own and signals at the end. Nothing to decode here, so
   poll only looks at the signal. A file Reggae has no decoder for (an
   Opus voice message on a Reggae without one) says TG_VOICE_NO_LIBRARY,
   and the window hands it to the media player as before. */
#include <proto/intuition.h>
#include <proto/multimedia.h>
#include <classes/multimedia/multimedia.h>
#include <classes/multimedia/sound.h>

struct Library *MultimediaBase = 0;

static struct {
    unsigned long id; /* 0: nothing playing */
    Object *source;   /* the decoder, at the end of its chain */
    Object *output;   /* audio.output */
    struct Library *ibase; /* our own hold on intuition.library */
    BYTE sigbit;
    int news;
    int ended; /* the end signal, taken by someone else's Wait */
    int held;
} tg_music = {0UL, 0, 0, 0, -1, 0, 0, 0};
/* where the last start stopped, and Reggae's code, for --voice-play */
static const char *tg_music_step = "";
static unsigned long tg_music_err = 0UL;

static struct IntuitionBase *tg_music_intuition_in(void)
{
    struct IntuitionBase *was = IntuitionBase;

    if (IntuitionBase == 0) {
        IntuitionBase = (struct IntuitionBase *)tg_music.ibase;
    }
    return was;
}

int tg_voice_available(void)
{
    if (MultimediaBase == 0) {
        MultimediaBase =
            OpenLibrary((CONST_STRPTR)"multimedia/multimedia.class", 51L);
    }
    return MultimediaBase != 0;
}

void tg_voice_stop(void)
{
    struct IntuitionBase *was;
    int news = tg_music.news;

    if (tg_music.ibase != 0) {
        was = tg_music_intuition_in();
        if (tg_music.output != 0) {
            struct mmopStop stop;
            struct mmopSignalAtEnd off;

            stop.MethodID = MMM_Stop;
            stop.Port = 0UL;
            (void)DoMethodA(tg_music.output, (Msg)&stop);
            off.MethodID = MMM_SignalAtEnd;
            off.SigTask = (struct Process *)FindTask(0);
            off.SigBit = MMV_SignalAtEnd_Remove;
            (void)DoMethodA(tg_music.output, (Msg)&off);
            DisposeObject(tg_music.output);
        }
        if (tg_music.source != 0) {
            DisposeObject(tg_music.source); /* and the chain before it */
        }
        IntuitionBase = was;
        CloseLibrary(tg_music.ibase);
    }
    if (tg_music.sigbit >= 0) {
        FreeSignal(tg_music.sigbit);
    }
    memset(&tg_music, 0, sizeof(tg_music));
    tg_music.sigbit = -1;
    tg_music.news = news;
}

int tg_voice_start(const char *path, unsigned long message_id)
{
    struct IntuitionBase *was;
    struct mmopSignalAtEnd at_end;
    struct mmopPlay play;
    struct TagItem tags[6];
    ULONG err = 0UL;
    int rc = TG_VOICE_OK;

    tg_voice_stop();
    tg_music.news = TG_VOICE_IDLE;
    tg_music_step = "multimedia.class";
    tg_music_err = 0UL;
    if (!tg_voice_available()) {
        return TG_VOICE_NO_LIBRARY;
    }
    tg_music.ibase = OpenLibrary((CONST_STRPTR)"intuition.library", 50L);
    tg_music.sigbit = AllocSignal(-1);
    if (tg_music.ibase == 0 || tg_music.sigbit < 0) {
        tg_voice_stop();
        return TG_VOICE_NO_MEMORY;
    }
    was = tg_music_intuition_in();
    tags[0].ti_Tag = MMA_StreamName;
    tags[0].ti_Data = (IPTR)path;
    tags[1].ti_Tag = MMA_StreamType;
    tags[1].ti_Data = (IPTR)"file.stream";
    tags[2].ti_Tag = MMA_MediaType;
    tags[2].ti_Data = MMT_SOUND;
    tags[3].ti_Tag = MMA_ErrorCode;
    tags[3].ti_Data = (IPTR)&err;
    tags[4].ti_Tag = MMA_Decode; /* the decoder too, not only the demuxer */
    tags[4].ti_Data = TRUE;
    tags[5].ti_Tag = TAG_END;
    tags[5].ti_Data = 0;
    tg_music.source = MediaNewObjectTagList(tags);
    tg_music_err = err;
    if (tg_music.source == 0) {
        tg_music_step = "MediaNewObject";
        /* Anything Reggae cannot open goes to the system's player, as
           every sound did before 1.0: a demuxer or stream error here
           can be a file that player still plays. */
        rc = err == MMERR_OUT_OF_MEMORY ? TG_VOICE_NO_MEMORY
                                        : TG_VOICE_NO_LIBRARY;
    } else {
        tg_music.output = NewObject(0, (CONST_STRPTR)"audio.output",
                                    TAG_END);
        if (tg_music.output == 0) {
            tg_music_step = "audio.output";
            rc = TG_VOICE_NO_AHI;
        } else if (!MediaConnectTagList(tg_music.source, 0UL,
                                        tg_music.output, 0UL, 0)) {
            /* the decoded sound is the object's only port (seen with
               multimedia.class 55.15: one port, 16-bit samples) */
            tg_music_step = "MediaConnect";
            rc = TG_VOICE_NO_LIBRARY; /* no way from this decoder */
        }
    }
    if (rc == TG_VOICE_OK) {
        at_end.MethodID = MMM_SignalAtEnd;
        at_end.SigTask = (struct Process *)FindTask(0);
        at_end.SigBit = tg_music.sigbit;
        (void)DoMethodA(tg_music.output, (Msg)&at_end);
        play.MethodID = MMM_Play;
        play.Port = 0UL;
        (void)DoMethodA(tg_music.output, (Msg)&play);
        tg_music.id = message_id;
    }
    IntuitionBase = was;
    if (rc != TG_VOICE_OK) {
        tg_voice_stop();
    }
    return rc;
}

int tg_voice_poll(void)
{
    int news;

    if (tg_music.id == 0UL) {
        news = tg_music.news;
        tg_music.news = TG_VOICE_IDLE;
        return news;
    }
    if (tg_music.ended ||
        (SetSignal(0UL, 1UL << tg_music.sigbit) &
         (1UL << tg_music.sigbit)) != 0UL) {
        tg_voice_stop();
        return TG_VOICE_ENDED;
    }
    return TG_VOICE_PLAYING;
}

void tg_voice_woke(unsigned long signals)
{
    if (tg_music.id != 0UL && tg_music.sigbit >= 0 &&
        (signals & (1UL << tg_music.sigbit)) != 0UL) {
        tg_music.ended = 1;
    }
}

unsigned long tg_voice_message(void)
{
    return tg_music.id;
}

/* An attribute of the decoder's port; they are 64 bits wide. */
static UQUAD tg_music_get(ULONG what)
{
    struct IntuitionBase *was;
    struct mmopGetPort get;
    UQUAD value = 0;

    if (tg_music.id == 0UL) {
        return 0;
    }
    was = tg_music_intuition_in();
    get.MethodID = MMM_GetPort;
    get.Port = 0UL;
    get.Attribute = what;
    get.Storage = (ULONG *)&value;
    (void)DoMethodA(tg_music.source, (Msg)&get);
    IntuitionBase = was;
    return value;
}

unsigned long tg_voice_heard_ms(void)
{
    return (unsigned long)(tg_music_get(MMA_StreamPosTime) / 1000U);
}

unsigned long tg_voice_long_ms(void)
{
    UQUAD frames = tg_music_get(MMA_Sound_FrameCount);
    ULONG rate[2] = {0UL, 0UL}; /* this one has 32 bits: the first */
    UQUAD value = tg_music_get(MMA_Sound_SampleRate);

    CopyMem(&value, rate, sizeof(rate));
    return rate[0] != 0UL && frames < (UQUAD)0xffffffffUL * 48U
               ? (unsigned long)(frames * 1000U / rate[0])
               : 0UL;
}

int tg_voice_held(void)
{
    return tg_music.held;
}

void tg_voice_hold(int on)
{
    struct IntuitionBase *was;
    struct mmopPlay run; /* the same for both */

    if (tg_music.id == 0UL || on == tg_music.held) {
        return;
    }
    was = tg_music_intuition_in();
    run.MethodID = on ? MMM_Pause : MMM_Play;
    run.Port = 0UL;
    (void)DoMethodA(tg_music.output, (Msg)&run);
    IntuitionBase = was;
    tg_music.held = on;
}

void tg_voice_seek(int permille)
{
    struct IntuitionBase *was;
    struct mmopSeek seek;
    QUAD to = (QUAD)tg_voice_long_ms() * permille; /* microseconds */
    int held = tg_music.held;

    if (to <= 0 && permille != 0) {
        return; /* it does not say how long it is */
    }
    if (tg_music.id == 0UL) {
        return;
    }
    tg_voice_hold(1);
    was = tg_music_intuition_in();
    seek.MethodID = MMM_Seek;
    seek.Port = 0UL;
    seek.Type = MMM_SEEK_TIME;
    seek.Position = &to;
    (void)DoMethodA(tg_music.source, (Msg)&seek);
    IntuitionBase = was;
    tg_voice_hold(held);
}

int tg_voice_percent(void)
{
    return 100;
}

int tg_voice_wants_cpu(void)
{
    return 0;
}

unsigned long tg_voice_sigmask(void)
{
    return tg_music.sigbit >= 0 ? 1UL << tg_music.sigbit : 0UL;
}

void tg_voice_shutdown(void)
{
    tg_voice_stop();
    if (MultimediaBase != 0) {
        CloseLibrary(MultimediaBase);
        MultimediaBase = 0;
    }
}

/* --voice-play <file>: the same player from the Shell. 0 = heard. */
int tg_voice_cli(const char *path, FILE *out)
{
    static const char *why[] = {
        "", "Reggae has no decoder for it", "no audio.output",
        "not enough memory", "not a sound file Reggae reads", "too big"
    };
    int rc = tg_voice_start(path, 1UL);
    ULONG got;

    if (rc != TG_VOICE_OK) {
        fprintf(out, "voice: %s (%s, error %lu)\n", why[rc], tg_music_step,
                tg_music_err);
        tg_voice_shutdown();
        return 1;
    }
    fprintf(out, "voice: playing through Reggae, Ctrl-C stops\n");
    got = Wait(tg_voice_sigmask() | SIGBREAKF_CTRL_C);
    fprintf(out, "voice: %s\n",
            (got & SIGBREAKF_CTRL_C) != 0UL ? "stopped" : "played");
    tg_voice_shutdown();
    return (got & SIGBREAKF_CTRL_C) != 0UL;
}
#endif

#if (!defined(__amigaos3__) && !defined(__MORPHOS__)) || defined(TG_LOWMEM)
/* No opusfile.library for these systems: Play hands a voice message to
   the media player, as it does a video. */
int tg_voice_available(void)
{
    return 0;
}

int tg_voice_start(const char *path, unsigned long message_id)
{
    (void)path;
    (void)message_id;
    return TG_VOICE_NO_LIBRARY;
}

void tg_voice_stop(void)
{
}

int tg_voice_poll(void)
{
    return TG_VOICE_IDLE;
}

unsigned long tg_voice_message(void)
{
    return 0UL;
}

int tg_voice_percent(void)
{
    return 0;
}

int tg_voice_wants_cpu(void)
{
    return 0;
}

unsigned long tg_voice_sigmask(void)
{
    return 0UL;
}

void tg_voice_woke(unsigned long signals)
{
    (void)signals;
}

void tg_voice_shutdown(void)
{
}

int tg_voice_cli(const char *path, FILE *out)
{
    (void)path;
    fprintf(out, "voice: this build plays voice messages through the "
                 "media player\n");
    return 1;
}
#endif
