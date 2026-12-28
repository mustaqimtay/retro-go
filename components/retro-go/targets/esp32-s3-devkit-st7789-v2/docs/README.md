# ESP32-S3-DevKitC-1 with an ST7789V TFT, second wiring (`esp32-s3-devkit-st7789-v2`)

This is the [`esp32-s3-devkit-st7789`](../../esp32-s3-devkit-st7789/docs/README.md) console with the screen, microSD and amplifier on other pins. The first wiring is still in use on another device, so both targets stay.

`config.h` includes the first target's `config.h` and replaces only the pins below and turns off the status LED. Changes to the first target's screen, button or autostart settings therefore apply here too.

## Wiring

| Module | Signal | ESP32-S3 | First wiring |
| --- | --- | --- | --- |
| TFT | `CS` | GPIO39 | GPIO14 |
| TFT | `RESET` | GPIO40 | GPIO3 |
| TFT | `DC` | GPIO41 | GPIO47 |
| TFT | `MOSI` | GPIO42 | GPIO12 |
| TFT | `SCK` | GPIO2 | GPIO48 |
| TFT | `LED` | GPIO1 (PWM) | GPIO39 |
| microSD | `SD_SCK` | GPIO21 | GPIO13 |
| microSD | `SD_MISO` | GPIO47 | GPIO9 |
| microSD | `SD_MOSI` | GPIO48 | GPIO11 |
| microSD | `SD_CS` | GPIO38 | GPIO10 |
| I²S amp | `LRCLK` | GPIO11 | GPIO42 |
| I²S amp | `BCLK` | GPIO10 | GPIO41 |
| I²S amp | `DIN` | GPIO9 | GPIO40 |
| Status LED | | None | GPIO38 |

The buttons don't change:

| Button | Up | Right | Down | Left | A | B | Select | Start |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| GPIO | 6 | 7 | 8 | 18 | 15 | 5 | 16 | 17 |

Don't flash the first target on this wiring, or this target on the first wiring. The screen, sound and card won't work, and the board can drive a pin that the card is also driving (GPIO9 is card output in the first wiring and amplifier data here).

## Choosing other pins

GPIO38 is `SD_CS` here, so this target has no status LED. The DevKit's onboard RGB LED is on GPIO38 or GPIO48 depending on the board version, and may flicker when the card is used. That is harmless.

Keep these pins free:

| GPIO | Why |
| --- | --- |
| 35, 36, 37 | Used by the octal PSRAM inside the module (N16R8). Retro-Go can't run without it |
| 0, 45, 46 | Read at power-on. The wrong level can stop the board from booting |
| 19, 20 | Native USB. Using them disables the `USB` connector |
| 43, 44 | Serial port of the `UART` connector |

## Build and flash

Set up the toolchain as described for the [first target](../../esp32-s3-devkit-st7789/docs/README.md#build-and-flash), then:

```bash
python rg_tool.py --target esp32-s3-devkit-st7789-v2 build
rm -f partitions.bin
python rg_tool.py --target esp32-s3-devkit-st7789-v2 --port PORT flash
```

- **Always build before flashing.** All targets share the same `build` folders, so `flash` writes whichever target was built last.
- **Delete `partitions.bin` when switching boards.** `flash` saves the board's partition table in that file and reuses it, even for another board.
- `retro-core` is about 1.3 MB with the link cable. A board with the older 1 MB partition needs the setup in [LINK_CABLE.md](../../../../../LINK_CABLE.md#hardware) first.
- For a blank board, use `build-img` as described for the first target, with this target's name.
