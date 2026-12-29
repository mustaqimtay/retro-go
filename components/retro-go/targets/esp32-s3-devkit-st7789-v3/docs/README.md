# ESP32-S3-DevKitC-1 with an ST7789V TFT, third wiring (`esp32-s3-devkit-st7789-v3`)

This is the [`esp32-s3-devkit-st7789-v2`](../../esp32-s3-devkit-st7789-v2/docs/README.md) wiring with one change:

| Module | Signal | ESP32-S3 | v2 |
| --- | --- | --- | --- |
| TFT | `CS` | GPIO13 | GPIO39 |

GPIO39 was shorted to the microSD `CS` next to it, GPIO38, on the board with MAC `ec:d6:1b:cf:8f:ac`. The card then failed as soon as the screen started. Leave GPIO39 unconnected. GPIO12 and GPIO14, next to the new pin, are unused.

The games, card layout, build and flash steps are the same as for v2, with this target's name. The v2 wiring is still in use on another console, so keep both targets.
