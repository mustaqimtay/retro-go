#!/usr/bin/env python3
"""List file names found in a raw dump of the ESP32 internal "vfs" FAT partition.

Usage:
    esptool.py --port /dev/cu.usbmodemXXXX read_flash 0x470000 0xB90000 vfs.bin
    python3 list_vfs_files.py vfs.bin

It scans every 32-byte FAT directory entry, joins long-file-name (LFN) chunks,
and prints the name and size. It doesn't need to understand the ESP-IDF
wear-levelling layer, because directory sectors are stored intact inside it.
Deleted entries are skipped. A name can show up twice if wear levelling keeps
an old copy of a directory sector.
"""
import struct
import sys

SHORT_NAME_CHARS = set(b" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!#$%&'()-@^_`{}~.")
LFN_CHAR_OFFSETS =list(range(1, 11, 2)) + list(range(14, 26, 2)) + list(range(28, 32, 2))


def lfn_chars(entry):
    out = []
    for off in LFN_CHAR_OFFSETS:
        ch = struct.unpack_from("<H", entry, off)[0]
        if ch in (0x0000, 0xFFFF):
            break
        out.append(chr(ch))
    return "".join(out)


def scan(data):
    seen = set()
    lfn_parts = {}
    for pos in range(0, len(data) - 31, 32):
        e = data[pos : pos + 32]
        first, attr = e[0], e[11]
        if first in (0x00, 0xE5):
            lfn_parts = {}
            continue
        if attr == 0x0F:  # LFN chunk
            seq = first & 0x1F
            if not 1 <= seq <= 20 or e[12] != 0 or e[26:28] != b"\0\0":
                lfn_parts = {}
                continue
            lfn_parts[seq] = lfn_chars(e)
            continue
        size = struct.unpack_from("<I", e, 28)[0]
        is_dir = bool(attr & 0x10)
        sane = (
            not attr & 0xC8                                   # no volume/reserved bits
            and all(b in SHORT_NAME_CHARS for b in e[:11])    # valid 8.3 characters only
            and e[0] != 0x20
            and e[12] & ~0x18 == 0                            # NT case flags
            and e[20:22] == b"\0\0"                           # FAT12/16: no high cluster word
            and (size == 0 if is_dir else size <= len(data))  # dirs have size 0, files fit
        )
        if not sane:
            lfn_parts = {}
            continue
        short = e[:8].decode().rstrip() + ("." + e[8:11].decode().rstrip() if e[8:11].strip() else "")
        name = "".join(lfn_parts[k] for k in sorted(lfn_parts)) if lfn_parts else short
        lfn_parts = {}
        kind = "dir " if is_dir else "file"
        key = (name, size, kind)
        if key not in seen and name not in (".", ".."):
            seen.add(key)
            yield kind, size, name


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        data = f.read()
    for kind, size, name in scan(data):
        print(f"{kind} {size:>10}  {name}")


if __name__ == "__main__":
    main()
