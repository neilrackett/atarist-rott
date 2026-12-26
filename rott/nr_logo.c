/*
 * nr_logo - the nr_ logo, typed in while a game loads
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * How to use it is in nr_logo.h. It moves as the logo on neilrackett.com
 * does: "_", "n_", "nr_", then the cursor blinks.
 *
 * It is drawn once, in black, with a colour number of its own for each
 * part that comes or goes by itself. After that every step is colours
 * alone, set in the vertical blank: nothing is drawn while the game
 * loads, and no step can be caught half done by the beam. ST High has no
 * colours to do that with: there the parts themselves are drawn and rubbed
 * out in the blank, all in white.
 *
 * Shorts and longs throughout, as an int is either with -mshort.
 */

#include <osbind.h>
#include "nr_logo.h"

/* ---- the artwork ------------------------------------------------------- */

/* A digit is a square of that colour. The cursor is first under where the
 * n goes, then under the r, so it shares a square with each. */
enum { LOGO_W = 17, LOGO_H = 5, SQUARE = 6, LOGO_BELOW = -15 };

static const char logo[LOGO_H][LOGO_W + 1] = {
	"11111.44444......",
	"1...1.4..........",
	"1...1.4..........",
	"1...1.4..........",
	"23332.56666.77777"
};

/* the same with a digit a pixel. BELOW is where the top row is, in rows
 * below the middle of the screen. */
enum { URL_W = 59, URL_H = 5, URL_BELOW = 95 };

static const char url[URL_H][URL_W + 1] = {
	"8.8.888.888.8...88...8...88.8.8.888.888.888......88..8..8.8",
	"888.8....8..8...8.8.8.8.8...8.8.8....8...8......8...8.8.888",
	"888.88...8..8...88..888.8...88..88...8...8......8...8.8.888",
	"888.8....8..8...8.8.8.8.8...8.8.8....8...8......8...8.8.8.8",
	"8.8.888.888.888.8.8.8.8..88.8.8.888..8...8...8...88..8..8.8"
};

/* ---- the animation ----------------------------------------------------- */

/* what is lit, a bit a colour */
enum {
	N = 1 << 1 | 1 << 2,
	CURSOR_1 = 1 << 2 | 1 << 3,
	R = 1 << 4 | 1 << 5,
	CURSOR_2 = 1 << 5 | 1 << 6,
	CURSOR_3 = 1 << 7,
	URL = 1 << 8,
	ALL = 0x1FE,
	COLOURS = 9
};

/* Each step, and how long it lasts in 200ths of a second. Those before
 * LOOP are always seen, three seconds of them; from LOOP on the cursor
 * goes on blinking for as long as the game is still loading. */
static const struct {
	short ticks, lit;
} steps[] = {
	{ 100, URL | CURSOR_1 },
	{  60, URL | N | CURSOR_2 },
	{  60, URL | N | R | CURSOR_3 },
	{  80, URL | N | R },
	{  80, URL | N | R | CURSOR_3 },
	{  80, URL | N | R },
	{ 140, URL | N | R | CURSOR_3 },
	{  80, URL | N | R },
	{  80, URL | N | R | CURSOR_3 }
};
enum { LOOP = 7, STEPS = sizeof(steps) / sizeof(steps[0]) };

/* ---- the machine ------------------------------------------------------- */

#define BYTE_AT(a) (*(volatile unsigned char *)(a))
#define WORD_AT(a) (*(volatile unsigned short *)(a))
#define LONG_AT(a) (*(volatile unsigned long *)(a))

#define HZ_200     LONG_AT(0x4BAUL)
#define VBL_SLOTS  WORD_AT(0x454UL)
#define VBL_QUEUE  (*(void (*volatile **)(void))0x456UL)
#define ON_TERM    (*(void (*volatile *)(void))0x408UL)
#define COOKIES    (*(const unsigned long **)0x5A0UL)

#define ST_COLOURS     ((volatile unsigned short *)0xFFFF8240UL)
#define TT_COLOURS     ((volatile unsigned short *)0xFFFF8400UL)
#define FALCON_COLOURS ((volatile unsigned long *)0xFFFF9800UL)

static char *screen;               /* the page on show; 0, nothing to do */
static long stride;                /* its bytes a row */
static short width, height, planes;
static short paper;                /* with 1 plane, the bit that is black */

/* which colour registers it is shown in: more than one can be set */
static volatile unsigned short *st, *tt;
static volatile unsigned long *falcon;

static short step, shown;          /* shown: what is lit on ST High's page */
static unsigned long due;          /* when the next step is, by HZ_200 */
static volatile char finishing, done, hooked;
static void (*old_term)(void);     /* what ON_TERM was, while it is ours */

/* an ST's or a TT's */
static short find_high(short zero_is_white)
{
	width = 640;
	height = 400;
	planes = 1;
	stride = 80;
	st = 0;
	paper = zero_is_white;
	return 1;
}

/* The screen's size and layout from the display's registers; 0 if it is
 * one the logo can't be shown on. In supervisor mode, as are all below
 * that are called through Supexec or from the queue. */
static short find_screen(void)
{
	const unsigned long *c = COOKIES;
	short machine = 0;

	if (c)
		for (; c[0]; c += 2)
			if (c[0] == 0x5F4D4348UL)          /* _MCH */
				machine = (short)(c[1] >> 16);
	width = 320;
	height = 200;
	planes = 4;
	stride = 160;
	st = ST_COLOURS;
	tt = 0;
	falcon = 0;
	paper = 0;

	if (machine == 3) {
		const unsigned short depth = WORD_AT(0xFFFF8266UL);
		const unsigned short lines = WORD_AT(0xFFFF82C2UL);

		if (depth & 0x10)
			planes = 8;
		else if (depth & 0x400)                /* its ST High */
			planes = 1;
		else if (depth || (BYTE_AT(0xFFFF8260UL) & 3))
			return 0;
		/* in 16 colours it may be showing the ST's or its own */
		falcon = FALCON_COLOURS;
		if (planes != 4)
			st = 0;
		if (planes == 1) {
			paper = *falcon != 0;
			falcon = 0;
		}
		stride = WORD_AT(0xFFFF8210UL) & 0x3FF;
		width = (short)(stride << (planes == 8 ? 1 : planes == 4 ? 2 : 4));
		stride = (stride + (WORD_AT(0xFFFF820EUL) & 0x1FF)) * 2;
		height = (short)((WORD_AT(0xFFFF82AAUL) - WORD_AT(0xFFFF82A8UL)) >> 1);
		if (lines & 1)                         /* each row twice */
			height >>= 1;
		if (lines & 2)                         /* interlaced */
			height <<= 1;
		return 1;
	}
	if (machine == 2) {
		const unsigned short mode = WORD_AT(0xFFFF8262UL);

		switch ((mode >> 8) & 7) {
		case 0:                                /* ST Low */
			return 1;
		case 2:                                /* ST High, in its last two */
			return find_high(TT_COLOURS[TT_COLOURS[0] & 2 ? 255 : 254] != 0);
		case 4:                                /* TT Medium, one of 16 banks */
			width = 640;
			tt = TT_COLOURS + (mode & 15) * 16;
			break;
		case 7:                                /* TT Low */
			planes = 8;
			tt = TT_COLOURS;
			break;
		default:
			return 0;
		}
		height = 480;
		stride = 320;
		st = 0;
		return 1;
	}
	if ((BYTE_AT(0xFFFF8260UL) & 3) == 2)
		return find_high(ST_COLOURS[0] & 1);
	return (BYTE_AT(0xFFFF8260UL) & 3) == 0;
}

/* the whole page black */
static void clear(void)
{
	long *p = (long *)screen;
	const long black = -(long)paper;
	long n;

	for (n = height * stride / 4; n > 0; n--)
		*p++ = black;
}

/* Those parts of a picture of w by h digits, each a square of `size`: in
 * its own colour, or in ST High white if it is lit and black if not. */
static void stamp(const char *art, short w, short h, short size, short below, short parts, short lit)
{
	/* it is as wide and as high on a screen of twice the pixels, which a
	 * TT's 320 by 480 has one way only */
	const short across = width >= 640 ? size * 2 : size;
	const short scale = height >= 400 ? 2 : 1, down = size * scale;
	const unsigned long square = ~0UL << (32 - across);
	const long row = stride * down;
	char *at = screen + stride * (short)(height / 2 + below * scale);
	short i, k, line;

	for (; h > 0; h--, art += w + 1, at += row) {
		short x = (width - w * across) / 2;

		for (i = 0; i < w; i++, x += across) {
			const short part = art[i] == '.' ? 0 : art[i] - '0';
			const unsigned long bits = square >> (x & 15);
			short c = planes > 1 ? part : ((lit >> part) & 1) ^ paper;

			if (!((parts >> part) & 1))
				continue;
			for (k = 0; k < planes; k++, c >>= 1) {
				char *p = at + ((x >> 4) * planes + k) * 2;

				for (line = 0; line < down; line++, p += stride) {
					unsigned short *q = (unsigned short *)p;

					if (c & 1) {
						q[0] |= bits >> 16;
						q[planes] |= bits;
					} else {
						q[0] &= ~(bits >> 16);
						q[planes] &= ~bits;
					}
				}
			}
		}
	}
}

static void draw(short parts, short lit)
{
	stamp(logo[0], LOGO_W, LOGO_H, SQUARE, LOGO_BELOW, parts, lit);
	if (parts & URL)
		stamp(url[0], URL_W, URL_H, 1, URL_BELOW, parts, lit);
}

/* What is lit in its colours; the rest black. All nine every time, so that
 * one the game's own library had still to set, staged for a blank, can't
 * stay. */
static void show(short lit)
{
	short i;

	if (planes == 1) {
		if (lit != shown)
			draw(lit ^ shown, lit);
		shown = lit;
		return;
	}
	for (i = 0; i < COLOURS; i++, lit >>= 1) {
		const short on = lit & 1, dim = i == COLOURS - 1;

		if (st)
			st[i] = !on ? 0 : dim ? 0x333 : 0xFFF;
		if (tt)
			tt[i] = !on ? 0 : dim ? 0x666 : 0xFFF;
		if (falcon)
			falcon[i] = !on ? 0 : dim ? 0x66660066UL : 0xFFFF00FFUL;
	}
}

static void tick(void);
static void on_term(void);

static void unhook(void)
{
	short i;

	for (i = 0; i < (short)VBL_SLOTS; i++)
		if (VBL_QUEUE[i] == tick)
			VBL_QUEUE[i] = 0;
	hooked = 0;
	if (ON_TERM == on_term) {
		ON_TERM = old_term;
		old_term = 0;
	}
}

/* The program is ending in the middle of its loading, by whatever way:
 * the queue must not be left calling it. */
static void on_term(void)
{
	void (*next)(void) = old_term;

	unhook();
	if (next)
		next();
}

/* Every vertical blank, from TOS's queue. A library that gives the machine
 * back as the program ends puts back the ON_TERM of before, and then
 * nothing would take this out of the queue: so once ON_TERM is not ours it
 * goes by itself, and leaves the screen, which is not the game's now. */
static void tick(void)
{
	if (ON_TERM != on_term) {
		unhook();
		screen = 0;
		done = 1;
		return;
	}
	while ((long)(HZ_200 - due) >= 0) {
		if (++step == STEPS)
			step = LOOP;
		due += steps[step].ticks;
	}
	if (finishing && step >= LOOP)
		done = 1;
	show(done ? 0 : steps[step].lit);
}

static long start(void)
{
	const short rows = height;
	short i;

	if (!find_screen()) {
		screen = 0;
		return 0;
	}
	if (rows > height)
		height = rows;
	step = shown = 0;
	due = HZ_200 + steps[0].ticks;     /* the drawing counts: 0.1s at 8MHz */
	show(0);
	clear();
	if (planes > 1)
		draw(ALL, 0);

	finishing = done = 0;
	if (ON_TERM != on_term) {
		old_term = ON_TERM;
		ON_TERM = on_term;
	}
	for (i = 0; i < (short)VBL_SLOTS && !hooked; i++)
		if (!VBL_QUEUE[i]) {
			VBL_QUEUE[i] = tick;
			hooked = 1;
		}
	return 0;
}

static long finish(void)
{
	unhook();
	if (screen)
		clear();
	return 0;
}

static long tick_unhooked(void)
{
	tick();
	return 0;
}

/* ---- what the game calls ----------------------------------------------- */

void nr_logo_start(short rows)
{
	Vsync();                    /* a page the game has flipped to is up */
	screen = (char *)Physbase();
	height = rows;
	Supexec(start);
}

void nr_logo_finish(void)
{
	if (!screen)
		return;
	finishing = 1;
	while (!done)
		if (!hooked)            /* the queue was full: played from here */
			Supexec(tick_unhooked);
	Supexec(finish);
	screen = 0;
}
