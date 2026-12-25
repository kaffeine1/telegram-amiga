/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * A chat with somebody not known (stranger.h): what Telegram tells of it,
 * and the words for that.
 */

#include "stranger.h"

#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_strings.h"

#include <stdio.h>
#include <string.h>

/* The names of the countries, as Telegram has them for its numbers. */
static const char stranger_countries[] =
    "|AD Andorra|AE United Arab Emirates|AF Afghanistan"
    "|AG Antigua & Barbuda|AI Anguilla|AL Albania|AM Armenia|AO Angola"
    "|AR Argentina|AS American Samoa|AT Austria|AU Australia|AW Aruba"
    "|AZ Azerbaijan|BA Bosnia & Herzegovina|BB Barbados|BD Bangladesh"
    "|BE Belgium|BF Burkina Faso|BG Bulgaria|BH Bahrain|BI Burundi|BJ Benin"
    "|BM Bermuda|BN Brunei Darussalam|BO Bolivia|BQ Bonaire, Sint Eustatius"
    " & Saba|BR Brazil|BS Bahamas|BT Bhutan|BW Botswana|BY Belarus|BZ Belize"
    "|CA Canada|CD Congo (Dem. Rep.)|CF Central African Rep.|CG Congo (Rep.)"
    "|CH Switzerland|CI C\364te d'Ivoire|CK Cook Islands|CL Chile"
    "|CM Cameroon|CN China|CO Colombia|CR Costa Rica|CU Cuba|CV Cape Verde"
    "|CW Cura\347ao|CY Cyprus|CZ Czech Republic|DE Germany|DJ Djibouti"
    "|DK Denmark|DM Dominica|DO Dominican Rep.|DZ Algeria|EC Ecuador"
    "|EE Estonia|EG Egypt|ER Eritrea|ES Spain|ET Ethiopia|FI Finland|FJ Fiji"
    "|FK Falkland Islands|FM Micronesia|FO Faroe Islands|FR France"
    "|FT Anonymous Numbers|GA Gabon|GB United Kingdom|GD Grenada|GE Georgia"
    "|GF French Guiana|GH Ghana|GI Gibraltar|GL Greenland|GM Gambia"
    "|GN Guinea|GP Guadeloupe|GQ Equatorial Guinea|GR Greece|GT Guatemala"
    "|GU Guam|GW Guinea-Bissau|GY Guyana|HK Hong Kong|HN Honduras"
    "|HR Croatia|HT Haiti|HU Hungary|ID Indonesia|IE Ireland|IL Israel"
    "|IN India|IO Diego Garcia|IQ Iraq|IR Iran|IS Iceland|IT Italy"
    "|JM Jamaica|JO Jordan|JP Japan|KE Kenya|KG Kyrgyzstan|KH Cambodia"
    "|KI Kiribati|KM Comoros|KN Saint Kitts & Nevis|KP North Korea"
    "|KR South Korea|KW Kuwait|KY Cayman Islands|KZ Kazakhstan|LA Laos"
    "|LB Lebanon|LC Saint Lucia|LI Liechtenstein|LK Sri Lanka|LR Liberia"
    "|LS Lesotho|LT Lithuania|LU Luxembourg|LV Latvia|LY Libya|MA Morocco"
    "|MC Monaco|MD Moldova|ME Montenegro|MG Madagascar|MH Marshall Islands"
    "|MK North Macedonia|ML Mali|MM Myanmar|MN Mongolia|MO Macau"
    "|MP Northern Mariana Islands|MQ Martinique|MR Mauritania|MS Montserrat"
    "|MT Malta|MU Mauritius|MV Maldives|MW Malawi|MX Mexico|MY Malaysia"
    "|MZ Mozambique|NA Namibia|NC New Caledonia|NE Niger|NF Norfolk Island"
    "|NG Nigeria|NI Nicaragua|NL Netherlands|NO Norway|NP Nepal|NR Nauru"
    "|NU Niue|NZ New Zealand|OM Oman|PA Panama|PE Peru|PF French Polynesia"
    "|PG Papua New Guinea|PH Philippines|PK Pakistan|PL Poland"
    "|PM Saint Pierre & Miquelon|PR Puerto Rico|PS Palestine|PT Portugal"
    "|PW Palau|PY Paraguay|QA Qatar|RE R\351union|RO Romania|RS Serbia"
    "|RU Russian Federation|RW Rwanda|SA Saudi Arabia|SB Solomon Islands"
    "|SC Seychelles|SD Sudan|SE Sweden|SG Singapore|SH Saint Helena"
    "|SI Slovenia|SK Slovakia|SL Sierra Leone|SM San Marino|SN Senegal"
    "|SO Somalia|SR Suriname|SS South Sudan|ST S\343o Tom\351 & Pr\355ncipe"
    "|SV El Salvador|SX Sint Maarten|SY Syria|SZ Eswatini"
    "|TC Turks & Caicos Islands|TD Chad|TG Togo|TH Thailand|TJ Tajikistan"
    "|TK Tokelau|TL Timor-Leste|TM Turkmenistan|TN Tunisia|TO Tonga"
    "|TR Turkey|TT Trinidad & Tobago|TV Tuvalu|TW Taiwan|TZ Tanzania"
    "|UA Ukraine|UG Uganda|US USA|UY Uruguay|UZ Uzbekistan"
    "|VC Saint Vincent & the Grenadines|VE Venezuela"
    "|VG British Virgin Islands|VI US Virgin Islands|VN Vietnam|VU Vanuatu"
    "|WF Wallis & Futuna|WS Samoa|XK Kosovo|YE Yemen|ZA South Africa"
    "|ZM Zambia|ZW Zimbabwe|";

/* The chats Telegram asks nothing about, so that they are not asked for
   each time they open: the last ones. */
#define STRANGER_QUIET 64

static struct {
    unsigned long hi; /* the open chat */
    unsigned long lo;
    int known; /* 0 not asked yet, 1 read, -1 not to be had */
    int group;
    tg_mtproto_peer_settings is;
    dv_asks strip;
    dv_stranger card;
    unsigned long quiet[STRANGER_QUIET][2];
    int quiet_at;
} stranger;

const char *stranger_country(const char *code, char out[48])
{
    char find[5];
    const char *at;
    int n;

    out[0] = '\0';
    if (strlen(code) != 2U || code[0] == '|' || code[1] == '|') {
        return out;
    }
    sprintf(find, "|%.2s ", code);
    at = strstr(stranger_countries, find);
    if (at != 0) {
        at += 4;
        n = (int)strcspn(at, "|");
        sprintf(out, "%.*s", n > 47 ? 47 : n, at);
    }
    return out;
}

void stranger_ago(char out[64], unsigned long date, unsigned long now)
{
    unsigned long gone = now > date ? (now - date) / 3600UL : 0UL;

    if (gone == 0UL) {
        sprintf(out, "%.63s", TG_STR(MSG_X_HOUR_LESS));
    } else if (gone == 1UL) {
        sprintf(out, "%.63s", TG_STR(MSG_M_HOUR_AGO));
    } else if (gone < 24UL) {
        tg_locale_format(out, 64UL, TG_STR(MSG_M_HOURS_AGO), gone);
    } else if (gone < 48UL) {
        sprintf(out, "%.63s", TG_STR(MSG_X_DAY_AGO));
    } else if (gone < 60UL * 24UL) {
        tg_locale_format(out, 64UL, TG_STR(MSG_X_DAYS_AGO), gone / 24UL);
    } else {
        tg_locale_format(out, 64UL, TG_STR(MSG_X_MONTHS_AGO),
                         gone / (30UL * 24UL));
    }
}

/* ---- The strip ---- */

static void stranger_button(int what, const char *text)
{
    dv_asks *s = &stranger.strip;

    s->what[s->count] = what;
    sprintf(s->text[s->count++], "%.95s", text);
}

/* Its buttons, as Telegram Desktop chooses them. */
static void stranger_buttons(const char *name)
{
    static char add[TG_GUI_NAME_MAX + 96];
    unsigned long ask = stranger.is.ask;
    int block = 1;

    memset(&stranger.strip, 0, sizeof(stranger.strip));
    if (stranger.group) {
        if ((ask & TG_MTPROTO_ASK_ARCHIVED) != 0UL) {
            stranger_button(STRANGER_UNARCHIVE, TG_STR(MSG_G_UNARCHIVE));
        }
        if ((ask & (TG_MTPROTO_ASK_ARCHIVED | TG_MTPROTO_ASK_REPORT)) !=
            0UL) {
            stranger_button(STRANGER_LEAVE, TG_STR(MSG_X_SPAM_LEAVE));
        }
        return;
    }
    if ((ask & TG_MTPROTO_ASK_SPAM) != 0UL) {
        sprintf(stranger.strip.note, "%.127s", TG_STR(MSG_X_SPAM_MARKED));
        stranger_button(STRANGER_BLOCK, TG_STR(MSG_X_BLOCK_USER));
        stranger_button(STRANGER_NOT_SPAM, TG_STR(MSG_X_NOT_SPAM));
        return;
    }
    if ((ask & TG_MTPROTO_ASK_ARCHIVED) != 0UL) {
        stranger_button(STRANGER_UNARCHIVE, TG_STR(MSG_G_UNARCHIVE));
    } else if ((ask & TG_MTPROTO_ASK_BLOCK) != 0UL) {
        stranger_button(STRANGER_ADD, TG_STR(MSG_M_ADD_CONTACT));
    } else {
        block = 0;
    }
    if (block) {
        stranger_button(STRANGER_BLOCK, TG_STR(MSG_X_BLOCK_USER));
    } else if ((ask & TG_MTPROTO_ASK_ADD) != 0UL) {
        tg_locale_format(add, sizeof(add), TG_STR(MSG_X_ADD_S), name);
        stranger_button(STRANGER_ADD, add);
    } else if ((ask & TG_MTPROTO_ASK_SHARE) != 0UL) {
        stranger_button(STRANGER_SHARE, TG_STR(MSG_M_SHARE_PHONE));
    }
}

/* ---- The card ---- */

static void stranger_row(const char *label, const char *value)
{
    dv_stranger *s = &stranger.card;

    if (value[0] != '\0' && s->rows < DV_STRANGER_ROWS) {
        sprintf(s->label[s->rows], "%.47s", label);
        sprintf(s->value[s->rows++], "%.63s", value);
    }
}

static void stranger_words(const tg_gui_state *state)
{
    dv_stranger *s = &stranger.card;
    const tg_mtproto_peer_settings *is = &stranger.is;
    unsigned long now = tg_gui_session_server_time();
    char text[64];

    memset(s, 0, sizeof(*s));
    s->groups = -1;
    if (stranger.group || is->country[0] == '\0') {
        return; /* Telegram Desktop has none either */
    }
    sprintf(s->name, "%.*s", TG_GUI_NAME_MAX - 1, state->title);
    s->official = dv_open_verified(state);
    stranger_row(TG_STR(MSG_W_PK_PHONE), stranger_country(is->country, text));
    if (is->month != 0) {
        dv_month_text(text, is->year, is->month);
        stranger_row(TG_STR(MSG_X_REGISTERED), text);
    }
    if (is->photo_date != 0UL) {
        stranger_ago(text, is->photo_date, now);
        tg_locale_format(s->news[0], sizeof(s->news[0]),
                         TG_STR(MSG_X_PHOTO_CHANGED_S), text);
    }
    if (is->name_date != 0UL) {
        stranger_ago(text, is->name_date, now);
        tg_locale_format(s->news[1], sizeof(s->news[1]),
                         TG_STR(MSG_X_NAME_CHANGED_S), text);
    }
}

/* ---- What is known ---- */

static int stranger_is_quiet(void)
{
    int k;

    for (k = 0; k < STRANGER_QUIET; ++k) {
        if (stranger.quiet[k][0] == stranger.hi &&
            stranger.quiet[k][1] == stranger.lo) {
            return k + 1;
        }
    }
    return 0;
}

/* Another chat, or none. */
static void stranger_begin(const tg_gui_state *state)
{
    stranger.hi = state->open_chat.peer_id_hi;
    stranger.lo = state->open_chat.peer_id_lo;
    stranger.group = state->open_chat.is_group;
    stranger.known = 0;
    memset(&stranger.is, 0, sizeof(stranger.is));
    memset(&stranger.strip, 0, sizeof(stranger.strip));
    memset(&stranger.card, 0, sizeof(stranger.card));
}

static int stranger_here(const tg_gui_state *state)
{
    return state->title[0] != '\0' && state->open_chat_valid &&
           state->open_chat.index != TG_GUI_SAVED_PEER_INDEX &&
           state->open_chat.peer_id_hi == stranger.hi &&
           state->open_chat.peer_id_lo == stranger.lo &&
           (stranger.hi | stranger.lo) != 0UL;
}

void stranger_told(const tg_gui_state *state,
                   const tg_mtproto_peer_settings *is)
{
    stranger_begin(state);
    stranger.known = 1;
    stranger.is = *is;
    stranger_buttons(state->title);
    stranger_words(state);
    if (stranger.strip.count == 0 && stranger.card.rows == 0) {
        stranger.quiet[stranger.quiet_at][0] = stranger.hi;
        stranger.quiet[stranger.quiet_at][1] = stranger.lo;
        stranger.quiet_at = (stranger.quiet_at + 1) % STRANGER_QUIET;
    }
}

int stranger_step(const tg_gui_state *state, column *about)
{
    tg_mtproto_peer_settings is;

    if (!stranger_here(state)) {
        stranger_begin(state);
        if (!stranger_here(state)) {
            return 0;
        }
    }
    if (stranger.known == 0 && about->peer == state->open_chat.index) {
        if (stranger_is_quiet()) {
            stranger.known = 1;
            return 0;
        }
        if (tg_gui_session_stranger(about->peer, &is, stdout) != 0) {
            stranger.known = -1;
            return 0;
        }
        stranger_told(state, &is);
        about->wanted = stranger.card.rows > 0;
        return stranger.strip.count > 0 || stranger.card.rows > 0;
    }
    about->wanted = stranger.card.rows > 0;
    return 0;
}

const dv_asks *stranger_strip(const tg_gui_state *state)
{
    return stranger_here(state) && stranger.strip.count > 0 &&
                   !state->topic_view
               ? &stranger.strip
               : 0;
}

const dv_stranger *stranger_card(const tg_gui_state *state,
                                 const column *about)
{
    dv_stranger *s = &stranger.card;
    char text[24];

    if (!stranger_here(state) || s->rows == 0) {
        return 0;
    }
    if (s->groups < 0 && about->has_page > 0 && about->page.common > 0UL) {
        s->groups = s->rows;
        sprintf(text, "%lu", about->page.common);
        stranger_row(TG_STR(MSG_X_COMMON_GROUPS), text);
    }
    return s;
}

int stranger_reports(void)
{
    return (stranger.is.ask & TG_MTPROTO_ASK_REPORT) != 0UL;
}

void stranger_answered(void)
{
    stranger.is.ask = 0UL;
    memset(&stranger.strip, 0, sizeof(stranger.strip));
}

void stranger_unarchived(const tg_gui_state *state)
{
    stranger.is.ask &= ~(TG_MTPROTO_ASK_ARCHIVED | TG_MTPROTO_ASK_BLOCK |
                         TG_MTPROTO_ASK_REPORT);
    stranger_buttons(state->title);
}

void stranger_again(void)
{
    int k = stranger_is_quiet();

    if (k > 0) {
        stranger.quiet[k - 1][0] = stranger.quiet[k - 1][1] = 0UL;
    }
    stranger.known = 0;
    memset(&stranger.strip, 0, sizeof(stranger.strip));
    memset(&stranger.card, 0, sizeof(stranger.card));
}

void stranger_forget(void)
{
    memset(&stranger, 0, sizeof(stranger));
}
