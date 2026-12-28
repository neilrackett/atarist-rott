/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
/*
 * rowtest.c - the native build's rows of floor and ceiling against the C
 * they stand for: atari_col.S's atari_row, atari_row2 and (on a 68020 or
 * later) atari_row2w, and rt_floor.c's RowMul and RowDiv, which rowtest.sh
 * copies out of it to rowmath.h. Random positions, steps and lengths, and
 * the awkward ones; the pixels either side of a row must be left alone.
 * Results in ROWTEST.TXT.
 */
#include <mint/osbind.h>
#include <stdio.h>
#include <string.h>

#include "rowmath.h"

#ifndef TESTS
#define TESTS 2000
#endif

void atari_row(long, unsigned char *, const unsigned char *, const unsigned char *,
               unsigned long, unsigned long);
void atari_row2(long, unsigned char *, const unsigned char *, const unsigned char *,
                unsigned long, unsigned long);
void atari_row2w(long, unsigned char *, const unsigned char *, const unsigned short *,
                 unsigned long, unsigned long);

/* What the rest of atari_col.S and atari_cpu.S's callers link to. */
unsigned char atari_cpu_l32, trans, *shadingtable;
int dc_invscale, dc_iscale, dc_texturemid, sprtopoffset, viewheight, centery;
int ylookup[200], atari_post_maxrow;
void *atari_wallcol_next;
void ATARI_WallColumnsFlush(void) {}

static unsigned long seed = 1;
static unsigned long rnd(void) {
  seed = seed * 1664525UL + 1013904223UL;
  return (seed >> 16) | (seed << 16);
}

static unsigned char flat[16384], shade[256], want[700], got[700];
static unsigned short words[256];

/* The game's C: y in the high word, x in the low, stepped as one long. */
static void c_row(long n, unsigned char *d, unsigned long frac, unsigned long step, int twice) {
  while (n-- > 0) {
    const unsigned char c =
        shade[flat[(((frac & 0xffff) >> 9) << 7) | ((frac >> 16) >> 9)]];
    *d++ = c;
    if (twice) *d++ = c;
    frac += step;
  }
}

static long cpu(void) {
  const long ssp = Super(0L);
  const long *jar = *(const long **)0x5a0;
  long v = 0;

  if (jar)
    for (; *jar; jar += 2)
      if (jar[0] == 0x5F435055L) v = jar[1];
  Super(ssp);
  return v;
}

int main(void) {
  long i, row = 0, row2 = 0, row2w = 0, mul = 0, div = 0;
  const long c = cpu();
  FILE *f;

  for (i = 0; i < 16384; i++) flat[i] = (unsigned char)rnd();
  for (i = 0; i < 256; i++) {
    shade[i] = (unsigned char)rnd();
    words[i] = shade[i] * 0x101;
  }
  for (i = 0; i < TESTS; i++) {
    const unsigned long frac = rnd();
    unsigned long step = rnd();
    const long n = 1 + rnd() % 320, pairs = (n + 1) / 2;

    switch (i & 7) {
    case 1: step &= 0xFFFF0000UL; break; /* y alone */
    case 2: step &= 0xFFFF; break;       /* x alone */
    case 3: step &= 0x01FF01FFUL; break; /* less than a texel */
    case 4: step |= 0xFE00FE00UL; break;
    case 5: step &= 0xFE00FE00UL; break; /* whole texels */
    }
    memset(want, 0, sizeof want);
    memset(got, 0, sizeof got);
    c_row(n, want + 16, frac, step, 0);
    atari_row(n, got + 16, flat, shade, frac, step);
    row += memcmp(want, got, sizeof want) != 0;
    memset(want, 0, sizeof want);
    memset(got, 0, sizeof got);
    c_row(pairs, want + 16, frac, step, 1);
    atari_row2(pairs, got + 16, flat, shade, frac, step);
    row2 += memcmp(want, got, sizeof want) != 0;
    if (c >= 20) {
      memset(got, 0, sizeof got);
      atari_row2w(pairs, got + 16, flat, words, frac, step);
      row2w += memcmp(want, got, sizeof want) != 0;
    }
    {
      const int x = (int)rnd() >> (rnd() & 15), y = (int)rnd() >> (rnd() & 31);
      const int d = 1 + (rnd() & 0x1ffff) % ((i & 1) ? 600 : 100000);
      mul += ((RowMul(x, y) >> 2) & 0xffff) !=
             ((unsigned long)((long long)x * y >> 2) & 0xffff);
      div += RowDiv(x, d) != x / d;
    }
  }
  f = fopen("ROWTEST.TXT", "w");
  fprintf(f, "cpu %ld, %ld tests, wrong: row %ld, row2 %ld, row2w %ld, mul %ld, div %ld\r\n",
          c, (long)TESTS, row, row2, row2w, mul, div);
  fclose(f);
  return 0;
}
