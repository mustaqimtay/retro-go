"""Build two sparse test cartridges and execute the actual LX7 core in Espressif QEMU."""
import binascii
import os
import struct
from pathlib import Path
import subprocess
import sys
import threading

ROOT = Path(__file__).resolve().parents[2]
APP = ROOT / "gbsp"
BUILD = APP / "build/smoke"


def smoke(mib, jit=True):
    env = dict(os.environ, IDF_TARGET="esp32s3", IDF_COMPONENT_MANAGER="0",
               SDKCONFIG_DEFAULTS=str(APP / "sdkconfig.defaults"))
    subprocess.run(["idf.py", "-B", BUILD, f"-DSDKCONFIG={BUILD}/sdkconfig",
                    "-DRG_BUILD_TARGET=RG_TARGET_ESP32_S3_DEVKIT_ST7789_V2",
                    "-DRG_PROJECT_APP=gbsp", "-DRG_PROJECT_VER=smoke",
                    f"-DRG_GBA_SMOKE={mib}", f"-DRG_TEST_JIT={int(jit)}", "build"], cwd=APP, env=env, check=True)
    # The virtual board has empty OTA slots 0..4.
    assert "0x5f0000 gbsp.bin" in (BUILD / "flash_args").read_text()
    subprocess.run([sys.executable, "-m", "esptool", "--chip=esp32s3", "merge_bin",
                    "--fill-flash-size", "16MB", "-o", "board.bin", "@flash_args"],
                   cwd=BUILD, check=True)
    # Model the launcher selecting ota_5. A blank OTA record would make
    # QEMU stall on a ROM flash write while scanning empty slots.
    sequence = struct.pack("<I", 6)
    with (BUILD / "board.bin").open("r+b") as image:
        if os.environ.get("GBA_TEST_BOOTLOADER"):
            boot = Path(os.environ["GBA_TEST_BOOTLOADER"]).read_bytes()
            if not 0 < len(boot) <= 0x8000:
                raise ValueError("Bad virtual bootloader size")
            image.write(boot.ljust(0x8000, b"\xff"))
        image.seek(0xd000)
        image.write(sequence + b"\xff" * 24 + struct.pack("<I", binascii.crc32(sequence, 0xffffffff)))
    (BUILD / "board.efuse").write_bytes(bytes(1024))
    command = ["qemu-system-xtensa", "-M", "esp32s3", "-nographic", "-no-reboot",
               "-drive", "file=board.bin,if=mtd,format=raw",
               "-drive", "file=board.efuse,if=none,format=raw,id=efuse",
               "-global", "driver=nvram.esp32s3.efuse,property=drive,value=efuse",
               "-m", "8M", "-global", "driver=ssi_psram,property=is_octal,value=true",
               "-serial", "mon:stdio"]
    with subprocess.Popen(command, cwd=BUILD, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as proc:
        timeout = threading.Timer(120, proc.kill)
        timeout.start()
        try:
            for line in proc.stdout:
                print(line.decode(errors="replace").rstrip(), flush=True)
                if f"GBA PASS {mib} MiB".encode() in line:
                    return
                if b"Rebooting..." in line or b"FAIL line" in line:
                    break
        finally:
            timeout.cancel()
            proc.terminate()
    raise SystemExit(f"QEMU {mib} MiB test failed")


if __name__ == "__main__":
    for size in (16, 32):
        smoke(size)
    smoke(16, jit=False)
