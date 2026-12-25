# Flash Retro-Go (ESP32-S3 DevKit)

Remove the batteries and connect the board by USB, then run:

```bash
python rg_tool.py --target esp32-s3-devkit --port /dev/cu.usbmodem21201 flash
```

## In a new terminal, run this first

```bash
cd /Users/hexacode/retro-go
export PATH="$HOME/.espressif/python_env/idf4.4_py3.11_env/bin:$PATH"
source /Volumes/ExternalSSD/hexacode/esp/esp-idf/export.sh
```

## After changing code

`flash` doesn't build, so build first:

```bash
python rg_tool.py --target esp32-s3-devkit build
```

## If the port isn't found

The port name changes with the USB socket. List it, then use that name after `--port`:

```bash
ls /dev/cu.usbmodem*
```

## Don't use `install` on this board

Games and saves live in the internal `vfs` flash partition.

- `flash` replaces only the apps, so games and saves stay.
- `install` replaces the partition table with one that has no `vfs`, so storage stops working.
- `install --fatsize ...` also overwrites `vfs`, which erases games and saves.
