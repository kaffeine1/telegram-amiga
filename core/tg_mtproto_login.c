/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include <string.h>

#include <stdlib.h>
#include "tg_mtproto_login.h"
#include "tg_avatar.h"
#include "tg_file.h"
#include "tg_locale.h"
#include "tg_text_style.h"

#define TG_MTPROTO_CURRENT_LAYER 214UL
#define TG_INVOKE_WITH_LAYER_CONSTRUCTOR 0xda9b0d0dUL
#define TG_INVOKE_WITHOUT_UPDATES_CONSTRUCTOR 0xbf9459b7UL
#define TG_INIT_CONNECTION_CONSTRUCTOR 0xc1cd5ea9UL
#define TG_CODE_SETTINGS_CONSTRUCTOR 0xad253d78UL
#define TG_AUTH_SEND_CODE_CONSTRUCTOR 0xa677244fUL
#define TG_AUTH_SIGN_IN_CONSTRUCTOR 0x8d52a951UL
#define TG_AUTH_RESEND_CODE_CONSTRUCTOR 0xcae47523UL
/* initConnection's system_lang_code. Telegram accepted auth.sendCode from a
   connection that declared a bare "en" here, answered that the code was on
   its way inside the app, and then never delivered it, on more than one
   account (2026-09, AROS x86_64 and a forum report). Other third-party
   clients hit the same silence in 2026 and found that a full locale, en-US,
   brings the codes back; on a number where two requests in half an hour had
   produced nothing, the first one with en-US arrived. lang_code stays "en". */
#define TG_MTPROTO_SYSTEM_LANG_CODE "en-US"
#define TG_AUTH_SIGN_UP_CONSTRUCTOR 0xaac7b717UL
#define TG_AUTH_CHECK_PASSWORD_CONSTRUCTOR 0xd18b4d16UL
#define TG_HELP_GET_CONFIG_CONSTRUCTOR 0xc4f9186bUL
#define TG_ACCOUNT_GET_PASSWORD_CONSTRUCTOR 0x548a30f5UL
#define TG_INPUT_CHECK_PASSWORD_EMPTY_CONSTRUCTOR 0x9880f658UL
#define TG_INPUT_CHECK_PASSWORD_SRP_CONSTRUCTOR 0xd27ff082UL
#define TG_USERS_GET_USERS_CONSTRUCTOR 0x0d91a548UL
#define TG_INPUT_USER_SELF_CONSTRUCTOR 0xf7c1b13fUL
#define TG_MESSAGES_GET_DIALOGS_CONSTRUCTOR 0xa0f4cb4fUL
#define TG_MESSAGES_GET_PEER_DIALOGS_CONSTRUCTOR 0xe470bcfdUL
#define TG_INPUT_DIALOG_PEER_CONSTRUCTOR 0xfcaafeb7UL
#define TG_MESSAGES_PEER_DIALOGS_CONSTRUCTOR 0x3371c354UL
#define TG_MESSAGES_GET_HISTORY_CONSTRUCTOR 0x4423e6c5UL
#define TG_MESSAGES_SEARCH_CONSTRUCTOR 0x29ee847aUL
#define TG_MESSAGES_SEARCH_GLOBAL_CONSTRUCTOR 0x4bc6589aUL
#define TG_MESSAGES_GET_PINNED_DIALOGS_CONSTRUCTOR 0xd6b94df2UL
#define TG_MESSAGES_TOGGLE_DIALOG_PIN_CONSTRUCTOR 0xa731e257UL
#define TG_MESSAGES_REORDER_PINNED_DIALOGS_CONSTRUCTOR 0x3b1adf37UL
#define TG_FOLDERS_EDIT_PEER_FOLDERS_CONSTRUCTOR 0x6847d0abUL
#define TG_MESSAGES_READ_HISTORY_CONSTRUCTOR 0x0e306d3aUL
#define TG_CHANNELS_READ_HISTORY_CONSTRUCTOR 0xcc104937UL
#define TG_MESSAGES_MARK_DIALOG_UNREAD_CONSTRUCTOR 0x8c5006f8UL
#define TG_MESSAGES_GET_DIALOG_UNREAD_MARKS_CONSTRUCTOR 0x21202222UL
#define TG_MESSAGES_GET_DIALOG_FILTERS_CONSTRUCTOR 0xefd48c89UL
#define TG_MESSAGES_DIALOG_FILTERS_CONSTRUCTOR 0x2ad93719UL
#define TG_DIALOG_FILTER_CONSTRUCTOR 0xaa472651UL
#define TG_DIALOG_FILTER_DEFAULT_CONSTRUCTOR 0x363293aeUL
#define TG_DIALOG_FILTER_CHATLIST_CONSTRUCTOR 0x96537bd7UL
#define TG_TEXT_WITH_ENTITIES_CONSTRUCTOR 0x751f3146UL
#define TG_INPUT_PEER_EMPTY_CONSTRUCTOR_F 0x7f3b18eaUL
#define TG_INPUT_PEER_SELF_CONSTRUCTOR_F 0x7da07ec9UL
#define TG_INPUT_PEER_CHAT_CONSTRUCTOR_F 0x35a95cb9UL
#define TG_INPUT_PEER_USER_CONSTRUCTOR_F 0xdde8a54cUL
#define TG_INPUT_PEER_CHANNEL_CONSTRUCTOR_F 0x27bcbbfcUL
#define TG_INPUT_PEER_USER_FROM_MESSAGE_CONSTRUCTOR_F 0xa87b0a1cUL
#define TG_INPUT_PEER_CHANNEL_FROM_MESSAGE_CONSTRUCTOR_F 0xbd2a0840UL
#define TG_MESSAGES_SAVE_DRAFT_CONSTRUCTOR 0x54ae308eUL
#define TG_MESSAGES_UPDATE_PINNED_MESSAGE_CONSTRUCTOR 0xd2aaf7ecUL
#define TG_MESSAGES_GET_UNREAD_MENTIONS_CONSTRUCTOR 0xf107e790UL
#define TG_MESSAGES_READ_MESSAGE_CONTENTS_CONSTRUCTOR 0x36a73f77UL
#define TG_CHANNELS_READ_MESSAGE_CONTENTS_CONSTRUCTOR 0xeab5dc38UL
#define TG_ACCOUNT_UPDATE_NOTIFY_SETTINGS_CONSTRUCTOR 0x84be5b93UL
#define TG_ACCOUNT_GET_NOTIFY_SETTINGS_CONSTRUCTOR 0x12b3ad31UL
#define TG_INPUT_NOTIFY_PEER_CONSTRUCTOR 0xb8bc5b0cUL
#define TG_INPUT_PEER_NOTIFY_SETTINGS_CONSTRUCTOR 0xcacb6ae2UL
#define TG_NOTIFY_PEER_CONSTRUCTOR 0x9fd40bd8UL
#define TG_MESSAGES_GET_ALL_DRAFTS_CONSTRUCTOR 0x6a3f8d65UL
#define TG_MESSAGES_DELETE_HISTORY_CONSTRUCTOR 0xb08f922aUL
#define TG_MESSAGES_DELETE_CHAT_USER_CONSTRUCTOR 0xa2185cabUL
#define TG_CHANNELS_LEAVE_CHANNEL_CONSTRUCTOR 0xf836aa95UL
#define TG_DIALOG_PEER_CONSTRUCTOR 0xe56dbf05UL
#define TG_DIALOG_PEER_FOLDER_CONSTRUCTOR 0x514519e2UL
#define TG_MESSAGES_AFFECTED_HISTORY_CONSTRUCTOR 0xb45c69d1UL
#define TG_INPUT_FOLDER_PEER_CONSTRUCTOR 0xfbd2c296UL
#define TG_INPUT_MESSAGES_FILTER_EMPTY_CONSTRUCTOR 0x57e2f66cUL
#define TG_INPUT_MESSAGES_FILTER_PINNED_CONSTRUCTOR 0x1bb00451UL
#define TG_INPUT_MESSAGES_FILTER_DOCUMENT_CONSTRUCTOR 0x9eddf188UL
#define TG_MESSAGES_SEND_MESSAGE_CONSTRUCTOR 0xfe05dc9aUL
/* messages.forwardMessages#978928ca at layer 214, verified against the
   official TDLib schema revision that declares MTPROTO_LAYER = 214. */
#define TG_MESSAGES_FORWARD_MESSAGES_CONSTRUCTOR 0x978928caUL
/* inputReplyToMessage, layer 214 -- verified on core.telegram.org/constructor/
   inputReplyToMessage (current schema page self-reports Layer 214). For a plain
   reply we serialize flags=0 + reply_to_msg_id only, so the newest fields
   (monoforum/todo/quote) never hit the wire; only this 4-byte ctor id matters,
   and a wrong id surfaces as a visible RPC error (non-destructive). */
#define TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR 0x869fbe10UL
/* edit/delete (layer 214, hashes verified on core.telegram.org/method/...):
   messages.editMessage#dfd14005 flags:# ... peer:InputPeer id:int message:flags.11?string ...
   messages.deleteMessages#e58e95d2 flags:# revoke:flags.0?true id:Vector<int>
   channels.deleteMessages#84c1fd4e channel:InputChannel id:Vector<int> */
#define TG_MESSAGES_EDIT_MESSAGE_CONSTRUCTOR 0xdfd14005UL
#define TG_MESSAGES_DELETE_MESSAGES_CONSTRUCTOR 0xe58e95d2UL
#define TG_CHANNELS_DELETE_MESSAGES_CONSTRUCTOR 0x84c1fd4eUL
#define TG_MESSAGES_EDIT_MESSAGE_FLAG_MESSAGE 0x800UL /* flags.11 = message present */
#define TG_CONTACTS_RESOLVE_USERNAME_CONSTRUCTOR 0xf93ccba3UL
#define TG_CONTACTS_RESOLVE_USERNAME_FLAGS_CONSTRUCTOR 0x725afbbcUL
#define TG_CONTACTS_SEARCH_CONSTRUCTOR 0x11f812d8UL
#define TG_INPUT_PEER_EMPTY_CONSTRUCTOR 0x7f3b18eaUL
#define TG_INPUT_PEER_SELF_CONSTRUCTOR 0x7da07ec9UL
#define TG_INPUT_PEER_USER_CONSTRUCTOR 0xdde8a54cUL
#define TG_INPUT_PEER_SELF_CONSTRUCTOR 0x7da07ec9UL /* layer-214 verified */
#define TG_INPUT_PEER_CHAT_CONSTRUCTOR 0x35a95cb9UL
#define TG_INPUT_PEER_CHANNEL_CONSTRUCTOR 0x27bcbbfcUL
/* channels.getParticipants(channelParticipantsRecent) -- resolve a supergroup
   member id->name for the typing indicator (TL layer 214, verified on
   core.telegram.org). */
#define TG_CHANNELS_GET_PARTICIPANTS_CONSTRUCTOR 0x77ced9d0UL
#define TG_INPUT_CHANNEL_CONSTRUCTOR 0xf35aec28UL
#define TG_CHANNEL_PARTICIPANTS_RECENT_CONSTRUCTOR 0xde3f3c79UL
#define TG_PEER_USER_CONSTRUCTOR 0x59511722UL
#define TG_PEER_CHAT_CONSTRUCTOR 0x36c6019aUL
#define TG_PEER_CHANNEL_CONSTRUCTOR 0xa2a5371eUL
/* updateReadHistoryOutbox#2f2f21bf peer:Peer max_id:int pts:int pts_count:int
   (layer 214, verified on core.telegram.org/constructor/updateReadHistoryOutbox)
   -- the peer read OUR messages up to max_id; used for real-time read receipts. */
#define TG_UPDATE_READ_HISTORY_OUTBOX_CONSTRUCTOR 0x2f2f21bfUL
#define TG_DIALOG_CONSTRUCTOR 0xd58a08c6UL
#define TG_DIALOG_FOLDER_CONSTRUCTOR 0x71bd134cUL
#define TG_FOLDER_CONSTRUCTOR 0xff544e65UL
#define TG_CHAT_PHOTO_EMPTY_CONSTRUCTOR 0x37c1011cUL
#define TG_CHAT_PHOTO_CONSTRUCTOR 0x1c6e1c11UL
#define TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR 0x99622c0cUL
#define TG_NOTIFICATION_SOUND_DEFAULT_CONSTRUCTOR 0x97e8bebeUL
#define TG_NOTIFICATION_SOUND_NONE_CONSTRUCTOR 0x6f0c34dfUL
#define TG_NOTIFICATION_SOUND_LOCAL_CONSTRUCTOR 0x830b9ae4UL
#define TG_NOTIFICATION_SOUND_RINGTONE_CONSTRUCTOR 0xff6c8049UL
#define TG_DRAFT_MESSAGE_EMPTY_CONSTRUCTOR 0x1b0c841aUL
#define TG_DRAFT_MESSAGE_CONSTRUCTOR 0x96eaa5ebUL
#define TG_MSGS_ACK_CONSTRUCTOR 0x62d6b459UL
#define TG_UPDATES_GET_STATE_CONSTRUCTOR 0xedd4882aUL
#define TG_UPDATES_STATE_CONSTRUCTOR 0xa56c2a3eUL
#define TG_UPDATES_GET_DIFFERENCE_CONSTRUCTOR 0x19c2f763UL
#define TG_UPDATES_DIFFERENCE_EMPTY_CONSTRUCTOR 0x5d75a138UL
#define TG_UPDATES_DIFFERENCE_CONSTRUCTOR 0x00f49ca0UL
#define TG_UPDATES_DIFFERENCE_SLICE_CONSTRUCTOR 0xa8fb1981UL
#define TG_UPDATES_DIFFERENCE_TOO_LONG_CONSTRUCTOR 0x4afe8f6dUL
#define TG_VECTOR_CONSTRUCTOR 0x1cb5c415UL
#define TG_RPC_RESULT_CONSTRUCTOR 0xf35c6d01UL
#define TG_RPC_ERROR_CONSTRUCTOR 0x2144ca19UL
#define TG_BAD_MSG_NOTIFICATION_CONSTRUCTOR 0xa7eff811UL
#define TG_BAD_SERVER_SALT_CONSTRUCTOR 0xedab447bUL
#define TG_AUTH_SENT_CODE_CONSTRUCTOR 0x5e002502UL
#define TG_AUTH_SENT_CODE_SUCCESS_CONSTRUCTOR 0x2390fe44UL
#define TG_AUTH_SENT_CODE_PAYMENT_REQUIRED_CONSTRUCTOR 0xd7a2fcf9UL
#define TG_AUTH_AUTHORIZATION_CONSTRUCTOR 0x2ea2c0d4UL
#define TG_AUTH_LOG_OUT_CONSTRUCTOR 0x3e72ba19UL
#define TG_AUTH_AUTHORIZATION_SIGNUP_REQUIRED_CONSTRUCTOR 0x44747e9aUL
#define TG_CONFIG_CONSTRUCTOR 0xcc1a241eUL
#define TG_ACCOUNT_PASSWORD_CONSTRUCTOR 0x957b50fbUL
#define TG_PASSWORD_KDF_ALGO_SRP_CONSTRUCTOR 0x3a912d4aUL
#define TG_USER_CONSTRUCTOR 0x020b1422UL
/* https://core.telegram.org/schema: userEmpty#d3bc4b7a id:long = User. */
#define TG_USER_EMPTY_CONSTRUCTOR 0xd3bc4b7aUL
#define TG_CHAT_EMPTY_CONSTRUCTOR 0x29562865UL
#define TG_CHAT_CONSTRUCTOR 0x41cbf256UL
#define TG_CHAT_FORBIDDEN_CONSTRUCTOR 0x6592a1a7UL
#define TG_CHANNEL_CONSTRUCTOR 0xfe685355UL
#define TG_CHANNEL_FORBIDDEN_CONSTRUCTOR 0x17d493d5UL
#define TG_MESSAGE_EMPTY_CONSTRUCTOR 0x90a6ca84UL
#define TG_MESSAGE_CONSTRUCTOR 0x9815cec8UL
#define TG_MESSAGE_SERVICE_CONSTRUCTOR 0x7a800e0aUL
/* MessageAction, layer 214 (TDLib telegram_api.tl at its "Update layer to
   214" commit 9581c74309): the actions a service message is read through to
   its end. The rest get a generic line, and the history walk resyncs past
   them as it does past a media tail. */
#define TG_ACTION_EMPTY 0xb6aef7b0UL
#define TG_ACTION_CHAT_CREATE 0xbd47cbadUL
#define TG_ACTION_CHAT_EDIT_TITLE 0xb5a1ce5aUL
#define TG_ACTION_CHAT_EDIT_PHOTO 0x7fcb13a8UL
#define TG_ACTION_CHAT_DELETE_PHOTO 0x95e3fbefUL
#define TG_ACTION_CHAT_ADD_USER 0x15cefd00UL
#define TG_ACTION_CHAT_DELETE_USER 0xa43f30ccUL
#define TG_ACTION_CHAT_JOINED_BY_LINK 0x031224c3UL
#define TG_ACTION_CHANNEL_CREATE 0x95d2ac92UL
#define TG_ACTION_CHAT_MIGRATE_TO 0xe1037f92UL
#define TG_ACTION_CHANNEL_MIGRATE_FROM 0xea3948e9UL
#define TG_ACTION_PIN_MESSAGE 0x94bd38edUL
#define TG_ACTION_HISTORY_CLEAR 0x9fbab604UL
#define TG_ACTION_GAME_SCORE 0x92a72876UL
#define TG_ACTION_PAYMENT_SENT_ME 0xffa00cccUL
#define TG_ACTION_PAYMENT_SENT 0xc624b16eUL
#define TG_ACTION_PHONE_CALL 0x80e11a7fUL
#define TG_ACTION_SCREENSHOT_TAKEN 0x4792929bUL
#define TG_ACTION_CUSTOM 0xfae69f56UL
#define TG_ACTION_BOT_ALLOWED 0xc516d679UL
#define TG_ACTION_CONTACT_SIGN_UP 0xf3f25f76UL
#define TG_ACTION_GROUP_CALL 0x7a0d7f42UL
#define TG_ACTION_INVITE_TO_GROUP_CALL 0x502f92f7UL
#define TG_ACTION_SET_MESSAGES_TTL 0x3c134d7bUL
#define TG_ACTION_GROUP_CALL_SCHEDULED 0xb3a07661UL
#define TG_ACTION_SET_CHAT_THEME 0xb91bbd3aUL
#define TG_ACTION_CHAT_JOINED_BY_REQUEST 0xebbca3cbUL
#define TG_ACTION_WEB_VIEW_DATA_SENT_ME 0x47dd8079UL
#define TG_ACTION_WEB_VIEW_DATA_SENT 0xb4c38cb5UL
#define TG_ACTION_GIFT_PREMIUM 0x6c6274faUL
#define TG_ACTION_TOPIC_CREATE 0x0d999256UL
#define TG_ACTION_TOPIC_EDIT 0xc0944820UL
#define TG_ACTION_SUGGEST_PROFILE_PHOTO 0x57de635eUL
#define TG_ACTION_SET_CHAT_WALLPAPER 0x5060a3f4UL
#define TG_ACTION_GIFT_CODE 0x56d03994UL
#define TG_ACTION_GIVEAWAY_LAUNCH 0xa80f51e4UL
#define TG_ACTION_GIVEAWAY_RESULTS 0x87e2f155UL
#define TG_ACTION_BOOST_APPLY 0xcc02aa6dUL
#define TG_ACTION_PAYMENT_REFUNDED 0x41b3e202UL
#define TG_ACTION_GIFT_STARS 0x45d5b021UL
#define TG_ACTION_PRIZE_STARS 0xb00c47a2UL
#define TG_ACTION_STAR_GIFT 0xf24de7faUL
#define TG_ACTION_STAR_GIFT_UNIQUE 0x34f762f3UL
#define TG_ACTION_CONFERENCE_CALL 0x2ffe2f7aUL
#define TG_ACTION_TODO_COMPLETIONS 0xcc7c5c89UL
#define TG_ACTION_TODO_APPEND_TASKS 0xc7edbc83UL
#define TG_ACTION_GIFT_TON 0xa8a3c699UL
#define TG_INPUT_GROUP_CALL 0xd8aa840fUL
#define TG_INPUT_GROUP_CALL_SLUG 0xfe06823fUL
#define TG_INPUT_GROUP_CALL_INVITE_MESSAGE 0x8c10603fUL
#define TG_CALL_DISCARD_MISSED 0x85e42301UL
#define TG_CALL_DISCARD_DISCONNECT 0xe095c1a0UL
#define TG_CALL_DISCARD_HANGUP 0x57adc690UL
#define TG_CALL_DISCARD_BUSY 0xfaf7e8c9UL
#define TG_CALL_DISCARD_MIGRATE_CONFERENCE 0x9fbbf1f7UL
#define TG_MESSAGE_FWD_HEADER_CONSTRUCTOR 0x4e4df4bbUL
#define TG_MESSAGE_REPLY_HEADER_CONSTRUCTOR 0x6917560bUL
#define TG_MESSAGE_REPLIES_CONSTRUCTOR 0x83d60fc2UL
#define TG_MESSAGE_REACTIONS_CONSTRUCTOR 0x0a339f0bUL
#define TG_REACTION_COUNT_CONSTRUCTOR 0xa3d1cb80UL
#define TG_MESSAGES_DIALOGS_CONSTRUCTOR 0x15ba6c40UL
#define TG_MESSAGES_DIALOGS_SLICE_CONSTRUCTOR 0x71e094f3UL
#define TG_MESSAGES_DIALOGS_NOT_MODIFIED_CONSTRUCTOR 0xf0e3e596UL
#define TG_MESSAGES_MESSAGES_CONSTRUCTOR 0x8c718e87UL
#define TG_MESSAGES_MESSAGES_SLICE_CONSTRUCTOR 0x762b263dUL
#define TG_MESSAGES_CHANNEL_MESSAGES_CONSTRUCTOR 0xc776ba4eUL
#define TG_MESSAGES_MESSAGES_NOT_MODIFIED_CONSTRUCTOR 0x74535f21UL
#define TG_CONTACTS_RESOLVED_PEER_CONSTRUCTOR 0x7f077ad9UL
#define TG_CONTACTS_FOUND_CONSTRUCTOR 0xb3134d9dUL
#define TG_UPDATE_SHORT_SENT_MESSAGE_CONSTRUCTOR 0x9015e101UL

static unsigned long tg_read_u32_le(const unsigned char *p)
{
    return ((unsigned long)p[0]) |
           (((unsigned long)p[1]) << 8) |
           (((unsigned long)p[2]) << 16) |
           (((unsigned long)p[3]) << 24);
}

static tg_mtproto_tl_status tg_write_input_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);

static tg_mtproto_tl_status tg_write_string(tg_mtproto_tl_writer *writer,
                                            const char *text)
{
    if (text == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_mtproto_tl_write_bytes(writer, (const unsigned char *)text,
                                     (unsigned long)strlen(text));
}

/* Copies a TL string, cut to the buffer when it is longer. The cut falls on a
   character boundary: half a UTF-8 sequence at the end used to show as a
   stray letter ("\xc3" is an A with a tilde in Latin-1). *was_cut, when
   given, says whether anything was left out. */
static tg_mtproto_tl_status tg_read_string_copy_cut(
    tg_mtproto_tl_reader *reader,
    char *buffer,
    unsigned long buffer_size,
    int *was_cut)
{
    const unsigned char *bytes;
    unsigned long length;
    unsigned long copy_length;
    unsigned int back;
    tg_mtproto_tl_status status;

    if (was_cut != 0) {
        *was_cut = 0;
    }
    if (buffer == 0 || buffer_size == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    buffer[0] = '\0';
    status = tg_mtproto_tl_read_bytes(reader, &bytes, &length);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    copy_length = length;
    if (copy_length >= buffer_size) {
        copy_length = buffer_size - 1UL;
        /* bytes[copy_length] is the first byte left out: while it continues
           a sequence, the sequence started inside the copy, so leave its
           start out too (three steps at most in valid UTF-8) */
        for (back = 0U; back < 3U && copy_length > 0UL &&
                        (bytes[copy_length] & 0xC0U) == 0x80U;
             ++back) {
            --copy_length;
        }
        if (was_cut != 0) {
            *was_cut = 1;
        }
    }
    memcpy(buffer, bytes, (size_t)copy_length);
    buffer[copy_length] = '\0';
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_read_string_copy(tg_mtproto_tl_reader *reader,
                                                char *buffer,
                                                unsigned long buffer_size)
{
    return tg_read_string_copy_cut(reader, buffer, buffer_size, 0);
}

static tg_mtproto_tl_status tg_read_bytes_copy(
    tg_mtproto_tl_reader *reader,
    unsigned char *buffer,
    unsigned long buffer_size,
    unsigned long *decoded_length)
{
    const unsigned char *bytes;
    unsigned long length;
    tg_mtproto_tl_status status;

    if (buffer == 0 || decoded_length == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_read_bytes(reader, &bytes, &length);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if (length > buffer_size) {
        return TG_MTPROTO_TL_BUFFER_TOO_SMALL;
    }
    if (length > 0UL) {
        memcpy(buffer, bytes, (size_t)length);
    }
    *decoded_length = length;
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_string(tg_mtproto_tl_reader *reader)
{
    const unsigned char *bytes;
    unsigned long length;

    return tg_mtproto_tl_read_bytes(reader, &bytes, &length);
}

static tg_mtproto_tl_status tg_skip_auth_sent_code_type(
    tg_mtproto_tl_reader *reader,
    unsigned long *type_constructor,
    unsigned long *type_length,
    int *has_type_length)
{
    unsigned long constructor;
    unsigned long flags;
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_read_u32(reader, &constructor);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if (type_constructor != 0) {
        *type_constructor = constructor;
    }
    if (type_length != 0) {
        *type_length = 0UL;
    }
    if (has_type_length != 0) {
        *has_type_length = 0;
    }

    switch (constructor) {
    case 0x3dbb5986UL: /* auth.sentCodeTypeApp */
    case 0xc000bba2UL: /* auth.sentCodeTypeSms */
    case 0x5353e5a7UL: /* auth.sentCodeTypeCall */
        status = tg_mtproto_tl_read_u32(reader, &flags);
        if (status == TG_MTPROTO_TL_OK) {
            if (type_length != 0) {
                *type_length = flags;
            }
            if (has_type_length != 0) {
                *has_type_length = 1;
            }
        }
        return status;
    case 0xab03c6d9UL: /* auth.sentCodeTypeFlashCall */
        return tg_skip_string(reader);
    case 0x82006484UL: /* auth.sentCodeTypeMissedCall */
    case 0xd9565c39UL: /* auth.sentCodeTypeFragmentSms */
        status = tg_skip_string(reader);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u32(reader, &flags);
        }
        if (status == TG_MTPROTO_TL_OK) {
            if (type_length != 0) {
                *type_length = flags;
            }
            if (has_type_length != 0) {
                *has_type_length = 1;
            }
        }
        return status;
    case 0xf450f59bUL: /* auth.sentCodeTypeEmailCode */
        status = tg_mtproto_tl_read_u32(reader, &flags);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_skip_string(reader);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u32(reader, &constructor);
        }
        if (status == TG_MTPROTO_TL_OK) {
            if (type_length != 0) {
                *type_length = constructor;
            }
            if (has_type_length != 0) {
                *has_type_length = 1;
            }
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 8UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &constructor);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 16UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &constructor);
        }
        return status;
    case 0xa5491deaUL: /* auth.sentCodeTypeSetUpEmailRequired */
        return tg_mtproto_tl_read_u32(reader, &flags);
    case 0x009fd736UL: /* auth.sentCodeTypeFirebaseSms */
        status = tg_mtproto_tl_read_u32(reader, &flags);
        if (status == TG_MTPROTO_TL_OK && (flags & 1UL) != 0UL) {
            status = tg_skip_string(reader);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 4UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &constructor);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 4UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &constructor);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 4UL) != 0UL) {
            status = tg_skip_string(reader);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 2UL) != 0UL) {
            status = tg_skip_string(reader);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 2UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &constructor);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u32(reader, &constructor);
        }
        if (status == TG_MTPROTO_TL_OK) {
            if (type_length != 0) {
                *type_length = constructor;
            }
            if (has_type_length != 0) {
                *has_type_length = 1;
            }
        }
        return status;
    case 0xa416ac81UL: /* auth.sentCodeTypeSmsWord */
    case 0xb37794afUL: /* auth.sentCodeTypeSmsPhrase */
        status = tg_mtproto_tl_read_u32(reader, &flags);
        if (status == TG_MTPROTO_TL_OK && (flags & 1UL) != 0UL) {
            status = tg_skip_string(reader);
        }
        return status;
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

tg_mtproto_tl_status tg_mtproto_build_invoke_with_layer(
    tg_mtproto_tl_writer *writer,
    unsigned long layer,
    const unsigned char *query,
    unsigned long query_length)
{
    tg_mtproto_tl_status status;

    if (query == 0 && query_length > 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_INVOKE_WITH_LAYER_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, layer);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_raw(writer, query, query_length);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_invoke_without_updates(
    tg_mtproto_tl_writer *writer,
    const unsigned char *query,
    unsigned long query_length)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || query == 0 || query_length == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_INVOKE_WITHOUT_UPDATES_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_raw(writer, query, query_length);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_init_connection(
    tg_mtproto_tl_writer *writer,
    unsigned long api_id,
    const char *device_model,
    const char *system_version,
    const char *app_version,
    const char *lang_code,
    const unsigned char *query,
    unsigned long query_length)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || device_model == 0 || system_version == 0 ||
        app_version == 0 || lang_code == 0 ||
        (query == 0 && query_length > 0UL) ||
        device_model[0] == '\0' || system_version[0] == '\0' ||
        app_version[0] == '\0' || lang_code[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_INIT_CONNECTION_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, api_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, device_model);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, system_version);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, app_version);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, TG_MTPROTO_SYSTEM_LANG_CODE);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, "");
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, lang_code);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_raw(writer, query, query_length);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_auth_send_code(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    unsigned long api_id,
    const char *api_hash)
{
    return tg_mtproto_build_auth_send_code_tokens(writer, phone_number,
                                                  api_id, api_hash, 0, 0,
                                                  0UL);
}

/* auth.sendCode with the future auth tokens this computer was given
   (codeSettings#ad253d78, logout_tokens:flags.6?Vector<bytes>). A token
   that matches the account lets Telegram answer auth.sentCodeSuccess, or
   SESSION_PASSWORD_NEEDED with a cloud password, and send no code at all
   (core.telegram.org/api/auth, "future auth tokens"). */
tg_mtproto_tl_status tg_mtproto_build_auth_send_code_tokens(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    unsigned long api_id,
    const char *api_hash,
    const unsigned char *const *tokens,
    const unsigned long *token_lengths,
    unsigned long token_count)
{
    tg_mtproto_tl_status status;
    unsigned long i;

    if (writer == 0 || phone_number == 0 || api_hash == 0 ||
        phone_number[0] == '\0' || api_hash[0] == '\0' ||
        (token_count > 0UL && (tokens == 0 || token_lengths == 0))) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_AUTH_SEND_CODE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_number);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, api_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, api_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_CODE_SETTINGS_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         token_count > 0UL ? (1UL << 6) : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK && token_count > 0UL) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, token_count);
        }
        for (i = 0UL; i < token_count && status == TG_MTPROTO_TL_OK; ++i) {
            status = tg_mtproto_tl_write_bytes(writer, tokens[i],
                                               token_lengths[i]);
        }
    }
    return status;
}

/* auth.authorization#2ea2c0d4 flags:# setup_password_required:flags.1?true
   otherwise_relogin_days:flags.1?int tmp_sessions:flags.0?int
   future_auth_token:flags.2?bytes user:User, read from just after its
   constructor: the token, when Telegram gave one, else a length of 0. */
tg_mtproto_tl_status tg_mtproto_parse_future_auth_token(
    const unsigned char *body,
    unsigned long body_length,
    unsigned char *out,
    unsigned long out_size,
    unsigned long *out_length)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_tl_status status;
    unsigned long flags;
    unsigned long skip;
    const unsigned char *bytes;
    unsigned long length;

    if (body == 0 || out == 0 || out_length == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    *out_length = 0UL;
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    status = tg_mtproto_tl_read_u32(&reader, &flags);
    if (status == TG_MTPROTO_TL_OK && (flags & (1UL << 1)) != 0UL) {
        status = tg_mtproto_tl_read_u32(&reader, &skip); /* relogin days */
    }
    if (status == TG_MTPROTO_TL_OK && (flags & 1UL) != 0UL) {
        status = tg_mtproto_tl_read_u32(&reader, &skip); /* tmp_sessions */
    }
    if (status != TG_MTPROTO_TL_OK || (flags & (1UL << 2)) == 0UL) {
        return status;
    }
    status = tg_mtproto_tl_read_bytes(&reader, &bytes, &length);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if (length == 0UL || length > out_size) {
        *out_length = length; /* how long it was, for the log */
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memcpy(out, bytes, (size_t)length);
    *out_length = length;
    return TG_MTPROTO_TL_OK;
}

/* auth.logOut#3e72ba19 = auth.LoggedOut. */
tg_mtproto_tl_status tg_mtproto_build_auth_log_out(
    tg_mtproto_tl_writer *writer)
{
    return tg_mtproto_tl_write_u32(writer, TG_AUTH_LOG_OUT_CONSTRUCTOR);
}

/* auth.loggedOut#c3a2835f flags:# future_auth_token:flags.0?bytes: the
   token, from the body after the constructor; *out_length 0 when Telegram
   gave none. */
tg_mtproto_tl_status tg_mtproto_parse_logged_out_token(
    const unsigned char *body,
    unsigned long body_length,
    unsigned char *out,
    unsigned long out_size,
    unsigned long *out_length)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_tl_status status;
    unsigned long flags;
    const unsigned char *bytes;
    unsigned long length;

    if (body == 0 || out == 0 || out_length == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    *out_length = 0UL;
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    status = tg_mtproto_tl_read_u32(&reader, &flags);
    if (status != TG_MTPROTO_TL_OK || (flags & 1UL) == 0UL) {
        return status;
    }
    status = tg_mtproto_tl_read_bytes(&reader, &bytes, &length);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if (length == 0UL || length > out_size) {
        *out_length = length; /* how long it was, for the log */
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memcpy(out, bytes, (size_t)length);
    *out_length = length;
    return TG_MTPROTO_TL_OK;
}

/* auth.resendCode#cae47523 flags:# phone_number:string phone_code_hash:string
   reason:flags.0?string = auth.SentCode (core.telegram.org, 2026-09-10). The
   reason is for device-integrity failures on phones; we never set it. */
tg_mtproto_tl_status tg_mtproto_build_auth_resend_code(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    const char *phone_code_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || phone_number == 0 || phone_code_hash == 0 ||
        phone_number[0] == '\0' || phone_code_hash[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_AUTH_RESEND_CODE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags: no reason */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_number);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_code_hash);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_auth_sign_in(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    const char *phone_code_hash,
    const char *phone_code)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || phone_number == 0 || phone_code_hash == 0 ||
        phone_code == 0 || phone_number[0] == '\0' ||
        phone_code_hash[0] == '\0' || phone_code[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_AUTH_SIGN_IN_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_number);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_code_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_code);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_auth_sign_up(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    const char *phone_code_hash,
    const char *first_name,
    const char *last_name)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || phone_number == 0 || phone_code_hash == 0 ||
        first_name == 0 || last_name == 0 || phone_number[0] == '\0' ||
        phone_code_hash[0] == '\0' || first_name[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_AUTH_SIGN_UP_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_number);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, phone_code_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, first_name);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, last_name);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_input_check_password_empty(
    tg_mtproto_tl_writer *writer)
{
    return tg_mtproto_tl_write_u32(
        writer, TG_INPUT_CHECK_PASSWORD_EMPTY_CONSTRUCTOR);
}

tg_mtproto_tl_status tg_mtproto_build_input_check_password_srp(
    tg_mtproto_tl_writer *writer,
    unsigned long srp_id_hi,
    unsigned long srp_id_lo,
    const unsigned char *a,
    unsigned long a_length,
    const unsigned char m1[TG_MTPROTO_SHA256_LENGTH])
{
    tg_mtproto_tl_status status;

    if (writer == 0 || a == 0 || m1 == 0 || a_length == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_INPUT_CHECK_PASSWORD_SRP_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, srp_id_hi, srp_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, a, a_length);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, m1,
                                           TG_MTPROTO_SHA256_LENGTH);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_auth_check_password_empty(
    tg_mtproto_tl_writer *writer)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_AUTH_CHECK_PASSWORD_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_build_input_check_password_empty(writer);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_auth_check_password_srp(
    tg_mtproto_tl_writer *writer,
    unsigned long srp_id_hi,
    unsigned long srp_id_lo,
    const unsigned char *a,
    unsigned long a_length,
    const unsigned char m1[TG_MTPROTO_SHA256_LENGTH])
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_AUTH_CHECK_PASSWORD_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_build_input_check_password_srp(
            writer, srp_id_hi, srp_id_lo, a, a_length, m1);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_help_get_config(
    tg_mtproto_tl_writer *writer)
{
    return tg_mtproto_tl_write_u32(writer, TG_HELP_GET_CONFIG_CONSTRUCTOR);
}

tg_mtproto_tl_status tg_mtproto_build_account_get_password(
    tg_mtproto_tl_writer *writer)
{
    return tg_mtproto_tl_write_u32(writer, TG_ACCOUNT_GET_PASSWORD_CONSTRUCTOR);
}

/* account.updateStatus#6628562c offline:Bool = Bool (core.telegram.org,
   layer 225, checked 2026-11-15): online with boolFalse, offline with
   boolTrue. Telegram sends "is typing" only to an account that is online. */
tg_mtproto_tl_status tg_mtproto_build_account_update_status(
    tg_mtproto_tl_writer *writer, int offline)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(writer, 0x6628562cUL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offline ? 0x997275b5UL
                                                         : 0xbc799737UL);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_users_get_self(
    tg_mtproto_tl_writer *writer)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(writer, TG_USERS_GET_USERS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_USER_SELF_CONSTRUCTOR);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_users_get_user_from_message(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    unsigned long user_id_hi,
    unsigned long user_id_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL ||
        (user_id_hi == 0UL && user_id_lo == 0UL)) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_USERS_GET_USERS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0x1da448e2UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, user_id_hi, user_id_lo);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_updates_get_state(
    tg_mtproto_tl_writer *writer)
{
    return tg_mtproto_tl_write_u32(writer, TG_UPDATES_GET_STATE_CONSTRUCTOR);
}

/*
 * updates.getDifference#19c2f763 flags:# pts:int pts_limit:flags.1?int
 * pts_total_limit:flags.0?int date:int qts:int qts_limit:flags.2?int.
 * pts_total_limit caps how much backlog the server returns in one reply --
 * the knob that makes draining viable on a 1KB/s link.
 */
tg_mtproto_tl_status tg_mtproto_build_updates_get_difference(
    tg_mtproto_tl_writer *writer,
    unsigned long pts,
    unsigned long date,
    unsigned long qts,
    unsigned long pts_total_limit)
{
    tg_mtproto_tl_status status;
    unsigned long flags = pts_total_limit != 0UL ? 0x1UL : 0x0UL;

    status = tg_mtproto_tl_write_u32(writer,
                                     TG_UPDATES_GET_DIFFERENCE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, flags);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, pts);
    }
    if (status == TG_MTPROTO_TL_OK && pts_total_limit != 0UL) {
        status = tg_mtproto_tl_write_u32(writer, pts_total_limit);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, date);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, qts);
    }
    return status;
}

/* Parses updates.state#a56c2a3e pts qts date seq unread_count from an
   rpc-result body (constructor already consumed by the result parser). */
tg_mtproto_tl_status tg_mtproto_parse_updates_state(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_updates_state *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long unread;
    tg_mtproto_tl_status status;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor != TG_UPDATES_STATE_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    status = tg_mtproto_tl_read_u32(&reader, &out->pts);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_read_u32(&reader, &out->qts);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_read_u32(&reader, &out->date);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_read_u32(&reader, &out->seq);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_read_u32(&reader, &unread);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_get_dialogs(
    tg_mtproto_tl_writer *writer,
    unsigned long limit)
{
    return tg_mtproto_build_messages_get_dialogs_page(
        writer, limit, 0UL, 0UL, 0UL, 0UL, 0UL, 0UL, 0);
}

tg_mtproto_tl_status tg_mtproto_build_messages_get_dialogs_page(
    tg_mtproto_tl_writer *writer,
    unsigned long limit,
    unsigned long offset_id,
    unsigned long offset_peer_constructor,
    unsigned long offset_peer_id_hi,
    unsigned long offset_peer_id_lo,
    unsigned long offset_access_hash_hi,
    unsigned long offset_access_hash_lo,
    int offset_has_access_hash)
{
    return tg_mtproto_build_messages_get_dialogs_folder_page(
        writer, 0UL, 0, limit, 0UL, offset_id, offset_peer_constructor,
        offset_peer_id_hi, offset_peer_id_lo, offset_access_hash_hi,
        offset_access_hash_lo, offset_has_access_hash);
}

/* messages.getDialogs#a0f4cb4f flags:# exclude_pinned:flags.0?true
   folder_id:flags.1?int offset_date:int offset_id:int offset_peer:InputPeer
   limit:int hash:long (layer 214 schema, checked 2026-11-10). One page of a
   folder's dialogs: 0 the main list, 1 the Archive. The next page starts
   after a dialog given by the date and id of its top message and its peer;
   without the date the server answers with the first page again. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_dialogs_folder_page(
    tg_mtproto_tl_writer *writer,
    unsigned long folder_id,
    int exclude_pinned,
    unsigned long limit,
    unsigned long offset_date,
    unsigned long offset_id,
    unsigned long offset_peer_constructor,
    unsigned long offset_peer_id_hi,
    unsigned long offset_peer_id_lo,
    unsigned long offset_access_hash_hi,
    unsigned long offset_access_hash_lo,
    int offset_has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_GET_DIALOGS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        /* flags bit1: folder_id present. folder_id 0 = the MAIN folder only,
           so archived chats stay out of the sidebar; 1 = the Archive, read
           on its own. Without the flag the server returns archived dialogs
           mixed in. */
        status = tg_mtproto_tl_write_u32(writer,
                                         exclude_pinned ? 3UL : 2UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, folder_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offset_date);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offset_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        if (offset_id == 0UL || offset_peer_constructor == 0UL) {
            status = tg_mtproto_tl_write_u32(writer,
                                             TG_INPUT_PEER_EMPTY_CONSTRUCTOR);
        } else {
            status = tg_write_input_peer(writer, offset_peer_constructor,
                                         offset_peer_id_hi, offset_peer_id_lo,
                                         offset_access_hash_hi,
                                         offset_access_hash_lo,
                                         offset_has_access_hash);
        }
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_get_history_self(
    tg_mtproto_tl_writer *writer,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_GET_HISTORY_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_PEER_SELF_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_contacts_resolve_username(
    tg_mtproto_tl_writer *writer,
    const char *username)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || username == 0 || username[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_CONTACTS_RESOLVE_USERNAME_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, username);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_contacts_resolve_username_flags(
    tg_mtproto_tl_writer *writer,
    const char *username)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || username == 0 || username[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_CONTACTS_RESOLVE_USERNAME_FLAGS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, username);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_contacts_search(
    tg_mtproto_tl_writer *writer,
    const char *query,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || query == 0 || query[0] == '\0' || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_CONTACTS_SEARCH_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, query);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    return status;
}

static tg_mtproto_tl_status tg_write_input_peer_user(
    tg_mtproto_tl_writer *writer,
    unsigned long user_id_hi,
    unsigned long user_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(writer, TG_INPUT_PEER_USER_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, user_id_hi, user_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi,
                                         access_hash_lo);
    }
    return status;
}

static tg_mtproto_tl_status tg_write_input_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    switch (peer_constructor) {
    case TG_MTPROTO_PEER_SELF_CONSTRUCTOR:
        /* Saved Messages: inputPeerSelf has no fields -- one constructor and
           every caller (history, send, media, files) works unchanged. */
        return tg_mtproto_tl_write_u32(writer,
                                       TG_INPUT_PEER_SELF_CONSTRUCTOR);
    case TG_PEER_USER_CONSTRUCTOR:
        if (!has_access_hash) {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
        return tg_write_input_peer_user(writer, peer_id_hi, peer_id_lo,
                                        access_hash_hi, access_hash_lo);
    case TG_PEER_CHAT_CONSTRUCTOR:
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_PEER_CHAT_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u64(writer, peer_id_hi, peer_id_lo);
        }
        return status;
    case TG_PEER_CHANNEL_CONSTRUCTOR:
        if (!has_access_hash) {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_PEER_CHANNEL_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u64(writer, peer_id_hi, peer_id_lo);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u64(writer, access_hash_hi,
                                             access_hash_lo);
        }
        return status;
    default:
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
}

/* messages.getPeerDialogs#e470bcfd peers:Vector<InputDialogPeer> -- one peer,
   to refresh that chat's read_outbox_max_id (the "seen" cursor) without the
   heavy full getDialogs. Reply is messages.peerDialogs (dialogs vector first). */
tg_mtproto_tl_status tg_mtproto_build_messages_get_peer_dialogs(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_GET_PEER_DIALOGS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL); /* one InputDialogPeer */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_DIALOG_PEER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_get_history_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long offset_id,
    unsigned long limit)
{
    return tg_mtproto_build_messages_get_history_peer_at(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, offset_id, 0L, limit);
}

/* messages.getHistory as its two callers below ask it: the page starts at
   a message (offset_id) or at a moment (offset_date), the first thing left
   out either way, and a negative add_offset brings that many newer
   messages first. */
static tg_mtproto_tl_status tg_build_messages_get_history(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long offset_id,
    unsigned long offset_date,
    long add_offset,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_GET_HISTORY_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* offset_id: with 0 the server pins the newest; the load-older paging
           passes the oldest message currently shown to fetch the page below it. */
        status = tg_mtproto_tl_write_u32(writer, offset_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offset_date);
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* add_offset:int, two's complement on the wire. */
        status = tg_mtproto_tl_write_u32(
            writer, add_offset < 0L
                        ? (unsigned long)(0xFFFFFFFFUL -
                                          (unsigned long)(-(add_offset + 1L)))
                        : (unsigned long)add_offset);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL);
    }
    return status;
}

/* messages.getHistory with add_offset: a negative add_offset with offset_id
   set returns that many messages NEWER than offset_id first, then the older
   ones, so a page can be centred on a message (the jump to a search hit). */
tg_mtproto_tl_status tg_mtproto_build_messages_get_history_peer_at(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long offset_id,
    long add_offset,
    unsigned long limit)
{
    return tg_build_messages_get_history(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, offset_id, 0UL, add_offset, limit);
}

/* The same from a moment of Telegram's clock: messages older than
   offset_date come, and with add_offset -1 and a limit of 1 the one
   message that comes is the first at or after that moment (the jump to a
   date). */
tg_mtproto_tl_status tg_mtproto_build_messages_get_history_peer_dated(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long offset_date,
    long add_offset,
    unsigned long limit)
{
    if (offset_date == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_build_messages_get_history(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, 0UL, offset_date, add_offset,
        limit);
}

/* messages.getPinnedDialogs#d6b94df2 folder_id:int = messages.PeerDialogs
   (TDLib telegram_api.tl, checked 2026-11-08). Only the pinned dialogs, in
   their order: a small reply, unlike a full getDialogs. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_pinned_dialogs(
    tg_mtproto_tl_writer *writer, unsigned long folder_id)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_GET_PINNED_DIALOGS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, folder_id);
    }
    return status;
}

/* messages.toggleDialogPin#a731e257 flags:# pinned:flags.0?true
   peer:InputDialogPeer = Bool (checked as above). */
tg_mtproto_tl_status tg_mtproto_build_messages_toggle_dialog_pin(
    tg_mtproto_tl_writer *writer,
    int pinned,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_TOGGLE_DIALOG_PIN_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, pinned ? 1UL : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_DIALOG_PEER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    return status;
}

/* messages.reorderPinnedDialogs#3b1adf37 flags:# force:flags.0?true
   folder_id:int order:Vector<InputDialogPeer> = Bool (TDLib
   telegram_api.tl, checked 2026-11-20). Writes the request up to the count
   of the vector, without force (a pin left out of the order stays pinned);
   tg_mtproto_build_input_dialog_peer then writes each of the `count`
   peers, in their new order. */
tg_mtproto_tl_status tg_mtproto_build_messages_reorder_pinned_dialogs(
    tg_mtproto_tl_writer *writer, unsigned long folder_id,
    unsigned long count)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_MESSAGES_REORDER_PINNED_DIALOGS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, folder_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, count);
    }
    return status;
}

/* inputDialogPeer#fcaafeb7 peer:InputPeer: one element of a vector of
   InputDialogPeer (the self sentinel writes inputPeerSelf). */
tg_mtproto_tl_status tg_mtproto_build_input_dialog_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_INPUT_DIALOG_PEER_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    return status;
}

/* folders.editPeerFolders#6847d0ab folder_peers:Vector<InputFolderPeer>
   = Updates, with inputFolderPeer#fbd2c296 peer:InputPeer folder_id:int
   (layer 214 schema, checked 2026-11-10). Moves one chat to a folder: 1 the
   Archive, 0 back to the main list. */
tg_mtproto_tl_status tg_mtproto_build_folders_edit_peer_folder(
    tg_mtproto_tl_writer *writer,
    unsigned long folder_id,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_FOLDERS_EDIT_PEER_FOLDERS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_FOLDER_PEER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, folder_id);
    }
    return status;
}

/* inputChannel#f35aec28 channel_id:long access_hash:long. */
static tg_mtproto_tl_status tg_write_input_channel(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, channel_id_hi, channel_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi,
                                         access_hash_lo);
    }
    return status;
}

#if !defined(TG_NO_GUI) /* the window says it; the text client does not */
/* messages.setTyping#58943ee2 flags:# peer:InputPeer
   top_msg_id:flags.0?int action:SendMessageAction = Bool, with
   sendMessageTypingAction#16bf744e (layer 214 schema): the others see
   "is typing..." in that chat for a few seconds. top_msg_id names a
   forum's topic, 0 = none. */
tg_mtproto_tl_status tg_mtproto_build_messages_set_typing(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long top_msg_id)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x58943ee2UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, top_msg_id != 0UL ? 1UL : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK && top_msg_id != 0UL) {
        status = tg_mtproto_tl_write_u32(writer, top_msg_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0x16bf744eUL);
    }
    return status;
}
#endif

/* Marks a chat read up to max_id (layer 214 schema, checked 2026-11-10):
   messages.readHistory#e306d3a peer:InputPeer max_id:int for a private chat
   or a basic group, channels.readHistory#cc104937 channel:InputChannel
   max_id:int for a channel or a supergroup. */
tg_mtproto_tl_status tg_mtproto_build_read_history_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long max_id)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (peer_constructor == TG_PEER_CHANNEL_CONSTRUCTOR) {
        if (!has_access_hash) {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_CHANNELS_READ_HISTORY_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_write_input_channel(writer, peer_id_hi, peer_id_lo,
                                            access_hash_hi, access_hash_lo);
        }
    } else {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_MESSAGES_READ_HISTORY_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                         peer_id_lo, access_hash_hi,
                                         access_hash_lo, has_access_hash);
        }
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, max_id);
    }
    return status;
}

/* messages.markDialogUnread#8c5006f8 flags:# unread:flags.0?true
   parent_peer:flags.1?InputPeer peer:InputDialogPeer = Bool (layer 214
   schema, checked 2026-11-10): sets or clears the "marked as unread" dot. */
tg_mtproto_tl_status tg_mtproto_build_messages_mark_dialog_unread(
    tg_mtproto_tl_writer *writer,
    int unread,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_MESSAGES_MARK_DIALOG_UNREAD_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, unread ? 1UL : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_DIALOG_PEER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    return status;
}

/* messages.getDialogUnreadMarks#21202222 flags:# parent_peer:flags.0?InputPeer
   = Vector<DialogPeer>: the chats marked as unread, a small reply. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_dialog_unread_marks(
    tg_mtproto_tl_writer *writer)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_MESSAGES_GET_DIALOG_UNREAD_MARKS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    return status;
}

static tg_mtproto_tl_status tg_read_vector_count(tg_mtproto_tl_reader *reader,
                                                 unsigned long *count);
static tg_mtproto_tl_status tg_read_peer_ref(tg_mtproto_tl_reader *reader,
                                             tg_mtproto_dialog_peer *peer);

/* messages.saveDraft#54ae308e flags:# no_webpage:flags.1?true
   invert_media:flags.6?true reply_to:flags.4?InputReplyTo peer:InputPeer
   message:string entities:flags.3?Vector<MessageEntity>
   media:flags.5?InputMedia effect:flags.7?long
   suggested_post:flags.8?SuggestedPost = Bool;
   An empty message deletes the draft. The styles set for the text
   (tg_mtproto_send_set_styles) go along as its entities, flags.3, and a
   reply (reply_to != 0) as an inputReplyToMessage, flags.4, written as a
   message's (tg_write_input_reply_to_message). */
static int tg_send_styles_pending(void);
static tg_mtproto_tl_status tg_write_send_styles_vector(
    tg_mtproto_tl_writer *writer);
static tg_mtproto_tl_status tg_read_draft_styles(tg_mtproto_tl_reader *reader,
                                                 char *text,
                                                 unsigned long text_size,
                                                 int cut);
static tg_mtproto_tl_status tg_write_input_reply_to_message(
    tg_mtproto_tl_writer *writer, unsigned long reply_to_msg_id);
static unsigned long tg_send_topic_top(void);

tg_mtproto_tl_status tg_mtproto_build_messages_save_draft(
    tg_mtproto_tl_writer *writer,
    const char *message,
    unsigned long reply_to,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;
    int in_topic = tg_send_topic_top() != 0UL;

    if (writer == 0 || message == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (message[0] == '\0') {
        reply_to = 0UL; /* no text, no draft: its reply goes with it */
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_SAVE_DRAFT_CONSTRUCTOR);
    /* In a forum topic the draft names the topic, as a message sent there
       does: saved, or deleted (an empty text), it is that topic's. */
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer, (message[0] != '\0' && tg_send_styles_pending() ? 8UL
                                                                    : 0UL) |
                        (reply_to != 0UL || in_topic ? 16UL : 0UL));
    }
    if (status == TG_MTPROTO_TL_OK && in_topic) {
        /* a topic's draft: Telegram files it under the topic only when
           top_msg_id names it (seen live: a reply_to_msg_id of the topic
           alone made it the chat's draft, answering the topic's first
           message) */
        unsigned long top = tg_send_topic_top();

        status = tg_mtproto_tl_write_u32(
            writer, TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, 1UL);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer,
                                             reply_to != 0UL ? reply_to : top);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, top);
        }
    } else if (status == TG_MTPROTO_TL_OK && reply_to != 0UL) {
        status = tg_write_input_reply_to_message(writer, reply_to);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, message);
    }
    if (status == TG_MTPROTO_TL_OK && message[0] != '\0' &&
        tg_send_styles_pending()) {
        status = tg_write_send_styles_vector(writer);
    }
    return status;
}

/* messages.getAllDrafts#6a3f8d65 = Updates: one updateDraftMessage for
   every chat that holds a draft. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_all_drafts(
    tg_mtproto_tl_writer *writer)
{
    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_mtproto_tl_write_u32(writer,
                                   TG_MESSAGES_GET_ALL_DRAFTS_CONSTRUCTOR);
}

/* account.updateNotifySettings#84be5b93 peer:InputNotifyPeer
   settings:InputPeerNotifySettings = Bool, for one chat
   (inputNotifyPeer#b8bc5b0c peer:InputPeer) and its mute alone
   (inputPeerNotifySettings#cacb6ae2 flags:# ... mute_until:flags.2?int
   ...): the settings left out keep the value they have. mute_until is a
   Unix time; 0 unmutes, 0x7fffffff is the official clients' "forever". */
tg_mtproto_tl_status tg_mtproto_build_account_update_notify_mute(
    tg_mtproto_tl_writer *writer,
    unsigned long mute_until,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_ACCOUNT_UPDATE_NOTIFY_SETTINGS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_NOTIFY_PEER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer, TG_INPUT_PEER_NOTIFY_SETTINGS_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 4UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, mute_until);
    }
    return status;
}

/* messages.updatePinnedMessage#d2aaf7ec flags:# silent:flags.0?true
   unpin:flags.1?true pm_oneside:flags.2?true peer:InputPeer id:int =
   Updates. Pins the message (silently: the members are not notified, the
   service line still shows) or unpins it. one_side is for a private chat:
   the pin is this account's alone, the other person sees nothing. */
tg_mtproto_tl_status tg_mtproto_build_messages_update_pinned_message(
    tg_mtproto_tl_writer *writer,
    int pin,
    int one_side,
    int silent,
    unsigned long message_id,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_MESSAGES_UPDATE_PINNED_MESSAGE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        /* silent is flags.0, unpin flags.1, pm_oneside flags.2 */
        status = tg_mtproto_tl_write_u32(
            writer, (pin ? (silent ? 1UL : 0UL) : 2UL) |
                        (one_side ? 4UL : 0UL));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    return status;
}

/* messages.getUnreadMentions#f107e790 flags:# peer:InputPeer
   top_msg_id:flags.0?int offset_id:int add_offset:int limit:int max_id:int
   min_id:int = messages.Messages (layer 214 schema). */
tg_mtproto_tl_status tg_mtproto_build_messages_get_unread_mentions(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long offset_id,
    long add_offset,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_MESSAGES_GET_UNREAD_MENTIONS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offset_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* a TL int: two's complement of a negative offset, 32 bits */
        status = tg_mtproto_tl_write_u32(
            writer, (unsigned long)add_offset & 0xffffffffUL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* max_id */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* min_id */
    }
    return status;
}

/* messages.readMessageContents#36a73f77 id:Vector<int> =
   messages.AffectedMessages, and in a channel or a supergroup
   channels.readMessageContents#eab5dc38 channel:InputChannel
   id:Vector<int> = Bool: the mention in this message is read. */
tg_mtproto_tl_status tg_mtproto_build_read_message_contents(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long message_id)
{
    return tg_mtproto_build_read_message_contents_list(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, &message_id, 1UL);
}

/* The same for several messages at once (count of them, none zero). */
tg_mtproto_tl_status tg_mtproto_build_read_message_contents_list(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const unsigned long *message_ids,
    unsigned long count)
{
    tg_mtproto_tl_status status;
    unsigned long i;

    if (writer == 0 || message_ids == 0 || count == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    for (i = 0UL; i < count; ++i) {
        if (message_ids[i] == 0UL) {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
    }
    if (peer_constructor == TG_PEER_CHANNEL_CONSTRUCTOR) {
        status = tg_mtproto_tl_write_u32(
            writer, TG_CHANNELS_READ_MESSAGE_CONTENTS_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_write_input_channel(writer, peer_id_hi, peer_id_lo,
                                            access_hash_hi, access_hash_lo);
        }
    } else {
        status = tg_mtproto_tl_write_u32(
            writer, TG_MESSAGES_READ_MESSAGE_CONTENTS_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, count);
    }
    for (i = 0UL; i < count && status == TG_MTPROTO_TL_OK; ++i) {
        status = tg_mtproto_tl_write_u32(writer, message_ids[i]);
    }
    return status;
}

/* message#9815cec8: an incoming message whose mention of this account is
   not read yet, mentioned:flags.4 and media_unread:flags.5 together. */
int tg_mtproto_message_mention_unread(const tg_mtproto_message_text *message)
{
    return message != 0 && !message->is_out &&
           (message->flags & (1UL << 4)) != 0UL &&
           (message->flags & (1UL << 5)) != 0UL;
}

/* The answers with which Telegram closes a session for good: the key was
   seen in two places at once (AUTH_KEY_DUPLICATED, 406), the session was
   ended from another device (SESSION_REVOKED), or the server no longer
   knows the key (AUTH_KEY_UNREGISTERED, AUTH_KEY_INVALID, SESSION_EXPIRED,
   401). Asking again only brings the same answer: a new login is needed.
   USER_DEACTIVATED is not here: the account itself is gone. */
int tg_mtproto_rpc_error_ends_session(const char *error_message)
{
    static const char *const words[] = {
        "AUTH_KEY_DUPLICATED", "AUTH_KEY_UNREGISTERED", "AUTH_KEY_INVALID",
        "SESSION_REVOKED", "SESSION_EXPIRED"
    };
    unsigned int i;

    if (error_message == 0) {
        return 0;
    }
    for (i = 0U; i < sizeof(words) / sizeof(words[0]); ++i) {
        if (strcmp(error_message, words[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/* account.getNotifySettings#12b3ad31 peer:InputNotifyPeer =
   PeerNotifySettings, for one chat: a small answer, where the chat list
   that also carries it is a large one. */
tg_mtproto_tl_status tg_mtproto_build_account_get_notify_settings(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_ACCOUNT_GET_NOTIFY_SETTINGS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_NOTIFY_PEER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    return status;
}

/* The InputReplyTo of a draft: the message it answers into *reply_to (the
   rest skipped), for what a plain reply, one in a topic or one with an
   unformatted quote carries. Anything else fails, and the draft with it. */
static tg_mtproto_tl_status tg_read_draft_reply_to(
    tg_mtproto_tl_reader *reader, unsigned long *reply_to)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch;

    /* inputReplyToMessage#869fbe10 flags:# reply_to_msg_id:int
       top_msg_id:flags.0?int reply_to_peer_id:flags.1?InputPeer
       quote_text:flags.2?string quote_entities:flags.3?Vector<MessageEntity>
       quote_offset:flags.4?int monoforum_peer_id:flags.5?InputPeer
       todo_item_id:flags.6?int */
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        (flags & ~(1UL | 4UL | 16UL)) != 0UL ||
        tg_mtproto_tl_read_u32(reader, reply_to) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 1UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 4UL) != 0UL && tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 16UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* The same, skipped (a topic's draft, which the window does not show). */
static tg_mtproto_tl_status tg_skip_draft_reply_to(
    tg_mtproto_tl_reader *reader)
{
    unsigned long reply_to;

    return tg_read_draft_reply_to(reader, &reply_to);
}

/* updateDraftMessage#edfc111e flags:# peer:Peer top_msg_id:flags.0?int
   saved_peer_id:flags.1?Peer draft:DraftMessage, the reader just past the
   constructor. Gives the chat and the draft's text: *has_text is 0 when
   the draft was deleted (draftMessageEmpty, or an empty text). A draft of
   a forum topic, one with a reply this client cannot read, or anything
   that does not read as a draft, fails: the caller leaves it alone. The
   date is 0 when formatting or media stand before it. *reply_to (when
   not 0) gets the message the draft answers, 0 for none. */
tg_mtproto_tl_status tg_mtproto_read_update_draft(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_dialog_peer *peer,
    int *has_text,
    char *text,
    unsigned long text_size,
    int *was_cut,
    unsigned long *date,
    unsigned long *reply_to)
{
    unsigned long topic = 0UL;
    tg_mtproto_tl_status status = tg_mtproto_read_update_draft_topic(
        reader, peer, has_text, text, text_size, was_cut, date, reply_to,
        &topic);

    /* this reader's callers keep a whole chat's drafts only */
    return status == TG_MTPROTO_TL_OK && topic != 0UL
               ? TG_MTPROTO_TL_INVALID_DATA : status;
}

/* The same, a forum topic's draft too: *topic_id gets its topic
   (top_msg_id, flags.0), 0 for a whole chat's. A Saved Messages
   sub-chat's draft (saved_peer_id, flags.1) still fails. */
tg_mtproto_tl_status tg_mtproto_read_update_draft_topic(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_dialog_peer *peer,
    int *has_text,
    char *text,
    unsigned long text_size,
    int *was_cut,
    unsigned long *date,
    unsigned long *reply_to,
    unsigned long *topic_id)
{
    unsigned long flags;
    unsigned long constructor;
    unsigned long scratch;
    unsigned long reply = 0UL;
    unsigned long top = 0UL;
    int cut = 0;

    if (reader == 0 || peer == 0 || has_text == 0 || text == 0 ||
        text_size == 0UL || date == 0 || topic_id == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    *has_text = 0;
    *date = 0UL;
    *topic_id = 0UL;
    if (reply_to != 0) {
        *reply_to = 0UL;
    }
    text[0] = '\0';
    if (was_cut != 0) {
        *was_cut = 0;
    }
    memset(peer, 0, sizeof(*peer));
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        (flags & ~1UL) != 0UL || /* a Saved Messages sub-chat's draft */
        tg_read_peer_ref(reader, peer) != TG_MTPROTO_TL_OK ||
        ((flags & 1UL) != 0UL &&
         (tg_mtproto_tl_read_u32(reader, &top) != TG_MTPROTO_TL_OK ||
          top == 0UL)) ||
        tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    *topic_id = top;
    if (constructor == TG_DRAFT_MESSAGE_EMPTY_CONSTRUCTOR) {
        if ((flags & ~1UL) != 0UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 1UL) != 0UL &&
            tg_mtproto_tl_read_u32(reader, date) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != TG_DRAFT_MESSAGE_CONSTRUCTOR ||
        (flags & ~(2UL | 8UL | 16UL | 32UL | 64UL | 128UL | 256UL)) != 0UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 16UL) != 0UL &&
        tg_read_draft_reply_to(reader, &reply) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (reply_to != 0) {
        *reply_to = reply;
    }
    if (tg_read_string_copy_cut(reader, text, text_size, &cut) !=
        TG_MTPROTO_TL_OK) {
        text[0] = '\0';
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (was_cut != 0) {
        *was_cut = cut;
    }
    *has_text = text[0] != '\0';
    if ((flags & 8UL) != 0UL &&
        tg_read_draft_styles(reader, text, text_size, cut) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK; /* the text alone, no date */
    }
    if ((flags & 32UL) == 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) == TG_MTPROTO_TL_OK) {
        *date = scratch;
    }
    return TG_MTPROTO_TL_OK;
}

/* The reply: Vector<DialogPeer>, dialogPeer#e56dbf05 peer:Peer or
   dialogPeerFolder#514519e2 folder_id:int (left out). Fills out->peers with
   the peers and returns OK; a body that is not such a vector is INVALID. */
tg_mtproto_tl_status tg_mtproto_parse_dialog_unread_marks(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_dialog_peer_list *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long count;
    unsigned long i;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        tg_mtproto_dialog_peer peer;
        unsigned long constructor;
        unsigned long scratch;

        memset(&peer, 0, sizeof(peer));
        if (tg_mtproto_tl_read_u32(&reader, &constructor) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (constructor == TG_DIALOG_PEER_FOLDER_CONSTRUCTOR) {
            if (tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            continue;
        }
        if (constructor != TG_DIALOG_PEER_CONSTRUCTOR ||
            tg_read_peer_ref(&reader, &peer) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (out->count < TG_MTPROTO_DIALOG_PEER_MAX) {
            out->peers[out->count++] = peer;
        } else {
            out->truncated = 1;
        }
    }
    return TG_MTPROTO_TL_OK;
}

/* messages.deleteHistory#b08f922a flags:# just_clear:flags.0?true
   revoke:flags.1?true peer:InputPeer max_id:int min_date:flags.2?int
   max_date:flags.3?int = messages.AffectedHistory (layer 214 schema,
   checked 2026-11-10). No flags: the whole history goes for this account
   only, on all its devices, and the chat leaves the dialog list; the other
   side keeps its copy. With revoke (flags.1) the other side of a private
   chat loses it too. A long history takes several calls: the reply's
   offset says whether to call again. */
tg_mtproto_tl_status tg_mtproto_build_messages_delete_history(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    int revoke)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || peer_constructor == TG_PEER_CHANNEL_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT; /* a channel is left instead */
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_DELETE_HISTORY_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, revoke ? 2UL : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* max_id: all */
    }
    return status;
}

/* messages.affectedHistory#b45c69d1 pts:int pts_count:int offset:int: the
   offset left to delete, 0 when the history is gone. OK and *offset = 0 for
   any other reply read as "done". */
tg_mtproto_tl_status tg_mtproto_parse_affected_history_offset(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    unsigned long *offset)
{
    tg_mtproto_tl_reader reader;
    unsigned long scratch;

    if (body == 0 || offset == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    *offset = 0UL;
    if (constructor != TG_MESSAGES_AFFECTED_HISTORY_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, offset) != TG_MTPROTO_TL_OK) {
        *offset = 0UL;
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* Leaving a group or a channel (layer 214 schema, checked 2026-11-10):
   channels.leaveChannel#f836aa95 channel:InputChannel for a channel or a
   supergroup, messages.deleteChatUser#a2185cab flags:#
   revoke_history:flags.0?true chat_id:long user_id:InputUser with
   inputUserSelf#f7c1b13f for a basic group. A private chat cannot be left. */
tg_mtproto_tl_status tg_mtproto_build_leave_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (peer_constructor == TG_PEER_CHANNEL_CONSTRUCTOR) {
        if (!has_access_hash) {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_CHANNELS_LEAVE_CHANNEL_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_write_input_channel(writer, peer_id_hi, peer_id_lo,
                                            access_hash_hi, access_hash_lo);
        }
        return status;
    }
    if (peer_constructor != TG_PEER_CHAT_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_DELETE_CHAT_USER_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, peer_id_hi, peer_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_USER_SELF_CONSTRUCTOR);
    }
    return status;
}

/* messages.search#29ee847a flags:# peer:InputPeer q:string
   from_id:flags.0?InputPeer saved_peer_id:flags.2?InputPeer
   saved_reaction:flags.3?Vector<Reaction> top_msg_id:flags.1?int
   filter:MessagesFilter min_date:int max_date:int offset_id:int
   add_offset:int limit:int max_id:int min_id:int hash:long
   = messages.Messages (TDLib telegram_api.tl, checked 2026-11-08). Text
   search in one chat, newest first, below offset_id when it is set; the
   reply is the same messages.Messages a getHistory returns. */
static tg_mtproto_tl_status tg_build_messages_search(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *query_utf8,
    unsigned long filter_constructor,
    unsigned long offset_id,
    unsigned long limit,
    unsigned long topic_id);

tg_mtproto_tl_status tg_mtproto_build_messages_search_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *query_utf8,
    unsigned long offset_id,
    unsigned long limit)
{
    if (query_utf8 == 0 || query_utf8[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_build_messages_search(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, query_utf8,
        TG_INPUT_MESSAGES_FILTER_EMPTY_CONSTRUCTOR, offset_id, limit, 0UL);
}

tg_mtproto_tl_status tg_mtproto_build_messages_search_peer_topic(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *query_utf8,
    unsigned long offset_id,
    unsigned long limit,
    unsigned long topic_id)
{
    if (query_utf8 == 0 || query_utf8[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_build_messages_search(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, query_utf8,
        TG_INPUT_MESSAGES_FILTER_EMPTY_CONSTRUCTOR, offset_id, limit,
        topic_id);
}

/* The chat's pinned messages, newest pin first: the same search with no
   words and inputMessagesFilterPinned#1bb00451 (layer 214 schema). It
   answers for a private chat, a group and a channel alike, and with
   limit 1 it is the message the official clients show under the header. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_pinned(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long limit)
{
    return tg_build_messages_search(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, "",
        TG_INPUT_MESSAGES_FILTER_PINNED_CONSTRUCTOR, 0UL, limit, 0UL);
}

/* The files of a chat, newest first: the same search with
   inputMessagesFilterDocument#9eddf188 (layer 214 schema) and the words
   given, which may be none. A public channel's files are found this way
   without reading its history. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_documents(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *query_utf8,
    unsigned long limit)
{
    return tg_build_messages_search(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, query_utf8 != 0 ? query_utf8 : "",
        TG_INPUT_MESSAGES_FILTER_DOCUMENT_CONSTRUCTOR, 0UL, limit, 0UL);
}

static tg_mtproto_tl_status tg_build_messages_search(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *query_utf8,
    unsigned long filter_constructor,
    unsigned long offset_id,
    unsigned long limit,
    unsigned long topic_id)
{
    tg_mtproto_tl_status status;
    int k;

    if (writer == 0 || query_utf8 == 0 || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_MESSAGES_SEARCH_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        /* flags: top_msg_id (flags.1) inside a forum topic */
        status = tg_mtproto_tl_write_u32(writer, topic_id != 0UL ? 2UL : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(
            writer, (const unsigned char *)query_utf8,
            (unsigned long)strlen(query_utf8));
    }
    if (status == TG_MTPROTO_TL_OK && topic_id != 0UL) {
        status = tg_mtproto_tl_write_u32(writer, topic_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, filter_constructor);
    }
    /* min_date, max_date, offset_id, add_offset, limit, max_id, min_id. */
    for (k = 0; k < 7 && status == TG_MTPROTO_TL_OK; ++k) {
        unsigned long v = 0UL;

        if (k == 2) {
            v = offset_id;
        } else if (k == 4) {
            v = limit;
        }
        status = tg_mtproto_tl_write_u32(writer, v);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* hash */
    }
    return status;
}

/* messages.searchGlobal#4bc6589a flags:# broadcasts_only:flags.1?true
   groups_only:flags.2?true users_only:flags.3?true folder_id:flags.0?int
   q:string filter:MessagesFilter min_date:int max_date:int offset_rate:int
   offset_peer:InputPeer offset_id:int limit:int = messages.Messages
   (layer 214 schema, checked 2026-11-10). Text search across every chat of
   the account, newest first: no flags, no filter. The first page asks with
   offset_rate 0, inputPeerEmpty and offset_id 0 (peer_constructor 0 here);
   a later page with the next_rate of the page before and the chat and id
   of its last message. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_global_at(
    tg_mtproto_tl_writer *writer,
    const char *query_utf8,
    unsigned long limit,
    unsigned long offset_rate,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long offset_id)
{
    tg_mtproto_tl_status status;
    int k;

    if (writer == 0 || query_utf8 == 0 || query_utf8[0] == '\0' ||
        limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_SEARCH_GLOBAL_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(
            writer, (const unsigned char *)query_utf8,
            (unsigned long)strlen(query_utf8));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_MESSAGES_FILTER_EMPTY_CONSTRUCTOR);
    }
    /* min_date, max_date. */
    for (k = 0; k < 2 && status == TG_MTPROTO_TL_OK; ++k) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offset_rate);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = peer_constructor == 0UL
                     ? tg_mtproto_tl_write_u32(writer,
                                               TG_INPUT_PEER_EMPTY_CONSTRUCTOR)
                     : tg_write_input_peer(writer, peer_constructor,
                                           peer_id_hi, peer_id_lo,
                                           access_hash_hi, access_hash_lo,
                                           has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offset_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_search_global(
    tg_mtproto_tl_writer *writer,
    const char *query_utf8,
    unsigned long limit)
{
    return tg_mtproto_build_messages_search_global_at(
        writer, query_utf8, limit, 0UL, 0UL, 0UL, 0UL, 0UL, 0UL, 0, 0UL);
}

/* channels.getParticipants#77ced9d0 channel:InputChannel
   filter:ChannelParticipantsFilter offset:int limit:int hash:long. Used to resolve
   a supergroup member's id->name for the typing indicator; the reply's
   users:Vector<User> is scanned by the generic tg_mtproto_parse_message_peers. */
tg_mtproto_tl_status tg_mtproto_build_channels_get_participants_recent(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_CHANNELS_GET_PARTICIPANTS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        /* channel: inputChannel#f35aec28 channel_id:long access_hash:long */
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, channel_id_hi, channel_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi, access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* filter: channelParticipantsRecent#de3f3c79 (no fields) */
        status = tg_mtproto_tl_write_u32(
            writer, TG_CHANNEL_PARTICIPANTS_RECENT_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* offset:int */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit); /* limit:int */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* hash:long = 0 */
    }
    return status;
}

/* channels.getParticipants with channelParticipantsSearch#656ac4b q:string:
   the members of a supergroup whose name or username begins with q, which
   is how a mention finds someone in a group too large to list. */
#define TG_CHANNEL_PARTICIPANTS_SEARCH_CONSTRUCTOR 0x0656ac4bUL
tg_mtproto_tl_status tg_mtproto_build_channels_get_participants_search(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const char *query_utf8,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL || query_utf8 == 0 ||
        query_utf8[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_CHANNELS_GET_PARTICIPANTS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, channel_id_hi, channel_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi, access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer, TG_CHANNEL_PARTICIPANTS_SEARCH_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, query_utf8);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* offset:int */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit); /* limit:int */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* hash:long = 0 */
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_get_history_user(
    tg_mtproto_tl_writer *writer,
    unsigned long user_id_hi,
    unsigned long user_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long limit)
{
    return tg_mtproto_build_messages_get_history_peer(
        writer, TG_PEER_USER_CONSTRUCTOR, user_id_hi, user_id_lo,
        access_hash_hi, access_hash_lo, 1, 0UL, limit);
}

/* inputReplyToMessage#869fbe10 flags:# reply_to_msg_id:int ... (layer 214).
   Plain reply: flags=0, so no top_msg_id/quote/monoforum/todo are serialized. */
/* messages.sendMessage flags: bit 0 a reply, bit 7 clear_draft. The draft
   is cleared only when the caller says the text sent is what the composer
   held (the window), never for a line typed elsewhere. */
static int tg_send_clear_draft = 0;

void tg_mtproto_send_set_clear_draft(int on)
{
    tg_send_clear_draft = on ? 1 : 0;
}

/* ...and bit 3 its entities: the mentions by name, of people who have no
   username to write after an "@". The caller says where each name is in
   the text about to be sent (UTF-16 units, as Telegram counts) and whose
   it is; the next message built carries them, the ones after it do not
   unless they are set again.
   inputMessageEntityMentionName#208e68c9 offset:int length:int
   user_id:InputUser, inputUser#f21158c6 user_id:long access_hash:long. */
#define TG_INPUT_MESSAGE_ENTITY_MENTION_NAME_CONSTRUCTOR 0x208e68c9UL
#define TG_INPUT_USER_CONSTRUCTOR 0xf21158c6UL
static tg_mtproto_send_mention tg_send_mentions[TG_MTPROTO_SEND_MENTIONS_MAX];
static int tg_send_mention_count = 0;

void tg_mtproto_send_set_mentions(const tg_mtproto_send_mention *list,
                                  int count)
{
    int i;

    tg_send_mention_count = 0;
    for (i = 0; list != 0 && i < count &&
                tg_send_mention_count < TG_MTPROTO_SEND_MENTIONS_MAX; ++i) {
        if (list[i].length != 0UL) {
            tg_send_mentions[tg_send_mention_count++] = list[i];
        }
    }
}

/* ...and its formatting: bold, italic, code, a block, strike, spoiler, as
   the composer's markers said (messageEntityBold#bd610bc9 offset:int
   length:int and its kin; messageEntityPre#73924be0 has a language:string
   too, sent empty). Like the mentions they ride on the next message built
   and on no other. */
static tg_mtproto_send_style tg_send_styles[TG_MTPROTO_SEND_STYLES_MAX];
static int tg_send_style_count = 0;

static unsigned long tg_send_style_constructor(unsigned long kind)
{
    switch (kind) {
    case TG_MTPROTO_STYLE_BOLD: return 0xbd610bc9UL;
    case TG_MTPROTO_STYLE_ITALIC: return 0x826f8b60UL;
    case TG_MTPROTO_STYLE_CODE: return 0x28a20571UL;
    case TG_MTPROTO_STYLE_PRE: return 0x73924be0UL;
    case TG_MTPROTO_STYLE_STRIKE: return 0xbf0693d4UL;
    case TG_MTPROTO_STYLE_SPOILER: return 0x32ca960fUL;
    case TG_MTPROTO_STYLE_LINK: return 0x76a6d327UL;
    case TG_MTPROTO_STYLE_UNDERLINE: return 0x9c4e7e8bUL;
    default: return 0UL;
    }
}

void tg_mtproto_send_set_styles(const tg_mtproto_send_style *list, int count)
{
    int i;

    tg_send_style_count = 0;
    for (i = 0; list != 0 && i < count &&
                tg_send_style_count < TG_MTPROTO_SEND_STYLES_MAX; ++i) {
        if (list[i].length != 0UL &&
            tg_send_style_constructor(list[i].kind) != 0UL &&
            (list[i].kind != TG_MTPROTO_STYLE_LINK ||
             (list[i].arg != 0 && list[i].arg_len != 0UL))) {
            tg_send_styles[tg_send_style_count++] = list[i];
        }
    }
}

static unsigned long tg_send_topic_top(void);

/* silent:flags.5?true of messages.sendMessage (layer 214): the message
   comes without a sound on the other side. Set for the sends that follow,
   until cleared. */
static int tg_send_silent = 0;

void tg_mtproto_send_set_silent(int on)
{
    tg_send_silent = on ? 1 : 0;
}

/* schedule_date:flags.10: when the sends that follow go, 0 = at once. */
static unsigned long tg_send_schedule = 0UL;

void tg_mtproto_send_set_schedule(unsigned long when)
{
    tg_send_schedule = when;
}

#if !defined(TG_NO_GUI)
/* quote_text:flags.2 of the reply's inputReplyToMessage: the part of the
   answered message that the reply quotes (UTF-8, as Telegram has it in
   that message), "" = none. Set for the sends that follow, until cleared. */
static char tg_send_quote[TG_MTPROTO_SEND_QUOTE_MAX];

void tg_mtproto_send_set_quote(const char *utf8)
{
    unsigned long n = utf8 != 0 ? (unsigned long)strlen(utf8) : 0UL;

    if (n >= sizeof(tg_send_quote)) {
        n = 0UL; /* a quote cut short would no longer be found: none */
    }
    memcpy(tg_send_quote, utf8 != 0 ? utf8 : "", n);
    tg_send_quote[n] = '\0';
}
#endif

static unsigned long tg_send_message_flags(unsigned long reply_to_msg_id)
{
    return ((reply_to_msg_id != 0UL || tg_send_topic_top() != 0UL) ? 1UL
                                                                   : 0UL) |
           (tg_send_mention_count + tg_send_style_count > 0 ? 8UL : 0UL) |
           (tg_send_silent ? 32UL : 0UL) |
           (tg_send_clear_draft ? 128UL : 0UL) |
           (tg_send_schedule != 0UL ? 1024UL : 0UL);
}

static tg_mtproto_tl_status tg_write_send_mention(
    tg_mtproto_tl_writer *writer, const tg_mtproto_send_mention *m)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(
        writer, TG_INPUT_MESSAGE_ENTITY_MENTION_NAME_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, m->offset);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, m->length);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_USER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, m->user_id_hi,
                                         m->user_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, m->access_hash_hi,
                                         m->access_hash_lo);
    }
    return status;
}

static tg_mtproto_tl_status tg_write_send_style(
    tg_mtproto_tl_writer *writer, const tg_mtproto_send_style *s)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(writer,
                                     tg_send_style_constructor(s->kind));
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, s->offset);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, s->length);
    }
    if (status == TG_MTPROTO_TL_OK &&
        (s->kind == TG_MTPROTO_STYLE_PRE ||
         s->kind == TG_MTPROTO_STYLE_LINK)) {
        /* a block's language ("" when none was named), a link's address */
        status = tg_mtproto_tl_write_bytes(
            writer, (const unsigned char *)(s->arg != 0 ? s->arg : ""),
            s->arg != 0 ? s->arg_len : 0UL);
    }
    return status;
}

static int tg_send_styles_pending(void)
{
    return tg_send_style_count > 0;
}

/* The styles set for the next text, as a Vector<MessageEntity>. */
static tg_mtproto_tl_status tg_write_send_styles_vector(
    tg_mtproto_tl_writer *writer)
{
    tg_mtproto_tl_status status;
    int s;

    status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer, (unsigned long)tg_send_style_count);
    }
    for (s = 0; s < tg_send_style_count && status == TG_MTPROTO_TL_OK; ++s) {
        status = tg_write_send_style(writer, &tg_send_styles[s]);
    }
    return status;
}

/* The end of a messages.sendMessage: random_id, then the entities when
   there are any (no reply_markup: flags.2 is never set). The styles and
   the mentions, each list in the order of the text, go out merged in
   that order. */
/* The last field written: schedule_date (flags.10), after the entities. */
static tg_mtproto_tl_status tg_write_send_schedule(
    tg_mtproto_tl_writer *writer, tg_mtproto_tl_status status)
{
    if (status == TG_MTPROTO_TL_OK && tg_send_schedule != 0UL) {
        status = tg_mtproto_tl_write_u32(writer, tg_send_schedule);
    }
    return status;
}

static tg_mtproto_tl_status tg_write_send_message_tail(
    tg_mtproto_tl_writer *writer, unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;
    int s = 0;
    int m = 0;

    status = tg_mtproto_tl_write_u64(writer, random_id_hi, random_id_lo);
    if (tg_send_mention_count + tg_send_style_count <= 0) {
        return tg_write_send_schedule(writer, status);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer,
            (unsigned long)(tg_send_mention_count + tg_send_style_count));
    }
    while ((s < tg_send_style_count || m < tg_send_mention_count) &&
           status == TG_MTPROTO_TL_OK) {
        if (m >= tg_send_mention_count ||
            (s < tg_send_style_count &&
             tg_send_styles[s].offset <= tg_send_mentions[m].offset)) {
            status = tg_write_send_style(writer, &tg_send_styles[s++]);
        } else {
            status = tg_write_send_mention(writer, &tg_send_mentions[m++]);
        }
    }
    return tg_write_send_schedule(writer, status);
}

/* In a forum topic other than General (core.telegram.org/api/forum): a new
   message names the topic as its reply_to_msg_id; a reply to a message in
   the topic names that message, and the topic in top_msg_id (flags.0), so
   that it still lands in the topic if the message is deleted meanwhile. */
static tg_mtproto_tl_status tg_write_input_reply_to_message(
    tg_mtproto_tl_writer *writer, unsigned long reply_to_msg_id)
{
    tg_mtproto_tl_status status;
    unsigned long top = tg_send_topic_top();
    int with_top = top != 0UL && reply_to_msg_id != 0UL &&
                   reply_to_msg_id != top;
#if !defined(TG_NO_GUI)
    int with_quote = reply_to_msg_id != 0UL && tg_send_quote[0] != '\0';
#else
    int with_quote = 0;
#endif

    status = tg_mtproto_tl_write_u32(writer,
                                     TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, (with_top ? 1UL : 0UL) |
                                                     (with_quote ? 4UL : 0UL));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer, reply_to_msg_id != 0UL ? reply_to_msg_id : top);
    }
    if (status == TG_MTPROTO_TL_OK && with_top) {
        status = tg_mtproto_tl_write_u32(writer, top);
    }
#if !defined(TG_NO_GUI)
    /* no quote_offset: Telegram takes the first place the text is at */
    if (status == TG_MTPROTO_TL_OK && with_quote) {
        status = tg_write_string(writer, tg_send_quote);
    }
#endif
    return status;
}

/* The reply_to of a messages.sendMedia or sendMultiMedia (flags.0): only a
   topic, none outside one. */
static unsigned long tg_send_media_flags(void)
{
    return tg_send_topic_top() != 0UL ? 1UL : 0UL;
}

static tg_mtproto_tl_status tg_write_media_reply_to(
    tg_mtproto_tl_writer *writer)
{
    if (tg_send_topic_top() == 0UL) {
        return TG_MTPROTO_TL_OK;
    }
    return tg_write_input_reply_to_message(writer, 0UL);
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_self(
    tg_mtproto_tl_writer *writer,
    const char *message,
    unsigned long reply_to_msg_id,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message == 0 || message[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_SEND_MESSAGE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         tg_send_message_flags(reply_to_msg_id));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_PEER_SELF_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK &&
        (reply_to_msg_id != 0UL || tg_send_topic_top() != 0UL)) {
        status = tg_write_input_reply_to_message(writer, reply_to_msg_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, message);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_send_message_tail(writer, random_id_hi,
                                            random_id_lo);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_user(
    tg_mtproto_tl_writer *writer,
    unsigned long user_id_hi,
    unsigned long user_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const char *message,
    unsigned long reply_to_msg_id,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message == 0 || message[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_SEND_MESSAGE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         tg_send_message_flags(reply_to_msg_id));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer_user(writer, user_id_hi, user_id_lo,
                                          access_hash_hi, access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK &&
        (reply_to_msg_id != 0UL || tg_send_topic_top() != 0UL)) {
        status = tg_write_input_reply_to_message(writer, reply_to_msg_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, message);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_send_message_tail(writer, random_id_hi,
                                            random_id_lo);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *message,
    unsigned long reply_to_msg_id,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message == 0 || message[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_SEND_MESSAGE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         tg_send_message_flags(reply_to_msg_id));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK &&
        (reply_to_msg_id != 0UL || tg_send_topic_top() != 0UL)) {
        status = tg_write_input_reply_to_message(writer, reply_to_msg_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, message);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_send_message_tail(writer, random_id_hi,
                                            random_id_lo);
    }
    return status;
}

/* messages.forwardMessages#978928ca flags:# from_peer:InputPeer
   id:Vector<int> random_id:Vector<long> to_peer:InputPeer ... = Updates.
   The first implementation forwards one message with flags=0; keeping both
   peers generic lets Saved Messages and the destination picker share the same
   wire builder. tg_mtproto_forward_set_copy adds drop_author (flags.11):
   "Send this sticker" sends a copy, not a forward. */
static unsigned long tg_forward_flags = 0UL;

void tg_mtproto_forward_set_copy(int on)
{
    tg_forward_flags = on ? (1UL << 11) : 0UL;
}

tg_mtproto_tl_status tg_mtproto_build_messages_forward_messages(
    tg_mtproto_tl_writer *writer,
    unsigned long from_peer_constructor,
    unsigned long from_peer_id_hi,
    unsigned long from_peer_id_lo,
    unsigned long from_access_hash_hi,
    unsigned long from_access_hash_lo,
    int from_has_access_hash,
    const unsigned long *message_ids,
    const unsigned long *random_ids_hi,
    const unsigned long *random_ids_lo,
    unsigned long count,
    unsigned long to_peer_constructor,
    unsigned long to_peer_id_hi,
    unsigned long to_peer_id_lo,
    unsigned long to_access_hash_hi,
    unsigned long to_access_hash_lo,
    int to_has_access_hash)
{
    tg_mtproto_tl_status status;
    unsigned long i;

    if (writer == 0 || message_ids == 0 || random_ids_hi == 0 ||
        random_ids_lo == 0 || count == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    for (i = 0UL; i < count; ++i) {
        if (message_ids[i] == 0UL) {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
    }
    status = tg_mtproto_tl_write_u32(
        writer, TG_MESSAGES_FORWARD_MESSAGES_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, tg_forward_flags);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(
            writer, from_peer_constructor, from_peer_id_hi, from_peer_id_lo,
            from_access_hash_hi, from_access_hash_lo, from_has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, count);
    }
    for (i = 0UL; i < count && status == TG_MTPROTO_TL_OK; ++i) {
        status = tg_mtproto_tl_write_u32(writer, message_ids[i]);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, count);
    }
    for (i = 0UL; i < count && status == TG_MTPROTO_TL_OK; ++i) {
        status = tg_mtproto_tl_write_u64(writer, random_ids_hi[i],
                                         random_ids_lo[i]);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(
            writer, to_peer_constructor, to_peer_id_hi, to_peer_id_lo,
            to_access_hash_hi, to_access_hash_lo, to_has_access_hash);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_forward_message(
    tg_mtproto_tl_writer *writer,
    unsigned long from_peer_constructor,
    unsigned long from_peer_id_hi,
    unsigned long from_peer_id_lo,
    unsigned long from_access_hash_hi,
    unsigned long from_access_hash_lo,
    int from_has_access_hash,
    unsigned long message_id,
    unsigned long random_id_hi,
    unsigned long random_id_lo,
    unsigned long to_peer_constructor,
    unsigned long to_peer_id_hi,
    unsigned long to_peer_id_lo,
    unsigned long to_access_hash_hi,
    unsigned long to_access_hash_lo,
    int to_has_access_hash)
{
    return tg_mtproto_build_messages_forward_messages(
        writer, from_peer_constructor, from_peer_id_hi, from_peer_id_lo,
        from_access_hash_hi, from_access_hash_lo, from_has_access_hash,
        &message_id, &random_id_hi, &random_id_lo, 1UL, to_peer_constructor,
        to_peer_id_hi, to_peer_id_lo, to_access_hash_hi, to_access_hash_lo,
        to_has_access_hash);
}

/* messages.editMessage#dfd14005 -- edit an OWN message's text. Minimal text
   edit: flags = message-present (flags.11), peer, id, message. */
tg_mtproto_tl_status tg_mtproto_build_messages_edit_message(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    const char *message)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_EDIT_MESSAGE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        /* flags.3: the entities, when the text has styles set for it
           (tg_mtproto_send_set_styles). An edit without them takes the
           old formatting away, as Telegram defines it. */
        status = tg_mtproto_tl_write_u32(
            writer, TG_MESSAGES_EDIT_MESSAGE_FLAG_MESSAGE |
                        (tg_send_style_count + tg_send_mention_count > 0
                             ? 8UL : 0UL));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi, access_hash_lo,
                                     has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, message);
    }
    if (tg_send_style_count + tg_send_mention_count > 0) {
        /* the styles and the people named, merged in the order of the
           text, as a new message has them */
        int s = 0;
        int m = 0;

        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(
                writer,
                (unsigned long)(tg_send_style_count + tg_send_mention_count));
        }
        while ((s < tg_send_style_count || m < tg_send_mention_count) &&
               status == TG_MTPROTO_TL_OK) {
            if (m >= tg_send_mention_count ||
                (s < tg_send_style_count &&
                 tg_send_styles[s].offset <= tg_send_mentions[m].offset)) {
                status = tg_write_send_style(writer, &tg_send_styles[s++]);
            } else {
                status = tg_write_send_mention(writer, &tg_send_mentions[m++]);
            }
        }
    }
    return status;
}

/* core.telegram.org/method/messages.sendReaction: flags.0 includes the
   vector even on removal. An absent vector would ask for the default.
   reaction_cp 0 takes the user's reaction back. */
tg_mtproto_tl_status tg_mtproto_build_messages_send_reaction(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int has_hash,
    unsigned long message_id, unsigned long reaction_cp)
{
    tg_mtproto_tl_status status;
    char utf8[8];

    if (writer == 0 || message_id == 0UL || message_id > 2147483647UL ||
        (reaction_cp != 0UL && !tg_reaction_encode(reaction_cp, utf8)))
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    status = tg_mtproto_tl_write_u32(writer, 0xd30d78d4UL);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
            peer_id_lo, hash_hi, hash_lo, has_hash);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_mtproto_tl_write_u32(writer, message_id);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_mtproto_tl_write_u32(writer, reaction_cp != 0UL ? 1UL : 0UL);
    if (status == TG_MTPROTO_TL_OK && reaction_cp != 0UL) {
        status = tg_mtproto_tl_write_u32(writer, 0x1b2286b8UL);
        if (status == TG_MTPROTO_TL_OK)
            status = tg_write_string(writer, utf8);
    }
    return status;
}

/* channels.getFullChannel#8736a09 channel:InputChannel = messages.ChatFull
   and messages.getFullChat#aeb00b34 chat_id:long = messages.ChatFull
   (core.telegram.org/method/...): asked only for the chat's
   available_reactions. */
tg_mtproto_tl_status tg_mtproto_build_get_full_chat(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0) return TG_MTPROTO_TL_INVALID_ARGUMENT;
    if (peer_constructor == TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR) {
        status = tg_mtproto_tl_write_u32(writer, 0x08736a09UL);
        if (status == TG_MTPROTO_TL_OK)
            status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK)
            status = tg_mtproto_tl_write_u64(writer, id_hi, id_lo);
        if (status == TG_MTPROTO_TL_OK)
            status = tg_mtproto_tl_write_u64(writer, hash_hi, hash_lo);
        return status;
    }
    if (peer_constructor == TG_MTPROTO_PEER_CHAT_CONSTRUCTOR) {
        status = tg_mtproto_tl_write_u32(writer, 0xaeb00b34UL);
        if (status == TG_MTPROTO_TL_OK)
            status = tg_mtproto_tl_write_u64(writer, id_hi, id_lo);
        return status;
    }
    return TG_MTPROTO_TL_INVALID_ARGUMENT;
}

/* The full chat's available_reactions, found by its constructor rather than
   by parsing channelFull, whose many optional members (photo, invite, bot
   info, stories...) come first:
     chatReactionsNone#eafc32bc, chatReactionsAll#52928bca flags:#,
     chatReactionsSome#661d4037 reactions:Vector<Reaction>
   (core.telegram.org/type/ChatReactions). A "some" list counts only when
   every item reads as a Reaction. Returns 1 when one was found. */
static tg_mtproto_tl_status tg_read_vector_count(tg_mtproto_tl_reader *reader,
                                                 unsigned long *count);
static tg_mtproto_tl_status tg_read_reaction(tg_mtproto_tl_reader *reader,
                                            unsigned long *cp);

static unsigned long tg_le32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

int tg_mtproto_scan_chat_reactions(const unsigned char *body,
                                   unsigned long length,
                                   tg_reactions_allowed *out)
{
    unsigned long offset;

    if (body == 0 || out == 0) return 0;
    memset(out, 0, sizeof(*out));
    for (offset = 0UL; offset + 4UL <= length; offset += 4UL) {
        unsigned long constructor = tg_le32(body + offset);
        tg_mtproto_tl_reader reader;

        if (constructor == 0xeafc32bcUL) {
            out->mode = TG_REACTIONS_ALLOW_NONE;
            return 1;
        }
        if (constructor == 0x52928bcaUL && offset + 8UL <= length &&
            tg_le32(body + offset + 4UL) <= 1UL) {
            out->mode = TG_REACTIONS_ALLOW_ALL;
            return 1;
        }
        if (constructor == 0x661d4037UL) {
            unsigned long count;
            unsigned long i;
            int ok = 1;

            tg_mtproto_tl_reader_init(&reader, body, length);
            reader.offset = offset + 4UL;
            out->count = 0;
            if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK ||
                count > 4096UL) {
                continue;
            }
            for (i = 0UL; i < count && ok; ++i) {
                unsigned long cp;
                int k;
                int seen = 0;

                if (tg_read_reaction(&reader, &cp) != TG_MTPROTO_TL_OK) {
                    ok = 0;
                    break;
                }
                for (k = 0; k < out->count; ++k) {
                    if (out->cps[k] == cp) seen = 1;
                }
                if (cp != 0UL && !seen && out->count < TG_REACTION_ALLOWED_MAX) {
                    out->cps[out->count++] = cp;
                }
            }
            if (ok) {
                out->mode = TG_REACTIONS_ALLOW_SOME;
                return 1;
            }
            out->count = 0;
        }
    }
    return 0;
}

/* core.telegram.org/method/messages.getMessagesReactions:
   messages.getMessagesReactions#8bba90e6 peer:InputPeer id:Vector<int>
   = Updates. The answer carries an updateMessageReactions per message. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_messages_reactions(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int has_hash,
    const unsigned long *message_ids, unsigned int count)
{
    tg_mtproto_tl_status status;
    unsigned int i;

    if (writer == 0 || message_ids == 0 || count == 0U)
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    for (i = 0U; i < count; ++i) {
        if (message_ids[i] == 0UL || message_ids[i] > 2147483647UL)
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x8bba90e6UL);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
            peer_id_lo, hash_hi, hash_lo, has_hash);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK)
        status = tg_mtproto_tl_write_u32(writer, (unsigned long)count);
    for (i = 0U; status == TG_MTPROTO_TL_OK && i < count; ++i)
        status = tg_mtproto_tl_write_u32(writer, message_ids[i]);
    return status;
}

/* messages.deleteMessages#e58e95d2 flags:# revoke:flags.0?true
   id:Vector<int>. revoke = delete for everyone; 0 = only for this account. */
tg_mtproto_tl_status tg_mtproto_build_messages_delete_messages_list(
    tg_mtproto_tl_writer *writer,
    int revoke,
    const unsigned long *message_ids,
    unsigned long count)
{
    tg_mtproto_tl_status status;
    unsigned long i;

    if (writer == 0 || message_ids == 0 || count == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_DELETE_MESSAGES_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, revoke ? 1UL : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, count);
    }
    for (i = 0UL; i < count && status == TG_MTPROTO_TL_OK; ++i) {
        status = tg_mtproto_tl_write_u32(writer, message_ids[i]);
    }
    return status;
}

/* The same for ONE message. */
tg_mtproto_tl_status tg_mtproto_build_messages_delete_messages(
    tg_mtproto_tl_writer *writer,
    int revoke,
    unsigned long message_id)
{
    return tg_mtproto_build_messages_delete_messages_list(writer, revoke,
                                                          &message_id, 1UL);
}

/* channels.deleteMessages#84c1fd4e channel:InputChannel id:Vector<int>:
   messages of a channel or supergroup, always for everyone. */
tg_mtproto_tl_status tg_mtproto_build_channels_delete_messages_list(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const unsigned long *message_ids,
    unsigned long count)
{
    tg_mtproto_tl_status status;
    unsigned long i;

    if (writer == 0 || message_ids == 0 || count == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_CHANNELS_DELETE_MESSAGES_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, channel_id_hi, channel_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi, access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, count);
    }
    for (i = 0UL; i < count && status == TG_MTPROTO_TL_OK; ++i) {
        status = tg_mtproto_tl_write_u32(writer, message_ids[i]);
    }
    return status;
}

/* The same for ONE message. */
tg_mtproto_tl_status tg_mtproto_build_channels_delete_messages(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long message_id)
{
    return tg_mtproto_build_channels_delete_messages_list(
        writer, channel_id_hi, channel_id_lo, access_hash_hi, access_hash_lo,
        &message_id, 1UL);
}

tg_mtproto_tl_status tg_mtproto_build_msgs_ack(
    tg_mtproto_tl_writer *writer,
    const unsigned long *msg_id_hi,
    const unsigned long *msg_id_lo,
    unsigned long msg_id_count)
{
    unsigned long i;
    tg_mtproto_tl_status status;

    if (writer == 0 || msg_id_count == 0UL || msg_id_hi == 0 ||
        msg_id_lo == 0 || msg_id_count > 8192UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, TG_MSGS_ACK_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, msg_id_count);
    }
    for (i = 0UL; status == TG_MTPROTO_TL_OK && i < msg_id_count; ++i) {
        status = tg_mtproto_tl_write_u64(writer, msg_id_hi[i], msg_id_lo[i]);
    }
    return status;
}

/* upload.getFile#be5335be for a peer's SMALL profile photo, addressed via the
   inputPeerPhotoFileLocation#37257e99 shortcut (NO file_reference field; `big`
   unset = the 160x160 crop). flags=0 on both: no `precise`, no `cdn_supported`
   -- the server then serves the bytes directly and upload.fileCdnRedirect is a
   bail-out, not a requirement. `offset` is a TL LONG (the #1 wire trap: 4 bytes
   here shifts `limit` and yields cryptic failures); `limit` must be a power-of-
   two multiple of 4096 dividing 1 MB. Hashes verified on core.telegram.org and
   cross-checked against TDLib telegram_api.tl; unchanged from layer 214 through
   the live layer. */
tg_mtproto_tl_status tg_mtproto_build_upload_get_peer_photo(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long photo_id_hi,
    unsigned long photo_id_lo,
    unsigned long offset,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL || (limit % 4096UL) != 0UL ||
        (1048576UL % limit) != 0UL || (offset % 4096UL) != 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xbe5335beUL); /* upload.getFile */
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags: plain fetch */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0x37257e99UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags: big unset */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, photo_id_hi, photo_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* offset:long -- avatars are far below 4 GB, so the high word is 0 */
        status = tg_mtproto_tl_write_u64(writer, 0UL, offset);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    return status;
}

/* upload.file#096a18d5 type:storage.FileType mtime:int bytes:bytes. The
   storage.FileType members are bare constructors (no fields). Recognizes
   upload.fileCdnRedirect#f18cda44 explicitly (sets *cdn_redirect, returns OK
   with no bytes) so the caller bails to a fallback instead of misparsing. */
tg_mtproto_tl_status tg_mtproto_parse_upload_file(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    const unsigned char **bytes,
    unsigned long *bytes_length,
    int *cdn_redirect)
{
    tg_mtproto_tl_reader reader;
    unsigned long scratch;

    if (body == 0 || bytes == 0 || bytes_length == 0 || cdn_redirect == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    *bytes = 0;
    *bytes_length = 0UL;
    *cdn_redirect = 0;
    if (constructor == 0xf18cda44UL) { /* upload.fileCdnRedirect */
        *cdn_redirect = 1;
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != 0x096a18d5UL) { /* upload.file */
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA; /* type constructor + mtime */
    }
    return tg_mtproto_tl_read_bytes(&reader, bytes, bytes_length);
}

static tg_mtproto_tl_status tg_read_vector_count(tg_mtproto_tl_reader *reader,
                                                 unsigned long *count);

/* --- F9 file sharing chunk 1: document TL (layer 214, verified) ---------
   Wire shapes cross-checked ON the layer-214 scheme (TDLib @ MTPROTO_LAYER
   214) -- notably messages.sendMedia is #ac55d9c1 there, not the live
   schema's #0330e77f. The Document skips cover every PhotoSize/VideoSize/
   DocumentAttribute variant of that layer so the reader stays wire-exact. */

static tg_mtproto_tl_status tg_skip_bytes_field(tg_mtproto_tl_reader *reader)
{
    const unsigned char *p;
    unsigned long n;

    return tg_mtproto_tl_read_bytes(reader, &p, &n);
}

static tg_mtproto_tl_status tg_skip_u32s(tg_mtproto_tl_reader *reader,
                                         unsigned long count)
{
    unsigned long scratch;

    while (count-- > 0UL) {
        if (tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_int_vector(tg_mtproto_tl_reader *reader)
{
    unsigned long n;

    if (tg_read_vector_count(reader, &n) != TG_MTPROTO_TL_OK || n > 4096UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return tg_skip_u32s(reader, n);
}

static tg_mtproto_tl_status tg_skip_input_sticker_set(
    tg_mtproto_tl_reader *reader)
{
    unsigned long ctor;

    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (ctor) {
    case 0xffb62b95UL: /* inputStickerSetEmpty */
    case 0x028703c8UL: /* inputStickerSetAnimatedEmoji */
        return TG_MTPROTO_TL_OK;
    case 0x9de7a269UL: /* inputStickerSetID: id + access_hash */
        return tg_skip_u32s(reader, 4UL);
    case 0x861cc8a0UL: /* inputStickerSetShortName */
        return tg_skip_string(reader);
    case 0xe67f520eUL: /* inputStickerSetDice: emoticon */
        return tg_skip_string(reader);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

static tg_mtproto_tl_status tg_skip_photo_size(tg_mtproto_tl_reader *reader)
{
    unsigned long ctor;

    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK ||
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) { /* every variant: type */
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (ctor) {
    case 0x0e17e23cUL: /* photoSizeEmpty */
        return TG_MTPROTO_TL_OK;
    case 0x75c78e60UL: /* photoSize: w h size */
        return tg_skip_u32s(reader, 3UL);
    case 0x021e1ad6UL: /* photoCachedSize: w h bytes */
        if (tg_skip_u32s(reader, 2UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return tg_skip_bytes_field(reader);
    case 0xe0b0bc2eUL: /* photoStrippedSize: bytes */
    case 0xd8214d41UL: /* photoPathSize: bytes */
        return tg_skip_bytes_field(reader);
    case 0xfa3efb95UL: /* photoSizeProgressive: w h Vector<int> */
        if (tg_skip_u32s(reader, 2UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return tg_skip_int_vector(reader);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

static tg_mtproto_tl_status tg_skip_video_size(tg_mtproto_tl_reader *reader);

#ifndef TG_MTPROTO_PHOTO_TARGET_EDGE
#if defined(__m68k__)
#define TG_MTPROTO_PHOTO_TARGET_EDGE 256UL
#else
#define TG_MTPROTO_PHOTO_TARGET_EDGE 800UL
#endif
#endif

#ifndef TG_MTPROTO_PHOTO_VIEWER_TARGET_EDGE
#if defined(__m68k__)
#define TG_MTPROTO_PHOTO_VIEWER_TARGET_EDGE 640UL
#else
#define TG_MTPROTO_PHOTO_VIEWER_TARGET_EDGE 1024UL
#endif
#endif
#ifndef TG_MTPROTO_PHOTO_VIEWER_BYTES_MAX
#if defined(__m68k__)
#define TG_MTPROTO_PHOTO_VIEWER_BYTES_MAX (768UL * 1024UL)
#else
#define TG_MTPROTO_PHOTO_VIEWER_BYTES_MAX (2UL * 1024UL * 1024UL)
#endif
#endif
#ifndef TG_MTPROTO_PHOTO_BYTES_MAX
#if defined(__m68k__)
#define TG_MTPROTO_PHOTO_BYTES_MAX (160UL * 1024UL)
#else
#define TG_MTPROTO_PHOTO_BYTES_MAX (1024UL * 1024UL)
#endif
#endif

/* Reads one PhotoSize and, when it names a downloadable server-side thumb,
   records its dimensions/bytes. Cached/stripped/path variants are consumed but
   deliberately not selected: they are inline helper payloads rather than the
   JPEG file requested through inputPhotoFileLocation. */
static tg_mtproto_tl_status tg_read_photo_size_candidate(
    tg_mtproto_tl_reader *reader, char *type, unsigned long type_size,
    unsigned long *width, unsigned long *height, unsigned long *size,
    int *downloadable, int *progressive, unsigned char *stripped,
    unsigned long stripped_cap, unsigned long *stripped_len)
{
    unsigned long ctor;
    unsigned long count;
    unsigned long i;
    unsigned long value;

    if (type == 0 || type_size == 0UL || width == 0 || height == 0 ||
        size == 0 || downloadable == 0 || progressive == 0 || stripped == 0 ||
        stripped_len == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    type[0] = '\0';
    *width = 0UL;
    *height = 0UL;
    *size = 0UL;
    *downloadable = 0;
    *progressive = 0;
    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK ||
        tg_read_string_copy(reader, type, type_size) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (ctor) {
    case 0x0e17e23cUL: /* photoSizeEmpty */
        return TG_MTPROTO_TL_OK;
    case 0x75c78e60UL: /* photoSize: w h size */
        if (tg_mtproto_tl_read_u32(reader, width) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, height) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, size) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        *downloadable = 1;
        return TG_MTPROTO_TL_OK;
    case 0x021e1ad6UL: /* photoCachedSize: w h bytes */
        if (tg_mtproto_tl_read_u32(reader, width) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, height) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return tg_skip_bytes_field(reader);
    case 0xe0b0bc2eUL: /* photoStrippedSize: bytes */
    {
        const unsigned char *bytes;
        unsigned long bytes_len;

        if (tg_mtproto_tl_read_bytes(reader, &bytes, &bytes_len) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (*stripped_len == 0UL && bytes_len >= 3UL &&
            bytes_len <= stripped_cap && bytes[0] == 0x01U) {
            memcpy(stripped, bytes, bytes_len);
            *stripped_len = bytes_len;
        }
        return TG_MTPROTO_TL_OK;
    }
    case 0xd8214d41UL: /* photoPathSize: bytes */
        return tg_skip_bytes_field(reader);
    case 0xfa3efb95UL: /* photoSizeProgressive: w h Vector<int> */
        if (tg_mtproto_tl_read_u32(reader, width) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, height) != TG_MTPROTO_TL_OK ||
            tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
            count == 0UL || count > 64UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        value = 0UL;
        for (i = 0UL; i < count; ++i) {
            if (tg_mtproto_tl_read_u32(reader, &value) != TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
        }
        *size = value; /* final progressive cut is the complete thumb */
        *downloadable = 1;
        *progressive = 1;
        return TG_MTPROTO_TL_OK;
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

static int tg_photo_candidate_better(unsigned long edge, unsigned long best,
                                     unsigned long target)
{
    unsigned long distance;
    unsigned long best_distance;

    distance = edge > target ? edge - target : target - edge;
    best_distance = best > target ? best - target : target - best;
    if (distance != best_distance) {
        return distance < best_distance;
    }
    /* Equal distance: prefer the smaller representation on retro hardware. */
    return edge < best;
}

static int tg_photo_candidate_preferred(unsigned long edge,
                                        unsigned long best,
                                        unsigned long target,
                                        int progressive,
                                        int best_progressive)
{
    if (progressive != best_progressive) {
        return !progressive;
    }
    return tg_photo_candidate_better(edge, best, target);
}

/* Reads `count` PhotoSize entries and fills the selection fields of `out`:
   the bounded inline pick, the larger viewer pick, the variant list and the
   stripped preview. A Photo's sizes and a Document's thumbs are the same
   vector of the same type, so a sticker still and a video frame get selected
   exactly the way a photo does. */
static tg_mtproto_tl_status tg_read_photo_size_vector(
    tg_mtproto_tl_reader *reader,
    unsigned long count,
    tg_mtproto_photo_meta *out)
{
    unsigned long i;
    unsigned long best_edge;
    unsigned long best_large_edge;
    int best_progressive;
    int best_large_progressive;

    best_edge = 0UL;
    best_large_edge = 0UL;
    best_progressive = 0;
    best_large_progressive = 0;
    for (i = 0UL; i < count; ++i) {
        char type[TG_MTPROTO_PHOTO_TYPE_MAX];
        unsigned long width;
        unsigned long height;
        unsigned long size;
        unsigned long edge;
        int downloadable;
        int progressive;

        if (tg_read_photo_size_candidate(reader, type, sizeof(type), &width,
                                         &height, &size, &downloadable,
                                         &progressive,
                                         out->stripped,
                                         sizeof(out->stripped),
                                         &out->stripped_len) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        edge = width > height ? width : height;
        if (!downloadable || type[0] == '\0' || width == 0UL || height == 0UL ||
            width > 8192UL || height > 8192UL || size == 0UL) {
            continue;
        }
        if (out->variant_count < TG_MTPROTO_PHOTO_VARIANT_MAX) {
            tg_mtproto_photo_variant *variant;

            variant = &out->variants[out->variant_count++];
            strcpy(variant->type, type);
            variant->width = width;
            variant->height = height;
            variant->size = size;
            variant->progressive = (unsigned char)(progressive ? 1 : 0);
        }
        if (size <= TG_MTPROTO_PHOTO_BYTES_MAX &&
            (best_edge == 0UL ||
             tg_photo_candidate_preferred(edge, best_edge,
                                          TG_MTPROTO_PHOTO_TARGET_EDGE,
                                          progressive, best_progressive))) {
            strcpy(out->thumb_type, type);
            out->width = width;
            out->height = height;
            out->size = size;
            best_edge = edge;
            best_progressive = progressive;
        }
        if (size <= TG_MTPROTO_PHOTO_VIEWER_BYTES_MAX &&
            (best_large_edge == 0UL ||
             tg_photo_candidate_preferred(
                 edge, best_large_edge, TG_MTPROTO_PHOTO_VIEWER_TARGET_EDGE,
                 progressive, best_large_progressive))) {
            strcpy(out->large_thumb_type, type);
            out->large_width = width;
            out->large_height = height;
            out->large_size = size;
            best_large_edge = edge;
            best_large_progressive = progressive;
        }
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_read_photo(tg_mtproto_tl_reader *reader,
                                           tg_mtproto_photo_meta *out)
{
    unsigned long ctor;
    unsigned long flags;
    unsigned long scratch;
    const unsigned char *ref;
    unsigned long ref_len;
    unsigned long count;
    unsigned long i;

    if (reader == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (ctor == 0x2331b22dUL) { /* photoEmpty: id */
        return tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo);
    }
    if (ctor != 0xfb197a65UL ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->access_hash_hi,
                               &out->access_hash_lo) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_bytes(reader, &ref, &ref_len) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
        count > 64UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (ref_len > 0UL && ref_len <= TG_MTPROTO_FILE_REF_MAX) {
        memcpy(out->file_reference, ref, ref_len);
        out->file_reference_len = ref_len;
    }
    if (tg_read_photo_size_vector(reader, count, out) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 2UL) != 0UL) { /* video_sizes:Vector<VideoSize> */
        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
            count > 64UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        for (i = 0UL; i < count; ++i) {
            if (tg_skip_video_size(reader) != TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
        }
    }
    if (tg_mtproto_tl_read_u32(reader, &out->dc_id) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->has_photo = out->file_reference_len != 0UL &&
                     out->thumb_type[0] != '\0' && out->size != 0UL;
    out->has_large = out->file_reference_len != 0UL &&
                     out->large_thumb_type[0] != '\0' &&
                     out->large_size != 0UL;
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_video_size(tg_mtproto_tl_reader *reader)
{
    unsigned long ctor;
    unsigned long flags;

    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (ctor) {
    case 0xde33b094UL: /* videoSize: flags type w h size [flags.0 double] */
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_skip_string(reader) != TG_MTPROTO_TL_OK ||
            tg_skip_u32s(reader, 3UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 1UL) != 0UL &&
            tg_skip_u32s(reader, 2UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    case 0xf85c413cUL: /* videoSizeEmojiMarkup: emoji_id + Vector<int> */
        if (tg_skip_u32s(reader, 2UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return tg_skip_int_vector(reader);
    case 0x0da082feUL: /* videoSizeStickerMarkup */
        if (tg_skip_input_sticker_set(reader) != TG_MTPROTO_TL_OK ||
            tg_skip_u32s(reader, 2UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return tg_skip_int_vector(reader);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

/* Priority, never last-one-wins: a GIF arrives as video plus animated, a voice
   note as audio with the voice flag, a sticker as sticker plus imageSize. */
static unsigned char tg_mtproto_document_kind_of(unsigned long attrs)
{
    if ((attrs & TG_MTPROTO_DOC_ATTR_STICKER) != 0UL) {
        return (unsigned char)TG_MTPROTO_DOC_KIND_STICKER;
    }
    if ((attrs & TG_MTPROTO_DOC_ATTR_ANIMATED) != 0UL) {
        return (unsigned char)TG_MTPROTO_DOC_KIND_GIF;
    }
    if ((attrs & TG_MTPROTO_DOC_ATTR_VOICE) != 0UL) {
        return (unsigned char)TG_MTPROTO_DOC_KIND_VOICE;
    }
    if ((attrs & TG_MTPROTO_DOC_ATTR_VIDEO) != 0UL) {
        return (unsigned char)TG_MTPROTO_DOC_KIND_VIDEO;
    }
    if ((attrs & TG_MTPROTO_DOC_ATTR_AUDIO) != 0UL) {
        return (unsigned char)TG_MTPROTO_DOC_KIND_AUDIO;
    }
    return (unsigned char)TG_MTPROTO_DOC_KIND_FILE;
}

/* Whole seconds out of a TL double, without touching the FPU: these lanes run
   from a 68000 with software floats to PPC, and a duration only ever needs the
   integer part. IEEE 754 binary64 is sign, 11 bit exponent, 52 bit mantissa,
   the top 20 bits of which sit in the high word. Anything past 2^21 seconds
   (24 days) is not a real duration, so the shift never leaves that word and
   the low word carries only the fraction we are dropping. */
static unsigned long tg_tl_double_seconds(unsigned long hi, unsigned long lo)
{
    unsigned long exponent = (hi >> 20) & 0x7ffUL;
    unsigned long shift;

    (void)lo;
    if (exponent < 1023UL) {
        return 0UL; /* zero, or a clip shorter than a second */
    }
    shift = exponent - 1023UL;
    if (shift > 20UL) {
        return 0UL; /* absurd: say unknown rather than print a wrapped number */
    }
    return (1UL << shift) | ((hi & 0xfffffUL) >> (20UL - shift));
}

/* Trim a copied UTF-8 string back to a whole codepoint. tg_read_string_copy
   cuts on a byte boundary, and half an emoji is worse than a shorter one. */
static void tg_trim_utf8_tail(char *text)
{
    unsigned long n = (unsigned long)strlen(text);
    unsigned long lead = n;
    unsigned char b;
    unsigned long need;

    while (lead > 0UL &&
           ((unsigned char)text[lead - 1UL] & 0xc0U) == 0x80U) {
        --lead; /* back over continuation bytes */
    }
    if (lead == 0UL) {
        text[0] = '\0'; /* continuations only: nothing whole to keep */
        return;
    }
    --lead;
    b = (unsigned char)text[lead];
    if (b < 0x80U) {
        need = 1UL;
    } else if ((b & 0xe0U) == 0xc0U) {
        need = 2UL;
    } else if ((b & 0xf0U) == 0xe0U) {
        need = 3UL;
    } else if ((b & 0xf8U) == 0xf0U) {
        need = 4UL;
    } else {
        need = 0UL; /* stray byte: not a lead at all */
    }
    if (need == 0UL || lead + need > n) {
        text[lead] = '\0';
    }
}

static tg_mtproto_tl_status tg_read_document_attribute(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_document_meta *out)
{
    unsigned long ctor;
    unsigned long flags;
    unsigned long dur_hi;
    unsigned long dur_lo;

    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (ctor) {
    case 0x15590068UL: /* documentAttributeFilename: THE one we want */
        return tg_read_string_copy(reader, out->file_name,
                                   sizeof(out->file_name));
    case 0x11b58939UL: /* animated: a GIF, paired with a video attribute */
        out->attr_seen |= TG_MTPROTO_DOC_ATTR_ANIMATED;
        return TG_MTPROTO_TL_OK;
    case 0x9801d2f7UL: /* hasStickers */
        return TG_MTPROTO_TL_OK;
    case 0x6c37c15cUL: /* imageSize: w h */
        out->attr_seen |= TG_MTPROTO_DOC_ATTR_IMAGE;
        if (tg_mtproto_tl_read_u32(reader, &out->width) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &out->height) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    case 0x6319d612UL: /* sticker: flags alt stickerset [flags.0 MaskCoords] */
        out->attr_seen |= TG_MTPROTO_DOC_ATTR_STICKER;
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_read_string_copy(reader, out->alt, sizeof(out->alt)) !=
                TG_MTPROTO_TL_OK ||
            tg_skip_input_sticker_set(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        tg_trim_utf8_tail(out->alt);
        if ((flags & 1UL) != 0UL) { /* maskCoords#aed6dbb2: ctor n + 3 double */
            return tg_skip_u32s(reader, 8UL);
        }
        return TG_MTPROTO_TL_OK;
    case 0x43c57c48UL: /* video: flags duration(double) w h [opts] */
        out->attr_seen |= TG_MTPROTO_DOC_ATTR_VIDEO;
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(reader, &dur_hi, &dur_lo) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &out->width) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &out->height) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->duration = tg_tl_double_seconds(dur_hi, dur_lo);
        if ((flags & 4UL) != 0UL &&
            tg_skip_u32s(reader, 1UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 16UL) != 0UL &&
            tg_skip_u32s(reader, 2UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 32UL) != 0UL &&
            tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    case 0x9852f9c6UL: /* audio: flags duration [title][performer][waveform] */
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &out->duration) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->attr_seen |= ((flags & 1024UL) != 0UL) /* voice:flags.10 */
                              ? TG_MTPROTO_DOC_ATTR_VOICE
                              : TG_MTPROTO_DOC_ATTR_AUDIO;
        if ((flags & 1UL) != 0UL &&
            tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 2UL) != 0UL &&
            tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 4UL) != 0UL &&
            tg_skip_bytes_field(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    case 0xfd149899UL: /* customEmoji: flags alt stickerset */
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return tg_skip_input_sticker_set(reader);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

/* 1 = a sticker's still picture is offered to the photo pipeline, which
   the window asks for where the system can read a WEBP. */
static int tg_sticker_stills = 0;

void tg_mtproto_set_sticker_stills(int on)
{
    tg_sticker_stills = on ? 1 : 0;
}

tg_mtproto_tl_status tg_mtproto_read_document(tg_mtproto_tl_reader *reader,
                                              tg_mtproto_document_meta *out,
                                              tg_mtproto_photo_meta *thumb)
{
    unsigned long ctor;
    unsigned long flags;
    unsigned long scratch;
    const unsigned char *ref;
    unsigned long ref_len;
    unsigned long i;
    unsigned long count;

    if (reader == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (thumb != 0) {
        memset(thumb, 0, sizeof(*thumb)); /* the selector appends: start clean */
    }
    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (ctor == 0x36f8c871UL) { /* documentEmpty: id */
        return tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo);
    }
    if (ctor != 0x8fd4c4d8UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->access_hash_hi,
                               &out->access_hash_lo) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_bytes(reader, &ref, &ref_len) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_read_string_copy(reader, out->mime, sizeof(out->mime)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->size_hi, &out->size_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (ref_len > 0UL && ref_len <= TG_MTPROTO_FILE_REF_MAX) {
        memcpy(out->file_reference, ref, ref_len);
        out->file_reference_len = ref_len; /* truncated ref = useless: keep 0 */
    }
    if ((flags & 1UL) != 0UL) { /* thumbs:Vector<PhotoSize> */
        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
            count > 64UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (thumb != 0) {
            if (tg_read_photo_size_vector(reader, count, thumb) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
        } else {
            for (i = 0UL; i < count; ++i) {
                if (tg_skip_photo_size(reader) != TG_MTPROTO_TL_OK) {
                    return TG_MTPROTO_TL_INVALID_DATA;
                }
            }
        }
    }
    if ((flags & 2UL) != 0UL) { /* video_thumbs:Vector<VideoSize> */
        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
            count > 64UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        for (i = 0UL; i < count; ++i) {
            if (tg_skip_video_size(reader) != TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
        }
    }
    if (tg_mtproto_tl_read_u32(reader, &out->dc_id) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
        count > 64UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        if (tg_read_document_attribute(reader, out) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    out->kind = tg_mtproto_document_kind_of(out->attr_seen);
    out->has_document = 1;
    /* A sticker's thumbnail is not a JPEG and never will be. Telegram serves
       it as WEBP under an ordinary photoSize entry, so it looks downloadable
       and is not: proved in the field on 2026-09-01, a 320x320 VP8X with an
       alpha channel sitting in the photo cache after the decoder refused it.
       Offering it would cost a fetch on every session, on the lanes least
       able to afford one, to end at the emoji label anyway. That covers all
       three sticker kinds, since WEBP, Lottie and WEBM are all one kind here.
       The emoji stays. The picture is a WEBP decoder away, and this program
       has none: where the system has a datatype for the format the window
       says so (tg_mtproto_set_sticker_stills), the thumbnail is offered
       like any other, and the datatype reads it. */
    if (thumb != 0 && !tg_sticker_stills &&
        out->kind == (unsigned char)TG_MTPROTO_DOC_KIND_STICKER) {
        /* The stripped preview survives the wipe. It is inline in the message,
           it costs no request, and it is a JPEG whatever the sticker is: if we
           ever decide a blurred thumbnail beats no thumbnail here, the bytes
           are already in hand. Nothing reads it while has_photo stays 0. */
        unsigned char keep[TG_MTPROTO_STRIPPED_MAX];
        unsigned long keep_len = thumb->stripped_len;

        if (keep_len > 0UL && keep_len <= sizeof(keep)) {
            memcpy(keep, thumb->stripped, (size_t)keep_len);
        } else {
            keep_len = 0UL;
        }
        memset(thumb, 0, sizeof(*thumb));
        if (keep_len > 0UL) {
            memcpy(thumb->stripped, keep, (size_t)keep_len);
            thumb->stripped_len = keep_len;
        }
    }
    /* The thumb borrows the Document's identity: a thumbnail is not addressed
       by an id of its own, it is this file asked for at a given thumb_size. */
    if (thumb != 0 && thumb->thumb_type[0] != '\0' &&
        out->file_reference_len != 0UL) {
        thumb->id_hi = out->id_hi;
        thumb->id_lo = out->id_lo;
        thumb->access_hash_hi = out->access_hash_hi;
        thumb->access_hash_lo = out->access_hash_lo;
        thumb->file_reference_len = out->file_reference_len;
        memcpy(thumb->file_reference, out->file_reference,
               (size_t)out->file_reference_len);
        thumb->dc_id = out->dc_id;
        thumb->from_document = 1;
        thumb->has_photo = thumb->size != 0UL;
        thumb->has_large = thumb->large_thumb_type[0] != '\0' &&
                           thumb->large_size != 0UL;
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_build_upload_get_document(
    tg_mtproto_tl_writer *writer,
    const tg_mtproto_document_meta *doc,
    unsigned long offset,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || doc == 0 || !doc->has_document ||
        doc->file_reference_len == 0UL || limit == 0UL ||
        (limit % 4096UL) != 0UL || (1048576UL % limit) != 0UL ||
        (offset % 4096UL) != 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xbe5335beUL); /* upload.getFile */
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) { /* inputDocumentFileLocation */
        status = tg_mtproto_tl_write_u32(writer, 0xbad07584UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, doc->id_hi, doc->id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, doc->access_hash_hi,
                                         doc->access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, doc->file_reference,
                                           doc->file_reference_len);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, ""); /* thumb_size: full file */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, offset); /* long */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_upload_get_photo(
    tg_mtproto_tl_writer *writer,
    const tg_mtproto_photo_meta *photo,
    unsigned long offset,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || photo == 0 || !photo->has_photo ||
        photo->file_reference_len == 0UL || photo->thumb_type[0] == '\0' ||
        limit == 0UL || (limit % 4096UL) != 0UL ||
        (1048576UL % limit) != 0UL || (offset % 4096UL) != 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xbe5335beUL); /* upload.getFile */
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* Same four fields either way (id, access_hash, file_reference,
           thumb_size): only the location's own constructor says whether the
           id names a Photo or the Document this thumbnail belongs to. */
        status = tg_mtproto_tl_write_u32(
            writer, photo->from_document ? 0xbad07584UL /* inputDocument.. */
                                         : 0x40181ffeUL /* inputPhoto.. */);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, photo->id_hi, photo->id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, photo->access_hash_hi,
                                         photo->access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, photo->file_reference,
                                           photo->file_reference_len);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, photo->thumb_type);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, offset);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_upload_save_file_part(
    tg_mtproto_tl_writer *writer,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long part_index,
    const unsigned char *data,
    unsigned long data_length)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || data == 0 || data_length == 0UL ||
        data_length > 524288UL || part_index > 2999UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xb304a621UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, file_id_hi, file_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, part_index);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, data, data_length);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_upload_save_big_file_part(
    tg_mtproto_tl_writer *writer,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long part_index,
    unsigned long total_parts,
    const unsigned char *data,
    unsigned long data_length)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || data == 0 || data_length == 0UL ||
        data_length > 524288UL || total_parts == 0UL ||
        total_parts > 8000UL || part_index >= total_parts) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xde7b673dUL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, file_id_hi, file_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, part_index);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, total_parts);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, data, data_length);
    }
    return status;
}

/* inputMediaUploadedDocument#37c9330 (layer 214) of a file gone up in
   parts: force_file, the file (inputFileBig#fa4f0bb5 above 10 MB, else
   inputFile#f52ff27f with an empty md5), the mime type and the file name as
   its one attribute (documentAttributeFilename#15590068). */
static tg_mtproto_tl_status tg_write_uploaded_document_media(
    tg_mtproto_tl_writer *writer,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long file_parts,
    const char *file_name,
    const char *mime_type,
    int big_file)
{
    tg_mtproto_tl_status status;
    /* A GIF goes as an animation (0.8): no force_file, and
       documentAttributeAnimated#11b58939 before the name; Telegram makes
       its own clip of it, as for the GIFs sent from a phone. */
    int gif = strcmp(mime_type, "image/gif") == 0;

    status = tg_mtproto_tl_write_u32(writer, 0x037c9330UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, gif ? 0UL : 16UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer, big_file ? 0xfa4f0bb5UL : 0xf52ff27fUL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, file_id_hi, file_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, file_parts);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, file_name);
    }
    if (status == TG_MTPROTO_TL_OK && !big_file) {
        status = tg_write_string(writer, ""); /* md5: server-side optional */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, mime_type);
    }
    if (status == TG_MTPROTO_TL_OK) { /* attributes: Vector(1) filename */
        status = tg_mtproto_tl_write_u32(writer, 0x1cb5c415UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, gif ? 2UL : 1UL);
    }
    if (status == TG_MTPROTO_TL_OK && gif) {
        status = tg_mtproto_tl_write_u32(writer, 0x11b58939UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0x15590068UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, file_name);
    }
    return status;
}

static tg_mtproto_tl_status tg_build_messages_send_media_document_common(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long file_parts,
    const char *file_name,
    const char *mime_type,
    const char *caption,
    unsigned long random_id_hi,
    unsigned long random_id_lo,
    int big_file)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || file_name == 0 || file_name[0] == '\0' ||
        mime_type == 0 || mime_type[0] == '\0' || file_parts == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    /* messages.sendMedia#ac55d9c1 -- the LAYER-214 id (not the live one). */
    status = tg_mtproto_tl_write_u32(writer, 0xac55d9c1UL);
    if (status == TG_MTPROTO_TL_OK) {
        /* flags: reply_to (flags.0) in a forum topic */
        status = tg_mtproto_tl_write_u32(writer, tg_send_media_flags());
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_media_reply_to(writer);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_uploaded_document_media(writer, file_id_hi,
                                                  file_id_lo, file_parts,
                                                  file_name, mime_type,
                                                  big_file);
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* message: the caption (UTF-8), shown under the attachment. Empty
           when the sender typed none, exactly as before. */
        status = tg_write_string(writer, caption != 0 ? caption : "");
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, random_id_hi, random_id_lo);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_media_document(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long file_parts,
    const char *file_name,
    const char *mime_type,
    const char *caption,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    return tg_build_messages_send_media_document_common(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, file_id_hi, file_id_lo, file_parts,
        file_name, mime_type, caption, random_id_hi, random_id_lo, 0);
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_media_photo(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long file_parts,
    const char *file_name,
    const char *caption,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || file_name == 0 || file_name[0] == '\0' ||
        file_parts == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xac55d9c1UL);
    if (status == TG_MTPROTO_TL_OK) {
        /* sendMedia flags: reply_to (flags.0) in a forum topic */
        status = tg_mtproto_tl_write_u32(writer, tg_send_media_flags());
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_media_reply_to(writer);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(
            writer, 0x1e287d04UL); /* inputMediaUploadedPhoto, layer 214 */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* media flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0xf52ff27fUL); /* inputFile */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, file_id_hi, file_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, file_parts);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, file_name);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, ""); /* md5: server-side optional */
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* message: the photo caption (UTF-8); empty when none was typed. */
        status = tg_write_string(writer, caption != 0 ? caption : "");
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, random_id_hi, random_id_lo);
    }
    return status;
}

/* --- Albums: several photos in one message. --------------------------------
   Every photo goes up in parts like a single one. messages.uploadMedia then
   turns the parts into a photo that is ours but in no chat, and one
   messages.sendMultiMedia names those photos and makes the album. The
   window only: the text client sends one file at a time. */
#if !defined(TG_NO_GUI)

/* messages.uploadMedia#14967978 flags:# peer:InputPeer media:InputMedia, with
   inputMediaUploadedPhoto#1e287d04 and a small inputFile. Layer 214. */
tg_mtproto_tl_status tg_mtproto_build_messages_upload_media_photo(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long file_parts,
    const char *file_name)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || file_name == 0 || file_name[0] == '\0' ||
        file_parts == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x14967978UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) { /* inputMediaUploadedPhoto */
        status = tg_mtproto_tl_write_u32(writer, 0x1e287d04UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* media flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0xf52ff27fUL); /* inputFile */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, file_id_hi, file_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, file_parts);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, file_name);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, ""); /* md5: server-side optional */
    }
    return status;
}

/* What messages.uploadMedia answers for a photo:
   messageMediaPhoto#695150d7 flags:# photo:flags.0?Photo. `body` starts at
   the constructor. A photo without id or file reference cannot be named in
   the album, so it counts as a failure here. */
tg_mtproto_tl_status tg_mtproto_read_uploaded_photo(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_album_photo *out)
{
    /* off the stack: the meta carries the variant list of a photo */
    static tg_mtproto_photo_meta meta;
    tg_mtproto_tl_reader reader;
    unsigned long ctor;
    unsigned long flags;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &ctor) != TG_MTPROTO_TL_OK ||
        ctor != 0x695150d7UL ||
        tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
        (flags & 1UL) == 0UL ||
        tg_mtproto_read_photo(&reader, &meta) != TG_MTPROTO_TL_OK ||
        (meta.id_hi == 0UL && meta.id_lo == 0UL) ||
        meta.file_reference_len == 0UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->id_hi = meta.id_hi;
    out->id_lo = meta.id_lo;
    out->access_hash_hi = meta.access_hash_hi;
    out->access_hash_lo = meta.access_hash_lo;
    out->file_reference_len = meta.file_reference_len;
    memcpy(out->file_reference, meta.file_reference, meta.file_reference_len);
    return TG_MTPROTO_TL_OK;
}

/* messages.uploadMedia#14967978 with inputMediaUploadedDocument: a file
   gone up in parts becomes a document of ours that is in no chat yet, to
   be named in an album of files (big_file: the parts went up with
   saveBigFilePart). Layer 214. */
tg_mtproto_tl_status tg_mtproto_build_messages_upload_media_document(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long file_parts,
    int big_file,
    const char *file_name,
    const char *mime_type)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || file_name == 0 || file_name[0] == '\0' ||
        mime_type == 0 || mime_type[0] == '\0' || file_parts == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x14967978UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_uploaded_document_media(writer, file_id_hi,
                                                  file_id_lo, file_parts,
                                                  file_name, mime_type,
                                                  big_file);
    }
    return status;
}

/* What messages.uploadMedia answers for a file: messageMediaDocument#52d8ccd9
   flags:# ... document:flags.0?Document ..., the document
   document#8fd4c4d8 flags:# id:long access_hash:long file_reference:bytes
   ... (layer 214): only what an album needs to name it. `body` starts at
   the constructor; no document, or one without its file reference, fails. */
tg_mtproto_tl_status tg_mtproto_read_uploaded_document(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_album_photo *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long ctor;
    unsigned long flags;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &ctor) != TG_MTPROTO_TL_OK ||
        ctor != 0x52d8ccd9UL ||
        tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
        (flags & 1UL) == 0UL ||
        tg_mtproto_tl_read_u32(&reader, &ctor) != TG_MTPROTO_TL_OK ||
        ctor != 0x8fd4c4d8UL ||
        tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(&reader, &out->id_hi, &out->id_lo) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(&reader, &out->access_hash_hi,
                               &out->access_hash_lo) != TG_MTPROTO_TL_OK ||
        tg_read_bytes_copy(&reader, out->file_reference,
                           sizeof(out->file_reference),
                           &out->file_reference_len) != TG_MTPROTO_TL_OK ||
        out->file_reference_len == 0UL ||
        (out->id_hi == 0UL && out->id_lo == 0UL)) {
        memset(out, 0, sizeof(*out));
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->document = 1;
    return TG_MTPROTO_TL_OK;
}

/* messages.sendMultiMedia#1bf89d74 flags:# peer:InputPeer
   multi_media:Vector<InputSingleMedia>, every item an
   inputSingleMedia#1cc6e91f flags:# media:InputMedia random_id:long
   message:string holding inputMediaPhoto#b3ba0635 flags:# id:InputPhoto
   with inputPhoto#3bb3b94a id access_hash file_reference, or for a file
   inputMediaDocument#a8763ab5 flags:# id:InputDocument with
   inputDocument#1abfb575, laid out the same. Layer 214.
   The caption (UTF-8, NULL/empty for none) goes on the first photo: an album
   shows one caption when one item alone carries it. random_ids holds a
   (hi, lo) pair for each photo. */
tg_mtproto_tl_status tg_mtproto_build_messages_send_multi_media(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const tg_mtproto_album_photo *photos,
    unsigned int count,
    const char *caption,
    const unsigned long *random_ids)
{
    tg_mtproto_tl_status status;
    unsigned int i;

    if (writer == 0 || photos == 0 || random_ids == 0 || count == 0U ||
        count > TG_MTPROTO_ALBUM_MAX) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x1bf89d74UL);
    if (status == TG_MTPROTO_TL_OK) {
        /* flags: reply_to (flags.0) in a forum topic */
        status = tg_mtproto_tl_write_u32(writer, tg_send_media_flags());
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_media_reply_to(writer);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0x1cb5c415UL); /* Vector */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, (unsigned long)count);
    }
    for (i = 0U; i < count && status == TG_MTPROTO_TL_OK; ++i) {
        const tg_mtproto_album_photo *ph = &photos[i];

        if (ph->file_reference_len == 0UL ||
            ph->file_reference_len > TG_MTPROTO_FILE_REF_MAX) {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
        status = tg_mtproto_tl_write_u32(writer, 0x1cc6e91fUL);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, 0UL); /* item flags */
        }
        if (status == TG_MTPROTO_TL_OK) {
            /* inputMediaDocument#a8763ab5 or inputMediaPhoto#b3ba0635 */
            status = tg_mtproto_tl_write_u32(
                writer, ph->document ? 0xa8763ab5UL : 0xb3ba0635UL);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, 0UL); /* media flags */
        }
        if (status == TG_MTPROTO_TL_OK) {
            /* inputDocument#1abfb575 or inputPhoto#3bb3b94a: id,
               access_hash, file_reference both */
            status = tg_mtproto_tl_write_u32(
                writer, ph->document ? 0x1abfb575UL : 0x3bb3b94aUL);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u64(writer, ph->id_hi, ph->id_lo);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u64(writer, ph->access_hash_hi,
                                             ph->access_hash_lo);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_bytes(writer, ph->file_reference,
                                               ph->file_reference_len);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u64(writer, random_ids[2U * i],
                                             random_ids[(2U * i) + 1U]);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_write_string(
                writer, (i == 0U && caption != 0) ? caption : "");
        }
    }
    return status;
}
#endif /* !TG_NO_GUI: albums */

tg_mtproto_tl_status tg_mtproto_build_messages_send_media_big_document(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long file_parts,
    const char *file_name,
    const char *mime_type,
    const char *caption,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    return tg_build_messages_send_media_document_common(
        writer, peer_constructor, peer_id_hi, peer_id_lo, access_hash_hi,
        access_hash_lo, has_access_hash, file_id_hi, file_id_lo, file_parts,
        file_name, mime_type, caption, random_id_hi, random_id_lo, 1);
}

tg_mtproto_tl_status tg_mtproto_parse_rpc_result(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_rpc_result *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long constructor;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_RPC_RESULT_CONSTRUCTOR ||
        tg_mtproto_tl_read_u64(&reader, &out->request_msg_id_hi,
                               &out->request_msg_id_lo) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->result_constructor) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->result_body = body + reader.offset;
    out->result_body_length = body_length - reader.offset;
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_rpc_error(
    const unsigned char *body,
    unsigned long body_length,
    long *error_code,
    char *error_message,
    unsigned long error_message_size)
{
    tg_mtproto_tl_reader reader;
    const unsigned char *message;
    unsigned long constructor;
    unsigned long code;
    unsigned long message_length;
    unsigned long copy_length;

    if (body == 0 || error_code == 0 || error_message == 0 ||
        error_message_size == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    error_message[0] = '\0';
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_RPC_ERROR_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(&reader, &code) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_bytes(&reader, &message, &message_length) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    *error_code = (long)code;
    copy_length = message_length;
    if (copy_length >= error_message_size) {
        copy_length = error_message_size - 1UL;
    }
    memcpy(error_message, message, (size_t)copy_length);
    error_message[copy_length] = '\0';
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_bad_msg_notification(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_bad_msg_notification *out)
{
    tg_mtproto_tl_reader reader;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &out->constructor) !=
            TG_MTPROTO_TL_OK ||
        (out->constructor != TG_BAD_MSG_NOTIFICATION_CONSTRUCTOR &&
         out->constructor != TG_BAD_SERVER_SALT_CONSTRUCTOR) ||
        tg_mtproto_tl_read_u64(&reader, &out->bad_msg_id_hi,
                               &out->bad_msg_id_lo) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->bad_msg_seqno) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->error_code) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (out->constructor == TG_BAD_SERVER_SALT_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u64(&reader, &out->new_server_salt_hi,
                                   &out->new_server_salt_lo) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->has_new_server_salt = 1;
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_auth_sent_code(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_sent_code *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long flags;
    tg_mtproto_tl_status status;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    out->constructor = constructor;
    tg_mtproto_tl_reader_init(&reader, body, body_length);

    if (constructor == TG_AUTH_SENT_CODE_PAYMENT_REQUIRED_CONSTRUCTOR) {
        status = tg_skip_string(&reader);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_read_string_copy(&reader, out->phone_code_hash,
                                         sizeof(out->phone_code_hash));
        }
        return status;
    }
    if (constructor == TG_AUTH_SENT_CODE_SUCCESS_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != TG_AUTH_SENT_CODE_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }

    status = tg_mtproto_tl_read_u32(&reader, &flags);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_skip_auth_sent_code_type(&reader, &out->type_constructor,
                                             &out->type_length,
                                             &out->has_type_length);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_read_string_copy(&reader, out->phone_code_hash,
                                     sizeof(out->phone_code_hash));
    }
    /* next_type (an auth.CodeType, a bare constructor) is the route
       auth.resendCode would use, and timeout is how many seconds to wait
       before asking for it: the two facts behind "send it by SMS
       instead", which the official apps offer and this client used to
       throw away. */
    if (status == TG_MTPROTO_TL_OK && (flags & 2UL) != 0UL) {
        status = tg_mtproto_tl_read_u32(&reader, &out->next_type);
        out->has_next_type = (status == TG_MTPROTO_TL_OK);
    }
    if (status == TG_MTPROTO_TL_OK && (flags & 4UL) != 0UL) {
        status = tg_mtproto_tl_read_u32(&reader, &out->timeout);
        out->has_timeout = 1;
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_parse_config_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_config_summary *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long flags;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (constructor != TG_CONFIG_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->date) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->expires) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->test_mode_constructor) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->this_dc) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_account_password_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_password_summary *out)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_tl_status status;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (constructor != TG_ACCOUNT_PASSWORD_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &out->flags) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->has_recovery = (out->flags & 1UL) != 0UL;
    out->has_secure_values = (out->flags & 2UL) != 0UL;
    out->has_password = (out->flags & 4UL) != 0UL;
    if (!out->has_password) {
        return TG_MTPROTO_TL_OK;
    }
    if (tg_mtproto_tl_read_u32(&reader, &out->current_algo_constructor) !=
        TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->has_current_algo = 1;
    if (out->current_algo_constructor != TG_PASSWORD_KDF_ALGO_SRP_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    status = tg_read_bytes_copy(&reader, out->current_salt1,
                                sizeof(out->current_salt1),
                                &out->current_salt1_length);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_read_bytes_copy(&reader, out->current_salt2,
                                    sizeof(out->current_salt2),
                                    &out->current_salt2_length);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_read_u32(&reader, &out->current_g);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_read_bytes_copy(&reader, out->current_p,
                                    sizeof(out->current_p),
                                    &out->current_p_length);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_read_bytes_copy(&reader, out->srp_b, sizeof(out->srp_b),
                                    &out->srp_b_length);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_read_u64(&reader, &out->srp_id_hi,
                                        &out->srp_id_lo);
    }
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_user_vector_first(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_user_summary *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long count;
    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (constructor != TG_VECTOR_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &count) != TG_MTPROTO_TL_OK ||
        count == 0UL ||
        tg_mtproto_tl_read_u32(&reader, &out->constructor) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (out->constructor != TG_USER_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(&reader, &out->flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->flags2) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(&reader, &out->id_hi, &out->id_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->is_self = (out->flags & (1UL << 10)) != 0UL;
    out->is_bot = (out->flags & (1UL << 14)) != 0UL;
    if ((out->flags & 1UL) != 0UL &&
        tg_mtproto_tl_read_u64(&reader, &out->access_hash_hi,
                               &out->access_hash_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 1UL) != 0UL) {
        out->has_access_hash = 1;
    }
    if ((out->flags & 2UL) != 0UL &&
        tg_read_string_copy(&reader, out->first_name,
                            sizeof(out->first_name)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 4UL) != 0UL &&
        tg_read_string_copy(&reader, out->last_name,
                            sizeof(out->last_name)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 8UL) != 0UL &&
        tg_read_string_copy(&reader, out->username,
                            sizeof(out->username)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 16UL) != 0UL &&
        tg_read_string_copy(&reader, out->phone,
                            sizeof(out->phone)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_read_vector_count(tg_mtproto_tl_reader *reader,
                                                 unsigned long *count)
{
    unsigned long vector_constructor;

    if (tg_mtproto_tl_read_u32(reader, &vector_constructor) !=
            TG_MTPROTO_TL_OK ||
        vector_constructor != TG_VECTOR_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_bool(tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor != 0xbc799737UL && constructor != 0x997275b5UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_notification_sound(
    tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    unsigned long scratch_hi;
    unsigned long scratch_lo;
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_read_u32(reader, &constructor);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    switch (constructor) {
    case TG_NOTIFICATION_SOUND_DEFAULT_CONSTRUCTOR:
    case TG_NOTIFICATION_SOUND_NONE_CONSTRUCTOR:
        return TG_MTPROTO_TL_OK;
    case TG_NOTIFICATION_SOUND_LOCAL_CONSTRUCTOR:
        status = tg_skip_string(reader);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_skip_string(reader);
        }
        return status;
    case TG_NOTIFICATION_SOUND_RINGTONE_CONSTRUCTOR:
        return tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

/* One table instead of a field in every replicated peer cache. A full table
   keeps known peers; an untracked peer then stays quiet until next run. */
typedef struct tg_peer_notify_slot {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long mute_until;
    unsigned char kind;
    unsigned char silent;
} tg_peer_notify_slot;

static tg_peer_notify_slot tg_peer_notify_slots[TG_MTPROTO_PEER_CACHE_MAX];
static int tg_peer_notify_full;
/* Goes up each time a chat's mute time is stored different from what it
   was (none, for a chat not known before): the chat list shows who is
   muted, and looks here to know when to draw itself again. */
static unsigned long tg_peer_notify_mute_changes;

unsigned long tg_mtproto_peer_notify_mute_changes(void)
{
    return tg_peer_notify_mute_changes;
}

static unsigned char tg_peer_notify_kind(unsigned long constructor)
{
    return constructor == TG_PEER_USER_CONSTRUCTOR ? 1U :
           constructor == TG_PEER_CHAT_CONSTRUCTOR ? 2U :
           constructor == TG_PEER_CHANNEL_CONSTRUCTOR ? 3U : 0U;
}

void tg_mtproto_peer_notify_get(unsigned long peer_constructor,
                                 unsigned long id_hi, unsigned long id_lo,
                                 tg_mtproto_peer_notify_settings *out)
{
    unsigned long i;
    unsigned char kind;

    if (out == 0) {
        return;
    }
    memset(out, 0, sizeof(*out));
    kind = tg_peer_notify_kind(peer_constructor);
    for (i = 0UL; kind != 0U && i < TG_MTPROTO_PEER_CACHE_MAX; ++i) {
        if (tg_peer_notify_slots[i].kind == kind &&
            tg_peer_notify_slots[i].id_hi == id_hi &&
            tg_peer_notify_slots[i].id_lo == id_lo) {
            out->mute_until = tg_peer_notify_slots[i].mute_until;
            out->silent = tg_peer_notify_slots[i].silent;
            out->valid = 1;
            return;
        }
    }
    out->silent = tg_peer_notify_full != 0;
}

static void tg_peer_notify_store(const tg_mtproto_dialog_peer *peer,
                                  const tg_mtproto_peer_notify_settings *value)
{
    unsigned long i;
    unsigned long free_slot;
    unsigned char kind;
    tg_peer_notify_slot *slot;

    kind = tg_peer_notify_kind(peer->peer_constructor);
    if (kind == 0U || !value->valid) {
        return;
    }
    free_slot = TG_MTPROTO_PEER_CACHE_MAX;
    for (i = 0UL; i < TG_MTPROTO_PEER_CACHE_MAX; ++i) {
        slot = &tg_peer_notify_slots[i];
        if (slot->kind == kind && slot->id_hi == peer->id_hi &&
            slot->id_lo == peer->id_lo) {
            break;
        }
        if (slot->kind == 0U && free_slot == TG_MTPROTO_PEER_CACHE_MAX) {
            free_slot = i;
        }
    }
    if (i == TG_MTPROTO_PEER_CACHE_MAX) {
        i = free_slot;
    }
    if (i == TG_MTPROTO_PEER_CACHE_MAX) {
        tg_peer_notify_full = 1;
        return;
    }
    slot = &tg_peer_notify_slots[i];
    /* a chat just learnt and not muted changes nothing to look at */
    if ((slot->kind == kind ? slot->mute_until : 0UL) != value->mute_until) {
        ++tg_peer_notify_mute_changes;
    }
    slot->kind = kind;
    slot->id_hi = peer->id_hi;
    slot->id_lo = peer->id_lo;
    slot->mute_until = value->mute_until;
    slot->silent = value->silent;
}

/* peerNotifySettings#99622c0c, official TL schema: silent is an optional
   Bool at flags.1, mute_until an optional int at flags.2. Keep the existing
   sound/story walk so the following dialog starts at the right byte. */
static tg_mtproto_tl_status tg_read_peer_notify_settings(
    tg_mtproto_tl_reader *reader, tg_mtproto_peer_notify_settings *out)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long silent;
    unsigned long bit;
    tg_mtproto_tl_status status;

    memset(out, 0, sizeof(*out));
    status = tg_mtproto_tl_read_u32(reader, &constructor);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if (constructor != TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    status = tg_mtproto_tl_read_u32(reader, &flags);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if ((flags & 1UL) != 0UL && tg_skip_bool(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 2UL) != 0UL) {
        if (tg_mtproto_tl_read_u32(reader, &silent) != TG_MTPROTO_TL_OK ||
            (silent != 0xbc799737UL && silent != 0x997275b5UL)) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->silent = silent == 0x997275b5UL;
    }
    if ((flags & 4UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &out->mute_until) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (bit = 8UL; bit <= 32UL; bit <<= 1) {
        if ((flags & bit) != 0UL &&
            tg_skip_notification_sound(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if ((flags & 64UL) != 0UL && tg_skip_bool(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 128UL) != 0UL && tg_skip_bool(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (bit = 256UL; bit <= 1024UL; bit <<= 1) {
        if ((flags & bit) != 0UL &&
            tg_skip_notification_sound(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    out->valid = 1;
    return TG_MTPROTO_TL_OK;
}

/* Public: this chat is muted until that time (0 = not muted) from now on,
   as far as this run knows: what a Mute sent from here leaves behind,
   without waiting for the chat list to be read again. Its silent setting
   stays as it was. */
void tg_mtproto_peer_notify_set_mute(unsigned long peer_constructor,
                                     unsigned long id_hi, unsigned long id_lo,
                                     unsigned long mute_until)
{
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_notify_settings value;

    tg_mtproto_peer_notify_get(peer_constructor, id_hi, id_lo, &value);
    if (!value.valid) {
        value.silent = 0; /* get() says silent for a chat it does not know */
    }
    value.mute_until = mute_until;
    value.valid = 1;
    memset(&peer, 0, sizeof(peer));
    peer.peer_constructor = peer_constructor;
    peer.id_hi = id_hi;
    peer.id_lo = id_lo;
    tg_peer_notify_store(&peer, &value);
}

/* Public: the PeerNotifySettings Telegram answered for this chat (the
   whole object, its constructor first), kept in the table. */
tg_mtproto_tl_status tg_mtproto_peer_notify_keep(
    const unsigned char *settings, unsigned long length,
    unsigned long peer_constructor, unsigned long id_hi, unsigned long id_lo)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_notify_settings value;

    if (settings == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    tg_mtproto_tl_reader_init(&reader, settings, length);
    if (tg_read_peer_notify_settings(&reader, &value) != TG_MTPROTO_TL_OK ||
        !value.valid) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    memset(&peer, 0, sizeof(peer));
    peer.peer_constructor = peer_constructor;
    peer.id_hi = id_hi;
    peer.id_lo = id_lo;
    tg_peer_notify_store(&peer, &value);
    return TG_MTPROTO_TL_OK;
}

/* updateNotifySettings#bec268ef peer:NotifyPeer
   notify_settings:PeerNotifySettings, the reader just past the constructor:
   a chat muted or unmuted on another device. Only one chat's settings
   (notifyPeer#9fd40bd8 peer:Peer) are kept: the account-wide ones (all
   users, all groups...) have no chat to go to. OK = kept. */
tg_mtproto_tl_status tg_mtproto_read_update_notify_settings(
    tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_notify_settings value;

    if (reader == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(&peer, 0, sizeof(peer));
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_NOTIFY_PEER_CONSTRUCTOR ||
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK ||
        tg_read_peer_notify_settings(reader, &value) != TG_MTPROTO_TL_OK ||
        !value.valid) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_peer_notify_store(&peer, &value);
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_message_entity_vector(
    tg_mtproto_tl_reader *reader);

static tg_mtproto_tl_status tg_skip_draft_message(
    tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch;
    unsigned long scratch_hi;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_DRAFT_MESSAGE_EMPTY_CONSTRUCTOR) {
        /* draftMessageEmpty#1b0c841a flags:# date:flags.0?int. */
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 1UL) != 0UL &&
            tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    }
    if (constructor == TG_DRAFT_MESSAGE_CONSTRUCTOR) {
        /* draftMessage#96eaa5eb flags:# no_webpage:flags.1?true
           invert_media:flags.6?true reply_to:flags.4?InputReplyTo
           message:string entities:flags.3?Vector<MessageEntity>
           media:flags.5?InputMedia date:int effect:flags.7?long
           suggested_post:flags.8?SuggestedPost = DraftMessage;
           Exact skip of a reply (as tg_read_draft_reply_to reads one) and
           of formatting, which drafts made here and on phones carry; with
           media or a suggested post (bits 5, 8) tg_dialog_resync recovers,
           and the dialog loses what follows its draft (its folder). */
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            (flags & ~(2UL | 8UL | 16UL | 64UL | 128UL)) != 0UL ||
            ((flags & 16UL) != 0UL &&
             tg_skip_draft_reply_to(reader) != TG_MTPROTO_TL_OK) ||
            tg_skip_string(reader) != TG_MTPROTO_TL_OK ||
            ((flags & 8UL) != 0UL &&
             tg_skip_message_entity_vector(reader) != TG_MTPROTO_TL_OK) ||
            tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 128UL) != 0UL &&
            tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    }
    return TG_MTPROTO_TL_INVALID_DATA;
}

static tg_mtproto_tl_status tg_read_peer_ref(tg_mtproto_tl_reader *reader,
                                             tg_mtproto_dialog_peer *peer)
{
    if (peer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (tg_mtproto_tl_read_u32(reader, &peer->peer_constructor) !=
        TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (peer->peer_constructor) {
    case TG_PEER_USER_CONSTRUCTOR:
    case TG_PEER_CHAT_CONSTRUCTOR:
    case TG_PEER_CHANNEL_CONSTRUCTOR:
        return tg_mtproto_tl_read_u64(reader, &peer->id_hi, &peer->id_lo);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

static tg_mtproto_tl_status tg_skip_chat_photo(tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch_hi;
    unsigned long scratch_lo;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_CHAT_PHOTO_EMPTY_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != TG_CHAT_PHOTO_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    /* chatPhoto#1c6e1c11 flags:# has_video:flags.0?true photo_id:long
       stripped_thumb:flags.1?bytes dc_id:int */
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 2UL) != 0UL && tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return tg_mtproto_tl_read_u32(reader, &scratch_lo);
}

static tg_mtproto_tl_status tg_skip_folder(tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch;

    /* folder#ff544e65 flags:# autofill_new_broadcasts:flags.0?true
       autofill_public_groups:flags.1?true
       autofill_new_correspondents:flags.2?true id:int title:string
       photo:flags.3?ChatPhoto (layer 214; the first three bits carry no
       data). */
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_FOLDER_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL &&
        tg_skip_chat_photo(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* The counts of the last dialogFolder read (the Archive's entry in a
   dialog list): how many archived chats have something unread, muted and
   not, and a serial that grows with every reading. */
static unsigned long tg_archive_unread_muted = 0UL;
static unsigned long tg_archive_unread_unmuted = 0UL;
static unsigned long tg_archive_unread_serial = 0UL;

unsigned long tg_mtproto_archive_unread(unsigned long *muted,
                                        unsigned long *unmuted)
{
    if (muted != 0) {
        *muted = tg_archive_unread_muted;
    }
    if (unmuted != 0) {
        *unmuted = tg_archive_unread_unmuted;
    }
    return tg_archive_unread_serial;
}

static tg_mtproto_tl_status tg_read_dialog_peer(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_dialog_peer *peer, tg_mtproto_peer_notify_settings *notify)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch;

    memset(notify, 0, sizeof(*notify));
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_DIALOG_FOLDER_CONSTRUCTOR) {
        /* dialogFolder#71bd134c flags:# pinned:flags.2?true folder:Folder
           peer:Peer top_message:int unread_muted_peers_count:int
           unread_unmuted_peers_count:int unread_muted_messages_count:int
           unread_unmuted_messages_count:int.
           This is the Archived-chats container, not a selectable chat: consume
           its bytes and leave peer->peer_constructor 0 so callers skip it while
           the real dialogs that follow it still parse. Its flags word was
           not read here until 0.5 (seen in a real answer of
           messages.getPinnedDialogs): the entry was never read whole, and
           only the search for the next dialog saved the ones after it. */
        tg_mtproto_dialog_peer folder_peer;
        unsigned long muted_peers;
        unsigned long unmuted_peers;

        memset(&folder_peer, 0, sizeof(folder_peer));
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_skip_folder(reader) != TG_MTPROTO_TL_OK ||
            tg_read_peer_ref(reader, &folder_peer) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &muted_peers) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &unmuted_peers) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        /* The Archive's own counts: the chats in it with something
           unread, muted and not (kept for the window's Archive band). */
        tg_archive_unread_muted = muted_peers;
        tg_archive_unread_unmuted = unmuted_peers;
        ++tg_archive_unread_serial;
        peer->peer_constructor = 0UL;
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != TG_DIALOG_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_read_peer_ref(reader, peer) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &peer->top_message) !=
            TG_MTPROTO_TL_OK ||
        /* read_inbox_max_id (skipped) then read_outbox_max_id (captured). */
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &peer->read_outbox_max_id) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &peer->unread_count) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &peer->unread_mentions_count) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_read_peer_notify_settings(reader, notify) != TG_MTPROTO_TL_OK) {
        if (peer != 0) {
            peer->peer_constructor = 0UL;
        }
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    peer->pinned = (flags & 4UL) != 0UL ? 1 : 0;
    if ((flags & 1UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 2UL) != 0UL &&
        tg_skip_draft_message(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 16UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &peer->folder_id) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 32UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* Resyncs the dialog vector reader to the next valid dialog#d58a08c6 or
   dialogFolder#71bd134c after an unparseable draft tail (e.g. a draft with
   attached media). Trial-parses each candidate so an accidental 4-byte match
   inside a draft payload is never mistaken for a real Dialog. */
static int tg_dialog_resync(tg_mtproto_tl_reader *reader,
                            unsigned long start_offset)
{
    unsigned long pos;
    unsigned long constructor;

    if (reader == 0 || start_offset >= reader->length) {
        return 0;
    }
    pos = (start_offset + 3UL) & ~3UL;
    while (pos + 4UL <= reader->length) {
        constructor = tg_read_u32_le(reader->buffer + pos);
        if (constructor == TG_DIALOG_CONSTRUCTOR ||
            constructor == TG_DIALOG_FOLDER_CONSTRUCTOR) {
            tg_mtproto_tl_reader trial;
            tg_mtproto_dialog_peer probe;
            tg_mtproto_peer_notify_settings notify;

            memset(&probe, 0, sizeof(probe));
            trial = *reader;
            trial.offset = pos;
            if (tg_read_dialog_peer(&trial, &probe, &notify) ==
                    TG_MTPROTO_TL_OK ||
                probe.peer_constructor != 0UL) {
                reader->offset = pos;
                return 1;
            }
        }
        pos += 4UL;
    }
    return 0;
}

const char *tg_mtproto_peer_constructor_name(unsigned long constructor)
{
    switch (constructor) {
    case TG_PEER_USER_CONSTRUCTOR:
        return "user";
    case TG_PEER_CHAT_CONSTRUCTOR:
        return "chat";
    case TG_PEER_CHANNEL_CONSTRUCTOR:
        return "channel";
    default:
        return "unknown";
    }
}

tg_mtproto_tl_status tg_mtproto_parse_dialogs_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_dialogs_summary *out)
{
    tg_mtproto_tl_reader reader;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    out->constructor = constructor;
    tg_mtproto_tl_reader_init(&reader, body, body_length);

    if (constructor == TG_MESSAGES_DIALOGS_NOT_MODIFIED_CONSTRUCTOR) {
        out->is_not_modified = 1;
        return tg_mtproto_tl_read_u32(&reader, &out->count);
    }
    if (constructor == TG_MESSAGES_DIALOGS_SLICE_CONSTRUCTOR) {
        out->is_slice = 1;
        if (tg_mtproto_tl_read_u32(&reader, &out->count) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor != TG_MESSAGES_DIALOGS_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_vector_count(&reader, &out->dialog_count) !=
        TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (out->dialog_count != 0UL &&
        (reader.length - reader.offset < 4UL ||
         tg_read_u32_le(reader.buffer + reader.offset) != TG_VECTOR_CONSTRUCTOR)) {
        return TG_MTPROTO_TL_OK;
    }
    if (tg_read_vector_count(&reader, &out->message_count) !=
            TG_MTPROTO_TL_OK ||
        tg_read_vector_count(&reader, &out->chat_count) != TG_MTPROTO_TL_OK ||
        tg_read_vector_count(&reader, &out->user_count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_dialog_peer_list(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_dialog_peer_list *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long i;
    unsigned long count;
    unsigned long dialog_start;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_notify_settings notify;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (constructor == TG_MESSAGES_DIALOGS_NOT_MODIFIED_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (constructor == TG_MESSAGES_DIALOGS_SLICE_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(&reader, &out->total_dialog_count) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor != TG_MESSAGES_DIALOGS_CONSTRUCTOR &&
               constructor != TG_MESSAGES_PEER_DIALOGS_CONSTRUCTOR) {
        /* messages.peerDialogs#3371c354 leads with the same dialogs:Vector
           (no slice count), so it parses through this path; the trailing
           messages/chats/users/state are left unread. */
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor != TG_MESSAGES_DIALOGS_SLICE_CONSTRUCTOR) {
        out->total_dialog_count = count;
    }
    for (i = 0UL; i < count; ++i) {
        int ok;

        memset(&peer, 0, sizeof(peer));
        dialog_start = reader.offset;
        ok = (tg_read_dialog_peer(&reader, &peer, &notify) == TG_MTPROTO_TL_OK);
        tg_peer_notify_store(&peer, &notify);
        if (peer.peer_constructor != 0UL) {
            if (out->count < TG_MTPROTO_DIALOG_PEER_MAX) {
                out->peers[out->count] = peer;
                ++out->count;
            } else {
                out->truncated = 1;
            }
        }
        if (!ok) {
            if (i + 1UL < count &&
                tg_dialog_resync(&reader, dialog_start + 4UL)) {
                continue;
            }
            break; /* unparseable dialog tail: keep what we parsed so far */
        }
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_peer_cache_entry *tg_peer_cache_find(
    tg_mtproto_peer_cache *cache,
    unsigned long peer_constructor,
    unsigned long id_hi,
    unsigned long id_lo)
{
    unsigned long i;

    for (i = 0UL; i < cache->count; ++i) {
        if (cache->entries[i].peer_constructor == peer_constructor &&
            cache->entries[i].id_hi == id_hi &&
            cache->entries[i].id_lo == id_lo) {
            return &cache->entries[i];
        }
    }
    return 0;
}

static tg_mtproto_peer_cache_entry *tg_peer_cache_add(
    tg_mtproto_peer_cache *cache,
    unsigned long peer_constructor,
    unsigned long id_hi,
    unsigned long id_lo)
{
    tg_mtproto_peer_cache_entry *entry;

    entry = tg_peer_cache_find(cache, peer_constructor, id_hi, id_lo);
    if (entry != 0) {
        return entry;
    }
    if (cache->count >= TG_MTPROTO_PEER_CACHE_MAX) {
        cache->truncated = 1;
        return 0;
    }
    entry = &cache->entries[cache->count++];
    memset(entry, 0, sizeof(*entry));
    entry->peer_constructor = peer_constructor;
    entry->id_hi = id_hi;
    entry->id_lo = id_lo;
    return entry;
}

static void tg_peer_cache_copy_text(char *dst,
                                    unsigned long dst_size,
                                    const char *src)
{
    unsigned long i;

    if (dst == 0 || dst_size == 0UL) {
        return;
    }
    dst[0] = '\0';
    if (src == 0) {
        return;
    }
    for (i = 0UL; i + 1UL < dst_size && src[i] != '\0'; ++i) {
        if (src[i] == '\r' || src[i] == '\n' || src[i] == '\t') {
            dst[i] = ' ';
        } else {
            dst[i] = src[i];
        }
    }
    dst[i] = '\0';
}

static void tg_peer_cache_copy_user_title(tg_mtproto_peer_cache_entry *entry,
                                          const tg_mtproto_user_summary *user)
{
    unsigned long pos;
    unsigned long i;

    if (entry == 0 || user == 0) {
        return;
    }
    entry->title[0] = '\0';
    pos = 0UL;
    for (i = 0UL; user->first_name[i] != '\0' &&
         pos + 1UL < sizeof(entry->title); ++i) {
        entry->title[pos++] = user->first_name[i];
    }
    if (pos > 0UL && user->last_name[0] != '\0' &&
        pos + 1UL < sizeof(entry->title)) {
        entry->title[pos++] = ' ';
    }
    for (i = 0UL; user->last_name[i] != '\0' &&
         pos + 1UL < sizeof(entry->title); ++i) {
        entry->title[pos++] = user->last_name[i];
    }
    entry->title[pos] = '\0';
    if (entry->title[0] == '\0') {
        tg_peer_cache_copy_text(entry->title, sizeof(entry->title),
                                user->username);
    }
}

/* userProfilePhoto#82d1f706 flags:# has_video:flags.0?true personal:flags.2?true
   photo_id:long stripped_thumb:flags.1?bytes dc_id:int (empty variant
   userProfilePhotoEmpty#4f11bae1). Was a pure skip; now CAPTURES photo_id/dc_id
   and the inline stripped thumb into the user summary (avatar v1: the thumb
   alone is enough to draw a small offline avatar; hashes re-verified on
   core.telegram.org, unchanged through the live layer). */
static tg_mtproto_tl_status tg_read_user_profile_photo(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_user_summary *out)
{
    unsigned long constructor;
    unsigned long flags;
    const unsigned char *thumb;
    unsigned long thumb_len;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == 0x4f11bae1UL) {
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != 0x82d1f706UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->photo_id_hi,
                               &out->photo_id_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 2UL) != 0UL) {
        if (tg_mtproto_tl_read_bytes(reader, &thumb, &thumb_len) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        /* Keep only thumbs that fit whole: truncated JPEG data is useless. */
        if (thumb_len > 0UL && thumb_len <= TG_MTPROTO_STRIPPED_MAX) {
            memcpy(out->stripped, thumb, thumb_len);
            out->stripped_len = thumb_len;
        }
    }
    return tg_mtproto_tl_read_u32(reader, &out->photo_dc_id);
}

/* UserStatus. Layer 214: userStatusEmpty#9d05049,
   userStatusOnline#edb93949 expires:int,
   userStatusOffline#8c703f was_online:int, and with a flags word each
   userStatusRecently#7b197dc8, userStatusLastWeek#541a1d1a,
   userStatusLastMonth#65899777. The three last had no flags in the
   layers before (e26f42f1, 07bf09fc, 77ebc742): those were the only
   forms this reader knew, so a user seen "recently" stopped the reading
   of a user at this field. Both forms are read. */
static tg_mtproto_tl_status tg_read_user_status(tg_mtproto_tl_reader *reader,
                                                int *kind,
                                                unsigned long *when)
{
    unsigned long constructor;
    unsigned long scratch;

    *kind = TG_MTPROTO_USER_STATUS_UNKNOWN;
    *when = 0UL;
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (constructor) {
    case 0x09d05049UL:
        *kind = TG_MTPROTO_USER_STATUS_LONG_AGO;
        return TG_MTPROTO_TL_OK;
    case 0xe26f42f1UL:
        *kind = TG_MTPROTO_USER_STATUS_RECENTLY;
        return TG_MTPROTO_TL_OK;
    case 0x07bf09fcUL:
        *kind = TG_MTPROTO_USER_STATUS_LAST_WEEK;
        return TG_MTPROTO_TL_OK;
    case 0x77ebc742UL:
        *kind = TG_MTPROTO_USER_STATUS_LAST_MONTH;
        return TG_MTPROTO_TL_OK;
    case 0x7b197dc8UL:
        *kind = TG_MTPROTO_USER_STATUS_RECENTLY;
        return tg_mtproto_tl_read_u32(reader, &scratch);
    case 0x541a1d1aUL:
        *kind = TG_MTPROTO_USER_STATUS_LAST_WEEK;
        return tg_mtproto_tl_read_u32(reader, &scratch);
    case 0x65899777UL:
        *kind = TG_MTPROTO_USER_STATUS_LAST_MONTH;
        return tg_mtproto_tl_read_u32(reader, &scratch);
    case 0xedb93949UL:
        *kind = TG_MTPROTO_USER_STATUS_ONLINE;
        return tg_mtproto_tl_read_u32(reader, when);
    case 0x008c703fUL:
        *kind = TG_MTPROTO_USER_STATUS_OFFLINE;
        return tg_mtproto_tl_read_u32(reader, when);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

#if !defined(TG_NO_GUI) /* the window's header alone shows it */
int tg_mtproto_read_update_user_status(tg_mtproto_tl_reader *reader,
                                       unsigned long *id_hi,
                                       unsigned long *id_lo, int *kind,
                                       unsigned long *when)
{
    if (reader == 0 || id_hi == 0 || id_lo == 0 || kind == 0 || when == 0) {
        return 0;
    }
    return tg_mtproto_tl_read_u64(reader, id_hi, id_lo) == TG_MTPROTO_TL_OK &&
           (*id_hi != 0UL || *id_lo != 0UL) && *id_hi <= 0x000fffffUL &&
           tg_read_user_status(reader, kind, when) == TG_MTPROTO_TL_OK;
}
#endif

static tg_mtproto_tl_status tg_skip_restriction_reason_vector(
    tg_mtproto_tl_reader *reader)
{
    unsigned long count;
    unsigned long i;
    unsigned long constructor;

    if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
            constructor != 0xd072acb4UL ||
            tg_skip_string(reader) != TG_MTPROTO_TL_OK ||
            tg_skip_string(reader) != TG_MTPROTO_TL_OK ||
            tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    return TG_MTPROTO_TL_OK;
}

static void tg_avatar_store_put(unsigned long id_hi, unsigned long id_lo,
                                const unsigned char *thumb, unsigned long len,
                                unsigned long photo_id_hi,
                                unsigned long photo_id_lo,
                                unsigned long dc_id);

static tg_mtproto_tl_status tg_read_user_summary_from_reader(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_user_summary *out)
{
    memset(out, 0, sizeof(*out));
    if (tg_mtproto_tl_read_u32(reader, &out->constructor) !=
            TG_MTPROTO_TL_OK ||
        out->constructor != TG_USER_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &out->flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &out->flags2) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->is_self = (out->flags & (1UL << 10)) != 0UL;
    out->is_bot = (out->flags & (1UL << 14)) != 0UL;
    if ((out->flags & 1UL) != 0UL) {
        if (tg_mtproto_tl_read_u64(reader, &out->access_hash_hi,
                                   &out->access_hash_lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->has_access_hash = 1;
    }
    if ((out->flags & 2UL) != 0UL &&
        tg_read_string_copy(reader, out->first_name,
                            sizeof(out->first_name)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 4UL) != 0UL &&
        tg_read_string_copy(reader, out->last_name,
                            sizeof(out->last_name)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 8UL) != 0UL &&
        tg_read_string_copy(reader, out->username,
                            sizeof(out->username)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 16UL) != 0UL &&
        tg_read_string_copy(reader, out->phone,
                            sizeof(out->phone)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 32UL) != 0UL &&
        tg_read_user_profile_photo(reader, out) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 64UL) != 0UL &&
        tg_read_user_status(reader, &out->status_kind, &out->status_time) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & (1UL << 14)) != 0UL) {
        unsigned long bot_info_version; /* bot_info_version:flags.14?int */

        if (tg_mtproto_tl_read_u32(reader, &bot_info_version) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if ((out->flags & (1UL << 18)) != 0UL &&
        tg_skip_restriction_reason_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & (1UL << 19)) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & (1UL << 22)) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    /* Feed the avatar store at READ level so EVERY user scan captures --
       the dialogs parser goes through tg_peer_cache_apply_user, not
       update_user, and the harvest was silently missing all DMs. */
    if (out->stripped_len > 0UL) {
        tg_avatar_store_put(out->id_hi, out->id_lo, out->stripped,
                            out->stripped_len, out->photo_id_hi,
                            out->photo_id_lo, out->photo_dc_id);
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_read_user_leading_from_reader(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_user_summary *out)
{
    memset(out, 0, sizeof(*out));
    if (tg_mtproto_tl_read_u32(reader, &out->constructor) !=
            TG_MTPROTO_TL_OK ||
        out->constructor != TG_USER_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &out->flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &out->flags2) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->is_self = (out->flags & (1UL << 10)) != 0UL;
    out->is_bot = (out->flags & (1UL << 14)) != 0UL;
    if ((out->flags & 1UL) != 0UL) {
        if (tg_mtproto_tl_read_u64(reader, &out->access_hash_hi,
                                   &out->access_hash_lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->has_access_hash = 1;
    }
    if ((out->flags & 2UL) != 0UL &&
        tg_read_string_copy(reader, out->first_name,
                            sizeof(out->first_name)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 4UL) != 0UL &&
        tg_read_string_copy(reader, out->last_name,
                            sizeof(out->last_name)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 8UL) != 0UL &&
        tg_read_string_copy(reader, out->username,
                            sizeof(out->username)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((out->flags & 16UL) != 0UL &&
        tg_read_string_copy(reader, out->phone,
                            sizeof(out->phone)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    /* photo:flags.5?UserProfilePhoto comes right after phone. Capture it
       BEST-EFFORT: this is the reader every production user scan goes
       through (dialogs, history, search -- via tg_peer_cache_scan_users),
       and it used to stop here, which is why user avatars never captured
       on the real wire while chats did. The scan resyncs on the next
       marker regardless, so a photo parse hiccup must not drop the user
       whose leading fields we already read. */
    if ((out->flags & 32UL) != 0UL) {
        (void)tg_read_user_profile_photo(reader, out);
    }
    return TG_MTPROTO_TL_OK;
}

static int tg_peer_cache_apply_user(tg_mtproto_peer_cache *cache,
                                    const tg_mtproto_user_summary *user)
{
    tg_mtproto_peer_cache_entry *entry;

    entry = tg_peer_cache_find(cache, TG_PEER_USER_CONSTRUCTOR,
                               user->id_hi, user->id_lo);
    if (entry == 0) {
        if (!cache->collect_all) {
            return 0;
        }
        entry = tg_peer_cache_add(cache, TG_PEER_USER_CONSTRUCTOR,
                                  user->id_hi, user->id_lo);
        if (entry == 0) {
            return 0;
        }
        entry->from_dialog = 1;
    } else if (!entry->from_dialog && !cache->collect_all) {
        return 0;
    }
    entry->has_access_hash = user->has_access_hash;
    entry->access_hash_hi = user->access_hash_hi;
    entry->access_hash_lo = user->access_hash_lo;
    entry->is_self = user->is_self;
    entry->is_bot = user->is_bot;
    if ((user->flags & (1UL << 20)) == 0UL) { /* not min: contact is true */
        entry->kind = (user->flags & (1UL << 11)) != 0UL
                          ? TG_MTPROTO_PEER_KIND_CONTACT
                          : TG_MTPROTO_PEER_KIND_PERSON;
    }
    tg_peer_cache_copy_user_title(entry, user);
    tg_peer_cache_copy_text(entry->username, sizeof(entry->username),
                            user->username);
    /* Avatar v1: adopt the freshly parsed photo id/dc + stripped thumb; only
       overwrite when this parse actually carried a photo, so a partial user
       object does not wipe a thumb captured moments earlier. */
    if (user->photo_id_hi != 0UL || user->photo_id_lo != 0UL) {
        entry->photo_id_hi = user->photo_id_hi;
        entry->photo_id_lo = user->photo_id_lo;
        entry->photo_dc_id = user->photo_dc_id;
        if (user->stripped_len > 0UL) {
            memcpy(entry->stripped, user->stripped, user->stripped_len);
            entry->stripped_len = user->stripped_len;
            tg_avatar_store_put(user->id_hi, user->id_lo, user->stripped,
                                user->stripped_len, user->photo_id_hi,
                                user->photo_id_lo, user->photo_dc_id);
        }
    }
    return 1;
}

static unsigned long tg_peer_cache_scan_users(const unsigned char *body,
                                              unsigned long body_length,
                                              tg_mtproto_peer_cache *cache)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_user_summary user;
    unsigned long offset;
    unsigned long updated;

    if (body == 0 || cache == 0 || body_length < 20UL) {
        return 0UL;
    }
    updated = 0UL;
    for (offset = 0UL; offset + 20UL <= body_length; offset += 4UL) {
        if (tg_read_u32_le(body + offset) != TG_USER_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body + offset,
                                  body_length - offset);
        if (tg_read_user_leading_from_reader(&reader, &user) ==
                TG_MTPROTO_TL_OK &&
            tg_peer_cache_apply_user(cache, &user)) {
            ++updated;
        }
    }
    return updated;
}

void tg_mtproto_copy_utf8_name(char *dest, unsigned long size, const char *src)
{
    unsigned long n;

    if (dest == 0 || size == 0UL) {
        return;
    }
    n = src != 0 ? (unsigned long)strlen(src) : 0UL;
    if (n >= size) {
        n = size - 1UL;
        while (n > 0UL && ((unsigned char)src[n] & 0xc0U) == 0x80U) {
            --n;
        }
    }
    if (n > 0UL) {
        memcpy(dest, src, n);
    }
    dest[n] = '\0';
    tg_trim_utf8_tail(dest);
}

int tg_mtproto_find_user_name(const unsigned char *body,
                              unsigned long body_length,
                              unsigned long id_hi, unsigned long id_lo,
                              char *name, unsigned long name_size)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_user_summary user;
    char title[193];
    unsigned long offset;
    unsigned long users_start;
    unsigned long users_left;
    unsigned long constructor;
    unsigned long count;

    if (name == 0 || name_size == 0UL) {
        return 0;
    }
    name[0] = '\0';
    if (body == 0 || body_length < 20UL || (id_hi == 0UL && id_lo == 0UL)) {
        return 0;
    }
    /* Message/Update readers cannot always skip optional tails. Locate the
       users vector by its first User, then use the same aligned User scan as
       tg_peer_cache_scan_users, bounded by the vector's count. users follows
       messages/updates in both envelopes, so prefer the last such vector over
       lookalike bytes in message text. Empty users vectors have no names. */
    users_start = 0UL;
    users_left = 0UL;
    for (offset = 0UL; offset <= body_length - 12UL; offset += 4UL) {
        if (tg_read_u32_le(body + offset) != TG_VECTOR_CONSTRUCTOR) {
            continue;
        }
        count = tg_read_u32_le(body + offset + 4UL);
        constructor = tg_read_u32_le(body + offset + 8UL);
        /* Even userEmpty needs 12 bytes. Clamp before trusting a wire count. */
        if (count > 0UL && count <= (body_length - offset - 8UL) / 12UL &&
            (constructor == TG_USER_CONSTRUCTOR ||
             constructor == TG_USER_EMPTY_CONSTRUCTOR)) {
            users_start = offset + 8UL;
            users_left = count;
        }
    }
    for (offset = users_start; users_left > 0UL &&
         offset <= body_length - 12UL; offset += 4UL) {
        constructor = tg_read_u32_le(body + offset);
        if (constructor == TG_USER_EMPTY_CONSTRUCTOR) {
            --users_left;
            offset += 8UL;
            continue;
        }
        if (constructor != TG_USER_CONSTRUCTOR) {
            continue;
        }
        if (body_length - offset < 20UL) {
            break;
        }
        --users_left;
        /* user#020b1422 flags:# flags2:# id:long is defined above. Only the
           requested sender needs its strings read; no cache is filled. */
        if (tg_read_u32_le(body + offset + 12UL) != id_lo ||
            tg_read_u32_le(body + offset + 16UL) != id_hi) {
            offset += 16UL;
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body + offset,
                                  body_length - offset);
        if (tg_read_user_leading_from_reader(&reader, &user) !=
                TG_MTPROTO_TL_OK) {
            continue;
        }
        /* The two 96-byte fields fit whole here; the final copy alone applies
           the notification's smaller limit, before the GUI transcodes it. */
        sprintf(title, "%.95s%.1s%.95s", user.first_name,
                user.first_name[0] != '\0' && user.last_name[0] != '\0' ?
                    " " : "", user.last_name);
        tg_mtproto_copy_utf8_name(name, name_size,
                                   title[0] != '\0' ? title : user.username);
        return name[0] != '\0';
    }
    return 0;
}

#if !defined(TG_NO_GUI) /* the window's header alone shows it */
int tg_mtproto_find_user_status(const unsigned char *body,
                                unsigned long body_length,
                                unsigned long id_hi, unsigned long id_lo,
                                int *kind, unsigned long *when, int *is_bot)
{
    static tg_mtproto_user_summary user;
    tg_mtproto_tl_reader reader;
    unsigned long offset;
    unsigned long users_start = 0UL;
    unsigned long users_left = 0UL;
    unsigned long constructor;
    unsigned long count;

    if (kind == 0 || when == 0) {
        return 0;
    }
    *kind = TG_MTPROTO_USER_STATUS_UNKNOWN;
    *when = 0UL;
    if (is_bot != 0) {
        *is_bot = 0;
    }
    if (body == 0 || body_length < 20UL || (id_hi == 0UL && id_lo == 0UL)) {
        return 0;
    }
    /* The users vector is found as tg_mtproto_find_user_name finds it: the
       last vector that opens with a User. */
    for (offset = 0UL; offset <= body_length - 12UL; offset += 4UL) {
        if (tg_read_u32_le(body + offset) != TG_VECTOR_CONSTRUCTOR) {
            continue;
        }
        count = tg_read_u32_le(body + offset + 4UL);
        constructor = tg_read_u32_le(body + offset + 8UL);
        if (count > 0UL && count <= (body_length - offset - 8UL) / 12UL &&
            (constructor == TG_USER_CONSTRUCTOR ||
             constructor == TG_USER_EMPTY_CONSTRUCTOR)) {
            users_start = offset + 8UL;
            users_left = count;
        }
    }
    for (offset = users_start; users_left > 0UL &&
         offset <= body_length - 12UL; offset += 4UL) {
        constructor = tg_read_u32_le(body + offset);
        if (constructor == TG_USER_EMPTY_CONSTRUCTOR) {
            --users_left;
            offset += 8UL;
            continue;
        }
        if (constructor != TG_USER_CONSTRUCTOR) {
            continue;
        }
        if (body_length - offset < 20UL) {
            break;
        }
        --users_left;
        if (tg_read_u32_le(body + offset + 12UL) != id_lo ||
            tg_read_u32_le(body + offset + 16UL) != id_hi) {
            offset += 16UL;
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body + offset,
                                  body_length - offset);
        /* The status stands before the fields this reader may not get
           through: what it read up to there is good either way. */
        (void)tg_read_user_summary_from_reader(&reader, &user);
        if (user.id_hi != id_hi || user.id_lo != id_lo) {
            continue;
        }
        if (is_bot != 0) {
            *is_bot = user.is_bot;
        }
        *kind = user.status_kind;
        *when = user.status_time;
        return user.status_kind != TG_MTPROTO_USER_STATUS_UNKNOWN ||
               user.is_bot;
    }
    return 0;
}
#endif /* !TG_NO_GUI */

static int tg_peer_cache_apply_chat(tg_mtproto_peer_cache *cache,
                                    unsigned long peer_constructor,
                                    unsigned long id_hi,
                                    unsigned long id_lo,
                                    unsigned long access_hash_hi,
                                    unsigned long access_hash_lo,
                                    int has_access_hash,
                                    const char *title,
                                    const char *username)
{
    tg_mtproto_peer_cache_entry *entry;

    entry = tg_peer_cache_find(cache, peer_constructor, id_hi, id_lo);
    if (entry == 0) {
        if (!cache->collect_all) {
            return 0;
        }
        entry = tg_peer_cache_add(cache, peer_constructor, id_hi, id_lo);
        if (entry == 0) {
            return 0;
        }
        entry->from_dialog = 1;
    } else if (!entry->from_dialog && !cache->collect_all) {
        return 0;
    }
    entry->has_access_hash = has_access_hash;
    entry->access_hash_hi = access_hash_hi;
    entry->access_hash_lo = access_hash_lo;
    tg_peer_cache_copy_text(entry->title, sizeof(entry->title), title);
    tg_peer_cache_copy_text(entry->username, sizeof(entry->username),
                            username);
    return 1;
}

/* Global avatar-thumb store: the dialog scanners run on function-local static
   caches the GUI cannot reach, so captured stripped thumbs ALSO land here,
   keyed by peer id -- the stable key the sidebar rows already carry
   (chat->peer_id_hi/lo). Fixed table, same-id updates reuse their slot,
   round-robin eviction when full. ~8 KB static. */
/* Sized to hold the WHOLE sidebar plus the transient captures that share the
   store (group members, message senders): with only 64 slots the round-robin
   eviction let a busy group's members push the sidebar chats' thumbs out
   before the at-close save, so previews went missing across restarts.
   ~152 bytes per slot. */
#if defined(__m68k__)
#define TG_AVATAR_STORE_MAX 128 /* ~19 KB static */
#else
#define TG_AVATAR_STORE_MAX 256 /* ~38 KB static */
#endif
typedef struct tg_avatar_slot {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long photo_id_hi; /* for the v2 getFile + disk-cache key */
    unsigned long photo_id_lo;
    unsigned long dc_id;
    unsigned long len; /* 0 = free slot */
    unsigned char thumb[TG_MTPROTO_STRIPPED_MAX];
} tg_avatar_slot;
static tg_avatar_slot tg_avatar_store[TG_AVATAR_STORE_MAX];
static unsigned long tg_avatar_store_next = 0UL;
/* Bumped on every store_put: lets the renderer's negative cache know when a
   retry is worth it (new thumbs arrived) instead of re-probing disk+store on
   every repaint -- that per-repaint fopen() was crushing OS3. */
static unsigned long tg_avatar_store_gen = 1UL;

unsigned long tg_mtproto_avatar_store_generation(void)
{
    return tg_avatar_store_gen;
}

/* The chats of the main list keep their thumbs. The address book or the
   Archive read in between (a hundred people and more, each with a thumb)
   pushed every one of them out of the store, and back in the list their
   avatars stayed initials (seen on a Vampire). Up to half the store is
   kept so; the other half takes what comes and goes. */
#define TG_AVATAR_KEEP_MAX (TG_AVATAR_STORE_MAX / 2)
static unsigned long tg_avatar_keep_hi[TG_AVATAR_KEEP_MAX];
static unsigned long tg_avatar_keep_lo[TG_AVATAR_KEEP_MAX];
static unsigned long tg_avatar_keep_n = 0UL;

void tg_mtproto_avatar_keep_clear(void)
{
    tg_avatar_keep_n = 0UL;
}

void tg_mtproto_avatar_keep(unsigned long id_hi, unsigned long id_lo)
{
    if (tg_avatar_keep_n < TG_AVATAR_KEEP_MAX && (id_hi != 0UL || id_lo != 0UL)) {
        tg_avatar_keep_hi[tg_avatar_keep_n] = id_hi;
        tg_avatar_keep_lo[tg_avatar_keep_n] = id_lo;
        ++tg_avatar_keep_n;
    }
}

static int tg_avatar_kept(unsigned long id_hi, unsigned long id_lo)
{
    unsigned long i;

    for (i = 0UL; i < tg_avatar_keep_n; ++i) {
        if (tg_avatar_keep_hi[i] == id_hi && tg_avatar_keep_lo[i] == id_lo) {
            return 1;
        }
    }
    return 0;
}

static void tg_avatar_store_put(unsigned long id_hi, unsigned long id_lo,
                                const unsigned char *thumb, unsigned long len,
                                unsigned long photo_id_hi,
                                unsigned long photo_id_lo,
                                unsigned long dc_id)
{
    unsigned long i;
    tg_avatar_slot *slot = 0;

    if (thumb == 0 || len == 0UL || len > TG_MTPROTO_STRIPPED_MAX) {
        return;
    }
    for (i = 0UL; i < TG_AVATAR_STORE_MAX; ++i) {
        if (tg_avatar_store[i].len != 0UL &&
            tg_avatar_store[i].id_hi == id_hi &&
            tg_avatar_store[i].id_lo == id_lo) {
            slot = &tg_avatar_store[i];
            break;
        }
        if (slot == 0 && tg_avatar_store[i].len == 0UL) {
            slot = &tg_avatar_store[i];
        }
    }
    if (slot == 0) {
        /* the oldest one out, passing over the main list's: they are at
           most half the store, so one of the others is always there */
        for (i = 0UL; i < TG_AVATAR_STORE_MAX; ++i) {
            slot = &tg_avatar_store[tg_avatar_store_next % TG_AVATAR_STORE_MAX];
            ++tg_avatar_store_next;
            if (!tg_avatar_kept(slot->id_hi, slot->id_lo)) {
                break;
            }
        }
    }
    ++tg_avatar_store_gen;
    slot->id_hi = id_hi;
    slot->id_lo = id_lo;
    slot->photo_id_hi = photo_id_hi;
    slot->photo_id_lo = photo_id_lo;
    slot->dc_id = dc_id;
    memcpy(slot->thumb, thumb, len);
    slot->len = len;
}

void tg_mtproto_avatar_offer(unsigned long id_hi, unsigned long id_lo,
                             const unsigned char *thumb, unsigned long len,
                             unsigned long photo_id_hi,
                             unsigned long photo_id_lo, unsigned long dc_id)
{
    const unsigned char *held;
    unsigned long held_len;

    /* the same thumb already there: nothing changes, and the window's
       pictures are not built again */
    if (tg_mtproto_avatar_thumb_lookup(id_hi, id_lo, &held, &held_len) &&
        held_len == len && held != 0 && thumb != 0 &&
        memcmp(held, thumb, (size_t)len) == 0) {
        return;
    }
    tg_avatar_store_put(id_hi, id_lo, thumb, len, photo_id_hi, photo_id_lo,
                        dc_id);
}

int tg_mtproto_avatar_meta_lookup(unsigned long id_hi, unsigned long id_lo,
                                  unsigned long *photo_id_hi,
                                  unsigned long *photo_id_lo,
                                  unsigned long *dc_id)
{
    unsigned long i;

    for (i = 0UL; i < TG_AVATAR_STORE_MAX; ++i) {
        if (tg_avatar_store[i].len != 0UL &&
            tg_avatar_store[i].id_hi == id_hi &&
            tg_avatar_store[i].id_lo == id_lo) {
            *photo_id_hi = tg_avatar_store[i].photo_id_hi;
            *photo_id_lo = tg_avatar_store[i].photo_id_lo;
            *dc_id = tg_avatar_store[i].dc_id;
            return 1;
        }
    }
    return 0;
}

/* Persistence for the thumb store (data/telegram-thumbs.bin): a raw dump of
   the slot array, machine-local by nature (never travels between systems, so
   layout/endianness stay the compiler's own). The version byte invalidates
   the cache when the slot struct changes -- worst case the previews simply
   re-capture. Blurred previews thus survive client restarts, matching the
   crisp on-disk photos. */
#define TG_AVATAR_STORE_FILE "data/telegram-thumbs.bin"
#define TG_AVATAR_STORE_VERSION 1UL

void tg_mtproto_avatar_store_save(void)
{
    FILE *f;
    unsigned long header[2];

    f = tg_file_fopen_replace(TG_AVATAR_STORE_FILE, "wb");
    if (f == 0) {
        return;
    }
    header[0] = TG_AVATAR_STORE_VERSION;
    header[1] = sizeof(tg_avatar_slot);
    if (fwrite(header, sizeof(header), 1, f) == 1) {
        (void)fwrite(tg_avatar_store, sizeof(tg_avatar_store), 1, f);
    }
    fclose(f);
}

void tg_mtproto_avatar_store_load(void)
{
    FILE *f;
    unsigned long header[2];

    f = fopen(TG_AVATAR_STORE_FILE, "rb");
    if (f == 0) {
        return;
    }
    if (fread(header, sizeof(header), 1, f) == 1 &&
        header[0] == TG_AVATAR_STORE_VERSION &&
        header[1] == sizeof(tg_avatar_slot)) {
        if (fread(tg_avatar_store, sizeof(tg_avatar_store), 1, f) != 1) {
            memset(tg_avatar_store, 0, sizeof(tg_avatar_store));
        }
    }
    fclose(f);
}

int tg_mtproto_avatar_thumb_lookup(unsigned long id_hi, unsigned long id_lo,
                                   const unsigned char **thumb,
                                   unsigned long *len)
{
    unsigned long i;

    for (i = 0UL; i < TG_AVATAR_STORE_MAX; ++i) {
        if (tg_avatar_store[i].len != 0UL &&
            tg_avatar_store[i].id_hi == id_hi &&
            tg_avatar_store[i].id_lo == id_lo) {
            *thumb = tg_avatar_store[i].thumb;
            *len = tg_avatar_store[i].len;
            return 1;
        }
    }
    return 0;
}

/* chat#/channel#: the photo:ChatPhoto field follows right after the leading
   fields the scanner reads (title / optional username), so capture it into the
   just-applied cache entry. BEST-EFFORT by design: any parse hiccup here simply
   stops the capture -- the chat itself is already applied and the scanner's
   resync finds the next object exactly as it did when this field was skipped.
   chatPhoto#1c6e1c11 flags:# has_video:flags.0?true photo_id:long
   stripped_thumb:flags.1?bytes dc_id:int. */
static void tg_chat_photo_capture(tg_mtproto_tl_reader *reader,
                                  tg_mtproto_peer_cache *cache,
                                  unsigned long peer_constructor,
                                  unsigned long id_hi,
                                  unsigned long id_lo)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long ph_hi;
    unsigned long ph_lo;
    unsigned long dc;
    const unsigned char *thumb;
    unsigned long thumb_len;
    tg_mtproto_peer_cache_entry *entry;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_CHAT_PHOTO_CONSTRUCTOR) {
        return; /* empty/absent photo: keep the initials */
    }
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &ph_hi, &ph_lo) != TG_MTPROTO_TL_OK) {
        return;
    }
    thumb = 0;
    thumb_len = 0UL;
    if ((flags & 2UL) != 0UL &&
        tg_mtproto_tl_read_bytes(reader, &thumb, &thumb_len) !=
            TG_MTPROTO_TL_OK) {
        return;
    }
    if (tg_mtproto_tl_read_u32(reader, &dc) != TG_MTPROTO_TL_OK) {
        return;
    }
    entry = tg_peer_cache_find(cache, peer_constructor, id_hi, id_lo);
    if (entry == 0) {
        return;
    }
    entry->photo_id_hi = ph_hi;
    entry->photo_id_lo = ph_lo;
    entry->photo_dc_id = dc;
    if (thumb_len > 0UL && thumb_len <= TG_MTPROTO_STRIPPED_MAX) {
        memcpy(entry->stripped, thumb, thumb_len);
        entry->stripped_len = thumb_len;
        tg_avatar_store_put(id_hi, id_lo, thumb, thumb_len,
                            ph_hi, ph_lo, dc);
    }
}

/* The forums met this run: a small table, the oldest out when it is full
   (a forum that falls out is learnt again from the next reply naming it). */
#if defined(__m68k__)
#define TG_FORUMS_MAX 16
#else
#define TG_FORUMS_MAX 48
#endif
static unsigned long tg_forum_ids[TG_FORUMS_MAX][2];
static int tg_forum_count = 0;

int tg_mtproto_channel_is_forum(unsigned long id_hi, unsigned long id_lo)
{
    int i;

    for (i = 0; i < tg_forum_count; ++i) {
        if (tg_forum_ids[i][0] == id_hi && tg_forum_ids[i][1] == id_lo) {
            return 1;
        }
    }
    return 0;
}

void tg_mtproto_channel_note_forum(unsigned long id_hi, unsigned long id_lo,
                                   int forum)
{
    int i;

    for (i = 0; i < tg_forum_count; ++i) {
        if (tg_forum_ids[i][0] == id_hi && tg_forum_ids[i][1] == id_lo) {
            break;
        }
    }
    if (i < tg_forum_count) {
        if (!forum) { /* no longer a forum: out of the table */
            memmove(tg_forum_ids[i], tg_forum_ids[i + 1],
                    sizeof(tg_forum_ids[0]) *
                        (size_t)(tg_forum_count - i - 1));
            --tg_forum_count;
        }
        return;
    }
    if (!forum || (id_hi == 0UL && id_lo == 0UL)) {
        return;
    }
    if (tg_forum_count == TG_FORUMS_MAX) {
        memmove(tg_forum_ids[0], tg_forum_ids[1],
                sizeof(tg_forum_ids[0]) * (size_t)(TG_FORUMS_MAX - 1));
        --tg_forum_count;
    }
    tg_forum_ids[tg_forum_count][0] = id_hi;
    tg_forum_ids[tg_forum_count][1] = id_lo;
    ++tg_forum_count;
}

static tg_mtproto_tl_status tg_read_chat_leading_from_reader(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_peer_cache *cache)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long flags2;
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    char title[128];
    char username[96];
    int has_access_hash;

    title[0] = '\0';
    username[0] = '\0';
    access_hash_hi = 0UL;
    access_hash_lo = 0UL;
    has_access_hash = 0;
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (constructor) {
    case TG_CHAT_CONSTRUCTOR:
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(reader, &id_hi, &id_lo) !=
                TG_MTPROTO_TL_OK ||
            tg_read_string_copy(reader, title, sizeof(title)) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        (void)flags;
        if (!tg_peer_cache_apply_chat(cache, TG_PEER_CHAT_CONSTRUCTOR,
                                      id_hi, id_lo, 0UL, 0UL, 0, title,
                                      username)) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        tg_chat_photo_capture(reader, cache, TG_PEER_CHAT_CONSTRUCTOR,
                              id_hi, id_lo);
        return TG_MTPROTO_TL_OK;
    case TG_CHANNEL_CONSTRUCTOR:
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &flags2) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(reader, &id_hi, &id_lo) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & (1UL << 13)) != 0UL) {
            if (tg_mtproto_tl_read_u64(reader, &access_hash_hi,
                                       &access_hash_lo) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            has_access_hash = 1;
        }
        if (tg_read_string_copy(reader, title, sizeof(title)) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & (1UL << 6)) != 0UL &&
            tg_read_string_copy(reader, username, sizeof(username)) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        /* forum:flags.30. A min constructor (flags.12) may leave flags
           out, so it only ever says yes. */
        if ((flags & (1UL << 30)) != 0UL || (flags & (1UL << 12)) == 0UL) {
            tg_mtproto_channel_note_forum(id_hi, id_lo,
                                          (flags & (1UL << 30)) != 0UL);
        }
        (void)flags2;
        if (!tg_peer_cache_apply_chat(cache, TG_PEER_CHANNEL_CONSTRUCTOR,
                                      id_hi, id_lo, access_hash_hi,
                                      access_hash_lo, has_access_hash,
                                      title, username)) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & (1UL << 12)) == 0UL) { /* not min: broadcast:flags.5 */
            tg_mtproto_peer_cache_entry *entry = tg_peer_cache_find(
                cache, TG_PEER_CHANNEL_CONSTRUCTOR, id_hi, id_lo);

            if (entry != 0) {
                entry->kind = (flags & (1UL << 5)) != 0UL
                                  ? TG_MTPROTO_PEER_KIND_BROADCAST
                                  : TG_MTPROTO_PEER_KIND_GROUP;
            }
        }
        tg_chat_photo_capture(reader, cache, TG_PEER_CHANNEL_CONSTRUCTOR,
                              id_hi, id_lo);
        return TG_MTPROTO_TL_OK;
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

static unsigned long tg_peer_cache_scan_chats(const unsigned char *body,
                                              unsigned long body_length,
                                              tg_mtproto_peer_cache *cache)
{
    tg_mtproto_tl_reader reader;
    unsigned long offset;
    unsigned long constructor;
    unsigned long updated;

    if (body == 0 || cache == 0 || body_length < 20UL) {
        return 0UL;
    }
    updated = 0UL;
    for (offset = 0UL; offset + 20UL <= body_length; offset += 4UL) {
        constructor = tg_read_u32_le(body + offset);
        if (constructor != TG_CHAT_CONSTRUCTOR &&
            constructor != TG_CHANNEL_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body + offset,
                                  body_length - offset);
        if (tg_read_chat_leading_from_reader(&reader, cache) ==
            TG_MTPROTO_TL_OK) {
            ++updated;
        }
    }
    return updated;
}

static tg_mtproto_tl_status tg_read_peer_cache_chat(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_peer_cache *cache)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    tg_mtproto_peer_cache_entry *entry;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (constructor) {
    case TG_CHAT_EMPTY_CONSTRUCTOR:
        if (tg_mtproto_tl_read_u64(reader, &id_hi, &id_lo) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        (void)tg_peer_cache_add(cache, TG_PEER_CHAT_CONSTRUCTOR, id_hi, id_lo);
        return TG_MTPROTO_TL_OK;
    case TG_CHAT_FORBIDDEN_CONSTRUCTOR:
        if (tg_mtproto_tl_read_u64(reader, &id_hi, &id_lo) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        entry = tg_peer_cache_add(cache, TG_PEER_CHAT_CONSTRUCTOR, id_hi,
                                  id_lo);
        if (entry == 0) {
            return tg_skip_string(reader);
        }
        return tg_read_string_copy(reader, entry->title,
                                   sizeof(entry->title));
    case TG_CHANNEL_FORBIDDEN_CONSTRUCTOR:
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(reader, &id_hi, &id_lo) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(reader, &access_hash_hi,
                                   &access_hash_lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        entry = tg_peer_cache_add(cache, TG_PEER_CHANNEL_CONSTRUCTOR, id_hi,
                                  id_lo);
        if (entry == 0) {
            return tg_skip_string(reader);
        }
        entry->has_access_hash = 1;
        entry->access_hash_hi = access_hash_hi;
        entry->access_hash_lo = access_hash_lo;
        if (tg_read_string_copy(reader, entry->title, sizeof(entry->title)) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & (1UL << 16)) != 0UL &&
            tg_mtproto_tl_read_u32(reader, &id_lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

/*
 * Message text entities (bold/italic/code/strike) use internal control-byte
 * markers, so printable punctuation stays text in both front-ends. Telegram
 * entity offsets/lengths are UTF-16 code units over the UTF-8 body, so the
 * marker pass maps them to byte positions.
 */
#define TG_MSG_ENT_NONE   0UL
#define TG_MSG_ENT_BOLD   1UL
#define TG_MSG_ENT_ITALIC 2UL
#define TG_MSG_ENT_CODE   3UL /* inline code + pre block */
#define TG_MSG_ENT_STRIKE 4UL
#define TG_MSG_ENT_SPOILER 5UL
#define TG_MSG_ENT_LINK 6UL /* words that are a link: the address is in url */
#define TG_MSG_ENT_UNDERLINE 7UL
#define TG_MSG_ENT_MENTION_NAME 8UL /* a person by name: user in user_hi/lo */
#define TG_MSG_LINK_NOTES_MAX 9 /* the addresses written out under a text */
#define TG_MSG_LINK_URL_MAX 255UL
#define TG_MSG_ENTITY_MAX 24

typedef struct tg_msg_entity {
    unsigned long type; /* TG_MSG_ENT_* */
    unsigned long off;  /* UTF-16 code units from the start of the body */
    unsigned long len;  /* UTF-16 code units */
    const unsigned char *url; /* TG_MSG_ENT_LINK: the address, as it came; */
    unsigned long url_len;    /* TG_MSG_ENT_CODE: a block's language */
    unsigned long user_hi;    /* TG_MSG_ENT_MENTION_NAME: whose name */
    unsigned long user_lo;
} tg_msg_entity;

/* 1 when a block's language can stand as its first line: a short word of
   letters, digits and + # . - _ (what the composer reads back as one). */
static int tg_msg_lang_ok(const tg_msg_entity *ent)
{
    unsigned long k;

    if (ent->type != TG_MSG_ENT_CODE || ent->url == 0 ||
        ent->url_len == 0UL || ent->url_len > 20UL) {
        return 0;
    }
    for (k = 0UL; k < ent->url_len; ++k) {
        unsigned char c = ent->url[k];

        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') || c == '+' || c == '#' || c == '.' ||
              c == '-' || c == '_')) {
            return 0;
        }
    }
    return 1;
}

/* The 1-char marker for a styled entity, or 0 for entities we leave as plain
   text (mentions, links, hashtags ... already readable as their own text). */
static char tg_msg_entity_marker(unsigned long type)
{
    switch (type) {
    case TG_MSG_ENT_BOLD:
        return TG_TEXT_MARKER_BOLD;
    case TG_MSG_ENT_ITALIC:
        return TG_TEXT_MARKER_ITALIC;
    case TG_MSG_ENT_CODE:
        return TG_TEXT_MARKER_CODE;
    case TG_MSG_ENT_STRIKE:
        return TG_TEXT_MARKER_STRIKE;
    case TG_MSG_ENT_SPOILER:
        return TG_TEXT_MARKER_SPOILER;
    case TG_MSG_ENT_LINK:
        return TG_TEXT_MARKER_LINK;
    case TG_MSG_ENT_UNDERLINE:
        return TG_TEXT_MARKER_UNDERLINE;
    default:
        return 0;
    }
}

/* Keep byte and UTF-16 offsets intact while making entity markers impossible
   to inject as message text. This also runs on bodies with no entities. */
static void tg_msg_sanitize_markers(char *text)
{
    unsigned long i;

    for (i = 0UL; text[i] != '\0'; ++i) {
        if (TG_TEXT_IS_MARKER(text[i])) {
            text[i] = ' ';
        }
    }
}

/* Length in bytes of the UTF-8 sequence starting at s[0], and how many UTF-16
   code units it represents (2 for astral planes via a surrogate pair, else 1).
   Malformed lead/continuation bytes are treated as a single 1-unit byte. */
static unsigned long tg_utf8_step(const unsigned char *s,
                                  unsigned long *utf16_units)
{
    unsigned char c = s[0];

    if (c < 0x80U) {
        *utf16_units = 1UL;
        return 1UL;
    }
    if ((c & 0xE0U) == 0xC0U) {
        *utf16_units = 1UL;
        return 2UL;
    }
    if ((c & 0xF0U) == 0xE0U) {
        *utf16_units = 1UL;
        return 3UL;
    }
    if ((c & 0xF8U) == 0xF0U) {
        *utf16_units = 2UL;
        return 4UL;
    }
    *utf16_units = 1UL;
    return 1UL;
}

/* A message body longer than its buffer ends with this, so the reader knows
   the rest is there on the other clients. */
#define TG_MSG_CUT_MARK " [...]"

/* Ends a cut body with TG_MSG_CUT_MARK. Room is left after it for the style
   markers of every entity, so the styling pass cannot push it out again.
   Returns the UTF-16 length of the text kept before the mark. */
static unsigned long tg_mark_cut_text(char *text, unsigned long size)
{
    const unsigned long room =
        (unsigned long)sizeof(TG_MSG_CUT_MARK) + (2UL * TG_MSG_ENTITY_MAX);
    unsigned long n;
    unsigned long i;
    unsigned long units;
    unsigned long step_units;
    unsigned int back;

    n = (unsigned long)strlen(text);
    if (size <= room) {
        return 0UL;
    }
    if (n + room > size) {
        n = size - room;
        for (back = 0U; back < 3U && n > 0UL &&
                        ((unsigned char)text[n] & 0xC0U) == 0x80U;
             ++back) {
            --n;
        }
    }
    units = 0UL;
    for (i = 0UL; i < n;) {
        i += tg_utf8_step((const unsigned char *)text + i, &step_units);
        units += step_units;
    }
    memcpy(text + n, TG_MSG_CUT_MARK, sizeof(TG_MSG_CUT_MARK));
    return units;
}

/* Keeps the styled spans of a cut body inside the part that was kept, so no
   marker lands in the cut mark. */
static void tg_clamp_entities(tg_msg_entity *ents, int count,
                              unsigned long kept_units)
{
    int e;

    for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
        if (ents[e].off >= kept_units) {
            ents[e].len = 0UL;
        } else if (ents[e].len > kept_units - ents[e].off) {
            ents[e].len = kept_units - ents[e].off;
        }
    }
}

/* 1 when the bytes of `url` stand in `text` as they are: a link whose
   address the reader already sees needs no line of its own. */
static int tg_msg_text_shows(const char *text, const unsigned char *url,
                             unsigned long url_len)
{
    unsigned long n = (unsigned long)strlen(text);
    unsigned long i;

    if (url_len == 0UL || url_len > n) {
        return 0;
    }
    for (i = 0UL; i + url_len <= n; ++i) {
        if (memcmp(text + i, url, (size_t)url_len) == 0) {
            return 1;
        }
    }
    return 0;
}

/* What stands after the text being marked (a link preview's lines, a
   file's label), while a caption is marked apart from it: an address shown
   there needs no line of its own either. */
static const char *tg_msg_also_shown = 0;

/* Numbers the links with a text of their own, 1 to 9 in the order they
   come: note[e] is the number, 0 for a link left as plain words (its
   address already stands in the text, it is too long, or there are too
   many). None is numbered when the words' marks and the addresses would
   not fit the buffer with the text: a reference without its address
   would point at nothing. */
static void tg_msg_number_links(const char *text, unsigned long size,
                                const tg_msg_entity *ents, int count,
                                char *note)
{
    unsigned long need = (unsigned long)strlen(text) + 1UL;
    int next = 1;
    int e;

    for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
        need += tg_msg_entity_marker(ents[e].type) != 0 ? 2UL : 0UL;
        need += tg_msg_lang_ok(&ents[e]) ? ents[e].url_len + 2UL : 0UL;
    }
    for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
        if (ents[e].type != TG_MSG_ENT_LINK || ents[e].len == 0UL ||
            ents[e].url == 0 || ents[e].url_len == 0UL ||
            ents[e].url_len > TG_MSG_LINK_URL_MAX ||
            next > TG_MSG_LINK_NOTES_MAX ||
            tg_msg_text_shows(text, ents[e].url, ents[e].url_len) ||
            (tg_msg_also_shown != 0 &&
             tg_msg_text_shows(tg_msg_also_shown, ents[e].url,
                               ents[e].url_len))) {
            continue;
        }
        note[e] = (char)next++;
        need += 3UL + 6UL + ents[e].url_len; /* "[n]", "\n" mark "[n] " */
    }
    if (need > size || need > TG_MTPROTO_MESSAGE_TEXT_MAX) {
        for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
            note[e] = 0;
        }
    }
}

/* Rewrite text in place, inserting open/close markers around styled spans. The
   "opened" bookkeeping guarantees balanced markers even if a malformed entity
   reaches past the end of the body. A link with a text of its own gets its
   marks around the words, "[n]" after them, and its address on a line
   after the text. */
/* The people a message names (messageEntityMentionName), gathered while
   armed: an edit asks for its message once and gives them back to the
   composer, so that the names it sends again still say whose they are. */
static int tg_msg_mention_capture = 0;
static tg_mtproto_mention_name
    tg_msg_mention_names[TG_MTPROTO_SEND_MENTIONS_MAX];
static int tg_msg_mention_name_count = 0;

void tg_mtproto_mention_capture(int on)
{
    tg_msg_mention_capture = on != 0;
    if (on) {
        tg_msg_mention_name_count = 0;
    }
}

int tg_mtproto_mention_names(const tg_mtproto_mention_name **list)
{
    if (list != 0) {
        *list = tg_msg_mention_names;
    }
    return tg_msg_mention_name_count;
}

/* The byte of a UTF-8 text where its UTF-16 unit `units` starts (the end
   when it is past it). */
static unsigned long tg_msg_byte_of_unit(const char *text,
                                         unsigned long units)
{
    unsigned long b = 0UL;
    unsigned long u = 0UL;

    while (text[b] != '\0' && u < units) {
        unsigned long step_units;
        unsigned long step = tg_utf8_step((const unsigned char *)text + b,
                                          &step_units);

        b += step;
        u += step_units;
    }
    return b;
}

/* The names the entities give, out of the text as it came (UTF-8). */
static void tg_msg_mention_gather(const char *text, const tg_msg_entity *ents,
                                  int count)
{
    int e;

    for (e = 0; e < count && e < TG_MSG_ENTITY_MAX &&
                tg_msg_mention_name_count < TG_MTPROTO_SEND_MENTIONS_MAX;
         ++e) {
        tg_mtproto_mention_name *slot;
        unsigned long from;
        unsigned long to;
        unsigned long n;

        if (ents[e].type != TG_MSG_ENT_MENTION_NAME) {
            continue;
        }
        from = tg_msg_byte_of_unit(text, ents[e].off);
        to = tg_msg_byte_of_unit(text, ents[e].off + ents[e].len);
        if (to <= from) {
            continue;
        }
        slot = &tg_msg_mention_names[tg_msg_mention_name_count];
        n = to - from;
        if (n >= sizeof(slot->name)) {
            n = sizeof(slot->name) - 1UL;
            while (n > 0UL &&
                   ((unsigned char)text[from + n] & 0xC0U) == 0x80U) {
                --n; /* not inside a character */
            }
        }
        memcpy(slot->name, text + from, (size_t)n);
        slot->name[n] = '\0';
        slot->user_hi = ents[e].user_hi;
        slot->user_lo = ents[e].user_lo;
        ++tg_msg_mention_name_count;
    }
}

static void tg_apply_entity_markers(char *text, unsigned long size,
                                    const tg_msg_entity *ents, int count)
{
    static char buf[TG_MTPROTO_MESSAGE_TEXT_MAX];
    char opened[TG_MSG_ENTITY_MAX];
    char note[TG_MSG_ENTITY_MAX]; /* a link's number, 0 = not written out */
    unsigned long bi = 0UL; /* output byte index */
    unsigned long ti = 0UL; /* input byte index */
    unsigned long u16 = 0UL; /* UTF-16 position in the body */
    int e;

    if (tg_msg_mention_capture) {
        tg_msg_mention_gather(text, ents, count);
    }
    tg_msg_sanitize_markers(text);
    for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
        opened[e] = 0;
        note[e] = 0;
    }
    tg_msg_number_links(text, size, ents, count, note);
    for (;;) {
        /* Closes before opens at the same position so adjacent spans abut. */
        for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
            char m;
            if (opened[e] && ents[e].off + ents[e].len == u16 &&
                (m = tg_msg_entity_marker(ents[e].type)) != 0) {
                if (bi + 1UL < sizeof(buf)) {
                    buf[bi++] = m;
                }
                if (note[e] != 0 && bi + 4UL < sizeof(buf)) {
                    buf[bi++] = '[';
                    buf[bi++] = (char)('0' + note[e]);
                    buf[bi++] = ']';
                }
                opened[e] = 0;
            }
        }
        for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
            char m;
            if (!opened[e] && ents[e].off == u16 && ents[e].len > 0UL &&
                (ents[e].type != TG_MSG_ENT_LINK || note[e] != 0) &&
                (m = tg_msg_entity_marker(ents[e].type)) != 0) {
                if (bi + 1UL < sizeof(buf)) {
                    buf[bi++] = m;
                }
                if (tg_msg_lang_ok(&ents[e]) &&
                    bi + ents[e].url_len + 3UL < sizeof(buf)) {
                    /* a block's language: its first line, with the mark
                       that tells it from a line of the code */
                    memcpy(buf + bi, ents[e].url, (size_t)ents[e].url_len);
                    bi += ents[e].url_len;
                    buf[bi++] = TG_TEXT_MARKER_NOTE;
                    buf[bi++] = '\n';
                }
                opened[e] = 1;
            }
        }
        if (text[ti] == '\0') {
            break;
        }
        {
            unsigned long units;
            unsigned long n = tg_utf8_step((const unsigned char *)text + ti,
                                           &units);
            unsigned long k;
            if (bi + n >= sizeof(buf)) {
                /* the character does not fit whole: the text stops
                   before it rather than keep half of it */
                break;
            }
            for (k = 0UL; k < n && text[ti] != '\0'; ++k) {
                buf[bi++] = text[ti];
                ++ti;
            }
            u16 += units;
        }
    }
    /* Close any span the body ended inside of. */
    for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
        char m;
        if (opened[e] && (m = tg_msg_entity_marker(ents[e].type)) != 0) {
            if (bi + 1UL < sizeof(buf)) {
                buf[bi++] = m;
            }
            if (note[e] != 0 && bi + 4UL < sizeof(buf)) {
                buf[bi++] = '[';
                buf[bi++] = (char)('0' + note[e]);
                buf[bi++] = ']';
            }
        }
    }
    /* The addresses of the links with a text of their own, a line each,
       after a mark that tells them from the body. */
    {
        int first = 1;

        for (e = 0; e < count && e < TG_MSG_ENTITY_MAX; ++e) {
            unsigned long k;

            if (note[e] == 0 ||
                bi + ents[e].url_len + 8UL >= sizeof(buf)) {
                continue;
            }
            buf[bi++] = '\n';
            if (first) {
                buf[bi++] = TG_TEXT_MARKER_NOTE;
                first = 0;
            }
            buf[bi++] = '[';
            buf[bi++] = (char)('0' + note[e]);
            buf[bi++] = ']';
            buf[bi++] = ' ';
            for (k = 0UL; k < ents[e].url_len; ++k) {
                unsigned char c = ents[e].url[k];

                if (c > 0x20U && c != 0x7fU) {
                    buf[bi++] = (char)c;
                }
            }
        }
    }
    buf[bi] = '\0';
    for (ti = 0UL; ti + 1UL < size && buf[ti] != '\0'; ++ti) {
        text[ti] = buf[ti];
    }
    text[ti] = '\0';
}

/* Read a vector<MessageEntity>. When ents/count are non-NULL the styled spans
   (bold/italic/code/strike) are captured for tg_apply_entity_markers; passing
   NULL skips the vector (consuming its bytes). */
static tg_mtproto_tl_status tg_read_message_entity_vector(
    tg_mtproto_tl_reader *reader, tg_msg_entity *ents, int max, int *count)
{
    unsigned long n;
    unsigned long constructor;
    unsigned long off;
    unsigned long len;
    unsigned long scratch_hi;
    unsigned long scratch_lo;
    unsigned long i;

    if (count != 0) {
        *count = 0;
    }
    if (tg_read_vector_count(reader, &n) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < n; ++i) {
        unsigned long type = TG_MSG_ENT_NONE;
        const unsigned char *url = 0;
        unsigned long url_len = 0UL;

        scratch_hi = 0UL;
        scratch_lo = 0UL;

        if (tg_mtproto_tl_read_u32(reader, &constructor) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        /* messageEntityBlockquote#f1ccaaac flags:# collapsed:flags.0?true
           offset:int length:int: the one entity whose flags come before
           its place. Read as the others it was an unknown constructor, and
           a message with a quote lost every entity and what follows them
           (its reactions among the rest). */
        if (constructor == 0xf1ccaaacUL &&
            tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (tg_mtproto_tl_read_u32(reader, &off) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &len) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        switch (constructor) {
        case 0x73924be0UL: /* messageEntityPre (offset,length,language) */
            type = TG_MSG_ENT_CODE;
            if (tg_mtproto_tl_read_bytes(reader, &url, &url_len) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            break;
        case 0x76a6d327UL: /* messageEntityTextUrl (offset,length,url) */
            if (tg_mtproto_tl_read_bytes(reader, &url, &url_len) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            type = TG_MSG_ENT_LINK;
            break;
        case 0xdc7b1140UL: /* messageEntityMentionName user_id:long */
            if (tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            /* kept only while an edit gathers the names: otherwise it
               would take the place of a style in a full list */
            type = tg_msg_mention_capture ? TG_MSG_ENT_MENTION_NAME
                                          : TG_MSG_ENT_NONE;
            break;
        case 0xc8cf05f8UL: /* messageEntityCustomEmoji */
            if (tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            break;
        case 0x9c4e7e8bUL: /* messageEntityUnderline */
            type = TG_MSG_ENT_UNDERLINE;
            break;
        case 0xbd610bc9UL: /* messageEntityBold */
            type = TG_MSG_ENT_BOLD;
            break;
        case 0x826f8b60UL: /* messageEntityItalic */
            type = TG_MSG_ENT_ITALIC;
            break;
        case 0x28a20571UL: /* messageEntityCode */
            type = TG_MSG_ENT_CODE;
            break;
        case 0xbf0693d4UL: /* messageEntityStrike */
            type = TG_MSG_ENT_STRIKE;
            break;
        case 0xbb92ba95UL: /* messageEntityUnknown */
        case 0xfa04579dUL: /* messageEntityMention */
        case 0x6f635b0dUL: /* messageEntityHashtag */
        case 0x6cef8ac7UL: /* messageEntityBotCommand */
        case 0x6ed02538UL: /* messageEntityUrl */
        case 0x64e475c2UL: /* messageEntityEmail */
        case 0x9b69e34bUL: /* messageEntityPhone */
        case 0x4c4e743fUL: /* messageEntityCashtag */
        case 0x20df5d0UL:  /* messageEntityBlockquote, before its flags */
        case 0xf1ccaaacUL: /* messageEntityBlockquote */
        case 0x761e6af4UL: /* messageEntityBankCard */
            break;
        case 0x32ca960fUL: /* messageEntitySpoiler */
            type = TG_MSG_ENT_SPOILER;
            break;
        default:
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (type != TG_MSG_ENT_NONE && ents != 0 && count != 0 &&
            *count < max) {
            ents[*count].type = type;
            ents[*count].off = off;
            ents[*count].len = len;
            ents[*count].url = url;
            ents[*count].url_len = url_len;
            ents[*count].user_hi =
                type == TG_MSG_ENT_MENTION_NAME ? scratch_hi : 0UL;
            ents[*count].user_lo =
                type == TG_MSG_ENT_MENTION_NAME ? scratch_lo : 0UL;
            ++(*count);
        }
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_message_entity_vector(
    tg_mtproto_tl_reader *reader)
{
    return tg_read_message_entity_vector(reader, 0, 0, 0);
}

/* --- chat folders (messages.getDialogFilters) ------------------------- */

tg_mtproto_tl_status tg_mtproto_build_messages_get_dialog_filters(
    tg_mtproto_tl_writer *writer)
{
    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_mtproto_tl_write_u32(writer,
                                   TG_MESSAGES_GET_DIALOG_FILTERS_CONSTRUCTOR);
}

/* One InputPeer: the chat it names, constructor 0 for the account itself,
   *empty set for inputPeerEmpty (nothing to keep). The "from message"
   forms name the user or channel after their message reference. */
static tg_mtproto_tl_status tg_read_folder_input_peer(
    tg_mtproto_tl_reader *reader, tg_mtproto_folder_peer *peer, int *empty,
    int depth)
{
    unsigned long constructor;
    unsigned long scratch_hi;
    unsigned long scratch_lo;
    tg_mtproto_folder_peer inner;
    int inner_empty;

    *empty = 0;
    memset(peer, 0, sizeof(*peer));
    if (depth > 2 ||
        tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (constructor) {
    case TG_INPUT_PEER_EMPTY_CONSTRUCTOR_F:
        *empty = 1;
        return TG_MTPROTO_TL_OK;
    case TG_INPUT_PEER_SELF_CONSTRUCTOR_F:
        return TG_MTPROTO_TL_OK;
    case TG_INPUT_PEER_CHAT_CONSTRUCTOR_F:
        peer->constructor = TG_MTPROTO_PEER_CHAT_CONSTRUCTOR;
        return tg_mtproto_tl_read_u64(reader, &peer->id_hi, &peer->id_lo);
    case TG_INPUT_PEER_USER_CONSTRUCTOR_F:
    case TG_INPUT_PEER_CHANNEL_CONSTRUCTOR_F:
        peer->constructor = constructor == TG_INPUT_PEER_USER_CONSTRUCTOR_F
                                ? TG_MTPROTO_PEER_USER_CONSTRUCTOR
                                : TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR;
        if (tg_mtproto_tl_read_u64(reader, &peer->id_hi, &peer->id_lo) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo);
    case TG_INPUT_PEER_USER_FROM_MESSAGE_CONSTRUCTOR_F:
    case TG_INPUT_PEER_CHANNEL_FROM_MESSAGE_CONSTRUCTOR_F:
        if (tg_read_folder_input_peer(reader, &inner, &inner_empty,
                                      depth + 1) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        peer->constructor =
            constructor == TG_INPUT_PEER_USER_FROM_MESSAGE_CONSTRUCTOR_F
                ? TG_MTPROTO_PEER_USER_CONSTRUCTOR
                : TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR;
        return tg_mtproto_tl_read_u64(reader, &peer->id_hi, &peer->id_lo);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

/* A Vector<InputPeer> into the pool; *n counts what was kept. */
static tg_mtproto_tl_status tg_read_folder_peers(tg_mtproto_tl_reader *reader,
                                                 tg_mtproto_folder_list *out,
                                                 tg_mtproto_folder *folder,
                                                 unsigned long *n)
{
    unsigned long count;
    unsigned long i;

    *n = 0UL;
    if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        tg_mtproto_folder_peer peer;
        int empty;

        if (tg_read_folder_input_peer(reader, &peer, &empty, 0) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (empty) {
            continue;
        }
        if (out->peer_count >= TG_MTPROTO_FOLDER_PEERS_MAX) {
            folder->truncated = 1;
            continue;
        }
        out->peers[out->peer_count++] = peer;
        ++*n;
    }
    return TG_MTPROTO_TL_OK;
}

/* textWithEntities: the text, cut to the buffer; the styles are read past. */
static tg_mtproto_tl_status tg_read_folder_title(tg_mtproto_tl_reader *reader,
                                                 char *title,
                                                 unsigned long size)
{
    unsigned long constructor;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_TEXT_WITH_ENTITIES_CONSTRUCTOR ||
        tg_read_string_copy_cut(reader, title, size, 0) != TG_MTPROTO_TL_OK ||
        tg_skip_message_entity_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_read_dialog_filter(tg_mtproto_tl_reader *reader,
                                                  tg_mtproto_folder_list *out)
{
    unsigned long constructor;
    unsigned long flags = 0UL;
    unsigned long scratch;
    tg_mtproto_folder folder;
    tg_mtproto_folder_list *keep = out;
    int chatlist;

    memset(&folder, 0, sizeof(folder));
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_DIALOG_FILTER_DEFAULT_CONSTRUCTOR) {
        folder.is_default = 1;
        if (out->count < TG_MTPROTO_FOLDERS_MAX) {
            out->folders[out->count++] = folder;
        } else {
            out->truncated = 1;
        }
        return TG_MTPROTO_TL_OK;
    }
    chatlist = constructor == TG_DIALOG_FILTER_CHATLIST_CONSTRUCTOR;
    if ((!chatlist && constructor != TG_DIALOG_FILTER_CONSTRUCTOR) ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &folder.id) != TG_MTPROTO_TL_OK ||
        tg_read_folder_title(reader, folder.title, sizeof(folder.title)) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 25)) != 0UL && /* emoticon */
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 27)) != 0UL && /* color */
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    folder.is_chatlist = chatlist;
    folder.flags = chatlist ? 0UL : flags;
    folder.first = out->peer_count;
    if (out->count >= TG_MTPROTO_FOLDERS_MAX) {
        /* read past it, keeping nothing */
        static tg_mtproto_folder_list spare;

        out->truncated = 1;
        spare.peer_count = 0UL;
        keep = &spare;
    }
    if (tg_read_folder_peers(reader, keep, &folder, &folder.pinned_n) !=
            TG_MTPROTO_TL_OK ||
        tg_read_folder_peers(reader, keep, &folder, &folder.include_n) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (!chatlist &&
        tg_read_folder_peers(reader, keep, &folder, &folder.exclude_n) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (keep == out) {
        out->folders[out->count++] = folder;
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_dialog_filters(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_folder_list *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long flags;
    unsigned long count;
    unsigned long i;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (constructor == TG_MESSAGES_DIALOG_FILTERS_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor == TG_VECTOR_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(&reader, &count) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        if (tg_read_dialog_filter(&reader, out) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    return TG_MTPROTO_TL_OK;
}

/* --- stickers, GIFs and a place to send (0.8) ---------------------------- */
#define TG_RECENT_STICKERS_CONSTRUCTOR 0x88d37c56UL
#define TG_RECENT_STICKERS_NOT_MODIFIED_CONSTRUCTOR 0x0b17f890UL
#define TG_FAVED_STICKERS_CONSTRUCTOR 0x2cb51097UL
#define TG_FAVED_STICKERS_NOT_MODIFIED_CONSTRUCTOR 0x9e8fa6d3UL
#define TG_SAVED_GIFS_CONSTRUCTOR 0x84a02a0dUL
#define TG_SAVED_GIFS_NOT_MODIFIED_CONSTRUCTOR 0xe8025ca2UL
#define TG_STICKER_PACK_CONSTRUCTOR 0x12b299d4UL

tg_mtproto_tl_status tg_mtproto_build_messages_get_document_list(
    tg_mtproto_tl_writer *writer, int which)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (which == TG_MTPROTO_DOC_LIST_RECENT) {
        status = tg_mtproto_tl_write_u32(writer, 0x9da9403bUL);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
        }
    } else if (which == TG_MTPROTO_DOC_LIST_FAVED) {
        status = tg_mtproto_tl_write_u32(writer, 0x04f1aaa9UL);
    } else if (which == TG_MTPROTO_DOC_LIST_GIFS) {
        status = tg_mtproto_tl_write_u32(writer, 0x5cf09635UL);
    } else {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* hash */
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_parse_document_list(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_document_list *out)
{
    static tg_mtproto_document_meta doc;
    tg_mtproto_tl_reader reader;
    unsigned long hi;
    unsigned long lo;
    unsigned long count;
    unsigned long i;
    unsigned long k;
    unsigned long word;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (constructor == TG_RECENT_STICKERS_NOT_MODIFIED_CONSTRUCTOR ||
        constructor == TG_FAVED_STICKERS_NOT_MODIFIED_CONSTRUCTOR ||
        constructor == TG_SAVED_GIFS_NOT_MODIFIED_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != TG_RECENT_STICKERS_CONSTRUCTOR &&
        constructor != TG_FAVED_STICKERS_CONSTRUCTOR &&
        constructor != TG_SAVED_GIFS_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u64(&reader, &hi, &lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA; /* hash */
    }
    if (constructor != TG_SAVED_GIFS_CONSTRUCTOR) {
        /* packs:Vector<StickerPack>, each an emoji and the ids under it */
        if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK ||
            count > 4096UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        for (i = 0UL; i < count; ++i) {
            unsigned long n;

            if (tg_mtproto_tl_read_u32(&reader, &word) != TG_MTPROTO_TL_OK ||
                word != TG_STICKER_PACK_CONSTRUCTOR ||
                tg_skip_string(&reader) != TG_MTPROTO_TL_OK ||
                tg_read_vector_count(&reader, &n) != TG_MTPROTO_TL_OK ||
                n > 4096UL) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            for (k = 0UL; k < n; ++k) {
                if (tg_mtproto_tl_read_u64(&reader, &hi, &lo) !=
                    TG_MTPROTO_TL_OK) {
                    return TG_MTPROTO_TL_INVALID_DATA;
                }
            }
        }
    }
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK ||
        count > 4096UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    /* the documents; what follows them (the dates) is not needed */
    for (i = 0UL; i < count && out->count < TG_MTPROTO_DOC_LIST_MAX; ++i) {
        int seen = 0;

        if (tg_mtproto_read_document(&reader, &doc, 0) != TG_MTPROTO_TL_OK) {
            return out->count > 0UL ? TG_MTPROTO_TL_OK
                                    : TG_MTPROTO_TL_INVALID_DATA;
        }
        if (!doc.has_document || doc.file_reference_len == 0UL) {
            continue;
        }
        for (k = 0UL; k < out->count; ++k) {
            seen = seen || (out->docs[k].id_hi == doc.id_hi &&
                            out->docs[k].id_lo == doc.id_lo);
        }
        if (!seen) {
            out->docs[out->count++] = doc;
        }
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_write_send_media_head(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(writer, 0xac55d9c1UL); /* sendMedia */
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, tg_send_media_flags());
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_media_reply_to(writer);
    }
    return status;
}

static tg_mtproto_tl_status tg_write_send_media_tail(
    tg_mtproto_tl_writer *writer, unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;

    status = tg_write_string(writer, ""); /* message: no caption */
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, random_id_hi, random_id_lo);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_media_input_document(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const tg_mtproto_document_meta *doc,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || doc == 0 || !doc->has_document ||
        doc->file_reference_len == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_write_send_media_head(writer, peer_constructor, peer_id_hi,
                                      peer_id_lo, access_hash_hi,
                                      access_hash_lo, has_access_hash);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0xa8763ab5UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* media flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0x1abfb575UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, doc->id_hi, doc->id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, doc->access_hash_hi,
                                         doc->access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, doc->file_reference,
                                           doc->file_reference_len);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_send_media_tail(writer, random_id_hi, random_id_lo);
    }
    return status;
}

/* The bits of micro / 10^6 as an IEEE 754 double: the integer part and the
   fraction's binary digits by long division, 53 of them, rounded. */
void tg_mtproto_double_from_micro(long micro, unsigned long *hi,
                                  unsigned long *lo)
{
    unsigned long n;
    unsigned long q;
    unsigned long r;
    unsigned long mant_hi = 0UL; /* the 53 bits: 21 here ... */
    unsigned long mant_lo = 0UL; /* ... and 32 here */
    unsigned long sign = 0UL;
    long exp2 = 0L;
    int bits = 0;
    int top;
    int round_bit;

    *hi = 0UL;
    *lo = 0UL;
    if (micro == 0L) {
        return;
    }
    if (micro < 0L) {
        sign = 0x80000000UL;
        n = (unsigned long)(-micro);
    } else {
        n = (unsigned long)micro;
    }
    q = n / 1000000UL;
    r = n % 1000000UL;
#define TG_MANT_PUSH(b)                                                      \
    do {                                                                     \
        mant_hi = ((mant_hi << 1) | (mant_lo >> 31)) & 0x1fffffUL;           \
        mant_lo = ((mant_lo << 1) | (unsigned long)(b)) & 0xffffffffUL;      \
        ++bits;                                                              \
    } while (0)
    if (q != 0UL) {
        for (top = 31; top >= 0 && ((q >> top) & 1UL) == 0UL; --top) {
        }
        exp2 = (long)top;
        for (; top >= 0 && bits < 53; --top) {
            TG_MANT_PUSH((q >> top) & 1UL);
        }
    } else {
        exp2 = 0L;
    }
    /* the fraction, bit by bit; before the first 1 of a value under one
       the exponent goes down instead */
    round_bit = 0;
    while (bits < 54) {
        int b;

        r <<= 1;
        b = r >= 1000000UL;
        if (b) {
            r -= 1000000UL;
        }
        if (bits == 0) {
            --exp2;
            if (!b) {
                continue;
            }
        }
        if (bits == 53) {
            round_bit = b;
            break;
        }
        TG_MANT_PUSH(b);
    }
#undef TG_MANT_PUSH
    if (round_bit) {
        mant_lo = (mant_lo + 1UL) & 0xffffffffUL;
        if (mant_lo == 0UL) {
            mant_hi = (mant_hi + 1UL) & 0x3fffffUL;
        }
        if (mant_hi == 0x200000UL) { /* carried into a 54th bit */
            mant_hi = 0x100000UL;
            ++exp2;
        }
    }
    *hi = sign | ((unsigned long)(exp2 + 1023L) << 20) |
          (mant_hi & 0xfffffUL);
    *lo = mant_lo;
}

/* The other way: |value| * 2^24 as an integer (fits 32 bits below 256),
   then the millionths in pieces small enough for 32-bit arithmetic:
   f * 10^6 = f24 * 15625 / 2^18, with f24 split in two 12-bit halves. */
long tg_mtproto_double_to_micro(unsigned long hi, unsigned long lo)
{
    long e = (long)((hi >> 20) & 0x7ffUL) - 1023L;
    unsigned long mant_hi = (hi & 0xfffffUL) | 0x100000UL;
    unsigned long fixed; /* value * 2^24 */
    unsigned long ip;
    unsigned long f24;
    unsigned long u;
    unsigned long micro;
    long shift;

    hi &= 0xffffffffUL;
    lo &= 0xffffffffUL;
    if ((hi & 0x7fffffffUL) == 0UL && lo == 0UL) {
        return 0L;
    }
    if (e > 7L || e < -24L) {
        return 0L; /* not a coordinate */
    }
    /* the 53-bit mantissa is mant_hi:lo, worth mant * 2^(e - 52); times
       2^24 that is mant >> (28 - e) */
    shift = 28L - e;
    if (shift >= 32L) {
        fixed = mant_hi >> (shift - 32L);
    } else {
        fixed = ((mant_hi << (32L - shift)) | (lo >> shift)) & 0xffffffffUL;
    }
    ip = fixed >> 24;
    f24 = fixed & 0xffffffUL;
    /* u = f24 * 15625 / 2^12, in 64ths of a millionth */
    u = (f24 >> 12) * 15625UL + (((f24 & 0xfffUL) * 15625UL + 2048UL) >> 12);
    micro = ip * 1000000UL + ((u + 32UL) >> 6);
    return (hi & 0x80000000UL) != 0UL ? -(long)micro : (long)micro;
}

static int tg_parse_degrees(const char **text, long *micro)
{
    const char *p = *text;
    unsigned long whole = 0UL;
    unsigned long frac = 0UL;
    int neg = 0;
    int digits = 0;
    int places = 0;

    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    if (*p == '-' || *p == '+') {
        neg = *p == '-';
        ++p;
    }
    while (*p >= '0' && *p <= '9') {
        if (whole > 1000UL) {
            return 0;
        }
        whole = whole * 10UL + (unsigned long)(*p - '0');
        ++p;
        ++digits;
    }
    if (*p == '.') {
        ++p;
        while (*p >= '0' && *p <= '9') {
            if (places < 6) {
                frac = frac * 10UL + (unsigned long)(*p - '0');
                ++places;
            }
            ++p;
            ++digits;
        }
    }
    if (digits == 0) {
        return 0;
    }
    while (places < 6) {
        frac *= 10UL;
        ++places;
    }
    *micro = (long)(whole * 1000000UL + frac);
    if (neg) {
        *micro = -*micro;
    }
    *text = p;
    return 1;
}

int tg_mtproto_parse_coordinates(const char *text, long *lat_micro,
                                 long *long_micro)
{
    const char *p = text;
    long lat;
    long lon;

    if (text == 0 || !tg_parse_degrees(&p, &lat)) {
        return 0;
    }
    while (*p == ' ' || *p == '\t') {
        ++p;
    }
    if (*p == ',' || *p == ';') {
        ++p;
    }
    if (!tg_parse_degrees(&p, &lon)) {
        return 0;
    }
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
        ++p;
    }
    if (*p != '\0' || lat > 90000000L || lat < -90000000L ||
        lon > 180000000L || lon < -180000000L) {
        return 0;
    }
    *lat_micro = lat;
    *long_micro = lon;
    return 1;
}

void tg_mtproto_format_coordinates(long lat_micro, long long_micro,
                                   char *out)
{
    unsigned long a = (unsigned long)(lat_micro < 0L ? -lat_micro : lat_micro);
    unsigned long b =
        (unsigned long)(long_micro < 0L ? -long_micro : long_micro);

    /* five decimals: about a metre, as a map shows a place */
    a = (a + 5UL) / 10UL;
    b = (b + 5UL) / 10UL;
    sprintf(out, "%s%lu.%05lu, %s%lu.%05lu", lat_micro < 0L ? "-" : "",
            a / 100000UL, a % 100000UL, long_micro < 0L ? "-" : "",
            b / 100000UL, b % 100000UL);
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_media_geo(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    long lat_micro,
    long long_micro,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;
    unsigned long hi;
    unsigned long lo;

    if (writer == 0 || lat_micro > 90000000L || lat_micro < -90000000L ||
        long_micro > 180000000L || long_micro < -180000000L) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_write_send_media_head(writer, peer_constructor, peer_id_hi,
                                      peer_id_lo, access_hash_hi,
                                      access_hash_lo, has_access_hash);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0xf9c44144UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0x48222fafUL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* no accuracy */
    }
    if (status == TG_MTPROTO_TL_OK) {
        tg_mtproto_double_from_micro(lat_micro, &hi, &lo);
        status = tg_mtproto_tl_write_u64(writer, hi, lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        tg_mtproto_double_from_micro(long_micro, &hi, &lo);
        status = tg_mtproto_tl_write_u64(writer, hi, lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_send_media_tail(writer, random_id_hi, random_id_lo);
    }
    return status;
}

/* A draft's styles, the reader at their vector: the text takes the same
   marks a message's does. A draft cut short stays plain: its styles would
   be half there. */
static tg_mtproto_tl_status tg_read_draft_styles(tg_mtproto_tl_reader *reader,
                                                 char *text,
                                                 unsigned long text_size,
                                                 int cut)
{
    tg_msg_entity ents[TG_MSG_ENTITY_MAX];
    int ent_count = 0;

    if (tg_read_message_entity_vector(reader, ents, TG_MSG_ENTITY_MAX,
                                      &ent_count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (ent_count > 0 && !cut && text[0] != '\0') {
        tg_apply_entity_markers(text, text_size, ents, ent_count);
    }
    return TG_MTPROTO_TL_OK;
}

/* messageReplyHeader#6917560b (layer 214). Field order on the wire:
   reply_to_msg_id(flags.4), reply_to_peer_id(flags.0), reply_from(flags.5),
   reply_media(flags.8), reply_to_top_id(flags.1), quote_text(flags.6),
   quote_entities(flags.7), quote_offset(flags.10). When out_reply_to_msg_id /
   out_quote are non-NULL the reply target and the inline quote are captured;
   passing NULL just skips the header (consuming its bytes). reply_from /
   reply_media (flags 5/8) are still rejected -- this small reader cannot walk
   a nested fwd-header / media there.
   In a forum (forum_topic, flags.3) the header names the message's topic:
   reply_to_top_id when the message also replies to one in it, else
   reply_to_msg_id, which is then the topic itself and no reply (TDLib
   MessageReplyHeader does the same). *out_topic gets the topic, 0 when
   none, and *out_reply_to_msg_id is 0 for a message that only names it. */
static tg_mtproto_tl_status tg_read_message_reply_header(
    tg_mtproto_tl_reader *reader, unsigned long *out_reply_to_msg_id,
    char *out_quote, unsigned long quote_size, unsigned long *out_topic)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch;
    unsigned long reply_to = 0UL;
    unsigned long top_id = 0UL;
    tg_mtproto_dialog_peer peer;

    if (out_reply_to_msg_id != 0) {
        *out_reply_to_msg_id = 0UL;
    }
    if (out_topic != 0) {
        *out_topic = 0UL;
    }
    if (out_quote != 0 && quote_size > 0UL) {
        out_quote[0] = '\0';
    }
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_MESSAGE_REPLY_HEADER_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 4)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &reply_to) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 1UL) != 0UL &&
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 5)) != 0UL || (flags & (1UL << 8)) != 0UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 2UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &top_id) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL && (flags & 1UL) == 0UL) {
        /* forum_topic: the topic, and a reply only inside it */
        if (top_id != 0UL) {
            if (out_topic != 0) {
                *out_topic = top_id;
            }
        } else {
            if (out_topic != 0) {
                *out_topic = reply_to;
            }
            reply_to = 0UL;
        }
    }
    if (out_reply_to_msg_id != 0) {
        *out_reply_to_msg_id = reply_to;
    }
    if ((flags & (1UL << 6)) != 0UL) {
        if (out_quote != 0 && quote_size > 0UL) {
            if (tg_read_string_copy(reader, out_quote, quote_size) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
        } else if (tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if ((flags & (1UL << 7)) != 0UL &&
        tg_skip_message_entity_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 10)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 11)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_message_reply_header(
    tg_mtproto_tl_reader *reader)
{
    return tg_read_message_reply_header(reader, 0, 0, 0UL, 0);
}

/* --- topics of a forum group (0.5) ------------------------------------- */
#define TG_CHANNELS_GET_FORUM_TOPICS_CONSTRUCTOR 0x0de560d1UL
#define TG_MESSAGES_FORUM_TOPICS_CONSTRUCTOR 0x367617d3UL
#define TG_FORUM_TOPIC_CONSTRUCTOR 0x71701da9UL
#define TG_FORUM_TOPIC_DELETED_CONSTRUCTOR 0x023f109bUL
#define TG_MESSAGES_GET_REPLIES_CONSTRUCTOR 0x22ddd30cUL
#define TG_MESSAGES_READ_DISCUSSION_CONSTRUCTOR 0xf731a9f4UL

static unsigned long tg_send_topic_id = 0UL;

void tg_mtproto_send_set_topic(unsigned long topic_id)
{
    tg_send_topic_id = topic_id;
}

unsigned long tg_mtproto_send_topic(void)
{
    return tg_send_topic_id;
}

/* The topic a message built now goes into, as its InputReplyTo carries it:
   0 for none and for General, whose messages carry no reply header. */
static unsigned long tg_send_topic_top(void)
{
    return tg_send_topic_id > TG_MTPROTO_TOPIC_GENERAL ? tg_send_topic_id
                                                       : 0UL;
}

tg_mtproto_tl_status tg_mtproto_build_channels_get_forum_topics(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long limit)
{
    tg_mtproto_tl_status status;
    int k;

    if (writer == 0 || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_CHANNELS_GET_FORUM_TOPICS_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags: no q */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, channel_id_hi, channel_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi, access_hash_lo);
    }
    /* offset_date, offset_id, offset_topic */
    for (k = 0; k < 3 && status == TG_MTPROTO_TL_OK; ++k) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    return status;
}

/* channels.createForumTopic#f40c0224 flags:# channel:InputChannel
   title:string icon_color:flags.0?int icon_emoji_id:flags.3?long
   random_id:long send_as:flags.2?InputPeer = Updates (layer 214): a new
   topic with Telegram's own colour. The answer's updateMessageID names the
   message that opens it, whose id is the topic's. */
#define TG_CHANNELS_CREATE_FORUM_TOPIC_CONSTRUCTOR 0xf40c0224UL
/* channels.editForumTopic#f4dfa185 flags:# channel:InputChannel
   topic_id:int title:flags.0?string icon_emoji_id:flags.1?long
   closed:flags.2?Bool hidden:flags.3?Bool = Updates (layer 214). */
#define TG_CHANNELS_EDIT_FORUM_TOPIC_CONSTRUCTOR 0xf4dfa185UL

tg_mtproto_tl_status tg_mtproto_build_channels_create_forum_topic(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const char *title,
    unsigned long random_hi,
    unsigned long random_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || title == 0 || title[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_CHANNELS_CREATE_FORUM_TOPIC_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, channel_id_hi, channel_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi, access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, title);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, random_hi, random_lo);
    }
    return status;
}

/* title 0 keeps the name; closed -1 keeps the state, 0 opens, 1 closes. */
tg_mtproto_tl_status tg_mtproto_build_channels_edit_forum_topic(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long topic_id,
    const char *title,
    int closed)
{
    tg_mtproto_tl_status status;
    unsigned long flags = 0UL;

    if (writer == 0 || topic_id == 0UL ||
        (title != 0 && title[0] == '\0') || (title == 0 && closed < 0)) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (title != 0) {
        flags |= 1UL;
    }
    if (closed >= 0) {
        flags |= 4UL;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_CHANNELS_EDIT_FORUM_TOPIC_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, flags);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_CHANNEL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, channel_id_hi, channel_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi, access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, topic_id);
    }
    if (status == TG_MTPROTO_TL_OK && title != 0) {
        status = tg_write_string(writer, title);
    }
    if (status == TG_MTPROTO_TL_OK && closed >= 0) {
        status = tg_mtproto_tl_write_u32(writer, closed ? 0x997275b5UL
                                                        : 0xbc799737UL);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_get_replies_peer_at(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long topic_id,
    unsigned long offset_id,
    long add_offset,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || limit == 0UL || topic_id == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_GET_REPLIES_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, topic_id); /* msg_id */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, offset_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* offset_date */
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* add_offset:int, two's complement on the wire */
        status = tg_mtproto_tl_write_u32(
            writer, add_offset < 0L
                        ? (unsigned long)(0xFFFFFFFFUL -
                                          (unsigned long)(-(add_offset + 1L)))
                        : (unsigned long)add_offset);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* max_id */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* min_id */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* hash */
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_read_discussion(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long topic_id,
    unsigned long read_max_id)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || topic_id == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_READ_DISCUSSION_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, topic_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, read_max_id);
    }
    return status;
}

/* A topic's draft, skipped: draftMessageEmpty, or a draftMessage whose
   reply, words, formatting, date and effect this reader knows (a media or
   a suggested post fails it, and the caller looks for the next topic). */
static tg_mtproto_tl_status tg_skip_topic_draft(tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch;
    unsigned long scratch_hi;

    if (reader->offset + 8UL > reader->length) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    constructor = tg_read_u32_le(reader->buffer + reader->offset);
    flags = tg_read_u32_le(reader->buffer + reader->offset + 4UL);
    if (constructor != TG_DRAFT_MESSAGE_CONSTRUCTOR ||
        (flags & (8UL | 16UL)) == 0UL) {
        return tg_skip_draft_message(reader);
    }
    reader->offset += 8UL;
    if ((flags & ~(2UL | 8UL | 16UL | 64UL | 128UL)) != 0UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 16UL) != 0UL &&
        tg_skip_draft_reply_to(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL &&
        tg_skip_message_entity_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 128UL) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* forumTopic#71701da9 flags:# my:flags.1?true closed:flags.2?true
   pinned:flags.3?true short:flags.5?true hidden:flags.6?true id:int date:int
   title:string icon_color:int icon_emoji_id:flags.0?long top_message:int
   read_inbox_max_id:int read_outbox_max_id:int unread_count:int
   unread_mentions_count:int unread_reactions_count:int from_id:Peer
   notify_settings:PeerNotifySettings draft:flags.4?DraftMessage, the
   reader just past the constructor. *whole is 0 when the topic's fields
   were read but its end was not (the caller then looks for the next). */
static tg_mtproto_tl_status tg_read_forum_topic(tg_mtproto_tl_reader *reader,
                                                tg_mtproto_forum_topic *t,
                                                int *whole)
{
    unsigned long flags;
    unsigned long scratch;
    unsigned long scratch_hi;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_notify_settings notify;

    memset(t, 0, sizeof(*t));
    *whole = 0;
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &t->id) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &t->date) != TG_MTPROTO_TL_OK ||
        tg_read_string_copy(reader, t->title, sizeof(t->title)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &t->icon_color) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 1UL) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &t->top_message) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &t->read_inbox_max_id) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &t->unread_count) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &t->unread_mentions) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    t->icon_color &= 0xffffffUL;
    t->mine = (flags & 2UL) != 0UL;
    t->closed = (flags & 4UL) != 0UL;
    t->pinned = (flags & 8UL) != 0UL;
    t->hidden = (flags & 64UL) != 0UL;
    if (t->id == 0UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK ||
        tg_read_peer_notify_settings(reader, &notify) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags & 16UL) != 0UL &&
        tg_skip_topic_draft(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    *whole = 1;
    return TG_MTPROTO_TL_OK;
}

/* The next forumTopic, forumTopicDeleted or Vector constructor from `from`
   on (4-byte steps): where a walk that lost its place picks up again. The
   vector is the messages' one, after the last topic. 0 = none. */
static int tg_forum_vector_is_messages(const tg_mtproto_tl_reader *reader,
                                       unsigned long at)
{
    unsigned long c;

    if (at + 12UL > reader->length ||
        tg_read_u32_le(reader->buffer + at) != TG_VECTOR_CONSTRUCTOR) {
        return 0;
    }
    if (tg_read_u32_le(reader->buffer + at + 4UL) == 0UL) {
        /* no messages: the chats' vector follows */
        return tg_read_u32_le(reader->buffer + at + 8UL) ==
               TG_VECTOR_CONSTRUCTOR;
    }
    c = tg_read_u32_le(reader->buffer + at + 8UL);
    return c == TG_MESSAGE_CONSTRUCTOR || c == TG_MESSAGE_SERVICE_CONSTRUCTOR ||
           c == TG_MESSAGE_EMPTY_CONSTRUCTOR;
}

static unsigned long tg_forum_topic_resync(const tg_mtproto_tl_reader *reader,
                                           unsigned long from)
{
    unsigned long at;
    unsigned long c;

    for (at = from; at + 8UL <= reader->length; at += 4UL) {
        c = tg_read_u32_le(reader->buffer + at);
        if (c == TG_FORUM_TOPIC_CONSTRUCTOR ||
            c == TG_FORUM_TOPIC_DELETED_CONSTRUCTOR ||
            tg_forum_vector_is_messages(reader, at)) {
            return at;
        }
    }
    return 0UL;
}

int tg_mtproto_topic_all_unread(const tg_mtproto_forum_topic *topic,
                                unsigned long joined, int left)
{
    return topic != 0 && !left && joined != 0UL &&
           topic->id != TG_MTPROTO_TOPIC_GENERAL &&
           topic->read_inbox_max_id == 0UL && topic->unread_count == 0UL &&
           topic->top_message != 0UL && topic->date >= joined;
}

/* channel#fe685355 flags:# ... left:flags.2 ... flags2:# id:long
   access_hash:flags.13?long title:string username:flags.6?string
   photo:ChatPhoto date:int ..., looked for by its id at every 4-byte
   step, as the chats of a reply are scanned elsewhere. chatPhotoEmpty
   #37c1011c has no fields; chatPhoto#1c6e1c11 flags:# photo_id:long
   stripped_thumb:flags.1?bytes dc_id:int. */
int tg_mtproto_find_channel_joined(const unsigned char *body,
                                   unsigned long body_length,
                                   unsigned long id_hi, unsigned long id_lo,
                                   unsigned long *date, int *left)
{
    tg_mtproto_tl_reader reader;
    unsigned long offset;
    unsigned long flags;
    unsigned long flags2;
    unsigned long hi;
    unsigned long lo;
    unsigned long c;
    unsigned long scratch;
    const unsigned char *bytes;
    unsigned long n;

    if (date != 0) {
        *date = 0UL;
    }
    if (left != 0) {
        *left = 0;
    }
    if (body == 0 || date == 0 || left == 0) {
        return 0;
    }
    for (offset = 0UL; offset + 24UL <= body_length; offset += 4UL) {
        if (tg_read_u32_le(body + offset) != TG_CHANNEL_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body + offset + 4UL,
                                  body_length - offset - 4UL);
        if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &flags2) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(&reader, &hi, &lo) != TG_MTPROTO_TL_OK ||
            hi != id_hi || lo != id_lo) {
            continue;
        }
        if ((flags & (1UL << 13)) != 0UL &&
            tg_mtproto_tl_read_u64(&reader, &hi, &lo) != TG_MTPROTO_TL_OK) {
            continue;
        }
        if (tg_skip_string(&reader) != TG_MTPROTO_TL_OK ||
            ((flags & (1UL << 6)) != 0UL &&
             tg_skip_string(&reader) != TG_MTPROTO_TL_OK) ||
            tg_mtproto_tl_read_u32(&reader, &c) != TG_MTPROTO_TL_OK) {
            continue;
        }
        if (c == TG_CHAT_PHOTO_CONSTRUCTOR) {
            if (tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_read_u64(&reader, &hi, &lo) !=
                    TG_MTPROTO_TL_OK ||
                ((scratch & 2UL) != 0UL &&
                 tg_mtproto_tl_read_bytes(&reader, &bytes, &n) !=
                     TG_MTPROTO_TL_OK) ||
                tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
                continue;
            }
        } else if (c != TG_CHAT_PHOTO_EMPTY_CONSTRUCTOR) {
            continue;
        }
        if (tg_mtproto_tl_read_u32(&reader, date) != TG_MTPROTO_TL_OK) {
            *date = 0UL;
            continue;
        }
        *left = (flags & 4UL) != 0UL;
        return 1;
    }
    return 0;
}

tg_mtproto_tl_status tg_mtproto_parse_forum_topics(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_forum_topic_list *out)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_forum_topic topic;
    unsigned long flags;
    unsigned long n;
    unsigned long i;
    unsigned long c;
    unsigned long scratch;
    int whole;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (constructor != TG_MESSAGES_FORUM_TOPICS_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->total) != TG_MTPROTO_TL_OK ||
        tg_read_vector_count(&reader, &n) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < n; ++i) {
        if (tg_mtproto_tl_read_u32(&reader, &c) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK; /* the topics read so far */
        }
        if (c == TG_FORUM_TOPIC_DELETED_CONSTRUCTOR) {
            if (tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_OK;
            }
            continue;
        }
        if (c != TG_FORUM_TOPIC_CONSTRUCTOR ||
            tg_read_forum_topic(&reader, &topic, &whole) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
        if (out->count < TG_MTPROTO_TOPICS_MAX) {
            out->topics[out->count++] = topic;
        } else {
            out->truncated = 1;
        }
        if (!whole) {
            unsigned long at = tg_forum_topic_resync(&reader, reader.offset);

            if (at == 0UL) {
                return TG_MTPROTO_TL_OK;
            }
            reader.offset = at;
            if (tg_read_u32_le(reader.buffer + at) == TG_VECTOR_CONSTRUCTOR) {
                break; /* the messages: no topic after this one */
            }
        }
    }
    if (tg_forum_vector_is_messages(&reader, reader.offset)) {
        out->messages_offset = reader.offset;
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_message_fwd_header(
    tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long scratch;
    tg_mtproto_dialog_peer peer;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_MESSAGE_FWD_HEADER_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 1UL) != 0UL &&
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 5)) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 4UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 4)) != 0UL) {
        if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if ((flags & (1UL << 8)) != 0UL &&
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 9)) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 10)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 6)) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* The same header, keeping who the message is from: from_id:flags.0?Peer,
   or from_name:flags.5?string for someone who hides the account
   (messageFwdHeader#4e4df4bb, layer 214). */
static tg_mtproto_tl_status tg_read_message_fwd_header(
    tg_mtproto_tl_reader *reader, tg_mtproto_message_text *out)
{
    tg_mtproto_tl_reader peek = *reader;
    tg_mtproto_dialog_peer peer;
    unsigned long constructor;
    unsigned long flags;

    out->is_forward = 1U;
    if (tg_mtproto_tl_read_u32(&peek, &constructor) == TG_MTPROTO_TL_OK &&
        constructor == TG_MESSAGE_FWD_HEADER_CONSTRUCTOR &&
        tg_mtproto_tl_read_u32(&peek, &flags) == TG_MTPROTO_TL_OK) {
        memset(&peer, 0, sizeof(peer));
        if ((flags & 1UL) == 0UL ||
            tg_read_peer_ref(&peek, &peer) == TG_MTPROTO_TL_OK) {
            out->fwd_constructor = peer.peer_constructor;
            out->fwd_id_hi = peer.id_hi;
            out->fwd_id_lo = peer.id_lo;
            if ((flags & (1UL << 5)) != 0UL &&
                tg_read_string_copy(&peek, out->fwd_name,
                                    sizeof(out->fwd_name)) !=
                    TG_MTPROTO_TL_OK) {
                out->fwd_name[0] = '\0';
            }
        }
    }
    return tg_skip_message_fwd_header(reader);
}

/* --- a bot's keyboard (layer 214 schema) -------------------------------- */
static tg_mtproto_keyboard tg_keyboard_kept;
static tg_mtproto_keyboard tg_keyboard_scratch;
static unsigned long tg_keyboard_wanted = 0UL;

const tg_mtproto_keyboard *tg_mtproto_keyboard_kept(void)
{
    return &tg_keyboard_kept;
}

void tg_mtproto_keyboard_want(unsigned long message_id)
{
    tg_keyboard_wanted = message_id;
    if (message_id != 0UL) {
        tg_keyboard_kept.message_id = 0UL;
        tg_keyboard_kept.count = 0;
    }
}

/* A button's text that comes with it (a link, a text to copy): kept with
   its NUL, and marked when it was longer than is kept. */
static tg_mtproto_tl_status tg_read_key_text(tg_mtproto_tl_reader *reader,
                                             tg_mtproto_key *key)
{
    const unsigned char *bytes;
    unsigned long length;

    if (tg_mtproto_tl_read_bytes(reader, &bytes, &length) !=
        TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (length >= (unsigned long)TG_MTPROTO_KEY_DATA_MAX) {
        key->cut = 1U;
        length = 0UL; /* half a link is no link */
    }
    if (length > 0UL) {
        memcpy(key->data, bytes, (size_t)length);
    }
    key->data[length] = 0U;
    key->data_length = length;
    return TG_MTPROTO_TL_OK;
}

/* One KeyboardButton. Every kind the layer has is stepped over; the ones
   this client serves keep what they need. A constructor that is none of
   them (or keyboardButtonRequestPeer, whose peer type is a tree of its
   own) ends the reading: the message then shows no keyboard. */
static tg_mtproto_tl_status tg_read_keyboard_button(
    tg_mtproto_tl_reader *reader, tg_mtproto_key *key)
{
    const unsigned char *bytes;
    tg_mtproto_tl_reader text_at;
    unsigned long constructor;
    unsigned long flags = 0UL;
    unsigned long length;
    unsigned long count;
    unsigned long hi;
    unsigned long lo;
    unsigned long i;

    memset(key, 0, sizeof(*key));
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    switch (constructor) {
    case 0x35bbdb6bUL: /* keyboardButtonCallback flags:#
                          requires_password:flags.0?true text data:bytes */
    case 0x93b9fbb5UL: /* keyboardButtonSwitchInline flags:#
                          same_peer:flags.0?true text query
                          peer_types:flags.1?Vector<InlineQueryPeerType> */
    case 0x10b78d29UL: /* keyboardButtonUrlAuth flags:# text
                          fwd_text:flags.0?string url button_id:int */
    case 0xbbc7515dUL: /* keyboardButtonRequestPoll flags:#
                          quiz:flags.0?Bool text */
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        break;
    case 0xa2fa4880UL: /* keyboardButton text */
    case 0x258aff05UL: /* keyboardButtonUrl text url */
    case 0xb16a6c29UL: /* keyboardButtonRequestPhone text */
    case 0xfc796b3fUL: /* keyboardButtonRequestGeoLocation text */
    case 0x50f41ccfUL: /* keyboardButtonGame text */
    case 0xafd93fbbUL: /* keyboardButtonBuy text */
    case 0x308660c1UL: /* keyboardButtonUserProfile text user_id:long */
    case 0x13767230UL: /* keyboardButtonWebView text url */
    case 0xa0c0505cUL: /* keyboardButtonSimpleWebView text url */
    case 0x75d2698eUL: /* keyboardButtonCopy text copy_text */
        break;
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == 0xbbc7515dUL && (flags & 1UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA; /* quiz: a Bool before the text */
    }
    text_at = *reader;
    if (tg_read_string_copy(reader, key->label, sizeof(key->label)) !=
        TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; key->label[i] != '\0'; ++i) {
        if ((unsigned char)key->label[i] < 0x20U) {
            key->label[i] = ' '; /* no line break, no mark of the painter */
        }
    }
    switch (constructor) {
    case 0xa2fa4880UL:
        /* what is sent is the whole text, which the label may cut */
        key->kind = (unsigned char)TG_MTPROTO_KEY_TEXT;
        return tg_read_key_text(&text_at, key);
    case 0x258aff05UL:
        key->kind = (unsigned char)TG_MTPROTO_KEY_URL;
        return tg_read_key_text(reader, key);
    case 0x75d2698eUL:
        key->kind = (unsigned char)TG_MTPROTO_KEY_COPY;
        return tg_read_key_text(reader, key);
    case 0x35bbdb6bUL:
        key->kind = (unsigned char)TG_MTPROTO_KEY_CALLBACK;
        key->needs_password = (flags & 1UL) != 0UL ? 1U : 0U;
        if (tg_mtproto_tl_read_bytes(reader, &bytes, &length) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (length > (unsigned long)TG_MTPROTO_KEY_DATA_MAX) {
            key->cut = 1U;
            length = 0UL;
        }
        if (length > 0UL) {
            memcpy(key->data, bytes, (size_t)length);
        }
        key->data_length = length;
        break;
    case 0x10b78d29UL:
        /* a login link: opened as the plain link it also is */
        key->kind = (unsigned char)TG_MTPROTO_KEY_URL;
        if (((flags & 1UL) != 0UL &&
             tg_skip_string(reader) != TG_MTPROTO_TL_OK) ||
            tg_read_key_text(reader, key) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        break;
    case 0x93b9fbb5UL:
        if (tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 2UL) != 0UL) {
            /* each a bare constructor of four bytes */
            if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
                count > 16UL) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            for (i = 0UL; i < count; ++i) {
                if (tg_mtproto_tl_read_u32(reader, &lo) !=
                    TG_MTPROTO_TL_OK) {
                    return TG_MTPROTO_TL_INVALID_DATA;
                }
            }
        }
        break;
    case 0x308660c1UL:
        if (tg_mtproto_tl_read_u64(reader, &hi, &lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        break;
    case 0x13767230UL:
    case 0xa0c0505cUL:
        if (tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        break;
    default:
        break; /* the text was all of it */
    }
    return TG_MTPROTO_TL_OK;
}

/* reply_markup:flags.6?ReplyMarkup, read to its last byte into `kb` (no
   button for the two kinds that only hide a keyboard or ask for a reply):
   replyInlineMarkup#48a30254 rows:Vector<KeyboardButtonRow>
   replyKeyboardMarkup#85dd99d1 flags:# ... rows placeholder:flags.3?string
   replyKeyboardHide#a03e5b85 flags:#
   replyKeyboardForceReply#86b40b08 flags:# ... placeholder:flags.3?string
   keyboardButtonRow#77608b83 buttons:Vector<KeyboardButton>. The buttons
   past the ones kept are read and left out. */
static tg_mtproto_tl_status tg_read_reply_markup(tg_mtproto_tl_reader *reader,
                                                 tg_mtproto_keyboard *kb)
{
    static tg_mtproto_key spare; /* a button there is no room for */
    unsigned long constructor;
    unsigned long flags = 0UL;
    unsigned long rows;
    unsigned long count;
    unsigned long row;
    unsigned long r;
    unsigned long i;

    kb->count = 0;
    kb->message_id = 0UL;
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == 0xa03e5b85UL) {
        return tg_mtproto_tl_read_u32(reader, &flags) == TG_MTPROTO_TL_OK
                   ? TG_MTPROTO_TL_OK : TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == 0x86b40b08UL) {
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            ((flags & 8UL) != 0UL &&
             tg_skip_string(reader) != TG_MTPROTO_TL_OK)) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    }
    if (constructor == 0x85dd99d1UL) {
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor != 0x48a30254UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_vector_count(reader, &rows) != TG_MTPROTO_TL_OK ||
        rows > 64UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (r = 0UL; r < rows; ++r) {
        if (tg_mtproto_tl_read_u32(reader, &row) != TG_MTPROTO_TL_OK ||
            row != 0x77608b83UL ||
            tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
            count > 32UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        for (i = 0UL; i < count; ++i) {
            tg_mtproto_key *key =
                kb->count < TG_MTPROTO_KEYBOARD_KEYS_MAX
                    ? &kb->keys[kb->count] : &spare;

            if (tg_read_keyboard_button(reader, key) != TG_MTPROTO_TL_OK) {
                kb->count = 0;
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            if (key != &spare) {
                key->row = (unsigned char)(r > 255UL ? 255UL : r);
                ++kb->count;
            }
        }
    }
    if (constructor == 0x85dd99d1UL && (flags & 8UL) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        kb->count = 0;
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* The keyboard's labels under the message's text, a row a line:
   "[Yes] [No]". What does not fit is left out. */
static void tg_append_keyboard_lines(const tg_mtproto_keyboard *kb,
                                     char *text, unsigned long size)
{
    unsigned long n = (unsigned long)strlen(text);
    int i;

    for (i = 0; i < kb->count; ++i) {
        const char *label = kb->keys[i].label;
        unsigned long len = (unsigned long)strlen(label);
        int new_row = i == 0 || kb->keys[i].row != kb->keys[i - 1].row;

        if (n + len + 4UL >= size) {
            break;
        }
        if (n != 0UL) {
            text[n++] = new_row ? '\n' : ' ';
        }
        text[n++] = '[';
        memcpy(text + n, label, (size_t)len);
        n += len;
        text[n++] = ']';
    }
    text[n] = '\0';
}

/* messages.getBotCallbackAnswer#9342ca07 flags:# game:flags.1?true
   peer:InputPeer msg_id:int data:flags.0?bytes
   password:flags.2?InputCheckPasswordSRP = messages.BotCallbackAnswer: a
   button of a bot's message pressed, with the data the button carries. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_bot_callback_answer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    const unsigned char *data,
    unsigned long data_length)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL ||
        (data == 0 && data_length != 0UL)) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x9342ca07UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL); /* data follows */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, data, data_length);
    }
    return status;
}

/* Its answer: messages.botCallbackAnswer#36585ea4 flags:#
   alert:flags.1?true has_url:flags.3?true native_ui:flags.4?true
   message:flags.0?string url:flags.2?string cache_time:int. */
int tg_mtproto_parse_bot_callback_answer(unsigned long constructor,
                                         const unsigned char *body,
                                         unsigned long body_length,
                                         int *alert,
                                         char *message,
                                         unsigned long message_size,
                                         char *url,
                                         unsigned long url_size)
{
    tg_mtproto_tl_reader reader;
    unsigned long flags;
    unsigned long cache_time;

    if (constructor != 0x36585ea4UL || body == 0 || alert == 0 ||
        message == 0 || message_size == 0UL || url == 0 ||
        url_size == 0UL) {
        return 0;
    }
    *alert = 0;
    message[0] = '\0';
    url[0] = '\0';
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
        ((flags & 1UL) != 0UL &&
         tg_read_string_copy(&reader, message, message_size) !=
             TG_MTPROTO_TL_OK) ||
        ((flags & 4UL) != 0UL &&
         tg_read_string_copy(&reader, url, url_size) != TG_MTPROTO_TL_OK) ||
        tg_mtproto_tl_read_u32(&reader, &cache_time) != TG_MTPROTO_TL_OK) {
        message[0] = '\0';
        url[0] = '\0';
        return 0;
    }
    *alert = (flags & 2UL) != 0UL;
    return 1;
}

#if !defined(TG_NO_GUI) /* the window alone shows the count */
static tg_mtproto_tl_status tg_read_message_replies(
    tg_mtproto_tl_reader *reader, int *comments, unsigned long *replies);

/* views:flags.10?int, which stands after the media behind
   reply_markup:flags.6?ReplyMarkup and entities:flags.7?Vector<MessageEntity>.
   `reader` stands right after a media that was read to its last byte; the
   fields are read on a copy. A keyboard the caller has not read past, or
   entities that do not read, leave the count unknown. */
static void tg_read_views_after_media(const tg_mtproto_tl_reader *reader,
                                      unsigned long flags,
                                      tg_mtproto_message_text *out)
{
    tg_msg_entity ents[TG_MSG_ENTITY_MAX];
    tg_mtproto_tl_reader trial;
    unsigned long views;
    int ent_count = 0;

    if ((flags & (1UL << 10)) == 0UL || (flags & 64UL) != 0UL) {
        return;
    }
    trial = *reader;
    if ((flags & 128UL) != 0UL &&
        tg_read_message_entity_vector(&trial, ents, TG_MSG_ENTITY_MAX,
                                      &ent_count) != TG_MTPROTO_TL_OK) {
        return;
    }
    if (tg_mtproto_tl_read_u32(&trial, &views) != TG_MTPROTO_TL_OK ||
        views > 0x7fffffffUL) {
        return;
    }
    out->views = views;
    out->has_views = 1U;
    /* forwards:flags.10?int, then replies:flags.23?MessageReplies: the
       comments of a channel's post */
    if ((flags & (1UL << 23)) != 0UL) {
        unsigned long forwards;
        unsigned long replies = 0UL;
        int comments = 0;

        if (tg_mtproto_tl_read_u32(&trial, &forwards) == TG_MTPROTO_TL_OK &&
            tg_read_message_replies(&trial, &comments, &replies) ==
                TG_MTPROTO_TL_OK &&
            comments && replies <= 0x7fffffffUL) {
            out->has_comments = 1U;
            out->comments = replies;
        }
    }
}
#endif

/* Reaction constructors already used by the old skip walker. The optional
   lists follow core.telegram.org/constructor/messagePeerReaction and
   /constructor/messageReactor; none of those peers need to be retained. */
static tg_mtproto_tl_status tg_read_reaction(tg_mtproto_tl_reader *reader,
                                            unsigned long *cp)
{
    unsigned long constructor;
    char text[32];

    *cp = 0UL;
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK)
        return TG_MTPROTO_TL_INVALID_DATA;
    switch (constructor) {
    case 0x79f5d419UL: /* reactionEmpty */
    case 0x523da4ebUL: /* reactionPaid */
        return TG_MTPROTO_TL_OK;
    case 0x1b2286b8UL: /* reactionEmoji */
        if (tg_read_string_copy(reader, text, sizeof(text)) != TG_MTPROTO_TL_OK)
            return TG_MTPROTO_TL_INVALID_DATA;
        *cp = tg_reaction_parse_emoji(text);
        return TG_MTPROTO_TL_OK;
    case 0x8935fc73UL: /* reactionCustomEmoji */
        return tg_skip_u32s(reader, 2UL);
    default:
        return TG_MTPROTO_TL_INVALID_DATA;
    }
}

/* messageReplies#83d60fc2 flags:# comments:flags.0?true replies:int
   replies_pts:int recent_repliers:flags.1?Vector<Peer>
   channel_id:flags.0?long max_id:flags.2?int read_max_id:flags.3?int,
   read to its end. When asked, *comments says whether these are the
   comments of a channel's post and *replies how many there are. */
static tg_mtproto_tl_status tg_read_message_replies(
    tg_mtproto_tl_reader *reader, int *comments, unsigned long *replies)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long total;
    unsigned long count;
    unsigned long scratch_hi;
    unsigned long scratch_lo;
    unsigned long i;
    tg_mtproto_dialog_peer peer;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_MESSAGE_REPLIES_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &total) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 2UL) != 0UL) {
        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        for (i = 0UL; i < count; ++i) {
            if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
        }
    }
    if ((flags & 1UL) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 4UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (comments != 0) {
        *comments = (flags & 1UL) != 0UL;
    }
    if (replies != 0) {
        *replies = total;
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_message_replies(
    tg_mtproto_tl_reader *reader)
{
    return tg_read_message_replies(reader, 0, 0);
}

tg_mtproto_tl_status tg_mtproto_read_message_reactions(
    tg_mtproto_tl_reader *reader, tg_reactions *out)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long item_flags;
    unsigned long count;
    unsigned long total;
    unsigned long cp;
    unsigned long scratch;
    unsigned long i;
    int slot;
    int j;
    tg_reactions parsed;
    tg_mtproto_dialog_peer peer;

    memset(&parsed, 0, sizeof(parsed));
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_MESSAGE_REACTIONS_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK)
        return TG_MTPROTO_TL_INVALID_DATA;
    parsed.min = (unsigned char)(flags & 1UL);
    for (i = 0UL; i < count; ++i) {
        if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
            constructor != TG_REACTION_COUNT_CONSTRUCTOR ||
            tg_mtproto_tl_read_u32(reader, &item_flags) != TG_MTPROTO_TL_OK ||
            ((item_flags & 1UL) != 0UL &&
             tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) ||
            tg_read_reaction(reader, &cp) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &total) != TG_MTPROTO_TL_OK ||
            total > 2147483647UL)
            return TG_MTPROTO_TL_INVALID_DATA;
        if (total == 0UL) continue;
        slot = parsed.count;
        if (slot >= TG_REACTION_MAX) {
            slot = -1;
            /* Prefer our reactions to an unchosen fourth entry, so a full
               row can still offer the remove toggle. chosen_order may be 0. */
            if ((item_flags & 1UL) != 0UL) {
                for (j = TG_REACTION_MAX - 1; j >= 0; --j) {
                    if (!parsed.items[j].chosen) { slot = j; break; }
                }
            }
        } else {
            ++parsed.count;
        }
        if (slot >= 0)
            tg_reaction_set(&parsed.items[slot], cp, total,
                             (item_flags & 1UL) != 0UL);
    }
    if ((flags & 2UL) != 0UL) { /* recent_reactions: flags.1 */
        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK)
            return TG_MTPROTO_TL_INVALID_DATA;
        for (i = 0UL; i < count; ++i) {
            if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
                constructor != 0x8c79b63cUL ||
                tg_skip_u32s(reader, 1UL) != TG_MTPROTO_TL_OK ||
                tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK ||
                tg_skip_u32s(reader, 1UL) != TG_MTPROTO_TL_OK ||
                tg_read_reaction(reader, &cp) != TG_MTPROTO_TL_OK)
                return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if ((flags & 16UL) != 0UL) { /* top_reactors: flags.4 */
        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK)
            return TG_MTPROTO_TL_INVALID_DATA;
        for (i = 0UL; i < count; ++i) {
            if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
                constructor != 0x4ba3a95aUL ||
                tg_mtproto_tl_read_u32(reader, &item_flags) != TG_MTPROTO_TL_OK ||
                ((item_flags & 8UL) != 0UL &&
                 tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) ||
                tg_skip_u32s(reader, 1UL) != TG_MTPROTO_TL_OK)
                return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if (out != 0) *out = parsed;
    return TG_MTPROTO_TL_OK;
}

/* core.telegram.org/constructor/updateMessageReactions: flags.0 carries a
   topic id, flags.1 a saved peer. The latter is a different conversation. */
tg_mtproto_tl_status tg_mtproto_read_update_message_reactions(
    tg_mtproto_tl_reader *reader, tg_mtproto_dialog_peer *peer,
    unsigned long *message_id, tg_reactions *out)
{
    unsigned long flags;
    unsigned long scratch;
    tg_mtproto_dialog_peer saved;

    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_read_peer_ref(reader, peer) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, message_id) != TG_MTPROTO_TL_OK ||
        ((flags & 1UL) != 0UL &&
         tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) ||
        ((flags & 2UL) != 0UL &&
         tg_read_peer_ref(reader, &saved) != TG_MTPROTO_TL_OK) ||
        tg_mtproto_read_message_reactions(reader, out) != TG_MTPROTO_TL_OK)
        return TG_MTPROTO_TL_INVALID_DATA;
    if ((flags & 2UL) != 0UL) peer->peer_constructor = 0UL;
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_input_group_call(
    tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_INPUT_GROUP_CALL) {
        return tg_skip_u32s(reader, 4UL); /* id:long access_hash:long */
    }
    if (constructor == TG_INPUT_GROUP_CALL_SLUG) {
        return tg_skip_string(reader);
    }
    if (constructor == TG_INPUT_GROUP_CALL_INVITE_MESSAGE) {
        return tg_skip_u32s(reader, 1UL);
    }
    return TG_MTPROTO_TL_INVALID_DATA;
}

/* users:Vector<long> of an action: the first id, and how many there are. */
static tg_mtproto_tl_status tg_read_action_users(tg_mtproto_tl_reader *reader,
                                                 tg_mtproto_message_text *out)
{
    unsigned long count;
    unsigned long hi;
    unsigned long lo;
    unsigned long i;

    if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
        count > 4096UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->service_user_count = count;
    for (i = 0UL; i < count; ++i) {
        if (tg_mtproto_tl_read_u64(reader, &hi, &lo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (i == 0UL) {
            out->service_user_hi = hi;
            out->service_user_lo = lo;
        }
    }
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_read_action_user(tg_mtproto_tl_reader *reader,
                                                tg_mtproto_message_text *out)
{
    out->service_user_count = 1UL;
    return tg_mtproto_tl_read_u64(reader, &out->service_user_hi,
                                  &out->service_user_lo);
}

/* The MessageAction of a service message. *complete says the reader now
   stands just past it; an action whose wording is known but whose fields
   are not walked here leaves it 0, and the caller stops at its line. */
static tg_mtproto_tl_status tg_read_message_action(
    tg_mtproto_tl_reader *reader, tg_mtproto_message_text *out,
    int *complete)
{
    static tg_mtproto_photo_meta photo; /* only skipped: off the stack */
    unsigned long flags;
    unsigned long scratch;
    unsigned long hi;
    unsigned long lo;
    tg_mtproto_tl_status status;

    *complete = 0;
    if (tg_mtproto_tl_read_u32(reader, &out->service_action) !=
        TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    status = TG_MTPROTO_TL_OK;
    switch (out->service_action) {
    case TG_ACTION_EMPTY:
    case TG_ACTION_CHAT_DELETE_PHOTO:
    case TG_ACTION_PIN_MESSAGE:
    case TG_ACTION_HISTORY_CLEAR:
    case TG_ACTION_SCREENSHOT_TAKEN:
    case TG_ACTION_CONTACT_SIGN_UP:
    case TG_ACTION_CHAT_JOINED_BY_REQUEST:
        break;
    case TG_ACTION_CHAT_CREATE:
        status = tg_read_string_copy(reader, out->text, sizeof(out->text));
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_read_action_users(reader, out);
        }
        break;
    case TG_ACTION_CHAT_EDIT_TITLE:
    case TG_ACTION_CHANNEL_CREATE:
    case TG_ACTION_CUSTOM:
        status = tg_read_string_copy(reader, out->text, sizeof(out->text));
        break;
    case TG_ACTION_CHAT_EDIT_PHOTO:
    case TG_ACTION_SUGGEST_PROFILE_PHOTO:
        status = tg_mtproto_read_photo(reader, &photo);
        break;
    case TG_ACTION_CHAT_ADD_USER:
        status = tg_read_action_users(reader, out);
        break;
    case TG_ACTION_CHAT_DELETE_USER:
    case TG_ACTION_CHAT_JOINED_BY_LINK:
        status = tg_read_action_user(reader, out);
        break;
    case TG_ACTION_CHAT_MIGRATE_TO:
        status = tg_mtproto_tl_read_u64(reader, &hi, &lo);
        break;
    case TG_ACTION_CHANNEL_MIGRATE_FROM:
        status = tg_read_string_copy(reader, out->text, sizeof(out->text));
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u64(reader, &hi, &lo);
        }
        break;
    case TG_ACTION_GAME_SCORE:
        status = tg_mtproto_tl_read_u64(reader, &hi, &lo);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u32(reader, &out->service_value);
        }
        break;
    case TG_ACTION_PHONE_CALL:
        /* flags:# video:flags.2?true call_id:long
           reason:flags.0?PhoneCallDiscardReason duration:flags.1?int */
        status = tg_mtproto_tl_read_u32(reader, &out->service_flags);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u64(reader, &hi, &lo);
        }
        if (status == TG_MTPROTO_TL_OK && (out->service_flags & 1UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &out->service_reason);
            if (status == TG_MTPROTO_TL_OK &&
                out->service_reason == TG_CALL_DISCARD_MIGRATE_CONFERENCE) {
                status = tg_skip_string(reader);
            } else if (status == TG_MTPROTO_TL_OK &&
                       out->service_reason != TG_CALL_DISCARD_MISSED &&
                       out->service_reason != TG_CALL_DISCARD_DISCONNECT &&
                       out->service_reason != TG_CALL_DISCARD_HANGUP &&
                       out->service_reason != TG_CALL_DISCARD_BUSY) {
                status = TG_MTPROTO_TL_INVALID_DATA;
            }
        }
        if (status == TG_MTPROTO_TL_OK && (out->service_flags & 2UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &out->service_value);
        }
        break;
    case TG_ACTION_BOT_ALLOWED:
        /* flags:# domain:flags.0?string app:flags.2?BotApp: a BotApp is not
           walked, so the line stands there */
        status = tg_mtproto_tl_read_u32(reader, &flags);
        if (status == TG_MTPROTO_TL_OK && (flags & 4UL) != 0UL) {
            return TG_MTPROTO_TL_OK;
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 1UL) != 0UL) {
            status = tg_skip_string(reader);
        }
        break;
    case TG_ACTION_GROUP_CALL:
        /* flags:# call:InputGroupCall duration:flags.0?int */
        status = tg_mtproto_tl_read_u32(reader, &out->service_flags);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_skip_input_group_call(reader);
        }
        if (status == TG_MTPROTO_TL_OK && (out->service_flags & 1UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &out->service_value);
        }
        break;
    case TG_ACTION_INVITE_TO_GROUP_CALL:
        status = tg_skip_input_group_call(reader);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_read_action_users(reader, out);
        }
        break;
    case TG_ACTION_SET_MESSAGES_TTL:
        /* flags:# period:int auto_setting_from:flags.0?long */
        status = tg_mtproto_tl_read_u32(reader, &flags);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u32(reader, &out->service_value);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 1UL) != 0UL) {
            status = tg_mtproto_tl_read_u64(reader, &hi, &lo);
        }
        break;
    case TG_ACTION_GROUP_CALL_SCHEDULED:
        status = tg_skip_input_group_call(reader);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u32(reader, &scratch);
        }
        break;
    case TG_ACTION_TOPIC_CREATE:
        /* flags:# title:string icon_color:int icon_emoji_id:flags.0?long */
        status = tg_mtproto_tl_read_u32(reader, &flags);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_read_string_copy(reader, out->text, sizeof(out->text));
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_read_u32(reader, &scratch);
        }
        if (status == TG_MTPROTO_TL_OK && (flags & 1UL) != 0UL) {
            status = tg_mtproto_tl_read_u64(reader, &hi, &lo);
        }
        break;
    case TG_ACTION_TOPIC_EDIT:
        /* flags:# title:flags.0?string icon_emoji_id:flags.1?long
           closed:flags.2?Bool hidden:flags.3?Bool */
        out->service_value = 0UL;
        status = tg_mtproto_tl_read_u32(reader, &out->service_flags);
        if (status == TG_MTPROTO_TL_OK && (out->service_flags & 1UL) != 0UL) {
            status = tg_read_string_copy(reader, out->text, sizeof(out->text));
        }
        if (status == TG_MTPROTO_TL_OK && (out->service_flags & 2UL) != 0UL) {
            status = tg_mtproto_tl_read_u64(reader, &hi, &lo);
        }
        /* service_value: 1 closed, 2 open again; 4 hidden, 8 shown */
        if (status == TG_MTPROTO_TL_OK && (out->service_flags & 4UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &scratch);
            if (status == TG_MTPROTO_TL_OK) {
                out->service_value |= scratch == 0x997275b5UL ? 1UL : 2UL;
            }
        }
        if (status == TG_MTPROTO_TL_OK && (out->service_flags & 8UL) != 0UL) {
            status = tg_mtproto_tl_read_u32(reader, &scratch);
            if (status == TG_MTPROTO_TL_OK) {
                out->service_value |= scratch == 0x997275b5UL ? 4UL : 8UL;
            }
        }
        break;
    case TG_ACTION_BOOST_APPLY:
        status = tg_mtproto_tl_read_u32(reader, &out->service_value);
        break;
    case TG_ACTION_WEB_VIEW_DATA_SENT:
        status = tg_skip_string(reader);
        break;
    case TG_ACTION_WEB_VIEW_DATA_SENT_ME:
        status = tg_skip_string(reader);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_skip_string(reader);
        }
        break;
    default:
        /* gifts, payments, giveaways and whatever comes next: a generic line,
           and the walk resyncs past the fields */
        return TG_MTPROTO_TL_OK;
    }
    if (status != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    *complete = 1;
    return TG_MTPROTO_TL_OK;
}

/* messageService#7a800e0a flags:# ... id:int from_id:flags.8?Peer
   peer_id:Peer saved_peer_id:flags.28?Peer reply_to:flags.3?MessageReplyHeader
   date:int action:MessageAction reactions:flags.20?MessageReactions
   ttl_period:flags.25?int (layer 214), read after its constructor. It is
   kept as a message with a line to show (has_text), even when the action
   carries no string. *complete as for tg_read_message_action. */
static tg_mtproto_tl_status tg_read_service_message(
    tg_mtproto_tl_reader *reader, tg_mtproto_message_text *out,
    tg_mtproto_dialog_peer *out_dest, int *complete)
{
    unsigned long flags;
    unsigned long scratch;
    tg_mtproto_dialog_peer peer;
    int action_complete;

    *complete = 0;
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &out->id) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->flags = flags;
    out->is_out = (flags & 2UL) != 0UL;
    if ((flags & (1UL << 8)) != 0UL) {
        if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->from_constructor = peer.peer_constructor;
        out->from_id_hi = peer.id_hi;
        out->from_id_lo = peer.id_lo;
    }
    if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (out_dest != 0) {
        *out_dest = peer;
    }
    if ((flags & (1UL << 28)) != 0UL &&
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL) {
        if (tg_read_message_reply_header(reader, &out->reply_to_msg_id,
                                         out->reply_quote,
                                         sizeof(out->reply_quote),
                                         &out->topic_id) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        /* a header that only names the forum topic is no reply */
        out->has_reply =
            !(out->topic_id != 0UL && out->reply_to_msg_id == 0UL);
    }
    if (tg_mtproto_tl_read_u32(reader, &out->date) != TG_MTPROTO_TL_OK ||
        tg_read_message_action(reader, out, &action_complete) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->has_text = 1;
    if (!action_complete) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags & (1UL << 20)) != 0UL &&
        tg_mtproto_read_message_reactions(reader, &out->reactions) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    out->reactions_known = 1;
    if ((flags & (1UL << 25)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    *complete = 1;
    return TG_MTPROTO_TL_OK;
}

static tg_mtproto_tl_status tg_skip_common_message(
    tg_mtproto_tl_reader *reader)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long flags2;
    unsigned long scratch_hi;
    unsigned long scratch_lo;
    tg_mtproto_dialog_peer peer;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_MESSAGE_EMPTY_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch_lo) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 1UL) != 0UL &&
            tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    }
    if (constructor == TG_MESSAGE_SERVICE_CONSTRUCTOR) {
        static tg_mtproto_message_text service; /* only skipped: off the stack */
        int complete;

        memset(&service, 0, sizeof(service));
        if (tg_read_service_message(reader, &service, 0, &complete) !=
                TG_MTPROTO_TL_OK ||
            !complete) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != TG_MESSAGE_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &flags2) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 8)) != 0UL &&
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 29)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 28)) != 0UL && /* saved_peer_id (Saved Messages);
           was mis-gated on flags2.2 and desynced the whole self-chat walk */
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 4UL) != 0UL &&
        tg_skip_message_fwd_header(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 64UL) != 0UL || (flags & 512UL) != 0UL ||
        (flags2 & 8UL) != 0UL || (flags2 & 128UL) != 0UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 11)) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags2 & 1UL) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL &&
        tg_skip_message_reply_header(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK ||
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 128UL) != 0UL &&
        tg_skip_message_entity_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 10)) != 0UL) {
        if (tg_mtproto_tl_read_u32(reader, &scratch_lo) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch_lo) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if ((flags & (1UL << 23)) != 0UL &&
        tg_skip_message_replies(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 15)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 16)) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 17)) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 20)) != 0UL &&
        tg_mtproto_read_message_reactions(reader, 0) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 22)) != 0UL &&
        tg_skip_restriction_reason_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 25)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 30)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags2 & 32UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags2 & 64UL) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* --- polls ---------------------------------------------------------------
   poll#58747131 id:long flags:# closed:flags.0?true public_voters:flags.1?true
     multiple_choice:flags.2?true quiz:flags.3?true question:TextWithEntities
     answers:Vector<PollAnswer> close_period:flags.4?int close_date:flags.5?int
   pollAnswer#ff16e2ca text:TextWithEntities option:bytes
   textWithEntities#751f3146 text:string entities:Vector<MessageEntity>
   pollResults#7adf2420 flags:# min:flags.0?true
     results:flags.1?Vector<PollAnswerVoters> total_voters:flags.2?int
     recent_voters:flags.3?Vector<Peer> solution:flags.4?string
     solution_entities:flags.4?Vector<MessageEntity>
   pollAnswerVoters#3b6ddad2 flags:# chosen:flags.0?true correct:flags.1?true
     option:bytes voters:int
   Read from the layer 214 schema. */
#define TG_MESSAGE_MEDIA_POLL_CONSTRUCTOR 0x4bd6e798UL
#define TG_POLL_CONSTRUCTOR 0x58747131UL
#define TG_POLL_ANSWER_CONSTRUCTOR 0xff16e2caUL
#define TG_TEXT_WITH_ENTITIES_CONSTRUCTOR 0x751f3146UL
#define TG_POLL_RESULTS_CONSTRUCTOR 0x7adf2420UL
#define TG_POLL_ANSWER_VOTERS_CONSTRUCTOR 0x3b6ddad2UL
#define TG_MESSAGES_SEND_VOTE_CONSTRUCTOR 0x10ea6184UL

/* The latest polls read, the newest use last: a poll outside them is
   still shown (its text was written when it was read), only not voted. */
static tg_mtproto_poll tg_poll_table[TG_MTPROTO_POLLS_MAX];
static unsigned long tg_poll_stamp[TG_MTPROTO_POLLS_MAX];
static unsigned long tg_poll_clock = 0UL;
static tg_mtproto_poll tg_poll_scratch; /* large: not on the stack */

static tg_mtproto_tl_status tg_skip_message_entity_vector(
    tg_mtproto_tl_reader *reader);

static int tg_poll_slot(unsigned long id_hi, unsigned long id_lo)
{
    int i;

    if (id_hi == 0UL && id_lo == 0UL) {
        return -1;
    }
    for (i = 0; i < TG_MTPROTO_POLLS_MAX; ++i) {
        if (tg_poll_table[i].id_hi == id_hi &&
            tg_poll_table[i].id_lo == id_lo) {
            return i;
        }
    }
    return -1;
}

const tg_mtproto_poll *tg_mtproto_poll_find(unsigned long id_hi,
                                            unsigned long id_lo)
{
    int at = tg_poll_slot(id_hi, id_lo);

    return at >= 0 ? &tg_poll_table[at] : 0;
}

/* textWithEntities: the text into the buffer, the entities walked past. */
static tg_mtproto_tl_status tg_read_text_with_entities(
    tg_mtproto_tl_reader *reader, char *text, unsigned long size)
{
    unsigned long constructor;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_TEXT_WITH_ENTITIES_CONSTRUCTOR ||
        tg_read_string_copy_cut(reader, text, size, 0) != TG_MTPROTO_TL_OK ||
        tg_skip_message_entity_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* A Poll, constructor included. Answers past the ones kept are walked
   and left out; an option longer than the buffer cannot be voted and
   makes the poll unreadable rather than half right. */
static tg_mtproto_tl_status tg_read_poll(tg_mtproto_tl_reader *reader,
                                         tg_mtproto_poll *poll)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long count;
    unsigned long scratch;
    unsigned long i;

    memset(poll, 0, sizeof(*poll));
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_POLL_CONSTRUCTOR ||
        tg_mtproto_tl_read_u64(reader, &poll->id_hi, &poll->id_lo) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_read_text_with_entities(reader, poll->question,
                                   sizeof(poll->question)) !=
            TG_MTPROTO_TL_OK ||
        tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
        count > 64UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    poll->closed = (flags & 1UL) != 0UL;
    poll->public_voters = (flags & 2UL) != 0UL;
    poll->multiple = (flags & 4UL) != 0UL;
    poll->quiz = (flags & 8UL) != 0UL;
    for (i = 0UL; i < count; ++i) {
        char skipped[4];
        unsigned char option[TG_MTPROTO_POLL_OPTION_MAX];
        unsigned long option_len = 0UL;
        int keep = i < (unsigned long)TG_MTPROTO_POLL_ANSWERS_MAX;
        tg_mtproto_poll_answer *a = keep ? &poll->answers[i] : 0;

        if (tg_mtproto_tl_read_u32(reader, &constructor) !=
                TG_MTPROTO_TL_OK ||
            constructor != TG_POLL_ANSWER_CONSTRUCTOR ||
            tg_read_text_with_entities(reader, keep ? a->text : skipped,
                                       keep ? sizeof(a->text)
                                            : sizeof(skipped)) !=
                TG_MTPROTO_TL_OK ||
            tg_read_bytes_copy(reader, option, sizeof(option),
                               &option_len) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if (keep) {
            memcpy(a->option, option, (size_t)option_len);
            a->option_len = (unsigned char)option_len;
            poll->answer_count = (unsigned char)(i + 1UL);
        }
    }
    if ((flags & 16UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 32UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

/* A PollResults onto the poll just read (or the one kept): the voters of
   each answer by its option, and the total. What follows them (the
   recent voters, a quiz's explanation) is not read: no caller needs the
   reader past this point. */
static tg_mtproto_tl_status tg_read_poll_results(tg_mtproto_tl_reader *reader,
                                                 tg_mtproto_poll *poll)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long count;
    unsigned long i;
    int k;

    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_POLL_RESULTS_CONSTRUCTOR ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    poll->has_results = 0;
    poll->results_min = (flags & 1UL) != 0UL;
    if ((flags & 2UL) != 0UL) {
        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
            count > 64UL) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        for (k = 0; k < (int)poll->answer_count; ++k) {
            poll->answers[k].voters = 0UL;
            if (!poll->results_min) {
                poll->answers[k].chosen = 0;
                poll->answers[k].correct = 0;
            }
        }
        if (!poll->results_min) {
            poll->voted = 0;
        }
        for (i = 0UL; i < count; ++i) {
            unsigned char option[TG_MTPROTO_POLL_OPTION_MAX];
            unsigned long option_len = 0UL;
            unsigned long aflags;
            unsigned long voters;

            if (tg_mtproto_tl_read_u32(reader, &constructor) !=
                    TG_MTPROTO_TL_OK ||
                constructor != TG_POLL_ANSWER_VOTERS_CONSTRUCTOR ||
                tg_mtproto_tl_read_u32(reader, &aflags) !=
                    TG_MTPROTO_TL_OK ||
                tg_read_bytes_copy(reader, option, sizeof(option),
                                   &option_len) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_read_u32(reader, &voters) !=
                    TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            for (k = 0; k < (int)poll->answer_count; ++k) {
                tg_mtproto_poll_answer *a = &poll->answers[k];

                if ((unsigned long)a->option_len == option_len &&
                    memcmp(a->option, option, (size_t)option_len) == 0) {
                    a->voters = voters;
                    if (!poll->results_min) {
                        a->chosen = (aflags & 1UL) != 0UL;
                        a->correct = (aflags & 2UL) != 0UL;
                        if (a->chosen) {
                            poll->voted = 1;
                        }
                    }
                    break;
                }
            }
        }
        poll->has_results = 1;
    }
    if ((flags & 4UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &poll->total_voters) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    /* recent_voters:flags.3?Vector<Peer>, then a quiz's explanation,
       solution:flags.4?string with its entities (left unread: nothing of
       the results comes after them). What follows the votes is a bonus:
       when it does not read, the votes above still stand. */
    if ((flags & 8UL) != 0UL) {
        tg_mtproto_dialog_peer voter;

        if (tg_read_vector_count(reader, &count) != TG_MTPROTO_TL_OK ||
            count > 64UL) {
            return TG_MTPROTO_TL_OK;
        }
        for (i = 0UL; i < count; ++i) {
            if (tg_read_peer_ref(reader, &voter) != TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_OK;
            }
        }
    }
    if ((flags & 16UL) != 0UL) {
        int cut = 0;

        if (tg_read_string_copy_cut(reader, poll->solution,
                                    sizeof(poll->solution), &cut) !=
            TG_MTPROTO_TL_OK) {
            poll->solution[0] = '\0';
            return TG_MTPROTO_TL_OK;
        }
        tg_msg_sanitize_markers(poll->solution);
    }
    return TG_MTPROTO_TL_OK;
}

/* Keeps the poll, in the place of the same poll or of the one unused for
   longest. What this account chose is carried over when the copy coming
   in does not say (results that are "min", or none at all). Returns the
   poll as kept. */
static const tg_mtproto_poll *tg_poll_store(const tg_mtproto_poll *in)
{
    tg_mtproto_poll *slot;
    int at = tg_poll_slot(in->id_hi, in->id_lo);
    int k;

    if (in->id_hi == 0UL && in->id_lo == 0UL) {
        return 0;
    }
    if (at < 0) {
        at = 0;
        for (k = 1; k < TG_MTPROTO_POLLS_MAX; ++k) {
            if (tg_poll_stamp[k] < tg_poll_stamp[at]) {
                at = k;
            }
        }
        tg_poll_table[at] = *in;
    } else {
        tg_mtproto_poll old = tg_poll_table[at];

        tg_poll_table[at] = *in;
        slot = &tg_poll_table[at];
        if (!in->has_results || in->results_min) {
            slot->voted = old.voted;
            for (k = 0; k < (int)slot->answer_count &&
                        k < (int)old.answer_count; ++k) {
                slot->answers[k].chosen = old.answers[k].chosen;
                slot->answers[k].correct = old.answers[k].correct;
                if (!in->has_results) {
                    slot->answers[k].voters = old.answers[k].voters;
                }
            }
            if (!in->has_results) {
                slot->has_results = old.has_results;
                slot->total_voters = old.total_voters;
            }
        }
        if (in->solution[0] == '\0') {
            /* the explanation comes once, with the answer given */
            memcpy(slot->solution, old.solution, sizeof(slot->solution));
        }
    }
    tg_poll_stamp[at] = ++tg_poll_clock;
    return &tg_poll_table[at];
}

static void tg_poll_text_add(char *out, unsigned long size, unsigned long *n,
                             const char *s)
{
    while (*s != '\0' && *n + 1UL < size) {
        out[(*n)++] = *s++;
    }
    out[*n] = '\0';
}

/* A text that filled its buffer may end inside a character: back to that
   character's start. A character that is whole at the very end stays. */
static void tg_poll_text_whole(char *out, unsigned long size, unsigned long n)
{
    unsigned long lead = n;

    if (n + 1UL < size || n == 0UL) {
        return;
    }
    while (lead > 0UL && ((unsigned char)out[lead - 1UL] & 0xc0U) == 0x80U) {
        --lead;
    }
    if (lead > 0UL && (unsigned char)out[lead - 1UL] >= 0xc0U) {
        unsigned char c = (unsigned char)out[lead - 1UL];
        unsigned long need = c >= 0xf0U ? 4UL : c >= 0xe0U ? 3UL : 2UL;

        if (n - (lead - 1UL) < need) {
            out[lead - 1UL] = '\0';
        }
    }
}

void tg_mtproto_poll_text(const tg_mtproto_poll *poll, char *out,
                          unsigned long size)
{
    char number[40];
    unsigned long n = 0UL;
    int k;

    if (out == 0 || size == 0UL) {
        return;
    }
    out[0] = '\0';
    if (poll == 0) {
        return;
    }
    tg_poll_text_add(out, size, &n, "[");
    tg_poll_text_add(out, size, &n,
                     poll->quiz ? TG_STR_U8(MSG_S_W_QUIZ)
                                : TG_STR_U8(MSG_S_W_POLL));
    tg_poll_text_add(out, size, &n, "] ");
    tg_poll_text_add(out, size, &n, poll->question);
    for (k = 0; k < (int)poll->answer_count; ++k) {
        const tg_mtproto_poll_answer *a = &poll->answers[k];

        if (poll->has_results) {
            /* The share of the votes cast, rounded to the nearest. */
            unsigned long share =
                poll->total_voters > 0UL
                    ? ((a->voters * 100UL) + (poll->total_voters / 2UL)) /
                          poll->total_voters
                    : 0UL;

            if (share > 100UL) {
                share = 100UL; /* several answers each: more votes than voters */
            }
            sprintf(number, "\n%d. %lu%% ", k + 1, share);
        } else {
            sprintf(number, "\n%d. ", k + 1);
        }
        tg_poll_text_add(out, size, &n, number);
        tg_poll_text_add(out, size, &n, a->text);
        if (a->chosen && a->correct) {
            tg_poll_text_add(out, size, &n,
                             TG_STR_U8(MSG_S_POLL_YOUR_RIGHT));
        } else if (a->chosen) {
            tg_poll_text_add(out, size, &n,
                             poll->quiz ? TG_STR_U8(MSG_S_POLL_YOUR_ANSWER)
                                        : TG_STR_U8(MSG_S_POLL_YOUR_VOTE));
        } else if (a->correct) {
            tg_poll_text_add(out, size, &n, TG_STR_U8(MSG_S_POLL_RIGHT));
        }
    }
    tg_poll_text_add(out, size, &n, "\n");
    if (poll->has_results) {
        tg_locale_format(number, sizeof(number),
                         poll->total_voters == 1UL
                             ? TG_STR_U8(MSG_S_POLL_VOTES_1)
                             : TG_STR_U8(MSG_S_POLL_VOTES),
                         poll->total_voters);
        tg_poll_text_add(out, size, &n, number);
    } else {
        tg_poll_text_add(out, size, &n,
                         poll->closed ? TG_STR_U8(MSG_S_POLL_NO_RESULTS)
                                      : TG_STR_U8(MSG_S_POLL_VOTE_TO_SEE));
    }
    if (poll->closed) {
        tg_poll_text_add(out, size, &n, TG_STR_U8(MSG_S_POLL_CLOSED));
    } else if (poll->multiple && !poll->voted) {
        tg_poll_text_add(out, size, &n, TG_STR_U8(MSG_S_POLL_SEVERAL));
    }
    if (poll->public_voters) {
        tg_poll_text_add(out, size, &n, TG_STR_U8(MSG_S_POLL_PUBLIC));
    }
    if (poll->solution[0] != '\0') {
        tg_poll_text_add(out, size, &n, "\n");
        tg_poll_text_add(out, size, &n, TG_STR_U8(MSG_S_POLL_WHY));
        tg_poll_text_add(out, size, &n, poll->solution);
    }
    tg_poll_text_whole(out, size, n);
}

int tg_mtproto_read_update_message_poll(tg_mtproto_tl_reader *reader,
                                        unsigned long *id_hi,
                                        unsigned long *id_lo)
{
    const tg_mtproto_poll *kept;
    unsigned long flags;
    unsigned long hi;
    unsigned long lo;

    if (reader == 0 ||
        tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        (flags & ~1UL) != 0UL ||
        tg_mtproto_tl_read_u64(reader, &hi, &lo) != TG_MTPROTO_TL_OK) {
        return 0;
    }
    kept = tg_mtproto_poll_find(hi, lo);
    if (kept == 0) {
        return 0; /* a poll this client does not hold: nothing shows it */
    }
    if ((flags & 1UL) != 0UL) {
        /* The poll comes along. What this account chose travels with the
           results below, when they say it. */
        int k;

        if (tg_read_poll(reader, &tg_poll_scratch) != TG_MTPROTO_TL_OK ||
            tg_poll_scratch.id_hi != hi || tg_poll_scratch.id_lo != lo) {
            return 0;
        }
        tg_poll_scratch.voted = kept->voted;
        for (k = 0; k < (int)tg_poll_scratch.answer_count &&
                    k < (int)kept->answer_count; ++k) {
            tg_poll_scratch.answers[k].chosen = kept->answers[k].chosen;
            tg_poll_scratch.answers[k].correct = kept->answers[k].correct;
        }
    } else {
        tg_poll_scratch = *kept;
    }
    if (tg_read_poll_results(reader, &tg_poll_scratch) != TG_MTPROTO_TL_OK) {
        return 0;
    }
    (void)tg_poll_store(&tg_poll_scratch);
    if (id_hi != 0) {
        *id_hi = hi;
    }
    if (id_lo != 0) {
        *id_lo = lo;
    }
    return 1;
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_vote(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    const tg_mtproto_poll *poll,
    unsigned long mask)
{
    tg_mtproto_tl_status status;
    unsigned long count = 0UL;
    int k;

    if (writer == 0 || poll == 0 || message_id == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    for (k = 0; k < (int)poll->answer_count; ++k) {
        if ((mask & (1UL << k)) != 0UL) {
            ++count;
        }
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_SEND_VOTE_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, count);
    }
    for (k = 0; k < (int)poll->answer_count && status == TG_MTPROTO_TL_OK;
         ++k) {
        if ((mask & (1UL << k)) != 0UL) {
            status = tg_mtproto_tl_write_bytes(
                writer, poll->answers[k].option,
                (unsigned long)poll->answers[k].option_len);
        }
    }
    return status;
}

/* messages.getPollVotes#b86e380e flags:# peer:InputPeer id:int
   option:flags.0?bytes offset:flags.1?string limit:int: who voted, in a
   poll whose votes are public. Asked without an option and without an
   offset: the first `limit` votes of the whole poll, each saying which
   answer it is for. Layer 214. */
#define TG_MESSAGES_GET_POLL_VOTES_CONSTRUCTOR 0xb86e380eUL
#define TG_MESSAGE_PEER_VOTE_CONSTRUCTOR 0xb6cc2d5cUL
#define TG_MESSAGE_PEER_VOTE_INPUT_OPTION_CONSTRUCTOR 0x74cda504UL
#define TG_MESSAGE_PEER_VOTE_MULTIPLE_CONSTRUCTOR 0x4628f6e6UL

tg_mtproto_tl_status tg_mtproto_build_messages_get_poll_votes(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    unsigned long limit)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL || limit == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_MESSAGES_GET_POLL_VOTES_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, limit);
    }
    return status;
}

#if !defined(TG_NO_GUI) /* asked from a message's menu */
/* messages.getMessageReadParticipants#31c1c44f peer:InputPeer msg_id:int
   = Vector<ReadParticipantDate> (layer 214 schema): who read one of the
   account's own messages in a small group, and when. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_read_participants(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x31c1c44fUL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    return status;
}

/* Its answer: readParticipantDate#4a4ff172 user_id:long date:int, a vector
   of them. Up to `max` are given, newest reading first as Telegram sends
   them. The count read, or -1 when the body is no such vector. */
int tg_mtproto_parse_read_participants(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length,
                                       tg_mtproto_read_participant *out,
                                       int max)
{
    tg_mtproto_tl_reader reader;
    unsigned long count;
    unsigned long i;
    int n = 0;

    if (constructor != TG_VECTOR_CONSTRUCTOR || body == 0 || out == 0 ||
        max <= 0) {
        return -1;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &count) != TG_MTPROTO_TL_OK ||
        count > (body_length - 4UL) / 16UL) {
        return -1;
    }
    for (i = 0UL; i < count; ++i) {
        tg_mtproto_read_participant one;
        unsigned long item;

        if (tg_mtproto_tl_read_u32(&reader, &item) != TG_MTPROTO_TL_OK ||
            item != 0x4a4ff172UL ||
            tg_mtproto_tl_read_u64(&reader, &one.id_hi, &one.id_lo) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &one.date) != TG_MTPROTO_TL_OK) {
            return -1;
        }
        if (n < max) {
            out[n++] = one;
        }
    }
    return n;
}

/* users.getFullUser#b60f5918 id:InputUser = users.UserFull (layer 214
   schema), asked for one thing: whether this account blocked the
   person. */
tg_mtproto_tl_status tg_mtproto_build_users_get_full_user(
    tg_mtproto_tl_writer *writer,
    unsigned long user_id_hi,
    unsigned long user_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || (user_id_hi == 0UL && user_id_lo == 0UL)) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xb60f5918UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_USER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, user_id_hi, user_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi,
                                         access_hash_lo);
    }
    return status;
}

/* Its answer: users.userFull#3b6d152e full_user:UserFull chats users, with
   userFull#c577b5ad flags:# blocked:flags.0?true ... first. 1 = blocked,
   0 = not, -1 when the body is no such answer. */
int tg_mtproto_parse_user_full_blocked(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length)
{
    tg_mtproto_tl_reader reader;
    unsigned long inner;
    unsigned long flags;

    if (constructor != 0x3b6d152eUL || body == 0) {
        return -1;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &inner) != TG_MTPROTO_TL_OK ||
        inner != 0xc577b5adUL ||
        tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK) {
        return -1;
    }
    return (flags & 1UL) != 0UL ? 1 : 0;
}
#endif

/* messages.translateText#63183030 flags:# peer:flags.0?InputPeer
   id:flags.0?Vector<int> text:flags.1?Vector<TextWithEntities>
   to_lang:string = messages.TranslatedText (layer 214 schema): one
   message of a chat, by its id. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_scheduled_history(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xf516760bUL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* hash */
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_scheduled_act(
    tg_mtproto_tl_writer *writer,
    int send_now,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, send_now ? 0xbd38850aUL
                                                      : 0x59ae2b16UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_translate_message(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    const char *to_lang)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL || to_lang == 0 ||
        to_lang[0] == '\0' || strlen(to_lang) > 8UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x63183030UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL); /* peer and id */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, to_lang);
    }
    return status;
}

/* Its answer: messages.translateResult#33db32f8
   result:Vector<TextWithEntities>, textWithEntities#751f3146 text:string
   entities:Vector<MessageEntity>. The first text is what was asked. */
int tg_mtproto_parse_translate_result(unsigned long constructor,
                                      const unsigned char *body,
                                      unsigned long body_length, char *out,
                                      unsigned long size)
{
    tg_mtproto_tl_reader reader;
    unsigned long count;
    unsigned long item;

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    if (constructor != 0x33db32f8UL || body == 0) {
        return 0;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK ||
        count == 0UL ||
        tg_mtproto_tl_read_u32(&reader, &item) != TG_MTPROTO_TL_OK ||
        item != 0x751f3146UL ||
        tg_read_string_copy(&reader, out, size) != TG_MTPROTO_TL_OK) {
        out[0] = '\0';
        return 0;
    }
    tg_msg_sanitize_markers(out);
    return out[0] != '\0';
}

/* account.getAuthorizations#e320c158 = account.Authorizations and
   auth.resetAuthorizations#9fab0d1a = Bool (layer 214 schema): where the
   account is logged in, and every place but this one logged out. */
tg_mtproto_tl_status tg_mtproto_build_account_get_authorizations(
    tg_mtproto_tl_writer *writer)
{
    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_mtproto_tl_write_u32(writer, 0xe320c158UL);
}

tg_mtproto_tl_status tg_mtproto_build_auth_reset_authorizations(
    tg_mtproto_tl_writer *writer)
{
    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_mtproto_tl_write_u32(writer, 0x9fab0d1aUL);
}

/* What another device says of itself is drawn here: no line break, no
   mark of the painter. */
static void tg_device_text_clean(char *text)
{
    for (; *text != '\0'; ++text) {
        if ((unsigned char)*text < 0x20U) {
            *text = ' ';
        }
    }
}

/* account.authorizations#4bff8ea0 authorization_ttl_days:int
   authorizations:Vector<Authorization>, each authorization#ad01d61d
   flags:# current:flags.0?true ... hash:long device_model:string
   platform:string system_version:string api_id:int app_name:string
   app_version:string date_created:int date_active:int ip:string
   country:string region:string. */
int tg_mtproto_parse_authorizations(unsigned long constructor,
                                    const unsigned char *body,
                                    unsigned long body_length,
                                    tg_mtproto_device *out, int max)
{
    tg_mtproto_tl_reader reader;
    unsigned long count;
    unsigned long word;
    unsigned long i;
    int n = 0;

    if (constructor != 0x4bff8ea0UL || body == 0 || out == 0 || max <= 0) {
        return -1;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &word) != TG_MTPROTO_TL_OK ||
        tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK ||
        count > 1000UL) {
        return -1;
    }
    for (i = 0UL; i < count; ++i) {
        tg_mtproto_device one;
        unsigned long flags;
        char platform[16];
        char version[16];
        char name[24];
        char release[16];

        memset(&one, 0, sizeof(one));
        if (tg_mtproto_tl_read_u32(&reader, &word) != TG_MTPROTO_TL_OK ||
            word != 0xad01d61dUL ||
            tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(&reader, &one.hash_hi, &one.hash_lo) !=
                TG_MTPROTO_TL_OK ||
            tg_read_string_copy(&reader, one.device, sizeof(one.device)) !=
                TG_MTPROTO_TL_OK ||
            tg_read_string_copy(&reader, platform, sizeof(platform)) !=
                TG_MTPROTO_TL_OK ||
            tg_read_string_copy(&reader, version, sizeof(version)) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &word) != TG_MTPROTO_TL_OK ||
            tg_read_string_copy(&reader, name, sizeof(name)) !=
                TG_MTPROTO_TL_OK ||
            tg_read_string_copy(&reader, release, sizeof(release)) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &word) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &one.date_active) !=
                TG_MTPROTO_TL_OK ||
            tg_skip_string(&reader) != TG_MTPROTO_TL_OK || /* ip */
            tg_read_string_copy(&reader, one.country, sizeof(one.country)) !=
                TG_MTPROTO_TL_OK ||
            tg_skip_string(&reader) != TG_MTPROTO_TL_OK) { /* region */
            return -1;
        }
        one.current = (flags & 1UL) != 0UL;
        sprintf(one.app, "%.23s%s%.15s", name,
                name[0] != '\0' && release[0] != '\0' ? " " : "", release);
        sprintf(one.system, "%.15s%s%.15s", platform,
                platform[0] != '\0' && version[0] != '\0' ? " " : "",
                version);
        tg_device_text_clean(one.app);
        tg_device_text_clean(one.device);
        tg_device_text_clean(one.system);
        tg_device_text_clean(one.country);
        if (n < max) {
            out[n] = one;
        }
        ++n;
    }
    return n;
}

/* messages.getDiscussionMessage#446972fd peer:InputPeer msg_id:int =
   messages.DiscussionMessage (layer 214 schema): the copy of a channel's
   post in its discussion group, which the comments answer. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_discussion_message(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x446972fdUL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    return status;
}

/* contacts.block#2e2e8734 and contacts.unblock#b550d328, both flags:#
   my_stories_from:flags.0?true id:InputPeer = Bool (layer 214 schema): a
   person can no longer write to this account, or can again. Asked of a
   person only: nothing else is blocked from here. */
tg_mtproto_tl_status tg_mtproto_build_contacts_block(
    tg_mtproto_tl_writer *writer,
    int block,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || peer_constructor != TG_PEER_USER_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     block ? 0x2e2e8734UL : 0xb550d328UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    return status;
}

/* One vote of a votes list: who, and the answers chosen (bit 0 = the
   poll's first answer). */
typedef struct tg_poll_vote {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long mask;
    int is_user;
} tg_poll_vote;

static tg_poll_vote tg_poll_votes[TG_MTPROTO_POLL_VOTES_MAX];

/* The bit of the answer of `poll` that this option stands for, 0 when it
   is none of them. */
static unsigned long tg_poll_option_bit(const tg_mtproto_poll *poll,
                                        const unsigned char *option,
                                        unsigned long length)
{
    int k;

    for (k = 0; k < (int)poll->answer_count; ++k) {
        if ((unsigned long)poll->answers[k].option_len == length &&
            memcmp(poll->answers[k].option, option, (size_t)length) == 0) {
            return 1UL << k;
        }
    }
    return 0UL;
}

/* The votes of a messages.votesList#4899484e flags:# count:int
   votes:Vector<MessagePeerVote> chats:Vector<Chat> users:Vector<User>
   next_offset:flags.0?string into tg_poll_votes; `body` starts after the
   constructor. messagePeerVote#b6cc2d5c peer:Peer option:bytes date:int,
   messagePeerVoteMultiple#4628f6e6 peer:Peer options:Vector<bytes>
   date:int, messagePeerVoteInputOption#74cda504 peer:Peer date:int (the
   answer to a question about one option: it names none). Returns how
   many were kept, -1 when the list does not read; *total is the count
   Telegram gives, *listed how many votes the list holds. */
static int tg_poll_read_votes(const tg_mtproto_poll *poll,
                              const unsigned char *body,
                              unsigned long body_length,
                              unsigned long *total, unsigned long *listed)
{
    tg_mtproto_tl_reader reader;
    unsigned long flags;
    unsigned long count;
    unsigned long i;
    int kept = 0;

    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, total) != TG_MTPROTO_TL_OK ||
        tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK ||
        count > 1000UL) {
        return -1;
    }
    *listed = count;
    for (i = 0UL; i < count; ++i) {
        tg_mtproto_dialog_peer peer;
        const unsigned char *bytes;
        unsigned long length;
        unsigned long constructor;
        unsigned long options = 1UL;
        unsigned long date;
        unsigned long mask = 0UL;
        unsigned long k;

        if (tg_mtproto_tl_read_u32(&reader, &constructor) !=
                TG_MTPROTO_TL_OK ||
            tg_read_peer_ref(&reader, &peer) != TG_MTPROTO_TL_OK) {
            return -1;
        }
        if (constructor == TG_MESSAGE_PEER_VOTE_MULTIPLE_CONSTRUCTOR) {
            if (tg_read_vector_count(&reader, &options) !=
                    TG_MTPROTO_TL_OK ||
                options > 64UL) {
                return -1;
            }
        } else if (constructor ==
                   TG_MESSAGE_PEER_VOTE_INPUT_OPTION_CONSTRUCTOR) {
            options = 0UL;
        } else if (constructor != TG_MESSAGE_PEER_VOTE_CONSTRUCTOR) {
            return -1;
        }
        for (k = 0UL; k < options; ++k) {
            if (tg_mtproto_tl_read_bytes(&reader, &bytes, &length) !=
                TG_MTPROTO_TL_OK) {
                return -1;
            }
            mask |= tg_poll_option_bit(poll, bytes, length);
        }
        if (tg_mtproto_tl_read_u32(&reader, &date) != TG_MTPROTO_TL_OK) {
            return -1;
        }
        if (mask != 0UL && kept < TG_MTPROTO_POLL_VOTES_MAX) {
            tg_poll_votes[kept].id_hi = peer.id_hi;
            tg_poll_votes[kept].id_lo = peer.id_lo;
            tg_poll_votes[kept].mask = mask;
            tg_poll_votes[kept].is_user =
                peer.peer_constructor == TG_PEER_USER_CONSTRUCTOR;
            ++kept;
        }
    }
    return kept;
}

int tg_mtproto_poll_has_names(const tg_mtproto_poll *poll)
{
    return poll != 0 && poll->public_voters && poll->has_results &&
           poll->total_voters > 0UL;
}

/* How many characters the UTF-8 text holds. */
static unsigned long tg_poll_chars(const char *s)
{
    unsigned long n = 0UL;

    for (; *s != '\0'; ++s) {
        if (((unsigned char)*s & 0xc0U) != 0x80U) {
            ++n;
        }
    }
    return n;
}

int tg_mtproto_poll_voters_text(const tg_mtproto_poll *poll,
                                const unsigned char *body,
                                unsigned long body_length,
                                unsigned long width, char *out,
                                unsigned long size, unsigned long *total)
{
    char name[TG_MTPROTO_POLL_VOTER_NAME_MAX];
    char number[72];
    unsigned long n = 0UL;
    unsigned long count = 0UL;
    unsigned long listed = 0UL;
    int kept;
    int k;
    int v;

    if (total != 0) {
        *total = 0UL;
    }
    if (out == 0 || size == 0UL) {
        return -1;
    }
    out[0] = '\0';
    if (poll == 0 || body == 0) {
        return -1;
    }
    kept = tg_poll_read_votes(poll, body, body_length, &count, &listed);
    if (kept < 0) {
        return -1;
    }
    if (total != 0) {
        *total = count;
    }
    for (k = 0; k < (int)poll->answer_count; ++k) {
        unsigned long col;
        int named = 0;

        sprintf(number, "%s%d. ", k > 0 ? "\n" : "", k + 1);
        tg_poll_text_add(out, size, &n, number);
        tg_poll_text_add(out, size, &n, poll->answers[k].text);
        tg_poll_text_add(out, size, &n, ":");
        col = tg_poll_chars(number) + tg_poll_chars(poll->answers[k].text) +
              1UL - (k > 0 ? 1UL : 0UL); /* the line break is no column */
        for (v = 0; v < kept; ++v) {
            unsigned long len;

            if ((tg_poll_votes[v].mask & (1UL << k)) == 0UL) {
                continue;
            }
            if (!tg_poll_votes[v].is_user ||
                !tg_mtproto_find_user_name(body, body_length,
                                           tg_poll_votes[v].id_hi,
                                           tg_poll_votes[v].id_lo, name,
                                           sizeof(name))) {
                tg_locale_format(name, sizeof(name), "%s",
                                 tg_poll_votes[v].is_user
                                     ? TG_STR_U8(MSG_S_POLL_SOMEONE)
                                     : TG_STR_U8(MSG_S_POLL_A_CHANNEL));
            }
            tg_msg_sanitize_markers(name);
            len = tg_poll_chars(name);
            if (named) {
                /* the names break between two of them, never inside one */
                if (width != 0UL && col + 2UL + len > width) {
                    tg_poll_text_add(out, size, &n, ",\n   ");
                    col = 3UL;
                } else {
                    tg_poll_text_add(out, size, &n, ", ");
                    col += 2UL;
                }
            } else if (width != 0UL && col + 1UL + len > width) {
                tg_poll_text_add(out, size, &n, "\n   ");
                col = 3UL;
            } else {
                tg_poll_text_add(out, size, &n, " ");
                col += 1UL;
            }
            tg_poll_text_add(out, size, &n, name);
            col += len;
            named = 1;
        }
        if (!named) {
            /* part of a longer list says nothing about the rest of it */
            tg_poll_text_add(out, size, &n,
                             count > listed
                                 ? TG_STR_U8(MSG_S_POLL_NOBODY_SO_FAR)
                                 : TG_STR_U8(MSG_S_POLL_NOBODY));
        }
    }
    if (count > listed) {
        tg_poll_text_add(out, size, &n, "\n");
        tg_locale_format(number, sizeof(number),
                         TG_STR_U8(MSG_S_POLL_LATEST), listed, count);
        tg_poll_text_add(out, size, &n, number);
    }
    tg_poll_text_whole(out, size, n);
    return kept;
}

#if !defined(TG_NO_GUI)
/* A poll made here: messages.sendMedia#ac55d9c1 with
   inputMediaPoll#f94e5f1 flags:# poll:Poll
   correct_answers:flags.0?Vector<bytes> solution:flags.1?string
   solution_entities:flags.1?Vector<MessageEntity>. The poll#58747131 goes
   with id 0 and its flags (public_voters flags.1, multiple_choice
   flags.2, quiz flags.3), the question and the answers as
   textWithEntities without entities, each answer's option one byte, '0'
   for the first, as the official clients number them. A quiz names its
   right answer, by that option, and may explain it. Layer 214. The
   texts are UTF-8; two to TG_MTPROTO_POLL_CREATE_MAX answers, none empty.
   The window only: the text client has nowhere to type one. */
#define TG_INPUT_MEDIA_POLL_CONSTRUCTOR 0x0f94e5f1UL

static tg_mtproto_tl_status tg_write_text_with_entities(
    tg_mtproto_tl_writer *writer, const char *text)
{
    tg_mtproto_tl_status status;

    status = tg_mtproto_tl_write_u32(writer,
                                     TG_TEXT_WITH_ENTITIES_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, text);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_send_media_poll(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *question,
    const char *const *answers,
    unsigned int count,
    unsigned int kind,
    int correct,
    const char *solution,
    unsigned long random_id_hi,
    unsigned long random_id_lo)
{
    tg_mtproto_tl_status status;
    unsigned int k;
    int quiz = (kind & TG_MTPROTO_POLL_NEW_QUIZ) != 0U;
    int why = quiz && solution != 0 && solution[0] != '\0';

    if (writer == 0 || question == 0 || question[0] == '\0' ||
        answers == 0 || count < 2U || count > TG_MTPROTO_POLL_CREATE_MAX) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    /* A quiz has one right answer, so it cannot allow several; only a
       quiz has an explanation. */
    if ((quiz && ((kind & TG_MTPROTO_POLL_NEW_MULTIPLE) != 0U ||
                  correct < 0 || correct >= (int)count)) ||
        (!quiz && solution != 0 && solution[0] != '\0')) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    for (k = 0U; k < count; ++k) {
        if (answers[k] == 0 || answers[k][0] == '\0') {
            return TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
    }
    status = tg_mtproto_tl_write_u32(writer, 0xac55d9c1UL);
    if (status == TG_MTPROTO_TL_OK) {
        /* sendMedia flags: reply_to (flags.0) in a forum topic */
        status = tg_mtproto_tl_write_u32(writer, tg_send_media_flags());
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_media_reply_to(writer);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_MEDIA_POLL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* media flags: correct_answers flags.0, solution flags.1 */
        status = tg_mtproto_tl_write_u32(writer, (quiz ? 1UL : 0UL) |
                                                     (why ? 2UL : 0UL));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_POLL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* id: new */
    }
    if (status == TG_MTPROTO_TL_OK) {
        /* public_voters flags.1, multiple_choice flags.2, quiz flags.3 */
        status = tg_mtproto_tl_write_u32(
            writer,
            ((kind & TG_MTPROTO_POLL_NEW_PUBLIC) != 0U ? 2UL : 0UL) |
                ((kind & TG_MTPROTO_POLL_NEW_MULTIPLE) != 0U ? 4UL : 0UL) |
                (quiz ? 8UL : 0UL));
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_text_with_entities(writer, question);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, (unsigned long)count);
    }
    for (k = 0U; k < count && status == TG_MTPROTO_TL_OK; ++k) {
        unsigned char option = (unsigned char)('0' + k);

        status = tg_mtproto_tl_write_u32(writer, TG_POLL_ANSWER_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_write_text_with_entities(writer, answers[k]);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_bytes(writer, &option, 1UL);
        }
    }
    if (quiz && status == TG_MTPROTO_TL_OK) {
        /* correct_answers:Vector<bytes>: the one right answer's option */
        unsigned char option = (unsigned char)('0' + correct);

        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, 1UL);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_bytes(writer, &option, 1UL);
        }
    }
    if (why && status == TG_MTPROTO_TL_OK) {
        /* solution:string solution_entities:Vector<MessageEntity> */
        status = tg_write_string(writer, solution);
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
        }
        if (status == TG_MTPROTO_TL_OK) {
            status = tg_mtproto_tl_write_u32(writer, 0UL);
        }
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, ""); /* message: no caption */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, random_id_hi, random_id_lo);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_messages_edit_message_close_poll(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    unsigned long poll_id_hi,
    unsigned long poll_id_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || message_id == 0UL ||
        (poll_id_hi == 0UL && poll_id_lo == 0UL)) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xdfd14005UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL << 14); /* media */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_input_peer(writer, peer_constructor, peer_id_hi,
                                     peer_id_lo, access_hash_hi,
                                     access_hash_lo, has_access_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, message_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_MEDIA_POLL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* media flags */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_POLL_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, poll_id_hi, poll_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL); /* closed */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_text_with_entities(writer, "");
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* no answers */
    }
    return status;
}

int tg_mtproto_read_message_media_poll(tg_mtproto_tl_reader *reader,
                                       unsigned long *id_hi,
                                       unsigned long *id_lo)
{
    if (reader == 0 ||
        tg_read_poll(reader, &tg_poll_scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_poll_find(tg_poll_scratch.id_hi,
                             tg_poll_scratch.id_lo) == 0) {
        return 0; /* not a poll, or one this client does not hold */
    }
    (void)tg_read_poll_results(reader, &tg_poll_scratch);
    (void)tg_poll_store(&tg_poll_scratch);
    if (id_hi != 0) {
        *id_hi = tg_poll_scratch.id_hi;
    }
    if (id_lo != 0) {
        *id_lo = tg_poll_scratch.id_lo;
    }
    return 1;
}

int tg_mtproto_poll_mark_closed(unsigned long id_hi, unsigned long id_lo)
{
    int at = tg_poll_slot(id_hi, id_lo);

    if (at < 0 || tg_poll_table[at].closed) {
        return 0;
    }
    tg_poll_table[at].closed = 1;
    return 1;
}
#endif /* !TG_NO_GUI: a poll made here */

/* A short bracketed placeholder for a media-only message (no caption), so the
   transcript shows "[Photo]" instead of an empty bubble. The client does not
   download media -- this is awareness only. Constructor ids verified against the
   Telegram TL schema (core.telegram.org); anything else falls back to "[Media]". */
static const char *tg_mtproto_media_label(unsigned long constructor)
{
    switch (constructor) {
    case 0x695150d7UL: /* messageMediaPhoto */
        return TG_STR_U8(MSG_S_LBL_PHOTO);
    case 0x52d8ccd9UL: /* messageMediaDocument (file/video/voice/sticker/gif) */
        return TG_STR_U8(MSG_S_LBL_FILE);
    case 0x56e0d474UL: /* messageMediaGeo */
        return TG_STR_U8(MSG_S_LBL_LOCATION);
    case 0xddf10c3bUL: /* messageMediaWebPage: a link the server previewed */
        return TG_STR_U8(MSG_S_LBL_LINK);
    default:
        return TG_STR_U8(MSG_S_LBL_MEDIA);
    }
}

/* Bounded append for the label builders: stops at the cap and keeps the string
   terminated, which is exactly what a fixed size bubble label wants. */
static void tg_label_append(char *text, unsigned long text_size,
                            unsigned long *n, const char *s)
{
    while (*s != '\0' && *n + 1UL < text_size) {
        text[(*n)++] = *s++;
    }
    text[*n] = '\0';
}

/* m:ss, or h:mm:ss once past the hour. `buf` needs TG_DURATION_BUF bytes.
   The hour count is clamped rather than trusted: it comes off the wire, a
   four digit hour is already not a real clip, and a caller reading a fixed
   buffer should not have to reason about how wide a long is on its lane. */
#define TG_DURATION_BUF 24U
#define TG_DURATION_HOURS_MAX 9999UL
static void tg_format_duration(unsigned long seconds, char *buf)
{
    unsigned long h = seconds / 3600UL;
    unsigned long m = (seconds / 60UL) % 60UL;
    unsigned long s = seconds % 60UL;

    if (h > TG_DURATION_HOURS_MAX) {
        h = TG_DURATION_HOURS_MAX;
    }
    if (h != 0UL) {
        sprintf(buf, "%lu:%02lu:%02lu", h, m, s);
    } else {
        sprintf(buf, "%lu:%02lu", m, s);
    }
}

/* Builds the transcript label for an attached document into `text`. A plain
   file gets its name and a compact human size (B / KB / MB from the 64-bit
   size); the kinds people actually recognise get told apart, because
   "[File: sticker.webp (14 KB)]" says nothing a reader wants to know and
   "[Video 1:32 640x360]" says everything. Media-only messages (no caption)
   show this instead of an empty bubble; the document meta itself is captured
   separately for the download, so a shorter label costs no function. */
static void tg_mtproto_format_document_label(
    const tg_mtproto_document_meta *doc, char *text, unsigned long text_size)
{
    char size_buf[24];
    char dur_buf[TG_DURATION_BUF];
    char geo_buf[24];
    const char *name;
    unsigned long n = 0UL;
    const char *p;

    if (text_size < 8UL) {
        if (text_size > 0UL) {
            text[0] = '\0';
        }
        return;
    }
    /* A sticker stands for an emoji, and that emoji is the whole message. The
       .webp behind it has a name nobody wants to read and a size nobody cares
       about, so neither appears. */
    if (doc->kind == (unsigned char)TG_MTPROTO_DOC_KIND_STICKER) {
        tg_label_append(text, text_size, &n, "[");
        tg_label_append(text, text_size, &n, TG_STR_U8(MSG_S_W_STICKER));
        if (doc->alt[0] != '\0') {
            tg_label_append(text, text_size, &n, " ");
            tg_label_append(text, text_size, &n, doc->alt);
        }
        tg_label_append(text, text_size, &n, "]");
        return;
    }
    /* Human size: exact enough for a label; treats >4GB as MB (avatars/docs on
       these systems are far smaller, and 64-bit division is costly on 68k). */
    if (doc->size_hi != 0UL || doc->size_lo >= 1048576UL) {
        unsigned long mb = (doc->size_hi != 0UL)
                               ? (4096UL + doc->size_lo / 1048576UL)
                               : (doc->size_lo / 1048576UL);
        sprintf(size_buf, "%lu MB", mb);
    } else if (doc->size_lo >= 1024UL) {
        sprintf(size_buf, "%lu KB", doc->size_lo / 1024UL);
    } else {
        sprintf(size_buf, "%lu B", doc->size_lo);
    }
    dur_buf[0] = '\0';
    geo_buf[0] = '\0';
    if (doc->duration != 0UL) {
        tg_format_duration(doc->duration, dur_buf);
    }
    /* Geometry only when it is geometry: past the largest sensor anyone will
       point at an Amiga, the number says nothing and would not fit either. */
    if (doc->width != 0UL && doc->height != 0UL &&
        doc->width <= 99999UL && doc->height <= 99999UL) {
        sprintf(geo_buf, "%lux%lu", doc->width, doc->height);
    }
    switch (doc->kind) {
    case TG_MTPROTO_DOC_KIND_VIDEO:
    case TG_MTPROTO_DOC_KIND_GIF:
        /* A clip is its length and its shape, not its camera filename. The
           GIF keeps the size because it is the one people forward blind. */
        tg_label_append(text, text_size, &n, "[");
        tg_label_append(text, text_size, &n,
                        (doc->kind == TG_MTPROTO_DOC_KIND_GIF)
                            ? TG_STR_U8(MSG_S_W_GIF)
                            : TG_STR_U8(MSG_S_W_VIDEO));
        if (dur_buf[0] != '\0') {
            tg_label_append(text, text_size, &n, " ");
            tg_label_append(text, text_size, &n, dur_buf);
        }
        if (geo_buf[0] != '\0') {
            tg_label_append(text, text_size, &n, " ");
            tg_label_append(text, text_size, &n, geo_buf);
        }
        tg_label_append(text, text_size, &n, " (");
        tg_label_append(text, text_size, &n, size_buf);
        tg_label_append(text, text_size, &n, ")]");
        return;
    case TG_MTPROTO_DOC_KIND_VOICE:
        /* A voice note has no name worth showing: it is a length. */
        tg_label_append(text, text_size, &n, "[");
        tg_label_append(text, text_size, &n, TG_STR_U8(MSG_S_W_VOICE));
        if (dur_buf[0] != '\0') {
            tg_label_append(text, text_size, &n, " ");
            tg_label_append(text, text_size, &n, dur_buf);
        }
        tg_label_append(text, text_size, &n, " (");
        tg_label_append(text, text_size, &n, size_buf);
        tg_label_append(text, text_size, &n, ")]");
        return;
    case TG_MTPROTO_DOC_KIND_AUDIO:
        /* Music keeps its filename: it is how you know which track it is. */
        name = (doc->file_name[0] != '\0') ? doc->file_name
                                           : TG_STR_U8(MSG_S_W_AUDIO);
        tg_label_append(text, text_size, &n, "[");
        tg_label_append(text, text_size, &n, TG_STR_U8(MSG_S_W_AUDIO));
        tg_label_append(text, text_size, &n, ": ");
        tg_label_append(text, text_size, &n, name);
        if (dur_buf[0] != '\0') {
            tg_label_append(text, text_size, &n, " ");
            tg_label_append(text, text_size, &n, dur_buf);
        }
        tg_label_append(text, text_size, &n, " (");
        tg_label_append(text, text_size, &n, size_buf);
        tg_label_append(text, text_size, &n, ")]");
        return;
    default:
        break;
    }
    name = (doc->file_name[0] != '\0') ? doc->file_name
                                       : TG_STR_U8(MSG_S_W_FILE);
    text[n++] = '[';
    for (p = TG_STR_U8(MSG_S_W_FILE); *p != '\0' && n + 1UL < text_size;
         ++p) {
        text[n++] = *p;
    }
    for (p = ": "; *p != '\0' && n + 1UL < text_size; ++p) {
        text[n++] = *p;
    }
    for (p = name; *p != '\0' && n + 1UL < text_size; ++p) {
        text[n++] = *p;
    }
    for (p = " ("; *p != '\0' && n + 1UL < text_size; ++p) {
        text[n++] = *p;
    }
    for (p = size_buf; *p != '\0' && n + 1UL < text_size; ++p) {
        text[n++] = *p;
    }
    for (p = ")]"; *p != '\0' && n + 1UL < text_size; ++p) {
        text[n++] = *p;
    }
    text[n] = '\0';
}

/* A link preview is a page the server fetched on our behalf, so the fields are
   short by construction. These caps are the bubble's, not the protocol's. */
#define TG_WEBPAGE_SITE_MAX 40U
#define TG_WEBPAGE_TITLE_MAX 96U
#define TG_WEBPAGE_DESC_MAX 128U

/* Reads the WebPage of a messageMediaWebPage and appends the two preview lines
   under the message text: the bracketed site and title, then the first line of
   the description. A bare pasted link used to show the URL and nothing else.

   Only the fields a text bubble can show are read, in TL declaration order,
   and the walk stops right after the photo. It never needs to go further:
   cached_page:flags.10 is an Instant View article, a recursive tree of page
   blocks and rich text that would cost more code than the whole feature, and
   the caller abandons the reader after the media in any case.

   Constructors verified at core.telegram.org: messageMediaWebPage ddf10c3b,
   webPage e89c45b2, and the three that carry nothing to show, webPageEmpty
   211a1788, webPagePending b0d13e47, webPageNotModified 7311ca11. A pending
   preview is the server still fetching the page; it arrives later through
   updateWebPage. Keep its id to match that later update. */
tg_mtproto_tl_status tg_mtproto_read_web_page(tg_mtproto_tl_reader *reader,
                                             tg_mtproto_web_page *out)
{
    char site[TG_WEBPAGE_SITE_MAX];
    char title[TG_WEBPAGE_TITLE_MAX];
    char desc[TG_WEBPAGE_DESC_MAX];
    char type[12];
    unsigned long ctor;
    unsigned long flags;
    unsigned long scratch;
    unsigned long n;
    unsigned long i;
    int url_cut = 0;

    if (reader == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    type[0] = '\0';
    site[0] = '\0';
    title[0] = '\0';
    desc[0] = '\0';
    if (tg_mtproto_tl_read_u32(reader, &ctor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (ctor == 0x7311ca11UL) { /* webPageNotModified */
        return TG_MTPROTO_TL_OK;
    }
    if (ctor == 0xb0d13e47UL || ctor == 0x211a1788UL) {
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo) !=
                TG_MTPROTO_TL_OK ||
            ((flags & 1UL) != 0UL &&
             tg_skip_string(reader) != TG_MTPROTO_TL_OK) ||
            (ctor == 0xb0d13e47UL &&
             tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK)) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->pending = ctor == 0xb0d13e47UL;
        return TG_MTPROTO_TL_OK;
    }
    if (ctor != 0xe89c45b2UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(reader, &out->id_hi, &out->id_lo) != TG_MTPROTO_TL_OK ||
        tg_read_string_copy_cut(reader, out->url, sizeof(out->url),
                                &url_cut) != TG_MTPROTO_TL_OK ||
        tg_skip_string(reader) != TG_MTPROTO_TL_OK ||  /* display_url */
        tg_mtproto_tl_read_u32(reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    /* The address is kept only whole, and only if it can stand in a line
       of text: no blanks, no control or marker bytes. */
    for (i = 0UL; out->url[i] != '\0'; ++i) {
        if ((unsigned char)out->url[i] <= ' ') {
            url_cut = 1;
            break;
        }
    }
    if (url_cut) {
        out->url[0] = '\0';
    }
    if ((flags & 1UL) != 0UL && /* type: "article", "photo", "video", ... */
        tg_read_string_copy(reader, type, sizeof(type)) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->opens_link = out->url[0] != '\0' && strcmp(type, "photo") != 0;
    if ((flags & 2UL) != 0UL &&
        tg_read_string_copy(reader, site, sizeof(site)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 4UL) != 0UL &&
        tg_read_string_copy(reader, title, sizeof(title)) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL &&
        tg_read_string_copy(reader, desc, sizeof(desc)) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_trim_utf8_tail(site);
    tg_trim_utf8_tail(title);
    /* The description is a paragraph; the bubble gets its first line. */
    for (i = 0UL; desc[i] != '\0'; ++i) {
        if (desc[i] == '\n' || desc[i] == '\r') {
            desc[i] = '\0';
            break;
        }
    }
    tg_trim_utf8_tail(desc);
    /* The preview photo is a plain Photo, so it goes through the same bounded
       inline pipeline as any other and obeys the same Inline photos setting.
       The message keeps its own text, so this is never a photo-only bubble. */
    if ((flags & 16UL) != 0UL) {
        if (tg_mtproto_read_photo(reader, &out->photo) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    if (site[0] == '\0' && title[0] == '\0' && desc[0] == '\0') {
        return TG_MTPROTO_TL_OK; /* nothing to label */
    }
    n = (unsigned long)strlen(out->text);
    if (site[0] != '\0' || title[0] != '\0') {
        if (n != 0UL && n + 1UL < sizeof(out->text)) {
            out->text[n++] = '\n';
            out->text[n] = '\0';
        }
        tg_label_append(out->text, sizeof(out->text), &n, "[");
        tg_label_append(out->text, sizeof(out->text), &n,
                        TG_STR_U8(MSG_S_W_LINK));
        tg_label_append(out->text, sizeof(out->text), &n, ": ");
        if (site[0] != '\0') {
            tg_label_append(out->text, sizeof(out->text), &n, site);
            if (title[0] != '\0') {
                tg_label_append(out->text, sizeof(out->text), &n, " - ");
            }
        }
        tg_label_append(out->text, sizeof(out->text), &n, title);
        tg_label_append(out->text, sizeof(out->text), &n, "]");
    }
    if (desc[0] != '\0') {
        if (n != 0UL && n + 1UL < sizeof(out->text)) {
            out->text[n++] = '\n';
            out->text[n] = '\0';
        }
        tg_label_append(out->text, sizeof(out->text), &n, desc);
    }
    tg_msg_sanitize_markers(out->text);
    return TG_MTPROTO_TL_OK;
}

/* Whether the text shows this address already: compared without the
   scheme and a closing slash, and without regard to case, since a message
   says "Example.com/a" where the page says "https://example.com/a". */
static int tg_text_mentions_url(const char *text, const char *url)
{
    unsigned long len;
    unsigned long i;
    unsigned long k;

    if (text == 0 || url == 0) {
        return 0;
    }
    if (strncmp(url, "https://", 8U) == 0) {
        url += 8;
    } else if (strncmp(url, "http://", 7U) == 0) {
        url += 7;
    }
    len = (unsigned long)strlen(url);
    while (len > 0UL && url[len - 1UL] == '/') {
        --len;
    }
    if (len == 0UL) {
        return 0;
    }
    for (i = 0UL; text[i] != '\0'; ++i) {
        for (k = 0UL; k < len; ++k) {
            unsigned char a = (unsigned char)text[i + k];
            unsigned char b = (unsigned char)url[k];

            if (a == '\0') {
                return 0; /* the rest of the text is shorter than it */
            }
            if (a >= 'A' && a <= 'Z') {
                a = (unsigned char)(a - 'A' + 'a');
            }
            if (b >= 'A' && b <= 'Z') {
                b = (unsigned char)(b - 'A' + 'a');
            }
            if (a != b) {
                break;
            }
        }
        if (k == len) {
            return 1;
        }
    }
    return 0;
}

int tg_mtproto_web_page_suffix(const tg_mtproto_web_page *page,
                               const char *message_text, unsigned long room,
                               char *out, unsigned long out_size)
{
    unsigned long n = 0UL;
    unsigned long need;

    if (out == 0 || out_size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    if (page == 0) {
        return 0;
    }
    tg_label_append(out, out_size, &n, page->text);
    if (page->url[0] == '\0') {
        return 0;
    }
    if (tg_text_mentions_url(message_text, page->url)) {
        return 1;
    }
    /* The break before the suffix, the one before the address, the
       address, the terminator. */
    need = (message_text != 0 && message_text[0] != '\0' ? 1UL : 0UL) + n +
           (n != 0UL ? 1UL : 0UL) + (unsigned long)strlen(page->url) + 1UL;
    if (need > room || need > out_size) {
        return 0;
    }
    if (n != 0UL) {
        tg_label_append(out, out_size, &n, "\n");
    }
    tg_label_append(out, out_size, &n, page->url);
    return 1;
}

static void tg_mtproto_append_web_page(tg_mtproto_tl_reader *reader,
                                       tg_mtproto_message_text *out,
                                       tg_mtproto_web_page *page_out)
{
    tg_mtproto_web_page page;
    char suffix[TG_MTPROTO_WEBPAGE_SUFFIX_MAX];
    unsigned long n;

    if (tg_mtproto_read_web_page(reader, &page) != TG_MTPROTO_TL_OK) {
        return;
    }
    if (page_out != 0) {
        *page_out = page;
    }
    out->pending_webpage_hi = page.pending ? page.id_hi : 0UL;
    out->pending_webpage_lo = page.pending ? page.id_lo : 0UL;
    out->photo = page.photo;
    n = (unsigned long)strlen(out->text);
    /* The picture opens the link only when the text has the address to
       open. */
    out->photo_is_link =
        tg_mtproto_web_page_suffix(&page, out->text, sizeof(out->text) - n,
                                   suffix, sizeof(suffix)) &&
        page.photo.has_photo && page.opens_link;
    if (suffix[0] != '\0') {
        if (n != 0UL) {
            tg_label_append(out->text, sizeof(out->text), &n, "\n");
        }
        tg_label_append(out->text, sizeof(out->text), &n, suffix);
    }
    out->has_text = out->text[0] != '\0';
}

/* Keep a real caption first (entity offsets refer to it), then place the file
   affordance on its own line. A truncated suffix is still preferable to losing
   either the caption or the fact that the attachment is downloadable. */
static void tg_mtproto_append_document_label(
    const tg_mtproto_document_meta *doc, char *text, unsigned long text_size)
{
    char label[TG_MTPROTO_DOC_NAME_MAX + 40U];
    unsigned long n;
    unsigned long i;
    unsigned long label_len;

    if (text == 0 || text_size == 0UL) {
        return;
    }
    tg_mtproto_format_document_label(doc, label, sizeof(label));
    n = (unsigned long)strlen(text);
    label_len = (unsigned long)strlen(label);
    if (n != 0UL && n + 1UL + label_len + 1UL > text_size) {
        n = text_size > label_len + 2UL
                ? text_size - label_len - 2UL : 0UL;
        /* The caption is UTF-8 at this point. Never leave a partial sequence
           before the newline when the fixed message buffer needs trimming. */
        while (n > 0UL &&
               (((unsigned char)text[n] & 0xc0U) == 0x80U)) {
            --n;
        }
        text[n] = '\0';
    }
    if (n != 0UL && n + 1UL < text_size) {
        text[n++] = '\n';
    }
    i = 0UL;
    while (label[i] != '\0' && n + 1UL < text_size) {
        text[n++] = label[i++];
    }
    text[n] = '\0';
}

/* The album a message belongs to: grouped_id:flags.17?long, which stands
   after the media, behind reply_markup:flags.6?ReplyMarkup
   entities:flags.7?Vector<MessageEntity> views:flags.10?int
   forwards:flags.10?int replies:flags.23?MessageReplies
   edit_date:flags.15?int post_author:flags.16?string. `reader` stands
   right after a media that was read to its last byte. The fields before
   the id are read on a copy, exactly; one that does not read, or a
   keyboard the caller has not read past, leaves the message without an
   album. Layer 214. */
static void tg_read_album_id(const tg_mtproto_tl_reader *reader,
                             unsigned long flags, unsigned long *id_hi,
                             unsigned long *id_lo)
{
    tg_msg_entity ents[TG_MSG_ENTITY_MAX];
    tg_mtproto_tl_reader trial;
    unsigned long scratch;
    unsigned long hi;
    unsigned long lo;
    int ent_count = 0;

    *id_hi = 0UL;
    *id_lo = 0UL;
    if ((flags & (1UL << 17)) == 0UL || (flags & 64UL) != 0UL) {
        return;
    }
    trial = *reader;
    if ((flags & 128UL) != 0UL &&
        tg_read_message_entity_vector(&trial, ents, TG_MSG_ENTITY_MAX,
                                      &ent_count) != TG_MTPROTO_TL_OK) {
        return;
    }
    if ((flags & (1UL << 10)) != 0UL &&
        (tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK ||
         tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK)) {
        return;
    }
    if ((flags & (1UL << 23)) != 0UL) {
        /* messageReplies#83d60fc2 flags:# comments:flags.0?true
           replies:int replies_pts:int
           recent_repliers:flags.1?Vector<Peer> channel_id:flags.0?long
           max_id:flags.2?int read_max_id:flags.3?int */
        unsigned long rflags;
        unsigned long count;
        unsigned long i;

        if (tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK ||
            scratch != 0x83d60fc2UL ||
            tg_mtproto_tl_read_u32(&trial, &rflags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK) {
            return;
        }
        if ((rflags & 2UL) != 0UL) {
            tg_mtproto_dialog_peer peer;

            if (tg_read_vector_count(&trial, &count) != TG_MTPROTO_TL_OK ||
                count > 16UL) {
                return;
            }
            for (i = 0UL; i < count; ++i) {
                if (tg_read_peer_ref(&trial, &peer) != TG_MTPROTO_TL_OK) {
                    return;
                }
            }
        }
        if ((rflags & 1UL) != 0UL &&
            tg_mtproto_tl_read_u64(&trial, &hi, &lo) != TG_MTPROTO_TL_OK) {
            return;
        }
        if ((rflags & 4UL) != 0UL &&
            tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK) {
            return;
        }
        if ((rflags & 8UL) != 0UL &&
            tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK) {
            return;
        }
    }
    if ((flags & (1UL << 15)) != 0UL &&
        tg_mtproto_tl_read_u32(&trial, &scratch) != TG_MTPROTO_TL_OK) {
        return;
    }
    if ((flags & (1UL << 16)) != 0UL &&
        tg_skip_string(&trial) != TG_MTPROTO_TL_OK) {
        return;
    }
    if (tg_mtproto_tl_read_u64(&trial, &hi, &lo) != TG_MTPROTO_TL_OK) {
        return;
    }
    *id_hi = hi;
    *id_lo = lo;
}

/* The styles of a message whose media or keyboard stands before them on
   the wire. That tail is not read whole, so the reader never arrives at
   the entities: a caption lost its bold, a post with a link preview its
   links with a text of their own. They are looked for further on instead:
   a vector whose every element reads as a MessageEntity and lies inside
   the caption, before the next message starts. The caption is the first
   `caption_bytes` of `text`; what the media added after it (a label, the
   preview's lines) is set aside while the caption takes its marks. A
   caption that was trimmed to make room, or no such vector, leaves the
   text as it is. */
static void tg_read_late_entities(const tg_mtproto_tl_reader *reader,
                                  char *text, unsigned long size,
                                  unsigned long caption_bytes, int text_cut,
                                  unsigned long kept_units)
{
    tg_msg_entity ents[TG_MSG_ENTITY_MAX];
    tg_mtproto_tl_reader trial;
    unsigned long n;
    unsigned long units = 0UL;
    unsigned long pos;
    unsigned long end;
    unsigned long tail;
    unsigned long dst;
    unsigned long i;
    int count = 0;
    int found = 0;
    int e;

    if (reader == 0 || text == 0 || caption_bytes == 0UL) {
        return;
    }
    n = (unsigned long)strlen(text);
    if (n < caption_bytes || n + 1UL >= size ||
        (text[caption_bytes] != '\0' && text[caption_bytes] != '\n')) {
        return;
    }
    for (i = 0UL; i < caption_bytes;) {
        unsigned long u;

        i += tg_utf8_step((const unsigned char *)text + i, &u);
        units += u;
    }
    end = reader->length;
    if (end - reader->offset > 65536UL) {
        end = reader->offset + 65536UL;
    }
    for (pos = (reader->offset + 3UL) & ~3UL; pos + 12UL <= end;
         pos += 4UL) {
        unsigned long c = tg_read_u32_le(reader->buffer + pos);
        unsigned long listed;
        int inside = 1;

        if (c == TG_MESSAGE_CONSTRUCTOR ||
            c == TG_MESSAGE_SERVICE_CONSTRUCTOR) {
            break; /* the next message: this one's styles are not there */
        }
        if (c != TG_VECTOR_CONSTRUCTOR) {
            continue;
        }
        listed = tg_read_u32_le(reader->buffer + pos + 4UL);
        if (listed == 0UL || listed > 100UL) {
            continue;
        }
        trial = *reader;
        trial.offset = pos;
        if (tg_read_message_entity_vector(&trial, ents, TG_MSG_ENTITY_MAX,
                                          &count) != TG_MTPROTO_TL_OK) {
            continue;
        }
        for (e = 0; e < count && !text_cut; ++e) {
            if (ents[e].off > units || ents[e].len > units - ents[e].off) {
                inside = 0;
            }
        }
        if (inside) {
            found = 1;
            break;
        }
    }
    if (!found || count <= 0) {
        return;
    }
    /* what follows the caption waits at the buffer's end */
    tail = n - caption_bytes;
    dst = size - 1UL - tail;
    if (dst <= caption_bytes + 1UL) {
        return;
    }
    memmove(text + dst, text + caption_bytes, (size_t)(tail + 1UL));
    text[caption_bytes] = '\0';
    if (text_cut) {
        tg_clamp_entities(ents, count, kept_units);
    }
    tg_msg_also_shown = text + dst;
    tg_apply_entity_markers(text, dst, ents, count);
    tg_msg_also_shown = 0;
    n = (unsigned long)strlen(text);
    memmove(text + n, text + dst, (size_t)(tail + 1UL));
}

static tg_mtproto_tl_status tg_read_common_message_text(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_message_text *out,
    tg_mtproto_dialog_peer *out_dest,
    tg_mtproto_web_page *page_out)
{
    unsigned long constructor;
    unsigned long flags;
    unsigned long flags2;
    unsigned long scratch_hi;
    unsigned long scratch_lo;
    tg_mtproto_dialog_peer peer;
    int text_cut = 0;            /* the body was longer than out->text */
    unsigned long kept_units = 0UL; /* its UTF-16 length before the mark */

    if (out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (out_dest != 0) {
        memset(out_dest, 0, sizeof(*out_dest));
    }
    if (tg_mtproto_tl_read_u32(reader, &constructor) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_MESSAGE_EMPTY_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch_lo) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 1UL) != 0UL &&
            tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        return TG_MTPROTO_TL_OK;
    }
    if (constructor == TG_MESSAGE_SERVICE_CONSTRUCTOR) {
        int complete;

        /* A service message used to stop the walk here, and a chat whose
           page held only one (a group just created, "joined Telegram")
           opened empty. */
        return tg_read_service_message(reader, out, out_dest, &complete);
    }
    if (constructor != TG_MESSAGE_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_mtproto_tl_read_u32(reader, &flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &flags2) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(reader, &out->id) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->flags = flags;
    out->is_out = (flags & 2UL) != 0UL;
    out->edited = ((flags & (1UL << 15)) != 0UL &&
                   (flags & (1UL << 21)) == 0UL) ? 1U : 0U;
    if ((flags & (1UL << 8)) != 0UL) {
        if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        out->from_constructor = peer.peer_constructor;
        out->from_id_hi = peer.id_hi;
        out->from_id_lo = peer.id_lo;
    }
    if ((flags & (1UL << 29)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (out_dest != 0) {
        /* The message's peer_id: the chat this message belongs to. */
        *out_dest = peer;
    }
    if ((flags & (1UL << 28)) != 0UL && /* saved_peer_id (Saved Messages);
           was mis-gated on flags2.2 and desynced the whole self-chat walk */
        tg_read_peer_ref(reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 4UL) != 0UL &&
        tg_read_message_fwd_header(reader, out) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & (1UL << 11)) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags2 & 1UL) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if ((flags & 8UL) != 0UL) {
        if (tg_read_message_reply_header(reader, &out->reply_to_msg_id,
                                         out->reply_quote,
                                         sizeof(out->reply_quote),
                                         &out->topic_id) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        /* a header that only names the forum topic is no reply */
        out->has_reply =
            !(out->topic_id != 0UL && out->reply_to_msg_id == 0UL);
    }
    if (tg_mtproto_tl_read_u32(reader, &out->date) != TG_MTPROTO_TL_OK ||
        tg_read_string_copy_cut(reader, out->text, sizeof(out->text),
                                &text_cut) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_msg_sanitize_markers(out->text);
    if (text_cut) {
        kept_units = tg_mark_cut_text(out->text, sizeof(out->text));
    }
    out->has_text = out->text[0] != '\0';
    /*
     * Bot replies often carry reply markup or other post-text fields. Keep the
     * message text even when this small reader cannot skip the remaining tail.
     */
    if ((flags & 64UL) != 0UL || (flags & 512UL) != 0UL ||
        (flags2 & 8UL) != 0UL || (flags2 & 128UL) != 0UL) {
        /* media (flag.9) is the first tail field after the text in the TL. For a
           media-only message (no caption) read JUST its constructor for a
           "[Photo]"/"[File]"/... placeholder, then bail on the rest of the tail
           (we do not walk the full MessageMedia). Reading one u32 here cannot
           corrupt the parse -- we return immediately after, exactly as before. */
        /* the caption as it came, when styles belong to it */
        unsigned long caption_bytes =
            (flags & 128UL) != 0UL && out->has_text
                ? (unsigned long)strlen(out->text) : 0UL;
        /* a photo or a file read to its last byte: the album's id can be
           read behind it */
        int media_whole = 0;

        if ((flags & 512UL) != 0UL) {
            unsigned long media_ctor;

            if (tg_mtproto_tl_read_u32(reader, &media_ctor) == TG_MTPROTO_TL_OK) {
                /* messageMediaDocument#52d8ccd9: flags:# document:flags.0?Document.
                   Capture the Document (name/size + the download meta) BEST-
                   EFFORT; the reader is abandoned right after either way, so a
                   parse hiccup just falls back to the plain placeholder. */
                if (media_ctor == 0x52d8ccd9UL) {
                    unsigned long mflags;
                    int had_caption = out->has_text;

                    if (tg_mtproto_tl_read_u32(reader, &mflags) ==
                            TG_MTPROTO_TL_OK &&
                        (mflags & 1UL) != 0UL &&
                        tg_mtproto_read_document(reader, &out->document,
                                                 &out->photo) ==
                            TG_MTPROTO_TL_OK &&
                        out->document.has_document) {
                        tg_mtproto_append_document_label(&out->document,
                                                         out->text,
                                                         sizeof(out->text));
                        out->has_text = out->text[0] != '\0';
                        /* A sticker IS its picture: once the still is drawn
                           the emoji label has nothing left to add, so it
                           steps aside the way the "[Photo]" fallback does.
                           A clip keeps its label beside the frame, because
                           the length and the size are not in the frame. */
                        out->photo_only =
                            !had_caption && out->photo.has_photo &&
                            out->document.kind ==
                                (unsigned char)TG_MTPROTO_DOC_KIND_STICKER;
                        /* alt_documents:flags.5 and video_cover:flags.9
                           are not walked; video_timestamp:flags.10?int
                           and ttl_seconds:flags.2?int are */
                        if ((mflags & (32UL | 512UL)) == 0UL) {
                            unsigned long skipped;

                            media_whole =
                                ((mflags & 1024UL) == 0UL ||
                                 tg_mtproto_tl_read_u32(reader, &skipped) ==
                                     TG_MTPROTO_TL_OK) &&
                                ((mflags & 4UL) == 0UL ||
                                 tg_mtproto_tl_read_u32(reader, &skipped) ==
                                     TG_MTPROTO_TL_OK);
                        }
                    }
                } else if (media_ctor == 0x695150d7UL) {
                    unsigned long mflags;

                    out->photo_only = !out->has_text;
                    if (tg_mtproto_tl_read_u32(reader, &mflags) ==
                            TG_MTPROTO_TL_OK &&
                        ((mflags & 1UL) == 0UL ||
                         tg_mtproto_read_photo(reader, &out->photo) ==
                             TG_MTPROTO_TL_OK)) {
                        unsigned long ttl; /* ttl_seconds:flags.2?int */

                        media_whole =
                            (mflags & 4UL) == 0UL ||
                            tg_mtproto_tl_read_u32(reader, &ttl) ==
                                TG_MTPROTO_TL_OK;
                    }
                } else if (media_ctor == 0x56e0d474UL) {
                    /* messageMediaGeo: geoPoint#b2a2f663 flags long lat
                       access_hash [accuracy_radius], or geoPointEmpty.
                       "[Location 45.46420, 9.19000]" in place of the bare
                       label; anything else leaves the reader where it was. */
                    unsigned long at = reader->offset;
                    unsigned long gctor;
                    unsigned long gflags;
                    unsigned long lon_hi;
                    unsigned long lon_lo;
                    unsigned long lat_hi;
                    unsigned long lat_lo;
                    unsigned long ah_hi;
                    unsigned long ah_lo;
                    unsigned long radius;

                    if (tg_mtproto_tl_read_u32(reader, &gctor) ==
                            TG_MTPROTO_TL_OK &&
                        gctor == 0xb2a2f663UL &&
                        tg_mtproto_tl_read_u32(reader, &gflags) ==
                            TG_MTPROTO_TL_OK &&
                        (gflags & ~1UL) == 0UL &&
                        tg_mtproto_tl_read_u64(reader, &lon_hi, &lon_lo) ==
                            TG_MTPROTO_TL_OK &&
                        tg_mtproto_tl_read_u64(reader, &lat_hi, &lat_lo) ==
                            TG_MTPROTO_TL_OK &&
                        tg_mtproto_tl_read_u64(reader, &ah_hi, &ah_lo) ==
                            TG_MTPROTO_TL_OK &&
                        ((gflags & 1UL) == 0UL ||
                         tg_mtproto_tl_read_u32(reader, &radius) ==
                             TG_MTPROTO_TL_OK)) {
                        char where[40];

                        tg_mtproto_format_coordinates(
                            tg_mtproto_double_to_micro(lat_hi, lat_lo),
                            tg_mtproto_double_to_micro(lon_hi, lon_lo),
                            where);
                        if (!out->has_text) {
                            tg_locale_format(out->text, sizeof(out->text),
                                             TG_STR_U8(MSG_S_LBL_LOCATION_AT),
                                             where);
                            out->has_text = out->text[0] != '\0';
                        }
                        media_whole = 1;
                    } else {
                        reader->offset = at;
                    }
                } else if (media_ctor == 0xddf10c3bUL) {
                    /* messageMediaWebPage: flags then a non-optional WebPage.
                       A pasted link used to show as the bare URL, because the
                       preview the server built for it was skipped whole. */
                    unsigned long mflags;

                    if (tg_mtproto_tl_read_u32(reader, &mflags) ==
                            TG_MTPROTO_TL_OK) {
                        tg_mtproto_append_web_page(reader, out, page_out);
                    }
                } else if (media_ctor == TG_MESSAGE_MEDIA_POLL_CONSTRUCTOR) {
                    /* messageMediaPoll: poll:Poll results:PollResults. It
                       used to show as "[Media]": the poll is written out as
                       the message's text (a poll has no caption) and kept,
                       so that it can be voted. */
                    if (tg_read_poll(reader, &tg_poll_scratch) ==
                            TG_MTPROTO_TL_OK) {
                        const tg_mtproto_poll *kept;

                        (void)tg_read_poll_results(reader, &tg_poll_scratch);
                        kept = tg_poll_store(&tg_poll_scratch);
                        if (kept != 0) {
                            out->poll_id_hi = kept->id_hi;
                            out->poll_id_lo = kept->id_lo;
                            tg_mtproto_poll_text(kept, out->text,
                                                 sizeof(out->text));
                            out->has_text = out->text[0] != '\0';
                        }
                    }
                }
                if (!out->has_text) { /* non-document media, or no caption */
                    const char *label = tg_mtproto_media_label(media_ctor);
                    unsigned long li = 0UL;

                    while (label[li] != '\0' && li + 1UL < sizeof(out->text)) {
                        out->text[li] = label[li];
                        ++li;
                    }
                    out->text[li] = '\0';
                    out->has_text = 1;
                }
            }
        }
        tg_msg_sanitize_markers(out->text);
        if (out->poll_id_hi == 0UL && out->poll_id_lo == 0UL) {
            tg_read_late_entities(reader, out->text, sizeof(out->text),
                                  caption_bytes, text_cut, kept_units);
        }
        if ((flags & 64UL) != 0UL &&
            ((flags & 512UL) == 0UL || media_whole)) {
            /* A keyboard right behind the text, or behind a media read to
               its last byte: its labels go under the text, a row a line,
               and what stands behind it (the album, the views) can be
               read after all. A keyboard that does not read leaves the
               message as it was without this. */
            tg_mtproto_tl_reader behind = *reader;

            if (tg_read_reply_markup(&behind, &tg_keyboard_scratch) ==
                TG_MTPROTO_TL_OK) {
                if (tg_keyboard_scratch.count > 0) {
                    tg_append_keyboard_lines(&tg_keyboard_scratch,
                                             out->text, sizeof(out->text));
                    out->has_text = out->text[0] != '\0';
                    out->photo_only = 0; /* the picture does not say them */
                    out->button_count =
                        (unsigned char)tg_keyboard_scratch.count;
                    if (tg_keyboard_wanted != 0UL &&
                        out->id == tg_keyboard_wanted) {
                        tg_keyboard_kept = tg_keyboard_scratch;
                        tg_keyboard_kept.message_id = out->id;
                    }
                }
                if (media_whole) {
                    tg_read_album_id(&behind, flags & ~64UL,
                                     &out->grouped_id_hi,
                                     &out->grouped_id_lo);
                }
#if !defined(TG_NO_GUI)
                tg_read_views_after_media(&behind, flags & ~64UL, out);
#endif
                return TG_MTPROTO_TL_OK;
            }
        }
        if (media_whole) {
            tg_read_album_id(reader, flags, &out->grouped_id_hi,
                             &out->grouped_id_lo);
#if !defined(TG_NO_GUI)
            tg_read_views_after_media(reader, flags, out);
#endif
        }
        return TG_MTPROTO_TL_OK;
    }

    if ((flags & 128UL) != 0UL) {
        tg_msg_entity ents[TG_MSG_ENTITY_MAX];
        int ent_count = 0;

        if (tg_read_message_entity_vector(reader, ents, TG_MSG_ENTITY_MAX,
                                          &ent_count) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
        if (ent_count > 0 && out->has_text) {
            if (text_cut) {
                tg_clamp_entities(ents, ent_count, kept_units);
            }
            tg_apply_entity_markers(out->text, sizeof(out->text), ents,
                                    ent_count);
            out->has_text = out->text[0] != '\0';
        }
    }
    if ((flags & (1UL << 10)) != 0UL) {
        unsigned long views;

        if (tg_mtproto_tl_read_u32(reader, &views) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(reader, &scratch_lo) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
        if (views <= 0x7fffffffUL) {
            out->views = views;
            out->has_views = 1U;
        }
    }
    if ((flags & (1UL << 23)) != 0UL) {
        unsigned long replies = 0UL;
        int comments = 0;

        if (tg_read_message_replies(reader, &comments, &replies) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
        if (comments && replies <= 0x7fffffffUL) {
            /* a channel's post that takes comments */
            out->has_comments = 1U;
            out->comments = replies;
        }
    }
    if ((flags & (1UL << 15)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags & (1UL << 16)) != 0UL &&
        tg_skip_string(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags & (1UL << 17)) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags & (1UL << 20)) != 0UL &&
        tg_mtproto_read_message_reactions(reader, &out->reactions) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    out->reactions_known = 1;
    if ((flags & (1UL << 22)) != 0UL &&
        tg_skip_restriction_reason_vector(reader) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags & (1UL << 25)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags & (1UL << 30)) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags2 & 32UL) != 0UL &&
        tg_mtproto_tl_read_u32(reader, &scratch_lo) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    if ((flags2 & 64UL) != 0UL &&
        tg_mtproto_tl_read_u64(reader, &scratch_hi, &scratch_lo) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    return TG_MTPROTO_TL_OK;
}

static int tg_message_text_resync(tg_mtproto_tl_reader *reader,
                                  unsigned long start_offset,
                                  unsigned long max_id)
{
    unsigned long pos;
    unsigned long constructor;

    if (reader == 0 || start_offset >= reader->length) {
        return 0;
    }
    pos = (start_offset + 3UL) & ~3UL;
    while (pos + 4UL <= reader->length) {
        constructor = tg_read_u32_le(reader->buffer + pos);
        /* A service message is a landing point too: skipping to the next
           ordinary one dropped every "joined" and "pinned" line between. */
        if (constructor == TG_MESSAGE_CONSTRUCTOR ||
            constructor == TG_MESSAGE_SERVICE_CONSTRUCTOR) {
            /* A bare 4-byte constructor match is not enough: the same bytes occur
               by chance inside a skipped photo/document/keyboard payload, and the
               id-only check still let garbage through (Amici showed "60/60 r=17/17"
               but rendered blank rows). Trial-PARSE the candidate on a throwaway
               reader: only a real Message parses to a valid, strictly-descending id
               (0 < id < the last one read) -- the parse walks flags/from_id/peer_id
               and bails out on garbage. With no bound yet (max_id 0) accept the
               first structural match. */
            if (max_id == 0UL) {
                reader->offset = pos;
                return 1;
            }
            {
                tg_mtproto_tl_reader trial;
                tg_mtproto_message_text probe;

                trial = *reader;
                trial.offset = pos;
                if (tg_read_common_message_text(&trial, &probe, 0, 0) ==
                        TG_MTPROTO_TL_OK &&
                    probe.id != 0UL && probe.id < max_id) {
                    reader->offset = pos;
                    return 1;
                }
            }
        }
        pos += 4UL;
    }
    return 0;
}

void tg_mtproto_parse_message_peers(const unsigned char *body,
                                    unsigned long body_length,
                                    tg_mtproto_peer_cache *out)
{
    if (out == 0) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (body == 0) {
        return;
    }
    /* No dialog peers are pre-seeded here, so allow the scanners to add a new
       entry for every user/chat referenced in the response. Otherwise the
       enrich-only path would leave the cache empty and group messages would
       fall back to the chat title instead of the actual sender name. */
    out->collect_all = 1;
    (void)tg_peer_cache_scan_chats(body, body_length, out);
    (void)tg_peer_cache_scan_users(body, body_length, out);
}

tg_mtproto_tl_status tg_mtproto_parse_dialog_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_notify_settings notify;
    tg_mtproto_user_summary user;
    tg_mtproto_peer_cache_entry *entry;
    unsigned long count;
    unsigned long i;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (constructor == TG_MESSAGES_DIALOGS_NOT_MODIFIED_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    /* messages.peerDialogs#3371c354 (the answer of getPinnedDialogs) is laid
       out as messages.dialogs#15ba6c40, dialogs messages chats users, with
       the updates state after them, which nothing here reads (checked on
       core.telegram.org, 2026-11-15). */
    if (constructor == TG_MESSAGES_DIALOGS_SLICE_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(&reader, &out->total_dialog_count) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor != TG_MESSAGES_DIALOGS_CONSTRUCTOR &&
               constructor != TG_MESSAGES_PEER_DIALOGS_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor != TG_MESSAGES_DIALOGS_SLICE_CONSTRUCTOR) {
        out->total_dialog_count = count;
    }
    for (i = 0UL; i < count; ++i) {
        unsigned long dialog_start;
        int ok;

        memset(&peer, 0, sizeof(peer));
        dialog_start = reader.offset;
        ok = (tg_read_dialog_peer(&reader, &peer, &notify) == TG_MTPROTO_TL_OK);
        tg_peer_notify_store(&peer, &notify);
        if (peer.peer_constructor != 0UL) {
            entry = tg_peer_cache_add(out, peer.peer_constructor, peer.id_hi,
                                      peer.id_lo);
            if (entry != 0) {
                entry->top_message = peer.top_message;
                entry->unread_count = peer.unread_count;
                entry->folder_id = peer.folder_id;
                entry->from_dialog = 1;
            }
        }
        if (!ok) {
            /* An unparseable dialog tail (e.g. a draftMessage with media)
               still leaves the leading peer fields valid above. Resync to the
               next Dialog constructor if more dialogs follow. */
            if (i + 1UL < count &&
                tg_dialog_resync(&reader, dialog_start + 4UL)) {
                continue;
            }
            break;
        }
    }
    out->user_count = tg_peer_cache_scan_users(body, body_length, out);
    (void)tg_peer_cache_scan_chats(body, body_length, out);
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    for (i = 0UL; i < count; ++i) {
        if (tg_skip_common_message(&reader) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
    }
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    out->chat_count = count;
    for (i = 0UL; i < count; ++i) {
        if (tg_read_peer_cache_chat(&reader, out) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
    }
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_OK;
    }
    out->user_count = count;
    for (i = 0UL; i < count; ++i) {
        if (tg_read_user_summary_from_reader(&reader, &user) !=
            TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
        entry = tg_peer_cache_add(out, TG_PEER_USER_CONSTRUCTOR, user.id_hi,
                                  user.id_lo);
        if (entry != 0) {
            (void)tg_peer_cache_apply_user(out, &user);
        }
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_resolved_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_cache_entry *entry;
    unsigned long i;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (constructor != TG_CONTACTS_RESOLVED_PEER_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    memset(&peer, 0, sizeof(peer));
    if (tg_read_peer_ref(&reader, &peer) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    entry = tg_peer_cache_add(out, peer.peer_constructor, peer.id_hi,
                              peer.id_lo);
    if (entry == 0) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    entry->from_dialog = 1;
    entry->top_message = 0UL;
    entry->unread_count = 0UL;

    (void)tg_peer_cache_scan_chats(body, body_length, out);
    (void)tg_peer_cache_scan_users(body, body_length, out);

    out->user_count = 0UL;
    out->chat_count = 0UL;
    for (i = 0UL; i < out->count; ++i) {
        if (out->entries[i].peer_constructor ==
            TG_PEER_USER_CONSTRUCTOR) {
            ++out->user_count;
        } else if (out->entries[i].peer_constructor ==
                       TG_PEER_CHAT_CONSTRUCTOR ||
                   out->entries[i].peer_constructor ==
                       TG_PEER_CHANNEL_CONSTRUCTOR) {
            ++out->chat_count;
        }
    }
    out->total_dialog_count = out->count;
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_build_users_get_full_user_self(
    tg_mtproto_tl_writer *writer)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0xb60f5918UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer,
                                         TG_INPUT_USER_SELF_CONSTRUCTOR);
    }
    return status;
}

/* A users.userFull#3b6d152e body (its constructor read): the user of
   userFull#c577b5ad's id among the answer's users, or 0. `after` is left
   just past that id, where userFull's about may follow, and `full_flags`
   holds userFull's flags. */
static const tg_mtproto_user_summary *tg_user_full_user(
    const unsigned char *body, unsigned long body_length,
    tg_mtproto_tl_reader *after, unsigned long *full_flags)
{
    static tg_mtproto_user_summary user;
    unsigned long inner;
    unsigned long flags2;
    unsigned long hi;
    unsigned long lo;
    unsigned long at;

    if (body == 0) {
        return 0;
    }
    /* userFull: flags, flags2, id, then about when flags.1 */
    tg_mtproto_tl_reader_init(after, body, body_length);
    if (tg_mtproto_tl_read_u32(after, &inner) != TG_MTPROTO_TL_OK ||
        inner != 0xc577b5adUL ||
        tg_mtproto_tl_read_u32(after, full_flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(after, &flags2) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u64(after, &hi, &lo) != TG_MTPROTO_TL_OK) {
        return 0;
    }
    for (at = after->offset; at + 20UL <= body_length; at += 4UL) {
        tg_mtproto_tl_reader user_reader;

        if (tg_read_u32_le(body + at) != TG_USER_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&user_reader, body + at, body_length - at);
        if (tg_read_user_leading_from_reader(&user_reader, &user) ==
                TG_MTPROTO_TL_OK &&
            user.id_hi == hi && user.id_lo == lo) {
            return &user;
        }
    }
    return 0;
}

int tg_mtproto_parse_own_profile(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long body_length, char *first,
                                 unsigned long first_size, char *last,
                                 unsigned long last_size, char *about,
                                 unsigned long about_size)
{
    tg_mtproto_tl_reader reader;
    const tg_mtproto_user_summary *user;
    unsigned long flags = 0UL;

    if (first == 0 || first_size == 0UL || last == 0 || last_size == 0UL ||
        about == 0 || about_size == 0UL) {
        return 0;
    }
    first[0] = last[0] = about[0] = '\0';
    if (constructor != 0x3b6d152eUL) {
        return 0;
    }
    user = tg_user_full_user(body, body_length, &reader, &flags);
    if (user == 0) {
        return 0;
    }
    if ((flags & 2UL) != 0UL &&
        tg_read_string_copy(&reader, about, about_size) != TG_MTPROTO_TL_OK) {
        about[0] = '\0';
        return 0;
    }
    tg_peer_cache_copy_text(first, first_size, user->first_name);
    tg_peer_cache_copy_text(last, last_size, user->last_name);
    return 1;
}

#if !defined(TG_NO_GUI)
int tg_mtproto_parse_user_full_person(unsigned long constructor,
                                      const unsigned char *body,
                                      unsigned long body_length, char *first,
                                      unsigned long first_size, char *last,
                                      unsigned long last_size)
{
    tg_mtproto_tl_reader reader;
    const tg_mtproto_user_summary *user;
    unsigned long flags = 0UL;

    if (first == 0 || first_size == 0UL || last == 0 || last_size == 0UL) {
        return -1;
    }
    first[0] = last[0] = '\0';
    user = constructor == 0x3b6d152eUL
               ? tg_user_full_user(body, body_length, &reader, &flags)
               : 0;
    if (user == 0) {
        return -1;
    }
    tg_peer_cache_copy_text(first, first_size, user->first_name);
    tg_peer_cache_copy_text(last, last_size, user->last_name);
    return (user->flags & (1UL << 11)) != 0UL ? 1 : 0; /* contact */
}
#endif

tg_mtproto_tl_status tg_mtproto_build_account_update_profile(
    tg_mtproto_tl_writer *writer, const char *first, const char *last,
    const char *about)
{
    tg_mtproto_tl_status status;
    unsigned long flags = (first != 0 ? 1UL : 0UL) |
                          (last != 0 ? 2UL : 0UL) |
                          (about != 0 ? 4UL : 0UL);

    if (writer == 0 || flags == 0UL || (first != 0 && first[0] == '\0')) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT; /* a first name is needed */
    }
    status = tg_mtproto_tl_write_u32(writer, 0x78515775UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, flags);
    }
    if (status == TG_MTPROTO_TL_OK && first != 0) {
        status = tg_write_string(writer, first);
    }
    if (status == TG_MTPROTO_TL_OK && last != 0) {
        status = tg_write_string(writer, last);
    }
    if (status == TG_MTPROTO_TL_OK && about != 0) {
        status = tg_write_string(writer, about);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_contacts_add_contact(
    tg_mtproto_tl_writer *writer, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long access_hash_hi,
    unsigned long access_hash_lo, const char *first, const char *last,
    int share_phone)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || (user_id_hi == 0UL && user_id_lo == 0UL) ||
        first == 0 || first[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT; /* a first name is needed */
    }
    status = tg_mtproto_tl_write_u32(writer, 0xe8f463d0UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, share_phone ? 1UL : 0UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_USER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, user_id_hi, user_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi,
                                         access_hash_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, first);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, last != 0 ? last : "");
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, ""); /* a person, not a number */
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_contacts_delete_contacts(
    tg_mtproto_tl_writer *writer, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long access_hash_hi,
    unsigned long access_hash_lo)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || (user_id_hi == 0UL && user_id_lo == 0UL)) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x096a0e00UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 1UL);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_INPUT_USER_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, user_id_hi, user_id_lo);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, access_hash_hi,
                                         access_hash_lo);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_contacts_get_contacts(
    tg_mtproto_tl_writer *writer)
{
    tg_mtproto_tl_status status;

    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x5dd69e12UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u64(writer, 0UL, 0UL); /* hash */
    }
    return status;
}

/* Two names in the order of a list, ASCII letters folded. */
static int tg_contacts_before(const tg_mtproto_peer_cache_entry *a,
                              const tg_mtproto_peer_cache_entry *b)
{
    const char *x = a->title[0] != '\0' ? a->title : a->username;
    const char *y = b->title[0] != '\0' ? b->title : b->username;

    for (;; ++x, ++y) {
        int p = (unsigned char)*x;
        int q = (unsigned char)*y;

        if (p >= 'A' && p <= 'Z') {
            p += 32;
        }
        if (q >= 'A' && q <= 'Z') {
            q += 32;
        }
        if (p != q || p == 0) {
            return p < q;
        }
    }
}

tg_mtproto_tl_status tg_mtproto_parse_contacts_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long count;
    unsigned long i;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (constructor == 0xb74ba9d2UL) {
        return TG_MTPROTO_TL_OK; /* contacts.contactsNotModified */
    }
    if (constructor != 0xeae87e42UL) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        unsigned long ctor;
        unsigned long hi;
        unsigned long lo;
        unsigned long mutual;

        /* contact#145ade0b user_id:long mutual:Bool */
        if (tg_mtproto_tl_read_u32(&reader, &ctor) != TG_MTPROTO_TL_OK ||
            ctor != 0x145ade0bUL ||
            tg_mtproto_tl_read_u64(&reader, &hi, &lo) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &mutual) != TG_MTPROTO_TL_OK ||
            (mutual != 0x997275b5UL && mutual != 0xbc799737UL)) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    }
    /* saved_count:int, then the users: the contacts themselves. A cache
       holds fewer than a big address book, so it keeps the first ones by
       name (an address book is read from A on); the whole count stays in
       total_dialog_count and `truncated` says some were left out. */
    if (tg_mtproto_tl_read_u32(&reader, &i) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = reader.offset; i + 20UL <= body_length; i += 4UL) {
        static tg_mtproto_peer_cache_entry cand;
        tg_mtproto_tl_reader user_reader;
        tg_mtproto_user_summary user;
        unsigned long at;

        if (tg_read_u32_le(body + i) != TG_USER_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&user_reader, body + i, body_length - i);
        if (tg_read_user_leading_from_reader(&user_reader, &user) !=
                TG_MTPROTO_TL_OK ||
            user.is_self || !user.has_access_hash ||
            tg_peer_cache_find(out, TG_PEER_USER_CONSTRUCTOR, user.id_hi,
                               user.id_lo) != 0) {
            continue;
        }
        memset(&cand, 0, sizeof(cand));
        cand.peer_constructor = TG_PEER_USER_CONSTRUCTOR;
        cand.id_hi = user.id_hi;
        cand.id_lo = user.id_lo;
        cand.from_dialog = 1;
        cand.has_access_hash = 1;
        cand.access_hash_hi = user.access_hash_hi;
        cand.access_hash_lo = user.access_hash_lo;
        cand.is_bot = user.is_bot;
        tg_peer_cache_copy_user_title(&cand, &user);
        tg_peer_cache_copy_text(cand.username, sizeof(cand.username),
                                user.username);
        /* the picture came with the user and was left behind: the address
           book drew initials only, every row */
        cand.photo_id_hi = user.photo_id_hi;
        cand.photo_id_lo = user.photo_id_lo;
        cand.photo_dc_id = user.photo_dc_id;
        if (user.stripped_len > 0UL &&
            user.stripped_len <= TG_MTPROTO_STRIPPED_MAX) {
            memcpy(cand.stripped, user.stripped, user.stripped_len);
            cand.stripped_len = user.stripped_len;
        }
        if (out->count < TG_MTPROTO_PEER_CACHE_MAX) {
            at = out->count++;
        } else if (tg_contacts_before(&cand,
                                      &out->entries[out->count - 1UL])) {
            at = out->count - 1UL; /* the last by name makes room */
            out->truncated = 1;
        } else {
            out->truncated = 1;
            continue;
        }
        while (at > 0UL && tg_contacts_before(&cand, &out->entries[at - 1UL])) {
            out->entries[at] = out->entries[at - 1UL];
            --at;
        }
        out->entries[at] = cand;
    }
    if (count > out->count) {
        out->truncated = 1;
    }
    out->user_count = out->count;
    out->chat_count = 0UL;
    out->total_dialog_count = count;
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_contacts_search_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_cache_entry *entry;
    unsigned long count;
    unsigned long i;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    if (constructor != TG_CONTACTS_FOUND_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);

    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        memset(&peer, 0, sizeof(peer));
        if (tg_read_peer_ref(&reader, &peer) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        entry = tg_peer_cache_add(out, peer.peer_constructor, peer.id_hi,
                                  peer.id_lo);
        if (entry != 0) {
            entry->from_dialog = 1;
        }
    }

    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    for (i = 0UL; i < count; ++i) {
        memset(&peer, 0, sizeof(peer));
        if (tg_read_peer_ref(&reader, &peer) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        entry = tg_peer_cache_add(out, peer.peer_constructor, peer.id_hi,
                                  peer.id_lo);
        if (entry != 0) {
            entry->from_dialog = 1;
        }
    }

    (void)tg_peer_cache_scan_chats(body, body_length, out);
    (void)tg_peer_cache_scan_users(body, body_length, out);

    out->user_count = 0UL;
    out->chat_count = 0UL;
    for (i = 0UL; i < out->count; ++i) {
        if (out->entries[i].peer_constructor == TG_PEER_USER_CONSTRUCTOR) {
            ++out->user_count;
        } else if (out->entries[i].peer_constructor ==
                       TG_PEER_CHAT_CONSTRUCTOR ||
                   out->entries[i].peer_constructor ==
                       TG_PEER_CHANNEL_CONSTRUCTOR) {
            ++out->chat_count;
        }
    }
    out->total_dialog_count = out->count;
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_messages_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_messages_summary *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long scratch;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    out->constructor = constructor;
    tg_mtproto_tl_reader_init(&reader, body, body_length);

    if (constructor == TG_MESSAGES_MESSAGES_NOT_MODIFIED_CONSTRUCTOR) {
        out->is_not_modified = 1;
        return tg_mtproto_tl_read_u32(&reader, &out->count);
    }
    if (constructor == TG_MESSAGES_MESSAGES_SLICE_CONSTRUCTOR) {
        out->is_slice = 1;
        if (tg_mtproto_tl_read_u32(&reader, &out->flags) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &out->count) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((out->flags & 1UL) != 0UL &&
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((out->flags & 4UL) != 0UL &&
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((out->flags & 8UL) != 0UL &&
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor == TG_MESSAGES_CHANNEL_MESSAGES_CONSTRUCTOR) {
        out->is_channel_messages = 1;
        if (tg_mtproto_tl_read_u32(&reader, &out->flags) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &out->count) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((out->flags & 4UL) != 0UL &&
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor != TG_MESSAGES_MESSAGES_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_vector_count(&reader, &out->message_count) !=
            TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (out->message_count != 0UL &&
        (reader.length - reader.offset < 4UL ||
         tg_read_u32_le(reader.buffer + reader.offset) !=
             TG_VECTOR_CONSTRUCTOR)) {
        return TG_MTPROTO_TL_OK;
    }
    if (constructor == TG_MESSAGES_CHANNEL_MESSAGES_CONSTRUCTOR &&
        tg_read_vector_count(&reader, &scratch) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (tg_read_vector_count(&reader, &out->chat_count) != TG_MTPROTO_TL_OK ||
        tg_read_vector_count(&reader, &out->user_count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return TG_MTPROTO_TL_OK;
}

tg_mtproto_tl_status tg_mtproto_parse_message_text_list(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_message_text_list *out)
{
    return tg_mtproto_parse_message_text_list_dests(constructor, body,
                                                    body_length, out, 0);
}

/* The same walk; with dests (TG_MTPROTO_MESSAGE_TEXT_LIST_MAX entries)
   dests[i] is the chat messages[i] belongs to, its peer_id. A page of one
   chat needs none; a search across chats tells its hits apart by it. */
tg_mtproto_tl_status tg_mtproto_parse_message_text_list_dests(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_message_text_list *out,
    tg_mtproto_dialog_peer *dests)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_message_text message;
    tg_mtproto_dialog_peer dest;
    unsigned long flags;
    unsigned long count;
    unsigned long scratch;
    unsigned long i;
    unsigned long message_start;
    unsigned long last_seen_id = 0UL; /* id of the last message read; resync bound */

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    tg_mtproto_tl_reader_init(&reader, body, body_length);

    if (constructor == TG_MESSAGES_MESSAGES_NOT_MODIFIED_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    if (constructor == TG_MESSAGES_MESSAGES_SLICE_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &out->total_message_count) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 1UL) != 0UL) {
            /* next_rate: what a search across chats asks its next page
               with */
            if (tg_mtproto_tl_read_u32(&reader, &out->next_rate) !=
                TG_MTPROTO_TL_OK) {
                return TG_MTPROTO_TL_INVALID_DATA;
            }
            out->has_next_rate = 1;
        }
        if ((flags & 4UL) != 0UL &&
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 8UL) != 0UL &&
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor == TG_MESSAGES_CHANNEL_MESSAGES_CONSTRUCTOR) {
        if (tg_mtproto_tl_read_u32(&reader, &flags) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_read_u32(&reader, &out->total_message_count) !=
                TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
        if ((flags & 4UL) != 0UL &&
            tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_INVALID_DATA;
        }
    } else if (constructor != TG_MESSAGES_MESSAGES_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }

    if (tg_read_vector_count(&reader, &count) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    if (constructor == TG_MESSAGES_MESSAGES_CONSTRUCTOR) {
        out->total_message_count = count;
    }
    out->page_count = count; /* diag: messages actually in the fetched vector */
    i = 0UL;
    while (i < count && reader.offset < reader.length) {
        unsigned long peek_constructor =
            (reader.offset + 4UL <= reader.length) ?
                tg_read_u32_le(reader.buffer + reader.offset) : 0UL;
        message_start = reader.offset;
        if (tg_read_common_message_text(&reader, &message,
                                        dests != 0 ? &dest : 0, 0) !=
            TG_MTPROTO_TL_OK) {
            /*
             * Older parser paths can stop on media tails such as
             * messageMediaDocument. Try to resync to the next TL Message
             * constructor so /history can keep showing the surrounding text.
             */
            if (out->abort_constructor == 0UL) {
                out->abort_constructor = peek_constructor;
            }
            ++out->resync_attempts;
            if (tg_message_text_resync(&reader, message_start + 4UL,
                                       last_seen_id)) {
                ++out->resync_ok;
                continue;
            }
            return TG_MTPROTO_TL_OK;
        }
        if (message.id != 0UL) {
            last_seen_id = message.id; /* descending; bounds the next resync */
        }
        if (message.has_text) {
            if (out->count < TG_MTPROTO_MESSAGE_TEXT_LIST_MAX) {
                out->messages[out->count] = message;
                if (dests != 0) {
                    dests[out->count] = dest;
                }
                ++out->count;
            } else {
                out->truncated = 1;
            }
        }
        ++i;
    }
    if (count > TG_MTPROTO_MESSAGE_TEXT_LIST_MAX) {
        out->truncated = 1;
    }
    return TG_MTPROTO_TL_OK;
}

static void tg_service_put(char *out, unsigned long out_size,
                           unsigned long *length, const char *text)
{
    if (text == 0) {
        return;
    }
    while (*text != '\0' && *length + 1UL < out_size) {
        out[(*length)++] = *text++;
    }
    out[*length] = '\0';
}

/* m:ss, or h:mm:ss from an hour on */
static void tg_service_duration(char *out, unsigned long seconds)
{
    if (seconds >= 3600UL) {
        sprintf(out, "%lu:%02lu:%02lu", (seconds / 3600UL) % 1000UL,
                (seconds / 60UL) % 60UL, seconds % 60UL);
    } else {
        sprintf(out, "%lu:%02lu", seconds / 60UL, seconds % 60UL);
    }
}

/* The whole of a text into out, cut where the buffer ends. */
static void tg_service_set(char *out, unsigned long out_size,
                           const char *text)
{
    unsigned long length = 0UL;

    if (out_size == 0UL) {
        return;
    }
    out[0] = '\0';
    tg_service_put(out, out_size, &length, text);
}

/* An auto-delete period the way the clients offer it: 1 day, 1 week... */
static void tg_service_period(char *out, unsigned long out_size,
                              unsigned long period)
{
    unsigned long n;
    const char *one;
    const char *many;

    if (period % 86400UL == 0UL &&
        (period / 86400UL == 30UL || period / 86400UL == 31UL)) {
        tg_service_set(out, out_size, TG_STR_U8(MSG_SV_PERIOD_MONTH));
        return;
    }
    if (period % 604800UL == 0UL) {
        n = period / 604800UL;
        one = TG_STR_U8(MSG_SV_PERIOD_WEEK_1);
        many = TG_STR_U8(MSG_SV_PERIOD_WEEKS);
    } else if (period % 86400UL == 0UL) {
        n = period / 86400UL;
        one = TG_STR_U8(MSG_SV_PERIOD_DAY_1);
        many = TG_STR_U8(MSG_SV_PERIOD_DAYS);
    } else if (period % 3600UL == 0UL) {
        n = period / 3600UL;
        one = TG_STR_U8(MSG_SV_PERIOD_HOUR_1);
        many = TG_STR_U8(MSG_SV_PERIOD_HOURS);
    } else if (period % 60UL == 0UL) {
        n = period / 60UL;
        one = TG_STR_U8(MSG_SV_PERIOD_MINUTE_1);
        many = TG_STR_U8(MSG_SV_PERIOD_MINUTES);
    } else {
        n = period;
        one = TG_STR_U8(MSG_SV_PERIOD_SECOND_1);
        many = TG_STR_U8(MSG_SV_PERIOD_SECONDS);
    }
    if (n == 1UL) {
        tg_service_set(out, out_size, one);
    } else {
        tg_locale_format(out, (size_t)out_size, many, n % 100000UL);
    }
}

/* A service line is a whole sentence of the catalog, since a language may
   want the words in another order or none before the verb. MSG_SV_X takes
   who did it first; MSG_SV_X_YOU is the reader's own ("You pinned a
   message", "Hai fissato un messaggio"). The texts are joined to names
   that are UTF-8, so the catalog's go in as UTF-8 too. */
/* (each text's name is pasted in the macro that takes it: handed on as
   it is to another macro, it would be replaced by its number first) */
#if defined(TG_LOCALE_CHECK_FORMATS)
#define TG_SV_F(id, text) (text)
#else
#define TG_SV_F(id, text) tg_locale_utf8(tg_str((long)(id), (text)))
#endif
#define TG_SV(name) \
    do { \
        if (actor_is_self) { \
            tg_service_set(out, out_size, \
                           TG_SV_F(name##_YOU, name##_YOU_STR)); \
        } else { \
            tg_locale_format(out, (size_t)out_size, \
                             TG_SV_F(name, name##_STR), who); \
        } \
    } while (0)
#define TG_SV1(name, a) \
    do { \
        if (actor_is_self) { \
            tg_locale_format(out, (size_t)out_size, \
                             TG_SV_F(name##_YOU, name##_YOU_STR), (a)); \
        } else { \
            tg_locale_format(out, (size_t)out_size, \
                             TG_SV_F(name, name##_STR), who, (a)); \
        } \
    } while (0)
#define TG_SV2(name, a, b) \
    do { \
        if (actor_is_self) { \
            tg_locale_format(out, (size_t)out_size, \
                             TG_SV_F(name##_YOU, name##_YOU_STR), (a), \
                             (b)); \
        } else { \
            tg_locale_format(out, (size_t)out_size, \
                             TG_SV_F(name, name##_STR), who, (a), (b)); \
        } \
    } while (0)
#define TG_SVT(name) \
    tg_service_set(out, out_size, TG_SV_F(name, name##_STR))
#define TG_SVT1(name, a) \
    tg_locale_format(out, (size_t)out_size, TG_SV_F(name, name##_STR), (a))

void tg_mtproto_service_text(const tg_mtproto_message_text *message,
                             const char *actor, int actor_is_self,
                             const char *target, char *out,
                             unsigned long out_size)
{
    const char *who;
    const char *whom;
    int post;
    int self_named;
    int video;
    char number[40];

    if (out == 0 || out_size == 0UL) {
        return;
    }
    out[0] = '\0';
    if (message == 0) {
        return;
    }
    who = (actor != 0 && actor[0] != '\0') ? actor
                                           : TG_STR_U8(MSG_SV_SOMEONE);
    whom = (target != 0 && target[0] != '\0') ? target : 0;
    post = (message->flags & (1UL << 14)) != 0UL; /* a channel's own post */
    /* the one user the action names is the one who acted: joined, left */
    self_named = message->service_user_count == 1UL &&
                 message->from_constructor != 0UL &&
                 message->from_id_hi == message->service_user_hi &&
                 message->from_id_lo == message->service_user_lo;
    video = (message->service_flags & 4UL) != 0UL;
    switch (message->service_action) {
    case TG_ACTION_CHAT_CREATE:
        TG_SV1(MSG_SV_CREATED_GROUP, message->text);
        break;
    case TG_ACTION_CHAT_EDIT_TITLE:
        if (post) {
            TG_SVT1(MSG_SV_CHANNEL_RENAMED, message->text);
        } else {
            TG_SV1(MSG_SV_GROUP_NAME, message->text);
        }
        break;
    case TG_ACTION_CHAT_EDIT_PHOTO:
        if (post) {
            TG_SVT(MSG_SV_CHANNEL_PHOTO);
        } else {
            TG_SV(MSG_SV_GROUP_PHOTO);
        }
        break;
    case TG_ACTION_CHAT_DELETE_PHOTO:
        if (post) {
            TG_SVT(MSG_SV_CHANNEL_PHOTO_GONE);
        } else {
            TG_SV(MSG_SV_GROUP_PHOTO_GONE);
        }
        break;
    case TG_ACTION_CHAT_ADD_USER:
        if (self_named || message->service_user_count == 0UL) {
            TG_SV(MSG_SV_JOINED);
        } else if (whom != 0 && message->service_user_count == 2UL) {
            TG_SV1(MSG_SV_ADDED_MORE_1, whom);
        } else if (whom != 0 && message->service_user_count > 2UL) {
            TG_SV2(MSG_SV_ADDED_MORE, whom,
                   (message->service_user_count - 1UL) % 10000UL);
        } else if (whom != 0) {
            TG_SV1(MSG_SV_ADDED, whom);
        } else if (message->service_user_count > 1UL) {
            TG_SV1(MSG_SV_ADDED_MEMBERS,
                   message->service_user_count % 10000UL);
        } else {
            TG_SV(MSG_SV_ADDED_A_MEMBER);
        }
        break;
    case TG_ACTION_CHAT_DELETE_USER:
        if (self_named) {
            TG_SV(MSG_SV_LEFT);
        } else if (whom != 0) {
            TG_SV1(MSG_SV_REMOVED, whom);
        } else {
            TG_SV(MSG_SV_REMOVED_A_MEMBER);
        }
        break;
    case TG_ACTION_CHAT_JOINED_BY_LINK:
        TG_SV(MSG_SV_JOINED_LINK);
        break;
    case TG_ACTION_CHAT_JOINED_BY_REQUEST:
        TG_SV(MSG_SV_JOINED);
        break;
    case TG_ACTION_CHANNEL_CREATE:
        TG_SVT1(MSG_SV_CHANNEL_CREATED, message->text);
        break;
    case TG_ACTION_CHAT_MIGRATE_TO:
    case TG_ACTION_CHANNEL_MIGRATE_FROM:
        TG_SVT(MSG_SV_UPGRADED);
        break;
    case TG_ACTION_PIN_MESSAGE:
        if (message->reply_quote[0] != '\0') {
            TG_SV1(MSG_SV_PINNED_QUOTE, message->reply_quote);
        } else {
            TG_SV(MSG_SV_PINNED);
        }
        break;
    case TG_ACTION_HISTORY_CLEAR:
        TG_SVT(MSG_SV_HISTORY_CLEARED);
        break;
    case TG_ACTION_GAME_SCORE:
        TG_SV1(MSG_SV_SCORED, message->service_value % 1000000000UL);
        break;
    case TG_ACTION_PHONE_CALL:
        if ((message->service_flags & 2UL) != 0UL &&
            message->service_value > 0UL) {
            tg_service_duration(number, message->service_value);
            if (message->is_out) {
                if (video) {
                    TG_SVT1(MSG_SV_VIDEO_CALL_OUT, number);
                } else {
                    TG_SVT1(MSG_SV_CALL_OUT, number);
                }
            } else if (video) {
                TG_SVT1(MSG_SV_VIDEO_CALL_IN, number);
            } else {
                TG_SVT1(MSG_SV_CALL_IN, number);
            }
        } else if (message->is_out) {
            if (video) {
                TG_SVT(MSG_SV_VIDEO_CALL_CANCELLED);
            } else {
                TG_SVT(MSG_SV_CALL_CANCELLED);
            }
        } else if (video) {
            TG_SVT(MSG_SV_VIDEO_CALL_MISSED);
        } else {
            TG_SVT(MSG_SV_CALL_MISSED);
        }
        break;
    case TG_ACTION_SCREENSHOT_TAKEN:
        TG_SV(MSG_SV_SCREENSHOT);
        break;
    case TG_ACTION_CUSTOM:
        tg_service_set(out, out_size, message->text);
        break;
    case TG_ACTION_BOT_ALLOWED:
        TG_SVT(MSG_SV_BOT_ALLOWED);
        break;
    case TG_ACTION_CONTACT_SIGN_UP:
        TG_SV(MSG_SV_JOINED_TELEGRAM);
        break;
    case TG_ACTION_GROUP_CALL:
        if ((message->service_flags & 1UL) != 0UL) {
            tg_service_duration(number, message->service_value);
            TG_SVT1(MSG_SV_VIDEO_CHAT_ENDED, number);
        } else if (post) {
            TG_SVT(MSG_SV_LIVE_STARTED);
        } else {
            TG_SV(MSG_SV_VIDEO_CHAT_STARTED);
        }
        break;
    case TG_ACTION_INVITE_TO_GROUP_CALL:
        if (whom != 0) {
            TG_SV1(MSG_SV_INVITED, whom);
        } else {
            TG_SV(MSG_SV_INVITED_MEMBERS);
        }
        break;
    case TG_ACTION_SET_MESSAGES_TTL:
        if (message->service_value == 0UL) {
            TG_SV(MSG_SV_TTL_OFF);
        } else {
            tg_service_period(number, sizeof(number),
                              message->service_value);
            TG_SV1(MSG_SV_TTL_SET, number);
        }
        break;
    case TG_ACTION_GROUP_CALL_SCHEDULED:
        TG_SV(MSG_SV_VIDEO_CHAT_SCHEDULED);
        break;
    case TG_ACTION_SET_CHAT_THEME:
        TG_SV(MSG_SV_THEME);
        break;
    case TG_ACTION_SET_CHAT_WALLPAPER:
        TG_SV(MSG_SV_WALLPAPER);
        break;
    case TG_ACTION_TOPIC_CREATE:
        TG_SV1(MSG_SV_TOPIC_CREATED, message->text);
        break;
    case TG_ACTION_TOPIC_EDIT:
        if (message->text[0] != '\0') {
            TG_SV1(MSG_SV_TOPIC_RENAMED, message->text);
        } else if ((message->service_value & 1UL) != 0UL) {
            TG_SV(MSG_SV_TOPIC_CLOSED);
        } else if ((message->service_value & 2UL) != 0UL) {
            TG_SV(MSG_SV_TOPIC_REOPENED);
        } else if ((message->service_value & 4UL) != 0UL) {
            TG_SV(MSG_SV_TOPIC_HID);
        } else if ((message->service_value & 8UL) != 0UL) {
            TG_SV(MSG_SV_TOPIC_SHOWED);
        } else {
            TG_SV(MSG_SV_TOPIC_EDITED);
        }
        break;
    case TG_ACTION_SUGGEST_PROFILE_PHOTO:
        TG_SV(MSG_SV_PROFILE_PHOTO);
        break;
    case TG_ACTION_BOOST_APPLY:
        if (message->service_value > 1UL) {
            TG_SV1(MSG_SV_BOOSTED_TIMES, message->service_value % 100000UL);
        } else {
            TG_SV(MSG_SV_BOOSTED);
        }
        break;
    case TG_ACTION_WEB_VIEW_DATA_SENT:
    case TG_ACTION_WEB_VIEW_DATA_SENT_ME:
        TG_SVT(MSG_SV_DATA_SENT);
        break;
    case TG_ACTION_GIFT_PREMIUM:
    case TG_ACTION_GIFT_CODE:
    case TG_ACTION_GIFT_STARS:
    case TG_ACTION_PRIZE_STARS:
    case TG_ACTION_STAR_GIFT:
    case TG_ACTION_STAR_GIFT_UNIQUE:
    case TG_ACTION_GIFT_TON:
        TG_SV(MSG_SV_GIFT);
        break;
    case TG_ACTION_GIVEAWAY_LAUNCH:
        TG_SV(MSG_SV_GIVEAWAY);
        break;
    case TG_ACTION_GIVEAWAY_RESULTS:
        TG_SVT(MSG_SV_GIVEAWAY_RESULTS);
        break;
    case TG_ACTION_PAYMENT_SENT:
        TG_SVT(MSG_SV_PAYMENT_SENT);
        break;
    case TG_ACTION_PAYMENT_SENT_ME:
        TG_SVT(MSG_SV_PAYMENT_RECEIVED);
        break;
    case TG_ACTION_PAYMENT_REFUNDED:
        TG_SVT(MSG_SV_PAYMENT_REFUNDED);
        break;
    case TG_ACTION_CONFERENCE_CALL:
        TG_SVT(MSG_SV_GROUP_CALL);
        break;
    case TG_ACTION_TODO_COMPLETIONS:
    case TG_ACTION_TODO_APPEND_TASKS:
        TG_SV(MSG_SV_CHECKLIST);
        break;
    default:
        TG_SVT(MSG_SV_SERVICE);
        break;
    }
    tg_trim_utf8_tail(out); /* a cut never leaves half a letter */
}
#undef TG_SV
#undef TG_SV1
#undef TG_SV2
#undef TG_SVT
#undef TG_SVT1
#undef TG_SV_F

tg_mtproto_tl_status tg_mtproto_parse_updates_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_updates_summary *out)
{
    tg_mtproto_tl_reader reader;
    unsigned long scratch;

    if (out == 0 || (body == 0 && body_length > 0UL)) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    out->constructor = constructor;
    if (constructor == 0x74ae4240UL || constructor == 0x725b04c3UL) {
        unsigned long offset;
        unsigned long item;
        unsigned long count;
        static tg_mtproto_message_text message;

        tg_mtproto_tl_reader_init(&reader, body, body_length);
        if (tg_mtproto_tl_read_u32(&reader, &item) != TG_MTPROTO_TL_OK ||
            item != 0x1cb5c415UL ||
            tg_mtproto_tl_read_u32(&reader, &count) != TG_MTPROTO_TL_OK ||
            count == 0UL ||
            tg_mtproto_tl_read_u32(&reader, &item) != TG_MTPROTO_TL_OK ||
            item != 0x4e90bfd6UL || /* updateMessageID, then id + random_id */
            tg_mtproto_tl_read_u32(&reader, &out->id) != TG_MTPROTO_TL_OK ||
            tg_skip_u32s(&reader, 2UL) != TG_MTPROTO_TL_OK) {
            return TG_MTPROTO_TL_OK;
        }
        out->has_sent_message = 1;
        /* The Message of the matching updateNewMessage hands over its link
           preview whole: pending with its id, as before, or complete when
           Telegram had the page cached. A cached page comes back only here,
           no updateWebPage follows, and this shape is what Saved Messages,
           groups and channels answer with; keeping just the pending id left
           the sent message without its preview until the next reload. */
        for (offset = reader.offset; offset + 8UL <= body_length; offset += 4UL) {
            reader.offset = offset;
            if (tg_mtproto_tl_read_u32(&reader, &item) != TG_MTPROTO_TL_OK ||
                (item != 0x1f2b0afdUL && item != 0x62ba04d9UL) ||
                tg_mtproto_read_update_message_page(&reader, &message, 0,
                                                    &out->webpage) !=
                    TG_MTPROTO_TL_OK || message.id != out->id) {
                continue;
            }
            out->date = message.date;
            return TG_MTPROTO_TL_OK;
        }
        /* No Message matched: a page read off another one must not leak. */
        memset(&out->webpage, 0, sizeof(out->webpage));
        return TG_MTPROTO_TL_OK;
    }
    if (constructor != TG_UPDATE_SHORT_SENT_MESSAGE_CONSTRUCTOR) {
        return TG_MTPROTO_TL_OK;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &out->flags) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->id) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &scratch) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_read_u32(&reader, &out->date) != TG_MTPROTO_TL_OK) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    out->has_sent_message = 1;
    if ((out->flags & 512UL) != 0UL &&
        tg_mtproto_tl_read_u32(&reader, &scratch) == TG_MTPROTO_TL_OK &&
        scratch == 0xddf10c3bUL &&
        tg_mtproto_tl_read_u32(&reader, &scratch) == TG_MTPROTO_TL_OK) {
        if (tg_mtproto_read_web_page(&reader, &out->webpage) !=
                TG_MTPROTO_TL_OK) {
            memset(&out->webpage, 0, sizeof(out->webpage));
        }
    }
    return TG_MTPROTO_TL_OK;
}

/* Reads peer + max_id from a reader positioned JUST AFTER the
   updateReadHistoryOutbox constructor; pts/pts_count are left unread. Shared by
   the body parser (below) and the live update-stream dispatch (probe.c), which
   reaches this point with the item constructor already consumed. */
tg_mtproto_tl_status tg_mtproto_read_update_read_history_outbox(
    tg_mtproto_tl_reader *reader, tg_mtproto_dialog_peer *out_peer,
    unsigned long *out_max_id)
{
    tg_mtproto_tl_status status;

    if (reader == 0 || out_peer == 0 || out_max_id == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    *out_max_id = 0UL;
    status = tg_read_peer_ref(reader, out_peer);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    return tg_mtproto_tl_read_u32(reader, out_max_id);
}

/* Parses a bare updateReadHistoryOutbox#2f2f21bf body into the peer + max_id (the
   read cursor for OUR sent messages); pts/pts_count are ignored. Pure + testable;
   the live push path uses the parsed peer to flip own messages to "seen" at once
   when it matches the open chat. */
tg_mtproto_tl_status tg_mtproto_parse_update_read_history_outbox(
    const unsigned char *body, unsigned long body_length,
    tg_mtproto_dialog_peer *out_peer, unsigned long *out_max_id)
{
    tg_mtproto_tl_reader reader;
    unsigned long constructor;

    if (out_peer == 0 || out_max_id == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    *out_max_id = 0UL;
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_mtproto_tl_read_u32(&reader, &constructor) != TG_MTPROTO_TL_OK ||
        constructor != TG_UPDATE_READ_HISTORY_OUTBOX_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_DATA;
    }
    return tg_mtproto_read_update_read_history_outbox(&reader, out_peer,
                                                      out_max_id);
}

/* Login with a QR code (core.telegram.org/api/qr-login), constructors as in
   layer 214:
     auth.exportLoginToken#b7e085fe api_id:int api_hash:string
                                    except_ids:Vector<long> = auth.LoginToken;
     auth.importLoginToken#95ac5ce4 token:bytes = auth.LoginToken;
     auth.loginToken#629f1980 expires:int token:bytes
     auth.loginTokenMigrateTo#68e9916 dc_id:int token:bytes
     auth.loginTokenSuccess#390d5c5e authorization:auth.Authorization
   The phone of a signed-in account scans tg://login?token=<base64url>,
   Telegram accepts it, and the next auth.exportLoginToken on the same key
   answers with the authorization. */
#define TG_AUTH_EXPORT_LOGIN_TOKEN_CONSTRUCTOR 0xb7e085feUL
#define TG_AUTH_IMPORT_LOGIN_TOKEN_CONSTRUCTOR 0x95ac5ce4UL

tg_mtproto_tl_status tg_mtproto_build_auth_export_login_token(
    tg_mtproto_tl_writer *writer,
    unsigned long api_id,
    const char *api_hash)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || api_hash == 0 || api_hash[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_AUTH_EXPORT_LOGIN_TOKEN_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, api_id);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, api_hash);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, TG_VECTOR_CONSTRUCTOR);
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* no except_ids */
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_build_auth_import_login_token(
    tg_mtproto_tl_writer *writer,
    const unsigned char *token,
    unsigned long token_length)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || token == 0 || token_length == 0UL) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer,
                                     TG_AUTH_IMPORT_LOGIN_TOKEN_CONSTRUCTOR);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_bytes(writer, token, token_length);
    }
    return status;
}

tg_mtproto_tl_status tg_mtproto_parse_login_token(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_login_token *out)
{
    tg_mtproto_tl_reader reader;
    tg_mtproto_tl_status status;
    const unsigned char *bytes;
    unsigned long length;
    unsigned long value;

    if (body == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof(*out));
    out->constructor = constructor;
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (constructor == TG_MTPROTO_LOGIN_TOKEN_SUCCESS_CONSTRUCTOR) {
        status = tg_mtproto_tl_read_u32(&reader, &out->authorization);
        if (status == TG_MTPROTO_TL_OK &&
            !tg_mtproto_is_auth_authorization_constructor(
                out->authorization)) {
            status = TG_MTPROTO_TL_INVALID_ARGUMENT;
        }
        return status;
    }
    if (constructor != TG_MTPROTO_LOGIN_TOKEN_CONSTRUCTOR &&
        constructor != TG_MTPROTO_LOGIN_TOKEN_MIGRATE_CONSTRUCTOR) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_read_u32(&reader, &value);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if (constructor == TG_MTPROTO_LOGIN_TOKEN_CONSTRUCTOR) {
        out->expires = value;
    } else {
        out->dc_id = value;
    }
    status = tg_mtproto_tl_read_bytes(&reader, &bytes, &length);
    if (status != TG_MTPROTO_TL_OK) {
        return status;
    }
    if (length == 0UL || length > TG_MTPROTO_LOGIN_TOKEN_MAX) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    memcpy(out->token, bytes, (size_t)length);
    out->token_length = length;
    return TG_MTPROTO_TL_OK;
}

/* tg://login?token= and the token in base64url, without the trailing
   '=', as Telegram Desktop writes it. 0 = done. */
int tg_mtproto_login_token_url(const unsigned char *token,
                               unsigned long token_length, char *out,
                               unsigned long out_size)
{
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    static const char prefix[] = "tg://login?token=";
    unsigned long need = (unsigned long)sizeof(prefix) - 1UL +
                         (token_length * 4UL + 2UL) / 3UL + 1UL;
    unsigned long i;
    unsigned long o;

    if (token == 0 || out == 0 || token_length == 0UL || out_size < need) {
        return 2;
    }
    strcpy(out, prefix);
    o = (unsigned long)sizeof(prefix) - 1UL;
    for (i = 0UL; i < token_length; i += 3UL) {
        unsigned long n = (unsigned long)token[i] << 16;
        unsigned long left = token_length - i;

        if (left > 1UL) {
            n |= (unsigned long)token[i + 1UL] << 8;
        }
        if (left > 2UL) {
            n |= (unsigned long)token[i + 2UL];
        }
        out[o++] = alphabet[(n >> 18) & 63UL];
        out[o++] = alphabet[(n >> 12) & 63UL];
        if (left > 1UL) {
            out[o++] = alphabet[(n >> 6) & 63UL];
        }
        if (left > 2UL) {
            out[o++] = alphabet[n & 63UL];
        }
    }
    out[o] = '\0';
    return 0;
}

tg_mtproto_tl_status tg_mtproto_build_auth_request_password_recovery(
    tg_mtproto_tl_writer *writer)
{
    if (writer == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_mtproto_tl_write_u32(writer, 0xd897bc66UL);
}

int tg_mtproto_parse_password_recovery(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length, char *out,
                                       unsigned long size)
{
    tg_mtproto_tl_reader reader;

    if (out == 0 || size == 0UL) {
        return 0;
    }
    out[0] = '\0';
    if (body == 0 || constructor != 0x137948a5UL) {
        return 0;
    }
    tg_mtproto_tl_reader_init(&reader, body, body_length);
    if (tg_read_string_copy(&reader, out, size) != TG_MTPROTO_TL_OK) {
        out[0] = '\0';
        return 0;
    }
    return 1;
}

tg_mtproto_tl_status tg_mtproto_build_auth_recover_password(
    tg_mtproto_tl_writer *writer, const char *code)
{
    tg_mtproto_tl_status status;

    if (writer == 0 || code == 0 || code[0] == '\0') {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    status = tg_mtproto_tl_write_u32(writer, 0x37096c70UL);
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_mtproto_tl_write_u32(writer, 0UL); /* no new password */
    }
    if (status == TG_MTPROTO_TL_OK) {
        status = tg_write_string(writer, code);
    }
    return status;
}

int tg_mtproto_is_auth_authorization_constructor(unsigned long constructor)
{
    return constructor == TG_AUTH_AUTHORIZATION_CONSTRUCTOR ||
           constructor == TG_AUTH_AUTHORIZATION_SIGNUP_REQUIRED_CONSTRUCTOR;
}

/* Directly exercises tg_apply_entity_markers, including the UTF-16 -> UTF-8
   offset mapping that the TL-level "*group* reply" case does not reach. */
#if !defined(TG_NO_SELFTEST)
static int tg_entity_marker_case(const char *in, const tg_msg_entity *ents,
                                 int count, const char *expect)
{
    static char buf[TG_MTPROTO_MESSAGE_TEXT_MAX];
    unsigned long i;

    for (i = 0UL; i + 1UL < sizeof(buf) && in[i] != '\0'; ++i) {
        buf[i] = in[i];
    }
    buf[i] = '\0';
    tg_apply_entity_markers(buf, sizeof(buf), ents, count);
    return strcmp(buf, expect) == 0;
}

/* 0.0.95: texts longer than their buffers. A cut keeps whole characters, a
   message body says it was cut, and its styles stay inside the part kept;
   each check fails when the code it covers is taken out. */
static int tg_message_cut_self_test(void)
{
    static unsigned char rpc[TG_MTPROTO_MESSAGE_TEXT_MAX + 512U];
    static char body[TG_MTPROTO_MESSAGE_TEXT_MAX + 1U];
    static char styled[TG_MTPROTO_MESSAGE_TEXT_MAX];
    static tg_mtproto_message_text_list list;
    tg_mtproto_tl_writer writer;
    tg_mtproto_tl_reader reader;
    tg_msg_entity e[2];
    char small[5];
    const char *t;
    unsigned long n;
    unsigned long k;
    int cut;

    /* "abc" and U+00E9 in a five-byte buffer: "abc", not half the e */
    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_write_string(&writer, "abc\xC3\xA9") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "abcd") != TG_MTPROTO_TL_OK) {
        return 2;
    }
    tg_mtproto_tl_reader_init(&reader, rpc, writer.length);
    if (tg_read_string_copy_cut(&reader, small, sizeof(small), &cut) !=
            TG_MTPROTO_TL_OK ||
        strcmp(small, "abc") != 0 || !cut) {
        puts("login self-test: a cut string keeps half a character");
        return 2;
    }
    if (tg_read_string_copy_cut(&reader, small, sizeof(small), &cut) !=
            TG_MTPROTO_TL_OK ||
        strcmp(small, "abcd") != 0 || cut) {
        puts("login self-test: a string that fits is reported cut");
        return 2;
    }

    /* A body of U+00E9 longer than the buffer, bold from end to end: it
       ends "* [...]", the bold closing before the mark, with whole
       characters in between. */
    for (k = 0UL; k + 1UL < sizeof(body); k += 2UL) {
        body[k] = (char)0xC3;
        body[k + 1UL] = (char)0xA9;
    }
    body[sizeof(body) - 1UL] = '\0';
    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 128UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1004UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2225UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, body) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xbd610bc9UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 100000UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           rpc, writer.length, &list) !=
            TG_MTPROTO_TL_OK ||
        list.count != 1UL) {
        puts("login self-test: the long message does not parse");
        return 2;
    }
    t = list.messages[0].text;
    n = (unsigned long)strlen(t);
    if (n < 8UL || n + 64UL < TG_MTPROTO_MESSAGE_TEXT_MAX ||
        t[0] != TG_TEXT_MARKER_BOLD ||
        strcmp(t + n - 7UL, "\034 [...]") != 0) {
        puts("login self-test: a cut message does not end with \"* [...]\"");
        return 2;
    }
    for (k = 1UL; k + 7UL < n; k += 2UL) {
        if ((unsigned char)t[k] != 0xC3U ||
            (unsigned char)t[k + 1UL] != 0xA9U) {
            puts("login self-test: a cut message keeps half a character");
            return 2;
        }
    }

    /* A quote block around a text with a bold word: the quote's flags
       come before its place, and the bold after it is still read. */
    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 128UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1005UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2226UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "quoted bold") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xf1ccaaacUL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 11UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xbd610bc9UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 7UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           rpc, writer.length, &list) !=
            TG_MTPROTO_TL_OK ||
        list.count != 1UL ||
        strcmp(list.messages[0].text, "quoted \034bold\034") != 0) {
        puts("login self-test: a quote block hides the entities after it");
        return 2;
    }

    /* A search across chats: two hits, one in a private chat and one in a
       channel, and the dest-aware walk names the chat of each. */
    {
        static tg_mtproto_dialog_peer dests[TG_MTPROTO_MESSAGE_TEXT_LIST_MAX];

        tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
        if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2002UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2225UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "ciao a te") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 77UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_PEER_CHANNEL_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x0badcafeUL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2000UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "ciao dal canale") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_message_text_list_dests(
                TG_MESSAGES_MESSAGES_CONSTRUCTOR, rpc, writer.length, &list,
                dests) != TG_MTPROTO_TL_OK ||
            list.count != 2UL || list.messages[0].id != 2002UL ||
            dests[0].peer_constructor != TG_PEER_USER_CONSTRUCTOR ||
            dests[0].id_lo != 0x12345678UL ||
            list.messages[1].id != 77UL ||
            dests[1].peer_constructor != TG_PEER_CHANNEL_CONSTRUCTOR ||
            dests[1].id_lo != 0x0badcafeUL ||
            strcmp(list.messages[1].text, "ciao dal canale") != 0) {
            puts("login self-test: search hits do not name their chats");
            return 2;
        }
        /* The same body gives a message's date by chat and id (what a page
           of dialogs is continued from); another chat's id finds nothing. */
        if (tg_mtproto_find_message_date(rpc, writer.length,
                                         TG_PEER_CHANNEL_CONSTRUCTOR, 0UL,
                                         0x0badcafeUL, 77UL) != 2000UL ||
            tg_mtproto_find_message_date(rpc, writer.length,
                                         TG_PEER_USER_CONSTRUCTOR, 0UL,
                                         0x12345678UL, 2002UL) != 2225UL ||
            tg_mtproto_find_message_date(rpc, writer.length,
                                         TG_PEER_USER_CONSTRUCTOR, 0UL,
                                         0x12345678UL, 77UL) != 0UL) {
            puts("login self-test: a message's date is not found by chat");
            return 2;
        }
    }

    /* A body that fits until the styles make it overflow: the styled text
       stops before the character that no longer fits whole. */
    for (k = 0UL; k + 2UL < sizeof(styled); k += 2UL) {
        styled[k] = (char)0xC3;
        styled[k + 1UL] = (char)0xA9;
    }
    styled[k] = '\0';
    e[0].type = TG_MSG_ENT_BOLD;
    e[0].off = 0UL;
    e[0].len = 1UL;
    e[1].type = TG_MSG_ENT_BOLD;
    e[1].off = 1UL;
    e[1].len = 1UL;
    tg_apply_entity_markers(styled, sizeof(styled), e, 2);
    n = (unsigned long)strlen(styled);
    if (strncmp(styled, "\034\xC3\xA9\034\034\xC3\xA9\034", 8U) != 0 ||
        n != TG_MTPROTO_MESSAGE_TEXT_MAX - 2UL ||
        (unsigned char)styled[n - 1UL] != 0xA9U) {
        puts("login self-test: the styled text keeps half a character");
        return 2;
    }
    return 0;
}

static int tg_service_line_case(const tg_mtproto_message_text *m,
                                const char *actor, int actor_is_self,
                                const char *target, const char *expect)
{
    char line[128];

    tg_mtproto_service_text(m, actor, actor_is_self, target, line,
                            sizeof(line));
    if (strcmp(line, expect) != 0) {
        printf("login self-test: service line \"%s\", wanted \"%s\"\n", line,
               expect);
        return 0;
    }
    return 1;
}

/* 0.0.97: service messages. A page of five, newest first: an ordinary
   message whose media tail is not walked (the walk resyncs, and must land
   on the service message after it, not skip to the next ordinary one), a
   "joined Telegram", an add with two users and a ttl_period, a gift whose
   fields are not walked, an ordinary message. Every one is kept, and the
   lines read the way the clients write them. */
static int tg_service_message_self_test(void)
{
    static unsigned char rpc[512];
    static tg_mtproto_message_text_list list;
    static tg_mtproto_message_text m;
    tg_mtproto_tl_writer w;
    char small[8];
    int ok = 1;

#define TG_SVC_W32(v) \
    (ok = ok && tg_mtproto_tl_write_u32(&w, (v)) == TG_MTPROTO_TL_OK)
#define TG_SVC_W64(h, l) \
    (ok = ok && tg_mtproto_tl_write_u64(&w, (h), (l)) == TG_MTPROTO_TL_OK)
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    TG_SVC_W32(TG_VECTOR_CONSTRUCTOR);
    TG_SVC_W32(5UL);
    /* 501: media of an unknown kind, then bytes the reader does not walk */
    TG_SVC_W32(TG_MESSAGE_CONSTRUCTOR);
    TG_SVC_W32(512UL);
    TG_SVC_W32(0UL);
    TG_SVC_W32(501UL);
    TG_SVC_W32(TG_PEER_CHAT_CONSTRUCTOR);
    TG_SVC_W64(0UL, 55UL);
    TG_SVC_W32(3001UL);
    ok = ok && tg_write_string(&w, "") == TG_MTPROTO_TL_OK;
    TG_SVC_W32(0x0badc0deUL);
    TG_SVC_W32(0x44444444UL);
    TG_SVC_W32(0x55555555UL);
    /* 500: "joined Telegram" in a 1:1 chat, without from_id */
    TG_SVC_W32(TG_MESSAGE_SERVICE_CONSTRUCTOR);
    TG_SVC_W32(0UL);
    TG_SVC_W32(500UL);
    TG_SVC_W32(TG_PEER_USER_CONSTRUCTOR);
    TG_SVC_W64(0UL, 777UL);
    TG_SVC_W32(3000UL);
    TG_SVC_W32(TG_ACTION_CONTACT_SIGN_UP);
    /* 499: user 10 added users 11 and 12; a ttl_period follows the action */
    TG_SVC_W32(TG_MESSAGE_SERVICE_CONSTRUCTOR);
    TG_SVC_W32((1UL << 8) | (1UL << 25));
    TG_SVC_W32(499UL);
    TG_SVC_W32(TG_PEER_USER_CONSTRUCTOR);
    TG_SVC_W64(0UL, 10UL);
    TG_SVC_W32(TG_PEER_CHAT_CONSTRUCTOR);
    TG_SVC_W64(0UL, 55UL);
    TG_SVC_W32(2999UL);
    TG_SVC_W32(TG_ACTION_CHAT_ADD_USER);
    TG_SVC_W32(TG_VECTOR_CONSTRUCTOR);
    TG_SVC_W32(2UL);
    TG_SVC_W64(0UL, 11UL);
    TG_SVC_W64(0UL, 12UL);
    TG_SVC_W32(86400UL);
    /* 498: a gift, its fields not walked */
    TG_SVC_W32(TG_MESSAGE_SERVICE_CONSTRUCTOR);
    TG_SVC_W32(1UL << 8);
    TG_SVC_W32(498UL);
    TG_SVC_W32(TG_PEER_USER_CONSTRUCTOR);
    TG_SVC_W64(0UL, 10UL);
    TG_SVC_W32(TG_PEER_CHAT_CONSTRUCTOR);
    TG_SVC_W64(0UL, 55UL);
    TG_SVC_W32(2998UL);
    TG_SVC_W32(TG_ACTION_STAR_GIFT);
    TG_SVC_W32(0x11111111UL);
    TG_SVC_W32(0x22222222UL);
    /* 497: an ordinary message */
    TG_SVC_W32(TG_MESSAGE_CONSTRUCTOR);
    TG_SVC_W32(0UL);
    TG_SVC_W32(0UL);
    TG_SVC_W32(497UL);
    TG_SVC_W32(TG_PEER_CHAT_CONSTRUCTOR);
    TG_SVC_W64(0UL, 55UL);
    TG_SVC_W32(2997UL);
    ok = ok && tg_write_string(&w, "after") == TG_MTPROTO_TL_OK;
    TG_SVC_W32(TG_VECTOR_CONSTRUCTOR);
    TG_SVC_W32(0UL);
    TG_SVC_W32(TG_VECTOR_CONSTRUCTOR);
    TG_SVC_W32(0UL);
#undef TG_SVC_W32
#undef TG_SVC_W64
    if (!ok ||
        tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           rpc, w.length, &list) !=
            TG_MTPROTO_TL_OK) {
        puts("login self-test: the service page does not parse");
        return 2;
    }
    if (list.count != 5UL || list.messages[0].id != 501UL ||
        list.messages[1].id != 500UL ||
        list.messages[1].service_action != TG_ACTION_CONTACT_SIGN_UP ||
        list.messages[1].date != 3000UL || !list.messages[1].has_text ||
        list.messages[2].id != 499UL ||
        list.messages[2].service_action != TG_ACTION_CHAT_ADD_USER ||
        list.messages[2].service_user_count != 2UL ||
        list.messages[2].service_user_lo != 11UL ||
        list.messages[2].from_id_lo != 10UL ||
        list.messages[3].id != 498UL ||
        list.messages[3].service_action != TG_ACTION_STAR_GIFT ||
        list.messages[4].id != 497UL ||
        list.messages[4].service_action != 0UL ||
        strcmp(list.messages[4].text, "after") != 0) {
        printf("login self-test: service page kept %lu messages\n",
               list.count);
        return 2;
    }
    if (!tg_service_line_case(&list.messages[1], "Marco", 0, 0,
                              "Marco joined Telegram") ||
        !tg_service_line_case(&list.messages[2], "Anna", 0, "Marco",
                              "Anna added Marco and 1 more") ||
        !tg_service_line_case(&list.messages[2], "Anna", 0, 0,
                              "Anna added 2 members") ||
        !tg_service_line_case(&list.messages[3], "Anna", 0, 0,
                              "Anna sent a gift") ||
        !tg_service_line_case(&list.messages[3], 0, 0, 0,
                              "Someone sent a gift")) {
        return 2;
    }
    /* A topic closed and opened again: the action's Bool is read, and the
       line says which (it used to say "edited the topic" for both). */
    {
        unsigned char act[16];
        tg_mtproto_tl_writer aw;
        tg_mtproto_tl_reader ar;
        int complete = 0;

        memset(&m, 0, sizeof(m));
        tg_mtproto_tl_writer_init(&aw, act, sizeof(act));
        (void)tg_mtproto_tl_write_u32(&aw, TG_ACTION_TOPIC_EDIT);
        (void)tg_mtproto_tl_write_u32(&aw, 4UL);
        (void)tg_mtproto_tl_write_u32(&aw, 0x997275b5UL);
        tg_mtproto_tl_reader_init(&ar, act, aw.length);
        if (tg_read_message_action(&ar, &m, &complete) != TG_MTPROTO_TL_OK ||
            m.service_value != 1UL || ar.offset != aw.length ||
            !tg_service_line_case(&m, "Anna", 0, 0,
                                  "Anna closed the topic")) {
            puts("login self-test: a closed topic's line");
            return 2;
        }
        tg_mtproto_tl_writer_init(&aw, act, sizeof(act));
        (void)tg_mtproto_tl_write_u32(&aw, TG_ACTION_TOPIC_EDIT);
        (void)tg_mtproto_tl_write_u32(&aw, 4UL);
        (void)tg_mtproto_tl_write_u32(&aw, 0xbc799737UL);
        tg_mtproto_tl_reader_init(&ar, act, aw.length);
        if (tg_read_message_action(&ar, &m, &complete) != TG_MTPROTO_TL_OK ||
            m.service_value != 2UL ||
            !tg_service_line_case(&m, "Anna", 0, 0,
                                  "Anna reopened the topic")) {
            puts("login self-test: a reopened topic's line");
            return 2;
        }
    }
    memset(&m, 0, sizeof(m));
    m.from_constructor = TG_PEER_USER_CONSTRUCTOR;
    m.from_id_lo = 10UL;
    m.service_action = TG_ACTION_CHAT_ADD_USER;
    m.service_user_count = 1UL;
    m.service_user_lo = 10UL;
    if (!tg_service_line_case(&m, "Anna", 0, "Anna",
                              "Anna joined the group")) {
        return 2;
    }
    m.service_action = TG_ACTION_CHAT_DELETE_USER;
    if (!tg_service_line_case(&m, "Anna", 0, "Anna", "Anna left the group")) {
        return 2;
    }
    m.service_user_lo = 11UL;
    if (!tg_service_line_case(&m, "Anna", 0, "Marco", "Anna removed Marco") ||
        !tg_service_line_case(&m, "Anna", 0, 0, "Anna removed a member")) {
        return 2;
    }
    memset(&m, 0, sizeof(m));
    m.service_action = TG_ACTION_PIN_MESSAGE;
    if (!tg_service_line_case(&m, "Anna", 1, 0, "You pinned a message")) {
        return 2;
    }
    m.service_action = TG_ACTION_PHONE_CALL;
    m.service_flags = 2UL;
    m.service_value = 307UL;
    m.is_out = 1;
    if (!tg_service_line_case(&m, 0, 1, 0, "Outgoing call (5:07)")) {
        return 2;
    }
    m.service_flags = 6UL;
    m.service_value = 3605UL;
    m.is_out = 0;
    if (!tg_service_line_case(&m, 0, 0, 0,
                              "Incoming video call (1:00:05)")) {
        return 2;
    }
    m.service_flags = 1UL;
    m.service_reason = TG_CALL_DISCARD_MISSED;
    m.service_value = 0UL;
    if (!tg_service_line_case(&m, 0, 0, 0, "Missed call")) {
        return 2;
    }
    m.service_action = TG_ACTION_SET_MESSAGES_TTL;
    m.service_value = 604800UL;
    if (!tg_service_line_case(&m, "Anna", 0, 0,
                              "Anna set messages to auto-delete after 1 week")) {
        return 2;
    }
    m.service_value = 0UL;
    if (!tg_service_line_case(&m, "Anna", 0, 0,
                              "Anna turned off auto-delete")) {
        return 2;
    }
    m.service_action = TG_ACTION_CHAT_EDIT_TITLE;
    m.flags = 1UL << 14; /* a channel's post */
    strcpy(m.text, "News");
    if (!tg_service_line_case(&m, "Anna", 0, 0,
                              "Channel renamed to \"News\"")) {
        return 2;
    }
    m.service_action = 0x12345678UL;
    if (!tg_service_line_case(&m, "Anna", 0, 0, "Service message")) {
        return 2;
    }
    /* a short buffer keeps what fits and ends there */
    m.service_action = TG_ACTION_CONTACT_SIGN_UP;
    tg_mtproto_service_text(&m, "Marco", 0, 0, small, sizeof(small));
    if (strcmp(small, "Marco j") != 0) {
        puts("login self-test: a service line runs past its buffer");
        return 2;
    }
    return 0;
}

/* The end of a UTF-8 text is a whole letter. */
static int tg_text_ends_whole(const char *text)
{
    unsigned long n = (unsigned long)strlen(text);
    unsigned long lead = n;
    unsigned char b;

    if (n == 0UL) {
        return 1;
    }
    while (lead > 0UL &&
           ((unsigned char)text[lead - 1UL] & 0xc0U) == 0x80U) {
        --lead;
    }
    if (lead == 0UL) {
        return 0;
    }
    b = (unsigned char)text[lead - 1UL];
    if (b < 0x80U) {
        return lead == n;
    }
    return n - (lead - 1UL) ==
           (b >= 0xf0U ? 4UL : b >= 0xe0U ? 3UL : 2UL);
}

/* What the session says in the language of the catalog open: every
   service line, for the reader and for someone else, with names that
   hold two-byte letters, is not empty, ends inside its buffer and on a
   whole letter, in a wide buffer and in one too short for it; so do a
   media label and a poll. The English words have their own tests; this
   one is for a translation, and runs before the catalog is shut for
   them. */
int tg_mtproto_session_texts_self_test(void)
{
    static const unsigned long actions[] = {
        TG_ACTION_CHAT_CREATE, TG_ACTION_CHAT_EDIT_TITLE,
        TG_ACTION_CHAT_EDIT_PHOTO, TG_ACTION_CHAT_DELETE_PHOTO,
        TG_ACTION_CHAT_ADD_USER, TG_ACTION_CHAT_DELETE_USER,
        TG_ACTION_CHAT_JOINED_BY_LINK, TG_ACTION_CHAT_JOINED_BY_REQUEST,
        TG_ACTION_CHANNEL_CREATE, TG_ACTION_CHAT_MIGRATE_TO,
        TG_ACTION_PIN_MESSAGE, TG_ACTION_HISTORY_CLEAR,
        TG_ACTION_GAME_SCORE, TG_ACTION_PHONE_CALL,
        TG_ACTION_SCREENSHOT_TAKEN, TG_ACTION_BOT_ALLOWED,
        TG_ACTION_CONTACT_SIGN_UP, TG_ACTION_GROUP_CALL,
        TG_ACTION_INVITE_TO_GROUP_CALL, TG_ACTION_SET_MESSAGES_TTL,
        TG_ACTION_GROUP_CALL_SCHEDULED, TG_ACTION_SET_CHAT_THEME,
        TG_ACTION_SET_CHAT_WALLPAPER, TG_ACTION_TOPIC_CREATE,
        TG_ACTION_TOPIC_EDIT, TG_ACTION_SUGGEST_PROFILE_PHOTO,
        TG_ACTION_BOOST_APPLY, TG_ACTION_WEB_VIEW_DATA_SENT,
        TG_ACTION_STAR_GIFT, TG_ACTION_GIVEAWAY_LAUNCH,
        TG_ACTION_GIVEAWAY_RESULTS, TG_ACTION_PAYMENT_SENT,
        TG_ACTION_PAYMENT_SENT_ME, TG_ACTION_PAYMENT_REFUNDED,
        TG_ACTION_CONFERENCE_CALL, TG_ACTION_TODO_COMPLETIONS,
        0x12345678UL
    };
    static tg_mtproto_message_text m;
    static tg_mtproto_poll poll;
    static char text[512];
    char wide[256];
    char tight[24];
    unsigned long i;
    unsigned long variant;
    int self;

    for (i = 0UL; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        for (variant = 0UL; variant < 6UL; ++variant) {
            for (self = 0; self < 2; ++self) {
                const char *target = (variant & 1UL) ? "Ren\xc3\xa9" "e" : 0;

                memset(&m, 0, sizeof(m));
                m.service_action = actions[i];
                m.service_user_count = variant; /* none, one, some, many */
                m.service_value = variant == 0UL ? 0UL : variant * 3600UL;
                m.service_flags = variant;
                m.is_out = self;
                if (variant >= 2UL) {
                    strcpy(m.text, "Caff\xc3\xa8 e t\xc3\xa8");
                }
                if (variant == 4UL) {
                    strcpy(m.reply_quote, "perch\xc3\xa9");
                }
                tg_mtproto_service_text(&m, "Zo\xc3\xab", self, target,
                                        wide, sizeof(wide));
                tg_mtproto_service_text(&m, "Zo\xc3\xab", self, target,
                                        tight, sizeof(tight));
                if ((wide[0] == '\0' && actions[i] != TG_ACTION_CUSTOM) ||
                    strlen(wide) >= sizeof(wide) ||
                    strlen(tight) >= sizeof(tight) ||
                    !tg_text_ends_whole(wide) ||
                    !tg_text_ends_whole(tight)) {
                    printf("session texts self-test: service line of "
                           "action %08lx, case %lu: \"%s\" / \"%s\"\n",
                           actions[i], variant, wide, tight);
                    return 2;
                }
            }
        }
    }
    {
        tg_mtproto_document_meta doc;

        memset(&doc, 0, sizeof(doc));
        for (i = 0UL; i < 6UL; ++i) {
            doc.kind = (unsigned char)i;
            doc.duration = 95UL;
            doc.size_lo = 300000UL;
            tg_mtproto_format_document_label(&doc, wide, sizeof(wide));
            tg_mtproto_format_document_label(&doc, tight, sizeof(tight));
            if (wide[0] != '[' || !tg_text_ends_whole(wide) ||
                !tg_text_ends_whole(tight) ||
                strlen(tight) >= sizeof(tight)) {
                printf("session texts self-test: label of kind %lu: "
                       "\"%s\" / \"%s\"\n", i, wide, tight);
                return 2;
            }
        }
    }
    memset(&poll, 0, sizeof(poll));
    strcpy(poll.question, "Pizza o pasta?");
    poll.answer_count = 2;
    strcpy(poll.answers[0].text, "Pizza");
    strcpy(poll.answers[1].text, "Pasta");
    poll.answers[0].chosen = 1;
    poll.answers[0].correct = 1;
    poll.has_results = 1;
    poll.total_voters = 1UL;
    poll.quiz = 1;
    poll.public_voters = 1;
    strcpy(poll.solution, "perch\xc3\xa9 s\xc3\xac");
    for (i = 0UL; i < 2UL; ++i) {
        poll.closed = (unsigned char)i;
        tg_mtproto_poll_text(&poll, text, sizeof(text));
        tg_mtproto_poll_text(&poll, tight, sizeof(tight));
        if (text[0] != '[' || strstr(text, "Pasta") == 0 ||
            !tg_text_ends_whole(text) || !tg_text_ends_whole(tight) ||
            strlen(tight) >= sizeof(tight)) {
            printf("session texts self-test: poll: \"%s\" / \"%s\"\n",
                   text, tight);
            return 2;
        }
    }
    return 0;
}

/* A poll on the wire, as the self-test writes it: the question, two
   answers with options "0" and "1". */
static void tg_poll_test_text(tg_mtproto_tl_writer *w, const char *text)
{
    (void)tg_mtproto_tl_write_u32(w, TG_TEXT_WITH_ENTITIES_CONSTRUCTOR);
    (void)tg_write_string(w, text);
    (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, 0UL);
}

static void tg_poll_test_poll(tg_mtproto_tl_writer *w, unsigned long id_lo,
                              unsigned long flags)
{
    (void)tg_mtproto_tl_write_u32(w, TG_POLL_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u64(w, 0UL, id_lo);
    (void)tg_mtproto_tl_write_u32(w, flags);
    tg_poll_test_text(w, "Pizza o pasta?");
    (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, 2UL);
    (void)tg_mtproto_tl_write_u32(w, TG_POLL_ANSWER_CONSTRUCTOR);
    tg_poll_test_text(w, "Pizza");
    (void)tg_mtproto_tl_write_bytes(w, (const unsigned char *)"0", 1UL);
    (void)tg_mtproto_tl_write_u32(w, TG_POLL_ANSWER_CONSTRUCTOR);
    tg_poll_test_text(w, "Pasta");
    (void)tg_mtproto_tl_write_bytes(w, (const unsigned char *)"1", 1UL);
    if ((flags & 16UL) != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, 60UL); /* close_period */
    }
}

/* PollResults: voters of "0" and "1" (0xffffffff = no results vector),
   whether "0" is this account's choice, whether "1" is the right one. */
static void tg_poll_test_results(tg_mtproto_tl_writer *w, int min,
                                 unsigned long v0, unsigned long v1,
                                 int chosen0, int correct1)
{
    int have = v0 != 0xffffffffUL;

    (void)tg_mtproto_tl_write_u32(w, TG_POLL_RESULTS_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, (min ? 1UL : 0UL) |
                                         (have ? 2UL | 4UL : 0UL));
    if (!have) {
        return;
    }
    (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, 2UL);
    (void)tg_mtproto_tl_write_u32(w, TG_POLL_ANSWER_VOTERS_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, chosen0 ? 1UL : 0UL);
    (void)tg_mtproto_tl_write_bytes(w, (const unsigned char *)"0", 1UL);
    (void)tg_mtproto_tl_write_u32(w, v0);
    (void)tg_mtproto_tl_write_u32(w, TG_POLL_ANSWER_VOTERS_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, correct1 ? 2UL : 0UL);
    (void)tg_mtproto_tl_write_bytes(w, (const unsigned char *)"1", 1UL);
    (void)tg_mtproto_tl_write_u32(w, v1);
    (void)tg_mtproto_tl_write_u32(w, v0 + v1); /* total_voters */
}

/* Polls: read off the wire, written out as text before and after the
   vote, the votes of an update taken without losing what this account
   chose, the vote request, and the oldest poll making room. */
static int tg_poll_self_test(void)
{
    static unsigned char wire[512];
    static char text[320];
    tg_mtproto_tl_writer w;
    tg_mtproto_tl_reader r;
    const tg_mtproto_poll *p;
    unsigned long hi = 9UL;
    unsigned long lo = 9UL;
    int ok;
    int k;

    memset(tg_poll_table, 0, sizeof(tg_poll_table));
    memset(tg_poll_stamp, 0, sizeof(tg_poll_stamp));
    /* As a message carries it: no results before the vote. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    tg_poll_test_poll(&w, 0x55UL, 16UL);
    tg_poll_test_results(&w, 0, 0xffffffffUL, 0UL, 0, 0);
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
         tg_read_poll_results(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
         r.offset == w.length;
    p = ok ? tg_poll_store(&tg_poll_scratch) : 0;
    ok = ok && p != 0 && p->id_lo == 0x55UL && p->answer_count == 2 &&
         !p->multiple && !p->quiz && !p->closed && !p->has_results &&
         !p->voted && p->answers[1].option_len == 1 &&
         p->answers[1].option[0] == '1' &&
         tg_mtproto_poll_find(0UL, 0x55UL) == p &&
         tg_mtproto_poll_find(0UL, 0x56UL) == 0 &&
         tg_mtproto_poll_find(0UL, 0UL) == 0;
    tg_mtproto_poll_text(p, text, sizeof(text));
    ok = ok && strcmp(text, "[Poll] Pizza o pasta?\n1. Pizza\n2. Pasta\n"
                            "Vote to see the results") == 0;
    /* The vote request: the second answer, then the vote taken back. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = ok && tg_mtproto_build_messages_send_vote(
                   &w, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x0102UL, 0UL, 0UL, 0,
                   77UL, p, 2UL) == TG_MTPROTO_TL_OK &&
         w.length == 4UL + 12UL + 4UL + 8UL + 4UL &&
         wire[0] == 0x84U && wire[1] == 0x61U && wire[2] == 0xeaU &&
         wire[3] == 0x10U && wire[16] == 77U && wire[20] == 0x15U &&
         wire[24] == 0x01U && wire[28] == 0x01U && wire[29] == '1';
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = ok && tg_mtproto_build_messages_send_vote(
                   &w, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x0102UL, 0UL, 0UL, 0,
                   77UL, p, 0UL) == TG_MTPROTO_TL_OK &&
         w.length == 4UL + 12UL + 4UL + 8UL && wire[24] == 0x00U;
    /* The vote comes back as an update, results alone: 3 and 1, the
       first one chosen. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x55UL);
    tg_poll_test_results(&w, 0, 3UL, 1UL, 1, 0);
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_read_update_message_poll(&r, &hi, &lo) == 1 &&
         hi == 0UL && lo == 0x55UL;
    p = tg_mtproto_poll_find(0UL, 0x55UL);
    tg_mtproto_poll_text(p, text, sizeof(text));
    ok = ok && p != 0 && p->has_results && p->voted &&
         p->total_voters == 4UL &&
         strcmp(text, "[Poll] Pizza o pasta?\n1. 75% Pizza (your vote)\n"
                      "2. 25% Pasta\n4 votes") == 0;
    /* Someone else votes: "min" results, the poll along with them. What
       this account chose stays. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    (void)tg_mtproto_tl_write_u32(&w, 1UL);
    (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x55UL);
    tg_poll_test_poll(&w, 0x55UL, 1UL); /* and it is closed now */
    tg_poll_test_results(&w, 1, 4UL, 2UL, 0, 0);
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_read_update_message_poll(&r, &hi, &lo) == 1;
    p = tg_mtproto_poll_find(0UL, 0x55UL);
    tg_mtproto_poll_text(p, text, sizeof(text));
    ok = ok && p != 0 && p->voted && p->closed &&
         strcmp(text, "[Poll] Pizza o pasta?\n1. 67% Pizza (your vote)\n"
                      "2. 33% Pasta\n6 votes, closed") == 0;
    /* An update for a poll not held, or one that is not an update. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x99UL);
    tg_poll_test_results(&w, 0, 3UL, 1UL, 1, 0);
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_read_update_message_poll(&r, &hi, &lo) == 0;
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x55UL);
    (void)tg_mtproto_tl_write_u32(&w, 0x12345678UL);
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_read_update_message_poll(&r, &hi, &lo) == 0;
    /* A quiz, several answers allowed, its right answer known. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    tg_poll_test_poll(&w, 0x56UL, 4UL | 8UL);
    tg_poll_test_results(&w, 0, 1UL, 1UL, 1, 1);
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
         tg_read_poll_results(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK;
    p = tg_poll_store(&tg_poll_scratch);
    tg_mtproto_poll_text(p, text, sizeof(text));
    ok = ok && p != 0 && p->quiz && p->multiple &&
         strcmp(text, "[Quiz] Pizza o pasta?\n1. 50% Pizza (your answer)\n"
                      "2. 50% Pasta (right)\n2 votes") == 0;
    {
        /* A quiz answered, with who voted last and why the answer is the
           right one: the explanation is kept and shown, and stays when
           the votes of the others come without it. A poll with public
           votes says so. */
        const tg_mtproto_poll *q;

        /* first seen before the answer: no explanation yet */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        tg_poll_test_poll(&w, 0x5aUL, 8UL | 2UL);
        tg_poll_test_results(&w, 1, 1UL, 1UL, 0, 0);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        ok = ok && tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
             tg_read_poll_results(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK;
        q = tg_poll_store(&tg_poll_scratch);
        ok = ok && q != 0 && q->solution[0] == '\0';
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        tg_poll_test_poll(&w, 0x5aUL, 8UL | 2UL);
        (void)tg_mtproto_tl_write_u32(&w, TG_POLL_RESULTS_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 2UL | 4UL | 8UL | 16UL);
        (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 2UL);
        (void)tg_mtproto_tl_write_u32(&w, TG_POLL_ANSWER_VOTERS_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 1UL);
        (void)tg_mtproto_tl_write_bytes(&w, (const unsigned char *)"0", 1UL);
        (void)tg_mtproto_tl_write_u32(&w, 1UL);
        (void)tg_mtproto_tl_write_u32(&w, TG_POLL_ANSWER_VOTERS_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 2UL);
        (void)tg_mtproto_tl_write_bytes(&w, (const unsigned char *)"1", 1UL);
        (void)tg_mtproto_tl_write_u32(&w, 2UL);
        (void)tg_mtproto_tl_write_u32(&w, 3UL); /* total_voters */
        (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 1UL); /* one recent voter */
        (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x1234UL);
        (void)tg_write_string(&w, "La pasta \xc3\xa8 pi\xc3\xb9 \034antica");
        (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        ok = ok && tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
             tg_read_poll_results(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK;
        q = tg_poll_store(&tg_poll_scratch);
        tg_mtproto_poll_text(q, text, sizeof(text));
        ok = ok && q != 0 && q->quiz && q->public_voters &&
             q->total_voters == 3UL &&
             strcmp(q->solution, "La pasta \xc3\xa8 pi\xc3\xb9  antica") == 0 &&
             strcmp(text, "[Quiz] Pizza o pasta?\n1. 33% Pizza (your answer)\n"
                          "2. 67% Pasta (right)\n3 votes, votes are public\n"
                          "Why: La pasta \xc3\xa8 pi\xc3\xb9  antica") == 0;
        /* someone else answers: the poll again and min results, with no
           explanation in them */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        (void)tg_mtproto_tl_write_u32(&w, 1UL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x5aUL);
        tg_poll_test_poll(&w, 0x5aUL, 8UL | 2UL);
        tg_poll_test_results(&w, 1, 2UL, 2UL, 0, 0);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        ok = ok && tg_mtproto_read_update_message_poll(&r, &hi, &lo) == 1;
        q = tg_mtproto_poll_find(0UL, 0x5aUL);
        ok = ok && q != 0 && q->total_voters == 4UL &&
             strncmp(q->solution, "La pasta", 8U) == 0;
        /* the poll after it starts without one */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        tg_poll_test_poll(&w, 0x5bUL, 8UL);
        tg_poll_test_results(&w, 0, 1UL, 1UL, 1, 1);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        ok = ok && tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
             tg_read_poll_results(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK;
        q = tg_poll_store(&tg_poll_scratch);
        ok = ok && q != 0 && q->solution[0] == '\0' && !q->public_voters;
        if (!ok) {
            puts("login self-test: a quiz's explanation or public votes");
            return 2;
        }
    }
    {
        /* Who voted, in a poll with public votes: the question is asked
           without an option, and the answer names each voter under the
           answers chosen. One who chose both stands under both; one
           whose user did not come along, a channel, a vote that names no
           option and a vote for an answer this poll does not have are
           told apart. */
        static const unsigned char want[] = {
            0x0e, 0x38, 0x6e, 0xb8, 0x00, 0x00, 0x00, 0x00,
            0xc9, 0x7e, 0xa0, 0x7d, 0x2a, 0x00, 0x00, 0x00,
            0x1e, 0x00, 0x00, 0x00
        };
        static char who[TG_MTPROTO_POLL_VOTERS_TEXT_MAX];
        const tg_mtproto_poll *q = tg_mtproto_poll_find(0UL, 0x5bUL);
        unsigned long total = 99UL;
        unsigned long votes_at;
        int pass;

        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        ok = ok && q != 0 &&
             tg_mtproto_build_messages_get_poll_votes(
                 &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0, 42UL,
                 30UL) ==
                 TG_MTPROTO_TL_OK &&
             w.length == sizeof(want) &&
             memcmp(wire, want, sizeof(want)) == 0 &&
             tg_mtproto_build_messages_get_poll_votes(
                 &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0, 0UL,
                 30UL) !=
                 TG_MTPROTO_TL_OK;
        for (pass = 0; pass < 3 && ok; ++pass) {
            /* pass 0: six votes of seven; pass 1: one vote, the whole
               list; pass 2: one vote of three */
            unsigned long listed = pass == 0 ? 6UL : 1UL;

            tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
            (void)tg_mtproto_tl_write_u32(&w, pass == 1 ? 0UL : 1UL);
            (void)tg_mtproto_tl_write_u32(&w, pass == 0 ? 7UL
                                              : pass == 1 ? 1UL : 3UL);
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, listed);
            votes_at = w.length;
            (void)tg_mtproto_tl_write_u32(&w,
                                          TG_MESSAGE_PEER_VOTE_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x11UL);
            (void)tg_mtproto_tl_write_bytes(&w, (const unsigned char *)"0",
                                            1UL);
            (void)tg_mtproto_tl_write_u32(&w, 1700000000UL);
            if (pass == 0) {
                /* a vote that names no option: the answer to a question
                   about one option, which this was not */
                (void)tg_mtproto_tl_write_u32(
                    &w, TG_MESSAGE_PEER_VOTE_INPUT_OPTION_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x11UL);
                (void)tg_mtproto_tl_write_u32(&w, 1700000005UL);
                (void)tg_mtproto_tl_write_u32(
                    &w, TG_MESSAGE_PEER_VOTE_MULTIPLE_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x22UL);
                (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&w, 2UL);
                (void)tg_mtproto_tl_write_bytes(
                    &w, (const unsigned char *)"0", 1UL);
                (void)tg_mtproto_tl_write_bytes(
                    &w, (const unsigned char *)"1", 1UL);
                (void)tg_mtproto_tl_write_u32(&w, 1700000001UL);
                (void)tg_mtproto_tl_write_u32(
                    &w, TG_MESSAGE_PEER_VOTE_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x33UL);
                (void)tg_mtproto_tl_write_bytes(
                    &w, (const unsigned char *)"1", 1UL);
                (void)tg_mtproto_tl_write_u32(&w, 1700000002UL);
                (void)tg_mtproto_tl_write_u32(
                    &w, TG_MESSAGE_PEER_VOTE_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&w,
                                              TG_PEER_CHANNEL_CONSTRUCTOR);
                /* the id of a user that came along: not that user */
                (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x22UL);
                (void)tg_mtproto_tl_write_bytes(
                    &w, (const unsigned char *)"1", 1UL);
                (void)tg_mtproto_tl_write_u32(&w, 1700000003UL);
                (void)tg_mtproto_tl_write_u32(
                    &w, TG_MESSAGE_PEER_VOTE_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x55UL);
                (void)tg_mtproto_tl_write_bytes(
                    &w, (const unsigned char *)"12", 2UL);
                (void)tg_mtproto_tl_write_u32(&w, 1700000004UL);
            }
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 0UL); /* chats */
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 3UL); /* users */
            (void)tg_mtproto_tl_write_u32(&w, TG_USER_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 2UL | 4UL);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x11UL);
            (void)tg_write_string(&w, "Anna");
            (void)tg_write_string(&w, "Ros\037si");
            (void)tg_mtproto_tl_write_u32(&w, TG_USER_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 2UL);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x22UL);
            (void)tg_write_string(&w, "Br\xc3\xb9no");
            (void)tg_mtproto_tl_write_u32(&w, TG_USER_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 2UL);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x55UL);
            (void)tg_write_string(&w, "Elsa");
            if (pass != 1) {
                (void)tg_write_string(&w, "next");
            }
            if (pass == 0) {
                ok = ok &&
                     tg_mtproto_poll_voters_text(q, wire, w.length, 0UL, who,
                                                 sizeof(who), &total) == 4 &&
                     total == 7UL &&
                     strcmp(who, "1. Pizza: Anna Ros si, Br\xc3\xb9no\n"
                                 "2. Pasta: Br\xc3\xb9no, someone, a channel\n"
                                 "The latest 6 of 7 votes.") == 0 &&
                     tg_mtproto_poll_voters_text(q, wire, w.length, 21UL,
                                                 who, sizeof(who), 0) == 4 &&
                     strcmp(who, "1. Pizza: Anna Ros si,\n   Br\xc3\xb9no\n"
                                 "2. Pasta: Br\xc3\xb9no,\n"
                                 "   someone, a channel\n"
                                 "The latest 6 of 7 votes.") == 0 &&
                     tg_mtproto_poll_voters_text(q, wire, w.length, 12UL,
                                                 who, sizeof(who), 0) == 4 &&
                     strncmp(who, "1. Pizza:\n   Anna Ros si,\n   Br", 31U) ==
                         0 &&
                     /* a short buffer never ends inside a character */
                     tg_mtproto_poll_voters_text(q, wire, w.length, 0UL, who,
                                                 27UL, 0) == 4 &&
                     strcmp(who, "1. Pizza: Anna Ros si, Br") == 0 &&
                     /* a list that stops short, or a vote of a kind this
                        client does not know, is no list */
                     tg_mtproto_poll_voters_text(q, wire, votes_at + 20UL,
                                                 0UL, who, sizeof(who),
                                                 &total) == -1 &&
                     who[0] == '\0' && total == 0UL;
                wire[votes_at] ^= 0x01U;
                ok = ok && tg_mtproto_poll_voters_text(
                               q, wire, w.length, 0UL, who, sizeof(who),
                               0) == -1;
            } else {
                ok = ok &&
                     tg_mtproto_poll_voters_text(q, wire, w.length, 0UL, who,
                                                 sizeof(who), &total) == 1 &&
                     total == (pass == 1 ? 1UL : 3UL) &&
                     strcmp(who, pass == 1
                                     ? "1. Pizza: Anna Ros si\n"
                                       "2. Pasta: nobody"
                                     : "1. Pizza: Anna Ros si\n"
                                       "2. Pasta: nobody so far\n"
                                       "The latest 1 of 3 votes.") == 0;
            }
        }
        ok = ok && tg_mtproto_poll_voters_text(0, wire, w.length, 0UL, who,
                                               sizeof(who), 0) == -1;
        {
            /* More votes than this client keeps: the first that fit. */
            static unsigned char many[((TG_MTPROTO_POLL_VOTES_MAX + 5) * 24) +
                                      64];
            int v;

            tg_mtproto_tl_writer_init(&w, many, sizeof(many));
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            (void)tg_mtproto_tl_write_u32(
                &w, (unsigned long)TG_MTPROTO_POLL_VOTES_MAX + 5UL);
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(
                &w, (unsigned long)TG_MTPROTO_POLL_VOTES_MAX + 5UL);
            for (v = 0; v < TG_MTPROTO_POLL_VOTES_MAX + 5; ++v) {
                (void)tg_mtproto_tl_write_u32(
                    &w, TG_MESSAGE_PEER_VOTE_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x100UL + v);
                (void)tg_mtproto_tl_write_bytes(
                    &w, (const unsigned char *)"1", 1UL);
                (void)tg_mtproto_tl_write_u32(&w, 1700000000UL);
            }
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            ok = ok &&
                 tg_mtproto_poll_voters_text(q, many, w.length, 0UL, who,
                                             sizeof(who), &total) ==
                     TG_MTPROTO_POLL_VOTES_MAX &&
                 total == (unsigned long)TG_MTPROTO_POLL_VOTES_MAX + 5UL &&
                 strncmp(who, "1. Pizza: nobody\n2. Pasta: someone, someone",
                         43U) == 0;
        }
        /* Who voted can be asked of a poll with public votes that has
           some: 0x5a is one, 0x5b has anonymous votes. */
        ok = ok &&
             tg_mtproto_poll_has_names(tg_mtproto_poll_find(0UL, 0x5aUL)) &&
             !tg_mtproto_poll_has_names(q) && !tg_mtproto_poll_has_names(0);
        if (!ok) {
            puts("login self-test: who voted in a poll");
            return 2;
        }
    }
    /* A short buffer cuts the text; a poll with no vote yet says what
       kind it is. */
    tg_mtproto_poll_text(p, text, 12UL);
    ok = ok && strcmp(text, "[Quiz] Pizz") == 0;
    /* ...and never in the middle of a character. */
    strcpy(tg_poll_scratch.question, "Caff\xc3\xa8 o t\xc3\xa8?");
    tg_poll_scratch.id_lo = 0x58UL;
    p = tg_poll_store(&tg_poll_scratch);
    tg_mtproto_poll_text(p, text, 13UL);
    ok = ok && strcmp(text, "[Quiz] Caff") == 0;
    tg_mtproto_poll_text(p, text, 14UL);
    ok = ok && strcmp(text, "[Quiz] Caff\xc3\xa8") == 0;
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    tg_poll_test_poll(&w, 0x57UL, 4UL);
    tg_poll_test_results(&w, 0, 0xffffffffUL, 0UL, 0, 0);
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
         tg_read_poll_results(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK;
    p = tg_poll_store(&tg_poll_scratch);
    tg_mtproto_poll_text(p, text, sizeof(text));
    ok = ok && strcmp(text, "[Poll] Pizza o pasta?\n1. Pizza\n2. Pasta\n"
                            "Vote to see the results, several answers "
                            "allowed") == 0;
    /* The table full: the poll unused for longest makes room. */
    for (k = 0; k < TG_MTPROTO_POLLS_MAX; ++k) {
        tg_poll_scratch.id_lo = 0x100UL + (unsigned long)k;
        (void)tg_poll_store(&tg_poll_scratch);
    }
    ok = ok && tg_mtproto_poll_find(0UL, 0x55UL) == 0 &&
         tg_mtproto_poll_find(0UL, 0x100UL) != 0 &&
         tg_mtproto_poll_find(
             0UL, 0x100UL + (unsigned long)(TG_MTPROTO_POLLS_MAX - 1)) != 0;
#if !defined(TG_NO_GUI)
    /* A poll made here reads back as the one meant: the question, three
       answers numbered '0' to '2', several allowed, nothing else set; then
       the empty caption and the random id, and not a byte more. One answer
       alone, eleven, an empty one or no question are not built. */
    {
        static const char *const made[11] = {
            "Rosso", "Verde", "Blu", "4", "5", "6", "7", "8", "9", "10", "11"
        };
        static const char *const hole[3] = { "Rosso", "", "Blu" };
        const unsigned char *bytes;
        unsigned long length;
        unsigned long a;
        unsigned long b;
        int built;

        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        built = tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 3U, TG_MTPROTO_POLL_NEW_MULTIPLE, -1, 0,
                    0x21UL, 0x22UL) ==
                TG_MTPROTO_TL_OK;
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        built = built &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 0xac55d9c1UL &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 0UL &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 0x7da07ec9UL && /* inputPeerSelf */
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 0x0f94e5f1UL &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 0UL &&
                tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
                tg_poll_scratch.id_hi == 0UL &&
                tg_poll_scratch.id_lo == 0UL &&
                strcmp(tg_poll_scratch.question, "Che colore?") == 0 &&
                tg_poll_scratch.answer_count == 3 &&
                tg_poll_scratch.multiple && !tg_poll_scratch.quiz &&
                !tg_poll_scratch.closed &&
                strcmp(tg_poll_scratch.answers[0].text, "Rosso") == 0 &&
                strcmp(tg_poll_scratch.answers[2].text, "Blu") == 0 &&
                tg_poll_scratch.answers[0].option_len == 1 &&
                tg_poll_scratch.answers[0].option[0] == '0' &&
                tg_poll_scratch.answers[2].option_len == 1 &&
                tg_poll_scratch.answers[2].option[0] == '2' &&
                tg_mtproto_tl_read_bytes(&r, &bytes, &length) ==
                    TG_MTPROTO_TL_OK &&
                length == 0UL &&
                tg_mtproto_tl_read_u64(&r, &a, &b) == TG_MTPROTO_TL_OK &&
                a == 0x21UL && b == 0x22UL && r.offset == w.length;
        /* one answer allowed: the flag stays off */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        built = built &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 2U, 0U, -1, 0, 1UL, 2UL) ==
                    TG_MTPROTO_TL_OK;
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        r.offset = 20UL; /* past sendMedia, its flags, the peer, the media */
        built = built &&
                tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
                !tg_poll_scratch.multiple &&
                tg_poll_scratch.answer_count == 2;
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        built = built &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 1U, 0U, -1, 0, 1UL, 2UL) !=
                    TG_MTPROTO_TL_OK &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 11U, 0U, -1, 0, 1UL, 2UL) !=
                    TG_MTPROTO_TL_OK &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", hole, 3U, 0U, -1, 0, 1UL, 2UL) !=
                    TG_MTPROTO_TL_OK &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "", made, 3U, 0U, -1, 0, 1UL, 2UL) != TG_MTPROTO_TL_OK;
        /* A quiz with public votes: the poll says both, the media names
           the right answer by its option and carries the explanation with
           no entities; then the caption and the random id as before. A
           quiz without a right answer, with one that is not there, or
           with several answers allowed is not built, and neither is an
           explanation without a quiz. */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        built = built &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 3U,
                    TG_MTPROTO_POLL_NEW_QUIZ | TG_MTPROTO_POLL_NEW_PUBLIC, 2,
                    "Il cielo", 1UL, 2UL) == TG_MTPROTO_TL_OK;
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        r.offset = 12UL; /* past sendMedia, its flags, the peer */
        built = built &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 0x0f94e5f1UL &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 3UL &&
                tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
                tg_poll_scratch.quiz && tg_poll_scratch.public_voters &&
                !tg_poll_scratch.multiple && !tg_poll_scratch.closed &&
                tg_poll_scratch.answer_count == 3 &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == TG_VECTOR_CONSTRUCTOR &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 1UL &&
                tg_mtproto_tl_read_bytes(&r, &bytes, &length) ==
                    TG_MTPROTO_TL_OK &&
                length == 1UL && bytes[0] == '2' &&
                tg_mtproto_tl_read_bytes(&r, &bytes, &length) ==
                    TG_MTPROTO_TL_OK &&
                length == 8UL && memcmp(bytes, "Il cielo", 8U) == 0 &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == TG_VECTOR_CONSTRUCTOR &&
                tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
                a == 0UL &&
                tg_mtproto_tl_read_bytes(&r, &bytes, &length) ==
                    TG_MTPROTO_TL_OK &&
                length == 0UL &&
                tg_mtproto_tl_read_u64(&r, &a, &b) == TG_MTPROTO_TL_OK &&
                a == 1UL && b == 2UL && r.offset == w.length;
        /* a quiz that explains nothing, and a poll with public votes */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        built = built &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 2U, TG_MTPROTO_POLL_NEW_QUIZ, 0,
                    "", 1UL, 2UL) == TG_MTPROTO_TL_OK &&
                tg_read_u32_le(wire + 16UL) == 1UL;
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        built = built &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 2U, TG_MTPROTO_POLL_NEW_PUBLIC,
                    -1, 0, 1UL, 2UL) == TG_MTPROTO_TL_OK &&
                tg_read_u32_le(wire + 16UL) == 0UL;
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        r.offset = 20UL;
        built = built &&
                tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
                tg_poll_scratch.public_voters && !tg_poll_scratch.quiz &&
                !tg_poll_scratch.multiple;
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        built = built &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 3U, TG_MTPROTO_POLL_NEW_QUIZ, -1,
                    0, 1UL, 2UL) != TG_MTPROTO_TL_OK &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 3U, TG_MTPROTO_POLL_NEW_QUIZ, 3,
                    0, 1UL, 2UL) != TG_MTPROTO_TL_OK &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 3U,
                    TG_MTPROTO_POLL_NEW_QUIZ | TG_MTPROTO_POLL_NEW_MULTIPLE,
                    1, 0, 1UL, 2UL) != TG_MTPROTO_TL_OK &&
                tg_mtproto_build_messages_send_media_poll(
                    &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                    0, "Che colore?", made, 3U, 0U, -1, "Il cielo", 1UL,
                    2UL) != TG_MTPROTO_TL_OK;
        if (!built) {
            memset(tg_poll_table, 0, sizeof(tg_poll_table));
            memset(tg_poll_stamp, 0, sizeof(tg_poll_stamp));
            puts("login self-test: a poll made here is built wrong");
            return 2;
        }
    }
    /* Stopping a poll: the edit carries the media alone, the poll by its
       id with the closed flag and no texts, and not a byte more. Then
       the answer: the message's poll as it is now replaces the one kept,
       a poll not kept is left alone, and a kept poll can be marked closed
       once. */
    {
        unsigned long a;
        unsigned long b;
        int stop;

        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        stop = tg_mtproto_build_messages_edit_message_close_poll(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                   0, 77UL, 0x31UL, 0x32UL) == TG_MTPROTO_TL_OK;
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        stop = stop &&
               tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
               a == 0xdfd14005UL &&
               tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
               a == 0x4000UL && /* media, and nothing else */
               tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
               a == 0x7da07ec9UL && /* inputPeerSelf */
               tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
               a == 77UL &&
               tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
               a == 0x0f94e5f1UL &&
               tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
               a == 0UL &&
               tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
               tg_poll_scratch.id_hi == 0x31UL &&
               tg_poll_scratch.id_lo == 0x32UL && tg_poll_scratch.closed &&
               !tg_poll_scratch.multiple && !tg_poll_scratch.quiz &&
               !tg_poll_scratch.public_voters &&
               tg_poll_scratch.question[0] == '\0' &&
               tg_poll_scratch.answer_count == 0 && r.offset == w.length;
        /* no message, or no poll: not built */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        stop = stop &&
               tg_mtproto_build_messages_edit_message_close_poll(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                   0, 0UL, 0x31UL, 0x32UL) != TG_MTPROTO_TL_OK &&
               tg_mtproto_build_messages_edit_message_close_poll(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                   0, 77UL, 0UL, 0UL) != TG_MTPROTO_TL_OK;
        /* an open poll is kept... */
        memset(tg_poll_table, 0, sizeof(tg_poll_table));
        memset(tg_poll_stamp, 0, sizeof(tg_poll_stamp));
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        tg_poll_test_poll(&w, 0x61UL, 0UL);
        tg_poll_test_results(&w, 0, 0xffffffffUL, 0UL, 0, 0);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        stop = stop &&
               tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
               tg_read_poll_results(&r, &tg_poll_scratch) ==
                   TG_MTPROTO_TL_OK;
        p = tg_poll_store(&tg_poll_scratch);
        stop = stop && p != 0 && !p->closed;
        /* ...the message comes back with it closed and its votes... */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        tg_poll_test_poll(&w, 0x61UL, 1UL);
        tg_poll_test_results(&w, 0, 4UL, 2UL, 0, 0);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        a = 9UL;
        b = 9UL;
        stop = stop && tg_mtproto_read_message_media_poll(&r, &a, &b) == 1 &&
               a == 0UL && b == 0x61UL && r.offset == w.length;
        p = tg_mtproto_poll_find(0UL, 0x61UL);
        stop = stop && p != 0 && p->closed && p->has_results &&
               p->total_voters == 6UL;
        /* ...a poll that is not kept is not taken in this way... */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        tg_poll_test_poll(&w, 0x62UL, 1UL);
        tg_poll_test_results(&w, 0, 4UL, 2UL, 0, 0);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        stop = stop && tg_mtproto_read_message_media_poll(&r, &a, &b) == 0 &&
               tg_mtproto_poll_find(0UL, 0x62UL) == 0;
        /* ...and the mark: once on an open poll, never on one not kept. */
        tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
        tg_poll_test_poll(&w, 0x63UL, 0UL);
        tg_poll_test_results(&w, 0, 0xffffffffUL, 0UL, 0, 0);
        tg_mtproto_tl_reader_init(&r, wire, w.length);
        stop = stop &&
               tg_read_poll(&r, &tg_poll_scratch) == TG_MTPROTO_TL_OK &&
               tg_read_poll_results(&r, &tg_poll_scratch) ==
                   TG_MTPROTO_TL_OK;
        (void)tg_poll_store(&tg_poll_scratch);
        stop = stop && tg_mtproto_poll_mark_closed(0UL, 0x63UL) == 1 &&
               tg_mtproto_poll_find(0UL, 0x63UL) != 0 &&
               tg_mtproto_poll_find(0UL, 0x63UL)->closed &&
               tg_mtproto_poll_mark_closed(0UL, 0x63UL) == 0 &&
               tg_mtproto_poll_mark_closed(0UL, 0x64UL) == 0;
        if (!stop) {
            memset(tg_poll_table, 0, sizeof(tg_poll_table));
            memset(tg_poll_stamp, 0, sizeof(tg_poll_stamp));
            puts("login self-test: stopping a poll is wrong");
            return 2;
        }
    }
#endif
    memset(tg_poll_table, 0, sizeof(tg_poll_table));
    memset(tg_poll_stamp, 0, sizeof(tg_poll_stamp));
    if (!ok) {
        printf("login self-test: polls wrong (\"%s\")\n", text);
        return 2;
    }
    return 0;
}

/* A message as it comes, for the test below: text, an optional media or
   keyboard of `junk_words` words that are no vector, then one entity of
   `ent_ctor` at off/len when ent_ctor is not 0. */
static void tg_late_test_message(tg_mtproto_tl_writer *w, unsigned long id,
                                 unsigned long flags, const char *body,
                                 unsigned long media_ctor, int junk_words,
                                 unsigned long ent_ctor, unsigned long off,
                                 unsigned long len)
{
    int k;

    (void)tg_mtproto_tl_write_u32(w, TG_MESSAGE_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, flags);
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    (void)tg_mtproto_tl_write_u32(w, id);
    (void)tg_mtproto_tl_write_u32(w, TG_PEER_USER_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u64(w, 0UL, 0x12345678UL);
    (void)tg_mtproto_tl_write_u32(w, 2225UL);
    (void)tg_write_string(w, body);
    if (media_ctor != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, media_ctor);
        (void)tg_mtproto_tl_write_u32(w, 0UL); /* its flags: nothing in it */
    }
    for (k = 0; k < junk_words; ++k) {
        (void)tg_mtproto_tl_write_u32(w, 0x01010101UL * (unsigned long)(k + 1));
    }
    if (ent_ctor != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 1UL);
        (void)tg_mtproto_tl_write_u32(w, ent_ctor);
        (void)tg_mtproto_tl_write_u32(w, off);
        (void)tg_mtproto_tl_write_u32(w, len);
    }
}

/* Styles that stand after a media or a keyboard: found and put on the
   caption, never on what the media added after it, never taken from the
   message that follows, never when they do not fit the caption. */
static int tg_late_entities_self_test(void)
{
    static unsigned char rpc[1024];
    static tg_mtproto_message_text_list list;
    tg_mtproto_tl_writer w;

    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 6UL);
    /* a photo's caption, bold on "this" */
    tg_late_test_message(&w, 1006UL, 512UL | 128UL, "see this now",
                         0x695150d7UL, 0, 0xbd610bc9UL, 4UL, 4UL);
    /* a media not read at all, some of its bytes in between */
    tg_late_test_message(&w, 1005UL, 512UL | 128UL, "geo here", 0x56e0d474UL,
                         5, 0x826f8b60UL, 0UL, 3UL);
    /* a keyboard (flags.6) before the styles, no media */
    tg_late_test_message(&w, 1004UL, 64UL | 128UL, "pick one", 0UL, 3,
                         0xbf0693d4UL, 5UL, 3UL);
    /* styles announced and not there: the next message's are not taken */
    tg_late_test_message(&w, 1003UL, 512UL | 128UL, "mine is plain",
                         0x56e0d474UL, 2, 0UL, 0UL, 0UL);
    tg_late_test_message(&w, 1002UL, 128UL, "next is bold", 0UL, 0,
                         0xbd610bc9UL, 0UL, 4UL);
    /* a vector that reads as styles and does not fit the caption */
    tg_late_test_message(&w, 1001UL, 512UL | 128UL, "short", 0x56e0d474UL, 1,
                         0xbd610bc9UL, 3UL, 40UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    if (tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           rpc, w.length, &list) !=
            TG_MTPROTO_TL_OK ||
        list.count != 6UL) {
        printf("login self-test: messages with late styles do not parse "
               "(%lu)\n", list.count);
        return 2;
    }
    if (strcmp(list.messages[0].text, "see \034this\034 now") != 0) {
        puts("login self-test: a photo's caption lost its bold");
        return 2;
    }
    if (strcmp(list.messages[1].text, "\035geo\035 here") != 0) {
        puts("login self-test: styles after an unread media are not found");
        return 2;
    }
    if (strcmp(list.messages[2].text, "pick \037one\037") != 0) {
        puts("login self-test: styles after a keyboard are not found");
        return 2;
    }
    if (strcmp(list.messages[3].text, "mine is plain") != 0 ||
        strcmp(list.messages[4].text, "\034next\034 is bold") != 0) {
        puts("login self-test: a message took the styles of the next one");
        return 2;
    }
    if (strcmp(list.messages[5].text, "short") != 0) {
        puts("login self-test: styles past the caption's end were used");
        return 2;
    }
    {
        /* The caption alone takes the marks: what the media put after it
           stays after, and an address that stands there gets no line. */
        static const char url[] = "https://example.org/a";
        static char text[160];
        static unsigned char vec[96];
        tg_mtproto_tl_reader r;
        tg_mtproto_tl_writer vw;

        tg_mtproto_tl_writer_init(&vw, vec, sizeof(vec));
        (void)tg_mtproto_tl_write_u32(&vw, 0x0badf00dUL);
        (void)tg_mtproto_tl_write_u32(&vw, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&vw, 2UL);
        (void)tg_mtproto_tl_write_u32(&vw, 0xbd610bc9UL);
        (void)tg_mtproto_tl_write_u32(&vw, 0UL);
        (void)tg_mtproto_tl_write_u32(&vw, 4UL);
        (void)tg_mtproto_tl_write_u32(&vw, 0x76a6d327UL);
        (void)tg_mtproto_tl_write_u32(&vw, 5UL);
        (void)tg_mtproto_tl_write_u32(&vw, 4UL);
        (void)tg_write_string(&vw, url);
        tg_mtproto_tl_reader_init(&r, vec, vw.length);
        strcpy(text, "read here\n[File: a.lha, 1 KB]");
        tg_read_late_entities(&r, text, sizeof(text), 9UL, 0, 0UL);
        if (strcmp(text, "\034read\034 \030here\030[1]\n\031[1] "
                         "https://example.org/a\n[File: a.lha, 1 KB]") != 0) {
            puts("login self-test: a caption's styles moved its label");
            return 2;
        }
        strcpy(text, "read here\nhttps://example.org/a\n[Link: A page]");
        tg_read_late_entities(&r, text, sizeof(text), 9UL, 0, 0UL);
        if (strcmp(text, "\034read\034 here\nhttps://example.org/a\n"
                         "[Link: A page]") != 0) {
            puts("login self-test: an address under the caption got a "
                 "second line");
            return 2;
        }
        /* a caption that was trimmed for its label is left alone */
        strcpy(text, "read he\n[File: a.lha, 1 KB]");
        tg_read_late_entities(&r, text, sizeof(text), 9UL, 0, 0UL);
        if (strcmp(text, "read he\n[File: a.lha, 1 KB]") != 0) {
            puts("login self-test: a trimmed caption was marked");
            return 2;
        }
    }
    return 0;
}

/* A message of an album as the wire has it: a photo's media with nothing
   in it (flags 0) or with ttl_seconds (flags 4), then what the message's
   flags announce, down to the album's id. */
static void tg_album_test_message(tg_mtproto_tl_writer *w, unsigned long id,
                                  unsigned long flags,
                                  unsigned long media_ctor,
                                  unsigned long media_flags,
                                  unsigned long album_lo)
{
    (void)tg_mtproto_tl_write_u32(w, TG_MESSAGE_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, flags);
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    (void)tg_mtproto_tl_write_u32(w, id);
    (void)tg_mtproto_tl_write_u32(w, TG_PEER_USER_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u64(w, 0UL, 0x12345678UL);
    (void)tg_mtproto_tl_write_u32(w, 2225UL);
    (void)tg_write_string(w, (flags & 128UL) != 0UL ? "see this" : "");
    (void)tg_mtproto_tl_write_u32(w, media_ctor);
    (void)tg_mtproto_tl_write_u32(w, media_flags);
    if (media_ctor == 0x52d8ccd9UL) {
        /* document#8fd4c4d8: a file "a.lha" of 1024 bytes, no thumbs */
        (void)tg_mtproto_tl_write_u32(w, 0x8fd4c4d8UL);
        (void)tg_mtproto_tl_write_u32(w, 0UL);
        (void)tg_mtproto_tl_write_u64(w, 0UL, 0x4444UL);
        (void)tg_mtproto_tl_write_u64(w, 0UL, 0x5555UL);
        (void)tg_mtproto_tl_write_bytes(w, (const unsigned char *)"ref", 3UL);
        (void)tg_mtproto_tl_write_u32(w, 2225UL);
        (void)tg_write_string(w, "application/x-lha");
        (void)tg_mtproto_tl_write_u64(w, 0UL, 1024UL);
        (void)tg_mtproto_tl_write_u32(w, 4UL); /* dc_id */
        (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 1UL);
        (void)tg_mtproto_tl_write_u32(w, 0x15590068UL); /* the file's name */
        (void)tg_write_string(w, "a.lha");
        if ((media_flags & 1024UL) != 0UL) {
            (void)tg_mtproto_tl_write_u32(w, 7UL); /* video_timestamp */
        }
    }
    if ((media_flags & 4UL) != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, 60UL); /* ttl_seconds */
    }
    if ((flags & 64UL) != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, 0x48a30254UL); /* a keyboard */
        (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 0UL);
    }
    if ((flags & 128UL) != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 1UL);
        (void)tg_mtproto_tl_write_u32(w, 0xbd610bc9UL); /* bold "this" */
        (void)tg_mtproto_tl_write_u32(w, 4UL);
        (void)tg_mtproto_tl_write_u32(w, 4UL);
    }
    if ((flags & (1UL << 10)) != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, 30UL); /* views */
        (void)tg_mtproto_tl_write_u32(w, 2UL);  /* forwards */
    }
    if ((flags & (1UL << 23)) != 0UL) {
        /* messageReplies: comments of a channel, one recent replier */
        (void)tg_mtproto_tl_write_u32(w, 0x83d60fc2UL);
        (void)tg_mtproto_tl_write_u32(w, 1UL | 2UL | 4UL | 8UL);
        (void)tg_mtproto_tl_write_u32(w, 5UL);
        (void)tg_mtproto_tl_write_u32(w, 77UL);
        (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 1UL);
        (void)tg_mtproto_tl_write_u32(w, TG_PEER_USER_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u64(w, 0UL, 0x99UL);
        (void)tg_mtproto_tl_write_u64(w, 0UL, 0x1234UL); /* channel_id */
        (void)tg_mtproto_tl_write_u32(w, 9UL);            /* max_id */
        (void)tg_mtproto_tl_write_u32(w, 8UL);            /* read_max_id */
    }
    if ((flags & (1UL << 15)) != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, 2300UL); /* edit_date */
    }
    if ((flags & (1UL << 16)) != 0UL) {
        (void)tg_write_string(w, "the author");
    }
    if ((flags & (1UL << 17)) != 0UL) {
        (void)tg_mtproto_tl_write_u64(w, 0xabcdUL, album_lo);
    }
}

/* The album a message belongs to stands behind its media and whatever
   else the message carries before it: it is read behind a photo and a
   file, through every field that can stand in between, a keyboard among
   them, and never from a message whose media is not read whole, or from
   one that announces none. */
static int tg_album_id_self_test(void)
{
    static unsigned char rpc[1536];
    static tg_mtproto_message_text_list list;
    tg_mtproto_tl_writer w;
    const unsigned long all = 512UL | 128UL | (1UL << 10) | (1UL << 23) |
                              (1UL << 15) | (1UL << 16) | (1UL << 17);

    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 7UL);
    /* a bare photo, part of album 0x71 */
    tg_album_test_message(&w, 2007UL, 512UL | (1UL << 17), 0x695150d7UL, 0UL,
                          0x71UL);
    /* everything that can stand before the id, and a ttl in the media */
    tg_album_test_message(&w, 2006UL, all, 0x695150d7UL, 4UL, 0x72UL);
    /* a file, with its timestamp and its ttl */
    tg_album_test_message(&w, 2005UL, 512UL | (1UL << 17), 0x52d8ccd9UL,
                          1UL | 4UL | 1024UL, 0x73UL);
    /* a keyboard, which is read through to the id behind it */
    tg_album_test_message(&w, 2004UL, 512UL | 64UL | (1UL << 17),
                          0x695150d7UL, 0UL, 0x74UL);
    /* a media that is not read (a geo point): no id is looked for */
    tg_album_test_message(&w, 2003UL, 512UL | (1UL << 17), 0x56e0d474UL, 0UL,
                          0x75UL);
    /* a photo that announces no album */
    tg_album_test_message(&w, 2002UL, 512UL | (1UL << 10), 0x695150d7UL, 0UL,
                          0x76UL);
    /* a file with other versions of itself: not walked, so no id */
    tg_album_test_message(&w, 2001UL, 512UL | (1UL << 17), 0x52d8ccd9UL,
                          1UL | 32UL, 0x77UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    if (tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           rpc, w.length, &list) !=
            TG_MTPROTO_TL_OK ||
        list.count != 7UL) {
        printf("login self-test: the album messages do not parse (%lu)\n",
               list.count);
        return 2;
    }
    if (list.messages[0].grouped_id_hi != 0xabcdUL ||
        list.messages[0].grouped_id_lo != 0x71UL) {
        puts("login self-test: a photo's album is not read");
        return 2;
    }
    if (list.messages[1].grouped_id_hi != 0xabcdUL ||
        list.messages[1].grouped_id_lo != 0x72UL ||
        strcmp(list.messages[1].text, "see \034this\034") != 0) {
        puts("login self-test: the album behind every other field is lost");
        return 2;
    }
#if !defined(TG_NO_GUI)
    /* ...and on the way its replies record says that it takes comments,
       and that it has five; a post without one takes none */
    if (list.messages[1].has_comments != 1U ||
        list.messages[1].comments != 5UL ||
        list.messages[0].has_comments != 0U) {
        puts("login self-test: the comments of a post behind a media");
        return 2;
    }
#endif
    if (list.messages[2].grouped_id_hi != 0xabcdUL ||
        list.messages[2].grouped_id_lo != 0x73UL ||
        !list.messages[2].document.has_document) {
        puts("login self-test: a file's album is not read");
        return 2;
    }
    if (list.messages[3].grouped_id_hi != 0xabcdUL ||
        list.messages[3].grouped_id_lo != 0x74UL ||
        list.messages[3].button_count != 0U) {
        puts("login self-test: the album behind a keyboard is not read");
        return 2;
    }
    if (list.messages[4].grouped_id_lo != 0UL ||
        list.messages[5].grouped_id_lo != 0UL ||
        list.messages[5].grouped_id_hi != 0UL ||
        list.messages[6].grouped_id_lo != 0UL) {
        puts("login self-test: an album was read where none can be told");
        return 2;
    }
    return 0;
}

/* A text message in channel 0x1234 with a reply header: hflags as the
   header has them, reply_to_msg_id and reply_to_top_id when non-zero. */
static void tg_topic_test_message(tg_mtproto_tl_writer *w, unsigned long id,
                                  unsigned long hflags, unsigned long reply_to,
                                  unsigned long top)
{
    (void)tg_mtproto_tl_write_u32(w, TG_MESSAGE_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, hflags != 0UL ? 8UL : 0UL);
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    (void)tg_mtproto_tl_write_u32(w, id);
    (void)tg_mtproto_tl_write_u32(w, TG_PEER_CHANNEL_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u64(w, 0UL, 0x1234UL);
    if (hflags != 0UL) {
        (void)tg_mtproto_tl_write_u32(w, TG_MESSAGE_REPLY_HEADER_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, hflags);
        if ((hflags & 16UL) != 0UL) {
            (void)tg_mtproto_tl_write_u32(w, reply_to);
        }
        if ((hflags & 1UL) != 0UL) { /* reply_to_peer_id: another chat */
            (void)tg_mtproto_tl_write_u32(w, TG_PEER_CHANNEL_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u64(w, 0UL, 0x9999UL);
        }
        if ((hflags & 2UL) != 0UL) {
            (void)tg_mtproto_tl_write_u32(w, top);
        }
    }
    (void)tg_mtproto_tl_write_u32(w, 2225UL);
    (void)tg_write_string(w, "hi");
}

/* A forumTopic as the server writes it: no emoji, from a user, default
   notify settings, and the draft given (0 = none; 1 = a reply with styles,
   which this reader walks; 2 = a draft with a media, which it does not). */
static void tg_topic_test_topic(tg_mtproto_tl_writer *w, unsigned long id,
                                unsigned long flags, const char *title,
                                unsigned long unread, int draft)
{
    (void)tg_mtproto_tl_write_u32(w, TG_FORUM_TOPIC_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, flags | (draft != 0 ? 16UL : 0UL));
    (void)tg_mtproto_tl_write_u32(w, id);
    (void)tg_mtproto_tl_write_u32(w, 2000UL + id);
    (void)tg_write_string(w, title);
    (void)tg_mtproto_tl_write_u32(w, 0x6fb9f0UL);
    (void)tg_mtproto_tl_write_u32(w, 900UL + id); /* top_message */
    (void)tg_mtproto_tl_write_u32(w, 800UL + id); /* read_inbox_max_id */
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    (void)tg_mtproto_tl_write_u32(w, unread);
    (void)tg_mtproto_tl_write_u32(w, 1UL); /* mentions */
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    (void)tg_mtproto_tl_write_u32(w, TG_PEER_USER_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u64(w, 0UL, 0x77UL);
    (void)tg_mtproto_tl_write_u32(w, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    if (draft == 1) {
        (void)tg_mtproto_tl_write_u32(w, TG_DRAFT_MESSAGE_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 8UL | 16UL);
        (void)tg_mtproto_tl_write_u32(w, TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 1UL);
        (void)tg_mtproto_tl_write_u32(w, 905UL);
        (void)tg_mtproto_tl_write_u32(w, id);
        (void)tg_write_string(w, "half");
        (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 1UL);
        (void)tg_mtproto_tl_write_u32(w, 0xbd610bc9UL);
        (void)tg_mtproto_tl_write_u32(w, 0UL);
        (void)tg_mtproto_tl_write_u32(w, 4UL);
        (void)tg_mtproto_tl_write_u32(w, 2300UL); /* date */
    } else if (draft == 2) {
        /* styles (a vector the resync must not take for the messages) and
           a media */
        (void)tg_mtproto_tl_write_u32(w, TG_DRAFT_MESSAGE_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 8UL | 32UL);
        (void)tg_write_string(w, "pic");
        (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(w, 1UL);
        (void)tg_mtproto_tl_write_u32(w, 0xbd610bc9UL);
        (void)tg_mtproto_tl_write_u32(w, 0UL);
        (void)tg_mtproto_tl_write_u32(w, 3UL);
        (void)tg_mtproto_tl_write_u32(w, 0x9664f57fUL); /* inputMediaEmpty */
        (void)tg_mtproto_tl_write_u32(w, 2300UL);
    }
}

/* Topics of a forum: the requests on the wire, the topic list, which topic
   a message is in, and which channels are forums. */
/* The Archive's own entry among the dialogs is read whole, to its last
   byte: its flags, the folder (with a photo or without), its peer and the
   five numbers, of which the unread chats, muted and not, are kept. */
static int tg_dialog_folder_self_test(void)
{
    unsigned char body[160];
    tg_mtproto_tl_writer w;
    tg_mtproto_tl_reader reader;
    tg_mtproto_dialog_peer peer;
    tg_mtproto_peer_notify_settings notify;
    unsigned long serial;
    unsigned long muted;
    unsigned long unmuted;
    int with_photo;
    int k;

    for (with_photo = 0; with_photo < 2; ++with_photo) {
        serial = tg_mtproto_archive_unread(0, 0);
        tg_mtproto_tl_writer_init(&w, body, sizeof(body));
        (void)tg_mtproto_tl_write_u32(&w, TG_DIALOG_FOLDER_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 4UL); /* pinned */
        (void)tg_mtproto_tl_write_u32(&w, TG_FOLDER_CONSTRUCTOR);
        /* the three bits that carry no data are all set */
        (void)tg_mtproto_tl_write_u32(&w, with_photo ? (8UL | 7UL) : 7UL);
        (void)tg_mtproto_tl_write_u32(&w, 1UL); /* id */
        (void)tg_write_string(&w, "Archived Chats");
        if (with_photo) {
            (void)tg_mtproto_tl_write_u32(&w, TG_CHAT_PHOTO_EMPTY_CONSTRUCTOR);
        }
        (void)tg_mtproto_tl_write_u32(&w, TG_PEER_USER_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 77UL);
        for (k = 0; k < 5; ++k) {
            (void)tg_mtproto_tl_write_u32(&w, (unsigned long)(k + 1));
        }
        tg_mtproto_tl_reader_init(&reader, body, w.length);
        memset(&peer, 0, sizeof(peer));
        if (tg_read_dialog_peer(&reader, &peer, &notify) !=
                TG_MTPROTO_TL_OK ||
            reader.offset != w.length || peer.peer_constructor != 0UL) {
            printf("login self-test: the Archive's entry is not read whole "
                   "(photo %d: stopped at %lu of %lu)\n", with_photo,
                   reader.offset, w.length);
            return 2;
        }
        /* top message 1, then 2 muted and 3 unmuted chats unread */
        if (tg_mtproto_archive_unread(&muted, &unmuted) != serial + 1UL ||
            muted != 2UL || unmuted != 3UL) {
            puts("login self-test: the Archive's unread chats are not kept");
            return 2;
        }
    }
    return 0;
}

/* The answer of getPinnedDialogs, messages.peerDialogs, reads as a chat
   list like a page of getDialogs: its dialogs become the cache's chats and
   the updates state after the users is no trouble. */
static int tg_peer_dialogs_cache_self_test(void)
{
    unsigned char body[256];
    tg_mtproto_tl_writer w;
    tg_mtproto_peer_cache *cache;
    int k;
    int ok;

    tg_mtproto_tl_writer_init(&w, body, sizeof(body));
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 2UL);
    for (k = 0; k < 2; ++k) {
        (void)tg_mtproto_tl_write_u32(&w, TG_DIALOG_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 4UL); /* pinned */
        (void)tg_mtproto_tl_write_u32(&w, k == 0 ? TG_PEER_USER_CONSTRUCTOR
                                                 : TG_PEER_CHAT_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, k == 0 ? 0x12345678UL
                                                      : 0x87654321UL);
        (void)tg_mtproto_tl_write_u32(&w, 11UL); /* top_message */
        (void)tg_mtproto_tl_write_u32(&w, 9UL);
        (void)tg_mtproto_tl_write_u32(&w, 10UL);
        (void)tg_mtproto_tl_write_u32(&w, 3UL);  /* unread_count */
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        (void)tg_mtproto_tl_write_u32(&w, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
    }
    for (k = 0; k < 3; ++k) { /* messages, chats, users */
        (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
    }
    /* updates.state#a56c2a3e pts qts date seq unread_count */
    (void)tg_mtproto_tl_write_u32(&w, 0xa56c2a3eUL);
    for (k = 0; k < 5; ++k) {
        (void)tg_mtproto_tl_write_u32(&w, (unsigned long)(k + 100));
    }
    cache = (tg_mtproto_peer_cache *)malloc(sizeof(*cache));
    if (cache == 0) {
        return 0; /* no memory for the test is no fault of the reader */
    }
    ok = tg_mtproto_parse_dialog_peer_cache(
             TG_MESSAGES_PEER_DIALOGS_CONSTRUCTOR, body, w.length, cache) ==
             TG_MTPROTO_TL_OK &&
         cache->count == 2UL && cache->total_dialog_count == 2UL &&
         cache->entries[0].from_dialog && cache->entries[1].from_dialog &&
         cache->entries[0].id_lo == 0x12345678UL &&
         cache->entries[1].peer_constructor == TG_PEER_CHAT_CONSTRUCTOR &&
         cache->entries[1].id_lo == 0x87654321UL &&
         cache->entries[1].unread_count == 3UL &&
         /* any other answer is still refused */
         tg_mtproto_parse_dialog_peer_cache(
             TG_MESSAGES_GET_PEER_DIALOGS_CONSTRUCTOR, body, w.length,
             cache) != TG_MTPROTO_TL_OK;
    free(cache);
    if (!ok) {
        puts("login self-test: the pinned chats' answer does not read as "
             "a chat list");
        return 2;
    }
    return 0;
}

static int tg_forum_self_test(void)
{
    static unsigned char rpc[1536];
    static tg_mtproto_message_text_list list;
    static tg_mtproto_forum_topic_list topics;
    static tg_mtproto_peer_cache cache;
    static const unsigned char want_topics[] = {
        0xd1U, 0x60U, 0xe5U, 0x0dU, 0U, 0U, 0U, 0U,
        0x28U, 0xecU, 0x5aU, 0xf3U
    };
    static const unsigned char want_reply_to[] = {
        0x10U, 0xbeU, 0x9fU, 0x86U, 0U, 0U, 0U, 0U, 40U, 0U, 0U, 0U,
        2U, 'o', 'k', 0U
    };
    tg_mtproto_tl_writer w;
    unsigned long vec;

    /* channels.getForumTopics: flags 0, the channel, three zero offsets,
       the limit */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_channels_get_forum_topics(&w, 0UL, 0x1234UL, 0UL,
                                                   0x5678UL, 30UL) !=
            TG_MTPROTO_TL_OK ||
        w.length != 44UL || memcmp(rpc, want_topics, sizeof(want_topics)) != 0 ||
        tg_read_u32_le(rpc + 40) != 30UL || tg_read_u32_le(rpc + 28) != 0UL) {
        puts("login self-test: channels.getForumTopics layout");
        return 2;
    }
    /* channels.createForumTopic: flags 0, the channel, the title, the
       random id; and an empty title is refused */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_channels_create_forum_topic(
            &w, 0UL, 0x1234UL, 0UL, 0x5678UL, "Tre", 0x11UL, 0x22UL) !=
            TG_MTPROTO_TL_OK ||
        w.length != 40UL || tg_read_u32_le(rpc) != 0xf40c0224UL ||
        tg_read_u32_le(rpc + 4) != 0UL ||
        tg_read_u32_le(rpc + 8) != TG_INPUT_CHANNEL_CONSTRUCTOR ||
        tg_read_u32_le(rpc + 12) != 0x1234UL ||
        tg_read_u32_le(rpc + 20) != 0x5678UL || rpc[28] != 3U ||
        memcmp(rpc + 29, "Tre", 3U) != 0 ||
        tg_read_u32_le(rpc + 32) != 0x22UL ||
        tg_read_u32_le(rpc + 36) != 0x11UL) {
        puts("login self-test: channels.createForumTopic layout");
        return 2;
    }
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_channels_create_forum_topic(
            &w, 0UL, 0x1234UL, 0UL, 0x5678UL, "", 1UL, 2UL) ==
        TG_MTPROTO_TL_OK) {
        puts("login self-test: a topic without a name was built");
        return 2;
    }
    /* channels.editForumTopic: a new name (flags.0), then closing only
       (flags.2, boolTrue), then reopening (boolFalse) */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_channels_edit_forum_topic(
            &w, 0UL, 0x1234UL, 0UL, 0x5678UL, 77UL, "Nuovo", -1) !=
            TG_MTPROTO_TL_OK ||
        w.length != 40UL || tg_read_u32_le(rpc) != 0xf4dfa185UL ||
        tg_read_u32_le(rpc + 4) != 1UL ||
        tg_read_u32_le(rpc + 28) != 77UL || rpc[32] != 5U ||
        memcmp(rpc + 33, "Nuovo", 5U) != 0) {
        puts("login self-test: channels.editForumTopic rename layout");
        return 2;
    }
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_channels_edit_forum_topic(
            &w, 0UL, 0x1234UL, 0UL, 0x5678UL, 77UL, 0, 1) !=
            TG_MTPROTO_TL_OK ||
        w.length != 36UL || tg_read_u32_le(rpc + 4) != 4UL ||
        tg_read_u32_le(rpc + 32) != 0x997275b5UL) {
        puts("login self-test: channels.editForumTopic close layout");
        return 2;
    }
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_channels_edit_forum_topic(
            &w, 0UL, 0x1234UL, 0UL, 0x5678UL, 77UL, 0, 0) !=
            TG_MTPROTO_TL_OK ||
        tg_read_u32_le(rpc + 32) != 0xbc799737UL ||
        tg_mtproto_build_channels_edit_forum_topic(
            &w, 0UL, 0x1234UL, 0UL, 0x5678UL, 77UL, 0, -1) ==
            TG_MTPROTO_TL_OK) {
        puts("login self-test: channels.editForumTopic reopen layout");
        return 2;
    }
    /* messages.getReplies: the topic, then getHistory's fields */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_get_replies_peer_at(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            40UL, 900UL, -5L, 20UL) != TG_MTPROTO_TL_OK ||
        w.length != 60UL || tg_read_u32_le(rpc) != 0x22ddd30cUL ||
        tg_read_u32_le(rpc + 4) != TG_INPUT_PEER_CHANNEL_CONSTRUCTOR ||
        tg_read_u32_le(rpc + 24) != 40UL || tg_read_u32_le(rpc + 28) != 900UL ||
        tg_read_u32_le(rpc + 32) != 0UL ||
        tg_read_u32_le(rpc + 36) != 0xfffffffbUL ||
        tg_read_u32_le(rpc + 40) != 20UL) {
        puts("login self-test: messages.getReplies layout");
        return 2;
    }
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_get_replies_peer_at(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            0UL, 0UL, 0L, 20UL) == TG_MTPROTO_TL_OK) {
        puts("login self-test: getReplies without a topic was built");
        return 2;
    }
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_read_discussion(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            40UL, 977UL) != TG_MTPROTO_TL_OK ||
        w.length != 32UL || tg_read_u32_le(rpc) != 0xf731a9f4UL ||
        tg_read_u32_le(rpc + 24) != 40UL || tg_read_u32_le(rpc + 28) != 977UL) {
        puts("login self-test: messages.readDiscussion layout");
        return 2;
    }
    /* messages.search inside a topic: flags.1 and top_msg_id after q */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_search_peer_topic(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            "ok", 0UL, 20UL, 40UL) != TG_MTPROTO_TL_OK ||
        tg_read_u32_le(rpc + 4) != 2UL || tg_read_u32_le(rpc + 32) != 40UL ||
        tg_read_u32_le(rpc + 36) != TG_INPUT_MESSAGES_FILTER_EMPTY_CONSTRUCTOR) {
        puts("login self-test: messages.search in a topic layout");
        return 2;
    }
    /* a text sent into topic 40: reply_to names it; a reply in it names
       the message, and the topic in top_msg_id; General sends as no
       topic */
    tg_mtproto_send_set_topic(40UL);
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_send_peer(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            "ok", 0UL, 1UL, 2UL) != TG_MTPROTO_TL_OK ||
        (tg_read_u32_le(rpc + 4) & 1UL) == 0UL ||
        memcmp(rpc + 28, want_reply_to, sizeof(want_reply_to)) != 0) {
        tg_mtproto_send_set_topic(0UL);
        puts("login self-test: a text into a topic layout");
        return 2;
    }
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_send_peer(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            "ok", 905UL, 1UL, 2UL) != TG_MTPROTO_TL_OK ||
        tg_read_u32_le(rpc + 32) != 1UL || tg_read_u32_le(rpc + 36) != 905UL ||
        tg_read_u32_le(rpc + 40) != 40UL) {
        tg_mtproto_send_set_topic(0UL);
        puts("login self-test: a reply inside a topic layout");
        return 2;
    }
    /* a file into the topic: sendMedia flags.0 and reply_to after the peer */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_send_media_document(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            0UL, 9UL, 1UL, "a.lha", "application/x-lha", "", 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        tg_read_u32_le(rpc + 4) != 1UL ||
        tg_read_u32_le(rpc + 28) != TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR ||
        tg_read_u32_le(rpc + 32) != 0UL || tg_read_u32_le(rpc + 36) != 40UL ||
        tg_read_u32_le(rpc + 40) != 0x037c9330UL) {
        tg_mtproto_send_set_topic(0UL);
        puts("login self-test: a file into a topic layout");
        return 2;
    }
    tg_mtproto_send_set_topic(TG_MTPROTO_TOPIC_GENERAL);
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_send_peer(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            "ok", 0UL, 1UL, 2UL) != TG_MTPROTO_TL_OK ||
        (tg_read_u32_le(rpc + 4) & 1UL) != 0UL ||
        tg_read_u32_le(rpc + 28) != 0x006b6f02UL) {
        tg_mtproto_send_set_topic(0UL);
        puts("login self-test: General sent with a reply header");
        return 2;
    }
    tg_mtproto_send_set_topic(0UL);
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    if (tg_mtproto_build_messages_send_media_document(
            &w, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x1234UL, 0UL, 0x5678UL, 1,
            0UL, 9UL, 1UL, "a.lha", "application/x-lha", "", 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        tg_read_u32_le(rpc + 4) != 0UL ||
        tg_read_u32_le(rpc + 28) != 0x037c9330UL) {
        puts("login self-test: a file outside topics changed");
        return 2;
    }

    /* the topic of each message, and no reply for one that names it */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 5UL);
    /* a reply to a message of another chat: no topic of this one */
    tg_topic_test_message(&w, 505UL, 8UL | 16UL | 1UL, 77UL, 0UL);
    tg_topic_test_message(&w, 504UL, 8UL | 16UL | 2UL, 501UL, 40UL);
    tg_topic_test_message(&w, 503UL, 16UL, 7UL, 0UL);
    tg_topic_test_message(&w, 502UL, 0UL, 0UL, 0UL);
    tg_topic_test_message(&w, 501UL, 8UL | 16UL, 40UL, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    if (tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           rpc, w.length, &list) !=
            TG_MTPROTO_TL_OK ||
        list.count != 5UL) {
        printf("login self-test: topic messages do not parse (%lu)\n",
               list.count);
        return 2;
    }
    if (list.messages[0].topic_id != 0UL ||
        list.messages[0].reply_to_msg_id != 77UL ||
        !list.messages[0].has_reply) {
        puts("login self-test: a reply to another chat read as a topic");
        return 2;
    }
    if (list.messages[1].topic_id != 40UL ||
        list.messages[1].reply_to_msg_id != 501UL ||
        !list.messages[1].has_reply) {
        puts("login self-test: a reply inside a topic is lost");
        return 2;
    }
    if (list.messages[2].topic_id != 0UL ||
        list.messages[2].reply_to_msg_id != 7UL ||
        !list.messages[2].has_reply || list.messages[3].topic_id != 0UL ||
        list.messages[3].has_reply) {
        puts("login self-test: a message outside topics changed");
        return 2;
    }
    if (list.messages[4].topic_id != 40UL ||
        list.messages[4].reply_to_msg_id != 0UL ||
        list.messages[4].has_reply) {
        puts("login self-test: a topic's message reads as a reply");
        return 2;
    }

    /* the topic list: General (hidden), a deleted one, News with a draft
       the reader walks, Games with one it does not, then the messages */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, 4UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 4UL);
    tg_topic_test_topic(&w, 1UL, 64UL, "General", 0UL, 0);
    (void)tg_mtproto_tl_write_u32(&w, TG_FORUM_TOPIC_DELETED_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 33UL);
    tg_topic_test_topic(&w, 40UL, 8UL, "News", 3UL, 1);
    tg_topic_test_topic(&w, 41UL, 4UL, "Games", 5UL, 2);
    vec = w.length;
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 1UL);
    tg_topic_test_message(&w, 941UL, 8UL | 16UL, 41UL, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, 77UL); /* pts */
    if (tg_mtproto_parse_forum_topics(TG_MESSAGES_FORUM_TOPICS_CONSTRUCTOR, rpc,
                                      w.length, &topics) != TG_MTPROTO_TL_OK ||
        topics.count != 3UL || topics.total != 4UL) {
        printf("login self-test: the topic list does not parse (%lu)\n",
               topics.count);
        return 2;
    }
    if (topics.topics[0].id != 1UL || !topics.topics[0].hidden ||
        strcmp(topics.topics[0].title, "General") != 0 ||
        topics.topics[1].id != 40UL || !topics.topics[1].pinned ||
        topics.topics[1].closed || topics.topics[1].unread_count != 3UL ||
        topics.topics[1].top_message != 940UL ||
        topics.topics[1].icon_color != 0x6fb9f0UL ||
        strcmp(topics.topics[1].title, "News") != 0 ||
        topics.topics[2].id != 41UL || topics.topics[2].unread_count != 5UL ||
        !topics.topics[2].closed || topics.topics[2].pinned ||
        topics.topics[2].read_inbox_max_id != 841UL ||
        topics.topics[2].unread_mentions != 1UL) {
        puts("login self-test: a topic's fields are wrong");
        return 2;
    }
    if (topics.messages_offset != vec) {
        printf("login self-test: the topics' messages at %lu, not %lu\n",
               topics.messages_offset, vec);
        return 2;
    }
    if (tg_mtproto_parse_message_text_list(
            TG_MESSAGES_MESSAGES_CONSTRUCTOR, rpc + topics.messages_offset,
            w.length - topics.messages_offset, &list) != TG_MTPROTO_TL_OK ||
        list.count != 1UL || list.messages[0].id != 941UL ||
        list.messages[0].topic_id != 41UL) {
        puts("login self-test: the topics' newest messages are lost");
        return 2;
    }
    if (tg_mtproto_parse_forum_topics(TG_MESSAGES_MESSAGES_CONSTRUCTOR, rpc,
                                      w.length, &topics) == TG_MTPROTO_TL_OK) {
        puts("login self-test: another reply read as topics");
        return 2;
    }

    /* channel#fe685355 forum:flags.30, as any reply's chats bring it; a
       min channel does not say no */
    {
        static const unsigned long kinds[4][2] = {
            { (1UL << 30) | (1UL << 13), 1UL }, /* a forum */
            { (1UL << 13) | (1UL << 12), 1UL }, /* min: still one */
            { (1UL << 13), 0UL },               /* turned off */
            { (1UL << 30) | (1UL << 13) | (1UL << 12), 1UL } /* min, on */
        };
        int k;

        for (k = 0; k < 4; ++k) {
            tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 1UL);
            (void)tg_mtproto_tl_write_u32(&w, TG_CHANNEL_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, kinds[k][0]);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x7e57UL);
            (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x5678UL);
            (void)tg_write_string(&w, "Forum");
            (void)tg_mtproto_tl_write_u32(&w, 0x37c1011cUL); /* no photo */
            (void)tg_mtproto_tl_write_u32(&w, 2225UL);
            (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
            (void)tg_mtproto_tl_write_u32(&w, 0UL);
            memset(&cache, 0, sizeof(cache));
            cache.collect_all = 1;
            tg_mtproto_parse_message_peers(rpc, w.length, &cache);
            if (tg_mtproto_channel_is_forum(0UL, 0x7e57UL) !=
                (int)kinds[k][1]) {
                printf("login self-test: forum flag, case %d\n", k);
                tg_mtproto_channel_note_forum(0UL, 0x7e57UL, 0);
                return 2;
            }
        }
        tg_mtproto_channel_note_forum(0UL, 0x7e57UL, 0);
        if (tg_mtproto_channel_is_forum(0UL, 0x7e57UL)) {
            puts("login self-test: a forum stays after it is turned off");
            return 2;
        }
    }

    /* Since when this account is in a channel, behind a photo with its
       thumb and a username, and whether it has left it. */
    {
        unsigned long date = 7UL;
        int left = 7;

        tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
        (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 2UL);
        (void)tg_mtproto_tl_write_u32(&w, TG_CHANNEL_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, (1UL << 13) | (1UL << 6));
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x7e57UL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x5678UL);
        (void)tg_write_string(&w, "Forum");
        (void)tg_write_string(&w, "forum");
        (void)tg_mtproto_tl_write_u32(&w, TG_CHAT_PHOTO_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 2UL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x9UL);
        (void)tg_mtproto_tl_write_bytes(&w, (const unsigned char *)"ab", 2UL);
        (void)tg_mtproto_tl_write_u32(&w, 4UL);
        (void)tg_mtproto_tl_write_u32(&w, 1700UL);
        /* a second one, left, with no photo */
        (void)tg_mtproto_tl_write_u32(&w, TG_CHANNEL_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, (1UL << 13) | 4UL);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x7e58UL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x5678UL);
        (void)tg_write_string(&w, "Other");
        (void)tg_mtproto_tl_write_u32(&w, TG_CHAT_PHOTO_EMPTY_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 900UL);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        /* a third whose photo is of a kind not known here: what follows
           it cannot be told for a date */
        (void)tg_mtproto_tl_write_u32(&w, TG_CHANNEL_CONSTRUCTOR);
        (void)tg_mtproto_tl_write_u32(&w, 1UL << 13);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x7e5aUL);
        (void)tg_mtproto_tl_write_u64(&w, 0UL, 0x5678UL);
        (void)tg_write_string(&w, "Odd");
        (void)tg_mtproto_tl_write_u32(&w, 0x0badf00dUL);
        (void)tg_mtproto_tl_write_u32(&w, 4242UL);
        (void)tg_mtproto_tl_write_u32(&w, 0UL);
        if (!tg_mtproto_find_channel_joined(rpc, w.length, 0UL, 0x7e57UL,
                                            &date, &left) ||
            date != 1700UL || left != 0) {
            printf("login self-test: a channel's join date (%lu, %d)\n", date,
                   left);
            return 2;
        }
        if (!tg_mtproto_find_channel_joined(rpc, w.length, 0UL, 0x7e58UL,
                                            &date, &left) ||
            date != 900UL || left != 1) {
            printf("login self-test: a left channel (%lu, %d)\n", date, left);
            return 2;
        }
        if (tg_mtproto_find_channel_joined(rpc, w.length, 0UL, 0x7e59UL,
                                           &date, &left) ||
            date != 0UL || left != 0) {
            puts("login self-test: a channel that is not there was found");
            return 2;
        }
        if (tg_mtproto_find_channel_joined(rpc, w.length, 0UL, 0x7e5aUL,
                                           &date, &left) ||
            date != 0UL || left != 0) {
            puts("login self-test: a date read behind an unknown photo");
            return 2;
        }
    }

    /* A topic never read counts as unread whole only when it was opened
       after this account joined, in a group it is still in. */
    {
        tg_mtproto_forum_topic t;

        memset(&t, 0, sizeof(t));
        t.id = 896UL;
        t.date = 2000UL;
        t.top_message = 898UL;
        if (!tg_mtproto_topic_all_unread(&t, 1500UL, 0) ||
            !tg_mtproto_topic_all_unread(&t, 2000UL, 0) ||
            tg_mtproto_topic_all_unread(&t, 2500UL, 0) || /* joined later */
            tg_mtproto_topic_all_unread(&t, 1500UL, 1) || /* not in it */
            tg_mtproto_topic_all_unread(&t, 0UL, 0) ||    /* not known */
            tg_mtproto_topic_all_unread(0, 1500UL, 0)) {
            puts("login self-test: a never-read topic and the join date");
            return 2;
        }
        t.read_inbox_max_id = 897UL;
        if (tg_mtproto_topic_all_unread(&t, 1500UL, 0)) {
            puts("login self-test: a topic read before counts whole");
            return 2;
        }
        t.read_inbox_max_id = 0UL;
        t.unread_count = 2UL; /* Telegram does count: its number stands */
        if (tg_mtproto_topic_all_unread(&t, 1500UL, 0)) {
            puts("login self-test: a counted topic is counted again");
            return 2;
        }
        t.unread_count = 0UL;
        t.top_message = 0UL;
        if (tg_mtproto_topic_all_unread(&t, 1500UL, 0)) {
            puts("login self-test: an empty topic counts as unread");
            return 2;
        }
        t.top_message = 898UL;
        t.id = TG_MTPROTO_TOPIC_GENERAL;
        if (tg_mtproto_topic_all_unread(&t, 1500UL, 0)) {
            puts("login self-test: General counts whole");
            return 2;
        }
    }
    /* my:flags.1 of a topic */
    tg_mtproto_tl_writer_init(&w, rpc, sizeof(rpc));
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, 2UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 2UL);
    tg_topic_test_topic(&w, 50UL, 2UL, "Mine", 0UL, 0);
    tg_topic_test_topic(&w, 51UL, 0UL, "Theirs", 0UL, 0);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    if (tg_mtproto_parse_forum_topics(TG_MESSAGES_FORUM_TOPICS_CONSTRUCTOR, rpc,
                                      w.length, &topics) != TG_MTPROTO_TL_OK ||
        topics.count != 2UL || !topics.topics[0].mine ||
        topics.topics[1].mine) {
        puts("login self-test: whose topic it is");
        return 2;
    }
    return 0;
}

static int tg_entity_marker_self_test(void)
{
    tg_msg_entity e[2];

    memset(e, 0, sizeof(e));
    /* Typed punctuation stays literal; reserved bytes keep their positions
       as spaces, even inside a real entity span. */
    if (!tg_entity_marker_case("* _ ` ~\n\t", e, 0, "* _ ` ~\n\t") ||
        !tg_entity_marker_case("\034a\035b\036c\037d", e, 0,
                               " a b c d")) {
        puts("login self-test: typed text became a style marker");
        return 2;
    }
    e[0].type = TG_MSG_ENT_STRIKE;
    e[0].off = 1UL;
    e[0].len = 3UL;
    if (!tg_entity_marker_case("\034a\035b\036c\037d", e, 1,
                               " \037a b\037 c d")) {
        puts("login self-test: typed marker changed an entity offset");
        return 2;
    }

    /* Two non-overlapping spans, plain ASCII. */
    e[0].type = TG_MSG_ENT_BOLD;
    e[0].off = 0UL;
    e[0].len = 5UL;
    e[1].type = TG_MSG_ENT_ITALIC;
    e[1].off = 6UL;
    e[1].len = 5UL;
    if (!tg_entity_marker_case("group reply", e, 2, "\034group\034 \035reply\035")) {
        return 2;
    }
    /* Inline code marker. */
    e[0].type = TG_MSG_ENT_CODE;
    e[0].off = 0UL;
    e[0].len = 4UL;
    if (!tg_entity_marker_case("code here", e, 1, "\036code\036 here")) {
        return 2;
    }
    /* UTF-16 offset 1 sits AFTER a 2-byte UTF-8 char (U+00E9 'e-acute'); the
       bold span must land on 'b', not be byte-mapped to mid-sequence. */
    e[0].type = TG_MSG_ENT_BOLD;
    e[0].off = 1UL;
    e[0].len = 1UL;
    if (!tg_entity_marker_case("\xC3\xA9" "b", e, 1, "\xC3\xA9" "\034b\034")) {
        return 2;
    }
    /* An astral emoji (U+1F600) is 2 UTF-16 units; the span on the next char
       must start at offset 2, not 1. */
    e[0].type = TG_MSG_ENT_BOLD;
    e[0].off = 2UL;
    e[0].len = 1UL;
    if (!tg_entity_marker_case("\xF0\x9F\x98\x80" "X", e, 1,
                               "\xF0\x9F\x98\x80" "\034X\034")) {
        return 2;
    }
    /* A spoiler, and the bytes of the newer marks typed as text. */
    e[0].type = TG_MSG_ENT_SPOILER;
    e[0].off = 2UL;
    e[0].len = 3UL;
    if (!tg_entity_marker_case("a hid b", e, 1, "a \032hid\032 b") ||
        !tg_entity_marker_case("x\030y\031z\032w", e, 0, "x y z w")) {
        puts("login self-test: a spoiler's mark, or a typed one");
        return 2;
    }
    /* An underline has its mark, and the byte of it typed as text does
       not; a mention by name has none, and while armed its words and
       whose they are are gathered. */
    e[0].type = TG_MSG_ENT_UNDERLINE;
    e[0].off = 2UL;
    e[0].len = 3UL;
    if (!tg_entity_marker_case("a und b", e, 1, "a \027und\027 b") ||
        !tg_entity_marker_case("x\027y", e, 0, "x y")) {
        puts("login self-test: an underline's mark");
        return 2;
    }
    {
        const tg_mtproto_mention_name *names = 0;

        memset(e, 0, sizeof(e));
        e[0].type = TG_MSG_ENT_MENTION_NAME;
        e[0].off = 5UL; /* "\xC3\x89lodie": 6 UTF-16 units, 7 bytes */
        e[0].len = 6UL;
        e[0].user_lo = 77UL;
        tg_mtproto_mention_capture(1);
        if (!tg_entity_marker_case("ciao \xC3\x89lodie!", e, 1,
                                   "ciao \xC3\x89lodie!")) {
            tg_mtproto_mention_capture(0);
            puts("login self-test: a mention by name changed the text");
            return 2;
        }
        tg_mtproto_mention_capture(0);
        if (tg_mtproto_mention_names(&names) != 1 || names == 0 ||
            names[0].user_lo != 77UL ||
            strcmp(names[0].name, "\xC3\x89lodie") != 0) {
            puts("login self-test: the words of a mention by name");
            return 2;
        }
        /* not armed: nothing gathered, and arming empties the list */
        if (!tg_entity_marker_case("ciao \xC3\x89lodie!", e, 1,
                                   "ciao \xC3\x89lodie!") ||
            tg_mtproto_mention_names(0) != 1) {
            puts("login self-test: a mention gathered while not armed");
            return 2;
        }
        tg_mtproto_mention_capture(1);
        tg_mtproto_mention_capture(0);
        if (tg_mtproto_mention_names(0) != 0) {
            puts("login self-test: arming kept the old names");
            return 2;
        }
        memset(e, 0, sizeof(e));
    }
    /* Links with a text of their own: marks around the words, a number
       after them, the addresses on lines after the text. A link whose
       address the text already shows stays plain words; a style inside
       or around the words keeps its place. */
    {
        static const char u1[] = "https://example.org/a";
        static const char u2[] = "http://b.example/x?y=1";
        static const char ctl[] = "https://ex\001ample.org/\034z";
        static char long_url[300];
        static char near_full[TG_MTPROTO_MESSAGE_TEXT_MAX];
        static char near_copy[TG_MTPROTO_MESSAGE_TEXT_MAX];
        unsigned long k;

        memset(e, 0, sizeof(e));
        e[0].type = TG_MSG_ENT_LINK;
        e[0].off = 4UL;
        e[0].len = 9UL;
        e[0].url = (const unsigned char *)u1;
        e[0].url_len = sizeof(u1) - 1UL;
        if (!tg_entity_marker_case(
                "see this page now", e, 1,
                "see \030this page\030[1] now\n\031[1] "
                "https://example.org/a")) {
            puts("login self-test: a link with its own text");
            return 2;
        }
        e[1].type = TG_MSG_ENT_LINK;
        e[1].off = 14UL;
        e[1].len = 3UL;
        e[1].url = (const unsigned char *)u2;
        e[1].url_len = sizeof(u2) - 1UL;
        if (!tg_entity_marker_case(
                "see this page now", e, 2,
                "see \030this page\030[1] \030now\030[2]\n\031[1] "
                "https://example.org/a\n[2] http://b.example/x?y=1")) {
            puts("login self-test: two links with their own text");
            return 2;
        }
        /* the address already stands in the text: no mark, no line */
        e[0].off = 0UL;
        e[0].len = 4UL;
        if (!tg_entity_marker_case("here https://example.org/a ok", e, 1,
                                   "here https://example.org/a ok")) {
            puts("login self-test: a link already shown got a note");
            return 2;
        }
        /* bold over the linked words: both marks, each closed in turn */
        e[0].off = 0UL;
        e[0].len = 4UL;
        e[1].type = TG_MSG_ENT_BOLD;
        e[1].off = 0UL;
        e[1].len = 4UL;
        e[1].url = 0;
        e[1].url_len = 0UL;
        if (!tg_entity_marker_case(
                "word and", e, 2,
                "\030\034word\030[1]\034 and\n\031[1] "
                "https://example.org/a")) {
            puts("login self-test: a bold link with its own text");
            return 2;
        }
        /* control bytes and marks inside an address are left out of it */
        e[0].url = (const unsigned char *)ctl;
        e[0].url_len = sizeof(ctl) - 1UL;
        if (!tg_entity_marker_case(
                "word", e, 1,
                "\030word\030[1]\n\031[1] https://example.org/z")) {
            puts("login self-test: an address with control bytes");
            return 2;
        }
        /* an address too long to be one is not written out */
        for (k = 0UL; k + 1UL < sizeof(long_url); ++k) {
            long_url[k] = k < 8UL ? "https://"[k] : 'a';
        }
        long_url[k] = '\0';
        e[0].url = (const unsigned char *)long_url;
        e[0].url_len = (unsigned long)strlen(long_url);
        if (!tg_entity_marker_case("word", e, 1, "word")) {
            puts("login self-test: an overlong address got a note");
            return 2;
        }
        /* a block that names its language shows it as its first line,
           marked; a language that is no plain word is left out */
        memset(e, 0, sizeof(e));
        e[0].type = TG_MSG_ENT_CODE;
        e[0].off = 4UL;
        e[0].len = 8UL;
        e[0].url = (const unsigned char *)"python";
        e[0].url_len = 6UL;
        if (!tg_entity_marker_case(
                "see print(1) ok", e, 1,
                "see \036python\031\nprint(1)\036 ok")) {
            puts("login self-test: a block's language is not shown");
            return 2;
        }
        e[0].url = (const unsigned char *)"two words";
        e[0].url_len = 9UL;
        if (!tg_entity_marker_case("see print(1) ok", e, 1,
                                   "see \036print(1)\036 ok")) {
            puts("login self-test: an odd language was written out");
            return 2;
        }
        e[0].url = (const unsigned char *)"";
        e[0].url_len = 0UL;
        if (!tg_entity_marker_case("see print(1) ok", e, 1,
                                   "see \036print(1)\036 ok")) {
            puts("login self-test: a block without a language changed");
            return 2;
        }
        memset(e, 0, sizeof(e));
        e[0].type = TG_MSG_ENT_LINK;
        e[0].off = 0UL;
        e[0].len = 4UL;
        /* a text that leaves no room for the address keeps plain words:
           never a number that points at nothing */
        for (k = 0UL; k + 12UL < sizeof(near_full); ++k) {
            near_full[k] = 'w';
        }
        near_full[k] = '\0';
        memcpy(near_copy, near_full, sizeof(near_copy));
        e[0].url = (const unsigned char *)u1;
        e[0].url_len = sizeof(u1) - 1UL;
        if (!tg_entity_marker_case(near_full, e, 1, near_copy)) {
            puts("login self-test: a link without room for its address");
            return 2;
        }
        memset(e, 0, sizeof(e));
    }
    {
        /* messageEntityTextUrl#76a6d327 read with its address, between a
           bold and a spoiler. */
        static const unsigned char vec[] = {
            0x15U, 0xc4U, 0xb5U, 0x1cU, 0x03U, 0x00U, 0x00U, 0x00U,
            0xc9U, 0x0bU, 0x61U, 0xbdU, 0x00U, 0x00U, 0x00U, 0x00U,
            0x01U, 0x00U, 0x00U, 0x00U,
            0x27U, 0xd3U, 0xa6U, 0x76U, 0x02U, 0x00U, 0x00U, 0x00U,
            0x03U, 0x00U, 0x00U, 0x00U,
            0x07U, 'h', 't', 't', 'p', ':', '/', '/',
            0x0fU, 0x96U, 0xcaU, 0x32U, 0x06U, 0x00U, 0x00U, 0x00U,
            0x01U, 0x00U, 0x00U, 0x00U
        };
        tg_msg_entity got[4];
        tg_mtproto_tl_reader reader;
        int n = 0;

        tg_mtproto_tl_reader_init(&reader, vec, sizeof(vec));
        if (tg_read_message_entity_vector(&reader, got, 4, &n) !=
                TG_MTPROTO_TL_OK ||
            n != 3 || reader.offset != sizeof(vec) ||
            got[0].type != TG_MSG_ENT_BOLD || got[0].url_len != 0UL ||
            got[1].type != TG_MSG_ENT_LINK || got[1].off != 2UL ||
            got[1].len != 3UL || got[1].url_len != 7UL ||
            memcmp(got[1].url, "http://", 7U) != 0 ||
            got[2].type != TG_MSG_ENT_SPOILER || got[2].off != 6UL) {
            puts("login self-test: a text link entity read wrong");
            return 2;
        }
    }
    if (tg_message_cut_self_test() != 0 ||
        tg_late_entities_self_test() != 0 || tg_album_id_self_test() != 0) {
        return 2;
    }
    return tg_service_message_self_test();
}

static int tg_peer_notify_self_test(void)
{
    unsigned char body[512];
    tg_mtproto_tl_writer writer;
    tg_mtproto_tl_reader reader;
    tg_mtproto_peer_notify_settings settings;
    tg_mtproto_dialog_peer_list list;
    tg_mtproto_peer_cache *cache;
    unsigned long i;
    unsigned long length;
    unsigned long kind;
    int pass;
    int ok;

    ok = 1;
    tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
#define TG_NOTIFY_W32(v) do { if (tg_mtproto_tl_write_u32(&writer, (v)) != TG_MTPROTO_TL_OK) ok = 0; } while (0)
#define TG_NOTIFY_W64(h, l) do { if (tg_mtproto_tl_write_u64(&writer, (h), (l)) != TG_MTPROTO_TL_OK) ok = 0; } while (0)
#define TG_NOTIFY_STR(v) do { if (tg_mtproto_tl_write_bytes(&writer, (const unsigned char *)(v), (unsigned long)strlen(v)) != TG_MTPROTO_TL_OK) ok = 0; } while (0)
    TG_NOTIFY_W32(TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR);
    TG_NOTIFY_W32(2047UL);
    TG_NOTIFY_W32(0x997275b5UL); /* show_previews = true */
    TG_NOTIFY_W32(0x997275b5UL); /* silent = true */
    TG_NOTIFY_W32(1900000000UL);
    TG_NOTIFY_W32(TG_NOTIFICATION_SOUND_DEFAULT_CONSTRUCTOR);
    TG_NOTIFY_W32(TG_NOTIFICATION_SOUND_NONE_CONSTRUCTOR);
    TG_NOTIFY_W32(TG_NOTIFICATION_SOUND_LOCAL_CONSTRUCTOR);
    TG_NOTIFY_STR("Chime"); TG_NOTIFY_STR("chime.8svx");
    TG_NOTIFY_W32(0xbc799737UL); TG_NOTIFY_W32(0x997275b5UL);
    TG_NOTIFY_W32(TG_NOTIFICATION_SOUND_RINGTONE_CONSTRUCTOR);
    TG_NOTIFY_W64(1UL, 2UL);
    TG_NOTIFY_W32(TG_NOTIFICATION_SOUND_DEFAULT_CONSTRUCTOR);
    TG_NOTIFY_W32(TG_NOTIFICATION_SOUND_NONE_CONSTRUCTOR);
    length = writer.length;
    tg_mtproto_tl_reader_init(&reader, body, length);
    if (!ok || tg_read_peer_notify_settings(&reader, &settings) !=
            TG_MTPROTO_TL_OK || !settings.valid || !settings.silent ||
        settings.mute_until != 1900000000UL || reader.offset != length) {
        puts("login self-test: notify settings fields or tail misread");
        return 2;
    }
    for (i = 0UL; i < length; ++i) {
        tg_mtproto_tl_reader_init(&reader, body, i);
        if (tg_read_peer_notify_settings(&reader, &settings) ==
                TG_MTPROTO_TL_OK || settings.valid) {
            puts("login self-test: truncated notify settings accepted");
            return 2;
        }
    }
    body[12] = 0U; /* invalid silent Bool */
    tg_mtproto_tl_reader_init(&reader, body, length);
    if (tg_read_peer_notify_settings(&reader, &settings) == TG_MTPROTO_TL_OK ||
        settings.valid) {
        puts("login self-test: invalid notify Bool accepted");
        return 2;
    }
    cache = (tg_mtproto_peer_cache *)malloc(sizeof(*cache));
    if (cache == 0) {
        return 2;
    }
    memset(tg_peer_notify_slots, 0, sizeof(tg_peer_notify_slots));
    tg_peer_notify_full = 0;
    /* The same id in three namespaces must keep three separate settings.
       Both dialog consumers store them; absent fields on refresh clear them. */
    for (pass = 0; pass < 3 && ok; ++pass) {
        if (pass != 2) {
            memset(tg_peer_notify_slots, 0, sizeof(tg_peer_notify_slots));
        }
        tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
        TG_NOTIFY_W32(TG_VECTOR_CONSTRUCTOR); TG_NOTIFY_W32(3UL);
        for (i = 0UL; i < 3UL; ++i) {
            kind = i == 0UL ? TG_PEER_USER_CONSTRUCTOR :
                   i == 1UL ? TG_PEER_CHAT_CONSTRUCTOR :
                              TG_PEER_CHANNEL_CONSTRUCTOR;
            TG_NOTIFY_W32(TG_DIALOG_CONSTRUCTOR); TG_NOTIFY_W32(0UL);
            TG_NOTIFY_W32(kind); TG_NOTIFY_W64(0x11223344UL, 0x55667788UL);
            TG_NOTIFY_W32(5UL); TG_NOTIFY_W32(0UL); TG_NOTIFY_W32(0UL);
            /* unread_count, unread_mentions_count, unread_reactions_count */
            TG_NOTIFY_W32(1UL); TG_NOTIFY_W32(i + 2UL); TG_NOTIFY_W32(9UL);
            TG_NOTIFY_W32(TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR);
            if (i == 2UL || (i == 0UL && pass == 2)) {
                TG_NOTIFY_W32(0UL);
            } else {
                TG_NOTIFY_W32(6UL);
                TG_NOTIFY_W32(i == 0UL ? 0x997275b5UL : 0xbc799737UL);
                TG_NOTIFY_W32(i == 0UL ? 1900000000UL : 1700000000UL);
            }
        }
        for (i = 0UL; i < 3UL; ++i) {
            TG_NOTIFY_W32(TG_VECTOR_CONSTRUCTOR); TG_NOTIFY_W32(0UL);
        }
        if (pass == 1) {
            ok = ok && tg_mtproto_parse_dialog_peer_cache(
                TG_MESSAGES_DIALOGS_CONSTRUCTOR, body, writer.length, cache) ==
                TG_MTPROTO_TL_OK && cache->count == 3UL;
        } else {
            ok = ok && tg_mtproto_parse_dialog_peer_list(
                TG_MESSAGES_DIALOGS_CONSTRUCTOR, body, writer.length, &list) ==
                TG_MTPROTO_TL_OK && list.count == 3UL &&
                /* the mentions are the second of the three counts */
                list.peers[0].unread_count == 1UL &&
                list.peers[0].unread_mentions_count == 2UL &&
                list.peers[2].unread_mentions_count == 4UL;
        }
        for (i = 0UL; i < 3UL && ok; ++i) {
            kind = i == 0UL ? TG_PEER_USER_CONSTRUCTOR :
                   i == 1UL ? TG_PEER_CHAT_CONSTRUCTOR :
                              TG_PEER_CHANNEL_CONSTRUCTOR;
            tg_mtproto_peer_notify_get(kind, 0x11223344UL, 0x55667788UL,
                                        &settings);
            ok = settings.valid && settings.silent == (i == 0UL && pass != 2) &&
                 settings.mute_until == (i == 1UL ? 1700000000UL :
                     i == 0UL && pass != 2 ? 1900000000UL : 0UL);
        }
    }
    free(cache);
    memset(tg_peer_notify_slots, 0, sizeof(tg_peer_notify_slots));
    if (!ok) {
        puts("login self-test: per-chat dialog notify settings lost");
        return 2;
    }
    /* Mute sent from here: the request, and what the table holds after. A
       chat muted on another device: its update, read back. */
    tg_peer_notify_full = 0;
    tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
    ok = tg_mtproto_build_account_update_notify_mute(
             &writer, 0x7fffffffUL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
             0x05060708UL, 0UL, 0UL, 0) == TG_MTPROTO_TL_OK &&
         writer.length == 32UL && body[0] == 0x93U && body[1] == 0x5bU &&
         body[2] == 0xbeU && body[3] == 0x84U && body[4] == 0x0cU &&
         body[7] == 0xb8U && body[8] == 0xb9U && body[20] == 0xe2U &&
         body[23] == 0xcaU && body[24] == 0x04U && body[28] == 0xffU &&
         body[31] == 0x7fU;
    if (ok) {
        tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
        ok = tg_mtproto_build_account_get_notify_settings(
                 &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                 0x05060708UL, 0UL, 0UL, 0) == TG_MTPROTO_TL_OK &&
             writer.length == 20UL && body[0] == 0x31U && body[1] == 0xadU &&
             body[2] == 0xb3U && body[3] == 0x12U && body[4] == 0x0cU &&
             body[8] == 0xb9U;
    }
    if (ok) {
        /* Online and offline: the method, then boolFalse or boolTrue. */
        tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
        ok = tg_mtproto_build_account_update_status(&writer, 0) ==
                 TG_MTPROTO_TL_OK &&
             writer.length == 8UL && body[0] == 0x2cU && body[1] == 0x56U &&
             body[2] == 0x28U && body[3] == 0x66U && body[4] == 0x37U &&
             body[5] == 0x97U && body[6] == 0x79U && body[7] == 0xbcU;
        tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
        ok = ok && tg_mtproto_build_account_update_status(&writer, 1) ==
                       TG_MTPROTO_TL_OK &&
             writer.length == 8UL && body[4] == 0xb5U && body[5] == 0x75U &&
             body[6] == 0x72U && body[7] == 0x99U;
        if (!ok) {
            puts("login self-test: account.updateStatus bytes");
            return 2;
        }
    }
    if (ok) {
        /* The answer to it, kept for the chat asked about. */
        tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
        ok = tg_mtproto_tl_write_u32(
                 &writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) ==
                 TG_MTPROTO_TL_OK &&
             tg_mtproto_tl_write_u32(&writer, 4UL) == TG_MTPROTO_TL_OK &&
             tg_mtproto_tl_write_u32(&writer, 1850000000UL) ==
                 TG_MTPROTO_TL_OK &&
             tg_mtproto_peer_notify_keep(body, writer.length,
                                         TG_PEER_CHAT_CONSTRUCTOR, 0UL,
                                         902UL) == TG_MTPROTO_TL_OK;
        tg_mtproto_peer_notify_get(TG_PEER_CHAT_CONSTRUCTOR, 0UL, 902UL,
                                   &settings);
        ok = ok && settings.valid && settings.mute_until == 1850000000UL;
        ok = ok && tg_mtproto_peer_notify_keep(body, 3UL,
                                               TG_PEER_CHAT_CONSTRUCTOR, 0UL,
                                               903UL) != TG_MTPROTO_TL_OK;
        tg_mtproto_peer_notify_get(TG_PEER_CHAT_CONSTRUCTOR, 0UL, 903UL,
                                   &settings);
        ok = ok && !settings.valid;
    }
    if (ok) {
        tg_mtproto_peer_notify_set_mute(TG_PEER_CHANNEL_CONSTRUCTOR, 0UL,
                                        900UL, 0x7fffffffUL);
        tg_mtproto_peer_notify_get(TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 900UL,
                                   &settings);
        ok = settings.valid && !settings.silent &&
             settings.mute_until == 0x7fffffffUL;
        tg_mtproto_peer_notify_set_mute(TG_PEER_CHANNEL_CONSTRUCTOR, 0UL,
                                        900UL, 0UL);
        tg_mtproto_peer_notify_get(TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 900UL,
                                   &settings);
        ok = ok && settings.valid && settings.mute_until == 0UL;
        /* The same id as a user is another chat. */
        tg_mtproto_peer_notify_get(TG_PEER_USER_CONSTRUCTOR, 0UL, 900UL,
                                   &settings);
        ok = ok && !settings.valid;
    }
    if (ok) {
        tg_mtproto_tl_writer_init(&writer, body, sizeof(body));
        ok = tg_mtproto_tl_write_u32(&writer, TG_NOTIFY_PEER_CONSTRUCTOR) ==
                 TG_MTPROTO_TL_OK &&
             tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) ==
                 TG_MTPROTO_TL_OK &&
             tg_mtproto_tl_write_u64(&writer, 0UL, 901UL) ==
                 TG_MTPROTO_TL_OK &&
             tg_mtproto_tl_write_u32(
                 &writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) ==
                 TG_MTPROTO_TL_OK &&
             tg_mtproto_tl_write_u32(&writer, 4UL) == TG_MTPROTO_TL_OK &&
             tg_mtproto_tl_write_u32(&writer, 1800000000UL) ==
                 TG_MTPROTO_TL_OK;
        tg_mtproto_tl_reader_init(&reader, body, writer.length);
        ok = ok && tg_mtproto_read_update_notify_settings(&reader) ==
                       TG_MTPROTO_TL_OK;
        tg_mtproto_peer_notify_get(TG_PEER_USER_CONSTRUCTOR, 0UL, 901UL,
                                   &settings);
        ok = ok && settings.valid && settings.mute_until == 1800000000UL;
        /* notifyUsers#b4c83b4c (every private chat): no chat to keep it for. */
        body[0] = 0x4cU;
        body[1] = 0x3bU;
        body[2] = 0xc8U;
        body[3] = 0xb4U;
        tg_mtproto_tl_reader_init(&reader, body, writer.length);
        ok = ok && tg_mtproto_read_update_notify_settings(&reader) !=
                       TG_MTPROTO_TL_OK;
    }
    memset(tg_peer_notify_slots, 0, sizeof(tg_peer_notify_slots));
    tg_peer_notify_full = 0;
    if (!ok) {
        puts("login self-test: mute request or update wrong");
        return 2;
    }
#undef TG_NOTIFY_W32
#undef TG_NOTIFY_W64
#undef TG_NOTIFY_STR
    return 0;
}

#if !defined(TG_NO_GUI)
/* Albums: the uploadMedia that keeps a photo out of the chat, its answer,
   and the sendMultiMedia that names two photos, caption on the first. */
static int tg_album_self_test(void)
{
    static unsigned char wire[768];
    static tg_mtproto_album_photo photos[TG_MTPROTO_ALBUM_MAX + 1U];
    static const unsigned char ref_a[] = { 1U, 2U, 3U, 4U, 5U };
    static const unsigned char ref_b[] = { 9U, 8U, 7U };
    static const unsigned long rnd[4] = { 0x11UL, 0x12UL, 0x21UL, 0x22UL };
    tg_mtproto_tl_writer w;
    tg_mtproto_tl_reader r;
    tg_mtproto_album_photo got;
    const unsigned char *bytes;
    unsigned long length;
    unsigned long a;
    unsigned long b;
    unsigned long hi;
    unsigned long lo;
    unsigned long c;
    int ok;

    /* uploadMedia: Saved Messages as the peer, two parts, the name */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = tg_mtproto_build_messages_upload_media_photo(
             &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0,
             0x77UL, 0x66UL, 2UL, "a.jpg") == TG_MTPROTO_TL_OK;
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x14967978UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 0UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x7da07ec9UL && /* inputPeerSelf */
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x1e287d04UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 0UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0xf52ff27fUL &&
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         hi == 0x77UL && lo == 0x66UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 2UL &&
         tg_mtproto_tl_read_bytes(&r, &bytes, &length) == TG_MTPROTO_TL_OK &&
         length == 5UL && memcmp(bytes, "a.jpg", 5U) == 0 &&
         tg_mtproto_tl_read_bytes(&r, &bytes, &length) == TG_MTPROTO_TL_OK &&
         length == 0UL && r.offset == w.length;
    ok = ok && tg_mtproto_build_messages_upload_media_photo(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0,
                   1UL, 1UL, 0UL, "a.jpg") != TG_MTPROTO_TL_OK;
    if (!ok) {
        puts("login self-test: album uploadMedia failed");
        return 1;
    }
    /* its answer: a photo with id, hash and file reference */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    (void)tg_mtproto_tl_write_u32(&w, 0x695150d7UL);
    (void)tg_mtproto_tl_write_u32(&w, 1UL);          /* photo present */
    (void)tg_mtproto_tl_write_u32(&w, 0xfb197a65UL); /* photo */
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u64(&w, 0x0aUL, 0x0bUL);
    (void)tg_mtproto_tl_write_u64(&w, 0x0cUL, 0x0dUL);
    (void)tg_mtproto_tl_write_bytes(&w, ref_a, sizeof(ref_a));
    (void)tg_mtproto_tl_write_u32(&w, 1700000000UL); /* date */
    (void)tg_mtproto_tl_write_u32(&w, 0x1cb5c415UL);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);          /* no sizes */
    (void)tg_mtproto_tl_write_u32(&w, 4UL);          /* dc */
    ok = tg_mtproto_read_uploaded_photo(wire, w.length, &got) ==
             TG_MTPROTO_TL_OK &&
         got.id_hi == 0x0aUL && got.id_lo == 0x0bUL &&
         got.access_hash_hi == 0x0cUL && got.access_hash_lo == 0x0dUL &&
         got.file_reference_len == sizeof(ref_a) &&
         memcmp(got.file_reference, ref_a, sizeof(ref_a)) == 0;
    /* no photo inside, an empty photo, another media: all refused */
    wire[4] = 0U;
    ok = ok && tg_mtproto_read_uploaded_photo(wire, w.length, &got) !=
                   TG_MTPROTO_TL_OK;
    wire[4] = 1U;
    wire[0] = 0xd8U;
    ok = ok && tg_mtproto_read_uploaded_photo(wire, w.length, &got) !=
                   TG_MTPROTO_TL_OK;
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    (void)tg_mtproto_tl_write_u32(&w, 0x695150d7UL);
    (void)tg_mtproto_tl_write_u32(&w, 1UL);
    (void)tg_mtproto_tl_write_u32(&w, 0x2331b22dUL); /* photoEmpty */
    (void)tg_mtproto_tl_write_u64(&w, 0x0aUL, 0x0bUL);
    ok = ok && tg_mtproto_read_uploaded_photo(wire, w.length, &got) !=
                   TG_MTPROTO_TL_OK;
    if (!ok) {
        puts("login self-test: album uploaded photo failed");
        return 1;
    }
    /* the album: two photos, the caption on the first one only */
    memset(photos, 0, sizeof(photos));
    photos[0].id_hi = 0x0aUL;
    photos[0].id_lo = 0x0bUL;
    photos[0].access_hash_hi = 0x0cUL;
    photos[0].access_hash_lo = 0x0dUL;
    photos[0].file_reference_len = sizeof(ref_a);
    memcpy(photos[0].file_reference, ref_a, sizeof(ref_a));
    photos[1].id_hi = 0x1aUL;
    photos[1].id_lo = 0x1bUL;
    photos[1].access_hash_hi = 0x1cUL;
    photos[1].access_hash_lo = 0x1dUL;
    photos[1].file_reference_len = sizeof(ref_b);
    memcpy(photos[1].file_reference, ref_b, sizeof(ref_b));
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = tg_mtproto_build_messages_send_multi_media(
             &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0,
             photos, 2U, "two", rnd) == TG_MTPROTO_TL_OK;
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x1bf89d74UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 0UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x7da07ec9UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x1cb5c415UL &&
         tg_mtproto_tl_read_u32(&r, &c) == TG_MTPROTO_TL_OK && c == 2UL;
    for (c = 0UL; ok && c < 2UL; ++c) {
        ok = tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
             a == 0x1cc6e91fUL &&
             tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
             a == 0UL &&
             tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
             a == 0xb3ba0635UL &&
             tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
             a == 0UL &&
             tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
             a == 0x3bb3b94aUL &&
             tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
             hi == photos[c].id_hi && lo == photos[c].id_lo &&
             tg_mtproto_tl_read_u64(&r, &a, &b) == TG_MTPROTO_TL_OK &&
             a == photos[c].access_hash_hi &&
             b == photos[c].access_hash_lo &&
             tg_mtproto_tl_read_bytes(&r, &bytes, &length) ==
                 TG_MTPROTO_TL_OK &&
             length == photos[c].file_reference_len &&
             memcmp(bytes, photos[c].file_reference, length) == 0 &&
             tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
             hi == rnd[2UL * c] && lo == rnd[(2UL * c) + 1UL] &&
             tg_mtproto_tl_read_bytes(&r, &bytes, &length) ==
                 TG_MTPROTO_TL_OK &&
             length == (c == 0UL ? 3UL : 0UL) &&
             (c != 0UL || memcmp(bytes, "two", 3U) == 0);
    }
    ok = ok && r.offset == w.length;
    /* none, too many, or a photo without its reference: not built (the
       eleven are all good photos, so that only their number is wrong) */
    for (c = 2UL; c <= TG_MTPROTO_ALBUM_MAX; ++c) {
        photos[c] = photos[0];
    }
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = ok && tg_mtproto_build_messages_send_multi_media(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0,
                   photos, 0U, "", rnd) != TG_MTPROTO_TL_OK &&
         tg_mtproto_build_messages_send_multi_media(
             &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0,
             photos, TG_MTPROTO_ALBUM_MAX + 1U, "", rnd) != TG_MTPROTO_TL_OK;
    photos[1].file_reference_len = 0UL;
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = ok && tg_mtproto_build_messages_send_multi_media(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0,
                   photos, 2U, "", rnd) != TG_MTPROTO_TL_OK;
    if (!ok) {
        puts("login self-test: album sendMultiMedia failed");
        return 1;
    }
    /* An album of files: uploadMedia with inputMediaUploadedDocument, a
       big one with inputFileBig and no md5. */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = tg_mtproto_build_messages_upload_media_document(
             &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0,
             0x77UL, 0x66UL, 3UL, 0, "a.txt", "text/plain") ==
         TG_MTPROTO_TL_OK;
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x14967978UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 0UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x7da07ec9UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x037c9330UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 16UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0xf52ff27fUL &&
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         hi == 0x77UL && lo == 0x66UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 3UL &&
         tg_mtproto_tl_read_bytes(&r, &bytes, &length) == TG_MTPROTO_TL_OK &&
         length == 5UL &&
         tg_mtproto_tl_read_bytes(&r, &bytes, &length) == TG_MTPROTO_TL_OK &&
         length == 0UL &&
         tg_mtproto_tl_read_bytes(&r, &bytes, &length) == TG_MTPROTO_TL_OK &&
         length == 10UL && memcmp(bytes, "text/plain", 10U) == 0 &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x1cb5c415UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 1UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x15590068UL &&
         tg_mtproto_tl_read_bytes(&r, &bytes, &length) == TG_MTPROTO_TL_OK &&
         length == 5UL && r.offset == w.length;
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = ok && tg_mtproto_build_messages_upload_media_document(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                   0, 0x77UL, 0x66UL, 30UL, 1, "a.bin",
                   "application/octet-stream") == TG_MTPROTO_TL_OK &&
         wire[20] == 0xb5U && wire[21] == 0x0bU && wire[22] == 0x4fU &&
         wire[23] == 0xfaU;
    if (!ok) {
        puts("login self-test: album uploadMedia(document) failed");
        return 1;
    }
    /* its answer: a document with id, hash and file reference */
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    (void)tg_mtproto_tl_write_u32(&w, 0x52d8ccd9UL);
    (void)tg_mtproto_tl_write_u32(&w, 1UL);          /* document present */
    (void)tg_mtproto_tl_write_u32(&w, 0x8fd4c4d8UL); /* document */
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    (void)tg_mtproto_tl_write_u64(&w, 0x2aUL, 0x2bUL);
    (void)tg_mtproto_tl_write_u64(&w, 0x2cUL, 0x2dUL);
    (void)tg_mtproto_tl_write_bytes(&w, ref_b, sizeof(ref_b));
    (void)tg_mtproto_tl_write_u32(&w, 1700000000UL); /* date: not read */
    ok = tg_mtproto_read_uploaded_document(wire, w.length, &got) ==
             TG_MTPROTO_TL_OK &&
         got.document && got.id_hi == 0x2aUL && got.id_lo == 0x2bUL &&
         got.access_hash_hi == 0x2cUL && got.access_hash_lo == 0x2dUL &&
         got.file_reference_len == sizeof(ref_b) &&
         memcmp(got.file_reference, ref_b, sizeof(ref_b)) == 0;
    wire[4] = 0U; /* no document inside */
    ok = ok && tg_mtproto_read_uploaded_document(wire, w.length, &got) !=
                   TG_MTPROTO_TL_OK;
    wire[4] = 1U;
    wire[8] = 0x71U; /* documentEmpty#36f8c871, or anything else */
    ok = ok && tg_mtproto_read_uploaded_document(wire, w.length, &got) !=
                   TG_MTPROTO_TL_OK;
    /* the album of files names it as inputMediaDocument/inputDocument */
    memset(photos, 0, sizeof(photos));
    photos[0].id_lo = 0x2bUL;
    photos[0].access_hash_lo = 0x2dUL;
    photos[0].file_reference_len = sizeof(ref_b);
    memcpy(photos[0].file_reference, ref_b, sizeof(ref_b));
    photos[0].document = 1;
    tg_mtproto_tl_writer_init(&w, wire, sizeof(wire));
    ok = ok && tg_mtproto_build_messages_send_multi_media(
                   &w, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                   0, photos, 1U, "", rnd) == TG_MTPROTO_TL_OK;
    tg_mtproto_tl_reader_init(&r, wire, w.length);
    ok = ok && tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         tg_mtproto_tl_read_u32(&r, &c) == TG_MTPROTO_TL_OK && c == 1UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x1cc6e91fUL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0xa8763ab5UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK && a == 0UL &&
         tg_mtproto_tl_read_u32(&r, &a) == TG_MTPROTO_TL_OK &&
         a == 0x1abfb575UL &&
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         lo == 0x2bUL;
    if (!ok) {
        puts("login self-test: album of files failed");
        return 1;
    }
    return 0;
}
#endif /* !TG_NO_GUI */

/* 0.8: a place's degrees as IEEE doubles and back (known bit patterns,
   then every 7919th millionth both ways), what a person types, the
   sendMedia of a place, a sticker list read twice without doubles, and a
   .gif upload as an animation. */
static void tg_media_test_doc(tg_mtproto_tl_writer *w, unsigned long id_lo,
                              int with_ref)
{
    (void)tg_mtproto_tl_write_u32(w, 0x8fd4c4d8UL);
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    (void)tg_mtproto_tl_write_u64(w, 0UL, id_lo);
    (void)tg_mtproto_tl_write_u64(w, 0UL, 0x7777UL);
    (void)tg_mtproto_tl_write_bytes(w, (const unsigned char *)"ref",
                                    with_ref ? 3UL : 0UL);
    (void)tg_mtproto_tl_write_u32(w, 2225UL);
    (void)tg_write_string(w, "image/webp");
    (void)tg_mtproto_tl_write_u64(w, 0UL, 9000UL);
    (void)tg_mtproto_tl_write_u32(w, 4UL); /* dc_id */
    (void)tg_mtproto_tl_write_u32(w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(w, 1UL);
    (void)tg_mtproto_tl_write_u32(w, 0x6319d612UL); /* sticker */
    (void)tg_mtproto_tl_write_u32(w, 0UL);
    (void)tg_write_string(w, "\xf0\x9f\x98\x80");
    (void)tg_mtproto_tl_write_u32(w, 0xffb62b95UL);
}

static int tg_media_send_self_test(void)
{
    static const struct {
        long micro;
        unsigned long hi;
        unsigned long lo;
    } known[] = {
        {45464200L, 0x4046bb6aUL, 0xe7d566cfUL},
        {9190000L, 0x40226147UL, 0xae147ae1UL},
        {-122419416L, 0xc05e9ad7UL, 0xb634dad3UL},
        {-33868800L, 0xc040ef34UL, 0xd6a161e5UL},
        {151209300L, 0x4062e6b2UL, 0x95e9e1b1UL},
        {90000000L, 0x40568000UL, 0x0UL},
        {-180000000L, 0xc0668000UL, 0x0UL},
        {1L, 0x3eb0c6f7UL, 0xa0b5ed8dUL},
        {500000L, 0x3fe00000UL, 0x0UL},
        {179999999L, 0x40667fffUL, 0xfde7210cUL},
    };
    static unsigned char buf[768];
    static tg_mtproto_document_list list;
    tg_mtproto_tl_writer w;
    tg_mtproto_tl_reader r;
    unsigned long hi;
    unsigned long lo;
    unsigned long word;
    unsigned long i;
    long micro;
    long lat = 0L;
    long lon = 0L;
    char shown[32];
    int ok = 1;

    for (i = 0UL; i < sizeof(known) / sizeof(known[0]); ++i) {
        tg_mtproto_double_from_micro(known[i].micro, &hi, &lo);
        if (hi != known[i].hi || lo != known[i].lo ||
            tg_mtproto_double_to_micro(hi, lo) != known[i].micro) {
            printf("login self-test: %ld millionths of a degree as a double\n",
                   known[i].micro);
            return 1;
        }
    }
    for (micro = -180000000L; micro <= 180000000L; micro += 7919L) {
        tg_mtproto_double_from_micro(micro, &hi, &lo);
        if (tg_mtproto_double_to_micro(hi, lo) != micro) {
            printf("login self-test: %ld millionths do not come back\n",
                   micro);
            return 1;
        }
    }
    ok = tg_mtproto_parse_coordinates("45.4642, 9.19", &lat, &lon) &&
         lat == 45464200L && lon == 9190000L &&
         tg_mtproto_parse_coordinates(" -33.8688,151.2093 ", &lat, &lon) &&
         lat == -33868800L && lon == 151209300L &&
         tg_mtproto_parse_coordinates("45 9", &lat, &lon) &&
         lat == 45000000L && lon == 9000000L &&
         tg_mtproto_parse_coordinates("1.12345678, -0.5", &lat, &lon) &&
         lat == 1123456L && lon == -500000L &&
         !tg_mtproto_parse_coordinates("91, 0", &lat, &lon) &&
         !tg_mtproto_parse_coordinates("0, 180.5", &lat, &lon) &&
         !tg_mtproto_parse_coordinates("45.46", &lat, &lon) &&
         !tg_mtproto_parse_coordinates("Milano", &lat, &lon) &&
         !tg_mtproto_parse_coordinates("45, 9 x", &lat, &lon);
    tg_mtproto_format_coordinates(-33868800L, 151209300L, shown);
    ok = ok && strcmp(shown, "-33.86880, 151.20930") == 0;
    if (!ok) {
        puts("login self-test: typed coordinates read wrong");
        return 1;
    }
    /* the place: inputMediaGeoPoint, inputGeoPoint with no accuracy, the
       two doubles, no caption */
    tg_mtproto_tl_writer_init(&w, buf, sizeof(buf));
    ok = tg_mtproto_build_messages_send_media_geo(
             &w, TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 42UL, 0UL, 7UL, 1,
             45464200L, 9190000L, 1UL, 2UL) == TG_MTPROTO_TL_OK;
    tg_mtproto_tl_reader_init(&r, buf, w.length);
    for (word = 0UL; ok && word != 0xf9c44144UL;) {
        ok = tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK;
    }
    ok = ok && tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         word == 0x48222fafUL &&
         tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK && word == 0UL &&
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         hi == 0x4046bb6aUL && lo == 0xe7d566cfUL &&
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         hi == 0x40226147UL && lo == 0xae147ae1UL &&
         tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         word == 0UL && /* empty message */
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         hi == 1UL && lo == 2UL && r.offset == w.length;
    tg_mtproto_tl_writer_init(&w, buf, sizeof(buf));
    ok = ok && tg_mtproto_build_messages_send_media_geo(
                   &w, TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 42UL, 0UL, 7UL,
                   1, 90000001L, 0L, 1UL, 2UL) != TG_MTPROTO_TL_OK;
    if (!ok) {
        puts("login self-test: the place's sendMedia is wrong");
        return 1;
    }
    /* favourite stickers then recent ones: a pack, three documents (one
       with no file reference, one twice) */
    memset(&list, 0, sizeof(list));
    tg_mtproto_tl_writer_init(&w, buf, sizeof(buf));
    (void)tg_mtproto_tl_write_u64(&w, 0UL, 99UL); /* hash */
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 1UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_STICKER_PACK_CONSTRUCTOR);
    (void)tg_write_string(&w, "\xf0\x9f\x98\x80");
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 1UL);
    (void)tg_mtproto_tl_write_u64(&w, 0UL, 1UL);
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 3UL);
    tg_media_test_doc(&w, 1UL, 1);
    tg_media_test_doc(&w, 2UL, 0);
    tg_media_test_doc(&w, 1UL, 1);
    ok = tg_mtproto_parse_document_list(TG_FAVED_STICKERS_CONSTRUCTOR, buf,
                                        w.length, &list) ==
             TG_MTPROTO_TL_OK &&
         list.count == 1UL && list.docs[0].id_lo == 1UL &&
         list.docs[0].kind == (unsigned char)TG_MTPROTO_DOC_KIND_STICKER &&
         strcmp(list.docs[0].alt, "\xf0\x9f\x98\x80") == 0;
    /* the same reply as recent stickers (a dates vector after): no double */
    (void)tg_mtproto_tl_write_u32(&w, TG_VECTOR_CONSTRUCTOR);
    (void)tg_mtproto_tl_write_u32(&w, 0UL);
    ok = ok && tg_mtproto_parse_document_list(TG_RECENT_STICKERS_CONSTRUCTOR,
                                              buf, w.length, &list) ==
                   TG_MTPROTO_TL_OK &&
         list.count == 1UL &&
         tg_mtproto_parse_document_list(0x0b17f890UL, buf, 0UL, &list) ==
             TG_MTPROTO_TL_OK &&
         tg_mtproto_parse_document_list(0x12345678UL, buf, w.length,
                                        &list) != TG_MTPROTO_TL_OK;
    /* and it goes as inputMediaDocument with its own file reference */
    tg_mtproto_tl_writer_init(&w, buf, sizeof(buf));
    ok = ok && tg_mtproto_build_messages_send_media_input_document(
                   &w, TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 42UL, 0UL, 7UL,
                   1, &list.docs[0], 3UL, 4UL) == TG_MTPROTO_TL_OK;
    tg_mtproto_tl_reader_init(&r, buf, w.length);
    for (word = 0UL; ok && word != 0xa8763ab5UL;) {
        ok = tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK;
    }
    ok = ok && tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         word == 0UL &&
         tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         word == 0x1abfb575UL &&
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         lo == 1UL &&
         tg_mtproto_tl_read_u64(&r, &hi, &lo) == TG_MTPROTO_TL_OK &&
         lo == 0x7777UL;
    if (!ok) {
        puts("login self-test: the sticker list or its sendMedia is wrong");
        return 1;
    }
    /* a .gif goes up as an animation: no force_file, two attributes */
    tg_mtproto_tl_writer_init(&w, buf, sizeof(buf));
    ok = tg_build_messages_send_media_document_common(
             &w, TG_MTPROTO_PEER_USER_CONSTRUCTOR, 0UL, 42UL, 0UL, 7UL, 1,
             0UL, 5UL, 1UL, "a.gif", "image/gif", "", 3UL, 4UL, 0) ==
         TG_MTPROTO_TL_OK;
    tg_mtproto_tl_reader_init(&r, buf, w.length);
    for (word = 0UL; ok && word != 0x037c9330UL;) {
        ok = tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK;
    }
    ok = ok && tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         (word & 16UL) == 0UL;
    for (; ok && word != 0x1cb5c415UL;) {
        ok = tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK;
    }
    ok = ok && tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         word == 2UL &&
         tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         word == 0x11b58939UL &&
         tg_mtproto_tl_read_u32(&r, &word) == TG_MTPROTO_TL_OK &&
         word == 0x15590068UL;
    if (!ok) {
        puts("login self-test: a .gif does not go as an animation");
        return 1;
    }
    return 0;
}

/* The chat folders' reply: "All chats" where it stands, a folder with
   kinds, an emoticon and three lists (an empty peer left out, the account
   itself kept), a shared folder whose peer comes "from a message". */
static int tg_folders_parse_self_test(void)
{
    static unsigned char buf[512];
    static tg_mtproto_folder_list folders;
    tg_mtproto_tl_writer w;
    const tg_mtproto_folder *f;
    int ok = 1;

#define W32(v) ok = ok && tg_mtproto_tl_write_u32(&w, (v)) == TG_MTPROTO_TL_OK
#define W64(h, l) ok = ok && tg_mtproto_tl_write_u64(&w, (h), (l)) == TG_MTPROTO_TL_OK
#define WSTR(s) ok = ok && tg_mtproto_tl_write_bytes(&w, (const unsigned char *)(s), \
                                     (unsigned long)strlen(s)) == TG_MTPROTO_TL_OK
    tg_mtproto_tl_writer_init(&w, buf, sizeof(buf));
    W32(0UL);                 /* messages.dialogFilters flags */
    W32(TG_VECTOR_CONSTRUCTOR);
    W32(3UL);
    W32(TG_DIALOG_FILTER_CONSTRUCTOR);
    W32((1UL << 2) | (1UL << 11) | (1UL << 25)); /* groups, no muted, emoticon */
    W32(2UL);
    W32(TG_TEXT_WITH_ENTITIES_CONSTRUCTOR);
    WSTR("Work");
    W32(TG_VECTOR_CONSTRUCTOR);
    W32(0UL);
    WSTR("\xf0\x9f\x92\xbc");
    W32(TG_VECTOR_CONSTRUCTOR); /* pinned */
    W32(1UL);
    W32(TG_INPUT_PEER_USER_CONSTRUCTOR_F);
    W64(0UL, 5UL);
    W64(0x1234UL, 0x5678UL);
    W32(TG_VECTOR_CONSTRUCTOR); /* included */
    W32(3UL);
    W32(TG_INPUT_PEER_CHANNEL_CONSTRUCTOR_F);
    W64(0UL, 7UL);
    W64(0UL, 1UL);
    W32(TG_INPUT_PEER_EMPTY_CONSTRUCTOR_F);
    W32(TG_INPUT_PEER_SELF_CONSTRUCTOR_F);
    W32(TG_VECTOR_CONSTRUCTOR); /* excluded */
    W32(1UL);
    W32(TG_INPUT_PEER_CHAT_CONSTRUCTOR_F);
    W64(0UL, 9UL);
    W32(TG_DIALOG_FILTER_DEFAULT_CONSTRUCTOR);
    W32(TG_DIALOG_FILTER_CHATLIST_CONSTRUCTOR);
    W32(0UL);
    W32(3UL);
    W32(TG_TEXT_WITH_ENTITIES_CONSTRUCTOR);
    WSTR("Shared");
    W32(TG_VECTOR_CONSTRUCTOR);
    W32(0UL);
    W32(TG_VECTOR_CONSTRUCTOR); /* pinned */
    W32(0UL);
    W32(TG_VECTOR_CONSTRUCTOR); /* included */
    W32(1UL);
    W32(TG_INPUT_PEER_USER_FROM_MESSAGE_CONSTRUCTOR_F);
    W32(TG_INPUT_PEER_CHANNEL_CONSTRUCTOR_F);
    W64(0UL, 7UL);
    W64(0UL, 1UL);
    W32(42UL);
    W64(0UL, 11UL);
#undef W32
#undef W64
#undef WSTR
    ok = ok &&
         tg_mtproto_parse_dialog_filters(TG_MESSAGES_DIALOG_FILTERS_CONSTRUCTOR,
                                         buf, w.length, &folders) ==
             TG_MTPROTO_TL_OK &&
         folders.count == 3UL && folders.peer_count == 5UL;
    f = &folders.folders[0];
    ok = ok && f->id == 2UL && strcmp(f->title, "Work") == 0 &&
         f->flags == ((1UL << 2) | (1UL << 11) | (1UL << 25)) &&
         f->pinned_n == 1UL && f->include_n == 2UL && f->exclude_n == 1UL &&
         folders.peers[0].constructor == TG_MTPROTO_PEER_USER_CONSTRUCTOR &&
         folders.peers[0].id_lo == 5UL &&
         folders.peers[1].constructor == TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR &&
         folders.peers[2].constructor == 0UL && /* the account itself */
         folders.peers[3].constructor == TG_MTPROTO_PEER_CHAT_CONSTRUCTOR &&
         folders.peers[3].id_lo == 9UL;
    ok = ok && folders.folders[1].is_default;
    f = &folders.folders[2];
    ok = ok && f->is_chatlist && f->id == 3UL && f->flags == 0UL &&
         f->first == 4UL && f->include_n == 1UL && f->exclude_n == 0UL &&
         folders.peers[4].constructor == TG_MTPROTO_PEER_USER_CONSTRUCTOR &&
         folders.peers[4].id_lo == 11UL;
    /* cut short: refused, not half read */
    ok = ok && tg_mtproto_parse_dialog_filters(
                   TG_MESSAGES_DIALOG_FILTERS_CONSTRUCTOR, buf, w.length - 4UL,
                   &folders) != TG_MTPROTO_TL_OK;
    if (!ok) {
        return 1;
    }
    return 0;
}

int tg_mtproto_login_self_test(void)
{
    static const unsigned char expected_send_code[] = {
        0x4fU, 0x24U, 0x77U, 0xa6U,
        0x0bU, '+', '1', '2', '3', '4', '5', '6', '7', '8', '9', '0',
        0x2aU, 0x00U, 0x00U, 0x00U,
        0x08U, 'a', 'p', 'i', 'h', 'a', 's', 'h', '1',
        0x00U, 0x00U, 0x00U,
        0x78U, 0x3dU, 0x25U, 0xadU,
        0x00U, 0x00U, 0x00U, 0x00U
    };
    static const unsigned char expected_sign_in[] = {
        0x51U, 0xa9U, 0x52U, 0x8dU,
        0x01U, 0x00U, 0x00U, 0x00U,
        0x02U, '+', '1', 0x00U,
        0x04U, 'h', 'a', 's', 'h', 0x00U, 0x00U, 0x00U,
        0x05U, '1', '2', '3', '4', '5', 0x00U, 0x00U
    };
    static const unsigned char srp_salt1[] = { 0x11U, 0x12U };
    static const unsigned char srp_salt2[] = { 0x21U, 0x22U, 0x23U };
    static const unsigned char srp_p[] = { 0x31U, 0x32U, 0x33U, 0x34U };
    static const unsigned char srp_b[] = { 0x41U, 0x42U, 0x43U };
    static const unsigned char srp_a[] = { 0x51U, 0x52U, 0x53U, 0x54U };
    unsigned char query[128];
    unsigned char initialized[192];
    unsigned char wrapped[160];
    unsigned char rpc[64];
    unsigned char peer_rpc[512];
    unsigned char m1[TG_MTPROTO_SHA256_LENGTH];
    char error_text[32];
    long error_code;
    tg_mtproto_bad_msg_notification bad_msg;
    tg_mtproto_config_summary config;
    tg_mtproto_dialog_peer_list peer_list;
    tg_mtproto_dialogs_summary dialogs;
    static tg_mtproto_message_text_list text_list;
    tg_mtproto_peer_cache peer_cache;
    tg_mtproto_messages_summary messages;
    tg_mtproto_password_summary password;
    tg_mtproto_rpc_result result;
    tg_mtproto_sent_code sent_code;
    tg_mtproto_updates_summary updates;
    tg_mtproto_user_summary user;
    tg_mtproto_tl_writer writer;

    if (tg_peer_notify_self_test() != 0 ||
        tg_entity_marker_self_test() != 0 || tg_poll_self_test() != 0 ||
        tg_forum_self_test() != 0 || tg_dialog_folder_self_test() != 0 ||
        tg_media_send_self_test() != 0 ||
        tg_peer_dialogs_cache_self_test() != 0) {
        return 2;
    }
#if !defined(TG_NO_GUI)
    if (tg_avatar_self_test() != 0 || tg_album_self_test() != 0) {
        return 2;
    }
#endif
    /* F9 chunk 2: the document label formatter (name + human size). */
    {
        tg_mtproto_document_meta d;
        char lbl[64];

        memset(&d, 0, sizeof(d));
        d.has_document = 1;
        d.size_lo = 2048UL; /* 2 KB */
        strcpy(d.file_name, "notes.txt");
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[File: notes.txt (2 KB)]") != 0) {
            puts("f9 self-test: document label (KB) mismatch");
            return 2;
        }
        d.size_lo = 5UL; /* 5 B */
        d.file_name[0] = '\0'; /* no name -> "File" */
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[File: File (5 B)]") != 0) {
            puts("f9 self-test: document label (no-name/B) mismatch");
            return 2;
        }
        d.size_hi = 0UL;
        d.size_lo = 3UL * 1048576UL; /* 3 MB */
        strcpy(d.file_name, "clip.mp4");
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[File: clip.mp4 (3 MB)]") != 0) {
            puts("f9 self-test: document label (MB) mismatch");
            return 2;
        }
        strcpy(lbl, "commento");
        tg_mtproto_append_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "commento\n[File: clip.mp4 (3 MB)]") != 0) {
            puts("f9 self-test: caption plus document label mismatch");
            return 2;
        }
    }

    /* 0.0.92: the kinds people recognise. The parser keeps the sticker emoji,
       the clip length and the geometry it used to walk past, and the label
       says what the thing is instead of naming a .webp nobody asked about. */
    {
        tg_mtproto_document_meta d;
        char lbl[80];

        /* A sticker is its emoji, with no name and no size. */
        memset(&d, 0, sizeof(d));
        d.has_document = 1;
        d.size_lo = 14336UL;
        strcpy(d.file_name, "sticker.webp");
        d.kind = tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_STICKER |
                                             TG_MTPROTO_DOC_ATTR_IMAGE);
        strcpy(d.alt, "\xf0\x9f\x98\x80"); /* grinning face */
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[Sticker \xf0\x9f\x98\x80]") != 0) {
            puts("0.0.92 self-test: sticker label mismatch");
            return 2;
        }
        d.alt[0] = '\0'; /* a pack with no alt still reads as a sticker */
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[Sticker]") != 0) {
            puts("0.0.92 self-test: sticker label without alt mismatch");
            return 2;
        }

        /* Video and GIF differ only by the animated attribute. */
        memset(&d, 0, sizeof(d));
        d.has_document = 1;
        d.size_lo = 3UL * 1048576UL;
        strcpy(d.file_name, "VID_0001.mp4");
        d.kind = tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_VIDEO);
        d.duration = 92UL;
        d.width = 640UL;
        d.height = 360UL;
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[Video 1:32 640x360 (3 MB)]") != 0) {
            puts("0.0.92 self-test: video label mismatch");
            return 2;
        }
        d.kind = tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_VIDEO |
                                             TG_MTPROTO_DOC_ATTR_ANIMATED);
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[GIF 1:32 640x360 (3 MB)]") != 0) {
            puts("0.0.92 self-test: gif label mismatch");
            return 2;
        }
        d.duration = 3725UL; /* past the hour: h:mm:ss */
        d.kind = tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_VIDEO);
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[Video 1:02:05 640x360 (3 MB)]") != 0) {
            puts("0.0.92 self-test: long video label mismatch");
            return 2;
        }

        /* Voice keeps no name; music keeps its own. */
        memset(&d, 0, sizeof(d));
        d.has_document = 1;
        d.size_lo = 30UL * 1024UL;
        strcpy(d.file_name, "audio.ogg");
        d.duration = 7UL;
        d.kind = tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_VOICE);
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[Voice 0:07 (30 KB)]") != 0) {
            puts("0.0.92 self-test: voice label mismatch");
            return 2;
        }
        strcpy(d.file_name, "song.mp3");
        d.duration = 225UL;
        d.size_lo = 5UL * 1048576UL;
        d.kind = tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_AUDIO);
        tg_mtproto_format_document_label(&d, lbl, sizeof(lbl));
        if (strcmp(lbl, "[Audio: song.mp3 3:45 (5 MB)]") != 0) {
            puts("0.0.92 self-test: audio label mismatch");
            return 2;
        }

        /* A GIF arrives as video AND animated, a voice note as audio with the
           voice flag: the kind is a priority, not the attribute seen last. */
        if (tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_VIDEO |
                                        TG_MTPROTO_DOC_ATTR_ANIMATED) !=
                (unsigned char)TG_MTPROTO_DOC_KIND_GIF ||
            tg_mtproto_document_kind_of(TG_MTPROTO_DOC_ATTR_AUDIO |
                                        TG_MTPROTO_DOC_ATTR_VOICE) !=
                (unsigned char)TG_MTPROTO_DOC_KIND_VOICE ||
            tg_mtproto_document_kind_of(0UL) !=
                (unsigned char)TG_MTPROTO_DOC_KIND_FILE) {
            puts("0.0.92 self-test: document kind priority mismatch");
            return 2;
        }

        /* Durations arrive as IEEE 754 doubles and these lanes have no FPU to
           spare: 92.5 -> 92, 0.4 -> 0, and the high word carries it all. */
        if (tg_tl_double_seconds(0x40572000UL, 0UL) != 92UL ||
            tg_tl_double_seconds(0x3fd99999UL, 0x9999999aUL) != 0UL ||
            tg_tl_double_seconds(0x3ff00000UL, 0UL) != 1UL ||
            tg_tl_double_seconds(0UL, 0UL) != 0UL) {
            puts("0.0.92 self-test: TL double to seconds mismatch");
            return 2;
        }

        /* An alt cut mid-emoji by the fixed buffer must lose the whole
           codepoint, never leave half of one behind. */
        {
            char alt[8];

            strcpy(alt, "ab\xf0\x9f\x98");  /* 4 byte emoji, 3 bytes of it */
            tg_trim_utf8_tail(alt);
            if (strcmp(alt, "ab") != 0) {
                puts("0.0.92 self-test: utf-8 tail trim mismatch");
                return 2;
            }
            strcpy(alt, "a\xc3\xa8");        /* whole 2 byte sequence: kept */
            tg_trim_utf8_tail(alt);
            if (strcmp(alt, "a\xc3\xa8") != 0) {
                puts("0.0.92 self-test: utf-8 tail trim ate a whole codepoint");
                return 2;
            }
        }
    }

    /* 0.0.92 document thumbnails: a video's frame and a sticker's still are
       the same thumbs vector a Photo's sizes come from, so they go through
       the inline pipeline unchanged. What differs is one word on the wire:
       the location names the Document, not a Photo. */
    {
        unsigned char wire[256];
        unsigned char query[96];
        unsigned char ref[2];
        static const unsigned char stripped_thumb[5] = {
            0x01U, 0x08U, 0x0cU, 0xaaU, 0xbbU
        };
        tg_mtproto_tl_writer dw;
        tg_mtproto_tl_writer qw;
        tg_mtproto_tl_reader dr;
        tg_mtproto_document_meta doc;
        tg_mtproto_photo_meta thumb;
        tg_mtproto_tl_status ds;

        ref[0] = 0xa1U;
        ref[1] = 0xb2U;
        tg_mtproto_tl_writer_init(&dw, wire, sizeof(wire));
        ds = tg_mtproto_tl_write_u32(&dw, 0x8fd4c4d8UL); /* document */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 1UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u64(
            &dw, 0x11223344UL, 0x55667788UL);        /* id */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u64(
            &dw, 0x99aabbccUL, 0xddeeff00UL);        /* access_hash */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_bytes(
            &dw, ref, sizeof(ref));
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 0UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_write_string(&dw, "video/mp4");
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u64(
            &dw, 0UL, 3UL * 1048576UL);
        /* thumbs: one photoSize the pipeline can actually fetch */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, TG_VECTOR_CONSTRUCTOR);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 1UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, 0x75c78e60UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_write_string(&dw, "m");
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 320UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 180UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 9000UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 2UL);
        /* attributes: one video attribute, 4.0 seconds, 640x360 */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, TG_VECTOR_CONSTRUCTOR);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 1UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, 0x43c57c48UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 0UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u64(
            &dw, 0x40100000UL, 0UL);                 /* 4.0 as a double */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 640UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 360UL);
        if (ds != TG_MTPROTO_TL_OK) {
            puts("0.0.92 self-test: could not build the document wire");
            return 2;
        }
        memset(&thumb, 0, sizeof(thumb));
        tg_mtproto_tl_reader_init(&dr, wire, dw.length);
        if (tg_mtproto_read_document(&dr, &doc, &thumb) != TG_MTPROTO_TL_OK ||
            !doc.has_document) {
            puts("0.0.92 self-test: document with thumbs did not parse");
            return 2;
        }
        if (doc.kind != (unsigned char)TG_MTPROTO_DOC_KIND_VIDEO ||
            doc.duration != 4UL || doc.width != 640UL || doc.height != 360UL) {
            puts("0.0.92 self-test: video attributes were not kept");
            return 2;
        }
        /* The thumb wears the Document's identity, not one of its own. */
        if (!thumb.has_photo || !thumb.from_document ||
            thumb.id_hi != 0x11223344UL || thumb.id_lo != 0x55667788UL ||
            thumb.access_hash_hi != 0x99aabbccUL ||
            thumb.access_hash_lo != 0xddeeff00UL ||
            thumb.file_reference_len != sizeof(ref) ||
            thumb.file_reference[0] != 0xa1U ||
            thumb.dc_id != 2UL || strcmp(thumb.thumb_type, "m") != 0 ||
            thumb.width != 320UL || thumb.height != 180UL) {
            puts("0.0.92 self-test: document thumb identity wrong");
            return 2;
        }
        /* And the query asks for a document location, not a photo one. */
        tg_mtproto_tl_writer_init(&qw, query, sizeof(query));
        if (tg_mtproto_build_upload_get_photo(&qw, &thumb, 0UL, 4096UL) !=
            TG_MTPROTO_TL_OK) {
            puts("0.0.92 self-test: thumb query would not build");
            return 2;
        }
        if (query[8] != 0x84U || query[9] != 0x75U || query[10] != 0xd0U ||
            query[11] != 0xbaU) { /* inputDocumentFileLocation, LE */
            puts("0.0.92 self-test: thumb query used the photo location");
            return 2;
        }
        /* A sticker offers a thumbnail that looks downloadable and is not:
           Telegram serves it as WEBP under a plain photoSize. The vector is
           still walked, the emoji is still kept, but nothing is published to
           the photo pipeline, so no fetch is spent to reach a decode refusal
           and the bubble does not hold space open for a picture we cannot
           draw. Same wire as the video above, one attribute apart. */
        tg_mtproto_tl_writer_init(&dw, wire, sizeof(wire));
        ds = tg_mtproto_tl_write_u32(&dw, 0x8fd4c4d8UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 1UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u64(
            &dw, 0x11223344UL, 0x55667788UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u64(
            &dw, 0x99aabbccUL, 0xddeeff00UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_bytes(
            &dw, ref, sizeof(ref));
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 0UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_write_string(&dw, "image/webp");
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u64(
            &dw, 0UL, 14336UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, TG_VECTOR_CONSTRUCTOR);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 2UL);
        /* photoStrippedSize "s": the inline blurred preview, JPEG whatever the
           sticker is. The refusal below must keep these bytes. */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, 0xe0b0bc2eUL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_write_string(&dw, "s");
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_bytes(
            &dw, stripped_thumb, sizeof(stripped_thumb));
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, 0x75c78e60UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_write_string(&dw, "m");
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 320UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 320UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 24088UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 2UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, TG_VECTOR_CONSTRUCTOR);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 1UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, 0x6319d612UL);                      /* sticker attribute */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(&dw, 0UL);
        if (ds == TG_MTPROTO_TL_OK) ds = tg_write_string(
            &dw, "\xf0\x9f\x98\x80");                 /* alt: grinning face */
        if (ds == TG_MTPROTO_TL_OK) ds = tg_mtproto_tl_write_u32(
            &dw, 0xffb62b95UL);                      /* inputStickerSetEmpty */
        if (ds != TG_MTPROTO_TL_OK) {
            puts("0.0.92 self-test: could not build the sticker wire");
            return 2;
        }
        memset(&thumb, 0, sizeof(thumb));
        tg_mtproto_tl_reader_init(&dr, wire, dw.length);
        if (tg_mtproto_read_document(&dr, &doc, &thumb) != TG_MTPROTO_TL_OK ||
            doc.kind != (unsigned char)TG_MTPROTO_DOC_KIND_STICKER) {
            puts("0.0.92 self-test: sticker document did not parse");
            return 2;
        }
        if (strcmp(doc.alt, "\xf0\x9f\x98\x80") != 0) {
            puts("0.0.92 self-test: sticker lost its emoji");
            return 2;
        }
        if (thumb.has_photo || thumb.thumb_type[0] != '\0') {
            puts("0.0.92 self-test: sticker offered its WEBP thumb anyway");
            return 2;
        }
        if (thumb.stripped_len != sizeof(stripped_thumb) ||
            thumb.stripped[0] != 0x01U || thumb.stripped[4] != 0xbbU) {
            puts("0.0.92 self-test: sticker refusal lost the stripped bytes");
            return 2;
        }

        /* Where the system reads WEBP the same sticker offers its still:
           the "m" size, asked for as this document's thumbnail. */
        tg_mtproto_set_sticker_stills(1);
        memset(&thumb, 0, sizeof(thumb));
        tg_mtproto_tl_reader_init(&dr, wire, dw.length);
        if (tg_mtproto_read_document(&dr, &doc, &thumb) != TG_MTPROTO_TL_OK ||
            doc.kind != (unsigned char)TG_MTPROTO_DOC_KIND_STICKER ||
            !thumb.has_photo || !thumb.from_document ||
            strcmp(thumb.thumb_type, "m") != 0 || thumb.size != 24088UL ||
            thumb.width != 320UL || thumb.height != 320UL ||
            thumb.id_hi != doc.id_hi || thumb.id_lo != doc.id_lo ||
            thumb.stripped_len != sizeof(stripped_thumb)) {
            tg_mtproto_set_sticker_stills(0);
            puts("sticker self-test: the still was not offered");
            return 2;
        }
        tg_mtproto_set_sticker_stills(0);
        memset(&thumb, 0, sizeof(thumb));
        tg_mtproto_tl_reader_init(&dr, wire, dw.length);
        if (tg_mtproto_read_document(&dr, &doc, &thumb) != TG_MTPROTO_TL_OK ||
            thumb.has_photo) {
            puts("sticker self-test: the still stayed on after the switch");
            return 2;
        }

        /* Passing no thumb still walks the vector wire-exactly: the caller
           that wants no picture must read the same document as the one that
           does. Runs on the sticker wire, which also carries thumbs. */
        tg_mtproto_tl_reader_init(&dr, wire, dw.length);
        if (tg_mtproto_read_document(&dr, &doc, 0) != TG_MTPROTO_TL_OK ||
            doc.kind != (unsigned char)TG_MTPROTO_DOC_KIND_STICKER ||
            strcmp(doc.alt, "\xf0\x9f\x98\x80") != 0) {
            puts("0.0.92 self-test: skipping the thumbs broke the walk");
            return 2;
        }
    }

    /* 0.0.92 link previews: a pasted link used to draw as the bare URL, with
       the preview the server built for it skipped whole. Walk a synthetic
       webPage off the wire and check the two lines it adds, the flag order it
       depends on, and that the three empty forms stay silent. */
    {
        unsigned char wire[256];
        tg_mtproto_tl_writer ww;
        tg_mtproto_tl_reader wr;
        static tg_mtproto_message_text msg;
        static tg_mtproto_web_page page_out;
        tg_mtproto_tl_status ws;

        tg_mtproto_tl_writer_init(&ww, wire, sizeof(wire));
        ws = tg_mtproto_tl_write_u32(&ww, 0xe89c45b2UL); /* webPage */
        /* flags: type(0) site_name(1) title(2) description(3), no photo */
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 15UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u64(&ww, 0UL, 7UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww,
            "https://www.morphos-team.net/");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww,
            "morphos-team.net");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 0UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "article");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "MorphOS Team");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww,
            "MorphOS 3.19 released");
        /* Two paragraphs: the bubble takes the first line only. */
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww,
            "The team is pleased to announce.\nSecond paragraph.");
        if (ws != TG_MTPROTO_TL_OK) {
            puts("0.0.92 self-test: could not build the webPage wire");
            return 2;
        }
        memset(&msg, 0, sizeof(msg));
        strcpy(msg.text, "https://www.morphos-team.net/");
        msg.has_text = 1;
        tg_mtproto_tl_reader_init(&wr, wire, ww.length);
        tg_mtproto_append_web_page(&wr, &msg, &page_out);
        if (strcmp(msg.text,
                   "https://www.morphos-team.net/\n"
                   "[Link: MorphOS Team - MorphOS 3.19 released]\n"
                   "The team is pleased to announce.") != 0) {
            printf("0.0.92 self-test: web page preview is \"%s\"\n", msg.text);
            return 2;
        }
        if (msg.photo.has_photo) {
            puts("0.0.92 self-test: web page invented a photo");
            return 2;
        }
        /* 0.0.94: the page itself is handed over too, for a send answer that
           already carries it complete. */
        if (page_out.pending || page_out.id_hi != 0UL || page_out.id_lo != 7UL ||
            strcmp(page_out.text,
                   "[Link: MorphOS Team - MorphOS 3.19 released]\n"
                   "The team is pleased to announce.") != 0) {
            puts("0.0.94 self-test: the complete page was not handed over");
            return 2;
        }

        /* Title but no site name, and no description. */
        tg_mtproto_tl_writer_init(&ww, wire, sizeof(wire));
        ws = tg_mtproto_tl_write_u32(&ww, 0xe89c45b2UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 4UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u64(&ww, 0UL, 8UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "http://a.b/");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "a.b");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 0UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "Solo titolo");
        if (ws != TG_MTPROTO_TL_OK) {
            puts("0.0.92 self-test: could not build the title-only wire");
            return 2;
        }
        memset(&msg, 0, sizeof(msg));
        strcpy(msg.text, "http://a.b/");
        msg.has_text = 1;
        tg_mtproto_tl_reader_init(&wr, wire, ww.length);
        tg_mtproto_append_web_page(&wr, &msg, &page_out);
        if (strcmp(msg.text, "http://a.b/\n[Link: Solo titolo]") != 0) {
            printf("0.0.92 self-test: title-only preview is \"%s\"\n",
                   msg.text);
            return 2;
        }

        /* The server is still fetching it: say nothing rather than guess. */
        tg_mtproto_tl_writer_init(&ww, wire, sizeof(wire));
        ws = tg_mtproto_tl_write_u32(&ww, 0xb0d13e47UL); /* webPagePending */
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 0UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u64(&ww, 0UL, 9UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 0UL);
        if (ws != TG_MTPROTO_TL_OK) {
            puts("0.0.92 self-test: could not build the pending wire");
            return 2;
        }
        memset(&msg, 0, sizeof(msg));
        strcpy(msg.text, "http://a.b/");
        msg.has_text = 1;
        tg_mtproto_tl_reader_init(&wr, wire, ww.length);
        tg_mtproto_append_web_page(&wr, &msg, &page_out);
        if (strcmp(msg.text, "http://a.b/") != 0) {
            printf("0.0.92 self-test: pending preview wrote \"%s\"\n",
                   msg.text);
            return 2;
        }
        if (!page_out.pending || page_out.id_lo != 9UL ||
            page_out.text[0] != '\0') {
            puts("0.0.94 self-test: the pending page was not handed over");
            return 2;
        }
    }

    /* The page's address is kept, and stands under the preview when the
       message does not show it: a link hidden behind a word had nothing to
       click. */
    {
        unsigned char wire[512];
        tg_mtproto_tl_writer ww;
        tg_mtproto_tl_reader wr;
        static tg_mtproto_message_text msg;
        static tg_mtproto_web_page page;
        char suffix[TG_MTPROTO_WEBPAGE_SUFFIX_MAX];
        char long_url[300];
        tg_mtproto_tl_status ws;
        int pass;

        for (pass = 0; pass < 3; ++pass) {
            /* 0: an article; 1: the page is a picture; 2: an address too
               long to keep whole. */
            memset(long_url, 'a', sizeof(long_url) - 1U);
            memcpy(long_url, "https://x.y/", 12U);
            long_url[sizeof(long_url) - 1U] = '\0';
            tg_mtproto_tl_writer_init(&ww, wire, sizeof(wire));
            ws = tg_mtproto_tl_write_u32(&ww, 0xe89c45b2UL);
            if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 5UL);
            if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u64(&ww, 0UL, 20UL);
            if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww,
                pass == 2 ? long_url : "https://Example.org/Page/");
            if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "example.org");
            if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 0UL);
            if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww,
                pass == 1 ? "photo" : "article");
            if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "Titolo");
            if (ws != TG_MTPROTO_TL_OK) {
                return 2;
            }
            tg_mtproto_tl_reader_init(&wr, wire, ww.length);
            if (tg_mtproto_read_web_page(&wr, &page) != TG_MTPROTO_TL_OK ||
                strcmp(page.text, "[Link: Titolo]") != 0 ||
                strcmp(page.url, pass == 2 ? ""
                                           : "https://Example.org/Page/") != 0 ||
                page.opens_link != (pass == 0)) {
                printf("link self-test: page %d kept \"%s\" (%d)\n", pass,
                       page.url, page.opens_link);
                return 2;
            }
        }
        /* An article with its address. A message that hides the link gets
           the address; one that shows it, in whatever case and with or
           without the scheme or the last slash, does not. */
        tg_mtproto_tl_writer_init(&ww, wire, sizeof(wire));
        ws = tg_mtproto_tl_write_u32(&ww, 0xe89c45b2UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 4UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u64(&ww, 0UL, 21UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww,
            "https://Example.org/Page/");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "example.org");
        if (ws == TG_MTPROTO_TL_OK) ws = tg_mtproto_tl_write_u32(&ww, 0UL);
        if (ws == TG_MTPROTO_TL_OK) ws = tg_write_string(&ww, "Titolo");
        tg_mtproto_tl_reader_init(&wr, wire, ww.length);
        if (ws != TG_MTPROTO_TL_OK ||
            tg_mtproto_read_web_page(&wr, &page) != TG_MTPROTO_TL_OK ||
            !page.opens_link) {
            return 2;
        }
        if (!tg_mtproto_web_page_suffix(&page, "leggi qui", 400UL, suffix,
                                        sizeof(suffix)) ||
            strcmp(suffix, "[Link: Titolo]\nhttps://Example.org/Page/") != 0 ||
            !tg_mtproto_web_page_suffix(&page, "vedi EXAMPLE.ORG/page ok",
                                        400UL, suffix, sizeof(suffix)) ||
            strcmp(suffix, "[Link: Titolo]") != 0 ||
            !tg_mtproto_web_page_suffix(&page, "http://example.org/Page/",
                                        400UL, suffix, sizeof(suffix)) ||
            strcmp(suffix, "[Link: Titolo]") != 0 ||
            /* another page of the same site is not this address */
            !tg_mtproto_web_page_suffix(&page, "example.org/pag", 400UL,
                                        suffix, sizeof(suffix)) ||
            strcmp(suffix, "[Link: Titolo]\nhttps://Example.org/Page/") != 0 ||
            /* no room for the whole address: the label alone, and no link */
            tg_mtproto_web_page_suffix(&page, "leggi qui", 30UL, suffix,
                                       sizeof(suffix)) ||
            strcmp(suffix, "[Link: Titolo]") != 0) {
            printf("link self-test: suffix is \"%s\"\n", suffix);
            return 2;
        }
        /* Through the message reader: the hidden link's address under the
           label; no picture here, so nothing for a click on one to open. */
        memset(&msg, 0, sizeof(msg));
        strcpy(msg.text, "leggi qui");
        msg.has_text = 1;
        tg_mtproto_tl_reader_init(&wr, wire, ww.length);
        tg_mtproto_append_web_page(&wr, &msg, 0);
        if (strcmp(msg.text,
                   "leggi qui\n[Link: Titolo]\nhttps://Example.org/Page/") != 0 ||
            msg.photo_is_link) {
            printf("link self-test: hidden link reads \"%s\"\n", msg.text);
            return 2;
        }
    }

    /* 0.0.9 photo metadata: parse a full layer-214 Photo, select the nearest
       bounded server thumb (including a progressive size), then pin the
       inputPhotoFileLocation byte layout. */
    {
        unsigned char photo_wire[256];
        unsigned char query[80];
        unsigned char ref_byte[1];
        static const unsigned char stripped_thumb[5] = {
            0x01U, 0x08U, 0x0cU, 0xaaU, 0xbbU
        };
        tg_mtproto_tl_writer pw;
        tg_mtproto_tl_writer qw;
        tg_mtproto_tl_reader pr;
        tg_mtproto_photo_meta photo;
        tg_mtproto_tl_status ps;
        const char *expected_inline_type;
        unsigned long expected_inline_width;
        unsigned long expected_inline_height;
        unsigned long expected_inline_size;
        const char *expected_large_type;
        unsigned long expected_large_width;
        unsigned long expected_large_height;
        unsigned long expected_large_size;
        int progressive_found;
        unsigned long variant_at;

        ref_byte[0] = 0xfeU;
#if defined(__m68k__)
        expected_inline_type = "m";
        expected_inline_width = 160UL;
        expected_inline_height = 100UL;
        expected_inline_size = 50000UL;
        expected_large_type = "m";
        expected_large_width = 160UL;
        expected_large_height = 100UL;
        expected_large_size = 50000UL;
#else
        expected_inline_type = "y";
        expected_inline_width = 1280UL;
        expected_inline_height = 800UL;
        expected_inline_size = 900000UL;
        expected_large_type = "y";
        expected_large_width = 1280UL;
        expected_large_height = 800UL;
        expected_large_size = 900000UL;
#endif
        tg_mtproto_tl_writer_init(&pw, photo_wire, sizeof(photo_wire));
        ps = tg_mtproto_tl_write_u32(&pw, 0xfb197a65UL); /* photo */
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 0UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u64(
            &pw, 0x01020304UL, 0x05060708UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u64(
            &pw, 0x0a0b0c0dUL, 0x0e0f1011UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_bytes(
            &pw, ref_byte, sizeof(ref_byte));
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 123UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(
            &pw, TG_VECTOR_CONSTRUCTOR);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 5UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(
            &pw, 0xe0b0bc2eUL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_write_string(&pw, "i");
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_bytes(
            &pw, stripped_thumb, sizeof(stripped_thumb));
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(
            &pw, 0x75c78e60UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_write_string(&pw, "s");
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 80UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 50UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 10000UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(
            &pw, 0x75c78e60UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_write_string(&pw, "m");
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 160UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 100UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 50000UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(
            &pw, 0xfa3efb95UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_write_string(&pw, "x");
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 800UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 500UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(
            &pw, TG_VECTOR_CONSTRUCTOR);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 2UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 120000UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 500000UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(
            &pw, 0x75c78e60UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_write_string(&pw, "y");
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 1280UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 800UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 900000UL);
        if (ps == TG_MTPROTO_TL_OK) ps = tg_mtproto_tl_write_u32(&pw, 4UL);
        if (ps != TG_MTPROTO_TL_OK) {
            puts("photo self-test: fixture build failed");
            return 2;
        }
        tg_mtproto_tl_reader_init(&pr, photo_wire, pw.length);
        progressive_found = 0;
        if (tg_mtproto_read_photo(&pr, &photo) == TG_MTPROTO_TL_OK) {
            for (variant_at = 0UL; variant_at < photo.variant_count;
                 ++variant_at) {
                if (strcmp(photo.variants[variant_at].type, "x") == 0 &&
                    photo.variants[variant_at].progressive) {
                    progressive_found = 1;
                }
            }
        } else {
            puts("photo self-test: Photo parse failed");
            return 2;
        }
        if (
            pr.offset != pw.length || !photo.has_photo ||
            strcmp(photo.thumb_type, expected_inline_type) != 0 ||
            photo.width != expected_inline_width ||
            photo.height != expected_inline_height ||
            photo.size != expected_inline_size ||
            !photo.has_large ||
            strcmp(photo.large_thumb_type, expected_large_type) != 0 ||
            photo.large_width != expected_large_width ||
            photo.large_height != expected_large_height ||
            photo.large_size != expected_large_size ||
            photo.variant_count != 4UL || !progressive_found ||
            photo.dc_id != 4UL || photo.file_reference_len != 1UL ||
            photo.file_reference[0] != 0xfeU ||
            photo.stripped_len != sizeof(stripped_thumb) ||
            memcmp(photo.stripped, stripped_thumb,
                   sizeof(stripped_thumb)) != 0) {
            puts("photo self-test: Photo parse/selection mismatch");
            return 2;
        }
        tg_mtproto_tl_writer_init(&qw, query, sizeof(query));
        if (tg_mtproto_build_upload_get_photo(&qw, &photo, 0UL, 65536UL) !=
                TG_MTPROTO_TL_OK ||
            qw.length != 48UL || query[0] != 0xbeU || query[3] != 0xbeU ||
            query[8] != 0xfeU || query[9] != 0x1fU ||
            query[10] != 0x18U || query[11] != 0x40U ||
            query[28] != 0x01U || query[29] != 0xfeU ||
            query[32] != 0x01U ||
            query[33] != (unsigned char)expected_inline_type[0] ||
            query[44] != 0x00U || query[46] != 0x01U) {
            puts("photo self-test: getFile(photo) layout mismatch");
            return 2;
        }
    }

    /* F9 chunk 1: byte-verify the document TL (layer-214 shapes). */    /* F9 chunk 1: byte-verify the document TL (layer-214 shapes). */
    {
        unsigned char q[160];
        tg_mtproto_tl_writer w;
        static const unsigned char part_expected[20] = {
            0x21, 0xa6, 0x04, 0xb3,                         /* saveFilePart */
            0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, /* file_id */
            0x02, 0x00, 0x00, 0x00,                         /* part 2 */
            0x03, 0xaa, 0xbb, 0xcc                          /* bytes {3} */
        };
        static const unsigned char part_data[3] = { 0xaa, 0xbb, 0xcc };
        static const unsigned char big_part_expected[24] = {
            0x3d, 0x67, 0x7b, 0xde,                         /* saveBigFilePart */
            0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, /* file_id */
            0x02, 0x00, 0x00, 0x00,                         /* part 2 */
            0x09, 0x00, 0x00, 0x00,                         /* total 9 */
            0x03, 0xaa, 0xbb, 0xcc                          /* bytes {3} */
        };
        tg_mtproto_document_meta doc;

        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_upload_save_file_part(&w, 0x11223344UL,
                                                   0x55667788UL, 2UL,
                                                   part_data, 3UL) !=
                TG_MTPROTO_TL_OK ||
            w.length != sizeof(part_expected) ||
            memcmp(q, part_expected, sizeof(part_expected)) != 0) {
            puts("f9 self-test: saveFilePart bytes mismatch");
            return 2;
        }
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_upload_save_big_file_part(
                &w, 0x11223344UL, 0x55667788UL, 2UL, 9UL,
                part_data, 3UL) != TG_MTPROTO_TL_OK ||
            w.length != sizeof(big_part_expected) ||
            memcmp(q, big_part_expected, sizeof(big_part_expected)) != 0) {
            puts("f9 self-test: saveBigFilePart bytes mismatch");
            return 2;
        }
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_upload_save_big_file_part(
                &w, 0x11223344UL, 0x55667788UL, 9UL, 9UL,
                part_data, 3UL) != TG_MTPROTO_TL_INVALID_ARGUMENT) {
            puts("f9 self-test: saveBigFilePart accepted part == total");
            return 2;
        }
        memset(&doc, 0, sizeof(doc));
        doc.has_document = 1;
        doc.id_hi = 0x01020304UL;
        doc.id_lo = 0x05060708UL;
        doc.access_hash_hi = 0x0a0b0c0dUL;
        doc.access_hash_lo = 0x0e0f1011UL;
        doc.file_reference[0] = 0xfe;
        doc.file_reference_len = 1UL;
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_upload_get_document(&w, &doc, 0UL, 65536UL) !=
                TG_MTPROTO_TL_OK ||
            w.length != 48UL ||
            q[0] != 0xbeU || q[3] != 0xbeU ||        /* upload.getFile */
            q[8] != 0x84U || q[9] != 0x75U ||        /* inputDocFileLoc LE */
            q[10] != 0xd0U || q[11] != 0xbaU ||
            q[28] != 0x01U || q[29] != 0xfeU ||      /* ref: len 1 + 0xfe */
            q[44] != 0x00U || q[46] != 0x01U) {      /* limit 65536 LE */
            puts("f9 self-test: getFile(document) layout mismatch");
            return 2;
        }
        /* no file_reference -> must refuse before the wire */
        doc.file_reference_len = 0UL;
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_upload_get_document(&w, &doc, 0UL, 65536UL) !=
            TG_MTPROTO_TL_INVALID_ARGUMENT) {
            puts("f9 self-test: missing file_reference must be rejected");
            return 2;
        }
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_messages_send_media_document(
                &w, TG_PEER_USER_CONSTRUCTOR, 0UL, 1UL, 0UL, 2UL, 1,
                0x0000deadUL, 0x0000beefUL, 3UL, "b.txt", "text/plain", 0,
                0x11UL, 0x22UL) != TG_MTPROTO_TL_OK ||
            q[0] != 0xc1U || q[1] != 0xd9U ||        /* sendMedia LAYER 214 */
            q[2] != 0x55U || q[3] != 0xacU ||
            q[28] != 0x30U || q[29] != 0x93U ||      /* inputMediaUploadedDoc */
            q[30] != 0x7cU || q[31] != 0x03U ||
            q[32] != 0x10U ||                        /* force_file flag */
            q[36] != 0x7fU || q[37] != 0xf2U) {      /* inputFile LE */
            puts("f9 self-test: sendMedia(document) layout mismatch");
            return 2;
        }
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_messages_send_media_photo(
                &w, TG_PEER_USER_CONSTRUCTOR, 0UL, 1UL, 0UL, 2UL, 1,
                0x0000deadUL, 0x0000beefUL, 3UL, "p.jpg", 0,
                0x11UL, 0x22UL) != TG_MTPROTO_TL_OK ||
            w.length != 76UL ||
            q[0] != 0xc1U || q[1] != 0xd9U || q[2] != 0x55U ||
            q[3] != 0xacU ||
            q[28] != 0x04U || q[29] != 0x7dU ||
            q[30] != 0x28U || q[31] != 0x1eU ||
            q[32] != 0x00U ||
            q[36] != 0x7fU || q[37] != 0xf2U ||
            q[38] != 0x2fU || q[39] != 0xf5U ||
            q[48] != 0x03U || q[52] != 0x05U ||
            q[53] != (unsigned char)'p' ||
            q[60] != 0x00U || q[64] != 0x00U ||
            q[68] != 0x22U || q[72] != 0x11U) {
            puts("photo send self-test: sendMedia(photo) layout mismatch");
            return 2;
        }
        /* Caption run (0.0.91): "Hi!" lands in the message field. A 3-byte
           TL string is 1 length byte + 3 bytes, already a multiple of four,
           so it fills exactly the four bytes the empty string used and the
           random_id stays put. */
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_messages_send_media_photo(
                &w, TG_PEER_USER_CONSTRUCTOR, 0UL, 1UL, 0UL, 2UL, 1,
                0x0000deadUL, 0x0000beefUL, 3UL, "p.jpg", "Hi!",
                0x11UL, 0x22UL) != TG_MTPROTO_TL_OK ||
            w.length != 76UL ||
            q[64] != 0x03U ||
            q[65] != (unsigned char)'H' ||
            q[66] != (unsigned char)'i' ||
            q[67] != (unsigned char)'!' ||
            q[68] != 0x22U || q[72] != 0x11U) {
            puts("photo caption self-test: caption bytes mismatch");
            return 2;
        }
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_messages_send_media_big_document(
                &w, TG_PEER_USER_CONSTRUCTOR, 0UL, 1UL, 0UL, 2UL, 1,
                0x0000deadUL, 0x0000beefUL, 9UL, "b.bin",
                "application/octet-stream", "Hi!", 0x11UL, 0x22UL) !=
                TG_MTPROTO_TL_OK ||
            q[36] != 0xb5U || q[37] != 0x0bU ||
            q[38] != 0x4fU || q[39] != 0xfaU) {
            puts("f9 self-test: inputFileBig layout mismatch");
            return 2;
        }
    }

    /* Avatar v2: byte-verify upload.getFile(inputPeerPhotoFileLocation) --
       especially the 8-byte offset (the wire trap) and the tail layout. */
    {
        unsigned char q[64];
        tg_mtproto_tl_writer w;

        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_upload_get_peer_photo(
                &w, TG_PEER_USER_CONSTRUCTOR, 0x00000001UL, 0x02030405UL,
                0x0a0b0c0dUL, 0x0e0f1011UL, 1, 0x55667788UL, 0x11223344UL,
                0UL, 65536UL) != TG_MTPROTO_TL_OK ||
            w.length != 56UL ||
            q[0] != 0xbeU || q[1] != 0x35U || q[2] != 0x53U || q[3] != 0xbeU ||
            q[8] != 0x99U || q[9] != 0x7eU || q[10] != 0x25U ||
            q[11] != 0x37U ||
            q[36] != 0x44U || q[37] != 0x33U || q[38] != 0x22U ||
            q[44] != 0x00U || q[48] != 0x00U || q[51] != 0x00U ||
            q[52] != 0x00U || q[53] != 0x00U || q[54] != 0x01U ||
            q[55] != 0x00U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&w, q, sizeof(q));
        if (tg_mtproto_build_upload_get_peer_photo(
                &w, TG_PEER_USER_CONSTRUCTOR, 0UL, 1UL, 0UL, 0UL, 1, 0UL, 1UL,
                0UL, 12345UL) != TG_MTPROTO_TL_INVALID_ARGUMENT) {
            return 2;
        }
    }

    /* Avatar v1: byte-verified userProfilePhoto capture (photo_id lo/hi wire
       order, stripped thumb via TL bytes short-form + padding, dc_id). */
    {
        static const unsigned char photo_blob[] = {
            0x06, 0xf7, 0xd1, 0x82,             /* userProfilePhoto (LE) */
            0x02, 0x00, 0x00, 0x00,             /* flags: stripped_thumb */
            0x44, 0x33, 0x22, 0x11,             /* photo_id lo */
            0x88, 0x77, 0x66, 0x55,             /* photo_id hi */
            0x03, 0x01, 0x08, 0x08,             /* bytes len 3: 01 08 08 */
            0x04, 0x00, 0x00, 0x00              /* dc_id = 4 */
        };
        tg_mtproto_tl_reader reader;
        tg_mtproto_user_summary u;

        memset(&u, 0, sizeof(u));
        tg_mtproto_tl_reader_init(&reader, photo_blob, sizeof(photo_blob));
        if (tg_read_user_profile_photo(&reader, &u) != TG_MTPROTO_TL_OK ||
            u.photo_id_hi != 0x55667788UL || u.photo_id_lo != 0x11223344UL ||
            u.photo_dc_id != 4UL || u.stripped_len != 3UL ||
            u.stripped[0] != 0x01U || u.stripped[1] != 0x08U ||
            u.stripped[2] != 0x08U || reader.offset != sizeof(photo_blob)) {
            return 2;
        }
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_auth_send_code(&writer, "+1234567890", 42UL,
                                        "apihash1") != TG_MTPROTO_TL_OK ||
        writer.length != sizeof(expected_send_code) ||
        memcmp(query, expected_send_code, sizeof(expected_send_code)) != 0) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, wrapped, sizeof(wrapped));
    if (tg_mtproto_build_invoke_with_layer(&writer, TG_MTPROTO_CURRENT_LAYER,
                                           query,
                                           sizeof(expected_send_code)) !=
            TG_MTPROTO_TL_OK ||
        writer.length != sizeof(expected_send_code) + 8UL ||
        wrapped[0] != 0x0dU || wrapped[1] != 0x0dU ||
        wrapped[2] != 0x9bU || wrapped[3] != 0xdaU ||
        wrapped[4] != 214U) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, initialized, sizeof(initialized));
    if (tg_mtproto_build_init_connection(&writer, 42UL, "Amiga",
                                         "portable", "0.1", "en", query,
                                         sizeof(expected_send_code)) !=
            TG_MTPROTO_TL_OK ||
        initialized[0] != 0xa9U || initialized[1] != 0x5eU ||
        initialized[2] != 0xcdU || initialized[3] != 0xc1U) {
        return 2;
    }
    /* After flags and api_id come device_model "Amiga" (8 bytes padded),
       system_version "portable" (12) and app_version "0.1" (4), so offset 36
       is system_lang_code, then lang_pack and lang_code: pin the full
       locale that makes Telegram deliver the login code, the empty language
       pack and the short lang_code. */
    if (initialized[36] != 5U || memcmp(initialized + 37, "en-US", 5) != 0 ||
        initialized[44] != 0U ||
        initialized[48] != 2U || memcmp(initialized + 49, "en", 2) != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_auth_sign_in(&writer, "+1", "hash", "12345") !=
            TG_MTPROTO_TL_OK ||
        writer.length != sizeof(expected_sign_in) ||
        memcmp(query, expected_sign_in, sizeof(expected_sign_in)) != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_RPC_RESULT_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x11223344UL, 0x55667788UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0x5e002502UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_rpc_result(rpc, writer.length, &result) !=
            TG_MTPROTO_TL_OK ||
        result.request_msg_id_hi != 0x11223344UL ||
        result.request_msg_id_lo != 0x55667788UL ||
        result.result_constructor != 0x5e002502UL ||
        result.result_body_length != 4UL) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_RPC_ERROR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 400UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "PHONE_NUMBER_INVALID") !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_rpc_error(rpc, writer.length, &error_code,
                                   error_text, sizeof(error_text)) !=
            TG_MTPROTO_TL_OK ||
        error_code != 400L ||
        strcmp(error_text, "PHONE_NUMBER_INVALID") != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_BAD_SERVER_SALT_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x01020304UL, 0x05060708UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 48UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x99aabbccUL, 0xddeeff00UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_bad_msg_notification(rpc, writer.length, &bad_msg) !=
            TG_MTPROTO_TL_OK ||
        bad_msg.error_code != 48UL ||
        bad_msg.new_server_salt_hi != 0x99aabbccUL ||
        bad_msg.new_server_salt_lo != 0xddeeff00UL ||
        !bad_msg.has_new_server_salt) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0x3dbb5986UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 5UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "hash") != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_auth_sent_code(TG_AUTH_SENT_CODE_CONSTRUCTOR, rpc,
                                        writer.length, &sent_code) !=
            TG_MTPROTO_TL_OK ||
        sent_code.type_constructor != 0x3dbb5986UL ||
        sent_code.type_length != 5UL ||
        !sent_code.has_type_length ||
        strcmp(sent_code.phone_code_hash, "hash") != 0) {
        return 2;
    }
    /* auth.resendCode, and the two sentCode fields behind it: the route it
       would take (flags.1 next_type) and the wait before asking (flags.2). */
    {
        static const unsigned char expected_resend[] = {
            0x23U, 0x75U, 0xe4U, 0xcaU,
            0x00U, 0x00U, 0x00U, 0x00U,
            0x02U, '+', '1', 0x00U,
            0x04U, 'h', 'a', 's', 'h', 0x00U, 0x00U, 0x00U
        };

        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_auth_resend_code(&writer, "+1", "hash") !=
                TG_MTPROTO_TL_OK ||
            writer.length != sizeof(expected_resend) ||
            memcmp(query, expected_resend, sizeof(expected_resend)) != 0) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
        if (tg_mtproto_tl_write_u32(&writer, 6UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x3dbb5986UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 5UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "hash") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x72a3158cUL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 60UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_auth_sent_code(TG_AUTH_SENT_CODE_CONSTRUCTOR, rpc,
                                            writer.length, &sent_code) !=
                TG_MTPROTO_TL_OK ||
            !sent_code.has_next_type ||
            sent_code.next_type != 0x72a3158cUL ||
            !sent_code.has_timeout || sent_code.timeout != 60UL ||
            strcmp(sent_code.phone_code_hash, "hash") != 0) {
            return 2;
        }
    }

    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_help_get_config(&writer) != TG_MTPROTO_TL_OK ||
        writer.length != 4UL ||
        query[0] != 0x6bU || query[1] != 0x18U ||
        query[2] != 0xf9U || query[3] != 0xc4U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_account_get_password(&writer) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 4UL ||
        query[0] != 0xf5U || query[1] != 0x30U ||
        query[2] != 0x8aU || query[3] != 0x54U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_users_get_self(&writer) != TG_MTPROTO_TL_OK ||
        writer.length != 16UL ||
        query[0] != 0x48U || query[1] != 0xa5U ||
        query[2] != 0x91U || query[3] != 0x0dU ||
        query[12] != 0x3fU || query[13] != 0xb1U ||
        query[14] != 0xc1U || query[15] != 0xf7U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_contacts_search(&writer, "mario", 10UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 16UL ||
        query[0] != 0xd8U || query[1] != 0x12U ||
        query[2] != 0xf8U || query[3] != 0x11U ||
        query[4] != 5U || memcmp(query + 5U, "mario", 5U) != 0 ||
        query[12] != 10U || query[13] != 0U ||
        query[14] != 0U || query[15] != 0U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_auth_sign_up(&writer, "+1234567890", "hash",
                                      "Amiga", "") != TG_MTPROTO_TL_OK ||
        writer.length != 40UL ||
        query[0] != 0x17U || query[1] != 0xb7U ||
        query[2] != 0xc7U || query[3] != 0xaaU ||
        query[4] != 0x01U || query[5] != 0x00U ||
        query[6] != 0x00U || query[7] != 0x00U) {
        return 2;
    }

    memset(m1, 0x61, sizeof(m1));
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_auth_check_password_empty(&writer) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 8UL ||
        query[0] != 0x16U || query[1] != 0x4dU ||
        query[2] != 0x8bU || query[3] != 0xd1U ||
        query[4] != 0x58U || query[5] != 0xf6U ||
        query[6] != 0x80U || query[7] != 0x98U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_auth_check_password_srp(
            &writer, 0x01020304UL, 0x05060708UL, srp_a, sizeof(srp_a),
            m1) != TG_MTPROTO_TL_OK ||
        writer.length != 60UL ||
        query[0] != 0x16U || query[1] != 0x4dU ||
        query[2] != 0x8bU || query[3] != 0xd1U ||
        query[4] != 0x82U || query[5] != 0xf0U ||
        query[6] != 0x7fU || query[7] != 0xd2U ||
        query[8] != 0x08U || query[9] != 0x07U ||
        query[10] != 0x06U || query[11] != 0x05U ||
        query[12] != 0x04U || query[13] != 0x03U ||
        query[14] != 0x02U || query[15] != 0x01U ||
        query[16] != sizeof(srp_a) ||
        memcmp(query + 17U, srp_a, sizeof(srp_a)) != 0 ||
        query[24] != TG_MTPROTO_SHA256_LENGTH ||
        memcmp(query + 25U, m1, sizeof(m1)) != 0) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_dialogs(&writer, 20UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 36UL || /* +4: flags bit1 + folder_id 0 (main) */
        query[0] != 0x4fU || query[1] != 0xcbU ||
        query[2] != 0xf4U || query[3] != 0xa0U ||
        query[4] != 0x02U || query[5] != 0x00U || /* flags: folder_id set */
        query[8] != 0x00U ||                      /* folder_id: main */
        query[20] != 0xeaU || query[21] != 0x18U ||
        query[22] != 0x3bU || query[23] != 0x7fU ||
        query[24] != 20U) {
        return 2;
    }
    /* messages.getPeerDialogs builder: one user InputDialogPeer, read back to
       confirm the wire layout (constructor / vector / inputDialogPeer / peer). */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_peer_dialogs(
            &writer, TG_PEER_USER_CONSTRUCTOR, 0UL, 0x00ABCDEFUL, 0x11223344UL,
            0x55667788UL, 1) != TG_MTPROTO_TL_OK ||
        writer.length != 36UL) {
        return 2;
    }
    {
        tg_mtproto_tl_reader reader;
        unsigned long w0, w1, w2, w3, w4;
        unsigned long id_hi, id_lo, ah_hi, ah_lo;

        tg_mtproto_tl_reader_init(&reader, query, writer.length);
        if (tg_mtproto_tl_read_u32(&reader, &w0) != TG_MTPROTO_TL_OK ||
            w0 != TG_MESSAGES_GET_PEER_DIALOGS_CONSTRUCTOR ||
            tg_mtproto_tl_read_u32(&reader, &w1) != TG_MTPROTO_TL_OK ||
            w1 != TG_VECTOR_CONSTRUCTOR ||
            tg_mtproto_tl_read_u32(&reader, &w2) != TG_MTPROTO_TL_OK ||
            w2 != 1UL ||
            tg_mtproto_tl_read_u32(&reader, &w3) != TG_MTPROTO_TL_OK ||
            w3 != TG_INPUT_DIALOG_PEER_CONSTRUCTOR ||
            tg_mtproto_tl_read_u32(&reader, &w4) != TG_MTPROTO_TL_OK ||
            w4 != TG_INPUT_PEER_USER_CONSTRUCTOR ||
            tg_mtproto_tl_read_u64(&reader, &id_hi, &id_lo) != TG_MTPROTO_TL_OK ||
            id_hi != 0UL || id_lo != 0x00ABCDEFUL ||
            tg_mtproto_tl_read_u64(&reader, &ah_hi, &ah_lo) !=
                TG_MTPROTO_TL_OK ||
            ah_hi != 0x11223344UL || ah_lo != 0x55667788UL) {
            return 2;
        }
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_history_self(&writer, 10UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 40UL ||
        query[0] != 0xc5U || query[1] != 0xe6U ||
        query[2] != 0x23U || query[3] != 0x44U ||
        query[4] != 0xc9U || query[5] != 0x7eU ||
        query[6] != 0xa0U || query[7] != 0x7dU ||
        query[20] != 10U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_history_user(
            &writer, 0x01020304UL, 0x05060708UL, 0x11121314UL,
            0x15161718UL, 10UL) != TG_MTPROTO_TL_OK ||
        writer.length != 56UL ||
        query[0] != 0xc5U || query[1] != 0xe6U ||
        query[2] != 0x23U || query[3] != 0x44U ||
        query[4] != 0x4cU || query[5] != 0xa5U ||
        query[6] != 0xe8U || query[7] != 0xddU ||
        query[8] != 0x08U || query[9] != 0x07U ||
        query[10] != 0x06U || query[11] != 0x05U ||
        query[12] != 0x04U || query[13] != 0x03U ||
        query[14] != 0x02U || query[15] != 0x01U ||
        query[16] != 0x18U || query[17] != 0x17U ||
        query[18] != 0x16U || query[19] != 0x15U ||
        query[20] != 0x14U || query[21] != 0x13U ||
        query[22] != 0x12U || query[23] != 0x11U ||
        query[36] != 10U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_history_peer(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0UL, 10UL) != TG_MTPROTO_TL_OK ||
        writer.length != 48UL ||
        query[0] != 0xc5U || query[1] != 0xe6U ||
        query[2] != 0x23U || query[3] != 0x44U ||
        query[4] != 0xb9U || query[5] != 0x5cU ||
        query[6] != 0xa9U || query[7] != 0x35U ||
        query[8] != 0x08U || query[9] != 0x07U ||
        query[10] != 0x06U || query[11] != 0x05U ||
        query[12] != 0x04U || query[13] != 0x03U ||
        query[14] != 0x02U || query[15] != 0x01U ||
        query[28] != 10U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_history_peer(
            &writer, TG_PEER_CHANNEL_CONSTRUCTOR, 0x01020304UL,
            0x05060708UL, 0x11121314UL, 0x15161718UL, 1, 0UL, 10UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 56UL ||
        query[4] != 0xfcU || query[5] != 0xbbU ||
        query[6] != 0xbcU || query[7] != 0x27U ||
        query[36] != 10U) {
        return 2;
    }
    /* getHistory centred on a message: offset_id 500, add_offset -5 (two's
       complement), limit 10, on a basic group. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_history_peer_at(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 500UL, -5L, 10UL) != TG_MTPROTO_TL_OK ||
        writer.length != 48UL ||
        query[16] != 0xf4U || query[17] != 0x01U ||
        query[18] != 0x00U || query[19] != 0x00U ||
        query[24] != 0xfbU || query[25] != 0xffU ||
        query[26] != 0xffU || query[27] != 0xffU ||
        query[28] != 10U) {
        return 2;
    }
    /* getHistory from a moment: no offset_id, offset_date 0x6af53f80 (12
       November 2026, 00:00 UTC), add_offset -1, limit 1; no moment, no
       request. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_history_peer_dated(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 1794441600UL, -1L, 1UL) != TG_MTPROTO_TL_OK ||
        writer.length != 48UL ||
        tg_read_u32_le(query + 16) != 0UL ||
        tg_read_u32_le(query + 20) != 1794441600UL ||
        tg_read_u32_le(query + 24) != 0xffffffffUL ||
        tg_read_u32_le(query + 28) != 1UL ||
        tg_mtproto_build_messages_get_history_peer_dated(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0UL, -1L, 1UL) == TG_MTPROTO_TL_OK) {
        return 2;
    }
    /* messages.search#29ee847a in a basic group: flags 0, q "ciao" (TL string
       padded to 8), inputMessagesFilterEmpty#57e2f66c, limit 20 -> 68 bytes. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_peer(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, "ciao", 0UL, 20UL) != TG_MTPROTO_TL_OK ||
        writer.length != 68UL ||
        query[0] != 0x7aU || query[1] != 0x84U ||
        query[2] != 0xeeU || query[3] != 0x29U ||
        query[4] != 0x00U || query[7] != 0x00U ||
        query[8] != 0xb9U || query[9] != 0x5cU ||
        query[20] != 4U || query[21] != 'c' || query[24] != 'o' ||
        query[28] != 0x6cU || query[29] != 0xf6U ||
        query[30] != 0xe2U || query[31] != 0x57U ||
        query[40] != 0x00U || query[48] != 20U || query[60] != 0x00U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_peer(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, "", 0UL, 20UL) == TG_MTPROTO_TL_OK) {
        return 2; /* an empty query is refused */
    }
    /* The oldest unread mention of that group: offset_id 1, add_offset -1
       (ff ff ff ff), limit 1 -> 40 bytes. And its mention read: in a basic
       group messages.readMessageContents with a vector of one id (16
       bytes), in a channel channels.readMessageContents with the channel
       before it (36 bytes). */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_get_unread_mentions(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 1UL, -1L, 1UL) != TG_MTPROTO_TL_OK ||
        writer.length != 40UL ||
        query[0] != 0x90U || query[1] != 0xe7U ||
        query[2] != 0x07U || query[3] != 0xf1U || query[4] != 0x00U ||
        query[8] != 0xb9U || query[20] != 0x01U ||
        query[24] != 0xffU || query[27] != 0xffU || query[28] != 0x01U ||
        query[32] != 0x00U || query[36] != 0x00U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_read_message_contents(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 77UL) != TG_MTPROTO_TL_OK ||
        writer.length != 16UL ||
        query[0] != 0x77U || query[1] != 0x3fU ||
        query[2] != 0xa7U || query[3] != 0x36U ||
        query[4] != 0x15U || query[7] != 0x1cU || query[8] != 0x01U ||
        query[12] != 77U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_read_message_contents(
            &writer, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 9UL, 0UL, 5UL,
            77UL) != TG_MTPROTO_TL_OK ||
        writer.length != 36UL ||
        query[0] != 0x38U || query[1] != 0xdcU ||
        query[2] != 0xb5U || query[3] != 0xeaU ||
        query[24] != 0x15U || query[28] != 0x01U || query[32] != 77U) {
        return 2;
    }
    /* Three at once, and none for a list with a zero or no ids. */
    {
        static const unsigned long ids[3] = { 77UL, 300UL, 78UL };
        static const unsigned long bad[2] = { 77UL, 0UL };
        static tg_mtproto_message_text m; /* large: not on the stack */

        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_read_message_contents_list(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, ids,
                3UL) != TG_MTPROTO_TL_OK ||
            writer.length != 24UL || query[8] != 0x03U ||
            query[12] != 77U || query[16] != 0x2cU || query[17] != 0x01U ||
            query[20] != 78U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_read_message_contents_list(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, bad,
                2UL) == TG_MTPROTO_TL_OK ||
            tg_mtproto_build_read_message_contents_list(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, ids,
                0UL) == TG_MTPROTO_TL_OK) {
            return 2;
        }
        /* mentioned (bit 4) and media_unread (bit 5), incoming */
        memset(&m, 0, sizeof(m));
        m.flags = (1UL << 4) | (1UL << 5);
        if (!tg_mtproto_message_mention_unread(&m)) {
            return 2;
        }
        m.is_out = 1;
        if (tg_mtproto_message_mention_unread(&m)) {
            return 2;
        }
        m.is_out = 0;
        m.flags = 1UL << 4; /* read already */
        if (tg_mtproto_message_mention_unread(&m)) {
            return 2;
        }
        m.flags = 1UL << 5; /* an unread voice message, no mention */
        if (tg_mtproto_message_mention_unread(&m) ||
            tg_mtproto_message_mention_unread(0)) {
            return 2;
        }
    }
    /* The answers that close a session, and some that look alike but do
       not: a flood wait, a password still to give, a deleted account. */
    if (!tg_mtproto_rpc_error_ends_session("AUTH_KEY_DUPLICATED") ||
        !tg_mtproto_rpc_error_ends_session("AUTH_KEY_UNREGISTERED") ||
        !tg_mtproto_rpc_error_ends_session("AUTH_KEY_INVALID") ||
        !tg_mtproto_rpc_error_ends_session("SESSION_REVOKED") ||
        !tg_mtproto_rpc_error_ends_session("SESSION_EXPIRED") ||
        tg_mtproto_rpc_error_ends_session("FLOOD_WAIT_30") ||
        tg_mtproto_rpc_error_ends_session("SESSION_PASSWORD_NEEDED") ||
        tg_mtproto_rpc_error_ends_session("USER_DEACTIVATED") ||
        tg_mtproto_rpc_error_ends_session("AUTH_KEY_DUPLICATED_X") ||
        tg_mtproto_rpc_error_ends_session("") ||
        tg_mtproto_rpc_error_ends_session(0)) {
        puts("mtproto self-test: session-closing errors misread");
        return 2;
    }
    /* QR login: the two requests byte for byte, the three answers, and the
       link the phone scans. */
    {
        static const unsigned char export_want[20] = {
            0xfe, 0x85, 0xe0, 0xb7, 0x39, 0x30, 0x00, 0x00, 0x03, 'a', 'b',
            'c', 0x15, 0xc4, 0xb5, 0x1c, 0x00, 0x00, 0x00, 0x00
        };
        static const unsigned char import_want[8] = {
            0xe4, 0x5c, 0xac, 0x95, 0x03, 0x01, 0x02, 0x03
        };
        static const unsigned char token_body[12] = {
            0x10, 0x20, 0x30, 0x40, 0x03, 0xfb, 0xff, 0xfe, 0, 0, 0, 0
        };
        static const unsigned char migrate_body[12] = {
            0x02, 0x00, 0x00, 0x00, 0x02, 0xfb, 0xff, 0x00, 0, 0, 0, 0
        };
        static const unsigned char success_body[8] = {
            0xd4, 0xc0, 0xa2, 0x2e, 0x00, 0x00, 0x00, 0x00
        };
        static const unsigned char bad_success[8] = {
            0x01, 0x02, 0x03, 0x04, 0x00, 0x00, 0x00, 0x00
        };
        unsigned char tok32[32];
        unsigned char three[3] = { 0x01, 0x02, 0x03 };
        tg_mtproto_login_token lt;
        char url[96];
        unsigned int k;

        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_auth_export_login_token(&writer, 12345UL,
                                                     "abc") !=
                TG_MTPROTO_TL_OK ||
            writer.length != sizeof(export_want) ||
            memcmp(query, export_want, sizeof(export_want)) != 0) {
            puts("mtproto self-test: exportLoginToken bytes wrong");
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_auth_import_login_token(&writer, three, 3UL) !=
                TG_MTPROTO_TL_OK ||
            writer.length != sizeof(import_want) ||
            memcmp(query, import_want, sizeof(import_want)) != 0 ||
            tg_mtproto_build_auth_import_login_token(&writer, three, 0UL) ==
                TG_MTPROTO_TL_OK) {
            puts("mtproto self-test: importLoginToken bytes wrong");
            return 2;
        }
        if (tg_mtproto_parse_login_token(TG_MTPROTO_LOGIN_TOKEN_CONSTRUCTOR,
                                         token_body, sizeof(token_body),
                                         &lt) != TG_MTPROTO_TL_OK ||
            lt.expires != 0x40302010UL || lt.token_length != 3UL ||
            lt.token[0] != 0xfbU || lt.token[2] != 0xfeU ||
            tg_mtproto_login_token_url(lt.token, lt.token_length, url,
                                       sizeof(url)) != 0 ||
            strcmp(url, "tg://login?token=-__-") != 0) {
            puts("mtproto self-test: auth.loginToken misread");
            return 2;
        }
        if (tg_mtproto_parse_login_token(
                TG_MTPROTO_LOGIN_TOKEN_MIGRATE_CONSTRUCTOR, migrate_body,
                sizeof(migrate_body), &lt) != TG_MTPROTO_TL_OK ||
            lt.dc_id != 2UL || lt.token_length != 2UL ||
            tg_mtproto_login_token_url(lt.token, lt.token_length, url,
                                       sizeof(url)) != 0 ||
            strcmp(url, "tg://login?token=-_8") != 0) {
            puts("mtproto self-test: auth.loginTokenMigrateTo misread");
            return 2;
        }
        if (tg_mtproto_parse_login_token(
                TG_MTPROTO_LOGIN_TOKEN_SUCCESS_CONSTRUCTOR, success_body,
                sizeof(success_body), &lt) != TG_MTPROTO_TL_OK ||
            lt.authorization != 0x2ea2c0d4UL ||
            tg_mtproto_parse_login_token(
                TG_MTPROTO_LOGIN_TOKEN_SUCCESS_CONSTRUCTOR, bad_success,
                sizeof(bad_success), &lt) == TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_login_token(0x12345678UL, token_body,
                                         sizeof(token_body), &lt) ==
                TG_MTPROTO_TL_OK) {
            puts("mtproto self-test: auth.loginTokenSuccess misread");
            return 2;
        }
        {
            /* A token longer than the buffer is refused, not copied. */
            static unsigned char longer[8 + 148];

            memset(longer, 0, sizeof(longer));
            longer[4] = 0xfeU; /* long form: 145 bytes */
            longer[5] = 145U;
            if (tg_mtproto_parse_login_token(
                    TG_MTPROTO_LOGIN_TOKEN_CONSTRUCTOR, longer,
                    sizeof(longer), &lt) == TG_MTPROTO_TL_OK) {
                puts("mtproto self-test: an over-long login token taken");
                return 2;
            }
            longer[5] = 144U; /* the longest that fits is fine */
            if (tg_mtproto_parse_login_token(
                    TG_MTPROTO_LOGIN_TOKEN_CONSTRUCTOR, longer,
                    sizeof(longer), &lt) != TG_MTPROTO_TL_OK ||
                lt.token_length != 144UL) {
                puts("mtproto self-test: the longest login token refused");
                return 2;
            }
        }
        for (k = 0U; k < 32U; ++k) {
            tok32[k] = (unsigned char)(k + 1U);
        }
        if (tg_mtproto_login_token_url(tok32, 32UL, url, sizeof(url)) != 0 ||
            strcmp(url, "tg://login?token="
                        "AQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHyA") != 0 ||
            tg_mtproto_login_token_url(tok32, 32UL, url, 60UL) != 2) {
            puts("mtproto self-test: login link wrong");
            return 2;
        }
    }
    /* Future auth tokens: auth.sendCode carries them in codeSettings, and
       auth.authorization hands one out (flags.2, after the two optional
       ints). */
    {
        static const unsigned char want[] = {
            0x4f, 0x24, 0x77, 0xa6, 0x02, '+', '1', 0x00, 0x2a, 0x00, 0x00,
            0x00, 0x01, 'h', 0x00, 0x00, 0x78, 0x3d, 0x25, 0xad, 0x40, 0x00,
            0x00, 0x00, 0x15, 0xc4, 0xb5, 0x1c, 0x01, 0x00, 0x00, 0x00, 0x02,
            0xaa, 0xbb, 0x00
        };
        static const unsigned char auth_all[] = {
            0x07, 0x00, 0x00, 0x00, 0x1e, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00,
            0x00, 0x03, 0x11, 0x22, 0x33, 0x00, 0x00, 0x00, 0x00
        };
        static const unsigned char auth_none[] = {
            0x01, 0x00, 0x00, 0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00
        };
        static const unsigned char tok[2] = { 0xaaU, 0xbbU };
        const unsigned char *toks[1];
        unsigned long tok_lens[1];
        unsigned char got[8];
        unsigned long got_len = 9UL;

        toks[0] = tok;
        tok_lens[0] = 2UL;
        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_auth_send_code_tokens(&writer, "+1", 42UL, "h",
                                                   toks, tok_lens, 1UL) !=
                TG_MTPROTO_TL_OK ||
            writer.length != sizeof(want) ||
            memcmp(query, want, sizeof(want)) != 0) {
            puts("mtproto self-test: sendCode with a future token wrong");
            return 2;
        }
        if (tg_mtproto_parse_future_auth_token(auth_all, sizeof(auth_all),
                                               got, sizeof(got), &got_len) !=
                TG_MTPROTO_TL_OK ||
            got_len != 3UL || got[0] != 0x11U || got[2] != 0x33U ||
            tg_mtproto_parse_future_auth_token(auth_none, sizeof(auth_none),
                                               got, sizeof(got), &got_len) !=
                TG_MTPROTO_TL_OK ||
            got_len != 0UL ||
            tg_mtproto_parse_future_auth_token(auth_all, sizeof(auth_all),
                                               got, 2UL, &got_len) ==
                TG_MTPROTO_TL_OK) {
            puts("mtproto self-test: future auth token misread");
            return 2;
        }
        /* auth.logOut, and the token of its answer. */
        {
            static const unsigned char out_token[] = {
                0x01, 0x00, 0x00, 0x00, 0x02, 0xcc, 0xdd, 0x00
            };
            static const unsigned char out_none[] = {
                0x00, 0x00, 0x00, 0x00
            };

            tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
            if (tg_mtproto_build_auth_log_out(&writer) != TG_MTPROTO_TL_OK ||
                writer.length != 4UL || query[0] != 0x19U ||
                query[1] != 0xbaU || query[2] != 0x72U || query[3] != 0x3eU ||
                tg_mtproto_parse_logged_out_token(out_token,
                                                  sizeof(out_token), got,
                                                  sizeof(got), &got_len) !=
                    TG_MTPROTO_TL_OK ||
                got_len != 2UL || got[0] != 0xccU || got[1] != 0xddU ||
                tg_mtproto_parse_logged_out_token(out_none, sizeof(out_none),
                                                  got, sizeof(got),
                                                  &got_len) !=
                    TG_MTPROTO_TL_OK ||
                got_len != 0UL) {
                puts("mtproto self-test: auth.logOut wrong");
                return 2;
            }
        }
    }
    /* Pin message 77 in that group, silently, then unpin it: 24 bytes. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_update_pinned_message(
            &writer, 1, 0, 1, 77UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
            0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
        writer.length != 24UL ||
        query[0] != 0xecU || query[1] != 0xf7U ||
        query[2] != 0xaaU || query[3] != 0xd2U || query[4] != 0x01U ||
        query[8] != 0xb9U || query[20] != 77U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_update_pinned_message(
            &writer, 0, 0, 1, 77UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
            0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
        query[4] != 0x02U ||
        tg_mtproto_build_messages_update_pinned_message(
            &writer, 1, 0, 1, 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
            0x05060708UL, 0UL, 0UL, 0) == TG_MTPROTO_TL_OK) {
        return 2;
    }
    /* A pin the members are told about: no flag at all. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_update_pinned_message(
            &writer, 1, 0, 0, 77UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
            0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
        query[4] != 0x00U) {
        return 2;
    }
    /* In a private chat the pin can stay with this account alone
       (pm_oneside), or show for the other person too. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_update_pinned_message(
            &writer, 1, 1, 1, 77UL, TG_PEER_USER_CONSTRUCTOR, 0UL, 9UL, 0UL,
            1UL, 1) != TG_MTPROTO_TL_OK ||
        query[4] != 0x05U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_update_pinned_message(
            &writer, 1, 0, 1, 77UL, TG_PEER_USER_CONSTRUCTOR, 0UL, 9UL, 0UL,
            1UL, 1) != TG_MTPROTO_TL_OK ||
        query[4] != 0x01U) {
        return 2;
    }
    /* The pinned messages of the same group: no words (an empty TL string,
       4 bytes), inputMessagesFilterPinned#1bb00451, limit 1 -> 64 bytes. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_pinned(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 1UL) != TG_MTPROTO_TL_OK ||
        writer.length != 64UL ||
        query[0] != 0x7aU || query[3] != 0x29U || query[4] != 0x00U ||
        query[8] != 0xb9U || query[20] != 0x00U ||
        query[24] != 0x51U || query[25] != 0x04U ||
        query[26] != 0xb0U || query[27] != 0x1bU ||
        query[36] != 0x00U || query[44] != 1U || query[56] != 0x00U) {
        return 2;
    }
    /* The files of the same group named "WebP": the words (4 bytes and
       their length byte, padded to 8), inputMessagesFilterDocument#9eddf188,
       limit 8 -> 68 bytes; with no words, 64. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_documents(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, "WebP", 8UL) != TG_MTPROTO_TL_OK ||
        writer.length != 68UL ||
        query[0] != 0x7aU || query[3] != 0x29U || query[4] != 0x00U ||
        query[20] != 0x04U || query[21] != 'W' || query[24] != 'P' ||
        query[28] != 0x88U || query[29] != 0xf1U ||
        query[30] != 0xddU || query[31] != 0x9eU ||
        query[40] != 0x00U || query[48] != 8U || query[60] != 0x00U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_documents(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0, 8UL) != TG_MTPROTO_TL_OK ||
        writer.length != 64UL || query[20] != 0x00U ||
        query[24] != 0x88U || query[27] != 0x9eU || query[44] != 8U) {
        return 2;
    }
    /* messages.searchGlobal#4bc6589a: flags 0, q "ciao", no filter, no
       dates, offset_rate 0, inputPeerEmpty#7f3b18ea, offset_id 0, limit 20
       -> 44 bytes. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_global(&writer, "ciao", 20UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 44UL ||
        query[0] != 0x9aU || query[1] != 0x58U ||
        query[2] != 0xc6U || query[3] != 0x4bU ||
        query[4] != 0x00U || query[7] != 0x00U ||
        query[8] != 4U || query[9] != 'c' || query[12] != 'o' ||
        query[16] != 0x6cU || query[17] != 0xf6U ||
        query[18] != 0xe2U || query[19] != 0x57U ||
        query[20] != 0x00U || query[31] != 0x00U ||
        query[32] != 0xeaU || query[33] != 0x18U ||
        query[34] != 0x3bU || query[35] != 0x7fU ||
        query[36] != 0x00U || query[40] != 20U || query[43] != 0x00U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_global(&writer, "", 20UL) ==
        TG_MTPROTO_TL_OK) {
        return 2;
    }
    /* Its next page: offset_rate 0x01020304, the last hit's chat as
       inputPeerChannel#27bcbbfc (id 0x1122334455667788, access hash
       0x99aabbccddeeff00), offset_id 77, limit 12 -> 60 bytes. A chat
       without the hash it needs cannot be an offset. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_global_at(
            &writer, "ciao", 12UL, 0x01020304UL, TG_PEER_CHANNEL_CONSTRUCTOR,
            0x11223344UL, 0x55667788UL, 0x99aabbccUL, 0xddeeff00UL, 1,
            77UL) != TG_MTPROTO_TL_OK ||
        writer.length != 60UL ||
        query[0] != 0x9aU || query[3] != 0x4bU ||
        query[28] != 0x04U || query[29] != 0x03U ||
        query[30] != 0x02U || query[31] != 0x01U ||
        query[32] != 0xfcU || query[33] != 0xbbU ||
        query[34] != 0xbcU || query[35] != 0x27U ||
        query[36] != 0x88U || query[43] != 0x11U ||
        query[44] != 0x00U || query[51] != 0x99U ||
        query[52] != 77U || query[56] != 12U || query[59] != 0x00U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_search_global_at(
            &writer, "ciao", 12UL, 5UL, TG_PEER_CHANNEL_CONSTRUCTOR, 1UL,
            2UL, 0UL, 0UL, 0, 77UL) == TG_MTPROTO_TL_OK) {
        return 2;
    }
    {
        /* messages.messagesSlice#762b263d with a next_rate (flags.0): the
           list keeps it; without the flag there is none. */
        static tg_mtproto_message_text_list slice_list;
        static const unsigned char slice_rate[36] = {
            0x01U, 0x00U, 0x00U, 0x00U, /* flags: next_rate */
            0x05U, 0x00U, 0x00U, 0x00U, /* count */
            0x09U, 0x03U, 0x00U, 0x00U, /* next_rate 777 */
            0x15U, 0xc4U, 0xb5U, 0x1cU, 0x00U, 0x00U, 0x00U, 0x00U,
            0x15U, 0xc4U, 0xb5U, 0x1cU, 0x00U, 0x00U, 0x00U, 0x00U,
            0x15U, 0xc4U, 0xb5U, 0x1cU, 0x00U, 0x00U, 0x00U, 0x00U
        };
        static const unsigned char slice_plain[32] = {
            0x00U, 0x00U, 0x00U, 0x00U, /* flags */
            0x05U, 0x00U, 0x00U, 0x00U, /* count */
            0x15U, 0xc4U, 0xb5U, 0x1cU, 0x00U, 0x00U, 0x00U, 0x00U,
            0x15U, 0xc4U, 0xb5U, 0x1cU, 0x00U, 0x00U, 0x00U, 0x00U,
            0x15U, 0xc4U, 0xb5U, 0x1cU, 0x00U, 0x00U, 0x00U, 0x00U
        };

        if (tg_mtproto_parse_message_text_list(
                TG_MESSAGES_MESSAGES_SLICE_CONSTRUCTOR, slice_rate,
                sizeof(slice_rate), &slice_list) != TG_MTPROTO_TL_OK ||
            !slice_list.has_next_rate || slice_list.next_rate != 777UL ||
            slice_list.total_message_count != 5UL ||
            tg_mtproto_parse_message_text_list(
                TG_MESSAGES_MESSAGES_SLICE_CONSTRUCTOR, slice_plain,
                sizeof(slice_plain), &slice_list) != TG_MTPROTO_TL_OK ||
            slice_list.has_next_rate || slice_list.next_rate != 0UL) {
            return 2;
        }
    }
    /* channels.getParticipants(recent): lock the verified layer-214 hashes + the
       LE int64 (lo-then-hi) layout. channel_id=0x1122334455667788,
       access_hash=0x99AABBCCDDEEFF00, limit=32 -> exactly 44 bytes. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_channels_get_participants_recent(
            &writer, 0x11223344UL, 0x55667788UL, 0x99AABBCCUL, 0xDDEEFF00UL,
            32UL) != TG_MTPROTO_TL_OK ||
        writer.length != 44UL ||
        query[0] != 0xd0U || query[1] != 0xd9U || query[2] != 0xceU ||
        query[3] != 0x77U ||                                  /* method */
        query[4] != 0x28U || query[5] != 0xecU || query[6] != 0x5aU ||
        query[7] != 0xf3U ||                                  /* inputChannel */
        query[8] != 0x88U || query[11] != 0x55U ||            /* channel_id lo */
        query[12] != 0x44U || query[15] != 0x11U ||           /* channel_id hi */
        query[16] != 0x00U || query[19] != 0xddU ||           /* access_hash lo */
        query[20] != 0xccU || query[23] != 0x99U ||           /* access_hash hi */
        query[24] != 0x79U || query[25] != 0x3cU || query[26] != 0x3fU ||
        query[27] != 0xdeU ||                                 /* filter */
        query[28] != 0x00U || query[32] != 0x20U) {           /* offset 0, limit 32 */
        return 2;
    }
    /* ...and with the search filter: channelParticipantsSearch and its
       string in the filter's place, the rest as above. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_channels_get_participants_search(
            &writer, 0x11223344UL, 0x55667788UL, 0x99AABBCCUL, 0xDDEEFF00UL,
            "mar", 5UL) != TG_MTPROTO_TL_OK ||
        writer.length != 48UL ||
        query[0] != 0xd0U || query[3] != 0x77U ||
        query[24] != 0x4bU || query[25] != 0xacU || query[26] != 0x56U ||
        query[27] != 0x06U ||                                 /* filter */
        query[28] != 0x03U || query[29] != 'm' || query[31] != 'r' ||
        query[32] != 0x00U || query[36] != 0x05U ||           /* offset, limit */
        tg_mtproto_build_channels_get_participants_search(
            &writer, 1UL, 2UL, 3UL, 4UL, "", 5UL) == TG_MTPROTO_TL_OK) {
        puts("login self-test: getParticipants search built wrong");
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_send_self(&writer, "hi", 0UL, 0x11223344UL,
                                            0x55667788UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 24UL ||
        query[0] != 0x9aU || query[1] != 0xdcU ||
        query[2] != 0x05U || query[3] != 0xfeU ||
        query[8] != 0xc9U || query[9] != 0x7eU ||
        query[10] != 0xa0U || query[11] != 0x7dU ||
        query[16] != 0x88U || query[17] != 0x77U ||
        query[18] != 0x66U || query[19] != 0x55U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_send_user(
            &writer, 0x01020304UL, 0x05060708UL, 0x11121314UL,
            0x15161718UL, "hi", 0UL, 0x11223344UL, 0x55667788UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 40UL ||
        query[0] != 0x9aU || query[1] != 0xdcU ||
        query[2] != 0x05U || query[3] != 0xfeU ||
        query[8] != 0x4cU || query[9] != 0xa5U ||
        query[10] != 0xe8U || query[11] != 0xddU ||
        query[28] != 0x02U || query[29] != 'h' ||
        query[30] != 'i' ||
        query[32] != 0x88U || query[33] != 0x77U ||
        query[34] != 0x66U || query[35] != 0x55U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_send_peer(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, "hi", 0UL, 0x11223344UL, 0x55667788UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 32UL ||
        query[8] != 0xb9U || query[9] != 0x5cU ||
        query[10] != 0xa9U || query[11] != 0x35U ||
        query[20] != 0x02U || query[21] != 'h' ||
        query[22] != 'i' ||
        query[24] != 0x88U || query[25] != 0x77U ||
        query[26] != 0x66U || query[27] != 0x55U) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_send_peer(
            &writer, TG_PEER_CHANNEL_CONSTRUCTOR, 0x01020304UL,
            0x05060708UL, 0x11121314UL, 0x15161718UL, 1, "hi",
            0UL, 0x11223344UL, 0x55667788UL) != TG_MTPROTO_TL_OK ||
        writer.length != 40UL ||
        query[8] != 0xfcU || query[9] != 0xbbU ||
        query[10] != 0xbcU || query[11] != 0x27U ||
        query[28] != 0x02U || query[29] != 'h' ||
        query[30] != 'i' ||
        query[32] != 0x88U || query[33] != 0x77U ||
        query[34] != 0x66U || query[35] != 0x55U) {
        return 2;
    }
    /* FORWARD: messages.forwardMessages#978928ca flags=0, chat source,
       id=[0x0A0B0C0D], random_id=[0x1122334455667788], self destination.
       The exact 52-byte shape pins the official layer-214 hash and field order. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_forward_message(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0x0A0B0C0DUL, 0x11223344UL, 0x55667788UL,
            TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL, 0) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 52UL ||
        query[0] != 0xcaU || query[1] != 0x28U ||
        query[2] != 0x89U || query[3] != 0x97U ||            /* method */
        query[4] != 0x00U ||                                 /* flags */
        query[8] != 0xb9U || query[11] != 0x35U ||           /* source */
        query[12] != 0x08U || query[19] != 0x01U ||          /* source id */
        query[20] != 0x15U || query[23] != 0x1cU ||          /* id vector */
        query[24] != 0x01U || query[28] != 0x0dU ||
        query[31] != 0x0aU ||                                /* one message id */
        query[32] != 0x15U || query[35] != 0x1cU ||          /* random vector */
        query[36] != 0x01U || query[40] != 0x88U ||
        query[47] != 0x11U ||                                /* one random id */
        query[48] != 0xc9U || query[49] != 0x7eU ||
        query[50] != 0xa0U || query[51] != 0x7dU) {          /* inputPeerSelf */
        return 2;
    }
    /* Generic picker path: user source -> channel destination. Both peers carry
       access hashes; pin their constructors and offsets independently from the
       shorter chat -> self shape above. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_forward_message(
            &writer, TG_PEER_USER_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0x11121314UL, 0x15161718UL, 1, 0x0A0B0C0DUL,
            0x41424344UL, 0x45464748UL, TG_PEER_CHANNEL_CONSTRUCTOR,
            0x21222324UL, 0x25262728UL, 0x31323334UL, 0x35363738UL, 1) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 76UL ||
        query[8] != 0x4cU || query[9] != 0xa5U ||
        query[10] != 0xe8U || query[11] != 0xddU ||          /* inputPeerUser */
        query[12] != 0x08U || query[19] != 0x01U ||         /* source id */
        query[20] != 0x18U || query[27] != 0x11U ||         /* source hash */
        query[28] != 0x15U || query[31] != 0x1cU ||         /* id vector */
        query[36] != 0x0dU || query[39] != 0x0aU ||         /* message id */
        query[40] != 0x15U || query[43] != 0x1cU ||         /* random vector */
        query[48] != 0x48U || query[55] != 0x41U ||         /* random id */
        query[56] != 0xfcU || query[57] != 0xbbU ||
        query[58] != 0xbcU || query[59] != 0x27U ||         /* inputPeerChannel */
        query[60] != 0x28U || query[67] != 0x21U ||         /* destination id */
        query[68] != 0x38U || query[75] != 0x31U) {         /* destination hash */
        return 2;
    }
    /* REPLY: flags bit 0 set + inputReplyToMessage#869fbe10 (flags=0,
       reply_to_msg_id=0x0A0B0C0D) inserted between peer and message -> 44 bytes.
       Pins the layer-214 ctor id + the wire position of the reply. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_send_peer(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, "hi", 0x0A0B0C0DUL, 0x11223344UL, 0x55667788UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 44UL ||
        query[4] != 0x01U || query[5] != 0x00U ||            /* flags bit 0 */
        query[8] != 0xb9U || query[11] != 0x35U ||           /* inputPeerChat */
        query[20] != 0x10U || query[21] != 0xbeU ||
        query[22] != 0x9fU || query[23] != 0x86U ||          /* inputReplyToMessage */
        query[24] != 0x00U ||                                /* reply flags 0 */
        query[28] != 0x0dU || query[29] != 0x0cU ||
        query[30] != 0x0bU || query[31] != 0x0aU ||          /* reply_to_msg_id LE */
        query[32] != 0x02U || query[33] != 'h' || query[34] != 'i' ||
        query[36] != 0x88U || query[39] != 0x55U) {          /* random_id lo */
        return 2;
    }
    /* EDIT: messages.editMessage#dfd14005 flags=0x800(message) peer=chat id=hi
       message="hi" -> 28 bytes. Pins the ctor id + flags + wire order. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_edit_message(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0x0A0B0C0DUL, "hi") != TG_MTPROTO_TL_OK ||
        writer.length != 28UL ||
        query[0] != 0x05U || query[1] != 0x40U ||
        query[2] != 0xd1U || query[3] != 0xdfU ||            /* editMessage ctor */
        query[4] != 0x00U || query[5] != 0x08U ||            /* flags 0x800 */
        query[8] != 0xb9U || query[11] != 0x35U ||           /* inputPeerChat */
        query[20] != 0x0dU || query[23] != 0x0aU ||          /* id LE */
        query[24] != 0x02U || query[25] != 'h' || query[26] != 'i') {
        return 2;
    }
    /* The full user of a message's sender: users.getUsers with one
       inputUserFromMessage, the chat, the message, then the user's id;
       no message or nobody named is not built. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_users_get_user_from_message(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0x0A0B0C0DUL, 0x11UL, 0x22334455UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 40UL ||
        query[0] != 0x48U || query[1] != 0xa5U ||
        query[2] != 0x91U || query[3] != 0x0dU ||            /* getUsers */
        query[4] != 0x15U || query[7] != 0x1cU ||            /* vector */
        query[8] != 0x01U ||                                 /* one */
        query[12] != 0xe2U || query[13] != 0x48U ||
        query[14] != 0xa4U || query[15] != 0x1dU ||          /* fromMessage */
        query[16] != 0xb9U || query[19] != 0x35U ||          /* inputPeerChat */
        query[28] != 0x0dU || query[31] != 0x0aU ||          /* msg id */
        query[32] != 0x55U || query[35] != 0x22U ||          /* user id lo */
        query[36] != 0x11U) {                                /* user id hi */
        puts("login self-test: the user of a message is asked wrong");
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_users_get_user_from_message(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0UL, 0x11UL, 0x22334455UL) == TG_MTPROTO_TL_OK ||
        tg_mtproto_build_users_get_user_from_message(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
            0UL, 0UL, 0, 0x0A0B0C0DUL, 0UL, 0UL) == TG_MTPROTO_TL_OK) {
        return 2;
    }
    /* An edit with formatting: flags 0x808, and after the text a vector
       with the styles (italic on "hi", 12 bytes). The edit after it
       carries none. */
    {
        tg_mtproto_send_style italic;

        memset(&italic, 0, sizeof(italic));
        italic.kind = TG_MTPROTO_STYLE_ITALIC;
        italic.offset = 0UL;
        italic.length = 2UL;
        tg_mtproto_send_set_styles(&italic, 1);
        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_messages_edit_message(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0, 0x0A0B0C0DUL, "hi") != TG_MTPROTO_TL_OK ||
            writer.length != 28UL + 8UL + 12UL ||
            query[4] != 0x08U || query[5] != 0x08U ||        /* flags 0x808 */
            query[24] != 0x02U || query[25] != 'h' ||
            query[28] != 0x15U || query[31] != 0x1cU ||      /* vector */
            query[32] != 0x01U ||                            /* one entity */
            query[36] != 0x60U || query[37] != 0x8bU ||
            query[38] != 0x6fU || query[39] != 0x82U ||      /* italic */
            query[40] != 0x00U || query[44] != 0x02U) {
            tg_mtproto_send_set_styles(0, 0);
            puts("login self-test: an edit with formatting built wrong");
            return 2;
        }
        tg_mtproto_send_set_styles(0, 0);
        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_messages_edit_message(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0, 0x0A0B0C0DUL, "hi") != TG_MTPROTO_TL_OK ||
            writer.length != 28UL || query[4] != 0x00U) {
            puts("login self-test: formatting outlived its edit");
            return 2;
        }
    }
    /* An edit that names someone, and underlines a word before the name:
       "ab Cd", underline on "ab" (12 bytes), then the mention of "Cd"
       (inputMessageEntityMentionName with its inputUser, 32 bytes), in
       the order of the text, flags.3 set. A mention alone sets it too. */
    {
        tg_mtproto_send_style under;
        tg_mtproto_send_mention who;

        memset(&under, 0, sizeof(under));
        under.kind = TG_MTPROTO_STYLE_UNDERLINE;
        under.offset = 0UL;
        under.length = 2UL;
        memset(&who, 0, sizeof(who));
        who.offset = 3UL;
        who.length = 2UL;
        who.user_id_lo = 0x77UL;
        who.access_hash_lo = 0x99UL;
        tg_mtproto_send_set_styles(&under, 1);
        tg_mtproto_send_set_mentions(&who, 1);
        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_messages_edit_message(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0, 0x0A0B0C0DUL, "ab Cd") != TG_MTPROTO_TL_OK ||
            writer.length != 32UL + 8UL + 12UL + 32UL ||
            query[4] != 0x08U || query[5] != 0x08U ||        /* flags 0x808 */
            query[32] != 0x15U || query[36] != 0x02U ||      /* vector of 2 */
            query[40] != 0x8bU || query[41] != 0x7eU ||
            query[42] != 0x4eU || query[43] != 0x9cU ||      /* underline */
            query[44] != 0x00U || query[48] != 0x02U ||
            query[52] != 0xc9U || query[53] != 0x68U ||
            query[54] != 0x8eU || query[55] != 0x20U ||      /* mention */
            query[56] != 0x03U || query[60] != 0x02U ||
            query[68] != 0x77U || query[76] != 0x99U) {
            tg_mtproto_send_set_styles(0, 0);
            tg_mtproto_send_set_mentions(0, 0);
            puts("login self-test: an edit with a mention built wrong");
            return 2;
        }
        tg_mtproto_send_set_styles(0, 0);
        tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
        if (tg_mtproto_build_messages_edit_message(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0, 0x0A0B0C0DUL, "ab Cd") != TG_MTPROTO_TL_OK ||
            query[4] != 0x08U || query[5] != 0x08U ||
            query[36] != 0x01U || query[40] != 0xc9U) {
            tg_mtproto_send_set_mentions(0, 0);
            puts("login self-test: an edit with a mention alone");
            return 2;
        }
        tg_mtproto_send_set_mentions(0, 0);
    }
    /* DELETE (peer): messages.deleteMessages#e58e95d2 revoke=1 id=[hi] ->
       ctor + flags + vector + count + id = 20 bytes. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_messages_delete_messages(&writer, 1, 0x0A0B0C0DUL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 20UL ||
        query[0] != 0xd2U || query[1] != 0x95U ||
        query[2] != 0x8eU || query[3] != 0xe5U ||            /* deleteMessages ctor */
        query[4] != 0x01U ||                                 /* revoke flag */
        query[8] != 0x15U || query[11] != 0x1cU ||           /* vector ctor */
        query[12] != 0x01U ||                                /* count 1 */
        query[16] != 0x0dU || query[19] != 0x0aU) {          /* id LE */
        return 2;
    }
    /* DELETE (channel): channels.deleteMessages#84c1fd4e inputChannel id=[hi] ->
       ctor + inputChannel(ctor+id8+hash8) + vector + count + id = 36 bytes. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_channels_delete_messages(
            &writer, 0x01020304UL, 0x05060708UL, 0x11121314UL, 0x15161718UL,
            0x0A0B0C0DUL) != TG_MTPROTO_TL_OK ||
        writer.length != 36UL ||
        query[0] != 0x4eU || query[1] != 0xfdU ||
        query[2] != 0xc1U || query[3] != 0x84U ||            /* channels.deleteMessages ctor */
        query[4] != 0x28U || query[7] != 0xf3U ||            /* inputChannel ctor */
        query[8] != 0x08U || query[15] != 0x01U ||           /* channel_id lo..hi */
        query[16] != 0x18U || query[23] != 0x11U ||          /* access_hash lo..hi */
        query[24] != 0x15U || query[27] != 0x1cU ||          /* vector ctor */
        query[28] != 0x01U ||                                /* count 1 */
        query[32] != 0x0dU || query[35] != 0x0aU) {          /* id LE */
        return 2;
    }
    /* Several messages in one request: the ids in the order given, and for
       a forward a random id each, after them. */
    {
        static const unsigned long ids[3] = { 7UL, 9UL, 0x0102UL };
        static const unsigned long rhi[2] = { 0x11UL, 0x22UL };
        static const unsigned long rlo[2] = { 0x33UL, 0x44UL };
        unsigned char many[96];
        tg_mtproto_tl_writer mw;

        tg_mtproto_tl_writer_init(&mw, many, sizeof(many));
        if (tg_mtproto_build_messages_delete_messages_list(&mw, 0, ids,
                                                           3UL) !=
                TG_MTPROTO_TL_OK ||
            mw.length != 28UL || many[0] != 0xd2U || many[4] != 0x00U ||
            many[12] != 0x03U || many[16] != 7U || many[20] != 9U ||
            many[24] != 0x02U || many[25] != 0x01U ||
            tg_mtproto_build_messages_delete_messages_list(&mw, 1, ids,
                                                           0UL) ==
                TG_MTPROTO_TL_OK) {
            puts("login self-test: deleteMessages with a list built wrong");
            return 2;
        }
        tg_mtproto_tl_writer_init(&mw, many, sizeof(many));
        if (tg_mtproto_build_channels_delete_messages_list(
                &mw, 0x01020304UL, 0x05060708UL, 0x11121314UL, 0x15161718UL,
                ids, 2UL) != TG_MTPROTO_TL_OK ||
            mw.length != 40UL || many[0] != 0x4eU || many[28] != 0x02U ||
            many[32] != 7U || many[36] != 9U) {
            puts("login self-test: channels.deleteMessages with a list "
                 "built wrong");
            return 2;
        }
        tg_mtproto_tl_writer_init(&mw, many, sizeof(many));
        if (tg_mtproto_build_messages_forward_messages(
                &mw, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x0aUL, 0UL, 0UL, 0, ids,
                rhi, rlo, 2UL, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x0bUL, 0UL,
                0UL, 0) != TG_MTPROTO_TL_OK ||
            /* ctor, flags, peer (12), ids (8 + 8), random ids (8 + 16),
               peer (12) */
            mw.length != 72UL || many[4] != 0x00U || many[24] != 0x02U ||
            many[28] != 7U || many[32] != 9U || many[36] != 0x15U ||
            many[40] != 0x02U || many[44] != 0x33U || many[48] != 0x11U ||
            many[52] != 0x44U || many[56] != 0x22U || many[64] != 0x0bU) {
            puts("login self-test: forwardMessages with a list built wrong");
            return 2;
        }
        {
            static const unsigned long bad[2] = { 7UL, 0UL };

            tg_mtproto_tl_writer_init(&mw, many, sizeof(many));
            if (tg_mtproto_build_messages_forward_messages(
                    &mw, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x0aUL, 0UL, 0UL, 0,
                    bad, rhi, rlo, 2UL, TG_PEER_CHAT_CONSTRUCTOR, 0UL,
                    0x0bUL, 0UL, 0UL, 0) == TG_MTPROTO_TL_OK) {
                puts("login self-test: forwardMessages took a message "
                     "with no id");
                return 2;
            }
        }
    }
    /* updateReadHistoryOutbox#2f2f21bf parser (5c): build a body (peerUser
       id=0x0102030405060708, max_id=0x0A0B0C0D) and read it back. */
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_tl_write_u32(&writer,
            TG_UPDATE_READ_HISTORY_OUTBOX_CONSTRUCTOR) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x01020304UL, 0x05060708UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0x0A0B0C0DUL) != TG_MTPROTO_TL_OK) {
        return 2;
    }
    {
        tg_mtproto_dialog_peer rpeer;
        unsigned long rmax;

        if (tg_mtproto_parse_update_read_history_outbox(query, writer.length,
                                                        &rpeer, &rmax) !=
                TG_MTPROTO_TL_OK ||
            rpeer.peer_constructor != TG_PEER_USER_CONSTRUCTOR ||
            rpeer.id_hi != 0x01020304UL || rpeer.id_lo != 0x05060708UL ||
            rmax != 0x0A0B0C0DUL) {
            return 2;
        }
    }
    tg_mtproto_tl_writer_init(&writer, query, sizeof(query));
    if (tg_mtproto_build_msgs_ack(&writer, &bad_msg.bad_msg_id_hi,
                                  &bad_msg.bad_msg_id_lo, 1UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 20UL ||
        query[0] != 0x59U || query[1] != 0xb4U ||
        query[2] != 0xd6U || query[3] != 0x62U ||
        query[4] != 0x15U || query[5] != 0xc4U ||
        query[6] != 0xb5U || query[7] != 0x1cU) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 100UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 200UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xbc799737UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_config_summary(TG_CONFIG_CONSTRUCTOR, rpc,
                                        writer.length, &config) !=
            TG_MTPROTO_TL_OK ||
        config.date != 100UL || config.expires != 200UL ||
        config.this_dc != 2UL) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, 7UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PASSWORD_KDF_ALGO_SRP_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_bytes(&writer, srp_salt1, sizeof(srp_salt1)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_bytes(&writer, srp_salt2, sizeof(srp_salt2)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_bytes(&writer, srp_p, sizeof(srp_p)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_bytes(&writer, srp_b, sizeof(srp_b)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x01020304UL, 0x05060708UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_account_password_summary(
            TG_ACCOUNT_PASSWORD_CONSTRUCTOR, rpc, writer.length,
            &password) != TG_MTPROTO_TL_OK ||
        !password.has_recovery || !password.has_secure_values ||
        !password.has_password ||
        !password.has_current_algo ||
        password.current_algo_constructor != TG_PASSWORD_KDF_ALGO_SRP_CONSTRUCTOR ||
        password.current_salt1_length != sizeof(srp_salt1) ||
        password.current_salt2_length != sizeof(srp_salt2) ||
        password.current_p_length != sizeof(srp_p) ||
        password.srp_b_length != sizeof(srp_b) ||
        password.current_g != 3UL ||
        password.srp_id_hi != 0x01020304UL ||
        password.srp_id_lo != 0x05060708UL ||
        memcmp(password.current_salt1, srp_salt1, sizeof(srp_salt1)) != 0 ||
        memcmp(password.current_salt2, srp_salt2, sizeof(srp_salt2)) != 0 ||
        memcmp(password.current_p, srp_p, sizeof(srp_p)) != 0 ||
        memcmp(password.srp_b, srp_b, sizeof(srp_b)) != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 5UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialogs_summary(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                         rpc, writer.length, &dialogs) !=
            TG_MTPROTO_TL_OK ||
        dialogs.dialog_count != 2UL || dialogs.message_count != 3UL ||
        dialogs.chat_count != 4UL || dialogs.user_count != 5UL) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 11UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 9UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 10UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_CHAT_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x87654321UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 21UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 19UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 20UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_list(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                          peer_rpc, writer.length,
                                          &peer_list) != TG_MTPROTO_TL_OK ||
        peer_list.count != 2UL || peer_list.total_dialog_count != 2UL ||
        peer_list.peers[0].peer_constructor != TG_PEER_USER_CONSTRUCTOR ||
        peer_list.peers[0].id_lo != 0x12345678UL ||
        peer_list.peers[0].top_message != 11UL ||
        peer_list.peers[0].read_outbox_max_id != 10UL ||
        peer_list.peers[0].unread_count != 3UL ||
        peer_list.peers[1].peer_constructor != TG_PEER_CHAT_CONSTRUCTOR ||
        peer_list.peers[1].id_lo != 0x87654321UL ||
        peer_list.peers[1].top_message != 21UL ||
        peer_list.peers[1].read_outbox_max_id != 20UL ||
        peer_list.peers[1].unread_count != 4UL ||
        peer_list.peers[0].pinned || !peer_list.peers[1].pinned) {
        return 2;
    }
    /* getPinnedDialogs(folder 0): 8 bytes. toggleDialogPin on a basic group:
       flags 1 = pin, inputDialogPeer#fcaafeb7, inputPeerChat -> 20 bytes. */
    {
        unsigned char pin_query[48];
        tg_mtproto_tl_writer pw;

        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_get_pinned_dialogs(&pw, 0UL) !=
                TG_MTPROTO_TL_OK ||
            pw.length != 8UL || pin_query[0] != 0xf2U ||
            pin_query[1] != 0x4dU || pin_query[2] != 0xb9U ||
            pin_query[3] != 0xd6U || pin_query[4] != 0x00U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_toggle_dialog_pin(
                &pw, 1, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 24UL || pin_query[0] != 0x57U ||
            pin_query[1] != 0xe2U || pin_query[2] != 0x31U ||
            pin_query[3] != 0xa7U || pin_query[4] != 0x01U ||
            pin_query[8] != 0xb7U || pin_query[9] != 0xfeU ||
            pin_query[10] != 0xaaU || pin_query[11] != 0xfcU ||
            pin_query[12] != 0xb9U || pin_query[16] != 0x08U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_toggle_dialog_pin(
                &pw, 0, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pin_query[4] != 0x00U) {
            return 2;
        }
        /* reorderPinnedDialogs#3b1adf37, no flags, folder 0, a vector of
           two: Saved Messages (inputDialogPeer + inputPeerSelf, 8 bytes),
           then a basic group (inputDialogPeer + inputPeerChat, 16 bytes):
           20 + 8 + 16 = 44 bytes. A user without its access hash cannot
           be written. */
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_reorder_pinned_dialogs(&pw, 0UL, 2UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_build_input_dialog_peer(
                &pw, TG_MTPROTO_PEER_SELF_CONSTRUCTOR, 0UL, 0UL, 0UL, 0UL,
                0) != TG_MTPROTO_TL_OK ||
            tg_mtproto_build_input_dialog_peer(
                &pw, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 44UL || pin_query[0] != 0x37U ||
            pin_query[1] != 0xdfU || pin_query[2] != 0x1aU ||
            pin_query[3] != 0x3bU || pin_query[4] != 0x00U ||
            pin_query[8] != 0x00U || pin_query[12] != 0x15U ||
            pin_query[16] != 0x02U || pin_query[20] != 0xb7U ||
            pin_query[24] != 0xc9U || pin_query[25] != 0x7eU ||
            pin_query[26] != 0xa0U || pin_query[27] != 0x7dU ||
            pin_query[28] != 0xb7U || pin_query[36] != 0x08U ||
            pin_query[40] != 0x04U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_input_dialog_peer(
                &pw, TG_PEER_USER_CONSTRUCTOR, 0UL, 5UL, 0UL, 0UL, 0) ==
            TG_MTPROTO_TL_OK) {
            return 2;
        }
        /* folders.editPeerFolders#6847d0ab, one inputFolderPeer#fbd2c296 of
           a basic group into folder 1: 4 + vector 8 + 4 + inputPeerChat 12
           + folder 4 = 32 bytes. */
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_folders_edit_peer_folder(
                &pw, 1UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 32UL || pin_query[0] != 0xabU ||
            pin_query[1] != 0xd0U || pin_query[2] != 0x47U ||
            pin_query[3] != 0x68U || pin_query[4] != 0x15U ||
            pin_query[7] != 0x1cU || pin_query[8] != 0x01U ||
            pin_query[12] != 0x96U || pin_query[13] != 0xc2U ||
            pin_query[14] != 0xd2U || pin_query[15] != 0xfbU ||
            pin_query[16] != 0xb9U || pin_query[20] != 0x08U ||
            pin_query[28] != 0x01U || pin_query[31] != 0x00U) {
            return 2;
        }
        /* A later page of the Archive: flags 3 (exclude_pinned + folder),
           folder_id 1, the offset date and id, inputPeerEmpty when no peer
           is given, limit 10, hash 0 -> 36 bytes. The plain call still asks
           the main list from the start. */
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_get_dialogs_folder_page(
                &pw, 1UL, 1, 10UL, 0x11223344UL, 77UL, 0UL, 0UL, 0UL, 0UL,
                0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 36UL || pin_query[4] != 0x03U ||
            pin_query[8] != 0x01U || pin_query[12] != 0x44U ||
            pin_query[15] != 0x11U || pin_query[16] != 77U ||
            pin_query[20] != 0xeaU || pin_query[24] != 10U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_get_dialogs(&pw, 10UL) !=
                TG_MTPROTO_TL_OK ||
            pin_query[4] != 0x02U || pin_query[8] != 0x00U ||
            pin_query[12] != 0x00U) {
            return 2;
        }
        /* Read, unread mark, delete and leave, on a basic group
           (inputPeerChat, 12 bytes) and on a channel (inputChannel, 20). */
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_read_history_peer(
                &pw, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0, 0x7fffffffUL) != TG_MTPROTO_TL_OK ||
            pw.length != 20UL || pin_query[0] != 0x3aU ||
            pin_query[1] != 0x6dU || pin_query[2] != 0x30U ||
            pin_query[3] != 0x0eU || pin_query[4] != 0xb9U ||
            pin_query[8] != 0x08U || pin_query[16] != 0xffU ||
            pin_query[19] != 0x7fU) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_read_history_peer(
                &pw, TG_PEER_CHANNEL_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0x11223344UL, 0x55667788UL, 1, 9UL) != TG_MTPROTO_TL_OK ||
            pw.length != 28UL || pin_query[0] != 0x37U ||
            pin_query[1] != 0x49U || pin_query[2] != 0x10U ||
            pin_query[3] != 0xccU || pin_query[4] != 0x28U ||
            pin_query[7] != 0xf3U || pin_query[8] != 0x08U ||
            pin_query[16] != 0x88U || pin_query[24] != 9U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_read_history_peer(
                &pw, TG_PEER_CHANNEL_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0, 9UL) == TG_MTPROTO_TL_OK) {
            return 2; /* a channel needs its access hash */
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_mark_dialog_unread(
                &pw, 1, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 24UL || pin_query[0] != 0xf8U ||
            pin_query[1] != 0x06U || pin_query[2] != 0x50U ||
            pin_query[3] != 0x8cU || pin_query[4] != 0x01U ||
            pin_query[8] != 0xb7U || pin_query[12] != 0xb9U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_mark_dialog_unread(
                &pw, 0, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pin_query[4] != 0x00U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_get_dialog_unread_marks(&pw) !=
                TG_MTPROTO_TL_OK ||
            pw.length != 8UL || pin_query[0] != 0x22U ||
            pin_query[1] != 0x22U || pin_query[2] != 0x20U ||
            pin_query[3] != 0x21U || pin_query[4] != 0x00U) {
            return 2;
        }
        /* Drafts: saveDraft with a text and with none (that deletes it),
           getAllDrafts, and the clear_draft bit of a message sent. */
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_save_draft(
                &pw, "ciao", 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 28UL || pin_query[0] != 0x8eU ||
            pin_query[1] != 0x30U || pin_query[2] != 0xaeU ||
            pin_query[3] != 0x54U || pin_query[4] != 0x00U ||
            pin_query[8] != 0xb9U || pin_query[20] != 0x04U ||
            pin_query[21] != 'c' || pin_query[24] != 'o') {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_save_draft(
                &pw, "", 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 24UL || pin_query[20] != 0x00U) {
            return 2;
        }
        /* With a reply: flags.4 and, before the peer, inputReplyToMessage
           with no flags and the message (12 bytes more); deleting the
           draft drops the reply. */
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_save_draft(
                &pw, "ciao", 321UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 40UL || pin_query[4] != 0x10U ||
            pin_query[8] != 0x10U || pin_query[9] != 0xbeU ||
            pin_query[10] != 0x9fU || pin_query[11] != 0x86U ||
            pin_query[12] != 0x00U || pin_query[16] != 0x41U ||
            pin_query[17] != 0x01U || pin_query[20] != 0xb9U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_save_draft(
                &pw, "", 321UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 24UL || pin_query[4] != 0x00U) {
            return 2;
        }
        {
            /* A draft with styles set for it: flags.3 and, after the text,
               the vector with them (bold at 0, 4 long). The draft deleted
               while styles are set carries none, and neither does the
               draft after the styles were taken away. */
            tg_mtproto_send_style bold;

            memset(&bold, 0, sizeof(bold));
            bold.kind = TG_MTPROTO_STYLE_BOLD;
            bold.length = 4UL;
            tg_mtproto_send_set_styles(&bold, 1);
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_build_messages_save_draft(
                    &pw, "ciao", 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                    0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
                pw.length != 48UL || pin_query[4] != 0x08U ||
                pin_query[28] != 0x15U || pin_query[29] != 0xc4U ||
                pin_query[32] != 0x01U || pin_query[36] != 0xc9U ||
                pin_query[37] != 0x0bU || pin_query[40] != 0x00U ||
                pin_query[44] != 0x04U) {
                tg_mtproto_send_set_styles(0, 0);
                puts("login self-test: a draft is saved without its styles");
                return 2;
            }
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_build_messages_save_draft(
                    &pw, "", 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                    0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
                pw.length != 24UL || pin_query[4] != 0x00U) {
                tg_mtproto_send_set_styles(0, 0);
                puts("login self-test: a deleted draft carries styles");
                return 2;
            }
            tg_mtproto_send_set_styles(0, 0);
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_build_messages_save_draft(
                    &pw, "ciao", 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                    0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
                pw.length != 28UL || pin_query[4] != 0x00U) {
                return 2;
            }
            /* In forum topic 40: a draft names the topic in top_msg_id
               (flags.4, then inputReplyToMessage flags.0: reply_to_msg_id
               40, top_msg_id 40); one that answers message 55 there names
               55 and the topic; a deleted one still names the topic.
               General (1) is the whole chat. */
            tg_mtproto_send_set_topic(40UL);
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_build_messages_save_draft(
                    &pw, "ciao", 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                    0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
                pw.length != 44UL || tg_read_u32_le(pin_query + 4) != 16UL ||
                tg_read_u32_le(pin_query + 8) !=
                    TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR ||
                tg_read_u32_le(pin_query + 12) != 1UL ||
                tg_read_u32_le(pin_query + 16) != 40UL ||
                tg_read_u32_le(pin_query + 20) != 40UL) {
                tg_mtproto_send_set_topic(0UL);
                puts("login self-test: a topic's draft");
                return 2;
            }
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_build_messages_save_draft(
                    &pw, "ciao", 55UL, TG_PEER_CHAT_CONSTRUCTOR,
                    0x01020304UL, 0x05060708UL, 0UL, 0UL, 0) !=
                    TG_MTPROTO_TL_OK ||
                pw.length != 44UL || tg_read_u32_le(pin_query + 12) != 1UL ||
                tg_read_u32_le(pin_query + 16) != 55UL ||
                tg_read_u32_le(pin_query + 20) != 40UL) {
                tg_mtproto_send_set_topic(0UL);
                puts("login self-test: a topic's draft that replies");
                return 2;
            }
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_build_messages_save_draft(
                    &pw, "", 55UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                    0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
                tg_read_u32_le(pin_query + 4) != 16UL ||
                tg_read_u32_le(pin_query + 20) != 40UL) {
                tg_mtproto_send_set_topic(0UL);
                puts("login self-test: a topic's draft deleted");
                return 2;
            }
            tg_mtproto_send_set_topic(1UL);
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_build_messages_save_draft(
                    &pw, "ciao", 0UL, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL,
                    0x05060708UL, 0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
                pw.length != 28UL || pin_query[4] != 0x00U) {
                tg_mtproto_send_set_topic(0UL);
                puts("login self-test: General's draft named a topic");
                return 2;
            }
            tg_mtproto_send_set_topic(0UL);
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_get_all_drafts(&pw) !=
                TG_MTPROTO_TL_OK ||
            pw.length != 4UL || pin_query[0] != 0x65U ||
            pin_query[1] != 0x8dU || pin_query[2] != 0x3fU ||
            pin_query[3] != 0x6aU) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        tg_mtproto_send_set_clear_draft(1);
        if (tg_mtproto_build_messages_send_self(&pw, "x", 0UL, 1UL, 2UL) !=
                TG_MTPROTO_TL_OK ||
            pin_query[4] != 0x80U) {
            tg_mtproto_send_set_clear_draft(0);
            return 2;
        }
        tg_mtproto_send_set_clear_draft(0);
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_send_self(&pw, "x", 7UL, 1UL, 2UL) !=
                TG_MTPROTO_TL_OK ||
            pin_query[4] != 0x01U) {
            return 2;
        }
        /* A mention by name: flags bit 3, and after random_id a vector of
           one inputMessageEntityMentionName with its inputUser; the
           message after it carries none unless they are set again. */
        {
            unsigned char mq[80];
            tg_mtproto_tl_writer mw;
            tg_mtproto_send_mention one;

            memset(&one, 0, sizeof(one));
            one.offset = 5UL;
            one.length = 4UL;
            one.user_id_lo = 0x01020304UL;
            one.access_hash_hi = 0x0a0b0c0dUL;
            one.access_hash_lo = 0x11121314UL;
            tg_mtproto_send_set_mentions(&one, 1);
            tg_mtproto_tl_writer_init(&mw, mq, sizeof(mq));
            if (tg_mtproto_build_messages_send_self(&mw, "ciao Anna", 0UL,
                                                    1UL, 2UL) !=
                    TG_MTPROTO_TL_OK ||
                /* ctor, flags, peer, "ciao Anna" (12), random_id (8),
                   vector + count (8), the entity (4+4+4 + 4+8+8). */
                mw.length != 4UL + 4UL + 4UL + 12UL + 8UL + 8UL + 32UL ||
                mq[4] != 0x08U ||
                mq[32] != 0x15U || mq[33] != 0xc4U || mq[34] != 0xb5U ||
                mq[35] != 0x1cU || mq[36] != 0x01U ||
                mq[40] != 0xc9U || mq[41] != 0x68U || mq[42] != 0x8eU ||
                mq[43] != 0x20U || mq[44] != 0x05U || mq[48] != 0x04U ||
                mq[52] != 0xc6U || mq[53] != 0x58U || mq[54] != 0x11U ||
                mq[55] != 0xf2U || mq[56] != 0x04U || mq[59] != 0x01U ||
                mq[64] != 0x14U || mq[71] != 0x0aU) {
                tg_mtproto_send_set_mentions(0, 0);
                puts("login self-test: sendMessage with a mention by name "
                     "built wrong");
                return 2;
            }
            tg_mtproto_send_set_mentions(0, 0);
            tg_mtproto_tl_writer_init(&mw, mq, sizeof(mq));
            if (tg_mtproto_build_messages_send_self(&mw, "ciao Anna", 0UL,
                                                    1UL, 2UL) !=
                    TG_MTPROTO_TL_OK ||
                mw.length != 32UL || mq[4] != 0x00U) {
                puts("login self-test: a mention outlived its message");
                return 2;
            }
        }
        /* Formatting: flags bit 3 again, and the entities in the order of
           the text, the styles and a mention by name merged: bold at 0,
           the mention at 5, a block at 10 with its empty language, a
           spoiler at 14. A stretch of no length, or of no known kind, is
           left out; the message after carries nothing. */
        {
            static const tg_mtproto_send_style styles[5] = {
                { TG_MTPROTO_STYLE_BOLD, 0UL, 4UL, 0, 0UL },
                { TG_MTPROTO_STYLE_ITALIC, 6UL, 0UL, 0, 0UL }, /* no length */
                { 99UL, 7UL, 2UL, 0, 0UL },            /* no such kind */
                { TG_MTPROTO_STYLE_PRE, 10UL, 3UL, 0, 0UL },
                { TG_MTPROTO_STYLE_SPOILER, 14UL, 2UL, 0, 0UL },
            };
            static const unsigned long kinds[6] = {
                TG_MTPROTO_STYLE_BOLD, TG_MTPROTO_STYLE_ITALIC,
                TG_MTPROTO_STYLE_CODE, TG_MTPROTO_STYLE_PRE,
                TG_MTPROTO_STYLE_STRIKE, TG_MTPROTO_STYLE_SPOILER
            };
            static const unsigned long ctors[6] = {
                0xbd610bc9UL, 0x826f8b60UL, 0x28a20571UL, 0x73924be0UL,
                0xbf0693d4UL, 0x32ca960fUL
            };
            unsigned char sq[160];
            tg_mtproto_tl_writer sw;
            tg_mtproto_tl_reader sr;
            tg_mtproto_send_mention who;
            const unsigned char *bytes;
            unsigned long length;
            unsigned long a;
            unsigned long b;
            int ok_style;
            int k;

            memset(&who, 0, sizeof(who));
            who.offset = 5UL;
            who.length = 4UL;
            who.user_id_lo = 0x01020304UL;
            tg_mtproto_send_set_mentions(&who, 1);
            tg_mtproto_send_set_styles(styles, 5);
            tg_mtproto_tl_writer_init(&sw, sq, sizeof(sq));
            ok_style = tg_mtproto_build_messages_send_self(
                           &sw, "ciao Anna, x = 1 ok", 0UL, 1UL, 2UL) ==
                       TG_MTPROTO_TL_OK && sq[4] == 0x08U;
            tg_mtproto_tl_reader_init(&sr, sq, sw.length);
            sr.offset = 12UL; /* past sendMessage, its flags and the peer */
            ok_style = ok_style &&
                tg_mtproto_tl_read_bytes(&sr, &bytes, &length) ==
                    TG_MTPROTO_TL_OK && length == 19UL &&
                tg_mtproto_tl_read_u64(&sr, &a, &b) == TG_MTPROTO_TL_OK &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == TG_VECTOR_CONSTRUCTOR &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 4UL &&
                /* bold 0..4 */
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 0xbd610bc9UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 0UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 4UL &&
                /* the mention at 5 */
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 0x208e68c9UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 5UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 4UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 0xf21158c6UL &&
                tg_mtproto_tl_read_u64(&sr, &a, &b) == TG_MTPROTO_TL_OK &&
                b == 0x01020304UL &&
                tg_mtproto_tl_read_u64(&sr, &a, &b) == TG_MTPROTO_TL_OK &&
                /* the block at 10, no language */
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 0x73924be0UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 10UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 3UL &&
                tg_mtproto_tl_read_bytes(&sr, &bytes, &length) ==
                    TG_MTPROTO_TL_OK && length == 0UL &&
                /* the spoiler at 14 */
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 0x32ca960fUL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 14UL &&
                tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                a == 2UL && sr.offset == sw.length;
            /* every kind has the constructor of the schema */
            for (k = 0; k < 6; ++k) {
                tg_mtproto_send_style one_style;

                memset(&one_style, 0, sizeof(one_style));
                one_style.kind = kinds[k];
                one_style.offset = 0UL;
                one_style.length = 1UL;
                tg_mtproto_send_set_mentions(0, 0);
                tg_mtproto_send_set_styles(&one_style, 1);
                tg_mtproto_tl_writer_init(&sw, sq, sizeof(sq));
                ok_style = ok_style &&
                    tg_mtproto_build_messages_send_self(&sw, "x", 0UL, 1UL,
                                                        2UL) ==
                        TG_MTPROTO_TL_OK &&
                    sq[4] == 0x08U &&
                    /* ctor, flags, peer, "x" (4), random_id (8), vector +
                       count (8): the entity starts at 32 */
                    ((unsigned long)sq[32] | ((unsigned long)sq[33] << 8) |
                     ((unsigned long)sq[34] << 16) |
                     ((unsigned long)sq[35] << 24)) == ctors[k];
            }
            {
                /* A link with its address and a block with its language:
                   messageEntityTextUrl#76a6d327 offset 0 length 4 and the
                   address as a string, then messageEntityPre#73924be0
                   offset 5 length 3 and "c". A link without an address is
                   left out. */
                static const char addr[] = "https://x.org/a";
                tg_mtproto_send_style two[3];

                memset(two, 0, sizeof(two));
                two[0].kind = TG_MTPROTO_STYLE_LINK;
                two[0].length = 4UL;
                two[0].arg = addr;
                two[0].arg_len = sizeof(addr) - 1UL;
                two[1].kind = TG_MTPROTO_STYLE_LINK; /* no address */
                two[1].offset = 4UL;
                two[1].length = 1UL;
                two[2].kind = TG_MTPROTO_STYLE_PRE;
                two[2].offset = 5UL;
                two[2].length = 3UL;
                two[2].arg = "c++"; /* two bytes of it are the language */
                two[2].arg_len = 1UL;
                tg_mtproto_send_set_mentions(0, 0);
                tg_mtproto_send_set_styles(two, 3);
                tg_mtproto_tl_writer_init(&sw, sq, sizeof(sq));
                ok_style = ok_style &&
                    tg_mtproto_build_messages_send_self(
                        &sw, "site int", 0UL, 1UL, 2UL) ==
                        TG_MTPROTO_TL_OK;
                /* ctor, flags, peer, "site int" (12), random_id (8),
                   vector (4): the count is at 36 */
                tg_mtproto_tl_reader_init(&sr, sq, sw.length);
                sr.offset = 36UL;
                ok_style = ok_style &&
                    tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                    a == 2UL &&
                    tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                    a == 0x76a6d327UL &&
                    tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                    a == 0UL &&
                    tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                    a == 4UL &&
                    tg_mtproto_tl_read_bytes(&sr, &bytes, &length) ==
                        TG_MTPROTO_TL_OK &&
                    length == sizeof(addr) - 1UL &&
                    memcmp(bytes, addr, (size_t)length) == 0 &&
                    tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                    a == 0x73924be0UL &&
                    tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                    a == 5UL &&
                    tg_mtproto_tl_read_u32(&sr, &a) == TG_MTPROTO_TL_OK &&
                    a == 3UL &&
                    tg_mtproto_tl_read_bytes(&sr, &bytes, &length) ==
                        TG_MTPROTO_TL_OK &&
                    length == 1UL && bytes[0] == 'c' &&
                    sr.offset == sw.length;
            }
            tg_mtproto_send_set_styles(0, 0);
            tg_mtproto_send_set_mentions(0, 0);
            tg_mtproto_tl_writer_init(&sw, sq, sizeof(sq));
            ok_style = ok_style &&
                tg_mtproto_build_messages_send_self(&sw, "x", 0UL, 1UL,
                                                    2UL) ==
                    TG_MTPROTO_TL_OK &&
                sw.length == 24UL && sq[4] == 0x00U;
            if (!ok_style) {
                puts("login self-test: sendMessage with formatting built "
                     "wrong");
                return 2;
            }
        }
        /* updateDraftMessage read back: a plain draft, one that replies
           with a quote, a deleted one, and the ones left alone. */
        {
            unsigned char ub[96];
            tg_mtproto_tl_writer uw;
            tg_mtproto_tl_reader ur;
            tg_mtproto_dialog_peer up;
            char ut[8];
            int has = 0;
            int cut = 0;
            unsigned long when = 0UL;
            unsigned long reply = 99UL;

            tg_mtproto_tl_writer_init(&uw, ub, sizeof(ub));
            if (tg_mtproto_tl_write_u32(&uw, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, TG_PEER_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&uw, 0UL, 77UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 2UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&uw, "ciao a tutti") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 1700000000UL) !=
                    TG_MTPROTO_TL_OK) {
                return 2;
            }
            tg_mtproto_tl_reader_init(&ur, ub, uw.length);
            if (tg_mtproto_read_update_draft(&ur, &up, &has, ut, sizeof(ut),
                                             &cut, &when, &reply) !=
                    TG_MTPROTO_TL_OK ||
                !has || !cut || strcmp(ut, "ciao a ") != 0 ||
                when != 1700000000UL || reply != 0UL ||
                up.peer_constructor != TG_PEER_USER_CONSTRUCTOR ||
                up.id_lo != 77UL) {
                return 2;
            }
            /* A forum topic's draft (flags.0, top_msg_id 40): the topic
               reader gives the topic, the plain reader leaves it alone. */
            {
                unsigned long topic = 0UL;

                tg_mtproto_tl_writer_init(&uw, ub, sizeof(ub));
                (void)tg_mtproto_tl_write_u32(&uw, 1UL);
                (void)tg_mtproto_tl_write_u32(&uw,
                                              TG_PEER_CHANNEL_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u64(&uw, 0UL, 88UL);
                (void)tg_mtproto_tl_write_u32(&uw, 40UL);
                (void)tg_mtproto_tl_write_u32(&uw,
                                              TG_DRAFT_MESSAGE_CONSTRUCTOR);
                (void)tg_mtproto_tl_write_u32(&uw, 0UL);
                (void)tg_write_string(&uw, "nel topic");
                (void)tg_mtproto_tl_write_u32(&uw, 1700000000UL);
                tg_mtproto_tl_reader_init(&ur, ub, uw.length);
                if (tg_mtproto_read_update_draft_topic(
                        &ur, &up, &has, ut, sizeof(ut), &cut, &when, &reply,
                        &topic) != TG_MTPROTO_TL_OK ||
                    topic != 40UL || !has || up.id_lo != 88UL ||
                    strncmp(ut, "nel top", 7U) != 0) {
                    puts("login self-test: a topic's draft read");
                    return 2;
                }
                tg_mtproto_tl_reader_init(&ur, ub, uw.length);
                if (tg_mtproto_read_update_draft(&ur, &up, &has, ut,
                                                 sizeof(ut), &cut, &when,
                                                 &reply) ==
                    TG_MTPROTO_TL_OK) {
                    puts("login self-test: a topic's draft taken as the "
                         "chat's");
                    return 2;
                }
            }
            tg_mtproto_tl_writer_init(&uw, ub, sizeof(ub));
            if (tg_mtproto_tl_write_u32(&uw, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, TG_PEER_CHAT_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&uw, 0UL, 78UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 16UL | 8UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(
                    &uw, TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 4UL | 16UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 55UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&uw, "quoted") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 3UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&uw, "si") != TG_MTPROTO_TL_OK) {
                return 2;
            }
            tg_mtproto_tl_reader_init(&ur, ub, uw.length);
            if (tg_mtproto_read_update_draft(&ur, &up, &has, ut, sizeof(ut),
                                             &cut, &when, &reply) !=
                    TG_MTPROTO_TL_OK ||
                !has || cut || strcmp(ut, "si") != 0 || when != 0UL ||
                up.id_lo != 78UL || reply != 55UL) {
                return 2;
            }
            {
                /* A draft with styles (flags.3): bold on "bold", and the
                   date after the vector is read too. Cut short, the same
                   draft stays plain. */
                char styled[32];

                tg_mtproto_tl_writer_init(&uw, ub, sizeof(ub));
                if (tg_mtproto_tl_write_u32(&uw, 0UL) != TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, TG_PEER_USER_CONSTRUCTOR) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u64(&uw, 0UL, 79UL) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(
                        &uw, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, 8UL) != TG_MTPROTO_TL_OK ||
                    tg_write_string(&uw, "ciao bold") != TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, TG_VECTOR_CONSTRUCTOR) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, 1UL) != TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, 0xbd610bc9UL) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, 5UL) != TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, 4UL) != TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&uw, 1700000001UL) !=
                        TG_MTPROTO_TL_OK) {
                    return 2;
                }
                tg_mtproto_tl_reader_init(&ur, ub, uw.length);
                if (tg_mtproto_read_update_draft(&ur, &up, &has, styled,
                                                 sizeof(styled), &cut,
                                                 &when, 0) != TG_MTPROTO_TL_OK ||
                    !has || cut ||
                    strcmp(styled, "ciao \034bold\034") != 0 ||
                    when != 1700000001UL || up.id_lo != 79UL) {
                    puts("login self-test: a draft's styles are not read");
                    return 2;
                }
                tg_mtproto_tl_reader_init(&ur, ub, uw.length);
                if (tg_mtproto_read_update_draft(&ur, &up, &has, ut,
                                                 sizeof(ut), &cut, &when, 0) !=
                        TG_MTPROTO_TL_OK ||
                    !has || !cut || strcmp(ut, "ciao bo") != 0 ||
                    when != 1700000001UL) {
                    puts("login self-test: a cut draft took its styles");
                    return 2;
                }
            }
            tg_mtproto_tl_writer_init(&uw, ub, sizeof(ub));
            if (tg_mtproto_tl_write_u32(&uw, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, TG_PEER_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&uw, 0UL, 77UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(
                    &uw, TG_DRAFT_MESSAGE_EMPTY_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 1UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&uw, 9UL) != TG_MTPROTO_TL_OK) {
                return 2;
            }
            tg_mtproto_tl_reader_init(&ur, ub, uw.length);
            has = 1;
            if (tg_mtproto_read_update_draft(&ur, &up, &has, ut, sizeof(ut),
                                             &cut, &when, 0) !=
                    TG_MTPROTO_TL_OK ||
                has || ut[0] != '\0' || when != 9UL) {
                return 2;
            }
            /* A forum topic's draft (top_msg_id) is not this chat's. */
            ub[0] = 0x01U;
            tg_mtproto_tl_reader_init(&ur, ub, uw.length);
            if (tg_mtproto_read_update_draft(&ur, &up, &has, ut, sizeof(ut),
                                             &cut, &when, 0) ==
                TG_MTPROTO_TL_OK) {
                return 2;
            }
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_delete_history(
                &pw, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 24UL || pin_query[0] != 0x2aU ||
            pin_query[1] != 0x92U || pin_query[2] != 0x8fU ||
            pin_query[3] != 0xb0U || pin_query[4] != 0x00U ||
            pin_query[8] != 0xb9U || pin_query[20] != 0x00U) {
            return 2;
        }
        /* for the other side too: revoke, flags.1, and nothing else */
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_delete_history(
                &pw, TG_PEER_USER_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0x11223344UL, 0x55667788UL, 1, 1) != TG_MTPROTO_TL_OK ||
            pin_query[4] != 0x02U || pin_query[5] != 0x00U ||
            pin_query[6] != 0x00U || pin_query[7] != 0x00U) {
            puts("login self-test: deleteHistory for both sides built wrong");
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_messages_delete_history(
                &pw, TG_PEER_CHANNEL_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0x11223344UL, 0x55667788UL, 1, 0) == TG_MTPROTO_TL_OK) {
            return 2; /* a channel's history is not ours to delete */
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_leave_peer(
                &pw, TG_PEER_CHAT_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0UL, 0UL, 0) != TG_MTPROTO_TL_OK ||
            pw.length != 20UL || pin_query[0] != 0xabU ||
            pin_query[1] != 0x5cU || pin_query[2] != 0x18U ||
            pin_query[3] != 0xa2U || pin_query[4] != 0x00U ||
            pin_query[8] != 0x08U || pin_query[16] != 0x3fU ||
            pin_query[19] != 0xf7U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_leave_peer(
                &pw, TG_PEER_CHANNEL_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0x11223344UL, 0x55667788UL, 1) != TG_MTPROTO_TL_OK ||
            pw.length != 24UL || pin_query[0] != 0x95U ||
            pin_query[1] != 0xaaU || pin_query[2] != 0x36U ||
            pin_query[3] != 0xf8U || pin_query[4] != 0x28U ||
            pin_query[8] != 0x08U || pin_query[16] != 0x88U) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
        if (tg_mtproto_build_leave_peer(
                &pw, TG_PEER_USER_CONSTRUCTOR, 0x01020304UL, 0x05060708UL,
                0x11223344UL, 0x55667788UL, 1) == TG_MTPROTO_TL_OK) {
            return 2; /* a private chat is deleted, not left */
        }
        /* The unread marks: a folder entry is skipped, a chat is kept. */
        {
            static tg_mtproto_dialog_peer_list marks;
            unsigned long left = 7UL;

            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_tl_write_u32(&pw, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&pw, 2UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&pw,
                                        TG_DIALOG_PEER_FOLDER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&pw, 1UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&pw, TG_DIALOG_PEER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&pw, TG_PEER_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&pw, 0UL, 0x00abcdefUL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_parse_dialog_unread_marks(pin_query, pw.length,
                                                     &marks) !=
                    TG_MTPROTO_TL_OK ||
                marks.count != 1UL ||
                marks.peers[0].peer_constructor != TG_PEER_USER_CONSTRUCTOR ||
                marks.peers[0].id_lo != 0x00abcdefUL) {
                return 2;
            }
            if (tg_folders_parse_self_test() != 0) {
                return 2;
            }
            tg_mtproto_tl_writer_init(&pw, pin_query, sizeof(pin_query));
            if (tg_mtproto_tl_write_u32(&pw, 5UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&pw, 5UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&pw, 300UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_parse_affected_history_offset(
                    TG_MESSAGES_AFFECTED_HISTORY_CONSTRUCTOR, pin_query,
                    pw.length, &left) != TG_MTPROTO_TL_OK ||
                left != 300UL ||
                tg_mtproto_parse_affected_history_offset(
                    0x12345678UL, pin_query, pw.length, &left) ==
                    TG_MTPROTO_TL_OK ||
                left != 0UL) {
                return 2;
            }
        }
    }
    /* The same body parses under messages.peerDialogs too -- the getPeerDialogs
       reply leads with the dialogs vector, so the read_outbox cursor (the "seen"
       source) is reachable without a dedicated peerDialogs parser. */
    if (tg_mtproto_parse_dialog_peer_list(TG_MESSAGES_PEER_DIALOGS_CONSTRUCTOR,
                                          peer_rpc, writer.length,
                                          &peer_list) != TG_MTPROTO_TL_OK ||
        peer_list.count != 2UL ||
        peer_list.peers[0].read_outbox_max_id != 10UL ||
        peer_list.peers[1].read_outbox_max_id != 20UL) {
        return 2;
    }
    /* Case 1: Plain text draft (draftMessage#96eaa5eb) on dialog 0 of 3.
       The draft message string embeds a 4-byte-aligned fake dialog#d58a08c6
       record so only an exact skip of draftMessage#96eaa5eb (not a resync
       scan) lands on the real dialog 1: all 3 dialogs kept with top_message
       and unread_count. */
    {
        unsigned char fake_dlg_in_draft[55];
        tg_mtproto_tl_writer dw;

        fake_dlg_in_draft[0] = 'a';
        fake_dlg_in_draft[1] = 'b';
        fake_dlg_in_draft[2] = 'c';
        tg_mtproto_tl_writer_init(&dw, fake_dlg_in_draft + 3,
                                  sizeof(fake_dlg_in_draft) - 3UL);
        if (tg_mtproto_tl_write_u32(&dw, TG_DIALOG_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, TG_PEER_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&dw, 0UL, 0xdeadbeefUL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 99UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 99UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 99UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 99UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw,
                                    TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&dw, 0UL) != TG_MTPROTO_TL_OK) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
            /* Dialog 0: flags=2 (draft), draftMessage#96eaa5eb flags=128 (effect) */
            tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x11111111UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 10UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 8UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 9UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer,
                                    TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 128UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_bytes(&writer, fake_dlg_in_draft,
                                      3UL + dw.length) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 1700000000UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0x01020304UL, 0x05060708UL) !=
                TG_MTPROTO_TL_OK ||
            /* Dialog 1: clean */
            tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_PEER_CHAT_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x22222222UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 20UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 18UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 19UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer,
                                    TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            /* Dialog 2: clean */
            tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_PEER_CHANNEL_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x33333333UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 30UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 28UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 29UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer,
                                    TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_dialog_peer_list(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                              peer_rpc, writer.length,
                                              &peer_list) != TG_MTPROTO_TL_OK ||
            peer_list.count != 3UL ||
            peer_list.peers[0].id_lo != 0x11111111UL ||
            peer_list.peers[0].top_message != 10UL ||
            peer_list.peers[0].unread_count != 1UL ||
            peer_list.peers[1].id_lo != 0x22222222UL ||
            peer_list.peers[1].top_message != 20UL ||
            peer_list.peers[1].unread_count != 2UL ||
            peer_list.peers[2].id_lo != 0x33333333UL ||
            peer_list.peers[2].top_message != 30UL ||
            peer_list.peers[2].unread_count != 3UL ||
            tg_mtproto_parse_dialog_peer_cache(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                               peer_rpc, writer.length,
                                               &peer_cache) !=
                TG_MTPROTO_TL_OK ||
            peer_cache.count != 3UL ||
            peer_cache.entries[0].id_lo != 0x11111111UL ||
            peer_cache.entries[0].top_message != 10UL ||
            peer_cache.entries[0].unread_count != 1UL ||
            peer_cache.entries[1].id_lo != 0x22222222UL ||
            peer_cache.entries[1].top_message != 20UL ||
            peer_cache.entries[1].unread_count != 2UL ||
            peer_cache.entries[2].id_lo != 0x33333333UL ||
            peer_cache.entries[2].top_message != 30UL ||
            peer_cache.entries[2].unread_count != 3UL) {
            return 2;
        }
    }
    /* Case 2: Media draft (flags.5, bit 32) on dialog 1 of 3: resyncs to
       dialog 2 and keeps all 3 dialogs with top_message and unread_count. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        /* Dialog 0: clean */
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x11111111UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 10UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 8UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 9UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        /* Dialog 1: flags=2 (draft), draftMessage#96eaa5eb flags=32 (media) */
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_CHAT_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x22222222UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 20UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 18UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 19UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 32UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xdeadbeefUL) != TG_MTPROTO_TL_OK ||
        /* Dialog 2: clean dialog after the resync */
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_CHANNEL_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x33333333UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 30UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 28UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 29UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_list(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                          peer_rpc, writer.length,
                                          &peer_list) != TG_MTPROTO_TL_OK ||
        peer_list.count != 3UL ||
        peer_list.peers[0].id_lo != 0x11111111UL ||
        peer_list.peers[0].top_message != 10UL ||
        peer_list.peers[0].unread_count != 1UL ||
        peer_list.peers[1].id_lo != 0x22222222UL ||
        peer_list.peers[1].top_message != 20UL ||
        peer_list.peers[1].unread_count != 2UL ||
        peer_list.peers[2].id_lo != 0x33333333UL ||
        peer_list.peers[2].top_message != 30UL ||
        peer_list.peers[2].unread_count != 3UL ||
        tg_mtproto_parse_dialog_peer_cache(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 3UL ||
        peer_cache.entries[0].id_lo != 0x11111111UL ||
        peer_cache.entries[0].top_message != 10UL ||
        peer_cache.entries[0].unread_count != 1UL ||
        peer_cache.entries[1].id_lo != 0x22222222UL ||
        peer_cache.entries[1].top_message != 20UL ||
        peer_cache.entries[1].unread_count != 2UL ||
        peer_cache.entries[2].id_lo != 0x33333333UL ||
        peer_cache.entries[2].top_message != 30UL ||
        peer_cache.entries[2].unread_count != 3UL) {
        return 2;
    }
    /* Case 2b: a draft that answers a message and has formatting (as the
       window and the phones save them) on dialog 0, an archived chat: the
       draft is skipped exactly, so the folder after it is read (a resync
       would lose it and show the chat out of the Archive), and the next
       dialog follows. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        /* Dialog 0: flags 2|16 (draft, folder_id) */
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL | 16UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x44444444UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 40UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 38UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 39UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        /* draftMessage flags 8|16: reply_to, message, entities, date */
        tg_mtproto_tl_write_u32(&writer, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 8UL | 16UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 55UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_bytes(&writer, (const unsigned char *)"bold reply",
                                  10UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xbd610bc9UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1700000000UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        /* Dialog 1: clean */
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_CHAT_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x55555555UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 50UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 48UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 49UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 5UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_list(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                          peer_rpc, writer.length,
                                          &peer_list) != TG_MTPROTO_TL_OK ||
        peer_list.count != 2UL ||
        peer_list.peers[0].id_lo != 0x44444444UL ||
        peer_list.peers[0].folder_id != 1UL ||
        peer_list.peers[0].unread_count != 4UL ||
        peer_list.peers[1].id_lo != 0x55555555UL ||
        peer_list.peers[1].top_message != 50UL ||
        peer_list.peers[1].read_outbox_max_id != 49UL) {
        return 2;
    }
    /* Case 3: Draft on the LAST dialog (with unparseable media tail), followed
       by messages/chats/users containing an extra user not in dialogs: both
       dialogs must be kept, and no extra non-dialog user/chat may be added
       (from_dialog count == dialog count ==peer_cache.count). */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        /* Dialog 0: clean */
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x11111111UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 10UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 8UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 9UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        /* Dialog 1 (LAST): draft with media (flags.5 = 32) */
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x22222222UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 20UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 18UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 19UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 32UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xdeadbeefUL) != TG_MTPROTO_TL_OK ||
        /* messages: empty vector; chats: empty vector; users: 1 extra user
           (0x99999999) that is NOT in dialogs */
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL | 2UL | 4UL | 8UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x99999999UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x01020304UL, 0x05060708UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Extra") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Sender") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "extra") != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_cache(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 2UL ||
        !peer_cache.entries[0].from_dialog ||
        !peer_cache.entries[1].from_dialog ||
        peer_cache.entries[0].id_lo != 0x11111111UL ||
        peer_cache.entries[1].id_lo != 0x22222222UL ||
        peer_cache.entries[1].top_message != 20UL ||
        peer_cache.entries[1].unread_count != 2UL) {
        return 2;
    }
    /* Case 4: getPeerDialogs with a draft: read_outbox_max_id populated. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x44444444UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 50UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 40UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 42UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DRAFT_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "peer draft") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1700000001UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_list(TG_MESSAGES_PEER_DIALOGS_CONSTRUCTOR,
                                          peer_rpc, writer.length,
                                          &peer_list) != TG_MTPROTO_TL_OK ||
        peer_list.count != 1UL ||
        peer_list.peers[0].id_lo != 0x44444444UL ||
        peer_list.peers[0].read_outbox_max_id != 42UL) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 11UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 9UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 10UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_CHAT_FORBIDDEN_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x87654321UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Test Group") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL | 2UL | 4UL | 8UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x01020304UL, 0x05060708UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Ada") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Lovelace") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "ada") != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_cache(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 2UL || peer_cache.total_dialog_count != 1UL ||
        peer_cache.user_count != 1UL || peer_cache.chat_count != 1UL ||
        !peer_cache.entries[0].has_access_hash ||
        peer_cache.entries[0].access_hash_hi != 0x01020304UL ||
        peer_cache.entries[0].access_hash_lo != 0x05060708UL ||
        strcmp(peer_cache.entries[0].title, "Ada Lovelace") != 0 ||
        strcmp(peer_cache.entries[0].username, "ada") != 0 ||
        peer_cache.entries[1].peer_constructor != TG_PEER_CHAT_CONSTRUCTOR ||
        strcmp(peer_cache.entries[1].title, "Test Group") != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_CHANNEL_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x2468ace0UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 31UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 29UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 30UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 5UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_CHANNEL_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL << 13) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x2468ace0UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x11121314UL, 0x15161718UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Test Channel") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_cache(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 1UL || peer_cache.chat_count != 1UL ||
        peer_cache.entries[0].peer_constructor != TG_PEER_CHANNEL_CONSTRUCTOR ||
        peer_cache.entries[0].id_lo != 0x2468ace0UL ||
        !peer_cache.entries[0].has_access_hash ||
        peer_cache.entries[0].access_hash_hi != 0x11121314UL ||
        peer_cache.entries[0].access_hash_lo != 0x15161718UL ||
        strcmp(peer_cache.entries[0].title, "Test Channel") != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_DIALOG_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 11UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 9UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 10UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_NOTIFY_SETTINGS_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xdeadbeefUL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL | 2UL | 8UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x11111111UL, 0x22222222UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Grace") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "grace") != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_dialog_peer_cache(TG_MESSAGES_DIALOGS_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 1UL || peer_cache.user_count != 1UL ||
        !peer_cache.entries[0].has_access_hash ||
        peer_cache.entries[0].access_hash_hi != 0x11111111UL ||
        peer_cache.entries[0].access_hash_lo != 0x22222222UL ||
        strcmp(peer_cache.entries[0].title, "Grace") != 0 ||
        strcmp(peer_cache.entries[0].username, "grace") != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL | 2UL | 8UL | 32UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x33333333UL, 0x44444444UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Kaffaine") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "kaffobot") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xabcdef01UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_resolved_peer_cache(
            TG_CONTACTS_RESOLVED_PEER_CONSTRUCTOR, peer_rpc, writer.length,
            &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 1UL || peer_cache.user_count != 1UL ||
        !peer_cache.entries[0].has_access_hash ||
        peer_cache.entries[0].access_hash_hi != 0x33333333UL ||
        peer_cache.entries[0].access_hash_lo != 0x44444444UL ||
        strcmp(peer_cache.entries[0].title, "Kaffaine") != 0 ||
        strcmp(peer_cache.entries[0].username, "kaffobot") != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_PEER_CHANNEL_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x2468ace0UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_CHANNEL_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL << 13) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x2468ace0UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x11121314UL, 0x15161718UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Resolved Channel") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_resolved_peer_cache(
            TG_CONTACTS_RESOLVED_PEER_CONSTRUCTOR, peer_rpc, writer.length,
            &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 1UL || peer_cache.chat_count != 1UL ||
        peer_cache.entries[0].peer_constructor != TG_PEER_CHANNEL_CONSTRUCTOR ||
        !peer_cache.entries[0].has_access_hash ||
        peer_cache.entries[0].access_hash_hi != 0x11121314UL ||
        peer_cache.entries[0].access_hash_lo != 0x15161718UL ||
        strcmp(peer_cache.entries[0].title, "Resolved Channel") != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_CHANNEL_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x2468ace0UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_CHANNEL_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, (1UL << 6) | (1UL << 13)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x2468ace0UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x11121314UL, 0x15161718UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Amiga Group") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "amigagroup") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL | 2UL | 8UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0x33333333UL, 0x44444444UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Mario") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "mrossi") != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_contacts_search_peer_cache(
            TG_CONTACTS_FOUND_CONSTRUCTOR, peer_rpc, writer.length,
            &peer_cache) != TG_MTPROTO_TL_OK ||
        peer_cache.count != 2UL || peer_cache.user_count != 1UL ||
        peer_cache.chat_count != 1UL ||
        !peer_cache.entries[0].has_access_hash ||
        peer_cache.entries[0].access_hash_hi != 0x33333333UL ||
        peer_cache.entries[0].access_hash_lo != 0x44444444UL ||
        strcmp(peer_cache.entries[0].title, "Mario") != 0 ||
        strcmp(peer_cache.entries[0].username, "mrossi") != 0 ||
        peer_cache.entries[1].peer_constructor != TG_PEER_CHANNEL_CONSTRUCTOR ||
        !peer_cache.entries[1].has_access_hash ||
        peer_cache.entries[1].access_hash_hi != 0x11121314UL ||
        peer_cache.entries[1].access_hash_lo != 0x15161718UL ||
        strcmp(peer_cache.entries[1].title, "Amiga Group") != 0 ||
        strcmp(peer_cache.entries[1].username, "amigagroup") != 0) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 6UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 7UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 8UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_messages_summary(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                          rpc, writer.length, &messages) !=
            TG_MTPROTO_TL_OK ||
        messages.message_count != 6UL || messages.chat_count != 7UL ||
        messages.user_count != 8UL) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1000UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                TG_MESSAGE_FWD_HEADER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1111UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2221UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "forward reply") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1001UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2222UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "reply text") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1002UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2223UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "my text") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 8UL | 128UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1003UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_CHAT_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x87654321UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                TG_MESSAGE_REPLY_HEADER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, (1UL << 4) | (1UL << 6)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1002UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "reply quote") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2224UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "group reply") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0xbd610bc9UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 5UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &text_list) != TG_MTPROTO_TL_OK ||
        text_list.count != 4UL || text_list.total_message_count != 4UL ||
        text_list.messages[0].id != 1000UL ||
        text_list.messages[0].date != 2221UL ||
        text_list.messages[0].is_out ||
        strcmp(text_list.messages[0].text, "forward reply") != 0 ||
        text_list.messages[1].id != 1001UL ||
        text_list.messages[1].date != 2222UL ||
        text_list.messages[1].is_out ||
        strcmp(text_list.messages[1].text, "reply text") != 0 ||
        text_list.messages[2].id != 1002UL ||
        text_list.messages[2].date != 2223UL ||
        !text_list.messages[2].is_out ||
        strcmp(text_list.messages[2].text, "my text") != 0 ||
        text_list.messages[3].id != 1003UL ||
        text_list.messages[3].date != 2224UL ||
        text_list.messages[3].is_out ||
        /* messageEntityBold over "group" (offset 0, len 5) -> inline markers. */
        strcmp(text_list.messages[3].text, "\034group\034 reply") != 0 ||
        /* reply header: reply_to_msg_id (flags.4) + quote_text (flags.6). */
        !text_list.messages[3].has_reply ||
        text_list.messages[3].reply_to_msg_id != 1002UL ||
        strcmp(text_list.messages[3].reply_quote, "reply quote") != 0) {
        return 2;
    }
#if !defined(TG_NO_GUI)
    /* When a user was last here: found among a page's users by id, with
       the status the layer sends for someone seen recently (a flags word
       after the constructor), which the reader used to stop at. */
    {
        unsigned long when = 1UL;
        int kind = -1;
        int bot = -1;

        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
            /* a person seen recently */
            tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL | 64UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x501UL) !=
                TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Anna") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x7b197dc8UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            /* a person last seen at a time */
            tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL | 64UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x502UL) !=
                TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Marco") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x008c703fUL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 1700000123UL) !=
                TG_MTPROTO_TL_OK ||
            /* a bot: no status at all */
            tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL | (1UL << 14)) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x503UL) !=
                TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Helper") != TG_MTPROTO_TL_OK ||
            tg_mtproto_find_user_status(peer_rpc, writer.length, 0UL, 0x501UL,
                                        &kind, &when, &bot) != 1 ||
            kind != TG_MTPROTO_USER_STATUS_RECENTLY || when != 0UL ||
            bot != 0 ||
            tg_mtproto_find_user_status(peer_rpc, writer.length, 0UL, 0x502UL,
                                        &kind, &when, &bot) != 1 ||
            kind != TG_MTPROTO_USER_STATUS_OFFLINE ||
            when != 1700000123UL || bot != 0 ||
            tg_mtproto_find_user_status(peer_rpc, writer.length, 0UL, 0x503UL,
                                        &kind, &when, &bot) != 1 ||
            kind != TG_MTPROTO_USER_STATUS_UNKNOWN || bot != 1 ||
            tg_mtproto_find_user_status(peer_rpc, writer.length, 0UL, 0x504UL,
                                        &kind, &when, &bot) != 0 ||
            tg_mtproto_find_user_status(peer_rpc, writer.length, 0UL, 0UL,
                                        &kind, &when, &bot) != 0) {
            return 2;
        }
    }
#endif
    /* A message sent without a sound carries silent:flags.5, and only
       while it is asked for. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    tg_mtproto_send_set_silent(1);
    if (tg_mtproto_build_messages_send_peer(&writer, TG_PEER_USER_CONSTRUCTOR,
                                            0UL, 0x55UL, 0x11UL, 0x22UL, 1,
                                            "ciao", 0UL, 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        tg_read_u32_le(peer_rpc) != TG_MESSAGES_SEND_MESSAGE_CONSTRUCTOR ||
        tg_read_u32_le(peer_rpc + 4) != 32UL) {
        tg_mtproto_send_set_silent(0);
        return 2;
    }
    tg_mtproto_send_set_silent(0);
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_send_peer(&writer, TG_PEER_USER_CONSTRUCTOR,
                                            0UL, 0x55UL, 0x11UL, 0x22UL, 1,
                                            "ciao", 0UL, 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        tg_read_u32_le(peer_rpc + 4) != 0UL) {
        return 2;
    }
#if !defined(TG_NO_GUI)
    /* Who read a message: the request's bytes, and its answer read: two
       readers in Telegram's order; one more than asked for is left out; a
       vector of something else, or one that says it holds more than the
       body can, is no answer. */
    {
        tg_mtproto_read_participant readers[2];

        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_messages_get_read_participants(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
                4321UL) != TG_MTPROTO_TL_OK ||
            writer.length != 20UL ||
            tg_read_u32_le(peer_rpc) != 0x31c1c44fUL ||
            tg_read_u32_le(peer_rpc + 8) != 0x77UL ||
            tg_read_u32_le(peer_rpc + 16) != 4321UL ||
            tg_mtproto_build_messages_get_read_participants(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
                0UL) == TG_MTPROTO_TL_OK) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x4a4ff172UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x501UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 1700000300UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x4a4ff172UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x502UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 1700000200UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x4a4ff172UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 0x503UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 1700000100UL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_read_participants(TG_VECTOR_CONSTRUCTOR,
                                               peer_rpc, writer.length,
                                               readers, 2) != 2 ||
            readers[0].id_lo != 0x501UL ||
            readers[0].date != 1700000300UL ||
            readers[1].id_lo != 0x502UL ||
            tg_mtproto_parse_read_participants(0x12345678UL, peer_rpc,
                                               writer.length, readers,
                                               2) != -1 ||
            tg_mtproto_parse_read_participants(TG_VECTOR_CONSTRUCTOR,
                                               peer_rpc, writer.length - 4UL,
                                               readers, 2) != -1) {
            return 2;
        }
        peer_rpc[4] ^= 0x01U; /* the first reader is something else */
        if (tg_mtproto_parse_read_participants(TG_VECTOR_CONSTRUCTOR,
                                               peer_rpc, writer.length,
                                               readers, 2) != -1) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_read_participants(TG_VECTOR_CONSTRUCTOR,
                                               peer_rpc, writer.length,
                                               readers, 2) != 0) {
            return 2;
        }
    }
    /* Whether a person is blocked: the request's bytes, and its answer
       read: blocked, not blocked, something else, a body cut short. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_users_get_full_user(&writer, 0UL, 0x55UL, 0x11UL,
                                             0x22UL) != TG_MTPROTO_TL_OK ||
        writer.length != 24UL ||
        tg_read_u32_le(peer_rpc) != 0xb60f5918UL ||
        tg_read_u32_le(peer_rpc + 4) != 0xf21158c6UL ||
        tg_read_u32_le(peer_rpc + 8) != 0x55UL ||
        tg_read_u32_le(peer_rpc + 16) != 0x22UL ||
        tg_read_u32_le(peer_rpc + 20) != 0x11UL ||
        tg_mtproto_build_users_get_full_user(&writer, 0UL, 0UL, 0x11UL,
                                             0x22UL) == TG_MTPROTO_TL_OK) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, 0xc577b5adUL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0x00000091UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_user_full_blocked(0x3b6d152eUL, peer_rpc,
                                           writer.length) != 1 ||
        tg_mtproto_parse_user_full_blocked(0x3b6d152eUL, peer_rpc, 4UL) !=
            -1 ||
        tg_mtproto_parse_user_full_blocked(0x12345678UL, peer_rpc,
                                           writer.length) != -1) {
        return 2;
    }
    peer_rpc[4] = 0x90U; /* the same flags without the first */
    if (tg_mtproto_parse_user_full_blocked(0x3b6d152eUL, peer_rpc,
                                           writer.length) != 0) {
        return 2;
    }
    peer_rpc[0] ^= 0x01U; /* the full user is something else */
    if (tg_mtproto_parse_user_full_blocked(0x3b6d152eUL, peer_rpc,
                                           writer.length) != -1) {
        return 2;
    }
#endif
    /* The contacts asked for (hash 0) and read: one user entry a contact,
       none from contactsNotModified, and an answer that is something else,
       or a contact of another shape, is refused. */
    {
        static tg_mtproto_peer_cache contacts;

        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_contacts_get_contacts(&writer) !=
                TG_MTPROTO_TL_OK ||
            writer.length != 12UL ||
            tg_read_u32_le(peer_rpc) != 0x5dd69e12UL ||
            tg_read_u32_le(peer_rpc + 4) != 0UL ||
            tg_read_u32_le(peer_rpc + 8) != 0UL) {
            return 2;
        }
        /* four contacts, three of them among the users: the three by
           name, the count of four, and the list said to be cut */
        {
            static const char *const names[3] = {"bruno", "Anna", "Carla"};
            int ok = 1;
            int k;

            tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
            ok = tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) ==
                     TG_MTPROTO_TL_OK &&
                 tg_mtproto_tl_write_u32(&writer, 4UL) == TG_MTPROTO_TL_OK;
            for (k = 0; k < 4 && ok; ++k) {
                ok = tg_mtproto_tl_write_u32(&writer, 0x145ade0bUL) ==
                         TG_MTPROTO_TL_OK &&
                     tg_mtproto_tl_write_u64(&writer, 0UL,
                                             501UL + (unsigned long)k) ==
                         TG_MTPROTO_TL_OK &&
                     tg_mtproto_tl_write_u32(&writer, k & 1 ? 0xbc799737UL
                                                            : 0x997275b5UL) ==
                         TG_MTPROTO_TL_OK;
            }
            ok = ok && tg_mtproto_tl_write_u32(&writer, 0UL) ==
                           TG_MTPROTO_TL_OK && /* saved_count */
                 tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) ==
                     TG_MTPROTO_TL_OK &&
                 tg_mtproto_tl_write_u32(&writer, 3UL) == TG_MTPROTO_TL_OK;
            for (k = 0; k < 3 && ok; ++k) {
                /* Anna has a picture: userProfilePhoto with its thumb */
                ok = tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) ==
                         TG_MTPROTO_TL_OK &&
                     tg_mtproto_tl_write_u32(&writer,
                                             1UL | 2UL | (k == 1 ? 32UL : 0UL)) ==
                         TG_MTPROTO_TL_OK &&
                     tg_mtproto_tl_write_u32(&writer, 0UL) ==
                         TG_MTPROTO_TL_OK &&
                     tg_mtproto_tl_write_u64(&writer, 0UL,
                                             501UL + (unsigned long)k) ==
                         TG_MTPROTO_TL_OK &&
                     tg_mtproto_tl_write_u64(&writer, 0x55UL,
                                             0x66UL + (unsigned long)k) ==
                         TG_MTPROTO_TL_OK &&
                     tg_write_string(&writer, names[k]) == TG_MTPROTO_TL_OK;
                if (ok && k == 1) {
                    ok = tg_mtproto_tl_write_u32(&writer, 0x82d1f706UL) ==
                             TG_MTPROTO_TL_OK &&
                         tg_mtproto_tl_write_u32(&writer, 2UL) ==
                             TG_MTPROTO_TL_OK &&
                         tg_mtproto_tl_write_u64(&writer, 0UL, 0x77UL) ==
                             TG_MTPROTO_TL_OK &&
                         tg_write_string(&writer, "\001((xy") ==
                             TG_MTPROTO_TL_OK &&
                         tg_mtproto_tl_write_u32(&writer, 2UL) ==
                             TG_MTPROTO_TL_OK;
                }
            }
            if (!ok ||
                tg_mtproto_parse_contacts_peer_cache(0xeae87e42UL, peer_rpc,
                                                     writer.length,
                                                     &contacts) !=
                    TG_MTPROTO_TL_OK ||
                contacts.count != 3UL || contacts.user_count != 3UL ||
                contacts.total_dialog_count != 4UL || !contacts.truncated ||
                strcmp(contacts.entries[0].title, "Anna") != 0 ||
                contacts.entries[0].id_lo != 502UL ||
                contacts.entries[0].access_hash_lo != 0x67UL ||
                !contacts.entries[0].has_access_hash ||
                contacts.entries[0].photo_id_lo != 0x77UL ||
                contacts.entries[0].photo_dc_id != 2UL ||
                contacts.entries[0].stripped_len != 5UL ||
                memcmp(contacts.entries[0].stripped, "\001((xy", 5U) != 0 ||
                contacts.entries[1].stripped_len != 0UL ||
                strcmp(contacts.entries[1].title, "bruno") != 0 ||
                strcmp(contacts.entries[2].title, "Carla") != 0 ||
                contacts.entries[2].peer_constructor !=
                    TG_PEER_USER_CONSTRUCTOR) {
                return 2;
            }
            if (tg_mtproto_parse_contacts_peer_cache(0xb74ba9d2UL, peer_rpc,
                                                     0UL, &contacts) !=
                    TG_MTPROTO_TL_OK ||
                contacts.count != 0UL ||
                tg_mtproto_parse_contacts_peer_cache(0x11111111UL, peer_rpc,
                                                     writer.length,
                                                     &contacts) ==
                    TG_MTPROTO_TL_OK) {
                return 2;
            }
            peer_rpc[8] ^= 0x01U; /* the first contact of another shape */
            if (tg_mtproto_parse_contacts_peer_cache(0xeae87e42UL, peer_rpc,
                                                     writer.length,
                                                     &contacts) ==
                TG_MTPROTO_TL_OK) {
                return 2;
            }
        }
        /* names in order, letters folded, a name before its longer kin */
        memset(&contacts, 0, sizeof(contacts));
        strcpy(contacts.entries[0].title, "bruno");
        strcpy(contacts.entries[1].title, "Anna");
        strcpy(contacts.entries[2].title, "Annalisa");
        if (!tg_contacts_before(&contacts.entries[1], &contacts.entries[0]) ||
            tg_contacts_before(&contacts.entries[0], &contacts.entries[1]) ||
            !tg_contacts_before(&contacts.entries[1], &contacts.entries[2]) ||
            tg_contacts_before(&contacts.entries[1], &contacts.entries[1])) {
            return 2;
        }
    }
    /* One's own profile: the two requests' bytes (only the fields given,
       a first name never empty), and the answer read: the bio, and the
       names of the user with userFull's id, not another's. */
    {
        char first[32];
        char last[32];
        char about[64];

        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_users_get_full_user_self(&writer) !=
                TG_MTPROTO_TL_OK ||
            writer.length != 8UL ||
            tg_read_u32_le(peer_rpc) != 0xb60f5918UL ||
            tg_read_u32_le(peer_rpc + 4) != 0xf7c1b13fUL) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_account_update_profile(&writer, 0, 0, "ciao") !=
                TG_MTPROTO_TL_OK ||
            writer.length != 16UL ||
            tg_read_u32_le(peer_rpc) != 0x78515775UL ||
            tg_read_u32_le(peer_rpc + 4) != 4UL || peer_rpc[8] != 4U ||
            memcmp(peer_rpc + 9, "ciao", 4) != 0) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_account_update_profile(&writer, "Ann", "B", 0) !=
                TG_MTPROTO_TL_OK ||
            tg_read_u32_le(peer_rpc + 4) != 3UL || peer_rpc[8] != 3U ||
            memcmp(peer_rpc + 9, "Ann", 3) != 0 || peer_rpc[12] != 1U ||
            peer_rpc[13] != 'B' ||
            tg_mtproto_build_account_update_profile(&writer, 0, 0, 0) ==
                TG_MTPROTO_TL_OK ||
            tg_mtproto_build_account_update_profile(&writer, "", 0, 0) ==
                TG_MTPROTO_TL_OK) {
            return 2;
        }
        /* users.userFull: userFull (flags.1 about), chats 0, users: one
           other user first, then the one of that id */
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, 0xc577b5adUL) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 77UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Amiga dal 1987") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 78UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Other") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 2UL | 4UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u64(&writer, 0UL, 77UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Ada") != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Prova") != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_own_profile(0x3b6d152eUL, peer_rpc,
                                         writer.length, first, sizeof(first),
                                         last, sizeof(last), about,
                                         sizeof(about)) != 1 ||
            strcmp(first, "Ada") != 0 || strcmp(last, "Prova") != 0 ||
            strcmp(about, "Amiga dal 1987") != 0 ||
            tg_mtproto_parse_own_profile(0x11111111UL, peer_rpc,
                                         writer.length, first, sizeof(first),
                                         last, sizeof(last), about,
                                         sizeof(about)) != 0 ||
            first[0] != '\0') {
            return 2;
        }
    }
    /* A person put in the contacts, renamed there or taken out: the two
       requests' bytes (the phone shared only when asked, never without a
       first name), and the person read from a users.userFull answer:
       whether they are a contact, and their names, not another's. */
    {
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_contacts_add_contact(&writer, 0UL, 77UL, 0UL,
                                                  5UL, "Ada", "", 1) !=
                TG_MTPROTO_TL_OK ||
            writer.length != 40UL ||
            tg_read_u32_le(peer_rpc) != 0xe8f463d0UL ||
            tg_read_u32_le(peer_rpc + 4) != 1UL ||
            tg_read_u32_le(peer_rpc + 8) != 0xf21158c6UL ||
            tg_read_u32_le(peer_rpc + 12) != 77UL ||
            tg_read_u32_le(peer_rpc + 20) != 5UL || peer_rpc[28] != 3U ||
            memcmp(peer_rpc + 29, "Ada", 3) != 0 ||
            tg_read_u32_le(peer_rpc + 32) != 0UL ||
            tg_read_u32_le(peer_rpc + 36) != 0UL) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_contacts_add_contact(&writer, 0UL, 77UL, 0UL,
                                                  5UL, "Ada", "B", 0) !=
                TG_MTPROTO_TL_OK ||
            tg_read_u32_le(peer_rpc + 4) != 0UL || peer_rpc[32] != 1U ||
            peer_rpc[33] != 'B' ||
            tg_mtproto_build_contacts_add_contact(&writer, 0UL, 77UL, 0UL,
                                                  5UL, "", "B", 0) ==
                TG_MTPROTO_TL_OK) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_contacts_delete_contacts(&writer, 0UL, 77UL,
                                                      0UL, 5UL) !=
                TG_MTPROTO_TL_OK ||
            writer.length != 32UL ||
            tg_read_u32_le(peer_rpc) != 0x096a0e00UL ||
            tg_read_u32_le(peer_rpc + 4) != 0x1cb5c415UL ||
            tg_read_u32_le(peer_rpc + 8) != 1UL ||
            tg_read_u32_le(peer_rpc + 12) != 0xf21158c6UL ||
            tg_read_u32_le(peer_rpc + 16) != 77UL ||
            tg_read_u32_le(peer_rpc + 24) != 5UL) {
            return 2;
        }
    }
#if !defined(TG_NO_GUI)
    {
        char first[32];
        char last[32];
        int round;

        /* users.userFull of person 77: userFull with no about, chats 0,
           users: another first, then 77 (a contact in round 0) */
        for (round = 0; round < 3; ++round) {
            int got;

            tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
            if (tg_mtproto_tl_write_u32(&writer, 0xc577b5adUL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&writer, 0UL, 77UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2UL | (1UL << 11)) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&writer, 0UL, 78UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Other") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(
                    &writer, 2UL | 4UL | (round == 0 ? 1UL << 11 : 0UL)) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&writer, 0UL,
                                        round == 2 ? 79UL : 77UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Ada") != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Prova") != TG_MTPROTO_TL_OK) {
                return 2;
            }
            got = tg_mtproto_parse_user_full_person(
                0x3b6d152eUL, peer_rpc, writer.length, first, sizeof(first),
                last, sizeof(last));
            if (got != (round == 0 ? 1 : round == 1 ? 0 : -1) ||
                (round < 2 && (strcmp(first, "Ada") != 0 ||
                               strcmp(last, "Prova") != 0))) {
                return 2;
            }
        }
        if (tg_mtproto_parse_user_full_person(0x11111111UL, peer_rpc,
                                              writer.length, first,
                                              sizeof(first), last,
                                              sizeof(last)) != -1) {
            return 2;
        }
    }
#endif
    /* A forgotten password: the two requests' bytes (no new password,
       flags 0), no code no request, and the recovery answer read: its
       email pattern, nothing from another answer. */
    {
        char pattern[40];

        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_auth_request_password_recovery(&writer) !=
                TG_MTPROTO_TL_OK ||
            writer.length != 4UL ||
            tg_read_u32_le(peer_rpc) != 0xd897bc66UL) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_auth_recover_password(&writer, "123456") !=
                TG_MTPROTO_TL_OK ||
            writer.length != 16UL ||
            tg_read_u32_le(peer_rpc) != 0x37096c70UL ||
            tg_read_u32_le(peer_rpc + 4) != 0UL || peer_rpc[8] != 6U ||
            memcmp(peer_rpc + 9, "123456", 6) != 0 ||
            tg_mtproto_build_auth_recover_password(&writer, "") ==
                TG_MTPROTO_TL_OK) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_write_string(&writer, "m***@e******.org") !=
                TG_MTPROTO_TL_OK ||
            !tg_mtproto_parse_password_recovery(0x137948a5UL, peer_rpc,
                                                writer.length, pattern,
                                                sizeof(pattern)) ||
            strcmp(pattern, "m***@e******.org") != 0 ||
            tg_mtproto_parse_password_recovery(0x957b50fbUL, peer_rpc,
                                               writer.length, pattern,
                                               sizeof(pattern)) ||
            pattern[0] != '\0') {
            return 2;
        }
    }
#if !defined(TG_NO_GUI)
    /* A reply that quotes part of the message it answers: quote_text,
       flags.2 of its inputReplyToMessage, right after the message's id;
       never on a message that answers nothing, gone again once cleared,
       and none rather than one cut short. */
    tg_mtproto_send_set_quote("ciao");
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_send_self(&writer, "hi", 7UL, 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        (tg_read_u32_le(peer_rpc + 4) & 1UL) == 0UL ||
        tg_read_u32_le(peer_rpc + 12) != TG_INPUT_REPLY_TO_MESSAGE_CONSTRUCTOR ||
        tg_read_u32_le(peer_rpc + 16) != 4UL ||
        tg_read_u32_le(peer_rpc + 20) != 7UL || peer_rpc[24] != 4U ||
        memcmp(peer_rpc + 25, "ciao", 4) != 0 || peer_rpc[32] != 2U) {
        tg_mtproto_send_set_quote(0);
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_send_self(&writer, "hi", 0UL, 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 24UL) {
        tg_mtproto_send_set_quote(0);
        return 2;
    }
    tg_mtproto_send_set_quote(0);
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_send_self(&writer, "hi", 7UL, 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        tg_read_u32_le(peer_rpc + 16) != 0UL || peer_rpc[24] != 2U) {
        return 2;
    }
    {
        static char longq[TG_MTPROTO_SEND_QUOTE_MAX + 1];

        memset(longq, 'a', sizeof(longq) - 1U);
        longq[sizeof(longq) - 1U] = '\0';
        tg_mtproto_send_set_quote(longq);
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_messages_send_self(&writer, "hi", 7UL, 1UL,
                                                2UL) != TG_MTPROTO_TL_OK ||
            tg_read_u32_le(peer_rpc + 16) != 0UL) {
            tg_mtproto_send_set_quote(0);
            return 2;
        }
        tg_mtproto_send_set_quote(0);
    }
#endif
    /* A message that waits for its time: flags.10 and schedule_date last,
       after random_id; gone again once cleared. The scheduled messages
       asked for (a chat, hash 0), one sent at once, one deleted, and no
       id is no request. */
    tg_mtproto_send_set_schedule(1795000000UL);
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_send_self(&writer, "hi", 0UL, 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 28UL ||
        tg_read_u32_le(peer_rpc) != TG_MESSAGES_SEND_MESSAGE_CONSTRUCTOR ||
        (tg_read_u32_le(peer_rpc + 4) & 1024UL) == 0UL ||
        tg_read_u32_le(peer_rpc + 24) != 1795000000UL) {
        tg_mtproto_send_set_schedule(0UL);
        return 2;
    }
    tg_mtproto_send_set_schedule(0UL);
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_send_self(&writer, "hi", 0UL, 1UL, 2UL) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 24UL ||
        (tg_read_u32_le(peer_rpc + 4) & 1024UL) != 0UL) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_get_scheduled_history(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 24UL ||
        tg_read_u32_le(peer_rpc) != 0xf516760bUL ||
        tg_read_u32_le(peer_rpc + 8) != 0x77UL ||
        tg_read_u32_le(peer_rpc + 16) != 0UL ||
        tg_read_u32_le(peer_rpc + 20) != 0UL) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_scheduled_act(
            &writer, 1, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
            55UL) != TG_MTPROTO_TL_OK ||
        writer.length != 28UL ||
        tg_read_u32_le(peer_rpc) != 0xbd38850aUL ||
        tg_read_u32_le(peer_rpc + 16) != TG_VECTOR_CONSTRUCTOR ||
        tg_read_u32_le(peer_rpc + 20) != 1UL ||
        tg_read_u32_le(peer_rpc + 24) != 55UL) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_scheduled_act(
            &writer, 0, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
            55UL) != TG_MTPROTO_TL_OK ||
        tg_read_u32_le(peer_rpc) != 0x59ae2b16UL ||
        tg_mtproto_build_messages_scheduled_act(
            &writer, 0, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
            0UL) == TG_MTPROTO_TL_OK) {
        return 2;
    }
    /* A message translated: the request's bytes (the chat, one id, the
       language), and the answer read: the first text; nothing asked for
       without a language or a message; an answer that is something else
       or holds no text is none. */
    {
        char translated[32];

        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_messages_translate_message(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
                4321UL, "it") != TG_MTPROTO_TL_OK ||
            writer.length != 36UL ||
            tg_read_u32_le(peer_rpc) != 0x63183030UL ||
            tg_read_u32_le(peer_rpc + 4) != 1UL ||
            tg_read_u32_le(peer_rpc + 12) != 0x77UL ||
            tg_read_u32_le(peer_rpc + 20) != TG_VECTOR_CONSTRUCTOR ||
            tg_read_u32_le(peer_rpc + 24) != 1UL ||
            tg_read_u32_le(peer_rpc + 28) != 4321UL ||
            peer_rpc[32] != 2U || peer_rpc[33] != 'i' ||
            peer_rpc[34] != 't' ||
            tg_mtproto_build_messages_translate_message(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
                4321UL, "") == TG_MTPROTO_TL_OK ||
            tg_mtproto_build_messages_translate_message(
                &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
                0UL, "it") == TG_MTPROTO_TL_OK) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0x751f3146UL) !=
                TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "buongiorno a tutti") !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_translate_result(0x33db32f8UL, peer_rpc,
                                              writer.length, translated,
                                              sizeof(translated)) != 1 ||
            strcmp(translated, "buongiorno a tutti") != 0 ||
            tg_mtproto_parse_translate_result(0x12345678UL, peer_rpc,
                                              writer.length, translated,
                                              sizeof(translated)) != 0 ||
            translated[0] != '\0') {
            return 2;
        }
        peer_rpc[4] = 0U; /* a vector of nothing */
        if (tg_mtproto_parse_translate_result(0x33db32f8UL, peer_rpc,
                                              writer.length, translated,
                                              sizeof(translated)) != 0) {
            return 2;
        }
    }
    /* Where the account is logged in: the two requests, and the answer
       read: this device and another, their words put together; one more
       than asked for is counted and left out; something else, or an
       answer cut short, is none. */
    {
        tg_mtproto_device devices[2];

        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_account_get_authorizations(&writer) !=
                TG_MTPROTO_TL_OK ||
            writer.length != 4UL ||
            tg_read_u32_le(peer_rpc) != 0xe320c158UL ||
            tg_mtproto_build_auth_reset_authorizations(&writer) !=
                TG_MTPROTO_TL_OK ||
            writer.length != 8UL ||
            tg_read_u32_le(peer_rpc + 4) != 0x9fab0d1aUL) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, 180UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK) {
            return 2;
        }
        {
            static const struct {
                unsigned long flags;
                const char *device;
                const char *platform;
                const char *version;
                const char *name;
                const char *release;
                unsigned long active;
                const char *country;
            } rows[3] = {
                { 1UL, "A1200", "AmigaOS", "3.2", "Amigram", "0.7",
                  1700000300UL, "Italy" },
                { 2UL, "Pixel\n8", "Android", "14", "Telegram Android",
                  "11.2", 1700000200UL, "Italy" },
                { 0UL, "PC", "", "", "", "", 1700000100UL, "" }
            };
            int k;

            for (k = 0; k < 3; ++k) {
                if (tg_mtproto_tl_write_u32(&writer, 0xad01d61dUL) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&writer, rows[k].flags) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u64(&writer, 0UL,
                                            0x900UL + (unsigned long)k) !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, rows[k].device) !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, rows[k].platform) !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, rows[k].version) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&writer, 12345UL) !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, rows[k].name) !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, rows[k].release) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&writer, 1690000000UL) !=
                        TG_MTPROTO_TL_OK ||
                    tg_mtproto_tl_write_u32(&writer, rows[k].active) !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, "203.0.113.7") !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, rows[k].country) !=
                        TG_MTPROTO_TL_OK ||
                    tg_write_string(&writer, "Lazio") != TG_MTPROTO_TL_OK) {
                    return 2;
                }
            }
        }
        if (tg_mtproto_parse_authorizations(0x4bff8ea0UL, peer_rpc,
                                            writer.length, devices, 2) !=
                3 ||
            devices[0].current != 1 || devices[0].hash_lo != 0x900UL ||
            strcmp(devices[0].app, "Amigram 0.7") != 0 ||
            strcmp(devices[0].device, "A1200") != 0 ||
            strcmp(devices[0].system, "AmigaOS 3.2") != 0 ||
            strcmp(devices[0].country, "Italy") != 0 ||
            devices[0].date_active != 1700000300UL ||
            devices[1].current != 0 ||
            strcmp(devices[1].app, "Telegram Android 11.2") != 0 ||
            strcmp(devices[1].device, "Pixel 8") != 0 ||
            strcmp(devices[1].system, "Android 14") != 0 ||
            tg_mtproto_parse_authorizations(0x12345678UL, peer_rpc,
                                            writer.length, devices, 2) !=
                -1 ||
            tg_mtproto_parse_authorizations(0x4bff8ea0UL, peer_rpc,
                                            writer.length - 8UL, devices,
                                            2) != -1) {
            return 2;
        }
    }
    /* The discussion of a post: the request's bytes; no post, no
       request. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_get_discussion_message(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
            4321UL) != TG_MTPROTO_TL_OK ||
        writer.length != 20UL ||
        tg_read_u32_le(peer_rpc) != 0x446972fdUL ||
        tg_read_u32_le(peer_rpc + 8) != 0x77UL ||
        tg_read_u32_le(peer_rpc + 16) != 4321UL ||
        tg_mtproto_build_messages_get_discussion_message(
            &writer, TG_PEER_CHAT_CONSTRUCTOR, 0UL, 0x77UL, 0UL, 0UL, 0,
            0UL) == TG_MTPROTO_TL_OK) {
        return 2;
    }
    /* Blocking and unblocking a person: the two requests, flags 0 and the
       person; nothing but a person is blocked from here. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_contacts_block(&writer, 1, TG_PEER_USER_CONSTRUCTOR,
                                        0UL, 0x55UL, 0x11UL, 0x22UL, 1) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 28UL ||
        tg_read_u32_le(peer_rpc) != 0x2e2e8734UL ||
        tg_read_u32_le(peer_rpc + 4) != 0UL ||
        tg_read_u32_le(peer_rpc + 12) != 0x55UL) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_contacts_block(&writer, 0, TG_PEER_USER_CONSTRUCTOR,
                                        0UL, 0x55UL, 0x11UL, 0x22UL, 1) !=
            TG_MTPROTO_TL_OK ||
        writer.length != 28UL ||
        tg_read_u32_le(peer_rpc) != 0xb550d328UL ||
        tg_mtproto_build_contacts_block(&writer, 1, TG_PEER_CHAT_CONSTRUCTOR,
                                        0UL, 0x77UL, 0UL, 0UL, 0) ==
            TG_MTPROTO_TL_OK) {
        return 2;
    }
#if !defined(TG_NO_GUI)
    /* messages.setTyping: to a user with no topic (flags 0), and to a
       forum's topic (flags 1, the topic before the action). */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_set_typing(&writer, TG_PEER_USER_CONSTRUCTOR,
                                             0UL, 0x55UL, 0x11UL, 0x22UL, 1,
                                             0UL) != TG_MTPROTO_TL_OK ||
        writer.length != 32UL ||
        tg_read_u32_le(peer_rpc) != 0x58943ee2UL ||
        tg_read_u32_le(peer_rpc + 4) != 0UL ||
        tg_read_u32_le(peer_rpc + 12) != 0x55UL ||
        tg_read_u32_le(peer_rpc + 28) != 0x16bf744eUL) {
        return 2;
    }
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_build_messages_set_typing(
            &writer, TG_PEER_CHANNEL_CONSTRUCTOR, 0UL, 0x66UL, 0x11UL, 0x22UL,
            1, 40UL) != TG_MTPROTO_TL_OK ||
        writer.length != 36UL ||
        tg_read_u32_le(peer_rpc + 4) != 1UL ||
        tg_read_u32_le(peer_rpc + 28) != 40UL ||
        tg_read_u32_le(peer_rpc + 32) != 0x16bf744eUL) {
        return 2;
    }
#endif
    /* A user read field by field, to its end: the flags word of "seen
       recently" and a bot's bot_info_version are stepped over, so the
       language code after them is read from its own place and nothing is
       left over. */
    {
        tg_mtproto_tl_reader user_reader;
        int form;

        for (form = 0; form < 2; ++form) {
            tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
            if (tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(
                    &writer, 2UL | (1UL << 22) |
                                 (form ? (1UL << 14) : 64UL)) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&writer, 0UL, 0x601UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Anna") != TG_MTPROTO_TL_OK ||
                /* seen recently, with its flags; or the bot's version */
                (form == 0 &&
                 (tg_mtproto_tl_write_u32(&writer, 0x7b197dc8UL) !=
                      TG_MTPROTO_TL_OK ||
                  tg_mtproto_tl_write_u32(&writer, 0UL) !=
                      TG_MTPROTO_TL_OK)) ||
                (form == 1 && /* 3: read as a string, it would end early */
                 tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK) ||
                tg_write_string(&writer, "it") != TG_MTPROTO_TL_OK) {
                return 2;
            }
            tg_mtproto_tl_reader_init(&user_reader, peer_rpc, writer.length);
            if (tg_read_user_summary_from_reader(&user_reader, &user) !=
                    TG_MTPROTO_TL_OK ||
                user_reader.offset != writer.length ||
                user.id_lo != 0x601UL ||
                strcmp(user.first_name, "Anna") != 0 ||
                user.is_bot != form ||
                user.status_kind != (form ? TG_MTPROTO_USER_STATUS_UNKNOWN
                                          : TG_MTPROTO_USER_STATUS_RECENTLY)) {
                return 2;
            }
        }
    }
    /* What a message says of itself besides its text. The first one above
       was forwarded in by a header that names nobody. */
    if (text_list.messages[0].is_forward != 1U ||
        text_list.messages[0].fwd_constructor != 0UL ||
        text_list.messages[0].fwd_name[0] != '\0' ||
        text_list.messages[0].edited || text_list.messages[0].has_views ||
        text_list.messages[1].is_forward) {
        return 2;
    }
    /* Forwarded from a user, edited and seen 1234 times; forwarded from
       someone who gives a name alone, with an edit that is not to be shown
       (edit_hide); a plain message. Layer 214: fwd_from:flags.2,
       views:flags.10 forwards:flags.10, edit_date:flags.15,
       edit_hide:flags.21. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                4UL | (1UL << 10) | (1UL << 15)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2000UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                TG_MESSAGE_FWD_HEADER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x55UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1111UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3000UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "one") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1234UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 5UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3333UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                4UL | (1UL << 15) | (1UL << 21)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2001UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer,
                                TG_MESSAGE_FWD_HEADER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL << 5) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Hidden Name") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1112UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3001UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "two") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3334UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2002UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3002UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "three") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &text_list) != TG_MTPROTO_TL_OK ||
        text_list.count != 3UL ||
        strcmp(text_list.messages[0].text, "one") != 0 ||
        text_list.messages[0].is_forward != 1U ||
        text_list.messages[0].fwd_constructor != TG_PEER_USER_CONSTRUCTOR ||
        text_list.messages[0].fwd_id_hi != 0UL ||
        text_list.messages[0].fwd_id_lo != 0x55UL ||
        text_list.messages[0].fwd_name[0] != '\0' ||
        text_list.messages[0].edited != 1U ||
        text_list.messages[0].has_views != 1U ||
        text_list.messages[0].views != 1234UL ||
        strcmp(text_list.messages[1].text, "two") != 0 ||
        text_list.messages[1].is_forward != 1U ||
        text_list.messages[1].fwd_constructor != 0UL ||
        strcmp(text_list.messages[1].fwd_name, "Hidden Name") != 0 ||
        text_list.messages[1].edited != 0U ||
        text_list.messages[1].has_views != 0U ||
        strcmp(text_list.messages[2].text, "three") != 0 ||
        text_list.messages[2].is_forward != 0U ||
        text_list.messages[2].edited != 0U ||
        text_list.messages[2].has_views != 0U) {
        return 2;
    }

    /* A channel's post of text alone that takes comments: views, forwards,
       then messageReplies with its comments flag, seven of them, and the
       discussion group's id; the same record without the flag is a thread
       of a group, not comments. */
    tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
    if (tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, (1UL << 10) | (1UL << 23)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2201UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3001UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "a post") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 900UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_REPLIES_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 7UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 55UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x777UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, (1UL << 10) | (1UL << 23)) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 2200UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 3000UL) != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "a thread") != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 10UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_REPLIES_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 4UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 56UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_message_text_list(TG_MESSAGES_MESSAGES_CONSTRUCTOR,
                                           peer_rpc, writer.length,
                                           &text_list) != TG_MTPROTO_TL_OK ||
        text_list.count != 2UL ||
        text_list.messages[0].has_views != 1U ||
        text_list.messages[0].views != 900UL ||
        text_list.messages[0].has_comments != 1U ||
        text_list.messages[0].comments != 7UL ||
        text_list.messages[1].has_views != 1U ||
        text_list.messages[1].has_comments != 0U ||
        text_list.messages[1].comments != 0UL) {
        return 2;
    }

    /* A bot's keyboard, reply_markup:flags.6 right behind the text: two
       rows of buttons under a message, with a callback's data and a link;
       the bot's own keyboard, with its placeholder, before the views of a
       post; a button of no known kind, which leaves the text alone. The
       keyboard asked for is the one kept. */
    {
        static const unsigned char key_data[3] = { 0x01U, 0x02U, 0x03U };
        const tg_mtproto_keyboard *kb;
        char answer[64];
        char link[64];
        int alert = 0;
        int pass;

        for (pass = 0; pass < 2; ++pass) {
            tg_mtproto_keyboard_want(pass == 0 ? 2101UL : 2102UL);
            tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
            if (
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 3UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 64UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2102UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 3002UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "pick") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x48a30254UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x77608b83UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x35bbdb6bUL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Yes") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_bytes(&writer, key_data, 3UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x35bbdb6bUL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "No") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_bytes(&writer, key_data, 0UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x77608b83UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x258aff05UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Site") != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "https://example.org/x") !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 64UL | (1UL << 10)) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2101UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 3001UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "post") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x85dd99d1UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 8UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x77608b83UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0xa2fa4880UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Hello") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x75d2698eUL) !=
                    TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "Code") != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "ABC-123") != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "type here") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 77UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_MESSAGE_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 64UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 2100UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_PEER_USER_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u64(&writer, 0UL, 0x12345678UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 3000UL) != TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "odd") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x48a30254UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x77608b83UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0x12345678UL) !=
                    TG_MTPROTO_TL_OK ||
                tg_write_string(&writer, "What") != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, TG_VECTOR_CONSTRUCTOR) !=
                    TG_MTPROTO_TL_OK ||
                tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
                tg_mtproto_parse_message_text_list(
                    TG_MESSAGES_MESSAGES_CONSTRUCTOR, peer_rpc, writer.length,
                    &text_list) != TG_MTPROTO_TL_OK ||
                text_list.count != 3UL ||
                strcmp(text_list.messages[0].text,
                       "pick\n[Yes] [No]\n[Site]") != 0 ||
                text_list.messages[0].button_count != 3U ||
                strcmp(text_list.messages[1].text,
                       "post\n[Hello] [Code]") != 0 ||
                text_list.messages[1].button_count != 2U ||
#if !defined(TG_NO_GUI)
                text_list.messages[1].has_views != 1U ||
                text_list.messages[1].views != 77UL ||
#endif
                strcmp(text_list.messages[2].text, "odd") != 0 ||
                text_list.messages[2].button_count != 0U) {
                return 2;
            }
            tg_mtproto_keyboard_want(0UL); /* held, nothing more asked */
            kb = tg_mtproto_keyboard_kept();
            if (pass == 0 &&
                (kb->message_id != 2101UL || kb->count != 2 ||
                 kb->keys[0].kind != TG_MTPROTO_KEY_TEXT ||
                 strcmp(kb->keys[0].label, "Hello") != 0 ||
                 kb->keys[1].kind != TG_MTPROTO_KEY_COPY ||
                 kb->keys[1].row != 0U ||
                 strcmp((const char *)kb->keys[1].data, "ABC-123") != 0)) {
                return 2;
            }
            if (pass == 1 &&
                (kb->message_id != 2102UL || kb->count != 3 ||
                 kb->keys[0].kind != TG_MTPROTO_KEY_CALLBACK ||
                 kb->keys[0].needs_password != 0U ||
                 kb->keys[0].data_length != 3UL ||
                 memcmp(kb->keys[0].data, key_data, 3U) != 0 ||
                 kb->keys[1].kind != TG_MTPROTO_KEY_CALLBACK ||
                 kb->keys[1].needs_password != 1U ||
                 kb->keys[1].data_length != 0UL ||
                 kb->keys[1].row != 0U ||
                 kb->keys[2].kind != TG_MTPROTO_KEY_URL ||
                 kb->keys[2].row != 1U || kb->keys[2].cut != 0U ||
                 strcmp((const char *)kb->keys[2].data,
                        "https://example.org/x") != 0)) {
                return 2;
            }
        }
        /* the button pressed: the request's bytes, and the bot's answer
           read: an alert with a text, a link alone, something else */
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_build_messages_get_bot_callback_answer(
                &writer, TG_PEER_USER_CONSTRUCTOR, 0UL, 0x55UL, 0x11UL,
                0x22UL, 1, 2102UL, key_data, 3UL) != TG_MTPROTO_TL_OK ||
            writer.length != 36UL ||
            tg_read_u32_le(peer_rpc) != 0x9342ca07UL ||
            tg_read_u32_le(peer_rpc + 4) != 1UL ||
            tg_read_u32_le(peer_rpc + 12) != 0x55UL ||
            tg_read_u32_le(peer_rpc + 28) != 2102UL ||
            peer_rpc[32] != 3U || peer_rpc[33] != 0x01U ||
            peer_rpc[35] != 0x03U ||
            tg_mtproto_build_messages_get_bot_callback_answer(
                &writer, TG_PEER_USER_CONSTRUCTOR, 0UL, 0x55UL, 0x11UL,
                0x22UL, 1, 0UL, key_data, 3UL) == TG_MTPROTO_TL_OK) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, 1UL | 2UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "Done") != TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_bot_callback_answer(0x36585ea4UL, peer_rpc,
                                                 writer.length, &alert,
                                                 answer, sizeof(answer),
                                                 link, sizeof(link)) != 1 ||
            alert != 1 || strcmp(answer, "Done") != 0 || link[0] != '\0' ||
            tg_mtproto_parse_bot_callback_answer(0x12345678UL, peer_rpc,
                                                 writer.length, &alert,
                                                 answer, sizeof(answer),
                                                 link, sizeof(link)) != 0 ||
            tg_mtproto_parse_bot_callback_answer(0x36585ea4UL, peer_rpc,
                                                 writer.length - 4UL, &alert,
                                                 answer, sizeof(answer),
                                                 link, sizeof(link)) != 0) {
            return 2;
        }
        tg_mtproto_tl_writer_init(&writer, peer_rpc, sizeof(peer_rpc));
        if (tg_mtproto_tl_write_u32(&writer, 4UL | 8UL) != TG_MTPROTO_TL_OK ||
            tg_write_string(&writer, "https://example.org/go") !=
                TG_MTPROTO_TL_OK ||
            tg_mtproto_tl_write_u32(&writer, 30UL) != TG_MTPROTO_TL_OK ||
            tg_mtproto_parse_bot_callback_answer(0x36585ea4UL, peer_rpc,
                                                 writer.length, &alert,
                                                 answer, sizeof(answer),
                                                 link, sizeof(link)) != 1 ||
            alert != 0 || answer[0] != '\0' ||
            strcmp(link, "https://example.org/go") != 0) {
            return 2;
        }
        tg_mtproto_keyboard_want(1UL); /* nothing kept past the test */
        tg_mtproto_keyboard_want(0UL);
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 44UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 222UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_updates_summary(
            TG_UPDATE_SHORT_SENT_MESSAGE_CONSTRUCTOR, rpc, writer.length,
            &updates) != TG_MTPROTO_TL_OK ||
        !updates.has_sent_message || updates.id != 44UL ||
        updates.date != 222UL) {
        return 2;
    }

    tg_mtproto_tl_writer_init(&writer, rpc, sizeof(rpc));
    if (tg_mtproto_tl_write_u32(&writer, 1UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, TG_USER_CONSTRUCTOR) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, (1UL << 10) | 2UL | 8UL) !=
            TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u32(&writer, 0UL) != TG_MTPROTO_TL_OK ||
        tg_mtproto_tl_write_u64(&writer, 0UL, 12345UL) !=
            TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "Test") != TG_MTPROTO_TL_OK ||
        tg_write_string(&writer, "tester") != TG_MTPROTO_TL_OK ||
        tg_mtproto_parse_user_vector_first(TG_VECTOR_CONSTRUCTOR, rpc,
                                           writer.length, &user) !=
            TG_MTPROTO_TL_OK ||
        !user.is_self || user.is_bot || user.id_lo != 12345UL ||
        strcmp(user.first_name, "Test") != 0 ||
        strcmp(user.username, "tester") != 0) {
        return 2;
    }
    /* The main list's chats keep their thumbs while twice the store comes
       and goes (the address book read, the Archive); one not kept goes. */
    {
        static const unsigned char thumb[4] = { 1U, 2U, 3U, 4U };
        const unsigned char *got = 0;
        unsigned long got_len = 0UL;
        unsigned long i;
        int kept;
        int gone;

        tg_mtproto_avatar_keep_clear();
        tg_avatar_store_put(0UL, 0x70000001UL, thumb, 4UL, 0UL, 0UL, 0UL);
        tg_avatar_store_put(0UL, 0x70000002UL, thumb, 4UL, 0UL, 0UL, 0UL);
        tg_mtproto_avatar_keep(0UL, 0x70000001UL);
        for (i = 0UL; i < 2UL * TG_AVATAR_STORE_MAX; ++i) {
            tg_avatar_store_put(0UL, 0x71000000UL + i, thumb, 4UL, 0UL, 0UL,
                                0UL);
        }
        kept = tg_mtproto_avatar_thumb_lookup(0UL, 0x70000001UL, &got,
                                              &got_len) &&
               got_len == 4UL;
        gone = !tg_mtproto_avatar_thumb_lookup(0UL, 0x70000002UL, &got,
                                               &got_len);
        tg_mtproto_avatar_keep_clear();
        if (!kept || !gone) {
            return 2;
        }
    }

    return 0;
}
#endif /* !TG_NO_SELFTEST */

tg_mtproto_tl_status tg_mtproto_read_update_message_text(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_message_text *out,
    tg_mtproto_dialog_peer *out_dest)
{
    if (reader == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    return tg_read_common_message_text(reader, out, out_dest, 0);
}

tg_mtproto_tl_status tg_mtproto_read_update_message_page(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_message_text *out,
    tg_mtproto_dialog_peer *out_dest,
    tg_mtproto_web_page *page_out)
{
    if (reader == 0 || out == 0) {
        return TG_MTPROTO_TL_INVALID_ARGUMENT;
    }
    if (page_out != 0) {
        memset(page_out, 0, sizeof(*page_out));
    }
    return tg_read_common_message_text(reader, out, out_dest, page_out);
}

/* The date of message `message_id` of the chat `peer` inside a reply body,
   0 when it is not there. A page of dialogs carries the top message of each
   one; its date is what the next page is asked from. The body is scanned
   for message constructors, as the resync does, and the leading fields of a
   message are good even when its tail (a media) is not read. */
unsigned long tg_mtproto_find_message_date(const unsigned char *body,
                                           unsigned long body_length,
                                           unsigned long peer_constructor,
                                           unsigned long peer_id_hi,
                                           unsigned long peer_id_lo,
                                           unsigned long message_id)
{
    static tg_mtproto_message_text probe;
    tg_mtproto_dialog_peer dest;
    tg_mtproto_tl_reader reader;
    unsigned long pos;

    if (body == 0 || message_id == 0UL) {
        return 0UL;
    }
    for (pos = 0UL; pos + 16UL <= body_length; pos += 4UL) {
        unsigned long constructor = tg_read_u32_le(body + pos);

        if (constructor != TG_MESSAGE_CONSTRUCTOR &&
            constructor != TG_MESSAGE_SERVICE_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body, body_length);
        reader.offset = pos;
        memset(&probe, 0, sizeof(probe));
        memset(&dest, 0, sizeof(dest));
        (void)tg_read_common_message_text(&reader, &probe, &dest, 0);
        if (probe.id == message_id && probe.date != 0UL &&
            dest.peer_constructor == peer_constructor &&
            dest.id_hi == peer_id_hi && dest.id_lo == peer_id_lo) {
            return probe.date;
        }
    }
    return 0UL;
}

#if !defined(TG_NO_GUI) /* the chat list's lines: the window's alone */
/* The same scan, giving the message itself: its text (or the label of what
   it carries), who wrote it, its date. 1 = found and `out` holds it; 0 =
   not in the body, `out` zeroed. */
int tg_mtproto_find_message_text(const unsigned char *body,
                                 unsigned long body_length,
                                 unsigned long peer_constructor,
                                 unsigned long peer_id_hi,
                                 unsigned long peer_id_lo,
                                 unsigned long message_id,
                                 tg_mtproto_message_text *out)
{
    tg_mtproto_dialog_peer dest;
    tg_mtproto_tl_reader reader;
    unsigned long pos;

    if (out == 0) {
        return 0;
    }
    if (body != 0 && message_id != 0UL) {
        for (pos = 0UL; pos + 16UL <= body_length; pos += 4UL) {
            unsigned long constructor = tg_read_u32_le(body + pos);

            if (constructor != TG_MESSAGE_CONSTRUCTOR &&
                constructor != TG_MESSAGE_SERVICE_CONSTRUCTOR) {
                continue;
            }
            tg_mtproto_tl_reader_init(&reader, body, body_length);
            reader.offset = pos;
            memset(out, 0, sizeof(*out));
            memset(&dest, 0, sizeof(dest));
            (void)tg_read_common_message_text(&reader, out, &dest, 0);
            if (out->id == message_id && out->date != 0UL &&
                dest.peer_constructor == peer_constructor &&
                dest.id_hi == peer_id_hi && dest.id_lo == peer_id_lo) {
                return 1;
            }
        }
    }
    memset(out, 0, sizeof(*out));
    return 0;
}

#endif /* !TG_NO_GUI */

/* The messages of a reply body one after the other, wherever they stand
   (a page of dialogs carries the top message of each chat; the text
   client's /later reads its scheduled messages with it): looks from
   *pos on, 1 = `out` holds the next one and `dest` its chat, *pos moved
   past its start; 0 = no more. */
int tg_mtproto_next_message_text(const unsigned char *body,
                                 unsigned long body_length,
                                 unsigned long *pos,
                                 tg_mtproto_message_text *out,
                                 tg_mtproto_dialog_peer *dest)
{
    tg_mtproto_tl_reader reader;
    unsigned long at;

    if (body == 0 || pos == 0 || out == 0 || dest == 0) {
        return 0;
    }
    for (at = (*pos + 3UL) & ~3UL; at + 16UL <= body_length; at += 4UL) {
        unsigned long constructor = tg_read_u32_le(body + at);

        if (constructor != TG_MESSAGE_CONSTRUCTOR &&
            constructor != TG_MESSAGE_SERVICE_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body, body_length);
        reader.offset = at;
        memset(dest, 0, sizeof(*dest));
        (void)tg_read_common_message_text(&reader, out, dest, 0);
        if (out->id != 0UL && out->date != 0UL &&
            dest->peer_constructor != 0UL) {
            *pos = at + 4UL;
            return 1;
        }
    }
    *pos = body_length;
    return 0;
}

/* Reads the messages of an answer for the sake of the keyboard asked for
   (tg_mtproto_keyboard_want): 1 when it is kept now. */
int tg_mtproto_keyboard_scan(const unsigned char *body,
                             unsigned long body_length)
{
    tg_mtproto_message_text probe; /* as the resync's: read and let go */
    tg_mtproto_tl_reader reader;
    unsigned long pos;

    if (body == 0 || tg_keyboard_wanted == 0UL) {
        return 0;
    }
    for (pos = 0UL; pos + 16UL <= body_length; pos += 4UL) {
        if (tg_read_u32_le(body + pos) != TG_MESSAGE_CONSTRUCTOR) {
            continue;
        }
        tg_mtproto_tl_reader_init(&reader, body, body_length);
        reader.offset = pos;
        (void)tg_read_common_message_text(&reader, &probe, 0, 0);
        if (tg_keyboard_kept.message_id == tg_keyboard_wanted) {
            return 1;
        }
    }
    return 0;
}

int tg_mtproto_resync_message_text(tg_mtproto_tl_reader *reader,
                                   unsigned long fallback_offset)
{
    if (reader == 0) {
        return 0;
    }
    return tg_message_text_resync(reader, fallback_offset, 0UL);
}
