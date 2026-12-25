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

## Hardware

Enabled for the `esp32-s3-devkit-st7789` target only (see `RG_ENABLE_GB_LINK` in `retro-core/CMakeLists.txt`).

The Wi-Fi driver makes `retro-core` about 1.3 MB, which doesn't fit its usual 1 MB partition. The table in
[link-cable-partitions.csv](retro-core/link-cable-partitions.csv) gives it a 1.5 MB slot at 0x470000 instead.
That area is unused on SD card boards. **Don't use this table on a board with a `vfs` partition: that's where its games are.**

One-time setup of a board that already runs Retro-Go. Take the batteries out first, and back up the flash:

    gen_esp32part.py --flash-size 16MB retro-core/link-cable-partitions.csv table.bin
    esptool.py --chip esp32s3 --port PORT read_flash 0x8000 0x1000 old-table.bin
    esptool.py --chip esp32s3 --port PORT write_flash 0x8000 table.bin
    python rg_tool.py --target esp32-s3-devkit-st7789 --port PORT build retro-core
    python rg_tool.py --target esp32-s3-devkit-st7789 --port PORT flash retro-core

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
