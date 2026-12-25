/* What a person's page says of them, in words: how old they are, and when
   their shop is open. */
#include "person.h"
#include "dv.h"
#include "hours.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_strings.h"

#include <stdio.h>
#include <string.h>

#define PERSON_LINE 100

int person_born(char *out, unsigned long size, const tg_gui_page *p,
                unsigned long today)
{
    char month[DV_MONTH_TEXT];
    char old[48];
    int y;
    int m;
    int d;
    int years;

    out[0] = '\0';
    if (p->day < 1 || p->day > 31 || p->month < 1 || p->month > 12) {
        return 0;
    }
    dv_month_text(month, p->year, p->month);
    if (p->year == 0) {
        *strrchr(month, ' ') = '\0';
    }
    sprintf(old, "%d %.40s", p->day, month);
    sprintf(out, "%.*s", (int)size - 1, old);
    if (today == 0UL) {
        return 0;
    }
    dv_date_of(today, &y, &m, &d);
    years = y - p->year - (m < p->month || (m == p->month && d < p->day));
    if (p->year > 0 && years > 1 &&
        strlen(out) + sizeof(old) + 4UL < size) {
        tg_locale_format(old, sizeof(old), TG_STR(MSG_X_YEARS_OLD),
                         (unsigned long)years);
        sprintf(out + strlen(out), " (%s)", old);
    }
    return m == p->month && d == p->day;
}

/* "Mon": the day'th word there. */
static void person_week(char out[12], int day)
{
    const char *week = TG_STR(MSG_DV_WEEKDAYS);
    int n = 0;

    while (day > 0 && *week != '\0') {
        day -= *week++ == ' ';
    }
    while (n < 11 && week[n] != '\0' && week[n] != ' ') {
        out[n] = week[n];
        ++n;
    }
    out[n] = '\0';
}

void person_hours(char *out, unsigned long size, const tg_gui_page *p)
{
    static char line[7][PERSON_LINE];
    static tg_business_hours hours;
    static hours_week week;
    const tg_business_zone *zone =
        tg_gui_session_zone(tg_gui_session_zone_find(p->zone));
    unsigned long at;
    int day;

    hours.count = p->hours < 0 ? 0 : p->hours;
    memcpy(hours.open, p->open, sizeof(hours.open));
    hours_state(out, size,
                zone != 0 && hours.count > 0
                    ? hours_until((const unsigned short (*)[2])hours.open,
                                  hours.count,
                                  hours_now(tg_gui_session_server_time(),
                                            zone->offset))
                : p->open_now ? 0L
                              : -1L);
    if (hours.count == 0) {
        return;
    }
    hours_split(&week, &hours);
    for (day = 0; day < 7; ++day) {
        hours_day_text(line[day], sizeof(line[day]), &week, day);
    }
    for (day = 0; day < 7;) {
        char first[12];
        char last[12];
        int to = day;

        while (to < 6 && strcmp(line[to + 1], line[day]) == 0) {
            ++to;
        }
        person_week(first, day);
        person_week(last, to);
        at = (unsigned long)strlen(out);
        if (at + PERSON_LINE + 32UL < size) {
            sprintf(out + at, "\n%s%s%s: %s", first, to > day ? " - " : "",
                    to > day ? last : "", line[day]);
        }
        day = to + 1;
    }
}

void person_map(char *out, const tg_gui_page *p)
{
    static const char hex[] = "0123456789ABCDEF";
    const char *from = tg_locale_utf8(p->place);
    char at[40];
    char *to;

    strcpy(out, "https://maps.google.com/maps?q=");
    out += strlen(out);
    if (p->point) {
        tg_mtproto_format_coordinates(p->lat, p->lon, at);
        from = at;
    }
    for (to = out; *from != '\0' && to - out < PERSON_MAP - 64; ++from) {
        unsigned char c = (unsigned char)*from;

        if (p->point ? c != ' ' : (c | 32) >= 'a' && (c | 32) <= 'z') {
            *to++ = (char)c;
        } else if (c >= '0' && c <= '9') {
            *to++ = (char)c;
        } else if (c != ' ' || !p->point) {
            *to++ = '%';
            *to++ = hex[c >> 4];
            *to++ = hex[c & 15];
        }
    }
    strcpy(to, "&z=16");
}
