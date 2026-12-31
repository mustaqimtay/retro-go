# Link cable (Game Boy, over ESP-NOW)

Lets two consoles trade and battle in Game Boy games as if they were joined by a link cable. The consoles talk
directly to each other by radio. No router, password or Wi-Fi setting is involved, and the radio is only on
while the link cable is on.

## Playing

1. On both consoles, start the game, open the game menu (Select + Start) and choose **Link cable**.
2. When both show **Connected!**, choose **Back to game**.
3. Use the game as with a real cable, for example the Trade Center in a Pokemon Center.
4. When you're done, choose **Link cable > Disconnect**.

Good to know:

- Your save is copied to `<save file>.link` each time you link. If the connection is lost during a trade, both
  players can choose **Restore save backup** to go back to before the link. Do that before linking again, because
  the next link replaces the backup.
- Saved states can't be loaded while linked, because the other console can't go back in time with you.
- If one player opens a menu, the other game may freeze until it's closed. After a second it says so, and opening
  the game menu disconnects.
- Any two Game Boy games can link. Whether they understand each other is up to the games, as with a real cable.
- Only two consoles can link at a time within radio range.

## Tested on real boards (2026-12-25)

Two ESP32-S3 boards next to each other, Pokemon Crystal on both, played over USB:

- One trade (Celebi for Rattata). Both games agreed, and both still did after a restart.
- One battle to the end. Both games agreed on the result.
- No lost connections, about 60 fps while trading, 31 KB of internal memory free. About 4% of the bytes in the trade
  had to be resent, 6.7 ms per byte on average.

Not tested: range, a real console's buttons and menus, and other games.

## Hardware

Enabled for these targets, which differ only in screen, wiring and in where games and saves are kept (see
`RG_ENABLE_GB_LINK` in `retro-core/CMakeLists.txt`):

| Target | Storage |
| --- | --- |
| `esp32-s3-devkit-st7789` | microSD card |
| `esp32-s3-devkit-st7789-v2` | microSD card. Same console with other [wiring](components/retro-go/targets/esp32-s3-devkit-st7789-v2/docs/README.md). |
| `esp32-s3-devkit-st7789-flash` | Internal flash partition `vfs`, 10 MB. For when the card or its reader doesn't work. |
| `esp32-s3-devkit-st7789-v2-flash` | Same internal flash storage, with the `-v2` wiring. |
| `esp32-s3-devkit-link` | Same internal flash storage, for the ILI9341 console (`esp32-s3-devkit` pins). |
| `esp32-s3-devkit-sd` | microSD card, for the ILI9341 console. Uses the table in [partitions-sd.csv](gbsp/partitions-sd.csv), which also has room for GBA. |

The Wi-Fi driver makes `retro-core` about 1.3 MB, which doesn't fit its usual 1 MB partition. The table in
[link-cable-partitions.csv](retro-core/link-cable-partitions.csv) gives it a 1.5 MB slot at 0x470000 instead.
The rest of the flash, from 0x5f0000, becomes the `vfs` partition of the `-flash` target.

**Don't write this table to an `esp32-s3-devkit` board.** Its own `vfs` partition starts at 0x470000, so its games
would be overwritten. To move such a board to `esp32-s3-devkit-link`, copy its games and saves first, then write them
back in a new image at 0x5f0000.

The radio needs about 90 KB of internal memory. To leave room for it, only the first 16 KB of a Game Boy ROM is kept
in internal memory and the rest goes to PSRAM. With the radio on, about 36 KB stays free.

### Restarts while linked

A console that restarts when it connects or during a trade, but not on a power bank, isn't getting enough power
(seen on 2026-12-28 with two AA batteries). To lower the peaks, the radio sends at 5 dBm instead of 20 (`TX_POWER` in
`link_radio.c`), and brightness and volume are capped at 25% and 20% while the link cable is on (`link_cable.c`). The
player's own settings are kept. Not measured or tested on batteries yet, and the shorter range isn't tested either.

One-time setup of a board that already runs Retro-Go. Take the batteries out first, and back up the flash:

    gen_esp32part.py --flash-size 16MB retro-core/link-cable-partitions.csv table.bin
    esptool.py --chip esp32s3 --port PORT read_flash 0x8000 0x1000 old-table.bin
    esptool.py --chip esp32s3 --port PORT write_flash 0x8000 table.bin
    python rg_tool.py --target esp32-s3-devkit-st7789 --port PORT build retro-core
    python rg_tool.py --target esp32-s3-devkit-st7789 --port PORT flash retro-core

For the `-flash` target, use that name instead, build and flash `launcher` too, and write a FAT image with the games
to 0x5f0000. [FLASH.md](FLASH.md) explains how storage in internal flash works. **Writing an image replaces all
saves on the console.**

To go back, write `old-table.bin` to 0x8000. The previous emulator is still in its old place.

## Code

| File | Job |
| --- | --- |
| `retro-core/components/gnuboy/gblink.c` | Protocol: pairing, numbered bytes, resends, timeouts, keeping both emulated clocks in step |
| `retro-core/components/gnuboy/cpu.c` (`GB_LINK`) | Connects the protocol to the emulated serial port |
| `retro-core/main/link_radio.c` | ESP-NOW |
| `retro-core/main/link_cable.c` | Menu, save backup, lost connections |

## Tests

These run on a computer. They need a Pokemon Crystal ROM and two saves standing below Elm's lab in New Bark Town
(see the scripts for the party they expect).

- `tests/link-cable/sim`: the emulator core and protocol on a simulated radio with loss, delay and clock drift.
  `build.sh <dir>`, then `test.sh <dir> <rom> <red.sram> <blue.sram>`.
- `tests/link-cable/desktop`: two copies of the real app, menus included, in real time. Needs SDL2.
  `build.sh <dir>`, then `pair.sh <dir> <new output dir> <rom> <red.sram> <blue.sram> <script>`.
  `scripts/menus.txt` visits every page. For a full trade, join `scripts/connect.txt`, `../sim/scripts/trade.txt`
  and `scripts/undo.txt` into one file.

### Testing one console

`tests/link-cable/partner` turns any ESP32-S3 board into a stand-in for the other console, to try the menu and the
radio range. The console connects to it as usual, but it can't trade: it refuses every byte a game sends. **Flashing it
replaces whatever the board runs**, so back up the flash first.

    cd tests/link-cable/partner
    idf.py -B /tmp/link-partner -D SDKCONFIG=/tmp/link-partner/sdkconfig build
    idf.py -B /tmp/link-partner -D SDKCONFIG=/tmp/link-partner/sdkconfig -p PORT flash monitor

If flashing stops with `StopIteration`, run `esptool.py --no-stub ... write_flash` with the files listed in
`/tmp/link-partner/flash_args`.

### Trading with a board that has no screen or buttons

The target `esp32-s3-devkit-st7789-remote` is the `-flash` target plus a test tool that lets a computer play over USB,
so a bare ESP32-S3 board (16 MB flash, 8 MB PSRAM) can be the other player in a real trade. Nothing may be connected to
its button pins. Set the board up like a `-flash` one, then:

    python tests/link-cable/remote/remote.py PORT screen info "mash 1 10" "shot picture.png"

It takes the commands of `tests/link-cable/sim/scripts`. **Don't flash this build to a real console.** When switching
between this and another target, delete `retro-core/sdkconfig` first, because their USB settings differ.
