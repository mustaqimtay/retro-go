# ESP32-S3-DevKitC-1 with an ST7789V TFT (`esp32-s3-devkit-st7789`)

This target runs Retro-Go on an ESP32-S3-DevKitC-1 with a 2.4" or 2.8" ST7789V 240 × 320 SPI TFT, driven in landscape at 320 × 240. Games load from the microSD card only.

> **Notes for future AI agents and maintainers**
>
> - Two targets share this board. Keep them separate and don't edit one to fit the other:
>   - [`esp32-s3-devkit`](../../esp32-s3-devkit/config.h) is the original build. It drives an **ILI9341** panel and keeps games and saves in the internal flash partition `vfs` (0x470000, 11.5 MB), with microSD disabled.
>   - `esp32-s3-devkit-st7789` (this folder) drives an **ST7789V** panel and uses the **microSD card only**. It never mounts `vfs`.
> - A second device with the screen, microSD and amplifier on other pins uses [`esp32-s3-devkit-st7789-v2`](../../esp32-s3-devkit-st7789-v2/docs/README.md). It includes this folder's `config.h`, so changes here other than those pins affect it too.
> - The two targets above use the same GPIOs, buttons, I²S pins and `sdkconfig` (16 MB flash, octal PSRAM).
> - Outside this folder, the only change for this target is one `#elif` in [`components/retro-go/config.h`](../../../config.h). That line maps `RG_TARGET_ESP32_S3_DEVKIT_ST7789` to this `config.h`.
> - The ST7789V uses the shared ILI9341 driver (`RG_SCREEN_DRIVER 0`). That driver already sends software reset, the pixel format (RGB565), sleep out and display on, and it writes `MADCTL` from `RG_SCREEN_ROTATION` and `RG_SCREEN_RGB_BGR`. `RG_SCREEN_INIT()` holds only the ST7789V power and gamma settings, plus the inversion command. This panel needs inversion **off** (`0x20`): `0x21` gave negative colors on 2026-12-21.
> - The display settings were written without seeing the panel run. If the picture is wrong, see [Fixing the picture](#fixing-the-picture).

## Wiring

The TFT and buttons use the same wiring as the ILI9341 build. The TFT uses SPI2 and the card slot uses SPI3.

| Module | Signal | ESP32-S3 |
| --- | --- | --- |
| TFT | `SDI`, `MOSI` or `SDA` | GPIO12 |
| TFT | `SCK` or `SCL` | GPIO48 |
| TFT | `CS` | GPIO14 |
| TFT | `DC` or `RS` | GPIO47 |
| TFT | `RESET` | GPIO3 |
| TFT | `LED` or `BL` | GPIO39 (PWM) |
| TFT | `SDO` or `MISO` | Leave open |
| microSD | `SD_MOSI` | GPIO11 |
| microSD | `SD_MISO` | GPIO9 |
| microSD | `SD_SCK` | GPIO13 |
| microSD | `SD_CS` | GPIO10 |
| I²S amp | `BCLK`, `LRC`, `DIN` | GPIO41, GPIO42, GPIO40 |
| Status LED | | GPIO38 |

| Button | Up | Right | Down | Left | A | B | Select | Start |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| GPIO | 6 | 7 | 8 | 18 | 15 | 5 | 16 | 17 |

Press **Select + Start** for the menu and **Select + A** for options.

## microSD layout

Format the card as FAT32 and put games in system folders:

```
/roms/gb/      Game Boy (.gb)
/roms/gbc/     Game Boy Color (.gbc)
/roms/nes/     NES, and so on (the launcher creates the other folders on first boot)
/retro-go/     saves and config, created by Retro-Go
```

If no card mounts, the launcher shows a storage error. It does not fall back to internal flash. To add that fallback, uncomment `RG_STORAGE_FLASH_PARTITION "vfs"` in `config.h`.

## Build and flash

Set up the toolchain in each new terminal:

```bash
cd /Users/hexacode/retro-go
export PATH="$HOME/.espressif/python_env/idf4.4_py3.11_env/bin:$PATH"
source /Volumes/ExternalSSD/hexacode/esp/esp-idf/export.sh
```

Then build and flash. `flash` does not build, so run `build` first after every code change.

```bash
python rg_tool.py --target esp32-s3-devkit-st7789 build
python rg_tool.py --target esp32-s3-devkit-st7789 --port /dev/cu.usbmodemXXXX flash
```

List the ports with `ls /dev/cu.usbmodem*`.

`flash` reads the board's existing partition table at 0x8000 and writes each app into its partition, so it only works on a board that already has Retro-Go.

**First install on a blank board, or on one running other firmware:** build the full image, erase the chip, then write the image at 0x0. Keep esptool at its default baud. The DevKit's native USB port often fails with `Invalid head of packet` after a baud change, and sometimes even without one, so retry if that happens.

```bash
python rg_tool.py --target esp32-s3-devkit-st7789 build-img
esptool.py --chip esp32s3 --port /dev/cu.usbmodemXXXX erase_flash
esptool.py --chip esp32s3 --port /dev/cu.usbmodemXXXX write_flash --flash_size detect 0x0 retro-go_<version>_esp32-s3-devkit-st7789.img
```

The image has no `vfs` partition. That's correct for this SD-only target.

**History:** on 2026-12-21 the board on `/dev/cu.usbmodem21101` was running an unrelated OV7670 camera app (`ESP32-Microphone-Camera`). The owner chose to discard it. The chip was erased and this target's image written as above. The boot log then showed `Storage mounted at /sd.` and `Display ready.`, and the launcher ran at about 109 fps.

To go back to the ILI9341 build, flash `--target esp32-s3-devkit` the same way.

## Autostart without buttons

`config.h` defines `RG_LAUNCHER_AUTOSTART_DIR` (`/sd/roms/gbc`) and `RG_LAUNCHER_AUTOSTART_MATCH` (`"Pokemon - Crystal"`). With them set, the launcher reads each `.gb` or `.gbc` file in that folder all the way through, and starts the first readable one, trying matching names first. Damaged files are skipped, so a bad ROM can't put the board in a crash loop. The game boots again on every reset.

The code is in `launcher/main/main.c` and only builds when a target defines `RG_LAUNCHER_AUTOSTART_DIR`. The last path started is stored in `/sd/retro-go/config/autostart.done`. Delete that file to start the same game again from the launcher. Comment out both defines once buttons are wired.

If the board is stuck rebooting into a crashing game, clear the boot choice. It then starts the launcher:

```bash
esptool.py --chip esp32s3 --port /dev/cu.usbmodemXXXX erase_region 0xd000 0x2000
```

On 2026-12-21 both ROMs on the card turned out damaged. Crystal could be read only up to 327,680 bytes, and Prism not at all. A checksum-verified Crystal ROM is at `/Volumes/ExternalSSD/Downloads/ZIP/`.

## Fixing the picture

| What you see | Change in `config.h` |
| --- | --- |
| Negative colors (white shows as black) | Swap the last init command between `0x20` and `0x21`. This panel uses `0x20` |
| Red and blue swapped | `RG_SCREEN_RGB_BGR 1` |
| Upside down | `RG_SCREEN_ROTATION 3` (normal is 5) |
| Mirrored | Try `RG_SCREEN_ROTATION` 1 or 7 |
| Picture tall and squashed, or only part filled | The panel isn't 240 × 320. Fix `RG_SCREEN_WIDTH`, `RG_SCREEN_HEIGHT` and `RG_SCREEN_VISIBLE_AREA` |
| Random pixels or tearing noise | Keep `SPI_MASTER_FREQ_40M` and shorten the wires |
| Backlight on, screen blank | Check `CS`, `DC` and `RESET`. Some modules need `LED` tied to 3.3 V |

## Check where a game is stored

Run these with the toolchain environment loaded.

- **Serial log at boot:** run `python -m serial.tools.miniterm /dev/cu.usbmodemXXXX 115200` and press RESET. This target prints `Looking for SD Card using SDSPI...`, followed by either `Storage mounted at /sd.` or `Storage mounting failed!`.
- **Internal flash (`vfs`):** dump the partition, then list the files in it with [`list_vfs_files.py`](../list_vfs_files.py):

  ```bash
  esptool.py --port /dev/cu.usbmodemXXXX read_flash 0x470000 0xB90000 vfs.bin
  python3 components/retro-go/targets/esp32-s3-devkit-st7789/list_vfs_files.py vfs.bin
  ```

  On the 2026-11-22 backup it lists `Pokemon - Crystal Version (USA, Europe) (Rev 1).gbc` (2,097,152 bytes) and its `.sram` save. Reading the flash doesn't change it.
- **microSD:** put the card in a computer and look under `/roms/`. The board can't show the card's contents over USB.
