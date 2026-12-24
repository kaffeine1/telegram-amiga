/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The ARexx port, for any window client: see tg_gui_rexx.h.
 */

#include "tg_gui_draw.h" /* the Amiga headers, set up for every system */

#if defined(TG_GUI_AMIGA)

#include <rexx/storage.h>
#include <rexx/rxslib.h>
#include <proto/rexxsyslib.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tg_gui.h"
#include "tg_gui_rexx.h"
#include "tg_gui_session.h"
#include "tg_version.h"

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

void tg_gui_rexx_open(void)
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

void tg_gui_rexx_reply(struct Message *m, long rc)
{
    tg_gui_rexx_reply_text(m, rc, 0);
}

/* The scripts of the user's (Settings > ARexx): handed to ARexx at its
   REXX port as a function with one argument, its host this port, so that
   ADDRESS AMIGRAM is in place. For news it is the chat's name, and NEWS
   reads the rest; for what happens to the program, the word for it. A
   script runs on its own; its message comes back here when it ends, and is
   only counted and freed. Without ARexx running none is started, nor with
   a few still running for news, nor one that is still running for the
   rest. rm_Args is a pointer-sized integer on AROS. */
#if defined(__AROS__)
#define TG_GUI_REXX_ARG(p) ((IPTR)(p))
#else
#define TG_GUI_REXX_ARG(p) ((STRPTR)(p))
#endif
#define TG_GUI_REXX_NEWS_RUNNING_MAX 3
/* The news' places, then one for each of TG_GUI_AREXX_START and on. */
#define TG_GUI_REXX_RUNNING_MAX \
    (TG_GUI_REXX_NEWS_RUNNING_MAX + TG_GUI_AREXX_EVENTS)
static struct RexxMsg *tg_gui_rexx_script_msgs[TG_GUI_REXX_RUNNING_MAX];
static int tg_gui_rexx_scripts_out = 0;

/* "arexx: QUIT script <what>" in the log, by the script's place. */
static void tg_gui_rexx_script_log(int slot, const char *what)
{
    char line[80];

    sprintf(line, "arexx: %.8s script %.50s",
            slot < TG_GUI_REXX_NEWS_RUNNING_MAX
                ? "news"
                : tg_gui_arexx_event_word(slot -
                                          TG_GUI_REXX_NEWS_RUNNING_MAX),
            what);
    tg_gui_log(line);
}

static void tg_gui_rexx_script(int slot, const char *path, const char *arg)
{
    struct RexxMsg *rm;
    struct MsgPort *rexx;

    if (!tg_gui_rexx_lib_open()) {
        tg_gui_rexx_script_log(slot, "not started: no rexxsyslib.library");
        return;
    }
    /* STRPTR: the strings are CONST_STRPTR on some systems, not on AROS */
    rm = CreateRexxMsg(tg_gui_rexx_port, (STRPTR)"rexx",
                       (STRPTR)tg_gui_rexx_port_name);
    if (rm == 0) {
        return;
    }
    rm->rm_Args[0] = TG_GUI_REXX_ARG(CreateArgstring(
        (CONST_STRPTR)path, (ULONG)strlen(path)));
    rm->rm_Args[1] = TG_GUI_REXX_ARG(CreateArgstring(
        (CONST_STRPTR)arg, (ULONG)strlen(arg)));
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
        tg_gui_rexx_script_log(slot, "not started: ARexx is not running");
        ClearRexxMsg(rm, 2UL);
        DeleteRexxMsg(rm);
        return;
    }
    tg_gui_rexx_script_msgs[slot] = rm;
    ++tg_gui_rexx_scripts_out;
    tg_gui_rexx_script_log(slot, "started");
}

void tg_gui_rexx_news_script(const tg_gui_state *state)
{
    static char name[TG_GUI_NAME_MAX * 2];
    int slot;

    if (state == 0 || state->arexx_news[0] == '\0' ||
        tg_gui_rexx_port == 0) {
        return;
    }
    for (slot = 0; slot < TG_GUI_REXX_NEWS_RUNNING_MAX; ++slot) {
        if (tg_gui_rexx_script_msgs[slot] == 0) {
            break;
        }
    }
    if (slot == TG_GUI_REXX_NEWS_RUNNING_MAX) {
        tg_gui_log("arexx: news scripts still running, none started");
        return;
    }
    /* the chat's name, its emoji as text and no style marks */
    tg_gui_emoji_expand_pairs(name, sizeof(name), state->notify_last_name);
    tg_gui_rexx_script(slot, state->arexx_news, name);
}

static void tg_gui_rexx_event_script(const tg_gui_state *state, int event)
{
    int slot = TG_GUI_REXX_NEWS_RUNNING_MAX + event;

    if (state->arexx_event[event][0] == '\0' || tg_gui_rexx_port == 0) {
        return;
    }
    if (tg_gui_rexx_script_msgs[slot] != 0) {
        tg_gui_rexx_script_log(slot, "still running, not started again");
        return;
    }
    tg_gui_rexx_script(slot, state->arexx_event[event],
                       tg_gui_arexx_event_word(event));
}

/* tg_gui_arexx_event_due's memory; the program quits only if it started. */
static int tg_gui_rexx_event_watch = 0;

void tg_gui_rexx_event_turn(const tg_gui_state *state)
{
    int event;

    if (state == 0) {
        return;
    }
    event = tg_gui_arexx_event_due(&tg_gui_rexx_event_watch,
                                   state->mode == TG_GUI_MODE_CHAT,
                                   tg_gui_session_is_open(),
                                   tg_gui_session_link_failures());
    if (event >= 0) {
        tg_gui_rexx_event_script(state, event);
    }
}

void tg_gui_rexx_quit_script(const tg_gui_state *state)
{
    if (state != 0 && tg_gui_rexx_event_watch != 0) {
        tg_gui_rexx_event_script(state, TG_GUI_AREXX_QUIT);
    }
}

/* A message come back to the port: one of the user's scripts, ended, is
   counted and freed (1); anything else is not ours to touch (0). */
static int tg_gui_rexx_script_back(struct Message *m)
{
    struct RexxMsg *rm = (struct RexxMsg *)m;
    char ended[80];
    int slot;

    for (slot = 0; slot < TG_GUI_REXX_RUNNING_MAX; ++slot) {
        if (tg_gui_rexx_script_msgs[slot] == rm) {
            break;
        }
    }
    if (slot == TG_GUI_REXX_RUNNING_MAX) {
        return 0;
    }
    tg_gui_rexx_script_msgs[slot] = 0;
    --tg_gui_rexx_scripts_out;
    if (rm->rm_Result1 != 0) {
        /* 5 with error 1 when the script was not found, for one */
        sprintf(ended, "ended with %ld (error %ld)",
                (long)rm->rm_Result1, (long)rm->rm_Result2);
        tg_gui_rexx_script_log(slot, ended);
    } else {
        tg_gui_rexx_script_log(slot, "ended");
    }
    /* no RXFF_RESULT asked: no result string to free */
    ClearRexxMsg(rm, 2UL);
    DeleteRexxMsg(rm);
    return 1;
}

#if defined(__m68k__)
#define TG_GUI_REXX_LONG_TEXT 4096
#else
#define TG_GUI_REXX_LONG_TEXT 16384
#endif
/* What MESSAGES and CONTACTS answer. */
static char tg_gui_rexx_long[TG_GUI_REXX_LONG_TEXT];

/* The script that waits for the end of its SENDFILE. */
static struct Message *tg_gui_rexx_file_msg = 0;

int tg_gui_rexx_file_ended(int rc)
{
    struct Message *m = tg_gui_rexx_file_msg;

    if (m == 0) {
        return 0;
    }
    tg_gui_rexx_file_msg = 0;
    tg_gui_session_batch_end();
    tg_gui_log(rc == 0 ? "arexx: file sent" : "arexx: file not sent");
    tg_gui_rexx_reply(m, rc == 0 ? 0L : 20L);
    return 1;
}

/* The row of the chat a command names, -1 when there is none or the list
   shows something else. */
static int tg_gui_rexx_listed(const tg_gui_state *state, const char *name)
{
    if (state->mode != TG_GUI_MODE_CHAT || state->in_search ||
        state->in_filter || state->forward_pick_active) {
        return -1;
    }
    return tg_gui_chat_named(state, name);
}

/* The same for the commands that ask something of Telegram. */
static int tg_gui_rexx_row(const tg_gui_state *state, const char *name)
{
    return tg_gui_session_is_open() ? tg_gui_rexx_listed(state, name) : -1;
}

/* CONTACTS: the names into tg_gui_rexx_long. They are read into the place
   of the online search's results, which the list may be showing. */
static long tg_gui_rexx_contacts(const tg_gui_state *state)
{
    int n;
    int k;

    tg_gui_rexx_long[0] = '\0';
    if (state->mode != TG_GUI_MODE_CHAT || state->in_search ||
        state->forward_pick_active) {
        return 5L;
    }
    n = tg_gui_session_contacts_run(stdout);
    if (n < 0) {
        return 20L;
    }
    for (k = 0; k < n; ++k) {
        (void)tg_gui_rexx_names_add(tg_gui_rexx_long,
                                    sizeof(tg_gui_rexx_long),
                                    tg_gui_session_search_name(k));
    }
    return 0L;
}

/* MESSAGES: into tg_gui_rexx_long, from the window or, for a chat named,
   from Telegram. */
static long tg_gui_rexx_messages(const tg_gui_state *state, char *arg)
{
    const char *chat = 0;
    int many = 0;
    int row;

    tg_gui_rexx_long[0] = '\0';
    if (!tg_gui_rexx_split_messages(arg, &chat, &many)) {
        return 10L;
    }
    if (chat[0] == '\0') {
        (void)tg_gui_rexx_messages_text(state, many, tg_gui_rexx_long,
                                        sizeof(tg_gui_rexx_long));
        return 0L;
    }
    row = tg_gui_rexx_row(state, chat);
    if (row < 0) {
        return 5L;
    }
    return tg_gui_session_messages_text(state->chats[row].index, many,
                                        tg_gui_rexx_long,
                                        sizeof(tg_gui_rexx_long),
                                        stdout) == 0
               ? 0L
               : 20L;
}

/* SENDFILE <chat> <file> [DOCUMENT] [CAPTION <text>]: 0 = it goes up, and is
   answered when it ends. */
static long tg_gui_rexx_sendfile(const tg_gui_state *state,
                                 struct Message *m, char *arg)
{
    const char *chat = 0;
    const char *path = 0;
    const char *caption = 0;
    int document = 0;
    int row;

    if (!state->arexx_send) {
        tg_gui_log("arexx: sendfile asked, but it is switched off");
        return 10L;
    }
    if (!tg_gui_rexx_split_send(arg, &chat, &path) ||
        !tg_gui_rexx_split_file(arg + (path - arg), &path, &document,
                                &caption)) {
        return 10L;
    }
    row = tg_gui_rexx_row(state, chat);
    if (row < 0 || tg_gui_session_transfer_busy()) {
        return 5L;
    }
    if (tg_gui_session_batch_begin_to(state->chats[row].index, stdout) != 0) {
        return 20L;
    }
    if ((document ? tg_gui_session_transfer_start_batch_file(path, caption,
                                                             stdout)
                  : tg_gui_session_transfer_start_batch_sole(
                        path, caption, stdout)) != 0) {
        tg_gui_session_batch_end();
        return 20L;
    }
    tg_gui_rexx_file_msg = m;
    return 0L;
}

/* The commands that need no window: the ones that answer with a text,
   SEND, SENDFILE and MARKREAD. 1 = this was one of them and it is
   answered (*sent says a message went out, so the window shows it); 0 =
   it is for the caller. */
int tg_gui_rexx_common(tg_gui_state *state, struct Message *m,
                              int code, char *arg, int *sent)
{
    char text[TG_GUI_NAME_MAX + 16];

    *sent = 0;
    if (code == TG_GUI_REXX_UNREAD) {
        unsigned long count;

        if (arg[0] != '\0') {
            int row = tg_gui_rexx_listed(state, arg);

            if (row < 0) {
                tg_gui_rexx_reply(m, 5L);
                return 1;
            }
            count = state->chats[row].unread > 0
                        ? (unsigned long)state->chats[row].unread : 0UL;
        } else {
            count = tg_gui_unread_total(state);
        }
        sprintf(text, "%lu", count);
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
    if (code == TG_GUI_REXX_MESSAGES || code == TG_GUI_REXX_CONTACTS) {
        long rc = code == TG_GUI_REXX_MESSAGES
                      ? tg_gui_rexx_messages(state, arg)
                      : tg_gui_rexx_contacts(state);

        tg_gui_rexx_reply_text(m, rc, tg_gui_rexx_long);
        return 1;
    }
    if (code == TG_GUI_REXX_HELP) {
        char help[200];

        tg_gui_rexx_help_text(help, sizeof(help));
        tg_gui_rexx_reply_text(m, 0L, help);
        return 1;
    }
    if (code == TG_GUI_REXX_STATUS) {
        tg_gui_rexx_reply_text(m, 0L,
                               state->mode != TG_GUI_MODE_CHAT ? "LOGIN"
                               : tg_gui_session_is_open()      ? "ONLINE"
                                                               : "OFFLINE");
        return 1;
    }
    if (code == TG_GUI_REXX_MARKREAD) {
        int row = tg_gui_rexx_row(state, arg);
        long rc = 5L;

        if (row >= 0 && state->chats[row].index == TG_GUI_SAVED_PEER_INDEX) {
            rc = 0L; /* always read */
        } else if (row >= 0) {
            rc = tg_gui_session_mark_unread(state->chats[row].index, 0,
                                            stdout) == 0
                     ? 0L
                     : 20L;
            *sent = rc == 0L;
        }
        tg_gui_rexx_reply(m, rc);
        return 1;
    }
    if (code == TG_GUI_REXX_SENDFILE) {
        long rc = tg_gui_rexx_sendfile(state, m, arg);

        if (rc != 0L) {
            tg_gui_rexx_reply(m, rc);
        }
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
        } else if ((row = tg_gui_rexx_row(state, chat)) < 0) {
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

void tg_gui_rexx_close(void)
{
    struct Message *m;
    int tries;

    if (tg_gui_rexx_port == 0) {
        return;
    }
    RemPort(tg_gui_rexx_port); /* nobody finds it from here on */
    (void)tg_gui_rexx_file_ended(1);
    /* Scripts still running answer here: a few seconds for them. */
    for (tries = 0; tries < 50; ++tries) {
        while ((m = GetMsg(tg_gui_rexx_port)) != 0) {
            if (m->mn_Node.ln_Type == NT_REPLYMSG) {
                (void)tg_gui_rexx_script_back(m);
            } else {
                tg_gui_rexx_reply(m, 20L); /* the program is going */
            }
        }
        if (tg_gui_rexx_scripts_out <= 0) {
            break;
        }
        Delay(5L);
    }
    if (tg_gui_rexx_scripts_out > 0) {
        /* One that does not end would answer into freed memory: the port
           stays, deaf, and its few bytes with it. */
        tg_gui_rexx_port->mp_Flags = PA_IGNORE;
        memset(tg_gui_rexx_script_msgs, 0, sizeof(tg_gui_rexx_script_msgs));
        tg_gui_rexx_scripts_out = 0;
        tg_gui_log("arexx: a script still runs: its port stays");
    } else {
        DeleteMsgPort(tg_gui_rexx_port);
    }
    tg_gui_rexx_port = 0;
    tg_gui_rexx_lib_close();
}

unsigned long tg_gui_rexx_sigmask(void)
{
    return tg_gui_rexx_port != 0 ? (1UL << tg_gui_rexx_port->mp_SigBit)
                                 : 0UL;
}

/* The next command waiting at the port: its code (TG_GUI_REXX_*) and, for
   OPEN, the chat's name. The message comes back to be answered with
   tg_gui_rexx_reply once the command is done; 0 = nothing waiting. */
struct Message *tg_gui_rexx_get(int *code, char *arg,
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
    /* A script's message back is no command: freed, and the next. */
    while ((m = GetMsg(tg_gui_rexx_port)) != 0 &&
           m->mn_Node.ln_Type == NT_REPLYMSG) {
        (void)tg_gui_rexx_script_back(m);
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

#else

typedef int tg_gui_rexx_not_here; /* no empty file */

#endif
