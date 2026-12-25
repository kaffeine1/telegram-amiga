/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Several accounts, one at a time: their drawers, and who is in use.
 */

#include "accounts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tg_file.h"
#include "tg_gui_frontend.h"
#include "tg_platform.h"
#include "tg_version.h"

#if defined(__MORPHOS__)
#include <dos/dostags.h>
#include <proto/dos.h>
#include <proto/exec.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define ACCOUNTS_FILE "data/telegram-accounts.txt"
#define ACCOUNTS_RESTART "data/telegram-restart.txt"

static struct {
    int count;
    int number[ACCOUNTS_MAX];
    char name[ACCOUNTS_MAX][ACCOUNTS_NAME];
    int use;
    int next; /* a new one, for one start; 0 = none */
    int now;
    int again;
} accounts = {0, {0}, {{0}}, 1, 0, 1, 0};

/* ---- The drawers ---- */

static int accounts_away; /* the current drawer is not the first one's */

#if defined(__MORPHOS__)
static BPTR accounts_home;

static int accounts_go(const char *drawer)
{
    BPTR lock = Lock((CONST_STRPTR)drawer, SHARED_LOCK);

    if (lock == 0) {
        return 0;
    }
    accounts_home = CurrentDir(lock);
    accounts_away = 1;
    return 1;
}

static void accounts_back(void)
{
    if (accounts_away) {
        UnLock(CurrentDir(accounts_home));
        accounts_away = 0;
    }
}

static void accounts_drawer(const char *path)
{
    BPTR lock = CreateDir((CONST_STRPTR)path);

    if (lock != 0) {
        UnLock(lock);
    }
}
#else
static char accounts_home[1024];

static int accounts_go(const char *drawer)
{
    if (getcwd(accounts_home, sizeof(accounts_home)) == 0 ||
        chdir(drawer) != 0) {
        return 0;
    }
    accounts_away = 1;
    return 1;
}

static void accounts_back(void)
{
    if (accounts_away && chdir(accounts_home) == 0) {
        accounts_away = 0;
    }
}

static void accounts_drawer(const char *path)
{
    (void)mkdir(path, 0700);
}
#endif

/* "" for the first one's. */
static void accounts_path(char *out, int number, const char *file)
{
    if (number == 1) {
        strcpy(out, file);
    } else {
        sprintf(out, "accounts/%d%s%s", number, file[0] != '\0' ? "/" : "",
                file);
    }
}

/* Work in the first one's drawer, and back to where we were. */
static int accounts_out_of(void)
{
    int away = accounts_away;

    accounts_back();
    return away;
}

static void accounts_into(int away)
{
    char path[40];

    if (away) {
        accounts_path(path, accounts.now, "");
        (void)accounts_go(path);
    }
}

/* ---- Who they are ---- */

static int accounts_at(int number)
{
    int k;

    for (k = 0; k < accounts.count; ++k) {
        if (accounts.number[k] == number) {
            return k;
        }
    }
    return -1;
}

static void accounts_load(void)
{
    char line[ACCOUNTS_NAME + 32];
    FILE *f = fopen(ACCOUNTS_FILE, "rb");

    accounts.count = 0;
    accounts.use = 1;
    accounts.next = 0;
    while (f != 0 && fgets(line, (int)sizeof(line), f) != 0) {
        int number = 0;
        char *name = strchr(line, ' ');

        line[strcspn(line, "\r\n")] = '\0';
        if (name == 0) {
            continue;
        }
        *name++ = '\0';
        number = atoi(strcmp(line, "use") == 0 || strcmp(line, "next") == 0
                          ? name
                          : line);
        if (number < 1 || number > ACCOUNTS_MAX) {
            continue;
        }
        if (strcmp(line, "use") == 0) {
            accounts.use = number;
        } else if (strcmp(line, "next") == 0) {
            accounts.next = number;
        } else if (accounts.count < ACCOUNTS_MAX && accounts_at(number) < 0) {
            accounts.number[accounts.count] = number;
            strncpy(accounts.name[accounts.count], name, ACCOUNTS_NAME - 1U);
            accounts.name[accounts.count][ACCOUNTS_NAME - 1] = '\0';
            ++accounts.count;
        }
    }
    if (f != 0) {
        fclose(f);
    }
    if (accounts.count > 0 && accounts_at(accounts.use) < 0) {
        accounts.use = accounts.number[0];
    }
}

static int accounts_save(void)
{
    int away = accounts_out_of();
    FILE *f = tg_file_fopen_replace(ACCOUNTS_FILE, "wb");
    int ok = f != 0;
    int k;

    if (f != 0) {
        fprintf(f, "use %d\n", accounts.use);
        if (accounts.next != 0) {
            fprintf(f, "next %d\n", accounts.next);
        }
        for (k = 0; k < accounts.count; ++k) {
            fprintf(f, "%d %s\n", accounts.number[k], accounts.name[k]);
        }
        ok = !ferror(f);
        ok = fclose(f) == 0 && ok;
    }
    accounts_into(away);
    return ok;
}

void accounts_enter(void)
{
    char path[40];

    accounts_load();
    accounts.now = accounts.next != 0 ? accounts.next : accounts.use;
    if (accounts.next != 0) {
        accounts.next = 0;
        (void)accounts_save();
    }
    if (accounts.now != 1) {
        accounts_path(path, accounts.now, "");
        if (!accounts_go(path)) {
            accounts.now = 1;
        }
    }
}

int accounts_leave(void)
{
    accounts_back();
    return accounts.again;
}

int accounts_count(void)
{
    return accounts.count;
}

int accounts_number(int k)
{
    return accounts.number[k];
}

const char *accounts_name(int k)
{
    return accounts.name[k];
}

int accounts_now(void)
{
    return accounts.now;
}

int accounts_new(void)
{
    return accounts.count > 0 && accounts_at(accounts.now) < 0;
}

void accounts_signed(const char *name)
{
    int k = accounts_at(accounts.now);
    int was = k;

    if (k < 0) {
        if (accounts.count == ACCOUNTS_MAX ||
            (accounts.now == 1 && accounts.count == 0 && name[0] == '\0')) {
            return; /* the only one, as ever */
        }
        for (k = accounts.count++;
             k > 0 && accounts.number[k - 1] > accounts.now; --k) {
            accounts.number[k] = accounts.number[k - 1];
            strcpy(accounts.name[k], accounts.name[k - 1]);
        }
        accounts.number[k] = accounts.now;
        accounts.name[k][0] = '\0';
    }
    if (was >= 0 && accounts.use == accounts.now &&
        (name[0] == '\0' || strncmp(accounts.name[k], name,
                                    ACCOUNTS_NAME - 1U) == 0)) {
        return;
    }
    if (name[0] != '\0') {
        strncpy(accounts.name[k], name, ACCOUNTS_NAME - 1U);
        accounts.name[k][ACCOUNTS_NAME - 1] = '\0';
    }
    accounts.use = accounts.now;
    if (accounts.count > 1) { /* one alone needs no list */
        (void)accounts_save();
    }
}

int accounts_choose(int number)
{
    if (accounts_at(number) < 0) {
        return 0;
    }
    accounts.use = number;
    accounts.again = accounts_save();
    return accounts.again;
}

/* What a new account takes along: how the program looks and behaves, the
   way to Telegram; nothing that says who somebody is. */
static void accounts_copy(int from, int to)
{
    static const char *const kept[] = {
        "data/telegram-api.txt",      "data/telegram-mui.txt",
        "data/telegram-proxy.txt",    "data/telegram-keys.txt",
        "data/telegram-gui-win.txt",  "data/telegram-downloads.txt",
        "data/telegram-player.txt",   "data/telegram-shortcuts.txt",
        "data/telegram-photos.txt",   "data/telegram-emoji.txt",
        "data/telegram-emoticons.txt", "data/telegram-markdown.txt",
        "data/telegram-notify.txt",   "data/telegram-arexx.txt",
        "data/telegram-device.txt"};
    char bytes[1024];
    char path[80];
    size_t n;
    unsigned int k;

    for (k = 0U; k < sizeof(kept) / sizeof(kept[0]); ++k) {
        FILE *in;
        FILE *out;

        accounts_path(path, from, kept[k]);
        in = fopen(path, "rb");
        if (in == 0) {
            continue;
        }
        accounts_path(path, to, kept[k]);
        out = tg_file_fopen_replace(path, "wb");
        while (out != 0 && (n = fread(bytes, 1U, sizeof(bytes), in)) > 0U) {
            (void)fwrite(bytes, 1U, n, out);
        }
        if (out != 0) {
            fclose(out);
        }
        fclose(in);
    }
}

int accounts_add(void)
{
    char path[80];
    int away;
    int n = 1;

    while (n <= ACCOUNTS_MAX &&
           (n == accounts.now || accounts_at(n) >= 0)) {
        ++n;
    }
    if (n > ACCOUNTS_MAX) {
        return 0;
    }
    away = accounts_out_of();
    if (n != 1) {
        accounts_drawer("accounts");
        accounts_path(path, n, "");
        accounts_drawer(path);
        accounts_path(path, n, "data");
        accounts_drawer(path);
        accounts_path(path, n, "avatars");
        accounts_drawer(path);
        accounts_copy(accounts.now, n);
    }
    accounts_into(away);
    accounts.next = n;
    accounts.again = accounts_save();
    return accounts.again;
}

void accounts_again(void)
{
    accounts.again = 1;
}

void accounts_out(void)
{
    int k = accounts_at(accounts.now);

    if (k >= 0) {
        --accounts.count;
        for (; k < accounts.count; ++k) {
            accounts.number[k] = accounts.number[k + 1];
            strcpy(accounts.name[k], accounts.name[k + 1]);
        }
        accounts.use = accounts.count > 0 ? accounts.number[0] : 1;
        (void)accounts_save();
    }
    accounts.again = 1;
}

/* ---- The program again ---- */

#if defined(__MORPHOS__)
/* The file name in the program's drawer, its whole path in out. */
static int accounts_beside(const char *name, char *out, unsigned long size)
{
    BPTR lock;

    if (NameFromLock(GetProgramDir(), (STRPTR)out, (LONG)size) == 0 ||
        AddPart((STRPTR)out, FilePart((CONST_STRPTR)name), (ULONG)size) == 0) {
        return 0;
    }
    lock = Lock((CONST_STRPTR)out, SHARED_LOCK);
    if (lock != 0) {
        UnLock(lock);
    }
    return lock != 0;
}

/* The program's own file, whatever its name is: from a Shell the command's,
   from the Workbench the process has it. */
int accounts_program(char *out, unsigned long size)
{
    char name[108];
    const char *task = (const char *)FindTask(0)->tc_Node.ln_Name;

    name[0] = '\0';
    if (GetProgramName((STRPTR)name, (LONG)sizeof(name)) == 0 ||
        name[0] == '\0') {
        sprintf(name, "%.100s", task != 0 ? task : "");
    }
    return (name[0] != '\0' && accounts_beside(name, out, size)) ||
           accounts_beside(TG_APP_NAME, out, size);
}

void accounts_start(void)
{
    char program[300];
    char home[256];
    char command[340];
    BPTR here = Lock((CONST_STRPTR) "", SHARED_LOCK);
    BPTR in;
    BPTR out;
    FILE *f;
    int ok = here != 0 &&
             NameFromLock(here, (STRPTR)home, (LONG)sizeof(home)) != 0;

    if (here != 0) {
        UnLock(here);
    }
    if (!ok || !accounts_program(program, sizeof(program)) ||
        strchr(home, '"') != 0 || strchr(program, '"') != 0) {
        return;
    }
    f = fopen(ACCOUNTS_RESTART, "w");
    if (f == 0) {
        return;
    }
    fprintf(f, "Stack %lu\nCD \"%s\"\n\"%s\" --gui-live "
               "data/telegram-peers.txt\n",
            (unsigned long)TG_PLATFORM_SAFE_STACK_SIZE, home, program);
    if (fclose(f) != 0) {
        return;
    }
    strcpy(command, "Execute \"");
    strcat(command, home);
    (void)AddPart((STRPTR)(command + 9), (CONST_STRPTR)ACCOUNTS_RESTART,
                  sizeof(command) - 12U);
    strcat(command, "\"");
    in = Open((CONST_STRPTR) "NIL:", MODE_OLDFILE);
    out = Open((CONST_STRPTR) "NIL:", MODE_NEWFILE);
    if (in == 0 || out == 0 ||
        SystemTags((CONST_STRPTR)command, SYS_Input, (ULONG)in, SYS_Output,
                   (ULONG)out, SYS_Asynch, TRUE, NP_StackSize, 65536UL,
                   TAG_DONE) == -1) {
        if (in != 0) {
            Close(in);
        }
        if (out != 0) {
            Close(out);
        }
    }
}
#else
void accounts_start(void)
{
}
#endif

/* ---- What the start and the end of the program call ---- */

void tg_gui_frontend_home(int leave)
{
    if (!leave) {
        accounts_enter();
    } else if (accounts_leave()) {
        accounts_start();
    }
}
