"""Play FireRed 1.0 on the actual LX7 core in Espressif QEMU. Bring your own cartridge dump."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import shutil
import struct
import sys
import zlib

from run import APP, build, qemu

BUILD = APP / "build/play"
SHA1 = "41cb23d8dccc8ebd7c649cd8fbb58eeace6e2fdc"

# Screens seen with the script below. A core timing change can move them: look at
# gbsp/build/play/*/shots.png before updating a value.
EXPECTED = {
    "title": "71397a5d", "bedroom": "5a5b6768", "save-menu": "9d54e2ac", "pallet-town": "785c396d",
    "oak": "1b8a7908", "lab": "6ab15a2d", "rival": "613408f0", "battle": "06e3057c", "victory": "2ca69aa1",
    "continue": "c354a521", "reloaded": "5a5b6768",
}

# "hold" keeps buttons down for a number of frames. "tap" presses them every 24 frames.
NEW_GAME = """
hold 1920
shot title
hold 6 S
hold 200
hold 6 S
hold 200
tap 4800 A
hold 120 B
hold 20
hold 6 B
hold 60
hold 6 B
hold 60
hold 6 B
hold 40
shot bedroom
clean
hold 6 S
hold 40
hold 6 D
hold 12
hold 6 D
hold 12
hold 6 A
hold 90
shot save-menu
hold 6 A
hold 60
hold 6 A
hold 700
save
state
"""
PALLET_TOWN = """
hold 80 R
hold 10
hold 80 U
hold 10
hold 40 R
hold 10
hold 34 U
hold 10
hold 40 L
hold 100
hold 120 L
hold 10
hold 110 D
hold 10
hold 22 R
hold 20
hold 40 D
hold 200
shot pallet-town
"""
BATTLE = """
hold 90 R
hold 20
hold 170 U
hold 100
shot oak
tap 3500 A
tap 600 B
shot lab
hold 10 D
hold 30
hold 28 R
hold 30
hold 10 U
hold 20
tap 2000 A
tap 900 B
hold 40 L
hold 20
hold 120 D
hold 60
tap 400 A
hold 400
shot rival
tap 2880 A
state
shot battle
tap 2400 A
shot victory
clean
"""
CONTINUE = """
load
hold 1500
hold 6 S
hold 300
hold 6 S
hold 200
shot continue
hold 6 A
hold 300
tap 600 B
shot reloaded
clean
"""


def play(name, script, rom, save=None):
    folder = BUILD / name
    folder.mkdir(exist_ok=True)
    for file in ("board.bin", "board.efuse"):
        shutil.copyfile(BUILD / file, folder / file)
    (folder / "rom.gba").unlink(missing_ok=True)
    (folder / "rom.gba").symlink_to(rom)
    (folder / "script.txt").write_text(f"{name.split('-')[0]}\n{script.strip()}\n")
    (folder / "shots.raw").write_bytes(b"")
    (folder / "save.bin").write_bytes(save or b"")
    crcs = {}
    for line in qemu(folder, "GBA PLAYED", "-semihosting"):
        if line.startswith(("SHOT", "FAIL", "GBA PLAYED")):
            print(f"{name:12} {line}", flush=True)
        if line.startswith("SHOT"):
            crcs[line.split()[1]] = line.split()[2]
    write_png(folder / "shots.png", (folder / "shots.raw").read_bytes())
    return crcs, (folder / "save.bin").read_bytes()


def write_png(path, pixels):
    """Stack the RGB565 screenshots in one picture."""
    height = len(pixels) // 480
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for (p,) in struct.iter_unpack("<H", pixels[y * 480:(y + 1) * 480]):
            rows += bytes(((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31))
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 240, height, 8, 2, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: play.py <FireRed 1.0 .gba>")
    cartridge = Path(sys.argv[1]).resolve()
    if hashlib.sha1(cartridge.read_bytes()).hexdigest() != SHA1:
        raise SystemExit("The button script needs the unmodified FireRed 1.0 (USA) cartridge.")
    build(BUILD, "-DRG_GBA_PLAY=1")
    with ThreadPoolExecutor() as pool:
        # The interpreter stops before the battle. Random rolls depend on timing there.
        jit = pool.submit(play, "jit", NEW_GAME + PALLET_TOWN + BATTLE, cartridge)
        interp = pool.submit(play, "interp", NEW_GAME + PALLET_TOWN, cartridge)
        runs = {"jit": jit.result(), "interp": interp.result()}
        again = {f"{mode}-continue": pool.submit(play, f"{mode}-continue", CONTINUE, cartridge, save)
                 for mode, (_, save) in runs.items()}
        runs.update((name, run.result()) for name, run in again.items())
    # The title flames animate out of step between the two modes.
    wrong = [f"{name} {shot}" for name, (crcs, _) in runs.items() for shot, crc in crcs.items()
             if crc != EXPECTED[shot] and (name, shot) != ("interp", "title")]
    if wrong:
        raise SystemExit(f"Unexpected screens: {', '.join(wrong)}. See {BUILD}/*/shots.png")
    print("FireRed play test passed")
