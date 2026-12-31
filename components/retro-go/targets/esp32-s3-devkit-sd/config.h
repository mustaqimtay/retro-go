// The esp32-s3-devkit console (ILI9341, first wiring) with games and saves on microSD, the Game Boy link cable and GBA.
// Build with:  python rg_tool.py --target esp32-s3-devkit-sd build
// The board needs the partition table in gbsp/partitions-sd.csv. It replaces the internal "vfs" partition of
// esp32-s3-devkit and esp32-s3-devkit-link, so copy the games and saves in it to the card first.
#pragma once
#include "../esp32-s3-devkit/config.h"

#undef RG_TARGET_NAME
#define RG_TARGET_NAME              "ESP32-S3-DEVKIT-SD"

#undef RG_STORAGE_FLASH_PARTITION
#define RG_STORAGE_SDSPI_HOST       SPI3_HOST
#define RG_STORAGE_SDSPI_SPEED      SDMMC_FREQ_DEFAULT
