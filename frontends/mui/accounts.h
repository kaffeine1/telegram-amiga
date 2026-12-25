/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Several accounts, one at a time. The first one's files are where they
 * always were, each other has a drawer of its own (accounts/2 and on) that
 * is made the current one before anything is read: going to another account
 * is a new start of the program, so nothing of the one can get into the
 * other. Who they are is in data/telegram-accounts.txt.
 */
#ifndef AMIGRAM_MUI_ACCOUNTS_H
#define AMIGRAM_MUI_ACCOUNTS_H

#define ACCOUNTS_MAX 6
#define ACCOUNTS_NAME 96

/* Before anything is read: into the drawer of the account in use. */
void accounts_enter(void);
/* When everything is written: back, and 1 = the program is wanted again. */
int accounts_leave(void);

/* How many there are, 0 = never more than one. */
int accounts_count(void);
int accounts_number(int k);       /* of the k-th; its drawer's too */
const char *accounts_name(int k); /* UTF-8, "" = not known */
int accounts_now(void);           /* the number of the one in use */
/* The one in use is signed in, as `name` (UTF-8, "" = not known yet). */
void accounts_signed(const char *name);
/* The next start is another one's... */
int accounts_choose(int number);
/* ...or a new one's, that takes the looks of this one with it. Only once:
   if nobody signs in, the start after that is this one's again. */
int accounts_add(void);
/* The one in use has logged out: the next start is one of the others', or
   a new login. */
void accounts_out(void);
/* The program begins again as it is: the one in `use`, or a new login. */
void accounts_again(void);
/* 1 = the one in use is new, and there are others to go back to. */
int accounts_new(void);

/* The program again, after this one: the drawer is the first account's. */
void accounts_start(void);

#if defined(__MORPHOS__)
/* The program's own file, whatever its name is. 1 = out has its path. */
int accounts_program(char *out, unsigned long size);
#endif

#endif
