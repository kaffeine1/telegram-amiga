/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The strip over the composer while a message with a photo, a video or a
 * file is changed: its small picture with a pencil on it, where another one
 * is chosen.
 */

#include "dv.h"

#define DV_SWAP_X 7
#define DV_SWAP_SIDE 36

int dv_swap_can(const tg_gui_message *m)
{
    dv_card card;

    if (m->id == 0UL || m->is_system || m->story_id != 0UL ||
        m->poll_id_hi != 0UL || m->poll_id_lo != 0UL ||
        m->resend_kind == 1 || m->playable == 2) {
        return DV_SWAP_NOT;
    }
    if (m->has_document) {
        return m->has_photo && m->playable ? DV_SWAP_SEEN : DV_SWAP_FILE;
    }
    return m->has_photo && !m->photo_is_link &&
                   dv_card_read(m, &card) == DV_CARD_NONE
               ? DV_SWAP_SEEN
               : DV_SWAP_NOT;
}

int dv_swap_at(int x)
{
    return x >= 0 && x < DV_SWAP_X + DV_SWAP_SIDE + 4;
}

void dv_swap_paint(dv_canvas *c, const tg_gui_message *m, int x, int y,
                   int over)
{
    int size = dv_icon_size(DV_ICON_EDIT);
    const unsigned char *rgb = 0;

    c->fill(c, x, y + 1, 50, DV_BAR_H - 1, DV_C_BG); /* the strip's icon */
    x += DV_SWAP_X;
    y += (DV_BAR_H - DV_SWAP_SIDE) / 2;
    if (m->has_photo && !m->photo_hidden && c->photo != 0) {
        rgb = c->photo(c, m, DV_SWAP_SIDE, DV_SWAP_SIDE);
    }
    if (rgb != 0) {
        dv_picture_round(c, x, y, DV_SWAP_SIDE, DV_SWAP_SIDE, 4, 4, 4, 4,
                         rgb);
        dv_round(c, x, y, DV_SWAP_SIDE, DV_SWAP_SIDE, 4, 4, 4, 4, 0x000000UL,
                 over ? 140 : 90);
    } else {
        dv_round(c, x, y, DV_SWAP_SIDE, DV_SWAP_SIDE, 4, 4, 4, 4,
                 DV_C_ACTIVE, over ? 255 : 220);
    }
    dv_icon(c, DV_ICON_EDIT, x + (DV_SWAP_SIDE - size) / 2,
            y + (DV_SWAP_SIDE - size) / 2, 0xffffffUL);
}
