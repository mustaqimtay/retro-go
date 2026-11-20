# ESP32-S3-DevKitC-1 wiring

This pin map matches the [`esp32-s3-devkit` firmware configuration](../config.h). It assumes a 320 × 240 SPI TFT module with a microSD slot that exposes its own `SD_*` signals. The TFT uses SPI2 and the card uses SPI3.

## TFT and microSD

| Module | Signal or common label | ESP32-S3 connection |
| --- | --- | --- |
| TFT | `MOSI`, `SDI`, or `SDA` | GPIO12 |
| TFT | `SCK` or `SCL` | GPIO48 |
| TFT | `CS` | GPIO14 |
| TFT | `DC`, `D/C`, or `A0` | GPIO47 |
| TFT | `RESET` or `RST` | GPIO3 |
| TFT | `BL` or `LED` | GPIO39 (PWM control) |
| TFT | `MISO` or `SDO` | Leave open |
| microSD | `SD_MOSI` or `DI` | GPIO11 |
| microSD | `SD_MISO` or `DO` | GPIO9 |
| microSD | `SD_SCK` or `SD_CLK` | GPIO13 |
| microSD | `SD_CS` | GPIO10 |

Use 3.3 V logic and a common ground for the TFT, card slot, amplifier, and switches. Power the TFT module from its rated supply. If `LED` is a bare backlight power input, use a transistor driver controlled by GPIO39. For a raw microSD socket, provide the required 10 kΩ pull-ups on `CMD` and `DAT0` through `DAT3`. [Espressif SD pull-up requirements](https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32s3/api-reference/peripherals/sd_pullup_requirements.html)

On the original DevKitC-1 revision, GPIO48 also feeds the onboard RGB LED. The v1.1 board puts that LED on GPIO38. GPIO3 is a strapping pin, so connect it only to the TFT reset input and avoid adding a hard tie to either rail. [DevKitC-1 pinout and revisions](https://documentation.espressif.com/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html) · [ESP32-S3 GPIO restrictions](https://docs.espressif.com/projects/esp-idf/en/v5.2/esp32s3/api-reference/peripherals/gpio.html)

## Speaker through an I²S amplifier

| Amplifier signal | ESP32-S3 connection |
| --- | --- |
| `BCLK` or `BCK` | GPIO41 |
| `LRCLK`, `LRC`, or `WS` | GPIO42 |
| `DIN` | GPIO40 |
| `GND` | Common ground |
| `VIN` | Supply rated for the amplifier module |

Use an I²S speaker amplifier such as a MAX98357A. Connect the speaker across the amplifier’s `SPK+` and `SPK−` outputs. [MAX98357A](https://www.analog.com/en/products/max98357a.html)

## Eight clicky buttons

Wire one contact of each normally open switch to its GPIO and the other contact to common GND. The firmware enables the internal pull-ups, so a press reads low.

| Button | GPIO |
| --- | --- |
| Up | GPIO6 |
| Right | GPIO7 |
| Down | GPIO8 |
| Left | GPIO18 |
| A | GPIO15 |
| B | GPIO5 |
| Select | GPIO16 |
| Start | GPIO17 |

Press **Select + Start** for Menu and **Select + A** for Options. Release the other buttons when using either shortcut.

![ESP32-S3-DevKitC-1 board](device.jpg)
