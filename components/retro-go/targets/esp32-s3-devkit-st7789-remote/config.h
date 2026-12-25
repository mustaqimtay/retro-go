// TEST ONLY: an ESP32-S3 board without screen or buttons that plays the second console, controlled over USB.
// Same as esp32-s3-devkit-st7789-flash, plus tests/link-cable/remote. See "Testing one console" in LINK_CABLE.md.
#include "../esp32-s3-devkit-st7789-flash/config.h"

#undef RG_TARGET_NAME
#define RG_TARGET_NAME              "ESP32-S3-DEVKIT-ST7789-REMOTE"
