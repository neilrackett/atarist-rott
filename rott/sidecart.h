/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Launch a microfirmware installed on a SidecarTridge Multi-device from an
 * Atari ST program. See docs/LAUNCH-API.md
 *
 * The CPU's data cache must be off around these calls (Mega STE, TT, Falcon):
 * a read it answers never reaches the cartridge.
 */

#ifndef SIDECART_H
#define SIDECART_H

/* True if a Multi-device was there when the Atari booted. It says nothing
 * about the firmware running on it now. */
int sidecart_present(void);

/* True if Booster is running and can launch apps. */
int sidecart_can_launch(void);

/* Ask Booster to launch an installed app. The UUID is 8 words, so
 * 1805c20c-5b83-4ea1-9264-6fe13da448a0 is
 * {0x1805, 0xc20c, 0x5b83, 0x4ea1, 0x9264, 0x6fe1, 0x3da4, 0x48a0}.
 * Returns 1 if it was found and is loading, 0 if it is not installed or
 * Booster is not running, and -1 if Booster did not answer: it was busy, and
 * may still launch the app later. */
int sidecart_launch(const unsigned short uuid[8]);

/* Wait for the launched app: until ready() has been true for half a second,
 * so noise on the bus while the Multi-device restarts doesn't count.
 * Returns 1, or 0 after `seconds`. */
int sidecart_wait(int (*ready)(void), int seconds);

#endif
