// The esp32-s3-devkit-st7789 console with the second wiring (2026-12-28): the screen, microSD and amplifier are on
// other pins. Everything else, buttons included, comes from the first target, which is still in use on another device.
// Build with:  python rg_tool.py --target esp32-s3-devkit-st7789-v2 build
// See docs/README.md in this folder for the wiring.
#pragma once // Included again, the first target's pins would conflict with the ones below
#include "../esp32-s3-devkit-st7789/config.h"

#undef RG_TARGET_NAME
#define RG_TARGET_NAME              "ESP32-S3-DEVKIT-ST7789-V2"

// SPI display (SPI2)
#undef RG_GPIO_LCD_MOSI
#undef RG_GPIO_LCD_CLK
#undef RG_GPIO_LCD_CS
#undef RG_GPIO_LCD_DC
#undef RG_GPIO_LCD_BCKL
#undef RG_GPIO_LCD_RST
#define RG_GPIO_LCD_MOSI            GPIO_NUM_42
#define RG_GPIO_LCD_CLK             GPIO_NUM_2
#define RG_GPIO_LCD_CS              GPIO_NUM_39
#define RG_GPIO_LCD_DC              GPIO_NUM_41
#define RG_GPIO_LCD_BCKL            GPIO_NUM_1
#define RG_GPIO_LCD_RST             GPIO_NUM_40

// microSD (SPI3)
#undef RG_GPIO_SDSPI_MISO
#undef RG_GPIO_SDSPI_MOSI
#undef RG_GPIO_SDSPI_CLK
#undef RG_GPIO_SDSPI_CS
#define RG_GPIO_SDSPI_MISO          GPIO_NUM_47
#define RG_GPIO_SDSPI_MOSI          GPIO_NUM_48
#define RG_GPIO_SDSPI_CLK           GPIO_NUM_21
#define RG_GPIO_SDSPI_CS            GPIO_NUM_38

// No status LED: its pin, GPIO38, is the card's CS here
#undef RG_GPIO_LED

// I2S amplifier
#undef RG_GPIO_SND_I2S_BCK
#undef RG_GPIO_SND_I2S_WS
#undef RG_GPIO_SND_I2S_DATA
#define RG_GPIO_SND_I2S_BCK         10
#define RG_GPIO_SND_I2S_WS          11
#define RG_GPIO_SND_I2S_DATA        9
