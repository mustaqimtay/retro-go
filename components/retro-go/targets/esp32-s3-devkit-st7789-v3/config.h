// The esp32-s3-devkit-st7789-v2 console with TFT CS on GPIO13 instead of GPIO39 (2026-12-29): on one board, GPIO39 was
// shorted to its neighbor GPIO38, the microSD CS. Everything else comes from the v2 target.
// Build with:  python rg_tool.py --target esp32-s3-devkit-st7789-v3 build
#pragma once
#include "../esp32-s3-devkit-st7789-v2/config.h"

#undef RG_TARGET_NAME
#define RG_TARGET_NAME              "ESP32-S3-DEVKIT-ST7789-V3"

#undef RG_GPIO_LCD_CS
#define RG_GPIO_LCD_CS              GPIO_NUM_13
