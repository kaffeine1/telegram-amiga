/*
 * Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
 * Author: Michele Dipace (@kaffeine1)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The notices of MorphOS's MagicBeacon, in the place of our own card.
 * Elsewhere there is none.
 */
#ifndef BEACON_H
#define BEACON_H

/* The system has it. */
int beacon_there(void);
/* One about a chat; 0 = it could not be shown. */
int beacon_send(const char *text, int person, unsigned long peer_hi,
                unsigned long peer_lo);
/* One was confirmed since the last look: its chat. */
int beacon_taken(unsigned long *peer_hi, unsigned long *peer_lo);
void beacon_end(void);

#endif
