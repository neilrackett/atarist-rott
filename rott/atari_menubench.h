/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/*
 * atari_menubench.h - ATARI_MENU_BENCH=1 test builds: the screens outside
 * play (title, menus, saving, pause, map) driven by a script of keys, typed
 * from the VBL as the keyboard would, each once the game has gone quiet
 * after the one before. When the script ends, C:\MENU.TXT has every key,
 * sound, WAD read and screen update with its time in 200ths of a second,
 * and C:\Mnn.RAW the screen each key was pressed on (320x200, a colour's
 * number a pixel on a TT or a Falcon, one of 16 on an ST), so two builds
 * can be compared for speed and for what they show
 * (tools/bench/menubench.sh).
 */
#ifndef ATARI_MENUBENCH_H
#define ATARI_MENUBENCH_H

#ifndef ATARI_MENU_BENCH
#define ATARI_MENU_BENCH 0
#endif

#if defined(ATARI_NATIVE) && (ATARI_MENU_BENCH > 0)
extern long atari_bench_tiles; /* 16x8 tiles converted (atari_c2p.c) */
/* The game's screen is up: whether to go straight to the menu. */
int ATARI_MenuBenchStart(void);
void ATARI_MenuBenchPump(void);           /* doEvents */
void ATARI_MenuBenchNote(char what, long arg);
void ATARI_BenchKey(unsigned char data);  /* modexlib.c: as from the IKBD */
#define ATARI_MENU_NOTE(what, arg) ATARI_MenuBenchNote(what, arg)
#define ATARI_BENCH_TILES(n) (atari_bench_tiles += (n))
#else
#define ATARI_MENU_NOTE(what, arg) ((void)0)
#define ATARI_BENCH_TILES(n) ((void)0)
#endif

#endif
