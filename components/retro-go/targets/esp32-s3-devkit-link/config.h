// The esp32-s3-devkit console (ILI9341, first wiring, games in internal flash) with the Game Boy link cable.
// Only the partition table differs: retro-core needs a bigger slot, so "vfs" starts at 0x5f0000 instead of 0x470000.
// Build with:  python rg_tool.py --target esp32-s3-devkit-link build
// The board needs the partition table in retro-core/link-cable-partitions.csv. Writing it to a board that runs the
// esp32-s3-devkit target loses the games and saves in the old "vfs", so copy them first. See LINK_CABLE.md.
#pragma once
#include "../esp32-s3-devkit/config.h"

#undef RG_TARGET_NAME
#define RG_TARGET_NAME              "ESP32-S3-DEVKIT-LINK"
