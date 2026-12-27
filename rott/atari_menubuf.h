/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/*
 * atari_menubuf.h - between the native build's menu panel
 * (atari_menubuf.c), rt_build.c's wall and modexlib.c's screen. The calls
 * the menus make are rt_build.h's.
 */
#ifndef ATARI_MENUBUF_H
#define ATARI_MENUBUF_H

#include "rt_def.h"

/* rt_build.c: the wall the panel turns round on, its view the whole screen;
 * and the turn, from the panel in `tex` (a column after the other, with the
 * title `from`) to the one `next` puts there (`to`). */
void ATARI_MenuTurnSetup(void);
void ATARI_MenuTurn(byte *tex, const char *from, const char *to, void (*next)(byte *tex));

/* Makes the menus' backdrop ahead of the first of them, about half a second
 * at 8MHz: while a title is up. */
void ATARI_MenuPrepare(void);

/* The shade MenuTBufPrintLine draws with. */
void ATARI_MenuStringShade(int shade);

/* modexlib.c: the screen, ready to be drawn on other than by
 * I_FinishUpdate (the start-up logo and the Accelerator's copy done). */
unsigned char *ATARI_MenuScreen(void);

#endif
