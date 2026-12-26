/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The MUI front end: Telegram Desktop's window on MorphOS. The windows, the
 * columns and the one-line fields are MUI's; the chat list, the header, the
 * messages, the composer and the buttons are one custom class of ours that
 * draws the desktop view (dv.h) through cybergraphics. In the other
 * systems' MUI the class's entry point is different: not here yet.
 */

#include "viewer.h"
#include "tune.h"
#include "voice.h"
#include "rec.h"
#include "cine.h"
#include "early.h"
#include "film.h"
#include "waves.h"
#include "tg_gui_draw.h" /* first: it sets up the Amiga headers */

#if !defined(__MORPHOS__)
#error "The MUI front end is for MorphOS for now"
#endif

#include "column.h"
#include "commune.h"
#include "compose.h"
#include "keys.h"
#include "beacon.h"
#include "dv.h"
#include "dv_pictures.h"
#include "export.h"
#include "abroad.h"
#include "aside.h"
#include "days.h"
#include "effects.h"
#include "emojis.h"
#include "files.h"
#include "loads.h"
#include "person.h"
#include "places.h"
#include "polls.h"
#include "proxies.h"
#include "recent.h"
#include "replies.h"
#include "account.h"
#include "accounts.h"
#include "business.h"
#include "folders.h"
#include "carry.h"
#include "habits.h"
#include "hashes.h"
#include "look.h"
#include "moves.h"
#include "notices.h"
#include "manage.h"
#include "rules.h"
#include "room.h"
#include "secret.h"
#include "saves.h"
#include "said.h"
#include "invites.h"
#include "sharing.h"
#include "article.h"
#include "stats.h"
#include "stranger.h"
#include "store.h"
#include "told.h"
#include "tales.h"
#include "tags.h"
#include "tongue.h"
#include "packs.h"
#include "walls.h"
#include "trail.h"
#include "settings.h"
#include "tg_avatar.h"
#include "tg_business.h"
#include "tg_charset.h"
#include "tg_gui_clip.h"
#include "ilbm.h"
#include "heard.h"
#include "tg_gui_driver.h"
#include "tg_gui_frontend.h"
#include "tg_gui_open.h"
#include "tg_gui_rexx.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_mtproto_login.h"
#include "tg_net.h"
#include "tg_notify.h"
#include "tg_platform.h"
#include "tg_version.h"

#include <devices/inputevent.h>
#include <devices/rawkeycodes.h>
#include <devices/timer.h>
#include <emul/emulregs.h>
#include <graphics/rpattr.h>
#include <intuition/pointerclass.h>
#include <libraries/asl.h>
#include <libraries/mui.h>
#include <proto/alib.h>
#include <proto/diskfont.h>
#include <proto/icon.h>
#include <proto/keymap.h>
#include <proto/layers.h>
#include <proto/locale.h>
#include <proto/muimaster.h>
#include <proto/utility.h>
#include <libraries/gadtools.h>
#include <workbench/workbench.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct Library *MUIMasterBase = 0;
extern struct Library *DiskfontBase; /* the C library has it, not opened */
extern struct Library *KeymapBase;

#define AMUI_BEAT_MS 250     /* the pictures on their way */
#define AMUI_REEL_MS 40UL    /* the films are looked at this often at least */
#define AMUI_CINE_BAR_MS 200UL /* its line moves this often */
#define AMUI_CINE_LEAP 5000UL /* the arrows, in a video */
#define AMUI_FILM_LATE 400UL /* further behind, a film waits for itself */
#define AMUI_MOVES_ROOM (32UL * 1024UL * 1024UL) /* pictures of stickers */
#define AMUI_FILM_SHORT 100UL
#define AMUI_TICK_BEATS 10   /* every so many: a look at the network */
#define AMUI_NOTICE_BEATS 28 /* a card in the corner stays, 7 s */
#define AMUI_MUTES_BEAT 8    /* the one that asks about a muted chat */
#define AMUI_TALES_BEAT 6    /* ...and about the stories, now and then */
#define AMUI_TOPICS_BEAT 3   /* ...and about the topics of a forum */
#define AMUI_WHEEL_STEP 60

/* Words the catalogs do not have yet. */
#define AMUI_NO_SOUND_IN TG_STR(MSG_M_NO_SOUND_IN)
#define AMUI_NO_VOICE_FILE TG_STR(MSG_M_NO_VOICE_FILE)
#define AMUI_TEXT_START TG_STR(MSG_M_START)
#define AMUI_UNREAD_MAX (TG_GUI_MAX_MESSAGES - 20) /* looked for */
#define AMUI_UNREAD_PAGES 8
#define AMUI_TOPUP 3         /* pages read at once to fill the view */
#define AMUI_WHY 128         /* a refusal, in words */
#define AMUI_TOAST_BEATS 14  /* a few words over the chat, this long */
#define AMUI_LINES 8         /* the composer grows up to these */
#define AMUI_BLINK_BEATS 2   /* the caret */
#define AMUI_DATED_BEATS 5   /* the day over a chat that moved */
#define AMUI_LIT_BEATS 6     /* a message looked for stays lit */
#define AMUI_STRIP 7         /* reactions on a message's menu, the arrow too */
#define AMUI_WINDOW_ID 0x4d41494eUL /* "MAIN": MUI keeps its place */
#define AMUI_WHITE amui_ground(0, DV_C_BG)
#define AMUI_EDGE amui_ground(1, DV_C_EDGE)
#define AMUI_GREY amui_ground(2, DV_C_OVER)
#define AMUI_TEXT_NIGHT TG_STR(MSG_M_NIGHT)
#define AMUI_TEXT_QUIET TG_STR(MSG_M_QUIET)
#define AMUI_TEXT_LATER TG_STR(MSG_M_LATER)
#define AMUI_TEXT_COPY_PART TG_STR(MSG_M_COPY_PART)
#define AMUI_TEXT_ADD_CONTACT TG_STR(MSG_M_ADD_CONTACT)
#define AMUI_TEXT_MANAGE_GROUP TG_STR(MSG_M_MANAGE_GROUP)
#define AMUI_TEXT_MANAGE_CHANNEL TG_STR(MSG_M_MANAGE_CHANNEL)
#define AMUI_TEXT_EDIT_GROUP TG_STR(MSG_RQ_EDIT_GROUP)
#define AMUI_TEXT_EDIT_CHANNEL TG_STR(MSG_RQ_EDIT_CHANNEL)
#define AMUI_TEXT_DELETE_GROUP TG_STR(MSG_M_DELETE_GROUP)
#define AMUI_TEXT_DELETE_CHANNEL TG_STR(MSG_M_DELETE_CHANNEL)
#define AMUI_TEXT_DELETE_ASK TG_STR(MSG_M_DELETE_CHAT_ASK)
#define AMUI_TEXT_DELETE_ANSWERS TG_STR(MSG_RQ_DELETE_CANCEL)
#define AMUI_TEXT_DELETED TG_STR(MSG_M_DELETED_S)
#define AMUI_TEXT_EDIT_CONTACT TG_STR(MSG_M_EDIT_CONTACT)
#define AMUI_TEXT_DROP_CONTACT TG_STR(MSG_M_DROP_CONTACT)
#define AMUI_TEXT_SHARE_PHONE TG_STR(MSG_M_SHARE_PHONE)
#define AMUI_TEXT_FILE TG_STR(MSG_W_BTN_FILE)
#define AMUI_TEXT_QUESTION TG_STR(MSG_M_QUESTION)
#define AMUI_TEXT_ANONYMOUS TG_STR(MSG_M_ANONYMOUS)
#define AMUI_TEXT_TAKE_AWAY TG_STR(MSG_M_TAKE_AWAY)
#define AMUI_TEXT_WHY TG_STR(MSG_M_QUIZ_WHY)
#define AMUI_TEXT_FOUND_CHATS TG_STR(MSG_M_FOUND_CHATS)
#define AMUI_TEXT_FOUND_WORDS TG_STR(MSG_M_FOUND_WORDS)
#define AMUI_TEXT_FOUND_MORE TG_STR(MSG_M_FOUND_MORE)
#define AMUI_TEXT_FOUND_LESS TG_STR(MSG_M_FOUND_LESS)
#define AMUI_TEXT_COPY_PICKS TG_STR(MSG_M_COPY_PICKS)
#define AMUI_TEXT_DISCARD TG_STR(MSG_M_DISCARD)
#define AMUI_TEXT_DISCARD_ANSWERS TG_STR(MSG_RQ_LEAVE_CANCEL)
#define AMUI_TEXT_FOLDER_NAME TG_STR(MSG_M_FOLDER_NAME)
#define AMUI_TEXT_TO_FOLDER TG_STR(MSG_M_TO_FOLDER)
#define AMUI_TEXT_NEW_FOLDER TG_STR(MSG_M_NEW_FOLDER)
#define AMUI_TEXT_EDIT_FOLDER TG_STR(MSG_M_EDIT_FOLDER)
#define AMUI_TEXT_EDIT_FOLDERS TG_STR(MSG_M_EDIT_FOLDERS)
#define AMUI_TEXT_ADD_CHATS TG_STR(MSG_M_ADD_CHATS)
#define AMUI_TEXT_MOVE_UP TG_STR(MSG_M_MOVE_UP)
#define AMUI_TEXT_MOVE_DOWN TG_STR(MSG_M_MOVE_DOWN)
#define AMUI_TEXT_DELETE_FOLDER TG_STR(MSG_M_DELETE_FOLDER)
#define AMUI_TEXT_SHARE_FOLDER TG_STR(MSG_M_SHARE_FOLDER)
#define AMUI_TEXT_MUTE_ALL TG_STR(MSG_M_MUTE_ALL)
#define AMUI_TEXT_UNMUTE_ALL TG_STR(MSG_M_UNMUTE_ALL)
#define AMUI_TEXT_FOLDER_ADDED TG_STR(MSG_M_FOLDER_ADDED)
#define AMUI_LOOK_FILE "data/telegram-mui.txt"
#define AMUI_KEYS_FILE "data/telegram-shortcuts.txt"

/* ---- Our class ---- */

#define AMUI_TAG (TAG_USER | (0x6b1fUL << 16))
#define AMUIA_Kind (AMUI_TAG | 1)
#define AMUIA_Icon (AMUI_TAG | 2)
#define AMUIA_Hint (AMUI_TAG | 3)
#define AMUIM_Open (AMUI_TAG | 16)  /* row */
#define AMUIM_Send (AMUI_TAG | 17)
#define AMUIM_Older (AMUI_TAG | 18)
#define AMUIM_Beat (AMUI_TAG | 19)
#define AMUIM_Folder (AMUI_TAG | 20) /* which */
#define AMUIM_Login (AMUI_TAG | 21)  /* DV_LOGIN_NEXT... */
#define AMUIM_Menu (AMUI_TAG | 22)   /* AMUI_DO_..., 0 = show or hide it */
#define AMUIM_Search (AMUI_TAG | 23) /* 0 = the words changed, 1 = ENTER,
                                       2 = a moment after 0 */

#define AMUIM_Context (AMUI_TAG | 24) /* a message's menu: which message */
#define AMUIM_Popup (AMUI_TAG | 25)   /* dv_popup_at's; -n: menu n goes */
#define AMUIM_Cancel (AMUI_TAG | 26)  /* DV_ICON_..., the strip's; 0: ESC */
#define AMUIM_Show (AMUI_TAG | 27)    /* the message answered or changed */
#define AMUIM_Lines (AMUI_TAG | 28)   /* the composer's text changed */
#define AMUIM_Header (AMUI_TAG | 29)  /* DV_HEADER_... */
#define AMUIM_Info (AMUI_TAG | 30)    /* COLUMN_DO_..., -DV_INFO_TOP_... */
#define AMUIM_Bottom (AMUI_TAG | 31)  /* the newest message */
#define AMUIM_Attach (AMUI_TAG | 32)  /* files, asked for in a requester */
#define AMUIM_Drop (AMUI_TAG | 33)    /* icons on the window: an AppMessage */
#define AMUIM_Box (AMUI_TAG | 34)     /* DV_SEND_..., 0 = show it */
#define AMUIM_Emoji (AMUI_TAG | 35)   /* one picked; -1 = panel on or off */
#define AMUIM_Edit (AMUI_TAG | 36)    /* AMUI_EDIT_... */
#define AMUIM_File (AMUI_TAG | 38)    /* the one of message amui.press_id */
#define AMUIM_View (AMUI_TAG | 39)    /* DV_VIEW_..., of the photo shown */
#define AMUIM_Link (AMUI_TAG | 40)    /* what amui.press_spot is on */
#define AMUIM_Wide (AMUI_TAG | 41)    /* the button in the composer's place */
#define AMUIM_Row (AMUI_TAG | 42)     /* the menu of a row of the list */
#define AMUIM_Notice (AMUI_TAG | 43)  /* DV_NOTICE_..., the card's */
#define AMUIM_People (AMUI_TAG | 46)  /* -1 list them, or the one taken */
#define AMUIM_Pin (AMUI_TAG | 47)     /* the pinned message was clicked */
#define AMUIM_Tray (AMUI_TAG | 45)    /* dv_tray_at's, but for an emoji */
#define AMUIM_Settings (AMUI_TAG | 44) /* 0 open, a row's id, or - a DV_INFO_TOP_... */
#define AMUIM_Reel (AMUI_TAG | 51)    /* the films' next pictures */
#define AMUIM_Hear (AMUI_TAG | 50)    /* the strip of what is heard: dv_hear_at's */
#define AMUIM_Record (AMUI_TAG | 49)  /* 1 begins, 0 gives it up */
#define AMUIM_Seek (AMUI_TAG | 48)    /* there in what is being heard */
#define AMUIM_Step (AMUI_TAG | 70)   /* the chat after or before this */
#define AMUIM_Pick (AMUI_TAG | 71)   /* message n is selected, or not */
#define AMUIM_Dates (AMUI_TAG | 72)  /* DV_CAL_..., + 1000: by one minute */
#define AMUIM_How (AMUI_TAG | 73)    /* the send button's menu */
#define AMUIM_Found (AMUI_TAG | 74)  /* more chats found, or fewer */
#define AMUIM_Person (AMUI_TAG | 76) /* the menu of a member */
#define AMUIM_Form (AMUI_TAG | 75)   /* AMUI_FORM_..., DV_SEND_... */
#define AMUIM_Rail (AMUI_TAG | 78)   /* the menu of which folder */
#define AMUIM_Pins (AMUI_TAG | 79)   /* a pinned chat was dropped */
#define AMUIM_Rails (AMUI_TAG | 90)  /* and a folder: where it was */
#define AMUIM_Strip (AMUI_TAG | 77)  /* the menu bar: AMUI_BAR_... */
#define AMUIM_Say (AMUI_TAG | 91)    /* a voice message's words */
#define AMUIM_Tongue (AMUI_TAG | 92) /* translate the chat; 1 = no strip */
#define AMUI_ICON_TAGS DV_ICON_NAMED /* the bar with the tags has it */
#define AMUIM_Tag (AMUI_TAG | 93)    /* a tag of the strip was clicked */
#define AMUIM_TagMenu (AMUI_TAG | 94) /* and its menu; -1: the message's */
#define AMUIM_TrayMenu (AMUI_TAG | 95) /* dv_tray_at's: its menu */
#define AMUIM_Crop (AMUI_TAG | 100)  /* DV_SEND_GO or _CANCEL, the square's */
#define AMUIM_Find (AMUI_TAG | 110)  /* what a bot found: dv_finds_at's */
#define AMUIM_Tale (AMUI_TAG | 120)  /* a story: whose of the row */
#define AMUIM_Watch (AMUI_TAG | 121) /* DV_STORY_..., of the one shown */
#define AMUIM_Stats (AMUI_TAG | 135) /* the statistics are closed */
#define AMUIM_Fresh (AMUI_TAG | 37)   /* MUI drew a field: 1 = the caption's */

#define AMUIM_Focus (AMUI_TAG | 115)  /* the keyboard went to a field */
#define AMUIM_Bot (AMUI_TAG | 105)    /* the bot's button by the composer */
#define AMUIM_Proxy (AMUI_TAG | 130)  /* their page; -1: the window closes */
#define AMUIM_Checks (AMUI_TAG | 131) /* those of the page get on */
#define AMUIM_PinMenu (AMUI_TAG | 137) /* what is pinned: its menu */
#define AMUIM_ProxyMenu (AMUI_TAG | 132) /* the menu of which of them */
#define AMUIM_Put (AMUI_TAG | 136) /* a chat was dropped on a folder */
#define AMUIM_Look (AMUI_TAG | 150) /* the field of the third column: 0
                                       typed in, 1 ENTER */
#define AMUIM_Hit (AMUI_TAG | 151)  /* the menu of which message of it */
#define AMUIM_SavedMenu (AMUI_TAG | 152) /* the menu of which file saved */
#define AMUIM_Stranger (AMUI_TAG | 160)  /* STRANGER_..., or the card */
#define AMUIM_PackMenu (AMUI_TAG | 165)  /* the menu of which set's row */
#define AMUIM_Beside (AMUI_TAG | 166)     /* a chat beside the topics */
#define AMUIM_BesideMenu (AMUI_TAG | 167) /* and the menu of it */
#define AMUIM_Forum (AMUI_TAG | 168)      /* DV_FORUM_..., over them */
#define AMUIM_LAST (AMUI_TAG | 175)      /* all of them are up to here */
#define AMUI_CHECK_MS 20
#define AMUI_KEPT 8 /* methods that came while a proxy was waited for */
#define AMUI_LINE_SECONDS 2 /* no word of a connection made faster */

#define AMUI_NO_CHAT 0xffffffffUL /* no number of a chat */

#define AMUI_LIST 0
#define AMUI_HEADER 1
#define AMUI_CHAT 2
#define AMUI_BUTTON 3
#define AMUI_TIP_BEATS 3 /* of rest before a bubble */
#define AMUI_CAP_LEFT 4 /* the round ends of the search box */
#define AMUI_CAP_RIGHT 5
#define AMUI_RAIL 6 /* the folders */
#define AMUI_QR 7   /* the login's page with the code */
#define AMUI_LOGIN_TOP 8
#define AMUI_LOGIN_BOTTOM 9
#define AMUI_MENU 10 /* the main menu, in the list's place */
#define AMUI_BAR 11  /* over the composer, or over the list (by its icon) */
#define AMUI_POPUP 12 /* a menu, alone in its window */
#define AMUI_INFO 13  /* the third column, under its strip */
#define AMUI_INFO_TOP 14
#define AMUI_COMPOSE 15 /* the composer, and a caption's field */
#define AMUI_SEND_TOP 16
#define AMUI_SEND_BUTTONS 17
#define AMUI_VIEW 18 /* a photo, on the whole screen */
#define AMUI_WIDE 19 /* a button in the composer's place */
#define AMUI_SET_TOP 21 /* the settings, in a box of their own */
#define AMUI_SET 22
#define AMUI_DATES 23 /* the calendar, alone in its window */
#define AMUI_FORM_TOP 24 /* a box with fields: over them, under them, */
#define AMUI_FORM_FOOT 25
#define AMUI_FORM_MARK 26 /* before one (its number the icon), */
#define AMUI_FORM_LINE 27 /* and the line it stands on */
#define AMUI_SET_FOOT 28 /* under a folder in the settings */
#define AMUI_CROP 29     /* the square of a picture, alone in its window */
#define AMUI_BOT 30      /* a bot's button, before the composer */
#define AMUI_TALE 35     /* a story, on the whole screen */
#define AMUI_STATS_TOP 40 /* the statistics, in the chat's place */
#define AMUI_STATS 41
#define AMUI_ASK 42 /* a question, alone in its window */
#define AMUI_BESIDE 43 /* the chats as pictures, beside a forum's topics, */
#define AMUI_BESIDE_TOP 44 /* the button over them, */
#define AMUI_FORUM_TOP 45  /* and over the topics */
#define AMUI_BESIDE_FIND (-4) /* AMUIM_Beside: what that button does */
#define AMUI_TALE_FILM 1UL /* its film, among the messages' */
#define AMUI_PAGE_SONG 0xf0000000UL /* so is a song of a person's page: no
                                       message has such a number */

/* The boxes with fields. */
#define AMUI_FORM_GROUP 1
#define AMUI_FORM_CHANNEL 2
#define AMUI_FORM_CONTACT 3 /* the open chat's person, among the contacts */
#define AMUI_FORM_CARD 4    /* a contact to send */
#define AMUI_FORM_PLACE 5
#define AMUI_FORM_POLL 6
#define AMUI_FORM_PROFILE 7
#define AMUI_FORM_EDIT 8 /* the open group's or channel's */
#define AMUI_FORM_LOCK 9 /* the passcode */
#define AMUI_FORM_SECRET 10 /* the two-step password */
#define AMUI_FORM_MAILED 11 /* the code that came to its new address */
#define AMUI_FORM_FOLDER 12 /* the name of the folder in the settings */
#define AMUI_FORM_MANAGE 13 /* the one field of manage.h */
#define AMUI_FORM_TOPIC 14 /* the name of a forum's topic */
#define AMUI_TAG_LETTERS 12 /* the longest name of a tag */
#define AMUI_RANK_LETTERS 16 /* and of a member's */
#define AMUI_FORM_TAG 16 /* the name of amui.tag */
#define AMUI_FORM_COMMUNITY 15 /* of a community around the row's chat */
#define AMUI_FORM_DEVICE 17 /* the name of this device */
#define AMUI_FORM_DAYS 32 /* after how many days new chats' messages go */
#define AMUI_FORM_GIVE 31   /* the password that gives a group away */
#define AMUI_FORM_REPORT 30 /* the words of a report */
#define AMUI_FORM_TODO 23 /* a checklist */
#define AMUI_FORM_TASKS 34 /* more items for the one in amui.tasks_of */
#define AMUI_FORM_ANSWER 37 /* one more answer for that poll */
#define AMUI_FORM_PAYMENT 18 /* what is kept for payments: which to forget */
#define AMUI_FORM_RANK 20 /* the tag of a member, or one's own */
#define AMUI_FORM_NUMBER 35 /* a new contact, by a telephone number */
#define AMUI_FORM_MUTE 36 /* for how long amui_mute_of is muted */
#define AMUI_FORM_MODERATE 21 /* an admin deletes someone's message */
#define AMUI_FORM_EXPORT 43 /* what of the chat is written to files */
#define AMUI_FORM_SOCKS5 40 /* a proxy, its kinds as in tg_proxy.h */
#define AMUI_FORM_HTTP 41
#define AMUI_FORM_MTPROTO 42
#define AMUI_FORM_BLOCK 50 /* somebody not known is blocked */
#define AMUI_FORM_KEY 44 /* the password a bot's button wants */
#define AMUI_FORM_BUSINESS 60 /* the fields of business_form */
#define AMUI_FORM_SHOP 61 /* where a shop is on the map */
#define AMUI_FORM_STORY 46 /* a picture for 24 hours, amui_story */
#define AMUI_FORM_LOGMAIL 47 /* the address the sign-in codes go to */
#define AMUI_FORM_LOGCODE 48 /* and the code that came there */
#define AMUI_FORM_RECOVER 49 /* the code that takes the password away */
#define AMUI_TOPIC_NAME 128

/* What AMUIM_Form is told besides DV_SEND_... and DV_FORM_CHECK. */
#define AMUI_FORM_TYPED 90
#define AMUI_FORM_CHOSE 100 /* + which of the marks */
#define AMUI_FORM_ENTER 200 /* + in which field */

/* Under the paperclip. */
#define AMUI_CLIP_FILE 1
#define AMUI_CLIP_POLL 2
#define AMUI_CLIP_CARD 3
#define AMUI_CLIP_PLACE 4
#define AMUI_CLIP_DICE 5
#define AMUI_CLIP_TODO 6
#define AMUI_CLIP_THROW 10 /* + which throw */

#define AMUI_WIDE_NONE 0 /* the composer is there */
#define AMUI_WIDE_JOIN 1
#define AMUI_WIDE_MUTE 2
#define AMUI_WIDE_EMPTY 3 /* no chat is open: neither of the two */
#define AMUI_WIDE_START 4 /* a bot not spoken to yet */
#define AMUI_WIDE_UNBLOCK 5

#define AMUI_DO_CONTACTS 1
#define AMUI_DO_SAVED 2
#define AMUI_DO_ARCHIVE 3
#define AMUI_DO_CHATS 4 /* back from the archive */
#define AMUI_DO_ABOUT 5
#define AMUI_DO_LOGOUT 6
#define AMUI_DO_QUIT 7
#define AMUI_DO_SETTINGS 8
#define AMUI_DO_NIGHT 9
#define AMUI_DO_GROUP 10
#define AMUI_DO_CHANNEL 11
#define AMUI_DO_CALLS 12
#define AMUI_DO_ACCOUNTS 13 /* list them under the name, or not */
#define AMUI_DO_ANOTHER 14  /* one more account */
#define AMUI_DO_HELP 15
#define AMUI_DO_SUPPORT 16
#define AMUI_DO_NUMBER 17 /* a contact by a telephone number */
#define AMUI_DO_DOWNLOADS 18
#define AMUI_DO_STORY 19
#define AMUI_DO_ACCOUNT 20  /* + its number */
#define AMUI_DO_PROFILE 99

/* The menu of the open chat. */
#define AMUI_CHAT_INFO 1
#define AMUI_CHAT_MUTE 2
#define AMUI_CHAT_BLOCK 3
#define AMUI_CHAT_LEAVE 4
#define AMUI_CHAT_ARCHIVE 5 /* the list's rows alone, from here */
#define AMUI_CHAT_PIN 6
#define AMUI_CHAT_READ 7
#define AMUI_CHAT_DATE 8  /* of the open chat again */
#define AMUI_CHAT_LATER 9
#define AMUI_CHAT_CONTACT 10
#define AMUI_CHAT_FORGET 11 /* out of the contacts */
#define AMUI_CHAT_EDIT 12
#define AMUI_CHAT_REMOVE 13 /* the group itself, for everyone */
#define AMUI_CHAT_FOLDER 14 /* in which folders; of the list's rows */
#define AMUI_CHAT_TOPIC 15  /* a new one, or the row's with a new name */
#define AMUI_CHAT_SHUT 16   /* the row's topic closed, or open again */
#define AMUI_CHAT_REPORT 18
#define AMUI_CHAT_UNTOPIC 17 /* the row's topic with all its messages */
#define AMUI_CHAT_ICON 7361   /* the row's topic: another emoji, */
#define AMUI_CHAT_NO_ICON 7362 /* or none; */
#define AMUI_CHAT_LINK 7363   /* its link */
#define AMUI_CHAT_AS_ONE 7364 /* the forum as one chat, or by its topics */
#define AMUI_CHAT_FACE_SUGGEST 7365 /* a contact's picture: for them, */
#define AMUI_CHAT_FACE_GIVE 7366    /* for this account alone, */
#define AMUI_CHAT_FACE_BACK 7367    /* or their own again */
#define AMUI_CHAT_TONE 7368         /* what is heard for it */
#define AMUI_CHAT_EXPORT 7340
#define AMUI_CHAT_STATS 7342
#define AMUI_CHAT_BOOST 7369
#define AMUI_CHAT_CLEAR 7343
#define AMUI_COPY_LINK 7344 /* the message's */
#define AMUI_FOUND_KIND 7345 /* + which chats are looked in, 0 to 3 */
#define AMUI_REPLY_THERE 7355 /* the message, in another chat */
#define AMUI_TRANSLATE_PART 7356 /* what is selected in it */
#define AMUI_SUMMARY 7396 /* it in few words */
#define AMUI_COPY_FILE_NAME 7397
#define AMUI_OVER 7398 /* the caption, or the preview, up or down */
#define AMUI_CHAT_TTL 7357 /* its new messages go after a while */
#define AMUI_COPY_PHOTO 7358
#define AMUI_THEIRS 7359 /* the messages of who wrote this one */
#define AMUI_PACK 7375 /* + PACKS_OPEN...: with a set of the settings */
#define AMUI_CHAT_WALL 7380 /* what is behind it */
#define AMUI_CHAT_THEME 7381 /* and the colours of its messages */
#define AMUI_CHAT_SHARE 7354 /* the contact's card, to a chat chosen */

/* How a message goes. */
#define AMUI_HOW_QUIET 1
#define AMUI_HOW_LATER 2
#define AMUI_HOW_EFFECT 3
#define AMUI_HOW_ABROAD 4 /* in another language, */
#define AMUI_HOW_HOME 5   /* and as it was written */
#define AMUI_HOW_REWRITE 7
#define AMUI_REWRITES 1000 /* + tg_gui_session_rewrite's */
#define AMUI_HOW_ONLINE 6 /* as soon as they are online */
#define AMUI_WANTS 32
#define AMUI_LATER_NOW 1 /* a message that waits: what may be done */
#define AMUI_LATER_EDIT 2
#define AMUI_LATER_MOVE 3
#define AMUI_LATER_DROP 4
#define AMUI_NO 32

/* The composer's menu, and its keys. */
#define AMUI_EDIT_UNDO 1
#define AMUI_EDIT_REDO 2
#define AMUI_EDIT_CUT 3
#define AMUI_EDIT_COPY 4
#define AMUI_EDIT_PASTE 5
#define AMUI_EDIT_ALL 6
#define AMUI_EDIT_LAST 7 /* one's own last message, changed */
#define AMUI_EDIT_MENU 8
#define AMUI_EDIT_ASIDE 9 /* what is written, away or back */
#define AMUI_EDIT_OLDER 10 /* the message to answer */
#define AMUI_EDIT_NEWER 11
#define AMUI_EDIT_ANSWER 14 /* the message clicked twice */
#define AMUI_EDIT_LOCK 12
#define AMUI_EDIT_HOW 13
#define AMUI_EDIT_QUOTE 15
#define AMUI_EDIT_PLAIN 16
#define AMUI_EDIT_ANSWERS 17 /* the menu of the strip of an answer */
#define AMUI_EDIT_FIRST 30 /* the keys alone have these */
#define AMUI_EDIT_END 31
#define AMUI_EDIT_READ 32
#define AMUI_EDIT_PUT 33
#define AMUI_EDIT_WAITING 34
#define AMUI_EDIT_QUIET 35
#define AMUI_EDIT_LATER 36
#define AMUI_EDIT_STYLE 20 /* + 0 to 6: amui_styles */
/* What the menu bar does. */
#define AMUI_BAR_ICONIFY 2001
#define AMUI_BAR_SETTINGS 2002
#define AMUI_BAR_MUI 2003
#define AMUI_BAR_ABOUT 2004
#define AMUI_BAR_PROFILE 2005
#define AMUI_BAR_DEVICES 2006
#define AMUI_BAR_PRIVACY 2007
#define AMUI_BAR_LOGOUT 2008
#define AMUI_BAR_QUIT 2009
#define AMUI_BAR_FIND 2010
#define AMUI_BAR_FIND_ALL 2011
#define AMUI_BAR_PINNED 2012
#define AMUI_BAR_SAVED 2013
#define AMUI_BAR_CONTACTS 2014
#define AMUI_BAR_ARCHIVE 2015
#define AMUI_BAR_NEXT 2016
#define AMUI_BAR_PREV 2017
#define AMUI_BAR_GROUP 2018
#define AMUI_BAR_CHANNEL 2019
#define AMUI_BAR_FILE 2020
#define AMUI_BAR_EMOJI 2021
#define AMUI_BAR_HELP 2022
#define AMUI_BAR_SUPPORT 2023
#define AMUI_BAR_EDIT 2030 /* + AMUI_EDIT_... */
#define AMUI_BAR_ITEMS 48

#define AMUI_POPUP_MESSAGE 0
#define AMUI_POPUP_CHAT 1
#define AMUI_POPUP_EDIT 2
#define AMUI_POPUP_ROW 3 /* a chat of the list */
#define AMUI_POPUP_SET 4 /* what a setting can be */
#define AMUI_POPUP_PICK 5 /* the messages selected */
#define AMUI_PICKS_COPY 20 /* beside the DV_HEADER_... of their bar */
#define AMUI_PICKS_SAVE 21
#define AMUI_POPUP_HOW 6
#define AMUI_POPUP_LATER 7 /* the messages that wait */
#define AMUI_POPUP_CLIP 8  /* the paperclip's */
#define AMUI_POPUP_PERSON 9 /* a member's */
#define AMUI_POPUP_RAIL 10 /* a folder's */
#define AMUI_POPUP_TAG 12  /* a tag's of Saved Messages */
#define AMUI_POPUP_PUT 11  /* the folders a chat may be put in */
#define AMUI_POPUP_TRAY 13 /* a sticker's, a set's, a GIF's */
#define AMUI_POPUP_SAVED 29 /* a file's of the downloads */
#define AMUI_SAVED_CHAT 1
#define AMUI_SAVED_OPEN 2
#define AMUI_SAVED_DRAWER 3
#define AMUI_POPUP_PACK 37  /* a set's of the settings */
#define AMUI_POPUP_ANSWER 30 /* the message being answered */
#define AMUI_POPUP_HIT 28 /* a message's of the third column */
#define AMUI_HIT_SHOW 1
#define AMUI_HIT_FORWARD 2
#define AMUI_HIT_SELECT 3
#define AMUI_HIT_DELETE 4
#define AMUI_HIT_FILE 5 /* its file is wanted, or not any more */
#define AMUI_HIT_GET 6  /* a sound's, not to be played */
#define AMUI_POPUP_REPORT 17 /* what is wrong with what is reported */
#define AMUI_POPUP_OWN 14  /* the channels the profile may show */
#define AMUI_POPUP_JUMP 45 /* the mentions', or the reactions' */
#define AMUI_POPUP_EXPORT 24 /* pages to read, or JSON */
#define AMUI_POPUP_POLL 31   /* what else a new poll is */
#define AMUI_POPUP_PINNED 33 /* the strip of what is pinned */
#define AMUI_POPUP_SENDER 43 /* as whom one writes in a group */
#define AMUI_POPUP_AWAY 44   /* the Archive's own row */
#define AMUI_BOT_SENDER 3    /* what bot_does is then */
#define AMUI_POPUP_TIMER 32  /* when what is sent goes away */
#define AMUI_POPUP_CARRY 25  /* how the forwarded ones go */
#define AMUI_POPUP_KIND 26   /* in which chats to look */
#define AMUI_POPUP_WAIT 27   /* one of the messages that wait */
#define AMUI_POPUP_PROXY 23 /* a proxy's, or the kinds there are */
#define AMUI_PROXY_USE 11 /* beside the kinds, 1 to 3 */
#define AMUI_PROXY_EDIT 12
#define AMUI_PROXY_COPY 13
#define AMUI_PROXY_DELETE 14
#define AMUI_POPUP_ABROAD 21 /* the languages to translate into */

/* Of a folder's menu. */
#define AMUI_RAIL_EDIT 1
#define AMUI_RAIL_ADD 2
#define AMUI_RAIL_READ 3
#define AMUI_RAIL_UP 4
#define AMUI_RAIL_DOWN 5
#define AMUI_RAIL_DELETE 6
#define AMUI_RAIL_MUTE 7
#define AMUI_RAIL_SHARE 8
#define AMUI_PUT_NEW 99 /* AMUI_POPUP_PUT: in a new one; else which */

/* Of a sticker's, a GIF's or a set's menu; the first four in a message's
   too, beside TG_GUI_CTX_... */
#define AMUI_STICKER_SET 7301
#define AMUI_STICKER_KEEP 7302
#define AMUI_STICKER_DROP 7303
#define AMUI_GIF_KEEP 7304
#define AMUI_TASKS_ADD 7310 /* the menu of a checklist */
#define AMUI_GIF_DROP 7305
#define AMUI_SET_DROP 7306

#define AMUI_REPORT 7311 /* a message */
#define AMUI_MESSAGE_STATS 7341
#define AMUI_MODERATE 7360 /* someone else's message, by an admin */
#define AMUI_READ_WHEN 7300 /* in a message's menu, beside TG_GUI_CTX_... */
#define AMUI_SET_ENDS 100 /* AMUIM_Settings: - this - DV_SEND_... */

/* What the mouse holds. */
#define AMUI_DRAG_BAR 1
#define AMUI_DRAG_TEXT 2
#define AMUI_DRAG_EMOJI 3 /* the panel's bar */
#define AMUI_DRAG_PHOTO 4
#define AMUI_DRAG_LINE 5  /* a video's time */
#define AMUI_DRAG_LOUD 6  /* and how loud it is */
#define AMUI_DRAG_PICK 7  /* messages, one after the other */
#define AMUI_DRAG_WORDS 8 /* the words of one */
#define AMUI_DRAG_PIN 9   /* a pinned chat, to its new place */
#define AMUI_DRAG_FOLDER 10 /* and a folder, in its column */
#define AMUI_DRAG_HEAR 11 /* the line of what is heard */
#define AMUI_DRAG_CHAT 12 /* a chat, to a folder in the column */
#define AMUI_DRAG_CROP 100 /* the square of a picture, or a corner */

/* The window's pages. */
#define AMUI_PAGE_CHATS 0
#define AMUI_PAGE_QR 1
#define AMUI_PAGE_FIELD 2 /* the number, the code, the password, a name */

typedef struct amui_view {
    struct MUI_EventHandlerNode events;
    int kind;
    int icon;
    int scroll; /* the list: from its top; the chat: up from its bottom */
    int over;   /* the row, or the button, under the mouse; -1 = none */
    int shown;  /* not on a page, or in a column, out of sight */
    int down;   /* a button held */
    int drag;   /* the scroll bar's handle held, at drag_at from its top;
                   or another AMUI_DRAG_... */
    int drag_at;
    int active; /* the keyboard is its own */
    ULONG click_s; /* when it was last clicked, for a double click */
    ULONG click_m;
} amui_view;

struct amui_args { /* a method with one number */
    ULONG MethodID;
    LONG value;
};

/* The composer and a caption show the same text, each at its own width. */
typedef struct amui_text_field {
    Object *obj;
    int lines; /* as laid out */
    dv_compose cut;
} amui_text_field;

#define AMUI_FORM_FIELDS 12 /* a poll's question, ten answers and why */

typedef struct amui_fields {
    Object *box;
    Object *foot;
    Object *field[AMUI_FORM_FIELDS];
    Object *row[AMUI_FORM_FIELDS];
    Object *mark[AMUI_FORM_FIELDS]; /* 0 = none */
    int shown[AMUI_FORM_FIELDS];
    int count;
    int what;
    int right; /* the mark that is on */
    int rows_beats; /* until its rows are looked at */
    int go;         /* the field to be written in next */
    int go_beats;
    unsigned long peer;
    dv_form look;
} amui_fields;

static struct {
    tg_gui_state *state;
    Object *app;
    Object *window;
    struct DiskObject *icon; /* the program's, for when it is one */
    int hand; /* the pointer is a hand */
    Object *list;
    Object *header;
    Object *chat;
    Object *input;
    Object *compose; /* the strip it is in */
    Object *bot;     /* the button of the open chat's bot, */
    int bot_does;    /* what tg_gui_session_bot_button says of it, */
    char bot_text[64]; /* and what it says; */
    dv_menu_item sender; /* AMUI_BOT_SENDER: as whom one writes here */
    int quick;       /* the list has quick replies, not a bot's commands */
    unsigned long bot_list; /* its commands are listed: in this chat, */
    unsigned long bot_len;  /* with so much written */
    Object *wide;    /* what is there where one does not write... */
    unsigned long comments_of; /* the post whose comments are open */
    char find_from[TG_GUI_NAME_MAX]; /* whose messages are looked for */
    unsigned long send_ttl; /* what is sent goes away so long after */
    unsigned long tasks_of; /* the message whose checklist gets more, */
    unsigned long tasks_in; /* in this chat, */
    int tasks_room;         /* and how many it still takes */
    int wide_does;   /* ...AMUI_WIDE_...: which button it is */
    amui_text_field text;
    amui_text_field caption;
    compose undo;
    int typed;       /* since the chat was opened: the others are told */
    int closed_asked; /* that Telegram has closed the session was said */
    int blink;       /* beats; the caret shows in the first half */
    int ours;        /* a redraw we asked for, not the system's */
    Object *upload;  /* a file on its way, over the composer */
    int upload_on;
    int upload_done; /* percent */
    char upload_title[80];
    char upload_text[64];
    time_t rate_at;  /* the speed: since when, from how much */
    unsigned long rate_from;
    unsigned long rate;
    Object *box;     /* the window that shows what is about to be sent */
    dv_send send;
    int swapping;          /* for the message being changed: a DV_SWAP_ */
    unsigned long swap_id; /* the one that gets the file on its way */
    dv_send_file files[TG_GUI_SENDQ_MAX];
    unsigned char *preview;
    int preview_w;
    int preview_h;
    int emoji_on;
    unsigned long report_peer; /* what is reported, and to Telegram already */
    unsigned long report_id;   /* 0: the chat itself */
    unsigned long moderate_id; /* the message an admin deletes, */
    int moderate_may;          /* what else may be done, TG_GUI_MODERATE_... */
    char moderate_who[TG_GUI_NAME_MAX]; /* and who wrote it */
    int report_asked;          /* whether to send it was asked */
    unsigned long read_id;  /* the menu's last line tells when it was read */
    unsigned long react_id; /* the panel's emoji goes on this message */
    unsigned long icon_topic; /* or it stands by this topic's name */
    int react_any;          /* the open chat takes every reaction */
    dv_tray tray;
    int tray_beats; /* until what its field has in it is looked for */
    int tray_again; /* it is asked for the second time */
    int tray_more;  /* ...and then it is the ones after those on show */
    int tray_bots;  /* its cells are what a bot found */
    int tray_from;  /* the first cell that is of the session's page */
    dv_people people; /* for the "@..." being typed... */
    int people_at;    /* ...here; -1 = none */
    int smiles_beat;  /* the words of the emoji are still being read */
    char people_for[TG_GUI_MENTION_LEN]; /* what follows the "@" */
    dv_finds finds;       /* what the bot of "@bot words" found... */
    char finds_for[300];  /* ...for this text, looked for once; "" = none */
    int finds_smile;      /* stickers for the emoji that is all of it */
    int finds_keys;       /* one of those was chosen with the keys */
    char finds_say[96];   /* what the bot wants written after its name */
    int finds_beats;      /* until it is asked */
    int finds_more;       /* and then for the ones after those on show */
    unsigned short recent[12];
    Object *search;
    Object *rail;   /* the folders, with the menu's button on top... */
    Object *beside; /* the chats beside a forum's topics, with the column */
    Object *beside_column; /* that has a button over them, */
    Object *beside_top;
    Object *forum_top;    /* and what is over the topics, in the place */
    Object *search_strip; /* of the search's strip */
    Object *burger; /* ...which is here when there are none */
    Object *lists; /* the list or the menu */
    Object *menu;
    int menu_open;
    int profile_read;
    dv_menu items;
    Object *pages;
    Object *strip; /* the menu bar */
    Object *qr;
    Object *login_top;
    Object *login_field;
    Object *login_bottom;
    int page;
    int locked; /* the passcode is being asked for */
    dv_login login;
    dv_folders folders;
    Object *bar;     /* the message answered or changed, over the composer */
    int bar_on;
    int bar_what; /* AMUI_BAR_... */
    int over;     /* the caption, or the preview, goes over the rest */
    unsigned long over_for; /* the message being changed, 0 = a new one */
    int found_kind; /* the chats whose messages are looked for */
    unsigned long want[AMUI_WANTS][2]; /* photos to be saved, each as soon */
    int wants;                         /* as it is here */
    unsigned long later_id;   /* the message that waits being changed, */
    unsigned long later_when; /* when it goes, */
    char later_said[TG_GUI_POLL_ITEM_LEN]; /* and its row in the list */
    int dates_shop;           /* the calendar is for business_dated */
    int later_row;            /* the one the menu, or the calendar, is of */
    char bar_title[TG_GUI_NAME_MAX + 32];
    char bar_text[TG_GUI_REPLY_MAX];
    int editing;     /* the composer has a message's text... */
    char draft[TG_GUI_INPUT_MAX]; /* ...and what it had before */
    Object *pin;     /* the pinned message, under the header */
    Object *tongue;  /* and the strip that translates the chat */
    int tongue_on;
    int pin_on;
    Object *pick;    /* over the list: a chat to forward to is wanted... */
    unsigned long forward_id;
    char ask_there[TG_GUI_NAME_MAX]; /* or: what a bot is asked there */
    unsigned long key_id; /* the message of the button pressed, and which */
    int key_no;
    int key_what; /* what it left to do when its answer has been seen to */
    char key_ask[TG_GUI_NAME_MAX];
    int forward_many; /* all those selected, not it alone */
    int forward_hits;   /* those chosen in the third column */
    int pick_from;    /* the message a selection with the mouse began at */
    int pick_to;
    int press_shift;
    int press_y;
    int press_x;
    int press_twice;
    unsigned long seen_id; /* the last message that was in view */
    unsigned long words_len; /* of the text some of which is selected */
    int find;        /* ...or words of the open chat's messages */
    Object *root;    /* the columns */
    Object *left;    /* the list's column */
    Object *right;   /* the chat's */
    Object *side;    /* the third one */
    Object *numbers; /* in the place of `right`: the statistics */
    Object *stats_top;
    Object *stats_view;
    stats_page stats;
    article_page article; /* or this, in the same place */
    char article_url[DV_URL_MAX]; /* a link of it was clicked */
    unsigned long stats_asked; /* the chat last asked whether it has some */
    Object *info;
    Object *info_top;
    int side_on;
    Object *seek;       /* the third column's field, in a strip of its own */
    Object *seek_row;
    Object *seek_strip;
    int seek_on;        /* it is there */
    int seek_beats;     /* what is typed is looked for when they are gone */
    int side_alone;  /* no room for the chat beside it */
    int read_beats;  /* before the chat's page is read */
    int fresh;       /* beats: just opened, what is round it first */
    column about;
    int lit_beats;
    int dated_beats;
    int unread; /* how many the chat being opened had */
    Object *popup;   /* the menu's window */
    Object *tip_obj; /* the view the mouse is over, what its bubble says, */
    APTR tip_bubble; /* the bubble, where, and how long until it comes */
    char tip[96];
    int tip_x;
    int tip_y;
    int tip_beats;
    int popup_no;    /* which menu: an old one's goodbye is not the new's */
    int popup_x;
    int popup_y;
    int popup_left;  /* it ends at popup_x */
    tg_gui_chat row; /* the chat the list's menu is about */
    unsigned long pin_of; /* the pinned chat the mouse holds... */
    int pin_from;         /* ...from which row of the list... */
    int pin_at;           /* ...to which */
    tg_gui_chat carried;  /* the one on its way to a folder */
    int search_waits; /* letters typed and not looked for yet */
    unsigned long want_topic; /* the one named where a row was clicked */
    int beside_on;
    int beside_hold; /* one of them is being opened: they stay */
    int row_beside;  /* the row under the menu is one of them */
    unsigned long beside_no; /* which of the session's they are */
    int pin_moved;
    int calls;           /* what was found are the calls */
    int lately;          /* the list is the chats opened from a search */
    unsigned long topic; /* the one being named; 0 = a new one */
    int topic_shut;      /* what the menu of the row said of it */
    Object *tags;    /* the tags over the list, as high as tags_h */
    int tags_h;      /* 0 = not shown */
    Object *asks;    /* what Telegram asks of a chat, stranger.h's */
    int asks_h;
    int hashes;      /* it is that of hashes.h instead */
    int posts;       /* what is looked for are the public posts */
    tg_reaction tag; /* the one its menu and its name are about */
    unsigned long tag_id; /* on this message, 0 = in the strip */
    int popup_what;  /* AMUI_POPUP_... */
    int tray_at;           /* the set its menu is of */
    int seen_emoji;        /* the set on show is of custom emoji */
    unsigned long tray_hi; /* or the document */
    unsigned long tray_lo;
    int popup_up;    /* it ends there, the next time */
    unsigned long adding; /* the group new members are chosen for */
    int person;      /* whose menu that is, a row of the column */
    unsigned long person_of; /* and of which group */
    Object *prefs;   /* the settings' box */
    Object *set_top;
    Object *set_view;
    Object *set_foot;
    dv_send set_ends; /* what is written there */
    int set_page;     /* the page drawn last */
    int set_left[6][2]; /* pages left for others, and how far down */
    int set_leaves;     /* where the next of them goes */
    int rail_k;       /* the folder a menu is for */
    settings set;
    dv_notice note;  /* news while the user is elsewhere... */
    struct Window *notice; /* ...the card that says so */
    int notice_over; /* what of it is under the mouse */
    int notice_beats;
    unsigned long notice_hi; /* whose */
    unsigned long notice_lo;
    unsigned long news;      /* state->notify_seq already told */
    char said[TG_GUI_STATUS_MAX]; /* what the title says after the name */
    dv_popup actions;
    Object *view_window; /* a photo on the whole screen */
    Object *view;
    viewer photo;
    int view_w;
    int view_h;
    int view_x; /* where the mouse took hold of it */
    int view_y;
    int view_moved;
    int beacon; /* the system shows the notices */
    tales told; /* the stories */
    Object *tale_window; /* the one that is watched, on the whole screen */
    Object *tale_view;
    tales_watch tale;
    int tale_moves; /* the file on its way is its film */
    tg_mtproto_song song; /* of a person's page: the last one asked for */
    int song_moves; /* and the file on its way is that: 1 = to be heard, 2 =
                       it was ended before, or something else is heard */
    int tale_over;  /* its time is over: the next one was asked for */
    int tale_new;   /* its frame has something else to show */
    unsigned long cleared; /* dv_pictures_now, when the disk's were to go */
    int clears;            /* which, room.h: -1 = all */
    int share; /* the list's part of the width, in thousandths */
    int share_new;
    Object *dates;     /* the calendar's window, and its view */
    Object *dates_view;
    dv_calendar cal;
    Object *crop;      /* the window of a picture's square, over prefs */
    dv_crop square;
    unsigned long once_id; /* what can be seen once, seen now; 0 = none */
    time_t once_until;     /* 0 = until it is not seen any more */
    unsigned long once_hi; /* its picture */
    unsigned long once_lo;
    char once_path[200];   /* and its file */
    int crop_managed;  /* it is the group's of manage.h, not one's own; or
                          an AMUI_CHAT_FACE_..., the open chat's */
    Object *crop_over; /* the window that sleeps under it */
    amui_fields form;
    int quiet;         /* the message goes without a sound */
    unsigned long when; /* and not before then, 0 = now */
    unsigned long effect_hi; /* and with this effect, 0 = none, once the */
    unsigned long effect_lo; /* menu says so: */
    int effect_goes;
    Object *search_row;
    int found;          /* the list is what a search found: */
    int found_mine;     /* first so many chats known here, */
    int found_chats;    /* then those Telegram knows, then messages */
    int found_all;      /* of the second: so many there are */
    int search_beats;   /* until Telegram is asked for what is typed */
    char toast[256];
    dv_ask ask;
    Object *ask_box; /* 0 = nothing is asked */
    int ask_said;    /* -1 = no answer yet */
    int place[4]; /* the window's, as it was the last time; w 0 = none */
    int toast_beats;
    struct MUI_CustomClass *mcc;
    struct MUI_CustomClass *field_mcc;
    struct MUI_InputHandlerNode beat;
    struct MUI_InputHandlerNode reel;
    int reeling; /* `reel` is with the application */
    struct MsgPort *reel_port; /* MUI's own timer is too slow for them */
    struct timerequest *reel_io;
    struct { /* side by side with dv_films */
        film *f;
        unsigned long base;  /* the clock when it began */
        unsigned long stood; /* where it stands, held */
        int hold;            /* the user's */
        char name[32];       /* its file's, without the drawer */
    } film[DV_FILMS];
    unsigned long film_hi; /* the chat they are in */
    unsigned long film_lo;
    unsigned long film_bad[8]; /* not to be tried again */
    int film_bad_at;
    unsigned long gif_no[AMUI_NO]; /* not to come down by themselves again */
    int gif_no_at;
    unsigned long film_asked; /* clicked: it plays though the others do not */
    struct Layer_Info *stage_info; /* where they are painted first */
    struct BitMap *stage_map;
    struct Layer *stage;
    int stage_w;
    int stage_h;
    int look_as;               /* what the stickers are there, MOVES_AS_... */
    int cine_was;              /* how loud it was before silence */
    int cine_again;            /* it stands still: painted some more times */
    unsigned long cine_bar_at; /* the time its line shows */
    dv_cine cine; /* the video on the whole screen, while cine_film() */
    int beat_due; /* times it was time for one: amui_loop() */
    int handling; /* a beat in MUI's timer handler */
    unsigned long touched; /* when a key or the mouse was last used here */
    int beating;
    int beats;
    int busy;            /* Telegram is being asked: no second question */
    int older_done;      /* the chat's start is here */
    unsigned long pictures;
    unsigned long avatars; /* of tg_gui_draw_avatars_gen, the ones seen */
    unsigned long newest;
    int total;           /* the history's height at the last look */
    struct RastPort measure;
    struct TextFont *font;      /* what words are written with: */
    struct TextFont *lent;      /* MUI's, not ours to close */
    struct TextFont *held;      /* the same, opened by us */
    struct TextFont *mono;
    struct TextFont *large;
    dv_chat history;
    files wanted;           /* asked for with a click */
    int files_moved;        /* how far it is changed: to be drawn */
    unsigned long new_when; /* the next look for a newer Amigram */
    int new_looks;          /* it is looked for at all */
    int new_part;           /* hundredths of it that are here */
    unsigned long press_id; /* the message whose file the button is on */
    unsigned long answer_id; /* the one clicked twice, to be answered */
    dv_spot press_spot;     /* or the link, or the like */
    unsigned long heard_hi; /* the chat of what is being heard */
    unsigned long heard_lo;
    unsigned long heard_at; /* its number in the list, for the way back */
    unsigned long hit_sound; /* a message of the third column, to be heard: */
    int hit_song;            /* a voice message, or music */
    int hear_on;            /* the strip of it is there */
    unsigned long line_id;  /* whose line the mouse holds, */
    int line_x;             /* and where that is in its view */
    int line_w;
    Object *hear;
    char heard_who[TG_GUI_NAME_MAX];
    char heard_where[TG_GUI_NAME_MAX];
    char heard_file[256]; /* what the system's player has of it, "" = no */
    char heard_path[256]; /* where it is on the disk, once it is */
    int heard_song;       /* music, no voice message */
    unsigned long told_hi;  /* the chat a voice message is recorded for */
    unsigned long told_lo;
    int record_once;        /* what is recorded is heard once */
    int voice_up;           /* AMUI_VOICE_FILE is on its way */
    Object *go;             /* the button that sends, or records */
    Object *shield;         /* over the list, while a proxy is in use */
    int shield_on;
    Object *line;           /* under it: what is wrong with that */
    int line_on;
    char line_text[64];
    time_t line_from;       /* since when it is being tried */
    int proxy_was;          /* its state, as last shown */
    int saved_of;       /* the row of the file amui.actions is about */
    int pack_of;        /* the same, the row of a set */
    int proxy_of;           /* the one in the form or the menu, -1: new */
    int again;              /* Telegram is reached another way now */
    int pumping;            /* the window lives on while it is waited for */
    int stop;               /* and that is to end */
    struct {
        ULONG method;
        LONG value;
    } kept[AMUI_KEPT];
    int kept_n;
    struct MUI_InputHandlerNode checks;
    int checking;
    char title[TG_GUI_STATUS_MAX + 80];
} amui;

static int (*amui_task)(tg_gui_state *state) = 0;
static int (*amui_task_again)(tg_gui_state *state) = 0; /* it failed */

/* ---- The canvas ---- */

typedef struct amui_paint {
    struct RastPort *rp;
} amui_paint;

static void amui_fill(dv_canvas *c, int x, int y, int w, int h,
                      unsigned long rgb)
{
    if (w > 0 && h > 0) {
        FillPixelArray(((amui_paint *)c->ctx)->rp, x, y, w, h, rgb);
    }
}

static void amui_argb(dv_canvas *c, int x, int y, int w, int h,
                      const unsigned char *pixels, int stride)
{
    if (w > 0 && h > 0) {
        WritePixelArrayAlpha((APTR)pixels, 0, 0, stride,
                             ((amui_paint *)c->ctx)->rp, x, y, w, h,
                             0xffffffffUL);
    }
}

static void amui_rgb(dv_canvas *c, int x, int y, int w, int h,
                     const unsigned char *pixels, int stride)
{
    /* only what shows: the background is as large as the chat */
    if (x < c->clip_x) {
        pixels += (c->clip_x - x) * 3;
        w -= c->clip_x - x;
        x = c->clip_x;
    }
    if (y < c->clip_y) {
        pixels += (c->clip_y - y) * stride;
        h -= c->clip_y - y;
        y = c->clip_y;
    }
    w = w > c->clip_x + c->clip_w - x ? c->clip_x + c->clip_w - x : w;
    h = h > c->clip_y + c->clip_h - y ? c->clip_y + c->clip_h - y : h;
    if (w > 0 && h > 0) {
        WritePixelArray((APTR)pixels, 0, 0, stride,
                        ((amui_paint *)c->ctx)->rp, x, y, w, h, RECTFMT_RGB);
    }
}

static struct TextFont *amui_font_of(int font)
{
    return font == DV_FONT_MONO                       ? amui.mono
           : font == DV_FONT_TITLE && amui.large != 0 ? amui.large
                                                      : amui.font;
}

static void amui_font(struct RastPort *rp, int font)
{
    ULONG style = font == DV_FONT_BOLD || font == DV_FONT_SMALL ? FSF_BOLD
                  : font == DV_FONT_ITALIC                      ? FSF_ITALIC
                                                                : 0;

    if (font == DV_FONT_TITLE) {
        style = FSF_BOLD;
    }
    SetFont(rp, amui_font_of(font));
    SetSoftStyle(rp, style, FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED);
}

static void amui_text(dv_canvas *c, int font, unsigned long rgb, int x,
                      int baseline, const char *text, unsigned long len)
{
    struct RastPort *rp = ((amui_paint *)c->ctx)->rp;

    amui_font(rp, font);
    SetRPAttrs(rp, RPTAG_PenMode, FALSE, RPTAG_FgColor, rgb, TAG_DONE);
    Move(rp, x, baseline);
    Text(rp, (CONST_STRPTR)text, len);
}

static int amui_width(dv_canvas *c, int font, const char *text,
                      unsigned long len)
{
    (void)c;
    amui_font(&amui.measure, font);
    return TextLength(&amui.measure, (CONST_STRPTR)text, len);
}

/* A photo; of a film that plays, the picture it has now. */
static const unsigned char *amui_photo(dv_canvas *c, const tg_gui_message *m,
                                       int w, int h)
{
    const unsigned char *rgb = 0;
    int k;

    for (k = 0; k < DV_FILMS && rgb == 0; ++k) {
        if (amui.film[k].f != 0 && dv_films[k].id == m->id) {
            rgb = film_picture(amui.film[k].f, w, h);
        }
    }
    return rgb != 0 ? rgb : dv_pictures_photo(c, m, w, h);
}

/* Where the canvas is told of what may move, the picture it has now; its
   still until there is one, and everywhere else. */
static const unsigned char *amui_sticker(dv_canvas *c,
                                         const tg_gui_message *m, int w,
                                         int h)
{
    const unsigned char *now =
        c->spot != 0 ? moves_picture(m->photo_id_hi, m->photo_id_lo, w, h)
                     : 0;

    return now != 0 ? now : dv_pictures_sticker(c, m, w, h);
}

static const unsigned char *amui_gif(dv_canvas *c, unsigned long id_hi,
                                     unsigned long id_lo, int w, int h)
{
    return c->spot != 0 ? moves_picture(id_hi, id_lo, w, h) : 0;
}

static const unsigned char *amui_own(dv_canvas *c, int slot, int size,
                                     int *inked)
{
    const unsigned char *still = dv_pictures_own(c, slot, size, inked);
    const unsigned char *now = 0;
    unsigned long hi;
    unsigned long lo;

    if (still != 0 && c->spot != 0 &&
        tg_mtproto_own_emoji(slot, &hi, &lo) != 0) {
        now = moves_picture(hi, lo, size, size);
    }
    return now != 0 ? now : still;
}

static int amui_face(dv_canvas *c, unsigned long index, unsigned long *id_hi,
                     unsigned long *id_lo)
{
    (void)c;
    return tg_gui_session_face(index, id_hi, id_lo);
}

static void amui_canvas(dv_canvas *c, amui_paint *paint, struct RastPort *rp)
{
    int k;

    memset(c, 0, sizeof(*c));
    paint->rp = rp;
    c->ctx = paint;
    c->fill = amui_fill;
    c->argb = amui_argb;
    c->rgb = amui_rgb;
    c->text = amui_text;
    c->width = amui_width;
    c->avatar = dv_pictures_avatar;
    c->photo = amui_photo;
    c->sticker = amui_sticker;
    c->gif = amui_gif;
    c->own = amui_own;
    c->face = amui_face;
    c->wave = waves_bars;
    for (k = 0; k < DV_FONTS; ++k) {
        struct TextFont *font = amui_font_of(k);

        c->ascent[k] = font->tf_Baseline + 1;
        c->height[k] = font->tf_YSize + 2;
    }
}

/* ---- What the client does ---- */

/* A colour as MUI wants the ground of an object. The same address would be
   the same colour to it: each theme has its own. */
static const char *amui_ground(int which, unsigned long rgb)
{
    static char spec[3 * (2 * DV_TINTS + DV_THEMES - 2)][32];
    int theme = amui.set.theme;
    unsigned long r = (rgb >> 16 & 255UL) * 0x01010101UL;
    unsigned long g = (rgb >> 8 & 255UL) * 0x01010101UL;
    unsigned long b = (rgb & 255UL) * 0x01010101UL;

    which += 3 * (theme <= DV_NIGHT ? theme + 2 * amui.set.tint
                                    : 2 * DV_TINTS + theme - 2);
    sprintf(spec[which], "2:%08lX,%08lX,%08lX", r, g, b);
    return spec[which];
}

static void amui_redraw(Object *obj)
{
    if (obj != 0) {
        ++amui.ours;
        MUI_Redraw(obj, MADF_DRAWOBJECT);
        --amui.ours;
    }
}

static void amui_activate(Object *obj)
{
    if (obj == amui.input && amui.wide_does != AMUI_WIDE_NONE) {
        obj = 0; /* it is not there */
    }
    SetAttrs(amui.window, MUIA_Window_ActiveObject,
             obj != 0 ? (ULONG)obj : (ULONG)MUIV_Window_ActiveObject_None,
             TAG_DONE);
}

/* The field of the page on show. */
static void amui_activate_own(void)
{
    amui_activate(amui.state->mode == TG_GUI_MODE_CHAT       ? amui.input
                  : amui.state->mode == TG_GUI_MODE_LOGIN_QR ? 0
                                                    : amui.login_field);
}

static amui_view *amui_data(Object *obj);
static void amui_show_me(Object *obj, int on);

/* Which folders the chat the mouse carries is in. */
static void amui_carry_has(void)
{
    dv_folders *f = &amui.folders;
    int k;

    for (k = 0; f->carry && k < f->count; ++k) {
        f->has[k] = tg_gui_session_folder_holds(k, amui.carried.index);
    }
}

/* The folders as the session has them now, and the column with them. */
static void amui_folders(void)
{
    dv_folders *f = &amui.folders;
    int had = f->count;
    int k;

    if (amui.rail != 0 && amui_data(amui.rail)->drag == AMUI_DRAG_FOLDER &&
        amui.pin_moved) {
        return; /* one is on its way */
    }
    f->count = tg_gui_session_folder_count();
    f->count = f->count > DV_FOLDERS_MAX ? DV_FOLDERS_MAX : f->count;
    f->current = tg_gui_session_folder_current();
    for (k = 0; k < f->count; ++k) {
        tg_gui_driver_text_from_utf8(f->title[k], sizeof(f->title[k]),
                                     tg_gui_session_folder_title(k));
        f->unread[k] = tg_gui_session_folder_unread(k, &f->loud[k]);
        if (!habits_muted()) {
            f->unread[k] = f->loud[k];
        }
    }
    f->away = tg_gui_session_archived_count() > 0 ||
              tg_gui_session_archive_view();
    f->away_on = tg_gui_session_archive_view();
    f->away_loud = amui.state->archive_unread_loud;
    f->away_unread = f->away_loud || habits_muted()
                         ? (int)amui.state->archive_unread
                         : 0;
    amui_carry_has();
    if ((had > 0) != (f->count > 0)) {
        SetAttrs(amui.burger, MUIA_ShowMe, f->count == 0, TAG_DONE);
        SetAttrs(amui.rail, MUIA_ShowMe, f->count > 0, TAG_DONE);
    }
    if (f->count > 0) {
        amui_redraw(amui.rail);
    }
}

/* The field over the column's list comes and goes. */
static void amui_seek_show(void)
{
    if (amui.seek_on == amui.about.seeking) {
        return;
    }
    amui.seek_on = amui.about.seeking;
    amui.seek_beats = 0;
    SetAttrs(amui.seek, MUIA_NoNotify, TRUE, MUIA_Textinput_Contents,
             (ULONG) "", TAG_DONE);
    if (DoMethod(amui.side, MUIM_Group_InitChange)) {
        SetAttrs(amui.seek_strip, MUIA_ShowMe, amui.seek_on, TAG_DONE);
        DoMethod(amui.side, MUIM_Group_ExitChange);
    }
    if (!amui.side_on) {
        return;
    }
    if (amui.seek_on) {
        amui_activate(amui.seek);
    } else {
        amui_activate_own();
    }
}

static unsigned long amui_heard_id(void);
static int amui_heard_here(void);
static int amui_heard_held(void);

/* Where the files are that the third column lists. 1 = a row changed. */
static int amui_hits_look(int disk)
{
    column *c = &amui.about;
    const dv_files *now = &amui.history.files;
    unsigned long heard =
        amui_heard_here() && !amui_heard_held() ? amui_heard_id() : 0UL;
    int stale = heard != c->heard;
    int k;

    if (!column_has_files(c)) {
        return 0;
    }
    c->heard = heard;
    for (k = 0; k < c->hit_count - (c->more != 0); ++k) {
        int is = files_state(&amui.wanted, c->hits[k].index, c->file[k],
                             disk);

        stale = stale || is != c->file[k] ||
                (is == DV_FILE_MOVES &&
                 (now->percent != c->file_percent ||
                  strcmp(now->done, c->file_done) != 0));
        c->file[k] = (unsigned char)is;
    }
    c->file_percent = now->percent;
    strcpy(c->file_done, now->done);
    return stale;
}

static void amui_side_files(int disk)
{
    if (amui.side_on && amui_hits_look(disk)) {
        column_rows(&amui.about, amui.state);
        amui_redraw(amui.info);
    }
}

static void amui_side_draw(void)
{
    amui_seek_show();
    if (amui.side_on) {
        (void)amui_hits_look(1);
        column_rows(&amui.about, amui.state);
        amui_redraw(amui.info_top);
        amui_redraw(amui.info);
    }
}

static tg_gui_state *amui_beside; /* its chats, and nothing else, are used */

/* While a forum's topics are in the list the chats stand beside them, as
   pictures alone, and the forum's name is over them; looked at again when
   the session says that something changed. */
static void amui_beside_look(void)
{
    const tg_gui_state *s = amui.state;
    int on = amui.beside_hold ||
             (s->mode == TG_GUI_MODE_CHAT && tg_gui_topics_listed(s) &&
              !amui.menu_open && !amui.find && amui.forward_id == 0UL &&
              amui.adding == 0UL);

    if (on && amui_beside == 0) {
        amui_beside = (tg_gui_state *)calloc(1U, sizeof(*amui_beside));
        on = amui_beside != 0;
    }
    if (on && !amui.beside_hold &&
        (!amui.beside_on ||
         amui.beside_no != tg_gui_session_beside_number())) {
        amui.beside_no = tg_gui_session_beside_number();
        tg_gui_session_beside(amui_beside);
        amui_redraw(amui.beside);
    }
    if (on == amui.beside_on) {
        return;
    }
    amui.beside_on = on;
    /* what was under the mouse when they went away is not any more */
    amui_data(amui.forum_top)->over = 0;
    amui_data(amui.beside_top)->over = 0;
    if (on) {
        Object *active = 0;

        GetAttr(MUIA_Window_ActiveObject, amui.window, (ULONG *)&active);
        if (active == amui.search) {
            amui_activate(amui.input); /* it goes away */
        }
    }
    if (DoMethod(amui.left, MUIM_Group_InitChange)) {
        amui_show_me(amui.beside_column, on);
        amui_show_me(amui.forum_top, on);
        amui_show_me(amui.search_strip, !on);
        DoMethod(amui.left, MUIM_Group_ExitChange);
    }
}

static void amui_redraw_all(void)
{
    amui_beside_look();
    amui_folders();
    amui_redraw(amui.forum_top);
    amui_redraw(amui.list);
    amui_redraw(amui.header);
    amui_redraw(amui.chat);
    amui_redraw(amui.wide);
    amui_side_draw();
}

/* The window's title: the program's name, and how the connection gets on. */
static void amui_status(const char *text)
{
    if (text != amui.said) {
        tg_gui_window_copy(amui.said, sizeof(amui.said),
                           text != 0 ? text : "");
    }
    tg_gui_notify_title(amui.state, amui.title, sizeof(amui.title));
    if (text != 0 && text[0] != '\0') {
        unsigned long n = (unsigned long)strlen(amui.title);

        tg_gui_window_copy(amui.title + n, sizeof(amui.title) - n, " - ");
        n = (unsigned long)strlen(amui.title);
        tg_gui_window_copy(amui.title + n, sizeof(amui.title) - n, text);
    }
    if (amui.window != 0) {
        SetAttrs(amui.window, MUIA_Window_Title, (ULONG)amui.title, TAG_DONE);
    }
}

/* How something went, over the chat for a few seconds. */
static void amui_toast(const char *text)
{
    if (text == 0 || text[0] == '\0') {
        return;
    }
    tg_gui_window_copy(amui.toast, sizeof(amui.toast), text);
    amui.toast_beats =
        AMUI_TOAST_BEATS * (strlen(amui.toast) > 60U ? 2 : 1);
    amui_redraw(amui.prefs != 0       ? amui.set_view
                : amui.tale_view != 0 ? amui.tale_view
                : amui.view != 0      ? amui.view
                                      : amui.chat);
}

static int amui_view_height(Object *obj)
{
    return _mheight(obj);
}

static amui_view *amui_data(Object *obj)
{
    return (amui_view *)INST_DATA(amui.mcc->mcc_Class, obj);
}

/* A new height of the history: what the reader sees stays where it is when
   messages come under it, and follows them when it is at the bottom. */
/* A text that is not what it was has nothing selected any more. */
static void amui_words_check(void)
{
    const tg_gui_state *s = amui.state;
    int i;

    for (i = 0; i < s->message_count && amui.history.sel_id != 0UL; ++i) {
        if (s->messages[i].id == amui.history.sel_id &&
            strlen(s->messages[i].text) == amui.words_len) {
            return;
        }
    }
    amui.history.sel_id = 0UL;
}

static int amui_look_kind(void);

static void amui_history_changed(void)
{
    const tg_gui_state *s = amui.state;
    amui_view *v = amui_data(amui.chat);
    unsigned long newest =
        s->message_count > 0 ? s->messages[s->message_count - 1].id : 0UL;
    amui_paint paint;
    dv_canvas c;

    if (_mwidth(amui.chat) <= 0 || amui.font == 0) {
        return;
    }
    amui_words_check();
    (void)amui_look_kind();
    files_look(&amui.wanted, s, &amui.history.files, 1);
    polls_look(s, &amui.history.polls);
    effects_look(s, cine_clock(), habits_moves(HABITS_EFFECTS));
    amui_canvas(&c, &paint, 0);
    amui.history.card = amui.older_done || s->message_count == 0
                            ? stranger_card(s, &amui.about)
                            : 0;
    dv_chat_layout(&c, &amui.history, s, _mwidth(amui.chat));
    if (v->scroll > 0 && newest != amui.newest &&
        amui.history.total > amui.total) {
        v->scroll += amui.history.total - amui.total;
    }
    amui.newest = newest;
    amui.total = amui.history.total;
}

static void amui_show_me(Object *obj, int on)
{
    SetAttrs(obj, MUIA_ShowMe, on, TAG_DONE);
}

/* The chat, or the statistics or an article in its place. */
static void amui_right_show(void)
{
    ULONG weight = 0;

    int instead = amui.stats.on || amui.article.on;

    if (instead) { /* as wide as the chat was made by hand */
        GetAttr(MUIA_HorizWeight, amui.right, &weight);
        if (weight != 0) {
            SetAttrs(amui.numbers, MUIA_HorizWeight, weight, TAG_DONE);
        }
    }
    amui_show_me(amui.right, !amui.side_alone && !instead);
    amui_show_me(amui.numbers, !amui.side_alone && instead);
}

/* The third column beside the chat, or in its place when the window has no
   room for both. */
static void amui_side(int on)
{
    int room = _mwidth(amui.pages) - DV_LIST_MIN_W - DV_CHAT_MIN_W + 90 -
               (amui.folders.count > 0 ? DV_RAIL_W : 0);
    int alone = on && room < DV_INFO_MIN_W;

    if (on == amui.side_on && alone == amui.side_alone) {
        return;
    }
    if (on && !amui.side_on) {
        amui_data(amui.info)->scroll = 0;
    }
    amui.side_on = on;
    amui.side_alone = alone;
    column_rows(&amui.about, amui.state);
    if (DoMethod(amui.root, MUIM_Group_InitChange)) {
        amui_right_show();
        amui_show_me(amui.side, on);
        DoMethod(amui.root, MUIM_Group_ExitChange);
    }
    amui_redraw(amui.header);
}

/* ---- The statistics ---- */

static void amui_stats_end(void)
{
    if (!amui.stats.on && !amui.article.on) {
        return;
    }
    stats_close(&amui.stats);
    article_close(&amui.article);
    if (DoMethod(amui.root, MUIM_Group_InitChange)) {
        amui_right_show();
        DoMethod(amui.root, MUIM_Group_ExitChange);
    }
}

/* Those of the open chat, or of its message `id`. */
static void amui_stats_open(unsigned long id)
{
    char title[96];

    if (amui.side_alone) {
        amui_side(0); /* they come where it is */
    }
    article_close(&amui.article);
    sprintf(title, "%.40s: %.50s", TG_STR(MSG_M_STATS), amui.state->title);
    stats_open(&amui.stats, tg_gui_session_current_peer_index(), id, title);
    amui_data(amui.stats_view)->scroll = 0;
    if (DoMethod(amui.root, MUIM_Group_InitChange)) {
        amui_right_show();
        DoMethod(amui.root, MUIM_Group_ExitChange);
    }
    amui_redraw(amui.stats_top);
    amui_redraw(amui.stats_view);
}

/* The article message mi's link leads to, in the chat's place. */
static void amui_article_open(int mi)
{
    static char url[DV_URL_MAX];
    const tg_gui_message *m = &amui.state->messages[mi];

    url[0] = '\0'; /* the message may say the address itself */
    if (!dv_page_link(m, url, sizeof(url)) ||
        (url[0] == '\0' && !tg_gui_first_url(m, url, sizeof(url)))) {
        return;
    }
    if (amui.side_alone) {
        amui_side(0); /* it comes where it is */
    }
    stats_close(&amui.stats);
    article_open(&amui.article, tg_gui_session_current_peer_index(), url,
                 "Instant View");
    amui_data(amui.stats_view)->scroll = 0;
    if (DoMethod(amui.root, MUIM_Group_InitChange)) {
        amui_right_show();
        DoMethod(amui.root, MUIM_Group_ExitChange);
    }
    amui_redraw(amui.stats_top);
    amui_redraw(amui.stats_view);
}

static void amui_link(const char *url);

static void amui_article_beat(void)
{
    static char url[DV_URL_MAX];
    int rc;

    if (!amui.article.on || !tg_gui_session_is_open()) {
        return;
    }
    if (tg_gui_session_current_peer_index() != amui.article.peer) {
        amui_stats_end();
        return;
    }
    amui.busy = 1;
    rc = article_step(&amui.article, stdout);
    amui.busy = 0;
    if (rc < 0) { /* Telegram has none after all: the page itself */
        strcpy(url, amui.article.url);
        amui_stats_end();
        amui_link(url);
    } else if (rc != 0) {
        amui_redraw(amui.stats_view);
    }
}

/* Something of them is still to be asked for. */
static int amui_stats_asks(void)
{
    return amui.stats.on && (amui.stats.state == STATS_WAITS ||
                             (amui.stats.state == STATS_HERE &&
                              stats_waits(&amui.stats) >= 0));
}

/* One question more about them; or, once for a chat this account runs,
   whether it has any, for the menus to know. */
static void amui_stats_beat(void)
{
    const tg_gui_state *s = amui.state;
    unsigned long peer = tg_gui_session_current_peer_index();

    if (!tg_gui_session_is_open()) {
        return;
    }
    if (amui.stats.on && peer != amui.stats.peer) {
        amui_stats_end();
    } else if (amui.stats.on) {
        amui.busy = 1;
        if (stats_step(&amui.stats, (unsigned long)time(0), stdout)) {
            amui_redraw(amui.stats_view);
        }
        amui.busy = 0;
    } else if (amui.stats_asked != peer && amui.fresh == 0 &&
               s->title[0] != '\0' &&
               (s->channel & (TG_GUI_CHANNEL_STAFF |
                              TG_GUI_CHANNEL_COMMENTS)) ==
                   TG_GUI_CHANNEL_STAFF &&
               tg_gui_session_link_failures() == 0UL &&
               !tg_gui_session_photo_pending()) {
        amui.stats_asked = peer;
        amui.busy = 1;
        if (tg_gui_session_stats_may(peer) < 0) {
            (void)tg_gui_session_stats_ask(peer, stdout);
        }
        amui.busy = 0;
    }
}

/* The message being changed, when another file can take the place of its
   own; else 0. */
static const tg_gui_message *amui_swap(void)
{
    const tg_gui_state *s = amui.state;
    int i;

    for (i = 0; s->edit_to_id != 0UL && i < s->message_count; ++i) {
        if (s->messages[i].id == s->edit_to_id) {
            return dv_swap_can(&s->messages[i]) != DV_SWAP_NOT
                       ? &s->messages[i]
                       : 0;
        }
    }
    return 0;
}

/* The message being changed, 0 = none, or it is not among those here. */
static const tg_gui_message *amui_editing(void)
{
    const tg_gui_state *s = amui.state;
    int i;

    for (i = 0; s->edit_to_id != 0UL && i < s->message_count; ++i) {
        if (s->messages[i].id == s->edit_to_id) {
            return &s->messages[i];
        }
    }
    return 0;
}

#define AMUI_BAR_REPLY 0 /* or the message being changed */
#define AMUI_BAR_CARRY 1 /* the ones to be forwarded */
#define AMUI_BAR_PAGE 2  /* what the link of the text leads to */

/* The strip over the composer: there when the next message is an answer,
   or a message being changed, and for what goes with it. */
static void amui_bar(void)
{
    const tg_gui_state *s = amui.state;
    int on = s->reply_to_id != 0UL || s->edit_to_id != 0UL;
    char *at;

    if (amui.over_for != s->edit_to_id) { /* it stays as it is */
        const tg_gui_message *m = amui_editing();

        amui.over_for = s->edit_to_id;
        amui.over = m != 0 && m->above;
    }
    amui.bar_what = AMUI_BAR_REPLY;
    if (s->edit_to_id == 0UL && carry_here(s)) {
        amui.bar_what = AMUI_BAR_CARRY;
        carry_says(amui.bar_title, sizeof(amui.bar_title), amui.bar_text,
                   sizeof(amui.bar_text));
        on = 1;
    } else if (s->edit_to_id == 0UL && s->title[0] != '\0' &&
               carry_page(amui.bar_title, sizeof(amui.bar_title),
                          amui.bar_text, sizeof(amui.bar_text))) {
        amui.bar_what = AMUI_BAR_PAGE;
        on = 1;
    } else if (s->edit_to_id != 0UL) {
        int i;

        tg_gui_window_copy(amui.bar_title, sizeof(amui.bar_title),
                           TG_STR(MSG_M_EDITING));
        if (amui.later_id == s->edit_to_id) {
            tg_gui_window_copy(amui.bar_text, sizeof(amui.bar_text),
                               amui.later_said);
        }
        for (i = 0; i < s->message_count &&
                    amui.later_id != s->edit_to_id; ++i) {
            if (s->messages[i].id == s->edit_to_id) {
                tg_gui_strip_markers(amui.bar_text, sizeof(amui.bar_text),
                                     s->messages[i].text);
            }
        }
    } else if (on) {
        tg_locale_format(amui.bar_title, sizeof(amui.bar_title),
                         TG_STR(MSG_M_REPLY_TO), s->reply_sender);
        tg_gui_window_copy(amui.bar_text, sizeof(amui.bar_text),
                           s->reply_snippet);
    }
    dv_plain_label(amui.bar_text);
    for (at = amui.bar_text; *at != '\0'; ++at) {
        *at = *at == '\n' ? ' ' : *at;
    }
    if (on != amui.bar_on) {
        amui.bar_on = on;
        amui_show_me(amui.bar, on);
    }
    if (on) {
        amui_redraw(amui.bar);
    }
}

static void amui_jump(unsigned long id);

/* The strip that translates the chat. */
static void amui_tongue(void)
{
    int on = amui.state->title[0] != '\0' && !amui.state->topic_view
                 ? tongue_state(amui.state)
                 : TONGUE_NOT;

    if (on != amui.tongue_on) {
        if ((on != TONGUE_NOT) != (amui.tongue_on != TONGUE_NOT)) {
            amui_show_me(amui.tongue, on != TONGUE_NOT);
        }
        amui.tongue_on = on;
        amui_redraw(amui.tongue);
    }
}

/* The strip of what may be answered to somebody not known; 0 = none. */
static const dv_asks *amui_asks_now(void)
{
    const dv_asks *s = stranger_strip(amui.state);

    return s != 0 && tg_gui_session_user_blocked(amui.about.peer, 0,
                                                 stdout) == 1
               ? 0
               : s;
}

static void amui_asks(void)
{
    const dv_asks *s = amui_asks_now();
    amui_paint paint;
    dv_canvas c;
    int h = 0;

    if (s != 0 && amui.font != 0 && _mwidth(amui.chat) > 0) {
        amui_canvas(&c, &paint, 0);
        h = dv_asks_h(&c, s, _mwidth(amui.chat));
    }
    if (h != amui.asks_h) {
        if (amui.asks_h != 0) {
            amui_show_me(amui.asks, 0);
        }
        amui.asks_h = h;
        if (h != 0) { /* MUI asks how high again */
            amui_show_me(amui.asks, 1);
        }
    }
    if (h != 0) {
        amui_redraw(amui.asks);
    }
}

/* The strip under the header: the chat's pinned message. */
static void amui_pin(void)
{
    const tg_gui_state *s = amui.state;
    int on = s->pinned_id != 0UL && s->pinned_text[0] != '\0' &&
             s->title[0] != '\0';

    if (on != amui.pin_on) {
        amui.pin_on = on;
        amui_show_me(amui.pin, on);
    }
    if (on) {
        amui_redraw(amui.pin);
    }
    amui_tongue();
    amui_asks();
}

/* It is shown, and the strip goes on to the one pinned before it. */
static void amui_pin_go(void)
{
    if (amui.busy || amui.state->pinned_id == 0UL) {
        return;
    }
    amui_jump(amui.state->pinned_id);
    (void)tg_gui_session_pinned_next();
    amui_pin();
}

static void amui_pin_paint(dv_canvas *c, int x, int y, int w, int over)
{
    const tg_gui_state *s = amui.state;
    char title[32];
    char text[TG_GUI_TEXT_MAX];
    unsigned long n;
    char *at;

    if (s->pinned_count > 1 && s->pinned_index >= 1) {
        tg_locale_format(title, sizeof(title), TG_STR(MSG_G_PINNED_D_D),
                         s->pinned_index, s->pinned_count);
    } else {
        tg_gui_window_copy(title, sizeof(title), TG_STR(MSG_G_PINNED));
    }
    for (n = (unsigned long)strlen(title);
         n > 0UL && (title[n - 1UL] == ' ' || title[n - 1UL] == ':'); --n) {
        title[n - 1UL] = '\0'; /* it is alone on its line */
    }
    tg_gui_strip_markers(text, sizeof(text), s->pinned_text);
    dv_plain_label(text);
    for (at = text; *at != '\0'; ++at) {
        *at = *at == '\n' ? ' ' : *at;
    }
    dv_pin_paint(c, title, text, s->pinned_index, s->pinned_count, x, y, w,
                 over);
}

/* What is in the search box. */
static const char *amui_words(void)
{
    STRPTR typed = 0;

    GetAttr(MUIA_Textinput_Contents, amui.search, (ULONG *)&typed);
    return typed != 0 ? (const char *)typed : "";
}

/* The places a hashtag may be looked for in: the strip, or (w 0) the one at
   (x, y) of it. */
static int amui_hashes(dv_canvas *c, int x, int y, int w, int over, int draw)
{
    int first = amui.state->title[0] != '\0' ? HASHES_CHAT : HASHES_MINE;

    return w == 0 ? hashes_strip_at(c, _mwidth(amui.tags), first, x, y)
                  : hashes_strip(c, x, y, w, first,
                                 amui.find    ? HASHES_CHAT
                                 : amui.posts ? HASHES_POSTS
                                              : HASHES_MINE,
                                 over, draw);
}

/* The tags of Saved Messages stand over what is found there, and where to
   look over what is found for a hashtag. */
static void amui_tags(void)
{
    amui_paint paint;
    dv_canvas c;
    char tag[4];
    int h = 0;
    int w;

    if (amui.font != 0 && _mwidth(amui.list) > 0) {
        amui_canvas(&c, &paint, 0);
        w = _mwidth(amui.list);
        amui.hashes = hashes_word(amui_words(), tag, sizeof(tag));
        if (amui.hashes) {
            h = amui_hashes(&c, 0, 0, w, -1, 0);
        } else if (amui.find && tags_count() > 0 &&
                   tg_gui_session_current_peer_index() ==
                       TG_GUI_SAVED_PEER_INDEX) {
            h = tags_strip(&c, 0, 0, w, -1, 0);
        }
    }
    if (h != amui.tags_h) {
        if (amui.tags_h != 0) {
            amui_show_me(amui.tags, 0);
        }
        amui.tags_h = h;
        if (h != 0) { /* MUI asks how high again */
            amui_show_me(amui.tags, 1);
        }
    }
    if (h != 0) {
        amui_redraw(amui.tags);
    }
}

/* The card that waits for the chat it goes to. */
static struct {
    char phone[33]; /* "" = none does */
    char first[TG_GUI_INPUT_NAME_MAX + 1];
    char last[TG_GUI_INPUT_NAME_MAX + 1];
} amui_card;

/* The strip over the list goes: nothing is looked for there any more. */
static void amui_pick_off(void)
{
    amui.forward_many = 0;
    amui.forward_hits = 0;
    amui.forward_id = 0UL;
    amui.ask_there[0] = '\0';
    amui_card.phone[0] = '\0';
    amui.find = 0;
    amui.find_from[0] = '\0';
    amui.adding = 0UL;
    amui_show_me(amui.pick, 0);
    tags_choose(0);
    amui_tags();
}

static amui_view *amui_data(Object *obj);
static void amui_later(ULONG method, LONG value);

static amui_text_field *amui_field_of(Object *obj)
{
    return obj == amui.caption.obj ? &amui.caption : &amui.text;
}

/* Out of sight while its text is a caption, as if it had moved there. */
static const char *amui_field_text(Object *obj)
{
    return obj == amui.input && amui.box != 0 ? "" : amui.state->input;
}

static int amui_pad(const amui_text_field *f)
{
    return f->obj == amui.caption.obj ? DV_SEND_PAD : 3;
}

/* The text's lines at the width the field has now. */
static void amui_cut(dv_canvas *c, Object *obj)
{
    amui_text_field *f = amui_field_of(obj);

    (void)dv_compose_layout(c, &f->cut, amui_field_text(obj),
                            _mwidth(obj) - 2 * amui_pad(f));
}

static int amui_line_h(void)
{
    return amui.font != 0 ? amui.font->tf_YSize + 2 : 18;
}

static int amui_compose_h(int lines)
{
    return DV_COMPOSE_H + (lines - 1) * amui_line_h();
}

/* The composer's text or caret changed: it is cut again, the caret in view,
   and the strip as high as it needs. */
#define AMUI_SEARCH_BEATS 2 /* the last key was half a second ago */

/* The list of people with `count` of them. */
static void amui_people_count(int count)
{
    amui.people.count = count;
    amui_redraw(amui.chat);
}

/* What a bot found goes away; `gone` = and may be looked for again. */
static void amui_finds_off(int gone)
{
    if (gone) {
        amui.finds_for[0] = '\0';
        amui.finds_say[0] = '\0';
        amui.finds_beats = 0;
        amui.finds_smile = 0;
    }
    if (amui.finds.count > 0 || amui.finds.button[0] != '\0') {
        amui.finds.count = 0;
        amui.finds.button[0] = '\0';
        amui_redraw(amui.chat);
    }
}

/* How long the name of a bot is that the text begins with, "@bot ...", the
   space after it there. 0 = it is some other text. */
static int amui_finds_name(const char *text)
{
    int n = 1;

    while (text[0] == '@' && ((text[n] >= '0' && text[n] <= '9') ||
                              (text[n] >= 'A' && text[n] <= 'Z') ||
                              (text[n] >= 'a' && text[n] <= 'z') ||
                              text[n] == '_')) {
        ++n;
    }
    return n > 3 && n <= 33 && text[n] == ' ' ? n - 1 : 0;
}

/* Whether the message being written is for a bot that finds things: it is
   asked when no key has come for a while, never twice for the same. */
static void amui_finds_look(void)
{
    const tg_gui_state *s = amui.state;
    unsigned long index;
    int n;

    if (amui.box != 0) { /* a caption */
        return;
    }
    n = s->edit_to_id == 0UL && strlen(s->input) < sizeof(amui.finds_for)
            ? amui_finds_name(s->input)
            : 0;
    if (n == 0 && s->edit_to_id == 0UL && strlen(s->input) == 2U &&
        habits_suggest() &&
        tg_gui_emoji_pair_at(s->input, 2UL, 0UL, &index) &&
        (index < TG_GUI_CYR_BASE || index >= TG_GUI_MORE_BASE)) {
        if (strcmp(s->input, amui.finds_for) != 0) {
            amui_finds_off(1);
            strcpy(amui.finds_for, s->input);
            amui.finds_smile = 1;
            amui.finds_beats = AMUI_SEARCH_BEATS;
            amui.finds_more = 0;
        }
        return;
    }
    if (n == 0) {
        amui_finds_off(1);
        return;
    }
    if (strcmp(s->input, amui.finds_for) == 0) {
        return;
    }
    if (strncmp(s->input, amui.finds_for, (size_t)n + 2U) != 0) {
        amui_finds_off(1); /* another bot */
    }
    strcpy(amui.finds_for, s->input);
    amui.finds_beats = AMUI_SEARCH_BEATS;
    amui.finds_more = 0;
}

/* Whether the open chat is one for the quick replies: a person's. */
static int amui_replies_here(void)
{
    unsigned long peer = tg_gui_session_current_peer_index();

    return peer != 0UL && peer != TG_GUI_SAVED_PEER_INDEX &&
           tg_gui_session_premium() && tg_gui_session_chat_kind(peer) == 0 &&
           strcmp(amui.state->subtitle, TG_STR(MSG_G_SEEN_BOT)) != 0;
}

/* Whether the caret is after an "@..." of a message being written: the list
   of the people it may mean is asked for, or goes. Not twice for the same,
   so it stays away once ESC has closed it. */
static void amui_people_look(void)
{
    const tg_gui_state *s = amui.state;
    char prefix[TG_GUI_MENTION_LEN];
    int start = -1;
    int n = -1;

    amui_finds_look();
    if (amui.box == 0 && !s->in_sel_active) {
        n = tg_gui_mention_token(s->input, s->input_caret, &start);
    }
    if (n < 0 && s->input[0] == '/' && s->input_caret > 0 &&
        s->edit_to_id == 0UL && amui.box == 0 &&
        (strcmp(s->subtitle, TG_STR(MSG_G_SEEN_BOT)) == 0 ||
         amui_replies_here()) &&
        (int)strcspn(s->input, " \n") >= s->input_caret) {
        start = 0; /* a command for the bot of this chat */
        n = s->input_caret - 1;
    }
    if (n < 0 && amui.box == 0 && !s->in_sel_active) {
        n = hashes_typed(s->input, s->input_caret, &start);
    }
    if (n < 0 && amui.people.count > 0 && amui.people.plain &&
        amui.bot_list != 0UL && amui.bot_list == amui.about.peer &&
        amui.bot_len == (unsigned long)strlen(s->input)) {
        return; /* asked for by its button: until something is typed */
    }
    amui.bot_list = 0UL;
    if (n < 0 && amui.box == 0 && !s->in_sel_active && !amui.emoji_on) {
        n = dv_people_smile(s->input, s->input_caret, &start);
    }
    if (n < 0 || n >= (int)sizeof(prefix)) {
        amui.people_at = -1;
        if (amui.people.count > 0) {
            amui_people_count(0);
        }
        return;
    }
    memcpy(prefix, s->input + start + 1, (size_t)n);
    prefix[n] = '\0';
    if (start == amui.people_at && strcmp(prefix, amui.people_for) == 0 &&
        amui.people.plain ==
            (s->input[start] == '/' || s->input[start] == '#')) {
        return;
    }
    amui.people_at = start;
    strcpy(amui.people_for, prefix);
    amui_later(AMUIM_People, -1);
}

static void amui_go_icon(void);
static const dv_jump *amui_jump_buttons(const amui_view *v, int h);
static int amui_film_find(unsigned long id);
static int amui_film_is_bad(unsigned long id);
static void amui_film_hold(int k);
static void amui_films_beat(void);
static void amui_beat(void);
static int amui_moves_may(void);
static int amui_total(const amui_view *v, int h);
static int amui_top(const amui_view *v, int h);
static void amui_spot_known(dv_canvas *c, int own, unsigned long id_hi,
                            unsigned long id_lo, int x, int y, int w, int h,
                            long ink);
static void amui_reel_start(void);
static void amui_cine_reel(void);
static void amui_page_film(unsigned long id);
static void amui_record_send(void);
static void amui_upload_show(int on);

static void amui_composed(void)
{
    Object *obj = amui.box != 0 ? amui.caption.obj : amui.input;
    amui_text_field *f = amui_field_of(obj);
    amui_view *v = amui_data(obj);
    amui_paint paint;
    dv_canvas c;

    amui.blink = 0;
    amui_go_icon();
    if (amui.box == 0 &&
        carry_typed(amui.state->edit_to_id != 0UL ? 0
                                                  : amui.state->input)) {
        amui_bar();
    }
    if (amui.state->input[0] == '\0' && amui.box == 0) {
        tg_gui_session_mentions_forget(); /* nor who was named in it */
    } else if (amui.state->input[0] != '\0') {
        (void)tg_gui_session_effects(); /* there when its menu comes */
    }
    amui_people_look();
    if (amui.font == 0 || !v->shown) {
        return;
    }
    amui_canvas(&c, &paint, 0);
    amui_cut(&c, obj);
    if (f->cut.count > AMUI_LINES) {
        int at = dv_compose_line(&f->cut,
                                 (unsigned long)amui.state->input_caret) *
                 amui_line_h();
        int most = (AMUI_LINES - 1) * amui_line_h();

        v->scroll = v->scroll > at          ? at
                    : v->scroll + most < at ? at - most
                                            : v->scroll;
    } else {
        v->scroll = 0;
    }
    if ((f->cut.count > AMUI_LINES ? AMUI_LINES : f->cut.count) !=
        f->lines) {
        amui_later(AMUIM_Lines, 0);
    }
    amui_redraw(obj);
}

/* The composer has another text: the chat's draft, a message to change. */
static void amui_input_new(void)
{
    tg_gui_state *s = amui.state;

    s->input_caret = (int)strlen(s->input);
    s->in_sel_active = 0;
    s->emoticon_undo_at = -1;
    amui.typed = 0;
    compose_forget(&amui.undo);
    abroad_forget();
    amui_composed();
}

/* A message is not being changed any more: the composer has its own text
   back. Before another chat opens, so that it stays there as its draft. */
static void amui_edit_end(void)
{
    if (amui.editing) {
        amui.editing = 0;
        amui.state->edit_to_id = 0UL;
        tg_gui_window_copy(amui.state->input, sizeof(amui.state->input),
                           amui.draft);
        amui_input_new();
    }
}

/* No answer and no change any more. */
static void amui_compose_end(void)
{
    tg_gui_frontend_compose_cancel(amui.state);
    amui_edit_end();
    amui_bar();
}

/* Number k of those one may write as. */
static void amui_sender(dv_menu_item *item, int k)
{
    column_plain(item->text, sizeof(item->text),
                 tg_gui_session_sender(k, &item->id_hi, &item->id_lo));
    item->id = k;
    item->icon = -1;
    item->face = 1;
    item->on = k == tg_gui_session_sender_now();
    item->color = tg_gui_driver_color_for(item->text);
    tg_gui_driver_initials(item->initials, sizeof(item->initials),
                           item->text);
}

/* The button of the bot one writes to, or none. In a group, as whom one
   writes there when there is a choice. */
static void amui_bot(void)
{
    static char url[512];
    char text[sizeof(amui.bot_text)];
    int does = amui.state->bot_menu
                   ? tg_gui_session_bot_button(amui.about.peer, text,
                                               sizeof(text), url, sizeof(url))
                   : 0;

    if (does == 0) {
        text[0] = '\0';
    }
    if (does == 0 && amui.about.senders > 1 &&
        tg_gui_session_sender_now() >= 0) {
        does = AMUI_BOT_SENDER;
        amui_sender(&amui.sender, tg_gui_session_sender_now());
        sprintf(text, "%.47s", amui.sender.text);
    }
    if (does == amui.bot_does && strcmp(text, amui.bot_text) == 0) {
        return;
    }
    if (amui.bot_does != 0) {
        amui_show_me(amui.bot, 0); /* its width is asked again */
    }
    amui.bot_does = does;
    strcpy(amui.bot_text, text);
    if (does != 0) {
        amui_show_me(amui.bot, 1);
    }
}

/* The composer, or in a chat where one does not write the button for what
   there is to do there. */
static void amui_wide(void)
{
    const column *c = &amui.about;
    int bits = amui.state->channel;
    int does = amui.state->title[0] == '\0' ? AMUI_WIDE_EMPTY
               : (bits & TG_GUI_CHANNEL_LEFT) != 0 ? AMUI_WIDE_JOIN
               : (bits & TG_GUI_CHANNEL_BROADCAST) != 0 &&
                       (bits & TG_GUI_CHANNEL_STAFF) == 0
                   ? AMUI_WIDE_MUTE
               : c->peer != 0UL && c->has_page > 0 && c->page.blocked
                   ? AMUI_WIDE_UNBLOCK
               : amui.state->bot_start && amui.state->input[0] == '\0'
                   ? AMUI_WIDE_START
                   : AMUI_WIDE_NONE;

    if (does != amui.wide_does) {
        int was = amui.wide_does;
        int bar = does != AMUI_WIDE_NONE && does != AMUI_WIDE_EMPTY;

        amui.wide_does = does;
        if (was == AMUI_WIDE_NONE) {
            amui_show_me(amui.compose, 0);
        }
        if (bar != (was != AMUI_WIDE_NONE && was != AMUI_WIDE_EMPTY)) {
            amui_show_me(amui.wide, bar);
        }
        amui_redraw(amui.wide);
        if (does == AMUI_WIDE_NONE) {
            amui_show_me(amui.compose, 1);
        }
    }
}

static const char *amui_wide_text(void)
{
    static char text[TG_GUI_NAME_MAX];
    const column *c = &amui.about;
    int muted = c->has_mute ? c->muted
                            : amui.state->open_chat_valid &&
                                  amui.state->open_chat.muted;

    column_plain(text, sizeof(text),
                 amui.wide_does == AMUI_WIDE_JOIN      ? TG_STR(MSG_G_JOIN)
                 : amui.wide_does == AMUI_WIDE_UNBLOCK ? TG_STR(MSG_G_UNBLOCK)
                 : amui.wide_does == AMUI_WIDE_START   ? AMUI_TEXT_START
                 : muted                               ? TG_STR(MSG_G_UNMUTE)
                                                       : TG_STR(MSG_G_MUTE));
    return text;
}

static void amui_changed(void)
{
    amui.state->channel = amui.state->title[0] != '\0'
                              ? tg_gui_session_open_channel()
                              : 0;
    amui_history_changed();
    amui_bar();
    amui_pin();
    amui_wide();
    amui_bot();
    amui_redraw_all();
}

static void amui_older(int pages)
{
    amui_view *v = amui_data(amui.chat);

    if (amui.busy || amui.older_done || !tg_gui_session_is_open()) {
        return;
    }
    amui.busy = 1;
    while (pages-- > 0 &&
           v->scroll + 2 * amui_view_height(amui.chat) > amui.history.total) {
        int got = tg_gui_session_load_older(stdout, 0);

        if (got <= 0) {
            amui.older_done = 1; /* or no answer: until the next opening */
            amui_history_changed(); /* a card may stand over it */
            break;
        }
        amui_history_changed();
    }
    amui.busy = 0;
    amui_redraw(amui.chat);
}

static void amui_scroll_keep(amui_view *v, int h);

/* The line over the first message that was not read, when it is here. */
static void amui_unread_find(void)
{
    const tg_gui_state *s = amui.state;
    int left = amui.unread;
    int i;

    amui.history.unread = 0UL;
    amui.history.dated = 0;
    for (i = s->message_count - 1; i >= 0 && left > 0; --i) {
        if (s->messages[i].id != 0UL &&
            !s->messages[i].is_own && --left == 0) {
            amui.history.unread = s->messages[i].id;
        }
    }
}

/* The same, after the older messages it may be among; with too many of them
   the chat is shown from its end. */
static void amui_unread_reach(void)
{
    int pages = AMUI_UNREAD_PAGES;

    amui_unread_find();
    if (amui.unread <= AMUI_UNREAD_MAX && !amui.busy &&
        tg_gui_session_is_open()) {
        amui.busy = 1;
        while (amui.unread > 0 && amui.history.unread == 0UL &&
               pages-- > 0 && tg_gui_session_load_older(stdout, 0) > 0) {
            amui_unread_find();
        }
        amui.busy = 0;
    }
    amui.unread = 0;
}

/* The chat begins there, not at its end. */
static void amui_unread_show(void)
{
    amui_view *v = amui_data(amui.chat);
    int h = amui_view_height(amui.chat);
    int i;

    for (i = 0; i < amui.history.count; i += amui.history.box[i].parts) {
        const dv_box *b = &amui.history.box[i];

        if (b->bar_h != 0) {
            v->scroll = amui.history.total - h - (b->y + b->day_h - b->bar_h);
            amui_scroll_keep(v, h);
            amui_redraw(amui.chat);
            return;
        }
    }
}

/* What the chat that has just been opened shows, and its older messages
   until they fill the view. */
static void amui_opened(void)
{
    tg_gui_session_reply_there(0);
    amui_stats_end();
    tg_gui_pick_end(amui.state);
    amui_status("");
    amui.editing = 0;
    amui.state->edit_to_id = 0UL;
    amui.emoji_on = 0;
    amui.react_id = 0UL;
    amui.icon_topic = 0UL;
    amui.tray.only = 0;
    amui_input_new(); /* the chat's draft, as the session gave it */
    if (amui.forward_id != 0UL || amui.find || amui.adding != 0UL) {
        amui_pick_off(); /* its chat is not the open one any more */
    }
    if (amui.about.peer != tg_gui_session_current_peer_index()) {
        column_forget(&amui.about, tg_gui_session_current_peer_index());
        amui_data(amui.info)->scroll = 0;
        if (amui.side_alone) {
            amui_side(0); /* it hides the chat asked for */
        }
    } else if (amui.about.status[0] != '\0' &&
               amui.state->subtitle[0] == '\0') {
        tg_gui_window_copy(amui.state->subtitle,
                           sizeof(amui.state->subtitle), amui.about.status);
    }
    amui.read_beats = 1;
    amui.fresh = 2;
    amui.history.sel_id = 0UL;
    amui_data(amui.chat)->scroll = 0;
    amui.newest = 0UL;
    amui.older_done = 0;
    amui_unread_reach();
    amui.seen_id = amui.history.unread != 0UL ? amui.history.unread - 1UL
                                              : 0UL;
    if (walls_chat()) {
        dv_backdrop_free(&amui.history.backdrop);
    }
    amui_changed();
    amui_older(AMUI_TOPUP);
    amui_unread_show();
    tg_gui_session_persist_unread();
    amui_activate(amui.input);
}

/* The last page of the chats seen this run: one opened again stands there
   at once, while Telegram is asked how it is now. */
#define AMUI_KEPT_CHATS 16
#define AMUI_KEPT_ROWS 30

static struct {
    unsigned long index;
    unsigned long used;
    int count;
    tg_gui_message *row;
    unsigned long pinned_id; /* what stands round them */
    int pinned_index;
    int pinned_count;
    char pinned[TG_GUI_TEXT_MAX];
    char members[TG_GUI_TEXT_MAX];
} amui_kept[AMUI_KEPT_CHATS];
static unsigned long amui_kept_clock;

static void amui_keep_chat(void)
{
    const tg_gui_state *s = amui.state;
    unsigned long index = tg_gui_session_current_peer_index();
    int n = s->message_count < AMUI_KEPT_ROWS ? s->message_count
                                              : AMUI_KEPT_ROWS;
    int at = 0;
    int k;

    if (index == 0UL || n == 0 || s->forum_open || s->newest_dropped) {
        return; /* a topic, or not the end of the chat */
    }
    for (k = 0; k < AMUI_KEPT_CHATS; ++k) {
        if (amui_kept[k].index == index) {
            at = k;
            break;
        }
        at = amui_kept[k].used < amui_kept[at].used ? k : at;
    }
    if (amui_kept[at].row == 0) {
        amui_kept[at].row = (tg_gui_message *)malloc(
            AMUI_KEPT_ROWS * sizeof(tg_gui_message));
        if (amui_kept[at].row == 0) {
            return;
        }
    }
    amui_kept[at].index = index;
    amui_kept[at].used = ++amui_kept_clock;
    amui_kept[at].count = n;
    amui_kept[at].pinned_id = s->pinned_id;
    amui_kept[at].pinned_index = s->pinned_index;
    amui_kept[at].pinned_count = s->pinned_count;
    strcpy(amui_kept[at].pinned, s->pinned_text);
    amui_kept[at].members[0] = '\0';
    if (amui.about.has_page > 0 && amui.about.peer == index &&
        amui.about.page.kind != TG_GUI_PAGE_PERSON) {
        tg_gui_window_copy(amui_kept[at].members,
                           sizeof(amui_kept[at].members), amui.about.status);
    }
    memcpy(amui_kept[at].row, &s->messages[s->message_count - n],
           (size_t)n * sizeof(tg_gui_message));
}

static int amui_kept_find(unsigned long index)
{
    int k;

    for (k = 0; k < AMUI_KEPT_CHATS; ++k) {
        if (amui_kept[k].count > 0 && amui_kept[k].index == index) {
            return k;
        }
    }
    return -1;
}

/* The chat's pinned message and its members, as they were, until they are
   asked for. */
static void amui_kept_round(int k)
{
    tg_gui_state *s = amui.state;

    if (k >= 0 && s->pinned_id == 0UL) {
        s->pinned_id = amui_kept[k].pinned_id;
        s->pinned_index = amui_kept[k].pinned_index;
        s->pinned_count = amui_kept[k].pinned_count;
        strcpy(s->pinned_text, amui_kept[k].pinned);
    }
    if (k >= 0 && s->subtitle[0] == '\0') {
        tg_gui_window_copy(s->subtitle, sizeof(s->subtitle),
                           amui_kept[k].members);
    }
}

/* The chat as it was, while Telegram is asked. */
static void amui_kept_show(int k)
{
    tg_gui_state *s = amui.state;

    s->message_count = 0;
    if (k >= 0) {
        memcpy(s->messages, amui_kept[k].row,
               (size_t)amui_kept[k].count * sizeof(tg_gui_message));
        s->message_count = amui_kept[k].count;
    }
    s->pinned_id = 0UL; /* those of the chat before */
    s->pinned_text[0] = '\0';
    s->pinned_index = 0;
    s->pinned_count = 0;
    s->subtitle[0] = '\0';
    amui_kept_round(k);
}

/* And after its answer: a page does not bring the reactions of a photo or
   a sticker, so they stay as they were until they are asked for. */
static void amui_kept_reactions(int k)
{
    tg_gui_state *s = amui.state;
    int m;
    int n;

    for (m = 0; k >= 0 && m < s->message_count; ++m) {
        for (n = 0; s->messages[m].reactions_unknown &&
                    n < amui_kept[k].count; ++n) {
            if (amui_kept[k].row[n].id == s->messages[m].id) {
                s->messages[m].reactions = amui_kept[k].row[n].reactions;
                break;
            }
        }
    }
}

/* Another account, or none: nothing of this one stays. */
static void amui_kept_forget(void)
{
    int k;

    for (k = 0; k < AMUI_KEPT_CHATS; ++k) {
        free(amui_kept[k].row);
    }
    memset(amui_kept, 0, sizeof(amui_kept));
}

static void amui_open_row(int row)
{
    tg_gui_state *s = amui.state;
    int kept;

    amui_edit_end();
    amui_keep_chat();
    kept = amui.want_topic != 0UL ? -1 : amui_kept_find(s->chats[row].index);
    s->selected_chat = row;
    s->nav_chat = -1;
    s->selected_msg = -1;
    s->transcript_scroll = 0;
    amui.unread = s->chats[row].unread;
    s->chats[row].unread = 0;
    s->chats[row].flash = 0;
    tg_gui_window_apply_selection(s);
    if (tg_gui_session_is_open()) {
        amui_kept_show(kept);
        s->msg_gen++;
        amui_data(amui.chat)->scroll = 0;
        amui.history.unread = 0UL;
        amui_pin();
        amui_history_changed();
        amui_redraw_all();
        amui.busy = 1;
        if (amui.want_topic != 0UL) {
            tg_gui_session_topic_want(amui.want_topic);
        }
        (void)tg_gui_session_open_chat(s->chats[row].index, stdout);
        amui.busy = 0;
        amui_kept_reactions(kept);
        amui_kept_round(kept);
    }
    amui_opened();
}

/* The search box emptied and the chats back in the list. */
static void amui_search_end(void)
{
    tg_gui_state *s = amui.state;

    amui.calls = 0;
    amui.lately = 0;
    dv_list_often(0);
    amui.posts = 0;
    amui.found = 0;
    amui.found_kind = 0;
    tg_gui_session_search_kind(0);
    amui.search_beats = 0;
    s->in_filter = 0;
    s->in_search = 0;
    s->msg_search_active = 0;
    s->search_active = 0;
    s->search_query[0] = '\0';
    s->search_caret = 0;
    SetAttrs(amui.search, MUIA_NoNotify, TRUE, MUIA_Textinput_Contents,
             (ULONG) "", TAG_DONE);
    if (amui.hashes) {
        amui_tags();
    }
}

/* The chat with that number in the list of chats known, whichever folder
   is on show. */
static void amui_open_index(unsigned long want)
{
    tg_gui_state *s = amui.state;
    int all;
    int k;

    amui_search_end();
    tg_gui_session_topics_leave();
    (void)tg_gui_session_unhide_chat(want, stdout);
    tg_gui_session_refresh_chats();
    for (all = 0; all < 2; ++all) {
        for (k = 0; k < s->chat_count; ++k) {
            if (s->chats[k].index == want) {
                if (all) {
                    tg_gui_session_show_all_chats_done(1);
                }
                amui_open_row(k);
                return;
            }
        }
        if (!all && !tg_gui_session_show_all_chats()) {
            break;
        }
        if (all) {
            tg_gui_session_show_all_chats_done(0);
        }
    }
    amui_redraw_all();
}

/* A row of the list for result k of the search for people and chats. */
static void amui_result_row(tg_gui_chat *row, int k, int people)
{
    tg_gui_chat_set_search_result(row, tg_gui_session_search_name(k), k);
    (void)tg_gui_session_search_peer(k, &row->avatar_hi, &row->avatar_lo);
    row->contact_row = people;
    if (!people && tg_gui_session_search_username(k)[0] != '\0') {
        /* what was looked for may be only there */
        row->preview[0] = '@';
        tg_gui_window_copy(row->preview + 1, sizeof(row->preview) - 1UL,
                           tg_gui_session_search_username(k));
    }
}

/* The people or chats Telegram found, in the list's place. */
static void amui_results(int people)
{
    tg_gui_state *s = amui.state;
    int n = tg_gui_session_search_count();
    int k;

    n = n > TG_GUI_MAX_CHATS ? TG_GUI_MAX_CHATS : n;
    for (k = 0; k < n; ++k) {
        amui_result_row(&s->chats[k], k, people);
    }
    amui.found = 0;
    dv_list_heads(0, 0);
    s->chat_count = n;
    s->selected_chat = -1;
    s->in_filter = 0;
    s->in_search = 1;
    s->search_active = 1;
    amui_data(amui.list)->scroll = 0;
}

static int amui_name_has(const char *name, const char *words)
{
    unsigned long n = (unsigned long)strlen(words);

    for (; *name != '\0'; ++name) {
        unsigned long k;

        for (k = 0UL; k < n; ++k) {
            unsigned char a = (unsigned char)name[k];
            unsigned char b = (unsigned char)words[k];

            if (ToLower(a) != ToLower(b)) {
                break;
            }
        }
        if (k == n) {
            return 1;
        }
    }
    return 0;
}

/* The chats known whose names have the words in them; the last row asks
   Telegram, which is asked anyway once some letters are there. */
#define AMUI_SEARCH_LETTERS 3

static void amui_filter(int narrower)
{
    tg_gui_state *s = amui.state;
    int k;
    int kept = 0;

    s->in_search = 0;
    amui.lately = 0;
    dv_list_often(0);
    amui.found = 0;
    if (narrower) { /* what is listed has them all */
        s->chat_count = amui.found_mine;
    } else {
        tg_gui_session_show_filterable_chats();
    }
    for (k = 0; k < s->chat_count; ++k) {
        if (amui_name_has(s->chats[k].name, s->search_query)) {
            if (kept != k) {
                s->chats[kept] = s->chats[k];
            }
            ++kept;
        }
    }
    amui.calls = 0;
    amui.found_mine = kept;
    amui.search_beats = 0;
    if (strlen(s->search_query) >= AMUI_SEARCH_LETTERS) {
        amui.search_beats = AMUI_SEARCH_BEATS; /* it asks by itself */
    } else if (kept < TG_GUI_MAX_CHATS) {
        tg_gui_chat *row = &s->chats[kept++];

        memset(row, 0, sizeof(*row));
        tg_gui_window_copy(row->name, sizeof(row->name),
                           TG_STR(MSG_W_SEARCH_TELEGRAM));
        row->initials[0] = '>';
        row->avatar_color = 5;
    }
    s->chat_count = kept;
    s->selected_chat = -1;
    s->in_filter = 1;
    s->search_active = 1;
    amui_data(amui.list)->scroll = 0;
}

/* What a search lists: the chats known here, those Telegram knows, and the
   messages with the words in them, whichever chat they are in. */
#define AMUI_FOUND_MAX 48 /* of the first two */
#define AMUI_FOUND_FEW 3  /* chats Telegram knows, unless all are wanted */

static tg_gui_chat amui_found_rows[AMUI_FOUND_MAX];

static const char *amui_found_word(int kind)
{
    return kind == 1   ? TG_STR(MSG_X_PRIVATE_CHATS)
           : kind == 2 ? TG_STR(MSG_M_KIND_GROUPS)
           : kind == 3 ? TG_STR(MSG_M_KIND_CHANNELS)
                       : TG_STR(MSG_G_ALL_CHATS);
}

/* The messages found are the list, as the session leaves it: the chats go
   over them. */
static void amui_found_list(void)
{
    static dv_list_head heads[2];
    tg_gui_state *s = amui.state;
    int head = amui.found_mine + amui.found_chats;
    int rows = s->chat_count;
    int more = rows > 0 &&
               s->chats[rows - 1].index == TG_GUI_MORE_HITS_INDEX;
    int k;

    if (rows + head > TG_GUI_MAX_CHATS) {
        if (more) { /* no room for others: nor for the way to them */
            --rows;
        }
        rows = rows + head > TG_GUI_MAX_CHATS ? TG_GUI_MAX_CHATS - head
                                              : rows;
    }
    memmove(&s->chats[head], &s->chats[0],
            (size_t)rows * sizeof(s->chats[0]));
    memcpy(&s->chats[0], amui_found_rows,
           (size_t)head * sizeof(s->chats[0]));
    for (k = head; k < head + rows; ++k) {
        unsigned long id;

        if (s->chats[k].index != TG_GUI_MORE_HITS_INDEX) {
            if (tg_gui_session_search_global_peer(
                    s->chats[k].index, &s->chats[k].avatar_hi,
                    &s->chats[k].avatar_lo, &id) == 2) {
                s->chats[k].initials[0] = DV_LIST_SAVED;
            }
        }
    }
    s->chat_count = head + rows;
    heads[1].more = amui.calls || amui.posts || amui.forward_id != 0UL
                        ? 0
                        : amui_found_word(amui.found_kind);
    heads[0].row = amui.found_mine;
    heads[0].text = AMUI_TEXT_FOUND_CHATS;
    heads[0].more = amui.found_all <= AMUI_FOUND_FEW || rows == 0 ? 0
                    : amui.found_chats < amui.found_all ? AMUI_TEXT_FOUND_MORE
                                                        : AMUI_TEXT_FOUND_LESS;
    heads[1].row = head;
    heads[1].text = amui.calls   ? TG_STR(MSG_W_MENU_CALLS)
                    : amui.posts ? TG_STR(MSG_X_PUBLIC_POSTS)
                               : AMUI_TEXT_FOUND_WORDS;
    dv_list_heads(amui.found_chats > 0 ? heads : heads + 1,
                  amui.found_chats > 0 ? 2 : 1);
    s->in_filter = 0;
    s->in_search = 1;
    s->search_active = 1;
    amui.found = 1;
}

/* The messages alone again, as the session wants them. */
static void amui_found_strip(void)
{
    tg_gui_state *s = amui.state;
    int head = amui.found_mine + amui.found_chats;

    memmove(&s->chats[0], &s->chats[head],
            (size_t)(s->chat_count - head) * sizeof(s->chats[0]));
    s->chat_count -= head;
}

static void amui_list_back(void);
static char amui_mailed[64]; /* where the last code was sent */
static void amui_form_open(int what);

static void amui_chat_item(int id, int icon, const char *text);
static void amui_popup_close(void);
static void amui_popup_show(void);

/* In which chats the messages are looked for. */
static void amui_found_kinds(void)
{
    static const int icons[4] = {DV_ICON_CHATS, DV_ICON_PERSON,
                                 DV_ICON_PEOPLE, DV_ICON_CHANNEL};
    int k;

    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; k < 4; ++k) {
        amui_chat_item(AMUI_FOUND_KIND + k,
                       k == amui.found_kind ? DV_ICON_CHECK : icons[k],
                       amui_found_word(k));
    }
    amui.popup_what = AMUI_POPUP_KIND;
    amui.popup_left = 1;
    amui_popup_show();
}

/* The messages again, in these chats alone. */
static void amui_found_look(int kind)
{
    tg_gui_state *s = amui.state;
    int asked;

    if (!amui.found || amui.calls || amui.posts ||
        kind == amui.found_kind || !tg_gui_session_is_open()) {
        return;
    }
    amui.found_kind = kind;
    amui_status(TG_STR(MSG_ST_SEARCHING_TELEGRAM));
    amui.busy = 1;
    s->chat_count = 0;
    s->selected_chat = -1;
    tg_gui_session_search_kind(kind);
    asked = tg_gui_session_search_global(s->search_query, stdout) >= 0;
    amui.busy = 0;
    amui_found_list();
    amui_data(amui.list)->scroll = 0;
    amui_status(!asked ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM) : "");
    amui_redraw_all();
}

/* All the chats Telegram knows, or the first few; or, of the messages,
   whose. */
static void amui_found_more(int head)
{
    int was = amui.found_chats;

    if (amui.lately) { /* "Clear" */
        recent_clear();
        amui_list_back();
        return;
    }
    if (!amui.found) {
        if (amui.state->in_search && amui.state->chat_count > 0 &&
            amui.state->chats[0].contact_row) { /* the contacts' one */
            amui_form_open(AMUI_FORM_NUMBER);
        }
        return;
    }
    if (head > 0 || was == 0) {
        amui_found_kinds();
        return;
    }
    amui_found_strip();
    amui.found_chats =
        was < amui.found_all ? amui.found_all : AMUI_FOUND_FEW;
    amui_found_list();
    if (amui.state->selected_chat >= 0) {
        amui.state->selected_chat += amui.found_chats - was;
    }
    amui_redraw(amui.list);
}

static void amui_search_telegram(void)
{
    static char tag[TG_GUI_SEARCH_MAX + 1];
    tg_gui_state *s = amui.state;
    int hash = hashes_word(s->search_query, tag, sizeof(tag));
    int asked;
    int n;
    int k;

    amui.search_beats = 0;
    amui.posts = amui.posts && tag[0] != '\0' && amui.forward_id == 0UL;
    if (s->search_query[0] == '\0' || !s->in_filter ||
        !tg_gui_session_is_open()) {
        return;
    }
    amui.found_mine = amui.found_mine > AMUI_FOUND_MAX - 12
                          ? AMUI_FOUND_MAX - 12
                          : amui.found_mine;
    memcpy(amui_found_rows, s->chats,
           (size_t)amui.found_mine * sizeof(s->chats[0]));
    amui_status(TG_STR(MSG_ST_SEARCHING_TELEGRAM));
    amui.busy = 1;
    /* no chat has a hashtag for a name */
    n = hash ? 0 : tg_gui_session_search_public(s->search_query, stdout);
    asked = !hash && n >= 0;
    amui.found_chats = 0;
    for (k = 0; k < n && amui.found_mine + amui.found_chats < AMUI_FOUND_MAX;
         ++k) {
        tg_gui_chat *row =
            &amui_found_rows[amui.found_mine + amui.found_chats];
        int i;

        amui_result_row(row, k, 0);
        for (i = 0; i < amui.found_mine &&
                    (amui_found_rows[i].peer_id_lo != row->avatar_lo ||
                     amui_found_rows[i].peer_id_hi != row->avatar_hi);
             ++i) {
            ;
        }
        amui.found_chats += i == amui.found_mine;
    }
    s->chat_count = 0;
    if (amui.found_chats > 0) { /* on show while the messages come */
        n = amui.found_chats;
        amui.found_all = n;
        amui.found_chats = n > AMUI_FOUND_FEW ? AMUI_FOUND_FEW : n;
        s->selected_chat = -1;
        amui_found_list();
        amui_redraw(amui.list);
        amui.found_chats = n;
        s->chat_count = 0;
    }
    if (amui.forward_id == 0UL) { /* else a chat is wanted */
        asked |= (amui.posts
                      ? tg_gui_session_search_posts(tag, stdout)
                      : tg_gui_session_search_global(s->search_query,
                                                     stdout)) >= 0;
    }
    amui.busy = 0;
    s->selected_chat = -1;
    amui.found_all = amui.found_chats;
    if (s->chat_count > 0 && amui.found_chats > AMUI_FOUND_FEW) {
        amui.found_chats = AMUI_FOUND_FEW;
    }
    amui_found_list();
    amui_status(!asked ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                : s->chat_count == 0 ? TG_STR(MSG_ST_NO_MATCH_TRY_A_NAME)
                                     : "");
    if (hash) {
        amui_tags();
    }
    amui_redraw_all();
}

static int amui_center(unsigned long id);

/* A message found in any chat: that chat, there; the list stays. */
static void amui_found_open(int row)
{
    tg_gui_state *s = amui.state;
    unsigned long hit = s->chats[row].index;
    unsigned long hi;
    unsigned long lo;
    unsigned long id = 0UL;
    int rc;

    if (hit == TG_GUI_MORE_HITS_INDEX) {
        amui_found_strip();
        amui.busy = 1;
        rc = tg_gui_session_search_global_more(stdout);
        amui.busy = 0;
        amui_found_list();
        if (rc < 0) {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        }
        amui_redraw_all();
        return;
    }
    (void)tg_gui_session_search_global_peer(hit, &hi, &lo, &id);
    amui_edit_end();
    amui_status(TG_STR(MSG_ST_LOADING_THE_MESSAGE));
    amui.busy = 1;
    rc = tg_gui_session_search_global_open(hit, stdout);
    amui.busy = 0;
    if (rc != -2) {
        amui_found_list();
        s->selected_chat = row;
    }
    amui.unread = 0;
    amui_opened();
    if (rc <= 0) {
        amui_toast(rc == 0 ? TG_STR(MSG_ST_THAT_MESSAGE_IS_NO_LONGER)
                           : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK));
    } else {
        (void)amui_center(id);
    }
}

/* The account's calls, in the place of the chats. */
static void amui_calls(void)
{
    tg_gui_state *s = amui.state;
    int n;

    if (!tg_gui_session_is_open()) {
        return;
    }
    amui_search_end();
    if (tg_gui_session_archive_view()) {
        tg_gui_session_set_archive_view(0);
    }
    amui_status(TG_STR(MSG_ST_SEARCHING_TELEGRAM));
    amui.busy = 1;
    s->chat_count = 0;
    n = tg_gui_session_search_calls(stdout);
    amui.busy = 0;
    if (n <= 0) {
        tg_gui_session_refresh_chats();
        amui_status(n < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                          : TG_STR(MSG_ST_NO_CALLS));
        amui_redraw_all();
        return;
    }
    amui.calls = 1;
    amui.found_mine = amui.found_chats = amui.found_all = 0;
    s->selected_chat = -1;
    amui_data(amui.list)->scroll = 0;
    amui_found_list();
    amui_status("");
    amui_redraw_all();
}

/* Which of the chats Telegram knows a row of the search is. */
static int amui_found_chat(int row)
{
    return amui.found && row >= amui.found_mine
               ? (int)amui.state->chats[row].index - 1
               : row;
}

static void amui_lists_page(int menu)
{
    amui.menu_open = menu;
    SetAttrs(amui.lists, MUIA_Group_ActivePage, menu, TAG_DONE);
}

static void amui_find_run(const char *words);

/* What the list has then: the people written to most in a row, and those
   chats under them. How many of the two. */
static int amui_lately(void)
{
    static dv_list_head head;
    tg_gui_state *s = amui.state;
    int count;

    tg_gui_session_show_filterable_chats();
    often_tell(s);
    count = recent_rows(s);
    head.row = 0;
    head.text = TG_STR(MSG_X_RECENT);
    head.more = count > 0 ? TG_STR(MSG_X_CLEAR) : 0;
    dv_list_heads(&head, 1);
    dv_list_often(often_strip());
    amui.found_mine = count;
    return count + often_strip()->count;
}

/* The row the list has over its chats. */
static dv_strip *amui_strip_now(void)
{
    return amui.lately ? often_strip() : &amui.told.strip;
}

/* The keyboard is in the search box, with nothing in it: the chats opened
   from a search before are the list, till it goes to the composer. */
static void amui_focus(void)
{
    tg_gui_state *s = amui.state;
    Object *active = 0;
    int asked;

    if (amui.busy || s->mode != TG_GUI_MODE_CHAT) {
        return;
    }
    GetAttr(MUIA_Window_ActiveObject, amui.window, (ULONG *)&active);
    if (amui.lately) {
        if (active == amui.input) {
            amui_list_back();
            return;
        }
        amui.busy = 1;
        asked = often_ask();
        amui.busy = 0;
        if (asked && s->search_query[0] == '\0') {
            (void)amui_lately();
            amui_redraw(amui.list);
        }
        return;
    }
    if (active != amui.search || s->search_query[0] != '\0' ||
        s->in_search || s->in_filter || amui.find || amui.calls ||
        amui.forward_id != 0UL || amui.adding != 0UL ||
        tg_gui_topics_listed(s)) {
        return;
    }
    if (recent_count() == 0) {
        amui.busy = 1;
        (void)often_ask();
        amui.busy = 0;
        if (often_known() == 0) {
            return;
        }
    }
    if (amui_lately() == 0) {
        dv_list_often(0);
        tg_gui_session_refresh_chats();
        return;
    }
    amui_lists_page(0);
    amui.lately = 1;
    amui.found = 1; /* chats known here, all of them */
    amui.found_chats = amui.found_all = 0;
    s->selected_chat = -1;
    s->in_search = 1;
    s->search_active = 1;
    amui_data(amui.list)->scroll = 0;
    amui_redraw(amui.list);
}

/* The search box: every letter narrows the chats known, ENTER opens the
   first one, or asks Telegram when there is none. */
static void amui_search(int go)
{
    tg_gui_state *s = amui.state;
    STRPTR typed = 0;
    const char *words;
    int narrower;

    GetAttr(MUIA_Textinput_Contents, amui.search, (ULONG *)&typed);
    words = typed != 0 ? (const char *)typed : "";
    if (amui.busy || s->mode != TG_GUI_MODE_CHAT) {
        return;
    }
    if (amui.find) {
        if (go) {
            amui_find_run(words);
        } else {
            amui_tags(); /* a hashtag, or not any more */
        }
        return;
    }
    if (go) {
        if (amui.lately) {
            return; /* nothing was looked for */
        }
        if ((s->in_filter || amui.found) && amui.found_mine > 0) {
            recent_add(s->chats[0].peer_id_hi, s->chats[0].peer_id_lo);
            amui_open_index(s->chats[0].index);
        } else if (!amui.found) {
            amui_search_telegram();
        }
        return;
    }
    if (strcmp(words, s->search_query) == 0) {
        return;
    }
    narrower = s->in_filter && !s->in_search && !amui.found &&
               s->search_query[0] != '\0' &&
               strncmp(words, s->search_query, strlen(s->search_query)) == 0;
    tg_gui_window_copy(s->search_query, sizeof(s->search_query), words);
    amui_tags();
    if (narrower) {
        amui_filter(1);
        amui_redraw(amui.list);
        return;
    }
    amui_lists_page(0);
    if (s->search_query[0] != '\0') {
        amui_filter(0);
        amui_folders();
        amui_redraw(amui.list);
        return; /* the open chat has nothing to do with it */
    }
    amui_search_end();
    tg_gui_session_refresh_chats();
    amui_redraw_all();
    amui_focus();
}

/* The letters typed one after the other are looked for together. */
static void amui_search_soon(int what)
{
    if (what == 0) {
        if (!amui.search_waits) {
            amui.search_waits = 1;
            DoMethod(amui.app, MUIM_Application_PushMethod, (ULONG)amui.chat,
                     2 | MUIV_PushMethod_Delay(40), AMUIM_Search, 2);
        }
        return;
    }
    if (amui.search_waits) {
        amui.search_waits = 0;
        amui_search(0);
    }
    if (what == 1) {
        amui_search(1);
    }
}

/* A forum's topics are in the list: one of them opened, or back to the
   chats with the first row. */
static void amui_open_topic(int row)
{
    tg_gui_state *s = amui.state;
    unsigned long id = s->chats[row].index;

    if (id == TG_GUI_TOPIC_BACK_INDEX) {
        tg_gui_session_topics_leave();
        amui_data(amui.list)->scroll = 0;
        amui_redraw_all();
        return;
    }
    amui_edit_end();
    s->selected_chat = row;
    s->nav_chat = -1;
    s->selected_msg = -1;
    s->chats[row].unread = 0;
    s->chats[row].flash = 0;
    s->message_count = 0;
    s->msg_gen++;
    amui_data(amui.chat)->scroll = 0;
    amui_redraw_all();
    if (tg_gui_session_is_open()) {
        amui.busy = 1;
        (void)tg_gui_session_topic_open(id, stdout);
        amui.busy = 0;
    }
    amui_opened();
}

/* The list as it was before a chat was looked for. */
static void amui_list_back(void)
{
    tg_gui_state *s = amui.state;
    unsigned long open = tg_gui_session_current_peer_index();
    int k;

    amui_search_end();
    tg_gui_session_refresh_chats();
    for (k = 0; k < s->chat_count; ++k) {
        if (s->chats[k].index == open) {
            s->selected_chat = k;
            break;
        }
    }
    amui_redraw_all();
}

static void amui_pick_end(void)
{
    amui_pick_off();
    amui_list_back();
}

/* A message in the middle of the view, lit for a moment. 0 = it is not
   among those here. */
static int amui_center(unsigned long id)
{
    const tg_gui_state *s = amui.state;
    int i;

    for (i = 0; i < s->message_count && i < amui.history.count; ++i) {
        if (s->messages[i].id == id) {
            const dv_box *b = &amui.history.box[i];

            amui_data(amui.chat)->scroll = amui.history.total - b->y - b->h -
                                           (amui_view_height(amui.chat) -
                                            b->h) / 2;
            amui.history.lit = id;
            amui.lit_beats = AMUI_LIT_BEATS;
            amui_redraw(amui.chat);
            return 1;
        }
    }
    return 0;
}

/* The open chat round one of its messages. */
static void amui_jump(unsigned long id)
{
    int rc;

    if (amui.side_alone) {
        amui_side(0);
    }
    if (amui_center(id)) {
        return;
    }
    amui_status(TG_STR(MSG_ST_LOADING_THE_MESSAGE));
    amui.busy = 1;
    rc = tg_gui_session_jump_to_message(id, stdout);
    amui.busy = 0;
    amui_status("");
    amui.older_done = 0;
    amui.newest = 0UL;
    amui_data(amui.chat)->scroll = 0;
    amui_changed();
    if (rc != 1 || !amui_center(id)) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
    amui_older(1);
}

/* Down to the newest message, read again when it is not here. */
/* The next message that names this account, or of its own with a reaction
   not seen yet. */
static void amui_named(int which)
{
    tg_gui_state *s = amui.state;
    int rc;
    int i;

    if (amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    amui_status(TG_STR(MSG_ST_LOADING_THE_MESSAGE));
    amui.busy = 1;
    rc = which == DV_JUMP_NAMED
             ? tg_gui_session_next_mention(stdout)
             : tg_gui_session_next_loved(which == DV_JUMP_VOTED, stdout);
    amui.busy = 0;
    amui_status("");
    if (rc < 0) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK));
    } else if (rc > 0) {
        amui.older_done = 0;
        amui.newest = 0UL;
        amui_changed();
        for (i = 0; i < s->message_count && i != s->selected_msg; ++i) {
            ;
        }
        if (i < s->message_count) {
            (void)amui_center(s->messages[i].id);
        }
    }
    amui_redraw(amui.chat);
}

static void amui_bottom(void)
{
    tg_gui_state *s = amui.state;

    if (amui.busy) {
        return;
    }
    amui_data(amui.chat)->scroll = 0;
    if (s->newest_dropped && tg_gui_session_is_open()) {
        amui.busy = 1;
        (void)tg_gui_session_open_chat(tg_gui_session_current_peer_index(),
                                       stdout);
        amui.busy = 0;
        amui.newest = 0UL;
        amui.older_done = 0;
        if (s->subtitle[0] == '\0') {
            tg_gui_window_copy(s->subtitle, sizeof(s->subtitle),
                               amui.about.status);
        }
        amui_changed();
        amui_older(AMUI_TOPUP);
        return;
    }
    amui_redraw(amui.chat);
}

/* ---- Words in the open chat ---- */

/* The names the tags have now, on the messages too. */
static void amui_tags_take(void)
{
    const tg_mtproto_saved_tag *list;
    int n;

    list = tg_gui_session_saved_tags(&n);
    if (tags_take(list, n)) {
        amui_changed();
    }
}

static void amui_find_begin(void)
{
    amui_list_back();
    amui_lists_page(0);
    amui.forward_id = 0UL;
    amui.find = 1;
    amui_beside_look();
    amui_show_me(amui.pick, 1);
    amui_redraw(amui.pick);
    amui_activate(amui.search);
    if (tg_gui_session_premium() &&
        tg_gui_session_current_peer_index() == TG_GUI_SAVED_PEER_INDEX) {
        amui.busy = 1;
        (void)tg_gui_session_saved_tags_read(0, stdout);
        amui.busy = 0;
        amui_tags_take();
        amui_tags();
    }
}

static void amui_find_run(const char *words)
{
    tg_gui_state *s = amui.state;
    const tg_reaction *tag = tags_chosen();
    int n;

    if ((words[0] == '\0' && tag == 0 && amui.find_from[0] == '\0') ||
        !tg_gui_session_is_open()) {
        return;
    }
    tg_gui_session_search_from(amui.find_from[0] != '\0');
    tg_gui_window_copy(s->search_query, sizeof(s->search_query), words);
    amui_status(TG_STR(MSG_ST_SEARCHING_THIS_CHAT));
    amui.busy = 1;
    s->in_filter = 0;
    s->in_search = 1; /* the list is the hits' */
    s->search_active = 1;
    s->msg_search_active = 1;
    s->selected_chat = -1;
    column_search_taken(&amui.about);
    n = tag != 0 ? tg_gui_session_search_saved_tag(tag, s->search_query,
                                                   stdout)
                 : tg_gui_session_search_messages(s->search_query, stdout);
    amui.busy = 0;
    amui_status("");
    amui_data(amui.list)->scroll = 0;
    if (n <= 0) {
        char none[TG_GUI_NAME_MAX];

        column_plain(none, sizeof(none), TG_STR(MSG_T_NO_MESSAGE_FOUND));
        amui_toast(n < 0 ? TG_STR(MSG_ST_SEARCH_FAILED_NETWORK) : none);
    }
    amui_redraw_all();
}

/* What one person wrote in the open chat, whom the session was told; the
   words come after, if any do. */
static void amui_find_theirs(const char *name)
{
    static char who[TG_GUI_NAME_MAX];

    tg_gui_window_copy(who, sizeof(who), name);
    amui_find_begin();
    strcpy(amui.find_from, who);
    amui_redraw(amui.pick);
    amui_find_run("");
}

/* What is in the search box looked for in another place: HASHES_... */
static void amui_hash_go(int place)
{
    static char words[TG_GUI_SEARCH_MAX];
    tg_gui_state *s = amui.state;

    if (amui.busy || !tg_gui_session_is_open() ||
        (place == HASHES_CHAT && s->title[0] == '\0')) {
        return;
    }
    tg_gui_window_copy(words, sizeof(words), amui_words());
    if (place == HASHES_CHAT) {
        amui_find_begin();
        SetAttrs(amui.search, MUIA_NoNotify, TRUE, MUIA_Textinput_Contents,
                 (ULONG)words, TAG_DONE);
        amui_tags();
        amui_find_run(words);
        return;
    }
    if (amui.find) {
        amui_pick_off();
    }
    s->msg_search_active = 0;
    s->in_search = 0;
    s->in_filter = 1;
    s->search_active = 1;
    tg_gui_window_copy(s->search_query, sizeof(s->search_query), words);
    amui.posts = place == HASHES_POSTS;
    amui.calls = amui.lately = amui.found = 0;
    dv_list_often(0);
    amui.found_mine = 0;
    s->chat_count = 0;
    amui_data(amui.list)->scroll = 0;
    amui_search_telegram();
}

/* One of the messages found was clicked, or the row that leads to more. */
static void amui_find_open(int row)
{
    tg_gui_state *s = amui.state;

    if (s->chats[row].index == TG_GUI_MORE_HITS_INDEX) {
        amui.busy = 1;
        if (tg_gui_session_search_messages_more(stdout) == -2) {
            /* the third column has searched since: from the top again */
            column_search_taken(&amui.about);
            if (tags_chosen() != 0) {
                (void)tg_gui_session_search_saved_tag(
                    tags_chosen(), s->search_query, stdout);
            } else {
                (void)tg_gui_session_search_messages(s->search_query, stdout);
            }
        }
        amui.busy = 0;
        amui_redraw(amui.list);
        return;
    }
    s->selected_chat = row;
    amui_redraw(amui.list);
    amui_jump(s->chats[row].index);
}

/* The messages with this tag, and the words of the search box when there
   are any. The same one again: without it. */
static void amui_tag_find(const tg_reaction *what)
{
    static tg_reaction kept;
    STRPTR typed = 0;
    const char *words;

    if (amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    kept = *what;
    if (!amui.find) {
        amui_find_begin();
    }
    tags_choose(tags_chosen() != 0 && tg_reaction_same(tags_chosen(), &kept)
                    ? 0
                    : &kept);
    amui_tags();
    GetAttr(MUIA_Textinput_Contents, amui.search, (ULONG *)&typed);
    words = typed != 0 ? (const char *)typed : "";
    if (tags_chosen() == 0 && words[0] == '\0') { /* the chats come back */
        amui_list_back();
        amui.find = 1;
        amui_tags();
        return;
    }
    amui_find_run(words);
}

/* What can be done with a tag: of the strip, or of a message. */
#define AMUI_TAG_FIND 1
#define AMUI_TAG_NAME 2
#define AMUI_TAG_OFF 3
static void amui_chat_item(int id, int icon, const char *text);
static void amui_told(int rc, const char *why, const char *done);
static void amui_popup_close(void);
static void amui_popup_show(void);

static void amui_tag_menu(const tg_reaction *what, unsigned long message)
{
    static tg_reaction kept;

    kept = *what;
    amui_popup_close();
    if (amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    amui.tag = kept;
    amui.tag_id = message;
    amui.busy = 1; /* its name may not have been read yet */
    (void)tg_gui_session_saved_tags_read(0, stdout);
    amui.busy = 0;
    amui_tags_take();
    amui.actions.count = 0;
    amui.actions.reacts = 0;
    if (message != 0UL) {
        amui_chat_item(AMUI_TAG_FIND, DV_ICON_SEARCH, TG_STR(MSG_X_TAG_FILTER));
    }
    amui_chat_item(AMUI_TAG_NAME, DV_ICON_EDIT,
                   tags_name(&kept)[0] != '\0' ? TG_STR(MSG_X_TAG_EDIT_NAME)
                                               : TG_STR(MSG_X_TAG_ADD_NAME));
    if (message != 0UL) {
        amui_chat_item(AMUI_TAG_OFF, DV_ICON_DELETE, TG_STR(MSG_X_TAG_REMOVE));
    }
    amui.popup_what = AMUI_POPUP_TAG;
    amui.popup_left = 0;
    amui_popup_show();
}

/* The strip on show counts again after a tag came or went. */
static void amui_tags_new(void)
{
    if ((amui.tags_h != 0 && !amui.hashes) ||
        (amui.find && tg_gui_session_premium() &&
         tg_gui_session_current_peer_index() == TG_GUI_SAVED_PEER_INDEX)) {
        amui.busy = 1;
        (void)tg_gui_session_saved_tags_read(1, stdout);
        amui.busy = 0;
        amui_tags_take();
        amui_tags();
        if (tags_chosen() != 0) { /* the last message with it may be gone */
            tg_reaction one = *tags_chosen();
            int k;

            for (k = 0; k < tags_count() &&
                        !tg_reaction_same(tags_at(k), &one); ++k) {
                ;
            }
            if (k == tags_count()) {
                amui_tag_find(&one); /* once more: none is chosen */
            }
        }
    }
}

/* A reaction of the user's goes on a message, or comes off it. */
static void amui_react(unsigned long id, const tg_reaction *what)
{
    static tg_reaction kept;
    tg_gui_state *s = amui.state;
    int rc;

    if (tg_reaction_paid(what)) {
        return; /* Stars are spent in the other programs */
    }
    kept = *what;
    s->status[0] = '\0';
    amui.busy = 1;
    rc = tg_gui_session_react_to(id, &kept, stdout);
    amui.busy = 0;
    amui_changed();
    if (rc != 0) {
        amui_toast(s->status); /* why, in words */
    } else {
        amui_tags_new();
    }
}

static void amui_form_open(int what);

static void amui_tag_do(int what)
{
    if (what == AMUI_TAG_FIND) {
        tags_choose(0);
        amui_tag_find(&amui.tag);
    } else if (what == AMUI_TAG_NAME) {
        amui_form_open(AMUI_FORM_TAG);
    } else {
        amui_react(amui.tag_id, &amui.tag);
    }
}

static void amui_contacts(void);

/* The contacts in the list, one to click after the other: they come into
   the open group or channel. */
static void amui_add_begin(void)
{
    unsigned long peer = amui.about.peer;

    amui_pick_off();
    amui_lists_page(0);
    amui_contacts();
    if (amui.state->in_search) {
        amui.adding = peer;
        amui_show_me(amui.pick, 1);
        amui_redraw(amui.pick);
    }
}

static void amui_add_member(int row)
{
    char name[TG_GUI_NAME_MAX];
    char line[TG_GUI_STATUS_MAX];
    char why[AMUI_WHY];
    const char *said = 0;
    int rc;

    tg_gui_window_copy(name, sizeof(name), amui.state->chats[row].name);
    amui.busy = 1;
    rc = tg_gui_session_chat_add_member(amui.adding, row, why, sizeof(why),
                                        stdout);
    amui.busy = 0;
    if (rc == 0) {
        said = TG_STR(MSG_ST_S_ADDED);
        amui.about.has_members = 0; /* read again when this ends */
        amui.about.has_page = 0;
    } else if (rc == 3 || strcmp(why, "USER_PRIVACY_RESTRICTED") == 0) {
        said = TG_STR(MSG_ST_S_PRIVACY_NO_ADD);
    } else if (strcmp(why, "USER_ALREADY_PARTICIPANT") == 0) {
        said = TG_STR(MSG_ST_S_ALREADY_IN);
    } else if (strcmp(why, "USER_NOT_MUTUAL_CONTACT") == 0) {
        said = TG_STR(MSG_ST_S_NOT_MUTUAL);
    }
    if (said != 0) {
        tg_locale_format(line, sizeof(line), said, name);
        amui_toast(line);
    } else if (rc == -2) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        amui_toast(line);
    } else {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

/* A bot asked in the open chat's text, as if it had been typed. */
static void amui_ask_bot(const char *ask)
{
    tg_gui_state *s = amui.state;

    if (s->title[0] == '\0' || tg_gui_topics_listed(s)) {
        return;
    }
    tg_gui_window_copy(s->input, sizeof(s->input), ask);
    s->input_caret = strlen(s->input);
    amui_input_new();
    amui.typed = 1;
    amui_activate(amui.input);
}

#define AMUI_FORWARD_AGAIN (~0UL - 1UL) /* the ones of carry.h */
#define AMUI_FORWARD_REPLY (~0UL - 2UL) /* where to answer amui_there */

/* The message to be answered in another chat, as the composer shows it. */
static struct {
    unsigned long id;
    unsigned long quote_id;
    char sender[TG_GUI_NAME_MAX];
    char snippet[TG_GUI_REPLY_MAX];
    char quote[TG_GUI_QUOTE_MAX];
} amui_there;

static void amui_reply_there(void)
{
    tg_gui_state *s = amui.state;

    if (amui.wide_does != AMUI_WIDE_NONE) { /* one cannot write there */
        amui_toast(TG_STR(MSG_ST_COULD_NOT_USE_THAT_DESTINATION));
        return;
    }
    tg_gui_frontend_compose_cancel(s);
    s->reply_to_id = amui_there.id;
    s->reply_quote_id = amui_there.quote_id;
    strcpy(s->reply_sender, amui_there.sender);
    strcpy(s->reply_snippet, amui_there.snippet);
    strcpy(s->reply_quote, amui_there.quote);
    tg_gui_session_reply_there(1);
    amui_bar();
    amui_go_icon();
}

/* A row clicked while a message waits for the chat to go to. 0 = the row
   leads to more chats: it opens as always. */
static int amui_forward_to(int row)
{
    tg_gui_state *s = amui.state;
    unsigned long index = s->chats[row].index;
    unsigned long id = amui.forward_id;
    int many = amui.forward_many;
    int hits = amui.forward_hits;
    char name[TG_GUI_NAME_MAX];

    if (s->in_filter && index == 0UL) {
        return 0;
    }
    tg_gui_window_copy(name, sizeof(name), s->chats[row].name);
    if (amui.found && row >= amui.found_mine + amui.found_chats) {
        return 0;
    }
    if (s->in_search && (!amui.found || row >= amui.found_mine)) {
        int rc;

        amui.busy = 1;
        rc = tg_gui_session_search_cache_result(amui_found_chat(row), &index,
                                                stdout);
        amui.busy = 0;
        if (rc != 0 || index == 0UL) {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_USE_THAT_DESTINATION));
            return 1;
        }
    } else if (index == TG_GUI_ARCHIVE_MORE_INDEX ||
               TG_GUI_IS_COMMUNITY_ROW(index)) {
        return 0;
    } else if (TG_GUI_IS_ARCHIVE_EXTRA_ROW(index) ||
               TG_GUI_IS_COMMUNITY_PEER_ROW(index)) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_USE_THAT_DESTINATION));
        return 1;
    }
    if (amui.ask_there[0] != '\0') {
        char ask[sizeof(amui.ask_there)];

        strcpy(ask, amui.ask_there);
        amui_pick_end();
        amui_open_index(index);
        amui_ask_bot(ask);
        return 1;
    }
    if (amui_card.phone[0] != '\0') {
        char phone[33];
        char why[AMUI_WHY];
        int rc;

        strcpy(phone, amui_card.phone);
        amui_pick_end();
        amui_activate(amui.input);
        amui.busy = 1;
        rc = tg_gui_session_share_contact(index, phone, amui_card.first,
                                          amui_card.last, why, sizeof(why),
                                          stdout);
        amui.busy = 0;
        if (rc == 0) {
            amui.beats = AMUI_TICK_BEATS; /* it may be the open one */
        }
        amui_told(rc, why, TG_STR(MSG_ST_CONTACT_SENT));
        return 1;
    }
    if (id == AMUI_FORWARD_REPLY) {
        amui_pick_end();
        if (index == tg_gui_session_current_peer_index()) {
            amui_activate(amui.input);
            return 1; /* no other one */
        }
        amui_open_index(index);
        amui_reply_there();
        return 1;
    }
    if (index != TG_GUI_SAVED_PEER_INDEX && !hits) {
        /* there one sees what goes, and may write something with it */
        if (id == AMUI_FORWARD_AGAIN) {
            carry_to(index);
        } else if (!carry_take(s, id, many, index)) {
            amui_pick_end();
            return 1;
        }
        amui_pick_end();
        amui_open_index(index);
        if (amui.wide_does != AMUI_WIDE_NONE) { /* one cannot write there */
            carry_drop();
            amui_toast(TG_STR(MSG_ST_COULD_NOT_USE_THAT_DESTINATION));
        }
        amui_bar();
        amui_go_icon();
        return 1;
    }
    amui_pick_end();
    amui_activate(amui.input);
    if (id == AMUI_FORWARD_AGAIN) {
        amui.busy = 1;
        carry_to(index);
        id = (unsigned long)carry_go(stdout);
        amui.busy = 0;
        amui_bar();
        amui_go_icon();
        amui_toast(id == 0UL ? TG_STR(MSG_ST_FORWARDED_TO_SAVED_MESSAGES)
                             : TG_STR(MSG_ST_COULD_NOT_FORWARD_MESSAGE));
        return 1;
    }
    amui.busy = 1;
    if (hits) {
        if (tg_gui_frontend_forward_ids(s, amui.about.picks,
                                        amui.about.pick_count, index,
                                        name) == 0) {
            amui.about.pick_count = 0;
            amui_side_draw();
        }
    } else if (many) {
        (void)tg_gui_frontend_forward_picked(s, index, name);
    } else {
        (void)tg_gui_frontend_forward(s, id, index, name);
    }
    amui.busy = 0;
    amui_changed();
    amui_toast(s->status);
    return 1;
}

static void amui_commune_open(const tg_gui_chat *row, int what);

/* A row of the list was clicked: a chat, or one of those that lead
   somewhere else. */
static void amui_open_chat(int row)
{
    tg_gui_state *s = amui.state;
    unsigned long index;

    if (amui.busy || row < 0 || row >= s->chat_count) {
        return;
    }
    amui_stats_end(); /* it may be the chat behind them */
    if (amui.forward_id != 0UL && amui_forward_to(row)) {
        return;
    }
    if (amui.adding != 0UL && s->in_search) {
        if (amui.adding != amui.about.peer) { /* another chat came: the
                                                 session's list with it */
            amui_pick_end();
            return;
        }
        amui_add_member(row);
        return;
    }
    if (amui.find && s->msg_search_active) {
        amui_find_open(row);
        return;
    }
    if (tg_gui_topics_listed(s)) {
        amui_open_topic(row);
        return;
    }
    index = s->chats[row].index;
    if (amui.found && row < amui.found_mine) {
        recent_add(s->chats[row].peer_id_hi, s->chats[row].peer_id_lo);
        amui_open_index(index);
    } else if (amui.found && row >= amui.found_mine + amui.found_chats) {
        amui_found_open(row);
    } else if (s->in_search) {
        if (s->chats[row].contact_row == 0) {
            recent_add(s->chats[row].avatar_hi, s->chats[row].avatar_lo);
        }
        row = amui_found_chat(row);
        amui_edit_end();
        amui_search_end();
        amui.busy = 1;
        (void)tg_gui_session_search_open_result(row, stdout);
        amui.busy = 0;
        amui_opened();
    } else if (s->in_filter) {
        if (index == 0UL) {
            amui_search_telegram();
        } else {
            recent_add(s->chats[row].peer_id_hi, s->chats[row].peer_id_lo);
            amui_open_index(index);
        }
    } else if (index == TG_GUI_ARCHIVE_MORE_INDEX) {
        amui_status(TG_STR(MSG_ST_READING_THE_ARCHIVE));
        amui.busy = 1;
        (void)tg_gui_session_archive_extend(stdout);
        amui.busy = 0;
        amui_status("");
        amui_redraw_all();
    } else if (TG_GUI_IS_ARCHIVE_EXTRA_ROW(index)) {
        amui_edit_end();
        amui.busy = 1;
        (void)tg_gui_session_archive_extra_open(index, stdout);
        amui.busy = 0;
        amui_opened();
    } else if (TG_GUI_IS_COMMUNITY_ROW(index)) {
        amui_data(amui.list)->scroll = 0;
        tg_gui_session_set_community_view(
            (int)(index - TG_GUI_COMMUNITY_ROW) + 1);
        amui_redraw_all();
    } else if (s->forum_open && row == s->selected_chat &&
               tg_gui_session_is_open() && amui.want_topic != 0UL) {
        amui_edit_end();
        s->message_count = 0;
        s->msg_gen++;
        amui_data(amui.chat)->scroll = 0;
        amui_redraw_all();
        amui.busy = 1; /* one of its topics, named in the row */
        (void)tg_gui_session_topic_open(amui.want_topic, stdout);
        amui.busy = 0;
        amui_opened();
    } else if (s->forum_open && row == s->selected_chat &&
               tg_gui_session_is_open()) {
        amui.busy = 1; /* the open forum again: its topics come back */
        (void)tg_gui_session_topics_show(stdout);
        amui.busy = 0;
        amui_data(amui.list)->scroll = 0;
        amui_redraw_all();
    } else if (TG_GUI_IS_COMMUNITY_PEER_ROW(index)) {
        amui_commune_open(&s->chats[row], 0);
    } else {
        amui_open_row(row);
    }
}

static void amui_menu_do(int what);
static void amui_chat_menu(void);
static void amui_header(int what);

/* A chat beside the topics: opened, its own topics in the place of those
   if it has any; the forum they are of shuts them. */
static void amui_beside_open(int row)
{
    tg_gui_state *s = amui.state;
    tg_gui_state *b = amui_beside;
    tg_gui_row_look look;
    unsigned long index;
    int k;

    if (amui.busy || b == 0 || !amui.beside_on) {
        return;
    }
    if (row == DV_BESIDE_ARCHIVE) {
        amui_menu_do(AMUI_DO_ARCHIVE);
        return;
    }
    if (row != AMUI_BESIDE_FIND && (row < 0 || row >= b->chat_count)) {
        return;
    }
    amui_data(amui.list)->scroll = 0;
    if (row == AMUI_BESIDE_FIND || row == b->selected_chat) {
        tg_gui_session_topics_leave();
        amui_redraw_all();
        if (row == AMUI_BESIDE_FIND) {
            amui_activate(amui.search);
        }
        return;
    }
    index = b->chats[row].index;
    memset(&look, 0, sizeof(look));
    if (index != 0UL && !TG_GUI_IS_NOT_A_CHAT_ROW(index)) {
        tg_gui_session_row_look(&b->chats[row], &look);
    }
    b->selected_chat = row;
    amui_redraw(amui.beside);
    amui.beside_hold = look.what == TG_GUI_ROW_FORUM;
    amui_redraw(amui.forum_top);
    amui.want_topic = 0UL;
    tg_gui_session_topics_leave();
    for (k = 0; k < s->chat_count; ++k) {
        if (s->chats[k].index == index) {
            amui_open_chat(k);
            break;
        }
    }
    amui.beside_hold = 0;
    amui.beside_no = 0UL;
    amui_redraw_all();
}

/* The strip over the topics. */
static void amui_forum(int what)
{
    if (amui.busy || !tg_gui_topics_listed(amui.state)) {
        return;
    }
    if (what == DV_FORUM_BACK) {
        tg_gui_session_topics_leave();
        amui_data(amui.list)->scroll = 0;
        amui_redraw_all();
    } else if (what == DV_FORUM_DOTS && amui.about.peer != 0UL) {
        amui.popup_x = _window(amui.forum_top)->LeftEdge +
                       _mright(amui.forum_top) - 5;
        amui.popup_y = _window(amui.forum_top)->TopEdge +
                       _mbottom(amui.forum_top) - 5;
        amui_chat_menu();
    } else if (what == DV_FORUM_NAME) {
        amui_header(DV_HEADER_NAME);
    }
}

static void amui_step_to(int row);

/* The chat after (1) or before (-1) the open one in the list. */
static void amui_step(int dir)
{
    int at = amui.state->selected_chat;

    amui_step_to(at < 0 ? 0 : at + dir);
}

static void amui_step_to(int row)
{
    tg_gui_state *s = amui.state;
    amui_view *v = amui_data(amui.list);
    int h;
    int y;

    if (amui.busy || s->in_search || s->in_filter || amui.find ||
        amui.forward_id != 0UL || tg_gui_topics_listed(s) || row < 0 ||
        row >= s->chat_count ||
        s->chats[row].index == TG_GUI_ARCHIVE_MORE_INDEX) {
        return;
    }
    h = amui_view_height(amui.list);
    y = dv_list_row_y(s, row);
    if (y < v->scroll) {
        v->scroll = y;
    } else if (y + dv_list_row_h(s, row) > v->scroll + h) {
        v->scroll = y + dv_list_row_h(s, row) - h;
    }
    amui_open_chat(row);
}

static void amui_folder(int k)
{
    if (amui.busy || k < 0 || k >= tg_gui_session_folder_count()) {
        return;
    }
    amui_search_end();
    amui_lists_page(0);
    if (tg_gui_session_archive_view()) {
        tg_gui_session_set_archive_view(0); /* or its chats stay on show */
    }
    if (tg_gui_session_community_view()) {
        tg_gui_session_set_community_view(0);
    }
    tg_gui_session_folder_select(k);
    amui_data(amui.list)->scroll = 0;
    amui_redraw_all();
}

/* The messages the strip carries go to this chat. */
static void amui_carry_go(void)
{
    char line[TG_GUI_STATUS_MAX];
    int rc;

    amui.busy = 1;
    tg_gui_session_send_silent(amui.quiet);
    tg_gui_session_send_at(amui.when);
    rc = carry_go(stdout);
    tg_gui_session_send_silent(0);
    tg_gui_session_send_at(0UL);
    amui.busy = 0;
    if (rc != 0) {
        const char *why = tg_gui_session_last_action_error();

        if (why != 0 && why[0] != '\0') {
            tg_locale_format(line, sizeof(line),
                             TG_STR(MSG_ST_FORWARD_FAILED_30S), why);
            amui_toast(line);
        } else {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_FORWARD_MESSAGE));
        }
    }
    amui.beats = AMUI_TICK_BEATS - 1; /* and they come at once */
    amui_bar();
    amui_go_icon();
}

static void amui_send(void)
{
    tg_gui_state *s = amui.state;
    int went = 0;

    if (rec_on()) {
        amui_record_send();
        return;
    }
    if ((s->input[0] == '\0' && !carry_here(s)) || amui.busy ||
        amui.box != 0 || !tg_gui_session_is_open() || s->title[0] == '\0') {
        return;
    }
    if (s->forum_open && s->topic_open == 0UL) {
        amui_toast(TG_STR(MSG_ST_CHOOSE_A_TOPIC_IN_THE));
        return;
    }
    if (s->input[0] == '\0') {
        amui_carry_go();
        return;
    }
    (void)tg_gui_composer_emoticon(s, (unsigned long)strlen(s->input));
    if (s->newest_dropped && s->edit_to_id == 0UL) {
        amui_bottom(); /* it goes under the newest one */
    }
    amui.busy = 1;
    if (s->edit_to_id != 0UL) {
        int later = amui.later_id == s->edit_to_id;
        unsigned long id;
        int saved;
        int i;

        tg_gui_session_edit_later(later ? amui.later_when : 0UL);
        tg_gui_session_send_above(amui.over);
        id = s->edit_to_id;
        saved = tg_gui_frontend_save_edit(s);
        for (i = 0; saved && i < s->message_count; ++i) {
            if (s->messages[i].id == id) {
                s->messages[i].above = (unsigned char)amui.over;
            }
        }
        tg_gui_session_send_above(0);
        tg_gui_session_edit_later(0UL);
        amui.busy = 0;
        if (saved) {
            amui_compose_end();
        } else {
            amui_toast(s->status); /* the text stays where it is */
        }
        amui_changed();
        amui_activate(amui.input);
        return;
    }
    if (amui.when == 0UL) { /* it stands in the chat while it goes */
        static char typed[sizeof(s->input)];
        unsigned long reply = s->reply_to_id;
        int caret = s->input_caret;

        strcpy(typed, s->input);
        tg_gui_session_waiting(typed);
        s->input[0] = '\0';
        s->input_caret = 0;
        s->in_sel_active = 0;
        s->reply_to_id = 0UL;
        amui_data(amui.chat)->scroll = 0;
        amui_history_changed();
        amui_bar();
        amui_redraw(amui.chat);
        amui_redraw(amui.input);
        strcpy(s->input, typed);
        s->input_caret = caret;
        s->reply_to_id = reply;
    }
    tg_gui_session_send_silent(amui.quiet);
    tg_gui_session_send_at(amui.when);
    if (amui.effect_goes) {
        tg_gui_session_send_effect(amui.effect_hi, amui.effect_lo);
    }
    tg_gui_session_send_plain(carry_plain());
    tg_gui_session_send_above(amui.over);
    hashes_note(s->input);
    if (tg_gui_frontend_send_input(s) == 0) {
        s->input[0] = '\0';
        if (s->message_count > 0 && s->messages[s->message_count - 1].is_own) {
            s->messages[s->message_count - 1].above =
                (unsigned char)amui.over;
        }
        amui.over = 0;
        went = 1;
    } else {
        amui_toast(s->status);
    }
    tg_gui_session_waiting(0);
    tg_gui_session_send_silent(0);
    tg_gui_session_send_at(0UL);
    tg_gui_session_send_effect(0UL, 0UL);
    tg_gui_session_send_plain(0);
    tg_gui_session_send_above(0);
    amui.busy = 0;
    amui_input_new();
    if (went && carry_here(s)) { /* what it says is of these */
        amui_carry_go();
    }
    amui_data(amui.chat)->scroll = 0;
    amui_changed();
    amui_activate(amui.input);
}

/* ---- A message that waits, or makes no sound ---- */

static void amui_dates_open(int timed);
static void amui_box_go(void);

/* The files of the box, without a sound or for later. */
static void amui_box_how(int silent, unsigned long when, const char *said)
{
    if (when != 0UL && amui.send_ttl != 0UL) {
        amui_toast(TG_STR(MSG_M_TIMER_LATER));
        return;
    }
    tg_gui_session_upload_how(silent, when);
    tg_gui_session_upload_effect(amui.effect_hi, amui.effect_lo);
    amui_box_go();
    if (amui.upload_on && /* the strip may be an export's */
        (!export_on() || tg_gui_session_transfer_busy() == 2)) {
        amui_toast(said);
    } else {
        tg_gui_session_upload_how(0, 0UL); /* they stayed */
    }
}

static void amui_abroad(void);
static void amui_rewrites(void);
static void amui_sender_do(int k);
static int amui_ask_path(const char *title, char *path, unsigned long size,
                         int drawer);
static void amui_away_do(int what);
static void amui_send_at(unsigned long when, const char *shown);

static void amui_how_do(int what)
{
    if (amui.box == 0 && amui.state->input[0] == '\0' &&
        !carry_here(amui.state)) {
        return;
    }
    if (what == AMUI_HOW_ABROAD) {
        amui_abroad();
        return;
    }
    if (what == AMUI_HOW_REWRITE) {
        amui_rewrites();
        return;
    }
    if (what == AMUI_HOW_HOME) {
        amui.typed |= abroad_back(&amui.undo, amui.state);
        amui_composed();
        amui_activate(amui.input);
        return;
    }
    if (what == AMUI_HOW_LATER) {
        amui.later_row = -1;
        amui_dates_open(1);
        return;
    }
    if (what == AMUI_HOW_ONLINE) {
        amui_send_at(TG_GUI_WHEN_ONLINE, TG_STR(MSG_M_WHEN_ONLINE));
        return;
    }
    if (amui.box != 0) {
        amui_box_how(what == AMUI_HOW_QUIET, 0UL, "");
        return;
    }
    amui.quiet = what == AMUI_HOW_QUIET;
    amui.effect_goes = 1;
    amui_send();
    amui.quiet = 0;
    amui.effect_goes = 0;
    if (what == AMUI_HOW_QUIET && amui.state->input[0] == '\0') {
        amui_toast(TG_STR(MSG_ST_SENT_WITHOUT_SOUND));
    }
}

static void amui_send_at(unsigned long when, const char *shown)
{
    char line[TG_GUI_STATUS_MAX];

    if (amui.box != 0) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SCHEDULED_FOR_S),
                         shown);
        amui_box_how(0, when, line);
        return;
    }
    amui.when = when;
    amui.effect_goes = 1;
    amui_send();
    amui.effect_goes = 0;
    amui.when = 0UL;
    if (amui.state->input[0] == '\0') {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SCHEDULED_FOR_S),
                         shown);
        amui_toast(line);
    }
}

/* ---- The login ---- */

static void amui_page(int page)
{
    if (page != amui.page) {
        amui.page = page;
        SetAttrs(amui.pages, MUIA_Group_ActivePage, page, TAG_DONE);
    }
}

/* "Code:" names a field elsewhere; here it is a title. */
static void amui_login_title(const char *text)
{
    unsigned long n;

    tg_gui_window_copy(amui.login.title, sizeof(amui.login.title), text);
    n = (unsigned long)strlen(amui.login.title);
    if (n > 0UL && amui.login.title[n - 1UL] == ':') {
        amui.login.title[n - 1UL] = '\0';
    }
}

/* On the code's page: another way to get it, or when there will be one.
   1 = it reads differently now. */
static int amui_login_route(void)
{
    const char *route = tg_mtproto_sent_code_next_route();
    unsigned long wait = tg_mtproto_sent_code_resend_wait();
    dv_login *l = &amui.login;
    char was[sizeof(l->link)];

    memcpy(was, l->link, sizeof(was));
    l->link[0] = '\0';
    if (route != 0 && wait > 0UL) {
        tg_locale_format(l->link, sizeof(l->link),
                         TG_STR(MSG_M_SEND_CODE_IN), route, wait);
    } else if (route != 0) {
        tg_locale_format(l->link, sizeof(l->link), TG_STR(MSG_M_SEND_CODE),
                         route);
    }
    l->link_on = wait == 0UL;
    return strcmp(was, l->link) != 0;
}

/* The page for the login's step that is up. */
static void amui_login_page(const tg_gui_state *s)
{
    const char *failed = tg_gui_session_login_last_error();
    const char *link = "";
    const char *note = s->status_hint;
    dv_login *l = &amui.login;

    l->button = TG_STR(MSG_M_NEXT);
    l->back = s->mode != TG_GUI_MODE_LOGIN_QR || accounts_new();
    l->bad = failed != 0 && failed[0] != '\0' &&
             strcmp(failed, s->status) == 0;
    l->busy = s->mode != TG_GUI_MODE_LOGIN_QR && !s->cursor_on;
    l->link_on = 1;
    tg_gui_window_copy(l->text, sizeof(l->text), s->status);
    switch (s->mode) {
    case TG_GUI_MODE_LOGIN_QR:
        amui_login_title(TG_STR(MSG_QR_SCAN));
        if (strcmp(l->text, l->title) == 0) {
            l->text[0] = '\0';
        }
        l->step[0] = TG_STR(MSG_QR_STEP1);
        l->step[1] = TG_STR(MSG_QR_STEP2);
        l->step[2] = TG_STR(MSG_QR_STEP3);
        tg_gui_window_copy(l->qr, sizeof(l->qr), s->login_qr);
        link = TG_STR(MSG_M_BY_PHONE);
        break;
    case TG_GUI_MODE_LOGIN_PHONE:
        amui_login_title(TG_STR(MSG_W_PK_PHONE));
        note = note[0] != '\0' ? note : TG_STR(MSG_G_ACCOUNT_NOTE);
        link = TG_STR(MSG_M_BY_QR);
        break;
    case TG_GUI_MODE_LOGIN_CODE:
        amui_login_title(TG_STR(MSG_W_FIELD_CODE));
        break;
    case TG_GUI_MODE_LOGIN_2FA:
        amui_login_title(s->login_recovery ? TG_STR(MSG_W_FIELD_CODE)
                                           : TG_STR(MSG_RQ_CLOUD_PASSWORD));
        link = s->login_recovery ? TG_STR(MSG_M_HAVE_PASSWORD)
                                 : TG_STR(MSG_M_FORGOT);
        /* the classic window says which key does what the link does here */
        if (strcmp(note, TG_STR(MSG_G_FORGOT_IT_TAB_MAILS_A)) == 0) {
            note = "";
        } else if (strcmp(note, TG_STR(MSG_G_THE_PASSWORD_GOES_TAB_BACK)) ==
                   0) {
            note = TG_STR(MSG_M_PASSWORD_GOES);
        }
        break;
    default:
        amui_login_title(TG_STR(MSG_RQ_NEW_ACCOUNT));
        break;
    }
    tg_gui_window_copy(l->note, sizeof(l->note), note);
    if (s->mode == TG_GUI_MODE_LOGIN_CODE) {
        (void)amui_login_route();
    } else {
        tg_gui_window_copy(l->link, sizeof(l->link), link);
    }
}

/* Paints now: what comes next may keep the program waiting. */
static void amui_login_show(tg_gui_frontend_ui *ui, tg_gui_state *s)
{
    int asking;

    (void)ui;
    if (s->mode == TG_GUI_MODE_CHAT) {
        accounts_signed("");
        SetAttrs(amui.login_field, MUIA_Textinput_Contents, (ULONG) "",
                 TAG_DONE);
        amui_page(AMUI_PAGE_CHATS);
        amui.older_done = 0;
        amui.newest = 0UL;
        amui_status(tg_gui_session_is_open() ? "" : s->status);
        amui_changed();
        amui_activate(amui.input);
        return;
    }
    amui_login_page(s);
    if (s->mode == TG_GUI_MODE_LOGIN_QR) {
        amui_page(AMUI_PAGE_QR);
        amui_redraw(amui.qr);
        amui_activate(0);
        return;
    }
    asking = !amui.login.busy;
    SetAttrs(amui.login_field, MUIA_Textinput_Secret, s->input_masked,
             asking ? MUIA_Textinput_Contents : TAG_IGNORE, (ULONG)s->input,
             TAG_DONE);
    amui_page(AMUI_PAGE_FIELD);
    amui_redraw(amui.login_top);
    amui_redraw(amui.login_bottom);
    amui_activate(amui.login_field);
}

static int amui_ask(Object *over, const char *title, const char *text,
                    const char *answers, int gone);
static int amui_ask_love(Object *over, const char *title, const char *text,
                         const char *answers);

/* What a page of the settings asks. */
static int amui_set_ask(void)
{
    return amui_ask(amui.prefs, settings_title(&amui.set), amui.set.ask,
                    amui.set.answers, 0);
}

static int amui_login_ask(tg_gui_frontend_ui *ui, const char *title,
                          const char *text, const char *buttons)
{
    int pick = amui_ask(amui.window, title, text, buttons, 0);

    (void)ui;
    return strchr(buttons, '|') == 0 ? 1 : pick;
}

static tg_gui_frontend_ui amui_login_ui = {0, amui_login_show, amui_login_ask};

static void amui_login_beat(void)
{
    tg_gui_state *s = amui.state;

    if (s->mode == TG_GUI_MODE_LOGIN_QR) {
        amui.busy = 1;
        tg_gui_frontend_login_qr_poll(s, &amui_login_ui);
        amui.busy = 0;
    } else if (s->mode == TG_GUI_MODE_LOGIN_CODE && amui_login_route()) {
        amui_redraw(amui.login_bottom);
    }
}

static void amui_login_to_qr(tg_gui_state *s)
{
    s->mode = TG_GUI_MODE_LOGIN_QR;
    s->input[0] = '\0';
    s->status[0] = '\0';
    s->status_hint[0] = '\0';
    amui_login_show(&amui_login_ui, s);
}

/* Back to the number, which is still there to correct. */
static void amui_login_to_phone(tg_gui_state *s)
{
    memset(s->input, 0, sizeof(s->input));
    s->input_masked = 0;
    s->login_recovery = 0;
    tg_gui_frontend_login_by_phone(s, &amui_login_ui);
    tg_gui_window_copy(s->input, sizeof(s->input),
                       tg_gui_session_login_phone());
    amui_login_show(&amui_login_ui, s);
}

/* The passcode's page, before anything of the account shows. */
static void amui_lock_page(const char *text, int bad)
{
    dv_login *l = &amui.login;

    amui.locked = 1;
    memset(l, 0, sizeof(*l));
    amui_login_title(TG_STR(MSG_W_FIELD_PASSCODE));
    tg_gui_window_copy(l->text, sizeof(l->text), text);
    l->bad = bad;
    l->button = TG_STR(MSG_W_UNLOCK_OPEN);
    SetAttrs(amui.login_field, MUIA_Textinput_Secret, TRUE,
             MUIA_Textinput_Contents, (ULONG) "", TAG_DONE);
    amui_page(AMUI_PAGE_FIELD);
    amui_redraw(amui.login_top);
    amui_redraw(amui.login_bottom);
    amui_activate(amui.login_field);
}

static void amui_connect(void)
{
    int (*task)(tg_gui_state *s) = amui_task;

    amui_task = 0;
    if (task != 0) {
        amui_status(amui.state->status);
        amui.busy = 1;
        (void)task(amui.state);
        amui.busy = 0;
        amui_task_again = tg_gui_session_is_open() ? 0 : task;
        amui_status(tg_gui_session_is_open() ? "" : amui.state->status);
        amui_changed();
    }
}

static void amui_proxy_changed(void);
static int amui_proxy_link(const char *url);
static void amui_proxy_watch(void);
static void amui_proxy_row(int what);

static void amui_unlock(const char *code)
{
    if (!tg_gui_passcode_check(code)) {
        Delay(50); /* a second for each wrong try */
        amui_lock_page(TG_STR(MSG_W_UNLOCK_WRONG), 1);
        return;
    }
    amui.locked = 0;
    amui.touched = (unsigned long)time(0);
    SetAttrs(amui.login_field, MUIA_Textinput_Contents, (ULONG) "",
             TAG_DONE);
    amui_page(AMUI_PAGE_CHATS);
    amui_activate(amui.input);
    amui_connect();
}

static void amui_login_next(tg_gui_state *s)
{
    STRPTR text = 0;

    GetAttr(MUIA_Textinput_Contents, amui.login_field, (ULONG *)&text);
    if (amui.locked) {
        amui_unlock(text != 0 ? (const char *)text : "");
        return;
    }
    if (s->mode == TG_GUI_MODE_CHAT || s->mode == TG_GUI_MODE_LOGIN_QR) {
        return;
    }
    tg_gui_window_copy(s->input, sizeof(s->input),
                       text != 0 ? (const char *)text : "");
    amui.busy = 1;
    tg_gui_frontend_login_submit(s, &amui_login_ui);
    amui.busy = 0;
}

static void amui_login_do(int what)
{
    tg_gui_state *s = amui.state;

    if (amui.busy) {
        return;
    }
    if (what == DV_LOGIN_NEXT) {
        amui_login_next(s);
        return;
    }
    if (amui.locked) {
        return;
    }
    if (what == DV_LOGIN_BACK) {
        if (s->mode == TG_GUI_MODE_LOGIN_QR) {
            accounts_again(); /* to the account there was */
            DoMethod(amui.app, MUIM_Application_ReturnID,
                     MUIV_Application_ReturnID_Quit);
        } else if (s->mode == TG_GUI_MODE_LOGIN_PHONE) {
            amui_login_to_qr(s);
        } else {
            amui_login_to_phone(s);
        }
        return;
    }
    amui.busy = 1;
    switch (s->mode) {
    case TG_GUI_MODE_LOGIN_QR:
        amui_login_to_phone(s);
        break;
    case TG_GUI_MODE_LOGIN_PHONE:
        amui_login_to_qr(s);
        break;
    case TG_GUI_MODE_LOGIN_CODE:
        tg_gui_frontend_login_resend(s, &amui_login_ui);
        break;
    case TG_GUI_MODE_LOGIN_2FA:
        tg_gui_frontend_login_recovery(s, &amui_login_ui);
        break;
    default:
        break;
    }
    amui.busy = 0;
}

/* ---- The themes ---- */

/* The ground of every group under obj. */
static void amui_grounds(Object *obj)
{
    struct MinList *children = 0;
    APTR at;
    Object *child;

    GetAttr(MUIA_Group_ChildList, obj, (ULONG *)&children);
    if (children == 0) {
        return;
    }
    SetAttrs(obj, MUIA_Background, (ULONG)AMUI_WHITE, TAG_DONE);
    at = children->mlh_Head;
    while ((child = NextObject(&at)) != 0) {
        amui_grounds(child);
    }
}

static void amui_look_save(void)
{
    char left[3 * TONGUES + 1];
    char lines[LOADS_LINES];
    char ways[HABITS_LINES];
    char heard[HEARD_LINE];
    char sets[PACKS_LINES];
    char wall[WALLS_LINES];
    FILE *f = fopen(AMUI_LOOK_FILE, "w");

    if (f != 0) {
        /* `night` is for the versions that had no other theme */
        fprintf(f, "night=%s\ntheme=%d\nlist=%d\nbeacon=%s\n",
                amui.set.theme == DV_NIGHT ? "on" : "off", amui.set.theme,
                amui.share, amui.beacon ? "on" : "off");
        tongue_left_line(left, sizeof(left));
        fprintf(f, "accent=%d\nleave=%s\nstories=%s\narchive=%s\n",
                amui.set.tint, left, amui.set.stories ? "on" : "off",
                amui.state->archive_away ? "menu" : "list");
        fprintf(f, "photos=%lu\n", viewer_edge(-1L));
        loads_write(lines);
        fprintf(f, "faces=%s\n%spages=%s\n",
                amui.set.faces ? "on" : "off", lines,
                amui.set.pages ? "on" : "off");
        habits_write(ways);
        fputs(ways, f);
        packs_write(sets);
        fputs(sets, f);
        walls_write(wall);
        fputs(wall, f);
        heard_write(heard);
        fputs(heard, f);
        if (amui.place[2] > 0) {
            fprintf(f, "place=%d %d %d %d\n", amui.place[0], amui.place[1],
                    amui.place[2], amui.place[3]);
        }
        fclose(f);
    }
}

static void amui_theme_set(int theme)
{
    amui.set.theme = theme;
    amui_look_save();
    dv_theme(theme);
    dv_accent(amui.set.tint);
    dv_pictures_free(); /* some have the ground's colour in them */
    dv_backdrop_free(&amui.history.backdrop);
    amui_grounds(amui.pages);
    SetAttrs(amui.search_row, MUIA_Background, (ULONG)AMUI_GREY, TAG_DONE);
    SetAttrs(amui.search, MUIA_Background, (ULONG)AMUI_GREY, TAG_DONE);
    SetAttrs(amui.seek_row, MUIA_Background, (ULONG)AMUI_GREY, TAG_DONE);
    SetAttrs(amui.seek, MUIA_Background, (ULONG)AMUI_GREY, TAG_DONE);
    SetAttrs(amui.login_field, MUIA_Background, (ULONG)AMUI_WHITE, TAG_DONE);
    MUI_Redraw(amui.pages, MADF_DRAWOBJECT);
}

/* The line between the list and the chat was moved when their widths change
   and nothing else does. */
static void amui_share_beat(void)
{
    static int was_all;
    static int was_left;
    int left;
    int all;

    if (amui.side_on || amui.state->mode != TG_GUI_MODE_CHAT ||
        !amui_data(amui.chat)->shown) {
        was_all = 0;
        return;
    }
    left = _width(amui.left);
    all = left + _width(amui.right);
    if (all == was_all && left != was_left && all > 0) {
        amui.share = (int)((long)left * 1000L / all);
        amui.share_new = 1;
    }
    was_all = all;
    was_left = left;
}

/* What comes and what is shown of the pictures. */
static void amui_look_pictures(void)
{
    tg_gui_session_set_avatars(amui.set.faces);
    dv_pictures_rules(amui.set.faces, loads_photos(loads_kind(amui.state)));
    dv_pages_show(amui.set.pages);
    dv_faces_large(packs_large());
    moves_loop(packs_loop());
}

/* The photos come by themselves in chats of one kind, and not in those of
   another: 1 = the open one is of such another. */
static int amui_look_kind(void)
{
    if (dv_pictures_loads() == loads_photos(loads_kind(amui.state))) {
        return 0;
    }
    dv_pictures_rules(amui.set.faces, loads_photos(loads_kind(amui.state)));
    return 1;
}

static void amui_look_load(void)
{
    static char line[WALLS_LINES];
    FILE *f = fopen(AMUI_LOOK_FILE, "r");

    amui.share = 380;
    amui.set.faces = amui.set.pages = 1;
    loads_begin();
    habits_begin();
    packs_begin();
    walls_begin();
    amui.set.stories = 1;
    while (f != 0 && fgets(line, sizeof(line), f) != 0) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strcmp(line, "night=on") == 0) {
            amui.set.theme = DV_NIGHT;
        } else if (strncmp(line, "theme=", 6U) == 0) {
            int theme = atoi(line + 6);

            amui.set.theme = theme > 0 && theme < DV_THEMES ? theme : DV_DAY;
        } else if (strcmp(line, "faces=off") == 0) {
            amui.set.faces = 0;
        } else if (strcmp(line, "archive=menu") == 0) {
            amui.state->archive_away = 1;
        } else if (loads_read(line) || habits_read(line) ||
                   heard_read(line) || packs_line(line) ||
                   walls_line(line)) {
            continue;
        } else if (strcmp(line, "pages=off") == 0) {
            amui.set.pages = 0;
        } else if (strcmp(line, "stories=off") == 0) {
            amui.set.stories = 0;
        } else if (strcmp(line, "beacon=on") == 0) {
            amui.beacon = 1;
        } else if (strncmp(line, "leave=", 6U) == 0) {
            tongue_left_read(line + 6);
        } else if (strncmp(line, "accent=", 7U) == 0) {
            int tint = atoi(line + 7);

            amui.set.tint = tint > 0 && tint < DV_TINTS ? tint : 0;
        } else if (strncmp(line, "photos=", 7U) == 0) {
            long edge = atol(line + 7);

            (void)viewer_edge(edge > 0L && edge <= 2560L ? edge : 0L);
        } else if (strncmp(line, "place=", 6U) == 0) {
            if (sscanf(line + 6, "%d %d %d %d", &amui.place[0],
                       &amui.place[1], &amui.place[2],
                       &amui.place[3]) != 4 ||
                amui.place[0] < 0 || amui.place[1] < 0 ||
                amui.place[2] < 100 || amui.place[3] < 100) {
                amui.place[2] = 0;
            }
        } else if (strncmp(line, "list=", 5U) == 0) {
            int share = atoi(line + 5);

            if (share >= 100 && share <= 900) {
                amui.share = share;
            }
        }
    }
    if (f != 0) {
        fclose(f);
    }
    amui_look_pictures();
    voice_pace(heard_pace(0));
    tune_pace(heard_pace(1));
    dv_theme(amui.set.theme);
    dv_accent(amui.set.tint);
    walls_start();
    dv_backdrop_free(&amui.history.backdrop);
}

/* ---- The main menu ---- */

/* `text` without the dots that say a requester follows. */
static void amui_menu_add(int id, int icon, int apart, const char *text)
{
    dv_menu_item *item = &amui.items.item[amui.items.count++];
    unsigned long n;

    item->id = id;
    item->icon = icon;
    item->apart = apart;
    item->turns = 0;
    item->face = 0;
    item->love = id == AMUI_DO_SUPPORT;
    tg_gui_window_copy(item->text, sizeof(item->text), text);
    n = (unsigned long)strlen(item->text);
    while (n > 0UL && item->text[n - 1UL] == '.') {
        item->text[--n] = '\0';
    }
}

/* The accounts, one alone too, and the way to one more. */
static void amui_menu_accounts(void)
{
    char name[ACCOUNTS_NAME];
    int count = accounts_count();
    int k;

    for (k = 0; k < (count > 0 ? count : 1); ++k) {
        int number = count > 0 ? accounts_number(k) : accounts_now();
        dv_menu_item *item = &amui.items.item[amui.items.count];

        name[0] = '\0';
        if (number == accounts_now()) {
            tg_gui_window_copy(name, sizeof(name), amui.items.name);
        } else {
            tg_gui_driver_text_from_utf8(name, sizeof(name),
                                         accounts_name(k));
        }
        if (name[0] == '\0') {
            sprintf(name, "%s %d", TG_APP_NAME, number);
        }
        amui_menu_add(AMUI_DO_ACCOUNT + number, DV_ICON_PERSON, 0, name);
        item->face = 1;
        item->on = number == accounts_now();
        item->color = item->on ? amui.items.color : number;
        item->initials[0] = name[0];
        item->initials[1] = item->on ? amui.items.initials[1] : '\0';
        item->initials[2] = '\0';
    }
    if (count < ACCOUNTS_MAX) {
        dv_menu_item *item = &amui.items.item[amui.items.count];

        amui_menu_add(AMUI_DO_ANOTHER, DV_ICON_PERSON, 0,
                      TG_STR(MSG_W_ADD_ACCOUNT));
        item->face = 1;
        item->on = 0;
        item->color = 5;
        strcpy(item->initials, "+");
    }
}

static void amui_menu_fill(void)
{
    int elsewhere = amui.state->in_search || tg_gui_session_archive_view() ||
                    tg_gui_session_community_view() != 0;

    amui.items.count = 0;
    if (amui.items.open) {
        amui_menu_accounts();
    }
    amui_menu_add(AMUI_DO_PROFILE, DV_ICON_NAMED, amui.items.open,
                  TG_STR(MSG_RQ_MY_PROFILE));
    amui_menu_add(AMUI_DO_GROUP, DV_ICON_PEOPLE, 1,
                  TG_STR(MSG_MENU_NEW_GROUP));
    amui_menu_add(AMUI_DO_CHANNEL, DV_ICON_CHANNEL, 0,
                  TG_STR(MSG_MENU_NEW_CHANNEL));
    amui_menu_add(AMUI_DO_STORY, DV_ICON_PHOTO, 0, TG_STR(MSG_M_STORY_NEW));
    amui_menu_add(AMUI_DO_CONTACTS, DV_ICON_PERSON, 0,
                  TG_STR(MSG_MENU_CONTACTS));
    amui_menu_add(AMUI_DO_NUMBER, DV_ICON_PERSON, 0,
                  TG_STR(MSG_X_NEW_CONTACT));
    amui_menu_add(AMUI_DO_CALLS, DV_ICON_PHONE, 0, TG_STR(MSG_W_MENU_CALLS));
    amui_menu_add(AMUI_DO_SAVED, DV_ICON_BOOKMARK, 0,
                  TG_STR(MSG_S_SAVED_MESSAGES));
    amui_menu_add(AMUI_DO_DOWNLOADS, DV_ICON_SAVE, 0, saves_title());
    if (elsewhere) {
        amui_menu_add(AMUI_DO_CHATS, DV_ICON_CHATS, 0,
                      TG_STR(MSG_G_BACK_TO_CHATS));
    } else {
        amui_menu_add(AMUI_DO_ARCHIVE, DV_ICON_ARCHIVE, 0,
                      TG_STR(MSG_MENU_ARCHIVE));
    }
    amui_menu_add(AMUI_DO_SETTINGS, DV_ICON_GEAR, 0,
                  TG_STR(MSG_MENU_SETTINGS));
    amui_menu_add(AMUI_DO_NIGHT, DV_ICON_MOON, 0, AMUI_TEXT_NIGHT);
    amui.items.item[amui.items.count - 1].turns = 1;
    amui.items.item[amui.items.count - 1].on =
        amui.set.theme == DV_NIGHT;
    amui_menu_add(AMUI_DO_HELP, DV_ICON_BOOK, 1, TG_STR(MSG_MENU_HELP));
    amui_menu_add(AMUI_DO_SUPPORT, DV_ICON_HEART, 0,
                  TG_STR(MSG_MENU_SUPPORT));
    amui_menu_add(AMUI_DO_ABOUT, DV_ICON_INFO, 0, TG_STR(MSG_MENU_ABOUT));
    amui_menu_add(AMUI_DO_LOGOUT, DV_ICON_LEAVE, 0, TG_STR(MSG_MENU_LOGOUT));
    amui_menu_add(AMUI_DO_QUIT, DV_ICON_CLOSE, 0, TG_STR(MSG_MENU_QUIT));
}

/* Who is signed in: asked once, when the menu is first opened. */
static void amui_menu_profile(void)
{
    static char first[96];
    static char last[96];
    static char about[600];
    dv_menu *m = &amui.items;

    if (amui.profile_read || !tg_gui_session_is_open()) {
        return;
    }
    amui.busy = 1;
    if (tg_gui_session_profile(first, sizeof(first), last, sizeof(last),
                               about, sizeof(about), stdout) == 0) {
        amui.profile_read = 1;
        tg_gui_window_copy(m->name, sizeof(m->name), first);
        m->initials[0] = first[0];
        m->initials[1] = last[0];
        m->id_hi = tg_gui_session_profile_more()->id_hi;
        m->id_lo = tg_gui_session_profile_more()->id_lo;
        m->color = 4;
        if (last[0] != '\0' &&
            strlen(first) + strlen(last) + 2U < sizeof(m->name)) {
            strcat(m->name, " ");
            strcat(m->name, last);
        }
        accounts_signed(tg_locale_utf8(m->name));
        amui_redraw(amui.menu);
    }
    amui.busy = 0;
}

static void amui_contacts(void)
{
    static dv_list_head head;
    static char title[32];
    int n;

    if (!tg_gui_session_is_open()) {
        return;
    }
    amui_search_end();
    if (tg_gui_session_archive_view()) {
        tg_gui_session_set_archive_view(0);
    }
    amui_status(TG_STR(MSG_ST_READING_YOUR_CONTACTS));
    amui.busy = 1;
    n = tg_gui_session_contacts_run(stdout);
    amui.busy = 0;
    if (n > 0) {
        amui_results(1);
        column_plain(title, sizeof(title), TG_STR(MSG_MENU_CONTACTS));
        head.row = 0;
        head.text = title;
        head.more = TG_STR(MSG_X_NEW_CONTACT);
        dv_list_heads(&head, 1);
    }
    amui_status(n > 0   ? ""
                : n < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                        : TG_STR(MSG_ST_THIS_ACCOUNT_HAS_NO));
}

static void amui_archive(int on)
{
    int n;

    if (!tg_gui_session_is_open()) {
        return;
    }
    amui_search_end();
    amui_data(amui.list)->scroll = 0;
    if (!on) {
        tg_gui_session_set_archive_view(0);
        tg_gui_session_set_community_view(0);
        tg_gui_session_refresh_chats();
        amui_status("");
        return;
    }
    if (tg_gui_session_archived_count() > 0) { /* the ones known, at once */
        tg_gui_session_set_archive_view(1);
        amui_redraw_all();
    }
    amui_status(TG_STR(MSG_ST_READING_THE_ARCHIVE));
    amui.busy = 1;
    n = tg_gui_session_archive_refresh(stdout);
    amui.busy = 0;
    if (n < 0) {
        n = tg_gui_session_archived_count();
    }
    tg_gui_session_set_archive_view(n > 0);
    amui_status(n > 0 ? "" : TG_STR(MSG_ST_THE_ARCHIVE_IS_EMPTY));
}

/* 1 = logged out: the window closes. */
static int amui_log_out(void)
{
    if (!amui_login_ask(0, TG_STR(MSG_LOGOUT_TITLE), TG_STR(MSG_LOGOUT_BODY),
                        TG_STR(MSG_LOGOUT_BUTTONS))) {
        return 0;
    }
    amui_status(TG_STR(MSG_LOGOUT_LOGGING_OUT));
    amui.busy = 1;
    if (tg_gui_session_log_out(stdout) == 0) {
        return 1;
    }
    amui.busy = 0;
    if (amui_login_ask(0, TG_STR(MSG_LOGOUT_TITLE),
                       TG_STR(MSG_LOGOUT_OFFLINE_BODY),
                       TG_STR(MSG_LOGOUT_OFFLINE_BUTTONS))) {
        tg_gui_session_log_out_local();
        return 1;
    }
    amui_status(TG_STR(MSG_LOGOUT_FAILED));
    return 0;
}

static void amui_popup_close(void);

/* Telegram has closed the session for good: said once, with the new login
   on offer. 1 = the window closes, the next start asks for the number. */
static int amui_session_closed(void)
{
    static char text[480];

    amui.closed_asked = 1;
    amui_popup_close();
    tg_locale_format(text, sizeof(text),
                     TG_STR(MSG_ST_TELEGRAM_HAS_CLOSED_THIS_SESSION),
                     tg_gui_session_closed_reason());
    if (!amui_login_ask(0, TG_STR(MSG_RQ_SESSION_CLOSED), text,
                        TG_STR(MSG_RQ_LOG_IN_AGAIN_LATER))) {
        amui_status(TG_STR(MSG_ST_SESSION_CLOSED_RESTART_AMIGRAM_TO));
        return 0;
    }
    if (tg_gui_session_closed_put_aside() == 0) {
        accounts_out();
        return 1;
    }
    amui_status(TG_STR(MSG_ST_MOVE_TELEGRAM_AUTH_BIN_AWAY));
    return 0;
}

static void amui_update(int ask);

static int amui_ask_about(Object *over, const char *version,
                          const char *newer, const char *body,
                          const char *text, const char *answers);

/* The day it was built: "2026-12-26". */
static void amui_built(char out[16])
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static const char date[] = __DATE__; /* "Dec 26 2026" */
    int k;

    for (k = 0; k < 11 && memcmp(months + 3 * k, date, 3U) != 0; ++k) {
    }
    sprintf(out, "%.4s-%02d-%02d", date + 7, k + 1, atoi(date + 4));
}

static void amui_about(void)
{
    static char body[1400];
    static char text[1800]; /* all of it, for a plain requester */
    const char *newer = tg_gui_session_update_newer();
    int offer = newer[0] != '\0' && tg_gui_session_update_can_install();
    char out[200];
    char answers[120];
    char version[64];
    char built[16];
    char *end;
    int pick;

    out[0] = '\0';
    if (offer) {
        tg_locale_format(out, sizeof(out), TG_STR(MSG_ABOUT_NEWER_UPDATE),
                         newer, TG_VERSION);
    }
    amui_built(built);
    sprintf(version, "%s (%s)", TG_VERSION_SHOWN, built);
    dv_about_text(body, sizeof(body), TG_STR(MSG_ABOUT_BODY),
                  TG_STR(MSG_X_ABOUT_THANKS));
    tg_locale_format(text, sizeof(text), "%s%s %s\n\n%s", out, TG_APP_TITLE,
                     version, body);
    end = strchr(out, '\n'); /* the button says the rest */
    if (end != 0) {
        *end = '\0';
    }
    tg_locale_format(answers, sizeof(answers), "%s|%s", TG_STR(MSG_G_OPEN),
                     offer ? TG_STR(MSG_RQ_UPDATE_OK) : TG_STR(MSG_RQ_OK));
    pick = amui_ask_about(amui.window, version, offer ? out : 0, body, text,
                          answers);
    if (pick == 1) {
        tg_gui_open_web(amui.state, TG_GUI_SOURCES_URL);
        amui_toast(amui.state->status); /* the title would keep it */
        amui.state->status[0] = '\0';
    } else if (pick == 2 && offer) {
        amui_update(0);
    }
}

/* The manual in its drawer, in MultiView: in the language of the
   program, or the English one. */
static void amui_help(void)
{
    static const char *const manual[][2] = {
        {"italian", "Manuale-IT"},   {"dansk", "Manual-DA"},
        {"deutsch", "Manual-DE"},    {"espanol", "Manual-ES"},
        {"francais", "Manual-FR"},   {"nederlands", "Manual-NL"},
        {"norsk", "Manual-NO"},      {"polski", "Manual-PL"},
        {"portugues", "Manual-PT"},  {"suomi", "Manual-FI"},
        {"svenska", "Manual-SV"},    {"", "Manual-EN"}};
    char want[48];
    int k;

    if (!tg_locale_wanted(0, want, sizeof(want))) {
        want[0] = '\0';
    }
    for (k = 0; k < (int)(sizeof(manual) / sizeof(manual[0])); ++k) {
        char path[256];
        BPTR lock;

        if (strncmp(want, manual[k][0], strlen(manual[k][0])) != 0) {
            continue;
        }
        sprintf(path, "PROGDIR:Manual/%s.guide", manual[k][1]);
        lock = Lock((CONST_STRPTR)path, SHARED_LOCK);
        if (lock != 0) { /* MultiView has a PROGDIR: of its own */
            int named = NameFromLock(lock, (STRPTR)path, sizeof(path));

            UnLock(lock);
            if (named &&
                tg_gui_open_player("SYS:Utilities/MultiView", path)) {
                return;
            }
        }
    }
    amui_later(AMUIM_Edit, AMUI_EDIT_HOW); /* no manual: the keys at least */
}

/* Patreon, GitHub Sponsors or Ko-fi, in the browser. */
static void amui_support(void)
{
    const char *answers = TG_STR(MSG_RQ_PATREON_KO_FI_CLOSE);
    int pick = amui_ask_love(amui.window, TG_STR(MSG_RQ_SUPPORT_DEVELOPMENT),
                             TG_STR(MSG_SUPPORT_TEXT), answers);

    if (pick >= 1 && pick <= 3) {
        tg_gui_open_web(amui.state, pick == 1   ? TG_GUI_SUPPORT_URL
                                    : pick == 2 ? TG_GUI_SUPPORT_GITHUB_URL
                                                : TG_GUI_SUPPORT_KOFI_URL);
        amui_toast(amui.state->status); /* the title would keep it */
        amui.state->status[0] = '\0';
    }
}

static void amui_form_open(int what);

static void amui_story_new(void);

static void amui_menu_do(int what)
{
    if (amui.busy || amui.state->mode != TG_GUI_MODE_CHAT) {
        return;
    }
    if (what == 0 && !amui.menu_open) {
        amui.items.open = 0;
        amui_data(amui.menu)->scroll = 0;
        amui_menu_fill();
        amui_lists_page(1);
        amui_menu_profile();
        return;
    }
    if (what == AMUI_DO_ACCOUNTS) {
        amui.items.open = !amui.items.open;
        amui_menu_fill();
        amui_redraw(amui.menu);
        return;
    }
    amui_lists_page(0);
    switch (what) {
    case AMUI_DO_PROFILE:
        amui_menu_profile();
        amui_form_open(AMUI_FORM_PROFILE);
        break;
    case AMUI_DO_CONTACTS:
        amui_contacts();
        break;
    case AMUI_DO_NUMBER:
        amui_form_open(AMUI_FORM_NUMBER);
        break;
    case AMUI_DO_CALLS:
        amui_calls();
        break;
    case AMUI_DO_SAVED:
        amui_archive(0);
        amui_open_index(TG_GUI_SAVED_PEER_INDEX);
        break;
    case AMUI_DO_ARCHIVE:
        amui_archive(1);
        break;
    case AMUI_DO_CHATS:
        amui_archive(0);
        break;
    case AMUI_DO_SETTINGS:
        amui_later(AMUIM_Settings, 0);
        break;
    case AMUI_DO_DOWNLOADS:
        amui_later(AMUIM_Settings, SAVES_PAGE);
        break;
    case AMUI_DO_GROUP:
        amui_form_open(AMUI_FORM_GROUP);
        break;
    case AMUI_DO_CHANNEL:
        amui_form_open(AMUI_FORM_CHANNEL);
        break;
    case AMUI_DO_STORY:
        amui_story_new();
        break;
    case AMUI_DO_NIGHT:
        /* from the colours of a Workbench it goes to the night too */
        amui_theme_set(amui.set.theme == DV_NIGHT ? DV_DAY : DV_NIGHT);
        break;
    case AMUI_DO_HELP:
        amui_help();
        break;
    case AMUI_DO_SUPPORT:
        amui_support();
        break;
    case AMUI_DO_ABOUT:
        amui_about();
        break;
    case AMUI_DO_LOGOUT:
        if (!amui_log_out()) {
            break;
        }
        accounts_out();
        DoMethod(amui.app, MUIM_Application_ReturnID,
                 MUIV_Application_ReturnID_Quit);
        return;
    case AMUI_DO_ANOTHER:
        if (accounts_add()) {
            DoMethod(amui.app, MUIM_Application_ReturnID,
                     MUIV_Application_ReturnID_Quit);
            return;
        }
        break;
    case AMUI_DO_QUIT:
        DoMethod(amui.app, MUIM_Application_ReturnID,
                 MUIV_Application_ReturnID_Quit);
        return;
    default:
        if (what > AMUI_DO_ACCOUNT &&
            what != AMUI_DO_ACCOUNT + accounts_now() &&
            accounts_choose(what - AMUI_DO_ACCOUNT)) {
            DoMethod(amui.app, MUIM_Application_ReturnID,
                     MUIV_Application_ReturnID_Quit);
            return;
        }
        break;
    }
    amui_redraw_all();
}

/* ---- The menu of a message ---- */

static void amui_edit_do(int what);
static void amui_menu_profile(void);

static void amui_popup_close(void)
{
    Object *window = amui.popup;

    if (window != 0) {
        amui.popup = 0;
        amui.state->ctx_visible = 0;
        SetAttrs(window, MUIA_Window_Open, FALSE, TAG_DONE);
        DoMethod(amui.app, OM_REMMEMBER, (ULONG)window);
        MUI_DisposeObject(window);
    }
}

static Object *amui_view_new(int kind, int icon);
static void amui_open_chat(int row);
static void amui_set_choose(int what);
static void amui_set_open(int page);
static int amui_folder_ask(const char *text);
static void amui_folders_moved(void);
static void amui_manage(void);
static int amui_pin_row(int row);
static int amui_carry_row(int row);
static void amui_pin_shift(amui_view *v, int to);

/* amui.actions in a window of its own at popup_x, popup_y, whole on the
   screen. It goes when something else is clicked. */
static void amui_popup_show(void)
{
    struct Screen *screen = 0;
    amui_paint paint;
    dv_canvas c;
    int x = amui.popup_x;
    int y = amui.popup_y;

    amui_canvas(&c, &paint, 0);
    dv_popup_measure(&c, &amui.actions);
    GetAttr(MUIA_Window_Screen, amui.window, (ULONG *)&screen);
    x -= amui.popup_left ? amui.actions.w : 0;
    y -= amui.popup_up ? amui.actions.h + 4 : 0;
    amui.popup_up = 0;
    if (screen != 0) {
        x = x + amui.actions.w > screen->Width ? x - amui.actions.w : x;
        y = y + amui.actions.h > screen->Height
                ? screen->Height - amui.actions.h
                : y;
    }
    ++amui.popup_no;
    amui.popup = MUI_NewObject(
        MUIC_Window, MUIA_Window_LeftEdge, x < 0 ? 0 : x, MUIA_Window_TopEdge,
        y < 0 ? 0 : y, MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget,
        FALSE, MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject, (ULONG)amui_view_new(AMUI_POPUP, 0),
        TAG_DONE);
    if (amui.popup == 0) {
        amui.state->ctx_visible = 0;
        return;
    }
    DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.popup);
    SetAttrs(amui.popup, MUIA_Window_Open, TRUE, TAG_DONE);
    DoMethod(amui.popup, MUIM_Notify, MUIA_Window_Activate, FALSE,
             (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Popup, -amui.popup_no);
}

/* The reactions this chat takes: the first few and an arrow, or all. */
static void amui_popup_reactions(int all)
{
    static const char *labels[TG_GUI_CTX_ITEMS_MAX];
    static int ids[TG_GUI_CTX_ITEMS_MAX];
    tg_gui_state *s = amui.state;
    const tg_reactions *have = &s->messages[s->ctx_msg].reactions;
    dv_popup *p = &amui.actions;
    int n;
    int k;
    int i;

    s->react_all = 1;
    s->ctx_react = 1;
    n = tg_gui_context_items(s, labels, ids);
    s->ctx_react = 0;
    p->reacts = 0;
    for (k = 0; k < n; ++k) {
        unsigned long cp =
            tg_gui_react_choice_at(s, ids[k] - TG_GUI_CTX_REACTION_FIRST);

        if (!all && n > AMUI_STRIP && k == AMUI_STRIP - 1) {
            p->react[p->reacts] = 0UL; /* the arrow */
            p->chosen[p->reacts++] = 0;
            break;
        }
        p->react[p->reacts] = cp;
        p->chosen[p->reacts] = 0;
        for (i = 0; i < (int)have->count; ++i) {
            if (have->items[i].chosen &&
                tg_reaction_codepoint(&have->items[i]) == cp) {
                p->chosen[p->reacts] = 1;
            }
        }
        ++p->reacts;
    }
    if (all && amui.react_any && tg_gui_session_premium() &&
        p->reacts < TG_GUI_REACT_CHOICES_MAX) {
        p->react[p->reacts] = DV_POPUP_OWN;
        p->chosen[p->reacts++] = 0;
    }
}

/* What the menu offers of all a message can do, in Telegram Desktop's
   order; the rest waits for its own place in this window. */
static const struct {
    int id;
    int icon;
} amui_does[] = {{TG_GUI_CTX_REPLY, DV_ICON_REPLY},
                 {TG_GUI_CTX_EDIT, DV_ICON_EDIT},
                 {TG_GUI_CTX_POLL_RETRACT, DV_ICON_BACK},
                 {TG_GUI_CTX_POLL_VOTERS, DV_ICON_CHECKS},
                 {TG_GUI_CTX_POLL_STOP, DV_ICON_CLOSE},
                 {TG_GUI_CTX_MSG_PIN, DV_ICON_PIN},
                 {TG_GUI_CTX_FILE_PLAY, DV_ICON_PLAY},
                 {TG_GUI_CTX_FILE_OPEN, DV_ICON_FILE},
                 {TG_GUI_CTX_FILE_SHOW, DV_ICON_FOLDER},
                 {TG_GUI_CTX_DOWNLOAD, DV_ICON_SAVE},
                 {TG_GUI_CTX_SAVE_PHOTO, DV_ICON_SAVE},
                 {TG_GUI_CTX_RESEND, DV_ICON_SEND},
                 {TG_GUI_CTX_COPY, DV_ICON_COPY},
                 {TG_GUI_CTX_TRANSLATE, DV_ICON_TRANSLATE},
                 {TG_GUI_CTX_FORWARD_TO, DV_ICON_FORWARD},
                 {TG_GUI_CTX_FORWARD_SAVED, DV_ICON_BOOKMARK},
                 {TG_GUI_CTX_MSG_SENDER, DV_ICON_CHATS},
                 {TG_GUI_CTX_HIDE, DV_ICON_HIDE},
                 {TG_GUI_CTX_DELETE, DV_ICON_DELETE},
                 {TG_GUI_CTX_SELECT, DV_ICON_SELECT},
                 {TG_GUI_CTX_WHO_READ, DV_ICON_CHECKS},
                 {TG_GUI_CTX_WHO_REACTED, DV_ICON_SMILES}};

static void amui_photo_want(unsigned long hi, unsigned long lo);
static void amui_photo_wanted(void);
static void amui_files_next(void);

/* The photos and files among the messages selected, saved or only counted. */
static int amui_picks_save(int now)
{
    static unsigned long ids[TG_GUI_MAX_MESSAGES];
    const tg_gui_state *s = amui.state;
    int count = tg_gui_pick_ids(s, ids, TG_GUI_MAX_MESSAGES, TG_GUI_PICK_ALL);
    int n = 0;
    int i;
    int k;

    for (i = 0; i < s->message_count; ++i) {
        const tg_gui_message *m = &s->messages[i];

        for (k = 0; k < count && ids[k] != m->id; ++k) {
            ;
        }
        if (k == count || m->id == 0UL) {
            continue;
        }
        if (m->has_document && m->resend_kind != 1) {
            ++n;
            if (now && !files_add(&amui.wanted, m->id, 0)) {
                break; /* no room for more */
            }
        } else if ((m->photo_id_hi | m->photo_id_lo) != 0UL &&
                   !m->photo_is_link) {
            ++n;
            if (now) {
                amui_photo_want(m->photo_id_hi, m->photo_id_lo);
            }
        }
    }
    return n;
}

/* The menu while messages are being selected: about them all. */
static void amui_pick_menu(void)
{
    static const int icons[4] = {DV_ICON_COPY, DV_ICON_FORWARD,
                                 DV_ICON_DELETE, DV_ICON_CLOSE};
    dv_popup *p = &amui.actions;
    int files = amui_picks_save(0) > 0;
    int k;

    for (k = 0; k < 4; ++k) {
        p->item[k].id = k == 0 ? AMUI_PICKS_COPY : DV_HEADER_FORWARD + k - 1;
        p->item[k].icon = icons[k];
        tg_gui_window_copy(p->item[k].text, sizeof(p->item[k].text),
                           k == 0   ? AMUI_TEXT_COPY_PICKS
                           : k == 1 ? TG_STR(MSG_G_SEL_FORWARD)
                           : k == 2 ? TG_STR(MSG_G_SEL_DELETE)
                                    : TG_STR(MSG_W_CANCEL));
    }
    p->count = 4;
    if (files) { /* before the last */
        p->item[4] = p->item[3];
        p->item[3] = p->item[2];
        p->item[2].id = AMUI_PICKS_SAVE;
        p->item[2].icon = DV_ICON_SAVE;
        tg_gui_window_copy(p->item[2].text, sizeof(p->item[2].text),
                           TG_STR(MSG_M_SAVE_PICKED));
        p->count = 5;
    }
    p->reacts = 0;
    amui.popup_what = AMUI_POPUP_PICK;
    amui.popup_left = 0;
    amui_popup_show();
}

/* What a sticker or a GIF of a message can have done to it. */
static void amui_message_sticker(const tg_gui_message *m)
{
    int faved;

    if (m->resend_kind == 2) {
        amui_chat_item(AMUI_GIF_KEEP, DV_ICON_GIF, TG_STR(MSG_X_GIF_KEEP));
        return;
    }
    amui.busy = 1; /* asked once */
    faved = tg_gui_session_sticker_faved(m->photo_id_hi, m->photo_id_lo,
                                         stdout);
    amui.busy = 0;
    amui_chat_item(AMUI_STICKER_SET, DV_ICON_SMILE,
                   TG_STR(MSG_X_STICKER_SET));
    amui_chat_item(faved ? AMUI_STICKER_DROP : AMUI_STICKER_KEEP,
                   DV_ICON_STAR, faved ? TG_STR(MSG_X_UNFAVOURITE)
                                       : TG_STR(MSG_X_FAVOURITE));
}

static void amui_context(int mi)
{
    static const char *labels[TG_GUI_CTX_ITEMS_MAX];
    static int ids[TG_GUI_CTX_ITEMS_MAX];
    static tg_reactions_allowed allowed;
    tg_gui_state *s = amui.state;
    dv_popup *p = &amui.actions;
    dv_card card;
    int reactions = 0;
    int copies = 0; /* it has a photo that may be kept */
    int fixed;      /* it has no words to change */
    int n;
    int k;
    int i;

    amui_popup_close();
    if (amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    if (s->pick_mode) {
        amui_pick_menu();
        return;
    }
    if (!tg_gui_frontend_message_menu(s, mi)) {
        return;
    }
    n = tg_gui_context_items(s, labels, ids);
    fixed = s->messages[mi].poll_id_hi != 0UL ||
            s->messages[mi].poll_id_lo != 0UL ||
            dv_card_read(&s->messages[mi], &card) != DV_CARD_NONE;
    p->count = 0;
    for (k = 0; k < (int)(sizeof(amui_does) / sizeof(amui_does[0])); ++k) {
        for (i = 0; i < n && p->count < DV_POPUP_MAX; ++i) {
            reactions |= ids[i] == TG_GUI_CTX_REACT;
            if (ids[i] == amui_does[k].id &&
                (ids[i] != TG_GUI_CTX_EDIT || !fixed) &&
                (ids[i] != TG_GUI_CTX_SAVE_PHOTO ||
                 s->messages[mi].photo_is_link != TG_PHOTO_IS_MAP) &&
                (ids[i] != TG_GUI_CTX_TRANSLATE ||
                 (!tongue_stays(&s->messages[mi]) &&
                  amui.history.sel_id != s->messages[mi].id)) &&
                (ids[i] != TG_GUI_CTX_REPLY ||
                 amui.wide_does == AMUI_WIDE_NONE)) {
                dv_menu_item *item = &p->item[p->count++];

                copies |= ids[i] == TG_GUI_CTX_SAVE_PHOTO;
                item->id = ids[i];
                item->icon = ids[i] == TG_GUI_CTX_MSG_PIN && s->ctx_msg_pinned
                                 ? DV_ICON_UNPIN
                                 : amui_does[k].icon;
                tg_gui_window_copy(item->text, sizeof(item->text), labels[i]);
                if (ids[i] == TG_GUI_CTX_COPY &&
                    s->messages[mi].id == amui.history.sel_id) {
                    tg_gui_window_copy(item->text, sizeof(item->text),
                                       AMUI_TEXT_COPY_PART);
                }
                if (ids[i] == TG_GUI_CTX_DOWNLOAD &&
                    amui.history.files.state[mi] >= DV_FILE_WAITS) {
                    item->icon = DV_ICON_CLOSE; /* it is on its way */
                    tg_gui_window_copy(item->text, sizeof(item->text),
                                       TG_STR(MSG_W_CANCEL));
                }
            }
        }
        if (amui_does[k].id == TG_GUI_CTX_MSG_SENDER &&
            p->count < DV_POPUP_MAX && s->messages[mi].from_user &&
            !s->messages[mi].is_own && !s->messages[mi].is_system &&
            tg_gui_open_chat_row(s) != 0 &&
            tg_gui_open_chat_row(s)->is_group) {
            char whose[80];

            tg_locale_format(whose, sizeof(whose), TG_STR(MSG_M_FROM_S),
                             s->messages[mi].sender);
            amui_chat_item(AMUI_THEIRS, DV_ICON_SEARCH, whose);
        }
        if (amui_does[k].id == TG_GUI_CTX_SAVE_PHOTO && copies &&
            p->count < DV_POPUP_MAX) {
            amui_chat_item(AMUI_COPY_PHOTO, DV_ICON_PHOTO,
                           TG_STR(MSG_M_COPY_IMAGE));
        }
        if (amui_does[k].id == TG_GUI_CTX_COPY && p->count < DV_POPUP_MAX &&
            dv_is_file(&s->messages[mi])) {
            amui_chat_item(AMUI_COPY_FILE_NAME, DV_ICON_COPY,
                           TG_STR(MSG_M_COPY_FILE_NAME));
        }
        if (amui_does[k].id == TG_GUI_CTX_REPLY &&
            p->count < DV_POPUP_MAX && s->messages[mi].id != 0UL &&
            !s->messages[mi].is_system &&
            amui.wide_does != AMUI_WIDE_NONE &&
            !tg_gui_open_chat_is_self(s)) { /* it cannot be answered here */
            amui_chat_item(AMUI_REPLY_THERE, DV_ICON_REPLY,
                           TG_STR(MSG_M_REPLY_ELSEWHERE));
        }
        if (amui_does[k].id == TG_GUI_CTX_TRANSLATE &&
            p->count < DV_POPUP_MAX &&
            s->messages[mi].id != 0UL &&
            amui.history.sel_id == s->messages[mi].id) {
            amui_chat_item(AMUI_TRANSLATE_PART, DV_ICON_TRANSLATE,
                           TG_STR(MSG_M_TRANSLATE_PART));
        }
        if (amui_does[k].id == TG_GUI_CTX_TRANSLATE &&
            p->count < DV_POPUP_MAX && s->messages[mi].summary) {
            amui_chat_item(AMUI_SUMMARY, DV_ICON_BOOK, TG_STR(MSG_M_SUMMARY));
        }
        if (amui_does[k].id == TG_GUI_CTX_TRANSLATE &&
            p->count < DV_POPUP_MAX &&
            s->messages[mi].id != 0UL && !s->messages[mi].is_system &&
            tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) ==
                2) {
            amui_chat_item(AMUI_COPY_LINK, DV_ICON_LINK,
                           (s->channel & TG_GUI_CHANNEL_BROADCAST) != 0
                               ? TG_STR(MSG_M_COPY_LINK_POST)
                               : TG_STR(MSG_M_COPY_LINK_MESSAGE));
        }
        if (amui_does[k].id == TG_GUI_CTX_DELETE && !s->messages[mi].is_own &&
            !s->messages[mi].is_system && s->messages[mi].id != 0UL &&
            p->count < DV_POPUP_MAX &&
            (tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) ==
                 2 ||
             (tg_gui_open_chat_row(s) != 0 &&
              tg_gui_open_chat_row(s)->is_bot))) {
            amui_chat_item(AMUI_REPORT, DV_ICON_INFO, TG_STR(MSG_X_REPORT));
        }
        if (amui_does[k].id == TG_GUI_CTX_RESEND &&
            (s->messages[mi].resend_kind == 1 ||
             s->messages[mi].resend_kind == 2) &&
            (s->messages[mi].photo_id_hi != 0UL ||
             s->messages[mi].photo_id_lo != 0UL)) {
            amui_message_sticker(&s->messages[mi]);
        }
    }
    if (dv_card_read(&s->messages[mi], &card) == DV_CARD_TODO &&
        s->messages[mi].id != 0UL && tg_gui_session_premium()) {
        amui_chat_item(AMUI_TASKS_ADD, DV_ICON_CHECK,
                       TG_STR(MSG_X_TASKS_ADD));
    }
    if ((s->channel & (TG_GUI_CHANNEL_BROADCAST | TG_GUI_CHANNEL_COMMENTS)) ==
            TG_GUI_CHANNEL_BROADCAST &&
        !s->messages[mi].is_system && s->messages[mi].id != 0UL &&
        p->count < DV_POPUP_MAX &&
        tg_gui_session_stats_may(tg_gui_session_current_peer_index()) == 1) {
        amui_chat_item(AMUI_MESSAGE_STATS, DV_ICON_POLL, TG_STR(MSG_M_STATS));
    }
    amui.moderate_id = 0UL;
    if (!s->messages[mi].is_own && !s->messages[mi].is_system &&
        s->messages[mi].id != 0UL && tg_gui_open_chat_row(s) != 0 &&
        tg_gui_open_chat_row(s)->is_group && p->count < DV_POPUP_MAX) {
        unsigned long id = s->messages[mi].id;

        amui.busy = 1; /* asked of Telegram once for a chat */
        amui.moderate_may = tg_gui_session_moderate_may(id, stdout);
        amui.busy = 0;
        if (!tg_gui_context_follow(s) || (mi = s->ctx_msg) < 0) {
            return; /* it went meanwhile */
        }
        if (amui.moderate_may != 0) {
            amui.moderate_id = id;
            tg_gui_window_copy(amui.moderate_who, sizeof(amui.moderate_who),
                               s->messages[mi].sender);
            amui_chat_item(AMUI_MODERATE, DV_ICON_DELETE,
                           TG_STR(MSG_G_DELETE));
        }
    }
    amui.read_id = 0UL;
    if (s->messages[mi].is_own && !s->messages[mi].is_system &&
        s->messages[mi].id != 0UL && tg_gui_open_chat_row(s) != 0 &&
        !tg_gui_open_chat_row(s)->is_group &&
        !tg_gui_open_chat_row(s)->is_bot && !tg_gui_open_chat_is_self(s) &&
        s->messages[mi].id <= s->open_read_outbox_max &&
        s->messages[mi].day != 0UL && s->messages[mi].day + 7UL > s->today &&
        p->count < DV_POPUP_MAX) {
        dv_menu_item *item = &p->item[p->count++];

        item->id = AMUI_READ_WHEN;
        item->icon = DV_ICON_CHECKS;
        tg_locale_format(item->text, sizeof(item->text),
                         TG_STR(MSG_X_READ_WHEN), "...");
        amui.read_id = s->messages[mi].id; /* a beat asks */
    }
    p->reacts = 0;
    if (reactions &&
        tg_gui_session_current_peer_index() == TG_GUI_SAVED_PEER_INDEX &&
        !tg_gui_session_premium()) {
        reactions = 0; /* there they are tags, and Telegram says no */
    }
    if (reactions) {
        amui.busy = 1; /* asked of Telegram once for a chat */
        (void)tg_gui_session_allowed_reactions(&allowed, stdout);
        amui.busy = 0;
        amui.react_any = allowed.mode == TG_REACTIONS_ALLOW_ALL;
        if (tg_gui_react_set_choices(s, &allowed) ==
                TG_GUI_REACT_CHOICES_OK &&
            tg_gui_context_follow(s)) {
            amui_popup_reactions(0);
        }
    }
    amui.popup_what = AMUI_POPUP_MESSAGE;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_act_show(tg_gui_frontend_ui *ui, tg_gui_state *s)
{
    (void)ui;
    amui_toast(s->status);
}

static tg_gui_frontend_ui amui_act_ui = {0, amui_act_show, amui_login_ask};

/* Why Telegram did not do it: rc and why as the session gives them. */
static void amui_refused(int rc, const char *why)
{
    char line[TG_GUI_STATUS_MAX];

    if (rc == 1 && strncmp(why, "GIFT_SLUG_", 10U) == 0) {
        amui_toast(TG_STR(MSG_M_GIFT_GONE));
    } else if (rc == 1 && strcmp(why, "POLL_VOTE_REQUIRED") == 0) {
        amui_toast(TG_STR(MSG_ST_VOTE_FIRST_THEN_TELEGRAM_SAYS));
    } else if (rc == 1 && strcmp(why, "CHAT_TOO_BIG") == 0) {
        amui_toast(TG_STR(MSG_ST_WHO_READ_SMALL_GROUPS));
    } else if (rc == 1 && (strcmp(why, "MSG_TOO_OLD") == 0 ||
                           strcmp(why, "MESSAGE_TOO_OLD") == 0)) {
        amui_toast(TG_STR(MSG_ST_WHO_READ_ONE_WEEK));
    } else if (rc == 1) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                         why[0] != '\0' ? why
                                        : TG_STR(MSG_ST_NO_REASON_GIVEN));
        amui_toast(line);
    } else {
        amui_toast(rc == 3 ? TG_STR(MSG_ST_THERE_IS_NOBODY_TO_WRITE)
                           : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

#define AMUI_TELL_FACT (-1) /* no line of the menu asks for it */
#define AMUI_TELL_SUMMARY (-2)

/* What Telegram tells about a message, in a requester. */
static void amui_tell(int what, int mi)
{
    const tg_gui_message *m = &amui.state->messages[mi];
    unsigned long id = m->id;
    static char got[TG_GUI_MSG_TEXT_MAX];
    static char body[sizeof(got) + 320]; /* an emoticon outgrows its pair */
    char why[AMUI_WHY];
    const char *title;
    int rc;

    why[0] = '\0';
    if (what == TG_GUI_CTX_TRANSLATE) {
        title = TG_STR(MSG_G_TRANSLATE);
        rc = tg_gui_session_translate(id, got, sizeof(got), why, sizeof(why),
                                      stdout);
    } else if (what == AMUI_TELL_SUMMARY) {
        title = TG_STR(MSG_M_SUMMARY);
        rc = tg_gui_session_summary(id, got, sizeof(got), why, sizeof(why),
                                    stdout);
    } else if (what == AMUI_TELL_FACT) {
        title = TG_STR(MSG_M_FACT);
        rc = tg_gui_session_fact_check(id, got, sizeof(got), why,
                                       sizeof(why), stdout);
    } else if (what == TG_GUI_CTX_WHO_READ) {
        title = TG_STR(MSG_RQ_WHO_READ);
        rc = tg_gui_session_who_read(id, got, sizeof(got), why, sizeof(why),
                                     stdout);
    } else if (what == TG_GUI_CTX_POLL_VOTERS) {
        title = TG_STR(MSG_RQ_WHO_VOTED);
        rc = tg_gui_session_poll_voters(id, m->poll_id_hi, m->poll_id_lo,
                                        56UL, got, sizeof(got), why,
                                        sizeof(why), stdout);
    } else {
        title = TG_STR(MSG_G_WHO_REACTED);
        rc = tg_gui_session_reactors(id, 56UL, got, sizeof(got), why,
                                     sizeof(why), stdout);
    }
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    if (what != TG_GUI_CTX_TRANSLATE && what != AMUI_TELL_FACT &&
        what != AMUI_TELL_SUMMARY &&
        tg_gui_session_told_count() > 0) {
        m = &amui.state->messages[mi];
        told_begin(m->poll_id_hi, m->poll_id_lo);
        amui_set_open(what == TG_GUI_CTX_WHO_READ      ? TOLD_READ
                      : what == TG_GUI_CTX_POLL_VOTERS ? TOLD_VOTED
                                                       : TOLD_REACTED);
        return;
    }
    tg_gui_requester_text(body, sizeof(body), got, 30);
    (void)amui_login_ask(0, title, body, TG_STR(MSG_RQ_OK));
}

/* ---- A photo on the whole screen ---- */

/* The video that plays is closed; one that still arrives goes on doing so,
   and does not begin again when it is here. */
static void amui_cine_end(void)
{
    if (early_taken()) {
        files_mute(&amui.wanted, early_of());
        early_end();
    }
    cine_close();
}

static void amui_view_close(void)
{
    Object *window = amui.view_window;
    ULONG active = 0;

    if (window != 0) {
        amui.view_window = 0;
        amui.view = 0;
        GetAttr(MUIA_Window_Activate, window, &active);
        SetAttrs(window, MUIA_Window_Open, FALSE, TAG_DONE);
        DoMethod(amui.app, OM_REMMEMBER, (ULONG)window);
        MUI_DisposeObject(window);
        if (active) { /* the keyboard goes back to the chat */
            SetAttrs(amui.window, MUIA_Window_Activate, TRUE, TAG_DONE);
        }
    }
    amui_cine_end();
    viewer_free(&amui.photo);
}

/* What the whole screen shows of message mi: the video that was opened, or
   its picture. */
static void amui_view_set(int mi)
{
    if (amui.photo.gallery == 0 && amui.state->messages[mi].is_own) {
        amui_menu_profile();
    }
    if (cine_film() == 0) {
        viewer_set(&amui.photo, amui.state, mi, amui.items.name);
        amui.photo.look.mine =
            amui.state->messages[mi].is_own ||
            tg_gui_open_chat_is_self(amui.state) ||
            tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) ==
                0;
        return;
    }
    amui.photo.id = cine_message(); /* for the ones beside it */
    viewer_who(amui.state, mi, amui.items.name, amui.cine.name,
               sizeof(amui.cine.name), amui.cine.when);
    film_size(cine_film(), &amui.cine.film_w, &amui.cine.film_h);
    amui.cine.now = 0UL;
    amui.cine.length = cine_length();
    amui.cine.until = film_until(cine_film());
    amui.cine.held = 0;
    amui.cine.volume = cine_volume();
    amui.cine.prev = viewer_beside(&amui.photo, amui.state, -1) >= 0;
    amui.cine.next = viewer_beside(&amui.photo, amui.state, 1) >= 0;
    dv_cine_place(&amui.cine, amui.view_w, amui.view_h);
}

static void amui_view_open(int mi)
{
    struct Screen *screen = 0;

    GetAttr(MUIA_Window_Screen, amui.window, (ULONG *)&screen);
    if (screen == 0 || amui.view_window != 0) {
        return;
    }
    amui.view_w = screen->Width;
    amui.view_h = screen->Height;
    amui_view_set(mi);
    amui.view = amui_view_new(AMUI_VIEW, 0);
    amui.view_window = MUI_NewObject(
        MUIC_Window, MUIA_Window_LeftEdge, 0, MUIA_Window_TopEdge, 0,
        MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject, (ULONG)amui.view, TAG_DONE);
    if (amui.view_window == 0) {
        amui.view = 0;
        amui_cine_end();
        viewer_free(&amui.photo);
        return;
    }
    DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.view_window);
    SetAttrs(amui.view_window, MUIA_Window_Open, TRUE, TAG_DONE);
}

/* The file is kept as soon as it is here. */
/* A copy of the photo, with a word about it. 0 = it is on its way. */
static int amui_photo_keep(const viewer *of)
{
    char path[64];
    char kept[256];
    char line[TG_GUI_STATUS_MAX];
    int here = viewer_file(of, path, sizeof(path));

    if (here == 0) {
        return 0;
    }
    if (here > 0 && tg_gui_photo_save(path, of->photo_hi, of->photo_lo, kept,
                                      sizeof(kept))) {
        const char *name = strrchr(kept, '/');

        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SAVED_180S),
                         name != 0 ? name + 1 : kept);
        amui_toast(line);
    } else {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_SAVE_THAT_PHOTO));
    }
    return 1;
}

static void amui_view_save(void)
{
    amui.photo.saving = !amui_photo_keep(&amui.photo);
}

/* What is shown, as large as it came, for the other programs. */
/* The photo of a message, as large as it is here, on the clipboard. */
static void amui_copy_photo(const tg_gui_message *m)
{
    static const int kinds[] = {TG_GUI_PHOTO_KIND_FULL,
                                TG_GUI_PHOTO_KIND_LARGE,
                                TG_GUI_PHOTO_KIND_INLINE};
    unsigned long size = 0UL;
    unsigned char *form = 0;
    unsigned char *rgb = 0;
    char path[64];
    int ok;
    int w = 0;
    int h = 0;
    int k;

    for (k = 0; k < 3 && rgb == 0; ++k) {
        if (tg_gui_session_photo_cache_path(path, sizeof(path),
                                            m->photo_id_hi, m->photo_id_lo,
                                            kinds[k]) == 0) {
            rgb = dv_picture_whole(path, &w, &h);
        }
    }
    if (rgb != 0) {
        form = ilbm_make(rgb, w, h, &size);
        free(rgb);
    }
    ok = form != 0 && tg_gui_clip_write_form(form, size);
    free(form);
    amui_toast(ok ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                  : TG_STR(MSG_ST_COPY_FAILED));
}

static void amui_view_copy(void)
{
    const dv_view *look = &amui.photo.look;
    unsigned long size = 0UL;
    unsigned char *form;
    int ok;

    if (look->rgb == 0 || look->film) {
        return;
    }
    form = ilbm_make(look->rgb, look->rgb_w, look->rgb_h, &size);
    ok = form != 0 && tg_gui_clip_write_form(form, size);
    free(form);
    amui_toast(ok ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                  : TG_STR(MSG_ST_COPY_FAILED));
}

/* At every beat: what arrived of it, and of its neighbours. */
/* Whether one of our windows is the one in use, for the session: a chat in
   front of the user is read, and the account is online while one is. */
static void amui_in_front(void)
{
    tg_gui_state *s = amui.state;
    Object *windows[4];
    ULONG here = FALSE;
    int k;

    windows[0] = amui.window;
    windows[1] = amui.view_window;
    windows[2] = amui.popup;
    windows[3] = amui.tale_window;
    for (k = 0; k < 4 && !here; ++k) {
        if (windows[k] != 0) {
            GetAttr(MUIA_Window_Activate, windows[k], &here);
        }
    }
    if (here) { /* as an icon its window still says it is active */
        ULONG icon = FALSE;

        GetAttr(MUIA_Application_Iconified, amui.app, &icon);
        here = !icon;
    }
    s->notify_away = !here;
    s->transcript_scroll = amui_data(amui.chat)->scroll;
    if (here && !s->in_search && s->selected_chat >= 0 &&
        s->selected_chat < s->chat_count) {
        const tg_gui_chat *open = &s->chats[s->selected_chat];

        if (tg_gui_notify_count_for(s, open->peer_id_hi, open->peer_id_lo) >
            0) {
            tg_gui_notify_seen(s, open->peer_id_hi, open->peer_id_lo);
        }
    }
}

/* ---- News while the user is elsewhere ---- */

/* A window of the system's, not MUI's, which keeps all of its own shut while
   the program is an icon: when news matter most. */
static void amui_notice_close(void)
{
    if (amui.notice != 0) {
        CloseWindow(amui.notice);
        amui.notice = 0;
    }
}

static void amui_notice_paint(void)
{
    amui_paint paint;
    dv_canvas c;

    if (amui.notice != 0 && amui.font != 0) {
        SetDrMd(amui.notice->RPort, JAM1);
        amui_canvas(&c, &paint, amui.notice->RPort);
        c.clip_w = DV_NOTICE_W;
        c.clip_h = DV_NOTICE_H;
        dv_notice_paint(&c, &amui.note, 0, 0, amui.notice_over);
    }
}

/* What the mouse did on the card since the last look: DV_NOTICE_..., 0 =
   nothing. */
static int amui_notice_look(void)
{
    struct IntuiMessage *msg;
    int what = 0;
    int over;

    while ((msg = (struct IntuiMessage *)GetMsg(amui.notice->UserPort)) !=
           0) {
        if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTDOWN) {
            what = dv_notice_at(msg->MouseX, msg->MouseY);
        }
        ReplyMsg((struct Message *)msg);
    }
    over = dv_notice_at(amui.notice->MouseX, amui.notice->MouseY);
    if (over != amui.notice_over) {
        amui.notice_over = over;
        amui_notice_paint();
    }
    return what;
}

/* The card, at the bottom right of the screen the window is on. */
static void amui_notice_show(void)
{
    const tg_gui_state *s = amui.state;
    struct Screen *screen = 0;
    struct Screen *shared = 0;
    int person = 0;
    int k;

    if (amui.font == 0) {
        return;
    }
    tg_gui_notify_popup_text(s, amui.note.head, sizeof(amui.note.head),
                             amui.note.body, sizeof(amui.note.body));
    amui.note.dim = s->notify_mode != TG_GUI_NOTIFY_POPUP_TEXT ||
                    s->notify_last_text[0] == '\0';
    amui.notice_hi = amui.note.id_hi = s->notify_last_peer_hi;
    amui.notice_lo = amui.note.id_lo = s->notify_last_peer_lo;
    amui.note.color = 0;
    amui.note.initials[0] = amui.note.head[0];
    amui.note.initials[1] = '\0';
    for (k = 0; k < s->chat_count; ++k) {
        const tg_gui_chat *chat = &s->chats[k];

        if (chat->peer_id_hi == amui.notice_hi &&
            chat->peer_id_lo == amui.notice_lo) {
            amui.note.color = chat->avatar_color;
            person = !chat->is_group;
            tg_gui_window_copy(amui.note.initials,
                               sizeof(amui.note.initials), chat->initials);
            break;
        }
    }
    if (amui.beacon) {
        static char told[sizeof(amui.note.head) + sizeof(amui.note.body) + 3];
        unsigned long n;

        tg_gui_emoji_expand_pairs(told, sizeof(amui.note.head),
                                  amui.note.head);
        n = (unsigned long)strlen(told);
        told[n++] = ':';
        told[n++] = ' ';
        tg_gui_emoji_expand_pairs(told + n, sizeof(told) - n, amui.note.body);
        dv_plain_label(told + n);
        if (beacon_send(told, person, amui.notice_hi, amui.notice_lo)) {
            return;
        }
    }
    amui.notice_beats = AMUI_NOTICE_BEATS;
    if (amui.notice != 0) {
        amui_notice_paint();
        return;
    }
    GetAttr(MUIA_Window_Screen, amui.window, (ULONG *)&screen);
    if (screen == 0) { /* iconified */
        screen = shared = LockPubScreen(0);
        if (screen == 0) {
            return;
        }
    }
    amui.notice_over = 0;
    amui.notice = OpenWindowTags(
        0, WA_CustomScreen, (ULONG)screen, WA_Left,
        screen->Width - DV_NOTICE_W - 12, WA_Top,
        screen->Height - DV_NOTICE_H - 12, WA_Width, DV_NOTICE_W, WA_Height,
        DV_NOTICE_H, WA_Borderless, TRUE, WA_Activate, FALSE,
        WA_SmartRefresh, TRUE, WA_NoCareRefresh, TRUE, WA_RMBTrap, TRUE,
        WA_IDCMP, IDCMP_MOUSEBUTTONS, TAG_DONE);
    amui_notice_paint();
    if (shared != 0) {
        UnlockPubScreen(0, shared);
    }
}

/* What came since the last look: the sound, the card, the title's count. */
static void amui_news(void)
{
    static char title[sizeof(amui.title)];
    tg_gui_state *s = amui.state;
    unsigned long n;

    tg_notify_sound_poll();
    if (s->notify_seq != amui.news) {
        static char sound[TG_NOTIFY_SOUND_MAX];
        time_t now = time(0);

        amui.news = s->notify_seq;
        while (tg_gui_notify_ring_take_sound(
            s, tg_gui_session_server_time(),
            now == (time_t)-1 ? 0UL : (unsigned long)now, sound,
            sizeof(sound))) {
            (void)tg_notify_sound_play(sound);
        }
        if (s->notify_away && s->notify_mode >= TG_GUI_NOTIFY_POPUP) {
            amui_notice_show();
        }
        if (!amui.locked) {
            tg_gui_rexx_news_script(s);
        }
    }
    if (beacon_taken(&amui.notice_hi, &amui.notice_lo)) {
        amui_later(AMUIM_Notice, DV_NOTICE_OPEN);
    }
    if (amui.notice != 0) {
        int what = amui_notice_look();

        if (what != 0) {
            amui_later(AMUIM_Notice, what);
        } else if (!s->notify_away || s->notify_mode < TG_GUI_NOTIFY_POPUP ||
                   (amui.notice_over == 0 && --amui.notice_beats <= 0)) {
            amui_notice_close();
        }
    }
    tg_gui_notify_title(s, title, sizeof(title));
    n = (unsigned long)strlen(title);
    if (strncmp(amui.title, title, (size_t)n) != 0 ||
        (amui.title[n] != '\0' && strncmp(amui.title + n, " - ", 3U) != 0)) {
        amui_status(amui.said);
    }
}

/* Our window before the others, back from its icon too. */
static void amui_to_front(void)
{
    struct Window *window = 0;

    if (amui.app == 0) {
        return;
    }
    SetAttrs(amui.app, MUIA_Application_Iconified, FALSE, TAG_DONE);
    GetAttr(MUIA_Window_Window, amui.window, (ULONG *)&window);
    if (window != 0) {
        ScreenToFront(window->WScreen);
        WindowToFront(window);
    }
    SetAttrs(amui.window, MUIA_Window_Activate, TRUE, TAG_DONE);
}

/* The card was clicked: its chat opens, unless the user is on something. */
static void amui_notice_do(int what)
{
    tg_gui_state *s = amui.state;
    int k;

    amui_notice_close();
    if (what != DV_NOTICE_OPEN) {
        return;
    }
    amui_to_front();
    if (amui.busy || amui.locked || amui.forward_id != 0UL || amui.box != 0 ||
        amui.prefs != 0 || s->mode != TG_GUI_MODE_CHAT) {
        return;
    }
    amui_search_end();
    for (k = 0; k < s->chat_count; ++k) {
        if (s->chats[k].peer_id_hi == amui.notice_hi &&
            s->chats[k].peer_id_lo == amui.notice_lo) {
            if (k != s->selected_chat || s->title[0] == '\0') {
                amui_open_chat(k);
            }
            return;
        }
    }
}

static void amui_view_beat(int changed)
{
    int step;

    if (amui.view_window == 0 || cine_film() != 0) {
        return;
    }
    step = viewer_step(&amui.photo, amui.state);
    if (step < 0) { /* its message is gone, or the chat is another */
        amui_view_close();
        return;
    }
    if (amui.photo.look.film) {
        const tg_gui_state *s = amui.state;
        int percent = -1;
        int i;

        for (i = 0; i < s->message_count; ++i) {
            int is = amui.history.files.state[i];

            if (s->messages[i].id == amui.photo.id) {
                percent = is == DV_FILE_MOVES ? amui.history.files.percent
                          : is == DV_FILE_WAITS ? 0
                                                : -1;
            }
        }
        step = step || percent != amui.photo.look.film_percent;
        amui.photo.look.film_percent = percent;
    }
    if (step || changed) {
        amui_redraw(amui.view);
    }
    if (amui.photo.saving) {
        amui_view_save();
    }
}

static void amui_told(int rc, const char *why, const char *done);
static void amui_act(int what, int mi);
static void amui_file(int mi, int play);

/* On to message mi; a video that is here already begins. */
static void amui_view_turn(int mi)
{
    char path[200];

    amui_view_set(mi);
    if (amui.photo.look.film && !amui.busy &&
        tg_gui_session_saved_path(amui.photo.id, path, sizeof(path))) {
        amui_file(mi, 1);
    }
    if (cine_film() == 0) {
        amui_redraw(amui.view);
    }
}

static void amui_cine_bar(void);

static void amui_cine_loud(int percent)
{
    percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    if (cine_volume() >= 0 && percent != amui.cine.volume) {
        if (percent == 0) {
            amui.cine_was = amui.cine.volume;
        }
        amui.cine.volume = percent;
        cine_volume_set(percent);
        amui.cine_again = 3;
        amui_cine_bar();
    }
}

static void amui_cine_do(int what)
{
    switch (what) {
    case DV_CINE_SOUND:
        amui_cine_loud(amui.cine.volume > 0  ? 0
                       : amui.cine_was > 0 ? amui.cine_was
                                             : 100);
        return;
    case DV_CINE_HOLD:
        cine_hold(!cine_held());
        break;
    case DV_CINE_LINE:
        cine_seek(amui.cine.now);
        break;
    case DV_CINE_PREV:
    case DV_CINE_NEXT:
        what = viewer_beside(&amui.photo, amui.state,
                             what == DV_CINE_NEXT ? 1 : -1);
        if (what >= 0) {
            amui_cine_end();
            amui_view_turn(what);
        }
        return;
    case DV_CINE_CLOSE:
        amui_view_close();
        return;
    default:
        return;
    }
    amui.cine.held = cine_held();
    amui.cine_again = 3;
    amui_cine_bar();
}

static void amui_view_do(int what)
{
    const tg_gui_state *s = amui.state;
    int mi = -1;
    int i;

    if (amui.view_window == 0) {
        return;
    }
    if (cine_film() != 0) {
        amui_cine_do(what);
        return;
    }
    if (what == DV_VIEW_FORWARD && amui.photo.gallery != 0) {
        return; /* no message to send on */
    }
    if (amui.photo.look.once && (what == DV_VIEW_SAVE ||
                                 what == DV_VIEW_COPY ||
                                 what == DV_VIEW_FORWARD)) {
        return;
    }
    if (what >= DV_VIEW_SIZE) {
        if (viewer_size_set(&amui.photo, what - DV_VIEW_SIZE)) {
            amui_redraw(amui.view);
        }
        amui_look_save();
        return;
    }
    switch (what) {
    case DV_VIEW_PREV:
        mi = viewer_beside(&amui.photo, s, -1);
        break;
    case DV_VIEW_NEXT:
        mi = viewer_beside(&amui.photo, s, 1);
        break;
    case DV_VIEW_SAVE:
        if (!amui.photo.look.film) {
            amui_view_save();
            return;
        } /* fall through */
    case DV_VIEW_PLAY:
    case DV_VIEW_FORWARD:
    case DV_VIEW_DELETE:
        for (i = 0; i < s->message_count; ++i) {
            mi = s->messages[i].id == amui.photo.id ? i : mi;
        }
        if (what != DV_VIEW_FORWARD && what != DV_VIEW_DELETE) {
            if (mi >= 0 && !amui.busy) {
                amui_file(mi, what == DV_VIEW_PLAY);
            }
            return;
        }
        amui_view_close();
        if (mi >= 0 && !amui.busy) {
            amui_act(what == DV_VIEW_DELETE ? TG_GUI_CTX_DELETE
                                            : TG_GUI_CTX_FORWARD_TO, mi);
        }
        return;
    case DV_VIEW_GO: {
        unsigned long id = amui.photo.id;

        amui_view_close();
        if (!amui.busy) {
            amui_jump(id);
        }
        return;
    }
    case DV_VIEW_TURN:
        if (viewer_turn(&amui.photo)) {
            amui_redraw(amui.view);
        }
        return;
    case DV_VIEW_COPY:
        amui_view_copy();
        return;
    default:
        if (what < DV_VIEW_PART) {
            amui_view_close();
            return;
        }
        i = what - DV_VIEW_PART;
        if (i < amui.photo.look.parts && i != amui.photo.look.part_at &&
            amui.photo.look.part[i] < s->message_count) {
            mi = amui.photo.look.part[i];
        }
        break;
    }
    if (mi >= 0) {
        amui_view_turn(mi);
    }
}

/* ---- A story on the whole screen ---- */

static void amui_hush(void);
static void amui_tale_frame(int rows, int film);

/* Its film is closed, or does not come any more. */
static void amui_tale_drop(void)
{
    if (amui.tale_moves) {
        early_end(); /* before what it reads is closed */
    }
    if (amui.tale.film == TALES_FILM_PLAYS) {
        cine_close();
        amui.tale.film = TALES_FILM_HERE;
    }
    if (amui.tale_moves) {
        amui.tale_moves = 0;
        tg_gui_session_transfer_cancel();
        (void)tg_gui_session_transfer_end(0, 0UL);
    }
}

static void amui_tale_close(void)
{
    Object *window = amui.tale_window;
    ULONG active = 0;

    amui_tale_drop();
    if (window != 0) {
        amui.tale_window = 0;
        amui.tale_view = 0;
        GetAttr(MUIA_Window_Activate, window, &active);
        SetAttrs(window, MUIA_Window_Open, FALSE, TAG_DONE);
        DoMethod(amui.app, OM_REMMEMBER, (ULONG)window);
        MUI_DisposeObject(window);
        if (active) { /* the keyboard goes back to the chat */
            SetAttrs(amui.window, MUIA_Window_Activate, TRUE, TAG_DONE);
        }
        tales_learn(&amui.told, &amui.tale);
        amui_redraw(amui.list); /* the rings */
    }
    tales_watch_end(&amui.tale);
}

/* The film goes on, unless it is held or its words are being read. */
static void amui_tale_hold(void)
{
    if (amui.tale.film == TALES_FILM_PLAYS) {
        cine_hold(amui.tale.look.held || amui.tale.look.wide ||
                  amui.tale.look.typed != 0);
        amui.cine_again = 3;
    }
}

/* It is open, `here`, and plays; else its still is all there is. */
static void amui_tale_plays(int here)
{
    tales_watch *w = &amui.tale;

    w->film = here ? TALES_FILM_PLAYS : TALES_FILM_BAD;
    w->look.percent = -1;
    if (here) {
        w->look.volume = cine_volume();
        amui.tale_over = 0;
        amui_tale_hold();
    }
    amui_redraw(amui.tale_view);
}

/* The next thing to be done about its film: to have it fetched, to play
   it. */
static void amui_tale_film(void)
{
    tales_watch *w = &amui.tale;
    const tale *s = tales_now(w);
    char path[64];
    int here;

    if (s == 0 || amui.tale_view == 0 || amui.busy) {
        return;
    }
    if (w->film == TALES_FILM_WANT && !tg_gui_session_transfer_busy()) {
        (void)tales_film_path(s, path);
        amui.busy = 1;
        here = tg_gui_session_story_film(s->film, path, stdout) == 0;
        if (here) {
            w->film = TALES_FILM_MOVES;
            amui.tale_moves = 1;
            early_wait(AMUI_TALE_FILM, 0UL);
        } else { /* one more time, at the next beat */
            (void)tales_film_again(w, stdout);
        }
        amui.busy = 0;
    }
    if (w->film == TALES_FILM_HERE) {
        amui_hush();
        here = tales_film_path(s, path) && cine_open(path, AMUI_TALE_FILM);
        amui_tale_plays(here);
    }
}

/* Another story: what is there of it. */
static void amui_tale_shown(void)
{
    amui.tale_over = 0;
    amui_tale_film();
    amui_redraw(amui.tale_view);
}

static void amui_tale_open(void)
{
    struct Screen *screen = 0;

    GetAttr(MUIA_Window_Screen, amui.window, (ULONG *)&screen);
    if (screen == 0 || amui.view_window != 0 || amui.tale_window != 0) {
        tales_watch_end(&amui.tale);
        return;
    }
    amui.view_w = screen->Width;
    amui.view_h = screen->Height;
    dv_story_place(&amui.tale.look, amui.view_w, amui.view_h);
    amui.tale_view = amui_view_new(AMUI_TALE, 0);
    amui.tale_window = MUI_NewObject(
        MUIC_Window, MUIA_Window_LeftEdge, 0, MUIA_Window_TopEdge, 0,
        MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject, (ULONG)amui.tale_view, TAG_DONE);
    if (amui.tale_window == 0) {
        amui.tale_view = 0;
        tales_watch_end(&amui.tale);
        return;
    }
    DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.tale_window);
    SetAttrs(amui.tale_window, MUIA_Window_Open, TRUE, TAG_DONE);
    amui_reel_start(); /* the bar of a photo, too */
    amui_tale_shown();
}

/* Those of row k over the chats. */
static void amui_tale_row(int k)
{
    if (amui.busy || amui.tale_window != 0 || amui.view_window != 0 ||
        !tales_watch_row(&amui.tale, amui.state, &amui.told, k)) {
        return;
    }
    amui_tale_open();
}

/* The k-th of the people over the chats opened from a search. */
static void amui_often_open(int k)
{
    unsigned long index = often_index(k);

    if (amui.busy || index == 0UL) {
        return;
    }
    recent_add(often_strip()->of[k].id_hi, often_strip()->of[k].id_lo);
    amui_stats_end();
    amui_open_index(index);
}

/* The one a message holds. */
static void amui_tale_of(int mi)
{
    const tg_gui_message *m = &amui.state->messages[mi];
    tg_mtproto_story_peer who;
    tales_person *p = 0;
    char name[TG_GUI_NAME_MAX];
    int rc = 2;

    if (amui.tale_window != 0 || amui.view_window != 0) {
        return;
    }
    memset(&who, 0, sizeof(who));
    who.constructor = m->story_peer;
    who.id_hi = m->story_hi;
    who.id_lo = m->story_lo;
    amui.busy = 1;
    if (tg_gui_session_story_known(&who, name, sizeof(name))) {
        p = tales_fetch(&amui.told, &who, name, m->story_id, &rc, stdout);
    }
    amui.busy = 0;
    if (p != 0 && tales_watch_alone(&amui.tale, amui.state, p, 0)) {
        amui_tale_open();
    } else {
        amui_toast(rc == 0 ? TG_STR(MSG_ST_STORY_GONE)
                           : TG_STR(MSG_ST_STORY_FAILED));
    }
}

/* One of those left on the page of the open chat. */
static void amui_tale_kept(int k)
{
    if (amui.tale_window == 0 && amui.view_window == 0 &&
        amui.about.kept != 0 &&
        tales_watch_alone(&amui.tale, amui.state,
                          tales_person_copy(amui.about.kept), k)) {
        amui_tale_open();
    }
}

static void amui_went(int other, unsigned long id);

/* The chat with who it is of. */
static void amui_tale_reply(void)
{
    const tales_person *p = tales_whose(&amui.tale);
    tg_mtproto_story_peer who = p->who;
    char name[TG_GUI_NAME_MAX];
    int rc;

    strcpy(name, p->name);
    amui_tale_close();
    amui_edit_end();
    amui.busy = 1;
    rc = tg_gui_session_story_chat(&who, name, stdout);
    amui.busy = 0;
    if (rc == 0) {
        amui.state->status[0] = '\0';
        amui_went(1, 0UL);
        amui_activate(amui.input);
    } else {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

static char amui_tale_text[TG_GUI_STORY_WORDS + 1];
static void amui_tale_foot(void);

/* The answer is typed under the story, which waits: to a person. What a
   channel shows is answered in its chat. */
static void amui_tale_type(int on)
{
    dv_story *l = &amui.tale.look;

    if (on == (l->typed != 0)) {
        return;
    }
    if (on && tales_whose(&amui.tale)->who.constructor !=
                  TG_MTPROTO_PEER_USER_CONSTRUCTOR) {
        amui_tale_reply();
        return;
    }
    amui_tale_text[0] = '\0';
    l->typed = on ? amui_tale_text : 0;
    amui_tale_hold();
    amui_tale_frame(0, amui.tale.film == TALES_FILM_PLAYS);
    amui_tale_foot();
}

/* What was typed goes off, or `cp` as a reaction. */
static void amui_tale_send(unsigned long cp)
{
    tales_watch *w = &amui.tale;
    char why[AMUI_WHY];
    int rc;

    why[0] = '\0';
    if (amui.busy || w->look.typed == 0 ||
        (cp == 0UL && amui_tale_text[0] == '\0')) {
        return;
    }
    amui.busy = 1;
    rc = cp != 0UL ? tales_react(w, cp, why, sizeof(why), stdout)
                   : tg_gui_session_story_reply(
                         &tales_whose(w)->who, tales_now(w)->id,
                         amui_tale_text, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 0) {
        amui_tale_type(0);
    }
    if (rc != 0 || cp == 0UL) {
        amui_told(rc, why, TG_STR(MSG_ST_STORY_ANSWERED));
    }
}

/* The address of it, for the clipboard. */
static void amui_tale_link(void)
{
    static char link[256];
    tales_watch *w = &amui.tale;
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_story_link(&tales_whose(w)->who, tales_now(w)->id,
                                   link, sizeof(link), why, sizeof(why),
                                   stdout);
    amui.busy = 0;
    if (rc == 0 && !tg_gui_clip_write_text(link)) {
        amui_toast(TG_STR(MSG_ST_COPY_FAILED));
    } else {
        amui_told(rc, why, TG_STR(MSG_ST_LINK_COPIED));
    }
}

/* Who saw one's own: a page of them, in the story's place. */
static void amui_tale_viewers(void)
{
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_story_viewers(tales_now(&amui.tale)->id, why,
                                      sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0 || tg_gui_session_told_count() == 0) {
        amui_told(rc, why, TG_STR(MSG_M_STORY_VIEW_NONE));
        return;
    }
    amui_tale_close();
    told_begin(0UL, 0UL);
    amui_set_open(TOLD_STORY);
}

static void amui_tale_do(int what)
{
    tales_watch *w = &amui.tale;
    int there = 1;

    if (amui.tale_window == 0 || tales_now(w) == 0) {
        return;
    }
    switch (what) {
    case DV_STORY_HOLD:
        w->look.held = !w->look.held;
        amui_tale_hold();
        break;
    case DV_STORY_WORDS:
        w->look.wide = !w->look.wide;
        amui_tale_hold();
        break;
    case DV_STORY_SOUND:
        if (cine_volume() >= 0 && w->film == TALES_FILM_PLAYS) {
            if (w->look.volume > 0) {
                amui.cine_was = w->look.volume;
            }
            w->look.volume = w->look.volume > 0   ? 0
                             : amui.cine_was > 0 ? amui.cine_was
                                                   : 100;
            cine_volume_set(w->look.volume);
        }
        break;
    case DV_STORY_HEART:
        if (!amui.busy) {
            char why[AMUI_WHY];
            int rc;

            amui.busy = 1;
            rc = tales_heart(w, why, sizeof(why), stdout);
            amui.busy = 0;
            if (rc != 0) {
                amui_told(rc, why, "");
            }
            amui_redraw(amui.tale_view);
        }
        return;
    case DV_STORY_REPLY:
        if (!amui.busy) {
            amui_tale_type(1);
        }
        return;
    case DV_STORY_STOP:
        amui_tale_type(0);
        return;
    case DV_STORY_SEND:
        amui_tale_send(0UL);
        return;
    case DV_STORY_LINK:
        if (!amui.busy) {
            amui_tale_link();
        }
        return;
    case DV_STORY_VIEWS:
        if (!amui.busy) {
            amui_tale_viewers();
        }
        return;
    case DV_STORY_PREV:
    case DV_STORY_NEXT:
    case DV_STORY_BACK:
    case DV_STORY_ON:
        amui_tale_drop();
        there = what == DV_STORY_PREV   ? tales_go(w, -1)
                : what == DV_STORY_NEXT ? tales_go(w, 1)
                                        : tales_go_person(
                                              w, what == DV_STORY_ON ? 1
                                                                     : -1);
        if (there) {
            amui_tale_shown();
        } else {
            amui_tale_close();
        }
        return;
    case DV_STORY_CLOSE:
        amui_tale_close();
        return;
    default:
        if (what >= DV_STORY_REACT && what < DV_STORY_REACT +
                                                 DV_STORY_REACTS) {
            amui_tale_send(tg_reaction_default(what - DV_STORY_REACT));
        }
        return;
    }
    amui_tale_frame(0, w->film == TALES_FILM_PLAYS);
}

/* A piece more of its film is here, or, with `over`, all of it: `rc` is how
   that ended. */
static void amui_tale_moved(unsigned long done, unsigned long total)
{
    int percent = total == 0UL    ? 0
                  : done >= total ? 100
                                  : (int)(done / (total / 100UL + 1UL));

    if (amui.tale.film == TALES_FILM_MOVES && early_step()) {
        film *f;

        amui_hush();
        f = early_take();
        if (cine_take(f, AMUI_TALE_FILM)) {
            amui_tale_plays(1); /* the rest comes meanwhile */
        } else {
            early_end(); /* once all of it is here it is tried again */
        }
    } else if (amui.tale.film == TALES_FILM_PLAYS) {
        (void)early_step(); /* it is told how much is here */
    }
    if (amui.tale.film == TALES_FILM_PLAYS && !cine_waits()) {
        percent = -1;
    }
    if (percent != amui.tale.look.percent) {
        amui.tale.look.percent = percent;
        amui.tale_new = 1; /* drawn with the films */
        amui.cine_again = 1;
    }
}

static void amui_tale_over(int rc, const char *path)
{
    int taken = early_taken();
    int goes = taken && rc == 0 && early_whole(path);

    amui.tale_moves = 0;
    if (goes) {
        tg_gui_window_photo_cache_file_changed(path);
        amui.tale.look.percent = -1;
        amui.cine_again = 1;
    }
    if (taken && !goes) {
        cine_close();
    }
    early_end();
    if (goes) {
        return;
    }
    if (rc == 0) {
        tg_gui_window_photo_cache_file_changed(path);
        amui.tale.film = TALES_FILM_HERE;
    } else {
        (void)tales_film_again(&amui.tale, stdout);
    }
}

/* At every beat: what is missing of it, or of the next one. */
static void amui_tale_beat(void)
{
    int changed;

    if (amui.tale_window == 0 || amui.busy) {
        return;
    }
    if (amui_data(amui.tale_view)->shown) {
        tales_shown(&amui.tale, tg_gui_session_server_time());
    }
    amui.busy = 1;
    changed = tales_tell(&amui.tale, stdout)
                  ? 0
                  : tales_watch_step(&amui.tale, stdout);
    amui.busy = 0;
    amui_tale_film();
    if (changed == 2) {
        amui_redraw(amui.tale_view);
    } else if (changed) {
        amui_tale_frame(0, 0);
    }
}

/* ---- The files of the messages ---- */

/* After something that may have opened another chat, at message id. */
static void amui_went(int other, unsigned long id)
{
    tg_gui_state *s = amui.state;

    if (!other) {
        amui_toast(s->status);
        amui_status("");
        return;
    }
    s->nav_chat = -1;
    s->selected_msg = -1;
    amui_opened();
    if (id != 0UL) {
        (void)amui_center(id);
    }
}

static void amui_set_named(const char *name, int emoji);

/* Telegram Premium behind a link: what it is, and used when they say so. */
static void amui_gift(const char *slug)
{
    static tg_gui_gift_link gift;
    static char text[512];
    char time[64];
    char line[160];
    char why[AMUI_WHY];
    int may;
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_gift_link(slug, 0, &gift, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc == -2 ? 1 : 2, why);
        return;
    }
    tg_mtproto_period_text(line, sizeof(line), gift.seconds);
    tg_gui_driver_text_from_utf8(time, sizeof(time), line);
    tg_locale_format(text, sizeof(text), TG_STR(MSG_M_GIFT_FOR), time);
    if (gift.from[0] != '\0') {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_M_GIFT_FROM),
                         gift.from);
        strcat(strcat(text, "\n"), line);
    }
    if (gift.to[0] != '\0') {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_M_GIFT_TO), gift.to);
        strcat(strcat(text, "\n"), line);
    }
    if (gift.used != 0UL) {
        time_t when = (time_t)gift.used;
        const struct tm *t = gmtime(&when);

        sprintf(time, "%d.%d.%d", t->tm_mday, t->tm_mon + 1,
                t->tm_year + 1900);
        tg_locale_format(line, sizeof(line), TG_STR(MSG_M_GIFT_USED), time);
        strcat(strcat(text, "\n"), line);
    }
    may = gift.mine && gift.used == 0UL;
    if (amui_ask(amui.window, TG_STR(MSG_M_GIFT_LINK), text,
                 may ? TG_STR(MSG_M_GIFT_ANSWERS) : TG_STR(MSG_RQ_OK),
                 0) != 1 ||
        !may) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_gift_link(slug, 1, &gift, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc == -2 ? 1 : 2, why);
    } else {
        amui_toast(TG_STR(MSG_M_GIFT_DONE));
    }
}

/* The boosts of the open chat, and one of this account's for it. */
static void amui_boost(void)
{
    static tg_gui_boosts is;
    static char text[512];
    char line[TG_GUI_NAME_MAX + 96];
    char time[64];
    char why[AMUI_WHY];
    int pick;
    int rc;

    for (;;) {
        amui.busy = 1;
        rc = tg_gui_session_boosts(0UL, &is, why, sizeof(why), stdout);
        amui.busy = 0;
        if (rc != 0) {
            amui_refused(rc == -2 ? 1 : 2, why);
            return;
        }
        tg_locale_format(text, sizeof(text), TG_STR(MSG_M_BOOST_LEVEL),
                         is.level, is.count);
        if (is.next > is.count) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_M_BOOST_MORE),
                             is.next - is.count);
        } else {
            tg_locale_format(line, sizeof(line), "%s",
                             TG_STR(MSG_M_BOOST_TOP));
        }
        strcat(strcat(text, "\n"), line);
        if (is.own > 0) {
            tg_locale_format(line, sizeof(line), TG_STR(MSG_M_BOOST_OWN),
                             is.own);
            strcat(strcat(text, "\n"), line);
        }
        pick = amui_ask(amui.window, TG_STR(MSG_M_BOOST), text,
                        TG_STR(MSG_M_BOOST_ANSWERS), 0);
        if (pick == 2) {
            amui_toast(tg_gui_clip_write_text(is.url)
                           ? TG_STR(MSG_ST_LINK_COPIED)
                           : TG_STR(MSG_ST_COPY_FAILED));
        }
        if (pick != 1) {
            return;
        }
        if (is.may == TG_GUI_BOOST_WAIT) {
            tg_mtproto_period_text(line, sizeof(line), is.wait);
            tg_gui_driver_text_from_utf8(time, sizeof(time), line);
            tg_locale_format(text, sizeof(text), TG_STR(MSG_M_BOOST_WAIT_S),
                             time);
        }
        if (is.may == TG_GUI_BOOST_NONE || is.may == TG_GUI_BOOST_WAIT) {
            (void)amui_ask(amui.window, TG_STR(MSG_M_BOOST),
                           is.may == TG_GUI_BOOST_WAIT
                               ? text
                               : TG_STR(MSG_M_BOOST_NONE),
                           TG_STR(MSG_RQ_OK), 0);
            return;
        }
        if (is.may == TG_GUI_BOOST_MOVE) {
            tg_locale_format(text, sizeof(text), TG_STR(MSG_M_BOOST_MOVE_S),
                             is.other);
            if (amui_ask(amui.window, TG_STR(MSG_M_BOOST), text,
                         TG_STR(MSG_M_BOOST_MOVE_ANSWERS), 0) != 1) {
                return;
            }
        }
        amui.busy = 1;
        rc = tg_gui_session_boost(0UL, is.slot, why, sizeof(why), stdout);
        amui.busy = 0;
        if (rc != 0) {
            amui_refused(rc == -2 ? 1 : 2, why);
            return;
        }
    } /* and how it is with that one */
}

/* A link to a private chat, to one of its messages, or to a set: 1 = it was
   one, and is done with. */
static int amui_link_invite(const char *url)
{
    static invites_link is;
    tg_gui_state *s = amui.state;
    int rc;

    if (invites_read(url, &is) == INVITES_NOT) {
        return 0;
    }
    if (is.kind == INVITES_SET || is.kind == INVITES_EMOJI) {
        amui_set_named(is.word, is.kind == INVITES_EMOJI);
        return 1;
    }
    amui_edit_end();
    s->status[0] = '\0';
    amui.busy = 1;
    if (is.kind == INVITES_BOOST && is.word[0] != '\0') {
        rc = tg_gui_session_open_username(is.word, 0UL, stdout) == 0 ? 2 : 0;
        if (rc == 0) {
            tg_locale_format(s->status, sizeof(s->status),
                             TG_STR(MSG_ST_NOT_FOUND_170S), is.word);
        }
    } else if (is.kind == INVITES_POST || is.kind == INVITES_BOOST) {
        rc = tg_gui_session_open_known(is.id_hi, is.id_lo, is.message,
                                       stdout) == 0
                 ? 2
                 : 0;
        if (rc == 0) {
            tg_gui_window_copy(s->status, sizeof(s->status),
                               TG_STR(MSG_ST_M_POST_FAR));
        }
    } else {
        rc = invites_open(&amui.set, s, is.word);
    }
    amui.busy = 0;
    if (rc == 1) {
        amui_set_open(INVITES_PAGE);
    } else {
        amui_went(rc == 2, is.message);
        if (rc == 2 && is.kind == INVITES_BOOST) {
            amui_boost();
        }
    }
    s->status[0] = '\0';
    return 1;
}

/* A link in a message, or a bot's: a chat on Telegram opens here, the rest
   goes to the browser. */
static void amui_link(const char *url)
{
    tg_gui_state *s = amui.state;
    unsigned long id = 0UL;
    char slug[128];
    int other;

    if (amui_proxy_link(url) || amui_link_invite(url)) {
        return;
    }
    if (sharing_gift(url, slug, sizeof(slug))) {
        amui_gift(slug);
        return;
    }
    if (sharing_slug(url, slug, sizeof(slug))) { /* someone's folder */
        s->status[0] = '\0';
        amui.busy = 1;
        other = sharing_open(&amui.set, s, slug);
        amui.busy = 0;
        if (other) {
            amui_set_open(SHARING_JOIN);
        } else {
            amui_toast(s->status);
            s->status[0] = '\0';
        }
        return;
    }
    if (url[0] == '#') { /* a hashtag: where else the chat has it */
        amui_find_begin();
        SetAttrs(amui.search, MUIA_NoNotify, TRUE, MUIA_Textinput_Contents,
                 (ULONG)url, TAG_DONE);
        amui_tags();
        amui_find_run(url);
        return;
    }
    amui_edit_end();
    if (url[0] == '/') { /* a bot's command is sent, not what one wrote */
        static char draft[sizeof(s->input)];

        tg_gui_window_copy(draft, sizeof(draft), s->input);
        tg_gui_window_copy(s->input, sizeof(s->input), url);
        amui_send();
        if (s->input[0] == '\0' && draft[0] != '\0') {
            tg_gui_window_copy(s->input, sizeof(s->input), draft);
            amui_input_new();
        }
        return;
    }
    s->status[0] = '\0';
    amui.busy = 1;
    other = tg_gui_open_link(s, url, &id, &amui_act_ui);
    amui.busy = 0;
    amui_went(other, id);
}

static void amui_forward_begin(unsigned long id, int many);

/* One of a bot's buttons: read again first, because the bot may have changed
   them since the message was drawn. */
static void amui_key(int mi, int no)
{
    static char now[TG_MTPROTO_KEYBOARD_KEYS_MAX][TG_GUI_NAME_MAX];
    tg_gui_state *s = amui.state;
    char was[TG_GUI_NAME_MAX];
    unsigned long id = 0UL;
    int other = 0;
    int count;

    dv_key_label(&s->messages[mi], no, was, sizeof(was));
    amui.key_id = s->messages[mi].id;
    amui.key_no = no;
    amui_edit_end();
    amui_toast(TG_STR(MSG_ST_ASKING_THE_BOT));
    amui.busy = 1;
    count = tg_gui_session_keys(s->messages[mi].id, &now[0][0],
                                sizeof(now[0]), TG_MTPROTO_KEYBOARD_KEYS_MAX,
                                stdout);
    if (no < count && strcmp(now[no], was) == 0) {
        other = tg_gui_open_key(s, no, &id, &amui_act_ui);
    } else {
        tg_gui_window_copy(s->status, sizeof(s->status),
                           count < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                                     : TG_STR(MSG_ST_NO_BUTTONS_ANY_MORE));
    }
    amui.busy = 0;
    amui_went(other, id);
    if (!other) {
        amui_changed(); /* what the bot did to its message */
    }
    if (amui.key_what == TG_GUI_KEY_HERE) {
        amui_ask_bot(amui.key_ask);
    } else if (amui.key_what == TG_GUI_KEY_INLINE) {
        amui_forward_begin(~0UL, 0);
        strcpy(amui.ask_there, amui.key_ask);
    }
    amui.key_what = 0;
}

/* An answer of a poll, or the line that sends several. */
static void amui_answer(int mi, int k)
{
    tg_gui_state *s = amui.state;
    unsigned long mask = 0UL;

    if (polls_answer(&amui.history.polls, s->messages[mi].poll_id_hi,
                     s->messages[mi].poll_id_lo, k, &mask) > 0) {
        amui.busy = 1;
        if (tg_gui_frontend_poll_vote(s, mi, mask, &amui_act_ui)) {
            amui.toast_beats = 0; /* the poll shows it */
        } else {
            amui_toast(s->status);
        }
        amui.busy = 0;
        amui_changed();
        s->status[0] = '\0';
    }
    amui_redraw(amui.chat);
}

static void amui_told(int rc, const char *why, const char *done);

/* A checklist's item: done, or not any more. */
static void amui_tick(int mi, int k)
{
    tg_gui_state *s = amui.state;
    char item[4];
    char why[AMUI_WHY];
    int on = dv_todo_item(&s->messages[mi], k, item, sizeof(item));
    int rc;

    if (on < 0) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_todo_mark(s->messages[mi].id, k, !on, why,
                                  sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_told(rc, why, "");
    }
    amui_changed();
}

/* The comments of a channel's post in the chat's place, and back to it. */
static void amui_comments(unsigned long id)
{
    tg_gui_state *s = amui.state;
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    amui_status(TG_STR(MSG_ST_OPENING_THE_COMMENTS));
    amui_edit_end();
    rc = tg_gui_session_open_comments(id, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 0) {
        amui.comments_of = id;
        s->nav_chat = -1;
        s->selected_msg = -1;
        amui_opened();
        return;
    }
    if (!tg_gui_session_in_comments() && s->open_chat_valid &&
        s->open_chat.index != amui.about.peer) {
        amui_opened(); /* the group came, without the post's thread */
    }
    amui_status("");
    amui_toast(rc == 1 ? TG_STR(MSG_ST_THIS_POST_TAKES_NO_COMMENTS)
                       : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK));
}

static void amui_comments_back(void)
{
    int rc;

    amui.busy = 1;
    amui_status(TG_STR(MSG_ST_BACK_TO_THE_CHANNEL));
    amui_edit_end();
    rc = tg_gui_session_comments_back(stdout);
    amui.busy = 0;
    if (rc > 0) {
        amui.state->nav_chat = -1;
        amui_opened();
        (void)amui_center(amui.comments_of);
    }
    amui_status("");
}

/* A click in the words of a message. */
static void amui_spot(void)
{
    tg_gui_state *s = amui.state;
    const dv_spot *at = &amui.press_spot;
    int i;
    int k;

    for (i = 0; i < s->message_count && s->messages[i].id != at->id; ++i) {
        ;
    }
    if (amui.busy || at->kind == DV_SPOT_NONE || i >= s->message_count) {
        return; /* it went away meanwhile */
    }
    if (at->kind == DV_SPOT_SPOILER) {
        (void)tg_gui_message_reveal_spoiler(&s->messages[i]);
        amui_redraw(amui.chat);
    } else if (at->kind == DV_SPOT_QUOTE) {
        if (s->messages[i].reply_to_id != 0UL) {
            amui_jump(s->messages[i].reply_to_id);
        }
    } else if (at->kind == DV_SPOT_ANSWER || at->kind == DV_SPOT_VOTE) {
        amui_answer(i, at->kind == DV_SPOT_VOTE ? -1 : (int)at->from);
    } else if (at->kind == DV_SPOT_ITEM) {
        amui_tick(i, (int)at->from);
    } else if (at->kind == DV_SPOT_REACT) {
        i += (int)at->from / 16; /* the part of the album that has them */
        k = (int)at->from % 16;
        if (i < s->message_count &&
            k < (int)s->messages[i].reactions.count) {
            const tg_reactions *all = &s->messages[i].reactions;

            if ((all->min & TG_REACTIONS_TAGS) != 0) {
                amui_tag_find(&all->items[k]);
            } else {
                amui_react(s->messages[i].id, &all->items[k]);
            }
        }
    } else if (at->kind == DV_SPOT_STORY) {
        amui_tale_of(i);
    } else if (at->kind == DV_SPOT_VIA) {
        char put[sizeof(s->messages[i].via) + 3];

        sprintf(put, "@%s ", s->messages[i].via);
        compose_move(s, 0UL, 0);
        if (strncmp(s->input, put, strlen(put)) != 0) {
            (void)compose_insert(&amui.undo, s, put,
                                 (unsigned long)strlen(put), COMPOSE_WHOLE);
        }
        compose_move(s, (unsigned long)strlen(s->input), 0);
        amui.typed = 1;
        amui_composed();
        amui_activate(amui.input);
    } else if (at->kind == DV_SPOT_EFFECT) {
        while (i + 1 < s->message_count && effects_face(&s->messages[i]) ==
                                               0UL) {
            ++i; /* the part of the album that has it */
        }
        effects_play(&s->messages[i], cine_clock());
        amui_redraw(amui.chat);
    } else if (at->kind == DV_SPOT_VOTERS) {
        amui_act(TG_GUI_CTX_POLL_VOTERS, i);
    } else if (at->kind == DV_SPOT_ADD_ANSWER) {
        amui.tasks_of = s->messages[i].id;
        amui.tasks_in = amui.about.peer;
        amui_form_open(AMUI_FORM_ANSWER);
    } else if (at->kind == DV_SPOT_DAY) {
        amui_dates_open(0);
        dv_calendar_day(&amui.cal, at->from);
        amui_redraw(amui.dates_view);
    } else if (at->kind == DV_SPOT_PAGE_FILM) {
        amui_page_film(at->id);
    } else if (at->kind == DV_SPOT_FACT) {
        amui.busy = 1;
        amui_tell(AMUI_TELL_FACT, i);
        amui.busy = 0;
    } else if (at->kind == DV_SPOT_ARTICLE) {
        amui_article_open(i);
    } else if (at->kind == DV_SPOT_KEY) {
        amui_key(i, (int)at->from);
    } else if (at->kind == DV_SPOT_COMMENTS) {
        i += (int)at->from; /* the part of the album that has them */
        if (i < s->message_count) {
            amui_comments(s->messages[i].id);
        }
    } else {
        amui_link(at->url);
    }
}

/* The files' circles as things are now. */
static void amui_files_show(int disk)
{
    const tg_gui_state *s = amui.state;
    dv_files *now = &amui.history.files;
    static dv_files was;
    int stale = 0;
    int i;

    was = *now;
    files_look(&amui.wanted, s, now, disk);
    amui.files_moved = 0;
    for (i = 0; i < s->message_count; ++i) {
        stale = stale || now->state[i] != was.state[i] ||
                (now->state[i] == DV_FILE_MOVES &&
                 (now->percent != was.percent ||
                  strcmp(now->done, was.done) != 0));
    }
    if (stale) {
        amui_redraw(amui.chat);
    }
    amui_side_files(disk);
}

/* What is being heard, whichever chat it is in: a voice message, a song
   that is still arriving, or one that is on the disk. */
static unsigned long amui_heard_id(void)
{
    return voice_message() != 0UL  ? voice_message()
           : tune_message() != 0UL ? tune_message()
                                   : tg_voice_message();
}

static int amui_heard_here(void)
{
    const tg_gui_state *s = amui.state;

    return s->open_chat_valid && s->open_chat.peer_id_hi == amui.heard_hi &&
           s->open_chat.peer_id_lo == amui.heard_lo;
}

static int amui_heard_held(void)
{
    return voice_message() != 0UL  ? voice_paused()
           : tune_message() != 0UL ? tune_paused()
                                   : tg_voice_held();
}

static void amui_heard_hold(int on)
{
    if (voice_message() != 0UL) {
        voice_pause(on);
    } else if (tune_message() != 0UL) {
        tune_pause(on);
    } else {
        tg_voice_hold(on);
    }
}

static int amui_heard_part(void)
{
    unsigned long all;

    if (voice_message() != 0UL) {
        return voice_at();
    }
    if (tune_message() != 0UL) {
        return tune_at();
    }
    all = tg_voice_long_ms() / 1000UL;
    all = all != 0UL ? tg_voice_heard_ms() / all : 0UL;
    return all > 1000UL ? 1000 : (int)all;
}

static unsigned long amui_heard_secs(void)
{
    return voice_message() != 0UL  ? voice_seconds()
           : tune_message() != 0UL ? tune_seconds()
                                   : tg_voice_heard_ms() / 1000UL;
}

/* Whether its pace can change: not in the system's player, unless ours
   takes that file too. */
static int amui_heard_paces(void)
{
    return voice_message() != 0UL || tune_message() != 0UL ||
           amui.heard_file[0] != '\0';
}

/* The strip as it is now. */
static const dv_hear *amui_hear_is(void)
{
    static char time[24];
    static dv_hear v;
    const dv_files *f = &amui.history.files; /* as the bubble says */
    unsigned long secs = f->voice_secs;
    int pace = heard_pace(voice_message() == 0UL);
    int here = amui_heard_here() && amui.heard_song;
    unsigned long id = amui_heard_id();

    sprintf(time, "%lu:%02lu", secs / 60UL, secs % 60UL);
    v.who = amui.heard_who;
    v.where = amui.heard_where;
    v.time = time;
    v.pace = amui_heard_paces() ? heard_pace_text(pace) : "";
    v.fast = pace != 100;
    v.paused = f->voice_paused;
    v.permille = f->voice_at;
    v.song = amui.heard_song;
    v.prev = here && heard_beside(amui.state, id, -1, 0) >= 0;
    v.next = here && (heard_shuffle()
                          ? 1
                          : heard_beside(amui.state, id, 1, 0) >= 0);
    v.repeat = heard_repeat();
    v.shuffle = heard_shuffle();
    return &v;
}

static void amui_hear_paint(dv_canvas *c, int x, int y, int w, int over)
{
    dv_hear_paint(c, amui_hear_is(), x, y, w, over);
}

/* The line of what is heard follows the mouse, at x in its view; the sound
   once it is let go. */
static void amui_line_to(int x)
{
    dv_files *f = &amui.history.files;
    int at = dv_line_at(x - amui.line_x, amui.line_w);

    if (at != f->voice_at) {
        f->voice_at = at;
        if (f->voice != 0UL) {
            amui_redraw(amui.chat);
        }
        amui_redraw(amui.hear);
    }
}

static void amui_line_press(amui_view *v, int from, int w, int x)
{
    amui.line_id = amui_heard_id();
    amui.line_x = from;
    amui.line_w = w;
    v->drag = AMUI_DRAG_HEAR;
    amui_line_to(x);
}

/* What is being heard, in its bubble and in the strip. */
static void amui_heard(void)
{
    dv_files *f = &amui.history.files;
    dv_files was;
    unsigned long id = amui_heard_id();

    was.voice = f->voice;
    was.voice_paused = f->voice_paused;
    was.voice_at = f->voice_at;
    was.voice_secs = f->voice_secs;
    f->voice = amui_heard_here() ? id : 0UL;
    f->voice_paused = amui_heard_held();
    if (amui_data(amui.chat)->drag != AMUI_DRAG_HEAR &&
        amui_data(amui.hear)->drag != AMUI_DRAG_HEAR) {
        f->voice_at = amui_heard_part();
    }
    f->voice_secs = amui_heard_secs();
    amui.state->voice_playing_id = f->voice;
    if (was.voice != f->voice || was.voice_paused != f->voice_paused ||
        was.voice_at / 10 != f->voice_at / 10 ||
        was.voice_secs != f->voice_secs) {
        if (was.voice != 0UL || f->voice != 0UL) {
            amui_redraw(amui.chat);
        }
        if (id != 0UL && amui.hear_on) {
            amui_redraw(amui.hear);
        }
    }
    if ((id != 0UL) != amui.hear_on) {
        amui.hear_on = id != 0UL;
        amui_show_me(amui.hear, amui.hear_on);
    }
    amui_side_files(0);
}

static void amui_hush(void)
{
    voice_stop();
    tg_voice_stop();
    amui.heard_file[0] = '\0';
    amui.heard_path[0] = '\0';
    (void)tg_voice_poll(); /* the news of it */
    amui.song_moves = amui.song_moves != 0 ? 2 : 0;
    if (tune_of() != 0UL) { /* nor when all of it is here */
        files_mute(&amui.wanted, tune_of());
        tune_stop();
    }
    amui_heard();
}

/* The strip's words: who sent it, and the chat when that says more. */
static void amui_heard_name(unsigned long id)
{
    const tg_gui_state *s = amui.state;
    const char *who = "";
    const column *c = &amui.about;
    char name[TG_GUI_NAME_MAX];
    int i;
    int k;

    if (id == AMUI_PAGE_SONG) {
        char title[96];
        char by[96];

        gifts_song_name(&amui.song, title, by, sizeof(title));
        amui.heard_song = 1;
        tg_gui_window_copy(amui.heard_who, sizeof(amui.heard_who), title);
        tg_gui_window_copy(amui.heard_where, sizeof(amui.heard_where), by);
        return;
    }
    amui.heard_song = 0;
    for (i = 0; i < s->message_count; ++i) {
        if (s->messages[i].id == id) {
            if (s->messages[i].playable == 3) { /* music has a name */
                amui.heard_song = 1;
                heard_begins(id);
                dv_file_name(&s->messages[i], name, sizeof(name));
                who = name;
            } else {
                who = s->messages[i].sender;
            }
            break;
        }
    }
    for (k = 0; i == s->message_count && k < c->hit_count; ++k) {
        if (column_has_files(c) && c->hits[k].index == id) {
            who = c->hits[k].name; /* it was heard from the third column */
        }
    }
    column_plain(amui.heard_where, sizeof(amui.heard_where), s->title);
    column_plain(amui.heard_who, sizeof(amui.heard_who),
                 who[0] != '\0' ? who : s->title);
    if (strcmp(amui.heard_who, amui.heard_where) == 0) {
        amui.heard_where[0] = '\0';
    }
}

/* Faster, or as it is again. A file the system's player has goes on in
   ours, which can. */
static void amui_hear_faster(unsigned long id)
{
    int song = voice_message() == 0UL;
    int at = amui_heard_part();
    int held = amui_heard_held();

    heard_pace_next(song);
    amui_look_save();
    voice_pace(heard_pace(0));
    tune_pace(heard_pace(1));
    if (song && tune_message() == 0UL && amui.heard_file[0] != '\0') {
        tg_voice_stop();
        (void)tg_voice_poll();
        if (tune_file(id, amui.heard_file, 1)) {
            tune_seek(at);
            tune_pause(held);
        } else if (tg_voice_start(amui.heard_file, id) == TG_VOICE_OK) {
            tg_voice_seek(at);
            tg_voice_hold(held);
        }
        amui.heard_file[0] = '\0';
    }
    amui_heard();
    amui_redraw(amui.hear);
}

static void amui_file(int mi, int play);
static int amui_page_beside(int way);
static int amui_moving(void);

/* A song in our player, or in the system's. 1 = it is heard. */
static int amui_song_start(unsigned long id, const char *path)
{
    if (tune_file(id, path, heard_pace(1) != 100)) {
        ;
    } else if (tg_voice_start(path, id) != TG_VOICE_OK) {
        return 0;
    } else if (tune_takes(path)) {
        tg_gui_window_copy(amui.heard_file, sizeof(amui.heard_file), path);
    }
    if (path != amui.heard_path) {
        tg_gui_window_copy(amui.heard_path, sizeof(amui.heard_path), path);
    }
    return 1;
}

/* The strip was clicked. */
static void amui_hear_do(int what)
{
    unsigned long id = amui_heard_id();

    if (id == 0UL) {
        return;
    }
    if (what == DV_HEAR_END) {
        amui_hush();
    } else if (what == DV_HEAR_HOLD) {
        amui_heard_hold(!amui_heard_held());
        amui_heard();
    } else if (what == DV_HEAR_PACE) {
        amui_hear_faster(id);
    } else if (what == DV_HEAR_REPEAT || what == DV_HEAR_SHUFFLE) {
        if (what == DV_HEAR_REPEAT) {
            heard_repeat_next();
        } else {
            heard_shuffle_turn();
        }
        amui_look_save();
        amui_redraw(amui.hear);
    } else if (id == AMUI_PAGE_SONG &&
               (what == DV_HEAR_PREV || what == DV_HEAR_NEXT)) {
        (void)amui_page_beside(what == DV_HEAR_NEXT ? 1 : -1);
    } else if (id == AMUI_PAGE_SONG) {
        ; /* no message to go to */
    } else if (what == DV_HEAR_PREV || what == DV_HEAR_NEXT) {
        what = amui_heard_here() && !amui.busy
                   ? heard_beside(amui.state, id,
                                  what == DV_HEAR_NEXT ? 1 : -1, 0)
                   : -1;
        if (what >= 0) {
            amui_file(what, 1);
        }
    } else if (!amui.busy) {
        if (!amui_heard_here() && amui.heard_at != AMUI_NO_CHAT) {
            amui_open_index(amui.heard_at);
        }
        if (amui_heard_here()) {
            amui_jump(id);
        }
    }
}

/* Message `id`, which can be seen once or for some seconds, is seen now. */
static void amui_once_begins(unsigned long id)
{
    const tg_gui_state *s = amui.state;
    int k;

    for (k = 0; k < s->message_count; ++k) {
        const tg_gui_message *m = &s->messages[k];

        if (m->id != id || m->ttl == 0UL || m->is_own) {
            continue;
        }
        amui.once_id = id;
        amui.once_until = m->ttl >= 0x7fffffffUL
                              ? (time_t)0
                              : time(0) + (time_t)m->ttl;
        amui.once_hi = m->has_photo ? m->photo_id_hi : 0UL;
        amui.once_lo = m->has_photo ? m->photo_id_lo : 0UL;
        amui.once_path[0] = '\0';
        if (m->has_document &&
            !tg_gui_session_saved_path(id, amui.once_path,
                                       sizeof(amui.once_path))) {
            amui.once_path[0] = '\0';
        }
        amui_toast(m->playable == 2 || m->round ? TG_STR(MSG_M_ONCE_HEARD)
                                                : TG_STR(MSG_M_ONCE_SEEN));
        return;
    }
}

/* It is played: its dot goes. */
static void amui_heard_told(unsigned long id)
{
    int busy = amui.busy;

    amui.busy = 1;
    if (tg_gui_session_heard(id, stdout)) {
        amui_redraw(amui.chat);
        amui_once_begins(id);
    }
    amui.busy = busy;
}

/* What can be seen once goes when it is not seen any more; what lasts some
   seconds, when they are over. */
static void amui_once_beat(void)
{
    static const int kinds[4] = {
        TG_GUI_PHOTO_KIND_INLINE, TG_GUI_PHOTO_KIND_LARGE,
        TG_GUI_PHOTO_KIND_FULL, TG_GUI_PHOTO_KIND_ORIGINAL};
    tg_gui_state *s = amui.state;
    unsigned long id = amui.once_id;
    char path[200];
    int seen;
    int k;

    if (amui.view_window != 0 && cine_film() == 0 && amui.photo.look.once &&
        !amui.photo.look.film && amui.photo.rgb != 0 &&
        !amui.photo.look.rough && amui.photo.id != id) {
        amui_heard_told(amui.photo.id); /* it is there now, and seen */
        return;
    }
    if (id == 0UL) {
        return;
    }
    seen = amui.view_window != 0 && amui.photo.id == id;
    if (amui.once_until != (time_t)0 ? time(0) < amui.once_until
                                     : seen || amui_heard_id() == id) {
        return;
    }
    if (seen) {
        amui_view_close();
    } else if (amui_heard_id() == id) {
        amui_hush();
    }
    amui.once_id = 0UL;
    if (amui.once_path[0] != '\0') {
        (void)remove(amui.once_path);
    }
    for (k = 0; (amui.once_hi != 0UL || amui.once_lo != 0UL) && k < 4; ++k) {
        if (tg_gui_session_photo_cache_path(path, sizeof(path), amui.once_hi,
                                            amui.once_lo, kinds[k]) == 0) {
            (void)remove(path);
        }
    }
    for (k = 0; k < s->message_count; ++k) {
        if (s->messages[k].id == id && s->messages[k].ttl != 0UL) {
            if (tg_gui_session_saved_path(id, path, sizeof(path))) {
                (void)remove(path); /* it began before it was all here */
            }
            (void)files_drop(&amui.wanted, id);
            tg_gui_message_gone(&s->messages[k], 0);
            amui_files_show(1);
            amui_redraw(amui.chat);
        }
    }
}

static void amui_heard_from(unsigned long id);

/* The video that has just begun, message mi's, on the whole screen. */
static void amui_cine_show(int mi)
{
    if (amui.view_window != 0) {
        amui_view_set(mi);
        amui_redraw(amui.view);
    } else {
        amui_view_open(mi);
        if (amui.view_window == 0) { /* iconified meanwhile */
            amui_cine_end();
            return;
        }
    }
    amui_heard_told(amui.state->messages[mi].id);
    amui_reel_start();
}

/* The sound file of message `id` is here: a voice message is heard in the
   window, music through Reggae, anything else in the player of the
   settings. */
static void amui_hear(unsigned long id, const char *path)
{
    tg_gui_state *s = amui.state;
    int rc = -1;
    int i;

    for (i = 0; i < s->message_count; ++i) {
        if (s->messages[i].id == id && s->messages[i].resend_kind == 2 &&
            !amui_film_is_bad(id)) {
            amui_files_show(1);
            amui_films_beat(); /* it moves where it is */
            if (!amui_film_is_bad(id)) {
                return;
            }
        }
    }
    if (amui.tale_window != 0) {
        return; /* a story is being watched: it is there for later */
    }
    amui_hush();
    for (i = 0; i < s->message_count; ++i) {
        if (s->messages[i].id != id ||
            ((s->messages[i].playable != 1 ||
              s->messages[i].resend_kind == 2) &&
             !s->messages[i].page_film)) {
            continue;
        }
        if (amui.view_window != 0 && amui.photo.id != id) {
            return; /* something else is being looked at */
        }
        amui_cine_end();
        if (cine_open(path, id)) {
            amui_cine_show(i);
            return;
        }
    }
    if (cine_film() != 0) {
        return; /* the video that was opened meanwhile has the sound */
    }
    if (tg_voice_file_is_opus(path)) {
        rc = voice_play(path, id);
        if (rc == VOICE_NOT_READ || rc == VOICE_NO_MEMORY) {
            amui_toast(rc == VOICE_NOT_READ ? TG_STR(MSG_ST_VOICE_NOT_READ)
                                            : TG_STR(MSG_ST_VOICE_NO_MEMORY));
            return;
        }
    } else {
        for (i = 0; i < s->message_count; ++i) {
            if (s->messages[i].id == id && s->messages[i].playable >= 2) {
                /* a song, or a voice message that is no Opus: Telegram
                   makes one of any small Ogg */
                rc = amui_song_start(id, path) ? VOICE_OK : -1;
                break;
            }
        }
        if (i == s->message_count && id == amui.hit_sound) {
            rc = amui_song_start(id, path) ? VOICE_OK : -1;
        }
    }
    if (rc != VOICE_OK) {
        tg_gui_open_play(s, path, 0);
        amui_toast(s->status);
        return;
    }
    amui_heard_from(id);
}

/* The song that comes down is heard as soon as there is enough of it. */
static void amui_tune_tap(unsigned long at, const unsigned char *bytes,
                          unsigned long len)
{
    tune_put(at, bytes, len);
}

static void amui_tune_wait(void)
{
    const tg_gui_state *s = amui.state;
    unsigned long id;
    int i;

    if (!amui.wanted.moving || !amui.wanted.item[0].play ||
        !tg_gui_session_file_here(&amui.wanted.item[0].file)) {
        return;
    }
    id = amui.wanted.item[0].file.msg_id;
    if (id == amui.hit_sound && amui.hit_song && cine_film() == 0 &&
        tune_wait(id, tg_gui_session_transfer_size())) {
        tg_gui_session_transfer_set_tap(amui_tune_tap);
        return;
    }
    for (i = 0; i < s->message_count; ++i) {
        if (s->messages[i].id == id && s->messages[i].playable == 3 &&
            cine_film() == 0 &&
            tune_wait(id, tg_gui_session_transfer_size())) {
            tg_gui_session_transfer_set_tap(amui_tune_tap);
        }
        if (s->messages[i].id == id && s->messages[i].playable == 1 &&
            s->messages[i].resend_kind != 2) {
            early_wait(id, dv_chat_length(&s->messages[i]));
        }
        if (s->messages[i].id == id && s->messages[i].page_film) {
            early_wait(id, s->messages[i].page_secs * 1000UL);
        }
    }
}

/* The video that comes down begins as soon as there is enough of it, unless
   something else is being looked at. */
static void amui_early_beat(void)
{
    const tg_gui_state *s = amui.state;
    unsigned long id = early_of();
    int i;

    if (!early_step() || amui.locked || cine_film() != 0 ||
        !amui.wanted.moving || !amui.wanted.item[0].play ||
        !tg_gui_session_file_here(&amui.wanted.item[0].file) ||
        amui.tale_window != 0 ||
        (amui.view_window != 0 && amui.photo.id != id)) {
        return;
    }
    for (i = 0; i < s->message_count; ++i) {
        if (s->messages[i].id == id) {
            amui_hush();
            if (cine_take(early_take(), id)) {
                amui_cine_show(i);
            } else {
                early_end(); /* another player may have it, once here */
            }
            return;
        }
    }
}

/* The download is over, and `path` is where it is. 1 = the video was being
   played, and goes on or is closed. */
static int amui_early_over(unsigned long id, int ok, const char *path)
{
    int taken = early_taken() && early_of() == id;
    int i;

    if (taken && (!ok || !early_whole(path))) {
        cine_close();
        for (i = 0; amui.view_window != 0 && i < amui.state->message_count;
             ++i) {
            if (amui.state->messages[i].id == id) {
                amui_view_set(i); /* its picture, as before */
                amui_redraw(amui.view);
                break;
            }
        }
        if (amui.view_window != 0 && i == amui.state->message_count) {
            amui_view_close();
        }
    }
    early_end();
    return taken;
}

/* While the network is waited for: the picture that is due. */
static void amui_cine_idle(void)
{
    static unsigned long last;
    unsigned long now = cine_clock();

    if (cine_film() != 0 && !amui.locked && amui.font != 0 &&
        (now - last >= AMUI_REEL_MS ||
         (!cine_held() && cine_now() >= film_next(cine_film())))) {
        last = now;
        amui_cine_reel();
    }
    (void)TimeDelay(UNIT_MICROHZ, 0UL, 4000UL);
}

static void amui_tune_beat(void)
{
    unsigned long id = tune_of();

    if (!tune_ready()) {
        return;
    }
    if (cine_film() != 0 ||
        (id == AMUI_PAGE_SONG
             ? !amui.song_moves
             : !amui.wanted.moving ||
                   !tg_gui_session_file_here(&amui.wanted.item[0].file))) {
        tune_stop(); /* it is heard when it is here, or not at all */
        return;
    }
    voice_stop();
    tg_voice_stop();
    amui.heard_file[0] = '\0';
    amui.heard_path[0] = '\0';
    (void)tg_voice_poll();
    if (tune_start()) {
        amui_heard_from(id);
    }
}

/* The download is over. 1 = its song is heard already. */
static int amui_tune_over(unsigned long id, int ok)
{
    tg_gui_session_transfer_set_tap(0);
    if (id == 0UL || tune_of() != id) {
        return 0;
    }
    tune_whole(ok);
    amui_tune_beat();
    if (tune_message() != id) {
        tune_stop();
        return 0;
    }
    return 1;
}

/* It is heard from now on: where it is from. */
static void amui_heard_from(unsigned long id)
{
    const tg_gui_state *s = amui.state;

    amui.heard_hi = s->open_chat.peer_id_hi;
    amui.heard_lo = s->open_chat.peer_id_lo;
    amui.heard_at = !s->in_search && !s->forum_open &&
                            s->selected_chat >= 0 &&
                            s->selected_chat < s->chat_count
                        ? s->chats[s->selected_chat].index
                        : AMUI_NO_CHAT;
    amui_heard_name(id);
    amui_heard();
    amui_heard_told(id);
}

/* A song of a person's page, once its file is here. */
static void amui_page_hear(const char *path)
{
    if (amui.tale_window != 0 || cine_film() != 0) {
        return; /* something is being watched: it is there for later */
    }
    amui_hush();
    if (tg_voice_file_is_opus(path)
            ? voice_play(path, AMUI_PAGE_SONG) == VOICE_OK
            : amui_song_start(AMUI_PAGE_SONG, path)) {
        amui_heard_from(AMUI_PAGE_SONG);
        return;
    }
    tg_gui_open_play(amui.state, path, 0);
    amui_toast(amui.state->status);
}

/* Song k of the page was clicked: held or on again if it is the one heard,
   else it is fetched and heard as it comes. */
static void amui_page_song(int k)
{
    const gifts *g = &amui.about.shown;
    char path[64];
    int same;

    if (amui.busy || k < 0 || k >= g->songs || rec_on()) {
        return;
    }
    same = g->song[k].file.id_hi == amui.song.file.id_hi &&
           g->song[k].file.id_lo == amui.song.file.id_lo;
    if (same && amui_heard_id() == AMUI_PAGE_SONG) {
        amui_heard_hold(!amui_heard_held());
        amui_heard();
        return;
    }
    if (same && amui.song_moves) {
        amui.song_moves = 1;
        return; /* it is heard when there is enough of it */
    }
    if (amui.song_moves) { /* another one now */
        amui.song_moves = 0;
        tg_gui_session_transfer_cancel();
        (void)tg_gui_session_transfer_end(0, 0UL);
        (void)amui_tune_over(AMUI_PAGE_SONG, 0);
        tune_stop();
        amui.about.shown.moving[0] = amui.about.shown.moving[1] = 0UL;
    }
    if (gifts_song_path(&g->song[k], path)) {
        if (amui_heard_id() == AMUI_PAGE_SONG) {
            amui_hush(); /* its name is still that of the one before */
        }
        amui.song = g->song[k];
        tg_gui_window_photo_cache_file_used(path);
        amui_page_hear(path);
        return;
    }
    if (amui_moving()) {
        amui_toast(TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
        return;
    }
    if (amui_heard_id() == AMUI_PAGE_SONG) {
        amui_hush();
    }
    amui.song = g->song[k];
    amui.busy = 1;
    amui.song_moves =
        tg_gui_session_story_film(&amui.song.file, path, stdout) == 0;
    amui.busy = 0;
    if (!amui.song_moves) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    if (cine_film() == 0 &&
        tune_wait(AMUI_PAGE_SONG, amui.song.file.size_lo)) {
        tg_gui_session_transfer_set_tap(amui_tune_tap);
    }
    amui.about.shown.moving[0] = amui.song.file.id_hi;
    amui.about.shown.moving[1] = amui.song.file.id_lo;
    amui.about.shown.percent = 0;
    amui_side_draw();
}

/* The one after it, or before; 0 = the page is closed, or that was the
   last. */
static int amui_page_beside(int way)
{
    int k = gifts_song_find(&amui.about.shown, amui.song.file.id_hi,
                            amui.song.file.id_lo);

    if (k < 0 || k + way < 0 || k + way >= amui.about.shown.songs) {
        return 0;
    }
    amui_page_song(k + way);
    return 1;
}

/* A piece more of it is here. */
static void amui_page_moved(unsigned long done, unsigned long total)
{
    int percent = total == 0UL    ? 0
                  : done >= total ? 100
                                  : (int)(done / (total / 100UL + 1UL));

    if (amui.about.shown.moving[1] == amui.song.file.id_lo &&
        percent != amui.about.shown.percent) {
        amui.about.shown.percent = percent;
        if (amui.about.view == COLUMN_MUSIC) {
            amui_side_draw();
        }
    }
}

/* All of it, or no more of it. */
static void amui_page_over(int rc, const char *path)
{
    int heard = amui_tune_over(AMUI_PAGE_SONG, rc == 0);
    int wanted = amui.song_moves == 1;

    amui.song_moves = 0;
    amui.about.shown.moving[0] = amui.about.shown.moving[1] = 0UL;
    if (rc == 0) {
        tg_gui_window_photo_cache_file_changed(path);
        if (heard) {
            tg_gui_window_copy(amui.heard_path, sizeof(amui.heard_path),
                               path);
        } else if (wanted) {
            amui_page_hear(path);
        }
    } else if (tg_gui_session_last_transfer_error()[0] != '\0') {
        amui_toast(tg_gui_session_last_transfer_error());
    }
    amui_side_draw();
}

/* What there is to know of gift k. */
static void amui_gift_show(int k)
{
    char title[96];
    char text[640];

    if (amui.busy || k < 0 || k >= amui.about.shown.count) {
        return;
    }
    gifts_tell(&amui.about.shown, k, title, sizeof(title), text,
               sizeof(text));
    (void)amui_ask(amui.window, title, text, TG_STR(MSG_RQ_OK), 0);
}

/* Another piece of it goes to the device. The voice message right after it
   is next while its chat is open, or the song heard_beside says. */
static void amui_heard_beat(void)
{
    const tg_gui_state *s = amui.state;
    unsigned long id;
    int kind;
    int over;
    int i;

    amui_tune_beat();
    id = amui_heard_id();
    kind = voice_message() != 0UL ? 2 : 3;
    if (id == 0UL && !amui.hear_on) {
        return;
    }
    over = kind == 2               ? voice_step()
           : tune_message() != 0UL ? tune_step()
                                   : tg_voice_poll() == TG_VOICE_ENDED;
    if (over && amui.heard_song && heard_repeat() == 2 &&
        amui.heard_path[0] != '\0' &&
        amui_song_start(id, amui.heard_path)) {
        ; /* the same again, whichever chat is open */
    } else if (over && id == AMUI_PAGE_SONG) {
        if (!amui.busy) {
            (void)amui_page_beside(1);
        }
    } else if (over && !amui.busy && amui_heard_here() && amui.heard_song) {
        i = heard_beside(s, id, 1, 1);
        if (i >= 0) {
            amui_file(i, 1);
        }
    } else if (over && !amui.busy && amui_heard_here()) {
        for (i = 0; i + 1 < s->message_count; ++i) {
            if (s->messages[i].id == id) {
                if (s->messages[i + 1].playable == kind) {
                    amui_file(i + 1, 1);
                }
                break;
            }
        }
    }
    amui_heard();
}

/* ---- A voice message recorded here ---- */

#define AMUI_VOICE_FILE "T:Amigram-voice.ogg"

/* The button beside the composer: a microphone while nothing is written. */
static void amui_go_icon(void)
{
    const tg_gui_state *s = amui.state;
    int icon = s->input[0] == '\0' && s->edit_to_id == 0UL && !rec_on() &&
                       !carry_here(s)
                   ? DV_ICON_MIC
                   : DV_ICON_SEND;

    if (amui.go != 0 && amui.box == 0 && amui_data(amui.go)->icon != icon) {
        amui_data(amui.go)->icon = icon;
        amui_redraw(amui.go);
    }
}

static int amui_record_here(void)
{
    const tg_gui_state *s = amui.state;

    return s->open_chat_valid && s->open_chat.peer_id_hi == amui.told_hi &&
           s->open_chat.peer_id_lo == amui.told_lo;
}

static void amui_record_why(int rc)
{
    switch (rc) {
    case REC_NO_MEMORY:
        amui_toast(TG_STR(MSG_ST_VOICE_NO_MEMORY));
        break;
    case REC_NO_AHI:
        amui_toast(AMUI_NO_SOUND_IN);
        break;
    case REC_NOT_WRITTEN:
        amui_toast(AMUI_NO_VOICE_FILE);
        break;
    default:
        break;
    }
}

/* Whether something else is being moved; a GIF nobody asked for makes room
   and comes down later. */
static int amui_moving(void)
{
    if (export_moves()) { /* nor is an export in a hurry */
        tg_gui_session_transfer_cancel();
        (void)tg_gui_session_transfer_end(0, 0UL);
        export_file_again();
    }
    if (files_shown_moves(&amui.wanted)) {
        tg_gui_session_transfer_cancel();
        (void)tg_gui_session_transfer_end(0, 0UL);
        (void)files_ended(&amui.wanted, amui.state, 1, "");
        amui_files_show(1);
    }
    return tg_gui_session_transfer_busy() != 0;
}

/* Heard once is for a person, as elsewhere. */
static int amui_record_may_once(void)
{
    const tg_gui_chat *row = tg_gui_open_chat_row(amui.state);

    return row != 0 && !row->is_bot && !tg_gui_open_chat_is_self(amui.state) &&
           tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) == 0;
}

/* on: 0 = no more, 1 = it begins, -1 = a pause or on again, -2 = it is to
   be heard once, or as often as wished. */
static void amui_record(int on)
{
    const tg_gui_state *s = amui.state;
    int rc;

    if (on < 0 && rec_on()) {
        if (on == -1) {
            rec_pause(!rec_paused());
        } else if (amui_record_may_once()) {
            amui.record_once = !amui.record_once;
            if (amui.record_once) {
                amui_toast(TG_STR(MSG_M_VOICE_ONCE));
            }
        }
        amui_redraw(amui.input);
        return;
    }
    if (on <= 0) {
        rec_drop();
    } else if (!rec_on() && !amui.busy && amui.box == 0 &&
               tg_gui_session_is_open() && s->open_chat_valid) {
        if (amui_moving()) {
            amui_toast(TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
            return;
        }
        amui_hush();
        rc = rec_begin();
        if (rc != REC_OK) {
            amui_record_why(rc);
            return;
        }
        amui.told_hi = s->open_chat.peer_id_hi;
        amui.told_lo = s->open_chat.peer_id_lo;
        amui.record_once = 0;
    }
    amui_go_icon();
    amui_redraw(amui.input);
    amui_activate(amui.input);
}

static void amui_record_beat(void)
{
    int rc;

    if (!rec_on()) {
        return;
    }
    rc = rec_step();
    if (!amui_record_here()) { /* another chat was opened */
        rec_drop();
    }
    amui_record_why(rc);
    amui_go_icon();
    amui_redraw(amui.input);
}

/* It is over, and goes. */
static void amui_record_send(void)
{
    static unsigned char wave[WAVES_BYTES];
    tg_gui_state *s = amui.state;
    unsigned long len = 0UL;
    int here = amui_record_here();
    int rc;

    if (amui.busy) {
        return;
    }
    rc = here ? rec_end(AMUI_VOICE_FILE, wave, &len) : REC_SHORT;
    rec_drop();
    amui_go_icon();
    amui_redraw(amui.input);
    if (rc != REC_OK) {
        amui_record_why(rc);
        return;
    }
    s->status[0] = '\0';
    amui.busy = 1;
    amui.rate_at = (time_t)0;
    amui.rate = 0UL;
    tg_gui_session_upload_reply(s->reply_to_id);
    tg_gui_session_upload_voice(wave, len);
    tg_gui_session_upload_once(amui.record_once && amui_record_may_once());
    if (s->typing_send) {
        (void)tg_gui_session_doing_step(5, stdout);
    }
    rc = tg_gui_session_transfer_start_upload(AMUI_VOICE_FILE, "", stdout);
    amui.busy = 0;
    if (rc != 0) {
        tg_gui_session_upload_reply(0UL);
        tg_gui_frontend_transfer_line(s, 2, rc, "");
        amui_toast(s->status);
        return;
    }
    amui.voice_up = 1;
    tg_gui_frontend_transfer_name_set(TG_STR(MSG_S_W_VOICE));
    s->reply_to_id = 0UL;
    s->reply_sender[0] = '\0';
    s->reply_snippet[0] = '\0';
    amui_bar();
    amui.upload_title[0] = '\0';
    amui.upload_text[0] = '\0';
    amui.upload_done = 0;
    amui_upload_show(1);
}

/* The next one that waits, once nothing else is being moved. */
static void amui_files_next(void)
{
    tg_gui_state *s = amui.state;

    if (rec_on() || amui.wanted.count == 0 || amui.wanted.moving || amui.busy ||
        !tg_gui_session_is_open()) {
        return;
    }
    s->status[0] = '\0';
    amui.busy = 1;
    if (files_next(&amui.wanted, s)) {
        amui_tune_wait();
        amui_files_show(0);
        amui_toast(s->status); /* why not, when it did not start */
    }
    amui.busy = 0;
}

/* Message mi's file is wanted: here already, it is opened; on its way, it
   is given up; else it comes down, to be played then if it can be. */
static void amui_file(int mi, int play)
{
    tg_gui_state *s = amui.state;
    const tg_gui_message *m = &s->messages[mi];
    char path[200];

    if (viewer_takes(m)) {
        if (dv_message_page_at(m) < 0L && dv_pictures_waits(m)) {
            dv_pictures_want(m->photo_id_hi, m->photo_id_lo);
            amui_redraw(amui.chat); /* asked for as it is painted */
            return;
        }
        amui_view_open(mi);
        return;
    }
    {
        static char page[DV_URL_MAX]; /* the one it leads to */

        page[0] = '\0';
        if (dv_page_link(m, page, sizeof(page)) || m->photo_is_link) {
            if (page[0] != '\0' || tg_gui_first_url(m, page, sizeof(page))) {
                amui_link(page);
            }
            return;
        }
    }
    if (!m->has_document || m->resend_kind == 1 || m->id == 0UL) {
        return;
    }
    s->status[0] = '\0';
    if (play && m->resend_kind == 2) {
        amui.film_asked = m->id;
    }
    if (play && !m->round && amui_film_find(m->id) >= 0) {
        amui_film_hold(amui_film_find(m->id));
        return;
    }
    if (play && amui_heard_here() && amui_heard_id() == m->id) {
        amui_heard_hold(!amui_heard_held());
        amui_heard();
        return;
    }
    if (play && m->playable && files_asked(&amui.wanted, m->id)) {
        return; /* it came by itself: heard once it is here */
    }
    if (files_drop(&amui.wanted, m->id)) {
        amui.gif_no[amui.gif_no_at++ % AMUI_NO] = m->id;
        amui_files_show(0);
        return;
    }
    if (play ? files_path(m, path, sizeof(path))
             : tg_gui_session_saved_path(m->id, path, sizeof(path))) {
        amui.busy = 1;
        if (m->playable) {
            amui_hear(m->id, path);
            s->status[0] = '\0';
        } else {
            tg_gui_open_saved(s, m->id, 0, &amui_act_ui);
        }
        amui.busy = 0;
        amui_toast(s->status);
        return;
    }
    if (files_add(&amui.wanted, m->id, play && m->playable)) {
        amui_files_show(1); /* it may have been deleted by hand */
        amui_files_next();
    }
}

/* The video, or the GIF, that the link of message `id` leads to: played,
   or first of all brought here. */
static void amui_page_film(unsigned long id)
{
    tg_gui_state *s = amui.state;
    char path[200];
    int i;

    for (i = 0; i < s->message_count && s->messages[i].id != id; ++i) {
    }
    if (i == s->message_count || !s->messages[i].page_film || amui.busy) {
        return;
    }
    if (files_drop(&amui.wanted, id)) {
        amui_files_show(0);
    } else if (files_path(&s->messages[i], path, sizeof(path))) {
        s->status[0] = '\0';
        amui.busy = 1;
        amui_hear(id, path);
        amui.busy = 0;
    } else if (files_add(&amui.wanted, id, 1)) {
        amui_files_show(1);
        amui_files_next();
    }
}

/* The button was let go on the file it was pressed on. */
/* A picture suggested to this account was clicked: 1 = it is taken, or not
   wanted; 0 = it is to be seen. */
static int amui_offer_click(int mi)
{
    const tg_gui_message *m = &amui.state->messages[mi];
    unsigned long hi = m->photo_id_hi;
    unsigned long lo = m->photo_id_lo;
    char why[AMUI_WHY];
    int k;
    int rc;

    if (m->is_system != 1 || !m->has_photo) {
        return 0;
    }
    k = amui_ask(amui.window, m->text, TG_STR(MSG_X_PHOTO_TAKE),
                 TG_STR(MSG_X_PHOTO_TAKE_GO), 0);
    if (k != 1 || amui.busy) {
        return k != 2;
    }
    amui.busy = 1;
    rc = tg_gui_session_photo_take(hi, lo, why, sizeof(why), stdout);
    amui.busy = 0;
    amui_told(rc, why, TG_STR(MSG_ST_PICTURE_CHANGED));
    amui_redraw_all();
    return 1;
}

static void amui_file_click(void)
{
    const tg_gui_state *s = amui.state;
    int i;

    for (i = 0; i < s->message_count && !amui.busy; ++i) {
        if (amui.press_id != 0UL && s->messages[i].id == amui.press_id) {
            unsigned long id = amui.press_id;

            if (amui_offer_click(i)) {
                break;
            }
            for (i = 0; i < s->message_count && s->messages[i].id != id;
                 ++i) { /* others may have come meanwhile */
                ;
            }
            if (i < s->message_count) {
                amui_file(i, 1);
            }
            break;
        }
    }
    amui.press_id = 0UL;
}

/* What came of asking for the words of a voice message. */
static void amui_said(int rc, const char *why)
{
    if (rc == 4) {
        amui_toast(TG_STR(MSG_X_NO_WORDS));
    } else if (rc != 0) {
        amui_refused(rc, why);
    }
}

/* The words of the voice message `id`, there or away. */
static void amui_say(unsigned long id)
{
    char why[AMUI_WHY];
    int i;

    for (i = 0; i < amui.state->message_count && !amui.busy; ++i) {
        if (id != 0UL && amui.state->messages[i].id == id) {
            amui_said(said_press(amui.state, i, why, sizeof(why)), why);
            amui_redraw(amui.chat);
            break;
        }
    }
    amui.press_id = 0UL;
}

/* The chat the message, or the messages selected, are to go to. */
static void amui_forward_begin(unsigned long id, int many)
{
    if (tg_gui_topics_listed(amui.state)) {
        tg_gui_session_topics_leave();
    }
    amui_lists_page(0);
    amui.find = 0;
    amui.forward_id = id;
    amui.forward_many = many;
    amui.forward_hits = 0; /* whatever was waiting before it */
    amui_card.phone[0] = '\0';
    amui_beside_look(); /* the search's strip is wanted */
    amui_show_me(amui.pick, 1);
    amui_redraw(amui.pick);
}

/* Which messages are selected has changed. */
static void amui_picked(void)
{
    amui_bar(); /* the answer being written stops */
    amui_redraw(amui.header);
    amui_redraw(amui.chat);
}

/* The photos asked for from a menu, each once it is here. */
static void amui_photo_wanted(void)
{
    static viewer one;

    if (amui.wants == 0) {
        return;
    }
    one.photo_hi = amui.want[0][0];
    one.photo_lo = amui.want[0][1];
    if (amui_photo_keep(&one)) {
        --amui.wants;
        memmove(amui.want[0], amui.want[1],
                (size_t)amui.wants * sizeof(amui.want[0]));
    }
}

static void amui_photo_want(unsigned long hi, unsigned long lo)
{
    if (amui.wants < AMUI_WANTS) {
        amui.want[amui.wants][0] = hi;
        amui.want[amui.wants][1] = lo;
        ++amui.wants;
    }
}

/* The message the strip shows, answered in a chat still to be chosen. */
static void amui_reply_elsewhere(void)
{
    tg_gui_state *s = amui.state;

    if (s->reply_to_id == 0UL || !tg_gui_session_reply_take(s->reply_to_id)) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    amui_there.id = s->reply_to_id;
    amui_there.quote_id =
        s->reply_quote_id == s->reply_to_id ? s->reply_quote_id : 0UL;
    strcpy(amui_there.quote, s->reply_quote);
    strcpy(amui_there.sender, s->reply_sender);
    strcpy(amui_there.snippet, s->reply_snippet);
    amui_compose_end();
    s->status[0] = '\0';
    amui_forward_begin(AMUI_FORWARD_REPLY, 0);
    amui_activate(amui.search);
}

static void amui_answer_do(int what)
{
    if (what == AMUI_REPLY_THERE) {
        amui_reply_elsewhere();
    } else if (what == AMUI_OVER) {
        amui.over = !amui.over;
        amui_activate(amui.input);
    } else if (amui.bar_what == AMUI_BAR_PAGE) {
        carry_page_off();
        amui_bar();
        amui_activate(amui.input);
    } else {
        amui_compose_end();
        amui_activate(amui.input);
    }
}

/* The words selected in a message, in the language of the program. */
static void amui_translate_part(void)
{
    static char part[TG_GUI_MSG_TEXT_MAX];
    static char got[TG_GUI_INPUT_MAX];
    static char body[TG_GUI_MSG_TEXT_MAX + 320];
    char answers[96];
    char why[AMUI_WHY];
    int rc;

    if (amui.busy || dv_chat_selected(&amui.history, amui.state, part,
                                      sizeof(part)) == 0UL) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_translate_text(amui.state, part,
                                       TG_STR_U8(MSG_S_LANGUAGE_CODE), got,
                                       sizeof(got), why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    sprintf(answers, "%.40s|%.40s", TG_STR(MSG_MENU_COPY),
            TG_STR(MSG_W_CLOSE));
    tg_gui_requester_text(body, sizeof(body), got, 30);
    if (amui_login_ask(0, TG_STR(MSG_G_TRANSLATE), body, answers) == 1) {
        amui_toast(tg_gui_clip_write_text(got)
                       ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                       : TG_STR(MSG_ST_COPY_FAILED));
    }
}

static void amui_copy_link(unsigned long id)
{
    static char link[TG_GUI_REPLY_MAX * 2];
    char why[AMUI_WHY];
    int rc;

    why[0] = '\0';
    amui.busy = 1;
    rc = tg_gui_session_message_link(id, link, sizeof(link), why,
                                     sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 0 && !tg_gui_clip_write_text(link)) {
        amui_toast(TG_STR(MSG_ST_COPY_FAILED));
    } else {
        amui_told(rc, why, TG_STR(MSG_ST_COPIED_TO_CLIPBOARD));
    }
}

static void amui_act(int what, int mi)
{
    static char text[TG_GUI_MSG_TEXT_MAX];
    static char words[TG_GUI_MSG_TEXT_MAX];
    tg_gui_state *s = amui.state;
    unsigned long id = s->messages[mi].id;
    char why[AMUI_WHY];
    int rc;

    if (what == TG_GUI_CTX_FILE_PLAY && id != 0UL &&
        id == s->voice_playing_id) { /* it says Stop there */
        amui_hush();
        return;
    }
    if (what == TG_GUI_CTX_FILE_PLAY || what == TG_GUI_CTX_DOWNLOAD) {
        amui_file(mi, what == TG_GUI_CTX_FILE_PLAY);
        return;
    }
    s->status[0] = '\0';
    amui.busy = 1;
    switch (what) {
    case TG_GUI_CTX_FILE_OPEN:
    case TG_GUI_CTX_FILE_SHOW:
        tg_gui_open_saved(s, id, what == TG_GUI_CTX_FILE_SHOW, &amui_act_ui);
        break;
    case TG_GUI_CTX_REPLY:
        amui_compose_end();
        tg_gui_frontend_reply(s, mi);
        if (id == amui.history.sel_id && s->reply_to_id == id &&
            !tongue_changed(&s->messages[mi]) &&
            dv_chat_selected(&amui.history, s, s->reply_quote,
                             sizeof(s->reply_quote)) > 0UL) {
            /* the words selected in it are quoted: Telegram looks for them
               in the message, so not out of a translation */
            s->reply_quote_id = id;
            tg_gui_window_copy(s->reply_snippet, sizeof(s->reply_snippet),
                               s->reply_quote);
        }
        s->status[0] = '\0';
        break;
    case TG_GUI_CTX_EDIT:
        said_out(&s->messages[mi]);
        tongue_out(&s->messages[mi]);
        amui_compose_end();
        amui.later_id = 0UL;
        strcpy(amui.draft, s->input);
        tg_gui_frontend_edit(s, mi);
        if (s->edit_to_id != 0UL) {
            amui.editing = 1;
            amui_input_new();
        }
        s->status[0] = '\0';
        break;
    case TG_GUI_CTX_DELETE:
        tg_gui_frontend_delete(s, mi, &amui_act_ui);
        break;
    case TG_GUI_CTX_MSG_PIN:
        tg_gui_frontend_pin(s, mi, &amui_act_ui);
        break;
    case TG_GUI_CTX_POLL_RETRACT:
        (void)tg_gui_frontend_poll_vote(s, mi, 0UL, &amui_act_ui);
        break;
    case TG_GUI_CTX_POLL_STOP:
        tg_gui_frontend_poll_stop(s, mi, &amui_act_ui);
        break;
    case TG_GUI_CTX_RESEND:
        (void)tg_gui_frontend_resend(s, mi);
        break;
    case TG_GUI_CTX_SAVE_PHOTO:
        amui_photo_want(s->messages[mi].photo_id_hi,
                        s->messages[mi].photo_id_lo);
        amui_photo_wanted();
        break;
    case TG_GUI_CTX_HIDE:
        (void)tg_gui_session_hide(id, stdout);
        break;
    case TG_GUI_CTX_COPY:
        if (id != amui.history.sel_id ||
            dv_chat_selected(&amui.history, s, text, sizeof(text)) == 0UL) {
            tg_gui_message_words(&s->messages[mi], words, sizeof(words));
            tg_gui_strip_markers(text, sizeof(text), words);
        }
        tg_gui_window_copy(s->status, sizeof(s->status),
                           tg_gui_clip_write_text(text)
                               ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                               : TG_STR(MSG_ST_COPY_FAILED));
        break;
    case TG_GUI_CTX_FORWARD_SAVED:
        (void)tg_gui_frontend_forward(s, id, TG_GUI_SAVED_PEER_INDEX, "");
        break;
    case TG_GUI_CTX_FORWARD_TO:
        amui_forward_begin(id, 0);
        break;
    case TG_GUI_CTX_SELECT:
        tg_gui_pick_begin(s, mi);
        amui_picked();
        break;
    case TG_GUI_CTX_MSG_SENDER:
        why[0] = '\0';
        amui_edit_end();
        rc = tg_gui_session_message_sender(id, why, sizeof(why), stdout);
        if (rc != 0) {
            amui_refused(rc, why);
        } else {
            amui.busy = 0;
            amui_opened();
        }
        break;
    default:
        amui_tell(what, mi);
        break;
    }
    amui.busy = 0;
    amui_changed();
    amui_toast(s->status);
    amui_activate(what == TG_GUI_CTX_FORWARD_TO ? amui.search : amui.input);
}

/* ---- The open chat itself: its menu and its page ---- */

/* The chat to be muted for a time that a form asks for, 0 = none. */
static unsigned long amui_mute_of;
static int amui_mute_other;

static int amui_mute_ask(tg_gui_frontend_ui *ui, const char *title,
                         const char *text, const char *buttons)
{
    static char answers[NOTICES_ANSWERS];
    int pick;

    notices_answers(answers);
    pick = amui_login_ask(ui, title, text, answers);
    if (strcmp(answers, buttons) == 0) { /* no room for one more */
        return pick;
    }
    amui_mute_other = pick == NOTICES_ANOTHER;
    return pick < NOTICES_ANOTHER ? pick
           : amui_mute_other      ? 0
                                  : pick - 1;
}

static tg_gui_frontend_ui amui_mute_ui = {0, amui_act_show, amui_mute_ask};

/* tg_gui_frontend_mute, asking for how long. When a form is to ask,
   amui_mute_more opens it once amui.busy is over. */
static int amui_mute(unsigned long peer, int mute)
{
    int done;

    amui_mute_other = 0;
    amui_mute_of = 0UL;
    done = tg_gui_frontend_mute(amui.state, peer, mute, &amui_mute_ui);
    if (amui_mute_other) {
        amui_mute_of = peer;
        amui.state->status[0] = '\0';
    }
    return done;
}

static void amui_mute_more(void)
{
    if (amui_mute_of != 0UL) {
        amui_form_open(AMUI_FORM_MUTE);
    }
}

/* `ask`: for how long, in a requester; else until it is taken back. */
static void amui_chat_mute(int ask)
{
    column *c = &amui.about;

    amui.state->status[0] = '\0';
    amui.busy = 1;
    if ((ask ? amui_mute(c->peer, !c->muted)
             : tg_gui_frontend_mute(amui.state, c->peer, !c->muted, 0)) >
        0) {
        c->muted = !c->muted;
        tg_gui_session_refresh_chats();
    }
    amui.busy = 0;
    amui_redraw_all();
    amui_toast(amui.state->status);
    if (ask) {
        amui_mute_more();
    }
}

static void amui_chat_block(void);

static void amui_wide_do(void)
{
    tg_gui_state *s = amui.state;
    char why[AMUI_WHY];
    int rc;

    if (amui.busy) {
        return;
    }
    if (amui.wide_does == AMUI_WIDE_MUTE) {
        amui_chat_mute(0);
    } else if (amui.wide_does == AMUI_WIDE_UNBLOCK) {
        amui_chat_block();
    } else if (amui.wide_does == AMUI_WIDE_START) {
        strcpy(s->input, "/start");
        s->input_caret = 6;
        amui_send();
        amui_activate(amui.input);
    } else if (amui.wide_does == AMUI_WIDE_JOIN) {
        amui.busy = 1;
        rc = tg_gui_session_join_open(why, sizeof(why), stdout);
        amui.busy = 0;
        amui.about.has_page = 0; /* it says other things to a member */
        amui.about.has_mute = 0;
        amui_changed();
        if (rc != 0) {
            amui_refused(rc, why);
        }
        amui_activate(amui.input);
    }
}

static void amui_chat_block(void)
{
    column *c = &amui.about;

    amui.busy = 1;
    if (tg_gui_frontend_block(amui.state, c->peer, amui.state->title,
                              c->page.blocked, &amui_act_ui)) {
        c->page.blocked = tg_gui_session_user_blocked(c->peer, 0, stdout) == 1;
    }
    amui.busy = 0;
    amui_changed();
}

static void amui_chat_gone(unsigned long peer);

static void amui_chat_leave(unsigned long peer, const char *title)
{
    tg_gui_state *s = amui.state;
    char name[TG_GUI_NAME_MAX];
    int gone;

    s->status[0] = '\0';
    tg_gui_window_copy(name, sizeof(name), title);
    amui.busy = 1;
    gone = tg_gui_frontend_leave(s, peer, name, &amui_act_ui);
    amui.busy = 0;
    if (gone) {
        amui_chat_gone(peer);
    }
}

/* No chat is open any more, as when the program starts, if it was the one
   that has gone. */
static void amui_chat_gone(unsigned long peer)
{
    tg_gui_state *s = amui.state;

    if (peer != amui.about.peer) { /* the open one stays */
        tg_gui_session_refresh_chats();
        amui_changed();
        amui_toast(s->status);
        return;
    }
    amui_pick_off();
    amui_search_end();
    amui_side(0);
    column_forget(&amui.about, 0UL);
    s->selected_chat = -1;
    s->message_count = 0;
    s->msg_gen++;
    s->title[0] = '\0';
    s->subtitle[0] = '\0';
    s->open_chat_valid = 0;
    amui_compose_end();
    s->input[0] = '\0';
    amui_input_new();
    tg_gui_session_refresh_chats();
    amui_changed();
    amui_toast(s->status);
}

static void amui_chat_item(int id, int icon, const char *text)
{
    dv_menu_item *item;

    if (amui.actions.count >= DV_POPUP_MAX) {
        return;
    }
    item = &amui.actions.item[amui.actions.count++];
    item->id = id;
    item->icon = icon;
    item->apart = 0;
    item->face = 0;
    column_plain(item->text, sizeof(item->text), text);
}

static void amui_chat_menu(void)
{
    column *c = &amui.about;
    int kind = tg_gui_session_chat_kind(c->peer); /* 0 = a person */
    int owner;
    int k;

    amui_popup_close();
    if (c->has_page == 0 || c->has_mute == 0) {
        amui.busy = 1; /* its words depend on them */
        while (c->has_mute == 0 && column_step(c, amui.state, 1)) {
        }
        amui.busy = 0;
    }
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (!amui.side_on) {
        amui_chat_item(AMUI_CHAT_INFO, DV_ICON_INFO,
                       column_title(c)[0] != '\0' ? column_title(c)
                                                  : amui.state->title);
    }
    if (kind >= 0) {
        amui_chat_item(AMUI_CHAT_MUTE, c->muted ? DV_ICON_BELL : DV_ICON_SILENT,
                       c->muted ? TG_STR(MSG_G_UNMUTE) : TG_STR(MSG_G_MUTE));
        if (!c->muted) {
            amui_chat_item(AMUI_CHAT_TONE, DV_ICON_SOUND,
                           TG_STR(MSG_G_SOUND));
        }
    }
    if (kind == 0) {
        amui_chat_item(AMUI_CHAT_BLOCK, DV_ICON_BLOCK,
                       c->page.blocked ? TG_STR(MSG_G_UNBLOCK)
                                       : TG_STR(MSG_G_BLOCK));
        if (c->has_page > 0 && c->peer != TG_GUI_SAVED_PEER_INDEX &&
            strcmp(amui.state->subtitle, TG_STR(MSG_G_SEEN_BOT)) != 0) {
            amui_chat_item(AMUI_CHAT_CONTACT, DV_ICON_PERSON,
                           c->page.contact ? AMUI_TEXT_EDIT_CONTACT
                                           : AMUI_TEXT_ADD_CONTACT);
        }
        if (c->has_page > 0 && c->page.phone[0] != '\0') {
            amui_chat_item(AMUI_CHAT_SHARE, DV_ICON_FORWARD,
                           TG_STR(MSG_X_SHARE_CONTACT));
        }
        if (c->has_page > 0 && c->page.more &&
            c->peer != TG_GUI_SAVED_PEER_INDEX) {
            amui_chat_item(AMUI_CHAT_TTL, DV_ICON_LATER,
                           TG_STR(MSG_RQ_AUTO_DELETE));
        }
        if (c->peer != TG_GUI_SAVED_PEER_INDEX) {
            amui_chat_item(AMUI_CHAT_WALL, DV_ICON_PHOTO,
                           TG_STR(MSG_X_WALL_SET));
            amui_chat_item(AMUI_CHAT_THEME, DV_ICON_SMILE,
                           TG_STR(MSG_X_THEME_CHANGE));
        }
        if (c->has_page > 0 && c->page.contact) {
            amui_chat_item(AMUI_CHAT_FACE_SUGGEST, DV_ICON_SEND,
                           TG_STR(MSG_X_PHOTO_SUGGEST));
            amui_chat_item(AMUI_CHAT_FACE_GIVE, DV_ICON_PHOTO,
                           TG_STR(MSG_M_SET_FACE));
            if (c->page.given) {
                amui_chat_item(AMUI_CHAT_FACE_BACK, DV_ICON_BACK,
                               TG_STR(MSG_X_PHOTO_RESET));
            }
            amui_chat_item(AMUI_CHAT_FORGET, DV_ICON_UNPIN,
                           AMUI_TEXT_DROP_CONTACT);
        }
    }
    k = tg_gui_session_chat_can_edit(c->peer, 0, 0UL);
    owner = (k == 1 || k == 2) &&
            tg_gui_session_chat_owner(c->peer, stdout);
    if (k == 1 || k == 2) {
        amui_chat_item(AMUI_CHAT_EDIT, DV_ICON_EDIT,
                       k == 1 ? AMUI_TEXT_MANAGE_GROUP
                              : AMUI_TEXT_MANAGE_CHANNEL);
    }
    if (tg_gui_session_forum_open()) {
        amui_chat_item(AMUI_CHAT_TOPIC, DV_ICON_COMMENTS,
                       TG_STR(MSG_W_NEW_TOPIC));
    }
    if (tg_gui_session_forum_view() != 0) {
        amui_chat_item(AMUI_CHAT_AS_ONE, DV_ICON_COMMENTS,
                       tg_gui_session_forum_view() == 1
                           ? TG_STR(MSG_X_VIEW_MESSAGES)
                           : TG_STR(MSG_X_VIEW_TOPICS));
    }
    amui_chat_item(AMUI_CHAT_DATE, DV_ICON_CALENDAR, TG_STR(MSG_W_CAL_TITLE));
    if (amui.wide_does == AMUI_WIDE_NONE &&
        (amui.state->channel & TG_GUI_CHANNEL_COMMENTS) == 0) {
        amui_chat_item(AMUI_CHAT_LATER, DV_ICON_LATER, AMUI_TEXT_LATER);
    }
    if ((amui.state->channel & TG_GUI_CHANNEL_COMMENTS) == 0 &&
        tg_gui_session_export_may(c->peer)) {
        amui_chat_item(AMUI_CHAT_EXPORT, DV_ICON_SAVE, TG_STR(MSG_M_EXPORT));
    }
    if ((amui.state->channel & TG_GUI_CHANNEL_COMMENTS) == 0 &&
        tg_gui_session_stats_may(c->peer) == 1) {
        amui_chat_item(AMUI_CHAT_STATS, DV_ICON_POLL, TG_STR(MSG_M_STATS));
    }
    if (kind == 2 && (amui.state->channel & TG_GUI_CHANNEL_COMMENTS) == 0) {
        amui_chat_item(AMUI_CHAT_BOOST, DV_ICON_STAR, TG_STR(MSG_M_BOOST));
    }
    if (kind > 0 && !owner &&
        (amui.state->channel & TG_GUI_CHANNEL_COMMENTS) == 0) {
        amui_chat_item(AMUI_CHAT_REPORT, DV_ICON_INFO, TG_STR(MSG_X_REPORT));
    }
    if ((amui.state->channel & (TG_GUI_CHANNEL_LEFT |
                                TG_GUI_CHANNEL_COMMENTS)) == 0 &&
        !tg_gui_session_forum_open() && tg_gui_session_clear_may(c->peer)) {
        amui_chat_item(AMUI_CHAT_CLEAR, DV_ICON_CLOSE, TG_STR(MSG_M_CLEAR));
    }
    if (kind >= 0 && (amui.state->channel & (TG_GUI_CHANNEL_LEFT |
                                             TG_GUI_CHANNEL_COMMENTS)) == 0) {
        amui_chat_item(AMUI_CHAT_LEAVE,
                       kind == 0 ? DV_ICON_DELETE : DV_ICON_LEAVE,
                       kind == 0 ? TG_STR(MSG_G_DELETE_CHAT)
                                 : TG_STR(MSG_G_LEAVE));
    }
    if (owner) {
        amui_chat_item(AMUI_CHAT_REMOVE, DV_ICON_DELETE,
                       k == 1 ? AMUI_TEXT_DELETE_GROUP
                              : AMUI_TEXT_DELETE_CHANNEL);
    }
    if (amui.actions.count > 0) {
        amui.popup_what = AMUI_POPUP_CHAT;
        amui.popup_left = 1;
        amui_popup_show();
    }
}

/* What the chat has waiting for its time, in the place of its menu. */

/* The messages that wait, as their list has them. */
static char amui_waits[DV_POPUP_MAX][TG_GUI_POLL_ITEM_LEN];

static void amui_later_list(void)
{
    int n;
    int k;

    amui_toast(TG_STR(MSG_ST_READING_THE_SCHEDULED));
    amui.busy = 1;
    n = tg_gui_session_later_list(&amui_waits[0][0], TG_GUI_POLL_ITEM_LEN,
                                  DV_POPUP_MAX, stdout);
    amui.busy = 0;
    if (n <= 0) {
        amui_toast(n == 0 ? TG_STR(MSG_ST_NO_SCHEDULED_MESSAGES)
                          : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    amui_toast("");
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; k < n && k < DV_POPUP_MAX; ++k) {
        amui_chat_item(k, DV_ICON_LATER, amui_waits[k]);
    }
    amui.popup_what = AMUI_POPUP_LATER;
    amui.popup_left = 1;
    amui_popup_show();
}

static void amui_later_do(int k)
{
    static char words[TG_GUI_MSG_TEXT_MAX];

    if (k < 0 || k >= DV_POPUP_MAX) {
        return;
    }
    amui.later_row = k;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_LATER_NOW, DV_ICON_SEND, TG_STR(MSG_M_SEND_NOW));
    if (tg_gui_session_later_text(k, words, sizeof(words)) != 0UL) {
        amui_chat_item(AMUI_LATER_EDIT, DV_ICON_EDIT, TG_STR(MSG_M_EDITING));
    }
    amui_chat_item(AMUI_LATER_MOVE, DV_ICON_CALENDAR,
                   TG_STR(MSG_M_RESCHEDULE));
    amui_chat_item(AMUI_LATER_DROP, DV_ICON_DELETE, TG_STR(MSG_G_SEL_DELETE));
    amui.popup_what = AMUI_POPUP_WAIT;
    amui.popup_left = 1;
    amui_popup_show();
}

/* The words of a message that waits, in the composer. */
static void amui_wait_edit(int k)
{
    static char shown[TG_GUI_MSG_TEXT_MAX];
    tg_gui_state *s = amui.state;
    unsigned long id = tg_gui_session_later_text(k, shown, sizeof(shown));
    unsigned long local;

    if (id == 0UL) {
        return;
    }
    amui_compose_end();
    strcpy(amui.draft, s->input);
    if (!tg_gui_edit_text(s, shown, s->input, sizeof(s->input))) {
        amui_toast(TG_STR(MSG_ST_EDITING_SAVING_CHANGES_THE_FORMATTING));
    }
    s->edit_to_id = id;
    amui.later_id = id;
    amui.later_when = tg_gui_session_later_date(k, &local);
    strcpy(amui.later_said, amui_waits[k]);
    amui.editing = 1;
    amui_input_new();
    amui_bar();
    amui_activate(amui.input);
}

static void amui_wait_do(int what)
{
    int k = amui.later_row;
    int rc;

    if (what == AMUI_LATER_EDIT) {
        amui_wait_edit(k);
        return;
    }
    if (what == AMUI_LATER_MOVE) {
        amui_dates_open(2);
        return;
    }
    if (what == AMUI_LATER_DROP &&
        amui_act_ui.ask(&amui_act_ui, TG_STR(MSG_RQ_SCHEDULED_MESSAGE),
                        amui_waits[k], TG_STR(MSG_RQ_DELETE_CANCEL)) != 1) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_later_act(k, what == AMUI_LATER_NOW, stdout);
    amui.busy = 0;
    amui.beats = AMUI_TICK_BEATS; /* what went is looked for now */
    amui_toast(rc != 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
               : what == AMUI_LATER_NOW ? TG_STR(MSG_ST_SCHEDULED_SENT_NOW)
                                        : TG_STR(MSG_ST_SCHEDULED_DELETED));
}

/* It goes at another time. */
static void amui_wait_move(unsigned long when, const char *shown)
{
    char line[TG_GUI_STATUS_MAX];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_later_move(amui.later_row, when, stdout);
    amui.busy = 0;
    tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SCHEDULED_FOR_S),
                     shown);
    amui_toast(rc == 0 ? line : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
}

/* The send button's: how the message is to go; in a private chat over it the
   effects it can come with, some or `all`. */
static void amui_how_show(int all)
{
    int kind = tg_gui_session_chat_kind(tg_gui_session_current_peer_index());

    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (kind == 0) {
        (void)effects_strip(&amui.actions, all, amui.effect_hi,
                            amui.effect_lo);
    }
    if ((amui.effect_hi | amui.effect_lo) != 0UL) {
        amui_chat_item(AMUI_HOW_EFFECT, DV_ICON_SEND,
                       TG_STR(MSG_W_SEND_EFFECT));
    }
    if (kind >= 0) {
        amui_chat_item(AMUI_HOW_QUIET, DV_ICON_SILENT, AMUI_TEXT_QUIET);
    }
    amui_chat_item(AMUI_HOW_LATER, DV_ICON_LATER, TG_STR(MSG_G_SEND_LATER));
    if (kind == 0 &&
        tg_gui_session_current_peer_index() != TG_GUI_SAVED_PEER_INDEX &&
        strcmp(amui.state->subtitle, TG_STR(MSG_G_SEEN_BOT)) != 0) {
        amui_chat_item(AMUI_HOW_ONLINE, DV_ICON_PERSON,
                       TG_STR(MSG_M_SEND_ONLINE));
    }
    if (amui.box == 0 && abroad_there(&amui.undo, amui.state)) {
        amui_chat_item(AMUI_HOW_HOME, DV_ICON_TRANSLATE,
                       TG_STR(MSG_X_SHOW_ORIGINAL));
    } else if (amui.box == 0 && tg_gui_session_premium()) {
        amui_chat_item(AMUI_HOW_ABROAD, DV_ICON_TRANSLATE,
                       TG_STR(MSG_W_TRANSLATE_TO));
    }
    if (amui.box == 0 && !abroad_there(&amui.undo, amui.state) &&
        amui.state->input[0] != '\0') {
        amui_chat_item(AMUI_HOW_REWRITE, DV_ICON_EDIT,
                       TG_STR(MSG_M_REWRITE));
    }
    amui.popup_what = AMUI_POPUP_HOW;
    amui.popup_left = 1;
    amui_popup_show();
}

/* The languages what is being written can be put into: on top the one the
   others write in, or the last one chosen. */
static void amui_abroad(void)
{
    char name[32];
    int likely;
    int to;
    int k;

    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; (to = abroad_order(amui.state, k, &likely)) >= 0; ++k) {
        tg_gui_driver_text_from_utf8(name, sizeof(name), tongue_name(to));
        amui_chat_item(to, likely ? DV_ICON_TRANSLATE : -1, name);
    }
    amui.popup_what = AMUI_POPUP_ABROAD;
    amui.popup_left = 1;
    amui_popup_show();
}

/* How what is being written can be put otherwise by Telegram. */
static void amui_rewrites(void)
{
    char name[64];
    int n;
    int k;

    amui.busy = 1;
    n = tg_gui_session_tones(stdout);
    amui.busy = 0;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_REWRITES + TG_GUI_REWRITE_FIX, DV_ICON_CHECK,
                   TG_STR(MSG_M_FIX_TEXT));
    amui_chat_item(AMUI_REWRITES + TG_GUI_REWRITE_EMOJI, DV_ICON_SMILE,
                   TG_STR(MSG_M_ADD_EMOJI));
    for (k = 0; k < n && amui.actions.count < DV_POPUP_MAX; ++k) {
        tg_gui_driver_text_from_utf8(name, sizeof(name),
                                     tg_gui_session_tone(k));
        amui_chat_item(AMUI_REWRITES + TG_GUI_REWRITE_TONE + k, -1, name);
    }
    amui.popup_what = AMUI_POPUP_ABROAD;
    amui.popup_left = 1;
    amui_popup_show();
}

static void amui_abroad_do(int to)
{
    char why[AMUI_WHY];
    int rc;

    if (amui.box != 0 || amui.state->edit_to_id != 0UL ||
        amui.state->input[0] == '\0' || !tg_gui_session_is_open()) {
        return;
    }
    amui.busy = 1;
    rc = to >= AMUI_REWRITES
             ? abroad_rewrite(&amui.undo, amui.state, to - AMUI_REWRITES, why,
                              sizeof(why))
             : abroad_go(&amui.undo, amui.state, to, why, sizeof(why));
    amui.busy = 0;
    if (rc == 3 && to >= AMUI_REWRITES) {
        amui_toast(TG_STR(MSG_M_REWRITE_LONG));
    } else if (rc == 3) {
        amui_toast(TG_STR(MSG_ST_TRANSLATE_TOO_LONG));
    } else if (rc != 0) {
        amui_refused(rc, why);
    } else {
        amui.typed = 1;
        amui_composed();
    }
    amui_activate(amui.input);
}

/* An effect of the strip: the menu comes back with it chosen, or without
   when it was. */
static void amui_how_effect(int k)
{
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    int is = effects_at(k, &hi, &lo);

    if (is == EFFECTS_SHUT) {
        amui_toast(TG_STR(MSG_ST_EFFECT_PREMIUM));
        return;
    }
    if (is == EFFECTS_ONE) {
        int same = hi == amui.effect_hi && lo == amui.effect_lo;

        amui.effect_hi = same ? 0UL : hi;
        amui.effect_lo = same ? 0UL : lo;
    }
    if (is != EFFECTS_NONE) {
        amui_how_show(is == EFFECTS_ALL || k >= AMUI_STRIP - 1);
    }
}

static void amui_how(void)
{
    const tg_gui_state *s = amui.state;

    if (rec_on() || amui.busy || !tg_gui_session_is_open() ||
        s->edit_to_id != 0UL ||
        (amui.box == 0 && s->input[0] == '\0' && !carry_here(s))) {
        return;
    }
    amui_popup_close();
    amui.effect_hi = amui.effect_lo = 0UL;
    if (tg_gui_session_effects() == 0 &&
        tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) == 0) {
        amui.busy = 1; /* once: they stay */
        (void)tg_gui_session_effect_face(0UL, 0UL);
        (void)tg_gui_session_effects_step(stdout);
        amui.busy = 0;
    }
    amui_how_show(0);
}

/* ---- The calendar ---- */

static void amui_dates_close(void)
{
    Object *box = amui.dates;

    if (box == 0) {
        return;
    }
    amui.dates = amui.dates_view = 0;
    days_close();
    SetAttrs(box, MUIA_Window_Open, FALSE, TAG_DONE);
    DoMethod(amui.app, OM_REMMEMBER, (ULONG)box);
    MUI_DisposeObject(box);
    if (amui.box != 0) { /* the files wait under it, over the window */
        SetAttrs(amui.box, MUIA_Window_Sleep, FALSE, MUIA_Window_Activate,
                 TRUE, TAG_DONE);
        return;
    }
    SetAttrs(amui.window, MUIA_Window_Sleep, FALSE, MUIA_Window_Activate,
             TRUE, TAG_DONE);
    amui_activate(amui.input);
}

/* A day of the open chat to go to, or, timed, when the message written is
   to go: an hour from now unless changed. */
static void amui_dates_open(int timed)
{
    static char title[48];
    dv_calendar *m = &amui.cal;
    unsigned long when = 0UL;
    const char *asked = "";
    char suggest[16];
    char shown[24];
    ULONG open = 0;
    int day = 0;
    int month = 0;

    if (amui.dates != 0 || (amui.box != 0 && !timed) || amui.prefs != 0 ||
        amui.form.box != 0 || amui.busy) {
        return;
    }
    amui_popup_close();
    memset(m, 0, sizeof(*m));
    amui.dates_shop = timed == 3;
    if (timed == 3) {
        when = business_date(&asked);
    }
    column_plain(title, sizeof(title),
                 timed == 3   ? asked
                 : timed == 2 ? TG_STR(MSG_M_RESCHEDULE)
                 : timed      ? TG_STR(MSG_G_SEND_LATER)
                              : TG_STR(MSG_W_CAL_TITLE));
    m->title = title;
    m->cancel = TG_STR(MSG_W_CANCEL);
    m->go = timed >= 2 ? TG_STR(MSG_W_SAVE)
            : timed    ? TG_STR(MSG_G_SEND)
                       : 0;
    m->today = amui.state->today != 0UL
                   ? amui.state->today
                   : DV_DAY_OF((unsigned long)time(0));
    m->first = timed ? m->today : dv_date_day(2013, 8, 14);
    m->last = timed ? m->today + 364UL : m->today;
    dv_calendar_day(m, m->today);
    if (!timed) {
        days_open(m);
    }
    if (timed == 3) { /* one that has begun stays as it is */
        m->timed = 1;
        m->first = DV_DAY_OF(when) < m->today ? DV_DAY_OF(when) : m->today;
        dv_calendar_day(m, DV_DAY_OF(when));
        m->hour = (int)(when % 86400UL / 3600UL);
        m->minute = (int)(when % 3600UL / 60UL);
    } else if (timed) {
        m->timed = 1;
        tg_gui_session_later_suggest(suggest, sizeof(suggest));
        (void)sscanf(suggest, "%d:%d", &m->hour, &m->minute);
        m->hour = m->hour < 0 || m->hour > 23 ? 0 : m->hour;
        m->minute = m->minute < 0 || m->minute > 59 ? 0 : m->minute;
        if (tg_gui_session_later_when(suggest, &when, shown,
                                      sizeof(shown)) == 1 &&
            sscanf(shown, "%d/%d", &day, &month) == 2) {
            int year;
            int mm;
            int dd;

            dv_date_of(m->today, &year, &mm, &dd);
            if (dd != day) { /* past midnight in an hour */
                dv_calendar_step(m, 1);
            }
        }
    }
    if (timed == 2) { /* as it is now */
        (void)tg_gui_session_later_date(amui.later_row, &when);
        if (when != 0UL && DV_DAY_OF(when) >= m->first &&
            DV_DAY_OF(when) <= m->last) {
            dv_calendar_day(m, DV_DAY_OF(when));
            m->hour = (int)(when % 86400UL / 3600UL);
            m->minute = (int)(when % 3600UL / 60UL);
        }
    }
    amui.dates_view = amui_view_new(AMUI_DATES, 0);
    amui.dates = MUI_NewObject(
        MUIC_Window, MUIA_Window_RefWindow, (ULONG)amui.window,
        MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered,
        MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered,
        MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject,
        (ULONG)MUI_NewObject(
            MUIC_Group, MUIA_Group_Spacing, 0, MUIA_InnerLeft, 1,
            MUIA_InnerRight, 1, MUIA_InnerTop, 1, MUIA_InnerBottom, 1,
            MUIA_Background, (ULONG)AMUI_EDGE, MUIA_Group_Child,
            (ULONG)amui.dates_view, TAG_DONE),
        TAG_DONE);
    if (amui.dates == 0) {
        amui.dates_view = 0;
        return;
    }
    DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.dates);
    SetAttrs(amui.box != 0 ? amui.box : amui.window, MUIA_Window_Sleep, TRUE,
             TAG_DONE);
    SetAttrs(amui.dates, MUIA_Window_Open, TRUE, TAG_DONE);
    GetAttr(MUIA_Window_Open, amui.dates, &open);
    if (!open) {
        amui_dates_close();
    }
}

/* The open chat from that day on. */
static void amui_day_go(unsigned long day)
{
    const tg_gui_state *s = amui.state;
    int year;
    int month;
    int mday;
    int rc;
    int i;

    dv_date_of(day, &year, &month, &mday);
    amui_status(TG_STR(MSG_ST_GOING_TO_THAT_DAY));
    amui.busy = 1;
    rc = tg_gui_session_jump_to_date(year, month, mday, stdout);
    amui.busy = 0;
    amui_status("");
    if (rc <= 0) {
        amui_toast(rc == 0 ? TG_STR(MSG_ST_NO_MESSAGE_FROM_THAT_DAY)
                           : TG_STR(MSG_ST_COULD_NOT_LOAD_IT_NETWORK));
        return;
    }
    amui.older_done = 0;
    amui.newest = 0UL;
    amui_data(amui.chat)->scroll = 0;
    amui_changed();
    for (i = 0; i < s->message_count && s->messages[i].day < day; ++i) {
        ;
    }
    if (i < s->message_count && i < amui.history.count) {
        /* its first message under the top of the view */
        amui_data(amui.chat)->scroll = amui.history.total -
                                       amui.history.box[i].y -
                                       amui_view_height(amui.chat);
        if (amui_data(amui.chat)->scroll < 0) {
            amui_data(amui.chat)->scroll = 0;
        }
    }
    amui_redraw(amui.chat);
}

static void amui_dates_do(int value)
{
    dv_calendar *m = &amui.cal;
    unsigned long when = 0UL;
    char typed[32];
    char shown[24];
    int year;
    int month;
    int day;
    int rc;

    if (amui.dates == 0 || amui.busy) {
        return;
    }
    m->note[0] = '\0';
    rc = dv_calendar_do(m, value % 1000, value >= 1000);
    if (rc != 0 && amui.dates_shop) { /* back to the page that asked */
        amui_dates_close();
        if (rc > 0) {
            business_dated((m->day - 1UL) * 86400UL +
                           (unsigned long)m->hour * 3600UL +
                           (unsigned long)m->minute * 60UL);
        }
        amui_set_open(amui.set.page);
        return;
    }
    if (rc < 0) {
        amui_dates_close();
        return;
    }
    if (rc > 0 && !m->timed) {
        amui_dates_close();
        amui_day_go(m->day);
        return;
    }
    if (rc > 0) {
        dv_date_of(m->day, &year, &month, &day);
        sprintf(typed, "%02d/%02d/%04d %02d:%02d", day % 100, month % 100,
                year % 10000, m->hour % 100, m->minute % 100);
        if (tg_gui_session_later_when(typed, &when, shown, sizeof(shown)) ==
            1) {
            amui_dates_close();
            if (amui.later_row >= 0) {
                amui_wait_move(when, shown);
            } else {
                amui_send_at(when, shown);
            }
            return;
        }
        tg_gui_window_copy(m->note, sizeof(m->note),
                           TG_STR(MSG_ST_THAT_TIME_HAS_PASSED));
    }
    amui_redraw(amui.dates_view);
}

/* The keyboard and the mouse over the calendar; 1 = it was for it. */
static int amui_dates_event(Object *obj, amui_view *v,
                            const struct IntuiMessage *msg, int x, int y)
{
    dv_calendar *m = &amui.cal;
    amui_paint paint;
    dv_canvas c;
    int step = 0;
    int over;
    int key;

    amui_canvas(&c, &paint, 0);
    over = amui.font != 0 ? dv_calendar_at(&c, m, x, y) : 0;
    if (msg->Class == IDCMP_MOUSEMOVE) {
        if (over != v->over) {
            v->over = over;
            amui_redraw(obj);
        }
        return 0;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS) {
        if (msg->Code == SELECTDOWN && over != 0) {
            amui_later(AMUIM_Dates, over);
        }
        return msg->Code == SELECTDOWN;
    }
    if (msg->Class != IDCMP_RAWKEY ||
        (msg->Code & IECODE_UP_PREFIX) != 0) {
        return 0;
    }
    switch (msg->Code) {
    case RAWKEY_ESCAPE:
        amui_later(AMUIM_Dates, DV_CAL_CANCEL);
        return 1;
    case RAWKEY_RETURN:
    case RAWKEY_KP_ENTER:
        amui_later(AMUIM_Dates, DV_CAL_GO);
        return 1;
    case RAWKEY_NM_WHEEL_UP:
    case RAWKEY_NM_WHEEL_DOWN:
        if (over >= DV_CAL_HOUR_DOWN && over <= DV_CAL_MINUTE_UP) {
            over = (over - DV_CAL_HOUR_DOWN) / 2 * 2 + DV_CAL_HOUR_DOWN;
            amui_later(AMUIM_Dates,
                       1000 + over + (msg->Code == RAWKEY_NM_WHEEL_UP));
        } else {
            amui_later(AMUIM_Dates, msg->Code == RAWKEY_NM_WHEEL_UP
                                        ? DV_CAL_PREV
                                        : DV_CAL_NEXT);
        }
        return 1;
    case RAWKEY_LEFT:
        step = -1;
        break;
    case RAWKEY_RIGHT:
        step = 1;
        break;
    case RAWKEY_UP:
        step = -7;
        break;
    case RAWKEY_DOWN:
        step = 7;
        break;
    default:
        /* the figures' keys, and the numeric keypad's */
        if (msg->Code >= 0x01 && msg->Code <= 0x0a) {
            key = msg->Code % 10;
        } else if (msg->Code == 0x0f) {
            key = 0;
        } else if (msg->Code >= 0x1d && msg->Code <= 0x3f &&
                   (msg->Code & 0x0f) >= 0x0d) {
            key = (msg->Code >> 4) * 3 - 3 + (msg->Code & 0x0f) - 0x0c;
        } else {
            return 0;
        }
        dv_calendar_digit(m, key);
        break;
    }
    if (step != 0) {
        dv_calendar_step(m, step);
    }
    m->note[0] = '\0';
    amui_redraw(obj);
    return 1;
}

static void amui_chat_remove(void)
{
    static char body[320];
    char name[TG_GUI_NAME_MAX];
    char why[AMUI_WHY];
    unsigned long peer = amui.about.peer;
    int rc;

    tg_gui_window_copy(name, sizeof(name), amui.state->title);
    tg_locale_format(body, sizeof(body), AMUI_TEXT_DELETE_ASK, name);
    if (amui_ask(amui.window, name, body, AMUI_TEXT_DELETE_ANSWERS, 1) != 1) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_chat_delete(peer, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_told(rc, why, "");
        return;
    }
    tg_locale_format(amui.state->status, sizeof(amui.state->status),
                     AMUI_TEXT_DELETED, name);
    amui_chat_gone(peer);
}

/* The open chat's person out of the contacts. */
static void amui_contact_forget(void)
{
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_contact_set(amui.about.peer, 0, 0, 0, why,
                                    sizeof(why), stdout);
    amui.busy = 0;
    amui_told(rc, why, TG_STR(MSG_ST_NO_LONGER_IN_YOUR_CONTACTS));
    if (rc == 0) {
        column_forget(&amui.about, amui.about.peer);
        stranger_again();
    }
}

/* ---- Somebody not known ---- */

static void amui_side_view(int view);

/* One of the answers to Telegram that need no question; `done` = what is
   said then, "" = nothing. */
static int amui_stranger_say(int call, const char *done)
{
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_stranger_say(amui.about.peer, call, why, sizeof(why),
                                     stdout);
    amui.busy = 0;
    if (rc != 0 || done[0] != '\0') {
        amui_told(rc, why, done);
    }
    return rc == 0;
}

/* Spam in a group or a channel: Telegram is told, and it is left. */
static void amui_stranger_leave(void)
{
    unsigned long peer = amui.about.peer;
    int channel = (amui.state->channel & TG_GUI_CHANNEL_BROADCAST) != 0;
    int rc;

    if (amui_ask(amui.window, TG_STR(MSG_X_REPORT_SPAM),
                 channel ? TG_STR(MSG_X_SPAM_CHANNEL)
                         : TG_STR(MSG_X_SPAM_GROUP),
                 TG_STR(MSG_X_REPORT_ANSWERS), 1) != 1 ||
        amui.busy || peer != amui.about.peer ||
        !amui_stranger_say(TG_MTPROTO_CALL_SPAM, "")) {
        return;
    }
    stranger_answered();
    amui.busy = 1;
    rc = tg_gui_session_leave_chat(peer, 0, stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_changed();
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    tg_gui_window_copy(amui.state->status, sizeof(amui.state->status),
                       TG_STR(MSG_X_REPORT_DONE));
    amui_chat_gone(peer);
}

static void amui_stranger_share(void)
{
    char text[TG_GUI_NAME_MAX + 128];
    unsigned long peer = amui.about.peer;

    tg_locale_format(text, sizeof(text), TG_STR(MSG_X_SHARE_ASK_S),
                     amui.state->title);
    if (amui_ask(amui.window, TG_STR(MSG_M_SHARE_PHONE), text,
                 TG_STR(MSG_X_SHARE_ANSWERS), 1) != 1 ||
        amui.busy || peer != amui.about.peer) {
        return;
    }
    tg_locale_format(text, sizeof(text), TG_STR(MSG_X_SHARE_DONE_S),
                     amui.state->title);
    if (amui_stranger_say(TG_MTPROTO_CALL_SHARE, text)) {
        stranger_answered();
    }
    amui_changed();
}

/* A button of the strip, or the card's row of the groups in common (0). */
static void amui_stranger(int what)
{
    int rc;

    if (amui.busy || amui.state->title[0] == '\0' ||
        (what != 0 && amui_asks_now() == 0)) {
        return;
    }
    switch (what) {
    case 0:
        amui_side(1);
        amui_side_view(COLUMN_COMMON);
        return;
    case STRANGER_ADD:
        amui_form_open(AMUI_FORM_CONTACT);
        return;
    case STRANGER_BLOCK:
        amui_form_open(AMUI_FORM_BLOCK);
        return;
    case STRANGER_LEAVE:
        amui_stranger_leave();
        return;
    case STRANGER_SHARE:
        amui_stranger_share();
        return;
    case STRANGER_NOT_SPAM:
        if (amui_stranger_say(TG_MTPROTO_CALL_NOT_SPAM,
                              TG_STR(MSG_X_SPAM_NOTED))) {
            stranger_answered();
        }
        break;
    case STRANGER_UNARCHIVE:
        amui.busy = 1;
        rc = tg_gui_session_set_archived(amui.about.peer, 0, stdout);
        amui.busy = 0;
        amui_toast(rc == 0 ? TG_STR(MSG_ST_BACK_IN_YOUR_CHATS)
                           : TG_STR(MSG_ST_COULD_NOT_MOVE_THE_CHAT));
        if (rc == 0) {
            stranger_unarchived(amui.state);
        }
        break;
    default: /* gone at once, as Telegram Desktop has it */
        stranger_answered();
        amui_changed();
        (void)amui_stranger_say(TG_MTPROTO_CALL_HIDE, "");
        return;
    }
    amui_changed();
}

/* A report goes on by questions: what is wrong, which of it, some words. */
static void amui_report_next(void)
{
    const tg_gui_report *now = tg_gui_session_report_now();
    int k;

    if (now->what == TG_GUI_REPORT_DONE) {
        amui_toast(TG_STR(MSG_X_REPORT_DONE));
        return;
    }
    if (now->what == TG_GUI_REPORT_COMMENT) {
        amui_form_open(AMUI_FORM_REPORT);
        return;
    }
    amui_toast(now->title);
    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; k < now->count && k < DV_POPUP_MAX; ++k) {
        amui_chat_item(k, -1, now->answer[k]);
    }
    amui.popup_what = AMUI_POPUP_REPORT;
    amui_popup_show();
}

static void amui_report_say(int which)
{
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_report(amui.report_peer, amui.report_id, which, "",
                               why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 0) {
        amui_report_next();
    } else if (rc == -2 && strncmp(why, "MESSAGE_ID_REQUIRED", 19U) == 0) {
        amui_toast(TG_STR(MSG_X_REPORT_WHICH));
    } else {
        amui_told(rc, why, "");
    }
}

static void amui_report(unsigned long peer, unsigned long message)
{
    amui.report_peer = peer;
    amui.report_id = message;
    amui.report_asked = 0;
    amui_report_say(-1);
}

/* One of the reasons was chosen: that may be all Telegram wants to know, so
   whether to send it is asked at the first. */
static void amui_report_do(int which)
{
    static char body[256];
    const tg_gui_report *now = tg_gui_session_report_now();

    if (which < 0 || which >= now->count) {
        return;
    }
    tg_locale_format(body, sizeof(body), TG_STR(MSG_X_REPORT_ASK_S),
                     now->answer[which]);
    if (!amui.report_asked &&
        amui_ask(amui.window, TG_STR(MSG_X_REPORT), body,
                 TG_STR(MSG_X_REPORT_ANSWERS), 1) != 1) {
        return;
    }
    amui.report_asked = 1;
    amui_report_say(which);
}

/* All its messages, with a question. */
static void amui_chat_clear(unsigned long peer, const char *title)
{
    tg_gui_state *s = amui.state;
    char name[TG_GUI_NAME_MAX];
    int gone;

    s->status[0] = '\0';
    tg_gui_window_copy(name, sizeof(name), title);
    amui.busy = 1;
    gone = tg_gui_frontend_clear(s, peer, name, &amui_act_ui);
    amui.busy = 0;
    if (!gone) {
        return;
    }
    if (peer == tg_gui_session_current_peer_index()) {
        s->message_count = 0;
        ++s->msg_gen;
        s->pinned_id = 0UL;
        s->pinned_text[0] = '\0';
        amui_compose_end();
        amui.about.has_page = 0;
    }
    tg_gui_session_refresh_chats();
    amui_changed();
}

/* The open chat's person as a contact, for a chat to be chosen. */
static void amui_card_share(void)
{
    static char first[132];
    static char last[96];
    char phone[33];
    int rc;

    strcpy(phone, amui.about.page.phone);
    amui.busy = 1;
    rc = tg_gui_session_contact_get(amui.about.peer, first, sizeof(first),
                                    last, sizeof(last), stdout);
    amui.busy = 0;
    if (rc < 0 || phone[0] == '\0') {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    amui_forward_begin(~0UL, 0);
    strcpy(amui_card.phone, phone);
    tg_gui_window_copy(amui_card.first, sizeof(amui_card.first), first);
    tg_gui_window_copy(amui_card.last, sizeof(amui_card.last), last);
}

static void amui_forum_as_one(void);
static void amui_set_face(int managed);
static void amui_face_back(void);

/* After how long the new messages of the chat with a person go. */
static void amui_chat_ttl(void)
{
    static const unsigned long after[4] = {0UL, 86400UL, 604800UL, 2678400UL};
    char now[48];
    char text[320];
    char why[AMUI_WHY];
    int k;
    int rc;

    if (amui.busy || amui.about.has_page <= 0) {
        return;
    }
    tg_gui_frontend_seconds(now, sizeof(now), amui.about.page.ttl);
    tg_locale_format(text, sizeof(text), TG_STR(MSG_W_AUTO_DELETE_OF_S),
                     amui.state->title, now);
    k = amui_ask(0, TG_STR(MSG_RQ_AUTO_DELETE), text,
                 TG_STR(MSG_RQ_AUTO_DELETE_CHOICES), 0);
    if (k < 1 || k > 4 || after[k - 1] == amui.about.page.ttl) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_person_ttl(amui.about.peer, after[k - 1], why,
                                   sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    amui.about.page.ttl = after[k - 1];
    tg_gui_frontend_seconds(now, sizeof(now), after[k - 1]);
    tg_locale_format(text, sizeof(text), TG_STR(MSG_W_SET_TTL_S), now);
    amui_toast(text);
}

/* What is heard for a chat: the usual sound or none, as every device has it,
   or a file of this machine. */
static void amui_chat_tone(unsigned long peer, const char *name)
{
    static char path[TG_NOTIFY_SOUND_MAX];
    static char text[TG_GUI_NAME_MAX + TG_NOTIFY_SOUND_MAX + 128];
    tg_gui_notify_override own;
    tg_gui_state *s = amui.state;
    unsigned long id[2];
    char whose[TG_GUI_NAME_MAX];
    char why[AMUI_WHY];
    int silent;
    int rc = 0;
    int k;

    tg_gui_window_copy(whose, sizeof(whose), name);
    amui.busy = 1;
    silent = tg_gui_session_chat_silent(peer, id, stdout);
    amui.busy = 0;
    if (silent < 0) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    tg_gui_notify_override_get(s->notify_override_path, id[0], id[1], &own);
    tg_locale_format(text, sizeof(text), TG_STR(MSG_M_TONE_S), whose,
                     silent                 ? TG_STR(MSG_M_TONE_NONE)
                     : own.sound[0] != '\0'
                         ? (const char *)FilePart((STRPTR)own.sound)
                         : TG_STR(MSG_M_TONE_USUAL));
    k = amui_ask(amui.window, TG_STR(MSG_W_NOTIFICATION_SOUND), text,
                 TG_STR(MSG_M_TONE_ANSWERS), 0);
    path[0] = '\0';
    if (k == 3) {
        tg_gui_window_copy(path, sizeof(path),
                           own.sound[0] != '\0' ? own.sound
                                                : s->notify_sound);
        *PathPart((STRPTR)path) = '\0';
        if (!amui_ask_path(TG_STR(MSG_W_NOTIFICATION_SOUND), path,
                           sizeof(path), 0)) {
            return;
        }
    }
    if (k < 1 || k > 3 || amui.busy) {
        return;
    }
    if (silent != (k == 2)) {
        amui.busy = 1;
        rc = tg_gui_session_set_silent(peer, k == 2, why, sizeof(why),
                                       stdout);
        amui.busy = 0;
    }
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    if (k != 2 && strcmp(own.sound, path) != 0) {
        tg_gui_window_copy(own.sound, sizeof(own.sound), path);
        if (tg_gui_notify_override_set(s->notify_override_path, id[0], id[1],
                                       &own) != 0) {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_SAVE_THIS_CHAT));
            return;
        }
    }
    if (k != 2) {
        (void)tg_notify_sound_play(path[0] != '\0' ? path : s->notify_sound);
    }
}

static void amui_chat_do(int what)
{
    switch (what) {
    case AMUI_CHAT_CLEAR:
        amui_chat_clear(amui.about.peer, amui.state->title);
        break;
    case AMUI_CHAT_REPORT:
        amui.popup_left = 1;
        amui_report(amui.about.peer, 0UL);
        break;
    case AMUI_CHAT_INFO:
        amui_side(1);
        break;
    case AMUI_CHAT_MUTE:
        amui_chat_mute(1);
        break;
    case AMUI_CHAT_TONE:
        amui_chat_tone(amui.about.peer, amui.state->title);
        break;
    case AMUI_CHAT_BLOCK:
        amui_chat_block();
        break;
    case AMUI_CHAT_DATE:
        amui_dates_open(0);
        break;
    case AMUI_CHAT_LATER:
        amui_later_list();
        break;
    case AMUI_CHAT_CONTACT:
        amui_form_open(AMUI_FORM_CONTACT);
        break;
    case AMUI_CHAT_FORGET:
        amui_contact_forget();
        break;
    case AMUI_CHAT_FACE_SUGGEST:
    case AMUI_CHAT_FACE_GIVE:
        amui_set_face(what);
        break;
    case AMUI_CHAT_FACE_BACK:
        amui_face_back();
        break;
    case AMUI_CHAT_TTL:
        amui_chat_ttl();
        break;
    case AMUI_CHAT_WALL:
        amui_later(AMUIM_Settings, WALLS_PAGE_CHAT);
        break;
    case AMUI_CHAT_THEME:
        amui_later(AMUIM_Settings, WALLS_PAGE_THEMES);
        break;
    case AMUI_CHAT_SHARE:
        amui_card_share();
        break;
    case AMUI_CHAT_EXPORT:
        amui_form_open(AMUI_FORM_EXPORT);
        break;
    case AMUI_CHAT_BOOST:
        amui_boost();
        break;
    case AMUI_CHAT_STATS:
        amui_stats_open(0UL);
        break;
    case AMUI_CHAT_AS_ONE:
        amui_forum_as_one();
        break;
    case AMUI_CHAT_EDIT:
        amui_manage();
        break;
    case AMUI_CHAT_TOPIC:
        amui.topic = 0UL;
        amui_form_open(AMUI_FORM_TOPIC);
        break;
    case AMUI_CHAT_REMOVE:
        amui_chat_remove();
        break;
    default:
        amui_chat_leave(amui.about.peer, amui.state->title);
        break;
    }
}

static void amui_emoji(int index);
static void amui_tray_load(int set);
static void amui_topic_gone(void);

/* A topic of the forum under the right button. */
static void amui_topic_menu(const tg_gui_chat *row)
{
    int state;

    amui_popup_close();
    amui.row = *row;
    amui.busy = 1; /* its lines depend on this account's rights */
    state = tg_gui_session_topic_state(amui.row.index, stdout);
    amui.busy = 0;
    row = &amui.row; /* the list may be another now */
    amui.row.pinned = (state & TG_GUI_TOPIC_PINNED) != 0;
    amui.row.muted = (state & TG_GUI_TOPIC_MUTED) != 0;
    amui.topic_shut = tg_gui_session_topic_closed(row->index) == 1;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (state & TG_GUI_TOPIC_PIN) {
        amui_chat_item(AMUI_CHAT_PIN,
                       row->pinned ? DV_ICON_UNPIN : DV_ICON_PIN,
                       row->pinned ? TG_STR(MSG_G_UNPIN) : TG_STR(MSG_G_PIN));
    }
    amui_chat_item(AMUI_CHAT_MUTE, row->muted ? DV_ICON_BELL : DV_ICON_SILENT,
                   row->muted ? TG_STR(MSG_G_UNMUTE) : TG_STR(MSG_G_MUTE));
    amui_chat_item(AMUI_CHAT_LINK, DV_ICON_COPY, TG_STR(MSG_M_COPY_LINK));
    if (state & TG_GUI_TOPIC_EDIT) {
        amui_chat_item(AMUI_CHAT_TOPIC, DV_ICON_EDIT,
                       TG_STR(MSG_W_RENAME_TOPIC));
        if (row->index > 1UL) {
            amui_chat_item(AMUI_CHAT_ICON, DV_ICON_SMILE,
                           TG_STR(MSG_X_TOPIC_ICON));
        }
        if (row->index > 1UL && (state & TG_GUI_TOPIC_FACE)) {
            amui_chat_item(AMUI_CHAT_NO_ICON, DV_ICON_BLOCK,
                           TG_STR(MSG_X_TOPIC_NO_ICON));
        }
        amui_chat_item(AMUI_CHAT_SHUT, DV_ICON_LOCK,
                       amui.topic_shut ? TG_STR(MSG_G_REOPEN_TOPIC)
                                       : TG_STR(MSG_G_CLOSE_TOPIC));
    }
    if (state & TG_GUI_TOPIC_DELETE) { /* the general one stays */
        amui_chat_item(AMUI_CHAT_UNTOPIC, DV_ICON_DELETE,
                       TG_STR(MSG_M_DELETE_TOPIC));
    }
    amui.popup_what = AMUI_POPUP_ROW;
    amui.popup_left = 0;
    amui_popup_show();
}

/* How a change of the topics went; 1 = done. */
static int amui_topic_told(int rc, const char *failed, char *out,
                           unsigned long size)
{
    if (rc == 1) {
        tg_locale_format(out, size, TG_STR(MSG_ST_TELEGRAM_REFUSED_48S),
                         tg_gui_session_topic_refusal());
    } else {
        tg_gui_window_copy(out, size, rc == 0 ? "" : failed);
    }
    return rc == 0;
}

/* Done as the menu said it, even if the topic has changed under it. */
static void amui_topic_shut(void)
{
    char said[TG_GUI_STATUS_MAX];
    int shut = !amui.topic_shut;
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_topic_edit(amui.row.index, 0, shut, stdout);
    amui.busy = 0;
    if (amui_topic_told(rc, TG_STR(MSG_ST_COULD_NOT_CHANGE_THE_TOPIC), said,
                        sizeof(said))) {
        tg_gui_window_copy(said, sizeof(said),
                           shut ? TG_STR(MSG_ST_TOPIC_CLOSED_ONLY_ADMINS_WRITE)
                                : TG_STR(MSG_ST_TOPIC_OPEN_AGAIN));
    }
    amui.state->status[0] = '\0';
    amui_redraw_all();
    amui_toast(said);
}

/* Whatever else was asked of a topic: why it is not done, if it is not. */
static void amui_topic_done(int rc)
{
    char said[TG_GUI_STATUS_MAX];

    (void)amui_topic_told(rc, TG_STR(MSG_ST_COULD_NOT_CHANGE_THE_TOPIC), said,
                          sizeof(said));
    amui_redraw_all();
    amui_toast(said);
}

static void amui_topic_face(unsigned long id, unsigned long hi,
                            unsigned long lo)
{
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_topic_face(id, hi, lo, stdout);
    amui.busy = 0;
    amui_topic_done(rc);
}

/* The emoji's panel, with those a topic may have. */
static void amui_topic_faces(void)
{
    unsigned long id = amui.row.index;

    if (amui.emoji_on) {
        amui_emoji(-1);
    }
    amui.tray.tab = DV_TRAY_EMOJI;
    amui.tray.pack = 0;
    amui_emoji(-1);
    if (!amui.emoji_on) {
        return;
    }
    amui.icon_topic = id;
    amui.tray.only = 1;
    amui_tray_load(TG_GUI_STICKER_TAB_ICONS);
    amui_redraw(amui.chat);
}

/* The open chat's own page tells its username. */
static void amui_topic_link(void)
{
    column *c = &amui.about;
    char link[TG_GUI_STATUS_MAX];

    amui.busy = 1;
    while (c->has_page == 0 && column_step(c, amui.state, 1)) {
    }
    amui.busy = 0;
    if (!tg_gui_session_topic_link(amui.row.index,
                                   c->has_page > 0 ? c->page.username : "",
                                   link, sizeof(link))) {
        return;
    }
    amui_toast(tg_gui_clip_write_text(link) ? TG_STR(MSG_ST_LINK_COPIED)
                                            : TG_STR(MSG_ST_COPY_FAILED));
}

/* One of the lines of a topic's menu, 0 = it is none of them. */
static int amui_topic_do(int what)
{
    unsigned long id = amui.row.index;
    int rc;

    switch (what) {
    case AMUI_CHAT_TOPIC:
        amui.topic = id;
        amui_form_open(AMUI_FORM_TOPIC);
        return 1;
    case AMUI_CHAT_SHUT:
        amui_topic_shut();
        return 1;
    case AMUI_CHAT_UNTOPIC:
        amui_topic_gone();
        return 1;
    case AMUI_CHAT_ICON:
        amui_topic_faces();
        return 1;
    case AMUI_CHAT_NO_ICON:
        amui_topic_face(id, 0UL, 0UL);
        return 1;
    case AMUI_CHAT_LINK:
        amui_topic_link();
        return 1;
    case AMUI_CHAT_PIN:
    case AMUI_CHAT_MUTE:
        if (!amui.state->topic_view || amui.row_beside) {
            return 0; /* a chat's */
        }
        amui.busy = 1;
        rc = what == AMUI_CHAT_PIN
                 ? tg_gui_session_topic_pin(id, !amui.row.pinned, stdout)
                 : tg_gui_session_topic_mute(id, !amui.row.muted, stdout);
        amui.busy = 0;
        amui_topic_done(rc);
        return 1;
    default:
        return 0;
    }
}

/* The open forum as one chat, or by its topics again. */
static void amui_forum_as_one(void)
{
    unsigned long peer = tg_gui_session_current_peer_index();
    int on = tg_gui_session_forum_view() == 1;
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_forum_as_messages(on, stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_topic_done(rc);
        return;
    }
    amui_open_index(peer);
}

/* The row's topic with all its messages, once asked. */
static void amui_topic_gone(void)
{
    static char body[320];
    tg_gui_state *s = amui.state;
    char name[TG_GUI_NAME_MAX];
    char said[TG_GUI_STATUS_MAX];
    unsigned long id = amui.row.index;
    int open = tg_gui_session_topic() == id;
    int k;
    int rc;

    tg_gui_window_copy(name, sizeof(name), amui.row.name);
    tg_locale_format(body, sizeof(body), AMUI_TEXT_DELETE_ASK, name);
    if (amui_ask(amui.window, name, body, AMUI_TEXT_DELETE_ANSWERS, 1) != 1) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_topic_delete(id, stdout);
    amui.busy = 0;
    if (amui_topic_told(rc, TG_STR(MSG_ST_COULD_NOT_CHANGE_THE_TOPIC), said,
                        sizeof(said))) {
        tg_locale_format(said, sizeof(said), AMUI_TEXT_DELETED, name);
    }
    s->status[0] = '\0';
    if (rc == 0 && open) { /* the first one there is, in its place */
        for (k = 0; k < s->chat_count; ++k) {
            if (s->chats[k].index != TG_GUI_TOPIC_BACK_INDEX &&
                s->chats[k].index != id) {
                amui_open_topic(k);
                break;
            }
        }
    }
    amui_redraw_all();
    amui_toast(said);
}

/* A chat of a community this account is not in: joined, or only read. */
static void amui_commune_open(const tg_gui_chat *row, int what)
{
    static tg_gui_chat held;
    char said[TG_GUI_STATUS_MAX];
    int ok;

    held = *row; /* the list is made again under it */
    amui.busy = 1;
    ok = commune_open(&held, what, &amui_act_ui, said, sizeof(said));
    amui.busy = 0;
    if (ok) {
        amui_edit_end();
        amui_opened();
    } else if (said[0] != '\0') {
        amui_toast(said);
    }
}

static void amui_commune_do(int what)
{
    char said[TG_GUI_STATUS_MAX];

    if (what == COMMUNE_JOIN || what == COMMUNE_READ) {
        amui_commune_open(&amui.row, what);
        return;
    }
    if (what == COMMUNE_MAKE || what == COMMUNE_RENAME) {
        commune_do(amui.state, &amui.row, what, &amui_act_ui, said,
                   sizeof(said)); /* it notes which of the two */
        amui_form_open(AMUI_FORM_COMMUNITY);
        return;
    }
    amui.busy = 1;
    commune_do(amui.state, &amui.row, what, &amui_act_ui, said, sizeof(said));
    amui.busy = 0;
    amui_folders_moved();
    if (said[0] != '\0') {
        amui_toast(said);
    }
}

/* What the communities add to the menu of a row; 0 = the way back over the
   chats of one. */
static void amui_commune_items(const tg_gui_chat *row)
{
    commune_line line[COMMUNE_LINES];
    int n = commune_menu(amui.state, row, line);
    int k;

    for (k = 0; k < n; ++k) {
        amui_chat_item(line[k].id, line[k].icon, line[k].text);
    }
}

static void amui_commune_menu(const tg_gui_chat *row)
{
    amui_popup_close();
    if (row != 0) {
        amui.row = *row;
    }
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_commune_items(row);
    if (amui.actions.count > 0) {
        amui.popup_what = AMUI_POPUP_ROW;
        amui.popup_left = 0;
        amui_popup_show();
    }
}

#define AMUI_AWAY_READ 1
#define AMUI_AWAY_MOVE 2

/* The Archive's own row, also as the title of its list. */
static void amui_away_menu(void)
{
    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_AWAY_READ, DV_ICON_CHECKS,
                   TG_STR(MSG_G_MARK_AS_READ));
    amui_chat_item(AMUI_AWAY_MOVE, DV_ICON_MENU,
                   amui.state->archive_away
                       ? TG_STR(MSG_M_ARCHIVE_TO_LIST)
                       : TG_STR(MSG_M_ARCHIVE_TO_MENU));
    amui.popup_what = AMUI_POPUP_AWAY;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_away_do(int what)
{
    tg_gui_state *s = amui.state;
    int rc;

    if (what == AMUI_AWAY_MOVE) {
        s->archive_away = !s->archive_away;
        amui_look_save();
        amui_redraw_all();
        if (s->archive_away) {
            (void)amui_ask(amui.window, TG_STR(MSG_MENU_ARCHIVE),
                           TG_STR(MSG_M_ARCHIVE_MOVED), TG_STR(MSG_RQ_OK), 0);
        }
        return;
    }
    if (!tg_gui_session_is_open() ||
        amui_ask(amui.window, TG_STR(MSG_MENU_ARCHIVE),
                 TG_STR(MSG_M_READ_ALL_ASK), TG_STR(MSG_M_READ_ANSWERS),
                 0) != 1) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_archive_mark_read(stdout);
    amui.busy = 0;
    amui_toast(rc == 0 ? TG_STR(MSG_ST_MARKED_AS_READ)
                       : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    amui_redraw_all();
}

static void amui_row_menu_of(const tg_gui_chat *row);

/* A chat of the list under the right button. */
static void amui_row_menu(int k)
{
    tg_gui_state *s = amui.state;
    const tg_gui_chat *row;

    if (amui.busy || k >= s->chat_count || s->in_search ||
        amui.forward_id != 0UL || amui.find || amui.adding != 0UL ||
        !tg_gui_session_is_open()) {
        return;
    }
    if (k == DV_LIST_ARCHIVE && s->community_view && !s->archive_view) {
        amui_commune_menu(0);
        return;
    }
    if (k == DV_LIST_ARCHIVE) {
        amui_away_menu();
        return;
    }
    if (k < 0) {
        return;
    }
    row = &s->chats[k];
    if (tg_gui_topics_listed(s)) {
        if (row->index != TG_GUI_TOPIC_BACK_INDEX) {
            amui.row_beside = 0;
            amui_topic_menu(row);
        }
        return;
    }
    amui.row_beside = 0;
    amui_row_menu_of(row);
}

/* One of those beside a forum's topics. */
static void amui_beside_menu(int k)
{
    if (!amui.busy && amui.beside_on && k >= 0 &&
        k < amui_beside->chat_count && tg_gui_session_is_open()) {
        amui.row_beside = 1;
        amui_row_menu_of(&amui_beside->chats[k]);
    }
}

static void amui_row_menu_of(const tg_gui_chat *row)
{
    int kind = -1;

    if (row->index == 0UL || row->contact_row ||
        row->index == TG_GUI_ARCHIVE_MORE_INDEX ||
        TG_GUI_IS_ARCHIVE_EXTRA_ROW(row->index)) {
        return; /* no chat, or none of this list's */
    }
    if (TG_GUI_IS_NOT_A_CHAT_ROW(row->index)) {
        amui_commune_menu(row);
        return;
    }
    amui_popup_close();
    amui.row = *row;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (row->index != TG_GUI_SAVED_PEER_INDEX) {
        amui_chat_item(AMUI_CHAT_ARCHIVE, DV_ICON_ARCHIVE,
                       tg_gui_session_archive_view() ? TG_STR(MSG_G_UNARCHIVE)
                                                     : TG_STR(MSG_G_ARCHIVE));
    }
    if (!tg_gui_session_archive_view()) {
        amui_chat_item(AMUI_CHAT_PIN,
                       row->pinned ? DV_ICON_UNPIN : DV_ICON_PIN,
                       row->pinned ? TG_STR(MSG_G_UNPIN) : TG_STR(MSG_G_PIN));
    }
    if (row->index != TG_GUI_SAVED_PEER_INDEX) {
        kind = tg_gui_session_chat_kind(row->index);
        amui.row.muted = tg_gui_session_chat_muted(row->index, stdout) == 1;
        amui_chat_item(AMUI_CHAT_MUTE,
                       amui.row.muted ? DV_ICON_BELL : DV_ICON_SILENT,
                       amui.row.muted ? TG_STR(MSG_G_UNMUTE)
                                      : TG_STR(MSG_G_MUTE));
        if (!amui.row.muted) {
            amui_chat_item(AMUI_CHAT_TONE, DV_ICON_SOUND,
                           TG_STR(MSG_G_SOUND));
        }
        amui_chat_item(AMUI_CHAT_READ,
                       row->unread > 0 || row->unread_mark ? DV_ICON_CHECKS
                                                           : DV_ICON_COMMENTS,
                       row->unread > 0 || row->unread_mark
                           ? TG_STR(MSG_G_MARK_AS_READ)
                           : TG_STR(MSG_G_MARK_AS_UNREAD));
    }
    if (!tg_gui_session_archive_view()) {
        amui_chat_item(AMUI_CHAT_FOLDER, DV_ICON_FOLDER, AMUI_TEXT_TO_FOLDER);
    }
    if (row->index != TG_GUI_SAVED_PEER_INDEX) {
        amui_commune_items(row);
    }
    if (kind == 0 && !row->is_bot) {
        amui_chat_item(AMUI_CHAT_BLOCK, DV_ICON_BLOCK,
                       tg_gui_session_user_blocked(row->index, 0, stdout) == 1
                           ? TG_STR(MSG_G_UNBLOCK)
                           : TG_STR(MSG_G_BLOCK));
    }
    if (tg_gui_session_clear_may(row->index)) {
        amui_chat_item(AMUI_CHAT_CLEAR, DV_ICON_CLOSE, TG_STR(MSG_M_CLEAR));
    }
    if (row->index != TG_GUI_SAVED_PEER_INDEX && kind >= 0) {
        amui_chat_item(AMUI_CHAT_LEAVE,
                       kind == 0 ? DV_ICON_DELETE : DV_ICON_LEAVE,
                       kind == 0 ? TG_STR(MSG_G_DELETE_CHAT)
                                 : TG_STR(MSG_G_LEAVE));
    }
    if (amui.actions.count > 0) {
        amui.popup_what = AMUI_POPUP_ROW;
        amui.popup_left = 0;
        amui_popup_show();
    }
}

/* The folders the row's chat may be in, those it is in with a mark. */
static void amui_put_menu(void)
{
    int n = tg_gui_session_folder_count();
    int k;

    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; k < n && amui.actions.count < DV_POPUP_MAX - 1; ++k) {
        char name[TG_GUI_FOLDER_TITLE_MAX];

        tg_gui_driver_text_from_utf8(name, sizeof(name),
                                     tg_gui_session_folder_title(k));
        if (name[0] != '\0') {
            amui_chat_item(k, tg_gui_session_folder_holds(k, amui.row.index)
                                  ? DV_ICON_CHECK
                                  : -1,
                           name);
        }
    }
    amui_chat_item(AMUI_PUT_NEW, DV_ICON_FOLDER, AMUI_TEXT_NEW_FOLDER);
    amui.popup_what = AMUI_POPUP_PUT;
    amui.popup_left = 0;
    amui_popup_show();
}

/* A folder in its page of the settings, the box opened for it. */
static void amui_folder_page(int k, unsigned long with, int add)
{
    tg_gui_state *s = amui.state;
    int rc;

    amui.busy = 1;
    s->status[0] = '\0';
    rc = folders_begin(&amui.set, s, k, with);
    amui.busy = 0;
    if (!rc) {
        amui_toast(s->status);
        return;
    }
    amui_set_open(add ? FOLDERS_IN : FOLDERS_EDIT);
}

static void amui_folder_said(int rc, const char *why)
{
    tg_gui_state *s = amui.state;

    folders_say(s, rc, why);
    amui_folders_moved();
    if (s->status[0] != '\0') {
        amui_toast(s->status);
        s->status[0] = '\0';
    }
}

static void amui_put_do(int k)
{
    char why[AMUI_WHY];
    int rc;

    if (k == AMUI_PUT_NEW) {
        amui_folder_page(-1, amui.row.index, 0);
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_folder_put(
        k, amui.row.index, !tg_gui_session_folder_holds(k, amui.row.index),
        why, sizeof(why), stdout);
    amui.busy = 0;
    amui_folder_said(rc, why);
}

/* The chat carried was dropped on folder k, or on the button that makes
   one. */
static void amui_row_do(int what);

static void amui_put_drop(int k)
{
    char name[TG_GUI_FOLDER_TITLE_MAX];
    char line[TG_GUI_FOLDER_TITLE_MAX + 48];
    char why[AMUI_WHY];
    int rc;

    if (amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    if (k == DV_RAIL_EDIT) {
        amui_folder_page(-1, amui.carried.index, 0);
        return;
    }
    if (k == DV_RAIL_ARCHIVE) {
        amui.row = amui.carried;
        amui_row_do(AMUI_CHAT_ARCHIVE);
        return;
    }
    if (k < 0 || k >= tg_gui_session_folder_count()) {
        return;
    }
    why[0] = '\0';
    tg_gui_driver_text_from_utf8(name, sizeof(name),
                                 tg_gui_session_folder_title(k));
    amui.busy = 1;
    rc = tg_gui_session_folder_put(k, amui.carried.index, 1, why,
                                   sizeof(why), stdout);
    amui.busy = 0;
    amui_folder_said(rc, why);
    if (rc == 0) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_M_PUT_IN), name);
        amui_toast(line);
    }
}

/* The menu of folder k in the column. */
static void amui_rail_menu(int k)
{
    int n = tg_gui_session_folder_count();
    int all;
    int loud;

    if (k == DV_RAIL_ARCHIVE && !amui.busy && tg_gui_session_is_open()) {
        amui_away_menu();
        return;
    }
    if (amui.busy || k < 0 || k >= n || !tg_gui_session_is_open()) {
        return;
    }
    amui_popup_close();
    amui.rail_k = k;
    all = tg_gui_session_folder_title(k)[0] == '\0';
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_RAIL_EDIT, DV_ICON_EDIT,
                   all ? AMUI_TEXT_EDIT_FOLDERS : AMUI_TEXT_EDIT_FOLDER);
    if (!all) {
        amui_chat_item(AMUI_RAIL_ADD, DV_ICON_FOLDER, AMUI_TEXT_ADD_CHATS);
    }
    if (tg_gui_session_folder_unread(k, &loud) > 0) {
        amui_chat_item(AMUI_RAIL_READ, DV_ICON_CHECKS,
                       TG_STR(MSG_G_MARK_AS_READ));
    }
    if (!all) {
        if (tg_gui_session_folder_size(k) > 0) {
            amui_chat_item(AMUI_RAIL_MUTE,
                           tg_gui_session_folder_muted(k) ? DV_ICON_SOUND
                                                          : DV_ICON_SILENT,
                           tg_gui_session_folder_muted(k)
                               ? AMUI_TEXT_UNMUTE_ALL
                               : AMUI_TEXT_MUTE_ALL);
        }
        if (tg_gui_session_folder_shares(k)) {
            amui_chat_item(AMUI_RAIL_SHARE, DV_ICON_LINK,
                           AMUI_TEXT_SHARE_FOLDER);
        }
        if (tg_gui_session_folder_beside(k, -1) >= 0) {
            amui_chat_item(AMUI_RAIL_UP, -1, AMUI_TEXT_MOVE_UP);
        }
        if (tg_gui_session_folder_beside(k, 1) >= 0) {
            amui_chat_item(AMUI_RAIL_DOWN, -1, AMUI_TEXT_MOVE_DOWN);
        }
        amui_chat_item(AMUI_RAIL_DELETE, DV_ICON_DELETE,
                       AMUI_TEXT_DELETE_FOLDER);
    }
    amui.popup_what = AMUI_POPUP_RAIL;
    amui.popup_left = 0;
    amui_popup_show();
}

static const char *amui_folder_name(int k)
{
    static char name[TG_GUI_FOLDER_TITLE_MAX];

    tg_gui_driver_text_from_utf8(name, sizeof(name),
                                 tg_gui_session_folder_title(k));
    if (name[0] == '\0') {
        tg_gui_window_copy(name, sizeof(name), TG_STR(MSG_G_ALL_CHATS));
    }
    return name;
}

static void amui_rail_do(int what)
{
    char why[AMUI_WHY];
    int k = amui.rail_k;
    int rc = 0;

    why[0] = '\0';
    if (k >= tg_gui_session_folder_count()) {
        return;
    }
    switch (what) {
    case AMUI_RAIL_EDIT:
        if (tg_gui_session_folder_title(k)[0] == '\0') {
            amui_set_open(FOLDERS_LIST);
            return;
        }
        amui_folder_page(k, 0UL, 0);
        return;
    case AMUI_RAIL_ADD:
        amui_folder_page(k, 0UL, 1);
        return;
    case AMUI_RAIL_DELETE:
        folders_ask_delete(&amui.set, k);
        if (!amui_folder_ask(amui.set.ask)) {
            return;
        }
        amui.busy = 1;
        rc = tg_gui_session_folder_delete(k, why, sizeof(why), stdout);
        break;
    case AMUI_RAIL_SHARE:
        amui.state->status[0] = '\0';
        amui.busy = 1;
        rc = sharing_begin(&amui.set, amui.state, k);
        amui.busy = 0;
        if (rc) {
            amui_set_open(SHARING_LINKS);
        } else {
            amui_toast(amui.state->status);
            amui.state->status[0] = '\0';
        }
        return;
    case AMUI_RAIL_MUTE:
        amui.busy = 1;
        rc = tg_gui_session_folder_mute(k, !tg_gui_session_folder_muted(k),
                                        stdout);
        break;
    case AMUI_RAIL_READ:
        if (amui_ask(amui.window, amui_folder_name(k),
                     TG_STR(MSG_M_READ_ALL_ASK), TG_STR(MSG_M_READ_ANSWERS),
                     0) != 1 ||
            k >= tg_gui_session_folder_count()) {
            return;
        }
        amui.busy = 1;
        rc = tg_gui_session_folder_mark_read(k, stdout);
        break;
    default:
        amui.busy = 1;
        rc = tg_gui_session_folder_move(k, what == AMUI_RAIL_UP ? -1 : 1, why,
                                        sizeof(why), stdout);
        break;
    }
    amui.busy = 0;
    amui_folder_said(rc, why);
}

/* The folder held goes to the place of the to-th, on the glass alone. */
static void amui_rail_shift(amui_view *v, int to)
{
    static dv_folders was;
    dv_folders *f = &amui.folders;
    int at = amui.pin_at;
    int k;

    if (to < 0 || to >= f->count || at >= f->count ||
        f->title[to][0] == '\0') {
        return; /* All chats stays where it is */
    }
    was = *f;
    for (k = 0; k < f->count; ++k) {
        int from = k == to             ? at
                   : k >= at && k < to ? k + 1
                   : k <= at && k > to ? k - 1
                                       : k;

        strcpy(f->title[k], was.title[from]);
        f->unread[k] = was.unread[from];
        f->loud[k] = was.loud[from];
        if (from == was.current) {
            f->current = k;
        }
    }
    amui.pin_at = v->over = to;
    amui.pin_moved = 1;
    amui_redraw(amui.rail);
}

static void amui_rail_drop(int from)
{
    char why[AMUI_WHY];
    int rc;

    why[0] = '\0';
    if (amui.pin_at == from) {
        amui_folders_moved();
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_folder_place(from, amui.pin_at, why, sizeof(why),
                                     stdout);
    amui.busy = 0;
    amui_folder_said(rc, why);
}

static void amui_row_do(int what)
{
    tg_gui_state *s = amui.state;
    const tg_gui_chat *row = &amui.row;
    const char *said = s->status;
    char why[AMUI_WHY];
    int away = tg_gui_session_archive_view();
    int on;

    if (what == AMUI_CHAT_FOLDER) {
        amui_put_menu();
        return;
    }
    if (what == AMUI_CHAT_CLEAR) {
        amui_chat_clear(row->index, row->name);
        return;
    }
    if (what == AMUI_CHAT_TONE) {
        amui_chat_tone(row->index, row->name);
        return;
    }
    if (what == AMUI_CHAT_TOPIC) {
        amui.topic = row->index;
        amui_form_open(AMUI_FORM_TOPIC);
        return;
    }
    if (what == AMUI_CHAT_SHUT) {
        amui_topic_shut();
        return;
    }
    if (what == AMUI_CHAT_UNTOPIC) {
        amui_topic_gone();
        return;
    }
    if (amui_topic_do(what)) {
        return;
    }
    if (what >= COMMUNE_FIRST && what <= COMMUNE_LAST) {
        amui_commune_do(what);
        return;
    }
    s->status[0] = '\0';
    amui.busy = 1;
    switch (what) {
    case AMUI_CHAT_ARCHIVE:
        on = tg_gui_session_set_archived(row->index, !away, stdout);
        said = on != 0 ? TG_STR(MSG_ST_COULD_NOT_MOVE_THE_CHAT)
               : away  ? TG_STR(MSG_ST_BACK_IN_YOUR_CHATS)
                       : ""; /* one sees it go */
        if (on == 0 && away && tg_gui_session_archived_count() == 0) {
            tg_gui_session_set_archive_view(0);
        }
        break;
    case AMUI_CHAT_PIN:
        if (tg_gui_session_folder_count() > 0 &&
            tg_gui_session_folder_title(tg_gui_session_folder_current())[0] !=
                '\0') { /* on top of this folder alone */
            on = tg_gui_session_folder_pin(row->index, !row->pinned, why,
                                           sizeof(why), stdout);
            folders_say(s, on, why);
            break;
        }
        on = tg_gui_session_set_pinned(row->index, !row->pinned, stdout);
        said = on == 0   ? ""
               : on == 1 ? TG_STR(MSG_ST_TOO_MANY_PINNED_CHATS_UNPIN)
                         : TG_STR(MSG_ST_COULD_NOT_CHANGE_THE_PIN);
        break;
    case AMUI_CHAT_READ:
        on = row->unread == 0 && !row->unread_mark;
        said = tg_gui_session_mark_unread(row->index, on, stdout) != 0
                   ? TG_STR(MSG_ST_COULD_NOT_CHANGE_IT_NETWORK)
                   : "";
        break;
    case AMUI_CHAT_BLOCK:
        on = tg_gui_session_user_blocked(row->index, 1, stdout);
        if (on >= 0 && tg_gui_frontend_block(s, row->index, row->name, on,
                                             &amui_act_ui) &&
            row->index == amui.about.peer) {
            amui.about.page.blocked = !on;
        }
        break;
    case AMUI_CHAT_MUTE:
        if (amui_mute(row->index, !row->muted) > 0) {
            if (row->index == amui.about.peer) {
                amui.about.muted = !row->muted;
            }
            tg_gui_session_refresh_chats();
        }
        break;
    default:
        amui.busy = 0;
        amui_chat_leave(row->index, row->name);
        return;
    }
    amui.busy = 0;
    s->nav_chat = -1;
    amui_changed();
    if (said[0] != '\0') {
        amui_toast(said);
    }
    if (what == AMUI_CHAT_MUTE) {
        amui_mute_more();
    }
}

/* ---- Several messages selected ---- */

static void amui_picks_end(void)
{
    if (amui.state->pick_mode) {
        tg_gui_pick_end(amui.state);
        amui_picked();
    }
}

/* Message mi was clicked: with it all the messages from the last one, or
   the other parts of its album. */
static void amui_pick_turn(int value)
{
    tg_gui_state *s = amui.state;
    int mi = value >> 2;
    int extend = value & 1;
    int all = value & 2;
    int parts = 1;
    int on;
    int k;

    if (!s->pick_mode || mi < 0 || mi >= s->message_count ||
        mi >= amui.history.count) {
        return;
    }
    if (all && !extend) {
        parts = amui.history.box[mi].parts;
        parts = parts < 1 ? 1 : parts;
    }
    on = !s->messages[mi].picked;
    for (k = 0; k < parts && s->pick_mode; ++k) {
        if (extend || parts == 1 || (s->messages[mi + k].picked != 0) != on) {
            (void)tg_gui_pick_toggle(s, mi + k, extend);
        }
    }
    amui_picked();
}

/* The mouse is held and goes over the chat: the messages between where it
   was pressed and where it is. */
static void amui_pick_sweep(int from, int to)
{
    tg_gui_state *s = amui.state;
    int parts = amui.history.box[to].parts;

    tg_gui_pick_begin(s, from);
    if (to > from && parts > 1) {
        to += parts - 1;
    } else if (to <= from && amui.history.box[from].parts > 1) {
        (void)tg_gui_pick_toggle(s, from + amui.history.box[from].parts - 1,
                                 1);
    }
    (void)tg_gui_pick_toggle(s, to, 1);
    amui_picked();
}

/* The messages selected as text, each under who wrote it and when. */
static void amui_picks_copy(void)
{
    static char words[TG_GUI_MSG_TEXT_MAX];
    static unsigned long ids[TG_GUI_MAX_MESSAGES];
    const tg_gui_state *s = amui.state;
    int count = tg_gui_pick_ids(s, ids, TG_GUI_MAX_MESSAGES, TG_GUI_PICK_ALL);
    unsigned long size = (unsigned long)count * (TG_GUI_MSG_TEXT_MAX +
                                                 TG_GUI_NAME_MAX + 32UL) +
                         1UL;
    unsigned long at = 0UL;
    char *text = count > 0 ? (char *)malloc((size_t)size) : 0;
    int year;
    int month;
    int day;
    int i;
    int k;

    if (text == 0) {
        return;
    }
    text[0] = '\0';
    for (i = 0; i < s->message_count; ++i) {
        const tg_gui_message *m = &s->messages[i];

        for (k = 0; k < count && ids[k] != m->id; ++k) {
            ;
        }
        if (k == count) {
            continue;
        }
        if (at > 0UL) {
            text[at++] = '\n';
        }
        dv_date_of(m->day, &year, &month, &day);
        at += (unsigned long)sprintf(text + at, "%s, [%02d/%02d/%04d %s]\n",
                                     m->sender, day % 100, month % 100,
                                     year % 10000, m->clock);
        tg_gui_message_words(m, words, sizeof(words));
        tg_gui_strip_markers(words, sizeof(words), words);
        at += (unsigned long)sprintf(text + at, "%s\n", words);
    }
    amui_toast(tg_gui_clip_write_text(text) ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                                            : TG_STR(MSG_ST_COPY_FAILED));
    free(text);
}

static void amui_picks(int what)
{
    tg_gui_state *s = amui.state;
    unsigned long first = 0UL;

    if (!s->pick_mode || amui.busy) {
        return;
    }
    if (what == AMUI_PICKS_SAVE) {
        (void)amui_picks_save(1);
        amui_picks_end();
        amui_files_show(1);
        amui_files_next();
        amui_photo_wanted();
    } else if (what == AMUI_PICKS_COPY) {
        amui_picks_copy();
    } else if (what == DV_HEADER_FORWARD) {
        if (tg_gui_pick_ids(s, &first, 1, TG_GUI_PICK_ALL) == 1) {
            amui_forward_begin(first, 1);
        }
    } else if (what == DV_HEADER_DELETE) {
        s->status[0] = '\0';
        amui.busy = 1;
        tg_gui_frontend_delete_picked(s, &amui_act_ui);
        amui.busy = 0;
        if (!s->pick_mode) {
            amui_changed();
            amui_picked();
            amui_toast(s->status);
        }
    } else {
        amui_picks_end();
    }
}

static void amui_header(int what)
{
    if (amui.busy || amui.about.peer == 0UL ||
        amui.state->title[0] == '\0') {
        return;
    }
    if (what >= DV_HEADER_FORWARD) {
        amui_picks(what);
        return;
    }
    switch (what) {
    case DV_HEADER_BACK:
        amui_comments_back();
        break;
    case DV_HEADER_SEARCH:
        amui_find_begin();
        break;
    case DV_HEADER_DOTS: /* under them, from the keyboard too */
        amui.popup_x = _window(amui.header)->LeftEdge + _mright(amui.header) -
                       5;
        amui.popup_y = _window(amui.header)->TopEdge + _mbottom(amui.header) -
                       5;
        amui_chat_menu();
        break;
    default:
        amui_side(!amui.side_on);
        amui.read_beats = 0;
        break;
    }
}

static void amui_side_view(int view)
{
    int rc;

    amui.busy = 1;
    amui_status(TG_STR(MSG_ST_ASKING_TELEGRAM));
    rc = column_open_view(&amui.about, amui.state, view);
    amui_status("");
    amui.busy = 0;
    if (rc != 0) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    amui_data(amui.info)->scroll = 0;
    amui.about.seeking = view == COLUMN_MEMBERS;
    amui_side_draw();
}

/* What is in the column's field, looked for in its list: now, or when no
   other letter comes. */
static void amui_seek(int go)
{
    STRPTR typed = 0;
    int rc;

    if (!amui.seek_on) {
        return;
    }
    if (!go) {
        amui.seek_beats = AMUI_SEARCH_BEATS;
        return;
    }
    if (amui.busy) {
        return;
    }
    amui.seek_beats = 0;
    GetAttr(MUIA_Textinput_Contents, amui.seek, (ULONG *)&typed);
    amui.busy = 1;
    rc = column_seek(&amui.about, amui.state,
                     typed != 0 ? (const char *)typed : "");
    amui.busy = 0;
    if (rc != 0) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
    amui_data(amui.info)->scroll = 0;
    amui_side_draw();
}

/* The field is asked for, or sent away with what it had found. */
static void amui_seek_turn(void)
{
    if (amui.about.seeking && amui.about.words[0] != '\0') {
        SetAttrs(amui.seek, MUIA_NoNotify, TRUE, MUIA_Textinput_Contents,
                 (ULONG) "", TAG_DONE);
        amui_seek(1);
    }
    amui.about.seeking = !amui.about.seeking;
    amui_side_draw();
}

/* Whether the last rows of the column are on show, or nearly: once for each
   scroll, so that no answer is not asked for again and again. */
static void amui_side_near(void)
{
    static int was_scroll = -1;
    static int was_total = -1;
    int scroll = amui_data(amui.info)->scroll;
    int total = amui.about.info.total;

    if (!amui.side_on || (scroll == was_scroll && total == was_total)) {
        return;
    }
    was_scroll = scroll;
    was_total = total;
    amui.about.near = scroll + 3 * _mheight(amui.info) > total;
}

/* What the strip over the column has beside its title. */
static int amui_info_with(void)
{
    if (amui.about.pick_count > 0) {
        return DV_INFO_WITH_PICKS;
    }
    return (amui.about.view != COLUMN_PAGE ? DV_INFO_WITH_BACK : 0) |
           (column_seeks(&amui.about) ? DV_INFO_WITH_FIND : 0);
}

/* The pictures of who the open chat is with, or its own, one by one. */
static void amui_portraits(void)
{
    int n = -1;

    if (amui.view_window != 0) {
        return;
    }
    amui.busy = 1;
    amui_status(TG_STR(MSG_ST_ASKING_TELEGRAM));
    viewer_free(&amui.photo);
    amui.photo.gallery =
        portraits_new(amui.about.peer, amui.state->title);
    if (amui.photo.gallery != 0) {
        n = portraits_read(amui.photo.gallery);
    }
    amui_status("");
    amui.busy = 0;
    if (n > 0) {
        amui_view_open(0);
        return;
    }
    viewer_free(&amui.photo);
    amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
}

/* A row of the third column, or (below 0) its strip. */
/* Something is done with message k of the column's list, or with all those
   chosen there. */
static int amui_hit_k;

/* The file of message k of the list, which need not be among those of the
   chat on show: brought here, or opened, or heard; one on its way is given
   up. */
static void amui_hit_file(int k, int play)
{
    column *c = &amui.about;
    tg_gui_state *s = amui.state;
    int sound = c->view != COLUMN_FILES;
    unsigned long id;
    char path[200];
    int i;

    if (amui.busy || k < 0 || k >= c->hit_count - (c->more != 0)) {
        return;
    }
    id = c->hits[k].index;
    for (i = 0; sound && play && i < s->message_count; ++i) {
        if (s->messages[i].id == id && s->messages[i].playable) {
            amui_file(i, 1);
            return;
        }
    }
    s->status[0] = '\0';
    if (sound && play && amui_heard_here() && amui_heard_id() == id) {
        amui_heard_hold(!amui_heard_held());
        amui_heard();
        return;
    }
    if (files_drop(&amui.wanted, id)) {
        amui.gif_no[amui.gif_no_at++ % AMUI_NO] = id;
        amui_files_show(0);
        return;
    }
    if (sound && play) {
        amui.hit_sound = id;
        amui.hit_song = c->view == COLUMN_SONGS;
    }
    if (tg_gui_session_saved_path(id, path, sizeof(path))) {
        amui.busy = 1;
        if (sound) {
            amui_hear(id, path);
            s->status[0] = '\0';
        } else {
            tg_gui_open_saved(s, id, 0, &amui_act_ui);
        }
        amui.busy = 0;
        amui_toast(s->status);
        amui_side_files(1); /* it may have been deleted by hand */
        return;
    }
    if (files_add(&amui.wanted, id, sound && play)) {
        amui_files_show(1);
        amui_files_next();
    }
}

static void amui_hit_do(int what)
{
    column *c = &amui.about;
    tg_gui_state *s = amui.state;

    if (amui.busy) {
        return;
    }
    if (what == AMUI_HIT_SHOW) {
        if (amui_hit_k < c->hit_count) {
            amui_jump(c->hits[amui_hit_k].index);
        }
        return;
    }
    if (what == AMUI_HIT_FILE || what == AMUI_HIT_GET) {
        amui_hit_file(amui_hit_k, what == AMUI_HIT_FILE);
        return;
    }
    if (c->pick_count == 0) {
        column_pick(c, amui_hit_k);
    }
    if (what == AMUI_HIT_FORWARD && c->pick_count > 0) {
        amui_forward_begin(c->picks[0], 0);
        amui.forward_hits = 1;
    } else if (what == AMUI_HIT_DELETE) {
        s->status[0] = '\0';
        amui.busy = 1;
        if (tg_gui_frontend_delete_ids(s, c->picks, c->pick_count,
                                       &amui_act_ui)) {
            column_picks_gone(c);
        }
        amui.busy = 0;
        amui_changed();
        amui_toast(s->status);
        s->status[0] = '\0';
    }
    amui_side_draw();
}

/* The right button on message k of the list; when some are chosen it is
   one more of them, or one less. */
static void amui_hit_menu(int k)
{
    column *c = &amui.about;

    amui_popup_close();
    if (amui.busy || k < 0 || k >= c->hit_count - (c->more != 0)) {
        return;
    }
    if (c->pick_count > 0) {
        column_pick(c, k);
        amui_side_draw();
        return;
    }
    amui_hit_k = k;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (column_has_files(c)) {
        int sound = c->view != COLUMN_FILES;
        int is = c->file[k];

        if (is == DV_FILE_WAITS || is == DV_FILE_MOVES) {
            amui_chat_item(AMUI_HIT_GET, DV_ICON_CLOSE,
                           TG_STR(MSG_W_CANCEL));
        } else {
            if (sound) {
                amui_chat_item(AMUI_HIT_FILE, DV_ICON_PLAY,
                               TG_STR(MSG_G_PLAY));
            } else if (is == DV_FILE_HERE) {
                amui_chat_item(AMUI_HIT_FILE, DV_ICON_FILE,
                               TG_STR(MSG_G_OPEN));
            }
            if (is == DV_FILE_THERE) {
                amui_chat_item(AMUI_HIT_GET, DV_ICON_SAVE,
                               TG_STR(MSG_G_DOWNLOAD));
            }
        }
    }
    amui_chat_item(AMUI_HIT_SHOW, DV_ICON_COMMENTS,
                   TG_STR(MSG_X_SHOW_IN_CHAT));
    amui_chat_item(AMUI_HIT_FORWARD, DV_ICON_FORWARD,
                   TG_STR(MSG_G_FORWARD_TO));
    amui_chat_item(AMUI_HIT_SELECT, DV_ICON_SELECT, TG_STR(MSG_G_SELECT));
    amui_chat_item(AMUI_HIT_DELETE, DV_ICON_DELETE, TG_STR(MSG_G_DELETE));
    amui.popup_what = AMUI_POPUP_HIT;
    amui.popup_left = 1;
    amui_popup_show();
}

static void amui_info(int id)
{
    column *c = &amui.about;

    if (amui.busy) {
        return;
    }
    if (c->pick_count > 0 && (id == -DV_INFO_TOP_CLOSE ||
                              (id >= COLUMN_DO_HIT))) {
        if (id < 0) {
            c->pick_count = 0;
        } else {
            column_pick(c, id - COLUMN_DO_HIT);
        }
        amui_side_draw();
        return;
    }
    if (id == -DV_INFO_TOP_FORWARD || id == -DV_INFO_TOP_DELETE) {
        amui_hit_do(id == -DV_INFO_TOP_FORWARD ? AMUI_HIT_FORWARD
                                               : AMUI_HIT_DELETE);
    } else if (id == -DV_INFO_TOP_CLOSE) {
        amui_side(0);
    } else if (id == -DV_INFO_TOP_FIND) {
        amui_seek_turn();
    } else if (id == -DV_INFO_TOP_BACK) {
        amui_side_view(COLUMN_PAGE);
    } else if (id == COLUMN_DO_URL) {
        char url[TG_GUI_STATUS_MAX];

        column_url(c, url);
        amui_toast(tg_gui_clip_write_text(url)
                       ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                       : TG_STR(MSG_ST_COPY_FAILED));
    } else if (id == COLUMN_DO_CHANNEL) {
        char url[60];

        sprintf(url, "https://t.me/%.39s", c->page.channel_name);
        amui_link(url);
    } else if (id == COLUMN_DO_NOTE) {
        amui_form_open(AMUI_FORM_CONTACT);
    } else if (id == COLUMN_DO_NAME || id == COLUMN_DO_PHONE ||
               id == COLUMN_DO_ALSO) {
        amui_toast(tg_gui_clip_write_text(id == COLUMN_DO_NAME   ? c->link
                                          : id == COLUMN_DO_ALSO ? c->page.also
                                              : c->page.phone)
                       ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                       : TG_STR(MSG_ST_COPY_FAILED));
    } else if (id == COLUMN_DO_PLACE) {
        static char map[PERSON_MAP];

        person_map(map, &c->page);
        amui_link(map);
    } else if (id == COLUMN_DO_FACE) {
        amui_portraits();
    } else if (id == COLUMN_DO_MUTE) {
        amui_chat_mute(1);
    } else if (id == COLUMN_DO_BLOCK) {
        amui_chat_block();
    } else if (id == COLUMN_DO_ADD) {
        amui_add_begin();
    } else if (id == COLUMN_DO_ME) {
        amui.person = -1;
        amui.person_of = c->peer;
        amui_form_open(AMUI_FORM_RANK);
    } else if (id == COLUMN_DO_LEAVE) {
        amui_chat_leave(amui.about.peer, amui.state->title);
    } else if (id == COLUMN_DO_MORE) {
        amui.busy = 1;
        if (column_more(c, amui.state) != 0) {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        }
        amui.busy = 0;
        amui_side_draw();
    } else if (id >= COLUMN_DO_HIT && c->view == COLUMN_GIFTS) {
        amui_gift_show(id - COLUMN_DO_HIT);
    } else if (id >= COLUMN_DO_HIT && c->view == COLUMN_MUSIC) {
        amui_page_song(id - COLUMN_DO_HIT);
    } else if (id >= COLUMN_DO_HIT && c->view == COLUMN_STORIES) {
        amui_tale_kept(id - COLUMN_DO_HIT);
    } else if (id >= COLUMN_DO_HIT && column_has_files(c)) {
        amui_hit_file(id - COLUMN_DO_HIT, 1);
    } else if (id >= COLUMN_DO_HIT) {
        unsigned long at = c->hits[id - COLUMN_DO_HIT].index;
        int photo = c->view == COLUMN_PHOTOS;
        int k;

        amui_jump(at);
        for (k = 0; photo && k < amui.state->message_count; ++k) {
            if (amui.state->messages[k].id == at &&
                amui.state->messages[k].has_photo) {
                amui_view_open(k);
                break;
            }
        }
    } else if (id >= COLUMN_DO_PERSON) {
        int rc;

        amui_edit_end();
        amui_search_end();
        amui_lists_page(0);
        amui.busy = 1;
        rc = column_open_peer(c, amui.state, id - COLUMN_DO_PERSON);
        amui.busy = 0;
        if (rc == 0) {
            amui_opened();
        } else {
            amui_list_back();
            amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        }
    } else if (id >= COLUMN_DO_VIEW) {
        amui_side_view(id - COLUMN_DO_VIEW);
    }
}

/* ---- What may be done to a member ---- */

static void amui_person_menu(int k)
{
    int row;
    int can;

    if (amui.busy ||
        (amui.about.view != COLUMN_PAGE &&
         amui.about.view != COLUMN_MEMBERS) ||
        !amui.about.members_kept || amui.state->in_search) {
        return; /* the search's results keep the session's list */
    }
    amui_popup_close();
    amui.busy = 1;
    row = column_member(&amui.about, k);
    amui.busy = 0;
    if (row < 0) {
        return;
    }
    amui.person = k;
    amui.person_of = amui.about.peer;
    tg_gui_window_copy(amui.row.name, sizeof(amui.row.name),
                       amui.about.people[k].name);
    can = tg_gui_session_member_can(row);
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (amui.person_of == tg_gui_session_current_peer_index()) {
        char whose[80];

        tg_locale_format(whose, sizeof(whose), TG_STR(MSG_M_FROM_S),
                         amui.row.name);
        amui_chat_item(AMUI_THEIRS, DV_ICON_SEARCH, whose);
    }
    if (can & TG_GUI_MEMBER_ACCEPT) {
        amui_chat_item(TG_GUI_MEMBER_ACCEPT, DV_ICON_CHECK,
                       TG_STR(MSG_G_MEMBER_ACCEPT));
    }
    if (can & TG_GUI_MEMBER_DECLINE) {
        amui_chat_item(TG_GUI_MEMBER_DECLINE, DV_ICON_CLOSE,
                       TG_STR(MSG_G_MEMBER_DECLINE));
    }
    if ((can & TG_GUI_MEMBER_PROMOTE) && !(can & TG_GUI_MEMBER_DISMISS)) {
        amui_chat_item(TG_GUI_MEMBER_PROMOTE, DV_ICON_PERSON,
                       TG_STR(MSG_G_MEMBER_MAKE_ADMIN));
    }
    if ((can & TG_GUI_MEMBER_PROMOTE) && (can & TG_GUI_MEMBER_DISMISS)) {
        amui_chat_item(TG_GUI_MEMBER_PROMOTE, DV_ICON_SLIDERS,
                       TG_STR(MSG_G_MEMBER_ADMIN_RIGHTS));
    }
    if (can & TG_GUI_MEMBER_DISMISS) {
        amui_chat_item(TG_GUI_MEMBER_DISMISS, DV_ICON_PERSON,
                       TG_STR(MSG_G_MEMBER_DISMISS));
    }
    if (can & TG_GUI_MEMBER_TAG) {
        amui_chat_item(TG_GUI_MEMBER_TAG, DV_ICON_EDIT,
                       TG_STR(MSG_G_MEMBER_TAG));
    }
    if (can & TG_GUI_MEMBER_UNBAN) {
        amui_chat_item(TG_GUI_MEMBER_UNBAN, DV_ICON_CHECK,
                       TG_STR(MSG_G_MEMBER_LIFT));
    }
    if (can & TG_GUI_MEMBER_RESTRICT) {
        amui_chat_item(TG_GUI_MEMBER_RESTRICT, DV_ICON_SILENT,
                       TG_STR(MSG_G_MEMBER_RESTRICT));
    }
    if (can & TG_GUI_MEMBER_BAN) {
        amui_chat_item(TG_GUI_MEMBER_BAN, DV_ICON_CLOCK,
                       TG_STR(MSG_G_MEMBER_BAN));
    }
    if (can & TG_GUI_MEMBER_REMOVE) {
        amui_chat_item(TG_GUI_MEMBER_REMOVE, DV_ICON_BLOCK,
                       TG_STR(MSG_G_MEMBER_REMOVE));
    }
    {
        commune_line line;

        if (commune_member(can, &line)) {
            amui_chat_item(line.id, line.icon, line.text);
        }
    }
    if (amui.actions.count > 0) {
        amui.popup_what = AMUI_POPUP_PERSON;
        amui.popup_left = 1;
        amui_popup_show();
    }
}

static void amui_set_open(int page);

/* The rights of the one clicked, as an admin or as who is limited, on the
   page "Administrators" and "Restricted" have for them. */
static void amui_person_page(int what)
{
    int rc;

    if (amui.busy || amui.prefs != 0 || amui.person_of != amui.about.peer ||
        amui.state->in_search) {
        return;
    }
    amui.busy = 1;
    rc = column_member(&amui.about, amui.person); /* the same one still */
    if (rc >= 0) {
        rc = manage_member(&amui.set, amui.state, amui.about.peer,
                           &amui.about.people[amui.person],
                           amui.about.people_count, what);
    }
    amui.busy = 0;
    if (rc == MANAGE_PAGE) {
        amui_set_open(amui.set.page);
    } else if (rc >= 0) {
        amui_toast(amui.state->status);
        amui.state->status[0] = '\0';
    }
}

/* A member out of every chat of the community, or back. */
static void amui_person_commune(int unban)
{
    char said[TG_GUI_STATUS_MAX];
    int row;
    int ok;

    if ((!unban && !commune_ban_ask(amui.row.name, &amui_act_ui)) ||
        amui.busy || amui.person_of != amui.about.peer ||
        amui.state->in_search) {
        return;
    }
    amui.busy = 1;
    row = column_member(&amui.about, amui.person); /* the same one still */
    ok = row >= 0 && commune_ban(row, unban, amui.row.name, said, sizeof(said));
    amui.busy = 0;
    if (row >= 0) {
        amui_toast(said);
    }
    if (ok) {
        amui.about.has_members = 0;
        amui.read_beats = 1; /* the list as it is now */
    }
}

static void amui_person_do(int what)
{
    static char body[256];
    const char *name = amui.row.name;
    const char *group = amui.state->title;
    const char *answers = 0;
    const char *done;
    char why[AMUI_WHY];
    unsigned long seconds = 0UL;
    LONG pick = 1;
    int row;
    int rc;

    if (what == AMUI_THEIRS) {
        if (amui.busy || amui.person_of != amui.about.peer ||
            amui.state->in_search) {
            return;
        }
        amui.busy = 1;
        row = column_member(&amui.about, amui.person); /* the same one */
        rc = row >= 0 && tg_gui_session_search_from_member(row);
        amui.busy = 0;
        if (rc) {
            amui_find_theirs(amui.row.name);
        }
        return;
    }
    if (what == COMMUNE_BAN || what == COMMUNE_UNBAN) {
        amui_person_commune(what == COMMUNE_UNBAN);
        return;
    }
    if (what == TG_GUI_MEMBER_TAG) {
        if (amui.person_of == amui.about.peer) {
            amui_form_open(AMUI_FORM_RANK);
        }
        return;
    }
    if (what == TG_GUI_MEMBER_RESTRICT ||
        (what == TG_GUI_MEMBER_PROMOTE &&
         tg_gui_session_chat_kind(amui.about.peer) == 2)) {
        amui_person_page(what);
        return;
    }
    switch (what) {
    case TG_GUI_MEMBER_REMOVE:
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_REMOVE_S_FROM_S),
                         name, group);
        answers = TG_STR(MSG_RQ_REMOVE_CANCEL);
        done = TG_STR(MSG_ST_S_IS_OUT);
        break;
    case TG_GUI_MEMBER_BAN:
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_KEEP_S_OUT_OF_S),
                         name, group);
        answers = TG_STR(MSG_RQ_DAY_WEEK_MONTH_CANCEL);
        done = TG_STR(MSG_ST_S_IS_OUT);
        break;
    case TG_GUI_MEMBER_PROMOTE:
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_MAKE_S_ADMIN_OF_S),
                         name, group);
        answers = TG_STR(MSG_RQ_MAKE_ADMIN_CANCEL);
        done = TG_STR(MSG_ST_S_IS_AN_ADMIN);
        break;
    case TG_GUI_MEMBER_DISMISS:
        tg_locale_format(body, sizeof(body), TG_STR(MSG_W_TAKE_ADMIN_FROM_S),
                         name);
        answers = TG_STR(MSG_RQ_DISMISS_CANCEL);
        done = TG_STR(MSG_ST_S_IS_NO_ADMIN);
        break;
    case TG_GUI_MEMBER_UNBAN:
        done = TG_STR(MSG_ST_S_HAS_NO_LIMITS);
        break;
    case TG_GUI_MEMBER_ACCEPT:
        done = TG_STR(MSG_ST_S_IS_IN);
        break;
    default:
        done = TG_STR(MSG_ST_S_TURNED_AWAY);
        break;
    }
    if (answers != 0) {
        pick = amui_ask(amui.window, TG_STR(MSG_RQ_MEMBERS), body, answers,
                        what != TG_GUI_MEMBER_ACCEPT);
    }
    if (pick < 1) {
        return;
    }
    if (what == TG_GUI_MEMBER_BAN) {
        seconds = pick == 1   ? 86400UL
                  : pick == 2 ? 7UL * 86400UL
                              : 30UL * 86400UL;
    }
    if (amui.busy || amui.person_of != amui.about.peer ||
        amui.state->in_search) {
        return;
    }
    amui.busy = 1;
    row = column_member(&amui.about, amui.person); /* the same one still */
    if (row < 0) {
        amui.busy = 0;
        return;
    }
    rc = tg_gui_session_member_act(row, what, 0UL, seconds, "",
                                   why, sizeof(why), stdout);
    amui.busy = 0;
    tg_locale_format(body, sizeof(body), done, name);
    amui_told(rc, why, body);
    if (rc == 0) {
        amui.about.has_members = 0;
        amui.read_beats = 1; /* the list as it is now */
    }
}

/* ---- What the composer's keys and menu do ---- */

static char amui_clip[TG_GUI_INPUT_MAX];

static void amui_paste_picture(void);
static void amui_tray_paste(void);

static void amui_paste(void)
{
    tg_gui_state *s = amui.state;
    unsigned long got;
    unsigned long in;
    char line[TG_GUI_STATUS_MAX];

    if (tg_gui_clip_has_picture()) {
        if (amui.box == 0) {
            amui_paste_picture();
        }
        return;
    }
    got = tg_gui_clip_read_text(amui_clip, sizeof(amui_clip));
    got = compose_clean(amui_clip,
                        got < sizeof(amui_clip) ? got
                                                : sizeof(amui_clip) - 1UL);
    if (got == 0UL) {
        amui_toast(TG_STR(MSG_ST_CLIPBOARD_IS_EMPTY));
        return;
    }
    in = compose_insert(&amui.undo, s, amui_clip, got, COMPOSE_WHOLE);
    amui.typed = 1;
    got += tg_gui_clip_text_left();
    if (in < got) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_PASTED_LU_OF_LU_CHARACTERS), in, got);
        amui_toast(line);
    }
}

static void amui_edit_menu(void)
{
    tg_gui_state *s = amui.state;
    unsigned long from;
    unsigned long to;

    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (compose_can_undo(&amui.undo)) {
        amui_chat_item(AMUI_EDIT_UNDO, -1, TG_STR(MSG_M_UNDO));
    }
    if (amui.undo.at + 1 < amui.undo.count) {
        amui_chat_item(AMUI_EDIT_REDO, -1, TG_STR(MSG_M_REDO));
    }
    if (compose_selected(s, &from, &to)) {
        amui_chat_item(AMUI_EDIT_CUT, -1, TG_STR(MSG_MENU_CUT));
        amui_chat_item(AMUI_EDIT_COPY, -1, TG_STR(MSG_MENU_COPY));
    }
    amui_chat_item(AMUI_EDIT_PASTE, -1, TG_STR(MSG_MENU_PASTE));
    if (s->input[0] != '\0') {
        amui_chat_item(AMUI_EDIT_ALL, -1, TG_STR(MSG_M_SELECT_ALL));
    }
    if (compose_selected(s, &from, &to) && s->markdown) {
        amui_chat_item(AMUI_EDIT_STYLE, -1, TG_STR(MSG_K_BOLD));
        amui_chat_item(AMUI_EDIT_STYLE + 1, -1, TG_STR(MSG_K_ITALIC));
        amui_chat_item(AMUI_EDIT_STYLE + 2, -1, TG_STR(MSG_K_UNDERLINE));
        amui_chat_item(AMUI_EDIT_STYLE + 3, -1, TG_STR(MSG_K_STRIKE));
        amui_chat_item(AMUI_EDIT_STYLE + 4, -1, TG_STR(MSG_K_CODE));
        amui_chat_item(AMUI_EDIT_STYLE + 5, -1, TG_STR(MSG_K_SPOILER));
        amui_chat_item(AMUI_EDIT_QUOTE, -1, TG_STR(MSG_M_QUOTE));
        amui_chat_item(AMUI_EDIT_STYLE + 6, -1, TG_STR(MSG_K_LINK));
        amui_chat_item(AMUI_EDIT_PLAIN, -1, TG_STR(MSG_M_PLAIN_TEXT));
    }
    amui.popup_what = AMUI_POPUP_EDIT;
    amui.popup_left = 0;
    amui_popup_show();
}

/* The last message of one's own that has words, to be changed. */
static void amui_edit_last(void)
{
    const tg_gui_state *s = amui.state;
    int i;

    for (i = s->message_count - 1; i >= 0; --i) {
        const tg_gui_message *m = &s->messages[i];

        if (m->is_own && !m->is_system && m->text[0] != '\0') {
            amui_act(TG_GUI_CTX_EDIT, i);
            (void)amui_center(m->id);
            return;
        }
    }
}

/* What round the words makes them bold and so on, as it is typed. */
static const struct {
    const char *mark;
    const char *end;
} amui_styles[7] = {{"**", "**"}, {"__", "__"}, {"++", "++"}, {"~~", "~~"},
                    {"`", "`"},   {"||", "||"}, {"[", "](https://)"}};

/* What is being written waits aside, one text for each chat, and comes back
   with what it answers. */
static void amui_aside(void)
{
    tg_gui_state *s = amui.state;
    int is;

    if (amui.box != 0 || s->edit_to_id != 0UL || rec_on() ||
        amui.wide_does != AMUI_WIDE_NONE) {
        return;
    }
    is = aside_press(s);
    amui_toast(is == ASIDE_PUT       ? TG_STR(MSG_ST_TEXT_PUT_ASIDE)
               : is == ASIDE_BACK    ? TG_STR(MSG_ST_TEXT_BACK)
               : is == ASIDE_SWAPPED ? TG_STR(MSG_ST_TEXTS_SWAPPED)
                                     : TG_STR(MSG_ST_NOTHING_PUT_ASIDE));
    if (is == ASIDE_NOTHING || is == ASIDE_FULL) {
        return;
    }
    amui_input_new();
    amui.typed = 1; /* the chat's draft on Telegram too */
    amui_bar();
}

/* The message answered: the one before it, or after it; after the last
   there is none. */
static void amui_answer_step(int dir)
{
    tg_gui_state *s = amui.state;
    int i = s->message_count;
    int k;

    if (amui.busy || amui.box != 0 || s->edit_to_id != 0UL || rec_on() ||
        amui.wide_does != AMUI_WIDE_NONE || !tg_gui_session_is_open()) {
        return;
    }
    for (k = 0; s->reply_to_id != 0UL && k < s->message_count; ++k) {
        if (s->messages[k].id == s->reply_to_id) {
            i = k;
        }
    }
    do {
        i += dir;
    } while (i >= 0 && i < s->message_count &&
             (s->messages[i].is_system || s->messages[i].id == 0UL));
    if (i >= s->message_count) {
        if (s->reply_to_id != 0UL) {
            s->reply_to_id = 0UL;
            s->reply_sender[0] = '\0';
            s->reply_snippet[0] = '\0';
            amui_bar();
        }
    } else if (i >= 0) {
        tg_gui_frontend_reply(s, i);
        s->status[0] = '\0';
        amui_bar();
        (void)amui_center(s->messages[i].id);
    }
}

/* The reaction that is one double click away; it takes it back too. */
static void amui_react_quick(unsigned long id)
{
    if (habits_quick() == 0) {
        amui.busy = 1;
        (void)habits_quick_ask();
        amui.busy = 0;
    }
    if (habits_quick() == 0) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    amui_react(id, habits_quick());
}

/* The message clicked twice, beside its words. */
static void amui_answer_clicked(void)
{
    tg_gui_state *s = amui.state;
    int i;

    if (amui.busy || amui.box != 0 || s->edit_to_id != 0UL || rec_on() ||
        amui.wide_does != AMUI_WIDE_NONE || !tg_gui_session_is_open()) {
        return;
    }
    for (i = 0; i < s->message_count; ++i) {
        if (s->messages[i].id == amui.answer_id && amui.answer_id != 0UL) {
            if (habits_twice()) {
                amui_react_quick(amui.answer_id);
                return;
            }
            tg_gui_frontend_reply(s, i);
            s->status[0] = '\0';
            amui_bar();
            return;
        }
    }
}

static void amui_answer_menu(void);

/* What only the keys do, with the open chat. 1 = it was one of them. */
static int amui_keys_do(int what)
{
    const tg_gui_state *s = amui.state;
    int row;

    if (what < AMUI_EDIT_FIRST || what > AMUI_EDIT_LATER) {
        return 0;
    }
    if (what == AMUI_EDIT_FIRST || what == AMUI_EDIT_END) {
        row = what == AMUI_EDIT_FIRST ? 0 : s->chat_count - 1;
        if (row > 0 && s->chats[row].index == TG_GUI_ARCHIVE_MORE_INDEX) {
            --row;
        }
        amui_step_to(row);
        return 1;
    }
    if (amui.busy || !tg_gui_session_is_open() ||
        tg_gui_session_current_peer_index() == 0UL) {
        return 1;
    }
    if (what == AMUI_EDIT_WAITING) {
        amui_later_list();
        return 1;
    }
    if (what == AMUI_EDIT_QUIET || what == AMUI_EDIT_LATER) {
        if (!rec_on() && s->edit_to_id == 0UL &&
            (amui.box != 0 || s->input[0] != '\0' || carry_here(s))) {
            amui_how_do(what == AMUI_EDIT_QUIET ? AMUI_HOW_QUIET
                                                : AMUI_HOW_LATER);
        }
        return 1;
    }
    row = s->selected_chat;
    if (row < 0 || row >= s->chat_count || s->in_search || s->in_filter ||
        tg_gui_topics_listed(s) ||
        s->chats[row].index != tg_gui_session_current_peer_index() ||
        (what == AMUI_EDIT_READ && s->chats[row].unread == 0 &&
         !s->chats[row].unread_mark)) {
        return 1; /* it is not in the list there is, or it is read */
    }
    amui.row = s->chats[row];
    amui_row_do(what == AMUI_EDIT_READ ? AMUI_CHAT_READ : AMUI_CHAT_ARCHIVE);
    return 1;
}

static void amui_edit_do(int what)
{
    tg_gui_state *s = amui.state;
    int back = 1; /* the field has the keyboard again after its menu */

    if (amui.emoji_on && amui.tray.finding && amui.box == 0 &&
        (what == AMUI_EDIT_PASTE || what == AMUI_EDIT_CUT ||
         what == AMUI_EDIT_ALL || what == AMUI_EDIT_UNDO ||
         what == AMUI_EDIT_REDO)) { /* the keys are the panel's */
        if (what == AMUI_EDIT_PASTE) {
            amui_tray_paste();
        }
        return;
    }
    if (amui_keys_do(what)) {
        return;
    }
    if (what >= AMUI_EDIT_STYLE) {
        compose_wrap(&amui.undo, s, amui_styles[what - AMUI_EDIT_STYLE].mark,
                     amui_styles[what - AMUI_EDIT_STYLE].end);
        if (what == AMUI_EDIT_STYLE + 6) { /* on to the address */
            s->input_caret += 10;
            s->in_sel_active = 0;
        }
        amui.typed = 1;
    }
    switch (what) {
    case AMUI_EDIT_ASIDE:
        amui_aside();
        break;
    case AMUI_EDIT_ANSWERS:
        amui_answer_menu();
        return;
    case AMUI_EDIT_QUOTE:
        compose_quote(&amui.undo, s);
        amui.typed = 1;
        break;
    case AMUI_EDIT_PLAIN:
        amui.typed |= compose_plain(&amui.undo, s);
        break;
    case AMUI_EDIT_ANSWER:
        amui_answer_clicked();
        break;
    case AMUI_EDIT_OLDER:
    case AMUI_EDIT_NEWER:
        amui_answer_step(what == AMUI_EDIT_OLDER ? -1 : 1);
        break;
    case AMUI_EDIT_LOCK:
        if (!tg_gui_passcode_is_set()) {
            amui_toast(TG_STR(MSG_ST_K_NO_CODE));
        } else if (!amui.busy && !rec_on()) {
            amui_popup_close();
            amui_lock_page(TG_STR(MSG_W_UNLOCK_INFO), 0);
            return;
        }
        break;
    case AMUI_EDIT_HOW:
        amui_set_open(KEYS_PAGE);
        return;

    case AMUI_EDIT_UNDO:
        amui.typed |= compose_undo(&amui.undo, s);
        break;
    case AMUI_EDIT_REDO:
        amui.typed |= compose_redo(&amui.undo, s);
        break;
    case AMUI_EDIT_CUT:
    case AMUI_EDIT_COPY:
        if (what == AMUI_EDIT_COPY && amui.box == 0 && !s->in_sel_active &&
            s->pick_mode) {
            amui_picks_copy();
        } else if (what == AMUI_EDIT_COPY && amui.box == 0 &&
                   !s->in_sel_active &&
                   dv_chat_selected(&amui.history, s, amui_clip,
                             sizeof(amui_clip)) > 0UL) {
            amui_toast(tg_gui_clip_write_text(amui_clip)
                           ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                           : TG_STR(MSG_ST_COPY_FAILED));
        } else if (compose_copy(s, amui_clip, sizeof(amui_clip)) > 0UL) {
            if (!tg_gui_clip_write_text(amui_clip)) {
                amui_toast(TG_STR(MSG_ST_COPY_FAILED));
            } else if (what == AMUI_EDIT_CUT) {
                amui.typed |= compose_erase(&amui.undo, s, 1, 0);
            }
        }
        break;
    case AMUI_EDIT_PASTE:
        amui_paste();
        break;
    case AMUI_EDIT_ALL:
        compose_select_all(s);
        break;
    case AMUI_EDIT_LAST:
        if (!amui.busy && tg_gui_session_is_open()) {
            amui_edit_last();
        }
        return;
    case AMUI_EDIT_MENU:
        back = 0;
        amui_edit_menu();
        break;
    default:
        break;
    }
    if (back) {
        amui_composed();
        if (amui.box == 0) {
            amui_activate(amui.input);
        }
    }
}

/* ---- The panel of the emoji, the stickers and the GIFs ---- */

/* The packs of custom emoji in the strip, by name until one has been looked
   at. */
static void amui_tray_packs(void)
{
    dv_tray *t = &amui.tray;
    static char utf8[TG_GUI_NAME_MAX * 2];
    int k;

    k = tg_gui_session_emoji_packs(stdout);
    k = k > DV_TRAY_SETS ? DV_TRAY_SETS : k < 0 ? 0 : k;
    if (k == t->packs) {
        return;
    }
    t->packs = k;
    t->pack = 0;
    t->pack_first = 0;
    memset(t->pack_icon, 0, sizeof(t->pack_icon));
    for (k = 1; k <= t->packs; ++k) {
        tg_gui_session_emoji_pack_title(k - 1, utf8, sizeof(utf8));
        tg_gui_sticker_set_label(amui.state, 0, utf8);
        memcpy(t->pack_icon[k].label, amui.state->sticker_label[0], 2U);
    }
}

/* The still that stands for a set in the strip, 1 = there is one now. */
static int amui_tray_icon(int set, int ask)
{
    dv_tray_cell *cell = &amui.tray.icon[set];
    unsigned long wide = 0UL;
    unsigned long high = 0UL;
    int rc = tg_gui_session_sticker_set_icon(set, ask, &cell->id_hi,
                                             &cell->id_lo, &wide, &high,
                                             stdout);

    cell->w = rc == 1 ? (int)wide : rc;
    cell->h = rc == 1 ? (int)high : 0;
    return rc == 1;
}

/* The sets in the strip, by name until they have a still. */
static void amui_tray_sets(void)
{
    dv_tray *t = &amui.tray;
    static char utf8[TG_GUI_NAME_MAX * 2];
    int k;

    k = tg_gui_session_sticker_sets(stdout);
    k = k > DV_TRAY_SETS ? DV_TRAY_SETS : k < 0 ? 0 : k;
    t->set = t->set == TG_GUI_STICKER_TAB_SEEN || t->set <= k ? t->set : 0;
    if (k == t->sets) {
        return;
    }
    t->sets = k;
    memset(t->icon, 0, sizeof(t->icon));
    for (k = 1; k <= t->sets; ++k) {
        tg_gui_session_sticker_set_title(k - 1, utf8, sizeof(utf8));
        tg_gui_sticker_set_label(amui.state, 0, utf8);
        memcpy(t->icon[k].label, amui.state->sticker_label[0], 2U);
        (void)amui_tray_icon(k, 0);
    }
}

/* The cells from what the session's page holds of n stickers, after the
   first `from`. */
static void amui_tray_cells(int from, int n, int inked)
{
    dv_tray *t = &amui.tray;
    static char utf8[TG_GUI_NAME_MAX * 2];
    int k;

    amui.tray_from = from;
    n = n > DV_TRAY_CELLS - from ? DV_TRAY_CELLS - from : n;
    /* what is asked for last comes first: the top of the page */
    for (k = n - 1; k >= 0; --k) {
        dv_tray_cell *cell = &t->cell[from + k];
        unsigned long wide = 0UL;
        unsigned long high = 0UL;

        memset(cell, 0, sizeof(*cell));
        tg_gui_session_sticker_alt(k, utf8, sizeof(utf8));
        tg_gui_sticker_set_label(amui.state, 0, utf8);
        tg_gui_window_copy(cell->label, sizeof(cell->label),
                           amui.state->sticker_label[0]);
        if (tg_gui_session_sticker_still(k, &cell->id_hi, &cell->id_lo,
                                         &wide, &high)) {
            cell->w = (int)wide;
            cell->h = (int)high;
            cell->inked = inked && tg_gui_session_page_inked(k);
        }
        cell->gif = tg_gui_session_sticker_gif(k, &cell->id_hi,
                                               &cell->id_lo);
    }
    t->cells = from + (n > 0 ? n : 0);
}

/* A set (0 = the ones used last), a pack (TG_GUI_STICKER_TAB_PACK and it), or
   the saved GIFs. */
static void amui_tray_load(int set)
{
    dv_tray *t = &amui.tray;
    static char utf8[TG_GUI_NAME_MAX * 2];
    int gifs = set == TG_GUI_STICKER_TAB_GIFS;
    int pack = set >= TG_GUI_STICKER_TAB_PACK &&
               set != TG_GUI_STICKER_TAB_SEEN;
    int icons = set == TG_GUI_STICKER_TAB_ICONS;
    int x;
    int y;
    int w;
    int h;
    int n;

    t->find[0] = '\0';
    t->rows = 0;
    amui.tray_beats = 0;
    amui.tray_bots = 0;
    t->cells = 0;
    t->scroll = 0;
    t->over = -1;
    t->add = 0;
    t->title[0] = '\0';
    tg_gui_window_copy(t->say, sizeof(t->say),
                       gifs   ? TG_STR(MSG_ST_READING_GIFS)
                       : pack ? "..."
                              : TG_STR(MSG_ST_READING_STICKERS));
    if (icons) {
        t->pack = -1;
    } else if (pack) {
        t->pack = set - TG_GUI_STICKER_TAB_PACK + 1;
        tg_gui_session_emoji_pack_title(t->pack - 1, utf8, sizeof(utf8));
        tg_gui_driver_text_from_utf8(t->title, sizeof(t->title), utf8);
    }
    amui_redraw(amui.chat);
    amui.busy = 1;
    if (!gifs && !pack) {
        amui_tray_sets();
        set = set > t->sets && set != TG_GUI_STICKER_TAB_SEEN ? 0 : set;
        t->set = set;
        if (set == TG_GUI_STICKER_TAB_SEEN) {
            ; /* its name comes with it */
        } else if (set == 0) {
            tg_gui_window_copy(t->title, sizeof(t->title),
                               TG_STR(MSG_G_STICKERS_RECENT));
        } else {
            tg_gui_session_sticker_set_title(set - 1, utf8, sizeof(utf8));
            tg_gui_driver_text_from_utf8(t->title, sizeof(t->title), utf8);
        }
    }
    n = tg_gui_session_sticker_page(set, 0, stdout);
    amui.busy = 0;
    if (set == TG_GUI_STICKER_TAB_SEEN && n > 0) {
        tg_gui_session_sticker_seen_title(utf8, sizeof(utf8));
        tg_gui_driver_text_from_utf8(t->title, sizeof(t->title), utf8);
        t->add = TG_STR(MSG_X_SET_ADD);
    }
    tg_gui_window_copy(t->say, sizeof(t->say),
                       n > 0      ? ""
                       : n == -2  ? TG_STR(MSG_ST_LIST_TOO_BIG)
                       : n < 0    ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                       : gifs     ? TG_STR(MSG_T_NO_GIFS)
                       : set == 0 ? TG_STR(MSG_ST_NO_STICKERS)
                                  : TG_STR(MSG_G_STICKERS_NONE));
    amui_tray_cells(0, n, pack || (set == TG_GUI_STICKER_TAB_SEEN &&
                                   amui.seen_emoji));
    if (dv_tray_box(_mwidth(amui.chat), _mheight(amui.chat), &x, &y, &w,
                    &h)) {
        dv_tray_strip_show(t, w);
    }
    if (pack && !icons && t->cells > 0 && t->cell[0].w > 0) {
        t->pack_icon[t->pack] = t->cell[0];
    } else if (!gifs && !pack && set > 0 && set <= t->sets && t->cells > 0 &&
               t->cell[0].w > 0) {
        t->icon[set] = t->cell[0];
    }
    amui_redraw(amui.chat);
}

/* ---- What a bot found for the text of the composer ---- */

/* The stickers for the emoji in the composer. None is chosen: ENTER sends
   the emoji. */
static void amui_finds_smile(void)
{
    dv_finds *f = &amui.finds;
    int n;
    int k;

    amui.busy = 1;
    n = tg_gui_session_stickers_for(amui.finds_for, stdout);
    amui.busy = 0;
    n = n > DV_FINDS_MAX ? DV_FINDS_MAX : n;
    f->button[0] = '\0';
    f->gallery = 1;
    f->count = 0;
    f->top = 0;
    f->on = -1;
    amui.finds_keys = 0;
    for (k = n - 1; k >= 0; --k) {
        dv_find *one = &f->one[k];
        unsigned long wide = 0UL;
        unsigned long high = 0UL;

        memset(one, 0, sizeof(*one));
        one->sticker = 1;
        if (tg_gui_session_sticker_still(k, &one->still.id_hi,
                                         &one->still.id_lo, &wide, &high)) {
            one->still.w = (int)wide;
            one->still.h = (int)high;
        }
        strcpy(one->still.label, amui.finds_for);
    }
    f->count = n > 0 ? n : 0;
    amui_redraw(amui.chat);
}

/* The answer of a request, the first or a later one. */
static void amui_finds_run(int more)
{
    dv_finds *f = &amui.finds;
    char name[40];
    int len = amui_finds_name(amui.finds_for);
    int had = more ? f->count : 0;
    int n;
    int k;

    sprintf(name, "%.*s", len, amui.finds_for + 1);
    amui.busy = 1;
    n = tg_gui_session_inline_run(name, amui.finds_for + len + 2, more,
                                  stdout);
    amui.busy = 0;
    if (amui.finds_say[0] == '\0' &&
        tg_gui_session_inline_say(name, amui.finds_say,
                                  sizeof(amui.finds_say)) == 1 &&
        amui.finds_say[0] != '\0') {
        amui_redraw(amui.input);
    }
    if (n == TG_GUI_INLINE_AGAIN) {
        amui.finds_beats = 1;
        amui.finds_more = more;
        return;
    }
    if (n < 0) { /* no such bot, or no answer: a text like others */
        amui_finds_off(0);
        return;
    }
    n = n > DV_FINDS_MAX ? DV_FINDS_MAX : n;
    /* what is asked for last comes first: the top of the list */
    for (k = n - 1; k >= had; --k) {
        dv_find *one = &f->one[k];
        unsigned long wide = 0UL;
        unsigned long high = 0UL;

        memset(one, 0, sizeof(*one));
        one->sticker = tg_gui_session_inline_still(
                           k, &one->still.id_hi, &one->still.id_lo, &wide,
                           &high) == 2;
        one->still.w = (int)wide;
        one->still.h = (int)high;
        one->still.gif = tg_gui_session_inline_gif(k, &one->still.id_hi,
                                                   &one->still.id_lo);
        tg_gui_session_inline_text(k, one->title, sizeof(one->title),
                                   one->line, sizeof(one->line));
    }
    if (!more) {
        f->top = 0;
        f->on = n > 0 ? 0 : -1;
        f->gallery = tg_gui_session_inline_gallery();
        (void)tg_gui_session_inline_button(f->button, sizeof(f->button));
    }
    f->count = n;
    amui_redraw(amui.chat);
}

/* A turn of the beat's. While the panel is open it waits: what is found has
   one place in the session. */
static void amui_finds_seek(void)
{
    if (amui.finds_for[0] == '\0' || amui.emoji_on ||
        !tg_gui_session_is_open()) {
        return;
    }
    if (amui.finds_beats > 0) {
        if (--amui.finds_beats == 0 && amui.finds_smile) {
            amui_finds_smile();
        } else if (amui.finds_beats == 0) {
            amui_finds_run(amui.finds_more);
        }
    } else if (!amui.finds_smile && amui.finds.count > 0 &&
               tg_gui_session_inline_more() &&
               dv_finds_ends(&amui.finds, _mwidth(amui.chat),
                             amui_view_height(amui.chat))) {
        amui_finds_run(1);
    }
}

/* What is about to be sent answers what the bar says, and (_sent) that is
   done. */
static void amui_answers(void)
{
    amui.busy = 1;
    tg_gui_session_media_reply(amui.state->reply_to_id);
}

static void amui_answered(int sent)
{
    tg_gui_session_media_reply(0UL);
    amui.busy = 0;
    if (sent && amui.state->reply_to_id != 0UL) {
        tg_gui_frontend_compose_cancel(amui.state);
        amui_bar();
    }
}

/* The one chosen goes to the chat; the bot's button opens the bot, with
   what it is to be told in the composer. */
static void amui_finds_do(int k)
{
    tg_gui_state *s = amui.state;
    char why[AMUI_WHY];
    int rc;

    if (amui.busy || amui.emoji_on || !tg_gui_session_is_open()) {
        return;
    }
    if (k == DV_FINDS_BUTTON && amui.finds.button[0] != '\0') {
        char start[72];
        char url[72];
        unsigned long id = 0UL;

        sprintf(start, "%.64s",
                tg_gui_session_inline_button(url, sizeof(url)));
        sprintf(url, "https://t.me/%.*s", amui_finds_name(amui.finds_for),
                amui.finds_for + 1);
        s->input[0] = '\0'; /* what was looked for is no draft */
        amui_input_new();
        s->status[0] = '\0';
        amui.busy = 1;
        rc = tg_gui_open_link(s, url, &id, &amui_act_ui);
        amui.busy = 0;
        amui_went(rc, id);
        if (rc) {
            sprintf(s->input, "/start%s%s", start[0] != '\0' ? " " : "",
                    start);
            amui_input_new();
            amui_activate(amui.input);
        }
        return;
    }
    if (k < 0 || k >= amui.finds.count) {
        return;
    }
    if (s->forum_open && s->topic_open == 0UL) {
        amui_toast(TG_STR(MSG_ST_CHOOSE_A_TOPIC_IN_THE));
        return;
    }
    why[0] = '\0';
    amui.busy = 1;
    if (amui.finds_smile) {
        amui_answers();
        rc = tg_gui_session_sticker_send(k, why, sizeof(why), stdout);
        amui_answered(0);
    } else {
        rc = tg_gui_session_inline_send(k, 0, s->reply_to_id, why,
                                        sizeof(why), stdout);
    }
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    tg_gui_frontend_compose_cancel(s);
    s->input[0] = '\0';
    amui_bar();
    amui_input_new();
    amui_bottom();
    amui_changed();
    amui_activate(amui.input);
}

/* ---- What the panel's field looks for ---- */

/* One more set in the rows. */
static dv_tray_row *amui_tray_row(const char *utf8, unsigned long count,
                                  int set)
{
    dv_tray_row *r = &amui.tray.row[amui.tray.rows++];

    memset(r, 0, sizeof(*r));
    r->set = set;
    tg_gui_driver_text_from_utf8(r->title, sizeof(r->title), utf8);
    if (count > 0UL) {
        tg_locale_format(r->line, sizeof(r->line), TG_STR(MSG_G_STICKERS_LU),
                         count);
    }
    return r;
}

/* The account's sets with the words in their names: as they are typed. */
static void amui_tray_mine(void)
{
    dv_tray *t = &amui.tray;
    static char utf8[TG_GUI_NAME_MAX * 2];
    static char name[TG_GUI_NAME_MAX * 2];
    int k;

    t->rows = 0;
    for (k = 1; k <= t->sets && t->rows < DV_TRAY_ROWS / 3; ++k) {
        tg_gui_session_sticker_set_title(k - 1, utf8, sizeof(utf8));
        tg_gui_driver_text_from_utf8(name, sizeof(name), utf8);
        if (amui_name_has(name, t->find)) {
            (void)amui_tray_row(utf8, tg_gui_session_sticker_set_count(k - 1),
                                k);
        }
    }
}

/* Nothing yet, or nothing at all. */
static void amui_tray_says(const char *text)
{
    dv_tray *t = &amui.tray;

    tg_gui_window_copy(t->say, sizeof(t->say),
                       t->cells > 0 || t->rows > 0 ? "" : text);
    amui_redraw(amui.chat);
}

/* The next beat goes on with what is looked for. */
static void amui_tray_then(int step)
{
    amui.tray_beats = 1;
    amui.tray_more = step;
}

/* The emoji the field is about: the one in it, else those its words are of.
   -1 = the words have been asked for, to be called again. */
static int amui_tray_emoji_of(unsigned long *index, int most)
{
    const char *find = amui.tray.find;
    unsigned long n = (unsigned long)strlen(find);
    unsigned long at;
    int asked;

    for (at = 0UL; at < n; ++at) {
        if (tg_gui_emoji_pair_at(find, n, at, index)) {
            *index = tg_gui_more_plain(*index);
            if (*index < TG_GUI_CYR_BASE ||
                (*index >= TG_GUI_MORE_BASE && *index < TG_GUI_OWN_BASE)) {
                return 1;
            }
            ++at; /* a letter, or a custom one */
        }
    }
    amui.busy = 1;
    asked = tg_gui_session_emoji_words(TG_STR_U8(MSG_S_LANGUAGE_CODE),
                                       stdout);
    amui.busy = 0;
    return asked ? -1 : tg_gui_session_emoji_find(find, index, most);
}

/* The emoji first, then for an account with Premium the custom ones for the
   first of them: which they are, and a turn later what they look like. */
static void amui_tray_emoji(int step)
{
    static unsigned long index[DV_TRAY_CELLS / 2];
    dv_tray *t = &amui.tray;
    int n;
    int k;

    if (step == 0) {
        amui_tray_says(TG_STR(MSG_ST_SEARCHING_TELEGRAM));
        n = amui_tray_emoji_of(index, DV_TRAY_CELLS / 2);
        if (n < 0) {
            amui_tray_then(0);
            return;
        }
        for (k = 0; k < n; ++k) {
            memset(&t->cell[k], 0, sizeof(t->cell[k]));
            (void)tg_gui_emoji_encode(index[k], t->cell[k].label);
        }
        t->cells = n;
        amui.tray_from = n;
        amui_tray_says(TG_STR(MSG_S_POLL_NO_RESULTS));
        if (n > 0 && tg_gui_session_premium()) {
            amui_tray_then(1);
        }
        return;
    }
    amui.busy = 1;
    n = tg_gui_session_own_find(step == 1 ? t->cell[0].label : 0, stdout);
    amui.busy = 0;
    if (n == TG_GUI_INLINE_AGAIN) {
        amui_tray_then(2);
    } else if (n > 0) {
        amui_tray_cells(amui.tray_from, n, 1);
        amui_redraw(amui.chat);
    }
}

/* First the stickers for the emoji typed, a turn later the sets Telegram
   finds. */
static void amui_tray_stickers(int step)
{
    dv_tray *t = &amui.tray;
    static char utf8[TG_GUI_NAME_MAX * 2];
    unsigned long index;
    char pair[3];
    int n;
    int k;

    amui_tray_says(TG_STR(MSG_ST_SEARCHING_TELEGRAM));
    n = step == 0 ? amui_tray_emoji_of(&index, 1) : 0;
    if (n < 0) {
        amui_tray_then(0);
        return;
    }
    if (n > 0) {
        (void)tg_gui_emoji_encode(index, pair);
        pair[2] = '\0';
        amui.busy = 1;
        n = tg_gui_session_stickers_for(pair, stdout);
        amui.busy = 0;
        amui_tray_cells(0, n, 0);
        amui_tray_says(TG_STR(MSG_ST_SEARCHING_TELEGRAM));
        amui_tray_then(1);
        return;
    }
    amui.busy = 1;
    n = tg_gui_session_sets_find(t->find, stdout);
    amui.busy = 0;
    for (k = 0; k < n && t->rows < DV_TRAY_ROWS; ++k) {
        dv_tray_cell icon;
        dv_tray_row *r;
        unsigned long count;
        unsigned long wide;
        unsigned long high;
        int set;
        int i;

        memset(&icon, 0, sizeof(icon));
        set = tg_gui_session_found_set(k, utf8, sizeof(utf8), &count,
                                       &icon.id_hi, &icon.id_lo, &wide,
                                       &high);
        set = set > t->sets ? 0 : set;
        for (i = 0; set > 0 && i < t->rows && t->row[i].set != set; ++i) {
            ;
        }
        if (set > 0 && i < t->rows) {
            continue; /* among the account's own */
        }
        r = amui_tray_row(utf8, count, set);
        r->found = k;
        icon.w = (int)wide;
        icon.h = (int)high;
        tg_gui_sticker_set_label(amui.state, 0, utf8);
        memcpy(icon.label, amui.state->sticker_label[0], 2U);
        r->icon = icon;
    }
    amui_tray_says(n < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                         : TG_STR(MSG_S_POLL_NO_RESULTS));
}

/* What the bot of the GIFs finds, one request a turn: the first ones, or
   those after the ones on show. */
static void amui_tray_gifs(int more)
{
    dv_tray *t = &amui.tray;
    int n;
    int k;

    if (!more && t->cells == 0) {
        tg_gui_window_copy(t->say, sizeof(t->say),
                           TG_STR(MSG_ST_SEARCHING_TELEGRAM));
        amui_redraw(amui.chat);
    }
    amui.busy = 1;
    n = tg_gui_session_inline_run(0, t->find, more, stdout);
    amui.busy = 0;
    if (n < 0 && n != TG_GUI_INLINE_AGAIN && !amui.tray_again) {
        amui.tray_again = 1; /* the answer got lost: once more */
        n = TG_GUI_INLINE_AGAIN;
    } else if (n != TG_GUI_INLINE_AGAIN) {
        amui.tray_again = 0;
    }
    if (n == TG_GUI_INLINE_AGAIN) {
        amui_tray_then(more);
        return;
    }
    n = n > DV_TRAY_CELLS ? DV_TRAY_CELLS : n;
    if (!more) {
        t->cells = 0;
        t->scroll = 0;
        t->over = -1;
    }
    tg_gui_window_copy(t->say, sizeof(t->say),
                       n > 0 || t->cells > 0 ? ""
                       : n == 0              ? TG_STR(MSG_S_POLL_NO_RESULTS)
                                : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    /* what is asked for last comes first: the top of the page */
    for (k = n - 1; k >= t->cells; --k) {
        dv_tray_cell *cell = &t->cell[k];
        unsigned long wide = 0UL;
        unsigned long high = 0UL;

        memset(cell, 0, sizeof(*cell));
        if (tg_gui_session_inline_still(k, &cell->id_hi, &cell->id_lo, &wide,
                                        &high)) {
            cell->w = (int)wide;
            cell->h = (int)high;
        }
        cell->gif = tg_gui_session_inline_gif(k, &cell->id_hi,
                                              &cell->id_lo);
    }
    t->cells = n > t->cells ? n : t->cells;
    amui.tray_bots = t->cells > 0;
    amui_redraw(amui.chat);
}

/* A turn of the beat's: what is typed is looked for when no key has come
   for a while, and more of it when the last ones are in view. */
static void amui_tray_seek(void)
{
    dv_tray *t = &amui.tray;
    int x;
    int y;
    int w;
    int h;

    if (!amui.emoji_on || !tg_gui_session_is_open()) {
        amui.tray_beats = 0;
        return;
    }
    if (amui.tray_beats > 0) {
        if (--amui.tray_beats > 0) {
            return;
        }
        if (t->tab == DV_TRAY_EMOJI && t->find[0] != '\0') {
            amui_tray_emoji(amui.tray_more);
        } else if (t->tab == DV_TRAY_EMOJI && t->pack > 0) {
            amui_tray_load(TG_GUI_STICKER_TAB_PACK + t->pack - 1);
        } else if (t->tab == DV_TRAY_EMOJI && t->pack < 0) {
            amui_tray_load(TG_GUI_STICKER_TAB_ICONS);
        } else if (t->tab == DV_TRAY_EMOJI) {
            ; /* all there are: nothing to read */
        } else if (t->find[0] == '\0') { /* as it was */
            amui_tray_load(t->tab == DV_TRAY_GIFS ? TG_GUI_STICKER_TAB_GIFS
                                                  : t->set);
        } else if (t->tab == DV_TRAY_GIFS) {
            amui_tray_gifs(amui.tray_more);
        } else {
            amui_tray_stickers(amui.tray_more);
        }
    } else if (amui.tray_bots && tg_gui_session_inline_more() &&
               dv_tray_box(_mwidth(amui.chat), _mheight(amui.chat), &x, &y,
                           &w, &h) &&
               dv_tray_ends(t, h)) {
        amui_tray_gifs(1);
    }
}

/* The field has something else in it. */
static void amui_tray_typed(void)
{
    dv_tray *t = &amui.tray;

    amui.tray_again = 0;
    amui.tray_more = 0;
    amui.tray_beats = t->find[0] != '\0' ? AMUI_SEARCH_BEATS : 1;
    if (!amui.tray_bots) { /* its own are not what is looked for */
        t->cells = 0;
        t->scroll = 0;
        t->say[0] = '\0';
    }
    t->rows = 0;
    if (t->tab == DV_TRAY_STICKERS && t->find[0] != '\0') {
        amui_tray_mine();
    }
    amui_redraw(amui.chat);
}

/* The clipboard's first line into the field. */
static void amui_tray_paste(void)
{
    unsigned long got = tg_gui_clip_read_text(amui_clip, sizeof(amui_clip));
    unsigned long k;

    got = compose_clean(amui_clip,
                        got < sizeof(amui_clip) ? got
                                                : sizeof(amui_clip) - 1UL);
    for (k = 0UL; k < got && amui_clip[k] != '\n' &&
                  dv_tray_type(&amui.tray, (unsigned char)amui_clip[k]);
         ++k) {
        ;
    }
    if (k > 0UL) {
        amui_tray_typed();
    }
}

static void amui_tray_send(int k)
{
    dv_tray *t = &amui.tray;
    char why[AMUI_WHY];
    int gifs = t->tab == DV_TRAY_GIFS;
    int rc;

    if (amui.state->forum_open && amui.state->topic_open == 0UL) {
        amui_toast(TG_STR(MSG_ST_CHOOSE_A_TOPIC_IN_THE));
        return;
    }
    why[0] = '\0';
    amui_answers();
    rc = amui.tray_bots
             ? tg_gui_session_inline_send(k, 1, amui.state->reply_to_id, why,
                                          sizeof(why), stdout)
             : tg_gui_session_sticker_send(k, why, sizeof(why), stdout);
    amui_answered(rc == 0);
    if (tg_gui_session_sticker_page_reread() && rc != 0) {
        amui_tray_load(gifs ? TG_GUI_STICKER_TAB_GIFS : t->set);
    }
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    amui.emoji_on = 0;
    amui_bottom();
    amui_changed();
    amui_activate(amui.input);
}

/* The first emoji of a pack in the strip in place of its name, one pack a
   call of the beat's: only while no pack is on show, as this reads over its
   page. A set's first sticker, whatever is on show. 1 = something to
   draw. */
static int amui_tray_face(void)
{
    dv_tray *t = &amui.tray;
    int x;
    int y;
    int w;
    int h;
    int k;
    long own;

    if (!amui.emoji_on || t->tab == DV_TRAY_GIFS ||
        (t->tab == DV_TRAY_EMOJI &&
         (t->pack != 0 || t->find[0] != '\0')) ||
        !dv_tray_box(_mwidth(amui.chat), _mheight(amui.chat), &x, &y, &w,
                     &h)) {
        return 0;
    }
    k = dv_tray_faceless(t, w);
    if (k == 0) {
        return 0;
    }
    if (t->tab == DV_TRAY_STICKERS) {
        if (!amui_tray_icon(k, 1) && t->icon[k].w == 0) {
            t->icon[k].w = -1; /* not to be tried again */
        }
        return 1;
    }
    own = tg_gui_session_sticker_page(TG_GUI_STICKER_TAB_PACK + k - 1, 0,
                                      stdout) > 0
              ? tg_gui_session_page_emoji(0)
              : -1L;
    t->pack_icon[k].w = own < 0L ? -1 : 0; /* -1 = not to be tried again */
    t->pack_icon[k].own = own < 0L ? 0UL : (unsigned long)own;
    return 1;
}

static void amui_emoji(int index);

/* The emoji of a pack that was clicked, into the text: one that can be sent
   only by an account with Premium, but to oneself. */
static void amui_tray_own(int k)
{
    long index;

    if (!tg_gui_session_premium() && amui.tray.pack >= 0 &&
        tg_gui_session_current_peer_index() != TG_GUI_SAVED_PEER_INDEX) {
        amui_toast(TG_STR(MSG_ST_X_EMOJI_PREMIUM));
        return;
    }
    index = tg_gui_session_page_emoji(k);
    if (index < 0L) { /* no more of them in one run: the plain one */
        const char *label = amui.tray.cell[k + amui.tray_from].label;
        unsigned long plain;

        if (!tg_gui_emoji_pair_at(label, (unsigned long)strlen(label), 0UL,
                                  &plain)) {
            return;
        }
        index = (long)plain;
    }
    amui_emoji((int)index);
}

/* A set among the account's (the one on show that was met in a chat) or no
   more: then it is on show like one of those, to be put back at once. */
static void amui_set_keep(int set, int on)
{
    dv_tray *t = &amui.tray;
    char why[AMUI_WHY];
    int rc;

    why[0] = '\0';
    amui.busy = 1;
    rc = tg_gui_session_sticker_set_keep(set, on, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    amui_toast(on ? TG_STR(MSG_ST_X_SET_ADDED) : TG_STR(MSG_ST_X_SET_GONE));
    if (on && amui.seen_emoji) { /* it goes with the emoji */
        amui.seen_emoji = 0;
        t->packs = -1;
        t->tab = DV_TRAY_EMOJI;
        amui_tray_packs();
        amui_tray_load(TG_GUI_STICKER_TAB_PACK);
        return;
    }
    t->sets = -1; /* others are in their places */
    t->first = 0;
    amui_tray_load(on ? 1 : TG_GUI_STICKER_TAB_SEEN); /* the newest first */
}

/* A set by its tab, in the panel. */
static void amui_set_tab(int set)
{
    int pack = set >= TG_GUI_STICKER_TAB_PACK &&
               set != TG_GUI_STICKER_TAB_SEEN;

    if (amui.emoji_on) {
        amui_emoji(-1);
    }
    amui.tray.tab = DV_TRAY_EMOJI;
    amui.tray.pack = 0;
    amui_emoji(-1);
    if (amui.emoji_on) {
        if (pack) {
            amui_tray_packs();
        } else {
            amui.tray.tab = DV_TRAY_STICKERS;
        }
        amui_tray_load(set);
    }
}

/* The set of a sticker. */
static void amui_set_view(unsigned long id_hi, unsigned long id_lo)
{
    int set;

    amui.busy = 1;
    amui_tray_sets();
    amui.busy = 0;
    set = tg_gui_session_sticker_set_of(id_hi, id_lo);
    if (set == 0) {
        amui_toast(TG_STR(MSG_G_STICKERS_NONE));
        return;
    }
    amui.seen_emoji = 0;
    amui_set_tab(set);
}

/* The set a link names. */
static void amui_set_named(const char *name, int emoji)
{
    int set;

    amui.busy = 1;
    amui_tray_sets();
    set = tg_gui_session_sticker_set_named(name, stdout);
    amui.busy = 0;
    if (set <= 0) {
        amui_toast(set < 0 ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                           : TG_STR(MSG_ST_M_SET_UNKNOWN));
        return;
    }
    amui.seen_emoji = emoji;
    amui_set_tab(set);
}

/* A sticker among the favourites, a GIF among those kept, or no more. */
static void amui_sticker_keep(unsigned long id_hi, unsigned long id_lo,
                              int what)
{
    int gif = what == AMUI_GIF_KEEP || what == AMUI_GIF_DROP;
    int on = what == AMUI_GIF_KEEP || what == AMUI_STICKER_KEEP;
    dv_tray *t = &amui.tray;
    char why[AMUI_WHY];
    int rc;

    why[0] = '\0';
    amui.busy = 1;
    rc = tg_gui_session_sticker_keep(id_hi, id_lo, gif, on, why, sizeof(why),
                                     stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc, why);
        return;
    }
    if (gif && on) {
        amui_toast(TG_STR(MSG_ST_X_GIF_KEPT));
    }
    if (amui.emoji_on && t->tab == DV_TRAY_GIFS && gif && !amui.tray_bots) {
        amui_tray_load(TG_GUI_STICKER_TAB_GIFS);
    } else if (amui.emoji_on && t->tab == DV_TRAY_STICKERS && t->set == 0 &&
               t->find[0] == '\0' && !gif) {
        amui_tray_load(0);
    }
}

/* The menu of what is at `at` of the panel. */
static void amui_tray_menu(int at)
{
    dv_tray *t = &amui.tray;
    int faved;

    amui_popup_close();
    if (!amui.emoji_on || amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    amui.actions.count = 0;
    amui.actions.reacts = 0;
    if (at > DV_TRAY_AT_SET && t->tab == DV_TRAY_STICKERS &&
        at - DV_TRAY_AT_SET <= t->sets) {
        amui.tray_at = at - DV_TRAY_AT_SET;
        amui_chat_item(AMUI_SET_DROP, DV_ICON_DELETE,
                       TG_STR(MSG_X_SET_DROP));
    } else if (at >= 0 && at < t->cells && t->tab != DV_TRAY_EMOJI &&
               (t->cell[at].id_hi != 0UL || t->cell[at].id_lo != 0UL)) {
        amui.tray_hi = t->cell[at].id_hi;
        amui.tray_lo = t->cell[at].id_lo;
        if (amui.tray_bots) {
            amui_chat_item(AMUI_GIF_KEEP, DV_ICON_GIF,
                           TG_STR(MSG_X_GIF_KEEP));
        } else if (t->tab == DV_TRAY_GIFS) {
            amui_chat_item(AMUI_GIF_DROP, DV_ICON_DELETE,
                           TG_STR(MSG_X_GIF_DROP));
        } else {
            amui.busy = 1; /* asked once */
            faved = tg_gui_session_sticker_faved(amui.tray_hi, amui.tray_lo,
                                                 stdout);
            amui.busy = 0;
            amui_chat_item(faved ? AMUI_STICKER_DROP : AMUI_STICKER_KEEP,
                           DV_ICON_STAR,
                           faved ? TG_STR(MSG_X_UNFAVOURITE)
                                 : TG_STR(MSG_X_FAVOURITE));
            if (t->set == 0 || t->find[0] != '\0') {
                amui_chat_item(AMUI_STICKER_SET, DV_ICON_SMILE,
                               TG_STR(MSG_X_STICKER_SET));
            }
        }
    }
    if (amui.actions.count == 0) {
        return;
    }
    amui.popup_what = AMUI_POPUP_TRAY;
    amui.popup_left = 0;
    amui_popup_show();
}

/* What was chosen there, or of a message's menu. */
static void amui_tray_chose(int what)
{
    if (what == AMUI_SET_DROP) {
        amui_set_keep(amui.tray_at, 0);
    } else if (what == AMUI_STICKER_SET) {
        amui_set_view(amui.tray_hi, amui.tray_lo);
    } else {
        amui_sticker_keep(amui.tray_hi, amui.tray_lo, what);
    }
}

/* What was clicked in it. */
static void amui_tray_do(int at)
{
    dv_tray *t = &amui.tray;

    if (at == DV_TRAY_AT_FIND || at == DV_TRAY_AT_CLEAR) {
        t->finding = 1;
        if (at == DV_TRAY_AT_CLEAR && dv_tray_type(t, -1)) {
            amui_tray_typed();
        }
        amui_redraw(amui.chat);
        amui_activate(amui.input); /* the keys come by way of it */
        return;
    }
    if (!amui.emoji_on || amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    if (at == DV_TRAY_AT_GEAR) {
        amui_later(AMUIM_Settings, t->tab == DV_TRAY_EMOJI
                                       ? PACKS_PAGE_EMOJI
                                       : PACKS_PAGE);
        amui_emoji(-1); /* the panel closes */
        return;
    }
    if (at == DV_TRAY_AT_ADD) {
        if (t->add != 0) {
            amui_set_keep(TG_GUI_STICKER_TAB_SEEN, 1);
        }
        return;
    }
    if (at >= DV_TRAY_AT_ROW) {
        int set;

        at -= DV_TRAY_AT_ROW;
        if (at >= t->rows) {
            return;
        }
        set = t->row[at].set;
        if (set == 0) {
            tg_gui_session_found_set_see(t->row[at].found);
            amui.seen_emoji = 0;
        }
        t->finding = 0;
        amui_tray_load(set > 0 ? set : TG_GUI_STICKER_TAB_SEEN);
    } else if (at >= DV_TRAY_AT_SET + DV_EMOJI_PARTS &&
               t->tab == DV_TRAY_EMOJI) {
        amui_tray_load(at - DV_TRAY_AT_SET - DV_EMOJI_PARTS +
                       TG_GUI_STICKER_TAB_PACK);
    } else if (at >= DV_TRAY_AT_SET && t->tab == DV_TRAY_EMOJI) {
        int px;
        int py;
        int pw;
        int ph;

        if (t->pack != 0 || t->find[0] != '\0') { /* back from a pack */
            t->pack = 0;
            t->find[0] = '\0';
            t->finding = 0;
            t->say[0] = '\0';
            amui_redraw(amui.chat);
        }
        /* the box is as high as the chat allows */
        if (dv_tray_box(_mwidth(amui.chat), _mheight(amui.chat), &px, &py,
                        &pw, &ph) &&
            dv_tray_scroll(t, ph, dv_emoji_panel_part_y(
                                      &t->emoji, at - DV_TRAY_AT_SET))) {
            amui_redraw(amui.chat);
        }
    } else if (at >= DV_TRAY_AT_SET) {
        amui_tray_load(at - DV_TRAY_AT_SET);
    } else if (at >= DV_TRAY_AT_TAB) {
        at -= DV_TRAY_AT_TAB;
        if (at == t->tab) {
            return;
        }
        t->tab = at;
        t->over = -1;
        t->finding = 0;
        t->find[0] = '\0';
        t->rows = 0;
        if (at == DV_TRAY_EMOJI && t->pack == 0) {
            amui_redraw(amui.chat);
        } else if (at == DV_TRAY_EMOJI) {
            amui_tray_load(TG_GUI_STICKER_TAB_PACK + t->pack - 1);
        } else {
            amui_tray_load(at == DV_TRAY_GIFS ? TG_GUI_STICKER_TAB_GIFS
                                              : t->set);
        }
    } else if (at >= 0 && at < t->cells && t->tab == DV_TRAY_EMOJI &&
               t->find[0] != '\0' && at < amui.tray_from) {
        unsigned long index;

        if (tg_gui_emoji_pair_at(t->cell[at].label, 2UL, 0UL, &index)) {
            amui_emoji((int)index);
        }
    } else if (at >= 0 && at < t->cells && t->tab == DV_TRAY_EMOJI) {
        amui_tray_own(at - amui.tray_from);
    } else if (at >= 0 && at < t->cells &&
               t->set == TG_GUI_STICKER_TAB_SEEN && amui.seen_emoji &&
               t->tab == DV_TRAY_STICKERS && t->find[0] == '\0') {
        amui_tray_own(at - amui.tray_from);
    } else if (at >= 0 && at < t->cells) {
        amui_tray_send(at);
    }
}

/* One of them, or (-1) the panel on or off. */
static void amui_emoji(int index)
{
    tg_gui_state *s = amui.state;
    int k;

    if (index >= 0 && amui.react_id != 0UL) {
        unsigned long id = amui.react_id;
        tg_reaction one;
        unsigned long hi;
        unsigned long lo;
        char utf8[40];

        memset(&one, 0, sizeof(one));
        if ((unsigned long)index >= TG_GUI_OWN_BASE &&
            tg_mtproto_own_emoji(index - (int)TG_GUI_OWN_BASE, &hi, &lo) !=
                0) {
            tg_reaction_custom_set(&one, hi, lo);
        } else if (tg_gui_more_utf8((unsigned long)index, utf8,
                                    sizeof(utf8)) > 0UL) {
            tg_reaction_set(&one, tg_reaction_parse_emoji(utf8), 1UL, 0);
        } else {
            return;
        }
        amui_emoji(-1);
        amui_react(id, &one);
        return;
    }
    if (index >= 0 && amui.icon_topic != 0UL) {
        unsigned long id = amui.icon_topic;
        unsigned long hi;
        unsigned long lo;

        if ((unsigned long)index < TG_GUI_OWN_BASE ||
            tg_mtproto_own_emoji(index - (int)TG_GUI_OWN_BASE, &hi, &lo) ==
                0) {
            amui_toast(TG_STR(MSG_ST_TOPIC_ICON_WHICH));
            return;
        }
        amui_emoji(-1);
        amui_topic_face(id, hi, lo);
        return;
    }
    if (index >= 0) {
        k = emojis_tone((unsigned long)index) == 0 &&
                    (unsigned long)index < TG_GUI_OWN_BASE
                ? emojis_chosen(emojis_place((unsigned long)index))
                : 0;
        amui.typed |= compose_emoji(
            &amui.undo, s,
            k > 0 ? emojis_toned(emojis_place((unsigned long)index), k)
                  : (unsigned long)index);
        amui_composed();
        return;
    }
    amui.emoji_on = !amui.emoji_on && s->title[0] != '\0';
    amui.react_id = 0UL;
    amui.icon_topic = 0UL;
    amui.tray.pack = amui.tray.pack < 0 ? 0 : amui.tray.pack;
    amui.tray.only = 0;
    amui.tray.add = 0;
    amui.tray.set =
        amui.tray.set == TG_GUI_STICKER_TAB_SEEN ? 0 : amui.tray.set;
    amui.tray.over = -1;
    amui.tray.emoji.over = -1;
    amui.tray.emoji.tones = 0;
    amui.tray.emoji.bare = 0;
    amui.tray.find[0] = '\0';
    amui.tray.rows = 0;
    amui.tray.finding = 0;
    amui.tray.hint = TG_STR(MSG_W_LOG_FIND);
    amui_finds_off(1); /* the two have one place in the session */
    if (!amui.emoji_on) {
        amui_finds_look();
    }
    amui.tray_beats = 0;
    amui.tray_bots = 0;
    if (amui.emoji_on) {
        amui.tray.name[DV_TRAY_EMOJI] = TG_STR(MSG_M_EMOJI);
        amui.tray.name[DV_TRAY_STICKERS] = "Stickers";
        amui.tray.name[DV_TRAY_GIFS] = TG_STR(MSG_W_KIND_GIFS);
        /* they stay in their places while the panel is open */
        amui.tray.emoji.recents = s->emoji_recent_count;
        for (k = 0; k < s->emoji_recent_count; ++k) {
            amui.recent[k] = s->emoji_recent[k];
        }
        amui.tray.emoji.recent = amui.recent;
        amui.tray.emoji.scroll = 0;
        amui.tray.emoji.title[0] = TG_STR(MSG_M_RECENT);
        amui.tray.emoji.title[1] = TG_STR(MSG_E_PEOPLE);
        amui.tray.emoji.title[2] = TG_STR(MSG_E_NATURE);
        amui.tray.emoji.title[3] = TG_STR(MSG_E_FOOD);
        amui.tray.emoji.title[4] = TG_STR(MSG_E_TRAVEL);
        amui.tray.emoji.title[5] = TG_STR(MSG_E_ACTIVITY);
        amui.tray.emoji.title[6] = TG_STR(MSG_E_OBJECTS);
        amui.tray.emoji.title[7] = TG_STR(MSG_E_SYMBOLS);
    }
    amui_redraw(amui.chat);
    if (amui.emoji_on) {
        amui.busy = 1;
        amui_tray_packs();
        amui.busy = 0;
        amui_redraw(amui.chat);
    }
    if (amui.emoji_on && amui.tray.tab == DV_TRAY_EMOJI &&
        amui.tray.pack > 0) { /* its page may have been read over */
        amui_tray_load(TG_GUI_STICKER_TAB_PACK + amui.tray.pack - 1);
    } else if (amui.emoji_on && amui.tray.tab == DV_TRAY_STICKERS) {
        amui_tray_load(amui.tray.set); /* one may have been used since */
    } else if (amui.emoji_on && amui.tray.tab == DV_TRAY_GIFS) {
        amui_tray_load(TG_GUI_STICKER_TAB_GIFS);
    }
    amui_activate(amui.input);
}

/* ---- Files to send ---- */

/* 1 = a file can go to the open chat now; else why not, over the chat. */
static int amui_can_attach(void)
{
    const tg_gui_state *s = amui.state;

    if (amui.busy || amui.box != 0 || amui.dates != 0 ||
        amui.form.box != 0 ||
        s->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open()) {
        return 0;
    }
    if (s->title[0] == '\0') {
        amui_toast(TG_STR(MSG_ST_OPEN_A_CHAT_FIRST_THEN_2));
        return 0;
    }
    if (s->forum_open && s->topic_open == 0UL) {
        amui_toast(TG_STR(MSG_ST_CHOOSE_A_TOPIC_IN_THE));
        return 0;
    }
    if (amui_moving()) {
        amui_toast(TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
        return 0;
    }
    return 1;
}

/* One more path for the box; 0 = no more fit. An empty one is skipped. */
static int amui_attach_add(const char *drawer, const char *name)
{
    char line[TG_GUI_STATUS_MAX];

    if (name == 0 || name[0] == '\0') {
        return 1;
    }
    if (tg_gui_sendq.count >= TG_GUI_SENDQ_MAX) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_PICK_AT_MOST_D_FILES),
                         TG_GUI_SENDQ_MAX);
        amui_toast(line);
        return 0;
    }
    if (tg_gui_frontend_join_path(tg_gui_sendq.path[tg_gui_sendq.count],
                                  TG_GUI_SENDQ_PATH, drawer, name)) {
        ++tg_gui_sendq.count;
    }
    return 1;
}

static void amui_box_show(void);
static void amui_crop_close(void);

static void amui_attach(void)
{
    static char drawer[TG_GUI_SENDQ_PATH] = "";
    struct FileRequester *req;
    struct Window *window = 0;
    int swap = amui_swap() != 0;
    LONG k;

    if (!amui_can_attach()) {
        return;
    }
    GetAttr(MUIA_Window_Window, amui.window, (ULONG *)&window);
    req = (struct FileRequester *)MUI_AllocAslRequestTags(
        ASL_FileRequest, ASLFR_Window, (ULONG)window, ASLFR_TitleText,
        (ULONG)(swap ? TG_STR(MSG_W_REPLACE_FILE)
                     : TG_STR(MSG_W_SEND_FILE_TO_THIS_CHAT)),
        ASLFR_InitialDrawer, (ULONG)drawer, ASLFR_DoMultiSelect, !swap,
        TAG_DONE);
    if (req == 0) {
        return;
    }
    tg_gui_sendq.count = 0;
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    if (MUI_AslRequestTags(req, TAG_DONE)) {
        tg_gui_window_copy(drawer, sizeof(drawer),
                           (const char *)req->fr_Drawer);
        if (req->fr_NumArgs > 0L && req->fr_ArgList != 0) {
            for (k = 0L; k < req->fr_NumArgs; ++k) {
                if (!amui_attach_add(
                        drawer, (const char *)req->fr_ArgList[k].wa_Name)) {
                    tg_gui_sendq.count = 0; /* too many: none of them */
                    break;
                }
            }
        } else {
            (void)amui_attach_add(drawer, (const char *)req->fr_File);
        }
    }
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    MUI_FreeAslRequest(req);
    amui_box_show();
}

/* Icons let go on the window. Their paths are taken now: the message goes
   back to the Workbench as soon as this returns. */
static void amui_drop(const struct AppMessage *msg)
{
    static char drawer[TG_GUI_SENDQ_PATH];
    LONG k;

    if (msg == 0 || !amui_can_attach()) {
        return;
    }
    tg_gui_sendq.count = 0;
    for (k = 0L; k < msg->am_NumArgs; ++k) {
        const struct WBArg *arg = &msg->am_ArgList[k];

        if (arg->wa_Lock == 0 || arg->wa_Name == 0 ||
            arg->wa_Name[0] == '\0') {
            continue; /* a drawer, or a device */
        }
        if (NameFromLock(arg->wa_Lock, (STRPTR)drawer, sizeof(drawer)) &&
            !amui_attach_add(drawer, (const char *)arg->wa_Name)) {
            tg_gui_sendq.count = 0;
            break;
        }
    }
    if (tg_gui_sendq.count > 0) {
        amui_later(AMUIM_Box, 0);
    }
}

/* The clipboard's picture as a photo to send. */
static void amui_paste_picture(void)
{
    static const char path[] = "data/tg-pasted.jpg";
    unsigned char *rgb = 0;
    int w = 0;
    int h = 0;
    int rc;

    if (!amui_can_attach()) {
        return;
    }
    amui.busy = 1;
    rc = tg_image_dt_clip_rgb(TG_IMAGE_DT_PICTURE_EDGE_MAX, &rgb, &w, &h);
    if (rc == 0) {
        rc = rgb == 0 ? TG_IMAGE_DT_FAILED
             : tg_jpeg_write_file(path, rgb, w, h, 90) != 0
                 ? TG_IMAGE_DT_NO_MEMORY
                 : 0;
    }
    free(rgb);
    amui.busy = 0;
    if (rc != 0) {
        amui_toast(rc == TG_IMAGE_DT_NO_MEMORY
                       ? TG_STR(MSG_ST_NOT_ENOUGH_MEMORY)
                       : TG_STR(MSG_ST_NO_DATATYPE_READS_IT));
        return;
    }
    tg_gui_sendq.count = 0;
    (void)amui_attach_add("", path);
    amui_box_show();
}

static void amui_box_close(void)
{
    Object *box = amui.box;

    if (box == 0) {
        return;
    }
    amui_popup_close();
    amui_crop_close();
    amui.box = 0;
    amui.swapping = DV_SWAP_NOT;
    amui.caption.obj = 0;
    SetAttrs(box, MUIA_Window_Open, FALSE, TAG_DONE);
    DoMethod(amui.app, OM_REMMEMBER, (ULONG)box);
    MUI_DisposeObject(box);
    free(amui.preview);
    amui.preview = 0;
    SetAttrs(amui.window, MUIA_Window_Sleep, FALSE, MUIA_Window_Activate,
             TRUE, TAG_DONE);
    amui_composed();
    amui_activate(amui.input);
}

/* What the box says and shows, with the switch as it is. */
/* A photo or a video by itself may go away once it was seen, in a chat with
   a person. */
static int amui_timer_may(void)
{
    const tg_gui_chat *row = tg_gui_open_chat_row(amui.state);

    return amui.swapping == DV_SWAP_NOT && tg_gui_sendq.count == 1 &&
           tg_gui_session_chat_kind(tg_gui_session_current_peer_index()) ==
               0 &&
           !tg_gui_open_chat_is_self(amui.state) &&
           (row == 0 || !row->is_bot) &&
           ((amui.send.compress != 0 && amui.send.on) ||
            tg_gui_session_upload_is_video(tg_gui_sendq.path[0]));
}

static const unsigned long amui_timer_times[] = {TG_MTPROTO_SEEN_ONCE, 3UL,
                                                 10UL, 30UL, 0UL};

static const char *amui_timer_name(unsigned long seconds)
{
    static char shown[48];
    char time[40];

    if (seconds == TG_MTPROTO_SEEN_ONCE || seconds == 0UL) {
        return seconds == 0UL ? TG_STR(MSG_M_TIMER_NO) : TG_STR(MSG_M_ONCE);
    }
    tg_mtproto_period_text(time, sizeof(time), seconds);
    tg_gui_driver_text_from_utf8(shown, sizeof(shown), time);
    return shown;
}

static void amui_box_fill(void)
{
    static char timer[80];
    static char title[64];
    dv_send *b = &amui.send;
    int many = tg_gui_sendq.count > 1;
    int photos = b->compress != 0 && b->on;

    column_plain(title, sizeof(title),
                 amui.swapping != DV_SWAP_NOT
                     ? TG_STR(MSG_W_REPLACE_FILE)
                 : photos ? (many ? TG_STR(MSG_W_SEND_PHOTOS)
                                  : TG_STR(MSG_W_SEND_PHOTO))
                          : (many ? TG_STR(MSG_M_SEND_FILES)
                                  : TG_STR(MSG_MENU_SENDFILE)));
    b->title = title;
    b->rgb = photos ? amui.preview : 0;
    b->group = many ? TG_STR(MSG_M_GROUP_FILES) : 0;
    b->cover = photos && amui.swapping == DV_SWAP_NOT
                   ? TG_STR(MSG_M_SPOILER_PHOTOS)
                   : 0;
    b->over = photos ? TG_STR(MSG_M_CAPTION_OVER) : 0;
    b->timer = 0;
    if (amui_timer_may()) {
        tg_locale_format(timer, sizeof(timer), TG_STR(MSG_M_TIMER_S),
                         amui_timer_name(amui.send_ttl));
        b->timer = timer;
    } else {
        amui.send_ttl = 0UL;
    }
    b->timer_on = amui.send_ttl != 0UL;
    b->remove = many;
    b->w = amui.preview_w;
    b->h = amui.preview_h;
}

static int amui_in_album(const tg_gui_message *m)
{
    return m->album_hi != 0UL || m->album_lo != 0UL;
}

/* The one picture in the box, as small as it is shown there. */
static void amui_box_look(void)
{
    free(amui.preview);
    amui.preview = dv_picture_file(
        tg_gui_sendq.path[0], DV_SEND_W - 2 * DV_SEND_PAD, DV_SEND_PREVIEW_H,
        &amui.preview_w, &amui.preview_h);
}

/* The names in the box, and the photos' picture when all of them are;
   `old` is the message whose file is changed. */
static void amui_box_files(const tg_gui_message *old)
{
    dv_send *b = &amui.send;
    int k;

    for (k = 0; k < tg_gui_sendq.count; ++k) {
        amui.files[k].name = tg_gui_frontend_bare_name(tg_gui_sendq.path[k]);
        amui.files[k].bytes =
            tg_gui_frontend_file_bytes(tg_gui_sendq.path[k]);
    }
    b->file = amui.files;
    b->count = tg_gui_sendq.count;
    free(amui.preview);
    amui.preview = 0;
    /* an album is of photos and videos or of files: it stays so */
    if (tg_gui_frontend_sendq_all_photos() &&
        !(old != 0 && amui.swapping == DV_SWAP_FILE && amui_in_album(old))) {
        b->compress = TG_STR(MSG_M_COMPRESS);
        if (tg_gui_sendq.count == 1) {
            amui_box_look();
            b->edits = 1;
        } else {
            const char *path[TG_GUI_SENDQ_MAX];

            for (k = 0; k < tg_gui_sendq.count; ++k) {
                path[k] = tg_gui_sendq.path[k];
            }
            amui.preview_w = DV_SEND_W - 2 * DV_SEND_PAD;
            amui.preview =
                dv_picture_album(path, tg_gui_sendq.count, amui.preview_w,
                                 &amui.preview_h);
        }
    }
}

/* The files in tg_gui_sendq, for the user to look at before they go. */
static void amui_box_show(void)
{
    const tg_gui_message *old;
    dv_send *b = &amui.send;
    Object *top;
    ULONG open = 0;

    if (tg_gui_sendq.count < 1 || !amui_can_attach()) {
        return;
    }
    amui_popup_close();
    if (amui.emoji_on) {
        amui_emoji(-1);
    }
    old = tg_gui_sendq.count == 1 ? amui_swap() : 0;
    amui.swapping = old != 0 ? dv_swap_can(old) : DV_SWAP_NOT;
    if (old == 0) {
        amui_edit_end(); /* a message being changed takes no other file */
    }
    amui_bar();
    memset(b, 0, sizeof(*b));
    amui.send_ttl = 0UL;
    b->over_on = old != 0 && old->above;
    b->group_on = 1;
    b->cancel = TG_STR(MSG_W_CANCEL);
    b->go = old != 0 ? TG_STR(MSG_W_SAVE) : TG_STR(MSG_G_SEND);
    amui_box_files(old);
    b->on = b->compress != 0;
    amui_box_fill();
    amui.caption.lines = 1;
    amui.caption.obj = amui_view_new(AMUI_COMPOSE, 0);
    top = amui_view_new(AMUI_SEND_TOP, 0);
    amui.box = MUI_NewObject(
        MUIC_Window, MUIA_Window_RefWindow, (ULONG)amui.window,
        MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered,
        MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered,
        MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject,
        (ULONG)MUI_NewObject(
            MUIC_Group, MUIA_Group_Spacing, 0, MUIA_InnerLeft, 1,
            MUIA_InnerRight, 1, MUIA_InnerTop, 1, MUIA_InnerBottom, 1,
            MUIA_Background, (ULONG)AMUI_EDGE, MUIA_Group_Child, (ULONG)top,
            MUIA_Group_Child, (ULONG)amui.caption.obj, MUIA_Group_Child,
            (ULONG)amui_view_new(AMUI_SEND_BUTTONS, 0), TAG_DONE),
        TAG_DONE);
    if (amui.box != 0) {
        DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.box);
        SetAttrs(amui.window, MUIA_Window_Sleep, TRUE, TAG_DONE);
        SetAttrs(amui.box, MUIA_Window_Open, TRUE, TAG_DONE);
        GetAttr(MUIA_Window_Open, amui.box, &open);
    }
    if (!open) {
        tg_gui_sendq.count = 0;
        amui.swapping = DV_SWAP_NOT;
        amui_box_close();
        return;
    }
    SetAttrs(amui.box, MUIA_Window_ActiveObject, (ULONG)amui.caption.obj,
             TAG_DONE);
    amui_composed();
    amui_redraw(amui.input);
}

/* How far the file on its way is, in the strip over the composer. */
static void amui_upload_show(int on)
{
    if (on != amui.upload_on) {
        amui.upload_on = on;
        amui_show_me(amui.upload, on);
    }
    if (on) {
        amui_redraw(amui.upload);
    }
}

static void amui_box_go(void)
{
    static char caption[TG_GUI_SENDQ_CAPTION];
    tg_gui_state *s = amui.state;
    int photos = amui.send.compress != 0 && amui.send.on;
    unsigned int most =
        tg_gui_session_premium() ? TG_GUI_SENDQ_CAPTION - 1 : 1024U;
    char line[80];
    int swap = amui.swapping != DV_SWAP_NOT;
    int rc;

    (void)tg_gui_composer_emoticon(s, (unsigned long)strlen(s->input));
    if (strlen(s->input) > most) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_T_CAPTION_MAX), most);
        (void)amui_ask(amui.box, TG_APP_TITLE, line, TG_STR(MSG_RQ_OK), 0);
        return;
    }
    strcpy(caption, s->input);
    amui_box_close();
    s->status[0] = '\0';
    amui.busy = 1;
    amui.rate_at = (time_t)0;
    amui.rate = 0UL;
    (void)amui_moving(); /* a GIF that came down meanwhile */
    tg_gui_session_upload_reply(s->reply_to_id);
    amui.swap_id = swap ? s->edit_to_id : 0UL;
    tg_gui_session_upload_replace(amui.swap_id);
    tg_gui_session_upload_spoiler(photos && !swap && amui.send.cover_on);
    tg_gui_session_upload_above(photos && amui.send.over_on);
    tg_gui_session_upload_ttl(amui.send_ttl);
    if (s->typing_send && !swap && !tg_gui_session_transfer_busy()) {
        (void)tg_gui_session_doing_step(photos ? 3 : 4, stdout);
    }
    if (tg_gui_sendq.count == 1) {
        tg_gui_sendq.count = 0; /* not a queue */
        rc = photos ? tg_gui_session_transfer_start_photo(
                          tg_gui_sendq.path[0], caption, stdout)
                    : tg_gui_session_transfer_start_upload(
                          tg_gui_sendq.path[0], caption, stdout);
        if (rc == 0) {
            tg_gui_frontend_transfer_name_set(
                tg_gui_frontend_bare_name(tg_gui_sendq.path[0]));
        } else {
            tg_gui_frontend_transfer_line(s, 2, rc, "");
        }
    } else {
        tg_gui_frontend_sendq_ready(!amui.send.group_on ? 0
                                    : photos            ? 1
                                                        : 2);
        tg_gui_sendq.photos = photos;
        strcpy(tg_gui_sendq.caption, caption);
        rc = tg_gui_frontend_sendq_begin(s, &amui_act_ui) ? 0 : 1;
    }
    amui.busy = 0;
    if (rc != 0) {
        tg_gui_session_upload_reply(0UL);
        tg_gui_session_upload_replace(0UL);
        tg_gui_session_upload_spoiler(0);
        tg_gui_session_upload_above(0);
        tg_gui_session_upload_ttl(0UL);
        amui.swap_id = 0UL;
        amui_toast(s->status); /* the words are in the composer again */
        return;
    }
    if (swap) {
        amui_compose_end();
    } else {
        s->input[0] = '\0';
        s->reply_to_id = 0UL;
        s->reply_sender[0] = '\0';
        s->reply_snippet[0] = '\0';
        amui_bar();
        amui_input_new();
    }
    amui.upload_title[0] = '\0';
    amui.upload_text[0] = '\0';
    amui.upload_done = 0;
    amui_upload_show(1);
}

/* ---- The settings ---- */

/* Cancel and Save, under the pages that are saved as a whole. */
static void amui_set_foot(void)
{
    ULONG there = 0;
    const char *go = amui.set.page > FOLDERS_LIST &&
                             amui.set.page <= FOLDERS_COLOR
                         ? TG_STR(MSG_W_SAVE)
                     : manage_is_page(amui.set.page)
                         ? manage_go(amui.set.page)
                     : sharing_is_page(amui.set.page)
                         ? sharing_go(amui.set.page)
                     : business_is_page(amui.set.page)
                         ? business_go(amui.set.page)
                     : amui.set.page == INVITES_PAGE ? invites_go()
                                                     : 0;
    int on = go != 0;

    amui.set_ends.cancel = TG_STR(MSG_W_CANCEL);
    amui.set_ends.go = on ? go : TG_STR(MSG_W_SAVE);
    GetAttr(MUIA_ShowMe, amui.set_foot, &there);
    if ((there != 0) != on) {
        SetAttrs(amui.set_foot, MUIA_ShowMe, (ULONG)on, TAG_DONE);
    }
}

/* What the pictures on the disk take, in words: 1 = other than before. */
static int amui_set_used(void)
{
    char now[sizeof(amui.set.used)];
    unsigned long kb;

    if (tg_gui_photo_cache_used_kb(&kb)) {
        sprintf(now, "%lu.%lu MB", kb / 1024UL % 1000000UL,
                kb % 1024UL * 10UL / 1024UL);
    } else {
        strcpy(now, "..."); /* they are being counted */
    }
    if (strcmp(now, amui.set.used) == 0) {
        return 0;
    }
    strcpy(amui.set.used, now);
    return 1;
}

/* The same by what they are, for its page. */
static int amui_set_room(void)
{
    static unsigned long long total;
    static int count = -1;
    const tg_gui_photo_cache_manager *c = &tg_gui_photo_disk_cache;
    unsigned long kb[ROOM_KINDS];
    unsigned long long bytes[ROOM_KINDS];
    unsigned long all;
    int known = tg_gui_photo_cache_used_kb(&all);
    int k;

    if (known && total == c->total_bytes && count == c->count) {
        return 0;
    }
    memset(bytes, 0, sizeof(bytes));
    for (k = 0; known && k < c->count; ++k) {
        int kind = room_kind(c->meta[k].name);

        bytes[kind < 0 ? ROOM_PHOTOS : kind] += c->items[k].bytes;
    }
    for (k = 0; k < ROOM_KINDS; ++k) {
        kb[k] = (unsigned long)(bytes[k] / 1024ULL);
    }
    total = c->total_bytes;
    count = known ? c->count : -1;
    return room_told(kb, known);
}

/* ---- The stories ---- */

/* Their row is over all the chats, not over a folder's. */
static void amui_tales_row(void)
{
    dv_list_told(amui.set.stories && tg_gui_session_folder_all()
                     ? &amui.told.strip
                     : 0);
}

/* The first chat was at `was`, before the row came or went: those in sight
   stay where they are, unless the list is at its top. */
static void amui_tales_shown(int was)
{
    amui_view *v = amui_data(amui.list);

    amui_tales_row();
    if (v->scroll > 0) {
        v->scroll += dv_list_row_y(amui.state, 0) - was;
        v->scroll = v->scroll < 0 ? 0 : v->scroll;
    }
    amui_redraw(amui.list);
}

/* Who has some: asked when nothing else is wanted of the network. 1 = it
   was. */
static int amui_tales_step(void)
{
    int was;
    int rc;

    if (!amui.set.stories || amui.tale.on ||
        tg_gui_session_link_failures() != 0UL ||
        tg_gui_session_transfer_busy() || tg_gui_session_photo_pending() ||
        tg_gui_session_avatars_pending() || amui.state->chat_count == 0) {
        return 0;
    }
    amui_tales_row();
    was = dv_list_row_y(amui.state, 0);
    rc = tales_step(&amui.told, tg_gui_session_server_time(), stdout);
    if (rc == TALES_NEW) {
        amui_tales_shown(was);
    }
    return rc != TALES_NOTHING;
}

static void amui_set_show(void)
{
    (void)amui_set_used();
    (void)amui_set_room();
    amui.set.beacon = beacon_there() ? 1 + amui.beacon : 0;
    settings_rows(&amui.set, amui.state, &amui.items);
    amui_set_foot();
    if (amui.set.page != amui.set_page) { /* other rows under the mouse */
        amui.set_page = amui.set.page;
        amui_data(amui.set_view)->over = -1;
    }
    amui_redraw(amui.set_top);
    amui_redraw(amui.set_view);
    amui_proxy_watch();
}

static void amui_set_say(const char *text)
{
    amui_toast(text);
}

static void amui_crop_close(void)
{
    Object *box = amui.crop;

    if (box != 0) {
        amui.crop = 0;
        SetAttrs(box, MUIA_Window_Open, FALSE, TAG_DONE);
        DoMethod(amui.app, OM_REMMEMBER, (ULONG)box);
        MUI_DisposeObject(box);
        if (amui.crop_over != 0) {
            SetAttrs(amui.crop_over, MUIA_Window_Sleep, FALSE,
                     MUIA_Window_Activate, TRUE, TAG_DONE);
        }
    }
    amui.crop_over = 0;
    dv_crop_end(&amui.square);
}

static void amui_set_close(void)
{
    Object *box = amui.prefs;

    if (box == 0) {
        return;
    }
    amui_popup_close();
    amui_crop_close();
    amui.prefs = amui.set_top = amui.set_view = amui.set_foot = 0;
    amui_proxy_watch();
    packs_end();
    walls_end();
    if (manage_is_page(amui.set.page)) { /* the column as it is now */
        column_forget(&amui.about, amui.about.peer);
        amui.read_beats = 1;
    }
    SetAttrs(box, MUIA_Window_Open, FALSE, TAG_DONE);
    DoMethod(amui.app, OM_REMMEMBER, (ULONG)box);
    MUI_DisposeObject(box);
    SetAttrs(amui.window, MUIA_Window_Sleep, FALSE, MUIA_Window_Activate,
             TRUE, TAG_DONE);
    amui_redraw(amui.list); /* the previews may have come or gone */
    amui_activate_own();
}

static void amui_set_open(int page)
{
    ULONG open = 0;

    if (amui.prefs != 0 || amui.box != 0 || amui.dates != 0 ||
        amui.form.box != 0) {
        return;
    }
    if (page != PROXIES_PAGE) { /* there may be no way to Telegram */
        amui_menu_profile();
    }
    memset(amui.set_left, 0, sizeof(amui.set_left));
    amui.set.page = page;
    amui.set.beacon = beacon_there() ? 1 + amui.beacon : 0;
    settings_rows(&amui.set, amui.state, &amui.items);
    amui.set_top = amui_view_new(AMUI_SET_TOP, 0);
    amui.set_view = amui_view_new(AMUI_SET, 0);
    amui.set_foot = amui_view_new(AMUI_SET_FOOT, 0);
    amui_set_foot();
    amui.prefs = MUI_NewObject(
        MUIC_Window, MUIA_Window_RefWindow, (ULONG)amui.window,
        MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered,
        MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered,
        MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject,
        (ULONG)MUI_NewObject(
            MUIC_Group, MUIA_Group_Spacing, 0, MUIA_InnerLeft, 1,
            MUIA_InnerRight, 1, MUIA_InnerTop, 1, MUIA_InnerBottom, 1,
            MUIA_Background, (ULONG)AMUI_EDGE, MUIA_Group_Child,
            (ULONG)amui.set_top, MUIA_Group_Child, (ULONG)amui.set_view,
            MUIA_Group_Child, (ULONG)amui.set_foot, TAG_DONE),
        TAG_DONE);
    if (amui.prefs == 0) {
        amui.set_top = amui.set_view = amui.set_foot = 0;
        return;
    }
    DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.prefs);
    SetAttrs(amui.window, MUIA_Window_Sleep, TRUE, TAG_DONE);
    SetAttrs(amui.prefs, MUIA_Window_Open, TRUE, TAG_DONE);
    GetAttr(MUIA_Window_Open, amui.prefs, &open);
    if (!open) {
        amui_set_close();
    }
    amui_proxy_watch();
}

/* A file, or with `drawer` a drawer; 1 = chosen. */
static int amui_ask_path(const char *title, char *path, unsigned long size,
                         int drawer)
{
    struct FileRequester *req;
    struct Window *window = 0;
    int ok = 0;

    GetAttr(MUIA_Window_Window,
            amui.prefs != 0      ? amui.prefs
            : amui.form.box != 0 ? amui.form.box
                                 : amui.window,
            (ULONG *)&window);
    req = (struct FileRequester *)MUI_AllocAslRequestTags(
        ASL_FileRequest, ASLFR_Window, (ULONG)window, ASLFR_TitleText,
        (ULONG)title, ASLFR_InitialDrawer, (ULONG)path, ASLFR_DrawersOnly,
        (ULONG)(drawer ? TRUE : FALSE), TAG_DONE);
    if (req == 0) {
        return 0;
    }
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    if (MUI_AslRequestTags(req, TAG_DONE) && req->fr_Drawer != 0) {
        tg_gui_window_copy(path, size, (const char *)req->fr_Drawer);
        ok = drawer ? path[0] != '\0'
                    : req->fr_File != 0 && req->fr_File[0] != '\0' &&
                          AddPart((STRPTR)path, req->fr_File, size) != 0;
    }
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    MUI_FreeAslRequest(req);
    return ok;
}

/* The program Play uses, a sound, or one of the ARexx scripts. */
static void amui_set_file(int id)
{
    static char path[TG_NOTIFY_SOUND_MAX];
    static char text[2 * TG_NOTIFY_SOUND_MAX];
    tg_gui_state *s = amui.state;
    int player = id == TG_GUI_SET_PLAYER;
    int script = settings_script(s, id) != 0;
    int news = id == TG_GUI_SET_AREXX_NEWS;
    const char *now = player   ? s->video_player
                      : script ? settings_script(s, id)
                               : s->notify_sound;
    const char *title = player   ? TG_STR(MSG_RQ_MEDIA_PLAYER)
                        : news   ? TG_STR(MSG_RQ_SCRIPT_FOR_NEW_MESSAGES)
                        : script ? TG_STR(MSG_RQ_AREXX_SCRIPT)
                                 : TG_STR(MSG_W_NOTIFICATION_SOUND);
    LONG pick = 1;

    if ((player || script) && now[0] != '\0') {
        tg_locale_format(text, sizeof(text),
                         player ? TG_STR(MSG_ST_PLAY_HANDS_VIDEOS_AND_SOUNDS)
                         : news ? TG_STR(MSG_W_NEW_MESSAGES_RUN_S)
                                : TG_STR(MSG_W_SCRIPT_CHOSEN_S),
                         now);
        pick = amui_ask(
            amui.prefs, title, text,
            player ? TG_STR(MSG_RQ_CHOOSE_ANOTHER_USE_THE_WORKBENCH)
                   : TG_STR(MSG_RQ_CHOOSE_ANOTHER_NONE_CANCEL),
            0);
    }
    if (pick == 2) {
        settings_path(s, id, "");
        return;
    }
    tg_gui_window_copy(path, sizeof(path), now);
    *PathPart((STRPTR)path) = '\0';
    if (pick == 1 && amui_ask_path(title, path, sizeof(path), 0)) {
        settings_path(s, id, path);
        if (!player && !script) {
            (void)tg_notify_sound_play(s->notify_sound);
        }
    }
}

static void amui_set_drawer(void)
{
    static char path[TG_GUI_SENDQ_PATH];
    tg_gui_state *s = amui.state;
    int rc;

    tg_gui_window_copy(path, sizeof(path), tg_gui_session_download_dir());
    if (!amui_ask_path(TG_STR(MSG_W_WHERE_SHOULD_DOWNLOADS_GO), path,
                       sizeof(path), 1)) {
        return;
    }
    rc = tg_gui_session_set_download_dir(path);
    if (rc == 2) {
        tg_locale_format(s->status, sizeof(s->status),
                         TG_STR(MSG_ST_DOWNLOADS_24S_THIS_RUN_ONLY),
                         tg_gui_session_download_dir());
    } else if (rc != 0) {
        tg_gui_window_copy(s->status, sizeof(s->status),
                           TG_STR(MSG_ST_THAT_DRAWER_NAME_IS_NOT));
    }
}

/* The translation, from the channel, after saying so. */
static void amui_set_language(void)
{
    static char body[512];
    char want[48];
    char language[32];
    char why[AMUI_WHY];
    int rc;

    if (tg_gui_session_update_by_packages()) {
        amui_set_say(TG_STR(MSG_UPDATE_PKGMANAGER_LINE));
        return;
    }
    if (!tg_locale_wanted(0, want, sizeof(want))) {
        amui_set_say(TG_STR(MSG_RQ_LANG_CHOOSE_IN_LOCALE));
        return;
    }
    tg_locale_format(body, sizeof(body), TG_STR(MSG_RQ_LANG_FETCH),
                     "@" TG_UPDATE_FILES_CHANNEL);
    if (amui_ask(amui.prefs, TG_STR(MSG_RQ_LANGUAGE), body,
                 TG_STR(MSG_RQ_INSTALL_CANCEL), 0) != 1) {
        return;
    }
    why[0] = '\0';
    amui.busy = 1;
    rc = tg_gui_session_language_fetch(language, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 0) {
        tg_locale_format(body, sizeof(body), TG_STR(MSG_RQ_LANG_INSTALLED),
                         language);
    } else if (rc == 1) {
        tg_locale_format(body, sizeof(body),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_28S),
                         why[0] != '\0' ? why
                                        : TG_STR(MSG_ST_NO_REASON_GIVEN));
    } else {
        tg_gui_window_copy(
            body, sizeof(body),
            rc == 7   ? TG_STR(MSG_RQ_LANG_CHOOSE_IN_LOCALE)
            : rc == 3 ? TG_STR(MSG_ST_NO_TRANSLATION_INTO_YOUR_LANGUAGE)
            : why[0] != '\0'
                ? why
                : TG_STR(MSG_ST_THE_TRANSLATION_WAS_NOT_INSTALLED));
    }
    amui_set_say(body);
}

static void amui_update(int ask);

/* "Check now": every channel is asked in one go, and the answer is told
   also when there is nothing newer. */
static void amui_set_look(void)
{
    char line[TG_GUI_NAME_MAX];
    int rc = -1;
    int k;

    if (tg_gui_session_is_open() && !tg_gui_session_transfer_busy()) {
        amui_set_say(TG_STR(MSG_T_LOOKING_FOR_A_NEW_VERSION));
        tg_gui_session_update_set_enabled(1); /* due now, told again */
        amui.busy = 1;
        for (k = 0, rc = 2; k < 16 && rc == 2; ++k) {
            rc = tg_gui_session_update_look(line, sizeof(line), stdout);
        }
        amui.busy = 0;
    }
    if (rc == 1 && tg_gui_session_update_can_install()) {
        amui_set_close();
        amui_update(1);
    } else if (rc == 1) {
        amui_set_say(line); /* it comes with the packages, or by hand */
    } else if (rc == 0) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_T_UPD_NEWEST),
                         TG_VERSION);
        amui_set_say(line);
    } else {
        amui_set_say(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

static void amui_set_managed(int rc);

/* The menu of a setting: what it may be. */
static void amui_set_choices(void)
{
    int k;

    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; k < amui.set.choices; ++k) {
        amui_chat_item(k + 1, k == amui.set.now ? DV_ICON_CHECK : -1,
                       amui.set.choice[k]);
    }
    amui.popup_what = AMUI_POPUP_SET;
    amui.popup_left = 0;
    amui_popup_show();
}

/* Every reaction there is, for the quick one. */
static void amui_set_quick(void)
{
    const tg_reaction *now = habits_quick();
    dv_popup *p = &amui.actions;
    int k;

    p->count = 0;
    for (k = 0; k < TG_REACTION_STANDARD && k < TG_GUI_REACT_CHOICES_MAX;
         ++k) {
        p->react[k] = tg_reaction_standard(k);
        p->chosen[k] =
            now != 0 && tg_reaction_codepoint(now) == p->react[k];
    }
    p->reacts = k;
    amui.popup_what = AMUI_POPUP_SET;
    amui.popup_left = 0;
    amui_popup_show();
}

/* What is left to do of one of the calls of sharing.h. */
static void amui_set_shared(int rc)
{
    tg_gui_state *s = amui.state;

    if (rc == SHARING_ASK) {
        if (amui_set_ask() != 1) {
            return;
        }
        amui.busy = 1;
        rc = sharing_yes(&amui.set, s);
        amui.busy = 0;
    }
    if (rc == SHARING_CHOOSE) {
        amui_set_choices();
        return;
    }
    if (rc == SHARING_OUT) {
        amui_set_close();
        tg_gui_session_refresh_chats();
        amui_folders_moved();
        amui_toast(AMUI_TEXT_FOLDER_ADDED);
        return;
    }
    if (rc == SHARING_PAGE) {
        amui_data(amui.set_view)->scroll = 0;
        amui_folders_moved(); /* it may have become a shared one */
    }
    amui_set_show();
    if (rc == SHARING_COPY) {
        amui_set_say(tg_gui_clip_write_text(sharing_text())
                         ? TG_STR(MSG_ST_LINK_COPIED)
                         : TG_STR(MSG_ST_COPY_FAILED));
        return;
    }
    amui_set_say(s->status);
    s->status[0] = '\0';
}

/* What the menu of a setting gave: its choice, from 1. */
static void amui_set_choose(int what)
{
    if (amui.prefs == 0) {
        return;
    }
    amui.busy = 1;
    if (sharing_is_page(amui.set.page)) {
        what = sharing_choose(&amui.set, amui.state, what - 1);
        amui.busy = 0;
        amui_set_shared(what);
        return;
    }
    if (manage_is_page(amui.set.page)) {
        what = manage_choose(&amui.set, amui.state, what - 1);
        amui.busy = 0;
        amui_set_managed(what);
        return;
    }
    settings_choose(&amui.set, amui.state, what - 1);
    amui.busy = 0;
    if (amui.set.id == TG_GUI_SET_CACHE) {
        tg_gui_photo_cache_set_limit(amui.state->photo_cache_limit_mb);
    }
    if (amui.set.page == LOADS_PAGE || habits_is(amui.set.id)) {
        amui_look_save();
    }
    if (account_days_wanted()) {
        amui_set_close();
        amui_form_open(AMUI_FORM_DAYS);
        return;
    }
    amui_set_show();
    amui_set_say(amui.state->status);
}

/* The session keeps one list of people: what a search has found cannot stay
   when another is read. */
static void amui_list_given_up(void)
{
    if (amui.state->in_search) {
        amui_search_end();
        tg_gui_session_refresh_chats();
        amui_redraw_all();
    }
}

/* What a page of the account needs, a request at a time: each line shows
   what it is set to as soon as that is known. */
static void amui_set_read(void)
{
    int page = amui.set.page;
    int step = 0;
    int rc;

    if (page == RULES_ALLOW || page == RULES_DENY) {
        amui_list_given_up();
    }
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    amui.busy = 1;
    do {
        rc = manage_is_page(page) ? manage_read(amui.state, page, step++)
             : business_is_page(page) ? business_read(page)
             : rules_is_page(page) ? rules_read(page, step++)
             : notices_is_page(page) ? notices_read(page)
             : packs_is_page(page) ? packs_read(page)
             : walls_is_page(page) ? walls_read(page)
             : page >= SETTINGS_PAGE ? settings_read(page)
                                     : account_read(page, step++);
        amui_set_show();
    } while (rc > 0);
    amui.busy = 0;
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    if (rc < 0) {
        amui_set_say(manage_is_page(page)
                         ? amui.state->status
                         : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        amui.state->status[0] = '\0';
    }
}

/* The account's picture, the group's of manage.h (managed) or a wallpaper,
   as a file to Telegram. status says how it went. */
static void amui_face_send(const unsigned char *rgb, int w, int h,
                           int managed)
{
    static const char out[] = "data/telegram-face.jpg";
    char *say = amui.state->status;
    unsigned long size = sizeof(amui.state->status);
    int rc;

    if (tg_jpeg_write_file(out, rgb, w, h, 87) != 0) {
        tg_gui_window_copy(say, size, TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        return;
    }
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    amui.busy = 1;
    rc = managed && look_is_page(amui.set.page)
             ? look_picture(&amui.set, amui.state, out)
         : managed ? manage_picture(amui.state, out)
                   : tg_gui_session_profile_photo(out, stdout);
    amui.busy = 0;
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    (void)remove(out);
    if (managed) {
        return; /* it has said how it went */
    }
    tg_gui_window_copy(say, size,
                       rc == 0 ? TG_STR(MSG_ST_PICTURE_CHANGED)
                               : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
}

/* The open chat's person has another picture here, or another was suggested
   to them; the column reads it again. */
static void amui_face_given(int rc, const char *why, const char *done)
{
    amui_told(rc, why, done);
    if (rc == 0) {
        column_forget(&amui.about, amui.about.peer);
        amui.beats = AMUI_TICK_BEATS; /* what was sent shows now */
    }
    amui_changed();
}

/* The picture chosen, for that person: what is AMUI_CHAT_FACE_SUGGEST or
   _GIVE. A question first, as it leaves this account. */
static void amui_face_give(const unsigned char *rgb, int w, int h, int what)
{
    static const char out[] = "data/telegram-face.jpg";
    int suggest = what == AMUI_CHAT_FACE_SUGGEST;
    unsigned long peer = amui.about.peer;
    char text[TG_GUI_NAME_MAX + 160];
    char why[AMUI_WHY];
    int rc;

    tg_locale_format(text, sizeof(text),
                     suggest ? TG_STR(MSG_X_PHOTO_SUGGEST_S)
                             : TG_STR(MSG_X_PHOTO_SET_S),
                     amui.state->title);
    if (amui_ask(amui.window,
                 suggest ? TG_STR(MSG_X_PHOTO_SUGGEST)
                         : TG_STR(MSG_M_SET_FACE),
                 text,
                 suggest ? TG_STR(MSG_X_PHOTO_SUGGEST_GO)
                         : TG_STR(MSG_X_PHOTO_SET_GO),
                 0) != 1 ||
        amui.busy || peer != amui.about.peer) {
        return;
    }
    if (tg_jpeg_write_file(out, rgb, w, h, 87) != 0) {
        amui_toast(TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        return;
    }
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    amui.busy = 1;
    rc = tg_gui_session_person_photo(peer, out, suggest, why, sizeof(why),
                                     stdout);
    amui.busy = 0;
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    (void)remove(out);
    amui_face_given(rc, why,
                    suggest ? TG_STR(MSG_X_PHOTO_SENT)
                            : TG_STR(MSG_ST_PICTURE_CHANGED));
}

/* Their own picture again. */
static void amui_face_back(void)
{
    unsigned long peer = amui.about.peer;
    char text[TG_GUI_NAME_MAX + 160];
    char why[AMUI_WHY];
    int rc;

    tg_locale_format(text, sizeof(text), TG_STR(MSG_X_PHOTO_RESET_S),
                     amui.state->title);
    if (amui_ask(amui.window, TG_STR(MSG_X_PHOTO_RESET), text,
                 TG_STR(MSG_X_PHOTO_RESET_GO), 0) != 1 ||
        amui.busy || peer != amui.about.peer) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_person_photo(peer, 0, 0, why, sizeof(why), stdout);
    amui.busy = 0;
    amui_face_given(rc, why, TG_STR(MSG_ST_PICTURE_CHANGED));
}

/* The window with the picture, to choose the square of it, or over the
   files' box any part. The picture is the window's from here on. */
static void amui_crop_open(unsigned char *rgb, int w, int h, int managed)
{
    Object *view;
    ULONG open = 0;

    if ((amui.box != 0 ? dv_crop_begin_any(&amui.square, rgb, w, h)
                       : dv_crop_begin(&amui.square, rgb, w, h)) != 0) {
        tg_gui_window_copy(amui.state->status, sizeof(amui.state->status),
                           TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        return;
    }
    amui.square.cancel = TG_STR(MSG_W_CANCEL);
    amui.square.go = TG_STR(MSG_X_DONE);
    amui.crop_managed = managed;
    view = amui_view_new(AMUI_CROP, 0);
    amui.crop = MUI_NewObject(
        MUIC_Window, MUIA_Window_RefWindow, (ULONG)amui.window,
        MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered,
        MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered,
        MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject,
        (ULONG)MUI_NewObject(
            MUIC_Group, MUIA_Group_Spacing, 0, MUIA_InnerLeft, 1,
            MUIA_InnerRight, 1, MUIA_InnerTop, 1, MUIA_InnerBottom, 1,
            MUIA_Background, (ULONG)AMUI_EDGE, MUIA_Group_Child, (ULONG)view,
            TAG_DONE),
        TAG_DONE);
    if (amui.crop != 0) {
        DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.crop);
        amui.crop_over = managed >= AMUI_CHAT_FACE_SUGGEST ? amui.window
                         : amui.box != 0                   ? amui.box
                                                           : amui.prefs;
        SetAttrs(amui.crop_over, MUIA_Window_Sleep, TRUE, TAG_DONE);
        SetAttrs(amui.crop, MUIA_Window_Open, TRUE, TAG_DONE);
        GetAttr(MUIA_Window_Open, amui.crop, &open);
    }
    if (!open) {
        amui_crop_close();
        tg_gui_window_copy(amui.state->status, sizeof(amui.state->status),
                           TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
    }
}

/* What a window has inside asks for another size. */
static void amui_sized(Object *window)
{
    Object *root = 0;

    GetAttr(MUIA_Window_RootObject, window, (ULONG *)&root);
    if (DoMethod(root, MUIM_Group_InitChange)) {
        DoMethod(root, MUIM_Group_ExitChange);
    }
    MUI_Redraw(root, MADF_DRAWOBJECT);
}

/* The picture to send was cut or turned: a file of ours goes in its place. */
static void amui_box_cut(void)
{
    static const char path[] = "data/tg-edited.jpg";
    const unsigned char *rgb;
    int w = 0;
    int h = 0;
    int rc;

    rgb = dv_crop_taken(&amui.square, &w, &h);
    amui.busy = 1;
    rc = tg_jpeg_write_file(path, rgb, w, h, 90);
    amui.busy = 0;
    amui_crop_close();
    if (rc != 0) {
        amui_toast(TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        return;
    }
    strcpy(tg_gui_sendq.path[0], path);
    amui_box_files(0);
    amui_box_fill();
    amui_sized(amui.box);
}

/* The square was chosen, or none is. */
static void amui_crop_do(int what)
{
    unsigned char *cut = 0;
    int side = 0;

    if (amui.crop == 0 || amui.busy) {
        return;
    }
    if (what == DV_CROP_TURN) {
        if (dv_crop_turn(&amui.square) != 0) {
            amui_toast(TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        } else {
            amui_sized(amui.crop);
        }
        return;
    }
    if (amui.box != 0 && amui.crop_over == amui.box && what == DV_SEND_GO) {
        amui_box_cut();
        return;
    }
    if (what == DV_SEND_GO) {
        cut = dv_crop_cut(&amui.square, 640, &side);
    }
    amui_crop_close();
    if (what != DV_SEND_GO) {
        return;
    }
    if (amui.crop_managed >= AMUI_CHAT_FACE_SUGGEST) {
        if (cut != 0) {
            amui_face_give(cut, side, side, amui.crop_managed);
            free(cut);
        } else {
            amui_toast(TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        }
        return;
    }
    amui.state->status[0] = '\0';
    if (cut != 0) {
        amui_face_send(cut, side, side, amui.crop_managed);
        free(cut);
    } else {
        tg_gui_window_copy(amui.state->status, sizeof(amui.state->status),
                           TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
    }
    amui_set_show();
    amui_set_say(amui.state->status);
    amui.state->status[0] = '\0';
}

static int amui_crop_event(Object *obj, amui_view *v,
                           const struct IntuiMessage *msg, int x, int y)
{
    amui_paint paint;
    dv_canvas c;
    int over;

    if (msg->Class == IDCMP_MOUSEMOVE && v->drag == AMUI_DRAG_CROP) {
        if (dv_crop_drag(&amui.square, x, y)) {
            amui_redraw(obj);
        }
        return 1;
    }
    amui_canvas(&c, &paint, 0);
    over = amui.font != 0 ? dv_crop_at(&c, &amui.square, x, y) : 0;
    if (msg->Class == IDCMP_MOUSEMOVE) {
        over = over < DV_CROP_MOVE ? over : 0;
        if (over != v->over) {
            v->over = over;
            amui_redraw(obj);
        }
        return 0;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS) {
        if (msg->Code == SELECTUP) {
            v->drag = 0;
        } else if (msg->Code == SELECTDOWN && over >= DV_CROP_MOVE) {
            v->drag = AMUI_DRAG_CROP;
            dv_crop_hold(&amui.square, over, x, y);
        } else if (msg->Code == SELECTDOWN && over != 0) {
            amui_later(AMUIM_Crop, over);
        }
        return msg->Code == SELECTDOWN || msg->Code == SELECTUP;
    }
    if (msg->Class != IDCMP_RAWKEY ||
        (msg->Code & IECODE_UP_PREFIX) != 0) {
        return 0;
    }
    if (msg->Code == RAWKEY_ESCAPE) {
        amui_later(AMUIM_Crop, DV_SEND_CANCEL);
        return 1;
    }
    if (msg->Code == RAWKEY_RETURN || msg->Code == RAWKEY_KP_ENTER) {
        amui_later(AMUIM_Crop, DV_SEND_GO);
        return 1;
    }
    return 0;
}

/* The account's picture, or the group's of manage.h: any the datatypes read,
   its square chosen in a window; all of it for a wallpaper. */
static void amui_set_face(int managed)
{
    static char path[TG_NOTIFY_SOUND_MAX];
    unsigned char *rgb = 0;
    int w = 0;
    int h = 0;
    int rc;

    path[0] = '\0';
    if (amui.crop != 0 ||
        !amui_ask_path(managed == AMUI_CHAT_FACE_SUGGEST
                           ? TG_STR(MSG_X_PHOTO_SUGGEST)
                       : managed == AMUI_CHAT_FACE_GIVE
                           ? TG_STR(MSG_M_SET_FACE)
                       : managed ? settings_title(&amui.set)
                               : TG_STR(MSG_W_A_PICTURE_OF_YOU),
                       path, sizeof(path), 0)) {
        return;
    }
    rc = tg_image_dt_decode_rgb_max(path, 0xffffffUL,
                                    TG_IMAGE_DT_PICTURE_EDGE_MAX, &rgb, &w,
                                    &h);
    if ((rc != 0 || rgb == 0) && managed >= AMUI_CHAT_FACE_SUGGEST) {
        amui_toast(TG_STR(MSG_ST_NO_DATATYPE_READS_IT));
        return;
    }
    if (rc != 0 || rgb == 0) {
        tg_gui_window_copy(amui.state->status, sizeof(amui.state->status),
                           TG_STR(MSG_ST_NO_DATATYPE_READS_IT));
        return;
    }
    if (managed == 1 && look_is_page(amui.set.page)) {
        amui_face_send(rgb, w, h, managed);
        free(rgb);
        return;
    }
    amui_crop_open(rgb, w, h, managed);
}

/* The picture in the files' box, all of it, to be cut or turned. */
static void amui_box_edit(void)
{
    unsigned char *rgb = 0;
    int w = 0;
    int h = 0;

    if (amui.crop != 0 || amui.busy || tg_gui_sendq.count != 1) {
        return;
    }
    amui.busy = 1;
    if (tg_image_dt_decode_rgb_max(tg_gui_sendq.path[0], 0xffffffUL,
                                   TG_IMAGE_DT_PICTURE_EDGE_MAX, &rgb, &w,
                                   &h) != 0) {
        rgb = 0;
    }
    amui.busy = 0;
    if (rgb == 0) {
        amui_toast(TG_STR(MSG_ST_NO_DATATYPE_READS_IT));
        return;
    }
    amui_popup_close();
    amui.state->status[0] = '\0';
    amui_crop_open(rgb, w, h, 0);
    if (amui.crop == 0) {
        amui_toast(amui.state->status);
        amui.state->status[0] = '\0';
    }
}

/* What was changed in a folder and not saved: may it go? */
static int amui_set_leaves(void)
{
    return amui.set.page <= FOLDERS_LIST || amui.set.page > FOLDERS_COLOR ||
           !folders_changed() ||
           amui_ask(amui.prefs, settings_title(&amui.set), AMUI_TEXT_DISCARD,
                    AMUI_TEXT_DISCARD_ANSWERS, 1) == 1;
}

/* The folders were changed: the column beside the list, and the list. */
static void amui_folders_moved(void)
{
    amui.state->nav_chat = -1;
    amui_changed();
    amui_redraw_all();
}

static int amui_folder_ask(const char *text)
{
    return amui_ask(amui.prefs != 0 ? amui.prefs : amui.window,
                    amui.set.page == FOLDERS_LIST
                        ? folders_title(FOLDERS_LIST)
                        : settings_title(&amui.set),
                    text,
                    amui.set.answers, 0) == 1;
}

/* A row of the folders' pages, or one of the two buttons under them. */
static void amui_set_folder(int what)
{
    tg_gui_state *s = amui.state;
    int rc;

    amui.busy = 1;
    s->status[0] = '\0';
    rc = what == -AMUI_SET_ENDS - DV_SEND_CANCEL ? folders_cancel(&amui.set)
         : what < 0 ? folders_save(&amui.set, s)
                    : folders_do(&amui.set, s, what);
    amui.busy = 0;
    if (rc == FOLDERS_FORM) {
        amui_set_close();
        amui_form_open(AMUI_FORM_FOLDER);
        return;
    }
    if (rc == FOLDERS_ASK) {
        if (!amui_folder_ask(amui.set.ask)) {
            return;
        }
        amui.busy = 1;
        rc = folders_delete(&amui.set, s, folders_which());
        amui.busy = 0;
    }
    if (rc != FOLDERS_DONE) {
        amui_data(amui.set_view)->scroll = 0;
    }
    if (rc == FOLDERS_CHANGED) {
        amui_folders_moved();
    }
    amui_set_show();
    amui_set_say(s->status);
    s->status[0] = '\0';
}

/* What is left to do of one of the calls of manage.h. */
static void amui_set_managed(int rc)
{
    tg_gui_state *s = amui.state;
    LONG pick;

    while (rc == MANAGE_ASK) {
        pick = amui_set_ask();
        amui.busy = 1;
        rc = manage_yes(&amui.set, s, (int)pick);
        amui.busy = 0;
    }
    if (rc == MANAGE_CHOOSE) {
        amui_set_choices();
        return;
    }
    if (rc == MANAGE_FORM || rc == MANAGE_FORM_ABOUT) {
        amui_set_close();
        amui_form_open(rc == MANAGE_FORM ? AMUI_FORM_MANAGE : AMUI_FORM_EDIT);
        return;
    }
    if (rc == MANAGE_LEAVE) {
        amui_set_close();
        if (s->status[0] != '\0') { /* it was done */
            amui_toast(s->status);
            s->status[0] = '\0';
            amui.about.has_members = 0;
            amui.read_beats = 1; /* the list as it is now */
        }
        return;
    }
    if (rc == MANAGE_ADD) {
        amui_set_close();
        amui_add_begin();
        return;
    }
    if (rc == MANAGE_SHARE) { /* written in the chat, sent with RETURN */
        amui_set_close();
        amui_forward_begin(~0UL, 0);
        tg_gui_window_copy(amui.ask_there, sizeof(amui.ask_there),
                           manage_text());
        return;
    }
    if (rc == MANAGE_SECRET) {
        amui_set_close();
        amui_form_open(AMUI_FORM_GIVE);
        return;
    }
    if ((rc == MANAGE_READ || rc == MANAGE_PAGE) &&
        amui.set.page != amui.set_page) { /* not when a value has changed */
        amui_data(amui.set_view)->scroll = 0;
    }
    if (rc == MANAGE_READ) {
        amui_set_show();
        amui_set_read();
        if (manage_turned()) {
            amui_open_index(manage_which());
        }
        return;
    }
    if (rc == MANAGE_FILE) {
        amui_set_face(1);
    }
    amui_set_show();
    if (rc == MANAGE_COPY) {
        amui_set_say(tg_gui_clip_write_text(manage_text())
                         ? TG_STR(MSG_ST_LINK_COPIED)
                         : TG_STR(MSG_ST_COPY_FAILED));
        return;
    }
    amui_set_say(s->status);
    s->status[0] = '\0';
}

/* The open group or channel. */
static void amui_manage(void)
{
    if (amui.busy || amui.prefs != 0 || !tg_gui_session_is_open()) {
        return;
    }
    amui_list_given_up();
    manage_begin(&amui.set, amui.about.peer);
    amui_set_open(MANAGE_MAIN);
    if (amui.prefs != 0) {
        amui_set_read();
    }
}

/* How far down a page was when another was opened from it. */
static int amui_set_was(int page)
{
    int k;

    for (k = 0; k < 6; ++k) {
        if (amui.set_left[k][0] == page) {
            return amui.set_left[k][1];
        }
    }
    return 0;
}

static void amui_set_note(void)
{
    int k;

    for (k = 0; k < 6 && amui.set_left[k][0] != amui.set.page; ++k) {
    }
    if (k == 6) {
        k = amui.set_leaves++ % 6;
    }
    amui.set_left[k][0] = amui.set.page;
    amui.set_left[k][1] = amui_data(amui.set_view)->scroll;
}

/* The chat a file came from round its message; one that is not known here
   any more has its drawer shown. */
static void amui_saved_chat(const tg_gui_saved *file)
{
    tg_gui_state *s = amui.state;
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    unsigned long id = file->msg_id;
    int self = !file->is_user && file->id_hi == 0UL && file->id_lo == 0UL;
    int rc = 0;

    amui_set_close();
    amui_edit_end();
    if (self) {
        if (tg_gui_session_current_peer_index() != TG_GUI_SAVED_PEER_INDEX) {
            amui_archive(0);
            amui_open_index(TG_GUI_SAVED_PEER_INDEX);
        }
    } else if (!tg_gui_session_open_peer(&hi, &lo) || hi != file->id_hi ||
               lo != file->id_lo) {
        amui.busy = 1;
        rc = tg_gui_session_saved_open(file, stdout);
        amui.busy = 0;
        if (rc == 0) {
            amui_opened();
        }
    }
    if (rc == 0) {
        amui_jump(id);
        return;
    }
    s->status[0] = '\0';
    if (rc == 1) {
        tg_gui_open_file(s, file->path, 1, &amui_act_ui);
    }
    amui_toast(rc == 1 ? s->status
                       : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    s->status[0] = '\0';
}

static void amui_saved_do(int what)
{
    tg_gui_state *s = amui.state;
    const tg_gui_saved *file = saves_at(&amui.set, amui.saved_of);

    if (file == 0 || amui.busy || amui.prefs == 0) {
        return;
    }
    if (what == AMUI_SAVED_CHAT) {
        amui_saved_chat(file);
        return;
    }
    amui_set_close(); /* the question of a program is over the window */
    s->status[0] = '\0';
    tg_gui_open_file(s, file->path, what == AMUI_SAVED_DRAWER, &amui_act_ui);
    amui_toast(s->status);
    s->status[0] = '\0';
}

static void amui_saved_menu(int id)
{
    if (amui.busy || amui.prefs == 0 || saves_at(&amui.set, id) == 0) {
        return;
    }
    amui_popup_close();
    amui.saved_of = id;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_SAVED_CHAT, DV_ICON_COMMENTS,
                   TG_STR(MSG_X_SHOW_IN_CHAT));
    amui_chat_item(AMUI_SAVED_OPEN, DV_ICON_FILE, TG_STR(MSG_G_OPEN));
    amui_chat_item(AMUI_SAVED_DRAWER, DV_ICON_FOLDER,
                   TG_STR(MSG_G_SHOW_IN_DRAWER));
    amui.popup_what = AMUI_POPUP_SAVED;
    amui.popup_left = 0;
    amui_popup_show();
}

/* What is left to do of one of the calls of business.h. */
static void amui_set_business(int rc)
{
    tg_gui_state *s = amui.state;

    if (rc == BUSINESS_ASK) {
        if (amui_set_ask() != 1) {
            return;
        }
        amui.busy = 1;
        rc = business_yes(&amui.set, s);
        amui.busy = 0;
    }
    if (rc == BUSINESS_COPY) {
        amui_set_say(tg_gui_clip_write_text(business_copied())
                         ? TG_STR(MSG_ST_LINK_COPIED)
                         : TG_STR(MSG_ST_COPY_FAILED));
        return;
    }
    if (rc == BUSINESS_DATE) {
        amui_set_close();
        amui_dates_open(3);
        return;
    }
    if (rc == BUSINESS_FORM || rc == BUSINESS_FIND) {
        amui_set_close();
        amui_form_open(rc == BUSINESS_FORM ? AMUI_FORM_BUSINESS
                                           : AMUI_FORM_SHOP);
        return;
    }
    if (rc == BUSINESS_BACK) {
        amui_data(amui.set_view)->scroll = amui_set_was(amui.set.page);
        if (amui.about.has_own) { /* the column says it too */
            column_own(&amui.about);
            amui_changed();
        }
    } else if (rc != BUSINESS_DONE) {
        amui_data(amui.set_view)->scroll = 0;
    }
    amui_set_show();
    if (rc == BUSINESS_READ) {
        amui_set_read();
    }
    amui_set_say(s->status);
    s->status[0] = '\0';
}

/* A row of the pages of Telegram Business, or a button over or under them. */
static void amui_business(int what)
{
    int go = what == -AMUI_SET_ENDS - DV_SEND_GO;

    if (what < 0 && !go && business_changed(amui.set.page) &&
        (what == -DV_INFO_TOP_CLOSE || business_go(amui.set.page) != 0) &&
        what != -AMUI_SET_ENDS - DV_SEND_CANCEL &&
        amui_ask(amui.prefs, settings_title(&amui.set), AMUI_TEXT_DISCARD,
                 AMUI_TEXT_DISCARD_ANSWERS, 1) != 1) {
        return;
    }
    if (what == -DV_INFO_TOP_CLOSE) {
        business_cancel();
        amui_set_close();
        return;
    }
    if (what < 0 && !go) {
        if (business_go(amui.set.page) != 0) {
            business_cancel();
        }
        amui.set.page = business_back(amui.set.page);
        amui_data(amui.set_view)->scroll = amui_set_was(amui.set.page);
        amui_set_show();
        return;
    }
    amui.busy = 1;
    what = go ? business_save(&amui.set, amui.state)
              : business_do(&amui.set, amui.state, what);
    amui.busy = 0;
    amui_set_business(what);
}

/* What a row of the sets, or its menu, has led to. */
static void amui_packs_done(int rc)
{
    tg_gui_state *s = amui.state;
    int emoji;
    int set;

    if (rc == PACKS_LOOK) {
        amui_look_save();
        amui_look_pictures();
        ++s->msg_gen; /* the messages have other heights */
        amui_changed();
    } else if (rc == PACKS_SEE) {
        set = packs_see(&emoji);
        amui_set_close();
        if (s->title[0] == '\0') {
            amui_toast(TG_STR(MSG_ST_OPEN_A_CHAT_FIRST_THEN_2));
            return;
        }
        amui.seen_emoji = emoji;
        amui_set_tab(set);
        return;
    } else {
        /* the panel's strips are read again */
        amui.tray.sets = amui.tray.packs = -1;
        amui.tray.set = amui.tray.first = 0;
    }
    if (rc == PACKS_READ) {
        amui_set_read();
    }
    amui_set_show();
    amui_set_say(s->status);
    s->status[0] = '\0';
}

static void amui_packs(int what)
{
    int more = what == PACKS_MORE;
    int rc;

    if (what % PACKS_STEP >= PACKS_ROW && !tg_gui_session_is_open()) {
        amui_set_say(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    amui.busy = 1;
    rc = packs_do(&amui.set, amui.state, what);
    amui.busy = 0;
    if (rc == PACKS_READ && !more) {
        amui_data(amui.set_view)->scroll = 0;
        amui_set_show();
    }
    amui_packs_done(rc);
}

static void amui_pack_menu(int id)
{
    int can = packs_can(&amui.set, id);

    if (amui.busy || amui.prefs == 0 || can == 0 ||
        !tg_gui_session_is_open()) {
        return;
    }
    amui_popup_close();
    amui.pack_of = id;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_PACK + PACKS_OPEN, DV_ICON_SMILE,
                   TG_STR(MSG_G_OPEN));
    if (can & 1 << PACKS_UP) {
        amui_chat_item(AMUI_PACK + PACKS_UP, -1, AMUI_TEXT_MOVE_UP);
    }
    if (can & 1 << PACKS_DOWN) {
        amui_chat_item(AMUI_PACK + PACKS_DOWN, -1, AMUI_TEXT_MOVE_DOWN);
    }
    if (can & 1 << PACKS_ADD) {
        amui_chat_item(AMUI_PACK + PACKS_ADD, DV_ICON_CHECK,
                       TG_STR(MSG_W_ADD));
    }
    if (can & 1 << PACKS_REMOVE) {
        amui_chat_item(AMUI_PACK + PACKS_REMOVE, DV_ICON_DELETE,
                       TG_STR(MSG_X_SET_DROP));
    }
    amui.popup_what = AMUI_POPUP_PACK;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_pack_do(int what)
{
    int rc;

    if (amui.busy || amui.prefs == 0) {
        return;
    }
    amui.busy = 1;
    rc = packs_act(&amui.set, amui.state, amui.pack_of, what - AMUI_PACK);
    amui.busy = 0;
    amui_packs_done(rc);
}

/* A picture for one of the sets in sight, a request a beat. */
static void amui_packs_beat(void)
{
    int scroll;
    int rc;

    if (amui.prefs == 0 || !packs_is_page(amui.set.page) ||
        !tg_gui_session_is_open() ||
        tg_gui_session_link_failures() != 0UL) {
        return;
    }
    scroll = amui_data(amui.set_view)->scroll;
    amui.busy = 1;
    rc = packs_step(&amui.set, scroll,
                    scroll + amui_view_height(amui.set_view));
    amui.busy = 0;
    if (rc) {
        amui_redraw(amui.set_view);
    }
}

/* Another wallpaper is behind the open chat. */
static void amui_walls_new(void)
{
    dv_backdrop_free(&amui.history.backdrop);
    amui_redraw(amui.chat);
}

/* What a row of the wallpapers' pages has led to, or their beat. */
static void amui_walls_done(int rc)
{
    static char path[WALLS_PATH];
    tg_gui_state *s = amui.state;

    if (rc == WALLS_ASK) {
        tg_gui_window_copy(path, sizeof(path), walls_file());
        *PathPart((STRPTR)path) = '\0';
        if (!amui_ask_path(TG_STR(MSG_X_WALL_CHOOSE), path, sizeof(path),
                           0)) {
            return;
        }
        rc = walls_pick(&amui.set, s, path);
    }
    if (rc == WALLS_SENT) {
        amui_set_close();
        return; /* the beat asks what the chat has now */
    }
    if (rc == WALLS_SET) {
        amui_look_save();
        amui_walls_new();
        amui.set.page = walls_back(WALLS_PAGE);
        amui_data(amui.set_view)->scroll = amui_set_was(amui.set.page);
    }
    amui_set_show();
    if (rc == WALLS_READ) {
        amui_set_read();
    }
    if (s->status[0] != '\0') {
        amui_set_say(s->status);
        s->status[0] = '\0';
    }
}

static void amui_walls(int what)
{
    int page = amui.set.page;
    int rc;

    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    amui.busy = 1;
    rc = walls_do(&amui.set, amui.state, what);
    amui.busy = 0;
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    if (amui.set.page != page) {
        amui_data(amui.set_view)->scroll = 0;
    }
    amui_walls_done(rc);
}

/* The open chat's own wallpaper, asked once, and what comes of it and of
   the one looked at. */
static void amui_walls_beat(void)
{
    int rc;

    if (amui.state->mode != TG_GUI_MODE_CHAT) {
        return;
    }
    amui.busy = 1;
    if (tg_gui_session_is_open() && tg_gui_session_link_failures() == 0UL) {
        (void)tg_gui_session_chat_look_step(stdout);
    }
    rc = walls_chat();
    amui.busy = 0;
    if (rc) {
        amui_walls_new();
    }
    if (amui.prefs != 0) {
        rc = walls_step(&amui.set);
        if (rc != WALLS_IDLE) {
            amui_walls_done(rc);
        }
    }
}

static void amui_settings(int what)
{
    tg_gui_state *s = amui.state;

    if (amui.busy) {
        return;
    }
    if ((packs_is_page(what) || walls_is_page(what)) &&
        amui.prefs == 0) { /* from the panel, from a chat's menu */
        amui_set_open(what);
        if (amui.prefs != 0) {
            amui_set_read();
        }
        return;
    }
    if (what == 0 || (what == SAVES_PAGE && amui.prefs == 0)) {
        amui_set_open(what);
        return;
    }
    if (amui.prefs == 0) {
        return;
    }
    amui_popup_close();
    if (what > 0) {
        amui_set_note();
    }
    if (proxies_is_page(amui.set.page)) {
        amui_proxy_row(what);
        return;
    }
    if (packs_is(what)) {
        amui_packs(what);
        return;
    }
    if (walls_is(what)) {
        amui_walls(what);
        return;
    }
    if (business_is_page(amui.set.page)) {
        amui_business(what);
        return;
    }
    if (what > 0 ? what >= MANAGE_MAIN && what <= MANAGE_LAST
                 : what < -AMUI_SET_ENDS && manage_is_page(amui.set.page)) {
        s->status[0] = '\0';
        amui.busy = 1;
        what = what > 0 ? manage_do(&amui.set, s, what)
               : what == -AMUI_SET_ENDS - DV_SEND_CANCEL
                   ? manage_cancel(&amui.set)
                   : manage_save(&amui.set, s);
        amui.busy = 0;
        amui_set_managed(what);
        return;
    }
    if (amui.set.page == INVITES_PAGE && what < 0) {
        if (what != -AMUI_SET_ENDS - DV_SEND_GO) {
            amui_set_close();
            return;
        }
        amui.busy = 1;
        what = invites_join(s);
        amui.busy = 0;
        if (what == 0) {
            amui_set_say(s->status);
            s->status[0] = '\0';
            return;
        }
        amui_set_close();
        if (what == 1) {
            amui_went(1, 0UL);
        } else {
            amui_toast(TG_STR(MSG_M_ASKED_TO_JOIN));
        }
        return;
    }
    if (sharing_is_page(amui.set.page) &&
        (what < -AMUI_SET_ENDS ||
         (what >= SHARING_LINKS && what <= SHARING_LAST))) {
        if (what == -AMUI_SET_ENDS - DV_SEND_CANCEL) {
            what = -DV_INFO_TOP_BACK;
        } else {
            amui.busy = 1;
            what = what < 0 ? sharing_save(&amui.set, s)
                            : sharing_do(&amui.set, s, what);
            amui.busy = 0;
            amui_set_shared(what);
            return;
        }
    }
    if (what < -AMUI_SET_ENDS ||
        (what >= FOLDERS_LIST && what <= FOLDERS_LAST)) {
        amui_set_folder(what);
        return;
    }
    if ((what == -DV_INFO_TOP_CLOSE ||
         (what == -DV_INFO_TOP_BACK && amui.set.page == FOLDERS_EDIT)) &&
        !amui_set_leaves()) {
        return;
    }
    if (what == -DV_INFO_TOP_CLOSE ||
        (what == -DV_INFO_TOP_BACK &&
         (amui.set.page == 0 || amui.set.page == MANAGE_MAIN ||
          told_is_page(amui.set.page) || amui.set.page == SAVES_PAGE ||
          (walls_is_page(amui.set.page) &&
           walls_back(amui.set.page) < 0) ||
          (manage_is_page(amui.set.page) &&
           manage_back(amui.set.page) == 0) ||
          told_is_page(amui.set.page) ||
          (sharing_is_page(amui.set.page) &&
           sharing_back(amui.set.page) == 0)))) {
        amui_set_close();
        return;
    }
    if (saves_at(&amui.set, what) != 0) {
        amui.saved_of = what;
        amui_saved_do(AMUI_SAVED_CHAT);
        return;
    }
    if (what >= TOLD_WHO && what <= TOLD_LAST) { /* a person: their chat */
        amui_set_close();
        amui_edit_end();
        amui.busy = 1;
        what = tg_gui_session_told_open(what - TOLD_WHO, stdout);
        amui.busy = 0;
        if (what == 0) {
            amui_opened();
        } else {
            amui_refused(what, "");
        }
        return;
    }
    if (what < 0) {
        keys_leave();
    }
    if (what == -DV_INFO_TOP_BACK) {
        int again = manage_again(amui.set.page); /* other people */

        amui.set.page = manage_is_page(amui.set.page)
                            ? manage_back(amui.set.page)
                        : folders_is_page(amui.set.page)
                            ? folders_back(amui.set.page)
                        : rules_is_page(amui.set.page)
                            ? rules_back(amui.set.page)
                        : sharing_is_page(amui.set.page)
                            ? sharing_back(amui.set.page)
                        : notices_is_page(amui.set.page)
                            ? notices_back()
                        : amui.set.page == LOADS_PAGE
                            ? loads_back()
                        : amui.set.page == ROOM_PAGE
                            ? room_back()
                        : amui.set.page == HABITS_PAGE
                            ? habits_back()
                        : packs_is_page(amui.set.page)
                            ? packs_back()
                        : walls_is_page(amui.set.page)
                            ? walls_back(amui.set.page)
                        : amui.set.page == SETTINGS_TINT ||
                                amui.set.page == SETTINGS_THEME
                            ? amui.set.tint_from
                            : account_back(amui.set.page);
        amui_data(amui.set_view)->scroll = amui_set_was(amui.set.page);
        amui_set_show();
        if (again) {
            amui_set_read();
        }
        return;
    }
    switch (settings_do(&amui.set, s, what)) {
    case SETTINGS_CHOOSE:
        amui_set_choices();
        return;
    case SETTINGS_QUICK:
        amui_set_quick();
        return;
    case SETTINGS_READ:
        amui_data(amui.set_view)->scroll = 0;
        amui_set_show();
        amui_set_read();
        return;
    case SETTINGS_ASK:
        if (secret_is(amui.set.id)) {
            int pick = amui_set_ask();
            const char *mailed;

            if (pick > 0) {
                amui.busy = 1;
                settings_choose(&amui.set, s, pick - 1);
                amui.busy = 0;
            }
            mailed = secret_mailed();
            if (mailed != 0) {
                tg_gui_window_copy(amui_mailed, sizeof(amui_mailed), mailed);
                amui_set_close();
                amui_form_open(AMUI_FORM_RECOVER);
                return;
            }
            break;
        }
        if (amui_set_ask() == 1) {
            amui.busy = 1;
            if (rules_is_page(amui.set.page)) {
                rules_choose(&amui.set, s);
            } else if (notices_is_page(amui.set.page)) {
                notices_choose(&amui.set, s, -1);
            } else {
                account_choose(&amui.set, s, -1);
            }
            amui.busy = 0;
        }
        break;
    case SETTINGS_PROFILE:
        amui_set_close();
        amui_form_open(AMUI_FORM_PROFILE);
        return;
    case SETTINGS_CODE:
        amui_set_close();
        amui_form_open(AMUI_FORM_LOCK);
        return;
    case SETTINGS_SECRET:
        amui_set_close();
        amui_form_open(tg_gui_session_password()->email_pattern[0] != '\0'
                           ? AMUI_FORM_MAILED
                           : AMUI_FORM_SECRET);
        return;
    case SETTINGS_MAIL:
        amui_set_close();
        amui_form_open(AMUI_FORM_LOGMAIL);
        return;
    case SETTINGS_DEVICE:
    case SETTINGS_PAYMENT:
        amui_set_close();
        amui_form_open(what == ACCOUNT_NAMED ? AMUI_FORM_DEVICE
                                             : AMUI_FORM_PAYMENT);
        return;
    case SETTINGS_FACE:
        amui_set_face(0);
        break;
    case SETTINGS_LISTEN:
        (void)tg_notify_sound_play(s->notify_sound);
        break;
    case SETTINGS_RELOAD:
        amui_set_show();
        amui.busy = 1;
        if (tg_gui_session_is_open()) {
            (void)tg_gui_session_reload_chat_list(stdout);
        }
        amui.busy = 0;
        break;
    case SETTINGS_FILE:
        amui_set_file(what);
        break;
    case SETTINGS_TINTED:
        amui_theme_set(amui.set.theme); /* all of it again */
        amui_grounds(amui.set_view);
        break;
    case SETTINGS_COPY:
        amui_toast(tg_gui_clip_write_text(trail_text())
                       ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                       : TG_STR(MSG_ST_COPY_FAILED));
        break;
    case SETTINGS_LEFT:
        amui_look_save();
        amui_tongue();
        break;
    case SETTINGS_SHOWN:
        amui_look_pictures();
        amui_look_save();
        amui_redraw_all();
        break;
    case SETTINGS_TOLD:
        amui_look_save();
        amui.told.strip.x = 0;
        amui_tales_shown(dv_list_row_y(amui.state, 0));
        break;
    case SETTINGS_TURN:
        amui.beacon = !amui.beacon;
        amui.set.beacon = 1 + amui.beacon;
        amui_look_save();
        break;
    case SETTINGS_DRAWER:
        amui_set_drawer();
        break;
    case SETTINGS_LANGUAGE:
        amui_set_language();
        break;
    case SETTINGS_LOOK:
        amui_set_look();
        break;
    case SETTINGS_CLEAR:
        if (!tg_gui_photo_disk_cache.clear_pending &&
            amui_ask(amui.prefs, room_name(room_which()),
                     TG_STR(MSG_RQ_CLEAR_PICTURES), TG_STR(MSG_RQ_YES_NO),
                     1) == 1) {
            /* what this paints is in sight and stays */
            amui.cleared = dv_pictures_now();
            amui.clears = room_which();
            amui_redraw_all();
            tg_gui_photo_cache_request_clear(s, 0);
            s->status[0] = '\0';
        }
        break;
    default:
        if (what >= SETTINGS_PAGE) {
            amui_data(amui.set_view)->scroll = 0;
        }
        break;
    }
    amui_set_show();
    amui_set_say(s->status);
}

/* What was pressed in the box, or (0) the files are there to show. */
/* One of the files is not to go after all. */
static void amui_box_drop(int k)
{
    int photos = amui.send.compress != 0;

    if (k < 0 || k >= tg_gui_sendq.count || tg_gui_sendq.count < 2) {
        return;
    }
    --tg_gui_sendq.count;
    memmove(tg_gui_sendq.path[k], tg_gui_sendq.path[k + 1],
            (size_t)(tg_gui_sendq.count - k) * sizeof(tg_gui_sendq.path[0]));
    amui_box_files(0);
    if (!photos) { /* what is left may be photos: as files still */
        amui.send.on = 0;
    }
}

#define AMUI_PINNED_LIST 1
#define AMUI_PINNED_THIS 2
#define AMUI_PINNED_ALL 3

/* What can be done with what is pinned, from its strip. */
static void amui_pinned_menu(void)
{
    amui_popup_close();
    if (amui.busy || amui.state->pinned_id == 0UL) {
        return;
    }
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_PINNED_LIST, DV_ICON_PIN,
                   TG_STR(MSG_W_MENU_PINNED_LIST));
    amui_chat_item(AMUI_PINNED_THIS, DV_ICON_UNPIN, TG_STR(MSG_G_UNPIN));
    if (amui.state->pinned_count > 1) {
        amui_chat_item(AMUI_PINNED_ALL, DV_ICON_DELETE,
                       TG_STR(MSG_M_UNPIN_ALL));
    }
    amui.popup_what = AMUI_POPUP_PINNED;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_pinned_do(int what)
{
    char why[AMUI_WHY];
    int rc;

    if (what == AMUI_PINNED_LIST) {
        amui_side_view(COLUMN_PINS);
        return;
    }
    if (amui.busy || amui.state->pinned_id == 0UL ||
        (what == AMUI_PINNED_ALL &&
         amui_ask(amui.window, TG_STR(MSG_M_UNPIN_ALL),
                  TG_STR(MSG_M_UNPIN_ALL_ASK), TG_STR(MSG_M_UNPIN_ANSWERS),
                  1) != 1)) {
        return;
    }
    why[0] = '\0';
    amui.busy = 1;
    rc = what == AMUI_PINNED_ALL
             ? tg_gui_session_unpin_all(why, sizeof(why), stdout)
             : tg_gui_session_pin_message(amui.state->pinned_id, 0, why,
                                          sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc, why);
    }
    amui_pin();
    amui_changed();
}

static void amui_timer_menu(void)
{
    int k;

    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; k < 5; ++k) {
        amui_chat_item(k + 1, amui.send_ttl == amui_timer_times[k]
                                  ? DV_ICON_CHECK : -1,
                       amui_timer_name(amui_timer_times[k]));
    }
    amui.popup_what = AMUI_POPUP_TIMER;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_timer_do(int what)
{
    if (amui.box != 0 && what >= 1 && what <= 5) {
        amui.send_ttl = amui_timer_times[what - 1];
        amui_box_fill();
        amui_sized(amui.box);
    }
}

static void amui_box_do(int what)
{
    if (what == 0) {
        amui_box_show();
    } else if (amui.box == 0) {
        return;
    } else if (what == DV_SEND_GO) {
        amui_box_go();
    } else if (what == DV_SEND_CANCEL) {
        tg_gui_sendq.count = 0;
        amui_box_close();
    } else if (what == DV_SEND_EDIT) {
        amui_box_edit();
    } else if (what == DV_SEND_TIMER) {
        amui_timer_menu();
    } else if (amui.swapping == DV_SWAP_SEEN && amui_swap() != 0 &&
               amui_in_album(amui_swap())) {
        ; /* it stays a photo among the others */
    } else {
        if (what >= DV_SEND_REMOVE) {
            amui_box_drop(what - DV_SEND_REMOVE);
        } else if (what == DV_SEND_GROUP) {
            amui.send.group_on = !amui.send.group_on;
        } else if (what == DV_SEND_COVER) {
            amui.send.cover_on = !amui.send.cover_on;
        } else if (what == DV_SEND_OVER) {
            amui.send.over_on = !amui.send.over_on;
        } else {
            amui.send.on = !amui.send.on;
        }
        amui_box_fill();
        amui_sized(amui.box);
    }
}

/* ---- A file on its way ---- */

/* "42%  310 KB/s", the speed over the last few seconds. */
static void amui_upload_words(unsigned long done, unsigned long total)
{
    unsigned long bytes = tg_gui_session_transfer_bytes();
    unsigned long percent = total == 0UL        ? 0UL
                            : done <= 42949672UL ? done * 100UL / total
                                                 : done / (total / 100UL);
    time_t now = time(0);
    char title[sizeof(amui.upload_title)];
    char text[sizeof(amui.upload_text)];

    percent = percent > 100UL ? 100UL : percent;
    if (amui.rate_at == (time_t)0 || bytes < amui.rate_from) {
        amui.rate_at = now;
        amui.rate_from = bytes;
    } else if (now >= amui.rate_at + 3) {
        amui.rate = (bytes - amui.rate_from) /
                    ((unsigned long)(now - amui.rate_at) * 1024UL);
        amui.rate_at = now;
        amui.rate_from = bytes;
    }
    /* one of several says so itself: "2/3 name" */
    sprintf(title, "%.60s", tg_gui_frontend_transfer_name());
    if (tg_gui_session_transfer_retrying()) {
        tg_gui_window_copy(text, sizeof(text), TG_STR(MSG_ST_LINK_RETRY));
    } else if (amui.rate > 0UL) {
        sprintf(text, "%lu%%  %lu KB/s", percent, amui.rate);
    } else {
        sprintf(text, "%lu%%", percent);
    }
    if (strcmp(title, amui.upload_title) != 0 ||
        strcmp(text, amui.upload_text) != 0) {
        strcpy(amui.upload_title, title);
        strcpy(amui.upload_text, text);
        amui.upload_done = (int)percent;
        amui_redraw(amui.upload);
    }
}

/* How far an export is, in the same strip; a file that goes up comes
   first there. */
static void amui_export_show(void)
{
    char title[sizeof(amui.upload_title)];
    char text[sizeof(amui.upload_text)];
    int percent = export_percent();

    if (tg_gui_session_transfer_busy() == 2) {
        return;
    }
    tg_locale_format(title, sizeof(title), TG_STR(MSG_ST_EXPORTING_LU),
                     export_count());
    sprintf(text, "%d%%", percent);
    if (!amui.upload_on || strcmp(title, amui.upload_title) != 0 ||
        strcmp(text, amui.upload_text) != 0) {
        strcpy(amui.upload_title, title);
        strcpy(amui.upload_text, text);
        amui.upload_done = percent;
        amui_upload_show(1);
    }
}

/* It ended as `how` says; what was written stays. */
static void amui_export_over(int how)
{
    char line[TG_GUI_STATUS_MAX];
    unsigned long count = export_count();
    int bad = export_end();

    if (tg_gui_session_transfer_busy() != 2) {
        amui_upload_show(0);
    }
    if (how == EXPORT_DONE && !bad) {
        tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_EXPORTED_LU),
                         count);
        amui_toast(line);
    } else {
        amui_toast(how == EXPORT_FAILED || bad
                       ? TG_STR(MSG_ST_EXPORT_NO_ROOM)
                   : how == EXPORT_CUT
                       ? TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM)
                       : TG_STR(MSG_ST_EXPORT_STOPPED));
    }
}

/* A page of an export, or its next file, when nothing else waits. */
static void amui_export_step(void)
{
    int rc;

    if (!export_on() || amui.busy || rec_on() || amui.wanted.count > 0 ||
        amui_stats_asks() || /* they cannot be read while a file moves */
        tg_gui_session_transfer_busy() || !tg_gui_session_is_open()) {
        return;
    }
    amui.busy = 1;
    rc = export_step((unsigned long)time(0), stdout);
    amui.busy = 0;
    if (rc == EXPORT_RUNS || rc == EXPORT_MOVES) {
        amui_export_show();
    } else {
        amui_export_over(rc);
    }
}

/* One piece more; called between one event and the next. */
static void amui_upload_step(void)
{
    tg_gui_state *s = amui.state;
    unsigned long done = 0UL;
    unsigned long total = 0UL;
    int dir = tg_gui_session_transfer_busy();
    char saved[160];
    int rc;

    amui.busy = 1;
    tg_net_set_idle(cine_film() != 0 ? amui_cine_idle : 0);
    rc = tg_gui_session_transfer_step(&done, &total);
    tg_net_set_idle(0);
    if (rc) {
        amui.busy = 0;
        amui_early_beat();
        if (dir == 1 && amui.tale_moves) {
            amui_tale_moved(done, total);
        } else if (dir == 1 && amui.song_moves) {
            amui_page_moved(done, total);
            amui_tune_beat();
        } else if (dir == 1 && export_moves()) {
            ; /* a message more is all it shows */
        } else if (dir == 1) { /* drawn at the next beat */
            amui.wanted.done = done;
            amui.wanted.total = total;
            amui.files_moved = 1;
        } else {
            amui_upload_words(done, total);
        }
        return;
    }
    rc = tg_gui_session_transfer_end(saved, sizeof(saved));
    if (dir == 1 && amui.tale_moves) {
        amui_tale_over(rc, saved);
        amui.busy = 0;
        amui_tale_film();
        amui_files_next();
        return;
    }
    if (dir == 1 && amui.song_moves) {
        amui_page_over(rc, saved);
        amui.busy = 0;
        amui_files_next();
        return;
    }
    if (dir == 1 && export_moves()) {
        export_file_over(rc, tg_gui_session_last_transfer_error());
        amui.busy = 0;
        amui_files_next(); /* what was asked for by hand first */
        amui_export_step();
        return;
    }
    if (dir == 1 && files_shown_moves(&amui.wanted)) {
        if (rc == 0 && amui.wanted.item[0].most == 0UL) {
            tg_gui_window_photo_cache_file_changed(saved);
        } else if (rc != 0) {
            amui.gif_no[amui.gif_no_at++ % AMUI_NO] =
                amui.wanted.item[0].file.msg_id;
        }
        (void)files_ended(&amui.wanted, s, rc, saved);
        amui.busy = 0;
        amui_files_show(1);
        amui_files_next();
        return;
    }
    tg_gui_frontend_transfer_name_set("");
    if (dir == 2 && amui.voice_up) {
        amui.voice_up = 0;
        (void)remove(AMUI_VOICE_FILE);
    }
    amui.rate_at = (time_t)0;
    if (dir == 1) {
        unsigned long id =
            amui.wanted.count > 0 ? amui.wanted.item[0].file.msg_id : 0UL;
        int heard = amui_tune_over(id, rc == 0) ||
                    amui_early_over(id, rc == 0, saved);
        int play = files_ended(&amui.wanted, s, rc, saved) && !heard;

        if (rc == 0 && tune_message() == id && id != 0UL) {
            tg_gui_window_copy(amui.heard_path, sizeof(amui.heard_path),
                               saved);
        }
        amui_files_show(1);
        if (play) {
            amui_hear(id, saved);
        } else {
            amui_toast(s->status);
        }
        amui.busy = 0;
        amui_files_next();
        return;
    }
    if (dir == 2 && tg_gui_rexx_file_ended(rc)) {
        /* a script's: the script says how it went */
    } else if (dir == 2 && tg_gui_sendq.count > 0) {
        tg_gui_frontend_sendq_ended(s, rc, &amui_act_ui);
    } else if (dir == 2 && rc == 0 && amui.swap_id != 0UL) {
        files_changed(&amui.wanted, amui.swap_id);
        amui_files_show(1);
        amui_toast(TG_STR(MSG_ST_FILE_REPLACED));
        amui_changed();
    } else {
        tg_gui_frontend_transfer_line(s, dir, rc, saved);
        amui_toast(s->status);
    }
    amui.busy = 0;
    if (!tg_gui_session_transfer_busy()) {
        amui_upload_show(0);
        tg_gui_session_upload_how(0, 0UL);
        if (rc == 0 && amui.swap_id == 0UL) {
            amui_data(amui.chat)->scroll = 0;
        }
        amui.swap_id = 0UL;
        amui.beats = AMUI_TICK_BEATS; /* a look at what arrived, now */
    }
}

/* ---- A box with fields to fill ---- */

static Object *amui_field(const char *background, const char *hint);
static Object *amui_form_row(int k, const char *hint, const char *text,
                             int most, int mark);
static Object *amui_form_window(void);

/* What a request came to: 0 done, 1 or -2 Telegram's refusal, else no
   answer. */
static void amui_told(int rc, const char *why, const char *done)
{
    char line[TG_GUI_STATUS_MAX];

    if (rc == 1 || rc == -2) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        amui_toast(line);
    } else {
        amui_toast(rc == 0 ? done : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

static const char *amui_form_text(int k)
{
    const char *typed = 0;

    GetAttr(MUIA_Textinput_Contents, amui.form.field[k], (ULONG *)&typed);
    while (typed != 0 && *typed == ' ') {
        ++typed;
    }
    return typed != 0 ? typed : "";
}

/* A password as it was typed, spaces and all. */
static void amui_form_secret(char *out, unsigned long size, int k)
{
    const char *typed = 0;

    GetAttr(MUIA_Textinput_Contents, amui.form.field[k], (ULONG *)&typed);
    tg_gui_window_copy(out, size, typed != 0 ? typed : "");
}

static void amui_form_row_show(int k, int on)
{
    if (amui.form.shown[k] != on) {
        amui.form.shown[k] = on;
        amui_show_me(amui.form.row[k], on);
    }
}

/* A poll's rows: one answer more than there are, the right one's marks and
   the explanation for a quiz. */
static void amui_form_rows(void)
{
    amui_fields *f = &amui.form;
    int first = f->what == AMUI_FORM_TASKS ? 0 : 1;
    int most = f->what == AMUI_FORM_TASKS ? f->count - 1
                                          : TG_GUI_POLL_NEW_ANSWERS;
    int last = first;
    int k;

    if (f->what != AMUI_FORM_POLL && f->what != AMUI_FORM_TODO &&
        f->what != AMUI_FORM_TASKS) {
        return;
    }
    for (k = first; k <= most; ++k) {
        last = amui_form_text(k)[0] != '\0' ? k : last;
    }
    for (k = first; k <= most; ++k) {
        amui_form_row_show(k, k <= last + 1);
    }
    if (f->what == AMUI_FORM_POLL) {
        amui_form_row_show(TG_GUI_POLL_NEW_ANSWERS + 1, f->look.on[2]);
    }
}

/* The picture of a story, made as long and narrow as they are. */
static const char amui_story[] = "data/tg-story.jpg";
#define AMUI_STORY_W 720
#define AMUI_STORY_H 1280
/* what Telegram takes of a caption */
#define AMUI_STORY_WORDS (tg_gui_session_premium() ? TG_GUI_STORY_WORDS : 200)

static void amui_form_close(void)
{
    Object *box = amui.form.box;

    if (box == 0) {
        return;
    }
    if (amui.form.what == AMUI_FORM_STORY) {
        (void)remove(amui_story);
    }
    memset(&amui.form, 0, sizeof(amui.form));
    SetAttrs(box, MUIA_Window_Open, FALSE, TAG_DONE);
    DoMethod(amui.app, OM_REMMEMBER, (ULONG)box);
    MUI_DisposeObject(box);
    SetAttrs(amui.window, MUIA_Window_Sleep, FALSE, MUIA_Window_Activate,
             TRUE, TAG_DONE);
    amui_activate_own();
}

static void amui_form_bad(const char *text)
{
    amui.form.look.bad = text;
    amui_redraw(amui.form.foot);
}

/* Not done: Telegram's own word when it refused, else that it was not
   reached. */
static void amui_form_refused(int rc, const char *why)
{
    static char line[96];

    if (rc == -2 && why[0] != '\0') {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
        amui_form_bad(line);
    } else {
        amui_form_bad(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
}

/* The poll as it was written. Not sent, it is there the next time. */
static tg_gui_poll_draft amui_poll;
static unsigned int amui_poll_kind; /* what the menu says of it */
static void amui_poll_more(void);
static void amui_form_bad(const char *text);

static void amui_poll_keep(void)
{
    int k;

    tg_gui_window_copy(amui_poll.question, sizeof(amui_poll.question),
                       amui_form_text(0));
    for (k = 0; k < TG_GUI_POLL_NEW_ANSWERS; ++k) {
        tg_gui_window_copy(amui_poll.answers[k],
                           sizeof(amui_poll.answers[k]),
                           amui_form_text(k + 1));
    }
    tg_gui_window_copy(amui_poll.why, sizeof(amui_poll.why),
                       amui_form_text(TG_GUI_POLL_NEW_ANSWERS + 1));
    amui_poll.public_votes = !amui.form.look.on[0];
    amui_poll.multiple = amui.form.look.on[1];
    amui_poll.quiz = amui.form.look.on[2];
    amui_poll.correct = amui.form.right;
}

static tg_gui_export_chat amui_export_chat; /* the one the form is about */
static int amui_export_json;                 /* as it was the last time */

static char amui_bio[600]; /* the account's bio, as it was read */
/* What the first fields held when the box came: one that still does is not
   sent, because a field may show less than Telegram has. */
#define AMUI_WAS 5
static char amui_was[AMUI_WAS][260];
/* The profile's channel in the form: which of those there may be, -1 none,
   AMUI_OWN_SAME = as Telegram has it; and how many there may be, -1 = not
   asked yet. */
#define AMUI_OWN_SAME (-2)
static int amui_owned;
static int amui_owned_n;

static int amui_form_changed(int k)
{
    return strcmp(amui_was[k], amui_form_text(k)) != 0;
}

/* One more row of the box. */
static void amui_form_add(const char *hint, const char *text, int most,
                          int mark)
{
    static char plain[AMUI_FORM_FIELDS][80]; /* without the colon */
    amui_fields *f = &amui.form;
    int k = f->count;
    unsigned long n;

    column_plain(plain[k], sizeof(plain[0]), hint);
    n = (unsigned long)strlen(plain[k]);
    if (n > 0UL && plain[k][n - 1UL] == ':') {
        plain[k][n - 1UL] = '\0';
    }

    f->row[k] = amui_form_row(k, plain[k], text, most, mark);
    f->shown[k] = 1;
    if (f->row[k] != 0) {
        ++f->count;
    }
}

static void amui_form_add_secret(const char *hint)
{
    int k = amui.form.count;

    amui_form_add(hint, "", 127, 0);
    if (amui.form.field[k] != 0) {
        SetAttrs(amui.form.field[k], MUIA_Textinput_Secret, TRUE, TAG_DONE);
    }
}

static void amui_form_check(const char *text, int on)
{
    dv_form *look = &amui.form.look;

    look->check[look->checks] = text;
    look->on[look->checks++] = on;
}

/* What the form shows for the profile's channel. */
static void amui_own_show(void)
{
    const tg_mtproto_profile_more *pm = tg_gui_session_profile_more();
    int k = amui_owned != AMUI_OWN_SAME
                ? amui_owned
                : tg_gui_session_own_channel_at(pm->channel_hi,
                                                pm->channel_lo);
    int none = amui_owned != AMUI_OWN_SAME ||
               (pm->channel_hi == 0UL && pm->channel_lo == 0UL);

    amui.form.look.picked =
        k >= 0 ? tg_gui_session_own_channel(k)
        : amui_owned == AMUI_OWN_SAME && !pm->channel_known
            ? TG_STR(MSG_W_PROFILE_UNREAD)
        : none ? TG_STR(MSG_W_PROFILE_NONE)
               : TG_STR(MSG_W_PROFILE_OTHER_CHANNEL);
}

static int amui_own_read(char *why, unsigned long size)
{
    int busy = amui.busy;

    amui.busy = 1;
    amui_owned_n = tg_gui_session_own_channels(why, size, stdout);
    amui.busy = busy;
    return amui_owned_n;
}

/* The menu of the channels the profile may show. */
static void amui_own_menu(void)
{
    const tg_mtproto_profile_more *pm = tg_gui_session_profile_more();
    char why[AMUI_WHY];
    int now;
    int k;

    if (amui_owned_n < 0 && amui_own_read(why, sizeof(why)) < 0) {
        amui_form_refused(amui_owned_n, why);
        amui_owned_n = -1;
        return;
    }
    amui_own_show();
    now = amui_owned != AMUI_OWN_SAME
              ? amui_owned
              : tg_gui_session_own_channel_at(pm->channel_hi,
                                              pm->channel_lo);
    if (amui_owned_n == 0 && pm->channel_hi == 0UL && pm->channel_lo == 0UL) {
        amui_form_bad(TG_STR(MSG_ST_NO_CHANNEL_OF_YOURS));
        return;
    }
    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(1, now < 0 ? DV_ICON_CHECK : -1,
                   TG_STR(MSG_W_PROFILE_NONE));
    for (k = 0; k < amui_owned_n && k + 1 < DV_POPUP_MAX; ++k) {
        amui_chat_item(k + 2, now == k ? DV_ICON_CHECK : -1,
                       tg_gui_session_own_channel(k));
    }
    amui.popup_what = AMUI_POPUP_OWN;
    amui.popup_left = 0;
    amui_popup_show();
}

/* One of that menu, from 1. */
static void amui_own_do(int what)
{
    const tg_mtproto_profile_more *pm = tg_gui_session_profile_more();
    int k;

    if (amui.form.what != AMUI_FORM_PROFILE || amui.form.box == 0) {
        return;
    }
    amui_owned = what - 2;
    k = tg_gui_session_own_channel_at(pm->channel_hi, pm->channel_lo);
    if (pm->channel_known && amui_owned == k &&
        (k >= 0 || (pm->channel_hi == 0UL && pm->channel_lo == 0UL))) {
        amui_owned = AMUI_OWN_SAME; /* nothing to send */
    }
    amui_own_show();
    amui_form_bad(0);
}

/* What else the new poll is, its menu, and one of that menu. */
static void amui_poll_more(void)
{
    static char text[64];
    char time[40];
    int n = ((amui_poll_kind & TG_MTPROTO_POLL_NEW_ADD) != 0U) +
            ((amui_poll_kind & TG_MTPROTO_POLL_NEW_FINAL) != 0U) +
            ((amui_poll_kind & TG_MTPROTO_POLL_NEW_SHUFFLE) != 0U) +
            ((amui_poll_kind & TG_MTPROTO_POLL_NEW_HIDE) != 0U);

    text[0] = '\0';
    if (amui_poll_kind >> 8 != 0U) {
        tg_mtproto_period_text(time, sizeof(time), amui_poll_kind >> 8);
        tg_gui_driver_text_from_utf8(text, 48UL, time);
    }
    if (n > 0) {
        sprintf(text + strlen(text), "%s+%d", text[0] != '\0' ? "  " : "", n);
    }
    amui.form.look.pick = TG_STR(MSG_M_POLL_MORE);
    amui.form.look.picked = text[0] != '\0' ? text : "...";
}

static const unsigned int amui_poll_times[] = {0U,     3600U,  10800U,
                                               28800U, 86400U, 259200U};

static void amui_poll_menu(void)
{
    char time[40];
    char shown[48];
    int k;

    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (!amui.form.look.on[2]) { /* a quiz is as it is */
        amui_chat_item(1, amui_poll_kind & TG_MTPROTO_POLL_NEW_ADD
                              ? DV_ICON_CHECK : -1,
                       TG_STR(MSG_M_POLL_ADD));
        amui_chat_item(2, amui_poll_kind & TG_MTPROTO_POLL_NEW_FINAL
                              ? -1 : DV_ICON_CHECK,
                       TG_STR(MSG_M_POLL_KEEP));
    }
    amui_chat_item(3, amui_poll_kind & TG_MTPROTO_POLL_NEW_SHUFFLE
                          ? DV_ICON_CHECK : -1,
                   TG_STR(MSG_M_POLL_SHUFFLE));
    for (k = 0; k < 6; ++k) {
        tg_mtproto_period_text(time, sizeof(time),
                               (unsigned long)amui_poll_times[k]);
        tg_gui_driver_text_from_utf8(shown, sizeof(shown), time);
        amui_chat_item(10 + k, amui_poll_kind >> 8 == amui_poll_times[k]
                                   ? DV_ICON_CHECK : -1,
                       k == 0 ? TG_STR(MSG_M_POLL_OPEN) : shown);
        amui.actions.item[amui.actions.count - 1].apart = k == 0;
    }
    if (amui_poll_kind >> 8 != 0U) {
        amui_chat_item(4, amui_poll_kind & TG_MTPROTO_POLL_NEW_HIDE
                              ? DV_ICON_CHECK : -1,
                       TG_STR(MSG_M_POLL_HIDE));
        amui.actions.item[amui.actions.count - 1].apart = 1;
    }
    amui.popup_what = AMUI_POPUP_POLL;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_poll_do(int what)
{
    if (amui.form.what != AMUI_FORM_POLL || amui.form.box == 0) {
        return;
    }
    if (what >= 10) {
        amui_poll_kind = (amui_poll_kind & 0xffU) |
                         TG_MTPROTO_POLL_NEW_ENDS(amui_poll_times[what - 10]);
        if (what == 10) {
            amui_poll_kind &= ~TG_MTPROTO_POLL_NEW_HIDE;
        }
    } else {
        amui_poll_kind ^= what == 1   ? TG_MTPROTO_POLL_NEW_ADD
                          : what == 2 ? TG_MTPROTO_POLL_NEW_FINAL
                          : what == 3 ? TG_MTPROTO_POLL_NEW_SHUFFLE
                                      : TG_MTPROTO_POLL_NEW_HIDE;
    }
    if (amui_poll_kind & TG_MTPROTO_POLL_NEW_ADD) {
        amui.form.look.on[0] = 0; /* who adds one is told */
    }
    amui_poll_more();
    amui_form_bad(0);
}

/* The form's format, and its menu. */
static void amui_export_picked(void)
{
    amui.form.look.pick = TG_STR(MSG_M_EXPORT_FORMAT);
    amui.form.look.picked = amui_export_json ? TG_STR(MSG_M_EXPORT_JSON)
                                             : TG_STR(MSG_M_EXPORT_HTML);
}

static void amui_export_menu(void)
{
    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(1, amui_export_json ? -1 : DV_ICON_CHECK,
                   TG_STR(MSG_M_EXPORT_HTML));
    amui_chat_item(2, amui_export_json ? DV_ICON_CHECK : -1,
                   TG_STR(MSG_M_EXPORT_JSON));
    amui.popup_what = AMUI_POPUP_EXPORT;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_export_do(int what)
{
    if (amui.form.what == AMUI_FORM_EXPORT && amui.form.box != 0) {
        amui_export_json = what == 2;
        amui_export_picked();
        amui_form_bad(0);
    }
}

/* The day in field k, the one after with `next`, as Telegram counts: 0 =
   none is written, 1 = when it begins in `at`, -1 = that is no day. */
static int amui_export_day(int k, int next, unsigned long *at)
{
    int y;
    int m;
    int d;
    int rc = account_birthday(amui_form_text(k),
                              DV_DAY_OF(tg_gui_session_display_now()), &d, &m,
                              &y);

    *at = 0UL;
    if (rc <= 0) {
        return rc;
    }
    if (y < 2000) { /* the year has to be there */
        return -1;
    }
    dv_date_of(dv_date_day(y, m, d) + (next ? 1UL : 0UL), &y, &m, &d);
    *at = tg_gui_session_day_begins(y, m, d);
    return 1;
}

/* Where to, and it begins. */
static void amui_form_export(void)
{
    static char path[EXPORT_PATH];
    export_want want;
    const char *p;
    unsigned long most = 0UL;
    int k;

    memset(&want, 0, sizeof(want));
    for (p = amui_form_text(0); *p >= '0' && *p <= '9' && most < 1000UL;
         ++p) {
        most = most * 10UL + (unsigned long)(*p - '0');
    }
    if (*p != '\0' && *p != ' ') {
        amui_form_bad(TG_STR(MSG_M_EXPORT_MOST));
        return;
    }
    want.most = most >= 512UL ? 0UL : most * 1048576UL;
    if (amui_export_day(1, 0, &want.since) < 0 ||
        amui_export_day(2, 1, &want.until) < 0 ||
        (want.until != 0UL && want.until <= want.since)) {
        amui_form_bad(TG_STR(MSG_ST_EXPORT_DATE));
        return;
    }
    for (k = 0; k < EXPORT_KINDS; ++k) {
        want.media[k] = amui.form.look.on[k];
    }
    want.json = amui_export_json;
    tg_gui_window_copy(path, sizeof(path), tg_gui_session_download_dir());
    if (!amui_ask_path(TG_STR(MSG_M_EXPORT), path, sizeof(path), 1)) {
        return;
    }
    if (export_begin(&amui_export_chat, &want, path) != 0) {
        amui_form_bad(TG_STR(MSG_ST_EXPORT_NO_ROOM));
        return;
    }
    amui_form_close();
    amui_export_show();
}

/* A box for a proxy: there may be no session without one. */
static int amui_form_proxy(int what)
{
    return what >= AMUI_FORM_SOCKS5 && what <= AMUI_FORM_MTPROTO;
}

static void amui_proxy_fields(void)
{
    amui_fields *f = &amui.form;
    int kind = f->what - AMUI_FORM_SOCKS5 + TG_PROXY_SOCKS5;
    const tg_proxy *p = tg_proxy_at(amui.proxy_of);
    char port[8];
    char secret[35];

    port[0] = secret[0] = '\0';
    if (p != 0) {
        sprintf(port, "%u", p->port & 0xffffU);
    }
    f->look.title = proxies_kind(kind);
    f->look.go = TG_STR(MSG_W_SAVE);
    amui_form_add(TG_STR(MSG_M_PROXY_SERVER), p != 0 ? p->host : "",
                  TG_PROXY_TEXT_MAX - 1, 0);
    amui_form_add(TG_STR(MSG_M_PROXY_PORT), port, 6, 0);
    if (kind == TG_PROXY_MTPROTO) {
        if (p != 0) {
            tg_proxy_write_secret(p, secret);
        }
        amui_form_add(TG_STR(MSG_M_PROXY_SECRET), secret,
                      2 * TG_PROXY_TEXT_MAX - 1, 0);
        return;
    }
    amui_form_add(TG_STR(MSG_W_PF_USERNAME), p != 0 ? p->user : "",
                  TG_PROXY_TEXT_MAX - 1, 0);
    amui_form_add_secret(TG_STR(MSG_W_FIELD_PASSWORD));
    if (p != 0 && f->count == 4) {
        SetAttrs(f->field[3], MUIA_Textinput_Contents, (ULONG)p->pass,
                 TAG_DONE);
    }
}

static void amui_form_open(int what)
{
    char born[16];
    static char asked[TG_GUI_NAME_MAX + 160];
    static char first[132];
    static char last[96];
    static char title[64];
    static char hints[TG_GUI_POLL_NEW_ANSWERS][32];
    static char note[160];
    static tg_gui_page page; /* of a contact, for what is noted of them */
    const tg_mtproto_password_more *pm = tg_gui_session_password();
    const tg_mtproto_profile_more *more = tg_gui_session_profile_more();
    amui_fields *f = &amui.form;
    ULONG open = 0;
    int contact = 0;
    int k;

    if (f->box != 0 || amui.box != 0 || amui.dates != 0 || amui.prefs != 0 ||
        amui.busy ||
        (!tg_gui_session_is_open() && !amui_form_proxy(what))) {
        return;
    }
    amui_popup_close();
    if (what == AMUI_FORM_CONTACT) {
        amui.busy = 1;
        contact = tg_gui_session_contact_get(amui.about.peer, first,
                                             sizeof(first), last,
                                             sizeof(last), stdout);
        page.more = 0;
        if (contact >= 0) {
            (void)tg_gui_session_page(amui.about.peer, &page, stdout);
        }
        amui.busy = 0;
        if (contact < 0) {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
            return;
        }
    }
    if (what == AMUI_FORM_EXPORT) {
        if (export_on()) { /* one at a time */
            amui_toast(TG_STR(MSG_ST_A_TRANSFER_IS_ALREADY_RUNNING));
            return;
        }
        amui.busy = 1;
        k = tg_gui_session_export_open(amui.about.peer, &amui_export_chat,
                                       stdout);
        amui.busy = 0;
        if (k != 0) {
            amui_toast(k == -2 ? TG_STR(MSG_ST_EXPORT_PROTECTED)
                               : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
            return;
        }
    }
    if (what == AMUI_FORM_EDIT) {
        amui.busy = 1;
        k = tg_gui_session_chat_about(amui.about.peer, amui_bio,
                                      sizeof(amui_bio), stdout);
        contact = tg_gui_session_chat_can_edit(amui.about.peer, first,
                                               sizeof(first));
        amui.busy = 0;
        if (k != 0) {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
            return;
        }
        tg_gui_window_copy(last, sizeof(last), first);
    }
    if (what == AMUI_FORM_PROFILE) {
        amui.busy = 1;
        k = tg_gui_session_profile(first, sizeof(first), last, sizeof(last),
                                   amui_bio, sizeof(amui_bio), stdout);
        amui.busy = 0;
        if (k != 0) {
            amui_toast(TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
            return;
        }
        amui_owned = AMUI_OWN_SAME;
        amui_owned_n = -1;
        if (more->channel_known &&
            (more->channel_hi != 0UL || more->channel_lo != 0UL)) {
            char why[AMUI_WHY];

            (void)amui_own_read(why, sizeof(why)); /* for its name */
        }
    }
    memset(f, 0, sizeof(*f));
    f->what = what;
    f->peer = amui.about.peer;
    f->look.cancel = TG_STR(MSG_W_CANCEL);
    f->look.go = TG_STR(MSG_G_SEND);
    switch (what) {
    case AMUI_FORM_GROUP:
    case AMUI_FORM_CHANNEL:
        f->look.title = what == AMUI_FORM_GROUP ? TG_STR(MSG_W_NEW_GROUP)
                                                : TG_STR(MSG_W_NEW_CHANNEL);
        f->look.go = TG_STR(MSG_W_CREATE);
        amui_form_add(TG_STR(MSG_W_NAME_FIELD), "", 128, 0);
        amui_form_add(TG_STR(MSG_W_ABOUT_FIELD), "", 255, 0);
        break;
    case AMUI_FORM_CONTACT:
        f->look.title = contact ? AMUI_TEXT_EDIT_CONTACT
                                : AMUI_TEXT_ADD_CONTACT;
        f->look.go = contact ? TG_STR(MSG_W_RENAME) : TG_STR(MSG_W_ADD);
        amui_form_add(TG_STR(MSG_W_FIRST_NAME), first, 64, 0);
        amui_form_add(TG_STR(MSG_W_LAST_NAME), last, 64, 0);
        if (page.more) {
            amui_form_add(TG_STR(MSG_X_NOTE_YOURS), page.note, 128, 0);
        }
        if (!contact) {
            amui_form_check(AMUI_TEXT_SHARE_PHONE, 0);
        }
        break;
    case AMUI_FORM_EDIT:
        f->look.title = contact == 2 ? AMUI_TEXT_EDIT_CHANNEL
                                     : AMUI_TEXT_EDIT_GROUP;
        f->look.go = TG_STR(MSG_W_SAVE);
        amui_form_add(TG_STR(MSG_W_NAME_FIELD), first, 128, 0);
        amui_form_add(TG_STR(MSG_W_ABOUT_FIELD), amui_bio, 255, 0);
        break;
    case AMUI_FORM_PROFILE:
        f->look.title = TG_STR(MSG_RQ_MY_PROFILE);
        f->look.go = TG_STR(MSG_W_CHANGE);
        amui_form_add(TG_STR(MSG_W_FIRST_NAME), first, 64, 0);
        amui_form_add(TG_STR(MSG_W_LAST_NAME), last, 64, 0);
        amui_form_add(TG_STR(MSG_W_PF_USERNAME),
                      more->username, 33, 0);
        amui_form_add(TG_STR(MSG_W_BIO), amui_bio, 140, 0);
        account_birthday_text(born, more->day, more->month, more->year);
        amui_form_add(TG_STR(MSG_X_BIRTHDAY_HINT), born, 10, 0);
        f->look.pick = TG_STR(MSG_W_PF_CHANNEL);
        amui_own_show();
        break;
    case AMUI_FORM_DAYS:
        f->look.title = TG_STR(MSG_X_AUTO_DELETE);
        f->look.go = TG_STR(MSG_W_OK_WORD);
        amui_form_add(TG_STR(MSG_X_DAYS_HINT), "", 3, 0);
        break;
    case AMUI_FORM_DEVICE:
        f->look.title = TG_STR(MSG_X_DEVICE_RENAME);
        f->look.go = TG_STR(MSG_W_SAVE);
        tg_locale_format(note, sizeof(note), TG_STR(MSG_X_DEVICE_NOTE_S),
                         tg_gui_session_device_own());
        f->look.note = note;
        amui_form_add(TG_STR(MSG_W_NAME_FIELD), tg_gui_session_device_name(),
                      TG_GUI_DEVICE_NAME_MAX, 0);
        break;
    case AMUI_FORM_EXPORT:
        f->look.title = TG_STR(MSG_M_EXPORT);
        f->look.go = TG_STR(MSG_W_SAVE);
        amui_form_add(TG_STR(MSG_M_EXPORT_MOST), "8", 4, 0);
        amui_form_add(TG_STR(MSG_M_EXPORT_FROM), "", 10, 0);
        amui_form_add(TG_STR(MSG_M_EXPORT_UNTIL), "", 10, 0);
        amui_export_picked();
        amui_form_check(TG_STR(MSG_W_R_PHOTOS), 1);
        amui_form_check(TG_STR(MSG_W_R_VIDEOS), 0);
        amui_form_check(TG_STR(MSG_W_KIND_VOICE), 0);
        amui_form_check(TG_STR(MSG_W_R_FILES), 0);
        break;
    case AMUI_FORM_PAYMENT:
        f->look.title = TG_STR(MSG_X_PAYMENT);
        f->look.go = TG_STR(MSG_X_CLEAR);
        f->look.note = TG_STR(MSG_X_PAYMENT_NOTE);
        amui_form_check(TG_STR(MSG_X_PAYMENT_CARDS), 1);
        amui_form_check(TG_STR(MSG_X_PAYMENT_PLACES), 1);
        break;
    case AMUI_FORM_SOCKS5:
    case AMUI_FORM_HTTP:
    case AMUI_FORM_MTPROTO:
        amui_proxy_fields();
        break;
    case AMUI_FORM_FOLDER:
        f->look.title = folders_title(FOLDERS_EDIT);
        f->look.go = TG_STR(MSG_W_OK_WORD);
        amui_form_add(AMUI_TEXT_FOLDER_NAME, folders_name(), FOLDERS_TITLE,
                      0);
        break;
    case AMUI_FORM_TOPIC:
        f->look.title = amui.topic != 0UL ? TG_STR(MSG_W_RENAME_TOPIC)
                                          : TG_STR(MSG_W_NEW_TOPIC);
        f->look.go = amui.topic != 0UL ? TG_STR(MSG_W_RENAME)
                                       : TG_STR(MSG_W_CREATE);
        amui_form_add(TG_STR(MSG_W_TOPIC_NAME),
                      amui.topic != 0UL ? amui.row.name : "",
                      AMUI_TOPIC_NAME, 0);
        break;
    case AMUI_FORM_TAG:
        f->look.title = TG_STR(MSG_X_TAG_NAME);
        f->look.go = TG_STR(MSG_W_SAVE);
        amui_form_add(TG_STR(MSG_W_NAME_FIELD), tags_name(&amui.tag),
                      AMUI_TAG_LETTERS + 1, 0);
        break;
    case AMUI_FORM_RANK:
        f->look.title = TG_STR(MSG_G_MEMBER_TAG);
        f->look.note = TG_STR(MSG_M_TAG_NOTE);
        f->look.go = TG_STR(MSG_W_SAVE);
        amui_form_add(TG_STR(MSG_X_TAG_NAME),
                      amui.person < 0 ? amui.about.me.tag
                                      : amui.about.people[amui.person].tag,
                      AMUI_RANK_LETTERS + 1, 0);
        break;
    case AMUI_FORM_COMMUNITY:
        f->look.title = commune_renaming() != 0
                            ? TG_STR(MSG_X_COMMUNITY_RENAME)
                            : TG_STR(MSG_W_NEW_COMMUNITY);
        f->look.go = commune_renaming() != 0 ? TG_STR(MSG_W_SAVE)
                                             : TG_STR(MSG_W_CREATE);
        amui_form_add(TG_STR(MSG_W_NAME_FIELD),
                      commune_renaming() != 0 ? commune_renaming()
                                              : amui.row.name,
                      COMMUNE_NAME, 0);
        break;
    case AMUI_FORM_MANAGE: {
        const char *label;
        const char *text;
        int most;

        f->look.title = manage_form(&label, &text, &most);
        f->look.go = TG_STR(MSG_W_OK_WORD);
        amui_form_add(label, text, most, 0);
        break;
    }
    case AMUI_FORM_LOCK:
        f->look.title = TG_STR(MSG_RQ_PASSCODE);
        f->look.note = TG_STR(MSG_W_PASSCODE_NOTE);
        f->look.go = TG_STR(MSG_W_SAVE);
        if (tg_gui_passcode_is_set()) {
            amui_form_add_secret(TG_STR(MSG_W_PASSCODE_CURRENT));
            amui_form_check(AMUI_TEXT_TAKE_AWAY, 0);
        }
        amui_form_add_secret(TG_STR(MSG_W_PASSCODE_NEW));
        amui_form_add_secret(TG_STR(MSG_W_PASSCODE_REPEAT));
        break;
    case AMUI_FORM_SECRET:
        f->look.title = TG_STR(MSG_RQ_PASSWORD);
        f->look.go = TG_STR(MSG_W_SAVE);
        if (pm->has_password) {
            if (pm->hint[0] != '\0') {
                tg_gui_driver_text_from_utf8(last, sizeof(last), pm->hint);
                tg_locale_format(note, sizeof(note), TG_STR(MSG_W_2FA_HINT_S),
                                 last);
                f->look.note = note;
            }
            amui_form_add_secret(TG_STR(MSG_W_2FA_CURRENT));
            amui_form_check(AMUI_TEXT_TAKE_AWAY, 0);
        }
        amui_form_add_secret(TG_STR(MSG_W_2FA_NEW));
        amui_form_add_secret(TG_STR(MSG_W_2FA_REPEAT));
        amui_form_add(TG_STR(MSG_W_FIELD_HINT), "", 95, 0);
        amui_form_add(TG_STR(MSG_W_2FA_EMAIL_ONLY), "", 95, 0);
        break;
    case AMUI_FORM_MAILED:
        f->look.title = TG_STR(MSG_RQ_PASSWORD);
        f->look.note = TG_STR(MSG_W_2FA_EMAIL_CODE);
        f->look.go = TG_STR(MSG_W_OK_WORD);
        amui_form_add(TG_STR(MSG_W_FIELD_CODE), "", 15, 0);
        break;
    case AMUI_FORM_LOGMAIL:
        f->look.title = TG_STR(MSG_M_LOGIN_MAIL);
        f->look.note = TG_STR(MSG_M_LOGIN_MAIL_NOTE);
        f->look.go = TG_STR(MSG_W_OK_WORD);
        amui_form_add(TG_STR(MSG_M_LOGIN_MAIL_NEW), "", 95, 0);
        break;
    case AMUI_FORM_LOGCODE:
    case AMUI_FORM_RECOVER:
        f->look.title = what == AMUI_FORM_RECOVER ? TG_STR(MSG_RQ_PASSWORD)
                                                  : TG_STR(MSG_M_LOGIN_MAIL);
        f->look.go = TG_STR(MSG_W_OK_WORD);
        tg_locale_format(note, sizeof(note),
                         what == AMUI_FORM_RECOVER
                             ? TG_STR(MSG_M_RECOVER_NOTE_S)
                             : TG_STR(MSG_M_LOGIN_MAIL_CODE_S),
                         amui_mailed);
        f->look.note = note;
        amui_form_add(TG_STR(MSG_W_FIELD_CODE), "", 15, 0);
        break;
    case AMUI_FORM_MUTE:
        f->look.title = TG_STR(MSG_X_MUTE_FOR);
        f->look.note = TG_STR(MSG_X_MUTE_SPAN);
        f->look.go = TG_STR(MSG_RQ_MUTE);
        amui_form_add(TG_STR(MSG_X_DAYS), "", 3, 0);
        amui_form_add(TG_STR(MSG_X_HOURS), "", 4, 0);
        amui_form_add(TG_STR(MSG_X_MINUTES), "", 6, 0);
        break;
    case AMUI_FORM_NUMBER:
    case AMUI_FORM_CARD:
        f->look.title = TG_STR(MSG_W_SEND_A_CONTACT);
        if (what == AMUI_FORM_NUMBER) {
            f->look.title = TG_STR(MSG_X_NEW_CONTACT);
            f->look.go = TG_STR(MSG_W_CREATE);
        }
        amui_form_add(TG_STR(MSG_W_FIRST_NAME), "", TG_GUI_INPUT_NAME_MAX, 0);
        amui_form_add(TG_STR(MSG_W_LAST_NAME), "", TG_GUI_INPUT_NAME_MAX, 0);
        amui_form_add(TG_STR(MSG_W_CONTACT_PHONE_PROMPT), "", 24, 0);
        break;
    case AMUI_FORM_BUSINESS: {
        const business_box *box = business_form();

        f->look.title = box->title;
        f->look.note = box->note;
        f->look.go = box->go;
        for (k = 0; k < box->count; ++k) {
            amui_form_add(box->label[k], box->text[k], box->most[k], 0);
        }
        break;
    }
    case AMUI_FORM_SHOP:
    case AMUI_FORM_PLACE:
        f->look.title = what == AMUI_FORM_SHOP ? TG_STR(MSG_M_BIZ_MAP)
                                               : TG_STR(MSG_W_SEND_A_LOCATION);
        f->look.note = TG_STR(MSG_W_PLACE_NOTE);
        f->look.go = TG_STR(MSG_W_LOG_FIND);
        f->look.credit = PLACES_CREDIT;
        amui_form_add(TG_STR(MSG_G_LOCATION), "", 100, 0);
        break;
    case AMUI_FORM_KEY:
        f->look.title = TG_STR(MSG_RQ_CLOUD_PASSWORD);
        f->look.note = TG_STR(MSG_X_KEY_PASSWORD);
        f->look.go = TG_STR(MSG_M_NEXT);
        amui_form_add_secret(TG_STR(MSG_W_2FA_CURRENT));
        break;
    case AMUI_FORM_GIVE:
        f->look.title = manage_give_name();
        f->look.note = TG_STR(MSG_X_GIVE_PASSWORD);
        f->look.go = TG_STR(MSG_W_CHANGE);
        amui_form_add_secret(TG_STR(MSG_W_2FA_CURRENT));
        break;
    case AMUI_FORM_STORY:
        f->look.title = TG_STR(MSG_M_STORY_NEW);
        f->look.note = TG_STR(MSG_M_STORY_NOTE);
        f->look.go = TG_STR(MSG_M_STORY_POST);
        amui_form_add(TG_STR(MSG_M_CAPTION), "", AMUI_STORY_WORDS, 0);
        amui_form_check(TG_STR(MSG_M_STORY_CONTACTS), 0);
        amui_form_check(TG_STR(MSG_M_STORY_KEEP), 0);
        break;
    case AMUI_FORM_REPORT:
        f->look.title = TG_STR(MSG_X_REPORT);
        f->look.note = TG_STR(MSG_X_REPORT_NOTE);
        f->look.go = TG_STR(MSG_X_REPORT);
        amui_form_add(tg_gui_session_report_now()->optional
                          ? TG_STR(MSG_X_REPORT_MAY)
                          : TG_STR(MSG_X_REPORT_COMMENT),
                      "", TG_GUI_REPORT_COMMENT_MAX - 1, 0);
        break;
    case AMUI_FORM_BLOCK:
        tg_locale_format(first, sizeof(first), TG_STR(MSG_X_BLOCK_S),
                         amui.state->title);
        tg_locale_format(asked, sizeof(asked), TG_STR(MSG_X_BLOCK_ASK_S),
                         amui.state->title);
        f->look.title = first;
        f->look.note = asked;
        f->look.go = TG_STR(MSG_RQ_BLOCK);
        amui_form_check(TG_STR(MSG_X_DELETE_THIS_CHAT), 1);
        if (stranger_reports()) {
            amui_form_check(TG_STR(MSG_X_REPORT_SPAM), 1);
        }
        break;
    case AMUI_FORM_MODERATE:
        f->look.title = TG_STR(MSG_RQ_DELETE_MESSAGE);
        f->look.note = TG_STR(MSG_RQ_DELETE_THIS_MESSAGE_FOR_EVERYONE);
        f->look.go = TG_STR(MSG_G_DELETE);
        amui_form_check(TG_STR(MSG_X_REPORT_SPAM), 0);
        tg_locale_format(first, sizeof(first),
                         TG_STR(MSG_X_DELETE_ALL_FROM_S), amui.moderate_who);
        amui_form_check(first, 0);
        if (amui.moderate_may & TG_GUI_MODERATE_BAN) {
            tg_locale_format(last, sizeof(last), TG_STR(MSG_X_BAN_S),
                             amui.moderate_who);
            amui_form_check(last, 0);
        }
        break;
    case AMUI_FORM_TODO:
        f->look.title = TG_STR(MSG_X_NEW_CHECKLIST);
        f->look.go = TG_STR(MSG_W_CREATE);
        amui_form_add(TG_STR(MSG_X_CHECKLIST_TITLE), "", 32, 0);
        for (k = 0; k < TG_GUI_POLL_NEW_ANSWERS; ++k) {
            sprintf(hints[k], "%.24s %d", TG_STR(MSG_X_CHECKLIST_ITEM),
                    k + 1);
            amui_form_add(hints[k], "", 64, 0);
        }
        amui_form_check(TG_STR(MSG_X_OTHERS_ADD), 1);
        amui_form_check(TG_STR(MSG_X_OTHERS_MARK), 1);
        break;
    case AMUI_FORM_TASKS:
        f->look.title = TG_STR(MSG_X_TASKS_ADD);
        f->look.go = TG_STR(MSG_W_SAVE);
        for (k = 0; k < TG_GUI_POLL_NEW_ANSWERS && k < amui.tasks_room;
             ++k) {
            amui_form_add(TG_STR(MSG_X_CHECKLIST_ITEM), "", 64, 0);
        }
        break;
    case AMUI_FORM_ANSWER:
        f->look.title = TG_STR(MSG_M_POLL_OPTION);
        f->look.go = TG_STR(MSG_W_SAVE);
        amui_form_add(f->look.title, "", TG_GUI_POLL_NEW_ANSWER - 1, 0);
        break;
    default:
        f->look.title = TG_STR(MSG_W_CREATE_POLL);
        f->look.go = TG_STR(MSG_W_CREATE);
        f->right = amui_poll.correct;
        amui_form_add(AMUI_TEXT_QUESTION, amui_poll.question,
                      TG_GUI_POLL_NEW_QUESTION - 1, 0);
        for (k = 0; k < TG_GUI_POLL_NEW_ANSWERS; ++k) {
            sprintf(hints[k], TG_STR(MSG_W_POLL_ANSWER), k + 1);
            amui_form_add(hints[k], amui_poll.answers[k],
                          TG_GUI_POLL_NEW_ANSWER - 1, 1);
        }
        amui_form_add(AMUI_TEXT_WHY, amui_poll.why, TG_GUI_POLL_NEW_WHY - 1,
                      0);
        amui_form_check(AMUI_TEXT_ANONYMOUS, !amui_poll.public_votes);
        amui_form_check(TG_STR(MSG_W_SEVERAL_ANSWERS), amui_poll.multiple);
        amui_form_check(TG_STR(MSG_W_QUIZ), amui_poll.quiz);
        amui_poll_more();
        break;
    }
    column_plain(title, sizeof(title), f->look.title);
    f->look.title = title;
    f->box = amui_form_window();
    if (f->box == 0) {
        memset(f, 0, sizeof(*f));
        return;
    }
    DoMethod(amui.app, OM_ADDMEMBER, (ULONG)f->box);
    for (k = 0; k < AMUI_WAS && k < f->count; ++k) {
        tg_gui_window_copy(amui_was[k], sizeof(amui_was[k]),
                           amui_form_text(k));
    }
    amui_form_rows();
    for (k = 1; k <= TG_GUI_POLL_NEW_ANSWERS && what == AMUI_FORM_POLL; ++k) {
        amui_show_me(f->mark[k], f->look.on[2]);
    }
    SetAttrs(amui.window, MUIA_Window_Sleep, TRUE, TAG_DONE);
    SetAttrs(f->box, MUIA_Window_Open, TRUE, TAG_DONE);
    GetAttr(MUIA_Window_Open, f->box, &open);
    if (!open) {
        amui_form_close();
        return;
    }
    SetAttrs(f->box, MUIA_Window_ActiveObject, (ULONG)f->field[0], TAG_DONE);
}

static void amui_form_new_chat(int broadcast)
{
    static char name[132];
    static char about[256];
    char why[AMUI_WHY];
    int rc;

    tg_gui_window_copy(name, sizeof(name), amui_form_text(0));
    tg_gui_window_copy(about, sizeof(about), amui_form_text(1));
    if (name[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_NAME_FIELD));
        return;
    }
    amui_form_close();
    amui_edit_end();
    amui_toast(broadcast ? TG_STR(MSG_ST_MAKING_THE_CHANNEL)
                         : TG_STR(MSG_ST_MAKING_THE_GROUP));
    amui.busy = 1;
    rc = tg_gui_session_chat_create(broadcast, name, about, why, sizeof(why),
                                    stdout);
    amui.busy = 0;
    if (rc == -2 && strcmp(why, "CHANNELS_TOO_MUCH") == 0) {
        amui_toast(TG_STR(MSG_ST_TOO_MANY_GROUPS));
    } else if (rc < 0) {
        amui_told(rc, why, "");
    } else if (rc > 0) {
        amui_toast(TG_STR(MSG_ST_MADE_NOT_OPENED));
    } else {
        amui_toast("");
        amui.unread = 0;
        amui_opened();
    }
}

/* A group's or channel's name and description, those that changed. */
static void amui_form_edit(void)
{
    static char name[132];
    static char about[256];
    unsigned long peer = amui.form.peer;
    char why[AMUI_WHY];
    int rc = 0;

    tg_gui_window_copy(name, sizeof(name), amui_form_text(0));
    tg_gui_window_copy(about, sizeof(about), amui_form_text(1));
    if (name[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_NAME_FIELD));
        return;
    }
    why[0] = '\0';
    amui.busy = 1;
    if (amui_form_changed(0)) {
        static char was[132]; /* the session keeps what is not Latin-1 */

        (void)tg_gui_session_chat_can_edit(peer, was, sizeof(was));
        rc = tg_gui_session_chat_edit(peer, 1, name, why, sizeof(why),
                                      stdout);
        if (rc == 0 && peer == amui.about.peer) {
            tg_gui_window_copy(amui.state->title, sizeof(amui.state->title),
                               name);
        }
    }
    if (rc == 0 && amui_form_changed(1)) {
        (void)tg_gui_session_chat_about(peer, amui_bio, sizeof(amui_bio),
                                        stdout);
        rc = tg_gui_session_chat_edit(peer, 2, about, why, sizeof(why),
                                      stdout);
    }
    amui.busy = 0;
    if (rc != 0) {
        if (strcmp(why, "CHAT_ADMIN_REQUIRED") == 0 ||
            strcmp(why, "RIGHT_FORBIDDEN") == 0) {
            amui_form_bad(TG_STR(MSG_ST_ONLY_AN_ADMIN_MAY_CHANGE));
        } else if (strcmp(why, "CHAT_ABOUT_TOO_LONG") == 0) {
            amui_form_bad(TG_STR(MSG_ST_DESCRIPTION_TOO_LONG));
        } else {
            amui_form_refused(rc, why);
        }
        return;
    }
    amui_form_close();
    column_forget(&amui.about, amui.about.peer);
    amui.read_beats = 1;
    tg_gui_session_refresh_chats();
    amui_changed();
    amui_set_open(MANAGE_MAIN); /* it was asked there */
}

/* A field of the profile that has gone: not sent again if a later one is
   refused. */
static void amui_form_kept(int k)
{
    tg_gui_window_copy(amui_was[k], sizeof(amui_was[k]), amui_form_text(k));
}

/* The username first: Telegram may not want it, and then nothing has
   changed. */
static void amui_form_profile(void)
{
    static char first[65];
    static char last[65];
    static char about[141];
    char name[34];
    char why[AMUI_WHY];
    const char *typed = amui_form_text(2);
    int day;
    int month;
    int year;
    int born;
    int rc = 0;

    tg_gui_window_copy(first, sizeof(first), amui_form_text(0));
    tg_gui_window_copy(last, sizeof(last), amui_form_text(1));
    tg_gui_window_copy(name, sizeof(name), typed + (typed[0] == '@'));
    tg_gui_window_copy(about, sizeof(about), amui_form_text(3));
    if (first[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_FIRST_NAME));
        return;
    }
    born = amui_form_changed(4);
    if (born && account_birthday(amui_form_text(4),
                                 DV_DAY_OF(tg_gui_session_display_now()), &day,
                                 &month, &year) < 0) {
        amui_form_bad(TG_STR(MSG_ST_BIRTHDAY_INVALID));
        return;
    }
    amui.busy = 1;
    why[0] = '\0';
    if (amui_form_changed(2) &&
        strcmp(name, tg_gui_session_profile_more()->username) != 0) {
        rc = tg_gui_session_profile_change(TG_GUI_PROFILE_USERNAME, 0UL, 0, 0,
                                           name, why, sizeof(why), stdout);
        rc = rc == 1 ? -2 : rc;
        if (rc == 0) {
            amui_form_kept(2);
        }
    }
    if (rc == 0 && (amui_form_changed(0) || amui_form_changed(1) ||
                    amui_form_changed(3))) {
        rc = tg_gui_session_set_profile(amui_form_changed(0) ? first : 0,
                                        amui_form_changed(1) ? last : 0,
                                        amui_form_changed(3) ? about : 0,
                                        stdout);
        if (rc == 0) {
            amui_form_kept(0);
            amui_form_kept(1);
            amui_form_kept(3);
        }
    }
    if (rc == 0 && born) {
        rc = tg_gui_session_profile_change(TG_GUI_PROFILE_BIRTHDAY,
                                           (unsigned long)day, month, year, 0,
                                           why, sizeof(why), stdout);
        rc = rc == 1 ? -2 : rc;
        if (rc == 0) {
            amui_form_kept(4);
        }
    }
    if (rc == 0 && amui_owned != AMUI_OWN_SAME) {
        rc = tg_gui_session_own_channel_set(amui_owned, why, sizeof(why),
                                            stdout);
    }
    amui.busy = 0;
    if (rc != 0) {
        if (strcmp(why, "USERNAME_OCCUPIED") == 0 ||
            strcmp(why, "USERNAME_PURCHASE_AVAILABLE") == 0) {
            amui_form_bad(TG_STR(MSG_ST_USERNAME_TAKEN));
        } else if (strcmp(why, "USERNAME_INVALID") == 0) {
            amui_form_bad(TG_STR(MSG_ST_USERNAME_INVALID));
        } else if (strcmp(why, "BIRTHDAY_INVALID") == 0) {
            amui_form_bad(TG_STR(MSG_ST_BIRTHDAY_INVALID));
        } else if (rc == 3) {
            amui_form_bad(TG_STR(MSG_ST_THE_BIO_IS_TOO_LONG));
        } else {
            amui_form_refused(rc, why);
        }
        return;
    }
    amui_form_close();
    amui.profile_read = 0; /* the menu's name too */
    amui_toast(TG_STR(MSG_ST_PROFILE_CHANGED));
}

/* The name of this device; the devices are read again, which tells it to
   Telegram and shows what it made of it. */
static void amui_form_device(void)
{
    static char name[TG_GUI_DEVICE_NAME_MAX * 2 + 2];

    tg_gui_window_copy(name, sizeof(name), amui_form_text(0));
    if (amui_form_changed(0) && tg_gui_session_device_name_set(name) != 0) {
        amui_form_bad(TG_STR(MSG_ST_X_DEVICE_NOT_SAVED));
        return;
    }
    amui_form_close();
    amui_set_open(ACCOUNT_DEVICES);
    if (amui.prefs != 0) {
        amui_set_read();
    }
}

static void amui_form_days(void)
{
    static char bad[sizeof(amui.state->status)];
    int rc;

    amui.busy = 1;
    rc = account_days_typed(amui.state, amui_form_text(0));
    amui.busy = 0;
    if (rc != 0) {
        tg_gui_window_copy(bad, sizeof(bad),
                           rc == -1 ? TG_STR(MSG_X_DAYS_HINT)
                                    : amui.state->status);
        amui.state->status[0] = '\0';
        amui_form_bad(bad);
        return;
    }
    amui_form_close();
    amui_set_open(ACCOUNT_PRIVACY);
}

static void amui_form_payment(void)
{
    char why[AMUI_WHY];
    int rc = 0;

    if (amui.form.look.on[0] || amui.form.look.on[1]) {
        amui.busy = 1;
        rc = tg_gui_session_payment_clear(amui.form.look.on[0],
                                          amui.form.look.on[1], why,
                                          sizeof(why), stdout);
        amui.busy = 0;
        if (rc != 0) {
            amui_form_refused(rc, why);
            return;
        }
        rc = 1;
    }
    amui_form_close();
    amui_set_open(ACCOUNT_PRIVACY);
    if (rc != 0) {
        amui_set_say(TG_STR(MSG_ST_X_PAYMENT_CLEARED));
    }
}

/* The two fields of a new password, the first of them the k-th: 0 = both
   empty, -1 = they differ. */
static int amui_form_twice(char *out, unsigned long size, int k)
{
    static char again[128];
    int same;

    amui_form_secret(out, size, k);
    amui_form_secret(again, sizeof(again), k + 1);
    same = strcmp(out, again) == 0;
    memset(again, 0, sizeof(again));
    return !same ? -1 : out[0] != '\0';
}

static void amui_form_lock(void)
{
    static char code[128];
    int had = amui.form.look.checks; /* the current one's field is there */
    int away = had && amui.form.look.on[0];
    int rc;

    if (had) {
        amui_form_secret(code, sizeof(code), 0);
        rc = tg_gui_passcode_check(code);
        memset(code, 0, sizeof(code));
        if (!rc) {
            Delay(50); /* a second for each wrong try */
            amui_form_bad(TG_STR(MSG_ST_PASSCODE_WRONG));
            return;
        }
    }
    rc = away ? 1 : amui_form_twice(code, sizeof(code), had);
    if (rc <= 0) {
        memset(code, 0, sizeof(code));
        amui_form_bad(rc < 0 ? TG_STR(MSG_ST_PASSCODE_MISMATCH)
                             : TG_STR(MSG_W_PASSCODE_NEW));
        return;
    }
    rc = tg_gui_passcode_set(away ? 0 : code);
    memset(code, 0, sizeof(code));
    if (rc != 0) {
        amui_form_bad(TG_STR(MSG_ST_PASSCODE_NOT_SAVED));
        return;
    }
    amui_form_close();
    amui_toast(away ? TG_STR(MSG_ST_PASSCODE_REMOVED)
                    : TG_STR(MSG_ST_PASSCODE_SET));
}

/* What Telegram said to the password's box or to the code's. */
static void amui_form_password_bad(int rc, const char *why)
{
    static char line[96];

    if (rc == -2) {
        tg_locale_format(line, sizeof(line),
                         TG_STR(MSG_ST_TELEGRAM_REFUSED_48S), why);
    }
    amui_form_bad(rc == -2  ? line
                  : rc == 1 ? TG_STR(MSG_ST_2FA_WRONG)
                  : rc == 3 ? TG_STR(MSG_ST_2FA_UNKNOWN)
                            : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
}

/* A new password, a new address for the one there is, or none at all. */
/* The password gives the group or channel away; it is forgotten at once. */
static void amui_form_give(void)
{
    static char bad[sizeof(amui.set.ask)];
    static char said[sizeof(amui.state->status)];
    static char secret[128];
    int rc;

    amui_form_secret(secret, sizeof(secret), 0);
    if (secret[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_2FA_CURRENT));
        return;
    }
    amui.busy = 1;
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    rc = manage_give(&amui.set, amui.state, secret);
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    amui.busy = 0;
    memset(secret, 0, sizeof(secret));
    strcpy(said, amui.state->status);
    amui.state->status[0] = '\0';
    if (rc != 0) {
        tg_gui_window_copy(bad, sizeof(bad),
                           said[0] != '\0' ? said : amui.set.ask);
        amui_form_bad(bad);
        return;
    }
    amui_form_close();
    amui_set_open(amui.set.page);
    if (amui.prefs != 0) {
        amui_set_read();
        amui_set_say(said);
    }
}

/* A picture for a story: any the datatypes read; then its words and for
   whom it is. */
static void amui_story_new(void)
{
    static char path[TG_NOTIFY_SOUND_MAX];
    unsigned char *rgb = 0;
    unsigned char *page;
    int w = 0;
    int h = 0;
    int rc;

    path[0] = '\0';
    if (amui.busy || amui.form.box != 0 ||
        !amui_ask_path(TG_STR(MSG_M_STORY_NEW), path, sizeof(path), 0)) {
        return;
    }
    amui.busy = 1;
    if (tg_image_dt_decode_rgb_max(path, 0xffffffUL,
                                   TG_IMAGE_DT_PICTURE_EDGE_MAX, &rgb, &w,
                                   &h) != 0 || rgb == 0) {
        amui.busy = 0;
        amui_toast(TG_STR(MSG_ST_NO_DATATYPE_READS_IT));
        return;
    }
    page = dv_story_page(rgb, w, h, AMUI_STORY_W, AMUI_STORY_H);
    free(rgb);
    rc = page != 0 ? tg_jpeg_write_file(amui_story, page, AMUI_STORY_W,
                                        AMUI_STORY_H, 87)
                   : 1;
    free(page);
    amui.busy = 0;
    if (rc != 0) {
        (void)remove(amui_story);
        amui_toast(TG_STR(MSG_ST_NOT_ENOUGH_MEMORY));
        return;
    }
    amui_form_open(AMUI_FORM_STORY);
    if (amui.form.box == 0) {
        (void)remove(amui_story);
    }
}

static void amui_form_story(void)
{
    char why[AMUI_WHY];
    int rc;

    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    amui.busy = 1;
    rc = tg_gui_session_story_post(amui_story, amui_form_text(0),
                                   amui.form.look.on[0],
                                   amui.form.look.on[1], why, sizeof(why),
                                   stdout);
    amui.busy = 0;
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    if (rc != 0) {
        amui_form_refused(rc == 1 ? -2 : rc, why);
        return;
    }
    amui_form_close();
    amui.told.asked_at = 0UL; /* it is in the row at the next look */
    amui_toast(TG_STR(MSG_ST_STORY_POSTED));
}

/* Deletes amui.moderate_id, and what was marked with it. */
static void amui_moderate_run(int what)
{
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_moderate(amui.moderate_id, what, why, sizeof(why),
                                 stdout);
    amui.busy = 0;
    amui_changed();
    if (rc != 0) {
        amui_told(rc, why, "");
    }
    if (what & TG_GUI_MODERATE_BAN) {
        amui.about.has_members = 0; /* read again when this ends */
    }
}

static void amui_form_moderate(void)
{
    const int *on = amui.form.look.on;
    int what = TG_GUI_MODERATE_ONE;

    what |= on[0] ? TG_GUI_MODERATE_SPAM : 0;
    what |= on[1] ? TG_GUI_MODERATE_ALL : 0;
    what |= on[2] ? TG_GUI_MODERATE_BAN : 0;
    amui_form_close();
    amui_moderate_run(what & amui.moderate_may);
}

/* Somebody not known is blocked, told of as spam and their chat deleted, as
   far as the box says. */
static void amui_form_block(void)
{
    char said[TG_GUI_NAME_MAX + 64];
    char why[AMUI_WHY];
    unsigned long peer = amui.form.peer;
    int gone = amui.form.look.on[0];
    int spam = amui.form.look.checks > 1 && amui.form.look.on[1];
    int told = 0;
    int rc;

    tg_locale_format(said, sizeof(said), TG_STR(MSG_X_BLOCKED_S),
                     amui.state->title);
    amui_form_close();
    amui.busy = 1;
    rc = tg_gui_session_block_user(peer, 1, stdout);
    if (rc == 0) {
        told = spam ? tg_gui_session_stranger_say(peer, TG_MTPROTO_CALL_SPAM,
                                                  why, sizeof(why), stdout)
                    : 0;
        gone = gone && tg_gui_session_leave_chat(peer, 0, stdout) == 0;
    }
    amui.busy = 0;
    if (rc != 0) {
        amui_toast(TG_STR(MSG_ST_COULD_NOT_BLOCK));
        return;
    }
    if (peer == amui.about.peer) {
        amui.about.page.blocked = 1;
        stranger_answered();
    }
    if (gone) {
        tg_gui_window_copy(amui.state->status, sizeof(amui.state->status),
                           said);
        amui_chat_gone(peer);
    } else {
        amui_changed();
        amui_toast(said);
    }
    if (told != 0) {
        amui_told(told, why, "");
    }
}

static void amui_moderate(void)
{
    if (amui.moderate_id == 0UL) {
        return;
    }
    if (amui.moderate_may != TG_GUI_MODERATE_ONE) {
        amui_form_open(AMUI_FORM_MODERATE);
    } else if (amui_ask(amui.window, TG_STR(MSG_RQ_DELETE_MESSAGE),
                        TG_STR(MSG_RQ_DELETE_THIS_MESSAGE_FOR_EVERYONE),
                        TG_STR(MSG_RQ_DELETE_CANCEL), 1) == 1 &&
               !amui.busy) {
        amui_moderate_run(TG_GUI_MODERATE_ONE);
    }
}

static void amui_form_report(void)
{
    static char words[TG_GUI_REPORT_COMMENT_MAX];
    char why[AMUI_WHY];
    int rc;

    tg_gui_window_copy(words, sizeof(words), amui_form_text(0));
    if (words[0] == '\0' && !tg_gui_session_report_now()->optional) {
        amui_form_bad(TG_STR(MSG_X_REPORT_COMMENT));
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_report(amui.report_peer, amui.report_id, 0, words,
                               why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_form_refused(rc, why);
        return;
    }
    amui_form_close();
    amui_report_next();
}

static void amui_form_password(void)
{
    static char current[128];
    static char fresh[TG_GUI_STATUS_MAX];
    char hint[96];
    char email[96];
    char why[AMUI_WHY];
    int had = amui.form.look.checks;
    int away = had && amui.form.look.on[0];
    int rc = 0;

    tg_gui_window_copy(hint, sizeof(hint), amui_form_text(had + 2));
    tg_gui_window_copy(email, sizeof(email), amui_form_text(had + 3));
    if (!away) {
        rc = amui_form_twice(fresh, sizeof(fresh), had);
        /* nothing new: only with an address is there something to do */
        if (rc < 0 || (rc == 0 && (!had || email[0] == '\0'))) {
            memset(fresh, 0, sizeof(fresh));
            amui_form_bad(rc < 0 ? TG_STR(MSG_ST_2FA_MISMATCH)
                                 : TG_STR(MSG_W_2FA_NEW));
            return;
        }
    }
    if (had) {
        amui_form_secret(current, sizeof(current), 0);
    }
    if (away && amui_ask(amui.form.box, TG_STR(MSG_RQ_PASSWORD),
                         TG_STR(MSG_W_2FA_TAKE_AWAY_Q),
                         TG_STR(MSG_RQ_TAKE_AWAY_CANCEL), 1) != 1) {
        memset(current, 0, sizeof(current));
        return;
    }
    amui.busy = 1;
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    why[0] = '\0';
    rc = tg_gui_session_password_change(
        had ? current : 0, !away && fresh[0] != '\0' ? fresh : 0, hint,
        away ? 0 : email, why, sizeof(why), stdout);
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    amui.busy = 0;
    memset(current, 0, sizeof(current));
    if (rc != 0 && rc != 2) {
        memset(fresh, 0, sizeof(fresh));
        amui_form_password_bad(rc, why);
        return;
    }
    amui_form_close();
    if (rc == 2) { /* done, but for the code that goes to the address */
        amui_form_open(AMUI_FORM_MAILED);
    } else {
        amui_toast(away                ? TG_STR(MSG_ST_2FA_REMOVED)
                   : fresh[0] == '\0' ? TG_STR(MSG_ST_2FA_EMAIL_SET)
                   : had               ? TG_STR(MSG_ST_2FA_CHANGED)
                                       : TG_STR(MSG_ST_2FA_SET));
    }
    memset(fresh, 0, sizeof(fresh));
}

static void amui_form_mailed(void)
{
    char code[16];
    char why[AMUI_WHY];
    int rc;

    tg_gui_window_copy(code, sizeof(code), amui_form_text(0));
    if (code[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_FIELD_CODE));
        return;
    }
    amui.busy = 1;
    why[0] = '\0';
    rc = tg_gui_session_password_confirm(code, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 1) {
        amui_form_bad(TG_STR(MSG_ST_2FA_CODE_WRONG));
    } else if (rc != 0) {
        amui_form_password_bad(rc, why);
    } else {
        amui_form_close();
        amui_toast(TG_STR(MSG_ST_2FA_EMAIL_SET));
    }
}

/* The address for the sign-in codes, then the code that came there; or the
   one that takes a forgotten password away. */
static void amui_form_coded(void)
{
    static char mail[96];
    int what = amui.form.what;
    char code[16];
    char why[AMUI_WHY];
    int rc;

    why[0] = '\0';
    if (what == AMUI_FORM_LOGMAIL) {
        tg_gui_window_copy(mail, sizeof(mail), amui_form_text(0));
        if (strchr(mail, '@') == 0) {
            amui_form_bad(TG_STR(MSG_M_LOGIN_MAIL_NEW));
            return;
        }
    } else {
        tg_gui_window_copy(code, sizeof(code), amui_form_text(0));
        if (code[0] == '\0') {
            amui_form_bad(TG_STR(MSG_W_FIELD_CODE));
            return;
        }
    }
    amui.busy = 1;
    rc = what == AMUI_FORM_RECOVER
             ? tg_gui_session_password_recover(code, 0, 0UL, why,
                                               sizeof(why), stdout)
             : tg_gui_session_login_mail(
                   mail, what == AMUI_FORM_LOGCODE ? code : 0, amui_mailed,
                   sizeof(amui_mailed), why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 1) {
        amui_form_bad(TG_STR(MSG_ST_2FA_CODE_WRONG));
    } else if (rc != 0) {
        amui_form_password_bad(rc, why);
    } else {
        amui_form_close();
        if (what == AMUI_FORM_LOGMAIL) {
            amui_form_open(AMUI_FORM_LOGCODE);
        } else {
            amui_toast(what == AMUI_FORM_RECOVER
                           ? TG_STR(MSG_ST_2FA_REMOVED)
                           : TG_STR(MSG_M_LOGIN_MAIL_SET));
        }
    }
}

static void amui_form_contact(void)
{
    char first[65];
    char last[65];
    char note[129];
    char why[AMUI_WHY];
    int noted = amui.form.count > 2 && amui_form_changed(2);
    int added = amui.form.look.checks > 0;
    int share = added && amui.form.look.on[0];
    unsigned long peer = amui.form.peer;
    int rc;

    tg_gui_window_copy(first, sizeof(first), amui_form_text(0));
    tg_gui_window_copy(last, sizeof(last), amui_form_text(1));
    if (first[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_FIRST_NAME));
        return;
    }
    if (noted) {
        tg_gui_window_copy(note, sizeof(note), amui_form_text(2));
    }
    amui_form_close();
    amui.busy = 1;
    rc = tg_gui_session_contact_set(peer, first, last, share, why,
                                    sizeof(why), stdout);
    if (rc == 0 && noted) {
        noted = tg_gui_session_contact_note(peer, note, why, sizeof(why),
                                            stdout) != 0;
    }
    amui.busy = 0;
    amui_told(rc, why,
              rc == 0 && noted ? TG_STR(MSG_ST_NOTE_NOT_SAVED)
              : added          ? TG_STR(MSG_ST_NOW_IN_YOUR_CONTACTS)
                               : TG_STR(MSG_ST_RENAMED_IN_YOUR_CONTACTS));
    if (rc == 0) {
        column_forget(&amui.about, peer);
        stranger_again();
        amui_redraw_all();
    }
}

/* What was sent shows now, not at the next look. */
static void amui_form_sent(int rc, const char *why, const char *done)
{
    amui_answered(rc == 0);
    amui_told(rc, why, done);
    if (rc == 0) {
        amui.beats = AMUI_TICK_BEATS;
        amui_data(amui.chat)->scroll = 0;
    }
}

/* What a name's and a number's box has. 0 = something is missing, which
   the box says. */
static int amui_form_person(char *first, char *last, char phone[25])
{
    const char *typed = amui_form_text(2);
    int digits = 0;
    int n = 0;

    tg_gui_window_copy(first, TG_GUI_INPUT_NAME_MAX + 1, amui_form_text(0));
    tg_gui_window_copy(last, TG_GUI_INPUT_NAME_MAX + 1, amui_form_text(1));
    for (; *typed != '\0' && n < 24; ++typed) {
        if (*typed >= '0' && *typed <= '9') {
            phone[n++] = *typed;
            ++digits;
        } else if (*typed == '+' && n == 0) {
            phone[n++] = '+';
        } else if (*typed != ' ' && *typed != '-') {
            digits = -100;
        }
    }
    phone[n] = '\0';
    if (first[0] == '\0' || digits < 5) {
        amui_form_bad(first[0] == '\0' ? TG_STR(MSG_W_FIRST_NAME)
                                       : TG_STR(MSG_ST_WRITE_A_PHONE));
        return 0;
    }
    return 1;
}

/* Whoever has that number goes in the contacts, and their chat opens. */
static void amui_form_mute(void)
{
    static char days[8];
    static char hours[8];
    char when[64];
    char line[TG_GUI_STATUS_MAX];
    unsigned long span;
    int rc;

    sprintf(days, "%.7s", amui_form_text(0));
    sprintf(hours, "%.7s", amui_form_text(1));
    span = notices_span(days, hours, amui_form_text(2));
    if (span == 0UL) {
        amui_form_bad(TG_STR(MSG_X_MUTE_SPAN));
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_mute_for(amui_mute_of, span, stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_form_refused(2, "");
        return;
    }
    amui_form_close();
    if (amui.about.peer == amui_mute_of) {
        amui.about.muted = 1;
    }
    tg_gui_session_refresh_chats();
    amui_changed();
    tg_gui_session_when_text(tg_gui_session_server_time() + span, when);
    tg_locale_format(line, sizeof(line), TG_STR(MSG_X_MUTED_UNTIL_S), when);
    amui_toast(line);
}

static void amui_form_number(void)
{
    char first[TG_GUI_INPUT_NAME_MAX + 1];
    char last[TG_GUI_INPUT_NAME_MAX + 1];
    char phone[25];
    char why[AMUI_WHY];
    int rc;

    if (!amui_form_person(first, last, phone)) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_contact_import(phone, first, last, why, sizeof(why),
                                       stdout);
    amui.busy = 0;
    if (rc != 0) {
        if (rc == 3) {
            amui_form_bad(TG_STR(MSG_ST_NOT_ON_TELEGRAM));
        } else {
            amui_form_refused(rc, why);
        }
        return;
    }
    amui_form_close();
    amui_edit_end();
    amui_search_end();
    amui.busy = 1;
    rc = tg_gui_session_search_open_result(0, stdout);
    amui.busy = 0;
    if (rc == 0) {
        amui_opened();
    } else {
        amui_list_back();
    }
    amui_toast(TG_STR(MSG_ST_NOW_IN_YOUR_CONTACTS));
}

static void amui_form_card(void)
{
    char first[TG_GUI_INPUT_NAME_MAX + 1];
    char last[TG_GUI_INPUT_NAME_MAX + 1];
    char phone[25];
    char why[AMUI_WHY];
    int rc;

    if (!amui_form_person(first, last, phone)) {
        return;
    }
    amui_form_close();
    amui_answers();
    rc = tg_gui_session_send_contact(phone, first, last, why, sizeof(why),
                                     stdout);
    amui_form_sent(rc, why, TG_STR(MSG_ST_CONTACT_SENT));
}

/* What the search found, and as it is shown. */
static place amui_place[PLACES_MAX];
static char amui_place_said[PLACES_MAX][2][200];

/* So many of them under the field: the box is laid out again. */
static void amui_places_show(int count)
{
    dv_form *look = &amui.form.look;
    int k;

    if (count == look->rows) {
        amui_redraw(amui.form.foot);
    } else {
        amui_show_me(amui.form.foot, 0);
    }
    for (k = 0; k < count; ++k) {
        tg_gui_driver_text_from_utf8(amui_place_said[k][0],
                                     sizeof(amui_place_said[k][0]),
                                     amui_place[k].name);
        tg_gui_driver_text_from_utf8(amui_place_said[k][1],
                                     sizeof(amui_place_said[k][1]),
                                     amui_place[k].where);
        look->row[k] = amui_place_said[k][0];
        look->under[k] = amui_place_said[k][1];
    }
    look->rows = count;
    amui_show_me(amui.form.foot, 1);
}

/* The button says what it is going to do with what is written. */
static void amui_form_place_typed(void)
{
    long lat;
    long lon;
    const char *go =
        !tg_mtproto_parse_coordinates(amui_form_text(0), &lat, &lon)
            ? TG_STR(MSG_W_LOG_FIND)
        : amui.form.what == AMUI_FORM_SHOP ? TG_STR(MSG_W_OK_WORD)
                                           : TG_STR(MSG_G_SEND);

    if (amui.form.look.go != go) {
        amui.form.look.go = go;
        amui_redraw(amui.form.foot);
    }
}

static void amui_form_place_find(void)
{
    static char asked[204]; /* what the rows are an answer to */
    const char *words = tg_locale_utf8(amui_form_text(0));
    int n;

    while (*words == ' ') {
        ++words;
    }
    if (*words == '\0' ||
        (amui.form.look.rows > 0 && strcmp(words, asked) == 0)) {
        return;
    }
    tg_gui_window_copy(asked, sizeof(asked), words);
    amui.busy = 1;
    n = places_find(asked, tg_locale_language(), amui_place, PLACES_MAX);
    amui.busy = 0;
    if (amui.form.what != AMUI_FORM_PLACE &&
        amui.form.what != AMUI_FORM_SHOP) {
        return;
    }
    amui.form.look.bad = n > 0    ? 0
                         : n == 0 ? TG_STR(MSG_ST_PLACE_NONE)
                                  : TG_STR(MSG_ST_PLACE_SILENT);
    amui_places_show(n > 0 ? n : 0);
}

/* A shop is there: back to the page that asked. */
static void amui_form_shop(long lat, long lon, const char *name,
                           const char *where)
{
    static char text[400];

    sprintf(text, name[0] != '\0' && where[0] != '\0' ? "%.127s, %.199s"
                                                       : "%.127s%.199s",
            name, where);
    business_placed(lat, lon, text);
    amui_form_close();
    amui_set_open(amui.set.page);
}

static void amui_form_place_send(int k)
{
    char why[AMUI_WHY];
    int rc;

    if (k >= amui.form.look.rows) {
        return;
    }
    if (amui.form.what == AMUI_FORM_SHOP) {
        amui_form_shop(amui_place[k].lat, amui_place[k].lon,
                       amui_place[k].name, amui_place[k].where);
        return;
    }
    amui_form_close();
    amui_answers();
    rc = tg_gui_session_send_venue(amui_place[k].lat, amui_place[k].lon,
                                   amui_place[k].name, amui_place[k].where,
                                   why, sizeof(why), stdout);
    amui_form_sent(rc, why, TG_STR(MSG_ST_LOCATION_SENT));
}

static void amui_form_place(void)
{
    char why[AMUI_WHY];
    long lat = 0L;
    long lon = 0L;
    int rc;

    if (!tg_mtproto_parse_coordinates(amui_form_text(0), &lat, &lon)) {
        amui_form_place_find();
        return;
    }
    if (amui.form.what == AMUI_FORM_SHOP) {
        amui_form_shop(lat, lon, "", "");
        return;
    }
    amui_form_close();
    amui_answers();
    rc = tg_gui_session_send_location(lat, lon, why, sizeof(why), stdout);
    amui_form_sent(rc, why, TG_STR(MSG_ST_LOCATION_SENT));
}

static void amui_form_poll(void)
{
    static tg_gui_poll_draft whole;
    const char *answers[TG_GUI_POLL_NEW_ANSWERS];
    char why[AMUI_WHY];
    int count;
    int rc;
    int k;

    amui_poll_keep();
    whole = amui_poll;
    count = tg_gui_poll_draft_tidy(&whole);
    if (count < 2) {
        amui_form_bad(count == -1   ? TG_STR(MSG_W_A_POLL_NEEDS_A_QUESTION)
                      : count == -3 ? TG_STR(MSG_W_PICK_THE_QUIZ_S_RIGHT)
                                    : TG_STR(MSG_W_A_POLL_NEEDS_TWO_ANSWERS));
        return;
    }
    for (k = 0; k < count; ++k) {
        answers[k] = whole.answers[k];
    }
    amui_form_close();
    amui_toast(TG_STR(MSG_ST_SENDING_THE_POLL));
    amui_answers();
    why[0] = '\0';
    rc = tg_gui_session_poll_create(
        whole.question, answers, count,
        (whole.multiple ? TG_MTPROTO_POLL_NEW_MULTIPLE : 0U) |
            (whole.public_votes ? TG_MTPROTO_POLL_NEW_PUBLIC : 0U) |
            (whole.quiz ? TG_MTPROTO_POLL_NEW_QUIZ : 0U) | amui_poll_kind,
        whole.quiz ? whole.correct : -1, whole.why, why, sizeof(why), stdout);
    if (rc == 0) {
        amui_poll_kind = 0U;
        memset(&amui_poll, 0, sizeof(amui_poll));
    }
    amui_form_sent(rc, why, TG_STR(MSG_ST_POLL_SENT));
}

/* The items written, from field `from` on. */
static int amui_form_items(const char **item, int from)
{
    static char text[TG_GUI_POLL_NEW_ANSWERS][65 * 2];
    int count = 0;
    int k;

    for (k = from; k < amui.form.count && count < TG_GUI_POLL_NEW_ANSWERS;
         ++k) {
        const char *typed = amui_form_text(k);

        if (typed[0] != '\0') {
            tg_gui_window_copy(text[count], sizeof(text[0]), typed);
            item[count] = text[count];
            ++count;
        }
    }
    return count;
}

/* The box for more items, where the list takes them. */
static void amui_tasks_begin(int mi)
{
    const tg_gui_message *m = &amui.state->messages[mi];
    char why[AMUI_WHY];
    int others;
    int count;
    int rc;

    amui.tasks_of = m->id;
    amui.tasks_in = amui.about.peer;
    amui.busy = 1;
    rc = tg_gui_session_todo_look(m->id, &count, &others, why, sizeof(why),
                                  stdout);
    amui.busy = 0;
    amui.tasks_room = TG_MTPROTO_TODO_ITEMS - count;
    if (rc != 0) {
        amui_told(rc, why, "");
    } else if ((!m->is_own && !others) || amui.tasks_room <= 0) {
        amui_toast(TG_STR(MSG_ST_X_TASKS_CLOSED));
    } else {
        amui_form_open(AMUI_FORM_TASKS);
    }
}

static void amui_form_tasks(void)
{
    const char *item[TG_GUI_POLL_NEW_ANSWERS];
    char why[AMUI_WHY];
    int count = amui_form_items(item, 0);
    int rc;

    if (count == 0) {
        amui_form_bad(TG_STR(MSG_X_CHECKLIST_ITEM));
        return;
    }
    amui_form_close();
    if (amui.tasks_in != amui.about.peer) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_todo_add(amui.tasks_of, item, count, why,
                                 sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_told(rc, why, "");
    }
    amui_changed();
}

static void amui_form_answer(void)
{
    static char text[TG_GUI_POLL_NEW_ANSWER];
    char why[AMUI_WHY];
    int rc;

    tg_gui_window_copy(text, sizeof(text), amui_form_text(0));
    if (text[strspn(text, " ")] == '\0') {
        amui_form_bad(TG_STR(MSG_M_POLL_OPTION));
        return;
    }
    amui_form_close();
    if (amui.tasks_in != amui.about.peer) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_poll_add(amui.tasks_of, text, why, sizeof(why),
                                 stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_told(rc, why, "");
    }
    amui_changed();
}

static void amui_form_todo(void)
{
    static char text[65 * 2];
    const char *item[TG_GUI_POLL_NEW_ANSWERS];
    char why[AMUI_WHY];
    int others_add = amui.form.look.on[0];
    int others_mark = amui.form.look.on[1];
    int count = amui_form_items(item, 1);
    int rc;

    tg_gui_window_copy(text, sizeof(text), amui_form_text(0));
    if (text[strspn(text, " ")] == '\0' || count == 0) {
        amui_form_bad(count == 0 ? TG_STR(MSG_X_CHECKLIST_ITEM)
                                 : TG_STR(MSG_X_CHECKLIST_TITLE));
        return;
    }
    amui_form_close();
    amui_answers();
    why[0] = '\0';
    rc = tg_gui_session_todo_create(text, item, count, others_add,
                                    others_mark, why, sizeof(why), stdout);
    amui_form_sent(rc, why, TG_STR(MSG_ST_X_CHECKLIST_SENT));
}

/* The name of a topic: a new one is made and opened. */
static void amui_form_topic(void)
{
    static char said[96];
    char name[AMUI_TOPIC_NAME + 1];
    tg_gui_state *s = amui.state;
    unsigned long id = amui.topic;
    int rc;
    int k;

    tg_gui_window_copy(name, sizeof(name), amui_form_text(0));
    if (name[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_TOPIC_NAME));
        return;
    }
    if (id != 0UL && !amui_form_changed(0)) {
        amui_form_close();
        return;
    }
    amui.busy = 1;
    rc = amui.topic != 0UL
             ? tg_gui_session_topic_edit(id, name, -1, stdout)
             : tg_gui_session_topic_create(name, &id, stdout);
    amui.busy = 0;
    s->status[0] = '\0';
    if (!amui_topic_told(rc,
                         amui.topic != 0UL
                             ? TG_STR(MSG_ST_COULD_NOT_CHANGE_THE_TOPIC)
                             : TG_STR(MSG_ST_COULD_NOT_MAKE_THE_TOPIC),
                         said, sizeof(said))) {
        amui_form_bad(said);
        return;
    }
    amui_form_close();
    amui_redraw_all();
    if (amui.topic != 0UL) {
        amui_toast(TG_STR(MSG_ST_TOPIC_RENAMED));
        return;
    }
    if (!tg_gui_topics_listed(s)) { /* the chats are in the list */
        amui.busy = 1;
        (void)tg_gui_session_topics_show(stdout);
        amui.busy = 0;
    }
    for (k = 1; k < s->chat_count && tg_gui_topics_listed(s); ++k) {
        if (s->chats[k].index == id) {
            amui_open_topic(k);
            break;
        }
    }
}

static void amui_form_community(void)
{
    static char said[TG_GUI_STATUS_MAX];
    const char *name = amui_form_text(0);
    int ok;

    if (name[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_NAME_FIELD));
        return;
    }
    amui.busy = 1;
    ok = commune_renaming() != 0
             ? commune_rename(name, said, sizeof(said))
             : commune_make(&amui.row, name, said, sizeof(said));
    amui.busy = 0;
    if (!ok) {
        amui_form_bad(said);
        return;
    }
    amui_form_close();
    amui_folders_moved();
    if (said[0] != '\0') {
        amui_toast(said);
    }
}

/* The field of manage.h; its page is behind the form. */
static void amui_form_managed(void)
{
    int rc;

    amui.busy = 1;
    rc = manage_typed(&amui.set, amui.state, amui_form_text(0));
    amui.busy = 0;
    if (amui.state->status[0] != '\0') {
        static char bad[sizeof(amui.state->status)];

        strcpy(bad, amui.state->status);
        amui.state->status[0] = '\0';
        amui_form_bad(bad);
        return;
    }
    amui_form_close();
    amui_set_open(amui.set.page);
    if (rc == MANAGE_READ && amui.prefs != 0) {
        amui_set_read();
    }
}

/* The fields of a page of Telegram Business. */
static void amui_form_business(void)
{
    static char kept[BUSINESS_FIELDS][1300];
    const char *text[BUSINESS_FIELDS];
    const char *bad;
    int k;

    for (k = 0; k < BUSINESS_FIELDS; ++k) {
        kept[k][0] = '\0';
        if (k < amui.form.count) {
            tg_gui_window_copy(kept[k], sizeof(kept[k]), amui_form_text(k));
        }
        text[k] = kept[k];
    }
    amui.state->status[0] = '\0';
    amui.busy = 1;
    bad = business_typed(&amui.set, amui.state, text);
    amui.busy = 0;
    if (bad != 0) {
        amui_form_bad(bad);
        return;
    }
    amui_form_close();
    amui_set_open(amui.set.page);
    amui_set_say(amui.state->status);
    amui.state->status[0] = '\0';
}

/* The name of a tag: none takes it away. */
static void amui_form_tag(void)
{
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_saved_tag_name(&amui.tag, amui_form_text(0), why,
                                       sizeof(why), stdout);
    if (rc == 0) {
        (void)tg_gui_session_saved_tags_read(1, stdout);
    }
    amui.busy = 0;
    if (rc != 0) {
        static char bad[64];

        tg_gui_window_copy(bad, sizeof(bad),
                           why[0] != '\0'
                               ? why
                               : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        amui_form_bad(bad);
        return;
    }
    amui_form_close();
    amui_tags_take();
    amui_tags();
}

/* The tag of a member, or one's own: none takes it away. */
static void amui_form_rank(void)
{
    char tag[AMUI_RANK_LETTERS + 1];
    char why[AMUI_WHY];
    int row = -1;
    int rc = -1;

    if (!amui_form_changed(0) || amui.person_of != amui.about.peer ||
        amui.state->in_search) {
        amui_form_close();
        return;
    }
    tg_gui_window_copy(tag, sizeof(tag), amui_form_text(0));
    why[0] = '\0';
    amui.busy = 1;
    if (amui.person < 0) {
        rc = tg_gui_session_self_tag_set(tag, why, sizeof(why), stdout);
    } else {
        row = column_member(&amui.about, amui.person); /* the same one */
        rc = row < 0 ? -1
                     : tg_gui_session_member_act(row, TG_GUI_MEMBER_TAG, 0UL,
                                                 0UL, tag, why, sizeof(why),
                                                 stdout);
    }
    amui.busy = 0;
    if (rc != 0) {
        amui_form_refused(rc, why);
        return;
    }
    amui_form_close();
    amui.about.has_members = 0;
    amui.read_beats = 1; /* the list as it is now */
    amui_changed();
    amui_toast(TG_STR(MSG_ST_TAG_CHANGED));
}

/* ---- The proxies ---- */

/* The shield over the list, the line under it, what the login says and the
   page of the settings, as the proxy in use is now. */
static void amui_proxy_show(void)
{
    int login = amui.state->mode != TG_GUI_MODE_CHAT;
    int state = tg_proxy_state(0);
    int on = tg_proxy_in_use() >= 0;
    int moved = on != amui.shield_on;
    const char *text = proxies_line();

    if (state != TG_PROXY_TRYING) {
        amui.line_from = 0;
    } else if (amui.line_from == 0) {
        amui.line_from = time(0);
    }
    if (state == TG_PROXY_TRYING &&
        ((!amui.line_on &&
          time(0) - amui.line_from < AMUI_LINE_SECONDS) ||
         (login && !amui.pumping))) { /* nothing is asked for there */
        text = "";
    }
    if (moved) {
        amui.shield_on = on;
        amui_show_me(amui.shield, on);
    }
    if (strcmp(text, amui.line_text) != 0) {
        tg_gui_window_copy(amui.line_text, sizeof(amui.line_text), text);
        if ((text[0] != '\0') != amui.line_on) {
            amui.line_on = !amui.line_on;
            amui_show_me(amui.line, amui.line_on);
        }
        amui_redraw(amui.line);
        moved = 1;
    }
    if (moved && login) {
        amui_redraw(amui.qr);
        amui_redraw(amui.login_top);
    }
    if (state != amui.proxy_was) {
        amui.proxy_was = state;
        if (amui.checking) {
            amui_set_show();
        }
    }
}

/* Over and over while a proxy is waited for, wherever in the program that
   is: MUI does what is its own, the rest is kept until the wait is over.
   1 = somebody does not want to wait. */
static int amui_proxy_wait(void)
{
    int busy = amui.busy;

    if (amui.app == 0 || amui.pumping) {
        return amui.stop;
    }
    if (amui.handling) { /* not from there: see amui_loop() */
        (void)TimeDelay(UNIT_MICROHZ, 0UL, AMUI_CHECK_MS * 1000UL);
        return amui.stop;
    }
    amui.busy = amui.pumping = 1;
    amui_proxy_show();
    DoMethod(amui.app, MUIM_Application_InputBuffered);
    amui.pumping = 0;
    amui.busy = busy;
    if (!amui.stop) {
        (void)TimeDelay(UNIT_MICROHZ, 0UL, AMUI_CHECK_MS * 1000UL);
    }
    return amui.stop;
}

/* A method of ours came in that wait: 1 = not now. What leads to the
   proxies ends the wait, and so does closing the window. */
static int amui_proxy_keep(ULONG method, LONG value)
{
    int k;

    if (method == AMUIM_Reel || method == AMUIM_Checks) {
        return 0;
    }
    if (method == AMUIM_Beat || method == AMUIM_Drop ||
        method == AMUIM_Login) {
        return 1; /* the next beat does; the icons are gone by then, and
                     the login is on another page */
    }
    if (method == AMUIM_Proxy || method == AMUIM_ProxyMenu ||
        (method == AMUIM_Settings && proxies_is_page(amui.set.page)) ||
        (method == AMUIM_Popup && value >= 0 &&
         amui.popup_what == AMUI_POPUP_PROXY) ||
        (method == AMUIM_Form && amui_form_proxy(amui.form.what) &&
         (value == DV_SEND_GO || value == DV_SEND_CANCEL))) {
        amui.stop = 1;
    }
    for (k = 0; k < amui.kept_n; ++k) {
        if (amui.kept[k].method == method && amui.kept[k].value == value) {
            return 1;
        }
    }
    if (amui.kept_n < AMUI_KEPT) {
        amui.kept[amui.kept_n].method = method;
        amui.kept[amui.kept_n++].value = value;
    }
    return 1;
}

static void amui_proxy_beat(void)
{
    int k;

    if (amui.busy) {
        return;
    }
    for (k = 0; k < amui.kept_n; ++k) {
        amui_later(amui.kept[k].method, amui.kept[k].value);
    }
    amui.kept_n = 0;
    amui.stop = 0;
    amui_proxy_show();
}

/* Telegram is reached another way from now on. */
static void amui_proxy_changed(void)
{
    tg_gui_session_reconnect();
    amui.again = 1;
    if (amui.checking) {
        tg_proxy_check(tg_proxy_in_use());
    }
    amui_proxy_show();
}

/* The session that did not open is opened once there is another way, or the
   proxy has been let be for long enough. 1 = it was tried. */
static int amui_connect_again(void)
{
    int again = amui.again || tg_proxy_due();

    amui.again = 0;
    if (!again || amui_task_again == 0 || tg_gui_session_is_open()) {
        return 0;
    }
    amui_task = amui_task_again;
    tg_gui_window_copy(amui.state->status, sizeof(amui.state->status),
                       TG_STR(MSG_ST_CONNECTING));
    amui_connect();
    return 1;
}

/* While the page is on show the proxies are asked how they are. */
static void amui_proxy_watch(void)
{
    int on = amui.prefs != 0 && proxies_is_page(amui.set.page);
    int why;

    if (on == amui.checking) {
        return;
    }
    amui.checking = on;
    if (on) {
        memset(&amui.checks, 0, sizeof(amui.checks));
        amui.checks.ihn_Object = amui.chat;
        amui.checks.ihn_Millis = AMUI_CHECK_MS;
        amui.checks.ihn_Flags = MUIIHNF_TIMER;
        amui.checks.ihn_Method = AMUIM_Checks;
        DoMethod(amui.app, MUIM_Application_AddInputHandler,
                 (ULONG)&amui.checks);
        tg_proxy_check_all();
        return;
    }
    DoMethod(amui.app, MUIM_Application_RemInputHandler,
             (ULONG)&amui.checks);
    tg_proxy_check_end();
    if (tg_proxy_state(&why) == TG_PROXY_FAILED &&
        why == TG_PROXY_WHY_STOPPED) { /* it was, to come here */
        amui_proxy_changed();
    }
}

static void amui_proxy_open(int what)
{
    if (what < 0 || amui.busy || amui.locked) {
        return;
    }
    amui_popup_close();
    amui_set_open(PROXIES_PAGE);
}

/* The kinds there are, for a new one. */
static void amui_proxy_kinds(void)
{
    int k;

    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = TG_PROXY_SOCKS5; k <= TG_PROXY_MTPROTO; ++k) {
        amui_chat_item(k, -1, proxies_kind(k));
    }
    amui.popup_what = AMUI_POPUP_PROXY;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_proxy_menu(int k)
{
    const tg_proxy *p = tg_proxy_at(k);

    if (p == 0 || amui.busy || amui.prefs == 0 ||
        !proxies_is_page(amui.set.page)) {
        return;
    }
    amui_popup_close();
    amui.proxy_of = k;
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (k != tg_proxy_in_use()) {
        amui_chat_item(AMUI_PROXY_USE, DV_ICON_CHECK,
                       TG_STR(MSG_M_PROXY_THIS));
    }
    amui_chat_item(AMUI_PROXY_EDIT, DV_ICON_EDIT, TG_STR(MSG_MENU_EDIT));
    if (p->kind != TG_PROXY_HTTP) { /* Telegram has no link for those */
        amui_chat_item(AMUI_PROXY_COPY, DV_ICON_COPY,
                       TG_STR(MSG_M_PROXY_COPY));
    }
    amui_chat_item(AMUI_PROXY_DELETE, DV_ICON_DELETE, TG_STR(MSG_G_DELETE));
    amui.popup_what = AMUI_POPUP_PROXY;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_proxy_do(int what)
{
    static char link[TG_PROXY_LINK_MAX];
    const tg_proxy *p = tg_proxy_at(amui.proxy_of);
    int used = amui.proxy_of == tg_proxy_in_use();

    if (amui.prefs == 0) {
        return;
    }
    if (what <= TG_PROXY_MTPROTO) {
        amui.proxy_of = -1;
        amui_set_close();
        amui_form_open(AMUI_FORM_SOCKS5 - TG_PROXY_SOCKS5 + what);
        return;
    }
    if (p == 0) {
        return;
    }
    switch (what) {
    case AMUI_PROXY_USE:
        tg_proxy_use(amui.proxy_of);
        amui_proxy_changed();
        break;
    case AMUI_PROXY_EDIT:
        amui_set_close();
        amui_form_open(AMUI_FORM_SOCKS5 - TG_PROXY_SOCKS5 + p->kind);
        return;
    case AMUI_PROXY_COPY:
        what = tg_proxy_to_link(p, link, sizeof(link)) &&
               tg_gui_clip_write_text(link);
        amui_set_say(what ? TG_STR(MSG_ST_LINK_COPIED)
                          : TG_STR(MSG_ST_COPY_FAILED));
        memset(link, 0, sizeof(link)); /* there is a password in it */
        break;
    default:
        if (amui_ask(amui.prefs, proxies_title(), TG_STR(MSG_M_PROXY_DELETE),
                     TG_STR(MSG_RQ_DELETE_CANCEL), 1) == 1) {
            tg_proxy_drop(amui.proxy_of);
            if (used) {
                amui_proxy_changed();
            }
        }
        break;
    }
    amui_set_show();
}

/* A row of the page was pressed, or its way back. */
static void amui_proxy_row(int what)
{
    if (what == -DV_INFO_TOP_BACK &&
        amui.state->mode == TG_GUI_MODE_CHAT) {
        amui.set.page = 0;
        amui_data(amui.set_view)->scroll = amui_set_was(0);
    } else if (what < 0) { /* the login has no other settings */
        amui_set_close();
        return;
    } else {
        switch (proxies_do(what)) {
        case PROXIES_NEW:
            amui_proxy_changed();
            break;
        case PROXIES_KINDS:
            amui_proxy_kinds();
            return;
        default:
            break;
        }
    }
    amui_set_show();
}

/* The box is done: a new one is used at once. */
static void amui_proxy_typed(void)
{
    static tg_proxy p;
    static char pass[TG_PROXY_TEXT_MAX];
    int kind = amui.form.what - AMUI_FORM_SOCKS5 + TG_PROXY_SOCKS5;
    int used = amui.proxy_of < 0 || amui.proxy_of == tg_proxy_in_use();
    const char *bad;
    int k = -1;

    pass[0] = '\0';
    if (kind != TG_PROXY_MTPROTO) {
        amui_form_secret(pass, sizeof(pass), 3);
    }
    bad = proxies_typed(&p, kind, amui_form_text(0), amui_form_text(1),
                        amui_form_text(2), pass);
    if (bad == 0) {
        k = tg_proxy_put(amui.proxy_of, &p);
        bad = k < 0 ? TG_STR(MSG_ST_PROXY_FULL) : 0;
    }
    memset(pass, 0, sizeof(pass));
    memset(&p, 0, sizeof(p));
    if (bad != 0) {
        amui_form_bad(bad);
        return;
    }
    amui_form_close();
    if (used) {
        tg_proxy_use(k);
        amui_proxy_changed();
    }
    amui_set_open(PROXIES_PAGE);
}

/* A link to a proxy: asked first, then it is used. 0 = no such link. */
/* A button that asks a bot in a chat's text, opens somebody's chat, or
   wants the password first. */
static int amui_key_more(int what, const char *got)
{
    tg_gui_state *s = amui.state;
    char name[sizeof(amui.about.page.username)];
    unsigned long hi = 0UL;
    unsigned long lo = 0UL;
    int rc;

    if (what == TG_GUI_KEY_SECRET) {
        amui_form_open(AMUI_FORM_KEY);
        if (got[0] != '\0') {
            amui_form_bad(TG_STR(MSG_W_WRONG_PASSWORD_TRY_AGAIN));
        }
        return 1;
    }
    if (what == TG_GUI_KEY_PERSON) {
        if (sscanf(got, "%lu %lu", &hi, &lo) != 2) {
            return 0;
        }
        rc = tg_gui_session_open_person(hi, lo, stdout);
        if (rc == 2) {
            tg_gui_window_copy(s->status, sizeof(s->status),
                               TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        }
        return rc == 0 ? 2 : rc == 2;
    }
    if (amui.about.has_page <= 0 ||
        amui.about.peer != tg_gui_session_current_peer_index()) {
        static tg_gui_page page;

        if (tg_gui_session_page(tg_gui_session_current_peer_index(), &page,
                                stdout) != 0) {
            return 0;
        }
        strcpy(name, page.username);
        rc = page.kind;
    } else {
        strcpy(name, amui.about.page.username);
        rc = amui.about.page.kind;
    }
    /* in a group the message does not say whose the button is */
    if (rc != TG_GUI_PAGE_PERSON || name[0] == '\0') {
        return 0;
    }
    amui.key_ask[0] = '@';
    strcpy(amui.key_ask + 1, name);
    strcat(amui.key_ask, " ");
    tg_gui_window_copy(amui.key_ask + strlen(amui.key_ask),
                       sizeof(amui.key_ask) - strlen(amui.key_ask), got);
    amui.key_what = what;
    return 1;
}

static void amui_form_key(void)
{
    char secret[128];
    char why[AMUI_WHY];
    int rc;
    int k;

    amui_form_secret(secret, sizeof(secret), 0);
    if (secret[0] == '\0') {
        amui_form_bad(TG_STR(MSG_W_2FA_CURRENT));
        return;
    }
    amui.busy = 1;
    SetAttrs(amui.app, MUIA_Application_Sleep, TRUE, TAG_DONE);
    rc = tg_gui_session_key_secret(secret, why, sizeof(why), stdout);
    SetAttrs(amui.app, MUIA_Application_Sleep, FALSE, TAG_DONE);
    amui.busy = 0;
    memset(secret, 0, sizeof(secret));
    if (rc != 0) {
        amui_form_bad(rc == 3 ? TG_STR(MSG_X_KEY_NO_PASSWORD)
                      : rc == 1 && why[0] != '\0'
                          ? why
                          : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
        return;
    }
    amui_form_close();
    for (k = 0; k < amui.state->message_count; ++k) {
        if (amui.state->messages[k].id == amui.key_id) {
            amui_key(k, amui.key_no);
            return;
        }
    }
}

static int amui_proxy_link(const char *url)
{
    static tg_proxy p;
    static char ask[640];
    int rc = proxies_link(url, &p, ask, sizeof(ask));

    if (rc < 0) {
        amui_toast(ask);
    } else if (rc > 0 &&
               amui_ask(amui.window, proxies_title(), ask,
                        TG_STR(MSG_M_PROXY_BUTTONS), 0) == 1) {
        rc = tg_proxy_put(-1, &p);
        if (rc < 0) {
            amui_toast(TG_STR(MSG_ST_PROXY_FULL));
        } else {
            tg_proxy_use(rc);
            amui_proxy_changed();
        }
        rc = 1;
    }
    memset(&p, 0, sizeof(p));
    return rc != 0;
}

static void amui_form_go(void)
{
    switch (amui.form.what) {
    case AMUI_FORM_SOCKS5:
    case AMUI_FORM_HTTP:
    case AMUI_FORM_MTPROTO:
        amui_proxy_typed();
        break;
    case AMUI_FORM_GROUP:
    case AMUI_FORM_CHANNEL:
        amui_form_new_chat(amui.form.what == AMUI_FORM_CHANNEL);
        break;
    case AMUI_FORM_CONTACT:
        amui_form_contact();
        break;
    case AMUI_FORM_EDIT:
        amui_form_edit();
        break;
    case AMUI_FORM_PROFILE:
        amui_form_profile();
        break;
    case AMUI_FORM_LOCK:
        amui_form_lock();
        break;
    case AMUI_FORM_FOLDER:
        if (amui_form_text(0)[0] == '\0') {
            amui_form_bad(AMUI_TEXT_FOLDER_NAME);
            break;
        }
        if (amui_form_changed(0)) {
            folders_rename(amui_form_text(0));
        }
        amui_form_close();
        amui_set_open(FOLDERS_EDIT);
        break;
    case AMUI_FORM_TOPIC:
        amui_form_topic();
        break;
    case AMUI_FORM_TAG:
        amui_form_tag();
        break;
    case AMUI_FORM_RANK:
        amui_form_rank();
        break;
    case AMUI_FORM_COMMUNITY:
        amui_form_community();
        break;
    case AMUI_FORM_MANAGE:
        amui_form_managed();
        break;
    case AMUI_FORM_DEVICE:
        amui_form_device();
        break;
    case AMUI_FORM_DAYS:
        amui_form_days();
        break;
    case AMUI_FORM_PAYMENT:
        amui_form_payment();
        break;
    case AMUI_FORM_EXPORT:
        amui_form_export();
        break;
    case AMUI_FORM_SECRET:
        amui_form_password();
        break;
    case AMUI_FORM_MAILED:
        amui_form_mailed();
        break;
    case AMUI_FORM_LOGMAIL:
    case AMUI_FORM_LOGCODE:
    case AMUI_FORM_RECOVER:
        amui_form_coded();
        break;
    case AMUI_FORM_MUTE:
        amui_form_mute();
        break;
    case AMUI_FORM_NUMBER:
        amui_form_number();
        break;
    case AMUI_FORM_CARD:
        amui_form_card();
        break;
    case AMUI_FORM_BUSINESS:
        amui_form_business();
        break;
    case AMUI_FORM_SHOP:
    case AMUI_FORM_PLACE:
        amui_form_place();
        break;
    case AMUI_FORM_TODO:
        amui_form_todo();
        break;
    case AMUI_FORM_TASKS:
        amui_form_tasks();
        break;
    case AMUI_FORM_ANSWER:
        amui_form_answer();
        break;
    case AMUI_FORM_BLOCK:
        amui_form_block();
        break;
    case AMUI_FORM_MODERATE:
        amui_form_moderate();
        break;
    case AMUI_FORM_STORY:
        amui_form_story();
        break;
    case AMUI_FORM_REPORT:
        amui_form_report();
        break;
    case AMUI_FORM_KEY:
        amui_form_key();
        break;
    case AMUI_FORM_GIVE:
        amui_form_give();
        break;
    default:
        amui_form_poll();
        break;
    }
}

static void amui_form_goto(void)
{
    amui.form.go_beats = 0;
    SetAttrs(amui.form.box, MUIA_Window_ActiveObject,
             (ULONG)amui.form.field[amui.form.go], TAG_DONE);
}

static void amui_form_do(int what)
{
    amui_fields *f = &amui.form;
    int there;
    int k;

    if (f->box == 0 || amui.busy) {
        return;
    }
    if (what == AMUI_FORM_TYPED) {
        if (f->look.bad != 0) {
            amui_form_bad(0);
        }
        if (f->what == AMUI_FORM_PLACE || f->what == AMUI_FORM_SHOP) {
            amui_form_place_typed();
        }
        /* not now: keys pressed while the box is laid out are lost */
        f->rows_beats = 3;
    } else if (what >= AMUI_FORM_ENTER) { /* the next field, or done */
        k = what - AMUI_FORM_ENTER + 1;
        there = k < f->count && f->shown[k];
        amui_form_rows();
        while (k < f->count && !f->shown[k]) {
            ++k;
        }
        if (k < f->count) {
            f->go = k;
            f->go_beats = 2; /* a new row is no place to go to yet */
            if (there) {
                amui_form_goto();
            }
        } else {
            amui_form_go();
        }
    } else if (what >= AMUI_FORM_CHOSE) {
        f->right = what - AMUI_FORM_CHOSE;
        for (k = 0; k < f->count; ++k) {
            amui_redraw(f->mark[k]);
        }
    } else if (what == DV_FORM_CREDIT) {
        (void)tg_platform_open_url(PLACES_CREDIT_PAGE);
    } else if (what >= DV_FORM_ROW) {
        amui_form_place_send(what - DV_FORM_ROW);
    } else if (what >= DV_FORM_CHECK) {
        k = what - DV_FORM_CHECK;
        f->look.on[k] = !f->look.on[k];
        if (f->what == AMUI_FORM_POLL && k != 1 && f->look.on[k]) {
            /* only who can be told adds answers, and none to a quiz */
            amui_poll_kind &= ~TG_MTPROTO_POLL_NEW_ADD;
            if (k == 2) {
                amui_poll_kind &= ~TG_MTPROTO_POLL_NEW_FINAL;
            }
            amui_poll_more();
        }
        if (f->what == AMUI_FORM_LOCK || f->what == AMUI_FORM_SECRET) {
            for (k = 1; k < f->count; ++k) { /* the new one's */
                amui_form_row_show(k, !f->look.on[0]);
            }
        }
        if (f->what == AMUI_FORM_POLL && k > 0) {
            if (f->look.on[k]) { /* a quiz has one right answer */
                f->look.on[3 - k] = 0;
            }
            for (k = 1; k <= TG_GUI_POLL_NEW_ANSWERS; ++k) {
                amui_show_me(f->mark[k], f->look.on[2]);
            }
            amui_form_rows();
        }
        amui_redraw(f->foot);
    } else if (what == DV_FORM_PICK && f->what == AMUI_FORM_POLL) {
        amui_poll_menu();
    } else if (what == DV_FORM_PICK && f->what == AMUI_FORM_EXPORT) {
        amui_export_menu();
    } else if (what == DV_FORM_PICK) {
        amui_own_menu();
    } else if (what == DV_SEND_GO) {
        amui_form_go();
    } else {
        if (f->what == AMUI_FORM_POLL) {
            amui_poll_kind = 0U;
            memset(&amui_poll, 0, sizeof(amui_poll));
        }
        k = f->what;
        amui_form_close();
        if (k == AMUI_FORM_FOLDER) { /* back where it was asked */
            amui_set_open(FOLDERS_EDIT);
        } else if (amui_form_proxy(k)) {
            amui_set_open(PROXIES_PAGE);
        } else if (k == AMUI_FORM_MANAGE || k == AMUI_FORM_EDIT ||
                   k == AMUI_FORM_GIVE || k == AMUI_FORM_DAYS ||
                   k == AMUI_FORM_BUSINESS || k == AMUI_FORM_SHOP ||
                   k == AMUI_FORM_DEVICE || k == AMUI_FORM_PAYMENT) {
            amui_set_open(amui.set.page);
        }
    }
}

/* ---- The paperclip's menu ---- */

static void amui_attach(void);

static void amui_clip_item(int id, int icon, const char *text)
{
    unsigned long n;
    dv_menu_item *item = &amui.actions.item[amui.actions.count];

    amui_chat_item(id, icon, text);
    n = (unsigned long)strlen(item->text);
    while (n > 0UL && item->text[n - 1UL] == '.') {
        item->text[--n] = '\0';
    }
}

static void amui_clip_menu(void)
{
    unsigned long peer = tg_gui_session_current_peer_index();

    if (amui_swap() != 0) { /* the file of the message being changed */
        amui_attach();
        return;
    }
    if (!amui_can_attach()) {
        return;
    }
    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_clip_item(AMUI_CLIP_FILE, DV_ICON_FILE, AMUI_TEXT_FILE);
    if (peer == TG_GUI_SAVED_PEER_INDEX ||
        tg_gui_session_chat_kind(peer) != 0) {
        amui_clip_item(AMUI_CLIP_POLL, DV_ICON_POLL, TG_STR(MSG_G_POLL));
    }
    if (tg_gui_session_premium()) {
        amui_clip_item(AMUI_CLIP_TODO, DV_ICON_CHECK,
                       TG_STR(MSG_X_CHECKLIST));
    }
    amui_clip_item(AMUI_CLIP_PLACE, DV_ICON_PLACE, TG_STR(MSG_G_LOCATION));
    amui_clip_item(AMUI_CLIP_CARD, DV_ICON_PERSON, TG_STR(MSG_G_CONTACT));
    amui_clip_item(AMUI_CLIP_DICE, DV_ICON_DICE, TG_STR(MSG_G_DICE));
    amui.popup_what = AMUI_POPUP_CLIP;
    amui.popup_left = 0;
    amui.popup_up = 1;
    amui_popup_show();
}

static void amui_clip_throws(void)
{
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(AMUI_CLIP_THROW, -1, TG_STR(MSG_W_DICE_DICE));
    amui_chat_item(AMUI_CLIP_THROW + 1, -1, TG_STR(MSG_W_DICE_DARTS));
    amui_chat_item(AMUI_CLIP_THROW + 2, -1, TG_STR(MSG_W_DICE_BASKET));
    amui_chat_item(AMUI_CLIP_THROW + 3, -1, TG_STR(MSG_W_DICE_FOOTBALL));
    amui_chat_item(AMUI_CLIP_THROW + 4, -1, TG_STR(MSG_W_DICE_BOWLING));
    amui_chat_item(AMUI_CLIP_THROW + 5, -1, TG_STR(MSG_W_DICE_SLOT));
    amui.popup_what = AMUI_POPUP_CLIP;
    amui.popup_up = 1;
    amui_popup_show();
}

/* The menu of the button of the mentions, or of the reactions. */
static void amui_jump_menu(int which)
{
    if (amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    amui_chat_item(which, DV_ICON_CHECKS,
                   which == DV_JUMP_VOTED   ? TG_STR(MSG_M_READ_VOTES)
                   : which == DV_JUMP_LOVED ? TG_STR(MSG_M_READ_LOVED)
                                          : TG_STR(MSG_M_READ_NAMED));
    amui.popup_what = AMUI_POPUP_JUMP;
    amui.popup_left = 1;
    amui_popup_show();
}

static void amui_jump_do(int which)
{
    char why[AMUI_WHY];
    int rc;

    amui.busy = 1;
    rc = tg_gui_session_marks_read(which - DV_JUMP_NAMED, why, sizeof(why),
                                   stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_refused(rc == -2 ? 1 : 2, why);
    }
    amui_redraw(amui.chat);
}

static void amui_clip_do(int what)
{
    static const char *const thrown[6] = {
        "\xf0\x9f\x8e\xb2", "\xf0\x9f\x8e\xaf", "\xf0\x9f\x8f\x80",
        "\xe2\x9a\xbd", "\xf0\x9f\x8e\xb3", "\xf0\x9f\x8e\xb0"};
    char why[AMUI_WHY];
    int rc;

    if (what == AMUI_CLIP_FILE) {
        amui_attach();
    } else if (what == AMUI_CLIP_POLL) {
        amui_form_open(AMUI_FORM_POLL);
    } else if (what == AMUI_CLIP_TODO) {
        amui_form_open(AMUI_FORM_TODO);
    } else if (what == AMUI_CLIP_PLACE) {
        amui_form_open(AMUI_FORM_PLACE);
    } else if (what == AMUI_CLIP_CARD) {
        amui_form_open(AMUI_FORM_CARD);
    } else if (what == AMUI_CLIP_DICE) {
        amui_clip_throws();
    } else if (what >= AMUI_CLIP_THROW && what < AMUI_CLIP_THROW + 6) {
        amui_answers();
        rc = tg_gui_session_send_dice(thrown[what - AMUI_CLIP_THROW], why,
                                      sizeof(why), stdout);
        amui_form_sent(rc, why, TG_STR(MSG_ST_THROWN));
    }
}

/* Something of the menu was clicked, or it lost the keyboard. */
static void amui_carry_do(int what)
{
    if (!carry_turn(what)) {
        if (what == CARRY_OTHER) {
            amui_forward_begin(AMUI_FORWARD_AGAIN, 0);
            amui_activate(amui.search);
            return;
        }
        carry_drop();
        amui_go_icon();
    }
    amui_bar();
    amui_activate(amui.input);
}

static void amui_popup(int at)
{
    tg_gui_state *s = amui.state;
    int what;
    int mi;
    int rc;

    if (amui.popup == 0 || amui.busy || (at < 0 && -at != amui.popup_no)) {
        return;
    }
    if (amui.popup_what == AMUI_POPUP_HOW && at >= DV_POPUP_REACT) {
        amui_popup_close();
        amui_how_effect(at - DV_POPUP_REACT);
        return;
    }
    if (amui.popup_what == AMUI_POPUP_SET && at >= DV_POPUP_REACT) {
        amui_popup_close();
        amui.busy = 1;
        habits_quick_set(s, amui.actions.react[at - DV_POPUP_REACT]);
        amui.busy = 0;
        amui_set_show();
        amui_set_say(s->status);
        s->status[0] = '\0';
        return;
    }
    if (amui.popup_what != AMUI_POPUP_MESSAGE && at >= 0) {
        int whose = amui.popup_what;

        what = amui.actions.item[at].id;
        amui_popup_close();
        if (whose == AMUI_POPUP_CHAT) {
            amui_chat_do(what);
        } else if (whose == AMUI_POPUP_PICK) {
            amui_picks(what);
        } else if (whose == AMUI_POPUP_HOW) {
            amui_how_do(what);
        } else if (whose == AMUI_POPUP_ABROAD) {
            amui_abroad_do(what);
        } else if (whose == AMUI_POPUP_LATER) {
            amui_later_do(what);
        } else if (whose == AMUI_POPUP_JUMP) {
            amui_jump_do(what);
        } else if (whose == AMUI_POPUP_ROW) {
            amui_row_do(what);
        } else if (whose == AMUI_POPUP_PUT) {
            amui_put_do(what);
        } else if (whose == AMUI_POPUP_TAG) {
            amui_tag_do(what);
        } else if (whose == AMUI_POPUP_TRAY) {
            amui_tray_chose(what);
        } else if (whose == AMUI_POPUP_RAIL) {
            amui_rail_do(what);
        } else if (whose == AMUI_POPUP_CLIP) {
            amui_clip_do(what);
        } else if (whose == AMUI_POPUP_PERSON) {
            amui_person_do(what);
        } else if (whose == AMUI_POPUP_PACK) {
            amui_pack_do(what);
        } else if (whose == AMUI_POPUP_SAVED) {
            amui_saved_do(what);
        } else if (whose == AMUI_POPUP_HIT) {
            amui_hit_do(what);
        } else if (whose == AMUI_POPUP_SET) {
            amui_set_choose(what);
        } else if (whose == AMUI_POPUP_REPORT) {
            amui_report_do(what);
        } else if (whose == AMUI_POPUP_OWN) {
            amui_own_do(what);
        } else if (whose == AMUI_POPUP_EXPORT) {
            amui_export_do(what);
        } else if (whose == AMUI_POPUP_POLL) {
            amui_poll_do(what);
        } else if (whose == AMUI_POPUP_AWAY) {
            amui_away_do(what);
        } else if (whose == AMUI_POPUP_SENDER) {
            amui_sender_do(what);
        } else if (whose == AMUI_POPUP_PINNED) {
            amui_pinned_do(what);
        } else if (whose == AMUI_POPUP_TIMER) {
            amui_timer_do(what);
        } else if (whose == AMUI_POPUP_PROXY) {
            amui_proxy_do(what);
        } else if (whose == AMUI_POPUP_WAIT) {
            amui_wait_do(what);
        } else if (whose == AMUI_POPUP_KIND) {
            amui_found_look(what - AMUI_FOUND_KIND);
        } else if (whose == AMUI_POPUP_ANSWER) {
            amui_answer_do(what);
        } else if (whose == AMUI_POPUP_CARRY) {
            amui_carry_do(what);
        } else {
            amui_edit_do(what);
        }
        return;
    }
    if (at < 0 || !tg_gui_context_follow(s)) {
        amui_popup_close();
        return;
    }
    mi = s->ctx_msg;
    if (at >= DV_POPUP_REACT) {
        unsigned long cp = amui.actions.react[at - DV_POPUP_REACT];

        amui_popup_close();
        if (cp == 0UL) { /* the arrow: every reaction, in the menu's place */
            s->ctx_visible = 1;
            amui_popup_reactions(1);
            amui.actions.count = 0;
            amui_popup_show();
            return;
        }
        if (cp == DV_POPUP_OWN) { /* out of the emoji's panel */
            unsigned long id = s->messages[mi].id;

            if (amui.emoji_on) {
                amui_emoji(-1);
            }
            amui.tray.tab = DV_TRAY_EMOJI;
            amui_emoji(-1);
            amui.react_id = id;
            amui.tray.emoji.bare = 1;
            amui.tray.only = 1;
            if (amui.tray.pack == 0 && amui.tray.packs > 0) {
                amui_tray_load(TG_GUI_STICKER_TAB_PACK);
            }
            amui_redraw(amui.chat);
            return;
        }
        s->status[0] = '\0';
        amui.busy = 1;
        rc = tg_gui_session_react(s->messages[mi].id, cp, stdout);
        amui.busy = 0;
        amui_changed();
        if (rc != 0) {
            amui_toast(s->status); /* why, in words */
        } else {
            amui_tags_new();
        }
        return;
    }
    what = amui.actions.item[at].id;
    amui_popup_close();
    if (what >= AMUI_STICKER_SET && what <= AMUI_GIF_KEEP) {
        amui.tray_hi = s->messages[mi].photo_id_hi;
        amui.tray_lo = s->messages[mi].photo_id_lo;
        amui_tray_chose(what);
    } else if (what == AMUI_TASKS_ADD) {
        amui_tasks_begin(mi);
    } else if (what == AMUI_REPLY_THERE) {
        amui_act(TG_GUI_CTX_REPLY, mi); /* with what is selected in it */
        amui_reply_elsewhere();
    } else if (what == AMUI_TRANSLATE_PART) {
        amui_translate_part();
    } else if (what == AMUI_SUMMARY) {
        amui.busy = 1;
        amui_tell(AMUI_TELL_SUMMARY, mi);
        amui.busy = 0;
    } else if (what == AMUI_COPY_LINK) {
        amui_copy_link(s->messages[mi].id);
    } else if (what == AMUI_THEIRS) {
        if (tg_gui_session_search_from_message(s->messages[mi].id)) {
            amui_find_theirs(s->messages[mi].sender);
        }
    } else if (what == AMUI_COPY_FILE_NAME) {
        static char name[TG_GUI_MSG_TEXT_MAX];

        dv_file_name(&s->messages[mi], name, sizeof(name));
        amui_toast(tg_gui_clip_write_text(name)
                       ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                       : TG_STR(MSG_ST_COPY_FAILED));
    } else if (what == AMUI_COPY_PHOTO) {
        amui_copy_photo(&s->messages[mi]);
    } else if (what == AMUI_REPORT) {
        amui_report(tg_gui_session_current_peer_index(), s->messages[mi].id);
    } else if (what == AMUI_MODERATE) {
        amui_moderate();
    } else if (what == AMUI_MESSAGE_STATS) {
        amui_stats_open(s->messages[mi].id);
    } else if (what != AMUI_READ_WHEN) { /* that one only tells */
        amui_act(what, mi);
    }
}

/* The strip of an answer: to another chat with it, or no answer. */
static void amui_answer_menu(void)
{
    const tg_gui_state *s = amui.state;
    const tg_gui_message *m = amui_editing();
    int page = amui.bar_what == AMUI_BAR_PAGE;

    amui_popup_close();
    if (amui.busy ||
        (!page && s->reply_to_id == 0UL && s->edit_to_id == 0UL)) {
        return;
    }
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    if (page || (m != 0 && m->has_photo)) {
        page = page || m->photo_is_link;
        amui_chat_item(AMUI_OVER, DV_ICON_PHOTO,
                       page ? (amui.over ? TG_STR(MSG_M_PAGE_DOWN)
                                         : TG_STR(MSG_M_PAGE_UP))
                            : (amui.over ? TG_STR(MSG_M_WORDS_DOWN)
                                         : TG_STR(MSG_M_WORDS_UP)));
    }
    if (amui.bar_what == AMUI_BAR_PAGE) {
        amui_chat_item(AMUI_WANTS, DV_ICON_CLOSE, TG_STR(MSG_M_PAGE_NONE));
        amui.popup_what = AMUI_POPUP_ANSWER;
        amui.popup_left = 0;
        amui.popup_up = 1;
        amui_popup_show();
        return;
    }
    if (s->edit_to_id == 0UL && !tg_gui_open_chat_is_self(s) &&
        !tg_gui_session_reply_is_there(s->reply_to_id)) {
        amui_chat_item(AMUI_REPLY_THERE, DV_ICON_REPLY,
                       TG_STR(MSG_M_REPLY_ELSEWHERE));
    }
    amui_chat_item(AMUI_WANTS, DV_ICON_CLOSE, TG_STR(MSG_W_CANCEL));
    amui.popup_what = AMUI_POPUP_ANSWER;
    amui.popup_left = 0;
    amui.popup_up = 1;
    amui_popup_show();
}

/* What the strip over the composer carries: how it goes. */
static void amui_carry_menu(void)
{
    amui_popup_close();
    if (amui.busy) {
        return;
    }
    carry_menu(&amui.actions);
    amui.popup_what = AMUI_POPUP_CARRY;
    amui.popup_left = 0;
    amui.popup_up = 1;
    amui_popup_show();
}

/* The cross of a strip, or ESC: the latest thing begun is given up. */
static void amui_cancel(int icon)
{
    const tg_gui_state *s = amui.state;

    if (icon == DV_ICON_CLIP &&
        (!export_on() || tg_gui_session_transfer_busy() == 2)) {
        tg_gui_session_transfer_cancel(); /* the loop sees it end */
        return;
    }
    if (amui.busy) {
        return;
    }
    if (icon == 0 && amui.menu_open) {
        amui_lists_page(0);
        return;
    }
    if (icon == DV_ICON_CLIP) {
        if (export_moves()) {
            tg_gui_session_transfer_cancel();
            (void)tg_gui_session_transfer_end(0, 0UL);
        }
        amui_export_over(EXPORT_IDLE);
        return;
    }
    if (rec_on() && icon == 0) {
        amui_record(0);
        return;
    }
    if (amui.emoji_on && icon == 0 && amui.tray.find[0] != '\0') {
        amui_tray_do(DV_TRAY_AT_CLEAR);
    } else if (amui.emoji_on && icon == 0) {
        amui_emoji(-1);
    } else if ((amui.forward_id != 0UL || amui.find ||
                amui.adding != 0UL) &&
               icon != DV_ICON_REPLY) {
        amui_pick_end();
        amui_activate(amui.input);
    } else if (amui.history.sel_id != 0UL && icon == 0) {
        amui.history.sel_id = 0UL;
        amui_redraw(amui.chat);
    } else if (s->pick_mode && icon == 0) {
        amui_picks_end();
    } else if (amui.bar_on && icon != DV_ICON_FORWARD &&
               amui.bar_what != AMUI_BAR_REPLY) {
        if (amui.bar_what == AMUI_BAR_CARRY) {
            carry_drop();
        } else {
            carry_page_off();
        }
        amui_bar();
        amui_go_icon();
        amui_activate(amui.input);
    } else if (amui.bar_on && icon != DV_ICON_FORWARD) {
        amui_compose_end();
        amui_activate(amui.input);
    } else if (s->in_filter || s->in_search) {
        amui_list_back();
    } else if (amui.side_on) {
        if (amui.about.pick_count > 0) {
            amui.about.pick_count = 0;
            amui_side_draw();
        } else if (amui.about.words[0] != '\0') {
            amui_seek_turn();
        } else if (amui.about.view != COLUMN_PAGE) {
            amui_side_view(COLUMN_PAGE);
        } else {
            amui_side(0);
        }
    } else if (tg_gui_session_in_comments()) {
        amui_comments_back();
    }
}

/* The message the composer's strip is about, in view. */
static void amui_show(void)
{
    const tg_gui_state *s = amui.state;

    if (amui.bar_what == AMUI_BAR_CARRY) {
        amui_carry_menu();
        return;
    }
    if (amui.bar_what == AMUI_BAR_PAGE ||
        tg_gui_session_reply_is_there(s->reply_to_id)) {
        return; /* it is not in this chat */
    }
    (void)amui_center(s->edit_to_id != 0UL ? s->edit_to_id : s->reply_to_id);
}

/* ---- A question ---- */

static void amui_hand(struct Window *win, int on);

static int amui_ask_event(Object *obj, amui_view *v,
                          const struct IntuiMessage *msg, int x, int y)
{
    amui_paint paint;
    dv_canvas c;
    int over;

    amui_canvas(&c, &paint, 0);
    over = amui.font != 0 ? dv_ask_at(&c, &amui.ask, x, y) : 0;
    if (msg->Class == IDCMP_MOUSEMOVE) {
        if (over != v->over) {
            if (amui.ask.look != 0) { /* links */
                amui_hand(_window(obj), over != 0);
            }
            v->over = over;
            amui_redraw(obj);
        }
        return 0;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS) {
        if (msg->Code == SELECTDOWN) {
            v->down = over;
        } else if (msg->Code == SELECTUP && over != 0 && over == v->down) {
            amui.ask_said = dv_ask_said(&amui.ask, over);
        }
        return msg->Code == SELECTDOWN;
    }
    if (msg->Class != IDCMP_RAWKEY ||
        (msg->Code & IECODE_UP_PREFIX) != 0) {
        return 0;
    }
    if (msg->Code == RAWKEY_ESCAPE) {
        amui.ask_said = 0;
    } else if (msg->Code == RAWKEY_RETURN || msg->Code == RAWKEY_KP_ENTER) {
        amui.ask_said = dv_ask_said(&amui.ask, amui.ask.enter);
    } else {
        return 0;
    }
    return 1;
}

/* 1 = these answers take something away: Telegram has them in red. */
static int amui_ask_red(const char *answers)
{
    const char *red[9];
    int k;

    red[0] = TG_STR(MSG_RQ_DELETE_CANCEL);
    red[1] = TG_STR(MSG_RQ_REMOVE_CANCEL);
    red[2] = TG_STR(MSG_RQ_LEAVE_CANCEL);
    red[3] = TG_STR(MSG_RQ_TAKE_AWAY_CANCEL);
    red[4] = TG_STR(MSG_RQ_REVOKE_CANCEL);
    red[5] = TG_STR(MSG_RQ_LOG_OUT_ALL_CANCEL);
    red[6] = TG_STR(MSG_RQ_END_THEM_CANCEL);
    red[7] = TG_STR(MSG_RQ_END_THE_OTHERS_CLOSE);
    red[8] = TG_STR(MSG_RQ_BLOCK_CANCEL);
    for (k = 0; k < 9 && strcmp(red[k], answers) != 0; ++k) {
    }
    return k < 9;
}

/* Asked over the window `over`, and waited for as MUI's own requesters are:
   the answers from 1, the way out (the last) 0. With `gone` the answers take
   something away. */
/* Shows what amui.ask has and waits for the answer. */
static int amui_ask_run(Object *over, const char *title, const char *text,
                        const char *answers)
{
    struct Screen *screen = 0;
    ULONG signals = 0;
    ULONG open = 0;
    amui_paint paint;
    dv_canvas c;
    int quit = 0;

    amui.ask_said = -1;
    GetAttr(MUIA_Window_Screen, over, (ULONG *)&screen);
    amui_canvas(&c, &paint, 0);
    if (screen != 0 && amui.font != 0 &&
        dv_ask_h(&c, &amui.ask) < screen->Height - 40) {
        amui.ask_box = MUI_NewObject(
            MUIC_Window, MUIA_Window_RefWindow, (ULONG)over,
            MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered,
            MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered,
            MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
            MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
            MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
            MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
            MUIA_Window_RootObject,
            (ULONG)MUI_NewObject(
                MUIC_Group, MUIA_Group_Spacing, 0, MUIA_InnerLeft, 1,
                MUIA_InnerRight, 1, MUIA_InnerTop, 1, MUIA_InnerBottom, 1,
                MUIA_Background, (ULONG)AMUI_EDGE, MUIA_Group_Child,
                (ULONG)amui_view_new(AMUI_ASK, 0), TAG_DONE),
            TAG_DONE);
    }
    if (amui.ask_box != 0) {
        DoMethod(amui.app, OM_ADDMEMBER, (ULONG)amui.ask_box);
        SetAttrs(over, MUIA_Window_Sleep, TRUE, TAG_DONE);
        SetAttrs(amui.ask_box, MUIA_Window_Open, TRUE, TAG_DONE);
        GetAttr(MUIA_Window_Open, amui.ask_box, &open);
    }
    while (open && amui.ask_said < 0) {
        if (DoMethod(amui.app, MUIM_Application_NewInput, (ULONG)&signals) ==
            (ULONG)MUIV_Application_ReturnID_Quit) {
            quit = 1;
            break;
        }
        if (amui.beat_due) { /* as in amui_loop() */
            amui.beat_due = 0;
            amui_beat();
            signals = 0;
            continue;
        }
        if (amui.ask_said < 0 && signals != 0) {
            signals = Wait(signals | SIGBREAKF_CTRL_C);
            if ((signals & SIGBREAKF_CTRL_C) != 0) {
                (void)SetSignal(SIGBREAKF_CTRL_C, SIGBREAKF_CTRL_C);
                break;
            }
        }
    }
    if (amui.ask_box != 0) {
        Object *box = amui.ask_box;

        amui.ask_box = 0;
        amui.hand = amui.ask.look != 0 ? 0 : amui.hand; /* it goes too */
        SetAttrs(box, MUIA_Window_Open, FALSE, TAG_DONE);
        DoMethod(amui.app, OM_REMMEMBER, (ULONG)box);
        MUI_DisposeObject(box);
        SetAttrs(over, MUIA_Window_Sleep, FALSE, MUIA_Window_Activate, TRUE,
                 TAG_DONE);
    }
    if (quit) { /* for amui_loop() */
        DoMethod(amui.app, MUIM_Application_ReturnID,
                 MUIV_Application_ReturnID_Quit);
    }
    if (!open) { /* no room or no memory for ours */
        return (int)MUI_Request(amui.app, over, 0, (char *)title,
                                (char *)answers, (char *)"%s", (ULONG)text);
    }
    return amui.ask_said < 0 ? 0 : amui.ask_said;
}

static int amui_ask(Object *over, const char *title, const char *text,
                    const char *answers, int gone)
{
    if (amui.ask_box != 0 || amui.handling) {
        return 0;
    }
    dv_ask_set(&amui.ask, title, text, answers,
               gone || amui_ask_red(answers));
    return amui_ask_run(over, title, text, answers);
}

/* The same with the look of "Support development". */
static int amui_ask_love(Object *over, const char *title, const char *text,
                         const char *answers)
{
    if (amui.ask_box != 0 || amui.handling) {
        return 0;
    }
    dv_love_set(&amui.ask, title, text, answers, TG_STR(MSG_G_OPEN));
    return amui_ask_run(over, title, text, answers);
}

/* "About"; `text` is what a plain requester has instead. */
static int amui_ask_about(Object *over, const char *version,
                          const char *newer, const char *body,
                          const char *text, const char *answers)
{
    if (amui.ask_box != 0 || amui.handling) {
        return 0;
    }
    if (!dv_about_set(&amui.ask, TG_APP_TITLE, version, newer, body,
                      answers)) {
        dv_ask_set(&amui.ask, TG_STR(MSG_ABOUT_TITLE), text, answers, 0);
    }
    return amui_ask_run(over, TG_STR(MSG_ABOUT_TITLE), text, answers);
}

/* With a box open the window under it sleeps and takes no key: when it
   comes to the front (a menu closed, a click on it), the box does. */
static void amui_box_front(void)
{
    Object *box = amui.ask_box != 0    ? amui.ask_box
                  : amui.crop != 0     ? amui.crop
                  : amui.box != 0      ? amui.box
                  : amui.dates != 0    ? amui.dates
                  : amui.form.box != 0 ? amui.form.box
                                       : amui.prefs;
    ULONG here = 0;

    if (box == 0 || amui.popup != 0) {
        return;
    }
    GetAttr(MUIA_Window_Activate, amui.window, &here);
    if (here) {
        SetAttrs(box, MUIA_Window_Activate, TRUE, TAG_DONE);
    }
}

/* 1 = profile pictures came since the last look. */
static int amui_avatars_arrived(void)
{
    unsigned long now = tg_gui_draw_avatars_gen;

    if (amui.avatars == now) {
        return 0;
    }
    if (now - amui.avatars > TG_GUI_DRAW_AVATARS) {
        amui.avatars = now - TG_GUI_DRAW_AVATARS;
    }
    for (; amui.avatars != now; ++amui.avatars) {
        int k = (int)(amui.avatars % TG_GUI_DRAW_AVATARS);

        dv_pictures_avatar_arrived(tg_gui_draw_avatars_hi[k],
                                   tg_gui_draw_avatars_lo[k]);
    }
    return 1;
}

static void amui_tip_beat(void);
static void amui_tip_end(void);

/* When the message whose menu is open was read: the menu does not wait
   for it. */
static void amui_read_when(void)
{
    dv_menu_item *item = &amui.actions.item[amui.actions.count - 1];
    unsigned long id = amui.read_id;
    Object *view = 0;
    char when[20];
    char *colon;
    int rc;

    amui.read_id = 0UL;
    if (amui.popup == 0 || amui.popup_what != AMUI_POPUP_MESSAGE ||
        amui.actions.count < 1 || item->id != AMUI_READ_WHEN) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_read_when(id, when, stdout);
    amui.busy = 0;
    tg_locale_format(item->text, sizeof(item->text), TG_STR(MSG_X_READ_WHEN),
                     when);
    colon = strchr(item->text, ':');
    if (rc != 0 && colon != 0) { /* read, and no more is told */
        while (colon > item->text && colon[-1] == ' ') {
            --colon;
        }
        *colon = '\0';
    }
    if (amui.popup != 0) {
        GetAttr(MUIA_Window_RootObject, amui.popup, (ULONG *)&view);
        amui_redraw(view);
    }
}

static void amui_people(int row);

/* Nobody has been here for as long as was chosen: as Ctrl+L, and what is
   open over the window goes first. A film that plays or a chat that is
   being exported is not left alone. 1 = locked. */
static int amui_away_beat(void)
{
    unsigned long now = (unsigned long)time(0);

    if (amui.touched == 0UL || amui.touched > now || export_on() ||
        (cine_film() != 0 && !cine_held())) {
        amui.touched = now;
    }
    if (!habits_away(amui.touched, now) || !tg_gui_passcode_is_set() ||
        amui.ask_box != 0 || amui.handling || rec_on()) {
        return 0;
    }
    amui_popup_close();
    amui_view_close();
    amui_tale_close();
    amui_dates_close();
    amui_box_close();
    amui_set_close();
    amui_form_close();
    amui_lock_page(TG_STR(MSG_W_UNLOCK_INFO), 0);
    return 1;
}

/* ---- A newer Amigram ---- */

/* While it comes: how much of it is here, and MUI does what is its own.
   1 = the window was closed. */
static int amui_update_tap(unsigned long done, unsigned long size)
{
    int part = size >= 100UL ? (int)(done / (size / 100UL)) : 100;
    char *at = strstr(amui.toast, "...");

    if (part != amui.new_part && at != 0) {
        amui.new_part = part;
        sprintf(at, "... %d%%", part > 100 ? 100 : part);
        amui.toast_beats = AMUI_TOAST_BEATS;
        amui_redraw(amui.chat);
    }
    if (!amui.pumping && !amui.handling) {
        amui.pumping = 1;
        DoMethod(amui.app, MUIM_Application_InputBuffered);
        amui.pumping = 0;
    }
    return amui.stop;
}

/* The texts say Amigram.old: the program's file may have another name. */
static void amui_update_named(char *text, unsigned long size)
{
    static const char said[] = "Amigram.old";
    char path[300];
    const char *name;
    char *at = strstr(text, said);
    size_t n;

    if (at == 0 || !accounts_program(path, sizeof(path))) {
        return;
    }
    name = (const char *)FilePart((STRPTR)path);
    n = strlen(name);
    if (n == 0U || strlen(text) + n + 5U > size) {
        return;
    }
    memmove(at + n, at + sizeof(said) - 5U,
            strlen(at + sizeof(said) - 5U) + 1U);
    memcpy(at, name, n);
}

/* It is fetched and takes the place of this one, `ask` = after a question;
   the program begins again then, if the user wants. */
static void amui_update(int ask)
{
    static char text[700];
    char version[24];
    char why[AMUI_WHY];
    int rc;

    tg_gui_window_copy(version, sizeof(version),
                       tg_gui_session_update_newer());
    if (version[0] == '\0' || !tg_gui_session_update_can_install() ||
        amui.busy || amui.state->mode != TG_GUI_MODE_CHAT) {
        return;
    }
    tg_locale_format(text, sizeof(text), TG_STR(MSG_X_UPDATE_OFFER), version,
                     TG_VERSION);
    amui_update_named(text, sizeof(text));
    if (ask && amui_ask(amui.window, TG_STR(MSG_UPDATE_TITLE), text,
                        TG_STR(MSG_UPDATE_BUTTONS), 0) != 1) {
        return;
    }
    tg_locale_format(text, sizeof(text), TG_STR(MSG_UPDATE_FETCHING),
                     version);
    amui_toast(text);
    why[0] = '\0';
    amui.new_part = -1;
    amui.busy = 1;
    tg_gui_session_file_tap = amui_update_tap;
    rc = tg_gui_session_update_install(version, why, sizeof(why), stdout);
    tg_gui_session_file_tap = 0;
    amui.busy = 0;
    amui.toast_beats = 1;
    if (amui.stop) {
        return;
    }
    if (rc != 0) {
        (void)amui_ask(amui.window, TG_STR(MSG_UPDATE_TITLE),
                       why[0] != '\0' ? why : TG_STR(MSG_UPDATE_FAILED),
                       TG_STR(MSG_RQ_OK), 0);
        return;
    }
    tg_locale_format(text, sizeof(text), TG_STR(MSG_UPDATE_RESTART_TEXT),
                     version);
    amui_update_named(text, sizeof(text));
    if (amui_ask(amui.window, TG_STR(MSG_UPDATE_TITLE), text,
                 TG_STR(MSG_UPDATE_RESTART_BUTTONS), 0) == 1) {
        accounts_again();
        DoMethod(amui.app, MUIM_Application_ReturnID,
                 MUIV_Application_ReturnID_Quit);
    }
}

/* Once a day, never while something is going on or being written. */
static void amui_update_beat(void)
{
    char line[TG_GUI_NAME_MAX];
    unsigned long now = (unsigned long)time(0);
    int looks = amui.state->update_can && amui.state->update_check;
    int rc;

    if (looks && !amui.new_looks) { /* a minute after the start */
        amui.new_when = now + (amui.new_when == 0UL ? 60UL : 0UL);
    }
    amui.new_looks = looks;
    if (!looks || now < amui.new_when || amui.handling || amui.box != 0 ||
        amui.ask_box != 0 || amui.popup != 0 || amui.prefs != 0 ||
        amui.form.box != 0 || amui.view != 0 || amui.tale_view != 0 ||
        amui.state->input[0] != '\0' || rec_on() || export_on() ||
        !tg_gui_session_is_open() || tg_gui_session_transfer_busy() ||
        tg_gui_session_link_failures() != 0UL) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_update_look(line, sizeof(line), stdout);
    amui.busy = 0;
    amui.new_when = now + (rc < 0 ? 600UL : rc == 2 ? 20UL : 3600UL);
    if (rc == 1) {
        amui_update(!amui.state->update_auto);
    }
}

static void amui_beat(void)
{
    int changed = 0;

    amui_proxy_beat();
    amui_beside_look();
    amui_tip_beat();
    amui_heard_beat();
    amui_once_beat();
    amui_record_beat();
    amui_films_beat();
    amui_box_front();
    amui_share_beat();
    if (amui.toast_beats > 0 && --amui.toast_beats == 0) {
        amui_redraw(amui.chat);
        amui_redraw(amui.view);
        amui_redraw(amui.tale_view);
        amui_redraw(amui.set_view);
    }
    if (amui.dated_beats > 0 && --amui.dated_beats == 0) {
        amui.history.dated = 0;
        amui_redraw(amui.chat);
    }
    if (amui.lit_beats > 0 && --amui.lit_beats == 0) {
        amui.history.lit = 0UL;
        amui_redraw(amui.chat);
    }
    if (++amui.blink % AMUI_BLINK_BEATS == 0) {
        Object *obj = amui.box != 0 ? amui.caption.obj : amui.input;

        if (amui_data(obj)->shown && amui_data(obj)->active) {
            amui_redraw(obj);
        }
    }
    if (!amui.busy) {
        tg_gui_rexx_event_turn(amui.state);
    }
    if (amui.locked) {
        amui_tale_close(); /* nor is that to be seen */
    }
    if (amui.busy || amui.locked) {
        return;
    }
    if (amui.state->pick_mode && tg_gui_pick_count(amui.state) == 0) {
        amui_picks_end(); /* its messages are gone */
    }
    if (amui.form.go_beats > 0 && --amui.form.go_beats == 0) {
        amui_form_goto();
    }
    if (amui.form.rows_beats > 0 && --amui.form.rows_beats == 0) {
        amui_form_rows();
    }
    if (amui.state->mode != TG_GUI_MODE_CHAT) {
        amui_login_beat();
        return;
    }
    if (amui_away_beat() || amui_connect_again()) {
        return;
    }
    if (!amui.closed_asked && amui.ask_box == 0 && !amui.handling &&
        tg_gui_session_closed_reason()[0] != '\0') {
        if (amui_session_closed()) {
            DoMethod(amui.app, MUIM_Application_ReturnID,
                     MUIV_Application_ReturnID_Quit);
        }
        return;
    }
    if (amui.files_moved) {
        amui_files_show(0);
    }
    if (amui.read_id != 0UL) {
        amui_read_when();
    }
    amui_photo_wanted();
    if (amui.box == 0 && tg_gui_session_is_open() &&
        tg_gui_session_link_failures() == 0UL) {
        int more;

        amui.busy = 1;
        more = carry_beat(stdout);
        amui.busy = 0;
        if (more) {
            amui_bar();
        }
    }
    if (amui.search_beats > 0 && --amui.search_beats == 0) {
        amui_search_telegram();
    }
    if (amui.seek_beats > 0 && --amui.seek_beats == 0) {
        amui_seek(1);
    }
    amui_side_near();
    amui_tray_seek();
    amui_finds_seek();
    if (amui.smiles_beat) {
        amui.smiles_beat = 0;
        if (amui.people_at >= 0 && !amui.busy &&
            amui.state->input[amui.people_at] == ':') {
            amui_people(-1);
        }
    }
    amui_files_next(); /* it may have waited for something sent */
    amui_stats_beat();
    amui_article_beat();
    amui_export_step();
    amui_in_front();
    amui.busy = 1;
    /* a proxy that failed is let be for a while, unless the connection
       there was still goes on */
    if (tg_gui_session_is_open() &&
        (tg_proxy_state(0) != TG_PROXY_FAILED || tg_proxy_due() ||
         tg_gui_session_link_failures() == 0UL)) {
        if (tg_gui_session_link_failures() == 0UL) {
            (void)tg_gui_session_presence(!amui.state->notify_away, stdout);
        }
        if (amui.fresh == 2 && tg_gui_session_link_failures() == 0UL) {
            /* its pinned message and how many are in it, before any
               picture; at the next beat a look at the network, which
               brings the reactions */
            changed |= tg_gui_session_pinned_step(stdout);
            changed |= column_step(&amui.about, amui.state, amui.side_on);
        } else if (amui.fresh == 1) {
            changed |= stranger_step(amui.state, &amui.about);
            amui.beats = AMUI_TICK_BEATS - 1;
        } else if (tg_gui_session_avatars_pending()) {
            (void)tg_gui_session_avatars_step(stdout);
        }
        if (amui.fresh > 0) {
            --amui.fresh;
        } else if (amui.dates != 0 && days_step(&amui.cal, stdout)) {
            amui_redraw(amui.dates_view);
        } else if (tg_gui_session_own_emoji_step(stdout)) {
            changed = 1;
        } else if (tg_gui_session_photo_pending()) {
            int k = 5;

            do { /* the small ones, stickers and emoji, are many */
                changed |= tg_gui_session_photo_step(stdout);
            } while (--k > 0 && tg_gui_session_photo_pending() &&
                     tg_gui_session_photo_small());
        } else if (tg_gui_session_faces_step(stdout)) {
            ++amui.state->msg_gen; /* some messages are taller now */
            changed = 1;
        } else if (tg_gui_session_effects_step(stdout)) {
            changed = 1;
        } else if (amui_tray_face()) {
            amui_redraw(amui.chat);
        } else if (tg_gui_session_moving_pending()) {
            int same = amui.pictures == tg_gui_draw_pictures_gen;

            (void)tg_gui_session_moving_step(stdout);
            if (same) { /* no still has changed: nothing to draw for that */
                amui.pictures = tg_gui_draw_pictures_gen;
            }
        }
        if (++amui.beats >= AMUI_TICK_BEATS) {
            amui.beats = 0;
            amui.state->today =
                tg_gui_session_display_now() / TG_GUI_DAY_SECONDS + 1UL;
            changed |= tg_gui_session_tick(stdout);
            changed |= tg_gui_session_seen_changed();
        } else if (amui.beats == AMUI_TICK_BEATS / 2 &&
                   !tg_gui_session_photo_pending()) {
            /* a quiet turn: the pictures further down the list */
            tg_gui_session_avatars_ahead();
        } else if (amui.beats == AMUI_MUTES_BEAT && !amui.state->ctx_visible) {
            /* and which chats are muted, one at a time */
            changed |= tg_gui_session_list_step(stdout) ||
                       tg_gui_session_mutes_step(stdout);
        } else if (amui.beats == AMUI_TOPICS_BEAT &&
                   !amui.state->topic_view) {
            changed |= tg_gui_session_row_topics_step(stdout);
        } else if (amui.beats == AMUI_TALES_BEAT && amui_tales_step()) {
            ; /* one question a beat */
        } else if (amui.read_beats > 0) {
            --amui.read_beats;
        } else if (tg_gui_session_link_failures() == 0UL) {
            changed |= tg_gui_session_pinned_step(stdout);
            if (!amui.state->notify_away && amui.state->title[0] != '\0' &&
                amui.state->transcript_scroll == 0 &&
                !amui.state->newest_dropped) {
                changed |= tg_gui_session_read_step(stdout);
            }
            changed |= tg_gui_session_replies_step(stdout);
            changed |= stranger_step(amui.state, &amui.about);
            changed |= column_step(&amui.about, amui.state, amui.side_on);
        }
        if (amui.typed && amui.state->typing_send &&
            amui.state->input[0] != '\0' &&
            !tg_gui_session_transfer_busy()) {
            (void)tg_gui_session_typing_step(stdout);
        }
        if (amui.state->typing_send && !tg_gui_session_transfer_busy()) {
            (void)tg_gui_session_doing_step(
                rec_on() ? (amui_record_here() ? 1 : 0)
                : amui.emoji_on && amui.react_id == 0UL &&
                        amui.tray.tab == DV_TRAY_STICKERS
                    ? 2
                    : 0,
                stdout);
        }
        if (amui.state->message_count > 0) { /* the words asked for */
            char why[AMUI_WHY];
            int failed;

            changed |= said_step(amui.state, &failed, why, sizeof(why));
            amui_said(failed, why);
            changed |= tongue_step(amui.state, &failed, why, sizeof(why));
            amui_said(failed, why);
        }
    }
    amui.busy = 0;
    if (amui.side_on) {
        amui_side(1); /* the window may have another width */
    }
    if (amui_avatars_arrived() && !changed) {
        amui_redraw_all();
    }
    if (amui.pictures != tg_gui_draw_pictures_gen) {
        amui.pictures = tg_gui_draw_pictures_gen;
        dv_pictures_arrived();
        changed = 1;
        if (amui.dates != 0) {
            amui_redraw(amui.dates_view);
        }
        if (amui.prefs != 0) {
            amui_redraw(amui.set_view);
        }
        if (amui.article.on) {
            amui_redraw(amui.stats_view);
        }
    }
    if (changed) {
        amui_changed();
        amui_composed(); /* a draft written on another device */
    }
    amui_packs_beat();
    amui_walls_beat();
    amui_news();
    if (tg_gui_photo_cache_pending() &&
        tg_gui_photo_cache_maintenance_tick(amui.state, 0)) {
        amui_toast(amui.state->status); /* the cache is empty now */
    }
    if (amui.prefs != 0 && amui.set.page == ROOM_PAGE && amui_set_room()) {
        amui_set_show();
    }
    if (amui.prefs != 0 && amui.set.page > SETTINGS_PAGE &&
        amui.set.page < SETTINGS_PAGE + 1000 && amui_set_used()) {
        amui_set_show();
    }
    amui_view_beat(changed);
    amui_tale_beat();
    amui_update_beat();
}

/* ---- The pictures on the disk ---- */

/* As a rule all that are in memory stay, which is more than what is in
   sight; when the disk is cleared, those painted since then. */
int tg_gui_window_picture_in_sight(const char *name)
{
    unsigned long since = tg_gui_photo_disk_cache.clear_pending
                              ? amui.cleared
                              : 0UL;
    unsigned long hi;
    unsigned long lo;
    int kind = store_kind(name, &hi, &lo);
    int k;

    if (since != 0UL && amui.clears >= 0 &&
        room_kind(name) != amui.clears) {
        return 1; /* only the others are to go */
    }
    if (kind == STORE_FACE) {
        return dv_pictures_held(1, hi, lo, since);
    }
    if (tales_now(&amui.tale) != 0) {
        const tale *now = tales_now(&amui.tale);
        char film[64];

        (void)tales_film_path(now, film);
        if ((now->photo != 0 && now->photo->id_hi == hi &&
             now->photo->id_lo == lo) ||
            (film[0] != '\0' && strcmp(film + 7, name) == 0)) {
            return 1; /* after "photos/" */
        }
    }
    if (kind == STORE_FILM) {
        for (k = 0; k < DV_FILMS; ++k) {
            if (amui.film[k].f != 0 && strcmp(amui.film[k].name, name) == 0) {
                return 1;
            }
        }
        return 0;
    }
    if (amui.view != 0 && amui.photo.photo_hi == hi &&
        amui.photo.photo_lo == lo) {
        return 1;
    }
    return kind == STORE_MOVES   ? moves_seen(hi, lo)
           : kind == STORE_SMALL ? dv_pictures_held(0, hi, lo, since)
                                 : 0;
}

/* ---- The films in the chat ---- */

static void amui_reel_wait(unsigned long ms)
{
    amui.reel_io->tr_node.io_Command = TR_ADDREQUEST;
    amui.reel_io->tr_time.tv_secs = 0;
    amui.reel_io->tr_time.tv_micro = ms * 1000UL;
    SendIO((struct IORequest *)amui.reel_io);
}

static void amui_reel_end(void)
{
    if (amui.reeling) {
        DoMethod(amui.app, MUIM_Application_RemInputHandler,
                 (ULONG)&amui.reel);
        AbortIO((struct IORequest *)amui.reel_io);
        (void)WaitIO((struct IORequest *)amui.reel_io);
        CloseDevice((struct IORequest *)amui.reel_io);
    }
    if (amui.reel_io != 0) {
        DeleteIORequest((struct IORequest *)amui.reel_io);
    }
    if (amui.reel_port != 0) {
        DeleteMsgPort(amui.reel_port);
    }
    amui.reel_io = 0;
    amui.reel_port = 0;
    amui.reeling = 0;
}

static void amui_reel_start(void)
{
    if (amui.reeling) {
        return;
    }
    amui.reel_port = CreateMsgPort();
    amui.reel_io = amui.reel_port == 0
                       ? 0
                       : (struct timerequest *)CreateIORequest(
                             amui.reel_port, sizeof(struct timerequest));
    if (amui.reel_io == 0 ||
        OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ,
                   (struct IORequest *)amui.reel_io, 0) != 0) {
        amui_reel_end();
        return;
    }
    memset(&amui.reel, 0, sizeof(amui.reel));
    amui.reel.ihn_Object = amui.chat;
    amui.reel.ihn_Signals = 1UL << amui.reel_port->mp_SigBit;
    amui.reel.ihn_Method = AMUIM_Reel;
    DoMethod(amui.app, MUIM_Application_AddInputHandler, (ULONG)&amui.reel);
    amui.reeling = 1;
    amui_reel_wait(1UL);
}

static void amui_film_end(int k)
{
    film_close(amui.film[k].f);
    memset(&amui.film[k], 0, sizeof(amui.film[k]));
    memset(&dv_films[k], 0, sizeof(dv_films[k]));
}

static void amui_stage_end(void)
{
    if (amui.stage != 0) {
        DeleteLayer(0, amui.stage);
    }
    if (amui.stage_info != 0) {
        DisposeLayerInfo(amui.stage_info);
    }
    if (amui.stage_map != 0) {
        WaitBlit();
        FreeBitMap(amui.stage_map);
    }
    amui.stage = 0;
    amui.stage_info = 0;
    amui.stage_map = 0;
}

static void amui_films_end(void)
{
    int k;

    for (k = 0; k < DV_FILMS; ++k) {
        amui_film_end(k);
    }
    if (cine_film() == 0) {
        amui_stage_end();
        amui_reel_end();
    }
}

static int amui_film_find(unsigned long id)
{
    int k;

    for (k = 0; k < DV_FILMS; ++k) {
        if (amui.film[k].f != 0 && dv_films[k].id == id) {
            return k;
        }
    }
    return -1;
}

static int amui_film_is_bad(unsigned long id)
{
    int k;

    for (k = 0; k < 8 && amui.film_bad[k] != id; ++k) {
    }
    return k < 8;
}

/* The GIF of message mi begins, if there is room for one more. */
static void amui_film_begin(int mi)
{
    unsigned long id = amui.state->messages[mi].id;
    char path[200];
    int k;

    for (k = 0; k < DV_FILMS && amui.film[k].f != 0; ++k) {
    }
    if (k == DV_FILMS ||
        !files_path(&amui.state->messages[mi], path, sizeof(path))) {
        return;
    }
    amui.film[k].f = film_open(path);
    if (amui.film[k].f == 0) {
        amui.film_bad[amui.film_bad_at++ % 8] = id;
        return;
    }
    tg_gui_window_photo_cache_file_used(path);
    if (strncmp(path, "photos/", 7U) == 0) {
        tg_gui_window_copy(amui.film[k].name, sizeof(amui.film[k].name),
                           path + 7);
    }
    dv_films[k].id = id;
    amui.film[k].base = cine_clock();
    (void)film_step(amui.film[k].f, 0UL);
    if (!film_shows(amui.film[k].f)) {
        amui_film_end(k);
        amui.film_bad[amui.film_bad_at++ % 8] = id;
        return;
    }
    amui_reel_start();
    amui_redraw(amui.chat);
}

/* GIF `id`, or with `most` a file of so many bytes, comes down by itself,
   unless it did not go well before. */
static void amui_film_fetch(unsigned long id, unsigned long most)
{
    int k;

    for (k = 0; k < AMUI_NO && amui.gif_no[k] != id; ++k) {
    }
    if (k == AMUI_NO && !amui.busy && amui.box == 0 && !rec_on() &&
        amui.tale_window == 0 && !tg_gui_session_transfer_busy() &&
        amui.wanted.count == 0 &&
        (most > 0UL ? files_bring(&amui.wanted, id, most)
                    : !amui_film_is_bad(id) && amui.state->inline_photos &&
                          dv_pictures_loads() &&
                          files_show(&amui.wanted, id))) {
        amui_files_next();
        if (amui.wanted.count == 0) { /* too large, or not to be had */
            amui.gif_no[amui.gif_no_at++ % AMUI_NO] = id;
        }
        amui_files_show(0);
    }
}

/* Stickers and custom emoji move while the chat can be seen. */
static int amui_moves_may(void)
{
    return amui_data(amui.chat)->shown && !amui.locked && amui.font != 0 &&
           amui.view_window == 0 && amui.tale_window == 0;
}

/* A GIF moves, or it was clicked. */
static int amui_film_may(unsigned long id)
{
    return habits_moves(HABITS_GIFS) || id == amui.film_asked;
}

/* What moves in the chat: a GIF, and without its sound a video message. */
static int amui_film_moves(const tg_gui_message *m)
{
    return m->ttl == 0UL &&
           (m->resend_kind == 2 || (m->round && m->has_photo));
}

/* The GIFs in sight that are here play, and those that are not come down;
   the ones out of sight end. */
static void amui_films_beat(void)
{
    const tg_gui_state *s = amui.state;
    const amui_view *v = amui_data(amui.chat);
    int h = v->shown ? _mheight(amui.chat) : 0;
    int k;
    int i;

    if (s->mode != TG_GUI_MODE_CHAT || !s->open_chat_valid ||
        s->open_chat.peer_id_hi != amui.film_hi ||
        s->open_chat.peer_id_lo != amui.film_lo) {
        amui_films_end();
        memset(amui.film_bad, 0, sizeof(amui.film_bad));
        memset(amui.gif_no, 0, sizeof(amui.gif_no));
        files_shown_out(&amui.wanted);
        amui.film_hi = s->open_chat.peer_id_hi;
        amui.film_lo = s->open_chat.peer_id_lo;
    }
    if (s->open_chat_valid && amui_look_kind()) {
        amui_redraw(amui.chat);
    }
    for (k = 0; k < DV_FILMS; ++k) {
        if (amui.film[k].f != 0 && h > 0 &&
            (!dv_films[k].there || !amui_film_may(dv_films[k].id))) {
            amui_film_end(k);
        }
    }
    for (i = 0; h > 0 && i < s->message_count; ++i) {
        const tg_gui_message *m = &s->messages[i];
        dv_cell at;

        if (amui.history.files.state[i] == DV_FILE_THERE &&
            loads_wants(s, m)) {
            if (dv_chat_bubble(&amui.history, h, v->scroll, i, &at) &&
                at.y < h && at.y + at.h > 0) {
                amui_film_fetch(m->id, (unsigned long)loads_files(
                                           loads_kind(s)) * 1048576UL);
            }
            continue;
        }
        if (!amui_film_moves(m) || m->id == 0UL || !amui_film_may(m->id) ||
            !dv_chat_media(&amui.history, h, v->scroll, i, &at) ||
            at.y >= h || at.y + at.h <= 0) {
            continue;
        }
        if (amui.history.files.state[i] == DV_FILE_THERE) {
            if (m->resend_kind == 2) {
                amui_film_fetch(m->id, 0UL);
            }
        } else if (amui.history.files.state[i] == DV_FILE_HERE &&
                   amui_film_find(m->id) < 0 && !amui_film_is_bad(m->id)) {
            amui_film_begin(i);
        }
    }
    moves_beat();
    if (effects_beat(cine_clock())) {
        amui_redraw(amui.chat);
    }
    for (k = 0; k < DV_FILMS && amui.film[k].f == 0; ++k) {
    }
    if (amui.tale_window != 0 || (moves_any() && amui_moves_may())) {
        amui_reel_start();
    } else if (k == DV_FILMS && amui.reeling) {
        amui_films_end();
    }
}

/* Room for w x h pixels out of sight, cut at their edges. */
static struct RastPort *amui_stage(int w, int h)
{
    if (amui.stage != 0 && w <= amui.stage_w && h <= amui.stage_h) {
        return amui.stage->rp;
    }
    amui_stage_end();
    amui.stage_info = NewLayerInfo();
    /* not in the card's memory: it would be copied from there before what
       the processor wrote had arrived */
    amui.stage_map = AllocBitMap((ULONG)w, (ULONG)h, 32,
                                 BMF_MINPLANES | BMF_SPECIALFMT |
                                     SHIFT_PIXFMT(PIXFMT_ARGB32),
                                 0);
    if (amui.stage_info != 0 && amui.stage_map != 0) {
        amui.stage = CreateUpfrontLayer(amui.stage_info, amui.stage_map, 0, 0,
                                        w - 1, h - 1, LAYERSIMPLE, 0);
    }
    if (amui.stage == 0) {
        amui_stage_end();
        return 0;
    }
    amui.stage_w = w;
    amui.stage_h = h;
    return amui.stage->rp;
}

/* A canvas for the part `at` of the chat's view, out of sight. */
static struct RastPort *amui_stage_canvas(dv_canvas *c, amui_paint *paint,
                                          const dv_cell *at)
{
    struct RastPort *rp = amui_stage(at->w, at->h);

    if (rp != 0) {
        amui_canvas(c, paint, rp);
        c->clip_x = 0;
        c->clip_y = 0;
        c->clip_w = at->w;
        c->clip_h = at->h;
        SetDrMd(rp, JAM1);
    }
    return rp;
}

static const unsigned char *amui_plain_sticker(dv_canvas *c,
                                               const tg_gui_message *m, int w,
                                               int h);
static const unsigned char *amui_plain_effect(unsigned long id_hi,
                                              unsigned long id_lo, int w,
                                              int h);

/* The part `at` of the chat and whatever lies over it, but for the panel. */
static void amui_chat_part(dv_canvas *c, const dv_cell *at)
{
    Object *obj = amui.chat;
    const amui_view *v = amui_data(obj);
    dv_film_spot spots[DV_FILMS];
    int x = _mleft(obj) - at->x;
    int y = _mtop(obj) - at->y;
    int w = _mwidth(obj);
    int h = _mheight(obj);

    memcpy(spots, dv_films, sizeof(spots)); /* it finds only some of them */
    dv_chat_paint(c, &amui.history, amui.state, x, y, w, h, v->scroll);
    effects_paint(c, &amui.history, amui.state, x, y, w, h, v->scroll,
                  c->sticker == amui_plain_sticker ? amui_plain_effect
                                                   : moves_picture);
    memcpy(dv_films, spots, sizeof(spots));
    dv_jump_paint(c, amui_jump_buttons(v, h), x, y, w, h, v->over);
    if (amui.toast_beats > 0) {
        dv_toast_paint(c, amui.toast, x, y, w, h);
    }
    dv_scroll_paint(c, x, y, w, h, amui_total(v, h), amui_top(v, h),
                    v->drag == AMUI_DRAG_BAR, dv_wall_ground());
    if (!amui.emoji_on && amui.people.count > 0) {
        dv_people_paint(c, &amui.people, x, y, w, h);
    } else if (!amui.emoji_on) {
        dv_finds_paint(c, &amui.finds, x, y, w, h);
    }
}

/* What of `at` the panel leaves in sight. How many parts. */
static int amui_beside_panel(const dv_cell *at, dv_cell *part)
{
    dv_cell panel;

    if (!amui.emoji_on ||
        !dv_tray_box(_mwidth(amui.chat), _mheight(amui.chat), &panel.x,
                     &panel.y, &panel.w, &panel.h)) {
        part[0] = *at;
        return 1;
    }
    panel.x += _mleft(amui.chat);
    panel.y += _mtop(amui.chat);
    return moves_outside(at, &panel, part);
}

/* The part of the chat with film k is painted again out of sight, whatever
   lies over it too, and put into the window. */
static void amui_film_show(int k)
{
    Object *obj = amui.chat;
    int left = _mleft(obj);
    int top = _mtop(obj);
    int w = _mwidth(obj);
    int h = _mheight(obj);
    dv_cell part[4];
    dv_cell at;
    amui_paint paint;
    dv_canvas c;
    APTR clip;
    int n;
    int i;

    if (!dv_films[k].there) {
        return;
    }
    at.x = dv_films[k].x < left ? left : dv_films[k].x;
    at.y = dv_films[k].y < top ? top : dv_films[k].y;
    at.w = dv_films[k].x + dv_films[k].w - at.x;
    at.h = dv_films[k].y + dv_films[k].h - at.y;
    at.w = at.w > left + w - at.x ? left + w - at.x : at.w;
    at.h = at.h > top + h - at.y ? top + h - at.y : at.h;
    if (at.w < 1 || at.h < 1) {
        return;
    }
    n = amui_beside_panel(&at, part);
    if (n == 0) {
        return;
    }
    if (amui_stage_canvas(&c, &paint, &at) == 0) {
        amui_redraw(obj);
        return;
    }
    c.spot = amui_spot_known;
    amui_chat_part(&c, &at);
    clip = MUI_AddClipping(muiRenderInfo(obj), left, top, w, h);
    for (i = 0; i < n; ++i) {
        BltBitMapRastPort(amui.stage_map, part[i].x - at.x, part[i].y - at.y,
                          _rp(obj), part[i].x, part[i].y, part[i].w,
                          part[i].h, 0xc0);
    }
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
}

/* ---- The stickers and custom emoji that move (moves.c) ---- */

/* They are where the last painting said. */
static void amui_spot_known(dv_canvas *c, int own, unsigned long id_hi,
                            unsigned long id_lo, int x, int y, int w, int h,
                            long ink)
{
    (void)c;
    (void)own;
    (void)id_hi;
    (void)id_lo;
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)ink;
}

static void amui_spot_chat(dv_canvas *c, int own, unsigned long id_hi,
                           unsigned long id_lo, int x, int y, int w, int h,
                           long ink)
{
    dv_cell part[4];
    dv_cell at;

    at.x = x;
    at.y = y;
    at.w = w;
    at.h = h;
    if (!habits_moves(own != 0 ? HABITS_EMOJI : HABITS_STICKERS) &&
        !effects_is(id_hi, id_lo)) {
        return; /* it stands still */
    }
    if (amui_beside_panel(&at, part) > 0 &&
        !effects_over(id_hi, id_lo, x, y, w, h)) {
        moves_spot(c,
                   own == 2   ? MOVES_FACE
                   : own != 0 ? MOVES_EMOJI
                              : MOVES_STICKER,
                   id_hi, id_lo, x, y, w, h, ink);
    }
}

static void amui_spot_panel(dv_canvas *c, int own, unsigned long id_hi,
                            unsigned long id_lo, int x, int y, int w, int h,
                            long ink)
{
    if (habits_moves(own != 0                         ? HABITS_EMOJI
                     : amui.tray.tab == DV_TRAY_GIFS ? HABITS_GIFS
                                                     : HABITS_STICKERS)) {
        moves_spot(c, MOVES_PANEL, id_hi, id_lo, x, y, w, h, ink);
    }
}

/* One that stands still, for the settings say so or an effect plays over
   it, is as it is. */
static const unsigned char *amui_plain_sticker(dv_canvas *c,
                                               const tg_gui_message *m, int w,
                                               int h)
{
    return (effects_on() || !habits_moves(HABITS_STICKERS)) &&
                   !moves_seen(m->photo_id_hi, m->photo_id_lo)
               ? amui_sticker(c, m, w, h)
               : moves_plain(amui.look_as, w, h);
}

static const unsigned char *amui_plain_effect(unsigned long id_hi,
                                              unsigned long id_lo, int w,
                                              int h)
{
    (void)id_hi;
    (void)id_lo;
    return moves_plain(amui.look_as, w, h);
}

static const unsigned char *amui_plain_gif(dv_canvas *c, unsigned long id_hi,
                                           unsigned long id_lo, int w, int h)
{
    (void)c;
    (void)id_hi;
    (void)id_lo;
    return moves_plain(amui.look_as, w, h);
}

static const unsigned char *amui_plain_own(dv_canvas *c, int slot, int size,
                                           int *inked)
{
    unsigned long hi;
    unsigned long lo;

    if ((effects_on() || !habits_moves(HABITS_EMOJI)) &&
        tg_mtproto_own_emoji(slot, &hi, &lo) != 0 && !moves_seen(hi, lo)) {
        return amui_own(c, slot, size, inked);
    }
    *inked = 0;
    return moves_plain(amui.look_as, size, size);
}

static int amui_moves_look(const dv_cell *at, int panel, int as,
                           unsigned char *rgb)
{
    Object *obj = amui.chat;
    struct RastPort *rp;
    amui_paint paint;
    dv_canvas c;
    int px;
    int py;
    int pw;
    int ph;

    rp = amui_stage_canvas(&c, &paint, at);
    if (rp == 0) {
        return 0;
    }
    amui.look_as = as;
    c.sticker = amui_plain_sticker;
    c.gif = amui_plain_gif;
    c.own = amui_plain_own;
    c.flat = 1;
    if (!panel) {
        amui_chat_part(&c, at);
    } else if (dv_tray_box(_mwidth(obj), _mheight(obj), &px, &py, &pw,
                           &ph)) {
        px += _mleft(obj) - at->x;
        py += _mtop(obj) - at->y;
        dv_tray_frame(&c, &amui.tray, px, py, pw, ph);
        dv_tray_paint(&c, &amui.tray, px, py, pw, ph);
    } else {
        return 0;
    }
    return ReadPixelArray(rgb, 0, 0, at->w * 3, rp, 0, 0, at->w, at->h,
                          RECTFMT_RGB) != 0;
}

static void amui_moves_show(const dv_cell *at, int panel,
                            const unsigned char *argb, int stride)
{
    Object *obj = amui.chat;
    dv_cell part[4];
    APTR clip;
    int n = 1;
    int k;

    part[0] = *at;
    if (!panel) {
        n = amui_beside_panel(at, part);
    }
    clip = MUI_AddClipping(muiRenderInfo(obj), _mleft(obj), _mtop(obj),
                           _mwidth(obj), _mheight(obj));
    for (k = 0; k < n; ++k) {
        WritePixelArray((APTR)argb, part[k].x - at->x, part[k].y - at->y,
                        stride, _rp(obj), part[k].x, part[k].y, part[k].w,
                        part[k].h, RECTFMT_ARGB);
    }
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
}

static void amui_moves_begin(void)
{
    static const moves_way way = {cine_clock, tg_gui_session_moving,
                                  tg_gui_session_moving_bad, amui_moves_look,
                                  amui_moves_show};
    unsigned long room = AvailMem(MEMF_ANY) / 16UL;

    moves_begin(&way, room > AMUI_MOVES_ROOM ? AMUI_MOVES_ROOM : room);
}

/* The film where it is, in the window or in the buffer it is drawn in. */
static void amui_cine_film(struct RastPort *rp, int x, int y)
{
    const dv_cell *at = &amui.cine.at;
    const unsigned char *rgb = 0;
    long stride = 0L;

    if (at->w == amui.cine.film_w && at->h == amui.cine.film_h) {
        rgb = film_pixels(cine_film(), &stride);
    }
    if (rgb != 0) {
        WritePixelArray((APTR)rgb, 0, 0, stride, rp, x + at->x, y + at->y,
                        at->w, at->h, RECTFMT_ARGB);
        return;
    }
    rgb = film_picture(cine_film(), at->w, at->h);
    if (rgb != 0) {
        WritePixelArray((APTR)rgb, 0, 0, at->w * 3, rp, x + at->x, y + at->y,
                        at->w, at->h, RECTFMT_RGB);
    }
}

/* What it is played with alone, made out of sight first. */
static void amui_cine_bar(void)
{
    Object *obj = amui.view;
    const amui_view *v;
    const dv_cell *b = &amui.cine.bar;
    struct RastPort *rp;
    amui_paint paint;
    dv_canvas c;
    APTR clip;

    if (obj == 0 || cine_film() == 0) {
        return;
    }
    v = amui_data(obj);
    amui.cine_bar_at = amui.cine.now;
    rp = amui_stage(b->w, b->h);
    if (!v->shown || rp == 0) {
        amui_redraw(obj);
        return;
    }
    amui_canvas(&c, &paint, rp);
    c.clip_x = 0;
    c.clip_y = 0;
    c.clip_w = b->w;
    c.clip_h = b->h;
    SetDrMd(rp, JAM1);
    dv_cine_paint(&c, &amui.cine, -b->x, -b->y, _mwidth(obj), _mheight(obj),
                  v->over);
    clip = MUI_AddClipping(muiRenderInfo(obj), _mleft(obj) + b->x,
                           _mtop(obj) + b->y, b->w, b->h);
    BltBitMapRastPort(amui.stage_map, 0, 0, _rp(obj), _mleft(obj) + b->x,
                      _mtop(obj) + b->y, b->w, b->h, 0xc0);
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
}

/* The story's frame, or with `rows` only so much of its top, made out of
   sight first; with `film` the picture of it that is due. */
static void amui_tale_frame(int rows, int film)
{
    Object *obj = amui.tale_view;
    const amui_view *v;
    dv_story *l = &amui.tale.look;
    struct RastPort *rp;
    amui_paint paint;
    dv_canvas c;
    APTR clip;
    int x;
    int y;

    if (obj == 0 || amui.font == 0) {
        return;
    }
    v = amui_data(obj);
    if (!v->shown) {
        return;
    }
    rp = amui_stage(l->at.w, l->at.h);
    if (rp == 0) {
        amui_redraw(obj);
        return;
    }
    amui_canvas(&c, &paint, rp);
    c.clip_x = 0;
    c.clip_y = 0;
    c.clip_w = l->at.w;
    c.clip_h = rows > 0 && rows < l->at.h ? rows : l->at.h;
    SetDrMd(rp, JAM1);
    if (film) {
        const unsigned char *rgb;
        int fw = 0;
        int fh = 0;
        int w;
        int h;

        film_size(cine_film(), &fw, &fh);
        dv_story_fit(l, fw, fh, &w, &h);
        rgb = film_picture(cine_film(), w, h);
        if (rgb != 0 && dv_story_put(&c, l, rgb, w, h)) {
            l->rgb = 0; /* the still has done its part */
        }
    }
    c.fill(&c, 0, 0, l->at.w, c.clip_h, DV_STORY_BG); /* the corners */
    dv_story_frame(&c, l, 0, 0, v->over);
    x = _mleft(obj) + l->at.x;
    y = _mtop(obj) + l->at.y;
    clip = MUI_AddClipping(muiRenderInfo(obj), x, y, l->at.w, c.clip_h);
    BltBitMapRastPort(amui.stage_map, 0, 0, _rp(obj), x, y, l->at.w, c.clip_h,
                      0xc0);
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
}

/* What is under it, while one types. */
static void amui_tale_foot(void)
{
    Object *obj = amui.tale_view;
    const dv_story *l = &amui.tale.look;
    struct RastPort *rp;
    amui_paint paint;
    dv_canvas c;
    dv_cell at;

    if (obj == 0 || amui.font == 0 || !amui_data(obj)->shown) {
        return;
    }
    at = l->at;
    at.h = DV_STORY_FOOT;
    rp = amui_stage_canvas(&c, &paint, &at);
    if (rp == 0) {
        amui_redraw(obj);
        return;
    }
    c.fill(&c, 0, 0, at.w, at.h, DV_STORY_BG);
    dv_story_foot(&c, l, 0, 0, amui_data(obj)->over);
    BltBitMapRastPort(amui.stage_map, 0, 0, _rp(obj), _mleft(obj) + l->at.x,
                      _mtop(obj) + l->at.y + l->at.h, at.w, at.h, 0xc0);
}

/* The story that is watched goes on: its film, or the time of a photo. */
static void amui_tale_reel(void)
{
    dv_story *l = &amui.tale.look;
    unsigned long length;
    int another;

    if (amui.tale_view == 0 || !amui_data(amui.tale_view)->shown) {
        return;
    }
    if (amui.tale.film != TALES_FILM_PLAYS || cine_film() == 0) {
        another = tales_watch_tick(&amui.tale, cine_clock());
        if (another == 2 && !amui.tale_over) {
            amui.tale_over = 1; /* until the next one is shown */
            amui_later(AMUIM_Watch, DV_STORY_NEXT);
        } else if (amui.tale_new) {
            amui_tale_frame(0, 0);
        } else if (another == 1) {
            amui_tale_frame(DV_STORY_BARS, 0);
        }
        amui.tale_new = 0;
        return;
    }
    another = cine_step();
    length = cine_length();
    if (length >= 100UL) {
        unsigned long now = cine_now();

        l->part = now >= length ? 1000
                                : (int)((double)now * 1000.0 / (double)length);
    }
    if (another || amui.cine_again > 0) {
        amui_tale_frame(0, 1);
    }
    amui.cine_again -= amui.cine_again > 0;
    if (cine_held() && !l->held && !l->wide && l->typed == 0 &&
        !amui.tale_over) {
        amui.tale_over = 1; /* its end */
        amui_later(AMUIM_Watch, DV_STORY_NEXT);
    }
}

static void amui_cine_reel(void)
{
    Object *obj = amui.view;
    dv_cine was = amui.cine;
    int waited = cine_waits();
    int another;

    if (amui.tale_view != 0) {
        amui_tale_reel();
        return;
    }
    if (obj == 0 || !amui_data(obj)->shown) {
        return;
    }
    another = cine_step();
    amui.cine.until = film_until(cine_film());
    amui.cine.length = cine_length();
    /* MorphOS puts the windows together by itself, and what is drawn
       meanwhile may be left out until the next thing is: once it stands
       still, that is never. */
    if (cine_held() ? another || !was.held : cine_waits() && !waited) {
        amui.cine_again = 3;
    }
    if (another || amui.cine_again > 0) {
        amui_cine_film(_rp(obj), _mleft(obj), _mtop(obj));
    }
    amui.cine.held = cine_held();
    if (amui_data(obj)->drag != AMUI_DRAG_LINE) {
        amui.cine.now = cine_now();
    }
    if (was.held != amui.cine.held || amui.cine_again > 0 ||
        was.now / 1000UL != amui.cine.now / 1000UL ||
        was.until / 1000UL != amui.cine.until / 1000UL ||
        amui.cine.now - amui.cine_bar_at >= AMUI_CINE_BAR_MS) {
        amui_cine_bar();
    }
    amui.cine_again -= amui.cine_again > 0;
}

/* How long until the picture that is due at `next`, `wait` at most. */
static unsigned long amui_reel_until(unsigned long wait, unsigned long next,
                                     unsigned long now)
{
    next = next > now + 2UL ? next - now : 2UL; /* the mouse has its turn */
    return next < wait ? next : wait;
}

static void amui_films_reel(void)
{
    const amui_view *v = amui_data(amui.chat);
    unsigned long wait = AMUI_REEL_MS;
    int k;

    if (!amui.reeling || GetMsg(amui.reel_port) == 0) {
        return;
    }
    if (cine_film() != 0) { /* over all of them */
        if (!amui.locked && amui.font != 0) {
            amui_cine_reel();
            if (!cine_held() && !cine_waits()) {
                wait = amui_reel_until(wait, film_next(cine_film()),
                                       cine_now());
            }
        }
        amui_reel_wait(wait);
        return;
    }
    if (amui.tale_window != 0) { /* a photo's */
        if (!amui.locked) {
            amui_tale_reel();
        }
        amui_reel_wait(wait);
        return;
    }
    if (!v->shown || amui.locked || amui.font == 0) {
        amui_reel_wait(wait);
        return;
    }
    for (k = 0; k < DV_FILMS; ++k) {
        film *f = amui.film[k].f;
        unsigned long at;
        int rc;

        if (f == 0 || amui.film[k].hold) {
            continue;
        }
        at = cine_clock() - amui.film[k].base;
        if (at > film_next(f) + AMUI_FILM_LATE) {
            amui.film[k].base += at - film_next(f);
            at = film_next(f);
        }
        rc = film_step(f, at);
        if (rc < 0 && film_length(f) < AMUI_FILM_SHORT) {
            continue; /* a still picture */
        }
        if (rc < 0) { /* round again */
            amui.film[k].base = cine_clock();
            film_seek(f, 0UL);
            rc = film_step(f, 0UL);
        }
        if (rc > 0) {
            amui_film_show(k);
        }
        wait = amui_reel_until(wait, film_next(f),
                               cine_clock() - amui.film[k].base);
    }
    if (amui_moves_may() && moves_any()) {
        wait = amui_reel_until(wait, moves_turn(), 0UL);
    }
    amui_reel_wait(wait);
}

/* A click on it: it stands still, or goes on. */
static void amui_film_hold(int k)
{
    unsigned long now = cine_clock();

    amui.film[k].hold = !amui.film[k].hold;
    if (amui.film[k].hold) {
        amui.film[k].stood = now - amui.film[k].base;
    } else {
        amui.film[k].base = now - amui.film[k].stood;
    }
    dv_films[k].held = amui.film[k].hold;
    amui_redraw(amui.chat);
}

/* ---- Drawing ---- */

/* Its scroll is kept from the top; the chat's from the bottom. */
static int amui_from_top(const amui_view *v)
{
    return v->kind == AMUI_LIST || v->kind == AMUI_INFO ||
           v->kind == AMUI_BESIDE || v->kind == AMUI_SET || v->kind == AMUI_STATS ||
           v->kind == AMUI_COMPOSE || v->kind == AMUI_SEND_TOP ||
           v->kind == AMUI_MENU;
}

static int amui_scrolls(const amui_view *v)
{
    return amui_from_top(v) || v->kind == AMUI_CHAT;
}

static int amui_total(const amui_view *v, int h)
{
    switch (v->kind) {
    case AMUI_LIST:
        return dv_list_height(amui.state);
    case AMUI_BESIDE:
        return amui_beside != 0 ? dv_beside_height(amui_beside) : 0;
    case AMUI_INFO:
        return amui.about.info.total;
    case AMUI_SET:
        return amui.set.info.total;
    case AMUI_MENU:
        return dv_menu_height(&amui.items, h);
    case AMUI_STATS:
        return amui.article.on ? amui.article.total : amui.stats.total;
    case AMUI_COMPOSE: {
        /* which of the two fields it is: the box is modal */
        const amui_text_field *f =
            amui.box != 0 ? &amui.caption : &amui.text;

        return f->cut.count > AMUI_LINES ? amui_compose_h(f->cut.count) : h;
    }
    case AMUI_SEND_TOP:
        return h - dv_send_top_h(&amui.send) + DV_SEND_TITLE_H +
               dv_send_body(&amui.send) + dv_send_foot(&amui.send);
    default:
        return amui.history.total;
    }
}

/* The round button that leads to the newest message is there. */
/* The buttons in the chat's corner. What has been seen down to a message
   counts as no news, however far up the view goes after. */
static const dv_jump *amui_jump_buttons(const amui_view *v, int h)
{
    static dv_jump b;
    const tg_gui_state *s = amui.state;
    const dv_chat *t = &amui.history;
    int i;

    memset(&b, 0, sizeof(b));
    if (v->kind != AMUI_CHAT || s->title[0] == '\0') {
        return &b;
    }
    b.down = v->scroll > h / 2 || s->newest_dropped;
    b.named = s->unread_mentions;
    b.loved = s->unread_reactions;
    b.voted = s->unread_votes;
    for (i = s->message_count - 1; i >= 0 && i < t->count; --i) {
        if (t->box[i].y < t->total - v->scroll) {
            if (s->messages[i].id > amui.seen_id) {
                amui.seen_id = s->messages[i].id;
            }
            break;
        }
        b.news += s->messages[i].id > amui.seen_id && !s->messages[i].is_own;
    }
    return &b;
}

static void amui_scroll_keep(amui_view *v, int h)
{
    int most = amui_total(v, h) - h;

    v->scroll = v->scroll > most ? most : v->scroll;
    v->scroll = v->scroll < 0 ? 0 : v->scroll;
}

/* The scroll position from the top, whichever way it is kept. */
static int amui_top(const amui_view *v, int h)
{
    return amui_from_top(v) ? v->scroll : amui_total(v, h) - h - v->scroll;
}

/* The composer: the text, and the caret while the keyboard is its own. */
static void amui_draw_compose(dv_canvas *c, Object *obj, amui_view *v, int x,
                              int y, int w, int h)
{
    amui_text_field *f = amui_field_of(obj);
    const char *text = amui_field_text(obj);
    int pad = amui_pad(f);
    int caret = v->active && !(amui.emoji_on && amui.tray.finding) &&
                amui.blink % (2 * AMUI_BLINK_BEATS) < AMUI_BLINK_BEATS &&
                (_window(obj)->Flags & WFLG_WINDOWACTIVE) != 0;
    unsigned long from = 0UL;
    unsigned long to = 0UL;
    int lines;

    amui_cut(c, obj);
    lines = f->cut.count > AMUI_LINES ? AMUI_LINES : f->cut.count;
    if (lines != f->lines) { /* the window has another width */
        amui_later(AMUIM_Lines, 0);
    }
    amui_scroll_keep(v, h);
    c->fill(c, x, y, w, h, DV_C_BG);
    if (text[0] != '\0') {
        (void)compose_selected(amui.state, &from, &to);
    }
    dv_compose_paint(c, &f->cut, text,
                     f->obj == amui.caption.obj
                         ? TG_STR(MSG_M_CAPTION)
                     : amui.about.page.kind == TG_GUI_PAGE_CHANNEL &&
                             amui.about.peer ==
                                 tg_gui_session_current_peer_index()
                         ? TG_STR(MSG_X_BROADCAST)
                         : TG_STR(MSG_G_WRITE_A_MESSAGE),
                     x + pad,
                     y + (DV_COMPOSE_H - amui_line_h()) / 2 - v->scroll, from,
                     to, caret ? (long)amui.state->input_caret : -1L);
    if (f->obj == amui.caption.obj) {
        c->fill(c, x + pad, y + h - 6, w - 2 * pad, 2, DV_C_ACTIVE);
    } else if (amui.finds_say[0] != '\0' && f->cut.count == 1 &&
               strcmp(text, amui.finds_for) == 0 &&
               text[amui_finds_name(text) + 2] == '\0') {
        /* the bot's name and nothing yet: what it wants to know */
        int wide = dv_text_width(c, DV_FONT_TEXT, text,
                                 (unsigned long)strlen(text)) + 2;

        (void)dv_text_cut(c, DV_FONT_TEXT, DV_C_SUB, x + pad + wide,
                          y + (DV_COMPOSE_H - amui_line_h()) / 2 +
                              c->ascent[DV_FONT_TEXT],
                          amui.finds_say, w - 2 * pad - wide);
    }
}

/* The emoji panel over the chat, its rows cut to its box. */
static void amui_draw_emoji(dv_canvas *c, Object *obj, int x, int y, int w,
                            int h)
{
    int px;
    int py;
    int pw;
    int ph;
    int top;
    int th;
    APTR clip;

    if (!dv_tray_box(w, h, &px, &py, &pw, &ph)) {
        return;
    }
    px += x;
    py += y;
    c->spot = 0; /* the tabs stand still */
    dv_tray_frame(c, &amui.tray, px, py, pw, ph);
    c->spot = amui_spot_panel;
    dv_tray_view(&amui.tray, ph, &top, &th);
    clip = MUI_AddClipping(muiRenderInfo(obj), px + 1, py + top, pw - 2, th);
    c->clip_x = px + 1;
    c->clip_y = py + top;
    c->clip_w = pw - 2;
    c->clip_h = th;
    dv_tray_paint(c, &amui.tray, px, py, pw, ph);
    c->spot = 0;
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
    c->clip_x = x;
    c->clip_y = y;
    c->clip_w = w;
    c->clip_h = h;
}

/* The way to the proxies: not before the passcode. */
static void amui_login_shield(void)
{
    amui.login.shield = amui.locked ? 0 : 1 + amui.shield_on;
    amui.login.line = amui.line_text;
}

static void amui_draw(Object *obj, amui_view *v)
{
    int x = _mleft(obj);
    int y = _mtop(obj);
    int w = _mwidth(obj);
    int h = _mheight(obj);
    struct RastPort *rp = _rp(obj);
    struct TextFont *font = rp->Font;
    amui_paint paint;
    dv_canvas c;
    APTR clip;

    if (w <= 0 || h <= 0 || amui.font == 0) {
        return;
    }
    amui_canvas(&c, &paint, rp);
    c.clip_x = x;
    c.clip_y = y;
    c.clip_w = w;
    c.clip_h = h;
    clip = MUI_AddClipping(muiRenderInfo(obj), x, y, w, h);
    SetDrMd(rp, JAM1);
    switch (v->kind) {
    case AMUI_LIST:
        amui_tales_row();
        amui_scroll_keep(v, h);
        c.fill(&c, x, y, w, h, DV_C_BG);
        if (amui.beside_hold) {
            break; /* the topics of another forum are coming */
        }
        dv_list_paint(&c, amui.state, x, y, w, h, v->scroll, v->over);
        break;
    case AMUI_BESIDE:
        if (amui_beside != 0) {
            amui_scroll_keep(v, h);
            dv_beside_paint(&c, amui_beside, x, y, w, h, v->scroll, v->over);
        }
        break;
    case AMUI_BESIDE_TOP:
        dv_beside_top_paint(&c,
                            amui.folders.count == 0 ? DV_ICON_MENU
                                                    : DV_ICON_SEARCH,
                            x, y, w, v->over);
        break;
    case AMUI_FORUM_TOP:
        dv_forum_paint(&c,
                       !amui.beside_hold ? amui.state->title
                       : amui_beside->selected_chat >= 0
                           ? amui_beside->chats[amui_beside->selected_chat]
                                 .name
                           : "",
                       amui.beside_hold ||
                               amui.about.peer !=
                                   tg_gui_session_current_peer_index()
                           ? ""
                           : amui.about.status,
                       x, y, w, v->over);
        break;
    case AMUI_HEADER:
        dv_header_paint(&c, amui.state, x, y, w, amui.side_on, v->over);
        break;
    case AMUI_CHAT:
        moves_paint();
        c.spot = amui_spot_chat;
        dv_chat_layout(&c, &amui.history, amui.state, w);
        amui_scroll_keep(v, h);
        effects_place(&amui.history, amui.state, x, y, w, h, v->scroll);
        dv_chat_paint(&c, &amui.history, amui.state, x, y, w, h, v->scroll);
        effects_paint(&c, &amui.history, amui.state, x, y, w, h, v->scroll,
                      moves_picture);
        dv_jump_paint(&c, amui_jump_buttons(v, h), x, y, w, h, v->over);
        if (amui.toast_beats > 0) {
            dv_toast_paint(&c, amui.toast, x, y, w, h);
        }
        break;
    case AMUI_COMPOSE:
        if (rec_on() && obj == amui.input) {
            dv_record r;

            r.tenths = rec_tenths();
            r.level = rec_level();
            r.paused = rec_paused();
            r.may_once = amui_record_may_once();
            r.once = amui.record_once;
            dv_record_paint(&c, &r, v->over, x, y, w, h);
        } else {
            amui_draw_compose(&c, obj, v, x, y, w, h);
        }
        break;
    case AMUI_SEND_TOP:
        amui_scroll_keep(v, h);
        dv_send_top_paint(&c, &amui.send, x, y, w, h, v->scroll);
        break;
    case AMUI_CROP:
        dv_crop_paint(&c, &amui.square, x, y, v->over,
                      v->drag == AMUI_DRAG_CROP && amui.ours != 0);
        break;
    case AMUI_DATES:
        dv_calendar_paint(&c, &amui.cal, x, y, v->over);
        break;
    case AMUI_FORM_TOP:
        dv_form_top_paint(&c, &amui.form.look, x, y, w, h);
        break;
    case AMUI_FORM_FOOT:
        dv_form_foot_paint(&c, &amui.form.look, x, y, w, v->over);
        break;
    case AMUI_FORM_MARK:
        dv_form_ring(&c, amui.form.right == v->icon, x, y, w, h);
        break;
    case AMUI_FORM_LINE:
        c.fill(&c, x, y, w, h, DV_C_LINE);
        break;
    case AMUI_SEND_BUTTONS:
        dv_send_buttons_paint(&c, &amui.send, x, y, w, v->over);
        break;
    case AMUI_SET_FOOT:
        dv_send_buttons_paint(&c, &amui.set_ends, x, y, w, v->over);
        break;
    case AMUI_RAIL:
        dv_folders_paint(&c, &amui.folders, x, y, w, h, v->over);
        break;
    case AMUI_BUTTON: {
        int size = dv_icon_size(v->icon);

        c.fill(&c, x, y, w, h, DV_C_BG);
        if (v->icon != DV_ICON_MENU &&
            v->icon != DV_ICON_SHIELD) { /* beside the composer's last line */
            y += h - DV_COMPOSE_H;
            h = DV_COMPOSE_H;
        }
        if (v->over > 0 && v->icon != DV_ICON_SEND) {
            dv_round(&c, x + (w - 34) / 2, y + (h - 34) / 2, 34, 34, 17, 17,
                     17, 17, DV_C_OVER, 255);
        }
        dv_icon(&c, v->icon, x + (w - size) / 2, y + (h - size) / 2,
                v->icon == DV_ICON_SEND || v->icon == DV_ICON_SHIELD
                    ? DV_C_ACTIVE
                    : DV_C_ICON);
        break;
    }
    case AMUI_MENU:
        amui_scroll_keep(v, h);
        dv_menu_paint(&c, &amui.items, x, y, w, h, v->scroll, v->over);
        break;
    case AMUI_SET_TOP:
        dv_info_top_paint(&c, settings_title(&amui.set), amui.set.page != 0,
                          x, y, w, v->over);
        break;
    case AMUI_SET:
        (void)dv_info_layout(&c, &amui.set.info, w);
        amui_scroll_keep(v, h);
        dv_info_paint(&c, &amui.set.info, x, y, w, h, v->scroll, v->over);
        if (amui.toast_beats > 0) {
            dv_toast_paint(&c, amui.toast, x, y, w, h);
        }
        break;
    case AMUI_ASK:
        dv_ask_paint(&c, &amui.ask, x, y, v->over);
        break;
    case AMUI_STATS_TOP:
        dv_info_top_paint(&c,
                          amui.article.on ? amui.article.title
                                          : amui.stats.title,
                          1, x, y, w, v->over);
        break;
    case AMUI_STATS:
        if (amui.article.on) {
            (void)article_layout(&c, &amui.article, w);
            amui_scroll_keep(v, h);
            article_paint(&c, &amui.article, x, y, w, h, v->scroll);
            break;
        }
        (void)stats_layout(&c, &amui.stats, w);
        amui_scroll_keep(v, h);
        stats_paint(&c, &amui.stats, x, y, w, h, v->scroll);
        break;
    case AMUI_INFO_TOP:
        c.fill(&c, x, y, 1, h, DV_C_LINE);
        dv_info_top_paint(&c, column_title(&amui.about),
                          amui_info_with() |
                              DV_INFO_WITH_ICON(
                                  column_title_icon(&amui.about)),
                          x + 1, y, w - 1,
                          v->over);
        break;
    case AMUI_INFO:
        (void)dv_info_layout(&c, &amui.about.info, w - 1);
        amui_scroll_keep(v, h);
        c.fill(&c, x, y, 1, h, DV_C_LINE);
        dv_info_paint(&c, &amui.about.info, x + 1, y, w - 1, h, v->scroll,
                      v->over);
        break;
    case AMUI_WIDE:
        dv_wide_paint(&c, amui_wide_text(), x, y, w, h, v->over > 0);
        break;
    case AMUI_BOT:
        if (amui.bot_does == AMUI_BOT_SENDER) {
            dv_sender_paint(&c, &amui.sender, x, y, h, v->over > 0);
            break;
        }
        dv_bot_button_paint(&c, amui.bot_text, x, y, w, h, v->over > 0);
        break;
    case AMUI_BAR:
        if (v->icon == AMUI_ICON_TAGS && amui.hashes) {
            (void)amui_hashes(&c, x, y, w, v->over - 1, 1);
        } else if (v->icon == AMUI_ICON_TAGS) {
            (void)tags_strip(&c, x, y, w, v->over - 1, 1);
        } else if (v->icon == DV_ICON_PLAY) {
            amui_hear_paint(&c, x, y, w, v->over);
        } else if (v->icon == DV_ICON_PERSON) {
            if (amui_asks_now() != 0) {
                dv_asks_paint(&c, amui_asks_now(), x, y, w, v->over);
            }
        } else if (v->icon == DV_ICON_TRANSLATE) {
            dv_tongue_paint(&c,
                            amui.tongue_on == TONGUE_ON
                                ? TG_STR(MSG_X_SHOW_ORIGINAL)
                                : TG_STR(MSG_X_TRANSLATE_CHAT),
                            x, y, w, v->over);
        } else if (v->icon == DV_ICON_SHIELD) {
            dv_proxy_paint(&c, amui.line_text, x, y, w, v->over);
        } else if (v->icon == DV_ICON_PIN) {
            amui_pin_paint(&c, x, y, w, v->over);
        } else if (v->icon == DV_ICON_CLIP) {
            dv_bar_paint(&c, DV_ICON_FILE, amui.upload_title,
                         amui.upload_text, x, y, w, v->over);
            dv_bar_done(&c, amui.upload_done, x, y, w);
        } else if (v->icon == DV_ICON_FORWARD && amui.adding != 0UL) {
            char add[TG_GUI_NAME_MAX];

            column_plain(add, sizeof(add), TG_STR(MSG_G_ADD_MEMBERS));
            dv_bar_paint(&c, DV_ICON_PEOPLE, add, amui.state->title, x, y, w,
                         v->over);
        } else if (v->icon == DV_ICON_FORWARD && amui.find) {
            char find[TG_GUI_NAME_MAX];

            if (amui.find_from[0] != '\0') {
                tg_locale_format(find, sizeof(find), TG_STR(MSG_M_FROM_S),
                                 amui.find_from);
            } else {
                column_plain(find, sizeof(find),
                             TG_STR(MSG_G_FIND_IN_THIS_CHAT));
            }
            dv_bar_paint(&c, DV_ICON_SEARCH, find, amui.state->title, x, y, w,
                         v->over);
        } else if (v->icon == DV_ICON_FORWARD) {
            dv_bar_paint(&c, v->icon, TG_STR(MSG_G_CHOOSE_DESTINATION), "", x,
                         y, w, v->over);
        } else {
            dv_bar_paint(&c,
                         amui.state->edit_to_id != 0UL ? DV_ICON_EDIT
                         : amui.bar_what == AMUI_BAR_CARRY ? DV_ICON_FORWARD
                         : amui.bar_what == AMUI_BAR_PAGE  ? DV_ICON_LINK
                                                           : v->icon,
                         amui.bar_title, amui.bar_text, x, y, w,
                         v->over == 1);
            if (amui_swap() != 0) {
                dv_swap_paint(&c, amui_swap(), x, y, v->over == 2);
            }
        }
        break;
    case AMUI_VIEW:
        if (cine_film() != 0) {
            dv_cine_paint(&c, &amui.cine, x, y, w, h, v->over);
            amui_cine_film(rp, x, y);
            break;
        }
        dv_view_paint(&c, &amui.photo.look, amui.state, x, y, w, h, v->over);
        if (amui.toast_beats > 0) {
            /* over the strip and the words, not on them */
            dv_toast_paint(&c, amui.toast, x, y, w, h - 130);
        }
        break;
    case AMUI_TALE:
        dv_story_paint(&c, &amui.tale.look, x, y, w, h, v->over);
        if (amui.toast_beats > 0) {
            dv_toast_paint(&c, amui.toast, x, y, w, h - 130);
        }
        break;
    case AMUI_POPUP:
        dv_popup_paint(&c, &amui.actions, x, y, v->over);
        break;
    case AMUI_QR:
        amui_login_shield();
        dv_login_qr(&c, &amui.login, x, y, w, h, v->over);
        break;
    case AMUI_LOGIN_TOP:
        amui_login_shield();
        dv_login_top(&c, &amui.login, x, y, w, h, v->over);
        break;
    case AMUI_LOGIN_BOTTOM:
        dv_login_bottom(&c, &amui.login, x, y, w, h, v->over);
        break;
    default: {
        int left = v->kind == AMUI_CAP_LEFT;

        c.fill(&c, x, y, w, h, DV_C_BG);
        dv_round(&c, x, y, w, h, left ? w : 0, left ? 0 : w, left ? 0 : w,
                 left ? w : 0, DV_C_OVER, 255);
        break;
    }
    }
    if (amui_scrolls(v)) {
        dv_scroll_paint(&c, x, y, w, h, amui_total(v, h), amui_top(v, h),
                        v->drag == AMUI_DRAG_BAR,
                        v->kind == AMUI_CHAT   ? dv_wall_ground()
                        : v->kind == AMUI_RAIL ? DV_C_RAIL
                                               : DV_C_BG);
    }
    if (v->kind == AMUI_CHAT && amui.emoji_on) {
        amui_draw_emoji(&c, obj, x, y, w, h);
    } else if (v->kind == AMUI_CHAT && amui.people.count > 0) {
        dv_people_paint(&c, &amui.people, x, y, w, h);
    } else if (v->kind == AMUI_CHAT) {
        dv_finds_paint(&c, &amui.finds, x, y, w, h);
    }
    SetRPAttrs(rp, RPTAG_PenMode, TRUE, TAG_DONE);
    SetSoftStyle(rp, 0, FSF_BOLD | FSF_ITALIC | FSF_UNDERLINED);
    SetFont(rp, font);
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
}

/* ---- The mouse ---- */

static int amui_is_login(const amui_view *v)
{
    return v->kind == AMUI_QR || v->kind == AMUI_LOGIN_TOP ||
           v->kind == AMUI_LOGIN_BOTTOM;
}

/* What a login view has under the mouse. */
static int amui_login_at(const amui_view *v, int w, int h, int x, int y)
{
    return dv_login_at(&amui.login,
                       v->kind == AMUI_QR          ? DV_LOGIN_QR
                       : v->kind == AMUI_LOGIN_TOP ? DV_LOGIN_TOP
                                                   : DV_LOGIN_BOTTOM,
                       w, h, x, y);
}

/* Later, from the main loop, where nothing is being drawn or handled. A
   method that may close the window it was called from goes this way. */
/* What stands round a field, drawn again over MUI's frame. */
static void amui_fresh(int caption)
{
    Object *field = caption ? amui.caption.obj : amui.input;
    Object *row = 0;

    if (field == 0 || !amui_data(field)->shown) {
        return;
    }
    GetAttr(MUIA_Parent, field, (ULONG *)&row);
    amui_redraw(row);
    if (!caption) {
        amui_redraw(amui.chat);
        if (amui_data(amui.bar)->shown) {
            amui_redraw(amui.bar);
        }
        if (amui_data(amui.upload)->shown) {
            amui_redraw(amui.upload);
        }
    }
}

static void amui_later(ULONG method, LONG value)
{
    DoMethod(amui.app, MUIM_Application_PushMethod, (ULONG)amui.chat, 2,
             method, value);
}

static void amui_scroll_to(Object *obj, amui_view *v, int scroll)
{
    int before = v->scroll;
    int h = _mheight(obj);

    v->scroll = scroll;
    amui_scroll_keep(v, h);
    if (v->scroll != before) {
        if (v->kind == AMUI_CHAT) {
            amui.history.dated = 1;
            amui.dated_beats = AMUI_DATED_BEATS;
        }
        amui_redraw(obj);
    }
    if (v->kind == AMUI_CHAT && scroll > before && !amui.older_done &&
        v->scroll + h + h / 2 > amui_total(v, h)) {
        amui_later(AMUIM_Older, 1);
    }
}

/* The caret's place under the mouse. */
static unsigned long amui_text_at(Object *obj, const amui_view *v, int x,
                                  int y)
{
    amui_text_field *f = amui_field_of(obj);
    int from = y - (DV_COMPOSE_H - amui_line_h()) / 2 + v->scroll;
    amui_paint paint;
    dv_canvas c;

    amui_canvas(&c, &paint, 0);
    amui_cut(&c, obj);
    from = from < 0 ? 0 : from / amui_line_h();
    from = from >= f->cut.count ? f->cut.count - 1 : from;
    return dv_compose_at(&c, &f->cut, amui_field_text(obj), x - amui_pad(f),
                         from);
}

static void amui_press_text(Object *obj, amui_view *v,
                            const struct IntuiMessage *msg, int x, int y)
{
    unsigned long at = amui_text_at(obj, v, x, y);
    int twice = DoubleClick(v->click_s, v->click_m, msg->Seconds,
                            msg->Micros);

    SetAttrs(_win(obj), MUIA_Window_ActiveObject, (ULONG)obj, TAG_DONE);
    v->click_s = msg->Seconds;
    v->click_m = msg->Micros;
    amui.undo.kind = 0; /* what is typed here is another step */
    if (twice) {
        compose_select_word(amui.state, at);
    } else {
        compose_move(amui.state, at,
                     (msg->Qualifier &
                      (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0);
        v->drag = AMUI_DRAG_TEXT;
    }
    amui_composed();
}

#define AMUI_TAG_DROP 1000 /* + the row of a hashtag that is to go */

/* The places of the quick replies listed, and one of them sent. */
static int amui_quick_which[TG_GUI_MENTION_MAX];

static void amui_quick_send(int which)
{
    tg_gui_state *s = amui.state;
    char why[AMUI_WHY];
    int rc;

    amui_people_count(0);
    why[0] = '\0';
    amui.busy = 1;
    rc = tg_gui_session_quick_send(which, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc != 0) {
        amui_told(rc, why, "");
        return;
    }
    s->input[0] = '\0'; /* the "/" that chose it */
    amui_input_new();
    amui_bottom();
    amui_changed();
    amui_activate(amui.input);
}

/* The commands of the open chat's bot that begin as what was written. */
static void amui_commands(void)
{
    dv_people *p = &amui.people;
    unsigned long len = (unsigned long)strlen(amui.people_for);
    char text[160];
    int count = 0;
    int n;
    int k;

    amui.quick = amui_replies_here();
    if (amui.quick) { /* the quick replies are in their place */
        amui.busy = 1;
        (void)tg_gui_session_quick_read(0, stdout);
        amui.busy = 0;
        amui_people_count(
            replies_list(p, amui.people_for, amui_quick_which));
        return;
    }
    amui.busy = 1;
    n = tg_gui_session_bot_commands(amui.about.peer, stdout);
    amui.busy = 0;
    for (k = 0; k < n && count < TG_GUI_MENTION_MAX; ++k) {
        dv_person *row = &p->row[count];
        const char *word = tg_gui_session_bot_command(k, 0);

        if (strncmp(word, amui.people_for, (size_t)len) != 0) {
            continue;
        }
        memset(row, 0, sizeof(*row));
        sprintf(row->name, "/%.*s", (int)sizeof(row->name) - 2, word);
        tg_gui_driver_text_from_utf8(text, sizeof(text),
                                     tg_gui_session_bot_command(k, 1));
        tg_gui_window_copy(row->user, sizeof(row->user), text);
        ++count;
    }
    amui_people_count(count);
}

/* Those one may write as in the open group. */
static void amui_senders(void)
{
    int k;

    amui_popup_close();
    amui.actions.reacts = 0;
    amui.actions.count = 0;
    for (k = 0; k < amui.about.senders && k < DV_POPUP_MAX; ++k) {
        amui_chat_item(k, -1, "");
        amui_sender(&amui.actions.item[k], k);
    }
    amui.popup_what = AMUI_POPUP_SENDER;
    amui.popup_left = 0;
    amui_popup_show();
}

static void amui_sender_do(int k)
{
    char line[TG_GUI_STATUS_MAX];
    char why[AMUI_WHY];
    int rc;

    if (amui.busy || !tg_gui_session_is_open() || amui.about.senders < 2 ||
        k == tg_gui_session_sender_now()) {
        return;
    }
    amui.busy = 1;
    rc = tg_gui_session_sender_choose(k, why, sizeof(why), stdout);
    amui.busy = 0;
    if (rc == 0) {
        amui_bot();
        tg_locale_format(line, sizeof(line), TG_STR(MSG_M_SENT_AS),
                         amui.bot_text);
        amui_toast(line);
    } else if (rc == 3) {
        amui_toast(TG_STR(MSG_M_SEND_AS_PREMIUM));
    } else {
        amui_toast(why[0] != '\0'
                       ? why
                       : TG_STR(MSG_ST_COULD_NOT_REACH_TELEGRAM));
    }
    amui_activate(amui.input);
}

/* The bot's button: its commands, also over what one is writing, or its web
   app in the browser. */
static void amui_bot_do(void)
{
    static char url[512];
    tg_gui_state *s = amui.state;
    char text[64];
    int does;

    if (amui.busy || !tg_gui_session_is_open()) {
        return;
    }
    if (amui.bot_does == AMUI_BOT_SENDER) {
        amui_senders();
        return;
    }
    does = tg_gui_session_bot_button(amui.about.peer, text, sizeof(text), url,
                                     sizeof(url));
    if (does == 2) {
        amui.busy = 1;
        tg_gui_open_bot_page(s, 0, url, &amui_act_ui);
        amui.busy = 0;
        amui_toast(s->status);
        s->status[0] = '\0';
    } else if (does == 1 && amui.people.count > 0 && amui.people.plain) {
        amui_people_count(0);
    } else if (does == 1 && s->edit_to_id == 0UL) {
        amui.people_at = 0;
        amui.people_for[0] = '\0';
        amui.people.on = 0;
        amui.people.top = 0;
        amui.people.plain = 1;
        amui.people.strip = 0;
        amui.people.tags = 0;
        amui_commands();
        strcpy(amui.people_for, "/"); /* a "/" typed asks for it again */
        amui.bot_list = amui.about.peer;
        amui.bot_len = (unsigned long)strlen(s->input);
        amui_activate(amui.input); /* the arrows walk along it */
    }
}

/* The emoji a ":word" may mean. */
static void amui_smiles(void)
{
    static unsigned long index[TG_GUI_MENTION_MAX];
    dv_people *p = &amui.people;
    int most = dv_people_strip(_mwidth(amui.chat));
    int asked;
    int n = 0;
    int k;

    amui.busy = 1;
    asked = tg_gui_session_emoji_words(TG_STR_U8(MSG_S_LANGUAGE_CODE),
                                       stdout);
    amui.busy = 0;
    amui.smiles_beat = asked != 0; /* there are more words to read */
    if (!asked) {
        n = tg_gui_session_emoji_find(amui.people_for, index, most);
    }
    for (k = 0; k < n; ++k) {
        memset(&p->row[k], 0, sizeof(p->row[k]));
        (void)tg_gui_emoji_encode(index[k], p->row[k].name);
    }
    p->strip = 1;
    amui_people_count(n);
}

/* The list for what amui_people_look found, or the person of a row put in
   the composer: "@username", or the first name of who has none, which the
   message ties to them. */
static void amui_people(int row)
{
    static char said[TG_GUI_MENTION_MAX][TG_GUI_MENTION_LEN];
    tg_gui_state *s = amui.state;
    dv_people *p = &amui.people;
    char put[TG_GUI_MENTION_LEN + 1];
    int n;
    int k;

    if (amui.busy || amui.people_at < 0 || !tg_gui_session_is_open()) {
        amui.people_at = -1; /* asked again at the next key */
        return;
    }
    if (row >= AMUI_TAG_DROP) { /* out of those kept */
        row -= AMUI_TAG_DROP;
        if (p->tags && row < p->count) {
            hashes_drop(p->row[row].name);
            amui_people_count(hashes_rows(p, amui.people_for));
        }
        return;
    }
    if (row >= 0 && p->plain && !p->tags && row < p->count && amui.quick) {
        amui_quick_send(amui_quick_which[row]);
        return;
    }
    if (row >= 0 && p->plain && !p->tags && row < p->count) {
        /* goes as it is */
        char word[TG_GUI_MENTION_LEN];

        strcpy(word, p->row[row].name);
        amui_people_count(0);
        if (s->input[0] == '/') { /* how it began: not a draft */
            s->input[0] = '\0';
        }
        amui_link(word);
        amui_input_new();
        return;
    }
    if (row >= 0) {
        if (row < p->count && p->strip) {
            strcpy(put, p->row[row].name);
        } else if (row < p->count && p->tags) {
            sprintf(put, "%s ", p->row[row].name);
        } else if (row < p->count &&
                   tg_gui_session_mention_pick(row, put, sizeof(put) - 1U)) {
            strcat(put, " ");
        } else {
            return;
        }
        s->in_sel_anchor = amui.people_at;
        s->in_sel_active = 1;
        (void)compose_insert(&amui.undo, s, put, (unsigned long)strlen(put),
                             COMPOSE_WHOLE);
        amui.typed = 1;
        amui_composed();
        amui_activate(amui.input);
        return;
    }
    p->on = 0;
    p->top = 0;
    p->plain = s->input[amui.people_at] == '/';
    p->strip = 0;
    p->tags = s->input[amui.people_at] == '#';
    if (p->tags) {
        p->on = -1;
        p->plain = 1;
        amui_people_count(hashes_rows(p, amui.people_for));
        return;
    }
    if (p->plain) {
        amui_commands();
        return;
    }
    if (s->input[amui.people_at] == ':') {
        amui_smiles();
        return;
    }
    amui.busy = 1;
    n = tg_gui_session_mention_candidates(amui.people_for, said[0],
                                          TG_GUI_MENTION_LEN,
                                          TG_GUI_MENTION_MAX, stdout);
    amui.busy = 0;
    p->on = 0;
    p->top = 0;
    for (k = 0; k < n; ++k) {
        unsigned long hi = 0UL;
        unsigned long lo = 0UL;

        (void)tg_gui_session_mention_peer(k, &hi, &lo);
        dv_people_set(p, k, said[k], hi, lo, 0);
        p->row[k].color = tg_gui_driver_color_for(
            p->row[k].name[0] != '\0' ? p->row[k].name : p->row[k].user);
    }
    amui_people_count(n > 0 ? n : 0);
}

/* A key while the list is there. 1 = it was for the list. */
static int amui_people_key(UWORD code)
{
    dv_people *p = &amui.people;
    int h = amui_view_height(amui.chat);

    if (p->strip && (code == RAWKEY_LEFT || code == RAWKEY_RIGHT)) {
        code = code == RAWKEY_LEFT ? RAWKEY_UP : RAWKEY_DOWN;
    }
    switch (code) {
    case RAWKEY_UP:
        dv_people_step(p, h, -1);
        break;
    case RAWKEY_DOWN:
        dv_people_step(p, h, 1);
        break;
    case RAWKEY_RETURN:
    case RAWKEY_KP_ENTER:
    case RAWKEY_TAB:
        if (p->on < 0 && code != RAWKEY_TAB) {
            return 0; /* a text like others */
        }
        amui_later(AMUIM_People, p->on < 0 ? 0 : p->on);
        return 1;
    case RAWKEY_ESCAPE:
        amui_people_count(0);
        return 1;
    default:
        return 0;
    }
    amui_redraw(amui.chat);
    return 1;
}

/* The mouse or the wheel over the list. 1 = it was for it. */
static int amui_people_event(const struct IntuiMessage *msg, int x, int y,
                             int w, int h)
{
    dv_people *p = &amui.people;
    int row = p->count > 0 ? dv_people_at(p, w, h, x, y) : -1;

    if (row < 0) {
        return 0;
    }
    if (msg->Class == IDCMP_RAWKEY && (msg->Code == RAWKEY_NM_WHEEL_UP ||
                                       msg->Code == RAWKEY_NM_WHEEL_DOWN)) {
        if (dv_people_scroll(p, h,
                             msg->Code == RAWKEY_NM_WHEEL_UP ? -1 : 1)) {
            p->on = dv_people_at(p, w, h, x, y);
            amui_redraw(amui.chat);
        }
        return 1;
    }
    if (msg->Class == IDCMP_MOUSEMOVE) {
        if (row != p->on) {
            p->on = row;
            amui_redraw(amui.chat);
        }
        return 1;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTDOWN) {
        amui_later(AMUIM_People,
                   dv_people_drop_at(p, w, x) ? row + AMUI_TAG_DROP : row);
        return 1;
    }
    return msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == MENUDOWN;
}

/* A key while the list is there. 1 = it was for it. */
static int amui_finds_key(UWORD code)
{
    dv_finds *f = &amui.finds;
    int w = _mwidth(amui.chat);
    int h = amui_view_height(amui.chat);

    if (code == RAWKEY_RETURN || code == RAWKEY_KP_ENTER) {
        if (amui.finds_beats > 0 &&
            (f->count > 0 || amui.finds_say[0] != '\0')) {
            amui.finds_beats = 1; /* these are for what was there before */
            return 1;
        }
        if (f->count == 0 || f->on < 0 ||
            (amui.finds_smile && !amui.finds_keys)) {
            return 0; /* a text like others */
        }
        amui_later(AMUIM_Find, f->on);
        return 1;
    }
    if (f->count == 0 && f->button[0] == '\0') {
        return 0;
    }
    switch (code) {
    case RAWKEY_UP:
        dv_finds_step(f, w, h, 0, -1);
        amui.finds_keys = 1;
        break;
    case RAWKEY_DOWN:
        dv_finds_step(f, w, h, 0, 1);
        amui.finds_keys = 1;
        break;
    case RAWKEY_LEFT:
    case RAWKEY_RIGHT:
        if (!f->gallery || (amui.finds_smile && !amui.finds_keys)) {
            return 0;
        }
        dv_finds_step(f, w, h, code == RAWKEY_LEFT ? -1 : 1, 0);
        break;
    case RAWKEY_ESCAPE:
        amui_finds_off(0);
        return 1;
    default:
        return 0;
    }
    amui_redraw(amui.chat);
    return 1;
}

/* The mouse or the wheel over the list. 1 = it was for it. */
static int amui_finds_event(const struct IntuiMessage *msg, int x, int y,
                            int w, int h)
{
    dv_finds *f = &amui.finds;
    int at = dv_finds_at(f, w, h, x, y);

    if (at < 0) {
        return 0;
    }
    if (msg->Class == IDCMP_RAWKEY && (msg->Code == RAWKEY_NM_WHEEL_UP ||
                                       msg->Code == RAWKEY_NM_WHEEL_DOWN)) {
        if (dv_finds_scroll(f, w, h,
                            msg->Code == RAWKEY_NM_WHEEL_UP ? -1 : 1)) {
            f->on = dv_finds_at(f, w, h, x, y);
            amui_redraw(amui.chat);
        }
        return 1;
    }
    if (msg->Class == IDCMP_MOUSEMOVE) {
        if (at != f->on) {
            amui.finds_keys = 0;
            f->on = at;
            amui_redraw(amui.chat);
        }
        return 1;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTDOWN) {
        amui_later(AMUIM_Find, at);
        return 1;
    }
    return msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == MENUDOWN;
}

/* The panel scrolled so that its bar's handle is where the mouse is. */
static void amui_emoji_bar(int y, int ph)
{
    if (dv_tray_bar(&amui.tray, ph, y)) {
        amui_redraw(amui.chat);
    }
}

/* The mouse or the wheel over the emoji panel. 1 = it was for the panel. */
static int amui_emoji_event(amui_view *v, const struct IntuiMessage *msg,
                            int x, int y, int w, int h)
{
    dv_tray *t = &amui.tray;
    int px;
    int py;
    int pw;
    int ph;
    int in;
    int cell;

    if (!amui.emoji_on || !dv_tray_box(w, h, &px, &py, &pw, &ph)) {
        return 0;
    }
    x -= px;
    y -= py;
    in = x >= 0 && y >= 0 && x < pw && y < ph;
    if (msg->Class == IDCMP_RAWKEY && in) {
        int step = msg->Code == RAWKEY_NM_WHEEL_UP     ? -AMUI_WHEEL_STEP
                   : msg->Code == RAWKEY_NM_WHEEL_DOWN ? AMUI_WHEEL_STEP
                                                       : 0;

        if (step == 0) {
            return 0;
        }
        if (t->tab != DV_TRAY_GIFS && t->over >= DV_TRAY_AT_SET) {
            dv_tray_strip_move(t, pw, step < 0 ? -2 : 2);
        } else {
            (void)dv_tray_scroll(t, ph, dv_tray_scrolled(t) + step);
        }
        t->over = dv_tray_at(t, pw, ph, x, y);
        t->emoji.over = t->over < DV_TRAY_AT_BAR ? t->over : -1;
        amui_redraw(amui.chat);
        return 1;
    }
    if (msg->Class == IDCMP_MOUSEMOVE) {
        if (v->drag == AMUI_DRAG_EMOJI) {
            amui_emoji_bar(y, ph);
            return 1;
        }
        cell = in ? dv_tray_at(t, pw, ph, x, y) : -1;
        if (cell != t->over) {
            t->over = cell;
            t->emoji.over = cell < DV_TRAY_AT_BAR ? cell : -1;
            amui_redraw(amui.chat);
        }
        return in;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTDOWN && in) {
        int tones = t->emoji.tones; /* they were on show */

        cell = dv_tray_at(t, pw, ph, x, y);
        t->emoji.tones = 0;
        if (tones != 0) {
            amui_redraw(amui.chat);
        }
        if (cell >= DV_EMOJI_AT_TONE && cell < DV_TRAY_AT_BAR) {
            int at = emojis_place(dv_emoji_panel_index(&t->emoji, tones - 1));

            emojis_choose(at, cell - DV_EMOJI_AT_TONE);
            amui_later(AMUIM_Emoji, (LONG)emojis_index(at));
        } else if (cell == DV_TRAY_AT_BAR) {
            v->drag = AMUI_DRAG_EMOJI;
            amui_emoji_bar(y, ph);
        } else if (cell >= 0 && cell < DV_TRAY_AT_BAR &&
                   t->tab == DV_TRAY_EMOJI && t->pack == 0 &&
                   t->find[0] == '\0') {
            unsigned long index = dv_emoji_panel_index(&t->emoji, cell);

            /* the first time its skin tone is chosen */
            if (!t->emoji.bare && emojis_takes(emojis_place(index)) &&
                emojis_chosen(emojis_place(index)) < 0) {
                t->emoji.tones = tones == cell + 1 ? 0 : cell + 1;
                amui_redraw(amui.chat);
            } else {
                amui_later(AMUIM_Emoji, (LONG)index);
            }
        } else if (cell >= 0) {
            amui_later(AMUIM_Tray, cell);
        }
        return 1;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == MENUDOWN && in) {
        cell = dv_tray_at(t, pw, ph, x, y);
        if (cell >= 0 && cell < DV_EMOJI_AT_TONE &&
            t->tab == DV_TRAY_EMOJI && t->pack == 0 && t->find[0] == '\0') {
            t->emoji.tones =
                !t->emoji.bare && emojis_takes(emojis_place(
                                      dv_emoji_panel_index(&t->emoji, cell)))
                    ? cell + 1
                    : 0;
            amui_redraw(amui.chat);
            return 1;
        }
        amui.popup_x = _window(amui.chat)->LeftEdge + msg->MouseX;
        amui.popup_y = _window(amui.chat)->TopEdge + msg->MouseY;
        amui_later(AMUIM_TrayMenu, cell);
        return 1;
    }
    return 0;
}

/* The characters a key stands for on the keyboard in use, dead keys too. */
static int amui_key_text(const struct IntuiMessage *msg, UWORD qualifier,
                         char *out, int cap)
{
    struct InputEvent event;
    int n;

    memset(&event, 0, sizeof(event));
    event.ie_Class = IECLASS_RAWKEY;
    event.ie_Code = msg->Code;
    event.ie_Qualifier = qualifier;
    /* the keys before it, for an accent typed first */
    event.ie_EventAddress =
        msg->IAddress != 0 ? *((APTR *)msg->IAddress) : 0;
    n = MapRawKey(&event, (STRPTR)out, cap, 0);
    return n < 0 ? 0 : n;
}

/* A key as keys.h has it. 0 = it is none of them. */
static int amui_key_of(const struct IntuiMessage *msg, int *mods)
{
    UWORD q = msg->Qualifier;
    char key[8];

    *mods = ((q & IEQUALIFIER_CONTROL) != 0 ? KEYS_CTRL : 0) |
            ((q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) != 0 ? KEYS_ALT
                                                              : 0) |
            ((q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0
                 ? KEYS_SHIFT
                 : 0);
    switch (msg->Code) {
    case RAWKEY_UP: return KEYS_UP;
    case RAWKEY_DOWN: return KEYS_DOWN;
    case RAWKEY_LEFT: return KEYS_LEFT;
    case RAWKEY_RIGHT: return KEYS_RIGHT;
    case RAWKEY_TAB: return KEYS_TAB;
    case RAWKEY_HOME: return KEYS_HOME;
    case RAWKEY_END: return KEYS_END;
    case RAWKEY_PAGEUP: return KEYS_PGUP;
    case RAWKEY_PAGEDOWN: return KEYS_PGDOWN;
    default: break;
    }
    if (msg->Code >= RAWKEY_F1 && msg->Code <= RAWKEY_F10) {
        return KEYS_F + 1 + msg->Code - RAWKEY_F1;
    }
    if (amui_key_text(msg, 0, key, sizeof(key)) != 1 ||
        (unsigned char)key[0] <= 32U || (unsigned char)key[0] >= 127U) {
        return 0;
    }
    return key[0];
}

/* The keys of the window, whatever is active in it (keys.h). 1 = it was
   one. */
static int amui_window_key(const struct IntuiMessage *msg)
{
    static const struct {
        int action;
        ULONG method;
        int value;
    } does[] = {{KEYS_HELP, AMUIM_Edit, AMUI_EDIT_HOW},
                {KEYS_FIND, AMUIM_Strip, AMUI_BAR_FIND},
                {KEYS_FIND_ALL, AMUIM_Strip, AMUI_BAR_FIND_ALL},
                {KEYS_CONTACTS, AMUIM_Strip, AMUI_BAR_CONTACTS},
                {KEYS_SAVED, AMUIM_Strip, AMUI_BAR_SAVED},
                {KEYS_ARCHIVE, AMUIM_Strip, AMUI_BAR_ARCHIVE},
                {KEYS_NEXT, AMUIM_Step, 1},
                {KEYS_PREV, AMUIM_Step, -1},
                {KEYS_FOLDER_NEXT, AMUIM_Strip, AMUI_BAR_NEXT},
                {KEYS_FOLDER_PREV, AMUIM_Strip, AMUI_BAR_PREV},
                {KEYS_MENU, AMUIM_Header, DV_HEADER_DOTS},
                {KEYS_OLDER, AMUIM_Edit, AMUI_EDIT_OLDER},
                {KEYS_NEWER, AMUIM_Edit, AMUI_EDIT_NEWER},
                {KEYS_FILE, AMUIM_Strip, AMUI_BAR_FILE},
                {KEYS_VOICE, AMUIM_Record, 1},
                {KEYS_ASIDE, AMUIM_Edit, AMUI_EDIT_ASIDE},
                {KEYS_SETTINGS, AMUIM_Strip, AMUI_BAR_SETTINGS},
                {KEYS_LOCK, AMUIM_Edit, AMUI_EDIT_LOCK},
                {KEYS_FIRST, AMUIM_Edit, AMUI_EDIT_FIRST},
                {KEYS_LAST_CHAT, AMUIM_Edit, AMUI_EDIT_END},
                {KEYS_READ, AMUIM_Edit, AMUI_EDIT_READ},
                {KEYS_PUT, AMUIM_Edit, AMUI_EDIT_PUT},
                {KEYS_WAITING, AMUIM_Edit, AMUI_EDIT_WAITING},
                {KEYS_QUIET, AMUIM_Edit, AMUI_EDIT_QUIET},
                {KEYS_LATER, AMUIM_Edit, AMUI_EDIT_LATER},
                {KEYS_ICONIFY, AMUIM_Strip, AMUI_BAR_ICONIFY},
                {KEYS_QUIT, AMUIM_Strip, AMUI_BAR_QUIT}};
    int mods;
    int key = amui_key_of(msg, &mods);
    int action = keys_action(mods, key);
    int k;

    if (msg->Code == RAWKEY_HELP) {
        amui_later(AMUIM_Strip, AMUI_BAR_HELP);
        return 1;
    }
    if (action >= KEYS_FOLDER) {
        amui_later(tg_gui_session_folder_count() > 1 ? AMUIM_Folder
                                                     : AMUIM_Open,
                   action - KEYS_FOLDER);
        return 1;
    }
    for (k = 0; action != KEYS_NONE &&
                k < (int)(sizeof(does) / sizeof(does[0])); ++k) {
        if (does[k].action == action) {
            amui_later(does[k].method, does[k].value);
            return 1;
        }
    }
    return 0;
}

/* CTRL and a letter that makes what is chosen bold and so on. */
static int amui_key_style(int key, int shift)
{
    static const char plain[] = "biu"; /* amui_styles, in this order */
    static const char shifted[] = "xmp";
    const char *at = strchr(shift ? shifted : plain, key);
    unsigned long from;
    unsigned long to;

    if (!amui.state->markdown || key == '\0') {
        return 0;
    }
    if (at != 0) {
        amui_later(AMUIM_Edit, AMUI_EDIT_STYLE +
                                   (shift ? 3 + (int)(at - shifted)
                                          : (int)(at - plain)));
        return 1;
    }
    if (shift && (key == '.' || key == '>' || key == 'n')) {
        amui_later(AMUIM_Edit,
                   key == 'n' ? AMUI_EDIT_PLAIN : AMUI_EDIT_QUOTE);
        return 1;
    }
    if (key == 'k' && !shift && compose_selected(amui.state, &from, &to)) {
        amui_later(AMUIM_Edit, AMUI_EDIT_STYLE + 6);
        return 1;
    }
    return 0;
}

/* A shortcut's letter: 1 = it was one. */
static int amui_key_command(const struct IntuiMessage *msg)
{
    int shift = (msg->Qualifier &
                 (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
    char key[8];
    int what;

    if (amui_key_text(msg, 0, key, sizeof(key)) != 1) {
        return 0;
    }
    switch (shift && key[0] != 'z' ? 0 : key[0]) {
    case 'z':
        what = shift ? AMUI_EDIT_REDO : AMUI_EDIT_UNDO;
        break;
    case 'y':
        what = AMUI_EDIT_REDO;
        break;
    case 'x':
        what = AMUI_EDIT_CUT;
        break;
    case 'c':
        what = AMUI_EDIT_COPY;
        break;
    case 'v':
        what = AMUI_EDIT_PASTE;
        break;
    case 'a':
        what = AMUI_EDIT_ALL;
        break;
    default:
        return (msg->Qualifier & IEQUALIFIER_CONTROL) != 0 &&
               amui_key_style(key[0], shift);
    }
    amui_later(AMUIM_Edit, what);
    return 1;
}

/* The caret a line up or down, as near as can be to where it was. */
static unsigned long amui_line_step(Object *obj, int dir)
{
    amui_text_field *f = amui_field_of(obj);
    unsigned long at = (unsigned long)amui.state->input_caret;
    const char *text = amui_field_text(obj);
    amui_paint paint;
    dv_canvas c;

    amui_canvas(&c, &paint, 0);
    amui_cut(&c, obj);
    return dv_compose_at(&c, &f->cut, text,
                         dv_compose_x(&c, &f->cut, text, at),
                         dv_compose_line(&f->cut, at) + dir);
}

/* Where HOME and END lead. */
static unsigned long amui_line_edge(Object *obj, int end)
{
    amui_text_field *f = amui_field_of(obj);
    int line = dv_compose_line(&f->cut,
                               (unsigned long)amui.state->input_caret);

    return end ? (unsigned long)dv_compose_line_end(&f->cut,
                                                    amui_field_text(obj),
                                                    line)
               : (unsigned long)f->cut.from[line];
}

/* A key for the panel's field. 1 = it was for it. */
static int amui_tray_key(const struct IntuiMessage *msg)
{
    dv_tray *t = &amui.tray;
    UWORD q = msg->Qualifier;
    char typed[16];
    int changed = 0;
    int n;
    int k;

    switch (msg->Code) {
    case RAWKEY_RETURN:
    case RAWKEY_KP_ENTER:
        amui.tray_beats = amui.tray_beats > 0 ? 1 : 0; /* now */
        return 1;
    case RAWKEY_BACKSPACE:
        changed = dv_tray_type(t, (q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT |
                                        IEQUALIFIER_CONTROL)) != 0
                                      ? -1
                                      : 0);
        break;
    default:
        if ((q & (IEQUALIFIER_RCOMMAND | IEQUALIFIER_CONTROL)) != 0) {
            return 0; /* amui_edit_do knows of the field */
        }
        if (msg->Code == RAWKEY_TAB || msg->Code == RAWKEY_ESCAPE ||
            (q & IEQUALIFIER_LCOMMAND) != 0) {
            return 0;
        }
        n = amui_key_text(msg, q, typed, sizeof(typed));
        for (k = 0; k < n; ++k) {
            unsigned char c = (unsigned char)typed[k];

            if (c < 32U || (c >= 127U && c < 160U)) {
                return 0; /* a function key's sequence */
            }
        }
        for (k = 0; k < n; ++k) {
            changed |= dv_tray_type(t, (unsigned char)typed[k]);
        }
    }
    if (changed) {
        amui_tray_typed();
    }
    return 1;
}

/* A key for the composer. SHIFT selects, ALT or CTRL goes by words. 1 = it
   was for it. */
static int amui_compose_key(Object *obj, const struct IntuiMessage *msg)
{
    tg_gui_state *s = amui.state;
    UWORD q = msg->Qualifier;
    int shift = (q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
    int word = (q & (IEQUALIFIER_LALT | IEQUALIFIER_RALT |
                     IEQUALIFIER_CONTROL)) != 0;
    unsigned long at = (unsigned long)s->input_caret;
    unsigned long len = (unsigned long)strlen(s->input);
    unsigned long from;
    unsigned long to;
    char typed[16];
    int n;
    int k;

    if (rec_on() && obj == amui.input) {
        if (msg->Code == RAWKEY_RETURN || msg->Code == RAWKEY_KP_ENTER) {
            amui_later(AMUIM_Send, 0);
        } else if (msg->Code == RAWKEY_ESCAPE) {
            amui_later(AMUIM_Record, 0);
        }
        return 1;
    }
    if (amui.emoji_on && amui.tray.finding && obj == amui.input &&
        amui_tray_key(msg)) {
        return 1;
    }
    if ((q & (IEQUALIFIER_RCOMMAND | IEQUALIFIER_CONTROL)) != 0 &&
        amui_key_command(msg)) {
        return 1;
    }
    if (obj == amui.input && amui_window_key(msg)) {
        return 1;
    }
    if (amui.people.count > 0 && obj == amui.input && !shift &&
        amui_people_key(msg->Code)) {
        return 1;
    }
    if (amui.finds_for[0] != '\0' && obj == amui.input && !shift && !word &&
        !amui.emoji_on && amui.people.count == 0 &&
        amui_finds_key(msg->Code)) {
        return 1;
    }
    switch (msg->Code) {
    case RAWKEY_RETURN:
    case RAWKEY_KP_ENTER:
        if (!habits_sends(shift, (q & (IEQUALIFIER_CONTROL |
                                       IEQUALIFIER_RCOMMAND)) != 0)) {
            compose_type(&amui.undo, s, '\n');
            amui.typed = 1;
            amui_composed();
        } else if (obj == amui.input) {
            amui_later(AMUIM_Send, 0);
        } else {
            amui_later(AMUIM_Box, DV_SEND_GO);
        }
        return 1;
    case RAWKEY_BACKSPACE:
    case RAWKEY_DELETE:
        amui.typed |= compose_erase(
            &amui.undo, s, msg->Code == RAWKEY_DELETE ? 1 : -1, word);
        amui_composed();
        return 1;
    case RAWKEY_LEFT:
    case RAWKEY_RIGHT: {
        int dir = msg->Code == RAWKEY_LEFT ? -1 : 1;

        if (!shift && !word && compose_selected(s, &from, &to)) {
            compose_move(s, dir < 0 ? from : to, 0);
        } else {
            compose_move(s, compose_step(s, at, dir, word), shift);
        }
        break;
    }
    case RAWKEY_UP:
        if (len == 0UL && s->edit_to_id == 0UL && obj == amui.input) {
            amui_later(AMUIM_Edit, AMUI_EDIT_LAST);
            return 1;
        }
        compose_move(s, word ? 0UL : amui_line_step(obj, -1), shift);
        break;
    case RAWKEY_DOWN:
        compose_move(s, word ? len : amui_line_step(obj, 1), shift);
        break;
    case RAWKEY_HOME:
        compose_move(s, word ? 0UL : amui_line_edge(obj, 0), shift);
        break;
    case RAWKEY_END:
        compose_move(s, word ? len : amui_line_edge(obj, 1), shift);
        break;
    default:
        if (msg->Code == RAWKEY_TAB || msg->Code == RAWKEY_ESCAPE ||
            (q & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) != 0) {
            return 0;
        }
        n = amui_key_text(msg, q, typed, sizeof(typed));
        for (k = 0; k < n; ++k) {
            unsigned char c = (unsigned char)typed[k];

            if (c < 32U || (c >= 127U && c < 160U)) {
                return 0; /* a function key's sequence */
            }
        }
        for (k = 0; k < n; ++k) {
            compose_type(&amui.undo, s, typed[k]);
        }
        if (n > 0) {
            amui.typed = 1;
            amui_composed();
        }
        return n > 0;
    }
    amui.undo.kind = 0;
    amui_composed();
    return 1;
}

/* A video's: the space bar, the arrows, its line. */
static int amui_cine_event(amui_view *v, struct IntuiMessage *msg, int x)
{
    char key[8];
    unsigned long now = cine_now();

    if (v->drag == AMUI_DRAG_LINE) {
        if (msg->Class == IDCMP_MOUSEMOVE) {
            amui.cine.now = dv_cine_when(&amui.cine, x);
            amui_cine_bar();
            return 1;
        }
        if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTUP) {
            amui.cine.now = dv_cine_when(&amui.cine, x);
            v->drag = 0;
            cine_seek(amui.cine.now);
            return 1;
        }
    }
    if (v->drag == AMUI_DRAG_LOUD) {
        if (msg->Class == IDCMP_MOUSEMOVE) { /* heard when it is let go */
            amui.cine.volume = dv_cine_loud(&amui.cine, x);
            amui_cine_bar();
            return 1;
        }
        if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTUP) {
            v->drag = 0;
            amui.cine.volume = -1; /* else it may be the same */
            amui_cine_loud(dv_cine_loud(&amui.cine, x));
            return 1;
        }
    }
    if (msg->Class != IDCMP_RAWKEY ||
        (msg->Code & IECODE_UP_PREFIX) != 0) {
        return 0;
    }
    if (msg->Code == RAWKEY_ESCAPE) {
        amui_later(AMUIM_View, DV_CINE_CLOSE);
    } else if ((msg->Qualifier & IEQUALIFIER_CONTROL) != 0 &&
               (msg->Code == RAWKEY_LEFT || msg->Code == RAWKEY_RIGHT)) {
        amui_later(AMUIM_View,
                   msg->Code == RAWKEY_LEFT ? DV_CINE_PREV : DV_CINE_NEXT);
    } else if (msg->Code == RAWKEY_UP) {
        amui_cine_loud(amui.cine.volume + 10);
    } else if (msg->Code == RAWKEY_DOWN) {
        amui_cine_loud(amui.cine.volume - 10);
    } else if (msg->Code == RAWKEY_LEFT) {
        cine_seek(now > AMUI_CINE_LEAP ? now - AMUI_CINE_LEAP : 0UL);
    } else if (msg->Code == RAWKEY_RIGHT) {
        cine_seek(now + AMUI_CINE_LEAP);
    } else if (amui_key_text(msg, 0, key, sizeof(key)) == 1 &&
               key[0] == ' ') {
        amui_later(AMUIM_View, DV_CINE_HOLD);
    } else {
        return 0;
    }
    return 1;
}

/* A story's keys and wheel. 1 = it was for it. */
/* More of the answer, what the font has of it. */
static void amui_tale_more(const char *text, int len)
{
    unsigned long n = (unsigned long)strlen(amui_tale_text);

    for (; len > 0 && n + 1UL < sizeof(amui_tale_text); --len, ++text) {
        unsigned char c = (unsigned char)*text;

        if (c < 127U || c >= 160U) {
            amui_tale_text[n++] = c < 32U ? ' ' : (char)c;
        }
    }
    amui_tale_text[n] = '\0';
    amui_tale_foot();
}

/* A key while the answer is typed. */
static void amui_tale_key(const struct IntuiMessage *msg)
{
    unsigned long n = (unsigned long)strlen(amui_tale_text);
    UWORD q = msg->Qualifier;
    char key[16];
    int len;

    switch (msg->Code) {
    case RAWKEY_ESCAPE:
        amui_later(AMUIM_Watch, DV_STORY_STOP);
        return;
    case RAWKEY_RETURN:
    case RAWKEY_KP_ENTER:
        amui_later(AMUIM_Watch, DV_STORY_SEND);
        return;
    case RAWKEY_BACKSPACE:
        if ((q & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0) {
            n = 1UL; /* all of it */
        }
        amui_tale_text[n > 0UL ? n - 1UL : 0UL] = '\0';
        amui_tale_foot();
        return;
    default:
        break;
    }
    if ((q & (IEQUALIFIER_RCOMMAND | IEQUALIFIER_CONTROL)) != 0) {
        if (amui_key_text(msg, 0, key, sizeof(key)) == 1 &&
            (key[0] == 'v' || key[0] == 'V')) {
            n = tg_gui_clip_read_text(amui_clip, sizeof(amui_clip));
            amui_tale_more(amui_clip, (int)(n < sizeof(amui_clip)
                                                ? n
                                                : sizeof(amui_clip) - 1UL));
        }
        return;
    }
    len = (q & IEQUALIFIER_LCOMMAND) != 0
              ? 0
              : amui_key_text(msg, q, key, sizeof(key));
    if (len > 0 && (unsigned char)key[0] >= 32U &&
        ((unsigned char)key[0] < 127U || (unsigned char)key[0] >= 160U)) {
        amui_tale_more(key, len);
    }
}

static int amui_tale_event(struct IntuiMessage *msg)
{
    char key[8];
    int what = 0;

    if (msg->Class != IDCMP_RAWKEY ||
        (msg->Code & IECODE_UP_PREFIX) != 0) {
        return 0;
    }
    if (amui.tale.look.typed != 0) {
        amui_tale_key(msg);
        return 1;
    }
    switch (msg->Code) {
    case RAWKEY_ESCAPE:
        what = DV_STORY_CLOSE;
        break;
    case RAWKEY_RETURN:
    case RAWKEY_KP_ENTER:
        what = amui.tale.look.answers ? DV_STORY_REPLY : DV_STORY_HOLD;
        break;
    case RAWKEY_LEFT:
    case RAWKEY_NM_WHEEL_UP:
        what = (msg->Qualifier & IEQUALIFIER_CONTROL) != 0 ? DV_STORY_BACK
                                                           : DV_STORY_PREV;
        break;
    case RAWKEY_RIGHT:
    case RAWKEY_NM_WHEEL_DOWN:
        what = (msg->Qualifier & IEQUALIFIER_CONTROL) != 0 ? DV_STORY_ON
                                                           : DV_STORY_NEXT;
        break;
    default:
        if (amui_key_text(msg, 0, key, sizeof(key)) != 1 || key[0] != ' ') {
            return 0;
        }
        what = DV_STORY_HOLD;
        break;
    }
    amui_later(AMUIM_Watch, what);
    return 1;
}

/* The whole screen's own keys, wheel and dragging. 1 = it was for it. */
static int amui_view_event(Object *obj, amui_view *v,
                           struct IntuiMessage *msg, int x, int y, int w,
                           int h)
{
    dv_view *look = &amui.photo.look;
    char key[8];
    int in = 0;

    if (cine_film() != 0) {
        return amui_cine_event(v, msg, x);
    }
    if (msg->Class == IDCMP_MOUSEMOVE && v->drag == AMUI_DRAG_PHOTO) {
        int dx = x - amui.view_x;
        int dy = y - amui.view_y;

        if (amui.view_moved || dx * dx + dy * dy > 16) {
            amui.view_moved = 1;
            if (dv_view_moves(look, w, h) && (dx != 0 || dy != 0)) {
                look->pan_x -= dx;
                look->pan_y -= dy;
                look->rough = 1;
                amui.view_x = x;
                amui.view_y = y;
                amui_redraw(obj);
            }
        }
        return 1;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTUP) {
        if (v->drag == AMUI_DRAG_PHOTO) {
            v->drag = 0;
            if (!amui.view_moved) {
                amui_later(AMUIM_View, DV_VIEW_CLOSE);
            } else if (look->rough) {
                look->rough = 0;
                amui_redraw(obj);
            }
        }
        return 1;
    }
    if (msg->Class != IDCMP_RAWKEY ||
        (msg->Code & IECODE_UP_PREFIX) != 0) {
        return 0;
    }
    switch (msg->Code) {
    case RAWKEY_ESCAPE:
        amui_later(AMUIM_View, DV_VIEW_CLOSE);
        return 1;
    case RAWKEY_LEFT:
        amui_later(AMUIM_View, DV_VIEW_PREV);
        return 1;
    case RAWKEY_RIGHT:
        amui_later(AMUIM_View, DV_VIEW_NEXT);
        return 1;
    case RAWKEY_NM_WHEEL_UP:
    case RAWKEY_NM_WHEEL_DOWN:
        in = msg->Code == RAWKEY_NM_WHEEL_UP ? 1 : -1;
        if ((msg->Qualifier & IEQUALIFIER_CONTROL) == 0) {
            amui_later(AMUIM_View, in > 0 ? DV_VIEW_PREV : DV_VIEW_NEXT);
            return 1;
        }
        break;
    case RAWKEY_DELETE:
        if (look->mine) {
            amui_later(AMUIM_View, DV_VIEW_DELETE);
        }
        return 1;
    default:
        if (amui_key_text(msg, msg->Qualifier & (IEQUALIFIER_LSHIFT |
                                                 IEQUALIFIER_RSHIFT),
                          key, sizeof(key)) != 1) {
            return 0;
        }
        if (key[0] == 'r' || key[0] == 'R') {
            amui_later(AMUIM_View, DV_VIEW_TURN);
            return 1;
        }
        if (key[0] == 'c' && (msg->Qualifier & (IEQUALIFIER_CONTROL |
                                                IEQUALIFIER_RCOMMAND)) != 0) {
            amui_later(AMUIM_View, DV_VIEW_COPY);
            return 1;
        }
        if (strchr("+=-0", key[0]) == 0) {
            return 0;
        }
        in = key[0] == '-' ? -1 : key[0] == '0' ? 0 : 1;
        break;
    }
    dv_view_zoom(look, in);
    amui_redraw(obj);
    return 1;
}

static int amui_spot_at(const amui_view *v, int w, int h, int x, int y,
                        dv_spot *out)
{
    amui_paint paint;
    dv_canvas c;

    memset(out, 0, sizeof(*out));
    if (amui.font == 0 || amui.page != AMUI_PAGE_CHATS) {
        return 0;
    }
    amui_canvas(&c, &paint, 0);
    return dv_chat_spot(&c, &amui.history, amui.state, w, h, v->scroll, x, y,
                        out);
}

/* A message's tag at a place of the chat: amui.tag is it. */
static int amui_tag_on(const amui_view *v, int w, int h, int x, int y)
{
    static dv_spot at;
    const tg_gui_message *m;

    if (amui.busy || !amui_spot_at(v, w, h, x, y, &at) ||
        at.kind != DV_SPOT_REACT) {
        return 0;
    }
    m = &amui.state->messages[at.mi + (int)(at.from / 16UL)];
    if ((m->reactions.min & TG_REACTIONS_TAGS) == 0) {
        return 0;
    }
    amui.tag = m->reactions.items[at.from % 16UL];
    amui.tag_id = m->id;
    return 1;
}

/* What of the strip of somebody not known is there, and whether the card's
   row that leads on is. */
static int amui_asks_at(int w, int x, int y)
{
    amui_paint paint;
    dv_canvas c;

    if (amui.font == 0 || amui_asks_now() == 0) {
        return 0;
    }
    amui_canvas(&c, &paint, 0);
    return dv_asks_at(&c, amui_asks_now(), w, x, y);
}

static int amui_card_at(const amui_view *v, int w, int h, int x, int y)
{
    amui_paint paint;
    dv_canvas c;

    if (amui.font == 0) {
        return 0;
    }
    amui_canvas(&c, &paint, 0);
    return dv_chat_card_at(&c, &amui.history, w, h, v->scroll, x, y);
}

/* The tag of the strip at a place, or -1. */
static int amui_tag_at(int w, int x, int y)
{
    amui_paint paint;
    dv_canvas c;

    if (amui.font == 0 || amui.tags_h == 0) {
        return -1;
    }
    amui_canvas(&c, &paint, 0);
    return amui.hashes ? amui_hashes(&c, x, y, 0, -1, 0)
                       : tags_strip_at(&c, w, x, y);
}

/* The pointer over the statistics, or a press there: 1 = they look
   different now. */
static int amui_stats_at(int x, int y, int press)
{
    amui_paint paint;
    dv_canvas c;

    if (amui.font == 0) {
        return 0;
    }
    amui_canvas(&c, &paint, 0);
    return press ? stats_press(&c, &amui.stats, x, y)
                 : stats_move(&c, &amui.stats, x, y);
}

/* A link of the article there: kept until it is followed. */
static int amui_article_at(int w, int x, int y)
{
    amui_paint paint;
    dv_canvas c;

    if (amui.font == 0) {
        return 0;
    }
    amui_canvas(&c, &paint, 0);
    return article_at(&c, &amui.article, w, x, y, amui.article_url);
}

/* The place in the words of message *id nearest to (x, y), or, for 0, of the
   one that has words there. */
static int amui_words_at(const amui_view *v, int w, int h, int x, int y,
                         unsigned long *id, unsigned long *at)
{
    amui_paint paint;
    dv_canvas c;

    if (amui.font == 0 || amui.page != AMUI_PAGE_CHATS) {
        return 0;
    }
    amui_canvas(&c, &paint, 0);
    return dv_chat_words(&c, &amui.history, amui.state, w, h, v->scroll, x, y,
                         id, at);
}

/* Words of a message may be selected from here on; at once the one clicked
   twice. 1 = there are words. */
static int amui_words_press(Object *obj, amui_view *v, int x, int y, int w,
                            int h)
{
    const tg_gui_state *s = amui.state;
    dv_chat *t = &amui.history;
    unsigned long id = 0UL;
    unsigned long at = 0UL;
    int i;

    if (dv_chat_media_at(t, h, v->scroll, x, y) >= 0 ||
        !amui_words_at(v, w, h, x, y, &id, &at)) {
        return 0;
    }
    for (i = 0; i < s->message_count && s->messages[i].id != id; ++i) {
        ;
    }
    if (i >= s->message_count) {
        return 0;
    }
    amui.words_len = (unsigned long)strlen(s->messages[i].text);
    t->sel_from = t->sel_to = at;
    if (amui.press_twice) {
        dv_word_at(s->messages[i].text, at, &t->sel_from, &t->sel_to);
        t->sel_id = t->sel_to > t->sel_from ? id : 0UL;
        v->down = 0;
        amui_redraw(obj);
    } else {
        amui.press_id = id;
        v->drag = AMUI_DRAG_WORDS; /* once it moves */
    }
    return 1;
}

/* The mouse moved with the button down: up to there, or, over another
   message, whole messages. */
static void amui_words_drag(Object *obj, amui_view *v, int x, int y, int w,
                            int h)
{
    dv_chat *t = &amui.history;
    unsigned long id = amui.press_id;
    unsigned long at = 0UL;
    int to = dv_chat_row(t, amui.state, h, v->scroll, y);

    if (t->sel_id == 0UL && x < amui.press_x + 4 && x > amui.press_x - 4 &&
        y < amui.press_y + 4 && y > amui.press_y - 4) {
        return;
    }
    v->down = 0; /* no click on the link it began at */
    if (to >= 0 && amui.pick_from >= 0 && to != amui.pick_from &&
        !amui.busy && amui.pick_from < t->count) {
        t->sel_id = 0UL;
        v->drag = AMUI_DRAG_PICK;
        amui.pick_to = to;
        amui_pick_sweep(amui.pick_from, to);
        return;
    }
    if (amui_words_at(v, w, h, x, y, &id, &at) &&
        (t->sel_id == 0UL || at != t->sel_to)) {
        t->sel_id = id;
        t->sel_to = at;
        amui_redraw(obj);
    }
}

/* The mouse pointer over something to click. */
static void amui_hand(struct Window *win, int on)
{
    if (on == amui.hand) {
        return;
    }
    amui.hand = on;
#if defined(__MORPHOS__)
    SetWindowPointer(win, WA_PointerType,
                     on ? POINTERTYPE_SELECTLINK : POINTERTYPE_NORMAL,
                     TAG_DONE);
#else
    (void)win;
    (void)on;
#endif
}

static int amui_form_at(int w, int x, int y)
{
    amui_paint paint;
    dv_canvas c;

    amui_canvas(&c, &paint, 0);
    return dv_form_foot_at(&c, &amui.form.look, w, x, y);
}

static void amui_press(Object *obj, amui_view *v, int x, int y, int w, int h)
{
    int at;
    int size;

    if (amui_scrolls(v) && x >= w - DV_SCROLL_W &&
        dv_scroll_thumb(h, amui_total(v, h), amui_top(v, h), &at, &size)) {
        if (y >= at && y < at + size) {
            v->drag = AMUI_DRAG_BAR;
            v->drag_at = y - at;
            amui_redraw(obj);
        } else { /* beside the handle: a page that way */
            int page = (y < at ? -1 : 1) * (h - 40);

            amui_scroll_to(obj, v,
                           v->scroll +
                               (amui_from_top(v) ? page : -page));
        }
        return;
    }
    if (v->kind == AMUI_LIST) {
        int row = dv_list_row_at(amui.state, y + v->scroll);

        amui.want_topic = dv_list_topic_at(amui.state, x, y + v->scroll);
        if (row >= 0 && (amui_pin_row(row) || (amui.folders.count > 0 &&
                                               amui_carry_row(row)))) {
            v->drag = amui_pin_row(row) ? AMUI_DRAG_PIN
                                        : AMUI_DRAG_CHAT; /* or a click, if it stays there */
            amui.pin_of = amui.state->chats[row].index;
            amui.pin_from = amui.pin_at = row;
            amui.pin_moved = 0;
            amui.press_y = y;
            amui.press_x = x;
        } else if (row >= 0) {
            amui_later(AMUIM_Open, row);
        } else if (dv_list_head_at(amui.state, y + v->scroll) >= 0) {
            amui.popup_x = _window(obj)->LeftEdge + _mleft(obj) + w - 6;
            amui.popup_y = _window(obj)->TopEdge + _mtop(obj) + y;
            amui_later(AMUIM_Found,
                       dv_list_head_at(amui.state, y + v->scroll));
        } else if (row == DV_LIST_STORIES) {
            row = dv_strip_at(amui_strip_now(), w, x, y + v->scroll);
            if (row >= 0) {
                amui_later(AMUIM_Tale, row);
            } else if (row != -1) {
                (void)dv_strip_move(amui_strip_now(), w,
                                    (row == DV_STRIP_ON ? 3 : -3) *
                                        DV_STRIP_CELL);
                amui_redraw(obj);
            }
        } else if (row == DV_LIST_ARCHIVE) {
            amui_later(AMUIM_Menu, amui.state->archive_view ||
                                           amui.state->community_view
                                       ? AMUI_DO_CHATS
                                       : AMUI_DO_ARCHIVE);
        }
    } else if (v->kind == AMUI_BESIDE) {
        int k = amui_beside != 0 ? dv_beside_at(amui_beside, y + v->scroll)
                                 : -1;

        if (k != -1) {
            amui_later(AMUIM_Beside, k);
        }
    } else if (v->kind == AMUI_BESIDE_TOP) {
        if (amui.folders.count == 0) {
            amui_later(AMUIM_Menu, 0);
        } else {
            amui_later(AMUIM_Beside, AMUI_BESIDE_FIND);
        }
    } else if (v->kind == AMUI_FORUM_TOP) {
        amui_later(AMUIM_Forum, dv_forum_at(w, x));
    } else if (v->kind == AMUI_RAIL) {
        int k = dv_folders_at(&amui.folders, y);

        if (k >= 0 && k < amui.folders.count &&
            amui.folders.title[k][0] != '\0' && !amui.busy) {
            v->drag = AMUI_DRAG_FOLDER; /* or a click, if it stays there */
            amui.pin_from = amui.pin_at = k;
            amui.pin_moved = 0;
            amui.press_y = y;
        } else if (k >= 0) {
            amui_later(AMUIM_Folder, k);
        } else if (k == DV_RAIL_MENU) {
            amui_later(AMUIM_Menu, 0);
        } else if (k == DV_RAIL_EDIT || k == DV_RAIL_ARCHIVE) {
            amui_later(AMUIM_Folder, k);
        }
    } else if (v->kind == AMUI_MENU) {
        int k = dv_menu_at(&amui.items, y + v->scroll);

        if (k == DV_MENU_HEAD) {
            amui_later(AMUIM_Menu, AMUI_DO_ACCOUNTS);
        } else if (k >= 0) {
            amui_later(AMUIM_Menu, amui.items.item[k].id);
        }
    } else if (v->kind == AMUI_VIEW && cine_film() != 0) {
        int k = dv_cine_at(&amui.cine, w, h, x, y);

        if (k == DV_CINE_LINE) {
            v->drag = AMUI_DRAG_LINE;
            amui.cine.now = dv_cine_when(&amui.cine, x);
            amui_cine_bar();
        } else if (k == DV_CINE_LOUD) {
            v->drag = AMUI_DRAG_LOUD;
            amui.cine.volume = dv_cine_loud(&amui.cine, x);
            amui_cine_bar();
        } else if (k != 0) {
            amui_later(AMUIM_View, k);
        }
    } else if (v->kind == AMUI_VIEW) {
        int k = dv_view_at(&amui.photo.look, w, h, x, y);

        if (k == DV_VIEW_PHOTO) {
            v->drag = AMUI_DRAG_PHOTO;
            amui.view_x = x;
            amui.view_y = y;
            amui.view_moved = 0;
        } else if (k != 0) {
            amui_later(AMUIM_View, k);
        }
    } else if (v->kind == AMUI_TALE) {
        int k = dv_story_at(&amui.tale.look, w, h, x, y);

        if (k != 0) {
            amui_later(AMUIM_Watch, k);
        }
    } else if (v->kind == AMUI_POPUP) {
        int k = dv_popup_at(&amui.actions, x, y);

        if (k >= 0) {
            amui_later(AMUIM_Popup, k);
        }
    } else if (v->kind == AMUI_HEADER) {
        int k = dv_header_at(amui.state, w, x);

        if (k != 0) {
            amui.popup_x = _window(obj)->LeftEdge + _mleft(obj) + w - 6;
            amui.popup_y = _window(obj)->TopEdge + _mtop(obj) + h - 6;
            amui_later(AMUIM_Header, k);
        }
    } else if (v->kind == AMUI_SET_TOP) {
        int k = dv_info_top_at(amui.set.page != 0, w, x);

        if (k != 0) {
            amui_later(AMUIM_Settings, -k);
        }
    } else if (v->kind == AMUI_SET) {
        int k = dv_info_at(&amui.set.info, w, x, y + v->scroll);

        if (k >= 0) {
            amui.popup_x = _window(obj)->LeftEdge + _mleft(obj) + x;
            amui.popup_y = _window(obj)->TopEdge + _mtop(obj) + y;
            amui_later(AMUIM_Settings, dv_info_id(&amui.set.info, k));
        }
    } else if (v->kind == AMUI_STATS_TOP) {
        if (dv_info_top_at(1, w, x) != 0) {
            amui_later(AMUIM_Stats, 0);
        }
    } else if (v->kind == AMUI_STATS && amui.article.on) {
        if (amui_article_at(w, x, y + v->scroll)) {
            amui_later(AMUIM_Stats, 1);
        }
    } else if (v->kind == AMUI_STATS) {
        if (amui_stats_at(x, y + v->scroll, 1)) {
            amui_redraw(obj);
        }
    } else if (v->kind == AMUI_INFO_TOP) {
        int k = dv_info_top_at(amui_info_with(), w - 1, x - 1);

        if (k != 0) {
            amui_later(AMUIM_Info, -k);
        }
    } else if (v->kind == AMUI_INFO) {
        int k = dv_info_seen_at(&amui.about.info, w - 1, x - 1, y,
                                v->scroll);

        if (k >= 0) {
            amui_later(AMUIM_Info, dv_info_id(&amui.about.info, k));
        }
    } else if (v->kind == AMUI_SEND_TOP) {
        int k = dv_send_top_at(&amui.send, w, h, x, y, v->scroll);

        if (k != 0) {
            amui.popup_x = _window(obj)->LeftEdge + _mleft(obj) + x;
            amui.popup_y = _window(obj)->TopEdge + _mtop(obj) + y;
            amui_later(AMUIM_Box, k);
        }
    } else if (v->kind == AMUI_FORM_FOOT) {
        if (amui_form_at(w, x, y) != 0) {
            amui.popup_x = _window(obj)->LeftEdge + _mleft(obj) + x;
            amui.popup_y = _window(obj)->TopEdge + _mtop(obj) + y;
            amui_later(AMUIM_Form, amui_form_at(w, x, y));
        }
    } else if (v->kind == AMUI_FORM_MARK) {
        amui_later(AMUIM_Form, AMUI_FORM_CHOSE + v->icon);
    } else if (v->kind == AMUI_SET_FOOT) {
        if (v->over != 0) {
            amui_later(AMUIM_Settings, -AMUI_SET_ENDS - v->over);
        }
    } else if (v->kind == AMUI_SEND_BUTTONS) {
        if (v->over != 0) {
            amui_later(AMUIM_Box, v->over);
        }
    } else if (v->kind == AMUI_CHAT) {
        if (amui.emoji_on) {
            amui_later(AMUIM_Emoji, -1); /* a click beside the panel */
            return;
        }
        amui.press_id = 0UL;
        amui.press_x = x;
        amui.press_y = y;
        if (amui.history.sel_id != 0UL) {
            amui.history.sel_id = 0UL;
            amui_redraw(obj);
        }
        amui.pick_from = dv_chat_row(&amui.history, amui.state, h, v->scroll,
                                     y);
        if (dv_jump_at(amui_jump_buttons(v, h), w, h, x, y) != 0) {
            amui_later(AMUIM_Bottom,
                       dv_jump_at(amui_jump_buttons(v, h), w, h, x, y));
        } else if (amui.state->pick_mode) {
            int mi = dv_chat_hit(&amui.history, w, h, v->scroll, x, y);

            if (mi >= 0 && amui.history.box[mi].parts != 1) {
                /* one of an album */
                amui_later(AMUIM_Pick, mi * 4 | amui.press_shift);
            } else if (amui.pick_from >= 0) {
                amui_later(AMUIM_Pick,
                           amui.pick_from * 4 | 2 | amui.press_shift);
            }
        } else if (amui_spot_at(v, w, h, x, y, &amui.press_spot)) {
            v->down = 1;
            if (amui.press_spot.kind == DV_SPOT_LINK) {
                amui_words_press(obj, v, x, y, w, h);
            }
        } else if (amui_words_press(obj, v, x, y, w, h)) {
            ;
        } else if (amui_card_at(v, w, h, x, y)) {
            amui_later(AMUIM_Stranger, 0);
        } else {
            int mi = dv_chat_media_at(&amui.history, h, v->scroll, x, y);
            dv_cell line;

            if (dv_chat_heard(&amui.history, amui.state, h, v->scroll,
                              &line) &&
                x >= line.x && x < line.x + line.w && y >= line.y &&
                y < line.y + line.h) {
                amui_line_press(v, line.x, line.w, x);
            } else if (mi >= 0) {
                amui.press_id = amui.state->messages[mi].id;
                v->down = 1;
            } else if (amui.press_twice && amui.pick_from >= 0) {
                amui.answer_id = amui.state->messages[amui.pick_from].id;
                amui_later(AMUIM_Edit, AMUI_EDIT_ANSWER);
            } else if (amui.pick_from >= 0 &&
                       dv_chat_hit(&amui.history, w, h, v->scroll, x, y) <
                           0) {
                v->drag = AMUI_DRAG_PICK; /* once it moves */
                amui.pick_to = -1;
            }
        }
    } else if (v->kind == AMUI_WIDE) {
        amui_later(AMUIM_Wide, 0);
    } else if (v->kind == AMUI_BOT) {
        amui_later(AMUIM_Bot, 0);
    } else if (v->kind == AMUI_BAR) {
        if (v->icon == AMUI_ICON_TAGS) {
            if (amui_tag_at(w, x, y) >= 0) {
                amui_later(AMUIM_Tag, amui_tag_at(w, x, y));
            }
        } else if (v->icon == DV_ICON_PLAY) {
            if (y >= h - DV_HEAR_LINE && w > 0) {
                amui_line_press(v, 0, w, x);
            } else {
                amui_later(AMUIM_Hear, dv_hear_at(amui_hear_is(), w, x));
            }
        } else if (v->icon == DV_ICON_PERSON) {
            if (amui_asks_at(w, x, y) != 0) {
                amui_later(AMUIM_Stranger, amui_asks_at(w, x, y));
            }
        } else if (v->icon == DV_ICON_TRANSLATE) {
            amui_later(AMUIM_Tongue, x >= w - DV_BAR_CROSS_W);
        } else if (v->icon == DV_ICON_SHIELD) {
            amui_later(AMUIM_Proxy, 0);
        } else if (v->icon == DV_ICON_PIN) {
            amui_later(AMUIM_Pin, x >= w - DV_BAR_CROSS_W);
        } else if (x >= w - DV_BAR_CROSS_W) {
            amui_later(AMUIM_Cancel, v->icon);
        } else if (v->icon == DV_ICON_REPLY && dv_swap_at(x) &&
                   amui_swap() != 0) {
            amui_later(AMUIM_Attach, 0);
        } else if (v->icon == DV_ICON_REPLY) {
            amui_later(AMUIM_Show, 0);
        }
    } else if (amui_is_login(v)) {
        int what = amui_login_at(v, w, h, x, y);

        if (what == DV_LOGIN_SHIELD) {
            amui_later(AMUIM_Proxy, 0);
        } else if (what != 0) {
            amui_later(AMUIM_Login, what);
        }
    } else if (v->kind == AMUI_BUTTON) {
        v->down = 1;
    }
}

/* A chat of the list on show, which the mouse may carry to a folder. */
static int amui_carry_row(int row)
{
    const tg_gui_state *s = amui.state;

    return row >= 0 && row < s->chat_count && s->chats[row].index != 0UL &&
           !s->chats[row].contact_row &&
           s->chats[row].index != TG_GUI_ARCHIVE_MORE_INDEX &&
           !TG_GUI_IS_ARCHIVE_EXTRA_ROW(s->chats[row].index) &&
           !TG_GUI_IS_NOT_A_CHAT_ROW(s->chats[row].index) && !s->in_search &&
           !s->in_filter && !s->archive_view && !s->community_view &&
           !tg_gui_topics_listed(s) && amui.forward_id == 0UL &&
           amui.adding == 0UL && !amui.find && !amui.busy;
}

/* One that is pinned: it may be carried to another place of the list too. */
static int amui_pin_row(int row)
{
    return amui_carry_row(row) && amui.state->chats[row].pinned;
}

/* Where the chat held is now, -1 = gone. */
static int amui_carry_at(void)
{
    int k;

    for (k = 0; k < amui.state->chat_count; ++k) {
        if (amui.state->chats[k].index == amui.pin_of) {
            return k;
        }
    }
    return -1;
}

static void amui_carry_pointer(struct Window *win, int on)
{
#if defined(__MORPHOS__)
    SetWindowPointer(win, WA_PointerType,
                     on ? POINTERTYPE_MOVE : POINTERTYPE_NORMAL, TAG_DONE);
#else
    (void)win;
    (void)on;
#endif
    amui.hand = 0;
}

static void amui_carry_end(Object *obj)
{
    if (amui.folders.carry) {
        amui.folders.carry = 0;
        amui.folders.drop = -1;
        amui_carry_pointer(_window(obj), 0);
        amui_redraw(amui.rail);
    }
}

/* The chat held moved with the mouse, now at (mx, my) of the window. A
   pinned one is on its way to a folder only left of the list. */
static void amui_carry(Object *obj, amui_view *v, int mx, int my)
{
    dv_folders *f = &amui.folders;
    int x = mx - _mleft(amui.rail);
    int y = my - _mtop(amui.rail);
    int in = x >= 0 && y >= 0 && x < _mwidth(amui.rail) &&
             y < _mheight(amui.rail);
    int row;

    if (!f->carry) {
        row = amui_carry_at();
        if (amui.busy || f->count == 0 || row < 0 ||
            (v->drag == AMUI_DRAG_PIN && mx >= _mleft(obj))) {
            return;
        }
        if (v->drag == AMUI_DRAG_PIN && amui.pin_moved) {
            amui_pin_shift(v, amui.pin_from); /* it keeps its place */
            row = amui_carry_at();
        }
        amui.carried = amui.state->chats[row];
        f->held = &amui.carried;
        f->drop = -1;
        f->carry = 1;
        f->carry_x = -1;
        amui.pin_moved = 1;
        amui_carry_has();
        amui_carry_pointer(_window(obj), 1);
        amui_redraw(amui.rail);
    } else if (v->drag == AMUI_DRAG_PIN && mx >= _mleft(obj)) {
        amui_carry_end(obj); /* back among the pins */
        return;
    }
    if (in || f->carry_x >= 0) {
        f->drop = in ? dv_folders_drop_at(f, y) : -1;
        f->carry_x = in ? x : -1;
        f->carry_y = y;
        amui_redraw(amui.rail);
    }
}

/* The chat held put on row `to`, those between making room; only here,
   until it is dropped. */
static void amui_pin_shift(amui_view *v, int to)
{
    static tg_gui_chat held;
    tg_gui_state *s = amui.state;
    unsigned long open = s->selected_chat >= 0
                             ? s->chats[s->selected_chat].index
                             : 0UL;
    int at = amui.pin_at;
    int k;

    if (!amui_pin_row(to) || !amui_pin_row(at) ||
        s->chats[at].index != amui.pin_of) {
        return; /* not among the pins; or the list was made again */
    }
    held = s->chats[at];
    if (to > at) {
        memmove(&s->chats[at], &s->chats[at + 1],
                (size_t)(to - at) * sizeof(held));
    } else {
        memmove(&s->chats[to + 1], &s->chats[to],
                (size_t)(at - to) * sizeof(held));
    }
    s->chats[to] = held;
    for (k = 0; open != 0UL && k < s->chat_count; ++k) {
        if (s->chats[k].index == open) {
            s->selected_chat = k;
            break;
        }
    }
    amui.pin_at = v->over = to;
    amui.pin_moved = 1;
    amui_redraw(amui.list);
}

/* The chat held was dropped: Telegram is told of its place. */
static void amui_pins_drop(void)
{
    tg_gui_state *s = amui.state;
    int at = amui.pin_at;
    int beside = at > amui.pin_from ? at - 1 : at + 1;
    char why[AMUI_WHY];
    int rc;

    if (at == amui.pin_from || !amui_pin_row(at) || !amui_pin_row(beside) ||
        s->chats[at].index != amui.pin_of) {
        return;
    }
    why[0] = s->status[0] = '\0';
    amui.busy = 1;
    if (tg_gui_session_folder_count() > 0 &&
        tg_gui_session_folder_title(tg_gui_session_folder_current())[0] !=
            '\0') {
        rc = tg_gui_session_folder_pin_place(amui.pin_of,
                                             s->chats[beside].index, why,
                                             sizeof(why), stdout);
        folders_say(s, rc, why);
        if (rc != 0) {
            tg_gui_session_refresh_chats();
        }
    } else {
        rc = tg_gui_session_move_pin(at, beside);
        rc = rc == 0 ? tg_gui_session_send_pins(stdout) : rc;
        if (rc == 2) {
            tg_gui_session_refresh_chats();
            tg_gui_window_copy(s->status, sizeof(s->status),
                               TG_STR(MSG_ST_COULD_NOT_MOVE_THE_PIN));
        }
    }
    amui.busy = 0;
    amui_folders_moved();
    if (s->status[0] != '\0') {
        amui_toast(s->status);
        s->status[0] = '\0';
    }
}

static void amui_drag(Object *obj, amui_view *v, int y, int h)
{
    int total = amui_total(v, h);
    int at;
    int size;
    int top;

    if (!dv_scroll_thumb(h, total, 0, &at, &size) || h - 4 <= size) {
        return;
    }
    top = (int)((double)(y - v->drag_at - 2) * (double)(total - h) /
                (double)(h - 4 - size));
    top = top < 0 ? 0 : top > total - h ? total - h : top;
    amui_scroll_to(obj, v, amui_from_top(v) ? top : total - h - top);
}

static int amui_send_button(const dv_send *b, int w, int x, int y)
{
    amui_paint paint;
    dv_canvas c;

    amui_canvas(&c, &paint, 0);
    return dv_send_buttons_at(&c, b, w, x, y);
}

/* ---- The bubbles of help ---- */

/* When the message under the mouse was sent, at its time. */
static int amui_tip_time(const amui_view *v, int h, int x, int y, char *out,
                         unsigned long size)
{
    tg_gui_state *s = amui.state;
    int row = dv_chat_row(&amui.history, s, h, v->scroll, y);
    const tg_gui_message *m;
    const dv_box *b;
    unsigned long today = s->today;
    unsigned long n;
    int foot;

    if (row < 0 || row >= amui.history.count) {
        return 0;
    }
    b = &amui.history.box[row];
    m = &s->messages[row + (b->parts > 1 ? b->parts - 1 : 0)];
    foot = h - amui.history.total + v->scroll + b->by + b->bh;
    if (m->has_views && y >= foot - 22 && y < foot) {
        amui_paint paint;
        dv_canvas c;

        amui_canvas(&c, &paint, 0);
        if (dv_time_views_at(&c, m, b->bx + b->bw - DV_MSG_PAD_X + 2 - x)) {
            char text[16];

            sprintf(text, "%lu", m->views);
            tg_locale_format(out, size / 2UL, TG_STR(MSG_M_TIP_VIEWS), text);
            if (m->has_forwards && m->forwards != 0UL) {
                strcat(out, ", ");
                n = (unsigned long)strlen(out);
                sprintf(text, "%lu", m->forwards);
                tg_locale_format(out + n, size - n, TG_STR(MSG_M_TIP_SHARES),
                                 text);
            }
            return 1;
        }
    }
    if (y < foot - 22 || y >= foot || x >= b->bx + b->bw ||
        x < b->bx + b->bw - 80 || m->day == 0UL || m->clock[0] == '\0') {
        return 0;
    }
    s->today = 0UL; /* the whole date, whatever day it is */
    tg_gui_day_label(s, m->day, out, size - 8UL);
    s->today = today;
    n = (unsigned long)strlen(out);
    sprintf(out + n, ", %.5s", m->clock);
    return 1;
}

/* What there is to say of the place x, y in a view; "" = nothing. */
static const char *amui_tip(const amui_view *v, int w, int h, int x, int y)
{
    static char tip[96];
    const char *text = "";
    int action = KEYS_NONE;

    if (v->kind == AMUI_BOT) {
        text = amui.bot_does == AMUI_BOT_SENDER ? TG_STR(MSG_M_SEND_AS)
               : amui.bot_does == 1 ? TG_STR(MSG_W_BOT_MENU_TITLE)
                                  : amui.bot_text;
    } else if (v->kind == AMUI_BUTTON) {
        switch (v->icon) {
        case DV_ICON_MENU: text = TG_STR(MSG_K_MAIN_MENU); break;
        case DV_ICON_SHIELD: text = TG_STR(MSG_M_PROXY_TIP); break;
        case DV_ICON_CLIP: action = KEYS_FILE; break;
        case DV_ICON_SMILE: text = TG_STR(MSG_K_EMOJI); break;
        case DV_ICON_MIC: action = KEYS_VOICE; break;
        case DV_ICON_SEND: text = TG_STR(MSG_G_SEND); break;
        default: break;
        }
    } else if (v->kind == AMUI_BESIDE) { /* there is no name to read */
        int k = amui_beside != 0 ? dv_beside_at(amui_beside, y + v->scroll)
                                 : -1;

        if (k >= 0) {
            tg_gui_window_copy(tip, sizeof(tip), amui_beside->chats[k].name);
            dv_plain_label(tip);
            text = tip;
        } else if (k == DV_BESIDE_ARCHIVE) {
            text = TG_STR(MSG_MENU_ARCHIVE);
        }
    } else if (v->kind == AMUI_BAR && v->icon == DV_ICON_SHIELD) {
        text = amui.line_text; /* the line may be too short for it */
    } else if (v->kind == AMUI_BAR && v->icon == DV_ICON_PLAY) {
        switch (dv_hear_at(amui_hear_is(), w, x)) {
        case DV_HEAR_PACE: text = TG_STR(MSG_M_HEAR_PACE); break;
        case DV_HEAR_PREV: text = TG_STR(MSG_M_HEAR_PREV); break;
        case DV_HEAR_NEXT: text = TG_STR(MSG_M_HEAR_NEXT); break;
        case DV_HEAR_SHUFFLE: text = TG_STR(MSG_M_HEAR_SHUFFLE); break;
        case DV_HEAR_REPEAT:
            text = heard_repeat() == 0   ? TG_STR(MSG_M_HEAR_ALL)
                   : heard_repeat() == 1 ? TG_STR(MSG_M_HEAR_ONE)
                                         : TG_STR(MSG_M_HEAR_ONCE);
            break;
        default: break;
        }
    } else if (v->kind == AMUI_BAR && v->icon == DV_ICON_REPLY) {
        text = dv_swap_at(x) && amui_swap() != 0 ? TG_STR(MSG_W_REPLACE_FILE)
                                                 : "";
    } else if (v->kind == AMUI_HEADER) {
        switch (dv_header_at(amui.state, w, x)) {
        case DV_HEADER_SEARCH: action = KEYS_FIND; break;
        case DV_HEADER_COLUMN: text = TG_STR(MSG_K_DETAILS); break;
        case DV_HEADER_DOTS: action = KEYS_MENU; break;
        default: break;
        }
    } else if (v->kind == AMUI_VIEW && cine_film() == 0) {
        int k = dv_view_at(&amui.photo.look, w, h, x, y);

        if (k >= DV_VIEW_SIZE) {
            viewer_size_told(&amui.photo, k - DV_VIEW_SIZE, tip);
            return tip;
        }
        switch (k) {
        case DV_VIEW_FORWARD: text = TG_STR(MSG_G_SEL_FORWARD); break;
        case DV_VIEW_SAVE: text = TG_STR(MSG_W_SAVE); break;
        case DV_VIEW_TURN: text = TG_STR(MSG_M_VIEW_TURN); break;
        case DV_VIEW_COPY: text = TG_STR(MSG_MENU_COPY); break;
        case DV_VIEW_GO: text = TG_STR(MSG_M_VIEW_GO); break;
        case DV_VIEW_DELETE: text = TG_STR(MSG_G_SEL_DELETE); break;
        default: break;
        }
    } else if (v->kind == AMUI_SEND_TOP) {
        text = dv_send_top_at(&amui.send, w, h, x, y, v->scroll) ==
                       DV_SEND_EDIT
                   ? TG_STR(MSG_M_CROP_HINT)
                   : "";
    } else if (v->kind == AMUI_CROP) {
        text = amui.square.any && y >= amui.square.at.y + amui.square.at.h &&
                       x < 48
                   ? TG_STR(MSG_M_VIEW_TURN)
                   : "";
    } else if (v->kind == AMUI_CHAT && !amui.emoji_on) {
        switch (dv_jump_at(amui_jump_buttons(v, h), w, h, x, y)) {
        case DV_JUMP_DOWN: text = TG_STR(MSG_K_NEWEST); break;
        case DV_JUMP_NAMED: text = TG_STR(MSG_K_MENTION); break;
        case DV_JUMP_LOVED: text = TG_STR(MSG_M_TO_LOVED); break;
        case DV_JUMP_VOTED: text = TG_STR(MSG_M_TO_VOTES); break;
        default:
            action = dv_chat_media_at(&amui.history, h, v->scroll, x, y);
            if (action >= 0 && amui.state->messages[action].ttl != 0UL &&
                amui.state->messages[action].ttl >= 0x7fffffffUL) {
                return amui.state->messages[action].playable == 2 ||
                               amui.state->messages[action].round
                           ? TG_STR(MSG_M_ONCE_HEARD)
                           : TG_STR(MSG_M_ONCE_SEEN);
            }
            return amui_tip_time(v, h, x, y, tip, sizeof(tip)) ? tip : "";
        }
    }
    if (action != KEYS_NONE) {
        keys_tip(action, tip, sizeof(tip));
        return tip;
    }
    return text;
}

static void amui_tip_end(void)
{
    if (amui.tip_bubble != 0) {
        DoMethod(amui.tip_obj, MUIM_DeleteBubble, (ULONG)amui.tip_bubble);
        amui.tip_bubble = 0;
    }
    amui.tip_beats = 0;
    amui.tip[0] = '\0';
}

/* The mouse moved: over something else the bubble goes, and one comes when
   it rests there. */
static void amui_tip_look(Object *obj, const amui_view *v, int inside, int x,
                          int y)
{
    const char *text;

    if (!inside) {
        if (amui.tip_obj == obj) {
            amui_tip_end();
        }
        return;
    }
    text = v->drag == 0 && amui.popup == 0
               ? amui_tip(v, _mwidth(obj), _mheight(obj), x, y)
               : "";
    if (amui.tip_obj != obj || strcmp(text, amui.tip) != 0) {
        amui_tip_end();
        amui.tip_obj = obj;
        tg_gui_window_copy(amui.tip, sizeof(amui.tip), text);
    }
    if (amui.tip_bubble == 0) {
        amui.tip_x = _mleft(obj) + x;
        amui.tip_y = _mtop(obj) + y;
        amui.tip_beats = amui.tip[0] != '\0' ? AMUI_TIP_BEATS : 0;
    }
}

static void amui_tip_beat(void)
{
    if (amui.tip_beats > 0 && --amui.tip_beats == 0 &&
        amui_data(amui.tip_obj)->shown) {
        amui.tip_bubble = (APTR)DoMethod(
            amui.tip_obj, MUIM_CreateBubble, amui.tip_x, amui.tip_y,
            (ULONG)amui.tip, MUIV_CreateBubble_DontHidePointer);
    }
}

/* What still listens while a proxy is waited for: the way to the proxies,
   their page and their boxes. */
static int amui_proxy_part(const amui_view *v)
{
    return v->icon == DV_ICON_SHIELD || v->kind == AMUI_ASK ||
           amui_is_login(v) ||
           (proxies_is_page(amui.set.page) &&
            (v->kind == AMUI_SET || v->kind == AMUI_SET_TOP)) ||
           (v->kind == AMUI_POPUP &&
            amui.popup_what == AMUI_POPUP_PROXY) ||
           (v->kind == AMUI_FORM_FOOT && amui_form_proxy(amui.form.what));
}

static ULONG amui_event(Object *obj, amui_view *v, struct IntuiMessage *msg)
{
    int w = _mwidth(obj);
    int h = _mheight(obj);
    int x;
    int y;
    int inside;
    int over;

    if (msg == 0 || !v->shown) {
        return 0;
    }
    amui.touched = (unsigned long)time(0);
    if (amui.pumping && !amui_proxy_part(v)) {
        if (msg->Class == IDCMP_MOUSEBUTTONS && msg->Code == SELECTUP) {
            if (v->drag == AMUI_DRAG_PIN || v->drag == AMUI_DRAG_CHAT) {
                amui_carry_end(obj);
            }
            v->drag = v->down = 0;
        }
        return 0;
    }
    x = msg->MouseX - _mleft(obj);
    y = msg->MouseY - _mtop(obj);
    inside = x >= 0 && y >= 0 && x < w && y < h;
    if (msg->Class == IDCMP_MOUSEMOVE) {
        amui_tip_look(obj, v, inside, x, y);
    } else {
        amui_tip_end();
    }
    if (v->kind == AMUI_CROP) {
        return amui_crop_event(obj, v, msg, x, y) ? MUI_EventHandlerRC_Eat
                                                  : 0;
    }
    if (v->kind == AMUI_ASK) {
        return amui_ask_event(obj, v, msg, x, y) ? MUI_EventHandlerRC_Eat : 0;
    }
    if (v->kind == AMUI_DATES) {
        return amui_dates_event(obj, v, msg, x, y)
                   ? MUI_EventHandlerRC_Eat
                   : 0;
    }
    if (amui_is_login(v) && msg->Class == IDCMP_RAWKEY &&
        msg->Code == RAWKEY_HELP) { /* the manual, before the login too */
        amui_later(AMUIM_Strip, AMUI_BAR_HELP);
        return MUI_EventHandlerRC_Eat;
    }
    if (v->kind == AMUI_CHAT && msg->Class == IDCMP_RAWKEY &&
        (msg->Code & IECODE_UP_PREFIX) == 0 && amui.box == 0 &&
        amui_window_key(msg)) {
        return MUI_EventHandlerRC_Eat;
    }
    if (v->kind == AMUI_CHAT && amui_emoji_event(v, msg, x, y, w, h)) {
        return MUI_EventHandlerRC_Eat;
    }
    if (v->kind == AMUI_CHAT && !amui.emoji_on &&
        (amui.people.count > 0 ? amui_people_event(msg, x, y, w, h)
                               : amui_finds_event(msg, x, y, w, h))) {
        return MUI_EventHandlerRC_Eat;
    }
    if (v->kind == AMUI_VIEW && amui_view_event(obj, v, msg, x, y, w, h)) {
        return MUI_EventHandlerRC_Eat;
    }
    if (v->kind == AMUI_TALE && amui_tale_event(msg)) {
        return MUI_EventHandlerRC_Eat;
    }
    if (v->kind == AMUI_COMPOSE && msg->Class == IDCMP_RAWKEY && v->active &&
        (msg->Code & IECODE_UP_PREFIX) == 0 && amui_compose_key(obj, msg)) {
        return MUI_EventHandlerRC_Eat;
    }
    if (msg->Class == IDCMP_RAWKEY) {
        int step = msg->Code == RAWKEY_NM_WHEEL_UP     ? -AMUI_WHEEL_STEP
                   : msg->Code == RAWKEY_NM_WHEEL_DOWN ? AMUI_WHEEL_STEP
                                                       : 0;

        if (v->kind == AMUI_SET && keys_waiting() &&
            (msg->Code & IECODE_UP_PREFIX) == 0) {
            int mods;
            int key = msg->Code == RAWKEY_ESCAPE ? -1
                      : msg->Code == RAWKEY_BACKSPACE ||
                              msg->Code == RAWKEY_DELETE
                          ? 0
                          : amui_key_of(msg, &mods);

            if (key != 0 || msg->Code == RAWKEY_BACKSPACE ||
                msg->Code == RAWKEY_DELETE) {
                keys_offer(key > 0 ? mods : 0, key);
                amui_later(AMUIM_Settings, KEYS_PRESSED);
            }
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == RAWKEY_ESCAPE && amui.folders.carry) {
            amui_data(amui.list)->drag = 0; /* dropped nowhere */
            amui_carry_end(amui.list);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == RAWKEY_ESCAPE && v->kind == AMUI_POPUP) {
            amui_later(AMUIM_Popup, -amui.popup_no);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == RAWKEY_ESCAPE && v->kind == AMUI_SET) {
            amui_later(AMUIM_Settings, -DV_INFO_TOP_BACK);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == RAWKEY_ESCAPE && v->kind == AMUI_STATS) {
            amui_later(AMUIM_Stats, 0);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == RAWKEY_ESCAPE && v->kind == AMUI_FORM_FOOT) {
            amui_later(AMUIM_Form, DV_SEND_CANCEL);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == RAWKEY_ESCAPE && v->kind == AMUI_SEND_TOP) {
            amui_later(AMUIM_Box, DV_SEND_CANCEL);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == RAWKEY_ESCAPE &&
            (v->kind == AMUI_CHAT || v->kind == AMUI_INFO) &&
            (rec_on() || amui.state->pick_mode || amui.menu_open ||
             amui.history.sel_id != 0UL || amui.bar_on || amui.emoji_on ||
             amui.forward_id != 0UL || amui.find || amui.adding != 0UL ||
             amui.side_on || amui.state->in_filter ||
             (amui.state->channel & TG_GUI_CHANNEL_COMMENTS) != 0 ||
             amui.state->in_search)) {
            amui_later(AMUIM_Cancel, 0);
            return MUI_EventHandlerRC_Eat;
        }
        if (inside && step != 0 && v->kind == AMUI_LIST &&
            dv_list_row_at(amui.state, y + v->scroll) == DV_LIST_STORIES &&
            dv_strip_move(amui_strip_now(), w,
                          step < 0 ? -DV_STRIP_CELL : DV_STRIP_CELL)) {
            amui_strip_now()->over =
                dv_strip_at(amui_strip_now(), w, x, y + v->scroll);
            amui_redraw(obj);
            return MUI_EventHandlerRC_Eat;
        }
        if (!inside || step == 0 || !amui_scrolls(v)) {
            return 0;
        }
        amui_scroll_to(obj, v,
                       v->scroll + (amui_from_top(v) ? step : -step));
        return MUI_EventHandlerRC_Eat;
    }
    if (msg->Class == IDCMP_MOUSEBUTTONS) {
        if (rec_on() && inside && obj == amui.input) {
            int at = dv_record_at(w, x, amui_record_may_once());

            if (msg->Code == SELECTDOWN && at != 0) {
                amui_later(AMUIM_Record, at == DV_RECORD_PAUSE  ? -1
                                         : at == DV_RECORD_ONCE ? -2
                                                                : 0);
            }
            return MUI_EventHandlerRC_Eat;
        }
        if (amui.menu_open && inside && v->kind == AMUI_CHAT &&
            (msg->Code == SELECTDOWN || msg->Code == MENUDOWN)) {
            amui_later(AMUIM_Cancel, 0); /* a press beside the menu */
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == SELECTDOWN && inside) {
            amui.press_shift =
                (msg->Qualifier &
                 (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0;
            if (v->kind == AMUI_CHAT) {
                amui.press_twice = DoubleClick(v->click_s, v->click_m,
                                               msg->Seconds, msg->Micros);
                v->click_s = msg->Seconds;
                v->click_m = msg->Micros;
            }
            amui_press(obj, v, x, y, w, h);
            if (v->kind == AMUI_COMPOSE && v->drag != AMUI_DRAG_BAR) {
                if (amui.tray.finding) { /* the keys are its own again */
                    amui.tray.finding = 0;
                    amui_redraw(amui.chat);
                }
                amui_press_text(obj, v, msg, x, y);
            }
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside &&
            ((v->icon == DV_ICON_SEND && obj == amui.go) ||
             (v->kind == AMUI_SEND_BUTTONS &&
              amui_send_button(&amui.send, w, x, y) == DV_SEND_GO))) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_How, 0);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_COMPOSE) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_Edit, AMUI_EDIT_MENU);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_LIST &&
            amui.page == AMUI_PAGE_CHATS) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_Row, dv_list_row_at(amui.state, y + v->scroll));
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_BESIDE &&
            amui_beside != 0) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_BesideMenu,
                       dv_beside_at(amui_beside, y + v->scroll));
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_BAR &&
            v->icon == AMUI_ICON_TAGS && !amui.hashes &&
            amui_tag_at(w, x, y) >= 0) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_TagMenu, amui_tag_at(w, x, y));
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_BAR &&
            v->icon == DV_ICON_PIN && obj == amui.pin) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_PinMenu, 0);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_BAR &&
            v->icon == DV_ICON_REPLY && obj == amui.bar &&
            amui.bar_what != AMUI_BAR_CARRY) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_Edit, AMUI_EDIT_ANSWERS);
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_RAIL &&
            (dv_folders_at(&amui.folders, y) >= 0 ||
             dv_folders_at(&amui.folders, y) == DV_RAIL_ARCHIVE)) {
            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_Rail, dv_folders_at(&amui.folders, y));
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_SET &&
            packs_is_page(amui.set.page)) {
            int row = dv_info_at(&amui.set.info, w, x, y + v->scroll);

            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_PackMenu, dv_info_id(&amui.set.info, row));
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_SET &&
            amui.set.page == SAVES_PAGE) {
            int row = dv_info_at(&amui.set.info, w, x, y + v->scroll);

            amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
            amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
            amui_later(AMUIM_SavedMenu, dv_info_id(&amui.set.info, row));
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_SET &&
            proxies_is_page(amui.set.page)) {
            int id = dv_info_id(&amui.set.info,
                                dv_info_at(&amui.set.info, w, x,
                                           y + v->scroll));

            if (id > 0 && id <= tg_proxy_count()) {
                amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
                amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
                amui_later(AMUIM_ProxyMenu, id - 1);
            }
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_INFO) {
            const dv_info *info = &amui.about.info;
            int id = dv_info_id(info, dv_info_seen_at(info, w - 1, x - 1, y,
                                                      v->scroll));

            if (id >= COLUMN_DO_PERSON && id < COLUMN_DO_HIT) {
                amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
                amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
                amui_later(AMUIM_Person, id - COLUMN_DO_PERSON);
            } else if (id >= COLUMN_DO_HIT &&
                       amui.about.view != COLUMN_GIFTS &&
                       amui.about.view != COLUMN_MUSIC &&
                       amui.about.view != COLUMN_STORIES) {
                amui.popup_x = msg->MouseX + _window(obj)->LeftEdge;
                amui.popup_y = msg->MouseY + _window(obj)->TopEdge;
                amui_later(AMUIM_Hit, id - COLUMN_DO_HIT);
            }
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == MENUDOWN && inside && v->kind == AMUI_CHAT &&
            amui.page == AMUI_PAGE_CHATS) {
            int mi = dv_chat_hit(&amui.history, w, h, v->scroll, x, y);
            int jump = dv_jump_at(amui_jump_buttons(v, h), w, h, x, y);

            if (jump >= DV_JUMP_NAMED && !amui.emoji_on) {
                amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
                amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
                amui_later(AMUIM_Bottom, -jump);
            } else if (mi >= 0) {
                amui.popup_x = _window(obj)->LeftEdge + msg->MouseX;
                amui.popup_y = _window(obj)->TopEdge + msg->MouseY;
                if (amui_tag_on(v, w, h, x, y)) {
                    amui_later(AMUIM_TagMenu, -1);
                } else {
                    amui_later(AMUIM_Context, mi);
                }
            }
            return MUI_EventHandlerRC_Eat;
        }
        if (msg->Code == SELECTUP) {
            if (v->down && inside && v->icon == DV_ICON_SEND) {
                amui_later(AMUIM_Send, 0);
            } else if (v->down && inside && v->icon == DV_ICON_MIC) {
                amui_later(AMUIM_Record, 1);
            } else if (v->down && inside && v->icon == DV_ICON_MENU) {
                amui_later(AMUIM_Menu, 0);
            } else if (v->down && inside && v->icon == DV_ICON_SHIELD) {
                amui_later(AMUIM_Proxy, 0);
            } else if (v->down && inside && v->icon == DV_ICON_CLIP) {
                v->over = 0; /* the mouse goes to another window */
                amui_redraw(obj);
                amui.popup_x = _window(obj)->LeftEdge + _mleft(obj);
                amui.popup_y = _window(obj)->TopEdge + _mtop(obj);
                amui_later(AMUIM_Attach, 0);
            } else if (v->down && inside && v->icon == DV_ICON_SMILE) {
                amui_later(AMUIM_Emoji, -1);
            } else if (v->down && inside && v->kind == AMUI_CHAT) {
                int mi = dv_chat_media_at(&amui.history, h, v->scroll, x, y);
                static dv_spot at;

                if (amui.press_id == 0UL || v->drag == AMUI_DRAG_WORDS) {
                    if (amui_spot_at(v, w, h, x, y, &at) &&
                        dv_spot_same(&at, &amui.press_spot)) {
                        amui_later(AMUIM_Link, 0);
                    }
                } else if (mi >= 0 && amui.state->messages[mi].photo_hidden &&
                           amui.state->messages[mi].ttl == 0UL &&
                           !amui.state->messages[mi].spoiler_open) {
                    amui.state->messages[mi].spoiler_open = 1;
                    amui_redraw(obj);
                } else if (mi >= 0 &&
                           amui.state->messages[mi].id == amui.press_id &&
                           dv_chat_say_at(&amui.history, amui.state, h,
                                          v->scroll, x, y) == mi) {
                    amui_later(AMUIM_Say, (LONG)amui.press_id);
                } else if (mi >= 0 &&
                           amui.state->messages[mi].id == amui.press_id) {
                    amui_later(AMUIM_File, 0);
                }
            }
            v->down = 0;
            if (v->drag == AMUI_DRAG_HEAR) {
                amui_line_to(x);
                amui_later(AMUIM_Seek, amui.history.files.voice_at);
            }
            if (v->drag == AMUI_DRAG_FOLDER) {
                amui_later(amui.pin_moved ? AMUIM_Rails : AMUIM_Folder,
                           amui.pin_from);
            }
            if (v->drag == AMUI_DRAG_PIN || v->drag == AMUI_DRAG_CHAT) {
                int row = amui_carry_at();

                if (amui.folders.carry) {
                    if (amui.folders.drop != -1) {
                        amui_later(AMUIM_Put, amui.folders.drop);
                    }
                    amui_carry_end(obj);
                } else if (!amui.pin_moved && row >= 0) {
                    amui_later(AMUIM_Open, row);
                } else if (v->drag == AMUI_DRAG_PIN) {
                    amui_later(AMUIM_Pins, amui.pin_from);
                }
            }
            if (v->drag) {
                v->drag = 0;
                amui_redraw(obj);
            }
        }
        return 0;
    }
    if (msg->Class != IDCMP_MOUSEMOVE) {
        return 0;
    }
    if (v->drag == AMUI_DRAG_TEXT) {
        unsigned long at = amui_text_at(obj, v, x, y);

        if (at != (unsigned long)amui.state->input_caret) {
            compose_move(amui.state, at, 1);
            amui_composed();
        }
        return 0;
    }
    if (v->drag == AMUI_DRAG_HEAR) {
        amui_line_to(x);
        return 0;
    }
    if (v->drag == AMUI_DRAG_BAR) {
        amui_drag(obj, v, y, h);
        return 0;
    }
    if (v->drag == AMUI_DRAG_FOLDER) {
        int to = dv_folders_at(&amui.folders, y);

        if (!amui.busy && to >= 0 && to != amui.pin_at &&
            (amui.pin_moved || y > amui.press_y + 8 ||
             y < amui.press_y - 8)) {
            amui_rail_shift(v, to);
        }
        return 0;
    }
    if (v->drag == AMUI_DRAG_CHAT &&
        (amui.pin_moved || x > amui.press_x + 8 || x < amui.press_x - 8 ||
         y > amui.press_y + 8 || y < amui.press_y - 8)) {
        amui_carry(obj, v, msg->MouseX, msg->MouseY);
    }
    if (v->drag == AMUI_DRAG_CHAT) {
        return 0;
    }
    if (v->drag == AMUI_DRAG_PIN) {
        int to = dv_list_row_at(amui.state, y + v->scroll);

        amui_carry(obj, v, msg->MouseX, msg->MouseY);
        if (!amui.folders.carry && !amui.busy && to >= 0 && to != amui.pin_at &&
            (amui.pin_moved || y > amui.press_y + 8 ||
             y < amui.press_y - 8)) {
            amui_pin_shift(v, to);
        }
        return 0;
    }
    if (v->drag == AMUI_DRAG_WORDS) {
        amui_words_drag(obj, v, x, y, w, h);
        return 0;
    }
    if (v->drag == AMUI_DRAG_PICK) {
        int to = dv_chat_row(&amui.history, amui.state, h, v->scroll, y);

        if (to >= 0 && to != amui.pick_to && !amui.busy &&
            amui.pick_from < amui.history.count &&
            (amui.pick_to >= 0 || y > amui.press_y + 8 ||
             y < amui.press_y - 8)) {
            amui.pick_to = to;
            amui_pick_sweep(amui.pick_from, to);
        }
        return 0;
    }
    if (v->kind == AMUI_STATS) {
        if (!amui.article.on && amui_stats_at(inside ? x : -1, y + v->scroll, 0)) {
            amui_redraw(obj);
        }
        return 0;
    }
    over = v->kind == AMUI_LIST
               ? (inside ? dv_list_row_at(amui.state, y + v->scroll) : -1)
           : v->kind == AMUI_RAIL
               ? (inside ? dv_folders_at(&amui.folders, y) : -1)
           : v->kind == AMUI_MENU
               ? (inside ? dv_menu_at(&amui.items, y + v->scroll) : -1)
           : v->kind == AMUI_POPUP
               ? (inside ? dv_popup_at(&amui.actions, x, y) : -1)
           : v->kind == AMUI_VIEW && cine_film() != 0
               ? dv_cine_at(&amui.cine, w, h, x, y)
           : v->kind == AMUI_VIEW
               ? dv_view_at(&amui.photo.look, w, h, x, y)
           : v->kind == AMUI_TALE
               ? dv_story_at(&amui.tale.look, w, h, x, y)
           : v->kind == AMUI_SET
               ? (inside ? dv_info_at(&amui.set.info, w, x, y + v->scroll)
                         : -1)
           : v->kind == AMUI_SET_TOP
               ? (inside ? dv_info_top_at(amui.set.page != 0, w, x) : 0)
           : v->kind == AMUI_STATS_TOP
               ? (inside ? dv_info_top_at(1, w, x) : 0)
           : v->kind == AMUI_INFO
               ? (inside ? dv_info_seen_at(&amui.about.info, w - 1, x - 1,
                                           y, v->scroll)
                         : -1)
           : v->kind == AMUI_INFO_TOP
               ? (inside ? dv_info_top_at(amui_info_with(), w - 1, x - 1) : 0)
           : v->kind == AMUI_HEADER
               ? (inside ? dv_header_at(amui.state, w, x) : 0)
           : v->kind == AMUI_CHAT
               ? (inside ? dv_jump_at(amui_jump_buttons(v, h), w, h, x, y) : 0)
           : v->kind == AMUI_SEND_BUTTONS
               ? (inside ? amui_send_button(&amui.send, w, x, y) : 0)
           : v->kind == AMUI_SET_FOOT
               ? (inside ? amui_send_button(&amui.set_ends, w, x, y) : 0)
           : v->kind == AMUI_FORM_FOOT
               ? (inside ? amui_form_at(w, x, y) : 0)
           : v->kind == AMUI_BAR && v->icon == DV_ICON_PLAY
               ? (inside ? dv_hear_at(amui_hear_is(), w, x) : 0)
           : v->kind == AMUI_BAR && v->icon == AMUI_ICON_TAGS
               ? (inside ? 1 + amui_tag_at(w, x, y) : 0)
           : v->kind == AMUI_BAR && v->icon == DV_ICON_PERSON
               ? (inside ? amui_asks_at(w, x, y) : 0)
           : v->kind == AMUI_BAR && v->icon == DV_ICON_TRANSLATE
               ? (inside ? 1 + (x >= w - DV_BAR_CROSS_W) : 0)
           : v->kind == AMUI_BAR && v->icon == DV_ICON_REPLY &&
                     inside && dv_swap_at(x)
               ? 2
           : v->kind == AMUI_BAR ? inside && (v->icon == DV_ICON_PIN ||
                                              v->icon == DV_ICON_SHIELD ||
                                              x >= w - DV_BAR_CROSS_W)
           : amui_is_login(v)       ? amui_login_at(v, w, h, x, y)
           : v->kind == AMUI_COMPOSE
               ? (rec_on() && inside
                      ? dv_record_at(w, x, amui_record_may_once())
                      : 0)
           : v->kind == AMUI_FORUM_TOP
               ? (inside ? dv_forum_at(w, x) : 0)
           : v->kind == AMUI_BUTTON || v->kind == AMUI_WIDE ||
                     v->kind == AMUI_BOT || v->kind == AMUI_BESIDE_TOP
               ? inside
               : v->over;
    if (v->kind == AMUI_LIST) { /* which of those with stories */
        int who = over == DV_LIST_STORIES
                      ? dv_strip_at(amui_strip_now(), w, x, y + v->scroll)
                      : -1;

        if (who != amui_strip_now()->over) {
            amui_strip_now()->over = who;
            v->over = over;
            amui_redraw(obj);
        }
    }
    if (v->kind == AMUI_CHAT) {
        static dv_spot at;

        if (inside && !over && !amui.emoji_on) {
            (void)amui_spot_at(v, w, h, x, y, &at);
        } else {
            memset(&at, 0, sizeof(at));
        }
        amui_hand(_window(obj),
                  at.kind != DV_SPOT_NONE ||
                      (inside && !over && !amui.emoji_on &&
                       dv_chat_media_at(&amui.history, h, v->scroll, x, y) >=
                           0));
        if (!dv_spot_same(&at, &amui.history.hot)) {
            int lines = at.kind == DV_SPOT_LINK || at.kind == DV_SPOT_KEY ||
                        at.kind == DV_SPOT_COMMENTS ||
                        amui.history.hot.kind == DV_SPOT_COMMENTS ||
                        amui.history.hot.kind == DV_SPOT_LINK ||
                        amui.history.hot.kind == DV_SPOT_KEY;

            amui.history.hot = at;
            if (lines) { /* one under it, or none any more */
                amui_redraw(obj);
            }
        }
    }
    if (over != v->over) {
        v->over = over;
        amui_redraw(obj);
    }
    return 0;
}

/* ---- The class's entry point ---- */

/* A field has as many lines as its text, within reason: laid out again when
   that changes. */
static void amui_field_lines(amui_text_field *f)
{
    Object *strip = 0;
    int lines = f->cut.count > AMUI_LINES ? AMUI_LINES : f->cut.count;

    if (f->obj == 0 || lines < 1 || lines == f->lines) {
        return;
    }
    f->lines = lines;
    GetAttr(MUIA_Parent, f->obj, (ULONG *)&strip);
    if (f->obj == amui.input && strip != 0) {
        GetAttr(MUIA_Parent, strip, (ULONG *)&strip); /* the column */
    }
    if (strip != 0 && DoMethod(strip, MUIM_Group_InitChange)) {
        DoMethod(strip, MUIM_Group_ExitChange);
    }
}

static void amui_lines(void)
{
    amui_field_lines(&amui.text);
    amui_field_lines(&amui.caption);
}

static ULONG amui_new(struct IClass *cl, Object *obj, struct opSet *msg)
{
    amui_view *v;

    obj = (Object *)DoSuperMethodA(cl, obj, (Msg)msg);
    if (obj == 0) {
        return 0;
    }
    v = (amui_view *)INST_DATA(cl, obj);
    v->kind = (int)GetTagData(AMUIA_Kind, 0, msg->ops_AttrList);
    v->icon = (int)GetTagData(AMUIA_Icon, 0, msg->ops_AttrList);
    v->over = v->kind == AMUI_LIST || v->kind == AMUI_RAIL ||
                      v->kind == AMUI_MENU || v->kind == AMUI_POPUP ||
                      v->kind == AMUI_INFO || v->kind == AMUI_SET
                  ? -1
                  : 0;
    return (ULONG)obj;
}

static ULONG amui_min_max(struct IClass *cl, Object *obj,
                          struct MUIP_AskMinMax *msg)
{
    /* the least, the best and the most for each kind; 0 = no limit */
    static const short sizes[31][6] = {
        {DV_LIST_MIN_W, DV_LIST_W, 0, 3 * DV_ROW_H, 9 * DV_ROW_H, 0},
        {DV_CHAT_MIN_W - 100, 500, 0, DV_TOP_H, DV_TOP_H, DV_TOP_H},
        {DV_CHAT_MIN_W - 100, 500, 0, 160, 500, 0},
        {44, 44, 44, DV_COMPOSE_H, DV_COMPOSE_H, 0},
        {17, 17, 17, 35, 35, 35},
        {17, 17, 17, 35, 35, 35},
        {DV_RAIL_W, DV_RAIL_W, DV_RAIL_W, 3 * DV_ROW_H, 9 * DV_ROW_H, 0},
        {DV_LOGIN_W + 40, 500, 0, 340, 500, 0},
        {DV_LOGIN_W + 40, 500, 0, 120, 240, 0},
        {DV_LOGIN_W + 40, 500, 0, 150, 240, 0},
        {DV_LIST_MIN_W, DV_LIST_W, 0, 3 * DV_ROW_H, 9 * DV_ROW_H, 0},
        {DV_LIST_MIN_W, DV_LIST_W, 0, DV_BAR_H, DV_BAR_H, DV_BAR_H},
        {0, 0, 0, 0, 0, 0},
        {DV_INFO_MIN_W, DV_INFO_W, DV_INFO_MAX_W, 160, 500, 0},
        {DV_INFO_MIN_W, DV_INFO_W, DV_INFO_MAX_W, DV_TOP_H, DV_TOP_H,
         DV_TOP_H},
        {150, 380, 0, 0, 0, 0},
        {DV_SEND_W, DV_SEND_W, DV_SEND_W, 0, 0, 0},
        {DV_SEND_W, DV_SEND_W, DV_SEND_W, DV_SEND_BUTTONS_H,
         DV_SEND_BUTTONS_H, DV_SEND_BUTTONS_H},
        {0, 0, 0, 0, 0, 0},
        {DV_CHAT_MIN_W - 100, 500, 0, DV_COMPOSE_H, DV_COMPOSE_H,
         DV_COMPOSE_H},
        {DV_NOTICE_W, DV_NOTICE_W, DV_NOTICE_W, DV_NOTICE_H, DV_NOTICE_H,
         DV_NOTICE_H},
        {DV_INFO_MAX_W, DV_INFO_MAX_W, DV_INFO_MAX_W, DV_TOP_H, DV_TOP_H,
         DV_TOP_H},
        {DV_INFO_MAX_W, DV_INFO_MAX_W, DV_INFO_MAX_W, 200, 420, 0},
        {DV_CAL_W, DV_CAL_W, DV_CAL_W, 0, 0, 0},
        {DV_SEND_W, DV_SEND_W, DV_SEND_W, 0, 0, 0},
        {DV_SEND_W, DV_SEND_W, DV_SEND_W, 0, 0, 0},
        {DV_FORM_RING_W, DV_FORM_RING_W, DV_FORM_RING_W, 0, 0, 0},
        {0, 0, 0, 1, 1, 1},
        {DV_INFO_MAX_W, DV_INFO_MAX_W, DV_INFO_MAX_W, DV_SEND_BUTTONS_H,
         DV_SEND_BUTTONS_H, DV_SEND_BUTTONS_H},
        {DV_CROP_W, DV_CROP_W, DV_CROP_W, 0, 0, 0},
        {0, 0, 0, DV_COMPOSE_H, DV_COMPOSE_H, 0}};
    int kind = ((amui_view *)INST_DATA(cl, obj))->kind;
    const short *s = sizes[kind == AMUI_STATS_TOP ? AMUI_HEADER
                           : kind == AMUI_STATS   ? AMUI_CHAT
                           : kind > AMUI_BOT      ? 0
                                                  : kind];
    struct MUI_MinMax *m;

    DoSuperMethodA(cl, obj, (Msg)msg);
    m = msg->MinMaxInfo; /* 0 until Area has been asked */
    if (kind == AMUI_BESIDE || kind == AMUI_BESIDE_TOP ||
        kind == AMUI_FORUM_TOP) {
        int w = kind == AMUI_FORUM_TOP ? 0 : DV_BESIDE_W;
        int h = kind == AMUI_BESIDE ? 0 : DV_TOP_H;

        m->MinWidth += w;
        m->DefWidth += w;
        m->MaxWidth += w != 0 ? w : MUI_MAXMAX;
        m->MinHeight += h;
        m->DefHeight += h;
        m->MaxHeight += h != 0 ? h : MUI_MAXMAX;
        return 0;
    }
    if (kind == AMUI_VIEW || kind == AMUI_TALE) {
        m->MinWidth += amui.view_w;
        m->DefWidth += amui.view_w;
        m->MaxWidth += amui.view_w;
        m->MinHeight += amui.view_h;
        m->DefHeight += amui.view_h;
        m->MaxHeight += amui.view_h;
        return 0;
    }
    if (kind == AMUI_ASK) {
        amui_paint paint;
        dv_canvas c;
        int h;

        amui_canvas(&c, &paint, 0);
        h = dv_ask_h(&c, &amui.ask);
        m->MinWidth += amui.ask.w;
        m->DefWidth += amui.ask.w;
        m->MaxWidth += amui.ask.w;
        m->MinHeight += h;
        m->DefHeight += h;
        m->MaxHeight += h;
        return 0;
    }
    if (kind == AMUI_POPUP) {
        m->MinWidth += amui.actions.w;
        m->DefWidth += amui.actions.w;
        m->MaxWidth += amui.actions.w;
        m->MinHeight += amui.actions.h;
        m->DefHeight += amui.actions.h;
        m->MaxHeight += amui.actions.h;
        return 0;
    }
    if (kind == AMUI_BOT) {
        amui_paint paint;
        dv_canvas c;
        int w;

        amui_canvas(&c, &paint, 0);
        w = amui.bot_does == AMUI_BOT_SENDER
                ? DV_SENDER_W
                : dv_bot_button_w(&c, amui.bot_text);
        m->MinWidth += w;
        m->DefWidth += w;
        m->MaxWidth += w;
        m->MinHeight += s[3];
        m->DefHeight += s[4];
        m->MaxHeight += MUI_MAXMAX;
        return 0;
    }
    if (kind == AMUI_COMPOSE || kind == AMUI_SEND_TOP) {
        /* a new object is asked before amui.caption.obj knows it */
        int h = kind == AMUI_SEND_TOP ? dv_send_top_h(&amui.send)
                : obj == amui.input   ? amui_compose_h(amui.text.lines)
                                      : amui_compose_h(amui.caption.lines) + 4;

        m->MinWidth += s[0];
        m->DefWidth += s[1];
        m->MaxWidth += s[2] != 0 ? s[2] : MUI_MAXMAX;
        m->MinHeight += h;
        m->DefHeight += h;
        m->MaxHeight += h;
        return 0;
    }
    /* the pictures beside the topics take their room from the list's */
    m->MinWidth += s[0] - (amui.beside_on && s[0] == DV_LIST_MIN_W
                               ? DV_BESIDE_W
                               : 0);
    m->DefWidth += s[1];
    m->MaxWidth += s[2] != 0 ? s[2] : MUI_MAXMAX;
    if (kind == AMUI_FORM_TOP || kind == AMUI_FORM_FOOT) {
        int h = dv_form_foot_h(&amui.form.look);

        if (kind == AMUI_FORM_TOP) {
            amui_paint paint;
            dv_canvas c;

            amui_canvas(&c, &paint, 0);
            h = dv_form_top_h(&c, &amui.form.look, DV_SEND_W);
        }
        m->MinHeight += h;
        m->DefHeight += h;
        m->MaxHeight += h;
        return 0;
    }
    if (kind == AMUI_CROP) {
        m->MinHeight += dv_crop_h(&amui.square);
        m->DefHeight += dv_crop_h(&amui.square);
        m->MaxHeight += dv_crop_h(&amui.square);
        return 0;
    }
    if (kind == AMUI_DATES) {
        m->MinHeight += dv_calendar_h(&amui.cal);
        m->DefHeight += dv_calendar_h(&amui.cal);
        m->MaxHeight += dv_calendar_h(&amui.cal);
        return 0;
    }
    if (kind == AMUI_BAR &&
        ((amui_view *)INST_DATA(cl, obj))->icon == AMUI_ICON_TAGS) {
        m->MinHeight += amui.tags_h;
        m->DefHeight += amui.tags_h;
        m->MaxHeight += amui.tags_h;
        return 0;
    }
    if (kind == AMUI_BAR &&
        ((amui_view *)INST_DATA(cl, obj))->icon == DV_ICON_PERSON) {
        m->MinHeight += amui.asks_h;
        m->DefHeight += amui.asks_h;
        m->MaxHeight += amui.asks_h;
        return 0;
    }
    if (kind == AMUI_BAR &&
        (((amui_view *)INST_DATA(cl, obj))->icon == DV_ICON_PLAY ||
         ((amui_view *)INST_DATA(cl, obj))->icon == DV_ICON_SHIELD ||
         ((amui_view *)INST_DATA(cl, obj))->icon == DV_ICON_TRANSLATE)) {
        m->MinHeight += DV_HEAR_H;
        m->DefHeight += DV_HEAR_H;
        m->MaxHeight += DV_HEAR_H;
        return 0;
    }
    m->MinHeight += s[3];
    m->DefHeight += s[4];
    m->MaxHeight += s[5] != 0 ? s[5] : MUI_MAXMAX;
    return 0;
}

static int amui_listens(const amui_view *v)
{
    return v->kind != AMUI_CAP_LEFT && v->kind != AMUI_CAP_RIGHT;
}

/* MUI's font, held by us as well: MUI lets go of it while the program is an
   icon, and what goes on then still measures its words. */
static void amui_font_keep(struct TextFont *font)
{
    struct TextFont *old = amui.held;
    struct TextAttr attr;

    if (font == amui.lent && amui.font != 0) {
        return;
    }
    attr.ta_Name = (STRPTR)font->tf_Message.mn_Node.ln_Name;
    attr.ta_YSize = font->tf_YSize;
    attr.ta_Style = font->tf_Style;
    attr.ta_Flags = font->tf_Flags;
    amui.lent = font;
    amui.held = OpenFont(&attr);
    amui.font = amui.held != 0 && amui.held->tf_YSize == font->tf_YSize
                    ? amui.held
                    : font;
    if (old != 0) {
        CloseFont(old);
    }
}

static ULONG amui_setup(struct IClass *cl, Object *obj, Msg msg)
{
    amui_view *v = (amui_view *)INST_DATA(cl, obj);

    if (!DoSuperMethodA(cl, obj, msg)) {
        return FALSE;
    }
    amui_font_keep(_font(obj));
    if (amui.mono == 0) {
        struct TextAttr attr;

        memset(&attr, 0, sizeof(attr));
        attr.ta_Name = (STRPTR)"DejaVu Sans Mono.font";
        attr.ta_YSize = amui.font->tf_YSize;
        if (DiskfontBase != 0) {
            amui.mono = OpenDiskFont(&attr);
        }
        if (amui.mono == 0) { /* the system's own, always there */
            attr.ta_Name = (STRPTR)"topaz.font";
            attr.ta_YSize = 8;
            amui.mono = OpenFont(&attr);
        }
    }
    if (amui.large == 0 && DiskfontBase != 0) {
        struct TextAttr attr;

        memset(&attr, 0, sizeof(attr));
        attr.ta_Name = (STRPTR)amui.font->tf_Message.mn_Node.ln_Name;
        attr.ta_YSize = (UWORD)(amui.font->tf_YSize * 7 / 5);
        amui.large = OpenDiskFont(&attr);
    }
    v->events.ehn_Object = obj;
    v->events.ehn_Class = cl;
    v->events.ehn_Priority = 1; /* before the text field takes the wheel */
    v->events.ehn_Events = IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE |
                           IDCMP_RAWKEY;
    if (amui_listens(v)) {
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (ULONG)&v->events);
    }
    return TRUE;
}

static ULONG amui_cleanup(struct IClass *cl, Object *obj, Msg msg)
{
    amui_view *v = (amui_view *)INST_DATA(cl, obj);

    if (amui.tip_obj == obj) {
        amui_tip_end();
        amui.tip_obj = 0;
    }
    if (amui_listens(v)) {
        DoMethod(_win(obj), MUIM_Window_RemEventHandler, (ULONG)&v->events);
    }
    return DoSuperMethodA(cl, obj, msg);
}

/* ---- The menu bar ---- */


static struct NewMenu amui_strip[AMUI_BAR_ITEMS];
static char amui_strip_text[AMUI_BAR_ITEMS][64];
static int amui_strip_count;

/* `text` 0 = a line; `key` 0 = no shortcut. */
static void amui_strip_add(int type, const char *text, const char *key,
                           int id)
{
    int k = amui_strip_count;

    if (k >= AMUI_BAR_ITEMS - 1) { /* the last one ends the table */
        return;
    }
    amui_strip_count = k + 1;
    amui_strip[k].nm_Type = (UBYTE)type;
    amui_strip[k].nm_Label = (STRPTR)NM_BARLABEL;
    if (text != 0) {
        tg_gui_window_copy(amui_strip_text[k], sizeof(amui_strip_text[k]),
                           text);
        amui_strip[k].nm_Label = (STRPTR)amui_strip_text[k];
    }
    amui_strip[k].nm_CommKey = (STRPTR)key;
    amui_strip[k].nm_UserData = (APTR)(ULONG)id;
}

static Object *amui_strip_new(void)
{
    memset(amui_strip, 0, sizeof(amui_strip)); /* 0 = NM_END */
    amui_strip_count = 0;
    amui_strip_add(NM_TITLE, TG_APP_TITLE, 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_ICONIFY), "I", AMUI_BAR_ICONIFY);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_SETTINGS), "T",
                   AMUI_BAR_SETTINGS);
    amui_strip_add(NM_ITEM, "MUI...", 0, AMUI_BAR_MUI);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_HELP), "H", AMUI_BAR_HELP);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_SUPPORT), 0, AMUI_BAR_SUPPORT);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_ABOUT), 0, AMUI_BAR_ABOUT);
    amui_strip_add(NM_ITEM, 0, 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_PROFILE), 0, AMUI_BAR_PROFILE);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_DEVICES), 0, AMUI_BAR_DEVICES);
    amui_strip_add(NM_ITEM, TG_STR(MSG_W_MENU_PRIVACY), 0, AMUI_BAR_PRIVACY);
    amui_strip_add(NM_ITEM, 0, 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_LOGOUT), 0, AMUI_BAR_LOGOUT);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_QUIT), "Q", AMUI_BAR_QUIT);
    amui_strip_add(NM_TITLE, TG_STR(MSG_MENU_EDIT), 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_M_UNDO), "Z",
                   AMUI_BAR_EDIT + AMUI_EDIT_UNDO);
    amui_strip_add(NM_ITEM, TG_STR(MSG_M_REDO), "Y",
                   AMUI_BAR_EDIT + AMUI_EDIT_REDO);
    amui_strip_add(NM_ITEM, 0, 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_CUT), "X",
                   AMUI_BAR_EDIT + AMUI_EDIT_CUT);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_COPY), "C",
                   AMUI_BAR_EDIT + AMUI_EDIT_COPY);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_PASTE), "V",
                   AMUI_BAR_EDIT + AMUI_EDIT_PASTE);
    amui_strip_add(NM_ITEM, TG_STR(MSG_M_SELECT_ALL), "A",
                   AMUI_BAR_EDIT + AMUI_EDIT_ALL);
    amui_strip_add(NM_ITEM, 0, 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_FINDCHAT), "F", AMUI_BAR_FIND);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_FINDALL), "G",
                   AMUI_BAR_FIND_ALL);
    amui_strip_add(NM_ITEM, TG_STR(MSG_W_MENU_PINNED_LIST), 0,
                   AMUI_BAR_PINNED);
    amui_strip_add(NM_TITLE, TG_STR(MSG_MENU_CHATS), 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_S_SAVED_MESSAGES), "0",
                   AMUI_BAR_SAVED);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_CONTACTS), 0, AMUI_BAR_CONTACTS);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_ARCHIVE), 0, AMUI_BAR_ARCHIVE);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_FOLDER_NEXT), ".",
                   AMUI_BAR_NEXT);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_FOLDER_PREV), ",",
                   AMUI_BAR_PREV);
    amui_strip_add(NM_ITEM, 0, 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_NEW_GROUP), 0, AMUI_BAR_GROUP);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_NEW_CHANNEL), 0,
                   AMUI_BAR_CHANNEL);
    amui_strip_add(NM_ITEM, 0, 0, 0);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_SENDFILE), "O", AMUI_BAR_FILE);
    amui_strip_add(NM_ITEM, TG_STR(MSG_MENU_EMOJI), "E", AMUI_BAR_EMOJI);
    return (Object *)MUI_MakeObject(MUIO_MenustripNM, (ULONG)amui_strip, 0);
}

/* An edit of the field the keyboard is in: MUI's own ones know how. */
static void amui_strip_edit(int what)
{
    Object *active = 0;
    ULONG method = what == AMUI_EDIT_CUT     ? MUIM_Textinput_DoCut
                   : what == AMUI_EDIT_COPY  ? MUIM_Textinput_DoCopy
                   : what == AMUI_EDIT_PASTE ? MUIM_Textinput_DoPaste
                   : what == AMUI_EDIT_ALL   ? MUIM_Textinput_DoMarkAll
                                             : 0;

    GetAttr(MUIA_Window_ActiveObject, amui.window, (ULONG *)&active);
    if (active != 0 &&
        (active == amui.search || active == amui.login_field)) {
        if (method != 0) {
            DoMethod(active, method);
        }
    } else if (amui.state->mode == TG_GUI_MODE_CHAT) {
        amui_edit_do(what);
    }
}

/* The folder after or before this one, round and round. */
static void amui_strip_folder(int dir)
{
    int count = tg_gui_session_folder_count();
    int k = tg_gui_session_folder_current();

    if (count > 1) {
        amui_folder((k + dir + count) % count);
    }
}

static void amui_strip_do(int what)
{
    /* These at any time, the login too. */
    if (what == AMUI_BAR_QUIT) {
        DoMethod(amui.app, MUIM_Application_ReturnID,
                 MUIV_Application_ReturnID_Quit);
        return;
    }
    if (what == AMUI_BAR_ICONIFY) {
        SetAttrs(amui.app, MUIA_Application_Iconified, TRUE, TAG_DONE);
        return;
    }
    if (what == AMUI_BAR_MUI) {
        DoMethod(amui.app, MUIM_Application_OpenConfigWindow, 0, 0);
        return;
    }
    if (what == AMUI_BAR_HELP) {
        amui_help();
        return;
    }
    if (what == AMUI_BAR_SUPPORT) {
        amui_support();
        return;
    }
    if (what == AMUI_BAR_ABOUT) {
        amui_about();
        return;
    }
    if (what > AMUI_BAR_EDIT) {
        amui_strip_edit(what - AMUI_BAR_EDIT);
        return;
    }
    if (amui.busy || amui.state->mode != TG_GUI_MODE_CHAT) {
        return;
    }
    switch (what) {
    case AMUI_BAR_SETTINGS:
        amui_settings(0);
        break;
    case AMUI_BAR_PROFILE:
        amui_menu_profile();
        amui_form_open(AMUI_FORM_PROFILE);
        break;
    case AMUI_BAR_DEVICES:
    case AMUI_BAR_PRIVACY:
        amui_settings(0);
        amui_settings(what == AMUI_BAR_DEVICES ? ACCOUNT_DEVICES
                                               : ACCOUNT_PRIVACY);
        break;
    case AMUI_BAR_LOGOUT:
        amui_menu_do(AMUI_DO_LOGOUT);
        break;
    case AMUI_BAR_FIND:
        amui_header(DV_HEADER_SEARCH);
        break;
    case AMUI_BAR_FIND_ALL:
        amui_lists_page(0);
        if (amui.beside_on) { /* the search's strip is not there */
            amui_beside_open(AMUI_BESIDE_FIND);
            break;
        }
        amui_activate(amui.search);
        break;
    case AMUI_BAR_PINNED:
        if (amui.about.peer != 0UL && amui.state->title[0] != '\0') {
            amui_side(1);
            amui_side_view(COLUMN_PINS);
        }
        break;
    case AMUI_BAR_SAVED:
        amui_menu_do(AMUI_DO_SAVED);
        break;
    case AMUI_BAR_CONTACTS:
        amui_menu_do(AMUI_DO_CONTACTS);
        break;
    case AMUI_BAR_ARCHIVE:
        amui_menu_do(tg_gui_session_archive_view() ? AMUI_DO_CHATS
                                                   : AMUI_DO_ARCHIVE);
        break;
    case AMUI_BAR_NEXT:
    case AMUI_BAR_PREV:
        amui_strip_folder(what == AMUI_BAR_NEXT ? 1 : -1);
        break;
    case AMUI_BAR_GROUP:
        amui_menu_do(AMUI_DO_GROUP);
        break;
    case AMUI_BAR_CHANNEL:
        amui_menu_do(AMUI_DO_CHANNEL);
        break;
    case AMUI_BAR_FILE:
        if (amui_can_attach()) {
            amui_clip_do(AMUI_CLIP_FILE);
        }
        break;
    case AMUI_BAR_EMOJI:
        amui_emoji(-1);
        break;
    default:
        break;
    }
}

static ULONG amui_dispatch(void)
{
    struct IClass *cl = (struct IClass *)REG_A0;
    Object *obj = (Object *)REG_A2;
    Msg msg = (Msg)REG_A1;

    if (amui.pumping && msg->MethodID >= AMUIM_Open &&
        msg->MethodID <= AMUIM_LAST &&
        amui_proxy_keep(msg->MethodID, ((struct amui_args *)msg)->value)) {
        return 0;
    }
    switch (msg->MethodID) {
    case OM_NEW:
        return amui_new(cl, obj, (struct opSet *)msg);
    case MUIM_AskMinMax:
        return amui_min_max(cl, obj, (struct MUIP_AskMinMax *)msg);
    case MUIM_Setup:
        return amui_setup(cl, obj, msg);
    case MUIM_Cleanup:
        return amui_cleanup(cl, obj, msg);
    case MUIM_Show:
        ((amui_view *)INST_DATA(cl, obj))->shown = 1;
        return DoSuperMethodA(cl, obj, msg);
    case MUIM_Hide:
        ((amui_view *)INST_DATA(cl, obj))->shown = 0;
        if (amui.tip_obj == obj) {
            amui_tip_end();
        }
        return DoSuperMethodA(cl, obj, msg);
    case MUIM_GoActive:
    case MUIM_GoInactive:
        /* the caret says it, not a frame round the whole view */
        ((amui_view *)INST_DATA(cl, obj))->active =
            msg->MethodID == MUIM_GoActive;
        amui.blink = 0;
        amui_redraw(obj);
        return 0;
    case MUIM_Draw:
        DoSuperMethodA(cl, obj, msg);
        if ((((struct MUIP_Draw *)msg)->flags &
             (MADF_DRAWOBJECT | MADF_DRAWUPDATE)) != 0) {
            amui_view *v = (amui_view *)INST_DATA(cl, obj);

            amui_draw(obj, v);
            if (v->kind == AMUI_COMPOSE && v->active && amui.ours == 0) {
                /* part of the window came back: MUI is about to put its
                   frame of the active object there, and only there */
                amui_later(AMUIM_Fresh, obj == amui.caption.obj);
            }
        }
        return 0;
    case MUIM_HandleEvent:
        return amui_event(obj, (amui_view *)INST_DATA(cl, obj),
                          ((struct MUIP_HandleEvent *)msg)->imsg);
    case AMUIM_Open:
        amui_open_chat((int)((struct amui_args *)msg)->value);
        amui.want_topic = 0UL;
        return 0;
    case AMUIM_Proxy:
        amui_proxy_open((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Checks:
        if (amui.checking && tg_proxy_check_step()) {
            amui_set_show();
        }
        return 0;
    case AMUIM_ProxyMenu:
        amui_proxy_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Crop:
        amui_crop_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Dates:
        amui_dates_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_How:
        amui_how();
        return 0;
    case AMUIM_Found:
        amui_found_more((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Look:
        amui_seek((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Focus:
        amui_focus();
        return 0;
    case AMUIM_Pick:
        amui_pick_turn((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Step:
        amui_step((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Send:
        amui_send();
        return 0;
    case AMUIM_Older:
        amui_older((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Rail:
        amui_rail_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Folder:
        if ((int)((struct amui_args *)msg)->value == DV_RAIL_ARCHIVE) {
            amui_lists_page(0);
            if (!amui.busy && !tg_gui_session_archive_view()) {
                amui_archive(1);
                amui_redraw_all();
            }
        } else if ((int)((struct amui_args *)msg)->value != DV_RAIL_EDIT) {
            amui_folder((int)((struct amui_args *)msg)->value);
        } else if (!amui.busy && tg_gui_session_is_open()) {
            amui_popup_close();
            amui_set_open(FOLDERS_LIST);
        }
        return 0;
    case AMUIM_Menu:
        amui_menu_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Search:
        amui_search_soon((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Login:
        amui_login_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Settings:
        amui_settings((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Notice:
        amui_notice_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_PackMenu:
        amui_pack_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_SavedMenu:
        amui_saved_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Hit:
        amui_hit_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Person:
        amui_person_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Rails:
        amui_rail_drop((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Pins:
        amui_pins_drop();
        return 0;
    case AMUIM_Put:
        amui_put_drop((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Row:
        amui_row_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Context:
        amui_context((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Popup:
        amui_popup((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Cancel:
        amui_cancel((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Lines:
        amui_lines();
        return 0;
    case AMUIM_Show:
        amui_show();
        return 0;
    case AMUIM_Wide:
        amui_wide_do();
        return 0;
    case AMUIM_Bot:
        amui_bot_do();
        return 0;
    case AMUIM_Header:
        amui_header((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Beside:
        amui_beside_open((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_BesideMenu:
        amui_beside_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Forum:
        amui_forum((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Info:
        amui_info((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Stats:
        if (((struct amui_args *)msg)->value != 0) {
            amui_link(amui.article_url);
        } else {
            amui_stats_end();
        }
        return 0;
    case AMUIM_File:
        amui_file_click();
        return 0;
    case AMUIM_Reel:
        amui_films_reel();
        return 0;
    case AMUIM_Hear:
        amui_hear_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Record:
        amui_record((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Say:
        amui_say((unsigned long)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Seek:
        if (amui_heard_id() != amui.line_id) {
            ; /* it ended while its line was held */
        } else if (voice_message() != 0UL) {
            voice_seek((int)((struct amui_args *)msg)->value);
        } else if (tune_message() != 0UL) {
            tune_seek((int)((struct amui_args *)msg)->value);
        } else {
            tg_voice_seek((int)((struct amui_args *)msg)->value);
        }
        amui_heard();
        return 0;
    case AMUIM_Link:
        amui_spot();
        return 0;
    case AMUIM_Tale:
        if (amui.lately) {
            amui_often_open((int)((struct amui_args *)msg)->value);
        } else {
            amui_tale_row((int)((struct amui_args *)msg)->value);
        }
        return 0;
    case AMUIM_Watch:
        amui_tale_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_View:
        amui_view_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Strip:
        amui_strip_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Fresh:
        amui_fresh((int)((ULONG *)msg)[1]);
        return 0;
    case AMUIM_Bottom:
        if ((int)((struct amui_args *)msg)->value < 0) {
            amui_jump_menu(-(int)((struct amui_args *)msg)->value);
        } else if (((struct amui_args *)msg)->value >= DV_JUMP_NAMED) {
            amui_named((int)((struct amui_args *)msg)->value);
        } else {
            amui_bottom();
        }
        return 0;
    case AMUIM_Attach:
        amui_clip_menu();
        return 0;
    case AMUIM_Form:
        amui_form_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Drop:
        amui_drop((const struct AppMessage *)((struct amui_args *)msg)
                      ->value);
        return 0;
    case AMUIM_Box:
        amui_box_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Emoji:
        amui_emoji((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Tag:
        if (amui.hashes) {
            amui_hash_go((int)((struct amui_args *)msg)->value);
        } else if (tags_at((int)((struct amui_args *)msg)->value) != 0) {
            amui_tag_find(tags_at((int)((struct amui_args *)msg)->value));
        }
        return 0;
    case AMUIM_PinMenu:
        amui_pinned_menu();
        return 0;
    case AMUIM_TagMenu:
        if ((int)((struct amui_args *)msg)->value < 0) {
            amui_tag_menu(&amui.tag, amui.tag_id);
        } else if (tags_at((int)((struct amui_args *)msg)->value) != 0) {
            amui_tag_menu(tags_at((int)((struct amui_args *)msg)->value),
                          0UL);
        }
        return 0;
    case AMUIM_Stranger:
        amui_stranger((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Tongue:
        if (!amui.busy) {
            if (((struct amui_args *)msg)->value) {
                tongue_hide(amui.state);
            } else {
                tongue_press(amui.state);
            }
            amui_tongue();
        }
        return 0;
    case AMUIM_Pin:
        if (((struct amui_args *)msg)->value == 0) {
            amui_pin_go();
        } else if (!amui.busy) { /* all of them, in the third column */
            amui_side(1);
            amui_side_view(COLUMN_PINS);
        }
        return 0;
    case AMUIM_People:
        amui_people((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_TrayMenu:
        amui_tray_menu((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Find:
        amui_finds_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Tray:
        amui_tray_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Edit:
        amui_edit_do((int)((struct amui_args *)msg)->value);
        return 0;
    case AMUIM_Beat:
        if (amui.beat_due < 2) {
            ++amui.beat_due;
        } else { /* a requester of MUI's keeps amui_loop() waiting */
            amui.handling = 1;
            amui_beat();
            amui.handling = 0;
        }
        return 0;
    default:
        return DoSuperMethodA(cl, obj, msg);
    }
}

/* MUI calls a class as 68k code would; this says where the PowerPC code is. */
static struct EmulLibEntry amui_gate = {TRAP_LIB, 0,
                                        (void (*)(void))amui_dispatch};

/* ---- A text field that says what it is for while it is empty ---- */

typedef struct amui_hint {
    const char *text;
    int tall; /* room for the hint over what is typed */
} amui_hint;

/* The class writes in black and gives the field in use a ground of its own:
   all of it is painted over, the mark and the caret too, and what the field
   is for while it is empty. */
static void amui_field_paint(dv_canvas *c, Object *obj, const char *typed,
                             const char *hint)
{
    static char dots[TG_GUI_INPUT_MAX];
    unsigned long len = (unsigned long)strlen(typed);
    unsigned long caret = 0UL;
    ULONG from = MUIV_Textinput_NoMark;
    ULONG to = MUIV_Textinput_NoMark;
    ULONG secret = 0;
    Object *active = 0;
    int x = _mleft(obj);
    int top = _mtop(obj) + (_mheight(obj) - amui.font->tf_YSize) / 2;
    int small = c->height[DV_FONT_SMALL];
    int up;
    int at;

    GetAttr(MUIA_Textinput_Secret, obj, &secret);
    GetAttr(MUIA_Textinput_CursorPos, obj, &caret);
    GetAttr(MUIA_Textinput_MarkStart, obj, &from);
    GetAttr(MUIA_Textinput_MarkEnd, obj, &to);
    GetAttr(MUIA_Window_ActiveObject, _win(obj), (ULONG *)&active);
    /* in a form: what it is for goes up when there is something in it */
    up = hint != 0 && (len > 0UL || active == obj) &&
         _mheight(obj) >= small + amui.font->tf_YSize + 4;
    if (up) {
        top = _mtop(obj) + _mheight(obj) - amui.font->tf_YSize - 2;
    }
    if (secret) {
        len = len < sizeof(dots) ? len : sizeof(dots) - 1UL;
        memset(dots, '*', (size_t)len);
        dots[len] = '\0';
        typed = dots;
    }
    caret = caret > len ? len : caret;
    at = dv_text_width(c, DV_FONT_TEXT, typed, caret);
    x -= at > _mwidth(obj) - 4 ? at - (_mwidth(obj) - 4) : 0;
    c->fill(c, _mleft(obj), _mtop(obj), _mwidth(obj), _mheight(obj),
            obj == amui.search || obj == amui.seek ? DV_C_OVER : DV_C_BG);
    if (from < to && to <= len) {
        int x0 = dv_text_width(c, DV_FONT_TEXT, typed, from);

        c->fill(c, x + x0, top,
                dv_text_width(c, DV_FONT_TEXT, typed, to) - x0,
                amui.font->tf_YSize, DV_C_SELECTED);
    }
    if (up) {
        (void)dv_text_cut(c, DV_FONT_SMALL,
                          active == obj ? DV_C_ACTIVE_TEXT : DV_C_SUB,
                          _mleft(obj), _mtop(obj) + c->ascent[DV_FONT_SMALL],
                          hint, _mwidth(obj));
    }
    if (len > 0UL) {
        (void)dv_text(c, DV_FONT_TEXT, DV_C_FG, x,
                      top + amui.font->tf_Baseline, typed, len);
    } else if (hint != 0 && !up) {
        (void)dv_text(c, DV_FONT_TEXT, DV_C_SUB, x + 3,
                      top + amui.font->tf_Baseline, hint,
                      (unsigned long)strlen(hint));
    }
    if (active == obj) {
        c->fill(c, x + at, top, 1, amui.font->tf_YSize, DV_C_FG);
    }
}

static void amui_hint_draw(Object *obj, const char *text)
{
    struct RastPort *rp = _rp(obj);
    struct TextFont *font = rp->Font;
    STRPTR typed = 0;
    amui_paint paint;
    dv_canvas c;
    APTR clip;

    GetAttr(MUIA_Textinput_Contents, obj, (ULONG *)&typed);
    if (amui.font == 0) {
        return;
    }
    clip = MUI_AddClipping(muiRenderInfo(obj), _mleft(obj), _mtop(obj),
                           _mwidth(obj), _mheight(obj));
    amui_canvas(&c, &paint, rp);
    c.clip_x = _mleft(obj);
    c.clip_y = _mtop(obj);
    c.clip_w = _mwidth(obj);
    c.clip_h = _mheight(obj);
    SetDrMd(rp, JAM1);
    amui_field_paint(&c, obj, typed != 0 ? (const char *)typed : "", text);
    SetRPAttrs(rp, RPTAG_PenMode, TRUE, TAG_DONE);
    SetFont(rp, font);
    MUI_RemoveClipping(muiRenderInfo(obj), clip);
}

static ULONG amui_field_dispatch(void)
{
    struct IClass *cl = (struct IClass *)REG_A0;
    Object *obj = (Object *)REG_A2;
    Msg msg = (Msg)REG_A1;
    ULONG rc;

    if (msg->MethodID == MUIM_HandleEvent &&
        ((struct MUIP_HandleEvent *)msg)->imsg != 0 &&
        ((struct MUIP_HandleEvent *)msg)->imsg->Class == IDCMP_RAWKEY) {
        amui.touched = (unsigned long)time(0);
    }
    rc = DoSuperMethodA(cl, obj, msg);

    if (msg->MethodID == OM_NEW && rc != 0) {
        ((amui_hint *)INST_DATA(cl, rc))->text = (const char *)GetTagData(
            AMUIA_Hint, 0, ((struct opSet *)msg)->ops_AttrList);
    } else if (msg->MethodID == MUIM_AskMinMax &&
               ((amui_hint *)INST_DATA(cl, obj))->tall) {
        struct MUI_MinMax *m = ((struct MUIP_AskMinMax *)msg)->MinMaxInfo;

        m->MinHeight = m->DefHeight = m->MaxHeight = DV_FORM_ROW_H - 4;
    } else if (msg->MethodID == MUIM_Draw) {
        amui_hint_draw(obj, ((amui_hint *)INST_DATA(cl, obj))->text);
    }
    return rc;
}

static struct EmulLibEntry amui_field_gate = {
    TRAP_LIB, 0, (void (*)(void))amui_field_dispatch};

/* ---- The window ---- */

static Object *amui_view_new(int kind, int icon)
{
    return (Object *)NewObject(
        amui.mcc->mcc_Class, 0, AMUIA_Kind, kind, AMUIA_Icon, icon,
        MUIA_Frame, MUIV_Frame_None, MUIA_InnerLeft, 0, MUIA_InnerRight, 0,
        MUIA_InnerTop, 0, MUIA_InnerBottom, 0, MUIA_FillArea, FALSE,
        MUIA_DoubleBuffer, TRUE,
        kind == AMUI_COMPOSE ? MUIA_CycleChain : TAG_IGNORE, 1, TAG_DONE);
}

static Object *amui_field(const char *background, const char *hint)
{
    return (Object *)NewObject(
        amui.field_mcc->mcc_Class, 0, AMUIA_Hint, (ULONG)hint, MUIA_Frame,
        MUIV_Frame_None, MUIA_Background, (ULONG)background, MUIA_CycleChain,
        1, MUIA_Textinput_Multiline, FALSE, MUIA_Textinput_MaxLen,
        TG_GUI_INPUT_MAX - 1,
        MUIA_Textinput_RemainActive, TRUE, TAG_DONE);
}

static Object *amui_space(void)
{
    return MUI_NewObject(MUIC_Rectangle, MUIA_VertWeight, 1, TAG_DONE);
}

/* A group with no room of its own round or between its children. */
#define AMUI_GROUP(horiz, background)                                         \
    MUIC_Group, MUIA_Group_Horiz, (horiz), MUIA_Group_Spacing, 0,             \
        MUIA_InnerLeft, 0, MUIA_InnerRight, 0, MUIA_InnerTop, 0,              \
        MUIA_InnerBottom, 0, MUIA_Background, (ULONG)(background)

/* A field in the middle of a strip's height. */
static Object *amui_middle(Object *field, const char *background)
{
    return MUI_NewObject(AMUI_GROUP(FALSE, background), MUIA_Group_Child,
                         (ULONG)amui_space(), MUIA_Group_Child, (ULONG)field,
                         MUIA_Group_Child, (ULONG)amui_space(), TAG_DONE);
}

static Object *amui_margin(int w, int h)
{
    return MUI_NewObject(MUIC_Rectangle, w > 0 ? MUIA_FixWidth : TAG_IGNORE,
                         w, h > 0 ? MUIA_FixHeight : TAG_IGNORE, h,
                         TAG_DONE);
}

static Object *amui_search_strip(void)
{
    Object *pill;

    amui.search = amui_field(AMUI_GREY, TG_STR(MSG_W_LOG_FIND));
    amui.search_row = amui_middle(amui.search, AMUI_GREY);
    amui.burger = amui_view_new(AMUI_BUTTON, DV_ICON_MENU);
    amui.shield = amui_view_new(AMUI_BUTTON, DV_ICON_SHIELD);
    amui_show_me(amui.shield, 0);
    pill = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_FixHeight, 35, MUIA_Group_Child,
        (ULONG)amui_view_new(AMUI_CAP_LEFT, 0), MUIA_Group_Child,
        (ULONG)amui.search_row, MUIA_Group_Child,
        (ULONG)amui_view_new(AMUI_CAP_RIGHT, 0), TAG_DONE);
    amui.search_strip = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_FixHeight, DV_TOP_H,
        MUIA_Group_Child, (ULONG)amui.burger, MUIA_Group_Child,
        (ULONG)amui_margin(10, 0), MUIA_Group_Child,
        (ULONG)amui_middle(pill, AMUI_WHITE), MUIA_Group_Child,
        (ULONG)amui.shield, MUIA_Group_Child,
        (ULONG)amui_margin(10, 0), TAG_DONE);
    return amui.search_strip;
}

/* The third column's: as the one over the chats. */
static void amui_seek_new(void)
{
    Object *pill;

    amui.seek = amui_field(AMUI_GREY, TG_STR(MSG_W_LOG_FIND));
    amui.seek_row = amui_middle(amui.seek, AMUI_GREY);
    pill = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_FixHeight, 35, MUIA_Group_Child,
        (ULONG)amui_view_new(AMUI_CAP_LEFT, 0), MUIA_Group_Child,
        (ULONG)amui.seek_row, MUIA_Group_Child,
        (ULONG)amui_view_new(AMUI_CAP_RIGHT, 0), TAG_DONE);
    amui.seek_strip = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_FixHeight, 51, MUIA_Group_Child,
        (ULONG)amui_margin(12, 0), MUIA_Group_Child,
        (ULONG)amui_middle(pill, AMUI_WHITE), MUIA_Group_Child,
        (ULONG)amui_margin(12, 0), TAG_DONE);
    amui_show_me(amui.seek_strip, 0);
}

static Object *amui_compose_strip(void)
{
    amui.input = amui_view_new(AMUI_COMPOSE, 0);
    amui.text.obj = amui.input;
    amui.text.lines = 1;
    amui.go = amui_view_new(AMUI_BUTTON, DV_ICON_MIC);
    amui.bot = amui_view_new(AMUI_BOT, 0);
    if (amui.bot != 0) {
        amui_show_me(amui.bot, 0);
    }
    amui.compose = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_VertWeight, 0,
        MUIA_Group_Child, (ULONG)amui.bot,
        MUIA_Group_Child, (ULONG)amui_view_new(AMUI_BUTTON, DV_ICON_CLIP),
        MUIA_Group_Child, (ULONG)amui.input,
        MUIA_Group_Child, (ULONG)amui_view_new(AMUI_BUTTON, DV_ICON_SMILE),
        MUIA_Group_Child, (ULONG)amui.go, TAG_DONE);
    return amui.compose;
}

/* The page with a field: the drawing over it, the field, the drawing under
   it. */
static Object *amui_login_group(void)
{
    Object *row;

    amui.login_top = amui_view_new(AMUI_LOGIN_TOP, 0);
    amui.login_bottom = amui_view_new(AMUI_LOGIN_BOTTOM, 0);
    amui.login_field = amui_field(AMUI_WHITE, "");
    SetAttrs(amui.login_field, MUIA_FixWidth, DV_LOGIN_W, TAG_DONE);
    row = MUI_NewObject(AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_FixHeight, 28,
                        MUIA_Group_Child,
                        (ULONG)MUI_NewObject(MUIC_Rectangle, TAG_DONE),
                        MUIA_Group_Child,
                        (ULONG)amui_middle(amui.login_field, AMUI_WHITE),
                        MUIA_Group_Child,
                        (ULONG)MUI_NewObject(MUIC_Rectangle, TAG_DONE),
                        TAG_DONE);
    return MUI_NewObject(AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_Group_Child,
                         (ULONG)amui.login_top, MUIA_Group_Child, (ULONG)row,
                         MUIA_Group_Child, (ULONG)amui.login_bottom,
                         TAG_DONE);
}

static Object *amui_form_row(int k, const char *hint, const char *text,
                             int most, int mark)
{
    amui_fields *f = &amui.form;
    Object *in;
    Object *row;

    f->field[k] = amui_field(AMUI_WHITE, hint);
    f->mark[k] = mark ? amui_view_new(AMUI_FORM_MARK, k - 1) : 0;
    if (f->field[k] == 0) {
        return 0;
    }
    ((amui_hint *)INST_DATA(amui.field_mcc->mcc_Class, f->field[k]))->tall =
        1;
    SetAttrs(f->field[k], MUIA_Textinput_MaxLen, most,
             MUIA_Textinput_Contents, (ULONG)text, TAG_DONE);
    if (text[0] != '\0') { /* there is something: typing goes on after it */
        SetAttrs(f->field[k], MUIA_Textinput_CursorPos,
                 (ULONG)strlen(text), TAG_DONE);
    }
    in = MUI_NewObject(AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_Group_Child,
                       (ULONG)amui_middle(f->field[k], AMUI_WHITE),
                       MUIA_Group_Child,
                       (ULONG)amui_view_new(AMUI_FORM_LINE, 0), TAG_DONE);
    row = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_FixHeight, DV_FORM_ROW_H,
        MUIA_Group_Child, (ULONG)amui_margin(DV_SEND_PAD, 0),
        mark ? MUIA_Group_Child : TAG_IGNORE, (ULONG)f->mark[k],
        MUIA_Group_Child, (ULONG)in, MUIA_Group_Child,
        (ULONG)amui_margin(DV_SEND_PAD, 0), TAG_DONE);
    if (row != 0) {
        DoMethod(f->field[k], MUIM_Notify, MUIA_Textinput_Contents,
                 MUIV_EveryTime, (ULONG)amui.app, 5,
                 MUIM_Application_PushMethod, (ULONG)amui.chat, 2, AMUIM_Form,
                 AMUI_FORM_TYPED);
        DoMethod(f->field[k], MUIM_Notify, MUIA_Textinput_Acknowledge,
                 MUIV_EveryTime, (ULONG)amui.app, 5,
                 MUIM_Application_PushMethod, (ULONG)amui.chat, 2, AMUIM_Form,
                 AMUI_FORM_ENTER + k);
    }
    return row;
}

static Object *amui_form_window(void)
{
    amui_fields *f = &amui.form;
    Object *all = MUI_NewObject(AMUI_GROUP(FALSE, AMUI_WHITE),
                                MUIA_Group_Child,
                                (ULONG)amui_view_new(AMUI_FORM_TOP, 0),
                                TAG_DONE);
    int k;

    if (all == 0) {
        for (k = 0; k < f->count; ++k) {
            MUI_DisposeObject(f->row[k]);
        }
        return 0;
    }
    for (k = 0; k < f->count; ++k) {
        DoMethod(all, OM_ADDMEMBER, (ULONG)f->row[k]);
    }
    f->foot = amui_view_new(AMUI_FORM_FOOT, 0);
    if (f->foot != 0) {
        DoMethod(all, OM_ADDMEMBER, (ULONG)f->foot);
    }
    return MUI_NewObject(
        MUIC_Window, MUIA_Window_RefWindow, (ULONG)amui.window,
        MUIA_Window_LeftEdge, MUIV_Window_LeftEdge_Centered,
        MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered,
        MUIA_Window_Borderless, TRUE, MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_DepthGadget, FALSE, MUIA_Window_DragBar, FALSE,
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE,
        MUIA_Window_DisableKeys, 1UL << MUIKEY_WINDOW_CLOSE,
        MUIA_Window_RootObject,
        (ULONG)MUI_NewObject(
            MUIC_Group, MUIA_Group_Spacing, 0, MUIA_InnerLeft, 1,
            MUIA_InnerRight, 1, MUIA_InnerTop, 1, MUIA_InnerBottom, 1,
            MUIA_Background, (ULONG)AMUI_EDGE, MUIA_Group_Child, (ULONG)all,
            TAG_DONE),
        TAG_DONE);
}

static int amui_build(void)
{
    amui_look_load();
    keys_load(AMUI_KEYS_FILE);
    recent_load(TG_GUI_RECENT_FILE);
    emojis_tones_load("data/telegram-emoji-tones.txt");
    hashes_load(TG_GUI_HASHTAGS_FILE);
    tg_proxy_load(TG_PROXY_FILE);
    amui.mcc = MUI_CreateCustomClass(0, (char *)MUIC_Area, 0,
                                     sizeof(amui_view), &amui_gate);
    amui.field_mcc = MUI_CreateCustomClass(0, (char *)MUIC_Textinput, 0,
                                           sizeof(amui_hint),
                                           &amui_field_gate);
    if (amui.mcc == 0 || amui.field_mcc == 0) {
        return 0;
    }
    amui.list = amui_view_new(AMUI_LIST, 0);
    amui.header = amui_view_new(AMUI_HEADER, 0);
    amui.rail = amui_view_new(AMUI_RAIL, 0);
    SetAttrs(amui.rail, MUIA_ShowMe, FALSE, TAG_DONE);
    amui.chat = amui_view_new(AMUI_CHAT, 0);
    amui.menu = amui_view_new(AMUI_MENU, 0);
    amui.lists = MUI_NewObject(
        AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_Group_PageMode, TRUE,
        MUIA_Group_Child, (ULONG)amui.list, MUIA_Group_Child,
        (ULONG)amui.menu, TAG_DONE);
    amui.bar = amui_view_new(AMUI_BAR, DV_ICON_REPLY);
    amui.pick = amui_view_new(AMUI_BAR, DV_ICON_FORWARD);
    amui.hear = amui_view_new(AMUI_BAR, DV_ICON_PLAY);
    amui_show_me(amui.hear, 0);
    amui.pin = amui_view_new(AMUI_BAR, DV_ICON_PIN);
    amui_show_me(amui.pin, 0);
    amui.tongue = amui_view_new(AMUI_BAR, DV_ICON_TRANSLATE);
    amui_show_me(amui.tongue, 0);
    amui.asks = amui_view_new(AMUI_BAR, DV_ICON_PERSON);
    amui_show_me(amui.asks, 0);
    amui.upload = amui_view_new(AMUI_BAR, DV_ICON_CLIP);
    amui_show_me(amui.upload, 0);
    amui_show_me(amui.bar, 0);
    amui_show_me(amui.pick, 0);
    amui.tags = amui_view_new(AMUI_BAR, AMUI_ICON_TAGS);
    amui_show_me(amui.tags, 0);
    amui.wide = amui_view_new(AMUI_WIDE, 0);
    amui_show_me(amui.wide, 0);
    amui.line = amui_view_new(AMUI_BAR, DV_ICON_SHIELD);
    amui_show_me(amui.line, 0);
    amui.beside = amui_view_new(AMUI_BESIDE, 0);
    amui.beside_top = amui_view_new(AMUI_BESIDE_TOP, 0);
    amui.forum_top = amui_view_new(AMUI_FORUM_TOP, 0);
    amui_show_me(amui.forum_top, 0);
    amui.beside_column = MUI_NewObject(
        AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_HorizWeight, 0,
        MUIA_Group_Child, (ULONG)amui.beside_top,
        MUIA_Group_Child, (ULONG)amui.beside, TAG_DONE);
    amui_show_me(amui.beside_column, 0);
    amui.left = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_HorizWeight, amui.share,
        MUIA_Group_Child, (ULONG)amui.beside_column,
        MUIA_Group_Child, (ULONG)MUI_NewObject(
            AMUI_GROUP(FALSE, AMUI_WHITE),
            MUIA_Group_Child, (ULONG)amui.forum_top,
            MUIA_Group_Child, (ULONG)amui_search_strip(), MUIA_Group_Child,
            (ULONG)amui.pick, MUIA_Group_Child, (ULONG)amui.tags,
            MUIA_Group_Child, (ULONG)amui.lists,
            MUIA_Group_Child, (ULONG)amui.line, TAG_DONE),
        TAG_DONE);
    amui.right = MUI_NewObject(AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_HorizWeight,
                          1000 - amui.share, MUIA_Group_Child,
                          (ULONG)amui.header,
                          MUIA_Group_Child, (ULONG)amui.hear,
                          MUIA_Group_Child, (ULONG)amui.pin,
                          MUIA_Group_Child, (ULONG)amui.asks,
                          MUIA_Group_Child, (ULONG)amui.tongue,
                          MUIA_Group_Child, (ULONG)amui.chat,
                          MUIA_Group_Child, (ULONG)amui.upload,
                          MUIA_Group_Child, (ULONG)amui.bar,
                          MUIA_Group_Child, (ULONG)amui_compose_strip(),
                          MUIA_Group_Child, (ULONG)amui.wide,
                          TAG_DONE);
    amui.stats_top = amui_view_new(AMUI_STATS_TOP, 0);
    amui.stats_view = amui_view_new(AMUI_STATS, 0);
    amui.numbers = MUI_NewObject(
        AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_HorizWeight, 1000 - amui.share,
        MUIA_Group_Child, (ULONG)amui.stats_top, MUIA_Group_Child,
        (ULONG)amui.stats_view, TAG_DONE);
    amui_show_me(amui.numbers, 0);
    amui.info_top = amui_view_new(AMUI_INFO_TOP, 0);
    amui.info = amui_view_new(AMUI_INFO, 0);
    amui_seek_new();
    amui.side = MUI_NewObject(AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_HorizWeight,
                              350, MUIA_Group_Child, (ULONG)amui.info_top,
                              MUIA_Group_Child, (ULONG)amui.seek_strip,
                              MUIA_Group_Child, (ULONG)amui.info, TAG_DONE);
    amui_show_me(amui.side, 0);
    amui.root = MUI_NewObject(
        AMUI_GROUP(TRUE, AMUI_WHITE), MUIA_Group_Child, (ULONG)amui.rail,
        MUIA_Group_Child, (ULONG)amui.left,
        MUIA_Group_Child, (ULONG)MUI_NewObject(MUIC_Balance, TAG_DONE),
        MUIA_Group_Child, (ULONG)amui.right,
        MUIA_Group_Child, (ULONG)amui.numbers,
        MUIA_Group_Child, (ULONG)amui.side, TAG_DONE);
    amui.qr = amui_view_new(AMUI_QR, 0);
    amui.pages = MUI_NewObject(
        AMUI_GROUP(FALSE, AMUI_WHITE), MUIA_Group_PageMode, TRUE,
        MUIA_Group_Child, (ULONG)amui.root, MUIA_Group_Child,
        (ULONG)amui.qr,
        MUIA_Group_Child, (ULONG)amui_login_group(), TAG_DONE);
    tg_gui_window_copy(amui.title, sizeof(amui.title), TG_APP_TITLE);
    amui.strip = amui_strip_new();
    /* ESC is ours: it gives up what was begun, and never quits. */
    amui.window = MUI_NewObject(
        MUIC_Window, MUIA_Window_Title, (ULONG)amui.title, MUIA_Window_ID,
        AMUI_WINDOW_ID, MUIA_Window_Width,
        amui.place[2] > 0 ? amui.place[2] : 860, MUIA_Window_Height,
        amui.place[2] > 0 ? amui.place[3] : 620,
        amui.place[2] > 0 ? MUIA_Window_LeftEdge : TAG_IGNORE,
        amui.place[0],
        amui.place[2] > 0 ? MUIA_Window_TopEdge : TAG_IGNORE, amui.place[1],
        amui.strip != 0 ? MUIA_Window_Menustrip : TAG_IGNORE,
        (ULONG)amui.strip,
        MUIA_Window_AppWindow, TRUE,
        MUIA_Window_DisableKeys, /* TAB is for the lists and the chats */
        1UL << MUIKEY_WINDOW_CLOSE | 1UL << MUIKEY_GADGET_NEXT |
            1UL << MUIKEY_GADGET_PREV,
        MUIA_Window_RootObject, (ULONG)amui.pages,
        TAG_DONE);
    amui.app = MUI_NewObject(
        MUIC_Application, MUIA_Application_Title, (ULONG)TG_APP_TITLE,
        MUIA_Application_Author, (ULONG) "Michele Dipace",
        MUIA_Application_Copyright, (ULONG) "(c) 2026 Michele Dipace",
        MUIA_Application_Description,
        (ULONG) "Telegram client", MUIA_Application_Base, (ULONG) "AMIGRAM",
        MUIA_Application_SingleTask, TRUE,
        MUIA_Application_UseRexx, FALSE, /* the port is ours */
        amui.icon != 0 ? MUIA_Application_DiskObject : TAG_IGNORE,
        (ULONG)amui.icon, MUIA_Application_Window,
        (ULONG)amui.window, TAG_DONE);
    if (amui.app == 0 || amui.window == 0 || amui.list == 0 ||
        amui.lists == 0 || amui.menu == 0 || amui.search == 0 ||
        amui.beside_column == 0 || amui.forum_top == 0 ||
        amui.header == 0 || amui.bar == 0 || amui.pick == 0 || amui.pin == 0 ||
        amui.tongue == 0 || amui.tags == 0 || amui.asks == 0 ||
        amui.shield == 0 || amui.line == 0 || amui.hear == 0 ||
        amui.chat == 0 || amui.input == 0 || amui.upload == 0 ||
        amui.qr == 0 || amui.login_top == 0 || amui.login_field == 0 ||
        amui.login_bottom == 0 || amui.root == 0 || amui.right == 0 ||
        amui.side == 0 || amui.info == 0 || amui.info_top == 0 ||
        amui.seek == 0 || amui.seek_strip == 0 ||
        amui.numbers == 0 || amui.stats_top == 0 || amui.stats_view == 0) {
        return 0;
    }
    DoMethod(amui.window, MUIM_Notify, MUIA_Window_CloseRequest, TRUE,
             (ULONG)amui.app, 2, MUIM_Application_ReturnID,
             MUIV_Application_ReturnID_Quit);
    DoMethod(amui.window, MUIM_Notify, MUIA_Window_CloseRequest, TRUE,
             (ULONG)amui.chat, 2, AMUIM_Proxy, -1);
    DoMethod(amui.window, MUIM_Notify, MUIA_Window_MenuAction,
             MUIV_EveryTime, (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Strip, MUIV_TriggerValue);
    DoMethod(amui.pages, MUIM_Notify, MUIA_AppMessage, MUIV_EveryTime,
             (ULONG)amui.chat, 2, AMUIM_Drop, MUIV_TriggerValue);
    DoMethod(amui.window, MUIM_Notify, MUIA_Window_ActiveObject,
             MUIV_EveryTime, (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Focus, 0);
    DoMethod(amui.search, MUIM_Notify, MUIA_Textinput_Contents,
             MUIV_EveryTime, (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Search, 0);
    DoMethod(amui.search, MUIM_Notify, MUIA_Textinput_Acknowledge,
             MUIV_EveryTime, (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Search, 1);
    DoMethod(amui.seek, MUIM_Notify, MUIA_Textinput_Contents,
             MUIV_EveryTime, (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Look, 0);
    DoMethod(amui.seek, MUIM_Notify, MUIA_Textinput_Acknowledge,
             MUIV_EveryTime, (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Look, 1);
    DoMethod(amui.login_field, MUIM_Notify, MUIA_Textinput_Acknowledge,
             MUIV_EveryTime, (ULONG)amui.app, 5, MUIM_Application_PushMethod,
             (ULONG)amui.chat, 2, AMUIM_Login, DV_LOGIN_NEXT);
    return 1;
}

/* The commands of ARexx: 1 = to quit. With the program locked by its
   passcode nothing is told, and nothing sent. */
static int amui_rexx(void)
{
    static char arg[TG_GUI_REXX_ARG_MAX];
    tg_gui_state *s = amui.state;
    struct Message *m;
    int code;
    int sent;

    while ((m = tg_gui_rexx_get(&code, arg, sizeof(arg))) != 0) {
        long rc = 0L;

        if (code == TG_GUI_REXX_SHOW) {
            amui_to_front();
        } else if (code == TG_GUI_REXX_HIDE) {
            SetAttrs(amui.app, MUIA_Application_Iconified, TRUE, TAG_DONE);
        } else if (code == TG_GUI_REXX_QUIT) {
            tg_gui_rexx_reply(m, 0L);
            return 1;
        } else if (code == TG_GUI_REXX_UNKNOWN) {
            rc = 10L;
        } else if ((amui.locked || amui.busy) &&
                   code != TG_GUI_REXX_VERSION && code != TG_GUI_REXX_HELP) {
            rc = 5L;
        } else if (code == TG_GUI_REXX_OPEN) {
            int row = -1;

            if (s->mode == TG_GUI_MODE_CHAT && amui.box == 0 &&
                amui.prefs == 0 && amui.forward_id == 0UL &&
                tg_gui_session_is_open()) {
                if (s->in_search || s->in_filter) {
                    amui_search_end();
                    tg_gui_session_refresh_chats();
                }
                if (tg_gui_topics_listed(s)) {
                    tg_gui_session_topics_leave();
                }
                row = tg_gui_chat_by_name(s, arg);
            }
            if (row < 0) {
                rc = 5L;
            } else if (row != s->selected_chat || s->title[0] == '\0') {
                amui_open_chat(row);
            }
        } else {
            if (!tg_gui_rexx_common(s, m, code, arg, &sent)) {
                tg_gui_rexx_reply(m, 10L);
            } else if (sent) {
                amui_changed();
                amui_unread_show();
            }
            continue;
        }
        tg_gui_rexx_reply(m, rc);
    }
    return 0;
}

static void amui_loop(void)
{
    ULONG signals = 0;

    while (DoMethod(amui.app, MUIM_Application_NewInput, (ULONG)&signals) !=
           (ULONG)MUIV_Application_ReturnID_Quit) {
        if (amui_rexx()) {
            break;
        }
        if (amui.beat_due) {
            /* here and not in MUI's timer handler: a beat may wait for a
               proxy, MUI is given its turn then, and it does not bear to
               come back into the list of timers it is going through (the
               whole machine stands still) */
            amui.beat_due = 0;
            amui_beat();
            signals = 0;
            continue;
        }
        if (signals != 0) {
            signals |= tg_gui_rexx_sigmask();
            if (tg_gui_session_transfer_busy()) {
                /* a file goes up, a piece at each turn */
                amui_upload_step();
                signals = SetSignal(0, signals | SIGBREAKF_CTRL_C) &
                          (signals | SIGBREAKF_CTRL_C);
            } else {
                signals = Wait(signals | SIGBREAKF_CTRL_C);
            }
            if ((signals & SIGBREAKF_CTRL_C) != 0) {
                break;
            }
        }
    }
}

/* The system's own way to write 1,234. */
static void amui_commas(void)
{
    struct Locale *l = LocaleBase != 0 ? OpenLocale(0) : 0;

    if (l != 0) {
        if (l->loc_GroupSeparator != 0) {
            unsigned char c = (unsigned char)l->loc_GroupSeparator[0];

            if (c == 0xa0U || c == '_') {
                c = ' ';
            }
            if (c >= ' ' && c < 0x7fU) {
                column_comma = (char)c;
            }
        }
        CloseLocale(l);
    }
}

static void amui_beat_start(void)
{
    memset(&amui.beat, 0, sizeof(amui.beat));
    amui.beat.ihn_Object = amui.chat;
    amui.beat.ihn_Millis = AMUI_BEAT_MS;
    amui.beat.ihn_Flags = MUIIHNF_TIMER;
    amui.beat.ihn_Method = AMUIM_Beat;
    DoMethod(amui.app, MUIM_Application_AddInputHandler, (ULONG)&amui.beat);
    amui.beating = 1;
}

/* MUI keeps the window's place too, but only until the next reboot. */
static int amui_place_moved(void)
{
    static const ULONG what[4] = {MUIA_Window_LeftEdge, MUIA_Window_TopEdge,
                                  MUIA_Window_Width, MUIA_Window_Height};
    ULONG open = 0;
    int moved = 0;
    int k;

    if (amui.window != 0) {
        GetAttr(MUIA_Window_Open, amui.window, &open);
    }
    for (k = 0; open && k < 4; ++k) {
        ULONG at = (ULONG)amui.place[k];

        GetAttr(what[k], amui.window, &at);
        moved |= (int)at != amui.place[k];
        amui.place[k] = (int)at;
    }
    return moved;
}

static void amui_close(void)
{
    if (amui_place_moved() || amui.share_new) {
        amui_look_save();
    }
    if (tg_gui_session_transfer_busy()) {
        tg_gui_session_transfer_cancel();
        (void)tg_gui_session_transfer_end(0, 0UL);
    }
    (void)export_end();
    stats_close(&amui.stats);
    article_close(&amui.article);
    tg_proxy_set_wait(0);
    tg_gui_open_key_link = 0;
    tg_gui_open_key_more = 0;
    if (amui.checking) {
        DoMethod(amui.app, MUIM_Application_RemInputHandler,
                 (ULONG)&amui.checks);
        amui.checking = 0;
    }
    tg_proxy_check_end();
    tg_gui_frontend_sendq_close();
    tg_gui_rexx_quit_script(amui.state);
    tg_gui_rexx_close();
    amui_kept_forget();
    stranger_forget();
    tongue_forget();
    if (amui.editing) { /* the chat keeps its own draft, not the change */
        amui.editing = 0;
        amui.state->edit_to_id = 0UL;
        strcpy(amui.state->input, amui.draft);
    }
    amui_tale_close();
    amui_cine_end();
    if (amui.once_id != 0UL && amui.once_path[0] != '\0') {
        (void)remove(amui.once_path);
    }
    early_end();
    moves_end();
    aside_free();
    amui_films_end();
    rec_drop();
    voice_stop();
    tg_gui_session_transfer_set_tap(0);
    tune_stop();
    tg_voice_shutdown();
    waves_end();
    amui_notice_close();
    beacon_end();
    compose_forget(&amui.undo);
    free(amui.preview);
    amui.preview = 0;
    amui_crop_close();
    if (amui.beating) {
        DoMethod(amui.app, MUIM_Application_RemInputHandler,
                 (ULONG)&amui.beat);
        amui.beating = 0;
    }
    if (amui.app != 0) {
        SetAttrs(amui.window, MUIA_Window_Open, FALSE, TAG_DONE);
        MUI_DisposeObject(amui.app);
        amui.app = 0;
        amui.window = 0;
    }
    if (amui.field_mcc != 0) {
        MUI_DeleteCustomClass(amui.field_mcc);
        amui.field_mcc = 0;
    }
    if (amui.mcc != 0) {
        MUI_DeleteCustomClass(amui.mcc);
        amui.mcc = 0;
    }
    if (amui.held != 0) {
        CloseFont(amui.held);
        amui.held = 0;
        amui.font = 0;
    }
    if (amui.mono != 0) {
        CloseFont(amui.mono);
        amui.mono = 0;
    }
    if (amui.large != 0) {
        CloseFont(amui.large);
        amui.large = 0;
    }
    viewer_free(&amui.photo);
    dv_list_told(0);
    tales_free(&amui.told);
    column_forget(&amui.about, 0UL);
    dv_backdrop_free(&amui.history.backdrop);
    walls_end();
    dv_wall_set(0, 0);
    dv_wall_set(1, 0);
    dv_pictures_free();
    tg_gui_photo_cache_end();
    tg_gui_amiga_close_cybergraphics();
    if (DiskfontBase != 0) {
        CloseLibrary(DiskfontBase);
        DiskfontBase = 0;
    }
    if (amui.icon != 0) {
        FreeDiskObject(amui.icon);
        amui.icon = 0;
    }
    if (IconBase != 0) {
        CloseLibrary(IconBase);
        IconBase = 0;
    }
    if (KeymapBase != 0) {
        CloseLibrary(KeymapBase);
        KeymapBase = 0;
    }
    if (MUIMasterBase != 0) {
        CloseLibrary(MUIMasterBase);
        MUIMasterBase = 0;
    }
    tg_gui_amiga_close_core_libs();
}

int tg_gui_run_window(tg_gui_state *state)
{
    ULONG open = 0;

    if (state == 0) {
        return 2;
    }
    if (!tg_gui_amiga_open_core_libs()) {
        return 2;
    }
    memset(&amui, 0, sizeof(amui));
    amui.state = state;
    trail_begin();
    tg_gui_session_upload_thumb_maker(film_thumb);
    amui.people_at = -1;
    if (state->mode == TG_GUI_MODE_CHAT) { /* a chat is opened by a click */
        state->selected_chat = -1;
        state->title[0] = '\0';
        state->open_chat_valid = 0;
    }
    state->start_empty = 1;
    state->newest_first = 1;
    amui.news = state->notify_seq;
    tg_platform_break_own();
    tg_gui_frontend_load_prefs(state);
    tg_gui_frontend_fresh_state(state);
    state->avatars_enabled = 1;
    state->inline_photos = 1;
    if (!state->notify_explicit) {
        state->notify_mode = TG_GUI_NOTIFY_POPUP_TEXT;
    }
    state->emoji_enabled = 1;
    if (!state->stickers_explicit) {
        state->stickers = 1;
    }
    state->sticker_can = 1; /* with webp.c, and no datatype */
    tg_mtproto_set_sticker_stills(state->stickers);
    tg_gui_session_set_inline_photos(1);
    tg_gui_photo_cache_begin(state->photo_cache_limit_mb);
    waves_begin();
    InitRastPort(&amui.measure);
    DiskfontBase = OpenLibrary((CONST_STRPTR) "diskfont.library", 39);
    MUIMasterBase = OpenLibrary((CONST_STRPTR)MUIMASTER_NAME, MUIMASTER_VMIN);
    KeymapBase = OpenLibrary((CONST_STRPTR) "keymap.library", 37);
    IconBase = OpenLibrary((CONST_STRPTR) "icon.library", 37);
    if (IconBase != 0) {
        char program[300];

        if (accounts_program(program, sizeof(program))) {
            amui.icon = GetDiskObject((STRPTR)program);
            tg_gui_session_update_program(program);
        }
    }
    if (MUIMasterBase == 0 || KeymapBase == 0 || !tg_gui_amiga_open_cybergraphics() ||
        !amui_build()) {
        puts("The MUI window could not be made.");
        amui_close();
        return 2;
    }
    amui_moves_begin();
    if (state->today == 0UL) {
        state->today = tg_gui_session_display_now() / TG_GUI_DAY_SECONDS +
                       1UL;
    }
    SetAttrs(amui.window, MUIA_Window_Open, TRUE, TAG_DONE);
    GetAttr(MUIA_Window_Open, amui.window, (ULONG *)&open);
    if (!open) {
        puts("The MUI window did not open.");
        amui_close();
        return 2;
    }
    amui_proxy_show();
    tg_proxy_set_wait(amui_proxy_wait);
    tg_gui_open_key_link = amui_proxy_link;
    tg_gui_open_key_more = amui_key_more;
    if (state->mode != TG_GUI_MODE_CHAT) {
        amui_login_show(&amui_login_ui, state);
    } else if (amui_task != 0 && tg_gui_passcode_is_set()) {
        amui_lock_page(TG_STR(MSG_W_UNLOCK_INFO), 0);
    } else {
        amui_connect();
    }
    amui_commas();
    tg_mtproto_photo_progressive = 1; /* the datatypes read them */
    dv_list_looks(tg_gui_session_row_look, tg_gui_session_row_forum);
    dv_list_tags(tg_gui_session_row_tags);
    dv_chat_says(said_state);
    dv_chat_effects(effects_face);
    dv_list_icons(tg_gui_session_custom_emoji, tg_gui_session_topic_icon);
    amui_beat_start();
    if (state->arexx_port) {
        tg_gui_rexx_open();
    }
    amui_loop();
    amui_close();
    return 0;
}

/* ---- The rest of what a front end provides ---- */

void tg_gui_window_set_startup(int (*task)(tg_gui_state *state))
{
    amui_task = task;
}

void tg_gui_window_startup_status(const char *text)
{
    amui_status(text);
}

void tg_gui_window_start_iconified(int on)
{
    (void)on;
}

int tg_gui_window_after_update_wait(void)
{
    return 1; /* accounts_start() begins it when this one is done */
}
