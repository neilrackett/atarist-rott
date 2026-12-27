/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: md_launch.h
 * Description: Booster's launch API (docs/LAUNCH-API.md in
 *              rp2-booster-bootloader): shows an ST program which firmware
 *              is running, and launches another installed one in its place
 *              when the program asks. Platform-free, like md_main.c.
 */

#ifndef MD_LAUNCH_H
#define MD_LAUNCH_H

#include <stdbool.h>
#include <stdint.h>

#include "md_proto.h"

/* Publish `uuid`, this firmware's own as text, and start answering
 * MD_CMD_LAUNCH. Call once the firmware is ready. */
void md_launch_start(uintptr_t rom_base, const char *uuid);

/* Answer MD_CMD_LAUNCH. Doesn't return if it launches another app. */
void md_launch_command(const md_cmd_t *c);

/* ---- From the platform (emul.c, or an emulator's stand-in) ---- */

/* Whether the app is on the SD card for Booster to load: MD_LAUNCH_OK,
 * MD_LAUNCH_NOT_INSTALLED or MD_LAUNCH_CARD_ERROR. */
int md_launch_find(const char *uuid);

/* Restart into Booster, keeping the RAM: it launches the app named there. */
void md_launch_restart(void);

#endif /* MD_LAUNCH_H */
