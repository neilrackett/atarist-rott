/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/* atari_menubench.c - see atari_menubench.h. */
#include "atari_menubench.h"

#if defined(ATARI_NATIVE) && (ATARI_MENU_BENCH > 0)

#include "rt_def.h"

#include <mint/osbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "atari_eight.h"
#include "atari_vbl.h"
#include "i_timer.h"
#include "isr.h"
#include "modexlib.h"

/* Quiet: this long since the last key, sound, WAD read or screen update of
 * more than a cursor's tiles. */
#define QUIET 150
#define SMALL_TILES 6
#define TAP 16 /* a key is held for 80ms */

/* IKBD scan codes */
enum { ESC = 0x01, K_1 = 0x02, TAB = 0x0F, K_T = 0x14, K_Y = 0x15, RET = 0x1C,
       K_A = 0x1E, F1 = 0x3B, F2 = 0x3C, F3 = 0x3D, F8 = 0x42, F10 = 0x44, UP = 0x48, LEFT = 0x4B,
       RIGHT = 0x4D, DOWN = 0x50 };
#define PAUSE 0x100 /* no key does: a pad's Guide button */
#define NOTHING 0x200 /* only waits and saves the screen */

typedef struct {
  short wait;  /* 0: once quiet; else ticks after the last key */
  short code;
  short hold;
  const char *what;
} step_t;

/* Part 1: the titles, each skipped with a key a second after it is up. */
static const step_t titles[] = {
    {0, RET, TAP, "title 1: skip"},
    {0, RET, TAP, "title 2: to the menu"},
    {0, DOWN, TAP, "main: down"},
};
/* Part 2: the menus. */
static const step_t menus[] = {
    {0, DOWN, TAP, "main: down"},
    {0, DOWN, TAP, "main: down (options)"},
    {0, DOWN, TAP, "main: down (ordering)"},
    {0, UP, TAP, "main: up (options)"},
    {0, DOWN, 200, "main: down held 1s"},
    {0, 0x31, TAP, "main: letter N"},
    {0, 0x18, TAP, "main: letter O"},
    {0, RET, TAP, "options: open"},
    {0, DOWN, TAP, "options: down"},
    {0, DOWN, TAP, "options: down"},
    {0, RET, TAP, "ext options: open"},
    {0, ESC, TAP, "ext options: esc"},
    {0, ESC, TAP, "options: esc"},
    {0, DOWN, TAP, "main: down (ordering)"},
    {0, RET, TAP, "ordering: open"},
    {0, DOWN, TAP, "ordering: next page"},
    {0, ESC, TAP, "ordering: esc"},
    {0, DOWN, TAP, "main: down (scores)"},
    {0, RET, TAP, "scores: open"},
    {0, ESC, TAP, "scores: esc"},
    {0, ESC, TAP, "quit box: open"},
    {0, RIGHT, TAP, "quit box: no"},
    {0, RET, TAP, "quit box: close"},
    {0, 0x31, TAP, "main: letter N"},
    {0, RET, TAP, "new game: open"},
    {0, DOWN, TAP, "player: down"},
    {0, UP, TAP, "player: up"},
    {0, RET, TAP, "difficulty: open"},
    {0, DOWN, TAP, "difficulty: down"},
    {0, ESC, TAP, "difficulty: esc"},
};
/* Part 3: from play and back. */
static const step_t play[] = {
    {0, RET, TAP, "new game: open"},
    {0, RET, TAP, "difficulty: open"},
    {0, RET, TAP, "start game"},
    {4400, ESC, 200, "game: esc to menu"},
    {1000, 0x30, TAP, "main: letter B"},
    {0, RET, TAP, "back to game"},
    {1200, F2, 200, "game: F2 save"},
    {1000, DOWN, TAP, "save: down"},
    {0, RET, TAP, "save: choose slot"},
    {0, K_A, TAP, "save: type a"},
    {0, K_T, TAP, "save: type t"},
    {0, RET, TAP, "save: write"},
    {2000, F3, 200, "game: F3 load"},
    {1000, RET, TAP, "load: go"},
    {4400, TAB, 200, "game: map"},
    {1000, RIGHT, 100, "map: right"},
    {0, ESC, TAP, "map: esc"},
    {1200, ESC, 200, "game: esc to menu"},
    {1000, ESC, TAP, "quit box: open"},
    {0, 0x31, TAP, "quit box: no"},
    {0, 0x30, TAP, "main: letter B"},
};
/* Part 4: what else there is round a game, the titles left alone, and
 * quitting. */
static const step_t rest[] = {
    {0, RET, TAP, "new game: open"},
    {0, RET, TAP, "difficulty: open"},
    {0, RET, TAP, "start game"},
    {4400, PAUSE, TAP, "game: pause"},
    {1000, PAUSE, TAP, "game: go on"},
    {1200, F1, 200, "game: F1 help"},
    {1000, RET, TAP, "help: ordering"},
    {1000, RET, TAP, "help: back to game"},
    {1200, F8, 200, "game: F8 end"},
    {1000, K_Y, TAP, "end game: yes"},
    {1000, RET, TAP, "scores: close"},
    {1000, RET, TAP, "game over: key"},
    {600, NOTHING, 0, "title: left alone"},
    {1800, 0x30, TAP, "main: letter B"},
    {200, RET, TAP, "back to demo"},
    {600, NOTHING, 0, "attract: 3s"},
    {1400, NOTHING, 0, "attract: 10s"},
    {1400, NOTHING, 0, "attract: 17s"},
    {1400, NOTHING, 0, "attract: 24s"},
    {1400, NOTHING, 0, "attract: 31s"},
    {600, RET, TAP, "attract: key"},
    {1200, ESC, TAP, "menu: esc"},
    {1000, K_Y, TAP, "quit box: yes"},
};
#define PART(p) {p, (int)(sizeof(p) / sizeof(p[0]))}
static const struct {
  const step_t *steps;
  int count;
} parts[] = {PART(titles), PART(menus), PART(play), PART(rest)};
static const step_t *script = titles;
static int steps;

#define MAX_NOTES 6000
static struct {
  unsigned long t;
  long arg;
  char what;
} notes[MAX_NOTES];
static volatile int note_count;

long atari_bench_tiles;

volatile int atari_bench_step = -1; /* the next key; -1 before the start (the profiler's cue) */
#define step atari_bench_step
static volatile int shot;          /* its screen is saved: ready to type */
static volatile unsigned long busy_at, key_at, release_at;
static volatile short held;

void ATARI_MenuBenchNote(char what, long arg) {
  int n = note_count;
  const unsigned long now = atari_hz200_count;

  if (what == 'F' && arg == 0) { /* nothing changed: as if it never was */
    if (n > 0 && notes[n - 1].what == 'U') note_count = n - 1;
    return;
  }
  if (n < MAX_NOTES) {
    notes[n].t = now;
    notes[n].arg = arg;
    notes[n].what = what;
    note_count = n + 1;
  }
  if (what != 'U' && (what != 'F' || arg > SMALL_TILES)) busy_at = now;
}

/* The VBL: the next key down, and up again, at the times they are due. */
static void bench_vbl(void) {
  const unsigned long now = atari_hz200_count;

  if (held && now >= release_at) {
    ATARI_BenchKey((unsigned char)(held | 0x80));
    held = 0;
  } else if (step >= 0 && step < steps && shot && !held) {
    const short code = script[step].code;

    key_at = now;
    ATARI_MenuBenchNote('K', step);
    if (code == PAUSE) {
      PausePressed = true;
    } else if (code != NOTHING) {
      held = code;
      release_at = now + (unsigned long)script[step].hold;
      ATARI_BenchKey((unsigned char)held);
    }
    shot = 0;
    step++;
  }
}

/* What the screen shows, a byte a pixel. */
static void save_screen(int n) {
  static unsigned char out[320 * 200];
  char name[16];
  long fh;

#if ATARI_EIGHT
  if (atari_eight) {
    atari_eight_to_chunky(out, 0, 0, 320, 200, 1);
  } else
#endif
  {
    const unsigned short *p = (const unsigned short *)Physbase();
    unsigned char *d = out;
    int g, bit;
    for (g = 0; g < 4000; g++, p += 4)
      for (bit = 15; bit >= 0; bit--)
        *d++ = (unsigned char)(((p[0] >> bit) & 1) | (((p[1] >> bit) & 1) << 1) |
                               (((p[2] >> bit) & 1) << 2) | (((p[3] >> bit) & 1) << 3));
  }
  sprintf(name, "M%02d.RAW", n);
  fh = Fcreate(name, 0);
  if (fh < 0) return;
  Fwrite((short)fh, 64000L, out);
  if (!atari_eight) {
    unsigned short regs[16];
    long ssp = Super(0L);
    int i;
    for (i = 0; i < 16; i++) regs[i] = ((volatile unsigned short *)0xFF8240L)[i];
    Super((void *)ssp);
    Fwrite((short)fh, sizeof(regs), regs);
  } else {
    Fwrite((short)fh, 768L, atari_eight_colors());
  }
  Fclose((short)fh);
}

static void write_notes(void) {
  char line[96];
  long fh = Fcreate("MENU.TXT", 0);
  int i;

  if (fh < 0) return;
  for (i = 0; i < note_count; i++) {
    sprintf(line, "%lu %c %ld %s\r\n", notes[i].t, notes[i].what, notes[i].arg,
            notes[i].what == 'K' ? script[notes[i].arg].what : "");
    Fwrite((short)fh, strlen(line), line);
  }
  Fclose((short)fh);
  Fclose((short)Fcreate("DONE.TXT", 0)); /* the script may stop Hatari */
}

/* Quitting, the end of part 4: how long it took ('X'). */
static void bench_exit(void) {
  if (step < steps) return;
  ATARI_MenuBenchNote('X', 0);
  write_notes();
}

void ATARI_MenuBenchPump(void) {
  const unsigned long now = atari_hz200_count;
  static int finished, inside;

  if (finished || shot || held || step < 0 || inside) return;
  if (step < steps && script[step].wait) {
    if (now - key_at < (unsigned long)script[step].wait) return;
  } else if (now - busy_at < QUIET) {
    return;
  }
  inside = 1;
  save_screen(step);
  if (step == steps) {
    write_notes();
    finished = 1;
  } else {
    shot = 1; /* bench_vbl types it */
  }
  inside = 0;
}

/* Which part: the digit in PART.TXT, 1 without. The others start at the
 * menu, as NOWAIT does. */
int ATARI_MenuBenchStart(void) {
  char c = '1';
  long fh;

  if (step >= 0) return 0;
  fh = Fopen("PART.TXT", 0);
  if (fh >= 0) {
    Fread((short)fh, 1L, &c);
    Fclose((short)fh);
  }
  if (c < '1' || c > '4') c = '1';
  script = parts[c - '1'].steps;
  steps = parts[c - '1'].count;
  ATARI_MenuBenchNote('B', 0);
  step = 0;
  ATARI_VBL_Add(bench_vbl, NULL);
  atexit(bench_exit);
  return c != '1';
}

#endif
