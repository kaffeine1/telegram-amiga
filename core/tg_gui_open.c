/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Files handed to the system, for any window client: see tg_gui_open.h.
 */

#include "tg_gui_draw.h" /* the Amiga headers, set up for every system */

#if defined(TG_GUI_AMIGA)

#include <proto/icon.h>
#include <proto/wb.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <utility/hooks.h>
#if defined(__amigaos3__)
#include <clib/alib_protos.h>
#include <datatypes/datatypes.h>
#include <proto/datatypes.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "tg_file.h"
#include "tg_gui.h"
#include "tg_gui_clip.h"
#include "tg_gui_open.h"
#include "tg_gui_session.h"
#include "tg_locale.h"
#include "tg_platform.h"

static void tg_gui_open_copy(char *out, unsigned long size, const char *text)
{
    unsigned long i;

    for (i = 0UL; i + 1UL < size && text[i] != '\0'; ++i) {
        out[i] = text[i];
    }
    out[i] = '\0';
}

/* The file's icon selected in the drawer that opens: AmigaOS 3.5 and
   later and AmigaOS 4. The workbench.library of MorphOS (Ambient, 51.2)
   and of AROS (Wanderer) has ChangeWorkbenchSelectionA, but it only
   answers FALSE, even for a drawer already open: there the drawer opens
   as it is, without the wait for an answer that never comes. */
#if !defined(__MORPHOS__) && !defined(__AROS__)
#define TG_GUI_WB_SELECTS 1
#endif

#if defined(TG_GUI_WB_SELECTS)
/* Two names of the same file, as the file system takes them: letters in
   either case. */
static int tg_gui_wb_same_name(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; ++a, ++b) {
        char x = *a;
        char y = *b;

        if (x >= 'A' && x <= 'Z') {
            x = (char)(x + 32);
        }
        if (y >= 'A' && y <= 'Z') {
            y = (char)(y + 32);
        }
        if (x != y) {
            return 0;
        }
    }
    return *a == *b;
}

/* ChangeWorkbenchSelectionA asks this for every icon of the drawer: the
   file's (its name in h_Data) is selected, the others are not, as the
   desktop clients leave a folder they open on a file. */
static ULONG tg_gui_wb_pick(struct Hook *hook, APTR reserved,
                            struct IconSelectMsg *ism)
{
    const char *want = hook != 0 ? (const char *)hook->h_Data : 0;

    (void)reserved;
    if (want == 0 || ism == 0 || ism->ism_Name == 0) {
        return ISMACTION_Ignore;
    }
    return tg_gui_wb_same_name((const char *)ism->ism_Name, want)
               ? ISMACTION_Select
               : ISMACTION_Unselect;
}

/* The file's icon selected in its drawer, which the Workbench has just
   been asked to open (ChangeWorkbenchSelectionA, workbench.library 44).
   The window may take a moment to come: a few tries, a fifth of a second
   apart. A Workbench that cannot do it leaves the drawer open as it is. */
static void tg_gui_amiga_wb_select(const char *drawer, const char *name)
{
    struct Hook hook;
    int tries;
    int ok = 0;

    memset(&hook, 0, sizeof(hook));
#if defined(__amigaos3__)
    hook.h_Entry = (HOOKFUNC)HookEntry; /* registers in, C arguments out */
    hook.h_SubEntry = (HOOKFUNC)tg_gui_wb_pick;
#else
    hook.h_Entry = (HOOKFUNC)tg_gui_wb_pick; /* OS4: a C call */
#endif
    hook.h_Data = (APTR)name;
    for (tries = 0; tries < 5 && !ok; ++tries) {
        if (tries > 0) {
            Delay(10L);
        }
        ok = ChangeWorkbenchSelectionA((STRPTR)drawer, &hook, 0) ? 1 : 0;
    }
    tg_gui_log(ok ? "wb open: the file's icon selected"
                  : "wb open: no selection in the drawer");
}
#endif

#if defined(__amigaos3__)
/* What MultiView can show, for a Workbench too old to open files (3.0 and
   3.1): a file a datatype knows, other than a program or plain binary. */
static int tg_gui_amiga_multiview_shows(const char *path)
{
    struct DataType *dt;
    BPTR lock;
    int opened = 0;
    int shows = 0;

    if (DataTypesBase == 0) {
        DataTypesBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 39L);
        opened = DataTypesBase != 0;
    }
    if (DataTypesBase == 0) {
        return 0;
    }
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock != 0) {
        dt = ObtainDataTypeA(DTST_FILE, (APTR)lock, 0);
        if (dt != 0) {
            shows = dt->dtn_Header->dth_GroupID != GID_SYSTEM;
            ReleaseDataType(dt);
        }
        UnLock(lock);
    }
    if (opened) {
        CloseLibrary(DataTypesBase);
        DataTypesBase = 0;
    }
    return shows;
}
#endif

/* Hands a file to the Workbench as a double click on its icon would, or
   with `parent` its drawer, which opens as a window (workbench.library
   44, OpenWorkbenchObjectA: AmigaOS 3.5 and later, AmigaOS 4, MorphOS,
   AROS) with the file's icon selected where the Workbench does that
   (ChangeWorkbenchSelectionA: AmigaOS 3.5 and later, AmigaOS 4).
   The name goes as an absolute path: the Workbench does not share this
   program's current directory. The library base is the one this file
   shares with the drop support and the iconified wait: used as it is when
   one of them holds it, opened and closed here when not. 1 = the
   Workbench took it, -1 = a Workbench older than 44 (3.0, 3.1), 0 = it
   refused; the log says where it stopped. */
int tg_gui_open_workbench(const char *path, int parent)
{
    char full[256];
    char name[108];
    BPTR lock;
    int opened = 0;
    int ok = 0;
    /* A file without an icon shows only in a drawer that shows all its
       files (WBOPENA_Show, workbench.library 45; ignored before). */
    struct TagItem show_all[2];

    if (path == 0 || path[0] == '\0') {
        return 0;
    }
    tg_gui_open_copy(name, sizeof(name), (const char *)FilePart(
                                               (CONST_STRPTR)path));
    show_all[0].ti_Tag = TAG_DONE;
    show_all[0].ti_Data = 0;
    show_all[1].ti_Tag = TAG_DONE;
    show_all[1].ti_Data = 0;
#if defined(WBOPENA_Show) && defined(DDFLAGS_SHOWALL)
    if (parent && strlen(path) + 6U < sizeof(full)) {
        BPTR icon;

        sprintf(full, "%s.info", path);
        icon = Lock((CONST_STRPTR)full, ACCESS_READ);
        if (icon != 0) {
            UnLock(icon);
        } else {
            show_all[0].ti_Tag = WBOPENA_Show;
            show_all[0].ti_Data = DDFLAGS_SHOWALL;
        }
    }
#endif
    lock = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (lock == 0) {
        tg_gui_log("wb open: no lock on the file");
        return 0;
    }
    if (parent) {
        BPTR dir = ParentDir(lock);

        UnLock(lock);
        lock = dir;
        if (lock == 0) {
            tg_gui_log("wb open: the file has no drawer");
            return 0;
        }
    }
    if (!NameFromLock(lock, (STRPTR)full, (LONG)sizeof(full))) {
        UnLock(lock);
        tg_gui_log("wb open: path too long");
        return 0;
    }
    UnLock(lock);
    if (WorkbenchBase == 0) {
        WorkbenchBase = OpenLibrary((CONST_STRPTR)"workbench.library", 44L);
        opened = WorkbenchBase != 0;
    }
    if (WorkbenchBase == 0 || WorkbenchBase->lib_Version < 44) {
        tg_gui_log("wb open: workbench.library older than 44");
        ok = -1;
    } else {
#if defined(__amigaos4__)
        int got = 0;

        if (IWorkbench == 0) {
            IWorkbench = (struct WorkbenchIFace *)GetInterface(
                WorkbenchBase, "main", 1L, 0);
            got = IWorkbench != 0;
        }
        if (IWorkbench != 0) {
            ok = OpenWorkbenchObjectA((APTR)full, show_all) ? 1 : 0;
            if (ok && parent && name[0] != '\0') {
                tg_gui_amiga_wb_select(full, name);
            }
        }
        if (got) {
            DropInterface((struct Interface *)IWorkbench);
            IWorkbench = 0;
        }
#else
        ok = OpenWorkbenchObjectA((APTR)full, show_all) ? 1 : 0;
#if defined(TG_GUI_WB_SELECTS)
        if (ok && parent && name[0] != '\0') {
            tg_gui_amiga_wb_select(full, name);
        }
#endif
#endif
        tg_gui_log(ok ? "wb open: the Workbench took it"
                      : "wb open: the Workbench refused");
    }
    if (opened) {
        CloseLibrary(WorkbenchBase);
        WorkbenchBase = 0;
    }
    return ok;
}

/* Hands `path` to the media player of the settings as a process of its own,
   so the window goes on while it plays; what the player prints goes to
   NIL:. 1 = it started. */
int tg_gui_open_player(const char *player, const char *path)
{
    char cmd[(2 * TG_NOTIFY_SOUND_MAX) + 16];
    BPTR nil_in;
    BPTR nil_out;
    LONG rc;

    if (!tg_gui_player_command(cmd, sizeof(cmd), player, path)) {
        tg_gui_log("play: no command line for that player and file");
        return 0;
    }
    nil_in = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    nil_out = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    if (nil_in == 0 || nil_out == 0) {
        if (nil_in != 0) {
            Close(nil_in);
        }
        if (nil_out != 0) {
            Close(nil_out);
        }
        return 0;
    }
    /* Asynchronous: the system closes the two handles when the player
       ends; only a start that failed leaves them to us. */
    rc = SystemTags((STRPTR)cmd, SYS_Input, TG_GUI_TAG(nil_in), SYS_Output,
                    TG_GUI_TAG(nil_out), SYS_Asynch, TG_GUI_TAG(TRUE),
                    NP_StackSize, TG_GUI_TAG(262144L), TAG_DONE);
    if (rc == -1) {
        Close(nil_in);
        Close(nil_out);
        tg_gui_log("play: the player did not start");
        return 0;
    }
    tg_gui_log("play: handed to the player");
    return 1;
}

/* A file to open on a Workbench older than 44 (3.0, 3.1), which cannot open
   things for us: MultiView takes what a datatype shows. 1 = it started. */
static int tg_gui_open_multiview(const char *path)
{
#if defined(__amigaos3__)
    if (tg_gui_amiga_multiview_shows(path)) {
        return tg_gui_open_player("SYS:Utilities/MultiView", path);
    }
#else
    (void)path;
#endif
    return 0;
}

/* "Saved in <path>" for the status line, which is short: the end of the
   path is what tells the file. */
static void tg_gui_open_saved_in(tg_gui_state *state,
                                          const char *path)
{
    char line[TG_GUI_STATUS_LINE(64)];
    unsigned long n = (unsigned long)strlen(path);
    unsigned long most = sizeof(line) > 64U ? 180UL : 35UL;

    tg_locale_format(line, sizeof(line), TG_STR(MSG_ST_SAVED_IN_S_35S),
                     n > most ? "..." : "",
                     n > most ? path + (n - most) : path);
    tg_gui_open_copy(state->status, sizeof(state->status), line);
}

/* The file, or its drawer. */
static void tg_gui_open_path(tg_gui_state *state, const char *path, int show,
                             tg_gui_frontend_ui *ui)
{
    int rc;

    if (!show && tg_gui_session_file_is_program(path)) {
        int pick = ui->ask(ui, TG_STR(MSG_RQ_OPEN_FILE),
                           TG_STR(MSG_RQ_THIS_FILE_IS_A_PROGRAM),
                           TG_STR(MSG_RQ_RUN_SHOW_IN_DRAWER_CANCEL));

        if (pick == 0) {
            return;
        }
        show = pick == 2;
    }
    rc = tg_gui_open_workbench(path, show);
    if (rc == 1) {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         show ? TG_STR(MSG_ST_ITS_DRAWER_IS_OPEN_ON)
                              : TG_STR(MSG_ST_HANDED_TO_THE_WORKBENCH));
    } else if (rc < 0 && !show && tg_gui_open_multiview(path)) {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_HANDED_TO_MULTIVIEW));
    } else {
        /* No Workbench that opens things (3.0, 3.1) and nothing MultiView
           shows, or the Workbench refused. */
        tg_gui_open_saved_in(state, path);
    }
}

void tg_gui_open_saved(tg_gui_state *state, unsigned long message_id,
                       int show, tg_gui_frontend_ui *ui)
{
    char path[200];

    if (!tg_gui_session_saved_path(message_id, path, sizeof(path))) {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_THAT_FILE_IS_NO_LONGER));
        return;
    }
    tg_gui_open_path(state, path, show, ui);
}

#if defined(TG_GUI_DEVICES_APART)
void tg_gui_open_file(tg_gui_state *state, const char *path, int show,
                      tg_gui_frontend_ui *ui)
{
    tg_gui_open_path(state, path, show, ui);
}
#endif

void tg_gui_open_play(tg_gui_state *state, const char *path, int no_opus)
{
    int rc;

    if (tg_gui_session_file_is_program(path)) {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_THAT_FILE_IS_A_PROGRAM));
        return;
    }
    if (state->video_player[0] != '\0') {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         tg_gui_open_player(state->video_player, path)
                             ? TG_STR(MSG_ST_HANDED_TO_THE_MEDIA_PLAYER)
                             : TG_STR(MSG_ST_THE_MEDIA_PLAYER_DID_NOT));
        return;
    }
    rc = tg_gui_open_workbench(path, 0);
    if (rc == 1) {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         no_opus ? TG_STR(MSG_ST_NO_OPUS_HANDED)
                                 : TG_STR(MSG_ST_HANDED_TO_THE_WORKBENCH));
    } else if (rc < 0 && tg_gui_open_multiview(path)) {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_HANDED_TO_MULTIVIEW));
    } else {
        /* No Workbench that opens things (3.0, 3.1) and nothing MultiView
           shows, or the Workbench refused. */
        tg_gui_open_saved_in(state, path);
    }
}

/* ---- A photo kept ---- */

void tg_gui_open_web(tg_gui_state *state, const char *url)
{
    tg_gui_open_copy(state->status, sizeof(state->status),
                     tg_platform_open_url(url) == 0
                         ? TG_STR(MSG_ST_OPENING_URL_IN_THE_BROWSER)
                     : tg_gui_clip_write_text(url)
                         ? TG_STR(MSG_ST_URL_COPIED_NO_OPENURL_COMMAND)
                         : TG_STR(MSG_ST_COULD_NOT_OPEN_THE_URL));
}

int tg_gui_open_tme(tg_gui_state *state, const char *url,
                    unsigned long *message_id, tg_gui_frontend_ui *ui)
{
    char name[40];

    *message_id = 0UL;
    if (state->mode != TG_GUI_MODE_CHAT || !tg_gui_session_is_open() ||
        !tg_gui_tme_link(url, name, sizeof(name), message_id)) {
        return 0;
    }
    tg_gui_open_copy(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_OPENING_THE_CHAT));
    ui->show(ui, state);
    return tg_gui_session_open_username(name, *message_id, stdout) == 0;
}

int tg_gui_open_link(tg_gui_state *state, const char *url,
                     unsigned long *message_id, tg_gui_frontend_ui *ui)
{
    if (tg_gui_open_tme(state, url, message_id, ui)) {
        return 1;
    }
    if (tg_gui_link_app_only(url)) { /* the browser would not know it */
        tg_gui_open_copy(state->status, sizeof(state->status),
                         TG_STR(MSG_ST_ONLY_TELEGRAM_S_APPS_OPEN));
    } else {
        tg_gui_open_web(state, url);
    }
    return 0;
}

#if defined(TG_GUI_DEVICES_APART)
void tg_gui_open_bot_page(tg_gui_state *state, int how, const char *url,
                          tg_gui_frontend_ui *ui)
{
    static char body[1024];
    static char page[4096];
    char why[48];
    unsigned long n;
    unsigned long i;
    int rc;

    tg_gui_open_copy(body, sizeof(body), TG_STR(MSG_X_BOT_PAGE));
    n = (unsigned long)strlen(body);
    for (i = 0UL; url[i] != '\0' && n + 2UL < sizeof(body); ++i) {
        if (i != 0UL && i % 60UL == 0UL) { /* a requester does not wrap */
            body[n++] = '\n';
        }
        body[n++] = url[i];
    }
    body[n] = '\0';
    state->status[0] = '\0';
    ui->show(ui, state);
    if (ui->ask(ui, TG_STR(MSG_RQ_OPEN_LINK), body,
                TG_STR(MSG_RQ_OPEN_CANCEL)) != 1) {
        return;
    }
    tg_gui_open_copy(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_ASKING_THE_BOT));
    ui->show(ui, state);
    rc = tg_gui_session_bot_page(how, url, page, sizeof(page), why,
                                 sizeof(why), stdout);
    if (rc == 0) {
        tg_gui_open_web(state, page);
        memset(page, 0, sizeof(page)); /* it opens the page as the reader */
    } else {
        tg_gui_open_copy(state->status, sizeof(state->status),
                         rc == 1 && why[0] != '\0'
                             ? why
                             : TG_STR(MSG_ST_THE_BOT_DID_NOT_ANSWER));
    }
}

int (*tg_gui_open_key_link)(const char *url) = 0;
int (*tg_gui_open_key_more)(int what, const char *got) = 0;
#endif

int tg_gui_open_key(tg_gui_state *state, int index, unsigned long *message_id,
                    tg_gui_frontend_ui *ui)
{
    static char got[768];
    static char lines[sizeof(got) + 32];
    static char body[sizeof(lines) + 400];
    const char *said;
    unsigned long i;
    unsigned long n;
    unsigned long o = 0UL;
    int what;

    *message_id = 0UL;
    tg_gui_open_copy(state->status, sizeof(state->status),
                     TG_STR(MSG_ST_ASKING_THE_BOT));
    ui->show(ui, state);
    what = tg_gui_session_key_press(index, got, sizeof(got), stdout);
    switch (what) {
    case TG_GUI_KEY_ALERT:
        tg_gui_requester_text(body, sizeof(body), got, 12);
        state->status[0] = '\0';
        ui->show(ui, state);
        (void)ui->ask(ui, TG_STR(MSG_RQ_THE_BOT_SAYS), body,
                      TG_STR(MSG_RQ_OK));
        return 0;
#if defined(TG_GUI_DEVICES_APART)
    case TG_GUI_KEY_APP:
    case TG_GUI_KEY_PAGE:
        tg_gui_open_bot_page(state, what, got, ui);
        return 0;
    case TG_GUI_KEY_INLINE:
    case TG_GUI_KEY_HERE:
    case TG_GUI_KEY_PERSON:
    case TG_GUI_KEY_SECRET:
        state->status[0] = '\0';
        what = tg_gui_open_key_more != 0 ? tg_gui_open_key_more(what, got) : 0;
        if (what != 0) {
            return what == 2;
        }
        said = TG_STR(MSG_ST_BUTTON_NEEDS_TELEGRAM_APP);
        break;
#endif
    case TG_GUI_KEY_LINK:
#if defined(TG_GUI_DEVICES_APART)
        state->status[0] = '\0';
        if (tg_gui_open_key_link != 0 && tg_gui_open_key_link(got)) {
            return 0;
        }
#endif
        if (tg_gui_open_tme(state, got, message_id, ui)) {
            return 1;
        }
        if (tg_gui_link_app_only(got)) { /* the browser would not know it */
            said = TG_STR(MSG_ST_ONLY_TELEGRAM_S_APPS_OPEN);
            break;
        }
        /* sixty letters a line: a requester does not wrap */
        for (i = 0UL; got[i] != '\0' && o + 2UL < sizeof(lines); ++i) {
            if (i != 0UL && i % 60UL == 0UL) {
                lines[o++] = '\n';
            }
            lines[o++] = got[i];
        }
        lines[o] = '\0';
        tg_gui_open_copy(body, sizeof(body),
                         TG_STR(MSG_W_THE_BUTTON_OPENS_THIS_LINK));
        n = (unsigned long)strlen(body);
        tg_gui_requester_text(body + n, sizeof(body) - n, lines, 8);
        state->status[0] = '\0';
        ui->show(ui, state);
        if (ui->ask(ui, TG_STR(MSG_RQ_OPEN_LINK), body,
                    TG_STR(MSG_RQ_OPEN_CANCEL)) == 1) {
            tg_gui_open_web(state, got);
        }
        return 0;
    case TG_GUI_KEY_SAY:
        said = got;
        break;
    case TG_GUI_KEY_COPY:
        said = tg_gui_clip_write_text(got) ? TG_STR(MSG_ST_COPIED_TO_CLIPBOARD)
                                           : TG_STR(MSG_ST_COPY_FAILED);
        break;
    default:
        said = what == TG_GUI_KEY_DONE ? TG_STR(MSG_ST_BUTTON_PRESSED)
               : what == TG_GUI_KEY_UNSERVED
                   ? TG_STR(MSG_ST_BUTTON_NEEDS_TELEGRAM_APP)
                   : TG_STR(MSG_ST_THE_BOT_DID_NOT_ANSWER);
        break;
    }
    tg_gui_open_copy(state->status, sizeof(state->status), said);
    return 0;
}

int tg_gui_photo_file_here(const char *path)
{
    FILE *file;

    if (path == 0 || path[0] == '\0') {
        return 0;
    }
    file = fopen(path, "rb");
    if (file == 0) {
        return 0;
    }
    fclose(file);
    return 1;
}

/* Through a sibling temporary file. When replacing, keep a backup until
   the final rename succeeds so a disk error cannot destroy the old file. */
int tg_gui_photo_copy(const char *source, const char *destination)
{
    FILE *in;
    FILE *out;
    unsigned char *buffer;
    char part[272];
    char backup[272];
    unsigned long destination_len;
    int existed;
    int moved_old;
    int failed;

    if (source == 0 || destination == 0 || source[0] == '\0' ||
        destination[0] == '\0') {
        return 1;
    }
    if (strcmp(source, destination) == 0) {
        return 0;
    }
    destination_len = (unsigned long)strlen(destination);
    if (destination_len > 255UL) {
        return 1;
    }
    sprintf(part, "%.255s.part", destination);
    sprintf(backup, "%.255s.bak", destination);
    in = fopen(source, "rb");
    if (in == 0) {
        return 1;
    }
    out = tg_file_fopen_replace(part, "wb");
    if (out == 0) {
        fclose(in);
        return 1;
    }
    buffer = (unsigned char *)malloc(8192U);
    failed = buffer == 0;
    while (!failed) {
        size_t got;

        got = fread(buffer, 1, 8192U, in);
        if (got == 0U) {
            if (ferror(in)) {
                failed = 1;
            }
            break;
        }
        if (fwrite(buffer, 1, got, out) != got) {
            failed = 1;
        }
    }
    free(buffer);
    if (fclose(in) != 0) {
        failed = 1;
    }
    if (fclose(out) != 0) {
        failed = 1;
    }
    if (failed) {
        (void)remove(part);
        return 1;
    }
    existed = tg_gui_photo_file_here(destination);
    moved_old = 0;
    if (existed) {
        (void)remove(backup);
        if (rename(destination, backup) != 0) {
            (void)remove(part);
            return 1;
        }
        moved_old = 1;
    }
    if (rename(part, destination) != 0) {
        if (moved_old) {
            (void)rename(backup, destination);
        }
        (void)remove(part);
        return 1;
    }
    if (moved_old) {
        (void)remove(backup);
    }
    return 0;
}

int tg_gui_photo_save(const char *source, unsigned long id_hi,
                      unsigned long id_lo, char *out, unsigned long size)
{
    const char *drawer = tg_gui_session_download_dir();
    char name[40];
    char other[52];
    char *dot;
    int n;

    if (tg_gui_photo_default_filename(name, sizeof(name), id_hi, id_lo,
                                      source) != 0) {
        return 0;
    }
    (void)mkdir(drawer, 0777); /* there already, as a rule */
    tg_platform_ensure_drawer_icon(drawer);
    if (tg_gui_photo_build_destination(out, size, drawer, name) != 0) {
        return 0;
    }
    dot = strrchr(name, '.');
    for (n = 2; dot != 0 && tg_gui_photo_file_here(out); ++n) {
        if (n > 99) {
            return 0;
        }
        sprintf(other, "%.*s-%d%s", (int)(dot - name), name, n, dot);
        if (tg_gui_photo_build_destination(out, size, drawer, other) != 0) {
            return 0;
        }
    }
    return tg_gui_photo_copy(source, out) == 0;
}

#endif /* TG_GUI_AMIGA */
