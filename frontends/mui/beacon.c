/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * MorphOS's notices: magicbeacon.library, opened when it is first asked for.
 */
#include "tg_version.h"
#include "beacon.h"

#if defined(__MORPHOS__)

#include <exec/types.h>
#include <libraries/magicbeacon.h>
#include <proto/exec.h>
#include <proto/magicbeacon.h>

#define BEACON_CHATS 16 /* the last ones told, for when one is confirmed */

struct Library *MagicBeaconBase = 0;

static struct {
    APTR handle;
    int asked; /* for the library */
    int next;
    unsigned long hi[BEACON_CHATS];
    unsigned long lo[BEACON_CHATS];
} beacon;

int beacon_there(void)
{
    if (!beacon.asked) {
        beacon.asked = 1;
        MagicBeaconBase = OpenLibrary((CONST_STRPTR)MAGICBEACON_NAME, 0);
    }
    return MagicBeaconBase != 0;
}

int beacon_send(const char *text, int person, unsigned long peer_hi,
                unsigned long peer_lo)
{
    struct TagItem about[3];
    struct TagItem tags[5];

    if (!beacon_there()) {
        return 0;
    }
    if (beacon.handle == 0) {
        about[0].ti_Tag = MAGICBEACON_APPLICATIONNAME;
        about[0].ti_Data = (IPTR)TG_APP_TITLE;
        about[1].ti_Tag = MAGICBEACON_APPLICATIONSIGNALNUMBER;
        about[1].ti_Data = (IPTR)-1;
        about[2].ti_Tag = TAG_DONE;
        about[2].ti_Data = 0;
        beacon.handle = MagicBeacon_ApplicationRegisterTagList(about);
        if (beacon.handle == 0) {
            return 0;
        }
    }
    beacon.next = (beacon.next + 1) % BEACON_CHATS;
    beacon.hi[beacon.next] = peer_hi;
    beacon.lo[beacon.next] = peer_lo;
    tags[0].ti_Tag = MAGICBEACON_NOTIFICATIONNAME;
    tags[0].ti_Data = (IPTR)(person ? MBN_NEWPRIVATEMSG : MBN_NEWMSG);
    tags[1].ti_Tag = MAGICBEACON_MESSAGE;
    tags[1].ti_Data = (IPTR)text;
    tags[2].ti_Tag = MAGICBEACON_USERDATA;
    tags[2].ti_Data = (IPTR)(beacon.next + 1);
    tags[3].ti_Tag = MAGICBEACON_WAITFORRESULT;
    tags[3].ti_Data = TRUE;
    tags[4].ti_Tag = TAG_DONE;
    tags[4].ti_Data = 0;
    return MagicBeacon_BeaconSendTagList(beacon.handle, tags) ==
           MAGICBEACON_ERROR_NOERROR;
}

int beacon_taken(unsigned long *peer_hi, unsigned long *peer_lo)
{
    APTR one;
    int taken = 0;

    if (beacon.handle == 0) {
        return 0;
    }
    while ((one = MagicBeacon_BeaconObtain(beacon.handle)) != 0) {
        IPTR which =
            MagicBeacon_GetAttr(beacon.handle, one, MAGICBEACON_USERDATA);

        if (MagicBeacon_GetAttr(beacon.handle, one, MAGICBEACON_RESULT) ==
                NOTIFICATIONRESULT_CONFIRMED &&
            which >= 1 && which <= BEACON_CHATS) {
            *peer_hi = beacon.hi[which - 1];
            *peer_lo = beacon.lo[which - 1];
            taken = 1;
        }
        MagicBeacon_BeaconDispose(beacon.handle, one);
    }
    return taken;
}

void beacon_end(void)
{
    if (beacon.handle != 0) {
        MagicBeacon_ApplicationUnregister(beacon.handle);
        beacon.handle = 0;
    }
    if (MagicBeaconBase != 0) {
        CloseLibrary(MagicBeaconBase);
        MagicBeaconBase = 0;
    }
}

#else

int beacon_there(void)
{
    return 0;
}

int beacon_send(const char *text, int person, unsigned long peer_hi,
                unsigned long peer_lo)
{
    (void)text;
    (void)person;
    (void)peer_hi;
    (void)peer_lo;
    return 0;
}

int beacon_taken(unsigned long *peer_hi, unsigned long *peer_lo)
{
    (void)peer_hi;
    (void)peer_lo;
    return 0;
}

void beacon_end(void)
{
}

#endif
