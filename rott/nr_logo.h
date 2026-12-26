/*
 * nr_logo - the nr_ logo, typed in while a game loads
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * An Atari ST, STE, TT or Falcon start-up screen in two calls. To put it
 * in another game, copy nr_logo.c and nr_logo.h, compile the .c with the
 * rest, as C or as C++, and call:
 *
 *     ... set the game's screen mode ...
 *     nr_logo_start(0);
 *     ... load ...
 *     nr_logo_finish();
 *     ... set the game's colours and draw ...
 *
 * Nothing else is needed: no picture file, no library beyond the C one,
 * and no details of the screen, which it finds from the hardware. The
 * logo plays from TOS's vertical blank queue, so it moves while the game
 * loads, and takes 1.5% of an 8MHz ST from that. If the program ends, or
 * crashes, before nr_logo_finish(), it unhooks itself; it also stops, and
 * leaves the screen as it is, once a library has given the machine back.
 *
 * What it asks of the game:
 * - a screen of 16 or 256 colours, ST Low, TT Low or Medium, or a
 *   Falcon's, in planes; or ST High. In any other mode both calls do
 *   nothing;
 * - nothing on that screen it wants to keep: the page on show is cleared
 *   by both calls. A game with several pages need do nothing about it;
 * - TOS's own vertical blank and 200Hz interrupts running in between, and
 *   the GEMDOS terminate vector ($408) left alone, as that is what it is
 *   unhooked by;
 * - the colours set after nr_logo_finish(), not before it: it uses
 *   colours 0 to 8 and leaves them black. In ST High it sets none, and
 *   leaves a black page, whichever way round the game has the screen.
 */

#ifndef NR_LOGO_H
#define NR_LOGO_H

#ifdef __cplusplus
extern "C" {
#endif

/* Clear the screen on show and start the logo. `rows` is how many rows an
 * ST with a border open shows, so that the logo is in their middle; 0, or
 * anything a normal screen has, for the display's own. */
void nr_logo_start(short rows);

/* Wait until the logo has been up for its three seconds, if loading took
 * less, then clear it away. */
void nr_logo_finish(void);

#ifdef __cplusplus
}
#endif

#endif
