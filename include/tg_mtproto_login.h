/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef TG_MTPROTO_LOGIN_H
#define TG_MTPROTO_LOGIN_H

#include <stdio.h>

#include "tg_mtproto_crypto.h"
#include "tg_mtproto_tl.h"
#include "tg_reaction.h"

#define TG_MTPROTO_PASSWORD_BYTES_MAX 256U

/* Sentinel peer "constructor" for Saved Messages: tg_write_input_peer emits a
   bare inputPeerSelf#7da07ec9 for it, so every RPC path (history, send,
   media, file transfer) reaches the self chat with zero special-casing. */
#define TG_MTPROTO_PEER_SELF_CONSTRUCTOR 0x7da07ec9UL

typedef struct tg_mtproto_rpc_result {
    unsigned long request_msg_id_hi;
    unsigned long request_msg_id_lo;
    unsigned long result_constructor;
    const unsigned char *result_body;
    unsigned long result_body_length;
} tg_mtproto_rpc_result;

typedef struct tg_mtproto_bad_msg_notification {
    unsigned long constructor;
    unsigned long bad_msg_id_hi;
    unsigned long bad_msg_id_lo;
    unsigned long bad_msg_seqno;
    unsigned long error_code;
    unsigned long new_server_salt_hi;
    unsigned long new_server_salt_lo;
    int has_new_server_salt;
} tg_mtproto_bad_msg_notification;

typedef struct tg_mtproto_sent_code {
    unsigned long constructor;
    unsigned long type_constructor;
    unsigned long type_length;
    unsigned long timeout;
    int has_timeout;
    int has_type_length;
    unsigned long next_type; /* auth.CodeType of the next route, 0 if none */
    int has_next_type;
    char phone_code_hash[128];
} tg_mtproto_sent_code;

typedef struct tg_mtproto_config_summary {
    unsigned long date;
    unsigned long expires;
    unsigned long test_mode_constructor;
    unsigned long this_dc;
} tg_mtproto_config_summary;

typedef struct tg_mtproto_password_summary {
    unsigned long flags;
    unsigned long current_algo_constructor;
    unsigned long current_g;
    unsigned long current_salt1_length;
    unsigned long current_salt2_length;
    unsigned long current_p_length;
    unsigned long srp_b_length;
    unsigned long srp_id_hi;
    unsigned long srp_id_lo;
    int has_recovery;
    int has_secure_values;
    int has_password;
    int has_current_algo;
    unsigned char current_salt1[TG_MTPROTO_PASSWORD_BYTES_MAX];
    unsigned char current_salt2[TG_MTPROTO_PASSWORD_BYTES_MAX];
    unsigned char current_p[TG_MTPROTO_PASSWORD_BYTES_MAX];
    unsigned char srp_b[TG_MTPROTO_PASSWORD_BYTES_MAX];
} tg_mtproto_password_summary;

/* Inline profile-photo thumb (userProfilePhoto/chatPhoto stripped_thumb): a
   tiny JPEG skeleton (~30-40 bytes typical) that expands to a real baseline
   JPEG offline -- the avatar v1 source. Thumbs that do not fit whole are
   dropped (a truncated JPEG payload is useless), so the cap only trades
   coverage of rare outliers for RAM. */
#define TG_MTPROTO_STRIPPED_MAX 128U

/* Looks up the captured stripped thumb for a peer id (the avatar store filled
   by the users/chats scanners). Returns 1 and points into the store (valid
   until the slot is evicted -- copy or decode immediately), 0 = none. */
/* --- F9 file sharing: document TL (layer 214, verified at-layer on TDLib
   a8db5023 + core.telegram.org, and on 236, where sendMedia is #0330e77f;
   it was #ac55d9c1 at 214) ------------------------------------------------ */
#define TG_MTPROTO_FILE_REF_MAX 256U /* forwarded/saved files (e.g. a PDF in
        Saved Messages) carry references well past 64 bytes; dropping them left
        the file undownloadable */
#define TG_MTPROTO_DOC_NAME_MAX 128U
#define TG_MTPROTO_DOC_MIME_MAX 64U

/* The kind is derived once, after the whole attribute vector is read: a GIF
   carries video and animated together, a voice note carries audio with the
   voice flag set, and a sticker carries an imageSize as well. Deciding as the
   attributes arrive would let the last one win and misread all three. */
#define TG_MTPROTO_DOC_KIND_FILE    0U
#define TG_MTPROTO_DOC_KIND_STICKER 1U
#define TG_MTPROTO_DOC_KIND_GIF     2U
#define TG_MTPROTO_DOC_KIND_VIDEO   3U
#define TG_MTPROTO_DOC_KIND_VOICE   4U
#define TG_MTPROTO_DOC_KIND_AUDIO   5U
#define TG_MTPROTO_DOC_ATTR_STICKER  1UL
#define TG_MTPROTO_DOC_ATTR_ANIMATED 2UL
#define TG_MTPROTO_DOC_ATTR_VIDEO    4UL
#define TG_MTPROTO_DOC_ATTR_AUDIO    8UL
#define TG_MTPROTO_DOC_ATTR_VOICE    16UL
#define TG_MTPROTO_DOC_ATTR_IMAGE    32UL
/* A video Telegram marks supports_streaming: its index comes first, so a
   player can start on the first bytes (Play while it downloads). */
#define TG_MTPROTO_DOC_ATTR_STREAMING 64UL
/* Room for the emoji a sticker stands for. One codepoint is at most 4 bytes;
   a joined sequence (family, flag, skin tone) runs longer and gets trimmed
   back to a whole codepoint rather than kept as a broken one. */
#define TG_MTPROTO_DOC_ALT_MAX 20U
/* Room for who plays a song and what it is called, "Artist - Title". The
   68000 build shows the name of the file. */
#if defined(TG_LOWMEM)
#define TG_MTPROTO_DOC_SONG_MAX 1U
#else
#define TG_MTPROTO_DOC_SONG_MAX 96U
#endif

/* A video file's length in seconds, picture size and whether its index
   comes first (MP4/QuickTime boxes); the file is put back at its start.
   1 = all found. */
int tg_mtproto_mp4_probe(FILE *f, unsigned long *duration,
                         unsigned long *width, unsigned long *height,
                         int *streaming);
/* The next document sent with a video/ mime type goes as that video;
   clear after the send. */
void tg_mtproto_upload_video_set(unsigned long duration, unsigned long width,
                                 unsigned long height, int streaming);
void tg_mtproto_upload_video_clear(void);
#if defined(TG_GUI_DEVICES_APART)
/* ...and its small picture, a JPEG gone up as one part under this id. */
void tg_mtproto_upload_thumb_set(unsigned long id_hi, unsigned long id_lo);
#endif
/* 1.0: a sound file's length in seconds and its mime type (MP3 under a
   .mp3 name, FLAC, Ogg Vorbis, Ogg Opus); the file is put back at its
   start. 1 = it is one. The next document sent with an audio/ mime type
   goes as music while tg_mtproto_upload_audio_set holds. */
int tg_mtproto_audio_probe(FILE *f, const char *name, unsigned long *duration,
                           const char **mime);
void tg_mtproto_upload_audio_set(unsigned long duration);
/* The same sound file is a voice message, with this sound wave (steps of
   five bits, a hundred at the most; len 0 = none). Forgotten with the rest. */
#define TG_MTPROTO_WAVE_MAX 63U
void tg_mtproto_upload_voice_set(const unsigned char *wave,
                                 unsigned long len);
#if defined(TG_GUI_DEVICES_APART)
/* That voice message can be heard once (ttl_seconds:flags.1). */
void tg_mtproto_upload_voice_once(int on);
#endif

typedef struct tg_mtproto_document_meta {
    int has_document; /* 0 = documentEmpty or absent */
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    unsigned long size_hi;
    unsigned long size_lo;
    unsigned long dc_id;
    unsigned long file_reference_len; /* 0 = unusable (too big/absent) */
    unsigned char file_reference[TG_MTPROTO_FILE_REF_MAX];
    char mime[TG_MTPROTO_DOC_MIME_MAX];
    char file_name[TG_MTPROTO_DOC_NAME_MAX]; /* "" when no filename attr */
    /* What the document is, and the few attribute fields worth putting in a
       bubble. The parser already walked the whole attribute vector to reach
       the filename; from 0.0.92 it keeps what it walked past. */
    unsigned char kind;               /* TG_MTPROTO_DOC_KIND_* */
    unsigned long attr_seen;          /* parser scratch: TG_MTPROTO_DOC_ATTR_* */
    char alt[TG_MTPROTO_DOC_ALT_MAX]; /* sticker emoji, "" when none */
    char song[TG_MTPROTO_DOC_SONG_MAX]; /* "Artist - Title", or "" */
    unsigned long duration;           /* seconds, 0 = absent or unknown */
    unsigned long width;              /* pixels, 0 = absent */
    unsigned long height;
#if defined(TG_GUI_DEVICES_APART)
    unsigned char inked; /* a custom emoji in the colour of the text */
    unsigned char round; /* a video message: round_message:flags.0?true */
    char codec[8]; /* a video's, "h264" or another, "" = not said */
    unsigned long set[4]; /* a sticker's: id and access hash, 0 = none */
    unsigned long over; /* the bytes of the drawing that plays over the chat
                           with a sticker, its video thumb "f"; 0 = none */
    char part[4]; /* what of it is asked for: a thumb's type, "" = all */
#endif
} tg_mtproto_document_meta;

/* Message photo (layer 214 Photo + selected PhotoSize). The parser keeps one
   bounded inline representation and one larger viewer representation. They
   share the Photo identity/reference; a truncated reference is never kept. */
#define TG_MTPROTO_PHOTO_TYPE_MAX 8U
#define TG_MTPROTO_PHOTO_VARIANT_MAX 8U
typedef struct tg_mtproto_photo_variant {
    char type[TG_MTPROTO_PHOTO_TYPE_MAX];
    unsigned long width;
    unsigned long height;
    unsigned long size;
    unsigned char progressive;
} tg_mtproto_photo_variant;

typedef struct tg_mtproto_photo_meta {
    int has_photo; /* 0 = photoEmpty, no usable size, or absent */
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    unsigned long dc_id;
    unsigned long file_reference_len;
    unsigned char file_reference[TG_MTPROTO_FILE_REF_MAX];
    char thumb_type[TG_MTPROTO_PHOTO_TYPE_MAX];
    unsigned long width;
    unsigned long height;
    unsigned long size;
    int has_large;
    char large_thumb_type[TG_MTPROTO_PHOTO_TYPE_MAX];
    unsigned long large_width;
    unsigned long large_height;
    unsigned long large_size;
    unsigned long variant_count;
    tg_mtproto_photo_variant variants[TG_MTPROTO_PHOTO_VARIANT_MAX];
    unsigned long stripped_len;
    unsigned char stripped[TG_MTPROTO_STRIPPED_MAX];
    /* 0.0.92: this "photo" is a document's thumbnail (a sticker still, a
       video frame), so the identity above is the Document's and the fetch
       must ask for inputDocumentFileLocation. Everything downstream, the
       queue, the cache, the decoder and the pacing, is unchanged: a thumb is
       a JPEG like any other. */
    int from_document;
#if defined(TG_GUI_DEVICES_APART)
    unsigned long moving; /* a sticker, whole: the bytes of its document */
    unsigned long set[4]; /* and the set it is of, as its document says */
#endif
} tg_mtproto_photo_meta;

#if defined(TG_GUI_DEVICES_APART)
/* 1 = a sticker of this kind moves. */
int tg_mtproto_moves(const char *mime);
/* 1 = it is no photo but the map around a place a message has: its
   file_reference holds where. */
#define TG_MAP_TYPE "map"
#define TG_MAP_ZOOM 15UL
#define TG_PHOTO_IS_MAP 2 /* photo_is_link of a message that has one */
int tg_mtproto_photo_is_map(const tg_mtproto_photo_meta *photo);
#endif

/* The front end can show a progressive JPEG: a photo is then chosen by its
   size alone. Off, one the built-in decoder reads comes first. */
extern int tg_mtproto_photo_progressive;

/* The bounded part of a WebPage that both clients can display. The parser
   stops after its photo; embed/document/instant-view tails are not consumed. */
#if defined(TG_GUI_DEVICES_APART)
#define TG_MTPROTO_WEBPAGE_TEXT_MAX 540U
#else
#define TG_MTPROTO_WEBPAGE_TEXT_MAX 280U
#endif
#define TG_MTPROTO_WEBPAGE_URL_MAX 256U
typedef struct tg_mtproto_web_page {
    unsigned long id_hi;
    unsigned long id_lo;
    int pending;
    char text[TG_MTPROTO_WEBPAGE_TEXT_MAX];
    tg_mtproto_photo_meta photo;
    /* The page's address, to open it: empty when it does not fit whole (a
       cut address would open something else). */
    char url[TG_MTPROTO_WEBPAGE_URL_MAX];
    /* Its picture stands for the page (an article, a video, a site), so a
       click on it opens the address; 0 when the page is the picture itself
       (type "photo") or has no address to open. */
    int opens_link;
#if defined(TG_GUI_DEVICES_APART)
    int instant; /* it has an Instant View (cached_page) */
    int film;    /* its document is 1 = a video, 2 = a GIF */
    unsigned long film_secs;
#endif
} tg_mtproto_web_page;
#if defined(TG_GUI_DEVICES_APART)
/* An article as Telegram keeps it, messages.getWebPage#8d9692a3: told piece
   by piece, in the order they are read. `when` is the date beside the
   author, 0 = none; a picture's own photo comes after all the pieces. */
#define TG_MTPROTO_ARTICLE_TEXT 0
#define TG_MTPROTO_ARTICLE_TITLE 1
#define TG_MTPROTO_ARTICLE_HEAD 2
#define TG_MTPROTO_ARTICLE_AUTHOR 3
#define TG_MTPROTO_ARTICLE_QUOTE 4
#define TG_MTPROTO_ARTICLE_CODE 5
#define TG_MTPROTO_ARTICLE_CAPTION 6
#define TG_MTPROTO_ARTICLE_LINE 7 /* no text: between two parts */
typedef struct tg_mtproto_article_sink {
    void *data;
    void (*piece)(void *data, int kind, const char *utf8,
                  unsigned long when);
    /* film: a video, by one of its pictures */
    void (*picture)(void *data, unsigned long id_hi, unsigned long id_lo,
                    int film);
    void (*photo)(void *data, const tg_mtproto_photo_meta *photo);
} tg_mtproto_article_sink;
tg_mtproto_tl_status tg_mtproto_build_get_web_page(
    tg_mtproto_tl_writer *writer, const char *url);
/* 1 = read, all or up to something not known; 0 = there is no article. */
int tg_mtproto_parse_article(unsigned long constructor,
                             const unsigned char *body, unsigned long length,
                             const tg_mtproto_article_sink *sink);
#endif

/* What goes under a message's own text for this preview: the label lines,
   then the page's address on a line of its own when the message does not
   show it already (a link hidden behind a word), so that there is always
   something to click. message_text may be UTF-8 or Latin-1: addresses are
   ASCII. room is how many bytes the message can still take, the line break
   before the suffix included: the address goes in only if it fits whole (a
   cut one would open something else). Empty when the preview has nothing
   to add. Returns whether the address is shown, by the message or by the
   suffix. */
#define TG_MTPROTO_WEBPAGE_SUFFIX_MAX \
    (TG_MTPROTO_WEBPAGE_TEXT_MAX + TG_MTPROTO_WEBPAGE_URL_MAX + 2U)
int tg_mtproto_web_page_suffix(const tg_mtproto_web_page *page,
                               const char *message_text, unsigned long room,
                               char *out, unsigned long out_size);

tg_mtproto_tl_status tg_mtproto_read_web_page(tg_mtproto_tl_reader *reader,
                                             tg_mtproto_web_page *out);

/* A sticker's still picture is a WEBP, which this program cannot decode:
   it is offered to the photo pipeline only after the window has said
   that the system can read it (a WEBP datatype). Off at start. */
void tg_mtproto_set_sticker_stills(int on);
int tg_mtproto_sticker_stills(void);

/* Told the sound wave of each voice message that is read, by its document's
   number: about a hundred steps of five bits. 0 = nobody wants them. */
typedef void (*tg_mtproto_wave_keeper)(unsigned long id_hi,
                                       unsigned long id_lo,
                                       const unsigned char *bits,
                                       unsigned long len);
void tg_mtproto_set_wave_keeper(tg_mtproto_wave_keeper keeper);

/* Parses one bare Document (document#8fd4c4d8 / documentEmpty#36f8c871),
   reader positioned ON the constructor; leaves the reader right after the
   object (every variant is walked wire-exactly).

   `thumb` is optional. When given, the thumbs vector is selected into it the
   way a Photo's sizes are, and on success it carries the Document's identity
   with from_document set, ready for the inline photo pipeline: that is a
   sticker's still and a video's frame. Pass NULL to skip the vector as
   before. */
tg_mtproto_tl_status tg_mtproto_read_document(tg_mtproto_tl_reader *reader,
                                              tg_mtproto_document_meta *out,
                                              tg_mtproto_photo_meta *thumb);

/* upload.getFile of a document (inputDocumentFileLocation, empty thumb_size);
   same offset/limit rules as the avatar download. */
tg_mtproto_tl_status tg_mtproto_build_upload_get_document(
    tg_mtproto_tl_writer *writer,
    const tg_mtproto_document_meta *doc,
    unsigned long offset,
    unsigned long limit);

/* Parses one bare Photo (photo#fb197a65 / photoEmpty#2331b22d), selecting one
   downloadable PhotoSize while consuming every size/video-size wire-exactly. */
tg_mtproto_tl_status tg_mtproto_read_photo(tg_mtproto_tl_reader *reader,
                                           tg_mtproto_photo_meta *out);

/* upload.getFile(inputPhotoFileLocation) for the selected thumbnail. */
tg_mtproto_tl_status tg_mtproto_build_upload_get_photo(
    tg_mtproto_tl_writer *writer,
    const tg_mtproto_photo_meta *photo,
    unsigned long offset,
    unsigned long limit);

/* upload.saveFilePart#b304a621 (small-file upload, <= 10 MB). */
tg_mtproto_tl_status tg_mtproto_build_upload_save_file_part(
    tg_mtproto_tl_writer *writer,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long part_index,
    const unsigned char *data,
    unsigned long data_length);

/* upload.saveBigFilePart#de7b673d (large-file upload, > 10 MB). */
tg_mtproto_tl_status tg_mtproto_build_upload_save_big_file_part(
    tg_mtproto_tl_writer *writer,
    unsigned long file_id_hi,
    unsigned long file_id_lo,
    unsigned long part_index,
    unsigned long total_parts,
    const unsigned char *data,
    unsigned long data_length);

/* messages.sendMedia#0330e77f with inputMediaUploadedDocument (force_file,
   filename attribute) and inputFile. caption is UTF-8, NULL/empty for none.
   random_id must be fresh. */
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
    unsigned long random_id_lo);

/* messages.sendMedia#0330e77f with inputMediaUploadedPhoto#7d8375da and a
   small inputFile. Layer 236; JPEG validation happens before this writer.
   caption is UTF-8, NULL/empty for none. */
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
    unsigned long random_id_lo);

/* Albums: several photos in one message. A photo goes up in parts as usual,
   messages.uploadMedia#14967978 turns the parts into a photo of ours that is
   in no chat yet, and one messages.sendMultiMedia#1bf89d74 names up to
   TG_MTPROTO_ALBUM_MAX of them. Layer 236. */
#define TG_MTPROTO_ALBUM_MAX 10U

typedef struct tg_mtproto_album_photo {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    unsigned long file_reference_len;
    unsigned char file_reference[TG_MTPROTO_FILE_REF_MAX];
    int document; /* 1: a file (inputMediaDocument), 0: a photo */
} tg_mtproto_album_photo;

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
    const char *file_name);

/* The messageMediaPhoto#695150d7 (or #e216eb63, layer 236) that
   uploadMedia answers; `body` starts at the constructor. Fails on
   anything that cannot be named in an album. */
tg_mtproto_tl_status tg_mtproto_read_uploaded_photo(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_album_photo *out);

/* Albums of files: messages.uploadMedia with inputMediaUploadedDocument
   (big_file: inputFileBig) turns the parts into a document of ours, and
   the messageMediaDocument it answers names it (out->document = 1). An
   album holds photos or files, never both. */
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
    const char *mime_type);
tg_mtproto_tl_status tg_mtproto_read_uploaded_document(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_album_photo *out);

/* caption is UTF-8 and goes on the first item; random_ids holds a (hi, lo)
   pair for each item. */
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
    const unsigned long *random_ids);

/* Same sendMedia envelope, but the uploaded file is referenced as inputFileBig
   after upload.saveBigFilePart. */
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
    unsigned long random_id_lo);

/* Thumb-store persistence (data/telegram-thumbs.bin): blurred previews
   survive client restarts. Load at session open, save at session close. */
unsigned long tg_mtproto_avatar_store_generation(void);
void tg_mtproto_avatar_store_save(void);
void tg_mtproto_avatar_store_load(void);

int tg_mtproto_avatar_thumb_lookup(unsigned long id_hi, unsigned long id_lo,
                                   const unsigned char **thumb,
                                   unsigned long *len);
/* A thumb already read (a search result's), put in the store again: the
   store keeps the newest ones, and a long list of people that came before
   the rows on screen (the address book: 453 people, 128 thumbs on a 68k)
   had pushed theirs out. */
void tg_mtproto_avatar_offer(unsigned long id_hi, unsigned long id_lo,
                             const unsigned char *thumb, unsigned long len,
                             unsigned long photo_id_hi,
                             unsigned long photo_id_lo, unsigned long dc_id);
#if defined(TG_GUI_DEVICES_APART)
/* How Telegram wants the owner of a picture in the store named, to send the
   picture itself. A "min" person's hash serves for this and nothing else, and
   never takes the place of a whole one. 1 = known. */
void tg_mtproto_avatar_who_offer(unsigned long constructor,
                                 unsigned long id_hi, unsigned long id_lo,
                                 unsigned long hash_hi, unsigned long hash_lo,
                                 int has_hash, int is_min);
int tg_mtproto_avatar_who(unsigned long id_hi, unsigned long id_lo,
                          unsigned long *constructor, unsigned long *hash_hi,
                          unsigned long *hash_lo, int *has_hash);
#endif
/* The chats whose thumbs the store keeps when it is full (the main list's,
   up to half the store): cleared, then named one by one. */
void tg_mtproto_avatar_keep_clear(void);
void tg_mtproto_avatar_keep(unsigned long id_hi, unsigned long id_lo);

#define TG_MTPROTO_USER_STATUS_UNKNOWN 0 /* the user came without one */
#define TG_MTPROTO_USER_STATUS_ONLINE 1     /* until status_time */
#define TG_MTPROTO_USER_STATUS_OFFLINE 2    /* last seen at status_time */
#define TG_MTPROTO_USER_STATUS_RECENTLY 3   /* the exact time is kept private */
#define TG_MTPROTO_USER_STATUS_LAST_WEEK 4
#define TG_MTPROTO_USER_STATUS_LAST_MONTH 5
#define TG_MTPROTO_USER_STATUS_LONG_AGO 6
typedef struct tg_mtproto_user_summary {
    unsigned long constructor;
    unsigned long flags;
    unsigned long flags2;
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    int has_access_hash;
    int is_self;
    int is_bot;
    char first_name[96];
    char last_name[96];
    char username[96];
    char phone[64];
    /* userProfilePhoto#82d1f706 capture (all zero when photo empty/absent). */
    unsigned long photo_id_hi;
    unsigned long photo_id_lo;
    unsigned long photo_dc_id;
    unsigned long stripped_len;
    unsigned char stripped[TG_MTPROTO_STRIPPED_MAX];
    /* When the user was last here (status:flags.6?UserStatus): one of
       TG_MTPROTO_USER_STATUS_*, and for online and offline the time
       Telegram gives (until when, or since when), on its clock. */
    int status_kind;
    unsigned long status_time;
} tg_mtproto_user_summary;

typedef struct tg_mtproto_dialogs_summary {
    unsigned long constructor;
    unsigned long count;
    unsigned long dialog_count;
    unsigned long message_count;
    unsigned long chat_count;
    unsigned long user_count;
    int is_slice;
    int is_not_modified;
} tg_mtproto_dialogs_summary;

#define TG_MTPROTO_DIALOG_PEER_MAX 32U

/* Transient dialog settings, never part of telegram-peers.txt. */
#define TG_MTPROTO_PEER_USER_CONSTRUCTOR 0x59511722UL
#define TG_MTPROTO_PEER_CHAT_CONSTRUCTOR 0x36c6019aUL
#define TG_MTPROTO_PEER_CHANNEL_CONSTRUCTOR 0xa2a5371eUL
typedef struct tg_mtproto_peer_notify_settings {
    unsigned long mute_until;
    unsigned char silent;
    unsigned char valid;
    unsigned char own; /* 1 the mute, 2 the silence is the chat's own; else
                          what all chats of its kind do is told */
} tg_mtproto_peer_notify_settings;

/* The account's settings for all private chats (which 0), all groups (1),
   all channels (2), which a chat without its own follows: asked for, kept,
   and whether they are known; and a channel that is one, not a group. */
tg_mtproto_tl_status tg_mtproto_build_get_notify_default(
    tg_mtproto_tl_writer *writer, int which);
tg_mtproto_tl_status tg_mtproto_notify_default_keep(
    int which, const unsigned char *settings, unsigned long length);
int tg_mtproto_notify_default_known(int which);
void tg_mtproto_notify_note_broadcast(unsigned long id_hi,
                                      unsigned long id_lo);
void tg_mtproto_peer_notify_set_unasked(unsigned long peer_constructor,
                                        unsigned long id_hi,
                                        unsigned long id_lo);

void tg_mtproto_peer_notify_get(unsigned long peer_constructor,
                                 unsigned long id_hi, unsigned long id_lo,
                                 tg_mtproto_peer_notify_settings *out);
/* A count that goes up whenever a chat's mute time is stored different from
   what it was (the dialog list, a change on another device, a Mute sent
   from here): whoever draws the mutes compares it with the one it saw. */
unsigned long tg_mtproto_peer_notify_mute_changes(void);
/* The chat is muted until that Unix time (0 = not muted), as this run
   knows it: what a Mute sent from here leaves behind. */
void tg_mtproto_peer_notify_set_mute(unsigned long peer_constructor,
                                     unsigned long id_hi, unsigned long id_lo,
                                     unsigned long mute_until);

#if defined(TG_GUI_DEVICES_APART)
/* The same for its sound: heard, or nothing. */
void tg_mtproto_peer_notify_set_silent(unsigned long peer_constructor,
                                       unsigned long id_hi,
                                       unsigned long id_lo, int silent);
/* account.updateNotifySettings with the sound alone: the usual one, or
   none; as the one that mutes. */
tg_mtproto_tl_status tg_mtproto_build_notify_sound(
    tg_mtproto_tl_writer *writer, int none, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo);
#endif

typedef struct tg_mtproto_dialog_peer {
    unsigned long peer_constructor;
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long top_message;
    unsigned long unread_count;
    unsigned long read_outbox_max_id; /* peer has read our msgs up to this id */
    unsigned long unread_mentions_count; /* unread messages that mention us */
    int pinned;                       /* dialog flags.2: pinned to the top */
    unsigned long folder_id;          /* dialog flags.4: 1 = in the Archive */
#if defined(TG_GUI_DEVICES_APART)
    unsigned long unread_reactions_count; /* ours, with reactions not seen */
    unsigned long unread_votes_count; /* our polls, with votes not seen */
#endif
} tg_mtproto_dialog_peer;

typedef struct tg_mtproto_dialog_peer_list {
    unsigned long count;
    unsigned long total_dialog_count;
    int truncated;
    tg_mtproto_dialog_peer peers[TG_MTPROTO_DIALOG_PEER_MAX];
} tg_mtproto_dialog_peer_list;

/* Persisted chat-cache capacity (telegram-peers.txt). Raised so the first-login
   dialog sweep can keep more of a congested account; m68k stays lower for RAM
   (each entry ~248 bytes, and several static caches are sized by this). */
#ifndef TG_MTPROTO_PEER_CACHE_MAX /* overridable for live checks */
#if defined(__m68k__)
#define TG_MTPROTO_PEER_CACHE_MAX 64U
#elif defined(TG_GUI_DEVICES_APART)
#define TG_MTPROTO_PEER_CACHE_MAX 512U
#else
#define TG_MTPROTO_PEER_CACHE_MAX 128U
#endif
#endif

#define TG_MTPROTO_PEER_KIND_UNKNOWN 0
#define TG_MTPROTO_PEER_KIND_CONTACT 1   /* a user in the address book */
#define TG_MTPROTO_PEER_KIND_PERSON 2    /* a user who is not */
#define TG_MTPROTO_PEER_KIND_BROADCAST 3 /* a channel */
#define TG_MTPROTO_PEER_KIND_GROUP 4     /* a supergroup */
typedef struct tg_mtproto_peer_cache_entry {
    unsigned long peer_constructor;
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    unsigned long top_message;
    unsigned long unread_count;
    int has_access_hash;
    int is_self;
    int is_bot;
    int from_dialog;
    /* What kind of chat, for the folders' kinds: TG_MTPROTO_PEER_KIND_*,
       learnt from the user or channel object (a "min" one says nothing). */
    int kind;
    /* The folder its dialog came in (1 = the Archive), as the last dialog
       list read said. In memory only: the peers file does not keep it. */
    unsigned long folder_id;
    /* In a members list (0.9): TG_MTPROTO_ROLE_*, what the person is in
       that group. In memory only. */
    int member_role;
    /* 0.9: an admin's or the owner's chatAdminRights flags (with
       TG_MTPROTO_MEMBER_CAN_EDIT when this account may change them), a
       restricted or removed one's chatBannedRights flags and until when
       (0 = for ever). */
    unsigned long member_rights;
    unsigned long member_until;
    /* 0.9: a group or channel whose name, description and picture this
       account may change (its owner, an admin with that right, or a
       member the group's rights let). Kept in the peers file. */
    int can_edit_info;
    int info_known; /* 0.9: can_edit_info read from the chat object */
    int is_admin; /* 0.9 step 6: its owner or an admin (with info_known) */
    char title[128];
    char username[96];
    /* Avatar v1: profile-photo id/dc + inline stripped thumb, captured from
       the users/chats vectors (in-memory only; the peers FILE format is
       unchanged -- thumbs re-arrive with the first dialogs/search fetch). */
    unsigned long photo_id_hi;
    unsigned long photo_id_lo;
    unsigned long photo_dc_id;
    unsigned long stripped_len;
    unsigned char stripped[TG_MTPROTO_STRIPPED_MAX];
} tg_mtproto_peer_cache_entry;

typedef struct tg_mtproto_peer_cache {
    unsigned long count;
    unsigned long total_dialog_count;
    unsigned long user_count;
    unsigned long chat_count;
    int truncated;
    /* When non-zero, the user/chat scanners add new entries for every peer
       found in the response instead of only enriching existing dialog peers.
       Used to collect message senders (group/channel members) for display. */
    int collect_all;
    tg_mtproto_peer_cache_entry entries[TG_MTPROTO_PEER_CACHE_MAX];
} tg_mtproto_peer_cache;

typedef struct tg_mtproto_messages_summary {
    unsigned long constructor;
    unsigned long flags;
    unsigned long count;
    unsigned long message_count;
    unsigned long chat_count;
    unsigned long user_count;
    int is_slice;
    int is_not_modified;
    int is_channel_messages;
} tg_mtproto_messages_summary;

/* A message's text as it arrives, in UTF-8. Telegram's 4096 characters take
   up to 8 KB when each is two bytes (accented letters, Cyrillic, Greek,
   emoji), so every lane keeps 8 KB and shows such a message whole; a longer
   text ends with " [...]", cut on a character boundary. */
#ifndef TG_MTPROTO_MESSAGE_TEXT_MAX /* overridable: the 68000 LOWMEM build
                                       shrinks the per-message text buffer */
#if defined(__m68k__)
/* The window keeps 2 KB of a message on the 68k (TG_GUI_MSG_TEXT_MAX), so
   8 KB for each of the 32 messages read at a time was mostly unused: 4.5
   KB holds a message of Telegram's full length in Latin letters with its
   marks, and gives 115 KB back to a machine with 4 MB. A longer text
   (4096 characters of Cyrillic) is cut, and says so. */
#define TG_MTPROTO_MESSAGE_TEXT_MAX 4608U
#else
#define TG_MTPROTO_MESSAGE_TEXT_MAX 8192U
#endif
#endif
/* How many messages one getHistory read parses into the shared static list.
   This caps the GUI open-backlog -- it was 8, far too few. Each entry is
   ~4KB, so the list is sized per-platform to respect the 8MB OS3 budget while
   giving the PPC/AROS lanes a deeper backlog. */
#ifndef TG_MTPROTO_MESSAGE_TEXT_LIST_MAX /* overridable: the host build can
                                            force the m68k profile so ASan
                                            hunts with the small-box bounds */
#if defined(__m68k__)
#define TG_MTPROTO_MESSAGE_TEXT_LIST_MAX 32U
#else
#define TG_MTPROTO_MESSAGE_TEXT_LIST_MAX 64U
#endif
#endif
/* A reply's quoted-snippet preview: one short line, capped well below the body
   so the 8-message list stays cheap on the 8MB OS3 budget. */
#define TG_MTPROTO_MORE_MAX 16 /* words of a card or a service line */
#define TG_MTPROTO_MESSAGE_REPLY_QUOTE_MAX 96U

#define TG_MTPROTO_FWD_NAME_MAX 40
typedef struct tg_mtproto_message_text {
    unsigned long id;
    unsigned long date;
    unsigned long flags;
    unsigned long from_constructor; /* sender peer kind (PEER_*), 0 if absent */
    unsigned long from_id_hi;
    unsigned long from_id_lo;
    int is_out;
    int has_text;
    char text[TG_MTPROTO_MESSAGE_TEXT_MAX];
    int has_reply;                  /* message replies to another (reply bit) */
    unsigned long reply_to_msg_id;  /* id of the replied-to message, 0 if none */
    /* Inline quote the server includes in the reply header (raw UTF-8); shown
       as a dimmed reference line. Empty when the reply carries no quote. */
    char reply_quote[TG_MTPROTO_MESSAGE_REPLY_QUOTE_MAX];
    /* F9: attached document (file/video/voice/...) captured for the "[File:
       name (size)]" label AND the on-request download -- has_document is 0 for
       a plain-text or non-document media message. */
    tg_mtproto_document_meta document;
    /* 0.0.9: photo metadata is transiently retained long enough for the GUI
       session to queue a bounded cache download. photo_only distinguishes the
       synthetic "[Photo]" fallback from a real caption. */
    tg_mtproto_photo_meta photo;
    int photo_only;
    int photo_hidden; /* sent covered: shown when it is clicked */
    unsigned char web_page; /* what it carries is the preview of a link */
#if defined(TG_GUI_DEVICES_APART)
    unsigned char photo_timed; /* it goes some seconds after it is seen */
    unsigned long story_id; /* a story sent on, 0 = it holds none */
    unsigned long story_peer; /* and whose it is */
    unsigned long story_hi;
    unsigned long story_lo;
    unsigned long effect_hi; /* effect:flags2.2?long, 0 = none */
    unsigned long effect_lo;
    int instant; /* its link has an Instant View */
    unsigned long via_hi; /* via_bot_id:flags.11?long, 0 = none */
    unsigned long via_lo;
    char author[TG_MTPROTO_FWD_NAME_MAX];     /* post_author: who signed */
    char fwd_author[TG_MTPROTO_FWD_NAME_MAX]; /* and the one sent on */
    /* who wrote what it answers when that is in another chat: a peer
       (PEER_*), or only a name; neither for one of this chat */
    unsigned long reply_who;
    unsigned long reply_who_hi;
    unsigned long reply_who_lo;
    char reply_who_name[TG_MTPROTO_FWD_NAME_MAX];
    unsigned char has_forwards; /* forwards:flags.10?int */
    unsigned long forwards;
    unsigned char unheard; /* media_unread:flags.5?true */
    unsigned char fact;    /* it has a fact check:flags2.3 */
    unsigned char summary; /* summary_from_language:flags2.11 */
    unsigned char above;   /* the words over the picture, or the preview over
                              the words: invert_media:flags.27 */
    unsigned char page_film; /* what its link leads to is 1 = a video, 2 =
                                a GIF: `document` is that one, though
                                has_document is 0 */
    unsigned long ttl;     /* seconds it lasts once seen, 0 = it stays,
                              0x7fffffff = seen once */
    unsigned char gone;    /* it was seen, and is there no more: 1 a photo,
                              2 a video, 3 a voice, 4 a round video */
    unsigned long chat_hi; /* the chat it is in */
    unsigned long chat_lo;
    /* What a service line or a card tells besides: the tasks ticked, then
       the ones cleared, or the channels of a giveaway, two words each. */
    unsigned long more[TG_MTPROTO_MORE_MAX];
    unsigned char more_n;    /* how many there are, kept or not */
    unsigned char more_done; /* how many of the tasks were ticked */
    unsigned long until;     /* when a giveaway's winners are chosen */
    char sum[40];            /* "12.50 EUR" */
    char slug[48];           /* a gift's code */
#endif
    int photo_is_link; /* the photo is a link preview's: a click opens the link */
    unsigned long pending_webpage_hi;
    unsigned long pending_webpage_lo;
    /* A service message (someone joined, a message was pinned, a call...):
       the MessageAction constructor, 0 for an ordinary message. text then
       holds only the action's own string (a title, a gift's name); the line
       shown is written with the names by tg_mtproto_service_text. */
    unsigned long service_action;
    unsigned long service_user_hi;  /* the user the action names, if any */
    unsigned long service_user_lo;
    unsigned long service_user_count;
    unsigned long service_value;    /* seconds, timer period, score, boosts,
                                       metres, a sum's low half */
    unsigned long service_flags;    /* the action's own flags */
    unsigned long service_reason;   /* a call's PhoneCallDiscardReason, a
                                       sum's high half */
    tg_reactions reactions;
    /* 1 when the reader got as far as the reactions field: reactions is
       then the message's own (none when it had no field). A reader that
       stops earlier (a media or an entity it cannot walk) leaves 0. */
    unsigned char reactions_known;
    /* The poll this message carries (0, 0 = none): its text is the poll
       written out, and tg_mtproto_poll_find gives the poll itself. */
    unsigned long poll_id_hi;
    unsigned long poll_id_lo;
    /* The album this message is part of (grouped_id; 0, 0 = none): the
       photos or files sent together carry the same one. Known only where
       the media before it reads whole: a photo, a file. */
    unsigned long grouped_id_hi;
    unsigned long grouped_id_lo;
    /* The forum topic the message is in: the id of the topic's first
       message (messageReplyHeader forum_topic, reply_to_top_id or else
       reply_to_msg_id); 0 = in no topic, which in a forum is General. A
       message that only names its topic is no reply: has_reply and
       reply_to_msg_id stay 0 for it. */
    unsigned long topic_id;
    /* Forwarded in (flags.2): who wrote it first, as the forward header
       names them: a peer (a user, a channel), or only a name when that
       person keeps the account out of forwards. Neither when the header
       names nobody. */
    unsigned char is_forward;
    unsigned long fwd_constructor; /* PEER_*, 0 = no peer named */
    unsigned long fwd_id_hi;
    unsigned long fwd_id_lo;
    char fwd_name[TG_MTPROTO_FWD_NAME_MAX];
    /* Changed after it was sent (edit_date:flags.15), unless Telegram says
       the change is not one to show (edit_hide:flags.21: a keyboard, a
       reaction). */
    unsigned char edited;
    /* How many saw it (views:flags.10, a channel's post): known when the
       reader got as far as the field. */
    unsigned long added; /* bytes at the end of `text` the sender did not
                            write: a file's label, a preview, buttons */
    unsigned char has_views;
    unsigned long views;
    /* How many buttons a bot put under the message (or offers in place of
       typing): their labels stand under its text, a row a line. */
    unsigned char button_count;
    /* A channel's post that takes comments (its messageReplies says so),
       and how many it has. */
    unsigned char has_comments;
    unsigned long comments;
} tg_mtproto_message_text;

/* --- polls ---------------------------------------------------------------
   A poll as its message carries it (messageMediaPoll: the Poll and its
   PollResults), kept so that it can be voted and written out again when
   the votes change. The texts are UTF-8 as Telegram sends them, cut to
   the buffers. The results are known once this account has voted or the
   poll is closed: Telegram sends none before. */
#if defined(__m68k__)
#define TG_MTPROTO_POLL_ANSWERS_MAX 10
#define TG_MTPROTO_POLLS_MAX 3
#else
#define TG_MTPROTO_POLL_ANSWERS_MAX 12
#define TG_MTPROTO_POLLS_MAX 8
#endif
#define TG_MTPROTO_POLL_QUESTION_MAX 160
#define TG_MTPROTO_POLL_ANSWER_MAX 64
#define TG_MTPROTO_POLL_OPTION_MAX 8
#define TG_MTPROTO_POLL_SOLUTION_MAX 240 /* a quiz's explanation */
typedef struct tg_mtproto_poll_answer {
    char text[TG_MTPROTO_POLL_ANSWER_MAX];
    unsigned char option[TG_MTPROTO_POLL_OPTION_MAX]; /* what a vote sends */
    unsigned char option_len;
    unsigned char chosen;  /* this account voted it */
    unsigned char correct; /* a quiz's right answer, once known */
    unsigned long voters;
} tg_mtproto_poll_answer;
typedef struct tg_mtproto_poll {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned char closed;
    unsigned char multiple; /* several answers may be chosen */
    unsigned char quiz;
    unsigned char public_voters;
    unsigned char has_results; /* the voters of each answer are known */
    unsigned char results_min; /* ...but not which ones this account chose */
    unsigned char voted;       /* this account chose at least one */
    unsigned char answer_count;
#if defined(TG_GUI_DEVICES_APART)
    unsigned char adds;    /* whoever votes may add an answer */
    unsigned char final;   /* the vote cannot be taken back */
    unsigned char shuffle; /* each one sees the answers in another order */
    unsigned char hides;   /* the results only once it is closed */
    unsigned char mine;    /* this account made it */
    unsigned long until;   /* when it closes, 0 = nobody said */
#endif
    unsigned long total_voters;
    char question[TG_MTPROTO_POLL_QUESTION_MAX];
    /* What a quiz says once it is answered: why the right answer is the
       right one. "" when there is none or it is not known yet. */
    char solution[TG_MTPROTO_POLL_SOLUTION_MAX];
    tg_mtproto_poll_answer answers[TG_MTPROTO_POLL_ANSWERS_MAX];
} tg_mtproto_poll;

/* The poll with this id among the latest few read, 0 when not kept. */
const tg_mtproto_poll *tg_mtproto_poll_find(unsigned long id_hi,
                                            unsigned long id_lo);

/* The poll written out as the text of its message: the question, an
   answer a line (numbered; with its share of the votes once the results
   are known, and a mark on the ones this account chose and on a quiz's
   right one), and a last line with the votes and what kind of poll it
   is. UTF-8, cut to the buffer between two characters. */
void tg_mtproto_poll_text(const tg_mtproto_poll *poll, char *out,
                          unsigned long size);

/* updateMessagePoll#aca1657b flags:# poll_id:long poll:flags.0?Poll
   results:PollResults (or the layer-236 #d64c522b, with peer, msg_id and
   top_msg_id under flags.1 and flags.2 before poll_id), the reader just
   past `constructor`: the poll kept takes the new votes (and the new
   poll, when it comes along). 1 = a kept poll changed, and *id_hi /
   *id_lo say which. */
int tg_mtproto_read_update_message_poll(tg_mtproto_tl_reader *reader,
                                        unsigned long constructor,
                                        unsigned long *id_hi,
                                        unsigned long *id_lo);

/* messages.sendVote#10ea6184 peer:InputPeer msg_id:int
   options:Vector<bytes>: the answers of `poll` whose bit is set in
   `mask` (bit 0 = the first); none takes the vote back. */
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
    unsigned long mask);

/* messages.getPollVotes#b86e380e: who voted, in a poll whose votes are
   public; the first `limit` votes of the whole poll. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_poll_votes(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    unsigned long limit);

/* 1 when the poll's votes are public and there are some to name. */
int tg_mtproto_poll_has_names(const tg_mtproto_poll *poll);

/* The votes one question brings, and the room for the text they make. */
#if defined(__m68k__) || defined(TG_LOWMEM)
#define TG_MTPROTO_POLL_VOTES_MAX 30
#else
#define TG_MTPROTO_POLL_VOTES_MAX 50
#endif
#define TG_MTPROTO_POLL_VOTER_NAME_MAX 40
#define TG_MTPROTO_VOTES_LIST_CONSTRUCTOR 0x4899484eUL /* messages.votesList */
#define TG_MTPROTO_POLL_VOTERS_TEXT_MAX 1536

/* Who voted what, from the answer to that question (a
   messages.votesList, `body` after its constructor): a line for each
   answer of `poll`, "1. Pizza: Anna, Bruno", UTF-8. A line longer than
   `width` characters goes on in the next, between two names (0 = lines
   as long as they come). When Telegram holds more votes than it sent,
   a last line says so. Returns how many votes are in the text, -1 when
   the answer does not read; *total = the votes Telegram counts. */
int tg_mtproto_poll_voters_text(const tg_mtproto_poll *poll,
                                const unsigned char *body,
                                unsigned long body_length,
                                unsigned long width, char *out,
                                unsigned long size, unsigned long *total);

/* 0.9, who reacted to a message: messages.getMessageReactionsList for
   the latest `limit` reactions of every kind, and the answer as text for
   a requester, a line a reaction, "<emoji>  Anna, Bruno", UTF-8, lines
   no longer than `width` characters (0 = as long as they come), and a
   last line when Telegram holds more than it sent. Returns how many
   reactions are in the text, -1 when the answer does not read; *total =
   how many Telegram counts. */
#define TG_MTPROTO_REACTORS_MAX 100
tg_mtproto_tl_status tg_mtproto_build_messages_get_reactions_list(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id, unsigned long limit);
int tg_mtproto_reactors_text(const unsigned char *body,
                             unsigned long body_length, unsigned long width,
                             char *out, unsigned long size,
                             unsigned long *total);
#define TG_MTPROTO_REACTORS_LIST_CONSTRUCTOR 0x31bd492dUL
#if defined(TG_GUI_DEVICES_APART)
/* Those the last text of the two above names, one by one and in its order,
   and how many Telegram counts. Who chose two answers is there twice. */
#define TG_MTPROTO_TOLD_MAX 160
typedef struct tg_mtproto_told {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long hash_hi; /* of a person who can be written to */
    unsigned long hash_lo;
    int has_hash;
    int is_user;
    int group;          /* which answer, from 0 */
    unsigned long cp;   /* which reaction, 0 = one without a picture here */
    unsigned long date; /* as Telegram gives it */
    char name[64];      /* UTF-8 */
} tg_mtproto_told;
extern tg_mtproto_told tg_mtproto_tolds[TG_MTPROTO_TOLD_MAX];
extern int tg_mtproto_told_n;
extern unsigned long tg_mtproto_told_all;
#endif

/* A poll made here: messages.sendMedia#0330e77f with
   inputMediaPoll#883a4108 and a new poll#966e2dbf. `kind` says what it
   is: several answers allowed, votes that show who cast them, a quiz. A
   quiz has one right answer, `correct` (0 = the first), cannot allow
   several, and may carry `solution`, why that answer is the right one.
   question, answers and solution are UTF-8; two to
   TG_MTPROTO_POLL_CREATE_MAX answers, none empty. */
#define TG_MTPROTO_POLL_CREATE_MAX 10U
#define TG_MTPROTO_POLL_NEW_MULTIPLE 1U
#define TG_MTPROTO_POLL_NEW_PUBLIC 2U
#define TG_MTPROTO_POLL_NEW_QUIZ 4U
#if defined(TG_GUI_DEVICES_APART)
/* Whoever votes may add an answer (with public votes, and no quiz); the
   vote stays as it is; the answers in another order for each one; and it
   closes after so many seconds, the results only then with _HIDE. */
#define TG_MTPROTO_POLL_NEW_ADD 8U
#define TG_MTPROTO_POLL_NEW_FINAL 16U
#define TG_MTPROTO_POLL_NEW_SHUFFLE 32U
#define TG_MTPROTO_POLL_NEW_HIDE 64U
#define TG_MTPROTO_POLL_NEW_ENDS(seconds) ((unsigned int)(seconds) << 8)
/* messages.addPollAnswer#19bc4b6d peer:InputPeer msg_id:int
   answer:PollAnswer: one more answer, in UTF-8; `peer` is its constructor,
   its id and its access hash, two words each. */
tg_mtproto_tl_status tg_mtproto_build_poll_add(tg_mtproto_tl_writer *writer,
                                               const unsigned long *peer,
                                               int has_access_hash,
                                               unsigned long message_id,
                                               const char *answer);
#endif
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
    unsigned long random_id_lo);

#if defined(TG_GUI_DEVICES_APART)
/* A checklist sent (title and items in UTF-8), one item of a message's
   marked done or not, and the items' numbers in the list read last. */
#define TG_MTPROTO_TODO_ITEMS 30
extern unsigned long tg_mtproto_todo_ids[TG_MTPROTO_TODO_ITEMS];
extern int tg_mtproto_todo_n;
extern int tg_mtproto_todo_adds; /* others may add to that list */
tg_mtproto_tl_status tg_mtproto_build_send_todo(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, const char *title, const char *const *items,
    int count, int others_add, int others_mark, unsigned long random_id_hi,
    unsigned long random_id_lo);
tg_mtproto_tl_status tg_mtproto_build_todo_mark(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id, unsigned long item,
    int done);
/* More items for a message's list, numbered from `first`. */
tg_mtproto_tl_status tg_mtproto_build_todo_add(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id, const char *const *items,
    int count, unsigned long first);
#endif

/* Stopping a poll: messages.editMessage#b106e66c with nothing but the
   media, the message's poll with its closed flag set. The question and
   the answers are not sent again: Telegram keeps the poll's own. */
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
    unsigned long poll_id_lo);

/* messageMediaPoll#4bd6e798 poll:Poll results:PollResults (or the
   layer-236 #773f4e66, flags:# first), the reader just past
   `constructor`: a poll already kept takes what the message says of it
   now. 1 = it did, and *id_hi / *id_lo say which. */
int tg_mtproto_read_message_media_poll(tg_mtproto_tl_reader *reader,
                                       unsigned long constructor,
                                       unsigned long *id_hi,
                                       unsigned long *id_lo);

/* The kept poll is closed from now on: Telegram has just agreed to stop
   it. 1 = it was kept and open. */
int tg_mtproto_poll_mark_closed(unsigned long id_hi, unsigned long id_lo);

tg_mtproto_tl_status tg_mtproto_read_message_reactions(
    tg_mtproto_tl_reader *reader, tg_reactions *out);
tg_mtproto_tl_status tg_mtproto_read_update_message_reactions(
    tg_mtproto_tl_reader *reader, tg_mtproto_dialog_peer *peer,
    unsigned long *message_id, tg_reactions *out);
tg_mtproto_tl_status tg_mtproto_build_messages_send_reaction(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int has_hash,
    unsigned long message_id, unsigned long reaction_cp);
#if defined(TG_GUI_DEVICES_APART)
/* The same with several at once, custom ones too. */
tg_mtproto_tl_status tg_mtproto_build_messages_send_reactions(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int has_hash,
    unsigned long message_id, const tg_reaction *list, int n);

/* The tags of Saved Messages: the reactions given there, each with how many
   messages have it and maybe a name (UTF-8). parse returns how many it put
   in out, -1 when the answer does not read. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_saved_tags(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_saved_tags(unsigned long constructor,
                                const unsigned char *body,
                                unsigned long body_length,
                                tg_mtproto_saved_tag *out, int max);
tg_mtproto_tl_status tg_mtproto_build_messages_update_saved_tag(
    tg_mtproto_tl_writer *writer, const tg_reaction *what, const char *title);
tg_mtproto_tl_status tg_mtproto_build_messages_search_tag(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, const tg_reaction *what, const char *query_utf8,
    unsigned long offset_id, unsigned long limit);
#endif
tg_mtproto_tl_status tg_mtproto_build_get_full_chat(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo);
int tg_mtproto_scan_chat_reactions(const unsigned char *body,
                                   unsigned long length,
                                   tg_reactions_allowed *out);
tg_mtproto_tl_status tg_mtproto_build_messages_get_messages_reactions(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int has_hash,
    const unsigned long *message_ids, unsigned int count);

typedef struct tg_mtproto_message_text_list {
    unsigned long count;
    unsigned long total_message_count;
    int truncated;
    unsigned long abort_constructor; /* msg constructor that stopped the walk, else 0 */
    unsigned long page_count;     /* messages in the fetched vector (page size) -- diag */
    unsigned long resync_attempts;/* times the walk had to resync past a bad item -- diag */
    unsigned long resync_ok;      /* of those, how many re-landed on a message -- diag */
    unsigned long next_rate;      /* messagesSlice: the next page of a search across chats */
    int has_next_rate;
    tg_mtproto_message_text messages[TG_MTPROTO_MESSAGE_TEXT_LIST_MAX];
} tg_mtproto_message_text_list;

typedef struct tg_mtproto_updates_summary {
    unsigned long constructor;
    unsigned long flags;
    unsigned long id;
    unsigned long date;
    int has_sent_message;
    tg_mtproto_web_page webpage;
} tg_mtproto_updates_summary;

/* The API layer every connection declares (invokeWithLayer around
   initConnection): 236. Requests are built in its forms; the readers
   also take the layer-214 forms of what they read. */
#define TG_MTPROTO_CURRENT_LAYER 236UL

tg_mtproto_tl_status tg_mtproto_build_invoke_with_layer(
    tg_mtproto_tl_writer *writer,
    unsigned long layer,
    const unsigned char *query,
    unsigned long query_length);

tg_mtproto_tl_status tg_mtproto_build_invoke_without_updates(
    tg_mtproto_tl_writer *writer,
    const unsigned char *query,
    unsigned long query_length);

tg_mtproto_tl_status tg_mtproto_build_init_connection(
    tg_mtproto_tl_writer *writer,
    unsigned long api_id,
    const char *device_model,
    const char *system_version,
    const char *app_version,
    const char *lang_code,
    const unsigned char *query,
    unsigned long query_length);

tg_mtproto_tl_status tg_mtproto_build_auth_send_code(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    unsigned long api_id,
    const char *api_hash);
/* auth.sendCode with future auth tokens in codeSettings.logout_tokens. */
tg_mtproto_tl_status tg_mtproto_build_auth_send_code_tokens(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    unsigned long api_id,
    const char *api_hash,
    const unsigned char *const *tokens,
    const unsigned long *token_lengths,
    unsigned long token_count);
/* auth.logOut, and the future auth token of its auth.loggedOut answer
   (body after the constructor; *out_length 0 when none). */
tg_mtproto_tl_status tg_mtproto_build_auth_log_out(
    tg_mtproto_tl_writer *writer);
tg_mtproto_tl_status tg_mtproto_parse_logged_out_token(
    const unsigned char *body,
    unsigned long body_length,
    unsigned char *out,
    unsigned long out_size,
    unsigned long *out_length);
/* The future_auth_token of an auth.authorization (body from just after
   its constructor); *out_length 0 when Telegram gave none. */
tg_mtproto_tl_status tg_mtproto_parse_future_auth_token(
    const unsigned char *body,
    unsigned long body_length,
    unsigned char *out,
    unsigned long out_size,
    unsigned long *out_length);

tg_mtproto_tl_status tg_mtproto_build_auth_sign_in(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    const char *phone_code_hash,
    const char *phone_code);
/* with the code that came by email (auth.sentCodeTypeEmailCode) */
tg_mtproto_tl_status tg_mtproto_build_auth_sign_in_email(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    const char *phone_code_hash,
    const char *email_code);

/* auth.resendCode: ask Telegram to send the pending code by the route it
   named as next_type in the previous auth.sentCode (usually SMS). */
tg_mtproto_tl_status tg_mtproto_build_auth_resend_code(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    const char *phone_code_hash);

tg_mtproto_tl_status tg_mtproto_build_auth_sign_up(
    tg_mtproto_tl_writer *writer,
    const char *phone_number,
    const char *phone_code_hash,
    const char *first_name,
    const char *last_name);

/* The terms of service an auth.authorizationSignUpRequired brings: the
   number has no account yet, and creating one means accepting them. The
   text is UTF-8 and cut to fit; id goes back in help.acceptTermsOfService. */
#define TG_MTPROTO_TERMS_ID_MAX 192
#define TG_MTPROTO_TERMS_TEXT_MAX 2048
typedef struct tg_mtproto_sign_up_terms {
    int has_terms;
    int popup;
    long min_age;
    char id[TG_MTPROTO_TERMS_ID_MAX];
    char text[TG_MTPROTO_TERMS_TEXT_MAX];
} tg_mtproto_sign_up_terms;

/* body/length: the answer after its constructor (0x44747e9a). */
tg_mtproto_tl_status tg_mtproto_parse_sign_up_terms(
    const unsigned char *body,
    unsigned long length,
    tg_mtproto_sign_up_terms *terms);

/* help.acceptTermsOfService#ee72f79a id:DataJSON */
tg_mtproto_tl_status tg_mtproto_build_help_accept_terms(
    tg_mtproto_tl_writer *writer,
    const char *terms_id);

tg_mtproto_tl_status tg_mtproto_build_input_check_password_empty(
    tg_mtproto_tl_writer *writer);

tg_mtproto_tl_status tg_mtproto_build_input_check_password_srp(
    tg_mtproto_tl_writer *writer,
    unsigned long srp_id_hi,
    unsigned long srp_id_lo,
    const unsigned char *a,
    unsigned long a_length,
    const unsigned char m1[TG_MTPROTO_SHA256_LENGTH]);

tg_mtproto_tl_status tg_mtproto_build_auth_check_password_empty(
    tg_mtproto_tl_writer *writer);

tg_mtproto_tl_status tg_mtproto_build_auth_check_password_srp(
    tg_mtproto_tl_writer *writer,
    unsigned long srp_id_hi,
    unsigned long srp_id_lo,
    const unsigned char *a,
    unsigned long a_length,
    const unsigned char m1[TG_MTPROTO_SHA256_LENGTH]);

tg_mtproto_tl_status tg_mtproto_build_help_get_config(
    tg_mtproto_tl_writer *writer);

tg_mtproto_tl_status tg_mtproto_build_account_get_password(
    tg_mtproto_tl_writer *writer);

/* account.updateStatus: offline 0 marks the account online, 1 offline. */
tg_mtproto_tl_status tg_mtproto_build_account_update_status(
    tg_mtproto_tl_writer *writer, int offline);

tg_mtproto_tl_status tg_mtproto_build_users_get_self(
    tg_mtproto_tl_writer *writer);

tg_mtproto_tl_status tg_mtproto_build_messages_get_dialogs(
    tg_mtproto_tl_writer *writer,
    unsigned long limit);
tg_mtproto_tl_status tg_mtproto_build_messages_get_dialogs_page(
    tg_mtproto_tl_writer *writer,
    unsigned long limit,
    unsigned long offset_id,
    unsigned long offset_peer_constructor,
    unsigned long offset_peer_id_hi,
    unsigned long offset_peer_id_lo,
    unsigned long offset_access_hash_hi,
    unsigned long offset_access_hash_lo,
    int offset_has_access_hash);

tg_mtproto_tl_status tg_mtproto_build_contacts_resolve_username(
    tg_mtproto_tl_writer *writer,
    const char *username);
tg_mtproto_tl_status tg_mtproto_build_contacts_resolve_username_flags(
    tg_mtproto_tl_writer *writer,
    const char *username);
tg_mtproto_tl_status tg_mtproto_build_contacts_search(
    tg_mtproto_tl_writer *writer,
    const char *query,
    unsigned long limit);
/* The account's contacts (contacts.getContacts#5dd69e12, hash 0), and the
   answer (contacts.contacts#eae87e42) read into a cache: one user entry a
   contact, named and with its access hash from the users of the answer,
   in the order of their names. contactsNotModified is an empty list. */
tg_mtproto_tl_status tg_mtproto_build_contacts_get_contacts(
    tg_mtproto_tl_writer *writer);
/* One's own profile: asked for (users.getFullUser#b60f5918 with
   inputUserSelf#f7c1b13f) and read from users.userFull#3b6d152e: the
   names of the self user among the users, the bio from userFull#c577b5ad
   (about, flags.1). 1 = read. Changed with account.updateProfile
   #78515775: a field that is 0 is left as it is (its flag unset). */
tg_mtproto_tl_status tg_mtproto_build_users_get_full_user_self(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_own_profile(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long body_length, char *first,
                                 unsigned long first_size, char *last,
                                 unsigned long last_size, char *about,
                                 unsigned long about_size);
tg_mtproto_tl_status tg_mtproto_build_account_update_profile(
    tg_mtproto_tl_writer *writer, const char *first, const char *last,
    const char *about);
/* A person put in this account's contacts under a name, or renamed
   there (contacts.addContact#d9ba2e54; a first name is needed; with
   share_phone they see this account's number too, flags.0), or taken
   out (contacts.deleteContacts#96a0e00). Both answer with Updates. */
tg_mtproto_tl_status tg_mtproto_build_contacts_add_contact(
    tg_mtproto_tl_writer *writer, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long access_hash_hi,
    unsigned long access_hash_lo, const char *first, const char *last,
    int share_phone);
tg_mtproto_tl_status tg_mtproto_build_contacts_delete_contacts(
    tg_mtproto_tl_writer *writer, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long access_hash_hi,
    unsigned long access_hash_lo);
/* The person of a users.userFull answer (users.getFullUser of them): 1 in
   this account's contacts (user flags.11), 0 not, -1 no such answer; the
   names Telegram has for them (the contact's ones when they are one). */
int tg_mtproto_parse_user_full_person(unsigned long constructor,
                                      const unsigned char *body,
                                      unsigned long body_length, char *first,
                                      unsigned long first_size, char *last,
                                      unsigned long last_size);
/* 0.9, the members of a group or channel. Filters of the list: */
#define TG_MTPROTO_MEMBERS_RECENT 0
#define TG_MTPROTO_MEMBERS_ADMINS 1
#define TG_MTPROTO_MEMBERS_REMOVED 2    /* banned from the group: q */
#define TG_MTPROTO_MEMBERS_RESTRICTED 3 /* allowed less: q */
#define TG_MTPROTO_MEMBERS_SEARCH 4     /* by name: q, not empty */
#define TG_MTPROTO_MEMBERS_REQUESTS 5   /* who asks to come in */
#define TG_MTPROTO_MEMBERS_JOINED 6     /* with an invite link: q */
/* ...and what a member is there */
#define TG_MTPROTO_ROLE_MEMBER 0
#define TG_MTPROTO_ROLE_ADMIN 1
#define TG_MTPROTO_ROLE_OWNER 2
#define TG_MTPROTO_ROLE_RESTRICTED 3
#define TG_MTPROTO_ROLE_REMOVED 4
#define TG_MTPROTO_ROLE_REQUESTED 5 /* asks to come in (join request) */

/* chatAdminRights flags (layer 214) */
#define TG_MTPROTO_ADMIN_CHANGE_INFO 0x00001UL
#define TG_MTPROTO_ADMIN_POST_MESSAGES 0x00002UL
#define TG_MTPROTO_ADMIN_EDIT_MESSAGES 0x00004UL
#define TG_MTPROTO_ADMIN_DELETE_MESSAGES 0x00008UL
#define TG_MTPROTO_ADMIN_BAN_USERS 0x00010UL
#define TG_MTPROTO_ADMIN_INVITE_USERS 0x00020UL
#define TG_MTPROTO_ADMIN_PIN_MESSAGES 0x00080UL
#define TG_MTPROTO_ADMIN_ADD_ADMINS 0x00200UL
#define TG_MTPROTO_ADMIN_ANONYMOUS 0x00400UL
#define TG_MTPROTO_ADMIN_MANAGE_CALL 0x00800UL
#define TG_MTPROTO_ADMIN_OTHER 0x01000UL
#define TG_MTPROTO_ADMIN_MANAGE_TOPICS 0x02000UL
/* not a Telegram flag: channelParticipantAdmin's can_edit, kept beside */
#define TG_MTPROTO_MEMBER_CAN_EDIT 0x80000000UL

/* chatBannedRights flags (layer 214): what is taken away */
#define TG_MTPROTO_BAN_VIEW_MESSAGES 0x0000001UL
#define TG_MTPROTO_BAN_SEND_MESSAGES 0x0000002UL
#define TG_MTPROTO_BAN_SEND_MEDIA 0x0000004UL
#define TG_MTPROTO_BAN_SEND_STICKERS 0x0000008UL
#define TG_MTPROTO_BAN_SEND_GIFS 0x0000010UL
#define TG_MTPROTO_BAN_SEND_GAMES 0x0000020UL
#define TG_MTPROTO_BAN_SEND_INLINE 0x0000040UL
#define TG_MTPROTO_BAN_EMBED_LINKS 0x0000080UL
#define TG_MTPROTO_BAN_SEND_POLLS 0x0000100UL
#define TG_MTPROTO_BAN_CHANGE_INFO 0x0000400UL
#define TG_MTPROTO_BAN_INVITE_USERS 0x0008000UL
#define TG_MTPROTO_BAN_PIN_MESSAGES 0x0020000UL
#define TG_MTPROTO_BAN_MANAGE_TOPICS 0x0040000UL
#define TG_MTPROTO_BAN_SEND_PHOTOS 0x0080000UL
#define TG_MTPROTO_BAN_SEND_VIDEOS 0x0100000UL
#define TG_MTPROTO_BAN_SEND_ROUNDVIDEOS 0x0200000UL
#define TG_MTPROTO_BAN_SEND_AUDIOS 0x0400000UL
#define TG_MTPROTO_BAN_SEND_VOICES 0x0800000UL
#define TG_MTPROTO_BAN_SEND_DOCS 0x1000000UL
#define TG_MTPROTO_BAN_SEND_PLAIN 0x2000000UL
tg_mtproto_tl_status tg_mtproto_build_channels_get_members(
    tg_mtproto_tl_writer *writer, unsigned long channel_id_hi,
    unsigned long channel_id_lo, unsigned long access_hash_hi,
    unsigned long access_hash_lo, int filter, const char *query_utf8,
    unsigned long offset, unsigned long limit);
tg_mtproto_tl_status tg_mtproto_build_messages_get_common_chats(
    tg_mtproto_tl_writer *writer, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long access_hash_hi,
    unsigned long access_hash_lo, unsigned long limit);
/* channels.channelParticipants or a basic group's messages.chatFull: the
   people, in Telegram's order, each with member_role; total_dialog_count
   holds how many the group has. */
/* 0.9 member rights. channels.editBanned#96e6cd81: take rights away from
   a person in a supergroup or channel until a date (0 = for ever; flags 0
   gives them all back); BAN_VIEW_MESSAGES puts them out. */
tg_mtproto_tl_status tg_mtproto_build_channels_edit_banned(
    tg_mtproto_tl_writer *writer, unsigned long channel_id_hi,
    unsigned long channel_id_lo, unsigned long channel_hash_hi,
    unsigned long channel_hash_lo, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long user_hash_hi,
    unsigned long user_hash_lo, unsigned long banned_flags,
    unsigned long until_date);
/* channels.editAdmin#9a98ad68: an admin's rights (flags 0 = no admin any
   more) and title (rank; NULL or empty sends none, rank:flags.0 clear). */
tg_mtproto_tl_status tg_mtproto_build_channels_edit_admin(
    tg_mtproto_tl_writer *writer, unsigned long channel_id_hi,
    unsigned long channel_id_lo, unsigned long channel_hash_hi,
    unsigned long channel_hash_lo, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long user_hash_hi,
    unsigned long user_hash_lo, unsigned long admin_flags,
    const char *rank_utf8);
/* messages.deleteChatUser#a2185cab: out of a basic group. */
tg_mtproto_tl_status tg_mtproto_build_messages_delete_chat_user(
    tg_mtproto_tl_writer *writer, unsigned long chat_id_hi,
    unsigned long chat_id_lo, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long user_hash_hi,
    unsigned long user_hash_lo);
/* messages.editChatAdmin#a85bd1c2: admin of a basic group or not. */
tg_mtproto_tl_status tg_mtproto_build_messages_edit_chat_admin(
    tg_mtproto_tl_writer *writer, unsigned long chat_id_hi,
    unsigned long chat_id_lo, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long user_hash_hi,
    unsigned long user_hash_lo, int is_admin);
/* channels.getParticipant#a0ab6cc6: what a person (user id 0: this
   account, inputPeerSelf) is in a supergroup or channel. */
tg_mtproto_tl_status tg_mtproto_build_channels_get_participant(
    tg_mtproto_tl_writer *writer, unsigned long channel_id_hi,
    unsigned long channel_id_lo, unsigned long channel_hash_hi,
    unsigned long channel_hash_lo, unsigned long user_id_hi,
    unsigned long user_id_lo, unsigned long user_hash_hi,
    unsigned long user_hash_lo);
/* Its answer, channels.channelParticipant#dfb80317: the role
   (TG_MTPROTO_ROLE_*, -1 for one not in it) and the rights as in a
   members list entry, an admin's title (UTF-8, when rank is given);
   broadcast 1 for a channel, 0 for a supergroup (from the channel object
   after it). */
tg_mtproto_tl_status tg_mtproto_parse_participant(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, int *role, unsigned long *rights,
    int *broadcast, char *rank, unsigned long rank_size);
#if defined(TG_GUI_DEVICES_APART)
/* A member's tag, the few words beside their name in one group: up to 16
   characters, none of them an emoji. Kept as the messages and the lists of
   members bring them. role: TG_MTPROTO_ROLE_*, -1 = as it was, or not
   known. */
#define TG_MTPROTO_RANK_SIZE 68 /* in UTF-8 */
#define TG_MTPROTO_ADMIN_POST_STORIES 0x04000UL
#define TG_MTPROTO_ADMIN_EDIT_STORIES 0x08000UL
#define TG_MTPROTO_ADMIN_DELETE_STORIES 0x10000UL
#define TG_MTPROTO_ADMIN_MANAGE_DIRECT 0x20000UL /* a channel's messages */
#define TG_MTPROTO_ADMIN_MANAGE_RANKS 0x40000UL /* others' tags */
#define TG_MTPROTO_ADMIN_MANAGE_WELCOME 0x100000UL
#define TG_MTPROTO_BAN_EDIT_RANK 0x4000000UL    /* one's own */
typedef struct tg_mtproto_rank {
    unsigned long chat_hi, chat_lo;
    unsigned long id_hi, id_lo;
    unsigned long message; /* the last one that said it, 0 = a list did */
    int role;
    char text[TG_MTPROTO_RANK_SIZE]; /* "" = none */
} tg_mtproto_rank;
/* `message`: the id of the one it came with, 0 = it is so now. */
void tg_mtproto_rank_note(unsigned long chat_hi, unsigned long chat_lo,
                          unsigned long id_hi, unsigned long id_lo, int role,
                          const char *text, unsigned long message);
const tg_mtproto_rank *tg_mtproto_rank_of(unsigned long chat_hi,
                                          unsigned long chat_lo,
                                          unsigned long id_hi,
                                          unsigned long id_lo);
unsigned long tg_mtproto_ranks_gen(void); /* another when one changed */
/* The group whose members tg_mtproto_parse_members reads next, 0, 0 = no
   tag is kept. */
void tg_mtproto_ranks_for(unsigned long chat_hi, unsigned long chat_lo);
/* How many members of a basic group, which comes whole, it leaves out from
   the first: those read before. */
void tg_mtproto_members_past(unsigned long n);
/* UTF-8 without the emoji, cut at 16 characters. */
void tg_mtproto_rank_clean(char *out, unsigned long size, const char *text);
/* messages.editChatParticipantRank: a person's tag ("" takes it away),
   user id 0 = this account. */
tg_mtproto_tl_status tg_mtproto_build_participant_rank(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long user_hi, unsigned long user_lo,
    unsigned long user_hash_hi, unsigned long user_hash_lo,
    const char *rank);
#endif
/* 0.9: a group's or channel's name (channels.editTitle /
   messages.editChatTitle), description (messages.editChatAbout) and
   picture (channels.editPhoto / messages.editChatPhoto: the parts
   uploaded under file_id, or file_parts 0 to take it away).
   peer_constructor TG_MTPROTO_PEER_CHANNEL_ or _CHAT_CONSTRUCTOR, texts
   in UTF-8. */
tg_mtproto_tl_status tg_mtproto_build_chat_edit_title(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, const char *title);
tg_mtproto_tl_status tg_mtproto_build_chat_edit_about(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, const char *about);
tg_mtproto_tl_status tg_mtproto_build_chat_edit_photo(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long file_id_hi,
    unsigned long file_id_lo, unsigned long file_parts,
    const char *file_name);
/* The description (UTF-8) in a messages.chatFull, body from its
   constructor. */
/* 0.9: a picture the group had before, set again; the group's pictures,
   newest first (messages.search, chat photos); the newest that is not
   the current one (1 found). */
tg_mtproto_tl_status tg_mtproto_build_chat_edit_photo_old(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, const tg_mtproto_photo_meta *photo);
tg_mtproto_tl_status tg_mtproto_build_chat_photo_history(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long limit);
int tg_mtproto_parse_chat_photo_before(const unsigned char *body,
                                       unsigned long body_length,
                                       unsigned long current_hi,
                                       unsigned long current_lo,
                                       tg_mtproto_photo_meta *out);
/* 0.9 step 4: a group's or channel's settings. What a messages.chatFull
   answer says of them: from the full chat (slow mode, auto-delete, the
   discussion group, the reactions) and from the chat itself (its public
   username, the members' default rights, signatures). */
/* 1.0 step 6: a supergroup's or channel's look, as far as Amigram reads
   it: from the chat its colours, emoji status and boost level, from the
   full chat its packs and wallpaper. */
#define TG_MTPROTO_COLOR_GIFT 0xffffffffUL /* a collectible's colours */
#define TG_MTPROTO_PACK_NAME_MAX 48
typedef struct tg_mtproto_chat_look {
    int known;          /* the chat read as far as its level */
    unsigned long level;
    int color_set;      /* the name's colour, else the default */
    unsigned long color;
    int color_emoji;    /* a pattern of custom emoji behind it */
    unsigned long color_emoji_hi, color_emoji_lo;
    int profile_set;
    unsigned long profile;
    int status_set;     /* an emoji status: its custom emoji */
    unsigned long status_hi, status_lo;
    int can_set_stickers;
    int wallpaper;      /* 0 none, 1 a plain colour, 2 a picture */
    unsigned long wallpaper_rgb;
    char emoji_pack[TG_MTPROTO_PACK_NAME_MAX];   /* short names, "" none */
    char sticker_pack[TG_MTPROTO_PACK_NAME_MAX];
} tg_mtproto_chat_look;

/* One colour of help.getPeerColors / getPeerProfileColors: its id, up to
   three RGB values (the light theme's), and the boost level a channel
   and a group need for it. */
typedef struct tg_mtproto_look_color {
    unsigned long id;
    unsigned long rgb[3];
    int rgb_count;
    unsigned long channel_level;
    unsigned long group_level;
} tg_mtproto_look_color;

typedef struct tg_mtproto_chat_settings {
    int full_known;      /* the full chat read as far as its auto-delete */
    int chat_known;      /* the chat itself found in the answer */
    int channel;         /* a supergroup or a channel; 0 a basic group */
    int broadcast;       /* a channel */
    int forum;
    int signatures;
    int signature_profiles;
    int can_set_username;
    int default_known;
    unsigned long default_rights; /* TG_MTPROTO_BAN_* taken from members */
    unsigned long slowmode_seconds;
    unsigned long ttl_period;
    int has_linked;      /* a channel's discussion group, a group's channel */
    unsigned long linked_hi;
    unsigned long linked_lo;
    int reactions_known;
    tg_reactions_allowed reactions;
    char username[40];
    tg_mtproto_chat_look look; /* 1.0 step 6 */
#if defined(TG_GUI_DEVICES_APART)
    int stats; /* this account may see its statistics... */
    unsigned long stats_dc; /* ...at this data centre, 0 = its own */
    int creator;            /* it is this account's */
    unsigned long my_rights; /* TG_MTPROTO_ADMIN_*, 0 = no admin */
    int closed;          /* nothing may be saved or forwarded */
    int join_to_send;    /* only members write */
    int join_request;    /* who comes in is approved first */
    int gigagroup;       /* only its admins write */
    int has_location;
    int hidden_history;  /* what was before stays hidden to who joins */
    int hidden_members;
    int lists_members;   /* the list may be asked for */
    int antispam;
    unsigned long members; /* 0 = not said */
    unsigned long send_as[3]; /* whose name the messages take: a peer and
                                 its id, 0 = not said */
#endif
} tg_mtproto_chat_settings;

#if defined(TG_GUI_DEVICES_APART)
/* The custom emoji met so far. In a text one is the character
   TG_MTPROTO_OWN_EMOJI_CP + its slot. _slot finds or makes it, alt (UTF-8,
   alt_len bytes, 0 = not known) the plain emoji it stands for; -1 = there is
   no room for more. The other gives that emoji and the document's number, 0
   for no such slot. */
#define TG_MTPROTO_OWN_EMOJI_CP 0xF0000UL
#define TG_MTPROTO_OWN_EMOJI_MAX 480
int tg_mtproto_own_emoji_slot(unsigned long id_hi, unsigned long id_lo,
                              const char *alt, unsigned long alt_len);
const char *tg_mtproto_own_emoji(int slot, unsigned long *id_hi,
                                 unsigned long *id_lo);
#endif
/* 1.0 step 6: a supergroup's or channel's look changed. color: the name's
   (profile 0) or the profile's colour, has_color 0 = the default again,
   with a pattern of custom emoji or not; status: a custom emoji, or none;
   wallpaper: how 1 a plain RGB colour, 2 a picture uploaded with
   upload_wallpaper (wp = id and access hash, read back by
   parse_uploaded_wallpaper), 0 none; pack: the group's emoji (emoji 1)
   or sticker pack by its short name or its id and hash (set), else none. look_list asks for the
   name colours (0), the profile colours (1), the default channel emoji
   statuses (2) or the account's emoji packs (3, a messages.AllStickers
   as getAllStickers gives). */
tg_mtproto_tl_status tg_mtproto_build_channel_color(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int profile, int has_color,
    unsigned long color, int has_emoji, unsigned long emoji_hi,
    unsigned long emoji_lo);
tg_mtproto_tl_status tg_mtproto_build_channel_status(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int has_doc,
    unsigned long doc_hi, unsigned long doc_lo);
tg_mtproto_tl_status tg_mtproto_build_chat_wallpaper(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, int how, unsigned long rgb,
    const unsigned long *wp);
tg_mtproto_tl_status tg_mtproto_build_upload_wallpaper(
    tg_mtproto_tl_writer *writer, unsigned long file_id_hi,
    unsigned long file_id_lo, unsigned long file_parts,
    const char *file_name, const char *mime);
int tg_mtproto_parse_uploaded_wallpaper(const unsigned char *body,
                                        unsigned long body_length,
                                        unsigned long *wp);
tg_mtproto_tl_status tg_mtproto_build_channel_pack(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int emoji,
    const char *short_name, const unsigned long *set);
tg_mtproto_tl_status tg_mtproto_build_look_list(tg_mtproto_tl_writer *writer,
                                                int which);
tg_mtproto_tl_status tg_mtproto_build_custom_emoji_docs(
    tg_mtproto_tl_writer *writer, const unsigned long *ids, int count);
/* the colours offered (hidden ones left out), at most max: how many, -1
   for no such answer */
int tg_mtproto_parse_look_colors(const unsigned char *body,
                                 unsigned long body_length,
                                 tg_mtproto_look_color *out, int max);
/* the plain statuses' custom emoji, two words each in ids: how many */
int tg_mtproto_parse_emoji_statuses(const unsigned char *body,
                                    unsigned long body_length,
                                    unsigned long *ids, int max);
/* the custom emoji of an emojiList (a colour's patterns), two words each
   in ids: how many, 0 not modified, -1 for no such answer */
int tg_mtproto_parse_emoji_list(const unsigned char *body,
                                unsigned long body_length,
                                unsigned long *ids, int max);
/* the alt text (UTF-8) of each of count custom emoji, rows of alt_size:
   how many found */
int tg_mtproto_parse_custom_emoji_alts(const unsigned char *body,
                                       unsigned long body_length,
                                       const unsigned long *ids, int count,
                                       char *alt, unsigned long alt_size);

/* 0.9 step 5: an invite link of this account's, as Telegram describes it */
typedef struct tg_mtproto_invite {
    char link[80];
    char title[48];
    unsigned long admin_hi, admin_lo;
    unsigned long date, expire_date, usage_limit, usage, requested;
    int revoked, permanent, request_needed, paid;
} tg_mtproto_invite;

tg_mtproto_tl_status tg_mtproto_build_chat_invites(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, int revoked, unsigned long limit);
tg_mtproto_tl_status tg_mtproto_build_chat_invite_new(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long expire_date,
    unsigned long usage_limit, int request_needed);
tg_mtproto_tl_status tg_mtproto_build_chat_invite_revoke(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, const char *link);
tg_mtproto_tl_status tg_mtproto_build_join_requests(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long limit);
/* user 0/0: all the requests at once */
tg_mtproto_tl_status tg_mtproto_build_join_answer(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long user_hi, unsigned long user_lo,
    unsigned long user_hash_hi, unsigned long user_hash_lo, int approved);
#if defined(TG_GUI_DEVICES_APART)
/* What an admin does to who wrote a message of the supergroup or channel
   peer (id and hash), named by that message: no hash of theirs is needed,
   but the message has to be there still. */
#define TG_MTPROTO_MODERATE_SPAM 0 /* the message reported */
#define TG_MTPROTO_MODERATE_BAN 1  /* out, for ever */
#define TG_MTPROTO_MODERATE_ALL 2  /* all they wrote deleted, in parts */
tg_mtproto_tl_status tg_mtproto_build_moderate(
    tg_mtproto_tl_writer *writer, int what, const unsigned long peer[4],
    unsigned long message_id, unsigned long user_hi, unsigned long user_lo);
/* What is asked of the links of an admin: id and hash (4 of them), 0/0 =
   this account. LIST, REVOKED and DELETE_ALL are of an admin, DELETE and
   JOINED of a link, ADMINS of none. */
#define TG_MTPROTO_LINKS_LIST 0
#define TG_MTPROTO_LINKS_REVOKED 1
#define TG_MTPROTO_LINKS_DELETE_ALL 2 /* those revoked */
#define TG_MTPROTO_LINKS_DELETE 3     /* one of them */
#define TG_MTPROTO_LINKS_JOINED 4     /* who came in with it */
#define TG_MTPROTO_LINKS_ADMINS 5     /* who has any */
tg_mtproto_tl_status tg_mtproto_build_links(
    tg_mtproto_tl_writer *writer, int what, unsigned long peer_constructor,
    const unsigned long peer[4], const unsigned long admin[4],
    const char *link, unsigned long limit);
/* The link changed, or with `link` 0 a new one: its name (0 = left as it
   is, and with `name_only` nothing else is said), until when it works (0 =
   for ever), for how many (0 = all), and whether they ask first. */
tg_mtproto_tl_status tg_mtproto_build_link_save(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    const unsigned long peer[4], const char *link, const char *name_utf8,
    int name_only, unsigned long expire_date, unsigned long usage_limit,
    int request_needed);
typedef struct tg_mtproto_link_admin {
    unsigned long id[4]; /* and the access hash */
    unsigned long links;
    unsigned long revoked;
    int is_self;
    char name[64]; /* UTF-8 */
} tg_mtproto_link_admin;
int tg_mtproto_parse_link_admins(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long body_length,
                                 tg_mtproto_link_admin *out, int max);
#endif
int tg_mtproto_parse_chat_invites(unsigned long constructor,
                                  const unsigned char *body,
                                  unsigned long body_length,
                                  tg_mtproto_invite *out, int max,
                                  unsigned long *total);

/* 1.0 step 5: communities (layer 236). A community gathers groups,
   channels and bots under one name; it has no messages of its own. Read
   from communities.getJoinedCommunities (which ones, their names, whether
   the chat list gathers them in one row) and from channels.getFullChannel
   on the community (its chats). */
#define TG_MTPROTO_COMMUNITY_TITLE_MAX 64
#define TG_MTPROTO_COMMUNITY_PEERS_MAX 24
typedef struct tg_mtproto_community_peer {
    unsigned long peer_constructor; /* TG_MTPROTO_PEER_*_CONSTRUCTOR */
    unsigned long id_hi, id_lo;
    unsigned long access_hash_hi, access_hash_lo;
    int has_access_hash;
    int visible;  /* listed to every member (0: to its own members only) */
    int can_view; /* its messages can be read without joining it */
    int joined;   /* this account is in it */
    int is_bot;
    char title[TG_MTPROTO_COMMUNITY_TITLE_MAX];
} tg_mtproto_community_peer;
typedef struct tg_mtproto_community {
    unsigned long id_hi, id_lo;
    unsigned long access_hash_hi, access_hash_lo;
    int has_access_hash;
    int creator;    /* this account made it */
    int left;       /* not (any more) a member */
    int min;        /* a min object: its flags say little */
    int collapsed;  /* the chat list shows it as one row */
    int can_manage; /* the owner, or an admin with manage_linked_peers */
#if defined(TG_GUI_DEVICES_APART)
    int can_change; /* the owner, or an admin with change_info */
    int adds_closed; /* a member's chat waits for an admin */
#endif
    char title[TG_MTPROTO_COMMUNITY_TITLE_MAX];
    /* from communityFull: */
    int full_known;
    unsigned long mute_until;
    /* chats asking to join it (to its admins only; not kept in the file) */
    unsigned long requests_pending;
    int peer_count;
    tg_mtproto_community_peer peers[TG_MTPROTO_COMMUNITY_PEERS_MAX];
} tg_mtproto_community;
/* Every community object in a body (messages.chats, Updates, a full
   chat), once each, the members' and the others': how many, at most max. */
#define TG_MTPROTO_BAN_LINKED_PEERS (1UL << 28) /* manage_linked_peers */
int tg_mtproto_parse_communities(const unsigned char *body,
                                 unsigned long body_length,
                                 tg_mtproto_community *out, int max);
/* communityFull of c (by its id) in a messages.chatFull: its chats into
   c->peers, with their names, hashes and whether this account is in them
   from the chats and users of the answer. 0 = read, 1 = none for c. */
int tg_mtproto_parse_community_full(const unsigned char *body,
                                    unsigned long body_length,
                                    tg_mtproto_community *c);
tg_mtproto_tl_status tg_mtproto_build_get_joined_communities(
    tg_mtproto_tl_writer *writer);
/* communities.toggleCommunityCollapsedInDialogs: one row (1) or its chats
   apart (0) */
tg_mtproto_tl_status tg_mtproto_build_community_collapse(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int collapsed);
/* 1.0 step 5, its admins: communities.togglePeerLink, a chat shown to
   every member (TG_MTPROTO_COMMUNITY_LINK_VISIBLE, which also adds one),
   to its own members only (HIDDEN) or out of the community (DELETED) */
#define TG_MTPROTO_COMMUNITY_LINK_VISIBLE 1
#define TG_MTPROTO_COMMUNITY_LINK_HIDDEN 2
#define TG_MTPROTO_COMMUNITY_LINK_DELETED 4
tg_mtproto_tl_status tg_mtproto_build_community_link(
    tg_mtproto_tl_writer *writer, const tg_mtproto_community *c,
    unsigned long peer_constructor, unsigned long peer_hi,
    unsigned long peer_lo, unsigned long peer_hash_hi,
    unsigned long peer_hash_lo, int has_hash, int how);
/* communities.create: a community made around a group or channel this
   account runs, its title (and about, "" for none) UTF-8 */
tg_mtproto_tl_status tg_mtproto_build_community_create(
    tg_mtproto_tl_writer *writer, const char *title, const char *about,
    unsigned long peer_constructor, unsigned long peer_hi,
    unsigned long peer_lo, unsigned long peer_hash_hi,
    unsigned long peer_hash_lo, int has_hash);
/* communities.getPeerLinkRequests, the first page */
tg_mtproto_tl_status tg_mtproto_build_community_requests(
    tg_mtproto_tl_writer *writer, const tg_mtproto_community *c,
    unsigned long limit);
/* communities.togglePeerLinkRequestApproval, or for every request with
   peer_constructor 0 (toggleAllPeerLinkRequestApproval) */
tg_mtproto_tl_status tg_mtproto_build_community_request_answer(
    tg_mtproto_tl_writer *writer, const tg_mtproto_community *c,
    unsigned long peer_constructor, unsigned long peer_hi,
    unsigned long peer_lo, unsigned long peer_hash_hi,
    unsigned long peer_hash_lo, int has_hash, int reject);
/* communities.toggleParticipantBanned: a person out of every chat of the
   community, or let back */
tg_mtproto_tl_status tg_mtproto_build_community_ban(
    tg_mtproto_tl_writer *writer, const tg_mtproto_community *c,
    unsigned long user_hi, unsigned long user_lo, unsigned long hash_hi,
    unsigned long hash_lo, int unban);
/* channels.joinChannel: into a public or a community's channel or group.
   Telegram answers messages.chatInviteJoinResultOk, or the WebView form
   when a bot must let the person in first: nobody has joined then. */
#define TG_MTPROTO_JOIN_RESULT_WEB_VIEW 0x61ca29d3UL
tg_mtproto_tl_status tg_mtproto_build_channels_join(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo);
/* communities.peerLinkRequests: the chats asking to join, at most max,
   with their names and hashes (visible = asked to be shown to every
   member). How many, -1 for no such answer; total gets Telegram's
   count. */
int tg_mtproto_parse_community_requests(const unsigned char *body,
                                        unsigned long body_length,
                                        tg_mtproto_community_peer *out,
                                        int max, unsigned long *total);

/* 0.9 step 6: one event of a supergroup's or channel's admin log
   (channels.getAdminLog), what the window needs to tell it in a line. */
#define TG_MTPROTO_ADMIN_LOG_MAX 15
#define TG_MTPROTO_ADMIN_NAMES_MAX 32
typedef struct tg_mtproto_admin_event {
    unsigned long id_hi, id_lo;
    unsigned long date;
    unsigned long actor_hi, actor_lo;   /* who did it */
    unsigned long target_hi, target_lo; /* the member it was done to */
    unsigned long action;    /* channelAdminLogEventAction* constructor */
    long before, after;      /* numbers: slow mode, auto-delete, roles */
    int on;                  /* a Bool's new value, a pin or a topic pinned */
    char text[72];           /* a name, link, title or message: UTF-8 */
} tg_mtproto_admin_event;
typedef struct tg_mtproto_admin_name {
    unsigned long id_hi, id_lo;
    char name[48];           /* UTF-8, first and last name */
} tg_mtproto_admin_name;
typedef struct tg_mtproto_admin_log {
    tg_mtproto_admin_event events[TG_MTPROTO_ADMIN_LOG_MAX];
    int count;
    int partial;             /* an event this reader cannot walk ended it */
    unsigned long stop_hi, stop_lo; /* that event's id, to go past it */
    tg_mtproto_admin_name names[TG_MTPROTO_ADMIN_NAMES_MAX];
    int names_count;
} tg_mtproto_admin_log;
/* channelAdminLogEventsFilter flags; 0 = every event. */
tg_mtproto_tl_status tg_mtproto_build_admin_log(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, const char *query_utf8,
    unsigned long filter, unsigned long max_id_hi, unsigned long max_id_lo,
    unsigned long limit);
/* 1 read (maybe partial), 0 not an admin log, -1 broken */
int tg_mtproto_parse_admin_log(unsigned long constructor,
                               const unsigned char *body,
                               unsigned long body_length,
                               tg_mtproto_admin_log *out);

/* 0.9 step 7: a new channel (broadcast) or supergroup; one person into a
   group or channel; whether the answer says they were not added (1), were
   (0), or cannot tell (-1). */
tg_mtproto_tl_status tg_mtproto_build_create_channel(
    tg_mtproto_tl_writer *writer, int broadcast, const char *title_utf8,
    const char *about_utf8);
tg_mtproto_tl_status tg_mtproto_build_add_member(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long user_id_hi, unsigned long user_id_lo,
    unsigned long user_hash_hi, unsigned long user_hash_lo);
int tg_mtproto_invited_missing(unsigned long constructor,
                               const unsigned char *body,
                               unsigned long body_length);

/* 0.9 step 8: who may see or do what (account.getPrivacy/setPrivacy),
   after how long an unused account goes, the blocked list, the websites
   this account logged in to. */
#define TG_MTPROTO_PRIVACY_ALL 0
#define TG_MTPROTO_PRIVACY_CONTACTS 1
#define TG_MTPROTO_PRIVACY_NOBODY 2
#define TG_MTPROTO_PRIVACY_CLOSE 3
#define TG_MTPROTO_PRIVACY_PEOPLE_MAX 24
#define TG_MTPROTO_PRIVACY_CHATS_MAX 8
typedef struct tg_mtproto_privacy_person {
    unsigned long id_hi, id_lo;
    unsigned long hash_hi, hash_lo; /* a person's, from the users after */
} tg_mtproto_privacy_person;
typedef struct tg_mtproto_privacy {
    int base;  /* TG_MTPROTO_PRIVACY_* */
    int extra; /* 1 Premium users, 2 bots let in, 4 bots kept out */
    tg_mtproto_privacy_person allow[TG_MTPROTO_PRIVACY_PEOPLE_MAX];
    tg_mtproto_privacy_person deny[TG_MTPROTO_PRIVACY_PEOPLE_MAX];
    tg_mtproto_privacy_person allow_chats[TG_MTPROTO_PRIVACY_CHATS_MAX];
    tg_mtproto_privacy_person deny_chats[TG_MTPROTO_PRIVACY_CHATS_MAX];
    int allow_count, deny_count, allow_chat_count, deny_chat_count;
    int partial; /* more people than fit: not to be written back */
} tg_mtproto_privacy;
typedef struct tg_mtproto_blocked_peer {
    unsigned long peer_constructor;
    unsigned long id_hi, id_lo;
    unsigned long date;
} tg_mtproto_blocked_peer;
typedef struct tg_mtproto_web_site {
    unsigned long hash_hi, hash_lo;
    unsigned long date_active;
    char domain[64];
    char browser[40];
    char platform[40];
    char region[40];
} tg_mtproto_web_site;
tg_mtproto_tl_status tg_mtproto_build_get_privacy(tg_mtproto_tl_writer *writer,
                                                  unsigned long key);
tg_mtproto_tl_status tg_mtproto_build_set_privacy(
    tg_mtproto_tl_writer *writer, unsigned long key,
    const tg_mtproto_privacy *p);
int tg_mtproto_parse_privacy(unsigned long constructor,
                             const unsigned char *body,
                             unsigned long body_length, tg_mtproto_privacy *p);
tg_mtproto_tl_status tg_mtproto_build_account_ttl(tg_mtproto_tl_writer *writer,
                                                  unsigned long days);
#if defined(TG_GUI_DEVICES_APART)
/* What the account has besides: auto-delete of new chats (set 0 asks), the
   people Telegram suggests, what it keeps for payments, and the channels a
   profile may show. */
tg_mtproto_tl_status tg_mtproto_build_default_history_ttl(
    tg_mtproto_tl_writer *writer, int set, unsigned long period);
long tg_mtproto_parse_default_history_ttl(unsigned long constructor,
                                          const unsigned char *body,
                                          unsigned long body_length);
tg_mtproto_tl_status tg_mtproto_build_get_top_peers(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_top_peers_on(unsigned long constructor);
#if defined(TG_GUI_DEVICES_APART)
/* A style a text can be rewritten in: one of Telegram's (`tone`) or one that
   was made or saved (`id`, `hash`). */
#define TG_MTPROTO_TONES 24

typedef struct tg_mtproto_tone {
    char tone[32]; /* "" = it has an id */
    unsigned long id[2];
    unsigned long hash[2];
    char title[64]; /* UTF-8 */
} tg_mtproto_tone;

tg_mtproto_tl_status tg_mtproto_build_get_tones(tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_tones(unsigned long constructor,
                           const unsigned char *body, unsigned long length,
                           tg_mtproto_tone *out, int max);
/* messages.composeMessageWithAI for a text and the styles set for it: its
   mistakes corrected, with emoji, or in a style (0 = none). Its answer is
   given to got() as the window's text, styles and all. */
tg_mtproto_tl_status tg_mtproto_build_rewrite(tg_mtproto_tl_writer *writer,
                                              const char *text, int fix,
                                              int emoji,
                                              const tg_mtproto_tone *tone);
int tg_mtproto_parse_rewrite(unsigned long constructor,
                             const unsigned char *body,
                             unsigned long length,
                             void (*got)(int k, const char *utf8));
/* A long message in few words, in the language `to_lang`. */
tg_mtproto_tl_status tg_mtproto_build_summary(tg_mtproto_tl_writer *writer,
                                              const unsigned long peer[5],
                                              int has_access_hash,
                                              unsigned long message_id,
                                              const char *to_lang);
int tg_mtproto_parse_summary(unsigned long constructor,
                             const unsigned char *body, unsigned long length,
                             char *out, unsigned long size);
/* In whose name this account may write in a supergroup: its own, the
   group's, one of its channels' (premium = not without it). _parse: how
   many, the names found in the answer (UTF-8, cut); -1 = another answer.
   save: as whom it writes there from now on. */
#define TG_MTPROTO_SENDERS 16
typedef struct tg_mtproto_sender {
    unsigned long peer[5]; /* its constructor, id and access hash */
    int premium;
    char title[128];
} tg_mtproto_sender;

tg_mtproto_tl_status tg_mtproto_build_get_senders(
    tg_mtproto_tl_writer *writer, const unsigned long peer[5]);
tg_mtproto_tl_status tg_mtproto_build_save_sender(
    tg_mtproto_tl_writer *writer, const unsigned long peer[5],
    const unsigned long as[5]);
int tg_mtproto_parse_senders(unsigned long constructor,
                             const unsigned char *body, unsigned long length,
                             tg_mtproto_sender *out, int max,
                             tg_mtproto_peer_cache *known);
/* A gift of Telegram Premium behind a link, and that link used (Updates).
   from and to: a peer and its id, 0 = not said. */
typedef struct tg_mtproto_gift_code {
    unsigned long from[3];
    unsigned long to[3];
    unsigned long date;
    unsigned long days;
    unsigned long used; /* when, 0 = not yet */
} tg_mtproto_gift_code;

/* How far the boosts have brought a channel or a supergroup. */
typedef struct tg_mtproto_boosts {
    unsigned long level;
    unsigned long count;
    unsigned long next; /* boosts the next level takes, 0 = there is none */
    int own;            /* this account's */
    char url[96];       /* the link to boost it */
} tg_mtproto_boosts;
/* One of the boosts this account may give. */
typedef struct tg_mtproto_boost_slot {
    unsigned long slot;
    unsigned long peer[3]; /* who has it, 0 = no one */
    unsigned long locked;  /* until then it stays there, 0 = it does not */
} tg_mtproto_boost_slot;
#define TG_MTPROTO_BOOST_SLOTS_MAX 32
tg_mtproto_tl_status tg_mtproto_build_boosts(tg_mtproto_tl_writer *writer,
                                             const unsigned long peer[5]);
int tg_mtproto_parse_boosts(unsigned long constructor,
                            const unsigned char *body, unsigned long length,
                            tg_mtproto_boosts *out);
tg_mtproto_tl_status tg_mtproto_build_my_boosts(tg_mtproto_tl_writer *writer);
/* How many, the first `max` of them in out; -1 = another answer. */
int tg_mtproto_parse_my_boosts(unsigned long constructor,
                               const unsigned char *body,
                               unsigned long length,
                               tg_mtproto_boost_slot *out, int max);
/* That one goes to the peer, wherever it was: it answers as my_boosts. */
tg_mtproto_tl_status tg_mtproto_build_boost(tg_mtproto_tl_writer *writer,
                                            const unsigned long peer[5],
                                            unsigned long slot);
tg_mtproto_tl_status tg_mtproto_build_gift_code(tg_mtproto_tl_writer *writer,
                                                const char *slug, int use);
int tg_mtproto_parse_gift_code(unsigned long constructor,
                               const unsigned char *body,
                               unsigned long length,
                               tg_mtproto_gift_code *out);
/* All the pinned messages of a chat (its constructor, id and access hash),
   or of a topic of it, are no more. */
tg_mtproto_tl_status tg_mtproto_build_unpin_all(tg_mtproto_tl_writer *writer,
                                                const unsigned long peer[5],
                                                int has_access_hash,
                                                unsigned long topic_id);
/* The people written to most, the first `most` of them: the request, and
   their ids out of the answer; how many, -1 = it is no such answer. */
tg_mtproto_tl_status tg_mtproto_build_often(tg_mtproto_tl_writer *writer,
                                            unsigned long most);
int tg_mtproto_parse_often(unsigned long constructor,
                           const unsigned char *body,
                           unsigned long body_length,
                           unsigned long (*ids)[2], int most);
#endif
tg_mtproto_tl_status tg_mtproto_build_toggle_top_peers(
    tg_mtproto_tl_writer *writer, int on);
/* Who may write, what stays in the archive, when what was read is told. */
#define TG_MTPROTO_GLOBAL_ARCHIVE 1UL     /* new chats go there, muted */
#define TG_MTPROTO_GLOBAL_KEEP_UNMUTED 2UL
#define TG_MTPROTO_GLOBAL_KEEP_FOLDERS 4UL
#define TG_MTPROTO_GLOBAL_HIDE_READ 8UL
#define TG_MTPROTO_GLOBAL_PREMIUM 16UL    /* contacts and Premium write */
#define TG_MTPROTO_GLOBAL_STARS 32UL      /* the others pay */
#define TG_MTPROTO_GLOBAL_GIFTS 64UL
typedef struct tg_mtproto_global_privacy {
    unsigned long flags; /* all there are, those not used here too */
    unsigned long stars_hi;
    unsigned long stars_lo;
    unsigned long gifts; /* disallowedGiftsSettings' own */
} tg_mtproto_global_privacy;
/* set 0 asks; a change is answered with all of them. 1 = read, -1 = not. */
tg_mtproto_tl_status tg_mtproto_build_global_privacy(
    tg_mtproto_tl_writer *writer, const tg_mtproto_global_privacy *set);
int tg_mtproto_parse_global_privacy(unsigned long constructor,
                                    const unsigned char *body,
                                    unsigned long body_length,
                                    tg_mtproto_global_privacy *out);
/* Three it keeps apart from those. */
#define TG_MTPROTO_SETTING_JOINED 0   /* a contact is new here: told, 1 */
#define TG_MTPROTO_SETTING_ADULT 1    /* + 1 shown, + 2 it may be changed */
#define TG_MTPROTO_SETTING_SESSIONS 2 /* days a session lives unused */
/* `value` under 0 asks; the days come with the sessions, not by
   themselves. */
tg_mtproto_tl_status tg_mtproto_build_account_setting(
    tg_mtproto_tl_writer *writer, int what, long value);
long tg_mtproto_parse_account_setting(int what, unsigned long constructor,
                                      const unsigned char *body,
                                      unsigned long body_length);
/* The account's own photo: the newest one asked for, its head read (1; 0 =
   there is none, -1 = not that), and it deleted. */
typedef struct tg_mtproto_own_photo {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long hash_hi;
    unsigned long hash_lo;
    unsigned long reference_len;
    unsigned char reference[TG_MTPROTO_FILE_REF_MAX];
} tg_mtproto_own_photo;
tg_mtproto_tl_status tg_mtproto_build_own_photo(tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_own_photo(unsigned long constructor,
                               const unsigned char *body,
                               unsigned long body_length,
                               tg_mtproto_own_photo *out);
tg_mtproto_tl_status tg_mtproto_build_photo_delete(
    tg_mtproto_tl_writer *writer, const tg_mtproto_own_photo *photo);
/* The emoji beside the account's own name, has_doc 0 = none; until 0 = it
   stays. */
tg_mtproto_tl_status tg_mtproto_build_own_status(
    tg_mtproto_tl_writer *writer, int has_doc, unsigned long doc_hi,
    unsigned long doc_lo, unsigned long until);
/* What Telegram allows its clients: 1 = `key` is there and true, 0 = not,
   -1 = it cannot be read. */
tg_mtproto_tl_status tg_mtproto_build_app_config(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_app_config_on(unsigned long constructor,
                             const unsigned char *body,
                             unsigned long body_length, const char *key);
tg_mtproto_tl_status tg_mtproto_build_clear_saved_info(
    tg_mtproto_tl_writer *writer, int credentials, int info);
tg_mtproto_tl_status tg_mtproto_build_personal_channels(
    tg_mtproto_tl_writer *writer);
/* The public posts with a hashtag, its word alone; peer 0 for the first
   page. */
tg_mtproto_tl_status tg_mtproto_build_channels_search_posts(
    tg_mtproto_tl_writer *writer, const char *tag_utf8, unsigned long limit,
    unsigned long offset_rate, const tg_mtproto_peer_cache_entry *peer,
    unsigned long offset_id);
/* The chats of a kind (1 people, 2 groups, 3 channels) with notice settings
   of their own; how many there are, those that fit in out. And one of them
   made to follow the general settings again. */
typedef struct tg_mtproto_notify_exception {
    unsigned long peer_constructor;
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long mute_until; /* 0 = not muted */
} tg_mtproto_notify_exception;
tg_mtproto_tl_status tg_mtproto_build_get_notify_exceptions(
    tg_mtproto_tl_writer *writer, int kind);
int tg_mtproto_parse_notify_exceptions(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length,
                                       tg_mtproto_notify_exception *out,
                                       int max);
tg_mtproto_tl_status tg_mtproto_build_notify_follow(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, int has_hash);
/* A group or channel given to another; a 0: only asks whether it could. */
tg_mtproto_tl_status tg_mtproto_build_edit_chat_creator(
    tg_mtproto_tl_writer *writer, const tg_mtproto_peer_cache_entry *peer,
    const tg_mtproto_peer_cache_entry *user, unsigned long srp_id_hi,
    unsigned long srp_id_lo, const unsigned char *a, unsigned long a_length,
    const unsigned char *m1);
/* A report to the moderators, and what Telegram answers: reasons to choose
   from, a comment to add (to item[0]), or that it is done. */
#define TG_MTPROTO_REPORT_OPTIONS 16
#define TG_MTPROTO_REPORT_CHOOSE 1
#define TG_MTPROTO_REPORT_COMMENT 2
#define TG_MTPROTO_REPORT_DONE 3
typedef struct tg_mtproto_report_option {
    char text[96]; /* UTF-8 */
    unsigned char option[64];
    unsigned long length;
} tg_mtproto_report_option;
typedef struct tg_mtproto_report_result {
    int kind;
    int optional; /* the comment */
    int count;
    char title[96];
    tg_mtproto_report_option item[TG_MTPROTO_REPORT_OPTIONS];
} tg_mtproto_report_result;
tg_mtproto_tl_status tg_mtproto_build_report(
    tg_mtproto_tl_writer *writer, const tg_mtproto_peer_cache_entry *peer,
    unsigned long id, const unsigned char *option, unsigned long option_length,
    const char *comment_utf8);
int tg_mtproto_parse_report_result(unsigned long constructor,
                                   const unsigned char *body,
                                   unsigned long body_length,
                                   tg_mtproto_report_result *out);
#endif
tg_mtproto_tl_status tg_mtproto_build_get_blocked(tg_mtproto_tl_writer *writer,
                                                  unsigned long offset,
                                                  unsigned long limit);
int tg_mtproto_parse_blocked(unsigned long constructor,
                             const unsigned char *body,
                             unsigned long body_length,
                             tg_mtproto_blocked_peer *out, int max,
                             unsigned long *total);
tg_mtproto_tl_status tg_mtproto_build_web_authorizations(
    tg_mtproto_tl_writer *writer, int reset, int all, unsigned long hash_hi,
    unsigned long hash_lo);
int tg_mtproto_parse_web_authorizations(unsigned long constructor,
                                        const unsigned char *body,
                                        unsigned long body_length,
                                        tg_mtproto_web_site *out, int max);

/* 0.9 step 9: the two-step password. What account.password says beyond
   the login summary: the hint, a recovery email waiting for its code, a
   reset asked for, and the algorithm a NEW password is made with. */
typedef struct tg_mtproto_password_more {
    int has_password;
    int has_recovery;
    int current_known;            /* the current algorithm is one we know */
    unsigned long pending_reset_date;
    char hint[96];
    char email_pattern[64];       /* a recovery email waiting for its code */
    char login_email[64];         /* where the sign-in codes are mailed */
    unsigned long new_g;
    unsigned char new_salt1[TG_MTPROTO_PASSWORD_BYTES_MAX];
    unsigned long new_salt1_length;
    unsigned char new_salt2[TG_MTPROTO_PASSWORD_BYTES_MAX];
    unsigned long new_salt2_length;
    unsigned char new_p[TG_MTPROTO_PASSWORD_BYTES_MAX];
    unsigned long new_p_length;   /* 0: no algorithm we know for new ones */
} tg_mtproto_password_more;

/* account.password read whole. 1 = read, -1 = not understood. */
int tg_mtproto_parse_password_more(unsigned long constructor,
                                   const unsigned char *body,
                                   unsigned long length,
                                   tg_mtproto_password_more *out);
/* account.updatePasswordSettings. The current password's proof (srp_a 0:
   there is none yet, inputCheckPasswordEmpty); the new one's algorithm
   in algo (the salt1 already lengthened by the client) and v = g^x, or
   algo 0 to take the password away; hint; email to set a recovery
   address (0 leaves it as it is). algo 0 with an email changes only the
   recovery address. */
tg_mtproto_tl_status tg_mtproto_build_update_password(
    tg_mtproto_tl_writer *writer, unsigned long srp_id_hi,
    unsigned long srp_id_lo, const unsigned char *srp_a,
    unsigned long srp_a_length, const unsigned char *m1,
    const tg_mtproto_password_summary *algo, const unsigned char *v,
    unsigned long v_length, const char *hint, const char *email);
/* account.confirmPasswordEmail with the code mailed to the new address. */
tg_mtproto_tl_status tg_mtproto_build_confirm_password_email(
    tg_mtproto_tl_writer *writer, const char *code);

/* 0.9 step 10: one's own profile. What users.getFullUser(self) says
   beyond names and bio: the username, the birthday and the personal
   channel. The walk through userFull stops at a field too involved to
   step over (stories, a wallpaper, the business fields): then the
   birthday and the channel stay unknown. */
typedef struct tg_mtproto_profile_more {
    char username[40];
    int birthday_known;          /* the walk reached the birthday */
    int day, month, year;        /* day 0: none; year 0: not given */
    int channel_known;
    unsigned long channel_hi, channel_lo; /* 0: none */
    unsigned long channel_message;
#if defined(TG_GUI_DEVICES_APART)
    unsigned long id_hi, id_lo; /* one's own, for the picture */
#endif
} tg_mtproto_profile_more;
/* 1 = read (birthday_known says how far), -1 = not a userFull. */
/* 0.9 step 12: a bot's commands, from its full user (its bot_info): the
   number read, 0 none, -1 not read. Names without the "/", UTF-8. */
#if defined(TG_GUI_DEVICES_APART)
#define TG_MTPROTO_BOT_COMMANDS_MAX 100 /* all a bot may have */
#else
#define TG_MTPROTO_BOT_COMMANDS_MAX 16
#endif
typedef struct tg_mtproto_bot_commands {
    int count;
    char command[TG_MTPROTO_BOT_COMMANDS_MAX][33];
    char about[TG_MTPROTO_BOT_COMMANDS_MAX][96];
#if defined(TG_GUI_DEVICES_APART)
    /* what its button beside the composer opens: 0 = as Telegram pleases,
       1 = its commands, 2 = the web app at `url`, the button saying `text`
       (UTF-8) */
    int menu;
    char text[64];
    char url[512];
#endif
} tg_mtproto_bot_commands;
#if defined(TG_GUI_DEVICES_APART)
/* bots.getBotRecommendations: the bots like this one; and its answer,
   users.Users, 0 = it is none. */
tg_mtproto_tl_status tg_mtproto_build_bots_like(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo);
/* The channels like one, answered as messages.Chats. */
tg_mtproto_tl_status tg_mtproto_build_channels_like(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo);
int tg_mtproto_parse_users(unsigned long constructor,
                           const unsigned char *body, unsigned long length,
                           tg_mtproto_peer_cache *out);
/* A picture a person or a chat has or has had, and since when. */
typedef struct tg_mtproto_portrait {
    unsigned long date;
    tg_mtproto_photo_meta photo;
} tg_mtproto_portrait;
/* photos.getUserPhotos: theirs from number `offset` on, the newest first;
   the answer into out[], how many, -1 = it is none; *total is how many
   there are in all. */
tg_mtproto_tl_status tg_mtproto_build_user_photos(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, unsigned long offset,
    unsigned long limit);
int tg_mtproto_parse_user_photos(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long length,
                                 tg_mtproto_portrait *out, int max,
                                 unsigned long *total);
/* photos.uploadContactProfilePhoto: the parts of a file (0 = none: back to
   their own picture) as the one only this account sees of a person, or
   suggested to them. photos.updateProfilePhoto: a photo as one's own. */
tg_mtproto_tl_status tg_mtproto_build_contact_photo(
    tg_mtproto_tl_writer *writer, const unsigned long user[4], int suggest,
    const unsigned long file_id[2], unsigned long file_parts,
    const char *file_name);
tg_mtproto_tl_status tg_mtproto_build_take_photo(
    tg_mtproto_tl_writer *writer, const tg_mtproto_photo_meta *photo);
/* The same of a chat, from tg_mtproto_build_chat_photo_history's answer. */
int tg_mtproto_parse_chat_photos(const unsigned char *body,
                                 unsigned long length,
                                 tg_mtproto_portrait *out, int max);
/* What Telegram tells of a chat with somebody not known (peerSettings): the
   buttons to offer, and when the account was made (month 0 = not told), the
   country of its number ("IT", "" = not told), when its name and its picture
   last changed (0 = not told). */
#define TG_MTPROTO_ASK_REPORT 1UL
#define TG_MTPROTO_ASK_ADD 2UL
#define TG_MTPROTO_ASK_BLOCK 4UL
#define TG_MTPROTO_ASK_SHARE 8UL
#define TG_MTPROTO_ASK_ARCHIVED 0x80UL  /* Telegram put it in the archive */
#define TG_MTPROTO_ASK_SPAM 0x200000UL /* and holds it for spam */
#define TG_MTPROTO_ASKS (TG_MTPROTO_ASK_REPORT | TG_MTPROTO_ASK_ADD | \
                         TG_MTPROTO_ASK_BLOCK | TG_MTPROTO_ASK_SHARE | \
                         TG_MTPROTO_ASK_ARCHIVED | TG_MTPROTO_ASK_SPAM)
typedef struct tg_mtproto_peer_settings {
    unsigned long ask;
    int month;
    int year;
    char country[4];
    unsigned long name_date;
    unsigned long photo_date;
} tg_mtproto_peer_settings;
int tg_mtproto_parse_peer_settings(unsigned long constructor,
                                   const unsigned char *body,
                                   unsigned long length,
                                   tg_mtproto_peer_settings *out);
/* The requests that say only which chat: its settings, the strip with the
   buttons taken away, spam, no spam; and (a person) one's number shown. */
#define TG_MTPROTO_CALL_SETTINGS 0
#define TG_MTPROTO_CALL_HIDE 1
#define TG_MTPROTO_CALL_SPAM 2
#define TG_MTPROTO_CALL_NOT_SPAM 3
#define TG_MTPROTO_CALL_SHARE 4
tg_mtproto_tl_status tg_mtproto_build_peer_call(
    tg_mtproto_tl_writer *writer, int call, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo);
/* contacts.importContacts of one number (UTF-8 names); and its answer: 1 =
   whose it is, in id[2] and alone in *out, 0 = nobody's on Telegram, 2 =
   to be asked again later, -1 = no such answer. */
tg_mtproto_tl_status tg_mtproto_build_import_contact(
    tg_mtproto_tl_writer *writer, const char *phone, const char *first,
    const char *last);
int tg_mtproto_parse_imported_contact(unsigned long constructor,
                                      const unsigned char *body,
                                      unsigned long length, unsigned long *id,
                                      tg_mtproto_peer_cache *out);
#endif
int tg_mtproto_parse_user_full_bot_commands(unsigned long constructor,
                                            const unsigned char *body,
                                            unsigned long length,
                                            tg_mtproto_bot_commands *out);
int tg_mtproto_parse_own_more(unsigned long constructor,
                              const unsigned char *body, unsigned long length,
                              tg_mtproto_profile_more *out);
/* What a person's or a chat's own page says of them, from users.userFull
   or messages.chatFull (`constructor`, `body` after it): UTF-8 texts, ""
   when there is none. 1 = read, 0 = neither of the two. */
#if defined(TG_GUI_DEVICES_APART)
struct tg_mtproto_wallpaper;
#define TG_MTPROTO_THEME_MAX 32
#endif
typedef struct tg_mtproto_page {
    int person;              /* contact and blocked are theirs */
    int contact;
    int blocked;
    int common_known;        /* the walk came that far */
    unsigned long common;    /* the groups in common */
    int broadcast;           /* a channel only its admins write in */
    int members_known;       /* a group or a channel */
    unsigned long members;
    unsigned long online;    /* 0: not told */
    int members_listed;      /* this account may ask who they are */
#if defined(TG_GUI_DEVICES_APART)
    int stories;             /* some were left on the page */
    tg_mtproto_portrait photo; /* the picture shown, has_photo 0 = none */
    int given;               /* and this account has given it to them */
    int more_known;          /* a person: the walk came to the note */
    unsigned long ttl;       /* new messages go after so long, 0 = stay */
    int day;                 /* the birthday, 0 = not told */
    int month;
    int year;                /* 0 = not told */
    unsigned long channel_hi; /* the personal channel, 0, 0 = none */
    unsigned long channel_lo;
    int open_now;            /* of the hours below */
    int hours;               /* how many times it opens in a week */
    unsigned short open[28][2]; /* from and to, minutes from Monday */
    char zone[40];           /* whose clock they are of */
    char place[256];
    int point;               /* where that is, in millionths of a degree */
    long lat;
    long lon;
    char note[520];
    char also[128];          /* the other user names, "@one, @two" */
    unsigned long gifts;     /* those a person shows; of a channel it is */
    int gifts_may;           /* only told that there may be some */
    char song[TG_MTPROTO_DOC_SONG_MAX]; /* the first of the music on it, or
                                its file's name; "" = none */
    int look_known;          /* a person: the walk came to the wallpaper, */
    int paper_theirs;        /* which they have set for both */
    char theme[TG_MTPROTO_THEME_MAX]; /* the chat's, its emoji; "" = none */
#endif
    char phone[32];
    char username[40];
    char about[1024];
} tg_mtproto_page;
#if defined(TG_GUI_DEVICES_APART)
/* The wallpaper of the page read last, `is` 0 = none. */
const struct tg_mtproto_wallpaper *tg_mtproto_page_paper(void);
#endif
int tg_mtproto_parse_page(unsigned long constructor,
                          const unsigned char *body, unsigned long length,
                          tg_mtproto_page *out);
#if defined(TG_GUI_DEVICES_APART)
/* A gift somebody shows: starGift, or starGiftUnique (`unique`), which has a
   title, a number and colours of its own. Texts are UTF-8. */
typedef struct tg_mtproto_gift {
    int unique;
    int pinned;
    unsigned long date;
    unsigned long stars;     /* what it costs, 0xffffffff also when more */
    unsigned long number;    /* a unique one's */
    unsigned long total;     /* how many of them there are, 0 = no limit */
    unsigned long from[3];   /* whose: a peer and its id, 0 = hidden */
    unsigned long center;    /* a unique one's ground, 0xRRGGBB, */
    unsigned long edge;
    tg_mtproto_photo_meta still; /* its sticker, has_photo 0 = none */
    char title[64];
    char model[40];
    char symbol[40];
    char backdrop[40];
    char name[96];           /* whose: the session's to fill in */
    char words[256];         /* what was written with it */
} tg_mtproto_gift;
/* The pinned ones come besides as many as were asked for. */
#define TG_MTPROTO_GIFTS_PINNED 8
typedef struct tg_mtproto_gifts_head {
    unsigned long count;     /* all there are */
    char next[512];          /* the offset of those after these, "" = none:
                                252 characters have been seen */
} tg_mtproto_gifts_head;
/* payments.getSavedStarGifts: those that peer (constructor, id, access
   hash) shows, from `offset` on; the answer into out[]: how many, -1 = it
   is none. */
tg_mtproto_tl_status tg_mtproto_build_gifts(tg_mtproto_tl_writer *writer,
                                            const unsigned long peer[5],
                                            const char *offset,
                                            unsigned long limit);
int tg_mtproto_parse_gifts(unsigned long constructor,
                           const unsigned char *body, unsigned long length,
                           tg_mtproto_gift *out, int max,
                           tg_mtproto_gifts_head *head);
/* users.getSavedMusic: the music on a person's page, from number `offset`
   on, as above; *total is how many there are. */
typedef struct tg_mtproto_song {
    tg_mtproto_document_meta file;
    tg_mtproto_photo_meta cover;
} tg_mtproto_song;
tg_mtproto_tl_status tg_mtproto_build_music(tg_mtproto_tl_writer *writer,
                                            const unsigned long user[4],
                                            unsigned long offset,
                                            unsigned long limit);
int tg_mtproto_parse_music(unsigned long constructor,
                           const unsigned char *body, unsigned long length,
                           tg_mtproto_song *out, int max,
                           unsigned long *total);
/* contacts.updateContactNote: what is written of a contact for oneself
   (UTF-8, "" = nothing any more). */
tg_mtproto_tl_status tg_mtproto_build_contact_note(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, const char *note);
#endif
/* How many messages of each kind a chat has: the kinds of
   tg_mtproto_build_messages_search_kind, asked at once. counts[kind] for 1 to 8; 1 = read. */
#define TG_MTPROTO_KINDS 9
tg_mtproto_tl_status tg_mtproto_build_search_counters(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, int has_hash);
int tg_mtproto_parse_search_counters(unsigned long constructor,
                                     const unsigned char *body,
                                     unsigned long length,
                                     unsigned long *counts);
tg_mtproto_tl_status tg_mtproto_build_update_username(
    tg_mtproto_tl_writer *writer, const char *username);
/* day 0 takes the birthday away; year 0 leaves the year out */
tg_mtproto_tl_status tg_mtproto_build_update_birthday(
    tg_mtproto_tl_writer *writer, int day, int month, int year);
/* id 0 and hash 0: no personal channel */
tg_mtproto_tl_status tg_mtproto_build_update_personal_channel(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo);
/* the colour of the name (0..6 the basic ones) */
tg_mtproto_tl_status tg_mtproto_build_update_color(
    tg_mtproto_tl_writer *writer, unsigned long color);
/* photos.uploadProfilePhoto with an uploaded file */
tg_mtproto_tl_status tg_mtproto_build_upload_profile_photo(
    tg_mtproto_tl_writer *writer, unsigned long file_id_hi,
    unsigned long file_id_lo, unsigned long file_parts,
    const char *file_name);

/* 1 when anything was read; id is the chat's. */
int tg_mtproto_parse_chat_settings(const unsigned char *body,
                                   unsigned long body_length,
                                   unsigned long id_hi, unsigned long id_lo,
                                   tg_mtproto_chat_settings *out);
/* messages.editChatDefaultBannedRights: what members may do by default */
tg_mtproto_tl_status tg_mtproto_build_chat_default_rights(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long rights);
/* channels.toggleSlowMode: 0 (off), 10, 30, 60, 300, 900 or 3600 */
tg_mtproto_tl_status tg_mtproto_build_chat_slow_mode(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, unsigned long seconds);
/* messages.setHistoryTTL: auto-delete after `period` seconds, 0 = off */
tg_mtproto_tl_status tg_mtproto_build_chat_history_ttl(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, unsigned long period);
/* messages.setChatAvailableReactions: all (with the custom emoji when
   allow_custom), none or the ones listed; with TG_GUI_DEVICES_APART also
   reactions->most and ->paid */
tg_mtproto_tl_status tg_mtproto_build_chat_reactions(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, const tg_reactions_allowed *reactions,
    int allow_custom);
/* channels.checkUsername (check != 0) or channels.updateUsername; an
   empty username makes the group or channel private */
tg_mtproto_tl_status tg_mtproto_build_channel_username(
    tg_mtproto_tl_writer *writer, int check, unsigned long id_hi,
    unsigned long id_lo, unsigned long hash_hi, unsigned long hash_lo,
    const char *username);
/* channels.toggleSignatures: posts signed, and with the author's profile */
tg_mtproto_tl_status tg_mtproto_build_channel_signatures(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int sign, int profiles);
/* channels.getGroupsForDiscussion: the groups a channel may link to */
#if defined(TG_GUI_DEVICES_APART)
/* The switches of a group or channel, each a request of its own. */
#define TG_MTPROTO_SWITCH_HISTORY 0 /* hidden from who joins later */
#define TG_MTPROTO_SWITCH_CLOSED 1  /* nothing is saved or forwarded */
#define TG_MTPROTO_SWITCH_JOIN_TO_SEND 2
#define TG_MTPROTO_SWITCH_JOIN_REQUEST 3
#define TG_MTPROTO_SWITCH_MEMBERS 4 /* hidden */
#define TG_MTPROTO_SWITCH_ANTISPAM 5
#define TG_MTPROTO_SWITCH_AS_MESSAGES 6 /* a forum without its topics */
/* `links`: JOIN_REQUEST for the invite links there are too. A basic group
   has CLOSED only. */
tg_mtproto_tl_status tg_mtproto_build_chat_switch(
    tg_mtproto_tl_writer *writer, int what, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, int on, int links);
tg_mtproto_tl_status tg_mtproto_build_channel_forum(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, int on);
tg_mtproto_tl_status tg_mtproto_build_delete_topic(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, unsigned long topic_id);
/* A topic of the supergroup peer[4] (its id and its access hash, the high
   halves first): pinned or not (a), muted until a (0 = not muted), or with
   the custom emoji a, b beside its name (0, 0 = none). */
#define TG_MTPROTO_TOPIC_PIN 0
#define TG_MTPROTO_TOPIC_MUTE 1
#define TG_MTPROTO_TOPIC_ICON 2
tg_mtproto_tl_status tg_mtproto_build_topic_change(
    tg_mtproto_tl_writer *writer, int what, const unsigned long *peer,
    unsigned long topic_id, unsigned long a, unsigned long b);
/* A basic group made a supergroup, by its owner. */
tg_mtproto_tl_status tg_mtproto_build_migrate_chat(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo);
/* The custom emoji any account may put on a topic. */
tg_mtproto_tl_status tg_mtproto_build_topic_icons(
    tg_mtproto_tl_writer *writer);
#endif
tg_mtproto_tl_status tg_mtproto_build_groups_for_discussion(
    tg_mtproto_tl_writer *writer);
/* channels.setDiscussionGroup: the channel's discussion group, or none
   when group_hi and group_lo are 0 */
tg_mtproto_tl_status tg_mtproto_build_set_discussion_group(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, unsigned long group_hi,
    unsigned long group_lo, unsigned long group_hash_hi,
    unsigned long group_hash_lo);
tg_mtproto_tl_status tg_mtproto_parse_chat_about(const unsigned char *body,
                                                 unsigned long body_length,
                                                 char *about,
                                                 unsigned long about_size);

tg_mtproto_tl_status tg_mtproto_parse_members(unsigned long constructor,
                                              const unsigned char *body,
                                              unsigned long body_length,
                                              tg_mtproto_peer_cache *out);
tg_mtproto_tl_status tg_mtproto_parse_contacts_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out);

tg_mtproto_tl_status tg_mtproto_build_messages_get_history_self(
    tg_mtproto_tl_writer *writer,
    unsigned long limit);

tg_mtproto_tl_status tg_mtproto_build_messages_get_history_user(
    tg_mtproto_tl_writer *writer,
    unsigned long user_id_hi,
    unsigned long user_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long limit);

tg_mtproto_tl_status tg_mtproto_build_messages_get_history_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long offset_id, /* page older: server returns id < offset_id; 0 = newest */
    unsigned long limit);

/* The same with add_offset: negative = that many messages newer than
   offset_id come first, to centre a page on one message. */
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
    unsigned long limit);

/* The same from a moment of Telegram's clock (offset_date): with
   add_offset -1 and a limit of 1, the first message at or after it. */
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
    unsigned long limit);

/* --- topics of a forum group (0.5) -------------------------------------
   A supergroup can be a forum: its messages live in topics, each with a
   title, a colour and its own thread. A topic is named by the id of the
   message that opened it; General is topic 1, and its messages carry no
   reply header at all. Layer 236: the topic methods are messages.*, the
   group named by an InputPeer (they were channels.* with an InputChannel
   at 214; the builders keep their names). A topic's thread (General's
   too) is messages.getReplies on that id, and a message goes into a topic
   with the topic as inputReplyToMessage.reply_to_msg_id
   (core.telegram.org/api/forum; a reply inside it names the topic in
   top_msg_id). */
#define TG_MTPROTO_TOPIC_GENERAL 1UL
#define TG_MTPROTO_TOPIC_TITLE_MAX 128U
/* messages.messages#8c718e87: what the topics' newest messages read as
   (tg_mtproto_parse_message_text_list at messages_offset). */
#define TG_MTPROTO_MESSAGES_MESSAGES_CONSTRUCTOR 0x8c718e87UL
#if defined(__m68k__)
#define TG_MTPROTO_TOPICS_MAX 24U
#else
#define TG_MTPROTO_TOPICS_MAX 48U
#endif

typedef struct tg_mtproto_forum_topic {
    unsigned long id;            /* the first message's id; 1 = General */
    unsigned long date;
    unsigned long icon_color;    /* 0xRRGGBB, what stands for its emoji */
    unsigned long icon_hi;       /* that custom emoji, 0 = it has none */
    unsigned long icon_lo;
    unsigned long top_message;   /* its newest message */
    unsigned long read_inbox_max_id;
    unsigned long unread_count;
    unsigned long unread_mentions;
    int pinned;
    int closed;                  /* only admins may write in it */
    int hidden;                  /* General folded away by the admins */
    int mine;                    /* this account opened it (my:flags.1) */
#if defined(TG_GUI_DEVICES_APART)
    int mute_own;                /* mute_until is its own, not the chat's */
    unsigned long mute_until;
#endif
    char title[TG_MTPROTO_TOPIC_TITLE_MAX]; /* UTF-8, as Telegram sends it */
} tg_mtproto_forum_topic;

typedef struct tg_mtproto_forum_topic_list {
    unsigned long count;  /* topics kept, in the server's order */
    unsigned long total;  /* how many the forum has (count:int) */
    /* Where the topics' newest messages start in the body (their
       Vector<Message>, then chats and users, as messages.messages has
       them); 0 = not found. */
    unsigned long messages_offset;
    int truncated;        /* more topics came than the list holds */
    tg_mtproto_forum_topic topics[TG_MTPROTO_TOPICS_MAX];
} tg_mtproto_forum_topic_list;

/* messages.getForumTopics#c68c219a flags:# peer:InputPeer
   q:flags.0?string icon_emoji_id:flags.1?long closed:flags.2?Bool
   offset_date:int offset_id:int offset_topic:int limit:int
   = messages.ForumTopics, the group as an inputPeerChannel; the first page
   asks with zeros, newest activity first. */
tg_mtproto_tl_status tg_mtproto_build_channels_get_forum_topics(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long limit);

/* messages.forumTopics#367617d3 flags:# order_by_create_date:flags.0?true
   count:int topics:Vector<ForumTopic> messages:Vector<Message>
   chats:Vector<Chat> users:Vector<User> pts:int. forumTopicDeleted is
   left out; a topic the reader cannot walk to its end (a draft it does
   not know) is kept and the walk goes on from the next topic. */
/* messages.createForumTopic#2f98c3d5 (a topic named title, random_id the
   pair given) and messages.editForumTopic#cecc1134 (title 0 keeps the
   name; closed -1 keeps the state, 0 opens the topic, 1 closes it). */
tg_mtproto_tl_status tg_mtproto_build_channels_create_forum_topic(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const char *title,
    unsigned long random_hi,
    unsigned long random_lo);
tg_mtproto_tl_status tg_mtproto_build_channels_edit_forum_topic(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long topic_id,
    const char *title,
    int closed);
tg_mtproto_tl_status tg_mtproto_parse_forum_topics(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_forum_topic_list *out);

/* 1 = the channel `id` among the chats of a reply shows who wrote each of
   its posts (signatures with the profile): any other is its posts' name. */
int tg_mtproto_channel_shows_authors(const unsigned char *body,
                                     unsigned long body_length,
                                     unsigned long id_hi,
                                     unsigned long id_lo);

/* The channel `id` among the chats of a reply (channel#fe685355): since
   when this account is in it (date: for a channel it is not in, the
   channel's own creation) and whether it is out of it (left:flags.2).
   1 = found. */
int tg_mtproto_find_channel_joined(const unsigned char *body,
                                   unsigned long body_length,
                                   unsigned long id_hi, unsigned long id_lo,
                                   unsigned long *date, int *left);

/* A topic this account never opened (read_inbox_max_id 0) comes with
   unread_count 0 whatever arrived in it: seen on a real forum, where a
   phone that had followed the messages as they came showed 3. When the
   topic was opened after this account joined the group (`joined`, 0 =
   not known; `left` = not in the group), every message in it is unread:
   1 says so, and the caller asks how many there are. Never for General,
   which is as old as the group. */
int tg_mtproto_topic_all_unread(const tg_mtproto_forum_topic *topic,
                                unsigned long joined, int left);

/* messages.getReplies#22ddd30c peer:InputPeer msg_id:int offset_id:int
   offset_date:int add_offset:int limit:int max_id:int min_id:int hash:long
   = messages.Messages: one topic's messages (msg_id = the topic), paged
   as getHistory is. */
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
    unsigned long limit);

/* messages.readDiscussion#f731a9f4 peer:InputPeer msg_id:int read_max_id:int
   = Bool: a topic read up to that message. */
tg_mtproto_tl_status tg_mtproto_build_messages_read_discussion(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long topic_id,
    unsigned long read_max_id);

/* The topic the messages built from now on go into (0 = none): a text, a
   file, a photo, an album, a poll and the "typing" line all carry it,
   General (1) as no topic at all, as the other clients send it. It stays
   until it is set again: the client sets it when a topic opens and takes
   it away when another chat does. */
void tg_mtproto_send_set_topic(unsigned long topic_id);
/* The message that the media messages built from now on answer, 0 = none. */
void tg_mtproto_send_media_reply(unsigned long msg_id);
#if defined(TG_GUI_DEVICES_APART)
/* reply_to_peer_id:flags.1 of what answers message msg_id: that message is
   in another chat than the one written to. 0 = none; until changed. */
typedef struct tg_mtproto_reply_there {
    unsigned long msg_id; /* 0 = none */
    unsigned long constructor;
    unsigned long id[2];
    unsigned long hash[2];
    int has_hash;
} tg_mtproto_reply_there;
void tg_mtproto_send_set_reply_there(const tg_mtproto_reply_there *there);
#endif
unsigned long tg_mtproto_send_topic(void);

/* Which channels are forums, as the chats Telegram sent this run said
   (channel#fe685355 forum:flags.30). In memory only: every list, history
   or search reply that names the chat brings it again. */
int tg_mtproto_channel_is_forum(unsigned long id_hi, unsigned long id_lo);
void tg_mtproto_channel_note_forum(unsigned long id_hi, unsigned long id_lo,
                                   int forum);
#if defined(TG_GUI_DEVICES_APART)
/* A forum this account reads as one chat (dialog#fc89f7f3
   view_forum_as_messages:flags.6): channel_is_forum says no of it, and
   channel_has_topics still yes. In memory only, as the forums. */
int tg_mtproto_channel_has_topics(unsigned long id_hi, unsigned long id_lo);
int tg_mtproto_channel_as_messages(unsigned long id_hi, unsigned long id_lo);
void tg_mtproto_channel_note_as_messages(unsigned long id_hi,
                                         unsigned long id_lo, int on);
/* The mute a topic has of its own, as its forum's list said it: 1 = it has
   one, and *until is it. note: own 0 = none any more. */
int tg_mtproto_topic_mute(unsigned long id_hi, unsigned long id_lo,
                          unsigned long topic_id, unsigned long *until);
void tg_mtproto_topic_mute_note(unsigned long id_hi, unsigned long id_lo,
                                unsigned long topic_id, int own,
                                unsigned long until);
#endif

/* What this account is in a channel or supergroup, as the same chats said:
   TG_MTPROTO_CHANNEL_* bits, 0 = not met this run. In memory only. */
#define TG_MTPROTO_CHANNEL_KNOWN 1
#define TG_MTPROTO_CHANNEL_LEFT 2      /* not a member */
#define TG_MTPROTO_CHANNEL_BROADCAST 4 /* a channel, not a supergroup */
#define TG_MTPROTO_CHANNEL_STAFF 8     /* its owner or an admin */
int tg_mtproto_channel_bits(unsigned long id_hi, unsigned long id_lo);
#if defined(TG_GUI_DEVICES_APART)
/* For the marks of a chat list's rows, learnt this run from what comes by:
   how far the other side read this account's messages (0 = not known), and
   whether Telegram verified the user or the channel. */
void tg_mtproto_outbox_read_note(int is_user, unsigned long id_hi,
                                 unsigned long id_lo, unsigned long max_id);
unsigned long tg_mtproto_outbox_read(int is_user, unsigned long id_hi,
                                     unsigned long id_lo);
void tg_mtproto_verified_note(int is_user, unsigned long id_hi,
                              unsigned long id_lo, int verified);
int tg_mtproto_verified(int is_user, unsigned long id_hi,
                        unsigned long id_lo);
/* What goes with the name of a person, a channel or a group, as the last
   answer that brought them has it: Premium, the colour (one of its own, or a
   gift's: color = TG_MTPROTO_COLOR_GIFT, and it is gift[0], on a dark
   background gift[1]) and the emoji status, 0, 0 = none, that ends at
   `until`, 0 = never. */
typedef struct tg_mtproto_name_look {
    int premium;
    int has_color;
    unsigned long color;
    unsigned long gift[2];
    unsigned long status_hi, status_lo;
    unsigned long until;
} tg_mtproto_name_look;
void tg_mtproto_name_look_note(int is_user, unsigned long id_hi,
                               unsigned long id_lo,
                               const tg_mtproto_name_look *look);
/* 0 = nothing goes with it, or it did not come by. */
const tg_mtproto_name_look *tg_mtproto_name_look_of(int is_user,
                                                    unsigned long id_hi,
                                                    unsigned long id_lo);
unsigned long tg_mtproto_name_looks_gen(void); /* another when one changed */
/* updateUserEmojiStatus, the reader just past its constructor. */
void tg_mtproto_name_status_update(tg_mtproto_tl_reader *reader);
/* A name's colours, at most three, in rgb: how many. 0 = *basic is one of
   the seven every client has, 0 to 6, or -1: the one its id gives. The
   others are Telegram's to tell: _wanted says that one was looked for before
   they came, _take reads the answer of help.getPeerColors (how many, -1 = it
   is none). */
#define TG_MTPROTO_NAME_BASIC 7UL
int tg_mtproto_name_colors(int is_user, unsigned long id_hi,
                           unsigned long id_lo, int dark,
                           unsigned long *rgb, int *basic);
int tg_mtproto_name_colors_wanted(void);
int tg_mtproto_name_colors_take(const unsigned char *body,
                                unsigned long body_length);
/* This account's own id. 1 = known. */
int tg_mtproto_self_id(unsigned long *id_hi, unsigned long *id_lo);
/* How many unread messages name this account in a chat: `count` of them,
   or that many more. */
void tg_mtproto_mentions_note(int is_user, unsigned long id_hi,
                              unsigned long id_lo, unsigned long count,
                              int more);
unsigned long tg_mtproto_mentions(int is_user, unsigned long id_hi,
                                  unsigned long id_lo);
/* When the people that came by were last here: TG_MTPROTO_USER_STATUS_*,
   and the end of it (online) or the time (offline). 1 = known. */
void tg_mtproto_seen_note(unsigned long id_hi, unsigned long id_lo, int kind,
                          unsigned long when, int is_bot);
int tg_mtproto_seen(unsigned long id_hi, unsigned long id_lo, int *kind,
                    unsigned long *when, int *is_bot);
/* A number that is another one when someone else is online. */
unsigned long tg_mtproto_seen_online(unsigned long now);
/* The first name of the user tg_mtproto_find_user_name found last. */
const char *tg_mtproto_found_first_name(void);
#endif
void tg_mtproto_channel_note_bits(unsigned long id_hi, unsigned long id_lo,
                                  int bits);

/* channels.joinChannel#416cb50c flags:# for_news:flags.0?true
   channel:InputChannel = messages.ChatInviteJoinResult (layer 236): either
   messages.chatInviteJoinResultOk#445663a7 updates:Updates, or
   messages.chatInviteJoinResultWebView#61ca29d3, a bot that wants to be
   answered in a web page first (not joined then). */
#define TG_MTPROTO_JOIN_RESULT_OK 0x445663a7UL
#define TG_MTPROTO_JOIN_RESULT_WEB_VIEW 0x61ca29d3UL
tg_mtproto_tl_status tg_mtproto_build_join_channel(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo);

/* messages.getPinnedDialogs#d6b94df2 folder_id:int -> messages.peerDialogs
   with the pinned dialogs of that folder (0 = the main list), in order. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_pinned_dialogs(
    tg_mtproto_tl_writer *writer, unsigned long folder_id);

/* messages.toggleDialogPin#a731e257 flags:# pinned:flags.0?true
   peer:InputDialogPeer -> Bool. pinned = 1 pins, 0 unpins. */
tg_mtproto_tl_status tg_mtproto_build_messages_toggle_dialog_pin(
    tg_mtproto_tl_writer *writer,
    int pinned,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);

/* The Archive's counts from the last dialogFolder a dialog list carried
   (getPinnedDialogs, getDialogs): the archived chats with something
   unread, muted and not. Returns a serial that grows with each reading
   (0 = none read yet). Either pointer may be 0. */
unsigned long tg_mtproto_archive_unread(unsigned long *muted,
                                        unsigned long *unmuted);

/* messages.reorderPinnedDialogs#3b1adf37 flags:# force:flags.0?true
   folder_id:int order:Vector<InputDialogPeer> -> Bool: the request up to
   the vector's count (no force); then `count` calls of
   tg_mtproto_build_input_dialog_peer, the pins in their new order. */
tg_mtproto_tl_status tg_mtproto_build_messages_reorder_pinned_dialogs(
    tg_mtproto_tl_writer *writer, unsigned long folder_id,
    unsigned long count);

/* inputDialogPeer#fcaafeb7 peer:InputPeer, one element of a vector. */
tg_mtproto_tl_status tg_mtproto_build_input_dialog_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);

/* folders.editPeerFolders for one chat: folder_id 1 archives it, 0 brings
   it back to the main list. */
tg_mtproto_tl_status tg_mtproto_build_folders_edit_peer_folder(
    tg_mtproto_tl_writer *writer,
    unsigned long folder_id,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);

/* One page of a folder's dialogs (0 the main list, 1 the Archive). The page
   after a dialog is asked with the date and id of its top message and its
   peer; exclude_pinned leaves the pinned dialogs out of later pages. */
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
    int offset_has_access_hash);

/* The date of a message of a chat inside a reply body, 0 when absent. */
unsigned long tg_mtproto_find_message_date(const unsigned char *body,
                                           unsigned long body_length,
                                           unsigned long peer_constructor,
                                           unsigned long peer_id_hi,
                                           unsigned long peer_id_lo,
                                           unsigned long message_id);

/* Marks a chat read up to max_id: messages.readHistory, or
   channels.readHistory for a channel or a supergroup. */
/* Who read one of the account's own messages in a small group
   (messages.getMessageReadParticipants), and the answer read: each reader
   with the time of the reading, on Telegram's clock. */
typedef struct tg_mtproto_read_participant {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long date;
} tg_mtproto_read_participant;
#if defined(TG_GUI_DEVICES_APART)
/* messages.getOutboxReadDate#8c4bfe5d peer:InputPeer msg_id:int: when the
   other person read a message of a private chat. Its answer is a
   TG_MTPROTO_OUTBOX_READ_DATE date:int. */
#define TG_MTPROTO_OUTBOX_READ_DATE 0x3bb842acUL
tg_mtproto_tl_status tg_mtproto_build_messages_get_outbox_read_date(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id);
#endif
#if defined(TG_GUI_DEVICES_APART)
/* messages.getFactCheck#b9cdc5ee peer:InputPeer msg_id:Vector<int> =
   Vector<FactCheck>, for one message; `peer` is its constructor, its id and
   its access hash, two words each. */
tg_mtproto_tl_status tg_mtproto_build_get_fact_check(
    tg_mtproto_tl_writer *writer, const unsigned long *peer,
    int has_access_hash, unsigned long message_id);
/* factCheck#b89bfccf flags:# need_check:flags.0?true country:flags.1?string
   text:flags.1?TextWithEntities hash:long: 1 = the first says something. */
int tg_mtproto_parse_fact_check(unsigned long constructor,
                                const unsigned char *body,
                                unsigned long length, char *country,
                                unsigned long country_size, char *text,
                                unsigned long size);
#endif
tg_mtproto_tl_status tg_mtproto_build_messages_get_read_participants(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id);
int tg_mtproto_parse_read_participants(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length,
                                       tg_mtproto_read_participant *out,
                                       int max);
/* The messages of a chat that wait on Telegram for their time
   (messages.getScheduledHistory#f516760b, hash 0 = all of them), and one
   of them sent at once (messages.sendScheduledMessages#bd38850a, when
   send_now) or deleted (messages.deleteScheduledMessages#59ae2b16). */
tg_mtproto_tl_status tg_mtproto_build_messages_get_scheduled_history(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);
tg_mtproto_tl_status tg_mtproto_build_messages_scheduled_act(
    tg_mtproto_tl_writer *writer,
    int send_now,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id);
/* For a front end of its own (TG_GUI_DEVICES_APART). Is the account a
   Premium one: 1, 0, -1 = not known yet. */
int tg_mtproto_self_premium(void);
/* messages.transcribeAudio#269e9a49 and messages.transcribedAudio#cfb9d957:
   1 = read; *pending = the words are not all there yet. */
tg_mtproto_tl_status tg_mtproto_build_messages_transcribe(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id);
int tg_mtproto_parse_transcribed(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long body_length, int *pending,
                                 char *utf8, unsigned long size);

/* messages.translateText for several messages of a chat, and its answer
   (messages.translateResult), one text after the other with its styles as
   the window's markers: how many, -1 = it cannot be read. */
tg_mtproto_tl_status tg_mtproto_build_messages_translate_many(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, const unsigned long *ids, int count,
    const char *to_lang);
/* The same of a text of no chat, in UTF-8, with the styles set by
   tg_mtproto_send_set_styles. */
tg_mtproto_tl_status tg_mtproto_build_messages_translate_text(
    tg_mtproto_tl_writer *writer, const char *text, const char *to_lang);
int tg_mtproto_parse_translate_many(unsigned long constructor,
                                    const unsigned char *body,
                                    unsigned long body_length,
                                    void (*got)(int k, const char *utf8));

/* One message of a chat translated by Telegram into a language, named
   by its two-letter code (messages.translateText), and the answer read:
   the translated text, cut to the buffer on a whole character. 1 when
   the body is such an answer with a text in it. */
tg_mtproto_tl_status tg_mtproto_build_messages_translate_message(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    const char *to_lang);
int tg_mtproto_parse_translate_result(unsigned long constructor,
                                      const unsigned char *body,
                                      unsigned long body_length, char *out,
                                      unsigned long size);
/* Where the account is logged in (account.getAuthorizations), every other
   place logged out (auth.resetAuthorizations), and the answer read: up to
   `max` devices are kept, the count read comes back, -1 when the body is
   no such answer. The network address Telegram gives is not kept. */
#define TG_MTPROTO_DEVICES_MAX 12
typedef struct tg_mtproto_device {
    int current;               /* the session that asks */
    unsigned long hash_hi;
    unsigned long hash_lo;
    unsigned long date_active; /* Telegram's clock */
    char app[40];              /* "Amigram 0.7" */
    char device[40];
    char system[32];           /* "AmigaOS 3.2" */
    char country[32];
#if defined(TG_GUI_DEVICES_APART)
    char ip[40];
#endif
} tg_mtproto_device;
tg_mtproto_tl_status tg_mtproto_build_account_get_authorizations(
    tg_mtproto_tl_writer *writer);
tg_mtproto_tl_status tg_mtproto_build_auth_reset_authorizations(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_authorizations(unsigned long constructor,
                                    const unsigned char *body,
                                    unsigned long body_length,
                                    tg_mtproto_device *out, int max);
/* The copy of a channel's post in its discussion group
   (messages.getDiscussionMessage): what the comments answer. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_discussion_message(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id);
/* A bot's keyboard: the buttons under one of its messages
   (replyInlineMarkup) or the ones it offers in place of typing
   (replyKeyboardMarkup). The reader keeps one at a time: the keyboard of
   the message asked for with tg_mtproto_keyboard_want, when that message
   is read next. */
#if defined(TG_LOWMEM)
#define TG_MTPROTO_KEYBOARD_KEYS_MAX 8
#define TG_MTPROTO_KEY_DATA_MAX 128
#else
#define TG_MTPROTO_KEYBOARD_KEYS_MAX 12
#define TG_MTPROTO_KEY_DATA_MAX 256
#endif
#define TG_MTPROTO_KEY_LABEL_MAX 40
#define TG_MTPROTO_KEY_OTHER 0    /* a kind this client does not serve */
#define TG_MTPROTO_KEY_CALLBACK 1 /* data: what the bot is told */
#define TG_MTPROTO_KEY_URL 2      /* data: the link, with its NUL */
#define TG_MTPROTO_KEY_TEXT 3     /* its label is sent as a message */
#define TG_MTPROTO_KEY_COPY 4     /* data: a text to copy, with its NUL */
#if defined(TG_GUI_DEVICES_APART)
#define TG_MTPROTO_KEY_APP 5  /* data: the page of a bot's program, NUL too */
#define TG_MTPROTO_KEY_PAGE 6 /* the same, of the bot's own keyboard */
#define TG_MTPROTO_KEY_GAME 7 /* a game, whose page the bot is asked for */
#define TG_MTPROTO_KEY_INLINE 8 /* data: what the bot is asked in the text of
                                   another chat, or (needs_password) of this */
#define TG_MTPROTO_KEY_PERSON 9 /* data: the two halves of an id, in words */
#endif
typedef struct tg_mtproto_key {
    unsigned char kind;
    unsigned char row;            /* the keyboard's row it stands on */
    unsigned char needs_password; /* a callback that asks the 2FA password */
    unsigned char cut;            /* its data is longer than is kept */
    unsigned long data_length;
    char label[TG_MTPROTO_KEY_LABEL_MAX];
    unsigned char data[TG_MTPROTO_KEY_DATA_MAX];
} tg_mtproto_key;
typedef struct tg_mtproto_keyboard {
    unsigned long message_id; /* 0 = none kept */
    int count;
    tg_mtproto_key keys[TG_MTPROTO_KEYBOARD_KEYS_MAX];
} tg_mtproto_keyboard;
/* The keyboard kept (message_id 0 when there is none). */
const tg_mtproto_keyboard *tg_mtproto_keyboard_kept(void);
/* Forgets the kept keyboard and asks for the one of this message: the
   reader keeps it when it reads that message. 0 asks for none, and keeps
   what is held. */
void tg_mtproto_keyboard_want(unsigned long message_id);
/* Reads the messages of an answer for the sake of that keyboard: 1 when
   it is kept now. */
int tg_mtproto_keyboard_scan(const unsigned char *body,
                             unsigned long body_length);
/* A button pressed: messages.getBotCallbackAnswer with the button's data,
   and the bot's answer read: a message to show (*alert: in a requester
   rather than in passing) and a link to open, either of them or neither.
   1 when the body is such an answer. */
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
    unsigned long data_length);
#if defined(TG_GUI_DEVICES_APART)
tg_mtproto_tl_status tg_mtproto_build_get_bot_game(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id);
/* The page of a bot's program asked for, as it is to be opened: `how` is
   TG_MTPROTO_KEY_APP (a button of a message), TG_MTPROTO_KEY_PAGE (of its
   keyboard) or 0 (the button beside the text field). */
tg_mtproto_tl_status tg_mtproto_build_bot_page(
    tg_mtproto_tl_writer *writer, int how, unsigned long bot_hi,
    unsigned long bot_lo, unsigned long hash_hi, unsigned long hash_lo,
    const char *url);
/* Its answer's address: 1 = there and whole in `url`. */
int tg_mtproto_parse_bot_page(unsigned long constructor,
                              const unsigned char *body,
                              unsigned long body_length, char *url,
                              unsigned long url_size);
#endif
int tg_mtproto_parse_bot_callback_answer(unsigned long constructor,
                                         const unsigned char *body,
                                         unsigned long body_length,
                                         int *alert,
                                         char *message,
                                         unsigned long message_size,
                                         char *url,
                                         unsigned long url_size);
/* Whether this account blocked a person (users.getFullUser, of which only
   that is read: 1 blocked, 0 not, -1 no such answer), and the block and
   unblock themselves (contacts.block, contacts.unblock: a person only). */
tg_mtproto_tl_status tg_mtproto_build_users_get_full_user(
    tg_mtproto_tl_writer *writer,
    unsigned long user_id_hi,
    unsigned long user_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo);
int tg_mtproto_parse_user_full_blocked(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length);
tg_mtproto_tl_status tg_mtproto_build_contacts_block(
    tg_mtproto_tl_writer *writer,
    int block,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);
/* messages.setTyping with the typing action: "is typing..." for the
   others in that chat (top_msg_id: a forum's topic, 0 = none). */
tg_mtproto_tl_status tg_mtproto_build_messages_set_typing(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long top_msg_id);
tg_mtproto_tl_status tg_mtproto_build_read_history_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long max_id);

/* messages.markDialogUnread: sets (1) or clears (0) the unread mark. */
tg_mtproto_tl_status tg_mtproto_build_messages_mark_dialog_unread(
    tg_mtproto_tl_writer *writer,
    int unread,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);

/* Chat folders: messages.getDialogFilters#efd48c89 and its reply,
   messages.dialogFilters#2ad93719 (layer 214). Each folder keeps its id,
   its title (UTF-8, its custom emoji left as the text has them), the
   dialogFilter flags that pick chats by kind and the three peer lists,
   pinned (in order), included and excluded, in one shared pool.
   dialogFilterDefault is the place "All chats" takes in the order;
   dialogFilterChatlist (a shared folder) has no kinds, only its peers. */
#if defined(__m68k__)
#define TG_MTPROTO_FOLDERS_MAX 12
#define TG_MTPROTO_FOLDER_PEERS_MAX 400
#else
#define TG_MTPROTO_FOLDERS_MAX 32
#define TG_MTPROTO_FOLDER_PEERS_MAX 2400
#endif
#define TG_MTPROTO_FOLDER_TITLE_MAX 64
#define TG_MTPROTO_FOLDER_CONTACTS (1UL << 0)
#define TG_MTPROTO_FOLDER_NON_CONTACTS (1UL << 1)
#define TG_MTPROTO_FOLDER_GROUPS (1UL << 2)
#define TG_MTPROTO_FOLDER_BROADCASTS (1UL << 3)
#define TG_MTPROTO_FOLDER_BOTS (1UL << 4)
#define TG_MTPROTO_FOLDER_EXCLUDE_MUTED (1UL << 11)
#define TG_MTPROTO_FOLDER_EXCLUDE_READ (1UL << 12)
#define TG_MTPROTO_FOLDER_EXCLUDE_ARCHIVED (1UL << 13)
typedef struct tg_mtproto_folder_peer {
    unsigned long constructor; /* TG_MTPROTO_PEER_*; 0 = the account itself */
    unsigned long id_hi;
    unsigned long id_lo;
#if defined(TG_GUI_DEVICES_APART)
    unsigned long hash_hi; /* what it is asked for with */
    unsigned long hash_lo;
    int has_hash;
#endif
} tg_mtproto_folder_peer;
#if defined(TG_GUI_DEVICES_APART)
/* messages.getPeerDialogs for n of them, none the account itself. */
tg_mtproto_tl_status tg_mtproto_build_get_peer_dialogs_of(
    tg_mtproto_tl_writer *writer, const tg_mtproto_folder_peer *peers,
    unsigned long n);
#endif
typedef struct tg_mtproto_folder {
    unsigned long id;
    unsigned long flags;
    int is_default;  /* "All chats" stands here */
    int is_chatlist; /* a shared folder */
#if defined(TG_GUI_DEVICES_APART)
    int is_mine;     /* one this account shares */
    int color;       /* its tag's on the chats, 0 to 6; -1 = no tag */
#endif
    int truncated;   /* its peers did not all fit in the pool */
    char title[TG_MTPROTO_FOLDER_TITLE_MAX];
    unsigned long first; /* its peers in the pool: pinned, included, excluded */
    unsigned long pinned_n;
    unsigned long include_n;
    unsigned long exclude_n;
} tg_mtproto_folder;
typedef struct tg_mtproto_folder_list {
    unsigned long count;
    int truncated; /* more folders than TG_MTPROTO_FOLDERS_MAX */
#if defined(TG_GUI_DEVICES_APART)
    int tags; /* the chats show the folders they are in */
#endif
    tg_mtproto_folder folders[TG_MTPROTO_FOLDERS_MAX];
    unsigned long peer_count;
    tg_mtproto_folder_peer peers[TG_MTPROTO_FOLDER_PEERS_MAX];
} tg_mtproto_folder_list;
tg_mtproto_tl_status tg_mtproto_build_messages_get_dialog_filters(
    tg_mtproto_tl_writer *writer);
/* constructor is the reply's (messages.dialogFilters, or the bare vector
   of older layers), body what follows it. */
tg_mtproto_tl_status tg_mtproto_parse_dialog_filters(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_folder_list *out);

#if defined(TG_GUI_DEVICES_APART)
/* A folder being changed. Telegram takes the whole of it each time, so what
   is not changed goes back as it came, byte for byte: the title's styles,
   the icon and every chat, those not known here too. */
#define TG_MTPROTO_FOLDER_DRAFT_PEERS 320
#define TG_MTPROTO_FOLDER_DRAFT_RAW 16384
#define TG_MTPROTO_FOLDER_PINNED 0
#define TG_MTPROTO_FOLDER_IN 1
#define TG_MTPROTO_FOLDER_OUT 2
typedef struct tg_mtproto_folder_draft_peer {
    tg_mtproto_folder_peer peer;
    int where;
    unsigned long at; /* its InputPeer in raw; length 0 = a new one */
    unsigned long length;
    unsigned long hash_hi;
    unsigned long hash_lo;
} tg_mtproto_folder_draft_peer;
typedef struct tg_mtproto_folder_draft {
    unsigned long id;
    unsigned long flags;
    int is_chatlist;
    char title[TG_MTPROTO_FOLDER_TITLE_MAX]; /* UTF-8 */
    unsigned long title_at; /* length 0 = title[] is written */
    unsigned long title_length;
    unsigned long look_at; /* the icon */
    unsigned long look_length;
    unsigned long color; /* with bit 27 of flags */
    int count;
    tg_mtproto_folder_draft_peer peers[TG_MTPROTO_FOLDER_DRAFT_PEERS];
    unsigned long raw_length;
    unsigned char raw[TG_MTPROTO_FOLDER_DRAFT_RAW];
} tg_mtproto_folder_draft;
/* The folder `id` out of the reply; INVALID_DATA when it is not there or
   does not fit: it cannot be changed here then. */
tg_mtproto_tl_status tg_mtproto_folder_draft_read(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    unsigned long id,
    tg_mtproto_folder_draft *out);
/* messages.toggleDialogFilterTags#fd2dda49 enabled:Bool = Bool (Premium) */
tg_mtproto_tl_status tg_mtproto_build_messages_toggle_folder_tags(
    tg_mtproto_tl_writer *writer, int on);
/* messages.updateDialogFilter#1ad4a04a; draft 0 = the folder goes away. */
tg_mtproto_tl_status tg_mtproto_build_messages_update_dialog_filter(
    tg_mtproto_tl_writer *writer,
    unsigned long id,
    const tg_mtproto_folder_draft *draft);
/* messages.updateDialogFiltersOrder#c563c1e4; 0 = All chats. */
tg_mtproto_tl_status tg_mtproto_build_messages_update_dialog_filters_order(
    tg_mtproto_tl_writer *writer,
    const unsigned long *ids,
    unsigned long count);

/* Links to folders (chatlists.*). A link is to a folder of chats alone; who
   opens it gets the folder, and joins those of its chats they choose. */
#define TG_MTPROTO_SHARED_LINKS_MAX 32
#define TG_MTPROTO_SHARED_CHATS_MAX 100
typedef struct tg_mtproto_shared_link {
    char title[64]; /* UTF-8, often none */
    char url[96];
    int chats;
} tg_mtproto_shared_link;
typedef struct tg_mtproto_shared_chat {
    tg_mtproto_folder_peer peer;
    unsigned long hash_hi;
    unsigned long hash_lo;
    int has_hash;
    char title[64]; /* UTF-8 */
} tg_mtproto_shared_chat;
typedef struct tg_mtproto_shared_folder {
    int here;                /* the account has it already: */
    unsigned long folder_id; /* as this one, and chat[] is what it lacks */
    char title[TG_MTPROTO_FOLDER_TITLE_MAX]; /* UTF-8; not when `here` */
    int count;
    tg_mtproto_shared_chat chat[TG_MTPROTO_SHARED_CHATS_MAX];
} tg_mtproto_shared_folder;
tg_mtproto_tl_status tg_mtproto_build_chatlists_get_invites(
    tg_mtproto_tl_writer *writer, unsigned long id);
/* on[i]: the draft's i-th chat is in it. */
tg_mtproto_tl_status tg_mtproto_build_chatlists_export(
    tg_mtproto_tl_writer *writer, const tg_mtproto_folder_draft *draft,
    const unsigned char *on);
tg_mtproto_tl_status tg_mtproto_build_chatlists_delete_invite(
    tg_mtproto_tl_writer *writer, unsigned long id, const char *slug);
tg_mtproto_tl_status tg_mtproto_build_chatlists_check(
    tg_mtproto_tl_writer *writer, const char *slug);
tg_mtproto_tl_status tg_mtproto_build_chatlists_join(
    tg_mtproto_tl_writer *writer, const char *slug,
    const tg_mtproto_shared_folder *folder, const unsigned char *on);
/* A folder got from a link goes away; its chats stay. */
tg_mtproto_tl_status tg_mtproto_build_chatlists_leave(
    tg_mtproto_tl_writer *writer, unsigned long id);
/* How many links there are, at most max kept; -1 = no such answer. */
int tg_mtproto_parse_chatlists_invites(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length,
                                       tg_mtproto_shared_link *out, int max);
/* scratch: a cache to read the answer's chats into. */
tg_mtproto_tl_status tg_mtproto_parse_chatlists_invite(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, tg_mtproto_peer_cache *scratch,
    tg_mtproto_shared_folder *out);

/* A private link to a chat (t.me/+hash). */
typedef struct tg_mtproto_chat_invite {
    int known;     /* the chat came whole: chats[0] of the scratch cache */
    int already;   /* ...because the account is in it */
    int broadcast; /* a channel, not a group */
    int request;   /* the admins let in who asks */
    int paid;      /* only for a subscription in Stars */
    int verified;
    int scam;      /* or fake */
    unsigned long members;
    char title[128]; /* UTF-8, both */
    char about[512];
    unsigned char stripped[TG_MTPROTO_STRIPPED_MAX];
    unsigned long stripped_len;
} tg_mtproto_chat_invite;
tg_mtproto_tl_status tg_mtproto_build_messages_check_invite(
    tg_mtproto_tl_writer *writer, const char *hash);
tg_mtproto_tl_status tg_mtproto_build_messages_import_invite(
    tg_mtproto_tl_writer *writer, const char *hash);
tg_mtproto_tl_status tg_mtproto_parse_chat_invite(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, tg_mtproto_peer_cache *scratch,
    tg_mtproto_chat_invite *out);
/* The chats an Updates brought, into `out`: how many. */
unsigned long tg_mtproto_chats_of_updates(const unsigned char *body,
                                          unsigned long body_length,
                                          tg_mtproto_peer_cache *out);
#endif

/* Stickers, GIFs and a location to send (0.8). The lists Telegram keeps
   for the account: recent stickers (messages.getRecentStickers#9da9403b),
   favourite ones (getFavedStickers#04f1aaa9) and saved GIFs
   (getSavedGifs#5cf09635), with hash 0 so the whole list comes back; the
   parser keeps the first TG_MTPROTO_DOC_LIST_MAX documents of
   messages.recentStickers#88d37c56, favedStickers#2cb51097 or
   savedGifs#84a02a0d (the NotModified forms read as empty). */
#define TG_MTPROTO_DOC_LIST_RECENT 0
#define TG_MTPROTO_DOC_LIST_FAVED 1
#define TG_MTPROTO_DOC_LIST_GIFS 2
#define TG_MTPROTO_DOC_LIST_MAX 12U
typedef struct tg_mtproto_document_list {
    unsigned long count;
    tg_mtproto_document_meta docs[TG_MTPROTO_DOC_LIST_MAX];
} tg_mtproto_document_list;
tg_mtproto_tl_status tg_mtproto_build_messages_get_document_list(
    tg_mtproto_tl_writer *writer, int which);
/* Appends to out (out->count is not reset): the caller merges lists; a
   document already in out is not taken twice. */
tg_mtproto_tl_status tg_mtproto_parse_document_list(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_document_list *out);
/* The sticker panel (1.0). The account's sets come from
   messages.getAllStickers#b8a0a1a8 with the hash of the list held (0 0
   the first time): messages.allStickers#cdbbcebb is read into a
   tg_mtproto_sticker_sets, allStickersNotModified#e86602c3 leaves it as
   it is. One set's stickers come from messages.getStickerSet#c8a0ec74
   (inputStickerSetID#9de7a269, hash 0) as messages.stickerSet#6e153f16,
   read into a page; the favourite and recent lists fill a page the same
   way. A page keeps, beside each document, the small thumbnail Telegram
   serves for panels (its type and size: the identity and the file
   reference are the document's), filled only where the stills are read
   (tg_mtproto_set_sticker_stills); otherwise the type is empty. A set
   longer than the page is read up to the page: total says how long it
   was. */
#define TG_MTPROTO_STICKER_SETS_MAX 64U
#define TG_MTPROTO_STICKER_TITLE_MAX 36U
#ifndef TG_MTPROTO_STICKER_PAGE_MAX
#if defined(__m68k__)
#define TG_MTPROTO_STICKER_PAGE_MAX 60U
#elif defined(TG_GUI_DEVICES_APART)
#define TG_MTPROTO_STICKER_PAGE_MAX 200U /* a whole pack of emoji */
#else
#define TG_MTPROTO_STICKER_PAGE_MAX 120U
#endif
#endif
typedef struct tg_mtproto_sticker_set_ref {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
    unsigned long count;                     /* stickers in it */
    char title[TG_MTPROTO_STICKER_TITLE_MAX]; /* UTF-8, cut whole */
} tg_mtproto_sticker_set_ref;
typedef struct tg_mtproto_sticker_sets {
    unsigned long hash_hi;
    unsigned long hash_lo;
    unsigned long count;
    int truncated; /* more sets than TG_MTPROTO_STICKER_SETS_MAX */
    tg_mtproto_sticker_set_ref sets[TG_MTPROTO_STICKER_SETS_MAX];
} tg_mtproto_sticker_sets;
typedef struct tg_mtproto_sticker_thumb {
    char type[TG_MTPROTO_PHOTO_TYPE_MAX]; /* "" = no still to show */
    unsigned long size;
    unsigned long width;
    unsigned long height;
} tg_mtproto_sticker_thumb;
typedef struct tg_mtproto_sticker_page {
    unsigned long count;
    unsigned long total; /* documents the answer held, count or more */
    tg_mtproto_document_meta docs[TG_MTPROTO_STICKER_PAGE_MAX];
    tg_mtproto_sticker_thumb thumbs[TG_MTPROTO_STICKER_PAGE_MAX];
} tg_mtproto_sticker_page;
#if defined(TG_GUI_DEVICES_APART)
/* A wallpaper: a picture, up to four colours, or a pattern drawn over
   them. */
typedef struct tg_mtproto_wallpaper {
    int is; /* 0 = there is none */
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long hash_hi; /* 0, 0 when it has no file */
    unsigned long hash_lo;
    int pattern;  /* its file is one, */
    int strength; /* so strong, 0 to 100; below 0 it is drawn in the
                     colours on black */
    int dark;
    int blur;
    int colors;
    unsigned long color[4];
    int turn;     /* two colours melt in this direction, in degrees */
    char emoji[TG_MTPROTO_THEME_MAX]; /* it goes with that theme */
    tg_mtproto_document_meta file; /* has_document 0 = colours alone */
    tg_mtproto_sticker_thumb still;
} tg_mtproto_wallpaper;
tg_mtproto_tl_status tg_mtproto_build_wallpapers(
    tg_mtproto_tl_writer *writer);
/* account.wallPapers into out: how many of them, those that came whole;
   -1 = another answer. */
int tg_mtproto_parse_wallpapers(unsigned long constructor,
                                const unsigned char *body,
                                unsigned long body_length,
                                tg_mtproto_wallpaper *out, int max);
/* How a chat may look, by its emoji: in a light window and in a dark
   one. */
#define TG_MTPROTO_THEME_LIGHT 0
#define TG_MTPROTO_THEME_DARK 1
typedef struct tg_mtproto_theme_look {
    int is;
    unsigned long accent; /* 0xrrggbb: links, names, what is to press */
    unsigned long own;    /* the same in this account's messages, */
    int colors;           /* which have these behind them, melting */
    unsigned long color[4];
    tg_mtproto_wallpaper paper;
} tg_mtproto_theme_look;
typedef struct tg_mtproto_chat_theme {
    char emoji[TG_MTPROTO_THEME_MAX];
    tg_mtproto_theme_look look[2];
} tg_mtproto_chat_theme;
tg_mtproto_tl_status tg_mtproto_build_chat_themes(
    tg_mtproto_tl_writer *writer);
/* account.themes into out: how many have an emoji and one look at least;
   -1 = another answer. */
int tg_mtproto_parse_chat_themes(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long body_length,
                                 tg_mtproto_chat_theme *out, int max);
/* messages.setChatTheme, "" = none any more. */
tg_mtproto_tl_status tg_mtproto_build_chat_theme(
    tg_mtproto_tl_writer *writer, const unsigned long *peer,
    const char *emoji);
/* messages.setChatWallPaper: that one (blurred or not) for this account, or
   for `both`; 0 = the chat has none any more, or (revert) the one that the
   other has set for both goes. */
tg_mtproto_tl_status tg_mtproto_build_chat_paper(
    tg_mtproto_tl_writer *writer, const unsigned long *peer,
    const tg_mtproto_wallpaper *paper, int blur, int both, int revert);
/* The documents of messages.getCustomEmojiDocuments into page, as a page of
   stickers. */
tg_mtproto_tl_status tg_mtproto_parse_own_emoji_page(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, tg_mtproto_sticker_page *page);
/* The set the last messages.stickerSet read was of. */
const tg_mtproto_sticker_set_ref *tg_mtproto_sticker_set_read(void);
/* A set among the account's or no more; a sticker among its favourites, or
   (gif) a GIF among those it keeps, or no more. */
tg_mtproto_tl_status tg_mtproto_build_sticker_set_keep(
    tg_mtproto_tl_writer *writer, const tg_mtproto_sticker_set_ref *set,
    int on);
tg_mtproto_tl_status tg_mtproto_build_document_keep(
    tg_mtproto_tl_writer *writer, const tg_mtproto_document_meta *doc,
    int gif, int on);
/* Each document of a messages.stickerSet, however many they are, given to
   `take`. Returns how many. */
int tg_mtproto_each_of_sticker_set(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length,
    void (*take)(const tg_mtproto_document_meta *doc));

/* What an inline bot finds ("@gif cats"). Its answers are read one after
   the other into a page: each result knows the answer it came with. */
#define TG_MTPROTO_INLINE_MAX 200U
#define TG_MTPROTO_INLINE_ID_MAX 128U
typedef struct tg_mtproto_inline_result {
    unsigned long query_hi;
    unsigned long query_lo;
    char id[TG_MTPROTO_INLINE_ID_MAX];
    char type[16];   /* "gif", "photo", "article"... */
    char title[96];  /* UTF-8, cut whole */
    char line[160];  /* what it says under it, the same */
    /* its picture as Telegram holds it; still[0] 0 = it has none */
    unsigned char of_document;
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long hash_hi;
    unsigned long hash_lo;
    unsigned long dc_id;
    unsigned long ref_len;
    unsigned char ref[TG_MTPROTO_FILE_REF_MAX];
    char still[TG_MTPROTO_PHOTO_TYPE_MAX];
    unsigned long width;
    unsigned long height;
    unsigned long size;
    unsigned long film; /* a GIF's own bytes, what is above then says how to
                           ask for them, with or without a still; or 0 */
} tg_mtproto_inline_result;
typedef struct tg_mtproto_inline_page {
    unsigned long count;
    int gallery;     /* pictures side by side, not lines */
    char next[128];  /* where the next ones begin, "" = there are none */
    char button[96]; /* over the results: opens the bot, "" = there is none */
    char start[72];  /* and what it is told then */
    tg_mtproto_inline_result results[TG_MTPROTO_INLINE_MAX];
} tg_mtproto_inline_page;
/* The bot's results for some words from `offset` ("" = the first ones),
   asked in the chat peer (0 = in none). */
tg_mtproto_tl_status tg_mtproto_build_inline_results(
    tg_mtproto_tl_writer *writer, const tg_mtproto_peer_cache_entry *bot,
    const tg_mtproto_peer_cache_entry *peer, const char *words,
    const char *offset);
/* A messages.botResults after what page holds (count is not reset); one cut
   short keeps what was read before. */
tg_mtproto_tl_status tg_mtproto_parse_inline_results(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, tg_mtproto_inline_page *page);
/* One of them to a chat; bare: it does not say by way of which bot, which
   Telegram allows its own bots only. The topic, the message it answers and
   the rest are those of a messages.sendMedia. */
tg_mtproto_tl_status tg_mtproto_build_inline_send(
    tg_mtproto_tl_writer *writer, const tg_mtproto_peer_cache_entry *peer,
    const tg_mtproto_inline_result *result, int bare,
    unsigned long random_id_hi, unsigned long random_id_lo);
/* The user a contacts.resolvedPeer is about: 1 = a bot that finds things,
   what to write to it in `say`; 0 = someone or something else; -1 = the
   answer could not be read. */
int tg_mtproto_parse_inline_bot(unsigned long constructor,
                                const unsigned char *body,
                                unsigned long body_length,
                                tg_mtproto_peer_cache_entry *bot, char *say,
                                unsigned long say_size);
/* The name of the bot that finds GIFs, out of a help.getConfig's answer:
   1 = it has one; the datacenter that has the maps, 0 = not said; and the
   account's quick reaction, all zeros = not said. */
int tg_mtproto_parse_gif_bot(unsigned long constructor,
                             const unsigned char *body,
                             unsigned long body_length, char *name,
                             unsigned long size, unsigned long *map_dc,
                             tg_reaction *quick);
/* The reaction a double click gives, on every device. */
tg_mtproto_tl_status tg_mtproto_build_default_reaction(
    tg_mtproto_tl_writer *writer, const tg_reaction *what);
#endif
#if defined(TG_GUI_DEVICES_APART)
/* The sets of stickers Telegram finds for some words, each with its first
   sticker (thumb type "" = none to show). An answer cut short keeps the sets
   read before the cut. */
#define TG_MTPROTO_FOUND_SETS_MAX 24U
typedef struct tg_mtproto_found_sets {
    unsigned long count;
    tg_mtproto_sticker_set_ref sets[TG_MTPROTO_FOUND_SETS_MAX];
    tg_mtproto_document_meta cover[TG_MTPROTO_FOUND_SETS_MAX];
    tg_mtproto_sticker_thumb thumb[TG_MTPROTO_FOUND_SETS_MAX];
} tg_mtproto_found_sets;
tg_mtproto_tl_status tg_mtproto_build_find_sets(tg_mtproto_tl_writer *writer,
                                                const char *words);
tg_mtproto_tl_status tg_mtproto_parse_found_sets(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, tg_mtproto_found_sets *out);
/* The account's sets that are archived, those after one of them (0 = from
   the newest), and the ones Telegram recommends; the sets in the answer to
   either without the first `skip`, and how many there are in all; the
   account's sets in another order. `emoji`: sets of custom emoji. */
tg_mtproto_tl_status tg_mtproto_build_archived_sets(
    tg_mtproto_tl_writer *writer, int emoji, unsigned long after_hi,
    unsigned long after_lo);
tg_mtproto_tl_status tg_mtproto_build_featured_sets(
    tg_mtproto_tl_writer *writer, int emoji);
tg_mtproto_tl_status tg_mtproto_parse_shelf_sets(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, unsigned long skip, unsigned long *all,
    tg_mtproto_found_sets *out);
tg_mtproto_tl_status tg_mtproto_build_sets_order(
    tg_mtproto_tl_writer *writer, int emoji,
    const tg_mtproto_sticker_sets *sets);
/* The stickers for an emoji, into page (count reset). */
tg_mtproto_tl_status tg_mtproto_build_stickers_for(
    tg_mtproto_tl_writer *writer, const char *emoji);
tg_mtproto_tl_status tg_mtproto_parse_stickers_for(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, tg_mtproto_sticker_page *page);
/* The words Telegram has for the emoji in a language. The answer is kept as
   it came (1 = it is one) and looked through each time: the emoji whose
   words are `words` (whole = 1) or only begin with it go to `take` in UTF-8,
   which gives 0 when it wants no more. Letters match in either case. */
tg_mtproto_tl_status tg_mtproto_build_emoji_words(
    tg_mtproto_tl_writer *writer, const char *language);
int tg_mtproto_is_emoji_words(unsigned long constructor);
void tg_mtproto_find_emoji_words(const unsigned char *body,
                                 unsigned long body_length,
                                 const char *words, int whole,
                                 int (*take)(void *to, const char *emoji),
                                 void *to);
/* The custom emoji for an emoji: their ids, high and low, `most` of them at
   the most; how many, -1 = no such answer. */
tg_mtproto_tl_status tg_mtproto_build_own_emoji_for(
    tg_mtproto_tl_writer *writer, const char *emoji);
int tg_mtproto_parse_own_emoji_ids(unsigned long constructor,
                                   const unsigned char *body,
                                   unsigned long body_length,
                                   unsigned long *ids, int most);
#endif
tg_mtproto_tl_status tg_mtproto_build_messages_get_all_stickers(
    tg_mtproto_tl_writer *writer, unsigned long hash_hi,
    unsigned long hash_lo);
#if defined(TG_GUI_DEVICES_APART)
/* The same for the packs of emoji: messages.getEmojiStickers#fbfca18f. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_emoji_stickers(
    tg_mtproto_tl_writer *writer, unsigned long hash_hi,
    unsigned long hash_lo);
#endif
/* 1 read (out replaced), 0 not modified (out untouched), -1 broken */
int tg_mtproto_parse_all_stickers(unsigned long constructor,
                                  const unsigned char *body,
                                  unsigned long body_length,
                                  tg_mtproto_sticker_sets *out);
#if defined(TG_GUI_DEVICES_APART)
tg_mtproto_tl_status tg_mtproto_build_messages_get_sticker_set_named(
    tg_mtproto_tl_writer *writer, const char *name);
#endif
tg_mtproto_tl_status tg_mtproto_build_messages_get_sticker_set(
    tg_mtproto_tl_writer *writer, const tg_mtproto_sticker_set_ref *set);
/* messages.stickerSet into page (count reset); a cut answer (a box too
   small for the whole set) keeps the documents read before the cut. */
tg_mtproto_tl_status tg_mtproto_parse_sticker_set_page(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_sticker_page *page);
/* The favourite or recent stickers appended to page (count not reset, a
   document already there not taken twice). */
tg_mtproto_tl_status tg_mtproto_parse_sticker_list_page(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_sticker_page *page);
/* messages.sendMedia with inputMediaDocument#a8763ab5 of a document the
   account already has (a sticker, a saved GIF): its id, access hash and
   file reference. */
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
    unsigned long random_id_lo);
#if defined(TG_GUI_DEVICES_APART)
/* The same with inputMediaVenue#c13d1c11: a place with its name and its
   address, UTF-8. */
tg_mtproto_tl_status tg_mtproto_build_messages_send_media_venue(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, long lat_micro, long long_micro, const char *title,
    const char *address, unsigned long random_id_hi,
    unsigned long random_id_lo);
#endif
/* messages.sendMedia with inputMediaGeoPoint#f9c44144 of
   inputGeoPoint#48222faf: latitude and longitude in millionths of a
   degree (no floating point on these lanes). */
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
    unsigned long random_id_lo);
/* messages.sendMedia with inputMediaDice#e66fbf7b (the throw's emoji,
   UTF-8) or inputMediaContact#f8ab7dfb (number, names UTF-8, no vCard;
   number and first name must not be empty). 0.9 step 12. */
tg_mtproto_tl_status tg_mtproto_build_messages_send_media_dice(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *emoticon_utf8,
    unsigned long random_id_hi,
    unsigned long random_id_lo);
tg_mtproto_tl_status tg_mtproto_build_messages_send_media_contact(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *phone,
    const char *first_utf8,
    const char *last_utf8,
    unsigned long random_id_hi,
    unsigned long random_id_lo);
/* A TL double (IEEE 754, high and low words) from millionths and back,
   in integer arithmetic. Good to the millionth for |value| < 2^20. */
void tg_mtproto_double_from_micro(long micro, unsigned long *hi,
                                  unsigned long *lo);
long tg_mtproto_double_to_micro(unsigned long hi, unsigned long lo);
/* "45.4642, 9.19" (a comma, a space or both between; up to six decimals;
   a minus for south and west) as millionths. 1 = read and in range
   (latitude within 90, longitude within 180), 0 = not coordinates. */
int tg_mtproto_parse_coordinates(const char *text, long *lat_micro,
                                 long *long_micro);
/* "45.46420, 9.19000" for a place, out at least 32 bytes. */
void tg_mtproto_format_coordinates(long lat_micro, long long_micro,
                                   char *out);
/* messages.forwardMessages with drop_author (flags.11): the next forwards
   go as copies, without "Forwarded from". 0 sets it back. */
void tg_mtproto_forward_set_copy(int on);
#if defined(TG_GUI_DEVICES_APART)
/* How the next forwards go, read together with what was set for the next
   text (silent, at a time): hide 1 without who wrote them, 2 without their
   captions either; topic = to the topic of tg_mtproto_send_set_topic. hide
   -1 sets it all back. */
void tg_mtproto_forward_set_how(int hide, int topic);
/* The next texts go without a preview of their links. 0 sets it back. */
void tg_mtproto_send_no_webpage(int on);
/* The next edits are of a message that waits, to go at `when` (0 = of one
   sent); such a message at another time; photos and videos covered. */
void tg_mtproto_edit_set_later(unsigned long when);
tg_mtproto_tl_status tg_mtproto_build_later_move(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id, unsigned long when);
void tg_mtproto_send_set_spoiler(int on);
/* invert_media of what is sent or changed next: a caption goes over its
   picture, the preview of a link over the words. */
void tg_mtproto_send_set_above(int on);
/* The next photo or video goes away `seconds` after it was opened, or as
   soon as it is closed (TG_MTPROTO_SEEN_ONCE); 0 = it stays. Another kind
   of file is refused then. */
#define TG_MTPROTO_SEEN_ONCE 0x7fffffffUL
void tg_mtproto_send_set_ttl(unsigned long seconds);
/* The next searches of a chat find only what one user wrote: a message of
   theirs in that chat (0 = the user is known by the hash), the id and the
   access hash, two words each. 0 = of everybody again. */
void tg_mtproto_search_set_from(const unsigned long *from);
/* "10 seconds", "3 days": a length of time as Telegram names them. UTF-8. */
void tg_mtproto_period_text(char *out, unsigned long size,
                            unsigned long seconds);
/* The next searches of all chats look in: 0 all, 1 those with people, 2
   groups, 3 channels. */
void tg_mtproto_search_global_kind(int kind);
/* All the messages of a chat, which stays: `everyone` = for the others as
   well (of a channel or its group; of a chat with a person). The answer of
   one that is no channel says how many are left, as of deleteHistory. */
tg_mtproto_tl_status tg_mtproto_build_clear_history(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, int has_hash, int everyone);
/* The link of a message of a channel or a supergroup; thread = with its
   topic or its post in it. */
tg_mtproto_tl_status tg_mtproto_build_export_message_link(
    tg_mtproto_tl_writer *writer, unsigned long id_hi, unsigned long id_lo,
    unsigned long hash_hi, unsigned long hash_lo, unsigned long message_id,
    int thread);
tg_mtproto_tl_status tg_mtproto_parse_message_link(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, char *out, unsigned long size);
/* What Telegram would show under a text (UTF-8) for its first link. */
tg_mtproto_tl_status tg_mtproto_build_web_page_preview(
    tg_mtproto_tl_writer *writer, const char *text);
tg_mtproto_tl_status tg_mtproto_parse_web_page_preview(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, tg_mtproto_web_page *out);
#endif

/* messages.getDialogUnreadMarks and its Vector<DialogPeer> reply. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_dialog_unread_marks(
    tg_mtproto_tl_writer *writer);
tg_mtproto_tl_status tg_mtproto_parse_dialog_unread_marks(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_dialog_peer_list *out);

/* Drafts. messages.saveDraft with plain text (an empty text deletes the
   draft), messages.getAllDrafts, and one updateDraftMessage read from the
   reader just past its constructor: the chat, the text (cut to the buffer,
   *was_cut says so), *has_text 0 when the draft was deleted. A topic's
   draft or one this client cannot read fails. */
tg_mtproto_tl_status tg_mtproto_build_messages_save_draft(
    tg_mtproto_tl_writer *writer,
    const char *message,
    unsigned long reply_to, /* the message the draft answers, 0 = none */
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);
tg_mtproto_tl_status tg_mtproto_build_messages_get_all_drafts(
    tg_mtproto_tl_writer *writer);
tg_mtproto_tl_status tg_mtproto_read_update_draft(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_dialog_peer *peer,
    int *has_text,
    char *text,
    unsigned long text_size,
    int *was_cut,
    unsigned long *date,
    unsigned long *reply_to);
/* The same, a forum topic's draft too: *topic_id its topic (top_msg_id),
   0 for a whole chat's. The reader above fails on a topic's draft. */
tg_mtproto_tl_status tg_mtproto_read_update_draft_topic(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_dialog_peer *peer,
    int *has_text,
    char *text,
    unsigned long text_size,
    int *was_cut,
    unsigned long *date,
    unsigned long *reply_to,
    unsigned long *topic_id); /* may be 0; 0 = no reply */
/* account.updateNotifySettings for one chat's mute alone (mute_until: a
   Unix time, 0 unmutes, 0x7fffffff forever), and an updateNotifySettings
   read from the reader just past its constructor into the same table
   tg_mtproto_peer_notify_get reads (OK = one chat's settings, kept). */
tg_mtproto_tl_status tg_mtproto_build_account_update_notify_mute(
    tg_mtproto_tl_writer *writer,
    unsigned long mute_until,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);
tg_mtproto_tl_status tg_mtproto_read_update_notify_settings(
    tg_mtproto_tl_reader *reader);
/* account.getNotifySettings for one chat, and its PeerNotifySettings
   answer (the whole object, constructor first) kept for that chat in the
   table tg_mtproto_peer_notify_get reads. */
tg_mtproto_tl_status tg_mtproto_build_account_get_notify_settings(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);
tg_mtproto_tl_status tg_mtproto_peer_notify_keep(
    const unsigned char *settings, unsigned long length,
    unsigned long peer_constructor, unsigned long id_hi, unsigned long id_lo);

/* The next messages.sendMessage built clears the chat's draft too (on) or
   leaves it (off, the default). */
void tg_mtproto_send_set_clear_draft(int on);
/* The text messages sent from now on carry silent:flags.5 (no sound on
   the other side) until this is called again with 0. */
void tg_mtproto_send_set_silent(int on);
/* schedule_date:flags.10 of messages.sendMessage: the sends
   that follow wait on Telegram until `when` (Unix time) before they go;
   0 = they go at once. Set for the sends that follow, until cleared. */
void tg_mtproto_send_set_schedule(unsigned long when);
#if defined(TG_GUI_DEVICES_APART)
/* The effect the texts and files sent from now on come with, 0 = none:
   effect:flags.18 of messages.sendMessage, sendMedia and sendMultiMedia. */
void tg_mtproto_send_set_effect(unsigned long id_hi, unsigned long id_lo);

/* An effect a message can come with: its emoji (0 = one there is no drawing
   of), and what plays over the chat, a document of its own (`film`) or the
   video thumb of its sticker. */
typedef struct tg_mtproto_effect {
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long face;
    unsigned long sticker_hi;
    unsigned long sticker_lo;
    unsigned long film_hi; /* 0 = none */
    unsigned long film_lo;
    int premium;
} tg_mtproto_effect;
tg_mtproto_tl_status tg_mtproto_build_messages_get_available_effects(
    tg_mtproto_tl_writer *writer, unsigned long hash);
/* Its answer: each effect given to `effect`, then each document to `doc`.
   Returns how many effects, 0 = the same as when `*hash` was read, -1 = it
   does not read. */
int tg_mtproto_parse_available_effects(
    unsigned long constructor, const unsigned char *body,
    unsigned long body_length, unsigned long *hash,
    void (*effect)(const tg_mtproto_effect *what),
    void (*doc)(const tg_mtproto_document_meta *what));
/* The days with a photo or a film in a chat, newest first; 0 and 0 to begin
   with, then the min_id and min_date of the answer before. */
tg_mtproto_tl_status tg_mtproto_build_search_calendar(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long id_hi, unsigned long id_lo, unsigned long hash_hi,
    unsigned long hash_lo, int has_hash, unsigned long offset_id,
    unsigned long offset_date);
/* Its answer: how many days it has, with *messages where the messages that
   stand for them begin, or -1 = it does not read. */
int tg_mtproto_parse_search_calendar(unsigned long constructor,
                                     const unsigned char *body,
                                     unsigned long body_length,
                                     unsigned long *min_id,
                                     unsigned long *min_date,
                                     unsigned long *messages);
#endif
#if !defined(TG_NO_GUI)
/* The part of the answered message a reply quotes (UTF-8, quote_text of
   inputReplyToMessage), for the sends that follow; 0 or "" = none. One
   that does not fit is none, never one cut short. */
#define TG_MTPROTO_SEND_QUOTE_MAX 1024
void tg_mtproto_send_set_quote(const char *utf8);
#endif

/* The mentions by name the next messages.sendMessage built carries: where
   each name is in its text (UTF-16 units) and whose it is. None (0, 0)
   takes them away again. */
#define TG_MTPROTO_SEND_MENTIONS_MAX 4
typedef struct tg_mtproto_send_mention {
    unsigned long offset;
    unsigned long length;
    unsigned long user_id_hi;
    unsigned long user_id_lo;
    unsigned long access_hash_hi;
    unsigned long access_hash_lo;
} tg_mtproto_send_mention;
void tg_mtproto_send_set_mentions(const tg_mtproto_send_mention *list,
                                  int count);

/* The people the messages read while armed name by name
   (messageEntityMentionName): whose, and the words that name them, UTF-8
   as they came. Arming empties the list; an edit arms it around the
   reading of its message. */
typedef struct tg_mtproto_mention_name {
    unsigned long user_hi;
    unsigned long user_lo;
    char name[64];
} tg_mtproto_mention_name;
void tg_mtproto_mention_capture(int on);
int tg_mtproto_mention_names(const tg_mtproto_mention_name **list);

/* The formatting the next messages.sendMessage built carries: where each
   styled stretch is in its text (UTF-16 units), in the order of the text.
   None (0, 0) takes it away again. A block (PRE) may name its language
   and a link (LINK) carries its address: `arg`, `arg_len` bytes that must
   stay where they are until the message is built. */
#if defined(TG_GUI_DEVICES_APART)
#define TG_MTPROTO_SEND_STYLES_MAX 100 /* custom emoji are among them */
#else
#define TG_MTPROTO_SEND_STYLES_MAX 16
#endif
#define TG_MTPROTO_STYLE_BOLD 1UL    /* messageEntityBold#bd610bc9 */
#define TG_MTPROTO_STYLE_ITALIC 2UL  /* messageEntityItalic#826f8b60 */
#define TG_MTPROTO_STYLE_CODE 3UL    /* messageEntityCode#28a20571 */
#define TG_MTPROTO_STYLE_PRE 4UL     /* messageEntityPre#73924be0 */
#define TG_MTPROTO_STYLE_STRIKE 5UL  /* messageEntityStrike#bf0693d4 */
#define TG_MTPROTO_STYLE_SPOILER 6UL /* messageEntitySpoiler#32ca960f */
#define TG_MTPROTO_STYLE_LINK 7UL    /* messageEntityTextUrl#76a6d327 */
#define TG_MTPROTO_STYLE_UNDERLINE 8UL /* messageEntityUnderline#9c4e7e8b */
#define TG_MTPROTO_STYLE_QUOTE 10UL  /* messageEntityBlockquote#f1ccaaac */
#define TG_MTPROTO_STYLE_OWN_EMOJI 9UL /* messageEntityCustomEmoji#c8cf05f8,
                                          its slot in arg_len, no arg */
typedef struct tg_mtproto_send_style {
    unsigned long kind; /* TG_MTPROTO_STYLE_* */
    unsigned long offset;
    unsigned long length;
    const char *arg;       /* PRE: the language; LINK: the address */
    unsigned long arg_len; /* 0 = none */
} tg_mtproto_send_style;
void tg_mtproto_send_set_styles(const tg_mtproto_send_style *list,
                                int count);

/* messages.deleteHistory (not for a channel): for this account only, or
   with revoke for the other side of a private chat too; and the offset
   its messages.affectedHistory reply leaves to delete. */
tg_mtproto_tl_status tg_mtproto_build_messages_delete_history(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    int revoke);
tg_mtproto_tl_status tg_mtproto_parse_affected_history_offset(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    unsigned long *offset);

/* Leaves a channel or supergroup (channels.leaveChannel) or a basic group
   (messages.deleteChatUser with inputUserSelf). */
tg_mtproto_tl_status tg_mtproto_build_leave_peer(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);

/* The chat's pinned messages, newest pin first (messages.search with no
   words and the pinned filter); limit 1 gives the one under the header. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_pinned(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long limit);

/* A chat's messages of one kind, newest first (0.9 step 12): 1 photos,
   2 videos, 3 files, 4 links, 5 voice, 6 music, 7 pinned, 8 GIFs;
   `query_utf8` narrows it and may be "" or NULL; below offset_id when it
   is not 0; topic_id 0 = the whole chat. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_kind(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *query_utf8,
    int kind,
    unsigned long offset_id,
    unsigned long limit,
    unsigned long topic_id);

/* The files of a chat, newest first (messages.search with the document
   filter); `query_utf8` narrows it and may be "" or NULL. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_documents(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const char *query_utf8,
    unsigned long limit);

/* Unread mentions. messages.getUnreadMentions answers like a history
   page with the unread messages that mention this account (offset_id 1
   with add_offset -limit gives the oldest ones first, as the official
   desktop client asks them); and one message's mention marked as read
   (messages.readMessageContents, or channels.readMessageContents in a
   channel or supergroup). */
#if defined(TG_GUI_DEVICES_APART)
/* The oldest message of the account's own with reactions (or, votes, its
   oldest poll with votes) not seen yet; and all the mentions (what 0), the
   reactions (1) or the votes (2) of a chat read. `peer` is its constructor,
   its id and its access hash, two words each. */
tg_mtproto_tl_status tg_mtproto_build_next_unread_reaction(
    tg_mtproto_tl_writer *writer, const unsigned long *peer,
    int has_access_hash, int votes);
tg_mtproto_tl_status tg_mtproto_build_read_marks(
    tg_mtproto_tl_writer *writer, const unsigned long *peer,
    int has_access_hash, int what);
#endif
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
    unsigned long limit);
tg_mtproto_tl_status tg_mtproto_build_read_message_contents(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long message_id);
tg_mtproto_tl_status tg_mtproto_build_read_message_contents_list(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const unsigned long *message_ids,
    unsigned long count);

/* messages.updatePinnedMessage: pin or unpin one message; one_side keeps
   a private chat's pin to this account alone, silent pins without
   notifying the members. */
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
    int has_access_hash);

/* messages.search in one chat (no filter, newest first, below offset_id
   when non-zero). query_utf8 must be non-empty. */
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
    unsigned long limit);
/* The same inside one topic of a forum (top_msg_id, flags.1); 0 = the
   whole chat. */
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
    unsigned long topic_id);

/* 0.9 step 12, Saved Messages by origin: the chats saved messages came from
   (messages.getSavedDialogs, the newest `limit`), the peers of its answer
   in order (at most max), and the saved messages from one of them
   (messages.search with saved_peer_id). See tg_mtproto_login.c. */
tg_mtproto_tl_status tg_mtproto_build_messages_get_saved_dialogs(
    tg_mtproto_tl_writer *writer,
    unsigned long limit);
tg_mtproto_tl_status tg_mtproto_parse_saved_dialogs(
    unsigned long result_constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_dialog_peer *out,
    unsigned long max,
    unsigned long *count);
tg_mtproto_tl_status tg_mtproto_build_messages_search_saved(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    const tg_mtproto_peer_cache_entry *from,
    unsigned long offset_id,
    unsigned long limit);

/* The account's calls, newest first (messages.search over no chat with the
   calls filter), below offset_id when it is not 0. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_calls(
    tg_mtproto_tl_writer *writer,
    unsigned long offset_id,
    unsigned long limit);

/* messages.searchGlobal: the same text search across every chat of the
   account, first page, newest first. query_utf8 must be non-empty. */
tg_mtproto_tl_status tg_mtproto_build_messages_search_global(
    tg_mtproto_tl_writer *writer,
    const char *query_utf8,
    unsigned long limit);
/* A later page of it: the next_rate of the page before (the list's
   next_rate) and the chat and id of that page's last message. A
   peer_constructor of 0 asks from the top, as the function above. */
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
    unsigned long offset_id);

/* channels.getParticipants(channelParticipantsRecent) for a supergroup -- resolves
   member id->name for the typing indicator. The reply carries users:Vector<User>. */
tg_mtproto_tl_status tg_mtproto_build_channels_get_participants_recent(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long limit);

/* The same with the search filter: the members whose name or username
   begins with query_utf8. */
tg_mtproto_tl_status tg_mtproto_build_channels_get_participants_search(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const char *query_utf8,
    unsigned long limit);

tg_mtproto_tl_status tg_mtproto_build_messages_get_peer_dialogs(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash);

tg_mtproto_tl_status tg_mtproto_build_messages_send_self(
    tg_mtproto_tl_writer *writer,
    const char *message,
    unsigned long reply_to_msg_id,
    unsigned long random_id_hi,
    unsigned long random_id_lo);

tg_mtproto_tl_status tg_mtproto_build_messages_send_user(
    tg_mtproto_tl_writer *writer,
    unsigned long user_id_hi,
    unsigned long user_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const char *message,
    unsigned long reply_to_msg_id,
    unsigned long random_id_hi,
    unsigned long random_id_lo);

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
    unsigned long random_id_lo);

/* messages.forwardMessages#13704a7c (layer 236), flags=0: several messages
   of one chat in one request, in the order given, a random id each. Both
   endpoints use the same peer-constructor convention as send/getHistory. */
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
    int to_has_access_hash);

/* The same for one message. */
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
    int to_has_access_hash);

/* messages.editMessage#b106e66c: edit an own message's text (flags.11 message,
   peer, id, message). */
/* Avatar v2: upload.getFile of a peer's small (160px) profile photo via the
   inputPeerPhotoFileLocation shortcut. offset is a TL long (hi word 0). */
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
    unsigned long limit);

/* Parses upload.file (type+mtime skipped, bytes out); recognizes
   upload.fileCdnRedirect via *cdn_redirect=1 (OK, no bytes). */
tg_mtproto_tl_status tg_mtproto_parse_upload_file(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    const unsigned char **bytes,
    unsigned long *bytes_length,
    int *cdn_redirect);

/* 0.9: drop a peer's thumb and photo id from the capture store. */
void tg_mtproto_avatar_forget(unsigned long id_hi, unsigned long id_lo);

/* Avatar meta for a peer id from the capture store: photo_id + dc. 1=found. */
int tg_mtproto_avatar_meta_lookup(unsigned long id_hi, unsigned long id_lo,
                                  unsigned long *photo_id_hi,
                                  unsigned long *photo_id_lo,
                                  unsigned long *dc_id);

tg_mtproto_tl_status tg_mtproto_build_messages_edit_message(
    tg_mtproto_tl_writer *writer,
    unsigned long peer_constructor,
    unsigned long peer_id_hi,
    unsigned long peer_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    int has_access_hash,
    unsigned long message_id,
    const char *message);

#if defined(TG_GUI_DEVICES_APART)
/* The same message with another file in it, gone up in parts, and its
   caption: messages.editMessage#b106e66c flags:# ... peer:InputPeer id:int
   message:flags.11?string media:flags.14?InputMedia ...
   entities:flags.3?Vector<MessageEntity> ... = Updates. A photo has no
   mime_type (0). */
tg_mtproto_tl_status tg_mtproto_build_messages_edit_media(
    tg_mtproto_tl_writer *writer, unsigned long peer_constructor,
    unsigned long peer_id_hi, unsigned long peer_id_lo,
    unsigned long access_hash_hi, unsigned long access_hash_lo,
    int has_access_hash, unsigned long message_id, unsigned long file_id_hi,
    unsigned long file_id_lo, unsigned long file_parts, const char *file_name,
    const char *mime_type, int big_file, const char *caption);
#endif

/* messages.deleteMessages#e58e95d2: delete one message (revoke = for everyone).
   For channels/supergroups use the channels.* form below. */
/* Several messages in one request (the single forms below are these with
   one id). */
tg_mtproto_tl_status tg_mtproto_build_messages_delete_messages_list(
    tg_mtproto_tl_writer *writer,
    int revoke,
    const unsigned long *message_ids,
    unsigned long count);
tg_mtproto_tl_status tg_mtproto_build_channels_delete_messages_list(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    const unsigned long *message_ids,
    unsigned long count);

tg_mtproto_tl_status tg_mtproto_build_messages_delete_messages(
    tg_mtproto_tl_writer *writer,
    int revoke,
    unsigned long message_id);

/* channels.deleteMessages#84c1fd4e: delete one message in a channel/supergroup. */
tg_mtproto_tl_status tg_mtproto_build_channels_delete_messages(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long message_id);

tg_mtproto_tl_status tg_mtproto_build_msgs_ack(
    tg_mtproto_tl_writer *writer,
    const unsigned long *msg_id_hi,
    const unsigned long *msg_id_lo,
    unsigned long msg_id_count);

tg_mtproto_tl_status tg_mtproto_parse_rpc_result(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_rpc_result *out);

tg_mtproto_tl_status tg_mtproto_parse_rpc_error(
    const unsigned char *body,
    unsigned long body_length,
    long *error_code,
    char *error_message,
    unsigned long error_message_size);

tg_mtproto_tl_status tg_mtproto_parse_bad_msg_notification(
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_bad_msg_notification *out);

tg_mtproto_tl_status tg_mtproto_parse_auth_sent_code(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_sent_code *out);

tg_mtproto_tl_status tg_mtproto_parse_config_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_config_summary *out);

tg_mtproto_tl_status tg_mtproto_parse_account_password_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_password_summary *out);

tg_mtproto_tl_status tg_mtproto_parse_user_vector_first(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_user_summary *out);

/* users.getUsers#d91a548 id:Vector<InputUser> with one
   inputUserFromMessage#1da448e2 peer:InputPeer msg_id:int user_id:long:
   the full user of someone, named by a message of theirs in a chat. A
   group's history brings its senders as "min" users, whose access hash
   opens no chat; this is how the usable one is asked for. */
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
    unsigned long user_id_lo);

tg_mtproto_tl_status tg_mtproto_parse_dialogs_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_dialogs_summary *out);

tg_mtproto_tl_status tg_mtproto_parse_dialog_peer_list(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_dialog_peer_list *out);

tg_mtproto_tl_status tg_mtproto_parse_dialog_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out);

tg_mtproto_tl_status tg_mtproto_parse_resolved_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out);
tg_mtproto_tl_status tg_mtproto_parse_contacts_search_peer_cache(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_peer_cache *out);

const char *tg_mtproto_peer_constructor_name(unsigned long constructor);

tg_mtproto_tl_status tg_mtproto_parse_messages_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_messages_summary *out);

/* Parses one TL Message from the reader (the same core the history list
   parser uses); out_dest, when non-null, receives the message's peer_id --
   the chat it belongs to. Used by the chat's update-push collector. */
tg_mtproto_tl_status tg_mtproto_read_update_message_text(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_message_text *out,
    tg_mtproto_dialog_peer *out_dest);

/* The same walk, and page_out (optional) receives the message's
   messageMediaWebPage as tg_mtproto_read_web_page leaves it: pending with its
   id, or complete with the preview lines and photo, or all zero when the
   message carries no link. A send answer is read this way, because a page
   Telegram already had cached comes back complete right there and no
   updateWebPage follows it. */
tg_mtproto_tl_status tg_mtproto_read_update_message_page(
    tg_mtproto_tl_reader *reader,
    tg_mtproto_message_text *out,
    tg_mtproto_dialog_peer *out_dest,
    tg_mtproto_web_page *page_out);

/* Scans forward from fallback_offset for the next TL Message constructor
   (the history walker's recovery step, exported for other Vector<Message>
   walkers). Returns non-zero when the reader was repositioned. */
int tg_mtproto_resync_message_text(tg_mtproto_tl_reader *reader,
                                   unsigned long fallback_offset);

/* updates.state / updates.getDifference (gap handling, layer 214). */
typedef struct tg_mtproto_updates_state {
    unsigned long pts;
    unsigned long qts;
    unsigned long date;
    unsigned long seq;
} tg_mtproto_updates_state;

tg_mtproto_tl_status tg_mtproto_build_updates_get_state(
    tg_mtproto_tl_writer *writer);

tg_mtproto_tl_status tg_mtproto_build_updates_get_difference(
    tg_mtproto_tl_writer *writer,
    unsigned long pts,
    unsigned long date,
    unsigned long qts,
    unsigned long pts_total_limit);

/* updates.getChannelDifference: a channel caught up after a gap. */
tg_mtproto_tl_status tg_mtproto_build_updates_get_channel_difference(
    tg_mtproto_tl_writer *writer,
    unsigned long channel_id_hi,
    unsigned long channel_id_lo,
    unsigned long access_hash_hi,
    unsigned long access_hash_lo,
    unsigned long pts,
    unsigned long limit);

#define TG_MTPROTO_CHANNEL_DIFF_BAD 0
#define TG_MTPROTO_CHANNEL_DIFF_EMPTY 1
#define TG_MTPROTO_CHANNEL_DIFF_SOME 2
#define TG_MTPROTO_CHANNEL_DIFF_TOO_LONG 3

int tg_mtproto_parse_channel_difference_head(unsigned long constructor,
                                             const unsigned char *body,
                                             unsigned long body_length,
                                             int *final_out,
                                             unsigned long *pts_out);

tg_mtproto_tl_status tg_mtproto_parse_updates_state(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_updates_state *out);

#define TG_MTPROTO_UPDATES_DIFFERENCE_EMPTY_CONSTRUCTOR 0x5d75a138UL
#define TG_MTPROTO_UPDATES_DIFFERENCE_CONSTRUCTOR 0x00f49ca0UL
#define TG_MTPROTO_UPDATES_DIFFERENCE_SLICE_CONSTRUCTOR 0xa8fb1981UL
#define TG_MTPROTO_UPDATES_DIFFERENCE_TOO_LONG_CONSTRUCTOR 0x4afe8f6dUL
/* Layer 236: updates.difference#b78fca40 and updates.differenceSlice
   #07c52f53 open with flags:# topics:flags.0?Vector<ForumTopic>. */
#define TG_MTPROTO_UPDATES_DIFFERENCE_CONSTRUCTOR_236 0xb78fca40UL
#define TG_MTPROTO_UPDATES_DIFFERENCE_SLICE_CONSTRUCTOR_236 0x07c52f53UL

/* Where new_messages starts in an updates.difference or differenceSlice
   body (its constructor read), either layer: 1 and *offset (0 but for the
   layer-236 forms), or 0 when a layer-236 head cannot be walked. */
int tg_mtproto_difference_messages_at(unsigned long constructor,
                                      const unsigned char *body,
                                      unsigned long body_length,
                                      unsigned long *offset);

tg_mtproto_tl_status tg_mtproto_parse_message_text_list(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_message_text_list *out);
tg_mtproto_tl_status tg_mtproto_parse_message_text_list_dests(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_message_text_list *out,
    tg_mtproto_dialog_peer *dests);

/* The line a service message reads as, in the words of the official clients:
   "Anna added Marco", "You pinned a message", "Marco joined Telegram".
   actor is who acted (NULL or "" when unknown), actor_is_self makes it "You",
   target is the user the action names (NULL or "" when unknown). An action
   without a wording of its own still gives a short generic line. */
void tg_mtproto_service_text(const tg_mtproto_message_text *message,
                             const char *actor, int actor_is_self,
                             const char *target, char *out,
                             unsigned long out_size);

/* 1 = an incoming message whose mention of this account Telegram still
   counts as unread (mentioned and media_unread). */
int tg_mtproto_message_mention_unread(const tg_mtproto_message_text *message);

/* 1 = an rpc_error with which Telegram has closed the session for good
   (AUTH_KEY_DUPLICATED, AUTH_KEY_UNREGISTERED, AUTH_KEY_INVALID,
   SESSION_REVOKED, SESSION_EXPIRED): only a new login helps. */
int tg_mtproto_rpc_error_ends_session(const char *error_message);

/*
 * Extracts users/chats/channels referenced by a messages.* response into a peer
 * cache, so a group history can resolve each message's from_id to a name.
 */
void tg_mtproto_parse_message_peers(const unsigned char *body,
                                    unsigned long body_length,
                                    tg_mtproto_peer_cache *out);

/* A single sender from the users carried by an updates/difference container.
   No cache is filled. Names are UTF-8 and always cut on a character boundary. */
/* The message `message_id` of the chat `peer` inside a reply body (a page
   of dialogs carries the top message of each one): 1 = found, `out` holds
   it; 0 = not there, `out` zeroed. */
int tg_mtproto_find_message_text(const unsigned char *body,
                                 unsigned long body_length,
                                 unsigned long peer_constructor,
                                 unsigned long peer_id_hi,
                                 unsigned long peer_id_lo,
                                 unsigned long message_id,
                                 tg_mtproto_message_text *out);
/* The messages of a reply body one after the other: looks from *pos on,
   1 = `out` holds the next one and `dest` its chat (and *pos is past its
   start), 0 = no more. */
int tg_mtproto_next_message_text(const unsigned char *body,
                                 unsigned long body_length,
                                 unsigned long *pos,
                                 tg_mtproto_message_text *out,
                                 tg_mtproto_dialog_peer *dest);
/* When the user `id` of a reply body was last here: 1 = found among the
   body's users, with a status or as a bot (*is_bot, when asked); *kind is
   a TG_MTPROTO_USER_STATUS_* and *when its time (online, offline). 0 =
   not there, or a person who came without a status. */
int tg_mtproto_find_user_status(const unsigned char *body,
                                unsigned long body_length,
                                unsigned long id_hi, unsigned long id_lo,
                                int *kind, unsigned long *when, int *is_bot);
/* updateUserStatus#e5bdf8de user_id:long status:UserStatus, the reader
   just past the constructor: 1 = read, and it is a status Telegram can
   send. */
int tg_mtproto_read_update_user_status(tg_mtproto_tl_reader *reader,
                                       unsigned long *id_hi,
                                       unsigned long *id_lo, int *kind,
                                       unsigned long *when);
int tg_mtproto_find_user_name(const unsigned char *body,
                              unsigned long body_length,
                              unsigned long id_hi, unsigned long id_lo,
                              char *name, unsigned long name_size);
void tg_mtproto_copy_utf8_name(char *dest, unsigned long size, const char *src);

tg_mtproto_tl_status tg_mtproto_parse_updates_summary(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_updates_summary *out);

/* Parses a bare updateReadHistoryOutbox#2f2f21bf body into peer + max_id (the
   read cursor for our sent messages). For real-time read receipts (5c). */
tg_mtproto_tl_status tg_mtproto_parse_update_read_history_outbox(
    const unsigned char *body, unsigned long body_length,
    tg_mtproto_dialog_peer *out_peer, unsigned long *out_max_id);

/* Same, but from a reader already past the updateReadHistoryOutbox constructor
   (used by the live update-stream dispatch). */
tg_mtproto_tl_status tg_mtproto_read_update_read_history_outbox(
    tg_mtproto_tl_reader *reader, tg_mtproto_dialog_peer *out_peer,
    unsigned long *out_max_id);

int tg_mtproto_is_auth_authorization_constructor(unsigned long constructor);
/* A forgotten cloud password, while logging in: a code to the recovery
   email (auth.requestPasswordRecovery#d897bc66, answered with
   auth.passwordRecovery#137948a5 email_pattern), and that code taken
   (auth.recoverPassword#37096c70, flags 0: the password is removed and
   the login done, answered with an auth.Authorization). The reader puts
   the pattern ("j*****@g****.com") in `out`: 1 = it was that answer. */
tg_mtproto_tl_status tg_mtproto_build_auth_request_password_recovery(
    tg_mtproto_tl_writer *writer);
int tg_mtproto_parse_password_recovery(unsigned long constructor,
                                       const unsigned char *body,
                                       unsigned long body_length, char *out,
                                       unsigned long size);
tg_mtproto_tl_status tg_mtproto_build_auth_recover_password(
    tg_mtproto_tl_writer *writer, const char *code);
/* Another address for the sign-in codes: account.sendVerifyEmailCode, then
   (code not 0) account.verifyEmail. */
tg_mtproto_tl_status tg_mtproto_build_login_email(
    tg_mtproto_tl_writer *writer, const char *email, const char *code);

/* QR login (auth.exportLoginToken / auth.importLoginToken). A token at most
   144 bytes long keeps the link inside a version 10 QR code. */
#define TG_MTPROTO_LOGIN_TOKEN_CONSTRUCTOR 0x629f1980UL
#define TG_MTPROTO_LOGIN_TOKEN_MIGRATE_CONSTRUCTOR 0x068e9916UL
#define TG_MTPROTO_LOGIN_TOKEN_SUCCESS_CONSTRUCTOR 0x390d5c5eUL
#define TG_MTPROTO_UPDATE_LOGIN_TOKEN_CONSTRUCTOR 0x564fe691UL
#define TG_MTPROTO_LOGIN_TOKEN_MAX 144UL

typedef struct tg_mtproto_login_token {
    unsigned long constructor;   /* which of the three answers */
    unsigned long expires;       /* auth.loginToken: unix time */
    unsigned long dc_id;         /* auth.loginTokenMigrateTo */
    unsigned long authorization; /* auth.loginTokenSuccess: its constructor */
    unsigned long token_length;
    unsigned char token[TG_MTPROTO_LOGIN_TOKEN_MAX];
} tg_mtproto_login_token;

tg_mtproto_tl_status tg_mtproto_build_auth_export_login_token(
    tg_mtproto_tl_writer *writer,
    unsigned long api_id,
    const char *api_hash);
tg_mtproto_tl_status tg_mtproto_build_auth_import_login_token(
    tg_mtproto_tl_writer *writer,
    const unsigned char *token,
    unsigned long token_length);
tg_mtproto_tl_status tg_mtproto_parse_login_token(
    unsigned long constructor,
    const unsigned char *body,
    unsigned long body_length,
    tg_mtproto_login_token *out);
/* tg://login?token=<base64url, no padding>: 0 = done, 2 = no room. */
int tg_mtproto_login_token_url(const unsigned char *token,
                               unsigned long token_length, char *out,
                               unsigned long out_size);

#if defined(TG_GUI_DEVICES_APART)
/* Stories, for a front end that shows them (layer 236). */
typedef struct tg_mtproto_story_peer { /* whose, as the requests name them */
    unsigned long constructor; /* TG_MTPROTO_PEER_* */
    unsigned long id_hi;
    unsigned long id_lo;
    unsigned long hash_hi;
    unsigned long hash_lo;
    int has_hash;
} tg_mtproto_story_peer;

#define TG_MTPROTO_STORY_BARE 0  /* its number and dates only came */
#define TG_MTPROTO_STORY_PHOTO 1
#define TG_MTPROTO_STORY_VIDEO 2
#define TG_MTPROTO_STORY_OTHER 3 /* nothing that can be shown here */
#define TG_MTPROTO_STORY_LIVE 4  /* a broadcast going on now */
#define TG_MTPROTO_STORY_GONE 5
#define TG_MTPROTO_STORY_CAPTION 1024U
#define TG_MTPROTO_STORIES_STATE 256U
typedef struct tg_mtproto_story {
    int what; /* TG_MTPROTO_STORY_* */
    unsigned long id;
    unsigned long date;
    unsigned long expires;
    int close_friends;
    int noforwards;
    int pinned;
    int own;
    unsigned long seconds; /* a video's */
    unsigned long width;
    unsigned long height;
    unsigned long sent; /* the reaction this account sent, 0 = none... */
    unsigned long sent_hi; /* ...or a custom emoji's document */
    unsigned long sent_lo;
    unsigned long views; /* how many saw it, and reacted, if Telegram says */
    unsigned long loved;
    char caption[TG_MTPROTO_STORY_CAPTION]; /* UTF-8, cut to that */
    tg_mtproto_photo_meta photo;   /* the photo, or a video's still */
    tg_mtproto_document_meta film; /* the copy this program plays best */
} tg_mtproto_story;

/* Who is given what an answer holds: each person, then their stories. An
   answer about one person's stories by their numbers names nobody. */
typedef struct tg_mtproto_story_sink {
    void *data;
    void (*person)(void *data, unsigned long constructor,
                   unsigned long id_hi, unsigned long id_lo,
                   unsigned long read_id);
    void (*story)(void *data, const tg_mtproto_story *story);
} tg_mtproto_story_sink;

typedef struct tg_mtproto_stories_head {
    int has_more;
    int lost; /* stories that could not be read */
    unsigned long total;
    char state[TG_MTPROTO_STORIES_STATE]; /* for the next question */
} tg_mtproto_stories_head;

/* `state`: of the answer before, 0 or "" = none; `next`: what follows it,
   else what has changed since. */
tg_mtproto_tl_status tg_mtproto_build_stories_get_all(
    tg_mtproto_tl_writer *writer, int next, const char *state);
tg_mtproto_tl_status tg_mtproto_build_stories_get_peer(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who);
tg_mtproto_tl_status tg_mtproto_build_stories_get_pinned(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who,
    unsigned long offset_id, unsigned long limit);
tg_mtproto_tl_status tg_mtproto_build_stories_get_by_id(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who,
    const unsigned long *ids, int count);
tg_mtproto_tl_status tg_mtproto_build_stories_read(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who,
    unsigned long max_id);
tg_mtproto_tl_status tg_mtproto_build_stories_viewed(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who,
    const unsigned long *ids, int count);
/* `cp`: the emoji, 0 = the reaction goes away. */
tg_mtproto_tl_status tg_mtproto_build_stories_react(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who,
    unsigned long id, unsigned long cp);
/* Who saw a story of this account, the reactions first; the answer goes into
   tg_mtproto_tolds: how many it names, -1 = another answer. */
tg_mtproto_tl_status tg_mtproto_build_stories_viewers(
    tg_mtproto_tl_writer *writer, unsigned long id, unsigned long limit);
int tg_mtproto_parse_stories_viewers(unsigned long constructor,
                                     const unsigned char *body,
                                     unsigned long body_length);
/* The address of a story, and the answer: 1 = `out` has it. */
tg_mtproto_tl_status tg_mtproto_build_stories_link(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who,
    unsigned long id);
int tg_mtproto_parse_stories_link(unsigned long constructor,
                                  const unsigned char *body,
                                  unsigned long body_length, char *out,
                                  unsigned long size);
/* A message to a person that answers their story. */
tg_mtproto_tl_status tg_mtproto_build_stories_reply(
    tg_mtproto_tl_writer *writer, const tg_mtproto_story_peer *who,
    unsigned long id, const char *text, unsigned long random_hi,
    unsigned long random_lo);
/* A photo, uploaded under file_id, as this account's story for a day.
   `contacts`: they alone see it; `keep`: it stays on the page after. */
tg_mtproto_tl_status tg_mtproto_build_stories_send(
    tg_mtproto_tl_writer *writer, const unsigned long file_id[2],
    unsigned long parts, const char *name, const char *caption, int contacts,
    int keep, const unsigned long random[2]);
/* stories.allStories, stories.peerStories or stories.stories: 1 = read, 0 =
   nothing has changed since head->state, -1 = another answer. A story with
   something in it not known here is left out, or kept without what stands
   behind its media, and the reading goes on at the next one: it is looked
   for by its number and dates. */
int tg_mtproto_parse_stories(unsigned long constructor,
                             const unsigned char *body,
                             unsigned long body_length,
                             const tg_mtproto_story_sink *sink,
                             tg_mtproto_stories_head *head);

/* What may not be copied out of a chat (noforwards), as the answers read
   this run said of it. */
void tg_mtproto_closed_note(unsigned long peer_constructor,
                            unsigned long id_hi, unsigned long id_lo,
                            int closed);
int tg_mtproto_closed(unsigned long peer_constructor, unsigned long id_hi,
                      unsigned long id_lo);

/* Statistics of a channel, a supergroup or one message (layer 236). */
#define TG_MTPROTO_STATS_CHANNEL 0
#define TG_MTPROTO_STATS_GROUP 1
#define TG_MTPROTO_STATS_MESSAGE 2
/* Which value and which graph is told by its place in the schema's line. */
#define TG_MTPROTO_STATS_VALUES 7
#define TG_MTPROTO_STATS_GRAPHS 12
#define TG_MTPROTO_GRAPH_JSON 0
#define TG_MTPROTO_GRAPH_LATER 1 /* a token to ask for it with */
#define TG_MTPROTO_GRAPH_NONE 2  /* why there is none */
typedef struct tg_mtproto_stats_sink {
    void *data;
    /* `share`: of `was`, `now` do; else now and in the period before */
    void (*value)(void *data, int which, int share, double now, double was);
    /* the text has no end mark: `length` bytes of the answer itself */
    void (*graph)(void *data, int which, int what, const char *text,
                  unsigned long length);
} tg_mtproto_stats_sink;

/* what: TG_MTPROTO_STATS_*; `msg_id` for a message's only. */
tg_mtproto_tl_status tg_mtproto_build_stats_get(
    tg_mtproto_tl_writer *writer, int what, unsigned long id_hi,
    unsigned long id_lo, unsigned long hash_hi, unsigned long hash_lo,
    unsigned long msg_id, int dark);
tg_mtproto_tl_status tg_mtproto_build_stats_graph(
    tg_mtproto_tl_writer *writer, const char *token);
/* Which statistics these are, -1 = not read to the last graph. `period`:
   from and to, 0 for a message's. */
int tg_mtproto_parse_stats(unsigned long constructor,
                           const unsigned char *body,
                           unsigned long body_length,
                           const tg_mtproto_stats_sink *sink,
                           unsigned long period[2]);
/* The answer to _build_stats_graph, told as graph `which`: 1 = read. */
int tg_mtproto_parse_stats_graph(unsigned long constructor,
                                 const unsigned char *body,
                                 unsigned long body_length, int which,
                                 const tg_mtproto_stats_sink *sink);
#endif

int tg_mtproto_login_self_test(void);
/* What the session says in the catalog's language: fit and whole letters. */
int tg_mtproto_session_texts_self_test(void);

#endif
