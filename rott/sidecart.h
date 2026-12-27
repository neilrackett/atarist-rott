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

/* True if the firmware running now, Booster or an app, can launch apps. */
int sidecart_can_launch(void);

/* True if this app is running and ready. The UUID is 8 words, so
 * 1805c20c-5b83-4ea1-9264-6fe13da448a0 is
 * {0x1805, 0xc20c, 0x5b83, 0x4ea1, 0x9264, 0x6fe1, 0x3da4, 0x48a0}.
 * An app that doesn't have the launch API always looks as if it isn't. */
int sidecart_running(const unsigned short uuid[8]);

/* Launch an installed app, in place of the firmware running now. Returns 1 if
 * it is loading or already running, 0 if it is not installed or the firmware
 * running now can't launch apps, and -1 if that firmware did not answer: it
 * was busy, and may still launch the app later. Other negative results are
 * errors, -2 that the SD card can't be read. */
int sidecart_launch(const unsigned short uuid[8]);

/* Wait until the app is running and ready. Returns 1, or 0 after `seconds`. */
int sidecart_wait(const unsigned short uuid[8], int seconds);

#endif
