/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: md_launch.c
 * Description: Booster's launch API. See md_launch.h.
 */

#include "md_launch.h"

#include <stdio.h>

#include "debug.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "rott_md_protocol.h"

#define UUID_WORDS 8

/* The ST reads the answer within a frame or two of the token. */
#define ANSWER_MS 200

static volatile uint16_t *s_block;

static void set_magic(uint32_t magic) {
  __dmb();
  s_block[MD_LA_MAGIC] = (uint16_t)(magic >> 16);
  s_block[MD_LA_MAGIC + 1] = (uint16_t)magic;
  __dmb();
}

void md_launch_start(uintptr_t rom_base, const char *uuid) {
  s_block = (volatile uint16_t *)(rom_base + MD_LAUNCH_OFFSET);
  unsigned digits = 0;
  uint16_t word = 0;
  for (; *uuid && digits < UUID_WORDS * 4; uuid++) {
    if (*uuid == '-') continue;
    const int digit = *uuid <= '9' ? *uuid - '0' : (*uuid | 32) - 'a' + 10;
    word = (uint16_t)(word << 4 | digit);
    if ((++digits & 3u) == 0) s_block[MD_LA_UUID + digits / 4 - 1] = word;
  }
  set_magic(MD_LAUNCH_MAGIC);
}

void md_launch_command(const md_cmd_t *c) {
  const uint16_t *w = md_cmd_words(c); /* low word of each long first */
  int result = MD_LAUNCH_BAD_UUID;
  bool running = false;

  if (md_cmd_word_count(c) == UUID_WORDS) {
    running = true;
    for (unsigned i = 0; i < UUID_WORDS; i++) {
      if (s_block[MD_LA_UUID + i] != w[i ^ 1]) running = false;
    }
    char uuid[37];
    snprintf(uuid, sizeof(uuid), "%04x%04x-%04x-%04x-%04x-%04x%04x%04x", w[1],
             w[0], w[3], w[2], w[5], w[4], w[7], w[6]);
    result = running ? MD_LAUNCH_OK : md_launch_find(uuid);
    DPRINTF("Launch %s: %d%s\n", uuid, result,
            running ? ", already running" : "");
  }
  s_block[MD_LA_RESULT] = (uint16_t)((uint32_t)result >> 16);
  s_block[MD_LA_RESULT + 1] = (uint16_t)result;
  __dmb();
  md_proto_release(c);
  if (result != MD_LAUNCH_OK || running) return;

  sleep_ms(ANSWER_MS);
  set_magic(0);
  for (unsigned i = 0; i < UUID_WORDS; i++) s_block[MD_LA_UUID + i] = w[i];
  set_magic(MD_LAUNCH_HANDOVER);
  md_launch_restart();
}
