/* What a person's page says of them, in words. */
#ifndef PERSON_H
#define PERSON_H

#include "tg_gui_session.h"

/* "12 May 1990 (36 years old)": `today` is the day it is, as
   tg_gui_message's, 0 = not known. 1 = it is their birthday. */
int person_born(char *out, unsigned long size, const tg_gui_page *p,
                unsigned long today);
/* Whether it is open, then a line for the days that have the same hours:
   "Mon - Fri: 09:00 - 18:00". */
void person_hours(char *out, unsigned long size, const tg_gui_page *p);
/* The address of a map with their place on it. */
#define PERSON_MAP 860
void person_map(char *out, const tg_gui_page *p);

#endif
