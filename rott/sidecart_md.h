/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/*
 * sidecart_md.h - SidecarTridge Multi-device client (MD/ROTT).
 *
 * From atarist-stdoom's sidecart_md.c/h: finds the firmware, sends commands
 * over the ROM3 protocol (sidecart_stubs.S) and reads its ROM4 window,
 * keeping the Mega STE cache out of the way. The command ids and layout
 * come from sidecart/include/rott_md_protocol.h; nothing here is specific
 * to ROTT beyond that.
 */

#ifndef SIDECART_MD_H
#define SIDECART_MD_H

#include "rott_md_protocol.h"

#define MD_ROM4(offset) ((volatile unsigned char *)(MD_ROM4_BASE + (offset)))
#define MD_STATUS ((volatile unsigned short *)(MD_ROM4_BASE + MD_STATUS_OFFSET))

/* Token-wait loop count used by the stubs; about 40 cycles a loop on an
 * 8 MHz 68000. A 68020 or later runs the loop from its cache and waits
 * only on the cartridge read, about a quarter of that on a TT, so it
 * counts four times as many (sidecart_md_timeout). The usual wait covers
 * the firmware's flash writes in play, a 4 KB erase with its interrupts
 * off (45 ms typically): a command sent again may be run twice. */
extern long md_command_timeout;
long sidecart_md_timeout(long passes_at_8mhz);
#define MD_TIMEOUT_DETECT sidecart_md_timeout(0x00040000L) /* ~1 s, first contact */
#define MD_TIMEOUT_NORMAL sidecart_md_timeout(0x0000C000L) /* ~250 ms */

/* True if the ready magic is in ROM4, i.e. some MD/ROTT firmware is up.
 * Cheap: one byte read, no command. */
int sidecart_md_present(void);

/* True if there's a SidecarTridge Multi-device, whatever it is running, by
 * the program name in its cartridge header: "TERM" (Booster and the apps
 * from its template) or "MD..." (MD/Net, MD/DOOM...). It sends nothing. An
 * app showing another cartridge's ROM is not found. */
int sidecart_present(void);

/* Sync command: d3, d4 (both sent). Returns 0 or -1 after the retries. */
int sidecart_md_command(int cmd, long d3, long d4);

/* Write command: d3, d4, d5 and `bytes` of `buf` (even address, at most
 * MD_CMD_MAX_BYTES). Returns 0 or -1 after the retries. */
int sidecart_md_write(int cmd, const void *buf, int bytes, long d3, long d4,
                      long d5);

/* The firmware's result text (version or error). */
void sidecart_md_result(char *buf, int size);

/* Bracket every stretch of cartridge-bus traffic. On a Mega STE with its
 * cache on, the cache can hold stale ROM3/ROM4 reads, so it is switched
 * off (16 MHz kept) between begin and end; a TT's or a Falcon's 68030 (or a
 * 68040, a 68060) has its data cache off for the same stretch. Nests.
 * Cheap elsewhere. */
void sidecart_md_bus_begin(void);
void sidecart_md_bus_end(void);
/* The same from supervisor mode with no nesting, for the vertical blank:
 * 1 if the cache went off, its state before in *saved for md_cache_back. */
int md_cache_off(unsigned long *saved);
void md_cache_back(unsigned long saved);

/* A stretch with several bus brackets and CPU work between them (the
 * cache back on): on a machine with a cache to guard it runs in supervisor
 * mode, so each bracket toggles the cache with no GEMDOS traps. Nothing in
 * between may call Super(0L). Elsewhere these do nothing. */
long sidecart_md_super_begin(void);
void sidecart_md_super_end(long token);
/* The same on any machine, for hardware registers; ends with
 * sidecart_md_super_end. */
long sidecart_md_super_force(void);

/* Mask 68000 interrupts around each command (supervisor only; off by
 * default -- the firmware tolerates the delays an interrupt causes). */
void sidecart_md_set_intr_mask(int enable);

/* Commands that failed after their retries, for the debug line. */
extern unsigned short md_command_failures;
/* Commands sent again after a timeout (every attempt after the first). */
extern unsigned short md_command_retries;

#endif /* SIDECART_MD_H */
