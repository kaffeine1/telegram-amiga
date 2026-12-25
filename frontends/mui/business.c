/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * See business.h.
 */

#include "business.h"

#include "account.h"
#include "autos.h"
#include "column.h"
#include "hours.h"
#include "links.h"
#include "replies.h"
#include "tg_business.h"
#include "tg_charset.h"
#include "tg_gui_driver.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"

#include <stdio.h>
#include <string.h>

/* What a page's rows do, beside those that lead to another page. */
#define BUSINESS_TURN 1     /* the switch over all the rest */
#define BUSINESS_CLEAR 2
#define BUSINESS_ADD 3
#define BUSINESS_WHOLE 4
#define BUSINESS_ADDRESS 5
#define BUSINESS_MAP 6
#define BUSINESS_WEEK 10    /* + which day */
#define BUSINESS_TIME 20    /* + which of the day's times */
#define BUSINESS_TIME_OFF 60
#define BUSINESS_ZONE 100   /* + which zone */

#define BUSINESS_ADDRESS_MOST 96 /* letters */

/* What is being changed, till it is saved. */
static tg_business_hours business_hours;
static hours_week business_week;
static tg_business_place business_place;
static int business_day; /* whose page it is, 0 = Monday */
static int business_time; /* the time in the box, -1 = one more */
static business_box business_fields;

int business_is_page(int page)
{
    return page >= BUSINESS_MAIN && page <= BUSINESS_PAGES_LAST;
}

/* "Monday": the day'th word there. */
static const char *business_day_name(int day)
{
    static char name[40];
    const char *week = TG_STR(MSG_M_BIZ_DAYS);
    int n = 0;

    for (; day > 0 && *week != '\0'; ++week) {
        day -= *week == ' ';
    }
    while (week[n] != '\0' && week[n] != ' ' && n < (int)sizeof(name) - 1) {
        name[n] = week[n];
        ++n;
    }
    name[n] = '\0';
    return name;
}

const char *business_title(int page)
{
    static char place[40];

    if (autos_is_page(page)) {
        return autos_title(page);
    }
    if (links_is_page(page)) {
        return links_title(page);
    }
    switch (page) {
    case BUSINESS_HOURS:
        return TG_STR(MSG_X_BUSINESS_HOURS);
    case BUSINESS_DAY:
        return business_day_name(business_day);
    case BUSINESS_ZONES:
        return TG_STR(MSG_M_BIZ_ZONE);
    case BUSINESS_PLACE:
        column_plain(place, sizeof(place), TG_STR(MSG_G_LOCATION));
        return place;
    case BUSINESS_REPLIES:
        return TG_STR(MSG_M_BIZ_REPLIES);
    case BUSINESS_REPLY:
        return replies_title();
    default:
        return TG_STR(MSG_M_BIZ_TITLE);
    }
}

int business_back(int page)
{
    return page == BUSINESS_MAIN ? 0
           : page == BUSINESS_REPLY ? replies_from()
           : page == BUSINESS_LINK  ? BUSINESS_LINKS
           : autos_is_page(page)    ? autos_back(page)
           : page == BUSINESS_DAY || page == BUSINESS_ZONES ? BUSINESS_HOURS
                                                            : BUSINESS_MAIN;
}

/* The hours as they are, to be changed; none yet are those of an office. */
static void business_hours_begin(void)
{
    const tg_business *b = tg_gui_session_business();
    const tg_business_zone *zone;
    int day;

    business_hours = b->hours;
    hours_split(&business_week, &business_hours);
    if (!b->hours.there) {
        for (day = 0; day < 5; ++day) {
            business_week.count[day] = 1;
            business_week.time[day][0][0] = 9 * 60;
            business_week.time[day][0][1] = 18 * 60;
        }
        zone = tg_gui_session_zone(tg_gui_session_zone_here());
        business_hours.zone[0] = '\0';
        if (zone != 0) {
            strcpy(business_hours.zone, zone->id);
        }
    }
}

int business_read(int page)
{
    int rc = 0;

    if (page == BUSINESS_MAIN) {
        rc = tg_gui_session_business_read(stdout);
        if (rc == 0 && tg_gui_session_business()->hours.there) {
            (void)tg_gui_session_zones(stdout); /* is it open now? */
        }
        if (rc == 0 && tg_gui_session_premium()) {
            (void)tg_gui_session_quick_read(1, stdout);
        }
    } else if (page == BUSINESS_HOURS) {
        rc = tg_gui_session_zones(stdout) < 0 ? -1 : 0;
        business_hours_begin();
    } else if (page == BUSINESS_REPLIES || page == BUSINESS_REPLY) {
        rc = replies_read(page);
    } else if (autos_is_page(page)) {
        rc = autos_read();
    } else if (links_is_page(page)) {
        rc = links_read(page);
    }
    return rc;
}

business_box *business_box_new(void)
{
    memset(&business_fields, 0, sizeof(business_fields));
    return &business_fields;
}

void business_utf8(char *out, unsigned long size, const char *typed)
{
    unsigned long n = 0UL;

    for (; *typed != '\0' && n + 8UL < size; ++typed) {
        n += tg_charset_utf8_put(
            tg_charset_to_unicode((unsigned char)*typed), out + n);
    }
    out[n] = '\0';
}

void business_letters(char *out, unsigned long size, const char *text,
                      int most)
{
    unsigned long n = 0UL;
    unsigned long k;

    for (k = 0UL; text[k] != '\0' && k + 1UL < size; ++k) {
        if (((unsigned char)text[k] & 0xc0U) != 0x80U) { /* a new one */
            n = k;
            if (most-- == 0) {
                break;
            }
        }
        out[k] = text[k];
    }
    if (text[k] == '\0') { /* all of it */
        n = k;
    }
    out[n] = '\0';
}

void business_note(settings *set, const char *text)
{
    settings_add(set, DV_INFO_FIELD, 0, DV_ICON_INFO, "")->text = text;
}

void business_pick(settings *set, int id, const char *text, int on)
{
    (void)settings_add(set, DV_INFO_LINE, id,
                       on ? DV_ICON_CHECK : DV_INFO_NO_ICON, text);
}

void business_door(settings *set, int id, int icon, const char *text,
                   const char *value)
{
    dv_info_row *row = settings_add(set, DV_INFO_LINE, id, icon, text);

    row->on = 1;
    column_plain(row->value, sizeof(row->value), value);
}

/* In how many minutes the shop opens, 0 = it is open, -1 = not known. */
static long business_until(const tg_business *b)
{
    const tg_business_zone *zone =
        tg_gui_session_zone(tg_gui_session_zone_find(b->hours.zone));

    if (zone == 0) {
        return b->hours.open_now ? 0L : -1L;
    }
    return hours_until((const unsigned short (*)[2])b->hours.open,
                       b->hours.count,
                       hours_now(tg_gui_session_server_time(), zone->offset));
}

/* The first page: what there is, and how each is set. */
static void business_main(settings *set)
{
    const tg_business *b = tg_gui_session_business();
    const char *none = TG_STR(MSG_W_V_NONE);
    const char *off = TG_STR(MSG_W_V_OFF);
    char text[256];
    int n;

    tg_gui_driver_text_from_utf8(text, sizeof(text), b->place.address);
    business_door(set, BUSINESS_PLACE, DV_ICON_PLACE, TG_STR(MSG_G_LOCATION),
                  !b->place.there || text[0] == '\0' ? none : text);
    business_door(set, BUSINESS_HOURS, DV_ICON_LATER,
                  TG_STR(MSG_X_BUSINESS_HOURS),
                  !b->hours.there            ? none
                  : business_until(b) == 0L ? TG_STR(MSG_X_OPEN_NOW)
                                             : TG_STR(MSG_X_CLOSED_NOW));
    for (n = 0; tg_gui_session_quick(n) != 0; ++n) {
    }
    sprintf(text, "%d", n);
    business_door(set, BUSINESS_REPLIES, DV_ICON_REPLY,
                  TG_STR(MSG_M_BIZ_REPLIES), n > 0 ? text : none);
    business_door(set, BUSINESS_HELLO, DV_ICON_SMILE, TG_STR(MSG_M_BIZ_HELLO),
                  b->hello.there ? TG_STR(MSG_W_V_ON) : off);
    business_door(set, BUSINESS_AWAY, DV_ICON_MOON, TG_STR(MSG_M_BIZ_AWAY),
                  b->away.there ? TG_STR(MSG_W_V_ON) : off);
    business_door(set, BUSINESS_LINKS, DV_ICON_LINK, TG_STR(MSG_M_BIZ_LINKS),
                  "");
    tg_gui_driver_text_from_utf8(text, sizeof(text),
                                 b->intro.title[0] != '\0' ? b->intro.title
                                                           : b->intro.text);
    business_door(set, BUSINESS_INTRO, DV_ICON_EDIT, TG_STR(MSG_M_BIZ_INTRO),
                  !b->intro.there || text[0] == '\0' ? none : text);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    business_note(set, TG_STR(MSG_M_BIZ_ABOUT));
    if (!tg_gui_session_premium()) {
        business_note(set, TG_STR(MSG_M_BIZ_PREMIUM));
    }
}

/* "Rome, UTC +1:00". */
static void business_zone_text(char *out, unsigned long size,
                               const tg_business_zone *zone)
{
    char name[96];
    long off = zone->offset < 0L ? -zone->offset : zone->offset;

    tg_gui_driver_text_from_utf8(name, sizeof(name), zone->name);
    sprintf(out, "%.*s, UTC %c%ld:%02ld", (int)size - 20, name,
            zone->offset < 0L ? '-' : '+', off / 3600L, off / 60L % 60L);
}

static void business_hours_rows(settings *set)
{
    const tg_business_zone *zone =
        tg_gui_session_zone(tg_gui_session_zone_find(business_hours.zone));
    char text[64];
    int day;

    settings_add(set, DV_INFO_SWITCH, BUSINESS_TURN, DV_ICON_LATER,
                 TG_STR(MSG_M_BIZ_HOURS_SHOW))
        ->on = business_hours.there;
    if (business_hours.there) {
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        for (day = 0; day < 7; ++day) {
            hours_day_text(text, sizeof(text), &business_week, day);
            business_door(set, BUSINESS_WEEK + day, -1,
                          business_day_name(day), text);
        }
        (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
        if (zone != 0) {
            business_zone_text(text, sizeof(text), zone);
        } else {
            sprintf(text, "%.39s", business_hours.zone);
        }
        business_door(set, BUSINESS_ZONES, -1,
                      TG_STR(MSG_M_BIZ_ZONE), text);
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    business_note(set, TG_STR(MSG_M_BIZ_HOURS_NOTE));
}

static void business_day_rows(settings *set)
{
    static char said[TG_BUSINESS_TIMES][32];
    const hours_week *w = &business_week;
    int open = w->count[business_day] > 0;
    int whole = open && w->time[business_day][0][0] == 0 &&
                w->time[business_day][0][1] >= HOURS_DAY;
    char to[8];
    int k;

    business_pick(set, BUSINESS_CLEAR, TG_STR(MSG_X_DAY_CLOSED), !open);
    business_pick(set, BUSINESS_WHOLE, TG_STR(MSG_X_DAY_WHOLE), whole);
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    for (k = 0; !whole && k < w->count[business_day]; ++k) {
        hours_clock(said[k], w->time[business_day][k][0]);
        hours_clock(to, w->time[business_day][k][1]);
        strcat(strcat(said[k], " - "), to);
        (void)settings_add(set, DV_INFO_LINE, BUSINESS_TIME + k,
                           DV_ICON_LATER, said[k]);
        (void)settings_add(set, DV_INFO_DANGER, BUSINESS_TIME_OFF + k,
                           DV_INFO_NO_ICON, TG_STR(MSG_M_REMOVE));
    }
    if (!whole) {
        (void)settings_add(set, DV_INFO_MORE, BUSINESS_ADD,
                           DV_INFO_NO_ICON, TG_STR(MSG_M_BIZ_HOURS_ADD));
    }
}

static void business_zone_rows(settings *set)
{
    const tg_business_zone *zone;
    char text[64];
    int k;

    for (k = 0; (zone = tg_gui_session_zone(k)) != 0; ++k) {
        business_zone_text(text, sizeof(text), zone);
        business_pick(set, BUSINESS_ZONE + k, text,
                      strcmp(zone->id, business_hours.zone) == 0);
    }
}

static void business_place_rows(settings *set)
{
    static char address[300];
    static char at[40];

    tg_gui_driver_text_from_utf8(address, sizeof(address),
                                 business_place.address);
    if (address[0] != '\0') {
        dv_info_row *row = settings_add(set, DV_INFO_FIELD, BUSINESS_ADDRESS,
                                        DV_ICON_PLACE, "");

        row->text = address;
        row->sub = TG_STR(MSG_M_BIZ_ADDRESS);
    } else {
        business_door(set, BUSINESS_ADDRESS, DV_ICON_PLACE,
                      TG_STR(MSG_M_BIZ_ADDRESS), TG_STR(MSG_W_V_NONE));
    }
    if (business_place.point) {
        dv_info_row *row = settings_add(set, DV_INFO_FIELD, BUSINESS_MAP,
                                        DV_ICON_SEARCH, "");

        tg_mtproto_format_coordinates(business_place.lat, business_place.lon,
                                      at);
        row->text = at;
        row->sub = TG_STR(MSG_M_BIZ_MAP);
    } else {
        (void)settings_add(set, DV_INFO_LINE, BUSINESS_MAP, DV_ICON_SEARCH,
                           TG_STR(MSG_M_BIZ_MAP));
    }
    if (business_place.point || address[0] != '\0') {
        (void)settings_add(set, DV_INFO_DANGER, BUSINESS_CLEAR,
                           DV_ICON_DELETE, TG_STR(MSG_M_REMOVE));
    }
    (void)settings_add(set, DV_INFO_GAP, 0, -1, "");
    business_note(set, TG_STR(MSG_M_BIZ_PLACE_NOTE));
}

void business_rows(settings *set, int page)
{
    switch (page) {
    case BUSINESS_HOURS:
        business_hours_rows(set);
        break;
    case BUSINESS_DAY:
        business_day_rows(set);
        break;
    case BUSINESS_ZONES:
        business_zone_rows(set);
        break;
    case BUSINESS_PLACE:
        business_place_rows(set);
        break;
    case BUSINESS_REPLIES:
    case BUSINESS_REPLY:
        replies_rows(set, page);
        break;
    case BUSINESS_HELLO:
    case BUSINESS_AWAY:
    case BUSINESS_WHO:
        autos_rows(set, page);
        break;
    case BUSINESS_LINKS:
    case BUSINESS_LINK:
    case BUSINESS_INTRO:
        links_rows(set, page);
        break;
    default:
        business_main(set);
        break;
    }
}

/* The box for one time of the day: the k'th, or one more, which is offered
   after the last. */
static int business_time_box(int k)
{
    static char text[2][8];
    const hours_week *w = &business_week;
    business_box *f = business_box_new();
    int n = w->count[business_day];
    int from = 8 * 60;
    int to = 20 * 60;

    if (k >= 0) {
        from = w->time[business_day][k][0];
        to = w->time[business_day][k][1];
    } else if (n > 0) {
        from = w->time[business_day][n - 1][1] + 30;
        from = from > HOURS_DAY - 60 ? HOURS_DAY - 60 : from;
        to = from + 240 > HOURS_DAY ? HOURS_DAY : from + 240;
    }
    business_time = k;
    hours_clock(text[0], from);
    hours_clock(text[1], to);
    f->title = business_day_name(business_day);
    f->note = TG_STR(MSG_M_BIZ_TIME_NOTE);
    f->go = TG_STR(MSG_W_OK_WORD);
    f->count = 2;
    f->label[0] = TG_STR(MSG_M_BIZ_OPENING);
    f->label[1] = TG_STR(MSG_M_BIZ_CLOSING);
    f->text[0] = text[0];
    f->text[1] = text[1];
    f->most[0] = f->most[1] = 5;
    return BUSINESS_FORM;
}

/* The two times written, into that place of the day. */
static const char *business_time_typed(const char *const *text)
{
    hours_week *w = &business_week;
    int from = hours_typed(text[0]);
    int to = hours_typed(text[1]);
    int k = business_time < 0 ? w->count[business_day] : business_time;

    if (from >= 0 && to >= 0 && to <= from) {
        to += HOURS_DAY; /* the night after */
    }
    if (from < 0 || from >= HOURS_DAY || to < 0 ||
        to > HOURS_DAY + HOURS_NIGHT) {
        return TG_STR(MSG_M_BIZ_TIME_BAD);
    }
    if (k < TG_BUSINESS_TIMES) {
        w->time[business_day][k][0] = (short)from;
        w->time[business_day][k][1] = (short)to;
        w->count[business_day] += k == w->count[business_day];
        hours_tidy(w, business_day);
    }
    return 0;
}

static int business_address_box(void)
{
    static char text[300];
    business_box *f = business_box_new();

    tg_gui_driver_text_from_utf8(text, sizeof(text), business_place.address);
    f->title = TG_STR(MSG_M_BIZ_ADDRESS);
    f->go = TG_STR(MSG_W_OK_WORD);
    f->count = 1;
    f->label[0] = TG_STR(MSG_M_BIZ_ADDRESS);
    f->text[0] = text;
    f->most[0] = BUSINESS_ADDRESS_MOST;
    return BUSINESS_FORM;
}

const business_box *business_form(void)
{
    return &business_fields;
}

const char *business_typed(settings *set, tg_gui_state *state,
                           const char *const *text)
{
    switch (set->page) {
    case BUSINESS_DAY:
        return business_time_typed(text);
    case BUSINESS_REPLIES:
    case BUSINESS_REPLY:
        return replies_typed(set, state, text);
    case BUSINESS_LINKS:
    case BUSINESS_LINK:
    case BUSINESS_INTRO:
        return links_typed(set, state, text);
    case BUSINESS_PLACE:
        business_letters(business_place.address,
                         sizeof(business_place.address),
                         tg_locale_utf8(text[0]), BUSINESS_ADDRESS_MOST);
        break;
    default:
        break;
    }
    return 0;
}

void business_placed(long lat, long lon, const char *name)
{
    business_place.point = 1;
    business_place.lat = lat;
    business_place.lon = lon;
    if (business_place.address[0] == '\0') {
        business_letters(business_place.address,
                         sizeof(business_place.address), name,
                         BUSINESS_ADDRESS_MOST);
    }
}

/* A row of the first page: the page behind it, with what is set now. */
static int business_open(settings *set, int page)
{
    set->page = page;
    if (page == BUSINESS_PLACE) {
        business_place = tg_gui_session_business()->place;
        return BUSINESS_PAGE;
    }
    if (autos_is_page(page)) {
        autos_begin(page == BUSINESS_AWAY);
    }
    if (page == BUSINESS_INTRO) {
        links_intro_begin();
        return BUSINESS_PAGE;
    }
    return BUSINESS_READ;
}

static int business_day_do(int id)
{
    hours_week *w = &business_week;
    int *count = &w->count[business_day];

    if (id == BUSINESS_CLEAR) {
        *count = 0;
        return BUSINESS_DONE;
    }
    if (id == BUSINESS_WHOLE) {
        *count = 1;
        w->time[business_day][0][0] = 0;
        w->time[business_day][0][1] = HOURS_DAY;
        return BUSINESS_DONE;
    }
    if (id == BUSINESS_ADD) {
        return business_time_box(-1);
    }
    if (id >= BUSINESS_TIME && id < BUSINESS_TIME + *count) {
        return business_time_box(id - BUSINESS_TIME);
    }
    id -= BUSINESS_TIME_OFF;
    if (id >= 0 && id < *count) {
        w->time[business_day][id][1] = w->time[business_day][id][0];
        for (--*count; id < *count; ++id) {
            w->time[business_day][id][0] = w->time[business_day][id + 1][0];
            w->time[business_day][id][1] = w->time[business_day][id + 1][1];
        }
    }
    return BUSINESS_DONE;
}

int business_do(settings *set, tg_gui_state *state, int id)
{
    state->status[0] = '\0';
    if (set->page == BUSINESS_REPLIES || set->page == BUSINESS_REPLY) {
        return replies_do(set, state, id);
    }
    if (autos_is_page(set->page)) {
        return autos_do(set, state, id);
    }
    if (links_is_page(set->page)) {
        return links_do(set, state, id);
    }
    if (business_is_page(id)) {
        if (id == BUSINESS_ZONES) { /* it changes what is there */
            set->page = id;
            return BUSINESS_PAGE;
        }
        return business_open(set, id);
    }
    switch (set->page) {
    case BUSINESS_HOURS:
        if (id == BUSINESS_TURN) {
            business_hours.there = !business_hours.there;
        } else if (id >= BUSINESS_WEEK && id < BUSINESS_WEEK + 7) {
            business_day = id - BUSINESS_WEEK;
            set->page = BUSINESS_DAY;
            return BUSINESS_PAGE;
        }
        break;
    case BUSINESS_DAY:
        return business_day_do(id);
    case BUSINESS_ZONES:
        if (tg_gui_session_zone(id - BUSINESS_ZONE) != 0) {
            strcpy(business_hours.zone,
                   tg_gui_session_zone(id - BUSINESS_ZONE)->id);
            set->page = BUSINESS_HOURS;
            return BUSINESS_BACK;
        }
        break;
    case BUSINESS_PLACE:
        if (id == BUSINESS_ADDRESS) {
            return business_address_box();
        }
        if (id == BUSINESS_MAP) {
            return BUSINESS_FIND;
        }
        if (id == BUSINESS_CLEAR) {
            memset(&business_place, 0, sizeof(business_place));
        }
        break;
    default:
        break;
    }
    return BUSINESS_DONE;
}

unsigned long business_date(const char **title)
{
    return autos_date(title);
}

void business_dated(unsigned long when)
{
    autos_dated(when);
}

const char *business_copied(void)
{
    return links_which();
}

int business_yes(settings *set, tg_gui_state *state)
{
    state->status[0] = '\0';
    return set->page == BUSINESS_REPLY  ? replies_yes(set, state)
           : set->page == BUSINESS_LINK ? links_yes(set, state)
                                        : BUSINESS_DONE;
}

/* ---- Saving ---- */

const char *business_go(int page)
{
    return page == BUSINESS_HOURS || page == BUSINESS_PLACE ||
                   page == BUSINESS_HELLO || page == BUSINESS_AWAY ||
                   page == BUSINESS_INTRO
               ? TG_STR(MSG_W_SAVE)
               : 0;
}

/* The hours as Telegram has them, from what is being changed. */
static int business_hours_joined(tg_business_hours *out)
{
    *out = business_hours;
    return hours_join(out, &business_week);
}

static int business_hours_changed(void)
{
    const tg_business_hours *was = &tg_gui_session_business()->hours;
    static tg_business_hours now;
    static tg_business_hours then;
    static hours_week week;

    if (!was->there || !business_hours.there) {
        return was->there != business_hours.there;
    }
    then = *was;
    hours_split(&week, was);
    return !business_hours_joined(&now) || !hours_join(&then, &week) ||
           now.count != then.count || strcmp(now.zone, then.zone) != 0 ||
           memcmp(now.open, then.open,
                  (size_t)now.count * sizeof(now.open[0])) != 0;
}

int business_changed(int page)
{
    const tg_business_place *was = &tg_gui_session_business()->place;

    if (autos_is_page(page) ||
        (page == BUSINESS_REPLY && replies_from() != BUSINESS_REPLIES)) {
        return autos_changed();
    }
    switch (page) {
    case BUSINESS_HOURS:
    case BUSINESS_DAY:
    case BUSINESS_ZONES:
        return business_hours_changed();
    case BUSINESS_PLACE:
        return strcmp(was->address, business_place.address) != 0 ||
               was->point != business_place.point ||
               (was->point && (was->lat != business_place.lat ||
                               was->lon != business_place.lon));
    case BUSINESS_INTRO:
        return links_changed();
    default:
        return 0;
    }
}

static int business_hours_save(tg_gui_state *state)
{
    static tg_business_hours hours;
    char why[48];
    int rc;

    if (!business_hours_joined(&hours)) {
        tg_locale_format(state->status, sizeof(state->status),
                         TG_STR(MSG_M_BIZ_TIMES_MANY), TG_BUSINESS_TIMES);
        return -1;
    }
    if (hours.there && hours.count == 0) {
        SETTINGS_PUT(state->status, TG_STR(MSG_M_BIZ_NO_DAY));
        return -1;
    }
    why[0] = '\0';
    rc = tg_gui_session_business_hours(&hours, why, sizeof(why), stdout);
    account_told(state, rc, why, "");
    return rc;
}

static int business_place_save(tg_gui_state *state)
{
    char why[48];
    int rc;

    business_place.there = business_place.address[0] != '\0';
    if (business_place.point && !business_place.there) {
        SETTINGS_PUT(state->status, TG_STR(MSG_M_BIZ_NO_ADDRESS));
        return -1;
    }
    why[0] = '\0';
    rc = tg_gui_session_business_place(&business_place, why, sizeof(why),
                                       stdout);
    account_told(state, rc, why, "");
    return rc;
}

int business_save(settings *set, tg_gui_state *state)
{
    int page = set->page;
    int rc = 0;

    state->status[0] = '\0';
    if (!business_changed(page)) {
        rc = 0;
    } else if (page == BUSINESS_HOURS) {
        rc = business_hours_save(state);
    } else if (page == BUSINESS_PLACE) {
        rc = business_place_save(state);
    } else if (autos_is_page(page)) {
        rc = autos_save(state);
    } else if (page == BUSINESS_INTRO) {
        rc = links_save(state);
    }
    if (rc != 0) {
        return BUSINESS_DONE;
    }
    set->page = business_back(page);
    return BUSINESS_BACK;
}

void business_cancel(void)
{
    const tg_business *b = tg_gui_session_business();

    business_hours = b->hours;
    hours_split(&business_week, &business_hours);
    business_place = b->place;
    autos_cancel();
    links_intro_begin();
}
