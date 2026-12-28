// The esp32-s3-devkit-st7789-v2 console (second wiring) without a microSD: same screen, buttons and sound, but games
// and saves live in the internal "vfs" flash partition (still mounted at /sd). The card's pins are never used, so its
// wires can be removed.
// Build with:  python rg_tool.py --target esp32-s3-devkit-st7789-v2-flash build
// The board needs the partition table in retro-core/link-cable-partitions.csv, see LINK_CABLE.md.
#pragma once
#include "../esp32-s3-devkit-st7789-v2/config.h"

#undef RG_TARGET_NAME
#define RG_TARGET_NAME              "ESP32-S3-DEVKIT-ST7789-V2-FLASH"

#undef RG_STORAGE_SDSPI_HOST
#undef RG_STORAGE_SDSPI_SPEED
#define RG_STORAGE_FLASH_PARTITION  "vfs"
