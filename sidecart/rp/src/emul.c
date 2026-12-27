/*
 * Copyright (C) 2026 Neil Rackett
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * File: emul.c
 * Description: MD/ROTT boot sequence. Brings up the ROM4 emulator, the ROM3
 *              command channel, Core 1 and the SD card, then hands over to
 *              md_main.c, which serves ROTT.TOS's commands for ever.
 */

#include "emul.h"

#include <stdint.h>

#include "aconfig.h"
#include "commemul.h"
#include "constants.h"
#include "debug.h"
#include "ff.h"
#include "gconfig.h"
#include "md_core1.h"
#include "md_launch.h"
#include "md_main.h"
#include "md_proto.h"
#include "memfunc.h"
#include "pico/stdlib.h"
#include "reset.h"
#include "romemul.h"
#include "rott_md_protocol.h"
#include "sdcard.h"
#include "settings/settings.h"
#include "target_firmware.h"

/* md_launch.c's platform: Booster loads an app from its two files. */
int md_launch_find(const char *uuid) {
  static const char *const extensions[] = {"json", "uf2"};
  const SettingsConfigEntry *folder =
      settings_find_entry(gconfig_getContext(), PARAM_APPS_FOLDER);
  char path[256];
  if (!folder) return MD_LAUNCH_NOT_INSTALLED;
  for (int i = 0; i < 2; i++) {
    snprintf(path, sizeof(path), "%s/%s.%s", folder->value, uuid,
             extensions[i]);
    const FRESULT res = f_stat(path, NULL);
    if (res == FR_NO_FILE || res == FR_NO_PATH) return MD_LAUNCH_NOT_INSTALLED;
    if (res != FR_OK) return MD_LAUNCH_CARD_ERROR;
  }
  return MD_LAUNCH_OK;
}

void md_launch_restart(void) { reset_reboot_to_booster(); }

void emul_start(void) {
  const char *folderName = "/rott";
  SettingsConfigEntry *folder =
      settings_find_entry(aconfig_getContext(), ACONFIG_PARAM_FOLDER);
  if (folder && folder->value[0]) folderName = folder->value;

  const uintptr_t rom_base = (uintptr_t)&__rom_in_ram_start__;

  /* Every byte the ST can see must be deterministic: clear the 64 KB, then
   * put the cartridge header back. */
  ERASE_FIRMWARE_IN_RAM();
  COPY_FIRMWARE_TO_RAM((uint16_t *)target_firmware, target_firmware_length);

  if (init_romemul(false) < 0) panic("init_romemul failed");
  if (commemul_init() < 0) panic("commemul_init failed");
  md_proto_init(rom_base);
  md_core1_init();

  static FATFS fsys;
  const bool sd_ok =
      sdcard_initFilesystem(&fsys, folderName) == SDCARD_INIT_OK;
  if (!sd_ok) DPRINTF("SD card unavailable\n");

  md_main_init(rom_base, folderName, sd_ok);
  md_main_ready();
  md_launch_start(rom_base, CURRENT_APP_UUID_KEY);
  for (;;) {
    md_main_poll();
  }
}
