/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TG_NOTIFY_H
#define TG_NOTIFY_H

#include <stdio.h>

/* Shared by the window and the text client; no window state is needed. */
#define TG_NOTIFY_OFF 0
#define TG_NOTIFY_TITLE 1
#define TG_NOTIFY_POPUP 2
#define TG_NOTIFY_POPUP_TEXT 3
#define TG_NOTIFY_DEFAULT 0
#define TG_NOTIFY_MUTE 1
#define TG_NOTIFY_RING 2
#define TG_NOTIFY_SOUND_MAX 256 /* 255 bytes of path plus the terminator */
/* How long a chat that rang stays quiet before it can ring again: the
   user's choice in the settings ("quiet=" in the preferences file), in
   seconds. 0, the default, lets every message ring. */
#define TG_NOTIFY_QUIET_DEFAULT 0UL
#define TG_NOTIFY_QUIET_MAX 3600UL
#define TG_NOTIFY_FILE "data/telegram-notify.txt"
#define TG_NOTIFY_OVERRIDE_FILE "data/telegram-chat-notify.txt"

typedef struct tg_notify_override {
    int choice;
    char sound[TG_NOTIFY_SOUND_MAX];
} tg_notify_override;

typedef struct tg_notify_ring_peer {
    unsigned long peer_constructor;
    unsigned long peer_hi;
    unsigned long peer_lo;
    unsigned long last_ring;
    int pending;
} tg_notify_ring_peer;

void tg_notify_preferences_load(const char *path, int *mode, int *beep,
                                int *mode_explicit, char *sound,
                                unsigned long sound_size,
                                unsigned long *quiet);
int tg_notify_preferences_save(const char *path, int mode, int beep,
                               int mode_explicit, const char *sound,
                               unsigned long quiet);
void tg_notify_override_get(const char *path, unsigned long peer_hi,
                            unsigned long peer_lo, tg_notify_override *out);
int tg_notify_override_set(const char *path, unsigned long peer_hi,
                           unsigned long peer_lo,
                           const tg_notify_override *value);
/* Telegram's mute uses server time. The quiet spell uses local time, so an
   updated server offset cannot make a conversation ring again too soon. */
int tg_notify_should_ring(unsigned long peer_constructor,
                          unsigned long mute_until, int peer_silent,
                          int choice, int silent, int is_out,
                          int open_in_front, unsigned long server_now,
                          unsigned long local_now, unsigned long last_ring,
                          unsigned long quiet);
/* NULL means silence; an empty string means the built-in chime. */
const char *tg_notify_sound_choice(int ring, const char *chat_sound,
                                   const char *global_sound);

#define TG_NOTIFY_CHIME_RATE 22050UL
#define TG_NOTIFY_CHIME_NOTE 2420UL
#define TG_NOTIFY_CHIME_LENGTH (2UL * TG_NOTIFY_CHIME_NOTE)
void tg_notify_chime_render(signed char *out);

/* A sound file is loaded in the caller's task (at most 1 MB, no requesters)
   and plays on its own through the sound.datatype; tg_notify_sound_poll,
   called from the event loops, lets it go at its end or after three
   seconds. LOWMEM uses only DisplayBeep. A failed file or unavailable
   datatype falls back to the chime. The chime goes to the sound device
   without waiting for it, and the poll collects it, or aborts it when the
   device keeps it, so a stuck device can no longer freeze the caller.
   Shutdown stops any sound still held. Play returns what was heard,
   tg_notify_sound_why says why a file (or the chime) was not, and
   tg_notify_sound_news hands over, once, a line for the debug log about a
   sound the device kept. */
#define TG_NOTIFY_HEARD_NOTHING 0
#define TG_NOTIFY_HEARD_FILE 1
#define TG_NOTIFY_HEARD_CHIME 2
#define TG_NOTIFY_HEARD_BEEP 3
int tg_notify_sound_play(const char *path);
const char *tg_notify_sound_why(void);
const char *tg_notify_sound_news(void);
void tg_notify_sound_poll(void);
void tg_notify_sound_shutdown(void);

/* 1.0: a voice message heard in the window. On a 68k (the GUI build)
   with opusfile.library (Aminet util/libs, opened when it is there, never
   shipped) and AHI: the file is decoded a little at a time at the
   window's quiet moments, halved to 24 kHz mono, into a ring of half
   second blocks that go to ahi.device two at a time. A 68040, a 68060 or
   a Vampire starts the sound one second in and decodes while it plays; a
   68020 or 68030 decodes first, as much as memory allows, and plays a
   long message in parts. Everywhere else tg_voice_available says no and
   Play hands the file to the media player as before. Start says why it
   did not start; poll does one slice of work and says where it is;
   wants_cpu asks the loop not to sleep while there is decoding to do;
   sigmask is the signal the sound device answers on. */
#define TG_VOICE_OK 0
#define TG_VOICE_NO_LIBRARY 1
#define TG_VOICE_NO_AHI 2
#define TG_VOICE_NO_MEMORY 3
#define TG_VOICE_BAD_FILE 4
#define TG_VOICE_TOO_BIG 5
#define TG_VOICE_IDLE 0
#define TG_VOICE_DECODING 1  /* nothing heard yet, or filling again */
#define TG_VOICE_PLAYING 2
#define TG_VOICE_ENDED 3     /* once, at the end of the message */
#define TG_VOICE_FAILED 4    /* once: the file could not be decoded */
int tg_voice_available(void);
int tg_voice_start(const char *path, unsigned long message_id);
void tg_voice_stop(void);
int tg_voice_poll(void);
unsigned long tg_voice_message(void); /* the message playing, 0 = none */
int tg_voice_percent(void);           /* how much is decoded, 0..100 */
int tg_voice_wants_cpu(void);
unsigned long tg_voice_sigmask(void);
/* The signals the caller's Wait() took: a player that ends by a signal
   (Reggae on MorphOS) learns of it here, since Wait clears it. */
void tg_voice_woke(unsigned long signals);
void tg_voice_shutdown(void);
#if defined(__MORPHOS__)
/* Of what plays through Reggae: it stands still, or goes on; there, in
   thousandths of it; how much was heard and how long it is, in milliseconds
   (0 when it does not say). */
void tg_voice_hold(int on);
int tg_voice_held(void);
void tg_voice_seek(int permille);
unsigned long tg_voice_heard_ms(void);
unsigned long tg_voice_long_ms(void);
#endif
int tg_voice_self_test(void);         /* the ring, on any host */
int tg_voice_file_is_opus(const char *path); /* Ogg Opus: a voice message */
/* --voice-play <file>: the same player from the Shell, with its times
   (to the first sound, and in all), to measure a machine. 0 = heard. */
int tg_voice_cli(const char *path, FILE *out);

#endif
