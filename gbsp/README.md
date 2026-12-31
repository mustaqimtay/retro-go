# Game Boy Advance for the ST7789 handhelds

This is an experimental, build-only app for a 240 MHz ESP32-S3 with 16 MiB flash, 8 MiB octal PSRAM and a working microSD reader. Both ST7789 wirings use a 320×240 screen at 40 MHz. The 8 GB FAT32 card holds games and saves. The app itself runs from internal flash.

**Do not flash the generated files onto a console with its current partition table.** The [proposed SD layout](partitions-sd.csv) puts `gbsp` in a 2 MiB OTA slot starting at `0x5f0000`. That address is the beginning of the internal FAT volume on the link layout. Even an SD build can have old files there. The table preserves the link build's five app locations and rollback gap, but omits that volume. Older ILI9341 layouts differ again. A migration requires identifying the board, checking the live partition table and verifying restorable flash and save backups. No combined installer or migration is provided.

## Build

Keep the five existing apps on the setup in [FLASH.md](../FLASH.md) with ESP-IDF 4.4.8. Build the launcher for the matching SD target there. In a separate shell use ESP-IDF **5.5.5** with its own tools directory for GBA. For example, with a recursive checkout at `$HOME/esp/esp-idf-v5.5.5`, run the following from the Retro-Go root.

```sh
export IDF_TOOLS_PATH="$HOME/.espressif-gba"
bash "$HOME/esp/esp-idf-v5.5.5/install.sh" esp32s3
. "$HOME/esp/esp-idf-v5.5.5/export.sh"
export IDF_COMPONENT_MANAGER=0
python rg_tool.py --target esp32-s3-devkit-st7789 build gbsp
python rg_tool.py --target esp32-s3-devkit-st7789-v2 build gbsp
```

Each binary is under `gbsp/build/<target>/gbsp.bin`. Choose by the actual pin connections. Screen model alone does not identify the wiring.

| Target | LCD MOSI / clock / CS | SD MISO / MOSI / clock / CS | I²S BCK / WS / data |
|---|---|---|---|
| `esp32-s3-devkit-st7789` | 12 / 48 / 14 | 9 / 11 / 13 / 10 | 41 / 42 / 40 |
| `esp32-s3-devkit-sd` (ILI9341) | 12 / 48 / 14 | 9 / 11 / 13 / 10 | 41 / 42 / 40 |
| `esp32-s3-devkit-st7789-v2` | 42 / 2 / 39 | 47 / 48 / 21 / 38 | 10 / 11 / 9 |
| `esp32-s3-devkit-st7789-v3` | 42 / 2 / 13 | 47 / 48 / 21 / 38 | 10 / 11 / 9 |

The default Retro-Go build still selects the original apps. The GBA build uses its own SDK defaults and partition CSV. The launcher checks the OTA slot and project descriptor before offering the tab. The existing once-only Crystal autostart remains in place. `esp32-s3-devkit-sd` brings GBA to the ILI9341 console. The other ILI9341 targets and the flash-only targets remain on their original builds. A 16 MiB cartridge cannot share a 16 MiB internal flash chip with firmware.

## Games, controls and recovery

- Put raw `.gba` files up to 32 MiB in `/roms/gba/` on the card. Short folder paths and distinct filenames are recommended. Per-game options use the basename. The replacement BIOS is built in.
- Select + Start opens the game menu. Select + A opens Options. Select + Left and Select + Right send L and R. The L/R option can change these to Select + Up and Select + Down or turn them off. The active chord consumes Select and its direction.
- The default image is centered at 240×160. Choose Fit to preserve aspect ratio on the larger viewport. Existing volume and brightness controls remain available.
- Cartridge saves use `/retro-go/saves/gba/<filename>.gba.sram`. The raw file is always 128 KiB, including both Flash banks. A short or oversized existing file blocks launch. Keep copies of imported data. GBA states cannot be imported from another emulator.
- The file is written only when save data changes. Starting a game and leaving without saving does not touch it or its `.bak` copy.
- Writes wait for one second of quiet, with a ten-second limit for continuous changes. Opening a menu, saving a state, resetting or exiting flushes pending data. Each replacement is written to `.tmp` and synced first. If the primary is missing, the app prefers the previous `.bak` copy, then an exact-length temporary file. A failed write leaves the in-memory data pending. Resolve any error before exiting. FAT and SD controllers cannot guarantee recovery from abrupt power loss.
- Save & Continue, Save & Quit and Resume use Retro-Go's slots, screenshots and `.sav` convention. Each state has a 416 KiB gpSP payload plus a header with a cartridge header fingerprint and payload CRC. In-game saves have their own lifetime. Restoring a state does not restore an older cartridge file.
- FireRed and Emerald use gpSP's 128 KiB profiles. Emerald's RTC follows Retro-Go system time and depends on the clock being correct. The app keeps the existing 32-bit clock cache format. Verify time after a power cycle.
- JIT next boot is per filename. An interrupted initial two-minute trial, including power loss, switches that file to the interpreter on next launch. Allocation or initial cache synchronization failure also allows interpretation. A translation storm switches at a frame boundary. An unexpected error publishing native code stops execution. There is no GBA multiplayer or ESP-NOW transport in this app.

## Performance and verification

Core 0 runs the game and core 1 renders scanlines. The app uses three RGB565 surfaces, partial updates and asynchronous SPI DMA. When rendering runs over budget or a completed frame is waiting for the display, it skips drawing at most every other frame. Audio uses 32,768 Hz stereo and blocking I²S writes for pacing. The JIT uses 2 MiB for ROM code and 384 KiB for RAM code. A separate cache holds up to 96 cartridge pages of 32 KiB each. A failed page read stops the game to prevent execution of stale data.

Enable Performance in Options for an overlay and serial logging. EMU is guest FPS, R is rendered FPS and LCD counts changed frames whose last SPI pixel transaction completed. An unchanged screen can read zero LCD updates. The panel's physical refresh and tearing require hardware observation. Speed uses 59.7275 FPS as 100%. CPU shows the two non-idle percentages from FreeRTOS counters. RAM and PS show free KiB. AUDIO DROP counts I²S TX queue overflow events as a starvation indicator. Menu pauses can affect this count. ROM shows cache capacity, misses per reporting interval, worst page read in milliseconds and ERR, the number of failed card transfers since the game started. After a failed transfer `rg_storage.c` initializes the card again and repeats it, so a card that stops answering for a moment doesn't end the game.

Run the following in the IDF 5.5.5 shell with Espressif's `qemu-system-xtensa` installed. The tests generate original sparse cartridge programs and use virtual flash files in `gbsp/build/smoke`.

```sh
python tests/gba/run.py
cc -Wall -Wextra -Werror -fsanitize=address,undefined -Igbsp/main \
    tests/gba/test_files.c gbsp/main/files.c -o /tmp/rg-gba-files
/tmp/rg-gba-files
```

`play.py` plays the unmodified FireRed 1.0 (USA) cartridge from your own dump. It reads the file from the computer and leaves it out of the image and the repository.

```sh
python tests/gba/play.py "/path/to/firered.gba"
```

It starts a new game, saves, restores a state and wins the first rival battle with the JIT. The interpreter plays the same script as far as Pallet Town. Both then start again with only the cartridge save and choose Continue. The test compares screenshots with known checksums and checks that the save is marked for writing only after the game saves. Pictures are in `gbsp/build/play/*/shots.png`. QEMU does not model PSRAM or card timing, so this says nothing about speed on a console.

Set `GBA_TEST_BOOTLOADER` to an existing S3 bootloader binary to substitute it in the virtual image. The test selects OTA slot 5 in the virtual OTA data. It runs the app's engine and renderer with simulated storage and omits the physical frontend.

| Check | Observed locally |
|---|---|
| IDF 5.5.5 first / v2 app sizes | 858,544 / 858,208 bytes, both inside the 2 MiB slot |
| App memory sections, both builds | 111,147 bytes IRAM vectors + text, 170,716 bytes internal data + BSS, 364,544 bytes external BSS |
| IDF 4.4.8 launcher first / v2 | 934,144 / 933,808 bytes. The other eight legacy builds matched their respective [baseline sizes](../docs/gba-baseline.csv). |
| Synthetic 16 / 32 MiB, JIT | Frame CRCs `e51d0a0c` / `d8693e5e`. Matched after state restore, forced fallback and reset. Correct last ROM word and separate Flash banks. |
| Cold interpreter, 16 MiB | Same frame CRC as JIT. Both execution modes tested with IDF 5.5.5 and 4.4.8 bootloaders. |
| FireRed 1.0 in QEMU | New game, in-game save, state restore, first battle and Continue after a cold start passed. JIT and interpreter screens matched up to Pallet Town, except for the animated title. |
| Host file tests | Passed first save, both banks, interrupted replacement, backup recovery, exact-length checks and invalid file rejection under ASan and UBSan. |
| Existing GB link protocol | 1,024 ordered exchanges with injected loss and duplication, timeout and reconnection passed. See the [baseline report](../docs/gba-feasibility.md) for simulator fixture limitations. |

These results do not establish physical FPS, audio stability, real-card timing, compatibility with other commercial games or successful switching between apps on a live console. The simulator needs specific Crystal RED and BLUE saves with two-member parties near Elm's lab. The available copies start elsewhere with six members. No physical tests have been performed.

On an approved test device, check brightness, volume, menu shortcuts, resume, reboot persistence and return to the launcher first. Compare native size and Fit in the same FireRed and Emerald overworld, battle, transition and save scenes. Record the ROM revision, overlay values and audible glitches. The goal is full guest speed and at least 30 completed updates per second during changing scenes. Recheck every existing app and exercise Crystal trading, battles, link loss, reconnection and low-power behavior on both consoles before deployment.

## Source

The engine is a filtered import of [Jonny Cau's Xtensa work at 7c38b85](https://github.com/ashkan89/xtensa-68000-dynarec/tree/7c38b859c3d8ea35462175752137fd075292bc1a/components). It includes gpSP, its LX7 backend, xjit and the [Normmatt/VBA replacement BIOS](components/gpsp/bios/README.md). See the [gpSP](components/gpsp/COPYING) and [xjit](components/xjit/COPYING) licenses and individual file notices. Other CPU backends and external frontends are omitted. Local changes include component builds, PSRAM allocation, checked paging, cache synchronization checks, renderer allocation errors, conditional JIT initialization, silent audio handling and whitespace cleanup. The Retro-Go frontend and tests are local. The [feasibility report](../docs/gba-feasibility.md) records the earlier architecture comparison.
