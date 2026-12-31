cmake_minimum_required(VERSION 3.5)
set(COMPONENTS "main retro-go nofrendo gnuboy pce-go gw-emulator handy smsplus snes9x")
set(RG_ENABLE_NETWORKING 0)
# Game Boy link cable over ESP-NOW. It links in the Wi-Fi driver, so the app needs a partition of about 1.5 MB.
if(RG_BUILD_TARGET MATCHES "^RG_TARGET_ESP32_S3_DEVKIT_(LINK|SD|ST7789(_FLASH|_REMOTE|_V2|_V2_FLASH|_V3)?)$")
    set(RG_ENABLE_GB_LINK 1)
endif()
include(../base.cmake)
project(retro-core)
