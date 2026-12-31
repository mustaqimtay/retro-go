# Notes for AI agents

This is a fork of Retro-Go for a home-built handheld on an ESP32-S3-DevKitC-1 (16 MB flash, octal PSRAM). These firmware targets exist for this board. Keep them separate:

| Target | Display | Game storage | Docs |
| --- | --- | --- | --- |
| `esp32-s3-devkit` | ILI9341 320×240 | Internal flash partition `vfs` (0x470000, 11.5 MB). microSD disabled because the old card was damaged. | [FLASH.md](FLASH.md), [docs](components/retro-go/targets/esp32-s3-devkit/docs/README.md) |
| `esp32-s3-devkit-link` | Same as `esp32-s3-devkit` (ILI9341, same pins), plus the Game Boy link cable | Internal flash partition `vfs` (0x5f0000, 10 MB) | [LINK_CABLE.md](LINK_CABLE.md#hardware) |
| `esp32-s3-devkit-sd` | Same as `esp32-s3-devkit` (ILI9341, same pins), plus the link cable and GBA | microSD only (MISO 9, MOSI 11, SCK 13, CS 10) | [LINK_CABLE.md](LINK_CABLE.md#hardware), [GBA](gbsp/README.md) |
| `esp32-s3-devkit-st7789` | ST7789V 240×320, run landscape | microSD only | [docs](components/retro-go/targets/esp32-s3-devkit-st7789/docs/README.md) |
| `esp32-s3-devkit-st7789-v2` | Same as `esp32-s3-devkit-st7789`, with the screen, microSD and amplifier on other pins | microSD only | [docs](components/retro-go/targets/esp32-s3-devkit-st7789-v2/docs/README.md) |
| `esp32-s3-devkit-st7789-v2-flash` | Same wiring as `esp32-s3-devkit-st7789-v2` | Internal flash partition `vfs` (0x5f0000, 10 MB). For the console without a microSD. | [LINK_CABLE.md](LINK_CABLE.md#hardware) |
| `esp32-s3-devkit-st7789-v3` | Same as `esp32-s3-devkit-st7789-v2`, with TFT CS on GPIO13 | microSD only | [docs](components/retro-go/targets/esp32-s3-devkit-st7789-v3/docs/README.md) |

- To change one setup, add or edit a target folder. Don't edit the other target's `config.h`. `esp32-s3-devkit-st7789-v2` includes the `esp32-s3-devkit-st7789` one and replaces only its pins. Both wirings are in use on real devices, so check which one a device has before flashing.
- A new target needs a folder under `components/retro-go/targets/` and one `#elif` in `components/retro-go/config.h`.
- Use `rg_tool.py ... build`, then `rg_tool.py ... flash`. Don't use `install`, which replaces the partition table, and with `--fatsize` erases `vfs` and the games in it.
- Backups of the old SD card and of earlier flash images are in `~/retro-go-sd-backups/`.
