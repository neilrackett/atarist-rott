/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "sidecart.h"

#include <mint/cookie.h>
#include <mint/osbind.h>

#define ROM4_LONG(offset) (*(volatile unsigned long *)(0xFA0000UL + (offset)))
#define SIDECART_TOKEN ROM4_LONG(0xF000)
#define SIDECART_SEED ROM4_LONG(0xF004)

#define SIDECART_COOKIE 0x53544D44L    /* 'STMD' */
#define SIDECART_API_MAGIC 0x53544D31L /* 'STM1' */
#define SIDECART_CMD_LAUNCH 2
#define SIDECART_TRIES 3
#define SIDECART_TIMEOUT 50 /* VBLs, each try */

/* The cookie points at three things in the cartridge: a long that is the magic
 * while the firmware answers, the result as a long, and the firmware's UUID. */
static volatile const long *sidecart_api(void) {
  long api = 0;
  return Getcookie(SIDECART_COOKIE, &api) == C_FOUND
             ? (volatile const long *)api
             : 0;
}

int sidecart_present(void) {
  long api;
  return Getcookie(SIDECART_COOKIE, &api) == C_FOUND;
}

int sidecart_can_launch(void) {
  volatile const long *api = sidecart_api();
  return api && *api == SIDECART_API_MAGIC;
}

int sidecart_running(const unsigned short uuid[8]) {
  volatile const unsigned short *running;
  int i;

  if (!sidecart_can_launch()) return 0;

  running = (volatile const unsigned short *)(sidecart_api() + 2);
  for (i = 0; i < 8; i++)
    if (running[i] != uuid[i]) return 0;
  return 1;
}

int sidecart_launch(const unsigned short uuid[8]) {
  /* Reading ROM3 at the middle plus a signed word sends that word */
  volatile const char *rom3 = (volatile const char *)0xFB8000UL;
  /* Header, command, payload size, token, UUID, checksum */
  short frame[14] = {(short)0xABCD, SIDECART_CMD_LAUNCH, 20};
  unsigned long token;
  int i, tries;

  if (!sidecart_can_launch()) return 0;

  token = SIDECART_SEED;
  frame[3] = (short)token;
  frame[4] = (short)(token >> 16);
  for (i = 0; i < 8; i++) frame[5 + i] = (short)uuid[i ^ 1];
  for (i = 1; i < 13; i++) frame[13] += frame[i];

  for (tries = SIDECART_TRIES; tries--;) {
    for (i = 0; i < 14; i++) (void)rom3[frame[i]];
    for (i = SIDECART_TIMEOUT; i--;) {
      /* A new seed as well: the old one can equal the token from the start */
      if (SIDECART_TOKEN == token && SIDECART_SEED != token)
        return (int)sidecart_api()[1];
      Vsync();
    }
  }
  return -1;
}

int sidecart_wait(const unsigned short uuid[8], int seconds) {
  int vbls = seconds * 50;

  while (vbls-- > 0) {
    if (sidecart_running(uuid)) return 1;
    Vsync();
  }
  return 0;
}
